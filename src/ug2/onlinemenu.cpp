// Online menu: the game thread runs it, the input pump feeds it touches and text, each submitted frame draws it.

#include "onlinemenu.h"

#ifdef NFSU_ONLINE

#include "language.h"
#include "onlinemenu_core.h"
#ifdef DEV_SETTINGS
#include "onlinemenu_fake.h"
#endif
#include "onlinemenu_font.h"
#include "onlinemenu_icons.h"
#include "../roam/game.h"
#ifdef DEV_TOOLS
#include "../dev/console.h"
#endif
#include <native/texture_lookup.h>
#include <lib/gamepad.h>
#include <lib/registry.h>
#include <platform/gxm.h>
#include <platform/imetext.h>
#include <platform/log.h>
#include <platform/overlay.h>
#include <platform/switches.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <recomp.h>
#include <atomic>
#include <string>
#include <utility>
#include <vector>

namespace ug2 { namespace onlinemenu {

namespace
{

using x86::reg32;

const reg32 PeekMessageSlot = 0x00783330;
const reg32 GameState = 0x008654A4;         // 3 front end, 4 and 5 loading, 6 world
const reg32 InputMap = 0x00870788;          // 1 menu map
const reg32 GameMode = 0x00850078;          // 1 career
const reg32 CurrentEvent = 0x0089E7B0;      // 0 free roam, 7 an outrun
const reg32 LanguageTable = 0x007F7020, LanguageNow = 0x007F70D0;
const uint64_t FrameUs = 8000;
const pf::ime::TextLimits ChatLimits = { api::ChatMax, api::ChatMaxBytes }, NameLimits = { api::LobbyNameMax, 4 * api::LobbyNameMax };
const pf::ime::TextLimits WorldLimits = { api::WorldNameMax, api::WorldNameBytes };

enum Mode { ModeOff, ModeOn, ModeFake };

win32::MethodPtr s_peekMessage;
Mode s_mode = ModeOff;

// Game thread.
#ifdef DEV_SETTINGS
FakeNet* s_fake;
#endif
Glyphs* s_glyphs;
Menu* s_menu;
DrawList* s_list;
Saved s_saved;
uint32_t s_built, s_published;
uint64_t s_lastUs;
bool s_warmed;
EventIconLoader s_icons;

// Between the input pump and the game thread.
pf::LwMutex s_inputLock("menu_input");
std::vector<TouchEvent> s_touches;
std::vector<std::pair<Keyboard, std::string>> s_typed;
Keyboard s_keyboardWanted = Keyboard::None, s_keyboardUp = Keyboard::None;
std::u16string s_keyboardTitle;
std::atomic<bool> s_active{false}, s_open{false}, s_away{false};
std::atomic<float> s_labelLeft{IconTouch.x0}, s_resultBottom{0.0f}, s_panelTop{0.0f}, s_panelBottom{0.0f};
TouchCapture s_capture;                     // input pump only

// Between the game thread and the one that submits frames.
pf::LwMutex s_pictureLock("menu_picture");
std::vector<pf::render::OverlayQuad> s_quads;
int s_pulseQuad = -1;
pf::render::OverlayQuad s_pulseBase;
std::vector<uint8_t> s_atlas;
uint32_t s_atlasVersion, s_atlasPage, s_uploaded[2];
pf::render::TextureStorage* s_textures[2];
std::atomic<bool> s_showing{false};

win32::registry::Key* registryKey()
{
    return win32::registry::find(win32::registry::root(win32::HKEY_LOCAL_MACHINE),
                                 "Software\\EA Games\\Need for Speed Underground 2", true);
}

int registryInt(const char* name, int fallback)
{
    win32::registry::Key* key = registryKey();
    reg32 type = 0, value = 0, size = sizeof(value);
    return key && win32::registry::query(key, name, &type, &value, &size) == 0 && type == win32::registry::REG_DWORD
         ? int(value) : fallback;
}

void registrySet(const char* name, int value)
{
    const reg32 v = reg32(value);
    if (win32::registry::Key* key = registryKey())
        win32::registry::setValue(key, name, win32::registry::REG_DWORD, &v, sizeof(v));
}

void load()
{
    s_saved.stream = registryInt("OnlineMenu_ChatOnRight", 1) != 0;
    const int filter = registryInt("OnlineMenu_ChatFilter", 0);
    s_saved.filter = filter < 0 || filter > int(Filter::Global) ? BaseFilter : keptFilter(Filter(filter));
    s_saved.solid = registryInt("OnlineMenu_SolidCars", 2);
    if (s_saved.solid > 1)
        s_saved.solid = -1;
    s_saved.hideEvents = registryInt("OnlineMenu_HideCompletedEvents", 0) != 0;
    [[maybe_unused]] static const char* const Kinds[] = { "ghost", "solid", "ghost_all" };
    s_menu->setSaved(s_saved, NFSU_DEV_CHOICE("free_roam_cars", Kinds, 3, 0) == 1);
}

void save()
{
    const Saved now = s_menu->saved();
    if (now == s_saved)
        return;
    if (now.stream != s_saved.stream)
        registrySet("OnlineMenu_ChatOnRight", now.stream);
    if (keptFilter(now.filter) != keptFilter(s_saved.filter))
        registrySet("OnlineMenu_ChatFilter", int(keptFilter(now.filter)));
    if (now.solid != s_saved.solid)
        registrySet("OnlineMenu_SolidCars", now.solid);
    if (now.hideEvents != s_saved.hideEvents)
        registrySet("OnlineMenu_HideCompletedEvents", now.hideEvents);
    s_saved = now;
}

const Language& gameLanguage()
{
    const reg32 now = rc::ld32(LanguageNow);
    for (int i = 0; i < language::Count; ++i)
        if (rc::ld32(LanguageTable + 16 * reg32(i)) == now)
            return languageOf(language::Names[i]);
    return Languages[0];
}

std::u16string utf16(const char* utf8)
{
    std::u16string out;
    while (const uint32_t code = pf::ime::nextUtf8(&utf8))
        out += char16_t(code > 0xffff ? '?' : code);
    return out;
}

// The outrun leaderboard is where the icon is.
bool hiddenForOutrun(reg32 event)
{
    return event == 7;
}

bool drivingFree()
{
    const reg32 event = rc::ld32(CurrentEvent);
    return rc::ld32(InputMap) != 1 && rc::ld32(GameState) == 6 && rc::ld32(GameMode) == 1 && (event == 0 || event == 7)
        && !hiddenForOutrun(event) && !roam::game::remoteUp();
}

bool menuMayShow()
{
    if (!drivingFree())
        return false;
    if (s_mode == ModeFake)
        return true;
    const api::Status& s = s_menu->status();
    return roam::game::on() && !s.racing && ((s.online && s.freeRoam) || s_menu->switching());
}

// A texture the game has loaded.
bool gameTexture(uint32_t hash, GameTexture* out)
{
    const reg32 info = native::texture::find(hash, 0, 0);
    if (!info)
        return false;
    out->pixels = rc::host(rc::ld32(info + 0x70));
    out->bytes = rc::ld32(info + 0x38);
    out->width = int(rc::ld16(info + 0x44));
    out->height = int(rc::ld16(info + 0x46));
    out->format = rc::ld8(info + 0x4a);
    return true;
}

// The game's event icons; true when the picture changes.
bool icons(uint64_t now)
{
    if (!s_menu->visible())
        return false;
    uint32_t missing = 0;
    const bool changed = s_icons.step(int64_t(now), gameTexture, *s_glyphs, &missing);
    if (changed)
        pf::logInfo("online menu: event icons %02x of the game's textures", s_icons.found());
    if (missing)
        pf::logInfo("online menu: event icons %02x not found, drawn ones instead", missing);
    return changed;
}

// The fonts open while the trip to the world loads.
void fonts()
{
    if (!s_warmed)
    {
        const reg32 state = rc::ld32(GameState);
        if (s_mode == ModeFake ? state < 4 || state > 6 : !s_menu->status().online)
            return;
        s_warmed = true;
        openSystemFont();
        for (char c = ' '; c < 127; ++c)
        {
            const char one[2] = { c, 0 };
            s_glyphs->warm(one);
        }
        const Language& l = gameLanguage();
        for (const char* t : l.texts)
            s_glyphs->warm(t);
    }
}

void publish()
{
    s_quads = s_list->quads();
    s_pulseQuad = s_menu->pulseQuad();
    if (s_pulseQuad >= 0)
        s_pulseBase = s_quads[size_t(s_pulseQuad)];
    if (s_atlasVersion != s_glyphs->atlas().version())
    {
        s_atlas = s_glyphs->atlas().blocks();
        s_atlasVersion = s_glyphs->atlas().version();
        s_atlasPage = s_glyphs->generation() & 1;
    }
    s_showing = !s_quads.empty();
}

// The race icon's corners, nothing else.
void pulse(uint64_t now)
{
    const float scale = pulseScale(int64_t(now)), x = (s_pulseBase.x0 + s_pulseBase.x1) / 2, y = (s_pulseBase.y0 + s_pulseBase.y1) / 2;
    pf::render::OverlayQuad& q = s_quads[size_t(s_pulseQuad)];
    q.x0 = x + (s_pulseBase.x0 - x) * scale;
    q.x1 = x + (s_pulseBase.x1 - x) * scale;
    q.y0 = y + (s_pulseBase.y0 - y) * scale;
    q.y1 = y + (s_pulseBase.y1 - y) * scale;
}

void frame(win32::WinApplication* app, x86::CPU& cpu)
{
    const uint64_t now = pf::ticksUs();
    if (now - s_lastUs < FrameUs)
        return;
    s_lastUs = now;
#ifdef DEV_SETTINGS
    if (s_fake)
        s_fake->step(int64_t(now), drivingFree() || s_menu->open());
#endif
    roam::game::remoteFrame(app, cpu);
    switch (const int answer = roam::game::remoteAnswer())
    {
    case 0:
    case 1:
        s_menu->cardAnswered(answer == 1);
        break;
    case 2:
        s_menu->cardOpened(false, true);
        break;
    default:
        break;
    }
    s_menu->setLanguage(gameLanguage());
    const bool wasActive = s_active;
    s_menu->frame(int64_t(now), menuMayShow());
    s_active = s_menu->visible();
    if (wasActive && !s_active)
        win32::Gamepad::cancelChat();

    std::vector<TouchEvent> touches;
    std::vector<std::pair<Keyboard, std::string>> typed;
    {
        pf::LwLockGuard lock(s_inputLock);
        touches.swap(s_touches);
        typed.swap(s_typed);
    }
    for (const TouchEvent& t : touches)
    {
        if (t.tap)
            s_menu->tap(t.x, t.y);
        else
            s_menu->drag(t.x, t.y, t.dy);
    }
    for (const auto& t : typed)
        s_menu->typed(t.first, t.second);
    CardRequest card;
    if (s_menu->takeCard(&card))
    {
        const int r = roam::game::remoteOpen(app, cpu, card.raceHash);
        pf::logInfo("online menu: race card asked for, race %08x, lobby %08x: %s", card.raceHash, card.lobbyId,
                    r == 0 ? "opening" : r == 1 ? "not now" : "no such race");
        s_menu->cardOpened(r == 0, r != 2);
    }
    const Keyboard keyboard = s_menu->takeKeyboard();
    if (keyboard != Keyboard::None)
    {
        pf::LwLockGuard lock(s_inputLock);
        s_keyboardWanted = keyboard;
        s_keyboardTitle = utf16(s_menu->keyboardTitle(keyboard));
    }
    s_open = s_menu->takesTouches();
    s_away = s_menu->awayUp();
    save();
    fonts();

    const bool iconsFound = icons(now), redrawn = s_glyphs->update() || iconsFound;
    if (redrawn || s_built != s_menu->version())
    {
        s_menu->build(*s_list);
        s_built = s_menu->version();
        s_labelLeft = s_menu->labelLeft();
        s_resultBottom = s_menu->resultBottom();
        s_panelTop = s_menu->panelTop();
        s_panelBottom = s_menu->panelBottom();
        s_published = s_built - 1;
    }
    if ((s_published != s_built || s_pulseQuad >= 0) && s_pictureLock.tryLock())
    {
        if (s_published != s_built)
            publish();
        if (s_pulseQuad >= 0)
            pulse(now);
        s_pictureLock.unlock();
        s_published = s_built;
    }
}

void peekMessageHook(win32::WinApplication* app, x86::CPU& cpu)
{
    s_peekMessage(app, cpu);
    frame(app, cpu);
}

// The input pump's touch filter.
void touchFilter(win32::controls::PadSample& pad, uint64_t nowUs, bool keyboard)
{
    TouchEvent events[TouchCapture::MaxEvents];
    const int count = s_capture.filter(pad, { s_active, s_open, keyboard, s_labelLeft, s_away, s_resultBottom, s_panelTop, s_panelBottom }, nowUs, events);
    pf::LwLockGuard lock(s_inputLock);
    if (s_touches.size() < 64)
        s_touches.insert(s_touches.end(), events, events + count);
    if (s_keyboardWanted != Keyboard::None)
    {
        s_keyboardUp = s_keyboardWanted;
        s_keyboardWanted = Keyboard::None;
        win32::Gamepad::requestChat(s_keyboardTitle.c_str(), s_keyboardUp == Keyboard::Chat ? ChatLimits
                                                             : s_keyboardUp == Keyboard::World ? WorldLimits : NameLimits);
    }
}

void chatTyped(const char* utf8)
{
    pf::LwLockGuard lock(s_inputLock);
    s_typed.emplace_back(s_keyboardUp, utf8);
}

bool overlayWanted()
{
    return s_showing;
}

bool overlayDraw(pf::render::Frame& frame, uint32_t width, uint32_t height, uint16_t viewport, pf::render::DrawCall* draw)
{
    pf::LwLockGuard lock(s_pictureLock);
    if (s_quads.empty())
        return false;
    pf::gxm::Device& gpu = pf::gxm::Device::get();
    pf::render::TextureStorage*& texture = s_textures[s_atlasPage];
    if (!texture)
    {
        const pf::texmem::Tag ui{ pf::texmem::OwnerUi, -1 };
        texture = gpu.createTexture({ pf::texture::FormatBC2, 1, false, false, Atlas::Size, Atlas::Size, false }, &ui);
        if (!texture)
            return false;
    }
    if (s_uploaded[s_atlasPage] != s_atlasVersion)
    {
        const uint64_t start = pf::ticksUs();
        gpu.writeTexture(texture, 0, 0, s_atlas.data(), Atlas::Size * 4);
        s_uploaded[s_atlasPage] = s_atlasVersion;
        pf::logInfo("online menu: glyphs written in %u us, %u quads", unsigned(pf::ticksUs() - start), unsigned(s_quads.size()));
    }
    return pf::render::overlayDraw(frame, texture, s_quads.data(), uint32_t(s_quads.size()), width, height, viewport, draw);
}

const pf::render::OverlaySource Source = { overlayWanted, overlayDraw };

#ifdef DEV_TOOLS
console::MenuView consoleView()
{
    static const char* const Pages[] = { "main", "races", "chat", "lobbies", "find", "create", "settings" };
    console::MenuView v;
    v.visible = s_active;
    v.open = s_open;
    v.page = Pages[int(s_menu->page()) % 7];
    v.icon[0] = IconTouch.x0;
    v.icon[1] = IconTouch.y0;
    v.icon[2] = IconTouch.x1;
    v.icon[3] = IconTouch.y1;
    for (const DrawList::Label& l : s_list->labels())
        v.labels.push_back({ l.text, l.area.x0, l.area.y0, l.area.x1, l.area.y1 });
    return v;
}
#endif

}

void configure(win32::WinApplication& app)
{
    static const char* const Modes[] = { "off", "on", "fake" };
    s_mode = Mode(NFSU_DEV_CHOICE("online_menu", Modes, 3, ModeOn));
    if (s_mode == ModeOff)
        return;
#ifdef DEV_SETTINGS
    if (s_mode == ModeFake)
        s_fake = new FakeNet();
    Net& net = s_fake ? static_cast<Net&>(*s_fake) : realNet();
#else
    Net& net = realNet();
#endif
    s_glyphs = new Glyphs(systemFont());
    s_menu = new Menu(net, *s_glyphs);
    s_list = new DrawList(*s_glyphs);
    load();
    s_peekMessage = app.replaceMethod(rc::ld32(PeekMessageSlot), peekMessageHook);
    win32::Gamepad::setTouchFilter(touchFilter);
    win32::Gamepad::setChatTaker(chatTyped);
    pf::render::g_overlaySource = &Source;
#ifdef DEV_TOOLS
    console::setMenuSource(consoleView);
    DrawList::keepLabels = *NFSU_DEV_STRING("remote_console", "") != 0;
#endif
    pf::logInfo("online menu: %s", Modes[s_mode]);
}

}}

#endif
