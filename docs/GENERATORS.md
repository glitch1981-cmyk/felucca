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
- Marbles T1 + X1 drive Track 2 as one independent pitch/event lane; Marbles T2 + X3 drive Track 3 as the second lane. This follows the original Marbles clock-ramp relationships.
- Marbles' X2 master-clock voltage and Y divided-clock voltage remain available as modulation sources for Felucca's per-track modulation routing, rather than being silently discarded.
- Generated notes enter the existing Felucca note/voice path so the selected engine and preset produce the sound. No parallel synth engine is introduced.

## Timing

Use Felucca's existing BPM, internal/external clock selection, transport, start/stop/reset, and global swing/timing facilities wherever the original algorithms permit. Each module keeps its own internal phase, random state, and event-generation rules. Clock adaptation must preserve timing accuracy and must not introduce cumulative drift.

## UI

Add dedicated Grids and Marbles pages, with module-specific controls and clear enabled/disabled state. Keep ordinary Felucca sound-edit pages, mixer, and FX accessible. Do not make generator control pages masquerade as STEP pages.

## Safety and compatibility

- Work only on `restart/fm1-grids-marbles`; never change `main` or merge without explicit approval.
- Preserve upstream copyright and licence notices. Grids source is GPL-3.0-or-later; Marbles source is MIT.
- Respect FM-1 audio-ISR timing, CPU, RAM, flash, and existing project/preset format compatibility.
- A successful host-side build/test is not a substitute for a real FM-1 sound/UI test.
