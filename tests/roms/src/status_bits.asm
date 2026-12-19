; Owned headerless SG-1000 status fixture (MIT). A Z80 program that polls the TMS9918A status
; port at known scan positions and reports five reads through the RAM mailbox. It judges nothing:
; tests/diag/expected.csv holds the verdicts, and tests/fixtures/tests.cmake recomputes them from
; the model and the sprite lists before the mailbox judge runs.
;
; Fault prevented: an SG-1000 status register that reports the constant $1F in bits 4-0 instead of
; the last sprite attribute entry the scan visited, or one that asserts the fifth-sprite flag while
; the frame flag is set. Both are invisible to a frame hash, because the picture never reads the
; register. The five records are $83 (the $D0 terminator's index), $86 (a six-entry list), $85 (a
; fifth match gated while the frame flag is set), $C4 (the same fifth match once a read clears the
; frame flag) and $9F (sprites disabled).
;
; Model (SMS-VDP section 7; MAME 0.289 src/devices/video/tms9928a.cpp at pin 1d7a454ed79e): bit 7
; is the frame flag, bit 6 the fifth-sprite flag, and bits 4-0 the last sprite attribute table
; entry the line's scan visited while bit 6 is clear, or the latched fifth index while it is set.
; The fifth flag asserts at the first dot of its line only while the frame flag is clear, so a
; fifth match met while the flag is set leaves bit 6 clear and the same list asserts it in a later
; frame once a read clears the flag.
;
; Timing. The SG-1000's TMS9918A has no readable V counter and no line interrupt, so the program
; synchronises on the frame flag itself and waits a frame with a counted delay (delay_frame). A
; frame-end read sees the scan for line 191, because the scan for line 0 runs only at tick 600 of
; the last line. The delay lands in vertical blank, where the frame flag is set and no scan runs.
;
; Mailbox records: 01 table A at a frame end; 02 table B at a frame end; 03 table D at a frame end
; whose fifth match was gated by the frame flag; 04 table D at a frame end whose fifth match
; asserted bit 6; 05 with the display off. ROM id 18.
.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 1
BANKSIZE $8000
BANKS 1
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 18

.BANK 0 SLOT 0
.ORG 0
    di
    ld sp,$DFF0
    jp main
.ORG $0066
    retn

main:
    ld a,ROM_ID
    call mb_init

    ; Clear video memory $0000-$1FFF: names, patterns, colours, the attribute table and the
    ; sprite generator are all inside.
    ld hl,$0000
    call vram_write_at
    ld bc,$2000
clear_vram:
    xor a
    out ($BE),a
    dec bc
    ld a,b
    or c
    jr nz,clear_vram

    ; The sprite generator at $1800: name 1 ($1808) is solid.
    ld hl,$1808
    call vram_write_at
    ld a,$FF
    call fill8

    ; Graphics I: R2 names $0000, R3 colours $1000, R4 patterns $0800, R5 sprite attributes
    ; $1400, R6 sprite generator $1800, R7 backdrop $0B, R0 $00. R1 stays off until table A is in.
    ld a,$00
    out ($BF),a
    ld a,$82
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld a,$83
    out ($BF),a
    ld a,$01
    out ($BF),a
    ld a,$84
    out ($BF),a
    ld a,$28
    out ($BF),a
    ld a,$85
    out ($BF),a
    ld a,$03
    out ($BF),a
    ld a,$86
    out ($BF),a
    ld a,$0B
    out ($BF),a
    ld a,$87
    out ($BF),a
    xor a
    out ($BF),a
    ld a,$80
    out ($BF),a

    ; Phase A: table A (three sprites at Y 39 and X 20, 40, 60, then $D0 at entry 3), display on.
    ; The first frame-flag read synchronises to a frame boundary so the scan for line 191 of the
    ; recorded frame always saw table A; the second is record 01.
    ld hl,table_a
    call write_sat
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a
    call wait_flag
    call wait_flag
    ld l,a
    ld h,0
    ld a,1
    call mb_record

    ; Phase A2: table B (six sprites at Y 9, 19, 29, 39, 49, 59, then $D0 at entry 6). No line has
    ; five matches, so bits 4-0 report the terminator's index, 6.
    ld hl,table_b
    call write_sat
    call wait_flag
    ld l,a
    ld h,0
    ld a,2
    call mb_record

    ; Phase B: table C ($D0 at entry 0, no sprites) and one frame without a read; then table D
    ; (five sprites on line 40, then $D0 at entry 5) and one more frame without a read. The frame
    ; flag set at the end of the first frame is never cleared, so the fifth match on line 40 of the
    ; second frame is gated: bit 6 stays clear and bits 4-0 report the last entry visited, 5.
    ld hl,table_c
    call write_sat
    call delay_frame
    ld hl,table_d
    call write_sat
    call delay_frame
    in a,($BF)
    ld l,a
    ld h,0
    ld a,3
    call mb_record

    ; Phase C: one more frame without a read. The frame flag was cleared by record 03, so the fifth
    ; match on line 40 now asserts bit 6 and latches its index, 4.
    call delay_frame
    in a,($BF)
    ld l,a
    ld h,0
    ld a,4
    call mb_record

    ; Phase D: the display off disables sprites, so bits 4-0 read 31 at the next frame end.
    xor a
    out ($BF),a
    ld a,$81
    out ($BF),a
    call wait_flag
    ld l,a
    ld h,0
    ld a,5
    call mb_record

    call mb_done
