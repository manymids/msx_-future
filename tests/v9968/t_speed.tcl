source [file join [file dirname [info script]] lib.tcl]
# Command engine speed against the RTL (vdp_command.v, measured with
# rtl/tb_cmd_speed.v, 85.9MHz clocks). The duration of each command is
# measured to ~2us and must be within 10% of the RTL figure.
proc cregs {regs} { foreach {r v} $regs { vreg $r $v } }

# {name R#20 R#1 command NX NY expected_us}
# expected: (unit * NX + line) * NY clocks / 85.9MHz (+ start)
set ::cases {
	{"LMMV normal, display"  0x00 0x40 0x80 64 16 4051}
	{"LMMV normal, blanking" 0x00 0x00 0x80 64 16 4026}
	{"LMMV HS, display"      0x01 0x40 0x80 64 16 162}
	{"HMMV normal, display"  0x00 0x40 0xC0 64 16 989}
	{"LMMM HS, blanking"     0x01 0x00 0x90 64 16 215}
	{"HMMM normal, display"  0x00 0x40 0xD0 64 16 2025}
}
set ::idx 0
proc next_case {} {
	if {$::idx >= [llength $::cases]} {
		puts stderr "FAILS $::fails"
		exit
	}
	lassign [lindex $::cases $::idx] ::name r20 r1 cmd nx ny ::expect
	incr ::idx
	vreg 20 $r20; vreg 1 $r1
	cregs [list 32 0 33 0 34 0 35 2 36 0 37 0 38 0 39 0 \
	            40 $nx 41 0 42 $ny 43 0 44 0x55 45 0]
	set ::t0 [machine_info time]
	vreg 46 $cmd
	poll
}
proc poll {} {
	set s [sreg 2]
	if {$s eq ""} return
	if {$s & 1} { after time 0.000002 poll; return }
	set us [expr {([machine_info time] - $::t0) * 1e6}]
	set ok [expr {abs($us - $::expect) <= $::expect * 0.1 + 4}]
	if {$ok} {
		puts stderr [format "PASS %s: %.0fus (RTL %dus)" $::name $us $::expect]
	} else {
		puts stderr [format "FAIL %s: %.0fus, RTL %dus" $::name $us $::expect]
		incr ::fails
	}
	after time 0.001 next_case
}

set throttle off
after time 2 {
	extmode
	# SCREEN 5 (Graphic 4)
	vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
	after time 0.05 next_case
}
