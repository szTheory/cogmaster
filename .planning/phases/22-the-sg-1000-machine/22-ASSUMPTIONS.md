# Phase 22: spec-less edge probes and models

The SG-1000 profile is built from hardware documents, MAME's BSD-3 files at pin `1d7a454ed79e`, and a small
number of selected models. Each item below is either a fact read from a pinned source or a model with no
measurement behind it. Plans 22-01 to 22-07 cite these items; none is guessed silently.

1. **TMS palette triples and channel order.** The 16 RGB444 entries are copied as facts from
   `src/devices/video/tms9928a.cpp` and encoded `(B >> 4) << 8 | (G >> 4) << 4 | (R >> 4)`. Entries 0 and 1 both
   encode `0x000`. Model: the advisors' shorthand lists disagreed on nibble order, so the order is derived from
   the source and pinned by known colours (medium green `0x4C2`, dark blue `0xE55`, light red `0x77F`, white
   `0xFFF`).
2. **SG frame origin and frame interrupt.** Line 192 tick 683, no line interrupt. Model: the exact sub-line tick
   is not specified by the documents; MAME places the interrupt at the end of line 192.
3. **SG power-on registers.** All zero: Graphics I, display off, backdrop black, tables at `$0000`, IE0 clear.
   Model: the SMS BIOS hand-off (`R2 = $0E`, `R10 = $FF`) is gated off.
4. **SG backdrop.** `palette[R7 & 15]` in both display states, per MAME.
5. **TMS register masks.** R0-R7 masks `0x03, 0xFB, 0x0F, 0xFF, 0x07, 0x7F, 0x07, 0xFF`; R8-R10 absent; R0 bits
   2 to 7 and R1 bit 2 ignored. Source: MAME `tms9928a.cpp`.
6. **Control code 3.** A register write on SG, not a CRAM write; data writes always reach VRAM. Source: the TMS
   register protocol.
7. **Mode select mapping.** Nibble `M4 M3 M2 M1` = R0 bit 2, R1 bit 3, R0 bit 1, R1 bit 4. Graphics II is
   `0010`, so R0 bit 1; text is `0001`, so R1 bit 4; multicolour is `0100`, so R1 bit 3. Only nibbles 0 and 2
   render; every other nibble faults. Source: SMS-VDP section 2.5 and `docs/hardware/video.md`.
8. **PSG silent power-on.** Tone and noise registers 0, attenuation `$F`, latch 3, counters 0, shift register
   `$4000`. Model: no measured seed exists; the state is documented rather than invented.
9. **PSG output polarity.** No output inversion. Model, documented.
10. **PSG noise mode 3.** Follows the tone-2-derived noise period from MAME's `sn76489` row, not the integrated
    tone-2 rising-edge rule. Source: the `sn76489` row; MAME's `sn76489a` row is anomalous and is not an oracle.
11. **PSG period rules.** 15-bit LFSR, taps `$0003`, period 0 reloads `$400`, period 1 toggles every step. Source:
    MAME `sn76496.cpp` and SMS-AUDIO section 2.
12. **Copier header.** Strip 512 bytes only when `n % 16384 == 512`; a 24/40 KiB SG body with a 512-byte prefix
    is not stripped. Source: the MAME copier rule; the gap is documented for the Phase 24 ledger.
13. **Sprite Y and fifth-index questions.** The `$E0`/`$E1` sprite-Y threshold and the first/last fifth-index
    model questions stay open; the fixture may settle them, and any change is gated by the existing sprite
    tests.
14. **SG port map.** `$40-$7F` writes reach the PSG, `$80-$BF` with A0 selects VDP data/control, `$DC-$DF` reads
    answer the controller ports, and every absent port returns open bus `$FF`. Source: MAME `sg1000.cpp` and
    SMS-SYSTEM section 4.
