// The look in one place (#24): the dark and light palettes, the fonts (Nunito, Noto Sans as fallback, Bravura, Lucide
// icons), the ImGui style, the widgets the pages share and the left rail. How to use them: kb/notes/gui-theme-rail-pages.md.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <imgui_internal.h>
#include <cstring>

static constexpr ImU32 hex(unsigned rgb) { return IM_COL32(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255); }

// From the approved tokens (.omc/design24/Tokens): the dark theme; the light one keeps the same roles on warm light surfaces.
static const Palette DARK = {
  hex(0x161412), hex(0x1E1C19), hex(0x2A2724), hex(0x34302C), hex(0x3A3632),
  hex(0x1A1816), hex(0x141210),
  hex(0xF3EFE8), hex(0xB9B1A6), hex(0xD6CFC5),
  hex(0xF7F3EA), hex(0x2A2724),
  hex(0x86C95A), hex(0x5C9638), hex(0x14210C), hex(0xA8DB7F), hex(0x2F3A26),
  hex(0x2F8A3B), hex(0xF0A23B), hex(0xD9574B), hex(0xF2C14E),
  hex(0x9FD0F2), hex(0x2C3E4E),
};
static const Palette LIGHT = {
  hex(0xE9E2D6), hex(0xF4EFE6), hex(0xFFFCF6), hex(0xE6DED1), hex(0xD9D0C2),
  hex(0xC4B9A8), hex(0xDDD4C6),
  hex(0x2A2724), hex(0x6E675F), hex(0x4A443E),
  hex(0xF7F3EA), hex(0x2A2724),
  hex(0x86C95A), hex(0x5C9638), hex(0x14210C), hex(0x3F7A22), hex(0xDDEFCB),
  hex(0x2F8A3B), hex(0xB8700F), hex(0xC2453A), hex(0xB8860B),
  hex(0x2B6A99), hex(0xD5E6F2),
};
static const Palette* gPal = &DARK;
const Palette& pal() { return *gPal; }
void onPaper(bool on) { static const Palette* theme = gPal; if (on) theme = gPal, gPal = &LIGHT; else gPal = theme; }

ImU32 mix(ImU32 a, ImU32 b, float t) {
  ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
  return ImGui::ColorConvertFloat4ToU32(x + (y - x) * t);
}
static ImU32 col(ImU32 c) { return ImGui::GetColorU32(c); }  // with the style's alpha: faded inside BeginDisabled()

