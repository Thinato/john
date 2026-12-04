---
title: A new setting is one Settings field, its name in the JSON macro in settings.cpp, and one line in settingsPage
tags: [settings, gui, mcp, storage, preferences]
---

# Adding a setting (settings.json)

## Context
Adding or changing a user preference (#18): `struct Settings` in `src/settings.hpp`, `loadSettings()`/`saveSettings()` in `src/settings.cpp`, `settingsPage()` in `src/gui_settings.cpp` and `App::set` in `src/gui.hpp`.

## Rule
Add the field with its default to `Settings`, add its name to the `NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT` list next to `loadSettings()`, and add one widget line to `settingsPage()` (in its section's card; `toggle()` for a bool). The GUI reads and edits `a.set.<field>` directly; the main loop saves `a.set` whenever it differs from `a.saved` and no widget is being dragged, so there is no per-setting save code. The MCP server calls `loadSettings()` itself (today only `import_abc`, for the default instrument).

## Why
The macro gives missing keys their default and ignores unknown keys. Any parse or type error (garbage file, `"hints": "yes"`) makes `loadSettings()` return all defaults, as the issue asked. After parsing it repairs values the GUI could misbehave on: an unknown `sound`, a bad `harp` or `whistle` key, and zoom, tempo and volume outside the slider ranges. An unknown `instrument` id is kept on purpose (#85): a custom instrument's file may be broken or missing for a while, so readers fall back to the D whistle (`myInstrument()`, the MCP server's `argsOrSettings()`) and only `deleteInstrument()` resets it.

## How to apply
A field holding a `SOUNDS` id, or a number that layout or audio divides by, needs a repair line in `loadSettings()` too (an instrument id instead needs a fallback where it is read, see instrument-profile-files), and the `settings_file` test in `tests/core/settings.cpp` should cover it. A control in the main window for the same preference must edit `a.set.<field>`, not a copy, or the two drift apart (Practice's hints/zoom, transport sound/metronome/volume/tolerance and the *Reset marks* right-click popup all do). Values that live in the `Audio` object (metronome, volume) are copied from `a.set` once per frame in `main()`. The theme is applied in `main()` (`applyTheme()`) when `a.set.light` changes. To snapshot the Settings page, `scripts/snap.sh s.png JOHN_SNAPSHOT_PAGE=settings`; other values can be put in `JOHN_HOME/settings.json` with no rebuild. A setting that replaces or extends an old one is migrated in `loadSettings()` by checking whether the file has the new key (the macro can't tell a missing key from a default): `instruments` (#24) becomes `{instrument}` when missing, and loading always puts `instrument` (the one being practised) in the list, so a GUI that changes `instrument` should add it to `instruments` too or the next load does it.

My instruments (#24): `a.set.instruments` is the list of cards, always holding `a.set.instrument`. Go through `practise(a, id)` to switch (it adds the id to the list); the editor adds a newly created instrument, Find my range adds `my-voice`, deleting a custom instrument from the editor takes it off the list. The "N of M songs fit" per card is `fitOf()` (loads the songs, cached until the songs, catalog or list change). The mic section's meter is its own small copy of Practice's `levelMeter` (it is `static` in `gui_practice.cpp`) and needs a song open for `practiceUpdate()` to feed `a.level`.
