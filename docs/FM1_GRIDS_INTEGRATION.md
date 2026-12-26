# FM-1 Grids integration

Status: design locked; original Grids algorithm core and deterministic host regression checks added. Sequencer routing, clock/swing integration, UI, and project persistence are still pending.

Base:
- Felucca 1.8.6, commit `b8e9fde1197b7491d96a0f1cd992a5b0729f3ff4`.
- Work only on `feature/fm1-grids-integration`; do not change `main`.
- Original Mutable Instruments eurorack Grids source audited at `f4cfa7697095a28d292bff758beb51deb49b5a86`.

## Agreed behavior

Grids is the permanent rhythm generator for three Felucca DRUM Engine lanes while the transport is running. It is not a user-selectable overlay or an additional sequencer.

| Grids output | Felucca DRUM lane | GM note |
|---|---|---:|
| BD | Kick | 36 |
| SD | Snare | 38 |
| HH | Closed Hat | 42 |

- Grids owns these three lanes. The ordinary track-4 step sequencer must not trigger Kick, Snare, or Closed Hat while Grids is running; this prevents double hits.
- Felucca's ordinary track-4 sequencer remains active for the other five DRUM lanes: Clap, Open Hat, Tom, Rim, and Bell.
- Grids uses Felucca's existing DRUM Engine sounds, voice routing, mixer, effects, lane levels, and master output. Grids does not generate audio.
- Grids follows Felucca's global tempo / transport. No separate Grids tempo parameter or Tempo knob.
- Use Felucca's native swing for track 4 (track swing plus global swing). Do not apply Grids' own swing as well; avoid double swing.
- Keep original Grids rhythm generation, including its DRUMS map, Euclidean mode, X/Y interpolation, Chaos/randomness, density controls, accent behavior, and LFSR/update order.
- Grids runs automatically with the sequencer; no separate on/off mode is required.
- The ARP page family on track 4 gets a Grids page. Existing ARP and ARP 2 pages remain unchanged.
- Physical Tap/Reset, analog clock/reset inputs, AVR timers/ADC/LED hardware, and Grids EEPROM handling are not part of the FM-1 port.

## Control surface

Original Grids has seven main knobs: X, Y, Randomness, BD density, SD density, HH density, and Tempo. Tempo is omitted because Felucca owns the clock. The remaining six controls are exposed on the FM-1 Grids page(s), retaining the original parameter meanings and ranges. The original DRUMS/Euclidean output mode remains accessible as a setting. No additional independent Random control is introduced.

## Integration constraints

- Port the algorithmic core to C for Felucca's single-C-translation-unit build; do not copy the AVR hardware wrapper wholesale.
- Keep original Grids lookup tables in Flash/const storage.
- Drive Grids from Felucca's sample-clock/transport and master BPM. Preserve Grids' 24-PPQN clock, three clock pulses per step, eight 32nd-note steps per quarter note, and 32-step pattern semantics.
- Apply Felucca's native track-4 swing to Grids event timing exactly once. Confirm the mapping from Felucca's step swing to Grids' 32nd-note grid in timing tests before treating it as complete.
- Trigger the Felucca Kick/Snare/Closed Hat lanes through the existing DRUM Engine note path and translate Grids accents to hit velocity.
- Filter only the three Grids-owned lanes from the ordinary track-4 step trigger path; do not disable the rest of track 4.
- Keep project data backward-compatible. Do not add Grids settings to the shared track parameter list without a verified project-format plan; use a dedicated project-state extension if persistence is needed.
- Preserve upstream Grids attribution and GPL license notices.

## Audited Felucca hook points

