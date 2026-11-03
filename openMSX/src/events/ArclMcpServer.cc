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
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace openmsx {

using arcl::Json;

static constexpr int LAYER_CONTROL = -1;
static constexpr int MAX_RUN_FRAMES = 60 * 60 * 60; // one hour of frames
static constexpr int MAX_MACRO_STEPS = 256;
static constexpr int MAX_MACRO_FRAMES = 60 * 60 * 10; // ten minutes
static constexpr int MAX_SCREENSHOT_PIXELS = 2048 * 2048;

struct ArclError : std::runtime_error {
	using std::runtime_error::runtime_error;
};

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
	Json msg;
	try {
		msg = Json::parse(line);
	} catch (std::exception& e) {
		sendError(Json(), -32700, e.what());
		return;
	}
	const Json& id = msg["id"];
	bool isRequest = msg.has("id");
	const std::string& method = msg["method"].getString();
	const Json& params = msg["params"];

	if (method == "initialize") {
		Json r = Json::object();
		auto pv = params["protocolVersion"].getString();
		r["protocolVersion"] = pv.empty() ? std::string("2025-06-18") : pv;
		Json caps = Json::object();
		Json toolsCap = Json::object();
		toolsCap["listChanged"] = false;
		caps["tools"] = toolsCap;
		r["capabilities"] = caps;
		Json info = Json::object();
		info["name"] = "openmsx-arcl";
		info["version"] = std::string(Version::full());
		r["serverInfo"] = info;
		std::string lay = "Control";
		for (int l : layers) lay += ", L" + std::to_string(l);
		r["instructions"] = std::string(
			"ARCL (AI Retro Computer Laboratory) server for openMSX, machine 'msx' "
			"(spec v0.5). Observe -> Think -> Act: the machine does not run while you "
			"think. It starts stopped; advance it with arcl_run (frames = VDP frames, "
			"~60 or ~50 per second), look with arcl_screenshot, act with the input "
			"tools. Every response carries 'frame' and 'state'; tools that advance "
			"the machine also return 'frames_used'. Layers enabled: ") + lay + ".";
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
		Json args = params["arguments"];
		if (!args.isObject()) args = Json::object();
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
	if (wait && !waitFinished) return "stepping";
	return isStopped() ? "stopped" : "running";
}

Json ArclMcpServer::withCommon(Json result)
{
	if (!result.isObject()) {
		Json r = Json::object();
		r["value"] = result;
		result = r;
	}
	result["frame"] = frame();
	auto st = stateName();
	result["state"] = st;
	result["running"] = (st != "stopped");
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
	bool ignoreHits = forceIgnoreHits;
	forceIgnoreHits = false;
	if (!board() || !vdp()) throw ArclError("no machine");
	if (pred) {
		if (auto r = pred()) { done(*r, 0); return; }
	}
	if (maxFrames <= 0) { done("frames", 0); return; }

	wait.emplace();
	wait->maxFrames = maxFrames;
	wait->startFrame = 0; // counts ticks (frame starts passed)
	wait->pred = std::move(pred);
	wait->done = std::move(done);
	wait->untilBreak = untilBreak || (layerEnabled(2) && !ignoreHits);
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
	    "exactly at a frame start; returns stop_reason and frames_used. With L1, "
	    "'text_match' stops earlier when the text appears on the text screen. With L2, "
	    "a breakpoint / watchpoint hit stops it at once (instruction exact) with "
	    "stop_reason 'breakpoint' and a 'break' report; 'until_break' (default true "
	    "with L2) false ignores hits. Synchronous: the reply comes when the machine "
	    "has stopped.",
	    R"J({"type":"object","properties":{"frames":{"type":"integer","minimum":0,"description":"frames to run (maximum when a stop condition is given)"},"text_match":{"type":"string","description":"L1: stop when this text is on the console"},"until_break":{"type":"boolean","description":"L2: stop at breakpoint / watchpoint hits (default true with L2)"}}})J",
	    [this](const Json& a, Reply r) { toolRun(a, std::move(r)); });
	add("arcl_pause", LAYER_CONTROL, "Control",
	    "Stops the machine now (CPU break). Use it to think while continuously running.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) {
		    breakNow();
		    r(withCommon(Json::object()), false);
	    });
	add("arcl_resume", LAYER_CONTROL, "Control",
	    "Runs the machine continuously in real time (until arcl_pause or arcl_run).",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) {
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
		    tcl("reset");
		    if (stopped) breakNow();
		    reinstallBreakpoints();
		    r(withCommon(Json::object()), false);
	    });
	add("arcl_save_state", LAYER_CONTROL, "Control",
	    "Saves the whole machine state in the named slot (openMSX savestate).",
	    R"J({"type":"object","properties":{"name":{"type":"string","pattern":"^[A-Za-z0-9_-]+$"}},"required":["name"]})J",
	    [this](const Json& a, Reply r) {
		    const auto& name = a["name"].getString();
		    if (name.empty() || !std::ranges::all_of(name, [](char c) {
			    return isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; })) {
			    throw ArclError("name: use letters, digits, '_' and '-'");
		    }
		    TclObject cmd = makeTclList("savestate", name);
		    auto file = tcl(cmd.getString());
		    Json res = Json::object();
		    res["name"] = name;
		    res["file"] = file;
		    r(withCommon(res), false);
	    });
	add("arcl_load_state", LAYER_CONTROL, "Control",
	    "Restores the machine state of the named slot; 'frame' returns to the saved value. "
	    "The execution state (stopped/running) is kept.",
	    R"J({"type":"object","properties":{"name":{"type":"string","pattern":"^[A-Za-z0-9_-]+$"}},"required":["name"]})J",
	    [this](const Json& a, Reply r) {
		    const auto& name = a["name"].getString();
		    if (name.empty() || !std::ranges::all_of(name, [](char c) {
			    return isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; })) {
			    throw ArclError("name: use letters, digits, '_' and '-'");
		    }
		    bool stopped = isStopped();
		    TclObject cmd = makeTclList("loadstate", name);
		    tcl(cmd.getString());
		    heldKeys.clear(); // the restored keyboard matrix is the saved one
		    if (stopped) breakNow();
		    reinstallBreakpoints(); // the debugger state belongs to the old machine
		    Json res = Json::object();
		    res["name"] = name;
		    r(withCommon(res), false);
	    });

	// L0
	add("arcl_screenshot", 0, "Observation",
	    "The current frame as PNG (raw MSX output incl. border: 320x240, or 640x480 for "
	    "512-dot / interlaced modes). Crop with x/y/w/h (frame coordinates) and enlarge "
	    "with integer 'scale' (nearest neighbour only). 'grid' draws cell boundaries every "
	    "N frame pixels (e.g. 8). 'path' also saves the PNG under the MCP root, "
	    "'inline'=false leaves the image out of the reply. Does not advance the machine. "
	    "Shows the active video source (see arcl_status).",
	    R"J({"type":"object","properties":{"x":{"type":"integer","minimum":0},"y":{"type":"integer","minimum":0},"w":{"type":"integer","minimum":1},"h":{"type":"integer","minimum":1},"scale":{"type":"integer","minimum":1,"maximum":16},"grid":{"type":"integer","minimum":0},"path":{"type":"string"},"inline":{"type":"boolean"}}})J",
	    [this](const Json& a, Reply r) { toolScreenshot(a, std::move(r)); });
	add("arcl_key", 0, "Action",
	    "MSX keyboard key(s): action press / release / tap (default). 'tap' holds the "
	    "key(s) for 'frames' frames (default 2) while the machine runs, then releases "
	    "and stops. Keys: A-Z, 0-9, SPACE, RETURN, ESC, TAB, BS, STOP, SELECT, HOME, INS, "
	    "DEL, UP, DOWN, LEFT, RIGHT, SHIFT, CTRL, GRAPH, CAPS, CODE (KANA), F1-F5, "
	    "KP0-KP9, or 'row,bit' of the key matrix. Pass an array for a combination. "
	    "Use arcl_type for symbols (layout dependent). Pressed keys stay pressed across "
	    "arcl_run (see arcl_input_state).",
	    R"J({"type":"object","properties":{"key":{"oneOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},"action":{"type":"string","enum":["tap","press","release"]},"frames":{"type":"integer","minimum":1}},"required":["key"]})J",
	    [this](const Json& a, Reply r) { toolKey(a, std::move(r)); });
	add("arcl_type", 0, "Action",
	    "Types a text with the keyboard (openMSX 'type': uses the machine's keyboard "
	    "layout, '\\n' is RETURN). Advances the machine until all characters are typed "
	    "(at most 'max_frames') and returns frames_used.",
	    R"J({"type":"object","properties":{"text":{"type":"string"},"max_frames":{"type":"integer","minimum":1}},"required":["text"]})J",
	    [this](const Json& a, Reply r) { toolType(a, std::move(r)); });
	add("arcl_mouse", 0, "Action",
	    "MSX mouse in joystick port 'port' (A default; plugged automatically): move by "
	    "dx/dy (MSX mouse units, + = right / down) and/or a button (left/right) with "
	    "action press / release / tap / move. 'tap' and 'frames' advance the machine.",
	    R"J({"type":"object","properties":{"dx":{"type":"integer"},"dy":{"type":"integer"},"button":{"type":"string","enum":["left","right"]},"action":{"type":"string","enum":["move","press","release","tap"]},"frames":{"type":"integer","minimum":0},"port":{"type":"string","enum":["A","B"]}}})J",
	    [this](const Json& a, Reply r) { toolMouse(a, std::move(r)); });
	add("arcl_joypad", 0, "Action",
	    "MSX joystick in port 1 or 2 (msxjoystick1/2, plugged automatically): buttons "
	    "up/down/left/right/a/b with action press / release / tap (default, 'frames' "
	    "frames, default 2).",
	    R"J({"type":"object","properties":{"port":{"type":"integer","enum":[1,2]},"buttons":{"oneOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},"action":{"type":"string","enum":["tap","press","release"]},"frames":{"type":"integer","minimum":1}},"required":["buttons"]})J",
	    [this](const Json& a, Reply r) { toolJoypad(a, std::move(r)); });
	add("arcl_clear_input", 0, "Action",
	    "Releases all keys, joystick buttons and mouse buttons (the inputs given by ARCL; "
	    "keys pressed on the host keyboard stay as they are).",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolClearInput(std::move(r)); });
	add("arcl_input_state", 0, "Observation",
	    "The inputs held now: keys pressed by ARCL, all keys down in the MSX key matrix, "
	    "joystick / mouse buttons per port, and whether 'type' is still typing.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolInputState(std::move(r)); });
	add("arcl_input_macro", 0, "Action",
	    "Runs a timeline in one call: 'steps' is a list of {tool, args} with the same "
	    "arguments as the single tools (arcl_key, arcl_type, arcl_mouse, arcl_joypad, "
	    "arcl_clear_input, arcl_run, arcl_screenshot, arcl_input_state, "
	    "arcl_console_read). Stops at the first failing step and reports how many "
	    "were applied (nothing is rolled back); a step that stops at a breakpoint / "
	    "watchpoint (L2) also ends it (stop_reason 'breakpoint'). Limits: 256 steps, "
	    "36000 frames.",
	    R"J({"type":"object","properties":{"steps":{"type":"array","items":{"type":"object","properties":{"tool":{"type":"string"},"args":{"type":"object"}},"required":["tool"]}}},"required":["steps"]})J",
	    [this](const Json& a, Reply r) { toolInputMacro(a, std::move(r)); });

	// L1
	add("arcl_console_read", 1, "Observation",
	    "The text screen (SCREEN 0 width 40/80, SCREEN 1) as UTF-8 lines, read from VRAM "
	    "with the machine's character set, and the BIOS cursor position. Fails in "
	    "graphic modes.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolConsoleRead(std::move(r)); });
	add("arcl_command", 1, "Action",
	    "Types 'command' + RETURN at the BASIC / MSX-DOS prompt, runs until the prompt "
	    "comes back (at most 'max_frames', default 600) and returns the output lines. "
	    "The prompt is the one on screen before typing ('Ok', 'A>') unless 'prompt' is "
	    "given. Same as arcl_type + arcl_run(text) + arcl_console_read.",
	    R"J({"type":"object","properties":{"command":{"type":"string"},"prompt":{"type":"string"},"max_frames":{"type":"integer","minimum":1}},"required":["command"]})J",
	    [this](const Json& a, Reply r) { toolCommand(a, std::move(r)); });

	// L2
	add("arcl_registers", 2, "Observation",
	    "Z80 registers (AF BC DE HL, the alternate set, IX IY SP PC I R IM IFF) as hex, the "
	    "decoded flags and the instruction at PC.",
	    R"J({"type":"object","properties":{}})J",
	    [this](const Json&, Reply r) { toolRegisters(std::move(r)); });
	add("arcl_write_registers", 2, "Action",
	    "Writes the given registers only (others unchanged): e.g. {\"registers\": "
	    "{\"pc\": \"0x4000\", \"a\": 5}}. Names as in arcl_registers plus 8-bit ones "
	    "(a f b c d e h l, ixh ixl iyh iyl).",
	    R"J({"type":"object","properties":{"registers":{"type":"object"}},"required":["registers"]})J",
	    [this](const Json& a, Reply r) { toolWriteRegisters(a, std::move(r)); });
	add("arcl_read_mem", 2, "Observation",
	    "Reads 'length' bytes (max 4096) at 'address' (number or hex string). 'space' is "
	    "an openMSX debuggable: 'memory' (default, what the Z80 sees with the current "
	    "slot selection), 'VRAM', 'physical VRAM', 'ioports', 'slotted memory', ... "
	    "Returns hex and a 16-bytes-per-line dump.",
	    R"J({"type":"object","properties":{"address":{"type":["integer","string"]},"length":{"type":"integer","minimum":1,"maximum":4096},"space":{"type":"string"}},"required":["address"]})J",
	    [this](const Json& a, Reply r) { toolReadMem(a, std::move(r)); });
	add("arcl_write_mem", 2, "Action",
	    "Writes bytes at 'address': 'data' is a hex string (\"3E 01 C9\") or a list of "
	    "numbers. 'space' as in arcl_read_mem (default 'memory'; ROM areas ignore writes).",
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
	    "range, 'space' memory (default) or io (I/O ports, read/write/access). A hit "
	    "stops arcl_run at once with a report: PC of the instruction, read or write, "
	    "address, value. Watchpoints see the Z80's accesses only (not the VDP command "
	    "engine or Geo3D writing VRAM); a read watchpoint on code also fires on "
	    "instruction fetches.",
	    R"J({"type":"object","properties":{"action":{"type":"string","enum":["add","remove","clear","list"]},"type":{"type":"string","enum":["exec","read","write","access"]},"address":{"type":["integer","string"]},"length":{"type":"integer","minimum":1,"maximum":65536},"space":{"type":"string","enum":["memory","io"]},"id":{"type":"integer"}},"required":["action"]})J",
	    [this](const Json& a, Reply r) { toolBreakpoint(a, std::move(r)); });
	add("arcl_step", 2, "Action",
	    "Executes 'count' (default 1, max 1000) Z80 instructions and stops. 'over' true "
	    "runs a CALL / RST / block instruction / HALT to its end as one step (at most "
	    "'max_frames', default 600). Returns the registers after the step.",
	    R"J({"type":"object","properties":{"count":{"type":"integer","minimum":1,"maximum":1000},"over":{"type":"boolean"},"max_frames":{"type":"integer","minimum":1}}})J",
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
			desc += " (text_match needs L1, which is not enabled.)";
		}
		if (t.name == "arcl_run" && !layerEnabled(2)) {
			desc += " (until_break needs L2, which is not enabled.)";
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
	auto fail = [&](const std::string& msg) {
		Json e = Json::object();
		e["error"] = msg;
		reply(withCommon(e), true);
	};
	if (it == tools.end()) { fail("unknown tool: " + name); return; }
	if (!layerEnabled(it->layer)) {
		fail(name + " is in layer L" + std::to_string(it->layer) +
		     ", which is not enabled (-mcp-layers)");
		return;
	}
	try {
		it->handler(args, [this, reply](Json result, bool isError) {
			if (result["stop_reason"].getString() == "breakpoint" && !result.has("break")) {
				result["break"] = lastHit;
			}
			reply(withCommon(std::move(result)), isError);
		});
	} catch (std::exception& e) {
		fail(e.what());
	} catch (MSXException& e) {
		fail(std::string(e.getMessage()));
	}
}

// --- Control tools ----------------------------------------------------------

void ArclMcpServer::toolRun(const Json& args, Reply reply)
{
	int frames = int(args.has("frames") ? args["frames"].getInt(-1) : 1);
	if (frames < 0 || frames > MAX_RUN_FRAMES) {
		throw ArclError("frames: 0.." + std::to_string(MAX_RUN_FRAMES));
	}
	std::function<std::optional<std::string>()> pred;
	auto text = args["text_match"].getString();
	if (!text.empty()) {
		if (!layerEnabled(1)) throw ArclError("text_match needs layer L1 (-mcp-layers)");
		pred = [this, text]() -> std::optional<std::string> {
			std::string why;
			auto c = readConsole(why);
			if (!c) return std::nullopt;
			for (const auto& l : c->lines) {
				if (l.find(text) != std::string::npos) return "text_match";
			}
			return std::nullopt;
		};
	}
	bool untilBreak = layerEnabled(2);
	if (args.has("until_break")) {
		untilBreak = args["until_break"].getBool(false);
		if (untilBreak && !layerEnabled(2)) throw ArclError("until_break needs layer L2 (-mcp-layers)");
	}
	forceIgnoreHits = !untilBreak;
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
	r["machine"] = "msx";
	r["arcl_spec"] = "0.5";
	if (auto* b = board()) {
		r["machine_id"] = std::string(b->getMachineID());
		r["machine_config"] = std::string(b->getMachineName());
		r["emu_time"] = b->getCurrentTime().toDouble();
		if (auto* kb = b->getKeyboard()) r["typing"] = kb->isTyping();
	}
	if (auto* v = vdp()) {
		r["vdp"] = v->isV9968() ? "V9968" : v->hasYJK() ? "V9958"
		         : v->isMSX1VDP() ? "TMS99xx" : "V9938";
		r["frames_per_second"] = v->isPalTiming() ? 50 : 60;
	}
	try { r["video_source"] = tcl("set videosource"); } catch (...) {}
	try { r["throttle"] = tcl("set throttle"); } catch (...) {}
	if (layerEnabled(2)) {
		r["breakpoints"] = int64_t(breakpoints.size());
		if (!lastHit.isNull()) r["last_break"] = lastHit;
	}
	Json lay = Json::array();
	lay.push("Control");
	for (int l : layers) lay.push("L" + std::to_string(l));
	r["layers"] = lay;
	r["openmsx_log"] = stdio.logDestination(); // where openMSX's own messages go
	r["reproducible"] =
		"Same state (arcl_load_state) + arcl_run / tap with the same inputs at the same "
		"frames gives the same frames. Not reproducible: inputs while running "
		"continuously (arcl_resume), host keyboard/mouse, real-time clock of the host.";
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
		                 " (give a relative path with '/' under the MCP root, -mcp-root)");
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
	if (!layer) throw ArclError("no video output (renderer)");
	unsigned W, H;
	auto pixels = layer->getRawFrame(std::nullopt, W, H);
	if (pixels.empty()) {
		throw ArclError("no frame has been drawn yet: run at least one frame (arcl_run)");
	}
	int x = int(args["x"].getInt(0));
	int y = int(args["y"].getInt(0));
	int w = int(args.has("w") ? args["w"].getInt(0) : int(W) - x);
	int h = int(args.has("h") ? args["h"].getInt(0) : int(H) - y);
	int scale = int(args["scale"].getInt(1));
	int grid = int(args["grid"].getInt(0));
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
		                " pixels): crop a smaller area or lower 'scale'");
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
	Json fr = Json::object(); fr["w"] = W; fr["h"] = H;
	r["frame_size"] = fr;
	Json cr = Json::object(); cr["x"] = x; cr["y"] = y; cr["w"] = w; cr["h"] = h;
	r["crop"] = cr;
	r["scale"] = scale;
	Json sz = Json::object(); sz["w"] = ow; sz["h"] = oh;
	r["size"] = sz;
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

std::optional<ArclMcpServer::KeyPos> ArclMcpServer::lookupKey(std::string_view name_)
{
	std::string name(name_);
	for (auto& c : name) c = char(toupper(static_cast<unsigned char>(c)));
	// "row,bit"
	if (auto comma = name.find_first_of(",:"); comma != std::string::npos) {
		try {
			int row = std::stoi(name.substr(0, comma));
			int bit = std::stoi(name.substr(comma + 1));
			if (row >= 0 && row < 16 && bit >= 0 && bit < 8) return KeyPos{row, bit};
		} catch (...) {}
		return std::nullopt;
	}
	if (name.size() == 1) {
		char c = name[0];
		if (c >= '0' && c <= '7') return KeyPos{0, c - '0'};
		if (c == '8') return KeyPos{1, 0};
		if (c == '9') return KeyPos{1, 1};
		if (c == 'A') return KeyPos{2, 6};
		if (c == 'B') return KeyPos{2, 7};
		if (c >= 'C' && c <= 'Z') {
			int i = c - 'C';
			return KeyPos{3 + i / 8, i % 8};
		}
	}
	struct Named { std::string_view n; int row, bit; };
	static constexpr std::array table = {
		Named{"SHIFT", 6, 0}, Named{"CTRL", 6, 1}, Named{"GRAPH", 6, 2},
		Named{"CAPS", 6, 3}, Named{"CODE", 6, 4}, Named{"KANA", 6, 4},
		Named{"F1", 6, 5}, Named{"F2", 6, 6}, Named{"F3", 6, 7},
		Named{"F4", 7, 0}, Named{"F5", 7, 1}, Named{"ESC", 7, 2}, Named{"ESCAPE", 7, 2},
		Named{"TAB", 7, 3}, Named{"STOP", 7, 4}, Named{"BS", 7, 5},
		Named{"BACKSPACE", 7, 5}, Named{"SELECT", 7, 6}, Named{"RETURN", 7, 7},
		Named{"ENTER", 7, 7}, Named{"SPACE", 8, 0}, Named{"HOME", 8, 1},
		Named{"INS", 8, 2}, Named{"INSERT", 8, 2}, Named{"DEL", 8, 3},
		Named{"DELETE", 8, 3}, Named{"LEFT", 8, 4}, Named{"UP", 8, 5},
		Named{"DOWN", 8, 6}, Named{"RIGHT", 8, 7},
		Named{"KP*", 9, 0}, Named{"KP+", 9, 1}, Named{"KP/", 9, 2}, Named{"KP0", 9, 3},
		Named{"KP1", 9, 4}, Named{"KP2", 9, 5}, Named{"KP3", 9, 6}, Named{"KP4", 9, 7},
		Named{"KP5", 10, 0}, Named{"KP6", 10, 1}, Named{"KP7", 10, 2}, Named{"KP8", 10, 3},
		Named{"KP9", 10, 4}, Named{"KP-", 10, 5}, Named{"KP,", 10, 6}, Named{"KP.", 10, 7},
	};
	for (const auto& e : table) {
		if (e.n == name) return KeyPos{e.row, e.bit};
	}
	return std::nullopt;
}

static std::string keyName(int row, int bit)
{
	static constexpr std::array<std::array<const char*, 8>, 11> names = {{
		{"0", "1", "2", "3", "4", "5", "6", "7"},
		{"8", "9", "1,2", "1,3", "1,4", "1,5", "1,6", "1,7"},
		{"2,0", "2,1", "2,2", "2,3", "2,4", "2,5", "A", "B"},
		{"C", "D", "E", "F", "G", "H", "I", "J"},
		{"K", "L", "M", "N", "O", "P", "Q", "R"},
		{"S", "T", "U", "V", "W", "X", "Y", "Z"},
		{"SHIFT", "CTRL", "GRAPH", "CAPS", "CODE", "F1", "F2", "F3"},
		{"F4", "F5", "ESC", "TAB", "STOP", "BS", "SELECT", "RETURN"},
		{"SPACE", "HOME", "INS", "DEL", "LEFT", "UP", "DOWN", "RIGHT"},
		{"KP*", "KP+", "KP/", "KP0", "KP1", "KP2", "KP3", "KP4"},
		{"KP5", "KP6", "KP7", "KP8", "KP9", "KP-", "KP,", "KP."},
	}};
	if (row < 11) return names[row][bit];
	return std::to_string(row) + "," + std::to_string(bit);
}

void ArclMcpServer::keyDown(const std::string& name, KeyPos pos)
{
	tcl("keymatrixdown " + std::to_string(pos.row) + " " + std::to_string(1 << pos.bit));
	heldKeys[name] = pos;
}

void ArclMcpServer::keyUp(const std::string& name, KeyPos pos)
{
	tcl("keymatrixup " + std::to_string(pos.row) + " " + std::to_string(1 << pos.bit));
	heldKeys.erase(name);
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
	std::vector<std::pair<std::string, KeyPos>> keys;
	for (const auto& n : names) {
		auto pos = lookupKey(n);
		if (!pos) throw ArclError("unknown key '" + n + "' (use arcl_type for symbols)");
		keys.emplace_back(keyName(pos->row, pos->bit), *pos);
	}
	std::string action = args.has("action") ? args["action"].getString() : "tap";
	int frames = int(args["frames"].getInt(2));
	auto names2json = [&] {
		Json a = Json::array();
		for (const auto& [n, p] : keys) a.push(n);
		return a;
	};
	if (action == "press") {
		for (const auto& [n, p] : keys) keyDown(n, p);
		Json r = Json::object(); r["pressed"] = names2json();
		reply(r, false);
	} else if (action == "release") {
		for (const auto& [n, p] : keys) keyUp(n, p);
		Json r = Json::object(); r["released"] = names2json();
		reply(r, false);
	} else if (action == "tap") {
		if (frames < 1 || frames > MAX_RUN_FRAMES) throw ArclError("frames: >= 1");
		for (const auto& [n, p] : keys) keyDown(n, p);
		Json tapped = names2json();
		runFrames(frames, nullptr, [this, keys, tapped, reply](const std::string& reason, int used) {
			for (const auto& [n, p] : keys) keyUp(n, p);
			Json r = Json::object();
			r["tapped"] = tapped;
			r["stop_reason"] = reason;
			r["frames_used"] = used;
			reply(r, false);
		});
	} else {
		throw ArclError("action: tap, press or release");
	}
}

void ArclMcpServer::toolType(const Json& args, Reply reply)
{
	auto text = args["text"].getString();
	if (text.empty()) throw ArclError("text is empty");
	std::ranges::replace(text, '\n', '\r');
	auto* b = board();
	auto* kb = b ? b->getKeyboard() : nullptr;
	if (!kb) throw ArclError("this machine has no keyboard");
	int maxFrames = int(args["max_frames"].getInt(int(text.size()) * 12 + 120));
	if (maxFrames < 1 || maxFrames > MAX_RUN_FRAMES) throw ArclError("max_frames out of range");
	TclObject cmd = makeTclList("type", text);
	tcl(cmd.getString());
	runFrames(maxFrames,
		[this]() -> std::optional<std::string> {
			auto* bb = board();
			auto* k = bb ? bb->getKeyboard() : nullptr;
			if (k && !k->isTyping()) return "typed";
			return std::nullopt;
		},
		[reply, chars = text.size()](const std::string& reason, int used) {
			Json r = Json::object();
			r["characters"] = chars;
			r["stop_reason"] = reason;
			r["frames_used"] = used;
			if (reason == "breakpoint") {
				r["warning"] = "stopped at a breakpoint; the rest is typed when the machine runs on";
			} else if (reason != "typed") {
				r["warning"] = "typing is not finished (max_frames reached)";
			}
			reply(r, reason == "frames");
		});
}

template<typename T>
static T* ensurePlugged(ArclMcpServer& /*server*/, MSXMotherBoard& b,
                        const std::string& connectorName, const std::string& pluggableName,
                        std::function<std::string(std::string_view)> tcl, bool& plugged)
{
	auto& pc = b.getPluggingController();
	auto* conn = pc.findConnector(connectorName);
	if (!conn) throw ArclError("no connector " + connectorName);
	plugged = false;
	if (conn->getPlugged().getName() != pluggableName) {
		tcl("plug " + connectorName + " " + pluggableName);
		plugged = true;
	}
	auto* dev = dynamic_cast<T*>(&conn->getPlugged());
	if (!dev) throw ArclError("could not plug " + pluggableName + " in " + connectorName);
	return dev;
}

void ArclMcpServer::toolMouse(const Json& args, Reply reply)
{
	auto* b = board();
	if (!b) throw ArclError("no machine");
	std::string port = args.has("port") ? args["port"].getString() : "A";
	std::string connName = (port == "B" || port == "b") ? "joyportb" : "joyporta";
	bool plugged;
	auto* mouse = ensurePlugged<Mouse>(*this, *b, connName, "mouse",
		[this](std::string_view c) { return tcl(c); }, plugged);
	int dx = int(args["dx"].getInt(0));
	int dy = int(args["dy"].getInt(0));
	std::string button = args["button"].getString();
	std::string action = args.has("action") ? args["action"].getString()
	                   : (button.empty() ? "move" : "tap");
	uint8_t mask = (button == "right") ? JoystickDevice::JOY_BUTTONB : JoystickDevice::JOY_BUTTONA;
	if (!button.empty() && button != "left" && button != "right") throw ArclError("button: left or right");
	if (action != "move" && button.empty()) throw ArclError("action " + action + " needs 'button'");
	int frames = int(args["frames"].getInt(action == "tap" ? 2 : 0));
	if (frames < 0 || frames > MAX_RUN_FRAMES) throw ArclError("frames out of range");
	EmuTime now = b->getCurrentTime();
	uint8_t press = (action == "press" || action == "tap") ? mask : 0;
	uint8_t release = (action == "release") ? mask : 0;
	mouse->arclInject(now, dx, dy, press, release);
	auto finish = [this, action, mask, connName, plugged, reply](const std::string& reason, int used) {
		if (action == "tap") {
			if (auto* bb = board()) {
				auto* conn = bb->getPluggingController().findConnector(connName);
				if (auto* m = conn ? dynamic_cast<Mouse*>(&conn->getPlugged()) : nullptr) {
					m->arclInject(bb->getCurrentTime(), 0, 0, 0, mask);
				}
			}
		}
		Json r = Json::object();
		r["port"] = connName;
		r["plugged_now"] = plugged;
		r["stop_reason"] = reason;
		r["frames_used"] = used;
		reply(r, false);
	};
	runFrames(frames, nullptr, finish);
}

static uint8_t joyBit(std::string b)
{
	for (auto& c : b) c = char(tolower(static_cast<unsigned char>(c)));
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
	if (!b) throw ArclError("no machine");
	int port = int(args["port"].getInt(1));
	if (port != 1 && port != 2) throw ArclError("port: 1 or 2");
	std::string connName = (port == 2) ? "joyportb" : "joyporta";
	std::string devName = "msxjoystick" + std::to_string(port);
	uint8_t mask = 0;
	for (const auto& n : stringOrList(args["buttons"])) {
		auto bit = joyBit(n);
		if (!bit) throw ArclError("unknown button '" + n + "' (up/down/left/right/a/b)");
		mask |= bit;
	}
	if (!mask) throw ArclError("buttons: give at least one");
	bool plugged;
	auto* joy = ensurePlugged<MSXJoystick>(*this, *b, connName, devName,
		[this](std::string_view c) { return tcl(c); }, plugged);
	std::string action = args.has("action") ? args["action"].getString() : "tap";
	int frames = int(args["frames"].getInt(2));
	EmuTime now = b->getCurrentTime();
	auto result = [connName, devName, plugged](MSXJoystick* j) {
		Json r = Json::object();
		r["port"] = connName;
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
	} else if (action == "tap") {
		if (frames < 1 || frames > MAX_RUN_FRAMES) throw ArclError("frames: >= 1");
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
		});
	} else {
		throw ArclError("action: tap, press or release");
	}
}

