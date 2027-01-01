#include "ArclMcpServer.hh"

#include "CommandException.hh"
#include "Connector.hh"
#include "Display.hh"
#include "Event.hh"
#include "EventDistributor.hh"
#include "DisplayMode.hh"
#include "GlobalCommandController.hh"
#include "HardwareConfig.hh"
#include "Keyboard.hh"
#include "CPURegs.hh"
#include "MSXCPU.hh"
#include "MSXCPUInterface.hh"
#include "MSXException.hh"
#include "MSXJoystick.hh"
#include "MSXMixer.hh"
#include "MSXMotherBoard.hh"
#include "Mouse.hh"
#include "PNG.hh"
#include "Pluggable.hh"
#include "PluggingController.hh"
#include "Reactor.hh"
#include "TclObject.hh"
#include "VDP.hh"
#include "VDPVRAM.hh"
#include "VideoLayer.hh"
#include "Version.hh"
#include "XMLElement.hh"

#include "Base64.hh"
#include "unistdp.hh"


#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace openmsx {

using arcl::Json;

static constexpr int LAYER_CONTROL = -1;
static constexpr int MAX_RUN_FRAMES = 60 * 60 * 60; // one hour of frames
static constexpr int MAX_MACRO_STEPS = 256;
static constexpr int MAX_MACRO_FRAMES = 60 * 60 * 10; // ten minutes
static constexpr int MAX_SCREENSHOT_PIXELS = 2048 * 2048;

static constexpr const char* MACHINE = "msx";
static constexpr const char* ARCL_SPEC = "0.6";

// A tool failure (spec 12.1): 'code' is one of bad_argument, unknown_key,
// layer_disabled, limit_exceeded, unsupported, not_found, path_denied, busy,
// internal.
struct ArclError : std::runtime_error {
	explicit ArclError(const std::string& msg, std::string code_ = "bad_argument")
		: std::runtime_error(msg), code(std::move(code_)) {}
	std::string code;
};

// Read access to a member of a Json that is not const (the non-const
// operator[] would add the key).
static const Json& at(const Json& j, std::string_view key)
{
	return j[key];
}

static Json errorObject(std::string_view code, std::string_view message)
{
	Json e = Json::object();
	e["code"] = std::string(code);
	e["message"] = std::string(message);
	return e;
}

// "0x" + lower-case hex (spec 12.4), at least 'digits' digits
static std::string hex0x(unsigned v, int digits)
{
	char buf[24];
	snprintf(buf, sizeof(buf), "0x%0*x", digits, v);
	return buf;
}

// lower-case hex without prefix (byte strings)
static std::string hexByte(unsigned v)
{
	char buf[8];
	snprintf(buf, sizeof(buf), "%02x", v & 0xFF);
	return buf;
}

// JSON-Schema type check of the arguments that the schema names (only the
// forms used by the schemas in this file). Arguments the schema does not
// name are not checked (deprecated aliases).
static bool typeMatches(std::string_view t, const Json& v)
{
	if (t == "integer") return v.isInt() || (v.isNumber() && v.getDouble() == std::floor(v.getDouble()));
	if (t == "number") return v.isNumber();
	if (t == "string") return v.isString();
	if (t == "boolean") return v.isBool();
	if (t == "object") return v.isObject();
	if (t == "array") return v.isArray();
	if (t == "null") return v.isNull();
	return true;
}

static std::optional<std::string> checkArgTypes(const Json& schema, const Json& args)
{
	const auto& props = schema["properties"];
	for (const auto& [k, v] : args.getObject()) {
		const auto& p = props[k];
		if (p.isNull()) continue;
		std::vector<std::string> types;
		auto collect = [&](const Json& s) {
			const auto& t = s["type"];
			if (t.isString()) types.push_back(t.getString());
			for (const auto& e : t.getArray()) types.push_back(e.getString());
		};
		collect(p);
		for (const auto& alt : p["oneOf"].getArray()) collect(alt);
		if (types.empty()) continue;
		if (std::ranges::any_of(types, [&](const std::string& t) { return typeMatches(t, v); })) continue;
		std::string want;
		for (const auto& t : types) want += (want.empty() ? "" : " or ") + t;
		return "argument '" + k + "' must be " + want;
	}
	return std::nullopt;
}

// Layers that have tools here (L3 / L4 are accepted by -mcp-layers but
// offer nothing yet, so they are not reported).
static constexpr int MAX_LAYER_WITH_TOOLS = 2;

static Json layerNames(const std::set<int>& layers)
{
	Json lay = Json::array();
	lay.push("control");
	for (int l : layers) {
		if (l <= MAX_LAYER_WITH_TOOLS) lay.push("l" + std::to_string(l));
	}
	return lay;
}

ArclMcpServer::Config& ArclMcpServer::config()
{
	static Config cfg;
	return cfg;
}

// --- construction / transport ---------------------------------------------

ArclMcpServer::CallbackCmd::CallbackCmd(CommandController& controller, std::string_view name,
                                        std::function<void(std::span<const TclObject>)> func_)
	: Command(controller, name)
	, func(std::move(func_))
{
}

void ArclMcpServer::CallbackCmd::execute(std::span<const TclObject> tokens, TclObject& /*result*/)
{
	func(tokens);
}

std::string ArclMcpServer::CallbackCmd::help(std::span<const TclObject> /*tokens*/) const
{
	return "Internal command of the ARCL MCP server.";
}

ArclMcpServer::ArclMcpServer(Reactor& reactor_)
	: CliConnection(reactor_.getGlobalCommandController(), reactor_.getEventDistributor())
	, reactor(reactor_)
{
	// (stdout was taken over by 'stdio', see ArclStdio)

	// layers: "L0,L1", "0,1", "all"
	const auto& spec = config().layers;
	std::string tok;
	auto flush = [&] {
		if (tok.empty()) return;
		std::string t = tok;
		tok.clear();
		for (auto& c : t) c = char(toupper(c));
		if (t == "ALL") {
			for (int l = 0; l <= 4; ++l) layers.insert(l);
			return;
		}
		if (t == "CONTROL") return; // always on
		if (!t.empty() && t[0] == 'L') t = t.substr(1);
		if (t.size() == 1 && t[0] >= '0' && t[0] <= '4') {
			layers.insert(t[0] - '0');
		} else {
			std::cerr << "warning: -mcp-layers: ignoring unknown layer '" << t << "'\n";
		}
	};
	for (char c : spec) {
		if (c == ',' || c == ' ' || c == '+') flush(); else tok += c;
	}
	flush();

	auto& gcc = reactor.getGlobalCommandController();
	tickCmd.emplace(gcc, "__arcl_tick", [this](std::span<const TclObject>) { tick(); });
	hitCmd.emplace(gcc, "__arcl_hit", [this](std::span<const TclObject> t) { onHit(t); });
	steppedCmd.emplace(gcc, "__arcl_stepped", [this](std::span<const TclObject>) {
		execute("\x01stepped"); // continue in the main loop
	});
	registerTools();
	reactor.getEventDistributor().registerEventListener(EventType::QUIT, quitListener);
}

bool ArclMcpServer::QuitListener::signalEvent(const Event& /*event*/)
{
	server.shutdown();
	return false;
}

void ArclMcpServer::shutdown()
{
	if (isShutdown) return;
	isShutdown = true;
	if (renderAllRequested) {
		reactor.getDisplay().releaseRenderAllFrames();
		renderAllRequested = false;
	}
	tickCmd.reset();
	hitCmd.reset();
	steppedCmd.reset();
	wait.reset();
	queue.clear();
}

ArclMcpServer::~ArclMcpServer()
{
	reactor.getEventDistributor().unregisterEventListener(EventType::QUIT, quitListener);
	poller.abort();
	stdio.cancelRead(); // (Windows: a blocking read on a console stdin)
	end();
	if (!isShutdown) {
		// Should not happen (QUIT comes first). The command controller may
		// already be gone: forget the command instead of unregistering it.
		new (&tickCmd) std::optional<CallbackCmd>();
		new (&hitCmd) std::optional<CallbackCmd>();
		new (&steppedCmd) std::optional<CallbackCmd>();
	}
}

void ArclMcpServer::output(std::string_view /*message*/)
{
	// XML protocol output of CliConnection: not used
}

void ArclMcpServer::close()
{
}

void ArclMcpServer::log(CliComm::LogLevel /*level*/, std::string_view message, float /*fraction*/) noexcept
{
	// openMSX messages: never on the MCP channel
	std::cerr << message << '\n';
}

void ArclMcpServer::update(CliComm::UpdateType /*type*/, std::string_view /*machine*/,
                           std::string_view /*name*/, std::string_view /*value*/) noexcept
{
}

void ArclMcpServer::run()
{
	// helper thread: one JSON-RPC message per line
	execute("\x01init");
	std::string pending;
	while (true) {
		std::array<char, 4096> buf;
		auto n = stdio.read(poller, buf.data(), buf.size());
		if (n <= 0) break; // end of input or aborted
		pending.append(buf.data(), size_t(n));
		size_t pos;
		while ((pos = pending.find('\n')) != std::string::npos) {
			std::string line = pending.substr(0, pos);
			pending.erase(0, pos + 1);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (!line.empty()) execute(line);
		}
	}
	if (!poller.aborted()) execute("\x01eof");
}

void ArclMcpServer::send(const Json& msg)
{
	std::string s = msg.dump();
	s += '\n';
	(void)stdio.write(s);
}

void ArclMcpServer::sendResult(const Json& id, Json result)
{
	Json msg = Json::object();
	msg["jsonrpc"] = "2.0";
	msg["id"] = id;
	msg["result"] = std::move(result);
	send(msg);
}

void ArclMcpServer::sendError(const Json& id, int code, std::string_view message)
{
	Json msg = Json::object();
	msg["jsonrpc"] = "2.0";
	msg["id"] = id;
	Json err = Json::object();
	err["code"] = code;
	err["message"] = std::string(message);
	msg["error"] = err;
	send(msg);
}

void ArclMcpServer::handleCommand(const std::string& command)
{
	// main thread
	if (isShutdown) return;
	if (command == "\x01init") {
		if (!renderAllRequested) {
			// every frame is rendered, so a screenshot always shows the
			// frame the machine stopped at
			reactor.getDisplay().requestRenderAllFrames();
			renderAllRequested = true;
		}
		if (!config().startRunning) {
			try { breakNow(); } catch (...) {}
		}
		initialized = true;
		processQueue();
		return;
	}
	if (command == "\x01eof") {
		try { tcl("exit"); } catch (...) {}
		return;
	}
	if (command == "\x01stepped") {
		onStepped();
		processQueue();
		return;
	}
	if (command == "\x01stopped") {
		finishWait();
		processQueue();
		return;
	}
	queue.push_back(command);
	processQueue();
}

void ArclMcpServer::processQueue()
{
	while (initialized && !wait && !stepCont && !queue.empty()) {
		std::string line = std::move(queue.front());
		queue.pop_front();
		handleMessage(line);
	}
}

void ArclMcpServer::handleMessage(const std::string& line)
{
	Json parsed;
	try {
		parsed = Json::parse(line);
	} catch (std::exception& e) {
		// (and carry on with the next line)
		sendError(Json(), -32700, std::string("Parse error: ") + e.what());
		return;
	}
	const Json& msg = parsed;
	if (!msg.isObject()) {
		sendError(Json(), -32600, "Invalid Request: not a JSON object");
		return;
	}
	const Json& id = msg["id"];
	bool isRequest = msg.has("id");
	if (!msg["method"].isString()) {
		if (isRequest) sendError(id, -32600, "Invalid Request: no method");
		return; // (a response or garbage without id: nothing to answer)
	}
	const std::string& method = msg["method"].getString();
	const Json& params = msg["params"];

	if (method == "initialize") {
		Json r = Json::object();
		static constexpr std::array<std::string_view, 3> supported = {
			"2025-06-18", "2025-03-26", "2024-11-05"};
		auto pv = params["protocolVersion"].getString();
		r["protocolVersion"] = std::ranges::find(supported, pv) != supported.end()
		                     ? pv : std::string(supported[0]);
		Json caps = Json::object();
		Json toolsCap = Json::object();
		toolsCap["listChanged"] = false;
		caps["tools"] = toolsCap;
		r["capabilities"] = caps;
		Json info = Json::object();
		info["name"] = "openmsx-arcl";
		info["version"] = std::string(Version::full());
		r["serverInfo"] = info;
		std::string lay;
		Json names = layerNames(layers);
		for (const auto& l : names.getArray()) lay += (lay.empty() ? "" : ", ") + l.getString();
		r["instructions"] = std::string(
			"ARCL (AI Retro Computer Laboratory) server for openMSX, machine 'msx' "
			"(ARCL spec v0.6, unified profile). Observe -> Think -> Act: the machine does "
			"not run while you think. It starts paused; advance it with arcl_run (frames = "
			"VDP frames, ~60 or ~50 per second), look with arcl_screenshot, act with the "
			"input tools. Every reply carries machine, frame, state and running; tools "
			"that advance the machine also return frames_used and stop_reason. "
			"Addresses: integers or hex strings with 0x, $, # or h. Layers enabled: ") + lay + ".";
		if (isRequest) sendResult(id, r);
		return;
	}
	if (method.starts_with("notifications/")) {
		return;
	}
	if (method == "ping") {
		if (isRequest) sendResult(id, Json::object());
		return;
	}
	if (method == "tools/list") {
		Json r = Json::object();
		r["tools"] = toolList();
		if (isRequest) sendResult(id, r);
		return;
	}
	if (method == "tools/call") {
		const std::string& name = params["name"].getString();
		const auto& rawArgs = params["arguments"];
		// unknown / not exposed tool, wrongly typed arguments: JSON-RPC -32602
		auto it = std::ranges::find(tools, name, &ToolDef::name);
		if (it == tools.end()) {
			if (isRequest) sendError(id, -32602, "Unknown tool: " + name);
			return;
		}
		if (!layerEnabled(it->layer)) {
			if (isRequest) sendError(id, -32602, "Tool " + name + " is not exposed: it is in layer l" +
			                         std::to_string(it->layer) + ", which is not enabled (-mcp-layers)");
			return;
		}
		if (!rawArgs.isNull() && !rawArgs.isObject()) {
			if (isRequest) sendError(id, -32602, "Invalid params: 'arguments' must be an object");
			return;
		}
		Json args = rawArgs.isObject() ? rawArgs : Json::object();
		if (auto bad = checkArgTypes(it->inputSchema, args)) {
			if (isRequest) sendError(id, -32602, "Invalid params: " + *bad);
			return;
		}
		Json reqId = id;
		callTool(name, args, [this, reqId](Json result, bool isError) {
			Json content = Json::array();
			// images first, then the JSON text
			if (result.has("_images")) {
				for (const auto& img : result["_images"].getArray()) {
					Json c = Json::object();
					c["type"] = "image";
					c["mimeType"] = "image/png";
					c["data"] = img;
					content.push(c);
				}
				result.obj().erase("_images");
			}
			Json text = Json::object();
			text["type"] = "text";
			text["text"] = result.dump();
			content.push(text);
			Json r = Json::object();
			r["content"] = content;
			r["structuredContent"] = result;
			r["isError"] = isError;
			sendResult(reqId, r);
		});
		return;
	}
	if (isRequest) sendError(id, -32601, "Method not found: " + method);
}

// --- machine access ---------------------------------------------------------

MSXMotherBoard* ArclMcpServer::board()
{
	return reactor.getMotherBoard();
}

VDP* ArclMcpServer::vdp()
{
	auto* b = board();
	return b ? dynamic_cast<VDP*>(b->findDevice("VDP")) : nullptr;
}

int ArclMcpServer::frame()
{
	auto* v = vdp();
	return v ? v->getFrameCount() : -1;
}

std::string ArclMcpServer::tcl(std::string_view cmd)
{
	try {
		return std::string(reactor.getGlobalCommandController().executeCommand(
			std::string(cmd)).getString());
	} catch (CommandException& e) {
		throw ArclError(e.getMessage());
	}
}

void ArclMcpServer::breakNow()
{
	if (!MSXCPUInterface::isBreaked() && board()) {
		tcl("debug break");
	}
}

