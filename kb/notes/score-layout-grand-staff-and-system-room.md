---
title: Score systems have per-system heights (sysY) and piano gets a grand staff; place things with staffTop/yOf, never sys * sysH
tags: [gui, score, layout, staff, piano, grand-staff, drawScore]
---

# Score layout: grand staff and system room

## Context
Changing `drawScore` in `src/gui_score.cpp`: anything placed relative to a line of music (notes, ledger lines, charts, note names, hover boxes, volta brackets, the playback cursor).

## Rule
Systems no longer share one height. Each system's top is `sysY[sys]` (height `sysHOf(sys)`); `staffTop(sys)` is the treble staff's top line, `yOf(sys, step, bass)` the y of a diatonic step on either staff, and `bottom` in `drawBar()` is the lowest staff's bottom line (all of them `Page` members and steps). The extra room comes from core `systemRoom()` (in steps: 6 above the top line and 6 below the bottom line fit, 4 above a whistle fingering chart). Piano songs (`grandStaff()`) draw a treble and a bass staff joined by a brace; `onBassStaff()` puts notes below middle C (MIDI 60) on the bass staff, and `Slot::bass` records it.

## Why
Issue #25: notes far from the staff (piano A0..C8, guitar low E3) overlapped the note names and the next system. Today's spacing is kept when nothing is far, so whistle sheets look exactly as before; any code still using `origin.y + sys * sysH` lands in the wrong place on a grown system.

## How to apply
Use `sysY`/`staffTop`/`yOf(..., sl.bass)` for new drawing and hit-testing. A note's staff decides its stem direction (middle line step 34 treble, 22 bass), its ledger lines (from bottom line 30 or 18) and its beam group: beams break when the staff changes, there are no cross-staff beams. Rests, techniques, breath marks and tuplet numbers stay on the treble staff. The bass key signature is the treble one two octaves (14 steps) lower. If something new hangs below the notes, raise `systemRoom`'s `free` argument for that case rather than adding fixed space, or every sheet changes.

## Paper card, sheet views and hold bars (#24)
`drawScore()` draws its own paper card (header row, then the systems) and fills the width it is given: the whole song (`App::sheetView` 2) also fills the height with a scrolling child `"sheet"`; 1 or 3 lines are as tall as their systems, so the caller decides the height by the region it gives. For 1 or 3 lines every system is still laid out (breaking needs them all), then `pickSystems()` moves the cursor's system to the top (it shifts `sysY`, so call it before `placeNotes()`) and `drawScore` clips the rest with `PushClipRect`: hit tests (notes, marks, hold bars, pitch strips) must check `shown(sys)`, or hidden systems drawn under the header answer the mouse, and the cursor's auto-scroll only runs in the whole-song view (in the others the current window is the caller's, which it would scroll). The paper is drawn on draw-list channel 0 after its height is known. Everything on the paper uses the light palette through `onPaper(true)` (the segmented switch too), restored before the tooltips. `segmented()` registers each option as an item, so `GetItemRectSize()` after it is the last option only: measure from its start to `GetItemRectMax()`. Hold bars sit between the staff and the chart, `chartTopOf(sys) - sp * 0.4` up; down-stem beams end at most at `staffTop + 5.5 sp`, so they clear them without extra room.
