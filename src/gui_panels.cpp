// The Songs page (the song list and the song's details), the selected note's panel (shown on Practice) and the
// open song (open, poll, editSong). Reloads automatically when the agent (john-mcp) changes a song.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <algorithm>
#include <climits>
#include <imgui_internal.h>  // RenderTextEllipsis
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

// "Written for": the song's instrument, or "<name> (deleted)" when it was a custom instrument that no longer exists.
static std::string deletedName(const Song& s) { return findInstrument(s.instrument, s.whistle, s.harp) ? "" : s.instrumentName; }
static std::string writtenFor(const Instrument& in, const std::string& deleted) {
  return deleted.empty() ? instName(in) : trf("%s (deleted)", deleted.c_str());
}

fs::path songPath(const std::string& id) { return dataDir() / "songs" / (id + ".json"); }

void practice(App& a, const std::string& id) {
  if (id != a.current || !a.song) { a.sel = -1; open(a, id); }
  a.page = Screen::Practice;
  if (a.song) {  // Home's recent songs
    songOpened(a.progress, id);
    try { saveProgress(a.progress); } catch (const std::exception&) {}  // e.g. the folder is read-only: kept in memory
  }
}

void open(App& a, const std::string& id) {
  if (id != a.current) a.sel = -1;
  a.cursor = -1;
  a.song = loadSong(id);
  a.track = a.song ? loadTrack(id) : std::nullopt;
  a.current = a.song ? id : "";
  std::error_code ec;
  a.songMtime = fs::last_write_time(songPath(id), ec);
  if (!a.song || a.sel >= (int)a.song->events.size()) a.sel = -1;
  snprintf(a.comment, sizeof a.comment, "%s", a.sel >= 0 ? songText(*a.song, a.song->events[a.sel].comment).c_str() : "");
}

// Apply a user edit to the selected note on top of the latest file, so concurrent agent edits are not lost.
template <class F> static void editSong(App& a, F f) {
  std::error_code ec;
  if (fs::last_write_time(songPath(a.current), ec) != a.songMtime) open(a, a.current);
  if (!a.song) return;
  f(*a.song);
  try {
    saveSong(*a.song);
  } catch (const std::exception&) {
    return;  // next poll reloads whatever is on disk
  }
  a.songMtime = fs::last_write_time(songPath(a.current), ec);
}

template <class F> static void editSelected(App& a, F f) {
  editSong(a, [&](Song& s) {
    if (a.sel >= 0 && a.sel < (int)s.events.size() && s.events[a.sel].kind == Kind::Note) f(s.events[a.sel]);
  });
}

void poll(App& a) {
  const std::string mine = a.set.instrument + " " + a.set.whistle + " " + a.set.harp;
  if (mine != a.playFor) {  // judge every song again for the new instrument
    a.playFor = mine;
    for (auto& [id, m] : a.meta) m.mtime = {};
    a.lastPoll = -10;
  }
  if (ImGui::GetTime() - a.lastPoll < 0.5) return;
  a.lastPoll = ImGui::GetTime();
  a.ids = listSongs();
  a.techs = loadTechniques();
  reloadInstruments();  // the agent may have defined or deleted one (define_instrument)
  if (auto cat = instruments(); cat != a.catalog) {
    a.catalog = cat;
    for (auto& [id, m] : a.meta) m.mtime = {};  // judged again below
    // delete_instrument also took it out of settings.json (My instruments, maybe the one being practised): take that
    // over, or our stale copy would be written back with the next setting changed here
    const Settings disk = loadSettings();
    auto mine = [](auto& s) { return std::tie(s.instruments, s.instrument, s.whistle, s.harp); };
    if (mine(disk) != mine(a.saved)) mine(a.set) = mine(a.saved) = mine(disk);
  }
  std::error_code ec;
  std::string newest;
  fs::file_time_type newestT{};
  for (auto& id : a.ids) {
    auto t = fs::last_write_time(songPath(id), ec);
    if (!ec && t > newestT) { newestT = t; newest = id; }
    auto& m = a.meta[id];
    if (!ec && m.mtime != t) {
      auto s = loadSong(id);
      Instrument in = instrumentOf(s.value_or(Song{}));
      m = {t, s ? s->folder : "", s && !s->title.empty() ? songText(*s, s->title) : id, in, s ? deletedName(*s) : "",
           s ? playability(*s, myInstrument(a.set)) : Playability{}, s ? s->key : Key{}, s ? s->meter : "",
           s ? s->tempo : 0, s ? songRating(*s, myInstrument(a.set)) : 0};  // an unreadable file stays listed
    }
  }
  std::erase_if(a.meta, [&](auto& kv) { return std::find(a.ids.begin(), a.ids.end(), kv.first) == a.ids.end(); });
  if (a.follow && !newest.empty() && newestT > a.newestSeen && newest != a.current) open(a, newest);  // follow the agent
  a.newestSeen = std::max(a.newestSeen, newestT);
  if (!a.current.empty()) {
    auto t = fs::last_write_time(songPath(a.current), ec);
    if (ec) { a.song.reset(); a.current.clear(); }
    else if (t != a.songMtime) open(a, a.current);
  }
}

// Practice's Techniques card: the selected note's techniques and comment.
void noteDetails(App& a) {
  Song& s = *a.song;
  const Instrument me = myInstrument(a.set);
  const bool whistle = me.hints && a.set.hints;
  if (a.sel >= 0 && a.sel < (int)s.events.size() && s.events[a.sel].kind == Kind::Note) {
    Event& e = s.events[a.sel];
    ImGui::Text(tr("Note #%d: %s, %s"), a.sel, noteName(spell(s.key, e.midi)).c_str(), durationName(e).c_str());
    if (whistle) ImGui::Text(tr("Fingering: %s"), fingeringText(finger(me.key, e.midi)).c_str());
    else if (!me.plays(e.midi)) ImGui::TextColored({1, 0.4f, 0.4f, 1}, tr("Out of range for the %s"), instName(me).c_str());
    for (auto& t : a.techs) {
      bool on = std::find(e.techniques.begin(), e.techniques.end(), t.id) != e.techniques.end();
      if (ImGui::Checkbox((t.symbol + "  " + t.name + "###" + t.id).c_str(), &on)) {
        editSelected(a, [&](Event& n) {
          n.techniques.erase(std::remove(n.techniques.begin(), n.techniques.end(), t.id), n.techniques.end());
          if (on) n.techniques.push_back(t.id);
        });
        break;  // the song may have been reloaded; redraw next frame
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t.description.c_str());
    }
    ImGui::InputTextMultiline("##comment", a.comment, sizeof a.comment, {-1, ImGui::GetTextLineHeight() * 4});
    // unchanged box = the translation it was filled with: don't overwrite the English with it
    if (ImGui::Button(L("Save comment").c_str()) && a.comment != songText(s, e.comment))
      editSelected(a, [&](Event& n) { n.comment = a.comment; });
  } else {
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", tr("Click a note to see and edit its techniques."));
    ImGui::PopTextWrapPos();
  }
}

