---
title: The mic meter, Auto gate and hints are core state timed by mic samples; the "too quiet" band sits above the Auto gate's noise
tags: [mic, noise-gate, sound, gui, practice, snapshot]
---

# Mic level meter, Auto gate and hints

## Context
Touching the mic row's level meter, its Auto button or the hints that replace "listening..." (#110): `levelDb()`, `meterPos()`, `gateAt()`, `PeakHold`, `NoiseTake`, `MicHints` in `src/sound.cpp`, drawn by `levelMeter()` and fed in `practiceUpdate()` (`src/gui_practice.cpp`).

## Rule
All timing counts mic samples: `practiceUpdate()` passes the samples new since the last frame (`micSamples()` minus `App::micLast`, which the Mic button resets because `startMic()` restarts the count) to `PeakHold::update()`, `NoiseTake::add()` and `MicHints::update()`; no new samples means no time passes. The meter is in dBFS from `METER_MIN_DB` (-60) to 0, and a click maps back through `gateAt()`, clamped to `GATE_MIN..GATE_MAX`, the Settings slider's range. Auto sets the gate 6 dB over the loudest 1024-sample stretch of about 1 s of noise. *Too quiet* counts time within 6 dB under the gate, so room noise after Auto stays out of the band; while the take runs the hints don't advance.

## Why
The web's mic answers late and frame rates vary, so a clock-timed take or hint would read silence or fire early (same lesson as Find my range, voice-range-test-and-mic-octave). If the Auto gate sat closer to the noise than the *too quiet* band's width, the room alone would raise "too quiet" after every Auto.

## How to apply
Test meter and hint changes on rendered buffers with explicit sample counts (`mic_level_meter`, `mic_noise_take`, `mic_hints` in `tests/core/sound.cpp`). If you change Auto's margin or the near band, keep the band narrower than the margin (the `mic_hints` room-noise case checks a noise far under the gate). Snapshot the meter with `JOHN_SNAPSHOT_LEVEL` (gui-snapshot-convert-full-image): `snapLevel()` feeds the level to `MicHints` as if held 5 s, so the hint shown is the core's. Long mic-row texts go through `rowText()`, which moves them to the next line when the row is full: the meter made the row wider.
