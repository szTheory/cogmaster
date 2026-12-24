; The owned 188-in-1 fixture (MIT). A 1 MiB image of 128 8 KiB banks, each
; carrying a start stamp at $0080: its number, the number's complement and the
; text "cogmaster 188". The board writes a base register in $2000-$3FFF, shows
; the base exclusive-or $1F reduced modulo twice the page count at $4000-$BFFF
; as four consecutive banks, and keeps $0000-$3FFF static. The program has two
; paths. With no button held it sweeps base values and reports aggregates
; through the RAM mailbox. With button 1 held at power-on it draws the selected
; bank's stamp as the backdrop and spins, so the runner can pin that frame.
;
; Fault prevented: a base register that is right for one value and wrong for
; another, an exclusive-or other than $1F, four windows that are not
; consecutive, or a $0000-$3FFF window that moves. The sweep proves the
; exclusive-or relationally: for a base B and the same base B ^ $1F the two
; displayed banks exclusive-or to $1F, and it never recomputes the board's
; formula. The menu path adds a frame that a later change cannot silently move.
;
; Model: the displayed bank is (base ^ $1F) modulo twice the page count, and
; $4000-$BFFF show four consecutive banks from it; $0000-$3FFF stay static
; (MAME src/devices/bus/sega8/rom.cpp, sega8_korean_188_device::read_cart and
; write_cart, pin 1d7a454ed79e, BSD-3-Clause; ares
; ares/ms/cartridge/board/k188in1.cpp at 9408cb43d494, ISC). The menu entries 6
; and 13 fail in both siblings and the cause is undiagnosed in both; it is not a
; property of the board and nothing here reproduces it.
;
; Records, value low byte first:
;   01  $4080 | $6080 << 8 before any write: base 0 shows banks 31 and 32
;   02  $8080 | $A080 << 8 before any write: banks 33 and 34
;   03  the base values whose four windows are not consecutive, modulo 128
;   04  the base values whose base and base ^ $1F reads do not exclusive-or to $1F
;   05  the base-0 pair: $4080 after base 0 and after base $1F (31 and 0)
;   06  the base-1 pair: $4080 after base 1 and after base $1E (30 and 1)
;   07  $0000 | $2000 << 8 after the sweep: the static reset vector $C3 and bank 1's $FF fill

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $2000
.ENDME

.ROMBANKMAP
BANKSTOTAL 128
BANKSIZE $2000
BANKS 128
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 14
.DEFINE CONSEC_BAD $C200
.DEFINE XOR_BAD $C201
.DEFINE S0 $C202
.DEFINE S1 $C203
.DEFINE S2 $C204
.DEFINE S3 $C205

; Every bank: its number, the number's complement and the stamp text at $0080.
; The bytes walk cleanly to $0090 under the scanner's instruction walk, so no
; stamp byte desyncs the store-site count.
.REPT 128 INDEX I
.BANK I SLOT 0
.ORG $0080
    .DB I, $FF-I, "cogmaster 188", 0
.ENDR

; Bank 0 is the static first 8 KiB: the reset vector, then the code at $0100.
.BANK 0 SLOT 0
.ORG $0000
    jp main

.ORG $0100
main:
    di
    ld sp,$DFF0
    ; Button 1 is port A bit 4, active low. A held button draws the menu.
    ld a,$FF
    out ($3F),a
    in a,($DC)
    and $10
    jp z,menu_entry

sweep_entry:
    ld a,ROM_ID
    call mb_init

    ; Power-on stamps before the first write: base 0 shows banks 31 to 34.
    ld a,($4080)
    ld l,a
    ld a,($6080)
    ld h,a
    ld a,$01
    call mb_record
    ld a,($8080)
    ld l,a
    ld a,($A080)
    ld h,a
    ld a,$02
    call mb_record

    xor a
    ld (CONSEC_BAD),a
    ld (XOR_BAD),a

    ; Sweep every base value. C holds it; the body touches A, B and the stamps.
    ld c,0
