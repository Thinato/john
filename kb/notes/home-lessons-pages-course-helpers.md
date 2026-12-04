---
title: Home and Lessons share the course helpers in gui_lessons.cpp; stars, streak and path all come from progress.json and units.json
tags: [gui, home, lessons, stars, streak, progress, imgui]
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
- Left out because John has no data: practice minutes, bar progress of the open song, a search box, "Listen first".
