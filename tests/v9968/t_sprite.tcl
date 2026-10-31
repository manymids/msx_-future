source [file join [file dirname [info script]] lib.tcl]
# SCREEN 5, sprite mode 2, 8x8 sprites
#   attribute table 0x7600 (R#5=0xEF), color table 0x7400, patterns 0x7800
proc shot {name} { screenshot -raw -prefix x $::env(SHOTDIR)/$name.png }
proc vwrite {a bytes} { vaddr $a; foreach b $bytes { out 0x98 $b } }

set throttle off
after time 2 {
	extmode
	vreg 0 0x06; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F
	vreg 5 0xEF; vreg 11 0x00; vreg 6 0x0F; vreg 7 0x00
	after time 0.05 setup
}
proc setup {} {
	# palette: 0 = black, 1-15 = distinct non-black colors
	vreg 16 0; out 0x9A 0; out 0x9A 0
	for {set i 1} {$i < 16} {incr i} {
		out 0x9A [expr {(($i & 7) << 4) | (($i >> 1) & 7)}]
		out 0x9A [expr {7 - ($i >> 2)}]
	}
	vfill 0 [expr {128*212}] 0x00          ;# clear bitmap
	vfill 0x7800 8 0xFF                       ;# pattern 0: solid
	# 12 sprites on line 50, plane k has color k+1
	for {set k 0} {$k < 12} {incr k} {
		vwrite [expr {0x7600 + 4*$k}] [list 50 [expr {$k*16}] 0 0]
		vfill [expr {0x7400 + 16*$k}] 16 [expr {$k + 1}]
	}
	vwrite [expr {0x7600 + 4*12}] {216 0 0 0}
	set ::throttle on
	after time 0.2 { shot spr_s16off; vreg 20 0x80; after time 0.2 step_s16 }
}
proc step_s16 {} {
	shot spr_s16on
	# vertical scroll 20: sprites move with the background ...
	vreg 23 20
	after time 0.2 {
		shot spr_scroll
		# ... unless SVNS is set
		vreg 20 0x82
		after time 0.2 { shot spr_svns; step_epal }
	}
}
proc step_epal {} {
	vreg 23 0; vreg 20 0x10
	# palette entry 0x31 = pure red (EPAL format)
	vreg 16 0x31; out 0x9A 31; out 0x9A 0; out 0x9A 0
	# plane 0: attribute byte +3 = palette set 3, color code 1 -> 0x31
	vwrite 0x7603 {3}
	after time 0.2 { shot spr_epal; step_sps }
}
proc step_sps {} {
	vreg 20 0x00
	# plane 0 (color 1) and plane 1 (color 2) at the same position
	vwrite 0x7600 {100 100 0 0  100 100 0 0  216 0 0 0}
	vreg 25 0x80  ;# SPS
	set ::n 0
	sps_loop
}
proc sps_loop {} {
	shot spr_sps$::n
	incr ::n
	if {$::n < 6} { after frame sps_loop } else { puts stderr "FAILS $::fails"; exit }
}
