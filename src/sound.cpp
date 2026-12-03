// Performance order, backing synth (one simple voice per instrument) and microphone pitch detection. No audio device code here (see audio.cpp).
#include "john.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace john {

static const double TAU = 6.283185307179586;

static bool endingHas(const std::string& list, int pass) {  // "1", "2", "1,3", "1-2"
  int a = 0, b = 0;
  for (size_t i = 0; i < list.size();) {
    int n = sscanf(list.c_str() + i, "%d-%d", &a, &b);
    if (n >= 1 && pass >= a && pass <= (n == 2 ? b : a)) return true;
    size_t comma = list.find(',', i);
    if (comma == std::string::npos) break;
    i = comma + 1;
  }
  return false;
}

std::vector<int> playOrder(const Song& s) {
  std::vector<int> order;
  std::set<size_t> jumped;  // repeat signs already taken once
  size_t start = 0, i = 0;  // start: where the current repeat goes back to
  int pass = 1;
  bool skipping = false, inEnding = false;
  auto newSection = [&](size_t at) { start = at; pass = 1; skipping = inEnding = false; };
  while (i < s.events.size() && order.size() < s.events.size() * 4) {
    const Event& e = s.events[i];
    if (e.kind != Kind::Bar) {
      if (!skipping) order.push_back((int)i);
      i++;
      continue;
    }
    bool repeatEnd = e.bar == ":|" || e.bar == "::";
    if (repeatEnd && !skipping && !jumped.count(i)) {
      jumped.insert(i);
      pass++;
      i = start;
      continue;
    }
    if (!e.ending.empty()) { inEnding = true; skipping = !endingHas(e.ending, pass); }
    else if (e.bar == "|:" || repeatEnd) newSection(i + 1);  // repeat done (or an implied 1st ending closed)
    else if ((e.bar == "||" || e.bar == "|]") && inEnding) newSection(i + 1);
    i++;
  }
  return order;
}

double soundingFreq(int midi, int octave) { return 440.0 * std::pow(2.0, (midi + 12 * octave - 69) / 12.0); }
double writtenMidiFromFreq(double hz, int octave) { return 69 + 12 * std::log2(hz / 440.0) - 12 * octave; }

static bool has(const std::vector<std::string>& marks, const char* t) { return std::find(marks.begin(), marks.end(), t) != marks.end(); }

