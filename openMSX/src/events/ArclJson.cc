#include "ArclJson.hh"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace openmsx::arcl {

static const Json nullJson;
static const std::string emptyString;
static const Json::Array emptyArray;
static const Json::Object emptyObject;

bool Json::getBool(bool def) const
{
	if (auto* b = std::get_if<bool>(&v)) return *b;
	return def;
}

int64_t Json::getInt(int64_t def) const
{
	if (auto* i = std::get_if<int64_t>(&v)) return *i;
	if (auto* d = std::get_if<double>(&v)) return int64_t(std::llround(*d));
	if (auto* s = std::get_if<std::string>(&v)) {
		// accept "0x1234", "1234h"? keep to C conventions: 0x.., decimal
		try {
			size_t pos = 0;
			auto r = std::stoll(*s, &pos, 0);
			if (pos == s->size()) return r;
		} catch (...) {}
	}
	return def;
}

double Json::getDouble(double def) const
{
	if (auto* i = std::get_if<int64_t>(&v)) return double(*i);
	if (auto* d = std::get_if<double>(&v)) return *d;
	return def;
}

const std::string& Json::getString() const
{
	if (auto* s = std::get_if<std::string>(&v)) return *s;
	return emptyString;
}

const Json::Array& Json::getArray() const
{
	if (auto* a = std::get_if<std::shared_ptr<Array>>(&v)) return **a;
	return emptyArray;
}

const Json::Object& Json::getObject() const
{
	if (auto* o = std::get_if<std::shared_ptr<Object>>(&v)) return **o;
	return emptyObject;
}

Json::Array& Json::arr()
{
	if (!isArray()) v = std::make_shared<Array>();
	auto& p = std::get<std::shared_ptr<Array>>(v);
	if (p.use_count() > 1) p = std::make_shared<Array>(*p); // copy on write
	return *p;
}

Json::Object& Json::obj()
{
	if (!isObject()) v = std::make_shared<Object>();
	auto& p = std::get<std::shared_ptr<Object>>(v);
	if (p.use_count() > 1) p = std::make_shared<Object>(*p); // copy on write
	return *p;
}

const Json& Json::operator[](std::string_view key) const
{
	const auto& o = getObject();
	auto it = o.find(std::string(key));
	return (it != o.end()) ? it->second : nullJson;
}

bool Json::has(std::string_view key) const
{
	const auto& o = getObject();
	return o.contains(std::string(key));
}

static void dumpString(std::string& out, std::string_view s)
{
	out += '"';
	for (unsigned char c : s) {
		switch (c) {
		case '"':  out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		case '\b': out += "\\b"; break;
		case '\f': out += "\\f"; break;
		default:
			if (c < 0x20) {
				char buf[8];
				snprintf(buf, sizeof(buf), "\\u%04x", c);
				out += buf;
			} else {
				out += char(c);
			}
		}
	}
	out += '"';
}

void Json::dumpTo(std::string& out) const
{
	std::visit([&](const auto& x) {
		using T = std::decay_t<decltype(x)>;
		if constexpr (std::is_same_v<T, std::monostate>) {
			out += "null";
		} else if constexpr (std::is_same_v<T, bool>) {
			out += x ? "true" : "false";
		} else if constexpr (std::is_same_v<T, int64_t>) {
			out += std::to_string(x);
		} else if constexpr (std::is_same_v<T, double>) {
			if (!std::isfinite(x)) { out += "null"; return; }
			char buf[32];
			snprintf(buf, sizeof(buf), "%.10g", x);
			out += buf;
		} else if constexpr (std::is_same_v<T, std::string>) {
			dumpString(out, x);
		} else if constexpr (std::is_same_v<T, std::shared_ptr<Array>>) {
			out += '[';
			bool first = true;
			for (const auto& e : *x) {
				if (!first) out += ',';
				first = false;
				e.dumpTo(out);
			}
			out += ']';
		} else {
			out += '{';
			bool first = true;
			for (const auto& [k, e] : *x) {
				if (!first) out += ',';
				first = false;
				dumpString(out, k);
				out += ':';
				e.dumpTo(out);
			}
			out += '}';
		}
	}, v);
}

std::string Json::dump() const
{
	std::string out;
	dumpTo(out);
	return out;
}

namespace {

struct Parser
{
	std::string_view s;
	size_t p = 0;

