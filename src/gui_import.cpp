// The Import page (#24): four sources (paste ABC, ABC or MusicXML file, photo or PDF through the web's music reader #75,
// recording: desktop transcription on a worker thread), a panel for the chosen one and the "About the song" aside.
// importPoll() runs every frame, on any page.
#define IMGUI_DEFINE_MATH_OPERATORS
#include "gui.hpp"
#include <imgui_internal.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifndef __EMSCRIPTEN__
std::string gDropped;  // a file dropped on the window (GLFW drop callback), for Import audio

void openImport(App& a) {
  a.page = Screen::Import;
  a.importSrc = 3;
  a.importError.clear();
  a.importNote.clear();
  if (!a.busy) a.importInst = myInstrument(a.set).id;  // default from Settings (the D whistle if mine is missing)
}

// Import audio: transcribe a recording into a new song. importAudio() runs on a worker thread so the GUI never
// blocks; the main loop polls the future and opens the song in Practice when it is ready.
static void audioPoll(App& a) {
  if (!gDropped.empty()) {
    snprintf(a.importPath, sizeof a.importPath, "%s", gDropped.c_str());
    gDropped.clear();
    openImport(a);
  }
  if (a.busy && a.importing.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    a.busy = false;
    try {
      Song s = a.importing.get();
      if (!a.importFolder.empty()) s.folder = a.importFolder, saveSong(s);
      open(a, s.id);
      std::istringstream notes(s.notes);  // with separation the window stays open to say whether Demucs ran
      for (std::string l; std::getline(notes, l);)
        if (l.rfind("separation:", 0) == 0) a.importNote = l;
      if (a.importNote.empty()) a.page = Screen::Practice;
    } catch (const std::exception& e) {
      a.importError = trf("Couldn't transcribe this file: %s", e.what());
    }
  }
}

// Transcribe on a worker thread, after checking the fields; what is wrong goes to importError.
static void startTranscribe(App& a) {
  auto num = [](const char* t, double& v) {  // blank = 0
    char* e;
    v = strtod(t, &e);
    while (*e == ' ') e++;
    return *e == 0 && v >= 0;
  };
  double start, end, bpm;
  TranscribeOptions o;
  o.meter = parseMeter(a.importMeter);
  o.instrument = a.importInst;
  o.recordingInstrument = a.importRec;
  o.separate = a.importSep == 1 ? "vocals" : a.importSep == 2 ? "other" : "";
  o.rubato = a.importRubato;
  std::error_code ec;
  if (!fs::is_regular_file(a.importPath, ec)) a.importError = tr("File not found.");
  else if (!num(a.importStart, start) || !num(a.importEnd, end)) a.importError = tr("Start and end are seconds into the recording.");
  else if (!num(a.importTempo, bpm)) a.importError = tr("Tempo is quarter notes per minute, or blank to detect it.");
  else if (o.meter.empty() && a.importMeter[strspn(a.importMeter, " ")]) a.importError = tr("Meter is like 4/4, 3/4 or 6/8, or blank to detect it.");
  else {
    a.importError.clear();
    a.importNote.clear();
    o.bpm = bpm;
    a.busy = true;
    a.importing = std::async(std::launch::async, [path = std::string(a.importPath), start, end, o] { return importAudio(path, start, end, o); });
  }
}
#endif

#ifdef __EMSCRIPTEN__
// Browser file picker. ABC and MusicXML files are written to /picked/<name> (memory, not IndexedDB); abcWindow()
// imports them on the next frame. Images and PDFs go to the sheet-music reader (web/omr/omr.js, #75), which reads them
// next to this module and writes /omr/result.musicxml and /omr/original when done. Called from an ImGui button, which
// runs within the click's user activation the browser requires.
EM_JS(void, pickFile, (), {
  var input = document.createElement('input');
  input.type = 'file';
  input.multiple = true;
  input.accept = '.abc,.txt,text/plain,.musicxml,.xml,.mxl,image/*,.heic,.heif,.pdf,application/pdf';
  input.onchange = async function() {
    var exts = ['pdf', 'png', 'jpg', 'jpeg', 'webp', 'gif', 'bmp', 'heic', 'heif', 'avif'];  // no regexes: EM_JS is a C string
    var picture = (f) => f.type.startsWith('image/') || f.type == 'application/pdf' || exts.includes(f.name.split('.').pop().toLowerCase());
    var files = Array.from(input.files);
    for (var f of files.filter((f) => !picture(f))) {
      var data = new Uint8Array(await f.arrayBuffer());
      try { FS.mkdir('/picked'); } catch (e) {}
      FS.writeFile('/picked/' + f.name, data);
    }
    var pictures = files.filter(picture);
    if (pictures.length) (await import('./omr/omr.js')).read(pictures, FS);
  };
  input.click();
});
EM_JS_DEPS(omr, "$stringToNewUTF8");
// The reader's state as JSON (omr.js `state`: stage idle/open/download/start/read/done/error, ...); free() it.
EM_JS(char*, omrState, (), { return stringToNewUTF8(JSON.stringify(globalThis.johnOmr ? globalThis.johnOmr.state : {stage: 'idle'})); });
EM_JS(void, omrCancel, (), { if (globalThis.johnOmr) globalThis.johnOmr.cancel(); });  // stop, and back to idle

