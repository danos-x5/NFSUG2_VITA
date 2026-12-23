#ifndef UG2_CFGUI_H_
#define UG2_CFGUI_H_

// Settings (the configurator, with its Update tab) and the start-up screen: input, state and drawing into a plain
// pixel buffer, with no platform calls, so the host tests can drive and render them.

#include "online_set.h"
#include <platform/cfgfile.h>
#include <platform/settings.h>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ug2 { namespace cfgui {

enum Button : uint32_t
{
    BtnUp = 1, BtnDown = 2, BtnLeft = 4, BtnRight = 8,
    BtnCross = 16, BtnCircle = 32, BtnSquare = 64, BtnTriangle = 128,
    BtnL = 256, BtnR = 512, BtnStart = 1024, BtnSelect = 2048,
};

struct Input
{
    uint32_t buttons = 0;
    int      stickX = 128;      // left stick, 0..255
    int      stickY = 128;
    int      rightY = 128;      // right stick: scrolls the Online tab's list of changes
    bool     touch = false;     // a finger on the front screen, at touchX, touchY in 960x544
    int      touchX = 0;
    int      touchY = 0;
};

struct Rect
{
    int x, y, w, h;
    bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
Rect buttonRect(int which);     // 0 Cancel, 1 Save
Rect choiceRect(int which);     // in a pop-up: 0 Go Back, 1 OK
Rect okRect(int which);         // a pop-up with OK alone, for any which
Rect updaterButtonRect();       // the Update tab's Download
Rect activateButtonRect();      // the Online tab's Activate online capabilities
Rect keyboardButtonRect(int which);     // 0 Cancel, 1 Check name or Save; above the system's keyboard

#ifdef DEV_TOOLS
// Remote console: each text drawn, with its box; null when unused.
extern void (*g_textSink)(int x, int y, int width, int height, const std::string& text);
#endif

// 0xAABBGGRR: R, G, B, A in memory, the Vita display's A8B8G8R8.
struct Canvas
{
    uint32_t* pixels;
    int       width;
    int       height;
    int       stride;
};

// An alpha bitmap of one character: bits is 8, or 4 with two pixels a byte, the left one high.
struct Glyph
{
    const uint8_t* alpha;
    int pitch;
    int bits;
    int width, height;
    int left, top;          // from the pen; top is above the baseline
    int advance64;
};

enum FontSize { FontSmall, FontNormal, FontLarge, FontSizes };

class Font
{
public:
    virtual ~Font() {}
    virtual bool glyph(FontSize size, unsigned code, Glyph* out) const = 0;
    virtual int ascent(FontSize size) const = 0;
};

// Noto Sans from cfgui_atlas.h: host font, Vita fallback.
const Font& bundledFont();
// Ascent aligning capHeight capitals with the reference font's.
int centredAscent(const Font& reference, FontSize size, int capHeight);
// The Vita's system font, or null (always on the host).
const Font* openSystemFont();
void closeSystemFont();

const int MaxPopupLines = 8;
const int Width = 960;
const int Height = 544;
const uint64_t DefaultsHoldUs = 3000000;    // Select held this long sets the tab to its defaults

// One mod the Mods tab offers.
// How a supported mod key's value is edited: Bool on/off, Int and Float by step within min..max, Enum by label.
enum class ModKind { Bool, Int, Float, Enum };

struct ModView
{
    std::string group;                  // the heading: source mod, version and author
    std::string name;
    ModKind kind = ModKind::Bool;
    double min = 0, max = 1, step = 1;
    std::vector<std::string> labels;    // Enum: one per value from min
    std::string reset;                  // the value Square and Select's reset give; empty: "0"
    std::string vanilla = "0";          // the value that leaves the game as it is
    bool vanillaChoice = false;         // Int: a first choice "Vanilla" (value empty) before min, the key left out
    bool own = false;                   // the port's own switch, which has no vanilla state
    std::vector<std::string> details;   // the description panel, paragraph by paragraph
    std::string requirements;           // unmet: the setting's requirementsString; only a download can switch it on
    bool enabled = false;               // as the game runs it: on in the ini and every requirement met
    bool supported = true;              // false: a key of the mod's ini the port does not implement yet
    std::string unsupportedLabel;       // after an unsupported key's value; empty: "(unsupported)"
    std::string value;                  // as read: an unsupported key's, shown greyed, or a non-Bool supported key's
    int id = -1;                        // the registry feature (mods::Id) of a supported key
    std::string file;                   // full path of the group's ini
    pf::cfgfile::FileState fileState = pf::cfgfile::FileState::Missing;
    std::string warning;                // shown while the group's ini is unreadable
    std::string downloadName;           // the files, named in the download pop-up
    std::string downloadFrom;           // their host, credited in the pop-ups; empty: the internet
    uint64_t downloadSpace = 0;         // free bytes a download needs; 0: its files cannot be downloaded
    int onlineRule = -1;                // its line in online::compiled(), -1 none
    double onlineAbsent = 0;            // what the key left out counts as for the online set
};

// Unmet requirements at values (one per view), then extra's.
std::vector<std::string> onlineUnmet(const std::vector<ModView>& views, const std::vector<std::string>& values,
                                     const online::Published& published, const char* version,
                                     const std::vector<std::string>& extra = std::vector<std::string>());

// The Mods tab's value text: "%g" of a number.
std::string formatModValue(double value);
std::string resetOf(const ModView& view);
// One step (Enum: one label, wrapping) or several (Int, Float: clamped, below min the Vanilla choice) from value.
std::string steppedValue(const ModView& view, const std::string& value, int direction, int steps);
// As the row shows it: on/off, the Enum's label, Vanilla, or the number.
std::string shownModValue(const ModView& view, const std::string& value);
// A row's grey note; none on port-owned switches.
std::string vanillaNote(const ModView& view, const std::string& value);

// The Mods tab's file checks and downloads, kept out of the screen code; the launcher's is ModDownloads.
class ModFiles
{
public:
    enum class Phase { Check, Download, Unpack, Install, Done, Failed, Cancelled };
    struct Progress
    {
        Phase phase = Phase::Download;
        float fraction = 0.0f;          // of the whole bar: check and download to 0.5, unpack to 0.9, install to 1
        uint64_t downloaded = 0;
        uint64_t total = 0;             // all archives' size
        std::string file;               // the archive being checked, fetched or unpacked
        std::string step;               // Install, Done: what a launcher installer is doing or did, or empty
        std::string error;              // one line, when Failed
    };

