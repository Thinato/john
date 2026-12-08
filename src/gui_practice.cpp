// The Practice page (#24): the header, the score, the transport card (playback, mode, tempo, sound, the mic meter), the
// coach panel (play now, hearing, hold it, tips) and the end-of-run review. Also the mic, wait-for-me and play-along
// grading, and the hold length of each note in wait for me (holdLength(), progress.cpp).
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <GLFW/glfw3.h>  // glfwPostEmptyEvent: frames for the review's animation
#include <algorithm>
#include <cmath>

// ---------------- playback & practice ----------------
static bool valid(const App& a, int k) {  // order index k points at an event (a.order may be a frame stale after a reload)
  return k >= 0 && k < (int)a.order.size() && a.order[k] >= 0 && a.order[k] < (int)a.song->events.size();
}

static bool tiedFromPrev(const App& a, int k) {  // note k only continues a tie, it is not played again
  if (!valid(a, k - 1) || !valid(a, k)) return false;
  const Event& p = a.song->events[a.order[k - 1]];
  const Event& e = a.song->events[a.order[k]];
  return p.kind == Kind::Note && p.tie && e.kind == Kind::Note && p.midi == e.midi;
}

static int firstNoteFrom(const App& a, int k) {  // next note the player must actually play
  const Instrument me = myInstrument(a.set);
  for (; k < (int)a.order.size(); k++) {
    if (!valid(a, k)) return (int)a.order.size();  // stale: no note to play until practiceUpdate() resyncs
    const Event& e = a.song->events[a.order[k]];
    if (e.kind == Kind::Note && !tiedFromPrev(a, k) && me.plays(e.midi)) break;
  }
  return k;
}

static void gradeWithTies(App& a, int k, App::Grade g) {  // grade a note and the notes tied onto it
  do a.grades[a.order[k]] = g;
  while (++k < (int)a.order.size() && tiedFromPrev(a, k));
}

static int startOrder(const App& a) {  // the selected note's first position in performance order
  for (int k = 0; k < (int)a.order.size(); k++) if (a.order[k] == a.sel) return k;
  return 0;
}

static void resetPractice(App& a) {  // a new run: no marks, no holds
  const size_t n = a.song->events.size();
  a.grades.assign(n, App::None);
  a.holds.assign(n, std::nullopt);
  a.heardMidi.assign(n, 0);
  a.waitK = firstNoteFrom(a, startOrder(a));
  a.stable = 0;
  a.needRelease = false;
  a.holdK = -1, a.hold = {}, a.heldMidi = 0, a.wrongMidi = 0, a.wrongFor = 0;
  a.heardTally.clear();
}

static void startPlayback(App& a, int fromOrder, bool countIn) {
  a.playFrom = fromOrder;
  a.gradeVi = 0;
  a.frames = a.hits = a.octs = 0;
  a.heardTally.clear();
  Performance p = perform(*a.song, a.bpm, fromOrder, countIn, a.set.sound, myInstrument(a.set));
  if (a.place.on) {  // Find my level: only the excerpt is played, so the run ends at its end
    std::erase_if(p.voices, [&](const Voice& v) { return v.ord >= a.place.end; });
    p.length = p.voices.empty() ? p.countIn : p.voices.back().start + p.voices.back().dur;
    std::erase_if(p.clicks, [&](const auto& c) { return c.first >= p.length; });
  }
  a.audio.play(std::move(p));
}

static void restartHere(App& a) {  // restart playback at the current note, e.g. with a new tempo or sound
  double t = a.audio.playTime();
  int from = a.playFrom;
  for (auto& v : a.audio.performance().voices) if (v.start <= t) from = v.ord;
  startPlayback(a, from, false);
}

static void setMic(App& a, bool on) {
  if (on == a.listen) return;
  a.listen = on && a.audio.startMic();
  if (!a.listen) a.audio.stopMic();
  a.silentFor = 0;
  a.micLast = a.audio.micSamples(), a.level = 0, a.peak = {}, a.hints = {}, a.noiseTake.reset();  // the mic may already be open (Find my range)
}

// The notes the run covered so far (runNotes(), progress.cpp), from the marks on the sheet.
static std::vector<NoteResult> runSoFar(const App& a) {
  std::vector<NoteResult> by(a.song->events.size());
  for (size_t i = 0; i < by.size() && i < a.grades.size(); i++) {
    const App::Grade g = a.grades[i];
    by[i].grade = g == App::Good ? NoteGrade::Good : g == App::Octave ? NoteGrade::Octave : g == App::Miss ? NoteGrade::Wrong : NoteGrade::None;
    if (i < a.heardMidi.size()) by[i].heard = a.heardMidi[i];
    if (i < a.holds.size()) by[i].hold = a.holds[i];
  }
  return runNotes(*a.song, a.order, by, myInstrument(a.set));
}

void showReview(App& a, const RunSummary& r, const SongProgress& before) {
  a.review = r;
  a.reviewBefore = before;
  a.reviewTips = coachTips(*a.song, r, myInstrument(a.set), 3, &a.reviewKinds);
  // the skill rating (#133): only with the rating on and my instrument rated. A partial run comes back not counted.
  a.reviewRating.reset();
  if (!a.set.rating || !a.progress.ratings.count(a.set.instrument)) return;
  const auto m = a.meta.find(a.current);
  const int song = m != a.meta.end() && m->second.rating ? m->second.rating : songRating(*a.song, myInstrument(a.set));
  const double tempo = a.bpm / (a.song->tempo ? a.song->tempo : Settings{}.tempo);  // songRating()'s default tempo
  a.reviewSong = effectiveSongRating(song, tempo, a.mode == App::Wait);
  a.reviewRating = rateRun(a.progress, a.set.instrument, a.reviewSong, r, today());
}

bool beingHeld(const App& a, int ev) {
  if (!a.listen || a.mode != App::Wait || !valid(a, a.holdK)) return false;
  int k = a.holdK;
  do if (a.order[k] == ev) return true;
  while (++k < (int)a.order.size() && tiedFromPrev(a, k));
  return false;
}

static void storeHold(App& a) {  // the held note's length so far, on the notes tied onto it too (the score draws it live)
  const HoldResult h = holdLength(noteBeats(*a.song, a.order, a.holdK), a.bpm, a.hold.seconds);
  int k = a.holdK;
  do a.holds[a.order[k]] = h;
  while (++k < (int)a.order.size() && tiedFromPrev(a, k));
}
static void finishHold(App& a) {  // the held note stopped
  if (a.holdK >= 0) storeHold(a), a.holdK = -1;
}

// ---------------- Find my level (#137): the placement test ----------------
// The next excerpt (placementNext()), or the summary when the test is over. Opens the song without recording it
// (not a recent song), in Play along at the written tempo from bar 1; the mic waits for Play.
static void nextExcerpt(App& a) {
  const std::string id = placementNext(a.place.now.r, a.place.done, a.place.candidates);
  if (id.empty()) { a.place.summary = true; return; }
  open(a, id);
  a.page = Screen::Practice;
  a.sel = -1, a.mode = App::PlayAlong, a.review.reset(), a.place.partial = false;
  if (a.song) a.place.end = placementEnd(*a.song, playOrder(*a.song)), a.bpm = float(a.song->tempo ? a.song->tempo : a.set.tempo);
}

// An excerpt's run ended: a whole one is rated like any run (rateRun) on the test's own copy of the rating, then the
// next excerpt opens; a partial one is played again.
static void excerptDone(App& a, const RunSummary& r) {
  a.place.partial = !r.whole;
  const auto c = std::find_if(a.place.candidates.begin(), a.place.candidates.end(), [&](auto& s) { return s.id == a.current; });
  if (!r.whole || !r.notes || c == a.place.candidates.end()) return;
  Progress test;  // the real rating changes only with Done
  test.ratings[a.place.instrument] = a.place.now;
  const double tempo = a.bpm / (a.song->tempo ? a.song->tempo : Settings{}.tempo);
  rateRun(test, a.place.instrument, effectiveSongRating(c->rating, tempo, a.mode == App::Wait), r, today());
  a.place.now = test.ratings[a.place.instrument];
  a.place.done.push_back({*c, r.score});
  nextExcerpt(a);
}

// Done (save) or Skip: the tested instrument's rating becomes the test's (only with Done and an excerpt played), the
// instrument practised before comes back, and `back` returns to Settings (onboarding shows itself again).
static void endPlacement(App& a, bool save, bool back) {
  a.audio.stop();
  a.inRun = false;
  setMic(a, false);
  a.place.saved = save && !a.place.done.empty();
  if (a.place.saved) {
    a.progress.ratings[a.place.instrument] = a.place.now;
    try { saveProgress(a.progress); } catch (const std::exception&) {}  // e.g. a read-only folder: kept in memory
  }
  a.set.instrument = a.place.before;
  a.place.on = a.place.summary = false;
  if (back && !a.place.fromOnboarding) a.page = Screen::Settings, a.settingsSection = 0;
}

const std::vector<PlacementSong>& placementSongs(App& a, const std::string& instrument) {
  // ponytail: judged once per instrument (and key) and song count; an edited bundled song shows after a restart
  static std::map<std::string, std::pair<size_t, std::vector<PlacementSong>>> cache;
  auto& [n, list] = cache[instrument + " " + a.set.whistle + " " + a.set.harp];
  if (n == a.ids.size() && n) return list;
  n = a.ids.size(), list.clear();
  const auto in = findInstrument(instrument, a.set.whistle, a.set.harp);
  for (auto& [id, m] : a.meta) {  // the bundled lessons and demo songs (their folders) that fit as written
    if (!in || !m.deleted.empty() || (m.folder != "Lessons" && m.folder != "Beginner" && m.folder != "Intermediate" && m.folder != "Advanced")) continue;
    const auto s = loadSong(id);
    if (s && playability(*s, *in).verdict == Playability::AsWritten)
      if (const int r = songRating(*s, *in)) list.push_back({id, r});
  }
  return list;
}

void startPlacement(App& a, const std::string& instrument, Rating start, bool fromOnboarding) {
  a.audio.stop();
  a.inRun = false;
  setMic(a, false);
  a.place = {};
  a.place.on = true, a.place.fromOnboarding = fromOnboarding;
  a.place.instrument = instrument, a.place.before = a.set.instrument;
  start.rd = RD_START;  // it moves a lot over the excerpts
  a.place.start = a.place.now = start;
  a.set.instrument = instrument;
  try { poll(a); } catch (const std::exception&) {}  // the song list, before the first frame (snapshots)
  a.place.candidates = placementSongs(a, instrument);
  nextExcerpt(a);
}

