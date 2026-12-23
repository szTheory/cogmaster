; The owned 4 MiB Megacart fixture (MIT). A 128-bank image whose every 32 KiB
; block carries a stamp, so the guest can read which block and which EPROM half
; the cartridge's I/O latch selected. The program has two paths. With no button
; held it sweeps all 256 latch values, reads the stamps and reports aggregates
; through the RAM mailbox. With button 1 or button 2 held at power-on it runs a
; two-entry menu that selects block 0 (button 1) or block 64 (button 2) and
; draws the selected block's stamp. It judges nothing: tests/diag/expected.csv
; holds the sweep rows and the runner pins hold the menu frames.
;
; Fault prevented: a latch, a block formula or a 32 KiB window that is right for
; one value and wrong for another; a power-on block other than 127; a D5 bit that
; moves the block; a D6 bit that does not add 32; or a D7 bit that does not flip
; the EPROM half. Every block is read back through its own stamp, so a wrong
; block reads another block's number rather than a constant. The menu adds a
; selection that draws the wrong block, a latch value that selects block 32
; where the button meant block 64, and a display-off menu that passes vacuously.
;
; Model: the block is (latch & $1F) | ((latch & $C0) >> 1), so D4-D0 are the low
; five block bits, D6 is A20 and D7 selects the EPROM half; D5 is unused. Power-on
; selects block 127, the top 32 KiB of the second half (MAME
; src/devices/bus/sega8/rom.cpp at the pinned commit, BSD-3-Clause; the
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
; Both paths copy their code to work RAM at $C200 first, because a latch write
; replaces $0000-$7FFF and would otherwise pull the code out from under itself.
; The sweep reports through the mailbox at $C100-$C1FF. The menu saves the pad
; byte at $C1FE and calls no mailbox routine after the latch write. Every
; absolute reference in a copied block is written in the work-RAM form
; (label - base + $C200), so it runs at the copy's address. The one reference
; inside mailbox.inc, mb_init's "ld hl,mb_magic", still reads the ROM copy at
; $02xx; that is correct because mb_init runs before the first latch write, while
; block 127 is still selected.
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
; The copy's address: the board's 32 KiB RAM on a Megacart (the console's 2 KiB is shadowed), above the mailbox.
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
    ; The SC-3000 PPI row 7 answers the pads before any write. Bit 4 is pad 1
    ; button 1 and bit 5 is button 2, both active low; invert and mask them.
    in a,($DC)
    cpl
    and $30
    ; A held button selects a block and draws it; no button runs the sweep.
    jp nz,menu_entry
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

; The two-entry menu. The trampoline reaches menu_entry only when a button was
; held at power-on, with A holding the inverted, masked pad byte. The ROM side
; saves that byte, copies menu_start..menu_end to work RAM and jumps there; the
; latch is never written from ROM. Everything from the latch write on runs from
; $C200, which the latch does not replace.
menu_entry:
    ld ($C1FE),a
    ld hl,menu_start
    ld de,RAMBASE
    ld bc,menu_end - menu_start
    ldir
    jp RAMBASE

; Runs at $C200. Sets up the VDP, draws a fixed two-entry legend, writes the
; latch, then draws the selected block's stamp and spins. The SC-3000's VDP is
; a TMS9918A, so this is Graphics I: patterns at $0000, colours at $2000, names
; at $3800, sprites at $3F00 (tests/roms/src/legacy_modes.asm's SG values).
menu_start:
    ld sp,$DFF0
    ; Tiles: tile 0 empty (black) and tile 1 filled (white), copied with the code.
    xor a
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld hl,menu_tiles - menu_start + RAMBASE
    ld b,16
    ld c,$BE
    otir
    ; Colour table: names 0-7 share one byte, white foreground on black.
    xor a
    out ($BF),a
    ld a,$60
    out ($BF),a
    ld a,$F1
    out ($BE),a
    ; The name table at $3800 is all tile 0 (empty); Graphics I names are one
    ; byte each, 32 to a row.
    xor a
    out ($BF),a
    ld a,$78
    out ($BF),a
    ld bc,768
menu_clear_names:
    xor a
    out ($BE),a
    dec bc
    ld a,b
    or c
    jr nz,menu_clear_names
    ; Entry 1 legend: eight filled names on row 0.
    xor a
    out ($BF),a
    ld a,$78
    out ($BF),a
    ld b,8
    call menu_filled - menu_start + RAMBASE
    ; Entry 2 legend: sixteen filled names on row 1 ($3820).
    ld a,$20
    out ($BF),a
    ld a,$78
    out ($BF),a
    ld b,16
    call menu_filled - menu_start + RAMBASE
    ; Terminate the sprite attribute list at $3F00.
    xor a
    out ($BF),a
    ld a,$7F
    out ($BF),a
    ld a,$D0
    out ($BE),a
    ; Registers R2 to R10, then R0 (Graphics I) and R1 with the display on.
    ld hl,menu_regs - menu_start + RAMBASE
    ld b,9
    ld c,$82
menu_regs_loop:
    ld a,(hl)
    out ($BF),a
    ld a,c
    out ($BF),a
    inc hl
    inc c
    djnz menu_regs_loop
    xor a
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$81
    out ($BF),a
    ; Reduce the saved pad byte to the board's latch: bit 4 (button 1) selects
    ; block 0 and bit 5 (button 2) selects block 64. The board maps latch $40 to
    ; block 32 and $80 to block 64 (src/mapper.c), so $80 is derived from bit 5
    ; and the masked pad byte is never passed through as the latch: $20 would
    ; select block 0 and $40 block 32, not block 64.
    ld a,($C1FE)
    and $20
    add a,a
    add a,a
    out ($E0),a
    ; The latch replaced $0000-$7FFF. Read the selected block's stamp at $0100
    ; and draw its eight bits, most significant first, on name-table row 4
    ; ($3880): a filled name for 1 and an empty name for 0.
    ld a,($0100)
    ld (menu_stamp - menu_start + RAMBASE),a
    ld a,$80
    out ($BF),a
    ld a,$78
    out ($BF),a
    ld b,8
    ld a,(menu_stamp - menu_start + RAMBASE)
menu_stamp_bits:
    rlca
    ld d,a
    ld a,0
    adc a,0
    out ($BE),a
    ld a,d
    djnz menu_stamp_bits
menu_spin:
    jr menu_spin

; Writes B filled names (tile 1) at the current VRAM write address.
menu_filled:
    ld a,1
    out ($BE),a
    djnz menu_filled
    ret

; R2 to R10: names $3800, colours $2000, patterns $0000, sprites $3F00,
; sprite patterns $1800, backdrop 11, no scroll, no line interrupt.
menu_regs:
    .DB $0E,$80,$00,$7E,$03,$0B,$00,$00,$FF
menu_tiles:
    .DSB 8, 0
    .DSB 8, $FF
menu_stamp:
    .DB 0
menu_end:

; The image's last byte: the top-of-image marker the $FF latch reads.
.BANK 127 SLOT 0
.ORG $7FFF
    .DB $A5