void applyTheme(bool light) {
  gPal = light ? &LIGHT : &DARK;
  const Palette& p = *gPal;
  ImGuiStyle& st = ImGui::GetStyle();
  light ? ImGui::StyleColorsLight(&st) : ImGui::StyleColorsDark(&st);  // the colours not set below
  auto c = [](ImU32 u, float alpha = 1) { ImVec4 v = ImGui::ColorConvertU32ToFloat4(u); v.w *= alpha; return v; };
  const ImU32 hover = mix(p.raised, p.text, 0.08f), active = mix(p.raised, p.text, 0.16f);
  ImVec4* k = st.Colors;
  k[ImGuiCol_Text] = c(p.text);
  k[ImGuiCol_TextDisabled] = c(p.muted);
  k[ImGuiCol_WindowBg] = c(p.ground);
  k[ImGuiCol_ChildBg] = {0, 0, 0, 0};
  k[ImGuiCol_PopupBg] = c(p.panel);
  k[ImGuiCol_Border] = c(p.line);
  k[ImGuiCol_BorderShadow] = {0, 0, 0, 0};
  k[ImGuiCol_FrameBg] = c(p.raised);
  k[ImGuiCol_FrameBgHovered] = c(hover);
  k[ImGuiCol_FrameBgActive] = c(active);
  k[ImGuiCol_TitleBg] = k[ImGuiCol_TitleBgCollapsed] = c(p.panel);
  k[ImGuiCol_TitleBgActive] = c(p.raised);
  k[ImGuiCol_MenuBarBg] = c(p.panel);
  k[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
  k[ImGuiCol_ScrollbarGrab] = c(p.line);
  k[ImGuiCol_ScrollbarGrabHovered] = c(mix(p.line, p.text, 0.2f));
  k[ImGuiCol_ScrollbarGrabActive] = c(p.muted);
  k[ImGuiCol_CheckMark] = c(p.go);
  k[ImGuiCol_CheckboxSelectedBg] = c(p.goTint);
  k[ImGuiCol_InputTextCursor] = c(p.text);
  k[ImGuiCol_SliderGrab] = c(p.go);
  k[ImGuiCol_SliderGrabActive] = c(p.goShadow);
  k[ImGuiCol_Button] = c(p.raised);
  k[ImGuiCol_ButtonHovered] = c(hover);
  k[ImGuiCol_ButtonActive] = c(active);
  k[ImGuiCol_Header] = c(p.goTint);
  k[ImGuiCol_HeaderHovered] = c(hover);
  k[ImGuiCol_HeaderActive] = c(p.goTint);
  k[ImGuiCol_Separator] = c(p.line);
  k[ImGuiCol_SeparatorHovered] = k[ImGuiCol_SeparatorActive] = c(p.go);
  k[ImGuiCol_ResizeGrip] = {0, 0, 0, 0};
  k[ImGuiCol_ResizeGripHovered] = k[ImGuiCol_ResizeGripActive] = c(p.go, 0.6f);
  k[ImGuiCol_PlotHistogram] = c(p.go);
  k[ImGuiCol_TextSelectedBg] = c(p.go, 0.35f);
  k[ImGuiCol_TextLink] = c(p.goSoft);
  k[ImGuiCol_NavCursor] = c(p.go);
  k[ImGuiCol_ModalWindowDimBg] = {0, 0, 0, 0.45f};
  st.WindowPadding = {16, 16};
  st.FramePadding = {12, 8};
  st.ItemSpacing = {8, 8};
  st.ItemInnerSpacing = {8, 6};
  st.WindowRounding = ui::radius;
  st.ChildRounding = ui::radiusCard;
  st.FrameRounding = ui::radiusSmall;
  st.PopupRounding = ui::radius;
  st.ScrollbarRounding = ui::radius;
  st.GrabRounding = 8;
  st.TabRounding = ui::radiusSmall;
  st.ScrollbarSize = 12;
  st.GrabMinSize = 14;
  st.WindowBorderSize = st.ChildBorderSize = st.PopupBorderSize = 1;
  st.FrameBorderSize = 0;
}

// ---------------- fonts ----------------
static ImFont* gWeights[3] = {};
static ImFont* gIcons = nullptr;
ImFont* font(Weight w) { return gWeights[w]; }

// From the release package's fonts/, else the build folder (JOHN_FONTS; /fonts on the web). Missing files fall back
// to Noto Sans, then ImGui's default font; gMusic and the icons stay null without their files.
void loadFonts() {
  ImGuiIO& io = ImGui::GetIO();
  auto path = [](const char* f) {
    std::string p = bundled(fs::path("fonts") / f, fs::path(JOHN_FONTS) / f).string();
    return fs::exists(p) ? p : std::string();
  };
  const std::string noto = path("NotoSans-Regular.ttf"), music = path("Bravura.otf");
  const char* files[] = {"Nunito-SemiBold.ttf", "Nunito-ExtraBold.ttf", "Nunito-Black.ttf"};
  static const ImWchar accidentals[] = {0x266D, 0x266F, 0};  // ♭ ♮ ♯: in neither Nunito nor Noto Sans
  for (int w = 0; w < 3; w++) {
    const std::string f = path(files[w]), base = f.empty() ? noto : f;
    if (base.empty()) continue;
    gWeights[w] = io.Fonts->AddFontFromFileTTF(base.c_str(), 16.0f);
    ImFontConfig merge;
    merge.MergeMode = true;
    if (base != noto && !noto.empty()) io.Fonts->AddFontFromFileTTF(noto.c_str(), 16.0f, &merge);  // glyphs Nunito lacks
    if (!music.empty()) {  // Bravura's em is a fraction of its line height (see gMusicScale): scaled up to text size
      merge.GlyphRanges = accidentals;
      merge.ExtraSizeScale = 4.4f;
      merge.GlyphOffset = {0, -4};  // sits on the text baseline
      io.Fonts->AddFontFromFileTTF(music.c_str(), 16.0f, &merge);
    }
  }
  if (!gWeights[0]) gWeights[0] = io.Fonts->AddFontDefault();
  for (auto& w : gWeights) if (!w) w = gWeights[0];
  gText = gWeights[SemiBold];  // the first font added is ImGui's default
  if (!music.empty()) gMusic = io.Fonts->AddFontFromFileTTF(music.c_str(), 36.0f);
  if (auto icons = path("lucide.ttf"); !icons.empty()) gIcons = io.Fonts->AddFontFromFileTTF(icons.c_str(), 24.0f);
}

// ---------------- icons: Lucide's code points at the version CMakeLists.txt pins (font/info.json) ----------------
static const std::pair<const char*, unsigned> ICONS[] = {
  {"house", 0xe0f5}, {"book", 0xe05e}, {"mic", 0xe118}, {"graduation-cap", 0xe234}, {"upload", 0xe19e},
  {"guitar", 0xe55f}, {"piano", 0xe561}, {"mic-vocal", 0xe349},  // instruments (instrumentIcon())
  {"sliders-horizontal", 0xe29a}, {"music", 0xe122}, {"play", 0xe13c}, {"square", 0xe167}, {"pause", 0xe12e},
  {"flame", 0xe0d2}, {"search", 0xe151}, {"check", 0xe06c}, {"x", 0xe1b2}, {"chevron-right", 0xe06f},
  {"chevron-down", 0xe06d}, {"star", 0xe176}, {"plus", 0xe13d}, {"pencil", 0xe1f9}, {"trash-2", 0xe18e},
  {"lock", 0xe10b}, {"sparkles", 0xe412}, {"file-up", 0xe32a}, {"clock", 0xe087}, {"file-music", 0xe55e}, {"folder", 0xe0d7}, {"image", 0xe0f6}, {"audio-lines", 0xe55a}, {"languages", 0xe0fe},
  {"volume-2", 0xe1ab}, {"sun", 0xe178}, {"moon", 0xe11e}, {"metronome", 0xe6bc}, {"info", 0xe0f9},
  {"triangle-alert", 0xe193}, {"rotate-ccw", 0xe148}, {"headphones", 0xe0f1}, {"list-music", 0xe2e0},
  {"ellipsis", 0xe0b6}, {"arrow-up-right", 0xe04d},
  {"skip-back", 0xe15f}, {"mic-off", 0xe119},
};

void drawIcon(ImDrawList* dl, const char* name, ImVec2 center, float size, ImU32 c) {
  if (!gIcons) return;
  unsigned cp = 0;
  for (auto& [n, code] : ICONS) if (!strcmp(n, name)) cp = code;
  const ImFontGlyph* g = cp ? gIcons->GetFontBaked(size)->FindGlyphNoFallback((ImWchar)cp) : nullptr;
  if (!g) return;
  const std::string s = utf8(cp);  // the drawn strokes' box, centred
  dl->AddText(gIcons, size, {center.x - (g->X0 + g->X1) / 2, center.y - (g->Y0 + g->Y1) / 2}, c, s.c_str());
}

void icon(const char* name, float size, ImU32 c) {
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({size, size});
  drawIcon(ImGui::GetWindowDrawList(), name, o + ImVec2(size, size) * 0.5f, size, c ? col(c) : ImGui::GetColorU32(ImGuiCol_Text));
}

// ---------------- widgets ----------------
// A pressable area like ImGui::Button's: hover, press, keyboard focus (Tab, arrows) and its nav cursor. pressAt()
// doesn't take layout space (for parts of a bigger widget), press() does.
struct Press { ImRect bb; bool visible = false, hovered = false, held = false, pressed = false; };
static Press pressAt(const char* id, const ImRect& bb, float rounding) {
  Press p;
  p.bb = bb;
  const ImGuiID gid = ImGui::GetCurrentWindow()->GetID(id);
  if (!(p.visible = ImGui::ItemAdd(bb, gid))) return p;
  p.pressed = ImGui::ButtonBehavior(bb, gid, &p.hovered, &p.held);
  ImGui::RenderNavCursor(bb, gid, ImGuiNavRenderCursorFlags_None, rounding);
  return p;
}
static Press press(const char* id, ImVec2 size, float rounding) {
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::ItemSize(size);
  return pressAt(id, {o, o + size}, rounding);
}
static const char* visibleEnd(const char* label) { return ImGui::FindRenderedTextEnd(label); }

// The 3D button: a face over a drop of `drop` px that disappears while pressed.
static bool button3d(const char* label, const char* ic, float width, float h, float drop, float fs, Weight w,
                     ImU32 face, ImU32 shadow, ImU32 ink) {
  ImFont* f = font(w);
  const char* end = visibleEnd(label);
  const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, label, end);
  const float iw = ic ? fs + 8 : 0, r = h >= 48 ? ui::radius : ui::radiusSmall;
  if (width <= 0) width = ts.x + iw + h;  // padding of about half the height on each side
  Press p = press(label, {width, h + drop}, r);
  if (!p.visible) return false;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float dy = p.held ? drop : 0;
  const ImVec2 a = p.bb.Min + ImVec2(0, dy), b = ImVec2(p.bb.Max.x, p.bb.Min.y + h + dy);
  if (!p.held) dl->AddRectFilled(a + ImVec2(0, drop), b + ImVec2(0, drop), col(shadow), r);
  dl->AddRectFilled(a, b, col(p.hovered ? mix(face, IM_COL32_WHITE, 0.1f) : face), r);
  float x = (a.x + b.x - ts.x - iw) / 2;
  if (ic) drawIcon(dl, ic, {x + fs / 2, (a.y + b.y) / 2}, fs + 2, col(ink)), x += iw;
  dl->AddText(f, fs, {x, (a.y + b.y - ts.y) / 2}, col(ink), label, end);
  return p.pressed;
}

