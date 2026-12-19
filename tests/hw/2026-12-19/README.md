# The one-sitting hardware hand-off

Scaffold written 2026-12-19. This directory carries the sitting; it does not take it.

The consoles are in storage, so the sitting is carried, never taken, and it never gates a release;
a later sitting is a new session rather than a reopened phase, so copy this directory to a new date and fill
that copy in.

This directory holds text only. It references the four profile images by name and never copies one, and it
holds no ROM, BIOS or save byte.

## The four consoles and their images

| Console | Image | Run it as |
|---|---|---|
| Master System 1 | `build/ci/fixtures/vdp_timing_sms1.sms` | `--machine sms1 --video-mode sms` |
| Master System 2 | `build/ci/fixtures/vdp_timing_sms2.sms` | `--machine sms --region ntsc-u --video-mode sms` |
| Japanese SMS / Mark III | `build/ci/fixtures/vdp_timing_jp.sms` | `--machine sms --region ntsc-j --video-mode sms` |
| Game Gear | `build/ci/fixtures/vdp_timing_gg.gg` | `--machine gg --video-mode sms` |

Build them with:

```sh
cmake --preset ci
cmake --build --preset ci --target cogmaster-fixtures
```

Each image is written to a flash cartridge and booted on its console. The image measures and never judges;
the photograph is the verdict.

## The sitting

1. Write the console's image to a flash cartridge, insert it, and power the console on.
2. Photograph page 1. The image flips to page 2 on its own counter at 330 (runner frame 334) and back to page 1 at 630 (runner frame 634); photograph page 2 while it is up.
3. Read each record off the two photographs and type it into `session.csv` as `NN VVVV`, the record id and
   its four hex digits. A record the console cannot measure is drawn as `NN ----`; type `----` in its value
   column.
4. Type the console inventory once per block: the model, the region, the TV standard, the VDP type, the
   cartridge, the firmware and the video path.
5. Type the CRC-16 the image draws in double-height digits below the rows into the `crc` column of every row
   of that console's block. The CRC is the photograph's own check on each record's id, `----` flag and value:
   a transcription error in an id or a value makes the recomputation disagree with it. The inventory columns
   and the console and rom labels are not covered by the CRC.
6. Run the check:

   ```sh
   cogmaster-run --mailbox-check session.csv
   ```

   It recomputes the CRC-16 over the typed rows and refuses a set whose CRC differs from the photographed
   one, naming the row.

One photograph per page, one page per photograph, four consoles. Nothing here is a gate: a sitting that
never happens leaves this directory exactly as it is.

## The records

| Id | Record |
|---|---|
| `00` | H at the frame-handler entry |
| `01` | H at the line-handler entry |
| `02` | V at its boundary |
| `03` | H at the frame interrupt acceptance |
| `04` | H at the line interrupt acceptance |
| `05` | V at the line-interrupt reload |
| `06` | the vertical-scroll latch |
| `07` | the SMS1 zoom slot rule |
| `08` | the open-bus byte |
| `09` | the H-counter latch edge |
| `0A` | V at the Pause NMI |
| `0B` | V at the `$0066` entry |
| `0C`-`0F` | reserved |

`00`-`0B` are measured where the console supplies the stimulus. A profile with no such rule writes the
record invalid, so `07` is `----` on every console but the Master System 1, and the Game Gear writes `07`-`0B`
invalid. `0C`-`0F` are reserved and invalid everywhere.

## The example values

The rows in `session.csv` are an example session read from the four images in the emulator, not a hardware
capture: the hardware values do not exist yet. They are there so the template and its CRC check can be
exercised before the sitting. Replace every value with what your console shows, and replace the inventory
fields with what the console and the cartridge actually are.

The example values were read with:

```sh
build/ci/cogmaster-run build/ci/fixtures/vdp_timing_sms1.sms --machine sms1 --video-mode sms --input build/ci/tests/pause.input --mailbox --frames 40
build/ci/cogmaster-run build/ci/fixtures/vdp_timing_sms2.sms --machine sms --region ntsc-u --video-mode sms --input build/ci/tests/pause.input --mailbox --frames 40
build/ci/cogmaster-run build/ci/fixtures/vdp_timing_jp.sms --machine sms --region ntsc-j --video-mode sms --input build/ci/tests/pause.input --mailbox --frames 40
build/ci/cogmaster-run build/ci/fixtures/vdp_timing_gg.gg --machine gg --video-mode sms --mailbox --frames 40
```

The inventory fields in the example describe the profile each run used; on a console they name the actual
model, region, TV standard, VDP, cartridge, firmware and video path.