sweep_next:
    ld a,c
    ld ($2000),a
    ld a,($4080)
    ld (S0),a
    ld a,($6080)
    ld (S1),a
    ld a,($8080)
    ld (S2),a
    ld a,($A080)
    ld (S3),a
    ; The four windows must be consecutive, modulo 128 banks.
    ld a,(S0)
    inc a
    and $7F
    ld b,a
    ld a,(S1)
    cp b
    jr nz,consec_bad
    ld a,(S1)
    inc a
    and $7F
    ld b,a
    ld a,(S2)
    cp b
    jr nz,consec_bad
    ld a,(S2)
    inc a
    and $7F
    ld b,a
    ld a,(S3)
    cp b
    jr nz,consec_bad
    jr consec_done
consec_bad:
    ld a,(CONSEC_BAD)
    inc a
    ld (CONSEC_BAD),a
consec_done:
    ; Write B ^ $1F and check the two $4080 reads exclusive-or to $1F.
    ld a,c
    xor $1F
    ld ($2000),a
    ld a,($4080)
    ld b,a
    ld a,(S0)
    xor b
    cp $1F
    jr z,xor_done
    ld a,(XOR_BAD)
    inc a
    ld (XOR_BAD),a
xor_done:
    inc c
    jr nz,sweep_next

    ld a,(CONSEC_BAD)
    ld l,a
    ld h,0
    ld a,$03
    call mb_record
    ld a,(XOR_BAD)
    ld l,a
    ld h,0
    ld a,$04
    call mb_record

    ; The base-0 pair: base 0 shows bank 31, base $1F shows bank 0.
    xor a
    ld ($2000),a
    ld a,($4080)
    ld l,a
    ld a,$1F
    ld ($2000),a
    ld a,($4080)
    ld h,a
    ld a,$05
    call mb_record

    ; The base-1 pair: base 1 shows bank 30, base $1E shows bank 1.
    ld a,1
    ld ($2000),a
    ld a,($4080)
    ld l,a
    ld a,$1E
    ld ($2000),a
    ld a,($4080)
    ld h,a
    ld a,$06
    call mb_record

    ; The static first 16 KiB never moved: banks 0 and 1.
    ld a,($0000)
    ld l,a
    ld a,($2000)
    ld h,a
    ld a,$07
    call mb_record

    call mb_done
spin:
    jr spin

; With button 1 held, fill the Mode 4 background with white and turn the display
; on, so the active field is a solid colour; a released button runs the sweep with
; the display off, so the two frames differ and the released-button control fails
; the pin. The stamp at $4080 (base 0 shows bank 31) picks the backdrop colour,
; but the visible field is the name table, so the menu fills tile 0, its colour
; entry and the name table, not just the border.
menu_entry:
    xor a
    ld ($2000),a
    ld a,($4080)
    ld d,a
    ; Pattern tile 0 at VRAM $0000: 32 bytes $FF (every pixel colour 15).
    xor a
    out ($BF),a
    out ($BF),a
    ld b,32
    ld a,$FF
menu_pattern:
    out ($BE),a
    djnz menu_pattern
    ; Colour table tile 0 at VRAM $2000: 8 bytes $FF.
    xor a
    out ($BF),a
    ld a,$20
    out ($BF),a
    ld b,8
    ld a,$FF
menu_colour:
    out ($BE),a
    djnz menu_colour
    ; Name table at VRAM $3800: 768 bytes of tile 0.
    xor a
    out ($BF),a
    ld a,$38
    out ($BF),a
    ld bc,768
menu_names:
    xor a
    out ($BE),a
    dec bc
    ld a,b
    or c
    jr nz,menu_names
    ; CRAM: 32 bytes $3F, so colour 15 is white.
    xor a
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld b,32
    ld a,$3F
menu_cram:
    out ($BE),a
    djnz menu_cram
    ; R2=$0E (names $3800), R3=$80 (colour $2000), R4=$04 (pattern $0000, Mode 4),
    ; R7=the stamp colour, R1=$40 (display on).
    ld a,$0E
    out ($BF),a
    ld a,$82
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$83
    out ($BF),a
    ld a,$04
    out ($BF),a
    ld a,$84
    out ($BF),a
    ld a,d
    out ($BF),a
    ld a,$87
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld a,$81
    out ($BF),a
menu_spin:
    jr menu_spin

.INCLUDE "mailbox.inc"
