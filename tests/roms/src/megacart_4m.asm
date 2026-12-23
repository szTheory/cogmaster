; The owned 4 MiB Megacart fixture (MIT). A 128-bank image whose every 32 KiB
; block carries a stamp, so the guest can read which block and which EPROM half
; the cartridge's I/O latch selected. The program sweeps all 256 latch values,
; reads the stamps and reports aggregates through the RAM mailbox. It judges
; nothing: tests/diag/expected.csv holds the rows.
;
; Fault prevented: a latch, a block formula or a 32 KiB window that is right for
; one value and wrong for another; a power-on block other than 127; a D5 bit that
; moves the block; a D6 bit that does not add 32; or a D7 bit that does not flip
; the EPROM half. Every block is read back through its own stamp, so a wrong
; block reads another block's number rather than a constant.
;
; Model: the block is (latch & $1F) | ((latch & $C0) >> 1), so D4-D0 are the low
; five block bits, D6 is A20 and D7 selects the EPROM half; D5 is unused. Power-on
; selects block 127, the top 32 KiB of the second half (MAME
; src/devices/bus/sega8/sega8_slot.cpp at the pinned commit, BSD-3-Clause; the
; vendor statement at sc3000-multicart.com/megacart.htm). The bit order is the
; project's pinned model, not a value a document spells out.
;
; Layout of every 32 KiB block I: $0000 holds I as a byte, $0001 holds JP $0200,
; and $0100 holds a 16-byte stamp: I, its complement, the EPROM half I >> 6, and
; the 12 text bytes "cogmaster 4m" plus a NUL. Block 127's $7FFF holds $A5, the
; image's last byte, so a top-of-image read is distinguishable from the $FF fill
; a read past the image returns. Only block 127's $0000 is ever executed: $7F is
; LD A,A, a harmless one-byte no-op, and the JP at $0001 follows it.
;
; The sweep runs from work RAM at $C200, copied there first, because a latch
; write replaces $0000-$7FFF and would otherwise pull the code out from under
; itself. The mailbox at $C100-$C1FF stays clear. Every absolute reference in the
; copied block is written in the work-RAM form (label - sweep_start + $C200), so
; it runs at the copy's address. The one reference inside mailbox.inc, mb_init's
; "ld hl,mb_magic", still reads the ROM copy at $02xx; that is correct because
; mb_init runs before the first latch write, while block 127 is still selected.
;
; Records, value low byte first:
;   01  the byte at $0000 before the first latch write: the power-on block
;   02  the values whose block/complement stamp disagrees or whose v ^ $20
;       partner reads a different block
;   03  1 when latch $40 adds 32 to the block for every value, else 0
;   04  1 when latch $80 flips the EPROM-half byte for every value, else 0
;   05  the number of distinct blocks the 256 values reach
;   06  the number of values whose stamp names EPROM half 0
;   07  the number of values whose stamp names EPROM half 1
;   08  the byte at $7FFF while the latch reads $FF: the $A5 top-of-image marker
; ROM id 1.

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 128
BANKSIZE $8000
BANKS 128
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 1
; The copy's address: the console's 2 KiB work RAM, above the mailbox.
.DEFINE RAMBASE $C200

; Every block: its number at the reset vector, a JP to the trampoline, and the
; stamp. The image is exactly 128 x 32 KiB.
.REPT 128 INDEX I
.BANK I SLOT 0
.ORG $0000
    .DB I
.ORG $0001
    jp $0200
.ORG $0100
    .DB I, $FF-I, I >> 6, "cogmaster 4m", 0
.ENDR

; Bank 127 holds the trampoline and the sweep. Power-on selects block 127, so
; the reset vector's JP lands here.
.BANK 127 SLOT 0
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
    ld b,128
    xor a
clear_counts:
    ld (hl),a
    inc hl
    djnz clear_counts
    ld (d5_mism - sweep_start + RAMBASE),a
    ld (half0 - sweep_start + RAMBASE),a
    ld (half1 - sweep_start + RAMBASE),a
    inc a
    ld (d6_ok - sweep_start + RAMBASE),a
    ld (d7_ok - sweep_start + RAMBASE),a

    ; The mailbox first: its magic copy reads the ROM image, so it must run
    ; while block 127 is still selected.
    ld a,ROM_ID
    call mb_init - sweep_start + RAMBASE

    ; The power-on block, read before the first latch write.
    ld a,($0000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record - sweep_start + RAMBASE

    ; One OUT per value, 0 through 255, with every relational check folded in.
    ; The body is a subroutine so the driver's backward branch stays in range;
    ; the body keeps C, the value, and touches only A, B, D, E, H and L.
    ld c,0
sweep_next:
    call sweep_body - sweep_start + RAMBASE
    inc c
    jr nz,sweep_next

    ; The last value is $FF, so the latch already reads $FF: the image's last
    ; byte is the top-of-image marker, not a stamp and not the $FF fill.
    ld a,($7FFF)
    ld (top - sweep_start + RAMBASE),a

    ld a,(d5_mism - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record - sweep_start + RAMBASE

    ld a,(d6_ok - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record - sweep_start + RAMBASE

    ld a,(d7_ok - sweep_start + RAMBASE)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record - sweep_start + RAMBASE

    ; The distinct blocks: the per-block counters that are not zero.
    ld hl,counts - sweep_start + RAMBASE
    ld b,128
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
    ; The stamp's own complement must agree with its block number.
    ld a,($0101)
    ld b,a
    ld a,(block - sweep_start + RAMBASE)
    add a,b
    cp $FF
    jr z,stamp_ok
    ld hl,d5_mism - sweep_start + RAMBASE
    inc (hl)
stamp_ok:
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
    ; D6 is A20: v | $40 must read the block 32 higher.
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
    ; D7 selects the half: v | $80 must flip the stamp's half byte.
    ld a,c
    and $80
    jr nz,d7_pair
    ld a,c
    and $7F
    ld hl,d7_last - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    ld a,($0102)
    ld (hl),a
    jr d7_done
d7_pair:
    ld a,c
    and $7F
    ld hl,d7_last - sweep_start + RAMBASE
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl)
    xor 1
    ld b,a
    ld a,($0102)
    cp b
    jr z,d7_done
    xor a
    ld (d7_ok - sweep_start + RAMBASE),a
d7_done:
    ret

; The tables and flags, copied with the code; the copy brings them in zeroed.
counts:
    .DSB 128, 0
d5_last:
    .DSB 32, 0
d6_last:
    .DSB 64, 0
d7_last:
    .DSB 128, 0
d5_mism:
    .DB 0
half0:
    .DB 0
half1:
    .DB 0
d6_ok:
    .DB 0
d7_ok:
    .DB 0
block:
    .DB 0
top:
    .DB 0

.INCLUDE "mailbox.inc"

sweep_end:

; The image's last byte: the top-of-image marker the $FF latch reads.
.BANK 127 SLOT 0
.ORG $7FFF
    .DB $A5