bool ArclMcpServer::isStopped()
{
	if (MSXCPUInterface::isBreaked()) return true;
	auto p = tcl("set pause");
	return p == "true" || p == "on" || p == "1";
}

std::string ArclMcpServer::stateName()
{
	// (spec 12.2: "paused" or "running"; a reply is never sent in the
	// middle of a time-advancing call)
	if (wait && !waitFinished) return "running";
	return isStopped() ? "paused" : "running";
}

Json ArclMcpServer::withCommon(Json result)
{
	if (!result.isObject()) {
		Json r = Json::object();
		r["value"] = result;
		result = r;
	}
	result["machine"] = MACHINE;
	result["frame"] = frame();
	auto st = stateName();
	result["state"] = st;
	result["running"] = (st == "running");
	return result;
}

bool ArclMcpServer::layerEnabled(int layer) const
{
	return layer == LAYER_CONTROL || layers.contains(layer);
}

// --- time control -----------------------------------------------------------

void ArclMcpServer::runFrames(int maxFrames, std::function<std::optional<std::string>()> pred,
                              std::function<void(const std::string& reason, int used)> done,
                              bool untilBreak)
{
	if (!board() || !vdp()) throw ArclError("no machine", "internal");
	if (pred) {
		if (auto r = pred()) { done(*r, 0); return; }
	}
	if (maxFrames <= 0) { done("frames", 0); return; }

	freeRunBreak = false;
	if (loadedPicture) loadedPictureOld = true; // frames are drawn again from here
	wait.emplace();
	wait->maxFrames = maxFrames;
	wait->startFrame = 0; // counts ticks (frame starts passed)
	wait->pred = std::move(pred);
	wait->done = std::move(done);
	wait->untilBreak = untilBreak; // spec 12.3: only when asked for
	waitFinished = false;
	wait->prevThrottle = tcl("set throttle");
	tcl("set throttle off");
	tcl("set pause off");
	scheduleTick();
	if (MSXCPUInterface::isBreaked()) tcl("debug cont");
}

void ArclMcpServer::scheduleTick()
{
	auto* v = vdp();
	auto* b = board();
	EmuTime now = b->getCurrentTime();
	EmuTime target = v->getFrameStartTime() + v->getFrameDuration()
	               + VDP::VDPClock::duration(1);
	if (target <= now) target = now + v->getFrameDuration();
	double delta = (target - now).toDouble();
	char buf[64];
	snprintf(buf, sizeof(buf), "after time %.12f __arcl_tick", delta);
	wait->afterId = tcl(buf);
}

void ArclMcpServer::tick()
{
	// inside the emulation, at the start of a frame
	if (!wait || waitFinished) return;
	++wait->startFrame;
	std::optional<std::string> reason;
	if (wait->pred) reason = wait->pred();
	if (!reason && wait->startFrame >= wait->maxFrames) reason = "frames";
	if (!reason) {
		scheduleTick();
		return;
	}
	waitFinished = true;
	breakNow();
	try {
		tcl("set throttle " + (wait->prevThrottle.empty() ? std::string("on") : wait->prevThrottle));
	} catch (...) {}
	stopReason = *reason;
	execute("\x01stopped"); // finish in the main loop, outside the emulation
}

void ArclMcpServer::finishWait()
{
	if (!wait || !waitFinished) return;
	auto w = std::move(*wait);
	wait.reset();
	waitFinished = false;
	try {
		w.done(stopReason, w.startFrame);
	} catch (std::exception& e) {
		std::cerr << "ARCL: " << e.what() << '\n';
	}
}

// --- tool registry ----------------------------------------------------------

static Json schema(std::string_view s)
{
	return Json::parse(s);
}

