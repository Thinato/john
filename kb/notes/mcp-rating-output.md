---
title: MCP list_songs and analyze_song show the song rating always, the player's rating and challenge only when the rating is on
tags: [mcp, rating, songs]
---

# Rating in list_songs and analyze_song

## Context
#136, part of the skill rating (#129). `src/mcp_songs.cpp`, smoke checks in `tests/mcp/songs/` (`rating.sh` for the rating-on case).

## Rule
A song's rating (`songRating(song, instrument)`, for the instrument asked about) is always shown. The player's rating, rank and each song's challenge show only when `Settings::rating` is on AND `Progress::ratings` has an entry for that instrument id (`myRating()`). Output is English: the MCP server never calls `setLanguage`.

## Why
Same rule as the GUI: rating off or unrated instrument means no rating elements. The song rating itself is a fact about the notes, so it is not hidden.

## How to apply
- Keep the `Rating*` from `myRating(prog, in)` only while `prog` is alive: pass a named `Progress`, never `loadProgress()` directly (it dangles).
- A scenario that needs the rating on writes `settings.json` and `progress.json` into `$JOHN_HOME` at its top.
