# Compatibility ledger

This page covers the compatibility ledger and its process: what the local library run records, how a public update and a protected comparison work, the ledger file formats, and the whole-list ledger. Test-data conformance is in [conformance.md](conformance.md).

The local `library` workflow enumerates one directory in deterministic shell-glob order: regular `.sms`, `.gg`, `.bin`, and
`.rom` files, case insensitive, including hidden names. It excludes symlinks, directories and other
extensions, and never recurses. Filenames pass as inert environment data, including quotes and semicolons.
Every candidate is probed once; supported metadata misses run 20 frames and remain `unknown`. Accepted
ledger predicates run with their fixed configuration, capped at 600 frames each. Only exact admitted
SHA-256 fixture bytes receive fixture expectations. Empty libraries explicitly report zero coverage;
a missing directory fails configure. `unsupported`, `malformed_io` (invalid small image or read failure),
and `infrastructure_error` remain separate from evaluated `pass`/`fail`. Evaluated-image coverage and
predicate totals are separate from candidate and attempted-image counts. Current observations never become expectations.
All probes, private names, hashes and diagnostics stay in ignored `build/library/results/`; the command
prints aggregate counts only. These bounded observations establish no playable, completable or sound claim.

To propose a public update, run `sh scripts/compat-update.sh build/library/results/public-facts.csv`.
Stdout is a candidate ledger; review it before replacing `tests/compat/ledger.csv` and regenerating
`docs/compatibility.md`. Only already seeded cases with a CC0 public identity and the exact accepted
predicate, configuration and expectation can change. Titles come from `tests/compat/catalog.tsv`; filenames and
local evidence are discarded. The update permits only the fixed predicate status, valid date and current
core commit. Unknown IDs, other new predicates or golden values, other profiles, and fixture updates are
discarded; extra columns and invalid dates reject. The library judge adds only boots@600 under the default
configuration, by (id, profile): a seeded default row of a catalog cart flips to pass or fail, and a missing PAL or Japanese FM profile is added; device, skipped and
unsupported rows keep their own configuration and are never overwritten, and a fact for a skipped identity is
discarded. `sh scripts/library.sh run` merges only if the ratchet passes and the page fits its cap.
Owned fixtures stay managed by the reproducible CI
fixture path. No screenshot, RAM/save dump, trace, path or newly observed hash is exported. A missing
accepted expectation remains `unknown`, even if the image ran successfully. Metadata membership never
guarantees support. The existing protected-base ratchet still judges a PR.

`sh scripts/library.sh diagnose` explains the carts that fail. It runs every catalogued default-profile cart (catalog status
`unknown`, pad and pad) under its first NTSC profile with `cogmaster-run --diagnose` and prints, for each failing row, the catalog
title, the cause group, the first non-blank frame, the first fault kind, device and PC, and the board chosen, then group counts
and totals. The groups are fixed before any run. It never writes the ledger or the page, never prints an image byte, digest,
file name or path, and keeps only `build/library/diag/diagnose.txt`. Under each group it counts the evidence classes of the
runner line (video mode, mapper address, size and header), as class words only, never a value.

The [compatibility ledger](compatibility.md) reports accepted predicates, never general support.
`runner.expect.predicates` exercises independent frame/RAM values, mismatch/usage/refusal/I/O
statuses, mailbox completion and interrupt-driven HALT smoke, with static-display and first-fault
controls. `compat.fixtures` executes each evaluated own-fixture row only after checking its admitted
build digest and resolved board; the initial four evaluations cover two fixtures. Its public result
CSV stays under the build tree. CC0 game identities start unknown and metadata membership proves
no behavior. Private-library execution is separate subsequent work.

