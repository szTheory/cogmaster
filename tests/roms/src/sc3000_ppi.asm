; The SC-3000 PPI fixture: a 32 KiB headerless image that reads the two
; controller ports through the 8255 PPI at $DC-$DF and reports the pair
; through the RAM mailbox; it judges nothing. tests/diag/expected.csv holds
; the closed-form rows for the SC-3000 and for the SG-1000 control.
;
; Fault prevented: an SC-3000 that answers open bus, the SG-1000's own pad
; bytes, or a keyboard row at $DC-$DF instead of the row-7 pad path, so a game
; cannot read its controller. The boot row is $FF (row 7), so the first read
; is made before any $DE write; the same bytes run as SG-1000 must read the old
; $DC/$DD bytes and disagree.
;
; Model (preparation SK1100-KEYBOARD sections 2 and 4; ares sg/ppi/ppi.cpp at
; pin 9408cb43d494; MAME src/devices/bus/sg1000_exp/sk1100.cpp at pin
; 1d7a454ed79e): the 8255's ports A and B answer keyboard columns, and on row 7
; the same 12 bits are the standard SG-1000 pad layout. Port A is pad 1 bits
; 0-5 and pad 2 Up/Down in bits 6-7; port B is pad 2 Left/Right/TL/TR in bits
; 0-3 with $70 above them; port C and the control register read $FF. A write
; stores the row latch.
;
; Mailbox records, value low byte $DC then high byte $DD unless noted:
;   01        frame 1, before any $DE write (the boot row)
;   02-07     frames 2-7, one pad 1 bit held (Up to TR)
;   08-0D     frames 8-13, one pad 2 bit held (Up to TR)
;   0E        frame 14, every pad bit held
;   10        frame 14, after $DE = 0: $DE low then $DF high
;   0F        frame 15, row 0 with no keys pressed
; ROM id 12.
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

.DEFINE ROM_ID 12
.DEFINE FRAME_NO $C210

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
    in a,($BF)

    ; Frame 1: the boot-row read, before any $DE write.
    call read_pair
    ld a,$01
    call mb_record
    call wait_frame

    ; Frames 2 to 13: one pad bit held at a time, ids $02 to $0D.
    ld a,2
    ld (FRAME_NO),a
sweep_loop:
    call read_pair
    ld a,(FRAME_NO)
    call mb_record
    ld a,(FRAME_NO)
    inc a
    ld (FRAME_NO),a
    call wait_frame
    ld a,(FRAME_NO)
    cp 14
    jr nz,sweep_loop

    ; Frame 14: every pad bit held. Read the pair as id $0E, then write
    ; $DE = 0 and read port C and the control register as id $10. The write
    ; comes after the boot-row read and stores the row latch: $DE = 0 selects
    ; row 0.
    call read_pair
    ld a,$0E
    call mb_record
    ld a,0
    out ($DE),a
    in a,($DE)
    ld l,a
    in a,($DF)
    ld h,a
    ld a,$10
    call mb_record
    call wait_frame

    ; Frame 15: released, id $0F.
    call read_pair
    ld a,$0F
    call mb_record
    call mb_done

poll_loop:
    call wait_frame
    jr poll_loop

; The $DC/$DD pair: low byte $DC, high byte $DD.
read_pair:
    in a,($DC)
    ld l,a
    in a,($DD)
    ld h,a
    ret

; Status bit 7 is the frame interrupt flag; reading the status clears it.
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

.INCLUDE "mailbox.inc"
