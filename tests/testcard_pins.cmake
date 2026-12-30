# Pinned frame hashes for the test card and the SG-1000 board fixture. The
# card's crop hash is SHA-256 of frame 60's crop, rows top to bottom, each
# RGB444 pixel low byte first; it is computed from the card's rules by an
# independent script, not by this code. The card's PNG hash is the file the
# runner writes, decoded back to the card by runner.png_file. The SG-1000
# board hash is the crop hash the runner prints at frame 60, a runner-output
# regression lock rather than an independent oracle. Every test reads them
# from here. A changed card or board changes these only together with the
# behaviour revision.
set(COGMASTER_TESTCARD_SHA256_SMS e14d77ce564f0b1498f703134e82e6c1fc718a27c94e49b5a35b95a981857ae7)
set(COGMASTER_TESTCARD_SHA256_GG 7404ed4adc74d6ccbe99f0e157fe0db873e78895834799123cbb04495db5e779)
# SHA-256 of the file cogmaster-run --frames 60 --png 60:FILE writes for the SMS
# card: 256 x 192 RGB, each RGB444 channel times 0x11. runner.png_file checks
# the IHDR and decodes every pixel back to the card before comparing it.
set(COGMASTER_TESTCARD_PNG_SHA256_SMS c4d1160ffb76d0d18c6866687250392f54bd685dae4fe222731d516fbe7a5460)
# SHA-256 of the SG-1000 board fixture sg_board_castle at frame 60, the same
# crop hash the runner prints for --frames 60 --hash. Computed from the
# runner's own output and shared by the runner and libretro tests.
set(COGMASTER_SG_BOARD_SHA256 10e475c765e049d8909d495dd2314a3a0ef1d547de16d1224b166f6c8ee6936f)
# SHA-256 of the cheat_compare fixture at frame 60 with no code active, the same
# crop hash the runner prints for --frames 60 --hash. A runner-output regression
# lock like the SG-1000 board pin, not an independent oracle: it is the anchor
# the code-on frame is judged against, and it is never derived from a cheat run.
set(COGMASTER_CHEAT_BASELINE_SHA256 65e086a8214d3b048990ae7549f270cb0629fbafcc7cfac786490ff45cc04154)
# SHA-256 of the cheat_compare fixture at frame 60 with 008-A6E-E6E active, the
# same crop hash the runner prints for --frames 60 --hash --cheat 008-A6E-E6E.
# A runner-output regression lock like the baseline pin, not an independent
# oracle: the proof of the substitution is this digest differing from
# COGMASTER_CHEAT_BASELINE_SHA256, not this literal alone.
set(COGMASTER_CHEAT_ON_SHA256 3a3ed164e42500a1c5b2d0093f0a813d27dc50d038f330cc100a7e70ece2e6e4)
# SHA-256 of the cheat_ram fixture at frame 60 with no code active, the same
# crop hash the runner prints for --frames 60 --hash. A runner-output regression
# lock like the SG-1000 board pin, not an independent oracle: it is the anchor
# the code-on frame is judged against, and it is never derived from a cheat run.
set(COGMASTER_CHEAT_RAM_BASELINE_SHA256 e250ecbbbec223ddaa0711a82ada6f466233af73cb2f5f348eb9ede588f13db1)
# SHA-256 of the cheat_ram fixture at frame 60 with 00C2002A active, the same
# crop hash the runner prints for --frames 60 --hash --cheat 00C2002A. A
# runner-output regression lock like the baseline pin, not an independent
# oracle: the proof of the work-RAM write is this digest differing from
# COGMASTER_CHEAT_RAM_BASELINE_SHA256, not this literal alone.
set(COGMASTER_CHEAT_RAM_ON_SHA256 82aa756c6fde0f0874a49a0ca814f603b128b4a1cb70026bd9d7448f5bb8cd7c)
# SHA-256 of the pure fast-boot field: bios_probe.sms runs di then halt and never
# writes the VDP, so its frame 1 is the display-off backdrop alone. Measured at
# the phase base with cogmaster-run --frames 1 --hash and checked by
# runner.hash.boot. A runner-output regression lock, not an independent oracle:
# it proves the display-off pixels do not move when the hand-off changes the
# register table. Its equality with another uniform-field pin is coincidental and
# not a shared derivation.
set(COGMASTER_BOOT_FRAME_SHA256_SMS 3a3ed164e42500a1c5b2d0093f0a813d27dc50d038f330cc100a7e70ece2e6e4)
# SHA-256 of the vdp_timing_gg image's native 160x144 Game Gear crop at frames
# 100 and 400, the same crop hash the runner prints for --frames N --hash with
# --machine gg --video-mode gg. A runner-output regression lock, not an
# independent oracle: the 256x192 field pins cannot see the LCD window, so a
# page row scrolled out of it (record 00 on page 1, record 0A on page 2) changes
# these while the field pins stay green. Behaviour revision 35 moved printed records 00, 01, 03,
# 04 and 05 (page 1) and the CRC (both pages): the line interrupt comes one line earlier.
set(COGMASTER_VDP_TIMING_GG_CROP_PAGE0_SHA256 c895c9c959e489317cc08fa16f21623ac2eb3f047c1f39332ea83ba62410eba2)
set(COGMASTER_VDP_TIMING_GG_CROP_PAGE1_SHA256 fc9128237c13a6120615a85dbdcabaafe00a37d39cb50acf736a3ff253343336)
# SHA-256 of the vdp_timing_sms2 image at frame 59, and also at frames 60 and
# 62, the same crop hash the runner prints for --frames N --hash. Record 06
# writes R9=8 at line 100 of frame 60 and restores R9=0 at line 0 of frame 61;
# the field latch at tick 600 of line 261 sits between them (SMS-VDP 3.3 and
# 4.7), so a per-field latch leaves frame 60 equal to frame 59. A runner-output
# regression lock, not an independent oracle: the relationship is the
# assertion. Behaviour revision 35 moved printed records 00, 01, 03, 04 and 05 and the CRC.
set(COGMASTER_VDP_TIMING_LATCH_BASE_SHA256 a46547c469589fdeee0519e27b20c52f90c67d089fe8a1c40dfef167de45ee31)
# SHA-256 of the same image at frame 61, the page scrolled one tile row: the
# write's field latch reaches the next frame, and frame 62 is the frame-59
# picture again. A runner-output regression lock, not an independent oracle. Behaviour revision 35
# moved the same records and CRC here as in the baseline.
set(COGMASTER_VDP_TIMING_LATCH_SCROLLED_SHA256 17069b97a201a7e7e63b7cdd593edc9fcc687091340dd90ad1530de2828c3d36)
# SHA-256 of the control build's frame 60. The control writes R9 in the vblank
# before the field latch, at the frame-59 interrupt, so the same scroll reaches
# the write frame one field earlier; on the primary path it is the main image's
# scrolled frame-61 digest, so both images render the same latched vscroll from
# the same VRAM and register state and the same-picture claim holds. A
# runner-output regression lock, not an independent oracle.
set(COGMASTER_VDP_TIMING_LATCH_CONTROL_SCROLLED_SHA256 ${COGMASTER_VDP_TIMING_LATCH_SCROLLED_SHA256})
# SHA-256 of the 4 MiB Megacart fixture's menu at COGMASTER_MEGACART_MENU_FRAMES
# (10) frames, the same crop hash the runner prints for --frames 10 --hash with
# button 1 held on frame 1 (block 0) or button 2 (block 64). Runner-output
# regression locks, not independent oracles: the proof of the selection is the
# two digests differing, and the not-blank guard is block 0 differing from
# COGMASTER_BOOT_FRAME_SHA256_SMS.
set(COGMASTER_MEGACART_MENU_BLOCK0_SHA256 3741e8e4a108fc5bfc1f7825d8de7857c5d3b2b8314523d3bf8340badf5f8d44)
set(COGMASTER_MEGACART_MENU_BLOCK64_SHA256 e8f4df5a33f4d8cb2c9be9d0fd9d0f85c0dd2fcfd251da9e0253f76718620838)
# SHA-256 of the 188-in-1 fixture's menu at COGMASTER_KOREAN_188_MENU_FRAMES (10)
# frames, with button 1 held on frame 1: the runner's crop hash for --frames 10
# --hash. A runner-output regression lock, not an independent oracle: the proof
# is the held-button frame differing from the released-button frame, which the
# released-button control asserts by failing against this pin.
set(COGMASTER_KOREAN_188_MENU_SHA256 3a0d0f6aef935eed38a347e563987e4106c23b5bed908ef30be17bf36b928e0b)