Performance perform(const Song& s, double bpm, int fromOrder, bool countIn, const std::string& sound,
                    const std::optional<Instrument>& player) {
  Performance p;
  const Instrument on = player.value_or(instrumentOf(s));
  p.octave = on.octave;  // pitch always follows the player's instrument, whatever the sound
  p.sound = sound.empty() ? on.sound : sound;
  if (std::find(SOUNDS.begin(), SOUNDS.end(), p.sound) == SOUNDS.end()) p.sound = "whistle";
  // What each voice plays (kb/notes/playback-voice-ornaments.md): finger ornaments on whistle, fiddle and guitars
  // (as hammer-ons/pull-offs), slides on all but piano, vibrato on all but piano and guitar, breaths on the winds,
  // grace notes, turns and shakes on all; a singer (Instrument::voice) breathes whatever the sound. The marks are the
  // player's (marks(), #86): its equivalents, not hidden ones.
  const std::string& snd = p.sound;
  const bool fingered = snd != "piano" && snd != "harmonica";
  const bool slides = snd != "piano";
  const bool vibrato = snd != "piano" && snd != "guitar";
  const bool breathes = snd == "whistle" || snd == "harmonica" || on.voice;
  const bool plucked = snd == "piano" || snd == "guitar" || snd == "electric-guitar";  // every note is a new attack
  bpm = std::clamp(bpm, 20.0, 400.0);
  const double secPerTick = 60.0 / bpm / (WHOLE / 4);
  const int bar = meterTicks(s.meter);
  const int beat = compoundMeter(s.meter) ? WHOLE * 3 / 8 : WHOLE / 4;
  auto order = playOrder(s);
  fromOrder = std::clamp(fromOrder, 0, (int)order.size());
  auto pos = positions(s);
  const int off = fromOrder < (int)order.size() ? pos[order[fromOrder]].tick % beat : 0;  // first note's offset into its beat
  if (countIn) {  // one bar of clicks on the same beat grid as the music (pickups start mid-beat)
    p.countIn = (bar + off) * secPerTick;
    for (int t = 0; t < bar; t += beat) p.clicks.push_back({t * secPerTick, t == 0});
  }
  double t = p.countIn;
  int lastEv = -1;  // last note event merged into voices.back()
  for (size_t k = fromOrder; k < order.size(); k++) {
    const Event& e = s.events[order[k]];
    double dur = e.len * secPerTick;
    if (e.kind == Kind::Note) {
      if (!p.voices.empty() && s.events[lastEv].tie && p.voices.back().midi == e.midi &&
          std::abs(p.voices.back().start + p.voices.back().dur - t) < 1e-6) {
        p.voices.back().dur += dur;  // tied: extend the previous note
        lastEv = order[k];
      } else {
        lastEv = order[k];
        const std::vector<std::string> m = marks(e.techniques, on).shown;
        Voice v;
        v.ev = order[k];
        v.ord = (int)k;
        v.midi = e.midi;
        v.start = t;
        v.dur = dur;
        v.tongued = has(m, "tongue") || has(m, "accent") || p.voices.empty();
        v.vibrato = vibrato && has(m, "vibrato");
        // ponytail: grace pitches are approximate (+4 / -2 semitones); real cuts depend on the finger used
        if (fingered) {
          if (has(m, "cut")) v.graces.push_back({0, 4});
          if (has(m, "double_cut")) { v.graces.push_back({0, 4}); v.graces.push_back({0.05, 4}); }
          if (has(m, "tap")) v.graces.push_back({0, -2});
          if (has(m, "roll")) { v.graces.push_back({dur / 3, 4}); v.graces.push_back({dur * 2 / 3, -2}); }
          if (has(m, "short_roll")) { v.graces.push_back({0, 4}); v.graces.push_back({dur / 2, -2}); }
          if (has(m, "cran")) for (int i = 0; i < 3; i++) v.graces.push_back({dur * i / 4, 4 + (i == 1 ? 3 : 0)});
        }
        if (has(m, "staccato")) v.gap = dur / 2;
        if (breathes && has(m, "breath")) v.gap = std::max(v.gap, std::min(0.25, dur * 0.3));
        if (plucked) v.gap = std::max(v.gap, std::min(0.012, dur / 4));  // short damp: the next note is a new attack
        // the equivalents (#86), on every voice: a grace a step above, a turn above-note-below-note, a shake to the next
        // hole up. Their notes are 35 ms, shorter on short notes (a quarter of what sounds), so the main note is heard.
        // ponytail: fixed intervals (+2/-2, shake +3), not the key's scale steps or the harp's real next hole
        const double heard = dur - v.gap, g = std::min(0.035, heard / 4);
        if (has(m, "grace") || has(m, "turn") || has(m, "shake")) v.graceLen = g;
        if (has(m, "grace")) v.graces.push_back({0, 2});
        if (has(m, "turn")) { v.graces.push_back({0, 2}); v.graces.push_back({2 * g, -2}); }
        if (has(m, "shake")) for (double at = g; at + 2 * g < heard; at += 4 * g) { v.graces.push_back({at, 3}); v.graces.push_back({at + g, 3}); }
        if (slides && has(m, "slide")) v.graces.push_back({-1, -2});  // -1 marks a slide from 2 semitones below
        if (!p.voices.empty()) {  // articulate the previous note if this one is tongued or repeats its pitch
          Voice& prev = p.voices.back();
          bool samePitch = prev.midi == v.midi && v.graces.empty();
          if ((v.tongued || samePitch) && prev.gap < 0.03) prev.gap = 0.03;
        }
        p.voices.push_back(v);
      }
    }
    t += dur;
  }
  // metronome clicks for the whole performance, aligned to bars (pickup bars start mid-bar)
  if (fromOrder < (int)order.size()) {
    int firstTick = pos[order[fromOrder]].tick;
    double barStart = p.countIn - firstTick * secPerTick;
    for (double bt = barStart; bt < t; bt += bar * secPerTick)
      for (int b = 0; b < bar; b += beat) {
        double ct = bt + b * secPerTick;
        if (ct >= p.countIn - off * secPerTick - 1e-6 && ct < t) p.clicks.push_back({ct, b == 0});
      }
  }
  p.length = t;
  return p;
}

