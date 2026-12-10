# Deferred items — phase 18

## Pre-existing hygiene.format failure (out of scope for plan 18-02)

- **Gate:** `ctest --preset hygiene -R '^hygiene\.format$'` — exit 8 (one test failed).
- **Files:** `tests/api/v15.c:33`, `tests/core/test_state.c:1770`.
- **Symptom:** clang-format 21 wants the closing paren of the two
  `cogmaster_get_system_ram(NULL, ...)` `CHECK_EQ_U64` calls re-wrapped.
- **Why deferred:** both files are unchanged since the 18-01 commit `ef6f8c3`
  (confirmed with `git diff b4cfec8 -- tests/api/v15.c tests/core/test_state.c`,
  which is empty), so the failure predates plan 18-02 and is unrelated to its
  download and firmware-scan changes. The 18-02 scope boundary says not to fix
  pre-existing failures in unrelated files.
- **Owner:** a formatting-only fix in the next plan that touches those tests
  (18-04 rewrites `tests/api/v15.c`).
  status: acknowledged
