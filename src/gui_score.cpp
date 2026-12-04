// The score: staff notation of the open song with fingering charts, technique marks, lyrics and the pitch track, on a
// paper card with a header (bar, progress, time, how much of the sheet to show), grade colours and hold bars (#24).
#include "gui.hpp"
#include <algorithm>
#include <climits>
#include <cmath>

static ImU32 alpha(ImU32 c, float a) { return (c & ~IM_COL32_A_MASK) | (ImU32(a * 255) << IM_COL32_A_SHIFT); }

// Displayed note value: base length (192 whole .. 6 32nd) and dots. Tuplet notes show their written value.
struct Value { int base = 48, dots = 0; };
static Value valueOf(const Event& e) {
  int len = e.tuplet && e.tupletQ ? e.len * e.tuplet / e.tupletQ : e.len;
  for (int b = WHOLE; b >= WHOLE / 32; b /= 2) {
    if (len == b) return {b, 0};
    if (len * 2 == b * 3) return {b, 1};
    if (len * 4 == b * 7) return {b, 2};
  }
  for (int b = WHOLE; b >= WHOLE / 32; b /= 2) if (len >= b) return {b, 0};  // ponytail: odd lengths drawn as the next shorter value, split into ties if it matters
  return {WHOLE / 32, 0};
}
static int beamCount(int base) { return base == 24 ? 1 : base == 12 ? 2 : base == 6 ? 3 : 0; }

struct Slot {      // one event placed on the page
  int ev;
  int sys;
  float x, w;      // slot left and width
  float headX = 0, cx = 0, y = 0;  // note head left, head center x, head y
  int step = 0;
  Value v;
  bool up = true, beamed = false, bass = false;  // bass: on the bass staff of a grand staff
  float stemX = 0, stemEnd = 0;
};

static int beamGroupTicks(const std::string& m) {
  if (compoundMeter(m)) return WHOLE * 3 / 8;
  if (m == "4/4" || m == "C" || m == "2/2" || m == "C|") return WHOLE / 2;  // reels: groups of four eighths
  return WHOLE / 4;
}

// Right end of a volta bracket starting at slot k: the next repeat/double bar or ending, at most 2 bars, same system.
static float x1Of(const std::vector<Slot>& slots, int k, const Song& s) {
  int plain = 0;
  float end = slots[k].x + slots[k].w;
  for (int j = k + 1; j < (int)slots.size() && slots[j].sys == slots[k].sys; j++) {
    end = slots[j].x + slots[j].w;
    const Event& e = s.events[slots[j].ev];
    if (e.kind != Kind::Bar) continue;
    if (e.bar != "|" || !e.ending.empty() || ++plain == 2) return slots[j].x + slots[j].w / 2;
  }
  return end;
}

// drawScore's shared state: the song, the sizes it is drawn at, and the layout that the steps below fill in, in order.
struct Page {
  App& a;
  Song& s;
  const float sp = a.set.zoom;
  ImVec2 origin = ImGui::GetCursorScreenPos();
  float width = ImGui::GetContentRegionAvail().x;
  Score sc{ImGui::GetWindowDrawList(), sp, pal().ink};  // drawScore() draws under onPaper(): the light palette
  std::vector<Pos> pos = positions(s);
  std::vector<Accidental> acc = accidentals(s);
  const float headW = sp * 1.18f, accW = sp * 1.3f;
  const float margin = sp * 2;
  const Instrument inst = myInstrument(a.set);  // hints and range are for the instrument I play, not the song's (#90)
  const bool whistle = inst.hints && a.set.hints;  // fingering charts (whistle-only so far), and they can be hidden
  const float sysH = sp * (whistle ? 26 : 19);  // a system with only near notes on one staff
  const bool grand = grandStaff(s);
  const float bassDy = grand ? sp * 10 : 0;  // treble top line to bass top line
  const PitchTrack* trk = a.track && a.track->sync.size() >= 2 ? &*a.track : nullptr;
  const float stripH = trk ? sp * 5 : 0;  // pitch track strip at the bottom of each system
  const float lyS = sp * 1.6f;  // lyrics text size
  const bool showLyrics = a.set.lyrics;  // off: no lyrics drawn and no room kept for them
  const int absF = std::abs(s.key.fifths);
  const ImU32 ink = sc.ink;
  const float thin = std::max(1.0f, sp * 0.12f);
  int first = 0, last = INT_MAX;  // the systems shown (pickSystems): all of them, or 1 or 3 from the cursor's
  bool shown(int sys) const { return sys >= first && sys < last; }
  ImVec2 mouse = ImGui::GetIO().MousePos;
  bool hoverable = ImGui::IsWindowHovered();
  std::string hoverMark;  // the technique mark under the mouse (drawMarks), "" = none
  int hoverHold = -1;     // the note whose hold bar is under the mouse (drawHolds), -1 = none
  bool over(ImVec2 p0, ImVec2 p1) const { return hoverable && mouse.x >= p0.x && mouse.x < p1.x && mouse.y >= p0.y && mouse.y < p1.y; }

  std::vector<Slot> slots;                 // breakLines
  std::vector<std::pair<int, int>> lines;  // slot ranges per system
  std::vector<Room> room;                  // measureSystems
  std::vector<float> sysY{origin.y};  // system tops, then the end of the last one
  std::vector<std::vector<int>> beams;     // groupBeams
  float totalH = 0;                        // drawPaper

  float lyricW(const Event& e) const { return gText->CalcTextSizeA(lyS, FLT_MAX, 0, e.lyric.c_str()).x; }
  float slotW(const Event& e, int i) const {
    if (e.kind == Kind::Bar) return sp * (e.bar == "|" ? 1.4f : 2.4f);
    float w = sp * (1.7f + 1.7f * std::sqrt(e.len / 24.0f)) + (acc[i].shown ? accW : 0);
    if (showLyrics && !e.lyric.empty()) w = std::max(w, lyricW(e) + sp * (e.lyricHyphen ? 1.6f : 0.8f));  // room for the syllable (and its hyphen)
    return w;
  }
  float headerW(bool first) const { return sp * (4.0f + absF * 1.0f + (first ? 2.6f : 0)); }
  float sysHOf(int sys) const { return sysY[sys + 1] - sysY[sys]; }
  float staffTop(int sys) const { return sysY[sys] + sp * 8 + room[sys].above * sp / 2; }  // treble staff top line
  // below the lowest note: the fingering charts, then the note names, then the lyrics
  float chartTopOf(int sys) const { return staffTop(sys) + bassDy + sp * 7.5f + room[sys].below * sp / 2; }
  float lyricTop(int sys) const { return chartTopOf(sys) + sp * (whistle ? 10.0f : 2.6f); }
  float yOf(int sys, int step, bool bass) const { return staffTop(sys) + (bass ? bassDy - sp * 6 : 0) + sp * 4 - (step - 30) * sp / 2; }

