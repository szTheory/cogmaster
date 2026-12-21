; An owned, synthetic 1 KiB Game Gear BIOS, one bank of $0400 bytes, built only and never
; committed or packaged.
;
; Fault prevented: the Game Gear license-screen boot and the no-cartridge lock-up resting on
; evidence that cannot be shipped. This image is written from the documented boot flow alone
; (the $3E bit-3 split and the hand-off value $A8 in SMS-SYSTEM section 3, the Mode 4 register
; table and the frame flag in SMS-VDP section 2.6), carries its own marker text and no Sega logo,
; header text or byte of a real dump. The MIT licence of this repository covers the source; see
; LICENSE.
;
; The image proves both documented cases because it branches on the header it reads:
;   1. clears the RAM mailbox, marks it running ($80), records its ROM id, clears a frame flag,
;      then draws a two-colour checkerboard through VRAM, the name table and CRAM with the
;      display still off, so the picture is the fixture's own and not a blank screen.
;   2. reads $7FF0 into HDR_BYTE and compares the eight bytes there with "TMR SEGA".
;   3. on a match: records 01 with the header byte, turns the display on (R1 bit 6), waits eight
;      frame flags so the license screen is visible, records 02 with the hand-off value $A8, then
;      loads $A8 and jumps to the image's last two bytes.
;   4. with no match: records 01 with the byte read ($FF on an empty board), records 02 with zero
;      because the display was never enabled, writes done ($00) and the CRC through mb_done, then
;      loops forever with the display off.
;   5. the image ends at $03FE with out ($3E),a: the $3E latch recomputes the map on the very next
;      fetch, so the fetch after this write is already the cartridge's entry at $0400. A trailing
;      jump to $0000 would itself be fetched from the cartridge fill and the hand-off would never
;      reach the cartridge's code (SMS-SYSTEM section 3).

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $400
.ENDME
.ROMBANKMAP
BANKSTOTAL 1
BANKSIZE $400
BANKS 1
.ENDRO
.EMPTYFILL $FF

.DEFINE ROM_ID 25
.DEFINE HDR_BYTE $C200
.DEFINE HANDOFF $A8

.BANK 0 SLOT 0
.ORG 0
    di
    jp start
; The non-maskable interrupt (Pause) returns at once: the image never enables interrupts.
.ORG $66
    retn
; The marker: owned text, so nobody mistakes this image for firmware.
.ORG $100
    .DB "COGMASTER GG SYNTHETIC BIOS, NOT A BIOS"
.ORG $140
start:
    ld sp,$DFF0
    ld a,ROM_ID
    call mb_init
    ; Clear a frame flag the VDP may already have raised, then count frames from here.
    in a,($BF)
    call draw_screen
    ; The header probe: read the first byte, then compare all eight with the signature.
    ld a,($7FF0)
    ld (HDR_BYTE),a
    ld hl,$7FF0
    ld de,tmr_sega
    ld b,8
hdr_cmp:
    ld a,(de)
    cp (hl)
    jp nz,nocart
    inc hl
    inc de
    djnz hdr_cmp
    ; A cartridge answered: record the header byte, then show the license screen.
    ld a,(HDR_BYTE)
    ld h,0
    ld l,a
    ld a,1
    call mb_record
    ; R1 bit 6 turns the display on over the picture already in VRAM.
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a
    ld b,8
lic_loop:
    call wait_frame
    djnz lic_loop
    ; Record the hand-off value, then load it and jump to the last two bytes.
    ld a,HANDOFF
    ld h,0
    ld l,a
    ld a,2
    call mb_record
    ld a,HANDOFF
    jp handoff_out
nocart:
    ; No cartridge: record the byte read ($FF on an empty board), then zero because the
    ; display was never enabled, seal the mailbox and lock up with the display off.
    ld a,(HDR_BYTE)
    ld h,0
    ld l,a
    ld a,1
    call mb_record
    ld a,2
    ld hl,0
    call mb_record
    call mb_done
nocart_loop:
    jr nocart_loop

; Reads the status port until the frame flag is set; the read clears it (SMS-VDP section 2.6).
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

; R0 mode 4, R1 display off, R2 name table $3800, R3 palette 0, R4 sprite patterns $2000,
; R5 sprite attributes $3F00, R6 sprite generators $2000, R7 backdrop CRAM entry 17.
draw_screen:
    ld hl,reg_table
    ld b,reg_table_end - reg_table
    ld c,0
reg_loop:
    ld a,(hl)
    out ($BF),a
    inc hl
    ld a,c
    or $80
    out ($BF),a
    inc c
    djnz reg_loop
    ; CRAM entry 0 black, entry 1 white, entry 17 (the backdrop) black.
    xor a
    out ($BF),a
    ld a,$C0
    out ($BF),a
    xor a
    out ($BE),a
    ld a,$3F
    out ($BE),a
    ld a,$11
    out ($BF),a
    ld a,$C0
    out ($BF),a
    xor a
    out ($BE),a
    ; Tile 1 at VRAM $0020: each of its eight rows is four plane bytes, so a row of $FF then
    ; three $00 makes every pixel's four bits 0001 and the tile selects colour 1
    ; (SMS-VDP section 3.2).
    ld a,$20
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld b,8
    ld c,$FF
tile_row:
    ld a,c
    out ($BE),a
    xor a
    out ($BE),a
    out ($BE),a
    out ($BE),a
    djnz tile_row
    ; Name table $3800: a checkerboard of tiles 0 and 1, 32 by 28 entries. Each entry is two
    ; bytes, the low nine bits the pattern index and the high byte its flags (SMS-VDP section
    ; 3.2), so a tile is written as its index then $00.
    xor a
    out ($BF),a
    ld a,$78
    out ($BF),a
    ld e,0
    ld c,28
name_row:
    ld a,e
    ld b,32
name_col:
    out ($BE),a
    push af
    xor a
    out ($BE),a
    pop af
    xor $01
    djnz name_col
    ld a,e
    xor $01
    ld e,a
    dec c
    jr nz,name_row
    ret

reg_table:
    .DB $04,$00,$FF,$00,$FF,$FF,$FB,$01
reg_table_end:

; The signature the cartridge header begins with; the fixture's own copy of the documented
; marker, not a byte of a real image.
tmr_sega:
    .DB "TMR SEGA"

.INCLUDE "mailbox.inc"

; The last two bytes: the $3E hand-off write, so the fetch that follows is the cartridge's entry.
.ORG $03FE
handoff_out:
    out ($3E),a
