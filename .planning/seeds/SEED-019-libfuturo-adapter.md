---
id: SEED-019
status: dormant
planted: 2026-12-09
planted_during: owner-supplied cross-project advice (2026-12-09)
trigger_when: after the v3.0 states release, on the owner's scope decision
scope: medium
audit_acknowledged:
  milestone: v3.0
  at: 2026-12-10
  status: dormant
---

# SEED-019: a libfuturo adapter after API 15

## Why This Matters

The owner wants every core compatible with libfuturo as soon as each route is qualified. This repository has no
libfuturo mention today. The cross-project review says libfuturo is frame-granular with one button mask sampled at
frame start, GRAY8/RGB24/INDEX8 video, S16 audio, one content span, opaque same-instance snapshots, compiled-in
profiles and no stable ABI; "qualified" means generated fixtures on macOS arm64 only, not a game-compatibility claim.

The declared blocker was state save/load. Phase 18 ships `cogmaster_state_size/save/load` and the system-RAM
accessor; phase 19 wires libretro serialize. After that, a thin adapter over the existing public API is the shortest
path, and the recurring gaps (richer input, other pixel formats, BIOS-plus-ROM media, non-frame time units) should
be reported to libfuturo as explicit extension requests rather than bent into this core.

## What to do

- Re-read the current libfuturo header at its pin before trusting any fit document; several were written against
  stale checkouts. Follow rule 12: fetch with `gh api`, never from a local checkout.
- Prototype a thin adapter on a public fixture and record it as a command and exit status (rule 11). Do not add a
  dependency until the adapter's needs are measured.
- Treat libfuturo qualification as a compatibility claim of its own, never as proof a game plays.

## Owner decision needed

Whether a libfuturo adapter becomes a v3.x phase or the first phase of the next milestone. Recommendation: finish
v3.0 (states, libretro serialize, run-ahead), then scope one adapter phase with a public fixture and a documented
gap list. No work starts without that decision.
