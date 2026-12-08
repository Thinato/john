// Practice progress (progress.cpp, #24): how long a note was held, the summary of a run and coach tips built from it,
// and the progress saved in dataDir()/progress.json (scores per song and instrument, practice days, recent songs).
// Dates are "YYYY-MM-DD" strings the caller passes in (today()), so the tests don't depend on the clock.
// See kb/notes/progress-file-and-run-summary.md.
#pragma once
#include "catalog.hpp"
#include "rating.hpp"

namespace john {

// ---- hold length (wait for me) ----
// Beats are quarter notes, like every bpm in John (perform()).
constexpr double HOLD_TOLERANCE = 0.15;  // held within ±15% of the written length counts as good
enum class Hold { Good, Short, Long };
struct HoldResult {
  double beats = 0;  // beats held
  double ratio = 0;  // beats held / beats written; 0 when there is nothing to compare with
  Hold verdict = Hold::Good;
};
// writtenBeats: noteBeats(); heldSeconds: from when the note was first heard right to when it stopped or changed.
HoldResult holdLength(double writtenBeats, double bpm, double heldSeconds);
// Wait for me: the clock of the note being held. One frame the mic misses it or hears another pitch (an octave slip, a
// cut or tap in a roll) doesn't end it: only HOLD_RELEASE seconds in a row without it does, and a gap shorter than that
// counts as held.
constexpr double HOLD_RELEASE = 0.05;
struct HoldTimer {
  double seconds = 0;  // held so far (start it at the time the note was first heard right)
  double off = 0;      // how long in a row the held note hasn't been heard in tune
  // One frame: `right` = the mic hears the held note in tune. False once the hold has ended.
  bool frame(bool right, double dt);
};
// Written length in beats of the note at playOrder() index k plus the notes tied onto it (one sound to hold).
double noteBeats(const Song& s, const std::vector<int>& order, int k);
// Beats rounded to the nearest quarter, for hold tips: "1", "½", "1½", "2¾".
std::string beatCount(double beats);

// ---- run summary ----
// One graded note of a run. The GUI's App::Grade maps to it: Good -> Good, Octave -> Octave, Miss -> Wrong, a note
// the run reached but nobody played -> None.
enum class NoteGrade { None, Good, Octave, Wrong };
struct NoteResult {
  int ev = -1;                     // event index in the song
  NoteGrade grade = NoteGrade::None;
  int heard = 0;                   // Octave/Wrong: the written MIDI note played instead, 0 = not known
  std::optional<HoldResult> hold;  // wait for me: how long it was held; nullopt = not measured
};
struct RunProblem {                // a note that wasn't good, or wasn't held right
  int ev = -1, bar = 0;            // bar from positions()
  NoteGrade grade = NoteGrade::Good;
  int heard = 0;
  Hold hold = Hold::Good;
};
struct RunSummary {
  int notes = 0;                   // notes graded
  int good = 0, octave = 0, wrong = 0, missed = 0;  // Review rows: in tune, octave off, wrong note (missed = None)
  int shortHeld = 0, longHeld = 0;                  // Review row "held too short or long" (good notes and bad alike)
  int score = 0;                   // % of notes in tune, rounded; hold length doesn't count
  std::map<int, int> bars;         // bar -> % of its notes in tune (Review: bar by bar)
  std::vector<RunProblem> problems;  // in run order
  bool whole = true;               // from the song's first note to its last (wholeRun()): only then it counts for the
                                   // best score, the last scores and the play count (recordRun())
};
// Pass only the notes the run covered, in run order.
RunSummary summarize(const Song& s, const std::vector<NoteResult>& notes);
// The notes a run covered, in run order, from the per-event results (byEvent[ev], grades as the GUI keeps them):
// the notes of playOrder() `order` the player plays (no rests, no tied continuations, none `player` can't play), from
// the first graded one to the last; notes between them nobody played stay None. Empty when nothing was graded.
std::vector<NoteResult> runNotes(const Song& s, const std::vector<int>& order, const std::vector<NoteResult>& byEvent,
                                 const Instrument& player);
// The run (runNotes()) went from the first note `player` plays in the song to the last one.
bool wholeRun(const Song& s, const std::vector<int>& order, const std::vector<NoteResult>& run, const Instrument& player);
// Up to `max` short tips in the viewer language (tr()), most useful first. Whistle advice (fingering, blowing softer
// or harder) only when `in` has whistle fingering charts (Instrument::hints); plain advice otherwise.
// `kinds`, when given, gets what each tip is about (the coach's badges), one per tip.
enum class TipKind { Wrong, Octave, Missed, Short, Long, Praise };
std::vector<std::string> coachTips(const Song& s, const RunSummary& r, const Instrument& in, int max = 3,
                                   std::vector<TipKind>* kinds = nullptr);

// ---- saved progress ----
constexpr int LAST_SCORES = 6, RECENT_SONGS = 20;
struct SongProgress {              // one song on one instrument
  int best = 0;                    // best score %
  std::vector<int> last;           // the last LAST_SCORES scores, oldest first
  int plays = 0;
  std::string lastPlayed;          // "YYYY-MM-DD", "" = never
  bool operator==(const SongProgress&) const = default;
};
struct Progress {
  std::map<std::string, std::map<std::string, SongProgress>> songs;  // song id -> instrument id -> progress
  std::vector<std::string> days;   // days with a recorded run, sorted
  std::vector<std::string> recent; // song ids, last opened or played first, at most RECENT_SONGS
  std::map<std::string, Rating> ratings;  // instrument id -> skill rating (rating.hpp); none until onboarding sets one
  bool operator==(const Progress&) const = default;
};
Progress loadProgress();           // missing -> empty; a broken file is kept as progress.bad.json and reads as empty
void saveProgress(const Progress& p);
// Records a run of `song` played on `instrument` (Settings::instrument): the day and recent songs, and when the run
// is whole (RunSummary::whole) the score and the play count; a partial run is no best score. A run with no notes is
// ignored. Doesn't save.
void recordRun(Progress& p, const std::string& song, const std::string& instrument, const RunSummary& run,
               const std::string& today);
void songOpened(Progress& p, const std::string& song);  // moves it to the front of recent; doesn't save
SongProgress songProgress(const Progress& p, const std::string& song, const std::string& instrument);  // {} if none
struct Streak {
  int current = 0;                 // days in a row up to today, or up to yesterday while today has no run yet
  int best = 0;                    // longest run of days ever
  bool today = false;              // practised today
};
Streak streak(const Progress& p, const std::string& today);

// ---- dates ----
std::string today();                         // the local date, "YYYY-MM-DD"
int dayNumber(const std::string& date);      // days since 1970-01-01; -1 if not a "YYYY-MM-DD" date
std::string dateOf(int day);                 // dayNumber()'s inverse ("Yesterday" and week dots are day arithmetic)

}  // namespace john
