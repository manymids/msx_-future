#ifndef V9968SYSTEMCONTROLLER_HH
#define V9968SYSTEMCONTROLLER_HH

#include "MSXDevice.hh"
#include "MSXSwitchedDevice.hh"
#include "SRAM.hh"

#include "EmuTime.hh"

#include <array>
#include <cstdint>

namespace openmsx {

/** System Controller of the V9968 Cartridge (I/O #40-#4F).
  *
  * Specification: doc/spec/system_controller.md and
  * fpga/.../src/system_controller/system_controller.v of
  * https://github.com/hra1129/V9968_Cartridge
  *
  * - Switched I/O device with ID #80: writing #80 to port #40 enables it,
  *   port #40 then reads #7F.
  * - #41: device select, the V9968 Cartridge is device #01 (reads #FE).
  * - #42: function select, function #01 is the Config ROM reader/writer
  *   (reads #FE).
  * - #43-#4F: Config ROM (SPI flash, 8MB) address, command, data, a 256
  *   byte page buffer, page transfer length/index/result and the page
  *   transfer capability (#A1).
  *
  * The Config ROM is persistent (like SRAM). Program/erase follow the
  * flash rules (programming can only clear bits, erase sets #FF) and
  * take time: the flash BUSY bit (status register 1 bit 0) stays set for
  * that time. While the controller itself transfers a command over SPI
  * it does not respond to I/O (no WAIT): reads return #FF, writes are
  * ignored; software polls port #40 until it reads #7F.
  */
class V9968SystemController final : public MSXDevice, public MSXSwitchedDevice
{
public:
	static constexpr uint8_t SWITCH_ID = 0x80;
	static constexpr uint8_t DEVICE_ID = 0x01;
	static constexpr uint8_t FUNCTION_ROM = 0x01;
	static constexpr unsigned FLASH_SIZE = 8 * 1024 * 1024;

	explicit V9968SystemController(DeviceConfig& config);

	// MSXDevice
	void reset(EmuTime time) override;

	// MSXSwitchedDevice
	[[nodiscard]] uint8_t readSwitchedIO(uint16_t port, EmuTime time) override;
	[[nodiscard]] uint8_t peekSwitchedIO(uint16_t port, EmuTime time) const override;
	void writeSwitchedIO(uint16_t port, uint8_t value, EmuTime time) override;
	void switchedDeselect() override;

	template<typename Archive>
	void serialize(Archive& ar, unsigned version);

private:
	[[nodiscard]] bool romSelected() const { return devSel && funcRom; }
	[[nodiscard]] bool controllerBusy(EmuTime time) const { return time < controllerReady; }
	[[nodiscard]] bool flashBusy(EmuTime time) const { return time < flashReady; }
	void executeCommand(uint8_t cmd, EmuTime time);
	void program(unsigned addr, uint8_t value);
	/** The controller is busy while it shifts 'spiBytes' bytes over SPI. */
	void spiTransfer(unsigned spiBytes, EmuTime time);

	bool flashLoaded = false; // must be declared before 'flash'
	SRAM flash;
	std::array<uint8_t, 256> buffer;
	EmuTime controllerReady = EmuTime::zero();
	EmuTime flashReady = EmuTime::zero();
	unsigned address = 0;   // 24 bits
	uint8_t data = 0;
	uint8_t bufferIndex = 0;
	uint8_t length = 0;     // transfer length - 1
	bool pageError = false;
	bool devSel = false;
	bool funcRom = false;
};

} // namespace openmsx

#endif
