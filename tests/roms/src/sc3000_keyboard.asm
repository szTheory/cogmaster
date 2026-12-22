; The SC-3000 keyboard fixture: a 32 KiB headerless image that proves the SK-1100 protocol
; through the 8255 PPI at $DC-$DF. It judges nothing: tests/diag/expected.csv holds the
; closed-form rows for the SC-3000 and for the SG-1000 control, and tests/fixtures/keyboard.c
; computes them from the matrix and PPI model.
;
; Fault prevented: a keyboard scan that answers the wrong cell, a minus key that is not row 3
; column 8, a row 7 that leaks a matrix key into the pads, a PPI readback that is not nibble-wise,
; a ghosted cell that does not read low, or a RESET that resets the CPU or the PPI. The same bytes
; run as SG-1000 answer the old $DC/$DD pad bytes and disagree throughout.
;
; Model (docs/hardware/keyboard.md; preparation SK1100-KEYBOARD sections 2 and 4; ares
; sg/ppi/ppi.cpp and component/io/i8255 at pin 9408cb43d494): control $92 makes A and B inputs and
; C both nibbles outputs, so writing $DE selects a row and reading $DC/$DD answers the 12 matrix
; bits active low; port C and the control register read $FF. Rows 0-6 are the 62-cell matrix and
; row 7 is the two pads. RESET is the Z80 /NMI to $0066, once per 0->1 edge, never a CPU reset.
;
; Mailbox records, 44 of the 60 slots (value low byte then high byte unless noted):
;   01-1F  the 62 cells, one key per frame, two observations per record as (row << 4) | col;
;          a frame with zero or two low cells records $FF
;   20-24  the PPI rules: $DF after $92, then $DE under $92/$93/$98/$9B (single-byte, high 0)
;   25     row 7 pads with p1=$21 p2=$0C (low $DC, high $DD)
;   26     row 7 ignores a held matrix key (low $DC, high $DD)
;   27     the ghosting pattern (0,0),(1,0),(0,1) on row 1 (low $DC, high $DD)
;   28     its one-key control, (1,0) only
;   29-2B  the $0066 count at frames 12, 16 and 36 = 1, 1, 2
;   2C     the four PPI port reads XOR-folded across a RESET press
; ROM id 26.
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

.DEFINE ROM_ID 26
.DEFINE FRAME $C000
.DEFINE PENDING $C001
.DEFINE HAVE $C002
.DEFINE RESETCNT $C003

.BANK 0 SLOT 0
.ORG 0
    di
    ld sp,$DFF0
    jp main
.ORG $0066
    push af
    push hl
    ld hl,RESETCNT
    inc (hl)
    pop hl
    pop af
    retn

main:
    ld a,ROM_ID
    call mb_init
    in a,($BF)              ; clear the frame flag; frame 1 begins
    ld a,1
    ld (FRAME),a
    xor a
    ld (HAVE),a
    ld (RESETCNT),a

loop:
    ld a,(FRAME)
    cp 1
    jp z,f1
    cp 2
    jp z,f2
    cp 10
    jp z,f10
    cp 12
    jp z,f12
    cp 13
    jp z,f13
    cp 16
    jp z,f16
    cp 36
    jp z,f36
    cp 63
    jp z,f63
    cp 64
    jp z,f64
    call scan_record
    jp next

f1:
    call scan_record
    call ppi_rules
    call row7_pads
    jp next

f2:
    call scan_record
    call row7_ignores
    jp next

f10:
    call scan_record
    ; The PPI latches get distinctive values for the RESET-survival record.
    ld a,$80
    out ($DF),a
    ld a,$12
    out ($DC),a
    ld a,$34
    out ($DD),a
    ld a,$56
    out ($DE),a
    jp next

f12:
    call scan_record
    ld a,(RESETCNT)
    ld l,a
    ld h,0
    ld a,$29
    call mb_record
    jp next

f13:
    call scan_record
    call ppi_survives_reset
    jp next

f16:
    call scan_record
    ld a,(RESETCNT)
    ld l,a
    ld h,0
    ld a,$2A
    call mb_record
    jp next

f36:
    call scan_record
    ld a,(RESETCNT)
    ld l,a
    ld h,0
    ld a,$2B
    call mb_record
    jp next

f63:
    call ghosting
    jp next

f64:
    call ghost_control
    call mb_done
    jp hang

next:
    call wait_frame
    ld a,(FRAME)
    inc a
    ld (FRAME),a
    jp loop

hang:
    call wait_frame
    jp hang

; Scan the current frame's key, update PENDING/HAVE, and write a cell record on the second of each
; pair. A frame with zero or two low cells records $FF and fails its row loudly.
scan_record:
    call scan_cell
    ld b,a
    ld a,(HAVE)
    or a
    jr nz,sr_second
    ld a,b
    ld (PENDING),a
    ld a,1
    ld (HAVE),a
    ret
