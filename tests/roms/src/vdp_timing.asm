; Owned VDP timing diagnostic image: one record measured into the RAM
; mailbox and drawn as NN VVVV, with the mailbox CRC-16 in double-height
; digits, inside the Game Gear window. Geometry and timing: SMS-VDP
; sections 4.3, 4.4 and 4.6; mailbox layout: CONFORMANCE section 4.
;
; Fault prevented: a VDP timing measurement that is printed but never
; judged, an H counter sampled at the wrong point in the handler, and a
; CRC that cannot be checked from a photograph. The image measures and
; never judges; tests/diag/expected.csv holds the verdict.
;
; One source builds every profile. VDP_TIMING_PROFILE picks the header and
; the seal frame: 1 Master System 1, 2 Master System 2, 3 Japanese SMS /
; Mark III, 4 Game Gear. The seal is a named rule, not the second frame:
; 30 on a profile that can take Pause, so a Pause edge inside a 40-frame
; run is captured, and 2 on the Game Gear, which has no Pause NMI.
;
; Record 00 is the H counter at frame-handler entry. The handler's first
; $7F read samples it. The frame interrupt is raised at tick 607 of the
; line (SMS-VDP 4.3 and 4.6). An IM 1 accept is 13 T-states, PUSH AF 11,
; IN A,($BF) samples at T3 of its 4-T-state I/O cycle (10 T-states in),
; and IN A,($7F) samples the same way: the sample is 44 T-states, 132
; master ticks, after the accept starts. The longest instruction before
; the accept is LD A,(nn), 13 T-states = 39 ticks, plus one cycle of tick
; rounding: the sample lies at tick 607 + 0..42 + 132. The H counter
; translation of SMS-VDP 4.3 gives $15..$20 for that window. The row in
; tests/diag/expected.csv is derived from this arithmetic, never from a
; run.
;
; Memory: H sample $C220, frame count $C221. The mailbox is $C100-$C1FF.

.IFNDEF VDP_TIMING_PROFILE
.DEFINE VDP_TIMING_PROFILE 2
.ENDIF
.IF VDP_TIMING_PROFILE == 4
.DEFINE FIXTURE_GG 1
.ENDIF
.IF VDP_TIMING_PROFILE == 3
.DEFINE FIXTURE_REGION_CODE 3
.ENDIF
.INCLUDE "header.inc"

.IFNDEF VDP_TIMING_HEIGHT
.DEFINE VDP_TIMING_HEIGHT 192
.ENDIF
.IF VDP_TIMING_HEIGHT == 224
.DEFINE MODE_BITS $10
.ELSE
.IF VDP_TIMING_HEIGHT == 240
.DEFINE MODE_BITS $08
.ELSE
.DEFINE MODE_BITS $00
.ENDIF
.ENDIF

; A named rule, not the second frame: 30 where a Pause edge can arrive,
; 2 on the Game Gear, which has no Pause NMI.
.IF VDP_TIMING_PROFILE == 4
.DEFINE VDP_TIMING_SEAL_FRAME 2
.ELSE
.DEFINE VDP_TIMING_SEAL_FRAME 30
.ENDIF

.DEFINE ROM_ID 17
.DEFINE H_SAMPLE $C220
.DEFINE FRAME_COUNT $C221

; Name-table tile indices. Tiles 0-15 are the hex digits, so a nibble is
; already its tile index. Tiles 128-159 are the double-height digits.
.DEFINE TILE_SPACE 16
.DEFINE TILE_DASH 17
.DEFINE TILE_V 18
.DEFINE TILE_D 19
.DEFINE TILE_P 20
.DEFINE TILE_T 21
.DEFINE TILE_I 22
.DEFINE TILE_M 23
.DEFINE TILE_N 24
.DEFINE TILE_G 25
.DEFINE TILE_S 26
.DEFINE TILE_C 27
.DEFINE TILE_R 28
.DEFINE TILE_DOUBLE 128
.DEFINE GLYPH_BYTES 928

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    jp main

.ORG $0038
    jp interrupt

.ORG $0066
    retn

