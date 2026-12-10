---
title: Snapshot the GUI with scripts/snap.sh and JOHN_SNAPSHOT_* (open windows, hover, cursor, fake mic), never by patching
tags: [gui, testing, snapshot, sips, verification, mic, range, lyrics]
---

# Verifying the GUI with snapshots

## Context
Checking a GUI change visually (no screenshots of the user's screen are allowed), including windows and states you would normally reach by clicking: Settings, the instrument editor, Find my range, Import song, a note's tooltip, the play-along cursor, mic marks.

## Rule
`scripts/snap.sh <out.png> [VAR=value...]` runs `build/john` with `JOHN_SNAPSHOT`, a fresh data folder (John installs the lessons and `demo/` songs into it on start, at the same path every run: `$TMPDIR/john-snap/<out name>`) unless you pass `JOHN_HOME=<dir>`, and converts the whole `.tga` (kept next to the PNG) with `sips`. The `JOHN_SNAPSHOT_*` variables are read once in `snapSetup()` (`src/gui_main.cpp`), only when `JOHN_SNAPSHOT` is set:

| Variable | Effect |
|---|---|
| `JOHN_SNAPSHOT_PAGE=<page>` | show this page of the rail: `home` (the default), `songs`, `practice`, `lessons`, `import`, `settings`; wins over the pages the other variables pick |
| `JOHN_SNAPSHOT_SONG=<id>` | open this song (and stop following the newest one) on the Practice page |
| `JOHN_SNAPSHOT_OPEN=a,b` | open: `settings`, `import` (Import song) and `import-audio` open their page (they were windows before #24); `instrument-editor:<id>` (as Settings' Edit) and `range-test` (for my instrument) open their window over the Settings page; `techniques[:<event>]` shows Practice's Techniques card (noteDetails), with that note selected; `instruments` opens the Songs page's *Playing on* popup (my instruments from `settings.json`); `onboarding[:<step>]` shows the first-launch questions on `welcome`, `instruments`, `level`, `rating`, `find-level` or `done` (without it, snapshots skip onboarding: onboarding-first-launch); `find-level[:<score>:...]` starts Find my level for my instrument with made-up excerpt scores (`partial` = a run that stopped early): fewer than the test needs show the banner, enough show the summary (placement-find-my-level) |
| `JOHN_SNAPSHOT_IMPORT=<abc\|file\|photo\|audio>[:<path>]` | the Import page on that source card (#24); the path is an ABC file read into the paste box (`abc`), or the file path field (`file`, `audio`) |
| `JOHN_SNAPSHOT_HOVER=<event>` | moves the fake mouse onto that note: highlight and tooltip as if hovered |
| `JOHN_SNAPSHOT_CURSOR=<event>` | the play-along cursor and the lyric highlight on that event |
| `JOHN_SNAPSHOT_MIC=<Hz,...>` | with `range-test`: the low and high take's pitch (`sungNote()`). Otherwise the Practice page, play-along with the mic "on": the k-th Hz grades the k-th note played (`judgeNote()`, 0 = silence), the last is the "hearing" readout. The real mic is never opened. |
| `JOHN_SNAPSHOT_LEVEL=<rms>[,<peak>]` | the mic "on" with the level meter at this level (RMS, the gate's unit; default gate 0.01) and peak tick (#110). The level and `JOHN_SNAPSHOT_MIC`'s last pitch are fed to `MicHints` as if held 5 s, so the hint is the core's: a pitch just under the gate (within 6 dB) gives *too quiet* (the gate hides the note), over the gate with a pitch shows it heard, without one gives *no note*, anything else "listening...". |
| `JOHN_SNAPSHOT_SECTION=<word>` | the Settings page's section: `instruments` (the default), `sheet`, `sound`, `mic`, `language`, `songs`. With `JOHN_SNAPSHOT_LEVEL` add `JOHN_SNAPSHOT_PAGE=settings` (LEVEL picks Practice). `JOHN_SNAPSHOT_OPEN=add-instrument` opens the Add instrument picker. For several instruments put `"instruments": [...]` in `JOHN_HOME/settings.json` |
| `JOHN_SNAPSHOT_WIDTH=<px>` | the window's width instead of 1400 (at least 320): check narrow windows at 1440, 1024, 760 and 390 (gui-theme-rail-pages) |
| `JOHN_SNAPSHOT_HEIGHT=<px>` | the window's height instead of 900 (at least 320): 844 with `WIDTH=390` is a phone (the Phone mockup) |
| `JOHN_SNAPSHOT_REVIEW=<scores>` | the end-of-run review over Practice (#24), for a made-up wait-for-me run of the open song (every 9th note wrong, every 13th an octave off, every 6th held short) built with `summarize()`; the comma-separated values are the last scores before it, oldest first (best = the highest), so `72,80` shows "New best", and a word like `first` shows a first run; `partial` adds the partial-run line (not counted, no stars), `low` makes the run score about 30% (two notes in three wrong). With the rating on and a rating for the instrument in JOHN_HOME (#133) the run is rated for real (`showReview()` calls `rateRun()`, not saved), so the rating box follows from `progress.json`'s `r`/`rd` and the song: a rank-up from `r` just under a rank floor on a song at your level, a zero-delta reason from a song 150+ below (81%) or above (with `low`). The count and rank-up run on real time: use `JOHN_SNAPSHOT_FRAMES=400` for the end state (frame rate varies; ~125 catches the rank-up glow) |
| `JOHN_SNAPSHOT_FRAMES=<n>` | write frame n instead of 5 (worker threads, auto-resizing windows) |

Event indexes are positions in the song's `events` array (`get_song`, or the JSON).

## Why
Snapshot mode can't click, so PRs #95, #96 and #98 patched the code to open windows, hover or fake the mic. The real mouse used to leak in: the hover highlight and tooltip followed wherever the cursor was, so two runs differed (#101). In snapshot mode the GLFW backend's input callbacks are not installed and every frame overrides the polled cursor (`io.AddMousePosEvent`), so the same command gives a byte-identical `.tga` (same data folder path: it is printed in the image) and no variable means the same image as before.

## How to apply
- A page: `snap.sh s.png JOHN_SNAPSHOT_PAGE=settings` (or `OPEN=settings`). Import song / audio: `PAGE=import` (desktop shows both). Light theme: `{"light": true}` in `JOHN_HOME/settings.json`. Check pages at 1440, 1024, 760 and 390 px (`JOHN_SNAPSHOT_WIDTH`; 390 with `JOHN_SNAPSHOT_HEIGHT=844`). Snapshots are at the screen's scale (780 x 1688 px for 390 x 844 on a Retina Mac).
- Instrument editor: put a profile in `<home>/instruments/<id>.json` (instrument-profile-files), then `JOHN_HOME=<home> JOHN_SNAPSHOT_OPEN=settings,instrument-editor:<id>`.
- Find my range: a home whose `settings.json` is `{"instrument":"voice-alto"}`, then `JOHN_HOME=<home> JOHN_SNAPSHOT_OPEN=range-test JOHN_SNAPSHOT_MIC=174.6,698.5` (F3, F5). States reached only by Sing or Save (listening, errors) still need a local patch.
- Tooltip: `JOHN_SNAPSHOT_SONG=the-silver-spear JOHN_SNAPSHOT_HOVER=6`. Lyric highlight: `JOHN_SNAPSHOT_SONG=down-by-the-sally-gardens JOHN_SNAPSHOT_CURSOR=11`.
- Play-along marks: `JOHN_SNAPSHOT_SONG=the-silver-spear JOHN_SNAPSHOT_MIC=440,370,440,880,440,466,0,494`.
- Mic meter and hints: `JOHN_SNAPSHOT_LEVEL=0.006,0.008 JOHN_SNAPSHOT_MIC=880` (too quiet), `=0.05,0.08 JOHN_SNAPSHOT_MIC=880` (heard), `=0.05,0.08` (no note).
- Practice page (#24): `JOHN_SNAPSHOT_PAGE=practice JOHN_SNAPSHOT_SONG=down-by-the-sally-gardens JOHN_SNAPSHOT_MIC=587,659,740,659,587,659,1480,880,880,880,1175,880,740 JOHN_SNAPSHOT_LEVEL=0.05,0.08 JOHN_SNAPSHOT_CURSOR=17` (play along: graded notes, the coach's tips and accuracy, the Hearing card in tune). `JOHN_SNAPSHOT_LEVEL` alone keeps Wait for me (the Hold it bar, Pause on the button), since `JOHN_SNAPSHOT_MIC` switches to Play along. The review: `JOHN_SNAPSHOT_REVIEW=72,80`. The More menu is a popup and has no hook (check it with a local `ImGui::OpenPopup("more")`).
- Other settings (language, theme, hints off, my instrument): write them in `<home>/settings.json` and pass `JOHN_HOME`.
- Prove a change leaves an image unchanged with `cmp` on the two `.tga` files; for a real difference, `magick compare -metric AE a.png b.png diff.png`. Don't crop with `sips -c`: its offsets picked the wrong region.
- A new window or state worth snapshotting gets its own word or variable in `snapSetup()`/`snapFrame()`, plus a line here, rather than a patch. Only hook points go in other `gui_*.cpp` files (like `App::snapHover` in `drawPaper()`).