  void breakLines();
  void measureSystems();
  void pickSystems();
  void placeNotes();
  void groupBeams();
  int drawPaper();  // returns the hovered note's event, or -1
  void drawStaves();
  void drawEvents();
  void drawBar(int k);
  void drawRest(int k);
  void drawNote(int k);
  void drawMarks(const Slot& sl, const Event& e, float top);
  void drawChart(const Slot& sl, const Event& e, const Fingering& f);
  void drawHolds();
  void drawLyrics();
  bool drawPitchTrack();  // returns whether the mouse is over a strip
  void drawBeams();
  void noteTooltip(int hovered);
  void markTooltip();
  void holdTooltip();
};

void Page::breakLines() {
  // ---- line breaking: measures end at bar events; justify full lines ----
  std::vector<std::vector<int>> measures(1);
  for (int i = 0; i < (int)s.events.size(); i++) {
    measures.back().push_back(i);
    if (s.events[i].kind == Kind::Bar) measures.emplace_back();
  }
  if (measures.back().empty()) measures.pop_back();
  {
    size_t m = 0;
    int sys = 0;
    while (m < measures.size()) {
      float avail = width - 2 * margin - headerW(sys == 0);
      float used = 0;
      size_t end = m;
      while (end < measures.size()) {
        float mw = 0;
        for (int i : measures[end]) mw += slotW(s.events[i], i);
        if (used + mw > avail && end > m) break;
        used += mw;
        end++;
      }
      float noteW = 0, fixedW = 0;
      for (size_t k = m; k < end; k++)
        for (int i : measures[k]) (s.events[i].kind == Kind::Bar ? fixedW : noteW) += slotW(s.events[i], i);
      float stretch = (end < measures.size() && noteW > 0) ? std::max(1.0f, (avail - fixedW) / noteW) : 1.0f;
      float x = origin.x + margin + headerW(sys == 0);
      int first = (int)slots.size();
      for (size_t k = m; k < end; k++)
        for (int i : measures[k]) {
          float w = slotW(s.events[i], i) * (s.events[i].kind == Kind::Bar ? 1.0f : stretch);
          slots.push_back({i, sys, x, w});
          x += w;
        }
      lines.push_back({first, (int)slots.size()});
      m = end;
      sys++;
    }
  }
}

void Page::measureSystems() {
  // each system grows above and below for its far notes (and by a bass staff on a grand staff)
  // and by a line of lyrics under the note names when it has any
  for (auto [f, t] : lines) {
    room.push_back(f < t ? systemRoom(s, slots[f].ev, slots[t - 1].ev + 1, whistle ? 4 : 6) : Room{});
    bool words = showLyrics && std::any_of(slots.begin() + f, slots.begin() + t, [&](const Slot& sl) { return !s.events[sl.ev].lyric.empty(); });
    sysY.push_back(sysY.back() + sysH + bassDy + (room.back().above + room.back().below) * sp / 2 + stripH + (words ? sp * 2.4f : 0));
  }
}

void Page::pickSystems() {
  // 1 line / 3 lines: the system holding the cursor (else the selected note, else the first) and the next ones, moved
  // up to the top; drawScore() clips the others away
  last = (int)lines.size();
  if (a.sheetView == 2 || lines.empty()) return;
  const int at = a.cursor >= 0 ? a.cursor : a.sel;
  for (auto& sl : slots) if (sl.ev == at) { first = sl.sys; break; }
  last = std::min(last, first + (a.sheetView == 0 ? 1 : 3));
  const float dy = sysY[first] - origin.y;
  for (auto& y : sysY) y -= dy;
}

void Page::placeNotes() {
  // ---- per-note geometry ----
  for (auto& sl : slots) {
    const Event& e = s.events[sl.ev];
    if (e.kind == Kind::Bar) continue;
    sl.v = valueOf(e);
    sl.headX = sl.x + (acc[sl.ev].shown ? accW : 0) + sp * 0.3f;
    sl.cx = sl.headX + headW / 2;
    if (e.kind == Kind::Note) {
      sl.step = spell(s.key, e.midi).step();
      sl.bass = onBassStaff(s, e.midi);
      sl.y = yOf(sl.sys, sl.step, sl.bass);
      sl.up = sl.step < (sl.bass ? 22 : 34);  // stems up below the middle line
      sl.stemX = sl.up ? sl.headX + headW - sp * 0.06f : sl.headX + sp * 0.06f;
      sl.stemEnd = sl.y + (sl.up ? -1 : 1) * sp * 3.5f;
    }
  }
}

void Page::groupBeams() {
  // ---- beam groups ----
  {
    int group = beamGroupTicks(s.meter);
    std::vector<int> cur;
    int curKey = -1;
    auto flush = [&] { if (cur.size() >= 2) beams.push_back(cur); cur.clear(); };
    for (int k = 0; k < (int)slots.size(); k++) {
      const Event& e = s.events[slots[k].ev];
      bool beamable = e.kind == Kind::Note && beamCount(slots[k].v.base) > 0;
      int key = pos[slots[k].ev].bar * 1000 + pos[slots[k].ev].tick / group;
      bool split = !cur.empty() && (slots[cur.back()].sys != slots[k].sys || slots[cur.back()].bass != slots[k].bass);  // no cross-staff beams
      if (!beamable || key != curKey || split) flush();
      if (beamable) { cur.push_back(k); curKey = key; }
    }
    flush();
    for (auto& g : beams) {
      int sum = 0;
      for (int k : g) sum += slots[k].step - (slots[k].bass ? 22 : 34);
      bool up = sum < 0;
      float end = up ? FLT_MAX : -FLT_MAX;
      for (int k : g) end = up ? std::min(end, slots[k].y - sp * 3.5f) : std::max(end, slots[k].y + sp * 3.5f);
      for (int k : g) {
        Slot& sl = slots[k];
        sl.up = up;
        sl.beamed = true;
        sl.stemX = up ? sl.headX + headW - sp * 0.06f : sl.headX + sp * 0.06f;
        sl.stemEnd = end;
      }
    }
  }
}

