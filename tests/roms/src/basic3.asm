; The owned 32 KiB SC-3000 BASIC Level 3 fixture (MIT). A headerless body whose 29 signature bytes
; sit at $6A20, so the probe names the board from the bytes alone. The program lives at $0000 and
; reports eight records through the RAM mailbox. It judges nothing: tests/diag/expected.csv holds
; the rows.
;
; Fault prevented: a board that runs the image as ROM-only, so $8000-$FFFF answers ROM instead of
; the board's 32 KiB of RAM; a window whose two 16 KiB halves are the console's 2 KiB mirror, so a
; write to $C800 reaches $C000; a window that stops before $FFFF; or an accessor that returns the
; console's work RAM.
;
; Model: ROM at $0000-$7FFF and 32 KiB of cartridge RAM answering $8000-$FFFF, the lower 16 KiB
; through the cartridge read path and the upper 16 KiB in place of the console's own 2 KiB (MAME
; sega8_basic_l3_device, src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e, BSD-3-Clause). MAME's
; own comment is a question and is recorded as its guess: "BASIC Level III cart featured 32K of
; oncart RAM, mapped at 0x8000-0xffff?"; its read and write comments still say 8K while the code
; masks 32 KiB.
;
; Records, value low byte first:
;   01  the byte at $0000: the ROM window's first byte
;   02  the byte at $7FFF: the ROM window's last byte
;   03  $8000 after writing $11 there
;   04  $BFFF after writing $22 there
;   05  $C000 after writing $5A there
;   06  $FFFF after writing $33 there
;   07  $8000 | $C000 << 8: the two halves hold their own bytes, not one shared cell
;   08  $C000 | $C800 << 8 after writing $22 to $C800: $C800 does not reach $C000
; ROM id 4.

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

.DEFINE ROM_ID 4

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    ld a,ROM_ID
    call mb_init

    ; 01: the ROM window's first byte.
    ld a,($0000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record

    ; 02: the ROM window's last byte.
    ld a,($7FFF)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record

    ; 03: the lower half of the RAM window round-trips.
    ld a,$11
    ld ($8000),a
    ld a,($8000)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record

    ; 04: the last byte of the lower half round-trips.
    ld a,$22
    ld ($BFFF),a
    ld a,($BFFF)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ; 05: the upper half round-trips, in place of the console's 2 KiB.
    ld a,$5A
    ld ($C000),a
    ld a,($C000)
    ld l,a
    ld h,0
    ld a,$05
    call mb_record

    ; 06: the window's last byte round-trips.
    ld a,$33
    ld ($FFFF),a
    ld a,($FFFF)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record

    ; 07: $8000 and $C000 are independent, so the halves are not one shared cell.
    ld a,($C000)
    ld h,a
    ld a,($8000)
    ld l,a
    ld a,$07
    call mb_record

    ; 08: a write to $C800 does not reach $C000, so the window is not the console's 2 KiB mirror.
    ld a,$22
    ld ($C800),a
    ld a,($C800)
    ld h,a
    ld a,($C000)
    ld l,a
    ld a,$08
    call mb_record

    call mb_done
spin:
    jr spin

.INCLUDE "mailbox.inc"

; The ROM window's last byte.
.ORG $7FFF
    .DB $5A

; The 29 signature bytes the probe reads.
.ORG $6A20
    .DB "SC-3000 BASIC Level 3 ver 1.0"
