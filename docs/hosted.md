# Hosted RetroArch

The hosted frontend check that runs a real RetroArch against the core, and the in-process content, rendering and input tests beside it. The test entry point and lanes are in [testing.md](testing.md).

## Hosted RetroArch

The `retroarch` job proves that a real frontend shows the frame the runner hashes. It is a CI step, not a CTest,
so it never skips itself off macOS. It runs on a push, the weekly schedule and the release call, never on a pull
request (owner decision 2026-12-17: pull-request CI is Linux only, and this frontend test has no Linux lane). On
`macos-15` it:

1. unzips the core and the runner from the macOS arm64 `build-platform` leg's archives;
2. fetches the pinned RetroArch Metal disk image with `scripts/fetch-pin.sh retroarch-dmg`, which checks its
   SHA-256 before anything opens it, copies the app out and checks its bundle version against `pins.txt`;
3. runs `tests/retroarch/run_retroarch.cmake`: RetroArch gets its own `HOME`, `CFFIXED_USER_HOME` and the
   configuration from `tests/retroarch/test.cfg.in`, and starts with `--verbose -L <core>`, no content and
   `--max-frames=60 --max-frames-ss`. The launch is bounded at 50 seconds and a failure prints its log;
4. writes the runner's frame with `cogmaster-run --frames 60 --png 60:runner.png`, converts both PNGs to BMP with
   `sips`, builds `tests/retroarch/compare.c`, and requires equality;
5. runs the comparator with `--flip` through `tests/cmake/expect_fail.cmake`: it inverts one channel of actual
   pixel (7,3) in memory and must exit 1 naming that pixel;
6. downloads only the owned fixture, the runner input and the production core from the same build. A 14-frame
   baseline records a replay in the released frontend. `replay.c` checks the observed v2 event layout and
   changes only port 0 RetroPad B: press, hold, release, press again. The frontend plays that stream into
   the adapter's normal input callback in a fresh session. The final released frames remain at counter 2;
7. compares both screenshots with runner frames and, independently, every coordinate with `play_pixel`
   (baseline counter/scroll 0, input 2), runs the pixel control on the changed frame and uploads only the PNGs;
8. records sound with `--record` and `tests/retroarch/record.cfg` (mov, 16-bit PCM): the no-content session is a
   silent control, and `psg_sweep.sms` and `psg_sweep.gg` are the sound sessions. `tests/retroarch/audio.cmake`
   requires the movie, `afinfo` exit 0, 188,000 to 196,000 audio bytes, no non-zero byte in the control and at
   least 8,192 in each sound session. It reads no log text.

**Saves across a restart.** `battery.sms` and `eeprom.gg` each run twice in RetroArch on one directory, the second
time with `-DKEEP=1` so `ra-save-<name>/saves` survives. After each run the `.srm` must equal, byte for byte, the one
`cogmaster-run --save-dir` writes after the same number of runs from an empty directory. A control compares the
runner's first and second `.srm` and must fail through `expect_fail.cmake`: the images change their save on every
run, so equality after the second pass shows RetroArch handed the first save back to the core.

The shared driver, helpers, checker, synthetic comparator fixture and pixel oracle total at most 300 physical
lines; `policy.e2e_budget` counts them. The BMP reader accepts the uncompressed RGB24 output from `sips`.
The production core serializes, so the hosted replay steps load it directly, and the test-only checkpoint
module is gone. `libretro.host.content` runs the callback and pixel sequence against the production module.
The portable screenshot tests prove that matching pixels pass and that wrong scroll or a changed pixel fails. The replay layout was measured from the released 1.22.2 binary; no emulator source was read.
The hosted Game Gear case holds Start on frames 5, 6 and 8 and compares the native 160×144 crop at field
origin (48,24) with the shared coordinate oracle.

**The SG-1000 case.** One hosted step loads the owned headerless `sg_modes_g2.sg` through the pinned
RetroArch 1.22.2 and the built core at frame 20, and writes the runner's frame-20 picture with
`--machine sg1000 --video-mode sms`. Both PNGs go through the same `sips` calls, and `compare.c` must print
the exact 256×192 every-pixel-equal line. The step's flipped control runs the same comparison with `--flip`
through `expect_fail.cmake` and must exit 1 naming the first differing dot at (7,3), so the positive result
cannot pass on any two images.

**Rerunning it.** Rerun the job from the run page, or `gh run rerun <run-id> --failed`. On a Mac with a desktop
session the same steps run locally from the job's commands, with `-DRETROARCH` pointing at an installed
`RetroArch.app/Contents/MacOS/RetroArch`.

**The state and run-ahead session.** Beyond the CI job, the agent ran one session by hand against the pinned
RetroArch 1.22.2 binary, the local production core and the owned fixtures, through `tests/retroarch/run_retroarch.cmake`
with config fragments under `build/`. Each check is a command and an exit status, and no log or recording is
committed:

- `ra.state.roundtrip` (auto-save at frame 60, auto-load in a fresh session): auto-save exit 0, auto-load exit 0,
  then `./build/compare` over the loaded picture and straight frame 61 exit 0.
