// Core tests: hold length, run summary, coach tips, the progress file, streaks and dates (progress.cpp, #24).
#include "test.hpp"

static std::vector<int> noteEvents(const Song& s) {
  std::vector<int> r;
  for (int i = 0; i < (int)s.events.size(); i++) if (s.events[i].kind == Kind::Note) r.push_back(i);
  return r;
}

  // hold length: beats held from seconds and tempo, good within ±15%; a note's beats include the notes tied onto it
TEST(hold_length) {
    HoldResult h = holdLength(1.5, 90, 1.0);  // 1 s at 90 bpm = 1.5 beats
    assert(std::abs(h.beats - 1.5) < 1e-9 && std::abs(h.ratio - 1) < 1e-9 && h.verdict == Hold::Good);
    assert(holdLength(2, 60, 1.7).verdict == Hold::Good && holdLength(2, 60, 2.3).verdict == Hold::Good);  // exactly 15% off
    assert(holdLength(2, 60, 1.6).verdict == Hold::Short && holdLength(2, 60, 2.4).verdict == Hold::Long);
    assert(holdLength(1, 120, 0).verdict == Hold::Short && holdLength(1, 120, 0).beats == 0);
    assert(holdLength(0, 120, 1).ratio == 0 && holdLength(1, 0, 1).verdict == Hold::Good);  // nothing to compare with
    Song s = importAbc("X:1\nT:t\nM:4/4\nL:1/4\nK:D\nD2- D E-|F4|]\n").song;
    auto order = playOrder(s);
    assert(noteBeats(s, order, 0) == 3);  // D2 tied to D: one sound of 3 beats
    assert(noteBeats(s, order, 1) == 1);  // the tied D on its own
    assert(noteBeats(s, order, 2) == 1);  // E tied to F: a different note, not held over
    assert(noteBeats(s, order, 3) == 4 && noteBeats(s, order, 4) == 0 && noteBeats(s, order, -1) == 0);
    // beats in hold tips: nearest quarter
    assert(beatCount(1) == "1" && beatCount(1.5) == "1½" && beatCount(0.5) == "½" && beatCount(2.8) == "2¾");
    assert(beatCount(0.1) == "0" && beatCount(1.9) == "2" && beatCount(0.25) == "¼" && beatCount(-1) == "0");
}

  // run summary: counts per kind, score, bar by bar, problems; coach tips from it (whistle advice only on the whistle)
TEST(run_summary) {
    Song s = importAbc("X:1\nT:t\nM:4/4\nL:1/4\nK:D\nD E F G|A B c d|]\n").song;
    auto ev = noteEvents(s);  // D E F# G | A B C# D
    std::vector<NoteResult> run;
    for (int i = 0; i < 8; i++) run.push_back({ev[i], NoteGrade::Good});
    run[4].grade = NoteGrade::Octave, run[4].heard = 81;  // the A an octave up
    run[5].grade = NoteGrade::Wrong, run[5].heard = 69;   // the B came out as an A
    run[6].grade = NoteGrade::None;                       // the C# not heard
    run[7].hold = holdLength(1, 90, 0.3);                 // the D let go early
    RunSummary r = summarize(s, run);
    assert(r.notes == 8 && r.good == 5 && r.octave == 1 && r.wrong == 1 && r.missed == 1 && r.shortHeld == 1 && r.longHeld == 0);
    assert(r.score == 63 && (r.bars == std::map<int, int>{{1, 100}, {2, 25}}));
    assert(r.problems.size() == 4 && r.problems[0].ev == ev[4] && r.problems[1].heard == 69 && r.problems[3].hold == Hold::Short);
    for (auto& p : r.problems) assert(p.bar == 2);

    const Instrument whistle = *findInstrument("whistle"), violin = *findInstrument("violin");
    auto tips = coachTips(s, r, whistle, 10);
    assert(tips.size() == 4);
    assert(tips[0] == "Bar 2: that B came out as A. Lift your finger fully off hole 2 (counting from the top).");
    assert(tips[1] == "Bar 2: the A jumped up an octave. Blow a little softer on low notes.");
    assert(tips[2] == "Bar 2: some notes weren't heard. Play a little louder or closer to the mic.");
    assert(tips[3] == "Bar 2: you let go of notes early. Keep long notes going for all their beats.");
    assert(coachTips(s, r, whistle).size() == 3 && coachTips(s, r, whistle, 0).empty());
    std::vector<TipKind> kinds;  // the coach's badges, one per tip
    coachTips(s, r, whistle, 10, &kinds);
    assert((kinds == std::vector<TipKind>{TipKind::Wrong, TipKind::Octave, TipKind::Missed, TipKind::Short}));
    coachTips(s, r, whistle, 2, &kinds);
    assert(kinds.size() == 2);
    tips = coachTips(s, r, violin);
    assert(tips[0] == "Bar 2: that B came out as A." && tips[1] == "Bar 2: the A came out an octave high.");
    assert(setLanguage("pt-BR"));
    assert(coachTips(s, r, whistle)[0] == "Compasso 2: aquele B saiu como A. Levante bem o dedo do furo 2 (contando de cima).");
    setLanguage("en");

    // not knowing what was heard: the bars, in order, each once
    auto blind = run;
    for (auto& n : blind) n.heard = 0;
    blind[0].grade = NoteGrade::Wrong;
    blind[3].hold = holdLength(1, 90, 2);  // the G held too long
    tips = coachTips(s, summarize(s, blind), whistle, 10);
    assert(tips[0] == "Bars 1, 2: wrong notes. Play those bars slowly first.");
    assert(tips[1] == "Bar 2: notes in the wrong octave. Gentle air for low notes, faster air for high ones.");
    assert(tips.back() == "Bar 1: some notes were held too long. Move on when their beats are up.");
    assert(coachTips(s, summarize(s, blind), violin, 10)[1] == "Bar 2: notes came out an octave off.");
    // the same letter two octaves away keeps the octave numbers; a note an octave low
    auto low = run;
    low[5].heard = 47, low[4].heard = 57;
    tips = coachTips(s, summarize(s, low), whistle, 10);
    assert(tips[0].find("Bar 2: that B4 came out as B2.") == 0);
    assert(tips[1] == "Bar 2: the A came out an octave low. Blow a little harder for high notes.");
    // all good; nothing played
    std::vector<NoteResult> good(run.begin(), run.begin() + 4);
    RunSummary g = summarize(s, good);
    assert(g.score == 100 && g.problems.empty() && coachTips(s, g, violin) == std::vector<std::string>{"Every note was right. Try it a little faster."});
    RunSummary none = summarize(s, {});
    assert(none.notes == 0 && none.score == 0 && none.bars.empty() && coachTips(s, none, whistle).empty());
    coachTips(s, g, violin, 3, &kinds);
    assert(kinds == std::vector<TipKind>{TipKind::Praise});
}

  // the notes a run covered: played notes in performance order, from the first graded to the last