// ---------------- the Songs page (mockup Songs, #24) ----------------
static const char* const INTERVALS[] = {"", "a half step", "one step", "a minor third", "a major third", "a fourth", "a tritone",
                                        "a fifth", "a minor sixth", "a major sixth", "a minor seventh", "a major seventh"};

// Tracked-caps labels: ASCII and Latin-1 letters (à..þ), enough for English and Portuguese.
static std::string caps(std::string s) {
  for (size_t i = 0; i < s.size(); i++) {
    const unsigned char c = s[i], n = i + 1 < s.size() ? s[i + 1] : 0;
    if (c >= 'a' && c <= 'z') s[i] = char(c - 32);
    else if (c == 0xC3 && n >= 0xA0 && n <= 0xBE && n != 0xB7) s[++i] = char(n - 0x20);
  }
  return s;
}
static std::string lower(std::string s) {
  for (auto& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

// "In D, one step up": the key a song fits my instrument in, and how far that is. A major key is named by its tonic.
static std::string fitKey(const Key& k) { return k.mode == "maj" ? tonicName(k) : keyName(k); }
static std::string fitShort(const Playability& p) {
  if (p.verdict == Playability::AsWritten) return tr("Plays as written");
  if (p.verdict == Playability::NoFit) return tr("Doesn't fit");
  const int n = std::abs(p.shift);
  const std::string key = fitKey(p.key);
  if (n == 12) return p.shift > 0 ? tr("An octave up") : tr("An octave down");
  if (n > 12 || n == 0) return p.shift > 0 ? trf("In %s, %d semitones up", key.c_str(), n) : trf("In %s, %d semitones down", key.c_str(), n);
  return p.shift > 0 ? trf("In %s, %s up", key.c_str(), tr(INTERVALS[n])) : trf("In %s, %s down", key.c_str(), tr(INTERVALS[n]));
}

// The fit badge's and the fit box's colours and icon
struct FitLook { ImU32 bg, ink; const char* icon; };
static FitLook fitLook(Playability::Verdict v) {
  const Palette& p = pal();
  if (v == Playability::AsWritten) return {mix(p.goTint, p.go, 0.15f), p.goSoft, "check"};
  if (v == Playability::OtherKey) return {p.infoTint, p.info, "arrow-up-right"};
  return {p.line, p.soft, "x"};
}

// My skill rating on the instrument I play, when the rating is on and it has one (#134); else nothing is shown
static std::optional<double> myRating(const App& a) {
  if (!a.set.rating) return std::nullopt;
  const auto it = a.progress.ratings.find(a.set.instrument);
  return it == a.progress.ratings.end() ? std::nullopt : std::optional(it->second.r);
}

// The challenge tag's colours: Easy for you muted, Your level green, Challenge blue, Too hard orange
static FitLook challengeLook(Challenge c) {
  const Palette& p = pal();
  if (c == Challenge::Easy) return {p.line, p.soft, nullptr};
  if (c == Challenge::Level) return {mix(p.goTint, p.go, 0.15f), p.goSoft, nullptr};
  if (c == Challenge::Stretch) return {p.infoTint, p.info, nullptr};
  return {mix(p.panel, p.octave, 0.2f), p.octave, nullptr};
}

static ImU32 levelColor(const std::string& folder) {
  const Palette& p = pal();
  return folder == "Lessons" ? p.gold : folder == "Beginner" ? p.goSoft : folder == "Intermediate" ? p.info
       : folder == "Advanced" ? p.octave : p.muted;
}
static const char* folderName(const std::string& f) { return f.empty() ? tr("Unsorted") : tr(f.c_str()); }

// The row's last-played column: nothing for a song never played (its ring already says New)
static std::string playedWhen(const SongProgress& sp, int now) {
  if (sp.lastPlayed.empty()) return "";
  const int d = now - dayNumber(sp.lastPlayed);
  return d <= 0 ? tr("Played today") : d == 1 ? tr("Played yesterday") : trf("Played %d days ago", d);
}

static std::string lastPlayed(const SongProgress& sp, int now) {
  if (sp.lastPlayed.empty()) return tr("Never");
  const int d = now - dayNumber(sp.lastPlayed);
  return d <= 0 ? tr("Today") : d == 1 ? tr("Yesterday") : trf("%d days ago", d);
}

// Text in a box, cut with "..." when it doesn't fit
static void textIn(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, float maxX, ImU32 c, const std::string& t) {
  ImGui::PushFont(f, size);
  ImGui::PushStyleColor(ImGuiCol_Text, c);
  ImGui::RenderTextEllipsis(dl, pos, {maxX, pos.y + size * 1.4f}, maxX, t.c_str(), nullptr, nullptr);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

static float badgeWidth(const std::string& t) { return font(Black)->CalcTextSizeA(12, FLT_MAX, 0, t.c_str()).x + 40; }
static void badge(ImDrawList* dl, ImVec2 o, const std::string& t, const FitLook& look) {  // a 28 px pill, o = top left
  dl->AddRectFilled(o, {o.x + badgeWidth(t), o.y + 28}, look.bg, 14);
  drawIcon(dl, look.icon, {o.x + 17, o.y + 14}, 14, look.ink);
  const ImVec2 ts = font(Black)->CalcTextSizeA(12, FLT_MAX, 0, t.c_str());
  dl->AddText(font(Black), 12, {o.x + 30, o.y + 14 - ts.y / 2}, look.ink, t.c_str());
}

// The best score as a ring, "New" when never played
static void scoreRing(ImDrawList* dl, ImVec2 c, const SongProgress& sp) {
  const Palette& p = pal();
  const float r = 19.5f, pi = 3.14159265f;
  dl->AddCircle(c, r, p.line, 40, 5);
  if (sp.plays && sp.best > 0) {
    dl->PathArcTo(c, r, -pi / 2, -pi / 2 + 2 * pi * std::min(sp.best, 100) / 100, 40);
    dl->PathStroke(p.go, 5.0f);
  }
  const std::string t = sp.plays ? std::to_string(sp.best) + "%" : tr("New");
  ImFont* f = font(sp.plays ? Black : ExtraBold);
  const float fs = sp.plays ? 11 : 10;
  const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
  dl->AddText(f, fs, {c.x - ts.x / 2, c.y - ts.y / 2}, sp.plays ? p.text : p.muted, t.c_str());
}

// A row's tooltip: the whole title, what it was written for and how it fits my instrument
static std::string fitTooltip(const App::Meta& m, const std::string& mine) {
  const std::string fit = m.play.verdict == Playability::AsWritten ? trf("Fits your %s as written", mine.c_str())
                        : m.play.verdict == Playability::OtherKey  ? trf("Fits your %s transposed (%s): open it to transpose in one click", mine.c_str(), fitShort(m.play).c_str())
                        : m.play.cost.out ? trf("Doesn't fit your %s: %d notes out of range at best", mine.c_str(), m.play.cost.out)
                                          : trf("Doesn't fit your %s: too many hard notes in every key", mine.c_str());
  return m.title + "\n" + trf("Written for %s", writtenFor(m.in, m.deleted).c_str()) + "\n" + fit;
}

// One song: score ring, title and facts, fit badge, last played. A click selects it, a double-click opens it in Practice.
// reveal: scroll to it if it is out of sight (selected elsewhere: Follow agent, Home, a snapshot).
static void songRow(App& a, const std::string& id, const std::string& mine, int now, bool reveal) {
  const Palette& p = pal();
  const App::Meta& m = a.meta[id];
  const SongProgress sp = songProgress(a.progress, id, a.set.instrument);
  const float w = ImGui::GetContentRegionAvail().x, h = 60, pad = 14;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::PushID(id.c_str());
  const bool pressed = ImGui::InvisibleButton("row", {w, h}), hovered = ImGui::IsItemHovered(), on = id == a.current;
  const bool visible = ImGui::IsItemVisible();
  if (on && reveal && !ImGui::GetCurrentWindow()->ClipRect.Contains(ImRect(o, o + ImVec2(w, h)))) ImGui::SetScrollHereY(0.5f);
  if (hovered) ImGui::SetTooltip("%s", fitTooltip(m, mine).c_str());
  ImGui::PopID();
  if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { practice(a, id); return; }
  if (pressed && !on) { a.sel = -1; open(a, id); }
  if (!visible) return;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, {o.x + w, o.y + h}, on ? p.goTint : hovered ? p.raised : p.panel, ui::radius);
  if (on) dl->AddRect(o + ImVec2(1, 1), {o.x + w - 1, o.y + h - 1}, p.go, ui::radius, 2.0f);
  scoreRing(dl, {o.x + pad + 22, o.y + h / 2}, sp);
  // narrow rows (#24 phase 2): no last played under 520 px, the fit badge as its icon only under 420 px
  const std::string last = playedWhen(sp, now), fit = fitShort(m.play);
  const bool showLast = w >= 520, iconOnly = w < 420;
  const float lastX = showLast ? o.x + w - pad - 128 : o.x + w, bx = lastX - pad - (iconOnly ? 28 : badgeWidth(fit));
  ImFont* fx = font(ExtraBold);
  const ImVec2 ls = fx->CalcTextSizeA(13, FLT_MAX, 0, last.c_str());
  if (showLast) dl->AddText(fx, 13, {o.x + w - pad - ls.x, o.y + (h - ls.y) / 2}, p.muted, last.c_str());
  const FitLook look = fitLook(m.play.verdict);
  if (iconOnly) dl->AddCircleFilled({bx + 14, o.y + h / 2}, 14, look.bg), drawIcon(dl, look.icon, {bx + 14, o.y + h / 2}, 14, look.ink);
  else badge(dl, {bx, o.y + (h - 28) / 2}, fit, look);
  std::string facts = keyName(m.key) + " · " + m.meter;
  if (m.tempo) facts += " · " + trf("%d bpm", m.tempo);
  facts += " · " + trf("written for %s", writtenFor(m.in, m.deleted).c_str());
  const float tx = o.x + pad + 44 + pad, tMax = bx - pad;
  textIn(dl, font(Black), 16, {tx, o.y + 9}, tMax, p.text, m.title);
  float fx0 = tx;  // the rating (#134): the challenge tag starts the facts line, then the song's rating (not on phones)
  if (const auto me = myRating(a); me && m.rating > 0) {
    const Challenge c = challenge(*me, m.rating);
    const FitLook look = challengeLook(c);
    const std::string tag = challengeName(c);
    const ImVec2 ts = font(Black)->CalcTextSizeA(11, FLT_MAX, 0, tag.c_str());
    dl->AddRectFilled({tx, o.y + 33}, {tx + ts.x + 16, o.y + 51}, look.bg, 9);
    dl->AddText(font(Black), 11, {tx + 8, o.y + 42 - ts.y / 2}, look.ink, tag.c_str());
    fx0 = tx + ts.x + 16 + 8;
    if (!iconOnly) facts = std::to_string(m.rating) + " · " + facts;
  }
  textIn(dl, fx, 13, {fx0, o.y + 33}, tMax, p.muted, facts);
}

// After the first item of a row: the next one goes beside it if it fits, else on a new row.
static void flow(float w, float gap = 10) {
  ImGui::SameLine(0, gap);
  if (ImGui::GetContentRegionAvail().x < w) ImGui::NewLine();
}

static char gSearch[128] = "";
static std::optional<std::string> gLevel;  // the level chip picked (a folder); nullopt = All levels
static int gSort = 0;                      // Level, Recently played, Best score, Title; with the rating: easiest, hardest
static bool gForYou = false;               // For you (#134): Your level and Challenge songs, nearest to my rating first

static float switcherWidth(const std::string& name) {
  const float label = font(ExtraBold)->CalcTextSizeA(11, FLT_MAX, 0, tr("PLAYING ON")).x;
  return 50 + std::max(label, font(Black)->CalcTextSizeA(15, FLT_MAX, 0, name.c_str()).x) + 38;
}

const char* instrumentIcon(const Instrument& in) {
  if (in.voice) return "mic-vocal";
  if (in.id == "guitar" || in.id == "electric-guitar") return "guitar";
  if (in.id == "piano") return "piano";
  return "music";
}

// "Playing on": the instrument being practised (Settings::instrument), picked from my instruments (Settings::instruments).
// The popup says how many songs fit each one, judged when it opens.
void instrumentSwitcher(App& a) {
  const Palette& p = pal();
  const Instrument me = myInstrument(a.set);
  const std::string name = instName(me);
  const float w = switcherWidth(name), h = 46, drop = 3;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton("##playingOn", {w, h + drop});
  const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
  if (hovered) ImGui::SetTooltip("%s", trf("Playing on %s. Change instrument", name.c_str()).c_str());
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 f = o + ImVec2(0, held ? drop : 0);
  if (!held) dl->AddRectFilled(f + ImVec2(0, drop), f + ImVec2(w, h + drop), p.raisedShadow, ui::radius);
  dl->AddRectFilled(f, f + ImVec2(w, h), hovered ? mix(p.raised, p.text, 0.08f) : p.raised, ui::radius);
  dl->AddRectFilled(f + ImVec2(8, 7), f + ImVec2(40, 39), p.goTint, 9);
  drawIcon(dl, instrumentIcon(me), f + ImVec2(24, 23), 20, p.goSoft);
  dl->AddText(font(ExtraBold), 11, f + ImVec2(50, 6), p.muted, tr("PLAYING ON"));
  dl->AddText(font(Black), 15, f + ImVec2(50, 20), p.text, name.c_str());
  drawIcon(dl, "chevron-down", f + ImVec2(w - 20, 23), 16, p.text);

  static std::map<std::string, std::pair<int, int>> fits;  // instrument id -> songs that fit it, songs
  if (pressed || a.switcherOpen) {
    a.switcherOpen = false;
    ImGui::OpenPopup("instruments");
    std::vector<Song> songs;
    for (auto& id : a.ids) if (auto s = loadSong(id)) songs.push_back(std::move(*s));
    fits.clear();
    for (auto& id : a.set.instruments)
      if (auto in = findInstrument(id, a.set.whistle, a.set.harp)) {
        int n = 0;
        for (auto& s : songs) n += playability(s, *in).verdict != Playability::NoFit;
        fits[id] = {n, (int)songs.size()};
      }
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float pw = std::min(290.0f, vp->Size.x - 16);  // under the button, right-aligned if there's room; inside the window
  const bool right = o.x + w - pw >= vp->Pos.x + (ui::narrow() ? 8 : ui::rail);
  ImGui::SetNextWindowPos({right ? o.x + w : std::min(o.x, vp->Pos.x + vp->Size.x - 8 - pw), o.y + h + drop + 8}, ImGuiCond_Always, {right ? 1.0f : 0.0f, 0});
  ImGui::SetNextWindowSize({pw, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6, 6});
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14);
  const bool open = ImGui::BeginPopup("instruments");
  ImGui::PopStyleVar(2);
  if (!open) return;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 2});
  const float x0 = ImGui::GetCursorPosX();
  ImGui::SetCursorPos(ImGui::GetCursorPos() + ImVec2(10, 6));
  sectionLabel(caps(tr("My instruments")).c_str());
  ImGui::SetCursorPosX(x0);
  dl = ImGui::GetWindowDrawList();
  const float iw = ImGui::GetContentRegionAvail().x;
  for (auto& id : a.set.instruments) {
    const auto in = findInstrument(id, a.set.whistle, a.set.harp);
    if (!in) continue;  // a custom one that was deleted
    const bool on = id == a.set.instrument;
    const ImVec2 r = ImGui::GetCursorScreenPos();
    ImGui::PushID(id.c_str());
    const bool pick = ImGui::InvisibleButton("pick", {iw, 54}), hov = ImGui::IsItemHovered();
    ImGui::PopID();
    if (on || hov) dl->AddRectFilled(r, r + ImVec2(iw, 54), on ? p.raised : mix(p.panel, p.text, 0.06f), ui::radiusSmall);
    dl->AddRectFilled(r + ImVec2(10, 9), r + ImVec2(46, 45), on ? p.goTint : p.ground, ui::radiusSmall);
    drawIcon(dl, instrumentIcon(*in), r + ImVec2(28, 27), 20, on ? p.goSoft : p.soft);
    dl->AddText(font(Black), 15, r + ImVec2(58, 8), p.text, instName(*in).c_str());
    if (auto it = fits.find(id); it != fits.end())
      dl->AddText(font(ExtraBold), 12, r + ImVec2(58, 29), p.muted, trf("%d of %d songs fit", it->second.first, it->second.second).c_str());
    if (on) drawIcon(dl, "check", r + ImVec2(iw - 20, 27), 18, p.go);
    if (pick) { a.set.instrument = id; ImGui::CloseCurrentPopup(); }  // the whistle and harp keys stay Settings' keys
  }
  const ImVec2 r = ImGui::GetCursorScreenPos() + ImVec2(0, 4);
  dl->AddLine(r, r + ImVec2(iw, 0), p.line);
  ImGui::SetCursorScreenPos(r + ImVec2(0, 1));
  const bool edit = ImGui::InvisibleButton("##editInstruments", {iw, 44});
  if (ImGui::IsItemHovered()) dl->AddRectFilled(r + ImVec2(0, 1), r + ImVec2(iw, 45), mix(p.panel, p.text, 0.06f), ui::radiusSmall);
  drawIcon(dl, "plus", r + ImVec2(19, 23), 18, p.soft);
  const char* add = tr("Add or edit instruments");
  dl->AddText(font(ExtraBold), 14, r + ImVec2(38, 23 - font(ExtraBold)->CalcTextSizeA(14, FLT_MAX, 0, add).y / 2), p.soft, add);
  if (edit) { a.page = Screen::Settings; ImGui::CloseCurrentPopup(); }
  ImGui::PopStyleVar();
  ImGui::EndPopup();
}

