// Skill rating (rating.cpp, #130, part of #129): one Glicko-1 rating per instrument, moved by whole runs of songs
// that have a rating of their own, with rank names. Saved in progress.json (Progress::ratings, progress.hpp).
// Dates are "YYYY-MM-DD" strings the caller passes in (today()), so the tests don't depend on the clock.
// See kb/notes/skill-rating-glicko-model.md.
#pragma once
#include <string>
#include <vector>

namespace john {

struct Progress;
struct RunSummary;
struct Song;

// ---- constants (rating points; RD = rating deviation, how unsure the rating is, also in points) ----
constexpr double RD_START = 250;        // a new rating's RD, and the most an idle RD grows back to
constexpr double RD_MIN = 60;           // an RD never shrinks below this (the songs' own RD): ratings keep moving
constexpr double RD_PROVISIONAL = 110;  // "provisional" while RD > this
constexpr double RD_GROWTH = 12.7;      // Glicko c: RD² grows by c² per idle day, so 60 -> 250 takes a year idle
constexpr double SONG_RD = 60;          // every song's rating is treated as this sure
constexpr double SCORE_ZERO = 40, SCORE_FULL = 95;  // outcome s = clamp((score − 40) / 55, 0, 1): 95% is a full win
constexpr double CLAMP_GAP = 150;       // a loss on a harder song fades linearly from level to 0 at 150 above; a gain
                                        // on an easier song likewise to 0 at 150 below
constexpr double SLOW_PER_TEMPO = 375;  // effective song rating −375 × (1 − tempo) when slowed (60% = −150)
constexpr double FAST_MAX = 100;        // ... +375 × (tempo − 1) when faster, up to +100
constexpr double WAIT_FOR_ME = 200;     // ... −200 with Wait for me

struct RatingPoint {
  std::string day;  // "YYYY-MM-DD"
  double r = 0;     // the rating at the end of that day
  bool operator==(const RatingPoint&) const = default;
};
struct Rating {                   // one instrument
  double r = 400, rd = RD_START;  // rating and RD
  std::string lastDay;            // the day of the last run that counted, "" = none yet (RD grows from it)
  std::vector<RatingPoint> history;  // one point per day with a run that counted, oldest first
  bool operator==(const Rating&) const = default;
};

// The onboarding answer for an instrument: 0 Just starting 400, 1 I know the basics 800, 2 I play songs
// comfortably 1200, 3 I'm advanced 1500 (out of range is clamped); RD_START, no history.
Rating startRating(int level);

// The rating a run is played against: the song's rating (per instrument, from the notes) adjusted for how it was
// played. tempoFactor: 1 = written tempo, 0.6 = 60%. Slower: −375 × (1 − tempo); faster: +375 × (tempo − 1), at most
// +100; Wait for me: −200 more.
double effectiveSongRating(double songRating, double tempoFactor, bool waitForMe);

struct Rank {
  std::string name;  // in the viewer language (tr()): Beginner, Apprentice, Player, Skilled, Expert, Master
  int index = 0;     // 0..5, in that order (the GUI picks the colour)
  int floor = 0;     // the rating where it starts: 0, 700, 1000, 1300, 1600, 1900
  int next = 0;      // where the next rank starts; 0 for Master
};
Rank rank(double r);           // of the rating rounded to a whole number, as shown
bool provisional(double rd);   // rd > RD_PROVISIONAL: show "provisional" next to the rating

// The score (%, 40..95) a player rated `me` is expected to get on a song of effective rating `song`: the Glicko
// expected outcome mapped back through s = (score − 40) / 55. 67 at an even match.
int expectedScore(double me, double song);
// How a song (its effective rating) compares with the player's rating, for the challenge tags and "For you":
// Easy: 150 or more below; Level: within 150; Stretch: 150..400 above; TooHard: more than 400 above.
enum class Challenge { Easy, Level, Stretch, TooHard };
Challenge challenge(double me, double song);
std::string challengeName(Challenge c);  // tr(): "Easy for you", "Your level", "Challenge", "Too hard"

struct RatingChange {
  bool counted = false;        // false: the run changed nothing (partial, no notes, or no rating for the instrument)
  double before = 0, after = 0, delta = 0;  // ratings and after − before (0 when not counted)
  Rank rankBefore, rankAfter;
  bool provisional = false;    // of the rating after the run
};
// Rates a whole run of a song on `instrument` (Settings::instrument) against songRating (effectiveSongRating()):
// grows the RD over the idle days since lastDay (Glicko c, at most RD_START), then one Glicko-1 update with the
// outcome s = clamp((score − 40) / 55, 0, 1) against a song with RD SONG_RD. A loss on a song above the rating is
// scaled by 1 − gap / CLAMP_GAP (0 from 150 above), a gain on a song below likewise (0 from 150 below), so Δ is
// continuous; gains on harder songs and losses on easier ones are not scaled. Sets lastDay and the day's history point (the
// last run of the day wins). A partial run (!run.whole), a run with no notes or an instrument without a rating in
// p.ratings changes nothing. Doesn't save.
RatingChange rateRun(Progress& p, const std::string& instrument, double songRating, const RunSummary& run,
                     const std::string& today);

// ---- Find my level (#137): a placement test of up to 3 short excerpts in Play along, as a staircase ----
constexpr int PLACEMENT_EXCERPTS = 3;    // at most this many excerpts
constexpr int PLACEMENT_BARS = 8;        // each one: bars 1..8 (and a pickup)
constexpr int PLACEMENT_STEP = 300;      // the next excerpt is this much harder or easier than the last one...
constexpr int PLACEMENT_UP = 80, PLACEMENT_DOWN = 50;  // ... when it scored >= 80% or < 50%; otherwise near the rating
struct PlacementSong { std::string id; int rating = 0; };  // a candidate: a song and its rating on my instrument
struct PlacementRun { PlacementSong song; int score = 0; };  // an excerpt played, with its score (%)
// The next excerpt's song id, "" when the test is over: PLACEMENT_EXCERPTS done, or no song left in the direction the
// last result asks for. The first is the candidate nearest `rating`; after a score >= PLACEMENT_UP the one nearest the
// last song + PLACEMENT_STEP among the harder ones, after < PLACEMENT_DOWN the one nearest − PLACEMENT_STEP among the
// easier ones, otherwise the one nearest `rating` (the rating after the runs so far). A song is never used twice; ties
// go to the earlier candidate.
std::string placementNext(double rating, const std::vector<PlacementRun>& done, const std::vector<PlacementSong>& candidates);
// The test can tell something: a candidate within PLACEMENT_STEP of `rating`. A song further away is too easy to raise
// the rating or too hard to lower it (the clamps), so a test of only those learns nothing.
bool placementPossible(double rating, const std::vector<PlacementSong>& candidates);
// Where an excerpt stops: the index into `order` (playOrder()) of the first event after bar `bars`, or of the first one
// where the order jumps back (a repeat or a second ending) before that; order.size() when the song is that short.
int placementEnd(const Song& s, const std::vector<int>& order, int bars = PLACEMENT_BARS);

}  // namespace john