- `ra.rewind.serialized` (a 14-frame input replay with rewind ticks): record exit 0, replay exit 0, the replay log
  carries the adapter's `cogmaster: unserialize` line, and `./build/compare` against straight frames 9 through 14
  exit 0.
- `ra.runahead.single` and `ra.runahead.second` (60 frames, `--record`): each run exit 0, and no
  run-ahead-disabled or not-supported line is present. The single-instance log carried 60 `unserialize` lines
  across the 60-frame run (one per frame), so run-ahead engaged on every frame; the second-instance log carried 2
  (one per instance start), so its per-frame traffic is not visible. The second-instance PCM payload is
  byte-identical to the straight run (`cmp` exit 0). The single-instance PCM equals the straight payload advanced
  by 1,602 stereo frames (two emulated frames; `cmp` exit 1 at byte 3217, then `cmp` exit 0 after the 6,408-byte
  advance); single-instance audio is not byte-identical, and the guide does not say it is.
- `ra.level.matrix` (`basic`, `serialized`, `deterministic` at 8 frames, with the core copied into
  `<RA_DIR>/cores` so RetroArch reads each modified `.info`): `basic` reports rewind and run-ahead unavailable,
  `serialized` reports run-ahead only, `deterministic` reports neither, and `core_info_savestate_bypass` makes
  `serialized` behave like `deterministic`. Every run exit 0.

On every path the log held `cogmaster: unserialize len=293510 size=293510`, the frontend asking for exactly the
cached state size. That pair is the format-18 session recorded in [states.md](states.md); the current format-20
size is 293,604 bytes.

## The oracle lanes

The nightly workflow runs three report-only reference lanes against the core. None is a required check, and none
gates a release. A runtime fault in a lane — a missing binary, a failed download, a Wine or MAME error — is a written
report line, never a red queue. A broken lane script is a different thing: the four lane scripts' self-tests
run only in the nightly and deliberately red it, so a break is caught before the next night's run; a cheap
pull-request job that would run them is re-seeded as a CI-cost question. The comparator's own `--self-test` now
runs as `mame.compare_self_test` in the ci lane on every pull request, so a comparator break cannot merge unseen.

**The MAME lane.** `scripts/mame-report.sh` runs the released MAME 0.289 Windows executable `mame0289b_x64.exe`
under Wine, fetched with `scripts/fetch-pin.sh mame-windows-x64`, which refuses it unless its SHA-256 is
`a1aa7912168c9d1b05e611906bc21b8b9be3935822aead36d12a1da363150b7d`. The release ships no Linux executable, so
the Windows build under Wine is the pinned binary. Every owned SG-1000, Master System and Game Gear image in
the fixture directory is enumerated, with `tests/oracle/fixtures.txt` overriding a fixture's defaults, and each
is compared dot by dot with the runner's frame 60. The board tie the core deliberately refuses is a named
`refused` line, and a tool fault is a named soft line, so a line that is not a comparison says why.

The SMS half is a **Mark III comparison**, and every SMS line says so. Every MAME SMS machine (`sms`, `smsj`,
`sms1`, `smspal`) loads a required Sega BIOS, and `ASSET_POLICY.md` §1 forbids shipping or fetching those bytes.
The only no-BIOS 315-5124 machine is the Mark III (`sg1000m3`), so the owned SMS fixtures are compared against
it, cropped from its 268x224 screen to the core's 256x192 active area under the six-bit `sms` palette. Every SMS
line carries `reference=sg1000m3-mark3 reference_region=japan`, while the core still runs the row's own region
and profile: a region-driven difference is disclosed on the line and triaged as a substitution artefact, never as
a core fault. The SMS2 picture is not compared.

**The GPGX lane.** `scripts/gpgx-report.sh` runs the released Genesis Plus GX v1.7.4 core (inside the pinned
RetroArch 1.22.2 cores archive) through the in-process host's oracle mode, over the same fixture matrix. It is
**corroboration only**: GPGX renders every non-blank picture in the left half only, so a GPGX-only difference is
an oracle limitation, not a divergence. The classifier puts it in its own corroboration section, and it is never
chased and never becomes a hypothesis or a source change.

**The FluBBa cross-check.** `scripts/flubba-report.sh` runs FluBBa's self-checking SMS VDP test at frame 300,
where its result screen is settled, in MAME's Mark III driver and in the core. The ROM states no licence, so
`ASSET_POLICY.md` §3 keeps it in the build tree only, fetched at its access date with a recorded digest and never
committed; a digest scan proves no byte of it is in the tracked tree. A difference is a visible binary-oracle
line, never a divergence in the picture list.

**The classifier and the rolling issue.** `scripts/oracle-classify.sh` reads the report's parsed fields only
(never a raw `detail=` or `command=` text) and asks the shared ledger parser's `oracle` mode to append
` oracle=<lane>:<agree|diverge>@<frame>` to a matching `frame@` or `boots@` row. An audio, RAM or other-machine
row is never touched, and an unreadable report leaves the ledger unchanged. The nightly's `report` job downloads
both report artifacts and upserts one issue titled `Oracle lanes`, found by the `<!-- oracle-lanes -->` marker in
its body (or by that exact title after a night whose body was empty). The issue carries no `nightly` label, is
never closed by the lane, and is rewritten every night: a quiet night still rewrites it, so an empty body means
exactly that the lane did not run.

