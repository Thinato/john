---
title: Practice progress - progress.json per song and instrument, dates passed in, hold length ±15%, score counts pitch only
tags: [progress, practice, wait-for-me, grading, streak, coach, storage]
---

# Practice progress, run summary and hold length

## Context
Changing or using `src/progress.cpp` / `progress.hpp` (#24): `holdLength()`, `noteBeats()`, `summarize()`, `coachTips()`, `loadProgress()`/`saveProgress()`, `recordRun()`, `songOpened()`, `streak()`, `today()`/`dayNumber()`/`dateOf()`. The GUI's practice code (`src/gui_practice.cpp`, `App::Grade`) feeds them.

## Rule
`dataDir()/progress.json` is `{"songs": {songId: {instrumentId: {"best", "last", "plays", "lastPlayed"}}}, "days": [...], "recent": [...]}`, camelCase like settings.json, read with the `NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT` macro. The instrument key is `Settings::instrument` (the id, not the whistle key). `last` keeps `LAST_SCORES` (6) scores oldest first, `recent` `RECENT_SONGS` (20) ids newest first, `days` every day with a recorded run, sorted. Dates are local `"YYYY-MM-DD"` strings; every function takes "today" as a parameter and only `today()` reads the clock. The score is the % of notes in tune (`NoteGrade::Good`); hold length is reported (`shortHeld`/`longHeld`, problems) but never lowers the score. A hold is good within `HOLD_TOLERANCE` (±15%, inclusive) of the written length; beats are quarter notes like every bpm in John, and a note's written length includes the notes tied onto it (`noteBeats()`).

## Why
The mockups (Review: "92% accuracy" next to a separate "held too short or long" row) keep pitch and length apart. Passing the date in keeps the streak tests deterministic. A broken progress.json would be overwritten by the next save, so `loadProgress()` copies it to `progress.bad.json` before reading it as empty. A streak stays alive until a whole day is missed: `streak().current` counts back from yesterday while today has no run yet.

## How to apply
Wait for me: measure a hold from when the note was first heard right (the start of the `stable` time, not the 80 ms acceptance) to when the mic stops hearing it (silence or another pitch, the same 2-frame drop used for re-articulation), then `holdLength(noteBeats(song, order, k), bpm, seconds)`. At the end of a run build one `NoteResult` per note the run covered (`App::Grade` Good/Octave/Miss to `NoteGrade` Good/Octave/Wrong, unreached-but-due notes as `None`, with `heard` when known), `summarize()`, `recordRun(progress, id, set.instrument, summary, today())`, `saveProgress()`. A run with no notes is ignored. `coachTips()` gives whistle advice (fingering holes from `finger(in.key, ...)`, blowing softer/harder) only when `Instrument::hints`; wrong-note and octave tips name notes only when `heard` is set, otherwise they list bars.
