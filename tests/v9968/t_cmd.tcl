source [file join [file dirname [info script]] lib.tcl]
# command register helpers
proc cregs {regs} { foreach {r v} $regs { vreg $r $v } }
proc vlog {a} { debug read VRAM $a }

set throttle off
after time 2 {
	extmode
	# SCREEN 5 (Graphic 4), display on
	vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
	after time 0.05 step_g4
}
proc step_g4 {} {
	# --- HMMV with DY > 1023 (256kB, extended mode): DY=1100
	cregs {36 0 37 0 38 0x4C 39 0x04 40 8 41 0 42 2 43 0 44 0xAB 45 0}
	vreg 46 0xC0
	after time 0.01 {
		check "HMMV DY=1100 byte 0" [phys [expr {1100*128}]] 0xAB
		check "HMMV DY=1101 byte 3" [phys [expr {1101*128+3}]] 0xAB
		check "HMMV DY=1100 byte 4 untouched" [phys [expr {1100*128+4}]] 0x00
		check "S#2 CE=0 after HMMV" [expr {[sreg 2] & 1}] 0
		check "port4 CI set after command" [expr {[in4] & 0x04}] 0x04
		out 0x9C 0x04
		check "port4 CI cleared by writing 1" [expr {[in4] & 0x04}] 0x00
		step_lfmc
	}
}
proc step_lfmc {} {
	# --- LFMC: fg=15 (R#44 at start), bg=4 (R#12), 8x2 dots at (10,10)
	vreg 12 0x04
	cregs {36 10 37 0 38 10 39 0 40 8 41 0 42 2 43 0 44 15 45 0}
	vreg 46 0x20
	check "LFMC TR=1 after start" [expr {[sreg 2] & 0x80}] 0x80
	vreg 44 0xF0
	vreg 44 0x0F
	after time 0.01 {
		check "LFMC line10 x10-11" [vlog [expr {10*128+5}]] 0xFF
		check "LFMC line10 x12-13" [vlog [expr {10*128+6}]] 0xFF
		check "LFMC line10 x14-15" [vlog [expr {10*128+7}]] 0x44
		check "LFMC line11 x10-11" [vlog [expr {11*128+5}]] 0x44
		check "LFMC line11 x16-17" [vlog [expr {11*128+8}]] 0xFF
		check "LFMC done" [expr {[sreg 2] & 1}] 0
		step_lfmc_compat
	}
}
proc step_lfmc_compat {} {
	# --- new commands act as STOP in compatible mode
	vreg 21 0x01
	set ::before [vlog [expr {40*128+20}]]
	cregs {36 40 37 0 38 40 39 0 40 8 41 0 42 1 43 0 44 15 45 0}
	vreg 46 0x20
	vreg 44 0xFF
	after time 0.01 {
		check "LFMC ignored in compatible mode" [vlog [expr {40*128+20}]] $::before
		vreg 21 0x00
		step_g7
	}
}
proc step_g7 {} {
	# SCREEN 8 (Graphic 7, interleaved VRAM)
	vreg 0 0x0E
	after time 0.05 {
		# --- FG4: LMMV in Graphic 4 format while the display is G7
		# (3,0) -> G4 address 1 (low nibble) -> interleaved: phys 0x10000
		cregs {36 3 37 0 38 0 39 0 40 1 41 0 42 1 43 0 44 0x05 45 0x80}
		vreg 46 0x80
		after time 0.01 {
			check "FG4 LMMV in G7 (interleaved)" [expr {[phys 0x10000] & 0x0F}] 0x05
			# --- PSET in G7 at (5,3) -> logical 3*256+5 (odd -> phys 0x10000 + 0x182)
			cregs {36 5 37 0 38 3 39 0 44 0x77 45 0}
			vreg 46 0x50
			after time 0.01 {
				check "PSET G7" [vlog [expr {3*256+5}]] 0x77
				check "PSET G7 phys" [phys [expr {0x10000 + (3*256+5)/2}]] 0x77
				puts stderr "FAILS $::fails"
				exit
			}
		}
	}
}