void ArclMcpServer::registerTools()
{
	auto add = [&](std::string name, int layer, std::string category, std::string desc,
	               std::string_view sch, std::function<void(const Json&, Reply)> h) {
		std::string layerName = (layer == LAYER_CONTROL) ? "Control" : "L" + std::to_string(layer);
		tools.push_back(ToolDef{
			std::move(name), layer, category,
			"Common (arcl). " + category + ", " + layerName + ". " + desc,
			schema(sch), std::move(h)});
	};

	// Control
	add("arcl_run", LAYER_CONTROL, "Control",
	    "Advances the machine by 'frames' VDP frames (default 1) at host speed and stops "
	    "exactly at a frame start; returns stop_reason (frames / text_match / breakpoint) "
	    "and frames_used. With L1, 'text_match' stops earlier when that text newly appears "
	    "on the text screen (text already there does not count). With L2 and "
	    "'until_break' true, a breakpoint / watchpoint hit stops it at once (instruction "
	    "exact) with a 'break' report; without until_break hits do not stop it. "
	    "Synchronous: the reply comes when the machine has stopped.",
	    R"J({"type":"object","properties":{"frames":{"type":"integer","minimum":1,"description":"frames to run (the most, with a stop condition)"},"text_match":{"type":"string","description":"L1: stop when this text appears on the console"},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(}})J",
	    [this](const Json& a, Reply r) { toolRun(a, std::move(r)); });
	add("arcl_pause", LAYER_CONTROL, "Control",
	    "Stops the machine now (CPU break). Use it to think while continuously running. "
	    "When free running already stopped at a breakpoint / watchpoint hit, the reply "
	    "carries that hit as 'break'.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) {
		    breakNow();
		    Json p = Json::object();
		    if (freeRunBreak) p["break"] = lastHit;
		    r(withCommon(p), false);
	    });
	add("arcl_resume", LAYER_CONTROL, "Control",
	    "Runs the machine continuously in real time (until arcl_pause or arcl_run). A "
	    "breakpoint / watchpoint hit stops it like a debugger (state paused); arcl_status "
	    "and arcl_pause then carry the hit as 'break'.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) {
		    freeRunBreak = false;
		    if (loadedPicture) loadedPictureOld = true;
		    tcl("set throttle on");
		    tcl("set pause off");
		    if (MSXCPUInterface::isBreaked()) tcl("debug cont");
		    r(withCommon(Json::object()), false);
	    });
	add("arcl_status", LAYER_CONTROL, "Control",
	    "Execution state, frame number, machine id ('msx'), machine configuration, VDP, "
	    "video source and enabled layers.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolStatus(std::move(r)); });
	add("arcl_reset", LAYER_CONTROL, "Control",
	    "Resets the MSX (the frame number restarts at 0). The execution state is kept.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) {
		    bool stopped = isStopped();
		    freeRunBreak = false;
		    tcl("reset");
		    if (stopped) breakNow();
		    reinstallBreakpoints();
		    r(withCommon(Json::object()), false);
	    });
	add("arcl_save_state", LAYER_CONTROL, "Control",
	    "Saves the whole machine state. 'slot': a name ([A-Za-z0-9_-], up to 64), kept as "
	    "a file in openMSX's savestates folder (survives the process; the same name "
	    "overwrites); or 'path': a file under the MCP root (-mcp-root). Give one of the two. "
	    "Returns slot and path.",
	    R"J({"type":"object","properties":{"slot":{"type":"string","pattern":"^[A-Za-z0-9_-]{1,64}$","description":"state name"},"path":{"type":"string","description":"file under the MCP root instead of a slot"}}})J",
	    [this](const Json& a, Reply r) { toolSaveState(a, std::move(r)); });
	add("arcl_load_state", LAYER_CONTROL, "Control",
	    "Restores a state saved with arcl_save_state ('slot' or 'path'); 'frame' returns to "
	    "the saved value, breakpoints stay, held keys are cleared. The execution state "
	    "(paused/running) is kept.",
	    R"J({"type":"object","properties":{"slot":{"type":"string","pattern":"^[A-Za-z0-9_-]{1,64}$","description":"state name"},"path":{"type":"string","description":"file under the MCP root instead of a slot"}}})J",
	    [this](const Json& a, Reply r) { toolLoadState(a, std::move(r)); });

	// L0
	add("arcl_screenshot", 0, "Observation",
	    "The current frame as PNG (raw MSX output incl. border: 320x240, or 640x480 for "
	    "512-dot / interlaced modes). Crop with x/y/w/h (frame coordinates) and enlarge "
	    "with integer 'scale' (nearest neighbour only). 'grid' draws cell boundaries every "
	    "N frame pixels (e.g. 8). 'path' also saves the PNG under the MCP root, "
	    "'inline'=false leaves the image out of the reply. Does not advance the machine. "
	    "Shows the active video source (see arcl_status).",
	    R"J({"type":"object","properties":{"x":{"type":"integer","minimum":0},"y":{"type":"integer","minimum":0},"w":{"type":"integer","minimum":1},"h":{"type":"integer","minimum":1},"scale":{"type":"integer","minimum":1,"maximum":16},"grid":{"type":["integer","boolean"],"minimum":0},"path":{"type":"string"},"inline":{"type":"boolean"}}})J",
	    [this](const Json& a, Reply r) { toolScreenshot(a, std::move(r)); });
	add("arcl_key", 0, "Action",
	    "MSX keyboard key(s): action press / release / tap (default). 'tap' holds the "
	    "key(s) for exactly 'frames' frames (default 1) while the machine runs, then "
	    "releases them (frames_used == frames). Names are case-insensitive (replies use "
	    "lower case): a-z, 0-9, return (enter), space, escape (esc), backspace (bs), tab, "
	    "shift, ctrl, up, down, left, right, home, insert (ins), delete (del), f1-f10 "
	    "(f6-f10 = shift+f1-f5), the symbol keys (minus, equal, comma, "
	    "period, slash, semicolon, colon, at, leftbracket, rightbracket, backslash, caret, "
	    "underscore; SHIFT + a key where the layout has none of its own), MSX keys graph, code (kana), caps, stop, select, kp0-kp9, kp* kp+ "
	    "kp/ kp- kp, kp., or 'row,bit' of the key matrix. A list is a combination. Use "
	    "arcl_type for text. Pressed keys stay pressed across arcl_run.",
	    R"J({"type":"object","properties":{"key":{"oneOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},"action":{"type":"string","enum":["press","release","tap"]},"frames":{"type":"integer","minimum":1,"description":"tap length (default 1)"},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(},"required":["key"]})J",
	    [this](const Json& a, Reply r) { toolKey(a, std::move(r)); });
	add("arcl_type", 0, "Action",
	    "Types a text with the keyboard (openMSX 'type': the machine's keyboard layout, "
	    "'\\n' is RETURN; hiragana on Japanese machines). Advances the machine until all "
	    "characters are typed and returns typed, dropped (characters the layout cannot "
	    "type) and frames_used. 'frames': frames per character (default ~4).",
	    R"J({"type":"object","properties":{"text":{"type":"string"},"frames":{"type":"integer","minimum":1,"description":"frames per character"},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(},"required":["text"]})J",
	    [this](const Json& a, Reply r) { toolType(a, std::move(r)); });
	add("arcl_mouse", 0, "Action",
	    "MSX mouse in joystick port 'port' (0 = A, default; 1 = B; plugged "
	    "automatically). action move (default without button; does not advance time): "
	    "move by dx/dy (MSX mouse units, + = right / down); press / release / tap (default "
	    "with a button) a button (left / right); 'tap' holds it for 'frames' frames "
	    "(default 1) while the machine runs.",
	    R"J({"type":"object","properties":{"action":{"type":"string","enum":["move","press","release","tap"]},"dx":{"type":"integer"},"dy":{"type":"integer"},"button":{"type":"string","enum":["left","right"]},"frames":{"type":"integer","minimum":1},"port":{"type":["integer","string"],"description":"0 = port A (default), 1 = port B; \"A\" / \"B\" also accepted"},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(}})J",
	    [this](const Json& a, Reply r) { toolMouse(a, std::move(r)); });
	add("arcl_joypad", 0, "Action",
	    "MSX joystick in port 'port' (0 = A, default; 1 = B; plugged automatically): "
	    "'button' up / down / left / right / a / b (a list for several) with action press "
	    "/ release / tap (default; held for 'frames' frames, default 1).",
	    R"J({"type":"object","properties":{"port":{"type":"integer","enum":[0,1]},"button":{"oneOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},"action":{"type":"string","enum":["press","release","tap"]},"frames":{"type":"integer","minimum":1},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(},"required":["button"]})J",
	    [this](const Json& a, Reply r) { toolJoypad(a, std::move(r)); });
	add("arcl_clear_input", 0, "Action",
	    "Releases all keys, joystick buttons and mouse buttons (the inputs given by ARCL; "
	    "keys pressed on the host keyboard stay as they are).",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolClearInput(std::move(r)); });
	add("arcl_input_state", 0, "Observation",
	    "The inputs held now: 'keys' (keys pressed by ARCL, canonical names), "
	    "'matrix_keys' (all keys down in the MSX key matrix), 'joypad' (held buttons per "
	    "port, index = port), 'mouse' ({port, buttons} or null), and whether 'type' is "
	    "still typing.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolInputState(std::move(r)); });
	add("arcl_input_macro", 0, "Action",
	    "Runs a timeline in one call: 'steps' is a list of {\"tool\": \"arcl_key\", "
	    "\"args\": {...}} with the same arguments as the single tools (arcl_key, "
	    "arcl_type, arcl_mouse, arcl_joypad, arcl_clear_input, arcl_run, "
	    "arcl_screenshot, arcl_input_state, arcl_console_read). All steps are checked "
	    "first (a bad one: nothing runs, steps_completed 0). Then it stops at the first "
	    "failing step (failed_step, error; nothing is rolled back). Replies "
	    "steps_completed, frames_used (total) and results (each step's reply). "
	    "'until_break' applies to every step; a hit ends the timeline (stop_reason "
	    "'breakpoint'). Limits: 256 steps, 36000 frames.",
	    R"J({"type":"object","properties":{"steps":{"type":"array","items":{"type":"object","properties":{"tool":{"type":"string"},"args":{"type":"object"}},"required":["tool"]}},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(},"required":["steps"]})J",
	    [this](const Json& a, Reply r) { toolInputMacro(a, std::move(r)); });

	add("arcl_audio_record", 0, "Observation",
	    "Records the machine's mixed sound output while advancing 'frames' frames "
	    "(required). Returns frames_used, peak and rms (0..1), silent, first_sound_sample "
	    "(index of the first sample that differs from silence; null when silent), rate "
	    "(samples per second) and samples. 'path' also saves it as a WAV file under the "
	    "MCP root (-mcp-root).",
	    R"J({"type":"object","properties":{"frames":{"type":"integer","minimum":1,"description":"frames to record"},"path":{"type":"string","description":"save as WAV (name ending in .wav) under the MCP root"},"until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"}},"required":["frames"]})J",
	    [this](const Json& a, Reply r) { toolAudioRecord(a, std::move(r)); });

	// L1
	add("arcl_console_read", 1, "Observation",
	    "The text screen (SCREEN 0 width 40/80, SCREEN 1) as UTF-8 'lines' (and 'text'), "
	    "read from VRAM with the machine's character set, and the BIOS cursor {row, col} "
	    "(0-based). Fails (unsupported) in graphic modes.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolConsoleRead(std::move(r)); });
	add("arcl_command", 1, "Action",
	    "Types 'command' + RETURN at the BASIC / MSX-DOS prompt, runs until the prompt "
	    "comes back (at most 'frames', default 600) and returns the output lines. "
	    "The prompt is the one on screen before typing ('Ok', 'A>') unless 'prompt' is "
	    "given. Same as arcl_type + arcl_run(text_match) + arcl_console_read.",
	    R"J({"type":"object","properties":{"command":{"type":"string"},"prompt":{"type":"string"},"frames":{"type":"integer","minimum":1,"description":"the most frames to wait for the prompt"},)J" R"J("until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"})J" R"J(},"required":["command"]})J",
	    [this](const Json& a, Reply r) { toolCommand(a, std::move(r)); });

	// L2
	add("arcl_registers", 2, "Observation",
	    "Z80 registers (AF BC DE HL, the alternate set, IX IY SP PC I R IM IFF) as \"0x\" "
	    "hex, the decoded flags and the instruction at PC.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolRegisters(std::move(r)); });
	add("arcl_write_registers", 2, "Action",
	    "Writes the given registers only (others unchanged): e.g. {\"registers\": "
	    "{\"pc\": \"0x4000\", \"a\": 5}}. Names as in arcl_registers plus 8-bit ones "
	    "(a f b c d e h l, ixh ixl iyh iyl).",
	    R"J({"type":"object","properties":{"registers":{"type":"object"}},"required":["registers"]})J",
	    [this](const Json& a, Reply r) { toolWriteRegisters(a, std::move(r)); });
	add("arcl_read_mem", 2, "Observation",
	    "Reads 'length' bytes (max 4096) at 'address' (integer, or hex string \"0x4000\" "
	    "/ \"$4000\" / \"#4000\" / \"4000h\"). 'space' is an openMSX debuggable: 'memory' "
	    "(default, what the Z80 sees with the current slot selection), 'VRAM', "
	    "'physical VRAM', 'ioports', 'slotted memory', ... Returns 'data' (lower-case "
	    "hex) and a 16-bytes-per-line 'dump'.",
	    R"J({"type":"object","properties":{"address":{"type":["integer","string"]},"length":{"type":"integer","minimum":1,"maximum":4096},"space":{"type":"string"}},"required":["address"]})J",
	    [this](const Json& a, Reply r) { toolReadMem(a, std::move(r)); });
	add("arcl_write_mem", 2, "Action",
	    "Writes bytes at 'address': 'data' is a hex string (\"3e01c9\"). 'space' as in "
	    "arcl_read_mem (default 'memory'; ROM areas ignore writes).",
	    R"J({"type":"object","properties":{"address":{"type":["integer","string"]},"data":{"type":["string","array"]},"space":{"type":"string"}},"required":["address","data"]})J",
	    [this](const Json& a, Reply r) { toolWriteMem(a, std::move(r)); });
	add("arcl_disasm", 2, "Observation",
	    "Disassembles 'count' (default 16, max 256) Z80 instructions from 'address' "
	    "(default PC), as the CPU sees memory now.",
	    R"J({"type":"object","properties":{"address":{"type":["integer","string"]},"count":{"type":"integer","minimum":1,"maximum":256}}})J",
	    [this](const Json& a, Reply r) { toolDisasm(a, std::move(r)); });
	add("arcl_stack", 2, "Observation",
	    "SP and the 'count' (default 8, max 64) 16-bit words on the stack.",
	    R"J({"type":"object","properties":{"count":{"type":"integer","minimum":1,"maximum":64}}})J",
	    [this](const Json& a, Reply r) { toolStack(a, std::move(r)); });
	add("arcl_breakpoint", 2, "Action",
	    "Breakpoints and watchpoints: action add / remove / clear / list. type exec "
	    "(default) / read / write / access, 'address' and 'length' (default 1) give the "
	    "range, 'space' memory (default) or io (I/O ports, read/write/access). add returns "
	    "'id', remove takes it. A hit stops a time-advancing tool called with until_break "
	    "at once, with stop_reason 'breakpoint' and 'break' {id, type, pc, address, size, "
	    "value, is_write, description}. Watchpoints see the Z80's accesses only (not the "
	    "VDP command engine or Geo3D writing VRAM); a read watchpoint on code also fires "
	    "on instruction fetches.",
	    R"J({"type":"object","properties":{"action":{"type":"string","enum":["add","remove","clear","list"]},"type":{"type":"string","enum":["exec","read","write","access"]},"address":{"type":["integer","string"]},"length":{"type":"integer","minimum":1,"maximum":65536},"space":{"type":"string","enum":["memory","io"]},"id":{"type":"integer"}},"required":["action"]})J",
	    [this](const Json& a, Reply r) { toolBreakpoint(a, std::move(r)); });
	add("arcl_step", 2, "Action",
	    "Executes 'count' (default 1, max 1000) Z80 instructions and stops (stop_reason "
	    "'step'). 'over' true runs a CALL / RST / block instruction / HALT to its end as "
	    "one step (at most 'frames', default 600). With until_break a breakpoint / "
	    "watchpoint hit on the way ends it with stop_reason 'breakpoint' and 'break'. "
	    "Returns the registers after the step.",
	    R"J({"type":"object","properties":{"count":{"type":"integer","minimum":1,"maximum":1000},"over":{"type":"boolean"},"frames":{"type":"integer","minimum":1,"description":"the most frames a step over may run"},"until_break":{"type":"boolean","description":"stop at a breakpoint / watchpoint hit (L2); default false"}}})J",
	    [this](const Json& a, Reply r) { toolStep(a, std::move(r)); });
}

Json ArclMcpServer::toolList() const
{
	Json list = Json::array();
	for (const auto& t : tools) {
		if (!layerEnabled(t.layer)) continue;
		Json d = Json::object();
		d["name"] = t.name;
		std::string desc = t.description;
		if (t.name == "arcl_run" && !layerEnabled(1)) {
			desc += " (text_match needs l1, which is not enabled.)";
		}
		d["description"] = desc;
		d["inputSchema"] = t.inputSchema;
		list.push(d);
	}
	return list;
}

void ArclMcpServer::callTool(const std::string& name, const Json& args, Reply reply)
{
	auto it = std::ranges::find(tools, name, &ToolDef::name);
	auto fail = [&](const std::string& code, const std::string& msg) {
		Json e = Json::object();
		e["error"] = errorObject(code, msg);
		reply(withCommon(e), true);
	};
	if (it == tools.end()) { fail("bad_argument", "unknown tool: " + name); return; }
	if (!layerEnabled(it->layer)) {
		fail("layer_disabled", name + " is in layer l" + std::to_string(it->layer) +
		     ", which is not enabled (-mcp-layers)");
		return;
	}
	try {
		it->handler(args, [this, reply](Json result, bool isError) {
			if (at(result, "stop_reason").getString() == "breakpoint" && !result.has("break")) {
				result["break"] = lastHit;
			}
			reply(withCommon(std::move(result)), isError);
		});
	} catch (ArclError& e) {
		fail(e.code, e.what());
	} catch (std::exception& e) {
		fail("internal", e.what());
	} catch (MSXException& e) {
		fail("internal", std::string(e.getMessage()));
	}
}

// 'until_break' (spec 12.3): false unless given. Without L2 there can be no
// breakpoints, so true is accepted and changes nothing.
static bool untilBreakArg(const Json& args)
{
	return args["until_break"].getBool(false);
}

// The number of times 'text' occurs on the text screen (0 in graphic modes).
static int countText(const std::vector<std::string>& lines, const std::string& text)
{
	int n = 0;
	for (const auto& l : lines) {
		for (size_t p = l.find(text); p != std::string::npos; p = l.find(text, p + 1)) ++n;
	}
	return n;
}

// --- Control tools ----------------------------------------------------------

// frames argument of a time-advancing tool (spec 12.3), 'alias' is the old name
static int framesArg(const Json& args, int def, const char* alias = nullptr)
{
	const Json* f = &args["frames"];
	if (f->isNull() && alias) f = &args[alias];
	if (f->isNull()) return def;
	if (!f->isNumber()) throw ArclError("frames: give an integer");
	int64_t n = f->getInt();
	if (n < 1) throw ArclError("frames: at least 1");
	if (n > MAX_RUN_FRAMES) {
		throw ArclError("frames: at most " + std::to_string(MAX_RUN_FRAMES), "limit_exceeded");
	}
	return int(n);
}

void ArclMcpServer::toolRun(const Json& args, Reply reply)
{
	int frames = framesArg(args, 1);
	std::function<std::optional<std::string>()> pred;
	auto text = args["text_match"].getString();
	if (!text.empty()) {
		if (!layerEnabled(1)) throw ArclError("text_match needs layer l1 (-mcp-layers)", "layer_disabled");
		// spec 12.3: only text that appears after the call: the number of
		// occurrences on the screen has to go up from one frame to the next
		// (text already there, or scrolling, does not match)
		std::string why;
		auto c0 = readConsole(why);
		auto last = std::make_shared<int>(c0 ? countText(c0->lines, text) : 0);
		pred = [this, text, last]() -> std::optional<std::string> {
			std::string w;
			auto c = readConsole(w);
			int n = c ? countText(c->lines, text) : 0;
			bool more = n > *last;
			*last = n;
			if (more) return "text_match";
			return std::nullopt;
		};
	}
	bool untilBreak = untilBreakArg(args);
	runFrames(frames, std::move(pred), [this, reply](const std::string& reason, int used) {
		Json r = Json::object();
		r["stop_reason"] = reason;
		r["frames_used"] = used;
		if (reason == "breakpoint") r["break"] = lastHit;
		reply(r, false);
	}, untilBreak);
}

void ArclMcpServer::toolStatus(Reply reply)
{
	Json r = Json::object();
	r["arcl_spec"] = ARCL_SPEC;
	Json server = Json::object();
	server["name"] = "openmsx-arcl";
	server["version"] = std::string(Version::full());
	r["server"] = server;
	if (auto* b = board()) {
		r["machine_id"] = std::string(b->getMachineID());
		r["machine_config"] = std::string(b->getMachineName());
		r["emu_time"] = b->getCurrentTime().toDouble();
		if (auto* kb = b->getKeyboard()) r["typing"] = kb->isTyping();
	}
	if (auto* v = vdp()) {
		r["vdp"] = v->isV9968() ? "V9968" : v->hasYJK() ? "V9958"
		         : v->isMSX1VDP() ? "TMS99xx" : "V9938";
		r["fps"] = v->isPalTiming() ? 50 : 60;
	}
	{
		// the current source frame (what arcl_screenshot crops from)
		unsigned W = 320, H = 240;
		if (auto* layer = dynamic_cast<VideoLayer*>(reactor.getDisplay().findActiveLayer())) {
			unsigned w = 0, h = 0;
			if (loadedPicture && !loadedPictureOld) { W = loadedPicture->w; H = loadedPicture->h; }
			else if (!layer->getRawFrame(std::nullopt, w, h).empty()) { W = w; H = h; }
		}
		Json scr = Json::object();
		scr["width"] = W;
		scr["height"] = H;
		r["screen"] = scr;
	}
	{
		Json f = Json::array();
		f.push("exact_break");  // hits stop at the instruction
		f.push("named_states"); // arcl_save_state slot names
		f.push("state_paths");  // ... and host paths under -mcp-root
		f.push("audio");        // arcl_audio_record
		r["features"] = f;
	}
	try { r["video_source"] = tcl("set videosource"); } catch (...) {}
	try { r["throttle"] = tcl("set throttle"); } catch (...) {}
	if (layerEnabled(2)) {
		r["breakpoints"] = int64_t(breakpoints.size());
		if (!lastHit.isNull()) r["last_break"] = lastHit;
	}
	// spec 12.3: free running stopped at this hit (until time advances again)
	if (freeRunBreak) r["break"] = lastHit;
	r["layers"] = layerNames(layers);
	r["openmsx_log"] = stdio.logDestination(); // where openMSX's own messages go
	r["reproducible"] =
		"Same state (arcl_load_state) + arcl_run / tap with the same inputs at the same "
		"frames gives the same frames. Not reproducible: inputs while running "
		"continuously (arcl_resume), host keyboard/mouse, real-time clock of the host.";
	reply(r, false);
}

// --- save states (spec 12.9) ----------------------------------------------

// The state file: (slot name or "", file). 'slot' (old name 'name') or 'path'.
std::pair<std::string, std::string> ArclMcpServer::stateFile(const Json& args)
{
	const Json* slotArg = &args["slot"];
	if (slotArg->isNull()) slotArg = &args["name"]; // (old name)
	bool hasSlot = !slotArg->isNull(), hasPath = args.has("path");
	if (hasSlot == hasPath) throw ArclError("give either 'slot' (a name) or 'path'");
	if (hasPath) {
		if (!args["path"].isString()) throw ArclError("path: give a string");
		return {"", resolvePath(args["path"].getString())};
	}
	if (!slotArg->isString()) throw ArclError("slot: give a name ([A-Za-z0-9_-], up to 64 characters)");
	const auto& name = slotArg->getString();
	if (name.empty() || name.size() > 64 || !std::ranges::all_of(name, [](char c) {
		    return isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; })) {
		throw ArclError("slot: use 1 to 64 letters, digits, '_' and '-'");
	}
	// openMSX's own savestates folder (the one 'savestate NAME' uses)
	auto dir = tcl("file normalize $::env(OPENMSX_USER_DATA)/../savestates");
	return {name, (std::filesystem::path(dir) / (name + ".oms")).make_preferred().string()};
}

// The picture of a state: kept next to the state file ("<file>.arclpic"),
// raw RGBA, so that arcl_screenshot works right after arcl_load_state.
static constexpr std::string_view PIC_MAGIC = "ARCLPIC1";

static void savePicture(const std::string& file, unsigned w, unsigned h, const std::vector<uint32_t>& px)
{
	std::ofstream out(file + ".arclpic", std::ios::binary | std::ios::trunc);
	if (!out) return;
	uint32_t dims[2] = {w, h};
	out.write(PIC_MAGIC.data(), std::streamsize(PIC_MAGIC.size()));
	out.write(reinterpret_cast<const char*>(dims), sizeof(dims));
	out.write(reinterpret_cast<const char*>(px.data()), std::streamsize(px.size() * sizeof(uint32_t)));
}

static std::optional<std::tuple<unsigned, unsigned, std::vector<uint32_t>>> loadPicture(const std::string& file)
{
	std::ifstream in(file + ".arclpic", std::ios::binary);
	if (!in) return std::nullopt;
	std::string magic(PIC_MAGIC.size(), '\0');
	uint32_t dims[2] = {0, 0};
	in.read(magic.data(), std::streamsize(magic.size()));
	in.read(reinterpret_cast<char*>(dims), sizeof(dims));
	if (!in || magic != PIC_MAGIC || dims[0] == 0 || dims[1] == 0 || dims[0] > 4096 || dims[1] > 4096) {
		return std::nullopt;
	}
	std::vector<uint32_t> px(size_t(dims[0]) * dims[1]);
	in.read(reinterpret_cast<char*>(px.data()), std::streamsize(px.size() * sizeof(uint32_t)));
	if (!in) return std::nullopt;
	return std::tuple{dims[0], dims[1], std::move(px)};
}

void ArclMcpServer::toolSaveState(const Json& args, Reply reply)
{
	auto [slot, file] = stateFile(args);
	if (!board()) throw ArclError("no machine", "internal");
	if (!slot.empty()) {
		file = tcl(makeTclList("savestate", slot).getString()); // (+ a thumbnail PNG)
	} else {
		std::error_code ec;
		auto parent = std::filesystem::path(file).parent_path();
		if (!parent.empty()) std::filesystem::create_directories(parent, ec);
		tcl(makeTclList("store_machine", tcl("machine"), file).getString());
	}
	// the picture shown now (or the one of the state loaded before, if no
	// frame has been drawn since)
	std::error_code ec;
	std::filesystem::remove(file + ".arclpic", ec);
	unsigned W = 0, H = 0;
	std::vector<uint32_t> px;
	if (!(loadedPicture && !loadedPictureOld)) {
		if (auto* layer = dynamic_cast<VideoLayer*>(reactor.getDisplay().findActiveLayer())) {
			px = layer->getRawFrame(std::nullopt, W, H);
		}
	}
	if (!px.empty()) {
		savePicture(file, W, H, px);
	} else if (loadedPicture) {
		savePicture(file, loadedPicture->w, loadedPicture->h, loadedPicture->pixels);
	}
	Json r = Json::object();
	if (!slot.empty()) r["slot"] = slot;
	r["path"] = file;
	reply(r, false);
}

void ArclMcpServer::toolLoadState(const Json& args, Reply reply)
{
	auto [slot, file] = stateFile(args);
	freeRunBreak = false;
	std::error_code ec;
	if (!std::filesystem::is_regular_file(file, ec)) {
		throw ArclError(slot.empty() ? "no state file " + file : "no saved state in slot '" + slot + "'",
		                "not_found");
	}
	bool stopped = isStopped();
	try {
		if (!slot.empty()) {
			tcl(makeTclList("loadstate", slot).getString());
		} else {
			auto newId = tcl(makeTclList("restore_machine", file).getString());
			auto cur = tcl("machine");
			if (!cur.empty()) tcl(makeTclList("delete_machine", cur).getString());
			tcl(makeTclList("activate_machine", newId).getString());
		}
	} catch (ArclError& e) {
		throw ArclError(std::string("cannot load the state: ") + e.what(), "bad_argument");
	}
	// The restored keyboard matrix is the saved one: what is down in it is
	// held, so that it is reported and can be released.
	heldKeys.clear();
	for (int row = 0; row <= 10; ++row) {
		int v = 0xFF;
		try { v = std::stoi(tcl("debug read keymatrix " + std::to_string(row))); } catch (...) {}
		for (int bit = 0; bit < 8; ++bit) {
			if (!(v & (1 << bit))) heldKeys[keyName(row, bit)] = {KeyPos{row, bit}};
		}
	}
	if (auto* v = vdp()) v->drawLoadedFrame();
	if (stopped) breakNow();
	reinstallBreakpoints(); // the debugger state belongs to the old machine
	loadedPicture.reset();
	loadedPictureOld = false;
	if (auto pic = loadPicture(file)) {
		auto& [w, h, px] = *pic;
		loadedPicture = Picture{w, h, std::move(px)};
	}
	Json r = Json::object();
	if (!slot.empty()) r["slot"] = slot;
	r["path"] = file;
	reply(r, false);
}

// --- L0 ---------------------------------------------------------------------

std::string ArclMcpServer::resolvePath(const std::string& path)
{
	// The same rules on every OS (so a path that works on Linux also works
	// on Windows): relative, '/' as separator, no '..', no drive letters /
	// alternate data streams (':'), no '\', no Windows device names.
	namespace fs = std::filesystem;
	auto bad = [](std::string_view why) -> ArclError {
		return ArclError("path " + std::string(why) +
		                 " (give a relative path with '/' under the MCP root, -mcp-root)", "path_denied");
	};
	if (path.empty()) throw bad("is empty");
	if (path.find('\0') != std::string::npos) throw bad("contains NUL");
	if (path[0] == '/') throw bad("must be relative");
	if (path.find(':') != std::string::npos) throw bad("must not contain ':'");
	if (path.find('\\') != std::string::npos) throw bad("must not contain '\\'");
	size_t start = 0;
	while (start <= path.size()) {
		size_t end = path.find('/', start);
		if (end == std::string::npos) end = path.size();
		std::string part = path.substr(start, end - start);
		if (part == "..") throw bad("must not contain '..'");
		if (!part.empty() && part != "." && (part.back() == ' ' || part.back() == '.')) {
			throw bad("components must not end in ' ' or '.'");
		}
		std::string stem = part.substr(0, part.find('.'));
		for (auto& c : stem) c = char(toupper(static_cast<unsigned char>(c)));
		static constexpr std::array<std::string_view, 4> devices = {"CON", "PRN", "AUX", "NUL"};
		bool device = std::ranges::find(devices, stem) != devices.end() ||
			(stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) &&
			 stem[3] >= '0' && stem[3] <= '9');
		if (device) throw bad("names a Windows device ('" + part + "')");
		start = end + 1;
	}
	fs::path root = config().root.empty() ? fs::current_path() : fs::path(config().root);
	return (root / fs::path(path)).make_preferred().string();
}

void ArclMcpServer::toolScreenshot(const Json& args, Reply reply)
{
	// arguments first: a bad path is refused whatever the video state
	std::string savePath;
	if (args.has("path")) savePath = resolvePath(args["path"].getString());
	auto* layer = dynamic_cast<VideoLayer*>(reactor.getDisplay().findActiveLayer());
	if (!layer) throw ArclError("no video output (renderer)", "unsupported");
	unsigned W = 0, H = 0;
	std::vector<uint32_t> pixels;
	if (loadedPicture && !loadedPictureOld) {
		// right after arcl_load_state: the picture saved with the state
		W = loadedPicture->w; H = loadedPicture->h;
		pixels = loadedPicture->pixels;
	} else {
		pixels = layer->getRawFrame(std::nullopt, W, H);
		if (!pixels.empty()) {
			loadedPicture.reset();
		} else if (loadedPicture) {
			// (running since the load, but no frame drawn yet)
			W = loadedPicture->w; H = loadedPicture->h;
			pixels = loadedPicture->pixels;
		}
	}
	if (pixels.empty()) {
		throw ArclError("no frame has been drawn yet: run at least one frame (arcl_run)", "unsupported");
	}
	int x = int(args["x"].getInt(0));
	int y = int(args["y"].getInt(0));
	int w = int(args.has("w") ? args["w"].getInt(0) : int(W) - x);
	int h = int(args.has("h") ? args["h"].getInt(0) : int(H) - y);
	int scale = int(args["scale"].getInt(1));
	// a line every 'grid' source dots; true = 8
	int grid = args["grid"].isBool() ? (args["grid"].getBool() ? 8 : 0) : int(args["grid"].getInt(0));
	bool inl = args.has("inline") ? args["inline"].getBool(true) : true;
	if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > int(W) || y + h > int(H)) {
		throw ArclError("crop x/y/w/h outside the " + std::to_string(W) + "x" +
		                std::to_string(H) + " frame");
	}
	if (scale < 1 || scale > 16) throw ArclError("scale: 1..16");
	if (grid < 0) throw ArclError("grid: >= 0");
	int ow = w * scale, oh = h * scale;
	if (int64_t(ow) * oh > MAX_SCREENSHOT_PIXELS) {
		throw ArclError("result " + std::to_string(ow) + "x" + std::to_string(oh) +
		                " is too large (max " + std::to_string(MAX_SCREENSHOT_PIXELS) +
		                " pixels): crop a smaller area or lower 'scale'", "limit_exceeded");
	}
	static constexpr uint32_t GRID_COLOR = 0xFFFF00FF; // magenta (RGBA bytes)
	std::vector<uint32_t> out(size_t(ow) * oh);
	for (int oy = 0; oy < oh; ++oy) {
		int sy = y + oy / scale;
		bool gy = grid && (oy % scale == 0) && (sy % grid == 0);
		for (int ox = 0; ox < ow; ++ox) {
			int sx = x + ox / scale;
			bool gx = grid && (ox % scale == 0) && (sx % grid == 0);
			out[size_t(oy) * ow + ox] = (gx || gy) ? GRID_COLOR
			                          : pixels[size_t(sy) * W + sx];
		}
	}
	std::vector<const uint32_t*> rows(oh);
	for (int i = 0; i < oh; ++i) rows[i] = &out[size_t(i) * ow];

	namespace fs = std::filesystem;
	std::string file;
	bool temp = false;
	if (!savePath.empty()) {
		file = savePath;
	} else {
		file = (fs::temp_directory_path() /
		        ("openmsx-arcl-" + std::to_string(ArclStdio::processId()) + ".png")).string();
		temp = true;
	}
	PNG::saveRGBA(size_t(ow), rows, file);

	Json r = Json::object();
	r["source_width"] = W;
	r["source_height"] = H;
	r["x"] = x; r["y"] = y; r["w"] = w; r["h"] = h;
	r["scale"] = scale;
	r["width"] = ow;
	r["height"] = oh;
	r["grid"] = grid;
	if (auto* v = vdp()) {
		// where the MSX display area is in the frame (border around it),
		// without R#18 adjust
		int ux = int(W) / 320, uy = int(H) / 240;
		int lines = v->getNumberOfLines();
		Json da = Json::object();
		da["x"] = 32 * ux; da["y"] = (240 - lines) / 2 * uy;
		da["w"] = 256 * ux; da["h"] = lines * uy;
		r["display_area"] = da;
	}
	try { r["video_source"] = tcl("set videosource"); } catch (...) {}
	if (!temp) r["path"] = file;
	if (inl) {
		std::ifstream in(file, std::ios::binary);
		std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
		Json imgs = Json::array();
		imgs.push(Base64::encode(bytes));
		r["_images"] = imgs;
	}
	if (temp) {
		std::error_code ec;
		fs::remove(file, ec);
	}
	reply(r, false);
}