## Content rendering and input

`fixtures.boot_to_play` compares every native crop coordinate with a hand-expanded
diamond and bar construction, then compares its independently calculated digest with
the runner. `fixtures.boot_to_play.wrong_hash` proves that a changed expected digest
fails. The image digest is checked after assembly. The mailbox test checks eight
released samples and their CRC. `fixtures.boot_to_play.input` checks press in frame 5,
hold in 6, release in 7 and another press in 8, with independently expected counter,
scroll and final pixels. `runner.input` exercises the bounded grammar, both newline
forms, optional final newline, missing/surplus records and invalid fields.

`libretro.host.content` loads those same bytes into the production module with
`need_fullpath=false`. Its frontend supplies the same script, checks one poll before
each frame, reconstructs every callback pixel as RGB444 and checks each coordinate
from frame 4 against the independent oracle. Its final digest equals the runner's.
It also checks descriptor and pad/none claims, disconnected pads and missing input
callbacks. This is in-process integration evidence; the real RetroArch job
described above remains the separate frontend check.

## Cheats

The chosen route is `retro_cheat_set` and `retro_cheat_reset` over an instance-owned table. The adapter
decodes a typed Game Gear Game Genie code, a Pro Action Replay code or an `xt:` X-Terminator code through the
shared host helper and stores all three kinds in the one table through those two entry points. The table has
four application moments. A Game Genie entry is a bounded set of decoded triples the instance consults on the
cartridge read path, the one place every board's cartridge byte passes, so a substitution follows the bank the
mapper is answering at the moment of the read. A Pro Action Replay entry is written to work RAM once per frame at
the frame interrupt. An X-Terminator entry is written when the CPU accepts the `$0038` interrupt vector (IM 0 or
IM 1), after the interrupt push and before the guest handler's first instruction. After a state load, every active
Pro Action Replay and X-Terminator entry is re-applied to the restored work RAM. Every moment except the read
substitution is a work-RAM write, so a game that deselects work RAM through `$3E` bit 4 sees none of them until it
reselects it. Memory descriptors are not exported and `memory_descriptors` stays false.

Memory descriptors are rejected for four reasons:

- a static descriptor cannot express a runtime-banked cartridge: the top-of-window registers re-point three 16 KiB
  slots, the Korean board re-points `$A000-$BFFF`, the Zemina and 4 PAK boards re-point 8 KiB banks, and the EEPROM
  window opens and closes, so a map sent at load time would describe a bank that no longer answers;
- the only proof that a frontend applies a descriptor would be the macOS-only hosted run, which is not the
  portable CTest evidence the runner's frame hashes provide;
- the ABI carries no parameter telling a core what code type a string is, so the core must decode the string itself;
- a writable ROM descriptor would widen the frontend's write surface and break the read-only mapping the core
  publishes.

The `HOSTS-AND-INTEGRATION.md` §7 Cheats row states the same route and the table's four application moments.

Two address bounds apply to a Game Genie code, and they differ. The decoder accepts addresses in `$0000-$DFFF` as a
model bound: the format can encode `$E000-$FFFF`, but the model refuses it as out of range. An add refuses an
SG-1000 family profile at every address for all three kinds, and a Game Genie add also refuses an SG RAM-window
image outright, at every address. On the Master System and Game Gear it accepts only an address below `$C000`, and on a board that
cannot bank it also requires the address below the cartridge size. Both are model bounds: work RAM answers at
`$C000` and up before the mapper, and a non-banking board pads above the image with `$FF`, so a code there has no
real cartridge byte to substitute. A Pro Action Replay add has one bound: the address must lie inside
`$C000-$DFFF`, the work RAM answered before the mapper, and an address outside it is refused at decode. An
X-Terminator add shares that bound: the address must lie inside `$C000-$DFFF`, and an address outside it is
refused at decode. The two published Marble Madness codes that decode to `$DFAF` and `$DEEA` are therefore
decoder tests for the Game Genie rule: a Game Genie add refuses them because a Game Genie code must address the
cartridge, while an X-Terminator add accepts them because both lie inside the work-RAM window.

The table holds 64 entries. That number is the host list's bound, not a claim about how many codes the
original device stored. A malformed code is refused with a stable token, and the token is never an echo of the typed string.

An add the core refuses logs one warning and never the typed string, and every such refusal logs the fixed word
`cheat range`, because the library collapses a profile refusal and an out-of-range address into one status; the
adapter maps `table_full` and `no_content` for the two statuses that can be told apart, but neither is reachable
through the rebuild, so those two tokens are future-proofing and do not appear in a log. A load the core refuses
runs the unload path first, so any active codes are dropped, and the adapter logs the fixed word `cheat clear`
only then, when a code was present; a later successful load starts with no codes.

The [cheats guide](cheats.md) covers the accepted forms, the decode, the cloak caveat and the limits.
