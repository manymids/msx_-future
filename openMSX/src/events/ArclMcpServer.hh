#ifndef ARCLMCPSERVER_HH
#define ARCLMCPSERVER_HH

// ARCL (AI Retro Computer Laboratory) MCP server for openMSX.
// See arcl_common_spec.md (v0.6, chapter 12 "unified profile") at the root
// of this repository.
//
//  - Transport: MCP (JSON-RPC 2.0, one message per line) on stdin/stdout,
//    enabled with '-mcp'. Everything openMSX itself would print on stdout
//    goes to stderr instead.
//  - Layers: '-mcp-layers L0,L1' (Control is always available). Tools of
//    other layers are not listed and cannot be called.
//  - Time: the quantum is a VDP frame (machine_info VDP frame count).
//    Stepping stops with a CPU break exactly at a frame start, so a run
//    from the same state with the same inputs gives the same frames.

#include "CliConnection.hh"
#include "ArclJson.hh"
#include "ArclStdio.hh"
#include "Command.hh"
#include "EventListener.hh"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace openmsx {

class MSXMotherBoard;
class Reactor;
class VDP;

class ArclMcpServer final : public CliConnection
{
public:
	struct Config {
		std::string layers = "L0";
		bool startRunning = false;
		std::string root; // empty: current directory
	};
	static Config& config();

	explicit ArclMcpServer(Reactor& reactor);
	~ArclMcpServer() override;

	using Json = arcl::Json;

private:
	// CliConnection
	void output(std::string_view message) override;
	void close() override;
	void run() override;
	void handleCommand(const std::string& command) override;
	// CliListener
	void log(CliComm::LogLevel level, std::string_view message, float fraction) noexcept override;
	void update(CliComm::UpdateType type, std::string_view machine,
	            std::string_view name, std::string_view value) noexcept override;

	// JSON-RPC
	void send(const Json& msg);
	void processQueue();
	void handleMessage(const std::string& line);
	void sendResult(const Json& id, Json result);
	void sendError(const Json& id, int code, std::string_view message);

	// tools
	using Reply = std::function<void(Json result, bool isError)>;
	struct ToolDef {
		std::string name;
		int layer; // -1: Control
		std::string category; // Observation / Action / Control
		std::string description;
		Json inputSchema;
		std::function<void(const Json& args, Reply reply)> handler;
	};
	void registerTools();
	[[nodiscard]] Json toolList() const;
	void callTool(const std::string& name, const Json& args, Reply reply);
	[[nodiscard]] bool layerEnabled(int layer) const;
	[[nodiscard]] Json withCommon(Json result);

	// machine access
	[[nodiscard]] MSXMotherBoard* board();
	[[nodiscard]] VDP* vdp();
	[[nodiscard]] int frame();
	[[nodiscard]] bool isStopped();
	[[nodiscard]] std::string stateName();
	std::string tcl(std::string_view cmd);
	void breakNow();

	// time control
	struct Wait {
		int maxFrames = 0;
		int startFrame = 0;
		std::function<std::optional<std::string>()> pred; // stop reason or nullopt
		std::function<void(const std::string& reason, int used)> done;
		std::string afterId;
		std::string prevThrottle;
		bool untilBreak = false; // a breakpoint / watchpoint hit ends it
	};
	void runFrames(int maxFrames, std::function<std::optional<std::string>()> pred,
	               std::function<void(const std::string& reason, int used)> done,
	               bool untilBreak = false);
	void scheduleTick();
	void tick();
	void finishWait();

	// tool implementations
	void toolRun(const Json& args, Reply reply);
	void toolStatus(Reply reply);
	void toolSaveState(const Json& args, Reply reply);
	void toolLoadState(const Json& args, Reply reply);
	[[nodiscard]] std::pair<std::string, std::string> stateFile(const Json& args);
	void toolAudioRecord(const Json& args, Reply reply);
	void toolScreenshot(const Json& args, Reply reply);
	void toolKey(const Json& args, Reply reply);
	void toolType(const Json& args, Reply reply);
	void toolMouse(const Json& args, Reply reply);
	void toolJoypad(const Json& args, Reply reply);
	void toolClearInput(Reply reply);
	void toolInputState(Reply reply);
	void toolInputMacro(const Json& args, Reply reply);
	void toolConsoleRead(Reply reply);
	void toolCommand(const Json& args, Reply reply);
	// L2
	void toolRegisters(Reply reply);
	void toolWriteRegisters(const Json& args, Reply reply);
	void toolReadMem(const Json& args, Reply reply);
	void toolWriteMem(const Json& args, Reply reply);
	void toolDisasm(const Json& args, Reply reply);
	void toolStack(const Json& args, Reply reply);
	void toolBreakpoint(const Json& args, Reply reply);
	void toolStep(const Json& args, Reply reply);
	[[nodiscard]] unsigned spaceSize(const std::string& space);

