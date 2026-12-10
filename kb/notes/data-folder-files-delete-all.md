---
title: Delete all my data empties the whole data folder, except a home folder or a drive root, and resets App state
tags: [data, settings, web, reset, songs, rating]
---

# Delete all my data: the whole folder

## Context
Adding a new file or folder under `dataDir()`, new `App` state that is saved to disk or drives a flow, or touching `deleteAllData()` in `src/settings.cpp` or its Settings card (`deleteAllCard()`, `resetApp()` in `src/gui_settings.cpp`), #127, #148.

## Rule
`deleteAllData()` removes every entry in the data folder, files John doesn't know included (#148). The user said it "should literally delete all user's data": the skill ratings (`progress.json`), the `onboarded` flag (`settings.json`) and anything added later go with no list to keep up. It refuses (returns false, deletes nothing) when the folder is the home folder or a drive's root. Then it calls `installBundledSongs()` (lessons, plus `/demo` on the web) and persists to IndexedDB once. The GUI then runs `resetApp()`: stops playback and the mic, closes the song, reloads settings and progress, clears the run's rating change and Find my level (`a.place`), and lets `poll()` read songs and instruments again. With `onboarded` false, onboarding starts again by itself. A new piece of `App` state that is saved to disk or belongs to a flow must be reset there too, or the main loop writes the old values back.

## Why
`JOHN_HOME` can point anywhere. The guard stops the worst case (the home folder or `/`), and the default `~/Documents/John` and the web's `/john` hold only John's files. The `*-installed.txt` markers go too, so `installSongs()` brings the lessons back instead of treating them as deleted by the user.

## How to apply
Check the reset with `scripts/snap.sh out.png JOHN_SNAPSHOT_OPEN=delete-all` (the confirmation) and the `delete_all_data` core test, which also covers the home folder guard. The reset itself needs a click in the real app.
