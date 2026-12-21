source [file join [file dirname [info script]] lib.tcl]
# V9968 4MB VRAM: 16 banks of 256kB, R#28 (CPU), R#29 (background bit3-0,
# sprites bit7-4), R#30 (command source bit3-0 / LFMM font, destination
# bit7-4). Data book / RTL 2026-11-17.
proc cregs {regs} { foreach {r v} $regs { vreg $r $v } }
proc reg {r} { debug read {VDP regs} $r }
proc vlog {a} { debug read VRAM $a }
# physical address in bank 'b'
proc pb {b a} { phys [expr {($b << 18) | $a}] }
proc vwrite {a bytes} { vaddr $a; foreach b $bytes { out 0x98 $b } }
# real S#0 reads (clear C): the C-BIOS interrupt handler, two frames
proc read_s0 {script} {
	vreg 15 0
	vreg 1 0x60
	after_frame [list after_frame [list apply {{s} { vreg 1 0x40; eval $s }} $script]]
}

set throttle off
after time 2 {
	check "physical VRAM is 4MB" [debug size {physical VRAM}] [expr {4 << 20}]
	# compatible mode (V58=1): the bank registers cannot be written
	unlock
	vreg 28 0x05
	check "R#28 ignored in compatible mode" [reg 28] 0
	extmode
	# locked: ignored
	out 0x9C 0x80; vreg 28 0x05; vreg 29 0x55; vreg 30 0x55; unlock
	check "R#28 ignored while locked" [reg 28] 0
	check "R#29 ignored while locked" [reg 29] 0
	check "R#30 ignored while locked" [reg 30] 0
	vreg 28 0xF3
	check "R#28 bit7-4 ignored" [reg 28] 0x03
	# SCREEN 5, display on
	vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
	after time 0.05 step_cpu
}
proc step_cpu {} {
	# --- CPU: writes go to the R#28 bank only
	vreg 28 0; vwrite 0x1234 {0x11}
	vreg 28 3; vwrite 0x1234 {0xA5}
	check "CPU write in bank 3" [pb 3 0x1234] 0xA5
	check "bank 0 not touched" [pb 0 0x1234] 0x11
	check "logical VRAM view is the CPU bank" [vlog 0x1234] 0xA5
	vreg 28 15; vwrite 0x3FFFF {0x77 0x78}
	check "bank 15 last byte" [pb 15 0x3FFFF] 0x77
	check "wraps to 0 of the same bank" [pb 15 0] 0x78
	check "not into bank 0" [pb 0 0] 0
	vreg 28 0
	check "logical VRAM view follows R#28" [vlog 0x1234] 0x11
	step_cmd
}
proc step_cmd {} {
	# --- commands: HMMM from bank 2 to bank 7 (R#30 = 72h)
	vreg 28 2; vfill 0 8 0x5A
	vreg 28 0; vfill [expr {10*128}] 8 0x00
	vreg 30 0x72
	cregs {32 0 33 0 34 0 35 0 36 0 37 0 38 10 39 0 40 16 41 0 42 1 43 0 45 0}
	vreg 46 0xD0
	after time 0.01 {
		check "HMMM bank 2 -> bank 7" [pb 7 [expr {10*128+3}]] 0x5A
		check "HMMM: bank 0 destination not touched" [pb 0 [expr {10*128+3}]] 0x00
		check "HMMM: bank 2 destination not touched" [pb 2 [expr {10*128+3}]] 0x00
		# HMMV with destination bank 12
		vreg 30 0xC0
		cregs {36 0 37 0 38 30 39 0 40 4 41 0 42 1 43 0 44 0x3C 45 0}
		vreg 46 0xC0
		after time 0.01 {
			check "HMMV in bank 12" [pb 12 [expr {30*128+1}]] 0x3C
			check "HMMV: bank 0 not touched" [pb 0 [expr {30*128+1}]] 0x00
			step_lfmm
		}
	}
}
proc step_lfmm {} {
	# --- LFMM reads the font from the source bank (4), draws in bank 6
	vreg 28 4; vwrite 0x2000 {0xFF}
	vreg 28 0; vwrite 0x2000 {0x00}
	vreg 30 0x64
	vreg 12 0x00
	cregs {32 0x00 33 0x20 34 0x00 36 0 37 0 38 20 39 0 40 1 41 0 42 1 43 0 44 15 45 0}
	vreg 46 0x10
	after time 0.01 {
		check "LFMM font from bank 4, drawn in bank 6" [pb 6 [expr {20*128}]] 0xFF
		check "LFMM: bank 4 destination not touched" [pb 4 [expr {20*128}]] 0x00
		vreg 30 0
		step_v58
	}
}
proc step_v58 {} {
	# --- writing V58=1 resets all banks to 0
	vreg 28 5; vreg 29 0x55; vreg 30 0x55
	vreg 21 0x01
	check "V58=1: R#28 = 0" [reg 28] 0
	check "V58=1: R#29 = 0" [reg 29] 0
	check "V58=1: R#30 = 0" [reg 30] 0
	vreg 28 5
	check "V58=1: R#28 cannot be written" [reg 28] 0
	extmode
	step_bg
}
proc step_bg {} {
	# --- background bank 9: palette 2 = green, bank 9 filled with it
	vreg 16 2; out 0x9A 0x00; out 0x9A 0x07
	vreg 28 9; vfill 0 [expr {128*212}] 0x22
	vreg 28 0; vfill 0 [expr {128*212}] 0x00
	vreg 29 0x09
	set ::throttle on ;# (frames are skipped without throttling)
	after time 0.2 {
		shot vram_bg9
		set ::throttle off
		vreg 29 0x00
		step_sprite
	}
}
proc step_sprite {} {
	# --- sprite bank 3 (mode 2, attributes 0x7600, colors 0x7400,
	# patterns 0x7800): two overlapping sprites in bank 3, none in bank 0
	vreg 5 0xEF; vreg 11 0x00; vreg 6 0x0F
	vreg 28 3
	vfill 0x7800 8 0xFF
	vfill 0x7400 32 0x01
	vwrite 0x7600 {50 50 0 0  50 52 0 0  216 0 0 0}
	vreg 28 0
	vwrite 0x7600 {216 0 0 0}
	read_s0 {
		after time 0.1 {
			check "sprite bank 0: no collision" [expr {[sreg 0] & 0x20}] 0
			vreg 29 0x30
			after time 0.1 {
				check "sprite bank 3: collision" [expr {[sreg 0] & 0x20}] 0x20
				step_state
			}
		}
	}
}
proc step_state {} {
	# --- savestate: all banks and the bank registers are kept
	vreg 28 11; vwrite 0x100 {0xC7}
	vreg 30 0x4B
	set ::st [savestate v9968_vram4m]
	vreg 28 11; vwrite 0x100 {0x00}
	vreg 28 1; vreg 29 0; vreg 30 0
	loadstate v9968_vram4m
	check "savestate: R#28" [reg 28] 11
	check "savestate: R#29" [reg 29] 0x30
	check "savestate: R#30" [reg 30] 0x4B
	check "savestate: bank 11 data" [pb 11 0x100] 0xC7
	check "savestate: CPU bank after loading" [vlog 0x100] 0xC7
	check "savestate: bank 7 data" [pb 7 [expr {10*128+3}]] 0x5A
	catch {file delete $::st}
	puts stderr "FAILS $::fails"
	exit
}