void snapPlacement(App& a, const std::string& scores) {
  const auto it = a.progress.ratings.find(a.set.instrument);
  startPlacement(a, a.set.instrument, it != a.progress.ratings.end() ? it->second : startRating(1), false);
  for (size_t i = 0; i < scores.size(); i = scores.find(':', i) == std::string::npos ? scores.size() : scores.find(':', i) + 1) {
    RunSummary r;  // a made-up run of the excerpt: "partial" stops early
    r.notes = 20, r.score = std::atoi(scores.c_str() + i), r.whole = scores.compare(i, 7, "partial") != 0;
    if (a.place.on && !a.place.summary) excerptDone(a, r);
  }
}

static void endRun(App& a) {  // the song finished or the player stopped: record the run and show the review
  finishHold(a);
  const std::vector<NoteResult> notes = runSoFar(a);
  if (notes.empty()) return;
  RunSummary r = summarize(*a.song, notes);
  if (a.place.on) {  // Find my level: the excerpt counts as the whole run; no review, not a score of the song
    const std::vector<int> excerpt(a.order.begin(), a.order.begin() + std::min(a.place.end, (int)a.order.size()));
    r.whole = wholeRun(*a.song, excerpt, notes, myInstrument(a.set));
    return excerptDone(a, r);
  }
  r.whole = wholeRun(*a.song, a.order, notes, myInstrument(a.set));  // a partial run isn't a best score
  const SongProgress before = songProgress(a.progress, a.current, a.set.instrument);
  recordRun(a.progress, a.current, a.set.instrument, r, today());
  showReview(a, r, before);  // also rates the run
  try { saveProgress(a.progress); } catch (const std::exception&) {}
}

// A run: Wait for me listens (the cursor waits on each note), Play along plays and listens, Listen only plays.
static bool running(const App& a) { return a.mode == App::Wait ? a.listen : a.audio.playing(); }
static void startRun(App& a) {
  a.inRun = true;
  a.review.reset();
  resetPractice(a);
  if (a.mode != App::Listen) setMic(a, true);
  if (a.mode != App::Wait) startPlayback(a, startOrder(a), a.set.countIn);
}
static void stopRun(App& a) {  // Pause, the end of the song, or the mic turned off during a run
  a.audio.stop();
  const bool run = a.inRun;
  a.inRun = false;
  if (a.mode != App::Listen) setMic(a, false);  // the run turned it on
  if (run) endRun(a);  // once: a later frame or mic click can't record it again
}

// Wait for me, each frame with the mic on: the hold of the note just played, then the note the cursor waits on.
static void waitForMe(App& a, float dt, float recent, const Instrument& me) {
  auto cents = [&](int midi) { return heardCents(a.heard, midi, me); };  // a voice: to the nearest octave of the note
  // re-articulation: a cut (pitch jump), a tongued dip in level, or a real gap (2+ frames)
  a.dropFrames = a.heard == 0 ? a.dropFrames + 1 : 0;
  auto released = [&](int midi) { return (a.heard > 0 && std::abs(cents(midi)) > 100) || (a.held > 0 && recent < a.held * 0.4f) || a.dropFrames >= 2; };
  if (a.holdK >= 0) {  // held from when it was first heard right until it isn't heard in tune for HOLD_RELEASE
    const int midi = a.song->events[a.order[a.holdK]].midi;
    const bool tongued = a.needRelease && a.held > 0 && recent < a.held * 0.4f;  // the repeat of a note: a new attack
    if (!a.hold.frame(judgeNote(a.heard, midi, a.set.tolerance, me) == MicNote::Right, dt) || tongued) finishHold(a);
    else storeHold(a);
  }
  a.cursor = a.holdK >= 0 ? a.order[a.holdK] : -1;  // the cursor stays on a note while it is held
  if (a.waitK >= (int)a.order.size()) {  // the last note played: the run ends when it stops
    if (a.holdK < 0) stopRun(a);
    if (a.heard > 0) a.held += (recent - a.held) * 0.2f;
    return;
  }
  const int ev = a.order[a.waitK];
  const Event& e = a.song->events[ev];
  if (a.cursor < 0) a.cursor = ev;
  const MicNote m = judgeNote(a.heard, e.midi, a.set.tolerance, me);
  if (released(e.midi)) a.needRelease = false;
  if (a.heard > 0) a.held += (recent - a.held) * 0.2f;
  // another note held steadily (a quarter second) before the right one: the first try counts, for the review
  const int heardM = a.heard > 0 ? (int)std::lround(a.heard) : 0;
  const bool stillHeld = a.heldMidi && sameHeard(heardM, a.heldMidi, me);  // the note just held, lingering: no try yet
  if (heardM && m != MicNote::Right && a.holdK < 0 && !stillHeld && a.grades[ev] == App::None) {
    a.wrongFor = heardM == a.wrongMidi ? a.wrongFor + dt : 0;
    a.wrongMidi = heardM;
    if (a.wrongFor >= 0.25) gradeWithTies(a, a.waitK, m == MicNote::Octave ? App::Octave : App::Miss), a.heardMidi[ev] = heardM;
  } else a.wrongFor = 0, a.wrongMidi = 0;
  if (m == MicNote::Right && !a.needRelease) {
    a.stable += dt;
    if (a.stable >= 0.08) {
      finishHold(a);
      if (a.grades[ev] == App::None) gradeWithTies(a, a.waitK, App::Good);
      a.holdK = a.waitK, a.hold = {a.stable}, a.heldMidi = e.midi;  // the hold started when it was first heard right
      storeHold(a);
      a.waitK = firstNoteFrom(a, a.waitK + 1);
      a.needRelease = a.waitK < (int)a.order.size() && sameHeard(a.song->events[a.order[a.waitK]].midi, e.midi, me);  // a singer's octave leap too
      a.stable = 0;
    }
  } else a.stable = 0;
}

void practiceUpdate(App& a, float dt) {
  if (a.place.on && a.page != Screen::Practice) endPlacement(a, false, false);  // left Practice: a skip
  if (!a.song) { a.audio.stop(); a.practiceFor.clear(); return; }
  auto order = playOrder(*a.song);
  if (a.practiceFor != a.current || order != a.order || a.grades.size() != a.song->events.size()) {  // new or edited song
    a.audio.stop();
    a.inRun = false;  // the run was of the old song
    if (a.practiceFor != a.current) a.bpm = a.song->tempo ? (float)a.song->tempo : (float)a.set.tempo, a.review.reset();
    a.practiceFor = a.current;
    a.order = std::move(order);
    a.cursor = -1;
    resetPractice(a);
  }
  if (a.sel != a.lastSel) {  // clicking a note moves the "wait for me" cursor there
    a.lastSel = a.sel;
    if (a.mode == App::Wait && a.sel >= 0) { a.waitK = firstNoteFrom(a, startOrder(a)); a.needRelease = false; }
  }

  // microphone -> heard pitch
  a.heard = 0;
  float recent = 0;  // level of the last ~10 ms, to catch tongued gaps shorter than the pitch window
  const Instrument me = myInstrument(a.set);  // I sound in my instrument's octave, whatever the song was written for
  if (a.listen) {
    const MicSearch ms = micSearch(me, a.audio.micRate());
    static std::vector<float> buf;
    buf.resize(ms.window);
    int n = a.audio.latest(buf.data(), (int)buf.size());
    float level = n ? rms(buf.data(), n) : 0;
    recent = n ? rms(buf.data() + n - 512, 512) : 0;
    a.silentFor = level > 1e-5f ? 0 : a.silentFor + dt;
    // under the gate too: "too quiet" looks for a note the gate threw away (MicHints)
    const float hz = n && level >= a.set.gate / 2 ? detectPitch(buf.data(), n, a.audio.micRate(), ms.fmin, ms.fmax) : 0;
    if (hz > 0 && level > a.set.gate) a.heard = (float)writtenMidiFromFreq(hz, me.octave);
    const long long now = a.audio.micSamples(), fresh = std::max(0LL, now - a.micLast);  // timers count samples, not frames
    a.micLast = now;
    a.level = level;
    a.peak.update(level, fresh, a.audio.micRate());
    if (a.noiseTake) {
      const int m = (int)std::min<long long>(fresh, n);
      a.noiseTake->add(buf.data() + n - m, m);
      if (a.noiseTake->done()) a.set.gate = a.noiseTake->gate(), a.noiseTake.reset(), a.hints = {};
    } else a.hints.update(level, a.set.gate, hz > 0, std::min<long long>(fresh, n), a.audio.micRate());  // a long gap isn't this window's
  }

  int prevCursor = a.cursor;
  a.cursor = -1;
  if (a.audio.playing()) {
    const Performance& p = a.audio.performance();
    double t = a.audio.playTime();
    for (auto& v : p.voices) if (t >= v.start && t < v.start + v.dur) a.cursor = v.ev;
    if (a.listen && a.mode == App::PlayAlong) {  // grade each note once its time has passed
      double tl = t - a.set.latencyMs / 1000.0;
      while (a.gradeVi < p.voices.size() && tl >= p.voices[a.gradeVi].start + p.voices[a.gradeVi].dur) {
        const Voice& v = p.voices[a.gradeVi];
        if (a.frames > 0 && v.ord >= 0 && v.ord < (int)a.order.size()) {
          const App::Grade g = a.hits * 2 >= a.frames ? App::Good : a.octs * 2 >= a.frames ? App::Octave : App::Miss;
          gradeWithTies(a, v.ord, g);
          int heard = 0, most = 0;  // what was played instead: the wrong note heard most often
          for (auto [midi, n] : a.heardTally) if (midi != v.midi && n > most) heard = midi, most = n;
          a.heardMidi[a.order[v.ord]] = g == App::Good ? 0 : heard;
        }
        a.frames = a.hits = a.octs = 0;
        a.heardTally.clear();
        a.gradeVi++;
      }
      if (a.gradeVi < p.voices.size()) {
        const Voice& v = p.voices[a.gradeVi];
        if (tl >= v.start + v.dur * 0.25 && tl < v.start + v.dur - v.gap) {  // skip the attack and graces
          a.frames++;
          MicNote m = judgeNote(a.heard, v.midi, a.set.tolerance, me);
          a.hits += m == MicNote::Right;
          a.octs += m == MicNote::Octave;
          if (a.heard > 0) a.heardTally[(int)std::lround(a.heard)]++;
        }
      }
    }
  } else {
    if (a.audio.performance().length > 0) a.audio.stop();  // finished (the device; the performance stays)
    if (a.inRun && a.mode != App::Wait) stopRun(a);  // play along or listen: the song ended
    if (a.listen && a.mode == App::Wait) waitForMe(a, dt, recent, me);
  }
  if (a.cursor < 0 && prevCursor >= 0) a.cursorSys = -1;
}