bool primaryButton(const char* label, const char* ic, float width) {
  const Palette& p = pal();
  return button3d(label, ic, width, 52, 5, 17, Black, p.go, p.goShadow, p.goInk);
}

bool secondaryButton(const char* label, const char* ic, float width) {
  const Palette& p = pal();
  return button3d(label, ic, width, ui::touch, 3, 15, ExtraBold, p.raised, p.raisedShadow, p.text);
}

ImU32 rankColor(int index) {
  const Palette& p = pal();
  switch (index) {
    case 0: return p.soft;                      // Beginner
    case 1: return p.go;                        // Apprentice
    case 2: return p.info;                      // Player
    case 3: return mix(p.info, p.wrong, 0.5f);  // Skilled: purple
    case 4: return p.octave;                    // Expert
    default: return p.gold;                     // Master
  }
}

bool dangerButton(const char* label, const char* ic, float width) {
  const Palette& p = pal();
  return button3d(label, ic, width, ui::touch, 3, 15, ExtraBold, p.wrong, mix(p.wrong, IM_COL32_BLACK, 0.35f), IM_COL32_WHITE);
}

bool iconButton(const char* id, const char* ic, const char* tooltip) {
  const Palette& p = pal();
  Press b = press(id, {ui::touch, ui::touch}, ui::radiusSmall);
  if (!b.visible) return false;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (b.hovered || b.held) dl->AddRectFilled(b.bb.Min, b.bb.Max, col(b.held ? mix(p.raised, p.text, 0.1f) : p.raised), ui::radiusSmall);
  drawIcon(dl, ic, b.bb.GetCenter(), 22, col(p.text));
  if (tooltip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tooltip);
  return b.pressed;
}

