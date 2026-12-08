// The Home page: a greeting, Continue with the latest song, the practice streak, the skill rating (with the rating on),
// the next lesson, recent songs.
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

// ---- skill rating (#135, part of #129): only with Settings::rating on, for instruments with a Rating ----

// One instrument's rating: its name, the rank in its colour, "Provisional", the number, a bar from the rank's floor
// to the next rank (none for Master, but the same room so cards in a row stay level).
static void ratingCard(App& a, const std::string& id, float w, float h, bool big) {
  const Palette& p = pal();
  const Rating& rt = a.progress.ratings.at(id);
  const Rank rk = rank(rt.r);
  const int r = (int)std::lround(rt.r);
  ImGui::PushID(id.c_str());
  beginCard("rating", {w, h});
  const auto in = findInstrument(id, a.set.whistle, a.set.harp);
  icon(in ? instrumentIcon(*in) : "music", 18, p.muted);
  ImGui::SameLine(0, 8);
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextUnformatted(in ? instName(*in).c_str() : id.c_str());
  ImGui::PopStyleColor();
  ImGui::PushFont(font(Black), 18);
  ImGui::PushStyleColor(ImGuiCol_Text, rankColor(rk.index));
  ImGui::TextUnformatted(rk.name.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  if (provisional(rt.rd)) {
    ImGui::SameLine(0, 10);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2);  // on the rank name's baseline (18 px text beside 16 px)
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextUnformatted(tr("Provisional"));
    ImGui::PopStyleColor();
  }
  ImGui::PushFont(font(Black), big ? 52 : 36);
  ImGui::Text("%d", r);
  ImGui::PopFont();
  const float bw = ImGui::GetContentRegionAvail().x;
  const ImVec2 b = ImGui::GetCursorScreenPos() + ImVec2(0, 4);
  ImGui::Dummy({bw, 16});
  std::string left = " ";
  if (rk.next) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float t = std::clamp((float)(r - rk.floor) / (rk.next - rk.floor), 0.0f, 1.0f);
    dl->AddRectFilled(b, b + ImVec2(bw, 8), p.line, 4);
    dl->AddRectFilled(b, b + ImVec2(std::max(8.0f, bw * t), 8), rankColor(rk.index), 4);
    left = trf("%d to %s", rk.next - r, rank(rk.next).name.c_str());
  }
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextUnformatted(left.c_str());
  ImGui::PopStyleColor();
  endCard();
  ImGui::PopID();
}

// "8 Dec": the day and the month's short name.
static std::string shortDate(const std::string& day) {
  static const char* MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const int m = std::clamp(std::atoi(day.substr(5, 2).c_str()), 1, 12);
  return std::to_string(std::atoi(day.substr(8, 2).c_str())) + " " + tr(MONTHS[m - 1]);
}

// The rating over time (one point per day, x by date): faint bands for the ranks in range, the line, the last point
// labelled, a few date ticks. Fewer than two points: a hint instead.
static void historyCard(App& a, const std::string& id, float w, float h) {
  const Palette& p = pal();
  const auto& hist = a.progress.ratings.at(id).history;
  beginCard("history", {w, h});
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  sectionLabel(tr("RATING OVER TIME"));
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 4});
  if (hist.size() < 2) {
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextWrapped("%s", tr("Play a whole song to see your rating move"));
    ImGui::PopStyleColor();
    endCard();
    return;
  }
  const float cw = ImGui::GetContentRegionAvail().x, ch = h > 0 ? ImGui::GetContentRegionAvail().y : 150;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({cw, ch});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float tickH = 20, labelW = 48;  // room for the dates under the plot and the last point's label right of it
  const ImVec2 p0 = o + ImVec2(0, 10), p1 = o + ImVec2(cw - labelW, ch - tickH);
  double lo = hist[0].r, hi = lo;
  for (auto& pt : hist) lo = std::min(lo, pt.r), hi = std::max(hi, pt.r);
  const double mid = (lo + hi) / 2, span = std::max(hi - lo, 150.0) * 1.3;
  lo = mid - span / 2, hi = mid + span / 2;
  const int d0 = dayNumber(hist.front().day), d1 = std::max(d0 + 1, dayNumber(hist.back().day));
  auto X = [&](int d) { return p0.x + (p1.x - p0.x) * (d - d0) / (d1 - d0); };
  auto Y = [&](double r) { return (float)(p1.y - (p1.y - p0.y) * (r - lo) / (hi - lo)); };
  static const int FLOORS[] = {0, 700, 1000, 1300, 1600, 1900, 100000};  // rank() floors, then past Master
  for (int i = 0; i < 6; i++) {
    const double a0 = std::max<double>(FLOORS[i], lo), a1 = std::min<double>(FLOORS[i + 1], hi);
    if (a0 >= a1) continue;
    dl->AddRectFilled({p0.x, Y(a1)}, {p1.x, Y(a0)}, mix(p.panel, rankColor(i), 0.08f));
    if (FLOORS[i] > lo) {
      dl->AddLine({p0.x, Y(a0)}, {p1.x, Y(a0)}, mix(p.panel, rankColor(i), 0.4f));
      text(dl, ExtraBold, 11, {p0.x + 4, Y(a0) - 15}, rankColor(i), rank(FLOORS[i]).name);
    }
  }
  std::vector<ImVec2> pts;
  for (auto& pt : hist) pts.push_back({X(dayNumber(pt.day)), Y(pt.r)});
  dl->AddPolyline(pts.data(), (int)pts.size(), p.go, ImDrawFlags_None, 2.5f);
  if (pts.size() <= 40)
    for (auto& q : pts) dl->AddCircleFilled(q, 3, p.go);
  dl->AddCircleFilled(pts.back(), 6.5f, p.panel);
  dl->AddCircleFilled(pts.back(), 4.5f, rankColor(rank(hist.back().r).index));
  const std::string n = std::to_string((int)std::lround(hist.back().r));
  const ImVec2 ns = font(Black)->CalcTextSizeA(14, FLT_MAX, 0, n.c_str());
  text(dl, Black, 14, {pts.back().x + 10, std::clamp(pts.back().y - ns.y / 2, o.y, p1.y - ns.y)}, p.text, n);
  const int ticks = std::min(std::clamp((int)(cw / 120), 2, 4), d1 - d0 + 1);
  for (int i = 0; i < ticks; i++) {
    const int d = d0 + (int)std::lround((double)(d1 - d0) * i / (ticks - 1));
    const std::string s = shortDate(dateOf(d));
    const float tw = font(SemiBold)->CalcTextSizeA(12, FLT_MAX, 0, s.c_str()).x;
    dl->AddLine({X(d), p1.y}, {X(d), p1.y + 4}, p.line);
    text(dl, SemiBold, 12, {std::clamp(X(d) - tw / 2, o.x, p1.x - tw), p1.y + 5}, p.muted, s);
  }
  endCard();
}