int Page::drawPaper() {
  // ---- hover, the selected note, the cursor's green column (the card's paper is drawScore's) ----
  totalH = sysY[last] - sysY[first] + sp * 2;
  int hovered = -1;
  const float r = sp * 0.8f;
  for (auto& sl : slots) {
    if (s.events[sl.ev].kind != Kind::Note || !shown(sl.sys)) continue;
    float top = sysY[sl.sys], h = sysHOf(sl.sys) - stripH;
    if (sl.ev == a.snapHover) a.snapMouse = {sl.x + sl.w / 2, top + h / 2};  // JOHN_SNAPSHOT_HOVER: main() moves the mouse here
    if (over({sl.x, top}, {sl.x + sl.w, top + h})) hovered = sl.ev;
    const ImVec2 c0{sl.x + 1, top + sp}, c1{sl.x + sl.w - 1, top + h - sp};
    if (sl.ev == a.cursor) {
      sc.dl->AddRectFilled(c0, c1, alpha(pal().go, 0.28f), r);
      sc.dl->AddRect(c0, c1, pal().go, r, ImDrawFlags_None, 2.0f);
    } else if (sl.ev == a.sel) {
      sc.dl->AddRectFilled(c0, c1, alpha(ink, 0.1f), r);
      sc.dl->AddRect(c0, c1, alpha(ink, 0.35f), r, ImDrawFlags_None, 1.0f);
    } else if (sl.ev == hovered) sc.dl->AddRectFilled(c0, c1, alpha(ink, 0.06f), r);
    if (sl.ev == a.cursor && a.sheetView == 2) {
      if (sl.sys != a.cursorSys) {  // whole song: keep the cursor's line in view, without fighting manual scrolling
        a.cursorSys = sl.sys;
        float contentY = top - (ImGui::GetWindowPos().y - ImGui::GetScrollY());
        if (contentY < ImGui::GetScrollY() || contentY + h > ImGui::GetScrollY() + ImGui::GetWindowHeight())
          ImGui::SetScrollY(std::max(0.0f, contentY - sp * 2));
      }
    }
  }
  if (hovered >= 0 && ImGui::IsMouseClicked(0)) {
    a.sel = hovered;
    snprintf(a.comment, sizeof a.comment, "%s", songText(s, s.events[hovered].comment).c_str());
  }
  return hovered;
}

void Page::drawStaves() {
  // ---- systems: staff, clef, key, time ----
  for (int sys = 0; sys < (int)lines.size(); sys++) {
    if (lines[sys].first == lines[sys].second) continue;
    const Slot& end = slots[lines[sys].second - 1];
    float x0 = origin.x + margin, x1 = end.x + end.w;
    if (grand) {  // brace (1 em = its height) and the line joining the staves
      float h = bassDy + sp * 4, size = h * gMusicScale, top = staffTop(sys);
      sc.dl->AddText(gMusic, size, ImVec2(x0 - sp * 1.5f, top + h - gMusic->GetFontBaked(size)->Ascent), ink, utf8(Brace).c_str());
      sc.line(x0, top, x0, top + h, thin, ink);
    }
    for (int st = 0; st < (grand ? 2 : 1); st++) {  // treble staff, then the bass staff of a grand staff
      const bool bass = st == 1;
      const float top = staffTop(sys) + (bass ? bassDy : 0);
      const int down = bass ? 14 : 0;  // bass clef: key signature two octaves lower
      for (int l = 0; l < 5; l++) sc.line(x0, top + l * sp, x1, top + l * sp, thin, ink);
      sc.glyph(bass ? FClef : GClef, x0 + sp * 0.5f, yOf(sys, bass ? 24 : 32, bass), ink);
      static const int SHARP_STEPS[7] = {38, 35, 39, 36, 33, 37, 34}, FLAT_STEPS[7] = {34, 37, 33, 36, 32, 35, 31};
      float kx = x0 + sp * 3.4f;
      for (int i = 0; i < absF; i++, kx += sp)
        sc.glyph(s.key.fifths > 0 ? Sharp : Flat, kx, yOf(sys, (s.key.fifths > 0 ? SHARP_STEPS[i] : FLAT_STEPS[i]) - down, bass), ink);
      if (sys == 0) {
        float tx = kx + sp * 0.4f;
        int n = 0, d = 0;
        if (s.meter == "C") sc.glyph(TimeCommon, tx, top + sp * 2, ink);
        else if (s.meter == "C|") sc.glyph(TimeCut, tx, top + sp * 2, ink);
        else if (sscanf(s.meter.c_str(), "%d/%d", &n, &d) == 2) {
          auto digits = [&](int v, float y) {
            std::string t = std::to_string(v);
            float w = 0;
            for (char c : t) w += sc.glyphW(TimeSig0 + (c - '0'));
            float x = tx + sp * 0.9f - w / 2;
            for (char c : t) { sc.glyph(TimeSig0 + (c - '0'), x, y, ink); x += sc.glyphW(TimeSig0 + (c - '0')); }
          };
          digits(n, top + sp);
          digits(d, top + sp * 3);
        }
      }
    }
  }
}

void Page::drawEvents() {
  for (int k = 0; k < (int)slots.size(); k++) {
    const Kind kind = s.events[slots[k].ev].kind;
    if (kind == Kind::Bar) drawBar(k);
    else if (kind == Kind::Rest) drawRest(k);
    else drawNote(k);
  }
}