    virtual ~ModFiles() {}
    // The Mods tab's values by feature, before checks and starts.
    virtual void values(const std::vector<std::pair<int, std::string>>& values) { (void)values; }
    // id: the registry feature (ModView::id).
    virtual bool requirementsMet(int id) = 0;
    // The feature's saved value after an install; empty: unknown.
    virtual std::string savedValue(int id) { (void)id; return std::string(); }
    // Where a feature's files can come from; the next start uses it.
    struct Offer
    {
        bool fromZip = false;           // the player's zip, without the network
        std::string zip;                // that zip's name, or the missing one's; empty: none is taken
        std::string folder;             // the player's folder
        std::string problem;            // why the player's zip cannot be used, a sentence
        uint64_t space = 0;             // free bytes needed
    };
    virtual Offer offer(int id) { (void)id; return Offer(); }
    // A shared component's files the feature's mod needs (id; -1: what Save installs or keeps on), fetched first by
    // their own pop-up; needed false: none is missing.
    struct Prerequisite
    {
        bool needed = false;
        std::string name;               // credited in its pop-ups
        std::string from;               // its host; empty: the internet
        Offer offer;
    };
    virtual Prerequisite prerequisite(int id) { (void)id; return Prerequisite(); }
    // Starts the last prerequisite's download as start does.
    virtual bool startPrerequisite(std::string* error) { *error = "Nothing to download."; return false; }
    // Takes the lock, checks space, starts; false: *error set.
    virtual bool start(int id, std::string* error) = 0;
    // A feature whose files Save must install first; -1: none.
    virtual int saveJob() { return -1; }
    // As start, for saveJob's work.
    virtual bool startSave(int id, std::string* error) { (void)id; *error = "Nothing to install."; return false; }
    virtual Progress progress() = 0;
    virtual void cancel() = 0;
    // After Done, Failed or Cancelled: joins, releases the lock.
    virtual void finish() = 0;
};

// Closed: nothing more to show. ConfirmDownload to DownloadError: a mod's files being fetched.
// Updating and UpdateError: the Update tab's install. ConfirmActivate to ActivateError: the Online tab's Activate.
// Keyboard to NameResult: the Online tab's username; AccountOffer to AccountResult: its nfsu2.xyz account.
enum class Screen { Manager, ConfirmCancel, ConfirmSave, Closed, ConfirmDownload, Downloading, ConfirmStop,
                    DownloadError, Updating, UpdateError, ConfirmActivate, Activating, ActivateError,
                    Keyboard, NameChecking, NameResult, AccountOffer, AccountWorking, AccountResult };
// The updater (CMake NFSU_UPDATER, dormant): without it no Update tab and no update checks.
#ifdef NFSU_UPDATER
const bool UpdaterBuilt = true;
#else
const bool UpdaterBuilt = false;
#endif
// nfsu2.xyz accounts and cloud saves (CMake NFSU_XYZ_ACCOUNTS): without them a username free at nfsu2.xyz is enough.
#ifdef NFSU_XYZ_ACCOUNTS
const bool AccountsBuilt = true;
#else
const bool AccountsBuilt = false;
#endif
enum class Tab { Mods, Config, Online, Update };
const int TabCount = UpdaterBuilt ? 4 : 3;

// The Update tab's install, from Download to the updater app; the PS button is locked while Updating.
enum class UpdateStage { Download, Extract, Helper, Ready, Failed, Cancelled };
enum class UpdateState { Unavailable, Checking, Latest, Available, CheckFailed };

// The Online tab's network work, off the drawing thread; the launcher's is launcher::OnlineWorker.
class OnlineNet
{
public:
    struct Status
    {
        bool xyz = false;               // the ping is nfsu2.xyz's, not our own server's
        unsigned pings = 0;             // pings finished
        bool reachable = false;         // the last one answered
        int pingMs = 0;
        unsigned checks = 0;            // update checks finished
        bool published = false;         // the last good check carried the online values
        online::Published values;
        std::string checkError;         // the last check's, empty when it worked
        bool available = false;         // the last good check offers a newer version
        std::string latest;             // that check's version
        std::vector<std::string> notes; // and its release notes
    };
    struct Install
    {
        UpdateStage stage = UpdateStage::Download;
        uint64_t done = 0, total = 0;
        std::string error;              // when Failed
    };

