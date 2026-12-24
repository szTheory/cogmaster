; The owned 512 KiB Janggun fixture (MIT). Sixty-four 8 KiB banks, each carrying a start stamp at
; $0080: the bank number, its complement and 14 bytes of text. The program sweeps the four register
; addresses and reports aggregates through the RAM mailbox; it judges nothing, because
; tests/diag/expected.csv holds the verdicts. S(w) below is the stamp number read at $w80, the
; start of the 8 KiB window whose register address is $w000.
;
; Model (MAME src/devices/bus/sega8/rom.cpp, sega8_janggun_device, pin 1d7a454ed79e, BSD-3-Clause):
; a store to exactly $4000 selects the 8 KiB bank of $4000-$5FFF, $6000 that of $6000-$7FFF, $8000
; that of $8000-$9FFF and $A000 that of $A000-$BFFF. The raw bank byte's low six bits are the bank
; number and bit 7 makes every byte read come back with its eight bits reversed (sprite flipping
; for free); bit 6 is masked away, so it is not wired. Power-on shows banks 0 to 5.
;
; The bit 6 vs 7 disagreement, recorded beside the expression: MAME tests the bank byte against $80,
; so bit 7 selects the reversed read, and masks the bank to six bits, so bit 6 is not wired. SMS
; Power's note says bit 6 reverses. ares (ares/ms/cartridge/board/janggun.cpp at 9408cb43d494, ISC)
; implements no reverse at all and corroborates only the four bank writes. The sweep proves the bit
; 6 and bit 7 relations both ways, so a future reader can see which expression ran. MAME's
; write_mapper also decodes $FFFD-$FFFF as three 16 KiB pair registers; this fixture and the core do
; not model those, and the gap is named here rather than dropped silently.
;
; Records, value low byte first:
;   01  S(4) | S(6) << 8 at reset (power-on banks 2 and 3)
;   02  S(8) | S(A) << 8 at reset (power-on banks 4 and 5)
;   03  the values whose bit-6 partner reads a different stamp, whose bit-7 partner is not the
;       reversed stamp, or whose stamp's complement disagrees
;   04  the number of distinct banks the 256 $4000 values reach
;   05  S(6) after $6000 = 10        06  S(6) after $6000 = 42        07  S(6) after $6000 = 63
;   08  S(8) after $8000 = 20        09  S(A) after $A000 = 30        0A  S(4) after $4000 = 63
;
; ROM id 24. The code lives in bank 0 and never moves: only slots 2 to 5 are paged.

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $2000
.ENDME

.ROMBANKMAP
BANKSTOTAL 64
BANKSIZE $2000
BANKS 64
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 24
.DEFINE STAMP $0080
; The sweep's counters and flags, in work RAM above the mailbox.
.DEFINE COUNTS $C200
.DEFINE MISM $C240
.DEFINE DISTINCT $C241

.MACRO START_STAMP ARGS N
.ORG STAMP
    .DB N, $FF-N, "cogmaster bank"
.ENDM

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    jp main

; A Pause press changes nothing.
.ORG $0066
    retn

    START_STAMP 0

.ORG $0090
main:
    ld a,ROM_ID
    call mb_init

    ; 01: the power-on stamps of the $4000 and $6000 windows.
    ld a,($4080)
    ld l,a
    ld a,($6080)
    ld h,a
    ld a,$01
    call mb_record

    ; 02: the power-on stamps of the $8000 and $A000 windows.
    ld a,($8080)
    ld l,a
    ld a,($A080)
    ld h,a
    ld a,$02
    call mb_record

    call sweep4000

    ; 03: the mismatch count.
    ld a,(MISM)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record

    ; 04: the distinct banks.
    ld a,(DISTINCT)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ; 05-07: three banks through $6000 (slot 3), so the scan counts three store sites.
    ld a,10
    ld ($6000),a
    ld a,($6080)
    ld l,a
    ld h,0
    ld a,$05
    call mb_record
    ld a,42
    ld ($6000),a
    ld a,($6080)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record
    ld a,63
    ld ($6000),a
    ld a,($6080)
    ld l,a
    ld h,0
    ld a,$07
    call mb_record

    ; 08: $8000 pages slot 4.
    ld a,20
    ld ($8000),a
    ld a,($8080)
    ld l,a
    ld h,0
    ld a,$08
    call mb_record

    ; 09: $A000 pages slot 5. Written through HL so the store never counts as the Korean family.
    ld a,30
    ld hl,$A000
    ld (hl),a
    ld a,($A080)
    ld l,a
    ld h,0
    ld a,$09
    call mb_record

    ; 0A: $4000 pages slot 2.
    ld a,63
    ld ($4000),a
    ld a,($4080)
    ld l,a
    ld h,0
    ld a,$0A
    call mb_record

    ; Paint the backdrop with the last stamp read and turn the display on, so a wrong bank changes
    ; the frame. Registers 0 and 1 turn on the Mode 4 display (SMS-VDP section 2).
    xor a
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,($4080)
    ld b,32
