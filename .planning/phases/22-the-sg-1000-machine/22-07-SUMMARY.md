---
phase: 22-the-sg-1000-machine
plan: 07
subsystem: docs-and-pin-proof
tags:
  - sg-1000
  - tms9918a
  - pin-subset
  - state-format-19
  - documentation
  - breaking-change

requires:
  - phase: 22-the-sg-1000-machine
    provides: the SG-1000 machine, state format 19, the TMS models and the SG fixtures (plans 22-01 to 22-06)
provides:
  - tests/cmake/pin_subset.cmake, which fails on any base hash line absent from the head
  - the base and head hash files proving every shipped frame and audio pin unchanged
  - the state format 19 / behaviour revision 20 pair and the previous-format refusal in the guides
  - the TMS palette, backdrop, power-on, mode decode and frame-origin models in the video guide
  - API 16 and COGMASTER_MACHINE_SG1000 in the embedding guide
  - SG-1000/SC-3000 support and the copier-header gap in the runner guide and README
affects:
  - phase 22 close and the v0.19.0 release note
  - phase 23 TMS9918 text and multicolour
  - phase 24 SG-1000 library and ledger work

actuals:
  tokens: 3100
  tasks: 3
  commits: 2
  plan_head_before: ce30115bf3a1894750c68f9e93acf579eec7e53a
  plan_head_after: 07a715b

tech-stack:
  added: []
  patterns:
    - a fail-closed subset comparator over two sorted hash files
    - a clean worktree per side of the pin comparison, so stale build artifacts cannot enter the proof

key-files:
  created:
    - tests/cmake/pin_subset.cmake
  modified:
    - tests/policy/repository-checks.txt
    - docs/states.md
    - docs/hardware/video.md
    - docs/embedding.md
    - docs/runner.md
    - README.md

key-decisions:
  - "The refusal sentence is version-free (\"states saved in the previous format\") because release.single_version_source.next forbids a version string outside version.txt; the meaning is the same."
  - "The pin subset comparator fails closed: it refuses an empty base file and a base without audio-transitions or audio-pcm pins, so a truncated hash file cannot pass vacuously."
  - "The head hash file came from a fresh head worktree, not the long-lived build/ci directory, which held a stale pre-existing boot_to_play_gg.gg fixture from October; the clean worktree output has 201 rows against the base's 197."
  - "No shipped pin was edited: the only head rows absent from the base are the two SG fixture digests and the two SG frame rows."

requirements-completed:
  - SGM-06
  - SGM-07

coverage:
  - id: D1
    description: "Every frame and audio pin present at the phase base is present byte-identically at the phase head: comm -23 is empty and the 24 fixed audio lines are identical."
    requirement: SGM-06
    verification:
      - kind: integration
        ref: "cmake -DBASE=build/base-pin/hashes.txt -DHEAD=build/head-pin/hashes.txt -P tests/cmake/pin_subset.cmake"
        status: pass
    human_judgment: false
  - id: D2
    description: "The comparator fails on a synthetic missing or changed line and passes on the real base/head pair, so it can report a moved pin."
    requirement: SGM-06
    verification:
      - kind: other
        ref: "cmake -DBASE=/tmp/pinsub/base.txt -DHEAD=/tmp/pinsub/head_bad.txt -P tests/cmake/pin_subset.cmake (exit 1, named the changed audio-pcm line)"
        status: pass
    human_judgment: false
  - id: D3
    description: "The guides record state format 19 paired with behaviour revision 20, the previous-format refusal with a version error, the ram_length body field and the 64-byte zero-filled reserved tail; battery saves are unaffected."
    requirement: SGM-07
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^(docs\\.|policy\\.)' --output-on-failure"
        status: pass
    human_judgment: false
  - id: D4
    description: "The video guide names the TMS palette source and MAME pin, the palette[R7 & 15] backdrop, the all-zero power-on, the Graphics II/text/multicolour mode-bit decode and the line 192 tick 683 frame origin."
    requirement: SGM-07
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^(docs\\.budgets|docs\\.api_names|policy\\.compat_doc_fresh)$'"
        status: pass
    human_judgment: false
  - id: D5
    description: "The embedding guide records API 16 and COGMASTER_MACHINE_SG1000, and the runner guide and README list SG-1000 and SC-3000 with the 24/40 KiB copier-header gap."
    requirement: SGM-07
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^(docs\\.readme_play|docs\\.api_names|docs\\.budgets)$'"
        status: pass
    human_judgment: false
  - id: D6
    description: "The full ci workflow passes on the phase head, the configure-time inventory matches the registered tests, and the final subset compare reports no missing or changed pin."
    requirement: SGM-06
    verification:
      - kind: e2e
        ref: "cmake --workflow --preset ci (790 ci tests and 5 ci-release tests passed; exit 0)"
        status: pass
    human_judgment: false
