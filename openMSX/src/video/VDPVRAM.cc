#include "VDPVRAM.hh"

#include "Renderer.hh"
#include "SpriteChecker.hh"

#include "outer.hh"
#include "ranges.hh"
#include "serialize.hh"
#include "xrange.hh"

#include <algorithm>
#include <array>
#include <bit>
#include <functional>

namespace openmsx {

// class VRAMWindow

VRAMWindow::VRAMWindow(Ram& vram)
	: baseData(vram.data())
	, data(vram.data())
	// sizeMask will be initialized shortly by the VDPVRAM class
{
}


uint8_t VDPVRAM::debugRead(unsigned address, EmuTime time)
{
	// 'address' is physical: V9968 bank in A21-A18 (kept), mirroring
	// below that
	address = (address & sizeMask) | (address & ~0x3FFFFu);
	if (cmdWriteWindow.isInside(address)) {
		cmdEngine->sync(time);
	}
	return data[address];
}

void VDPVRAM::debugReadBlock(unsigned start, std::span<uint8_t> output, EmuTime time,
                             bool cmdWrites, auto transform)
{
	if (cmdWrites) {
		cmdEngine->sync(time);
	}
	for (auto i : xrange(output.size())) {
		unsigned a = transform(unsigned(start + i));
		output[i] = data[(a & sizeMask) | (a & ~0x3FFFFu)];
	}
}


// class LogicalVRAMDebuggable

/** This debuggable is always 128kB in size, even if the actual amount of VRAM
 *  is different:
 * - If there is less actual VRAM (e.g. 64kB), the upper regions of this
 *   debuggable act in the same way as if the CPU would read/write those
 *   addresses (mirroring or return fixed value / ignore write).
 * - If there is more VRAM (128kB + 64kB extended VRAM), the extended VRAM
 *   part is not accessible via this debuggable (it is via the 'physical VRAM'
 *   debuggable). We might change this in the future, but the interaction
 *   between interleaving and extended VRAM can be tricky, for example the
 *   size of this debuggable would have to be 256kB to be able to access the
 *   complete extended VRAM in interleaved mode.
 */
VDPVRAM::LogicalVRAMDebuggable::LogicalVRAMDebuggable(const VDP& vdp_)
	: SimpleDebuggable(vdp_.getMotherBoard(), vdp_.getName() == "VDP" ? "VRAM" :
			vdp_.getName() + " VRAM",
			"CPU view on video RAM given the current display mode.",
			 vdp_.isV9968() ? 256 * 1024 : 128 * 1024) // 128kB (V9968: 256kB)
{
}

[[nodiscard]] static constexpr unsigned planarAddress(unsigned address)
{
	// A17 (V9968 256kB VRAM) is not part of the interleave.
	return (address & 0x20000) | (((address << 16) | ((address & 0x1FFFF) >> 1)) & 0x1FFFF);
}

unsigned VDPVRAM::LogicalVRAMDebuggable::transform(unsigned address)
{
	// (V9968: in the CPU access bank, R#28)
	const auto& vram = OUTER(VDPVRAM, logicalVRAMDebug);
	return (vram.vdp.getDisplayMode().isPlanar() ? planarAddress(address) : address)
	     | vram.cpuBankOffset;
}

uint8_t VDPVRAM::LogicalVRAMDebuggable::read(unsigned address, EmuTime time)
{
	auto& vram = OUTER(VDPVRAM, logicalVRAMDebug);
	return vram.debugRead(transform(address), time);
}

void VDPVRAM::LogicalVRAMDebuggable::readBlock(unsigned start, std::span<uint8_t> output)
{
	assert(start + output.size() <= getSize());
	if (output.empty()) return;
	auto& vram = OUTER(VDPVRAM, logicalVRAMDebug);
	auto time = getMotherBoard().getCurrentTime();
	auto last = unsigned(start + output.size() - 1);
	unsigned b = vram.cpuBankOffset; // V9968: R#28 bank
	if (vram.vdp.getDisplayMode().isPlanar()) {
		// planarAddress() maps an even address 'a' to 'a / 2', an odd one
		// to '0x10000 + a / 2' (A17 is kept)
		auto inside = [&](unsigned f, unsigned l) {
			return vram.cmdWritesInside(b | f, b | l);
		};
		bool cmdWrites = ((start ^ last) & 0x20000) // (conservative)
			|| (((start + 1) / 2 <= last / 2) &&
			    inside(planarAddress(start + ((start & 1) ? 1 : 0)), planarAddress(last & ~1u)))
			|| (((start | 1) <= last) &&
			    inside(planarAddress(start | 1), planarAddress((last & 1) ? last : last - 1)));
		vram.debugReadBlock(start, output, time, cmdWrites,
		                    [b](unsigned a) { return planarAddress(a) | b; });
	} else {
		vram.debugReadBlock(start, output, time, vram.cmdWritesInside(b | start, b | last),
		                    [b](unsigned a) { return a | b; });
	}
}

void VDPVRAM::LogicalVRAMDebuggable::write(
	unsigned address, uint8_t value, EmuTime time)
{
	auto& vram = OUTER(VDPVRAM, logicalVRAMDebug);
	unsigned a = transform(address);
	vram.cpuWrite(a & 0x3FFFF, value, time); // cpuWrite() adds the bank again
}


// class PhysicalVRAMDebuggable

VDPVRAM::PhysicalVRAMDebuggable::PhysicalVRAMDebuggable(
		const VDP& vdp_, unsigned actualSize_)
	: SimpleDebuggable(vdp_.getMotherBoard(), vdp_.getName() == "VDP" ?
	                   "physical VRAM" : strCat("physical ", vdp_.getName(), " VRAM"),
	                   "VDP-screen-mode-independent view on the video RAM.",
	                   actualSize_)
{
}

uint8_t VDPVRAM::PhysicalVRAMDebuggable::read(unsigned address, EmuTime time)
{
	auto& vram = OUTER(VDPVRAM, physicalVRAMDebug);
	return vram.debugRead(address, time);
}

void VDPVRAM::PhysicalVRAMDebuggable::readBlock(unsigned start, std::span<uint8_t> output)
{
	assert(start + output.size() <= getSize());
	if (output.empty()) return;
	auto& vram = OUTER(VDPVRAM, physicalVRAMDebug);
	auto last = unsigned(start + output.size() - 1);
	// (V9968: sync when the range crosses a bank)
	bool cmdWrites = ((start ^ last) & ~0x3FFFFu) || vram.cmdWritesInside(start, last);
	vram.debugReadBlock(start, output, getMotherBoard().getCurrentTime(),
	                    cmdWrites, std::identity{});
}

void VDPVRAM::PhysicalVRAMDebuggable::write(
	unsigned address, uint8_t value, EmuTime time)
{
	auto& vram = OUTER(VDPVRAM, physicalVRAMDebug);
	if (vram.banks == 1) {
		vram.cpuWrite(address, value, time);
	} else {
		vram.physWrite(address, value, time); // V9968: 4MB, A21-A18 = bank
	}
}


// class VDPVRAM

static constexpr unsigned bufferSize(unsigned size)
{
	// Always allocate at least a buffer of 128kB, this makes the VR0/VR1
	// swapping a lot easier. Actually only in case there is also extended
	// VRAM, we need to allocate more.
	// TODO possible optimization: for TMS99x8 we could allocate 16kB, it
	//      has no VR modes.
	return std::max(0x20000u, size);
}

// V9968: 16 banks of 256kB (R#28-R#30)
static unsigned numBanks(const VDP& vdp)
{
	return vdp.isV9968() ? 16 : 1;
}

VDPVRAM::VDPVRAM(VDP& vdp_, unsigned size, EmuTime time)
	: vdp(vdp_)
	, data(*vdp_.getDeviceConfig2().getXML(), bufferSize(size) * numBanks(vdp_))
	, logicalVRAMDebug (vdp)
	, physicalVRAMDebug(vdp, size * numBanks(vdp_))
	, actualSize(size)
	, banks(numBanks(vdp_))
	, vrMode(vdp.getVRMode())
	, cmdReadWindow(data)
	, cmdWriteWindow(data)
	, nameTable(data)
	, colorTable(data)
	, patternTable(data)
	, bitmapVisibleWindow(data)
	, bitmapCacheWindow(data)
	, spriteAttribTable(data)
	, spritePatternTable(data)
{
	setSizeMask(time);

	// Whole VRAM is cacheable.
	// Because this window has no observer, any EmuTime can be passed.
	// TODO: Move this to cache registration.
	bitmapCacheWindow.setMask(bitmapMask(), ~0u << 18, EmuTime::zero());
}

void VDPVRAM::clear()
{
	// Initialise VRAM data array.
	data.clear(0); // fill with zeros (unless initialContent is specified)
	usedBanks = 1;
	for (auto b : xrange(1u, banks)) { // (non-zero with initialContent)
		auto bank = std::span{data.data() + (b << 18), actualSize};
		if (std::ranges::any_of(bank, [](uint8_t v) { return v != 0; })) {
			usedBanks |= 1u << b;
		}
	}
	if (data.size() != actualSize * banks) {
		assert(data.size() > actualSize);
		// Read from unconnected VRAM returns random data.
		// TODO reading same location multiple times does not always
		// give the same value.
		std::ranges::fill(subspan(data, actualSize), 0xFF);
	}
}

void VDPVRAM::updateDisplayMode(DisplayMode mode, bool cmdBit, EmuTime time)
{
	assert(vdp.isInsideFrame(time));
	cmdEngine->updateDisplayMode(mode, cmdBit, time);
	renderer->updateDisplayMode(mode, time);
	spriteChecker->updateDisplayMode(mode, time);
}

void VDPVRAM::updateDisplayEnabled(bool enabled, EmuTime time)
{
	assert(vdp.isInsideFrame(time));
	cmdEngine->sync(time);
	renderer->updateDisplayEnabled(enabled, time);
	spriteChecker->updateDisplayEnabled(enabled, time);
}

void VDPVRAM::updateSpritesEnabled(bool enabled, EmuTime time)
{
	assert(vdp.isInsideFrame(time));
	cmdEngine->sync(time);
	renderer->updateSpritesEnabled(enabled, time);
	spriteChecker->updateSpritesEnabled(enabled, time);
}

void VDPVRAM::setSizeMask(EmuTime time)
{
	unsigned newSizeMask = (
		  vrMode
		// VR = 1: 64K address space, CAS0/1 is determined by A16
		? (std::bit_ceil(actualSize) - 1) | (1u << 16)
		// VR = 0: 16K address space, CAS0/1 is determined by A14
		: (std::min(std::bit_ceil(actualSize), 0x4000u) - 1) | (1u << 14)
		) | (1u << 17); // CASX (expansion RAM) is always relevant
	if (vdp.isV9968()) {
		// V9968: SDRAM, no VR dependent address mapping, 256kB.
		newSizeMask = 0x3FFFF;
	}

	cmdReadWindow.setSizeMask(newSizeMask, time);
	cmdWriteWindow.setSizeMask(newSizeMask, time);
	nameTable.setSizeMask(newSizeMask, time);
	colorTable.setSizeMask(newSizeMask, time);
	patternTable.setSizeMask(newSizeMask, time);
	bitmapVisibleWindow.setSizeMask(newSizeMask, time);
	bitmapCacheWindow.setSizeMask(newSizeMask, time);
	spriteAttribTable.setSizeMask(newSizeMask, time);
	spritePatternTable.setSizeMask(newSizeMask, time);

	sizeMask = newSizeMask;
}
static constexpr unsigned swapAddr(unsigned x)
{
	// translate VR0 address to corresponding VR1 address
	//  note: output bit 0 is always 1
	//        input bit 6 is taken twice
	//        only 15 bits of the input are used
	return 1 | ((x & 0x007F) << 1) | ((x & 0x7FC0) << 2);
}
void VDPVRAM::updateVRMode(bool newVRmode, EmuTime time)
{
	if (vrMode == newVRmode) {
		// The swapping below may only happen when the mode is
		// actually changed. So this test is not only an optimization.
		return;
	}
	vrMode = newVRmode;
	setSizeMask(time);

	if (vrMode) {
		// switch from VR=0 to VR=1
		for (int i = 0x7FFF; i >=0; --i) {
			std::swap(data[i], data[swapAddr(i)]);
		}
	} else {
		// switch from VR=1 to VR=0
		for (auto i : xrange(0x8000)) {
			std::swap(data[i], data[swapAddr(i)]);
		}
	}
}

void VDPVRAM::setBackgroundBank(unsigned bank, EmuTime time)
{
	assert(bank < banks);
	nameTable          .setBank(bank, time);
	colorTable         .setBank(bank, time);
	patternTable       .setBank(bank, time);
	bitmapVisibleWindow.setBank(bank, time);
	bitmapCacheWindow  .setBank(bank, time);
}

void VDPVRAM::setSpriteBank(unsigned bank, EmuTime time)
{
	assert(bank < banks);
	spriteAttribTable .setBank(bank, time);
	spritePatternTable.setBank(bank, time);
}

void VDPVRAM::setCommandBanks(unsigned src, unsigned dst, EmuTime time)
{
	assert((src < banks) && (dst < banks));
	cmdReadWindow .setBank(src, time); // also the LFMM font
	cmdWriteWindow.setBank(dst, time);
}

void VDPVRAM::setRenderer(Renderer* newRenderer, EmuTime time)
{
	renderer = newRenderer;

	bitmapVisibleWindow.resetObserver();
	// Set up bitmapVisibleWindow to full VRAM.
	// TODO: Have VDP/Renderer set the actual range.
	bitmapVisibleWindow.setMask(bitmapMask(), ~0u << 18, time);
	// TODO: If it is a good idea to send an initial sync,
	//       then call setObserver before setMask.
	bitmapVisibleWindow.setObserver(renderer);
}

void VDPVRAM::change4k8kMapping(bool mapping8k)
{
	/* Sources:
	 *  - http://www.msx.org/forumtopicl8624.html
	 *  - Charles MacDonald's sc3000h.txt (http://cgfm2.emuviews.com)
	 *
	 * Bit 7 of register #1 affects how the VDP generates addresses when
	 * accessing VRAM. Here's a table illustrating the differences:
	 *
	 * VDP address      VRAM address
	 * (Column)         4K mode     8/16K mode
	 * AD0              VA0         VA0
	 * AD1              VA1         VA1
	 * AD2              VA2         VA2
	 * AD3              VA3         VA3
	 * AD4              VA4         VA4
	 * AD5              VA5         VA5
	 * AD6              VA12        VA6
	 * AD7              Not used    Not used
	 * (Row)
	 * AD0              VA6         VA7
	 * AD1              VA7         VA8
	 * AD2              VA8         VA9
	 * AD3              VA9         VA10
	 * AD4              VA10        VA11
	 * AD5              VA11        VA12
	 * AD6              VA13        VA13
	 * AD7              Not used    Not used
	 *
	 * ADx - TMS9928 8-bit VRAM address/data bus
	 * VAx - 14-bit VRAM address that the VDP wants to access
	 *
	 * How the address is formed has to do with the physical layout of
	 * memory cells in a DRAM chip. A 4Kx1 chip has 64x64 cells, a 8Kx1 or
	 * 16Kx1 chip has 128x64 or 128x128 cells. Because the DRAM address bus
	 * is multiplexed, this means 6 bits are used for 4K DRAMs and 7 bits
	 * are used for 8K or 16K DRAMs.
	 *
	 * In 4K mode the 6 bits of the row and column are output first, with
	 * the remaining high-order bits mapped to AD6. In 8/16K mode the 7
	 * bits of the row and column are output normally. This also means that
	 * even in 4K mode, all 16K of VRAM can be accessed. The only
	 * difference is in what addresses are used to store data.
	 */
	std::array<uint8_t, 0x4000> tmp;
	if (mapping8k) {
		// from 8k/16k to 4k mapping
		for (unsigned addr8 = 0; addr8 < 0x4000; addr8 += 64) {
			unsigned addr4 =  (addr8 & 0x203F) |
			                 ((addr8 & 0x1000) >> 6) |
			                 ((addr8 & 0x0FC0) << 1);
			copy_to_range(subspan<64>(data, addr8),
			              subspan<64>(tmp, addr4));
		}
	} else {
		// from 4k to 8k/16k mapping
		for (unsigned addr4 = 0; addr4 < 0x4000; addr4 += 64) {
			unsigned addr8 =  (addr4 & 0x203F) |
			                 ((addr4 & 0x0040) << 6) |
			                 ((addr4 & 0x1F80) >> 1);
			copy_to_range(subspan<64>(data, addr4),
			              subspan<64>(tmp, addr8));
		}
	}
	copy_to_range(tmp, std::span{data});
}


template<typename Archive>
void VRAMWindow::serialize(Archive& ar, unsigned /*version*/)
{
	ar.serialize("baseAddr",  baseAddr,
	             "baseMask",  origBaseMask,
	             "indexMask", indexMask);
	if constexpr (Archive::IS_LOADER) {
		effectiveBaseMask = origBaseMask & sizeMask;
		combiMask = ~effectiveBaseMask | indexMask;
		// TODO ?  observer->updateWindow(isEnabled(), time);
	}
}

template<typename Archive>
void VDPVRAM::serialize(Archive& ar, unsigned version)
{
	if constexpr (Archive::IS_LOADER) {
		vrMode = vdp.getVRMode();
		setSizeMask(static_cast<MSXDevice&>(vdp).getCurrentTime());
	}

	// V9968 (version 2): bank 0 ("data") and the other banks that may hold
	// non-zero data; the banks that are not stored are all zero. Older
	// states only have bank 0, the other banks are cleared.
	ar.serialize_blob("data", std::span{data.data(), actualSize});
	if (banks > 1) {
		static constexpr std::array<const char*, 16> tags = {
			"data", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7",
			"bank8", "bank9", "bank10", "bank11", "bank12", "bank13", "bank14", "bank15"};
		unsigned stored = usedBanks | 1;
		if (ar.versionAtLeast(version, 2)) {
			ar.serialize("usedBanks", stored);
		} else {
			stored = 1;
		}
		for (auto b : xrange(1u, banks)) {
			auto bank = std::span{data.data() + (b << 18), actualSize};
			if (stored & (1u << b)) {
				ar.serialize_blob(tags[b], bank);
			} else if constexpr (Archive::IS_LOADER) {
				std::ranges::fill(bank, 0);
			}
		}
		if constexpr (Archive::IS_LOADER) {
			usedBanks = stored;
		}
	}
	if constexpr (Archive::IS_LOADER) {
		// The banks follow the V9968 registers R#28-R#30 (loaded before).
		if (banks > 1) {
			cpuBankOffset = (vdp.peekRegister(28, EmuTime::zero()) & 0x0F) << 18;
			uint8_t r29 = vdp.peekRegister(29, EmuTime::zero());
			uint8_t r30 = vdp.peekRegister(30, EmuTime::zero());
			for (auto* w : {&nameTable, &colorTable, &patternTable,
			                &bitmapVisibleWindow, &bitmapCacheWindow}) {
				w->setBankNoNotify(r29 & 0x0F);
			}
			spriteAttribTable .setBankNoNotify(r29 >> 4);
			spritePatternTable.setBankNoNotify(r29 >> 4);
			cmdReadWindow     .setBankNoNotify(r30 & 0x0F);
			cmdWriteWindow    .setBankNoNotify(r30 >> 4);
		}
	}
	ar.serialize("cmdReadWindow",       cmdReadWindow,
	             "cmdWriteWindow",      cmdWriteWindow,
	             "nameTable",           nameTable,
	// TODO: Find a way of changing the line below to "colorTable",
	// without breaking backwards compatibility
	             "colourTable",         colorTable,
	             "patternTable",        patternTable,
	             "bitmapVisibleWindow", bitmapVisibleWindow,
	             "bitmapCacheWindow",   bitmapCacheWindow,
	             "spriteAttribTable",   spriteAttribTable,
	             "spritePatternTable",  spritePatternTable);
}
INSTANTIATE_SERIALIZE_METHODS(VDPVRAM);

} // namespace openmsx
