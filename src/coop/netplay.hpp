#pragma once

#include "coop/netplay_peer.hpp" // coop-peerargs: PeerIx
#include "coop/game_ns.hpp"
#include "coop/player_no.hpp" // coop-whoami (A2): PlayerNum, MaybePlayer, LinkPlayer / OwnPlayer / LinkedAs

#include "platform/input.hpp"

#include <string>

namespace coop {
// coop-six (wave 0): the other end of the two-copy link (1 <-> 2): the pair link's own helper, kept with the transport. sixlint counts
// its callers: .link_peer in the transport, .twin in the twins that re-create the pair; any other caller is refused. New code loops
// over the players instead.
constexpr int OtherOf(int player) {
    return 3 - player;
}
} // namespace coop

// The co-op link (game.netplay 1 or 2): two copies of the game run the same co-op game in lockstep.
// Every tick each copy reads its own controller (player 1's copy controller 1, player 2's controller
// 2), sends it to the other over UDP and waits for the other's for the same tick, so both copies feed
// the game the same two pads and simulate both players alike. Inputs take effect the input delay
// (3 ticks to start, then following the round trip) after they are read. Every second the two compare a checksum of the game's state and log a
// warning, and show one, on the first tick they differ.
//
// Menus: the game's menus read controller port 1. Normally that is player 1's pad, and player 2's pad
// steers the partner. When player 2 presses Start on the floor while player 1 presses neither Start
// nor Triangle, player 2 takes the menu: port 1 reads player 2's pad, so the pause follows player 2,
// and the partner stands still until the game is back under control on the floor, when port 1 is
// player 1's again (at once if the pause never opened, or an event or chest started on that tick
// instead). Pad 2's Triangle is the partner's own item panel (coop_combat.cpp), which does not pause.
// Both copies decide this from the pads they agreed on, so the menu is the same in both.

// Exchanges this tick's inputs. pad_button_read calls it when the game reads its first pad.
void NetplayTick();

// coop-snapshot: the main loop's frame start, before the mode's frame (stage 1's round trip takes and puts back the
// state here, where no game frame is on the stack).
void NetplayFrameStart(PeerIx px);
// (the game's hook: a call's root, peer 0) coop-resyncspread: true while a resync's state goes over, the frame's mode loop not run
bool NetplayResyncHoldsFrame();
inline bool NetplayFrameStart() {
    NetplayFrameStart(PeerIx::Zero());
    return NetplayResyncHoldsFrame();
}

// Whether the link is up, and if so the pad the game's port (0) reads this tick. (coop-onepath S3: port k > 0 is player k + 1's lane,
// NetplayJoinerPad's: the old "port 1" readers until their slices move to it.)
bool NetplayPad(int port, InputPadState &out);

// coop: cameras
// The player this copy plays while the link is up (1-6), else 0. coop-whoami (A2, Jep 12-01): the recipes' entry (C ABI, unchanged);
// co-op code reads coop::LinkPlayer() (player_no.hpp: a MaybePlayer, no compare with a bare int). sixlint raw_who counts other reads.
int NetplayLocalPlayer();
// coop-soundpt (N players): whether this copy plays as one of the players (NetplayLocalPlayer() not 0: linked, or a host
// recording for a catch-up), whichever player that is.
bool NetplayHasPlayer();

// coop-xiaoback: whether the partner plays in lockstep now (the link up and no catch-up recording or replay). Unlike
// NetplayLocalPlayer, a host recording its solo play for a catch-up reads false: nobody has joined yet.
bool NetplayPartnerLinked();
// R1 step 6: no lockstep at this tick with the link up: a catch-up's S..J (its set empty on both copies), a star joiner's before its state
// set's schedule. A star join's replay is the group's lockstep (false here). The schedule's, alike on every copy at the tick.
bool NetplayNoLockstep();
bool NetplayAwaitsState(); // coop-nightreds: linked, the state this link starts from not in yet
// R1 step 6: twins' reads of the replay's own ticks (scan_in_catchup, swap_in_catchup, replay_menu_own): false without them.
bool NetplayTwinReplayTicks();

// coop-worlds: whether the link is up (a catch-up's replay and the lockstep alike), not merely configured.
bool NetplayLinkUp();
// coop-six wave 4 (4b, D2): the leader of player's group (its group's lowest player; 0 when unlinked or not in the session), from
// the host's group table; and whether this copy leads its own group (true unlinked: a copy alone leads itself).
int  NetplayGroupLeader(coop::MaybePlayer player);
bool NetplayLeadsGroup();
// coop-six wave 4 (4e): a split's stayer in a group of three or more copies: true when the group goes on linked without the leaver
// (two copies or more stay, the host among them), its lockstep's set losing the leaver from this tick on (every staying copy at the
// same tick, the host saying it too). False: the split goes apart as for two players.
bool NetplayStarLeaverOut(coop::MaybePlayer leaver);
bool NetplayStarHostLeaves(); // coop-six wave 4 (the host-less group, H1)
bool NetplayArriverRests(coop::PlayerNum player); // coop-onesender-open: in the lockstep, its own buttons not counting yet (every copy alike)
bool NetplayTestLaterAwaited(); // coop-v04-rowfaults (tests): N:later:paced, the host at the game's pace till its expected joiners said Hello
bool NetplayPairStar();       // onepath S7d: DC_NETPLAY_PAIR_STAR (default on, 0 off): a split never takes the link down
void NetplayPairLead(coop::PlayerNum member); // coop-zonegroups: the host apart: a player of the group his pair layer talks with
std::uint8_t NetplayZoneGroups(); // coop-zonegroups: the host: every player in a group without him
std::uint8_t NetplayGroupsPlaying(); // coop-groupleave: of those, who plays in one already (not one still on its way in)
std::uint8_t NetplayZoneGroupOf(coop::PlayerNum player); // ... the host: the one this player is in, 0 none
bool NetplayHostRelaysOnly(); // coop-six wave 4 (the host-less group, H1)
bool NetplayHostTakesGroupState(); // coop-pt4-replayapart: the host taking its host-less group's state (H5)
int  NetplayHostlessLeader(); // coop-six wave 4 (the host-less group): its lowest player, 0 none
coop::MaybePlayer NetplayHostlessLead(); // coop-v04-roster: the same, typed (nobody for none)
void NetplayMeet(coop::PlayerNum first, coop::PlayerNum arriver); // coop-zonegroups: the host: both apart from him in one place: one group
// coop-v04-meetproto: the host: the first's offer accepted by the arriver (an Accept it passed on), both apart from him: their relay opens (as soon
// as it can: NetplayMeet); an In (the arriver plays in the first's lockstep) or a Decline ends their meeting
void NetplayMeetAccepted(coop::PlayerNum first, coop::PlayerNum arriver);
void NetplayMeetEnded(coop::PlayerNum arriver, bool in);
void NetplayMeetOpenAccepted(); // (the host, each tick)
bool NetplayFirstPeerOf(std::uint8_t players); // peer 0's player (whom NetSocketSend reaches) is one of these (bit player - 1)
std::uint8_t NetplayMeeting();                                     // (the host) the players merging so now, not yet in one group (bit player - 1)
int  NetplayGroupResident();  // R3 S9b: the leader of this copy's group while player 1 is not in it (the schedule's), else 0
std::uint8_t NetplayHostlessCopies(); // coop-six4 (b2): the host-less group's players (bit player - 1), 0 none
bool NetplayGroupPastTwo();
bool NetplayStarReplaying(); // coop-six6 (C3): a star joiner replays the group's ticks from the host's state set     // coop-six6 (C3): this copy's lockstep holds a player past player 2, or it joined a running group
// coop-resyncmenu: the last mode end took a resync's state whose landing is a dungeon's floor menu (no floor to go on to), not yet
// split there (CoopWorldsEntrancePad: every player their own menu); Taken marks it done. Cleared at every mode end.
bool NetplayResyncAtMenu();
void NetplayResyncAtMenuTaken();
void NetplayResyncLandedOnFloor(); // coop-harnessfix: a debug start's resync went back onto the floor (no menu split owed)
void NetplayResyncEntranceMerge(bool merge); // coop-rc2: the link's merge at a dungeon's entrance (its resync keeps the menu shared)
// coop-joinload: this copy joined from its title and has loaded in from the host's game (apart, no link yet).
bool NetplayJoinLoaded();
bool NetplayStateLoadPending(); // coop-cavedoorfix: a state file still to be put back (the test hooks wait for it)

