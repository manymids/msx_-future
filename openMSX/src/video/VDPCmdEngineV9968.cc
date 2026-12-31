// V9968 (MSX2++ VDP) command engine.
//
// Specification: "V9968 MSX-VIDEO Technical Data Book" (chapter 3 and 8) and
// the V9968 RTL (vdp_command.v), https://github.com/hra1129/V9968_Cartridge
//
// Differences with the V9938/V9958 command engine:
// - SX is 12 bits (only LRMM uses the upper 3 bits), SY 13 bits, DY and NY
//   are 11 bits in extended mode (256kB VRAM) and 10 bits in compatible
//   mode, NX is 11 bits (only LRMM uses the upper 2 bits).
// - New commands (only in extended mode, V58 = 0, otherwise they act as
//   STOP):
//     LRMM (0011): logical VRAM->VRAM copy with rotation and scaling.
//     LFMC (0010): 1bpp font expansion CPU->VRAM.
//     LFMM (0001): 1bpp font expansion VRAM->VRAM.
// - FG4 (R#45 bit7, extended mode only): commands operate in Graphic 4
//   format regardless of the screen mode (in SCREEN0-4 only with the R#25
//   CMD bit set, as in the RTL).
// - XHR (R#45 bit6 in extended mode, MXC in compatible mode): LRMM treats
//   pixels as vertically elongated.
// - There is no expansion RAM (MXS/MXD select nothing).
// - The reserved logical operations behave like IMP/TIMP, and the
//   transparency test of the T-operations looks at the whole source byte.
// - In sprite mode 3 the VRAM layout of Graphic 6/7 is flat instead of
//   interleaved.
//
// This file emulates all commands with a single generic per-pixel
// implementation.
//
// Timing: the cost of each command step was measured on HRA!'s vdp_command.v
// and vdp_command_cache.v (unmodified) in simulation, with the memory access
// timings of vdp_vram_interface.v (tests/v9968/rtl/tb_cmd_speed.v). The engine
// runs at 85.9MHz; in normal mode every step waits ~163 clocks (V9938-like
// speed), with R#20 HS only 1 clock. Accesses share two memory timings per 16
// clocks: during the display one of them belongs to the display, which makes
// high speed commands ~10-15% slower. Costs are in tenths of a clock.

#include "VDPCmdEngine.hh"

#include "VDPVRAM.hh"

#include "EmuTime.hh"
#include "one_of.hh"

#include <array>
#include "unreachable.hh"

#include <cassert>