// Edit (the song's pencil button): its folder, what it was written for, the harmonica key and the key it plays in.
static void editFields(App& a) {
  Song& s = *a.song;
  const Instrument inst = instrumentOf(s), me = myInstrument(a.set);
  const std::string written = writtenFor(inst, deletedName(s));
  std::vector<std::string> choices = FOLDERS;
  if (!s.folder.empty() && std::find(choices.begin(), choices.end(), s.folder) == choices.end()) choices.push_back(s.folder);
  choices.push_back("");
  bool edited = false;  // editSong may reload the song or empty a.song: don't use `s` after an edit this frame
  ImGui::SetNextItemWidth(200);
  if (ImGui::BeginCombo(L("Folder").c_str(), folderName(s.folder))) {
    for (auto& f : choices)
      if (ImGui::Selectable(folderName(f), f == s.folder)) {
        std::string pick = f;
        editSong(a, [&](Song& x) { x.folder = pick; });
        edited = true;
        break;
      }
    ImGui::EndCombo();
  }
  if (edited) return;  // redraw from the fresh song next frame
  ImGui::SetNextItemWidth(200);
  if (ImGui::BeginCombo(L("Written for").c_str(), written.c_str(), ImGuiComboFlags_HeightLarge)) {
    for (auto& id : instrumentIds()) {
      std::string pick = id;
      std::string harp = id == "harmonica" && inst.id != "harmonica" ? a.set.harp : s.harp;  // a new harmonica song: Settings' harp
      if (ImGui::Selectable((instName(id, s.whistle, harp) + "###" + id).c_str(), id == s.instrument)) {
        editSong(a, [&](Song& x) {
          if (pick == "harmonica" && x.instrument != "harmonica") x.harp = harp;
          x.instrument = pick;
        });
        edited = true;
        break;
      }
    }
    ImGui::EndCombo();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("The instrument this sheet was written for: its range and fingerings. Your own instrument is in Settings."));
  if (edited) return;
  if (inst.id == "harmonica") {
    ImGui::SetNextItemWidth(200);
    if (ImGui::BeginCombo(L("Harmonica key").c_str(), keyLabel(s.harp).c_str())) {
      for (auto& k : HARP_KEYS)
        if (ImGui::Selectable((keyLabel(k) + "###" + k).c_str(), k == s.harp)) {
          std::string pick = k;
          editSong(a, [&](Song& x) { x.harp = pick; });
          edited = true;
          break;
        }
      ImGui::EndCombo();
    }
    if (edited) return;
  }
  // Play in key: the 12 tonics in the song's mode; the octave follows the instrument (transposeToKey)
  const int cur = tonicPc(s.key), orig = ((cur - s.transposed) % 12 + 12) % 12;
  ImGui::SetNextItemWidth(200);
  if (ImGui::BeginCombo(L("Play in key").c_str(), keyName(s.key).c_str(), ImGuiComboFlags_HeightLargest)) {  // all 12, no scrolling
    for (int pc = 0; pc < 12; pc++) {
      Song k;
      k.key = s.key;
      transpose(k, pc - cur);  // no notes: only the key
      std::string name = pc == orig ? trf("%s (original)", keyName(k.key).c_str()) : keyName(k.key);
      if (ImGui::Selectable((name + "###key" + std::to_string(pc)).c_str(), pc == cur)) {
        const int tonic = pc;
        if (tonic != cur) editSong(a, [&](Song& x) { transposeToKey(x, tonic, instrumentOf(x)); });
        edited = true;
        break;
      }
    }
    ImGui::EndCombo();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Transposes the song and saves it. Pick the original key to get it back."));
  if (edited) return;
  if (me.id == "harmonica") {  // the usual keys for my harp
    Key harp = parseKey(a.set.harp).value_or(Key{0, "maj"}), second{harp.fifths + 1, "maj"};
    ImGui::TextDisabled(tr("1st position: %s  |  2nd position: %s"), tonicName(harp).c_str(), tonicName(second).c_str());
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", tr("1st position plays in the harmonica's key. 2nd position (cross harp), a fifth above, is the usual choice for blues and folk."));
  }
}

// More (the song's ... button): Follow agent and the data folder on the desktop, the desktop app on the web.
static void moreMenu(App& a) {
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 320);
#ifdef __EMSCRIPTEN__
  (void)a;
  if (ImGui::TextLink(L("Get the desktop app").c_str())) emscripten_run_script("window.open('https://github.com/Thinato/john/releases', '_blank')");
  ImGui::TextWrapped("%s", tr("Adds the AI agent (MCP), audio transcription and songs on disk."));
#else
  toggle(L("Follow agent").c_str(), &a.follow);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Switch to a song as soon as the agent changes it"));
  ImGui::TextDisabled("%s", tr("Data folder:"));  // the web keeps songs in the browser (IndexedDB)
  ImGui::TextWrapped("%s", dataDir().string().c_str());
#endif
  ImGui::PopTextWrapPos();
}

