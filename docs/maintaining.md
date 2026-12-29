# Maintaining cogmaster

How a release is made, rehearsed, re-run and withdrawn, how the release App and the repository's settings are set
up and checked, and how the pinned downloads move. Tests and CI are in [testing.md](testing.md).

Execution hands off to code review before phase verification. Keep review fixes to at most two rounds and
allow one gap round only when new evidence warrants it. Test/tooling review findings become later seeds.
Automate owned-fixture and frontend checks; no routine owner UAT is required. Do not chain GSD steps.

## How a release happens

Nobody tags or uploads by hand. `.github/workflows/release.yml` runs on every push to `main` and does each step:

1. A pull request is squash-merged into `main`. Its title becomes the commit subject, and release-please reads
   that Conventional Commit to decide the next version: before 1.0, `feat` and a breaking change bump the minor
   version, `fix` and `perf` bump the patch, and `docs`, `chore`, `ci`, `test`, `build`, `refactor` and `style`
   cut no release. Write `ci:`, not `fix(ci):`, for pipeline work; the title step in `changes` refuses the latter.
2. The `release-please` job mints a token for the release App, then opens or updates the release pull request,
   which edits only `version.txt`, `.release-please-manifest.json` and `CHANGELOG.md`. When it creates that pull
   request, the same job turns on squash auto-merge for it with the App's token.
3. The release pull request runs CI like any other, because the App opened it. GitHub merges it, as the App, once
   `CI required` passes.
4. That merge's push runs `release.yml` again. release-please now tags the merge commit and creates a draft
   release. The first release is the first minor version, whatever the commit types.
5. `release-ci` runs the whole of `ci.yml` on the release's commit, the `sha` release-please reports, never the
   commit that started the run.
