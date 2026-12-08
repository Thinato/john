---
title: Skill rating - Glicko-1 per instrument in progress.json, continuous outcome, clamps that fade in linearly, RD floor 60, settled RD for small moves
tags: [rating, glicko, progress, practice, onboarding]
---

# Skill rating (Glicko-1)

## Context
Changing or using `src/rating.cpp` / `rating.hpp` (#130, epic #129): `startRating()`, `effectiveSongRating()`, `rateRun()`, `rank()`, `provisional()`, or `Progress::ratings` in `progress.json`. The GUI parts (onboarding, run review, Songs page, Home) and the MCP tools call these; song ratings come from `songRating()` in `analyze.cpp` (#131).

## Rule
`Progress::ratings` is instrument id -> `Rating {r, rd, lastDay, history}`, saved inside `progress.json` (so backup and Delete all my data cover it; old files without it load as no ratings). An instrument with no entry is "not rated": `rateRun()` changes nothing until onboarding puts a `startRating(level)` there. `rateRun()` takes the effective song rating as a number (`effectiveSongRating(songRating, tempo, waitForMe)`), counts only whole runs with notes, grows the RD over idle days (`RD_GROWTH` c = 12.7 per day, capped at `RD_START` 250), then does one Glicko-1 game against a song of RD `SONG_RD` 60 with the outcome `s = clamp((score − 40)/55, 0, 1)`. The two clamps work on Δ after the formula and fade in linearly: a loss on a song above the player is multiplied by `clamp(1 − gap/150, 0, 1)` (none from 150 above), a gain on a song below likewise (none from 150 below); gains on harder songs and losses on easier ones are never scaled. The RD never goes below `RD_MIN` 60. History keeps one point per day (the last run's rating).

## Why
Owner's six rules (#129). Plain Glicko makes the size of a move depend on the RD: at RD 250 an even match at 95% gives +118, at RD 80 +17, at RD 60 +10. So the rule "at your level: small change (≤ 25)" only holds for a settled player (RD ≲ 97), and "too easy, low score: big decrease (≤ −40)" only for an unsure one (RD ≳ 100); no single RD satisfies both, which is why the tests use RD 250 for the big rules and RD 80 for the at-level rules. Without the RD floor, a player doing a few runs a day shrinks to RD ~30 and the rating stops moving (a 95% run on a song 300 above would give +4), which kills the game feel; 60 is the songs' own RD. The fade replaced a hard cut-off after review: with a step, a low score at RD 250 lost about 75 on a song 149 above and nothing on one 150 above, a cliff players would feel; now it loses 0.5 there (`rating_continuous` checks no jump of 2+ between songs 1 point apart).

## How to apply
Pass the effective rating, never the raw song rating, when the run was slowed or used Wait for me. Read `RatingChange::counted` before showing a Δ (partial runs show "doesn't count"). Rank names come translated from `rank()`; colours are the GUI's (by `Rank::index`). Change a number by editing its constant in `rating.hpp` and rerun `tests/core/rating.cpp` (`build/john-tests rating_six_rules`).
