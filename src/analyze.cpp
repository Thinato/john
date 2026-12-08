// Deterministic hints about where techniques *could* go. The agent decides what actually fits the tune.
#include "john.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <tuple>

namespace john {

namespace {

struct N {
  int idx, bar, tick, len;  // len includes notes tied onto this one
  int midi;
  bool afterRest, phraseStart;
};

}  // namespace

RangeCost rangeCost(const Song& s, const Instrument& in, int semis) {
  RangeCost c;
  for (auto& e : s.events) {
    if (e.kind != Kind::Note) continue;
    if (!in.plays(e.midi + semis)) { c.out++; continue; }
    NoteLevel n = in.level(e.midi + semis);  // the profile's note table (#85)
    if (n.level != NoteLevel::Hard) continue;
    (n.how == "half-hole" ? c.half : n.how == "cross-fingering" ? c.cross : c.other)++;
    c.weight += (int)std::lround(n.weight * 10);
  }
  return c;
}

// transposeToKey's shift, without applying it
static int keyShift(const Song& s, int tonic, const Instrument& in) {
  int d = ((tonic - tonicPc(s.key)) % 12 + 12) % 12;
  if (d > 6) d -= 12;  // smallest interval: -5..+6
  auto score = [&](int t) { RangeCost c = rangeCost(s, in, t); return std::tuple(c.out, c.hard(), std::abs(s.transposed + t), std::abs(t)); };
  int best = d;
  for (int t = d - 24; t <= d + 24; t += 12) {
    bool midi = true;  // stays inside 0..127
    for (auto& e : s.events) midi = midi && (e.kind != Kind::Note || (e.midi + t >= 0 && e.midi + t <= 127));
    if (midi && score(t) < score(best)) best = t;
  }
  return best;
}

int transposeToKey(Song& s, int tonic, const Instrument& in) {
  int t = keyShift(s, tonic, in);
  transpose(s, t);
  return t;
}

bool fits(const RangeCost& c, int notes) {
  return c.out == 0 && (c.hard() == 0 || c.hard() * 10 < notes * PLAYABLE_PERCENT);  // hard() is 10 per half-hole
}

Playability playability(const Song& s, const Instrument& in) {
  Playability p;
  for (auto& e : s.events) p.notes += e.kind == Kind::Note;
  p.key = s.key;
  p.cost = rangeCost(s, in, 0);
  if (fits(p.cost, p.notes)) return p;
  auto score = [&](int t, const RangeCost& c) {
    int d = ((t % 12) + 12) % 12;
    return std::tuple(c.out, !fits(c, p.notes), std::min(d, 12 - d), c.hard(), std::abs(t));
  };
  for (int pc = 0; pc < 12; pc++) {
    int t = keyShift(s, pc, in);
    RangeCost c = rangeCost(s, in, t);
    if (score(t, c) < score(p.shift, p.cost)) { p.shift = t; p.cost = c; }
  }
  p.verdict = fits(p.cost, p.notes) ? Playability::OtherKey : Playability::NoFit;
  Song k;  // no notes: only the key
  k.key = s.key;
  transpose(k, p.shift);
  p.key = k.key;
  return p;
}

// ---- song rating (#131) ----
namespace {
// Weights, tuned on the bundled lessons and demo songs (kb/notes/song-difficulty-rating.md has the table and how to re-tune).
constexpr double RATING_BASE = 450;         // slow notes in an octave and nothing else: a first lesson (with its -50, 400)
constexpr double RATING_FREE_NPS = 1;       // one note a second leaves time to place every finger: speed starts after it
constexpr double RATING_PER_NPS = 250;      // the dominant term: a 4-notes-a-second reel gets +750 from speed alone
constexpr int RATING_FREE_SPAN = 12;        // an octave is the range of a first tune
constexpr double RATING_PER_SEMI = 8;       // each semitone past it: more notes to know, a register to cross
constexpr double RATING_HARD = 1500;        // x hard-note weight per note: 10% half-holes (or bends) adds 150
constexpr double RATING_ORNAMENT = 200;     // x ornament weight per note: how often the ornaments come
constexpr double RATING_SKILL = 125;        // x the ornament weight of each kind used: knowing how to roll is +250
constexpr double RATING_ACCIDENTAL = 400;   // x accidentals shown per note: reading outside the key signature
constexpr double RATING_FREE_NOTES = 48;    // a short lesson tune
constexpr double RATING_PER_DOUBLING = 70;  // each doubling of the notes played past it (repeats count): stamina, memory
constexpr double RATING_OUT = 1000;         // x notes left out per note (NoFit): the player has to rewrite them
constexpr double RATING_COMPOUND = 40;      // 6/8, 9/8, 12/8: the lilt of a jig is harder to count
constexpr double RATING_ODD = 80;           // 5/x, 7/x, ...: uneven bars
// the folder nudges it: whoever filed it judged the whole tune
const std::map<std::string, double> RATING_FOLDER = {{"Lessons", -50}, {"Beginner", -25}, {"Intermediate", 25}, {"Advanced", 75}};
// ornament weight of a mark the instrument shows; unknown (custom) marks count like a cut
double ornament(const std::string& t) {
  static const std::map<std::string, double> w = {
      {"roll", 2}, {"cran", 2}, {"double_cut", 1.5}, {"trill", 1.5}, {"short_roll", 1.5}, {"turn", 1.5},  // many fingers, fast
      {"cut", 1}, {"tap", 1}, {"grace", 1},                                                               // one quick grace
      {"slide", 0.5}, {"vibrato", 0.5},                                                                   // expression
      {"tongue", 0}, {"breath", 0}, {"staccato", 0}, {"accent", 0}};                                      // no extra skill
  auto it = w.find(t);
  return it == w.end() ? 1 : it->second;
}
}  // namespace

int songRating(const Song& s, const Instrument& in) {
  const int shift = playability(s, in).shift;  // as the song list plays it
  const std::vector<Accidental> acc = accidentals(s);  // relative to the key, so the same after the shift
  const double tickSeconds = 60.0 / ((s.tempo > 0 ? s.tempo : Settings{}.tempo) * (WHOLE / 4.0));
  int notes = 0, out = 0, accidental = 0, lo = 127, hi = 0;
  double seconds = 0, hard = 0, orn = 0, skill = 0;
  std::map<std::string, int> used;  // marks the instrument shows -> times played
  for (int i : playOrder(s)) {
    const Event& e = s.events[i];
    if (e.kind != Kind::Note) continue;
    seconds += e.len * tickSeconds;  // rests don't count: notes per second while playing
    if (tiedFrom(s, i)) continue;
    notes++;
    const int m = e.midi + shift;
    lo = std::min(lo, m), hi = std::max(hi, m);
    if (!in.plays(m)) out++;
    else if (NoteLevel n = in.level(m); n.level == NoteLevel::Hard) hard += n.weight;
    accidental += acc[i].shown;
    if (!e.techniques.empty()) for (auto& t : marks(e.techniques, in).shown) used[t]++;
  }
  if (notes == 0) return SONG_RATING_MIN;
  for (auto& [t, n] : used) orn += n * ornament(t), skill += ornament(t);
  const std::string meter = parseMeter(s.meter);
  const int beats = meter.empty() ? 4 : std::stoi(meter);
  auto folder = RATING_FOLDER.find(s.folder);
  double r = RATING_BASE + RATING_PER_NPS * std::max(0.0, notes / std::max(seconds, 1e-3) - RATING_FREE_NPS) +
             RATING_PER_SEMI * std::max(0, hi - lo - RATING_FREE_SPAN) + RATING_HARD * hard / notes +
             RATING_ORNAMENT * orn / notes + RATING_SKILL * skill + RATING_ACCIDENTAL * accidental / notes +
             RATING_PER_DOUBLING * std::max(0.0, std::log2(notes / RATING_FREE_NOTES)) + RATING_OUT * out / notes +
             (compoundMeter(meter) ? RATING_COMPOUND : beats > 3 && beats % 2 && beats % 3 ? RATING_ODD : 0) +
             (folder == RATING_FOLDER.end() ? 0 : folder->second);
  return std::clamp((int)std::lround(r), SONG_RATING_MIN, SONG_RATING_MAX);
}

std::string analyze(const Song& s, const std::optional<Instrument>& player) {
  std::ostringstream o;
  const bool compound = compoundMeter(s.meter);
  const int beat = compound ? WHOLE * 3 / 8 : WHOLE / 4;
  const Instrument in = instrumentOf(s);
  const bool whistle = in.id == "whistle";
  const int base = whistle ? in.low : whistleBase("D");  // technique candidates follow tin whistle fingering
  const Instrument me = player.value_or(in);              // ... and are offered as the marks it shows (#86)

  // ---- collect notes with positions; merge tie chains ----
  std::vector<N> notes;
  std::vector<int> phraseEndBars;  // bar numbers ending with a repeat/double bar
  auto pos = positions(s);
  bool restBefore = true, startNext = true, tieOpen = false;
  for (size_t i = 0; i < s.events.size(); i++) {
    const Event& e = s.events[i];
    if (e.kind == Kind::Bar) {
      // the bar a repeat sign closes is the one the previous note belongs to
      if (e.bar != "|" && !notes.empty()) { phraseEndBars.push_back(notes.back().bar); startNext = true; }
      continue;
    }
    if (e.kind == Kind::Rest) { restBefore = true; tieOpen = false; continue; }
    if (tieOpen && !notes.empty() && notes.back().midi == e.midi) notes.back().len += e.len;
    else notes.push_back({(int)i, pos[i].bar, pos[i].tick, e.len, e.midi, restBefore, startNext || restBefore});
    tieOpen = e.tie;
    restBefore = startNext = false;
  }
  if (notes.empty()) return "No notes.\n";
  int lastBar = notes.back().bar;

  // ---- range / fingering ----
  o << "== Range on the " << in.name << " (playable " << noteName(spell(s.key, in.low)) << " .. "
    << noteName(spell(s.key, in.high)) << ") ==\n";
  RangeCost now = rangeCost(s, in, 0);
  o << "current: " << now.out << " out of range";
  const bool table = !whistle && !in.notes.empty();  // other instruments with hard notes (the harmonica's bends)
  if (whistle) o << ", " << now.half << " half-holed, " << now.cross << " C-natural cross-fingered";
  else if (table) o << ", " << now.half + now.cross + now.other << " hard";
  o << "\n";
  std::vector<std::pair<int, int>> ranked;  // score, semis
  for (int t = -12; t <= 12; t++) {
    RangeCost c = rangeCost(s, in, t);
    ranked.push_back({c.out * 1000 + c.hard() + std::abs(t), t});
  }
  std::sort(ranked.begin(), ranked.end());
  o << "best transpositions:";
  for (int i = 0; i < 3; i++) {
    RangeCost c = rangeCost(s, in, ranked[i].second);
    Song tmp = s;
    transpose(tmp, ranked[i].second);
    o << "  [" << (ranked[i].second > 0 ? "+" : "") << ranked[i].second << " -> " << keyName(tmp.key) << ": " << c.out << " out";
    if (whistle) o << ", " << c.half << " half, " << c.cross << " cross";
    else if (table) o << ", " << c.half + c.cross + c.other << " hard";
    o << "]";
  }
  o << "\n";
  for (auto& n : notes) {
    Fingering f = whistle ? finger(in.key, n.midi) : Fingering{"", 0, in.plays(n.midi)};
    std::string nm = noteName(spell(s.key, n.midi));
    NoteLevel lv = in.level(n.midi);
    if (!f.ok) o << "#" << n.idx << " bar " << n.bar << " " << nm << (n.midi >= in.low && n.midi <= in.high ? ": NOT PLAYABLE\n" : ": OUT OF RANGE\n");
    else if (table && lv.level == NoteLevel::Hard)
      o << "#" << n.idx << " bar " << n.bar << " " << nm << ": hard" << (lv.how.empty() ? "" : " (" + lv.how + ")") << "\n";
    else if (f.holes.find('H') != std::string::npos)
      o << "#" << n.idx << " bar " << n.bar << " " << nm << ": half-hole " << fingeringText(f) << " (hard; consider transposing or an alternative note)\n";
  }

  // ---- technique candidates ----
  o << "\n== Technique candidates (hints, not rules; " << (compound ? "compound" : "simple") << " meter, beat = "
    << (compound ? "dotted quarter" : "quarter") << ") ==\n";
  if (me.id != "whistle") o << "(the candidates follow D tin whistle fingering; on the " << me.name << " read them as phrasing hints)\n";
  auto line = [&](const N& n, const std::string& what) {
    o << "#" << n.idx << " bar " << n.bar << " beat " << (1 + (double)n.tick / beat) << " "
      << noteName(spell(s.key, n.midi)) << ": " << what << "\n";
  };
  // a candidate for technique `id`: as it is if the player's instrument shows it, as its equivalent, or not at all
  auto offer = [&](const N& n, const std::string& id, const std::string& what) {
    Marks m = marks({id}, me);
    if (m.shown.empty()) return;
    line(n, m.shown[0] == id ? what : m.shown[0] + " (the " + me.name + "'s way to play: " + what + ")");
  };
  for (size_t k = 0; k < notes.size(); k++) {
    const N& n = notes[k];
    int off = n.midi - base;
    int pc = ((off % 12) + 12) % 12;
    bool onBeat = n.tick % beat == 0;
    const N* prev = k > 0 ? &notes[k - 1] : nullptr;
    const N* next = k + 1 < notes.size() ? &notes[k + 1] : nullptr;

    if (n.phraseStart) offer(n, "tongue", "tongue (phrase start / after a rest)");
    if (prev && prev->midi == n.midi && !n.afterRest)
      offer(n, "cut", "cut (or tongue) to separate the repeated note");

    bool rollable = pc >= 2 && pc <= 9;  // E..B; not bottom D (no tap), awkward on C/C#
    if (n.len >= WHOLE * 3 / 8) {
      if (pc == 0) offer(n, "cran", "cran (long D: rolls are impossible on bottom D)");
      else if (rollable) offer(n, "roll", std::string("long roll") + (pc == 2 && off < 12 ? " or cran (bottom E)" : "") + (onBeat ? " (long note on the beat)" : ""));
      else offer(n, "cut", "cut or vibrato (roll impractical on C/C#)");
    } else if (n.len == WHOLE / 4) {
      if (compound && next && next->midi == n.midi && next->len == WHOLE / 8 && onBeat)
        offer(n, "roll", "long roll covering this note and the next (written 'X2X' is often played '~X3')");
      else if (rollable) offer(n, "short_roll", "short roll or cut (quarter note)");
      else if (pc == 0) offer(n, "cut", "cut or short cran");
    }
    bool stepUp = prev && prev->midi < n.midi && n.midi - prev->midi <= 2;
    if (pc >= 2 && pc <= 9 && off < 12 && ((n.len >= WHOLE / 4 && n.phraseStart) || (n.len >= WHOLE * 3 / 8 && stepUp)))
      offer(n, "slide", "slide up into the note (expressive, mostly in slower tunes)");
  }

  // ---- breathing: one breath per ~4-bar phrase, after the longest note of the phrase's last bar ----
  o << "\n== Breath candidates ==\n";
  if (std::count(me.techniques.begin(), me.techniques.end(), "breath") == 0)
    o << "(the " << me.name << " doesn't breathe: a breath mark shows as a phrase end, a short lift)\n";
  for (int b = 1; b <= lastBar; b++) {
    bool boundary = b % 4 == 0 || std::count(phraseEndBars.begin(), phraseEndBars.end(), b);
    if (!boundary || b == lastBar) continue;
    const N* best = nullptr;
    for (auto& n : notes) if (n.bar == b && (!best || n.len >= best->len)) best = &n;
    if (best) line(*best, "breath after (end of phrase; shorten this note or drop the next weak note)");
  }
  o << "\nApply with set_techniques; add a short comment explaining musical choices so the player learns from them.\n";
  return o.str();
}

}  // namespace john