void Synth::render(const Performance& p, long long& pos, float* out, int frames) {
  const double dt = 1.0 / sampleRate;
  const std::string& s = p.sound;
  const bool violin = s == "violin", piano = s == "piano", guitar = s == "guitar", electric = s == "electric-guitar",
             harmonica = s == "harmonica", whistle = !(violin || piano || guitar || electric || harmonica);
  // envelope: attack/release time constants (s), decay time constant for struck/plucked voices (0 = sustained)
  const double attack = violin ? 0.04 : harmonica ? 0.012 : whistle ? 0.004 : 0.002;
  const double release = violin ? 0.01 : harmonica ? 0.004 : whistle ? 0.0015 : 0.003;
  const double decay = piano ? 1.5 : guitar ? 0.9 : electric ? 2.5 : 0;
  const double airNoise = whistle ? 0.06 : harmonica ? 0.03 : violin ? 0.02 : 0;  // breath / bow noise
  for (int i = 0; i < frames; i++, pos++) {
    double t = pos * dt;
    while (vi < p.voices.size() && p.voices[vi].start + p.voices[vi].dur <= t) vi++;  // forward only: new Synth per playback
    while (ci < p.clicks.size() && p.clicks[ci].first + 0.03 <= t) ci++;
    double target = 0, freq = 0, breathNoise = 0, into = 0;
    if (vi < p.voices.size() && p.voices[vi].start <= t) {
      const Voice& v = p.voices[vi];
      into = t - v.start;
      if (into < v.dur - v.gap) {
        target = decay > 0 ? std::exp(-into / decay) : 1;
        double semis = 0;
        for (auto [at, g] : v.graces) {
          if (at < 0 && into < 0.12) semis = g * (1 - into / 0.12);  // slide up
          else if (at >= 0 && into >= at && into < at + v.graceLen) semis = g;
        }
        if (v.vibrato && into > 0.2) semis += 0.25 * std::sin(TAU * 5.5 * into);
        freq = soundingFreq(v.midi, p.octave) * std::pow(2.0, semis / 12);
        if (whistle && v.tongued && into < 0.012) breathNoise = 0.5;  // the whistle's chiff
      }
    }
    // amplitude follows the target; legato notes keep the amplitude (plucked/struck voices damp briefly, see perform())
    double rate = target > amp ? attack : release;
    amp += (target - amp) * std::min(1.0, dt / rate);
    if (freq > 0) phase += TAU * freq * dt;
    if (phase > TAU) phase = std::fmod(phase, TAU);
    rng = rng * 1664525u + 1013904223u;
    double white = (rng >> 8) / double(1 << 24) * 2 - 1;
    noise += (white - noise) * 0.2;  // softened breath noise
    // ponytail: a few fixed harmonics per instrument, no samples or physical models; tune by ear
    double tone = 0;
    if (violin || guitar)  // sawtooth-like; a plucked string loses its upper harmonics first
      for (int k = 1; k <= 8; k++) tone += 0.55 * std::sin(k * phase) / k * (guitar ? std::exp(-into * (k - 1) * 3) : 1);
    else if (piano)
      for (int k = 1; k <= 6; k++) tone += 0.9 * std::sin(k * phase) / (k * k) * std::exp(-into * (k - 1) * 1.5);
    else if (harmonica)  // reed: strong low harmonics
      tone = 0.5 * (std::sin(phase) + 0.6 * std::sin(2 * phase) + 0.45 * std::sin(3 * phase) + 0.3 * std::sin(4 * phase) + 0.2 * std::sin(5 * phase));
    else if (electric)  // soft-clipped (overdriven) pluck
      tone = 0.9 * std::tanh(2.5 * (std::sin(phase) + 0.5 * std::sin(2 * phase) + 0.25 * std::sin(3 * phase)));
    else
      tone = std::sin(phase) + 0.18 * std::sin(2 * phase) + 0.06 * std::sin(3 * phase);
    double sample = melody ? amp * (0.8 * tone + airNoise * noise) + breathNoise * noise : 0;
    if (metronome && ci < p.clicks.size() && t >= p.clicks[ci].first) {
      double ct = t - p.clicks[ci].first;
      sample += 0.5 * std::exp(-ct * 150) * std::sin(TAU * (p.clicks[ci].second ? 2000 : 1400) * ct);
    }
    out[i] = float(sample * volume * 0.35);
  }
}

float rms(const float* x, int n) {
  double s = 0;
  for (int i = 0; i < n; i++) s += x[i] * x[i];
  return n ? float(std::sqrt(s / n)) : 0;
}

float detectPitch(const float* x, int n, int sr, float fmin, float fmax) {
  int tauMin = std::max(2, int(sr / fmax)), tauMax = std::min(int(sr / fmin), n / 2);
  if (tauMax <= tauMin + 2) return 0;
  int w = n - tauMax - 1;
  std::vector<float> d(tauMax + 2, 0);
  for (int tau = 1; tau <= tauMax + 1; tau++) {
    double sum = 0;
    for (int j = 0; j < w; j++) { double v = x[j] - x[j + tau]; sum += v * v; }
    d[tau] = float(sum);
  }
  // cumulative mean normalized difference
  double running = 0;
  d[0] = 1;
  for (int tau = 1; tau <= tauMax + 1; tau++) {
    running += d[tau];
    d[tau] = running > 0 ? float(d[tau] * tau / running) : 1;
  }
  int best = -1;
  for (int tau = tauMin; tau <= tauMax; tau++)
    if (d[tau] < 0.15f) {
      while (tau + 1 <= tauMax && d[tau + 1] < d[tau]) tau++;
      best = tau;
      break;
    }
  if (best < 0) return 0;
  double a = d[best - 1], b = d[best], c = d[best + 1];
  double shift = (a - 2 * b + c) != 0 ? 0.5 * (a - c) / (a - 2 * b + c) : 0;
  return float(sr / (best + std::clamp(shift, -1.0, 1.0)));
}

