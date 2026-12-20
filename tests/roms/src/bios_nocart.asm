; An owned, synthetic no-cartridge Master System BIOS, one 8 KiB bank, built only and never
; committed or packaged.
;
; Fault prevented: the no-cartridge boot resting on evidence that cannot be shipped. This image is
; written from the documented boot flow alone (the $3E power-on value, the $3E slot decode and the
; Mode 4 register table in SMS-SYSTEM section 3, and the VDP frame flag in SMS-VDP section 2.6),
; carries its own marker text and no Sega logo, header text or byte of a real dump.
;
; What the image does, all within bounds:
;   1. clears the RAM mailbox, marks it running ($80) and draws a two-colour checkerboard through
;      VRAM, the name table and CRAM, so the frame hash is a picture and not a blank screen.
;   2. reads port $DC once and keeps the byte; with no input script the pad is released.
;   3. sounds tone 0 at period $0FE and attenuation 0 through port $7F, so --hash-audio sees level
;      changes.
;   4. probes the cartridge, card and expansion slots in turn at $2000 by writing $3E, recording
;      each read as 01, 02 and 03 (all $FF when the slot is empty), then records the pad byte as
;      04 and restores $3E to its power-on $E0.
;   5. waits two frame flags, writes done ($00) and the CRC through mb_done, then loops forever so
;      the runner stops on the done status rather than the frame cap.
;
; $2000 is outside the BIOS window and inside the card ($0000-$7FFF), cartridge ($0000-$BFFF) and
; expansion ($2000-$BFFF) windows, so one address probes all three. Probe (a) enables the cartridge
; and relies on the SMS 2 AND of the cartridge and BIOS outputs (SMS-SYSTEM section 3), so a run of
; this image names the SMS 2 machine explicitly.
;
; The MIT licence of this repository covers the source; see LICENSE.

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

.DEFINE ROM_ID 23
.DEFINE PAD_BYTE $C200

.BANK 0 SLOT 0
.ORG 0
    di
    jp start
; The non-maskable interrupt (Pause) returns at once: the image never enables interrupts.
.ORG $66
    retn
; The marker: owned text, so nobody mistakes this image for firmware.
.ORG $100
    .DB "COGMASTER NOCART SYNTHETIC BIOS, NOT A BIOS"
.ORG $200
start:
    ld sp,$DFF0
    ld a,ROM_ID
    call mb_init
    ; Clear a frame flag the VDP may already have raised, then count frames from here.
    in a,($BF)
    call draw_pattern
    ; Port $DC once, kept outside the mailbox: the released pad reads $FF.
    in a,($DC)
    ld (PAD_BYTE),a
    ; Tone 0, period $0FE, attenuation 0: a latch byte then a data byte, then the volume latch.
    ld a,$8E
    out ($7F),a
    ld a,$0F
    out ($7F),a
    ld a,$90
    out ($7F),a
    ; Probe (a): BIOS on, cartridge on, card and expansion off.
    ld a,$A0
    call probe_slot
    ld h,0
    ld l,a
    ld a,1
    call mb_record
    ; Probe (b): BIOS on, cartridge off, card on, expansion off.
    ld a,$C0
    call probe_slot
    ld h,0
    ld l,a
    ld a,2
    call mb_record
    ; Probe (c): BIOS on, cartridge off, card off, expansion on.
    ld a,$60
    call probe_slot
    ld h,0
    ld l,a
    ld a,3
    call mb_record
    ; The pad byte read above.
    ld a,(PAD_BYTE)
    ld h,0
    ld l,a
    ld a,4
    call mb_record
    ; $3E back to its power-on value: BIOS, work RAM and I/O on.
    ld a,$E0
    out ($3E),a
    ; At least one full frame between running and done, so the stop path is exercised.
    call wait_frame
    call wait_frame
    call mb_done
done:
    jr done

; A = the $3E value to write. Reads $2000 and returns the byte in A.
probe_slot:
    out ($3E),a
    ld a,($2000)
    ret

; Reads the status port until the frame flag is set; the read clears it (SMS-VDP section 2.6).
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

; R0 mode 4, R1 display on, R2 name table $3800, R3 palette 0, R4 sprite patterns $2000,
; R5 sprite attributes $3F00, R6 sprite generators $2000, R7 backdrop CRAM entry 17.
draw_pattern:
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
    .DB $04,$40,$FF,$00,$FF,$FF,$FB,$01
reg_table_end:

.INCLUDE "mailbox.inc"

; The last 16 bytes, where a cartridge header would sit, are filled by directive: this image has
; none, and the scans that look for one must find none.
.ORG $1FF0
    .dsb 16,$FF