void Page::drawBar(int k) {
  Slot& sl = slots[k];
  const Event& e = s.events[sl.ev];
  float top = staffTop(sl.sys), bottom = top + bassDy + sp * 4;  // bottom: lowest staff's bottom line
  float x = sl.x + sl.w / 2;
  auto dots = [&](float dx) {
    for (int st = 0; st < (grand ? 2 : 1); st++) {  // on each staff
      float t = top + st * bassDy;
      sc.dl->AddCircleFilled({x + dx, t + sp * 1.5f}, sp * 0.22f, ink);
      sc.dl->AddCircleFilled({x + dx, t + sp * 2.5f}, sp * 0.22f, ink);
    }
  };
  if (e.bar == "|") sc.line(x, top, x, bottom, thin, ink);
  else if (e.bar == "||") { sc.line(x - sp * 0.25f, top, x - sp * 0.25f, bottom, thin, ink); sc.line(x + sp * 0.25f, top, x + sp * 0.25f, bottom, thin, ink); }
  else if (e.bar == "|]") { sc.line(x - sp * 0.3f, top, x - sp * 0.3f, bottom, thin, ink); sc.line(x + sp * 0.2f, top, x + sp * 0.2f, bottom, sp * 0.5f, ink); }
  else if (e.bar == "|:") { sc.line(x - sp * 0.4f, top, x - sp * 0.4f, bottom, sp * 0.5f, ink); sc.line(x + sp * 0.1f, top, x + sp * 0.1f, bottom, thin, ink); dots(sp * 0.6f); }
  else if (e.bar == ":|") { dots(-sp * 0.6f); sc.line(x - sp * 0.1f, top, x - sp * 0.1f, bottom, thin, ink); sc.line(x + sp * 0.4f, top, x + sp * 0.4f, bottom, sp * 0.5f, ink); }
  else { dots(-sp * 0.8f); sc.line(x - sp * 0.2f, top, x - sp * 0.2f, bottom, thin, ink); sc.line(x + sp * 0.2f, top, x + sp * 0.2f, bottom, thin, ink); dots(sp * 0.8f); }
  if (!e.ending.empty()) {  // volta bracket up to the next structural bar
    int vk = k + 1 < (int)slots.size() && slots[k + 1].sys != sl.sys ? k + 1 : k;
    if (vk != k) x = slots[vk].x;
    float ex = x1Of(slots, vk, s);
    float by = sysY[slots[vk].sys] + sp * 1.2f;
    sc.line(x, by + sp * 1.5f, x, by, thin, ink);
    sc.line(x, by, ex, by, thin, ink);
    sc.text(e.ending + ".", x + sp * 1.0f, by + sp * 0.1f, sp * 1.5f, ink);
  }
}

void Page::drawRest(int k) {
  Slot& sl = slots[k];
  const Event& e = s.events[sl.ev];
  float top = staffTop(sl.sys);
  int b = sl.v.base;
  bool fullBar = e.len == meterTicks(s.meter);
  unsigned g = fullBar || b == WHOLE ? RestWhole : b == WHOLE / 2 ? RestHalf : RestQuarter + (b == 24 ? 1 : b == 12 ? 2 : b == 6 ? 3 : 0);
  float y = g == RestWhole ? top + sp : top + sp * 2;
  sc.glyph(g, sl.x + sp * 0.4f, y, ink);
  for (int d = 0; d < sl.v.dots && !fullBar; d++) sc.glyph(Dot, sl.x + sp * (2.0f + d * 0.6f), top + sp * 1.5f, ink);
}

void Page::drawNote(int k) {
  Slot& sl = slots[k];
  const Event& e = s.events[sl.ev];
  float top = staffTop(sl.sys);
  Fingering f = whistle ? finger(inst.key, e.midi) : Fingering{"", 0, inst.plays(e.midi)};
  App::Grade g = sl.ev < (int)a.grades.size() ? a.grades[sl.ev] : App::None;
  const ImU32 col = !f.ok || g == App::Miss ? pal().wrong : g == App::Good ? pal().inTune : g == App::Octave ? pal().octave : ink;
  float lx0 = sl.headX - sp * 0.45f, lx1 = sl.headX + headW + sp * 0.45f;
  const int b0 = sl.bass ? 18 : 30;  // bottom line of the note's staff
  for (int L = b0 - 2; L >= sl.step; L -= 2) sc.line(lx0, yOf(sl.sys, L, sl.bass), lx1, yOf(sl.sys, L, sl.bass), thin, ink);
  for (int L = b0 + 10; L <= sl.step; L += 2) sc.line(lx0, yOf(sl.sys, L, sl.bass), lx1, yOf(sl.sys, L, sl.bass), thin, ink);
  if (acc[sl.ev].shown)
    sc.glyph(acc[sl.ev].alter > 0 ? Sharp : acc[sl.ev].alter < 0 ? Flat : Natural, sl.headX - sp * 1.2f, sl.y, col);
  if (g == App::Miss) {  // a wrong note gets a square head, tilted like a notehead (filled, or open for half and whole)
    const float c = 0.94f, sn = -0.34f, hw = headW * 0.46f, hh = sp * 0.44f, cx = sl.headX + headW / 2;
    ImVec2 q[4];
    const float px[4] = {-hw, hw, hw, -hw}, py[4] = {-hh, -hh, hh, hh};
    for (int i = 0; i < 4; i++) q[i] = {cx + px[i] * c - py[i] * sn, sl.y + px[i] * sn + py[i] * c};
    if (sl.v.base >= WHOLE / 2) sc.dl->AddQuad(q[0], q[1], q[2], q[3], col, sp * 0.22f);
    else sc.dl->AddQuadFilled(q[0], q[1], q[2], q[3], col);
  } else sc.glyph(sl.v.base >= WHOLE ? HeadWhole : sl.v.base == WHOLE / 2 ? HeadHalf : HeadBlack, sl.headX, sl.y, col);
  if (sl.v.base < WHOLE) {
    sc.line(sl.stemX, sl.y, sl.stemX, sl.stemEnd, sp * 0.12f, col);
    int nb = beamCount(sl.v.base);
    if (nb && !sl.beamed) sc.glyph((sl.up ? Flag8Up : Flag8Down) + 2 * (nb - 1), sl.stemX - sp * 0.06f, sl.stemEnd, col);
  }
  float dotY = sl.step % 2 == 0 ? sl.y - sp / 2 : sl.y;
  for (int d = 0; d < sl.v.dots; d++) sc.glyph(Dot, sl.headX + headW + sp * (0.35f + d * 0.6f), dotY, col);
  if (e.tie) {  // arc to the next note (or to the end of the system)
    int nk = k + 1;
    while (nk < (int)slots.size() && s.events[slots[nk].ev].kind != Kind::Note) nk++;
    float xa = sl.headX + headW, xb = nk < (int)slots.size() && slots[nk].sys == sl.sys ? slots[nk].headX : slots[lines[sl.sys].second - 1].x + slots[lines[sl.sys].second - 1].w;
    float dir = sl.up ? 1.0f : -1.0f, ya = sl.y + dir * sp * 0.7f;
    sc.dl->AddBezierCubic({xa, ya}, {xa + (xb - xa) * 0.3f, ya + dir * sp}, {xb - (xb - xa) * 0.3f, ya + dir * sp}, {xb, ya}, ink, sp * 0.15f);
  }
  if (e.tupletStart) {
    float x0 = sl.cx, x1 = sl.cx, yTop = FLT_MAX;
    for (int j = k, n = 0; j < (int)slots.size() && n < e.tuplet; j++) {
      if (s.events[slots[j].ev].kind == Kind::Bar) continue;
      x1 = slots[j].cx;
      float t = s.events[slots[j].ev].kind == Kind::Note ? std::min(slots[j].y - sp, slots[j].up ? slots[j].stemEnd : slots[j].y) : top;
      yTop = std::min(yTop, t);
      n++;
    }
    sc.text(std::to_string(e.tuplet), (x0 + x1) / 2, std::min(yTop, top) - sp * 2.0f, sp * 1.5f, ink);
  }
  drawMarks(sl, e, top);
  drawChart(sl, e, f);
}