main:
    ld a,ROM_ID
    call mb_init
    xor a
    ld (H_SAMPLE),a
    ld (FRAME_COUNT),a
    ; R0 = $F6: M4 and M2, the mask and both locks, as the other Mode 4 fixtures.
    ld a,$F6
    out ($BF),a
    ld a,$80
    out ($BF),a
    ; R1 = display on, frame interrupt enabled, screen height.
    ld a,$60 | MODE_BITS
    out ($BF),a
    ld a,$81
    out ($BF),a
    call upload_glyphs
    call fill_names
    call clear_sat
    call set_palette
    call expand_double
    call draw_header
    im 1
    ei
wait_seal:
    halt
    ld a,(FRAME_COUNT)
    cp VDP_TIMING_SEAL_FRAME
    jr c,wait_seal
    di
    ; Record 00: the H counter at frame-handler entry.
    ld a,(H_SAMPLE)
    ld l,a
    ld h,0
    ld a,0
    call mb_record
    call mb_done
    call draw_values
    ei
forever:
    halt
    jr forever

; The frame handler. Its first $7F read is the H sample; it is stored
; before any other counter read. The accept and the two IN instructions
; are the 132 ticks the derived row names.
interrupt:
    push af
    in a,($BF)          ; acknowledge the frame interrupt
    in a,($7F)          ; first $7F sample: H at handler entry
    ld (H_SAMPLE),a
    ld a,(FRAME_COUNT)
    inc a
    ld (FRAME_COUNT),a
    pop af
    ei
    reti

upload_glyphs:
    xor a
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld hl,glyphs
    ld de,GLYPH_BYTES
ug_loop:
    ld a,(hl)
    out ($BE),a
    inc hl
    dec de
    ld a,d
    or e
    jr nz,ug_loop
    ret

fill_names:
    xor a
    out ($BF),a
    ld a,$78
    out ($BF),a
    ld de,896
fn_loop:
    ld a,TILE_SPACE
    out ($BE),a
    ld a,$F0
    out ($BE),a
    dec de
    ld a,d
    or e
    jr nz,fn_loop
    ret

clear_sat:
    xor a
    out ($BF),a
    ld a,$7F
    out ($BF),a
    ld a,$D0
    out ($BE),a
    ret

set_palette:
    xor a
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld b,32
.IFDEF FIXTURE_GG
    ld b,64
.ENDIF
    xor a
sp_loop:
    out ($BE),a
    djnz sp_loop
    ld a,15
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$3F
    out ($BE),a
    ret

; Copy the sixteen normal hex digits into double-height tiles at $1000:
; each 4-row half of the glyph is written with every row doubled, so the
; CRC reads as an 8 by 16 digit over two tile rows.
expand_double:
    ld hl,glyphs
    ld de,$1000
    ld b,16
ed_all:
    push bc
    push de
    push hl
    call expand_digit
    pop hl
    pop de
    pop bc
    ld a,l
    add a,32
    ld l,a
    jr nc,ed_src_nc
    inc h
ed_src_nc:
    ld a,e
    add a,64
    ld e,a
    jr nc,ed_dst_nc
    inc d
ed_dst_nc:
    djnz ed_all
    ret

expand_digit:
    ld a,e
    out ($BF),a
    ld a,d
    or $40
    out ($BF),a
    ; Top tile: source rows 0-3, each row written twice with its four
    ; planes (the same byte) side by side.
    ld b,4
ex_top:
    ld a,(hl)
    call write_row4
    call write_row4
    inc hl
    inc hl
    inc hl
    inc hl
    djnz ex_top
    ; Bottom tile: source rows 4-7.
    ld b,4
ex_bot:
    ld a,(hl)
    call write_row4
    call write_row4
    inc hl
    inc hl
    inc hl
    inc hl
    djnz ex_bot
    ret

write_row4:
    out ($BE),a
    out ($BE),a
    out ($BE),a
    out ($BE),a
    ret

draw_header:
    ld b,$F0
    ld hl,$384C
    ld de,header_title
    call put_string
    ld hl,$388C
    ld de,header_profile
    call put_string
    ld hl,$3B8C
    ld de,header_crc
    call put_string
    ret

