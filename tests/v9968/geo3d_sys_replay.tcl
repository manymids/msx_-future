# Replays a geo3d "system" traffic file (the format of tb_system.v in
# alexmoncks/V9968_Cartridge geo3d/sim) into the running V9968 + Geo3D
# machine and dumps the VRAM pages in the same hex format, so the result
# can be compared with HRA!'s vdp_command.v + geo3d RTL simulation.
#   W <sel> <hex>  write to geo3d (sel 0 = #9D index, 1 = #9F data)
#   R              wait until geo3d RUN busy is 0
#   V <reg> <hex>  Z80 write to VDP command register R#reg
#   C              wait until the VDP command engine is idle (CE = 0)
#   X <addr> <hex> preset a VRAM byte
#   D <y>          dump 212 lines of 128 bytes from line y
#   F <n>          frame marker
# Environment: G3_STIM (input), G3_OUT (output hex file),
#   G3_HS=1 sets R#20 HS (high-speed commands, as in tb_system.v)
source [file join [file dirname [info script]] lib.tcl]

proc vdpw {r v} { out 0x99 $v; out 0x99 [expr {0x80 | $r}] }

set ::fin [open $::env(G3_STIM) r]
set ::fout [open $::env(G3_OUT) w]
set ::nd 0

proc run {} {
	while {[gets $::fin line] >= 0} {
		set f [split [string trim $line]]
		switch -- [lindex $f 0] {
			W { out [expr {[lindex $f 1] ? 0x9F : 0x9D}] [expr {"0x[lindex $f 2]"}] }
			V { vdpw [lindex $f 1] [expr {"0x[lindex $f 2]"}] }
			X { debug write VRAM [expr {"0x[lindex $f 1]"}] [expr {"0x[lindex $f 2]"}] }
			D {
				set y [lindex $f 1]
				binary scan [debug read_block VRAM [expr {$y * 128}] [expr {212 * 128}]] H* hex
				foreach {a b} [split $hex ""] { puts $::fout "$a$b" }
				incr ::nd
			}
			R { set ::runStart [machine_info time]; wait_geo; return }
			C { wait_ce; return }
			default {}
		}
	}
	close $::fout
	puts stderr [format "replayed: %d pages, longest RUN %.0f us (+-10us polling)" $::nd $::maxRun]
	exit
}
proc wait_geo {} {
	if {[debug read ioports 0x9D] & 1} {
		after time 0.00001 wait_geo
	} else {
		set d [expr {([machine_info time] - $::runStart) * 1e6}]
		if {$d > $::maxRun} { set ::maxRun $d }
		after time 0.00001 run
	}
}
set ::maxRun 0
proc wait_ce {} {
	if {[debug read {VDP status regs} 2] & 1} { after time 0.00005 wait_ce } else { after time 0.00001 run }
}

set throttle off
after time 1 {
	extmode                                   ;# LRMM needs extended mode
	debug write_block VRAM 0 [string repeat "\0" 0x40000] ;# the RTL bench starts with zeroed VRAM
	vdpw 0 0x06; vdpw 1 0x40; vdpw 8 0x08; vdpw 9 0x80; vdpw 2 0x1F  ;# SCREEN 5
	if {[info exists ::env(G3_HS)] && $::env(G3_HS)} { vdpw 20 0x01 }
	after time 0.05 run
}