- `events_block(n)` in `seq.c` owns transport transitions and computes `seq_n`. In external MIDI Clock mode it advances from the clock receiver; Grids must consume this same transport sample advance, not raw audio-block `n`, so it stops and follows external clock consistently.
- `seq_tick()` currently advances each ordinary track pattern. Grids should have its own phase/step state advanced alongside this loop while `song.playing`; it must not be implemented by writing generated hits into the user's stored `step[]` pattern.
- `seq_step()` in `seq.c` assembles the eight DRUM lane notes from `step_t.hit`. The three Grids-owned lanes must be filtered only for track index 3 when its requested engine is DRUM. The other five lane bits must pass through unchanged, including their normal accents, probability, ratchets, and recording behavior.
- The existing lane trigger path calls `trk_note_on()` with `DRUM_LANE_NOTE[]`; Grids should use that same path for Kick/Snare/Closed Hat so Felucca's mute, engine, voice, and sound processing remain authoritative.
- Felucca native swing is `track_swing(track4)` = track `P_SSWING` + global `G_SWING`, clamped to 0..100. `swing_step_len()` applies alternating long/short step lengths. The Grids scheduler must translate this to its 32-step 32nd-note timing once, and tests must verify both internal and external clock. Grids' own swing option stays disabled.
- The current ARP family contains ARP and ARP 2 in `params.c`. A Grids page needs a custom graph and custom knob edit path; it must not allocate seven new shared `P_*` parameters.
- `page_visible()` in `ui.c` can restrict Grids to selected track 4 with DRUM engine, without hiding ARP / ARP 2 elsewhere.


## Verification required

1. Host tests against the original Grids algorithm for node interpolation, density thresholds, accents, LFSR sequence/update order, 32-step phase, and Euclidean mode.
2. Tests that track 4's STEP pattern can still trigger Clap/Open Hat/Tom/Rim/Bell while never double-triggering Kick/Snare/Closed Hat.
3. Internal BPM, external MIDI Clock, transport start/stop, and Felucca native swing timing tests.
4. FM-1 target build, RAM/Flash map, and ISR CPU-budget measurements.
5. Physical FM-1 test for control mapping, timing, lane routing, and saved project behavior.

The first implementation slice contains the standalone C algorithm core and the original 25-node / Euclidean lookup resources. The current integration now advances Grids from `events_block()` using Felucca's transport phase: external MIDI Clock phase units are consumed directly, while the internal sample clock is converted with a fractional carry that is rescaled when BPM changes. Grids step duration is 3000 units (eight steps per quarter); Felucca track-4 plus global swing is applied once by alternating the three-pulse step intervals. On track 4 with the DRUM engine, Grids triggers Kick/Snare/Closed Hat through `trk_note_on()`, and ordinary track-4 playback filters those three lanes (including explicit GM lane notes) while leaving Clap/Open Hat/Tom/Rim/Bell intact. `tests/hostsim.c` now compiles the Grids core, and `tests/grids_test.c` covers 24-PPQN phase, internal-clock fractional conversion and tempo changes, native swing, accent semantics, and lane ownership. The tests have not yet been executed; no FM-1 target build, memory/CPU budget check, or physical-device test has been performed. UI controls and project persistence remain pending.

## First implementation slice

Files added:
- `firmware/src/grids.h`: C state/settings API.
- `firmware/src/grids.c`: original Grids pattern-generation logic in C, including exact LFSR polynomial/seed, update order, 5×5 node-map interpolation, density thresholds, accent bits, 32-step / 24-PPQN phase (three clock pulses per 32nd-note step; eight steps per quarter note), Euclidean mode, and the original mode-dependent settings union (X/Y/Randomness become the three Euclidean lengths).
- `firmware/src/grids_resources.c`: original 25 × 96-byte node maps and 1024-entry Euclidean lookup table, kept as const data.
- `tests/grids_test.c`: deterministic checks for the node-map corner, RNG sequence, PPQN step advance, Euclidean LUT and maximum table index.
- `tests/run_tests.sh`: invokes the new host test.

The AVR hardware wrapper, ADC, EEPROM, timer ISR, shift register and physical I/O are deliberately not ported. Grids' own swing is not included in the C core's event scheduler; Felucca's native swing will be applied once by the Felucca-side scheduler.