sr_second:
    ld a,b
    ld h,a
    ld a,(PENDING)
    ld l,a
    ld a,(FRAME)
    srl a
    call mb_record
    xor a
    ld (HAVE),a
    ret

; A = (row << 4) | col of the unique low cell across the 84 cells, or $FF for zero or two or more.
; Writes $DF=$92, selects rows 0-6 and reads $DC (columns 0-7) and $DD (columns 8-11 in bits 0-3),
; then restores the C latch to $56 so the three latches stay stable for the RESET-survival record.
scan_cell:
    ld a,$92
    out ($DF),a
    ld d,$FF
    ld e,0
    ld b,0
sc_row:
    ld a,b
    out ($DE),a
    in a,($DC)
    ld c,a
    xor a
    call sc_bits
    in a,($DD)
    or $80
    ld c,a
    ld a,8
    call sc_bits
    inc b
    ld a,b
    cp 7
    jr nz,sc_row
    ld a,$56
    out ($DE),a
    ld a,e
    cp 1
    jr z,sc_ok
    ld a,$FF
    ret
sc_ok:
    ld a,d
    ret

; C = the low-bit byte, B = the row, A = the base column. Each low bit i sets D = (row << 4) |
; (base + i) and adds one to E. Runs eight bits so the always-high upper bits of $DD never count.
sc_bits:
    ld h,a
    ld l,0
scb_loop:
    bit 0,c
    jr nz,scb_next
    inc e
    ld a,b
    add a,a
    add a,a
    add a,a
    add a,a
    or h
    add a,l
    ld d,a
scb_next:
    inc l
    srl c
    ld a,l
    cp 8
    jr nz,scb_loop
    ret

; Records 20-24: the PPI rules, single-byte reads with the high byte 0.
ppi_rules:
    ld a,$92
    out ($DF),a
    in a,($DF)
    ld l,a
    ld h,0
    ld a,$20
    call mb_record          ; 20: $DF after $92 reads $FF
    ld a,$05
    out ($DE),a
    in a,($DE)
    ld l,a
    ld h,0
    ld a,$21
    call mb_record          ; 21: $DE under $92 returns the latch $05
    ld a,$93
    out ($DF),a
    in a,($DE)
    ld l,a
    ld h,0
    ld a,$22
    call mb_record          ; 22: C lower input, upper output -> $0F
    ld a,$98
    out ($DF),a
    in a,($DE)
    ld l,a
    ld h,0
    ld a,$23
    call mb_record          ; 23: C upper input, lower output -> $F5
    ld a,$9B
    out ($DF),a
    in a,($DE)
    ld l,a
    ld h,0
    ld a,$24
    call mb_record          ; 24: all input -> $FF
    ret

; Record 25: row 7 with p1=$21 (Up+TR) and p2=$0C (Left+Right) held on frame 1.
row7_pads:
    ld a,$92
    out ($DF),a
    ld a,7
    out ($DE),a
    in a,($DC)
    ld l,a
    in a,($DD)
    ld h,a
    ld a,$25
    call mb_record
    ret

; Record 26: row 7 ignores the held matrix key; the pads are released on frame 2.
row7_ignores:
    ld a,$92
    out ($DF),a
    ld a,7
    out ($DE),a
    in a,($DC)
    ld l,a
    in a,($DD)
    ld h,a
    ld a,$26
    call mb_record
    ret

; Record 27: the ghosting pattern (0,0),(1,0),(0,1) on row 1 makes columns 0 and 1 read low.
ghosting:
    ld a,$92
    out ($DF),a
    ld a,1
    out ($DE),a
    in a,($DC)
    ld l,a
    in a,($DD)
    ld h,a
    ld a,$27
    call mb_record
    ret

; Record 28: only (1,0) held makes column 0 read low.
ghost_control:
    ld a,$92
    out ($DF),a
    ld a,1
    out ($DE),a
    in a,($DC)
    ld l,a
    in a,($DD)
    ld h,a
    ld a,$28
    call mb_record
    ret

; Record 2C: with $DF=$80 the A, B and C latches are output and the four port reads are folded by
; XOR; a RESET press that touched any of them would change the fold. The latches were set on frame
; 10 and the scan keeps C at $56, so the fold is $44CB.
ppi_survives_reset:
    ld a,$80
    out ($DF),a
    in a,($DC)
    ld d,a
    in a,($DD)
    ld e,a
    in a,($DE)
    ld h,a
    in a,($DF)
    ld l,a
    ld a,d
    xor h
    ld h,a
    ld a,e
    xor l
    ld l,a
    ld a,$2C
    call mb_record
    ret

; Status bit 7 is the frame interrupt flag; reading the status clears it.
wait_frame:
    in a,($BF)
    or a
    jp p,wait_frame
    ret

.INCLUDE "mailbox.inc"