void ArclMcpServer::toolClearInput(Reply reply)
{
	auto* b = board();
	if (!b) throw ArclError("no machine");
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
	if (!b) throw ArclError("no machine");
	Json r = Json::object();
	Json held = Json::array();
	for (const auto& [n, p] : heldKeys) held.push(n);
	r["arcl_keys"] = held;
	Json down = Json::array();
	for (int row = 0; row < 11; ++row) {
		int v = 0xFF;
		try { v = std::stoi(tcl("debug read keymatrix " + std::to_string(row))); } catch (...) {}
		for (int bit = 0; bit < 8; ++bit) {
			if (!(v & (1 << bit))) down.push(keyName(row, bit));
		}
	}
	r["matrix_keys_down"] = down;
	Json ports = Json::object();
	for (const char* c : {"joyporta", "joyportb"}) {
		auto* conn = b->getPluggingController().findConnector(c);
		if (!conn) continue;
		Json p = Json::object();
		auto& dev = conn->getPlugged();
		p["device"] = std::string(dev.getName());
		if (auto* j = dynamic_cast<MSXJoystick*>(&dev)) {
			p["held"] = joyButtons(j->arclStatus());
		} else if (auto* m = dynamic_cast<Mouse*>(&dev)) {
			Json bt = Json::array();
			if (!(m->arclButtons() & JoystickDevice::JOY_BUTTONA)) bt.push("left");
			if (!(m->arclButtons() & JoystickDevice::JOY_BUTTONB)) bt.push("right");
			p["held"] = bt;
		}
		ports[c] = p;
	}
	r["ports"] = ports;
	if (auto* kb = b->getKeyboard()) r["typing"] = kb->isTyping();
	reply(r, false);
}

