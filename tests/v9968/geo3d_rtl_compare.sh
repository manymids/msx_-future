#!/bin/sh
# End-to-end check of the V9968 + Geo3D emulation against the RTL.
#
# 1. The Geo3D core (openMSX/src/video/Geo3DCore.cc) against the geo3d
#    reference model: the command logs of random edge / face / texture
#    scenes and the v2.0 scenes must be identical.
# 2. The official RTL (HRA!'s geo3d_engine.v) against the same logs, and
#    the engine clock of every command and RUN end of the core against the
#    RTL's (tb_engine.v +ec): the difference must be one constant (-4, the
#    point each one starts counting from).
# 3. The GEO3D textured demo (real Z80 program): its traffic is run
#    through HRA!'s unmodified vdp_command.v + the geo3d RTL (iverilog,
#    geo3d/sim/tb_system.v) and through this openMSX; the 131 VRAM pages
#    must be identical byte for byte.
#
# Needs: git, python3 (Pillow not needed), g++, iverilog, z80asm (GNU),
#        pip package 'z80', xvfb-run (when there is no display).
# Takes about an hour (the RTL simulation of step 3).
#
# Usage: geo3d_rtl_compare.sh <work dir>
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OMSX=$(cd "$HERE/../../openMSX" && pwd)
W=${1:?usage: $0 <work dir>}
mkdir -p "$W" && cd "$W"

[ -d V9968_Cartridge ] || git clone -q --depth 1 https://github.com/hra1129/V9968_Cartridge.git
[ -d alex ] || git clone -q --depth 1 -b geo3d-v2.0 https://github.com/alexmoncks/V9968_Cartridge.git alex
V=$W/V9968_Cartridge/fpga/V9968_Cartridge_TangNano20K/src
SIM=$W/alex/geo3d/sim

echo "== 1/2. Geo3D core and RTL against the reference model"
g++ -std=c++23 -O2 -I"$OMSX/src/video" "$OMSX/tools/geo3d_replay.cc" \
    "$OMSX/src/video/Geo3DCore.cc" -o geo3d_replay
cd "$SIM"
python3 gen_scenes.py 24 > /dev/null
python3 gen_face_scenes.py 16 > /dev/null
python3 gen_tex_scenes.py > /dev/null
python3 gen_v2_scenes.py > /dev/null
iverilog -g2005 -o tbe.vvp tb_engine.v "$V/geo3d/geo3d_engine.v" "$V/geo3d/geo3d_core.v"
mkdir -p "$W/shim"
printf '#include "Geo3DCore.hh"\nusing openmsx::Geo3DCore;\n' > "$W/shim/Geo3DCore.h"
g++ -std=c++23 -O2 -I"$W/shim" -I"$OMSX/src/video" blue_replay.cc \
    "$OMSX/src/video/Geo3DCore.cc" -o "$W/clock_replay"
for t in scenes face tex v2; do
	"$W/geo3d_replay" ${t}_stim.txt ${t}_core.txt > /dev/null
	vvp -n tbe.vvp +stim=${t}_stim.txt +got=${t}_rtl.txt +ec=${t}_ec_rtl.txt > /dev/null
	cmp ${t}_expect.txt ${t}_core.txt && cmp ${t}_expect.txt ${t}_rtl.txt
	echo "PASS $t: reference model == Geo3D core == RTL ($(wc -l < ${t}_expect.txt) lines)"
	"$W/clock_replay" ${t}_stim.txt ${t}_clk.txt ${t}_ec_core.txt > /dev/null
	python3 check_ec.py ${t}_ec_rtl.txt ${t}_ec_core.txt
done

echo "== 3. textured demo: openMSX VRAM == vdp_command.v + geo3d RTL VRAM"
cd ../z80
python3 gen_tex_tables.py > /dev/null
z80asm -o GEO3DT.COM geo3d_tex_demo.asm
python3 run_demo_z80.py 130 GEO3DT.COM ../sim/texdemo_stim.txt ../sim/texdemo_sys.txt > /dev/null
cd ../sim
iverilog -g2012 -o tbs.vvp tb_system.v "$V/geo3d/geo3d_bus.v" "$V/geo3d/geo3d_engine.v" \
    "$V/geo3d/geo3d_core.v" "$V/v9968/vdp_command.v" "$V/v9968/vdp_command_cache.v"
vvp -n tbs.vvp +stim=texdemo_sys.txt +frames=texdemo_rtl.hex | grep Sistema

python3 -c "
rom = bytearray(16384); rom[0:4] = b'AB\x10\x40'; rom[0x10:0x13] = bytes([0xF3, 0x18, 0xFE])
open('$W/idle.rom', 'wb').write(rom)"
OPENMSX=$(ls -t "$OMSX"/derived/*/bin/openmsx | head -1)
RUN=""
[ -z "$DISPLAY" ] && RUN="xvfb-run -a"
G3_HS=1 G3_STIM=$SIM/texdemo_sys.txt G3_OUT=$SIM/texdemo_emu.hex \
	$RUN "$OPENMSX" -machine C-BIOS_MSX2++_V9968 -cart "$W/idle.rom" \
	-script "$HERE/geo3d_sys_replay.tcl" 2>&1 | grep replayed
cmp texdemo_rtl.hex texdemo_emu.hex
echo "PASS textured demo: $(( $(wc -l < texdemo_rtl.hex) / 27136 )) VRAM pages identical"
