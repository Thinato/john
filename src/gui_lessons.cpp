// The Lessons page: the course (lessons/units.json) as units with a path of round nodes, and the selected lesson's
// panel. Home shows the next lesson too, so the course helpers (lessonCourse, drawStars...) are shared with it.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>

const std::vector<LessonUnit>& lessonCourse(App& a) {
  static std::vector<LessonUnit> units;
  static std::string key = "?";
  const std::string k = a.set.language + std::to_string(a.ids.size());  // titles are translated; songs come and go
  if (k != key) {
    key = k;
    units = lessonUnits();
    for (auto& u : units) std::erase_if(u.lessons, [&](const LessonInfo& l) { return !a.meta.count(l.id); });
    std::erase_if(units, [](const LessonUnit& u) { return u.lessons.empty(); });
  }
  return units;
}

std::vector<const LessonInfo*> lessonList(App& a) {
  std::vector<const LessonInfo*> v;
  for (auto& u : lessonCourse(a))
    for (auto& l : u.lessons) v.push_back(&l);
  return v;
}

int lessonStarsOf(App& a, const std::string& id) { return lessonStars(songProgress(a.progress, id, a.set.instrument).best); }

std::string lessonName(std::string t) {  // the node already says "lesson 5"
  if (size_t c = t.find(": "); c != std::string::npos && c < 16 && c > 0 && isdigit((unsigned char)t[c - 1])) t.erase(0, c + 2);
  return t;
}

// Filled stars (Lucide's is an outline): ten triangles round the centre, `got` gold and the rest dim, centred on c.
void drawStars(ImDrawList* dl, ImVec2 c, float size, int got, int of) {
  const Palette& p = pal();
  const float r = size / 2, pitch = size + 2;
  for (int i = 0; i < of; i++) {
    const ImVec2 m = {c.x + (i - (of - 1) / 2.0f) * pitch, c.y + r * 0.06f};
    ImVec2 tip[5], dent[5];
    for (int k = 0; k < 5; k++) {
      const float t = -IM_PI / 2 + k * 2 * IM_PI / 5;
      tip[k] = m + ImVec2(cosf(t), sinf(t)) * r;
      dent[k] = m + ImVec2(cosf(t + IM_PI / 5), sinf(t + IM_PI / 5)) * r * 0.45f;
    }
    for (int k = 0; k < 5; k++) {
      dl->AddTriangleFilled(m, tip[k], dent[k], i < got ? p.gold : p.line);
      dl->AddTriangleFilled(m, dent[k], tip[(k + 1) % 5], i < got ? p.gold : p.line);
    }
  }
}


static void text(ImDrawList* dl, Weight w, float size, ImVec2 at, ImU32 c, const std::string& s, float wrap = 0) {
  dl->AddText(font(w), size, at, c, s.c_str(), nullptr, wrap);
}

// The song behind a lesson (for its notes text, key and tempo): the open one, else loaded again when its file changes.
static const Song* lessonSong(App& a, const std::string& id) {
  if (a.song && a.current == id) return &*a.song;
  static std::string cachedId;
  static fs::file_time_type cachedAt{};
  static std::optional<Song> cached;
  std::error_code ec;
  const auto at = fs::last_write_time(songPath(id), ec);
  if (id != cachedId || at != cachedAt) cachedId = id, cachedAt = at, cached = loadSong(id);
  return cached ? &*cached : nullptr;
}

// A rounded label, wrapped to the width that is left.
static void pill(const std::string& s, ImU32 bg, ImU32 fg) {
  const float wrap = ImGui::GetContentRegionAvail().x - 24;
  const ImVec2 ts = font(Black)->CalcTextSizeA(13, FLT_MAX, wrap, s.c_str()), size = {ts.x + 24, ts.y + 12}, o = ImGui::GetCursorScreenPos();
  ImGui::Dummy(size);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, o + size, bg, std::min(size.y / 2, 14.0f));
  text(dl, Black, 13, o + ImVec2(12, 6), fg, s, wrap);
}

