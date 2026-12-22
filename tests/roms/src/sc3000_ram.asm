; Owned headerless SC-3000 work-RAM mirror fixture (MIT). A Z80 program that writes a distinct
; byte to each of the eight $800-apart bases, reads each back immediately, then reads base 0
; after the last write and the second KiB's first byte through $CC00. It judges nothing:
; tests/diag/expected.csv holds the closed-form rows for the SC-3000 and for the SG-1000 control.
;
; Fault prevented: an SC-3000 whose work RAM is 1 KiB, whose 2 KiB block is split, or whose
; mirror period is wrong, so a game's second KiB and its mirror writes land on the wrong bytes.
; The same image run as SG-1000 must read $B1 at $C000, because every one of its addresses masks
; to offset 0 under the 1 KiB ram_mask 0x3FF.
;
; Model (preparation SC3000-MACHINE section 4; MAME src/mame/sega/sg1000.cpp
; map(0xc000, 0xc7ff).mirror(0x3800) at pin 1d7a454ed79e): the 2 KiB SRAM decodes A0-A10 only, so
; $C000-$C7FF is one contiguous block and $C800-$FFFF repeats it every 2 KiB. The SG-1000 is the
; same circuit with a 1Kx8 chip.
;
; Mailbox records: 01-08 the immediate read-back of $C000, $C800, $D000, $D800, $E000, $E800,
; $F000 and $F800; 09 $C000 after the last write; 0A $CC00 after $B1 is written at $C400; 0B
; $C000 after that write. ROM id 1.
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

.DEFINE ROM_ID 1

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

    ; Each base gets its own byte and is read back before the next write, so each record proves
    ; that base's own decode. On the SG-1000 every one of these addresses masks to offset 0, so
    ; the same reads still return the byte just written.
    ld a,$10
    ld ($C000),a
    ld a,($C000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record

    ld a,$11
    ld ($C800),a
    ld a,($C800)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record

    ld a,$12
    ld ($D000),a
    ld a,($D000)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record

    ld a,$13
    ld ($D800),a
    ld a,($D800)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ld a,$14
    ld ($E000),a
    ld a,($E000)
    ld l,a
    ld h,0
    ld a,$05
    call mb_record

    ld a,$15
    ld ($E800),a
    ld a,($E800)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record

    ld a,$16
    ld ($F000),a
    ld a,($F000)
    ld l,a
    ld h,0
    ld a,$07
    call mb_record

    ld a,$17
    ld ($F800),a
    ld a,($F800)
    ld l,a
    ld h,0
    ld a,$08
    call mb_record

    ; Base 0 after the last write holds the byte written at $F800, proving all eight alias
    ; offset 0. On the SG-1000 it is the same byte for the same reason.
    ld a,($C000)
    ld l,a
    ld h,0
    ld a,$09
    call mb_record

    ; The second KiB: $B1 at $C400 is offset $400, so $CC00 reads it back on the SC-3000 while
    ; $C000 keeps the last aliased byte. On the SG-1000 both mask to offset 0, so both read $B1.
    ld a,$B1
    ld ($C400),a
    ld a,($CC00)
    ld l,a
    ld h,0
    ld a,$0A
    call mb_record
    ld a,($C000)
    ld l,a
    ld h,0
    ld a,$0B
    call mb_record

    call mb_done
done:
    jr done

.INCLUDE "mailbox.inc"
