---
phase: 18-the-state-format-is-frozen-and-public
plan: 02
subsystem: testing
tags: [cmake, shell, curl, firmware-scan, ar-archive, tooling]
requires:
  - plan: 18-01
    provides: API 15 header and state tests that the later format-18 plan rewrites
provides:
  - One bounded, retried download path in scripts/fetch-pin.sh shared by every pin
  - WLA-DX tarball delegated to fetch-pin.sh, with no second download or retry loop
  - ar-magic bypass in the release firmware scan, with digest tables still scanning the whole file
affects: [18-04]
actuals:
  tokens: 5194
  tasks: 2
  commits: 2
plan_head_before: b4cfec8568e54973b34aade302f1cb7b99d13f2e
plan_head_after: d2d7a95d825f830151c4122446f6b74e446ce1d8
tech-stack:
  added: []
  patterns:
    - "One constant block per download script, with FETCH_PIN_* test overrides"
    - "WlaDx.cmake script mode delegates to fetch-pin.sh for a single fake-curl control"
key-files:
  created: []
  modified:
    - scripts/fetch-pin.sh
    - cmake/WlaDx.cmake
    - tests/policy/tooling_cases.cmake
    - tests/fixtures/tests.cmake
    - tests/cmake/firmware_scan.cmake
    - tests/policy/firmware_release_cases.cmake
    - tests/inventory/ci.txt
    - tests/inventory/wasm32.txt
key-decisions:
  - "The connect/wall/stall/tries constants read one env override each, so the fake curl can assert the shipped defaults while tests stay fast."
  - "WlaDx.cmake script mode keeps driving fetch-pin.sh rather than re-adding a download path; the fixture pin control moved to the NAME/PINS/DEST interface."
  - "The ar skip is the eight exact magic bytes read with file(READ ... HEX); digest matching stays before the skip."
requirements-completed: [TUNE-19, TUNE-20]
coverage:
  - id: D1
    description: "A stalled tool download fails inside a bounded time, a permanent failure fails on its first attempt, and a transient failure retries a fixed three times through one shared path."
    requirement: TUNE-19
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^(policy\\.(wla_fetch|pins)\\.)'"
        status: pass
      - kind: other
        ref: "stalled-listener one-off: PINS=<tmp> FETCH_PIN_CONNECT=2 FETCH_PIN_WALL=5 FETCH_PIN_STALL=2 FETCH_PIN_TRIES=1 FETCH_PIN_RETRY_DELAY=0 sh scripts/fetch-pin.sh stall <tmp/out> -> exit 1, 2 s"
        status: pass
    human_judgment: false
  - id: D2
    description: "A 262,656-byte ar-magic member is accepted with zero hits, a same-size magic-less image is still refused as copier-headered, and a listed digest on the archive still fails the scan."
    requirement: TUNE-20
    verification:
      - kind: integration
        ref: "ctest --preset ci -R '^policy\\.firmware_scan\\.(ar_absent|ar_digest|ar_library)$'"
        status: pass
    human_judgment: false
duration: 30min
completed: 2026-12-09
status: complete
---

# Phase 18 Plan 02: Bounded tool downloads and an ar-magic firmware-scan bypass

**Downloads now carry a single connect/stall/wall bound and one retry count in `fetch-pin.sh`; WLA-DX reuses that path, and the release scan no longer reads a static library as copier-headered firmware while every digest rule still applies.**

## Performance

- **Duration:** about 30 min
- **Tasks:** 2 of 2
- **Commits:** 2

## Accomplishments

