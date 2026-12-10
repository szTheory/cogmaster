# Phase 20: Run-ahead and the deterministic claim - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-12-10
**Phase:** 20 - Run-ahead and the deterministic claim
**Areas discussed:** The real RetroArch session, the deterministic claim, documentation, evidence and budget

No owner prompt was raised. The agent runs every check (rule 6); the only fallback is an owner-run session if the
shell cannot reach a WindowServer, and that blocker would be reported rather than hidden.

---

## The real RetroArch session

| Option | Description | Selected |
|--------|-------------|----------|
| One-off runs through the existing harness | `--max-frames`, screenshots, recording and `--appendconfig`; no new `tests/retroarch/` lines | ✓ |
| A new CI round trip | Eats the 49-line reserve and duplicates the in-process tests | |

| Option | Description | Selected |
|--------|-------------|----------|
| Assert the positive run-ahead log line | A silently disabled feature cannot pass | ✓ |
| Compare screenshots only | A disabled run-ahead can produce an equal picture | |

| Option | Description | Selected |
|--------|-------------|----------|
| Add one debug log line for the unserialize length | The run settles the length from the log | ✓ |
| Infer the length from behaviour | Leaves the requirement's fact unmeasured | |

**Notes:** Audio equality compares the PCM payload, not the `.mov` container. Gun-free and 3-D-free fixtures are
hashed; the speculative-frame cursor behaviour is documented instead.

---

## The deterministic claim

| Option | Description | Selected |
|--------|-------------|----------|
| `savestate_features = "deterministic"` | The key is an ordinal level; level 3 implies level 2 and unlocks rewind and run-ahead | ✓ |
| Keep `"serialized"` and append `"deterministic"` | The key is not a list; an invented syntax misstates the spec | |
| Keep `"serialized"` | Blocks run-ahead | |

| Option | Description | Selected |
|--------|-------------|----------|
| Map the token to a new `libretro.state.runahead` | Proves the adapter's serialize → speculative run → load → shown run order | ✓ |
| Map it to `core.state.runahead` | Proves the core, not the adapter path the claim is about | |
| Map it to `libretro.state.roundtrip` | Dishonest: proves save/load, not run-ahead | |

| Option | Description | Selected |
|--------|-------------|----------|
| Retarget the negative controls to `unclaimed` | The old `deterministic` probe now passes and would stop failing | ✓ |
| Leave the controls | The check would silently lose its ability to fail | |

**Notes:** The claim ships only after the RetroArch session and the in-process proofs pass.

---

## Documentation

| Option | Description | Selected |
|--------|-------------|----------|
| README, `docs/states.md` and `docs/hosted.md` | The user line, the claim with the netplay limitation, and the run record | ✓ |
| A new doc file | More surface for three sentences | |

**Notes:** Netplay is not claimed: the rollback context asks for big-endian integers, this core is little-endian, and
no network run has tested it.

---

## Evidence and budget

| Option | Description | Selected |
|--------|-------------|----------|
| One-off checks recorded as command + exit status | Rule 6; no committed log | ✓ |
| A recurring CI round trip | No recurring fault and no budget room | |

**Notes:** `tests/retroarch/` is 251 of 300 lines; a new round trip would consume the reserve and duplicate the
in-process proof. The base-versus-head core proof is a one-off `git diff` command.

---

## Claude's Discretion

None — the owner delegated nothing and was asked nothing.

## Deferred Ideas

A netplay claim stays out of scope. A recurring RetroArch round trip waits for a recurring fault and budget room.