// Key names (spec 12.6): case-insensitive, canonical names are lower case.
struct NamedKey { std::string_view name; int row, bit; };
static constexpr std::array FIXED_KEYS = {
	NamedKey{"shift", 6, 0}, NamedKey{"ctrl", 6, 1}, NamedKey{"graph", 6, 2},
	NamedKey{"caps", 6, 3}, NamedKey{"code", 6, 4},
	NamedKey{"f1", 6, 5}, NamedKey{"f2", 6, 6}, NamedKey{"f3", 6, 7},
	NamedKey{"f4", 7, 0}, NamedKey{"f5", 7, 1}, NamedKey{"escape", 7, 2},
	NamedKey{"tab", 7, 3}, NamedKey{"stop", 7, 4}, NamedKey{"backspace", 7, 5},
	NamedKey{"select", 7, 6}, NamedKey{"return", 7, 7},
	NamedKey{"space", 8, 0}, NamedKey{"home", 8, 1}, NamedKey{"insert", 8, 2},
	NamedKey{"delete", 8, 3}, NamedKey{"left", 8, 4}, NamedKey{"up", 8, 5},
	NamedKey{"down", 8, 6}, NamedKey{"right", 8, 7},
	NamedKey{"kp*", 9, 0}, NamedKey{"kp+", 9, 1}, NamedKey{"kp/", 9, 2}, NamedKey{"kp0", 9, 3},
	NamedKey{"kp1", 9, 4}, NamedKey{"kp2", 9, 5}, NamedKey{"kp3", 9, 6}, NamedKey{"kp4", 9, 7},
	NamedKey{"kp5", 10, 0}, NamedKey{"kp6", 10, 1}, NamedKey{"kp7", 10, 2}, NamedKey{"kp8", 10, 3},
	NamedKey{"kp9", 10, 4}, NamedKey{"kp-", 10, 5}, NamedKey{"kp,", 10, 6}, NamedKey{"kp.", 10, 7},
};
static constexpr std::array<std::pair<std::string_view, std::string_view>, 9> KEY_ALIASES = {{
	{"enter", "return"}, {"esc", "escape"}, {"bs", "backspace"}, {"ins", "insert"},
	{"del", "delete"}, {"kana", "code"}, {"control", "ctrl"}, {"capslock", "caps"},
	{"yen", "backslash"},
}};
// Symbol keys: where they are depends on the keyboard layout of the machine
// (int / jp / ...): looked up in its unicode map.
static constexpr std::array<std::pair<std::string_view, char>, 13> SYMBOL_KEYS = {{
	{"minus", '-'}, {"equal", '='}, {"comma", ','}, {"period", '.'}, {"slash", '/'},
	{"semicolon", ';'}, {"colon", ':'}, {"at", '@'}, {"leftbracket", '['},
	{"rightbracket", ']'}, {"backslash", '\\'}, {"caret", '^'}, {"underscore", '_'},
}};

static std::string lower(std::string_view s)
{
	std::string r(s);
	for (auto& c : r) c = char(tolower(static_cast<unsigned char>(c)));
	return r;
}

std::optional<ArclMcpServer::KeyPos> ArclMcpServer::symbolKey(char ch)
{
	auto* b = board();
	auto* kb = b ? b->getKeyboard() : nullptr;
	if (!kb) return std::nullopt;
	// the key that types it without modifiers
	if (auto p = kb->arclKeyFor(static_cast<unsigned char>(ch), false)) {
		return KeyPos{p->first, p->second};
	}
	// else the one that types it with SHIFT, if that key has no other
	// common symbol name (JP layout: '_' is SHIFT + the key right of '/')
	auto p = kb->arclKeyFor(static_cast<unsigned char>(ch), true);
	if (!p || p->first < 1 || p->first > 2) return std::nullopt;
	for (const auto& [n, c] : SYMBOL_KEYS) {
		if (auto q = kb->arclKeyFor(static_cast<unsigned char>(c), false); q && *q == *p) {
			return std::nullopt;
		}
	}
	return KeyPos{p->first, p->second};
}

std::optional<ArclMcpServer::KeyDef> ArclMcpServer::lookupKey(std::string_view name_)
{
	std::string name = lower(name_);
	for (const auto& [alias, canon] : KEY_ALIASES) {
		if (name == alias) { name = canon; break; }
	}
	// "row,bit" of the key matrix
	if (auto comma = name.find_first_of(",:"); comma != std::string::npos && name.size() > 1 &&
	    isdigit(static_cast<unsigned char>(name[0]))) {
		try {
			size_t p1 = 0, p2 = 0;
			int row = std::stoi(name.substr(0, comma), &p1);
			int bit = std::stoi(name.substr(comma + 1), &p2);
			if (p1 == comma && p2 == name.size() - comma - 1 &&
			    row >= 0 && row < 16 && bit >= 0 && bit < 8) {
				return KeyDef{keyName(row, bit), {KeyPos{row, bit}}};
			}
		} catch (...) {}
		return std::nullopt;
	}
	if (name.size() == 1) {
		char c = name[0];
		if (c >= '0' && c <= '7') return KeyDef{name, {KeyPos{0, c - '0'}}};
		if (c == '8') return KeyDef{name, {KeyPos{1, 0}}};
		if (c == '9') return KeyDef{name, {KeyPos{1, 1}}};
		if (c == 'a') return KeyDef{name, {KeyPos{2, 6}}};
		if (c == 'b') return KeyDef{name, {KeyPos{2, 7}}};
		if (c >= 'c' && c <= 'z') {
			int i = c - 'c';
			return KeyDef{name, {KeyPos{3 + i / 8, i % 8}}};
		}
	}
	for (const auto& e : FIXED_KEYS) {
		if (e.name == name) return KeyDef{name, {KeyPos{e.row, e.bit}}};
	}
	// F6-F10 are SHIFT + F1-F5 on the MSX
	if (name.size() >= 2 && name[0] == 'f') {
		int n = 0;
		try { size_t p = 0; n = std::stoi(name.substr(1), &p); if (p != name.size() - 1) n = 0; } catch (...) {}
		if (n >= 6 && n <= 10) {
			const auto& f = FIXED_KEYS[5 + (n - 6)]; // f1..f5
			return KeyDef{name, {KeyPos{6, 0}, KeyPos{f.row, f.bit}}};
		}
	}
	for (const auto& [n, ch] : SYMBOL_KEYS) {
		if (n == name) {
			if (auto p = symbolKey(ch)) return KeyDef{name, {*p}};
			// no key of its own in this layout: SHIFT + the key that
			// has it (int layout: ':' is SHIFT + ';')
			auto* b = board();
			auto* kb = b ? b->getKeyboard() : nullptr;
			if (!kb) return std::nullopt;
			if (auto p = kb->arclKeyFor(static_cast<unsigned char>(ch), true)) {
				return KeyDef{name, {KeyPos{6, 0}, KeyPos{p->first, p->second}}};
			}
			return std::nullopt;
		}
	}
	return std::nullopt;
}

std::string ArclMcpServer::keyName(int row, int bit)
{
	if (row == 0) return std::string(1, char('0' + bit));
	if (row == 1 && bit < 2) return std::string(1, char('8' + bit));
	if (row == 2 && bit >= 6) return std::string(1, char('a' + bit - 6));
	if (row >= 3 && row <= 5) return std::string(1, char('c' + (row - 3) * 8 + bit));
	for (const auto& e : FIXED_KEYS) {
		if (e.row == row && e.bit == bit) return std::string(e.name);
	}
	if (row == 1 || row == 2) {
		for (const auto& [n, ch] : SYMBOL_KEYS) {
			if (auto p = symbolKey(ch); p && p->row == row && p->bit == bit) return std::string(n);
		}
	}
	return std::to_string(row) + "," + std::to_string(bit);
}

void ArclMcpServer::keyDown(const KeyDef& key)
{
	for (const auto& p : key.positions) {
		tcl("keymatrixdown " + std::to_string(p.row) + " " + std::to_string(1 << p.bit));
	}
	heldKeys[key.name] = key.positions;
}