// ---------------- small drawing helpers ----------------
constexpr float PI = 3.14159265f;
static ImDrawList* dl() { return ImGui::GetWindowDrawList(); }
static ImU32 col(ImU32 c) { return ImGui::GetColorU32(c); }  // faded inside BeginDisabled()

// Note names with real accidentals, like the mockups: "F♯4", "B♭"
static std::string pretty(const std::string& name) {
  std::string out;
  for (char c : name) out += c == '#' ? "♯" : c == 'b' ? "♭" : std::string(1, c);
  return out;
}
static std::string noteLabel(const App& a, int midi, bool octave = true) {
  std::string n = noteName(spell(a.song->key, midi));
  if (!octave) while (!n.empty() && isdigit((unsigned char)n.back())) n.pop_back();
  return pretty(n);
}

static void text(const std::string& s, float size, Weight w, ImU32 c) {
  ImGui::PushFont(font(w), size);
  ImGui::PushStyleColor(ImGuiCol_Text, c);
  ImGui::TextUnformatted(s.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
}
static ImVec2 textSize(const std::string& s, float size, Weight w) { return font(w)->CalcTextSizeA(size, FLT_MAX, 0, s.c_str()); }
static void textRight(const std::string& s, float size, Weight w, ImU32 c, float right) {  // on the same line, ending at x = right
  ImGui::SameLine();
  ImGui::SetCursorScreenPos({right - textSize(s, size, w).x, ImGui::GetCursorScreenPos().y});  // (SameLine(x) is off inside a group)
  text(s, size, w, c);
}

// A small static pill (the song's key, meter, level; the hearing chip)
static void tag(const std::string& label, ImU32 fg, ImU32 bg, const char* ic = nullptr) {
  ImFont* f = font(ExtraBold);
  const float fs = 13, h = 26, iw = ic ? 18 : 0;
  const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, label.c_str()), o = ImGui::GetCursorScreenPos();
  const float w = ts.x + 20 + iw;
  ImGui::Dummy({w, h});
  dl()->AddRectFilled(o, o + ImVec2(w, h), col(bg), h / 2);
  if (ic) drawIcon(dl(), ic, {o.x + 17, o.y + h / 2}, 14, col(fg));
  dl()->AddText(f, fs, {o.x + 10 + iw, o.y + (h - ts.y) / 2}, col(fg), label.c_str());
}

// A flat button with an optional icon; `on` shows it pressed in (the metronome), `menu` adds a chevron (opens a list)
static float flatW(const std::string& label, const char* ic, bool menu = false) { return textSize(label, 14, ExtraBold).x + 28 + (ic ? 26 : 0) + (menu ? 20 : 0); }
static bool flatButton(const char* id, const std::string& label, const char* ic, bool on = false, bool menu = false) {
  const Palette& p = pal();
  const float w = flatW(label, ic, menu), h = ui::touch;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton(id, {w, h});
  ImU32 face = on ? mix(p.panel, p.go, 0.3f) : p.raised;
  if (ImGui::IsItemHovered()) face = mix(face, p.text, 0.08f);
  const ImU32 ink = on ? p.goSoft : p.text;
  dl()->AddRectFilled(o, o + ImVec2(w, h), col(face), ui::radiusSmall);
  float x = o.x + 14;
  if (ic) drawIcon(dl(), ic, {x + 9, o.y + h / 2}, 18, col(ink)), x += 26;
  const ImVec2 ts = textSize(label, 14, ExtraBold);
  dl()->AddText(font(ExtraBold), 14, {x, o.y + (h - ts.y) / 2}, col(ink), label.c_str());
  if (menu) drawIcon(dl(), "chevron-down", {o.x + w - 22, o.y + h / 2}, 16, col(p.muted));
  return pressed;
}

// A coloured square badge in front of a tip or a review row: an icon, or a short text ("8", "!")
static void badge(const char* ic, const char* txt, ImU32 fg, ImU32 bg, float size = 28) {
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({size, size});
  dl()->AddRectFilled(o, o + ImVec2(size, size), col(bg), 8);
  const ImVec2 c = o + ImVec2(size, size) * 0.5f;
  if (ic) drawIcon(dl(), ic, c, size * 0.6f, col(fg));
  else {
    const ImVec2 ts = textSize(txt, 15, Black);
    dl()->AddText(font(Black), 15, c - ts * 0.5f, col(fg), txt);
  }
}
static void tipBadge(TipKind k) {
  const Palette& p = pal();
  switch (k) {
    case TipKind::Wrong: badge(nullptr, "!", p.gold, mix(p.panel, p.gold, 0.22f)); break;
    case TipKind::Octave: badge(nullptr, "8", p.octave, mix(p.panel, p.octave, 0.22f)); break;
    case TipKind::Missed: badge("mic-off", nullptr, p.soft, p.raised); break;
    case TipKind::Short: case TipKind::Long: badge("clock", nullptr, p.info, p.infoTint); break;
    case TipKind::Praise: badge("check", nullptr, p.goSoft, p.goTint); break;
  }
}
static void tips(const std::vector<std::string>& list, const std::vector<TipKind>& kinds) {
  for (size_t i = 0; i < list.size(); i++) {
    const float x = ImGui::GetCursorPosX();
    tipBadge(i < kinds.size() ? kinds[i] : TipKind::Praise);
    ImGui::SameLine(x + 38);
    ImGui::PushTextWrapPos(0);
    ImGui::PushStyleColor(ImGuiCol_Text, pal().soft);
    ImGui::TextWrapped("%s", list[i].c_str());
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
  }
}