void ArclMcpServer::toolInputMacro(const Json& args, Reply reply)
{
	static const std::set<std::string> allowed = {
		"arcl_key", "arcl_type", "arcl_mouse", "arcl_joypad", "arcl_clear_input",
		"arcl_run", "arcl_screenshot", "arcl_input_state", "arcl_console_read",
	};
	const auto& steps = args["steps"].getArray();
	if (steps.empty()) throw ArclError("steps is empty");
	if (steps.size() > size_t(MAX_MACRO_STEPS)) {
		throw ArclError("too many steps (max " + std::to_string(MAX_MACRO_STEPS) + ")");
	}
	int64_t total = 0;
	for (size_t i = 0; i < steps.size(); ++i) {
		const auto& tool = steps[i]["tool"].getString();
		if (!allowed.contains(tool)) {
			throw ArclError("step " + std::to_string(i) + ": tool '" + tool + "' is not allowed in a macro");
		}
		const auto& a = steps[i]["args"];
		if (tool == "arcl_run") total += a.has("frames") ? a["frames"].getInt(0) : 1;
		else if (a.has("frames")) total += a["frames"].getInt(0);
		else if (tool == "arcl_key" || tool == "arcl_joypad") total += 2;
	}
	if (total > MAX_MACRO_FRAMES) {
		throw ArclError("the steps run " + std::to_string(total) + " frames (max " +
		                std::to_string(MAX_MACRO_FRAMES) + "): split the macro");
	}
	struct State {
		Json steps;
		Json results = Json::array();
		Json images = Json::array();
		int framesUsed = 0;
		Reply reply;
	};
	auto st = std::make_shared<State>();
	st->steps = args["steps"];
	st->reply = std::move(reply);
	auto step = std::make_shared<std::function<void(size_t)>>();
	*step = [this, st, step](size_t i) {
		const auto& list = st->steps.getArray();
		if (i == list.size()) {
			Json r = Json::object();
			r["applied"] = int64_t(i);
			r["steps"] = st->results;
			r["frames_used"] = st->framesUsed;
			if (!st->images.getArray().empty()) r["_images"] = st->images;
			st->reply(r, false);
			return;
		}
		const auto& tool = list[i]["tool"].getString();
		Json a = list[i]["args"];
		if (!a.isObject()) a = Json::object();
		callTool(tool, a, [this, st, step, i, tool](Json res, bool isError) {
			st->framesUsed += int(res["frames_used"].getInt(0));
			if (res.has("_images")) {
				for (const auto& img : res["_images"].getArray()) st->images.push(img);
				res.obj().erase("_images");
			}
			res["tool"] = tool;
			bool hit = res["stop_reason"].getString() == "breakpoint";
			st->results.push(res);
			if (hit && !isError) {
				// a breakpoint / watchpoint hit ends the timeline here
				Json r = Json::object();
				r["applied"] = int64_t(i + 1);
				r["steps"] = st->results;
				r["frames_used"] = st->framesUsed;
				r["stop_reason"] = "breakpoint";
				r["break"] = res["break"];
				if (!st->images.getArray().empty()) r["_images"] = st->images;
				st->reply(r, false);
				return;
			}
			if (isError) {
				Json r = Json::object();
				r["applied"] = int64_t(i);
				r["failed_step"] = int64_t(i);
				r["error"] = res["error"];
				r["steps"] = st->results;
				r["frames_used"] = st->framesUsed;
				if (!st->images.getArray().empty()) r["_images"] = st->images;
				st->reply(r, true);
				return;
			}
			(*step)(i + 1);
		});
	};
	(*step)(0);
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
	for (const auto& l : c.lines) lines.push(l);
	r["lines"] = lines;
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
	if (!c) throw ArclError(why);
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
	int maxFrames = int(args["max_frames"].getInt(600));
	if (maxFrames < 1 || maxFrames > MAX_RUN_FRAMES) throw ArclError("max_frames out of range");
	std::string why;
	auto c0 = readConsole(why);
	if (!c0) throw ArclError(why);
	auto* b = board();
	auto* kb = b ? b->getKeyboard() : nullptr;
	if (!kb) throw ArclError("this machine has no keyboard");

	// the prompt: given, or the one on screen now
	std::string prompt = trim(args["prompt"].getString());
	bool promptOnCursorLine = false;
	if (prompt.empty()) {
		if (c0->cursorRow < 0) throw ArclError("cursor position unknown: give 'prompt'");
		auto cur = trim(c0->lines[c0->cursorRow]);
		if (!cur.empty()) {
			prompt = cur; // e.g. "A>" with the cursor after it
			promptOnCursorLine = true;
		} else {
			for (int r = c0->cursorRow - 1; r >= 0; --r) {
				auto t = trim(c0->lines[r]);
				if (!t.empty()) { prompt = t; break; } // e.g. "Ok"
			}
			if (prompt.empty()) throw ArclError("no prompt on screen: give 'prompt'");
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
			r["stop_reason"] = reason;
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
			bool ok = reason == "prompt";
			if (!ok) r["error"] = "the prompt did not come back within max_frames";
			reply(r, !ok);
		});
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

static int parseAddress(const Json& j, const char* what)
{
	if (j.isNumber()) return int(j.getInt());
	std::string s = j.getString();
	if (s.empty()) throw ArclError(std::string(what) + ": give a number or a hex string");
	int base = 0;
	if (s[0] == '#' || s[0] == '$') { s = s.substr(1); base = 16; }
	else if (s.back() == 'h' || s.back() == 'H') { s.pop_back(); base = 16; }
	try {
		size_t pos = 0;
		long v = std::stol(s, &pos, base);
		if (pos != s.size()) throw std::invalid_argument("");
		return int(v);
	} catch (...) {
		throw ArclError(std::string(what) + ": cannot parse '" + j.getString() + "'");
	}
}

static std::string hex(unsigned v, int digits)
{
	char buf[16];
	snprintf(buf, sizeof(buf), "%0*X", digits, v);
	return buf;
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
	Json h = Json::object();
	int pc = 0;
	try { pc = std::stoi(tcl("reg pc")); } catch (...) {}
	h["pc"] = hex(unsigned(pc), 4);
	std::string instr;
	try { instr = disasmAt(pc); } catch (...) {}
	h["instruction"] = instr;
	h["kind"] = kind;
	h["frame"] = frame();
	std::string desc;
	if (kind == "exec") {
		h["address"] = hex(unsigned(pc), 4);
		desc = "execution reached " + hex(unsigned(pc), 4) + "h (" + instr + ")";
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
		h["space"] = space;
		h["address"] = hex(unsigned(std::max(addr, 0)), io ? 2 : 4);
		h["size"] = 1;
		if (value >= 0) h["value"] = hex(unsigned(value), 2);
		desc = std::string(kind == "write" ? "write of " : "read of ") +
		       (value >= 0 ? hex(unsigned(value), 2) + "h" : std::string("a byte")) +
		       " (1 byte) " + (kind == "write" ? "to " : "from ") +
		       (io ? "I/O port " : "memory ") + hex(unsigned(std::max(addr, 0)), io ? 2 : 4) +
		       "h by the instruction at " + hex(unsigned(pc), 4) + "h (" + instr + ")";
	}
	h["description"] = desc;
	if (id == "tmp") {
		h["breakpoint"] = "step-over";
	} else {
		int n = std::atoi(id.c_str());
		h["breakpoint"] = n;
		if (auto it = breakpoints.find(n); it != breakpoints.end()) ++it->second.hits;
	}

	if (wait && !waitFinished) {
		if (!wait->untilBreak && id != "tmp") return; // run ignores hits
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
	if (id == "tmp") return;
	// running continuously (or a step): stop like a normal breakpoint
	lastHit = h;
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
	j["address"] = hex(unsigned(bp.address), bp.space == "io" ? 2 : 4);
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
		if (bp.type == "exec" && bp.length > 64) throw ArclError("exec: length at most 64");
		bp.id = nextBpId++;
		installBreakpoint(bp);
		r["breakpoint"] = breakpointJson(bp);
		breakpoints[bp.id] = std::move(bp);
	} else if (action == "remove") {
		int id = int(args["id"].getInt(-1));
		auto it = breakpoints.find(id);
		if (it == breakpoints.end()) throw ArclError("no breakpoint with id " + std::to_string(id));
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
		regs[lower] = hex(unsigned(std::stoi(tcl(std::string("reg ") + n))), 4);
	}
	for (const char* n : {"I", "R", "IM", "IFF"}) {
		std::string lower(n);
		for (auto& c : lower) c = char(tolower(c));
		regs[lower] = hex(unsigned(std::stoi(tcl(std::string("reg ") + n))), 2);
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
		written[n] = hex(unsigned(v), v > 0xFF ? 4 : 2);
	}
	toolRegisters([reply, written](Json r, bool e) {
		r["written"] = written;
		reply(r, e);
	});
}

void ArclMcpServer::toolReadMem(const Json& args, Reply reply)
{
	std::string space = args.has("space") ? args["space"].getString() : "memory";
	auto list = tclObj("debug list");
	auto& interp = reactor.getInterpreter();
	bool found = false;
	for (unsigned i = 0; i < list.getListLength(interp); ++i) {
		if (list.getListIndex(interp, i).getString() == space) { found = true; break; }
	}
	if (!found) throw ArclError("unknown space '" + space + "' (see 'debug list' names, e.g. memory, VRAM)");
	unsigned size = unsigned(std::stoul(tclObj(makeTclList("debug", "size", space).getString()).getString().data()));
	int address = parseAddress(args["address"], "address");
	int length = int(args["length"].getInt(256));
	if (length < 1 || length > 4096) throw ArclError("length: 1..4096");
	if (address < 0 || unsigned(address) >= size) throw ArclError("address outside the space (size " + std::to_string(size) + ")");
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
		std::string line = hex((unsigned(address) + unsigned(i)) % size, width) + ":";
		std::string ascii;
		for (size_t j = i; j < std::min(data.size(), i + 16); ++j) {
			line += " " + hex(data[j], 2);
			ascii += (data[j] >= 0x20 && data[j] < 0x7F) ? char(data[j]) : '.';
		}
		dump.push(line + "  " + ascii);
	}
	for (auto b : data) hexs += hex(b, 2);
	Json r = Json::object();
	r["space"] = space;
	r["address"] = hex(unsigned(address), width);
	r["length"] = int64_t(data.size());
	r["hex"] = hexs;
	r["dump"] = dump;
	reply(r, false);
}

