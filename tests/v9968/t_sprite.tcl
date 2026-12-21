source [file join [file dirname [info script]] lib.tcl]
# SCREEN 5, sprite mode 2, 8x8 sprites
#   attribute table 0x7600 (R#5=0xEF), color table 0x7400, patterns 0x7800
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
	after time 0.2 { shot spr_s16off; check_5s }
}
proc check_5s {} {
	# 12 sprites on a line with S16=0. 5S is only set while F=0, so clear F
	# (port #4) just after the frame start: by the middle of the display
	# 5S=1 and F=0, after the next frame start F=1 and 5S still 1 inside,
	# but a read returns 5S=0 while F=1 (data book chapter 4).
	vreg 15 0
	after_frame {
		out 0x9C 0x01
		after time 0.008 {
			check "S#0 read with F=0: 5S reads 1" [expr {[debug read ioports 0x99] & 0xC0}] 0x40
			after_frame {
				check "S#0 internal F and 5S set" [expr {[sreg 0] & 0xC0}] 0xC0
				check "S#0 read with F=1: 5S reads 0" [expr {[debug read ioports 0x99] & 0xC0}] 0x80
				vreg 20 0x80
				after time 0.2 step_s16
			}
		}
	}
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
	# SPS cannot be written while the extended registers are locked
	out 0x9C 0x80
	vreg 25 0x00
	check "SPS write ignored while locked" [expr {[debug read {VDP regs} 25] & 0x80}] 0x80
	unlock
	set ::n 0
	sps_loop
}
proc sps_loop {} {
	shot spr_sps$::n
	incr ::n
	if {$::n < 6} { after_frame sps_loop } else { vreg 25 0x00; step_sp3 }
}

# --- sprite mode 3: attribute table 0x7600 (R#5=0xEF), pattern sheets at
# 0x8000 (R#6=0x10); the pattern PX=0/PY=0 is a solid 16x16 of color 9
proc sp3_plane {k y x} {
	vwrite [expr {0x7600 + 8*$k}] [list [expr {$y & 0xFF}] [expr {($y >> 8) & 3}] 16 0x03 \
		[expr {$x & 0xFF}] [expr {($x >> 8) & 3}] 16 0]
}
# real S#0 reads (clear F, 5S and C): enable the frame interrupt for two
# frames, the C-BIOS interrupt handler reads S#0
proc read_s0 {script} {
	vreg 15 0
	vreg 1 0x60
	after_frame [list after_frame [list apply {{s} { vreg 1 0x40; eval $s }} $script]]
}
proc step_sp3 {} {
	vreg 20 0x08; vreg 6 0x10; vreg 23 0
	after time 0.05 {
		for {set r 0} {$r < 16} {incr r} { vfill [expr {0x8000 + $r*128}] 8 0x99 }
		# two overlapping planes at Y=266 (bit9 != bit8): hidden with SVNS=0
		sp3_plane 0 266 100; sp3_plane 1 266 100; sp3_plane 2 216 0
		read_s0 {
			after time 0.1 {
				check "SP3 SVNS=0 Y=266 (bit9!=bit8) hidden: no collision" [expr {[sreg 0] & 0x20}] 0
				# plane 0 at Y=250 crosses the seam of the 256-line ring: its
				# rows 6-15 are at lines 0-9, where plane 1 (Y=0) is
				sp3_plane 0 250 100; sp3_plane 1 0 100
				after time 0.1 {
					check "SP3 SVNS=0 Y=250 across the seam: collision" [expr {[sreg 0] & 0x20}] 0x20
					step_sc8_fixed
				}
			}
		}
	}
}
proc step_sc8_fixed {} {
	# SCREEN8 (EPAL=0) + SP3: fixed 16 colors, the palette set is ignored.
	# Palette set 3 color 9 (0x39) is pure red, fixed color 9 is blue.
	vreg 16 0x39; out 0x9A 31; out 0x9A 0; out 0x9A 0
	vreg 0 0x0E
	after time 0.05 {
		for {set r 0} {$r < 16} {incr r} { vfill [expr {0x8000 + $r*128}] 8 0x99 }
		sp3_plane 0 100 100; sp3_plane 1 216 0
		after time 0.2 {
			shot spr_sc8_sp3
			puts stderr "FAILS $::fails"; exit
		}
	}
}