// A box in a lighter tone inside a card or the review (the mockups' inner panels)
static void beginBox(const char* id) {
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal().raised);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ui::radiusCard);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16, 16});
  ImGui::BeginChild(id, {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
}

// A horizontal bar: track, then the filled part
static void bar(float w, float h, float fill, ImU32 c) {
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({w, h});
  dl()->AddRectFilled(o, o + ImVec2(w, h), col(pal().line), h / 2);
  if (fill > 0) dl()->AddRectFilled(o, o + ImVec2(w * std::min(fill, 1.0f), h), col(c), h / 2);
}

// ---------------- the transport card ----------------
// The mic level meter (#110): grey under the noise gate, green over it, a marker at the gate and the peak tick.
// Click or drag moves the gate, the same setting as Settings > Noise gate.
static void levelMeter(App& a, float w) {
  const Palette& p = pal();
  const float h = 20;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##level", {w, h});
  if (ImGui::IsItemActive()) a.set.gate = gateAt((ImGui::GetIO().MousePos.x - o.x) / w);
  if (ImGui::IsItemHovered() || ImGui::IsItemActive())
    ImGui::SetTooltip(tr("Mic level. Sounds under the marker (noise gate, %.0f dB) are ignored: click or drag to move it, from -60 to -20 dB (also in Settings). The right third is the loud range."), levelDb(a.set.gate));
  auto x = [&](float level) { return o.x + meterPos(level) * w; };
  const float g = x(a.set.gate), l = x(a.level), pk = x(a.peak.peak), y0 = o.y + 5, y1 = o.y + h - 5;
  const ImU32 grey = mix(p.line, p.text, 0.3f);
  dl()->AddRectFilled({o.x, y0}, {o.x + w, y1}, col(p.line), 5);
  if (a.listen) {
    dl()->AddRectFilled({o.x, y0}, {std::min(l, g), y1}, col(grey), 5);
    if (l > g) dl()->AddRectFilled({g, y0}, {l, y1}, col(p.go));
    if (a.peak.peak > 0) dl()->AddLine({pk, y0}, {pk, y1}, col(a.peak.peak > a.set.gate ? p.go : grey), 2);
  }
  dl()->AddRectFilled({g - 2, o.y}, {g + 2, o.y + h}, col(p.text), 2);
}

// SameLine when the next control (w px wide) fits in what's left of the row, otherwise it starts the next row (#112).
// Controls are centred on the row's tallest one (the Play button). Returns false on a new row.
struct Row { float top = 0; int n = 0; };
static void place(Row& r, float w, float h) {
  constexpr float rowH = 57;  // the primary button with its drop
  if (r.n++) {
    ImGui::SameLine(0, 12);
    if (w > ImGui::GetContentRegionAvail().x) ImGui::NewLine(), r.top = ImGui::GetCursorPosY();
  } else r.top = ImGui::GetCursorPosY();
  ImGui::SetCursorPosY(r.top + (rowH - h) / 2);
}

// The sound John plays the tune with: its name, and the list to pick it (the transport's sound button; More on a phone)
static std::string soundLabel(const App& a) {
  return a.set.sound.empty() ? instName(myInstrument(a.set)) : instName(a.set.sound, a.set.whistle, a.set.harp);
}
static void soundList(App& a) {
  const bool playing = a.audio.playing();
  const std::string mine = instName(myInstrument(a.set));
  if (ImGui::Selectable(trf("%s (mine)", mine.c_str()).c_str(), a.set.sound.empty())) { a.set.sound.clear(); if (playing) restartHere(a); }
  for (auto& id : SOUNDS)
    if (ImGui::Selectable(instName(id, a.set.whistle, a.set.harp).c_str(), a.set.sound == id)) { a.set.sound = id; if (playing) restartHere(a); }
}

void transportBar(App& a) {
  const Palette& p = pal();
  // a phone (ui::narrow()), like the Phone mockup: the modes across the top, then back, Play (the rest of the row) and the
  // metronome as an icon, then tempo and the mic; the sound is in More
  const bool phone = ui::narrow();
  Row row;
  // the mode: wait for me, play along, listen
  const std::string modes[] = {tr("Wait for me"), tr("Play along"), tr("Listen")};
  auto modeControl = [&](float width) {
    int mode = a.mode;
    ImGui::BeginDisabled(a.place.on);  // Find my level is played along
    const bool picked = segmented("mode", mode, {modes[0].c_str(), modes[1].c_str(), modes[2].c_str()}, width);
    ImGui::EndDisabled();
    if (picked) {
      a.audio.stop();  // a new mode drops the run
      setMic(a, false);
      a.inRun = false;
      a.mode = mode;
      resetPractice(a);
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", tr("Wait for me: the cursor waits on each note until you play it in tune.\nPlay along: play with the backing; notes turn green (right), red (wrong) or orange (wrong octave). Use headphones, or turn Melody off in More and follow the metronome.\nListen: John plays the tune, the mic stays off."));
  };
  if (phone) place(row, ImGui::GetContentRegionAvail().x, 44), modeControl(ImGui::GetContentRegionAvail().x), row.n = 0;
  // back to start: a fresh run from the first note
  place(row, ui::touch, ui::touch);
  if (iconButton("##start", "skip-back", tr("Back to the start"))) {
    a.sel = -1;
    resetPractice(a);
    if (a.audio.playing()) startPlayback(a, 0, a.set.countIn);
  }
  const bool on = running(a);
  const bool space = ImGui::IsKeyPressed(ImGuiKey_Space, false) && !ImGui::GetIO().WantTextInput && !a.review;
  const float metW = flatW("", "metronome"), playW = phone ? std::max(120.0f, ImGui::GetContentRegionAvail().x - ui::touch - metW - 24) : 150;
  place(row, playW, 57);
  if (primaryButton(L(on ? "Pause" : "Play").c_str(), on ? "pause" : "play", playW) || space) on ? stopRun(a) : startRun(a);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", a.mode == App::Wait ? tr("Space. Listens from the selected note: the cursor waits until you play each note in tune.")
                            : a.set.countIn ? tr("Space. Starts from the selected note, after a one-bar count-in.") : tr("Space. Starts from the selected note."));

  if (phone) {  // the metronome as an icon, right of Play
    place(row, metW, ui::touch);
    if (flatButton("##metronome", "", "metronome", a.set.metronome)) a.set.metronome = !a.set.metronome;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Metronome"));
  } else {
    float modesW = 4 * 4;
    for (auto& m : modes) modesW += textSize(m, 14, ExtraBold).x + 32;
    place(row, modesW, 44);
    modeControl(0);
  }

  // tempo
  const float bpmW = phone ? 48 : 64;
  place(row, 36 * 2 + bpmW + 16, 44);
  ImGui::BeginGroup();
  auto tempo = [&](const char* label, float step) {
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
    ImGui::PushFont(font(Black), 20);
    const bool pressed = ImGui::Button(label, {36, 36});
    ImGui::PopFont();
    ImGui::PopItemFlag();
    if (pressed) {
      a.bpm = std::clamp(std::round(a.bpm / 5) * 5 + step, 40.0f, 220.0f);
      if (a.audio.playing()) restartHere(a);  // with the new tempo
    }
  };
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4);
  tempo("−###slower", -5);
  ImGui::SameLine(0, 8);
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({bpmW, 36});
  if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Quarter notes per minute (song tempo: %s)"), a.song->tempo ? std::to_string(a.song->tempo).c_str() : tr("not set"));
  const std::string bpm = std::to_string((int)std::lround(a.bpm));
  const ImVec2 bs = textSize(bpm, 18, Black), ls = textSize(tr("BPM"), 11, ExtraBold);
  dl()->AddText(font(Black), 18, {o.x + bpmW / 2 - bs.x / 2, o.y - 1}, col(p.text), bpm.c_str());
  dl()->AddText(font(ExtraBold), 11, {o.x + bpmW / 2 - ls.x / 2, o.y + 21}, col(p.muted), tr("BPM"));
  ImGui::SameLine(0, 8);
  tempo("+###faster", 5);
  ImGui::EndGroup();

  // metronome, the sound John plays
  if (!phone) {
    place(row, flatW(tr("Metronome"), "metronome"), ui::touch);
    if (flatButton("##metronome", tr("Metronome"), "metronome", a.set.metronome)) a.set.metronome = !a.set.metronome;
    const std::string sound = trf("%s sound", soundLabel(a).c_str());
    place(row, flatW(sound, "headphones", true), ui::touch);
    if (flatButton("##sound", sound, "headphones", false, true)) ImGui::OpenPopup("sounds");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Which instrument plays the tune (saved, also in Settings). The notes sound in your instrument's octave."));
    if (ImGui::BeginPopup("sounds")) { soundList(a); ImGui::EndPopup(); }
  }

  // the mic: on/off, the level meter with the noise gate, Auto (#110); on the right when the row has room
  const std::string autoLabel = std::string(a.noiseTake ? tr("Cancel") : tr("Auto"));
  // a phone: beside the tempo, the meter as wide as the row leaves; without Auto when that's too narrow (Settings has it)
  const float rest = ImGui::GetContentRegionAvail().x - (36 * 2 + bpmW + 16) - 12 - (12 + 28 + 10 + 8) - 2;
  const bool autoShown = !phone || rest - textSize(autoLabel, 12, ExtraBold).x - 30 >= 60;
  const float autoW = autoShown ? textSize(autoLabel, 12, ExtraBold).x + 20 : 0;
  const float meterW = phone ? std::clamp(rest - (autoShown ? autoW + 10 : 0), 50.0f, 120.0f) : 120;
  const float pillW = 12 + 28 + 10 + meterW + (autoShown ? 10 + autoW : 0) + 8;
  place(row, pillW, 44);
  if (ImGui::GetContentRegionAvail().x > pillW) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - pillW);
  const ImVec2 po = ImGui::GetCursorScreenPos();
  dl()->AddRectFilled(po, po + ImVec2(pillW, 44), col(p.ground), ui::radius);
  ImGui::BeginGroup();
  ImGui::SetCursorScreenPos(po + ImVec2(8, 8));
  if (ImGui::InvisibleButton("##mic", {32, 28})) {
    if (a.mode == App::Wait) a.listen ? stopRun(a) : startRun(a);
    else if (a.listen && a.inRun && a.mode == App::PlayAlong) stopRun(a);  // the mic off ends the run: it is recorded
    else setMic(a, !a.listen);
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", a.listen ? tr("The mic is on. Click to turn it off.") : tr("The mic is off. Click to turn it on (Play turns it on too)."));
  drawIcon(dl(), a.listen ? "mic" : "mic-off", ImGui::GetItemRectMin() + ImVec2(16, 14), 18, col(a.listen ? p.go : p.muted));
  ImGui::SameLine(0, 6);
  ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x, po.y + 12});
  levelMeter(a, meterW);
  if (autoShown) {
    ImGui::SameLine(0, 10);
    ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x, po.y + 6});
    ImGui::BeginDisabled(!a.listen);
    ImGui::PushFont(font(ExtraBold), 12);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10, 8});
    if (ImGui::Button((autoLabel + "###auto").c_str(), {autoW, 32})) {  // cancel: the device may have stopped
      if (a.noiseTake) a.noiseTake.reset();
      else a.noiseTake.emplace(a.audio.micRate());
    }
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s", a.listen ? tr("Stay quiet for a second: sets the noise gate just above the room noise.") : tr("Turn the mic on first: Auto listens to the room for a second."));
  }
  ImGui::EndGroup();
  if (!a.audio.error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, p.wrong);
    ImGui::TextWrapped("%s", a.audio.error.c_str());
    ImGui::PopStyleColor();
  }
}

// ---------------- the header ----------------
// The More menu: every setting the transport has no room for (playback, mic, sheet) and Reset marks.
static void moreMenu(App& a) {
  Song& s = *a.song;
  const Instrument me = myInstrument(a.set);
  ImGui::PushItemWidth(260);
  sectionLabel(tr("PLAYBACK"));
  ImGui::SliderFloat("##vol", &a.set.volume, 0, 1, tr("volume %.1f"));
  bool melody = a.audio.melody;
  if (toggle(L("Melody").c_str(), &melody)) a.audio.melody = melody;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Off: only the metronome plays, so the mic doesn't hear the tune in Play along."));
  toggle(L("Count-in").c_str(), &a.set.countIn);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("One bar of clicks before Play along and Listen start."));
  if (ui::narrow()) {  // a phone's transport has no room for the sound button
    if (ImGui::BeginCombo(L("Sound").c_str(), soundLabel(a).c_str())) { soundList(a); ImGui::EndCombo(); }
  }
  ImGui::Spacing();
  sectionLabel(tr("MICROPHONE"));
  ImGui::SliderFloat("##tol", &a.set.tolerance, 10, 100, tr("tolerance %.0fc"));
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("How far from the note (in cents, 100 = a semitone) still counts as right."));
  ImGui::SliderFloat("##gate", &a.set.gate, 0.001f, 0.1f, tr("mic gate %.3f"), ImGuiSliderFlags_Logarithmic);
  ImGui::SliderFloat("##latency", &a.set.latencyMs, 0, 300, tr("latency %.0f ms"));
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("How late the mic hears you in Play along (also in Settings)."));
  ImGui::Spacing();
  sectionLabel(tr("SHEET"));
  const bool noHints = !me.hints;  // only the whistle has hints so far
  ImGui::BeginDisabled(noHints);
  bool shown = a.set.hints && !noHints;  // off while disabled; a.set.hints keeps the choice for a whistle
  if (toggle(L("Instrument hints").c_str(), &shown) && !noHints) a.set.hints = shown;
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    if (noHints) ImGui::SetTooltip(tr("No hints for the %s yet"), instName(me).c_str());
    else ImGui::SetTooltip("%s", tr("Show fingering charts and fingerings for the notes"));
  }
  toggle(L("Show all marks").c_str(), &a.set.allMarks);
  if (ImGui::IsItemHovered()) {  // marks my instrument can't play are hidden (#86): say how many
    const int n = hiddenMarks(s, me);
    const std::string written = instName(instrumentOf(s));
    ImGui::SetTooltip("%s%s", tr("Show every technique mark of the song, also those your instrument doesn't play"),
                      n ? ("\n" + (n == 1 ? trf("1 %s ornament hidden", written.c_str()) : trf("%d %s ornaments hidden", n, written.c_str()))).c_str() : "");
  }
  if (std::any_of(s.events.begin(), s.events.end(), [](const Event& e) { return !e.lyric.empty(); }))
    toggle(L("Show lyrics").c_str(), &a.set.lyrics);
  ImGui::SliderFloat("###zoom", &a.set.zoom, 6, 16, tr("zoom %.0f"));
#ifdef __EMSCRIPTEN__
  if (a.originalOf.count(a.current)) {
    toggle(L("Show the original image").c_str(), &a.showOriginal);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("The image this song was read from, next to the sheet"));
  }
#endif
  ImGui::PopItemWidth();
  ImGui::Spacing();
  if (secondaryButton(L("Reset marks").c_str(), "rotate-ccw")) { resetPractice(a); a.review.reset(); ImGui::CloseCurrentPopup(); }
}

