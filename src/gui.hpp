// The viewer's shared state (App) and what more than one GUI file uses: declared here, never copied. Each window or
// panel lives in its own gui_*.cpp (kb/notes/where-things-go.md).
#pragma once
#include "audio.hpp"
#include "john.hpp"
#include <imgui.h>
#include <cfloat>
#ifdef __EMSCRIPTEN__
#include <GLFW/glfw3.h>  // GLuint
#else
#include <future>
#endif

using namespace john;

extern ImFont* gMusic;  // Bravura (SMuFL)
extern ImFont* gText;
extern float gMusicScale;  // ImGui sizes fonts by line height; Bravura's is tall, so rescale to 1 em = size

// SMuFL code points
enum : unsigned {
  Brace = 0xE000, GClef = 0xE050, GClef8vb = 0xE052, FClef = 0xE062, TimeSig0 = 0xE080, TimeCommon = 0xE08A, TimeCut = 0xE08B,
  HeadWhole = 0xE0A2, HeadHalf = 0xE0A3, HeadBlack = 0xE0A4, Dot = 0xE1E7,
  Flag8Up = 0xE240, Flag8Down = 0xE241,  // +2 per extra flag
  Flat = 0xE260, Natural = 0xE261, Sharp = 0xE262,
  RestWhole = 0xE4E3, RestHalf = 0xE4E4, RestQuarter = 0xE4E5,  // +1 per shorter rest
  BreathComma = 0xE4CE,
};

// ---------------- gui_theme.cpp: the look (kb/notes/gui-theme-rail-pages.md) ----------------
// Colours of the current theme (dark or light, Settings::light). The score is paper with ink in both.
struct Palette {
  ImU32 rail, ground, panel, raised, line;       // surfaces: left rail, app background, cards, secondary buttons, borders
  ImU32 raisedShadow, cardShadow;                // the 3D drop under secondary buttons and cards
  ImU32 text, muted, soft;                       // body text, labels and hints, text on raised surfaces
  ImU32 paper, ink;                              // the score
  ImU32 go, goShadow, goInk, goSoft, goTint;     // go green: primary action, in tune; its press shadow, the text on it,
                                                 // green text on a dark surface, the selected row's background
  ImU32 inTune, octave, wrong, gold;             // graded notes on paper, octave off / warnings, wrong note, streaks
  ImU32 info, infoTint;                          // blue: "in another key", Intermediate; its tint behind it
};
const Palette& pal();
void onPaper(bool on);  // true: pal() (and the widgets) give the light palette, for drawing on the score's paper; false: back
void applyTheme(bool light);  // ImGui style colours and sizes; main() calls it when Settings::light changes
ImU32 mix(ImU32 a, ImU32 b, float t);  // a blend of two palette colours (t = 0: a, 1: b)
void loadFonts();             // Nunito (with Noto Sans for missing glyphs), Bravura, the Lucide icons; before the first frame

enum Weight { SemiBold, ExtraBold, Black };
ImFont* font(Weight w);  // ImGui::PushFont(font(Black), 32)
// Sizes on the 4 px grid; radius 10-16 on controls and cards, chips fully round; touch targets at least 44 px.
namespace ui {
constexpr float grid = 4, touch = 44, radius = 12, radiusSmall = 10, radiusCard = 16, rail = 88, tabBarH = 64;
// Narrow windows and phones (kb/notes/gui-theme-rail-pages.md), by the window's width: below stackBelow the pages' side
// columns go under the main column; below tabBarBelow the left rail becomes a bottom tab bar and the page padding shrinks.
constexpr float stackBelow = 960, tabBarBelow = 760;
inline bool stacked() { return ImGui::GetIO().DisplaySize.x < stackBelow; }
inline bool narrow() { return ImGui::GetIO().DisplaySize.x < tabBarBelow; }
}

