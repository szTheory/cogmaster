; The cheat comparison fixture: a 32 KiB image whose picture is a fixed function
; of one cartridge byte, so a code that substitutes that byte's read changes the
; picture. It judges nothing.
;
; The byte lives at $18A6 and holds $01. The program reads it as data only: it
; never executes it, never branches on it, and never uses it as an address, so a
; substitution cannot move frame timing or the mailbox's done frame. The read
; byte is scaled by four and masked to six bits and written to CRAM entry 0,
; which paints the whole mode 4 screen; the display is then enabled and left
; alone, so the picture is static after the draw.
;
; Records, value low byte first:
;   01  the byte read from $18A6: $0001 with no code active
;
; The value written to CRAM entry 0 is the read byte times four, masked to six
; bits: with no code the byte is $01 and the entry is $0004, and a substituted
; $00 gives $0000, so the picture changes. A minimal mode 4 set-up turns the
; display on: R0 bit 2 (M4) and R1 bit 6 (SMS-VDP section 2.1 and section 6).
; Plain assembly written from SMS-VDP and SMS-CARTRIDGES.

.INCLUDE "header.inc"

.DEFINE ROM_ID 1
.DEFINE COMPARE_BYTE $18A6
.DEFINE SCALE_MASK $3F
; A control-port CRAM write to entry 0 is the address low byte 0 then $C0; the
; two data bytes are the entry's low then high byte (SMS-VDP section 2.2).
.DEFINE CRAM_ENTRY0 $C0

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    jp main

; A Pause press changes nothing.
.ORG $0066
    retn

main:
    ld a,ROM_ID
    call mb_init

    ; Report running across at least one completed frame before the mailbox is
    ; marked done, so a run cut after a whole frame still sees the status.
    call wait_frame

    ; The read, as data only. BC keeps the byte the guest read for the record;
    ; the scaled value becomes the colour.
    ld a,(COMPARE_BYTE)
    ld c,a
    add a,a
    add a,a
    and SCALE_MASK
    ld d,a

    ; CRAM entry 0: address low byte 0, then the CRAM write selector. The two
    ; data bytes are the scaled colour's low byte and a zero high byte.
    xor a
    out ($BF),a
    ld a,CRAM_ENTRY0
    out ($BF),a
    ld a,d
    out ($BE),a
    xor a
    out ($BE),a

    ; Minimal mode 4: R0 = $04 (M4), R1 = $40 (display on). A register write is
    ; the value, then $80 + the register number (SMS-VDP section 2.2).
    ld a,$04
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a

    ld l,c
    ld h,0
    ld a,$01
    call mb_record
    call mb_done
idle:
    jr idle

; Status bit 7 is the frame interrupt flag; reading the status clears it
; (SMS-VDP section 2.6).
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

.INCLUDE "mailbox.inc"

; The compare byte, in the middle of the cartridge and never executed.
.ORG COMPARE_BYTE
    .DB $01