static std::optional<Original> loadOriginal(const std::string& bytes) {  // width, height (uint32 LE), RGBA
  uint32_t w = 0, h = 0;
  if (bytes.size() < 8) return std::nullopt;
  memcpy(&w, bytes.data(), 4);
  memcpy(&h, bytes.data() + 4, 4);
  if (!w || !h || bytes.size() != 8 + (size_t)w * h * 4) return std::nullopt;
  Original o{0, (int)w, (int)h};
  glGenTextures(1, &o.tex);
  glBindTexture(GL_TEXTURE_2D, o.tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, o.w, o.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data() + 8);
  return o;
}
#endif

static std::optional<std::string> readText(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return std::nullopt;
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// The instrument the Import song window imports for: the user's pick, else Settings' instrument and harp.
static Song importLike(const App& a) {
  Song like;
  const Instrument me = myInstrument(a.set);  // the D whistle while my custom instrument's file is missing
  like.instrument = a.abcInst.empty() ? me.id : a.abcInst;
  like.whistle = a.abcWhistle.empty() ? (me.id == "whistle" && !me.key.empty() ? me.key : a.set.whistle) : a.abcWhistle;
  like.harp = a.abcHarp.empty() ? a.set.harp : a.abcHarp;
  like.folder = a.importFolder;
  return like;
}

// Every tune in the ABC, or the MusicXML score (text or .mxl bytes), becomes a song for the window's instrument
// (importLike); the first one is opened. A song with many notes out of that instrument's range gets a line pointing to
// Play in key (#67); nothing is transposed. Returns the new songs' ids. A single song with nothing to report opens in
// Practice (`go`); otherwise the page stays and shows what John says.
static std::vector<std::string> importText(App& a, const std::string& data, const std::string& source, bool go = true) {
  Song like = importLike(a);
  like.source = source;
  a.abcError.clear();
  a.abcResult.clear();
  std::vector<std::string> ids;
  try {
    auto r = importSongs(data, like);  // saveSong() calls persist() on the web
    std::error_code ec;
    for (auto& x : r) {
      a.newestSeen = std::max(a.newestSeen, fs::last_write_time(songPath(x.song.id), ec));  // poll() mustn't follow to the last
      for (auto& w : x.warnings) a.abcResult += "\n" + w;
      ids.push_back(x.song.id);
      int notes = 0, out = rangeCost(x.song, instrumentOf(x.song), 0).out;
      for (auto& e : x.song.events) notes += e.kind == Kind::Note;
      if (out * 100 >= notes * PLAYABLE_PERCENT && out > 0)  // ponytail: "many" = PLAYABLE_PERCENT of the notes; a lone stray note isn't worth a line
        a.abcResult += "\n" + (r.size() > 1 ? songText(x.song, x.song.title) + ": " : std::string()) +
                       trf("%d of %d notes are out of the %s's range. To move the song, pick another key in Play in key next to the sheet.", out, notes, instName(instrumentOf(x.song)).c_str());
    }
    a.abcResult = trf("Imported %d song(s).", (int)r.size()) + a.abcResult;
    open(a, r[0].song.id);
    a.lastPoll = -1;  // list them now
    if (go && r.size() == 1 && a.abcResult.find('\n') == std::string::npos) practice(a, r[0].song.id);
  } catch (const std::exception& e) {
    a.abcError = tr(std::string(e.what()));
  }
  return ids;
}

#ifdef __EMSCRIPTEN__
// The image reader is done (omr.js wrote /omr/result.musicxml): check the first line's key (checkFirstLineKey), import
// the score and keep the first page to show next to the new songs.
static void importRead(App& a, std::string xml, const json& state) {
  auto key = checkFirstLineKey(xml);
  auto ids = importText(a, xml, state.value("name", ""), false);  // stay: the notes below and the original are worth a look
  if (ids.empty()) return;
  auto sig = [](int fifths) { return keyName(Key{fifths, "maj"}); };
  if (key && key->fixed)
    a.abcResult += "\n" + trf("The first line had no key signature but the rest is in %s, so John used that key for the first line too. Check it against the original.", sig(key->rest).c_str());
  else if (key)
    a.abcResult += "\n" + trf("The first line is in %s but the rest is in %s. Check the key against the original.", sig(key->first).c_str(), sig(key->rest).c_str());
  if (state.value("upscaled", 0) > 0) a.abcResult += "\n" + std::string(tr("The image was small, so John enlarged it 2x before reading."));
  a.abcResult += "\n" + trf("Read %d page(s) in %.1f s.", state.value("pages", 1), state.value("ms", 0) / 1000.0);
  auto px = readText("/omr/original");
  std::error_code ec;
  fs::remove("/omr/original", ec);
  if (auto o = px ? loadOriginal(*px) : std::nullopt) {
    a.originals.push_back(*o);
    for (auto& id : ids) a.originalOf[id] = a.originals.size() - 1;
    a.showOriginal = true;
  }
}
#endif

#ifndef __EMSCRIPTEN__
static void importFile(App& a) {
  std::error_code ec;
  auto text = fs::is_regular_file(a.abcPath, ec) ? readText(a.abcPath) : std::nullopt;
  if (text) importText(a, *text, fs::path(a.abcPath).filename().string());
  else { a.abcResult.clear(); a.abcError = tr("File not found."); }
}
#endif

// Files picked on the web (and what the image reader read), or an ABC or MusicXML file dropped on the desktop window.
static void songPoll(App& a) {
#ifdef __EMSCRIPTEN__
  std::error_code ec;
  std::vector<fs::path> picked;
  for (auto& e : fs::directory_iterator("/picked", ec)) picked.push_back(e.path());
  for (auto& p : picked) {
    auto text = readText(p);
    fs::remove(p, ec);
    if (text) importText(a, *text, p.filename().string());
  }
  json omr = json::parse(std::unique_ptr<char, decltype(&free)>(omrState(), free).get());
  const std::string stage = omr.value("stage", "idle");
  if (auto xml = readText("/omr/result.musicxml")) {
    fs::remove("/omr/result.musicxml", ec);
    importRead(a, *xml, omr);
    omrCancel();
  } else if (stage == "error") {
    const std::string err = omr.value("error", "");
    a.abcResult.clear();
    a.abcError = err == "heic"       ? tr("This browser can't open HEIC photos. Save the photo as JPG or PNG and open that.")
                 : err == "decode"   ? tr("Couldn't open this image.")
                 : err == "pdf"      ? tr("Couldn't open this PDF.")
                 : err == "download" ? tr("Couldn't download the music reader. Check the internet connection and try again.")
                                     : tr("Couldn't read this sheet music.");
    a.abcError += " (" + omr.value("detail", "") + ")";
    omrCancel();
  }
#else
  if (!gDropped.empty()) {  // ABC and MusicXML only: anything else stays for Import audio
    std::string ext = fs::path(gDropped).extension().string();
    for (auto& c : ext) c = (char)tolower((unsigned char)c);
    if (ext == ".abc" || ext == ".musicxml" || ext == ".xml" || ext == ".mxl") {
      snprintf(a.abcPath, sizeof a.abcPath, "%s", gDropped.c_str());  // the page shows how it fits; Import does the rest
      gDropped.clear();
      a.page = Screen::Import;
      a.importSrc = 1;
      a.abcError.clear();
      a.abcResult.clear();
    }
  }
#endif
}
// ---------------- the page (#24) ----------------
enum Src { SrcAbc, SrcFile, SrcPhoto, SrcAudio };  // App::importSrc
static const char* DOCS_URL = "https://github.com/Thinato/john/blob/main/docs/mcp-tools.md";

// What reading the pasted text, or the chosen file, says: its title and how it fits my instrument. Redone only when the
// text, the path or the instrument changes (the paste box holds up to 128 KB).
struct Preview { size_t key = 0; bool ok = false; std::string title, summary, error; Playability play; };

static const Preview& preview(const App& a) {
  static Preview p;
  const Song like = importLike(a);
  const Instrument me = myInstrument(a.set);
  const bool file = a.importSrc == SrcFile;
  const char* text = file ? a.abcPath : a.abcText.data();
  const size_t key = std::hash<std::string>{}(std::string(text) + '\n' + std::to_string(a.importSrc) + me.id + me.key + like.instrument + like.whistle + like.harp);
  if (key == p.key) return p;
  p = {};
  p.key = key;
  if (!*text) return p;
  try {
    std::string data = text;
    if (file) {
      std::error_code ec;
      auto t = fs::is_regular_file(text, ec) ? readText(text) : std::nullopt;
      if (!t) return p.error = tr("File not found."), p;
      data = *t;
    }
    Song s = (isMusicXml(data) ? importMusicXml(data) : importAbc(data)).song;
    s.instrument = like.instrument, s.whistle = like.whistle, s.harp = like.harp;
    p.title = s.title;
    p.summary = trf("Reads as %s, %s.", keyName(s.key).c_str(), s.meter.c_str());
    p.play = playability(s, me);
    p.ok = true;
  } catch (const std::exception& e) {
    p.error = tr(std::string(e.what()));
  }
  return p;
}

static void label(const char* s) {  // a small bold caption above a field
  ImGui::PushFont(font(ExtraBold), 12);
  ImGui::PushStyleColor(ImGuiCol_Text, pal().muted);
  ImGui::TextUnformatted(s);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

static void muted(const char* s) {
  ImGui::PushStyleColor(ImGuiCol_Text, pal().muted);
  ImGui::TextWrapped("%s", s);
  ImGui::PopStyleColor();
}

// A rounded box with an icon, an optional bold line and text, in the given colours (fit check, errors, results, notes).
static void notice(const char* ic, const std::string& title, const std::string& text, ImU32 bg, ImU32 fg, float w) {
  const float pad = 12, ix = 30, tw = w - 2 * pad - ix, ts = 14, xs = 13;
  ImFont* fb = font(ExtraBold);
  ImFont* fr = ImGui::GetFont();
  const ImVec2 t = title.empty() ? ImVec2() : fb->CalcTextSizeA(ts, FLT_MAX, tw, title.c_str());
  const ImVec2 x = text.empty() ? ImVec2() : fr->CalcTextSizeA(xs, FLT_MAX, tw, text.c_str());
  const float h = pad * 2 + std::max(t.y + x.y + (t.y > 0 && x.y > 0 ? 2 : 0), 18.0f);
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImGui::Dummy({w, h});
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, o + ImVec2(w, h), bg, ui::radius);
  drawIcon(dl, ic, {o.x + pad + 9, o.y + pad + 9}, 18, fg);
  float y = o.y + pad;
  if (t.y > 0) dl->AddText(fb, ts, {o.x + pad + ix, y}, fg, title.c_str(), nullptr, tw), y += t.y + 2;
  if (x.y > 0) dl->AddText(fr, xs, {o.x + pad + ix, y}, fg, text.c_str(), nullptr, tw);
}

// One source: icon, title and a line; the chosen one has the green outline. A disabled one only says why.
static bool sourceCard(const char* id, const char* ic, const char* title, const char* desc, bool on, bool enabled, float w) {
  const Palette& p = pal();
  const float h = 150, drop = 4, pad = 16;
  ImGui::PushID(id);
  ImGui::BeginDisabled(!enabled);
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton("card", {w, h + drop}, ImGuiButtonFlags_EnableNav);
  const bool hot = ImGui::IsItemHovered();
  auto c = [](ImU32 x) { return ImGui::GetColorU32(x); };  // faded when disabled
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 e = {o.x + w, o.y + h};
  dl->AddRectFilled({o.x, o.y + drop}, {e.x, e.y + drop}, c(p.cardShadow), ui::radiusCard);
  dl->AddRectFilled(o, e, c(on ? p.goTint : hot ? p.raised : p.panel), ui::radiusCard);
  if (on) dl->AddRect(o, e, c(p.go), ui::radiusCard, 0, 2.0f);
  const ImVec2 box = {o.x + pad, o.y + pad};
  dl->AddRectFilled(box, box + ImVec2(44, 44), c(on ? p.go : p.raised), ui::radius);
  drawIcon(dl, ic, box + ImVec2(22, 22), 24, c(on ? p.goInk : p.soft));
  dl->AddText(font(Black), 16, {o.x + pad, o.y + pad + 54}, c(p.text), title);
  dl->AddText(ImGui::GetFont(), 13, {o.x + pad, o.y + pad + 76}, c(p.muted), desc, nullptr, w - 2 * pad);
  ImGui::EndDisabled();
  ImGui::PopID();
  return pressed && enabled;
}

static void dashedRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c, float r) {
  const float dash = 8, gap = 6;
  auto edge = [&](ImVec2 p, ImVec2 q) {
    const ImVec2 d = q - p;
    const float len = sqrtf(d.x * d.x + d.y * d.y);
    if (len <= 0) return;
    const ImVec2 u = d * (1 / len);
    for (float t = 0; t < len; t += dash + gap) dl->AddLine(p + u * t, p + u * std::min(t + dash, len), c, 2);
  };
  edge({a.x + r, a.y}, {b.x - r, a.y});
  edge({b.x, a.y + r}, {b.x, b.y - r});
  edge({b.x - r, b.y}, {a.x + r, b.y});
  edge({a.x, b.y - r}, {a.x, a.y + r});
  const ImVec2 centre[4] = {{a.x + r, a.y + r}, {b.x - r, a.y + r}, {b.x - r, b.y - r}, {a.x + r, b.y - r}};
  for (int i = 0; i < 4; i++) {
    dl->PathArcTo(centre[i], r, IM_PI * (1 + i * 0.5f), IM_PI * (1.5f + i * 0.5f));
    dl->PathStroke(c, 2.0f, ImDrawFlags_None);
  }
}

