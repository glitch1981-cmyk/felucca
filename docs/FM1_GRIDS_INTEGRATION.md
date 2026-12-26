# FM-1 Grids integration

Status: HISTORICAL IMPLEMENTATION NOTES — not the current target architecture. The transport-coupled, DRUM-track-only routing described below is superseded by `docs/GENERATOR_MODULES_FM1.md` (2026-12-26). Preserve the original Grids algorithm/resource core, but refactor Felucca scheduling, ownership, UI and routing to match the independent generator-module design. Host regression, target build, memory/CPU checks and physical FM-1 verification remain pending.

Base:
- Felucca 1.8.6, commit `b8e9fde1197b7491d96a0f1cd992a5b0729f3ff4`.
- Work only on `feature/fm1-grids-integration`; do not change `main`.
- Original Mutable Instruments eurorack Grids source audited at `f4cfa7697095a28d292bff758beb51deb49b5a86`.

## Agreed behavior

Grids is an independent rhythm generator with explicit ON/OFF control. It uses Felucca's transport and existing DRUM Engine voices; it does not write generated events into the user's STEP pattern.

| Grids output | Felucca DRUM lane | GM note |
|---|---|---:|
| BD | Kick | 36 |
| SD | Snare | 38 |
| HH | Closed Hat | 42 |

- There is one global Grids module, assigned to exactly one DRUM track at a time. Turning K4 ON while a DRUM track is selected assigns the module to that track; turning it OFF returns that track's three Gridded lanes to STEP.
- While ON, Grids owns only Kick, Snare and Closed Hat on its assigned track. STEP cannot double-trigger those lanes there; Clap, Open Hat, Tom, Rim and Bell remain on STEP.
- Every other track is unaffected and continues its own normal engine and STEP behavior. While ON, the Grids pages follow the assigned track. To move the module, select its current track and turn it OFF, select the new DRUM track, then turn it ON.
- Grids uses Felucca's existing DRUM Engine sounds, voice routing, mixer, effects, lane levels, and master output. Grids does not generate audio.
- Grids follows Felucca's global tempo / transport. No separate Grids tempo parameter or Tempo knob.
- Use Felucca's native swing for the currently assigned track (track swing plus global swing). Do not apply Grids' own swing as well; avoid double swing.
- Keep original Grids rhythm generation, including its DRUMS map, Euclidean mode, X/Y interpolation, Chaos/randomness, density controls, accent behavior, and LFSR/update order.
- Grids follows the transport clock continuously, but generates audible hits only while ON. OFF restores normal STEP playback for all eight lanes.
- The ARP page family exposes Grids pages on every selected DRUM track. Existing ARP and ARP 2 pages remain unchanged.
- Physical Tap/Reset, analog clock/reset inputs, AVR timers/ADC/LED hardware, and Grids EEPROM handling are not part of the FM-1 port.

## Control surface

Original Grids has seven main knobs: X, Y, Randomness, BD density, SD density, HH density, and Tempo. Tempo is omitted because Felucca owns the clock. The six original controls are exposed over two pages in the ARP family: BD density, SD density, HH density, and X; then Y, CHAOS, MODE, and K4 ON/OFF. X/Y/CHAOS/densities retain the original 0..255 range. MODE selects the original DRUMS or Euclidean algorithm; in Euclidean mode X/Y/CHAOS become the three independent sequence lengths through Grids' original settings union. The pages appear whenever the selected track uses the DRUM engine; K4 ON assigns the single module to that selected track. No additional independent Random control is introduced.

## Integration constraints

- Port the algorithmic core to C for Felucca's single-C-translation-unit build; do not copy the AVR hardware wrapper wholesale.
- Keep original Grids lookup tables in Flash/const storage.
- Drive Grids from Felucca's sample-clock/transport and master BPM. Preserve Grids' 24-PPQN clock, three clock pulses per step, eight 32nd-note steps per quarter note, and 32-step pattern semantics.
- Apply Felucca's native swing from the assigned track to Grids event timing exactly once. Confirm the mapping from Felucca's step swing to Grids' 32nd-note grid in timing tests before treating it as complete.
- Trigger the Felucca Kick/Snare/Closed Hat lanes through the existing DRUM Engine note path and translate Grids accents to hit velocity.
- Filter only the three Grids-owned lanes from the ordinary STEP trigger path of the assigned track; do not disable its other five lanes or any other track.
- Keep project data backward-compatible. Grids settings and its assigned track are global module state, not shared P_* track parameters. FUNA stores a nine-byte payload in otherwise unused high bits of the FM6 patch byte area, after the 64 high bits already used for User Bank metadata. Marker A7 (seven values) and A8 (eight values) migrate to the former fixed Track 4 assignment; marker A9 stores explicit ON/OFF and assigned track. Projects without a Grids marker default OFF. Older firmware masks patch bytes to 7 bits and ignores this payload. The FUNA size and offsets remain unchanged.
- Preserve upstream Grids attribution and GPL license notices.

## Audited Felucca hook points

