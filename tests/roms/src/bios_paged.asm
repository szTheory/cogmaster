; An owned, synthetic paged Master System BIOS: 8 banks of 16 KiB (128 KiB) or 16 banks
; (256 KiB), built only and never committed or packaged.
;
; Fault prevented: $FFFD-$FFFF paging and the $0000-$BFFF window resting on evidence that cannot
; be shipped. This image is written from the documented page rule alone (SMS-SYSTEM section 6),
; carries its own marker text and no Sega logo, header text or byte of a real dump.
;
; The page rule (SMS-SYSTEM section 6): with a full-size image the BIOS answers $0000-$BFFF, its
; first 1 KiB stays on bank 0, and writes to $FFFD, $FFFE and $FFFF select the banks behind
; $0400-$3FFF, $4000-$7FFF and $8000-$BFFF. Power-on pages 0, 1 and 2. Every instruction is below
; $0400, so a page move never moves the code.
;
; What the image does, all within bounds:
;   1. clears the RAM mailbox and marks it running, then sets $3E to $E0 (BIOS and work RAM on,
;      cartridge, card and expansion off), so the page registers are the BIOS's.
;   2. records the power-on stamps as 01, 02 and 03: $0400, $4400 and $8400 read banks 0, 1 and 2.
;   3. for every page n, writes n to all three page registers and records the three stamps at
;      $0400, $4400 and $8400 as 10+3n, 11+3n and 12+3n, so every page is seen in every slot.
;   4. writes $FF to $FFFD and records the masked page as 40 (7 of 8, 15 of 16).
;   5. writes 5 to $FFFD and records $03FE as 41: the fixed first 1 KiB stays on bank 0.
;   6. draws a solid red picture, sounds tone 0, waits two frame flags, writes done ($00) and the
;      CRC through mb_done, then loops forever so the runner stops on the done status.
;
; The MIT licence of this repository covers the source; see LICENSE.

.IFNDEF PAGES
.DEFINE PAGES 8
.ENDIF

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $4000
.ENDME

; WLA sees one literal bank count, so the built image is exactly PAGES x 16 KiB.
.IF PAGES == 16
.ROMBANKMAP
BANKSTOTAL 16
BANKSIZE $4000
BANKS 16
.ENDRO
.ELSE
.ROMBANKMAP
BANKSTOTAL 8
BANKSIZE $4000
BANKS 8
.ENDRO
.ENDIF

.EMPTYFILL $FF

.DEFINE ROM_ID 24
.DEFINE STAMP $0400
.DEFINE PAGE_N $C200
.DEFINE ID_NEXT $C201
.DEFINE FIXED_MARKER $A5

.BANK 0 SLOT 0
.ORG 0
    di
    jp start

; The non-maskable interrupt (Pause) returns at once: the image never enables interrupts.
.ORG $66
    retn

; The marker: owned text, so nobody mistakes this image for firmware.
.ORG $100
    .DB "COGMASTER PAGED SYNTHETIC BIOS, NOT A BIOS"

.ORG $200
start:
    ld sp,$DFF0
    ld a,ROM_ID
    call mb_init
    ; $3E $E0: BIOS and work RAM on, cartridge, card and expansion off (SMS-SYSTEM sections 3
    ; and 4), so $FFFD-$FFFF page the BIOS and nothing else answers those addresses.
    ld a,$E0
    out ($3E),a

    ; Power-on stamps: page 0 in slot 0, page 1 in slot 1, page 2 in slot 2.
    ld a,($0400)
    ld h,0
    ld l,a
    ld a,$01
    call mb_record
    ld a,($4400)
    ld h,0
    ld l,a
    ld a,$02
    call mb_record
    ld a,($8400)
    ld h,0
    ld l,a
    ld a,$03
    call mb_record

    ; Every page n stamped into all three slots.
    xor a
    ld (PAGE_N),a
    ld a,$10
    ld (ID_NEXT),a
page_loop:
    ld a,(PAGE_N)
    ld ($FFFD),a
    ld ($FFFE),a
    ld ($FFFF),a
    ld a,($0400)
    ld h,0
    ld l,a
    ld a,(ID_NEXT)
    call mb_record
    ld a,($4400)
    ld h,0
    ld l,a
    ld a,(ID_NEXT)
    inc a
    call mb_record
    ld a,($8400)
    ld h,0
    ld l,a
    ld a,(ID_NEXT)
    add a,2
    call mb_record
    ld a,(ID_NEXT)
    add a,3
    ld (ID_NEXT),a
    ld a,(PAGE_N)
    inc a
    ld (PAGE_N),a
    cp PAGES
    jr c,page_loop

    ; $FFFD = $FF: slot 0 reads the last page (7 of 8, 15 of 16).
    ld a,$FF
    ld ($FFFD),a
    ld a,($0400)
    ld h,0
    ld l,a
    ld a,$40
    call mb_record

    ; The first 1 KiB stays on bank 0, so $03FE reads the owned marker after slot 0 moved.
    ld a,5
    ld ($FFFD),a
    ld a,($03FE)
    ld h,0
    ld l,a
    ld a,$41
    call mb_record

    call draw_solid
    call sound_tone
    call wait_frame
    call wait_frame
    call mb_done
done:
    jr done

; A solid screen: CRAM entry 0 red, R0 mode 4, R1 display on, R7 backdrop entry 0. Power-on VRAM
; is zero, so every name-table entry is tile 0 and every pixel is colour 0 (SMS-VDP section 3.2).
draw_solid:
    xor a
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$03
    out ($BE),a
    ld a,$04
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a
    xor a
    out ($BF),a
    ld a,$87
    out ($BF),a
    ret

; Tone 0, period $0FE, attenuation 0 (SMS-AUDIO section 2.1).
sound_tone:
    ld a,$8E
    out ($7F),a
    ld a,$0F
    out ($7F),a
    ld a,$90
    out ($7F),a
    ret

; Reads the status port until the frame flag is set; the read clears it (SMS-VDP section 2.6).
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

.INCLUDE "mailbox.inc"

; The fixed first 1 KiB's last byte, the one a page move cannot reach.
.ORG $03FE
    .DB FIXED_MARKER

; Each bank's number at offset $0400, the same arithmetic mapper_sega.asm uses: a stamp lives at
; $0400 inside its bank, so slot 1 reads bank 1's stamp at $4400 and slot 2 bank 2's at $8400.
.MACRO STAMP_BANK ARGS N
.BANK N SLOT 0
.ORG STAMP
    .DB N, $FF-N, "cogmaster bank"
.ENDM

    STAMP_BANK 0
    STAMP_BANK 1
    STAMP_BANK 2
    STAMP_BANK 3
    STAMP_BANK 4
    STAMP_BANK 5
    STAMP_BANK 6
    STAMP_BANK 7
.IF PAGES == 16
    STAMP_BANK 8
    STAMP_BANK 9
    STAMP_BANK 10
    STAMP_BANK 11
    STAMP_BANK 12
    STAMP_BANK 13
    STAMP_BANK 14
    STAMP_BANK 15
.ENDIF
