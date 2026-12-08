// First-launch onboarding (#132, part of #129): which instruments you play, how confident you are on each, and the
// skill rating opt-in. Drawn over every page while !Settings::onboarded (a new data folder, Delete all my data);
// Skip on any screen, or Start playing at the end, finishes it. kb/notes/onboarding-first-launch.md.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace {
// The screens, in order. FindLevel is #137's slot: skipped until hasFindLevel() says it has something to show.
enum Step { Welcome, Instruments, Level, OptIn, FindLevel, Done };
const char* WORDS[] = {"welcome", "instruments", "level", "rating", "find-level", "done"};  // JOHN_SNAPSHOT_OPEN=onboarding:<word>

struct Flow {
  int step = Welcome;
  std::vector<std::string> chosen;   // instrument ids, in the order picked
  std::map<std::string, int> level;  // id -> 0..3 (startRating()), -1 = not picked yet
  int rating = -1;                   // the opt-in: 1 yes, 0 no, -1 not picked yet
  bool shown = false, focus = false;  // drawn last frame; take the keyboard focus next frame
  std::string placing;               // Find my level is testing this instrument (Practice shows it, this window waits)
  std::set<std::string> placed;      // instruments whose test ended with a new rating
};
Flow f;

ImU32 col(ImU32 c) { return ImGui::GetColorU32(c); }  // faded inside BeginDisabled()

// Find my level (#137): an optional mic test after the rating opt-in, per instrument; only with the rating on and a mic.
bool hasFindLevel() { return f.rating == 1 && Audio::hasMic(); }

int move(int step, int dir) {
  do step += dir;
  while (step == FindLevel && !hasFindLevel());
  return std::clamp(step, (int)Welcome, (int)Done);
}

// Fresh answers from the settings: my instruments prefilled (an existing user's, or the whistle), nothing else picked.
void start(App& a) {
  f = Flow{};
  f.chosen = a.set.instruments;
  for (auto& id : f.chosen) f.level[id] = -1;
  if (a.set.rating) f.rating = 1;
  f.shown = f.focus = true;
}

void finish(App& a, bool skip) {
  if (skip) a.set.rating = false;  // defaults kept
  else {
    a.set.instruments = f.chosen;
    if (!std::count(f.chosen.begin(), f.chosen.end(), a.set.instrument)) a.set.instrument = f.chosen[0];
    a.set.rating = f.rating == 1;
    if (a.set.rating) {
      for (auto& id : f.chosen)
        if (!a.progress.ratings.count(id)) a.progress.ratings[id] = startRating(std::max(0, f.level[id]));
      try { saveProgress(a.progress); } catch (const std::exception&) {}  // e.g. a read-only folder: kept in memory
    }
  }
  a.set.onboarded = true;  // the main loop saves the settings
  a.page = Screen::Home;
}

// Text centred in a column `w` wide, wrapped at words.
void centred(const std::string& text, Weight wt, float size, ImU32 c, float w) {
  ImFont* fnt = font(wt);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float lineH = fnt->CalcTextSizeA(size, FLT_MAX, 0, "Ag").y;
  float y = o.y;
  for (const char *s = text.c_str(), *end = s + text.size(); s < end; y += lineH) {
    const char* e = std::max(fnt->CalcWordWrapPosition(size, s, end, w), s + 1);
    const ImVec2 ts = fnt->CalcTextSizeA(size, FLT_MAX, 0, s, e);
    dl->AddText(fnt, size, {o.x + (w - ts.x) / 2, y}, col(c), s, e);
    for (s = e; s < end && (*s == ' ' || *s == '\n');) s++;
  }
  ImGui::Dummy({w, y - o.y});
}

void heading(const char* title, const char* sub, float w) {
  const bool phone = ui::narrow();
  centred(title, Black, phone ? 28 : 36, pal().text, w);
  ImGui::Dummy({0, 4});
  centred(sub, SemiBold, phone ? 15 : 17, pal().muted, w);
  ImGui::Dummy({0, phone ? 16.0f : 24.0f});
}

// A big round badge with an icon: the Welcome and Done screens' picture.
void hero(const char* ic, float w) {
  const Palette& p = pal();
  const float r = ui::narrow() ? 44 : 56;
  const ImVec2 o = ImGui::GetCursorScreenPos(), c = {o.x + w / 2, o.y + r};
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddCircleFilled(c + ImVec2(0, 6), r, col(p.goShadow));
  dl->AddCircleFilled(c, r, col(p.go));
  drawIcon(dl, ic, c, r, col(p.goInk));
  ImGui::Dummy({w, r * 2 + 6 + 20});
}