void ArclMcpServer::toolWriteMem(const Json& args, Reply reply)
{
	std::string space = args.has("space") ? args["space"].getString() : "memory";
	int address = parseAddress(args["address"], "address");
	std::vector<uint8_t> data;
	const auto& d = args["data"];
	if (d.isString()) {
		std::string h;
		for (char c : d.getString()) if (isxdigit(static_cast<unsigned char>(c))) h += c;
		if (h.size() % 2) throw ArclError("data: odd number of hex digits");
		for (size_t i = 0; i < h.size(); i += 2) data.push_back(uint8_t(std::stoi(h.substr(i, 2), nullptr, 16)));
	} else {
		for (const auto& e : d.getArray()) {
			int v = parseAddress(e, "data");
			if (v < 0 || v > 255) throw ArclError("data: bytes are 0..255");
			data.push_back(uint8_t(v));
		}
	}
	if (data.empty() || data.size() > 4096) throw ArclError("data: 1..4096 bytes");
	unsigned size = unsigned(std::stoul(tclObj(makeTclList("debug", "size", space).getString()).getString().data()));
	if (address < 0 || unsigned(address) >= size) throw ArclError("address outside the space");
	for (size_t i = 0; i < data.size(); ++i) {
		(void)tclObj(makeTclList("debug", "write", space, (unsigned(address) + unsigned(i)) % size, data[i]).getString());
	}
	Json r = Json::object();
	r["space"] = space;
	r["address"] = hex(unsigned(address), size > 0x10000 ? 5 : 4);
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
		e["address"] = hex(a, 4);
		e["bytes"] = bytes;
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
		e["address"] = hex(a, 4);
		e["value"] = hex(unsigned(lo | (hi << 8)), 4);
		words.push(e);
	}
	Json r = Json::object();
	r["sp"] = hex(unsigned(sp), 4);
	r["words"] = words;
	reply(r, false);
}

