---
title: Delete all my data removes a fixed list of John's files - a new file in the data folder must join that list
tags: [data, settings, web, reset, songs]
---

# Delete all my data: a fixed list of files

## Context
Adding a new file or folder under `dataDir()` (like `progress.json` or `tracks/` were), or touching `deleteAllData()` in `src/settings.cpp` or its Settings card (`deleteAllCard()`, `resetApp()` in `src/gui_settings.cpp`), #127.

## Rule
`deleteAllData()` removes only names it knows: `songs/`, `instruments/`, `tracks/`, `settings.json`, `progress.json`, `progress.bad.json`, `techniques.json` and every `*-installed.txt` marker. A new file John writes in the data folder gets its name added there and to the `delete_all_data` test in `tests/core/settings.cpp`. Then it calls `installBundledSongs()` (lessons, plus `/demo` on the web; the same call `main()` of both executables makes) and persists to IndexedDB once. The GUI then runs `resetApp()`: stops playback and the mic, closes the song, reloads settings and progress from the now-empty files and lets `poll()` read songs and instruments again. A new piece of `App` state that is saved to disk (like `progress`) must be reset there too, or the main loop writes the old values back.

## Why
`JOHN_HOME` can point anywhere, even a folder with the user's other files, so deleting the whole folder is not safe. The markers must go, or `installSongs()` treats the lessons as deleted by the user and doesn't bring them back.

## How to apply
Check the reset with `scripts/snap.sh out.png JOHN_SNAPSHOT_OPEN=delete-all` (the confirmation) and the core test; the reset itself needs a click in the real app.
