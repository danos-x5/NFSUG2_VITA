#ifndef ROAM_GAME_H_
#define ROAM_GAME_H_

// Free roam in the game: the hooks' side of roam_game.c. Online features are fixed at boot; each trip into career
// free roam is online or offline as asked, offline until answered.

#include <cstdint>
#include <string>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace roam
{

class VirtualLan;

namespace game
{

typedef void (*Guest)(win32::WinApplication* app, x86::CPU& cpu);

// GetTextureInfo's look at friends' paint slots past the game's six: set only while free roam is on.
inline uint32_t (*g_texture)(uint32_t hash) = nullptr;
// A front-end package's objects before they are drawn (0x5114F0).
inline void (*g_packageList)(uint32_t list) = nullptr;

// Reads free_roam once, at start before the game runs; on (and online play available): allocates the session and car
// slots, and the game's Winsock uses the virtual LAN. A release build has free roam off as a constant: none of its
// code is compiled in.
void boot(const std::string& gameFolder, win32::WinApplication* app = nullptr);
#ifdef DEV_SETTINGS
// Online features for this run: set by boot, never changed.
bool activated();
// Activated, this trip answered Online: hooks act, else the game's.
bool on();
// On, by an answer or the boot's free roam.
bool onlineTrip();
// Another player's car in online free roam; game thread only.
bool otherPlayer(uint32_t car);
#else
constexpr bool activated() { return false; }
constexpr bool on() { return false; }
constexpr bool onlineTrip() { return false; }
constexpr bool otherPlayer(uint32_t) { return false; }
#endif
// The virtual LAN, while free roam is on; else null.
VirtualLan* lan();

// GameLoop, before the view update (0x581475): the frame's work.
void frame(win32::WinApplication* app, x86::CPU& cpu);
// After the HUD update: the names over friends' cars.
void hud(win32::WinApplication* app, x86::CPU& cpu);

// True: refuse this SetPhysicsMode (the null brain's wake-up of a friend's car).
bool refusePhysicsMode(x86::CPU& cpu, bool wakeUp);
// Contact pair 0x5B2610: 0 not handled, 1 let go without the guest (ret), 2 the guest ran.
int contact(win32::WinApplication* app, x86::CPU& cpu, Guest guest);
// Camera car test 0x44AC10 and the race's new AI goals 0x42CD60, around the guest.
void cameraCars(win32::WinApplication* app, x86::CPU& cpu, Guest guest);
void goals(win32::WinApplication* app, x86::CPU& cpu, Guest guest);
// GetTextureInfo: a friend's paint slot past the game's six, 0 for the game's own.
uint32_t texture(uint32_t hash);
void packageList(uint32_t list);
// The car memory hooks below follow activated(), not the trip.
// bSlotPool's entry count for its name.
uint32_t pool(uint32_t name, uint32_t count);
// CarLoader: true runs the guest (give back the pool's extra block; grow the pool).
bool loaderRelease(win32::WinApplication* app, x86::CPU& cpu);
bool poolGrow(uint32_t size);
// True for a free inside a kept Cars pool extra.
bool extraHeld(uint32_t block);
// After such a free: gives the extra back once free.
void extraFreed(win32::WinApplication* app, x86::CPU& cpu);
// CarLoader purge from a load step's memory check: true when done here (eax 1).
// Loader use: the purge under way ends first.
void loaderUse(win32::WinApplication* app, x86::CPU& cpu);
bool purge(win32::WinApplication* app, x86::CPU& cpu, bool fromLoadCheck);
// CarLoader 0x633C10: true: this ride's paint waits.
bool paintLater(uint32_t textures);
// Its loops 0x611F10 and 0x612EE0: true: another thread makes these pixels.
bool paintSkin(uint32_t job);
bool paintRim(uint32_t target, uint32_t source, uint32_t mask, uint32_t colour);
// The dev log's time of one the game runs.
bool paintTimed();
void paintTook(uint32_t us);
// Read service 0x57EF60, around the guest: the frame's call may wait.
void readService(win32::WinApplication* app, x86::CPU& cpu, Guest guest);
// Races from free roam: the race card's message (true: taken, the guest not run), UI_Pause's (seen before the
// guest), the crib's (true: taken).
bool card(win32::WinApplication* app, x86::CPU& cpu);
void pauseMessage(win32::WinApplication* app, x86::CPU& cpu);
bool cribMessage(win32::WinApplication* app, x86::CPU& cpu);
// A trip's player's online name by its LAN name.
void raceName(const char* lan, char* out, unsigned size);
#ifdef DEV_SETTINGS
// Around a trip's package draw: the top screen last.
void tripDraw(win32::WinApplication* app, x86::CPU& cpu);
void tripDrawn();
// Its EA Trax pop-up (cdecl): true when held back.
bool tripPopup(win32::WinApplication* app, x86::CPU& cpu);
#endif
#ifdef DEV_SETTINGS
// Drift mode's switch is ours: the drift event's routines skip.
bool driftOwned();
// ShowNiftyDriftyMessage on this HUD: true skips it.
bool driftMessageSkipped(uint32_t hud);
// Runs a music call with the switch hidden from it.
void withoutDrift(win32::WinApplication* app, x86::CPU& cpu, Guest guest);
#endif
// Dialog 0x558790 (cdecl): true when the crib's question became ours (the guest not run).
bool cribDialog(win32::WinApplication* app, x86::CPU& cpu);
#ifdef DEV_SETTINGS
// Front-end start method around its guest: unasked trips ask.
void careerStart(win32::WinApplication* app, x86::CPU& cpu, int which, Guest guest);
// Each frame: session, re-ask, trip's end at the main menu.
void careerFrame(win32::WinApplication* app, x86::CPU& cpu);
#endif
#ifdef DEV_SETTINGS
// The online menu's race card, opened away from its marker. Open: 0 asked, 1 not now, 2 no such race.
int remoteOpen(win32::WinApplication* app, x86::CPU& cpu, uint32_t raceHash);
// From the request until the world runs again.
bool remoteUp();
// Each frame, whether this trip is online or not.
void remoteFrame(win32::WinApplication* app, x86::CPU& cpu);
// Once, after it: -1 none yet, 0 No, 1 Yes, 2 never opened.
int remoteAnswer();
#endif
// Each frame: the Online attempt's end, on to the world or why not.
void cribFrame(win32::WinApplication* app, x86::CPU& cpu);
#ifdef DEV_TOOLS
// The remote console's part of free roam's frame; set before start.
typedef void (*ConsoleFrame)(void* cpu, int (*run)(void* cpu, const char* command, long* wait));
void setConsoleFrame(ConsoleFrame frame);
#endif

}}

#endif
