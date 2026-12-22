// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Alex Moncks
// Engine timing: rewritten for this tree, following the hand-over model of
// Hesoten's blueMSX+ port (experimental/v9968-geo3d-v2.0). See Geo3D.hh.

#include "Geo3D.hh"

#include "MSXException.hh"
#include "MSXMotherBoard.hh"
#include "VDP.hh"
#include "VDPCmdEngine.hh"
#include "serialize.hh"
#include "serialize_stl.hh"

#include <algorithm>

namespace openmsx {

// geo3d engine clock: 42.95MHz (twice the VDP clock).
using ECClock = Clock<VDP::TICKS_PER_SECOND * 2>;
// Half an engine clock, for the 1.5 ec after the last CE fall.
using HalfECClock = Clock<VDP::TICKS_PER_SECOND * 4>;
static EmuDuration ec(uint32_t n) { return ECClock::duration(n); }

// How often a busy VDP is checked (16 VDP clocks, ~0.75us). The exact end
// of the VDP command is taken from the command engine, so this only limits
// how late the hand-over can be noticed, not its emulated time.
static constexpr auto POLL = EmuDuration::nsec(745);

static EmuTime later(EmuTime a, EmuTime b) { return std::max(a, b); }

Geo3D::Geo3D(const DeviceConfig& config)
	: MSXDevice(config)
	, Schedulable(getMotherBoard().getScheduler())
	, vdpName(config.getChildData("vdp", "VDP"))
{
}

void Geo3D::init()
{
	MSXDevice::init();
	vdp = dynamic_cast<VDP*>(getMotherBoard().findDevice(vdpName));
	if (!vdp) {
		throw MSXException("Geo3D: no VDP named \"", vdpName, "\" in this machine.");
	}
}

void Geo3D::reset(EmuTime /*time*/)
{
	removeSyncPoint();
	core.reset();
	phase = Phase::IDLE;
	issued = 0;
	ceKnown = false;
}

// base+5 (e.g. 0x8D, 0x9D) has bit 1 clear, base+7 has it set
static bool isDataPort(uint16_t port) { return (port & 0x02) != 0; }

bool Geo3D::vdpBusy(EmuTime time) const
{
	return (vdp->getCmdEngine().peekStatus2(time) & 0x01) != 0;
}

// P of the next command: the holding register takes it once the last one
// is written, and never earlier than the producer, unstalled, gets to it.
EmuTime Geo3D::pendingReady(uint32_t readyEc) const
{
	if (issued == 0) return runTime + ec(readyEc);
	return later(ready + ec(readyEc - lastReady), issueEnd + ec(1));
}

// When the producer reaches R_DRAIN; known once at most one command is
// left for it to hand over.
std::optional<EmuTime> Geo3D::producerEnd() const
{
	uint32_t drain = core.endClock();
	switch (core.commandsLeft()) {
	case 0:
		return (issued == 0) ? runTime + ec(drain)
		                     : ready + ec(drain - lastReady);
	case 1: {
		uint32_t r = core.peekCommand().ready;
		return pendingReady(r) + ec(drain - r);
	}
	default:
		return std::nullopt;
	}
}

void Geo3D::statusClock(EmuTime time, uint32_t& ecNow, uint32_t& edgeEnd) const
{
	ecNow = (time > runTime)
	      ? uint32_t(ECClock(runTime).getTicksTill(time)) : 0;
	edgeEnd = UINT32_MAX;
	if (auto end = producerEnd()) {
		edgeEnd = (*end > runTime)
		        ? uint32_t(ECClock(runTime).getTicksTill(*end)) : 0;
	}
}

// The command due next lands one engine clock after the VDP's CE, synced
// over a clock, reads 0 (2 ec after the fall), after the producer has it
// ready and 5 ec after the previous one was written; its registers take
// one ec each.
void Geo3D::plan()
{
	if (!core.hasCommand()) {
		due = *producerEnd();
		if (issued != 0) {
			// RUN busy drops 1.5 ec after the last CE fall at the earliest.
			due = later(due, ceFall + HalfECClock::duration(3));
		}
		phase = Phase::DRAIN;
		return;
	}
	const auto& c = core.peekCommand();
	nextReady = pendingReady(c.ready);
	EmuTime start = nextReady + ec(1);
	start = later(start, ceKnown ? ceFall + ec(2) : runTime);
	if (issued != 0) start = later(start, issueEnd + ec(5));
	nextEnd = start + ec(c.size);
	due = nextEnd + ec(1);
	phase = Phase::LAND;
}

void Geo3D::issue(EmuTime time)
{
	uint32_t readyEc = core.peekCommand().ready;
	const auto& c = core.nextCommand();
	// the fill_span tag goes with the register writes (it matters for R#46)
	auto& cmdEngine = vdp->getCmdEngine();
	cmdEngine.setGeoFillSpan(c.isFillSpan());
	for (unsigned k = 0; k < c.size; ++k) {
		vdp->changeRegister(uint8_t(c.regNum(k)), c.bytes[k], time);
	}
	cmdEngine.setGeoFillSpan(false);
	++issued;
	lastReady = readyEc;
	ready = nextReady;
	issueEnd = nextEnd;
	phase = Phase::WAIT_CE;
}

void Geo3D::pump(EmuTime time)
{
	removeSyncPoint();
	while (true) {
		switch (phase) {
		case Phase::IDLE:
			return;
		case Phase::START:
			// A RUN with nothing to draw does not wait on the VDP.
			if (core.hasCommand() && vdpBusy(time)) {
				phase = Phase::WAIT_CE;
				break;
			}
			ceKnown = false;
			plan();
			break;
		case Phase::WAIT_CE:
			if (vdpBusy(time)) {
				setSyncPoint(time + POLL);
				return;
			}
			ceFall = vdp->getCmdEngine().getLastCommandEnd();
			ceKnown = true;
			plan();
			break;
		case Phase::LAND:
			if (time < due) {
				setSyncPoint(due);
				return;
			}
			issue(time);
			break;
		case Phase::DRAIN:
			if (time < due) {
				setSyncPoint(due);
				return;
			}
			core.finishRun();
			phase = Phase::IDLE;
			return;
		}
	}
}

void Geo3D::executeUntil(EmuTime time)
{
	pump(time);
}

uint8_t Geo3D::readIO(uint16_t port, EmuTime time)
{
	if (phase != Phase::IDLE) pump(time); // the state as of this very read
	uint32_t ecNow, edgeEnd;
	statusClock(time, ecNow, edgeEnd);
	return isDataPort(port) ? core.readData(ecNow, edgeEnd)
	                        : core.readStatus(ecNow, edgeEnd);
}

uint8_t Geo3D::peekIO(uint16_t port, EmuTime time) const
{
	uint32_t ecNow, edgeEnd;
	statusClock(time, ecNow, edgeEnd);
	return isDataPort(port) ? core.peekData(ecNow, edgeEnd)
	                        : core.readStatus(ecNow, edgeEnd);
}

void Geo3D::writeIO(uint16_t port, uint8_t value, EmuTime time)
{
	if (!isDataPort(port)) {
		core.writeIndex(value);
		return;
	}
	bool wasRunning = core.isRunning();
	core.writeData(value);
	if (!wasRunning && core.isRunning()) {
		runTime = time;
		issued = 0;
		ceKnown = false;
		phase = Phase::START;
		pump(time);
	}
}

// version 1: no engine timing (geo3d core state layout 2)
// version 2: engine timing (core state layout 4)
template<typename Archive>
void Geo3D::serialize(Archive& ar, unsigned version)
{
	ar.template serializeBase<MSXDevice>(*this);
	ar.template serializeBase<Schedulable>(*this);
	std::vector<uint8_t> state;
	if constexpr (!Archive::IS_LOADER) state = core.saveState();
	ar.serialize("core", state);
	if constexpr (Archive::IS_LOADER) {
		if (ar.versionAtLeast(version, 2)) {
			core.loadState(state, Geo3DCore::STATE_LAYOUT);
		} else {
			core.reset(); // pre-timing development states are not kept
		}
	}
	if (ar.versionAtLeast(version, 2)) {
		uint8_t ph = uint8_t(phase);
		ar.serialize("phase",     ph,
		             "runTime",   runTime,
		             "ready",     ready,
		             "issueEnd",  issueEnd,
		             "ceFall",    ceFall,
		             "nextReady", nextReady,
		             "nextEnd",   nextEnd,
		             "due",       due,
		             "lastReady", lastReady,
		             "issued",    issued,
		             "ceKnown",   ceKnown);
		phase = Phase(ph);
	} else if constexpr (Archive::IS_LOADER) {
		phase = Phase::IDLE;
		issued = 0;
		ceKnown = false;
	}
}
INSTANTIATE_SERIALIZE_METHODS(Geo3D);
REGISTER_MSXDEVICE(Geo3D, "Geo3D");

} // namespace openmsx
