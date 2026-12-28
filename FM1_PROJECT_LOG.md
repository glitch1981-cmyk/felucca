# FM-1 GRIDS + MARBLES — canonical project journal

Last updated: 2026-12-28

## Canonical working line

- Repository: `glitch1981-cmyk/felucca`
- Active working branch: `restart/fm1-grids-marbles`
- Current implementation/build checkpoint: `5e7a31d6cf1b3b30f366d05fce6f74a5d539b3e9` (latest CI workflow fixes follow this checkpoint).
- The repository `main` branch is not the working branch and must not be changed without the user's explicit instruction.
- This journal is the single current reference for scope, decisions, and verified status. Do not resume superseded branches or architectures.

## Product scope and architecture

The firmware is Felucca with exactly two independent Mutable Instruments generators:

1. **GRIDS**
   - Takes over audio/event generation for Felucca track 1 only.
   - When enabled, disables Felucca's native sequencer for track 1.
   - Uses the original Mutable Instruments map-based Grids algorithm.
   - Retains the original rhythm maps, X/Y map interpolation, BD/SD/HH channels, per-channel density, randomness, accents, internal timing and swing behavior, subject to the FM-1 implementation constraints.
   - The additional Euclidean mode is intentionally excluded; it is not part of the original Grids behavior being targeted.

2. **MARBLES**
   - Takes over event/note generation for Felucca tracks 2 and 3.
   - When enabled, disables Felucca's native sequencers for tracks 2 and 3.
   - Retains the original Mutable Instruments Marbles algorithms and models as closely as the FM-1 platform permits.

Both generators have their own configuration pages using only Felucca's existing UI capabilities.

All other Felucca functionality remains available, including instrument sound engines, preset selection, sound-parameter editing, mixer, track levels, effects, master volume and other native features. The generators control generated events/notes/triggers; they must not lock or replace sound editing and mixing.

Target sample rate: 44.1 kHz.

## Explicit exclusions and constraints

- No PEAKS, TIDES, RINGS, Plaits, Noise engine, XOX/909/808/303 architecture, separate pattern banks, or global step sequencer.
- No additional Euclidean generator in GRIDS.
- Do not reduce or simplify the original GRIDS or MARBLES algorithms to fit Flash.
- Flash/XIP size optimization is postponed until a complete build exists and the user explicitly reviews the measured size and options.
- Do not claim a firmware is device-tested until the user installs and tests it on physical FM-1 hardware.
- Do not modify `main` without explicit permission.

## Verified work

### GRIDS
- Host tests compile and pass in GitHub Actions on commit `688e21444f100e167b2a7cc0af4e231855ee63b2`.
- The test suite exercises map-based generation, the three drum channels, density behavior, transport/phase handling, live density changes, trigger pulse behavior, swing/timing and related generator timing checks.
- The separate GRIDS host-test step was added to the FM-1 build workflow so it runs before firmware linking.
- The Euclidean lookup table `lut_res_euclidean`, its mode handling, and associated state/configuration were removed. The original map resources and map-based path were retained.
- Source review found no remaining references to the removed Euclidean mode or lookup table.

### MARBLES
- Host integration test compiles and passes on commit `688e21444f100e167b2a7cc0af4e231855ee63b2`.
- Verified host coverage includes deterministic behavior, 32 kHz and 44.1 kHz processing, X/Y range controls, Y divider, six original factory scales, stock T models, and high-tempo gate-rate constraints.
- The timing cap calculation was corrected to include 24 PPQN pulses per quarter note. The timing tests now pass across the checked model/range/BPM matrix.

## Current build status

Latest checked GitHub Actions build run: `52264680946`  
Latest checked validation run: `52264689305`  
Both runs are on commit `688e21444f100e167b2a7cc0af4e231855ee63b2`.

- GRIDS host tests: passed.
- MARBLES host integration tests: passed.
- Generator timing tests: passed.
- FM-1 toolchain and pinned SDK setup: passed.
- FM-1 firmware/FWSC build: **passed** on `5e7a31d6cf1b3b30f366d05fce6f74a5d539b3e9`.
- Added the signed conversion helper `__floatsisf` and a host test covering signed edge cases plus 200,000 randomized signed/unsigned conversion pairs; the conversion test passed.
- Build produced `build/felucca.fwsc` for identity `FM-1_900`, size **612,216 bytes**; application image **577,788 bytes**.
- Memory report: RAM `.data + .bss` **64,068 / 73,728 bytes**; pool **337,580 / 368,640 bytes**; image/XIP and RAM checks passed. This build no longer reports the earlier 544-byte XIP overflow.
- Artifact uploaded by build run `52265536652` as `fm1-fwsc-5e7a31d6cf1b3b30f366d05fce6f74a5d539b3e9` (artifact ID `18038735572`, retention through 2027-01-11).
- Full host regression did not execute because the workflow invoked `tests/run_tests.sh` directly and the file lacks executable permission (`Permission denied`, exit 126). This is a CI invocation issue, not a firmware compile/link error.
- Both build and validation workflows now invoke the regression script through `bash`; validation workflow is also configured to run on pushes to the active working branch. A fresh full run is required to verify the regression suite and produce a final passing CI result.
- The package is a CI build artifact, not yet device-tested. Do not call it a verified device-ready release until physical FM-1 installation and testing.

## Next actions

1. Rerun the full workflow after the CI invocation fix and confirm `tests/run_tests.sh` completes through `bash`.
2. Inspect the full regression results and ensure the FWSC artifact is attached to the successful run.
3. Keep the measured Flash/RAM report recorded; do not optimize or remove generator features unless the user later approves.
4. After CI passes, prepare the FWSC for physical FM-1 installation and user testing.

## Working rule

Before making further changes, read this journal and inspect the current branch HEAD and latest Actions results. Update this journal whenever scope, verified tests, build status, or the next blocking issue changes.
