# Ten-minute play check (owner)

One human look at what automation cannot judge. **Not a gate** (rule 6): a defect it finds becomes a seed or a phase
input, never a verification override. Reference captures stay on your machine and are never committed (rule 3).

Provenance: owner-supplied cross-project advice, 2026-12-10 (the portfolio failure mode: large green test counts beside
no game a human has seen). Proposed ask: at the **Phase 21 release**, not Phase 24.

## 1. Put the core in RetroArch (2 minutes)

Paste the README install line (macOS, Apple Silicon) into Terminal:

```sh
mkdir -p ~/Library/Application\ Support/RetroArch && cd "$(mktemp -d)" && curl -fsSL -O https://github.com/szTheory/cogmaster/releases/latest/download/cogmaster-libretro-macos-arm64.zip -O https://github.com/szTheory/cogmaster/releases/latest/download/SHA256SUMS && shasum -a 256 -c --ignore-missing SHA256SUMS && tar -xf cogmaster-libretro-macos-arm64.zip -C ~/Library/Application\ Support/RetroArch cores info
```

Then in RetroArch: **Main Menu → Load Core → Sega - MS/GG (cogmaster)**.

## 2. Load something (2 minutes)

- **Your own dump:** Load Content, pick one `.sms` and one `.gg` from your collection. Do not copy them into the
  repository; the ledger and every gate never see them.
- **Rights-clean fallback:** build the owned fixtures and load the two playable ones:

  ```sh
  cmake --workflow --preset ci
  ```

  then load `build/ci/fixtures/boot_to_play.sms` and `build/ci/fixtures/boot_to_play.gg`. With no content, the
  built-in test card draws instead.

## 3. What to look at (5 minutes)

Automation already proves the frame and audio hashes, the state round trip, rewind and run-ahead in process, and the
deterministic claim. It cannot judge:

- **Colours that look wrong but still change.** Skin tones, sky, the Sega blue. Compare with memory or another
  emulator; a wrong palette still passes the `boots` check.
- **Sound balance.** PSG against FM on Japanese content, stereo left/right on Game Gear, no buzz or DC thump.
- **Input feel.** D-pad diagonals, Pause, two-player, and the device options (Paddle, Sports Pad, Light Phaser).
- **Rewind and run-ahead feel.** Hold rewind; enable run-ahead (2 frames) and check the latency drops without a
  click.
- **Save and load.** Save a state, play on, load it back: picture and sound resume, no pop.
- **Region.** A European cartridge at PAL versus NTSC (Region and timing, then reload content).

## 4. Which claims are agent-run only

- The RetroArch 1.22.2 save / load / rewind / run-ahead session is **agent-run** (`docs/hosted.md`,
  `20-01-SUMMARY.md`). No human has confirmed the feel.
- `savestate = "true"` and `savestate_features = "deterministic"` rest on that agent run plus the in-process proofs.
- The compatibility ledger is a library run, not a play session.

## 5. What to report

One sentence: title, region, host version, and any visible or audible defect. No ROM bytes, no paths. Ten minutes is
enough; a longer session is welcome but not asked for.