// coop-partnerlog: the player this copy linked as since its link first began, linked or apart; nobody before: coop::LinkedAs()
// (player_no.hpp; coop-whoami A2: the int entry is netplay's own, netplay_internal.hpp).

// coop-sendtarget: the profile name a player's lobby shows, by player number (1 up), "" none (draw only).
std::string NetplayPlayerName(coop::MaybePlayer player);
bool NetplaySeatPlayed(coop::PlayerNum player);         // coop-bagload2, player 1's copy: somebody has that seat in this game, with him, apart or on the way in
bool NetplayTestNamed(const std::string &name);         // (tests) the lockstep's table of names has that one
// coop-six5 U6 (Jep's A): a notice about player (a join, a leave, an area's) while it lasts, for that player's party row: its words and fade.
bool NetplayRowNotice(coop::MaybePlayer player, std::string *text, float *fade);
coop::MaybePlayer NetplayRowNoticePlayer(); // the player a notice is about now, nobody none
// coop-areanotice (the developer 11-18: "show the profile name instead of the player number ... like it does when a player joins the lobby"):
// the name every box, question and notice of ours shows for player n (1 up): its profile name (NetplayPlayerName), else "Player n"
// as the lobby says an unnamed seat. DC_NETPLAY_MUTATE=names_by_number (twin): "Player n" always, as before.
std::string NetplayShownName(coop::MaybePlayer player);

// The --input script's frame for this boot frame: frames since the first link with DC_NETPLAY_TEST_INPUT_FROM_LINK=1
// (0 before it), else the boot frame.
std::int64_t NetplayTestInputFrame(std::int64_t frame);
// The event a held --input script waits for (DC_TEST_INPUT_HOLD="F:event[,F:event...]"), marked by the game ("load": the
// title's load screen opened; "lobby": the lobby shown; "linked": the first link).
void         NetplayTestInputMark(const char *event);

// The menu presses' test clock (DC_COOP_MENUPRESS): ticks since the pair's free play began, -1 before.
std::int64_t NetplayTestPressClock();
void         NetplayTestGatePut(); // (coop-v04-apartback: the dungeon driver's put on a gate, for a press keyed to it)
int          NetplayTestEpoch(); // coop-resyncblack (tests)
// coop-keydoor (tests): the tick the last catch-up's lockstep began on, alike on both copies (-1 before one); and this copy's
// frame to path at the end of the next frame (as DC_COOP_MENUSHOTS writes its frames).
std::int64_t NetplayTestLockstepFrom();
std::int64_t NetplayTestSixFrom(); // (tests: the link tick all six copies first played in one lockstep, -1 not yet)
std::int64_t NetplayTestStateSetFrom(); // (tests: the tick every copy applied the host's word that DC_NETPLAY_TEST_JOIN_AFTER_SPLIT's join sent its state set, -1 none)
std::int64_t NetplayTestCopiesFrom(int n); // (tests, coop-jointick: the link tick the lockstep first held n copies, -1 not yet)
std::int64_t NetplayTestCopiesBack(int n); // (tests: the link tick the lockstep last grew to n copies, a rejoin's; -1 never)
void         NetplayTestShot(const char *path);
// coop-houseoutframe (tests): a frame to a file is due at the end of this frame (its draws are the frame's).
bool         NetplayTestShotPending();
// coop-localfix2 (test traces): the link's tick now.
std::int64_t NetplayLinkTick();
bool         NetplayJoiningAtMerge(); // R3 S9b: a catch-up joiner at J or J + 1 (apart until its worlds merge, its state the group's)
// coop-gatekey52 (tests): whether a state file (DC_STATE_LOAD_AT's fixture, a serve job's) has been put back on this copy.
bool         NetplayStateFileLoaded();
// coop-warmconvert (WS7 round 4): whether a state file was put back since this job began on a warm pair (its fixture), or at
// all on a copy with no job: a "loaded" test hook fires on the job's own load, not on the pair's first.
bool NetplayJobStateFileLoaded();
bool         NetplayStateFileApplying(); // coop-townstand: a state file (a fixture) is being put back now
// coop-gatekey52 (tests): and the link's first checksum compare after it is past (both copies' sums taken: an in-sync report
// can come for it, which a split on the load's own tick never leaves room for).
bool         NetplayStateFileChecked();
// coop-padswap test hook (DC_COOP_TEST_PAD_PROBE): arm the probe at her room event's start; its phase now (1 his stick
// alone, 2 hers, 3 a pause, 0 none).
void NetplayPadProbeArm();
int  NetplayPadProbePhase();
// coop-closetitem test hook (DC_COOP_TEST_MES_PRESSES): arm at a player 2 message that waits for a button; its phase.
void NetplayMesPressArm();
int  NetplayMesPressPhase();

