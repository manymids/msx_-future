#!/bin/sh
# Compares the emulator's V9968 WAIT model (openMSX/src/video/V9968WaitModel.hh)
# with HRA!'s unmodified RTL, access by access: tb_cpu_wait.v (msx_slot.v +
# vdp_cpu_interface.v + vdp_command_cache.v + vdp_vram_interface.v) against
# wait_model_replay.cc, for several gaps between accesses, with and without
# the display using access timing A. Every access must take the same number
# of clocks.
#
# Needs: iverilog, g++.
# Usage: wait_rtl_compare.sh <V9968_Cartridge checkout> [work dir]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OMSX=$(cd "$HERE/../../../openMSX" && pwd)
V=${1:?usage: $0 <V9968_Cartridge checkout> [work dir]}/fpga/V9968_Cartridge_TangNano20K/src
W=${2:-$(mktemp -d)}
mkdir -p "$W"
iverilog -g2012 -o "$W/tb.vvp" "$HERE/tb_cpu_wait.v" "$V/msx_slot/msx_slot.v" \
    "$V/v9968/vdp_cpu_interface.v" "$V/v9968/vdp_command_cache.v" \
    "$V/v9968/vdp_vram_interface.v"
g++ -std=c++20 -O1 -I "$OMSX/src/video" "$HERE/wait_model_replay.cc" -o "$W/replay"
fail=0
for gap in 2 3 4 5 6 7 8 10 13 20; do
    for disp in 0 1; do
        vvp -n "$W/tb.vvp" +gap=$gap +display=$disp | grep '^ACC' > "$W/rtl.txt"
        "$W/replay" $gap $disp > "$W/model.txt"
        n=$(wc -l < "$W/rtl.txt")
        if cmp -s "$W/rtl.txt" "$W/model.txt"; then
            echo "PASS gap=$gap display=$disp: $n accesses identical"
        else
            echo "FAIL gap=$gap display=$disp:"
            diff "$W/rtl.txt" "$W/model.txt" | head -10
            fail=1
        fi
    done
done
exit $fail
