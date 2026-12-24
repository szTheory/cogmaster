; The owned 64 KiB SG-1000 Card Catcher fixture (MIT). A two-bank image whose card window
; answers the first bank and whose $8000-$BFFF window answers $FF. The program lives at
; $0000 in bank 0 and reports eight records through the RAM mailbox. It judges nothing:
; tests/diag/expected.csv holds the rows.
;
; Fault prevented: a board that runs the image as ROM-only, so $8000-$BFFF answers the
; image's second bank instead of $FF; a card window that stops before $7FFF; a register
; that latches a write below $8000 or in $8000-$BFFF; or a board that shadows the
; console's work RAM at $C000.
;
; Model: a passthrough with $0000-$7FFF from the card and $8000-$BFFF reading $FF; there is
; no register and a write below $8000 is a logged error in MAME, not a latch (MAME
; src/devices/bus/sega8/ccatch.cpp at pin 1d7a454ed79e, BSD-3-Clause). The image is 64 KiB
; so a ROM-only map would answer image bytes at $8000-$BFFF; a card of 32 KiB or less could
; not tell the two maps apart.
;
; Bank 1 (image $8000-$FFFF) is not reachable through the board. Its $0000 carries a stamp,
; so a 48 KiB slice of the same bytes, which probes ROM-only, answers that stamp at $8000
; where the board answers $FF. Its $7FFF is the image's last byte, a top-of-image marker.
;
; Records, value low byte first:
;   01  the byte at $0000: the card window's first byte
;   02  the byte at $7FFF: the card window's last byte
;   03  the byte at $8000: $FF on the board
;   04  the byte at $A000: $FF
;   05  the byte at $BFFF: $FF
;   06  the byte at $0000 after writing $00 there: the image, unchanged
;   07  the byte at $8000 after writing $00 there: $FF, unchanged
;   08  the byte at $C000 after writing $A5 there: the console's work RAM
; ROM id 3.

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 2
BANKSIZE $8000
BANKS 2
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 3

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    ld a,ROM_ID
    call mb_init

    ; 01: the card window's first byte.
    ld a,($0000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record

    ; 02: the card window's last byte.
    ld a,($7FFF)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record

    ; 03-05: the $8000-$BFFF window reads $FF.
    ld a,($8000)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record

    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ld a,($BFFF)
    ld l,a
    ld h,0
    ld a,$05
    call mb_record

    ; 06: a write below $8000 changes nothing.
    xor a
    ld ($0000),a
    ld a,($0000)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record

    ; 07: a write to $8000-$BFFF changes nothing.
    xor a
    ld ($8000),a
    ld a,($8000)
    ld l,a
    ld h,0
    ld a,$07
    call mb_record

    ; 08: $C000 is the console's work RAM and round-trips.
    ld a,$A5
    ld ($C000),a
    ld a,($C000)
    ld l,a
    ld h,0
    ld a,$08
    call mb_record

    call mb_done
spin:
    jr spin

.INCLUDE "mailbox.inc"

; The card window's last byte.
.ORG $7FFF
    .DB $5A

; The second bank is not reachable through the board. Its first byte is the stamp a 48 KiB
; ROM-only slice answers at $8000; its last byte is the image's top-of-image marker.
.BANK 1 SLOT 0
.ORG $0000
    .DB $C7
.ORG $7FFF
    .DB $3C