// One tin whistle fingering chart: six holes on a paper tile, top hand first (X covered, H half, O open).
static const float CHART_W = 32, CHART_H = 90;
static void drawChart(ImDrawList* dl, ImVec2 o, const Fingering& f) {
  const Palette& p = pal();
  dl->AddRectFilled(o, o + ImVec2(CHART_W, CHART_H), p.paper, 10);
  for (int h = 0; h < 6; h++) {
    const ImVec2 c = {o.x + CHART_W / 2, o.y + 12 + h * 12 + (h >= 3 ? 5 : 0)};
    if (f.holes[h] == 'X') dl->AddCircleFilled(c, 5, p.ink);
    else if (f.holes[h] == 'H') dl->PathArcTo(c, 5, IM_PI / 2, IM_PI * 3 / 2), dl->PathFillConvex(p.ink);
    dl->AddCircle(c, 5, p.ink, 0, 1.5f);
  }
}

// ---------------- the path of one unit ----------------
static const float PITCH = 120, DISC = 64, NODE_H = 164;

static void node(App& a, const LessonInfo& l, int n, bool next, bool picked, std::string& sel, ImVec2 o) {
  const Palette& p = pal();
  const int stars = lessonStarsOf(a, l.id);
  const bool done = stars > 0;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float cx = o.x + PITCH / 2;
  const ImVec2 c = {cx, o.y + 22 + 6 + DISC / 2};
  ImGui::SetCursorScreenPos(o);
  ImGui::PushID(l.id.c_str());
  // The picked lesson's disc shows play and starts it; another one is picked first, so its panel can be read
  if (ImGui::InvisibleButton("node", {PITCH, NODE_H}, ImGuiButtonFlags_EnableNav)) picked ? practice(a, l.id) : void(sel = l.id);
  const bool hot = ImGui::IsItemHovered();
  if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand), ImGui::SetTooltip("%s", tr(picked ? "Start lesson" : "Show this lesson"));
  ImGui::PopID();
  if (next) {  // "UP NEXT" tag
    const std::string t = tr("UP NEXT");
    const ImVec2 ts = font(Black)->CalcTextSizeA(11, FLT_MAX, 0, t.c_str());
    dl->AddRectFilled({cx - ts.x / 2 - 10, o.y}, {cx + ts.x / 2 + 10, o.y + 22}, p.text, 11);
    text(dl, Black, 11, {cx - ts.x / 2, o.y + 11 - ts.y / 2}, p.ground, t);
  }
  const bool lit = done || next;
  dl->AddCircleFilled(c + ImVec2(0, 5), DISC / 2, lit ? p.goShadow : p.raisedShadow);
  dl->AddCircleFilled(c, DISC / 2, lit ? p.go : hot ? mix(p.raised, p.text, 0.1f) : p.raised);
  if (next && !done) dl->AddCircle(c, DISC / 2 - 3, p.goSoft, 0, 3);
  if (picked) drawIcon(dl, "play", c, 28, lit ? p.goInk : p.text);
  else if (done) drawIcon(dl, "check", c, 28, p.goInk);
  else {  // up next but not picked: its number, on green
    const std::string num = std::to_string(n);
    const ImVec2 ts = font(Black)->CalcTextSizeA(22, FLT_MAX, 0, num.c_str());
    text(dl, Black, 22, c - ts / 2, lit ? p.goInk : p.muted, num);
  }
  if (picked) dl->AddCircle(c, DISC / 2 + 6, p.text, 0, 3);
  const std::string name = lessonName(l.title);
  const ImVec2 ts = font(ExtraBold)->CalcTextSizeA(14, FLT_MAX, PITCH - 8, name.c_str());
  const float ty = o.y + 22 + 6 + DISC + 14;
  dl->PushClipRect({o.x, ty}, {o.x + PITCH, ty + 36}, true);
  text(dl, ExtraBold, 14, {cx - ts.x / 2, ty}, lit || picked ? p.text : p.soft, name, PITCH - 8);
  dl->PopClipRect();
  drawStars(dl, {cx, o.y + NODE_H - 10}, 14, stars);
}

