// Core tests: skill rating, Glicko-1 per instrument, effective song rating, ranks (rating.cpp, #130).
#include "test.hpp"

static RunSummary scored(int score) {
  RunSummary r;
  r.notes = 20, r.score = score;
  return r;
}
// Δ of one run of a song rated `song` by a player at r/rd
static double delta(double r, double rd, double song, int score) {
  Progress p;
  p.ratings["whistle"] = Rating{r, rd};
  RatingChange c = rateRun(p, "whistle", song, scored(score), "2026-12-08");
  assert(c.counted && std::abs(c.after - c.before - c.delta) < 1e-9 && p.ratings["whistle"].r == c.after);
  return c.delta;
}

  // the owner's six rules (#129): too hard / too easy = the song CLAMP_GAP (150) or more above / below the player.
  // A new player (RD 250) moves a lot; the at-level rules use a settled player (RD 80): Glicko moves a sure rating less.
TEST(rating_six_rules) {
    assert(delta(900, 250, 1050, 30) == 0 && delta(900, 250, 1300, 0) == 0);    // too hard, low score: no decrease
    assert(delta(900, 80, 1050, 40) == 0);
    assert(delta(900, 250, 1050, 95) >= 40 && delta(900, 80, 1050, 95) > 0);    // too hard, 95%: increases a lot
    assert(delta(900, 250, 750, 30) <= -40);                                     // too easy, low score: big decrease
    assert(delta(900, 250, 750, 95) == 0 && delta(900, 250, 500, 100) == 0);    // too easy, high score: no increase
    assert(delta(900, 80, 750, 95) == 0);
    double up = delta(900, 80, 900, 95), down = delta(900, 80, 900, 30);
    assert(up > 0 && up <= 25);                                                  // at your level, high: small increase
    assert(down < 0 && down >= -25);                                             // at your level, low: small decrease
    // the outcome: 40% or less is a full loss, 95% or more a full win, linear between
    assert(delta(900, 250, 900, 0) == delta(900, 250, 900, 40) && delta(900, 250, 900, 95) == delta(900, 250, 900, 100));
    assert(std::abs(delta(900, 250, 900, 40) + delta(900, 250, 900, 95)) < 1e-9);  // even match: ±the same
    assert(delta(900, 250, 900, 60) < 0 && delta(900, 250, 900, 70) > 0);            // 67.5% breaks even
    // the RD shrinks with every run that counts, never below RD_MIN
    Progress p;
    p.ratings["whistle"] = startRating(1);
    rateRun(p, "whistle", 900, scored(80), "2026-12-08");
    assert(p.ratings["whistle"].rd < RD_START);
    for (int i = 0; i < 200; i++) rateRun(p, "whistle", 900, scored(70), "2026-12-08");
    assert(p.ratings["whistle"].rd == RD_MIN);
}

  // Δ is continuous: the loss on a harder song and the gain on an easier one fade to 0 over CLAMP_GAP, no cliff
TEST(rating_continuous) {
    for (double rd : {RD_START, 80.0}) for (int score : {30, 60, 80, 95}) {
      double prev = delta(1000, rd, 840, score);
      for (int song = 841; song <= 1160; song++) {
        double d = delta(1000, rd, song, score);
        assert(std::abs(d - prev) < 2);  // neighbours 1 rating point apart
        prev = d;
      }
    }
    assert(std::abs(delta(1000, RD_START, 1149, 30)) < 2 && delta(1000, RD_START, 1150, 30) == 0);  // fades into the clamp
    assert(std::abs(delta(1000, RD_START, 851, 95)) < 2 && delta(1000, RD_START, 850, 95) == 0);
    // halfway (75 above, low score): half the plain Glicko loss; gains on harder songs aren't scaled
    assert(delta(1000, RD_START, 1075, 30) < -30 && delta(1000, RD_START, 1075, 95) > delta(1000, RD_START, 1000, 95));
    assert(!std::signbit(delta(1000, RD_START, 1200, 0)));  // a faded loss is +0, not −0
}

  // the song rating a run is played against: slowed −375 × (1 − tempo), faster up to +100, Wait for me −200
TEST(rating_effective_song) {
    assert(effectiveSongRating(1000, 1, false) == 1000);
    assert(std::abs(effectiveSongRating(1000, 0.6, false) - 850) < 1e-9);       // 60%: −150
    assert(std::abs(effectiveSongRating(1000, 0.6, true) - 650) < 1e-9);        // and Wait for me: −200 more
    assert(effectiveSongRating(1000, 1, true) == 800);
    assert(std::abs(effectiveSongRating(1000, 1.2, false) - 1075) < 1e-9);      // 120%: +75
    assert(effectiveSongRating(1000, 1.5, false) == 1100 && effectiveSongRating(1000, 3, false) == 1100);  // at most +100
}

  // onboarding levels, ranks (rounded rating, as shown) and the provisional mark
