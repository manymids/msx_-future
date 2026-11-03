#include "ArclStdio.hh"

#include "Poller.hh"

#include <cerrno>
#include <cstdio>
#include <iostream>

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600 // CancelSynchronousIo
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace openmsx {

#ifdef _WIN32

static bool valid(HANDLE h)
{
	return h && (h != INVALID_HANDLE_VALUE);
}

ArclStdio::ArclStdio()
{
	fflush(stdout);
	std::cout.flush();

	// A private handle for MCP output (the inherited pipe), so that later
	// redirections of stdout do not affect it.
	HANDLE self = GetCurrentProcess();
	if (HANDLE so = GetStdHandle(STD_OUTPUT_HANDLE); valid(so)) {
		HANDLE dup = nullptr;
		if (DuplicateHandle(self, so, self, &dup, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
			out = dup;
		}
	}
	if (HANDLE si = GetStdHandle(STD_INPUT_HANDLE); valid(si)) {
		in = si;
		inIsPipe = (GetFileType(si) == FILE_TYPE_PIPE);
	}

	// Everything else that is printed to stdout goes to stderr, or to a log
	// file when there is no stderr (GUI-subsystem exe).
	HANDLE se = GetStdHandle(STD_ERROR_HANDLE);
	if (valid(se) && _fileno(stderr) >= 0 && _get_osfhandle(_fileno(stderr)) != -1) {
		if (_fileno(stdout) >= 0) _dup2(_fileno(stderr), _fileno(stdout));
		SetStdHandle(STD_OUTPUT_HANDLE, se);
	} else {
		wchar_t tmp[MAX_PATH + 1];
		DWORD n = GetTempPathW(MAX_PATH, tmp);
		std::wstring path = (n ? std::wstring(tmp, n) : std::wstring(L".\\")) + L"openmsx-mcp.log";
		FILE* f1 = _wfreopen(path.c_str(), L"a", stdout);
		FILE* f2 = _wfreopen(path.c_str(), L"a", stderr);
		if (f1) SetStdHandle(STD_OUTPUT_HANDLE, HANDLE(_get_osfhandle(_fileno(stdout))));
		if (f2) SetStdHandle(STD_ERROR_HANDLE, HANDLE(_get_osfhandle(_fileno(stderr))));
		int len = WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, nullptr, 0, nullptr, nullptr);
		std::string utf8(size_t(len > 0 ? len - 1 : 0), '\0');
		if (len > 1) WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, utf8.data(), len, nullptr, nullptr);
		logDest = utf8;
	}
}

ArclStdio::~ArclStdio()
{
	if (out) CloseHandle(HANDLE(out));
	if (readerThread) CloseHandle(HANDLE(readerThread));
}

bool ArclStdio::write(std::string_view data)
{
	if (!out) return false;
	const char* p = data.data();
	size_t left = data.size();
	while (left) {
		DWORD written = 0;
		DWORD chunk = DWORD(left > 0x10000000 ? 0x10000000 : left);
		if (!WriteFile(HANDLE(out), p, chunk, &written, nullptr) || written == 0) return false;
		p += written;
		left -= written;
	}
	return true;
}

long ArclStdio::read(Poller& poller, char* buf, size_t size)
{
	if (!in) return 0;
	DWORD want = DWORD(size > 0x10000 ? 0x10000 : size);
	if (inIsPipe) {
		// A pipe (how MCP clients start us): wait with PeekNamedPipe so
		// that an abort is noticed within a few milliseconds.
		while (true) {
			if (poller.aborted()) return -1;
			DWORD avail = 0;
			if (!PeekNamedPipe(HANDLE(in), nullptr, 0, nullptr, &avail, nullptr)) {
				return 0; // broken pipe: the client went away
			}
			if (avail) {
				DWORD got = 0;
				if (!ReadFile(HANDLE(in), buf, avail < want ? avail : want, &got, nullptr)) return 0;
				return long(got);
			}
			Sleep(5);
		}
	}
	// Console or file: a blocking read, interruptible with cancelRead().
	if (!readerThread) {
		HANDLE self = GetCurrentProcess();
		HANDLE t = nullptr;
		if (DuplicateHandle(self, GetCurrentThread(), self, &t, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
			readerThread = t;
		}
	}
	if (poller.aborted()) return -1;
	DWORD got = 0;
	if (!ReadFile(HANDLE(in), buf, want, &got, nullptr)) {
		return poller.aborted() ? -1 : 0;
	}
	if (got == 0) return poller.aborted() ? -1 : 0;
	return long(got);
}

void ArclStdio::cancelRead()
{
	if (readerThread) CancelSynchronousIo(HANDLE(readerThread));
}

int ArclStdio::processId()
{
	return _getpid();
}

#else // POSIX

ArclStdio::ArclStdio()
{
	// stdout belongs to MCP; everything else openMSX prints goes to stderr
	fflush(stdout);
	std::cout.flush();
	outFd = dup(STDOUT_FILENO);
	dup2(STDERR_FILENO, STDOUT_FILENO);
}

ArclStdio::~ArclStdio()
{
	if (outFd >= 0) ::close(outFd);
}

bool ArclStdio::write(std::string_view data)
{
	if (outFd < 0) return false;
	const char* p = data.data();
	size_t left = data.size();
	while (left) {
		auto w = ::write(outFd, p, left);
		if (w < 0) {
			if (errno == EINTR) continue;
			return false;
		}
		p += w;
		left -= size_t(w);
	}
	return true;
}

long ArclStdio::read(Poller& poller, char* buf, size_t size)
{
	if (poller.poll(STDIN_FILENO)) return -1;
	while (true) {
		auto n = ::read(STDIN_FILENO, buf, size);
		if (n < 0 && errno == EINTR) continue;
		return (n > 0) ? long(n) : 0;
	}
}

void ArclStdio::cancelRead()
{
	// poll() is woken up by Poller::abort()
}

int ArclStdio::processId()
{
	return int(getpid());
}

#endif

} // namespace openmsx
