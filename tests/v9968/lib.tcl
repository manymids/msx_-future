# Helpers for V9968 tests. The machine runs an idle cartridge (DI; JR $),
# all VDP accesses are done from Tcl through the 'ioports' debuggable.

set ::fails 0
# Without a GPU (e.g. Windows CI) the tests run with 'renderer none':
# screenshots are skipped, everything else is checked.
# (evaluated when used: at load time the renderer is not chosen yet)
proc no_gpu {} { expr {$::renderer eq "none"} }
# 'after frame' needs a renderer; without one, wait until the start of the
# next VDP frame (emulated time)
proc after_frame {script} {
	if {[no_gpu]} {
		set left [expr {[vdp::get_frame_duration] -
		                [machine_info VDP_cycle_in_frame] / (6.0 * 3579545)}]
		after time [expr {$left + 1e-6}] $script
	} else {
		after frame $script
	}
}
proc shot {name} {
	if {[no_gpu]} { puts stderr "SKIP screenshot $name (renderer none)"; return }
	if {[catch {screenshot -raw -prefix x [file join $::env(SHOTDIR) $name.png]} err]} {
		puts stderr "SKIP screenshot $name ($err)"
	}
}
proc out {port val} { debug write ioports $port [expr {$val & 0xFF}] }
proc in4 {} { debug read ioports 0x9C }   ;# side-effect free (peekIO)
proc vreg {r v} { out 0x99 $v; out 0x99 [expr {0x80 | $r}] }
proc sreg {s} { debug read {VDP status regs} $s }
proc unlock {} { out 0x9C 0x00 }
proc extmode {} { unlock; vreg 21 0x00 }
# set VRAM write address (18 bit)
proc vaddr {a} {
	vreg 14 [expr {($a >> 14) & 0x0F}]
	out 0x99 [expr {$a & 0xFF}]
	out 0x99 [expr {(($a >> 8) & 0x3F) | 0x40}]
}
proc vfill {a n v} { vaddr $a; for {set i 0} {$i < $n} {incr i} { out 0x98 $v } }
proc phys {a} { debug read {physical VRAM} $a }
proc check {name got exp} {
	if {$got == $exp} {
		puts stderr "PASS $name"
	} else {
		puts stderr [format "FAIL %s: got 0x%X expected 0x%X" $name $got $exp]
		incr ::fails
	}
}
proc cmd_wait {} {
	for {set i 0} {$i < 1000} {incr i} {
		if {!([sreg 2] & 1)} return
		after time 0.001 {}
	}
}