// Widgets. Labels follow ImGui ("Text###id", see L()); every widget is keyboard-focusable and returns true when pressed.
bool primaryButton(const char* label, const char* icon = nullptr, float width = 0);  // green, 3D press; one per screen
bool secondaryButton(const char* label, const char* icon = nullptr, float width = 0);
bool dangerButton(const char* label, const char* icon = nullptr, float width = 0);
ImU32 rankColor(int index);  // a rank's colour (Rank::index 0 Beginner .. 5 Master, rating.hpp)    // red: deletes something for good
bool iconButton(const char* id, const char* icon, const char* tooltip = nullptr);     // 44 x 44, icon only
bool segmented(const char* id, int& v, std::initializer_list<const char*> options, float width = 0);  // radio group
bool chip(const char* label, bool on = false);  // a pill: filters, tags
bool toggle(const char* label, bool* v);        // a switch, for on/off settings
void beginCard(const char* id, ImVec2 size = {0, 0});  // a panel-coloured rounded box; height 0 = fits its content
void endCard();
void sectionLabel(const char* text);            // tracked caps, muted ("PLAY NOW"); pass the caps text
void pageTitle(const std::string& title, const std::string& subtitle = "");
// Lucide icons by name ("house", "mic", "play", ...; the list is in gui_theme.cpp): at the cursor, or into a draw list
void icon(const char* name, float size = 24, ImU32 col = 0);  // col 0 = the text colour
void drawIcon(ImDrawList* dl, const char* name, ImVec2 center, float size, ImU32 col);

// ---------------- pages (Screen): the rail on the left picks one, the main area draws it ----------------
enum class Screen { Home, Songs, Practice, Lessons, Import, Settings };
struct App;
void rail(App& a);    // gui_theme.cpp: the left rail
void tabBar(App& a);  // gui_theme.cpp: the same pages as a bottom tab bar, in narrow windows (ui::narrow())

// gui_main.cpp: text and names every window uses
std::string utf8(unsigned cp);
std::string L(const char* english);
std::string keyLabel(const std::string& k);
std::string instName(const Instrument& in);
Instrument myInstrument(const Settings& s);
std::string instName(const std::string& id, const std::string& whistle = "D", const std::string& harp = "C");

// ---------------- app state ----------------
#ifdef __EMSCRIPTEN__
// The first page of an image import (#75), shown next to the sheet to compare. Kept until the page is closed.
struct Original { GLuint tex = 0; int w = 0, h = 0; };
#else
struct Original;  // web only
#endif
struct App {
  std::vector<std::string> ids;
  struct Meta {
    fs::file_time_type mtime{}; std::string folder, title; Instrument in; std::string deleted; Playability play;
    Key key; std::string meter; int tempo = 0;  // the Songs page's rows and search
    int rating = 0;                 // songRating() on my instrument (#131), full speed; recomputed with playability
  };
  std::vector<Instrument> catalog;   // the instruments meta was computed with: a change (editor, agent) judges every song again
  std::optional<Instrument> editing; // Settings' instrument editor (#85): the custom instrument being created or edited
  bool editingNew = false;
  char editName[64] = "";
  std::string editError;
  int settingsSection = 0;           // Settings page: the chosen section (0 My instruments .. 5 Your songs)
  bool addingInstrument = false;     // Settings > My instruments: the Add instrument picker is open
  bool askDeleteAll = false;         // open Settings' "Delete all my data" confirmation next frame (JOHN_SNAPSHOT_OPEN=delete-all)
  int deleteSongs = 0;               // songs written for the instrument the delete popup asks about
  std::map<std::string, Meta> meta;  // song list info, re-read only when a file changes or my instrument does
  std::string playFor;               // my instrument (Settings) that meta's playability was computed for
  std::vector<Technique> techs;
  std::optional<Song> song;
  std::optional<PitchTrack> track;  // the open song's pitch track (Import audio), drawn under each line of music
  std::string current;
  fs::file_time_type songMtime{}, newestSeen{};
  int sel = -1;
  Settings set = loadSettings();  // edited in place (Settings window, sidebar, transport); saved when it changes
  Settings saved = set;
  Progress progress = loadProgress();  // scores, practice days, recent songs (progress.cpp); saved when a run is recorded or a song opened
  Screen page = Screen::Home;       // the page the rail shows
  bool switcherOpen = false;        // open the "Playing on" popup next frame (JOHN_SNAPSHOT_OPEN=instruments)
  bool english = true;          // the viewer's language is English (set by main() when the language changes)
  bool follow = true;
  bool busy = false;            // Import audio is transcribing on a worker thread (see importWindow)
#ifndef __EMSCRIPTEN__
  char importPath[1024] = "", importStart[16] = "", importEnd[16] = "", importTempo[16] = "", importMeter[16] = "";
  std::string importInst, importRec, importError;
  int importSep = 0;            // Demucs stem: 0 off, 1 vocals, 2 other
  bool importRubato = false;
  std::string importNote;       // the last import's separation: line, shown until the next import
  std::future<Song> importing;  // valid while transcribing
#endif
  std::vector<char> abcText = std::vector<char>(1 << 17);  // the paste box (heap: the web's stack is small)
  char abcPath[1024] = "";
  std::string abcError, abcResult;
  // Import song's instrument (this session only, not saved): "" = Settings' instrument / whistle / harp until the user picks one
  std::string abcInst, abcWhistle, abcHarp;
  int importSrc = 0;            // the Import page's source card: 0 paste ABC, 1 file, 2 photo or PDF (web), 3 recording (desktop)
  std::string importFolder;     // the folder the Import page files new songs in ("" = Unsorted)
#ifdef __EMSCRIPTEN__
  std::vector<Original> originals;              // ponytail: textures live until the page closes; few imports per visit
  std::map<std::string, size_t> originalOf;     // song id -> its original in `originals`
  bool showOriginal = true;                     // the original instead of the details panel, for songs that have one
  float originalZoom = 1;
#endif
  char comment[2048] = "";
  double lastPoll = -10;