static void unitCard(App& a, const LessonUnit& u, int unitN, int firstN, int next, std::string& sel) {
  const Palette& p = pal();
  const int count = (int)u.lessons.size();
  int earned = 0;
  for (auto& l : u.lessons) earned += lessonStarsOf(a, l.id);
  const bool allDone = earned > 0 && std::all_of(u.lessons.begin(), u.lessons.end(), [&](auto& l) { return lessonStarsOf(a, l.id) > 0; });
  beginCard(("unit" + std::to_string(unitN)).c_str(), {ImGui::GetContentRegionAvail().x, 0});
  const float inner = ImGui::GetContentRegionAvail().x, head = 210;
  const bool side = inner >= head + 24 + count * PITCH;
  ImGui::BeginGroup();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (side ? head : inner));
  ImGui::PushFont(font(ExtraBold), 12);
  ImGui::PushStyleColor(ImGuiCol_Text, allDone ? p.goSoft : p.muted);
  ImGui::TextUnformatted(trf("UNIT %d · %d OF %d STARS", unitN, earned, count * 3).c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::PushFont(font(Black), 19);
  ImGui::TextWrapped("%s", u.title.c_str());
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", u.blurb.c_str());
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  ImGui::EndGroup();
  if (side) ImGui::SameLine(0, 24);
  else ImGui::Dummy({0, 8});
  const float room = side ? inner - head - 24 : inner;
  const int perRow = std::max(1, std::min(count, (int)(room / PITCH))), rows = (count + perRow - 1) / perRow;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  auto at = [&](int k) { return o + ImVec2((k % perRow) * PITCH, (k / perRow) * NODE_H); };
  for (int k = 0; k + 1 < count; k++) {  // the line joining the discs, behind them
    if ((k + 1) % perRow == 0) continue;
    const bool both = lessonStarsOf(a, u.lessons[k].id) > 0 && lessonStarsOf(a, u.lessons[k + 1].id) > 0;
    const float y = at(k).y + 22 + 6 + DISC / 2;
    dl->AddLine({at(k).x + PITCH / 2, y}, {at(k + 1).x + PITCH / 2, y}, both ? p.goShadow : p.line, 6);
  }
  for (int k = 0; k < count; k++) {
    const auto& l = u.lessons[k];
    node(a, l, firstN + k, firstN + k == next, l.id == sel, sel, at(k));
  }
  ImGui::SetCursorScreenPos(o);  // the nodes took their own places: now the space they fill
  ImGui::Dummy({perRow * PITCH, rows * NODE_H});
  endCard();
  ImGui::Dummy({0, 6});
}

