# Settings and languages

## First launch

The first time John opens, it asks three quick questions before showing the pages:

1. **Which instruments do you play?** Pick one or more (at least one). If you used John before, your instruments are already ticked.
2. **How confident are you?** For each instrument: *Just starting*, *I know the basics*, *I play songs comfortably* or *I'm advanced*.
3. **Want a skill rating?** A number and a rank for each instrument, like in chess, moved by every whole song you play. *Yes, rate me* or *No thanks*.

With the rating on and a mic available, one optional screen follows: **Find your level?** Each instrument shows where it starts and a *Find my level* button that opens the placement test (see [Find my level](practice-and-mic.md#find-my-level)). When the test ends, John comes back here with the new rating (*Test again* runs it again); once every instrument has been tested it goes on by itself. *Next* skips it.

*Start playing* saves your instruments (the one you practise stays the same if you kept it, otherwise it is the first one you picked) and goes to Home. With the rating on, each instrument starts at the rating of its level: 400, 800, 1200 or 1500 (an instrument that already has a rating keeps it). *Back* goes to the previous question; *Skip*, on any question, keeps the settings as they were and leaves the skill rating off. Everything can be changed later in Settings. *Delete all my data* brings these questions back.

## Settings

**Settings** is the page at the bottom of the rail on the left. A list of sections on the left picks what the right side shows (in a narrow window, a row of buttons above it):

- **My instruments**: a card for each instrument you play, with "N of M songs fit". Click a card to practise with that instrument (the one marked PRACTISING decides the song list, the fingering charts and the grading). The whistle and the harmonica cards have their key; voices have *Find my range*; your own instruments have *Edit* (and *Delete* inside the editor); *Remove* takes an instrument off the list (one always stays). *Add instrument* opens a picker with John's instruments, your own, and *Create your own* (see [Instruments](instruments.md#custom-instruments)). Under the cards, *Skill rating* turns the rating on or off (off hides it everywhere; the ratings are kept); while it is on, each instrument shows its rank and rating, and one without a rating yet has *Choose your level* to start it; a rated one has *Find my level* (only with a mic), the placement test, which comes back here when it ends;
- **Sheet music**: a preview bar, and fingering charts, lyrics, every technique mark, note names (C D E or Do Re Mi), in Portuguese key names ("Ré maior" or "D maior"), the size of the score and the light or dark theme;
- **Sound and metronome**: playback sound, volume, metronome, count-in and the tempo for songs without one;
- **Microphone**: the level meter (press *Listen*; click or drag on it to move the noise gate, *Auto* sets it from your room), how close counts as in tune (cents) and the mic and speaker delay;
- **Language**: the language and the note names;
- **Your songs**: the data folder (with *Open folder* on the desktop), *Show every song* in the song list, and *Delete all my data*.

*Delete all my data* starts over as on a first launch, after asking: it empties the data folder (your songs, scores and practice days, skill ratings, settings, custom instruments and techniques, and any other file in it), installs the lessons (and, on the web, the starter songs) again and asks the first-launch questions again. It can't be undone. If `JOHN_HOME` points at your home folder or a drive's root, it refuses and deletes nothing. On the desktop the MCP server uses the same folder, so the agent sees the reset too.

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
