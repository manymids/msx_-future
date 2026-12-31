source [file join [file dirname [info script]] lib.tcl]
# V9968 /WAIT (setting v9968_wait, openMSX/src/video/V9968WaitModel.hh).
# Z80 programs in RAM (#C000) do OTIR / INIR on the VDP ports at several
# CPU clocks; breakpoints take the emulated time of the first OTIR/INIR and
# of the instruction after it.
#  - 3.58MHz: WAIT changes nothing (the VDP is faster than the Z80's I/O
#    cycle), with the setting on or off.
#  - off: the time is exactly the Z80's own (no wait states), as before.
#  - on, faster CPU: each OUT to #98 takes the RTL's 14 clocks (85.9MHz)
#    from /IORQ to /WAIT high at least; reads miss the cache every 4 bytes.
#  - on: an HMMC fed with OTIR to #9B without polling TR loses no byte at
#    1GHz (the R#44 write is held until TR = 1); off: bytes are lost.
# The model itself is compared clock by clock with the RTL by
# rtl/tb_cpu_wait.v + rtl/wait_model_replay.cc (README).

set ::CLK 85909080.0 ;# V9968 clock (24 x 3.58MHz)
set ::results {}

proc prog {bytes} {
	set a 0xC000
	foreach b $bytes { debug write memory $a $b; incr a }
}
# 256 x OUT (#98) from #D000 or 256 x IN (#98) to #D000
#   C000 LD HL,#D000 / C003 LD BC,#00<port> / C006 OTIR|INIR / C008 JR $
proc otir_prog {port} { prog [list 0x21 0x00 0xD0 0x01 $port 0x00 0xED 0xB3 0x18 0xFE] }
proc inir_prog {port} { prog [list 0x21 0x00 0xD0 0x01 $port 0x00 0xED 0xB2 0x18 0xFE] }

# Runs the program at #C000, then calls 'cb' with the duration (seconds)
# from the first fetch of #C006 to the fetch of #C008.
proc run_prog {cb} {
	set ::t_start ""
	set ::t_end ""
	set ::bp1 [debug breakpoint create -address 0xC006 \
		-command {if {$::t_start eq ""} {set ::t_start [machine_info time]}}]
	set ::bp2 [debug breakpoint create -address 0xC008 \
		-command {if {$::t_end eq ""} {set ::t_end [machine_info time]}}]
	reg pc 0xC000
	after time 0.02 [list prog_done $cb]
}
proc prog_done {cb} {
	debug breakpoint remove $::bp1
	debug breakpoint remove $::bp2
	if {$::t_start eq "" || $::t_end eq ""} {
		puts stderr "FAIL program did not run"
		incr ::fails
		exit_test
		return
	}
	{*}$cb [expr {$::t_end - $::t_start}]
}

proc freq {f} { set ::z80_freq_locked false; set ::z80_freq $f }
proc exit_test {} { puts stderr "FAILS $::fails"; exit }
proc pass {msg} { puts stderr "PASS $msg" }
proc fail {msg} { puts stderr "FAIL $msg"; incr ::fails }

# OTIR = 255 x 23 T + 16 + 2... (openMSX Z80 with the MSX M1 wait):
# 255 x CC_OTIR (23) + CC_OUTI (18)
set ::OTIR_T [expr {255 * 23 + 18}]

set ::steps {}
proc step {script} { lappend ::steps $script }
proc next_step {} {
	if {[llength $::steps] == 0} { exit_test; return }
	set s [lindex $::steps 0]
	set ::steps [lrange $::steps 1 end]
	after time 0.005 $s
}

# --- 1. 3.58MHz: on and off take the Z80's own time ---------------------
foreach w {off on} {
	step [list apply {{w} {
		freq 3579545; set ::v9968_wait $w
		vaddr 0x00000; otir_prog 0x98
		run_prog [list apply {{w d} {
			set t [expr {round($d * 3579545)}]
			if {$t == $::OTIR_T} {
				pass "3.58MHz OTIR #98, wait $w: $t T"
			} else {
				fail "3.58MHz OTIR #98, wait $w: $t T, expected $::OTIR_T"
			}
			next_step
		}} $w]
	}} $w]
}

# --- 2. 28.6MHz (8x) -----------------------------------------------------
step {
	freq [expr {8 * 3579545}]; set ::v9968_wait off
	vaddr 0x00000; otir_prog 0x98
	run_prog {apply {{d} {
		set t [expr {round($d * 8 * 3579545)}]
		if {$t == $::OTIR_T} { pass "28.6MHz OTIR #98, wait off: $t T (no wait)" } \
		else { fail "28.6MHz OTIR #98, wait off: $t T, expected $::OTIR_T" }
		next_step
	}}}
}
step {
	freq [expr {8 * 3579545}]; set ::v9968_wait on
	vaddr 0x00000; otir_prog 0x98
	run_prog {apply {{d} {
		set t [expr {$d * 8 * 3579545}]
		# T = 3 clocks; /WAIT first sampled 1.5 T after /IORQ, VDP
		# needs 13-14 clocks: 3 wait states per OUT
		set ws [expr {($t - $::OTIR_T) / 256.0}]
		if {abs($ws - 3.0) < 0.05} {
			pass [format "28.6MHz OTIR #98, wait on: %.2f wait states per OUT" $ws]
		} else {
			fail [format "28.6MHz OTIR #98, wait on: %.2f wait states per OUT, expected 3" $ws]
		}
		next_step
	}}}
}

