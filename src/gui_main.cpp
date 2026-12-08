// john: GUI viewer. Shows songs from the data folder as staff notation with a whistle fingering chart and technique
// marks under/over each note. Reloads automatically when the agent (john-mcp) changes a song.
#include "gui.hpp"
#include <GLFW/glfw3.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>  // InputEventsQueue: the wheel speed
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#ifdef __EMSCRIPTEN__
#include <GLFW/emscripten_glfw3.h>
#include <emscripten.h>
#endif
#ifndef GL_BGRA  // Windows' gl.h stops at OpenGL 1.1
#define GL_BGRA 0x80E1
#endif

ImFont* gMusic = nullptr;  // Bravura (SMuFL)
ImFont* gText = nullptr;
float gMusicScale = 1.0f;  // ImGui sizes fonts by line height; Bravura's is tall, so rescale to 1 em = size

std::string utf8(unsigned cp) {
  std::string s;
  if (cp < 0x80) s += char(cp);
  else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
  else { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
  return s;
}

// Translated widget label: "###" + the English text keeps the ImGui ID the same in every language ("##" would not).
std::string L(const char* english) { return std::string(tr(english)) + "###" + english; }

// A whistle or harmonica key ("Bb") spelled like key names ("Sib" with Do Re Mi keys).
std::string keyLabel(const std::string& k) {
  auto key = parseKey(k);
  return key ? tonicName(*key) : k;
}

// Instrument name in the viewer's language; a whistle's or harp's key is spelled like key names ("Flauta irlandesa em Ré").
// A custom profile (#85) keeps its own name, even with a built-in's id ("Low D Clarke" for whistle).
std::string instName(const Instrument& in) {
  if (!in.custom && in.id == "whistle") return trf("%s whistle", keyLabel(in.key).c_str());
  if (!in.custom && in.id == "harmonica" && in.key != "C") return trf("%s harmonica", keyLabel(in.key).c_str());  // C = "Harmonica"
  return tr(in.name);
}

// The Settings instrument (#84): the song list shows what it can play. One whose custom file is missing, broken or
// deleted reads as the D whistle; Settings keep its id until a real delete (#85).
Instrument myInstrument(const Settings& s) {
  if (auto i = findInstrument(s.instrument, s.whistle, s.harp)) return *i;
  return instrumentOf(Song{});
}

// An instrument's name by id, in the given whistle/harp key if it has one; the id itself if it is gone.
std::string instName(const std::string& id, const std::string& whistle, const std::string& harp) {
  auto in = findInstrument(id, whistle, harp);
  if (!in) in = findInstrument(id);
  return in ? instName(*in) : id;
}

// JOHN_SNAPSHOT (dev aid): the frame just rendered, as an uncompressed 32-bit .tga.
static void writeSnapshot(const char* snapshot, int w, int h) {
  std::vector<unsigned char> px((size_t)w * h * 4);
  glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
  FILE* f = fopen(snapshot, "wb");
  unsigned char hdr[18] = {0, 0, 2};
  hdr[12] = w & 255; hdr[13] = w >> 8; hdr[14] = h & 255; hdr[15] = h >> 8; hdr[16] = 32;
  if (f) { fwrite(hdr, 1, 18, f); fwrite(px.data(), 1, px.size(), f); fclose(f); }
}

// JOHN_SNAPSHOT_* (dev aid, read once and only with JOHN_SNAPSHOT): the state to snapshot, set without clicking.
// How to snapshot each window: kb/notes/gui-snapshot-convert-full-image.md, scripts/snap.sh.
struct Snap { int frames = 5, cursor = -1; std::vector<float> mic, level; std::optional<std::vector<int>> review; bool partial = false, low = false; };

// JOHN_SNAPSHOT_PAGE's words, in Screen order
static const char* PAGES[] = {"home", "songs", "practice", "lessons", "import", "settings"};
static const float WHEEL = 0.6f;  // scroll speed: 3 lines per wheel step instead of ImGui's 5

static Snap snapSetup(App& a) {
  auto env = [](const char* k) { const char* v = std::getenv(k); return std::string(v ? v : ""); };
  auto list = [](const std::string& v) {
    std::vector<std::string> out;
    for (size_t i = 0; i < v.size();) {
      size_t j = std::min(v.find(',', i), v.size());
      if (j > i) out.push_back(v.substr(i, j - i));
      i = j + 1;
    }
    return out;
  };
  auto num = [&](const char* k, int def) { auto v = env(k); return v.empty() ? def : std::atoi(v.c_str()); };
  Snap sn;
  sn.frames = std::max(1, num("JOHN_SNAPSHOT_FRAMES", 5));
  sn.cursor = num("JOHN_SNAPSHOT_CURSOR", -1);
  a.snapHover = num("JOHN_SNAPSHOT_HOVER", -1);
  if (auto id = env("JOHN_SNAPSHOT_SONG"); !id.empty()) { a.follow = false; open(a, id); a.page = Screen::Practice; }
  a.set.onboarded = a.saved.onboarded = true;  // every snapshot has a new data folder: onboarding only when asked for
  for (auto& w : list(env("JOHN_SNAPSHOT_OPEN"))) {  // the windows that became pages open their page
    if (w == "settings") a.page = Screen::Settings;
    else if (w.rfind("onboarding", 0) == 0) openOnboarding(a, w.size() > 11 ? w.substr(11) : "");
    else if (w == "range-test") a.showRange = true, a.rangeFrom = myInstrument(a.set), a.page = Screen::Settings;
    else if (w == "add-instrument") a.addingInstrument = true, a.settingsSection = 0, a.page = Screen::Settings;
    else if (w == "delete-all") a.askDeleteAll = true, a.settingsSection = 5, a.page = Screen::Settings;  // its confirmation
    else if (w.rfind("techniques", 0) == 0)  // Practice's Techniques card, for the note techniques:<event>
      a.showTechniques = true, a.sel = w.size() > 11 ? std::atoi(w.c_str() + 11) : -1, a.page = Screen::Practice;
    else if (w.rfind("find-level", 0) == 0) snapPlacement(a, w.size() > 11 ? w.substr(11) : "");  // scores: find-level:90:40
    else if (w == "import") a.page = Screen::Import;
    else if (w == "instruments") a.switcherOpen = true, a.page = Screen::Songs;  // the Playing on popup
#ifndef __EMSCRIPTEN__
    else if (w == "import-audio") openImport(a);
#endif
    else if (auto in = w.rfind("instrument-editor:", 0) == 0 ? findInstrument(w.substr(18)) : std::nullopt) {
      a.editing = in, a.editingNew = false, a.page = Screen::Settings;  // as Settings' Edit button
      snprintf(a.editName, sizeof a.editName, "%s", in->name.c_str());
    } else fprintf(stderr, "JOHN_SNAPSHOT_OPEN: unknown window or instrument %s\n", w.c_str());
  }
  if (auto im = env("JOHN_SNAPSHOT_IMPORT"); !im.empty()) {  // <abc|file|photo|audio>[:<path>]: the Import page's source and its file
    const std::string src = im.substr(0, im.find(':')), path = im.find(':') == std::string::npos ? "" : im.substr(im.find(':') + 1);
    a.page = Screen::Import;
    a.importSrc = src == "file" ? 1 : src == "photo" ? 2 : src == "audio" ? 3 : 0;
    if (src == "abc") {  // the file's text in the paste box
      std::ifstream f(path);
      std::stringstream ss;
      ss << f.rdbuf();
      snprintf(a.abcText.data(), a.abcText.size(), "%s", ss.str().c_str());
    } else if (src == "file") snprintf(a.abcPath, sizeof a.abcPath, "%s", path.c_str());
#ifndef __EMSCRIPTEN__
    else if (src == "audio") snprintf(a.importPath, sizeof a.importPath, "%s", path.c_str());
#endif
  }
  if (auto sec = env("JOHN_SNAPSHOT_SECTION"); !sec.empty()) {  // Settings' section: its word, in list order
    static const char* words[] = {"instruments", "sheet", "sound", "mic", "language", "songs"};
    auto it = std::find(std::begin(words), std::end(words), sec);
    if (it != std::end(words)) a.settingsSection = int(it - std::begin(words)), a.page = Screen::Settings;
    else fprintf(stderr, "JOHN_SNAPSHOT_SECTION: unknown section %s\n", sec.c_str());
  }
  for (auto& hz : list(env("JOHN_SNAPSHOT_MIC"))) sn.mic.push_back(std::strtof(hz.c_str(), nullptr));
  if (a.showRange)  // one Hz per take: lowest, highest
    for (size_t i = 0; i < 2 && i < sn.mic.size(); i++) a.rangeNote[i] = sungNote({sn.mic[i]});
  else if (!sn.mic.empty()) a.listen = true, a.mode = App::PlayAlong;  // never opens the mic: snapFrame() fills in what it heard
  for (auto& v : list(env("JOHN_SNAPSHOT_LEVEL"))) sn.level.push_back(std::strtof(v.c_str(), nullptr));
  if (!sn.level.empty()) a.listen = true;  // the meter, without opening the mic
  if (a.listen && !a.showRange) a.page = Screen::Practice;  // the transport shows the mic
  if (std::getenv("JOHN_SNAPSHOT_REVIEW")) {  // the end-of-run review; the values are the last scores before it
    sn.review.emplace();
    for (auto& v : list(env("JOHN_SNAPSHOT_REVIEW")))
      if (isdigit((unsigned char)v[0])) sn.review->push_back(std::atoi(v.c_str()));
      else sn.partial |= v == "partial", sn.low |= v == "low";  // a run that doesn't count for the best score; a low score
    a.page = Screen::Practice;
  }
  if (auto pg = env("JOHN_SNAPSHOT_PAGE"); !pg.empty()) {
    auto it = std::find(std::begin(PAGES), std::end(PAGES), pg);
    if (it != std::end(PAGES)) a.page = Screen(it - std::begin(PAGES));
    else fprintf(stderr, "JOHN_SNAPSHOT_PAGE: unknown page %s\n", pg.c_str());
  }
  return sn;
}

// Each frame after practiceUpdate(): the cursor, and play-along with the faked mic. The k-th Hz is what the mic heard
// on the k-th note played (graded like play-along, 0 = silence), the last one is what it hears now.
static void snapFrame(App& a, const Snap& sn) {
  if (sn.cursor >= 0) a.cursor = sn.cursor;
  if (sn.review && a.song && !a.review) {  // a made-up run of the open song in wait for me: some wrong notes, octaves, short holds
    std::vector<NoteResult> run;
    for (int k = 0; k < (int)a.order.size(); k++) {
      const int ev = a.order[k];
      const Event& e = a.song->events[ev];
      if (e.kind != Kind::Note || tiedFrom(*a.song, ev)) continue;
      const int n = (int)run.size();
      const double beats = noteBeats(*a.song, a.order, k);
      NoteResult r{ev, n % 9 == 4 || (sn.low && n % 3) ? NoteGrade::Wrong : n % 13 == 7 ? NoteGrade::Octave : NoteGrade::Good};
      r.heard = r.grade == NoteGrade::Wrong ? e.midi - 2 : r.grade == NoteGrade::Octave ? e.midi + 12 : 0;
      r.hold = holdLength(beats, a.bpm, beats * 60 / a.bpm * (n % 6 == 5 ? 0.6 : 1));
      run.push_back(r);
    }
    SongProgress before;
    before.last = *sn.review, before.plays = (int)before.last.size();
    for (int s : before.last) before.best = std::max(before.best, s);
    RunSummary r = summarize(*a.song, run);
    r.whole = !sn.partial;
    showReview(a, r, before);
  }
  if (!a.listen || sn.mic.empty() || !a.song) return;
  const Instrument me = myInstrument(a.set);
  auto heard = [&](float hz) { return hz > 0 ? (float)writtenMidiFromFreq(hz, me.octave) : 0.0f; };
  size_t k = 0;
  App::Grade g = App::None;
  int hm = 0;
  for (int ev : a.order) {
    const Event& e = a.song->events[ev];
    if (e.kind != Kind::Note) continue;
    if (!tiedFrom(*a.song, ev)) {  // a tied note keeps the grade of the note it continues
      if (k == sn.mic.size()) break;
      const float h = heard(sn.mic[k++]);
      MicNote m = judgeNote(h, e.midi, a.set.tolerance, me);
      g = m == MicNote::Right ? App::Good : m == MicNote::Octave ? App::Octave : App::Miss;
      hm = g == App::Good || h == 0 ? 0 : (int)std::lround(h);
    }
    a.grades[ev] = g;
    a.heardMidi[ev] = hm;  // what was played instead, for the coach's tips
  }
  a.heard = heard(sn.mic.back());
}

// JOHN_SNAPSHOT_LEVEL, after snapFrame(): the meter's level (and peak), held for 5 s with JOHN_SNAPSHOT_MIC's last pitch,
// so the hint is the one the core gives for it. Under the gate that pitch isn't heard, only "too quiet".
static void snapLevel(App& a, const Snap& sn) {
  if (sn.level.empty()) return;
  a.level = sn.level[0], a.peak.peak = sn.level.back();
  const bool pitched = !sn.mic.empty() && sn.mic.back() > 0;
  if (a.level <= a.set.gate) a.heard = 0;
  a.hints = {};
  for (int k = 0; k < 5; k++) a.hints.update(a.level, a.set.gate, pitched, a.audio.micRate(), a.audio.micRate());
}

int main() {
  try { installBundledSongs(); } catch (...) {}
  if (!glfwInit()) return 1;
#ifndef __EMSCRIPTEN__  // the web gets WebGL and imgui's default "#version 100" shaders
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
  const char* snapW = std::getenv("JOHN_SNAPSHOT") ? std::getenv("JOHN_SNAPSHOT_WIDTH") : nullptr;  // a narrow window
  const char* snapH = std::getenv("JOHN_SNAPSHOT") ? std::getenv("JOHN_SNAPSHOT_HEIGHT") : nullptr;  // a phone's 844
  GLFWwindow* win = glfwCreateWindow(snapW ? std::max(320, std::atoi(snapW)) : 1400, snapH ? std::max(320, std::atoi(snapH)) : 900,
                                     "John", nullptr, nullptr);
  if (!win) return 1;
#ifdef __EMSCRIPTEN__
  emscripten_glfw_make_canvas_resizable(win, "window", nullptr);  // the canvas fills the browser window
#endif
  glfwMakeContextCurrent(win);
  glfwSwapInterval(1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  ImGui::GetStyle().FontSizeBase = 16.0f;
  loadFonts();
  const char* snapshot = std::getenv("JOHN_SNAPSHOT");  // dev aid: write the window to a .tga after a few frames and exit
  ImGui_ImplGlfw_InitForOpenGL(win, !snapshot);  // a snapshot ignores the real mouse and keyboard: same image every run
#ifdef __EMSCRIPTEN__
  ImGui_ImplOpenGL3_Init(nullptr);
#else
  ImGui_ImplOpenGL3_Init("#version 150");
  glfwSetDropCallback(win, [](GLFWwindow*, int n, const char** paths) { if (n > 0) gDropped = paths[0]; });
#endif

  App a;
  auto applyLanguage = [&a](const std::string& code) {
    a.english = !setLanguage(code.empty() ? systemLanguage() : code);
    for (auto& [id, m] : a.meta) m.mtime = {};  // reload the song list's titles in the new language
    a.lastPoll = -1;
  };
  std::string lang = a.set.language;  // language currently applied
  applyLanguage(lang);
  const Snap sn = snapshot ? snapSetup(a) : Snap{};
  int light = -1;  // theme currently applied
  int frame = 0;
  auto step = [&]() -> bool {  // one frame; false = stop
    if (gMusic && frame == 1) {  // measure a notehead (1.18 staff spaces = 0.295 em) once the font is usable
      float w = gMusic->CalcTextSizeA(100, FLT_MAX, 0, utf8(HeadBlack).c_str()).x;
      if (w > 0) gMusicScale = 29.5f / w;
    }
    // A click or key shows its effect a frame or two later (ImGui), so after input run a few frames without waiting:
    // idling on the 0.5 s wait right after a click made selecting a song feel laggy.
    static int burst = 0;
    bool live = snapshot || a.audio.playing() || a.audio.micOn() || burst > 0;  // the mic: play-along or Find my range
#ifdef __EMSCRIPTEN__
    live = true;  // the browser paces the frames; the GLFW port has no glfwWaitEventsTimeout
#endif
    if (live) glfwPollEvents(), burst = std::max(0, burst - 1);
    else {  // idle cheaply, still notice agent edits
      const double t0 = glfwGetTime();
      glfwWaitEventsTimeout(0.5);
      if (glfwGetTime() - t0 < 0.45) burst = 6;  // woken by input, not the timeout
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    if (snapshot) io.AddMousePosEvent(a.snapMouse.x, a.snapMouse.y);  // overrides the polled real cursor
    // Wheel speed: ImGui scrolls 5 lines per wheel step, too fast with our 16 px+ text. Scale the wheel events queued
    // since the last frame (the ones left over from it are at the front and were scaled already). Desktop and web
    // both queue wheel events here (GLFW callback, Emscripten wheel callback).
    // ponytail: reads ImGui's internal event queue; if a new ImGui changes it, scale in the GLFW/Emscripten callbacks.
    static int scaled = 0;
    ImVector<ImGuiInputEvent>& events = ImGui::GetCurrentContext()->InputEventsQueue;
    for (int i = std::min(scaled, events.Size); i < events.Size; i++)
      if (events[i].Type == ImGuiInputEventType_MouseWheel) events[i].MouseWheel.WheelX *= WHEEL, events[i].MouseWheel.WheelY *= WHEEL;
    ImGui::NewFrame();
    scaled = events.Size;
    if (io.MouseDelta.x || io.MouseDelta.y || io.MouseWheel || io.MouseWheelH || ImGui::IsAnyMouseDown() ||
        io.InputQueueCharacters.Size || ImGui::IsAnyItemActive())
      burst = 6;  // still busy: keep the frames coming
    try { poll(a); } catch (const std::exception&) {}  // e.g. data folder briefly unavailable; retry next poll
    importPoll(a);  // may open a song and switch to Practice: before practiceUpdate() syncs the practice state to it
    practiceUpdate(a, io.DeltaTime);
    if (snapshot) snapFrame(a, sn), snapLevel(a, sn);
    if (a.set.light != light) applyTheme(light = a.set.light);
    if (!a.busy) {  // the transcription thread reads them (tr(), keyName())
      if (a.set.language != lang) applyLanguage(lang = a.set.language);
      setSolfege(a.set.solfege, a.set.solfegeKeys);
    }
    a.audio.metronome = a.set.metronome;
    a.audio.volume = a.set.volume;

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    const bool narrow = ui::narrow();  // phones, narrow windows: a bottom tab bar instead of the rail, less padding
    if (!narrow) rail(a), ImGui::SameLine(0, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, narrow ? ImVec2(16, 16) : ImVec2(32, 24));
    ImGui::BeginChild(PAGES[(int)a.page], {0, narrow ? -ui::tabBarH : 0}, ImGuiChildFlags_AlwaysUseWindowPadding);  // one scroll position per page
    ImGui::PopStyleVar();
    switch (a.page) {
      case Screen::Home: homePage(a); break;
      case Screen::Songs: songsPage(a); break;
      case Screen::Practice: practicePage(a); break;
      case Screen::Lessons: lessonsPage(a); break;
      case Screen::Import: importPage(a); break;
      case Screen::Settings: settingsPage(a); break;
    }
    ImGui::EndChild();
    if (narrow) ImGui::SetCursorScreenPos({0, io.DisplaySize.y - ui::tabBarH}), tabBar(a);  // flush with the bottom
    ImGui::End();
    instrumentEditor(a);
    rangeWindow(a);
    onboarding(a);  // over everything, until finished or skipped
    if (a.set != a.saved && !ImGui::IsAnyItemActive()) {  // save on change, once a slider drag ends
      a.saved = a.set;
      try { saveSettings(a.set); } catch (const std::exception&) {}
    }

    ImGui::Render();
    int w, h;
    glfwGetFramebufferSize(win, &w, &h);
    glViewport(0, 0, w, h);
    const ImVec4 bg = ImGui::ColorConvertU32ToFloat4(pal().ground);
    glClearColor(bg.x, bg.y, bg.z, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (snapshot && frame == sn.frames) {
      writeSnapshot(snapshot, w, h);
      return false;
    }
    glfwSwapBuffers(win);
    frame++;
    return true;
  };
#ifdef __EMSCRIPTEN__
  // the browser drives the frames; main() never returns, so App and the window stay alive
  emscripten_set_main_loop_arg([](void* f) { (*static_cast<decltype(step)*>(f))(); }, &step, 0, true);
#else
  while (!glfwWindowShouldClose(win) && step()) {}
#endif
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwTerminate();
}
