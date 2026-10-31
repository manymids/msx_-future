#include "V9968SystemController.hh"

#include "serialize.hh"
#include "serialize_stl.hh"

#include <algorithm>

namespace openmsx {

// SPI clock of the cartridge: clk143m / 6 (~23.86MHz), 8 clocks per byte.
static constexpr auto SPI_BYTE = EmuDuration::nsec(336);
// Fixed overhead of a controller command (sequencer, chip select).
static constexpr auto CMD_OVERHEAD = EmuDuration::usec(1);
// Typical times of the flash (W25Q64 class, 64Mbit).
static constexpr auto T_BYTE_PROGRAM = EmuDuration::usec(30);
static constexpr auto T_PAGE_PROGRAM = EmuDuration::usec(400);
static constexpr auto T_BLOCK_ERASE  = EmuDuration::msec(150);
static constexpr auto T_CHIP_ERASE   = EmuDuration::sec(20);

// Config ROM commands (port #46)
static constexpr uint8_t CMD_READ        = 0x00;
static constexpr uint8_t CMD_WRITE       = 0x01;
static constexpr uint8_t CMD_SECTOR_ERASE = 0x02;
static constexpr uint8_t CMD_CHIP_ERASE  = 0x03;
static constexpr uint8_t CMD_READ_STATUS = 0x04;
static constexpr uint8_t CMD_PAGE_WRITE  = 0x05;
static constexpr uint8_t CMD_PAGE_READ   = 0x06;

V9968SystemController::V9968SystemController(DeviceConfig& config)
	: MSXDevice(config)
	, MSXSwitchedDevice(getMotherBoard(), SWITCH_ID)
	, flash(getName() + " Config ROM", "V9968 Cartridge Config ROM (SPI flash)",
	        FLASH_SIZE, config, nullptr, &flashLoaded)
{
	if (!flashLoaded) {
		flash.memset(0, 0xFF, FLASH_SIZE); // erased flash
	}
	buffer.fill(0xFF); // uninitialized in the real hardware
	reset(EmuTime::dummy());
}

void V9968SystemController::reset(EmuTime /*time*/)
{
	devSel = false;
	funcRom = false;
	address = 0;
	data = 0;
	bufferIndex = 0;
	length = 0;
	pageError = false;
	controllerReady = EmuTime::zero();
	// Note: a flash program/erase in progress continues (flashReady).
}

void V9968SystemController::switchedDeselect()
{
	// Port #40 written with another ID: the controller is disabled, and
	// with it the device and function selection (RTL: ff_devsel and
	// ff_func_rom are cleared while the controller is not enabled).
	devSel = false;
	funcRom = false;
}

uint8_t V9968SystemController::readSwitchedIO(uint16_t port, EmuTime time)
{
	uint8_t result = peekSwitchedIO(port, time);
	if (((port & 0x0F) == 0x08) && romSelected() && !controllerBusy(time)) {
		++bufferIndex; // reading #48 advances the buffer index
	}
	return result;
}

uint8_t V9968SystemController::peekSwitchedIO(uint16_t port, EmuTime time) const
{
	// While a command is being executed the controller does not respond.
	if (controllerBusy(time)) return 0xFF;
	bool rom = romSelected();
	switch (port & 0x0F) {
	case 0x0: return uint8_t(~SWITCH_ID);                    // #7F
	case 0x1: return devSel ? uint8_t(~DEVICE_ID) : 0xFF;    // #FE
	case 0x2: return (devSel && funcRom) ? uint8_t(~FUNCTION_ROM) : 0xFF;
	case 0x3: return rom ? uint8_t(address >>  0) : 0xFF;
	case 0x4: return rom ? uint8_t(address >>  8) : 0xFF;
	case 0x5: return rom ? uint8_t(address >> 16) : 0xFF;
	case 0x6: return 0xFF;                                   // command: reads #FF
	case 0x7: return rom ? data : 0xFF;
	case 0x8: return rom ? buffer[bufferIndex] : 0xFF;
	case 0x9: return rom ? length : 0xFF;
	case 0xA: return rom ? bufferIndex : 0xFF;
	case 0xE: return rom ? uint8_t(pageError ? 0x01 : 0x00) : 0xFF;
	case 0xF: return rom ? 0xA1 : 0xFF;                      // page transfer capability
	default:  return 0xFF;                                   // #4B-#4D reserved
	}
}

void V9968SystemController::writeSwitchedIO(uint16_t port, uint8_t value, EmuTime time)
{
	// Accesses while a command is being executed are ignored (and not
	// executed later).
	if (controllerBusy(time)) return;
	switch (port & 0x0F) {
	case 0x1:
		devSel = (value == DEVICE_ID);
		if (!devSel) funcRom = false;
		break;
	case 0x2:
		if (devSel) funcRom = (value == FUNCTION_ROM);
		break;
	default:
		if (!romSelected()) break;
		switch (port & 0x0F) {
		case 0x3: address = (address & 0xFFFF00) | (value <<  0); break;
		case 0x4: address = (address & 0xFF00FF) | (value <<  8); break;
		case 0x5: address = (address & 0x00FFFF) | (value << 16); break;
		case 0x6: executeCommand(value, time); break;
		case 0x7: data = value; break;
		case 0x8: buffer[bufferIndex++] = value; break;
		case 0x9: length = value; break;
		case 0xA: bufferIndex = value; break;
		default: break; // reserved / read-only
		}
	}
}

void V9968SystemController::spiTransfer(unsigned spiBytes, EmuTime time)
{
	controllerReady = time + CMD_OVERHEAD + SPI_BYTE * spiBytes;
}

void V9968SystemController::program(unsigned addr, uint8_t value)
{
	// Programming can only change bits from 1 to 0.
	addr &= FLASH_SIZE - 1;
	uint8_t old = flash[addr];
	if ((old & value) != old) flash.write(addr, old & value);
}

void V9968SystemController::executeCommand(uint8_t cmd, EmuTime time)
{
	if (cmd > CMD_PAGE_READ) return; // reserved commands are ignored

	unsigned addr = address & (FLASH_SIZE - 1);
	bool busy = flashBusy(time); // a busy flash ignores new commands
	switch (cmd) {
	case CMD_READ: // Read (03h) one byte -> #47
		data = busy ? 0xFF : flash[addr];
		spiTransfer(4 + 1, time);
		break;
	case CMD_WRITE: // WREN + Page Program (02h) of one byte (#47)
		if (!busy) {
			program(addr, data);
			flashReady = time + T_BYTE_PROGRAM;
		}
		spiTransfer(1 + 4 + 1, time);
		break;
	case CMD_SECTOR_ERASE: // WREN + 64kB Block Erase (D8h)
		if (!busy) {
			flash.memset(addr & ~0xFFFFu, 0xFF, 0x10000);
			flashReady = time + T_BLOCK_ERASE;
		}
		spiTransfer(1 + 4, time);
		break;
	case CMD_CHIP_ERASE: // WREN + Chip Erase (60h); also erases the FPGA configuration
		if (!busy) {
			flash.memset(0, 0xFF, FLASH_SIZE);
			flashReady = time + T_CHIP_ERASE;
		}
		spiTransfer(1 + 1, time);
		break;
	case CMD_READ_STATUS: // Read Status Register-1 (05h) -> #47, bit0 = BUSY, bit1 = WEL
		data = busy ? 0x03 : 0x00;
		spiTransfer(1 + 1, time);
		break;
	case CMD_PAGE_WRITE:
	case CMD_PAGE_READ: {
		// The transfer must stay inside one 256 byte flash page:
		// otherwise the flash is not accessed and #4E reads 01h.
		unsigned n = unsigned(length) + 1;
		pageError = ((addr & 0xFF) + length) > 0xFF;
		if (pageError) break;
		if (cmd == CMD_PAGE_WRITE) {
			// WREN + one Page Program (02h) of buffer[0..n)
			if (!busy) {
				for (unsigned i = 0; i < n; ++i) program(addr + i, buffer[i]);
				flashReady = time + T_PAGE_PROGRAM;
			}
			spiTransfer(1 + 4 + n, time);
		} else {
			// one Fast Read (0Bh) into buffer[0..n), #47 is not changed
			for (unsigned i = 0; i < n; ++i) {
				buffer[i] = busy ? 0xFF : flash[addr + i];
			}
			spiTransfer(5 + n, time);
		}
		break;
	}
	}
}

template<typename Archive>
void V9968SystemController::serialize(Archive& ar, unsigned /*version*/)
{
	ar.template serializeBase<MSXDevice>(*this);
	ar.serialize("flash",           flash,
	             "buffer",          buffer,
	             "controllerReady", controllerReady,
	             "flashReady",      flashReady,
	             "address",         address,
	             "data",            data,
	             "bufferIndex",     bufferIndex,
	             "length",          length,
	             "pageError",       pageError,
	             "devSel",          devSel,
	             "funcRom",         funcRom);
}
INSTANTIATE_SERIALIZE_METHODS(V9968SystemController);
REGISTER_MSXDEVICE(V9968SystemController, "V9968SystemController");

} // namespace openmsx
