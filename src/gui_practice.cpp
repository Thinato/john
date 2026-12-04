// The Practice page: playback and practice (the transport bar, the mic, wait-for-me and play-along grading), the score
// and its side panel.
#include "gui.hpp"
#include <algorithm>
#include <cmath>

// ---------------- playback & practice ----------------
static bool tiedFromPrev(const App& a, int k) {  // note k only continues a tie, it is not played again
  if (k <= 0 || k >= (int)a.order.size()) return false;
  const Event& p = a.song->events[a.order[k - 1]];
  const Event& e = a.song->events[a.order[k]];
  return p.kind == Kind::Note && p.tie && e.kind == Kind::Note && p.midi == e.midi;
}

static int firstNoteFrom(const App& a, int k) {  // next note the player must actually play
  while (k < (int)a.order.size()) {
    const Event& e = a.song->events[a.order[k]];
    if (e.kind == Kind::Note && !tiedFromPrev(a, k) && myInstrument(a.set).plays(e.midi)) break;
    k++;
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

static void resetPractice(App& a) {
  a.grades.assign(a.song->events.size(), App::None);
  a.waitK = firstNoteFrom(a, startOrder(a));
  a.stable = 0;
  a.needRelease = false;
}

static void startPlayback(App& a, int fromOrder, bool countIn) {
  a.playFrom = fromOrder;
  a.gradeVi = 0;
  a.frames = a.hits = a.octs = 0;
  a.audio.play(perform(*a.song, a.bpm, fromOrder, countIn, a.set.sound, myInstrument(a.set)));
}

static void restartHere(App& a) {  // restart playback at the current note, e.g. with a new tempo or sound
  double t = a.audio.playTime();
  int from = a.playFrom;
  for (auto& v : a.audio.performance().voices) if (v.start <= t) from = v.ord;
  startPlayback(a, from, false);
}

void practiceUpdate(App& a, float dt) {
  if (!a.song) { a.audio.stop(); a.practiceFor.clear(); return; }
  auto order = playOrder(*a.song);
  if (a.practiceFor != a.current || order != a.order || a.grades.size() != a.song->events.size()) {  // new or edited song
    a.audio.stop();
    if (a.practiceFor != a.current) a.bpm = a.song->tempo ? (float)a.song->tempo : (float)a.set.tempo;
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
  auto cents = [&](int midi) { return heardCents(a.heard, midi, me); };  // a voice: to the nearest octave of the note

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
        if (a.frames > 0 && v.ord >= 0 && v.ord < (int)a.order.size())
          gradeWithTies(a, v.ord, a.hits * 2 >= a.frames ? App::Good : a.octs * 2 >= a.frames ? App::Octave : App::Miss);
        a.frames = a.hits = a.octs = 0;
        a.gradeVi++;
      }
      if (a.gradeVi < p.voices.size()) {
        const Voice& v = p.voices[a.gradeVi];
        if (tl >= v.start + v.dur * 0.25 && tl < v.start + v.dur - v.gap) {  // skip the attack and graces
          a.frames++;
          MicNote m = judgeNote(a.heard, v.midi, a.set.tolerance, me);
          a.hits += m == MicNote::Right;
          a.octs += m == MicNote::Octave;
        }
      }
    }
  } else {
    if (a.audio.performance().length > 0) a.audio.stop();  // finished
    if (a.listen && a.mode == App::Wait && a.waitK < (int)a.order.size()) {
      const Event& e = a.song->events[a.order[a.waitK]];
      a.cursor = a.order[a.waitK];
      bool right = judgeNote(a.heard, e.midi, a.set.tolerance, me) == MicNote::Right;
      // re-articulation for repeated notes: a cut (pitch jump), a tongued dip in level, or a real gap (2+ frames)
      a.dropFrames = a.heard == 0 ? a.dropFrames + 1 : 0;
      if ((a.heard > 0 && std::abs(cents(e.midi)) > 100) || (a.held > 0 && recent < a.held * 0.4f) || a.dropFrames >= 2)
        a.needRelease = false;
      if (a.heard > 0) a.held += (recent - a.held) * 0.2f;
      if (right && !a.needRelease) {
        a.stable += dt;
        if (a.stable >= 0.08) {
          gradeWithTies(a, a.waitK, App::Good);
          a.waitK = firstNoteFrom(a, a.waitK + 1);
          a.needRelease = a.waitK < (int)a.order.size() && sameHeard(a.song->events[a.order[a.waitK]].midi, e.midi, me);  // a singer's octave leap too
          a.stable = 0;
        }
      } else a.stable = 0;
    }
  }
  if (a.cursor < 0 && prevCursor >= 0) a.cursorSys = -1;
}