TEST(run_notes) {
    Song s = importAbc("X:1\nT:t\nM:4/4\nL:1/4\nK:D\nD E- E z|F G A B|]\n").song;
    auto order = playOrder(s);
    auto ev = noteEvents(s);  // D E E(tied) F# G A B
    std::vector<NoteResult> by(s.events.size());
    assert(runNotes(s, order, by, *findInstrument("whistle")).empty());  // nothing graded
    by[ev[1]].grade = NoteGrade::Good, by[ev[1]].hold = holdLength(2, 60, 2);
    by[ev[2]].grade = NoteGrade::Good;     // the tied E keeps its note's grade: not a note of its own
    by[ev[5]].grade = NoteGrade::Wrong, by[ev[5]].heard = 71;
    auto run = runNotes(s, order, by, *findInstrument("whistle"));
    assert(run.size() == 4 && run[0].ev == ev[1] && run[0].hold && run[1].ev == ev[3] && run[1].grade == NoteGrade::None);
    assert(run[3].ev == ev[5] && run[3].heard == 71);  // D before the run and B after it are left out
    RunSummary r = summarize(s, run);
    assert(r.notes == 4 && r.good == 1 && r.missed == 2 && r.wrong == 1);
    // notes my instrument can't play aren't the player's to play
    Instrument tiny = *findInstrument("whistle");
    tiny.low = tiny.high = s.events[ev[1]].midi;  // only E
    assert(runNotes(s, order, by, tiny).size() == 1);
    // whole: from the first note played to the last (only then it counts for the best score)
    const Instrument whistle = *findInstrument("whistle");
    assert(!wholeRun(s, order, run, whistle) && !wholeRun(s, order, {}, whistle));
    by[ev[0]].grade = NoteGrade::Good;
    assert(!wholeRun(s, order, runNotes(s, order, by, whistle), whistle));  // from the start, not to the end
    by[ev[6]].grade = NoteGrade::Octave;
    auto all = runNotes(s, order, by, whistle);
    assert(all.size() == 6 && wholeRun(s, order, all, whistle));  // the notes between, missed or not, are in it
    by[ev[0]].grade = NoteGrade::None;
    assert(!wholeRun(s, order, runNotes(s, order, by, whistle), whistle));  // to the end, not from the start
}

  // the held note's clock: a stray frame (an octave slip, a cut, a dropout) doesn't end it, HOLD_RELEASE in a row does