// coop-fullmenu: the pad player (1 or 2) gave this tick, as the copies agreed on it; false while not linked.
bool NetplayPlayerPad(coop::MaybePlayer player, InputPadState &out);
// R3 S7b: player's routed pad this tick (1 the game's pad, 2-6 their lanes: coop-onepath S3); false while not linked.
bool NetplayRoutedPadOf(coop::MaybePlayer player, InputPadState &out);
// coop-i269: the same, also for a host alone recording for a catch-up (no link up, its own tick routes the pads as a link's does).
bool NetplayAgreedPad(coop::MaybePlayer player, InputPadState &out);
void NetplayTakeAnswerPress(coop::MaybePlayer player, std::uint16_t buttons); // coop-hookpads: an answer's buttons kept from the game till let go
// coop-six wave 2b: whether a test seat (DC_COOP_TEST_SEATS) plays player 3-6 in this link (linked, either copy); false otherwise.
int  NetplayPairPartner(); // coop-stayer36b (step 3): the player the pair layer steps as its partner (2 unless another links first)
std::uint8_t NetplayGone();               // coop-starleave: the players out by a members command (a leave, a drop, a quit), not back
void NetplayTestEventHold(bool held); // coop-parkedjoin (a test hook, DC_COOP_TEST_EVENT_HOLD_SAID)
void NetplayGoneTake(std::uint8_t gone); // coop-starleave: a star joiner's, with the town's state set
bool NetplayStarJoiner();    // B seat runs, G2: a joiner whose link's pair partner is another player (its way back the host's star take-back)
bool NetplayPairPartnerIn(); // coop-starleave: the pair partner's copy still in the lockstep's set (a leaver's body goes, as a seat's)
void NetplayPairPartnerTake(coop::MaybePlayer player); // coop-stayer36b (step 3): a star joiner: the host's word with its state set
bool NetplaySeatPlays(coop::MaybePlayer player);
// coop-askstay: player's copy plays in this copy's group at this tick, in the replay of the host taking its host-less group's state too
// (NetplayCopyPlays reads the host's own lone set there).
bool NetplayGroupPlays(coop::MaybePlayer player);
// coop-replaymenu: player has a copy of its own (no test seat) that plays in the game's step at this tick: what the step asks before it opens
// a player's menu, talk, Georama, chest or key picker. The group's set (NetplayGroupPlays), so the host replaying its group's ticks answers as
// the group's copies did.
bool NetplayCopySteps(coop::MaybePlayer player);
// coop-onepath S1: player (2-6) plays in this game here: its body stepped and drawn, its rings, voice, menus and revives, one rule for every
// joiner whichever link it came by (NetplaySeatPlays, and the pair partner while it is not gone). Game code asks this, never the pair partner.
bool NetplayJoinerPlays(coop::MaybePlayer player);
// coop-onepath S1/S3: player's (2-6) pad as the copies agreed on it this tick, for its own walk, camera, talk and doors: one entry for every
// joiner, its lane (its agreed pad, at rest under its own menu, presentation or scene). False with no link routing it (NetplayCouchPad).
bool NetplayJoinerPad(coop::MaybePlayer player, InputPadState &out);
// coop-onepath S3: the couch's input edge (one copy, no link): player p's own controller, the PC's controller p - 1.
InputPadState NetplayCouchPad(coop::MaybePlayer player);
bool NetplaySeatEnters(coop::MaybePlayer player); // coop-pairdesync: player's copy comes into the lockstep at this tick (the schedule's, every copy alike)
// coop-six6reds: this copy makes player's pad (its own player, or a test seat it plays: DC_COOP_TEST_SEATS), the pad the lockstep carries
bool NetplayCopyMakesPad(coop::MaybePlayer player);
// coop-six5 F0b: player p's steer row (its own copy's camera yaw as its stick was read), as the copies agreed on it; kInputNoSteer: none.
std::int32_t NetplayPlayerSteer(int player);
// coop-six5 (M5): player p (3-6) has a copy of its own in the lockstep (a star copy), not a test seat played by copy 1 or 2.
// This copy's own set: on the host taking its host-less group's state it is the host alone, so what every copy steps alike asks NetplayCopySteps.
bool         NetplayCopyPlays(coop::MaybePlayer player);
bool         NetplayOwnPadsCount(); // coop-menuyields: this copy plays in the lockstep at this tick and its own pads count there (past its landing)
// pt4-sendlist: player is in this game wherever it plays (this lockstep, or apart in a group of its own), alike on every copy; not gone.
bool         NetplayPlayerInGame(coop::MaybePlayer player);
bool         NetplayPlayerListed(coop::MaybePlayer player); // coop-gonetold: in the game for this player's lists: as above, or by player 1's word where he is elsewhere
bool         NetplayCountedOut(coop::PlayerNum player);     // player 1's copy: taken out of the game, by whichever wait or word, and not back
void         NetplayListTold(coop::MaybePlayer player, bool in); // another copy: player 1's list says that player is in the game, or gone from it
// coop-six5: player p reads one of the game's own pad ports (the PS2's two, R2), so its pad and steer come by port; the players past them
// by their number (NetplayPlayerPad, NetplayPlayerSteer).
bool         NetplayPlayerHasPort(coop::MaybePlayer player);
// coop-six: a test seat in the session (played, or coop-sendtarget's listed "N=Name[:full]" seat); its name; whether its bag starts full.
bool        NetplaySeatInSession(coop::MaybePlayer player);
const char *NetplaySeatName(coop::MaybePlayer player);
bool        NetplaySeatFull(coop::MaybePlayer player);
// coop-atlacross: whether player (1 or 2) pressed any of buttons this tick on the agreed pads (down now, up the tick
// before), whoever holds the menus; false unlinked.
bool NetplayPlayerPressed(coop::MaybePlayer player, std::uint16_t buttons);

// Whether the controller ports belong to the link: game.netplay is set and the link is up or not yet
// tried. read_pad (port/src/coop/netplay_pad.cpp) then reads both ports every tick, whatever this PC
// has plugged in.
bool NetplayOwnsPads();

// coop-p2absent: whether this copy is one of a link (game.netplay set: Online host or join, Linked),
// up or not. Player 2 is then only ever the link's, never a controller plugged into this PC.
bool NetplayConfigured();