void ArclMcpServer::keyUp(const KeyDef& key)
{
	heldKeys.erase(key.name);
	for (const auto& p : key.positions) {
		// (a position another held key needs stays down, e.g. SHIFT of F6)
		bool needed = std::ranges::any_of(heldKeys, [&](const auto& kv) {
			return std::ranges::any_of(kv.second, [&](const KeyPos& q) {
				return q.row == p.row && q.bit == p.bit; });
		});
		if (!needed) tcl("keymatrixup " + std::to_string(p.row) + " " + std::to_string(1 << p.bit));
	}
}

static std::vector<std::string> stringOrList(const Json& j)
{
	std::vector<std::string> r;
	if (j.isString()) {
		r.push_back(j.getString());
	} else {
		for (const auto& e : j.getArray()) r.push_back(e.getString());
	}
	return r;
}

void ArclMcpServer::toolKey(const Json& args, Reply reply)
{
	auto names = stringOrList(args["key"]);
	if (names.empty()) throw ArclError("key: give a key name or a list of names");
	std::vector<KeyDef> keys;
	for (const auto& n : names) {
		auto k = lookupKey(n);
		if (!k) throw ArclError("unknown key '" + n + "' (see the key list in the README; "
		                        "arcl_type for text)", "unknown_key");
		keys.push_back(*k);
	}
	std::string action = args.has("action") ? args["action"].getString() : "tap";
	auto names2json = [&] {
		Json a = Json::array();
		for (const auto& k : keys) a.push(k.name);
		return a;
	};
	if (action == "press") {
		for (const auto& k : keys) keyDown(k);
		Json r = Json::object(); r["pressed"] = names2json();
		reply(r, false);
	} else if (action == "release") {
		for (const auto& k : keys) keyUp(k);
		Json r = Json::object(); r["released"] = names2json();
		reply(r, false);
	} else if (action == "tap") {
		// spec 12.5: held for exactly 'frames' frames (default 1), then released
		int frames = framesArg(args, 1);
		for (const auto& k : keys) keyDown(k);
		Json tapped = names2json();
		runFrames(frames, nullptr, [this, keys, tapped, reply](const std::string& reason, int used) {
			for (const auto& k : keys) keyUp(k);
			Json r = Json::object();
			r["tapped"] = tapped;
			r["stop_reason"] = reason;
			r["frames_used"] = used;
			reply(r, false);
		}, untilBreakArg(args));
	} else {
		throw ArclError("action: tap, press or release");
	}
}

static std::vector<uint32_t> utf8CodePoints(std::string_view s)
{
	std::vector<uint32_t> r;
	for (size_t i = 0; i < s.size();) {
		auto c = static_cast<unsigned char>(s[i]);
		int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
		uint32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
		for (int k = 1; k < n && i + k < s.size(); ++k) {
			cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
		}
		r.push_back(cp);
		i += size_t(n);
	}
	return r;
}

void ArclMcpServer::toolType(const Json& args, Reply reply)
{
	auto text = args["text"].getString();
	if (text.empty()) throw ArclError("text is empty");
	std::ranges::replace(text, '\n', '\r');
	auto* b = board();
	auto* kb = b ? b->getKeyboard() : nullptr;
	if (!kb) throw ArclError("this machine has no keyboard", "unsupported");
	auto* v = vdp();
	if (!v) throw ArclError("no machine", "internal");
	// characters the keyboard layout cannot type are dropped (spec 12.5)
	auto cps = utf8CodePoints(text);
	int total = int(cps.size());
	int dropped = int(std::ranges::count_if(cps, [&](uint32_t cp) { return !kb->arclCanType(cp); }));
	// 'frames': frames per character (openMSX 'type -freq'); default: openMSX's 15 Hz
	int per = args.has("frames") ? framesArg(args, 4) : 0;
	int fps = v->isPalTiming() ? 50 : 60;
	int perChar = per ? per : (fps + 14) / 15;
	int cap = total * perChar * 2 + 120; // (repeated keys need a release in between)
	if (args.has("max_frames")) cap = framesArg(args, cap, "max_frames"); // (old name of the cap)
	if (cap > MAX_RUN_FRAMES) cap = MAX_RUN_FRAMES;
	int before = int(kb->arclTypingLeft());
	TclObject cmd = per ? makeTclList("type", "-freq", double(fps) / per, text)
	                    : makeTclList("type", text);
	tcl(cmd.getString());
	runFrames(cap,
		[this]() -> std::optional<std::string> {
			auto* bb = board();
			auto* k = bb ? bb->getKeyboard() : nullptr;
			if (k && !k->isTyping()) return "typed";
			return std::nullopt;
		},
		[this, reply, total, dropped, before](const std::string& reason, int used) {
			auto* bb = board();
			auto* k = bb ? bb->getKeyboard() : nullptr;
			int left = k ? std::max(0, int(k->arclTypingLeft()) - before) : 0;
			if (reason == "typed") left = 0;
			Json r = Json::object();
			r["characters"] = total;
			r["typed"] = std::max(0, total - dropped - left);
			r["dropped"] = dropped;
			// all typed: the call ended because the keys were typed; spec
			// 12.3 names it "frames" (the time asked for, here implicit)
			r["stop_reason"] = (reason == "typed") ? std::string("frames") : reason;
			r["frames_used"] = used;
			if (left) {
				r["pending"] = left;
				r["warning"] = reason == "breakpoint"
					? "stopped at a breakpoint; the rest is typed when the machine runs on"
					: "typing is not finished; the rest is typed when the machine runs on";
			}
			reply(r, false);
		}, untilBreakArg(args));
}

template<typename T>
static T* ensurePlugged(ArclMcpServer& /*server*/, MSXMotherBoard& b,
                        const std::string& connectorName, const std::string& pluggableName,
                        std::function<std::string(std::string_view)> tcl, bool& plugged)
{
	auto& pc = b.getPluggingController();
	auto* conn = pc.findConnector(connectorName);
	if (!conn) throw ArclError("no connector " + connectorName, "unsupported");
	plugged = false;
	if (conn->getPlugged().getName() != pluggableName) {
		tcl("plug " + connectorName + " " + pluggableName);
		plugged = true;
	}
	auto* dev = dynamic_cast<T*>(&conn->getPlugged());
	if (!dev) throw ArclError("could not plug " + pluggableName + " in " + connectorName, "internal");
	return dev;
}

// Joystick port (spec 12.5: 0-based integer; "A"/"B" accepted too).
// 'oneBased': the deprecated form ('buttons' with port 1/2).
static int portArg(const Json& args, bool oneBased)
{
	const auto& p = args["port"];
	if (p.isNull()) return 0;
	if (p.isString()) {
		auto s = lower(p.getString());
		if (s == "a" || s == "0" || s == "joyporta") return 0;
		if (s == "b" || s == "1" || s == "joyportb") return 1;
		throw ArclError("port: 0 or 1 (joystick port A or B)");
	}
	int n = int(p.getInt(-1));
	if (oneBased && (n == 1 || n == 2)) return n - 1;
	if (n == 0 || n == 1) return n;
	throw ArclError("port: 0 or 1 (joystick port A or B)");
}

static const char* connectorOf(int port)
{
	return port == 1 ? "joyportb" : "joyporta";
}

void ArclMcpServer::toolMouse(const Json& args, Reply reply)
{
	auto* b = board();
	if (!b) throw ArclError("no machine", "internal");
	int port = portArg(args, false);
	std::string connName = connectorOf(port);
	int dx = int(args["dx"].getInt(0));
	int dy = int(args["dy"].getInt(0));
	std::string button = lower(args["button"].getString());
	std::string action = args.has("action") ? args["action"].getString()
	                   : (button.empty() ? "move" : "tap");
	if (!button.empty() && button != "left" && button != "right") throw ArclError("button: left or right");
	if (action != "move" && action != "press" && action != "release" && action != "tap") {
		throw ArclError("action: move, press, release or tap");
	}
	if (action != "move" && button.empty()) throw ArclError("action " + action + " needs 'button'");
	// spec 12.5: move does not advance time; tap advances 'frames' (default 1)
	int frames = action == "tap" ? framesArg(args, 1) : 0;
	bool untilBreak = untilBreakArg(args);
	bool plugged;
	auto* mouse = ensurePlugged<Mouse>(*this, *b, connName, "mouse",
		[this](std::string_view c) { return tcl(c); }, plugged);
	uint8_t mask = (button == "right") ? JoystickDevice::JOY_BUTTONB : JoystickDevice::JOY_BUTTONA;
	EmuTime now = b->getCurrentTime();
	uint8_t press = (action == "press" || action == "tap") ? mask : 0;
	uint8_t release = (action == "release") ? mask : 0;
	mouse->arclInject(now, dx, dy, press, release);
	auto result = [port, plugged, action]() {
		Json r = Json::object();
		r["port"] = port;
		r["action"] = action;
		r["plugged_now"] = plugged;
		return r;
	};
	if (action != "tap") {
		reply(result(), false);
		return;
	}
	runFrames(frames, nullptr, [this, mask, connName, result, reply](const std::string& reason, int used) {
		if (auto* bb = board()) {
			auto* conn = bb->getPluggingController().findConnector(connName);
			if (auto* m = conn ? dynamic_cast<Mouse*>(&conn->getPlugged()) : nullptr) {
				m->arclInject(bb->getCurrentTime(), 0, 0, 0, mask);
			}
		}
		Json r = result();
		r["stop_reason"] = reason;
		r["frames_used"] = used;
		reply(r, false);
	}, untilBreak);
}

static uint8_t joyBit(std::string b)
{
	b = lower(b);
	if (b == "up") return JoystickDevice::JOY_UP;
	if (b == "down") return JoystickDevice::JOY_DOWN;
	if (b == "left") return JoystickDevice::JOY_LEFT;
	if (b == "right") return JoystickDevice::JOY_RIGHT;
	if (b == "a" || b == "1" || b == "trigger1" || b == "trigger_a") return JoystickDevice::JOY_BUTTONA;
	if (b == "b" || b == "2" || b == "trigger2" || b == "trigger_b") return JoystickDevice::JOY_BUTTONB;
	return 0;
}

static Json joyButtons(uint8_t activeLowStatus)
{
	Json a = Json::array();
	static constexpr std::array<std::pair<uint8_t, const char*>, 6> names = {{
		{JoystickDevice::JOY_UP, "up"}, {JoystickDevice::JOY_DOWN, "down"},
		{JoystickDevice::JOY_LEFT, "left"}, {JoystickDevice::JOY_RIGHT, "right"},
		{JoystickDevice::JOY_BUTTONA, "a"}, {JoystickDevice::JOY_BUTTONB, "b"},
	}};
	for (auto [bit, n] : names) {
		if (!(activeLowStatus & bit)) a.push(n);
	}
	return a;
}

void ArclMcpServer::toolJoypad(const Json& args, Reply reply)
{
	auto* b = board();
	if (!b) throw ArclError("no machine", "internal");
	// spec 12.5: {port (0-based), button, action, frames}. Deprecated:
	// 'buttons' (a name or a list), with port 1 / 2.
	bool old = !args.has("button") && args.has("buttons");
	int port = portArg(args, old);
	std::string connName = connectorOf(port);
	std::string devName = "msxjoystick" + std::to_string(port + 1);
	uint8_t mask = 0;
	for (const auto& n : stringOrList(old ? args["buttons"] : args["button"])) {
		auto bit = joyBit(n);
		if (!bit) throw ArclError("unknown button '" + n + "' (up, down, left, right, a, b)", "unknown_key");
		mask |= bit;
	}
	if (!mask) throw ArclError("button: give a button name (up, down, left, right, a, b)");
	std::string action = args.has("action") ? args["action"].getString() : "tap";
	if (action != "press" && action != "release" && action != "tap") throw ArclError("action: tap, press or release");
	int frames = action == "tap" ? framesArg(args, 1) : 0;
	bool untilBreak = untilBreakArg(args);
	bool plugged;
	auto* joy = ensurePlugged<MSXJoystick>(*this, *b, connName, devName,
		[this](std::string_view c) { return tcl(c); }, plugged);
	EmuTime now = b->getCurrentTime();
	auto result = [port, devName, plugged](MSXJoystick* j) {
		Json r = Json::object();
		r["port"] = port;
		r["device"] = devName;
		r["plugged_now"] = plugged;
		if (j) r["held"] = joyButtons(j->arclStatus());
		return r;
	};
	if (action == "press") {
		joy->arclInject(now, mask, 0);
		reply(result(joy), false);
	} else if (action == "release") {
		joy->arclInject(now, 0, mask);
		reply(result(joy), false);
	} else {
		joy->arclInject(now, mask, 0);
		runFrames(frames, nullptr, [this, mask, connName, result, reply](const std::string& reason, int used) {
			MSXJoystick* j = nullptr;
			if (auto* bb = board()) {
				auto* conn = bb->getPluggingController().findConnector(connName);
				j = conn ? dynamic_cast<MSXJoystick*>(&conn->getPlugged()) : nullptr;
				if (j) j->arclInject(bb->getCurrentTime(), 0, mask);
			}
			Json r = result(j);
			r["stop_reason"] = reason;
			r["frames_used"] = used;
			reply(r, false);
		}, untilBreak);
	}
}

void ArclMcpServer::toolClearInput(Reply reply)
{
	auto* b = board();
	if (!b) throw ArclError("no machine", "internal");
	Json released = Json::array();
	for (const auto& [n, p] : heldKeys) released.push(n);
	heldKeys.clear();
	for (int row = 0; row < 11; ++row) {
		tcl("keymatrixup " + std::to_string(row) + " 255");
	}
	EmuTime now = b->getCurrentTime();
	for (const char* c : {"joyporta", "joyportb"}) {
		auto* conn = b->getPluggingController().findConnector(c);
		if (!conn) continue;
		if (auto* j = dynamic_cast<MSXJoystick*>(&conn->getPlugged())) {
			j->arclInject(now, 0, 0x3F);
		} else if (auto* m = dynamic_cast<Mouse*>(&conn->getPlugged())) {
			m->arclInject(now, 0, 0, 0, JoystickDevice::JOY_BUTTONA | JoystickDevice::JOY_BUTTONB);
		}
	}
	Json r = Json::object();
	r["released_keys"] = released;
	reply(r, false);
}

void ArclMcpServer::toolInputState(Reply reply)
{
	auto* b = board();
	if (!b) throw ArclError("no machine", "internal");
	Json r = Json::object();
	// spec 12.5: 'keys' = the keys held by ARCL (canonical names)
	Json held = Json::array();
	for (const auto& [n, p] : heldKeys) held.push(n);
	r["keys"] = held;
	// everything down in the MSX key matrix (host keyboard too)
	Json down = Json::array();
	for (int row = 0; row < 11; ++row) {
		int v = 0xFF;
		try { v = std::stoi(tcl("debug read keymatrix " + std::to_string(row))); } catch (...) {}
		for (int bit = 0; bit < 8; ++bit) {
			if (!(v & (1 << bit))) down.push(keyName(row, bit));
		}
	}
	r["matrix_keys"] = down;
	// joypad: held buttons per port (index = port); mouse: port and buttons
	Json joypad = Json::array();
	Json mouse;
	Json devices = Json::array();
	for (int port = 0; port < 2; ++port) {
		auto* conn = b->getPluggingController().findConnector(connectorOf(port));
		Json held2 = Json::array();
		std::string devName;
		if (conn) {
			auto& dev = conn->getPlugged();
			devName = std::string(dev.getName());
			if (auto* j = dynamic_cast<MSXJoystick*>(&dev)) {
				held2 = joyButtons(j->arclStatus());
			} else if (auto* m = dynamic_cast<Mouse*>(&dev)) {
				Json bt = Json::array();
				if (!(m->arclButtons() & JoystickDevice::JOY_BUTTONA)) bt.push("left");
				if (!(m->arclButtons() & JoystickDevice::JOY_BUTTONB)) bt.push("right");
				if (mouse.isNull()) {
					mouse = Json::object();
					mouse["port"] = port;
					mouse["buttons"] = bt;
				}
			}
		}
		joypad.push(held2);
		devices.push(devName);
	}
	r["joypad"] = joypad;
	r["mouse"] = mouse;
	r["devices"] = devices; // what is plugged in port 0 / 1
	if (auto* kb = b->getKeyboard()) r["typing"] = kb->isTyping();
	reply(r, false);
}