// A selectable card at `o`: tinted with a green border and a check badge when on. Returns true when pressed.
bool cardButton(const char* id, ImVec2 o, ImVec2 size, bool on) {
  const Palette& p = pal();
  ImGui::SetCursorScreenPos(o);
  const bool pressed = ImGui::InvisibleButton(id, size), hov = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o + ImVec2(0, 4), o + size + ImVec2(0, 4), col(on ? p.goShadow : p.cardShadow), 14);
  dl->AddRectFilled(o, o + size, col(on ? p.goTint : hov ? mix(p.panel, p.text, 0.06f) : p.panel), 14);
  dl->AddRect(o, o + size, col(on ? p.go : p.line), 14, 0, on ? 2.5f : 1);
  if (on) {
    const ImVec2 c = {o.x + size.x - 16, o.y + 16};
    dl->AddCircleFilled(c, 10, col(p.go));
    drawIcon(dl, "check", c, 14, col(p.goInk));
  }
  return pressed;
}

// Lays out n cards in `cols` columns of the column `w` wide; place(i, origin, size) draws card i.
template <class F>
void grid(int n, int cols, float w, float h, F place) {
  const float gap = 12, cw = (w - gap * (cols - 1)) / cols;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  for (int i = 0; i < n; i++) place(i, o + ImVec2((i % cols) * (cw + gap), (i / cols) * (h + gap)), ImVec2(cw, h));
  const int rows = (n + cols - 1) / cols;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy({w, rows * h + (rows - 1) * gap + 4});
}

void hint(const char* text, float w) {
  ImGui::Dummy({0, 12});
  centred(text, ExtraBold, 14, pal().octave, w);
}

void welcomeStep(App&, float w) {
  ImGui::Dummy({0, ui::narrow() ? 8.0f : 32.0f});
  hero("music", w);
  heading(tr("Welcome to John!"), tr("Learn tunes on your instrument: John shows the notes and fingerings, plays them for you and listens while you practise."), w);
  centred(tr("Three quick questions and you're in."), ExtraBold, 15, pal().soft, w);
}