// A coloured box with an icon, a bold line and help under it (the fit box)
static void fitBox(const FitLook& look, const std::string& title, const std::string& help) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x, pad = 14, tx = pad + 20 + 10;
  dl->ChannelsSplit(2);  // the text first, then the box behind it, now that its height is known
  dl->ChannelsSetCurrent(1);
  drawIcon(dl, look.icon, o + ImVec2(pad + 10, 12 + 11), 20, look.ink);
  ImGui::SetCursorScreenPos(o + ImVec2(tx, 12));
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - tx - pad);
  ImGui::PushStyleColor(ImGuiCol_Text, look.ink);
  ImGui::BeginGroup();
  ImGui::PushFont(font(Black), 15);
  ImGui::TextWrapped("%s", title.c_str());
  ImGui::PopFont();
  ImGui::PushFont(nullptr, 13);
  ImGui::TextWrapped("%s", help.c_str());
  ImGui::PopFont();
  ImGui::EndGroup();
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  const float bottom = ImGui::GetItemRectMax().y + 12;
  dl->ChannelsSetCurrent(0);
  dl->AddRectFilled(o, {o.x + w, bottom}, look.bg, ui::radius);
  dl->ChannelsMerge();
  ImGui::SetCursorScreenPos({o.x, bottom});
  ImGui::Dummy({w, 0});
}

