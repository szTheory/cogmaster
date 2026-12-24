; The owned 2 MiB MkII Multicart fixture (MIT). A 64-bank image whose every 32 KiB
; block carries a stamp, so the guest can read which block and which EPROM half the
; cartridge's I/O latch selected. The program lives in block 63 (the power-on block):
; it copies a sweep body to the board's 32 KiB RAM at $C200, then sweeps all 256
; latch values, reads the stamps and reports aggregates through the RAM mailbox. It
; judges nothing: tests/diag/expected.csv holds the rows.
;
; Fault prevented: a latch, a block formula or a 32 KiB window that is right for one
; value and wrong for another; a power-on block other than 63; a D7 that acts as an
; address bit instead of the latch enable; a D5 that moves the block; a D6 that does
; not add 32; or a half byte that names the wrong EPROM. Every block is read back
; through its own stamp, so a wrong block reads another block's number rather than a
; constant.
;
; Model: a write to $E0-$FF loads the 74LS373 latch. D7 is the latch enable, not an
; address bit: with D7 clear the block is 63 whatever D0-D6 say; with D7 set, D4-D0
; are A15-A19 and D6 selects the EPROM half, so the block is (D & $1F) | (D & $40 ?
; $20 : 0), and D5 is not connected. Power-on leaves the latch with all bits set, so
; the block is $FF = 63, the top 32 KiB of the second EPROM (MAME
; src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e, BSD-3-Clause; the board
; designer's manual SC3000Multicart_User_Manual_v1_01c.pdf V1.01 pp.15-16 prints the
; same Q0-Q7 table and its worked examples agree).
;
; Layout of every 32 KiB block I: $0000 holds I as a byte, $0001 holds JP $0200, and
; $0100 holds a 16-byte stamp: I, its complement, the EPROM half I >> 5, and the 12
; text bytes "cogmaster mc" plus a NUL. Block 63's $7FFF holds $5A, the image's last
; byte, so a top-of-image read is distinguishable from the $FF fill a read past the
; image returns. Only block 63's $0000 is ever executed: $3F is CCF, a harmless
; one-byte flag instruction, and the JP at $0001 follows it.
;
; The program copies itself to work RAM at $C200 before the first latch write,
; because a latch write replaces $0000-$7FFF and would pull the code out from under
; itself (the manual says the same: "This code MUST be executed from RAM"). The
; sweep reports through the mailbox at $C100-$C1FF. Every absolute reference in the
; copied block is written in the work-RAM form (label - base + $C200), so it runs at
; the copy's address. The one reference inside mailbox.inc, mb_init's "ld hl,mb_magic",
; still reads the ROM copy at $02xx; that is correct because mb_init runs before the
; first latch write, while block 63 is still selected.
;
; The body is a called subroutine because the 256-value body exceeds the Z80's 8-bit
; relative branch range and an absolute JP would not relocate to the $C200 copy; the
; shape follows tests/roms/src/megacart_4m.asm.
;
; Records, value low byte first:
;   01  the byte at $0000 before the first latch write: the power-on block
;   02  the count of the 128 D7-clear values whose stamp is not block 63
;   03  the count of D5-pair (v, v ^ $20) disagreements
;   04  1 when D6 adds 32 for every D7-set value, else 0
;   05  the number of distinct blocks the 256 values reach
;   06  the number of values whose stamp names EPROM half 0
;   07  the number of values whose stamp names EPROM half 1
;   08  the byte at $7FFF while the latch reads $FF: the $5A top-of-image marker
; ROM id 2.

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 64
BANKSIZE $8000
BANKS 64
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 2
; The copy's address: the board's 32 KiB RAM on a Multicart (the console's 2 KiB is shadowed), above the mailbox.
.DEFINE RAMBASE $C200

; Every block: its number at the reset vector, a JP to the trampoline, and the
; stamp. The image is exactly 64 x 32 KiB.
.REPT 64 INDEX I
.BANK I SLOT 0
.ORG $0000
    .DB I
.ORG $0001
    jp $0200
.ORG $0100
    .DB I, $FF-I, I >> 5, "cogmaster mc", 0
.ENDR

; Bank 63 holds the trampoline and the sweep. Power-on selects block 63, so the
; reset vector's JP lands here.
.BANK 63 SLOT 0
.ORG $0200
trampoline:
    di
    ld sp,$DFF0
    ld hl,sweep_start
    ld de,RAMBASE
    ld bc,sweep_end - sweep_start
    ldir
    jp RAMBASE

; The program that runs from work RAM at $C200. Only relative jumps and label
; differences are used, so it assembles here and runs there unchanged.
sweep_start:
    ld sp,$DFF0
    ; The per-block counters start clean, independent of the RAM's power-on state.
    ld hl,counts - sweep_start + RAMBASE
    ld b,64
    xor a
clear_counts:
    ld (hl),a
    inc hl
    djnz clear_counts
    ld (d5_mism - sweep_start + RAMBASE),a
    ld (d7_bad - sweep_start + RAMBASE),a
    ld (half0 - sweep_start + RAMBASE),a
    ld (half1 - sweep_start + RAMBASE),a
    inc a
    ld (d6_ok - sweep_start + RAMBASE),a

    ; The mailbox first: its magic copy reads the ROM image, so it must run while
    ; block 63 is still selected.
    ld a,ROM_ID
    call mb_init - sweep_start + RAMBASE

    ; The power-on block, read before the first latch write.
    ld a,($0000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record - sweep_start + RAMBASE

    ; One OUT per value, 0 through 255, with every relational check folded in.
    ; The body is a subroutine so the driver's backward branch stays in range; the
    ; body keeps C, the value, and touches only A, B, D, E, H and L.
    ld c,0
sweep_next:
    call sweep_body - sweep_start + RAMBASE
    inc c
    jr nz,sweep_next

    ; The last value is $FF, so the latch already reads $FF: the image's last byte
    ; is the top-of-image marker, not a stamp and not the $FF fill.
    ld a,($7FFF)
    ld (top - sweep_start + RAMBASE),a

    ld a,(d7_bad - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record - sweep_start + RAMBASE

    ld a,(d5_mism - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record - sweep_start + RAMBASE

    ld a,(d6_ok - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record - sweep_start + RAMBASE

    ; The distinct blocks: the per-block counters that are not zero.
    ld hl,counts - sweep_start + RAMBASE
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
    ld h,d
    ld l,e
    ld a,$05
    call mb_record - sweep_start + RAMBASE

    ld a,(half0 - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record - sweep_start + RAMBASE

    ld a,(half1 - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$07
    call mb_record - sweep_start + RAMBASE

    ld a,(top - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$08
    call mb_record - sweep_start + RAMBASE

    call mb_done - sweep_start + RAMBASE
spin:
    jr spin

; One latch value: C holds it. Every check is relational against the stamps.
sweep_body:
    ld a,c
    out ($E0),a
    ld a,($0100)
    ld (block - sweep_start + RAMBASE),a
    ; counts[block]++
    ld hl,counts - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    inc (hl)
    ; D7 is the enable: a D7-clear value must read block 63 whatever D0-D6 say.
    ld a,c
    and $80
    jr z,d7_clear
    ; D6 is the half select: a D7-set value and its D6 partner differ by 32.
    ld a,c
    and $40
    jr nz,d6_pair
    ld a,c
    and $3F
    ld hl,d6_last - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    ld a,(block - sweep_start + RAMBASE)
    ld (hl),a
    jr d6_done
d6_pair:
    ld a,c
    and $3F
    ld hl,d6_last - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl)
    add a,32
    ld b,a
    ld a,(block - sweep_start + RAMBASE)
    cp b
    jr z,d6_done
    xor a
    ld (d6_ok - sweep_start + RAMBASE),a
d6_done:
    jr d7_checked
d7_clear:
    ld a,(block - sweep_start + RAMBASE)
    cp $3F
    jr z,d7_checked
    ld hl,d7_bad - sweep_start + RAMBASE
    inc (hl)
d7_checked:
    ; The EPROM-half byte.
    ld a,($0102)
    or a
    jr nz,half_one
    ld hl,half0 - sweep_start + RAMBASE
    inc (hl)
    jr half_done
half_one:
    ld hl,half1 - sweep_start + RAMBASE
    inc (hl)
half_done:
    ; D5 is unused: v and v ^ $20 must read the same block.
    ld a,c
    and $20
    jr nz,d5_pair
    ld a,c
    and $1F
    ld hl,d5_last - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    ld a,(block - sweep_start + RAMBASE)
    ld (hl),a
    jr d5_done
d5_pair:
    ld a,c
    and $1F
    ld hl,d5_last - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    ld a,(block - sweep_start + RAMBASE)
    cp (hl)
    jr z,d5_done
    ld hl,d5_mism - sweep_start + RAMBASE
    inc (hl)
d5_done:
    ret

; The tables and flags, copied with the code; the copy brings them in zeroed.
counts:
    .DSB 64, 0
d5_last:
    .DSB 32, 0
d6_last:
    .DSB 64, 0
d5_mism:
    .DB 0
d7_bad:
    .DB 0
half0:
    .DB 0
half1:
    .DB 0
d6_ok:
    .DB 0
block:
    .DB 0
top:
    .DB 0

.INCLUDE "mailbox.inc"

sweep_end:

; The image's last byte: the top-of-image marker the $FF latch reads.
.BANK 63 SLOT 0
.ORG $7FFF
    .DB $5A