Passing compatibility cases are protected by `scripts/compat-ratchet.sh BASE HEAD ALLOW DATE BASE_REV HEAD_REV`.
The adjacent shared parser normalizes ROM/profile/TV/board/video/devices/script path and SHA-256,
frame and RAM address before comparison; expected bytes and hashes stay outside identity. Duplicate aliases
reject. A missing pass, changed value, script digest, device or profile requires one dated exception naming
the unique old passing predicate. Unchanged statuses, unknown transitions and fail-to-pass are allowed.
Exceptions in `tests/compat/allow.txt` use `YYYY-MM-DD <id> <old-predicate> [<region>/<tv>] <reason words>
behaviour-rev=<new revision> expires=YYYY-MM-DD` on one line. The revision must exceed the base and equal
the head; the date cannot be future. Expiry is inclusive and at most 60 days after the supplied judge date.
An ambiguous predicate matching multiple profiles rejects; name one with `<region>/<tv>`, for example `export/pal`, which
excuses that row alone. Neither core code nor this judge reads a clock.

The comparison runs the base branch's judge, which cannot read a machine term its grammar has never
heard of. When the head grammar is exactly the base grammar plus the machine terms the head ledger
uses, the comparison runs the head judge instead and prints `compat: machine vocabulary migration`; the
head judge still enforces every rule below. Any other grammar difference, including a term the head
grammar also rejects or a dropped base term, runs the base judge and fails closed.

`sh scripts/compat-common.sh normalize tests/compat/ledger.csv` emits canonical quoted CSV;
`docs` emits this ledger page and `cases` emits validated CMake execution facts without title interpolation.
The shared parser accepts conventional doubled quotes and commas inside quoted fields, preserving
semicolons as data. It bounds files to 4 MiB, records to 4096 bytes, fields to 1024 bytes and rows to 8192;
embedded record newlines, empty records and duplicate normalized cases reject. Header-only means
zero evaluated coverage. Output is deterministic under row permutation. `policy.compat_doc_fresh`
regenerates the public page; its corruption control and parser controls run in CI and hygiene.

The header is `id,title,machine,region,tv,mapper,predicate,status,evidence,date`. `machine` is `sms`, `sms1`, `gg`, `sg` or `sc`. `region` is `export` or
`japan` and `tv` is `ntsc` or `pal`; no `any` or `auto`: a row names the setting a run used, not
a fact about the cartridge. A prefix `cfg:video=sms;fm=off;port1=pad;port2=pad;script=none;sha256=DIGEST/` comes
before the predicate: video `sms|gg`, `fm` `on|off`, devices `pad|none|paddle|sports|lphaser`, script a logical
identifier plus its content SHA-256. An omitted prefix or `fm` takes the default (`fm` on only for a Japanese
Master System) and normalization prints the long form. A row's identity is id, machine, region, tv, mapper, the
whole prefix and the predicate kind, frame and address, so rows differing only in `fm` are separate. Predicates:
`frame@F=HASH`, `ram@F:$ADDR=BYTE`, `mailbox@F`, `boots@F` and `audio@F=HASH` (the chips' stream of changes
over frames 1 to F, for an owned fixture, no script; a regression lock, never a claim about sound), F up to
1,000,000. `pal` with the Game Gear or `japan`, and `fm=on` with the Game Gear, are refused as the core refuses
them. Format 1 files (`ntsc-u|ntsc-j|pal|any`, no `tv`, no `fm`) are still read and always written as format 2;
`cases` prints a row's fields for readers.

A judged row's evidence may carry one or more ` oracle=<lane>:<agree|diverge>@<frame>` suffixes appended to the
evidence it already holds. The lane is one of `mame`, `gpgx` or `flubba`; the frame is the frame the comparison
was taken at, which is the lane's comparison frame and not the row's predicate frame. The suffix is appended,
never a replacement, and it never changes a row's status; an unjudged row keeps `no owner dump` and gains
nothing. The whole-list gate accepts the optional suffix on a judged SG-1000 row and refuses a malformed one,
such as an upper-case lane token.

