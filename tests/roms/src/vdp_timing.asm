; Owned VDP timing diagnostic image: the fixed record set 00-0F measured
; into the RAM mailbox and drawn as NN VVVV (or NN ---- when the profile or
; the run cannot measure the record), with the mailbox CRC-16 in
; double-height digits, inside the Game Gear window. Geometry and timing:
; SMS-VDP sections 3.3, 4.3, 4.4, 4.5 and 4.6; the H latch and open bus:
; SMS-SYSTEM sections 4 and 9; mailbox layout: CONFORMANCE section 4.
;
; Fault prevented: a VDP timing measurement that is printed but never
; judged, an H counter sampled at the wrong point in the handler, a record
; the profile cannot measure reading as a zero, and a CRC that cannot be
; checked from a photograph. The image measures and never judges;
; tests/diag/expected.csv holds the verdict, and no branch here compares a
; measured value with an expected one.
;
; Byte layout, stated once: every record is a u16 whose low byte is the
; measurement and whose high byte is zero, except record 09, which is the
; second H-latch sample minus the first in the low byte. An id the profile
; or the run cannot measure is written with flags bit 0 clear and value
; zero, so a zero never reads as a measurement.
;
; Record set:
;   00 H at frame-handler entry
;   01 H at line-handler entry
;   02 first V sample after the $3F-to-$40 increment
;   03 H at frame-interrupt acceptance
;   04 H at line-interrupt acceptance
;   05 V at the line-interrupt reload edge
;   06 the scheduled mid-field reg-9 write marker (the per-field latch is
;      measured by the pinned frame digests at frames 59-62, not by a guest
;      read)
;   07 SMS1 zoom slot collision flag (valid only on profile 1; invalid on
;      the other profiles, which have no SMS1 zoom slot rule)
;   08 open-bus byte (valid on the SMS profiles; invalid on the Game Gear)
;   09 second H-latch sample minus the first (invalid on the Game Gear, no TH)
;   0A V at the Pause NMI entry (invalid on the Game Gear, no Pause NMI)
;   0B V at $0066 entry (invalid on the Game Gear, no Pause NMI)
;   0C-0F reserved (invalid on every profile)
;
; One source builds every profile. VDP_TIMING_PROFILE picks the header and
; the seal frame: 1 Master System 1, 2 Master System 2, 3 Japanese SMS /
; Mark III, 4 Game Gear. The seal is a named rule: 30 on a profile that can
; take Pause, so a Pause edge inside a 40-frame run is captured, and 2 on
; the Game Gear, which has no Pause NMI.
;
; Record 06 is the vertical-scroll latch. The image writes R9=8 at line 100
; of field 60 and restores R9=0 at line 0 of field 61; the field latch at
; tick 600 of line 261 sits between them (SMS-VDP 3.3 and 4.7;
; docs/hardware/video.md). Under the per-field latch frame 60 is the frame-59
; picture, frame 61 is the page scrolled one tile row and frame 62 is the
; frame-59 picture again. A per-line or immediate write would apply to the
; remainder of field 60, so frame 60 would differ from frame 59. The
; VDP_TIMING_LATCH_CONTROL build writes R9 in the vblank before the field
; latch, at the frame-59 interrupt, so the same scroll appears one field
; earlier; the pinned frame digests at 59-62 are the observation.

; Records 00 and 03 are the two reads of one frame handler: 03 is the first
; $7F sample, the acceptance position; 00 is the sample after the status
; acknowledge, the handler entry. Records 01 and 04 are the same pair in the
; line handler, and 05 is the V sample there. The handler tells the two
; interrupts apart by status bit 7 (the frame flag), then acknowledges.
;
; Record 09 counts two TH low-to-high captures. The second is 153 ticks
; after the first by the listing's cycle counts (the first OUT's remaining
; T-state, IN 11, LD C,A 4, LD A,n 7, OUT 11, LD A,n 7 and the last OUT's
; write at T3, 10), so the difference is 38 or 39 H counts on a line with
; no H jump in the window (SMS-VDP section 4.3).
;
; Memory: records and counters $C220-$C22F. The mailbox is $C100-$C1FF.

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

