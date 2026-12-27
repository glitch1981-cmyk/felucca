# Grids + Marbles integration contract

This document records the agreed FM-1 integration scope. It is an implementation contract, not a claim that the firmware integration is complete.

## Host responsibilities

Felucca remains the host instrument:
- keep its existing four synth tracks, sound engines, presets, voice allocation, master clock/transport, mixer, and effects;
- use the existing Felucca clock and tempo rather than adding a second project clock;
- expose dedicated Grids and Marbles control pages through the existing panel/UI framework;
- keep synthesis, preset, effects, level, and mixer editing available while a generator owns a track.

## Track ownership

- Track 1: Grids owns event generation while enabled. Do not run Felucca STEP/ARP generation on this track.
- Tracks 2 and 3: Marbles owns event generation while enabled. Do not run Felucca STEP/ARP generation on these tracks.
- Track 4: remains the ordinary Felucca STEP track.
- Disabling a generator releases its tracks back to normal Felucca operation. Generator state must not rewrite or erase STEP data.

## Original module behavior

- Grids retains its original three-channel 32-step drum-map algorithm, X/Y map interpolation, per-channel density, randomness/perturbation, and accent behavior. It is not replaced by a Euclidean or Felucca pattern generator.
- Marbles retains its own T random-gate generation and X/Y random-voltage generation, including its model choices, jitter/clock behavior, quantization, lag, and Deja Vu/repetition state. It is not reduced to a conventional arpeggiator or step sequencer.
- The modules keep independent algorithm state. Felucca supplies the shared transport/clock reference; it does not dictate their generated event content.

## Event and CV routing

- Grids' BD, SD, and HH outputs become three note-trigger streams on Track 1; accent information is preserved as velocity.
- Marbles T1 + X1 drive Track 2 as one independent pitch/event lane; T2 + X3 drive Track 3 as the second lane. This follows the original Marbles clock-ramp relationships.
- Marbles' remaining X2 and Y voltage outputs remain available as modulation sources for Felucca's per-track modulation routing, rather than being silently discarded.
- Generated notes enter the existing Felucca note/voice path so the selected engine and preset produce the sound. No parallel synth engine is introduced.

## Timing

Use Felucca's existing BPM, internal/external clock selection, transport, start/stop/reset, and global swing/timing facilities wherever the original algorithms permit. Each module keeps its own internal phase, random state, and event-generation rules. Clock adaptation must preserve timing accuracy and must not introduce cumulative drift.

## UI

- Grids control pages are reached from the existing SEQ page group while Track 1 is selected.
- Marbles control pages are reached from the existing ARP page group while Track 2 or Track 3 is selected.
- While a generator owns its tracks, its control pages replace STEP/ARP generation controls for those tracks; ordinary sound-edit pages, mixer, and FX remain accessible.
- Track 4 keeps the ordinary STEP pages.
- The module pages expose the original module's meaningful controls and enabled/disabled state. Do not make generator control pages masquerade as STEP pages.

## Upstream source provenance

The original Mutable Instruments sources are pinned to `pichenettes/eurorack` commit `f4cfa7697095a28d292bff758beb51deb49b5a86` (2026-10-12):
- Grids algorithm and map resources: `grids/pattern_generator.{h,cc}`, `grids/resources.{h,cc}` (GPL-3.0-or-later).
- Marbles T and X/Y algorithms: `marbles/random/t_generator.{h,cc}`, `marbles/random/x_y_generator.{h,cc}` and their algorithm dependencies (MIT).
- Original upstream submodule pins: AVRlib `276b2887e4110ca913294fcbb313163dfb28a448`; STMLib `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`.

Only the algorithmic behavior is being adapted. Eurorack ADC/DAC, gate-output, panel, display, and MCU drivers are not carried into Felucca. Preserve upstream copyright and licence notices with any imported or adapted source.

## Integration boundary

Felucca's current firmware build is a C translation unit and its sequencer/ARP events already converge on the existing track note-on/note-off path. The generators must be adapted at that boundary and scheduled from Felucca's clock; do not add a second audio engine, a second project clock, or an independent sequencer. Preserve the FM-1 audio-ISR budget and keep expensive random/table work out of unnecessary hot paths.

## Safety and compatibility

- Work only on `restart/fm1-grids-marbles`; never change `main` or merge without explicit approval.
- Respect FM-1 audio-ISR timing, CPU, RAM, flash, and existing project/preset format compatibility.
- A successful host-side build/test is not a substitute for a real FM-1 sound/UI test.

## Implementation progress