6. `publish` runs `scripts/publish.sh` on the draft, found by its release ID:
   - `prepare`: `version.txt`, `.release-please-manifest.json` and the tag agree, then exactly the 18 zips,
     every build leg's recorded commit equal to the release commit, `SHA256SUMS`;
   - `upload`, then `notes`, which adds the two state lines to the draft's body and fails rather than guess them
     (their rules are in [states.md](states.md#updates-and-old-states));
   - `actions/attest` over `SHA256SUMS`, three attempts with 15 s and 30 s backoff;
   - `attested`: each zip's attestation verifies from `refs/heads/main`, and a copy with one byte flipped does not;
   - the assembled core loads against its own info;
   - publish the draft as a prerelease that is never latest;
   - `verify`: `attested` again, `gh release verify`, immutable, the tag's sha equal to the release commit, 19
     non-empty assets, and every zip downloaded from the release's `releases/download/<tag>/` URL matches
     `SHA256SUMS` and verifies as signed by `release.yml` from `refs/heads/main`;
   - promote to latest, then confirm neither `draft` nor `prerelease` remains.
7. `install-line-latest` runs the README's install line verbatim on `macos-15` against
   `releases/latest/download/`.

Only an attestation from `release.yml` on `refs/heads/main` is release provenance. A rehearsal signs from
`ci.yml` on a pull request's merge ref, so a check that a download is a release pins both:

```sh
gh attestation verify cogmaster-runner-linux-x64.zip --repo szTheory/cogmaster \
  --signer-workflow szTheory/cogmaster/.github/workflows/release.yml --source-ref refs/heads/main
```

Release runs queue behind each other and are never cancelled. A version moves to 1.0.0 only through a final
`Release-As: 1.0.0` line in the body of the pull request that should cut it.

## The rehearsal

A push to `main`, the weekly schedule or a manual dispatch runs every publish step inside `ci.yml`:

- `rehearsal` checks that the App is configured (it fails naming `COGMASTER_APP_CLIENT_ID` and
  `COGMASTER_APP_PRIVATE_KEY` otherwise), mints the App token, gathers the six build legs' archives (two Linux,
  four platform) from the run's commit, and runs `prepare`, `rehearsal-create rehearsal-<run id>-<attempt>`,
  `upload`, `notes`, `actions/attest` with the same three-attempt retry, `attested`, a publish as a prerelease
  that is never latest, and `verify`;
- `cleanup` runs whatever the rehearsal did, once it started, and deletes the release and its tag.

It never runs on a pull request: the Linux-only pull-request build has no platform archives, and `prepare`
requires all six legs. A release-input change is therefore rehearsed on the push to `main` after it merges; to
rehearse before merging, dispatch `ci.yml` on the branch.

Only the trigger, the signer workflow, the source ref and the `latest` flag differ from a real release, and
`policy.publish_ref` and `policy.publish_signer` keep a release from ever accepting a rehearsal's attestation. A
rehearsal signs from `ci.yml` on the run's own ref (`refs/heads/main` on a push or the schedule), while a release
requires `release.yml` on `refs/heads/main`. Each attempt gets a new tag, because a deleted tag of a published
immutable release can never be reused.

After any rehearsal, `gh release list` shows no `rehearsal-*` release and
`git ls-remote --tags origin 'rehearsal-*'` prints nothing.

## Base-commit gates

A pull request that edits a gate is judged by the base commit's copy, not its own. The `changes` job runs
`git show <base sha>:scripts/classify-changes.sh` and `:scripts/check-title.sh`, and the `hygiene` job overwrites
`CMakePresets.json`, `scripts/hygiene.sh` and every `tests/cmake/*` file with the base commit's copy before the
preset runs; the head test registration and inventories stay head, so the base programs are judged by the head
tests. A rule added to `scripts/hygiene.sh` (or a change to a `tests/cmake` program) therefore lands in two steps:
the base program with the head test cannot pass until a follow-up pull request carries the test past the base. A
missing base sha or an unreadable base file fails the job with a named `gate:` message rather than falling back to
the head copy. The `tests/policy/workflow_cases.cmake` gates (`policy.gate_base_copy` and
`policy.permissions_union`) are head data, so a pull request can weaken them in the same change that widens a
`ci.yml` job's permissions; like the compatibility ratchet they guard accidental or unreviewed flips, not an author
who can edit the check.

## Re-running a failed release

- **A real release:** open the failed run and choose "Re-run failed jobs". `publish` is safe to re-run: uploads
  replace the draft's assets, and on a release already published it only runs `verify` with `EXPECT_PRERELEASE`
  false, which asserts the promoted state and exits 0 when the release has its 19 verified assets. Do not choose
  "Re-run all jobs": release-please then finds the release already tagged and skips `publish`.
- **A failed rehearsal:** choose "Re-run all jobs", which takes a fresh `rehearsal-<run id>-<attempt>` tag, or
  push a new commit. If `cleanup` itself failed, delete the leftover by hand:
  `gh release delete rehearsal-<run id>-<attempt> --cleanup-tag --yes`. `publish.sh` deletes only `rehearsal-*`
  tags.

## Planning lives in a private repository

`.planning/` is a git submodule of the private repository
[`szTheory/cogmaster-planning`](https://github.com/szTheory/cogmaster-planning). The public repository tracks
only the pointer, so owner-specific material — the library inventory, private paths, test results, notes about
the owner's own games — cannot enter a public commit.

- **Cloning.** `git clone --recurse-submodules` (or `scripts/planning.sh init` afterwards) checks the planning
  repository out at `.planning`. Without access to the private repository, `git clone` and every CI job still
  work: nothing in `src/`, `tests/`, `docs/`, the runner or the libretro core reads `.planning/`, and CI never
  checks the submodule out.
- **Committing planning.** `commit_docs` is false in `.planning/config.json`, so GSD writes planning artifacts
  without committing them. `scripts/planning.sh sync` commits and pushes them in the private repository;
  `.githooks/pre-commit` refuses any commit that stages a `.planning/` path, so the public tree cannot pick one
  up by accident.
- **Moving the pointer.** `scripts/planning.sh pointer` commits the updated submodule pointer on the current
  branch. Move it at a phase boundary, not on every planning edit: a pointer bump is a public commit that names
  a private repository.
- **Local-only state.** `.planning/sessions/`, `.planning/state.json`, `.planning/milestone.lock` and
  `.planning/research/.cache/` stay uncommitted on both sides; the private repository's `.gitignore` covers them.

The public repository's history before the migration still contains the old `.planning/` tree. Extracting it was
out of scope; it is a separate decision.

## Closing a phase

Every phase ends in a release, and the release pull request is never held. Before a phase is called done:

- no pull request labelled `autorelease: pending` is open (`gh pr list --label 'autorelease: pending'` prints
  nothing), so no release is stuck behind a red check;
- the latest release is the expected version with 19 assets:
  `gh release view --json tagName,assets --jq '.tagName, (.assets | length)'`.

**Closing a milestone.** After the last phase's pull request and its release pull request have merged, switch to
`main`, run `git pull`, and run `sh scripts/milestone-close.sh` before the milestone-close pull request is opened. It
prints one row per check (open pull requests, `CI required` on the head of `main`, the latest release with its tag and
drafts, a merged release pull request still pending, the work tree, and releasable commits since the latest tag) and
exits 0 when every row is ok, 1 when one is off and 2 when none is off but one could not be read. It is a check to
run, not a release gate, and it does not run in CI. An off or unknown row is something to look at and re-run, for
instance while a release pull request is still in flight. The two checks above still apply: the script reads open
pull requests and a merged one still pending, but it does not count release assets.

## Formatting

The tree is formatted with clang-format 21, the version the hygiene lane pins, and a local toolchain may carry
another. A local `clang-format --dry-run --Werror` therefore proves nothing about CI; run the pinned version in
its container instead:

```
docker run --rm --user "$(id -u):$(id -g)" -v "$PWD":/w -w /w silkeh/clang:21 clang-format -i FILES
```

Replace `FILES` with the paths to format.

## Verification digests

A phase's verification digest covers only the files its must-haves' evidence reads, compiles or executes,
directly or transitively, and never the phase's whole changed-file list. Start from each must-have's
`verification.ref`, then follow the `include()`s, sourced shell helpers and consumed fixtures the commands reach
until the set stops growing, and list that closure in the verification report's `covered_files`. Recompute it
with `gsd_run query verification.fingerprint <phase dir> <files...>` and confirm `gsd_run query verification.status
<phase dir>` reads passed, re-running the status query after every edit to a covered path. That reading is
provisional until the phase's last plan re-fingerprints the same closure.

The boundary is the files the evidence rows name plus the CMake scripts, shell helpers and fixtures those
commands execute. A C header reached only through compilation is covered by the tests that compile it and is
not enumerated, while a header an evidence row names by path (for example `tests/core/state_size.h`) is listed.
No automated gate enforces this scope: deriving a transitive closure needs judgement and a guessed gate would be
brittle (rule 7), so the whole-list, presence and pin gates remain the deterministic checks.

A register (`tests/inventory/*.txt`, `tests/built/expected.txt`, `tests/roms/manifest.txt`) is left out of a digest
only when `policy.register_presence` names the entries the must-have needs. It ignores growth, so an appended entry
does not stale the digest, and a removed entry fails the check.

## Withdrawing a release

A published release is immutable, so a bad one is withdrawn and fixed forward:

1. Point `latest` back at the last good release: `gh release edit v<good> --latest`.
2. Edit the bad release's notes to "Withdrawn: <reason>; use v<good>".
3. Fix forward with a `fix:` pull request, which cuts the next patch release.
4. Delete a release only when its content must not be distributed. Its tag name is then gone for good.

## Release App and secrets

The GitHub App `cogmaster-release`, installed on this repository only, mints the tokens that open and merge
release pull requests and publish releases. Events caused by the default `GITHUB_TOKEN` start no workflow runs,
so a release pull request opened with it would never get its required check, and its merge would never publish.
An App token does both, is scoped to this one repository and acts as its own bot. Its repository permissions are
Contents, Pull requests, Issues and Workflows read and write, and Metadata read; each workflow narrows its token
further.

CI holds one variable and one secret:

- `COGMASTER_APP_CLIENT_ID`, an Actions variable;
- `COGMASTER_APP_PRIVATE_KEY`, stored twice: as an Actions secret and as a Dependabot secret, because a
  Dependabot-triggered run sees only Dependabot secrets.

**Setup.** The owner runs `scripts/setup-release-app.sh` once. It needs `gh` with admin rights on the repository,
`jq`, `curl`, `openssl`, `python3` and a browser. It creates the App through GitHub's manifest flow, sets the
variable and both secrets straight from GitHub's response (the key is never printed or written to disk), opens the
installation page preselected to this repository, and waits until a token signed with the key reads the
installation. It stops early if the variable is already set; `--force` creates a new App.

**Rotation.** On the App's settings page generate a new private key, then run
`gh secret set COGMASTER_APP_PRIVATE_KEY < <key file>` and
`gh secret set COGMASTER_APP_PRIVATE_KEY --app dependabot < <key file>`, delete the old key on the settings page,
and delete the key file. Only the owner handles the key. To replace the App itself, rerun
`scripts/setup-release-app.sh --force` and uninstall the old App.

## Dependabot

`.github/dependabot.yml` updates the pinned GitHub Actions weekly, with a seven-day cooldown and the `ci` commit
prefix. Minor and patch updates arrive as one pull request in the `minor-and-patch` group; each major update is
its own pull request and waits for review.

`.github/workflows/dependabot-automerge.yml` runs on `pull_request` only, never checks code out, and acts only
for `dependabot[bot]`. It enables squash auto-merge for the `minor-and-patch` group and for a single update whose
old and new versions share a non-zero major; any other title is left for review, and the log says why.
It waits a bounded time for the mergeability to settle, then refuses an open draft, a pull request that is not yet
`MERGEABLE`, and a conflicting one, and the request is bound to the inspected head with `--match-head-commit`; the
re-read of `autoMergeRequest` is the evidence. A required check
still has to pass before the merge. It reuses the release App key and client ID described above, so the owner has
nothing to set up. `policy.dependabot` fails a group that holds majors or is renamed, and a workflow that uses a
privileged trigger or a checkout.

## Weekly digest

`.github/workflows/digest.yml` runs on Monday and reports on CI without anyone asking. It reads the week's
workflow runs, each run's jobs, the earlier attempts of runs that later passed and the repository's releases, and
`scripts/digest.sh` turns them into the digest: run count and job minutes per workflow, the slowest job, flaky jobs
(a job that failed an earlier attempt of a run that then passed), open `nightly` issues, and the attention items. An
attention item is an open nightly issue, a red or seven-day-idle pull request, a job whose slowest run of the week is
more than half its `timeout-minutes` (the 2x margin is spent), a draft release open for more than an hour, or a failed
`Release` run. A `rehearsal-*` draft is never counted as stuck. The timeout join uses the display name
`scripts/ci-durations.sh` prints (a matrix suffix removed), so `CI required` is matched, not its key
`ci-required`.

The digest goes to the job summary and into the one open issue labelled `digest`, which is rewritten each week
and created when none is open. A comment is added only when the `attention:` count is above 0; a green week
stays silent. To see the digest without writing anything, dispatch the workflow with `dry_run`:
`gh workflow run digest.yml -f dry_run=true`. GitHub dispatches only a workflow that is on the default branch.

A red pull request is read from the workflow runs on its head commit, not from `statusCheckRollup`, which would
need the Checks read and Commit statuses read permissions. The job holds only contents read, actions read,
pull requests read and issues write, and uses no App token. `policy.digest` fails a widened permission, a
schedule other than one Monday cron, a missing `dry_run` input, an App token or a privileged trigger.

## CI speed

The critical path of a pull request run is the longest `needs:` chain, not the longest single job. `wasm32` needs only
`changes`: it compiles its own target and downloads no build artifact, so it does not wait behind a build leg.
The normal-pull-request chain is therefore changes, build and CI required, with `be32`, `wasm32` and
`hash-equality` running beside it; `build-platform` and `retroarch` do not run on a pull request (owner decision
2026-12-17). `be32` is the longest single job, but it runs beside build and does not lengthen the path.

The Linux build matrix (x64 and arm64) fails fast on a pull request: the first failing leg cancels its sibling.
`build-platform` runs its four legs only on a push, the schedule, a `workflow_dispatch` and the release call, and
keeps every leg's result there.

Those numbers come from `sh scripts/ci-durations.sh <workflow file> 40`, which reads the last 40 successful runs of
each job; a conditional job with fewer successes is read over the runs it has. The static analyzer and the tree scan
cost runner minutes, not wall time.

`release.yml`'s `release-ci` job is a `uses:` reusable-workflow call, so it has no job timeout of its own; the jobs it
calls carry their own, and none is invented for the wrapper.

Never run two macOS-using workflows at once (CI and Nightly).

Open a pull request once, at the end, because every push to an open pull request and every edit of its title or body reruns the matrix. An edit of `ci.yml`, a release script or a release config also runs the release rehearsal, about six more minutes per run. A change to `nightly.yml`, the fuzz, z80 or vector tests or the bench sources also runs Nightly, macOS bench included; a later push cancels the earlier Nightly run. A hand dispatch of CI compares the ledger with itself, because the protected comparison takes its base from the dispatched commit, so prove the base judge locally against `origin/main` as [ledger.md](ledger.md#whole-list-ledger) describes.

Whenever CI runs or finishes, look for a cheap speed-up that costs no quality; measured jobs and open items are in the whole-list follow-up seed under `.planning/seeds/`. The ledger and its exit command are in [ledger.md](ledger.md#whole-list-ledger).

A job that fails at an `apt` step with "Temporary failure resolving" hit a runner DNS fault: `gh run rerun <id> --failed`
reruns only the failed jobs and spends no macOS minutes.

`sh scripts/ci-durations.sh tests <run-id>` lists each test with the lanes that passed it and its slowest seconds. Settle
a timeout from two runs, never one. When the weekly digest names a slow or flaky job, rerun only the failed jobs and read the table first.

## Repository settings

`scripts/apply-repo-settings.sh` holds the repository's settings as code, and `.github/rulesets/main.json` holds
the branch ruleset. The script applies, idempotently:

- squash merging only, with the pull request's title and body as the commit message, auto-merge, branch deletion
  on merge, branch updates, and no wiki or projects. The body, not the list of commits, keeps a CI skip token in a
  branch commit from landing on `main` and suppressing its CI and release runs;
- secret scanning with push protection, private vulnerability reporting, Dependabot alerts and security updates;
- Actions pinned by full commit SHA, a read-only default token, and no pull request approval by Actions;
- immutable releases;
- the eight labels `bug`, `compatibility`, `enhancement`, `docs`, `performance`, `needs-info`, `nightly` and
  `digest`;
- the ruleset, replaced by name: no deletion or force push on the default branch, linear history, pull requests
  with no required approval and squash merging only, and the `CI required` check from GitHub Actions, with no
  bypass.

The owner runs it with admin rights, once after creating the repository and again at each milestone tune-up. The
ruleset blocks every pull request until a run has reported `CI required`, so before CI has ever reported, run it
with `--no-ruleset`, and run it again without that flag once a run has reported the check.

`scripts/apply-repo-settings.sh --check` only reads. It compares every setting above, each label's colour and
description, the App's variable and secrets, and the live ruleset with the committed file. It prints one `drift:`
line per difference and exits 1 if there was any (`no drift on <repository>` otherwise). Run it at each tune-up
and after changing anything on the repository's settings page. Change a setting in the script, not by hand, then
apply it.

## Negative controls

A check that cannot fail proves nothing, so each repository check has a self test that feeds it a known fault.
`tests/cmake/expect_fail.cmake` runs a command and passes only when it exits with the expected code and its output
matches the expected message; a crash or a missing file does not count as the expected failure.

| Self test | Fault fed to the check |
|---|---|
| `abi.undefined.self_test` | A library that calls `abort`. |
| `abi.globals.self_test` | A library with a writable file-scope counter. |
| `abi.api_version.self_test` | A copy of the header with one extra function and no API version bump. |
| `abi.nofp_fixture` | On the `nofp` lane, one `double` division, which must fail to compile with GCC's own diagnostic. |
| `docs.api_names.self_test` | A header declaring a call its guide omits, beside a guide naming a call the header lacks. |
| `runner.hash.self_test` | The Master System card's hash checked against the Game Gear pin. |
| `runner.hashes_compare.count.self_test` | Fewer `hashes.txt` files than required. |
| `runner.hashes_compare.byte.self_test` | Two `hashes.txt` files one byte apart. |
| `libretro.info_claims.self_test` | An `.info` file claiming a capability no test covers. |
| `policy.no_skip.self_test` | A test file that sets a skip property. |
| `release.archive_contents.self_test` | A libretro zip without `THIRD-PARTY-NOTICES.md`. |
| `release.floor.self_test` | An impossible floor for the leg's system. |
| `release.single_version_source.self_test` | A repository whose second tracked file repeats its version. |
| `hygiene.tree.self_test` | An untracked file holding a home directory path. |
| `hygiene.no_float.self_test` | Six floating-point lines beside two that only look like them. |
| `hygiene.timeout_comments.self_test` | Five timeouts that are bare, a guess, provisional, under twice their run or a floor under 5 minutes. |
| `policy.digest.releases_write` | A digest job that writes a release while the releases job grants only `contents: read`. |
| `policy.pins.self_test` | A pins row whose digest does not match its file; `fetch-pin.sh` must stop before touching the destination. |
| `policy.title.self_test` | The title `Phase 1: A test frame in RetroArch`. |
| `policy.publish_set.self_test` | 17 of the 18 release zips; `publish.sh prepare` must name the missing one. |
| `policy.ci_required.self_test` | A copy of `ci.yml` whose roll-up ignores `heavy`, so a skipped build would pass. |
| `policy.ci_required.key_set` | A copy of `ci.yml` whose roll-up program no longer names `build`. |
| `policy.gate_base_copy.self_test` | A copy of `ci.yml` with the hygiene overlay's pull-request guard removed. |
| `policy.permissions_union.*` | A new `ci.yml` job asking a permission `release-ci` does not grant, or a `release-ci` granting less than `ci.yml`. |
| `policy.action_pins.self_test` | An action referenced by a tag. |
| `policy.e2e_budget.self_test` | Two files totaling 301 lines under the RetroArch test budget. |
| `policy.firmware_scan.*` | A zip holding a file with an injected SHA-1, a copier-headered member, a cartdb or manifest row, an empty directory and a zero-row table fail; a clean zip, a loose headered file and a misaligned `00` hex match pass. |
| `policy.firmware_window.*`, `hygiene.byte_run.*` | A planted 32-byte window fails (also in a C array, a non-ASCII file name, a libretro module and a release zip), a 31-byte one passes; an unreadable target, a zip that will not open, an unusable or empty dump directory fail; 300 byte literals fail, 255 pass. |
| `cart.generator.catalog` | A bidi, control-byte, leading `=` or invalid title, a pin without its licence, and a count that is only a claim. |
| `compat.reasons` | A catalog reason the vocabulary lacks or has retired; a vocabulary that drifts from the slots with no board. |
| `compat.whole_list.count` | One identity removed from the ledger, a typed count one low, an id the catalog lacks. |
| `compat.whole_list.fresh` | A catalog line deleted, an `unknown` hand-flipped to `unsupported`, a stale derived field. |
| `compat.whole_list.fresh.self_test` | The four faults above fed to the freshness check, which must name each. |
| `compat.whole_list.reason` | An empty or unlisted reason, `unsupported` on a supported board, `pass` on a board with none, a catalog line unlike its fact, or a fact with no line. |
| `compat.whole_list.runnable` | A seeded profile the core refuses (a Game Gear with a paddle exits 77). |
| `compat.hardening` | A title that spoofs direction, hides characters or opens as a formula; a markdown title that becomes a link; 8,193 rows. |
| `compat.page_bound` | A page bounded only because today's ledger is small. |
| `compat.page_bound.self_test` | A copy with its caps raised, which must exceed the page budget. |
| `compat.exit` | A ledger no parser reads, an `unsupported` row with no reason, a fixture `fail`, a floor that drops, a flag that stays or goes against the rows. |
| `compat.exit.self_test` | A met verdict nobody has taken, a tie that passes both ways, 19 passes, 20 fixture or compound passes. |
| `policy.claims_scoped` | An over-claim in the README, the `.info` or the page, a planning label (`v2.0`) in user text, a leftover of the removed status label. |
| `policy.claims_scoped.self_test` | One tree per fault above, beside a passing flag-absent tree. |
| `docs.budgets.ratio_equal` | One physical check line against ten core lines, including unterminated final lines. |
| `docs.budgets.unclassified` | A checker omitted from the responsibility inventory. |
| `docs.budgets.policy_unclassified` | A `tests/policy/*.cmake` helper omitted from `tests/policy/repository-checks.txt`. |
| `docs.budgets.helper` | An additional counted compatibility helper exceeds an otherwise passing ratio. |
| `docs.budgets.helper_unclassified` | An unclassified compatibility parser helper beside a classified checker. |

The window controls run only in the Linux `hygiene` lane; `local.firmware_window_scan` runs in the `library` preset and says it compared nothing when no dump is set. The window scan misses base64, decimal lists, XOR, compression, `xxd` and `hexdump -C` layouts and a dump kept as a zip. A nested archive in a release zip is not re-extracted (`release.archive_contents` pins each member set); a padded dump of the same BIOS passes the release scan and only the window scan catches it.

`docs.budgets.ratio_below` supplies the passing boundary: one check line against eleven core lines. Both `ci`
and `hygiene` execute these cases and `docs.budgets`; the equality and omission cases require the intended
nonzero status and diagnostic. The hosted-size negative control totals two files, including a nested helper
whose last line has no newline, to prove the complete helper tree counts.

`tests/policy/repository-checks.txt` classifies every implementation under `tests/cmake`, `scripts`, `cmake`,
`.githooks`, `tests/policy/*.cmake` and the `tests/compat` parsers by responsibility. The `check` rows include
the complete shared CMake/POSIX scanner, core ABI, JUnit, inventory, negative-control and hook helpers. Every
physical line counts, including comments, blanks and an unterminated last line. Their sum multiplied by ten must
be strictly less than the physical C/H lines under `src`; neither rounding nor an exemption for an older checker
applies. Unclassified code fails first, so new compatibility parser and judge scripts cannot silently escape the
numerator.

Build/bootstrap operations, remote administration and release publication, fixture execution, packaged-output
integration tests and the CI job router have individual reasons for exclusion in that file. The archive/floor
tests still execute their positive and negative cases in `ci-release`; their responsibility is installed
deliverable contents and loader compatibility. Registration and fixture construction are test cases rather
than checker implementations. Core ABI policy and every shared assertion helper remain counted in full.
`repository.cmake` dispatches the source policy checks to one POSIX scanner; established test names identify
their faults. `policy.e2e_budget` counts every file under `tests/retroarch` and its shared pixel oracle
`tests/fixtures/play.h`, at most 300 lines. Its shared-helper control rejects 280 driver plus 21 oracle lines.

The `perf.gate.*` tests feed the instructions-per-frame comparison its edge cases: identical, exactly +1.00 %,
+1.01 %, an allowed exception, unstable bases, no base and a missing measurement. `policy.publish_ref` and
`policy.publish_signer` show that a release verifies only from `refs/heads/main` and only as signed by
`release.yml`, using logging `gh` and `curl` stubs.

The controller path's tests and what each guards are listed in [controllers.md](controllers.md#tests).

## Quality ceilings and floors

`quality.json` holds the measured limits: ceilings `docs.max_bytes`, `size.zip.library`, `size.zip.runner`,
`size.zip.libretro` and `size.wasm`, floors `tests.ci` and `tests.wasm32`, and a `reasons` list of `{key, reason}`
entries. `tests/cmake/quality.cmake` checks a measured value against its key and fails naming it. Each limit is
enforced in one place:

- the `ci` preset checks `docs.max_bytes` (through `docs.budgets`) and the two test-count floors (`policy.quality`);
- each build leg's `Size ceilings` step checks its three zips after packaging;
- the `wasm32` lane's `Size ceiling` step checks the runner module.

Each size step also runs a control that an oversize value exits 1 naming the key. Numbers are tightened by hand at a
tune-up, to about 15 percent above the largest value measured over the six legs. On Linux x64 the build job compares
the file with the base branch's copy: a ceiling that rises or goes, or a floor that falls or goes, fails unless the
head's `reasons` holds an entry for that key whose text the base does not already hold. A pull request whose base
has no `quality.json` passes. Tightening needs no reason.

## Pinned downloads

Cartridge metadata comes only from the four per-file CC0 MAME hash lists at
`1d7a454ed79e97d35d2a9f127ac029ead94711d6`. Fetch the `mame-sms`, `mame-gamegear`, `mame-sg1000` and
`mame-sc3000` rows with `scripts/fetch-pin.sh`, then, from the repository root, run

```
cogmaster-cartdb --pin <commit> --catalog tests/compat/catalog.tsv --counts tests/compat/pin-counts.txt \
  sms.xml gamegear.xml sg1000.xml sc3000_cart.xml --fixture tests/cart/fixture_facts.txt > src/cartdb.inc
```

The run writes `src/cartdb.inc` to stdout, the catalog and counts to the named files, and prints the reconciliation. A pin bump regenerates all three in one run; the tests check them against each other, not the lists, so `cmp` them. `--pin` is required and is
printed on the table's first line. The fixture input is a fixed owned fact, never the assembler output;
assembly checks its SHA-1 after linking, and no core target depends on fixture assembly. The bounded C17
converter never expands DTDs or external entities.

Every slot in the lists maps through the slot table in `tools/cartdb.c` to a board or to unsupported with a
stated reason; that table is the one place that maps a slot to a board. A slot the table does not name fails
the run, and `--list-slots` prints the names. Stderr prints one `cartdb: slot` line per slot with its seen and
emitted counts. Compound or incomplete records are counted as seen and not emitted: they get a catalog line, not a table row. The pinned
conversion has 1,707 candidates (the eight owned fixtures included) and 21 compound records.

A row is a binary SHA-1 with fixed-width facts and no title. Titles live in `tests/compat/catalog.tsv`
(ten tab-separated fields, the title fifth; public records only), which `scripts/compat-update.sh` reads. Identical
hardware facts with card/cart aliases coalesce. Conflicting board, size, persistence or video facts fail
conversion. The table identifies content; membership makes no gameplay claim. Generator tests use authored
XML, not commercial bytes, and the owned fixture rows stay out of the catalog. Their public-identity flag is zero.
Each fixture row in `tests/cart/fixture_facts.txt` is the SHA-1, size, board, machine, region, video, persistence,
declared size, geometry, the two controller codes, the slot and a title; the generator accepts only the five known
shapes (battery, EEPROM, Sports Pad, Paddle and the four SG-1000 RAM-window boards, which declare a slot of 6, 7, 8
or 10 and an 8 KiB or 2 KiB window). Editing `sports_pad.asm`, `paddle.asm` or one of the SG-1000 board images
changes the image hash, so the build fails until the row is re-pinned and the table regenerated.
`cart.fixture_hash` renames the image and tests the production loader; `cart.fixture_wrong_hash` proves a
changed expected identity is refused.

Two gates guard the table. `size.cartdb` in `quality.json` bounds the table's object file, measured on Linux
x64 in the Size ceilings step. The `cart.generator` test also checks that the first line of `src/cartdb.inc`
names the commit `pins.txt` pins, so a pin bump that left the table stale fails.

When adding a repository check or a shared parser/judge helper, add its responsibility to
`tests/policy/repository-checks.txt`. Keep check implementations in CMake script mode or POSIX sh and count
shared helpers in full. Exclusions explain actual build, runtime or release operations individually; moving
a check to another directory does not change its responsibility. The recurring `docs.budgets` check rejects
unclassified implementations and a numerator at or above one tenth of `src` C/H physical lines. The
`fixtures.registers` check compares the built fixture directory with `tests/built/expected.txt`, the `# built:`
block in `tests/roms/manifest.txt` and the `tests/diag/expected.csv` names, so a new fixture must be registered
in `tests/built/expected.txt` and in the `# built:` block, and any name the diagnostic CSV uses must also appear
in `tests/built/expected.txt` (the CSV is a diagnostic subset, not a third full register). The one exception is
`bios_gg_nocart`, a diagnostic case over the `bios_gg` fixture rather than a built image, which the check exempts. Run
`cmake --workflow --preset ci` and `cmake --workflow --preset hygiene` after changing the inventory or helpers.
Keep the existing fault diagnostics and negative controls when consolidating checks. Hosted RetroArch code,
including any helper, stays under `tests/retroarch` so its independent 300-line check sees the whole driver.

`pins.txt` lists every pinned download as `name version url sha256`, and `scripts/fetch-pin.sh` checks the
SHA-256 before use. Take a long-term-support patch release when it fixes a security advisory, and move to the
next long-term-support line before the current one's end of life. Each bump is one `ci:` pull request whose
digest comes from the release API (the asset's `digest` field). Packages installed with apt stay unpinned: they
are signed, and drift fails loudly as a build failure or a hash change. Actions are pinned by commit SHA in the
workflows, with the tag in a comment; `policy.action_pins` rejects any other reference.

Two pins are test data and a tool rather than runtimes, and move on their own terms:

- **`sst-z80`**, the SingleStepTests Z80 vectors at one commit. Move it only when upstream fixes a vector the
  allow list excuses or adds coverage. In the same pull request, regenerate `tests/vectors/z80/sst-sample.bin`
  ([conformance.md](conformance.md#regenerating-the-sample)), update its SHA-256 in `tests/roms/manifest.txt`,
  and remove the allow lines the move settles. The nightly `vectors.sample_equal` fails if the sample is left
  behind. The digest is that of GitHub's archive of the commit.
- **`wla-dx`**, the assembler for the test fixtures. Move it when a release fixes a bug the fixtures meet. The
  fixtures' SHA-256 lines in `tests/built/expected.txt` should not change; if one does, find out why before
  accepting the new digest.