; Record 00 at row 3, columns 6-12, then the CRC at rows 15-16, columns
; 6-9. A record with flags bit 0 clear draws dashes, never 0000.
draw_values:
    ld hl,$38CC
    ld b,$F0
    xor a
    call put_cell
    inc hl
    inc hl
    xor a
    call put_cell
    inc hl
    inc hl
    ld a,TILE_SPACE
    call put_cell
    inc hl
    inc hl
    ld a,($C111)
    and 1
    jr z,draw_dashes
    xor a
    call put_cell
    inc hl
    inc hl
    xor a
    call put_cell
    inc hl
    inc hl
    ld a,(H_SAMPLE)
    ld d,a
    ld a,d
    rrca
    rrca
    rrca
    rrca
    and $0F
    call put_cell
    inc hl
    inc hl
    ld a,d
    and $0F
    call put_cell
    jr draw_crc
draw_dashes:
    ld a,TILE_DASH
    call put_cell
    inc hl
    inc hl
    ld a,TILE_DASH
    call put_cell
    inc hl
    inc hl
    ld a,TILE_DASH
    call put_cell
    inc hl
    inc hl
    ld a,TILE_DASH
    call put_cell
draw_crc:
    ld hl,$3BCC
    ld b,$F0
    ld a,($C109)
    ld d,a
    ld a,d
    rrca
    rrca
    rrca
    rrca
    and $0F
    call put_crc_pair
    inc hl
    inc hl
    ld a,d
    and $0F
    call put_crc_pair
    inc hl
    inc hl
    ld a,($C108)
    ld d,a
    ld a,d
    rrca
    rrca
    rrca
    rrca
    and $0F
    call put_crc_pair
    inc hl
    inc hl
    ld a,d
    and $0F
    call put_crc_pair
    ret

; A = tile index, HL = name-table cell, B = attribute byte.
put_cell:
    push af
    ld a,l
    out ($BF),a
    ld a,h
    or $40
    out ($BF),a
    pop af
    out ($BE),a
    ld a,b
    out ($BE),a
    ret

; HL = name-table cell, DE = $FF-terminated tile-index string, B = attribute.
put_string:
    ld a,l
    out ($BF),a
    ld a,h
    or $40
    out ($BF),a
ps_loop:
    ld a,(de)
    cp $FF
    ret z
    out ($BE),a
    ld a,b
    out ($BE),a
    inc de
    jr ps_loop

; A = digit, HL = top name-table cell, B = attribute. Writes the top tile
; at HL and the bottom tile 64 bytes on, two tile rows tall.
put_crc_pair:
    push af
    add a,a
    add a,TILE_DOUBLE
    push af
    ld a,l
    out ($BF),a
    ld a,h
    or $40
    out ($BF),a
    pop af
    out ($BE),a
    ld a,b
    out ($BE),a
    pop af
    add a,a
    add a,TILE_DOUBLE+1
    push hl
    push de
    ld de,64
    add hl,de
    pop de
    push af
    ld a,l
    out ($BF),a
    ld a,h
    or $40
    out ($BF),a
    pop af
    out ($BE),a
    ld a,b
    out ($BE),a
    pop hl
    ret

header_title:
    .DB TILE_V,TILE_D,TILE_P,TILE_SPACE,TILE_T,TILE_I,TILE_M,TILE_I,TILE_N,TILE_G,$FF
header_profile:
    .DB TILE_S,TILE_M,TILE_S,2,$FF
header_crc:
    .DB TILE_C,TILE_R,TILE_C,$FF

