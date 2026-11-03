#ifndef ARCLSTDIO_HH
#define ARCLSTDIO_HH

// The stdin/stdout transport of the ARCL MCP server.
//
//  - stdout belongs to MCP alone: it is taken over at construction and
//    everything openMSX itself prints goes elsewhere (stderr; on Windows a
//    log file when the process has no usable stderr, e.g. a GUI-subsystem
//    exe started without one).
//  - Output is binary (no "\n" -> "\r\n" translation on Windows).
//  - read() can be aborted from another thread (Poller::abort(), and on
//    Windows also cancelRead() for a stdin that is not a pipe).

#include <cstddef>
#include <string>
#include <string_view>

namespace openmsx {

class Poller;

class ArclStdio
{
public:
	ArclStdio();
	~ArclStdio();
	ArclStdio(const ArclStdio&) = delete;
	ArclStdio& operator=(const ArclStdio&) = delete;

	/** Writes the whole message to the MCP output. Main thread. */
	bool write(std::string_view data);

	/** Reader thread: reads from stdin.
	  * @return >0: bytes read, 0: end of input (or error), -1: aborted. */
	long read(Poller& poller, char* buf, size_t size);

	/** Wakes up a blocking read() (Windows, stdin not a pipe). Any thread. */
	void cancelRead();

	/** Where openMSX's own output goes ("stderr" or a log file path). */
	[[nodiscard]] const std::string& logDestination() const { return logDest; }

	[[nodiscard]] static int processId();

private:
	std::string logDest = "stderr";
#ifdef _WIN32
	void* out = nullptr;          // HANDLE: private duplicate of stdout
	void* in = nullptr;           // HANDLE: stdin
	void* readerThread = nullptr; // HANDLE: thread blocked in ReadFile
	bool inIsPipe = false;
#else
	int outFd = -1;
#endif
};

} // namespace openmsx

#endif