done:
    jr done

; Polls the status port until bit 7 is set and returns that read in A. The read that sees the
; frame flag is the one that reports it, because each read clears the flags.
wait_flag:
    in a,($BF)
    bit 7,a
    jr z,wait_flag
    ret

; Waits one NTSC frame (262 lines of 228 Z80 cycles = 59,736 cycles) without reading the status.
; 18 outer iterations of a 256-count DJNZ loop take 60,423 cycles, landing three lines into the
; next frame's vertical blank: 17 x 3,356 + 3,351 + 10 (ld de) + 10 (ret). Vertical blank is 70
; lines wide, so a read after this delay always falls after the frame flag and after the last
; scan. A read would clear the flag, so a counted delay is the only way to cross a frame.
delay_frame:
    ld de,18
delay_outer:
    ld b,0
delay_inner:
    djnz delay_inner
    dec de
    ld a,d
    or e
    jr nz,delay_outer
    ret

; HL = a table: a count byte, then count entries of Y, X, name and colour. Writes 32 entries to
; the attribute table at $1400, padding the rest with Y $D0 (TI TMS9918A manual 2.4.5).
write_sat:
    ld a,$00
    out ($BF),a
    ld a,$54
    out ($BF),a
    ld d,(hl)
    inc hl
    ld a,d
    or a
    jr z,pad_sat_start
    add a,a
    add a,a
    ld b,a
    ld c,$BE
    otir
pad_sat_start:
    ld a,32
    sub d
    ld b,a
pad_sat:
    ld a,$D0
    out ($BE),a
    xor a
    out ($BE),a
    out ($BE),a
    out ($BE),a
    djnz pad_sat
    ret

; A = byte: eight copies into video memory at the address already set.
fill8:
    ld b,8
fill8_loop:
    out ($BE),a
    djnz fill8_loop
    ret

; HL = video memory address: the data port writes that follow go there.
vram_write_at:
    ld a,l
    out ($BF),a
    ld a,h
    or $40
    out ($BF),a
    ret

; The sprite lists. Three sprites on line 40 and the end of list at entry 3.
table_a:
    .DB 3
    .DB 39,20,1,5
    .DB 39,40,1,5
    .DB 39,60,1,5
; Six sprites on six different lines, so no line has five matches; the end of list is at entry 6.
table_b:
    .DB 6
    .DB 9,20,1,5
    .DB 19,20,1,5
    .DB 29,20,1,5
    .DB 39,20,1,5
    .DB 49,20,1,5
    .DB 59,20,1,5
; An empty list: the end of list is at entry 0.
table_c:
    .DB 0
; Five sprites on line 40, so the fifth match is entry 4; the end of list is at entry 5.
table_d:
    .DB 5
    .DB 39,20,1,5
    .DB 39,40,1,5
    .DB 39,60,1,5
    .DB 39,80,1,5
    .DB 39,100,1,5

.INCLUDE "mailbox.inc"