  // ---- playback & practice ----
  enum Grade : char { None, Good, Miss, Octave };
  enum Mode : int { Wait, PlayAlong, Listen };  // Listen: playback without the mic
  Audio audio;
  std::string practiceFor;      // song id the state below belongs to
  float bpm = 100;
  bool listen = false;
  int mode = Wait;
  std::vector<Grade> grades;    // per event
  std::vector<std::optional<HoldResult>> holds;  // per event: wait-for-me hold length (holdLength()); the score draws it under the note
  std::vector<int> heardMidi;   // per event: the written MIDI played instead (Octave/Miss), 0 = not known; for summarize()
  int sheetView = 2;            // the score shows 0 = one line (follows the cursor), 1 = three lines, 2 = the whole song
  std::optional<RunSummary> review;  // the end-of-run review shown over Practice; nullopt = none
  std::vector<std::string> reviewTips;  // coachTips() for `review`
  std::vector<TipKind> reviewKinds;     // what each of reviewTips is about (the badges)
  SongProgress reviewBefore;            // the song's progress before the reviewed run: best, last scores
  std::optional<RatingChange> reviewRating; double reviewSong = 0;  // the run's rateRun() and effective song rating; nullopt = rating off or not rated
  int holdK = -1;               // wait for me: order index of the note being held (holds), -1 = none
  HoldTimer hold;               // its time so far, from when it was first heard right (one stray frame doesn't end it)
  int heldMidi = 0;             // the note last held: hearing it again is not a wrong try at the next one
  bool inRun = false;           // a run is going (startRun() .. stopRun()): it ends once, recorded once
  int wrongMidi = 0;            // wait for me: a wrong note heard steadily on the waiting note (graded on the first try)
  double wrongFor = 0;
  std::map<int, int> heardTally;  // play along: rounded written MIDI heard per frame of the note being graded
  bool showTechniques = false;  // Practice: the selected note's techniques and comment (noteDetails) in the side panel
  std::vector<int> order;       // playOrder of the song
  int cursor = -1, cursorSys = -1;
  int playFrom = 0;             // order index playback started at
  int lastSel = -1;
  int waitK = 0;                // position in `order` while waiting for the player
  double stable = 0;
  bool needRelease = false;
  int dropFrames = 0;
  float held = 0;               // mic level while a note is held, to spot tongued re-articulation
  size_t gradeVi = 0;
  int frames = 0, hits = 0, octs = 0;
  float heard = 0;              // written MIDI heard on the mic (fractional), 0 = nothing
  double silentFor = 0;
  // mic level meter (#110): the logic is in sound.cpp
  float level = 0;                     // RMS of the last analysis window
  PeakHold peak;
  MicHints hints;
  std::optional<NoiseTake> noiseTake;  // Auto: listening to the room
  long long micLast = 0;               // micSamples() at the last frame: what's new

