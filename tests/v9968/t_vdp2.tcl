# openmsx-args: -machine C-BIOS_MSX2+ -ext HRA_V9968 -ext geo3d88
# The V9968 Cartridge as a second VDP (extension HRA_V9968, ports #88-#8C,
# named "V9968") next to the machine's own V9958, plus geo3d on #8D/#8F.
source [file join [file dirname [info script]] lib.tcl]
proc out2 {p v} { debug write ioports [expr {0x88 + $p}] [expr {$v & 0xFF}] }
proc vreg2 {r v} { out2 1 $v; out2 1 [expr {0x80 | $r}] }
proc sreg2 {s} { debug read {V9968 status regs} $s }
proc reg2 {r} { debug read {V9968 regs} $r }
proc in2_4 {} { debug read ioports 0x8C }
proc vaddr2 {a} {
	vreg2 14 [expr {($a >> 14) & 0x0F}]
	out2 1 [expr {$a & 0xFF}]
	out2 1 [expr {(($a >> 8) & 0x3F) | 0x40}]
}
proc g3 {idx words} {
	out 0x8D $idx
	foreach w $words { out 0x8F [expr {$w & 0xFF}]; out 0x8F [expr {($w >> 8) & 0xFF}] }
}

set throttle off
after time 3 {
	check "two VDPs: internal VDP regs exist" [expr {[lsearch [debug list] {VDP regs}] >= 0}] 1
	check "two VDPs: V9968 regs exist" [expr {[lsearch [debug list] {V9968 regs}] >= 0}] 1
	if {[no_gpu]} {
		puts stderr "SKIP video sources (renderer none)"
	} else {
		check "video sources MSX and V9968" [expr {[lindex [openmsx_info setting videosource] 2] eq "MSX V9968"}] 1
	}
	check "#8C: extended registers locked at reset" [expr {[in2_4] & 0x80}] 0x80
	out2 4 0x00
	check "#8C: unlocked" [expr {[in2_4] & 0x80}] 0
	vreg2 21 0x00
	check "V9968 S#1 ID: extended mode" [expr {[sreg2 1] & 0x3E}] 0x06
	check "internal VDP S#1 ID: V9958" [expr {[sreg 1] & 0x3E}] 0x04
	# SCREEN 5 on the V9968, display on, backdrop = palette 1
	vreg2 0 0x06; vreg2 1 0x40; vreg2 8 0x08; vreg2 9 0x80; vreg2 2 0x1F; vreg2 7 0x01
	# palette 1 = red, 2 = green; 16 bytes of color 2 at (0,0)
	vreg2 16 1; out2 2 0x70; out2 2 0x00; out2 2 0x00; out2 2 0x07
	vaddr2 0
	for {set i 0} {$i < 16} {incr i} { out2 0 0x22 }
	check "VRAM write through #88" [debug read {V9968 VRAM} 15] 0x22
	check "internal VRAM untouched" [debug read VRAM 15] 0x00
	set ::r36 [debug read {VDP regs} 36]
	after time 0.05 step2
}
proc step2 {} {
	# HMMV above 128kB (DY = 1100) on the V9968
	foreach {r v} {36 0 37 0 38 0x4C 39 0x04 40 8 41 0 42 2 43 0 44 0xAB 45 0} { vreg2 $r $v }
	vreg2 46 0xC0
	after time 0.01 {
		check "V9968 HMMV DY=1100" [debug read {physical V9968 VRAM} [expr {1100*128}]] 0xAB
		check "V9968 #8C CI after the command" [expr {[in2_4] & 0x04}] 0x04
		check "internal VDP: command registers untouched" [debug read {VDP regs} 36] $::r36
		# geo3d drives the V9968's command engine (one edge -> LINE)
		g3 0x00 {16384 0 0 0 16384 0 0 0 16384 0 0 256 256 128 106 16 256 212}
		out 0x8D 0x40; out 0x8F 0; out 0x8F 0
		out 0x8D 0x50
		foreach w {-50 -30 0 60 40 0} { out 0x8F [expr {$w & 0xFF}]; out 0x8F [expr {($w >> 8) & 0xFF}] }
		out 0x8D 0x51; out 0x8F 0; out 0x8F 1
		out 0x8D 0x42; out 0x8F 2; out 0x8F 1; out 0x8F 0x0F
		out 0x8D 0x48; out 0x8F 0x01
		after time 0.002 {
			check "geo3d #8D RUN finished" [expr {[debug read ioports 0x8D] & 1}] 0
			check "geo3d LINE on the V9968: R#36" [reg2 36] 78
			check "geo3d LINE on the V9968: R#38" [reg2 38] 66
			check "internal VDP untouched by geo3d" [debug read {VDP regs} 36] $::r36
			set ::throttle on ;# (frames are skipped while not throttling)
			if {![no_gpu]} { set ::videosource V9968 }
			after time 0.3 {
				shot vdp2_v9968
				if {![no_gpu]} { set ::videosource MSX }
				after time 0.3 {
					shot vdp2_msx
					puts stderr "FAILS $::fails"
					exit
				}
			}
		}
	}
}
