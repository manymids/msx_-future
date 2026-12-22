source [file join [file dirname [info script]] lib.tcl]
# Geo3D face spans drawn as a one-row HMMV (RTL 2026-11-01, vdp_command.v
# w_geo_hmmv_start): in SCREEN 8 the untextured spans of a face RUN take the
# time of an HMMV of NX+1 bytes, in other modes (here SCREEN 12, YJK) the
# time of the LINE. The pixels are the same.
# RTL figures (tests/v9968/rtl/tb_cmd_speed.v on vdp_command.v of
# 2026-12-02, normal speed, blanking): one-row span of n pixels as HMMV
# 166.0 * n - 94 clocks, as LINE 340.1 * n - 163 clocks (85.9MHz); the
# Geo3D engine's own time per span is negligible next to that.
proc g3w {idx bytes} { out 0x9D $idx; foreach b $bytes { out 0x9F $b } }
proc cregs {regs} { foreach {r v} $regs { vreg $r $v } }
proc w16 {v} { list [expr {$v & 0xFF}] [expr {($v >> 8) & 0xFF}] }

# identity matrix (2.14), T = 0, F = 256, CX = 128, CY = 106, ZNEAR = 1,
# W = 256, H = 212: a vertex (x, y, 256) lands on (128 + x, 106 - y)
set ::cfg {}
foreach v {16384 0 0  0 16384 0  0 0 16384  0 0 0  256 128 106 1 256 212} {
	lappend ::cfg {*}[w16 $v]
}
# quad from (28,26) to (228,186), face color 0x2C (normal 0: unlit)
proc setup_scene {} {
	g3w 0x00 $::cfg
	g3w 0x40 {0}; g3w 0x68 {0}
	foreach {x y} {-100 80  100 80  100 -80  -100 -80} {
		g3w 0x50 [concat [w16 $x] [w16 $y] [w16 256]]
	}
	g3w 0x42 {4}; g3w 0x6A {0}; g3w 0x54 {0 0}
	g3w 0x43 {0}; g3w 0x6B {0}
	g3w 0x58 {0}; g3w 0x6C {0}
	g3w 0x52 {0 1 2 3  0 0 0 0 0 0  0x2C}
	g3w 0x59 {1}; g3w 0x6D {0}; g3w 0x56 {0 0}
	g3w 0x45 {0}; g3w 0x46 {0 0}
}
proc clear_screen {} {
	cregs {36 0 37 0 38 0 39 0 40 0 41 1 42 212 43 0 44 0 45 0}
	vreg 46 0xC0
}
# (the clearing HMMV must have ended before the RUN starts)
proc run_face {name next} {
	set ::name $name
	set ::next $next
	clear_screen
	setup_scene
	wait_clear
}
proc wait_clear {} {
	if {[sreg 2] & 1} { after time 0.001 wait_clear; return }
	set ::t0 [machine_info time]
	g3w 0x48 {0x03}   ;# faces, RUN
	wait_run
}
proc wait_run {} {
	if {[debug read ioports 0x9D] & 1} { after time 0.00005 wait_run; return }
	set ::us($::name) [expr {([machine_info time] - $::t0) * 1e6}]
	# the drawn quad: rows with the face color at x = 128, width of row 100
	set rows 0
	for {set y 0} {$y < 212} {incr y} {
		if {[debug read VRAM [expr {$y * 256 + 128}]] == 0x2C} { incr rows }
	}
	set w 0
	for {set x 0} {$x < 256} {incr x} {
		if {[debug read VRAM [expr {100 * 256 + $x}]] == 0x2C} { incr w }
	}
	set ::rows($::name) $rows
	set ::w($::name) $w
	binary scan [debug read_block VRAM 0 [expr {212 * 256}]] H* ::img($::name)
	after time 0.001 $::next
}
proc check_time {name unit const} {
	set exp [expr {$::rows($name) * ($unit * $::w($name) + $const) / 85.90908}]
	set us $::us($name)
	if {abs($us - $exp) <= $exp * 0.1} {
		puts stderr [format "PASS %s: %.0fus (RTL %.0fus)" $name $us $exp]
	} else {
		puts stderr [format "FAIL %s: %.0fus, RTL %.0fus" $name $us $exp]
		incr ::fails
	}
}

set throttle off
after time 1 {
	extmode
	# SCREEN 8, display off (blanking: the RTL figures with both slots free)
	vreg 0 0x0E; vreg 1 0x00; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
	after time 0.05 { run_face sc8 step_yjk }
}
proc step_yjk {} {
	vreg 25 0x08   ;# YJK (SCREEN 12): no HMMV, the spans stay LINEs
	after time 0.01 { run_face yjk step_done }
}
proc step_done {} {
	vreg 25 0x00
	check "face drawn: 160 or 161 rows" [expr {$::rows(sc8) >= 160 && $::rows(sc8) <= 161}] 1
	check "face drawn: 200 or 201 pixels wide" [expr {$::w(sc8) >= 200 && $::w(sc8) <= 201}] 1
	check "same pixels in SCREEN 8 and 12" [expr {$::img(sc8) eq $::img(yjk)}] 1
	check_time sc8 166.0 -94
	check_time yjk 340.1 -163
	puts stderr [format "  SCREEN 8 / SCREEN 12 time: %.2f" [expr {$::us(sc8) / $::us(yjk)}]]
	puts stderr "FAILS $::fails"
	exit
}