void instrumentsStep(App& a, float w) {
  const Palette& p = pal();
  heading(tr("Which instruments do you play?"), tr("Pick one or more. You can change this later in Settings."), w);
  const auto cat = instruments();
  const int cols = std::max(2, (int)((w + 12) / (150 + 12)));
  grid((int)cat.size(), cols, w, 112, [&](int i, ImVec2 o, ImVec2 s) {
    const Instrument in = findInstrument(cat[i].id, a.set.whistle, a.set.harp).value_or(cat[i]);
    auto it = std::find(f.chosen.begin(), f.chosen.end(), in.id);
    const bool on = it != f.chosen.end();
    if (cardButton(("##in" + in.id).c_str(), o, s, on)) {
      if (on) f.chosen.erase(it);
      else f.chosen.push_back(in.id), f.level.try_emplace(in.id, -1);
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    drawIcon(dl, instrumentIcon(in), {o.x + s.x / 2, o.y + 38}, 32, col(on ? p.goSoft : p.soft));
    const std::string name = instName(in);
    const ImVec2 ts = font(ExtraBold)->CalcTextSizeA(15, FLT_MAX, s.x - 16, name.c_str());
    dl->AddText(font(ExtraBold), 15, {o.x + (s.x - ts.x) / 2, o.y + 66}, col(p.text), name.c_str(), nullptr, s.x - 16);
  });
  if (f.chosen.empty()) hint(tr("Pick at least one to go on."), w);
}

// The line under each confidence level's name (confidenceName()).
const char* confidenceLine(int level) {
  switch (std::clamp(level, 0, 3)) {
    case 0: return tr("New to it, or coming back after a long break.");
    case 1: return tr("I can play a few simple tunes, slowly.");
    case 2: return tr("I play whole tunes at a steady pace.");
    default: return tr("Fast tunes, ornaments and the high notes.");
  }
}

void levelStep(App& a, float w) {
  const Palette& p = pal();
  heading(tr("How confident are you?"), tr("For each instrument. It sets where you start, and there's no wrong answer."), w);
  const int cols = w >= 560 ? 2 : 1;
  const float cw = (w - 12 * (cols - 1)) / cols, starsW = 4 * 16, textW = cw - 20 - starsW - 16 - 30;
  float h = 72;  // tall enough for the longest description at this width
  for (int l = 0; l < 4; l++)
    h = std::max(h, 36 + 20 + font(SemiBold)->CalcTextSizeA(13, FLT_MAX, textW, confidenceLine(l)).y);
  for (auto& id : f.chosen) {
    const auto in = findInstrument(id, a.set.whistle, a.set.harp);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(o, o + ImVec2(40, 40), col(p.raised), ui::radiusSmall);
    drawIcon(dl, in ? instrumentIcon(*in) : "music", o + ImVec2(20, 20), 22, col(p.soft));
    dl->AddText(font(Black), 19, o + ImVec2(52, 8), col(p.text), (in ? instName(*in) : id).c_str());
    ImGui::Dummy({w, 52});
    int& lv = f.level[id];
    ImGui::PushID(id.c_str());
    grid(4, cols, w, h, [&](int l, ImVec2 c, ImVec2 s) {
      if (cardButton(("##l" + std::to_string(l)).c_str(), c, s, lv == l)) lv = l;
      drawStars(dl, {c.x + 20 + starsW / 2 - 8, c.y + s.y / 2}, 14, l + 1, 4);
      const float tx = c.x + 20 + starsW + 8;
      dl->AddText(font(ExtraBold), 16, {tx, c.y + 16}, col(p.text), confidenceName(l));
      dl->AddText(font(SemiBold), 13, {tx, c.y + 38}, col(p.muted), confidenceLine(l), nullptr, textW);
    });
    ImGui::PopID();
    ImGui::Dummy({0, 16});
  }
  if (std::any_of(f.chosen.begin(), f.chosen.end(), [](auto& id) { return f.level[id] < 0; })) hint(tr("Pick a level for each instrument."), w);
}

// The rank badge: a rank name in its colour, the rating, and how far to the next rank; `delta` adds "+18" (0: none).
void badge(double r, int delta, float w) {
  const Palette& p = pal();
  const Rank rk = rank(r);
  beginCard("badge", {w, 0});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float iw = ImGui::GetContentRegionAvail().x;
  ImVec2 o = ImGui::GetCursorScreenPos();
  const ImU32 rc = rankColor(rk.index);
  const ImVec2 ns = font(Black)->CalcTextSizeA(15, FLT_MAX, 0, rk.name.c_str());
  dl->AddRectFilled(o, o + ImVec2(ns.x + 24, 28), col(mix(p.panel, rc, 0.2f)), 14);
  dl->AddText(font(Black), 15, o + ImVec2(12, 14 - ns.y / 2), col(rc), rk.name.c_str());
  const std::string num = std::to_string((int)std::lround(r));
  const ImVec2 bs = font(Black)->CalcTextSizeA(48, FLT_MAX, 0, num.c_str());
  dl->AddText(font(Black), 48, o + ImVec2(0, 34), col(p.text), num.c_str());
  if (delta) {
    const std::string d = "+" + std::to_string(delta);
    const ImVec2 ds = font(Black)->CalcTextSizeA(17, FLT_MAX, 0, d.c_str());
    const ImVec2 c = o + ImVec2(bs.x + 14, 34 + bs.y / 2 - 15);
    dl->AddRectFilled(c, c + ImVec2(ds.x + 40, 30), col(p.go), 15);
    drawIcon(dl, "arrow-up-right", c + ImVec2(16, 15), 16, col(p.goInk));
    dl->AddText(font(Black), 17, c + ImVec2(28, 15 - ds.y / 2), col(p.goInk), d.c_str());
    dl->AddText(font(ExtraBold), 13, c + ImVec2(ds.x + 50, 15 - 8), col(p.muted), tr("after a run"));
  }
  if (rk.next) {  // a bar to the next rank
    const float y = o.y + 34 + bs.y + 8, t = float((r - rk.floor) / (rk.next - rk.floor));
    dl->AddRectFilled({o.x, y}, {o.x + iw, y + 8}, col(p.line), 4);
    dl->AddRectFilled({o.x, y}, {o.x + std::max(8.0f, iw * t), y + 8}, col(rc), 4);
    const std::string next = trf("%s at %d", rank(rk.next).name.c_str(), rk.next);
    dl->AddText(font(ExtraBold), 13, {o.x, y + 14}, col(p.muted), next.c_str());
    ImGui::Dummy({iw, y + 14 + 10 - o.y});
  } else ImGui::Dummy({iw, 34 + bs.y});
  endCard();
}

void ratingStep(App&, float w) {
  const Palette& p = pal();
  heading(tr("Want a skill rating?"),
          tr("Get a number and a rank for each instrument, like in chess. Every whole song you play moves it: beat a hard one and you climb, stumble on an easy one and you slip."),
          w);
  const float bw = std::min(w, 380.0f);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - bw) / 2);
  badge(1042, 18, bw);
  ImGui::Dummy({0, 20});
  const int cols = w >= 480 ? 2 : 1;
  grid(2, cols, w, 84, [&](int i, ImVec2 o, ImVec2 s) {
    const int v = 1 - i;  // Yes first
    if (cardButton(i ? "##no" : "##yes", o, s, f.rating == v)) f.rating = v;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(o + ImVec2(16, s.y / 2 - 22), o + ImVec2(60, s.y / 2 + 22), col(v ? p.go : p.raised), ui::radius);
    drawIcon(dl, v ? "sparkles" : "music", o + ImVec2(38, s.y / 2), 22, col(v ? p.goInk : p.soft));
    const float tw = s.x - 76 - 34;
    dl->AddText(font(Black), 17, o + ImVec2(76, 16), col(p.text), v ? tr("Yes, rate me") : tr("No thanks"));
    dl->AddText(font(SemiBold), 13, o + ImVec2(76, 40), col(p.muted),
                v ? tr("Ranks, your number and how each song suits you.") : tr("Just practise: scores and stars still count."), nullptr, tw);
  });
  ImGui::Dummy({0, 8});
  centred(tr("You can turn it on or off any time in Settings."), SemiBold, 14, p.muted, w);
}