// For you: up to 3 songs that fit my instrument near my rating, Your level first then Challenge, nearest first.
static void forYou(App& a, float w, double me) {
  const Palette& p = pal();
  struct Pick { const std::string* id; Challenge c; double gap; };
  std::vector<Pick> picks;
  for (auto& [id, m] : a.meta) {
    if (m.rating <= 0 || m.play.verdict == Playability::NoFit) continue;
    const Challenge c = challenge(me, m.rating);
    if (c == Challenge::Level || c == Challenge::Stretch) picks.push_back({&id, c, std::abs(m.rating - me)});
  }
  if (picks.empty()) return;
  std::sort(picks.begin(), picks.end(), [](auto& x, auto& y) { return x.c != y.c ? x.c < y.c : x.gap < y.gap; });
  if (picks.size() > 3) picks.resize(3);
  heading(tr("For you"));
  beginCard("for-you", {w, 0});
  const float rowH = 56, inner = ImGui::GetContentRegionAvail().x;
  for (size_t i = 0; i < picks.size(); i++) {
    const std::string& id = *picks[i].id;
    ImGui::PushID(id.c_str());
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("row", {inner, rowH}, ImGuiButtonFlags_EnableNav);
    const bool hot = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hot) dl->AddRectFilled(o, o + ImVec2(inner, rowH), p.raised, ui::radiusSmall);
    else if (i) dl->AddLine(o, o + ImVec2(inner, 0), p.line);
    const bool level = picks[i].c == Challenge::Level;
    const std::string tag = challengeName(picks[i].c);
    const ImVec2 ts = font(Black)->CalcTextSizeA(12, FLT_MAX, 0, tag.c_str()), t0 = o + ImVec2(inner - ts.x - 32, (rowH - 26) / 2);
    dl->AddRectFilled(t0, t0 + ImVec2(ts.x + 20, 26), level ? p.goTint : mix(p.panel, p.octave, 0.18f), 13);
    text(dl, Black, 12, t0 + ImVec2(10, (26 - ts.y) / 2), level ? p.goSoft : p.octave, tag);
    dl->PushClipRect(o, {t0.x - 8, o.y + rowH}, true);
    text(dl, ExtraBold, 16, o + ImVec2(12, 9), p.text, a.meta[id].title);
    text(dl, SemiBold, 13, o + ImVec2(12, 31), p.muted, trf("Song rating %d", a.meta[id].rating));
    dl->PopClipRect();
    if (pressed) practice(a, id);
  }
  endCard();
}

// Your rating: a card per rated instrument in my list (the practised one first), the practised one's history, For you.
static void ratingSection(App& a, float W, float gap) {
  std::vector<std::string> ids;
  if (a.progress.ratings.count(a.set.instrument)) ids.push_back(a.set.instrument);
  for (auto& i : a.set.instruments)
    if (i != a.set.instrument && a.progress.ratings.count(i)) ids.push_back(i);
  if (ids.empty()) return;
  const bool practised = ids[0] == a.set.instrument, two = W >= 640;
  heading(tr("Your rating"));
  if (ids.size() == 1 && practised && two) {  // one instrument: its card beside its chart
    const float cw = std::min(340.0f, (W - gap) * 0.38f), h = 212;
    ratingCard(a, ids[0], cw, h, true);
    ImGui::SameLine(0, gap);
    historyCard(a, ids[0], W - gap - cw, h);
  } else {  // a row of compact cards (stacked on a phone), the chart under them
    const int per = two ? std::min((int)ids.size(), 3) : 1;
    const float cw = (W - gap * (per - 1)) / per;
    for (size_t i = 0; i < ids.size(); i++) {
      if (i % per) ImGui::SameLine(0, gap);
      else if (i) ImGui::Dummy({0, 6});
      ratingCard(a, ids[i], cw, 0, ids.size() == 1);
    }
    if (practised) {
      ImGui::Dummy({0, 6});
      historyCard(a, ids[0], W, 0);
    }
  }
  if (practised) forYou(a, W, a.progress.ratings.at(ids[0]).r);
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
  if (a.set.rating) ratingSection(a, W, gap);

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
