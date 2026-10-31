// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Alex Moncks
// Engine timing: rewritten for this tree, following the hand-over model of
// Hesoten's blueMSX+ port (experimental/v9968-geo3d-v2.0).
//
// Geo3D: the geo3d 3D coprocessor of the V9968 Cartridge as an openMSX
// device. Two I/O ports: base+5 (index write / status read) and base+7
// (data).
//
// Timing: Geo3DCore stamps every command of a RUN with the engine clock
// (42.95MHz, "ec") at which the RTL's producer has it ready, checked against
// the RTL (geo3d_engine.v, tb_engine.v +ec) to be off by one constant on
// every command. This device plays those clocks on the emulated time line:
//  - a command enters the one-entry holding register when the producer has
//    it ready, but not before the previous one has been written out;
//  - it is written to the VDP command registers one register per engine
//    clock (R#46, which starts it, last), once the VDP's previous command
//    has finished (CE = 0);
//  - RUN busy (status bit 0) clears when the producer reaches R_DRAIN, and
//    not before the last command has finished.

#ifndef GEO3D_HH
#define GEO3D_HH

#include "Geo3DCore.hh"
#include "MSXDevice.hh"
#include "Schedulable.hh"

#include "EmuTime.hh"

#include <optional>
#include <string>

namespace openmsx {

class VDP;

class Geo3D final : public MSXDevice, public Schedulable
{
public:
	explicit Geo3D(const DeviceConfig& config);

	void init() override;
	void reset(EmuTime time) override;
	[[nodiscard]] uint8_t readIO(uint16_t port, EmuTime time) override;
	[[nodiscard]] uint8_t peekIO(uint16_t port, EmuTime time) const override;
	void writeIO(uint16_t port, uint8_t value, EmuTime time) override;

	template<typename Archive>
	void serialize(Archive& ar, unsigned version);

private:
	// Schedulable
	void executeUntil(EmuTime time) override;

	enum class Phase : uint8_t {
		IDLE,     // no RUN
		START,    // RUN written, nothing handed over yet
		WAIT_CE,  // waiting for the VDP to finish its command
		LAND,     // the next command lands (R#46 written) at 'due'
		DRAIN,    // RUN busy clears at 'due'
	};

	/** Plays the RUN up to 'time', then schedules what comes next. */
	void pump(EmuTime time);
	void plan();
	void issue(EmuTime time);
	[[nodiscard]] EmuTime pendingReady(uint32_t readyEc) const;
	[[nodiscard]] std::optional<EmuTime> producerEnd() const;
	[[nodiscard]] bool vdpBusy(EmuTime time) const;
	/** The engine clock since RUN and the producer's end, for the status. */
	void statusClock(EmuTime time, uint32_t& ec, uint32_t& edgeEnd) const;

	Geo3DCore core;
	std::string vdpName;
	VDP* vdp = nullptr;

	Phase phase = Phase::IDLE;
	EmuTime runTime   = EmuTime::zero(); // when RUN was written
	EmuTime ready     = EmuTime::zero(); // P: last command entered the holding register
	EmuTime issueEnd  = EmuTime::zero(); // E: its last register was written
	EmuTime ceFall    = EmuTime::zero(); // the VDP finished the command before
	EmuTime nextReady = EmuTime::zero(); // P and E of the command due to land
	EmuTime nextEnd   = EmuTime::zero();
	EmuTime due       = EmuTime::zero(); // when it lands / RUN busy clears
	uint32_t lastReady = 0;              // producer clock (ec) of the last one written
	unsigned issued = 0;                 // commands of this RUN written so far
	bool ceKnown = false;                // 'ceFall' is valid
};
SERIALIZE_CLASS_VERSION(Geo3D, 2);

} // namespace openmsx

#endif