// The "how it reads" line under the paste box and the file zone.
static void liveLine(const Preview& pv) {
  if (!pv.ok) return;
  icon("check", 16, pal().goSoft);
  ImGui::SameLine();
  ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(pal().goSoft), "%s", pv.summary.c_str());
}

static void abcPanel(App& a, float w) {
  const Palette& p = pal();
  ImGui::PushStyleColor(ImGuiCol_FrameBg, p.paper);
  ImGui::PushStyleColor(ImGuiCol_Text, p.ink);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {16, 16});
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14);
  ImGui::InputTextMultiline("##abc", a.abcText.data(), a.abcText.size(), {w, ImGui::GetTextLineHeight() * 9 + 32});
  if (!a.abcText[0] && !ImGui::IsItemActive())
    ImGui::GetWindowDrawList()->AddText(ImGui::GetItemRectMin() + ImVec2(16, 16), IM_COL32(120, 112, 100, 255), tr("Paste the ABC here: the X:, T:, K: lines and the notes."));
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
  liveLine(preview(a));
  muted(tr("Find tunes on thesession.org or abcnotation.com, copy the ABC and paste it here."));
}

// The drop zone of the file and photo sources: web = a button for the browser's file picker; desktop = the path (a file
// dropped on the window fills it in).
static void zone(App& a, float w, const char* head, std::initializer_list<const char*> exts, const char* ic) {
  const Palette& p = pal();
  ImGui::BeginChild("zone", {w, 230}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetWindowPos();
  dashedRect(dl, o + ImVec2(1, 1), o + ImGui::GetWindowSize() - ImVec2(1, 1), p.line, ui::radiusCard);
  auto centre = [&](float cw) { ImGui::SetCursorPosX(std::max(0.0f, (w - cw) / 2)); };
  ImGui::SetCursorPosY(28);
  centre(40);
  icon(ic, 40, p.muted);
  ImGui::PushFont(font(Black), 18);
  centre(ImGui::CalcTextSize(head).x);
  ImGui::TextUnformatted(head);
  ImGui::PopFont();
  ImFont* f = font(ExtraBold);
  float total = -6;
  for (auto e : exts) total += f->CalcTextSizeA(12, FLT_MAX, 0, e).x + 26;
  float x = o.x + (w - total) / 2;
  const float y = ImGui::GetCursorScreenPos().y + 4;
  for (auto e : exts) {
    const float tw = f->CalcTextSizeA(12, FLT_MAX, 0, e).x;
    dl->AddRectFilled({x, y}, {x + tw + 20, y + 26}, p.raised, 13);
    dl->AddText(f, 12, {x + 10, y + 6}, p.soft, e);
    x += tw + 26;
  }
  ImGui::Dummy({0, 26 + 16});
#ifdef __EMSCRIPTEN__
  centre(190);
  if (secondaryButton(L("Choose a file").c_str(), nullptr, 190)) pickFile();  // images or a PDF replace a read in progress
#else
  const float iw = std::min(w - 40, 460.0f);
  centre(iw);
  ImGui::SetNextItemWidth(iw);
  ImGui::InputTextWithHint("##abcPath", tr("or type the file's path"), a.abcPath, sizeof a.abcPath);
#endif
  ImGui::EndChild();
}

#ifdef __EMSCRIPTEN__
// The image reader's state: a progress bar and Cancel while it works, the privacy note always.
static void photoPanel(App& a, float w) {
  const Palette& p = pal();
  json omr = json::parse(std::unique_ptr<char, decltype(&free)>(omrState(), free).get());
  const std::string stage = omr.value("stage", "idle");
  if (stage != "idle" && stage != "done" && stage != "error") {
    int page = omr.value("page", 0), pages = omr.value("pages", 0);
    double ratio = omr.value("ratio", 0.0), loaded = omr.value("loaded", 0.0), total = omr.value("total", 0.0);
    float done = 0;
    std::string text;
    if (stage == "download") { done = total > 0 ? float(loaded / total) : 0; text = trf("Downloading the music reader (first time only): %d%%", int(done * 100)); }
    else if (stage == "start") text = tr("Starting the music reader...");
    else if (stage == "read") { done = pages ? float((page - 1 + ratio) / pages) : 0; text = trf("Reading page %d of %d...", page, pages); }
    else text = tr("Opening the file...");
    beginCard("reading", {w, 0});
    ImGui::PushFont(font(Black), 18);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, p.go);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, p.line);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5);
    ImGui::ProgressBar(done, {-FLT_MIN, 10}, "");
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    if (secondaryButton(L("Cancel").c_str())) omrCancel();
    endCard();
  } else {
    zone(a, w, tr("Choose a photo, scan or PDF of sheet music"), {".png", ".jpg", ".webp", ".heic", ".pdf"}, "image");
  }
  ImGui::Dummy({0, ui::grid * 3});
  notice("lock", "", tr("Sheet music in an image or PDF is read by a music reader that runs in this browser: the image never leaves your device. Clean printed scores read best; photos and handwriting read worse, so compare the result with the original. The first time, the reader is downloaded once (about 22 MB)."), p.panel, p.soft, w);
  ImGui::Dummy({0, ui::grid * 2});
  if (ImGui::TextLink(L("Licences of the music reader").c_str())) emscripten_run_script("window.open('omr/NOTICE.txt', '_blank')");
}
#endif

