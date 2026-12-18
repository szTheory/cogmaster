# cogmaster

A Sega Master System and Game Gear emulator core in C. This repository ships three things: a C library, a
headless command-line runner (`cogmaster-run`), and a libretro core. RetroArch or another host provides the
window. One core covers both machines (and the Mark III and Japanese FM unit); the Game Gear is a machine profile,
not a second emulator.

Project state lives in `.planning/`, a **private git submodule** (github.com/szTheory/cogmaster-planning)
mounted at that path; the public repository tracks only the pointer. Planning artifacts are never committed
here: `commit_docs` is false and `.githooks/pre-commit` refuses a staged `.planning/` path. Commit planning in
the submodule with `scripts/planning.sh sync`, and move the pointer with `scripts/planning.sh pointer` at a
phase boundary. Inside it: PROJECT.md, REQUIREMENTS.md, ROADMAP.md, STATE.md. Reference material
with sources is indexed in `.planning/preparation/README.md`; open the file it points to before designing or
building a subsystem. Settled choices are in `.planning/preparation/DECISIONS.md`; do not reopen one without new
evidence. Lessons from the sibling emulators are in `.planning/LESSONS.md`; re-read it at every discuss step.

## Rules

1. **Reuse permissively, never GPL.** MIT, BSD, ISC, zlib and CC0 code may seed a module, with its notice kept as
   `PROVENANCE.md` describes (ares is ISC; MAME's VDP is BSD-3). GPL, LGPL, non-commercial and unlicensed
   emulator source is never opened and no copy of it is kept in the workspace; reference emulators run only as
   released binaries.
2. **Three deliverables.** Library, runner, libretro core. No window, audio-device or input-device code.
3. **Clean tree.** No ROM, BIOS or save bytes except fixtures listed in `tests/roms/manifest.txt`. No personal
   paths, e-mail addresses or names. Commits use the GitHub noreply identity. `scripts/hygiene.sh` checks every
   commit and push (enable the hooks with `git config core.hooksPath .githooks`). Planning is private: a commit
   that stages a `.planning/` path is refused, so owner-specific material cannot enter the public tree.
4. **Deterministic, bounded core.** Integer-only. All state lives in the instance. The same inputs give the same
   frame and audio hashes on every platform. Every call returns within a bounded amount of emulated time, even
   for a hostile or jammed ROM. The core never reads a wall clock; the host injects time.
5. **Tested and documented together, within budgets.** Every behaviour change lands with a test that
   `cmake --workflow --preset ci` runs. The README stays user-facing and short; testing, CI and maintainer docs
   live in `docs/`; the public header stays terse and puts behaviour prose in `docs/`.
6. **Verification is automation-first; the owner verifies nothing by default.** This is settled; do not
   re-propose it. Deterministic checks go in tests; integration, end-to-end and smoke checks go in CI when they
   catch recurring regressions; a check with no recurring value is run once by the agent and recorded as a
   command and an exit status. A phase's verification digest covers only the files its must-haves' evidence
   reads, compiles or executes, directly or transitively, and never the phase's whole changed-file list. The
   agent makes the judgement calls itself: it reads docs against the code, views images and screenshots, and runs RetroArch. A command against the owner's private library is automated too: once the owner authorizes automation, the agent runs it and records only counts or verdicts, never a byte, name or path. What only a merge can show is confirmed at ship (rule 9), not in
   UAT. Ask the owner only for identity-bound consent (the App key, admin settings, a merge that rule 10's
   auto-merge cannot make) or a run on their own hardware, and say why.
7. **Proportional gates.** Repository-check code is CMake `-P` or POSIX sh and, from phase 3, stays under a
   tenth of `src/` lines. Real-host end-to-end test code (RetroArch) stays under 300 lines in total, checked by a
   test. Every gate names the fault it prevents. At most two code-review fix rounds and one gap round per
   phase; code review runs before verification, never after it. Review findings about test or tooling code
   become seeds, not requirements. Re-plan a gap only with new evidence.
8. **No invented ceremony.** Never introduce attempt quotas, "formal slots", admission or publication
   ceremonies, lifetime counters or qualification campaigns. A session is bounded by time and tokens only. A
   failing harness assertion is a test bug to triage, not a release gate. Requirements never name a fact that
   only a published release can show, and never need a person who is not the owner.
9. **One GSD step per session, then stop — except `/gsd-autonomous`.** The owner runs `/gsd-autonomous` to
   chain the remaining phases of a milestone in one session; it is the only permitted chain. Report what
   finished and the exact next command. Never run `/gsd-next`, `/gsd-manager`, `/gsd-progress --next` or `--do`,
   any other GSD command whose arguments contain `--auto` or `--chain`, or `/gsd-profile-user`, and never set
   the hygiene bypasses `COGMASTER_ALLOW_CHAIN` or `COGMASTER_ALLOW_MAIN_COMMIT`. Inside a step, proceed without
   routine confirmations. Record the runtime and model used in STATE.md at every phase step.
10. **Branch, then pull request.** Never commit on `main` once a remote exists. Before the first GSD step that
    commits, branch off `origin/main`: `phase/NN-slug` for a phase, `milestone/vX.Y-slug` for milestone steps,
    `gsd/roadmap` for the kickoff. After `/gsd-ship`, give the pull request a Conventional Commit title, run
    `gh pr merge --auto --squash` in a shell (never inside GSD command text), and confirm a CI run exists on the
    head commit; after the merge, confirm the release pull request is green. Every phase ends in a release;
    the release pull request is never held. The planning pointer moves on a branch like any other change
    (`scripts/planning.sh pointer`), never on `main`.
11. **Evidence is a command, an exit status and a run URL**, never a committed log. Evidence is written by the
    command that produced it, from the repository root, with no `cd` chains.
12. **Pins are public.** A seed or fixture is pinned to a commit that `gh api repos/<o>/<r>/commits/<sha>`
    answers 200 for, never to a sibling's working tree or an unpushed branch. Sibling code is fetched with
    `gh api`, never read from a local checkout.
13. **Lessons.** Inbound lessons in `.planning/LESSONS.md` are hypotheses until reproduced here. When the owner
    asks to "export lessons", produce a pasteable block from that file's template.

## GSD summaries

Every plan SUMMARY carries `requirements-completed:` and a block-style `coverage:` list. Each entry has `id`,
`description`, `requirement`, `verification` (kind one of unit, integration, e2e, automated_ui,
manual_procedural, other; `ref`; `status`) and `human_judgment` (true only for what rule 6 leaves to the
owner). No flow style `{}` and no inline `#` comments in that block. Plan acceptance checks assert on exit
status and tolerant regexes, never on a tool's exact output text.

## Style

Small modules, plain control flow, fixed-width integer types. Public names start with `cogmaster_`; each module
prefixes its own names. A hardware comment says what the hardware does and cites its source (a document, or a
`.planning/preparation` section). No planning IDs in code, test names or user docs. To decide how to do
something, follow the ladder at ponytail.dev: remove the need, reuse what is here, use the standard library, use
the platform, and only then write the minimum new code. Another copy and paste beats another dependency: when
outside code is needed, a permissive seed with its notice is preferred to a new package, so the dependency tree
stays small and flat.