; Record 06's schedule: R9=8 at line 100 of the runner's frame 60, R9=0 at
; line 0 of frame 61. The field latch at tick 600 of line 261 sits between
; them (SMS-VDP 3.3 and 4.7; docs/hardware/video.md). The image spends its
; first three frames in setup with interrupts off, so FRAME_COUNT, which
; counts the interrupts the handler has taken, lags the runner's frame
; number by VDP_TIMING_SETUP_FRAMES; the comparisons below subtract it.
.DEFINE VDP_TIMING_SETUP_FRAMES 3
.DEFINE VDP_TIMING_LATCH_WRITE_FIELD 60
.DEFINE VDP_TIMING_LATCH_RESTORE_FIELD 61

.DEFINE ROM_ID 17
.DEFINE H_FRAME $C220
.DEFINE FRAME_COUNT $C221
.DEFINE H_ACC_FRAME $C223
.DEFINE H_LINE $C224
.DEFINE H_ACC_LINE $C225
.DEFINE V_LINE $C226
.DEFINE V_BOUND $C227
.DEFINE NMI_V $C228
.DEFINE NMI_COUNT $C229
.DEFINE R9_MARK $C22A
.DEFINE OPEN_BUS $C22B
.DEFINE LATCH_DONE $C22C
.DEFINE H_LATCH_DIFF $C22D
.DEFINE H_ACC $C22E
.DEFINE ZOOM_COLLIDE $C22F
.DEFINE MB_COUNT_ADDR $C106
.DEFINE MB_RECORDS_ADDR $C110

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
.DEFINE TILE_J 29
.DEFINE TILE_DOUBLE 128
.DEFINE GLYPH_BYTES 960

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
.IFDEF VDP_TIMING_HOSTILE
    jp hostile
.ELSE
    jp main
.ENDIF

.ORG $0038
.IFDEF VDP_TIMING_HOSTILE
    reti
.ELSE
    jp interrupt
.ENDIF

.ORG $0066
.IFDEF VDP_TIMING_HOSTILE
    retn
.ELSE
    jp nmi
.ENDIF

main:
    ld a,ROM_ID
    call mb_init
    xor a
    ld hl,$C220
    ld b,16
clear_vars:
    ld (hl),a
    inc hl
    djnz clear_vars
    ; R0 = $F6: M4 and M2, the mask and both locks, IE1 enabled, as the
    ; other Mode 4 fixtures.
    ld a,$F6
    out ($BF),a
    ld a,$80
    out ($BF),a
    ; R1 = display on, frame interrupt enabled, screen height. Profile 1 also
    ; sets sprite zoom (bit 0), so the two sprites record 07 places are
    ; doubled horizontally on the SMS1 where the zoom slot rule applies.
    ld a,$60 | MODE_BITS
.IF VDP_TIMING_PROFILE == 1
    or 1
.ENDIF
    out ($BF),a
    ld a,$81
    out ($BF),a
    ; R10 = 191: the counter underflows on the last active line, so the
    ; line interrupt fires there once per frame, clear of the frame
    ; interrupt at line 192 (SMS-VDP section 4.5).
    ld a,191
    out ($BF),a
    ld a,$8A
    out ($BF),a
    ; R5 = $7F on the SMS1: the sprite attribute table sits at $3F00 with A7
    ; set, so the 256-byte table is whole there (R5 bit 0 gates A7 on the
    ; SMS1, SMS-VDP sections 3.1 and 3.4). The other profiles keep the reset
    ; R5, so their pages are unchanged.
.IF VDP_TIMING_PROFILE == 1
    ld a,$7F
    out ($BF),a
    ld a,$85
    out ($BF),a
.ENDIF
    call upload_glyphs
    call fill_names
    call clear_sat
.IF VDP_TIMING_PROFILE == 1
    call setup_zoom_sprites
.ENDIF
    call set_palette
    call expand_double
    call draw_header

    ; Record 02: the first V sample after the $3F-to-$40 increment
    ; (SMS-VDP section 4.4).
wait_v3f:
    in a,($7E)
    cp $3F
    jr nz,wait_v3f
wait_v40:
    in a,($7E)
    cp $3F
    jr z,wait_v40
    ld (V_BOUND),a

    ; Record 08: the open-bus byte after LD A,$12, the form the measurement
    ; list names (SMS-SYSTEM section 9). $FF on the Master System 2 and the
    ; Game Gear; the SMS1 retains the last driven byte, the IN's port operand.
    ld a,$12
    in a,($3E)
    ld (OPEN_BUS),a

