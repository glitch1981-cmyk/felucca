# FM-1 Grids integration

Status: design locked; implementation not yet started.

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
- Drive Grids from Felucca's sample-clock/transport and master BPM. Preserve Grids' 24-PPQN pulse and 32-step phase semantics.
- Apply Felucca's native track-4 swing to Grids event timing exactly once. Confirm the mapping from Felucca's step swing to Grids' 8th-note grid in timing tests before treating it as complete.
- Trigger the Felucca Kick/Snare/Closed Hat lanes through the existing DRUM Engine note path and translate Grids accents to hit velocity.
- Filter only the three Grids-owned lanes from the ordinary track-4 step trigger path; do not disable the rest of track 4.
- Keep project data backward-compatible. Do not add Grids settings to the shared track parameter list without a verified project-format plan; use a dedicated project-state extension if persistence is needed.
- Preserve upstream Grids attribution and GPL license notices.

## Verification required

1. Host tests against the original Grids algorithm for node interpolation, density thresholds, accents, LFSR sequence/update order, 32-step phase, and Euclidean mode.
2. Tests that track 4's STEP pattern can still trigger Clap/Open Hat/Tom/Rim/Bell while never double-triggering Kick/Snare/Closed Hat.
3. Internal BPM, external MIDI Clock, transport start/stop, and Felucca native swing timing tests.
4. FM-1 target build, RAM/Flash map, and ISR CPU-budget measurements.
5. Physical FM-1 test for control mapping, timing, lane routing, and saved project behavior.

No firmware implementation or project-format changes are included in this design checkpoint.