// ---------------- the selected lesson ----------------
static void lessonPanel(App& a, const LessonInfo& l, int n, int unitN, bool next, bool inlined = false) {
  const Palette& p = pal();
  const Song* s = lessonSong(a, l.id);
  const int best = songProgress(a.progress, l.id, a.set.instrument).best, stars = lessonStars(best);
  sectionLabel(trf("LESSON %d · UNIT %d", n, unitN).c_str());
  ImGui::PushFont(font(Black), 24);
  ImGui::TextWrapped("%s", lessonName(l.title).c_str());
  ImGui::PopFont();
  ImGui::Dummy({0, 2});
  if (stars) pill(trf("Done · %d of 3 stars", stars), p.goTint, p.goSoft);
  else if (next) pill(tr("Up next"), p.text, p.ground);
  else pill(trf("Best after lesson %d, but you can start it now", n - 1), p.raised, p.soft);
  ImGui::Dummy({0, 4});
  if (s && !s->notes.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, p.soft);
    ImGui::TextWrapped("%s", songText(*s, s->notes).c_str());
    ImGui::PopStyleColor();
  }

  if (!l.techniques.empty()) {
    ImGui::Dummy({0, 10});
    sectionLabel(tr("YOU'LL PRACTISE"));
    for (auto& id : l.techniques) {
      std::string name = id;
      for (auto& t : a.techs)
        if (t.id == id) name = t.name;
      const ImVec2 o = ImGui::GetCursorScreenPos();
      ImGui::Dummy({ImGui::GetContentRegionAvail().x, 24});
      ImDrawList* dl = ImGui::GetWindowDrawList();
      dl->AddRectFilled(o, o + ImVec2(24, 24), p.goTint, 7);
      drawIcon(dl, "check", o + ImVec2(12, 12), 14, p.goSoft);
      const ImVec2 ts = font(ExtraBold)->CalcTextSizeA(14, FLT_MAX, 0, name.c_str());
      text(dl, ExtraBold, 14, {o.x + 34, o.y + 12 - ts.y / 2}, p.text, name);
      ImGui::Dummy({0, 2});
    }
  }

  ImGui::Dummy({0, 10});
  sectionLabel(tr("NEW NOTES"));
  const Instrument me = myInstrument(a.set);
  const Key key = s ? s->key : Key{2, "maj"};
  auto noteWord = [&](int midi) {  // "D", without the octave number
    std::string nm = noteName(spell(key, midi));
    nm.pop_back();
    return nm;
  };
  if (l.newNotes.empty()) ImGui::TextWrapped("%s", tr("No new notes: it uses what you learned earlier."));
  else if (!me.hints) {
    std::string names;
    for (int m : l.newNotes) names += (names.empty() ? "" : ", ") + noteWord(m);
    ImGui::TextWrapped("%s", names.c_str());
  } else {
    const float cell = 56;
    float x = 0;
    for (int m : l.newNotes) {
      const Fingering f = finger(me.key, m);
      if (!f.ok) continue;
      if (x > 0 && x + cell > ImGui::GetContentRegionAvail().x) x = 0;
      else if (x > 0) ImGui::SameLine(0, 0);
      const ImVec2 o = ImGui::GetCursorScreenPos();
      ImGui::Dummy({cell, CHART_H + 24});
      ImDrawList* dl = ImGui::GetWindowDrawList();
      drawChart(dl, {o.x + (cell - CHART_W) / 2, o.y}, f);
      const std::string nm = trf(f.octave ? "high %s" : "low %s", noteWord(m).c_str());
      const ImVec2 ts = font(Black)->CalcTextSizeA(12, FLT_MAX, 0, nm.c_str());
      text(dl, Black, 12, {o.x + (cell - ts.x) / 2, o.y + CHART_H + 6}, p.soft, nm);
      x += cell;
    }
  }

  ImGui::Dummy({0, 10});
  sectionLabel(tr("STARS"));
  ImGui::SameLine(0, 0);
  const std::string bestText = best ? trf("Your best: %d%%", best) : tr("Not played yet");
  const ImVec2 bt = ImGui::CalcTextSize(bestText.c_str());
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - bt.x));
  ImGui::TextUnformatted(bestText.c_str());
  const float gw = (ImGui::GetContentRegionAvail().x - 16) / 3;
  static const int GOAL[3] = {60, 80, 95};
  for (int g = 0; g < 3; g++) {
    if (g) ImGui::SameLine(0, 8);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::Dummy({gw, 58});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool got = stars > g;
    dl->AddRectFilled(o, o + ImVec2(gw, 58), got ? mix(p.panel, p.gold, 0.22f) : p.raised, 12);
    drawStars(dl, {o.x + gw / 2, o.y + 16}, 14, got ? g + 1 : 0, g + 1);
    const std::string pct = std::to_string(GOAL[g]) + "%";
    const ImVec2 ts = font(Black)->CalcTextSizeA(15, FLT_MAX, 0, pct.c_str());
    text(dl, Black, 15, {o.x + (gw - ts.x) / 2, o.y + 31}, p.text, pct);
  }

  if (s) {
    ImGui::Dummy({0, 8});
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    if (s->tempo) ImGui::TextWrapped("%s", trf("%d bpm · %s · slow it down any time on the practice screen", s->tempo, s->meter.c_str()).c_str());
    else ImGui::TextWrapped("%s", trf("%s · slow it down any time on the practice screen", s->meter.c_str()).c_str());
    ImGui::PopStyleColor();
  }
  if (inlined) ImGui::Dummy({0, 6});  // under its unit: right after the text
  else ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + 14, ImGui::GetWindowHeight() - 20 - 57));
  if (primaryButton(L(stars ? "Practise again" : "Start lesson").c_str(), "play", ImGui::GetContentRegionAvail().x)) practice(a, l.id);
}

