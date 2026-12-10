# Songs and Import song

How songs get into John, where they are kept, and the lessons that come with it.

## Finding your way

The rail on the left switches between John's pages:

- **Home**: a greeting, Continue with the song you opened last (or lesson 1), your practice streak and this week, the next lesson on your path, and recent songs with their best score. With the skill rating on (Settings), *Your rating* adds a card per instrument you have a rating for (the one you practise first): the rank in its colour, the number, *Provisional* while it is still settling, and a bar to the next rank. Beside it (under it on a phone) a chart of your rating over time for the instrument you practise, one point per day you played a whole song, over faint bands for the ranks. *For you* then suggests up to three songs that fit your instrument near your rating, tagged *Your level* or *Challenge*; click one to practise it.
- **Songs**: the song list, grouped by level (folder), with your best score, how the song fits your instrument and when you last played it. Search by title, key or time signature, filter by level, sort by level, recently played, best score or title. Click a song to see its details on the right: how it fits, key, time, tempo, its range against your instrument's, your last scores, notes and techniques. Double-click it or press the green button (*Start learning*, *Practise*, *Practise in G* for a song that fits only in another key, *Open anyway* for one that doesn't fit) to play it. The pencil button edits its folder, what it was written for and the key it plays in; the ... button has *Follow agent* and the data folder (on the web, the desktop app). *Playing on* switches between your instruments (Settings → My instruments). With the skill rating on (Settings) and a rating for the instrument you play, each song also shows its rating and a tag against yours: *Easy for you* (150 or more below), *Your level* (within 150), *Challenge* (150 to 400 above) or *Too hard* (more than 400 above); on a phone only the tag. The **For you** chip keeps the *Your level* and *Challenge* songs, nearest to your rating first, and Sort adds *Rating, easiest first* and *Rating, hardest first*. The details show "Rating 1180 · Challenge" and the score your rating predicts ("About 62% expected at your level"). The rating is the song's at full speed; slowing it down or Wait for me lowers what a run counts against (see Practice). With the rating off, none of this shows.
- **Practice**: the sheet, with Play, the mic, the sheet options (hints, zoom), the selected note's techniques and the legend.
- **Lessons**: the course in units, as a path of round nodes with stars (60, 80 and 95% of notes in tune earn 1, 2 and 3). Click a lesson for its notes, new fingerings, skills and goals, then Start lesson.
- **Import**: add a song from ABC text, a file, a photo or PDF (web), or a recording (desktop).
- **Settings**: at the bottom of the rail.

### Narrow windows and phones

John fits a narrow window, a tablet or a phone (the web version too). In a window narrower than 960 px the right-hand panels move under the main column: on **Songs** and **Lessons** the selected song's or lesson's details open right under it in the list; **Import** puts *About the song* under the steps; **Settings** shows its sections as a row of buttons above the section; **Practice** keeps the sheet full width, with a compact coach strip (the note to play, what the mic hears, the accuracy) between the sheet and the transport, and the coach's tips under the transport. Below 760 px (a phone) the rail becomes a tab bar along the bottom, the page titles and Practice's header get smaller, and the transport puts the modes on top, then Play with the metronome beside it, then the tempo and the mic; the sound John plays with moves into **More**.

## Import song

The **Import** page works in three steps: *1 · Where is the song?* (four cards), *2* the panel of the card you picked, and *3 · About the song* on the right, with the button that does it. No agent needed.

- *Paste ABC*: paste ABC notation (from thesession.org, abcnotation.com, ...) and press *Import*. Under the box John says how it reads, and on the right whether it fits your instrument.
- *Sheet music file*: an `.abc` file or a MusicXML score (`.musicxml`, `.xml` or zipped `.mxl`, as MuseScore, Finale, Sibelius and flat.io export it). On the web, *Choose a file* imports it at once. On the desktop, type the file's path or drop it on the window (that fills the path in), then press *Import*.
- *Photo or PDF* (web only) and *Recording* (desktop only, see [Transcription](transcription.md)) are the other two cards; the one that isn't available shows greyed out or is hidden.
- At the bottom, *Or ask an AI assistant* explains that agents can add songs through the MCP server, and *How to connect* opens [docs/mcp-tools.md](mcp-tools.md) on GitHub (on the desktop it copies the link).