static void header(App& a, float w) {
  const Palette& p = pal();
  Song& s = *a.song;
  static float rightW = 200;  // the right-hand buttons' width last frame (the Playing on switcher goes there too)
  const bool under = w - rightW - 16 < 300;  // narrow: the buttons go under the title, wrapping
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const bool phone = ui::narrow();  // a smaller title, the facts as one line, Techniques as an icon; no Songs link (the tab bar has it)
  ImGui::BeginGroup();
  // Songs › folder
  if (!phone) {
    ImGui::PushFont(font(ExtraBold), 13);
    ImGui::PushStyleColor(ImGuiCol_TextLink, p.muted);
    if (ImGui::TextLink(L("Songs").c_str())) a.page = Screen::Songs;
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 4);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(p.muted), "› %s", tr(s.folder.empty() ? "Unsorted" : s.folder.c_str()));
    ImGui::PopFont();
  }
  ImGui::PushFont(font(Black), phone ? 22 : 30);
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (under ? w : std::max(200.0f, w - rightW - 16)));
  ImGui::TextWrapped("%s", songText(s, s.title).c_str());
  ImGui::PopTextWrapPos();
  ImGui::PopFont();
  static const std::pair<const char*, ImU32 Palette::*> LEVELS[] = {{"Beginner", &Palette::gold}, {"Intermediate", &Palette::info}, {"Advanced", &Palette::octave}};
  if (phone) {
    ImGui::PushFont(font(ExtraBold), 13);
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextWrapped("%s · %s · %s", keyName(s.key).c_str(), s.meter.c_str(), tr(s.folder.empty() ? "Unsorted" : s.folder.c_str()));
    ImGui::PopStyleColor();
    ImGui::PopFont();
  } else {
    tag(keyName(s.key), p.soft, p.raised);
    ImGui::SameLine(0, 8);
    tag(s.meter, p.soft, p.raised);
    for (auto& [level, c] : LEVELS)
      if (s.folder == level) ImGui::SameLine(0, 8), tag(tr(level), p.*c, p.raised, "star");
  }
  ImGui::EndGroup();
  const float bottom = ImGui::GetItemRectMax().y;
  // right: Playing on, Techniques, More
  ImGui::SetCursorScreenPos(under ? ImVec2(o.x, bottom + 12) : ImVec2(o.x + w - rightW, bottom - ui::touch - 3));
  auto flow = [&](float bw) {  // beside the last button, or under it when the header is narrower than the row
    ImGui::SameLine();
    if (under && ImGui::GetCursorScreenPos().x + bw > o.x + w) ImGui::NewLine();
  };
  ImGui::BeginGroup();
  instrumentSwitcher(a);
  flow(phone ? ui::touch : textSize(tr("Techniques"), 15, ExtraBold).x + 23 + ui::touch);  // secondaryButton's width
  if (phone ? iconButton("##techniques", "pencil", tr("Techniques")) : secondaryButton(L("Techniques").c_str(), "pencil")) a.showTechniques = !a.showTechniques;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("The selected note's techniques and comment: click a note, then edit them in the panel on the right"));
  flow(ui::touch);
  if (iconButton("##more", "ellipsis", tr("More: volume, count-in, tolerance, sheet options, reset marks"))) ImGui::OpenPopup("more");
  ImGui::EndGroup();
  if (!under) rightW = ImGui::GetItemRectSize().x;  // under the title it may wrap: keep the one-row width
  ImGui::SetNextWindowPos({o.x + w, ImGui::GetItemRectMax().y + 6}, ImGuiCond_Always, {1, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16, 16});
  if (ImGui::BeginPopup("more")) { moreMenu(a); ImGui::EndPopup(); }
  ImGui::PopStyleVar();
  ImGui::SetCursorScreenPos({o.x, std::max(bottom, ImGui::GetItemRectMax().y) + 16});
}

// ---------------- the coach panel ----------------
// The note to play now, as an index into a.order: the cursor's (playback, wait for me), else the selected note.
static int nowK(const App& a) {
  int k = -1;
  if (a.cursor >= 0)
    for (int i = a.audio.playing() ? a.playFrom : 0; i < (int)a.order.size() && k < 0; i++) if (a.order[i] == a.cursor) k = i;
  if (k < 0) k = a.listen && a.mode == App::Wait ? a.waitK : startOrder(a);
  return firstNoteFrom(a, std::max(0, k));
}

// The big fingering chart: six holes, top hand first, on a paper pill; + under it for the second octave
static void bigChart(const Fingering& f, bool light) {
  const Palette& p = pal();
  const float r = 12, gap = 7, padY = 12, w = 48, h = padY * 2 + 6 * r * 2 + 5 * gap + 8 + (f.octave ? 22 : 0);
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({w, h});
  dl()->AddRectFilled(o, o + ImVec2(w, h), col(light ? p.raised : p.paper), w / 2);  // paper is the light card itself
  for (int i = 0; i < 6; i++) {
    const ImVec2 c = {o.x + w / 2, o.y + padY + r + i * (2 * r + gap) + (i >= 3 ? 8 : 0)};  // a gap between the hands
    const char hole = i < (int)f.holes.size() ? f.holes[i] : 'O';
    if (hole == 'X') dl()->AddCircleFilled(c, r, col(p.ink));
    else dl()->AddCircle(c, r - 1, col(p.ink), 0, 2);
    if (hole == 'H') dl()->PathArcTo(c, r, PI / 2, PI * 1.5f), dl()->PathFillConvex(col(p.ink));
  }
  if (f.octave) {
    const std::string plus(f.octave, '+');
    const ImVec2 ts = textSize(plus, 20, Black);
    dl()->AddText(font(Black), 20, {o.x + (w - ts.x) / 2, o.y + h - padY - 22}, col(p.ink), plus.c_str());
  }
}

static void playNowCard(App& a, const Instrument& me) {
  const Palette& p = pal();
  const int k = nowK(a);
  if (k >= (int)a.order.size()) return;
  const Event& e = a.song->events[a.order[k]];
  const bool whistle = me.hints && a.set.hints;
  const Fingering f = finger(me.key, e.midi);
  beginCard("playnow");
  ImGui::BeginGroup();
  if (whistle && f.ok) bigChart(f, a.set.light), ImGui::SameLine(0, 16);
  ImGui::BeginGroup();
  sectionLabel(tr("PLAY NOW"));
  text(noteLabel(a, e.midi, !whistle), 52, Black, p.text);
  std::string where = whistle ? (f.octave ? tr("Second octave") : tr("Low octave")) : "";
  if (!e.lyric.empty()) where += (where.empty() ? "" : " · ") + ("“" + e.lyric + "”");
  if (!where.empty()) text(where, 13, ExtraBold, p.soft);
  const int k1 = firstNoteFrom(a, k + 1), k2 = k1 < (int)a.order.size() ? firstNoteFrom(a, k1 + 1) : k1;
  auto name = [&](int i) { return noteLabel(a, a.song->events[a.order[i]].midi, false); };
  const std::string next = k1 >= (int)a.order.size() ? tr("The last note")
                         : k2 >= (int)a.order.size() ? trf("Next: %s", name(k1).c_str())
                                                      : trf("Next: %s, then %s", name(k1).c_str(), name(k2).c_str());
  ImGui::PushFont(font(ExtraBold), 12);
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", next.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::EndGroup();
  ImGui::EndGroup();
  endCard();
}

// The hearing chip for the written MIDI heard (fractional): against the note to play when there is one (a voice: any
// octave), else against the nearest note. Shared by the Hearing card and the narrow windows' coach strip.
struct Verdict { std::string chip; ImU32 fg, bg; const char* ic; MicNote verdict; bool inTune; };
static Verdict hearingVerdict(const App& a, const Instrument& me, int want) {
  const Palette& p = pal();
  const int m = (int)std::lround(a.heard);
  const float c = (a.heard - m) * 100;
  const bool inTune = std::abs(c) <= a.set.tolerance;
  const MicNote verdict = want ? judgeNote(a.heard, want, a.set.tolerance, me) : inTune ? MicNote::Right : MicNote::Wrong;
  Verdict v{tr("In tune"), p.goSoft, p.goTint, "check", verdict, inTune};
  if (verdict == MicNote::Octave) v = {m > want ? tr("Octave too high") : tr("Octave too low"), p.octave, mix(p.panel, p.octave, 0.22f), nullptr, verdict, inTune};
  else if (verdict != MicNote::Right && (!want || m % 12 == want % 12 || inTune))
    v = {c > 0 ? tr("A bit sharp") : tr("A bit flat"), p.octave, mix(p.panel, p.octave, 0.22f), nullptr, verdict, inTune};
  else if (verdict != MicNote::Right) v = {tr("Wrong note"), p.wrong, mix(p.panel, p.wrong, 0.22f), "x", verdict, inTune};
  return v;
}
static float tagW(const std::string& label, const char* ic) { return textSize(label, 13, ExtraBold).x + 20 + (ic ? 18 : 0); }

// The written note under the cursor, 0 = none
static int wantMidi(const App& a) {
  return a.cursor >= 0 && a.cursor < (int)a.song->events.size() && a.song->events[a.cursor].kind == Kind::Note ? a.song->events[a.cursor].midi : 0;
}

