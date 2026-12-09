// Online menu: a network that exists only here, scripted or driven by a test.
#ifndef UG2_ONLINEMENU_FAKE_H_
#define UG2_ONLINEMENU_FAKE_H_

#ifdef DEV_SETTINGS

#include "onlinemenu_net.h"
#include <algorithm>
#include <deque>
#include <map>

namespace ug2 { namespace onlinemenu {

class FakeNet : public Net
{
public:
    static const int ChatPerMinute = 5;
    FakeNet();
    // Moves the script and the answers on; no script in tests.
    void step(int64_t nowUs, bool script);
    void touchStatus() { ++m_revisions.status; }
    void addRace(const api::Race& race);
    void addFirst(const api::Race& race) { addRace(race); std::rotate(m_races.begin(), m_races.end() - 1, m_races.end()); }
    void removeRace(uint32_t lobbyId);
    void say(api::Scope scope, const char* name, const char* text);
    void setRaceLobby(const api::RaceLobby& lobby);
    void raceNote(api::RaceNote note, const char* name = "", int number = 0);
    void raceResult(const api::RaceResult& result);
    void raceFeeIs(int fee);
    // The script's states, one after the other.
    static const std::vector<api::RaceResult>& scriptResults();
    static const std::vector<api::RaceFacts>& scriptFacts();
    void answerAs(api::Result result) { m_forced = result; }    // Pending: as the script has it

    api::Revisions revisions() override { return m_revisions; }
    api::Status status() override;
    std::vector<api::Race> races() override { return qualifies ? m_races : std::vector<api::Race>(); }
    std::vector<api::Message> messages(api::Scope scope) override;
    std::vector<api::Lobby> lobbies() override { return m_listed; }
    api::Ticket refreshLobbies() override;
    api::Ticket findLobby(const std::string& name) override;
    bool foundLobby(api::Ticket ticket, api::Lobby* out) override;
    api::Ticket switchLobby(const std::string& name) override;
    api::Ticket createLobby(const std::string& name, bool isPublic, const std::string& region) override;
    api::Ticket joinRace(uint32_t lobbyId) override;
    void dismissRace(uint32_t lobbyId) override { dismissedRace = lobbyId; }
    api::Ticket sendChat(api::Scope scope, const std::string& text) override;
    api::Result result(api::Ticket ticket) override;
    std::string reason(api::Ticket) override { return refusedWhy; }
    void askRaces() override { ++raceAsks; }
    void setSolid(bool solid) override { solidSet = solid ? 1 : 0; }
    void setHideEvents(bool hide) override { hideEventsSet = hide ? 1 : 0; }
    api::RaceLobby raceLobby() override { return m_raceLobby; }
    std::vector<api::RaceNotice> raceNotices() override { return m_raceNotices; }
    api::RaceResult raceResult() override { return m_raceResult; }
    int raceFee() override { return m_raceFee; }
    bool startRace(bool solo) override;
    bool nextCar() override;
    bool openRace() override;
    bool nextWho() override;
    bool leaveRace() override;
    std::vector<api::World> worlds() override;
    void askWorlds() override;
    api::Result changeWorld(const std::string& name) override;
    api::WorldMove worldMove() override { return m_move; }
    api::RacePanel racePanel() override { return m_panel; }
    bool nextPanelLobby() override;
    api::Ticket joinPanelLobby(uint32_t lobbyId) override;
    bool hostHere(bool friendsOnly) override { hostAsks += 1 + friendsOnly; return false; }
    void panelShown(bool shown) override { panelUp = shown; }
    void setPanel(const api::RacePanel& panel);

    api::Status state;
    int solidSet = -1;              // -1: setSolid not called
    int hideEventsSet = -1;
    bool qualifies = true;          // the player, for the races
    uint32_t joinedRace = 0;        // last joinRace
    uint32_t dismissedRace = 0;     // last dismissRace
    int raceAsks = 0;
    std::string refusedWhy;         // reason()
    int raceStarts = 0, raceSolos = 0, raceOpens = 0, carTaps = 0, raceLeaves = 0;
    std::string world;              // "" the main world
    api::WorldWait worldHold = api::WorldWait::None;
    int worldAsks = 0;
    bool countsKnown = true;        // the server answers askWorlds
    uint32_t panelJoined = 0;       // last joinPanelLobby
    bool panelUp = false;           // panelShown
    int hostAsks = 0;               // hostHere: 1 each, 2 friends only

private:
    struct Request
    {
        int64_t     dueUs;
        api::Result result;
        std::string lobby;          // switchLobby, createLobby and findLobby
        bool        enters, listed;
        uint32_t    message;        // sendChat
    };
    api::Ticket ask(api::Result result, const std::string& lobby = "", bool enters = false);
    void finish(Request& request);
    int wait() const;
    void raceScript(int event);

    api::RaceLobby m_raceLobby;
    api::RacePanel m_panel;
    std::vector<api::RaceNotice> m_raceNotices;
    api::RaceResult m_raceResult;
    int m_raceFee = 0;
    api::RaceKind m_raceKind = api::RaceKind::Circuit;
    int64_t m_raceOffAt = 0;        // a scripted start is called off then
    api::Revisions m_revisions;
    std::vector<api::Race> m_races;
    std::vector<api::Lobby> m_lobbies, m_listed;
    std::vector<api::Message> m_messages;
    std::map<api::Ticket, Request> m_requests;
    std::deque<int64_t> m_sentUs;
    api::Result m_forced = api::Result::Pending;
    api::Ticket m_next = 1;
    uint32_t m_nextMessage = 1;
    int64_t m_now = 0, m_scripted = 0;     // the script's clock stands still without it
    int m_event = 0;
    api::WorldMove m_move;
    int64_t m_moveAt = 0, m_countsAt = 0;
    bool m_counted = false;
    void worldStep();
};

}}

#endif

#endif
