# Phase 18: The state format is frozen and public - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-12-09
**Phase:** 18 - The state format is frozen and public
**Areas discussed:** Pixel layout, blob and validation, public API, proof/rewind/fuzz, debt riders, sibling lessons

No owner prompt was raised. Every open question is either settled by a named test or by the roadmap and
requirements already approved on 2026-11-15, so rule 6 makes them the agent's judgement. Nothing here needs
identity-bound consent or the owner's hardware.

---

## Pixel layout

| Option | Description | Selected |
|--------|-------------|----------|
| G | Keep `field` rows 0-192, `completed`, `lcd.pixels`; about 293,546 B | ✓ |
| D | G without `completed`; about 170,666 B; fails `get_frame` after load outside 192 lines | |
| E | Today's full buffers; about 317,610 B; no correctness gain | |
| S4 | Control: rebuild `completed` and `lcd`; must fail frozen Game Gear | |
| S1 | Control: drop all three buffers; must fail 224/240 and frozen Game Gear | |

**Choice:** G.
**Notes:** STATE-03 makes `get_frame` straight after a load a required equality case. `src/frame.c` reads
`m->completed` and, on native Game Gear, `m->lcd.pixels`, so D cannot be exact without a rule that does not exist.
The research's "D unless T3" rule is overridden by the requirement; T3 moves to phase 20.

---

## Blob and validation

| Option | Description | Selected |
|--------|-------------|----------|
| Chained CRC over header and body with four zero bytes at the checksum field | A changed `frame` or `ticks` is refused; buffer stays `const` | ✓ |
| Body-only CRC, as today | Header tampering stays accepted | |

| Option | Description | Selected |
|--------|-------------|----------|
| Remove `bus.vdp_at` | Nothing reads it; `sizeof(bus)` 40 to 32 | ✓ |
| Keep it | Two hot-path stores and a dead field stay in the frozen blob | |

| Option | Description | Selected |
|--------|-------------|----------|
| One table of the seven recordable fault pairs | Every recordable fault passes; every other pair is refused | ✓ |
| Range-check only | A pair the core never records can still be forged | |

| Option | Description | Selected |
|--------|-------------|----------|
| `api_version` informational | An API bump no longer refuses every state | ✓ |
| `api_version` exact, as today | Every API bump orphans every state | |

| Option | Description | Selected |
|--------|-------------|----------|
| Three refusal statuses (size, version, corrupt) | A host can say why | ✓ |
| One `ERR_ARGUMENT` for every refusal | The libretro log and runner exit cannot distinguish classes | |

| Option | Description | Selected |
|--------|-------------|----------|
| Generation out of the blob; bump only when the restored span changed | Flush sees new bytes; rewind does not rewrite the save every frame | ✓ |
| Restore the generation, as today | A flush can be skipped and new save bytes lost | |
| Bump on every load | Rewind rewrites the save file at 60 Hz | |

| Option | Description | Selected |
|--------|-------------|----------|
| Format 18 with behaviour revision 19 | No frame or audio pin moves | ✓ |
| Format 18 with behaviour revision 20 | Would claim a behaviour change the pins do not show | |

**Notes:** The sibling lesson about a CRC-valid hostile state is already handled by the 2^62 tick cap and the
field ranges; the fault-frame and cross-field checks complete it. TUNE-18 tightens the legacy overflow record and
corrects the offset comment.

---

## Public API

| Option | Description | Selected |
|--------|-------------|----------|
| `cogmaster_state_size/save/load` with caller buffer, no allocation | Size 0 before load, constant after; atomic refusal | ✓ |
| A buffer returned by the core | Allocates, and the host cannot size a rewind ring | |

| Option | Description | Selected |
|--------|-------------|----------|
| `cogmaster_get_system_ram(const cogmaster *, uint8_t **, size_t *)` | Matches the battery precedent; stable writable pointer | ✓ |
| `cogmaster_get_memory(m, kind, &out)` | A memory-map shape no other accessor uses | |

**Notes:** API 15, `tests/api/v15.c`, `abi.api_v15` on every lane, and only the four version-number asserts in
`v14.c` loosen to `>=`. `docs/states.md` carries the prose; `embedding.md` is pruned first.

---

## Proof, rewind, run-ahead, fuzz

| Option | Description | Selected |
|--------|-------------|----------|
| One fork test, full sweep native and a named subset under cross-compilation | One inventory row, no self-skip | ✓ |
| A DISABLED test on be32 and wasm32 | A skipping test is the failure mode the lessons warn about | |

| Option | Description | Selected |
|--------|-------------|----------|
| RECORD coverage plus one omission control per device | Every struct byte visited or allowlisted; a deleted visit must fail | ✓ |
| Size tripwires only | Padding absorbs additions and a deleted visit can go unseen | |

| Option | Description | Selected |
|--------|-------------|----------|
| 16-state preallocated rewind ring | About 4.7 MB on G; enough for the proof | ✓ |
| 64 states | About 18.8 MB with no added proof value | |

| Option | Description | Selected |
|--------|-------------|----------|
| `fuzz.state` patch and raw modes, report-only for ten runs | Reaches the validator through a reseal; raw mode covers size refusals | ✓ |
| Raw mutation only | The CRC refuses every mutation before validation | |

**Notes:** The cost read is evidence in an early draft PR, not a new gate and not an allow line. Pixels keep the
per-element little-endian encoding through a new block helper.

---

## Debt riders

| Option | Description | Selected |
|--------|-------------|----------|
| TUNE-19: 20 s connect, 30 s no progress, 120 s wall, three attempts | A stalled download fails within the bound | ✓ |
| Leave the retry without a timeout | A stall hangs the job until the runner kills it | |

| Option | Description | Selected |
|--------|-------------|----------|
| TUNE-20: skip the size+NUL rule on the `ar` magic | A static library is not a copier-headered image | ✓ |
| Skip every 262,656-byte file | Hides a real image; the negative control fails | |

**Notes:** TUNE-18 is first because it touches `src/state.c`; TUNE-19 and TUNE-20 are tooling-only.

---

## Sibling lessons

| Option | Description | Selected |
|--------|-------------|----------|
| Adopt the transferable lessons as tests and rules | Fork every frame, compare PCM, omission mutants, pure save, measured cost | ✓ |
| Import them as requirements | Rule 13: a sibling lesson is a hypothesis until reproduced here | |

**Notes:** The sibling sweep read only public planning docs through `gh api` (rule 12). The most useful find was
nesturbator's v3 "Save states and rewind" milestone and gabbaboy's v0.3 save-state contract. The battery rule was
refined by their rewind warning: bump the generation only when the restored bytes differ.

---

## Claude's Discretion

None — the owner delegated nothing and was asked nothing; every choice has a named test or an approved requirement.

## Deferred Ideas

- Runner state flags (STATE-16), the paused-load RetroArch check and the `savestate_features` levels (phase 20),
  a `GET_SAVESTATE_CONTEXT` fast path (HOST-07), and all libretro wiring (phase 19).