// Find my level (#137): each instrument's starting rating and a button that opens its test in Practice.
void findLevelStep(App& a, float w) {
  const Palette& p = pal();
  heading(tr("Find your level?"),
          tr("Optional: play up to three short pieces along with John and the mic sets where you start. Or go on and start where you said."), w);
  beginCard("find", {w, 0});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float iw = ImGui::GetContentRegionAvail().x;
  for (size_t i = 0; i < f.chosen.size(); i++) {
    const std::string& id = f.chosen[i];
    const auto in = findInstrument(id, a.set.whistle, a.set.harp);
    const auto it = a.progress.ratings.find(id);
    const Rating r = it != a.progress.ratings.end() ? it->second : startRating(std::max(0, f.level[id]));
    const bool tested = f.placed.count(id);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    if (i) dl->AddLine(o - ImVec2(0, 6), o + ImVec2(iw, -6), col(p.line));
    dl->AddRectFilled(o, o + ImVec2(44, 44), col(p.raised), ui::radiusSmall);
    drawIcon(dl, in ? instrumentIcon(*in) : "music", o + ImVec2(22, 22), 24, col(p.soft));
    const std::string label = tested ? tr("Test again") : tr("Find my level");
    const float bw = font(ExtraBold)->CalcTextSizeA(15, FLT_MAX, 0, label.c_str()).x + 23 + ui::touch;  // secondaryButton with an icon
    const Rank rk = rank(r.r);
    const int num = (int)std::lround(r.r);
    const std::string level = tested ? trf("Your level: %d · %s", num, rk.name.c_str()) : trf("You start at %d · %s", num, rk.name.c_str());
    const bool can = placementPossible(r.r, placementSongs(a, id));  // no song near the rating: nothing to learn
    const bool under = iw - bw - 58 < 220;  // a phone: the button under the name, full width
    dl->PushClipRect(o, o + ImVec2(under || !can ? iw : iw - bw - 8, 44), true);
    dl->AddText(font(Black), 17, o + ImVec2(58, 1), col(p.text), (in ? instName(*in) : id).c_str());
    dl->AddText(font(ExtraBold), 13, o + ImVec2(58, 24), col(tested ? rankColor(rk.index) : p.muted), level.c_str());
    dl->PopClipRect();
    float h = 46;
    if (!can) {  // instead of the button, why not
      ImGui::SetCursorScreenPos(o + ImVec2(58, 50));
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + iw - 58);
      ImGui::PushFont(font(SemiBold), 13);
      ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
      ImGui::TextWrapped("%s", tr("Not enough songs at your level to test yet"));
      ImGui::PopStyleColor();
      ImGui::PopFont();
      ImGui::PopTextWrapPos();
      h = ImGui::GetCursorScreenPos().y - o.y - 4;
    } else {
      ImGui::SetCursorScreenPos(under ? o + ImVec2(0, 56) : o + ImVec2(iw - bw, -1));
      ImGui::PushID(id.c_str());
      if (secondaryButton((label + "###find").c_str(), "mic", under ? iw : bw)) f.placing = id, startPlacement(a, id, r, true);
      ImGui::PopID();
      if (under) h = 56 + 47;
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy({iw, h + (i + 1 < f.chosen.size() ? 10.0f : 0.0f)});
  }
  endCard();
  ImGui::Dummy({0, 8});
  centred(tr("The mic turns on only when you press Play on each piece, and you can stop the test any time."), SemiBold, 14, p.muted, w);
}