bool segmented(const char* id, int& v, std::initializer_list<const char*> options, float width) {
  const Palette& p = pal();
  const float pad = 4, h = 36, fs = 14;
  ImFont* f = font(ExtraBold);
  std::vector<float> w;
  float total = pad * (options.size() + 1);
  for (auto o : options) w.push_back(f->CalcTextSizeA(fs, FLT_MAX, 0, o).x + 32), total += w.back();
  if (width > total)  // stretch: each option gets an equal share of the extra
    for (auto& x : w) x += (width - total) / options.size();
  total = std::max(total, width);
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::ItemSize({total, h + pad * 2});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, o + ImVec2(total, h + pad * 2), col(p.raised), ui::radius);  // seen on the ground and in cards
  ImGui::PushID(id);
  bool changed = false;
  float x = o.x + pad;
  int i = 0;
  for (auto opt : options) {
    ImGui::PushID(i);
    Press b = pressAt("option", {{x, o.y + pad}, {x + w[i], o.y + pad + h}}, 9);
    ImGui::PopID();
    if (b.pressed && v != i) v = i, changed = true;
    const bool on = v == i;
    if (on || b.hovered) dl->AddRectFilled(b.bb.Min, b.bb.Max, col(on ? p.text : mix(p.raised, p.text, 0.1f)), 9);
    const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, opt);
    dl->AddText(f, fs, b.bb.GetCenter() - ts * 0.5f, col(on ? p.ground : p.soft), opt);
    x += w[i++] + pad;
  }
  ImGui::PopID();
  return changed;
}