// The right column: the selected song's level, title, how it fits my instrument, facts, range, scores, notes and the
// call to action (Practice; Edit and More).
static void details(App& a, int now, bool inlined = false) {
  const Palette& p = pal();
  Song& s = *a.song;
  const Instrument me = myInstrument(a.set);
  const std::string mine = instName(me);
  const auto mit = a.meta.find(a.current);
  const Playability play = mit != a.meta.end() ? mit->second.play : Playability{};
  std::error_code ec;  // the verdict is for the file on disk now: an agent edit since the last poll must not be transposed again
  const bool fresh = mit != a.meta.end() && mit->second.mtime == fs::last_write_time(songPath(a.current), ec) && !ec;
  const SongProgress sp = songProgress(a.progress, a.current, a.set.instrument);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float w = ImGui::GetContentRegionAvail().x;

  if (!s.folder.empty()) {
    ImGui::PushFont(font(ExtraBold), 12);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(levelColor(s.folder)), "%s", caps(folderName(s.folder)).c_str());
    ImGui::PopFont();
  }
  ImGui::PushFont(font(Black), 26);
  ImGui::TextWrapped("%s", songText(s, s.title).c_str());
  ImGui::PopFont();
  const std::string written = trf("Written for %s", writtenFor(instrumentOf(s), deletedName(s)).c_str());
  ImGui::PushFont(font(ExtraBold), 13);
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", s.source.empty() ? written.c_str() : (s.source + " · " + trf("written for %s", writtenFor(instrumentOf(s), deletedName(s)).c_str())).c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  // the song's rating against mine (#134): full speed, as the run review rates it
  if (const auto me = myRating(a); me && mit != a.meta.end() && mit->second.rating > 0) {
    const int r = mit->second.rating;
    const Challenge c = challenge(*me, r);
    ImGui::PushFont(font(Black), 15);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(challengeLook(c).ink), "%s", trf("Rating %d · %s", r, challengeName(c).c_str()).c_str());
    ImGui::PopFont();
    ImGui::PushFont(font(ExtraBold), 13);
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextWrapped("%s", trf("About %d%% expected at your level", expectedScore(*me, r)).c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  ImGui::Dummy({0, 4});

  // how it fits my instrument
  std::string title = fitShort(play), help;
  if (play.verdict == Playability::AsWritten) {
    title = trf("Plays as written on your %s", mine.c_str());
    help = play.cost.hard() ? tr("Every note is in range. A few are hard, but fewer than one in ten.") : tr("Every note is in range, with no hard notes.");
  } else if (play.verdict == Playability::OtherKey) {
    const RangeCost c = rangeCost(s, me, 0);
    const std::string why = c.out == 1 ? std::string(tr("1 note is out of range")) : c.out ? trf("%d notes are out of range", c.out)
                                                                                         : std::string(tr("too many notes are hard"));
    help = trf("As written in %s, %s on your %s. The green button moves it for you; Edit, Play in key brings the original back.",
               keyName(s.key).c_str(), why.c_str(), mine.c_str());
  } else {
    title = play.cost.out ? trf("Doesn't fit your %s", mine.c_str()) : trf("Too hard on your %s", mine.c_str());
    help = play.cost.out == 1 ? std::string(tr("1 note stays out of its range in every key."))
         : play.cost.out ? trf("%d notes stay out of its range in every key.", play.cost.out) : std::string(tr("Too many hard notes in every key."));
  }
  fitBox(fitLook(play.verdict), title, help);

  // KEY, TIME, TEMPO
  {
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float bw = (w - 16) / 3, bh = 56;
    const std::string facts[3][2] = {{tr("KEY"), keyName(s.key)}, {tr("TIME"), s.meter},
                                     {tr("TEMPO"), s.tempo ? trf("%d bpm", s.tempo) : std::string("-")}};
    for (int i = 0; i < 3; i++) {
      const ImVec2 b = o + ImVec2(i * (bw + 8), 0);
      dl->AddRectFilled(b, b + ImVec2(bw, bh), p.raised, ui::radius);
      textIn(dl, font(ExtraBold), 11, b + ImVec2(12, 9), b.x + bw - 8, p.muted, facts[i][0]);
      textIn(dl, font(Black), 16, b + ImVec2(12, 25), b.x + bw - 8, p.text, facts[i][1]);
    }
    ImGui::Dummy({w, bh});
  }

  // the song's lowest..highest written note against my instrument's range; what is outside it in red
  int lo = INT_MAX, hi = INT_MIN;
  for (auto& e : s.events) if (e.kind == Kind::Note) lo = std::min(lo, e.midi), hi = std::max(hi, e.midi);
  if (lo <= hi) {
    ImGui::Dummy({0, 2});
    const ImVec2 top = ImGui::GetCursorScreenPos();
    sectionLabel(caps(trf("Range on your %s", mine.c_str())).c_str());
    const std::string range = trf("%s to %s", noteName(spell(s.key, lo)).c_str(), noteName(spell(s.key, hi)).c_str());
    const ImVec2 rs = font(ExtraBold)->CalcTextSizeA(12, FLT_MAX, 0, range.c_str());
    dl->AddText(font(ExtraBold), 12, {top.x + w - rs.x, top.y}, p.soft, range.c_str());
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const int d0 = std::min(lo, me.low), d1 = std::max({hi, me.high, d0 + 1});
    auto x = [&](int n) { return o.x + 5 + (w - 10) * float(n - d0) / float(d1 - d0); };
    dl->AddRectFilled({x(me.low), o.y + 3}, {x(me.high), o.y + 17}, p.line, 7);
    const float a0 = x(std::max(lo, me.low)), a1 = std::max(x(std::min(hi, me.high)), a0 + 8);
    if (lo <= me.high && hi >= me.low) dl->AddRectFilled({a0, o.y + 3}, {a1, o.y + 17}, play.verdict == Playability::NoFit ? p.muted : p.go, 7);
    if (lo < me.low) dl->AddRectFilled({x(lo) - 5, o.y}, {std::max(x(me.low), x(lo) + 5) + 5, o.y + 20}, p.wrong, 5);
    if (hi > me.high) dl->AddRectFilled({std::min(x(me.high), x(hi) - 5) - 5, o.y}, {x(hi) + 5, o.y + 20}, p.wrong, 5);
    const std::string l = noteName(spell(s.key, me.low)), h = noteName(spell(s.key, me.high));
    const float hw = font(ExtraBold)->CalcTextSizeA(11, FLT_MAX, 0, h.c_str()).x;
    dl->AddText(font(ExtraBold), 11, {std::max(o.x, x(me.low) - 5), o.y + 24}, p.muted, l.c_str());
    dl->AddText(font(ExtraBold), 11, {std::min(o.x + w, x(me.high) + 5) - hw, o.y + 24}, p.muted, h.c_str());
    ImGui::Dummy({w, 40});
  }

  // YOUR BEST: the best score, plays, the last scores as bars
  {
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float bh = 86, barsW = sp.last.size() * 16.0f;
    dl->AddRectFilled(o, o + ImVec2(w, bh), p.raised, 14);
    dl->AddText(font(ExtraBold), 12, o + ImVec2(14, 12), p.muted, tr("YOUR BEST"));
    dl->AddText(font(Black), 26, o + ImVec2(14, 27), sp.plays ? p.goSoft : p.soft, sp.plays ? (std::to_string(sp.best) + "%").c_str() : tr("Not played yet"));
    const std::string plays = !sp.plays ? std::string(tr("Play it once to see your progress here"))
                            : sp.plays == 1 ? trf("1 play-through · %s", lastPlayed(sp, now).c_str())
                                            : trf("%d play-throughs · %s", sp.plays, lastPlayed(sp, now).c_str());
    textIn(dl, font(ExtraBold), 12, o + ImVec2(14, 62), o.x + w - 14 - barsW - 8, p.muted, plays);
    for (size_t i = 0; i < sp.last.size(); i++) {
      const float bx = o.x + w - 14 - barsW + i * 16 + 4, top = o.y + bh - 16 - 52 * std::clamp(sp.last[i], 2, 100) / 100.0f;
      dl->AddRectFilled({bx, top}, {bx + 12, o.y + bh - 16}, i + 1 == sp.last.size() ? p.go : mix(p.go, p.raised, 0.55f), 3);
    }
    ImGui::Dummy({w, bh});
  }

  if (!s.notes.empty()) {
    ImGui::PushFont(nullptr, 14);
    ImGui::PushStyleColor(ImGuiCol_Text, p.soft);
    ImGui::TextWrapped("%s", songText(s, s.notes).c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  std::string used;  // the techniques it uses: "Cut 2 · Roll 1"
  for (auto& t : a.techs) {
    int n = 0;
    for (auto& e : s.events) n += (int)std::count(e.techniques.begin(), e.techniques.end(), t.id);
    if (n) used += (used.empty() ? "" : " · ") + t.name + " " + std::to_string(n);
  }
  if (!used.empty()) {
    ImGui::PushFont(font(ExtraBold), 13);
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextWrapped("%s", used.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }

  // the call to action at the bottom: start, practise (in the key it fits), open anyway; Edit, More
  const float ctaH = 57 + 6;  // the button and its drop, and a little room so the card doesn't scroll
  if (inlined) ImGui::Dummy({0, 4});  // under its row in the list: right after the notes
  else ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + 8, ImGui::GetScrollY() + ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y - ctaH));
  const std::string cta = play.verdict == Playability::NoFit ? tr("Open anyway")
                        : play.verdict != Playability::OtherKey ? (sp.plays ? tr("Practise") : tr("Start learning"))
                        : play.shift % 12 ? trf("Practise in %s", fitKey(play.key).c_str())
                        : play.shift > 0  ? tr("Practise an octave up") : tr("Practise an octave down");
  const float iw = ui::touch + 10;
  if (primaryButton((cta + "###cta").c_str(), "play", w - 2 * iw)) {
    const std::string id = a.current;
    if (play.verdict == Playability::OtherKey && fresh) {  // the cached verdict belongs to this file: can't transpose twice
      const int shift = play.shift;
      editSong(a, [&](Song& x) { transpose(x, shift); });
      a.lastPoll = -10;  // judge it again now
    }
    practice(a, id);
    return;  // `s` may be stale
  }
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", play.verdict == Playability::OtherKey ? tr("Transposes the song and saves it. Pick the original key to get it back.")
                                                                  : tr("Open the sheet to play along (or double-click the song)"));
  ImGui::SameLine(0, 10);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4);
  if (iconButton("##edit", "pencil", tr("Edit song"))) ImGui::OpenPopup("editSong");
  ImGui::SameLine(0, 10);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4);
  if (iconButton("##more", "ellipsis", tr("More actions"))) ImGui::OpenPopup("moreSong");
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16, 16});
  if (ImGui::BeginPopup("editSong")) { editFields(a); ImGui::EndPopup(); }
  if (ImGui::BeginPopup("moreSong")) { moreMenu(a); ImGui::EndPopup(); }
  ImGui::PopStyleVar();
}