TEST(rating_ranks) {
    assert(startRating(0).r == 400 && startRating(1).r == 800 && startRating(2).r == 1200 && startRating(3).r == 1500);
    assert(startRating(0).rd == 250 && startRating(-1).r == 400 && startRating(9).r == 1500 && startRating(2).history.empty());
    Rank b = rank(699.4), a = rank(699.5), m = rank(2400);
    assert(b.name == "Beginner" && b.index == 0 && b.floor == 0 && b.next == 700);
    assert(a.name == "Apprentice" && a.index == 1 && a.floor == 700 && a.next == 1000);
    assert(rank(1000).name == "Player" && rank(1300).name == "Skilled" && rank(1600).name == "Expert");
    assert(m.name == "Master" && m.index == 5 && m.floor == 1900 && m.next == 0 && rank(1899).index == 4);
    assert(rank(0).index == 0 && rank(-50).index == 0);
    assert(!provisional(110) && provisional(110.1) && provisional(RD_START) && !provisional(RD_MIN));
    assert(setLanguage("pt-BR"));
    assert(rank(1000).name == "Músico" && rank(100).name == "Iniciante" && rank(2000).name == "Mestre");
    setLanguage("en");
}

  // what doesn't count: a partial run, a run with no notes, an instrument without a rating
TEST(rating_ignored_runs) {
    Progress p;
    p.ratings["whistle"] = Rating{900, RD_START};
    const Progress before = p;
    RunSummary part = scored(100);
    part.whole = false;
    assert(!rateRun(p, "whistle", 900, part, "2026-12-08").counted);
    assert(!rateRun(p, "whistle", 900, RunSummary{}, "2026-12-08").counted);
    RatingChange c = rateRun(p, "violin", 900, scored(100), "2026-12-08");
    assert(!c.counted && c.delta == 0 && p == before);
    // a counted run reports both ranks and the provisional mark
    c = rateRun(p, "whistle", 1050, scored(100), "2026-12-08");
    assert(c.counted && c.before == 900 && c.rankBefore.index == 1 && c.after > 1000 && c.rankAfter.index == 2 && c.provisional);
}

  // the RD grows back over idle days before the update (Glicko c), at most RD_START
TEST(rating_idle_days) {
    auto run = [](const std::string& lastDay) {
      Progress p;
      p.ratings["whistle"] = Rating{1000, RD_MIN, lastDay};
      return rateRun(p, "whistle", 1000, scored(95), "2026-12-08").delta;
    };
    const double same = run("2026-12-08"), week = run("2026-12-01"), years = run("2020-01-01"), none = run("");
    assert(same == none && same < week && week < years);
    assert(std::abs(years - delta(1000, RD_START, 1000, 95)) < 1e-9);  // capped: like a new rating
    // a year idle brings a settled RD back to about RD_START
    assert(std::sqrt(RD_MIN * RD_MIN + RD_GROWTH * RD_GROWTH * 365) > RD_START - 1);
    assert(run("2027-01-01") == same);  // a lastDay after today (clock moved back): no growth
}

  // history: one point per day, the rating after the day's last run; lastDay follows
TEST(rating_history) {
    Progress p;
    p.ratings["whistle"] = startRating(1);
    rateRun(p, "whistle", 900, scored(95), "2026-12-07");
    double r1 = rateRun(p, "whistle", 900, scored(90), "2026-12-07").after;
    const Rating& w = p.ratings["whistle"];
    assert(w.history.size() == 1 && w.history[0].day == "2026-12-07" && w.history[0].r == r1 && w.lastDay == "2026-12-07");
    double r2 = rateRun(p, "whistle", 900, scored(30), "2026-12-08").after;
    assert(w.history.size() == 2 && w.history[1].day == "2026-12-08" && w.history[1].r == r2 && r2 < r1 && w.lastDay == "2026-12-08");
}

  // ratings in progress.json: a round trip, and an old file without them still loads