// A joiner catching up to the host (game.netplay_catchup) with more of the host's pads held: its ticks run as fast as
// the game can, not waiting for the next display boundary.
bool NetplayCatchingUp();
// coop-firsttick: this copy holds the whole of the host's state set, its apply due at the next frame start.
bool NetplayStateSetDue();
// coop-redsA: ... all of it, its unpack on its own thread still under way.
bool NetplayStateSetUnpacking();
// A joiner replaying the host's pads, from the replay's tick 0 to the lockstep (waits for the next blob included).
bool NetplayReplaying();
bool NetplayCatchupBeforeTick0(); // swapfix2: a checkpoint's place, its recording's (or replay's) tick 0 not yet
bool NetplayCatchupTicks();       // swapfix2: this place's ticks are a catch-up recording's or its replay's (tick 0 to J, alike on both)
int  NetplayRecordedApart(); // coop-fishjoin2: the stepped tick by its recording's word: 1 apart, 0 alone, -1 none
coop::MaybePlayer NetplayWorldPlayer(); // coop-fishjoin2: the player whose world two copies step alike from a set's take to the merge, else none
bool NetplayQuestionHolds(bool own); // coop-questionhold: apart, a question holds the player whose ticks this copy steps (own: this copy's is up)
int  NetplayCatchupStarts();      // swapfix2: how many recordings or replays this copy started (each one's tick 0)
// R1 step 6: the star_replay_lockstep twin's read (any replay steps a player's own halves by the lockstep, as before coop-seed071); false
// without the twin.
bool NetplayTwinReplayLockstep();
// coop-mergeload (tests): the link tick of the catch-up's state set on this copy (the host's take, the joiner's apply), -1 none yet.
std::int64_t NetplayCatchupStateTick();
// coop-floorsnap: a catch-up join under way on this copy, host or joiner (from the link's start to the lockstep).
bool NetplayCatchUnderWay();
// mainred-wheel: the player whose state this copy takes in a catch-up under way (its replay carries that copy's play), nobody otherwise.
coop::MaybePlayer NetplayCatchSourceTaken();
bool NetplayArrivingNow(); // coop-stayer36: the arriver at a stayer's merge, from its link's start to its lockstep
bool NetplayCatchWaitsToWalk();
bool NetplayMenuPad(coop::MaybePlayer player, InputPadState &out); // coop-stage4 4c
// coop-menushut: no link up, this copy's own player's controller (its own local menu's pad alone; false for any other player or linked)
bool NetplayAloneMenuPad(coop::MaybePlayer player, InputPadState &out);
// Issue #333 (Jep, 12-31): player's own controller where this copy is that player's and plays on alone: its link down, or up while it waits to land
// (CatchJoinTick's walk_wait). False in the lockstep and in a recording's or replay's ticks, whose pads are theirs.
bool NetplayAloneEventPad(coop::MaybePlayer player, InputPadState &out);
bool NetplayCameraPad(int port, InputPadState &out); // coop-wave3 part 2: a camera's own controller (netplay.cpp)
// coop-mousecam: the mouse's share of the own camera of port this tick, in stick units of a reader turning rate radians a tick
bool NetplayCameraMouse(int port, float rate, float &x, float &y, bool take_x = true, bool take_y = true);
std::int32_t NetplaySteer(int port); // coop-wave3: the steer row the step reads on a port this tick (kInputNoSteer: none; k > 0: player k + 1's lane)
int  NetplayGamePadPlayer(); // coop-scriptmenus: whose agreed pad is the game's (port 0) this tick
int  NetplayCameraPortPlayer(int port); // coop-foldlink: whose camera a camera port (0, 1) is on this copy (the game pad's player; port 1 the copy's own)
// coop-settings: the per-player options as the step reads them (the game pad's player's, every copy alike while linked together)
bool CoopQuickSelectOn();
bool CoopSwapKeepsLockOn();
bool CoopQteAlwaysWin();
int  CoopOptionPlayer(); // whose they are this tick
bool CoopQuickSelectOnFor(coop::MaybePlayer player);   // coop-p2controls: that player's own (their ring's), every copy alike while linked together
bool CoopSwapKeepsLockOnFor(coop::MaybePlayer player); // coop-p2controls
bool CoopCharaQuickSelectOn();           // coop-dpadwheel: game.chara_quick_select of the stepped player (DunMoveChara)
bool CoopCharaQuickSelectOnFor(coop::MaybePlayer player); // coop-dpadwheel: that player's own (their co-op ring's D-pad Down)
bool CoopMessagesFastFor(coop::MaybePlayer player);       // coop-wave2: game.message_speed of that player's own talks (their row while linked together)
bool CoopSharedMessagesFast(bool own);      // coop-wave2: game.message_speed of the shared windows (player 1's while linked together)
void NetplayProfileNameTick(PeerIx px, std::int64_t tick); // (coop-six5 U6: this copy's own profile name sent when every copy's table lacks it)
void NetplayOwnOptionsTick(PeerIx px, std::int64_t tick); // (netplay.cpp's link tick: this copy's own row sent when the table's differs)
// coop-catchupdrop: a catch-up's pieces under way now (the sender's blob not yet all held, or the taker's last piece within
// kCatchMovingMs); false while it waits on the other copy (a page request, a landing). The partner log goes then.
bool NetplayCatchMoving();
// coop-floorsnap: this copy is a joiner that has put the host's snapshot in and replays from its tick (until the lockstep).
bool NetplaySnapshotApplied();
bool NetplaySnapshotAwaited(); // (a snapshot joiner on the checkpoint, its state set not taken yet)
// coop-floorsnap: whether a join by snapshot is possible on this copy (a fixed-layout build, its arenas pinned: see
// SnapshotLayoutPinned). Off it, the worlds module merges on no floor and a join catches up as before.
bool NetplaySnapshotAvailable();
// coop-worlds: while this copy listens, the other copy's link traffic came in the last 2 s under the session its Hellos give:
// it has started a link (the merge's) and waits on this copy, whatever its last presence said.
bool NetplayPeerLinking();
void NetplayHelloSaysStayer(); // coop-stayerhello: a Hello goes now if the last one gave another stayer bit than this copy has
void NetplayHelloNow();        // coop-areacard: a Hello goes on the next listening pass (the merge's ready word changed)
std::uint32_t NetplayPeerHelloSession(); // coop-linkrace: the other copy's Hello's session (test hooks)
// coop-session: the other copy's last Hello says it has never linked (a copy started anew, joining from its title).
bool NetplayPeerFirstLink();
// coop-silentrejoin: a joiner apart from a silent host, the host heard again under the session it went apart from: he never closed that
// link (he held this copy, then took it out of his lockstep as apart), so he has no play apart to merge: it joins back from his state.
bool NetplayHostHeldThroughSilence();
// coop-p2skin: player 2's copy, linked but before the host's first state (a join from the title, Local's included), steps
// its own game to the resync, Toan and all, then flashes black for the resync's load (Jep, 2026-10-24: "P2 still shows up
// as Toan before P1 loads in", "the game flashes black and catches up"). Its window holds the frame it came from until the
// host's state has been taken and the copy has left for the host's place (the tick after). GameRenderTick asks once a
// tick.
bool NetplayHoldsJoinFrame();

// Desync recovery: when the checksums part, the host (player 1) picks a tick two seconds on; there it
// sends its random generator, SaveData (the party status among it) and where it is, the joiner waits
// for all of it, and both copies take it and leave for the host's dungeon, at its entrance, or town,
// where both start alike. The HUD then shows "Resynced at tick N". Whether a resync has just been
// taken, and if so the map both copies now leave for (NextMapNo's numbering); the game's main loop
// asks after each tick's pads and leaves its mode (port/src/gameloop.cpp).
bool NetplayTakeRestart(int &next_map);

// coop-resyncspread: a resync's state still going over: this copy's mode does not step this frame (asked once at the frame's start,
// NetplayFrameStart's answer); the held frame's end draws the area card (NetplayResyncHeldFrameEnd, from SplitFrameEnd); the frame after
// the last held one keeps it on the window (NetplayResyncKeepsFrame, NetplayHoldsJoinFrame's); the resync's load's first frame ends it.
bool NetplayResyncHoldsFrame();
void NetplayResyncHeldFrameEnd();
bool NetplayResyncKeepsFrame();
void NetplayResyncLoadDone();

// coop-mergetime: milliseconds since this copy last held a resync's state, -1 before any (the area card's log line,
// port/src/nowload.cpp).
long long NetplayResyncAgeMs();

// After a mode's loop has ended (port/src/gameloop.cpp): a resync's state is taken then, before the
// next mode starts.
void NetplayModeEnded(PeerIx px);
inline void NetplayModeEnded() { NetplayModeEnded(PeerIx::Zero()); } // (the game's hook: a call's root, peer 0)

