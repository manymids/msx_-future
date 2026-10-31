#ifndef ARCLJSON_HH
#define ARCLJSON_HH

// Minimal JSON value, parser and serializer for the ARCL MCP server.

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace openmsx::arcl {

class Json
{
public:
	using Array  = std::vector<Json>;
	using Object = std::map<std::string, Json>;

	Json() = default; // null
	Json(std::nullptr_t) {}
	Json(bool b) : v(b) {}
	Json(int i) : v(int64_t(i)) {}
	Json(unsigned i) : v(int64_t(i)) {}
	Json(int64_t i) : v(i) {}
	Json(uint64_t i) : v(int64_t(i)) {}
	Json(double d) : v(d) {}
	Json(const char* s) : v(std::string(s)) {}
	Json(std::string s) : v(std::move(s)) {}
	Json(std::string_view s) : v(std::string(s)) {}
	Json(Array a) : v(std::make_shared<Array>(std::move(a))) {}
	Json(Object o) : v(std::make_shared<Object>(std::move(o))) {}

	[[nodiscard]] static Json object() { return Json(Object{}); }
	[[nodiscard]] static Json array()  { return Json(Array{}); }

	[[nodiscard]] bool isNull()   const { return std::holds_alternative<std::monostate>(v); }
	[[nodiscard]] bool isBool()   const { return std::holds_alternative<bool>(v); }
	[[nodiscard]] bool isInt()    const { return std::holds_alternative<int64_t>(v); }
	[[nodiscard]] bool isNumber() const { return isInt() || std::holds_alternative<double>(v); }
	[[nodiscard]] bool isString() const { return std::holds_alternative<std::string>(v); }
	[[nodiscard]] bool isArray()  const { return std::holds_alternative<std::shared_ptr<Array>>(v); }
	[[nodiscard]] bool isObject() const { return std::holds_alternative<std::shared_ptr<Object>>(v); }

	[[nodiscard]] bool getBool(bool def = false) const;
	[[nodiscard]] int64_t getInt(int64_t def = 0) const;
	[[nodiscard]] double getDouble(double def = 0.0) const;
	[[nodiscard]] const std::string& getString() const; // "" when not a string
	[[nodiscard]] const Array& getArray() const;         // empty when not an array
	[[nodiscard]] const Object& getObject() const;       // empty when not an object
	[[nodiscard]] Array& arr();   // converts to array when needed
	[[nodiscard]] Object& obj();  // converts to object when needed

	/** Object member, null when absent. */
	[[nodiscard]] const Json& operator[](std::string_view key) const;
	Json& operator[](const std::string& key) { return obj()[key]; }
	[[nodiscard]] bool has(std::string_view key) const;
	void push(Json j) { arr().push_back(std::move(j)); }

	[[nodiscard]] std::string dump() const;
	/** Throws std::runtime_error on a syntax error. */
	[[nodiscard]] static Json parse(std::string_view text);

private:
	void dumpTo(std::string& out) const;

	std::variant<std::monostate, bool, int64_t, double, std::string,
	             std::shared_ptr<Array>, std::shared_ptr<Object>> v;
};

} // namespace openmsx::arcl

#endif
