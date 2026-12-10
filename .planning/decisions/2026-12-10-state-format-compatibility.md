# Decision memo: saved-state compatibility across v3.1

**Status:** decided 2026-12-10 — option (a) with a reserved device block. Keep the exact format+behaviour pair
refusal, add the release-note and `docs/states.md` lines, and reserve a bounded zero-filled device-state block in
format 19 so Phase 24 needs no second bump. Written 2026-12-10 on owner-supplied cross-project advice (follow-up
check). This does not change the approved v3.1 scope; it records the policy the phases must follow.

## The fact that drives it

The load refusal keys on the **format and the behaviour revision together**, not the format alone:
`src/state.c:980` refuses when `format != COGMASTER_STATE_FORMAT_VERSION || behaviour != COGMASTER_BEHAVIOUR_REVISION`,
along with the profile, ROM CRC-32, boot mode and BIOS CRC-32. `docs/states.md:130-136` already states the rule: "a
state loads only into the exact pair; a format or behaviour bump refuses older state bytes. Battery saves do: they
are raw persistent bytes with no format or revision in them."

So Phase 22's planned **behaviour revision 20** refuses every format-18 state even if the byte layout never moved.
The v3.0 goal "the format is frozen once" meant no later v3.0 phase moved it (the audit proved `git diff 048ac2e HEAD --
src/ include/` empty); it did not promise cross-milestone compatibility.

## What a user sees across the v0.19.0 release

- **Save state:** a state saved by v0.18.0 fails to load. `retro_unserialize` returns false on any non-OK load
  (`libretro/libretro.c:680-693`), so RetroArch reports a failed load. The refusal status is
  `COGMASTER_STATUS_ERR_STATE_VERSION` (11) through the public API.
- **Rewind buffer:** in memory only; it is lost when RetroArch exits anyway, so there is no cross-release case.
- **Battery saves (`.srm` / EEPROM):** unaffected, by design.
- **Runner:** a saved state file from an older build is refused with exit status 5 (`state rejected`).

## Options

| Option | Cost | Honesty | Verdict |
|---|---|---|---|
| **(a) Refuse older states, distinct version status** | none; already implemented | The state cannot reproduce behaviour 20 from behaviour-19 bytes, so refusal is the truthful answer | **Recommended** |
| (b) Migrate 18 → 19 by defaulting the new fields | a migration table, a test matrix, a release-note claim, and a second code path | Would imply an old state reproduces the new behaviour; it cannot, because behaviour 20 changes rendering and the PSG | Reject |
| (c) Accept both formats and gate behaviour-dependent fields | two load paths and a compatibility matrix | Same false claim as (b), plus permanent complexity | Reject |

## Recommendation

**Keep refusal (a).** It is the shipped rule, it is already tested (`core.state.round_trip`, the format-17 refusal
case), and it costs nothing. Add two sentences to the v0.19.0 release notes and the README: states saved before this
release are refused with a version error; battery saves are unaffected. No requirement change is needed; if the owner
approves, record it as one line in `docs/states.md` and a release-note line, not a new requirement.

**Avoiding a second bump in Phase 24.** Phase 24 plans "state format 20 only if the keyboard lands". Cart RAM is
host-owned (external allocator memory, not in the instance), so the RAM-window boards need no state change. Two
choices:

- Reserve a bounded, zero-filled device-state block in format 19 (say 64 bytes) so a later keyboard fills it without
  moving offsets; or
- Accept a deliberate second bump if and only if the keyboard lands.

Recommendation: **reserve the block**. It is a layout choice, not ceremony, and it keeps one user-visible break in
v3.1 instead of two. The plan for Phase 22 should decide the block's size and record it in `docs/states.md`; Phase 24
then either fills it or leaves it zero, and the format stays 19.

## What this does not establish

That a refused state was corrupt, or that migration is impossible in principle. It records that migration across a
behaviour revision would claim a fidelity the behaviour change breaks.