// Header: title and summary; Playing on, search, Add a song right of it, or under it when there's no room.
static void songsHeader(App& a, int total, int fit, const std::string& mine) {
  const Palette& p = pal();
  const float top = ImGui::GetCursorPosY();
  ImGui::BeginGroup();
  ImGui::PushFont(font(Black), 32);
  ImGui::TextUnformatted(tr("Songs"));
  ImGui::PopFont();
  ImGui::PushFont(nullptr, 15);
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextUnformatted(trf("%d songs · %d play on your %s", total, fit, mine.c_str()).c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::EndGroup();
  const float titleH = ImGui::GetItemRectSize().y;
  const std::string add = L("Add a song");
  const float sw = switcherWidth(mine), aw = font(ExtraBold)->CalcTextSizeA(15, FLT_MAX, 0, tr("Add a song")).x + 23 + ui::touch;
  const float need = sw + 280 + aw + 20 + 1;  // 1: rounding, or Add a song wraps
  ImGui::SameLine(0, 16);
  // beside the title; else one row under it with a narrower search; else (a phone) Playing on and Add a song, then the search
  const bool row = ImGui::GetContentRegionAvail().x >= need;
  if (row) ImGui::SetCursorPos({ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - need, top + (titleH - 49) / 2});
  else ImGui::NewLine();
  const float rowSearch = row ? 280 : ImGui::GetContentRegionAvail().x - sw - aw - 21;
  const bool oneRow = rowSearch >= 160;
  auto search = [&](float w) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {40, 15});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, p.panel);
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##search", tr("Search by title, key or rhythm"), gSearch, sizeof gSearch);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    drawIcon(ImGui::GetWindowDrawList(), "search", ImGui::GetItemRectMin() + ImVec2(21, ImGui::GetItemRectSize().y / 2), 18, p.muted);
  };
  instrumentSwitcher(a);
  if (oneRow) ImGui::SameLine(0, 10), search(std::min(280.0f, rowSearch)), ImGui::SameLine(0, 10);
  else flow(aw);
  if (secondaryButton(add.c_str(), "plus")) a.page = Screen::Import;
  if (!oneRow) search(ImGui::GetContentRegionAvail().x);
}

