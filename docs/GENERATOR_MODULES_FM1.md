# FM-1 generator modules: target architecture

Status: design baseline agreed with the user on 2026-12-26. This document supersedes the earlier transport-/STEP-coupled Grids integration notes. Implementation is in progress. The first Grids refactor now has an independent clock path, selected-track ownership, and STEP playback suppression; host/target verification is pending.

Repository: `glitch1981-cmyk/felucca`
Working branch: `feature/fm1-grids-integration`
`main` must remain untouched.

## Track ownership

Felucca has four tracks. The target assignment is fixed:

| Track | Owner while module is ON | Musical output |
|---|---|---|
| 1 | Grids by default; assignable to any unowned track | BD / SD / HH trigger stream |
| 2 | Marbles X1 while Marbles is ON | First related melodic voice |
| 3 | Marbles X2 while Marbles is ON | Second related melodic voice |
| 4 | Native Felucca sequencer by default | Unchanged |

Grids and Marbles are independent generator modules, not alternate modes of the STEP sequencer.

## Exclusive ownership and hand-back

- Each module has its own explicit ON/OFF control.
- When ON, the module exclusively owns its assigned track(s). The ordinary STEP sequencer must not trigger those tracks; no double-triggering or mixing of generated events with STEP events.
- While owned, STEP editing/recording on those tracks is unavailable. The active pattern's data is neither read as a musical source nor written/modified by the generator.
- Switching patterns must not change generator state or its output.
- When OFF, the track(s) return to ordinary Felucca STEP playback and editing, with the stored pattern unchanged.
- Grids ON assigns the currently selected track; the module may own any one track that is not already reserved by another active generator. New projects default to Track 1. Marbles ON/OFF owns Tracks 2 and 3 together; it is one generator, not two instances.
- The assigned-track byte remains active. Older A7/A8 Grids payloads retain their historical Track 4 assignment during migration.
- The generators must not alter the selected pattern, song rows, STEP data, or sequencer transport state.

## Sound engines remain Felucca's

The generator owns musical event production only. It does not synthesize or replace the instrument engine.

The user retains normal sound-design control while a track is generator-owned:
- choose/change the instrument preset (for Grids, the selected Felucca drum KIT/preset);
- edit all supported synthesis/instrument parameters;
- edit filters, envelopes, modulation and other timbre controls;
- edit effects and effect sends/levels;
- edit track level, pan and mixer settings.

Do not disable the sound editor or effects UI just because a generator owns the track. The only track functions temporarily taken over are STEP/pattern event generation and editing.

Grids must trigger the Felucca percussion voices through the existing sound/voice path, using the selected drum KIT and Felucca mixer/effects. Marbles must trigger the selected Felucca instruments on Tracks 2 and 3 through the same normal voice path. Do not add samples or substitute a new sound engine.

## Clock and rate model

- Generator run state is controlled by its own ON/OFF, not by Felucca sequencer PLAY/STOP.
- Both modules use Felucca's shared tempo source: internal global BPM or incoming MIDI Clock.
- They maintain their own phase/scheduler and must not consume STEP positions or sequencer transport position as their musical source.
- The per-track speed/division selected in Felucca is respected for each owned track. For Marbles, Track 2 and Track 3 may therefore have different event-rate divisions while remaining driven by the same generator and shared clock.
- Felucca swing must be applied at most once, with clearly tested semantics. Do not silently inherit sequencer STEP timing or double-apply swing.
- Sequencer PLAY/STOP, pattern switching, and song-row changes must not start, stop, reset, or otherwise perturb an enabled generator. Incoming MIDI Clock supplies clock pulses; sequencer transport messages are a separate concern.

## Grids behavior and UI

- Preserve the original Mutable Instruments Grids algorithm and controls: original 5x5 drum-map interpolation, X/Y, randomness/chaos, BD/SD/HH density, original DRUMS and Euclidean modes, accent behavior, LFSR polynomial/seed/update order, and original timing semantics.
- Grids defaults to Track 1 but can be assigned to another available track. It uses that track's selected Felucca sound/preset; selecting a DRUM kit gives the original BD/SD/HH percussion timbres.
- Provide dedicated Grids control pages and an independent ON/OFF control. Keep the original Grids control model; Felucca owns clock source and tempo, so do not add a duplicate Grids tempo control.
- The generator's UI must not expose STEP editing while Grids is ON, but must leave instrument preset, sound parameters, effects and mixer controls accessible.

## Marbles behavior and UI

- Implement one Marbles instance controlling Tracks 2 and 3 as two related melodic voices, not two independent Marbles copies.
- Preserve original Marbles behavior and control relationships: T trigger generation, X1/X2 random CV outputs and their relationship, Y output/modulation, quantization/scale, bias/spread/amount, rate/clock behavior, and repeat/deja-vu behavior. Verify details against original Mutable Instruments source before implementation; do not invent a generic random sequencer and call it Marbles.
- Default conceptual routing: X1 plus its trigger stream controls Track 2; X2 plus its trigger stream controls Track 3. Preserve the remaining original trigger/modulation outputs as available module functions where the FM-1 UI/routing can support them; do not create a third melodic voice.
- Provide dedicated Marbles control pages and independent ON/OFF. Preserve the two track sound editors, presets, effects and mixer controls while Marbles owns the tracks.

## Persistence

- Generator settings and ON/OFF state are module/project state, not STEP data or pattern state.
- Save and restore Grids and Marbles settings independently of pattern slots.
- Preserve backward compatibility with existing Felucca project files. Do not change the serialized project size/layout without a documented versioned migration and tests.
- Existing Grids metadata can be migrated, but its old fixed-DRUM-track/transport-coupled assumptions must not silently remain active.

## Implementation order and verification gates

1. Keep the original Grids algorithm/resource files intact; refactor only Felucca scheduling, ownership, routing, UI and persistence.
2. Build a common generator clock service sourced from global BPM/MIDI Clock, independent of sequencer transport and pattern position.
3. Implement exclusive track ownership and safe OFF hand-back without altering STEP data.
4. Keep full sound editing, preset selection, effects and mixer available on owned tracks.
5. Add/finish Grids screens and ON/OFF.
6. Port and audit the original Marbles algorithm, then add its two-track routing and screens.
7. Add host tests for: generators running while sequencer is stopped; sequencer PLAY/STOP and pattern/song changes not affecting generators; no STEP double-trigger; STEP unchanged after ON/OFF; sound parameter/preset/effect editing still works; per-track DIV; internal BPM and MIDI Clock; swing; persistence and backward migration.
8. Run host tests, FM-1 target build, RAM/Flash and ISR CPU budget checks. Produce a flashable .fwsc only after CI succeeds.
9. Physical FM-1 testing is still required for timing, routing, sound editing, UI and save/restore.

No implementation is considered complete based on a host build alone. Do not claim physical-device verification without an actual device test.
