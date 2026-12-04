---
title: The mic meter, Auto gate and hints are core state timed by mic samples; "too quiet" needs a pitch under the gate
tags: [mic, noise-gate, sound, gui, practice, snapshot]
---

# Mic level meter, Auto gate and hints

## Context
Touching the mic row's level meter, its Auto button or the hints that replace "listening..." (#110): `levelDb()`, `meterPos()`, `gateAt()`, `PeakHold`, `NoiseTake`, `MicHints` in `src/sound.cpp`, drawn by `levelMeter()` and fed in `practiceUpdate()` (`src/gui_practice.cpp`).

## Rule
All timing counts mic samples, never the clock. `practiceUpdate()` takes the samples new since the last frame (`micSamples()` minus `App::micLast`, which the Mic button sets to `micSamples()` because Find my range may already have the mic open) and gives `MicHints::update()` at most one analysis window of them, so a long gap (a background web tab) counts as one window. The timers stop at 2 s (*too quiet*) and 4 s (*no note*), so silence clears a hint within about 4 s. *Too quiet* counts only windows with a pitch in my instrument's range within 6 dB under the gate ("a note the gate threw away"), so YIN runs under the gate too (from gate / 2). Level alone is not enough. Auto skips the first 250 ms (the click on its own button, which fires on release), then sets the gate at 2 x the 90th percentile of the stretches' RMS over 1 s. A second click cancels it, and the hints reset when it sets the gate. The meter is in dBFS from -60 to 0 (`meterPos()` clamps to 1). A click maps back through `gateAt()`, clamped to the Settings slider's 0.001..0.1 (-60..-20 dB).

## Why
This came from the owner's review on #111. The first version had three problems:
- It credited a whole gap to one window and let the timers grow without limit, so one word after a pause kept *no note* up for minutes.
- Auto put the gate at 2 x the noise and the *too quiet* band started at gate / 2, so plain room noise after Auto (or after dragging the gate near the noise) fell in the band.
- Auto used the loudest stretch, so it caught its own button's click.

The web's mic answers late and frame rates vary, the same lesson as Find my range (voice-range-test-and-mic-octave).

## How to apply
Test meter and hint changes on rendered buffers with explicit sample counts in `tests/core/sound.cpp`:
- `mic_level_meter`, `mic_noise_take`, `mic_hints`;
- `mic_hints_clear_after_silence` (30 s, then 5 s of silence);
- `mic_hints_room_noise_after_auto` (noise at +1..+2 dB after a take, in the band, never "too quiet");
- `mic_noise_take_ignores_knock`.

*No note* also fires on speech or TV, which is why its text asks "other sounds?". Snapshot the meter with `JOHN_SNAPSHOT_LEVEL`, with `JOHN_SNAPSHOT_MIC` for the pitch (gui-snapshot-convert-full-image), and a narrow window with `JOHN_SNAPSHOT_WIDTH=1000`. Since #24 the hints and the heard note are in the coach panel's Hearing card (`hearingCard()`), and the meter, the mic button and Auto form one pill on the transport card. The card's controls go through `place(row, w, h)` (#112's wrapping): a control that doesn't fit what's left of the row starts the next row, and every control is centred on the 57 px row of the Play button. The pill is measured as one, so it moves as a whole. Give a new control on the card its width and height there, not a bare `SameLine()`.