bool chip(const char* label, bool on) {
  const Palette& p = pal();
  const float h = 36, fs = 13;
  ImFont* f = font(ExtraBold);
  const char* end = visibleEnd(label);
  const ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, label, end);
  Press b = press(label, {ts.x + 28, h}, h / 2);
  if (!b.visible) return false;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImU32 face = on ? p.text : b.hovered ? mix(p.raised, p.text, 0.08f) : p.raised;
  dl->AddRectFilled(b.bb.Min, b.bb.Max, col(face), h / 2);
  dl->AddText(f, fs, b.bb.GetCenter() - ts * 0.5f, col(on ? p.ground : p.soft), label, end);
  return b.pressed;
}

bool toggle(const char* label, bool* v) {
  const Palette& p = pal();
  const float tw = 44, th = 26, gap = 10;
  const char* end = visibleEnd(label);
  const ImVec2 ts = ImGui::CalcTextSize(label, end);
  const float h = std::max(th, ImGui::GetFrameHeight());
  Press b = press(label, {tw + (ts.x > 0 ? gap + ts.x : 0), h}, th / 2);
  if (b.pressed) *v = !*v;
  if (!b.visible) return b.pressed;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 t0 = {b.bb.Min.x, b.bb.Min.y + (h - th) / 2}, t1 = t0 + ImVec2(tw, th);
  dl->AddRectFilled(t0, t1, col(*v ? p.go : b.hovered ? mix(p.line, p.text, 0.15f) : p.line), th / 2);
  const float r = th / 2 - 3;
  dl->AddCircleFilled({*v ? t1.x - th / 2 : t0.x + th / 2, t0.y + th / 2}, r, col(*v ? p.goInk : p.text));
  if (ts.x > 0) dl->AddText({t1.x + gap, b.bb.Min.y + (h - ts.y) / 2}, ImGui::GetColorU32(ImGuiCol_Text), label, end);
  return b.pressed;
}

// The 3D drop under a card must be drawn before it: ImGui paints a child's background into the parent's draw list, so
// anything drawn there afterwards covers the card. beginCard() draws it with the size endCard() kept from the last frame.
static std::vector<ImGuiID> gCards;  // the cards being drawn, for endCard()

void beginCard(const char* id, ImVec2 size) {
  const ImGuiID key = ImGui::GetID(id);
  ImGuiStorage* st = ImGui::GetStateStorage();
  const ImVec2 o = ImGui::GetCursorScreenPos(), last = {st->GetFloat(key), st->GetFloat(key + 1)};
  if (last.y > 0) ImGui::GetWindowDrawList()->AddRectFilled({o.x, o.y + 5}, o + last + ImVec2(0, 5), col(pal().cardShadow), ui::radiusCard);
  gCards.push_back(key);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal().panel);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ui::radiusCard);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {20, 20});
  ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding | (size.y <= 0 ? ImGuiChildFlags_AutoResizeY : 0));
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
}

void endCard() {
  ImGui::EndChild();
  const ImVec2 size = ImGui::GetItemRectSize();
  ImGuiStorage* st = ImGui::GetStateStorage();
  st->SetFloat(gCards.back(), size.x);
  st->SetFloat(gCards.back() + 1, size.y);
  gCards.pop_back();
}

void sectionLabel(const char* text) {
  ImFont* f = font(ExtraBold);
  const float fs = 12, track = fs * 0.08f;  // ImGui has no letter spacing: one character at a time
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float x = o.x;
  for (const char* s = text; *s;) {
    const char* e = s + 1;
    while ((*e & 0xC0) == 0x80) e++;  // the rest of a UTF-8 character
    dl->AddText(f, fs, {x, o.y}, col(pal().muted), s, e);
    x += f->CalcTextSizeA(fs, FLT_MAX, 0, s, e).x + track;
    s = e;
  }
  ImGui::Dummy({x - o.x, fs * 1.4f});
}

