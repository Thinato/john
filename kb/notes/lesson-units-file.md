---
title: lessons/units.json groups the lessons; anything that reads lessons/*.json as songs must skip it
tags: [lessons, units, bundled, install, i18n, web, release]
---

# Lesson units (lessons/units.json)

## Context
Adding a lesson, changing the Lessons page's units (#24), or writing code or tests that loop over the files in `lessonsDir()`. `lessonUnits()` and `lessonStars()` are in `src/settings.cpp` (the area that owns bundled lessons).

## Rule
`lessons/units.json` is an array of `{"title", "blurb", "lessons": [song ids]}` in course order. `lessonUnits()` reads it and each lesson's bundled file (never the user's copy): `newNotes` are the written MIDI notes no earlier lesson in that order uses, `techniques` the technique ids it uses in order of first use. Unit titles and blurbs go through `tr()`, so each needs an entry in `i18n/pt-BR/settings.json` (the `lesson_units` test checks they change in pt-BR). Stars: `lessonStars(best)` gives 1/2/3 at 60/80/95%.

## Why
The file sits next to the lessons so the release package (`cp -R lessons`) and the web bundle (`--preload-file lessons@/lessons`) ship it with no extra line. The cost: it is a `.json` in a folder of songs. `installSongs()` skips the id `units`, and the tests that parse every file in `lessons/` (`bundled_songs`, `instrument_profiles`) skip `units.json`; without that, `fromJson()` throws on the array.

## How to apply
A new lesson: add its file and its id to a unit in `units.json` (the `lesson_units` test fails if a lesson is in no unit or in two). A new unit: add its title and blurb to `i18n/pt-BR/settings.json`. Any new loop over `lessonsDir()` that reads songs must skip `units.json`. Don't name a lesson `units`.