#ifndef __EMSCRIPTEN__
// Import audio: the recording, the part and numbers, who plays the melody, rubato, Demucs.
static void audioPanel(App& a, float w) {
  const Palette& p = pal();
  ImGui::BeginDisabled(a.busy);
  beginCard("audioFile", {w, 0});
  icon("music", 20, p.muted);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##file", tr("Drop an audio file here, or type its path"), a.importPath, sizeof a.importPath);
  ImGui::Dummy({0, 4});
  {
    const struct { const char* label; char* buf; size_t n; const char* hint; } f[] = {
      {tr("START"), a.importStart, sizeof a.importStart, "0"}, {tr("END"), a.importEnd, sizeof a.importEnd, tr("end of the file")},
      {tr("TEMPO"), a.importTempo, sizeof a.importTempo, tr("detect")}, {tr("METER"), a.importMeter, sizeof a.importMeter, tr("detect")}};
    const int cols = ImGui::GetContentRegionAvail().x < 4 * 120 + 30 ? 2 : 4;  // a phone: two by two
    const float fw = (ImGui::GetContentRegionAvail().x - (cols - 1) * 10) / cols, x0 = ImGui::GetCursorPosX();
    float y0 = ImGui::GetCursorPosY();
    for (int i = 0; i < 4; i++) {
      if (i % cols) ImGui::SetCursorPos({x0 + (i % cols) * (fw + 10), y0});  // not SameLine: it would add the previous field's text offset
      else y0 = ImGui::GetCursorPosY();
      ImGui::PushID(i);
      ImGui::BeginGroup();
      label(f[i].label);
      ImGui::SetNextItemWidth(fw);
      ImGui::InputTextWithHint("##field", f[i].hint, f[i].buf, f[i].n);
      ImGui::EndGroup();
      ImGui::PopID();
    }
  }
  ImGui::Dummy({0, 2});
  muted(tr("Drop an audio file (mp3, wav or flac) on the John window, or paste its path."));
  muted(tr("START and END are seconds into the recording, TEMPO is quarter notes per minute and METER is like 4/4. Leave TEMPO and METER blank to detect them."));
  endCard();
  ImGui::Dummy({0, ui::grid * 3});
  beginCard("audioOpts", {w, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {0, 10});
  if (ImGui::BeginTable("opts", 2, ImGuiTableFlags_BordersInnerH)) {
    ImGui::TableSetupColumn("text", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthFixed, std::min(220.0f, w * 0.4f));
    auto row = [](const char* title, const char* desc) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::PushFont(font(ExtraBold), 15);
      ImGui::TextWrapped("%s", title);
      ImGui::PopFont();
      muted(desc);
      ImGui::TableNextColumn();
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6);
    };
    row(tr("Who plays the melody?"), tr("John then listens only in that range."));
    ImGui::SetNextItemWidth(-FLT_MIN);
    instrumentCombo("##rec", a.importRec, tr("Not sure"));
    row(tr("Free tempo (rubato)"), tr("For slow airs and free playing that speed up and slow down. Leave off for steady tunes."));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 44);
    toggle("##rubato", &a.importRubato);
    row(tr("Pull the melody out of the band first"), tr("For a busy mix. Slow, and needs Demucs installed: pick a short section."));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 44);
    bool sep = a.importSep != 0;
    if (toggle("##demucs", &sep)) a.importSep = !sep ? 0 : a.importRec.rfind("voice", 0) == 0 ? 1 : 2;
    ImGui::EndTable();
  }
  ImGui::PopStyleVar();
  if (a.importSep) {
    int stem = a.importSep - 1;
    if (segmented("##stem", stem, {tr("vocals (singer)"), tr("other (instrument)")})) a.importSep = stem + 1;
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", tr("For a dense mix where the draft follows the band: Demucs first pulls out the singer (vocals) or the lead instrument (other: whistle, flute, fiddle, piano), and John transcribes only that."));
    muted(tr("Demucs must be installed (pip install demucs, or set JOHN_DEMUCS to its path). It is slow: transcribe a short section with Start and End."));
  }
  endCard();
  ImGui::EndDisabled();
}
#endif

