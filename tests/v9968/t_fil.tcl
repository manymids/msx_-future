source [file join [file dirname [info script]] lib.tcl]
# Graphic 7 with FIL: display line y shows VRAM line 2y+field of the
# combined (page 0 + page 1) 512 line screen.
set throttle off
after time 2 {
	extmode
	vreg 0 0x0E; vreg 1 0x40; vreg 8 0x08; vreg 9 0x80; vreg 2 0x1F; vreg 7 0
	after time 0.05 {
		# VRAM line n (0..511) filled with color n & 0xFF (logical address n*256)
		for {set n 0} {$n < 512} {incr n} {
			vfill [expr {$n * 256}] 4 [expr {$n & 0xFF}]
		}
		vreg 20 0x20
		set ::deinterlace off
		set ::throttle on
		after time 0.3 {
			screenshot -raw -prefix x $::env(SHOTDIR)/fil0.png
			after frame { after frame {
				screenshot -raw -prefix x $::env(SHOTDIR)/fil1.png
				puts stderr "field-after=[expr {([sreg 2] >> 1) & 1}]"
				puts stderr "FAILS $::fails"
				exit
			} }
		}
	}
}