static void hearingCard(App& a, const Instrument& me) {
  const Palette& p = pal();
  beginCard("hearing");
  const float w = ImGui::GetContentRegionAvail().x, right = ImGui::GetCursorScreenPos().x + w;
  sectionLabel(tr("HEARING"));
  const int want = wantMidi(a);
  const bool whistle = me.hints && a.set.hints;
  if (a.listen && a.heard > 0) {
    const int m = (int)std::lround(a.heard);
    const float c = (a.heard - m) * 100;
    const Verdict v = hearingVerdict(a, me, want);
    const MicNote verdict = v.verdict;
    const bool inTune = v.inTune;
    ImGui::SameLine(right - tagW(v.chip, v.ic) - ImGui::GetWindowPos().x);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 5);
    tag(v.chip, v.fg, v.bg, v.ic);
    text(noteLabel(a, m), 28, Black, p.text);
    ImGui::SameLine(0, 8);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10);
    text(trf("%+.0f cents", c), 16, ExtraBold, inTune ? p.goSoft : p.octave);
    if (verdict == MicNote::Octave && whistle)
      text(m > want ? tr("Blow softer for the low octave.") : tr("Blow harder for the second octave."), 13, ExtraBold, p.octave);
    // the cents meter: -50..+50, the tolerance band around the middle
    const ImVec2 o = ImGui::GetCursorScreenPos() + ImVec2(0, 4);
    ImGui::Dummy({w, 22});
    const float h = 14, band = std::min(a.set.tolerance, 50.0f) / 100 * w, mid = o.x + w / 2;
    dl()->AddRectFilled(o, o + ImVec2(w, h), col(p.line), h / 2);
    dl()->AddRectFilled({mid - band, o.y}, {mid + band, o.y + h}, col(mix(p.line, p.go, 0.35f)));
    dl()->AddRectFilled({mid - 1, o.y - 3}, {mid + 1, o.y + h + 3}, col(p.muted));
    const float x = mid + std::clamp(c, -50.0f, 50.0f) / 100 * w;
    dl()->AddRectFilled({x - 3, o.y - 4}, {x + 3, o.y + h + 4}, col(inTune ? p.goSoft : p.octave), 3);
    ImGui::PushFont(font(ExtraBold), 11);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(p.muted), "%s", tr("−50 flat"));
    ImGui::SameLine(right - ImGui::CalcTextSize(tr("sharp +50")).x - ImGui::GetWindowPos().x);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(p.muted), "%s", tr("sharp +50"));
    ImGui::PopFont();
  } else {
    std::string hint = !a.listen ? (a.mode == App::Listen ? tr("Listen mode: the mic is off.") : tr("The mic is off. Press Play to start."))
                     : a.silentFor > 2 ? tr("no sound from the mic: allow microphone access for this app/terminal in System Settings > Privacy & Security")
                     : a.noiseTake ? tr("measuring the room noise: stay quiet...")
                     : a.hints.hint() == MicHint::TooQuiet ? tr("too quiet: drag the marker left, or raise the input volume in your system's sound settings")
                     : a.hints.hint() == MicHint::NoNote ? trf("sound, but no note in the range of %s (other sounds? or check My instrument in Settings)", instName(me).c_str())
                                                         : tr("listening...");
    const bool warn = a.listen && (a.silentFor > 2 || a.hints.hint() != MicHint::None) && !a.noiseTake;
    ImGui::PushStyleColor(ImGuiCol_Text, warn ? p.octave : p.muted);
    ImGui::TextWrapped("%s", hint.c_str());
    ImGui::PopStyleColor();
  }
  // HOLD IT (wait for me): the note being held, or the one waiting, against its written length
  if (a.listen && a.mode == App::Wait && (a.holdK >= 0 || a.waitK < (int)a.order.size())) {
    const int k = a.holdK >= 0 ? a.holdK : a.waitK;
    const double written = noteBeats(*a.song, a.order, k), held = (a.holdK >= 0 ? a.hold.seconds : a.stable) * a.bpm / 60;
    ImGui::Dummy({0, 2});
    sectionLabel(tr("HOLD IT"));
    textRight(written <= 1 ? trf("%s of %s beat", beatCount(held).c_str(), beatCount(written).c_str())
                           : trf("%s of %s beats", beatCount(held).c_str(), beatCount(written).c_str()), 13, ExtraBold, p.soft, right);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const bool over = held > written * (1 + HOLD_TOLERANCE);
    bar(w, 14, written > 0 ? float(held / written) : 0, over ? p.octave : p.go);
    for (int b = 1; b < written; b++) {  // a tick at each beat
      const float x = o.x + w * float(b / written);
      dl()->AddRectFilled({x - 1, o.y}, {x + 1, o.y + 14}, col(p.panel));
    }
  }
  endCard();
}

// Narrow windows (ui::stacked()): the coach as one strip above the transport, the Phone mockup's: the note to play,
// what the mic hears (note, chip, cents bar), the hold-it bar in wait for me, and the run's accuracy.
static void coachStrip(App& a, const RunSummary* live) {
  const Palette& p = pal();
  const Instrument me = myInstrument(a.set);
  const int k = nowK(a);
  beginCard("coachStrip");
  const float w = ImGui::GetContentRegionAvail().x, right = ImGui::GetCursorScreenPos().x + w;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  // left: PLAY and the note
  const std::string note = k < (int)a.order.size() ? noteLabel(a, a.song->events[a.order[k]].midi, !(me.hints && a.set.hints)) : "–";
  const float leftW = std::max({textSize(note, 40, Black).x, textSize(tr("PLAY"), 11, ExtraBold).x, 44.0f});
  ImGui::BeginGroup();
  text(tr("PLAY"), 11, ExtraBold, p.muted);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6);
  text(note, 40, Black, p.text);
  ImGui::EndGroup();
  // right: the accuracy, "—" until a note is graded
  const RunSummary* acc = live && live->notes ? live : a.review ? &*a.review : nullptr;
  const std::string pct = acc ? std::to_string(acc->score) + "%" : "—";
  const float accW = std::max(textSize(pct, 20, Black).x, textSize(tr("ACCURACY"), 10, ExtraBold).x);
  ImGui::SetCursorScreenPos({right - textSize(pct, 20, Black).x, o.y + 4});
  text(pct, 20, Black, acc ? p.goSoft : p.muted);
  ImGui::SetCursorScreenPos({right - textSize(tr("ACCURACY"), 10, ExtraBold).x, ImGui::GetCursorScreenPos().y});
  text(tr("ACCURACY"), 10, ExtraBold, p.muted);
  // middle: hearing
  const float x0 = o.x + leftW + 16, mw = right - accW - 16 - x0;
  ImGui::SetCursorScreenPos({x0, o.y + 4});
  ImGui::BeginGroup();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + mw);
  if (a.listen && a.heard > 0) {
    const int m = (int)std::lround(a.heard);
    const float c = (a.heard - m) * 100;
    const Verdict v = hearingVerdict(a, me, wantMidi(a));
    text(trf("Hearing %s", noteLabel(a, m).c_str()), 15, ExtraBold, p.text);
    if (ImGui::GetItemRectSize().x + 8 + tagW(v.chip, v.ic) <= mw) ImGui::SameLine(0, 8);
    tag(v.chip, v.fg, v.bg, v.ic);
    const ImVec2 b = ImGui::GetCursorScreenPos() + ImVec2(0, 4);
    ImGui::Dummy({mw, 16});
    const float h = 10, band = std::min(a.set.tolerance, 50.0f) / 100 * mw, mid = b.x + mw / 2, x = mid + std::clamp(c, -50.0f, 50.0f) / 100 * mw;
    dl()->AddRectFilled(b, b + ImVec2(mw, h), col(p.line), h / 2);
    dl()->AddRectFilled({mid - band, b.y}, {mid + band, b.y + h}, col(mix(p.line, p.go, 0.35f)));
    dl()->AddRectFilled({x - 3, b.y - 3}, {x + 3, b.y + h + 3}, col(v.inTune ? p.goSoft : p.octave), 3);
  } else {
    ImGui::PushFont(nullptr, 14);
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextWrapped("%s", !a.listen ? (a.mode == App::Listen ? tr("Listen mode: the mic is off.") : tr("The mic is off. Press Play to start."))
                             : a.noiseTake ? tr("measuring the room noise: stay quiet...") : tr("listening..."));
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  if (a.listen && a.mode == App::Wait && (a.holdK >= 0 || a.waitK < (int)a.order.size())) {  // HOLD IT, as on the Hearing card
    const int hk = a.holdK >= 0 ? a.holdK : a.waitK;
    const double written = noteBeats(*a.song, a.order, hk), held = (a.holdK >= 0 ? a.hold.seconds : a.stable) * a.bpm / 60;
    bar(mw, 8, written > 0 ? float(held / written) : 0, held > written * (1 + HOLD_TOLERANCE) ? p.octave : p.go);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("HOLD IT"));
  }
  ImGui::PopTextWrapPos();
  ImGui::EndGroup();
  endCard();
}

static void coachPanel(App& a, const RunSummary* live, bool compact = false) {
  const Palette& p = pal();
  const Instrument me = myInstrument(a.set);
  const float w = ImGui::GetContentRegionAvail().x, right = ImGui::GetCursorScreenPos().x + w;
  // streak (practice days) and the run's accuracy
  const Streak st = streak(a.progress, today());
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({40, 40});
  dl()->AddCircleFilled(o + ImVec2(20, 20), 20, col(p.raised));
  drawIcon(dl(), "flame", o + ImVec2(20, 20), 22, col(st.current ? p.gold : p.muted));
  ImGui::SameLine(0, 10);
  ImGui::BeginGroup();
  text(st.current == 1 ? tr("1 day in a row") : st.current ? trf("%d days in a row", st.current) : tr("Practise today to start a streak"), 16, Black, p.text);
  if (st.best) text(st.best == 1 ? tr("Best: 1 day") : trf("Best: %d days", st.best), 12, ExtraBold, p.muted);
  ImGui::EndGroup();
  const RunSummary* acc = live && live->notes ? live : a.review ? &*a.review : nullptr;
  const std::string pct = acc ? std::to_string(acc->score) + "%" : "—";  // muted until a note is graded
  ImGui::SameLine(right - std::max(textSize(pct, 22, Black).x, textSize(tr("ACCURACY"), 11, ExtraBold).x) - ImGui::GetWindowPos().x);
  ImGui::BeginGroup();
  const float gx = ImGui::GetCursorScreenPos().x;
  ImGui::SetCursorScreenPos({right - textSize(pct, 22, Black).x, ImGui::GetCursorScreenPos().y});
  text(pct, 22, Black, acc ? p.goSoft : p.muted);
  ImGui::SetCursorScreenPos({std::min(gx, right - textSize(tr("ACCURACY"), 11, ExtraBold).x), ImGui::GetCursorScreenPos().y});
  text(tr("ACCURACY"), 11, ExtraBold, p.muted);
  ImGui::EndGroup();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Notes in tune in this run"));
  ImGui::Dummy({0, 4});

  if (a.showTechniques) {  // the selected note's techniques and comment (noteDetails, gui_panels.cpp)
    beginCard("techniques");
    sectionLabel(tr("TECHNIQUES"));
    noteDetails(a);
    endCard();
    ImGui::Dummy({0, 4});
  }
  if (!compact) {  // narrow windows show them in the coach strip
    playNowCard(a, me);
    ImGui::Dummy({0, 4});
    hearingCard(a, me);
    ImGui::Dummy({0, 4});
  }
  // coach tips from the run so far, else from the last review
  std::vector<TipKind> kinds;
  std::vector<std::string> list = live && live->notes ? coachTips(*a.song, *live, me, 3, &kinds) : a.reviewTips;
  if (!(live && live->notes)) kinds = a.reviewKinds;
  beginCard("coach");
  sectionLabel(tr("COACH"));
  if (list.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextWrapped("%s", tr("Play a few notes: tips about them show up here."));
    ImGui::PopStyleColor();
  } else tips(list, kinds);
  endCard();
}

// ---------------- the end-of-run review ----------------
constexpr float COUNT_S = 0.8f, RANKUP_S = 1.5f;  // the rating's count, then the rank-up moment
static void star(ImVec2 c, float r, ImU32 fill) {
  ImVec2 pts[10];
  for (int i = 0; i < 10; i++) {
    const float a = -PI / 2 + i * PI / 5, rr = i % 2 ? r * 0.45f : r;
    pts[i] = c + ImVec2(std::cos(a), std::sin(a)) * rr;
  }
  dl()->PathClear();
  dl()->PathLineTo(c);  // a fan from the centre: the star isn't convex
  for (int i = 0; i <= 10; i++) dl()->PathLineTo(pts[i % 10]);
  for (int i = 0; i < 10; i++) dl()->AddTriangleFilled(c, pts[i], pts[(i + 1) % 10], col(fill));
  dl()->PathClear();
}