// coop-snapshot (the floor-start checkpoint): a dungeon floor started on this copy,
// the party on it under control (the gate's or the entrance's script's "go dungeon", port/src/dun/movechara.cpp). A host
// recording alone takes its checkpoint there, so a joiner lands on that floor and replays from its start, not from the
// dungeon's entrance; a copy that took such a checkpoint starts its catch-up there.
void NetplayFloorStarted(PeerIx px);
inline void NetplayFloorStarted() { NetplayFloorStarted(PeerIx::Zero()); } // (the game's hook: a call's root, peer 0)
// coop-floorsnap: a dungeon floor about to be built on this copy (the script's _SET_RANDOM_MAP, before the build): a
// joiner catching up to that floor's start builds it from the host's random state, and every copy notes the state it
// built from, for its floor checkpoint.
void NetplayFloorBuilding();
// coop-localfix: the next frame drawn goes to path (tests).
void NetplayTestShotTo(const char *path);
// coop-framecap: writes a test frame under this copy's cap (DC_COOP_TEST_SHOT_MAX / _MAX_MB); false past it or on error.
// coop-shotthread: same_as, a frame already written with these very pixels: a hard link to it (a copy where links fail).
bool NetplayTestWritePng(const char *path, const std::uint8_t *rgba, std::uint32_t width, std::uint32_t height, const char *same_as = nullptr);
// coop-herexit2: DC_COOP_TEST_SHOT_SERIES_MARK's frames count from here on (tests).
void NetplayTestSeriesMark();
// coop-localfix: the random state this copy's floor was built from (its presence carries it while apart).
std::uint32_t NetplayFloorBuildRand();
// coop-matajoin: while this copy loads a recording's checkpoint to replay its ticks from 0 (a catch-up's taker, between leaving for it
// and its tick 0): how the recording's town arrival stood at its tick 0 (0 ran, 1 held as a joiner, 2 as the starter); -1 for any other load.
int NetplayCheckpointArrivalHeld();
// coop-floorrand: player 1's session of the last link that came up (the same word on both copies of it); false before any link.
bool NetplayLinkFloorSeed(std::uint32_t *seed);
// coop-localfix: the dungeon and floor (0 up) this copy built and is on (its scene included); false elsewhere.
bool NetplayFloorBuilt(int *map, int *floor);
// coop-cutscenejoin: how many floors this copy has built (a count, to tell a build after some moment from an older one).
int NetplayFloorBuilds();
// The floor (0 up) the entrance's window goes straight onto, once, after this copy took a floor-start checkpoint
// (GameTakeJumpFloor, port/src/gameloop.cpp); -1 otherwise.
int NetplayTakeRestartFloor();
// coop-debugsolo: the restart NetplayTakeRestart took last was this copy's own way (NetplayGoToFloor/NetplayGoToTown: a gate to
// the floor menu, a floor menu's way back), not a resync's: debug start's way back to the host's floor is a resync's alone.
bool NetplayRestartWasOwn();
// coop-membersst: this copy's mode is set to end (a gate's way to the floor menu, a floor menu's way back, a resync's restart, the
// ending): NetplayTakeRestart takes it at the mode's end. Till then the game's player is the one the mode had.
bool NetplayRestartDue();

// coop-housemerge: a building's interior set up on this copy (EditInInit's end, CoopWorldsInteriorStarted). The host alone
// inside (it went in apart) takes its checkpoint there, so a join or a merge inside catches up from the building's
// start; a joiner catching up to such a checkpoint takes the host's state again there and starts its replay.
void NetplayInteriorStarted();
// coop-housemerge: a joiner catching up to a building's checkpoint, on its first town walk after the checkpoint's town
// loaded: true (once) with the door the host went in by, GotoInterior's arguments and the jump id its door set, for the
// town's walk to go in by it (CoopWorldsReenterBuilding).
// coop-housemerge: the link up by a catch-up join (its lockstep begun): no load follows it on either copy.
bool NetplayLinkedByCatchup();
// coop-catchuprace: the host, linked, its catch-up's last blob made (it names J) or the lockstep from it begun: a change of
// player 2's that reaches it now rides no blob to her replay, so it goes into the lockstep as a command (both copies, one tick).
bool NetplayCatchLastBlobGone();
// coop-steamsplit: this copy plays with catch-up (game.netplay_catchup or DC_NETPLAY_CATCHUP), whoever sends.
bool NetplayCatchupSetting();
// coop-localfix: and the join went by the host's snapshot (the joiner landed where it stood, with no load of its own).
// R1 (Jep 11-27): these three read the schedule's set at this tick (how it came: netplay_members.cpp MembersHowAt), alike on every copy.
bool NetplayLinkedBySnapshot();
bool NetplayTookState(); // coop-mainred4b: this copy linked by another's state
bool NetplaySetByCatchup(); // the set at this tick came by a catch-up: a pair's J, or a join that brought this copy's player in
bool NetplaySetByMyJoin();  // the set at this tick came by a join's command that brought this copy's player in (a star join)
bool NetplayJoinsRunningSet(); // the set at this tick is a running lockstep without this copy's player (a star joiner's replay, its merge)
int  NetplayAlikeSource();     // a pair's catch-up's window both copies step alike: the player whose state they step, else 0
void NetplayOwnOptionsApart(); // coop-fishjoin: this copy's own options into its row while its world is apart (a state set taken then has them)
bool NetplayStepsAlike();      // that window, or the lockstep from a catch-up's J (the worlds still apart till its merge)
// coop-drawtwice (tests): the lockstep checksum now (its parts on stderr with DC_SNAPSHOT_TRIP_PARTS), for the draw-twice self-test.
std::uint32_t NetplayTestChecksum();

// coop-localfix2: a merge's link going by player 2's state (she stayed in the town, player 1 arrives), from its first tick to
// the lockstep, on both copies alike: she plays as the partner from her place checkpoint on.
bool NetplayStayerMerge();

// coop-soakf7: this link's merge is in a floor's opening scene, by the host's word: the floor has started on no copy.
bool NetplayMergeInFloorScene();

// coop-quitgone: player p (2-6) said they are gone (their Quit Game, the command every copy applies on one tick, or their Leave closing this
// copy's link) and has not linked again: no drop.
bool NetplayPlayerQuit(coop::MaybePlayer player);
// coop-quitgone: player (2-6) is gone for real (said so, or this copy's link went down not by a split): no presence latch keeps their body.
bool NetplayLinkGone(coop::MaybePlayer player);

// coop-ws5left (t-p2-houseout-view's merge-frame waits): running totals of where this copy's time went, in ms (the netplay
// tick, its wait for the other's pads, the state set's take, the catch-up host's tick, the sends). coop-town says a long
// frame wait's share of each beside its stamp; the rest is the game's own frame.
struct NetplayCostTotals {
    double tick_ms = 0.0, wait_ms = 0.0, take_ms = 0.0, catch_ms = 0.0, send_ms = 0.0;
};
NetplayCostTotals NetplayCosts();
std::string NetplayTickPartsSay(); // coop-small1b: the netplay tick's dearest parts and the log writes since the last call
void NetplayTickPart(const char *name); // coop-apartfps: a part of the netplay tick from here (a string literal)
std::string NetplayTickPartsWindow(long long ticks); // coop-apartfps: the netplay tick's parts a tick over a tick-stats window

// coop-localfix2 (Jep, 2026-10-26: "the catch up time is entirely hidden by the zone transition"): this copy arrived in a
// town where the other stayed and is to take her state: its window holds black (its door's fade) until it has caught up.
// DC_NETPLAY_MUTATE=arrival_shown (twin): its own town and then its last list, as before.
bool NetplayArrivalHold(PeerIx px);
inline bool NetplayArrivalHold() { return NetplayArrivalHold(PeerIx::Zero()); } // (the game's hook: a call's root, peer 0)
// coop-pt1111h: whether the last presented frame was in an arrival's black (NetplayArrivalHold's answer then; no side effects).
bool NetplayArrivalBlack();
bool NetplayCatchupBuildingDoor(char *name, int name_size, int *entrance, int *jump, int *start_event);

// What the HUD shows of the link: empty when off, else a short status; desync is set once the copies
// have differed.
const char *NetplayStatus(bool &desync);


