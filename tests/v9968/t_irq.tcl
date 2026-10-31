source [file join [file dirname [info script]] lib.tcl]
# Command completion interrupt (CEIE) and ILNS line interrupt.
proc cregs {regs} { foreach {r v} $regs { vreg $r $v } }
proc irq {name} { debug probe read VDP.$name }
set throttle off
after time 2 {
	extmode
	vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
	after time 0.05 step_ceie
}
proc step_ceie {} {
	out 0x9C 0x07   ;# clear all flags (keeps unlocked: bit7=0)
	vreg 20 0x40    ;# CEIE
	check "no command end IRQ yet" [irq IRQcommandEnd] 0
	# a big HMMV that takes a while
	cregs {36 0 37 0 38 0 39 0 40 0 41 1 42 100 43 0 44 0x11 45 0}
	vreg 46 0xC0
	check "command running" [expr {[sreg 2] & 1}] 1
	check "IRQ not yet raised" [irq IRQcommandEnd] 0
	# wait until the command is done, without reading S#2 (only the
	# scheduled sync may raise the interrupt)
	after time 0.05 {
		check "IRQ raised at command end" [irq IRQcommandEnd] 1
		check "port4 CI" [expr {[in4] & 0x04}] 0x04
		out 0x9C 0x04
		check "IRQ cleared via port4" [irq IRQcommandEnd] 0
		vreg 20 0x00
		step_ilns
	}
}
proc step_ilns {} {
	# line interrupt at line 100 with vertical scroll 50
	vreg 19 100; vreg 23 50
	vreg 20 0x04   ;# ILNS: R#19 is absolute
	vreg 0 0x16    ;# IE1
	after frame {
		after time 0.0001 {
			set ::seen 0
			ilns_poll 0
		}
	}
}
proc ilns_poll {n} {
	# sample the IRQhorizontal probe every line, record the line number
	if {[irq IRQhorizontal]} {
		set y [machine_info VDP_msx_y_pos]
		puts stderr "line interrupt seen at display line $y"
		check "ILNS line interrupt at line 100" [expr {abs($y - 100) <= 1}] 1
		puts stderr "FAILS $::fails"
		exit
	}
	if {$n > 400} {
		check "ILNS line interrupt seen" 0 1
		puts stderr "FAILS $::fails"
		exit
	}
	after time [expr {1368.0 / 21477270}] [list ilns_poll [expr {$n + 1}]]
}