void ArclMcpServer::toolInputMacro(const Json& args, Reply reply)
{
	static const std::set<std::string> allowed = {
		"arcl_key", "arcl_type", "arcl_mouse", "arcl_joypad", "arcl_clear_input",
		"arcl_run", "arcl_screenshot", "arcl_input_state", "arcl_console_read",
	};
	static const std::set<std::string> advancing = {
		"arcl_key", "arcl_type", "arcl_mouse", "arcl_joypad", "arcl_run"};
	const auto& steps = args["steps"].getArray();
	if (steps.empty()) throw ArclError("steps is empty");
	if (steps.size() > size_t(MAX_MACRO_STEPS)) {
		throw ArclError("too many steps (max " + std::to_string(MAX_MACRO_STEPS) + ")", "limit_exceeded");
	}
	bool macroUntilBreak = untilBreakArg(args);

	struct State {
		std::vector<std::pair<std::string, Json>> steps; // (tool, args)
		Json results = Json::array();
		Json images = Json::array();
		int framesUsed = 0;
		Reply reply;
	};
	auto st = std::make_shared<State>();
	st->reply = std::move(reply);
	auto finish = [st](size_t completed, Json extra, bool isError) {
		Json r = std::move(extra);
		r["steps_completed"] = int64_t(completed);
		r["frames_used"] = st->framesUsed;
		r["results"] = st->results;
		if (!st->images.getArray().empty()) r["_images"] = st->images;
		st->reply(r, isError);
	};

	// spec 12.7: validate every step first; nothing runs when one is bad
	int64_t total = 0;
	for (size_t i = 0; i < steps.size(); ++i) {
		const auto& stp = steps[i];
		auto bad = [&](const std::string& code, const std::string& msg) {
			Json r = Json::object();
			r["failed_step"] = int64_t(i);
			r["error"] = errorObject(code, "step " + std::to_string(i) + ": " + msg);
			finish(0, r, true);
		};
		if (!stp.isObject()) { bad("bad_argument", "a step is {\"tool\": ..., \"args\": {...}}"); return; }
		// canonical {tool, args}; deprecated: flat arguments, 'op' shorthand
		std::string tool = stp["tool"].getString();
		if (tool.empty() && stp["op"].isString()) tool = "arcl_" + stp["op"].getString();
		Json a = Json::object();
		if (stp.has("args")) {
			if (!stp["args"].isObject()) { bad("bad_argument", "'args' must be an object"); return; }
			a = stp["args"];
		} else {
			for (const auto& [k, v] : stp.getObject()) {
				if (k != "tool" && k != "op") a[k] = v;
			}
		}
		if (!allowed.contains(tool)) {
			bad("bad_argument", "tool '" + tool + "' is not usable in a macro (use one of arcl_key, "
			    "arcl_type, arcl_mouse, arcl_joypad, arcl_clear_input, arcl_run, arcl_screenshot, "
			    "arcl_input_state, arcl_console_read)");
			return;
		}
		auto it = std::ranges::find(tools, tool, &ToolDef::name);
		if (it == tools.end() || !layerEnabled(it->layer)) {
			bad("layer_disabled", tool + " is not enabled (-mcp-layers)");
			return;
		}
		if (auto err = checkArgTypes(it->inputSchema, a)) { bad("bad_argument", *err); return; }
		if (advancing.contains(tool) && !a.has("until_break") && macroUntilBreak) a["until_break"] = true;
		// the frame budget
		const auto& f = at(a, "frames");
		int64_t n = f.isNumber() ? f.getInt() : 1;
		if (tool == "arcl_type") {
			int64_t len = int64_t(utf8CodePoints(at(a, "text").getString()).size());
			n = len * (f.isNumber() ? f.getInt() : 4) * 2 + 120;
		} else if (tool == "arcl_mouse" && at(a, "action").getString() != "tap" &&
		           !(at(a, "action").isNull() && a.has("button"))) {
			n = 0;
		} else if ((tool == "arcl_key" || tool == "arcl_joypad") && a.has("action") &&
		           at(a, "action").getString() != "tap") {
			n = 0;
		} else if (!advancing.contains(tool)) {
			n = 0;
		}
		total += std::max<int64_t>(n, 0);
		st->steps.emplace_back(tool, a);
	}
	if (total > MAX_MACRO_FRAMES) {
		Json r = Json::object();
		r["error"] = errorObject("limit_exceeded", "the steps may run " + std::to_string(total) +
		                         " frames (max " + std::to_string(MAX_MACRO_FRAMES) + "): split the macro");
		finish(0, r, true);
		return;
	}

	auto step = std::make_shared<std::function<void(size_t)>>();
	// (the step function holds itself only weakly; a pending callback holds
	// it strongly while the machine runs)
	*step = [this, st, wstep = std::weak_ptr(step), finish](size_t i) {
		if (i == st->steps.size()) {
			Json r = Json::object();
			r["stop_reason"] = "frames";
			finish(i, r, false);
			return;
		}
		auto self = wstep.lock(); // (held by the callback while the machine runs)
		const auto& [tool, a] = st->steps[i];
		callTool(tool, a, [st, self, i, tool, finish](Json res, bool isError) {
			st->framesUsed += int(at(res, "frames_used").getInt(0));
			if (res.has("_images")) {
				for (const auto& img : at(res, "_images").getArray()) st->images.push(img);
				res.obj().erase("_images");
			}
			res["tool"] = tool;
			bool hit = at(res, "stop_reason").getString() == "breakpoint";
			st->results.push(res);
			if (isError) {
				Json r = Json::object();
				r["failed_step"] = int64_t(i);
				r["error"] = at(res, "error");
				finish(i, r, true);
				return;
			}
			if (hit) {
				// a breakpoint / watchpoint hit (until_break) ends the timeline here
				Json r = Json::object();
				r["stop_reason"] = "breakpoint";
				r["break"] = at(res, "break");
				finish(i + 1, r, false);
				return;
			}
			(*self)(i + 1);
		});
	};
	(*step)(0);
}

// --- audio (spec 12.8) -----------------------------------------------------

struct WavStats {
	unsigned rate = 0, channels = 0;
	size_t samples = 0; // per channel
	double peak = 0.0, rms = 0.0;
	std::optional<size_t> firstSound;
};

// 16-bit PCM WAV as written by openMSX's 'record -audioonly'
static std::optional<WavStats> wavStats(const std::string& file)
{
	std::ifstream in(file, std::ios::binary);
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), {});
	auto u32 = [&](size_t p) { return uint32_t(d[p] | (d[p + 1] << 8) | (d[p + 2] << 16) | (uint32_t(d[p + 3]) << 24)); };
	auto u16 = [&](size_t p) { return unsigned(d[p] | (d[p + 1] << 8)); };
	if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0) {
		return std::nullopt;
	}
	WavStats st;
	unsigned bits = 0;
	size_t pos = 12, dataPos = 0, dataLen = 0;
	while (pos + 8 <= d.size()) {
		uint32_t len = u32(pos + 4);
		if (std::memcmp(d.data() + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= d.size()) {
			st.channels = u16(pos + 10);
			st.rate = u32(pos + 12);
			bits = u16(pos + 22);
		} else if (std::memcmp(d.data() + pos, "data", 4) == 0) {
			dataPos = pos + 8;
			dataLen = std::min<size_t>(len, d.size() - dataPos);
			break;
		}
		pos += 8 + len + (len & 1);
	}
	if (bits != 16 || st.channels == 0 || !dataPos) return std::nullopt;
	size_t n = dataLen / (2 * st.channels);
	st.samples = n;
	double sum = 0.0, base = 0.0;
	static constexpr double SILENCE = 2.0 / 32768.0; // (a step or two of noise)
	for (size_t i = 0; i < n; ++i) {
		double v = 0.0;
		for (unsigned ch = 0; ch < st.channels; ++ch) {
			auto raw = int16_t(u16(dataPos + 2 * (i * st.channels + ch)));
			v += raw / 32768.0;
		}
		v /= st.channels;
		if (i == 0) base = v; // (a constant level is silence too)
		st.peak = std::max(st.peak, std::abs(v));
		sum += v * v;
		if (!st.firstSound && std::abs(v - base) > SILENCE) st.firstSound = i;
	}
	st.rms = n ? std::sqrt(sum / double(n)) : 0.0;
	return st;
}

void ArclMcpServer::toolAudioRecord(const Json& args, Reply reply)
{
	if (!args.has("frames")) throw ArclError("frames is required (the frames to record)");
	int frames = framesArg(args, 1);
	bool untilBreak = untilBreakArg(args);
	namespace fs = std::filesystem;
	std::string file;
	bool keep = args.has("path");
	if (keep) {
		file = resolvePath(args["path"].getString());
		if (!file.ends_with(".wav") && !file.ends_with(".WAV")) {
			throw ArclError("path: give a file name ending in .wav");
		}
		std::error_code ec;
		auto parent = fs::path(file).parent_path();
		if (!parent.empty()) fs::create_directories(parent, ec);
	} else {
		file = (fs::temp_directory_path() /
		        ("openmsx-arcl-" + std::to_string(ArclStdio::processId()) + ".wav")).string();
	}
	auto* b = board();
	if (!b) throw ArclError("no machine", "internal");
	if (tcl("record status").find("recording") != std::string::npos) {
		throw ArclError("openMSX is already recording ('record stop' first)", "busy");
	}
	b->getMSXMixer().updateStream(b->getCurrentTime()); // (what came before is not recorded)
	tcl(makeTclList("record", "start", "-audioonly", file).getString());
	auto finish = [this, file, keep, reply](const std::string& reason, int used) {
		// (the mixer hands out its samples in blocks of 512, so 'samples' is
		// a multiple of 512: up to ~12 ms less than the frames at 44.1 kHz)
		if (auto* bb = board()) bb->getMSXMixer().updateStream(bb->getCurrentTime());
		try { tcl("record stop"); } catch (...) {}
		auto st = wavStats(file);
		if (!keep) {
			std::error_code ec;
			fs::remove(file, ec);
		}
		Json r = Json::object();
		r["stop_reason"] = reason;
		r["frames_used"] = used;
		if (!st) {
			r["error"] = errorObject("internal", "could not read the recording");
			reply(r, true);
			return;
		}
		r["peak"] = st->peak;
		r["rms"] = st->rms;
		r["silent"] = !st->firstSound.has_value();
		r["first_sound_sample"] = st->firstSound ? Json(uint64_t(*st->firstSound)) : Json();
		r["rate"] = st->rate;
		r["channels"] = st->channels;
		r["samples"] = uint64_t(st->samples);
		if (keep) r["path"] = file;
		reply(r, false);
	};
	try {
		runFrames(frames, nullptr, finish, untilBreak);
	} catch (...) {
		try { tcl("record stop"); } catch (...) {}
		throw;
	}
}

// --- L1 ---------------------------------------------------------------------

static void appendUtf8(std::string& out, uint32_t cp)
{
	if (cp < 0x80) {
		out += char(cp);
	} else if (cp < 0x800) {
		out += char(0xC0 | (cp >> 6));
		out += char(0x80 | (cp & 0x3F));
	} else {
		out += char(0xE0 | (cp >> 12));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	}
}

// MSX character set -> Unicode (pattern numbers as found in the name table)
static uint32_t msxCharToUnicode(uint8_t c, bool jp)
{
	if (c >= 0x20 && c < 0x7F) {
		if (jp && c == 0x5C) return 0xA5; // yen
		return c;
	}
	if (jp) {
		static constexpr std::array<uint16_t, 32> low = {
			' ', u'月', u'火', u'水', u'木', u'金', u'土', u'日',
			u'年', u'円', u'時', u'分', u'秒', u'百', u'千', u'万',
			u'π', u'┴', u'┬', u'┤', u'├', u'┼', u'│', u'─',
			u'┌', u'┐', u'└', u'┘', u'╳', u'大', u'中', u'小'};
		static constexpr std::array<uint16_t, 32> hira1 = { // 0x80-0x9F
			u'♠', u'♥', u'♣', u'♦', u'○', u'●', u'を', u'ぁ',
			u'ぃ', u'ぅ', u'ぇ', u'ぉ', u'ゃ', u'ゅ', u'ょ', u'っ',
			u' ', u'あ', u'い', u'う', u'え', u'お', u'か', u'き',
			u'く', u'け', u'こ', u'さ', u'し', u'す', u'せ', u'そ'};
		static constexpr std::array<uint16_t, 32> hira2 = { // 0xE0-0xFF
			u'た', u'ち', u'つ', u'て', u'と', u'な', u'に', u'ぬ',
			u'ね', u'の', u'は', u'ひ', u'ふ', u'へ', u'ほ', u'ま',
			u'み', u'む', u'め', u'も', u'や', u'ゆ', u'よ', u'ら',
			u'り', u'る', u'れ', u'ろ', u'わ', u'ん', u'█', u' '};
		if (c < 0x20) return low[c];
		if (c == 0x7F) return ' ';
		if (c < 0xA0) return hira1[c - 0x80];
		if (c == 0xA0) return ' ';
		if (c < 0xE0) return 0xFF61 + (c - 0xA1); // half-width katakana
		return hira2[c - 0xE0];
	}
	// international character set (close to code page 437)
	static constexpr std::array<uint16_t, 128> intl = {
		u'Ç', u'ü', u'é', u'â', u'ä', u'à', u'å', u'ç', u'ê', u'ë', u'è', u'ï', u'î', u'ì', u'Ä', u'Å',
		u'É', u'æ', u'Æ', u'ô', u'ö', u'ò', u'û', u'ù', u'ÿ', u'Ö', u'Ü', u'¢', u'£', u'¥', u'₧', u'ƒ',
		u'á', u'í', u'ó', u'ú', u'ñ', u'Ñ', u'ª', u'º', u'¿', u'⌐', u'¬', u'½', u'¼', u'¡', u'«', u'»',
		u'Ã', u'ã', u'Ĩ', u'ĩ', u'Õ', u'õ', u'Ũ', u'ũ', u'Ĳ', u'ĳ', u'¾', u'∽', u'◊', u'‰', u'¶', u'§',
		u'▂', u'▚', u'▆', u'▔', u'◾', u'▇', u'▎', u'▞', u'▊', u'▕', u'▉', u'▨', u'▧', u'▼', u'▲', u'▶',
		u'◀', u'⧗', u'⧓', u'▘', u'▗', u'▝', u'▖', u'▒', u'Δ', u'ǂ', u'ω', u'█', u'▄', u'▌', u'▐', u'▀',
		u'α', u'ß', u'Γ', u'π', u'Σ', u'σ', u'µ', u'τ', u'Φ', u'Θ', u'Ω', u'δ', u'∞', u'φ', u'∈', u'∩',
		u'≡', u'±', u'≥', u'≤', u'⌠', u'⌡', u'÷', u'≈', u'°', u'∙', u'·', u'√', u'ⁿ', u'²', u'■', u' '};
	if (c >= 0x80) return intl[c - 0x80];
	static constexpr std::array<uint16_t, 32> lowIntl = {
		' ', u'☺', u'☻', u'♥', u'♦', u'♣', u'♠', u'·', u'◘', u'○', u'◙', u'♂', u'♀', u'♪', u'♫', u'☼',
		u'┼', u'┴', u'┬', u'┤', u'├', u'│', u'─', u'┌', u'┐', u'└', u'┘', u'╳', u'╱', u'╲', u'╋', u' '};
	if (c < 0x20) return lowIntl[c];
	return ' ';
}

