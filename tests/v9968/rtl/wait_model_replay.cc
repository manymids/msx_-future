// Runs the access sequence of tb_cpu_wait.v through the emulator's WAIT
// model (openMSX/src/video/V9968WaitModel.hh) and prints the same
// "ACC ..." lines, so that both can be compared (tests/v9968/t_wait.tcl
// has the numbers; README "WAIT").
//
//   g++ -std=c++20 -I openMSX/src/video tests/v9968/rtl/wait_model_replay.cc
//   ./a.out <gap> <display 0|1>
#include "V9968WaitModel.hh"
#include <cstdio>
#include <cstdlib>
#include <string>

using openmsx::V9968WaitModel;
using K = V9968WaitModel::Kind;

static V9968WaitModel model;
static V9968WaitModel::Clk n0 = 0; // negedge where the next access starts
static int gap = 8;
static bool display = false;
static std::string scen;

static void io(K kind, bool write, unsigned port, unsigned address, int idx)
{
	auto iorq = n0 + 1;
	auto r = model.access(iorq, kind, address, [](auto) { return display; });
	auto waited = r.release - iorq + 1;
	if (idx >= 0) {
		std::printf("ACC %s %d %s %02x %llu\n", scen.c_str(), idx,
		            write ? "W" : "R", port, (unsigned long long)waited);
	}
	auto end = n0 + waited;   // negedge where /WAIT is seen high
	n0 = end + 2 + gap + 1;
}

static void idle(int clocks) { n0 += clocks; }

static unsigned ptr = 0;
static void setAddr(unsigned a, bool write)
{
	io(K::WRITE, true, 0x99, 0, -1);
	ptr = a;
	io(write ? K::WRITE : K::SET_READ, true, 0x99, a, -1);
}

int main(int argc, char** argv)
{
	if (argc > 1) gap = std::atoi(argv[1]);
	if (argc > 2) display = std::atoi(argv[2]) != 0;
	model.slotPhase = 15; // the bench's h_count is 0 at clock edge 1
	n0 = 5 + 5 + 20 + 1; // reset, initial busy, settle (as the bench)

	scen = "reg";
	for (int i = 0; i < 4; ++i) {
		// 99 00, 99 00 (= set read address 0), twice
		io((i & 1) ? K::SET_READ : K::WRITE, true, 0x99, 0, i);
	}
	for (int i = 0; i < 2; ++i) io(K::WRITE, true, 0x9B, 0, i);
	for (int i = 0; i < 4; ++i) io(K::READ, false, 0x99, 0, i);
	io(K::READ, false, 0x9C, 0, 0);
	io(K::WRITE, true, 0x9A, 0, 0);

	scen = "wseq";
	setAddr(0x100, true);
	for (int i = 0; i < 64; ++i) io(K::VRAM_WRITE, true, 0x98, ptr++, i);
	idle(2000);

	scen = "rseq";
	setAddr(0x100, false);
	for (int i = 0; i < 64; ++i) io(K::VRAM_READ, false, 0x98, ++ptr, i);
	idle(2000);

	scen = "wr";
	for (int i = 0; i < 8; ++i) {
		setAddr(0x200 + i * 64, true);
		io(K::VRAM_WRITE, true, 0x98, ptr++, i);
		setAddr(0x200 + i * 64, false);
		io(K::VRAM_READ, false, 0x98, ++ptr, i);
	}

	scen = "scat";
	for (int i = 0; i < 24; ++i) {
		setAddr((i * 1237) & 0x3FFF, true);
		io(K::VRAM_WRITE, true, 0x98, ptr++, i);
		io(K::VRAM_WRITE, true, 0x98, ptr++, i);
	}
	for (int i = 0; i < 24; ++i) {
		setAddr((i * 2903 + 5) & 0x3FFF, false);
		io(K::VRAM_READ, false, 0x98, ++ptr, i);
	}

	scen = "idle";
	setAddr(0x0800, true);
	for (int i = 0; i < 24; ++i) {
		io(K::VRAM_WRITE, true, 0x98, ptr++, i);
		idle(230 + i * 3);
	}
}