.IF VDP_TIMING_PROFILE == 1
    ; Record 07: two zoomed sprites 15 pixels apart on line 150 (X 100 and
    ; 115, pattern columns 0 and 7 opaque). The wiki last-four rule leaves
    ; neither 8 px sprite wide, so they do not overlap and the collision flag
    ; stays clear; MAME's first-four model would widen both and collide at
    ; dot 115 (SMS-VDP sections 3.6 and 10; CONFORMANCE section 4). Clear the
    ; collision flag left by the frames before the sprite table was set, wait
    ; for the beam to finish line 150, then read status bit 5.
    in a,($BF)
wait_line151:
    in a,($7E)
    cp $97
    jr nz,wait_line151
    in a,($BF)
    and $20
    jr z,zoom_clear
    ld a,1
    jr zoom_store
zoom_clear:
    xor a
zoom_store:
    ld (ZOOM_COLLIDE),a
.ENDIF

    ; Drop any pending frame or line flag before enabling interrupts.
    in a,($BF)
    im 1
    ei
wait_seal:
    halt
    ld a,(FRAME_COUNT+1)
    or a
    jr nz,sealed
    ld a,(FRAME_COUNT)
    cp VDP_TIMING_SEAL_FRAME
    jr c,wait_seal
sealed:
    di
    ; Record 06 records that the image schedules the mid-field write. The
    ; latch itself is not guest-readable (the VDP has no framebuffer
    ; readback), so the pinned frame digests are the evidence and the CSV
    ; citation names the latch fixture.
    ld a,1
    ld (R9_MARK),a
    ; Record 09: two TH low-to-high captures, after the handler records are
    ; collected because the first capture freezes every later $7F read.
    in a,($7E)
    ld b,a
wait_v_change:
    in a,($7E)
    cp b
    jr z,wait_v_change
    ld a,$DD
    out ($3F),a
    ld a,$FD
    out ($3F),a
    in a,($7F)
    ld c,a
    ld a,$DD
    out ($3F),a
    ld a,$FD
    out ($3F),a
    in a,($7F)
    sub c
    ld (H_LATCH_DIFF),a
    call seal_records
    call draw_page1
    ei
forever:
    halt
    ; Record 06: run the scheduled write once, when the frame interrupt at
    ; line 192 of the runner's frame 59 has advanced the 16-bit counter to
    ; 56 (VDP_TIMING_LATCH_WRITE_FIELD - 1 - VDP_TIMING_SETUP_FRAMES). The
    ; guard stops a re-entry on the line interrupt that wakes the loop
    ; before the next frame interrupt.
    ld a,(LATCH_DONE)
    or a
    jr nz,latch_guard_done
    ld a,(FRAME_COUNT+1)
    or a
    jr nz,latch_guard_done
    ld a,(FRAME_COUNT)
    cp VDP_TIMING_LATCH_WRITE_FIELD - 1 - VDP_TIMING_SETUP_FRAMES
    jr nz,latch_guard_done
.IFDEF VDP_TIMING_LATCH_CONTROL
    ; The control build writes in the vblank before the field latch, at the
    ; frame-59 interrupt, so the same scroll reaches frame 60.
    call latch_write
    call wait_v100
    call latch_restore
.ELSE
    ; The default build reaches line 100 of field 60, writes R9, then waits
    ; for line 0 of field 61, after the field latch at the end of field 60.
    call wait_v100
    call latch_write
    call wait_v0
    call latch_restore
.ENDIF
    ld a,1
    ld (LATCH_DONE),a
    jr forever
latch_guard_done:
    ld de,330
    call frame_equals
    jr nz,check_page1
    ; The page draw is a few thousand T-states, well inside the 47k-tick
    ; VBlank window (SMS-VDP section 4.6). Interrupts stay off across it so
    ; the handler's status read cannot clear the control-port write latch
    ; between the two bytes of a cell address (SMS-VDP section 2.6).
    di
    call draw_page2
    ei
    jr forever
check_page1:
    ld de,630
    call frame_equals
    jr nz,forever
    di
    call draw_page1
    ei
    jr forever