std::optional<ArclMcpServer::Console> ArclMcpServer::readConsole(std::string& why)
{
	auto* v = vdp();
	auto* b = board();
	if (!v || !b) { why = "no machine"; return std::nullopt; }
	auto base = v->getDisplayMode().getBase();
	Console c;
	unsigned addr = unsigned(v->getNameTableBase());
	int rows = (v->getNumberOfLines() == 212) ? 26 : 24;
	if (base == DisplayMode::TEXT1 || base == DisplayMode::TEXT1Q) {
		c.mode = "SCREEN 0 (40 columns)"; c.columns = 40;
		addr &= ~0x3FFu;
	} else if (base == DisplayMode::TEXT2) {
		c.mode = "SCREEN 0 (80 columns)"; c.columns = 80;
		addr &= ~0xFFFu;
	} else if (base == DisplayMode::GRAPHIC1) {
		c.mode = "SCREEN 1"; c.columns = 32;
		rows = 24;
		addr &= ~0x3FFu;
	} else {
		why = "not a text screen (graphic mode): use arcl_screenshot";
		return std::nullopt;
	}
	bool jp = false;
	if (auto* cfg = b->getMachineConfig()) {
		if (const auto* devs = cfg->getConfig().findChild("devices")) {
			if (const auto* ppi = devs->findChild("PPI")) {
				jp = ppi->getChildData("keyboard_type", "").starts_with("jp");
			}
		}
	}
	auto data = v->getVRAM().getData();
	size_t mask = data.size() - 1;
	for (int row = 0; row < rows; ++row) {
		std::string line;
		for (int col = 0; col < c.columns; ++col) {
			uint8_t ch = data[(addr + unsigned(row * c.columns + col)) & mask];
			appendUtf8(line, msxCharToUnicode(ch, jp));
		}
		while (!line.empty() && line.back() == ' ') line.pop_back();
		c.lines.push_back(std::move(line));
	}
	// BIOS cursor (CSRY / CSRX, 1-based)
	try {
		int cy = std::stoi(tcl("debug read memory 0xF3DC"));
		int cx = std::stoi(tcl("debug read memory 0xF3DD"));
		if (cy >= 1 && cy <= rows && cx >= 1 && cx <= c.columns) {
			c.cursorRow = cy - 1;
			c.cursorCol = cx - 1;
		}
	} catch (...) {}
	return c;
}

static Json consoleJson(const auto& c)
{
	Json r = Json::object();
	r["mode"] = c.mode;
	r["columns"] = c.columns;
	Json lines = Json::array();
	std::string text;
	for (const auto& l : c.lines) {
		lines.push(l);
		if (&l != &c.lines.front()) text += '\n';
		text += l;
	}
	r["lines"] = lines;
	r["text"] = text;
	if (c.cursorRow >= 0) {
		Json cur = Json::object();
		cur["row"] = c.cursorRow;
		cur["col"] = c.cursorCol;
		r["cursor"] = cur;
	}
	return r;
}

void ArclMcpServer::toolConsoleRead(Reply reply)
{
	std::string why;
	auto c = readConsole(why);
	if (!c) {
		if (!board() || !vdp()) throw ArclError(why, "internal");
		// a graphic mode: no text to read (spec 12.8: 'lines' is always there)
		Json r = Json::object();
		r["mode"] = "graphic";
		r["columns"] = 0;
		r["lines"] = Json::array();
		r["text"] = "";
		r["note"] = why;
		reply(r, false);
		return;
	}
	reply(consoleJson(*c), false);
}

static std::string trim(std::string s)
{
	auto notSpace = [](unsigned char ch) { return ch != ' ' && ch != '\t'; };
	s.erase(s.begin(), std::ranges::find_if(s, notSpace));
	while (!s.empty() && !notSpace(static_cast<unsigned char>(s.back()))) s.pop_back();
	return s;
}

void ArclMcpServer::toolCommand(const Json& args, Reply reply)
{
	auto command = args["command"].getString();
	if (command.empty()) throw ArclError("command is empty");
	// 'frames': the most to run (old name 'max_frames')
	int maxFrames = framesArg(args, 600, "max_frames");
	bool untilBreak = untilBreakArg(args);
	std::string why;
	auto c0 = readConsole(why);
	if (!c0) throw ArclError(why, "unsupported");
	auto* b = board();
	auto* kb = b ? b->getKeyboard() : nullptr;
	if (!kb) throw ArclError("this machine has no keyboard", "unsupported");

	// the prompt: given, or the one on screen now
	std::string prompt = trim(args["prompt"].getString());
	bool promptOnCursorLine = false;
	if (prompt.empty()) {
		if (c0->cursorRow < 0) throw ArclError("cursor position unknown: give 'prompt'", "unsupported");
		auto cur = trim(c0->lines[c0->cursorRow]);
		if (!cur.empty()) {
			prompt = cur; // e.g. "A>" with the cursor after it
			promptOnCursorLine = true;
		} else {
			for (int r = c0->cursorRow - 1; r >= 0; --r) {
				auto t = trim(c0->lines[r]);
				if (!t.empty()) { prompt = t; break; } // e.g. "Ok"
			}
			if (prompt.empty()) throw ArclError("no prompt on screen: give 'prompt'", "unsupported");
		}
	} else if (c0->cursorRow >= 0) {
		promptOnCursorLine = trim(c0->lines[c0->cursorRow]) == prompt;
	}

	TclObject cmd = makeTclList("type", command + "\r");
	tcl(cmd.getString());
	auto promptRow = std::make_shared<int>(-1);
	auto before = c0->lines;
	auto beforeCursor = std::pair(c0->cursorRow, c0->cursorCol);
	runFrames(maxFrames,
		[this, prompt, promptOnCursorLine, promptRow, before, beforeCursor]() -> std::optional<std::string> {
			auto* bb = board();
			auto* k = bb ? bb->getKeyboard() : nullptr;
			if (!k || k->isTyping()) return std::nullopt;
			std::string w;
			auto c = readConsole(w);
			if (!c || c->cursorRow < 0) return std::nullopt;
			// the screen must have reacted (else the keys were not taken yet)
			if (c->lines == before &&
			    std::pair(c->cursorRow, c->cursorCol) == beforeCursor) {
				return std::nullopt;
			}
			auto cur = trim(c->lines[c->cursorRow]);
			if (promptOnCursorLine) {
				if (cur == prompt) { *promptRow = c->cursorRow; return "prompt"; }
			} else if (c->cursorRow > 0 && cur.empty() &&
			           trim(c->lines[c->cursorRow - 1]) == prompt) {
				*promptRow = c->cursorRow - 1;
				return "prompt";
			}
			return std::nullopt;
		},
		[this, command, prompt, promptRow, before, beforeCursor, reply](const std::string& reason, int used) {
			std::string w;
			auto c = readConsole(w);
			Json r = Json::object();
			r["command"] = command;
			r["prompt"] = prompt;
			// (the prompt coming back is the end asked for: "text_match")
			r["stop_reason"] = reason == "prompt" ? std::string("text_match") : reason;
			r["frames_used"] = used;
			Json out = Json::array();
			if (c) {
				int end = (*promptRow >= 0) ? *promptRow
				        : (c->cursorRow >= 0 ? c->cursorRow : int(c->lines.size()));
				// The command was typed on the cursor row of before; find
				// how far the screen scrolled since (the rows above it
				// moved up by that much).
				int echo = -1;
				int r0 = beforeCursor.first;
				for (int k = 0; k <= r0; ++k) {
					bool same = true;
					for (int i = 0; i + k < r0 && i < int(c->lines.size()); ++i) {
						if (c->lines[i] != before[i + k]) { same = false; break; }
					}
					if (same) { echo = r0 - k; break; }
				}
				for (int row = echo + 1; row < end; ++row) out.push(c->lines[row]);
				r["console"] = consoleJson(*c);
			}
			r["output"] = out;
			bool ok = reason == "prompt" || reason == "breakpoint";
			if (!ok) {
				r["error"] = errorObject("limit_exceeded",
					"the prompt did not come back within " + std::to_string(used) + " frames");
			}
			reply(r, !ok);
		}, untilBreak);
}


// --- L2 ---------------------------------------------------------------------

TclObject ArclMcpServer::tclObj(std::string_view cmd)
{
	try {
		return reactor.getGlobalCommandController().executeCommand(std::string(cmd));
	} catch (CommandException& e) {
		throw ArclError(e.getMessage());
	}
}

// spec 12.4: an integer, or a hex string with 0x / 0X / $ / # (MSX) or an
// h / H suffix. A string with neither is refused (neither decimal nor hex).
static int parseAddress(const Json& j, const char* what)
{
	if (j.isNumber()) {
		if (!j.isInt() && j.getDouble() != std::floor(j.getDouble())) {
			throw ArclError(std::string(what) + ": not an integer");
		}
		int64_t v = j.getInt();
		if (v < INT32_MIN || v > INT32_MAX) throw ArclError(std::string(what) + ": out of range");
		return int(v);
	}
	if (!j.isString()) throw ArclError(std::string(what) + ": give an integer or a hex string (\"0x4000\")");
	std::string s = j.getString();
	std::string digits;
	if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) digits = s.substr(2);
	else if (s.size() > 1 && (s[0] == '$' || s[0] == '#')) digits = s.substr(1);
	else if (s.size() > 1 && (s.back() == 'h' || s.back() == 'H')) digits = s.substr(0, s.size() - 1);
	else {
		throw ArclError(std::string(what) + ": '" + s + "' has no hex marker: write 0x" + s +
		                " (or $, # prefix / h suffix), or give an integer");
	}
	if (digits.empty() || digits.size() > 8 ||
	    !std::ranges::all_of(digits, [](char c) { return isxdigit(static_cast<unsigned char>(c)) != 0; })) {
		throw ArclError(std::string(what) + ": cannot parse '" + s + "'");
	}
	auto v = std::stoul(digits, nullptr, 16);
	if (v > unsigned(INT32_MAX)) throw ArclError(std::string(what) + ": out of range");
	return int(v);
}

std::string ArclMcpServer::disasmAt(int address)
{
	auto& interp = reactor.getInterpreter();
	auto l = tclObj("debug disasm " + std::to_string(address & 0xFFFF));
	std::string text(l.getListIndex(interp, 0).getString());
	while (!text.empty() && text.back() == ' ') text.pop_back();
	return text;
}

void ArclMcpServer::onHit(std::span<const TclObject> tokens)
{
	// inside the emulation, during the instruction that hit
	if (tokens.size() < 4) return;
	std::string id(tokens[1].getString());
	std::string kind(tokens[2].getString());
	std::string space(tokens[3].getString());

	if (id == "tmp") {
		// the temporary breakpoint of a step over: the step is done
		if (wait && !waitFinished) {
			stopReason = "step";
			waitFinished = true;
			try { tcl("after cancel " + wait->afterId); } catch (...) {}
			breakNow();
			try {
				tcl("set throttle " + (wait->prevThrottle.empty() ? std::string("on") : wait->prevThrottle));
			} catch (...) {}
			execute("\x01stopped");
		}
		return;
	}

	// spec 12.10: id type pc address size value is_write description
	Json h = Json::object();
	int n = std::atoi(id.c_str());
	h["id"] = n;
	auto bpIt = breakpoints.find(n);
	if (bpIt != breakpoints.end()) ++bpIt->second.hits;
	int pc = 0;
	try { pc = std::stoi(tcl("reg pc")); } catch (...) {}
	h["pc"] = hex0x(unsigned(pc), 4);
	std::string instr;
	try { instr = disasmAt(pc); } catch (...) {}
	h["instruction"] = instr;
	h["type"] = kind; // exec / read / write (an 'access' breakpoint says which)
	h["frame"] = frame();
	std::string desc;
	if (kind == "exec") {
		h["address"] = hex0x(unsigned(pc), 4);
		h["size"] = 1;
		h["is_write"] = false;
		desc = "execution reached " + hex0x(unsigned(pc), 4) + " (" + instr + ")";
	} else {
		int addr = -1, value = -1;
		try { addr = std::stoi(tcl("set ::wp_last_address")); } catch (...) {}
		if (space == "io" && addr >= 0) addr &= 0xFF; // (the high byte is B or A)
		if (kind == "write") {
			try { value = std::stoi(tcl("set ::wp_last_value")); } catch (...) {}
		} else if (addr >= 0) {
			// a read: the value as it is (peek, without side effects)
			try {
				value = std::stoi(tcl((space == "io" ? "debug read ioports " : "debug read memory ")
				                      + std::to_string(addr)));
			} catch (...) {}
		}
		bool io = (space == "io");
		std::string a = hex0x(unsigned(std::max(addr, 0)), io ? 2 : 4);
		h["space"] = space;
		h["address"] = a;
		h["size"] = 1;
		h["is_write"] = (kind == "write");
		if (value >= 0) h["value"] = hex0x(unsigned(value), 2);
		desc = std::string(kind == "write" ? "write of " : "read of ") +
		       (value >= 0 ? hex0x(unsigned(value), 2) : std::string("a byte")) +
		       " (1 byte) " + (kind == "write" ? "to " : "from ") +
		       (io ? "I/O port " : "memory ") + a +
		       " by the instruction at " + hex0x(unsigned(pc), 4) + " (" + instr + ")";
	}
	h["description"] = desc;

	if (wait && !waitFinished) {
		if (!wait->untilBreak) return; // spec 12.3: hits stop only with until_break
		lastHit = h;
		stopReason = "breakpoint";
		waitFinished = true;
		try { tcl("after cancel " + wait->afterId); } catch (...) {}
		breakNow();
		try {
			tcl("set throttle " + (wait->prevThrottle.empty() ? std::string("on") : wait->prevThrottle));
		} catch (...) {}
		execute("\x01stopped");
		return;
	}
	lastHit = h;
	if (stepCont) {
		stepHit = true; // during a single step (reported with until_break)
		return;
	}
	// spec 12.3: running continuously (arcl_resume): stop like a debugger
	// breakpoint; arcl_status and arcl_pause report the hit as 'break'
	freeRunBreak = true;
	breakNow();
}

void ArclMcpServer::onStepped()
{
	if (!stepCont) return;
	auto k = std::move(stepCont);
	stepCont = nullptr;
	k();
}

void ArclMcpServer::installBreakpoint(Breakpoint& bp)
{
	auto cmdFor = [&](const char* kind) {
		return makeTclList("__arcl_hit", bp.id, kind, bp.space);
	};
	auto addWp = [&](const char* wpType, const char* kind) {
		auto region = makeTclList(bp.address, bp.address + bp.length - 1);
		auto cmd = makeTclList("debug", "watchpoint", "create", "-type", wpType,
		                       "-address", region, "-command", cmdFor(kind));
		bp.osIds.emplace_back(tclObj(cmd.getString()).getString());
	};
	bool io = (bp.space == "io");
	if (bp.type == "exec") {
		for (int i = 0; i < bp.length; ++i) {
			auto cmd = makeTclList("debug", "breakpoint", "create", "-address",
			                       (bp.address + i) & 0xFFFF, "-command", cmdFor("exec"));
			bp.osIds.emplace_back(tclObj(cmd.getString()).getString());
		}
	}
	if (bp.type == "read" || bp.type == "access") addWp(io ? "read_io" : "read_mem", "read");
	if (bp.type == "write" || bp.type == "access") addWp(io ? "write_io" : "write_mem", "write");
}

void ArclMcpServer::uninstallBreakpoint(Breakpoint& bp)
{
	for (const auto& os : bp.osIds) {
		bool isBp = os.starts_with("bp");
		try {
			tcl(std::string("debug ") + (isBp ? "breakpoint" : "watchpoint") + " remove " + os);
		} catch (...) {}
	}
	bp.osIds.clear();
}

void ArclMcpServer::reinstallBreakpoints()
{
	for (auto& [id, bp] : breakpoints) {
		uninstallBreakpoint(bp);
		try { installBreakpoint(bp); } catch (...) {}
	}
}

Json ArclMcpServer::breakpointJson(const Breakpoint& bp) const
{
	Json j = Json::object();
	j["id"] = bp.id;
	j["type"] = bp.type;
	j["space"] = bp.space;
	j["address"] = hex0x(unsigned(bp.address), bp.space == "io" ? 2 : 4);
	j["length"] = bp.length;
	j["hits"] = bp.hits;
	return j;
}