- `scripts/fetch-pin.sh` defines `connect=20`, `wall=120`, `stall=30`, `tries=3` once, calls curl with `--connect-timeout 20 --max-time 120 --speed-limit 1 --speed-time 30`, and keeps an explicit loop that retries only curl codes 6, 7, 18, 28, 35, 52, 55 and 56.
- `cmake/WlaDx.cmake` deletes `cogmaster__wla_download` and `file(DOWNLOAD)`; both include mode and script mode run `fetch-pin.sh`, and the tarball is stripped in place so the source root is `wla_dir`.
- The policy controls drive both the WLA-DX script-mode delegation and `fetch-pin.sh` directly with one fake curl that asserts the four bounded flags, a three-call transient retry, a single-call HTTP 22 refusal and a single-call digest refusal.
- `tests/cmake/firmware_scan.cmake` reads the first eight bytes and skips the copier size+NUL rule only for `!<arch>\n`; digest tables and `EXTRA_DIGESTS` still see the whole file.
- Three owned controls cover the archive, its magic-less neighbour and a listed digest on the archive, registered in both inventories.

## Verification Evidence

- `cmake --preset ci` — exit 0.
- `ctest --preset ci -R '^(policy\.(wla_fetch|pins)\.)'` — exit 0, 5 of 5 passed.
- `ctest --preset ci -R '^policy\.firmware_scan\.(ar_absent|ar_digest|ar_library)$'` — exit 0, 3 of 3 passed.
- `cmake --workflow --preset ci` — exit 0 (configure, build, package, release tests all passed).
- Stalled-listener one-off — exit 1 after 2 s with `curl: (28) Operation too slow`; the overrides shorten the wall/stall bound while the shipped defaults stay 120/30.
- `cmake --workflow --preset hygiene` — exit 8, solely the pre-existing `hygiene.format` failure described under Deferred Issues. Every other hygiene test passed.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking issue] The fixtures pin control used the removed WlaDx script interface**
- **Found during:** Task 1
- **Issue:** `tests/fixtures/tests.cmake` ran `cmake/WlaDx.cmake` with `-DURL/-DSHA256/-DOUT`; the plan replaces script mode with `-DNAME/-DPINS/-DDEST`, so the control could no longer exercise the pin digest.
- **Fix:** The control writes a throwaway `pins.txt` row for the local tampered tarball and runs script mode with `-DNAME/-DPINS/-DDEST`; it still expects the hash-mismatch refusal.
- **Files modified:** `tests/fixtures/tests.cmake` (outside the plan's `files_modified` list)
- **Verification:** `fixtures.wla_pin.self_test` passed in the full `cmake --workflow --preset ci` run.
- **Commit:** `e172254`

## Deferred Issues

- **`hygiene.format` is red on two files unchanged since 18-01** (`tests/api/v15.c:33`, `tests/core/test_state.c:1770`). Confirmed with an empty `git diff b4cfec8 --` for both files; the 18-02 scope boundary leaves pre-existing failures in unrelated files alone. Logged in `deferred-items.md`; plan 18-04 rewrites `tests/api/v15.c`.

## Accepted Narrowing of TUNE-19

- The configure-time bound covers `scripts/fetch-pin.sh` and the WLA-DX tarball through it. `scripts/publish.sh` release-asset verification and `scripts/setup-release-app.sh`'s App-installation poll stay out of scope: neither is a configure-time tool download, `publish.sh` runs under the release/rehearsal job's own step boundary, and `setup-release-app.sh` is a one-time owner-run setup with its own five-minute bound.

## Known Stubs

None.

## Threat Surface

- T-18-05 (download denial of service): mitigated by the connect/stall/wall bounds and the fixed retry count, asserted by the fake curl.
- T-18-06 (scanner tampering): the ar skip is eight exact bytes, digest tables still scan the whole file, and the magic-less same-size image is a control.
- T-18-07 (download integrity): the pinned SHA-256 is checked once after the last attempt, unchanged.
- No new trust-boundary surface was introduced.

## Self-Check: PASSED

- `scripts/fetch-pin.sh`, `cmake/WlaDx.cmake`, `tests/cmake/firmware_scan.cmake`, `tests/policy/firmware_release_cases.cmake` exist.
- Commits `e172254` and `d2d7a95` are ancestors of HEAD.