// Filters: which songs (mine or all), level chips, sort
static void songsFilters(App& a, int total, int fit, const std::string& mine, const std::vector<std::string>& folders) {
  const Palette& p = pal();
  const std::string mineL = trf("Plays on my %s (%d)", mine.c_str(), fit), allL = trf("All songs (%d)", total);
  int which = a.set.allSongs;
  if (segmented("whichSongs", which, {mineL.c_str(), allL.c_str()})) a.set.allSongs = which;
  auto chipW = [](const std::string& t) { return font(ExtraBold)->CalcTextSizeA(13, FLT_MAX, 0, t.c_str(), ImGui::FindRenderedTextEnd(t.c_str())).x + 28; };
  const bool rated = myRating(a).has_value();
  if (!rated) gForYou = false;
  const std::string forYou = L("For you");
  if (rated) {
    flow(chipW(forYou), 14);
    if (chip(forYou.c_str(), gForYou)) gForYou = !gForYou;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Songs at your level and a little above, nearest to your rating first"));
  }
  const std::string allLevels = L("All levels");
  flow(chipW(allLevels), 14);  // For you combines with a level: a group of its own
  if (chip(allLevels.c_str(), !gLevel)) gLevel.reset();
  for (auto& f : folders) {
    const std::string label = std::string(folderName(f)) + "###level:" + f;
    flow(chipW(label), 6);
    if (chip(label.c_str(), gLevel == f)) gLevel = f;
  }
  const char* sorts[] = {tr("Level"), tr("Recently played"), tr("Best score"), tr("Title"), tr("Rating, easiest first"), tr("Rating, hardest first")};
  const int nSorts = rated ? 6 : 4;
  if (gSort >= nSorts) gSort = 0;
  const char* sortL = tr("Sort");
  const float lw = font(ExtraBold)->CalcTextSizeA(13, FLT_MAX, 0, sortL).x, cw = 180;
  flow(lw + 8 + cw, 14);
  if (ImGui::GetContentRegionAvail().x > lw + 8 + cw) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - lw - 8 - cw);
  const float y = ImGui::GetCursorPosY();
  ImGui::PushFont(font(ExtraBold), 13);
  ImGui::SetCursorPosY(y + 12);
  ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(p.muted), "%s", sortL);
  ImGui::PopFont();
  ImGui::SameLine(0, 8);
  ImGui::SetCursorPosY(y + 2);
  ImGui::SetNextItemWidth(cw);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, p.panel);
  if (ImGui::BeginCombo("##sort", sorts[gSort])) {
    for (int i = 0; i < nSorts; i++) if (ImGui::Selectable(sorts[i], gSort == i)) gSort = i;
    ImGui::EndCombo();
  }
  ImGui::PopStyleColor();
}

