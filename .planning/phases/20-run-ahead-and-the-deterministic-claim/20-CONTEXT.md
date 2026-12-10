# Phase 20: Run-ahead and the deterministic claim - Context

**Gathered:** 2026-12-10
**Status:** Ready for planning

<domain>
## Phase Boundary

Prove with a real RetroArch, run by the agent, that save/load, rewind at `serialized` and run-ahead in single- and
second-instance modes give the same picture and sound as the straight run; settle the length RetroArch passes to
`retro_unserialize` and what each `savestate_features` level changes; and only then claim
`savestate_features = "deterministic"` in the core info, with the netplay limitation documented. No core state code,
no format or behaviour revision change. The real-host checks are one-off (command + exit status); the recurring proof
is in-process. No new CI step.

</domain>

<decisions>
## Implementation Decisions

### The real RetroArch session (HOST-05)
- Run the pinned local RetroArch 1.22.2 (`/Applications/RetroArch.app/Contents/MacOS/RetroArch`) through the existing
  `tests/retroarch/run_retroarch.cmake` harness: `--max-frames` terminates, `--max-frames-ss` captures the picture,
  `--record` + `--recordconfig` capture audio, and `--appendconfig` adds rewind/run-ahead keys from fragments kept in
  `build/`. Do not add lines under `tests/retroarch/` (251 of 300 used); the runs are one-off and recorded.
- Checks, each a command and an exit status: `ra.state.roundtrip` (auto-save then auto-load, the loaded screenshot
  equals the straight run), `ra.rewind.serialized` (a replay with rewind ticks, the screenshot equals the baseline,
  and the log carries the core's unserialize line), `ra.runahead.single` and `ra.runahead.second` (the log asserts
  run-ahead is enabled, not silently disabled), and `ra.level.matrix` (a `basic` info refuses rewind, `serialized`
  allows rewind but refuses run-ahead, `deterministic` allows both; `core_info_savestate_bypass` makes `serialized`
  behave like `deterministic`, proving the gate is the `.info`).
- Audio equality compares the PCM payload only (offset and length from `afinfo`), never the whole `.mov`; the silent
  control must stay silent. Pictures compare through `tests/retroarch/compare.c` after `sips` converts to BMP.
- Add one debug log line in `libretro/libretro.c`'s unserialize: `cogmaster: unserialize len=%zu size=%zu`. The
  session records the observed length against `serialize_size` and writes the conclusion into `docs/states.md`.
- Use a gun-free and 3-D-free fixture for the hashed comparisons, because run-ahead advances the Light Phaser cursor
  and the 3-D hysteresis once per speculative frame by design; document that behaviour rather than hash it.
- If the shell cannot reach a WindowServer, stop and report the blocker; an owner-run session is the permitted
  fallback (rule 6), recorded the same way. Do not silently substitute a headless CI run for the agent-run session.

### The deterministic claim (HOST-06)
- `savestate_features` is an ordinal level, not a list: set it to `"deterministic"`, replacing `"serialized"`.
  Level 3 implies level 2 and is the only value that unlocks rewind and run-ahead. — **Reversibility:** one-way — a
  published capability claim; retracting it after a release is a user-visible correction.
- The `info_claims` table maps `savestate_features=deterministic` to a new in-process
  `libretro.state.runahead` (single and second instance) that proves the adapter's serialize → speculative run →
  unserialize → shown run order gives the straight run's frame and PCM; the core's `core.state.runahead` and
  `core.state.rewind` remain the phase 18 proof. One token maps to one test.
- Retarget both `libretro.info_claims` negative-control fixtures from `deterministic` to a still-unmapped token
  (`unclaimed`), because the old probe would now pass and the control would stop failing.
- The claim ships only after the RetroArch session and the in-process proofs pass. The base-versus-head proof is a
  one-off `git diff --exit-code origin/main...HEAD -- src/state.c src/state.h include/cogmaster.h` (exit 0) plus the
  three revision macros compared at `origin/main` and HEAD.

### Documentation
- `README.md`: save states work in RetroArch for save, load, rewind and run-ahead.
- `docs/states.md`: RetroArch reads `deterministic` as complete-state support for rewind and run-ahead; netplay is
  not claimed because the rollback context asks for big-endian integers, this core is little-endian, and no network
  run has tested it; the observed unserialize length and the level meanings.
- `docs/hosted.md`: one paragraph recording the agent-run RetroArch 1.22.2 session and what it settled, as commands
  and exit statuses. Stay inside the 12 KB README and 38,912-byte doc caps.

### Evidence and budget
- Every real-host check is one-off, recorded in the SUMMARY as a command and an exit status (rule 6, rule 11); no
  committed log. No new CI step and no new `tests/retroarch/` code; the e2e budget test stays under 300 lines.
- The recurring proof is `libretro.state.runahead` plus the existing core tests on every lane.

### Decided autonomously
- [Harness] Q: "Add a CI round trip for run-ahead?" -> Selected: "No, one-off" (reversible — the in-process tests
  catch a recurring regression and the budget has 49 lines left).
- [Claim] Q: "Map `deterministic` to `core.state.runahead` or a new adapter test?" -> Selected: "New
  `libretro.state.runahead`" (reversible — it proves the adapter's run-ahead order, which is the thing claimed).
- [Log] Q: "How to read the unserialize length?" -> Selected: "One debug log line in the adapter" (reversible — a
  log-only change outside `src/state.c`).
- [Fixture] Q: "Hash the phaser or 3-D case?" -> Selected: "No, document the speculative-frame behaviour"
  (reversible — the cursor/hysteresis are presentation state by design).

</decisions>

<code_context>
## Existing Code Insights

### Reusable Assets
- `tests/retroarch/run_retroarch.cmake` runs the pinned binary with a config, `--max-frames`, a screenshot and a
  recording; `compare.c`, `audio.cmake`, `replay.c` and `record.cfg` are the existing helpers.
- `libretro/libretro.c` has the serialize path and the presentation caches; `tests/libretro/state.h` has the state
  harness and hash helpers.
- `tests/cmake/repository.sh` has the token-validating `info_claims` map and its self-tests.
- `core.state.runahead` and `core.state.rewind` are the phase 18 in-process proofs.

### Established Patterns
- Real-host checks with no recurring value are run once and recorded as a command and an exit status.
- `.info` claims are one token per line, each mapped to a registered test; the inventory is exact-match and sorted.
- The adapter drains audio every frame and never enables trace.

### Integration Points
- `libretro/cogmaster_libretro.info.in`, `libretro/libretro.c`, `tests/cmake/repository.sh`,
  `tests/libretro/{state.h,tests.cmake}`, `tests/inventory/ci.txt`, `README.md`, `docs/{states,hosted}.md`.
- `tests/retroarch/` and `.github/workflows/ci.yml` are unchanged.

</code_context>

<specifics>
## Specific Ideas

- The local binary is RetroArch 1.22.2; the harness already uses it. The agent runs the session; if the GUI is
  blocked, the owner's Mac is the fallback and the blocker is reported, not hidden.
- The level matrix proves the gate is the `.info` by showing `core_info_savestate_bypass` makes `serialized` behave
  like `deterministic`.
- The claim ships last, after the run and the in-process tests are green.

</specifics>

<deferred>
## Deferred Ideas

- A netplay claim stays out of scope.
- A recurring RetroArch round trip would need room under the 300-line budget and a recurring fault; neither exists.
- The 3-D and Light Phaser behaviour under speculative frames is documented, not hashed.

</deferred>
