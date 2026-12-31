#ifndef V9968WAITMODEL_HH
#define V9968WAITMODEL_HH

// Timing model of the /WAIT signal of HRA!'s V9968 cartridge
// (https://github.com/hra1129/V9968_Cartridge, RTL of 2026-12-02).
//
// On the real hardware every Z80 access to the VDP ports (base + 0..4) is
// held with /WAIT until the VDP has handled it (msx_slot.v). The VDP takes
// a new access only when the VRAM access of the previous one (port #0
// read or write, or the read-ahead after a read address is set) is done
// (vdp_cpu_interface.v, ff_busy). CPU VRAM accesses go through the 8-line
// write-back cache that the command engine also uses (vdp_command_cache.v):
// a hit takes a few clocks, a miss waits for a memory access timing (two
// per 16 clocks, vdp_vram_interface.v) and, for a read, for the SDRAM.
//
// This file follows those modules clock by clock as far as the CPU path is
// concerned. Times are in 85.9MHz clocks (4x the VDP tick). Not modelled:
// the command engine's own use of the cache, the VRAM refresh (one memory
// timing per line) and the exact display fetch pattern (while the display
// is enabled access timing A is taken as busy).
//
// The model gives the same clock counts as the unmodified RTL for every
// access of tests/v9968/rtl/tb_cpu_wait.v (tests/v9968/rtl/wait_rtl_compare.sh).
//
// This header has no openMSX dependencies so that it can be compared with
// the RTL by a stand-alone program (tests/v9968/rtl/wait_model_replay.cc).

#include <array>
#include <cstdint>

namespace openmsx {

class V9968WaitModel
{
public:
	using Clk = uint64_t;

	// From the first clock edge that sees /IORQ low to the edge where the
	// VDP takes the access when it is not busy (msx_slot.v: 2 synchronizer
	// flip-flops; for a write 8 more clocks before the data is sampled),
	// and from that edge to /WAIT going high (a read keeps the data on the
	// bus for 2 more clocks).
	static constexpr Clk WRITE_ACCEPT = 13;
	static constexpr Clk WRITE_RELEASE = 0;
	static constexpr Clk READ_ACCEPT = 5;
	static constexpr Clk READ_RELEASE = 3;
	// SDRAM: from the memory access timing to the read data at the cache.
	static constexpr Clk SDRAM_READ = 10;
	// The cache writes back and empties itself when the CPU has not used
	// it for this many clocks.
	static constexpr Clk CPU_IDLE_FLUSH = 256;

	enum class Kind : uint8_t {
		WRITE,        // register, palette, port #3/#4 write
		READ,         // status, port #4 read
		VRAM_WRITE,   // port #0 write (address = the VRAM address written)
		VRAM_READ,    // port #0 read (address = the read-ahead address)
		SET_READ,     // 2nd port #1 byte setting a read address (read-ahead)
	};

	struct Result {
		Clk accept;  // the VDP takes the access at this clock edge
		Clk release; // /WAIT goes high at this clock edge
	};

	/** 'displayA(clk)': is access timing A at that clock taken by the
	  * display? */
	template<typename DisplayA>
	Result access(Clk iorq, Kind kind, uint32_t address, DisplayA displayA)
	{
		bool isWrite = kind == Kind::WRITE || kind == Kind::VRAM_WRITE ||
		               kind == Kind::SET_READ;
		Clk e = iorq + (isWrite ? WRITE_ACCEPT : READ_ACCEPT);
		if (e < busyFree) e = busyFree;
		Result res{e, e + (isWrite ? WRITE_RELEASE : READ_RELEASE)};

		switch (kind) {
		case Kind::VRAM_WRITE: {
			Clk a = cacheAccept(e + 1, displayA);
			busyFree = a + 2;
			cacheOp(a, true, address, displayA);
			break;
		}
		case Kind::VRAM_READ:
		case Kind::SET_READ: {
			Clk a = cacheAccept(e + 1, displayA);
			Clk data = cacheOp(a, false, address, displayA);
			busyFree = data + 2;
			break;
		}
		default:
			break;
		}
		return res;
	}

	void reset()
	{
		*this = V9968WaitModel();
	}

	/** Whole-cycle /WAIT for a Z80 I/O access: /WAIT is first sampled
	  * 1.5 T after /IORQ goes low, then every T. Returns the number of
	  * wait states the VDP adds (0 when it is fast enough). 'tClk' is one
	  * Z80 T state in clocks. */
	[[nodiscard]] static unsigned waitStates(double iorqClk, double releaseClk, double tClk)
	{
		double first = iorqClk + 1.5 * tClk;
		if (releaseClk <= first) return 0;
		double n = (releaseClk - first) / tClk;
		auto w = unsigned(n);
		if (double(w) < n) ++w;
		return w;
	}

