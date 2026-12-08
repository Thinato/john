// The Settings page, the custom instrument editor (#85) and Find my range (#87).
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <algorithm>
#include <array>
#include <cmath>

// none: label for "", or null. ids: the choices, default every instrument (the Sound combo passes SOUNDS).
void instrumentCombo(const char* label, std::string& v, const char* none, const std::string& whistle,
                     const std::vector<std::string>& ids) {
  auto name = [&](const std::string& id) { return id.empty() ? std::string(none) : instName(id, whistle); };
  if (!ImGui::BeginCombo(label, name(v).c_str(), ImGuiComboFlags_HeightLarge)) return;  // every instrument without scrolling
  if (none && ImGui::Selectable(none, v.empty())) v.clear();
  for (auto& id : ids) if (ImGui::Selectable((name(id) + "###" + id).c_str(), v == id)) v = id;
  ImGui::EndCombo();
}

// Practise this instrument; the list of my instruments always holds the practised one.
static void practise(App& a, const std::string& id) {
  a.set.instrument = id;
  if (!std::count(a.set.instruments.begin(), a.set.instruments.end(), id)) a.set.instruments.push_back(id);
}

// The editor for a custom instrument (#85), opened from Settings. Works on a copy (a.editing); Save writes the file.
// Where the instrument editor and Find my range open: at `pos` the first time; in a narrow window (a phone) in its top
// left corner and no wider or taller than it, so nothing is off-screen.
static void floatingWindowPos(ImVec2 pos) {
  const ImVec2 vs = ImGui::GetMainViewport()->Size;
  if (ui::narrow()) ImGui::SetNextWindowPos({8, 8}, ImGuiCond_Always);
  else ImGui::SetNextWindowPos(pos, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints({0, 0}, {vs.x - 16, vs.y - 16});
}

void instrumentEditor(App& a) {
  if (!a.editing) return;
  Instrument& in = *a.editing;
  bool open = true;
  floatingWindowPos({660, 80});  // right of Settings
  ImGui::SetNextWindowBgAlpha(1);
  if (!ImGui::Begin(L("Instrument").c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    if (!open) a.editing.reset();
    return;
  }
  ImGui::PushItemWidth(200);
  ImGui::InputText(L("Name").c_str(), a.editName, sizeof a.editName);
  auto note = [](int m) { return noteName(spell(Key{0, "maj"}, m)); };  // sharps: C#4
  auto noteCombo = [&](const char* label, int& v, int lo, int hi) {
    if (!ImGui::BeginCombo(label, note(v).c_str(), ImGuiComboFlags_HeightLarge)) return;
    for (int m = lo; m <= hi; m++) {
      if (ImGui::Selectable((note(m) + "###n" + std::to_string(m)).c_str(), m == v)) v = m;
      if (m == v) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  };
  // The note table is relative to the bottom note: moving it keeps each note's level where it was on the staff.
  int low = in.low;
  noteCombo(L("Lowest note").c_str(), low, 21, in.high);
  if (low != in.low) {
    std::map<int, NoteLevel> moved;
    for (auto& [at, n] : in.notes) if (in.low + at >= low) moved[in.low + at - low] = n;
    in.notes = moved;
    in.low = low;
  }
  noteCombo(L("Highest note").c_str(), in.high, in.low, 108);
  std::erase_if(in.notes, [&](auto& kv) { return kv.first > in.high - in.low; });
  if (ImGui::BeginCombo(L("Key").c_str(), in.key.empty() ? tr("none") : keyLabel(in.key).c_str())) {
    if (ImGui::Selectable(tr("none"), in.key.empty())) in.key.clear();
    for (auto& k : HARP_KEYS) if (ImGui::Selectable((keyLabel(k) + "###" + k).c_str(), k == in.key)) in.key = k;
    ImGui::EndCombo();
    // a profile that comes in several keys (a copy of the whistle) must list its own key; otherwise it has just this one
    if (!in.keys.empty() && !std::count(in.keys.begin(), in.keys.end(), in.key)) in.keys.clear(), in.keyedName.clear();
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("For instruments made in one key (a C flute): Diatonic marks the notes outside its major scale"));
  const char* octaves[] = {tr("an octave lower than written"), tr("as written"), tr("an octave higher than written")};
  int oct = std::clamp(in.octave, -1, 1) + 1;
  if (ImGui::Combo(L("Sounds").c_str(), &oct, octaves, 3)) in.octave = oct - 1;
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Whistle music is written an octave below how it sounds, guitar music an octave above"));
  instrumentCombo(L("Sound").c_str(), in.sound, nullptr, "D", SOUNDS);
  ImGui::PopItemWidth();

  ImGui::SeparatorText(tr("Notes"));
  if (ImGui::Button(L("Chromatic").c_str())) applyPreset(in, false);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Every note in the range is easy"));
  ImGui::SameLine();
  if (ImGui::Button(L("Diatonic").c_str())) applyPreset(in, true);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Notes outside the major scale of the key (or of the lowest note) are hard"));
  ImGui::TextDisabled("%s", tr("Click a note: easy, hard, impossible."));
  const ImVec4 colors[] = {{0.25f, 0.55f, 0.3f, 1}, {0.75f, 0.5f, 0.15f, 1}, {0.7f, 0.25f, 0.25f, 1}};
  const char* levels[] = {tr("easy"), tr("hard"), tr("impossible")};
  const bool narrow = ui::narrow();  // a phone: half an octave per row, fewer columns below
  for (int m = in.low; m <= in.high; m++) {
    const int at = m - in.low;
    if (at % (narrow ? 6 : 12)) ImGui::SameLine(0, 2);  // one octave per row
    NoteLevel n = in.level(m);
    ImGui::PushStyleColor(ImGuiCol_Button, colors[n.level]);
    if (ImGui::Button((note(m) + "###cell" + std::to_string(at)).c_str(), {ImGui::GetFontSize() * 2.6f, 0})) {
      n.level = NoteLevel::Level((n.level + 1) % 3);
      in.notes[at] = n;  // how and weight stay for when it comes back to hard (toJson drops easy entries)
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s%s", levels[n.level], n.how.empty() ? "" : (" (" + tr(n.how) + ")").c_str());  // NOTE_HOWS in pt-BR/instruments.json
  }

  ImGui::SeparatorText(tr("Techniques it can play"));
  int col = 0;
  for (auto& t : a.techs) {
    bool on = std::count(in.techniques.begin(), in.techniques.end(), t.id) > 0;
    if (col % (narrow ? 2 : 3)) ImGui::SameLine(ImGui::GetStyle().WindowPadding.x + ImGui::GetFontSize() * 10 * (col % (narrow ? 2 : 3)));  // three columns
    col++;
    if (ImGui::Checkbox((t.name + "###tech:" + t.id).c_str(), &on)) {
      std::erase(in.techniques, t.id);
      if (on) in.techniques.push_back(t.id);
    }
  }
  // the others are hidden, or shown and played as one it can play (#86); entries that no longer apply go, and so do
  // ids the catalog doesn't have (a shared profile), which the editor couldn't show and saveInstrument() refuses
  auto known = [&](const std::string& id) { return std::any_of(a.techs.begin(), a.techs.end(), [&](auto& t) { return t.id == id; }); };
  std::erase_if(in.techniques, [&](auto& id) { return !known(id); });
  auto lists = [&](const std::string& id) { return std::count(in.techniques.begin(), in.techniques.end(), id) > 0; };
  std::erase_if(in.instead, [&](auto& kv) { return !known(kv.first) || lists(kv.first) || !lists(kv.second); });
  ImGui::SeparatorText(tr("Played instead"));
  ImGui::TextDisabled("%s", tr("Techniques it can't play are hidden, or shown as one it can."));
  auto techName = [&](const std::string& id) {
    auto it = std::find_if(a.techs.begin(), a.techs.end(), [&](auto& x) { return x.id == id; });
    return it != a.techs.end() ? it->name : id;
  };
  col = 0;
  for (auto& t : a.techs) {
    if (lists(t.id) || !builtinTechnique(t.id) || t.id == "breath") continue;  // custom techniques and breath always show
    if (col % 2 && !narrow) ImGui::SameLine(ImGui::GetStyle().WindowPadding.x + ImGui::GetFontSize() * 15);  // two columns
    col++;
    auto it = in.instead.find(t.id);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    if (ImGui::BeginCombo((t.name + "###instead:" + t.id).c_str(), it == in.instead.end() ? tr("hidden") : techName(it->second).c_str())) {
      if (ImGui::Selectable(tr("hidden"), it == in.instead.end())) in.instead.erase(t.id);
      for (auto& to : in.techniques)
        if (ImGui::Selectable((techName(to) + "###" + to).c_str(), it != in.instead.end() && it->second == to)) in.instead[t.id] = to;
      ImGui::EndCombo();
    }
  }

  ImGui::Separator();
  if (ImGui::Button(L("Save").c_str())) {
    in.name = a.editName;
    if (in.name.empty()) a.editError = tr("Give it a name.");
    else {
      if (a.editingNew) {  // a new id from the name, never one that exists (that would replace a built-in)
        std::string base = slug(in.name), id = base;
        auto ids = instrumentIds();
        for (int n = 2; id.empty() || std::count(ids.begin(), ids.end(), id); n++) id = (base.empty() ? "instrument" : base) + "-" + std::to_string(n);
        in.id = id;
      }
      try {
        saveInstrument(in);
        if (a.editingNew && !std::count(a.set.instruments.begin(), a.set.instruments.end(), in.id)) a.set.instruments.push_back(in.id);  // a new one joins my instruments
        a.editing.reset();
        a.lastPoll = -10;  // judge the songs again now
      } catch (const std::exception& e) {
        a.editError = e.what();
      }
    }
  }
  ImGui::SameLine();
  if (ImGui::Button(L("Cancel").c_str())) a.editing.reset();
  if (a.editing && !a.editingNew && in.custom) {  // deleting asks first, with the number of songs written for it
    static std::string toDelete;
    ImGui::SameLine();
    if (ImGui::Button(L("Delete").c_str())) {
      toDelete = in.id;
      a.deleteSongs = 0;
      for (auto& id : listSongs()) if (auto s = loadSong(id)) a.deleteSongs += s->instrument == in.id;
      ImGui::OpenPopup("###deleteInstrument");
    }
    if (ImGui::BeginPopupModal((tr("Delete instrument") + std::string("###deleteInstrument")).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::Text(tr("Delete \"%s\"?"), in.name.c_str());
      if (in.builtin) ImGui::TextUnformatted(tr("John's own instrument with this name comes back."));
      else ImGui::Text(tr("%d songs are written for it. They keep their notes and show it as deleted."), a.deleteSongs);
      if (ImGui::Button(L("Delete").c_str())) {
        deleteInstrument(toDelete);
        if (!findInstrument(toDelete)) std::erase(a.set.instruments, toDelete);  // gone, not just back to John's own
        if (a.set.instrument == toDelete && !findInstrument(toDelete)) a.set.instrument = "whistle", a.set.whistle = "D";
        practise(a, a.set.instrument);  // keeps the list non-empty and holding the practised one
        a.editing.reset();
        a.lastPoll = -10;
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button(L("Cancel").c_str())) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
  }
  if (!a.editError.empty()) ImGui::TextColored({1, 0.4f, 0.4f, 1}, "%s", a.editError.c_str());
  ImGui::End();
  if (!open) a.editing.reset();
}

// ---------------- the Settings page (#24): a list of sections on the left, the chosen one on the right ----------------
static ImU32 col(ImU32 c) { return ImGui::GetColorU32(c); }  // with the style's alpha: faded inside BeginDisabled()

static constexpr float PI_ = 3.14159265f;

// A dashed rounded rectangle (ImGui has no dashed lines): the "add" affordances.
static void dashedRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c, float r) {
  const float dash = 6, gap = 5;
  auto line = [&](ImVec2 p, ImVec2 q) {
    const ImVec2 d = q - p;
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    for (float t = 0; t < len; t += dash + gap) dl->AddLine(p + d * (t / len), p + d * (std::min(t + dash, len) / len), c, 2);
  };
  line({a.x + r, a.y}, {b.x - r, a.y}), line({a.x + r, b.y}, {b.x - r, b.y});
  line({a.x, a.y + r}, {a.x, b.y - r}), line({b.x, a.y + r}, {b.x, b.y - r});
  dl->PathArcTo({a.x + r, a.y + r}, r, PI_, PI_ * 1.5f), dl->PathStroke(c, 2.0f);
  dl->PathArcTo({b.x - r, a.y + r}, r, PI_ * 1.5f, PI_ * 2), dl->PathStroke(c, 2.0f);
  dl->PathArcTo({b.x - r, b.y - r}, r, 0, PI_ * 0.5f), dl->PathStroke(c, 2.0f);
  dl->PathArcTo({a.x + r, b.y - r}, r, PI_ * 0.5f, PI_), dl->PathStroke(c, 2.0f);
}

// One settings row: title and a muted line on the left, the control (cw x ch px) at the right. `control` draws it.
template <class F>
static void row(const char* title, const char* desc, float cw, float ch, bool last, F control) {
  const Palette& p = pal();
  const float W = ImGui::GetContentRegionAvail().x, pad = 12, gap = 16;
  const bool under = W - cw - gap < 180;  // narrow (a phone): the control under the text, at the right
  const float textW = under ? W : W - cw - gap;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos({o.x, o.y + pad});
  const ImVec2 t0 = ImGui::GetCursorScreenPos();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + textW);
  ImGui::PushFont(font(ExtraBold), 16);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  if (desc && *desc) {
    ImGui::PushFont(nullptr, 13);
    ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
    ImGui::TextUnformatted(desc);
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  ImGui::PopTextWrapPos();
  const float textH = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y - t0.y;
  const float h = under ? textH + 8 + ch : std::max(textH, ch);
  ImGui::SetCursorScreenPos({o.x + std::max(0.0f, W - cw), under ? t0.y + textH + 8 : t0.y + (h - ch) / 2});
  control();
  const float end = t0.y + h + pad;
  if (!last) ImGui::GetWindowDrawList()->AddLine({o.x, end}, {o.x + W, end}, col(p.line));
  ImGui::SetCursorScreenPos({o.x, end});
  ImGui::Dummy({W, 1});
}

static void slider(float cw, const char* id, float* v, float lo, float hi, const char* fmt) {
  ImGui::SetNextItemWidth(cw);
  ImGui::SliderFloat(id, v, lo, hi, fmt);
}

// The instrument's icon on its card
static const char* cardIcon(const std::optional<Instrument>& in) { return in ? instrumentIcon(*in) : "music"; }

// "N of M songs fit" per instrument id: how many songs play on it as written or in another key. Recomputed when the
// songs, the catalog or my instruments change.
static std::pair<int, int> fitOf(App& a, const std::string& id) {
  static std::map<std::string, std::pair<int, int>> cache;
  static std::string sig;
  long long mt = 0;
  for (auto& [k, m] : a.meta) mt += m.mtime.time_since_epoch().count() / 1000;
  std::string now = std::to_string(a.ids.size()) + "/" + std::to_string(a.catalog.size()) + "/" + std::to_string(mt) + a.set.whistle + a.set.harp;
  for (auto& i : a.set.instruments) now += "," + i;
  if (now != sig) {
    sig = now;
    cache.clear();
    std::vector<Song> songs;
    for (auto& sid : a.ids) if (auto s = loadSong(sid)) songs.push_back(*s);
    for (auto& i : a.set.instruments) {
      auto in = findInstrument(i, a.set.whistle, a.set.harp);
      int n = 0;
      if (in) for (auto& s : songs) n += playability(s, *in).verdict != Playability::NoFit;
      cache[i] = {n, (int)songs.size()};
    }
  }
  auto it = cache.find(id);
  return it == cache.end() ? std::pair<int, int>{0, 0} : it->second;
}

static void newInstrument(App& a) {
  Instrument in;
  in.name = tr("My instrument");
  in.low = 62, in.high = 86, in.sound = "whistle";  // D4..D6, chromatic: the user narrows it down
  a.editing = in;
  a.editingNew = true;
  a.editError.clear();
  snprintf(a.editName, sizeof a.editName, "%s", in.name.c_str());
}

// One of my instruments: pick it (radio), its key, Find my range (voices), Edit (custom), Remove.
// Returns true when Remove was pressed.
static bool instrumentCard(App& a, const std::string& id) {
  const Palette& p = pal();
  Settings& s = a.set;
  const auto in = findInstrument(id, s.whistle, s.harp);
  const bool on = s.instrument == id, voice = in && in->voice, own = in && in->custom, removable = s.instruments.size() > 1;
  const float W = ImGui::GetContentRegionAvail().x, padX = 14, gap = 8, fh = ImGui::GetFrameHeight();
  const char* keyWord = id == "whistle" ? tr("Whistle key") : id == "harmonica" ? tr("Harp key") : nullptr;
  ImFont* small = font(ExtraBold);
  const float keyWordW = keyWord ? small->CalcTextSizeA(13, FLT_MAX, 0, keyWord).x : 0;
  const std::string rangeLabel = tr("Find my range");
  const float rangeW = voice ? small->CalcTextSizeA(15, FLT_MAX, 0, rangeLabel.c_str()).x + ui::touch : 0;
  float rightW = 0;
  if (keyWord) rightW += keyWordW + 8 + 96 + gap;
  if (voice) rightW += rangeW + gap;
  if (own) rightW += ui::touch + gap;
  if (removable) rightW += ui::touch + gap;
  rightW = std::max(0.0f, rightW - gap);
  // narrow (a phone): the controls get a row of their own under the name, right-aligned
  const bool twoRows = rightW > 0 && W - rightW - padX * 2 - 12 < 200;
  const float top = 72, h = twoRows ? top + 50 : top;
  ImGui::PushID(id.c_str());
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, o + ImVec2(W, h), col(on ? p.goTint : p.raised), 14);
  if (on) dl->AddRect(o, o + ImVec2(W, h), col(p.go), 14, 2.0f);
  const float leftW = twoRows ? W - padX * 2 : std::max(80.0f, W - rightW - padX * 2 - 12);
  ImGui::SetCursorScreenPos({o.x + padX, o.y});
  const bool use = ImGui::InvisibleButton("##use", {leftW, top});
  ImGui::SetItemTooltip("%s", trf("Practise with %s", in ? instName(*in).c_str() : id.c_str()).c_str());
  dl->PushClipRect(o, {o.x + padX + leftW, o.y + top}, true);
  const float cy = o.y + top / 2;
  dl->AddCircle({o.x + padX + 12, cy}, 11, col(on ? p.go : p.muted), 0, 2);
  if (on) dl->AddCircleFilled({o.x + padX + 12, cy}, 6, col(p.go));
  const float bx = o.x + padX + 38;
  dl->AddRectFilled({bx, cy - 24}, {bx + 48, cy + 24}, col(on ? p.go : p.line), ui::radius);
  drawIcon(dl, cardIcon(in), {bx + 24, cy}, 24, col(on ? p.goInk : p.soft));
  const std::string name = in ? instName(*in) : id;
  const float tx = bx + 62, nameW = font(Black)->CalcTextSizeA(17, FLT_MAX, 0, name.c_str()).x;
  dl->AddText(font(Black), 17, {tx, cy - 22}, col(p.text), name.c_str());
  if (on) {
    const char* tag = tr("PRACTISING");
    const ImVec2 ts = small->CalcTextSizeA(11, FLT_MAX, 0, tag);
    const float px = tx + nameW + 8;
    dl->AddRectFilled({px, cy - 20}, {px + ts.x + 16, cy - 20 + ts.y + 4}, col(p.go), 20);
    dl->AddText(small, 11, {px + 8, cy - 18}, col(p.goInk), tag);
  }
  const auto [fit, total] = fitOf(a, id);
  std::string line = trf("%d of %d songs fit", fit, total);
  if (own) line += tr(" · your own instrument");
  dl->AddText(small, 13, {tx, cy + 2}, col(p.muted), line.c_str());
  dl->PopClipRect();
  // the controls, left to right from where the right-hand group starts
  float x = o.x + W - padX - rightW;
  const float rowY = twoRows ? o.y + top - 8 : o.y, rowH = twoRows ? h - top + 8 : h;  // the controls' row
  auto centred = [&](float itemH, float itemW, auto draw) {
    ImGui::SetCursorScreenPos({x, rowY + (rowH - itemH) / 2});
    draw();
    x += itemW + gap;
  };
  if (keyWord) {
    dl->AddText(small, 13, {x, rowY + rowH / 2 - 8}, col(p.muted), keyWord);
    std::string& k = id == "whistle" ? s.whistle : s.harp;
    centred(fh, keyWordW + 8 + 96, [&] {
      ImGui::SetCursorScreenPos({x + keyWordW + 8, rowY + (rowH - fh) / 2});
      ImGui::SetNextItemWidth(96);
      if (ImGui::BeginCombo("##key", keyLabel(k).c_str())) {
        for (auto& hk : HARP_KEYS) if (ImGui::Selectable((keyLabel(hk) + "###" + hk).c_str(), hk == k)) k = hk;
        ImGui::EndCombo();
      }
    });
  }
  if (voice) centred(47, rangeW, [&] {
    if (secondaryButton((rangeLabel + "###range").c_str(), nullptr, rangeW)) {
      a.showRange = true;
      a.rangeFrom = *in;
      a.rangeNote[0].reset(), a.rangeNote[1].reset();
      a.rangeError.clear();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Sing your lowest and highest notes: John saves them as your own instrument, My voice"));
  });
  if (own) centred(ui::touch, ui::touch, [&] {
    if (iconButton("##edit", "pencil", trf("Edit %s", instName(*in).c_str()).c_str())) {
      a.editing = *in;
      a.editingNew = false;
      a.editError.clear();
      snprintf(a.editName, sizeof a.editName, "%s", in->name.c_str());
    }
  });
  bool removed = false;
  if (removable) centred(ui::touch, ui::touch, [&] {
    removed = iconButton("##remove", "x", trf("Remove %s from my instruments", in ? instName(*in).c_str() : id.c_str()).c_str());
  });
  ImGui::SetCursorScreenPos({o.x, o.y + h});
  ImGui::Dummy({W, 0});
  ImGui::PopID();
  if (use && !on) practise(a, id);
  return removed;
}

// The Add instrument picker: John's presets not in my list, my own, and Create your own.
static void addPicker(App& a) {
  const Palette& p = pal();
  const float W = ImGui::GetContentRegionAvail().x, tile = 116, gap = 10, h = 96;
  const int cols = std::max(1, (int)((W + gap) / (tile + gap)));
  const float tw = (W - gap * (cols - 1)) / cols;
  auto mine = [&](const std::string& id) { return std::count(a.set.instruments.begin(), a.set.instruments.end(), id) > 0; };
  int n = 0;
  auto drawTile = [&](const char* id, const char* ic, const std::string& label, bool dashed) {
    if (n++ % cols) ImGui::SameLine(0, gap);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, {tw, h});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (dashed) dashedRect(dl, o, o + ImVec2(tw, h), col(p.muted), 14);
    else dl->AddRectFilled(o, o + ImVec2(tw, h), col(ImGui::IsItemHovered() ? p.line : p.raised), 14);
    drawIcon(dl, ic, {o.x + tw / 2, o.y + 28}, 26, col(dashed ? p.goSoft : p.soft));
    ImFont* f = font(dashed ? Black : ExtraBold);
    const ImVec2 ts = f->CalcTextSizeA(14, FLT_MAX, tw - 12, label.c_str());
    dl->AddText(f, 14, {o.x + (tw - ts.x) / 2, o.y + 50}, col(dashed ? p.goSoft : p.text), label.c_str(), nullptr, tw - 12);
    return pressed;
  };
  const auto cat = instruments();
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(tr("Add an instrument"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", tr("Choose one of John's, or make your own with its range and the notes it plays."));
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 4});
  sectionLabel(tr("JOHN'S INSTRUMENTS"));
  n = 0;
  bool any = false;
  for (auto& in : cat) {
    if (!in.builtin || in.custom || mine(in.id)) continue;
    any = true;
    if (drawTile(("##p" + in.id).c_str(), cardIcon(in), instName(in), false)) a.set.instruments.push_back(in.id), a.addingInstrument = false;
  }
  if (!any) ImGui::TextDisabled("%s", tr("You have all of John's instruments."));
  ImGui::Dummy({0, 4});
  sectionLabel(tr("YOUR OWN"));
  n = 0;
  for (auto& in : cat) {
    if (!in.custom || mine(in.id)) continue;
    if (drawTile(("##o" + in.id).c_str(), cardIcon(in), instName(in), false)) a.set.instruments.push_back(in.id), a.addingInstrument = false;
  }
  if (drawTile("##create", "plus", tr("Create your own"), true)) newInstrument(a), a.addingInstrument = false;
}

// The skill rating (#129): on or off, each of my instruments' rank and rating, and a starting level for the ones
// without a rating yet. Turning it off hides the rating everywhere and keeps it in progress.json.
static void ratingCard(App& a, float W) {
  const auto& ins = a.set.instruments;
  beginCard("rating", {W, 0});
  row(tr("Skill rating"), tr("A number and a rank for each instrument, like in chess. Every whole song you play moves it."), 44, 26, !a.set.rating,
      [&] { toggle("##rating", &a.set.rating); });
  for (size_t i = 0; a.set.rating && i < ins.size(); i++) {
    const std::string id = ins[i], name = instName(id, a.set.whistle, a.set.harp);
    const bool last = i + 1 == ins.size();
    ImGui::PushID(id.c_str());
    if (auto it = a.progress.ratings.find(id); it != a.progress.ratings.end()) {
      const Rank rk = rank(it->second.r);
      const std::string v = rk.name + "  " + std::to_string((int)std::lround(it->second.r));
      const float vw = font(Black)->CalcTextSizeA(17, FLT_MAX, 0, v.c_str()).x;
      // Find my level (#137): only with a mic; the test opens in Practice
      const float fw = Audio::hasMic() ? font(ExtraBold)->CalcTextSizeA(15, FLT_MAX, 0, tr("Find my level")).x + 23 + ui::touch : 0;
      row(name.c_str(), provisional(it->second.rd) ? tr("Still settling: it moves faster over your first songs.") : "", vw + (fw ? fw + 16 : 0), fw ? 47 : 24, last, [&] {
        if (fw) {
          const float y = ImGui::GetCursorPosY();
          const bool can = placementPossible(it->second.r, placementSongs(a, id));  // no song near the rating: nothing to learn
          ImGui::BeginDisabled(!can);
          if (secondaryButton(L("Find my level").c_str(), "mic", fw)) startPlacement(a, id, it->second, false);
          ImGui::EndDisabled();
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", can ? tr("Play up to three short pieces along with John: the mic sets your rating. It turns on only when you press Play.")
                                        : tr("Not enough songs at your level to test yet"));
          ImGui::SameLine(0, 16);
          ImGui::SetCursorPosY(y + (47 - 24) / 2);
        }
        ImGui::PushFont(font(Black), 17);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rankColor(rk.index)), "%s", v.c_str());
        ImGui::PopFont();
      });
    } else
      row(name.c_str(), tr("Not rated yet. Pick where you start:"), 240, ImGui::GetFrameHeight(), last, [&] {
        ImGui::SetNextItemWidth(240);
        if (ImGui::BeginCombo("##level", tr("Choose your level"))) {
          for (int l = 0; l < 4; l++)
            if (ImGui::Selectable((std::string(confidenceName(l)) + "###" + std::to_string(l)).c_str())) {
              a.progress.ratings[id] = startRating(l);
              try { saveProgress(a.progress); } catch (const std::exception&) {}  // e.g. a read-only folder: kept in memory
            }
          ImGui::EndCombo();
        }
      });
    ImGui::PopID();
  }
  endCard();
}

static void instrumentsSection(App& a) {
  const Palette& p = pal();
  const float W = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
  beginCard("mine", {W, 0});
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(tr("The instruments you play"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", tr("Pick the one you're practising now. The song list, the fingering charts and the grading follow it."));
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 4});
  std::string remove;
  for (auto& id : std::vector<std::string>(a.set.instruments))
    if (instrumentCard(a, id)) remove = id;
  if (!remove.empty() && a.set.instruments.size() > 1) {
    std::erase(a.set.instruments, remove);
    if (a.set.instrument == remove) a.set.instrument = a.set.instruments[0];
  }
  // the dashed Add instrument button
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float bw = ImGui::GetContentRegionAvail().x;
  if (ImGui::InvisibleButton("##add", {bw, 52})) a.addingInstrument = !a.addingInstrument;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (a.addingInstrument) dl->AddRectFilled(o, o + ImVec2(bw, 52), col(p.raised), 14);
  else dashedRect(dl, o, o + ImVec2(bw, 52), col(p.muted), 14);
  const char* label = a.addingInstrument ? tr("Close") : tr("Add instrument");
  const ImVec2 ts = font(Black)->CalcTextSizeA(16, FLT_MAX, 0, label);
  const ImU32 c = col(a.addingInstrument ? p.text : p.goSoft);
  drawIcon(dl, a.addingInstrument ? "x" : "plus", {o.x + (bw - ts.x - 26) / 2 + 9, o.y + 26}, 18, c);
  dl->AddText(font(Black), 16, {o.x + (bw - ts.x - 26) / 2 + 26, o.y + 26 - ts.y / 2}, c, label);
  endCard();
  for (auto& w : instrumentWarnings()) ImGui::TextColored({1, 0.5f, 0.4f, 1}, "%s", w.c_str());
  if (a.addingInstrument) {
    ImGui::Dummy({0, 12});
    beginCard("picker", {W, 0});
    addPicker(a);
    endCard();
  }
  ImGui::Dummy({0, 12});
  ratingCard(a, W);
}

// A paper bar showing what the Sheet toggles do: fingering charts, lyrics, note names. The score stays ink on paper.
static void sheetPreview(App& a, float W) {
  const Palette& p = pal();
  const Settings& s = a.set;
  const float h = 196;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({W, h + 5});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled({o.x, o.y + 5}, {o.x + W, o.y + h + 5}, col(p.cardShadow), ui::radiusCard);
  dl->AddRectFilled(o, {o.x + W, o.y + h}, col(p.paper), ui::radiusCard);
  struct N { int midi; const char* lyric; const char* mark; std::array<int, 6> holes; };
  static const N notes[] = {{62, "Down", "", {1, 1, 1, 1, 1, 1}}, {66, "by", "~", {1, 1, 1, 1, 0, 0}},
                            {69, "the", "", {1, 1, 0, 0, 0, 0}}, {67, "sal-", "^", {1, 1, 1, 0, 0, 0}}};
  const ImU32 ink = col(p.ink), soft = IM_COL32(107, 99, 90, 255);  // the paper's greys: the score is the same in both themes
  int i = 0;
  for (auto& n : notes) {
    const float cx = o.x + 52 + i++ * 76;
    float y = o.y + 16;
    dl->AddText(font(Black), 16, {cx - 5, y}, ink, n.mark);
    y += 26;
    const float off = (69 - n.midi) * 1.6f;  // higher notes sit higher
    dl->AddEllipseFilled({cx, y + 6 + off}, {8, 5.5f}, ink, -0.35f);
    y += 32;
    if (s.hints) {
      for (int k = 0; k < 6; k++) {
        const ImVec2 c = {cx, y + 5 + k * 12};
        n.holes[k] ? dl->AddCircleFilled(c, 4.5f, ink) : dl->AddCircle(c, 3.8f, ink, 0, 1.5f);
      }
      y += 74;
    }
    std::string name = noteName(spell(Key{0, "maj"}, n.midi));
    while (!name.empty() && std::isdigit((unsigned char)name.back())) name.pop_back();
    ImVec2 ts = font(ExtraBold)->CalcTextSizeA(13, FLT_MAX, 0, name.c_str());
    dl->AddText(font(ExtraBold), 13, {cx - ts.x / 2, y}, soft, name.c_str());
    y += 20;
    if (s.lyrics) {
      ts = font(SemiBold)->CalcTextSizeA(15, FLT_MAX, 0, n.lyric);
      dl->AddText(font(SemiBold), 15, {cx - ts.x / 2, y}, ink, n.lyric);
    }
  }
  const float nx = o.x + 52 + 4 * 76;
  if (nx + 120 < o.x + W)
    dl->AddText(font(ExtraBold), 13, {nx, o.y + h / 2 - 20}, soft, tr("Preview. The score stays dark ink on light paper in both themes."), nullptr, o.x + W - nx - 20);
}

static void sheetSection(App& a) {
  Settings& s = a.set;
  const float W = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
  sheetPreview(a, W);
  ImGui::Dummy({0, 12});
  beginCard("sheet", {W, 0});
  row(tr("Fingering charts under the notes"), tr("Which holes to cover, for each note."), 44, 26, false, [&] { toggle("##hints", &s.hints); });
  row(tr("Lyrics"), tr("The words under the notes. The syllable you're on lights up."), 44, 26, false, [&] { toggle("##lyrics", &s.lyrics); });
  row(tr("Every technique mark"), tr("Also show marks your instrument doesn't play, like rolls on a piano."), 44, 26, false, [&] { toggle("##marks", &s.allMarks); });
  row(tr("Note names"), tr("On the score, the coach and the tuner."), 200, 44, false, [&] {
    int v = s.solfege;
    if (segmented("names", v, {"C D E", "Do Re Mi"}, 200)) s.solfege = v;
  });
  if (!a.english)
    row(tr("Keys as Do Re Mi too"), tr("\"Ré maior\" instead of \"D major\"."), 44, 26, false, [&] { toggle("##keys", &s.solfegeKeys); });
  row(tr("Size of the score"), tr("Bigger notes, fewer bars on screen."), 240, ImGui::GetFrameHeight(), false, [&] { slider(240, "##zoom", &s.zoom, 6, 16, "%.0f"); });
  row(tr("Theme"), tr("Colours around the score."), 160, 44, true, [&] {
    int v = s.light;
    if (segmented("theme", v, {tr("Dark"), tr("Light")}, 160)) s.light = v;
  });
  endCard();
}

static void soundSection(App& a) {
  Settings& s = a.set;
  const float W = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
  beginCard("sound", {W, 0});
  row(tr("Sound"), tr("What John plays the songs with."), 240, ImGui::GetFrameHeight(), false, [&] {
    ImGui::SetNextItemWidth(240);
    instrumentCombo("##sound", s.sound, tr("My instrument"), "D", SOUNDS);
  });
  row(tr("Volume"), "", 240, ImGui::GetFrameHeight(), false, [&] { slider(240, "##volume", &s.volume, 0, 1, "%.1f"); });
  row(tr("Metronome"), tr("A click on every beat while you play."), 44, 26, false, [&] { toggle("##metronome", &s.metronome); });
  row(tr("Count me in"), tr("One bar of clicks before the song starts."), 44, 26, false, [&] { toggle("##countin", &s.countIn); });
  row(tr("Tempo when a song has none"), tr("Songs that give a tempo keep it; slow any song down on the practice screen."), 240, ImGui::GetFrameHeight(), true,
      [&] {
        ImGui::SetNextItemWidth(240);
        ImGui::SliderInt("##tempo", &s.tempo, 40, 220, tr("%d bpm"));
      });
  endCard();
}

// The mic level meter with the noise gate, like Practice's (kb: mic-level-meter-gate-hints): grey under the gate, green
// over it, the gate's marker and the peak tick. Click or drag moves the gate (the same setting).
static void gateMeter(App& a, float w) {
  const Palette& p = pal();
  const float h = 22;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##level", {w, h});
  if (ImGui::IsItemActive()) a.set.gate = gateAt((ImGui::GetIO().MousePos.x - o.x) / w);
  if (ImGui::IsItemHovered() || ImGui::IsItemActive())
    ImGui::SetTooltip(tr("Sounds under the marker (noise gate, %.0f dB) are ignored: click or drag to move it, from -60 to -20 dB."), levelDb(a.set.gate));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  auto x = [&](float level) { return o.x + meterPos(level) * w; };
  const float g = x(a.set.gate), l = x(a.level), pk = x(a.peak.peak);
  dl->AddRectFilled(o, {o.x + w, o.y + h}, col(p.line), h / 2);
  dl->PushClipRect(o, {o.x + w, o.y + h}, true);
  dl->AddRectFilled(o, {std::min(l, g), o.y + h}, col(p.muted));
  if (l > g) dl->AddRectFilled({g, o.y}, {l, o.y + h}, col(p.go));
  if (a.peak.peak > 0) dl->AddLine({pk, o.y}, {pk, o.y + h}, col(a.peak.peak > a.set.gate ? p.go : p.muted), 2);
  dl->PopClipRect();
  dl->AddRectFilled({g - 1.5f, o.y}, {g + 1.5f, o.y + h}, col(p.gold));
  ImGui::PushFont(font(ExtraBold), 12);
  const float roomW = ImGui::CalcTextSize(tr("Room noise")).x, gateW = ImGui::CalcTextSize(tr("Gate")).x, loudW = ImGui::CalcTextSize(tr("Loud")).x;
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextUnformatted(tr("Room noise"));
  ImGui::SameLine(std::clamp(g - o.x - gateW / 2, roomW + 8, w - gateW - loudW - 8));
  ImGui::PushStyleColor(ImGuiCol_Text, p.gold);
  ImGui::TextUnformatted(tr("Gate"));
  ImGui::PopStyleColor();
  ImGui::SameLine(w - loudW);
  ImGui::TextUnformatted(tr("Loud"));
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

static void micSection(App& a) {
  const Palette& p = pal();
  Settings& s = a.set;
  const float W = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
  beginCard("mic", {W, 0});
  const float inner = ImGui::GetContentRegionAvail().x, btnW = 100;
  const std::string listenLabel = std::string(a.listen ? tr("Stop") : tr("Listen")) + "###listen";
  const std::string autoLabel = std::string(a.noiseTake ? tr("Cancel") : tr("Auto")) + "###auto";
  const ImVec2 start = ImGui::GetCursorScreenPos();
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(120.0f, inner - btnW * 2 - 28));
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(tr("Mic level"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextUnformatted(tr("Sounds below the line are ignored. Press Listen, stay quiet and press Auto to set it from your room."));
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  const float after = ImGui::GetCursorScreenPos().y;
  ImGui::SetCursorScreenPos({start.x + inner - btnW, start.y});
  if (secondaryButton(listenLabel.c_str(), nullptr, btnW)) {
    a.listen = !a.listen;
    if (a.listen && !a.audio.startMic()) a.listen = false;
    if (!a.listen) a.audio.stopMic();
    a.silentFor = 0;
    a.micLast = a.audio.micSamples(), a.level = 0, a.peak = {}, a.hints = {}, a.noiseTake.reset();
  }
  if (a.listen) {
    ImGui::SetCursorScreenPos({start.x + inner - btnW * 2 - 8, start.y});
    if (secondaryButton(autoLabel.c_str(), nullptr, btnW)) {
      if (a.noiseTake) a.noiseTake.reset();
      else a.noiseTake.emplace(a.audio.micRate());
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Stay quiet for a second: sets the noise gate just above the room noise."));
  }
  ImGui::SetCursorScreenPos({start.x, std::max(after, start.y + 52) + 8});
  gateMeter(a, inner);
  endCard();
  ImGui::Dummy({0, 12});
  beginCard("tune", {W, 0});
  row(tr("How close counts as in tune"), tr("A note this many cents off still counts as right. Lower is stricter."), 240, ImGui::GetFrameHeight(), false,
      [&] { slider(240, "##tolerance", &s.tolerance, 10, 100, tr("%.0f cents")); });
  row(tr("Mic and speaker delay"), tr("So Play along doesn't mark you late. Raise it if every note grades late."), 240, ImGui::GetFrameHeight(), true,
      [&] { slider(240, "##latency", &s.latencyMs, 0, 300, tr("%.0f ms")); });
  endCard();
}

static void languageSection(App& a) {
  Settings& s = a.set;
  const float W = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
  static const auto langs = languages();  // the i18n/ files
  auto langName = [&](const std::string& code) -> std::string {
    if (code.empty()) return tr("Automatic (system language)");
    for (auto& [c, name] : langs) if (c == code) return name;
    return code == "en" ? "English" : code;  // each language in its own name
  };
  beginCard("language", {W, 0});
  row(tr("Language"), tr("Automatic follows your computer or browser."), 240, ImGui::GetFrameHeight(), false, [&] {
    ImGui::SetNextItemWidth(240);
    if (ImGui::BeginCombo("##language", langName(s.language).c_str())) {
      std::vector<std::string> codes = {"", "en"};
      for (auto& l : langs) codes.push_back(l.first);
      for (auto& c : codes) if (ImGui::Selectable(langName(c).c_str(), c == s.language)) s.language = c;
      ImGui::EndCombo();
    }
  });
  row(tr("Note names"), tr("On the score, the coach and the tuner."), 200, 44, a.english, [&] {
    int v = s.solfege;
    if (segmented("names", v, {"C D E", "Do Re Mi"}, 200)) s.solfege = v;
  });
  if (!a.english)  // English keys are always letters
    row(tr("Keys as Do Re Mi too"), tr("\"Ré maior\" instead of \"D major\"."), 44, 26, true, [&] { toggle("##keys", &s.solfegeKeys); });
  endCard();
}

#ifndef __EMSCRIPTEN__
// Opens the data folder in the file manager. ponytail: system(), no error check; Windows flashes a console for a moment.
static void openFolder(const fs::path& dir) {
  const std::string d = dir.string();
#ifdef _WIN32
  std::system(("explorer \"" + d + "\"").c_str());
#else
#ifdef __APPLE__
  std::string cmd = "open '";
#else
  std::string cmd = "xdg-open '";
#endif
  for (char c : d) cmd += c == '\'' ? std::string("'\\''") : std::string(1, c);
  std::system((cmd + "' >/dev/null 2>&1 &").c_str());
#endif
}
#endif

// After deleteAllData(): the app as on a first launch. Nothing that runs may write the old state back (a run being
// recorded, the settings saved by the main loop), so stop it all and reload what the files now say.
static void resetApp(App& a) {
  a.audio.stop();
  a.audio.stopMic();
  a.listen = a.inRun = false;
  a.rangeTake = -1;
  a.song.reset(), a.track.reset(), a.review.reset(), a.editing.reset();
  a.current.clear();
  a.meta.clear();
  a.set = a.saved = loadSettings();
  a.progress = loadProgress();
  a.newestSeen = {};
  a.lastPoll = -10;  // poll() reads the songs and instruments again
  a.addingInstrument = false;
  a.reviewRating.reset(), a.reviewSong = 0;
  a.place = {};
}

// Settings > Your songs: start over. Red, at the bottom, and it asks first.
static void deleteAllCard(App& a, float W) {
  const Palette& p = pal();
  beginCard("deleteAll", {W, 0});
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(tr("Delete all my data"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", tr("Start over as if John were just installed: everything John saved is deleted (your songs, scores, practice days, skill ratings, settings and custom instruments) and John asks its first questions again. The lessons come back."));
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 6});
  static bool failed = false;
  ImGui::BeginDisabled(a.busy);  // Import audio's worker thread is writing a song
  if (dangerButton((tr("Delete all my data") + std::string("###deleteAll")).c_str(), "trash-2") || a.askDeleteAll) ImGui::OpenPopup("###confirmDeleteAll"), failed = false, a.askDeleteAll = false;
  ImGui::EndDisabled();
  if (failed) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(p.wrong), "%s", tr("Some files couldn't be deleted. Close other programs using the data folder and try again."));
  const ImVec2 vs = ImGui::GetMainViewport()->Size;
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
  ImGui::SetNextWindowSize({std::min(480.0f, vs.x - 24), 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {28, 28});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10, 14});
  const bool open = ImGui::BeginPopupModal("###confirmDeleteAll", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::PopStyleVar(3);
  if (!open) { endCard(); return; }
  drawIcon(ImGui::GetWindowDrawList(), "triangle-alert", ImGui::GetCursorScreenPos() + ImVec2(14, 14), 28, col(p.wrong));
  ImGui::Dummy({28, 28});
  ImGui::PushFont(font(Black), 22);
  ImGui::TextWrapped("%s", tr("Delete all your data?"));
  ImGui::PopFont();
  ImGui::TextWrapped("%s", tr("Everything John saved will be deleted: your songs, scores, practice days, skill ratings, settings and custom instruments. This can't be undone."));
  ImGui::Dummy({0, 4});
  const float bw = (ImGui::GetContentRegionAvail().x - 10) / 2;
  if (secondaryButton(L("Cancel").c_str(), nullptr, bw)) ImGui::CloseCurrentPopup();
  ImGui::SameLine();
  if (dangerButton((tr("Delete everything") + std::string("###deleteEverything")).c_str(), "trash-2", bw)) {
    failed = !deleteAllData();
    resetApp(a);
    if (!failed) a.page = Screen::Home, a.settingsSection = 0;  // a fresh start; a failure stays here to say so
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  endCard();
}

static void songsSection(App& a) {
  const Palette& p = pal();
  const float W = std::min(ImGui::GetContentRegionAvail().x, 860.0f);
  beginCard("songs", {W, 0});
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(tr("Where your songs live"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", tr("Each song is a small file in this folder. Copy the folder to back up your songs or move them to another computer."));
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 6});
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float bw = ImGui::GetContentRegionAvail().x, bh = 60;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, o + ImVec2(bw, bh), col(p.raised), ui::radius);
  drawIcon(dl, "folder", {o.x + 28, o.y + bh / 2}, 22, col(p.soft));
  const std::string path = dataDir().string();
#ifndef __EMSCRIPTEN__
  const std::string openLabel = tr("Open folder");
  const float ow = font(ExtraBold)->CalcTextSizeA(15, FLT_MAX, 0, openLabel.c_str()).x + ui::touch;
#else
  const float ow = 0;
#endif
  dl->PushClipRect({o.x + 48, o.y}, {o.x + bw - ow - 16, o.y + bh}, true);
  dl->AddText(font(ExtraBold), 15, {o.x + 48, o.y + bh / 2 - 10}, col(p.text), path.c_str());
  dl->PopClipRect();
  ImGui::Dummy({bw, bh});
#ifndef __EMSCRIPTEN__
  const ImVec2 end = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos({o.x + bw - ow - 8, o.y + (bh - 47) / 2});
  if (secondaryButton((openLabel + "###openFolder").c_str(), nullptr, ow)) openFolder(dataDir());
  ImGui::SetCursorScreenPos(end);
  ImGui::Dummy({0, 0});
#endif
  ImGui::Dummy({0, 4});
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::TextWrapped("%s", tr("Lessons you deleted stay deleted. Lessons you changed keep your changes when John updates."));
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 6});
  row(tr("Show every song"), tr("Also the songs that don't fit your instrument, in the song list."), 44, 26, true, [&] { toggle("##allSongs", &a.set.allSongs); });
  endCard();
  ImGui::Dummy({0, 12});
  deleteAllCard(a, W);
}

// The section list on the left, the chosen section on the right; App::set is saved by the main loop whenever it changes.
void settingsPage(App& a) {
  const Palette& p = pal();
  struct Sec { const char* icon; const char* label; void (*draw)(App&); };
  static const Sec secs[] = {
    {"music", "My instruments", instrumentsSection}, {"file-music", "Sheet music", sheetSection},
    {"volume-2", "Sound and metronome", soundSection}, {"mic", "Microphone", micSection},
    {"languages", "Language", languageSection}, {"folder", "Your songs", songsSection},
  };
  a.settingsSection = std::clamp(a.settingsSection, 0, (int)std::size(secs) - 1);
  if (ui::stacked()) {  // narrow windows: the sections as a row of chips over the section, which takes the width
    pageTitle(tr("Settings"), tr("Changes save as you make them"));
    for (int i = 0; i < (int)std::size(secs); i++) {
      const std::string label = L(secs[i].label);
      if (i) {
        ImGui::SameLine(0, 6);
        if (ImGui::GetContentRegionAvail().x < font(ExtraBold)->CalcTextSizeA(13, FLT_MAX, 0, tr(secs[i].label)).x + 28) ImGui::NewLine();
      }
      if (chip(label.c_str(), i == a.settingsSection)) a.settingsSection = i;
    }
    ImGui::Dummy({0, 12});
    secs[a.settingsSection].draw(a);
    return;
  }
  ImGui::BeginChild("sections", {232, 0});
  ImGui::PushFont(font(Black), 30);
  ImGui::TextUnformatted(tr("Settings"));
  ImGui::PopFont();
  ImGui::PushStyleColor(ImGuiCol_Text, p.muted);
  ImGui::PushTextWrapPos(220);
  ImGui::TextUnformatted(tr("Changes save as you make them"));
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
  ImGui::Dummy({0, 12});
  for (int i = 0; i < (int)std::size(secs); i++) {
    const bool on = i == a.settingsSection;
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::PushID(i);
    if (ImGui::InvisibleButton("##sec", {220, 48})) a.settingsSection = i;
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (on || ImGui::IsItemHovered()) dl->AddRectFilled(o, o + ImVec2(220, 48), col(on ? p.panel : p.raised), ui::radius);
    drawIcon(dl, secs[i].icon, {o.x + 24, o.y + 24}, 22, col(on ? p.goSoft : p.muted));
    dl->AddText(font(ExtraBold), 15, {o.x + 48, o.y + 24 - 10}, col(on ? p.text : p.soft), tr(secs[i].label));
  }
  ImGui::EndChild();
  ImGui::SameLine(0, 24);
  ImGui::BeginChild("section", {0, 0});
  secs[a.settingsSection].draw(a);
  ImGui::EndChild();
}

// A small treble staff with one note (Find my range), written as the voice reads it: a voice that sounds an octave
// below the written notes gets the tenor clef (a G clef with an 8 below). sounding: MIDI; nullopt = an empty staff.
// A note far off the staff is drawn an octave (or two) nearer, marked 8va/15ma above or 8vb/15mb below.
static void noteStaff(const Instrument& in, std::optional<int> sounding) {
  const float sp = 7, w = sp * 9, h = sp * 15;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({w, h});
  if (!gMusic) return;
  Score sc{ImGui::GetWindowDrawList(), sp};
  sc.dl->PushClipRect(o, {o.x + w, o.y + h}, true);
  sc.dl->AddRectFilled(o, {o.x + w, o.y + h}, IM_COL32(252, 250, 244, 255), 3);
  const float top = o.y + sp * 5;  // top line, step 38
  auto yOf = [&](int step) { return top + (38 - step) * sp / 2; };
  for (int l = 30; l <= 38; l += 2) sc.line(o.x + sp * 0.5f, yOf(l), o.x + w - sp * 0.5f, yOf(l), 1, sc.ink);
  sc.glyph(in.octave < 0 ? GClef8vb : GClef, o.x + sp, yOf(32), sc.ink);
  if (sounding) {
    const Spelled n = spell(Key{0, "maj"}, *sounding - 12 * in.octave);
    int step = n.step(), ottava = 0;  // octaves moved: + drawn lower (8va), - drawn higher (8vb)
    while (step > 43) step -= 7, ottava++;  // more than three ledger lines above, or four below, don't fit the box
    while (step < 23) step += 7, ottava--;
    const float x = o.x + sp * 5.5f, y = yOf(step), hw = sc.glyphW(HeadWhole);
    if (ottava) sc.text(ottava == 1 ? "8va" : ottava == -1 ? "8vb" : ottava > 0 ? "15ma" : "15mb", x + hw / 2, ottava > 0 ? o.y + sp * 0.1f : o.y + h - sp * 1.6f, sp * 1.5f, sc.ink);
    for (int l = 28; l >= step; l -= 2) sc.line(x - sp * 0.4f, yOf(l), x + hw + sp * 0.4f, yOf(l), 1, sc.ink);
    for (int l = 40; l <= step; l += 2) sc.line(x - sp * 0.4f, yOf(l), x + hw + sp * 0.4f, yOf(l), 1, sc.ink);
    if (n.alter) sc.glyph(n.alter > 0 ? Sharp : Flat, x - sp * 1.3f, y, sc.ink);
    sc.glyph(HeadWhole, x, y, sc.ink);
  }
  sc.dl->PopClipRect();
}

// Find my range (#87): the singer sings the lowest, then the highest comfortable note for RANGE_TAKE seconds each.
// The GUI only records one pitch per frame; sungNote() and myVoice() in core do the maths. Works on the web too.
// The take counts mic samples, not seconds: it starts with the first audio after Sing (the web's getUserMedia answers
// late, and an open mic holds older audio), and reads only windows made of new samples, once per new batch.
constexpr double RANGE_TAKE = 3;
constexpr int RANGE_WINDOW = 2048;  // two periods of VOICE_MIN_HZ at 48 kHz
void rangeWindow(App& a) {
  if (!a.showRange) return;
  const long long takeLen = RANGE_WINDOW + (long long)(RANGE_TAKE * a.audio.micRate());
  if (a.rangeTake >= 0) {
    const long long now = a.audio.micSamples(), fresh = now - a.rangeMark;
    if (fresh >= RANGE_WINDOW && now != a.rangeLast) {
      a.rangeLast = now;
      static std::vector<float> buf(RANGE_WINDOW);
      int n = a.audio.latest(buf.data(), RANGE_WINDOW);
      a.rangeHz.push_back(n && rms(buf.data(), n) > a.set.gate ? detectPitch(buf.data(), n, a.audio.micRate(), VOICE_MIN_HZ, VOICE_MAX_HZ) : 0);
    }
    const bool done = fresh >= takeLen, deaf = fresh == 0 && ImGui::GetTime() - a.rangeClick > 6;
    if (done) {
      a.rangeNote[a.rangeTake] = sungNote(a.rangeHz);
      if (!a.rangeNote[a.rangeTake]) a.rangeError = tr("No clear note heard. Sing a little louder or closer to the microphone, and try again.");
    }
    if (deaf) a.rangeError = tr("no sound from the mic: allow microphone access for this app/terminal in System Settings > Privacy & Security");
    if (done || deaf) {
      a.rangeTake = -1;
      if (!a.listen) a.audio.stopMic();
    }
  }
  bool open = true;
  floatingWindowPos({300, 120});
  ImGui::SetNextWindowBgAlpha(1);
  if (ImGui::Begin(L("Find my range").c_str(), &open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
    ImGui::PushTextWrapPos(ImGui::GetMainViewport()->Size.x - 48);  // wraps only in a narrow window
    ImGui::TextWrapped("%s", tr("Sing each note on a long \"ah\" for about 3 seconds, as steady as you can."));
    ImGui::PopTextWrapPos();
    const char* asks[2] = {tr("Sing your lowest comfortable note"), tr("Then your highest comfortable note")};
    for (int i = 0; i < 2; i++) {
      ImGui::PushID(i);
      noteStaff(a.rangeFrom, a.rangeNote[i]);
      ImGui::SameLine();
      ImGui::BeginGroup();
      ImGui::TextUnformatted(asks[i]);
      ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f);
      if (a.rangeNote[i]) ImGui::TextUnformatted(noteName(spell(Key{0, "maj"}, *a.rangeNote[i])).c_str());
      else ImGui::TextDisabled("-");
      ImGui::PopFont();
      if (a.rangeTake == i) ImGui::ProgressBar(std::clamp(float(a.audio.micSamples() - a.rangeMark) / takeLen, 0.0f, 1.0f), {220, 0}, tr("listening..."));
      else {
        ImGui::BeginDisabled(a.rangeTake >= 0 || (i == 1 && !a.rangeNote[0]));
        if (ImGui::Button((a.rangeNote[i] ? L("Retry") : L("Sing")).c_str())) {
          a.rangeError.clear();
          if (a.audio.startMic()) {
            a.rangeTake = i, a.rangeClick = ImGui::GetTime();
            a.rangeMark = a.rangeLast = a.audio.micSamples();  // only what comes after this counts
            a.rangeHz.clear();
            a.rangeNote[i].reset();
          } else a.rangeError = a.audio.error;
        }
        ImGui::EndDisabled();
      }
      ImGui::EndGroup();
      ImGui::PopID();
    }
    if (a.rangeNote[0] && a.rangeNote[1] && *a.rangeNote[0] > *a.rangeNote[1] && a.rangeTake < 0) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420);
      ImGui::TextColored({1, 0.75f, 0.3f, 1}, "%s", tr("Your lowest note came out higher than your highest. Retry them, or save: the lower one counts as your lowest."));
      ImGui::PopTextWrapPos();
    }
    if (!a.rangeError.empty()) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420);
      ImGui::TextColored({1, 0.5f, 0.4f, 1}, "%s", a.rangeError.c_str());
      ImGui::PopTextWrapPos();
    }
    ImGui::Separator();
    ImGui::BeginDisabled(!a.rangeNote[0] || !a.rangeNote[1] || a.rangeTake >= 0);
    if (ImGui::Button(L("Save").c_str())) {
      if (auto v = myVoice(a.rangeFrom, *a.rangeNote[0], *a.rangeNote[1])) {
        try {
          saveInstrument(*v);
          practise(a, v->id);
          a.lastPoll = -10;  // judge the songs again now
          open = false;
        } catch (const std::exception& e) {
          a.rangeError = e.what();
        }
      } else a.rangeError = tr("These notes are less than a fifth apart. Sing the lowest and the highest note you can hold comfortably.");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tr("Saves this range as My voice and makes it your instrument"));
    ImGui::SameLine();
    if (ImGui::Button(L("Cancel").c_str())) open = false;
  }
  ImGui::End();
  if (!open) {
    a.showRange = false;
    if (a.rangeTake >= 0 && !a.listen) a.audio.stopMic();
    a.rangeTake = -1;
  }
}
