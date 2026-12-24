; The owned 512 KiB Seo Jin fixture (MIT). Sixteen games of 32 KiB, each carrying its number at
; $0380 of its first 1 KiB. The program sweeps the $FFF0 game select and the $FFFD-$FFFF bank
; registers and reports aggregates through the RAM mailbox; it judges nothing, because
; tests/diag/expected.csv holds the verdicts.
;
; Fault prevented: a $FFF0 game select that does not fold into the bank number, a first 1 KiB that
; does not follow the selected game, a bank register that pages the wrong 16 KiB page, or a read
; without bit 7 inverted. A real Seo Jin dump is byte-inverted on disk, so this image is built the
; same way: the bootstrap at $0000 is written bit-7-inverted and the board's inversion runs it,
; while the ordinary program at $0100 is stored as intended bytes and the bootstrap copies it to
; work RAM with XOR $80, undoing the board's inversion. Dropping the inversion makes the bootstrap
; execute the wrong bytes, so the mailbox never starts and the judge fails.
;
; Model (MAME src/devices/bus/sega8/rom.cpp, sega8_seojin_device, pin 1d7a454ed79e, BSD-3-Clause;
; single source, ares has no Seo Jin board): a store to exactly $FFF0 is the game select, its low
; four bits the game number; the first 1 KiB is the selected game's 32 KiB block; every other
; 16 KiB page is (game << 1) | bank[slot], modulo the page count; $FFFD, $FFFE and $FFFF page the
; 16 KiB bank of $0000-$3FFF, $4000-$7FFF and $8000-$BFFF; and every byte read has bit 7
; inverted (device_start sets m_readxor = $80). Power-on selects game 0 and banks 0, 1 and 2.
;
; Records, value low byte first. Every stamp is read with bit 7 inverted and recovered by XOR $80,
; so a recovered value equals the authored value only when the board inverts:
;   01  game 0's first-1 KiB stamp (0)         02  game 1's stamp (1)
;   03  game 2's stamp (2)
;   04  game 1, bank[1]=0: $4000 page 2 first byte (game 1's number, 1)
;   05  game 1, bank[1]=1: $4000 page 3 first byte (3)
;   06  game 2, bank[2]=0: $8000 page 4 first byte (game 2's number, 2)
;   07  game 2, bank[2]=1: $8000 page 5 first byte (5)
;   08  game 0, bank[0]=0: $0400 page 0 offset $400 (0)
;   09  game 0, bank[0]=1: $0400 page 1 offset $400 (1)
;   0A  game 0's stamp read raw, without XOR ($80, the inversion of 0)
;
; ROM id 25. The bootstrap ends at $001B, the four $00 pad bytes sit at $00FC-$00FF, and the
; ordinary program starts at $0100, so the linear scan resynchronises and decodes the store sites
; at true boundaries. Five literal LD ($FFF0),A sites give the scan its Seo Jin family; the bank
; registers are written through HL, so no LD ($FFFD-$FFFF),A site counts for Sega.

.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 16
BANKSIZE $8000
BANKS 16
.ENDRO

.EMPTYFILL $FF

.DEFINE ROM_ID 25
.DEFINE RAMBASE $C200
.DEFINE STAMP $0380

; The bootstrap runs from ROM at $0000. Its bytes are the intended instruction XOR $80, so the
; board's inversion turns each back into the intended byte. It copies [prog_start, prog_end) to
; work RAM at $C200, XORing each byte with $80 to undo the inversion, then jumps there.
.BANK 0 SLOT 0
.ORG $0000
boot:
    .DB $F3 ~ $80                                  ; di
    .DB $31 ~ $80, $F0 ~ $80, $DF ~ $80            ; ld sp,$DFF0
    .DB $21 ~ $80                                  ; ld hl,prog_start
    .DB ((prog_start & $FF) ~ $80), (((prog_start >> 8) & $FF) ~ $80)
    .DB $11 ~ $80                                  ; ld de,RAMBASE
    .DB ((RAMBASE & $FF) ~ $80), (((RAMBASE >> 8) & $FF) ~ $80)
    .DB $01 ~ $80                                  ; ld bc,prog_end - prog_start
    .DB (((prog_end - prog_start) & $FF) ~ $80), ((((prog_end - prog_start) >> 8) & $FF) ~ $80)
copy:
    .DB $7E ~ $80                                  ; ld a,(hl)
    .DB $EE ~ $80, $80 ~ $80                       ; xor $80
    .DB $12 ~ $80                                  ; ld (de),a
    .DB $23 ~ $80                                  ; inc hl
    .DB $13 ~ $80                                  ; inc de
    .DB $0B ~ $80                                  ; dec bc
    .DB $78 ~ $80                                  ; ld a,b
    .DB $B1 ~ $80                                  ; or c
    .DB $C2 ~ $80                                  ; jp nz,copy
    .DB ((copy & $FF) ~ $80), (((copy >> 8) & $FF) ~ $80)
    .DB $C3 ~ $80                                  ; jp RAMBASE
    .DB ((RAMBASE & $FF) ~ $80), (((RAMBASE >> 8) & $FF) ~ $80)

; Four NOP pad bytes so a decoded instruction that starts just before them lands inside them and
; the sweep resynchronises on $0100.
.ORG $00FC
    .DB $00, $00, $00, $00

; The ordinary program, stored as intended bytes so the scan sees its $32 $F0 $FF store sites. It
; runs from work RAM after the copy. The mailbox is initialised inline, not through mailbox.inc's
; mb_init, because that routine reads the magic from ROM and the board inverts ROM reads; the
; magic is written as immediates instead. mb_record and mb_done read only work RAM.
.ORG $0100
prog_start:
    di
    ld sp,$DFF0
    ld hl,$C100
    ld b,0
    xor a
init_clear:
    ld (hl),a
    inc hl
    djnz init_clear
    ld a,$43
    ld ($C100),a
    ld a,$4D
    ld ($C101),a
    ld a,$44
    ld ($C102),a
    ld a,$47
    ld ($C103),a
    ld a,1
    ld ($C104),a
    ld a,$80
    ld ($C105),a
    ld a,ROM_ID
    ld ($C107),a

    ; 01: game 0's first-1 KiB stamp.
    ld a,(STAMP)
    xor $80
    ld l,a
    ld h,0
    ld a,$01
    call mb_record - prog_start + RAMBASE

    ; 02: game 1's stamp.
    ld a,1
    ld ($FFF0),a
    ld a,(STAMP)
    xor $80
    ld l,a
    ld h,0
    ld a,$02
    call mb_record - prog_start + RAMBASE

    ; 03: game 2's stamp.
    ld a,2
    ld ($FFF0),a
    ld a,(STAMP)
    xor $80
    ld l,a
    ld h,0
    ld a,$03
    call mb_record - prog_start + RAMBASE

    ; 04: game 1, bank[1]=0, page 2's first byte.
    ld a,1
    ld ($FFF0),a
    xor a
    ld hl,$FFFE
    ld (hl),a
    ld a,($4000)
    xor $80
    ld l,a
    ld h,0
    ld a,$04
    call mb_record - prog_start + RAMBASE

    ; 05: game 1, bank[1]=1, page 3's first byte.
    ld a,1
    ld hl,$FFFE
    ld (hl),a
    ld a,($4000)
    xor $80
    ld l,a
    ld h,0
    ld a,$05
    call mb_record - prog_start + RAMBASE

    ; 06: game 2, bank[2]=0, page 4's first byte.
    ld a,2
    ld ($FFF0),a
    xor a
    ld hl,$FFFF
    ld (hl),a
    ld a,($8000)
    xor $80
    ld l,a
    ld h,0
    ld a,$06
    call mb_record - prog_start + RAMBASE

    ; 07: game 2, bank[2]=1, page 5's first byte.
    ld a,1
    ld hl,$FFFF
    ld (hl),a
    ld a,($8000)
    xor $80
    ld l,a
    ld h,0
    ld a,$07
    call mb_record - prog_start + RAMBASE

    ; 08: game 0, bank[0]=0, page 0's $0400.
    xor a
    ld ($FFF0),a
    ld hl,$FFFD
    ld (hl),a
    ld a,($0400)
    xor $80
    ld l,a
    ld h,0
    ld a,$08
    call mb_record - prog_start + RAMBASE

    ; 09: game 0, bank[0]=1, page 1's $4400.
    ld a,1
    ld hl,$FFFD
    ld (hl),a
    ld a,($0400)
    xor $80
    ld l,a
    ld h,0
    ld a,$09
    call mb_record - prog_start + RAMBASE

    ; 0A: game 0's stamp read raw, without XOR: $80 when the board inverts.
    xor a
    ld ($FFF0),a
    ld a,(STAMP)
    ld l,a
    ld h,0
    ld a,$0A
    call mb_record - prog_start + RAMBASE

    call mb_done - prog_start + RAMBASE
spin:
    jr spin

.INCLUDE "mailbox.inc"
prog_end:

; Game 0's stamp and the four page markers the sweep reads, all in bank 0.
.ORG STAMP
    .DB 0, $FF, "cogmaster sj"
.ORG $0400
    .DB 0
.ORG $4000
    .DB 1
.ORG $4400
    .DB 1

; Game 1: its number at byte 0 (page 2's first byte), its stamp, and page 3's first byte.
.BANK 1 SLOT 0
.ORG $0000
    .DB 1
.ORG STAMP
    .DB 1, $FE, "cogmaster sj"
.ORG $4000
    .DB 3

; Game 2: its number at byte 0 (page 4's first byte), its stamp, and page 5's first byte.
.BANK 2 SLOT 0
.ORG $0000
    .DB 2
.ORG STAMP
    .DB 2, $FD, "cogmaster sj"
.ORG $4000
    .DB 5

; Games 3 to 15: their number and complement at $0380 of the first 1 KiB.
.REPT 13 INDEX I
.BANK I + 3 SLOT 0
.ORG STAMP
    .DB I + 3, $FF - (I + 3), "cogmaster sj"
.ENDR
