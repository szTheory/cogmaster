# Decision memo: a libfuturo adapter

**Status:** decided 2026-12-10 — defer to after v3.1. No spike and no prototype in this milestone; revisit when
libfuturo's PR #1 merges and it tags a release, then build the real adapter in the libfuturo repo at a public
cogmaster pin. Written 2026-12-10 on owner-supplied cross-project advice (follow-up check). No work is authorised by
this memo and nothing here reopens the approved v3.1 scope.

## The premise, re-checked (rule 12, `gh api` only)

| Fact | Evidence (2026-12-10) |
|---|---|
| Public repo, Apache-2.0, no tags | `gh api repos/szTheory/libfuturo` |
| `main` is synthetic-only: 4,026-byte header, no `lf_load`, no snapshots, `LF_TIME_SYNTHETIC_STEP`, GRAY8 | `main` at `fa1908a` (2026-11-01); header via the contents API |
| The real-core API exists but is **unmerged**: `lf_load`, snapshots, `LF_TIME_FRAME`, RGB24/INDEX8, S16 | `automation/phase3-browser-host` at `51a639c` (2026-11-10), header 15,401 B, in **open PR #1** (clean, 144 files); `automation/phase10-linux-player` at `694ccf8` (2026-12-06), header 16,264 B, no PR |
| Adapters live in libfuturo, not in the cores | `src/nesturbator_adapter.c` (1,110 lines), `muhtari_adapter.c` (1,357), `gabbaboy_adapter.c` (1,873) on the phase10 branch; FetchContent clones a core at a pinned public commit and rejects local overrides |
| Profiles are compiled in; the conformance test hard-codes the registered cores | phase10 tree; no plugin ABI |

So the earlier premise still holds, with one correction: it is not only a stray branch. The API is in an open pull
request, which is the merge to watch.

## What a cogmaster adapter needs

Every call exists in `include/cogmaster.h` already: create/destroy (`:270-271`), load (`:272`), run_frame (`:273`),
get_frame (`:274`, RGB444 16-bit), get_audio (`:275`), set_input (`:269`), state (`:285-290`), battery (`:281-282`),
info (`:277`). A basic adapter is **zero core changes**: expand RGB444 to RGB24 and pack a profile mask. The gaps are
adapter-side or libfuturo-side.

**libfuturo-side blockers**

- One `uint32` button mask sampled at advance start cannot express the Sports Pad, Paddle or Light Phaser axes.
- A fixed profile geometry does not fit the Master System's runtime 192/224/240 height; it needs composition into
  256×240.
- One content span means fast boot only, so no BIOS-plus-ROM media.
- A fixed audio rate and one content span limit what the core can expose.
- No observation channel, a compiled-in dispatcher and a conformance test that hard-codes cores mean a new core needs
  a libfuturo change and a push.

**cogmaster-side blockers**

- None for a basic adapter.
- An adapter hosted *here* would be a fourth deliverable, forbidden by rule 2 unless the owner amends it, and it
  would still not qualify because libfuturo's dispatcher is closed.
- API 16 and state format 19 land in Phase 22 (and possibly API 17 / state 20 in Phase 24), so an adapter written
  now absorbs two re-pins.

## Options

| Option | Cost (agent time) | Churn to absorb | What it teaches libfuturo |
|---|---|---|---|
| **(a) Thin prototype before Phase 22** | ~2–3 days, in a scratchpad or a libfuturo branch; needs a public cogmaster pin | API 15 now, then API 16 / state 19 after Phase 22 | The input, geometry, audio-rate and content-span gaps, early |
| **(b) Read-only spike alongside Phase 21** | ~1 day, no deliverable, no dependency; a public pin and a generated fixture | API 15 only; a throwaway | The same gap list, without touching the repo or the roadmap |
| **(c) After v3.1** | ~2–3 days once libfuturo merges PR #1 | API 16 / state 19 (and 17/20 if Phase 24 adds them), once | A stable target and a released libfuturo |
| **(d) After Phase 22 only** | ~2–3 days | API 16 / state 19, but not Phase 24's possible API 17 / state 20 | Mid-way; still before the later churn |

## Recommendation

**Do (b) now, then (c) once libfuturo merges PR #1 and tags a release.** The spike is cheap, produces a concrete gap
list for libfuturo, needs no dependency, touches no deliverable and absorbs only API 15. The real adapter belongs in
the libfuturo repository at a public cogmaster pin, after v3.1, so it absorbs the v3.1 surface once.

**What would change it**

- PR #1 merges and libfuturo tags a release: move straight to (c) with a concrete pin.
- The owner amends rule 2 to allow a cogmaster-hosted adapter: (a) becomes viable, but the closed dispatcher still
  blocks qualification.
- A named consumer asks for libfuturo compatibility before v3.1 ships: re-rank (a) above (b).

**What this does not establish:** that libfuturo qualification proves a game plays; it is a compatibility claim of its
own. No libfuturo source is copied and no dependency is added by the spike.
