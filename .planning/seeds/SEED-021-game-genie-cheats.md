---
id: SEED-021
status: dormant
planted: 2026-12-10
planted_during: first hands-on play report (Steam Deck, v0.18.0)
trigger_when: a testing session needs a later-game scene, a player asks for Game Genie or cheat support, or a phase touches the libretro adapter's cheat path
scope: medium
---

# SEED-021: Game Genie and cheat support in the libretro core

## Why This Matters

Reaching a later-game regression scene by playing from the start costs minutes per check; a Game Genie code or a
cheat reaches it in seconds. The first hands-on play report (2026-12-10, Steam Deck) named this as its testing
backlog item. It is also a player-facing feature: Game Genie codes are how many SMS and GG players still play.

## What the code shows

- `libretro/libretro.c:696-705`: `retro_cheat_reset` and `retro_cheat_set` are empty.
- `libretro/cogmaster_libretro.info.in:26`: `cheats = "false"`; line 25: `memory_descriptors = "false"`.
- `include/cogmaster.h:294`: the public API has `cogmaster_peek` only, no write accessor, so a cheat cannot write
  guest memory through the public surface today.
- `docs/saves.md:61`: the exported 8 KiB work RAM is described as the span a frontend uses for achievements and
  cheats; it is writable through the pointer, but the core never applies a code.

## What to do

- Decide the route first: implement `retro_cheat_set` in the adapter (the libretro way), or expose memory
  descriptors so RetroArch's own cheat engine can write. Do not do both.
- The Game Genie code format and decoding rule need a primary source before implementation (SMS Power! Game Genie
  pages, or MAME's BSD-3 cheat handling as a fact source). No GPL source. Record the source in
  `PROVENANCE.md` if a table or seed is used.
- If the core applies codes, add the minimum write path (a bounded poke through the existing bus, or a new public
  accessor only if a host needs it) and keep it out of the state's hidden bytes; a cheat is applied input, not
  saved state.
- `.info` `cheats = "true"` only with one registered test behind it, the same rule as `savestate`.
- Tests: a closed-form decoder test with known codes, a fixture whose behaviour changes under a code with a
  negative control (code off equals the unchanged run), and a hostile-code refusal.
- Docs: the controllers or a new cheats guide, within the docs budget.

## What this does not establish

A working cheat does not prove a later scene is correct; it only reaches it. Cheat support is not a compatibility
claim, and it must not become a gate.

## Breadcrumbs

- `.planning/RETROSPECTIVE.md` — the 2026-12-10 play report.
- `.planning/preparation/HOSTS-AND-INTEGRATION.md` — libretro memory descriptors and achievements.
- `docs/saves.md` — the writable system-RAM span.
- Rule 8: no cheat campaign; one route, one test each.
