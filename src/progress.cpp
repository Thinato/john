// Practice progress: hold length, the run summary and coach tips, and the saved progress (progress.json).
#include "john.hpp"
#include "internal.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <set>

namespace john {

// ---------------- hold length ----------------
HoldResult holdLength(double writtenBeats, double bpm, double heldSeconds) {
  HoldResult r;
  r.beats = std::max(0.0, heldSeconds) * bpm / 60;
  if (writtenBeats <= 0 || bpm <= 0) return r;
  r.ratio = r.beats / writtenBeats;
  if (r.ratio < 1 - HOLD_TOLERANCE - 1e-9) r.verdict = Hold::Short;  // 1e-9: exactly 15% off is still good
  else if (r.ratio > 1 + HOLD_TOLERANCE + 1e-9) r.verdict = Hold::Long;
  return r;
}

std::string beatCount(double beats) {
  const long q = std::lround(std::max(0.0, beats) * 4);
  static const char* FRACTION[] = {"", "¼", "½", "¾"};
  return (q >= 4 || q == 0 ? std::to_string(q / 4) : "") + FRACTION[q % 4];
}

bool HoldTimer::frame(bool right, double dt) {
  if (right) { seconds += off + dt, off = 0; return true; }  // a short gap was part of the hold
  off += dt;
  return off < HOLD_RELEASE - 1e-9;
}

double noteBeats(const Song& s, const std::vector<int>& order, int k) {
  auto note = [&](int i) -> const Event* {
    if (i < 0 || i >= (int)order.size() || order[i] < 0 || order[i] >= (int)s.events.size()) return nullptr;
    const Event& e = s.events[order[i]];
    return e.kind == Kind::Note ? &e : nullptr;
  };
  const Event* e = note(k);
  if (!e) return 0;
  int ticks = e->len;
  for (const Event* n; e->tie && (n = note(++k)) && n->midi == e->midi; e = n) ticks += n->len;
  return ticks / (WHOLE / 4.0);
}

// ---------------- run summary ----------------
RunSummary summarize(const Song& s, const std::vector<NoteResult>& notes) {
  RunSummary r;
  const std::vector<Pos> pos = positions(s);
  std::map<int, std::pair<int, int>> bars;  // bar -> (in tune, notes)
  for (auto& n : notes) {
    const int bar = n.ev >= 0 && n.ev < (int)pos.size() ? pos[n.ev].bar : 0;
    const Hold hold = n.hold ? n.hold->verdict : Hold::Good;
    r.notes++;
    bars[bar].second++;
    switch (n.grade) {
      case NoteGrade::Good: r.good++, bars[bar].first++; break;
      case NoteGrade::Octave: r.octave++; break;
      case NoteGrade::Wrong: r.wrong++; break;
      case NoteGrade::None: r.missed++; break;
    }
    r.shortHeld += hold == Hold::Short;
    r.longHeld += hold == Hold::Long;
    if (n.grade != NoteGrade::Good || hold != Hold::Good) r.problems.push_back({n.ev, bar, n.grade, n.heard, hold});
  }
  if (r.notes) r.score = (int)std::lround(r.good * 100.0 / r.notes);
  for (auto& [bar, c] : bars) r.bars[bar] = (int)std::lround(c.first * 100.0 / c.second);
  return r;
}

static bool playedNote(const Song& s, int ev, const Instrument& player) {  // a note of its own the player plays
  if (ev < 0 || ev >= (int)s.events.size()) return false;
  const Event& e = s.events[ev];
  return e.kind == Kind::Note && !tiedFrom(s, ev) && player.plays(e.midi);
}

std::vector<NoteResult> runNotes(const Song& s, const std::vector<int>& order, const std::vector<NoteResult>& byEvent,
                                 const Instrument& player) {
  std::vector<NoteResult> out;
  size_t end = 0;  // just after the last graded note
  for (int ev : order) {
    if (ev >= (int)byEvent.size() || !playedNote(s, ev, player)) continue;
    if (out.empty() && byEvent[ev].grade == NoteGrade::None) continue;  // before the run started
    NoteResult r = byEvent[ev];
    r.ev = ev;
    out.push_back(r);
    if (r.grade != NoteGrade::None) end = out.size();
  }
  out.resize(end);
  return out;
}

bool wholeRun(const Song& s, const std::vector<int>& order, const std::vector<NoteResult>& run, const Instrument& player) {
  int first = -1, last = -1;
  for (int ev : order) if (playedNote(s, ev, player)) last = ev, first = first < 0 ? ev : first;
  return !run.empty() && run.front().ev == first && run.back().ev == last;
}

// "Bar 3" or "Bars 3, 7, 12" (at most four, then "...")
static std::string barsText(const std::vector<int>& bars) {
  if (bars.size() == 1) return trf("Bar %d", bars[0]);
  std::string list;
  for (size_t i = 0; i < bars.size() && i < 4; i++) list += (i ? ", " : "") + std::to_string(bars[i]);
  if (bars.size() > 4) list += ", ...";
  return trf("Bars %s", list.c_str());
}

std::vector<std::string> coachTips(const Song& s, const RunSummary& r, const Instrument& in, int max,
                                   std::vector<TipKind>* kinds) {
  std::vector<std::string> tips;
  std::vector<TipKind> kind;  // what each tip is about
  auto add = [&](TipKind k, const std::string& tip) { tips.push_back(tip), kind.push_back(k); };
  const bool whistle = in.hints;  // tin whistle fingering charts: whistle advice
  auto name = [&](int midi) { return noteName(spell(s.key, midi)); };
  auto letters = [](std::string n) { while (!n.empty() && isdigit((unsigned char)n.back())) n.pop_back(); return n; };
  auto want = [&](const RunProblem& p) { return p.ev >= 0 && p.ev < (int)s.events.size() ? s.events[p.ev].midi : 0; };
  auto bars = [&](auto pick) {  // bars of the problems pick() accepts, each once, in order
    std::vector<int> b;
    for (auto& p : r.problems) if (pick(p) && !std::count(b.begin(), b.end(), p.bar)) b.push_back(p.bar);
    return b;
  };
  auto first = [&](NoteGrade g) -> const RunProblem* {  // the first problem of grade g where we know what was heard
    for (auto& p : r.problems) if (p.grade == g && p.heard > 0 && want(p) > 0) return &p;
    return nullptr;
  };

  if (const RunProblem* p = first(NoteGrade::Wrong)) {
    std::string w = name(want(*p)), h = name(p->heard);
    if (letters(w) != letters(h)) w = letters(w), h = letters(h);  // "B" and "A"; "D4" and "D6" keep the octave
    std::string tip = trf("Bar %d: that %s came out as %s.", p->bar, w.c_str(), h.c_str());
    Fingering f = finger(in.key, want(*p)), g = finger(in.key, p->heard);
    if (whistle && f.ok && g.ok && f.holes != g.holes) {
      int diff = 0, hole = 0;
      for (int i = 0; i < 6; i++) if (f.holes[i] != g.holes[i]) diff++, hole = i;
      std::string hint = diff > 1 ? trf("Finger it %s.", fingeringText(f).c_str())
                         : f.holes[hole] == 'O' ? trf("Lift your finger fully off hole %d (counting from the top).", hole + 1)
                         : f.holes[hole] == 'X' ? trf("Cover hole %d fully (counting from the top).", hole + 1)
                                                : trf("Half-cover hole %d (counting from the top).", hole + 1);
      tip += " " + hint;
    }
    add(TipKind::Wrong, tip);
  } else if (r.wrong) {
    add(TipKind::Wrong, trf("%s: wrong notes. Play those bars slowly first.",
                       barsText(bars([](auto& p) { return p.grade == NoteGrade::Wrong; })).c_str()));
  }

  if (const RunProblem* p = first(NoteGrade::Octave)) {
    const bool up = p->heard > want(*p);
    const std::string n = letters(name(want(*p)));
    add(TipKind::Octave, whistle ? up ? trf("Bar %d: the %s jumped up an octave. Blow a little softer on low notes.", p->bar, n.c_str())
                                : trf("Bar %d: the %s came out an octave low. Blow a little harder for high notes.", p->bar, n.c_str())
                           : up ? trf("Bar %d: the %s came out an octave high.", p->bar, n.c_str())
                                : trf("Bar %d: the %s came out an octave low.", p->bar, n.c_str()));
  } else if (r.octave) {
    const std::string b = barsText(bars([](auto& p) { return p.grade == NoteGrade::Octave; }));
    add(TipKind::Octave, whistle ? trf("%s: notes in the wrong octave. Gentle air for low notes, faster air for high ones.", b.c_str())
                           : trf("%s: notes came out an octave off.", b.c_str()));
  }

  if (r.missed)
    add(TipKind::Missed, trf("%s: some notes weren't heard. Play a little louder or closer to the mic.",
                       barsText(bars([](auto& p) { return p.grade == NoteGrade::None; })).c_str()));
  if (r.shortHeld)
    add(TipKind::Short, trf("%s: you let go of notes early. Keep long notes going for all their beats.",
                       barsText(bars([](auto& p) { return p.hold == Hold::Short; })).c_str()));
  if (r.longHeld)
    add(TipKind::Long, trf("%s: some notes were held too long. Move on when their beats are up.",
                       barsText(bars([](auto& p) { return p.hold == Hold::Long; })).c_str()));
  if (r.notes && r.problems.empty()) add(TipKind::Praise, tr("Every note was right. Try it a little faster."));
  if ((int)tips.size() > max) tips.resize(std::max(0, max)), kind.resize(tips.size());
  if (kinds) *kinds = kind;
  return tips;
}

// ---------------- saved progress ----------------
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(SongProgress, best, last, plays, lastPlayed)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(RatingPoint, day, r)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Rating, r, rd, lastDay, history)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Progress, songs, days, recent, ratings)