void Page::drawMarks(const Slot& sl, const Event& e, float top) {
  // techniques above the note, breath mark after it: the marks my instrument shows (#86), or all of them
  // Hovering one shows its name and what it means (markTooltip), on a raised patch like the mockup's
  float tTop = std::min({top - sp * 0.8f, sl.y - sp, sl.up ? sl.stemEnd : sl.y}) - sp * 0.4f;
  const ImU32 techCol = pal().soft;
  auto patch = [&](const std::string& t, ImVec2 p0, ImVec2 p1) {
    if (!shown(sl.sys) || !over(p0, p1)) return;
    hoverMark = t;
    sc.dl->AddRectFilled(p0, p1, pal().raised, sp * 0.4f);
  };
  for (auto& t : a.set.allMarks ? e.techniques : marks(e.techniques, inst).shown) {
    if (t == "breath") {
      const float bx = sl.x + sl.w - sp * 0.6f, by = top - sp * 0.5f;
      patch(t, {bx - sp * 0.3f, by - sp * 1.4f}, {bx + sp * 1.0f, by + sp * 0.3f});
      sc.glyph(BreathComma, bx, by, techCol);
      continue;
    }
    auto it = std::find_if(a.techs.begin(), a.techs.end(), [&](auto& x) { return x.id == t; });
    std::string sym = it != a.techs.end() ? it->symbol : t;
    tTop -= sp * 2.1f;
    const float tw = gText->CalcTextSizeA(sp * 2.2f, FLT_MAX, 0, sym.c_str()).x / 2 + sp * 0.4f;
    patch(t, {sl.cx - tw, tTop + sp * 0.1f}, {sl.cx + tw, tTop + sp * 2.1f});
    sc.text(sym, sl.cx, tTop, sp * 2.2f, techCol);
  }
}

void Page::drawChart(const Slot& sl, const Event& e, const Fingering& f) {
  // fingering chart: six holes, top hand first
  float chartTop = chartTopOf(sl.sys), r = sp * 0.42f;
  if (whistle && f.ok) {
    for (int h = 0; h < 6; h++) {
      ImVec2 c{sl.cx, chartTop + sp * (0.5f + h * 1.05f + (h >= 3 ? 0.5f : 0))};
      if (f.holes[h] == 'X') sc.dl->AddCircleFilled(c, r, ink);
      else if (f.holes[h] == 'H') {
        sc.dl->PathArcTo(c, r, 1.5707963f, 4.712389f);
        sc.dl->PathFillConvex(ink);
      }
      sc.dl->AddCircle(c, r, ink, 0, std::max(1.0f, sp * 0.1f));
    }
    if (f.octave) sc.text(std::string(f.octave, '+'), sl.cx, chartTop + sp * 6.9f, sp * 1.6f, ink);
  } else if (whistle) sc.text("?", sl.cx, chartTop + sp * 2, sp * 2, pal().wrong);
  std::string nm = noteName(spell(s.key, e.midi));
  nm.pop_back();
  sc.text(nm, sl.cx, chartTop + sp * (whistle ? 8.4f : 1.0f), sp * 1.4f, pal().muted);
}

void Page::drawHolds() {
  // ---- hold bars (wait for me): under each note held, a track and how much of it was held, up to 125% ----
  // green within ±15% (HOLD_TOLERANCE), orange otherwise, go-green while it is being held
  const float h = std::max(4.0f, sp * 0.55f);
  for (auto& sl : slots) {
    if (sl.ev >= (int)a.holds.size() || !a.holds[sl.ev] || a.holds[sl.ev]->ratio <= 0) continue;
    const HoldResult& hr = *a.holds[sl.ev];
    const bool live = a.listen && a.mode == App::Wait && sl.ev == a.cursor;
    const float tw = std::max(headW * 1.6f, std::min(sl.w - sp * 0.6f, sp * 3.2f));
    const ImVec2 t0{sl.cx - tw / 2, chartTopOf(sl.sys) - sp * 0.4f - h}, t1{t0.x + tw, t0.y + h};
    if (shown(sl.sys) && over({t0.x - sp * 0.3f, t0.y - sp * 0.4f}, {t1.x + sp * 0.3f, t1.y + sp * 0.4f})) {
      hoverHold = sl.ev;
      sc.dl->AddRectFilled({t0.x - sp * 0.3f, t0.y - sp * 0.3f}, {t1.x + sp * 0.3f, t1.y + sp * 0.3f}, pal().raised, sp * 0.3f);
    }
    const ImU32 fill = live ? pal().go : hr.verdict == Hold::Good ? pal().inTune : pal().octave;
    sc.dl->AddRectFilled(t0, {t0.x + tw * (float)std::min(hr.ratio, 1.25), t1.y}, fill, h / 2);
    sc.dl->AddRect(t0, t1, alpha(ink, 0.35f), h / 2, ImDrawFlags_None, std::max(1.0f, sp * 0.15f));
  }
}