void ArclMcpServer::stepOnce(bool over, int maxFrames, std::function<void(const std::string& reason)> k)
{
	if (!MSXCPUInterface::isBreaked()) {
		// Stop first; start stepping only after that BREAK event has been
		// delivered (else it would look like the end of the step).
		breakNow();
		stepCont = [this, over, maxFrames, k] { stepOnce(over, maxFrames, k); };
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
		runFrames(maxFrames, nullptr, [this, k](const std::string& reason, int) {
			if (tempBp) { uninstallBreakpoint(*tempBp); tempBp.reset(); }
			k(reason == "breakpoint" ? "stepped_over" : reason);
		}, true);
		return;
	}
	stepCont = [k] { k("step"); };
	tcl("after break __arcl_stepped");
	tcl("debug step");
}

void ArclMcpServer::toolStep(const Json& args, Reply reply)
{
	int count = int(args["count"].getInt(1));
	bool over = args["over"].getBool(false);
	int maxFrames = int(args["max_frames"].getInt(600));
	if (count < 1 || count > 1000) throw ArclError("count: 1..1000");
	if (maxFrames < 1 || maxFrames > MAX_RUN_FRAMES) throw ArclError("max_frames out of range");
	int startFrame = frame();
	auto done = std::make_shared<int>(0);
	auto next = std::make_shared<std::function<void(const std::string&)>>();
	*next = [this, count, over, maxFrames, startFrame, done, next, reply](const std::string& reason) {
		++*done;
		bool stop = (reason != "step" && reason != "stepped_over");
		if (*done < count && !stop) {
			stepOnce(over, maxFrames, *next);
			return;
		}
		toolRegisters([reply, reason, done, startFrame, this](Json r, bool e) {
			r["steps"] = *done;
			r["stop_reason"] = reason;
			r["frames_used"] = std::max(0, frame() - startFrame);
			reply(r, e);
		});
		processQueue();
	};
	stepOnce(over, maxFrames, *next);
}

} // namespace openmsx
