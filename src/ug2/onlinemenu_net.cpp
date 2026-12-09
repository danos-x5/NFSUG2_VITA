// Online menu: menuapi.h as a Net; weak stand-ins until the network side is linked in.

#include "onlinemenu_net.h"

#ifdef DEV_SETTINGS

namespace roam { namespace menuapi {

#define NFSU_WEAK __attribute__((weak))
NFSU_WEAK Revisions revisions() { return Revisions(); }
NFSU_WEAK Status status() { return Status(); }
NFSU_WEAK std::vector<Race> races() { return {}; }
NFSU_WEAK std::vector<Message> messages(Scope) { return {}; }
NFSU_WEAK std::vector<Lobby> lobbies() { return {}; }
NFSU_WEAK Ticket refreshLobbies() { return 1; }
NFSU_WEAK Ticket findLobby(const std::string&) { return 1; }
NFSU_WEAK bool foundLobby(Ticket, Lobby*) { return false; }
NFSU_WEAK Ticket switchLobby(const std::string&) { return 1; }
NFSU_WEAK Ticket createLobby(const std::string&, bool, const std::string&) { return 1; }
NFSU_WEAK Ticket joinRace(uint32_t) { return 1; }
NFSU_WEAK void dismissRace(uint32_t) {}
NFSU_WEAK Ticket sendChat(Scope, const std::string&) { return 1; }
NFSU_WEAK Result result(Ticket) { return Result::NoConnection; }
NFSU_WEAK std::string reason(Ticket) { return ""; }
NFSU_WEAK void askRaces() {}
NFSU_WEAK void setSolid(bool) {}
NFSU_WEAK void setHideEvents(bool) {}
NFSU_WEAK RaceLobby raceLobby() { return RaceLobby(); }
NFSU_WEAK std::vector<RaceNotice> raceNotices() { return {}; }
NFSU_WEAK RaceResult raceResult() { return RaceResult(); }
NFSU_WEAK int raceFee() { return 0; }
NFSU_WEAK bool startRace(bool) { return false; }
NFSU_WEAK bool nextCar() { return false; }
NFSU_WEAK bool openRace() { return false; }
NFSU_WEAK bool nextWho() { return false; }
NFSU_WEAK bool leaveRace() { return false; }
NFSU_WEAK std::vector<World> worlds() { return {}; }
NFSU_WEAK void askWorlds() {}
NFSU_WEAK Result changeWorld(const std::string&) { return Result::NoConnection; }
NFSU_WEAK WorldMove worldMove() { return WorldMove(); }
NFSU_WEAK RacePanel racePanel() { return RacePanel(); }
NFSU_WEAK bool nextPanelLobby() { return false; }
NFSU_WEAK Ticket joinPanelLobby(uint32_t) { return 1; }
NFSU_WEAK bool hostHere(bool) { return false; }
NFSU_WEAK void panelShown(bool) {}
#undef NFSU_WEAK

}}

namespace ug2 { namespace onlinemenu {

namespace
{

class Real : public Net
{
public:
    api::Revisions revisions() override { return api::revisions(); }
    api::Status status() override { return api::status(); }
    std::vector<api::Race> races() override { return api::races(); }
    std::vector<api::Message> messages(api::Scope scope) override { return api::messages(scope); }
    std::vector<api::Lobby> lobbies() override { return api::lobbies(); }
    api::Ticket refreshLobbies() override { return api::refreshLobbies(); }
    api::Ticket findLobby(const std::string& name) override { return api::findLobby(name); }
    bool foundLobby(api::Ticket ticket, api::Lobby* out) override { return api::foundLobby(ticket, out); }
    api::Ticket switchLobby(const std::string& name) override { return api::switchLobby(name); }
    api::Ticket createLobby(const std::string& name, bool isPublic, const std::string& region) override
    {
        return api::createLobby(name, isPublic, region);
    }
    api::Ticket joinRace(uint32_t lobbyId) override { return api::joinRace(lobbyId); }
    void dismissRace(uint32_t lobbyId) override { api::dismissRace(lobbyId); }
    api::Ticket sendChat(api::Scope scope, const std::string& text) override { return api::sendChat(scope, text); }
    api::Result result(api::Ticket ticket) override { return api::result(ticket); }
    std::string reason(api::Ticket ticket) override { return api::reason(ticket); }
    void askRaces() override { api::askRaces(); }
    void setSolid(bool solid) override { api::setSolid(solid); }
    void setHideEvents(bool hide) override { api::setHideEvents(hide); }
    api::RaceLobby raceLobby() override { return api::raceLobby(); }
    std::vector<api::RaceNotice> raceNotices() override { return api::raceNotices(); }
    api::RaceResult raceResult() override { return api::raceResult(); }
    int raceFee() override { return api::raceFee(); }
    bool startRace(bool solo) override { return api::startRace(solo); }
    bool nextCar() override { return api::nextCar(); }
    bool openRace() override { return api::openRace(); }
    bool nextWho() override { return api::nextWho(); }
    bool leaveRace() override { return api::leaveRace(); }
    std::vector<api::World> worlds() override { return api::worlds(); }
    void askWorlds() override { api::askWorlds(); }
    api::Result changeWorld(const std::string& name) override { return api::changeWorld(name); }
    api::WorldMove worldMove() override { return api::worldMove(); }
    api::RacePanel racePanel() override { return api::racePanel(); }
    bool nextPanelLobby() override { return api::nextPanelLobby(); }
    api::Ticket joinPanelLobby(uint32_t lobbyId) override { return api::joinPanelLobby(lobbyId); }
    bool hostHere(bool friendsOnly) override { return api::hostHere(friendsOnly); }
    void panelShown(bool shown) override { api::panelShown(shown); }
};

}

Net& realNet()
{
    static Real s_net;
    return s_net;
}

}}

#endif