// Text at the end of the mic row (after SameLine), on the next line when the row has no room left, wrapped.
static void rowText(ImVec4 col, const std::string& text) {
  if (ImGui::CalcTextSize(text.c_str()).x > ImGui::GetContentRegionAvail().x) ImGui::NewLine();
  ImGui::PushStyleColor(ImGuiCol_Text, col);
  ImGui::TextWrapped("%s", text.c_str());
  ImGui::PopStyleColor();
}

// The mic level meter (#110), draw only: grey under the noise gate, green over it, a marker at the gate and the peak
// tick. Click or drag moves the gate, the same setting as Settings > Noise gate.
static void levelMeter(App& a, float w) {
  const float h = ImGui::GetFrameHeight();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##level", {w, h});
  if (ImGui::IsItemActive()) a.set.gate = gateAt((ImGui::GetIO().MousePos.x - p.x) / w);
  if (ImGui::IsItemHovered() || ImGui::IsItemActive())
    ImGui::SetTooltip(tr("Mic level. Sounds under the marker (noise gate, %.0f dB) are ignored: click or drag to move it, from -60 to -20 dB (also in Settings). The right third is the loud range."), levelDb(a.set.gate));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  auto x = [&](float level) { return p.x + meterPos(level) * w; };
  const float g = x(a.set.gate), l = x(a.level), pk = x(a.peak.peak), y0 = p.y + 4, y1 = p.y + h - 4;
  const ImU32 grey = IM_COL32(130, 130, 130, 255), green = IM_COL32(70, 200, 90, 255);
  dl->AddRectFilled(p, {p.x + w, p.y + h}, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
  dl->AddRectFilled({p.x, y0}, {std::min(l, g), y1}, grey);
  if (l > g) dl->AddRectFilled({g, y0}, {l, y1}, green);
  if (a.peak.peak > 0) dl->AddLine({pk, y0}, {pk, y1}, a.peak.peak > a.set.gate ? green : grey, 2);
  const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
  dl->AddLine({g, p.y + 1}, {g, p.y + h - 1}, ink, 2);
  const float t = std::clamp(g, p.x + 4, p.x + w - 4);  // the triangle stays inside the meter
  dl->AddTriangleFilled({t - 4, p.y}, {t + 4, p.y}, {t, p.y + 5}, ink);
}

// SameLine when the next control (w px wide) fits in what's left of the row, otherwise it starts the next row (#112).
// Returns the width to give it: w, or the whole row when even that is narrower.
static float sameLineFits(float w) {
  ImGui::SameLine();
  if (w > ImGui::GetContentRegionAvail().x) ImGui::NewLine();
  return std::min(w, ImGui::GetContentRegionAvail().x);
}
static float buttonW(const std::string& label) { return ImGui::CalcTextSize(label.c_str(), nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2; }
static float checkW(const std::string& label) { return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label.c_str(), nullptr, true).x; }

void transportBar(App& a) {
  bool playing = a.audio.playing();
  bool space = ImGui::IsKeyPressed(ImGuiKey_Space, false) && !ImGui::GetIO().WantTextInput;
  if (ImGui::Button(("  " + std::string(playing ? tr("Stop") : tr("Play")) + "  ###play").c_str()) || space) {
    if (playing) a.audio.stop();
    else startPlayback(a, startOrder(a), a.set.countIn);
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", a.set.countIn ? tr("Space. Starts from the selected note, after a one-bar count-in.") : tr("Space. Starts from the selected note."));
  ImGui::SetNextItemWidth(sameLineFits(170));
  ImGui::SliderFloat("##bpm", &a.bpm, 40, 220, tr("tempo %.0f"));
  if (ImGui::IsItemDeactivatedAfterEdit() && playing) restartHere(a);  // with the new tempo
  if (ImGui::IsItemHovered()) ImGui::SetTooltip(tr("Quarter notes per minute (song tempo: %s)"), a.song->tempo ? std::to_string(a.song->tempo).c_str() : tr("not set"));
  auto soundName = [&](const std::string& id) { return instName(id, a.set.whistle, a.set.harp); };
  std::string songSound = trf("%s (mine)", instName(myInstrument(a.set)).c_str());
  std::string soundLabel = trf("sound: %s", (a.set.sound.empty() ? songSound : soundName(a.set.sound)).c_str());
  ImGui::SetNextItemWidth(sameLineFits(std::max(170.0f, ImGui::CalcTextSize(soundLabel.c_str()).x + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2)));  // longer in Portuguese
  if (ImGui::BeginCombo("##sound", soundLabel.c_str())) {
    if (ImGui::Selectable(songSound.c_str(), a.set.sound.empty())) { a.set.sound.clear(); if (playing) restartHere(a); }
    for (auto& id : SOUNDS)
      if (ImGui::Selectable(soundName(id).c_str(), a.set.sound == id)) { a.set.sound = id; if (playing) restartHere(a); }
    ImGui::EndCombo();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Which instrument plays the tune (saved, also in Settings). The notes sound in your instrument's octave."));
  sameLineFits(checkW(L("Melody")));
  bool melody = a.audio.melody;
  if (ImGui::Checkbox(L("Melody").c_str(), &melody)) a.audio.melody = melody;
  sameLineFits(checkW(L("Metronome")));
  ImGui::Checkbox(L("Metronome").c_str(), &a.set.metronome);
  ImGui::SetNextItemWidth(sameLineFits(90));
  ImGui::SliderFloat("##vol", &a.set.volume, 0, 1, tr("volume %.1f"));

  // microphone row
  if (ImGui::Button((std::string(a.listen ? tr("Mic: on") : tr("Mic: off")) + "###mic").c_str())) {
    a.listen = !a.listen;
    if (a.listen && !a.audio.startMic()) a.listen = false;
    if (!a.listen) a.audio.stopMic();
    a.silentFor = 0;
    a.micLast = a.audio.micSamples(), a.level = 0, a.peak = {}, a.hints = {}, a.noiseTake.reset();  // the mic may already be open (Find my range)
  }
  if (a.listen) {
    const std::string autoLabel = std::string(a.noiseTake ? tr("Cancel") : tr("Auto")) + "###auto";
    const float autoW = ImGui::GetStyle().ItemSpacing.x + buttonW(autoLabel);  // the meter and Auto stay together
    levelMeter(a, std::max(40.0f, sameLineFits(140 + autoW) - autoW));
    ImGui::SameLine();
    if (ImGui::Button(autoLabel.c_str())) {  // cancel: the device may have stopped
      if (a.noiseTake) a.noiseTake.reset();
      else a.noiseTake.emplace(a.audio.micRate());
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Stay quiet for a second: sets the noise gate just above the room noise."));
  }
  sameLineFits(checkW(L("Wait for me")));
  if (ImGui::RadioButton(L("Wait for me").c_str(), a.mode == App::Wait)) { a.mode = App::Wait; resetPractice(a); }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("The cursor waits on each note until you play it in tune."));
  sameLineFits(checkW(L("Play along")));
  if (ImGui::RadioButton(L("Play along").c_str(), a.mode == App::PlayAlong)) a.mode = App::PlayAlong;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Press Play and play with the backing. Notes turn green (right), red (wrong) or orange (wrong octave).\nUse headphones, or untick Melody and follow the metronome, so the mic doesn't hear the backing."));
  ImGui::SetNextItemWidth(sameLineFits(110));
  ImGui::SliderFloat("##tol", &a.set.tolerance, 10, 100, tr("tolerance %.0fc"));
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("How far from the note (in cents, 100 = a semitone) still counts as right."));
  sameLineFits(buttonW(L("Reset marks")));
  if (ImGui::Button(L("Reset marks").c_str())) resetPractice(a);
  if (ImGui::BeginPopupContextItem("calib")) {
    ImGui::SliderFloat(L("mic gate").c_str(), &a.set.gate, 0.001f, 0.1f, "%.3f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat(L("latency ms").c_str(), &a.set.latencyMs, 0, 300, "%.0f");
    ImGui::EndPopup();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Right-click for mic calibration (noise gate, latency; also in Settings)."));

  if (a.listen) {
    ImGui::SameLine();
    if (a.heard > 0) {
      int m = (int)std::lround(a.heard);
      float c = (a.heard - m) * 100;
      ImVec4 col = std::abs(c) <= a.set.tolerance ? ImVec4(0.3f, 0.9f, 0.4f, 1) : ImVec4(1, 0.7f, 0.2f, 1);
      const Instrument me = myInstrument(a.set);
      bool whistle = me.hints && a.set.hints;
      rowText(col, trf("hearing %s %+.0fc  %s", noteName(spell(a.song->key, m)).c_str(), c,
                       whistle ? fingeringText(finger(me.key, m)).c_str() : ""));
      if (a.cursor >= 0 && a.cursor < (int)a.song->events.size() && !me.voice) {  // singers pick their own octave
        int want = a.song->events[a.cursor].midi;
        if (m == want + 12) { ImGui::SameLine(); rowText({1, 0.7f, 0.2f, 1}, whistle ? tr("(octave too high: blow softer)") : tr("(octave too high)")); }
        if (m == want - 12) { ImGui::SameLine(); rowText({1, 0.7f, 0.2f, 1}, whistle ? tr("(octave too low: blow harder)") : tr("(octave too low)")); }
      }
    } else {
      const ImVec4 orange(1, 0.7f, 0.2f, 1);
      if (a.silentFor > 2) rowText({1, 0.5f, 0.4f, 1}, tr("no sound from the mic: allow microphone access for this app/terminal in System Settings > Privacy & Security"));
      else if (a.noiseTake) ImGui::TextDisabled("%s", tr("measuring the room noise: stay quiet..."));
      else if (a.hints.hint() == MicHint::TooQuiet) rowText(orange, tr("too quiet: drag the marker left, or raise the input volume in your system's sound settings"));
      else if (a.hints.hint() == MicHint::NoNote) rowText(orange, trf("sound, but no note in the range of %s (other sounds? or check My instrument in Settings)", instName(myInstrument(a.set)).c_str()));
      else ImGui::TextDisabled("%s", tr("listening..."));
    }
  }
  int good = 0, total = 0;
  for (size_t i = 0; i < a.grades.size(); i++) { good += a.grades[i] == App::Good; total += a.grades[i] != App::None; }
  if (a.listen && a.mode == App::Wait && a.waitK >= (int)a.order.size()) { ImGui::SameLine(); ImGui::TextColored({0.3f, 0.9f, 0.4f, 1}, "%s", tr("Done! Well played.")); }
  else if (total) { ImGui::SameLine(); rowText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), trf("%d/%d right", good, total)); }
  if (!a.audio.error.empty()) ImGui::TextColored({1, 0.4f, 0.4f, 1}, "%s", a.audio.error.c_str());
}

// The side panel's sheet options (they were in the song list's column).
static void sheetOptions(App& a) {
  sectionLabel(tr("SHEET"));
  const bool noHints = !myInstrument(a.set).hints;  // only the whistle has hints so far
  ImGui::BeginDisabled(noHints);
  bool shown = a.set.hints && !noHints;  // off while disabled; a.set.hints keeps the choice for a whistle
  if (toggle(L("Instrument hints").c_str(), &shown) && !noHints) a.set.hints = shown;
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
    if (noHints) ImGui::SetTooltip(tr("No hints for the %s yet"), instName(myInstrument(a.set)).c_str());
    else ImGui::SetTooltip("%s", tr("Show fingering charts and fingerings for the notes"));
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::SliderFloat("###zoom", &a.set.zoom, 6, 16, tr("zoom %.0f"));
}

void practicePage(App& a) {
  if (!a.song) {
    pageTitle(tr("Practice"), tr("Pick a song to practise first."));
    if (primaryButton(L("Choose a song").c_str(), "book")) a.page = Screen::Songs;
    return;
  }
  Song& s = *a.song;
  ImGui::PushFont(font(Black), 28);
  ImGui::TextWrapped("%s", songText(s, s.title).c_str());
  ImGui::PopFont();
  ImGui::TextDisabled("%s  |  %s  |  %s", keyName(s.key).c_str(), s.meter.c_str(), tr(s.folder.empty() ? "Unsorted" : s.folder.c_str()));
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  float sideW = std::clamp(avail.x * 0.28f, 260.0f, 340.0f);
#ifdef __EMSCRIPTEN__
  const Original* original = a.originalOf.count(a.current) && a.showOriginal ? &a.originals[a.originalOf[a.current]] : nullptr;
  if (original) sideW = avail.x * 0.45f;  // the original image (#75) takes the side panel, wider to compare
#endif
  const float mainW = avail.x - sideW - 16;
  ImGui::BeginGroup();
  beginCard("transport", {mainW, 0});
  transportBar(a);
  endCard();
  ImGui::Dummy({0, 2});
  ImGui::BeginChild("score", {mainW, 0});  // the score draws its own paper
  drawScore(a, s);
  ImGui::EndChild();
  ImGui::EndGroup();
  ImGui::SameLine(0, 16);
  beginCard("side", {0, avail.y - 6});  // 6: room for the card's drop
  sheetOptions(a);
#ifdef __EMSCRIPTEN__
  if (a.originalOf.count(a.current)) {
    toggle(L("Show the original image").c_str(), &a.showOriginal);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("The image this song was read from, next to the sheet"));
  }
  ImGui::Separator();
  if (original) originalPanel(a, *original);
  else
#else
  ImGui::Separator();
#endif
    noteDetails(a);
  endCard();
}