    virtual ~OnlineNet() {}
    // Each starts one unless one is running.
    virtual void ping() = 0;
    virtual void checkUpdates() = 0;
    virtual Status status() = 0;
    // Installs the last good check's update.
    virtual void install() = 0;
    virtual Install installStatus() = 0;
    virtual void cancelInstall() = 0;
};
const uint64_t OnlinePingEveryUs = 5000000;
const uint64_t OnlineCheckEveryUs = 60000000;
const uint64_t ActivateCheckWaitUs = 15000000;    // Activate waits this long for a running update check
enum class Outcome { Running, Close, SaveAndClose, Update };    // Update: installed, start the updater app

// What nfsu2.xyz last said of a username. Free: nobody claimed it; Yours: the passphrase did.
enum class NameState { Unknown, Checking, Yours, Taken, NotAllowed, Limited, NoConnection, Free };
// The passphrase's key for nfsu2.xyz: Making on the worker; Unavailable: no PBKDF2 in this build.
enum class PassState { None, Invalid, Making, Ready, Failed, Unavailable };
// An nfsu2.xyz account being made or signed into, and how it ended.
enum class AccountStep { None, Creating, Created, NeedsBrowser, Verifying, Verified, WrongPassphrase, NotClaimed, Taken,
                         Limited, NoConnection, Failed };

// The Online tab's username and passphrase, saved apart from the edits; the launcher's is launcher::OnlineNames.
class Usernames
{
public:
    struct View
    {
        std::string name;               // empty: none could be made
        bool automatic = false;
        NameState state = NameState::Unknown;   // of name
        std::string problem;            // what stops online play, else empty
        std::string error;              // the last write's
        std::string notice;             // an automatic name nfsu2.xyz turned down, and the new one
        std::string cfgName;            // revived_name as saved; empty: the automatic name
        PassState pass = PassState::None;
        unsigned answers = 0;           // of choose()
        std::string wanted;             // the last one chosen
        NameState answer = NameState::Unknown;  // and what became of it
        bool account = false;           // the passphrase's claim of name is confirmed
        std::string phrase;             // revived_passphrase as saved, shown in plain text
        AccountStep step = AccountStep::None;   // of the last createAccount or signIn
        unsigned accountAnswers = 0;
        std::string accountName;        // its name
    };

