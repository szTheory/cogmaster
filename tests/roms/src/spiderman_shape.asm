; Owned timing fixture for Spider-Man - Return of the Sinister Six (MIT). A Z80
; program that waits for the frame interrupt with EI then HALT, never enables
; the display and writes no VDP register, so the hand-off alone supplies R1 $A0
; (IE0) and IM 1. It reproduces the Phase 41 measured blank-but-live shape:
; display off, no first display, no first non-blank, one distinct frame, no
; fault, RAM live.
;
; Hardware: the VDP raises /INT at the start of vertical blank when register 1
; bit 5 is set, and the Z80 in mode 1 vectors to $0038 (SMS-VDP section 2.4,
; SMS-SYSTEM section 7). A real BIOS hands a cartridge over with R1 $A0 and
; IM 1; a fast boot that leaves R1 $00 and IM 0 never raises the line.
;
; Fault prevented: a title whose blank screen is blamed on its own code when the
; hand-off is what delivers (or fails to deliver) the interrupt. This fixture
; does nothing but wait: it sets no interrupt mode, writes no VDP register or
; colour-RAM entry, and never enables the display. Only the hand-off's R1 $A0
; and IM 1 let EI/HALT wake and reach $0038.
;
; Program. At $0000 jump to the main; at $0038 jump to the handler; at $0066
; return (no Pause NMI is used). The main clears the 16-bit marker at $C300,
; starts the mailbox, then loops: ei, halt, read the marker, and halt again
; while it is zero. The handler pushes AF, sets the marker, reads the VDP
; status port to release the level-triggered /INT, pops AF, enables interrupts
; and returns with reti. Once the marker is non-zero the main disables
; interrupts, records two values and reports done. The wait loop starts at
; $007F (the label `wait`): EI at $007F, HALT at $0080.
;
; Memory: marker $C300 (16-bit; the handler sets its low byte). Mailbox
; $C100-$C1FF (mailbox.inc). Records (value 16 bits, low byte first):
;   01  the $0038 vector ran (1 once the frame interrupt was taken); derived
;       from the hand-off facts (R1 $A0 IE0, IM 1) and this source
;   02  the number of VDP register writes this program makes (0 by
;       construction: the source contains no out ($BF)/out ($BE) write)

.INCLUDE "header.inc"

.DEFINE MARKER $C300
.DEFINE ROM_ID 15

.BANK 0 SLOT 0
.ORG $0000
    jp main

; The frame interrupt. AF is the only register the handler changes.
.ORG $0038
    jp irq_handler

; The Pause NMI is not used.
.ORG $0066
    retn

irq_handler:
    push af
    ld a,1
    ld (MARKER),a
    ; Acknowledge: the frame flag holds /INT as a level until a status read
    ; (SMS-VDP section 2.6), so the handler must read it or re-enter forever.
    in a,($BF)
    pop af
    ei
    reti

main:
    ld hl,0
    ld (MARKER),hl
    ld a,ROM_ID
    call mb_init
wait:
    ei
    halt
    ld hl,(MARKER)
    ld a,h
    or l
    jr z,wait
    di
    ld a,1
    ld hl,1
    call mb_record
    ld a,2
    ld hl,0
    call mb_record
    call mb_done
done:
    jr done

.INCLUDE "mailbox.inc"
