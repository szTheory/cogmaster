---
phase: 21
review: 21-REVIEW.md
titles: json
findings:
  - id: CR-01
    severity: critical
    disposition: fixed
    title: "Dependabot auto-merge drops contents write, which GitHub requires to enable auto-merge"
  - id: WR-01
    severity: warning
    disposition: fixed
    title: "A transient UNKNOWN mergeability on the opened event exits without retrying"
  - id: WR-02
    severity: warning
    disposition: fixed
    title: "The re-read exits 1 when GitHub consumes the request immediately"
  - id: WR-03
    severity: warning
    disposition: fixed
    title: "The extracted merge step runs without bash -e"
  - id: WR-04
    severity: warning
    disposition: fixed
    title: "The maintaining guide misstates the single-update rule"
  - id: IN-01
    severity: info
    disposition: fixed
    title: "The docs split left the pre-split scope intro in place"
  - id: IN-02
    severity: info
    disposition: fixed
    title: "The testing guide omits the labelled floor form"
  - id: IN-03
    severity: info
    disposition: fixed
    title: "The compare control re-discovers sh instead of using COGMASTER_SH"
  - id: IN-04
    severity: info
    disposition: fixed
    title: "The extracted step uses bare jq instead of the configured binary"
open: 0
total: 9
---

# Phase 21: Code Review Disposition

| Finding | Severity | Disposition | Source |
|---------|----------|-------------|--------|
| CR-01 | critical | fixed | fix(21): grant contents write so auto-merge can be enabled |
| WR-01 | warning | fixed | fix(21): retry a transient UNKNOWN mergeability |
| WR-02 | warning | fixed | fix(21): accept a pull request GitHub merged at the head |
| WR-03 | warning | fixed | fix(21): run the extracted merge step under bash -e |
| WR-04 | warning | fixed | fix(21): describe the non-zero-major and refusal rules |
| IN-01 | info | fixed | fix(21): drop the duplicate scope list in conformance.md |
| IN-02 | info | fixed | fix(21): document the labelled 5-minute floor form |
| IN-03 | info | fixed | fix(21): use the configured shell in compare.small_image |
| IN-04 | info | fixed | fix(21): resolve jq through the configured binary |

Dispositions: `open` (recorded, not yet triaged), `fixed`, `skipped`, `deferred`.

The re-review after the fix pass reported all nine findings resolved and one new Info (a duplicate
`find_program` introduced by the IN-04 fix), which was removed in the same pass. The App-token
auto-merge path itself is confirmed at ship time on the next Dependabot pull request, as recorded in
`21-07-SUMMARY.md`.