  // ---- Find my range (#87, rangeWindow): a take of the lowest, then the highest comfortable note ----
  bool showRange = false;
  Instrument rangeFrom;              // the voice the test started on: My voice gets its octave, techniques and sound
  int rangeTake = -1;                // the take being recorded: 0 lowest, 1 highest; -1 none
  long long rangeMark = 0, rangeLast = 0;  // mic samples when Sing was pressed, at the last recorded frame
  double rangeClick = 0;             // when Sing was pressed: no audio for a while means the mic is blocked
  std::vector<float> rangeHz;        // the take's pitch, one per frame (0 = none)
  std::optional<int> rangeNote[2];   // each take's note, sounding MIDI (sungNote)
  std::string rangeError;

  // ---- Find my level (#137, gui_practice.cpp): up to 3 excerpts in Play along that set an instrument's rating ----
  struct Placement {
    bool on = false;              // the test is going: Practice shows its banner, runs stop at the excerpt's end
    bool fromOnboarding = false;  // Done and Skip go back to onboarding, else to Settings
    bool summary = false;         // the excerpts are over: Practice shows the summary
    bool partial = false;         // the last run didn't go from the excerpt's first note to its last: play it again
    bool saved = false;           // the last test ended with Done and a new rating (onboarding reads it)
    std::string instrument, before;  // the instrument tested; Settings::instrument before the test (put back after)
    Rating start, now;            // the rating before the test (RD reset to RD_START), and after the excerpts so far
    std::vector<PlacementSong> candidates;  // bundled songs that fit the instrument as written, with their ratings
    std::vector<PlacementRun> done;         // the excerpts played, in order
    int end = 0;                  // the excerpt's end in `order` (placementEnd())
  } place;

  // ---- JOHN_SNAPSHOT_HOVER (gui_main.cpp): the note to hover, and the mouse position drawPaper() found for it ----
  int snapHover = -1;
  ImVec2 snapMouse{-FLT_MAX, -FLT_MAX};
};

// Drawing with the music and text fonts, sizes in staff spaces: the score and Find my range's staff.
struct Score {
  ImDrawList* dl;
  float sp;
  ImU32 ink = IM_COL32(20, 20, 20, 255);

  void glyph(unsigned cp, float x, float y, ImU32 col) const {  // (x, y) = SMuFL glyph origin (baseline)
    float size = sp * 4 * gMusicScale;  // SMuFL: 1 em = 4 staff spaces
    std::string s = utf8(cp);
    dl->AddText(gMusic, size, ImVec2(x, y - gMusic->GetFontBaked(size)->Ascent), col, s.c_str());
  }
  float glyphW(unsigned cp) const { return gMusic->CalcTextSizeA(sp * 4 * gMusicScale, FLT_MAX, 0, utf8(cp).c_str()).x; }
  void text(const std::string& t, float cx, float top, float size, ImU32 col) const {
    ImVec2 sz = gText->CalcTextSizeA(size, FLT_MAX, 0, t.c_str());
    dl->AddText(gText, size, ImVec2(cx - sz.x / 2, top), col, t.c_str());
  }
  void line(float x0, float y0, float x1, float y1, float w, ImU32 col) const { dl->AddLine({x0, y0}, {x1, y1}, col, w); }
};