// The aside: the song's title, instrument, key and folder, whether it fits, what happens next and the button that does it.
static void aside(App& a) {
  const Palette& p = pal();
  const float iw = ImGui::GetContentRegionAvail().x;
  const bool audio = a.importSrc == SrcAudio;
  const Preview& pv = preview(a);
  const Instrument me = myInstrument(a.set);
  const std::string mine = instName(me);
  const Song like = importLike(a);
  sectionLabel(tr("3 · ABOUT THE SONG"));
  ImGui::BeginDisabled(a.busy);
  label(tr("Title"));
  char title[256];
  snprintf(title, sizeof title, "%s", pv.title.c_str());
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##title", tr("Set once John has read it"), title, sizeof title, ImGuiInputTextFlags_ReadOnly);
  ImGui::Dummy({0, 4});
  label(tr("Written for"));
  ImGui::SetNextItemWidth(-FLT_MIN);
#ifndef __EMSCRIPTEN__
  if (audio) {
    if (a.importInst.empty()) a.importInst = me.id;
    instrumentCombo("##for", a.importInst, nullptr);
  } else
#endif
  {
    std::string v = like.instrument;
    instrumentCombo("##for", v, nullptr, like.whistle);
    if (v != like.instrument) a.abcInst = v;
  }
  ImGui::Dummy({0, 4});
  const std::string as = instrumentOf(like).id;
  const bool keyed = !audio && (as == "whistle" || as == "harmonica");
  {
    const float half = keyed ? (ImGui::GetContentRegionAvail().x - 10) / 2 : -FLT_MIN, x0 = ImGui::GetCursorPosX(), y0 = ImGui::GetCursorPosY();
    if (keyed) {
      const bool whistle = as == "whistle";
      const std::string& k = whistle ? like.whistle : like.harp;
      ImGui::BeginGroup();
      label(whistle ? tr("Whistle key") : tr("Harmonica key"));
      ImGui::SetNextItemWidth(half);
      if (ImGui::BeginCombo("##key", keyLabel(k).c_str())) {
        for (auto& x : HARP_KEYS)
          if (ImGui::Selectable((keyLabel(x) + "###" + x).c_str(), x == k)) (whistle ? a.abcWhistle : a.abcHarp) = x;
        ImGui::EndCombo();
      }
      ImGui::EndGroup();
      ImGui::SetCursorPos({x0 + half + 10, y0});
    }
    ImGui::BeginGroup();
    label(tr("Folder"));
    std::vector<std::string> folders = {""};  // Unsorted first, then Beginner.. and the folders the songs already use
    for (auto& f : FOLDERS)
      if (f != "Lessons") folders.push_back(f);
    for (auto& [id, m] : a.meta)
      if (!m.folder.empty() && std::find(folders.begin(), folders.end(), m.folder) == folders.end()) folders.push_back(m.folder);
    auto name = [](const std::string& f) { return f.empty() ? std::string(tr("Unsorted")) : tr(f); };
    ImGui::SetNextItemWidth(half);
    if (ImGui::BeginCombo("##folder", name(a.importFolder).c_str())) {
      for (auto& f : folders)
        if (ImGui::Selectable((name(f) + "###" + f).c_str(), f == a.importFolder)) a.importFolder = f;
      ImGui::EndCombo();
    }
    ImGui::EndGroup();
  }
  ImGui::EndDisabled();
  ImGui::Dummy({0, 6});

  // fit check
  if (!pv.error.empty() && !audio) notice("triangle-alert", pv.error, "", p.raised, p.octave, iw);
  else if (!pv.ok || audio) notice("clock", tr("Fit check after reading"), trf("John tells you whether it fits your %s, or which key would.", mine.c_str()), p.raised, p.soft, iw);
  else if (pv.play.verdict == Playability::AsWritten) notice("check", trf("Plays as written on your %s", mine.c_str()), tr("Every note is in range."), p.goTint, p.goSoft, iw);
  else if (pv.play.verdict == Playability::OtherKey)
    notice("triangle-alert", trf("Fits your %s in another key", mine.c_str()), trf("Move it to %s with Play in key next to the sheet.", keyName(pv.play.key).c_str()), p.raised, p.octave, iw);
  else notice("triangle-alert", trf("Doesn't fit your %s", mine.c_str()), trf("At best %d of %d notes stay out of its range.", pv.play.cost.out, pv.play.notes), p.raised, p.octave, iw);

  // what the last import said
#ifdef __EMSCRIPTEN__
  const std::string& err = a.abcError;
#else
  const std::string& err = audio ? a.importError : a.abcError;
#endif
  if (!err.empty()) ImGui::Dummy({0, 8}), notice("triangle-alert", err, "", p.raised, p.wrong, iw);
  if (!audio && !a.abcResult.empty()) {
    const size_t nl = a.abcResult.find('\n');
    ImGui::Dummy({0, 8});
    notice("check", a.abcResult.substr(0, nl), nl == std::string::npos ? "" : a.abcResult.substr(nl + 1), p.goTint, p.goSoft, iw);
    ImGui::Dummy({0, 8});
    if (a.song && secondaryButton(L("Open in Practice").c_str(), "play", iw)) a.page = Screen::Practice;
  }
#ifndef __EMSCRIPTEN__
  if (audio && !a.importNote.empty()) {  // the report's separation: line (English, like the song notes it comes from)
    const bool mix = a.importNote.find("full mix") != std::string::npos;
    ImGui::Dummy({0, 8});
    notice(mix ? "triangle-alert" : "check", mix ? tr("The song is open, but Demucs didn't separate the melody: John transcribed the full mix.") : tr("The song is open. Demucs separated the melody."),
           a.importNote, mix ? p.raised : p.goTint, mix ? p.octave : p.goSoft, iw);
    ImGui::Dummy({0, 8});
    if (a.song && secondaryButton(L("Open in Practice").c_str(), "play", iw)) a.page = Screen::Practice;
  }
#endif
  ImGui::Dummy({0, 10});

  // what happens next
  const char* next = a.importSrc == SrcAudio ? tr("John transcribes the part you chose and opens a draft in Practice. Listen to it next to the recording, then fix notes there.")
                     : a.importSrc == SrcPhoto ? tr("John reads the picture, then you open the song next to it to compare them bar by bar and fix any misread note.")
                     : a.importSrc == SrcFile ? tr("The song opens in Practice. If John had to leave something out, it tells you here first.")
                                              : tr("The song opens in Practice. Add techniques and lyrics there whenever you like.");
  ImGui::PushStyleColor(ImGuiCol_ChildBg, p.raised);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ui::radius);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {14, 12});
  ImGui::BeginChild("next", {iw, 0}, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_AutoResizeY);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  label(tr("WHAT HAPPENS NEXT"));
  ImGui::PushStyleColor(ImGuiCol_Text, p.soft);
  ImGui::TextWrapped("%s", next);
  ImGui::PopStyleColor();
  ImGui::EndChild();
  ImGui::Dummy({0, 14});

  // the button