void Page::drawLyrics() {
  // ---- lyrics: a hyphen before the next syllable of a word, a line under the notes that hold a syllable ----
  // The syllable being sung (#87) is highlighted: the play-along cursor's, or the one its note holds over (held or tied).
  auto holds = [&](int i) {
    const Event& h = s.events[i];
    return h.kind == Kind::Bar || (h.kind == Kind::Note && h.lyric.empty() && (h.lyricHeld || tiedFrom(s, i)));
  };
  int sung = a.cursor < (int)s.events.size() ? a.cursor : -1;
  while (sung > 0 && holds(sung)) sung--;
  for (int k = 0; showLyrics && k < (int)slots.size(); k++) {
    const Slot& sl = slots[k];
    const Event& e = s.events[sl.ev];
    if (e.kind != Kind::Note || e.lyric.empty()) continue;
    const float y = lyricTop(sl.sys), x0 = sl.cx + lyricW(e) / 2;
    if (sl.ev == sung) sc.dl->AddRectFilled({sl.cx - lyricW(e) / 2 - sp * 0.4f, y - sp * 0.1f}, {x0 + sp * 0.4f, y + lyS * 1.1f}, alpha(pal().go, 0.5f), sp * 0.3f);
    sc.text(e.lyric, sl.cx, y, lyS, ink);
    if (e.lyricHyphen) {  // centred between this syllable and the next one, or after it at the end of the line
      int nk = k + 1;
      while (nk < (int)slots.size() && slots[nk].sys == sl.sys && s.events[slots[nk].ev].lyric.empty()) nk++;
      bool here = nk < (int)slots.size() && slots[nk].sys == sl.sys;
      float x1 = here ? slots[nk].cx - lyricW(s.events[slots[nk].ev]) / 2 : x0 + sp * 1.2f;
      sc.text("-", (x0 + x1) / 2, y, lyS, ink);
      continue;
    }
    float end = 0;  // right edge of the last note holding the syllable (tied notes pass it on)
    for (int j = k + 1; j < (int)slots.size() && slots[j].sys == sl.sys; j++) {
      const Event& h = s.events[slots[j].ev];
      if (h.kind == Kind::Bar) continue;
      if (h.kind != Kind::Note || !(h.lyricHeld || tiedFrom(s, slots[j].ev))) break;
      if (h.lyricHeld) end = slots[j].headX + headW;
    }
    if (end > x0) sc.line(x0 + sp * 0.2f, y + lyS * 0.85f, end, y + lyS * 0.85f, thin, ink);
  }
}

bool Page::drawPitchTrack() {
  // ---- pitch track (Import audio): the recording's melody under each line, placed through its beat times ----
  bool stripHovered = false;
  if (trk) {
    std::vector<int> at(s.events.size() + 1, 0);  // tick each event starts at, counted like PitchTrack::sync
    for (size_t i = 0; i < s.events.size(); i++) at[i + 1] = at[i] + (s.events[i].kind == Kind::Bar ? 0 : s.events[i].len);
    int lo = 127, hi = 0;
    for (auto& p : trk->points) if (p.midi) lo = std::min(lo, p.midi), hi = std::max(hi, p.midi);
    if (hi - lo < 12) { lo = (lo + hi) / 2 - 6; hi = lo + 12; }
    auto stripTop = [&](int sys) { return sysY[sys + 1] - stripH; };
    for (int sys = 0; sys < (int)lines.size(); sys++) {
      if (lines[sys].first == lines[sys].second) continue;
      const Slot& end = slots[lines[sys].second - 1];
      ImVec2 p0{origin.x + margin, stripTop(sys)}, p1{end.x + end.w, sysY[sys + 1] - sp};
      sc.dl->AddRectFilled(p0, p1, alpha(ink, 0.05f), 2);
      stripHovered |= shown(sys) && over(p0, p1);
    }
    size_t k = 0;  // slot of the event under the current point
    float px = 0, py = 0, pconf = 0;
    int psys = -1;  // line of the previous point, -1 = it had no pitch
    for (auto& p : trk->points) {
      double tick = trackTick(*trk, p.time);
      while (k < slots.size() && (s.events[slots[k].ev].kind == Kind::Bar || at[slots[k].ev + 1] <= tick)) k++;
      if (k == slots.size()) break;
      const Slot& sl = slots[k];
      if (tick < at[sl.ev]) continue;  // before the first note
      size_t j = k + 1;  // from this note's head to the next note's or rest's, or to the line's end
      while (j < slots.size() && slots[j].sys == sl.sys && s.events[slots[j].ev].kind == Kind::Bar) j++;
      const Slot& end = slots[lines[sl.sys].second - 1];
      float xb = j < slots.size() && slots[j].sys == sl.sys ? slots[j].cx : end.x + end.w;
      float x = sl.cx + (float)((tick - at[sl.ev]) / std::max(1, at[sl.ev + 1] - at[sl.ev])) * (xb - sl.cx);
      if (psys == sl.sys) sc.line(px, py, x, py, sp * 0.35f, alpha(pal().goSoft, pconf >= 0.35f ? 1 : 0.25f));  // faint: unclear
      psys = p.midi ? sl.sys : -1;
      px = x;
      py = stripTop(sl.sys) + (stripH - sp) * (1 - (float)(p.midi - lo) / (hi - lo));
      pconf = p.conf;
    }
  }
  return stripHovered;
}