	// breakpoints / watchpoints created by ARCL
	struct Breakpoint {
		int id = 0;
		std::string type;  // exec / read / write / access
		std::string space; // memory / io
		int address = 0;
		int length = 1;
		int hits = 0;
		std::vector<std::string> osIds; // openMSX bp#N / wp#N
	};
	void installBreakpoint(Breakpoint& bp);
	void uninstallBreakpoint(Breakpoint& bp);
	void reinstallBreakpoints();
	[[nodiscard]] Json breakpointJson(const Breakpoint& bp) const;
	void onHit(std::span<const TclObject> tokens);
	void onStepped();
	[[nodiscard]] std::string disasmAt(int address);
	[[nodiscard]] TclObject tclObj(std::string_view cmd);
	std::map<int, Breakpoint> breakpoints;
	int nextBpId = 1;
	std::optional<Breakpoint> tempBp; // step over
	Json lastHit;
	// spec 12.3: free running (arcl_resume) stopped at a hit (lastHit);
	// arcl_status and arcl_pause report it as 'break' until time advances
	bool freeRunBreak = false;
	// single stepping (arcl_step): continuation after 'debug step' broke again
	std::function<void()> stepCont;
	bool stepHit = false; // a user breakpoint / watchpoint fired during a single step
	void stepOnce(bool over, int maxFrames, bool untilBreak,
	              std::function<void(const std::string& reason)> k);

	// helpers
	struct KeyPos { int row; int bit; };
	struct KeyDef {
		std::string name; // canonical (lower case)
		std::vector<KeyPos> positions; // (f6-f10: SHIFT + f1-f5)
	};
	[[nodiscard]] std::optional<KeyDef> lookupKey(std::string_view name);
	[[nodiscard]] std::optional<KeyPos> symbolKey(char ch);
	[[nodiscard]] std::string keyName(int row, int bit);
	void keyDown(const KeyDef& key);
	void keyUp(const KeyDef& key);
	struct Console {
		std::string mode;
		int columns = 0;
		std::vector<std::string> lines;
		int cursorRow = -1; // 0-based, -1 unknown
		int cursorCol = -1;
	};
	[[nodiscard]] std::optional<Console> readConsole(std::string& why);
	[[nodiscard]] std::string resolvePath(const std::string& path);

	Reactor& reactor;
	std::vector<ToolDef> tools;
	std::set<int> layers;
	std::deque<std::string> queue;
	std::optional<Wait> wait;
	bool waitFinished = false;
	std::string stopReason;
	std::map<std::string, std::vector<KeyPos>> heldKeys; // by ARCL
	// The picture saved with a state, shown by arcl_screenshot after a load
	// until the next frame is drawn (the renderer of a loaded machine has
	// none yet).
	struct Picture { unsigned w = 0, h = 0; std::vector<uint32_t> pixels; };
	std::optional<Picture> loadedPicture;
	bool loadedPictureOld = false; // the machine ran since: only while no frame is drawn
	ArclStdio stdio; // first: takes over stdout before anything is printed
	bool initialized = false;
	bool renderAllRequested = false;

	// internal Tcl commands (frame tick, breakpoint hit, step done)
	struct CallbackCmd final : Command {
		CallbackCmd(CommandController& controller, std::string_view name,
		            std::function<void(std::span<const TclObject>)> func);
		void execute(std::span<const TclObject> tokens, TclObject& result) override;
		[[nodiscard]] std::string help(std::span<const TclObject> tokens) const override;
		std::function<void(std::span<const TclObject>)> func;
	};
	std::optional<CallbackCmd> tickCmd;
	std::optional<CallbackCmd> hitCmd;
	std::optional<CallbackCmd> steppedCmd;

	// Display and the command controller are destroyed before the CLI
	// listeners: clean up on QUIT instead of in the destructor.
	struct QuitListener final : ::openmsx::EventListener {
		explicit QuitListener(ArclMcpServer& s) : server(s) {}
		bool signalEvent(const Event& event) override;
		ArclMcpServer& server;
	} quitListener{*this};
	void shutdown();
	bool isShutdown = false;
};

} // namespace openmsx

#endif