- Grids' original drum-map node tables and Euclidean lookup table are included in `firmware/src/mi_grids_resources.c`; the original pattern-generator state machine and drum/Euclidean evaluation have a C adaptation in `firmware/src/mi_grids.c` / `mi_grids.h`.
- Track 1 now has persistent Grids controls and two pages in the existing SEQ family. Enable/X/Y/randomness reuse legacy global fields that were inert; BD/SD/HH density use three appended track parameters. The project migration maps old projects to Grids disabled and a centered map. The three new track parameters use 12 of the 13 bytes available before the existing MIDI metadata field; project payload size is unchanged. Both pages are visible only with Track 1 selected.
- The source-level event adapter consumes Felucca's existing internal or external clock in the existing 24-PPQN / 24000-units-per-quarter timing domain. It applies Felucca's native track + global swing amount to Grids timing. The Grids sample counter uses the upstream 1 ms pulse duration (8 timer ticks at 8 kHz, mapped to 44 FM-1 samples). The shared Grids/Marbles clock uses Felucca's native 0..100 swing amount, while Grids retains its original two-step swing polarity. Its timing uses Felucca's native track + global swing amount, but preserves Grids' original two-step swing phase (`step & 2`), with two consecutive 32nd-note steps lengthened and the next pair shortened; the separate upstream Grids swing option remains off so randomness/perturbation is not suppressed and swing is not applied twice. However, the host's track note API is block-boundary based (CTL = 32 samples, about 0.73 ms at 44.1 kHz). While enabled, it skips STEP and ARP event generation on Track 1, routes BD/SD/closed-HH to notes 36/38/42 through the existing voice path, and maps Grids accent bits to velocity. Grids' original 1 ms trigger state is now allowed to expire in sample time; note-off is issued at the first following host block boundary, so the physical note gate is quantized by at most one 32-sample block. Marbles' sample-by-sample gate scan preserves both rising and falling edges even when a complete pulse occurs within one host block. With the model-aware host rate/range limits described below, the adapted T outputs stay below one rising edge per 32-sample block, so the adapter can retain each pulse's CV at its rising sample; a pulse shorter than one host block is represented by a minimum one-block note gate. This is an explicit FM-1 event-resolution compromise, not a change to the upstream T/X/Y algorithms. The original front-panel T models have different output multipliers: CLUSTERS can reach 16x and DIVIDER 8x, while the other four exposed models emit at most one event per T master tick. The upstream TGenerator also contains a MARKOV enum path, but original Marbles Settings clamps the selectable model range to 0..5, so FM-1 keeps MARKOV covered by adapter tests without exposing it as a stock front-panel model. At a 1x T master rate, those model multipliers alone correspond to 1536 Hz and 768 Hz at 240 BPM; the 32-sample host boundary supports 1378.1 events/s. For CLUSTERS, the host keeps the requested 4x range through 215 BPM but caps RATE to 25/127 (the original 0.25x divider, 16x effective output, 1376 Hz at 215 BPM); from 216 BPM it lowers the effective range to 1x and caps RATE to 57/127 (2/3x divider, 10.67x effective output, 1024 Hz at 240 BPM). For DIVIDER, the requested range is retained: at 4x range RATE is capped to 46/127 through 215 BPM (0.5x divider, 16x effective output, 1376 Hz at 215 BPM), then 36/127 from 216 BPM (1/3x divider, 10.67x effective output, 1024 Hz at 240 BPM). Other models keep their original range choices; only 4x range is capped to RATE 100/127 from 216 BPM. The UI marks active overrides as `RANGE*` and `RATE*`. Disabling a generator releases its notes and resumes the existing STEP/ARP path without clearing stored STEP data.
- Grids X/Y, randomness, and BD/SD/HH density settings are refreshed by `mi_grids_update_enable()` on every `events_block`, before the generator consumes its next clock pulse; live edits therefore reach the algorithm without resetting its phase. A 32-step gate/accent reference vector derived from the pinned upstream `PatternGenerator::EvaluateDrums` and AVRlib LFSR is now in `tests/mi_grids_test.c`; a full side-by-side differential run, target compilation, and actual FM-1 sound/UI testing remain outstanding. The source-level integration is not yet build- or device-verified.
- Direct comparison with pinned upstream `pichenettes/eurorack` confirms all 25 Grids drum-map node tables (96 values each) and the 1024-entry Euclidean lookup table match exactly. The C adapter's `U8Mix`, `U8U8MulShift8`, 16-bit LFSR, map interpolation, density threshold, and accent threshold were checked against AVRlib / upstream Grids. The imported Marbles T/X/Y algorithms, output channel, quantizer, random sequence/stream, distributions, lag processor, and resource files are byte-identical to the pinned upstream sources; only the RampExtractor API/timing constants and its two call sites differ, to make its timing sample-rate-aware. Differential event/CV golden vectors are still outstanding.
- Marbles' RampExtractor now scales its sample-domain seed history, bucket threshold, 1 ms minimum-pulse test, reset timeout, audio-rate threshold, and per-sample smoothing/ramp-reset coefficients from the supplied sample rate. T and X/Y pass FM-1's 44.1 kHz rate while preserving the original 32 kHz timing behavior in normalized time.
- Marbles' original T and X/Y C++ algorithms and their required STMLib/Marbles dependencies are included under `firmware/third_party/mi`; the FM-1 wrapper keeps the C firmware boundary and the build compiles the algorithm sources as separate C++ objects. The shared Felucca clock is adapted to STMLib gate flags; T1 + X1 route to Track 2 and T2 + X3 to Track 3. X2 and Y are exposed as bipolar `MX2` / `MY` modulation-matrix sources on both Marbles tracks; the adapter normalizes +2 V, +5 V, and +/-5 V ranges to the full bipolar Q15 domain. The shared Deja Vu amount follows the original module's centre deadband and remapping curve. The T rate control maps the FM-1's normalized knob to the original Marbles -60..+60 semitone range, with zero at the center detent. FM-1 pages expose the six original front-panel T models and T range, T/X Deja Vu modes, shared Deja Vu amount and sequence length, pulse-width mean/variation, X mode/range/scale, and Y range/divider. Every T page is bound to Track 2 and every X/Y page to Track 3, independently of the currently selected track; the UI marks active host rate/range overrides. Algorithm-level golden comparisons against upstream remain outstanding. The upstream AVRlib submodule URL is `https://github.com/pichenettes/avril.git` (the `avrlib` directory is the submodule root; headers such as `random.h` live at that root), pinned to `276b2887e4110ca913294fcbb313163dfb28a448`.
- Marbles T controls are permanently bound to Track 2 and Marbles X controls to Track 3, independent of the currently selected track; `tests/ui_test.c` covers editing these pages while Track 4 is selected.
- Marbles T exposes the six original front-panel models, rate/range, T Deja Vu mode, pulse-width mean/variation, and the shared Deja Vu amount and sequence length. LENGTH now exposes all 75 positions of the original `loop_length[]` table, including its weighted repetition of values 1–8, 10, 12, 14 and 16; the neutral default maps to 5. The FM-1 encoder uses 75 detents in place of the original continuous pot and `HysteresisQuantizer2`, preserving the exact output-length distribution.
- Marbles X retains its original control mode (IDENTICAL/BUMP/TILT), range, Deja Vu mode, Spread/Bias/Steps and scale selection. Y follows the stock design: fixed IDENTICAL mode, Deja Vu OFF and length 1; its own controls are Spread/Bias/Steps, voltage range and the original 12-position divider. X and Y share one scale index. All six original Marbles factory scales (C Major, C Minor, Pentatonic, Pelog, Raag Bhairav That, and Raag Shri) are now loaded into the original quantizers and selectable from the X SCALE page. The original scale-recording workflow is not reproduced because FM-1 has no matching CV scale-recording input; its six stock factory scales are preserved. Their voltage-degree and probability-weight arrays were checked value-for-value against upstream `marbles/settings.cc`.
- Transport STOP now releases generated notes, resets Grids' 32-step phase and shared clock accumulators, and queues a Marbles reset for the next START. The next transport start begins both generators from a defined phase.
- Source-level Grids and Marbles event routing is connected to the existing note path. `tests/mi_grids_test.c` and `tests/mi_marbles_test.cpp` are wired into `tests/run_tests.sh`; they cover Grids phase/density/pulse timing and Marbles deterministic replay, all seven upstream T engine model code paths (six front-panel models plus the upstream MARKOV enum, which original Settings clamps out of the UI), X/Y voltage ranges and the Y divider at 32 kHz and 44.1 kHz. `mi_generator_timing_test.c` additionally checks Grids swing/phase drift, Marbles rising/falling edges, interleaved T1/T2 gate buffers, the short-pulse case, and the model-specific CLUSTERS/DIVIDER/other-model rate and range ceilings. Its rate-cap regression exhaustively covers all seven upstream T engine model code paths (six front-panel models plus internal MARKOV), three T ranges and every supported BPM from 40 to 240, including both extreme prior states of the original hysteresis quantizer. `mi_marbles_test.cpp` also stress-tests the original T generator at 44.1 kHz across the normal, CLUSTERS and DIVIDER models at the 215/240 BPM limits, asserting no more than one rising edge per lane per 32-sample host block. These host tests have not yet been executed in this environment. No upstream golden-vector differential run, target firmware build, or physical FM-1 device test has been confirmed; these remain required before calling the integration complete.
- Regression coverage exercises the original Marbles adapter with stock T model choices, shared T/X length and Deja Vu controls, independent X/Y ranges, the original Y divider and deterministic replay at 32 kHz and 44.1 kHz.
- Hardware-cost caveat: `tests/target_budget.py` currently covers Felucca's stock audio engines and ISRs, but not the Marbles C++ per-sample T/X/Y loops. No target disassembly or CPU cost for those loops has been measured yet; the stock target-budget result must not be treated as proof that generator load fits the FM-1 audio budget.