#ifndef __EMSCRIPTEN__
  if (a.busy) {
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, p.go);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, p.line);
    ImGui::ProgressBar(-1.0f * (float)ImGui::GetTime(), {iw, 8}, "");  // no progress is reported: a bar that keeps moving
    ImGui::PopStyleColor(2);
    ImGui::Dummy({0, 8});
  }
#endif
  const bool can = a.importSrc == SrcAbc ? a.abcText[0] != 0
#ifdef __EMSCRIPTEN__
                   : false;  // files and pictures are imported as soon as the browser's picker returns them
#else
                   : a.importSrc == SrcFile ? a.abcPath[0] != 0 : a.importSrc == SrcAudio ? a.importPath[0] != 0 && !a.busy : false;
#endif
  ImGui::BeginDisabled(!can);
  if (primaryButton(audio ? (a.busy ? L("Transcribing...") : L("Transcribe")).c_str() : L("Import").c_str(), audio ? "audio-lines" : "check", iw)) {
    if (a.importSrc == SrcAbc) {
      importText(a, a.abcText.data(), tr("pasted"));
      if (a.abcError.empty()) a.abcText[0] = 0;
    }
#ifndef __EMSCRIPTEN__
    else if (a.importSrc == SrcFile) importFile(a);
    else startTranscribe(a);
#endif
  }
  ImGui::EndDisabled();
}