# --- 3. 1GHz: the VDP sets the pace ---------------------------------------
proc per_byte {d} { expr {$d * $::CLK / 256.0} }
step {
	freq 1000000000; set ::v9968_wait off
	vaddr 0x00000; otir_prog 0x98
	run_prog {apply {{d} {
		set c [per_byte $d]
		if {$c < 3} { pass [format "1GHz OTIR #98, wait off: %.2f clocks per OUT" $c] } \
		else { fail [format "1GHz OTIR #98, wait off: %.2f clocks per OUT" $c] }
		next_step
	}}}
}
step {
	freq 1000000000; set ::v9968_wait on
	vaddr 0x00000; otir_prog 0x98
	run_prog {apply {{d} {
		# 14 clocks to /WAIT high, then the rest of the OUT and of OTIR
		set c [per_byte $d]
		if {$c >= 14 && $c <= 18} { pass [format "1GHz OTIR #98, wait on: %.2f clocks per OUT" $c] } \
		else { fail [format "1GHz OTIR #98, wait on: %.2f clocks per OUT, expected 14-18" $c] }
		next_step
	}}}
}
step {
	freq 1000000000; set ::v9968_wait on
	# read address #00000 (sets the read-ahead)
	vreg 14 0; out 0x99 0x00; out 0x99 0x00
	inir_prog 0x98
	run_prog {apply {{d} {
		# 9 clocks per IN, and the cache line refill (SDRAM) every 4th
		set c [per_byte $d]
		if {$c >= 11 && $c <= 17} { pass [format "1GHz INIR #98, wait on: %.2f clocks per IN" $c] } \
		else { fail [format "1GHz INIR #98, wait on: %.2f clocks per IN, expected 11-17" $c] }
		next_step
	}}}
}
step {
	freq 1000000000; set ::v9968_wait on
	inir_prog 0x99
	run_prog {apply {{d} {
		set c [per_byte $d]
		if {$c >= 9 && $c <= 12} { pass [format "1GHz INIR #99 (status), wait on: %.2f clocks per IN" $c] } \
		else { fail [format "1GHz INIR #99 (status), wait on: %.2f clocks per IN, expected 9-12" $c] }
		next_step
	}}}
}

# --- 4. HMMC fed without polling TR --------------------------------------
proc hmmc_case {w} {
	freq 1000000000; set ::v9968_wait $w
	vfill 0x00000 0x400 0x00
	for {set i 0} {$i < 256} {incr i} {
		debug write memory [expr {0xD000 + $i}] [expr {($i * 7 + 3) & 0xFF}]
	}
	# HMMC DX=0 DY=0 NX=64 NY=8 (SCREEN 5: 32 bytes x 8 lines)
	foreach {r v} {36 0 37 0 38 0 39 0 40 64 41 0 42 8 43 0 45 0} { vreg $r $v }
	vreg 44 3       ;# first byte
	vreg 46 0xF0
	vreg 17 0xAC    ;# indirect R#44, no auto increment
	# C000 LD HL,#D001 / LD BC,#FF9B / OTIR / JR $
	prog [list 0x21 0x01 0xD0 0x01 0x9B 0xFF 0xED 0xB3 0x18 0xFE]
	run_prog [list apply {{w d} {
		set ::hmmc_clk [per_byte $d]
		after time 0.003 [list apply {{w} {
			set bad 0
			for {set y 0} {$y < 8} {incr y} {
				for {set x 0} {$x < 32} {incr x} {
					set i [expr {$y * 32 + $x}]
					set got [debug read VRAM [expr {$y * 128 + $x}]]
					if {$got != (($i * 7 + 3) & 0xFF)} { incr bad }
				}
			}
			if {$w eq "on"} {
				if {$bad == 0} { pass [format "1GHz HMMC by OTIR #9B, wait on: all 256 bytes, %.0f clocks per byte" $::hmmc_clk] } \
				else { fail "1GHz HMMC by OTIR #9B, wait on: $bad of 256 bytes wrong" }
			} else {
				# documents the old behaviour: the CPU outruns TR
				puts stderr [format "INFO 1GHz HMMC by OTIR #9B, wait off: %d of 256 bytes differ, %.1f clocks per byte" $bad $::hmmc_clk]
			}
			vreg 46 0x00
			next_step
		}} $w]
	}} $w]
}
step {hmmc_case on}
step {hmmc_case off}

# --- 5. back to defaults ----------------------------------------------------
step {
	unset ::v9968_wait
	unset ::z80_freq
	unset ::z80_freq_locked
	next_step
}

# Start once C-BIOS has started the idle cartridge (DI; JR $ at #4010);
# before that C-BIOS may be in HALT.
proc wait_idle {} {
	set pc [reg pc]
	if {$pc >= 0x4010 && $pc <= 0x4012} {
		# the default (settings are saved, so the value itself may differ)
		unset ::v9968_wait
		if {[catch {set ::v9968_wait} v] || !$v} {
			fail "setting v9968_wait missing or not on by default"
		} else {
			pass "v9968_wait is on by default"
		}
		extmode
		# SCREEN 5 (Graphic 4), display on
		vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
		next_step
		return
	}
	if {[machine_info time] > 30} {
		fail "the idle cartridge did not start"
		exit_test
		return
	}
	after time 0.05 wait_idle
}
set throttle off
after time 1 wait_idle