	// state, for savestates
	struct Line {
		uint32_t tag = 0;   // address >> 2
		uint8_t mask = 0xF; // bit = byte not written (1111 = clean)
		uint8_t age = 0;
		bool valid = false;
		bool loaded = false;
	};
	std::array<Line, 8> lines{};
	Clk busyFree = 0;     // first edge where the VDP can take an access
	Clk cacheFree = 0;    // first edge where the cache can take a request
	Clk lastCpuAccept = 0;
	bool flushArmed = false;
	// h_count (position in the 16 clock memory cycle) at clock 0
	unsigned slotPhase = 0;

private:
	/** The first memory access timing at or after 'c' that the cache can
	  * use: A (h_count = 1) when the display does not use it, B (9). */
	template<typename DisplayA>
	Clk nextSlot(Clk c, DisplayA displayA) const
	{
		while (true) {
			unsigned h = unsigned((c + slotPhase) % 16);
			if (h == 9) return c;
			if (h == 1 && !displayA(c)) return c;
			c += (h < 1) ? (1 - h) : (h < 9) ? (9 - h) : (17 - h);
		}
	}

	/** Edge at which the cache takes a CPU request that is valid from
	  * edge 'c' on. Runs the idle flush when it is due. */
	template<typename DisplayA>
	Clk cacheAccept(Clk c, DisplayA displayA)
	{
		if (flushArmed) {
			Clk start = lastCpuAccept + CPU_IDLE_FLUSH;
			if (start < c) {
				// The flush starts one clock after the timer ends.
				Clk t = (start + 1 > cacheFree) ? start + 1 : cacheFree;
				for (auto& l : lines) {
					if (l.valid && l.mask != 0xF) {
						Clk s = nextSlot(t + 1, displayA);
						t = s + 1;
					} else {
						t += 1;
					}
					l.valid = false;
				}
				// back to idle, then available
				cacheFree = t + 1;
				flushArmed = false;
			}
		}
		Clk a = (c > cacheFree) ? c : cacheFree;
		lastCpuAccept = a;
		flushArmed = true;
		return a;
	}

	/** Performs a cache request accepted at edge 'a'. Sets 'cacheFree' and
	  * returns the edge where the read data reaches the CPU interface (for
	  * a read). */
	template<typename DisplayA>
	Clk cacheOp(Clk a, bool write, uint32_t address, DisplayA displayA)
	{
		uint32_t tag = address >> 2;
		unsigned byte = address & 3;
		// lookup (a + 1)
		int hit = -1, freeL = -1, oldest = 7;
		for (int i = 0; i < 8; ++i) {
			if (lines[i].valid && lines[i].tag == tag && hit < 0) hit = i;
			if (!lines[i].valid && freeL < 0) freeL = i;
		}
		for (int i = 7; i >= 0; --i) {
			if (lines[i].age == 7) oldest = i;
		}
		int target = (hit >= 0) ? hit : (freeL >= 0) ? freeL : oldest;
		uint8_t prevAge = (hit >= 0 || freeL < 0) ? lines[target].age : 7;
		// process (a + 2)
		Clk process = a + 2;
		for (int i = 0; i < 8; ++i) {
			if (i == target) {
				lines[i].age = 0;
			} else if (lines[i].valid && lines[i].age < prevAge) {
				++lines[i].age;
			}
		}
		auto& l = lines[target];
		bool evict = hit < 0 && freeL < 0 && l.mask != 0xF;
		if (write) {
			if (hit < 0) { l.tag = tag; l.mask = 0xF; l.loaded = false; }
			l.valid = true;
			l.mask &= uint8_t(~(1 << byte));
			if (evict) {
				Clk s = nextSlot(process + 1, displayA);
				cacheFree = s + 1;
			} else {
				cacheFree = process + 1;
			}
			return process;
		}
		if (hit >= 0 && (l.loaded || !(l.mask & (1 << byte)))) {
			// hit: data at a + 3, cache free when rdata_en is low again
			cacheFree = process + 2;
			return process + 1;
		}
		if (hit < 0) {
			l.tag = tag; l.mask = 0xF; l.loaded = false; l.valid = true;
		}
		Clk s = nextSlot(process + 1, displayA);
		if (evict) s = nextSlot(s + 1, displayA);
		Clk data = s + SDRAM_READ; // cache: rdata_en set, idle
		l.loaded = true;
		cacheFree = data + 2;
		return data + 1;
	}
};

} // namespace openmsx

#endif
