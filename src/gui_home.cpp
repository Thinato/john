// The Home page: a greeting, Continue with the latest song, the practice streak, the next lesson, recent songs.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <ctime>

static void text(ImDrawList* dl, Weight w, float size, ImVec2 at, ImU32 c, const std::string& s) {
  dl->AddText(font(w), size, at, c, s.c_str());
}

static float buttonWidth(const std::string& label, bool primary) {  // the same sum button3d() uses for width 0
  return font(primary ? Black : ExtraBold)->CalcTextSizeA(primary ? 17 : 15, FLT_MAX, 0, label.c_str()).x + (primary ? 17 : 15) + 8 + (primary ? 52 : ui::touch);
}

// A section heading, with `right` (muted) at the right edge of a block `w` wide.
static void heading(const char* s, const std::string& right = "", float w = 0) {
  ImGui::Dummy({0, ui::grid * 3});
  const float x = ImGui::GetCursorPosX();
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(s);
  ImGui::PopFont();
  if (!right.empty()) {
    ImGui::SameLine(0, 0);
    ImGui::SetCursorPosX(x + std::max(0.0f, w - ImGui::CalcTextSize(right.c_str()).x));
    ImGui::PushStyleColor(ImGuiCol_Text, pal().muted);
    ImGui::TextUnformatted(right.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::Dummy({0, ui::grid});
}

static std::string lastPlayed(const std::string& date) {
  const int d = dayNumber(date), t = dayNumber(today());
  if (d < 0) return tr("Not played yet");
  return d >= t ? tr("Today") : d == t - 1 ? tr("Yesterday") : trf("%d days ago", t - d);
}

// A small sheet of music: five lines and three notes.
static void sheetArt(ImDrawList* dl, ImVec2 o, float s) {
  const Palette& p = pal();
  dl->AddRectFilled(o, o + ImVec2(s, s), p.paper, ui::radiusCard);
  for (int i = 0; i < 5; i++) dl->AddLine(o + ImVec2(10, s * 0.3f + i * 9), o + ImVec2(s - 10, s * 0.3f + i * 9), p.ink, 1);
  const float ys[3] = {s * 0.3f + 27, s * 0.3f + 18, s * 0.3f + 9};
  for (int i = 0; i < 3; i++) dl->AddEllipseFilled(o + ImVec2(28 + i * 22, ys[i]), {5.5f, 4.5f}, i < 2 ? p.inTune : p.ink);
}

static void heroCard(App& a, float w, float h, const std::string& id, int lessonN) {
  const Palette& p = pal();
  const SongProgress sp = songProgress(a.progress, id, a.set.instrument);
  beginCard("hero", {w, h});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (ImGui::GetContentRegionAvail().x >= 440) {  // the picture only where there's room (not on a phone)
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::Dummy({112, 112});
    sheetArt(dl, o, 112);
    ImGui::SameLine(0, 20);
  }
  const std::string label = tr(a.progress.recent.empty() ? "Start lesson" : "Continue");
  const float btn = buttonWidth(label, true), room = ImGui::GetContentRegionAvail().x;
  const bool under = room - btn - 20 < 140;  // narrow: the button goes under the text, full width
  const float textW = std::max(120.0f, under ? room : room - btn - 20);
  ImGui::BeginGroup();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + textW);
  ImGui::PushStyleColor(ImGuiCol_Text, p.goSoft);
  sectionLabel(tr(a.progress.recent.empty() ? "START HERE" : "CONTINUE"));
  ImGui::PopStyleColor();
  ImGui::PushFont(font(Black), 22);
  ImGui::TextWrapped("%s", a.meta[id].title.c_str());
  ImGui::PopFont();
  std::string line = lessonN ? trf("Lesson %d", lessonN) + " · " : "";
  line += sp.best ? trf("Best score %d%%", sp.best) + " · " + lastPlayed(sp.lastPlayed) : tr("Not played yet");
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", line.c_str());
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  const ImVec2 b = ImGui::GetCursorScreenPos() + ImVec2(0, 8);
  ImGui::Dummy({textW, 16});
  dl->AddRectFilled(b, b + ImVec2(textW, 8), p.line, 4);
  dl->AddRectFilled(b, b + ImVec2(textW * sp.best / 100, 8), p.go, 4);
  ImGui::EndGroup();
  if (under) ImGui::Dummy({0, 4});
  else ImGui::SameLine(0, 20), ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (112 - 57) / 2);
  if (primaryButton(L(a.progress.recent.empty() ? "Start lesson" : "Continue").c_str(), "play", under ? ImGui::GetContentRegionAvail().x : btn)) practice(a, id);
  endCard();
}