// Player 2's Join on the title's main menu, when the online launchers ask for it (DC_NETPLAY_JOIN_MENU=1 on
// player 2's copy): the game boots to its menu as usual, the menu shows "press SELECT to join", and the link
// starts only once it is picked, listening for the host without stopping the menu; when the host answers, its
// state brings this copy to the host's place. TitleLoop passes whether Select was pressed on its menu; true
// while a join is under way (the menu then holds off its attract movie). TitleDraw draws the line.
bool NetplayTitleJoin(bool pressed);
// One client (game.netplay 3): whether the main menu's address entry is open (or the buttons that closed it are
// still held), so the title menu leaves the pad alone.
bool NetplayTitleEntryOpen();
// This copy's ROLE in the link: 1 the host, 2 a joiner (one client: 1 until Join is picked), 0 unlinked. Every joiner says 2 (players
// 3-6 too): not a player number. coop-foldself (v0.3 same rules): read a player number by NetplayOwnPlayer, the role by NetplayHosts /
// NetplayJoins / NetplayConfigured (sixlint's role_read counts the raw reads left).
// coop-linkrole (A1, Jep 11-30): the role is its own type, int-sized (no layout moves): it compares only with a LinkRole, so "role == 2"
// read as player 2 does not compile. LinkRoleWire gives the number a word or a test switch carries (1 host, 2 joiner, 0 none).
enum class LinkRole : int { None = 0, Host = 1, Joiner = 2 };
static_assert(sizeof(LinkRole) == sizeof(int), "LinkRole stays int-sized");
constexpr int LinkRoleWire(LinkRole role) {
    return static_cast<int>(role);
}
// sixlint: its declaration (role_read names its callers)
LinkRole NetplayRole();
// coop-foldself: this copy's own player number, 1-6, linked or apart (the session's player: the link's local player reads 0 while
// the link is down), nobody with no netplay: coop::OwnPlayer() (player_no.hpp; coop-whoami A2: the int entry is netplay's own).
bool NetplayHosts(); // this copy is the host (role 1)
bool NetplayJoins(); // this copy is a joiner (role 2: any player 2-6's copy)

// One client (DC_NETPLAY=3, the LAN pack): SDL reads Xbox pads over raw HID (its HIDAPI and RawInput drivers), not XInput,
// before SDL starts. With Steam Input on, Steam leaves a game it did not start nothing on XInput once the game runs as
// Spacewar; raw HID still reads the pad (Jep's 2026-10-21 test). The launcher sets the same; its variables win.
// From dc::app::Run, every entry (main_entry false); main's own call (true) sets them only in the twin (pad_hints_main_only).
void NetplayPadHints(bool main_entry);
// coop-cand58: netplay's own threads stopped and joined before the game's teardown (main, as RunGame returns; once).
void NetplayStopThreads();
// coop-cand58 (tests, DC_NETPLAY_TEST_EXIT_HOLD_MS): says how many sends netplay's threads made after the stop.
void NetplayExitSaySends();
// coop-v04-answered (netplay_ctl.cpp): a control word of the worlds layer to the link's own peer, on its answered channel; and the
// channel's words still out answered, or wait_ms (a quit's or an exit's): true when all are.
void NetplayCtlSendRoot(const void *word, std::size_t size);
bool NetplayCtlFlush(int wait_ms);
// A word's place on its channel (its outbox and seq), for the worlds layer's progress queue: sent to player's copy by the way its worlds words go
// (root: the link's own peer, NetSocketSend's), its state (0 out, 1 answered, 2 its outbox gone: say it again), and withdrawn when no longer meant.
struct NetplayCtlTicket {
    std::uint32_t epoch = 0, seq = 0;
};
NetplayCtlTicket NetplayCtlSendToPlayer(coop::MaybePlayer player, bool root, const void *word, std::size_t size, bool lose_first);
int              NetplayCtlState(NetplayCtlTicket ticket);
// coop-lostwords: a lobby join whose seat the host's table has not named yet (its player a guess): its words on the channel wait for it.
// NetplayTestLobbyLate: the hook DC_NETPLAY_TEST_UNSEATED_WORD: a seat's window keeps out of the lobby a moment past its first word.
bool             NetplayCtlUnseated();
// coop-newcopy: this run of the game, one number (never 0): a friend whose game stopped and who comes back to their seat is another copy (CopyAt)
std::uint32_t    NetplayCopyStamp();
void             NetplayCopyRenewed(); // (its session is over, its words are counted from 1 again: EndSessionHere)
bool             NetplayTestLobbyLate();
void             NetplayCtlWithdraw(NetplayCtlTicket ticket);
void NetplayDrawTitleJoin();
// coop-p2boot part 2: the host under its first place's card: hears its windows, sends a window its checkpoint (never a link).
void NetplayUnderCard();
// coop-p2boot: the lobby's handed window before its first link: its title held black, the join's line alone on it.
bool NetplayHandedTitleHeld();
// coop-natsplit: why the last join from the title was given up, for 30 s after ("" otherwise): the menu's hint line shows it.
const char *NetplayTitleNote();
// coop-refusedpane: why the host refused this seat's window ("Can't join: ..."), "" it did not.
const char *NetplaySeatRefused();
// Where the title's notice lines go (screen rows of the 640 x 480 2D layer): line 0 and the line under it, below the
// trademark lines (they end at kTitleTrademarkBottom); title_mpmenu's submenu hint takes the same places.
constexpr int kTitleTrademarkBottom = 436;
float         NetplayTitleNoticeY(int which);
// Whether a dark band goes under them: only where they sit over the copyright line (the old place).
bool          NetplayTitleNoticeBand();

// coop-worlds: the copies go apart (coop_worlds.hpp): the Leave goes out, then the link closes as a drop
// does ("netplay: link down at tick T: went apart (why)"), each copy playing on alone. mover: the player who left (its
// notice names them on both screens; 0 when no one did).
void NetplayGoApart(const char *why, int mover = 0, bool catch_up = false);
// coop-catchupone (v0.4 item 4): the lockstep's leader found this copy's sum apart from the group's: it goes apart where it stands and comes back by a
// catch-up (a star join), the others playing on. True once, at the worlds' tick that takes it.
bool NetplayCatchUpApartTake();
void NetplayCatchUpApart(const char *why); // (its next link under the same session taken)

// coop-apartsync: the other copy said it was quitting (its Leave), since the link last began: a link that went down without
// it is a drop (the network, or the other copy stopped answering), not a player leaving.
bool NetplayPeerQuit();
// coop-walkinred: so, and the session goes on here: its game closed, not the host's Quit Game or ending (those take this copy to its
// title or its own ending save screen).
bool NetplayPeerClosed();
// coop-hostquit (coop_worlds.cpp): apart, another copy's leaving heard (ended: the host's Quit Game, the session over for every
// player: this copy goes to the title as a linked copy does on its quit's tick); or that player gone (its own quit, its game
// closed, or no answer to the check-in and its connection closed): "<name> has left" and this copy plays on alone, as a dropped
// link does (Close). Linked, a leaving's word on the worlds channel is taken as its Leave (NetplayPeerLeftWord).
// coop-apartending: ended is the leaving's word (CoopWorldsSayLeft): 2 the host's ending, this copy to its own ending save screen.
void NetplayPeerQuitApart(PeerIx px, coop::MaybePlayer player, int ended, const char *why);
void NetplayPeerGoneApart(PeerIx px, coop::MaybePlayer player, const char *why);
void NetplayPeerLeftWord(PeerIx px, coop::MaybePlayer player, int ended);
// coop-missedstop: the host linked, px's player, alone elsewhere, said it leaves (quit_game: its Quit Game, else its game closed): taken out of the game. False: not one.
bool NetplayQuitElsewhere(PeerIx px, bool quit_game);

