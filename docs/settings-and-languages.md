# Settings and languages

## Settings

**Settings** is the page at the bottom of the rail on the left. A list of sections on the left picks what the right side shows (in a narrow window, a row of buttons above it):

- **My instruments**: a card for each instrument you play, with "N of M songs fit". Click a card to practise with that instrument (the one marked PRACTISING decides the song list, the fingering charts and the grading). The whistle and the harmonica cards have their key; voices have *Find my range*; your own instruments have *Edit* (and *Delete* inside the editor); *Remove* takes an instrument off the list (one always stays). *Add instrument* opens a picker with John's instruments, your own, and *Create your own* (see [Instruments](instruments.md#custom-instruments));
- **Sheet music**: a preview bar, and fingering charts, lyrics, every technique mark, note names (C D E or Do Re Mi), in Portuguese key names ("Ré maior" or "D maior"), the size of the score and the light or dark theme;
- **Sound and metronome**: playback sound, volume, metronome, count-in and the tempo for songs without one;
- **Microphone**: the level meter (press *Listen*; click or drag on it to move the noise gate, *Auto* sets it from your room), how close counts as in tune (cents) and the mic and speaker delay;
- **Language**: the language and the note names;
- **Your songs**: the data folder (with *Open folder* on the desktop), *Show every song* in the song list, and *Delete all my data*.

*Delete all my data* starts over as on a first launch, after asking: it deletes your songs, scores and practice days, settings, custom instruments and techniques, then installs the lessons (and, on the web, the starter songs) again. It can't be undone. Only John's own files go: anything else you put in the data folder stays. On the desktop the MCP server uses the same folder, so the agent sees the reset too.

Changes apply at once and are kept between sessions. The controls on the Practice page (hints, zoom, sound, metronome, volume, tolerance) change the same settings.

On the desktop, settings are kept in `~/Documents/John/settings.json`. On the web, in the browser.

## Languages

The viewer speaks English and Brazilian Portuguese. Pick one in Settings.

By default, it follows the system language:

- `LANG` / `LC_ALL`;
- on macOS, when those are empty (as for an app started from Finder): the first language in System Settings > Language & Region;
- on Windows, when those are empty: the Windows display language;
- on the web: the browser's language.

The MCP server and the agent's tools always answer in English.

Translations are in `i18n/<language>/`: one folder per language, with a file per area, mapping each English text to its translation. To add a language, add a folder (see [i18n-translate-viewer-text.md](../kb/notes/i18n-translate-viewer-text.md)).

## Translated songs

The lessons and the starter songs carry their own Portuguese title, notes and comments (an `"i18n"` map inside each song file). They are shown when the viewer is in Portuguese.

- Lessons installed before this was added are your own copies, and stay in English.
- New installs and new browsers get the translations.
- Your own songs, and anything the agent writes, stay in the language they were written in.