    virtual ~Usernames() {}
    virtual View view() = 0;
    // Asks nfsu2.xyz once; a claimed automatic name changes.
    virtual void verify() = 0;
    // Asks for another name; kept unless refused.
    virtual void choose(const std::string& name) = 0;
    // A new automatic name at once.
    virtual bool makeNew(std::string* error) = 0;
    // Saves revived_passphrase ("" removes it) and makes its key.
    virtual void setPassphrase(const std::string&) {}
    // A new passphrase claims the free name; kept on success.
    virtual void createAccount(const std::string&) {}
    // Kept when nfsu2.xyz says the passphrase owns the name.
    virtual void signIn(const std::string&, const std::string&) {}
};
const char* const AccountMissing = "No nfsu2.xyz account is set up";
const char* const NameUnchecked = "The username is not checked yet";
// Where names are checked and free roam plays, as the texts say it: "nfsu2.xyz", or our server's ServerOwn.
inline std::string ServerName = "nfsu2.xyz";
const char* const ServerOwn = "the Vita server";

// The system's keyboard over the screen; the launcher's is launcher::VitaKeyboard.
class Keyboard
{
public:
    enum class Event { None, Text, Enter, Closed };     // Closed: gone, by its own key or by the system

    virtual ~Keyboard() {}
    virtual bool open(const std::string& text, unsigned maxLength, std::string* error) = 0;
    // Once a frame; the text one byte a character.
    virtual Event poll(std::string* text, int* caret) = 0;
    virtual void close() = 0;
};
const uint64_t KeyboardQuietUs = 300000;    // after it, buttons and touches do nothing for this long

class Configurator;
// Writes the unsaved edits before an install; the launcher's is launcher::save.
class Saver
{
public:
    virtual ~Saver() {}
    virtual bool save(const Configurator& ui, std::string* error) = 0;
};

// The game folder's file saying an activation goes on after the update's relaunch.
class ActivationMarker
{
public:
    virtual ~ActivationMarker() {}
    virtual bool set(bool on, std::string* error) = 0;
};

// What Activate online capabilities will do. An update comes alone: the new version plans the rest by its own rules.
struct ActivationPlan
{
    bool update = false;
    std::string updateTo;                   // the version, empty when no check has named one yet
    std::vector<std::string> modValues;     // "<setting>: <current> -> <required>"
    std::vector<std::string> downloads;     // "<files> files, N MB"
    std::vector<std::string> configValues;  // "<key>: <current> -> <required>"
    std::vector<std::string> username;      // "<name> -> a new one", when it stops online play
    bool empty() const
    {
        return !update && modValues.empty() && downloads.empty() && configValues.empty() && username.empty();
    }
};
struct PlanLine
{
    std::string text;
    bool heading;
};
const uint64_t ScrollEveryUs = 120000;
const char* const AfterUpdateLine = "Any other changes for online play are made after the update.";
enum class ActivateStep { Save, Update, Download, Values, Install, Done };

class Configurator
{
public:
    Configurator(const std::string& cfgText, const std::vector<ModView>& mods, const char* version,
                 const std::string& registryText = std::string());
    ~Configurator();

    void begin(uint64_t nowUs);
    Outcome update(const Input& given, uint64_t nowUs);
    void draw(Canvas& canvas, const Font& font) const;

    Screen screen() const { return m_screen; }
    Tab tab() const { return m_tab; }
    int selection() const { return m_selection[int(m_tab)]; }
    bool onButtons() const { return selection() == rowCount(); }
    int buttonFocus() const { return m_buttonFocus; }      // 0 Cancel, 1 Save
    std::string selectedKey() const;

    // Value of key as it would be saved.
    std::string value(const char* key) const;
    bool changed(const char* key) const;
    int changeCount() const;
    std::vector<pf::cfgfile::Change> configChanges() const;
    std::vector<pf::cfgfile::Change> registryChanges() const;
    std::string savedRegistry() const;                      // registry.txt with the changes applied
    std::string savedConfig() const;                        // the cfg text with the changes applied
    int modAt(int row) const { return m_modRows[row].mod; }      // Mods tab row to mod index, -1 for a heading
    int modCount() const { return int(m_mods.size()); }
    const ModView& modView(int index) const { return m_mods[index].view; }
    // Unsupported mod keys on the Mods tab, dev settings on the Config tab; off at start.
    bool showingAll(Tab tab) const { return m_show[int(tab)]; }
    bool modEnabled(int index) const { return m_mods[index].current != "0"; }
    // The value as it would be saved: "1" or "0" for a Bool key.
    const std::string& modValue(int index) const { return m_mods[index].current; }
    bool modChanged(int index) const { return m_mods[index].current != m_mods[index].initial; }