void doneStep(App& a, float w) {
  const Palette& p = pal();
  const bool rated = f.rating == 1;
  ImGui::Dummy({0, ui::narrow() ? 0.0f : 16.0f});
  hero("check", w);
  heading(tr("You're all set!"), rated ? tr("Here's where you start. Play songs to climb.") : tr("Your songs are waiting. Have fun!"), w);
  beginCard("summary", {w, 0});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float iw = ImGui::GetContentRegionAvail().x;
  for (size_t i = 0; i < f.chosen.size(); i++) {
    const std::string& id = f.chosen[i];
    const auto in = findInstrument(id, a.set.whistle, a.set.harp);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    if (i) dl->AddLine(o - ImVec2(0, 6), o + ImVec2(iw, -6), col(p.line));
    dl->AddRectFilled(o, o + ImVec2(44, 44), col(p.raised), ui::radiusSmall);
    drawIcon(dl, in ? instrumentIcon(*in) : "music", o + ImVec2(22, 22), 24, col(p.soft));
    float right = iw;
    const int lv = std::max(0, f.level[id]);
    if (rated) {  // the starting rank, or the rating it already has
      auto it = a.progress.ratings.find(id);
      const double r = it != a.progress.ratings.end() ? it->second.r : startRating(lv).r;
      const Rank rk = rank(r);
      const std::string num = std::to_string((int)std::lround(r));
      const float nw = font(Black)->CalcTextSizeA(22, FLT_MAX, 0, num.c_str()).x, kw = font(Black)->CalcTextSizeA(13, FLT_MAX, 0, rk.name.c_str()).x;
      right = iw - std::max(nw, kw);
      dl->AddText(font(Black), 22, o + ImVec2(iw - nw, 0), col(p.text), num.c_str());
      dl->AddText(font(Black), 13, o + ImVec2(iw - kw, 27), col(rankColor(rk.index)), rk.name.c_str());
    }
    dl->PushClipRect(o, o + ImVec2(right - 8, 44), true);
    dl->AddText(font(Black), 17, o + ImVec2(58, 1), col(p.text), (in ? instName(*in) : id).c_str());
    if (f.level[id] >= 0) dl->AddText(font(ExtraBold), 13, o + ImVec2(58, 24), col(p.muted), confidenceName(lv));
    dl->PopClipRect();
    ImGui::Dummy({iw, i + 1 < f.chosen.size() ? 56.0f : 40.0f});
  }
  endCard();
}

// The steps in a row of pills over the screen: done and current in green.
void stepPills(int step, float x, float y) {
  const Palette& p = pal();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  for (int s = Welcome; s <= Done; s++) {
    if (s == FindLevel && !hasFindLevel()) continue;
    const float pw = s == step ? 36 : 14;
    dl->AddRectFilled({x, y}, {x + pw, y + 10}, col(s <= step ? p.go : p.line), 5);
    x += pw + 6;
  }
}
}  // namespace

const char* confidenceName(int level) {
  switch (std::clamp(level, 0, 3)) {
    case 0: return tr("Just starting");
    case 1: return tr("I know the basics");
    case 2: return tr("I play songs comfortably");
    default: return tr("I'm advanced");
  }
}

void openOnboarding(App& a, const std::string& step) {
  a.set.onboarded = a.saved.onboarded = false;
  start(a);
  const auto it = std::find(std::begin(WORDS), std::end(WORDS), step);
  f.step = it == std::end(WORDS) ? Welcome : int(it - std::begin(WORDS));
  if (f.step > Level)  // the later screens with the earlier answers given, so they show something
    for (auto& [id, l] : f.level) l = 1;
}

