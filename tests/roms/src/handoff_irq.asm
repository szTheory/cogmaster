; Owned wait-for-interrupt fixture (MIT). A Z80 program that waits for the frame
; interrupt with EI then HALT and records whether the $0038 vector ran. It sets
; no interrupt mode and writes no VDP register or colour-RAM entry, so the
; hand-off alone decides whether it wakes: a fast boot that supplies R1 bit 5
; (IE0) and IM 1 lets the frame interrupt reach $0038, and one that does not
; leaves the program halted forever with the mailbox still running.
;
; Hardware: the VDP raises /INT at the start of vertical blank when register 1
; bit 5 is set, and the Z80 in mode 1 vectors to $0038 (SMS-VDP section 2.4,
; SMS-SYSTEM section 7). A real BIOS hands a cartridge over with R1 $A0 and
; IM 1; a fast boot that leaves R1 $00 and IM 0 never raises the line.
;
; Fault prevented: a hand-off whose interrupt line or mode is missing but looks
; complete from the state alone. Only a guest that waits on EI/HALT and takes
; the vector can show delivery end to end; the mailbox judge fails with (hang)
; when the status stays $80 because no interrupt ever arrived.
;
; Program. At $0000 jump to the main; at $0038 jump to the handler; at $0066
; return (no Pause NMI is used). The main clears the marker, starts the
; mailbox, then loops: ei, halt, read the marker, and halt again while it is
; zero. The handler pushes AF, sets the marker, reads the VDP status port to
; release the level-triggered /INT, pops AF, enables interrupts and returns
; with reti. Once the marker is non-zero the main disables interrupts, records
; one value through the mailbox and reports done.
;
; Memory: marker $C300 (16-bit; the handler sets its low byte). Mailbox
; $C100-$C1FF (mailbox.inc). Records (value 16 bits, low byte first):
;   01  the $0038 vector ran (1 once the frame interrupt was taken)

.INCLUDE "header.inc"

.DEFINE MARKER $C300
.DEFINE ROM_ID 16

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
    ld hl,1
    ld a,1
    call mb_record
    call mb_done
done:
    jr done

.INCLUDE "mailbox.inc"