Progress loadProgress() {
  const fs::path f = dataDir() / "progress.json";
  json j = readJson(f);
  if (j.is_null()) return {};  // no file yet
  Progress p;
  try { p = j.get<Progress>(); }
  catch (const json::exception&) {  // keep the broken file: the next save would overwrite it
    std::error_code ec;
    fs::copy_file(f, dataDir() / "progress.bad.json", fs::copy_options::overwrite_existing, ec);
    return {};
  }
  std::sort(p.days.begin(), p.days.end());
  p.days.erase(std::unique(p.days.begin(), p.days.end()), p.days.end());
  return p;
}

void saveProgress(const Progress& p) { writeJson(dataDir() / "progress.json", json(p)); }

void songOpened(Progress& p, const std::string& song) {
  std::erase(p.recent, song);
  p.recent.insert(p.recent.begin(), song);
  if ((int)p.recent.size() > RECENT_SONGS) p.recent.resize(RECENT_SONGS);
}

void recordRun(Progress& p, const std::string& song, const std::string& instrument, const RunSummary& run,
               const std::string& today) {
  if (!run.notes) return;
  if (run.whole) {  // a few notes in tune aren't the song: no best score, stars or play from a partial run
    SongProgress& sp = p.songs[song][instrument];
    sp.best = std::max(sp.best, run.score);
    sp.last.push_back(run.score);
    if ((int)sp.last.size() > LAST_SCORES) sp.last.erase(sp.last.begin(), sp.last.end() - LAST_SCORES);
    sp.plays++;
    sp.lastPlayed = today;
  }
  auto d = std::lower_bound(p.days.begin(), p.days.end(), today);
  if (d == p.days.end() || *d != today) p.days.insert(d, today);
  songOpened(p, song);
}

