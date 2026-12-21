source [file join [file dirname [info script]] lib.tcl]
# command register helpers
proc cregs {regs} { foreach {r v} $regs { vreg $r $v } }
proc vlog {a} { debug read VRAM $a }
proc creg {r} { debug read {VDP regs} $r }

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
		# end state (RTL 2026-11-22): DX = DX0+NX, DY = DY0, NY = NY0
		check "LFMC end DX = DX0+NX" [creg 36] 18
		check "LFMC end DY = DY0" [creg 38] 10
		check "LFMC end NY = NY0" [creg 42] 2
		step_lfmc_edge
	}
}
proc step_lfmc_edge {} {
	# --- LFMC cut at the X edge: DX stays DX0, DY/NY back to DY0/NY0
	cregs {36 250 37 0 38 20 39 0 40 8 41 0 42 2 43 0 44 15 45 0}
	vreg 46 0x20
	vreg 44 0xFF
	vreg 44 0xFF
	after time 0.01 {
		check "LFMC edge x254-255" [vlog [expr {20*128+127}]] 0xFF
		check "LFMC edge done" [expr {[sreg 2] & 1}] 0
		check "LFMC edge end DX = DX0" [creg 36] 250
		check "LFMC edge end DY = DY0" [creg 38] 20
		check "LFMC edge end NY = NY0" [creg 42] 2
		step_lfmm_top
	}
}
proc step_lfmm_top {} {
	# --- LFMM, DIY=1, characters cut at Y=0 (RTL 2026-11-15): the next
	# character starts at its own first font row.
	# font at 0x1000: char A = 4 x 80h, char B = 01h 02h 04h 08h
	vaddr 0x1000
	foreach b {0x80 0x80 0x80 0x80 0x01 0x02 0x04 0x08} { out 0x98 $b }
	vreg 12 0x00
	cregs {32 0x00 33 0x10 34 0x00 36 64 37 0 38 1 39 0 40 2 41 0 42 4 43 0 44 15 45 0x08}
	vreg 46 0x10
	after time 0.01 {
		check "LFMM top: char A row0 at (64,1)" [vlog [expr {1*128+32}]] 0xF0
		check "LFMM top: char B row0 at (79,1)" [vlog [expr {1*128+39}]] 0x0F
		check "LFMM top: char B row0 x72-73 bg" [vlog [expr {1*128+36}]] 0x00
		check "LFMM top: char B row1 at (78,0)" [vlog [expr {0*128+39}]] 0xF0
		check "LFMM top: end DX = next char" [creg 36] 80
		check "LFMM top: end DY = DY0" [creg 38] 1
		check "LFMM top: end NY = NY0" [creg 42] 4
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
				step_lfmm_g7
			}
		}
	}
}
proc step_lfmm_g7 {} {
	# --- LFMM in SCREEN8 (SP3=0): the font address is a CPU address and
	# is read interleaved like the CPU access (RTL 2026-11-14)
	vaddr 0x8000; out 0x98 0x81; out 0x98 0x42
	# what a linear read would find (phys 0x8000/0x8001 = CPU 0x10000/2)
	vaddr 0x10000; out 0x98 0x00; out 0x98 0x00; out 0x98 0x00
	vreg 12 0x00
	cregs {32 0x00 33 0x80 34 0x00 36 0 37 0 38 100 39 0 40 1 41 0 42 2 43 0 44 0xFF 45 0}
	vreg 46 0x10
	after time 0.01 {
		check "LFMM G7 row0 x0" [vlog [expr {100*256+0}]] 0xFF
		check "LFMM G7 row0 x1" [vlog [expr {100*256+1}]] 0x00
		check "LFMM G7 row0 x7" [vlog [expr {100*256+7}]] 0xFF
		check "LFMM G7 row1 x1" [vlog [expr {101*256+1}]] 0xFF
		check "LFMM G7 row1 x0" [vlog [expr {101*256+0}]] 0x00
		step_fg4_text
	}
}
proc step_fg4_text {} {
	# --- FG4 in SCREEN1 (RTL 2026-11-14): with R#25 CMD=0 the command does
	# not run (as the V9958), with CMD=1 it runs in Graphic 4 format
	vreg 0 0x00; vreg 1 0x40
	vaddr 0; out 0x98 0x00
	after time 0.05 {
		cregs {36 0 37 0 38 0 39 0 40 2 41 0 42 1 43 0 44 0x05 45 0x80}
		vreg 46 0x80
		after time 0.01 {
			check "FG4 LMMV in SCREEN1, CMD=0: not run" [vlog 0] 0x00
			check "FG4 LMMV in SCREEN1, CMD=0: CE=0" [expr {[sreg 2] & 1}] 0
			vreg 25 0x40
			vreg 46 0x80
			after time 0.01 {
				check "FG4 LMMV in SCREEN1, CMD=1: runs" [vlog 0] 0x55
				vreg 25 0x00
				puts stderr "FAILS $::fails"
				exit
			}
		}
	}
}
