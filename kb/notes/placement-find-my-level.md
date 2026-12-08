---
title: Find my level - App::place drives Practice; rated on a scratch Progress, saved only with Done; excerpt = placementEnd(), whole only in placement
tags: [rating, placement, practice, onboarding, mic, snapshot]
---

# Find my level (placement test)

## Context
Changing the placement test (#137, part of #129): `placementNext()` / `placementEnd()` in `src/rating.cpp`, `startPlacement()`, `excerptDone()`, `endPlacement()`, the banner and the summary in `src/gui_practice.cpp`, `App::Placement place` in `gui.hpp`, the Find level step in `src/gui_onboarding.cpp`, the button on Settings' Skill rating card, or `Audio::hasMic()`.

## Rule
While `a.place.on`, Practice shows the excerpt with a banner, the mode control is disabled (Play along only), `startPlayback()` drops the voices from `a.place.end` (`placementEnd()`: after bar 8, or where the play order jumps back) so the run ends there, and `endRun()` hands the run to `excerptDone()` instead of `recordRun()`/`showReview()`. Only there is `RunSummary::whole` computed against the order cut at the excerpt's end; everywhere else "whole" still means the whole song. Each whole excerpt is `rateRun()` on a scratch `Progress` holding `a.place.now` (the start rating with RD reset to `RD_START`); `a.progress.ratings` changes only on the summary's Done (`endPlacement(a, true, ...)`), so Skip and leaving the Practice page (`practiceUpdate()`) both keep the old rating. `startPlacement()` makes the tested instrument `Settings::instrument` and calls `poll()` so `App::Meta` (playability, rating) is for it; `endPlacement()` puts the old instrument back. Candidates are songs in the bundled folders (Lessons, Beginner, Intermediate, Advanced) that fit as written and have a rating.

## Why
The owner's spec: the mic only opens when the player presses Play, Skip keeps the rating, and the test is per instrument (onboarding's instruments aren't saved yet, so Settings::instrument must follow the test for the meta, the fingering and the grading). Excerpts aren't songs played, so they never become a best score or a recent song (`open()`, not `practice()`). Onboarding's window covers every page, so `onboarding()` returns early while `a.place.on` and keeps its `Flow`; when the test ends it reads `a.place.saved` and goes on to Done once every chosen instrument has been tested.

## How to apply
- A new reason to end the test: call `endPlacement()`. Never write `a.progress.ratings` from the excerpts.
- Desktop `Audio::hasMic()` lists the capture devices once per run (no mic is opened); the web checks `navigator.mediaDevices.getUserMedia`. The onboarding step and the Settings button hide without it.
- Snapshots: `JOHN_SNAPSHOT_OPEN=find-level[:90:40:70]` (`snapPlacement()`: made-up scores, `partial` for a run that stopped early) with a JOHN_HOME whose settings have `"rating": true` and whose `songs/` has the demo songs copied in (snap.sh doesn't copy them into a JOHN_HOME you pass). `onboarding:find-level` needs `"rating": true` in settings.json.
- Offer the test only when `placementPossible(rating, placementSongs(a, id))`: a candidate within `PLACEMENT_STEP`. On the desktop without the demo songs only the lessons (about 400 to 790 on a D whistle) are candidates; a player at 1200+ would get songs 400+ below, which the clamps make unable to move the rating (coordinator review on #144). Onboarding then shows "Not enough songs at your level to test yet" instead of the button; Settings disables it with that tooltip. `placementSongs()` judges each bundled song for that instrument (playability, songRating), cached per instrument and song count, because the onboarding instruments aren't Settings::instrument and `App::Meta` is only for that one.