static void centred(const std::string& s, float size, Weight w, ImU32 c) {
  ImGui::SetCursorPosX((ImGui::GetWindowWidth() - textSize(s, size, w).x) / 2);
  text(s, size, w, c);
}

static void practiseBar(App& a, int barNo) {  // start a run at a bar's first note
  const std::vector<Pos> pos = positions(*a.song);
  for (int ev : a.order)
    if (ev < (int)pos.size() && pos[ev].bar == barNo && a.song->events[ev].kind == Kind::Note) { a.sel = ev; break; }
  startRun(a);
}

static ImU32 fade(ImU32 c, float alpha) {  // c with its alpha times `alpha`
  return (c & ~IM_COL32_A_MASK) | (ImU32(((c >> IM_COL32_A_SHIFT) & 255) * std::clamp(alpha, 0.0f, 1.0f)) << IM_COL32_A_SHIFT);
}

// The skill rating after the run (#133): a count from the rating before to after, + green / − red, the rank, why it
// didn't move, and a rank-up moment (the badge grows in with a glow) that never blocks the buttons. t: seconds since
// the review opened.
static void ratingBox(const App& a, float t) {
  const Palette& p = pal();
  const RatingChange& c = *a.reviewRating;
  beginBox("rating");
  if (!c.counted) {  // a partial run: whole runs with notes always count
    text(tr("Partial run: rating unchanged"), 15, ExtraBold, p.soft);
    ImGui::EndChild();
    return;
  }
  const long from = std::lround(c.before), to = std::lround(c.after), d = to - from;
  const float k = std::min(t / COUNT_S, 1.0f), shown = from + (to - from) * (1 - (1 - k) * (1 - k) * (1 - k));  // ease-out
  const Rank rk = rank(std::round(shown));
  const ImU32 rc = rankColor(rk.index);
  const bool up = c.rankAfter.index > c.rankBefore.index;  // a rank-down is shown quietly
  const float u = up ? std::clamp((t - COUNT_S) / RANKUP_S, 0.0f, 1.0f) : 1;  // the rank-up moment, after the count
  // the badge: a disc in the rank's colour; on a rank-up it grows in (overshooting a little) inside a fading glow
  const ImVec2 o = ImGui::GetCursorScreenPos(), cen = o + ImVec2(30, 30);
  ImGui::Dummy({60, 60});
  float grow = 1;
  if (up && t >= COUNT_S && u < 1) {
    const float g = std::min(u * 3, 1.0f), s = 1.7f;  // the first third: an ease-out-back from 0.6 to 1
    grow = 0.6f + 0.4f * (1 + (s + 1) * std::pow(g - 1, 3.0f) + s * std::pow(g - 1, 2.0f));
    for (int i = 0; i < 3; i++) dl()->AddCircleFilled(cen, 28 + 10 * (i + 1) * u, col(fade(rc, 0.45f * (1 - u) / (i + 1))), 48);
  }
  dl()->AddCircleFilled(cen, 27 * grow, col(mix(p.raised, rc, 0.22f)), 48);
  dl()->AddCircle(cen, 27 * grow, col(rc), 48, 3);
  drawIcon(dl(), "star", cen, 26 * grow, col(rc));
  ImGui::SameLine(0, 16);
  ImGui::BeginGroup();
  sectionLabel(tr("YOUR SKILL RATING"));
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4);
  text(std::to_string(std::lround(shown)), 30, Black, p.text);
  if (d) {
    ImGui::SameLine(0, 10);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 9);
    text((d > 0 ? "+" : "−") + std::to_string(std::labs(d)), 18, Black, d > 0 ? p.goSoft : p.wrong);
  }
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6);
  text(c.provisional ? trf("%s · provisional", rk.name.c_str()) : rk.name, 14, ExtraBold, rc);
  ImGui::EndGroup();
  // one line under it: the rank reached, or why it didn't move
  std::string why = up ? trf("You reached %s!", c.rankAfter.name.c_str())
                  : d ? ""
                  : a.reviewSong <= c.before - CLAMP_GAP ? tr("No change: this song is well below your level")
                  : a.reviewSong >= c.before + CLAMP_GAP ? tr("Too hard to count against you")
                                                         : tr("No change this run");
  if (!why.empty()) {
    ImGui::PushTextWrapPos(0);
    text(why, up ? 17 : 14, up ? Black : ExtraBold, up ? fade(rankColor(c.rankAfter.index), t >= COUNT_S ? std::min(u * 4, 1.0f) : 0) : p.soft);
    ImGui::PopTextWrapPos();
  }
  ImGui::EndChild();
}

static void reviewModal(App& a) {
  if (a.review && !ImGui::IsPopupOpen("###review")) ImGui::OpenPopup("###review");
  const Palette& p = pal();
  const ImVec2 vp = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(vp, ImGuiCond_Always, {0.5f, 0.5f});
  const ImVec2 vs = ImGui::GetMainViewport()->Size;  // fits a phone: narrower, and scrolls when taller than the window
  ImGui::SetNextWindowSize({std::min(560.0f, vs.x - 24), 0});
  ImGui::SetNextWindowSizeConstraints({0, 0}, {FLT_MAX, vs.y - 24});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {28, 28});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 14});
  const bool open = ImGui::BeginPopupModal("###review", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::PopStyleVar(3);
  if (!open) return;
  if (!a.review) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
  const RunSummary r = *a.review;  // a button below may close it
  const SongProgress& before = a.reviewBefore;
  const float w = ImGui::GetContentRegionAvail().x, right = ImGui::GetCursorScreenPos().x + w;
  bool close = false;
  sectionLabel(tr("SONG REVIEW"));
  ImGui::SameLine(right - ui::touch - ImGui::GetWindowPos().x);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 14);
  if (iconButton("##close", "x", tr("Close"))) close = true;

  // stars (the lessons' 60/80/95%), the title by score, the song, tempo and mode
  const int stars = r.whole ? lessonStars(r.score) : 0;  // a partial run earns none
  const ImVec2 so = {ImGui::GetWindowPos().x + ImGui::GetWindowWidth() / 2 - 48, ImGui::GetCursorScreenPos().y};
  ImGui::Dummy({0, 30});
  for (int i = 0; i < 3; i++) star(so + ImVec2(i * 48.0f, 14), 15, i < stars ? p.gold : p.line);
  centred(r.score >= 95 ? tr("Brilliant!") : r.score >= 80 ? tr("Well played!") : r.score >= 60 ? tr("Getting there!") : tr("Keep practising!"), 30, Black, p.text);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6);
  const char* MODES[] = {"Wait for me", "Play along", "Listen"};
  centred(songText(*a.song, a.song->title) + " · " + trf("%d bpm", (int)std::lround(a.bpm)) + " · " + tr(MODES[std::clamp(a.mode, 0, 2)]), 15, SemiBold, p.muted);
  // the best score and the last one, from the progress before this run
  std::string best = !r.whole ? tr("Partial run: not counted for your best")
                   : before.plays == 0 ? tr("Your first score on this song")
                   : r.score > before.best ? trf("New best! Your best was %d%%.", before.best)
                                           : trf("Your best: %d%%", before.best);
  if (r.whole && !before.last.empty()) {
    const int d = r.score - before.last.back();
    best += " · " + (d ? trf("%s since last time", ((d > 0 ? "+" : "") + std::to_string(d) + "%").c_str()) : std::string(tr("the same as last time")));
  }
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 8);
  centred(best, 14, ExtraBold, r.whole && before.plays && r.score > before.best ? p.gold : p.soft);
  // the skill rating (only with the rating on and my instrument rated)
  static double shownAt = 0;
  if (ImGui::IsWindowAppearing()) shownAt = ImGui::GetTime();
  if (a.reviewRating) {
    const float t = float(ImGui::GetTime() - shownAt);
    ratingBox(a, t);
#ifndef __EMSCRIPTEN__
    if (t < COUNT_S + RANKUP_S) glfwPostEmptyEvent();  // keep the frames coming while it moves (the loop idles otherwise)
#endif
  }

  // the score ring and the rows
  beginBox("score");
  const bool ringAbove = w < 420;  // a phone: the ring over the rows, centred
  if (ringAbove) ImGui::SetCursorPosX((ImGui::GetWindowWidth() - 108) / 2);
  const ImVec2 c = ImGui::GetCursorScreenPos() + ImVec2(54, 54);
  ImGui::Dummy({108, 108});
  dl()->PathArcTo(c, 48, 0, PI * 2, 64), dl()->PathStroke(col(p.line), ImDrawFlags(0), 12.0f);
  if (r.score > 0) dl()->PathArcTo(c, 48, -PI / 2, -PI / 2 + PI * 2 * r.score / 100, 64), dl()->PathStroke(col(p.go), ImDrawFlags(0), 12.0f);
  const std::string pct = std::to_string(r.score) + "%";
  const ImVec2 ps = textSize(pct, 26, Black), as = textSize(tr("ACCURACY"), 10, ExtraBold);
  dl()->AddText(font(Black), 26, c - ImVec2(ps.x / 2, ps.y / 2 + 6), col(p.text), pct.c_str());
  dl()->AddText(font(ExtraBold), 10, c + ImVec2(-as.x / 2, 12), col(p.muted), tr("ACCURACY"));
  if (!ringAbove) ImGui::SameLine(0, 18);
  ImGui::BeginGroup();
  const float rowsRight = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 16;
  auto rowLine = [&](const char* ic, const char* txt, ImU32 fg, ImU32 bg, const std::string& label, int n) {
    badge(ic, txt, fg, bg);
    ImGui::SameLine(0, 10);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4);
    text(label, 15, ExtraBold, p.text);
    textRight(std::to_string(n), 15, Black, p.text, rowsRight);
  };
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 8});
  rowLine("check", nullptr, p.goSoft, p.goTint, tr("In tune"), r.good);
  rowLine(nullptr, "8", p.octave, mix(p.raised, p.octave, 0.22f), tr("Octave off"), r.octave);
  rowLine("x", nullptr, p.wrong, mix(p.raised, p.wrong, 0.22f), tr("Wrong note"), r.wrong);
  if (r.missed) rowLine("mic-off", nullptr, p.soft, mix(p.raised, p.text, 0.1f), tr("Not heard"), r.missed);
  if (a.mode == App::Wait) rowLine("clock", nullptr, p.info, p.infoTint, tr("Held too short or long"), r.shortHeld + r.longHeld);
  ImGui::PopStyleVar();
  ImGui::EndGroup();
  ImGui::EndChild();

  // bar by bar: a click practises that bar
  int hard = 0;
  if (!r.bars.empty()) {
    sectionLabel(tr("BAR BY BAR"));
    textRight(tr("click a bar to practise it"), 12, ExtraBold, p.muted, right);
    const int n = (int)r.bars.size(), perRow = std::min(n, 24);
    const float gap = 4, bw = (w - gap * (perRow - 1)) / perRow;
    int i = 0;
    for (auto [b, pc] : r.bars) {
      if (i % perRow) ImGui::SameLine(0, gap);
      const ImVec2 bo = ImGui::GetCursorScreenPos();
      ImGui::PushID(b);
      if (ImGui::InvisibleButton("bar", {bw, 32})) practiseBar(a, b), close = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", trf("Bar %d: %s in tune", b, (std::to_string(pc) + "%").c_str()).c_str());
      ImGui::PopID();
      const ImU32 c = pc >= 90 ? mix(p.raised, p.go, 0.55f + (pc - 90) / 25.0f) : pc >= 70 ? p.octave : p.wrong;
      dl()->AddRectFilled(bo, bo + ImVec2(bw, 32), col(c), 6);
      if (!hard && pc < 70) hard = b;
      i++;
    }
    if (!hard) for (auto [b, pc] : r.bars) if (!hard && pc < 90) hard = b;
  }

  // coach tips
  if (!a.reviewTips.empty()) {
    beginBox("tips");
    tips(a.reviewTips, a.reviewKinds);
    ImGui::EndChild();
  }

  // Try again, Practise bar N, Back to songs
  ImGui::Dummy({0, 2});
  const int buttons = hard ? 3 : 2;
  const bool column = w < 420;  // a phone: one button per row, full width
  const float bw = column ? w : (w - 10 * (buttons - 1)) / buttons;
  float y0 = ImGui::GetCursorPosY() + 5;  // + 5: centred on the primary
  auto next = [&] { if (column) y0 = ImGui::GetCursorPosY(); else ImGui::SameLine(0, 10); ImGui::SetCursorPosY(y0); };
  if (primaryButton(L("Try again").c_str(), "rotate-ccw", bw)) startRun(a), close = true;
  if (hard) {
    next();
    if (secondaryButton((trf("Practise bar %d", hard) + "###hard").c_str(), nullptr, bw)) practiseBar(a, hard), close = true;
  }
  next();
  if (secondaryButton(L("Back to songs").c_str(), "book", bw)) a.page = Screen::Songs, close = true;
  if (close || ImGui::IsKeyPressed(ImGuiKey_Escape)) { a.review.reset(); ImGui::CloseCurrentPopup(); }
  ImGui::EndPopup();
}