void Page::drawBeams() {
  // ---- beams ----
  for (auto& g : beams) {
    const Slot& f0 = slots[g.front()];
    float th = sp * 0.5f, gap = sp * 0.75f, dir = f0.up ? 1.0f : -1.0f;
    for (int level = 0; level < 3; level++) {
      float y = f0.stemEnd + dir * level * gap;
      for (size_t i = 0; i < g.size(); i++) {
        const Slot& sl = slots[g[i]];
        if (beamCount(sl.v.base) <= level) continue;
        bool nextToo = i + 1 < g.size() && beamCount(slots[g[i + 1]].v.base) > level;
        bool prevToo = i > 0 && beamCount(slots[g[i - 1]].v.base) > level;
        float xa = sl.stemX - sp * 0.06f, xb;
        if (nextToo) xb = slots[g[i + 1]].stemX + sp * 0.06f;
        else if (prevToo) continue;
        else xb = i + 1 < g.size() ? xa + sp * 1.1f : xa - sp * 1.1f;  // stub
        ImVec2 p0{std::min(xa, xb), std::min(y, y + dir * th)}, p1{std::max(xa, xb), std::max(y, y + dir * th)};
        sc.dl->AddRectFilled(p0, p1, ink);
      }
    }
  }
}

void Page::noteTooltip(int hovered) {
  const Event& e = s.events[hovered];
  ImGui::BeginTooltip();
  ImGui::Text("%s  %s", noteName(spell(s.key, e.midi)).c_str(), durationName(e).c_str());
  if (whistle) ImGui::Text(tr("fingering: %s"), fingeringText(finger(inst.key, e.midi)).c_str());
  else if (!inst.plays(e.midi)) ImGui::TextColored({1, 0.4f, 0.4f, 1}, tr("out of range for the %s"), instName(inst).c_str());
  auto techName = [&](const std::string& t) {
    auto it = std::find_if(a.techs.begin(), a.techs.end(), [&](auto& x) { return x.id == t; });
    return it != a.techs.end() ? it->name : t;
  };
  if (a.set.allMarks) for (auto& t : e.techniques) ImGui::BulletText("%s", techName(t).c_str());
  else {  // what the sheet shows, then the marks hidden on my instrument, so the comment about them still reads
    const Marks m = marks(e.techniques, inst);
    auto lists = [&](const std::string& x) { return std::count(inst.techniques.begin(), inst.techniques.end(), x) > 0; };
    for (auto& t : m.shown) {
      if (t == "breath" && !lists(t)) { ImGui::BulletText("%s", tr("Phrase end (lift)")); continue; }  // as in the legend
      auto from = std::find_if(e.techniques.begin(), e.techniques.end(), [&](auto& x) { return !lists(x) && inst.instead.count(x) && inst.instead.at(x) == t; });
      bool mapped = !std::count(e.techniques.begin(), e.techniques.end(), t) && from != e.techniques.end();
      ImGui::BulletText("%s", mapped ? trf("%s (instead of %s)", techName(t).c_str(), techName(*from).c_str()).c_str() : techName(t).c_str());
    }
    for (auto& t : m.hidden) ImGui::TextDisabled(tr("hidden: %s"), techName(t).c_str());
  }
  if (!e.comment.empty()) {
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 25);
    ImGui::TextWrapped("%s", songText(s, e.comment).c_str());
    ImGui::PopTextWrapPos();
  }
  ImGui::EndTooltip();
}

// A tip in the mockup's style: a bold title over a short wrapped text.
static void tip(const std::string& title, const std::string& text) {
  ImGui::BeginTooltip();
  ImGui::PushFont(font(Black), 15);
  ImGui::TextUnformatted(title.c_str());
  ImGui::PopFont();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 260);
  ImGui::TextWrapped("%s", text.c_str());
  ImGui::PopTextWrapPos();
  ImGui::EndTooltip();
}

void Page::markTooltip() {
  // the mark's name and the first sentence of its description (the catalog's text, already translated)
  const bool lift = hoverMark == "breath" && !std::count(inst.techniques.begin(), inst.techniques.end(), hoverMark);
  auto it = std::find_if(a.techs.begin(), a.techs.end(), [&](auto& x) { return x.id == hoverMark; });
  std::string name = it != a.techs.end() ? it->name : hoverMark, text = it != a.techs.end() ? it->description : "";
  if (lift) name = tr("Phrase end (lift)"), text = tr("End of a phrase: lift off for a moment after this note before going on.");
  if (size_t dot = text.find(". "); dot != std::string::npos) text.resize(dot + 1);
  tip(name, text);
}

void Page::holdTooltip() {
  // "Good length / Held 1 of 1½ beats"; while it is being held, how far it has got
  const HoldResult& h = *a.holds[hoverHold];
  const double want = h.beats / h.ratio;
  const std::string of = trf(want <= 1 ? "%s beat" : "%s beats", beatCount(want).c_str());
  if (a.listen && a.mode == App::Wait && hoverHold == a.cursor)
    tip(tr("Holding now"), trf("Keep it going: %s of %s so far.", beatCount(h.beats).c_str(), of.c_str()));
  else
    tip(tr(h.verdict == Hold::Good ? "Good length" : h.verdict == Hold::Short ? "A bit short" : "A bit long"),
        trf("Held %s of %s.", beatCount(h.beats).c_str(), of.c_str()));
}

static std::string clockText(double seconds) {
  const int t = (int)std::lround(std::max(0.0, seconds));
  char b[16];
  snprintf(b, sizeof b, "%d:%02d", t / 60, t % 60);
  return b;
}