A `drawn@F` predicate (display enabled, no first fault, and at least one frame up to F holding a pixel that differs from that frame's first pixel) was evaluated and not adopted, because a measurement over a private library showed it would change no verdict there; `boots` remains the judged library predicate, and the ledger accepts no such kind.

Format 2 replaced the single region column (`ntsc-u`, `ntsc-j`, `pal`, `any`) by `region` and `tv` and added
`fm` to the run configuration. A migrated row keeps its status, evidence and date and gains explicit values.
`sh scripts/compat-common.sh normalize FILE` reads either format and prints format 2. A `pass` for a PAL row
means only that the run used the 313-line profile and the predicate was accepted, never that the title is a PAL
release or runs at the right speed.

An audio row pins the transition stream of a fixture under one stated profile (region, tv, fm). It is a regression
lock over our own output, not a sound claim: only the `fm_sweep` and `psg_sweep` fixtures,
`tests/audio/opll_lockstep.txt` and the OPLL oracle prove the sound. `compat.fixtures` compares the profile each
row names with the profile the runner reports, and with the core's default when no `--fm` is given.

Cartridge classification is covered by `cart.database` and `cart.generator`: known nonbattery, unknown,
known battery and unsupported geometry are distinct from board allocation and ledger membership.
`cart.fixture_identity` and `cart.fixture_hash` run the assembled battery fixture through production lookup,
check its mailbox, reject a one-byte identity mutation, retain identity with a copier header, and rename it
without changing classification. Assembly independently checks the fixed SHA-1 fact; the mismatch control
`cart.fixture_wrong_hash` must fail with the identity diagnostic. Physical 24 KiB wiring remains explicitly
unsupported as described in [Cartridge identity and RAM](hardware/cartridges.md).

## Whole-list ledger

`tests/compat/ledger.csv` holds one default-profile row for every Master System, Game Gear, SG-1000 and SC-3000 catalog identity at the MAME pin, so a title nobody has run is listed `unknown`, not missing. The 214 SG-1000 identities are seeded `unknown` with the evidence `no owner dump` and the catalog slot as the mapper when it is a ledger token (`castle`, `othello`, `dahjee_typea`, `dahjee_typeb`, `level3`, `terebi`) or `none`. The compatibility page states the SG-1000 row count and how many are judged, `SG-1000 rows: 214 judged: 0 unknown: 214 (no owner dump)`. The 30 SC-3000 catalog identities are seeded `unknown` with the evidence `no owner dump` and the catalog slot as the mapper when it is a ledger token (`level3`, `megacart`, `multicart`, `music_editor`) or `none`, exactly as the SG-1000 rows are; the page states `SC-3000 rows: 30 judged: 0 unknown: 30 (no owner dump)`, and the SG-1000 count stays 214. An `unknown` row is never locked: only a `pass` or `fail` is protected by the ratchet, so an SG-1000 row can be deleted or changed until an owner dump is judged. An SG-1000 row may carry `pass` or `fail` only when its catalog slot is `-` or one of the four runnable board slots (`castle`, `othello`, `dahjee_typea`, `dahjee_typeb`); a `pass` or `fail` on a refused board or a compound name is refused, and both the whole-list gate and the ratchet enforce it. Rows are public catalog facts and, for a judged row, what this core did with a dump, never that a title works.

`tests/compat/catalog.tsv` is the generator's output: `sha1`, `machine`, `board`, `slot`, `title`, `status`, `reason`, `region`, `port1`, `port2`. The status is `unknown`, `unsupported`, `skipped` or `excluded`. `excluded` is the generator's mark for an SG-1000 identity: its 214 catalog lines are seeded as `unknown` ledger rows, and an owner dump judged later makes one a `pass` or `fail`. A matched SHA-1 of a plain SG-1000 line (board `unsupported`, slot `-`) is loaded as SG ROM_ONLY and the runner exits 0, as are the 19 lines on the ROM-only board (the four sourced RAM-window slots); the two compound lines are not images. Every SG-1000 line whose slot names a board this core models now loads on that board, so no SG-1000 line is refused for its board any more. For a Master System or Game Gear, an entry whose board the slot table lacks is `unsupported` and the runner refuses its SHA-1 with exit 77. An entry MAME marks as not working, or whose record is not one image (several chips, a bad or short dump, no ROM), is `skipped`: no check is run, and it is never a pass. Those rows carry `reason=<token>` as evidence, and the token must be a line of `tests/compat/reasons.txt`; it is marked `retired` once its board or device exists. A compound entry has no image hash, so its id is the SHA-1 of the text `mame/<list>/<name>`. `tests/compat/pin-counts.txt` holds the pin's record counts: 1,476 Master System and Game Gear records with 13 sharing an image, giving 1,463 identities, plus 214 SG-1000 records (212 images and 2 compound names, none sharing an image) and 30 SC-3000 records (30 images, none sharing an image).

`sh scripts/compat-seed.sh LEDGER CATALOG DATE > NEW` writes the ledger. It copies fixture, `pass` and `fail` rows unchanged, regenerates every `unknown`, `unsupported` and `skipped` row from the catalog, and exits 1 on an id that is neither a fixture nor a catalog identity. `compat.whole_list.fresh` requires the committed ledger to be its own output. A pull request is judged by the base branch's ratchet: run `scripts/compat-ratchet.sh` and `scripts/compat-common.sh` from `git show origin/main:` against the new ledger before pushing; it must pass and flip nothing. A machine vocabulary extension is the one exception: reproduce it with the head ratchet against the base ledger, since the base grammar cannot read the new term.

`cmake -DLEDGER=tests/compat/ledger.csv -DINFO=libretro/cogmaster_libretro.info.in -P tests/compat/exit.cmake` (or `ctest --preset ci -R compat.exit -V`) is the exit command. It refuses a ledger no parser reads, a reasonless `unsupported` or `skipped` row, a fixture `fail` and a count that drifts from the pin. It then judges three floors in `quality.json`: 20 cart images with a judged pass, one PAL row and one Japanese FM row. They show a real library run reached the ledger and are not a pass rate. A cart `fail` row prints and never blocks.

A judged row's `core=` stamp names the commit the run judged. When a run judged a commit on a phase branch, a squash merge leaves that commit outside `main`, so fetch it with `git fetch origin pull/<n>/head`; its sources equal the merge commit's, and only the ledger, the page, the docs and the workflows differ. To stamp a commit that is already on `main`, judge it through a detached worktree of `origin/main` and carry the ledger and page diff into the branch.

## Closed titles

A closed title keeps its ledger row `fail`; the source and counts stay in a private decision record, and the row reopens only on the condition named there.

Block Hole stays fail because its interrupt vector returns only on a `$F0` work-RAM power-on residue this core does not fill, and it reopens with a dump that shows the vector returning on zeroed RAM.

Back to the Future Part III's NTSC row stays fail because it is a PAL-only title while its PAL row passes, and it reopens with an NTSC-capable release or a measured NTSC picture.

Super Boy 3 stays fail because it selects the mixed video mode whose nibble is 3 with no independent oracle, and it reopens with a hardware capture or a permissively licensed reference with its own evidence.

Spider-Man - Return of the Sinister Six's ntsc row stayed fail after the owner's one library re-run, and it reopens through the owned timing fixture that reproduces the measured blank-but-live shape under the hand-off, or a new dump or measured picture.

Spider-Man - Return of the Sinister Six's pal row stayed fail on the same measured shape, and it reopens the same way as the ntsc row.

Not a closure: Sonic's Edusoft's ntsc and pal rows now pass. The fast boot's sourced hand-off supplies R1 `$A0` (IE0) and IM 1, so the title's wait for a frame interrupt before it writes any VDP register proceeds. The rows are the library run's verdict for that core through the unchanged ratchet, and they reopen only on new evidence.
