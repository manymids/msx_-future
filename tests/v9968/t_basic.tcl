source [file join [file dirname [info script]] lib.tcl]
set throttle off
after time 2 {
	# --- port #4 and lock
	check "port4 locked at reset" [expr {[in4] & 0x80}] 0x80
	check "R#21 reset value" [vdpreg 21] 0x3B
	check "S#1 ID compatible" [expr {[sreg 1] & 0x3E}] 0x04
	vreg 21 0x00
	check "R#21 write ignored while locked" [vdpreg 21] 0x3B
	vreg 20 0xFF
	check "R#20 write ignored while locked" [vdpreg 20] 0x00
	unlock
	check "port4 unlocked" [expr {[in4] & 0x80}] 0x00
	vreg 21 0x00
	check "R#21 V58=0" [vdpreg 21] 0x3A
	check "S#1 ID extended" [expr {[sreg 1] & 0x3E}] 0x06
	vreg 21 0xFF
	check "R#21 back to compatible (fixed bits)" [vdpreg 21] 0x3B
	vreg 2 0xFF
	check "R#2 A17 masked in compatible mode" [vdpreg 2] 0x7F
	vreg 21 0x00
	vreg 2 0xFF
	check "R#2 A17 in extended mode" [vdpreg 2] 0xFF
	vreg 21 0x01
	check "R#21=1 clears A17 of R#2" [vdpreg 2] 0x7F
	vreg 21 0x00
	# --- 256kB VRAM: CPU write at 0x2xxxx in extended mode (G7, planar)
	vreg 0 0x0E; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80
	after time 0.05 step2
}
proc step2 {} {
	vfill 0x20000 4 0x5A
	check "planar write A17: even byte" [phys 0x20000] 0x5A
	check "planar write A17: odd byte"  [phys 0x30000] 0x5A
	# --- extended palette (EPAL): 3 bytes R,G,B (5 bit), 8-bit pointer
	vreg 20 0x10
	vreg 16 0x80
	out 0x9A 31; out 0x9A 0; out 0x9A 15
	check "EPAL palette pointer auto-increment" [vdpreg 16] 0x81
	# show page 2 (0x20000) of G7 with EPAL: pixel 0x80 -> entry 0x80
	vreg 2 0x5F
	vfill 0x20000 [expr {256*8}] 0x80
	vreg 7 0x80
	set ::throttle on
	after time 0.5 {
		puts stderr "phys20000=[phys 0x20000] phys30000=[phys 0x30000] phys00000=[phys 0] log20000=[debug read VRAM 0x20000]"
		puts stderr "regs: [lmap r {0 1 2 7 8 9 14 16 20 21 25} {format %d=%02x $r [vdpreg $r]}]"
		screenshot -raw -prefix x $::env(SHOTDIR)/basic_epal.png
		puts stderr "FAILS $::fails"
		exit
	}
}