    // Null: every switch just toggles, as before.
    void setModFiles(ModFiles* files) { m_files = files; }
    // The saved or shipped online values, and the network; null: no pings or checks.
    void setOnline(const online::Published& published, OnlineNet* net);
    // Null: no username row.
    void setUsernames(Usernames* names);
    const Usernames::View& username() const { return m_name; }
    // Null: the username cannot be edited.
    void setKeyboard(Keyboard* keyboard) { m_keyboard = keyboard; }
    // The typed text; a passphrase masked.
    std::string keyboardText() const;
    bool passphraseKeyboard() const { return m_forPassphrase; }
    // The account screens' message; where the passphrase is kept.
    std::string accountText() const;
    std::string phraseFileLine() const;
    // Why the typed text is no username or passphrase, else empty.
    std::string keyboardProblem() const;
    std::string keyboardNote() const;                       // the line under the typed name
    void selectTab(Tab tab);
    // With the unsaved edits: the online set's unmet requirements, then also online_features and the server.
    const std::vector<std::string>& onlineUnmet() const { return online().unmet; }
    const std::vector<std::string>& onlineProblems() const { return online().problems; }
    bool onlineReady() const { return onlineProblems().empty(); }
    const OnlineNet::Status& onlineStatus() const { return m_netStatus; }
    bool updateRequired() const;                            // the online set asks for a newer version
    UpdateState updateState() const;
    void setUpdateNotice(const std::string& text, bool good);   // the last update's result
    void setSaver(Saver* saver) { m_saver = saver; }
    void setActivationMarker(ActivationMarker* marker) { m_marker = marker; }
    // The car packs' stack check (online::packUnmet); none: not checked.
    void setPackCheck(std::function<std::vector<std::string>()> check) { m_packCheck = std::move(check); m_packsChecked = m_onlineKnown = false; }
    const ActivationPlan& activationPlan() const { return online().plan; }
    unsigned onlineMade() const { return m_onlineMade; }    // times the above were made (tests)
    bool activationNeeded() const { return !activationPlan().empty(); }
    // The plan as the Online tab lists it.
    const std::vector<PlanLine>& planLines() const { return online().lines; }
    int onlineScroll() const { return m_onlineScroll; }     // first list line shown
    int planLinesShown() const;                             // rows that fit above the Activate button
    int planScrollMax() const;                              // 0 when the list fits in one or two columns
    // After the update's relaunch: the rest, without another update.
    void continueActivation() { m_continueActivation = true; }
    // Instead of the tabs: Save with these mods (ModView::id) switched on, then closes; Close when it fails or stops.
    void updatePacks(const std::vector<int>& ids) { m_packUpdate = ids; }
    bool saveEdits(std::string* error);                     // true with nothing to save
    ActivateStep activateStep() const { return m_actStep; }
    std::string activateDetail() const { return m_errorDetail; }  // ActivateError's second line
    void markSaved();                                       // the edits are written: they become the start values
    const OnlineNet::Install& installStatus() const { return m_install; }
    bool cancelRequested() const { return m_cancelUpdate; }
    std::string popupText() const;                          // the download screens' message, else empty
    std::string componentText() const;                      // the component pop-up's
    std::vector<std::string> popupLines(const Font& font) const;    // as drawn, at most MaxPopupLines of them
    std::string progressText() const;                       // below the progress bar
    float progressFraction() const { return m_progress.fraction; }
    bool progressPrompt() const { return !m_stopping && !m_complete; }    // Circle Cancel under the bar

    void selectKey(const char* key);                        // tests and screenshots; shows dev settings if needed
#ifdef DEV_TOOLS
    // Remote console: the tab's rows as name and value.
    std::vector<std::pair<std::string, std::string>> shownRows() const;
#endif
    void setConfigFile(const std::string& path, pf::cfgfile::FileState state, const std::string& warning);
    // The file the tab edits, with "(not created yet)" or "(unreadable)"; empty when unknown.
    std::string fileLine() const;
    std::string fileWarning() const;                        // the tab's unreadable-file message, or empty
    int defaultsCount() const;                              // values Select's reset would change on this tab
    float defaultsHold() const;                             // 0..1 of the Select hold; 0 when not held