; Sixteen hex digits, space, dash and the letters the header needs. Each
; tile is 8 rows of 4 plane bytes, the same byte in every plane, so a set
; pixel is colour 15 and a clear one is the backdrop.
glyphs:
    ; 0
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$6E,$6E,$6E,$6E,$76,$76,$76,$76,$66,$66,$66,$66,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; 1
    .DB $18,$18,$18,$18,$38,$38,$38,$38,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$7E,$7E,$7E,$7E,$00,$00,$00,$00
    ; 2
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$06,$06,$06,$06,$0C,$0C,$0C,$0C,$30,$30,$30,$30,$60,$60,$60,$60,$7E,$7E,$7E,$7E,$00,$00,$00,$00
    ; 3
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$06,$06,$06,$06,$1C,$1C,$1C,$1C,$06,$06,$06,$06,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; 4
    .DB $0C,$0C,$0C,$0C,$1C,$1C,$1C,$1C,$3C,$3C,$3C,$3C,$6C,$6C,$6C,$6C,$7E,$7E,$7E,$7E,$0C,$0C,$0C,$0C,$0C,$0C,$0C,$0C,$00,$00,$00,$00
    ; 5
    .DB $7E,$7E,$7E,$7E,$60,$60,$60,$60,$7C,$7C,$7C,$7C,$06,$06,$06,$06,$06,$06,$06,$06,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; 6
    .DB $1C,$1C,$1C,$1C,$30,$30,$30,$30,$60,$60,$60,$60,$7C,$7C,$7C,$7C,$66,$66,$66,$66,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; 7
    .DB $7E,$7E,$7E,$7E,$06,$06,$06,$06,$0C,$0C,$0C,$0C,$18,$18,$18,$18,$30,$30,$30,$30,$30,$30,$30,$30,$30,$30,$30,$30,$00,$00,$00,$00
    ; 8
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$66,$66,$66,$66,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; 9
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$66,$66,$66,$66,$3E,$3E,$3E,$3E,$06,$06,$06,$06,$0C,$0C,$0C,$0C,$38,$38,$38,$38,$00,$00,$00,$00
    ; A
    .DB $18,$18,$18,$18,$3C,$3C,$3C,$3C,$66,$66,$66,$66,$66,$66,$66,$66,$7E,$7E,$7E,$7E,$66,$66,$66,$66,$66,$66,$66,$66,$00,$00,$00,$00
    ; B
    .DB $7C,$7C,$7C,$7C,$66,$66,$66,$66,$66,$66,$66,$66,$7C,$7C,$7C,$7C,$66,$66,$66,$66,$66,$66,$66,$66,$7C,$7C,$7C,$7C,$00,$00,$00,$00
    ; C
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; D
    .DB $78,$78,$78,$78,$6C,$6C,$6C,$6C,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$6C,$6C,$6C,$6C,$78,$78,$78,$78,$00,$00,$00,$00
    ; E
    .DB $7E,$7E,$7E,$7E,$60,$60,$60,$60,$60,$60,$60,$60,$7C,$7C,$7C,$7C,$60,$60,$60,$60,$60,$60,$60,$60,$7E,$7E,$7E,$7E,$00,$00,$00,$00
    ; F
    .DB $7E,$7E,$7E,$7E,$60,$60,$60,$60,$60,$60,$60,$60,$7C,$7C,$7C,$7C,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$00,$00,$00,$00
    ; space
    .DB $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
    ; dash
    .DB $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$7E,$7E,$7E,$7E,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
    ; V
    .DB $66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$18,$18,$18,$18,$00,$00,$00,$00
    ; D
    .DB $78,$78,$78,$78,$6C,$6C,$6C,$6C,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$66,$6C,$6C,$6C,$6C,$78,$78,$78,$78,$00,$00,$00,$00
    ; P
    .DB $7C,$7C,$7C,$7C,$66,$66,$66,$66,$66,$66,$66,$66,$7C,$7C,$7C,$7C,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$00,$00,$00,$00
    ; T
    .DB $7E,$7E,$7E,$7E,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$00,$00,$00,$00
    ; I
    .DB $3C,$3C,$3C,$3C,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; M
    .DB $63,$63,$63,$63,$77,$77,$77,$77,$7F,$7F,$7F,$7F,$6B,$6B,$6B,$6B,$63,$63,$63,$63,$63,$63,$63,$63,$63,$63,$63,$63,$00,$00,$00,$00
    ; N
    .DB $66,$66,$66,$66,$76,$76,$76,$76,$7E,$7E,$7E,$7E,$7E,$7E,$7E,$7E,$6E,$6E,$6E,$6E,$66,$66,$66,$66,$66,$66,$66,$66,$00,$00,$00,$00
    ; G
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$60,$60,$60,$60,$6E,$6E,$6E,$6E,$66,$66,$66,$66,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; S
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$60,$60,$60,$60,$3C,$3C,$3C,$3C,$06,$06,$06,$06,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; C
    .DB $3C,$3C,$3C,$3C,$66,$66,$66,$66,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$60,$66,$66,$66,$66,$3C,$3C,$3C,$3C,$00,$00,$00,$00
    ; R
    .DB $7C,$7C,$7C,$7C,$66,$66,$66,$66,$66,$66,$66,$66,$7C,$7C,$7C,$7C,$6C,$6C,$6C,$6C,$66,$66,$66,$66,$66,$66,$66,$66,$00,$00,$00,$00

.INCLUDE "mailbox.inc"
