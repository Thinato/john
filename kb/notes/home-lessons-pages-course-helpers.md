---
title: Home and Lessons share the course helpers in gui_lessons.cpp; stars, streak and path all come from progress.json and units.json
tags: [gui, home, lessons, stars, streak, progress, imgui, rating, chart, for-you]
---

# Home and Lessons pages (#24)

## Context
Changing `src/gui_home.cpp` or `src/gui_lessons.cpp`, or showing lessons, stars or the streak on another page.

## Rule
`lessonCourse(a)` (cached `lessonUnits()`, only lessons whose song exists, rebuilt when the language or song count changes), `lessonList(a)` (flat, lesson n = index + 1), `lessonStarsOf()`, `lessonName()` and `drawStars()` are declared in `gui.hpp` and live in `gui_lessons.cpp`; Home uses them. Stars always come from `lessonStars(songProgress(a.progress, id, a.set.instrument).best)`. "Next lesson" = first in course order with no star. The streak card uses `streak(a.progress, today())` and `dayNumber()` arithmetic for the Monday-first week (1970-01-01 was a Thursday).

## Why
Both pages need the same course order and star logic; one copy stops them drifting.

## How to apply
- Laying out custom-drawn items: submit them with `SetCursorScreenPos` + `InvisibleButton`, then `SetCursorScreenPos(origin)` + `Dummy(size)` last. Ending a child or group right after `SetCursorScreenPos` asserts ("extend parent boundaries").
- Skill rating on Home (#135): `ratingSection()` draws only with `Settings::rating` on and for instruments with an entry in `Progress::ratings`; with it off Home is exactly as before. For you reads the cached `App::Meta::rating` and `play` (never `songRating()` per frame). The history chart places points by `dayNumber()` (gaps between days show), pads the y range to at least 150 points, and draws the rank floors from `rank()`; fewer than two points shows a hint instead.
- Snapshotting it: a prepared `JOHN_HOME` (John installs the demo songs itself, #147; `{"rating": true, "onboarded": true}` in `settings.json`, `ratings` with a `history` in `progress.json`) passed as `JOHN_HOME=` to `scripts/snap.sh`; copy it fresh per run, since John rewrites the files. `JOHN_SNAPSHOT_HEIGHT` is capped near the screen's height, so a long phone page can't be seen below about 1040 px: to check its lower cards, draw that section first in a throwaway local build.
- Left out because John has no data: practice minutes, bar progress of the open song, a search box, "Listen first".