    // Where the hint row ends, and the file line right-justified on the line above it, as drawn with font.
    struct BottomRow
    {
        int hintsEnd;
        int pathX;
        int pathY;
        std::string path;
    };
    BottomRow bottomRow(const Font& font) const;

    // The Mods tab's description panel for mod (0..modCount()-1), as drawn with font.
    struct PanelLine
    {
        std::string text;
        uint32_t color;
        int indent;
    };
    std::vector<PanelLine> modPanel(const Font& font, int mod) const;
    static uint32_t requirementColor();     // the orange of unmet requirements
    static int lineHeight();                // of the Mods tab's description panel

    struct Painter;

private:
    struct Row
    {
        const pf::Setting* setting;     // null for a group heading
        pf::SettingGroup group;
        std::string initial;
        std::string current;
    };
    struct Mod
    {
        ModView view;
        std::string initial;
        std::string current;
    };

    int rowCount() const;
    const std::vector<int>& rowView() const { return m_tab == Tab::Online ? m_onlineView : m_configView; }
    Row& configRow(int index) { return m_rows[rowView()[index]]; }
    const Row& configRow(int index) const { return m_rows[rowView()[index]]; }
    bool tabShows(const Row& row) const { return (row.group == pf::SettingGroup::Online) == (m_tab == Tab::Online); }
    void pollOnline(uint64_t nowUs);
    bool heading(int index) const;
    void rebuild();
    void toggleShow();
    void applyDefaults();
    const ModView* fileView() const;
    int firstSelectable(int from, int direction) const;
    bool selectable(int index) const;
    void move(int delta);
    void changeValue(int direction, int steps);
    void resetValue();
    void stick(const Input& input, uint64_t nowUs);
    bool repeat(uint32_t held, uint32_t button, uint64_t nowUs);

    int drawHints(Painter& p, bool draw) const;     // returns where the hints end
    void drawManager(Painter& p) const;
    void drawConfigRows(Painter& p) const;
    void drawModRows(Painter& p) const;
    void drawOnline(Painter& p) const;
    void drawUpdate(Painter& p) const;
    void drawUpdating(Painter& p) const;
    void drawActivating(Painter& p) const;
    void drawUsernameRow(Painter& p) const;
    void drawKeyboard(Painter& p) const;
    void drawAccount(Painter& p) const;
    bool accountChoices() const;
    void startAccount(uint32_t held);
    void drawNameResult(Painter& p) const;
    int planTop() const;
    int activateIndex() const { return int(rowView().size()) + (m_usernames ? (AccountsBuilt ? 2 : 1) : 0); }
    bool usernameRow(int index) const;
    bool passphraseRow(int index) const;
    bool signInRow(int index) const { return usernameRow(index) || passphraseRow(index); }
    void drawPassphraseRow(Painter& p) const;
    std::string passStateText() const;
    bool nameAgain() const;
    void keepApart(const char* key, const std::string& value);
    void refreshName();
    size_t keyboardMax() const;
    void wipeKeys();
    void openKeyboard(const std::string& text, uint32_t held, bool passphrase = false);
    void keyboard(uint32_t held, uint32_t pressed, bool released);
    void keyboardTyped(const std::string& text, int caret);
    void keyboardDone(uint32_t held);
    void closeKeyboard(Screen next, uint32_t held);
    std::string nameStateText() const;
    bool activateRow(int index) const;
    void startActivation(uint32_t held);
    Outcome activate(uint32_t held, uint32_t pressed);
    void stopActivation(const std::string& error, const std::string& detail, uint32_t held);
    void endActivation(uint32_t held);
    int nextDownload() const;
    bool switchTab(uint32_t pressed);
    Outcome updateTab(const Input& input, uint32_t pressed, bool tapped, uint64_t nowUs);
    void go(Screen screen, uint32_t held);
    void startUpdate(uint32_t held);
    void lockPower(bool lock);
    std::vector<PanelLine> panelLines(const Painter& p, const Mod* mod, bool buttons) const;
    void drawPopup(Painter& p, const char* text) const;
    void drawPopupFrame(Painter& p, const std::vector<std::string>& lines, bool choices, const char* ok = "OK",
                        const char* back = "Go Back") const;
    void drawProgress(Painter& p) const;
    void endDownload(bool installed);
    // After a feature switched on: its own download, if it needs one.
    void afterSwitch(int modIndex);
    void revertGroup();
    void dropUnsaved();
    void finishFiles();
    void setValue(std::string& current, const std::string& value);
    struct Online
    {
        std::vector<std::string> unmet, problems;
        ActivationPlan plan;
        std::vector<PlanLine> lines;
    };
    const Online& online() const;
    std::vector<std::string> makeUnmet() const;
    std::vector<std::string> makeProblems() const;
    ActivationPlan makePlan() const;
    std::vector<PlanLine> makePlanLines(const ActivationPlan& plan) const;
    void sendValues();

