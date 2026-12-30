# Branches: what there is, and how to use them

Written 30 December 2026. It covers Penfield and the Kipple libraries.

## The short version

- **develop** is where everything is. Every recent branch is already merged into it.
- **main** is far behind: Penfield's main is from August 2026, 176 commits behind develop.
- Of Penfield's 73 branches, 57 are fully merged. The other 16 are old experiments.
- Nothing needs merging. The rest is tidying.

## How to work from here

- **develop:** the everyday branch. It should always build, and GitHub builds the desktop sim
  and the browser version on each push. The browser page is published from develop.
- **feat/…, fix/…:** one per piece of work, branched from develop. GitHub builds them too.
  Merge into develop once it's tried on the hardware, then delete the branch.
- **release/vX.Y.Z:** branched from develop when it's time for a release. Only fixes go on it.
  Once it's tested on the hardware, fast-forward main to it and tag it `vX.Y.Z`.
- **main:** the last release. Nothing is committed to it directly.
- **The libraries** work the same way. When Penfield makes a release, merge each library's
  develop into its main and tag it, so a release builds from fixed library versions.

## Penfield

**Release v0.9.0.** `release/v0.9.0` was cut on 25 December. Develop has 34 more commits since
(Acid, legato, session work, the browser build). Two ways to go:

- release 0.9.0 as it is (tested on the hardware), and the newer work goes into 0.10;
- or start a new release branch from develop, and test that.

**You:** Which one: v0.9.0 as it is, or a new release branch from develop?

**Fully merged: safe to delete.** Everything on these is already in develop.

- Recent: feat/web, feat/kipple-replicant, feat/legato, feat/acid, tidy/public-release,
  merge/desktop-sim-into-session-v1, docs/web-plan, session-v1, feat/desktop-sim,
  feat/support_apc40mkii, feat/per_connection_policies, fix/usb-crashes,
  fix/debug_uclock_shuffle, refactor/use-saveloadlib, beatstep-v8-sounding-step,
  beatstep-v9-rotate-window, beatstep-v10-phase-lock, beatstep-parameters.
- Older (2022 to 2026): debug_displayer, imp/hashmaps-for-lookups,
  feature-bankinterface-extension, feature-bankinterface-extension-v2-cv-clock-improvement,
  uclock-develop-multi-shuffle, feature-track-shuffle-for-real, rework_scales,
  feature_progressions and its four offshoots, refactor_polyphonic, taptempo,
  feature-cv-output, add_euclidian, new_keyb_controller, refactor_gates, chord_plyaer_refactor,
  attempt_fix_apcmini_clear, try_fix_startup_crash, midimusi_4mv, uclock-again,
  global_quantisation_lambdas, improve_octave_limiting, pcb_version, pcb_ili9341_t3n,
  pcb_ili9341_bodmer_plus, bodmer_ili9341_nonworking, improve_midi_matrix_ui,
  cv_output_mcp23s17, cv_output_refactor, librify, saveable_parameter_class,
  teensy_with_timer_again, uclock.

Keep release/v0.9.0 until it's released.

**Old experiments: not merged.** Their own commit messages call most of them WIP, untested or
not working. None should be merged as they are.

- Screens: feat/st7899 (ST7789, untested), test/bodmer (TFT_eSPI, slow).
- Clips and the file manager (2022 to 2024): clips, saveable_with_clips,
  saveable_with_clips_with_file_manager, file_manager, file_manager_merge. The session clips
  in develop replaced these.
- Shuffle (2025): feature-track-shuffle, feature-track-shuffle-for-real-single. Develop has
  multi-track shuffle.
- CV clock: feature-bankinterface-extension-cv-clock-improvement.
- Others: add_euclidian_cutdown, global_quantisation (a merge only), looper_save_as_midi,
  beatstep_pattern_rotator, estimate_external_bpm, arduino_version.

**tidy/public-release:** the clean-up for going public. It's all in develop, which has moved
on 60 commits since, so it doesn't need bringing up to date: the public release is develop
going to main. It's in the list above, and can go once that's done.

**gh-pages:** the published browser page, written by GitHub. Develop's page is at the top; each
feature branch's is under `b/<branch>/`, e.g. `b/feat-browser-defaults/`. Leave it alone.

**You:** Shall I delete the fully merged branches, and turn the old experiments into tags
(`archive/<name>`, so nothing is lost) before deleting those branches too?

## The libraries

Each library is the same as Penfield: develop has everything, and main is 11 to 31 commits
behind it. The other branches are merged, or old experiments, or merge commits only.

The `tidy/public-release` branches are all merged into develop, which is ahead of each:
seqlib by 10, midihelpers by 8, saveloadlib by 8, parameters by 6, mymenu by 4, foundling by 0.
They don't need updating. Releasing means merging each library's develop into main and tagging
it; after that the tidy branches can go.

| Library | main behind develop | Branches | Not merged |
|---|---|---|---|
| foundling | 3 | 4 | none |
| midihelpers | 14 | 25 | 3 experiments: taptempo_sync, taptempo_sync_2, feature-cv-clock-improvement |
| mymenu | 13 | 21 | 1 experiment: debug/ili9341_buffer |
| parameters | 12 | 29 | 4 old experiments, 1 or 2 commits each |
| saveloadlib | 11 | 4 | none |
| seqlib | 31 | 22 | 1 experiment: experiment/singleton_choke_groups |

The same tidy-up would work for them: delete the merged branches, and tag the experiments.

## Kipple repos

- **Kipple-examples:** develop and main are the same. feat/web is merged and can go.
- **kipple-replicant:** main only. That's fine while only these projects use it.
