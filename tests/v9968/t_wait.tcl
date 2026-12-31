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
#  - on: LMMC/HMMC/LFMC fed with OTIR to #9B without polling TR take the
#    RTL's time and lose no byte (the R#44 write is held until TR = 1).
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

# --- 4. CPU transfer commands fed by OTIR #9B without polling TR -------
# With v9968_wait on, the command engine has the RTL's speed for
# LMMC/HMMC/LFMC (TR = 0 while it handles a byte) and the R#44 write is
# held until TR = 1, so no byte is lost. At normal speed the command sets
# the pace: the time must be within 4% of the RTL (rtl/tb_cpu_xfer.v: the
# same accesses on msx_slot + vdp_cpu_interface + vdp_command + cache).
# In high speed mode a byte takes the VDP only 3 (HMMC) or ~10 (LMMC)
# clocks, less than an OUT needs, so the OUTs set the pace (as OTIR #98).
# Off: the old behaviour (every byte taken at once).
# {name R#20 cmd NX NY cpu_bytes first_from_R44 RTL_clocks}
# (RTL_clocks 0: high speed, 14-18 clocks per byte)
set ::xfer_cases {
	{"HMMC normal" 0x00 0xF0 64 8 255 1 43222}
	{"HMMC HS"     0x01 0xF0 64 8 255 1 0}
	{"LMMC normal" 0x00 0xB0 32 4 127 1 43622}
	{"LMMC HS"     0x01 0xB0 32 4 127 1 0}
	{"LFMC"        0x00 0x20 64 8  64 0 6166}
}
proc xfer_data {i} { expr {($i * 7 + 3) & 0xFF} }
proc xfer_case {c w} {
	lassign $c name r20 cmd nx ny nb first rtl
	freq 1000000000; set ::v9968_wait $w
	vreg 20 $r20
	vfill 0x00000 0x800 0x00
	for {set i 0} {$i < 256} {incr i} {
		debug write memory [expr {0xD000 + $i}] [xfer_data $i]
	}
	foreach {r v} [list 36 0 37 0 38 0 39 0 40 $nx 41 0 42 $ny 43 0 45 0] { vreg $r $v }
	vreg 12 0x00
	vreg 44 [expr {$first ? [xfer_data 0] : 0x0F}]
	vreg 17 0xAC    ;# indirect R#44, no auto increment
	set from [expr {$first ? 0xD001 : 0xD000}]
	# C000 LD HL,from / LD BC,nb:#9B / OTIR / JR $
	prog [list 0x21 [expr {$from & 0xFF}] [expr {$from >> 8}] 0x01 0x9B $nb 0xED 0xB3 0x18 0xFE]
	set ::xt0 [machine_info time]
	vreg 46 $cmd
	reg pc 0xC000
	xfer_poll $c $w
}
proc xfer_poll {c w} {
	if {[sreg 2] & 1} {
		if {[machine_info time] - $::xt0 > 0.1} {
			fail "[lindex $c 0], wait $w: command did not end"
			vreg 46 0x00
			next_step
			return
		}
		after time 0.0000005 [list xfer_poll $c $w]
		return
	}
	lassign $c name r20 cmd nx ny nb first rtl
	set clk [expr {([machine_info time] - $::xt0) * $::CLK}]
	# the pixels: HMMC bytes, LMMC low nibbles (SCREEN 5)
	set bad 0
	if {$cmd == 0xF0} {
		for {set i 0} {$i < $nb + 1} {incr i} {
			set a [expr {($i / ($nx / 2)) * 128 + $i % ($nx / 2)}]
			if {[debug read VRAM $a] != [xfer_data $i]} { incr bad }
		}
	} elseif {$cmd == 0xB0} {
		for {set i 0} {$i < $nb + 1} {incr i} {
			set x [expr {$i % $nx}]; set y [expr {$i / $nx}]
			set b [debug read VRAM [expr {$y * 128 + $x / 2}]]
			set p [expr {($x & 1) ? ($b & 0x0F) : ($b >> 4)}]
			if {$p != ([xfer_data $i] & 0x0F)} { incr bad }
		}
	}
	if {$w eq "on" && $rtl > 0} {
		set err [expr {abs($clk - $rtl) / double($rtl)}]
		if {$bad == 0 && $err < 0.04} {
			pass [format "1GHz %s by OTIR #9B, wait on: %.0f clocks (RTL %d), no byte lost" $name $clk $rtl]
		} else {
			fail [format "1GHz %s by OTIR #9B, wait on: %.0f clocks (RTL %d), %d bytes wrong" $name $clk $rtl $bad]
		}
	} elseif {$w eq "on"} {
		set pb [expr {$clk / double($nb)}]
		if {$bad == 0 && $pb >= 14 && $pb <= 18} {
			pass [format "1GHz %s by OTIR #9B, wait on: %.1f clocks per byte (OUT pace), no byte lost" $name $pb]
		} else {
			fail [format "1GHz %s by OTIR #9B, wait on: %.1f clocks per byte, %d bytes wrong" $name $pb $bad]
		}
	} else {
		if {$bad == 0 && $clk < 1000} {
			pass [format "1GHz %s by OTIR #9B, wait off: %.0f clocks (old, immediate)" $name $clk]
		} else {
			fail [format "1GHz %s by OTIR #9B, wait off: %.0f clocks, %d bytes wrong" $name $clk $bad]
		}
	}
	vreg 20 0x00
	next_step
}
foreach c $::xfer_cases {
	step [list xfer_case $c on]
}
step [list xfer_case [lindex $::xfer_cases 0] off]
step [list xfer_case [lindex $::xfer_cases 2] off]

# --- 4b. a program that polls TR at 3.58MHz still gets every byte ---------
step {
	freq 3579545; set ::v9968_wait on
	vreg 20 0x00
	vfill 0x00000 0x400 0x00
	for {set i 0} {$i < 64} {incr i} {
		debug write memory [expr {0xD000 + $i}] [xfer_data $i]
	}
	foreach {r v} {36 0 37 0 38 0 39 0 40 16 41 0 42 8 43 0 45 0} { vreg $r $v }
	vreg 44 [xfer_data 0]
	vreg 15 2       ;# S#2
	vreg 17 0xAC
	# C000 LD HL,#D001 / LD B,63
	# C005 IN A,(#99) / RLCA / JR NC,C005 / LD A,(HL) / OUT (#9B),A
	# C00D INC HL / DJNZ C005 / C010 (bp) JR $
	prog [list 0x21 0x01 0xD0 0x06 63 \
	           0xDB 0x99 0x07 0x30 0xFB 0x7E 0xD3 0x9B \
	           0x23 0x10 0xF5 0x18 0xFE]
	set ::xt0 [machine_info time]
	vreg 46 0xF0
	reg pc 0xC000
	after time 0.005 {
		set bad 0
		for {set i 0} {$i < 64} {incr i} {
			set a [expr {($i / 8) * 128 + $i % 8}]
			if {[debug read VRAM $a] != [xfer_data $i]} { incr bad }
		}
		set ce [expr {[sreg 2] & 1}]
		vreg 15 0
		if {$bad == 0 && !$ce} { pass "3.58MHz HMMC polling TR, wait on: all 64 bytes" } \
		else { fail "3.58MHz HMMC polling TR, wait on: $bad bytes wrong, CE=$ce" }
		next_step
	}
}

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