paint:
    out ($BE),a
    djnz paint
    ld a,$04
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a

    ; Finish no earlier than the second frame. Status bit 7 is the frame interrupt flag.
    in a,($BF)
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame

    call mb_done
done:
    jr done

; The $4000 sweep: every value 0 to 255, its stamp at $4080 and $4081 read back and compared
; relationally with its bit-6 and bit-7 partners. Judges nothing; the CSV does.
sweep4000:
    ld hl,COUNTS
    ld b,64
    xor a
clear_counts:
    ld (hl),a
    inc hl
    djnz clear_counts
    ld (MISM),a

    ld c,0
sweep_next:
    call sweep_body
    inc c
    jr nz,sweep_next

    ; The distinct banks: the per-bank counters that are not zero.
    ld hl,COUNTS
    ld b,64
    ld de,0
distinct_next:
    ld a,(hl)
    or a
    jr z,distinct_skip
    inc de
distinct_skip:
    inc hl
    djnz distinct_next
    ld a,e
    ld (DISTINCT),a
    ret

; One value, held in C. The stamp's two bytes at $4080/$4081 are the bank number and its
; complement, so a complement check and the partner comparisons need no board formula.
sweep_body:
    ld a,c
    ld ($4000),a
    ld a,($4080)
    ld d,a          ; the low stamp byte, or its reverse
    ld a,($4081)
    ld e,a
    ; The stamp's two bytes are complements.
    ld a,d
    cpl
    cp e
    jr z,comp_ok
    ld hl,MISM
    inc (hl)
comp_ok:
    ; Bit 6 is not wired: v and v ^ $40 read the same bank and orientation.
    ld a,c
    and $40
    jr nz,bit6_done
    ld a,c
    or $40
    ld ($4000),a
    ld a,($4080)
    cp d
    jr z,bit6_done
    ld hl,MISM
    inc (hl)
bit6_done:
    ; Bit 7 reverses: v ^ $80 reads the same bank with the stamp's bytes reversed.
    ld a,c
    and $80
    jr nz,bit7_done
    ld a,c
    or $80
    ld ($4000),a
    ld a,($4080)
    ld e,a
    ld a,d
    call rev8
    cp e
    jr z,bit7_done
    ld hl,MISM
    inc (hl)
bit7_done:
    ; Distinct banks: the 128 values with bit 7 clear name banks 0 to 63, twice each.
    ld a,c
    and $80
    jr nz,body_done
    ld hl,COUNTS
    ld e,d
    ld d,0
    add hl,de
    inc (hl)
body_done:
    ret

; A = the eight bits of A reversed, as the board's reversed read does it. Preserves BC, DE.
rev8:
    push bc
    ld b,8
    ld c,0
rev8_loop:
    rrca
    rl c
    djnz rev8_loop
    ld a,c
    pop bc
    ret

.INCLUDE "mailbox.inc"

.MACRO BANK_STAMPS ARGS N
.BANK N SLOT 0
    START_STAMP N
.ENDM

    BANK_STAMPS 1
    BANK_STAMPS 2
    BANK_STAMPS 3
    BANK_STAMPS 4
    BANK_STAMPS 5
    BANK_STAMPS 6
    BANK_STAMPS 7
    BANK_STAMPS 8
    BANK_STAMPS 9
    BANK_STAMPS 10
    BANK_STAMPS 11
    BANK_STAMPS 12
    BANK_STAMPS 13
    BANK_STAMPS 14
    BANK_STAMPS 15
    BANK_STAMPS 16
    BANK_STAMPS 17
    BANK_STAMPS 18
    BANK_STAMPS 19
    BANK_STAMPS 20
    BANK_STAMPS 21
    BANK_STAMPS 22
    BANK_STAMPS 23
    BANK_STAMPS 24
    BANK_STAMPS 25
    BANK_STAMPS 26
    BANK_STAMPS 27
    BANK_STAMPS 28
    BANK_STAMPS 29
    BANK_STAMPS 30
    BANK_STAMPS 31
    BANK_STAMPS 32
    BANK_STAMPS 33
    BANK_STAMPS 34
    BANK_STAMPS 35
    BANK_STAMPS 36
    BANK_STAMPS 37
    BANK_STAMPS 38
    BANK_STAMPS 39
    BANK_STAMPS 40
    BANK_STAMPS 41
    BANK_STAMPS 42
    BANK_STAMPS 43
    BANK_STAMPS 44
    BANK_STAMPS 45
    BANK_STAMPS 46
    BANK_STAMPS 47
    BANK_STAMPS 48
    BANK_STAMPS 49
    BANK_STAMPS 50
    BANK_STAMPS 51
    BANK_STAMPS 52
    BANK_STAMPS 53
    BANK_STAMPS 54
    BANK_STAMPS 55
    BANK_STAMPS 56
    BANK_STAMPS 57
    BANK_STAMPS 58
    BANK_STAMPS 59
    BANK_STAMPS 60
    BANK_STAMPS 61
    BANK_STAMPS 62
    BANK_STAMPS 63