namespace openmsx {

using namespace VDPAccessSlots;

// Command codes (R#46 bit7-4)
static constexpr uint8_t C_STOP = 0x0;
static constexpr uint8_t C_LFMM = 0x1;
static constexpr uint8_t C_LFMC = 0x2;
static constexpr uint8_t C_LRMM = 0x3;
static constexpr uint8_t C_POINT = 0x4;
static constexpr uint8_t C_PSET = 0x5;
static constexpr uint8_t C_SRCH = 0x6;
static constexpr uint8_t C_LINE = 0x7;
static constexpr uint8_t C_LMMV = 0x8;
static constexpr uint8_t C_LMMM = 0x9;
static constexpr uint8_t C_LMCM = 0xA;
static constexpr uint8_t C_LMMC = 0xB;
static constexpr uint8_t C_HMMV = 0xC;
static constexpr uint8_t C_HMMM = 0xD;
static constexpr uint8_t C_YMMM = 0xE;
static constexpr uint8_t C_HMMC = 0xF;

// Pixel formats
static constexpr uint8_t FMT_G4 = 0; // 4bpp, 256 pixels, 128 bytes/line
static constexpr uint8_t FMT_G5 = 1; // 2bpp, 512 pixels, 128 bytes/line
static constexpr uint8_t FMT_G6 = 2; // 4bpp, 512 pixels, 256 bytes/line
static constexpr uint8_t FMT_G7 = 3; // 8bpp, 256 pixels, 256 bytes/line
static constexpr uint8_t FMT_NB = 4; // 8bpp, non-bitmap (R#25 CMD) modes

static constexpr uint8_t FG4 = 0x80;
static constexpr uint8_t XHR = 0x40;

/** V9968 logical operation (RTL func_lop). 'dst' is the destination pixel.
  * Returns the new pixel value (not yet masked to the pixel size). */
static constexpr uint8_t logOp(uint8_t op, uint8_t src, uint8_t dst)
{
	if ((op & 8) && (src == 0)) return dst; // T-operations
	switch (op & 7) {
	case 1:  return src & dst; // AND
	case 2:  return src | dst; // OR
	case 3:  return src ^ dst; // EOR
	case 4:  return uint8_t(~src); // NOT
	default: return src;       // IMP and reserved codes
	}
}

// Cost of one step in tenths of an 85.9MHz clock, measured on the RTL:
// {normal + display, normal + blanking, HS + display, HS + blanking}
struct V9968Cost { std::array<uint16_t, 4> unit, line; };
static constexpr V9968Cost COST_LMMV  = {{3392, 3376, 133, 115}, {177,  86, 150, 113}};
static constexpr V9968Cost COST_LMMM  = {{5108, 5082, 192, 174}, {313, 193, 238, 169}};
static constexpr V9968Cost COST_LRMM  = {{ 192,  174, 192, 174}, {238, 169, 238, 169}}; // no wait counter
static constexpr V9968Cost COST_HMMV  = {{1679, 1670,  59,  50}, { 73,  33,  81,  25}}; // per byte
static constexpr V9968Cost COST_HMMM  = {{3400, 3377, 117, 117}, {131, 105, 185, 102}}; // per byte
static constexpr V9968Cost COST_YMMM  = {{3390, 3370, 124, 123}, {100, 100, 100, 100}}; // per byte
static constexpr V9968Cost COST_LINE  = {{3450, 3420, 135, 118}, {  0,   0,   0,   0}};
static constexpr V9968Cost COST_SRCH  = {{1740, 1730, 100,  90}, {  0,   0,   0,   0}};
static constexpr V9968Cost COST_PSET  = {{3700, 3700, 500, 420}, {  0,   0,   0,   0}}; // whole command
static constexpr V9968Cost COST_POINT = {{1960, 1960, 320, 320}, {  0,   0,   0,   0}}; // whole command
// LFMM (no wait counter): a pixel like LMMV in high speed, plus a byte read
static constexpr V9968Cost COST_LFMM  = {{ 133,  115, 133, 115}, {150, 113, 150, 113}};
static constexpr uint16_t COST_FONT_BYTE = 80;
static constexpr uint16_t COST_START = 200; // R#46 write to the first access

// CPU transfer commands (only with 'v9968_wait' on), measured on the RTL
// with tb_cmd_speed.v +feed=1 (R#44 written as soon as TR = 1), in tenths of
// a clock: from the start / an R#44 write to TR = 1, and from the last R#44
// write to CE = 0. Index: {normal + display, normal + blanking, HS + display,
// HS + blanking}; 'unit' is the average over 4 lines of 64 pixels, with the
// cache line and line changes. LMMC and LFMC are slower in 8 bits per pixel
// modes (one cache line holds fewer pixels).
struct V9968XferCost { std::array<uint16_t, 4> first, unit, unit8, end; };
static constexpr V9968XferCost XFER_LMMC = {
	{3500, 3500, 210, 210}, {3398, 3391, 124, 107}, {3458, 3421, 145, 127},
	{1310,  670, 1340, 700}};
static constexpr V9968XferCost XFER_HMMC = {
	{1690, 1690,  40,  40}, {1680, 1680,  30,  30}, {1680, 1680,  30,  30},
	{1270,  630, 1200, 650}};
static constexpr V9968XferCost XFER_LFMC = { // HS does not change LFMC
	{   0,    0,   0,   0}, { 913,  851, 913, 851}, {1233, 1091, 1233, 1091},
	{1250,  690, 1250, 690}};

using CmdClock10 = Clock<VDP::TICKS_PER_SECOND * 4 * 10>; // tenths of 85.9MHz

/** Advances the command engine's time by measured costs. */
struct V9968Stepper {
	EmuTime t;
	EmuTime limit;
	bool instant; // 'cmdtiming broken'
	[[nodiscard]] bool limitReached() const { return t >= limit; }
	[[nodiscard]] EmuTime getTime() const { return t; }
	void next(unsigned tenths) {
		if (!instant) t += CmdClock10::duration(tenths);
	}
};

static constexpr int signExtend(int32_t v, int bits)
{
	int32_t m = 1 << (bits - 1);
	v &= (1 << bits) - 1;
	return (v ^ m) - m;
}

unsigned VDPCmdEngine::v9968PixelsPerLine() const
{
	return (v9968Fmt == FMT_G5 || v9968Fmt == FMT_G6) ? 512 : 256;
}

bool VDPCmdEngine::v9968OutX(int x) const
{
	return (x < 0) || (x >= int(v9968PixelsPerLine()));
}

unsigned VDPCmdEngine::v9968Addr(unsigned x, unsigned y) const
{
	unsigned addr = [&] {
		switch (v9968Fmt) {
		case FMT_G4:
			return ((y & (v9968Big ? 2047 : 1023)) << 7) | ((x & 255) >> 1);
		case FMT_G5:
			return ((y & (v9968Big ? 2047 : 1023)) << 7) | ((x & 511) >> 2);
		case FMT_G6:
			return ((y & (v9968Big ? 1023 : 511)) << 8) | ((x & 511) >> 1);
		case FMT_G7:
		case FMT_NB:
		default:
			return ((y & (v9968Big ? 1023 : 511)) << 8) | (x & 255);
		}
	}();
	if (v9968Planar) {
		// Graphic 6/7 (without sprite mode 3): VRAM is interleaved,
		// A17 does not take part in that.
		addr = (addr & 0x20000) | ((addr & 1) << 16) | ((addr & 0x1FFFF) >> 1);
	}
	return addr;
}

uint8_t VDPCmdEngine::v9968Point(unsigned x, unsigned y) const
{
	uint8_t b = vram.cmdReadWindow.readNP(v9968Addr(x, y));
	switch (v9968Fmt) {
	case FMT_G4:
	case FMT_G6:
		return (x & 1) ? (b & 0x0F) : (b >> 4);
	case FMT_G5:
		return (b >> ((3 - (x & 3)) * 2)) & 3;
	default:
		return b;
	}
}

void VDPCmdEngine::v9968Pset(unsigned x, unsigned y, uint8_t src, EmuTime time)
{
	unsigned addr = v9968Addr(x, y);
	uint8_t b = vram.cmdWriteWindow.readNP(addr);
	uint8_t op = CMD & 0x0F;
	switch (v9968Fmt) {
	case FMT_G4:
	case FMT_G6: {
		unsigned sh = (x & 1) ? 0 : 4;
		uint8_t dst = (b >> sh) & 0x0F;
		uint8_t p = logOp(op, src, dst) & 0x0F;
		b = uint8_t((b & ~(0x0F << sh)) | (p << sh));
		break;
	}
	case FMT_G5: {
		unsigned sh = (3 - (x & 3)) * 2;
		uint8_t dst = (b >> sh) & 0x03;
		uint8_t p = logOp(op, src, dst) & 0x03;
		b = uint8_t((b & ~(0x03 << sh)) | (p << sh));
		break;
	}
	default:
		b = logOp(op, src, b);
		break;
	}
	vram.cmdWrite(addr, b, time);
}

void VDPCmdEngine::v9968EstimateFinish(unsigned ticksPerUnit, unsigned unitsPerLine)
{
	// Underestimation of the remaining time (only used to know when the
	// status (CE) can change, and for the command end interrupt).
	if (vdp.getBrokenCmdTiming()) {
		setStatusChangeTime(EmuTime::zero());
		return;
	}
	// (byte commands pass their bytes per line: ANX counts bytes there)
	unsigned nx = unitsPerLine ? unitsPerLine : (NX ? NX : v9968PixelsPerLine());
	unsigned units = (ANX < nx) ? (nx - ANX) : 1;
	auto t = VDP::VDPClock::duration(ticksPerUnit);
	t *= units;
	setStatusChangeTime(engineTime + t);
}

void VDPCmdEngine::setCmdRegV9968(uint8_t index, uint8_t value)
{
	bool ext = vdp.isV9968ExtMode();
	switch (index) {
	case 0x00: // R#32: SX[7:0], font address [7:0]
		SX = (SX & 0xF00) | value;
		fontAddr = (fontAddr & 0x3FF00) | value;
		break;
	case 0x01: // R#33: SX[11:8], font address [15:8]
		SX = (SX & 0x0FF) | ((value & 0x0F) << 8);
		fontAddr = (fontAddr & 0x300FF) | (value << 8);
		break;
	case 0x02: // R#34: SY[7:0], font address [17:16]
		SY = (SY & 0x1F00) | value;
		fontAddr = (fontAddr & 0x0FFFF) | ((value & 0x03) << 16);
		break;
	case 0x03: // R#35: SY[12:8]
		SY = (SY & 0x00FF) | ((value & 0x1F) << 8);
		break;
	case 0x04: // R#36: DX[7:0]
		DX = (DX & 0x100) | value;
		break;
	case 0x05: // R#37: DX[8]
		DX = (DX & 0x0FF) | ((value & 0x01) << 8);
		break;
	case 0x06: // R#38: DY[7:0]
		DY = (DY & 0x700) | value;
		break;
	case 0x07: // R#39: DY[10:8] (DY[10] only in 256kB mode)
		DY = (DY & 0x0FF) | ((value & (ext ? 0x07 : 0x03)) << 8);
		break;
	case 0x08: // R#40: NX[7:0]
		NX = (NX & 0x700) | value;
		break;
	case 0x09: // R#41: NX[10:8]
		NX = (NX & 0x0FF) | ((value & 0x07) << 8);
		break;
	case 0x0A: // R#42: NY[7:0]
		NY = (NY & 0x700) | value;
		break;
	case 0x0B: // R#43: NY[10:8] (NY[10] only in 256kB mode)
		NY = (NY & 0x0FF) | ((value & (ext ? 0x07 : 0x03)) << 8);
		break;
	case 0x0C: // R#44: color / CPU transfer data
		COL = value;
		if (!CMD) status &= ~TR;
		transfer = true;
		break;
	case 0x0D: // R#45: argument
		// FG4 only exists in extended mode, bit6 is MXC (compatible
		// mode, handled by the VDP) or XHR (extended mode).
		ARG = ext ? value : (value & 0x7F);
		break;
	case 0x0E: // R#46: command (started by the caller)
		break;
	case 0x0F: VX = int16_t((VX & 0xFF00) | value); break;        // R#47
	case 0x10: VX = int16_t((VX & 0x00FF) | (value << 8)); break; // R#48
	case 0x11: VY = int16_t((VY & 0xFF00) | value); break;        // R#49
	case 0x12: VY = int16_t((VY & 0x00FF) | (value << 8)); break; // R#50
	case 0x13: WSX = (WSX & 0x100) | value; break;              // R#51
	case 0x14: WSX = (WSX & 0x0FF) | ((value & 1) << 8); break; // R#52
	case 0x15: WSY = (WSY & 0x700) | value; break;              // R#53
	case 0x16: WSY = (WSY & 0x0FF) | ((value & 7) << 8); break; // R#54
	case 0x17: WEX = (WEX & 0x100) | value; break;              // R#55
	case 0x18: WEX = (WEX & 0x0FF) | ((value & 1) << 8); break; // R#56
	case 0x19: WEY = (WEY & 0x700) | value; break;              // R#57
	case 0x1A: WEY = (WEY & 0x0FF) | ((value & 7) << 8); break; // R#58
	default:
		break;
	}
}

uint8_t VDPCmdEngine::peekCmdRegV9968(uint8_t index) const
{
	switch (index) {
	case 0x00: return uint8_t(SX & 0xFF);
	case 0x01: return uint8_t(SX >> 8);
	case 0x02: return uint8_t(SY & 0xFF);
	case 0x03: return uint8_t(SY >> 8);
	case 0x04: return uint8_t(DX & 0xFF);
	case 0x05: return uint8_t(DX >> 8);
	case 0x06: return uint8_t(DY & 0xFF);
	case 0x07: return uint8_t(DY >> 8);
	case 0x08: return uint8_t(NX & 0xFF);
	case 0x09: return uint8_t(NX >> 8);
	case 0x0A: return uint8_t(NY & 0xFF);
	case 0x0B: return uint8_t(NY >> 8);
	case 0x0C: return COL;
	case 0x0D: return ARG;
	case 0x0E: return CMD;
	case 0x0F: return uint8_t(VX & 0xFF);
	case 0x10: return uint8_t(uint16_t(VX) >> 8);
	case 0x11: return uint8_t(VY & 0xFF);
	case 0x12: return uint8_t(uint16_t(VY) >> 8);
	case 0x13: return uint8_t(WSX & 0xFF);
	case 0x14: return uint8_t(WSX >> 8);
	case 0x15: return uint8_t(WSY & 0xFF);
	case 0x16: return uint8_t(WSY >> 8);
	case 0x17: return uint8_t(WEX & 0xFF);
	case 0x18: return uint8_t(WEX >> 8);
	case 0x19: return uint8_t(WEY & 0xFF);
	case 0x1A: return uint8_t(WEY >> 8);
	default:   return 0xFF;
	}
}

void VDPCmdEngine::startV9968(EmuTime time)
{
	uint8_t code = CMD >> 4;
	bool ext = vdp.isV9968ExtMode();
	bool fg4 = ext && (ARG & FG4);

	// Commands only work in Graphic 4-7, or in other modes when the R#25
	// CMD bit is set (scrMode == 4). FG4 does not enable them in SCREEN0-4
	// (RTL 2026-11-14, as the V9958; the data book says otherwise).
	if ((code == C_STOP) || (scrMode < 0) ||
	    (!ext && (code == one_of(C_LRMM, C_LFMC, C_LFMM)))) {
		// STOP, or the new commands in compatible mode (act as STOP)
		CMD = 0;
		commandDone(time);
		return;
	}

	// Register adjustments at command start (RTL).
	if (code != C_LRMM) {
		SX &= 0x1FF;               // SX[11:9] cleared
		NX &= 0x1FF;               // NX[10:9] cleared
		SY &= ext ? 0x7FF : 0x3FF; // SY[12:11] / SY[12:10] cleared
	}
	if (!ext) {
		DY &= 0x3FF;
		NY &= 0x3FF;
	}

	v9968Fmt = fg4 ? FMT_G4 : uint8_t(scrMode);
	v9968Big = ext;
	v9968Planar = vdp.getDisplayMode().isPlanar();
	v9968XHR = ext && (ARG & XHR);

	status |= CE;
	executingProbe = true;
	cmdProbe.signal(); // must be after executingProbe

	vram.cmdReadWindow .setMask(0x3FFFF, ~0u << 18, time);
	vram.cmdWriteWindow.setMask(0x3FFFF, ~0u << 18, time);

	ASX = SX;
	ADX = DX;
	ANX = 0;
	linesDone = 0;
	// Geo3D face span (RTL 2026-11-01, vdp_command.v w_geo_hmmv_start): a
	// LINE with LOP=IMP written with the fill_span tag, in SCREEN 8 (not
	// YJK), DX < 256, no FG4, MAJ=DIX=DIY=0 and NY=0, is drawn as a
	// one-row HMMV of NX+1 bytes. Same pixels and end state as the LINE,
	// only the speed differs.
	geoHmmv = geoFillSpan && (CMD == 0x70) &&
	          (vdp.getDisplayMode().getByte() == DisplayMode::GRAPHIC7) &&
	          !(DX & 0x100) && !fg4 && !(ARG & (MAJ | DIX | DIY)) && (NY == 0);
	nyTotal = NY ? NY : (ext ? 2048 : 1024);
	phase = 0;

	Delta startDelta = Delta::CMD_START_88;
	switch (code) {
	case C_POINT:
		startDelta = Delta::CMD_START_63;
		break;
	case C_LINE:
		// ASX is the Bresenham accumulator for LINE
		ASX = ((NX - 1) >> 1) & 0x7FF;
		startDelta = Delta::CMD_START_112;
		break;
	case C_LMMM:
	case C_LRMM:
		startDelta = Delta::CMD_START_64;
		break;
	case C_LMCM:
		transfer = true;
		status |= TR;
		startDelta = Delta::CMD_START_76;
		break;
	case C_LMMC:
		// do not set 'transfer = true', see startLmmc()
		status |= TR;
		break;
	case C_HMMC:
		status |= TR;
		startDelta = Delta::CMD_START_112;
		break;
	case C_HMMV:
		startDelta = Delta::CMD_START_112;
		break;
	case C_HMMM:
	case C_YMMM:
		startDelta = Delta::CMD_START_100;
		break;
	case C_LFMC:
		// The CPU sends the pattern bytes after the command started.
		fgColor = COL;
		transfer = false;
		status |= TR;
		bitIdx = 0;
		charDX = DX; // DX0, DY0: the end state is computed from them
		charDY = DY;
		break;
	case C_LFMM:
		fgColor = COL;
		bitIdx = 0;
		charIdx = 0;
		charDX = DX;
		charDY = DY;
		break;
	default:
		break;
	}
	if (code == C_LRMM) {
		// Reference point in fixed point (8 fractional bits); with XHR
		// the Y coordinate has an extra fractional bit.
		lrmmX = int32_t(SX) << 8;
		lrmmY = int32_t(SY) << (v9968XHR ? 9 : 8);
		lrmmX2 = lrmmX;
		lrmmY2 = lrmmY;
	}
	xferTimed = (code == one_of(C_LMMC, C_HMMC, C_LFMC)) &&
	            vdp.isV9968WaitOn() && !vdp.getBrokenCmdTiming();
	xferEndPending = false;
	if (xferTimed) {
		xferTime = time;
		xferTr = time;
		if (code == C_LFMC) {
			// waits for the CPU's first byte: TR = 1 after 2 clocks,
			// sooner than any CPU access can see it
			xferFirst = false;
		} else {
			// the byte in R#44 is the first one
			status &= ~TR;
			xferFirst = true;
		}
	}
	(void)startDelta; // V9938 timing, not used for the V9968
	{
		unsigned ci = (vdp.isHighSpeedCmd() ? 2 : 0) + (vdp.isDisplayEnabled() ? 0 : 1);
		V9968Stepper s{time, time, vdp.getBrokenCmdTiming()};
		s.next(COST_START + ((code == C_POINT) ? COST_POINT.unit[ci] : 0));
		engineTime = s.getTime();
	}
	setStatusChangeTime(EmuTime::zero()); // will be refined while executing
}

bool VDPCmdEngine::xferStep(EmuTime limit, unsigned ci, const V9968XferCost& cost)
{
	// Returns true when there is nothing to do yet.
	(void)cost;
	(void)ci;
	if (xferEndPending) {
		if (limit >= xferTr) status |= TR;
		if (limit >= xferEnd) {
			xferEndPending = false;
			commandDone(xferEnd);
		}
		return true;
	}
	if (!transfer) {
		if (!(status & TR) && (limit >= xferTr)) status |= TR;
		return true;
	}
	return false; // handle the byte now
}

void VDPCmdEngine::xferHandled(bool done, unsigned ci, const V9968XferCost& cost)
{
	bool eightBit = (v9968Fmt == FMT_G7) || (v9968Fmt == FMT_NB);
	if (done) {
		// TR goes back to 1 almost at once, CE when the cache is
		// written back
		xferEndPending = true;
		xferTr = xferTime + CmdClock10::duration(30);
		xferEnd = xferTime + CmdClock10::duration(cost.end[ci]);
	} else {
		unsigned t = xferFirst ? cost.first[ci]
		           : eightBit ? cost.unit8[ci] : cost.unit[ci];
		xferTr = xferTime + CmdClock10::duration(t);
	}
	xferFirst = false;
}

void VDPCmdEngine::executeV9968(EmuTime limit)
{
	uint8_t code = CMD >> 4;
	int TX = (ARG & DIX) ? -1 : 1;
	int TY = (ARG & DIY) ? -1 : 1;
	unsigned ppl = v9968PixelsPerLine();
	unsigned nyCount = nyTotal;
	unsigned yMask = v9968Big ? 0x7FF : 0x3FF;

	// Byte commands (HMMx, YMMM): in G4/G5/G6 (or FG4) they process whole
	// bytes, so the X step is the number of pixels per byte.
	unsigned ppbShift = (v9968Fmt == FMT_G5) ? 2
	                  : (v9968Fmt == FMT_G4 || v9968Fmt == FMT_G6) ? 1 : 0;

	// End of a line of a block command; returns true when the command is
	// finished.
	auto nextLine = [&](bool useSY) {
		ADX = DX; ASX = SX; ANX = 0;
		bool topDst = (TY < 0) && (DY == 0);
		bool topSrc = useSY && (TY < 0) && (SY == 0);
		DY = (DY + TY) & yMask;
		if (useSY) SY = (SY + TY) & (v9968Big ? 0x7FF : 0x3FF);
		NY = (NY - 1) & 0x7FF;
		++linesDone;
		return (linesDone >= nyCount) || topDst || topSrc;
	};

	V9968Stepper calculator{engineTime, limit, vdp.getBrokenCmdTiming()};
	// cost column: normal/HS, display/blanking
	unsigned ci = (vdp.isHighSpeedCmd() ? 2 : 0) + (vdp.isDisplayEnabled() ? 0 : 1);
	switch (code) {
	case C_POINT:
		if (calculator.limitReached()) return;
		COL = v9968Point(SX, SY);
		commandDone(calculator.getTime());
		break;

	case C_PSET: {
		if (calculator.limitReached()) return;
		EmuTime t0 = calculator.getTime(); // all accesses of this pixel happen at t0
		calculator.next(COST_PSET.unit[ci]);
		v9968Pset(DX, DY, COL, t0);
		commandDone(t0);
		break;
	}

	case C_SRCH: {
		bool eq = (ARG & EQ) != 0;
		while (!calculator.limitReached()) {
			uint8_t p = v9968Point(ASX, SY);
			if ((p == COL) != eq) {
				status |= BD; // border detected
				commandDone(calculator.getTime());
				break;
			}
			int nx = int(ASX) + TX;
			if (v9968OutX(nx)) {
				// this does NOT reset the BD flag!
				commandDone(calculator.getTime());
				break;
			}
			ASX = unsigned(nx);
			calculator.next(COST_SRCH.unit[ci]);
		}
		break;
	}

	case C_LINE: {
		unsigned mask = 0x7FF;
		while (!calculator.limitReached()) {
			EmuTime t0 = calculator.getTime(); // all accesses of this pixel happen at t0
			v9968Pset(ADX, DY, COL, t0);
			// (Geo3D face span: one HMMV byte per pixel; the command
			// ends at the last access, as a one-row HMMV)
			unsigned delta = geoHmmv ? COST_HMMV.unit[ci] : COST_LINE.unit[ci];
			if ((ARG & MAJ) == 0) {
				// X-axis is the major direction.
				ADX += TX;
				if (ANX++ == NX || v9968OutX(int(ADX))) {
					commandDone(t0);
					break;
				}
				if (ASX < NY) {
					ASX += NX;
					if ((TY < 0) && (DY == 0)) {
						commandDone(t0);
						break;
					}
					DY = (DY + TY) & yMask;
					delta = COST_LINE.unit[ci];
				}
				ASX = (ASX - NY) & mask;
			} else {
				// Y-axis is the major direction.
				if ((TY < 0) && (DY == 0)) {
					commandDone(t0);
					break;
				}
				DY = (DY + TY) & yMask;
				if (ASX < NY) {
					ASX += NX;
					ADX += TX;
					delta = COST_LINE.unit[ci];
				}
				ASX = (ASX - NY) & mask;
				if (ANX++ == NX || v9968OutX(int(ADX))) {
					commandDone(t0);
					break;
				}
			}
			calculator.next(delta);
		}
		break;
	}

	case C_LMMV:
	case C_LMMM:
	case C_LRMM: {
		unsigned nxCount = NX ? NX : 2048;
		bool useSY = (code == C_LMMM);
		while (!calculator.limitReached()) {
			EmuTime t0 = calculator.getTime(); // all accesses of this pixel happen at t0
			uint8_t src = COL;
			if (code == C_LMMM) {
				src = v9968Point(ASX, SY);
				// (source read: included in the unit cost)
			} else if (code == C_LRMM) {
				int rx = signExtend(lrmmX >> 8, 12);
				int ry = signExtend(lrmmY >> (v9968XHR ? 9 : 8), 13);
				if ((rx < int(WSX)) || (rx > int(WEX)) ||
				    (ry < int(WSY)) || (ry > int(WEY))) {
					src = COL; // outside the source window
				} else {
					src = v9968Point(unsigned(rx), unsigned(ry));
				}
				// (source read: included in the unit cost)
			}
			v9968Pset(ADX, DY, src, t0);

			const V9968Cost& cc = (code == C_LMMV) ? COST_LMMV
			                    : (code == C_LMMM) ? COST_LMMM : COST_LRMM;
			unsigned delta = cc.unit[ci];
			++ANX;
			int nx = int(ADX) + TX;
			int sx = int(ASX) + TX;
			if (code == C_LRMM) {
				lrmmX += VX;
				lrmmY += VY;
			}
			if ((ANX >= nxCount) || v9968OutX(nx) ||
			    (useSY && v9968OutX(sx))) {
				delta = cc.unit[ci] + cc.line[ci];
				if (code == C_LRMM) {
					// next line: rotate the step vector 90 degrees
					int f = v9968XHR ? 2 : 1;
					lrmmX2 -= VY * f;
					lrmmY2 += VX * f;
					lrmmX = lrmmX2;
					lrmmY = lrmmY2;
				}
				if (nextLine(useSY)) {
					commandDone(t0);
					break;
				}
			} else {
				ADX = unsigned(nx);
				ASX = unsigned(sx);
			}
			calculator.next(delta);
		}
		if (CMD) v9968EstimateFinish((code == C_LMMV) ? COST_LMMV.unit[ci] / 40
		                             : (code == C_LMMM) ? COST_LMMM.unit[ci] / 40
		                                                : COST_LRMM.unit[ci] / 40);
		break;
	}

	case C_HMMV:
	case C_HMMM:
	case C_YMMM: {
		// NX counts pixels, the lower bits are ignored (byte command).
		unsigned bpl = ppl >> ppbShift; // bytes per line
		unsigned nxBytes = (code == C_YMMM) ? bpl
		                 : ((NX >> ppbShift) ? (NX >> ppbShift) : bpl);
		int step = TX << ppbShift;
		bool useSY = (code != C_HMMV);
		unsigned& srcX = (code == C_YMMM) ? ADX : ASX;
		while (!calculator.limitReached()) {
			EmuTime t0 = calculator.getTime(); // all accesses of this pixel happen at t0
			unsigned dAddr = v9968Addr(ADX, DY);
			if (code == C_HMMV) {
				vram.cmdWrite(dAddr, COL, t0);
			} else {
				uint8_t b = vram.cmdReadWindow.readNP(v9968Addr(srcX, SY));
				vram.cmdWrite(dAddr, b, t0);
			}
			const V9968Cost& cc = (code == C_HMMV) ? COST_HMMV
			                    : (code == C_HMMM) ? COST_HMMM : COST_YMMM;
			unsigned delta = cc.unit[ci];
			++ANX;
			int nx = int(ADX) + step;
			int sx = int(ASX) + step;
			if ((ANX >= nxBytes) || v9968OutX(nx) ||
			    ((code == C_HMMM) && v9968OutX(sx))) {
				delta = cc.unit[ci] + cc.line[ci];
				if (nextLine(useSY)) {
					commandDone(t0);
					break;
				}
			} else {
				ADX = unsigned(nx);
				ASX = unsigned(sx);
			}
			calculator.next(delta);
		}
		if (CMD) v9968EstimateFinish(((code == C_HMMV) ? COST_HMMV.unit[ci]
		                              : (code == C_HMMM) ? COST_HMMM.unit[ci]
		                                                 : COST_YMMM.unit[ci]) / 40,
		                             nxBytes);
		break;
	}

	case C_LMCM: {
		if (!transfer) return;
		if (calculator.limitReached()) return;
		unsigned nxCount = NX ? NX : 2048;
		COL = v9968Point(ASX, SY);
		transfer = false;
		++ANX;
		int sx = int(ASX) + TX;
		if ((ANX >= nxCount) || v9968OutX(sx)) {
			ASX = SX; ANX = 0;
			bool top = (TY < 0) && (SY == 0);
			SY = (SY + TY) & (v9968Big ? 0x7FF : 0x3FF);
			NY = (NY - 1) & 0x7FF;
			if ((++linesDone >= nyCount) || top) {
				commandDone(calculator.getTime());
			}
		} else {
			ASX = unsigned(sx);
		}
		nextAccessSlot(limit); // TODO
		break;
	}

	case C_LMMC:
	case C_HMMC: {
		if (xferTimed && xferStep(limit, ci, (code == C_HMMC) ? XFER_HMMC : XFER_LMMC)) break;
		if (!transfer) return;
		bool isByte = (code == C_HMMC);
		unsigned nxCount = isByte
			? ((NX >> ppbShift) ? (NX >> ppbShift) : (ppl >> ppbShift))
			: (NX ? NX : 2048);
		int step = isByte ? (TX << ppbShift) : TX;
		if (isByte) {
			vram.cmdWrite(v9968Addr(ADX, DY), COL, limit);
		} else {
			v9968Pset(ADX, DY, COL, limit);
		}
		// Execution is emulated as instantaneous (see executeLmmc()),
		// with 'xferTimed' TR stays 0 for the RTL's time.
		transfer = false;
		++ANX;
		int nx = int(ADX) + step;
		bool done = false;
		if ((ANX >= nxCount) || v9968OutX(nx)) {
			done = nextLine(false);
		} else {
			ADX = unsigned(nx);
		}
		if (xferTimed) {
			xferHandled(done, ci, isByte ? XFER_HMMC : XFER_LMMC);
		} else if (done) {
			commandDone(limit);
		}
		nextAccessSlot(limit); // inaccurate, but avoid assert
		break;
	}

	case C_LFMC: {
		// Each byte written to R#44 holds 8 dots (MSB first): 1 = the
		// foreground color (R#44 at command start), 0 = R#12.
		if (xferTimed && xferStep(limit, ci, XFER_LFMC)) break;
		if (!transfer) return;
		unsigned nxCount = NX ? NX : 512;
		uint8_t bg = vdp.peekRegister(12, limit);
		uint8_t pattern = COL;
		transfer = false;
		bool lfmcDone = false;
		for (int bit = 7; bit >= 0; --bit) {
			uint8_t src = (pattern & (1 << bit)) ? fgColor : bg;
			v9968Pset(ADX, DY, src, limit);
			++ANX;
			int nx = int(ADX) + TX;
			if ((ANX >= nxCount) || v9968OutX(nx)) {
				// End of line: remaining bits of this byte are
				// discarded, the next line starts with a new byte.
				bool nxEnd = ANX >= nxCount;
				if (nextLine(false)) {
					// End state (RTL 2026-11-22, like LFMM): DY and
					// NY keep their start values, DX moves to the
					// next character (DX0 +/- NX), except when the
					// last row was cut at the X edge.
					DY = charDY;
					NY = nyTotal & yMask;
					if (nxEnd) {
						DX = unsigned(int(charDX) + TX * int(nxCount)) & 0x1FF;
					}
					lfmcDone = true;
				}
				break;
			}
			ADX = unsigned(nx);
		}
		if (xferTimed) {
			xferHandled(lfmcDone, ci, XFER_LFMC);
		} else if (lfmcDone) {
			commandDone(limit);
		}
		nextAccessSlot(limit); // inaccurate, but avoid assert
		break;
	}

	case C_LFMM: {
		// NX characters of 8 x NY dots, read from VRAM at the font
		// address (R#32-R#34, 18 bits), one byte per line, MSB first.
		unsigned numChars = NX ? NX : 512;
		uint8_t bg = vdp.peekRegister(12, limit);
		while (!calculator.limitReached()) {
			EmuTime t0 = calculator.getTime(); // all accesses of this pixel happen at t0
			if (bitIdx == 0) {
				// read the next pattern byte; the font address is a
				// CPU-view address, interleaved like the CPU access in
				// Graphic 6/7 without sprite mode 3 (RTL 2026-11-14)
				unsigned fa = fontAddr & 0x3FFFF;
				if (v9968Planar) {
					fa = (fa & 0x20000) | ((fa & 1) << 16) | ((fa & 0x1FFFF) >> 1);
				}
				fontByte = vram.cmdReadWindow.readNP(fa);
				fontAddr = (fontAddr + 1) & 0x3FFFF;
				bitIdx = 8;
				calculator.next(COST_FONT_BYTE);
				if (calculator.limitReached()) break;
			}
			--bitIdx;
			uint8_t src = (fontByte & (1 << bitIdx)) ? fgColor : bg;
			v9968Pset(ADX, DY, src, t0);
			unsigned delta = COST_LFMM.unit[ci];

			int nx = int(ADX) + TX;
			bool lineOut = v9968OutX(nx);
			if ((bitIdx == 0) || lineOut) {
				// end of this line of the character
				bitIdx = 0;
				delta = COST_LFMM.unit[ci] + COST_LFMM.line[ci];
				++linesDone;
				bool top = (TY < 0) && (DY == 0);
				if (top && (linesDone < nyCount)) {
					// The character is cut at Y=0: skip the font
					// bytes of its invisible rows, the next one
					// starts at its own first row (RTL 2026-11-15).
					fontAddr = (fontAddr + (nyCount - linesDone)) & 0x3FFFF;
				}
				if ((linesDone >= nyCount) || top) {
					// next character, starts again at the top line
					linesDone = 0;
					DY = charDY;
					++charIdx;
					int cx = int(charDX) + 8 * TX;
					if ((charIdx >= numChars) || v9968OutX(cx)) {
						DX = v9968OutX(cx) ? DX : unsigned(cx);
						commandDone(t0);
						break;
					}
					charDX = unsigned(cx);
					DX = charDX;
				} else {
					DY = (DY + TY) & yMask;
				}
				ADX = charDX;
			} else {
				ADX = unsigned(nx);
			}
			calculator.next(delta);
		}
		if (CMD) v9968EstimateFinish(COST_LFMM.unit[ci] / 40);
		break;
	}

	default:
		UNREACHABLE;
	}
	if (code != one_of(C_LMCM, C_LMMC, C_HMMC, C_LFMC)) {
		engineTime = calculator.getTime();
	}
	if (CMD && (code == one_of(C_SRCH, C_LINE, C_LMCM, C_LMMC, C_HMMC, C_LFMC))) {
		// No estimate: check again soon (only matters for the command
		// end interrupt and the debugger probes).
		setStatusChangeTime(EmuTime::zero());
	}
}

} // namespace openmsx