// "Or ask an AI assistant": agents add songs through the MCP server; the link goes to its docs.
static void assistantStrip(float w) {
  const Palette& p = pal();
  ImGui::Separator();
  ImGui::Dummy({0, 6});
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, o + ImVec2(40, 40), p.panel, ui::radius);
  drawIcon(dl, "sparkles", o + ImVec2(20, 20), 20, p.gold);
  ImGui::SetCursorScreenPos({o.x + 56, o.y});
  ImGui::PushFont(font(ExtraBold), 15);
  ImGui::TextUnformatted(tr("Or ask an AI assistant"));
  ImGui::PopFont();
  ImGui::SetCursorScreenPos({o.x + 56, ImGui::GetCursorScreenPos().y});
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 56);
  ImGui::PushStyleColor(ImGuiCol_Text, p.soft);
  ImGui::TextUnformatted(tr("An AI assistant can add songs through John's MCP server: ask it for a tune for your instrument and it finds it, marks the ornaments and saves it here."));
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  ImGui::SetCursorScreenPos({o.x + 56, ImGui::GetCursorScreenPos().y + 2});
#ifdef __EMSCRIPTEN__
  if (ImGui::TextLink(L("How to connect").c_str())) emscripten_run_script((std::string("window.open('") + DOCS_URL + "', '_blank')").c_str());