- `events_block(n)` in `seq.c` owns transport transitions and computes `seq_n`. In external MIDI Clock mode it advances from the clock receiver; Grids must consume this same transport sample advance, not raw audio-block `n`, so it stops and follows external clock consistently.
- `seq_tick()` currently advances each ordinary track pattern. Grids should have its own phase/step state advanced alongside this loop while `song.playing`; it must not be implemented by writing generated hits into the user's stored `step[]` pattern.
- `seq_step()` in `seq.c` assembles the eight DRUM lane notes from `step_t.hit`. The three Grids-owned lanes must be filtered only for track index 3 when its requested engine is DRUM. The other five lane bits must pass through unchanged, including their normal accents, probability, ratchets, and recording behavior.
- The existing lane trigger path calls `trk_note_on()` with `DRUM_LANE_NOTE[]`; Grids should use that same path for Kick/Snare/Closed Hat so Felucca's mute, engine, voice, and sound processing remain authoritative.
- Felucca native swing is `track_swing(assigned_track)` = that track's `P_SSWING` + global `G_SWING`, clamped to 0..100. `swing_step_len()` applies alternating long/short step lengths. The Grids scheduler must translate this to its 32-step 32nd-note timing once, and tests must verify both internal and external clock. Grids' own swing option stays disabled.
- The ARP family contains ARP, ARP 2, GRIDS, and GRIDS 2. GRIDS exposes BD, SD, HH, and X; GRIDS 2 exposes Y, CHAOS, MODE, and K4 ON/OFF. Grids uses dedicated parameter descriptors and a direct knob-edit path backed by `grids_param[]`; it does not allocate shared `P_*` parameters. `page_visible()` exposes both Grids pages on any selected track using the DRUM engine.
- `page_visible()` in `ui.c` exposes Grids on any selected track with the DRUM engine, without hiding ARP / ARP 2 elsewhere.


## Build portability and autosave

The Grids core clears its state with a small local byte loop instead of including
`string.h`: the FM-1 pi32v2 compiler environment does not provide that standard
library header. The autosave signature includes all nine `grids_param` values,
and `tests/project_test.c` checks that changing each value, including ON/OFF, changes the signature and restoring it restores the original signature.

## Verification required

1. Host tests against the original Grids algorithm for node interpolation, density thresholds, accents, LFSR sequence/update order, 32-step phase, and Euclidean mode.
2. Tests that any assigned DRUM track receives Grids BD/SD/HH, filters only those three lanes from its STEP playback, and leaves other tracks and five lanes untouched.
3. Internal BPM, external MIDI Clock, transport start/stop, and Felucca native swing timing tests.
4. FM-1 target build, RAM/Flash map, and ISR CPU-budget measurements.
5. Physical FM-1 test for control mapping, timing, lane routing, and saved project behavior.

The first implementation slice contains the standalone C algorithm core and the original 25-node / Euclidean lookup resources. The integration advances Grids from `events_block()` using Felucca's transport phase: external MIDI Clock phase units are consumed directly, while the internal sample clock is converted with a fractional carry rescaled when BPM changes. Grids step duration is 3000 units; Felucca the assigned track's plus global swing is applied once by alternating the three-pulse step intervals. On the assigned DRUM track, Grids triggers Kick/Snare/Closed Hat through `trk_note_on()`, and ordinary playback filters those three lanes (including explicit GM lane notes) while leaving Clap/Open Hat/Tom/Rim/Bell intact. The two Grids pages are part of FAM_ARP and use dedicated project parameters rather than P_* values; the UI applies edits directly to the Grids settings. FUNA project capture/restore and serialization carry nine settings, including the assigned track, in unused FM6 patch high bits with versioned markers; older projects load defaults and the serialized object size remains 3840 bytes. `tests/grids_test.c`, `tests/ui_test.c`, and `tests/project_test.c` cover algorithm/clock/routing, page visibility/editing, and project round trips/defaults. These tests have not yet been executed; no FM-1 target build, memory/CPU budget check, or physical-device test has been performed.

## First implementation slice

Files added:
- `firmware/src/grids.h`: C state/settings API.
- `firmware/src/grids.c`: original Grids pattern-generation logic in C, including exact LFSR polynomial/seed, update order, 5×5 node-map interpolation, density thresholds, accent bits, 32-step / 24-PPQN phase (three clock pulses per 32nd-note step; eight steps per quarter note), Euclidean mode, and the original mode-dependent settings union (X/Y/Randomness become the three Euclidean lengths).
- `firmware/src/grids_resources.c`: original 25 × 96-byte node maps and 1024-entry Euclidean lookup table, kept as const data.
- `tests/grids_test.c`: deterministic checks for the node-map corner, RNG sequence, PPQN step advance, Euclidean LUT and maximum table index.
- `tests/run_tests.sh`: invokes the new host test.\n- `firmware/src/params.c`, `ui.c`, `ui_input.c`, `ui_graph.c`: the two Grids pages, track/engine visibility, parameter cards, direct settings edits, and K4 ON/OFF.\n- `firmware/src/core.h`, `seq.c`: the nine UI/project settings and single-track runtime routing.\n- `firmware/src/project.c`: backward-compatible FUNA metadata, including target-track assignment, in unused FM6 patch high bits.\n- `tests/ui_test.c`, `tests/project_test.c`: UI and project persistence regression checks.

The AVR hardware wrapper, ADC, EEPROM, timer ISR, shift register and physical I/O are deliberately not ported. Grids' own swing is not included in the C core's event scheduler; Felucca's native swing will be applied once by the Felucca-side scheduler.

### Host-test alignment

- The live-recording regression checks the Clap note independently. Kick, Snare and Closed Hat are Grids-owned only on the assigned DRUM track while the transport plays, so they are not expected to be retriggered by that track's ordinary STEP; Clap remains on the ordinary sequence.
- The autosave signature implementation is shared with the `PROJ_HOST` project-format test build, so the Grids-parameter signature regression exercises the same function used by firmware.
