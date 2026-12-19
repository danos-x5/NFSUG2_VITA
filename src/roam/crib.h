#ifndef ROAM_CRIB_H_
#define ROAM_CRIB_H_

// Online or Offline Free Roam?: the crib's question in place of Return to Explore Mode? (handler 0x4AF3A0), and
// the same question at the front end's other starts of career free roam.

#include "relay.h"
#include <cstdint>

namespace roam { namespace crib
{

// The game's question (0x4AF59F, 0x4AF630 into 0x558790): its Yes (on to the world), its No (stay), its text.
const uint32_t GameYes = 0x451e768eu;
const uint32_t GameNo = 0x43da9fd0u;
const uint32_t GameText = 0x60b42afbu;
// Our answers; roam_game.c's MSG_CRIB_OFFLINE and MSG_CRIB_ONLINE.
const uint32_t Offline = 0x4d505321u;
const uint32_t Online = 0x4d505322u;

// 0x558790's yes, no and text arguments are the crib's question.
inline bool question(uint32_t yes, uint32_t no, uint32_t text)
{
    return yes == GameYes && no == GameNo && text == GameText;
}

// The crib's dialog: the question, or why the Online attempt failed (roam_game_crib_ask's why).
enum Why : int
{
    Ask = 0,
    NoConnection = 1,
    NeedsVersion = 2,
    NeedsSet = 3,
    NeedsName = 4,          // the chosen username is taken
    NameNotAllowed = 5,
};

// roam::State as roam_vita_net_state gives it.
enum NetState : int
{
    NetOff = 0,
    NetJoining = 1,
    NetOnline = 2,
    NetRefused = 3,
    NetFailed = 4,
};

// A refusal the player must fix in the launcher; Ask for none.
inline Why refusalWhy(uint8_t reason)
{
    switch (reason)
    {
    case relay::OldVersion:
        return NeedsVersion;
    case relay::OnlineSet:
        return NeedsSet;
    case relay::NameTaken:
        return NeedsName;
    case relay::BadName:
        return NameNotAllowed;
    default:
        return Ask;
    }
}

// A refusal the launcher's Online tab puts right.
inline bool refused(uint8_t reason)
{
    return refusalWhy(reason) != Ask;
}

struct Attempt
{
    bool done = false;
    bool online = false;
    Why why = Ask;
};

// The Online attempt from the network's state: joined, failed (why), or still joining.
inline Attempt attempt(int state, uint8_t refusal, bool timedOut)
{
    Attempt a;
    a.online = state == NetOnline;
    a.done = a.online || state != NetJoining || timedOut;
    if (a.done && !a.online)
    {
        const Why w = state == NetRefused ? refusalWhy(refusal) : Ask;
        a.why = w == Ask ? NoConnection : w;
    }
    return a;
}

struct Answer
{
    bool ours = false;
    bool offline = false;       // this trip the game's own, until the next crib exit
    uint32_t message = 0;       // what the crib's handler gets instead
};

inline Answer answer(uint32_t message)
{
    Answer a;
    a.ours = message == Offline || message == Online;
    a.offline = message == Offline;
    a.message = a.ours ? GameYes : message;
    return a;
}

// The front end's starts of career free roam that skip the crib, by the screen method (vtable) that makes them.
enum Start : int
{
    ResumeItem = 0,     // UI_StartCareer's Resume item 0x4AF0C0 (pkg, msg, a3, a4, a5): 0x495A30
    StartCareer = 1,    // UI_StartCareer 0x4AF2C0 (msg, obj, a3, a4): a career loaded, 0x495A30
    CarLot = 2,         // UI_CareerCarLot 0x4ED9E0 (msg, obj, a3, a4): 0x5404A0
    StartCount = 3,
};
const uint32_t StartMethods[StartCount] = { 0x004af0c0u, 0x004af2c0u, 0x004ed9e0u };
const char* const StartScreens[StartCount] = { "UI_StartCareer.fng", "UI_StartCareer.fng", "UI_CareerCarLot.fng" };
const uint32_t ItemButton = 0x0c407210u;
const uint32_t SavedWorld = 0x461a18eeu;     // the memory card's save or load done: on to the world
const uint32_t CarChosen = 0x51123592u;
const uint32_t CribUnlocked = 0xdd60e403u;   // a career flag: 0x495A30 goes to the crib, whose exit asks

// Stack words taken (its ret); the message's offset.
inline uint32_t startWords(Start s)
{
    return s == ResumeItem ? 5 : 4;
}

inline uint32_t startMessageAt(Start s)
{
    return s == ResumeItem ? 8 : 4;
}

// This message makes the method start career free roam.
inline bool startsWorld(Start s, uint32_t message, bool careerLoaded)
{
    switch (s)
    {
    case ResumeItem:
        return message == ItemButton;
    case StartCareer:
        return message == SavedWorld && careerLoaded;
    case CarLot:
        return message == SavedWorld || message == CarChosen;
    default:
        return false;
    }
}

struct StartView
{
    bool activated = false;
    bool asked = false;         // this trip answered (a question, or the boot's free roam)
    bool raceTrip = false;      // a lobby race's way out or back (mprace)
    bool cribUnlocked = false;
};

// An unasked trip asks, unless the crib will.
inline bool startAsks(Start s, uint32_t message, bool careerLoaded, const StartView& v)
{
    return v.activated && !v.asked && !v.raceTrip && startsWorld(s, message, careerLoaded) &&
           (s == CarLot || !v.cribUnlocked);
}

enum StartAct : int
{
    NotOurs = 0,
    GoOffline,
    GoOnline,
    Stay,       // Cancel or Back at Resume: nothing starts
    AskAgain,   // after the memory card's load or new profile, or the car lot's buy: no way back
};

inline StartAct startAnswer(Start s, uint32_t message)
{
    if (message == Offline)
        return GoOffline;
    if (message == Online)
        return GoOnline;
    if (message == GameNo)
        return s == ResumeItem ? Stay : AskAgain;
    return NotOurs;
}

}}

#endif