// coop-quittitle (Jep's rule, 2026-11-10): Quit Game from the in-game menu. Whether this copy is in a netplay session (a link
// started: hosting, joining, linked, apart or dropped), where the quit goes as a command (kCmdQuit, netplay_cmd.hpp) instead
// of upstream's own title return; false for single player.
bool NetplaySessionOpen();
char NetplayTestTurn(); // coop-joinagain (tests): 'h' this copy hosts the next game, 'j' it joins; 0 the hooks as ever
// The game's main loop, at each frame's end: true once when this copy's session ended by a quit (the host's: every copy on
// the same link tick; another player's: that player's copy alone). The Leave is said, the link closed and the session reset
// to a booted copy's (it may host or join again), and the caller goes to the title (ReturnToTitle).
bool NetplayTakeQuitToTitle(PeerIx px);
inline bool NetplayTakeQuitToTitle() { return NetplayTakeQuitToTitle(PeerIx::Zero()); } // (the game's hook: a call's root, peer 0)
// coop-savelocal (Jep 11-20, rule 3): retail's ending save screen opens on this copy (gameloop.cpp, NextMapNo 1000): a session ends
// there (a seat window on the host's PC closes; the host and each online player save on their own screens). netplay.cpp.
void NetplayEndingReached(PeerIx px);
inline void NetplayEndingReached() { NetplayEndingReached(PeerIx::Zero()); } // (the game's hook: a call's root, peer 0)

// coop-worlds: the host applied player 2's progress from apart (5 ints: what, a, b, c, d) while it records for a catch-up:
// the recording keeps it at this tick, so a joiner's replay applies it on the same tick (CoopWorldsApplyProgress).
// (tick: the recorded tick, for a change made in the game's step, which reads the link tick already counted on: its step's is one less;
// -1 the link tick now)
bool NetplayCatchupDelta(const std::int32_t delta[5], std::int64_t tick = -1); // (swapfix2: true when this copy recorded it)

// The join or leave notice at the top left, if one is showing (draw only; the town's and the floor's HUD call it).
void NetplayDrawNotice();

// The title menu's Multi-player row (title/title_mpmenu.hpp), with one client (DC_NETPLAY=3, the LAN pack) before a
// game is hosted: whether it shows; Join > IP or Steam opens what SELECT opens (the address entry, or with Steam the
// friend search; NetplayTitleEntryOpen while it is up); Host > IP (1) or Steam (2) is how starting or loading a game
// then hosts (IP only: no Steam lobby; 0 as before: both). The line under the menu says which.
bool NetplayTitleMenuShown();
void NetplayTitleOpenJoin(bool steam);
void NetplayTitleHost(int via);
// coop-upnp: Host > UPnP is NetplayTitleHost(6) (IP, the router asked to forward the port: netplay_upnp.hpp); Join > IP's
// entry takes "address:port" too (the port the host's router forwarded, when not the usual one).