TEST(rating_progress_file) {
    std::ofstream(home / "progress.json") << R"({"songs": {"a": {"whistle": {"best": 80, "plays": 2}}}, "days": ["2026-12-01"], "recent": ["a"]})";
    Progress old = loadProgress();
    assert(old.ratings.empty() && old.songs["a"]["whistle"].best == 80 && old.days.size() == 1);
    Progress p = old;
    p.ratings["whistle"] = startRating(2);
    p.ratings["violin"] = startRating(0);
    rateRun(p, "whistle", 1234.5, scored(77), "2026-12-08");
    saveProgress(p);
    assert(loadProgress() == p);
}

  // expected score and challenge tags (shared by the Songs page, Home and the MCP tools)
TEST(rating_expected_and_challenge) {
    assert(expectedScore(1000, 1000) == 68 && expectedScore(1000, 600) > 85 && expectedScore(1000, 1600) < 50);
    assert(expectedScore(1000, 3000) >= 40 && expectedScore(1000, -1000) <= 95);
    assert(challenge(1000, 850) == Challenge::Easy && challenge(1000, 851) == Challenge::Level);
    assert(challenge(1000, 1149) == Challenge::Level && challenge(1000, 1150) == Challenge::Stretch);
    assert(challenge(1000, 1400) == Challenge::Stretch && challenge(1000, 1401) == Challenge::TooHard);
    assert(challengeName(Challenge::Level) == "Your level");
}

  // Find my level (#137): the staircase picks the next excerpt from the last result
TEST(placement_next) {
    const std::vector<PlacementSong> songs = {{"a", 400}, {"b", 700}, {"c", 800}, {"d", 1000}, {"e", 1100}, {"f", 1400}};
    assert(placementNext(800, {}, songs) == "c" && placementNext(900, {}, songs) == "c");  // nearest; a tie: the earlier
    assert(placementNext(800, {}, {}).empty());
    // >= 80%: about 300 harder than the last song; < 50%: about 300 easier; between: near the rating after the runs
    assert(placementNext(850, {{{"c", 800}, 80}}, songs) == "e");
    assert(placementNext(750, {{{"c", 800}, 49}}, songs) == "a");  // 500: a 100 away, b 200
    assert(placementNext(990, {{{"d", 1000}, 65}}, songs) == "e");  // e 110 away, c 190; d is used
    assert(placementNext(1000, {{{"d", 1000}, 50}}, songs) == "e");
    // up only picks harder songs, down only easier ones: nothing left that way ends the test
    assert(placementNext(1500, {{{"f", 1400}, 95}}, songs).empty());
    assert(placementNext(300, {{{"a", 400}, 10}}, songs).empty());
    assert(placementNext(1000, {{{"e", 1100}, 30}}, songs) == "c");  // 800
    assert(placementNext(1100, {{{"c", 800}, 90}, {{"e", 1100}, 90}}, songs) == "f");
    // never a song twice, never more than PLACEMENT_EXCERPTS
    assert(placementNext(800, {{{"c", 800}, 70}}, songs) == "b");
    assert(placementNext(800, {{{"a", 400}, 90}, {{"c", 800}, 70}, {{"b", 700}, 70}}, songs).empty());
}

  // the test is offered only with a song within PLACEMENT_STEP of the rating: the desktop's lessons for an advanced player
TEST(placement_possible) {
    const std::vector<PlacementSong> lessons = {{"l1", 400}, {"l5", 600}, {"l8", 790}};
    assert(placementPossible(800, lessons) && placementPossible(1090, lessons) && placementPossible(100, lessons));
    assert(!placementPossible(1091, lessons) && !placementPossible(1200, lessons) && !placementPossible(1500, lessons));
    assert(!placementPossible(800, {}));
}

  // an excerpt stops after bar 8, or where the play order jumps back (a repeat) before that
TEST(placement_end) {
    std::string tune = "X:1\nT:t\nM:4/4\nL:1/4\nK:D\nA|";
    for (int b = 1; b <= 10; b++) tune += "D E F G|";
    Song s = importAbc(tune + "]\n").song;
    std::vector<int> order = playOrder(s);
    const int k = placementEnd(s, order);
    const std::vector<Pos> pos = positions(s);
    assert(k > 0 && k < (int)order.size() && pos[order[k - 1]].bar == 8 && pos[order[k]].bar == 9);
    assert(pos[order[0]].bar == 0);  // the pickup is played
    assert(placementEnd(s, order, 20) == (int)order.size());
    Song r = importAbc("X:1\nT:t\nM:4/4\nL:1/4\nK:D\n|:D E F G|A B c d:|e4|]\n").song;  // bars 1-2 twice, then 3
    order = playOrder(r);
    assert(placementEnd(r, order) == 8);  // the repeat starts at the 9th note
}