// ---------------- the page ----------------
void lessonsPage(App& a) {
  const auto list = lessonList(a);
  const auto& course = lessonCourse(a);
  pageTitle(tr("Lessons"), list.empty() ? tr("Step by step from your first notes: open one and play along.")
                                        : trf("%s · %d lessons in %d units", instName(myInstrument(a.set)).c_str(), (int)list.size(), (int)course.size()));
  if (list.empty()) {
    ImGui::TextWrapped("%s", tr("No lessons in this data folder."));
    return;
  }
  const Palette& p = pal();
  int next = 0, doneN = 0, starN = 0;  // next: lesson number of the first without a star, 0 = all done
  for (size_t i = 0; i < list.size(); i++) {
    const int st = lessonStarsOf(a, list[i]->id);
    starN += st, doneN += st > 0;
    if (!st && !next) next = (int)i + 1;
  }
  static std::string sel;  // the selected lesson's id
  if (std::none_of(list.begin(), list.end(), [&](auto* l) { return l->id == sel; })) sel = list[next ? next - 1 : 0]->id;

  // narrow windows (ui::stacked()): one column, the selected lesson opens under its unit
  const bool stacked = ui::stacked();
  const ImVec2 av = ImGui::GetContentRegionAvail();
  const float panelW = std::clamp(av.x * 0.34f, 300.0f, 380.0f), leftW = stacked ? av.x : av.x - panelW - 16;
  ImGui::BeginChild("units", {leftW, av.y - 6});
  {  // lessons done, stars earned
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w1 = std::min(230.0f, ImGui::GetContentRegionAvail().x - 12 - 150), h = 58;  // a phone: both narrower
    dl->AddRectFilled(o, o + ImVec2(w1, h), p.panel, 14);
    text(dl, ExtraBold, 13, o + ImVec2(16, 10), p.text, trf("%d of %d lessons done", doneN, (int)list.size()));
    const std::string pct = std::to_string(doneN * 100 / (int)list.size()) + "%";
    text(dl, ExtraBold, 13, o + ImVec2(w1 - 16 - font(ExtraBold)->CalcTextSizeA(13, FLT_MAX, 0, pct.c_str()).x, 10), p.muted, pct);
    dl->AddRectFilled(o + ImVec2(16, 36), o + ImVec2(w1 - 16, 44), p.line, 4);
    dl->AddRectFilled(o + ImVec2(16, 36), o + ImVec2(16 + (w1 - 32) * doneN / list.size(), 44), p.go, 4);
    const ImVec2 o2 = o + ImVec2(w1 + 12, 0);
    const float w2 = std::min(190.0f, ImGui::GetContentRegionAvail().x - w1 - 12);
    dl->AddRectFilled(o2, o2 + ImVec2(w2, h), p.panel, 14);
    drawStars(dl, o2 + ImVec2(30, h / 2), 24, 1, 1);
    text(dl, Black, 18, o2 + ImVec2(54, 10), p.text, trf("%d of %d", starN, (int)list.size() * 3));
    text(dl, ExtraBold, 12, o2 + ImVec2(54, 34), p.muted, tr("stars earned"));
    ImGui::Dummy({w1 + 12 + w2, h + 14});
  }
  int n = 1, unitN = 1, selN = 1, selUnit = 1;
  const LessonInfo* picked = nullptr;
  for (auto& u : course) {
    unitCard(a, u, unitN, n, next, sel);
    const LessonInfo* here = nullptr;
    for (size_t k = 0; k < u.lessons.size(); k++)
      if (u.lessons[k].id == sel) here = picked = &u.lessons[k], selN = n + (int)k, selUnit = unitN;
    if (stacked && here) {
      beginCard("lesson", {ImGui::GetContentRegionAvail().x, 0});
      lessonPanel(a, *here, selN, selUnit, selN == next, true);
      endCard();
      ImGui::Dummy({0, 6});
    }
    n += (int)u.lessons.size(), unitN++;
  }
  ImGui::EndChild();
  if (stacked) return;
  ImGui::SameLine(0, 16);
  beginCard("lesson", {panelW, av.y - 6});
  if (picked) lessonPanel(a, *picked, selN, selUnit, selN == next);
  endCard();
}
