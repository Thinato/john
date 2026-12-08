---
title: songRating() rates a song per instrument from its notes; notes per second above 1 dominates, weights tuned on the bundled songs
tags: [rating, difficulty, analyze, playability, tempo, lessons, demo]
---

# Song difficulty rating (songRating)

## Context
Changing `songRating()` or its `RATING_*` weights in `src/analyze.cpp`, the bundled lessons or demo songs (their tempo, notes or ornaments move their rating), or anything that shows or uses a song's rating (#129, #131).

## Rule
`songRating(song, in)` plays the song as the song list would (at `playability()`'s shift; NoFit: its best shift, each note left out adds `RATING_OUT` per note) over `playOrder()` (repeats count, tied continuations don't) at the stored tempo (`Settings{}.tempo` when 0). It adds: notes per second over the time spent on notes (rests excluded) above `RATING_FREE_NPS`; range past an octave; hard-note weight per note (`Instrument::level()`); ornament weight per note plus a one-off `RATING_SKILL` per kind used (only marks `marks()` shows on `in`, so the piano's turns count and hidden slides don't); shown `accidentals()` per note; doublings of the length past 48 notes; compound or odd meter; a small folder nudge. Clamped to 300..2400. Same song, same instrument, same number: no randomness, no user data.

## Why
The owner's scale (#129): players start at 400 (just starting; it was 600 until the lessons rated about 400, so a beginner gained nothing from them), 800, 1200 or 1500 (advanced), so lessons should land around 400-700, simple Beginner tunes 700-1000, Intermediate 1000-1500, Advanced 1500-2000+. Notes per second alone put lesson 2 (half notes at 70) below lesson 1 (quarters at 80); a beginner plays one note a second without thinking about the fingers, so speed only counts above it and the lessons climb by range, ornaments and length instead. The skill term exists because a technique is hard to learn once, not each time it appears: lesson 6 (18 cuts) would otherwise outrank the whole course.

## How to apply
To re-tune: print the features per song (notes/s, span, hard/note, ornaments/note, skill, accidentals/note, notes played) with a throwaway `TEST` that loops over `lessonUnits()` and `demo/`, change the weights, and keep the `song_rating` test (`tests/core/analyze.cpp`) green: lessons in course order with at most one pair out of order (today lesson 6 Cuts 716 > lesson 7 Amazing Grace 543), Beginner < Intermediate < Advanced medians, faster / harder / ornamented rates higher. The rating moves when a song's stored tempo moves, so keep tempos at performance speed (Silver Spear 120, the Kesh 105 quarter notes per minute). Each call runs `playability()` and `playOrder()`: compute it once per song and instrument and cache it, like the GUI's `App::Meta::play`, never per frame. The D whistle values at the time of #131: lessons 408, 432, 440, 489, 539, 716, 543, 789; Beginner demos 607-1057; Intermediate 931-1601; Advanced 1575-1893.