void pageTitle(const std::string& title, const std::string& subtitle) {
  ImGui::PushFont(font(Black), 30);
  ImGui::TextWrapped("%s", title.c_str());
  ImGui::PopFont();
  if (!subtitle.empty()) {
    ImGui::PushFont(nullptr, 15);
    ImGui::PushStyleColor(ImGuiCol_Text, pal().muted);
    ImGui::TextWrapped("%s", subtitle.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  ImGui::Dummy({0, ui::grid * 2});
}

// ---------------- the rail and the tab bar ----------------
// One page: icon over its label in a w x h box at the cursor; the current page is highlighted with a green icon.
static bool railItem(const char* english, const char* ic, bool current, float w, float h) {
  const Palette& p = pal();
  const char* label = tr(english);
  Press b = press(english, {w, h}, ui::radius);
  if (!b.visible) return false;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (current || b.hovered) dl->AddRectFilled(b.bb.Min, b.bb.Max, col(p.panel), ui::radius);
  drawIcon(dl, ic, {b.bb.GetCenter().x, b.bb.Min.y + std::round(h * 0.34f)}, 24, col(current ? p.goSoft : b.hovered ? p.text : p.muted));
  ImFont* f = font(ExtraBold);
  const float fs0 = h < 64 ? 11 : 12;
  float fs = fs0;
  ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, label);
  if (ts.x > w - 4) fs *= (w - 4) / ts.x, ts = f->CalcTextSizeA(fs, FLT_MAX, 0, label);  // long translations shrink
  dl->AddText(f, fs, {b.bb.GetCenter().x - ts.x / 2, b.bb.Min.y + h - 22}, col(current || b.hovered ? p.text : p.muted), label);
  if (ts.x > 0 && b.hovered && fs < fs0) ImGui::SetTooltip("%s", label);
  return b.pressed;
}

struct RailPage { Screen page; const char* icon; const char* label; };
static const RailPage RAIL[] = {
  {Screen::Home, "house", "Home"}, {Screen::Songs, "book", "Songs"}, {Screen::Practice, "mic", "Practice"},
  {Screen::Lessons, "graduation-cap", "Lessons"}, {Screen::Import, "upload", "Import"}, {Screen::Settings, "sliders-horizontal", "Settings"},
};

void rail(App& a) {
  const Palette& p = pal();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, p.rail);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8, 16});
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
  ImGui::BeginChild("rail", {ui::rail, 0}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 4});
  // the logo: a green tile with a note, "john" under it
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float cx = o.x + ImGui::GetContentRegionAvail().x / 2;
  dl->AddRectFilled({cx - 22, o.y + 4}, {cx + 22, o.y + 48}, col(p.goShadow), ui::radius);
  dl->AddRectFilled({cx - 22, o.y}, {cx + 22, o.y + 44}, col(p.go), ui::radius);
  drawIcon(dl, "music", {cx, o.y + 22}, 26, col(p.goInk));
  const ImVec2 ts = font(Black)->CalcTextSizeA(18, FLT_MAX, 0, "john");
  dl->AddText(font(Black), 18, {cx - ts.x / 2, o.y + 50}, col(p.text), "john");
  ImGui::Dummy({0, 50 + ts.y + 18});
  const float w = 72, h = 64, x = ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - w) / 2;
  for (auto& it : RAIL) {
    if (it.page == Screen::Settings)  // Settings at the bottom
      ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), ImGui::GetWindowHeight() - 16 - h));
    ImGui::SetCursorPosX(x);
    if (railItem(it.label, it.icon, a.page == it.page, w, h)) a.page = it.page;
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
}

// Narrow windows: the rail's pages in a row along the bottom (the Phone mockup), each an equal share of the width.
void tabBar(App& a) {
  const Palette& p = pal();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, p.rail);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4, 6});
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
  ImGui::BeginChild("tabBar", {0, ui::tabBarH}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  const ImVec2 wp = ImGui::GetWindowPos();
  ImGui::GetWindowDrawList()->AddLine(wp, {wp.x + ImGui::GetWindowWidth(), wp.y}, col(p.line));
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x / std::size(RAIL), h = ui::tabBarH - 12;
  for (size_t i = 0; i < std::size(RAIL); i++) {
    ImGui::SetCursorScreenPos({o.x + i * w, o.y});
    if (railItem(RAIL[i].label, RAIL[i].icon, a.page == RAIL[i].page, w, h)) a.page = RAIL[i].page;
  }
  ImGui::EndChild();
}