SongProgress songProgress(const Progress& p, const std::string& song, const std::string& instrument) {
  auto s = p.songs.find(song);
  if (s == p.songs.end()) return {};
  auto i = s->second.find(instrument);
  return i == s->second.end() ? SongProgress{} : i->second;
}

Streak streak(const Progress& p, const std::string& today) {
  Streak r;
  std::set<int> days;
  for (auto& d : p.days) if (int n = dayNumber(d); n >= 0) days.insert(n);
  int run = 0, prev = -2;
  for (int d : days) r.best = std::max(r.best, run = d == prev + 1 ? run + 1 : 1), prev = d;
  const int t = dayNumber(today);
  r.today = days.count(t);
  for (int d = r.today ? t : t - 1; days.count(d); d--) r.current++;
  return r;
}

// ---------------- dates ----------------
std::string today() {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[16];
  std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
  return buf;
}

int dayNumber(const std::string& date) {
  using namespace std::chrono;
  for (int i = 0; i < (int)date.size(); i++)
    if (i == 4 || i == 7 ? date[i] != '-' : !isdigit((unsigned char)date[i])) return -1;
  if (date.size() != 10) return -1;
  year_month_day ymd{year{std::stoi(date.substr(0, 4))}, month{(unsigned)std::stoi(date.substr(5, 2))},
                     day{(unsigned)std::stoi(date.substr(8, 2))}};
  if (!ymd.ok()) return -1;
  const int n = sys_days{ymd}.time_since_epoch().count();
  return n >= 0 ? n : -1;
}

std::string dateOf(int n) {
  using namespace std::chrono;
  year_month_day ymd{sys_days{days{n}}};
  char buf[16];
  snprintf(buf, sizeof buf, "%04d-%02u-%02u", (int)ymd.year(), (unsigned)ymd.month(), (unsigned)ymd.day());
  return buf;
}

}  // namespace john
