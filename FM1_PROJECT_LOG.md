# FM-1 Live Generative Groovebox — canonical project journal

Last updated: 2026-12-29

## Canonical working line

- Repository: `glitch1981-cmyk/felucca`
- Active working branch: `restart/fm1-grids-marbles`
- Current branch HEAD before this scope update: `28863024f881ec800f5325499f6518a64b75fc96`
- Pull request #3 remains open and unmerged. Do not merge it without explicit permission.
- `main` must not be modified.
- This journal supersedes older project directions and branch assumptions.

## Product scope

Build a live generative groovebox on the existing Felucca / M-VAVE FM-1_900 platform at 44.1 kHz.

### Event generation and tracks

- Track 1: Mutable Instruments GRIDS generates drum triggers/events using its original map-based algorithm.
- Tracks 2 and 3: Mutable Instruments MARBLES generates two independent melodic voices using its original algorithms and models.
- Track 4: manual live-play instrument only; no automatic generator owns it.
- GRIDS and MARBLES generate events/notes only. They must not take ownership of sound synthesis, instrument parameters, presets, levels, effects, mixer controls or master volume.
- Use Felucca's shared transport, clock, BPM, Swing and Start/Stop. Do not create a second transport or apply Swing twice.
- Preserve live keyboard input, MIDI note input/output and per-track note ownership.

### Sound-engine preservation — hard invariant

Do not remove, replace, stub, simplify, reorder or disable any existing Felucca sound engine or its capabilities as part of sequencer cleanup.

Preserve:
- Every currently built sound engine and its DSP implementation, including all engine-specific synthesis modes, models, modulation, envelopes, filters and parameters.
- The engine table/index compatibility and preset browsing order.
- Factory presets, user sound presets, user banks and FM6 patch data.
- Sample/ADPCM/SLICE assets and their storage paths where enabled by the build configuration.
- Per-track engine selection, parameter editing, preset load/save, mixer, sends, FX, track levels and Master Volume.
- The existing four-track voice allocation and audio routing.

The sequencer/event-source layer must remain downstream of the engines' note interface (`trk_note_on` / `trk_note_off`). A change to event generation is not permission to change sound generation.

### Remove from the live product

The user has explicitly said old projects are not needed and approved dropping compatibility with old project/pattern formats. The target live UI/product should no longer expose or use:
- Native pattern playback and pattern banks.
- Step Sequencer editing/playback and pattern recording/overdub/step recording.
- Native ARP as an automatic note source.
- Song Chain / SONG sections.
- Count-in and recording-only flows.
- UI pages and actions whose sole purpose is STEP, PATTERNS, SONG, sequence recording or pattern storage.

Do not remove shared code merely because it is located in `seq.c` or `project.c`. Retain the shared transport/clock, keyboard, MIDI, note lifecycle, sound editing, FX, mixer, presets and all synthesis code.

### Storage distinction

- Legacy project slots/formats and embedded pattern/chain data do not need backward compatibility.
- User sound presets and user banks are required and must remain loadable/savable.
- FM6 user patches are part of the sound preset and must remain intact.
- Do not delete `project.c`, `upreset.c`, `storage.c`, or storage objects wholesale until sound-preset and patch dependencies are separated and tested.
- A new minimal live-state persistence format may be introduced if needed, but it must not overwrite or corrupt sound preset/user-bank storage.

## Dependency findings from HEAD 2886302

- `seq.c` is a mixed subsystem: it contains transport/clock, keyboard, MIDI note handling, native sequencer, ARP, recording, count-in and GRIDS/MARBLES scheduling. It cannot be deleted as a unit.
- `events_block()` owns transport mode changes, MIDI queue processing, keyboard input, generator processing and native sequencer/ARP ticks.
- `seq_start()` currently resets native sequencer state and also starts motion, Song Chain, slicer and performance timing. A dedicated live-transport start path must preserve only the shared/live functions needed by generators and other retained Felucca features.
- `seq_stop()` currently releases generators and native sequencer notes, cancels count-in, stops Song Chain and motion. Split common note/generator release from sequencer-only cleanup before removing chain/recording.
- `chain_start()` calls `chain_apply()`; `chain_apply()` can replace per-track LEN/DIV/SWING/QUANTIZE values. Song Chain must not mutate GRIDS/MARBLES timing or own their clock.
- `chain_tick()` may use a track's native `seq_pos` as its clock. Generator-owned tracks do not advance through `seq_tick()`, so Chain removal also removes this invalid dependency.
- `input_on()` currently branches into count-in, recording, ARP and direct note-on. Live mode must retain the direct note path on all four tracks and remove recording/ARP branches without breaking held-note/MIDI ownership.
- `input_off()` must continue to release direct notes and preserve MIDI note ownership semantics.
- `song.playing` is used as shared transport state by generators and other live features; do not delete it based on its old name.
- `project_restore_runtime()` restores engine IDs, every engine parameter, user-preset identity, per-track generator settings and FM6 patches. It must not be discarded until an equivalent sound/config restore path is proven.
- `upreset.c` stores the engine, sound parameters and FM6 patch alongside legacy pattern bytes. Sound loading (`up_load`) is separate from pattern loading (`up_pat_load`). Keep sound loading and bank storage; pattern payload may become unused only after layout and tests are safely revised.
- `engines.c` contains the Felucca engine table and engine memory allocation. It is explicitly out of scope for sequencer deletion. Preserve engine indices/order and all compile-time engine variants.
- `main.c` currently initializes native default patterns. Live mode should stop initializing or depending on those patterns after the event path has been removed; sound defaults and engine initialization remain.
- UI and graph files contain shared editor/preset/mixer/FX UI alongside STEP/PATTERNS/SONG pages. Remove only obsolete navigation and rendering paths after call-site review.

