// Online menu: the network behind it, roam/menuapi.h or a scripted stand-in.
#ifndef UG2_ONLINEMENU_NET_H_
#define UG2_ONLINEMENU_NET_H_

#ifdef DEV_SETTINGS

#include "../roam/menuapi.h"

namespace ug2 { namespace onlinemenu {

namespace api = roam::menuapi;

// menuapi.h's calls, one for one.
class Net
{
public:
    virtual ~Net() {}
    virtual api::Revisions revisions() = 0;
    virtual api::Status status() = 0;
    virtual std::vector<api::Race> races() = 0;
    virtual std::vector<api::Message> messages(api::Scope scope) = 0;
    virtual std::vector<api::Lobby> lobbies() = 0;
    virtual api::Ticket refreshLobbies() = 0;
    virtual api::Ticket findLobby(const std::string& name) = 0;
    virtual bool foundLobby(api::Ticket ticket, api::Lobby* out) = 0;
    virtual api::Ticket switchLobby(const std::string& name) = 0;
    virtual api::Ticket createLobby(const std::string& name, bool isPublic, const std::string& region) = 0;
    virtual api::Ticket joinRace(uint32_t lobbyId) = 0;
    virtual void dismissRace(uint32_t) {}
    virtual api::Ticket sendChat(api::Scope scope, const std::string& text) = 0;
    virtual api::Result result(api::Ticket ticket) = 0;
    virtual std::string reason(api::Ticket) { return ""; }
    virtual void askRaces() {}
    virtual void setSolid(bool solid) = 0;
    virtual void setHideEvents(bool hide) = 0;
    virtual api::RaceLobby raceLobby() = 0;
    virtual std::vector<api::RaceNotice> raceNotices() = 0;
    virtual api::RaceResult raceResult() = 0;
    virtual int raceFee() = 0;
    virtual bool startRace(bool solo) = 0;
    virtual bool nextCar() = 0;
    virtual bool openRace() = 0;
    virtual bool nextWho() = 0;
    virtual bool leaveRace() = 0;
    virtual std::vector<api::World> worlds() { return {}; }
    virtual void askWorlds() {}
    virtual api::Result changeWorld(const std::string&) { return api::Result::NoConnection; }
    virtual api::WorldMove worldMove() { return api::WorldMove(); }
    virtual api::RacePanel racePanel() { return api::RacePanel(); }
    virtual bool nextPanelLobby() { return false; }
    virtual api::Ticket joinPanelLobby(uint32_t) { return 0; }
    virtual bool hostHere(bool) { return false; }
    virtual void panelShown(bool) {}
};

Net& realNet();

}}

#endif

#endif