	[[noreturn]] void fail(const char* what) const
	{
		throw std::runtime_error(std::string("JSON parse error at offset ") +
		                         std::to_string(p) + ": " + what);
	}
	void ws()
	{
		while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) ++p;
	}
	bool lit(std::string_view l)
	{
		if (s.substr(p, l.size()) == l) { p += l.size(); return true; }
		return false;
	}
	static void utf8(std::string& out, uint32_t cp)
	{
		if (cp < 0x80) {
			out += char(cp);
		} else if (cp < 0x800) {
			out += char(0xC0 | (cp >> 6));
			out += char(0x80 | (cp & 0x3F));
		} else if (cp < 0x10000) {
			out += char(0xE0 | (cp >> 12));
			out += char(0x80 | ((cp >> 6) & 0x3F));
			out += char(0x80 | (cp & 0x3F));
		} else {
			out += char(0xF0 | (cp >> 18));
			out += char(0x80 | ((cp >> 12) & 0x3F));
			out += char(0x80 | ((cp >> 6) & 0x3F));
			out += char(0x80 | (cp & 0x3F));
		}
	}
	uint32_t hex4()
	{
		if (p + 4 > s.size()) fail("short \\u escape");
		uint32_t r = 0;
		for (int i = 0; i < 4; ++i) {
			char c = s[p++];
			r <<= 4;
			if (c >= '0' && c <= '9') r |= uint32_t(c - '0');
			else if (c >= 'a' && c <= 'f') r |= uint32_t(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F') r |= uint32_t(c - 'A' + 10);
			else fail("bad \\u escape");
		}
		return r;
	}
	std::string str()
	{
		// at '"'
		++p;
		std::string out;
		while (true) {
			if (p >= s.size()) fail("unterminated string");
			char c = s[p++];
			if (c == '"') break;
			if (c != '\\') { out += c; continue; }
			if (p >= s.size()) fail("bad escape");
			char e = s[p++];
			switch (e) {
			case '"': out += '"'; break;
			case '\\': out += '\\'; break;
			case '/': out += '/'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'n': out += '\n'; break;
			case 'r': out += '\r'; break;
			case 't': out += '\t'; break;
			case 'u': {
				uint32_t cp = hex4();
				if (cp >= 0xD800 && cp < 0xDC00 && lit("\\u")) {
					uint32_t lo = hex4();
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
				}
				utf8(out, cp);
				break;
			}
			default: fail("bad escape");
			}
		}
		return out;
	}
	Json value()
	{
		ws();
		if (p >= s.size()) fail("unexpected end");
		char c = s[p];
		if (c == '{') {
			++p;
			Json o = Json::object();
			ws();
			if (p < s.size() && s[p] == '}') { ++p; return o; }
			while (true) {
				ws();
				if (p >= s.size() || s[p] != '"') fail("expected key");
				std::string k = str();
				ws();
				if (p >= s.size() || s[p] != ':') fail("expected ':'");
				++p;
				o.obj()[k] = value();
				ws();
				if (p < s.size() && s[p] == ',') { ++p; continue; }
				if (p < s.size() && s[p] == '}') { ++p; return o; }
				fail("expected ',' or '}'");
			}
		} else if (c == '[') {
			++p;
			Json a = Json::array();
			ws();
			if (p < s.size() && s[p] == ']') { ++p; return a; }
			while (true) {
				a.push(value());
				ws();
				if (p < s.size() && s[p] == ',') { ++p; continue; }
				if (p < s.size() && s[p] == ']') { ++p; return a; }
				fail("expected ',' or ']'");
			}
		} else if (c == '"') {
			return Json(str());
		} else if (lit("true")) {
			return Json(true);
		} else if (lit("false")) {
			return Json(false);
		} else if (lit("null")) {
			return Json();
		} else {
			size_t start = p;
			bool isFloat = false;
			if (p < s.size() && (s[p] == '-' || s[p] == '+')) ++p;
			while (p < s.size()) {
				char d = s[p];
				if (d >= '0' && d <= '9') { ++p; continue; }
				if (d == '.' || d == 'e' || d == 'E' || d == '-' || d == '+') { isFloat = true; ++p; continue; }
				break;
			}
			if (p == start) fail("unexpected character");
			std::string num(s.substr(start, p - start));
			try {
				if (!isFloat) return Json(int64_t(std::stoll(num)));
				return Json(std::stod(num));
			} catch (...) {
				fail("bad number");
			}
		}
	}
};

} // namespace

Json Json::parse(std::string_view text)
{
	Parser parser{text};
	Json result = parser.value();
	parser.ws();
	if (parser.p != text.size()) parser.fail("trailing characters");
	return result;
}

} // namespace openmsx::arcl
