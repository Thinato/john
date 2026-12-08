# Practice: playback and the mic

John can play a tune for you, and listen while you play it.

## The Practice page

The top shows where the song lives (*Songs › Beginner*: click *Songs* to go back), its title, key, meter and level. On the right, **Techniques** opens the selected note's techniques and comment in the side panel (click a note on the sheet, then tick techniques or write a comment), and **More** (the three dots) holds the rest: volume, *Melody*, *Count-in*, the mic's tolerance, noise gate and latency, the sheet options (instrument hints, show all marks, lyrics, zoom) and *Reset marks*.

Under the sheet, the transport card has, from left to right (it wraps onto more rows in a narrow window; on a phone the modes go on top and the sound button moves into **More**, see [narrow windows and phones](songs-and-import.md#narrow-windows-and-phones)):

- **Back to the start**: clears the marks and goes back to the first note.
- **Play / Pause** (or Space). What it does depends on the mode next to it.
- The mode: **Wait for me** (the mic listens and the cursor waits on each note until you play it in tune), **Play along** (John plays the tune and grades you as it goes) or **Listen** (John plays the tune, the mic stays off).
- The tempo: **−** and **+** change it by 5 BPM, even while playing.
- **Metronome**, on or off.
- The sound button ("D whistle sound") opens the list of voices John can play the tune with. The notes and the pitch stay the same.
- The mic: its on/off button, the level meter with the noise gate, and **Auto** (see below).

## Play

In *Listen* and *Play along*, a synthesized voice of your instrument (Settings → My instrument) plays the tune:

- in the octave your instrument would sound in;
- in performance order, through repeats and endings;
- with its cuts, rolls, slides, vibrato and breaths.

A one-bar count-in comes first (turn it off in More or in Settings). Playback starts from the selected note.

Singing voices have no synth of their own: see [Instruments](instruments.md#singing-voices).

## The sheet

The sheet sits on a paper card, in both the dark and light themes. Its top row shows the bar you are on ("Bar 3 of 16"), a bar showing how far into the song you are, and the time so far and the whole song's time at the current tempo. On the right you choose how much of the sheet to show:

- **1 line**: only the line you are playing. It moves on to the next line as you play.
- **3 lines**: that line and the next two.
- **Whole song**: every line, scrolling inside the card. The line being played scrolls into view.

On the notes:

- Graded notes turn green when in tune and orange when in the wrong octave. A wrong note gets a red square head. The note you are on has a green column.
- In *Wait for me*, a small bar under each note shows how long you held it. The track is the note's written length. The bar is green when you held it within 15% of that length and orange when it was too short or too long. Hover it to read, for example, "A bit short" and "Held ¾ of 1 beat."
- Hover a technique mark (a cut, a roll, a breath...) to see its name and what it means.

## Mic and the coach panel

Each Play starts a new run and clears the marks of the last one. **Wait for me** listens from the selected note: the cursor waits on each note until you play it in tune. A different note held for a quarter of a second first counts as wrong (or as the wrong octave), even after you then play it right. John also measures how long you hold each note: from when it is first heard right until the mic stops hearing it or hears another note. The cursor stays on a note while you hold it. **Play along** grades each note while the backing plays. Green is right, red is wrong, orange is the wrong octave. Use headphones, or turn off *Melody* in More and keep the metronome, so the mic doesn't hear the backing.

The panel on the right follows you:

- At the top, your practice streak (days in a row with a played run) and the accuracy of the run so far (notes in tune).
- **Play now**: the note to play, big, with its fingering chart (on the tin whistle), its octave and lyric, and the next two notes.
- **Hearing**: the note the mic hears, how far off it is in cents on a meter from −50 to +50 (the green band is the tolerance), and whether it is in tune, a bit sharp or flat, an octave off or a wrong note. In *Wait for me*, **Hold it** shows how many beats you have held the note against its written length ("1 of 1½ beats").
- **Coach**: up to three tips from the run so far, for example which hole to lift for a wrong note, blowing softer for an octave jump, or keeping long notes going.

### The review

When the song ends, or you press Pause after playing some notes, John saves the score (the % of notes in tune, per song and instrument) and shows the review: stars (60, 80 and 95%), the score, your best score and the change since last time, how many notes were in tune, an octave off or wrong (and *not heard*, if some were missed), and in *Wait for me* how many were held too short or too long. Below come the bars, coloured by how well they went (click one to practise from it), and the coach's tips. **Try again** starts the same run again, **Practise bar N** starts at the first bar that went badly, and **Back to songs** returns to the song list.

With the skill rating on (Settings) and a rating for your instrument, the review also shows your rating: it counts from the old number to the new one, with the change in green (+) or red (−), your rank in its colour, and *provisional* while John is still unsure of your level. The run counts against the song's rating on your instrument, lowered when you slowed the tempo or used *Wait for me*. When it didn't move, one line says why: the song is well below your level, it was too hard to count against you, or simply no change this run. A partial run says *Partial run: rating unchanged*, and *Listen* runs (mic off) never count. Crossing into a higher rank shows a short moment in the review (the rank badge grows in with a glow and "You reached Player!"); the buttons work throughout. A lower rank is shown quietly. With the rating off, the review shows nothing about it.

### Find my level

An optional placement test for the skill rating, from the first-launch questions or Settings → My instruments (*Find my level*, shown only when there is a mic: on the web, when the browser can ask for one). It plays up to three short excerpts, the first 8 bars of a lesson or demo song that fits your instrument as written, in *Play along* at the song's tempo. A banner over Practice says *Find my level · 2 of 3 · D whistle*. Nothing listens until you press **Play** on each excerpt; the backing stops at the end of bar 8 and the run ends there. The first excerpt is the song nearest your rating; after 80% or more the next one is about 300 harder, under 50% about 300 easier, otherwise one near your new rating. When there is no harder (or easier) song left, the test ends early, and the summary says *No more songs to try at this level*. The test is offered only when at least one of those songs is within 300 of your rating: further away, a song is too easy to raise it or too hard to lower it. Otherwise the first-launch screen says *Not enough songs at your level to test yet* instead of the button, and in Settings the button is greyed out with that line as its tooltip (likely on the desktop for a strong player, where only the lessons are bundled). Each excerpt moves the rating like a normal run, starting from a very unsure rating, so it moves a lot. A run that stops before bar 8 doesn't count: play it again. No review shows between excerpts, and the excerpts don't count as scores of their songs.

At the end a summary shows the rating before and after, your rank and each excerpt's score. **Done** saves the new rating and goes back to where you started (the first-launch questions or Settings). **Skip** on the banner, or leaving Practice, stops the test and keeps your rating as it was.

### Level meter and noise gate

While the mic is on, the meter in the transport card shows how loud the mic hears you (dB scale, louder to the right). Grey is under the noise gate and is ignored; green is above it and gets listened to. The white marker is the gate: click or drag on the meter to move it (it is the same setting as Settings > Noise gate). **Auto** listens to about a second of room noise and puts the gate just above it, so stay quiet while it measures (click it again to cancel). The gate goes from -60 to -20 dB; the right third of the meter is the loud range.

When no note is heard, the *Hearing* card says why instead of only "listening...":

- *too quiet*: John hears notes just under the marker and throws them away. Drag the marker left, or raise the input volume in your system's sound settings.
- *sound, but no note in the range of* your instrument: the sound passes the gate, but has no pitch in the range John listens for, which follows *My instrument* (a D whistle only listens from about 470 Hz up, so singing or a violin's low strings are not heard). It may also be other sounds (talking, a TV); otherwise check My instrument in Settings.

The mic expects the octave your instrument sounds in, and accepts any octave for a singing voice (see [Instruments](instruments.md)).

On macOS, the first time you turn on the mic, the system asks to allow microphone access for the app you launched `john` from (Terminal, iTerm, ...). On the web, the mic needs `localhost` or HTTPS (see [Web version](web.md)).
