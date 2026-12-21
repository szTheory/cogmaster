; An owned, synthetic 32 KiB Game Gear cartridge, built only and never committed or packaged.
;
; Fault prevented: the Game Gear license-screen hand-off and the cartridge's first frame resting
; on evidence that cannot be shipped. The header is the shared fixture header with region code 6
; (Game Gear export, SMS-CARTRIDGES section 1.2); the code is written from the documented hand-off
; alone and carries its own marker text and no Sega logo, header text or byte of a real dump. The
; MIT licence of this repository covers the source; see LICENSE.
;
; The image enters at $0000 on the fast boot and at $0400 when the BIOS's $3E write falls through,
; so both paths run real code. It never calls mb_init: the BIOS already initialised the mailbox,
; and this image only appends its record and seals it. It keeps the BIOS's name table, so the
; picture it shows through the BIOS differs from the fast boot's blank field, and it recolours
; CRAM entry 0 and the backdrop so its first frame differs from the license screen.
;
; What the image does, all within bounds:
;   1. writes CRAM entry 0 and R7 (the backdrop) to one solid colour.
;   2. turns the display on with R1 bit 6.
;   3. records 03 with $C7, then writes done ($00) and the CRC through mb_done and loops forever,
;      so the runner stops on the done status rather than the frame cap.

.DEFINE FIXTURE_GG
.INCLUDE "header.inc"

.BANK 0 SLOT 0
.ORG 0
    di
    ld sp,$DFF0
    jp start
; The non-maskable interrupt (Pause) returns at once: the image never enables interrupts.
.ORG $66
    retn
; The marker: owned text, so nobody mistakes this image for firmware.
.ORG $0300
    .DB "COGMASTER GG SYNTHETIC CARTRIDGE"
; The BIOS's $3E write falls through here, and the fast boot jumps in from $0000.
.ORG $0400
    di
    ld sp,$DFF0
    jp start
.ORG $0500
start:
    ; CRAM entry 0: one solid colour, so the picture differs from the license screen's.
    xor a
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$0F
    out ($BE),a
    xor a
    out ($BE),a
    ; R7 = 0: the backdrop is CRAM entry 0 too.
    xor a
    out ($BF),a
    ld a,$87
    out ($BF),a
    ; R1 bit 6 turns the display on.
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a
    ; The mailbox is already initialised by the BIOS; append this image's record and seal it.
    ld a,3
    ld hl,$C7
    call mb_record
    call mb_done
cart_loop:
    jr cart_loop

.INCLUDE "mailbox.inc"
