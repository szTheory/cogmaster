# Phase 19: Save states in RetroArch - Discussion Log

> **Audit trail only.** Do not use as input to planning, research, or execution agents.
> Decisions are captured in CONTEXT.md — this log preserves the alternatives considered.

**Date:** 2026-12-10
**Phase:** 19 - Save states in RetroArch
**Areas discussed:** Serialize/unserialize, SYSTEM_RAM and claims, presentation caches and tests

No owner prompt was raised. Every choice is adapter-local and reversible, or a published claim with a named test;
nothing needs identity-bound consent or the owner's hardware (rule 6).

---

## Serialize and unserialize

| Option | Description | Selected |
|--------|-------------|----------|
| Cache the size after a successful load; zero it at unload | The frontend allocates once; the size never grows | ✓ |
| Query `cogmaster_state_size` on every call | A field walk per `retro_serialize_size` call, and no guarantee against a future growth | |

| Option | Description | Selected |
|--------|-------------|----------|
| Accept a longer buffer, load exactly the state size | RetroArch may pad a rewind buffer | ✓ |
| Refuse anything but the exact size | Rejects a padded rewind buffer | |

| Option | Description | Selected |
|--------|-------------|----------|
| Do not call `SET_SERIALIZATION_QUIRKS` | No quirk applies; a zero call restates the default | ✓ |
| Call it once with zero | Adds an assertion that prevents no fault | |

**Notes:** Tail zeroing happens only after a successful save, so a failed save leaves the caller buffer unchanged.

---

## SYSTEM_RAM and claims

| Option | Description | Selected |
|--------|-------------|----------|
| One helper over the accessor; never cache the pointer | The pointer is the inline `m->ram`, equal across load, unload and reload | ✓ |
| Cache the pointer at load | A stale pointer if the instance is recreated | |

| Option | Description | Selected |
|--------|-------------|----------|
| Map `savestate` and `savestate_features=serialized` to two distinct tests | A later `deterministic` value cannot ride on the serialized test | ✓ |
| Map both keys to one test | One test would back two claims | |

| Option | Description | Selected |
|--------|-------------|----------|
| Keep `memory_descriptors = "false"` | That key is `SET_MEMORY_MAPS`, not `GET_MEMORY_DATA` | ✓ |
| Flip it with SYSTEM_RAM | Would claim a map the core does not provide | |

**Notes:** The `.info` mapping is keyed `key=value`; the negative control fails on a claim with no test.

---

## Presentation caches and tests

| Option | Description | Selected |
|--------|-------------|----------|
| Leave the 3-D eye and phaser caches alone on unserialize | Run-ahead composition depends on them; a reset starves the hysteresis | ✓ |
| Reset them to a known state on load | Makes run-ahead teleport the cursor and starve the 3-D view | |

| Option | Description | Selected |
|--------|-------------|----------|
| Compare frame and audio hashes only | Proves "left alone" through the delivered picture | ✓ |
| Compare cache fields or raw state bytes | Reaches into adapter internals and duplicates the core proof | |

**Notes:** `docs/controllers.md` owns the run-ahead cursor sentence; `tests/retroarch/checkpoint.c` is deleted with its
module, inventory rows and CI step.

---

## Claude's Discretion

None — the owner delegated nothing and was asked nothing.

## Deferred Ideas

The real RetroArch run, the `savestate_features` level meanings and the `deterministic` claim are phase 20. A
`GET_SAVESTATE_CONTEXT` fast path stays deferred (HOST-07). No netplay claim.