float heardCents(float heard, int want, const Instrument& in) {
  float c = (heard - want) * 100;
  if (in.voice) c -= 1200 * std::round(c / 1200);  // singers pick their own octave
  return c;
}

MicNote judgeNote(float heard, int want, float tol, const Instrument& in) {
  if (heard <= 0) return MicNote::Wrong;
  float c = std::abs(heardCents(heard, want, in));
  return c <= tol ? MicNote::Right : std::abs(c - 1200) <= tol ? MicNote::Octave : MicNote::Wrong;
}

bool sameHeard(int a, int b, const Instrument& in) { return in.voice ? (a - b) % 12 == 0 : a == b; }

MicSearch micSearch(const Instrument& in, int sampleRate) {
  MicSearch m;
  const float wide = in.voice ? 2 : 1;
  m.fmin = (float)soundingFreq(in.low, in.octave) * 0.8f / wide;
  m.fmax = (float)soundingFreq(in.high, in.octave) * 1.15f * wide;
  // detectPitch searches periods up to n / 2. Other instruments keep 2048 as before #87 (a piano's A0 isn't worth 8192).
  while (in.voice && m.window < 2 * sampleRate / m.fmin && m.window < 8192) m.window *= 2;
  return m;
}

std::optional<int> sungNote(const std::vector<float>& hz) {
  std::vector<float> v;
  for (float f : hz) if (f >= VOICE_MIN_HZ && f <= VOICE_MAX_HZ) v.push_back(f);
  if (v.empty() || v.size() * 3 < hz.size()) return std::nullopt;
  std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());  // the median: a cracked or wobbly frame doesn't move it
  return (int)std::lround(writtenMidiFromFreq(v[v.size() / 2], 0));
}

std::optional<Instrument> myVoice(const Instrument& preset, int a, int b) {
  const int lo = std::min(a, b), hi = std::max(a, b);
  if (hi - lo < 7) return std::nullopt;  // at least a fifth, or a take caught something else
  Instrument in;
  in.id = "my-voice";
  in.name = "My voice";  // English in the file (the MCP server reads it); the GUI shows it through tr()
  in.octave = preset.octave;
  in.low = lo - 12 * in.octave, in.high = hi - 12 * in.octave;
  in.techniques = preset.techniques;
  in.instead = preset.instead;
  in.sound = preset.sound;
  in.voice = in.custom = true;
  return in;
}

float levelDb(float level) { return level > 0 ? std::max(METER_MIN_DB, 20 * std::log10(level)) : METER_MIN_DB; }
float meterPos(float level) { return std::min(1.0f, 1 - levelDb(level) / METER_MIN_DB); }
float gateAt(float pos) { return std::clamp(std::pow(10.0f, (1 - pos) * METER_MIN_DB / 20), GATE_MIN, GATE_MAX); }

void PeakHold::update(float level, long long samples, int rate) {
  held += samples;
  if (held > rate) peak *= std::pow(10.0f, -float(std::min(held - rate, samples)) / rate);  // -20 dB per second
  if (level >= peak) peak = level, held = 0;
}

void NoiseTake::add(const float* x, int n) {
  const int skipped = (int)std::clamp(skip - got, 0LL, (long long)n);
  got += n;
  x += skipped, n -= skipped;
  // 1024-sample stretches: a frame's batch varies with the frame rate, the stretch doesn't (a short batch is one stretch)
  for (int i = 0; i + 1024 <= n; i += 512) stretches.push_back(rms(x + i, 1024));
  if (n < 1024 && n > 0) stretches.push_back(rms(x, n));
}
float NoiseTake::gate() const {
  if (stretches.empty()) return GATE_MIN;
  std::vector<float> v = stretches;
  auto p90 = v.begin() + v.size() * 9 / 10;
  std::nth_element(v.begin(), p90, v.end());
  return std::clamp(*p90 * 2, GATE_MIN, GATE_MAX);
}

MicHint MicHints::update(float level, float gate, bool pitched, long long samples, int rate) {
  const double dt = rate > 0 ? double(samples) / rate : 0;
  const bool over = level > gate;
  if (over && pitched) near = noNote = 0;  // a note heard
  else if (over) near = 0, noNote = std::min(4.0, noNote + dt);
  else {
    noNote = std::max(0.0, noNote - dt / 4);
    near = pitched && level >= gate / 2 ? std::min(2.0, near + dt) : std::max(0.0, near - dt / 4);
  }
  return hint();
}
MicHint MicHints::hint() const { return noNote >= 3 ? MicHint::NoNote : near >= 1 ? MicHint::TooQuiet : MicHint::None; }

}  // namespace john