static void streakCard(App& a, float w, float h) {
  const Palette& p = pal();
  const Streak s = streak(a.progress, today());
  beginCard("streak", {w, h});
  icon("flame", 28, p.gold);
  ImGui::SameLine(0, 10);
  ImGui::BeginGroup();
  ImGui::PushFont(font(Black), 22);
  ImGui::TextUnformatted(s.current ? trf("%d-day streak", s.current).c_str() : tr("No streak yet"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextUnformatted(s.today ? tr("You practised today") : s.current ? tr("Practise today to keep it going") : tr("Practise today to start one"));
  if (s.best > 1) ImGui::TextUnformatted(trf("Best: %d days", s.best).c_str());
  ImGui::PopStyleColor();
  ImGui::EndGroup();
  ImGui::Dummy({0, ui::grid * 2});
  // this week, Monday first: a gold dot for each day with a run
  static const char* DAYS[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
  const int t = dayNumber(today()), monday = t - ((t + 3) % 7 + 7) % 7;  // 1970-01-01 was a Thursday
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float cell = ImGui::GetContentRegionAvail().x / 7;
  ImGui::Dummy({cell * 7, 22 + 20});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  for (int i = 0; i < 7; i++) {
    const int d = monday + i;
    const bool done = std::binary_search(a.progress.days.begin(), a.progress.days.end(), dateOf(d));
    const ImVec2 c = {o.x + cell * (i + 0.5f), o.y + 11};
    if (done) dl->AddCircleFilled(c, 11, p.gold);
    else dl->AddCircle(c, 10, d == t ? p.gold : p.line, 0, 2);
    const char* name = tr(DAYS[i]);
    const ImVec2 ts = font(ExtraBold)->CalcTextSizeA(11, FLT_MAX, 0, name);
    text(dl, ExtraBold, 11, {c.x - ts.x / 2, o.y + 28}, d == t ? p.text : p.muted, name);
  }
  endCard();
}

static void pathCard(App& a, float w, const LessonInfo* next, int n) {
  const Palette& p = pal();
  beginCard("path", {w, 0});
  if (!next) {
    ImGui::TextWrapped("%s", tr("You finished every lesson. Pick a song to keep going."));
    endCard();
    return;
  }
  const bool started = songProgress(a.progress, next->id, a.set.instrument).best > 0;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos(), start = ImGui::GetCursorPos();
  const float inner = ImGui::GetContentRegionAvail().x;
  const bool go = ImGui::InvisibleButton("##next-lesson", {56, 56}, ImGuiButtonFlags_EnableNav);  // the disc starts it too
  const bool hot = ImGui::IsItemHovered(), down = ImGui::IsItemActive();
  if (hot) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand), ImGui::SetTooltip("%s", tr(started ? "Practise again" : "Start lesson"));
  const float press = down ? 3 : 0;  // the 3D press, like primaryButton
  dl->AddCircleFilled(o + ImVec2(28, 33), 28, p.goShadow);
  dl->AddCircleFilled(o + ImVec2(28, 28 + press), 28, hot ? mix(p.go, p.text, 0.12f) : p.go);
  dl->AddCircle(o + ImVec2(28, 28 + press), 25, p.goSoft, 0, 3);
  drawIcon(dl, "play", o + ImVec2(28, 28 + press), 24, p.goInk);
  if (go) practice(a, next->id);
  ImGui::SameLine(0, 16);
  ImGui::BeginGroup();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  sectionLabel(trf("LESSON %d · UP NEXT", n).c_str());
  ImGui::PopStyleColor();
  ImGui::PushFont(font(Black), 18);
  ImGui::TextUnformatted(lessonName(next->title).c_str());
  ImGui::PopFont();
  const ImVec2 s = ImGui::GetCursorScreenPos();
  ImGui::Dummy({54, 16});
  drawStars(dl, s + ImVec2(25, 8), 14, lessonStarsOf(a, next->id));
  ImGui::EndGroup();
  const float textR = ImGui::GetItemRectMax().x - o.x;
  const std::string label = tr(started ? "Practise again" : "Start lesson");
  const float btn = buttonWidth(label, false);
  if (textR + 16 + btn <= inner) ImGui::SameLine(0, 16), ImGui::SetCursorPos({start.x + inner - btn, start.y + 6});
  else ImGui::Dummy({0, 4});  // narrow: under the lesson, full width
  if (secondaryButton(L(started ? "Practise again" : "Start lesson").c_str(), "play", textR + 16 + btn <= inner ? btn : inner)) practice(a, next->id);
  endCard();
}

// A round gauge of the best score, in the middle the percent.
static void scoreRing(ImDrawList* dl, ImVec2 c, int best) {
  const Palette& p = pal();
  dl->AddCircle(c, 17, p.line, 0, 4);
  if (best) {
    dl->PathArcTo(c, 17, -IM_PI / 2, -IM_PI / 2 + 2 * IM_PI * std::min(best, 100) / 100, 40);
    dl->PathStroke(p.go, ImDrawFlags_None, 4.0f);
  }
  const std::string s = best ? std::to_string(best) : "–";
  const ImVec2 ts = font(Black)->CalcTextSizeA(11, FLT_MAX, 0, s.c_str());
  text(dl, Black, 11, c - ts / 2, best ? p.text : p.muted, s);
}

static void recentSongs(App& a, float w, const std::vector<std::string>& ids) {
  const Palette& p = pal();
  beginCard("recent", {w, 0});
  const float rowH = 56, inner = ImGui::GetContentRegionAvail().x;
  for (size_t i = 0; i < ids.size(); i++) {
    const std::string& id = ids[i];
    const SongProgress sp = songProgress(a.progress, id, a.set.instrument);
    ImGui::PushID(id.c_str());
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("row", {inner, rowH}, ImGuiButtonFlags_EnableNav);
    const bool hot = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hot) dl->AddRectFilled(o, o + ImVec2(inner, rowH), p.raised, ui::radiusSmall);
    else if (i) dl->AddLine(o, o + ImVec2(inner, 0), p.line);
    dl->PushClipRect(o, o + ImVec2(inner - 64, rowH), true);
    text(dl, ExtraBold, 16, o + ImVec2(12, 9), p.text, a.meta[id].title);
    text(dl, SemiBold, 13, o + ImVec2(12, 31), p.muted, lastPlayed(sp.lastPlayed));
    dl->PopClipRect();
    scoreRing(dl, o + ImVec2(inner - 32, rowH / 2), sp.best);
    if (pressed) practice(a, id);
  }
  endCard();
}

void homePage(App& a) {
  const std::time_t now = std::time(nullptr);
  const int hour = std::localtime(&now)->tm_hour;
  pageTitle(tr(hour < 12 ? "Good morning" : hour < 18 ? "Good afternoon" : "Good evening"),
            trf("Your %s is ready.", instName(myInstrument(a.set)).c_str()));
  const float W = std::min(ImGui::GetContentRegionAvail().x, 1100.0f), gap = 16, cardH = 176;
  const auto lessons = lessonList(a);

  // Continue: the song opened last, else lesson 1 for a new user
  std::string id;
  for (auto& r : a.progress.recent)
    if (a.meta.count(r)) { id = r; break; }
  const bool fresh = id.empty();
  if (fresh && !lessons.empty()) id = lessons[0]->id;
  const bool two = W >= 640, hasHero = !id.empty();
  const float heroW = !hasHero ? 0 : two ? (W - gap) * 0.62f : W;
  if (hasHero) {
    const int lessonN = (int)(std::find_if(lessons.begin(), lessons.end(), [&](auto* l) { return l->id == id; }) - lessons.begin()) + 1;
    heroCard(a, heroW, two ? cardH : 0, id, lessonN <= (int)lessons.size() ? lessonN : 0);  // one column: as tall as it needs
    if (two) ImGui::SameLine(0, gap);
    else ImGui::Dummy({0, 6});
  }
  streakCard(a, hasHero && two ? W - gap - heroW : W, hasHero && two ? cardH : 0);

  // Your path: the first lesson without a star
  if (!lessons.empty()) {
    int next = -1, done = 0;
    for (size_t i = 0; i < lessons.size(); i++) {
      const bool got = lessonStarsOf(a, lessons[i]->id) > 0;
      done += got;
      if (!got && next < 0) next = (int)i;
    }
    heading(tr("Your path"), trf("%d of %d lessons", done, (int)lessons.size()), W);
    pathCard(a, W, next < 0 ? nullptr : lessons[next], next + 1);
  }

  // Recent songs, without the one Continue shows
  std::vector<std::string> rec;
  for (auto& r : a.progress.recent)
    if (a.meta.count(r) && !(r == id && !fresh) && rec.size() < 4) rec.push_back(r);
  if (!rec.empty()) {
    heading(tr("Recent songs"));
    recentSongs(a, W, rec);
  }

  heading(tr("Go to"));
  auto flow = [](const char* english) {  // beside the last button if it fits, else on a new row
    ImGui::SameLine(0, 12);
    if (ImGui::GetContentRegionAvail().x < buttonWidth(tr(english), false)) ImGui::NewLine();
  };
  if (secondaryButton(L("Songs").c_str(), "book")) a.page = Screen::Songs;
  flow("Lessons");
  if (secondaryButton(L("Lessons").c_str(), "graduation-cap")) a.page = Screen::Lessons;
  flow("Import");
  if (secondaryButton(L("Import").c_str(), "upload")) a.page = Screen::Import;
  ImGui::Dummy({0, 24});
}