// ---------------- Find my level: the banner over the excerpt, the summary at the end ----------------
static void placementBanner(App& a, float w) {
  const Palette& p = pal();
  beginCard("placement", {w, 0});
  const float iw = ImGui::GetContentRegionAvail().x, bw = textSize(tr("Skip"), 15, ExtraBold).x + ui::touch;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float tx = ui::narrow() ? 0 : 56;  // a phone: no icon, the text takes the room
  if (tx) {
    dl()->AddRectFilled(o, o + ImVec2(44, 44), col(p.goTint), ui::radiusSmall);
    drawIcon(dl(), "sparkles", o + ImVec2(22, 22), 22, col(p.goSoft));
  }
  ImGui::SetCursorScreenPos(o + ImVec2(tx, 0));
  ImGui::BeginGroup();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + iw - tx - bw - 12);
  ImGui::PushFont(font(Black), 17);
  const int n = std::min((int)a.place.done.size() + 1, PLACEMENT_EXCERPTS);
  ImGui::TextWrapped("%s", trf("Find my level · %d of %d · %s", n, PLACEMENT_EXCERPTS, instName(myInstrument(a.set)).c_str()).c_str());
  ImGui::PopFont();
  ImGui::PushFont(font(SemiBold), 14);
  ImGui::PushStyleColor(ImGuiCol_Text, a.place.partial ? p.octave : p.muted);
  ImGui::TextWrapped("%s", a.place.partial ? tr("That run stopped before the end of bar 8. Press Play to try again from the start.")
                                           : tr("Play bars 1 to 8 along with John. Press Play when you're ready: the mic turns on then."));
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::PopTextWrapPos();
  ImGui::EndGroup();
  const float h = std::max(47.0f, ImGui::GetItemRectSize().y);
  ImGui::SetCursorScreenPos({o.x + iw - bw, o.y + (h - 47) / 2});
  if (secondaryButton(L("Skip").c_str(), nullptr, bw)) endPlacement(a, false, true);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Stop the test. Your rating stays as it was."));
  ImGui::SetCursorScreenPos({o.x, o.y + h});
  ImGui::Dummy({iw, 0});
  endCard();
  ImGui::Dummy({0, 8});
}

static void placementSummary(App& a) {
  if (!a.place.summary) return;
  if (!ImGui::IsPopupOpen("###placement")) ImGui::OpenPopup("###placement");
  const Palette& p = pal();
  const ImVec2 vs = ImGui::GetMainViewport()->Size;
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
  ImGui::SetNextWindowSize({std::min(480.0f, vs.x - 24), 0});
  ImGui::SetNextWindowSizeConstraints({0, 0}, {FLT_MAX, vs.y - 24});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {28, 28});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 14});
  const bool open = ImGui::BeginPopupModal("###placement", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::PopStyleVar(3);
  if (!open) return;
  const float w = ImGui::GetContentRegionAvail().x, right = ImGui::GetCursorScreenPos().x + w;
  sectionLabel(tr("FIND MY LEVEL"));
  centred(tr("Here's your level"), 30, Black, p.text);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6);
  centred(instName(myInstrument(a.set)), 15, SemiBold, p.muted);
  // the rating before → after, then the rank
  const std::string from = std::to_string(std::lround(a.place.start.r)), to = std::to_string(std::lround(a.place.now.r));
  const float fw = textSize(from, 26, Black).x, tw = textSize(to, 48, Black).x, total = fw + 16 + 24 + 16 + tw;
  const ImVec2 o = {ImGui::GetWindowPos().x + (ImGui::GetWindowWidth() - total) / 2, ImGui::GetCursorScreenPos().y};
  ImGui::Dummy({w, 58});
  dl()->AddText(font(Black), 26, o + ImVec2(0, 18), col(p.muted), from.c_str());
  drawIcon(dl(), "chevron-right",o + ImVec2(fw + 16 + 12, 33), 24, col(p.muted));
  dl()->AddText(font(Black), 48, o + ImVec2(fw + 56, 0), col(p.text), to.c_str());
  const Rank rk = rank(a.place.now.r);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 8);
  centred(provisional(a.place.now.rd) ? trf("%s · provisional", rk.name.c_str()) : rk.name, 17, Black, rankColor(rk.index));
  // the excerpts played
  beginBox("excerpts");
  if (a.place.done.empty()) {
    ImGui::PushTextWrapPos(0);
    text(tr("No songs fit this instrument as written yet, so your rating stays as it was."), 14, ExtraBold, p.soft);
    ImGui::PopTextWrapPos();
  }
  const float rowsRight = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 16;
  for (auto& d : a.place.done) {
    const auto m = a.meta.find(d.song.id);
    text(m != a.meta.end() ? m->second.title : d.song.id, 15, ExtraBold, p.text);
    textRight(std::to_string(d.score) + "%", 15, Black, d.score >= PLACEMENT_UP ? p.goSoft : d.score < PLACEMENT_DOWN ? p.wrong : p.text, rowsRight);
  }
  if (!a.place.done.empty() && a.place.done.size() < PLACEMENT_EXCERPTS)  // ended early: placementNext() found nothing that way
    text(tr("No more songs to try at this level"), 14, ExtraBold, p.muted);
  ImGui::EndChild();
  ImGui::Dummy({0, 2});
  if (primaryButton(L("Done").c_str(), "check", right - ImGui::GetCursorScreenPos().x)) {
    endPlacement(a, true, true);
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

// ---------------- the page ----------------
void practicePage(App& a) {
  if (!a.song) {
    pageTitle(tr("Practice"), tr("Pick a song to practise first."));
    if (primaryButton(L("Choose a song").c_str(), "book")) a.page = Screen::Songs;
    return;
  }
  Song& s = *a.song;
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  float sideW = std::clamp(avail.x * 0.28f, 280.0f, 340.0f);
#ifdef __EMSCRIPTEN__
  const Original* original = a.originalOf.count(a.current) && a.showOriginal ? &a.originals[a.originalOf[a.current]] : nullptr;
  if (original) sideW = avail.x * 0.45f;  // the original image (#75) takes the side panel, wider to compare
#endif
  // narrow windows: one column; the coach strip sits between the score and the transport, the rest of the coach
  // (streak, techniques, tips) or the original image under the transport
  const bool stacked = ui::stacked();
  const float mainW = stacked ? avail.x : avail.x - sideW - 24;
  static float transportH = 90, stripH = 0;  // the transport card's and the coach strip's height last frame: the score takes the rest
  const std::vector<NoteResult> notes = runSoFar(a);
  const RunSummary live = summarize(s, notes);
  ImGui::BeginGroup();
  if (a.place.on) placementBanner(a, mainW);
  header(a, mainW);
  // the whole song fills the height left above the transport; 1 or 3 lines are as tall as their lines, up to that
  // height (then they scroll inside), so the transport stays in view
  const float scoreH = std::max(240.0f, ImGui::GetContentRegionAvail().y - transportH - 12 - (stacked ? stripH : 0));
  if (a.sheetView != 2) ImGui::SetNextWindowSizeConstraints({0, 0}, {FLT_MAX, scoreH});
  ImGui::BeginChild("score", {mainW, a.sheetView == 2 ? scoreH : 0}, a.sheetView == 2 ? 0 : ImGuiChildFlags_AutoResizeY);  // the score draws its own paper
  drawScore(a, s);
  ImGui::EndChild();
  ImGui::Dummy({0, 4});
  if (stacked) {
    const float y = ImGui::GetCursorPosY();
    coachStrip(a, &live);
    ImGui::Dummy({0, 4});
    stripH = ImGui::GetCursorPosY() - y + 6;
  }
  beginCard("transport", {mainW, 0});
  transportBar(a);
  endCard();
  transportH = ImGui::GetItemRectSize().y + 6;  // 6: the card's drop
  ImGui::EndGroup();
  if (stacked) ImGui::Dummy({0, 12});
  else ImGui::SameLine(0, 24);
#ifdef __EMSCRIPTEN__
  if (original) {  // as tall as the window when it's under the transport
    ImGui::BeginChild("coachColumn", {0, avail.y});
    originalPanel(a, *original);
    ImGui::EndChild();
  } else
#endif
  if (stacked) coachPanel(a, &live, true);  // in the page, which scrolls
  else {
    ImGui::BeginChild("coachColumn", {0, avail.y});
    coachPanel(a, &live);
    ImGui::EndChild();
  }
  reviewModal(a);
  placementSummary(a);
}