; Z set when the 16-bit FRAME_COUNT equals DE.
frame_equals:
    ld a,(FRAME_COUNT)
    cp e
    ret nz
    ld a,(FRAME_COUNT+1)
    cp d
    ret

; Poll $7E until the V counter reads line 100 ($64). Uses A only, because
; the frame handler clobbers HL.
wait_v100:
    in a,($7E)
    cp $64
    jr nz,wait_v100
    ret

; Poll $7E until line 0 of the field the schedule names. The 16-bit counter
; is checked in an instruction, so a stale line 0 of an earlier field cannot
; pass: the block runs at frame 59, so the high byte is zero. Uses A only,
; because the frame handler clobbers HL.
wait_v0:
    in a,($7E)
    or a
    jr nz,wait_v0
    ld a,(FRAME_COUNT+1)
    or a
    jr nz,wait_v0
    ld a,(FRAME_COUNT)
    cp VDP_TIMING_LATCH_RESTORE_FIELD - 1 - VDP_TIMING_SETUP_FRAMES
    jr nz,wait_v0
    ret

; Write R9=8. The interrupts-off bracket protects the two-byte control write
; from the handler's status read, which clears the control-port write latch
; (SMS-VDP section 2.6), exactly as the page draws are bracketed.
latch_write:
    di
    ld a,8
    out ($BF),a
    ld a,$89
    out ($BF),a
    ei
    ret

; Restore R9=0 in the same bracket.
latch_restore:
    di
    xor a
    out ($BF),a
    ld a,$89
    out ($BF),a
    ei
    ret

; The frame and line handler. Its first $7F read is the acceptance sample;
; the read after the acknowledge is the handler entry. The status read
; tells the two sources apart and clears both flags and the control-port
; write latch (SMS-VDP section 2.6), so it must never land between the two
; bytes of a control write: the page draws below run with interrupts off.
; HL is the handler's own counter pointer; the only paths that keep HL live
; are the bracketed draws, so the handler cannot corrupt a cell address.
interrupt:
    push af
    in a,($7F)          ; H at acceptance
    ld (H_ACC),a
    in a,($BF)          ; status, acknowledge
    bit 7,a
    jr z,line_irq
    in a,($7F)          ; H at frame-handler entry
    ld (H_FRAME),a
    ld a,(H_ACC)
    ld (H_ACC_FRAME),a
    ld hl,FRAME_COUNT
    inc (hl)
    jr nz,irq_done
    inc hl
    inc (hl)
    jr irq_done
line_irq:
    in a,($7F)          ; H at line-handler entry
    ld (H_LINE),a
    ld a,(H_ACC)
    ld (H_ACC_LINE),a
    in a,($7E)          ; V at the reload edge
    ld (V_LINE),a
irq_done:
    pop af
    ei
    reti

; The Pause NMI: V at the assertion and the count the seal reads to decide
; whether the run delivered the stimulus (SMS-SYSTEM section 7).
nmi:
    push af
    in a,($7E)
    ld (NMI_V),a
    ld a,(NMI_COUNT)
    inc a
    ld (NMI_COUNT),a
    pop af
    retn

; Write all sixteen ids in order, then seal the CRC. Records 0A and 0B are
; valid only when the run delivered a Pause NMI.
seal_records:
    ld a,(H_FRAME)
    ld l,a
    ld h,0
    ld a,0
    call mb_record
    ld a,(H_LINE)
    ld l,a
    ld h,0
    ld a,1
    call mb_record
    ld a,(V_BOUND)
    ld l,a
    ld h,0
    ld a,2
    call mb_record
    ld a,(H_ACC_FRAME)
    ld l,a
    ld h,0
    ld a,3
    call mb_record
    ld a,(H_ACC_LINE)
    ld l,a
    ld h,0
    ld a,4
    call mb_record
    ld a,(V_LINE)
    ld l,a
    ld h,0
    ld a,5
    call mb_record
    ld a,(R9_MARK)
    ld l,a
    ld h,0
    ld a,6
    call mb_record
    ; Record 07: the SMS1 zoom slot rule is measured only on profile 1; the
    ; other profiles have no such rule and write it invalid.
.IF VDP_TIMING_PROFILE == 1
    ld a,(ZOOM_COLLIDE)
    ld l,a
    ld h,0
    ld a,7
    call mb_record
