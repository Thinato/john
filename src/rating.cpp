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
  const double q = std::log(10.0) / 400, pi = std::acos(-1.0);
  const double g = 1 / std::sqrt(1 + 3 * q * q * SONG_RD * SONG_RD / (pi * pi));
  const double e = 1 / (1 + std::pow(10.0, -g * (me.r - songRating) / 400));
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

}  // namespace john
