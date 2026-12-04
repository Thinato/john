# Practice: playback and the mic

John can play a tune for you, and listen while you play it.

## Play

Press **Play** (or Space). A synthesized voice of your instrument (Settings → My instrument) plays the tune:

- in the octave your instrument would sound in;
- in performance order, through repeats and endings;
- with its cuts, rolls, slides, vibrato and breaths.

More controls:

- The *sound* menu switches to another instrument's voice. The notes and the pitch stay the same.
- A one-bar count-in comes first. You can turn it off in Settings.
- You can add a metronome.
- The tempo slider changes the speed, even while playing.
- Playback starts from the selected note.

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

## Mic

Turn on **Mic** for a live tuner. It shows the note you play, how far off it is in cents, and its fingering.

- **Wait for me**: the cursor waits on each note until you play it in tune.
- **Play along**: John grades each note while the backing plays. Green is right, red is wrong, orange is the wrong octave. Use headphones, or untick *Melody* and keep the metronome, so the mic doesn't hear the backing.
- Right-click *Reset marks* to set the mic noise gate and latency. They are also in Settings.

### Level meter and noise gate

While the mic is on, a meter next to the *Mic* button shows how loud the mic hears you (dB scale, louder to the right). Grey is under the noise gate and is ignored; green is above it and gets listened to. The white marker is the gate: click or drag on the meter to move it (it is the same setting as Settings > Noise gate). **Auto** listens to about a second of room noise and puts the gate just above it, so stay quiet while it measures (click it again to cancel). The gate goes from -60 to -20 dB; the right third of the meter is the loud range.

When no note is heard, the mic row says why instead of only "listening...":

- *too quiet*: John hears notes just under the marker and throws them away. Drag the marker left, or raise the input volume in your system's sound settings.
- *sound, but no note in the range of* your instrument: the sound passes the gate, but has no pitch in the range John listens for, which follows *My instrument* (a D whistle only listens from about 470 Hz up, so singing or a violin's low strings are not heard). It may also be other sounds (talking, a TV); otherwise check My instrument in Settings.

The mic expects the octave your instrument sounds in, and accepts any octave for a singing voice (see [Instruments](instruments.md)).

On macOS, the first time you turn on the mic, the system asks to allow microphone access for the app you launched `john` from (Terminal, iTerm, ...). On the web, the mic needs `localhost` or HTTPS (see [Web version](web.md)).
