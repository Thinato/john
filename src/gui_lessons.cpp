// The Lessons page: the songs in the Lessons folder as tiles that open in Practice. Home shows the first ones too.
#include "gui.hpp"

std::vector<std::string> lessonIds(App& a) {
  std::vector<std::string> ids;  // listSongs() order: lesson-1-..., lesson-2-...
  for (auto& id : a.ids)
    if (a.meta[id].folder == "Lessons") ids.push_back(id);
  return ids;
}

// Lesson n: its number in a badge, "LESSON n" and the title; the open song is outlined in green. Keyboard-focusable.
bool lessonTile(App& a, const std::string& id, int n, float w) {
  const Palette& p = pal();
  const float h = 120, drop = 4;
  ImGui::PushID(id.c_str());
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton("lesson", {w, h + drop}, ImGuiButtonFlags_EnableNav);
  const bool hot = ImGui::IsItemHovered(), now = id == a.current;
  if (hot) ImGui::SetTooltip("%s", a.meta[id].title.c_str());  // long titles are cut
  ImGui::PopID();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 e = {o.x + w, o.y + h};
  dl->AddRectFilled({o.x, o.y + drop}, {e.x, e.y + drop}, p.cardShadow, 14);
  dl->AddRectFilled(o, e, now ? p.goTint : hot ? p.raised : p.panel, 14);
  if (now) dl->AddRect(o, e, p.go, 14, 2.0f);
  const ImVec2 badge = {o.x + 30, o.y + 30};
  dl->AddCircleFilled(badge, 16, now ? p.go : p.raised);
  if (now) drawIcon(dl, "play", badge, 16, p.goInk);
  else {
    const std::string num = std::to_string(n);
    const ImVec2 ts = font(Black)->CalcTextSizeA(15, FLT_MAX, 0, num.c_str());
    dl->AddText(font(Black), 15, {badge.x - ts.x / 2, badge.y - ts.y / 2}, p.muted, num.c_str());
  }
  dl->AddText(font(ExtraBold), 12, {o.x + 14, o.y + 56}, p.muted, trf("LESSON %d", n).c_str());
  std::string title = a.meta[id].title;  // "Lesson 5: Ode to Joy" -> "Ode to Joy": the tile already says LESSON 5
  if (size_t c = title.find(": "); c != std::string::npos && c < 16 && c > 0 && isdigit((unsigned char)title[c - 1])) title.erase(0, c + 2);
  dl->PushClipRect(o, e, true);
  dl->AddText(font(ExtraBold), 15, {o.x + 14, o.y + 74}, p.text, title.c_str(), nullptr, w - 28);
  dl->PopClipRect();
  return pressed;
}

void lessonsPage(App& a) {
  pageTitle(tr("Lessons"), tr("Step by step from your first notes: open one and play along."));
  const auto ids = lessonIds(a);
  if (ids.empty()) ImGui::TextWrapped("%s", tr("No lessons in this data folder."));
  const float w = 200;
  for (size_t i = 0; i < ids.size(); i++) {
    if (i) {  // as many per row as fit
      ImGui::SameLine(0, 12);
      if (ImGui::GetContentRegionAvail().x < w) ImGui::NewLine();
    }
    if (lessonTile(a, ids[i], (int)i + 1, w)) practice(a, ids[i]);
  }
}
