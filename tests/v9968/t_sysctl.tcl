source [file join [file dirname [info script]] lib.tcl]
# V9968 System Controller (I/O #40-#4F), see doc/spec/system_controller.md
proc in {p} { debug read ioports $p }
proc cmd {c} { out 0x46 $c }
proc addr {a} { out 0x43 $a; out 0x44 [expr {$a >> 8}]; out 0x45 [expr {$a >> 16}] }
# run the steps one after the other, 0.2s of emulated time apart
# (long enough for a 64kB erase)
set ::steps {}
proc step {body} { lappend ::steps $body }
proc next_step {} {
	if {[llength $::steps] == 0} { puts stderr "FAILS $::fails"; exit }
	set body [lindex $::steps 0]
	set ::steps [lrange $::steps 1 end]
	uplevel #0 $body
	after time 0.2 next_step
}

step {
	check "#40 does not respond before enable" [in 0x40] 0xFF
	out 0x40 0x80
	check "#40 reads #7F after enable" [in 0x40] 0x7F
	check "#41 no response before device select" [in 0x41] 0xFF
	out 0x41 0x01
	check "#41 reads ~ID" [in 0x41] 0xFE
	out 0x42 0x02
	check "#42 other function reads #FF" [in 0x42] 0xFF
	out 0x42 0x01
	check "#42 Config ROM function reads #FE" [in 0x42] 0xFE
	check "#4F page capability" [in 0x4F] 0xA1
	check "#49 length reset value" [in 0x49] 0x00
	check "#4B reserved" [in 0x4B] 0xFF
	addr 0x123456
	check "#43-#45 address read back" [expr {[in 0x43] | ([in 0x44] << 8) | ([in 0x45] << 16)}] 0x123456
	addr 0x010000
	cmd 2  ;# erase the 64kB block 010000h-01FFFFh
	check "controller busy right after a command (#40 no response)" [in 0x40] 0xFF
	after time 0.01 { cmd 4; after time 0.001 {
		check "flash BUSY=1 during the 64kB erase" [expr {[in 0x47] & 1}] 1 } }
}
step {
	check "controller ready again" [in 0x40] 0x7F
	cmd 4
}
step {
	check "erase finished: status BUSY=0" [expr {[in 0x47] & 1}] 0
	addr 0x012345; out 0x47 0x5A; cmd 1
}
step { cmd 0 }
step {
	check "byte write + read back" [in 0x47] 0x5A
	out 0x47 0x0F; cmd 1
}
step { cmd 0 }
step {
	check "programming only clears bits" [in 0x47] 0x0A
	# page write of 16 bytes at 010010h
	out 0x4A 0
	for {set i 0} {$i < 16} {incr i} { out 0x48 [expr {0x30 + $i}] }
	check "#4A advanced by #48 writes" [in 0x4A] 16
	addr 0x010010; out 0x49 15; cmd 5
}
step {
	check "page write accepted (#4E=0)" [in 0x4E] 0
	out 0x4A 0
	for {set i 0} {$i < 16} {incr i} { out 0x48 0 }
	addr 0x010010; out 0x49 15; cmd 6
}
step {
	out 0x4A 0; set ok 1
	for {set i 0} {$i < 16} {incr i} {
		out 0x4A $i
		if {[in 0x48] != 0x30 + $i} { set ok 0 }
	}
	check "page read returns the page written" $ok 1
	addr 0x0100F8; out 0x49 15; cmd 6
}
step {
	check "page crossing a 256 byte boundary: #4E=1" [in 0x4E] 1
	out 0x40 0x00
	check "#40 disabled" [in 0x40] 0xFF
	out 0x40 0x80
	check "device select cleared by disabling" [in 0x41] 0xFF
}

set throttle off
after time 1 next_step
