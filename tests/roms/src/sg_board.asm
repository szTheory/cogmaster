; Owned headerless SG-1000 RAM-window board images (MIT). One source builds six 32 KiB images,
; each selected by a -D define (tests/fixtures/tests.cmake):
;   V_SG_BOARD_CASTLE    The Castle: its ten-byte signature at $1CC3 and a store into $8000
;   V_SG_BOARD_OTHELLO   Othello: a store into $8000 (selected by its softlist identity, not a signature)
;   V_SG_BOARD_DAHJEE_A  Dahjee A: eleven stores into $2000/$3000 and $2000-$3FFF left all $FF
;   V_SG_BOARD_DAHJEE_B  Dahjee B: eleven stores into $D000/$E000
;   V_SG_BOARD_SCAN      the Castle signature on an image no table row names, so the scan selects it
;   V_SG_BOARD_TIE       the Castle signature and the Dahjee A stores and fill at once, a refused tie
;
; Each image programs the TMS9918A for a deterministic visible frame (Graphics I, display on, a
; fixed backdrop) and then idles. The RAM-window boards and their signatures are documented in
; SMS-CARTRIDGES-AND-PERIPHERALS section 2.2; the slot devices are MAME
; src/devices/bus/sega8/rom.cpp at the pinned commit. The scan counts LD (nn),A stores in the
; first 32 KiB, so the Dahjee variants carry exactly eleven such stores below $2000.
.IFNDEF V_SG_BOARD_CASTLE
.IFNDEF V_SG_BOARD_OTHELLO
.IFNDEF V_SG_BOARD_DAHJEE_A
.IFNDEF V_SG_BOARD_DAHJEE_B
.IFNDEF V_SG_BOARD_SCAN
.IFNDEF V_SG_BOARD_TIE
.FAIL "sg_board: define one image variant, for example -D V_SG_BOARD_CASTLE=1"
.ENDIF
.ENDIF
.ENDIF
.ENDIF
.ENDIF
.ENDIF

; The same map a headerless SG-1000 image has: one 32 KiB bank in slot 0, and no TMR SEGA header.
.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 1
BANKSIZE $8000
BANKS 1
.ENDRO

; Unwritten bytes read $FF, so the Dahjee A span $2000-$3FFF is all $FF for its probe.
.EMPTYFILL $FF

.BANK 0 SLOT 0
.ORG 0
    di
    ld sp,$DFF0
    jp main
.ORG $0066
    retn

.ORG $0100
main:
    ; R7 = $0B: backdrop colour 11. R1 = $C0: display on, Graphics I.
    ld a,$0B
    out ($BF),a
    ld a,$87
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$81
    out ($BF),a

.IFDEF V_SG_BOARD_CASTLE
    ld a,$5A
    ld ($8000),a
.ENDIF

.IFDEF V_SG_BOARD_SCAN
    ; The same layout as The Castle with another stored byte, so the image hash is not in the table.
    ld a,$A5
    ld ($8000),a
.ENDIF

.IFDEF V_SG_BOARD_OTHELLO
    ld a,$5A
    ld ($8000),a
.ENDIF

.IFDEF V_SG_BOARD_DAHJEE_A
    ld a,$5A
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
.ENDIF

.IFDEF V_SG_BOARD_DAHJEE_B
    ld a,$5A
    ld ($D000),a
    ld ($E000),a
    ld ($D000),a
    ld ($E000),a
    ld ($D000),a
    ld ($E000),a
    ld ($D000),a
    ld ($E000),a
    ld ($D000),a
    ld ($E000),a
    ld ($D000),a
.ENDIF

.IFDEF V_SG_BOARD_TIE
    ld a,$5A
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
    ld ($3000),a
    ld ($2000),a
.ENDIF

forever:
    jr forever

.IFDEF V_SG_BOARD_CASTLE
.ORG $1CC3
    .DB "ASCII 1986"
.ENDIF

.IFDEF V_SG_BOARD_SCAN
.ORG $1CC3
    .DB "ASCII 1986"
.ENDIF

.IFDEF V_SG_BOARD_TIE
.ORG $1CC3
    .DB "ASCII 1986"
.ENDIF