#else
  if (ImGui::TextLink(L("How to connect").c_str())) ImGui::SetClipboardText(DOCS_URL);  // no open-URL helper on the desktop
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Copies the link to the guide (docs/mcp-tools.md on GitHub)."));
#endif
}

void importPage(App& a) {
#ifdef __EMSCRIPTEN__
  if (a.importSrc == SrcAudio) a.importSrc = SrcAbc;  // no transcription in the browser
#else
  if (a.importSrc == SrcPhoto) a.importSrc = SrcAbc;  // the music reader is web only
#endif
  pageTitle(tr("Import"), tr("Bring in a tune from text, a file, a picture of sheet music or a recording."));
  const float avail = ImGui::GetContentRegionAvail().x;
  const bool beside = !ui::stacked();  // narrow windows: About the song goes under the steps
  const float gap = 16, asideW = beside ? std::clamp(avail * 0.3f, 300.0f, 380.0f) : avail;
  const float w = beside ? avail - asideW - gap : avail;

  ImGui::BeginChild("main", {w, 0}, ImGuiChildFlags_AutoResizeY);
  sectionLabel(tr("1 · WHERE IS THE SONG?"));
  struct Card { Src src; const char* icon; const char* title; const char* desc; bool enabled; };
  std::vector<Card> cards = {
    {SrcAbc, "list-music", tr("Paste ABC"), tr("Tune text from thesession.org or abcnotation.com."), true},
    {SrcFile, "file-music", tr("Sheet music file"), tr("ABC or MusicXML from MuseScore, Finale or Sibelius."), true},
#ifdef __EMSCRIPTEN__
    {SrcPhoto, "image", tr("Photo or PDF"), tr("A picture or scan of printed sheet music."), true},
#else
    {SrcPhoto, "image", tr("Photo or PDF"), tr("Only in the web version of John."), false},
    {SrcAudio, "audio-lines", tr("Recording"), tr("John writes down the melody of an mp3, wav or flac."), true},
#endif
  };
  const int cols = w >= cards.size() * 150 + (cards.size() - 1) * 12 ? (int)cards.size() : 2;
  const float cw = (w - 12 * (cols - 1)) / cols;
  for (size_t i = 0; i < cards.size(); i++) {
    if (i % cols) ImGui::SameLine(0, 12);
    const Card& c = cards[i];
    if (sourceCard(c.title, c.icon, c.title, c.desc, a.importSrc == c.src, c.enabled && !a.busy, cw) && a.importSrc != c.src) {
      a.importSrc = c.src;
      a.abcError.clear();
      a.abcResult.clear();
#ifndef __EMSCRIPTEN__
      a.importError.clear();
#endif
    }
  }
  ImGui::Dummy({0, ui::grid * 3});
  sectionLabel(a.importSrc == SrcAbc ? tr("2 · PASTE THE ABC") : a.importSrc == SrcFile ? tr("2 · CHOOSE THE FILE")
               : a.importSrc == SrcPhoto ? tr("2 · CHOOSE THE PICTURE") : tr("2 · CHOOSE THE PART TO TRANSCRIBE"));
  switch (a.importSrc) {
    case SrcAbc: abcPanel(a, w); break;
    case SrcFile:
#ifdef __EMSCRIPTEN__
      zone(a, w, tr("Choose an ABC or MusicXML file"), {".abc", ".musicxml", ".xml", ".mxl"}, "file-up");
#else
      zone(a, w, tr("Drop an ABC or MusicXML file here"), {".abc", ".musicxml", ".xml", ".mxl"}, "file-up");
#endif
      ImGui::Dummy({0, 2});
      liveLine(preview(a));
      muted(tr("Exported from MuseScore, Finale, Sibelius or flat.io. John keeps the first part and its first voice; chords keep their top note."));
      break;
#ifdef __EMSCRIPTEN__
    case SrcPhoto: photoPanel(a, w); break;
#else
    case SrcAudio: audioPanel(a, w); break;
#endif
    default: break;
  }
  ImGui::Dummy({0, ui::grid * 5});
  assistantStrip(w);
  ImGui::EndChild();

  if (beside) ImGui::SameLine(0, gap);
  else ImGui::Dummy({0, ui::grid * 4});
  beginCard("about", {asideW, 0});
  aside(a);
  endCard();
}


void importPoll(App& a) {
  songPoll(a);  // first: it takes dropped ABC and MusicXML files and leaves the rest for Import audio
#ifndef __EMSCRIPTEN__
  audioPoll(a);
#endif
}


#ifdef __EMSCRIPTEN__
// The image a song was read from (#75), in place of the details panel: zoom, and scroll to compare it with the sheet.
void originalPanel(App& a, const Original& o) {
  ImGui::TextDisabled("%s", tr("ORIGINAL"));
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
  ImGui::SliderFloat((std::string(tr("Zoom")) + "###originalZoom").c_str(), &a.originalZoom, 1, 4, "%.1fx");
  ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("%s", tr("Compare the sheet with the image it was read from: the reader can miss or misread notes, more often in photos and handwriting."));
  ImGui::PopTextWrapPos();
  ImGui::BeginChild("originalImage", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  float w = ImGui::GetContentRegionAvail().x * a.originalZoom;
  ImGui::Image(ImTextureRef((ImTextureID)o.tex), {w, w * o.h / o.w});
  ImGui::EndChild();
}
#endif
