// The Home page: continue the open song, and the first lessons.
#include "gui.hpp"
#include <algorithm>

void homePage(App& a) {
  pageTitle(tr("Welcome to John"), trf("Your %s is ready.", instName(myInstrument(a.set)).c_str()));
  beginCard("continue", {std::min(ImGui::GetContentRegionAvail().x, 760.0f), 0});
  if (a.song) {
    const Song& s = *a.song;
    sectionLabel(tr("CONTINUE"));
    ImGui::PushFont(font(Black), 22);
    ImGui::TextWrapped("%s", songText(s, s.title).c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("%s  |  %s%s", keyName(s.key).c_str(), s.meter.c_str(), s.tempo ? ("  |  " + std::to_string(s.tempo) + " bpm").c_str() : "");
    if (primaryButton(L("Resume").c_str(), "play")) a.page = Screen::Practice;
  } else {
    sectionLabel(tr("START HERE"));
    ImGui::TextWrapped("%s", tr("Pick a song to practise first."));
    if (primaryButton(L("Choose a song").c_str(), "book")) a.page = Screen::Songs;
  }
  endCard();

  const auto ids = lessonIds(a);
  if (ids.empty()) return;
  ImGui::Dummy({0, ui::grid * 4});
  ImGui::PushFont(font(Black), 20);
  ImGui::TextUnformatted(tr("Lessons"));
  ImGui::PopFont();
  ImGui::SameLine();
  if (ImGui::TextLink(L("See all").c_str())) a.page = Screen::Lessons;
  const float w = 180;
  for (size_t i = 0; i < ids.size(); i++) {  // the first row of lessons
    if (i) {
      ImGui::SameLine(0, 12);
      if (ImGui::GetContentRegionAvail().x < w) break;
    }
    if (lessonTile(a, ids[i], (int)i + 1, w)) practice(a, ids[i]);
  }
}
