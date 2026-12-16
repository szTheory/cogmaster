; The work-RAM fixture: a 32 KiB image whose picture is a fixed function of
; one byte of its own work RAM, so a Pro Action Replay code that writes that
; address changes the picture. It judges nothing.
;
; The program writes $01 to $C200 once, then reads it again on each of three
; frame boundaries, paints the read value into CRAM entry 0 and, after the
; third read, records it. The read byte is scaled by four, masked to six bits
; and ORed with $10, a marker colour: with no code the byte is $01 and the
; entry is $14, and a Pro Action Replay code at $C200 writes its data byte
; every frame, so the entry follows the code. The display is enabled and left
; alone, so the picture is static after the last read.
;
; $C200 is chosen, not $C100: the mailbox's "CMDG" magic occupies $C100-$C103
; and the runner's --mailbox validates it, so a code that wrote there would
; corrupt the mailbox instead of being observed.
;
; Records, value low byte first:
;   01  the third byte read from $C200: $0001 with no code active
;
; A Pro Action Replay code at $C200 changes both the picture and this record;
; a run with no code returns to the pinned frame and record. The byte is read
; and written as data only: it is never executed, branched on or used as an
; address. A minimal mode 4 set-up turns the display on: R0 bit 2 (M4) and R1
; bit 6 (SMS-VDP section 2.1). Plain assembly written from SMS-VDP and
; SMS-CARTRIDGES.

.INCLUDE "header.inc"

.DEFINE ROM_ID 5
.DEFINE RAM_BYTE $C200
.DEFINE SCALE_MASK $3F
; The marker bit ORed into the scaled colour, so a zero read still paints a
; visible entry rather than the backdrop.
.DEFINE MARKER_OR $10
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

    ; The guest's own value, written once before the first frame. A Pro Action
    ; Replay code at this address rewrites it every frame after.
    ld a,$01
    ld (RAM_BYTE),a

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

    ; Read on three frame boundaries and paint each read. C keeps the last read
    ; for the record; the wait and the paint touch AF, DE and B only.
    ld b,3
read_frame:
    call wait_frame
    ld a,(RAM_BYTE)
    ld c,a
    add a,a
    add a,a
    and SCALE_MASK
    or MARKER_OR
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
    djnz read_frame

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
