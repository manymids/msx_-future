# Cross-OS savestate check (run by xos_state.py).
#   XOS_MODE=save : build a rich V9968 / Geo3D state, save it to XOS_STATE,
#                   write fingerprints (at the save point and 100 frames on)
#                   to XOS_OUT.
#   XOS_MODE=load : load XOS_STATE and write the same fingerprints.
# The fingerprints of both runs must be identical, whatever OS made the state.
source [file join [file dirname [info script]] .. v9968 lib.tcl]

set ::frames 100

proc fingerprint {tag} {
	set f $::fp
	puts $f "== $tag"
	puts $f "frame [machine_info VDP_frame_count]"
	puts $f "time [format %.9f [machine_info time]]"
	foreach {name size} {{CPU regs} 28 {VDP regs} 64 {VDP status regs} 16 memory 65536 {physical VRAM} 262144} {
		binary scan [debug read_block $name 0 $size] H* hex
		# compact: a checksum per 1kB block, plus the first bytes
		set sums {}
		for {set i 0} {$i < [string length $hex]} {incr i 2048} {
			set blk [string range $hex $i [expr {$i + 2047}]]
			set s 0
			foreach {a b} [split $blk ""] { set s [expr {($s * 31 + "0x$a$b") & 0xFFFFFFF}] }
			lappend sums [format %07x $s]
		}
		puts $f "$name [string range $hex 0 63] [join $sums ,]"
	}
	puts $f "geo3d status [debug read ioports 0x9D]"
	puts $f "port4 [debug read ioports 0x9C]"
}

proc continue_and_finish {} {
	fingerprint "after the save point"
	after time [expr {$::frames / 60.0}] {
		fingerprint "$::frames frames later"
		close $::fp
		puts stderr "XOS DONE"
		exit
	}
}

set ::fp [open $::env(XOS_OUT) w]
set throttle off

if {$::env(XOS_MODE) eq "save"} {
	after time 3 {
		extmode
		# Graphic 7 with EPAL, sprite mode 3, pages in the upper 128kB
		vreg 0 0x0E; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x9F; vreg 20 0x18
		vreg 16 0x00
		for {set i 0} {$i < 256} {incr i} {
			out 0x9A [expr {$i & 31}]; out 0x9A [expr {($i >> 3) & 31}]; out 0x9A [expr {(255 - $i) & 31}]
		}
		# a pattern over all 256kB of VRAM
		vaddr 0
		for {set i 0} {$i < 0x40000} {incr i 97} {
			vaddr $i
			out 0x98 [expr {($i * 7 + ($i >> 8)) & 0xFF}]
		}
		# sprite mode 3 attributes (table at R#5/R#11)
		vreg 5 0xEF; vreg 11 0x01
		# Geo3D: a matrix in its registers
		out 0x9D 0x00
		foreach w {16384 0 0 0 16384 0 0 0 16384 0 0 256} {
			out 0x9F [expr {$w & 0xFF}]; out 0x9F [expr {($w >> 8) & 0xFF}]
		}
		# a long LMMV, saved while it runs
		foreach {r v} {36 0 37 0 38 0 39 0 40 0 41 1 42 200 43 0 44 0x5A 45 0} { vreg $r $v }
		vreg 46 0x80
		after time 0.002 {
			if {!([sreg 2] & 1)} { puts stderr "XOS WARNING: command not running at the save point" }
			store_machine [machine] $::env(XOS_STATE)
			continue_and_finish
		}
	}
} else {
	# (realtime: switch machines from the main loop, not from inside the
	# emulation of the machine that is replaced)
	after realtime 0.5 {
		set id [restore_machine $::env(XOS_STATE)]
		set old [machine]
		activate_machine $id
		delete_machine $old
		continue_and_finish
	}
}