.ELSE
    ld a,7
    call mb_record_invalid
.ENDIF
    ; Record 08: the open-bus byte is measured on the SMS profiles; the Game
    ; Gear in SMS mode has no full decode or TH (SMS-SYSTEM sections 4 and 8).
.IF VDP_TIMING_PROFILE == 4
    ld a,8
    call mb_record_invalid
.ELSE
    ld a,(OPEN_BUS)
    ld l,a
    ld h,0
    ld a,8
    call mb_record
.ENDIF
    ; Record 09: the H latch needs TH, which the Game Gear lacks.
.IF VDP_TIMING_PROFILE == 4
    ld a,9
    call mb_record_invalid
.ELSE
    ld a,(H_LATCH_DIFF)
    ld l,a
    ld h,0
    ld a,9
    call mb_record
.ENDIF
    ; Records 0A and 0B: the Pause NMI, which the Game Gear has not.
.IF VDP_TIMING_PROFILE == 4
    ld a,$0A
    call mb_record_invalid
    ld a,$0B
    call mb_record_invalid
.ELSE
    ld a,(NMI_COUNT)
    or a
    jr z,no_nmi
    ld a,(NMI_V)
    ld l,a
    ld h,0
    ld a,$0A
    call mb_record
    ld a,(NMI_V)
    ld l,a
    ld h,0
    ld a,$0B
    call mb_record
    jr reserved
no_nmi:
    ld a,$0A
    call mb_record_invalid
    ld a,$0B
    call mb_record_invalid
.ENDIF
reserved:
    ld a,$0C
    call mb_record_invalid
    ld a,$0D
    call mb_record_invalid
    ld a,$0E
    call mb_record_invalid
    ld a,$0F
    call mb_record_invalid
    call mb_done
    ret

; A = test id. Appends an invalid record (flags bit 0 clear, value zero)
; with mb_record's 4-byte layout; mailbox.inc is unchanged.
mb_record_invalid:
    ld c,a
    ld a,(MB_COUNT_ADDR)
    cp 60
    jr nc,mb_invalid_full
    ld l,a
    inc a
    ld (MB_COUNT_ADDR),a
    ld h,0
    add hl,hl
    add hl,hl
    ld de,MB_RECORDS_ADDR
    add hl,de
    ld (hl),c
    inc hl
    ld (hl),0
    inc hl
    ld (hl),0
    inc hl
    ld (hl),0
    ret
mb_invalid_full:
    ret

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

; Clear the whole 256-byte sprite attribute table to the $D0 end-of-list Y,
; not only entry 0: the scan reads 64 Y bytes, and on a real console the rest
; are whatever VRAM held, so a garbage sprite could set the collision or
; overflow flag. The two sprites record 07 places are written afterwards.
clear_sat:
    xor a
    out ($BF),a
    ld a,$7F
    out ($BF),a
    ld b,0
    ld a,$D0
cs_loop:
    out ($BE),a
    djnz cs_loop
    ret

; Profile 1 only: upload the two-sprite pattern and place the sprites record
; 07 measures. Tile 200 at $1900 has columns 0 and 7 opaque, so a widened
; sprite meets its neighbour at the shared dot; two sprites 15 px apart on
; line 150 (X 100 and 115) collide only when both are widened (SMS-VDP 3.6).
; The SMS SAT is 64 Y bytes at $3F00 and then 64 (X, tile) pairs at $3F80, so
; the first block below writes Y[0], Y[1] and the $D0 terminator Y[2], and the
; second writes X/tile for entries 0 and 1.
.IF VDP_TIMING_PROFILE == 1
setup_zoom_sprites:
    xor a
    out ($BF),a
    ld a,$59
    out ($BF),a
    ld b,32
sz_pattern:
    ld a,$81
    out ($BE),a
    djnz sz_pattern
    xor a
    out ($BF),a
    ld a,$7F
    out ($BF),a
    ld a,$95
    out ($BE),a
    out ($BE),a
    ld a,$D0
    out ($BE),a
    ld a,$80
    out ($BF),a
    ld a,$7F
    out ($BF),a
    ld a,100
    out ($BE),a
    ld a,200
    out ($BE),a
    ld a,115
    out ($BE),a
    ld a,200
    out ($BE),a
    ret