// Multi-player > Host or Join > NAT > Code (role 1 or 2; 0 forgets it): online for the session, the code entry open
// (NetplayTitleEntryOpen); hosting, player 1's socket opens now and STUN gives the code to send. A friend's code taken
// (NetplayTitleNatReady), the host punches towards it until the link is up; a joiner's taken code is its Join.
void NetplayTitleNat(int role);
bool NetplayTitleNatReady();
// Multi-player > Host or Join > NAT > Steam: Steam trades the two codes (the lobby), play goes direct.
void NetplayTitleNatSteam(int role);
// coop-lobby: the host's lobby (coop_lobby.hpp) listens for guests: player 1's socket, STUN for the outside address and the
// code, UPnP for the port. The code once STUN (or UPnP) has answered, "" before; the port the lobby listens on; whether this
// host asks the router by UPnP (game.netplay_upnp, DC_NETPLAY_UPNP).
void        NetplayLobbyListen(bool outside = true);
// The controller that walked the title menu (this copy's player 1), for the lobby's Start on another controller.
int         NetplayActivePad();
// coop-rumble: the controller this copy's player plays (OwnPad), as this copy numbers it; -1 none (not linked, or not
// claimed yet).
int         NetplayOwnPad();
// coop-lobbyleave: a guest lobby's own controller this frame (the copy's player 2 pad, as its join reads it), for its seat.
InputPadState NetplayLobbyOwnPad();
// coop-pt4joinflow (tests): a guest lobby card's scripted pad-* presses this frame (DC_LOBBY_TEST_PRESS), 0 otherwise; read by OwnInput.
std::uint16_t CoopLobbyTestGuestDown();
// coop-optionspad: the controller this copy's own screens read (Options, the menu pointer): its player's own, with this window's keys.
InputPadState NetplayScreenPad();
// coop-padart: that controller's number (its button art follows it): the player's own, a lone player's last pressed; -1 none yet.
int           NetplayScreenPadIndex();
// The host's lobby keeps this copy on one controller (pad, from its open), not the one client's controller last pressed,
// which another local seat's controller took in the lobby (LAN pack 7, 2026-11-01); -1 (the lobby closed back to the menu)
// hands it back. A started game keeps it.
void        NetplayLobbyPinPad(int pad);
// The lobby started a window (a second copy) for a player on this PC: this copy keeps host_pad as its own from now on.
void        NetplayLobbyStartedWindow(int host_pad);
// coop-ingamelobby stage 4: the hand-offs queued now (NetplayLobbyHandOff/Split) started at once, mid-game; false (why said) when
// this copy cannot take a player now (not hosting, a player in already, not listening).
bool        NetplayLobbyHandOffsNow(char *why, unsigned long why_size);
bool        NetplayPlayerTaken(coop::MaybePlayer player); // coop-six wave 4 (4f, item 6): player p plays, is due to, or is joining (the host's link)
bool        NetplayLoneTakesSeat(int slot); // coop-seattwo: a friend from the title can have this seat now, player 1 apart from everyone
bool        NetplayLinkTakesJoiner(coop::MaybePlayer player); // coop-p3join: a new joiner can be player p now (the one rule the lobby's seats read)
std::uint8_t NetplayApartFromHost();   // coop-six wave 4 (4g, W4): the host: the joiners playing apart from its copy (bit player - 1)
bool        NetplayStarLockstep();    // coop-six wave 4 (4g): the lockstep holds a copy past player 2 now
int         NetplayDatagramPlayer(PeerIx px);  // coop-six wave 4 (4g): the player whose datagram is being read (by the link, not its worlds role)
int         NetplaySeatPeer(coop::PlayerNum player); // coop-sixregroup: the host: the peer its lobby reaches that player at
int         NetplayWorldsPeer();      // R3 S9a: the worlds' pair layer's other end by its player (peer 0's: a host's pair partner, a joiner's host)
bool        NetplayDatagramPairWay(PeerIx px); // class1fix: the datagram being read came by the pair layer's way (the link's own peer, peer 0)
bool        NetplaySendToPlayer(coop::MaybePlayer player, const void *data, std::size_t size); // coop-six wave 4 (4g): the host: to player p's copy
bool        NetplayPlayerInCopies(coop::MaybePlayer player); // coop-six wave 4 (S2): player p's copy plays in this copy's lockstep at its tick (every copy alike)
bool        NetplayInCopySet(coop::MaybePlayer player); // coop-v03-holdfix: player p in the copy set by its schedule at this tick (every copy alike, no test switch)
// The lobby's start hands a Multi screen seat on this PC to its own window (Jep, 2026-11-01): once this copy hosts, a copy
// starts for that seat, joining as identity on controller pad alone; this copy keeps host_pad.
void        NetplayLobbyHandOff(int seat, int host_pad, int pad, std::uint64_t identity);
// coop-splitscreen: a Split screen seat: its copy starts as view `view` of split session `session` (no window of its own).
// coop-splitscreen (a test's hang): this copy's keepalive says nothing for ms from now, as a copy frozen whole.
void        NetplayTestFreezeKeepalive(int ms);
void        NetplayLobbyHandOffSplit(int seat, int host_pad, int pad, std::uint64_t identity, const char *session, int view);
unsigned long NetplayLobbyGuestOpenWindowPc(int pad, std::uint64_t identity, char *why, unsigned long why_size); // coop-v03pt2-g13e
const char *NetplayLobbyCode();
int         NetplayLobbyPort();
bool        NetplayLobbyUpnpWanted();
// coop-lobby: a join picked and waiting for its host (a lobby's guest until the game starts); the join given up from the
// lobby (Leave, the host closed it or went silent), with a note for the title's line or nullptr.
// coop-lobby: the host's Friend's code taken (false: it does not decode), and the address its punch goes to ("" none).
bool        NetplayLobbyFriendCode(const char *code);
const char *NetplayLobbyFriend();
// coop-lobby: this copy's lobby identity (game.netplay_player_id, made once), carried in its Hello and the lobby's messages.
std::uint64_t NetplayPlayerId();
// coop-lobby: the host's Select in the lobby, Steam's friends' lobby on or off (true: it is open); each lobby frame while it
// listens, the code and the seat table (opaque bytes) on it.
bool        NetplayLobbySteam(bool on);
// The lobby's start with Steam listening: Steam kept for the game as NAT > Steam's host (its lobby reopened by the game).
void        NetplayLobbySteamToGame();
void        NetplayLobbySteamTick(const void *seats, int size);
// coop-lobbystatus: this host's Steam invites as they are now, for the lobby's words (the lobby's own flags end at its start, the
// game carries Steam on): 0 off, 1 asked but Steam not up (yet), 2 on (Steam up, this copy hosts by NAT > Steam), 3 paused (a
// friend linked directly: Steam closed till the link drops, then it opens again by itself).
int         NetplaySteamInvites();
// coop-sixseats (six-players.md section 8, step 3; Jep 11-21: the third seat stays shut for players until wave 7): how many players the
// link takes: 2, or under the test switch DC_NETPLAY_TEST_PLAYERS=N (the star's) up to N (6 at most). The lobby's seats, the late
// join's and Steam's host lobby all read it.
int         NetplayLinkPlayers();
// coop-sixseats (Y1): a joiner's copy told its seat by the host's lobby takes that seat's player number (seat 3: player 3) for its link,
// before its lockstep begins (its peer 0 stays the host). Nothing once linked or for the host's own copy.
void        NetplayLobbyJoinAsPlayer(coop::MaybePlayer player);
// coop-sixseats (step 4): a joining PC's local seats' copies started now, each joining this copy's host (NetplayLobbyHandOff* first).
bool        NetplayLobbyGuestHandOffsNow(char *why, unsigned long why_size);
// The address a seat's copy started by this copy joins: this copy's host when it is a joiner, else 127.0.0.1 (this PC hosts).
const char *NetplayLocalJoinAddress();
// coop-lobbystatus (Jep 11-21): the lobby's Steam invites stop (screen closed, every seat taken, turned off): Steam's lobby closed and
// the helper told to quit. A friend whose code already came over Steam is still punched towards (NAT > Code's way: Steam's only
// job, swapping the codes, is done), so a handshake under way finishes without Steam.
void        NetplaySteamInvitesStop(const char *why);
// coop-lobby: the address entry's Square asked for JOIN > STEAM's friend list (taken once; the title menu opens it).
bool        NetplayTitleTakeSteamList();
bool        NetplayLobbyJoining();
bool        NetplayLobbyServesJoin(); // coop-joinlobby: the host's game takes a join (listening, not linked)
// coop-six wave 4 (4f): the host's linked game takes a join past player 2 (a lobby seat 3-6: its load beside the lockstep, then the star join)
bool        NetplayLobbyServesSeatJoin();
// coop-seattwo: a player with this id has spoken to this copy's link and not left (linked or apart)
bool        NetplayKnowsPlayerId(std::uint64_t id);
void        NetplayJoinWaits(); // coop-seattwo: a joiner told to wait for a seat: said on its title, its join goes on
// coop-hostdead: the host's word to the sender of the datagram just read that their games can't play together
void        NetplayAnswerRefusal(const char *say); // (say: its log line, once a sender)
// coop-titleopen51: the test's stop file seen (coop-qastop's DC_QA_STOP_FILE), for a twin that waits inside one frame
bool        NetplayQaStopSeen();
void        NetplayLobbyLeaveJoin(const char *note);
// coop-worlds: show text as that notice (the other player's news while apart).
void NetplayShowNotice(const char *text);
void NetplayShowPlayerNotice(coop::MaybePlayer player, const char *text, const char *row); // coop-downrevive: in that player's party row
// coop-swapcombo part 4 (tests): this frame to path once it ends (the menu shots' writer).
void NetplayTestShotRequest(const char *path);
// coop-floorgate: the game flag floor `floor` (0 up) of dungeon `map` sets as its opening scene plays (MarkFloorScenesSeen's
// list), or -1 for a floor with none.
int NetplayFloorSceneFlag(int map, int floor);
// coop-b4story, pt1111c: the first game flag of floor `floor`'s story that is still unset: its opening scene's
// (NetplayFloorSceneFlag), else an event's of the floor (a walk-in marker's, a monster's death: kFloorStories, e.g. the cave's
// floor 8, 25); once all are set, the first of them; -1 for a floor with no story.
int NetplayFloorStoryFlag(int map, int floor);
// coop-floorgate: this copy (apart) leaves wherever it is for dungeon map's floor (0 up), straight onto it from the entrance.
void NetplayGoToFloor(int map, int floor);
void NetplayGoToTown(int map); // coop-gateflow: back to a town from a floor menu (as a resync leaves)
void NetplayMenuLoadRead(); // coop-loadgap: the save is read, the menu not done yet: that resync is set, and no check before it counts
// coop-saveload: player 1 loaded a save from his menu: the host's next resync takes both copies to it.
void NetplayMenuLoadResync();
// coop-loadpull: player 1 loaded a save apart: his recording from before it is dropped.
void NetplayLoadPull();
// coop-savelocal: a save or load screen opens on this copy (InitMenuSave, its mode): a recording for a catch-up ends here.
void NetplaySaveScreenOpens(int mode);
// coop-joinbudget: under DC_COOP_DEBUG, a line with this copy's clock (LogMs) for a step of a merge's link (the join's time before its link)
void NetplayTiming(const char *what);

// coop-six wave 4 (the measurement step): this tick's zone, own pad and control for the perf log (coop_perf's CoopPerfLogTick;
// DC_PERF_LOG), called once a game tick whether linked or not (a single player's baseline too).
void NetplayPerfLogTick();
