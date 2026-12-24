; The owned 32 KiB SC-3000 Music Editor fixture (MIT). A headerless body whose "PIANO" signature
; sits at $0841, so the probe names the board from the bytes alone. The program lives at $0000 and
; reports eight records through the RAM mailbox. It judges nothing: tests/diag/expected.csv holds
; the rows.
;
; Fault prevented: an 8 KiB window that is read-only, that stops before $9FFF, or that reaches
; $A000-$BFFF; a window that masks by the console's 2 KiB instead of its own 8 KiB; a board that
; shadows the console's work RAM at $C000-$FFFF; or a ROM arm that answers $FF above the image
; instead of mirroring it.
;
; Model: 8 KiB of read/write RAM at $8000-$9FFF with the ROM above it. The ROM is a modulo mirror,
; MAME's m_rom[offset % m_rom_size], so a 32 KiB body's $A000-$BFFF reads offsets $2000-$3FFF (the
; second 8 KiB of its first 16 KiB). The 2 KiB MAME places at $C000-$C3FF is deliberately not
; installed, because MAME's own source asks "or should it simply go to the 2K of SC3000 RAM???";
; the console's own 2 KiB keeps $C000-$FFFF (MAME sega8_music_editor_device,
; src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e, BSD-3-Clause).
;
; Records, value low byte first:
;   01  the byte at $0000: the ROM window's first byte
;   02  the byte at $A000: the image's offset $2000 (the second 8 KiB of its first 16 KiB)
;   03  $8000 after writing $11 there
;   04  $9FFF after writing $22 there
;   05  $8000 | $8800 << 8 after writing $11 and $5A: the window masks by 8 KiB, not 2 KiB
;   06  $A000 after writing $00 there: still the image, so the ROM window is not RAM
;   07  $C000 after writing $5A there: the console's own work RAM
;   08  $C000 | $C800 << 8 after writing $22 to $C800: the console's 2 KiB mirrors, so both read $22
; ROM id 5.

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

.DEFINE ROM_ID 5

.BANK 0 SLOT 0
.ORG $0000
    di
    ; The mailbox sits at $C100-$C1FF inside the console's 2 KiB mirror, so the stack is kept in
    ; $C000-$C07F and never grows into it.
    ld sp,$C080
    ld a,ROM_ID
    call mb_init

    ; 01: the ROM window's first byte.
    ld a,($0000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record

    ; 02: the image's offset $2000, the second 8 KiB of its first 16 KiB, reached at $A000.
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record

    ; 03: the window's first byte round-trips.
    ld a,$11
    ld ($8000),a
    ld a,($8000)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record

    ; 04: the window's last byte round-trips.
    ld a,$22
    ld ($9FFF),a
    ld a,($9FFF)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ; 05: $8000 and $8800 are independent, so the window masks by 8 KiB and not the console's 2 KiB.
    ld a,$5A
    ld ($8800),a
    ld a,($8800)
    ld h,a
    ld a,($8000)
    ld l,a
    ld a,$05
    call mb_record

    ; 06: a write to $A000 changes nothing: the ROM window is not RAM.
    xor a
    ld ($A000),a
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record

    ; 07: $C000 is the console's own work RAM and round-trips.
    ld a,$5A
    ld ($C000),a
    ld a,($C000)
    ld l,a
    ld h,0
    ld a,$07
    call mb_record

    ; 08: $C800 mirrors $C000, so the console's 2 KiB still answers there.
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

; The image's offset $2000 begins here, the second 8 KiB of its first 16 KiB, so $A000 answers this
; byte through the modulo mirror.
.ORG $2000
    .DB $C7

; The 5 signature bytes the probe reads.
.ORG $0841
    .DB "PIANO"