.ENDIF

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
.IFDEF FIXTURE_GG
    ; Native Game Gear palette entry 15 is the 12-bit pair at bytes 30-31; the
    ; SMS entry 15 above is one byte. Set both, so the page reads on the
    ; handheld in either video mode. In SMS mode bytes 30-31 are unused.
    ld a,30
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$FF
    out ($BE),a
    ld a,$0F
    out ($BE),a
.ENDIF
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

; The header sits inside the Game Gear window (rows 3-4, columns 14-23), to
; the right of the record rows, so a photograph of the handheld names the
; profile it came from as well as the Master System picture does.
draw_header:
    ld b,$F0
    ld hl,$38DC
    ld de,header_title
    call put_string
    ld hl,$391C
    ld de,header_profile
    call put_string
    ld hl,$3B8C
    ld de,header_crc
    call put_string
    ret

; Page 1 is records 00-09 on rows 3-12; page 2 is records 0A-0F on rows
; 3-8 with rows 9-12 blank. Row 13 prints the page and its record range;
; rows 15-16 draw the four CRC digits double height.
draw_page1:
    ld hl,$38CC
    ld a,0
    ld b,10
    call draw_rows
    ld hl,$3B4C
    ld de,page1_label
    ld b,$F0
    call put_string
    call draw_crc
    ret

draw_page2:
    ld hl,$38CC
    ld a,$0A
    ld b,6
    call draw_rows
    ld hl,$3A4C
    ld b,4
    call blank_rows
    ld hl,$3B4C
    ld de,page2_label
    ld b,$F0
    call put_string
    call draw_crc
    ret

; A = first record id, B = count, HL = first name-table cell (column 6).
draw_rows:
    ld c,a
dr_loop:
    push bc
    push hl
    ld a,c
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    ld de,MB_RECORDS_ADDR
    add hl,de
    pop de
    push de
    ex de,hl
    call draw_row
    pop hl
    pop bc
    ld de,64
    add hl,de
    inc c
    djnz dr_loop
    ret

; HL = name-table cell at column 6, DE = record address. Draws the id, a
; space and four hex digits, or four dashes when flags bit 0 is clear.
draw_row:
    ld b,$F0
    ld a,(de)
    ld c,a
    rrca
    rrca
    rrca
    rrca
    and $0F
    call put_cell
    inc hl
    inc hl
    ld a,c
    and $0F
    call put_cell
    inc hl
    inc hl
    ld a,TILE_SPACE
    call put_cell
    inc hl
    inc hl
    inc de
    ld a,(de)
    and 1
    jr z,row_dashes
    inc de
    ld a,(de)
    ld c,a
    inc de
    ld a,(de)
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
    inc hl
    inc hl
    ld a,c
    rrca
    rrca
    rrca
    rrca
    and $0F
    call put_cell
    inc hl
    inc hl
    ld a,c
    and $0F
    call put_cell
    ret
row_dashes:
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
    ret

; HL = first cell of a row, B = rows. Blanks columns 6-13 of each row.
blank_rows:
    ld c,8
br_cells:
    call put_space
    dec c
    jr nz,br_cells
    ld de,48
    add hl,de
    djnz blank_rows
    ret

; HL = cell. Writes a space with attribute $F0; HL += 2.
put_space:
    ld a,l
    out ($BF),a
    ld a,h
    or $40
    out ($BF),a
    ld a,TILE_SPACE
    out ($BE),a
    ld a,$F0
    out ($BE),a
    inc hl
    inc hl
    ret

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
.IF VDP_TIMING_PROFILE == 1
    .DB TILE_S,TILE_M,TILE_S,1,$FF
.ELSE
.IF VDP_TIMING_PROFILE == 2
    .DB TILE_S,TILE_M,TILE_S,2,$FF
.ELSE
.IF VDP_TIMING_PROFILE == 3
    .DB TILE_S,TILE_M,TILE_S,TILE_DASH,TILE_J,TILE_P,$FF
.ELSE
    .DB TILE_G,TILE_G,$FF
.ENDIF
.ENDIF
.ENDIF
header_crc:
    .DB TILE_C,TILE_R,TILE_C,$FF