On the right, pick the instrument the sheet is for (*Written for*, with the whistle or harmonica key) and the *Folder* (Unsorted by default). It starts on the Settings instrument and is remembered until you close John. The *Title* is read from the tune and shown, not edited.

What you get:

- Every ABC tune (`X:`) becomes a song in *Unsorted* for that instrument.
- If many notes fall outside the instrument's range, John suggests *Play in key* (see [Instruments](instruments.md#play-a-song-in-another-key)).
- A MusicXML score becomes one song, from its first part and voice. Chords are reduced to the top note.
- Lyrics are shown under the notes: ABC `w:` and MusicXML `<lyric>`, first verse.
- With one song and nothing to report, it opens in Practice. Otherwise the page stays and lists the warnings, with *Open in Practice*.

The ABC reader understands thesession.org tune bodies, grace notes as cuts and taps, `!decorations!`, tuplets, voltas and `w:` lyrics.

## Images and PDFs (web only for now)

On the web, the *Photo or PDF* card (*Choose a file*) also takes a photo, scan or PDF of sheet music: PNG, JPG, WebP, and HEIC where the browser opens it.

- A music reader that runs in the browser reads every page in order into one song: [copisteria](https://github.com/kobimusic/copisteria) with the copista-2m model.
- The image never leaves the device.
- The first time, it downloads about 22 MB, with a progress bar and *Cancel*. The browser keeps it afterwards.
- The first page is shown next to the sheet (*Show the original image*), so you can compare.
- Clean printed scores read best. Photos and handwriting read worse.
- Small scans are enlarged 2x before reading.
- Sometimes only the first line comes out without the key signature of the rest. Then John gives it that key and says so.

How the reader is built and licensed: see [Web version](web.md#the-image-reader).

## Folders

Songs are grouped into folders: Lessons, Beginner, Intermediate, Advanced, or any name. The agent files new songs by difficulty. You can move a song with the Folder picker (the pencil button on the Songs page).

## Where songs are kept

On the desktop, songs live in `~/Documents/John/songs/*.json`. On Windows that is `%USERPROFILE%\Documents\John`. Set `JOHN_HOME` to use another folder.

Other files in the same folder:

- Songs made with Import audio keep their pitch track in `tracks/<id>.json`, next to `songs/` (see [Transcription](transcription.md)).
- Custom techniques: `~/Documents/John/techniques.json`.
- Settings: `~/Documents/John/settings.json`.
- Your own instruments: `~/Documents/John/instruments/` (see [Instruments](instruments.md#custom-instruments)).

On the web, songs are kept in the browser (see [Web version](web.md)).

## Lessons

`lessons/` holds a beginner course for the D whistle. John installs it into your song list the first time it runs. Delete a lesson and it stays deleted. Each lesson has comments on the notes explaining what to practise:

1. **Breath and tongue**: long tones, tonguing, slurring (low octave)
2. **First high notes**: octave jumps on G, A and B, the easiest second-octave notes
3. **High F#, E and D**: the harder bottom-hand high notes
4. **Across the break**: the two-octave scale and the C# to high D move
5. **Ode to Joy**: Beethoven, almost entirely in the high octave
6. **Cuts**: the core Irish ornament, in both octaves
7. **Amazing Grace**: slides, vibrato and breathing in a slow air
8. **John's Air**: an original piece that combines all of the above

Lessons 5 and 7 are public-domain tunes. The rest are original exercises.

## Starter songs

`demo/` holds a dozen traditional and public-domain tunes in three folders, Beginner, Intermediate and Advanced, on the desktop and on the web. They are installed with the lessons, the same way: delete one and it stays deleted, and copies you haven't changed are updated with John. With the skill rating on, they give *Find my level* and *For you* songs above the lessons.

The lessons and the starter songs also come in Portuguese: see [Settings and languages](settings-and-languages.md#translated-songs).