---

# Phase 22 Plan 07: The pin proof and the public SG-1000 sentences Summary

The phase proves no shipped frame or audio pin moved from the phase base to the head, and records the SG-1000
machine, TMS models, state format and copier-header facts in the guides and README.

## Evidence

The base worktree was checked out at the phase base `3983117` and built from scratch; the head worktree was
checked out at `07a715b`. Each ran

```text
cmake --preset ci && cmake --build --preset ci && ctest --preset ci -R '^runner\.hashes_file$' --output-on-failure
```

The base output was copied to `build/base-pin/hashes.txt` (197 rows) and the head output to
`build/head-pin/hashes.txt` (201 rows). `comm -23` over the sorted files is empty, and `diff` over the 24
`audio-transitions` and `audio-pcm` lines is empty. The comparator exits 0 and reports `every 197 base pin is
present in the head`. The four new head rows are exactly the two SG fixture digests and the two SG frame rows.

The comparator control run named the changed line and exited 1:

```text
pin_subset: audio pin changed or missing: audio-pcm sound.sms sms ntsc-u baseline rate 48000 sha256 cc
pin_subset: 1 base line(s) absent from /tmp/pinsub/head_bad.txt
```

`cmake --workflow --preset ci` exited 0 with 790 ci tests and 5 ci-release tests passed; the configure-time
inventory check passed. The `logs: 96/96` docs-and-policy subset exited 0.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 2 - Missing critical functionality] Classified the new repository check**
- **Found during:** Task 1
- **Issue:** `tests/cmake/pin_subset.cmake` is covered by the repository classification check; an unclassified
  applicable file fails `docs.budgets`.
- **Fix:** Added one `check` row to `tests/policy/repository-checks.txt` naming the fault it prevents. The check
  line total stays under the strict one-tenth `src/` budget.
- **Files modified:** tests/policy/repository-checks.txt
- **Commit:** d6341fd

### Deliberate plan reading

**2. [Constraint] Version-free refusal sentence**
- **Found during:** Task 2
- **Issue:** The plan action words the sentence "states saved before v0.19.0 are refused", but the phase
  constraint and the `release.single_version_source.next` gate forbid a version string outside `version.txt`.
- **Fix:** The guides say "states saved in the previous format are refused with a version error; battery saves
  are unaffected." The meaning is unchanged and the version source stays single.
- **Files modified:** docs/states.md
- **Commit:** 07a715b

**3. [Build hygiene] Head hashes from a clean worktree**
- The long-lived `build/ci` directory held a stale `boot_to_play_gg.gg` fixture from October that no current
  target produces. Using it would have added a phantom row to the head side of the comparison. The head side was
  therefore built in a fresh worktree, per the plan's own instruction.

## Authentication Gates

None.

## Known Stubs

None.

## Self-Check: PASSED

- tests/cmake/pin_subset.cmake exists.
- Commits d6341fd and 07a715b are ancestors of HEAD.
- `comm -23` over the base and head hash files is empty.