TEST(hold_timer) {
    HoldTimer h{0.08};  // first heard right 80 ms ago
    for (int i = 0; i < 10; i++) assert(h.frame(true, 0.01));
    assert(std::abs(h.seconds - 0.18) < 1e-9);
    assert(h.frame(false, 0.016) && std::abs(h.seconds - 0.18) < 1e-9);  // one stray frame: still held
    assert(h.frame(true, 0.01) && std::abs(h.seconds - 0.206) < 1e-9);   // and the gap counts as held
    assert(h.frame(false, 0.02) && h.frame(false, 0.02));
    assert(!h.frame(false, 0.02));                                        // 60 ms without it: let go
    assert(std::abs(h.seconds - 0.206) < 1e-9);                           // held until it was last heard
    HoldTimer exact;
    assert(exact.frame(false, 0.025) && !exact.frame(false, 0.025));      // exactly HOLD_RELEASE ends it
}

  // progress.json: best, last scores, plays and day per song and instrument; practice days; recent songs
TEST(progress_file) {
    assert(loadProgress() == Progress{});
    Progress p;
    RunSummary run;
    run.notes = 10;
    recordRun(p, "a", "whistle", RunSummary{}, "2026-12-01");  // no notes: not a run
    assert(p == Progress{});
    for (int score : {50, 70, 60, 80, 90, 40, 30, 20}) run.score = score, recordRun(p, "a", "whistle", run, "2026-12-03");
    SongProgress a = songProgress(p, "a", "whistle");
    assert(a.best == 90 && a.plays == 8 && a.lastPlayed == "2026-12-03" && (a.last == std::vector<int>{60, 80, 90, 40, 30, 20}));
    assert(songProgress(p, "a", "violin") == SongProgress{} && songProgress(p, "b", "whistle") == SongProgress{});
    recordRun(p, "b", "violin", run, "2026-12-01");
    assert((p.days == std::vector<std::string>{"2026-12-01", "2026-12-03"}));  // sorted, each once
    // a partial run (not from the first note to the last) marks the day and the recent songs, not the scores
    Progress q = p;
    RunSummary part = run;
    part.whole = false, part.score = 100;
    recordRun(q, "a", "whistle", part, "2026-12-04");
    assert(songProgress(q, "a", "whistle") == a && q.days.back() == "2026-12-04" && q.recent[0] == "a");
    recordRun(q, "d", "whistle", part, "2026-12-04");
    assert(!q.songs.count("d") && q.recent[0] == "d");
    assert((p.recent == std::vector<std::string>{"b", "a"}));
    songOpened(p, "a");
    songOpened(p, "c");
    assert((p.recent == std::vector<std::string>{"c", "a", "b"}));
    for (int i = 0; i < 30; i++) songOpened(p, "s" + std::to_string(i));
    assert((int)p.recent.size() == RECENT_SONGS && p.recent[0] == "s29");
    saveProgress(p);
    assert(loadProgress() == p);
    // a broken file reads as empty and is kept aside, so saving can't lose it
    std::ofstream(home / "progress.json") << "{not json";
    assert(loadProgress() == Progress{});
    std::ifstream bad(home / "progress.bad.json");
    assert(std::string(std::istreambuf_iterator<char>(bad), {}) == "{not json");
}

  // streaks: days in a row up to today (or yesterday until today's run), the longest ever; dates
TEST(practice_streak) {
    Progress p;
    p.days = {"2026-11-28", "2026-11-29", "2026-11-30", "2026-12-01", "2026-12-03", "2026-12-04"};
    Streak s = streak(p, "2026-12-04");
    assert(s.current == 2 && s.best == 4 && s.today);
    s = streak(p, "2026-12-05");
    assert(s.current == 2 && !s.today);  // still alive until a day is missed
    assert(streak(p, "2026-12-06").current == 0 && streak(Progress{}, "2026-12-06").best == 0);
    p.days = {"2026-12-31", "2027-01-01", "garbage"};
    assert(streak(p, "2027-01-01").current == 2 && streak(p, "2027-01-01").best == 2);
    assert(dayNumber("1970-01-01") == 0 && dayNumber("1970-01-02") == 1 && dateOf(0) == "1970-01-01");
    assert(dayNumber("2024-02-29") > 0 && dayNumber("2026-02-29") == -1 && dayNumber("2026-1-01") == -1);
    assert(dayNumber("garbage") == -1 && dayNumber("") == -1 && dayNumber("2026-12-04x") == -1);
    for (auto d : {"2026-12-04", "2000-02-29", "2027-01-01"}) assert(dateOf(dayNumber(d)) == d);
    assert(dayNumber("2027-01-01") - dayNumber("2026-12-31") == 1);
    assert(dayNumber(today()) > dayNumber("2026-01-01"));
}
