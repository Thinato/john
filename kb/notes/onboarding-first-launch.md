---
title: Onboarding is a full-screen window over every page while !Settings::onboarded; snapshots skip it unless JOHN_SNAPSHOT_OPEN=onboarding
tags: [gui, onboarding, settings, rating, snapshot, reset]
---

# First-launch onboarding (#132)

## Context
Changing the first-launch questions (`src/gui_onboarding.cpp`, #132, part of #129), adding a screen to them (Find my level, #137), or snapshotting any page with a fresh data folder.

## Rule
`onboarding(a)` is called once per frame from `main()` after the other windows and draws a full-viewport ImGui window on top of the pages while `!a.set.onboarded`; the pages still run underneath. Its answers live in a file-static `Flow` (step, chosen ids, level per id, rating opt-in), filled from `a.set` whenever it appears (`start()`), so a reset or a second show starts fresh. Finishing writes `a.set.instruments`, the practised instrument, `onboarded`, `rating`, and with the rating on `startRating(level)` into `a.progress.ratings[id]` for chosen instruments without one, then `saveProgress()`; Skip only sets `onboarded = true` and `rating = false`. The main loop saves the settings as for any setting. `snapSetup()` sets `a.set.onboarded = a.saved.onboarded = true` before reading `JOHN_SNAPSHOT_OPEN`, and `onboarding[:<step>]` (`welcome`, `instruments`, `level`, `rating`, `find-level` (needs `"rating": true`), `done`) calls `openOnboarding()`; screens after `level` get "I know the basics" for each instrument so they show something.

## Why
`Settings::onboarded` defaults to false, so every new data folder (every `scripts/snap.sh` run, every test home, Delete all my data) would show onboarding instead of the page being snapshotted. A window drawn over everything keeps the change in `gui_main.cpp` to one call, instead of wrapping the rail and page switch. After `resetApp()` (`gui_settings.cpp`) the settings are the defaults again, so onboarding shows on the next frame with no extra code.

## How to apply
- Find my level (#137): `hasFindLevel()` is `f.rating == 1 && Audio::hasMic()`; `findLevelStep()` starts the test per instrument (`startPlacement()`), the window hides while `a.place.on`, and the test writes the rating itself, which `finish()` then keeps (placement-find-my-level).
- Snapshot a screen: `scripts/snap.sh o.png JOHN_HOME=<home> JOHN_SNAPSHOT_OPEN=onboarding:level`; put `"instruments": [...]`, `"rating": true` or `"light": true` in `<home>/settings.json` for other answers or the light theme.
- The level names (`confidenceName()`, gui.hpp) are shared with Settings' Skill rating card (`ratingCard()` in `gui_settings.cpp`), which starts a rating for an instrument without one.