void onboarding(App& a) {
  if (a.set.onboarded) { f.shown = false; return; }
  if (a.place.on) return;  // Find my level's excerpts are on the Practice page; the answers wait in `f`
  if (!f.shown) start(a);  // a first launch, or after Delete all my data
  if (!f.placing.empty()) {  // back from Find my level (Done or Skip): on to the next screen once every instrument has a level
    if (a.place.saved) f.placed.insert(f.placing);
    f.placing.clear();
    f.focus = true;
    if (std::all_of(f.chosen.begin(), f.chosen.end(), [](auto& id) { return f.placed.count(id); })) f.step = move(f.step, 1);
  }
  const Palette& p = pal();
  const ImGuiIO& io = ImGui::GetIO();
  const bool phone = ui::narrow();
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize(io.DisplaySize);
  if (f.focus) ImGui::SetNextWindowFocus(), f.focus = false;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, phone ? ImVec2(16, 16) : ImVec2(32, 24));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
  ImGui::Begin("###onboarding", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::PopStyleVar(2);
  const float avail = ImGui::GetContentRegionAvail().x, w = std::min(avail, 720.0f), left = (avail - w) / 2;
  const ImVec2 top = ImGui::GetCursorScreenPos() + ImVec2(left, 0);

  // top: the step pills, Skip at the right (not on Done, whose button finishes)
  stepPills(f.step, top.x, top.y + 17);
  if (f.step != Done) {
    const char* skip = tr("Skip");
    const float sw = font(ExtraBold)->CalcTextSizeA(15, FLT_MAX, 0, skip).x + 24;
    ImGui::SetCursorScreenPos({top.x + w - sw, top.y});
    if (ImGui::InvisibleButton("##skip", {sw, ui::touch})) finish(a, true);
    ImGui::SetItemTooltip("%s", tr("Keep things as they are, without a skill rating. Settings has it all later."));
    const ImU32 c = ImGui::IsItemHovered() ? p.text : p.muted;
    ImGui::GetWindowDrawList()->AddText(font(ExtraBold), 15, {top.x + w - sw + 12, top.y + ui::touch / 2 - 10}, col(c), skip);
  }

  // the screen, scrolling between the top and the buttons
  const float footH = 52 + 5 + (phone ? 12 : 20);
  ImGui::SetCursorScreenPos({top.x - left, top.y + ui::touch + (phone ? 8 : 16)});
  ImGui::BeginChild(WORDS[f.step], {avail, -footH});
  if (left > 0) ImGui::Indent(left);  // Indent(0) would indent by the default spacing
  ImGui::Dummy({0, 4});
  const float cw = std::min(w, ImGui::GetContentRegionAvail().x - left);  // less a scrollbar
  switch (f.step) {
    case Welcome: welcomeStep(a, cw); break;
    case Instruments: instrumentsStep(a, cw); break;
    case Level: levelStep(a, cw); break;
    case OptIn: ratingStep(a, cw); break;
    case FindLevel: findLevelStep(a, cw); break;
    case Done: doneStep(a, cw); break;
  }
  ImGui::Dummy({0, 12});
  if (left > 0) ImGui::Unindent(left);
  ImGui::EndChild();

  // bottom: Back, and the screen's button
  const float y = ImGui::GetWindowPos().y + io.DisplaySize.y - ImGui::GetStyle().WindowPadding.y - 57;
  const float bw = phone ? (w - 12) / 2 : 180;
  if (f.step != Welcome) {
    ImGui::SetCursorScreenPos({top.x, y + 4});
    if (secondaryButton(L("Back").c_str(), nullptr, bw)) f.step = move(f.step, -1);
  }
  bool ready = true;
  if (f.step == Instruments) ready = !f.chosen.empty();
  if (f.step == Level) ready = std::all_of(f.chosen.begin(), f.chosen.end(), [](auto& id) { return f.level[id] >= 0; });
  if (f.step == OptIn) ready = f.rating >= 0;
  const std::string next = std::string(f.step == Welcome ? tr("Let's go") : f.step == Done ? tr("Start playing") : tr("Next")) + "###next";
  ImGui::SetCursorScreenPos({top.x + w - (f.step == Welcome && phone ? w : bw), y});
  ImGui::BeginDisabled(!ready);
  if (primaryButton(next.c_str(), nullptr, f.step == Welcome && phone ? w : bw)) {
    if (f.step == Done) finish(a, false);
    else f.step = move(f.step, 1);
  }
  ImGui::EndDisabled();
  ImGui::End();
}