// The card's header row: "Bar X of N", the cursor's place in the song, elapsed / total time at the current tempo, and
// how much of the sheet to show (a.sheetView). On a narrow card the switch goes on a row of its own.
static void scoreHeader(App& a, const Song& s, float w) {
  const std::vector<Pos> pos = positions(s);
  const std::vector<int> order = playOrder(s);
  int at = a.cursor >= 0 ? a.cursor : a.sel, bars = 1;
  for (size_t i = 0; i < s.events.size(); i++) if (s.events[i].kind != Kind::Bar) bars = std::max(bars, pos[i].bar);
  if (at < 0 || at >= (int)s.events.size()) at = order.empty() ? -1 : order[0];
  const double secPerTick = 60.0 / std::max(1.0f, a.bpm) * 4 / WHOLE;  // bpm counts quarter notes
  double total = 0, elapsed = 0;
  int k = a.listen && a.mode == App::Wait ? a.waitK : -1;  // the cursor's place in the play order
  for (int i = 0; i < (int)order.size(); i++) {
    if (k < 0 && order[i] == at) k = i;
    if (i == k) elapsed = total;
    total += s.events[order[i]].len * secPerTick;
  }
  if (k >= (int)order.size()) elapsed = total;  // wait for me, finished
  if (a.audio.playing()) elapsed = a.audio.playTime() - a.audio.performance().countIn;
  elapsed = std::clamp(elapsed, 0.0, total);

  ImFont* f = font(ExtraBold);
  const float fs = 14;
  const std::string barText = trf("Bar %d of %d", at < 0 ? 1 : std::max(1, pos[at].bar), bars);
  const std::string timeText = clockText(elapsed) + " / " + clockText(total);
  const float bw = f->CalcTextSizeA(fs, FLT_MAX, 0, barText.c_str()).x, tw = f->CalcTextSizeA(fs, FLT_MAX, 0, timeText.c_str()).x;
  ImGuiStorage* st = ImGui::GetStateStorage();
  const ImGuiID segKey = ImGui::GetID("sheet view width");
  const float segW = st->GetFloat(segKey, 300);  // the switch's width last frame
  const bool wrap = w - bw - tw - segW - 40 < 60;
  const float h = wrap ? 28 : 44;  // the text row: as tall as the switch beside it, or lower above it (narrow windows)
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float cy = o.y + h / 2, right = wrap ? o.x + w : o.x + w - segW - 16;
  dl->AddText(f, fs, {o.x, cy - fs * 0.6f}, pal().muted, barText.c_str());
  dl->AddText(f, fs, {right - tw, cy - fs * 0.6f}, pal().muted, timeText.c_str());
  const float x0 = o.x + bw + 12, x1 = right - tw - 12;
  if (x1 > x0) {
    dl->AddRectFilled({x0, cy - 3}, {x1, cy + 3}, pal().raised, 3);
    if (total > 0 && elapsed > 0) dl->AddRectFilled({x0, cy - 3}, {x0 + (x1 - x0) * float(elapsed / total), cy + 3}, pal().go, 3);
  }
  const ImVec2 so = wrap ? ImVec2(o.x, o.y + h + 4) : ImVec2(o.x + w - segW, o.y);
  ImGui::SetCursorScreenPos(so);
  segmented("sheet view", a.sheetView, {tr("1 line"), tr("3 lines"), tr("Whole song")});
  st->SetFloat(segKey, ImGui::GetItemRectMax().x + 4 - so.x);  // the last item is the last option; 4: the padding after it
  ImGui::SetCursorScreenPos({o.x, o.y + (wrap ? h + 4 + 44 : h) + 8});
}

// The score on a paper card (both themes): the header row, then one line, three lines or the whole song. Fills the
// width it is given; the whole song also fills the height and scrolls inside the card (the cursor's line kept in view),
// the other views are as tall as their lines. Everything on the paper uses the light palette (onPaper()).
void drawScore(App& a, Song& s) {
  if (!gMusic) { ImGui::TextColored({1, 0.4f, 0.4f, 1}, "%s", tr("Music font missing (Bravura.otf). Re-run cmake to download it.")); return; }
  const ImU32 shadow = pal().cardShadow;
  onPaper(true);
  const float padX = 12, padTop = 14, padBottom = 12, drop = 6;
  const ImVec2 o = ImGui::GetCursorScreenPos(), avail = ImGui::GetContentRegionAvail();
  const float innerW = avail.x - 2 * padX;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->ChannelsSplit(2);  // the paper (channel 0) goes under what is drawn on it, once its height is known
  dl->ChannelsSetCurrent(1);
  ImGui::SetCursorScreenPos({o.x + padX, o.y + padTop});
  scoreHeader(a, s, innerW);
  const bool whole = a.sheetView == 2;
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, alpha(pal().ink, 0.2f));  // a light scrollbar on the paper
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, alpha(pal().ink, 0.35f));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, alpha(pal().ink, 0.5f));
  if (whole) ImGui::BeginChild("sheet", {innerW, std::max(100.0f, o.y + avail.y - drop - padBottom - ImGui::GetCursorScreenPos().y)});

  Page p{a, s};
  p.width = std::min(p.width, innerW);
  p.breakLines();
  p.measureSystems();
  p.pickSystems();
  p.placeNotes();
  p.groupBeams();
  if (!whole) ImGui::PushClipRect({o.x, p.sysY[p.first]}, {o.x + avail.x, p.sysY[p.last]}, true);  // the other lines
  const int hovered = p.drawPaper();
  p.drawStaves();
  p.drawEvents();
  p.drawHolds();
  p.drawLyrics();
  const bool stripHovered = p.drawPitchTrack();
  p.drawBeams();
  if (!whole) ImGui::PopClipRect();
  ImGui::Dummy({p.width, p.totalH});
  if (whole && !s.words.empty()) {  // ABC W: lines, printed after the tune
    ImGui::PushStyleColor(ImGuiCol_Text, pal().ink);
    ImGui::TextWrapped("%s", s.words.c_str());
    ImGui::PopStyleColor();
  }
  if (whole) ImGui::EndChild();
  ImGui::PopStyleColor(3);

  const ImVec2 b{o.x + avail.x, ImGui::GetItemRectMax().y + padBottom};
  dl->ChannelsSetCurrent(0);
  dl->AddRectFilled({o.x, o.y + drop}, {b.x, b.y + drop}, shadow, ui::radiusCard);
  dl->AddRectFilled(o, b, pal().paper, ui::radiusCard);
  dl->ChannelsMerge();
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy({avail.x, b.y + drop - o.y});
  onPaper(false);

  if (stripHovered) ImGui::SetTooltip("%s", tr("Pitch heard in the recording (faint where it is unclear)"));
  if (!p.hoverMark.empty()) p.markTooltip();
  else if (p.hoverHold >= 0) p.holdTooltip();
  else if (hovered >= 0) p.noteTooltip(hovered);
}
