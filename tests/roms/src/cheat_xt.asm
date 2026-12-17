; The interrupt-write fixture: a 32 KiB image that enables the frame interrupt,
; runs IM 1 and records, at the first accepted $0038 interrupt, the byte its
; handler reads at a work-RAM address. With no code active the address holds the
; sentinel $01 the program wrote; an X-Terminator code that names the address is
; written by the core when the CPU accepts the vector, before the handler's first
; instruction, so the same read returns the code's data byte.
;
; The program writes $01 to CODE_ADDR, sets VDP R0 to $04 (M4) and R1 to $60
; (display on plus the frame-interrupt enable at bit 5, IE0), reads the status
; port once to clear a stale flag, then runs `im 1` and `ei` and halts between
; interrupts. The handler reads the status port to release /INT, copies
; CODE_ADDR to LAST_BYTE, counts accepted interrupts and records LAST_BYTE once,
; at the first. The main loop paints CRAM entry 0 from LAST_BYTE, so the picture
; follows the byte as well as the record.
;
; Addresses are fixed and do not overlap: the mailbox occupies $C100-$C1FF, the
; code address is $C300, the scratch bytes are $C310-$C311 and the stack is
; $DFF0. The sentinel $01 is what the handler reads with no code; the code byte
; $42 is what it reads when the interrupt write lands.
;
; Records, value low byte first:
;   01  the byte read at $C300 at the first accepted interrupt: $0001 with no
;       code active, $0042 with an X-Terminator code naming $C300.
;
; The byte is read and written as data only: it is never executed, branched on
; or used as an address. A minimal mode 4 set-up turns the display on: R0 bit 2
; (M4) and R1 bit 6 (SMS-VDP section 2.1); a register write is the value then
; $80 + the register number and a control-port CRAM write to entry 0 is the
; address low byte 0 then $C0 (SMS-VDP section 2.2); reading the status port
; clears the frame interrupt flag and releases /INT (SMS-VDP section 2.6).
; Plain assembly written from SMS-VDP and SMS-CARTRIDGES.

.INCLUDE "header.inc"

.DEFINE ROM_ID 6
.DEFINE CODE_ADDR $C300
.DEFINE LAST_BYTE $C310
.DEFINE COUNT $C311
.DEFINE SCALE_MASK $3F
; The marker bit ORed into the scaled colour, so a zero read still paints a
; visible entry rather than the backdrop.
.DEFINE MARKER_OR $10
; A control-port CRAM write to entry 0 is the address low byte 0 then $C0; the
; two data bytes are the entry's low then high byte (SMS-VDP section 2.2).
.DEFINE CRAM_ENTRY0 $C0

.BANK 0 SLOT 0
.ORG $0000
    di
    ld sp,$DFF0
    jp main

; The maskable-interrupt vector this fixture observes: IM 0 and IM 1 take it.
.ORG $0038
    jp interrupt

; A Pause press changes nothing.
.ORG $0066
    retn

main:
    ld a,ROM_ID
    call mb_init

    xor a
    ld (COUNT),a
    ld (LAST_BYTE),a

    ; The sentinel the handler reads when no code writes the address.
    ld a,$01
    ld (CODE_ADDR),a

    ; Minimal mode 4 with the frame-interrupt enable: R0 = $04 (M4),
    ; R1 = $60 (display on, bit 6, plus IE0, bit 5).
    ld a,$04
    out ($BF),a
    ld a,$80
    out ($BF),a
    ld a,$60
    out ($BF),a
    ld a,$81
    out ($BF),a

    ; Clear a frame flag that rose during set-up (SMS-VDP section 2.6).
    in a,($BF)

    im 1
    ei
loop:
    halt
    ld a,(LAST_BYTE)
    ld c,a
    add a,a
    add a,a
    and SCALE_MASK
    or MARKER_OR
    ld d,a
    ; CRAM entry 0: address low byte 0, then the CRAM write selector. The two
    ; data bytes are the scaled colour's low byte and a zero high byte.
    xor a
    out ($BF),a
    ld a,CRAM_ENTRY0
    out ($BF),a
    ld a,d
    out ($BE),a
    xor a
    out ($BE),a
    jr loop

; The interrupt write lands after the push and before this label: the first
; instruction here reads the byte the core already wrote.
interrupt:                 ; xt-interrupt-oracle
    push af
    push bc
    push de
    push hl
    ; Read the status port: clears the frame flag and releases /INT
    ; (SMS-VDP section 2.6).
    in a,($BF)
    ld a,(CODE_ADDR)
    ld (LAST_BYTE),a
    ld a,(COUNT)
    inc a
    ld (COUNT),a
    cp 1
    jr nz,interrupt_second
    ld a,(LAST_BYTE)
    ld l,a
    ld h,0
    ld a,1
    call mb_record
    jr interrupt_done
interrupt_second:
    cp 3
    jr nz,interrupt_done
    call mb_done
interrupt_done:
    pop hl
    pop de
    pop bc
    pop af
    ei
    reti

.INCLUDE "mailbox.inc"
