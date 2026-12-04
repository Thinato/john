---
title: The look lives in gui_theme.cpp (palettes, Nunito, Lucide icons, widgets, the rail); each page is one entry function in its own gui_*.cpp
tags: [gui, theme, fonts, icons, widgets, pages, rail, imgui, snapshot, redesign]
---

# Theme module, rail and pages (#24)

## Context
Changing colours, fonts, spacing or a shared widget in the viewer, adding a page to the left rail, or drawing a card or a 3D button in any `src/gui_*.cpp`. Built in #24 phase 0a from the approved mockups (Tokens: rail, ground, panel, raised, paper surfaces; go green, octave, wrong, gold feedback).

## Rule
Colours come from `pal()` (the `Palette` of the current theme, dark or light; `applyTheme()` follows `Settings::light`), never from hard-coded `IM_COL32`; the score stays paper with ink in both themes. Fonts: `font(SemiBold|ExtraBold|Black)` with `ImGui::PushFont(font(Black), 30)`; `gText` is Nunito SemiBold, ImGui's default. Shared widgets are declared in `gui.hpp` and defined once in `gui_theme.cpp`: `primaryButton` (one per screen), `secondaryButton`, `iconButton`, `segmented`, `chip`, `toggle`, `beginCard`/`endCard`, `sectionLabel`, `pageTitle`, `icon`/`drawIcon` (Lucide names, listed in `ICONS`). Pages: `App::page` is a `Screen` (not `Page`: `gui_score.cpp` has a `struct Page`); `main()` draws `rail(a)` then calls the one page function (`homePage`, `songsPage`, `practicePage`, `lessonsPage`, `importPage`, `settingsPage`). `practice(a, id)` opens a song and goes to Practice.

## Why
Phase 1 agents redo each page in parallel, so each page body stays in its own file (Songs and the selected note's panel in `gui_panels.cpp`, Practice in `gui_practice.cpp`, score in `gui_score.cpp`, Settings in `gui_settings.cpp`, Import in `gui_import.cpp`, Home in `gui_home.cpp`, Lessons in `gui_lessons.cpp`) and only the look is shared. ImGui pitfalls met on the way: a child window's background is painted into the parent's draw list, so a card's drop shadow drawn after `EndChild()` covered the card (`beginCard()` now draws it first, with the size `endCard()` stored last frame); `PushItemWidth()` is per window, so push it inside each card; ImGui 1.92 colours a ticked checkbox with `ImGuiCol_CheckboxSelectedBg` (it was blue until set). Google Fonts ships Nunito only as a variable font, which ImGui can't instance, so `CMakeLists.txt` downloads static TTFs from the upstream repo at a pinned commit. Neither Nunito nor Noto Sans has ♭ ♮ ♯: they are merged from Bravura (`GlyphRanges` 0x266D-0x266F, scaled up because Bravura's em is a fraction of its line height).

## How to apply
- A new colour role: a `Palette` field set in both `DARK` and `LIGHT`. Blue (`info` on `infoTint`: "in another key", Intermediate, the mockups' #9FD0F2 on #2C3E4E) is one already; a shade between two roles is `mix(a, b, t)`, not a new hex. A new icon: its code point from lucide-static's `font/info.json` at the version `LUCIDE_VERSION` pins, added to `ICONS`; a new Lucide version can renumber them, so recheck every entry.
- A new page: a `Screen` value, its word in `PAGES` (`gui_main.cpp`, the `JOHN_SNAPSHOT_PAGE` names), its `case` in `main()`, a rail item in `rail()`, its function declared in `gui.hpp` and defined in its own `gui_<page>.cpp` (plus the `john` sources in `CMakeLists.txt`).
- Work a page needs on every frame whatever page is shown (dropped files, the image reader, the transcription future) goes in a poll function called from `main()`, like `importPoll()`, not in the page function, which only runs while it is shown.
- Custom widgets use `press()`/`pressAt()` (`ItemAdd` + `ButtonBehavior` + `RenderNavCursor`) so Tab and arrows reach them; draw-list colours go through `col()` so `BeginDisabled()` fades them.
- New font files: a `john_font(...)` line with its sha256 (preloaded on the web through `UI_FONTS`) and the Package step of `release.yml` (see release-package-and-pages-deploy).
- Snapshot any page with `scripts/snap.sh out.png JOHN_SNAPSHOT_PAGE=<home|songs|practice|lessons|import|settings>`, and check both themes (`{"light": true}` in `JOHN_HOME/settings.json`) at 1440 and 1024 px (gui-snapshot-convert-full-image).