## Required staged implementation

1. **Baseline and preservation tests**
   - Recheck current branch HEAD and CI.
   - Inventory all engine IDs, enabled build variants, preset/user-bank storage and FM6 patch paths.
   - Add/extend tests proving sound-engine tables, sound parameter load/save, user banks and FM6 patches remain unchanged through live-mode changes.
2. **Separate live transport**
   - Isolate shared Start/Stop, internal/external clock, BPM, Swing, MIDI clock, click/metronome and generator reset/release from pattern/chain start/stop.
   - Verify GRIDS/MARBLES timing and external-clock-loss behavior.
3. **Remove native event sources**
   - Remove pattern playback/recording, count-in, ARP and Song Chain from runtime while preserving manual notes, MIDI, engine editing and generator note ownership.
   - Ensure Track 4 always supports manual live-play.
4. **Remove obsolete UI and storage**
   - Remove STEP/PATTERNS/SONG/REC UI and old project-format compatibility only after the runtime no longer references them.
   - Keep sound presets, user banks, FM6 patches, current sound settings, mixer and FX persistence.
5. **Validation**
   - Run targeted host tests, complete `tests/run_tests.sh`, generator tests, target DSP-budget checks, firmware build and FWSC packaging.
   - Review RAM/Flash/DSP reports. Do not optimize original GRIDS/MARBLES algorithms or sound engines to make room.
   - Do not claim physical-device validation until the user installs and tests the FWSC on FM-1.

## Current verified GitHub state (checked 2026-12-29)

- Branch HEAD before this journal update: `28863024f881ec800f5325499f6518a64b75fc96`.
- PR #3: open, unmerged, base `main`, head `restart/fm1-grids-marbles`.
- Latest Actions run observed for that HEAD: validation run #257, conclusion `success`.
- This CI result is not proof of physical-device operation.
- The prior build run #266 had a DSP-budget violation; do not treat it as a successful release build.
- No firmware in this checkpoint is confirmed device-tested.

## Working rules

- Work only on `restart/fm1-grids-marbles`.
- Never update `main` or merge PR #3 without explicit user approval.
- Recheck live branch HEAD before each write; use the current file SHA for updates.
- Make small, reviewable commits. Run relevant tests after each functional stage.
- Update this journal whenever scope, code structure, verified tests, build status or blockers change.

## Sound-engine inventory checked at HEAD dd0cf04

The canonical engine table in `firmware/src/engines.c` currently contains these stable indices (append-only; never reorder):

- 0 ANALOG
- 1 reserved for retired DIGITAL in default builds (DIGITAL is compiled only with `FELUCCA_FM4=1`; legacy sounds convert to FM6)
- 2 PHASE
- 3 LOFI
- 4 SAMPLE
- 5 FORMANT / VOICE
- 6 TRIO
- 7 WHEEL
- 8 GRAIN
- 9 PHYS
- 10 DRUM
- 11 NOISE
- 12 FM6
- 13 SLICE when `FELUCCA_SLICE` is enabled
- 14 ADPCM when `FELUCCA_ADPCM` is enabled

All engine source files are included through `engines.c`; `voice.c` owns common voice allocation and engine switching. Engine IDs are persisted in presets/projects/editor protocol and are append-only. Never renumber or compact them during live-mode cleanup.

Existing regression coverage in `tests/run_tests.sh` includes:
- Golden sound renders for every enabled engine and preset, plus 4-track mix/FX paths.
- Engine-memory switching and A→B→A transitions.
- FM6 algorithms, operator envelopes, patches, pack/unpack, SysEx and user patch paths.
- NOISE, PHYS, SAMPLE/ADPCM, DRUM and other individual engine regressions.
- User preset bank round-trip and FM6 patch preservation.
These suites are mandatory preservation gates before and after each sequencer/runtime change.

## Live-mode implementation status

- Scope/invariants committed in `dd0cf043279973b1863c95455148a689581ce8aa`.
- Validation workflow run `52394908428` (PR checks, head `dd0cf04`) started; GRIDS, MARBLES and web-editor jobs reported success in the latest poll, compiler-rt was still running. Do not mark the full workflow complete until all jobs finish.
- No runtime source files have yet been changed for live-mode removal. This is deliberate: current transport start/stop still calls Song Chain, motion automation and native sequencer setup; the same `events_block()` also ticks native sequencing, ARP, count-in and step audition. Removing only some calls would leave inconsistent or hanging-note behavior.
- The next source change must separate the live transport lifecycle from sequencer-only state, then remove the native event producers as one tested runtime change. Keep keyboard/MIDI note ownership and engine-block switching in the event loop.

