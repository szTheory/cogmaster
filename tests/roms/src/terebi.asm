; The owned 8 KiB SG-1000 Terebi Oekaki fixture (MIT). A headerless body whose seven signature bytes
; "annakmn" sit at $13B3, so the probe names the board from the bytes alone. The program lives at
; $0000 and reports eight records through the RAM mailbox. It judges nothing: tests/diag/expected.csv
; holds the rows.
;
; Fault prevented: a board that runs the image as ROM-only, so $6000 answers the $FF fill and the
; axis select does nothing; a $6000 write that latches the wrong axis or drops the clamp; a $8000
; that synthesizes the BUSY bit 7 MAME's address-table comment describes; a $A000 that returns 0
; while the pen is up instead of the latched sample; or a 16 KiB page that does not mirror
; $0000-$3FFF at $4000-$7FFF.
;
; Model: a write to $6000 with bit 0 clear latches the Y sample (y - 1 clamped to 0..191, then
; + $20) and with bit 0 set the X sample (x - 1 clamped to 4..251); $8000 reads the pen port only
; (0 touching, 1 up); $A000 reads the latched sample unconditionally; a $A000 write is a no-op
; (MAME sega8_terebi_device, src/devices/bus/sega8/rom.cpp at pin 1d7a454ed79e, BSD-3-Clause). The
; address-table comment describes a BUSY bit 7 and "return 0 when the pen is up"; the code the core
; copies does neither, and both disagreements are named in docs/boards.md.
;
; The tablet's aim and pen are the Light Phaser's: the pen is p1 bit 4 (its trigger) and the axes are
; its absolute aim (x1, y1), driven by --port1 lphaser and an input stream. The aim in a script is
; the 1-based field dot; one record is measured a frame, and the frames after the last let the
; mailbox finish.
;
; Records, value low byte first:
;   01  the byte at $8000 with the pen touching (p1 bit 4 set): 0
;   02  the byte at $8000 with the pen up: 1
;   03  the byte at $A000 after writing $6000 with bit 0 clear, aim y 50: $51
;   04  the byte at $A000 after writing $6000 with bit 0 set, aim x 100: $63
;   05  the byte at $A000 with the pen up: the latched $63, unchanged
;   06  the byte at $A000 after writing $6000 with bit 0 set, aim x 1: the clamp 4
;   07  the byte at $A000 after writing $6000 with bit 0 set, aim x 256: the clamp $FB (251)
;   08  $0000 | $4000 << 8: the 16 KiB page mirror pair
; ROM id 6.

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $2000
.ENDME

.ROMBANKMAP
BANKSTOTAL 1
BANKSIZE $2000
BANKS 1
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 6

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    ld a,ROM_ID
    call mb_init

    ; Frame 1: the mirror pair (input-independent) and the pen touching.
    call wait_frame
    ld a,($0000)
    ld h,a
    ld a,($4000)
    ld l,a
    ld a,$08
    call mb_record
    ld a,($8000)
    ld l,a
    ld h,0
    ld a,$01
    call mb_record

    ; Frame 2: the pen up.
    call wait_frame
    ld a,($8000)
    ld l,a
    ld h,0
    ld a,$02
    call mb_record

    ; Frame 3: the Y sample, then the X sample, on the same aim.
    call wait_frame
    xor a
    ld ($6000),a        ; bit 0 clear: latch the Y sample
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record
    ld a,1
    ld ($6000),a        ; bit 0 set: latch the X sample
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ; Frame 4: the latched sample while the pen is up, with no $6000 write.
    call wait_frame
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$05
    call mb_record

    ; Frame 5: the X clamp at aim 1.
    call wait_frame
    ld a,1
    ld ($6000),a
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$06
    call mb_record

    ; Frame 6: the X clamp at aim 256.
    call wait_frame
    ld a,1
    ld ($6000),a
    ld a,($A000)
    ld l,a
    ld h,0
    ld a,$07
    call mb_record

    call mb_done
idle:
    call wait_frame
    jr idle

; The frame flag on the VDP status port; reading it clears it, so each call returns once a frame.
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

; The seven signature bytes the probe reads, at body offset $13B3.
.ORG $13B3
    .DB "annakmn"

.INCLUDE "mailbox.inc"