page1_label:
    .DB TILE_P,10,TILE_G,14,TILE_SPACE,1,TILE_SPACE,0,0,TILE_DASH,0,9,$FF
page2_label:
    .DB TILE_P,10,TILE_G,14,TILE_SPACE,2,TILE_SPACE,0,10,TILE_DASH,0,15,$FF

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
    ; J
    .DB $3C,$3C,$3C,$3C,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$18,$0E,$0E,$0E,$0E,$00,$00,$00,$00

.INCLUDE "mailbox.inc"

; The hostile build: it never measures and writes no mailbox. At boot it fills all of VRAM with a
; deterministic multiply-add sequence (fixed seed, no host input), turns the display on and writes
; a legacy mode nibble; every frame it takes the frame flag and writes eight garbage register
; bytes, forcing the nibble through multicolour, text and Graphics I or II with the sprite size
; and magnification bits taken from the same sequence. The guest spins in the legacy span by
; construction; the runner's frame cap and the test timeout are the bound.
;
; Fault prevented: a legacy render loop that a guest can hang. The in-process case bounds one
; call at 69 ticks; this build puts the same span behind a real ROM so a frame cap and a timeout
; are what must hold.
.IFDEF VDP_TIMING_HOSTILE
hostile:
    di
    ld sp,$DFF0
    ; VRAM $0000-$3FFF from the generator, seed $91, x = 5x + 13 (mod 256).
    xor a
    out ($BF),a
    ld a,$40
    out ($BF),a
    ld e,$91
    ld bc,$4000
hostile_fill:
    ld a,e
    ld d,a
    add a,a
    add a,a
    add a,d
    add a,13
    ld e,a
    out ($BE),a
    dec bc
    ld a,b
    or c
    jr nz,hostile_fill
    ; R0 = 0 (Graphics I), R1 = $C0 (display on, 16K VRAM, frame interrupt disabled).
    xor a
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$C0
    out ($BF),a
    ld a,$81
    out ($BF),a
    ; $C300 frame index, $C301 generator seed, $C302 mode cycle.
    xor a
    ld ($C300),a
    ld ($C302),a
    ld a,$5A
    ld ($C301),a
hostile_frame:
    ; Wait for the frame flag; the read acknowledges it.
hostile_wait:
    in a,($BF)
    bit 7,a
    jr z,hostile_wait
    ld a,($C300)
    inc a
    ld ($C300),a
    ; Advance the three-way mode cycle: 0 multicolour, 1 text, 2 Graphics I or II.
    ld a,($C302)
    inc a
    cp 3
    jr c,hostile_cycle_ok
    xor a
hostile_cycle_ok:
    ld ($C302),a
    ld e,a
    ld hl,$C301
    ld c,0
hostile_regs:
    ld a,(hl)
    ld d,a
    add a,a
    add a,a
    add a,d
    add a,13
    ld (hl),a
    ld a,c
    or a
    jr z,hostile_r0
    cp 1
    jr z,hostile_r1
    ld a,d              ; R2-R7: raw garbage
    jr hostile_write
hostile_r0:
    ld a,d
    and $FB             ; M4 clear: never mode 4
    ld d,a
    ld a,e
    cp 2
    jr nz,hostile_r0_clear
    ld a,($C300)
    and 1
    rlca                ; bit 0 to M2
    or d
    jr hostile_write
hostile_r0_clear:
    ld a,d
    and $FD             ; M2 clear for text and multicolour
    jr hostile_write
hostile_r1:
    ld a,d
    and 3               ; sprite size and magnification garbage
    or $C0              ; display on, 16K VRAM, frame interrupt disabled
    ld d,a
    ld a,e
    or a
    jr nz,hostile_r1_not_multi
    ld a,d
    or $08              ; M3 set, M2 and M1 clear: multicolour
    jr hostile_write
hostile_r1_not_multi:
    cp 1
    jr nz,hostile_r1_gfx
    ld a,d
    or $10              ; M1 set, M2 and M3 clear: text
    jr hostile_write
hostile_r1_gfx:
    ld a,d              ; M1 and M3 clear, M2 alternating in R0
hostile_write:
    out ($BF),a
    ld a,c
    or $80
    out ($BF),a
    inc c
    ld a,c
    cp 8
    jr nz,hostile_regs
    jr hostile_frame
.ENDIF