void ArclMcpServer::toolBreakpoint(const Json& args, Reply reply)
{
	const auto& action = args["action"].getString();
	Json r = Json::object();
	if (action == "add") {
		Breakpoint bp;
		bp.type = args.has("type") ? args["type"].getString() : "exec";
		bp.space = args.has("space") ? args["space"].getString() : "memory";
		bp.type = lower(bp.type);
		bp.space = lower(bp.space);
		if (bp.type != "exec" && bp.type != "read" && bp.type != "write" && bp.type != "access") {
			throw ArclError("type: exec, read, write or access");
		}
		if (bp.space != "memory" && bp.space != "io") throw ArclError("space: memory or io");
		if (bp.type == "exec" && bp.space == "io") throw ArclError("exec breakpoints are for memory");
		if (!args.has("address")) throw ArclError("address is required");
		bp.address = parseAddress(args["address"], "address");
		bp.length = int(args["length"].getInt(1));
		int limit = (bp.space == "io") ? 0x100 : 0x10000;
		if (bp.address < 0 || bp.address >= limit) throw ArclError("address out of range");
		if (bp.length < 1 || bp.address + bp.length > limit) throw ArclError("length goes past the end of the space");
		if (bp.type == "exec" && bp.length > 64) throw ArclError("exec: length at most 64", "limit_exceeded");
		bp.id = nextBpId++;
		installBreakpoint(bp);
		r["id"] = bp.id;
		r["breakpoint"] = breakpointJson(bp);
		breakpoints[bp.id] = std::move(bp);
	} else if (action == "remove") {
		const auto& idArg = args.has("id") ? args["id"] : args["bp_id"]; // (bp_id: old name)
		if (!idArg.isInt()) throw ArclError("remove: give the 'id' that add returned");
		int id = int(idArg.getInt());
		auto it = breakpoints.find(id);
		if (it == breakpoints.end()) throw ArclError("no breakpoint with id " + std::to_string(id), "not_found");
		uninstallBreakpoint(it->second);
		r["removed"] = id;
		breakpoints.erase(it);
	} else if (action == "clear") {
		for (auto& [id, bp] : breakpoints) uninstallBreakpoint(bp);
		r["removed"] = int64_t(breakpoints.size());
		breakpoints.clear();
	} else if (action != "list") {
		throw ArclError("action: add, remove, clear or list");
	}
	Json list = Json::array();
	for (const auto& [id, bp] : breakpoints) list.push(breakpointJson(bp));
	r["breakpoints"] = list;
	if (!lastHit.isNull()) r["last_break"] = lastHit;
	reply(r, false);
}

static constexpr std::array<const char*, 12> WORD_REGS = {
	"AF", "BC", "DE", "HL", "AF2", "BC2", "DE2", "HL2", "IX", "IY", "SP", "PC"};

void ArclMcpServer::toolRegisters(Reply reply)
{
	Json r = Json::object();
	Json regs = Json::object();
	for (const char* n : WORD_REGS) {
		std::string lower(n);
		for (auto& c : lower) c = char(tolower(c));
		regs[lower] = hex0x(unsigned(std::stoi(tcl(std::string("reg ") + n))), 4);
	}
	for (const char* n : {"I", "R", "IM", "IFF"}) {
		std::string lower(n);
		for (auto& c : lower) c = char(tolower(c));
		regs[lower] = hex0x(unsigned(std::stoi(tcl(std::string("reg ") + n))), 2);
	}
	r["registers"] = regs;
	int f = std::stoi(tcl("reg F"));
	std::string flags;
	static constexpr std::array<std::pair<int, char>, 8> bits = {{
		{7, 'S'}, {6, 'Z'}, {5, 'y'}, {4, 'H'}, {3, 'x'}, {2, 'P'}, {1, 'N'}, {0, 'C'}}};
	for (auto [b, ch] : bits) flags += (f & (1 << b)) ? ch : '-';
	r["flags"] = flags; // S Z y H x P/V N C (y/x: undocumented bits 5/3)
	int pc = std::stoi(tcl("reg PC"));
	r["instruction"] = disasmAt(pc);
	r["cpu_break"] = MSXCPUInterface::isBreaked();
	if (auto* b = board()) {
		// in HALT a step is one halt cycle, until an interrupt comes
		r["halted"] = bool(b->getCPU().getRegisters().getHALT());
	}
	reply(r, false);
}

void ArclMcpServer::toolWriteRegisters(const Json& args, Reply reply)
{
	static const std::set<std::string> words = {
		"AF", "BC", "DE", "HL", "AF2", "BC2", "DE2", "HL2", "IX", "IY", "SP", "PC"};
	static const std::set<std::string> bytes = {
		"A", "F", "B", "C", "D", "E", "H", "L", "A2", "F2", "B2", "C2", "D2", "E2", "H2", "L2",
		"IXH", "IXL", "IYH", "IYL", "I", "R", "IM", "IFF"};
	const auto& regs = args["registers"].getObject();
	if (regs.empty()) throw ArclError("registers: give at least one, e.g. {\"pc\": \"0x4000\"}");
	// validate all first, then write (nothing is written on an error)
	std::vector<std::pair<std::string, int>> todo;
	for (const auto& [k, v] : regs) {
		std::string n = k;
		for (auto& c : n) c = char(toupper(static_cast<unsigned char>(c)));
		if (n == "AF'" ) n = "AF2";
		int value = parseAddress(v, k.c_str());
		int max = words.contains(n) ? 0xFFFF : bytes.contains(n) ? 0xFF : -1;
		if (max < 0) throw ArclError("unknown register '" + k + "'");
		if (n == "IM") max = 2;
		if (value < 0 || value > max) throw ArclError(k + ": out of range");
		todo.emplace_back(n, value);
	}
	Json written = Json::object();
	for (const auto& [n, v] : todo) {
		tcl("reg " + n + " " + std::to_string(v));
		written[n] = hex0x(unsigned(v), words.contains(n) ? 4 : 2);
	}
	toolRegisters([reply, written](Json r, bool e) {
		r["written"] = written;
		reply(r, e);
	});
}

// The size of an openMSX debuggable, not_found when there is none of that name.
unsigned ArclMcpServer::spaceSize(const std::string& space)
{
	auto list = tclObj("debug list");
	auto& interp = reactor.getInterpreter();
	bool found = false;
	for (unsigned i = 0; i < list.getListLength(interp); ++i) {
		if (list.getListIndex(interp, i).getString() == space) { found = true; break; }
	}
	if (!found) {
		throw ArclError("unknown space '" + space + "' (see 'debug list' names, e.g. memory, VRAM)", "not_found");
	}
	return unsigned(std::stoul(tclObj(makeTclList("debug", "size", space).getString()).getString().data()));
}

void ArclMcpServer::toolReadMem(const Json& args, Reply reply)
{
	std::string space = args.has("space") ? args["space"].getString() : "memory";
	unsigned size = spaceSize(space);
	if (!args.has("address")) throw ArclError("address is required");
	int address = parseAddress(args["address"], "address");
	int length = int((args.has("length") ? args["length"] : args["count"]).getInt(256));
	if (length < 1 || length > 4096) throw ArclError("length: 1..4096", length > 4096 ? "limit_exceeded" : "bad_argument");
	if (address < 0 || unsigned(address) >= size) throw ArclError("address outside the space (size " + std::to_string(size) + ")");
	auto& interp = reactor.getInterpreter();
	std::vector<uint8_t> data;
	unsigned a = unsigned(address);
	int left = length;
	while (left > 0) {
		unsigned n = std::min<unsigned>(unsigned(left), size - a);
		auto blk = tclObj(makeTclList("debug", "read_block", space, a, n).getString());
		auto bin = blk.getBinary(interp);
		data.insert(data.end(), bin.begin(), bin.end());
		left -= int(n);
		a = (a + n) % size;
	}
	std::string hexs;
	Json dump = Json::array();
	int width = size > 0x10000 ? 5 : 4;
	for (size_t i = 0; i < data.size(); i += 16) {
		std::string line = hex0x((unsigned(address) + unsigned(i)) % size, width) + ":";
		std::string ascii;
		for (size_t j = i; j < std::min(data.size(), i + 16); ++j) {
			line += " " + hexByte(data[j]);
			ascii += (data[j] >= 0x20 && data[j] < 0x7F) ? char(data[j]) : '.';
		}
		dump.push(line + "  " + ascii);
	}
	for (auto b : data) hexs += hexByte(b);
	Json r = Json::object();
	r["space"] = space;
	r["address"] = hex0x(unsigned(address), width);
	r["length"] = int64_t(data.size());
	r["data"] = hexs;  // spec 12.4
	r["dump"] = dump;  // (16 bytes per line + ASCII, for reading)
	reply(r, false);
}

void ArclMcpServer::toolWriteMem(const Json& args, Reply reply)
{
	std::string space = args.has("space") ? args["space"].getString() : "memory";
	if (!args.has("address")) throw ArclError("address is required");
	int address = parseAddress(args["address"], "address");
	std::vector<uint8_t> data;
	// spec 12.4: 'data' (hex string); old names data_hex / hex, or a list of bytes
	const Json* d = &args["data"];
	if (d->isNull()) d = &args["data_hex"];
	if (d->isNull()) d = &args["hex"];
	if (d->isString()) {
		std::string h;
		for (char c : d->getString()) {
			if (isxdigit(static_cast<unsigned char>(c))) h += c;
			else if (c != ' ' && c != ',' && c != '\t') throw ArclError(std::string("data: '") + c + "' is not a hex digit");
		}
		if (h.size() % 2) throw ArclError("data: odd number of hex digits");
		for (size_t i = 0; i < h.size(); i += 2) data.push_back(uint8_t(std::stoi(h.substr(i, 2), nullptr, 16)));
	} else if (d->isArray()) {
		for (const auto& e : d->getArray()) {
			int v = parseAddress(e, "data");
			if (v < 0 || v > 255) throw ArclError("data: bytes are 0..255");
			data.push_back(uint8_t(v));
		}
	} else {
		throw ArclError("data: give a hex string (\"3e01c9\")");
	}
	if (data.empty()) throw ArclError("data: no bytes");
	if (data.size() > 4096) throw ArclError("data: at most 4096 bytes", "limit_exceeded");
	unsigned size = spaceSize(space);
	if (address < 0 || unsigned(address) >= size) throw ArclError("address outside the space");
	for (size_t i = 0; i < data.size(); ++i) {
		(void)tclObj(makeTclList("debug", "write", space, (unsigned(address) + unsigned(i)) % size, data[i]).getString());
	}
	Json r = Json::object();
	r["space"] = space;
	r["address"] = hex0x(unsigned(address), size > 0x10000 ? 5 : 4);
	r["written"] = int64_t(data.size());
	reply(r, false);
}

void ArclMcpServer::toolDisasm(const Json& args, Reply reply)
{
	auto& interp = reactor.getInterpreter();
	int pc = std::stoi(tcl("reg PC"));
	int address = args.has("address") ? parseAddress(args["address"], "address") : pc;
	int count = int(args["count"].getInt(16));
	if (count < 1 || count > 256) throw ArclError("count: 1..256");
	Json lines = Json::array();
	unsigned a = unsigned(address) & 0xFFFF;
	for (int i = 0; i < count; ++i) {
		auto l = tclObj("debug disasm " + std::to_string(a));
		std::string text(l.getListIndex(interp, 0).getString());
		while (!text.empty() && text.back() == ' ') text.pop_back();
		std::string bytes;
		unsigned n = unsigned(l.getListLength(interp)) - 1;
		for (unsigned j = 1; j <= n; ++j) {
			if (j > 1) bytes += ' ';
			bytes += std::string(l.getListIndex(interp, j).getString());
		}
		Json e = Json::object();
		e["address"] = hex0x(a, 4);
		e["bytes"] = lower(bytes);
		e["text"] = text;
		if (int(a) == pc) e["pc"] = true;
		lines.push(e);
		a = (a + std::max(n, 1u)) & 0xFFFF;
	}
	Json r = Json::object();
	r["lines"] = lines;
	reply(r, false);
}

void ArclMcpServer::toolStack(const Json& args, Reply reply)
{
	int count = int(args["count"].getInt(8));
	if (count < 1 || count > 64) throw ArclError("count: 1..64");
	int sp = std::stoi(tcl("reg SP"));
	Json words = Json::array();
	for (int i = 0; i < count; ++i) {
		unsigned a = unsigned(sp + 2 * i) & 0xFFFF;
		int lo = std::stoi(tcl("debug read memory " + std::to_string(a)));
		int hi = std::stoi(tcl("debug read memory " + std::to_string((a + 1) & 0xFFFF)));
		Json e = Json::object();
		e["address"] = hex0x(a, 4);
		e["value"] = hex0x(unsigned(lo | (hi << 8)), 4);
		words.push(e);
	}
	Json r = Json::object();
	r["sp"] = hex0x(unsigned(sp), 4);
	r["words"] = words;
	reply(r, false);
}

void ArclMcpServer::stepOnce(bool over, int maxFrames, bool untilBreak,
                             std::function<void(const std::string& reason)> k)
{
	if (!MSXCPUInterface::isBreaked()) {
		// Stop first; start stepping only after that BREAK event has been
		// delivered (else it would look like the end of the step).
		breakNow();
		stepCont = [this, over, maxFrames, untilBreak, k] { stepOnce(over, maxFrames, untilBreak, k); };
		execute("\x01stepped");
		return;
	}
	int pc = std::stoi(tcl("reg PC"));
	auto& interp = reactor.getInterpreter();
	auto l = tclObj("debug disasm " + std::to_string(pc));
	std::string text(l.getListIndex(interp, 0).getString());
	unsigned len = unsigned(l.getListLength(interp)) - 1;
	bool callLike = false;
	for (const char* p : {"call", "rst", "ldir", "cpir", "inir", "otir", "lddr", "cpdr",
	                      "indr", "otdr", "halt"}) {
		if (text.starts_with(p)) callLike = true;
	}
	if (over && callLike) {
		Breakpoint tmp;
		tmp.id = 0;
		tmp.type = "exec";
		tmp.space = "memory";
		tmp.address = int((unsigned(pc) + len) & 0xFFFF);
		auto cmd = makeTclList("debug", "breakpoint", "create", "-address", tmp.address,
		                       "-command", makeTclList("__arcl_hit", "tmp", "exec", "memory"));
		tmp.osIds.emplace_back(tclObj(cmd.getString()).getString());
		tempBp = std::move(tmp);
		// the temporary breakpoint ends it with "step"; a user breakpoint
		// inside the call with "breakpoint" (only with until_break)
		runFrames(maxFrames, nullptr, [this, k](const std::string& reason, int) {
			if (tempBp) { uninstallBreakpoint(*tempBp); tempBp.reset(); }
			k(reason);
		}, untilBreak);
		return;
	}
	stepHit = false;
	freeRunBreak = false;
	stepCont = [this, k, untilBreak] {
		bool hit = stepHit;
		stepHit = false;
		k(hit && untilBreak ? "breakpoint" : "step");
	};
	tcl("after break __arcl_stepped");
	tcl("debug step");
}

void ArclMcpServer::toolStep(const Json& args, Reply reply)
{
	int count = int(args["count"].getInt(1));
	bool over = args["over"].getBool(false);
	// 'frames': the most a step over may run (old name 'max_frames')
	int maxFrames = framesArg(args, 600, "max_frames");
	bool untilBreak = untilBreakArg(args);
	if (count < 1 || count > 1000) throw ArclError("count: 1..1000", count > 1000 ? "limit_exceeded" : "bad_argument");
	int startFrame = frame();
	auto done = std::make_shared<int>(0);
	auto next = std::make_shared<std::function<void(const std::string&)>>();
	// (stepOnce works on copies of *next, so *next can be cleared at the end
	// to break the reference cycle)
	*next = [this, count, over, maxFrames, untilBreak, startFrame, done,
	         next, reply](const std::string& reason) {
		++*done;
		if (*done < count && reason == "step") {
			stepOnce(over, maxFrames, untilBreak, *next);
			return;
		}
		*next = nullptr;
		toolRegisters([reply, reason, done, startFrame, this](Json r, bool e) {
			r["steps"] = *done;
			// "step", "breakpoint" (until_break) or "frames" (a step over
			// that did not come back within 'frames')
			r["stop_reason"] = reason;
			r["frames_used"] = std::max(0, frame() - startFrame);
			if (reason == "breakpoint") r["break"] = lastHit;
			reply(r, e);
		});
		processQueue();
	};
	stepOnce(over, maxFrames, untilBreak, *next);
}

} // namespace openmsx
