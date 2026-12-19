// Online menu: its texts in th0mk's fourteen languages, never the game's own entries.
#ifndef UG2_ONLINEMENU_TEXT_H_
#define UG2_ONLINEMENU_TEXT_H_

#ifdef NFSU_ONLINE

namespace ug2 { namespace onlinemenu {

enum Text
{
    TxOnline, TxJoinRace, TxAllRaces, TxJoinEvent, TxCircuit, TxSprint, TxStreetX, TxDrag, TxDrift, TxUrl,
    TxPlayerChat, TxLobbies, TxSettings, TxThisLobby, TxGlobal, TxTapToWrite, TxNextMessage, TxSending, TxNotSent,
    TxNoMessages, TxMessage, TxCurrentLobby, TxLoading, TxNoLobbies, TxTapAgain, TxFindLobby, TxCreateLobby,
    TxLobbyName, TxEnterName, TxNotFound, TxSearching, TxPublic, TxPrivate, TxPrivateNote, TxCreate,
    TxJoiningLobby, TxCreatingLobby, TxYouAreIn, TxLobbyFull, TxLobbyGone, TxNameTaken, TxBadName, TxTooMany,
    TxNotNow, TxNoConnection, TxCannotSwitch, TxOtherCars, TxGhost, TxSolid, TxShowChat, TxHideEvents, TxOn, TxOff, TxRaceGone,
    TxJoiningRace, TxHereShown, TxAll, TxEvent,
    TxStartOne, TxStart, TxStartFull, TxStartOneAsk, TxStartAsk, TxStartFullAsk,
    TxLeaveRace, TxLeaveAsk, TxNeedPlayer, TxAlone, TxSoloAsk, TxCarIs, TxRaceStarting, TxHostIs, TxTrackIs, TxStageIs, TxRewardIs, TxLapsAre, TxOpenChat, TxEnterEvent, TxNoRaces,
    TxNoteLeftAlone, TxNoteCalledOff, TxNoteHostAway, TxNoteHostGone, TxNoteFull, TxNoteOut,
    TxNoteNotTaken, TxNoteLeft, TxNoteNobody,
    TxNoteAway, TxNoteTooOld, TxNoteNotStarted, TxNoteOwnFirst, TxNoteNoCar, TxNoteReplaced, TxNoteNewHost, TxNoteYouHost, TxNotePower, TxNoteStage,
    TxNoteStageAny, TxNoteNoKind, TxNoteNotAllowed,
    TxWaiting, TxAwayTitle, TxAwayText,
    TxCounts, TxCountsNot, TxWhyWon, TxWhyLater, TxWhySponsor, TxWhyContract, TxWhyMoreWins, TxWhySuv, TxWhyStory, TxEven, TxOutpaced,
    TxHostRating, TxCarWeak, TxCarSwitched, TxCarAdjusted, TxWho, TxSimilar, TxEveryone, TxWhoStage, TxChooseCar, TxOpenRace, TxCancel,
    TxQuitCosts, TxLeaveFree, TxQuitNow,
    TxYouWon, TxPlace, TxUnfinished, TxCut, TxYouQuit, TxNotHeld, TxWinnerIs, TxOthersQuit, TxPrizeIs, TxFeePaid,
    TxCareerTook, TxCareerWaits, TxCareerRefused, TxOnlyWin, TxHeatIs, TxPointsAre, TxEngineIs,
    TxOffHost, TxOffOthers, TxOffLost, TxOffServer, TxOffNobody, TxMovedToJoin, TxNoteStarted, TxJoinedRace,
    TxChangeWorld, TxMainWorld, TxWorldN, TxWorldNoGhost, TxOwnWorld, TxWorldName, TxOwnWorldNote,
    TxWorldAfterRace, TxWorldAfterOutrun, TxWorldAfterLobby, TxGhostStaysOff, TxNoteFriends,
    TxPanelLobby, TxPanelStage, TxPanelLaps, TxPanelHeats, TxPanelGhost, TxPanelWalls, TxPanelAi, TxPanelTraffic, TxPanelPlayer,
    TxPanelHost, TxPanelBack, TxPanelOpenOne, TxPanelOpen, TxPanelSpeed, TxPanelJoin, TxPanelSwitch, TxPanelLobbyOf, TxPanelNew,
    TxPanelFriends, TxNoteLoaner, TxNoteNoLoaner, TxCount
};

struct Language
{
    const char* name;               // as language_name() has it
    const char* texts[TxCount];
};

const int LanguageCount = 14;
extern const Language Languages[LanguageCount];
// The row of a language's name in any case; English otherwise.
const Language& languageOf(const char* name);

}}

#endif

#endif