    std::string m_cfgText;
    std::string m_registryText;
    std::string m_configPath;
    pf::cfgfile::FileState m_configState = pf::cfgfile::FileState::Readable;
    std::string m_configWarning;
    std::string m_version;
    std::vector<Row> m_rows;
    std::vector<int> m_configView;      // rows of m_rows the Config tab shows
    std::vector<int> m_onlineView;      // and the Online tab
    std::vector<Mod> m_mods;
    struct ModRow
    {
        int mod;            // -1 for a heading
        std::string group;
    };
    std::vector<ModRow> m_modRows;
    Screen m_screen = Screen::Manager;
    Tab m_tab = Tab::Mods;
    int m_selection[TabCount] = {};
    int m_buttonFocus = 0;
    bool m_show[TabCount] = {};
    uint64_t m_selectSince = 0;         // 0 while Select is up
    bool m_selectDone = false;          // fired or cancelled: nothing more until Select is released
    uint64_t m_flashUntil = 0;          // "Set to default" shows until then
    bool m_touchDown = false;
    int m_touchStartX = 0, m_touchStartY = 0, m_touchX = 0, m_touchY = 0;
    uint64_t m_startUs = 0;
    uint64_t m_nowUs = 0;
    uint32_t m_previous = 0;
    uint32_t m_ignored = 0;             // held when the screen appeared; counts only once released
    uint64_t m_heldSince[4] = {};       // up, down, left, right
    uint64_t m_nextRepeat[4] = {};
    int m_stickAxis = 0;                // 0 inside the dead zone, 1 horizontal, 2 vertical: the push's axis
    uint64_t m_stickSince = 0;
    uint64_t m_stickLastUs = 0;
    double m_stickSteps = 0.0;
    ModFiles* m_files = nullptr;
    int m_download = -1;                // the mod index being fetched
    bool m_askDownload = false;         // the switch asked for a download this update
    bool m_stopping = false;            // cancelled, waiting for the work to end
    bool m_complete = false;            // installed; the dialog waits for any button
    bool m_saving = false;              // the work runs for Save; then it closes
    bool m_forSave = false;             // the download Save asked for; its work follows
    ModFiles::Progress m_progress;
    ModFiles::Offer m_offer;            // the download pop-up's
    ModFiles::Prerequisite m_prerequisite;  // the component the pop-ups are for while m_component
    bool m_component = false;
    bool m_askComponent = false;        // the switch asked for a component's files this update
    int m_afterComponent = -1;          // then: the switched mod's index, or -2 for Save
    bool m_resume = false;              // the error pop-up's OK carries on with m_afterComponent
    std::string m_error;
    Usernames* m_usernames = nullptr;
    Usernames::View m_name;
    unsigned m_nameAnswers = 0;         // answers before the name being checked
    Keyboard* m_keyboard = nullptr;
    std::string m_keys;                 // the keyboard's text, only what a username or passphrase may have
    bool m_forPassphrase = false;       // the keyboard edits the passphrase
    std::string m_savedName;            // revived_name as m_cfgText has it
    std::string m_savedPhrase;          // revived_passphrase as m_cfgText has it
    std::string m_accountName;          // the account offered, made or signed into
    bool m_signIn = false;              // the passphrase keyboard signs in as m_accountName
    bool m_nameAsked = false;           // without accounts: the username asked of nfsu2.xyz once
    unsigned m_accountAnswers = 0;      // answers before the one awaited
    int m_caret = 0;
    bool m_dropped = false;             // the typed text had more
    uint64_t m_quietUntil = 0;          // a keyboard closed: no buttons or touches until then
    bool m_swallowTouch = false;        // ...nor the finger or the stick that was held
    bool m_swallowStick = false;
    bool m_keyTried = false;            // Done was refused: the reason shows
    online::Published m_published;
    OnlineNet* m_net = nullptr;
    OnlineNet::Status m_netStatus;
    bool m_pinged = false, m_checked = false;
    uint64_t m_pingAt = 0, m_checkAt = 0;
    bool m_tabOpened = false;           // the Online or Update tab came up: check for updates when due
    std::string m_notice;
    bool m_noticeGood = false;
    Saver* m_saver = nullptr;
    ActivationMarker* m_marker = nullptr;
    bool m_continueActivation = false;
    std::vector<int> m_packUpdate;      // updatePacks' mods
    bool m_packStarted = false;
    ActivateStep m_actStep = ActivateStep::Done;
    bool m_actStarted = false;          // the step's download or install is running
    bool m_actMarked = false;           // the marker is set
    bool m_actFetching = false;         // the running step was last seen downloading
    bool m_actComponent = false;        // the install step's shared component was fetched or tried
    int m_actJob = -1;                  // the install step's last build
    std::function<std::vector<std::string>()> m_packCheck;
    mutable bool m_packsChecked = false;                    // m_packsUnmet holds the install's check
    mutable std::vector<std::string> m_packsUnmet;
    mutable bool m_onlineKnown = false;                     // m_online is current
    mutable Online m_online;
    mutable unsigned m_onlineMade = 0;
    uint64_t m_actWaitUntil = 0;        // the update step waits for the check until then
    std::string m_errorDetail;
    int m_onlineScroll = 0;
    uint64_t m_scrollAt = 0;            // the next right-stick scroll step
    bool m_cancelUpdate = false;
    bool m_locked = false;              // holds a power_lock
    OnlineNet::Install m_install;
};

// A start-up screen's words; each button's is its label.
struct StartText
{
    const char* title;
    const char* circle;
    const char* start;
    const char* footnote;
};
extern const StartText OnlineStartText, PackStartText;

// The start-up screen when online mode is not available: Start opens the Online tab, Circle plays offline for good.
// With PackStartText, the car packs': Start updates them, Circle asks again at the next start.
enum class StartChoice { Waiting, Settings, Offline };
Rect startButtonRect(int which);    // 0 Play offline, 1 Online settings

class OnlineStartScreen
{
public:
    explicit OnlineStartScreen(const std::vector<std::string>& unmet, const StartText& text = OnlineStartText)
        : m_unmet(unmet), m_text(text) {}
    void begin(uint64_t nowUs);
    StartChoice update(const Input& input, uint64_t nowUs);
    void draw(Canvas& canvas, const Font& font) const;
    const std::vector<std::string>& unmet() const { return m_unmet; }

private:
    std::vector<std::string> m_unmet;
    StartText m_text;
    uint32_t m_previous = 0, m_ignored = ~0u;
    bool m_touchDown = false;
    int m_touchStartX = 0, m_touchStartY = 0, m_touchX = 0, m_touchY = 0;
};
#ifdef NFSU_XYZ_ACCOUNTS
const char* const CloudSavesHelp = "Off: your usual save. On: your online save, kept per username and synced with nfsu2.xyz "
                                   "(needs your passphrase): fetched at start, sent after each save. Your offline save is "
                                   "never overwritten.";
#endif
const char* const StartOfflineLabel = "Play offline and don't show this message again";
const char* const StartSettingsLabel = "Online settings";
const char* const StartFootnote = "Online setup can be done any time from the Live Area -> Mods";

// The car packs' start-up screen: what it says, then the packs' titles.
std::vector<std::string> packStartLines(const std::vector<std::string>& packs);

// Whether the start-up screen shows: online features on, not answered before, something unmet.
bool startScreenNeeded(bool dismissed, bool onlineFeatures, const std::vector<std::string>& unmet);

// A few centred lines on an empty screen: the launcher's error message.
void drawMessage(Canvas& canvas, const Font& font, const std::vector<std::string>& lines);

// Shared with the runner and the tests.
std::string valueOf(const pf::Setting& setting, const std::string& cfgText);
std::string registryValueOf(const pf::Setting& setting, const std::string& registryText);
bool atDefault(const pf::Setting& setting, const std::string& value);
const float StickDeadZone = 0.5f;       // of full deflection, on the stick vector
const float StickDiagonalBand = 4.5f;   // degrees either side of a diagonal where the stick does nothing

}}

#endif
