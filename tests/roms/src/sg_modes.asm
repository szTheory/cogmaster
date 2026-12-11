; Owned headerless Graphics I and II scenes for the SG-1000 (MIT). The same program as
; legacy_modes.asm, built with no TMR SEGA header so the machine is decided by the .sg extension,
; and with the SG register values: Graphics I is R0 $00, Graphics II is R0 $02 (R0 bit 1), with
; R1 $C0 turning the display on. R1 $D0 would select text (R1 bit 4), which the core faults, so
; there is no text table here. The SG-1000's TMS9918A has no colour RAM, so legacy_modes.asm
; skips its colour RAM loop when HEADERLESS is defined.
;
; Fault prevented: an SG-1000 image that carries a Master System header, or programs the Master
; System register values, would prove the wrong machine. One wrapper builds the two variants
; (tests/fixtures/tests.cmake); each is 32 KiB and headerless.
.IFNDEF V_SG_G1
.IFNDEF V_SG_G2
.FAIL "sg_modes: define one image variant, for example -D V_SG_G1=1"
.ENDIF
.ENDIF
.DEFINE HEADERLESS 1

; The same map header.inc gives a headerless image: one 32 KiB bank in slot 0.
.MEMORYMAP
DEFAULTSLOT 0
SLOT 0 START $0000 SIZE $8000
.ENDME

.ROMBANKMAP
BANKSTOTAL 1
BANKSIZE $8000
BANKS 1
.ENDRO

.INCLUDE "legacy_modes.asm"
