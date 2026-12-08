// Skill rating: Glicko-1 per instrument, effective song rating, ranks (rating.hpp).
#include "john.hpp"
#include <algorithm>
#include <cmath>

namespace john {

Rating startRating(int level) {
  Rating r;
  static const double starts[] = {400, 800, 1200, 1500};  // the first lessons rate about 400 (song_rating test)
  r.r = starts[std::clamp(level, 0, 3)];
  return r;
}

double effectiveSongRating(double songRating, double tempoFactor, bool waitForMe) {
  double r = songRating - (waitForMe ? WAIT_FOR_ME : 0);
  if (tempoFactor < 1) return r - SLOW_PER_TEMPO * (1 - tempoFactor);
  return r + std::min(FAST_MAX, SLOW_PER_TEMPO * (tempoFactor - 1));
}

Rank rank(double r) {
  const char* names[] = {tr("Beginner"), tr("Apprentice"), tr("Player"), tr("Skilled"), tr("Expert"), tr("Master")};
  static const int floors[] = {0, 700, 1000, 1300, 1600, 1900};
  int i = 5;
  while (i > 0 && std::lround(r) < floors[i]) i--;
  return {names[i], i, floors[i], i < 5 ? floors[i + 1] : 0};
}

bool provisional(double rd) { return rd > RD_PROVISIONAL; }

static const double Q = std::log(10.0) / 400, PI = std::acos(-1.0);
static const double G = 1 / std::sqrt(1 + 3 * Q * Q * SONG_RD * SONG_RD / (PI * PI));  // Glicko g() of a song's RD
static double expected(double me, double song) { return 1 / (1 + std::pow(10.0, -G * (me - song) / 400)); }

int expectedScore(double me, double song) {
  return (int)std::lround(SCORE_ZERO + (SCORE_FULL - SCORE_ZERO) * expected(me, song));
}

Challenge challenge(double me, double song) {
  const double gap = song - me;
  return gap <= -CLAMP_GAP ? Challenge::Easy : gap < CLAMP_GAP ? Challenge::Level : gap <= 400 ? Challenge::Stretch : Challenge::TooHard;
}

std::string challengeName(Challenge c) {
  switch (c) {
    case Challenge::Easy: return tr("Easy for you");
    case Challenge::Level: return tr("Your level");
    case Challenge::Stretch: return tr("Challenge");
    default: return tr("Too hard");
  }
}

RatingChange rateRun(Progress& p, const std::string& instrument, double songRating, const RunSummary& run,
                     const std::string& today) {
  RatingChange c;
  auto it = p.ratings.find(instrument);
  if (!run.whole || !run.notes || it == p.ratings.end()) return c;
  Rating& me = it->second;
  c.counted = true;
  c.before = me.r;
  c.rankBefore = rank(me.r);
  // RD grows back over the idle days (Glicko step 1)
  const int idle = dayNumber(today) - dayNumber(me.lastDay);
  if (dayNumber(me.lastDay) >= 0 && idle > 0) me.rd = std::min(RD_START, std::sqrt(me.rd * me.rd + RD_GROWTH * RD_GROWTH * idle));
  // one Glicko-1 game against the song (step 2), with a continuous outcome
  const double q = Q, g = G, e = expected(me.r, songRating);
  const double s = std::clamp((run.score - SCORE_ZERO) / (SCORE_FULL - SCORE_ZERO), 0.0, 1.0);
  const double d2inv = q * q * g * g * e * (1 - e), denom = 1 / (me.rd * me.rd) + d2inv;
  double delta = q / denom * g * (s - e);
  // a loss on a harder song and a gain on an easier one fade linearly to 0 at CLAMP_GAP: no loss on a song 150+
  // above, no gain on one 150+ below, and no jump on the way there
  const double fade = std::clamp(1 - std::abs(songRating - me.r) / CLAMP_GAP, 0.0, 1.0);
  if ((songRating > me.r && delta < 0) || (songRating < me.r && delta > 0)) delta = fade > 0 ? delta * fade : 0;  // no −0
  me.r += delta;
  me.rd = std::max(RD_MIN, std::sqrt(1 / denom));
  me.lastDay = today;
  if (me.history.empty() || me.history.back().day != today) me.history.push_back({today, me.r});
  else me.history.back().r = me.r;
  c.after = me.r;
  c.delta = delta;
  c.rankAfter = rank(me.r);
  c.provisional = provisional(me.rd);
  return c;
}

std::string placementNext(double rating, const std::vector<PlacementRun>& done, const std::vector<PlacementSong>& candidates) {
  if (done.size() >= PLACEMENT_EXCERPTS) return "";
  double target = rating;
  int dir = 0, last = 0;  // dir: +1 only harder songs than the last, -1 only easier ones
  if (!done.empty()) {
    last = done.back().song.rating;
    if (done.back().score >= PLACEMENT_UP) target = last + PLACEMENT_STEP, dir = 1;
    else if (done.back().score < PLACEMENT_DOWN) target = last - PLACEMENT_STEP, dir = -1;
  }
  std::string best;
  double gap = 1e9;
  for (auto& c : candidates) {
    if (std::any_of(done.begin(), done.end(), [&](auto& d) { return d.song.id == c.id; })) continue;
    if (dir && (c.rating - last) * dir <= 0) continue;
    if (std::abs(c.rating - target) < gap) gap = std::abs(c.rating - target), best = c.id;
  }
  return best;
}

bool placementPossible(double rating, const std::vector<PlacementSong>& candidates) {
  return std::any_of(candidates.begin(), candidates.end(), [&](auto& c) { return std::abs(c.rating - rating) <= PLACEMENT_STEP; });
}

int placementEnd(const Song& s, const std::vector<int>& order, int bars) {
  const std::vector<Pos> pos = positions(s);
  int prev = 0;
  for (int k = 0; k < (int)order.size(); k++) {
    const int b = order[k] >= 0 && order[k] < (int)pos.size() ? pos[order[k]].bar : prev;
    if (b > bars || b < prev) return k;
    prev = b;
  }
  return (int)order.size();
}

}  // namespace john