// The Songs page: header and filters, the songs by level, the selected song's details on the right
void songsPage(App& a) {
  const Palette& p = pal();
  const int now = dayNumber(today());
  const std::string mine = instName(myInstrument(a.set));
  int fit = 0;
  std::vector<std::string> folders;  // the folders that have songs, in FOLDERS order
  for (auto& id : a.ids) {
    const App::Meta& m = a.meta[id];
    fit += m.play.verdict != Playability::NoFit;
    if (std::find(folders.begin(), folders.end(), m.folder) == folders.end()) folders.push_back(m.folder);
  }
  std::sort(folders.begin(), folders.end(), folderBefore);
  if (gLevel && std::find(folders.begin(), folders.end(), *gLevel) == folders.end()) gLevel.reset();

  // narrow windows (ui::stacked()): one column, the selected song's details open under its row
  const bool stacked = ui::stacked();
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float asideW = std::clamp(avail.x * 0.3f, 300.0f, 380.0f), gap = 24;
  ImGui::BeginChild("songsMain", {stacked ? avail.x : avail.x - asideW - gap, avail.y - 6}, 0, ImGuiWindowFlags_NoScrollbar);
  songsHeader(a, (int)a.ids.size(), fit, mine);
  ImGui::Dummy({0, 4});
  songsFilters(a, (int)a.ids.size(), fit, mine, folders);
  ImGui::Dummy({0, 8});

  // the songs shown (mine or all, For you, the level, the search), sorted
  const std::string q = lower(gSearch);
  const auto me = myRating(a);  // songsFilters() turned For you off when there is none
  std::vector<std::string> shown;
  for (auto& id : a.ids) {
    const App::Meta& m = a.meta[id];
    if (!a.set.allSongs && m.play.verdict == Playability::NoFit) continue;
    if (gLevel && m.folder != *gLevel) continue;
    if (gForYou && (m.rating <= 0 || (challenge(*me, m.rating) != Challenge::Level && challenge(*me, m.rating) != Challenge::Stretch))) continue;
    if (!q.empty() && lower(m.title).find(q) == std::string::npos && lower(keyName(m.key)).find(q) == std::string::npos &&
        m.meter.find(q) == std::string::npos) continue;
    shown.push_back(id);
  }
  auto prog = [&](const std::string& id) { return songProgress(a.progress, id, a.set.instrument); };
  auto by = [&](auto less) { std::stable_sort(shown.begin(), shown.end(), less); };
  if (gSort == 0) by([&](auto& x, auto& y) { return folderBefore(a.meta[x].folder, a.meta[y].folder); });
  else if (gSort == 1) by([&](auto& x, auto& y) { return prog(x).lastPlayed > prog(y).lastPlayed; });
  else if (gSort == 2) by([&](auto& x, auto& y) { return prog(x).best > prog(y).best; });
  else if (gSort == 3) by([&](auto& x, auto& y) { return lower(a.meta[x].title) < lower(a.meta[y].title); });
  else by([&](auto& x, auto& y) { return gSort == 4 ? a.meta[x].rating < a.meta[y].rating : a.meta[x].rating > a.meta[y].rating; });
  if (gForYou) by([&](auto& x, auto& y) { return std::abs(a.meta[x].rating - *me) < std::abs(a.meta[y].rating - *me); });
  const bool grouped = gSort == 0 && !gForYou;  // the level headers

  ImGui::BeginChild("rows");
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8, 6});
  for (size_t i = 0; i < shown.size(); i++) {
    const std::string folder = a.meta[shown[i]].folder;
    if (grouped && (i == 0 || a.meta[shown[i - 1]].folder != folder)) {  // a level's header: dot, name, count
      if (i) ImGui::Dummy({0, 10});
      const auto n = std::count_if(shown.begin(), shown.end(), [&](auto& id) { return a.meta[id].folder == folder; });
      const ImVec2 o = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddCircleFilled(o + ImVec2(5, 8), 5, levelColor(folder));
      ImGui::SetCursorScreenPos(o + ImVec2(18, 0));
      sectionLabel((caps(folderName(folder)) + " · " + std::to_string(n)).c_str());
    }
    static std::string revealed;  // the selected song the list last scrolled to
    const bool reveal = shown[i] == a.current && revealed != a.current;
    if (reveal) revealed = a.current;
    songRow(a, shown[i], mine, now, reveal);
    if (a.page != Screen::Songs) break;  // a double-click opened it in Practice
    if (stacked && a.song && shown[i] == a.current) {
      beginCard("details", {ImGui::GetContentRegionAvail().x, 0});
      details(a, now, true);
      endCard();
      if (a.page != Screen::Songs) break;  // its button opened it in Practice
      ImGui::Dummy({0, 4});
    }
  }
  ImGui::PopStyleVar();
  ImGui::PushTextWrapPos(0);
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
#ifdef __EMSCRIPTEN__  // no agent on the web: point to the Import page instead
  if (a.ids.empty()) ImGui::TextWrapped("%s", tr("No songs yet. Add one on the Import page."));
#else
  if (a.ids.empty()) ImGui::TextWrapped("%s", tr("No songs yet. Ask the agent to import one via the john MCP server."));
#endif
  else if (shown.empty() && !a.set.allSongs && !fit) ImGui::TextWrapped("%s", tr("No song fits your instrument. Pick All songs to see every song."));
  else if (shown.empty()) ImGui::TextWrapped("%s", tr("No songs match. Clear the search or pick another level."));
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  ImGui::EndChild();
  ImGui::EndChild();
  if (stacked) return;

  ImGui::SameLine(0, gap);
  beginCard("details", {asideW, avail.y - 6});  // 6: room for the card's drop
  if (a.song) details(a, now);
  else ImGui::TextWrapped("%s", tr("Pick a song on the left to see it here."));
  endCard();
}