// One entry function per page, each in its own file; main() calls the one App::page names.
void homePage(App& a);      // gui_home.cpp: continue the open song, the first lessons
void songsPage(App& a);     // gui_panels.cpp: the song list and the song's details
void practicePage(App& a);  // gui_practice.cpp: header, score, transport, coach panel, end-of-run review
void lessonsPage(App& a);   // gui_lessons.cpp: the songs in the Lessons folder
void importPage(App& a);    // gui_import.cpp: Import song, Import audio (desktop)
void settingsPage(App& a);  // gui_settings.cpp: every setting
void practice(App& a, const std::string& id);  // open a song and go to Practice (gui_panels.cpp)
// gui_lessons.cpp, shared with Home: the course (lessons/units.json, only lessons whose song exists), the lessons in
// order (lesson n = index + 1), a lesson's stars on my instrument, "Lesson 5: Ode" -> "Ode", and a row of stars at `c`.
const std::vector<LessonUnit>& lessonCourse(App& a);
std::vector<const LessonInfo*> lessonList(App& a);
int lessonStarsOf(App& a, const std::string& id);
std::string lessonName(std::string title);
void drawStars(ImDrawList* dl, ImVec2 c, float size, int got, int of = 3);

// gui_panels.cpp: the song list, the details panel and the open song
fs::path songPath(const std::string& id);
void open(App& a, const std::string& id);
void poll(App& a);
void noteDetails(App& a);  // the selected note's techniques and comment (Practice's Techniques card)
void instrumentSwitcher(App& a);  // "Playing on <instrument>": picks Settings::instrument from Settings::instruments
const char* instrumentIcon(const Instrument& in);  // its Lucide icon name (guitar, piano, mic-vocal, music)

// gui_score.cpp
void drawScore(App& a, Song& s);

// gui_practice.cpp: playback, the mic, wait-for-me and play-along
void practiceUpdate(App& a, float dt);
void transportBar(App& a);
void showReview(App& a, const RunSummary& r, const SongProgress& before);  // the end-of-run review over Practice; rates the run (rateRun) when the rating is on
bool beingHeld(const App& a, int ev);  // wait for me: event ev is the note being held now, or tied onto it
// Find my level (#137): opens the first excerpt for `instrument` (made Settings::instrument until the test ends),
// starting from `start` with its RD reset to RD_START. Never turns the mic on: the player presses Play.
void startPlacement(App& a, const std::string& instrument, Rating start, bool fromOnboarding);
// Its candidates for an instrument (bundled songs that fit as written, with their ratings), cached; offer the test only
// when placementPossible(rating, placementSongs(a, id)).
const std::vector<PlacementSong>& placementSongs(App& a, const std::string& instrument);
void snapPlacement(App& a, const std::string& scores);  // JOHN_SNAPSHOT_OPEN=find-level[:90:40:...]: excerpts played with these scores

// gui_settings.cpp: the instrument editor and Find my range (floating windows over the Settings page)
void instrumentCombo(const char* label, std::string& v, const char* none, const std::string& whistle = "D",
                     const std::vector<std::string>& ids = instrumentIds());
void instrumentEditor(App& a);
void rangeWindow(App& a);

// gui_onboarding.cpp (#132): the first-launch questions, drawn over every page while !Settings::onboarded
void onboarding(App& a);
void openOnboarding(App& a, const std::string& step);  // JOHN_SNAPSHOT_OPEN=onboarding[:<step>]: show it on that screen
const char* confidenceName(int level);  // 0..3, startRating()'s levels: "Just starting" .. "I'm advanced"

// gui_import.cpp: Import song (ABC, MusicXML; images and PDFs on the web), Import audio (desktop)
void importPoll(App& a);  // every frame, on any page: dropped or picked files, the image reader, the transcription
#ifdef __EMSCRIPTEN__
void originalPanel(App& a, const Original& o);
#else
extern std::string gDropped;  // a file dropped on the window (GLFW drop callback), for Import audio
void openImport(App& a);      // the Import page, ready for a new audio import
#endif
