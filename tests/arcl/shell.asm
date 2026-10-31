; Minimal line shell for the ARCL console tests (C-BIOS compatible):
; SCREEN 0, prints "Ok", reads a line with CHGET (echoed with CHPUT) and
; answers "ECHO: <line>". Typing "WAIT" makes it busy for ~1 second first.
CHGET:  equ 0x009F
CHPUT:  equ 0x00A2
INITXT: equ 0x006C
LINL40: equ 0xF3AE
JIFFY:  equ 0xFC9E
BUF:    equ 0xC000

        org 0x4000
        db "AB"
        dw start
        dw 0, 0, 0, 0, 0, 0
start:
        ld a, 40
        ld (LINL40), a
        call INITXT
        ei
        ld hl, banner
        call puts
loop:
        ld hl, ok
        call puts
        ld de, BUF
read:
        call CHGET
        cp 13
        jr z, done
        call CHPUT
        ld (de), a
        inc de
        jr read
done:
        xor a
        ld (de), a
        ld hl, crlf
        call puts
        ; "WAIT": busy for 60 interrupts
        ld hl, BUF
        ld a, (hl)
        cp 'W'
        jr nz, answer
        ld hl, 0
        ld (JIFFY), hl
busy:   ld hl, (JIFFY)
        ld a, l
        cp 60
        jr c, busy
answer:
        ld hl, echo
        call puts
        ld hl, BUF
        call puts
        ld hl, crlf
        call puts
        jr loop
puts:
        ld a, (hl)
        or a
        ret z
        call CHPUT
        inc hl
        jr puts
banner: db "ARCL TEST SHELL", 13, 10, 0
ok:     db "Ok", 13, 10, 0
echo:   db "ECHO: ", 0
crlf:   db 13, 10, 0
        ds 0x6000 - $, 0xFF
