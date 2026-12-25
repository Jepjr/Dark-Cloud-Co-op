// netplay_internal.hpp: what netplay*.cpp share (R0, Jep 11-26: netplay.cpp split along its seams, no behaviour change).
// Only netplay*.cpp include it. The 51 globals built or destroyed at run time are defined in netplay.cpp alone, in their old
// order, so their construction and exit order is what it was (extern here).
#pragma once
#include "coop/coop_partyhud.hpp" // coop-six5 U6: the features line
#include "coop/coop_loadprof.hpp" // coop-dunload: the load profile's control watcher
#include "coop/game_ns.hpp"
#include "coop/netplay.hpp"
#include "coop/wire_reader.hpp"
#include "coop/coop_writeguard.hpp"
#include "coop/coop_split.hpp" // coop-splitscreen: SplitChildEnv

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <filesystem>
#include <memory>
#include <fstream>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "camera.hpp"
#include "text/caption_text.hpp"
#include "camerafollow.hpp"
#include "character.hpp"
#include "cloth.hpp" // repin: ClothForgetSettled (StateSetAfterApply)
#include "coop/coop_steps.hpp" // coop-v04-steps: TakeWhy (LeaveForState, TakeState, StateSetApplyCore)
#include "coop/coop.hpp"
#include "platform/input.hpp" // coop-mousecam: InputGetMouseSettings
#include "platform/mouse.hpp" // coop-mousecam: MouseHandleEvent, MouseInputLive
#include "coop/coop_perf.hpp"
#include "coop/coop_bot.hpp" // coop-bots
#include "coop/coop_partnerlog.hpp" // coop-partnerlog
#include "coop/coop_spawn.hpp"
#include "coop/coop_camera.hpp"
#include "coop/coop_camtest.hpp" // coop-lockpress: CamTestOwnPad
#include "coop/coop_combat.hpp"
#include "coop/coop_prompt.hpp"    // coop-swapcombo (A): the players' kept members
#include "coop/coop_core.hpp"
#include "coop/coop_georama.hpp"
#include "coop/coop_interact.hpp"  // coop-gateopen: OpenGatesBytes
#include "coop/coop_inventory.hpp" // coop-inventory
#include "coop/coop_party.hpp"     // coop-joinvisuals: PartnerSnapshotApplied
#include "coop/netplay_hello.hpp"
#include "coop/netplay_session.hpp" // coop-session
#include "coop/netplay_local.hpp" // coop-mpmenu: Local
#include "coop/snapshot.hpp"      // coop-snapshot
#include "render/draw3d.hpp"             // coop-toanvis
#include "editmenu.hpp"           // coop-soakfix4: the Georama menu's page (test hook)
#include "memcard.hpp"            // coop-soakfix4: OPTION_STEP_RUN (test hook)
#include "options/screen.hpp"     // coop-soakfix4: the Options screen running (test hook)
#include "options/menu_option.hpp" // coop-settings: GameOptionsApply (each copy's own options)
namespace dc::game {
// coop-soakfix4: the town edit menu's page and cursor (editmenu.cpp, its recipe; a test hook)
int  EditMenuPage();
bool EditMenuOnSelect();
bool EditMenuOnOption();
int  EditMenuCursor();
void EditMenuSetCursor(int selection);
} // namespace dc::game
#include "coop/snapshot_state.hpp" // coop-snapshot: stage 1
#include "coop/netplay_slots.hpp"
#include "coop/netplay_upnp.hpp"    // coop-upnp
#include "coop/coop_lobby.hpp"      // coop-lobby
#include "coop/coop_lobby_models.hpp" // coop-ingamelobby
#include "coop/coop_menu.hpp"      // coop-menus
#include "coop/coop_pause.hpp"     // coop-pause
#include "coop/coop_town.hpp"      // coop-uinotice: CoopTownPartnerMember
#include "coop/netplay_cmd.hpp" // coop-localmenu: commands
#include "coop/coop_bits.hpp" // coop-v04-flagbits: COOP_BITS_APART
#include "coop/coop_actor.hpp" // coop-localmenu: the in-menu bits
#include "coop/coop_opener.hpp" // coop-opt7: the presentations
#include "coop/coop_town.hpp"
#include "coop/coop_townmenu.hpp" // coop-saveload
#include "coop/coop_scriptmenu.hpp" // coop-small2: a script's menu open at the merge
#include "coop/coop_worlds.hpp"    // coop-worlds
#include "coop/coop_whereis.hpp"   // coop-whereis
#include "coop/coop_wheel.hpp"     // coop-wheelcrash
#include "coop/netplay_socket.hpp"
#include "coop/netplay_steam.hpp"
#include "coop/netplay_test.hpp"
#include "platform/input_script.hpp" // coop-serve: a job's input script
#include "coop/input_anchors.hpp"     // coop-anchors: its @tick and @event lines
#include "coop/coop_fullmenu.hpp" // coop-fullmenu
#include "coop/coop_duntest.hpp" // coop-soakfix3: DunTestAloneFrame

int CoopTownGroundEventAt(const float *at); // coop_town.cpp (coop-soakfix3, tests)
#include "dun/gameloop.hpp"
#include "dun/motiondrive.hpp" // coop-p2absent
#include "userstatus.hpp"      // coop-snapshot: the floor-start checkpoint's floor
#include "dngmessageman.hpp" // coop-pt1111h: DC_COOP_TEST_LIMIT_ZONE_LOADED
namespace dc::game {

extern sceVu0FVECTOR ref_off; // dun/gameloop.cpp: the camera's offset for the player's move (the trip's inputs line)
extern float         inputH1;
} // namespace dc::game
#include "collisiondata.hpp" // coop-p2absent: the tick trace
#include "dungeonmap.hpp" // gaps2: the floor sum
#include "editloop.hpp"
#include "editmapscript.hpp" // coop-snapjoin: the town's walk mode (SnapshotQuietTick)
#include "edit.hpp" // coop-localfix: EdEventInfo (a debug line)
#include "app/gameloop.hpp"
#include "battlemenu.hpp" // coop-pt1106-lockup: BtlMenuReadEndFlag
#include "menuitemstep.hpp" // coop-guard: the bag's melt timer (Checksum)
#include "gfx/gfx.hpp" // coop-itemsend: DC_COOP_MENUSHOTS
#include "render/texture_registry.hpp" // coop-floorjoin2: the texture registry re-keyed after a snapshot apply
#include "texture.hpp"      // coop-joinatla: the texture log
#include "dataset.hpp"      // coop-joinatla: read_buffer
#include "platform/arena.hpp" // coop-joinatla: ArenaContains
#include "platform/clock.hpp" // coop-testspeed2: ClockSetUnbounded (DC_HEADLESS_PACED=alone)
#include "gamepad.hpp" // coop-snapshot: the trip's inputs line
#include "main.hpp"
#include "mainselect.hpp"
#include "effectmacro.hpp"
#include "menu_draw.hpp"
#include "btactstatus.hpp"
#include "mglib.hpp"
#include "rect.hpp"
#include "snd.hpp"
#include "coop/coop_audio.hpp" // coop-pt1109c: AudioSnapshotBefore, AudioSnapshotApplied
#include "objanime.hpp"
#include "textureanime.hpp"
#include "monstorunit.hpp"
#include "platform/config.hpp"
#include "platform/paths.hpp"
#include "save/save_slots.hpp"
#include "save/save_state.hpp" // coop-savelocal: the ending's clear, for the log
#include "savedata.hpp"
#include "userstatus.hpp"
namespace dc::game {

unsigned int PortRandState();
void         PortRandSetState(unsigned int state);
void         PortEditLoop3ResetForResync();
void         CoopTownGeoramaToSave(); // editloop: the town's live Georama into the SaveData
void         CoopTownGeoramaPlotFromSave(int town, int plot); // editloop: one live plot from the SaveData
extern int   poison_counter; // the player's poison bite clock (BtStatusErrStep), counting every dungeon tick
extern int   EdMoveCharaRotCount; // coop-soakfix5: the town walk's camera swing behind Toan (ebattle.cpp EdMoveChara)
void         PortBuildMapGuardsClear();
} // namespace dc::game
void         PortWeaponFxSlotReset();
int          PortWeaponFxSlot(); // coop-kocatchup
namespace dc::game {
void         PortMessageCachesReset(); // gametext.cpp
bool         PortBuildMapGuardsPlaced();

extern s32        gameTask;
extern s32        mode;
extern s32        MapNo;
extern s32        infoMap;    // coop-settings: the mini-map's switch (dun/gameloop.cpp)
extern s32        infoMapOld;
extern s32        existFlag;
extern s32        NextMapNo;
extern s32        OldMapNo;

void MapJump(int map_no, int event_no);
extern s32        LocalMapNo;
extern CFrameVu1 *CharaFrame;
extern bool       all_stop; // objanime.cpp: the towns' object animations stopped (a resync's state)
extern int        effect_count; // effectmacro.cpp: the effects' clock (a resync's state)
} // namespace dc::game

// WS5: coop_crashlog.cpp, the game thread sampled from the stall watch (DC_NETPLAY_TEST_STALL_WATCH).
void CoopStallAdopt();
std::string CoopPinGlDriver(); // coop-exitcrash (coop_crashlog.cpp): the GL driver and opengl32 pinned before the exit's teardown
void CoopStallSample(const char *where, bool inside, long long quiet_ms, long ticks, long long calls);

// coop-dropfreeze (below, with LinkedCheckIn): the host's hold of a silent copy and the held copy's play of it.
constexpr int           kHoldAfterMs = 750; // coop-dropfreeze: a silent copy's quiet before it is held (below, with LinkedCheckIn)
// coop-silencehold (netfail R6): kHoldAfterMs is the TALKING hold's time (a copy heard, its pad for this tick not come) and the most a silence waits.
// A copy not heard at all is held (the host's hold, a joiner's apart from a silent host) after its link's own silence time: kSilenceTimes x the longest
// gap between two datagrams of its over the last 5-10 s, kSilenceFloorMs at least (SilenceHoldMs, netplay_hold.cpp).
constexpr int           kSilenceFloorMs = 150;
constexpr int           kSilenceTimes = 3;
constexpr int           kJoinerHoldMs = 20; // coop-joingiveup: ... and a joiner that never started, at its first own tick
// coop-dropfreeze2: a copy that says Busy (its game not ticking, its keepalive talking) is held once the wait for its tick outlasts the
// longest real load with margin: retail's area card makes a town's load the longest, 6.55-6.56 s, a dungeon entrance's card 6.25-6.27 s
// (areacard.md section 3, paced, warm disk); 15 s leaves a cold disk or a slow PC more than twice that. A copy held past a real load
// only replays what it missed (nothing reloads), so the bound costs nothing but that replay. DC_NETPLAY_MUTATE=busy_wait_long (twin):
// a Busy copy is waited on up to kLoadWaitMs, as before.
constexpr int           kBusyHoldMs = 15000;
bool NetplayMutated(const char *name);
// (DC_NETPLAY_MUTATE=busy_hold_short, the real-load test's twin: 2 s, under a real load)
inline long long BusyHoldMs() {
    return NetplayMutated("busy_hold_short") ? 2000 : kBusyHoldMs;
}
extern std::chrono::steady_clock::time_point g_wait_began;
constexpr std::uint32_t kHoldMagic = 0x44434448;       // "HDCD": the host's hold: its pads of the held ticks
constexpr std::uint32_t kHoldReportMagic = 0x44434452; // "RDCD": the held copy's word of how far it has played them
void HoldReset();
void HoldReceive(std::uint32_t magic, const unsigned char *buffer, int got, int from);
bool HeldSkipsInput(std::int64_t frame);
bool HostHolds(coop::MaybePlayer player, std::int64_t tick);
bool        NetplayHeldReplaying();
bool HeldNoTrips(); // coop-heldcmds (below, with LinkHeld)

// R0 (Jep, 11-26): what netplay.cpp's unnamed namespace held and more than one netplay_*.cpp names. The directive gives every
// file the lookup the unnamed namespace gave (its names found unqualified, as before the split).
namespace netplay_internal {}
using namespace netplay_internal;

namespace dc::battlemenu {

bool BattleMenuQuitConfirmActive(); // (port/src/battlemenu/main_ring.cpp: a chooser of the ring is up)
} // namespace dc::battlemenu
namespace netplay_internal {

struct StallWatch {
    std::atomic<const char *> where{"none"};
    std::atomic<bool>         inside{false};
    std::atomic<long>         ticks{0};
    std::atomic<long long>    calls{0};
    std::atomic<bool>         replaying{false};
    double                    hook_ms = 0.0, hook_most = 0.0, solo_ms = 0.0, solo_most = 0.0, receive_ms = 0.0, receive_most = 0.0;
    double                    log_ms = 0.0, log_most = 0.0;
    long long                 log_pieces = 0, datagrams = 0, pass_most = 0;
    std::atomic<long long>    receive_from{0};
    std::uint32_t             magics[8] = {};
    long long                 magic_count[8] = {};
};
extern StallWatch g_stall_watch;
void StallWhere(const char *where);

// The link's settings: config.json's game.netplay*, each replaced by its environment variable when
// set, so the online launchers (Play Dark Cloud Online (host|join).cmd) choose them without editing
// anyone's config.
struct LinkSettings {
    int         netplay = 0;
    std::string peer;
    int         port = 0;
    int         delay = 2;          // the input delay a link starts at (it then follows the round trip; a joiner takes the host's)
                                    // (coop-inputdelay, Jep 11-23: 2, was 3; DC_NETPLAY_MUTATE=delay_floor_three, the twin: 3)
    bool        join_menu = false; // DC_NETPLAY_JOIN_MENU: player 2 joins from the main menu (NetplayTitleJoin)
    bool        one_client = false; // game.netplay 3 (DC_NETPLAY=3): host or join, as the player picks (below)
};
extern int         g_role;
extern std::string g_join_peer;
extern int         g_host_via;
extern bool g_lobby_hosts;
extern bool g_entry_steam_list;
extern bool g_lobby_spawned;
extern int  g_lobby_pad;
// The lobby's start: its Multi screen seats on this PC, each to its own window once this copy hosts (NetplayLobbyHandOff).
struct HandOff {
    int           seat;
    int           host_pad;
    int           pad;
    std::uint64_t identity;
    std::string   split_session; // coop-splitscreen: a Split screen seat's session ("" a window of its own)
    int           split_view = -1;
};
extern std::vector<HandOff> g_handoffs;
extern int         g_local_pad;
extern bool        g_menu_online;
extern int         g_nat;
extern std::string g_nat_friend;
extern std::uint64_t g_nat_steam_host;
extern bool        g_nat_published;
// NAT by Steam: the join's steps in ms since NAT > Steam was picked (-1 until reached), logged once linked
// (Jep, 2026-10-25: "it takes considerably longer to connect"), and whether Steam was shut down after the link.
struct NatSteamTimes {
    std::chrono::steady_clock::time_point picked{};
    long long                             lobby = -1, code = -1, linked = -1;
    bool                                  stopped = false, said = false;
    // coop-natsplit: a guest's join (its 15 s to the Steam relay counted from its start, its codes sent, whether it took
    // the relay), and whether this session was ever linked directly; a host's word that a split kept Steam down.
    std::chrono::steady_clock::time_point guest_start{};
    int                                   sent = 0;
    bool                                  relay = false, direct = false, apart_said = false;
    bool                                  was_up = false; // coop-lobbystatus: Steam was up when the direct link shut it (the lobby says "paused")
};
extern NatSteamTimes g_nat_times;
constexpr int kNatLobbySearchMs = 20000; // coop-natsplit: NAT > Steam's join looks this long for a lobby, then NAT > Code
long long NatSince();
// coop-punchlog (Jep, 2026-10-28: did the punch get through, or did Steam carry the join, and by a Valve relay?): a NAT
// join's story on both copies, in the log and netplay-diag.jsonl ("event":"punch"): the punch's start (towards, from),
// its probes sent and datagrams heard every 3 s, the first heard, its result, the Steam leg's route, and one line with
// the path (direct-punch, direct-lan, steam-direct, steam-relay) and the join's time. Logging only (PunchLogTick).
struct PunchLog {
    bool                                  on = false, heard = false, result = false, late = false, summary = false, done = false;
    bool                                  lan = false; // linked to where the host's Hello came from on the LAN
    std::chrono::steady_clock::time_point at{}, next{}, linked{}, steam_next{};
    long long                             sent0 = 0, heard0 = 0, link_ms = -1;
    int                                   steam_looks = 0;
    std::string                           route; // the Steam leg's route last logged ("direct", "relayed by fra")
    // The Steam leg watched all session (Jep, 2026-10-28: does Steam drop the relay and go direct?): since when on the
    // route, seconds relayed and direct so far, route changes, and whether its end was logged (PunchLegEnd).
    std::chrono::steady_clock::time_point route_at{};
    double                                relayed_s = 0, direct_s = 0;
    int                                   changes = 0;
    bool                                  wan_said = false, ended = false;
    std::vector<std::string>              early; // lines before netplay-diag.jsonl was open
    bool                                  in_lobby = false; // coop-joinbudget: the lobby is up over the path (PunchLogTick)
    double                                lobby_s = 0;
};
extern PunchLog g_punch;
bool SteamAsNat(int nat, const char *way);
void        MenuOnline(bool on);
// The tag a Steam lobby carries, so a guest joins only Dark Cloud co-op lobbies (the Hello then checks the build).
constexpr const char *kSteamTag = kNetSteamTag; // (coop-lobbysteam's, one tag)
LinkSettings Settings();
bool JoinMenu();
extern bool g_join_picked;
extern bool g_lobby_seat_named;
int ActivePad();
int OwnPad(int player);
bool UpnpOn();
void SetWaiting(PeerIx px, char *status, std::size_t size, int player);

constexpr std::uint32_t kMagic = 0x44434F51;       // "QOCD": the tick packet
constexpr std::uint32_t kChunkMagic = 0x44435253;  // "SRCD": a piece of the host's resync state
constexpr std::uint32_t kAckMagic = 0x44435241;    // "ARCD": the pieces the joiner holds
constexpr std::uint32_t kLoadPieceMagic = 0x44434A4C; // "LJCD": coop-joinload: a piece of the host's load for a joiner (a Chunk)
constexpr std::uint32_t kLoadAckMagic = 0x44434A41;   // "AJCD": coop-joinload: the load's pieces the joiner holds (an Ack)
constexpr std::uint32_t kBusyMagic = 0x44434255;   // "UBCD": this copy is loading, not gone
constexpr std::uint32_t kLeaveMagic = 0x4443564C;  // "LVCD": this copy is quitting (a Busy's layout)
constexpr std::uint32_t kLeaveGaveUp = 2;          // coop-catchupdrop: a Leave's word: this copy gave the link up mid catch-up
constexpr std::uint32_t kLeaveWentOn = 5;          // coop-zonegroups: ... as its player went on to another place: both play on apart, nobody left
constexpr std::uint32_t kLeaveEnded = 3;           // coop-quittitle: a Leave's word: the host quit, the session is over for all
constexpr std::uint32_t kBusyWaitingLink = 1;     // coop-talkhold: a Busy's word: this copy's game is in its lockstep wait (not a load)
constexpr std::uint32_t kBusyBeat = 2;            // coop-silencehold: a Busy's word: a sign of life only (a tick late, no load said: no peer_busy_at)
constexpr std::uint32_t kLeaveEnding = 4;          // coop-savelocal: a Leave's word: the host's game reached the ending (map 1000)
constexpr std::uint32_t kNone = 0xFFFFFFFFu;
constexpr int           kRing = 512; // (coop-neverwait: how far past its J a joiner may start, below: 128 gave a slow PC 1.5 s)
constexpr int           kResend = 8;
constexpr int           kOldPadPackets = 15; // (the packets of older pads a wait goes through, one each 20 ms)
constexpr int           kChecksumTicks = 60;
void BlankOwnSaveParts(unsigned char *save);

// coop-settings (Jep's option C, 11-17): Element Quick Select, Swap Keeps Lock-On and QTE Always Win are each player's own, and
// every copy knows every player's (this table, simulation state: in the state set, snapshot-allow.txt, and carried by a resync
// as the "own options" part), so the step reads the value of the player it steps (CoopPlayerOption: the game pad's player, whose
// pad DunMoveChara and a duel read) and every copy reads the same. Each player's copy sends its own row as a command
// (kCmdOwnOptions) whenever the table's row differs from its config (a link, a take, a change in its Options), and every copy
// sets it on that command's tick. Before, the three were shared: the joiner played by the host's, her own change snapped back.
// coop-v04-flagbits: the row's bits, one block with its check (kOptCharaQuick was netplay.cpp's own constant, out of this list's sight).
constexpr std::uint8_t kOptQuickSelect = 1;
constexpr std::uint8_t kOptKeepsLock = 2;
constexpr std::uint8_t kOptQteWin = 4;
constexpr std::uint8_t kOptCharaQuick = 8; // coop-dpadwheel: game.chara_quick_select (D-pad Down, the character ring)
// coop-wave2 (Jep's 5.4, 11-17: own-talk message speed): game.message_speed is each player's own for their own talks (a talk's window
// steps on every copy, so every copy reads its talker's row: CoopMessagesFastFor); the windows every player shares (a scene's, an
// event's) run at player 1's (CoopSharedMessagesFast). Before, Message Speed was a shared key: player 1's for every window.
constexpr std::uint8_t kOptFastMessages = 16;
constexpr std::uint8_t kOptInGame = 128; // always in a player's row once their copy sent it: the player came into this game (NetplayPlayerInGame)
COOP_BITS_APART("a player's own options (kCmdOwnOptions' a)", kOptQuickSelect, kOptKeepsLock, kOptQteWin, kOptCharaQuick, kOptFastMessages, kOptInGame);
extern std::uint8_t           g_player_options[coop::kMaxPlayers];
extern std::int64_t           g_own_options_sent;
extern char                   g_player_names[coop::kMaxPlayers][17];
extern std::int64_t           g_own_name_sent;
std::uint8_t OwnOptionBits();
void KeepOwnOptions(const char *why);
int FirstWaitMs();
bool SplitSkippedInReplay(); // R1 step 4's twin (netplay_catchup.cpp)
bool StartSetWait(PeerIx px); // R1 step 3: a joiner linked at the start waits for the host's start set before tick 0 (netplay_wire.cpp)
double StartTripMs(PeerIx px);  // coop-v04-firsttick: the round trip the link starts from, from Hellos (netplay_link.cpp); -1 unknown
int    StartTripDelay(double); // coop-v04-firsttick: the input delay that trip wants (AdaptDelay's: its half and a tick to spare)
void   HelloTripTake(PeerIx px); // coop-v04-firsttick: a Hello just heard from peer px: its stamp kept, its echo's trip
void   StartHold(const CatchRef &cx, PeerIx px, std::int64_t tick); // coop-v04-firsttick: the leader's tick 0 held half the trip, after its first packet
constexpr int kLoadWaitMs = 120000;

// A resync starts this many ticks (beyond the input delay) after the host sees the copies part, so
// the joiner hears of it first; its state goes over in pieces of kChunkBytes, at most kChunks.
constexpr int kResyncLeadTicks = 120;
constexpr int kChunkBytes = 1024;
constexpr int kChunks = 2048; // 2 MB: the SaveData, the bags, the world (coop-savelocal: no save slots)
constexpr int kResyncWaitMs = 10000;
// coop-mergetime: at most a window of pieces go unacknowledged, and a piece goes again only once its acknowledgement
// is overdue (the round trip and
// a margin). Every missing piece every 30 ms, as before, put hundreds of datagrams on the wire at once: past a
// 64 KB receive buffer (the other copy's, a relay's) most were lost, and the next 30 ms sent the same ones again
// before any acknowledgement could come back.
// The window starts at kPieceWindowStart, grows by one for each piece acknowledged (it doubles each round trip while
// the link keeps up) up to kChunks, and halves (once a round trip) when a piece's acknowledgement is overdue: the link
// is full. A fixed pace of 2 pieces a ms (2 MB/s, train 2) was far too slow for a catch-up's 2 MB snapshot parts
// (i-bag-screen -Case p2: 2 of 9 parts before the joiner's frames ran out); DC_NETPLAY_MUTATE=fixed_pace keeps it
// (that test's twin).
constexpr int kPieceWindowStart = 32;
// coop-resendrtt (12-09, a 400 ms one-way link: a merge's catch-up 11.5 s, the link's floor some 3): one blob was in flight at a time, each
// 2 MB part of the state set and each 2-tick blob of pads sent once the one before was all held, a round trip each (9 at 800 ms), the window
// starting at 128 and doubling a round (the first part 6 rounds). Now a direct link's blobs go one after another as soon as the last one's
// pieces have all gone once (kFlightMost of them unheld at most), the taker holding those that come ahead of their turn (CatchReceiver::ahead)
// and taking them in order; one window counts every unheld piece of them, up to kWindowMost (the 8 MB state set in a round trip); and a first
// blob that went whole with no piece again (a clean path) sizes the window by its own delivery, twice the path's rate over its round trip.
// DC_NETPLAY_MUTATE=blob_waits_held (twin): one blob at a time, its window as before.
constexpr int           kWindowMost = 8 * kChunks;
constexpr std::size_t   kFlightMost = 48;
// coop-joinpieces: a catch-up piece's part word and its acknowledgement's: the join it is of (JoinMark). Each join numbers its blobs from 1.
constexpr std::uint16_t kJoinMark = 0x3FFF;
constexpr std::uint16_t kPieceAhead = 0x4000; // a catch-up piece's part word: sent while a blob before it was still unheld
bool PipelinedTo(PeerIx px);
bool OwnWindowLink(PeerIx px);
int PieceWindowFirst(PeerIx px);
// coop-steamjoin: over Steam the pieces wait in Steam's own send queue, paced at its send rate, before they reach the wire,
// and the window above never sees that wait. Jep's 2026-10-27 Steam join: Steam paced at 256 KB/s, the window let up to
// 105 pieces out a round trip (400 ms of Steam's queue), each went again once 110 ms passed without its acknowledgement
// while it still sat in the queue, and two in three pieces sent were again (2 MB parts in 27 s, 8 MB in 2 minutes behind
// the splash). So over Steam the host hands it pieces only while its queue holds under kSteamQueueMs of sending, and a
// piece is overdue only that much later.
constexpr int kSteamQueueMs = 40;
constexpr int kFixedPerMs = 2;  // fixed_pace
constexpr int kFixedBurst = 32;
constexpr int kFixedWindow = 128;
int RttStallMs();
constexpr int kRttQuietMs = 500;
bool Twin3();

// coop-inputdelay (tests, DC_NETPLAY_LATENCY=1): the largest round-trip sample taken up to link tick 300, said once there
// ("netplay-latency: the largest round-trip sample to link tick 300: N ms"): a link's start, its state set's slow tick among it.
void RttLargestNote(double rtt);

// WS5 leftovers (coop-ws5left, 2026-11-07): one pass of Receive reads the socket for kReceivePassMs at most, then gives
// the tick back (the rest is read on the next pass). A pass read until the socket was empty: while the other copy sent
// faster than this one could take each datagram, the pass never ended, so the pads it had already taken were never
// looked at and the tick waited on them, while the other copy, waiting on this one's pads, resent every 20 ms. Seen once
// (WS5's frame watch, l-local-play-houseout under a 12-core hog): his copy 18.5 s inside one pass taking her endless
// resent catch-up pieces (fixed in 3c3ab464), each "a piece dropped" line some 45 ms there; both copies waited 18.5 s.
constexpr int kReceivePassMs = 50;

// coop-six wave 3 (T1/T5): the link's sends go to the peer named (a star host answers the joiner it is serving); what every joiner
// needs goes to each by name (LinkSendAll). coop-peerargs (fable-netreview row 5): the peer is always the caller's argument; the swapped
// global (PeerScope, Link::cur_peer, LinkPeer() with no peer) is gone, so a call can't act on a peer its caller didn't name.
bool LinkSend(PeerIx px, const void *data, std::size_t size);
// coop-v04-answered (netplay_ctl.cpp): a control word to the copy at px, on its answered channel (the only way one goes)
using CtlTicket = NetplayCtlTicket; // (netplay.hpp: a word's place on its channel, for the worlds layer's queue)
constexpr int kCtlWaiting = 0, kCtlAnswered = 1, kCtlGone = 2;
CtlTicket CtlSend(PeerIx px, const void *word, std::size_t size, bool lose_first = false);
void      CopyHeard(int k, coop::MaybePlayer player, std::uint32_t copy); // coop-newcopy: a Hello's word of whose copy is at peer k
int       CtlState(CtlTicket ticket);    // kCtlWaiting, kCtlAnswered, kCtlGone (its outbox gone: say it again if still meant)
void      CtlWithdraw(CtlTicket ticket); // a word no longer meant: it goes on as a void word, taken as nothing
struct CtlReady { // a word the channel delivered, till the receive pass reads it (CtlNext)
    int                        peer; // (the peer it came from: moved by PeersTradePlaces)
    std::vector<unsigned char> bytes;
};
extern std::deque<CtlReady> g_ctl_ready;
void CtlPeersTraded(int a, int b);
void CtlTick();                // each Receive's end: answers due, words due again
bool CtlFlush(int wait_ms);     // a quit or an exit: every word out answered, or wait_ms; true: all answered
// The receive pass's: a Ctl from peer `from_peer` (as read, -1 none) is taken (its words, in order, wait for CtlNext); true: taken
bool CtlReceive(PeerIx px, int from_peer, const unsigned char *data, int got);
int  CtlNext(void *data, std::size_t size, int &from_peer); // a word the channel delivered (0: none)
void CtlAnswerLeft(const unsigned char *data, int got);     // coop-v04-quitack: a leaver's word (its peer forgotten): answered to its sender, not taken
std::uint32_t CtlInner(const void *data, int got);          // a Ctl's word's magic (0: an answer alone, or no Ctl)
void          CtlForNoCopy(void *data, int got);            // a Ctl player 1's copy passes on: for whichever copy the far end is
struct Busy;
bool          CtlBusy(const void *data, int got, Busy &word);  // a Ctl's word that is a Busy's size (a leave, with why)
bool          CtlNumber(const void *data, int got, std::uint32_t &epoch, std::uint32_t &seq);     // a word's outbox and number (false: none)
bool          CtlAnswers(const void *data, int got, std::uint32_t epoch, std::uint32_t seq);       // an answer that says this word is held
std::uint8_t  CtlTo(const void *data, int got);             // an answer's player (0: a word for the copy at the far end)
// The peer of a call's root (a tick, a game hook, a thread): peer 0, the one peer of a two-player link, by name.
inline PeerIx RootPeer() { return PeerIx::Zero(); }
} // namespace netplay_internal
namespace {
#pragma pack(push, 1)
} // namespace
namespace netplay_internal {
struct Entry {
    std::uint32_t frame;
    std::uint16_t buttons;
    std::uint8_t  lx, ly, rx, ry;
    NetCommand    command; // coop-localmenu: the player's command on this frame (kind 0: none)
    std::int32_t  steer;   // coop-wave3: the steer row, the yaw this pad's stick is read against (InputPadState::steer)
};

struct Packet {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t checksum_frame;
    std::uint32_t checksum;
    std::uint32_t resync_tick; // the host's: the tick both copies take its state at, or kNone
    std::uint32_t send_ms;     // this copy's clock as it sent, and the other's last as it came,
    std::uint32_t echo_ms;     // with how long ago it came: the round trip, for the diagnostics
    std::uint16_t echo_hold_ms;
    std::uint16_t quiet_ms;    // coop-delayrise: what is left of kRttQuietMs since this copy last sent nothing for kRttStallMs (0: none)
    // (R1 step 3: no copy set and no first own ticks here: the membership schedule's, by kCmdMembers on its tick)
    // R1 step 3: the host's set at the link's start, tick 0 (Begin + BeginStar: every copy linked then, none by catch-up), while it holds;
    // 0 after. Fixed for the link, it rides the host's first frames, so a copy takes it before it plays tick 0 (it cannot play tick 0
    // without them): player 2 linked before the others at the start, and a star joiner, learn every copy of the start. Joiners say 0.
    std::uint8_t  link_copies;
    // coop-threefaults: the host's, beside that set: the input delay the link starts from (begun_delay), which every copy begins its own pads at.
    // Said by the Hellos alone, five copies sent at once, a start set sent again every 5 ms could overtake them all. 0: none said.
    std::uint8_t  start_delay;
    // coop-six wave 3 (T11): the host's, to each joiner: the slowest round trip (ms) of the OTHER joiners in the lockstep, the leg
    // a joiner's pads take on from the host (0: none, a two-player link). The joiner's input delay covers its own and this.
    std::uint16_t relay_rtt_ms;
    // (R1 step 5: no group table here: every copy makes its own from its schedule, GroupsMake)
    // coop-inputdelay2 (Jep 11-23): the link tick this copy sent on, and the longest trip (ticks) it saw each player's tick
    // packets take to it (by player number - 1) over its last kSlackBlock to 2 * kSlackBlock ticks (kSlackNone: none seen). A
    // packet sent on tick S and read on tick R took R - S, one more if this copy already waited on it (a stall). Its owner's
    // pads for frame S + delay come in time while its delay is at least that.
    std::uint32_t send_tick;
    std::int8_t   trip[coop::kMaxPlayers];
    std::uint32_t have; // coop-holdwake: the host's, to each joiner: the frame up to which it has that player's pads (kNone: held; a joiner's)
    std::uint16_t silence_ms; // coop-silencehold: the host's, to each joiner: the silence after which it holds that player now (SilenceHoldMs; a joiner's: 0)
    Entry         entries[kResend];
};
void SlackReset();              // (below: a link's start and end)

struct Chunk {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t tick;
    std::uint32_t total;
    std::uint16_t index;
    std::uint16_t count;
    std::uint16_t part; // coop-joinstuck: a resync's part (kResyncPartLast on its last); a catch-up's: its join's mark (kJoinMark), kPieceAhead
    std::uint8_t  data[kChunkBytes];
};

// coop-steamrate: over Steam the host paces the pieces itself, by what reaches the joiner, with Steam's send rate (40 MB/s)
// as the ceiling only. Steam's rate is a fixed pace, not a limit (SendRateMin = SendRateMax, no bandwidth estimate), so at
// 40 MB/s it pushed each burst into a home upload of 1 to 5 MB/s and the router dropped the rest; the window halving on the
// losses was the only brake. A delivery-rate pacer, BBR-like: once a round trip (at least kPaceSampleMs) the bytes the
// joiner newly holds give the delivery rate; while filling, the pace is twice the best of the last kPaceSamples, then
// 1.25 times it (probing); a round with more than 2% of its pieces sent again backs it off to that round's delivery.
// Filling ends on such a round or after three rounds that did not grow the delivery by a quarter. The pace starts at
// kPaceStart (the 1 MB/s that joined cleanly over Steam, coop-steamjoin) and a catch-up's blobs keep it, as the window.
// game.netplay_steam_rate a number: a fixed rate, no pacer (Steam's pace alone).
constexpr int kPaceStart = 1024 * 1024;
constexpr int kPaceMin = 64 * 1024;
constexpr int kPaceSampleMs = 50;
constexpr int kPaceSamples = 4;
constexpr int kPaceBurstPieces = 32;
// coop-pacedirect: the pacer on the direct path too (UDP: join by address, a NAT code, Tailscale, the LAN, this PC). Jep's
// 2026-10-28c NAT-code joins (direct, round trip 33 ms, both lines 1 Gbps) moved 2 MB parts at 2-3 MB/s with a fifth of the
// pieces lost and a fifth sent twice. On one PC (mp-direct-join) the window alone moves 8 MB in 0.3 s with no relay and in
// 0.6 s through a 16 ms relay, nothing lost: on a path that takes its bursts it is not the limit (each 2 MB part goes in a
// round trip and a frame or two, some 30 MB/s at 33 ms). Through a 2 MB/s relay with a 256 KB queue (a home upload) it sent
// half its pieces twice: each frame's whole-window burst overflowed the queue, the acknowledgements that queued behind it came
// after the overdue time, and the window halved and grew back, round after round. So over UDP the window sends until a round
// loses pieces; from that round the pacer (by delivery samples, kDirectGains) holds the pieces back instead, at most
// kDirectBurstMs of its pace in one frame's call (8 MB in 4.3 s through that relay, 3.9 s its floor, 8.5% sent twice). Its
// ceiling, kDirectCeiling, is a gigabit line: no home path is faster. DC_NETPLAY_MUTATE=direct_pace_off (twin): the window
// alone, as before.
constexpr int kDirectCeiling = 125 * 1024 * 1024;
constexpr int kDirectBurstMs = 17;
// Once paced, the pace over the best delivery round by round (BBR's cycle): a round a quarter over it to find more room,
// one a quarter under to empty the queue that made, six at it. A quarter over every round (Steam's) kept a 2 MB/s path's
// queue full and lost an eighth of the pieces sent.
constexpr double kDirectGains[8] = {1.25, 0.75, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0};

struct PiecePacer {
    int                                   pace = 0; // bytes a second (0: not started)
    double                                tokens = 0.0;
    std::chrono::steady_clock::time_point token_at{};
    std::chrono::steady_clock::time_point sample_at{};
    std::uint32_t                         sample_held = 0, sample_sends = 0, sample_again = 0, sample_tail_again = 0;
    int                                   best[kPaceSamples] = {};
    int                                   best_next = 0;
    bool                                  filling = true;
    int                                   fill_best = 0;
    int                                   fill_flat = 0;
    int                                   pace_peak = 0, delivered_peak = 0; // the log's
    int                                   overdue_ms = -1; // coop-fx51b: the overdue bound its last direct send went by (the log's)
    std::uint32_t                         backoffs = 0;
    bool                                  direct = false; // coop-pacedirect: paced over UDP
    int                                   round_max = 0;  // and the round's best delivery sample (SendPieces)
    std::chrono::steady_clock::time_point cut_at{};       // and its last back-off
    bool                                  ran_out = false; // a call in the round had pace to spare and nothing to send
    int                                   cycle = 0;       // the round's place in kDirectGains
    bool                                  silent_round = false; // coop-mpdjflake: the receiver went silent this round (no loss signal)
    double                                ack_ms = -1.0;        // coop-pacerdark: the acknowledgement latency seen (first sends, averaged)
    double                                ack_dev_ms = 0.0;     // and how far single ones strayed from it (averaged, as a round-trip timer's deviation)
};

// The host's pieces of one blob in flight (a resync's state or a catch-up blob): when each went last, the pace's
// last send, the first send, how many went and how many of those again.
struct PieceSender {
    std::chrono::steady_clock::time_point sent_at[kChunks]{};
    std::chrono::steady_clock::time_point paced{};
    std::chrono::steady_clock::time_point began{};
    std::uint32_t                         sends = 0;
    std::uint32_t                         again = 0;
    std::uint32_t                         tail_again = 0; // coop-fx51b: of them, a part's lost tail (no piece sent after it held)
    std::uint32_t                         tail_seen = 0;  // and the same pieces whatever the twin (its first-loss rule's count)
    std::uint32_t                         rounds = 0; // coop-replayspeed: the calls that sent any
    int                                   window = 0; // the pieces that may go unacknowledged (0: PieceWindowFirst, at the first send)
    std::uint32_t                         held_seen = 0;              // held at the last call
    std::chrono::steady_clock::time_point cut_at{};                   // the window's last halving
    bool                                  last = false;               // coop-onesender: a join's last blob: the arriver starts with it
    int                                   queue_rate = 0;             // coop-steamjoin: Steam's send rate (0: UDP)
    int                                   queue_peak = 0;             // and the most its queue held
    std::uint32_t                         refused = 0;                // coop-steamrate: sends Steam refused (its buffer full)
    PiecePacer                            pacer;                      // coop-steamrate: over Steam, the pace by arrivals
    std::uint16_t                         held_at_send[kChunks]{};    // coop-pacedirect: the pieces held as each went
    std::chrono::steady_clock::time_point held_since[kChunks]{};      // and since when that many were
    std::chrono::steady_clock::time_point held_at{};                  // when the last newly held piece was seen
    std::chrono::steady_clock::time_point probe_at{};                 // coop-mpdjflake: the last probe piece into a silent receiver
    std::uint32_t                         sampled[kChunks / 32]{};    // its acknowledgement sampled
    std::uint32_t                         resent[kChunks / 32]{};     // it went more than once (no sample)
    std::size_t                           bytes = 0;                  // coop-steamrate: the blob's size (the log's rate)
    std::chrono::steady_clock::time_point acked_sent{};               // coop-replayload: the newest send of a piece held (sent once)
    std::chrono::steady_clock::time_point resent_held_sent{};         // and the newest send of a piece sent again held
    std::chrono::steady_clock::time_point resent_held_at{};           // and when it was seen held
    std::chrono::steady_clock::time_point resent_held_first{};        // coop-joinbudget: when the first such was held, while pieces are late
    std::uint32_t                         acked_index = 0;            // coop-burstloss: the index of acked_sent's piece (send order: time, then index)
    std::uint32_t                         resent_held_index = 0;      // and of resent_held_sent's
    std::uint16_t                         part = 0;                   // coop-joinstuck: the pieces' part word (Chunk::part, a resync's)
    std::uint32_t                         sends_here = 0;             // coop-offthread: pieces sent on the game thread
    std::uint32_t                         sends_off = 0;              // and handed to the send thread (PieceSends)
    double                                call_ms_max = 0.0;          // the game thread's longest SendPieces call
    bool                                  pipelined = false;          // coop-resendrtt: one of a catch-up's blobs in flight together (PipelinedTo)
    int                                   others = 0;                 // and the pieces of the blobs before it still unheld (one window over all)
    std::chrono::steady_clock::time_point first_held_at{};            // and when its first piece was seen held (its delivery's spread)
};

// coop-resendrtt: a catch-up blob whose pieces have all gone once, still in flight while the blobs after it go (Catch::flight).
struct FlightBlob {
    std::uint32_t              id = 0;
    std::vector<unsigned char> bytes;
    std::uint32_t              held[kChunks / 32] = {};
    std::uint32_t              counted = 0; // its pieces held, counted into the window of the blob in hand
    PieceSender                pieces;
};
extern std::atomic<int>  g_snap_threads;
void ExitCountSend();

// coop-starfirstlink (a star's first link under load, PC-02 11-23: the host's state went to player 2's copy whole and player 3's
// got none; the resync did not complete in 10 s and the host dropped both): a job's pieces went by LinkSend on this thread, to the
// peer the GAME thread's PeerScope named when the thread came to send them (LinkPeer was the game thread's g_link.cur_peer). The
// host's SendPieces for each joiner runs in that joiner's scope and hands its pieces here; sent at once they mostly went in the
// scope, but on a loaded PC this thread came later, outside it (peer 0, player 2's copy), so player 3's pieces went to player 2.
// Now each job carries its peer, taken in the caller's scope. DC_NETPLAY_MUTATE=piece_thread_cur_peer (twin): peer 0, where the late
// thread's pieces went before (coop-peerargs: there is no game thread's scope left to read). DC_NETPLAY_TEST_PIECE_THREAD_LATE_MS=N (tests): this thread waits N ms before each job, as on
// a loaded PC.
class PieceSendThread {
  public:
    bool Busy() const { return pending_.load() != 0; }
    void Push(std::vector<Chunk> &&chunks, int peer) {
        if (chunks.empty()) {
            return;
        }
        {
            std::lock_guard<std::mutex> hold(lock_);

            if (!started_) {
                started_ = true;
                thread_ = std::thread([this] { Run(); }); // (coop-cand58: joined by Stop as the game ends)
            }
            jobs_.push_back(Job{std::move(chunks), peer});
            pending_++;
        }
        wake_.notify_one();
    }

    // coop-lesson3 (PeersTradePlaces): the sockets' peers a and b trade places with no piece on its way out, and every job goes with its peer, the
    // one in hand too: its pieces not sent yet went on to the peer's number, another player's copy from the trade on. (jobs false, the twin
    // trade_tables_left: the sockets' alone, as before)
    void Trade(int a, int b, bool jobs) {
        std::lock_guard<std::mutex> sending(peer_lock_);
        std::lock_guard<std::mutex> hold(lock_);

        NetSocketSwapPeers(a, b);
        for (Job &job : jobs_) {
            job.peer = !jobs ? job.peer : job.peer == a ? b : job.peer == b ? a : job.peer;
        }
        in_hand_ = !jobs ? in_hand_ : in_hand_ == a ? b : in_hand_ == b ? a : in_hand_;
    }

    // (PeersTradeTest: where the last job pushed goes)
    int LastPeer() {
        std::lock_guard<std::mutex> hold(lock_);

        return jobs_.empty() ? in_hand_ : jobs_.back().peer;
    }

    // coop-cand58: the thread ends (its unsent pieces dropped: the game is ending, its Leave tells the other) and is joined.
    // True when it ran.
    bool Stop() {
        {
            std::lock_guard<std::mutex> hold(lock_);

            if (!started_) {
                return false;
            }
            stop_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable()) {
            thread_.join();
        }
        return true;
    }

  private:
    struct Job {
        std::vector<Chunk> chunks;
        int                peer = 0;
    };
    void Run() {
        static const int  late_ms = TestEnvInt("DC_NETPLAY_TEST_PIECE_THREAD_LATE_MS", 0);
        static const bool to_zero = NetplayMutated("piece_thread_cur_peer");

        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> hold(lock_);

                wake_.wait(hold, [this] { return !jobs_.empty() || stop_; });
                if (stop_) {
                    return;
                }
                job = std::move(jobs_.front());
                jobs_.pop_front();
                in_hand_ = job.peer;
            }
            if (late_ms > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(late_ms));
            }
            for (const Chunk &chunk : job.chunks) {
                ExitCountSend();
                std::lock_guard<std::mutex> sending(peer_lock_); // (its peer's number and its socket's row as one: Trade)

                // (UDP: always true; Steam's sends never come here)
                NetSocketSendTo(to_zero ? 0 : in_hand_, &chunk, sizeof chunk);
            }
            pending_--;
        }
    }
    std::mutex                     peer_lock_;    // (taken before lock_, never after it)
    std::mutex                     lock_;
    int                            in_hand_ = 0; // the peer of the job being sent (written under lock_, by a trade under both)
    std::condition_variable        wake_;
    std::deque<Job>                jobs_;
    std::atomic<int>               pending_{0};
    bool                           started_ = false;
    bool                           stop_ = false; // coop-cand58
    std::thread                    thread_;
};
PieceSendThread &PieceSends();
extern std::atomic<std::uint32_t> g_reader_hello[kNetSocketPeers];
void PeersTradePlaces(int a, int b); // coop-lesson3: the one way two peers trade places (netplay_join.cpp)
void PeersTradeTest();

struct Busy {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t unused;
};

struct Ack {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t tick;
    std::uint32_t part; // coop-joinstuck: a resync's part the held bits are of; a catch-up's: its join's mark (kJoinMark)
    std::uint32_t held[kChunks / 32];
};

// A follow camera's state, as a resync carries it.
struct CameraState {
    float        pos[4]; // the eye and the point it looks at, which a script's camera starts from
    float        ref[4];
    float        follow[4];
    float        distance;
    float        height;
    float        next_angle;
    float        angle;
    std::int32_t follow_on;
};
// What the host sends ahead of its SaveData (which holds the party status) when the copies resync.
// R3 S7b item 3 (Jep 11-28): a player's stand in a resync's header, players 2-6 by one rule (ResyncHeader::stands, by player - 1).
struct ResyncStand {
    std::int32_t set;
    std::int32_t map;
    std::int32_t arriver;
    float        pos[3];
    float        yaw;
};

struct ResyncHeader {
    std::uint32_t rand;
    std::int32_t  mode;
    std::int32_t  map_no;
    std::int32_t  local_map_no;
    std::int32_t  select_map_no;
    std::int32_t  partner_choice;
    std::int32_t  debug_mode; // a joiner started with a jump has the game's debug mode on
    std::int32_t  game_clear;
    // The dungeon's two follow cameras (MainCamera__4 for play, SubCamera for scripts such as the floor
    // select), which outlive the dungeon's restart, and which of them is the current one.
    CameraState   cameras[2];
    BT_EVENT_INFO event; // the event script state (where the floor's opening plays), pointers aside
    std::int32_t  sub_camera;
    // Where the host came from and which town's map it shows, which a town's start reads (arrival,
    // villagers), so the joiner arrives as the host did.
    std::int32_t  menu_no;
    char          town[64];
    // The view and clip matrices the host's last draw left, which the first tick after the jump reads
    // (MGClipBox: a town's water and ground roll rand only when in view); each copy would keep its own.
    // As bytes: the header is packed, and a RenderInfo member there sits off the 16-byte boundary its constructor and
    // copies assume (SSE stores), which crashed as soon as the header landed elsewhere on the stack (catchup's checkpoint).
    unsigned char render[sizeof(RenderInfo)];
    std::int32_t  has_render; // 0 under the own_view mutation (set on the host): each copy keeps its own
    // What a town event leaves stopped (object, character and texture animations, the camera), which
    // outlives the mode a resync cuts off: a copy that comes from a dungeon would arrive with them as
    // that left them, and a stopped object animation rolls no rand.
    std::int32_t  stops[4];
    std::int32_t  has_stops; // 0 under the own_stops mutation (set on the host)
    // The tick the host loaded save 0 at (DC_NETPLAY_LOAD_AT), -1 for a resync that loads nothing.
    std::int32_t  loaded_tick;
    // Option B's checkpoint, taken as the host's own mode ended: where that mode was going (NextMapNo, StartEventNo),
    // which a copy taking the state then goes to as well (the mode, the map numbers as the main loop then reads them,
    // and leave_map, the map it leaves its own mode for). has_next 0 for a resync.
    std::int32_t  has_next;
    std::int32_t  next_map_no;
    std::int32_t  start_event_no;
    std::int32_t  next_mode;
    std::int32_t  old_map_no;
    std::int32_t  leave_map;
    // coop-mergestand: where player 1 (Toan) stood on the host at the resync tick, in a town outdoors, so a town resync
    // puts both copies' Toan back there instead of the town's arrival (0 for a checkpoint, a dungeon, indoors, or the
    // spawn_no_stands twin).
    std::int32_t  p1_set;
    float         p1_pos[3];
    float         p1_yaw;
    // coop-snapshot (the floor-start checkpoint): the floor (0 up) this checkpoint was taken at the start of, as the
    // gate's script put the party on it ("go dungeon", NetplayFloorStarted). A copy taking the state goes to the
    // dungeon's entrance (leave_map) and from there straight onto this floor (GameTakeJumpFloor), and its catch-up's
    // tick 0 is that floor's start. -1: a mode end's checkpoint, or a resync.
    std::int32_t  floor;
    // coop-floorsnap: the random state the host built that floor from (NetplayFloorBuilding, the script's _SET_RANDOM_MAP).
    // The floor's layout, its monsters and its chests all roll from there, and the host builds the floor before this
    // checkpoint is taken, so a copy taking the state sets this state as it builds the floor, whatever its own way to the
    // dungeon rolled (a joiner from the title or a town: n-debug-start-floor, q-p2-quickslot-p1menu). With floor -1, a mode end's
    // checkpoint (has_next): the random state as it was taken, the one the host's load of the next place starts from (coop-stalestart:
    // the town's load shuffles its villagers, EditInit's EdCreateVillagerTable); a resync's: 0.
    std::uint32_t floor_rand;
    // coop-saveload: 1 when player 1 loaded a save from his menu (NetplayMenuLoadResync): this resync is the load's.
    std::int32_t  menu_load;
    // coop-housemerge (the building-start checkpoint): the building (its InteriorId) the host had just gone into alone as
    // it took this checkpoint (NetplayInteriorStarted), and the door's arguments it went in by (GotoInterior's, and the
    // jump id its door set). A copy taking the state goes to the town (leave_map), in by that door on its first walk
    // (NetplayCatchupEnterBuilding), and its catch-up's tick 0 is the interior's start. 0 for any other.
    std::int32_t  building;
    char          building_name[32];
    std::int32_t  building_entrance;
    std::int32_t  building_jump;
    std::int32_t  building_start_event;
    float         building_time; // the town's clock (NowTime, which each town frame writes to the save's now_time)
    // coop-stable1: why the host took this state (the resync's cause, ResyncCause), so the copy taking it logs the same
    // cause in its "zone:" line (ZoneLeaveLog). "checkpoint" for a checkpoint (a join's or a replay's catch-up).
    char          cause[160];
    // coop-carried: where the resync's carried parts begin in the state (CarriedTake), 0 when there are none.
    std::uint32_t carried_at;
    // coop-spawn, coop-six6 (wave 4's 4h, S3), R3 S7b item 3: players 2-6's stands (SpawnStandFor, by player - 1; player 1's is p1_* above),
    // where each is to stand after the resync, so every copy keeps each where the group put it or the host shows it. One array for players
    // 2-6 since R3 (player 2's had fields of its own, stand_*, and a rule of its own).
    ResyncStand   stands[coop::kMaxPlayers];
    // coop-matajoin: how the recording's own town arrival stood at its tick 0 (CoopWorldsArrivalHeldAs): 0 ran (or none), 1 held as a
    // joiner, 2 held as the starter (coop-arrivegather: its release's tick is recorded, kWhatArriveRelease); stamped at that tick 0, as rand. A word of the recording (how its tick 0 began, read only
    // by a copy loading this checkpoint, before its own tick 0), not game state: the arrival's live hold (arrive::g) is no state set
    // part, as its gather ends at any merge. Added after every older word.
    std::int32_t  arrival_held;
    // wr-resync (week review 12-02): where the resync's raw blocks begin (coop::state::RawTake: every shared raw block the checksum sums by
    // its bytes, the host's as it took the state), 0 for none (a checkpoint's, a preload's). Added after every older word.
    std::uint32_t raw_at;
};
} // namespace netplay_internal
namespace {
#pragma pack(pop)
} // namespace
namespace netplay_internal {

struct Slot {
    std::int64_t  frame = -1;
    InputPadState pad;
    NetCommand    command; // coop-localmenu
};

// (FirstJoinerSeat and PastFirstSeat: player_no.hpp, beside the players' other named edges)
using coop::FirstJoinerSeat;
using coop::PastFirstSeat;

// coop-v04-answered (v0.4 item 5A, designs.md part A): ONE answered channel for every control word (an event: happens once: a Leave, a
// join given up, an ask for a fresh state set, a refused state set, a member out of the host-less group, a wait to join, the worlds'
// leaving), per other copy: numbered, answered, resent till answered, delivered in order and once (netplay_ctl.cpp). A state (latest wins:
// Busy, Caught, presence, pads) stays a plain datagram. The channel is the Peer's own, so a peer forgotten (Peer{}) settles it: no time
// limit of its own (the link is dead only by drop detection). debug\build\ctllint.py refuses a control word sent outside it.
constexpr std::uint32_t kCtlMagic = 0x4443544Cu; // "LTCD": a control word on the channel, or its answer
struct CtlOut {
    std::uint32_t                         seq = 0;
    std::vector<unsigned char>            bytes; // (the whole word, as it went alone before)
    std::chrono::steady_clock::time_point first{}, sent{};
    int                                   sends = 0;
};
struct CtlIn { // (one sender's words to this copy, by its player)
    std::uint32_t                                         epoch = 0, next = 1, before = 0; // (before: the outbox ahead of this one)
    std::map<std::uint32_t, std::vector<unsigned char>>   held; // (ahead of next: kept till the gap is filled)
    bool                                                  ack_due = false;
};
struct CtlChannel {
    std::uint32_t      epoch = 0; // (this copy's outbox to the peer: begun afresh for each player at it)
    coop::MaybePlayer  to;
    std::uint32_t      next = 1;
    std::deque<CtlOut> out;
    CtlIn              in[coop::kMaxPlayers + 1]; // by the sender's wire player (0: a copy with none yet)
};

// coop-six wave 3 (T3, the star: six-players.md D1): what a link knows of one other copy, a Peer each (g_link.peers, by peer
// index: netplay_socket.hpp's). A joiner has one, the host; the host one per joiner. Every line of the link that reads "the other
// copy" reads LinkPeer(px) for the peer its caller names (peer 0, RootPeer, at a call's root: the one peer a link always had, so
// two players' links are exactly as before). The fields keep their names (peer_hello: this peer's Hello).
struct Peer {
    std::chrono::steady_clock::time_point peer_busy_at{}; // the other copy's last Busy
    std::chrono::steady_clock::time_point word_at{}; // coop-falsedrop: the other copy's last datagram of this link, any kind (LinkedCheckIn)
    // coop-silencehold: the longest gap (ms) between two datagrams of its, in the 5 s block going and the one before; since when they are counted
    int                                   gap_now_ms = 0, gap_before_ms = 0, silence_said_ms = 0;
    std::chrono::steady_clock::time_point gap_block_at{}, gap_since{};
    std::chrono::steady_clock::time_point any_at{};  // coop-hostsilent: its last datagram of any kind, under any session (a Hello too)
    std::chrono::steady_clock::time_point hello_at{}; // coop-silentrejoin: its last Hello heard (peer_hello's)
    std::chrono::steady_clock::time_point peer_linking_at{}; // coop-worlds: the other copy's last link datagram heard while listening
    std::uint32_t peer_linking_session = 0; // coop-linkrace: ... and the session it came under
    std::uint32_t load_session = 0; // (the host) the join's session its copy got whole loads under, and how many (JoinLoadSpent)
    int           loads_whole = 0;
    bool          link_heard = false;       // coop-linkrace: a datagram of the other copy's link came while this one was up
    bool          peer_left = false; // the other copy said it is quitting
    bool          peer_left_done = false; // ... on its --frames budget
    bool          peer_gave_up = false;   // coop-catchupdrop: ... as it gave the link up during a catch-up (kLeaveGaveUp)
    bool          peer_went_on = false;   // coop-zonegroups: ... its player gone on to another place (kLeaveWentOn)
    bool          peer_ended = false;     // coop-quittitle: ... as the host, whose Quit Game ended the session (kLeaveEnded)
    bool          peer_ending = false;    // coop-savelocal: ... as the host, whose game reached the ending (kLeaveEnding)
    bool          busy_waiting = false;   // coop-talkhold: its last Busy said its game waits in its lockstep wait, not a load
    std::int64_t  peer_apart_at = -1;     // ... as the copies went apart, on this tick (its own split's): this copy plays to it
    bool          apart_heard = false;    // the joiner logged that Leave (once)
    Slot          remote[kRing];
    NetplayHello peer_hello{};
    bool         peer_hello_got = false;
    bool         peer_ticking = false;
    std::uint32_t last_peer_session = 0;
    long long                             heard_datagrams = 0;
    long long                             heard_hellos = 0;
    std::chrono::steady_clock::time_point heard_report;
    std::uint32_t                         peer_send_ms = 0;
    std::chrono::steady_clock::time_point peer_send_at;
    bool                                  peer_send_got = false;
    std::uint32_t                         sent_ms = 0, slow_ms = 0; // coop-delayrise: this copy's last tick packet to it, and the last after a gap (0: none)
    double                                rtt_ms = -1.0;
    double                                rtt_avg_ms = -1.0;
    std::chrono::steady_clock::time_point rtt_quiet_until{}; // no round-trip samples before this (a stall)
    // coop-v04-firsttick: the round trip from Hellos (NetplayHello::echo_ms), known before tick 0; this peer's last Hello stamp and when it came
    double                                hello_rtt_ms = -1.0;
    // coop-v04-lonejoin: its last few Hello trips (the least of them is hello_rtt_ms; -1 none): a Hello read late, on a game thread held
    // by its load on either copy, counts the wait as trip (1-2 s on 127.0.0.1), and its link started at delay 30
    double                                hello_trips[6] = {-1.0, -1.0, -1.0, -1.0, -1.0, -1.0};
    int                                   hello_trip_next = 0;
    std::uint32_t                         hello_heard_ms = 0;
    std::chrono::steady_clock::time_point hello_heard_at{};
    long long                             resends = 0;
    long long                             received = 0;
    // coop-six wave 3 (T5): the resync state's pieces this peer holds (the host: each joiner's; a joiner: its own, peer 0's)
    std::uint32_t                         resync_held[kChunks / 32] = {};
    // coop-six wave 3: the player at this peer's end (peer 0's: the one other copy's player of a two-player link; a
    // star host's joiners 1 up set as each links), 0 for a peer slot no copy holds.
    // coop-playerno-a3: a MaybePlayer (nobody until a Hello names it, never a slot's guess): no compare with a bare number compiles.
    coop::MaybePlayer                     player{};
    CtlChannel                            ctl; // coop-v04-answered: this peer's control words, both ways
    // coop-newcopy: the copy last heard here (its stamp, 0 none yet) and its player (netplay_ctl.cpp CopyAt)
    std::uint32_t                         copy = 0;
    coop::MaybePlayer                     copy_of{};
};

struct Link {
    Peer          peers[kNetSocketPeers];
    bool          started = false;
    bool          up = false;
    std::uint32_t told_session = 0;       // coop-catchupdrop: this copy's session a Leave last went under (SayLeaving)
    std::uint32_t closed_session = 0;     // coop-v04-closeinwait: the session the last Close ended (it takes a new one)
    std::int64_t  loaded_tick = -1;  // the host loaded save 0 on this tick (DC_NETPLAY_LOAD_AT); its next resync says so
    bool          menu_load = false; // coop-saveload: player 1 loaded a save from his menu; the next resync is its
    coop::MaybePlayer player{}; // this copy's player on the link, nobody with no netplay (coop-playerno-a3: typed, host() for player 1)
    // coop-localfix2: which player's copy sends its state for this link's catch-up (the source), the other catching up: 1,
    // the host, but the copy that stayed in a town for a merge there (CoopWorldsSendsMerge, both Hellos). Desync resyncs,
    // saves, settings and the input delay stay the host's.
    coop::PlayerNum source = coop::kHost;
    int           delay = 2; // (coop-inputdelay: was 3)
    std::int64_t  tick = 0;
    bool          stayer_merge = false; // coop-localfix2: this link is her merge (source 2), until the copies are together
    bool          floor_arrival = false; // coop-dungeonjoin: this copy arrived on the other's floor; it holds black to the lockstep
    bool          arriving = false;     // coop-houseexit: this copy arrived where the other stayed and catches up, until the lockstep
    coop::MaybePlayer arrival_walk;     // coop-arrivalfull: this link is a floor join: the arriver (the one taking the state) whose
                                        // arrival both copies play at the lockstep (coop::ArrivalWalkStart), 0 none
    coop::MaybePlayer entrance_walk;    // coop-entrwin: a join in the floor's entrance window: the walker whose own entrance both
                                        // copies play at the lockstep at its spot (coop::EntranceWalkStart), 0 none
    int           entrance_gap = -1;    // coop-entrance2 rule 3: that walker's arrival after the lead (its Hello's walk_gap), -1 none
    coop::MaybePlayer cut_word;         // coop-b4arrive: the arriver whose own arrival the merge cut (the host's link Hello's cut_walk), 0 none
    bool          floor_scene = false;  // coop-soakf7: this link is a merge in a floor's opening scene (the host's word, NetplayHello::floor_scene)
    bool          arrival_cut = false;  // and this floor join's arrival walk is that one's: played and shown on its own screen
    Slot          local[kRing];
    // coop-six wave 2: one per player (by player number - 1); players 3-6 stay at rest until their seats play.
    InputPadState synced[coop::kMaxPlayers];
    InputPadState previous[coop::kMaxPlayers];
    InputPadState routed[coop::kMaxPlayers];
    // (coop-wave2: menu_owner, menu_tick, menu_seen and held retired: player 2's claim of port 1 for retail's menu, a 2-player
    // single field, had no way left to happen: linked play is always co-op, where every player's menu is their own local one.)
    std::int64_t  sums_frame[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    std::uint32_t sums[8] = {};
    std::int64_t  last_checksum_frame = -1;
    std::uint32_t last_checksum = 0;
    std::int64_t  desync_tick = -1;
    std::int64_t  checked = 0;
    char          status[160] = "";

    // The handshake: the other copy's Hello once it has come, and whether its tick packets have
    // (it has finished its handshake, so ours need not be sent again).

    // Sessions: this copy's (new for each link), whether it plays alone listening for the other copy
    // (after the first minute, or after the link went down), the other copy's session it last linked
    // with, whether the link was refused for good (another build), and whether the copies await the
    // host's state before their checksums mean anything.
    std::uint32_t session = 0;
    bool          listening = false;
    bool          dead = false;
    bool          awaiting_sync = false;
    std::chrono::steady_clock::time_point hello_due;
    NetplayHello                          my_hello{}; // the Hello this copy linked with, sent again
    NetplayHello                          sent_hello{}; // coop-linkdir: the last Hello sent while listening (HeardHello)
    bool                                  sent_hello_set = false;
    // While listening alone: what came from the other player (datagrams, Hellos) since the last report, logged
    // every 10 s, so a join that never links says which side heard nothing.

    // Diagnostics (netplay-diag.jsonl): the clock they run on, the other copy's last send time and
    // when it came, the round trip, ticks that waited for the other copy and for how long, packets
    // sent again while waiting, and where the next line is due.
    std::chrono::steady_clock::time_point epoch;
    std::chrono::steady_clock::time_point last_receive_at{}; // this copy's last read of the socket
    // coop-r3-holdrace: when a receive pass last found the socket empty (every datagram sent before then taken). Silence is only
    // known up to it: a pass cut short (kReceivePassMs) after a slow datagram left the rest unread, however long the pass took.
    std::chrono::steady_clock::time_point heard_all_at{};
    long long                             stalls = 0;
    double                                stall_ms = 0.0;
    double                                stall_max_ms = 0.0;
    std::chrono::steady_clock::time_point diag_due;
    std::FILE                            *diag = nullptr;

    // Desync recovery: the tick the copies take the host's state at (-1 none due), the last one they
    // did (checksums from before it are not compared), the state as it travels, which pieces the
    // joiner holds, the map both copies then go to (-1 none), and how many resyncs there have been.
    std::int64_t               resync_tick = -1;
    std::int64_t               resynced_at = -1;
    std::int64_t               joined_at = -1; // coop-pilotfix: a catch-up's first lockstep tick J (its sum is not compared)
    coop::PlayerNum            joined_source = coop::kHost; // coop-fishjoin2: and whose world it was till the merge (source is the host's again from J)
    std::chrono::steady_clock::time_point resynced_clock{}; // coop-mergetime: when the last resync's state was held
    std::vector<unsigned char> resync_state;
    // coop-joinstuck: a state past one blob's pieces goes in parts of kResyncPartBytes, one after the other (Resync): the host's
    // part in flight (resync_held is its) and how many; the joiner's part arriving and whether it is the last
    std::uint32_t              resync_out_part = 0, resync_out_parts = 1;
    std::vector<unsigned char> resync_part;
    std::uint32_t              resync_in_part = 0;
    bool                       resync_in_last = false;
    std::int64_t               restart_map = -1;
    int                        restart_floor = -1; // coop-snapshot: a floor-start checkpoint's floor, for GameTakeJumpFloor (once)
    bool                       restart_own = false; // coop-debugsolo: restart_map is this copy's own way (NetplayGoToFloor/-Town), no resync
    bool                       restart_took_own = false; // coop-debugsolo: the restart NetplayTakeRestart took last was one of those
    int                        resync_target = -1; // the map the last resync sent both copies to
    bool                       state_due = false;  // TakeState waits for the mode to end
    std::uint8_t               state_why = 0;      // (coop-v04-steps: the take it is, a coop::TakeWhy: LeaveForState says it)
    // coop-stable1: the unified zone-load log ("zone:" lines, both copies). resync_cause: why the host set resync_tick
    // (ResyncCause: the code path that asked, in words, and where); it travels in ResyncHeader::cause. leave_cause and
    // leave_site: what LeaveForState logged, for the mode's end to name (ZoneModeEnded), cleared there.
    char                       resync_cause[160] = "";
    char                       leave_cause[160] = "";
    char                       leave_site[48] = "";
    bool                       leave_reset = false;
    // coop-stable1: after a resync both copies hold the lockstep through their loads (NetplayTick returns without a tick until
    // the new mode's first frame, NetplayFrameStart): the joiner's load from the title took 14 s against the host's 0.2 s
    // reload, the host's town ran 9 ticks on her inputs from the loading screen, and the clocks parted (OUT OF SYNC at tick 60,
    // a second RESET; w-town-apart p2cave 2026-10-26). The keepalive's Busy keeps the other copy waiting (kLoadWaitMs).
    bool                       load_hold = false;
    // R1 step 3 (Jep 11-26): a joiner linked at the link's start has heard the host's first tick packet (its start set, Packet::link_copies).
    // It plays no tick 0 before it: the ticks below the input delay need no other copy's pads, so player 2, linked before the host's
    // BeginStar took player 3, played tick 0 on {host, itself} (the gate of 111a5764e: OUT OF SYNC at 60 on every three-copy start).
    bool                       start_heard = false;
    int                        start_delay = 0; // coop-threefaults: (a joiner) the start set's input delay (Packet::start_delay), 0 none heard

    // Input delay: the session's first (inputs before it are released pads on both copies), the
    // least it may shrink to, whether it adapts to the round trip, the newest frame this copy has
    // given an input, the last input given, and how long the round trip has wanted less delay.
    int           first_delay = 2; // (coop-inputdelay: was 3)
    // coop-mergepads: a pair's catch-up: the player that was there first and the pad it last played apart, which goes on through the lockstep's
    // ticks before first_delay (no pad was read for them: EnterLockstep)
    coop::MaybePlayer stayer;
    InputPadState     stayer_pad{};
    int           least_delay = 2;
    int           start_hold_ms = 0; // coop-v04-firsttick: the leader's tick 0 held this long after its first packet (half the slowest trip)
    bool          adaptive = true;
    std::int64_t  newest = -1;
    InputPadState last_input;
    std::uint16_t carry = 0; // coop-inputdelay2: buttons first pressed on a tick a shrink skipped, for the next read
    int           shrink_wait = 0;
    int           script_delay = 3; // coop-loadcause: the delay the link started with (ScriptInputFor)
    std::int64_t  script_read = -1; // coop-v03pt2-g9: the furthest script frame a read gave (ScriptInputFor never goes back past it)
    std::int64_t  drop_tick = -1; // DC_NETPLAY_DROP_GROWTH: the tick whose packets are not sent
    // DC_NETPLAY_LATENCY: presses (a button down that was up) read for a frame, logged as the game gets
    // them: the tick read, the frame they are for, and when.
    struct Press {
        std::int64_t                          read_tick = -1;
        std::int64_t                          frame = -1;
        std::chrono::steady_clock::time_point at;
    };
    Press presses[16];
    // Ticks a second, between diagnostics lines.
    std::int64_t                          rate_tick = 0;
    std::chrono::steady_clock::time_point rate_at;
    double                                tick_rate = 0.0;
    int                        resyncs = 0;
    std::int64_t               resynced_status_until = -1;
    long long                  receive_cuts = 0; // passes of Receive cut at kReceivePassMs (coop-ws5left)
    std::chrono::steady_clock::time_point receive_cut_said; // the last "receive pass cut" line

    // coop-six wave 3 (T5, the star): the copy set is the membership schedule's (netplay_members.cpp, R1). relayed: a joiner's ring of
    // every other joiner's pads (by player - 1), as the host relays their tick packets; a host's are its peers' own remote rings.
    // coop-stayer36b (step 3): the pair partner for the link's life (NetplayPairPartner): its other end at the pair's link (Begin), a star
    // joiner's from the host's state set (NetplayPairPartnerTake); 2 unless another player linked first
    coop::PlayerNum pair_partner = FirstJoinerSeat(); // pair: before any link, the seat a host's first joiner takes
    Slot          relayed[coop::kMaxPlayers][kRing];
    NetplayHello  begun_by{};   // the Hello this link began with,
    bool          met = false;  // and whether it led into a group player 1 is not in (HostlessFromHere)
    NetplayHello  star_hello{}; // the host: the Hello it linked its joiners past the first with (BeginStar)
    double        relay_rtt_ms = 0.0; // a joiner: the host's word (Packet::relay_rtt_ms), the leg its pads take on to the others
    // coop-six wave 4 (4b): the group table (Packet::group_of): each player's group's leader (player - 1; 0 not in the session).
    // The host makes it (GroupsMake), a joiner takes it from each of the host's tick packets (TakeGroups).
    std::uint8_t  group_of[coop::kMaxPlayers] = {};
    bool          groups_heard = false; // this copy's table made from its schedule on this link (said once)
    std::uint8_t  catch_copies = 0;     // R1 step 7: a pair catch-up's set from its J: the link's own (Begin's), kept as the catch-up empties it
    int           begun_delay = 2; // coop-joindelay: the input delay this link began at, alike on both copies (the leader's Hello)
    int           join_delay = 0; // coop-joinresend: this copy's input delay as it joins a running group (its join's command; 0 none)
    std::int64_t  live_from[coop::kMaxPlayers] = {}; // coop-six wave 4 (4f): Packet::live_from, the host's (a joiner takes it)
    std::chrono::steady_clock::time_point joined_ms[coop::kMaxPlayers] = {}; // coop-neverwait: when each one's join was played here (JoinRoomOver)
    std::int64_t  leaver_rest[coop::kMaxPlayers] = {}; // coop-gatedesync: the tick a split's leaver plays at rest on every copy (0 none)
    coop::MaybePlayer last_partner;  // the host: the player it last linked with as the pair's (Begin)
    std::chrono::steady_clock::time_point partner_heard[kNetSocketPeers] = {}; // the host with no link: each peer's last Hello (LinkPartnerFromAnyPeer)
    bool          wan_shown = false;   // the waiting line shows the internet address (Listen)
    bool          lan_checked = false; // a join by code: whether the host is on this network was looked at (Listen)
    std::uint8_t  star_left = 0; // coop-six wave 4 (4g): the host: the joiners a split took out of its lockstep (4e), till they are in it again
    std::int64_t  sums_from[coop::kMaxPlayers] = {}; // onepath H6: the host: the first tick whose sum of each player is this lockstep's (its J)
    // coop-six wave 4 (the host-less group, H1): the joiners that stayed one group when player 1 left it (bit player - 1), every copy alike from
    // the split's tick: their own lockstep (its own copy set, tick and checksum compares, led by its lowest player), the host relaying it,
    // never playing it. 0 none.
    std::uint8_t  hostless = 0;
    // coop-zonegroups (Jep 12-03: each zone with players is one group): the host relays several such groups: hostless is every player in one,
    // and this the group each was last in (player - 1). Read by HostlessGroupOf alone, which drops whoever left hostless.
    std::uint8_t  zone_group[coop::kMaxPlayers] = {};
    coop::MaybePlayer pair_lead; // the host: the leader of the group his pair layer talks with (NetplayHostlessLeader)
    coop::MaybePlayer served_by[coop::kMaxPlayers]; // coop-zonegroups: the host: the player whose group each joins, apart from him (NetplayMeet)
    std::uint8_t  meet_copies = 0; // coop-zonegroups: (a joiner) the two players of the merge this link began for, player 1 in neither's game (kMeet)
    std::uint8_t  said_copies[coop::kMaxPlayers] = {}; // the host: the copies each joiner's own lockstep plays with, its last tick packet's word
    // coop-groupsres: the host that took its host-less group's state: the tick the group's command taking it back in names (its J), -1 none
    std::int64_t  hostless_back_at = -1;
    std::uint32_t hostless_held[coop::kMaxPlayers][kChunks / 32] = {}; // (H2: the leader's resync: each member's pieces held, by player)
};
extern Link g_link;
// R1 (debug/notes/r1-design.md): the lockstep's membership schedule (netplay_members.cpp), the one store of the copy set: the players
// whose copies play in the lockstep (bit player - 1; this copy and its peer on a two-player link) and the changes due, each from its tick.
// A join or a drop is the source's command kCmdMembers (steps 2-3); a split the step's own; a host-less member gone the host's stamped word
// (HostlessOutHeard: out past the last frame of it the host relayed).
std::uint8_t MembersNow();        // the set in force
void LeaverRestForget(); // coop-leaverrest: this copy's link tick starts to count anew or goes over to another group's: no rest tick of the old count holds
std::int64_t MembersSince();      // ... the tick it holds from
std::uint8_t MembersNext();       // the first change due (MembersNextFrom() >= 0)
std::int64_t MembersNextFrom();   // ... its tick, -1 none due
std::uint8_t MembersLatest();     // the first change due, else the set in force
std::uint8_t MembersNowAndNext(); // the set in force and the first change due together
extern std::int64_t g_test_split_tick; // (tests: the last star split's tick on this copy)
// R1 (Jep 11-27): each set's how, a part of the schedule (recorded, summed): the players a join's command brought in (bits 0-5), a pair's
// catch-up's J (kHowPair), by a snapshot (kHowSnap). The reads of "how did this link come up" ask the set at the tick (MembersHowAt).
enum : std::uint8_t { kHowPlayers = 0x3F, kHowPair = 0x40, kHowSnap = 0x80 };
COOP_BITS_APART("a set's how", kHowPlayers, kHowPair, kHowSnap);
// coop-v04-flagbits: kCmdMembers' words, each one block with its check (coop_bits.hpp). a = the players in (kMembersCopies). b = the players
// out, a joiner's first input delay and the player whose own pads start. c has three forms, told apart by a and b: a join's (an own player
// and players in: the ticks till its own pads and its lobby pick), a live word's (an own player, nobody in or out: a whole tick, no bits)
// and an out command's (no own player: its bits). A join's pick field holds an out command's catch-up bit, so each form's reader asks the
// own player first (MembersCommandApply).
constexpr int kMembersDelayShift = 6, kMembersOwnShift = 12, kOwnPickShift = 28;
enum : std::uint16_t { kMembersCopies = 0x3F, kMembersDelay = 63 << kMembersDelayShift, kMembersOwn = 7 << kMembersOwnShift };
COOP_BITS_APART("kCmdMembers' b", kMembersCopies, kMembersDelay, kMembersOwn);
enum : std::uint32_t {
    kOwnAfter = 0x0FFFFFFF,          // a join's: how many ticks after the change its player's own pads start
    kOwnPick = 7u << kOwnPickShift,  // a join's (coop-bodyload): the joiner's lobby pick (the member + 1, 0 none), so its body loads once, as that member
    kCatchUpOut = 0x40000000u,       // an out command's (coop-catchupone, below)
    kOutApart = 0x80000000u,         // an out command's (coop-hostsilent, below)
    kOutGone = 0x20000000u,          // an out command's (coop-stardropnotice: its player is gone from the game, named on every stayer)
    kOutLeft = 0x10000000u,          // an out command's, with kOutGone: its own copy said so (its Leave), not a drop
};
COOP_BITS_APART("kCmdMembers' c in a join's command", kOwnAfter, kOwnPick);
COOP_BITS_APART("kCmdMembers' c in an out command", kCatchUpOut, kOutApart, kOutGone, kOutLeft);

std::uint8_t MembersHowAt(std::int64_t tick);
// A pair's catch-up's ticks both copies step alike (no lockstep: the empty set, its how kHowPair and the sender's player): the sender's from
// its state set's take (or the catch-up's start with none), the taker's as it replays them (from the set's tick, or tick 0 with none).
void MembersAlikeFrom(std::int64_t from, coop::PlayerNum sender, const char *why);
struct MembersEntry {
    std::int64_t first;  // from
    std::uint8_t second; // the copies
    std::uint8_t how;
};
void         MembersChange(std::uint8_t copies, std::int64_t from, std::uint8_t how = 0); // a whole set from a tick (those it takes out are out of later changes too)
void         MembersMove(std::uint8_t in, std::uint8_t out, std::int64_t from, std::uint8_t how = 0); // players in and out from a tick, later changes alike
void         MembersBegin(std::uint8_t copies); // a link's start: its own set from tick 0
void         MembersForgetDue();                // a link's start: nothing due
void         MembersAddNow(coop::PlayerNum player);
void         MembersTakeRecorded(const std::vector<MembersEntry> &entries, std::int64_t at);
std::vector<MembersEntry> MembersEntries();
void          CopySetTake(std::vector<unsigned char> &out, std::int64_t at); // R2 registry: the copy set block (netplay_members.cpp)
void          CopySetPut(const unsigned char *data, std::size_t size, std::int64_t at);
std::uint32_t CopySetSum();
void MembersRecorded(const CatchRef &cx, const std::int32_t value[5]); // a star join's recorded kWhatHostCopies, on the joiner
bool MembersOutQueued(coop::PlayerNum player);                // R1: a kCmdMembers taking player out waits in this copy's queue
// kCmdMembers (step 2): the lockstep source's queue of them (taken before its player's own commands, one a frame), the command for a
// player's join (in from the next tick, its own pads that many ticks on), and its application on every copy.
void       MembersCommandQueue(const NetCommand &command);
void       MembersCommandsForget(); // a link's start: none waits
bool       MembersCommandQueued();
bool       MembersCommandTake(NetCommand &command);
NetCommand MembersJoinCommand(coop::PlayerNum player, std::int64_t own_after, int delay = 0, int pick = -1);
std::int64_t MembersOwnAfter(const NetCommand &command); // a join's: its player's own pads start that many ticks after J
void       JoinPickApply(const CatchRef &cx, coop::PlayerNum from, int player, int member, std::int64_t tick); // a joiner's lobby pick, the host's word, on its tick
NetCommand MembersLiveCommand(coop::PlayerNum player, std::int64_t first); // coop-joinresend
bool       MembersLiveOnly(const NetCommand &command);
// apart (coop-hostsilent): the player's copy plays on apart (StarDrop's apart): every stayer syncs with it as a split's leaver on the command's tick.
// gone (coop-stardropnotice): the player is gone from the game (StarDrop's drop, close or quit): every stayer names it on the command's tick;
// left: its own copy said so (its Leave).
NetCommand MembersOutCommand(coop::PlayerNum player, bool apart = false, bool gone = false, bool left = false);
// coop-catchupone (v0.4 item 4): the leader's word that player's copy differs: out of the lockstep from the next tick on every copy, not gone (its
// seat, member and body kept); its own copy goes apart and comes back by a star join (the group plays on). Due: this copy's own player was named.
NetCommand MembersCatchUpCommand(coop::PlayerNum player);
bool       MembersCatchUpApartDue(bool take);
void       HoldDropPlaced(coop::PlayerNum player, std::int64_t release); // (netplay_hold.cpp: a drop's command went on frame release - 1)
extern std::int64_t g_relayed_newest[coop::kMaxPlayers];
void                RelayNewestReset(); // coop-relaythread: g_relayed_newest and the reader's own, -1 (a new link)
void                RelayNewestFold();  // coop-relaythread: the reader's relayed frames into g_relayed_newest (Receive)
void                RelayPlanPublish(); // coop-relaythread: the relay plan the socket reader relays tick packets by (netplay_wire.cpp)
void       MembersCommandApply(const CatchRef &cx, PeerIx px, coop::PlayerNum player, const NetCommand &command, std::int64_t tick);
Peer &LinkPeer(PeerIx px);
// coop-giveupleave (landing v04t16's lone hubload row, PC-02 12-09: the host gave up player 3's join as it went apart, player 3's copy took the
// give-up for player 1's Leave and the split window closed with player 1's game still playing): the other copy's own word that its player is gone
// (its game closed, its Quit Game, its run's end). A given-up catch-up and a player gone on (kLeaveGaveUp, kLeaveWentOn) ride the Leave's
// datagram and set peer_left too: that link is over, its player is not. DC_NETPLAY_MUTATE=gave_up_as_leave (twin): any Leave word, as before.
inline bool PeerSaidLeave(const Peer &peer) {
    return peer.peer_left && (!peer.peer_gave_up || NetplayMutated("gave_up_as_leave"));
}
} // namespace netplay_internal
namespace {
static_assert(kNetSocketPeers == coop::kMaxPlayers - 1, "a peer per other player");
static_assert(coop::kPlayerNoMax == coop::kMaxPlayers, "player_no.hpp's Players() is every player");
} // namespace
namespace netplay_internal {

// coop-six wave 3 (T5, the star): a player's bit in a set of copies (bit player - 1).
// (coop-playerno-a3 slice 2: no int form: a bit for "player 0" or "player 7" shifted by -1 or past the byte)
constexpr std::uint8_t CopyBit(coop::PlayerNum player) {
    return (std::uint8_t) (1u << player.slot());
}
constexpr std::uint8_t CopyBit(coop::MaybePlayer player) { // (nobody: no bit)
    return player.has() ? (std::uint8_t) (1u << player.get().slot()) : (std::uint8_t) 0;
}
int PeerOfPlayer(coop::MaybePlayer player); // (coop-playerno-a3: by its Hello's player, never a slot's guess; -1 for nobody)

bool StarJoinerAllowed(coop::MaybePlayer player); // (below, with ReceiveNext; nobody: false)
void GroupsMake(std::uint8_t copies, std::uint8_t out[coop::kMaxPlayers]); // coop-six wave 4 (4b, below)
bool Leads();
void GroupsSet(const std::uint8_t group_of[coop::kMaxPlayers], const char *whose);
std::string GroupsTextOf(const std::uint8_t group_of[coop::kMaxPlayers]); // "led by 1: 1 2; ..." (netplay_wire.cpp)

coop::MaybePlayer LinkPeerPlayer(PeerIx px); // the link's peer's player (its Hello's), nobody for an unnamed peer
coop::MaybePlayer CatcherPlayer(PeerIx px);

InputPadState Neutral();
bool          SeatsOn(); // coop-six wave 2b (below, beside Send)
extern bool          g_sum_without_seats;
std::uint32_t SeatsHash();
bool          StarCopiesAt(std::int64_t tick); // coop-six wave 3 (below)
std::uint8_t  CopiesAt(std::int64_t tick);     // (below)
std::uint8_t  CopiesWere(std::int64_t tick);   // DCO-733: as CopiesAt, a tick before the set in force too (netplay_members.cpp)

// coop-v04-roster (design A, debug\scratch\v04\membership.md): the players whose copies stepped in this copy's lockstep at one tick, the one
// membership a judgment over "the other players" reads (whose sum is weighed, who leads, who catches up). Made only by RosterAt, RosterNowOrNext or RosterHostless (the schedule
// with its past sets, alike on every copy of the lockstep); a judge takes it as an argument and never builds one from a mask, a peer, a role
// or a partner (rosterlint.py refuses the raw reads in the judges rosterlint.txt names).
class Roster {
  public:
    std::int64_t tick() const {
        return at;
    }
    bool has(coop::PlayerNum player) const {
        return (set & CopyBit(player)) != 0;
    }
    bool has(coop::MaybePlayer player) const {
        return (set & CopyBit(player)) != 0;
    }
    bool empty() const {
        return set == 0;
    }
    int count() const {
        int n = 0;

        for (const coop::PlayerNum p : coop::Players()) {
            n += has(p) ? 1 : 0;
        }
        return n;
    }
    coop::MaybePlayer leader() const { // the lowest member (D2: the group's lowest player leads), nobody for an empty set
        for (const coop::PlayerNum p : coop::Players()) {
            if (has(p)) {
                return p;
            }
        }
        return {};
    }
    std::uint8_t bits() const { // (the log and the wire only: a judge asks has())
        return set;
    }

  private:
    Roster(std::int64_t tick, std::uint8_t copies) : at(tick), set(copies) {}
    friend Roster RosterAt(std::int64_t tick);
    friend Roster RosterNowOrNext();
    friend Roster RosterHostless();

    std::int64_t at;
    std::uint8_t set;
};
Roster RosterAt(std::int64_t tick); // (netplay_members.cpp) CopiesWere's set, the tick kept with it
Roster RosterNowOrNext(); // (netplay_members.cpp) the members in force with the first change due (MembersNowAndNext's set), this link tick
Roster RosterHostless();  // (netplay_members.cpp) the host-less group the host relays (g_link.hostless), this link tick
std::uint8_t  MembersGone();                   // coop-starleave: the players out by a members command (a leave, a drop, a quit), not back
void          MembersGoneTake(std::uint8_t gone); // coop-starleave: a star joiner's, the group's with the town's state set
void LinkPadsRest(bool routed);
bool SendsState(const CatchRef &cx);
bool TakesState(const CatchRef &cx);
bool SourceIsJoiner();
int SourceLane();
const InputPadState &SoloPadAt(const CatchRef &cx, std::int64_t tick, int lane); // coop-mergepads: cx's recording's pad of a tick (at rest past its end)

// coop-p2skin: NetplayHoldsJoinFrame's state: the tick the first state of the host was taken at (-1 not yet), and the
// ticks held and shown before it, logged once.
struct JoinHold {
    std::int64_t state_tick = -1;
    int          held = 0;
    int          shown = 0;
    bool         said = false;
};
extern JoinHold g_join_hold;
void JoinStateTaken(std::int64_t tick);

// Option B (game.netplay_catchup): the host playing alone takes a checkpoint each time one of its own modes ends for a
// town or a dungeon (its state then, inside the loading screen it shows anyway, so nothing on screen changes), and from
// the first tick in the new place routes its pads through the link's path, recording them and a checksum each second,
// so a joiner can later take the checkpoint and replay the pads to the host's tick instead of both reloading. Step 1:
// the recorder, the checkpoint, and DC_NETPLAY_REPLAY=<file>, a copy that takes a recording's checkpoint and pads alone
// and says whether its checksums match (catchup.ps1). Pad 2 is neutral while alone.
struct Solo {
    bool                       on = false;   // pads routed (recorded or replayed) from tick 0
    bool                       due = false;  // a checkpoint taken: tick 0 is the first tick in the new place
    bool                       left = false; // replay: this copy left for the recording's checkpoint
    bool                       replay = false;
    bool                       replay_done = false;
    // coop-swapmove (Jep's v0.3 playtest 12-05: "P2 is able to move around with both halves of the waiting to swap prompt"): a taker's replay
    // spent at its lockstep's J. Its due and replay stay set past it (only a new checkpoint, Solo{}, clears them), so "a replay due" read on
    // and on: apart later, the copy's own questions never held its player, nor its clock. (The host's replay is cleared there whole.)
    bool                       spent = false;
    std::vector<unsigned char> checkpoint;
    std::vector<InputPadState> pads;  // two a tick, from the checkpoint's tick on
    // coop-six wave 4 (4g): a star join's recording, the rest of the group's lanes: players 3 to 6, four a tick beside pads (empty: none, a
    // pair's catch-up or a host without them). The group plays on through the join: a player past 2 that moves in it moves in the replay too.
    std::vector<InputPadState> more;
    // coop-questionhold: a tick each, whether the recording copy's own player had a question up on it (NetplayQuestionHolds)
    std::vector<std::uint8_t>  asked;
    // coop-fishjoin2: a tick each, whether the recording copy stepped it apart (1) or alone (0); 2 not carried (NetplayRecordedApart)
    std::vector<std::uint8_t>  apart;
    std::vector<std::int64_t>  sum_ticks;
    std::vector<std::uint32_t> sums;
    std::size_t                next_sum = 0; // replay: the recorded checksum to compare next
    int                        matched = 0;
    std::int64_t               parted = -1;
    // coop-worlds: player 2's progress from apart the host applied while it recorded, each with the tick it came before
    // (NetplayCatchupDelta); the joiner's replay applies each on its tick, so both copies hold it from there on.
    struct Delta {
        std::int64_t tick;
        std::int32_t value[5];
    };
    std::vector<Delta> deltas;
    std::size_t        next_delta = 0;
    bool               place = false; // coop-bldgsnap: the checkpoint is a place checkpoint (Checkpoint's place): snapshot only
};

// coop-replaysums (rca-1125.md step 1): the host's checksums of the group's ticks a star join's recording carries (a delta of this kind on
// the tick: [1] the sum, [2-4] its stage parts), kept by the joiner's replay for its own sum of the tick.
constexpr std::int32_t kWhatHostSum = 0x53554D53;      // "SMUS"
constexpr std::int32_t kWhatHostSumParts = 0x50554D53; // "SMUP": [1] the seats' part, [2] the town's modes, [3] the menus' bits, [4] the presentation
// coop-replayseats (rca-1125 A, step 2): the host's copy set from a tick on ([1] the set), recorded whenever it changes while a star join
// records (and at the recording's first tick): the joiner's replay plays the players the group played, tick by tick
constexpr std::int32_t kWhatHostCopies = 0x50434F43; // "COCP"
// coop-replayseats: stage 1's parts beside a host's sum: [1] the first carried part's index (or -1: [2] rand, [3] task | view << 8 | event
// mode << 16), [2-4] three carried parts' hashes from it
constexpr std::int32_t kWhatHostStage1 = 0x31534753; // "SGS1"
struct HostSum {
    std::int64_t  tick;
    std::uint32_t sum;
    std::uint32_t stages[3];
    std::uint32_t parts[4] = {};
    bool          has_parts = false;
    std::uint32_t carried[18] = {}; // (coop-replayseats: stage 1's carried parts, the host's)
    std::uint32_t rand = 0, modes = 0;
    bool          has_stage1 = false;
};
extern std::vector<HostSum> g_host_sums;
extern std::int64_t         g_host_sum_command_at;
extern bool                 g_host_sum_parted;
extern bool                 g_host_sum_said;
void TakerDropsSolo();

// Steps 2 and 3, a join by catch-up: a host linked while it records (see Solo) plays on alone and sends the joiner its
// checkpoint and its pads since, in blobs; the joiner leaves for the checkpoint and replays them as fast as it can,
// saying how far it is (Caught). Each time it has replayed all it holds the host sends the pads since; once it is
// within kJoinGapTicks, that blob is the last and names tick J, where the host starts the lockstep and the joiner,
// replayed to J, does too. The host is never reloaded; until it has a checkpoint a join keeps the quiet resync.
constexpr std::uint32_t kCatchBit = 0x80000000u;   // a Chunk's or Ack's tick with it: a catch-up blob's id
constexpr std::uint32_t kCaughtMagic = 0x44435543; // "CUCD": the joiner replayed to a tick (a Busy, unused the tick)
// coop-b4arrive: "ENCD": the joiner's own arrival as far as its screen showed it before the state set landed (a Busy, unused the
// record's ticks: coop::ArrivalOwnShown), said with each kCaughtMagic; the host's word of it rides the last blob (NetplayEntranceFrom).
constexpr std::uint32_t kEntranceShownMagic = 0x44434E45;
constexpr int           kJoinGapTicks = 90;
// coop-lockgap: her merge's tight gap (coop-localfix2, below). At 2 he trailed her by ~4 ticks through many 2-tick blobs,
// 180-400 ms of his black; at 8 her copy waits at most on his last 8 replay ticks (~10 ms). Roll back: 2.
// DC_NETPLAY_TEST_STAYER_GAP=N tries another (2: the old way). DC_NETPLAY_MUTATE=stayer_gap_0 (twin): no gap and no
// floor of the link's delay, so her merge closes only by the 8 s fallback (the old 2 missed only a word 4 behind, 2 runs in 3).
constexpr int           kStayerGapTicks = 8;
// coop-inlinetwin: in her merge his word also goes as he plays her newest pads (within this many ticks of the last he
// holds: the last one, the tick before he would wait), not only out of pads: caught up within a frame or two of the
// apply, he played her 2-tick blobs as they came at frame pace and never ran out, so no word came and her close waited 30.7 s (l-local-play-houseout-seamless~inlineshots
// alone, 2026-11-02: "his word -1" 922 times). This closes every replay that reaches her newest pads: one 2+ ticks behind
// them plays unthrottled (NetplayCatchingUp) and gains, and only one caught up (1 behind) plays at frame pace; a PC that
// cannot replay faster than her pace never closes cheaply in any scheme (her wide gap would wait on its last 90 ticks). A
// keep-alive back after kStayerTightMs (coop-inlinetwin, dropped in coop-sendstop) covered no other case: under -Jobs 2 it
// went 180-250 behind from a slow replay that was gaining, closed her at the wide gap on his last 90 ticks (a 408 ms frame on
// her screen) and counted 108 blobs in lockgap's check, where this word closed it at the tight gap a moment later.
constexpr int           kEdgeWordTicks = 1;
// coop-reds2 (the replay that never closes: Jep 11-10, option A of reds2's report): a joiner whose replay is not gaining on
// the sender (a slow PC, or replayed ticks dearer than live ones: l-local-play-houseout-hertalk's log lines on PC-02, 39 ticks
// a second against her 60) never reached her newest pads, so no word came and the close never came: black for good. He now
// measures his lag (her newest pads he holds less his replay tick) over kFallbackWindowMs; when at that window's gain it would
// not be within kFallbackGapTicks in kFallbackCloseMs, he asks for a fresh state set (kRestartMagic) and from then on says his
// tick every 50 ms. The sender takes a whole fresh set at its tick S and sends it on the same blobs; he replays on through the
// transfer, puts it back at a frame start, and goes on from S. Once his word reaches S the sender closes within
// kFallbackGapTicks, asking again if he falls behind again.
// KNOWN EXCEPTION to Jep's merge-no-wait rule, his choice for this release: in that close the sender waits once on his last
// ticks (at most kFallbackGapTicks of his replay, some 0.3-0.5 s on a slow PC), and only in the fallback. The planned removal
// of that wait (his first pads Neutral through his arrival's black, his input delay stepping down after) is in
// debug\scratch\reds2\report.md. Per joiner: the state lives in the catch-up (Catch), one per link.
constexpr std::uint32_t kRestartMagic = 0x44435352; // "RSCD": the joiner asks for a fresh state set (a Busy, unused his tick)
// coop-six wave 3 (T10, the queue): "QWCD": the host to a joiner past player 2 whose Hello came while the game runs: wait (a Busy,
// unused the player told). Joining a running game by catch-up comes with wave 4's per-group join (six-players.md); until then a
// third copy waits, told so, as long as it takes (requests-no-expiry: no timeout), and takes part from the host's next first link.
constexpr std::uint32_t kStarWaitMagic = 0x44435751;
constexpr std::uint32_t kHostlessOutMagic = 0x44434858; // coop-six wave 4 (the host-less group, H4): the host's word to its members: player
                                                        // `unused` is out of their group (a Busy's layout)
constexpr int           kFallbackWindowMs = 1000;
constexpr int           kFallbackCloseMs = 4000;
constexpr int           kFallbackGapTicks = 30;
constexpr int           kStayerTightMs = 8000; // her close's tight gap lasts this long, then the usual gap

struct Catch {
    bool                                  active = false; // under way, until the lockstep starts
    std::int64_t                          place = -1;     // coop-zonegroups: the sender's place as the link began (CoopWorldsPlaceWord)
    bool                                  walk_wait = false; // coop-pt1106-lockup: in the checkpoint's place, plays on to its landing
    std::chrono::steady_clock::time_point walk_wait_said{};  // coop-pt1106-lockup: the wait's last "still" line
    std::int64_t                          join_tick = -1; // J, once the last blob names it
    std::int64_t                          test_close_at = -1; // coop-catchuprace (tests): close on this tick (a delta's)
    std::chrono::steady_clock::time_point heard{};        // the other copy's last packet
    std::chrono::steady_clock::time_point said{};         // the joiner's last Caught
    std::chrono::steady_clock::time_point began{};        // coop-catchupdrop: as it began on this copy (the give-up hook's)
    std::chrono::steady_clock::time_point piece_at{};     // coop-catchupdrop: the joiner's last piece of it (NetplayCatchMoving)
    std::chrono::steady_clock::time_point replay_began{}; // the joiner's tick 0
    std::chrono::steady_clock::time_point closing_from{}; // coop-localfix2: the sender's first blob of pads after the state set
    // coop-shotthread (the load-side lockgap): where the joiner's replay time goes, said at the lockstep: the wait for her
    // next pads (and how many waits) and the rest of each frame outside the netplay tick (the game's own tick, any drawing).
    double                                replay_wait_ms = 0.0, replay_rest_ms = 0.0;
    long                                  replay_waits = 0, replay_ticks = 0;
    // coop-replaywork (therefirst, 2026-11-03: the replay's 5 ms a tick went red at 5.4 and 6.7 with 18 copies on the PC, the work
    // unchanged): the work the replay's cost check stands for, counted, not timed: the shot lines said on the game thread while it
    // replays (each a write to the harness's pipe) and the frames read back from the screen while it replays (each a render and a
    // readback). Both are 0 and at most 1 with the replay's holds (coop-shotthread, coop-joinlate); DC_NETPLAY_MUTATE=shots_inline
    // brings them back.
    long                                  replay_lines_said = 0, replay_readbacks = 0;
    std::chrono::steady_clock::time_point replay_left{};
    std::chrono::steady_clock::time_point edge_at{}; // coop-sendstop: when he first played her newest pads (kEdgeWordTicks)
    // The host: the blob in flight and the pieces the joiner holds, the pads sent so far, the joiner's last report.
    std::uint32_t                         out_id = 0;
    bool                                  acked = false; // coop-joinpieces: a piece of this join was acknowledged: the other copy has the word of it
    std::uint16_t                         out_mark = 0; // coop-joinpieces: this join's mark, on every piece of it (JoinMark)
    std::vector<unsigned char>            out;
    std::uint32_t                         out_held[kChunks / 32] = {};
    // coop-pagediff: when the blob in flight was all held (its "went in" time ends there, not when the next blob begins: the
    // page list's next blob waits on the taker's landing)
    std::chrono::steady_clock::time_point out_held_at{};
    PieceSender                           out_pieces;
    std::deque<std::shared_ptr<FlightBlob>> flight; // coop-resendrtt: the blobs before it still in flight, oldest first
    bool                                  out_flown = false; // and the blob before it went there unheld (its line is said once it is held)
    bool                                  lossy = false; // and a blob of it went with pieces again or a back-off: the rest go one at a time
    bool                                  clean = false; // and one went all held with none again: the path is known clean, blobs may go together
    // coop-joinstuck: a blob past one blob's pieces (kChunks: the checkpoint with the host's save slots, 2.19 MB with Jep's 24) goes
    // in parts of kBlobPartMark, one blob each (CatchBlobPart): the whole, and the part in flight of how many
    std::vector<unsigned char>            out_whole;
    std::size_t                           out_part = 0, out_parts = 0;
    std::int64_t                          sent_to = 0;
    std::size_t                           deltas_sent = 0; // player 2's changes from apart the blobs so far carried
    std::vector<unsigned char>            join_save;       // the joiner: the host's town Georama at J, from the last blob
    std::vector<unsigned char>            join_items;      // the joiner: the ids of the host's lists at J, with join_save (coop-arrivaldesync)
    int                                   join_town = -1;  // ... and its town
    // coop-joinlobby: the joiner's pick (member, profile, its bag), carried by the last blob; both copies give it at J
    bool                                  pick_set = false;
    int                                   pick_member = -1;
    std::string                           pick_name;
    std::vector<unsigned char>            pick_bag;
    // coop-b4arrive: the joiner's own arrival as its screen showed it before the state set landed (record ticks; the joiner's own
    // count, the host's as she said it; -1 none), and the last blob's word of where both copies go on with it at J (-1 none)
    int                                   entrance_shown = -1;
    int                                   entrance_from = -1;
    // coop-p2tick (l-lobby-join-card's OUT OF SYNC at tick 60): the sender's word with the last blob that its copy is apart
    // at J, so this catch-up ends in a worlds merge placed at J+1; both copies leave J and J+1 out of the compare by it
    bool                                  join_merge = false;
    // coop-onesender: the sender's word with the last blob: the joiner is at rest from J till it is heard playing, as one joining a group
    bool                                  joiner_rests = false;
    std::int64_t                          test_late_from = -1; // (a test hook's: TestStartLate)
    std::chrono::steady_clock::time_point hello_at{}; // coop-onesender: the link's Hello last said again (ServeArriver)
    std::int64_t                          caught = -1;
    // coop-six wave 4 (4f): a star join's last blob (both lanes, StarJoinServe): J (R1 step 2: the set at J is the replay's own)
    std::int64_t                          star_join_at = -1; // coop-six6 (C3): J, from the last blob (NetplaySeatPlays: this copy's own body from J)
    std::int64_t                          star_press = -1; // coop-presshook: the host's menu-press clock start (DC_COOP_MENUPRESS), -1 none
    std::int64_t                          star_press_lockstep = -1; // coop-jointick: the host's press clock's lockstep start, -1 none
    bool                                  star_lanes_said = false; // coop-six wave 4 (4g): the joiner said its blobs' lane count
    bool                                  star_join = false; // the joiner: its blobs are a star join's (both lanes: player 2 plays in them)
    // The joiner: the blob arriving, the last whole one (ids from 1), the pads held so far.
    std::uint32_t                         in_id = 0;
    std::uint32_t                         in_done = 0;
    std::uint16_t                         in_mark = 0; // coop-joinpieces: the mark of the join these blobs are of (its first piece's)
    std::uint16_t                         past_mark = 0; // ... and the last one's this copy took on this link: it is over
    std::uint32_t                         in_session = 0, past_session = 0; // ... and the sessions their pieces named (a sender started again counts anew)
    std::vector<unsigned char>            in;
    std::vector<unsigned char>            in_whole;       // coop-joinstuck: a parted blob's parts so far (CatchTake)
    std::size_t                           in_whole_parts = 0;
    bool                                  refused = false; // coop-badpackets: a blob did not read: given up (CatchLost)
    std::uint32_t                         in_held[kChunks / 32] = {};
    std::uint32_t                         in_pieces = 0; // coop-steamceiling: the pieces of the blob arriving that came (coop-ackbatch counts them too),
    std::uint32_t                         in_again = 0;  // ... and of those, ones already held (late, not lost)
    std::uint32_t                         in_acks = 0;
    std::uint32_t                         acks_told = 0; // ... last told for this blob
    std::int64_t                          have_to = 0;
    bool                                  building_door = false; // coop-housemerge: in by the host's door (once)
    bool                                  land_here = false;     // coop-snapjoin: in the checkpoint's place already (InCheckpointZone)
    // coop-reds2 (kRestartMagic): the joiner's lag window and asks; the sender's fresh sets and the last one's tick.
    std::chrono::steady_clock::time_point lag_from{};
    std::int64_t                          lag_at_from = -1;
    int                                   restarts_asked = 0;
    bool                                  restart_waiting = false;
    int                                   restarts = 0;
    std::int64_t                          restart_tick = -1;
    bool                                  restart_ask = false;    // coop-v04-answered: (the sender) the joiner's ask, held till it can be taken
    std::int64_t                          restart_ask_tick = -1;  // ... his tick as he asked
    std::uint32_t                         restart_ask_player = 0; // ... his player (the wire's number, for the line)
};

// coop-reds2: the sender's waits on the other copy's pads over the first ticks after its catch-up's close (its one wait in
// a fallback close, kFallbackGapTicks), said once.
struct CloseWatch {
    int    left = 0;
    bool   fallback = false;
    double longest = 0.0, total = 0.0;
};
extern CloseWatch g_close_watch;

// coop-six wave 4 (4f, below with StarJoinServe): a joiner past player 2 joining a running group by a catch-up of its own.
bool StarJoinWant(const CatchRef &cx, PeerIx px, int from);
void StarJoinRecord(std::int64_t tick);
void StarJoinServe(PeerIx px);
void StarJoinWaitServe(std::int64_t tick); // coop-joinresend: and while this copy waits for a tick's pads
int  JoinRoom(); // coop-neverwait: the ticks past its J in which a joiner may start
bool JoinRoomOver(coop::PlayerNum player); // coop-neverwait: ... and they went by on the clock too
bool JoinNotLevel(coop::PlayerNum player, std::int64_t tick); // coop-neverwait: it never started, or is far behind still
void StarJoinsSayGaveUp();
void StarJoinsForget();
void StarJoinsRestartForHostLeave(const char *how = "left its group"); // coop-joinreroute (coop-replayown: and its copy going apart)
void StarJoinFrameStart();
int  JoinFirstDelay(const CatchRef &cx);
bool LoneJoinRests(const CatchRef &cx); // coop-onesender: this copy came to a player alone and its pads don't count yet
void LoneJoinLive(coop::PlayerNum joiner, std::int64_t join, bool sends); // coop-onesender
void StarJoinRecordCommand(coop::PlayerNum player, const NetCommand &command, std::int64_t tick);
// coop-peerargs: the catch-up a datagram from peer `from` goes to: its star join's while one is served (its words go to its own catch-up), else own
CatchRef StarJoinCatch(int from, const CatchRef &own);
extern int   g_catches_begun;
extern std::int64_t g_tick0_made_up;

// coop-snapshot stage 4 (DC_NETPLAY_SNAPSHOT=1 on the host): a catch-up join sends the
// checkpoint alone, then the host's state set as taken on a quiet frame start at tick S (Snap::tick), in parts of at most
// one blob each (from kSnapMark, to the part, join the count), then the pads from S on. The joiner takes the checkpoint,
// lands as today, puts the state back at a frame start, sets its tick to S and replays from there. A refused apply asks
// the host for the pads from tick 0 instead (kSnapRefusedMagic), the catch-up as before.
constexpr std::uint32_t kSnapMark = 0xFFFFFFFEu;
constexpr std::uint32_t kSnapRefusedMagic = 0x44435253 ^ 0x00FF0000; // "SRCD" with a bit flipped: a Busy from the joiner
// coop-floorjoin2: the first blob's join word when the host's state set follows the checkpoint (CatchHostTick), so the joiner
// knows before it lands that what it plays until tick S is thrown away (NetplayFloorStarted skips the floor's opening scene).
constexpr std::uint32_t kSnapFollows = 0xFFFFFFFDu;
constexpr std::size_t   kSnapPartBytes = (std::size_t) kChunks * kChunkBytes - 64;
// coop-pagediff (Jep, 2026-10-28: only the pages the arriving copy lacks): a blob's from word
// for a part of the sender's page list (SnapshotPageList) and for a part of the pages the taker needs (the whole state set's
// parts keep kSnapMark). The taker's word of the pages it needs (PageNeed, kPageNeedWords * 32 pages a packet, sent again
// every kPageAgainMs until the pages come) and its ask for the whole set (a Busy, likewise) go the other way.
constexpr std::uint32_t kPageListMark = 0xFFFFFFFCu;
constexpr std::uint32_t kPageDiffMark = 0xFFFFFFFBu;
// coop-joinstuck (the developer's 11-18 rc4 multi-screen join, "Joining player 1..." for good): a blob's from word for a part of a catch-up blob
// past one blob's pieces (kChunks, 2 MB). A blob's pieces are at most kChunks: the acknowledgement's bitmap, the joiner's checks and
// every PieceSender array are that big. The checkpoint carried the host's save slots then (some 95 KB a slot; coop-savelocal: no more), and
// Jep's 24th slot made it 2,191,173 bytes: blob 1 was 2140 pieces, the joiner dropped each (count past kChunks, never acknowledged),
// and the host sent them again forever, reading its piece arrays past their ends (the nonsense "sent ... ms ago" ages). Such a blob
// now goes in parts of kSnapPartBytes (from kBlobPartMark, to the part, join the count, checkpoint the length), which the joiner
// puts together and takes as the one blob. DC_NETPLAY_MUTATE=blob_one_part (twin): the whole blob as one, as before (SendPieces
// refuses it now: no piece goes, the join stalls, as in the developer's).
constexpr std::uint32_t kBlobPartMark = 0xFFFFFFFAu;
// coop-joinstuck: a resync's state goes the same way (the coop-latejoinscene resync, the developer's: his checkpoint 2,096,789 bytes and 9,983
// carried, past 2 MB, dropped at the joiner): parts of one blob's bytes each, one after the other, each piece naming its part
// (Chunk::part, the last's with kResyncPartLast), each acknowledgement the part its bits are of (Ack::part).
constexpr std::size_t   kResyncPartBytes = (std::size_t) kChunks * kChunkBytes;
constexpr std::uint16_t kResyncPartLast = 0x8000;
constexpr std::uint32_t kPageNeedMagic = 0x4443444E;  // "NDCD"
constexpr std::uint32_t kPageWholeMagic = 0x44434857; // "WHCD"
constexpr std::uint32_t kPageNeedWords = 128;
constexpr int           kPageAgainMs = 200;

struct PageNeed {
    std::uint32_t magic;
    std::uint32_t player;
    std::uint32_t session;
    std::uint32_t first;  // the first word's index
    std::uint32_t pages;  // the list's pages (all packets)
    std::uint32_t words[kPageNeedWords];
};
// coop-offthread (shared-state review 2026-11-09, section 4; option 2): the stayer's take held its game thread 179-399 ms (the
// copy, then the packing and the page list) and its frames then waited up to 276 ms a tick on the parts' sends: a join
// affected the player already there (merge-no-wait). Only the copy reads the game's memory, so only the copy stays on the
// tick; the packing, the page list and the pages' diff run on a thread of their own (SnapJob), and the game thread picks up
// what they made at a later frame (SnapJobPoll).
struct SnapJob {
    int                                         kind = 0; // 1 the take's pack and page list, 2 the pages the taker needs, 3 the taker's unpack
    std::atomic<bool>                           done{false};
    std::chrono::steady_clock::time_point       began{}; // the take's start (kind 1) or the job's (kind 2)
    double                                      tick_ms = 0.0; // what the game thread spent (kind 1: the copy)
    double                                      work_ms = 0.0; // what the job's thread spent
    // Kind 1: in, the state set as taken; out, it packed (or raw) and, by pages, the set kept whole and its list packed.
    bool                                        by_pages = false;
    bool                                        raw_send = false; // snap_raw
    std::vector<unsigned char>                  bytes;
    std::shared_ptr<std::vector<unsigned char>> raw;
    std::size_t                                 taken_size = 0;
    long long                                   pack_ms = 0, list_ms = 0;
    bool                                        listed = false;
    std::size_t                                 list_pages = 0, list_size = 0;
    std::vector<unsigned char>                  list_packed;
    // Kind 2: in, the set as taken and the taker's need; out, the pages packed.
    std::vector<std::uint32_t>                  need;
    bool                                        diff_ok = false;
    std::size_t                                 diff_pages = 0, diff_size = 0;
};

constexpr int           kSnapMenuWaitMs = 3000; // coop-snapjoin: the host's take waits this long for a frame with no menu
constexpr int           kSnapSceneWaitMs = 180000; // coop-stable1: and this long for a scene to end (was 8 s: the fallback reloaded her town), then replays instead

struct Snap {
    // The host.
    bool                       want = false;    // coop-floorsnap: the link's start found a floor join (Begin), whatever presence says later
    bool                       on = false;      // this join goes by snapshot
    bool                       take_due = false; // take at the next quiet frame start
    std::chrono::steady_clock::time_point due_at{}; // when take_due was set (coop-snapjoin: a menu open past kSnapMenuWaitMs)
    long long                  due_drawn = -1;  // coop-ws5left: g_frames_drawn when take_due was set (the take waits for a drawn frame)
    bool                       taken = false;
    bool                       refused = false; // the joiner could not apply it: the pads from 0
    std::int64_t               tick = -1;       // S
    std::uint32_t              deltas = 0;      // coop-soakapart2: the recorded changes the set holds (g_solo.deltas at the take)
    std::vector<unsigned char> bytes;
    std::size_t                parts = 0;
    std::size_t                sent = 0; // parts sent (the one in flight included)
    bool                       pads_begun = false;
    // The joiner.
    std::vector<unsigned char> in;
    std::size_t                in_parts = 0;
    std::size_t                in_total = 0;
    std::int64_t               in_tick = -1;
    std::uint32_t              in_deltas = 0; // coop-soakapart2: the host's word of the recorded changes its set holds
    bool                       apply_due = false;
    std::shared_ptr<SnapJob>   unpack; // coop-applyspread: the whole set's unpack under way off the game thread (kind 3; bytes: unpacked when done)
    bool                       applied = false;
    bool                       said_refused = false;
    bool                       refused_told = false; // coop-v04-answered: ... and told the sender (once: the channel answers)
    bool                       expected = false; // coop-floorjoin2: the host said its state set follows the checkpoint (kSnapFollows)
    // coop-pagediff, the host: what its parts carry (mark), the step (0 the whole set or done, 1 the list going, 2 waiting
    // for the taker's need, 3 the pages going), its state set as taken (raw) and the taker's need.
    std::uint32_t              mark = kSnapMark;
    int                        page_step = 0;
    std::shared_ptr<std::vector<unsigned char>> raw; // (coop-offthread: shared with a SnapJob reading it)
    std::vector<std::uint32_t> need;
    std::shared_ptr<SnapJob>   job; // coop-offthread: the pack or the pages' diff under way off the game thread

    std::vector<bool>          need_got;
    bool                       whole_asked = false;
    // coop-pagediff, the taker: what the parts coming carry, the sender's list, its own state set and need, the pages in.
    std::uint32_t              in_mark = kSnapMark;
    std::vector<unsigned char> list;
    bool                       list_in = false;
    std::vector<unsigned char> own;
    std::vector<std::uint32_t> in_need;
    std::size_t                list_pages = 0;
    bool                       need_sent = false;
    bool                       diff_due = false;
    bool                       answered = false; // pages or the whole set began to come: the need goes no more
    bool                       asked_whole = false;
    std::chrono::steady_clock::time_point said_at{};
};
extern NetplayCostTotals g_costs;

// coop-ws5left: adds the scope's time to a NetplayCostTotals field.
struct CostScope {
    double                               &into;
    std::chrono::steady_clock::time_point at = std::chrono::steady_clock::now();
    ~CostScope() { into += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count(); }
};
extern long long g_frames_drawn;

int CheckpointFloor(const std::vector<unsigned char> &state);
void ResyncCause(const char *cause, const char *site);                                 // coop-stable1: the zone log
extern int g_test_epoch, g_test_epoch_resyncs;                                         // coop-stable1: the menu presses' clock (below)
extern std::int64_t g_test_press_start, g_test_press_adopt; // coop-presshook: its start, and a star joiner's from the host (below)
void ZoneLeaveLog(int target, const char *cause, const char *site, bool no_load);      // coop-stable1
bool SnapshotJoinOn(const CatchRef &cx, PeerIx px);
// pt4-dungeon-tps: a catch-up this copy is about to take starts with nothing of the last one it took (its pieces, blobs, replay and
// state set): a link's Begin and Close, and player 1 taking a host-less group's state on a link that stays up (CatchTakeFresh).
void CatchTakeFresh(const CatchRef &cx, bool link_kept = false);
// coop-joinpieces (tests): DC_NETPLAY_TEST_BACK_WORD, player 1's copy, at his second or later way back to a group that played on without him:
// late: the word that his join begins is heard only after six of the join's pieces; lost: it is not heard until a piece has come.
// coop-joinpieces: the catch-up this copy is in is another sender's than px's, who serves it a join now: over, though nobody said so (cleared for the new one).
bool CatchDead(const CatchRef &cx, PeerIx px);
bool TestBackWordHolds(const CatchRef &cx, const unsigned char *hello, int size, int peer);
bool StayerMergeOn(PeerIx px);
} // namespace netplay_internal
namespace dc::dialog {

bool SessionsRebindable(std::string &missing); // dialog/framework.cpp (coop-pt1111e: SnapshotQuietTick)
void WriteSessions(std::vector<uint8_t> &out); // (coop-pt1111e: the state set's dialog extra)
bool ReadSessions(const uint8_t *data, size_t size, std::string &why);
bool IsSessionActive() noexcept;
void DialogNpcWriteWindows(std::string &out);   // dialog/npc.cpp
bool DialogNpcReadWindows(const char *data, std::size_t size);
} // namespace dc::dialog
namespace dc::quest {
void CustomShopWrite(std::string &out);     // quest/custom_shop.cpp (coop-pt1111e: the state set's dialog extra)
bool CustomShopRead(std::string_view data);
} // namespace dc::quest
namespace netplay_internal {
bool SnapshotQuietTick(const CatchRef &cx, PeerIx px, bool menu_ok = false);
bool SnapshotJoinHere();

bool Catchup(const CatchRef &cx);
extern int g_test_scene_state;
void TestSceneAtJoin(bool join_began);
extern std::atomic<bool>          g_keepalive_on;
extern std::atomic<std::uint32_t> g_keepalive_player;
extern std::atomic<std::uint32_t> g_keepalive_session;
extern std::atomic<std::int64_t>  g_last_tick_ms;
extern std::atomic<std::uint32_t> g_keepalive_peers; // coop-v04-busykeep
void KeepalivePeersTick();
extern std::atomic<bool>          g_in_link_wait;

struct LinkWaitScope {
    LinkWaitScope() { g_in_link_wait = true; }
    ~LinkWaitScope() { g_in_link_wait = false; }
};
std::int64_t NowMs();

// coop-offthread (shared-state review 2026-11-09, section 4: herevent's "catching up" read 0 ms in every run): the arrival
// black's split came from NetplayArrivalHold's own calls, and none comes while the catch-up runs (its frames hold), so its
// "linked" was never seen and the whole black counted as before the link. The arriving copy's clock at each phase's edge,
// stamped where it happens: the link, the state set's apply (from, to) and the lockstep (NetplayArrivalHold's phases line).
struct ArrivalStamps {
    std::int64_t link = -1, apply_from = -1, apply_to = -1, lockstep = -1;
};
extern ArrivalStamps g_arrival;
long long LogMs();
extern std::thread             g_keepalive_thread;
extern std::atomic<std::int64_t> g_test_frozen_until_ms;
void Keepalive();
void SayLeaving(PeerIx px, std::int64_t apart_at = -1, bool ended = false, bool ending = false);
void SayGaveUp(const CatchRef &cx, PeerIx px, bool went_on = false);
void ControllersOnly();

InputPadState Neutral();
InputPadState OwnInput(const CatchRef &cx, int player);
std::int32_t OwnSteer(int port);
std::uint32_t NewSession();

// (Jep 11-22) a party row's notice words: a join or arrival, a leave of the area, a leave of the game
constexpr const char *kRowJoined = "Joined Area";
constexpr const char *kRowLeftGame = "Left Game";
std::string PeerName(PeerIx px, const NetplayHello &peer);
extern coop::MaybePlayer g_apart_mover;
extern coop::MaybePlayer g_merge_mover;
bool HandedWindow();

// coop-areanotice (the developer 11-18: "When P1 enters the town, it still says 'P1 (Toan) has entered the area' to P1. P1 doesn't need to
// announce that they entered the location to themself. It can show the profile name instead of the player number ... Even better
// would be using the character icon, then putting the profile name after it"): the mover's own copy shows no area notice (every
// other copy does, for every split and merge: town, floor, house, apart or together); the line names the mover by profile
// (NetplayShownName, the lobby's), its member by the face the ready box draws (quickchara's 48 by 48, at the lettering's height)
// before the name: "[face] Jep has entered the area"; "Jep (Toan) has entered the area" where the face will not draw.
// DC_NETPLAY_MUTATE=notice_to_self (twin): the mover's own copy shows it too, as before.
struct AreaLine {
    bool        shown = false;
    std::string text;       // the words-only line (the log's, and the draw's without a face)
    std::string after_face; // the line drawn after the face
    std::string row;        // (Jep 11-22) the party row's words in place of the name: "Joined Area", "Left Area"
    int         member = -1;
    int         player = 0; // (coop-six5 U6: the mover, whose party row shows it)
};
AreaLine AreaNotice(const CatchRef &cx, PeerIx px, bool entered, coop::MaybePlayer mover);
extern std::string g_known_names[coop::kMaxPlayers];
void RememberPeerName(PeerIx px);
extern std::string g_adopt_note;
extern bool g_last_close_apart;
void SetNotice(const std::string &text);
void SetPlayerNotice(int player, const std::string &text, const char *row);
void SetAreaNotice(const AreaLine &line);

// coop-natcodemsg (Jep, 2026-10-28: a NAT > Code join that never gets through sat on "joining" for good): 20 s of
// waiting unlinked by a code (the joiner's Hellos, the host's punches), and the screen says so while both go on: the
// joiner's title line becomes the note, the host gets it as a notice (again each minute). Logged once as a "netplay:
// punch:" line and a netplay-diag.jsonl event. No fallback: NAT > Steam is the way that has one. Once per join (a link
// up, or NAT left, ends it).
constexpr const char *kNatWaitNote = "No answer yet. If this keeps up, use Steam instead"; // (coop-mainmenu: the menu's Steam row)
void NatCodeWaitTick();

// coop-floorsnap: Close() takes a checkpoint on a floor (both halves of this unnamed namespace are one).
void Checkpoint(const CatchRef &cx, PeerIx px, int floor = -1, bool building = false, bool place = false);
int  RestartTarget(int at_mode, int map_no, int select_map_no);
bool CatchupArmed(const CatchRef &cx);
extern bool g_floor_started;
extern std::uint32_t g_floor_build_rand;
extern int           g_floor_builds;
extern int           g_floor_build_key;
extern std::uint32_t g_link_floor_seed;
extern bool          g_link_floor_seed_set;
extern int  g_links_up;
extern bool g_went_down;
extern bool        g_quit_title;
extern bool        g_quit_ends;
extern std::string g_quit_note;
extern std::int64_t g_quit_tick;
extern bool        g_ending_due;
extern bool        g_ending_taken;
extern std::filesystem::file_time_type g_ending_state_was;

// coop-joinload (Jep 11-11: "a joining player ALWAYS loads in as if they had just loaded the game, whatever P1 is doing"): a copy
// joining from its title (its Hello's start_mode kJoinAsks) is not linked into player 1's place any more. The host answers
// kJoinLoads and sends its load (below, kLoadPieceMagic pieces under its Hello's session): its save as it plays it,
// the bags, the quests and the joiner's card pick. The joiner takes them as a save load takes a slot and loads the town of the
// world's map (player 1's town; in a dungeon the town its way out leads to, CoopDungeonTownMap) by retail's title load: the
// town's own start event (128, StartEventNo -1) puts her where a load of a save made there puts its player. Both copies are
// apart from there (coop_worlds' CoopWorldsJoinAsLoad: player 1 the one that stayed, she the one that arrived), so player 1
// never stops, waits or sends a state set for her; a later merge (the same town) goes as every merge does. Every joiner the
// same (by its player id; the link has two copies today, the decision table is per id: design for 3).
// The one exception (Jep 11-11): a new copy of a player who dropped while on player 1's floor, back while he is still on that
// floor's same build (g_join_drops, by player id), links as before (the floor's state set, beside him).
constexpr std::uint8_t  kJoinAsks = 1;   // the joiner's Hello: at its title, asking to join a game in progress
constexpr std::uint8_t  kJoinLoads = 2;  // the host's Hello: load in from my pieces (no link)
constexpr std::uint8_t  kJoinLoaded = 3; // the joiner's Hello: loaded in, apart
// coop-six wave 4 (4g, the rejoin): the host's link Hello to a player that left its group by a split (4e) and is back in its zone: link again,
// into the lockstep it left (its session is that lockstep's own, the one this copy last linked with), by the star join's catch-up.
constexpr std::uint8_t  kStarBack = 4;
// coop-zonegroups: the host's Hello (a bit; under it the two players', player - 1): merge with the player that came where you are, or that was there first
// (link_source), by the pair's catch-up, as with player 1 himself: his copy passes it on (NetplayMeet)
constexpr std::uint8_t  kMeet = 64;
constexpr std::uint32_t kLoadMark = 0x31444C4Au; // "JLD1": the load's first word
constexpr std::uint32_t kLoadBlobTick = 1;       // the pieces' tick word (one load at a time)

struct JoinDrop {
    int map = -1;
    int floor = -1;
    int builds = -1;
};

// A load put by while its copy is silent (JoinLoadPutBy).
struct LoadPutBy {
    std::uint32_t              session = 0;
    bool                       star = false;
    std::vector<unsigned char> out;
    std::uint32_t              held[kChunks / 32] = {};
};
constexpr int kSilentLoadMs = 5000;
struct JoinLoad {
    // The host: the load it sends, to whom (the joiner's Hello session and player id), what it holds, and since when.
    bool                                  sending = false;
    std::uint32_t                         to_session = 0;
    std::uint64_t                         to_id = 0;
    std::vector<unsigned char>            out;
    std::uint32_t                         held[kChunks / 32] = {};
    std::chrono::steady_clock::time_point began{};
    std::uint32_t                         beside_session = 0; // a joiner this host let link as before (the exception), by session
    int                                   to_peer = 0;        // coop-six wave 4 (4f): the peer it goes to (a joiner past player 2 while linked: its own)
    bool                                  star = false;       // coop-lesson3: it goes beside the linked game, or while this copy is apart (JoinLoadStarTick), whatever peer it is now
    std::uint32_t                         star_wait = 0;      // coop-midjoin: that joiner's session, its star join held till it says it has loaded in
    std::vector<LoadPutBy>                put_by;
    // The joiner: the pieces of the host's load as they come, and whether it has loaded in.
    std::uint32_t                         from_session = 0;
    std::vector<unsigned char>            in;
    std::uint32_t                         in_held[kChunks / 32] = {};
    std::uint32_t                         in_count = 0;
    std::uint32_t                         in_got = 0;
    int                                   unread = 0; // loads that came whole and did not read (JoinLoadUnread)
    bool                                  loaded = false;
    bool                                  jump_due = false; // its town's load, at the frame's end (NetplayTakeRestart)
    int                                   town = -1;
};
extern JoinLoad                          g_joinload;
extern std::map<std::uint64_t, JoinDrop> g_join_drops;

std::vector<unsigned char> TakeState(bool keep_stands);
void QuestsPartTake(std::vector<unsigned char> &out);
void QuestsPartPut(const unsigned char *data, std::size_t size);
void SendPieces(PeerIx px, PieceSender &out, const std::vector<unsigned char> &data, const std::uint32_t *held, std::uint32_t tick, std::uint32_t magic);
std::uint32_t SaveSum(const unsigned char *bytes);
void JoinLoadNoteDropOf(PeerIx px, std::uint64_t id);
void JoinLoadNoteDrop(PeerIx px, bool apart_split);
bool JoinLoadException(PeerIx px, std::uint64_t id);
int JoinerPlayer();
void JoinLoadHostTick(PeerIx px);
void JoinLoadPiece(const CatchRef &cx, PeerIx px, const Chunk &chunk);
void JoinLoadAck(const Ack &ack);
constexpr std::uint8_t  kJoinStill = 6;       // coop-splitcard: the window's Hello: standing still on the checkpoint's load (fresh, its digest)
constexpr std::uint32_t kPreloadBlobTick = 2; // the pieces' tick word on the join's load channel

struct Preload {
    // The host: the checkpoint it sends, to whom (the window's Hello session), what the window holds.
    bool                                  sending = false;
    std::uint32_t                         to_session = 0;
    std::uint32_t                         done_session = 0; // (one preload a window's session)
    std::vector<unsigned char>            out;
    std::uint32_t                         held[kChunks / 32] = {};
    std::chrono::steady_clock::time_point began{};
    // The window: the pieces as they come, whether it has left for the checkpoint's place, and its black's end.
    std::uint32_t                         from_session = 0;
    std::vector<unsigned char>            in;
    std::uint32_t                         in_held[kChunks / 32] = {};
    std::uint32_t                         in_count = 0;
    std::uint32_t                         in_got = 0;
    bool                                  left = false;
    bool                                  shown = false;
    std::int64_t                          left_at = 0;
    // coop-splitcard (the alike start): standing still where its load of the checkpoint left it, its Hellos fresh (PreloadStandStill)
    bool                                  still = false;
    bool                                  still_done = false;
};
extern Preload g_preload;
extern std::int64_t g_mode_frames;

bool StateReads(const std::vector<unsigned char> &state); // coop-badpackets: what came as a state is one
bool PieceFits(const Chunk &chunk, const char *what);
void LeaveForState(const CatchRef &cx, const std::vector<unsigned char> &state, const char *cause, const char *site, coop::TakeWhy why);
bool PreloadWaitsLink(PeerIx px);
bool PreloadBlack();

void          CarriedTake(std::vector<unsigned char> &state);       // (below, with the list)
void          CarriedPut(const std::vector<unsigned char> &state);  // (below)
std::uint32_t CarriedHash(std::uint32_t *each);                     // (below)
void          CarriedSay(const CatchRef &cx, long long frame, const std::uint32_t *each); // (below)
std::uint64_t StillDigest();
bool PreloadHostAnswers(PeerIx px);
void PreloadHostTick(PeerIx px);
void PreloadPiece(const CatchRef &cx, PeerIx px, const Chunk &chunk);
NetplayHello HelloMake(const CatchRef &cx, PeerIx px, bool fresh); // (below)
void PreloadAck(PeerIx px, const Ack &ack);
extern std::vector<unsigned char> g_preload_star_out;
void PreloadStarTick();
std::uint8_t JoinLoadHelloWord(const CatchRef &cx, PeerIx px);
// (coop-v04-steps: what a close's site says of it. forget: the link's session is forgotten with it, so its next link under that session is
// taken (a catch-up given up, a join that never started, a lone link); apart_why: a split's close (NetplayGoApart), its session's line;
// catch_up: that split is a catch-up's leaver's)
struct CloseHow {
    bool        forget = false;
    const char *apart_why = nullptr;
    bool        catch_up = false;
};
void Close(const CatchRef &cx, PeerIx px, const char *why, const CloseHow &how = CloseHow{});
void CloseGroupOver(const CatchRef &cx, PeerIx px, const char *why, bool forget = false); // coop-pt4-p2drop: a host-less group's end: apart, no player gone
void CloseSilentApart(const CatchRef &cx, PeerIx px, const char *why); // coop-hostsilent: a silence's apart in place: no player gone
bool SilentApartAllowed(PeerIx px, std::int64_t tick); // coop-hostsilent: a joiner's wait on a silent host (px: its peer 0) may go apart in place
void SilentApartBegin(const CatchRef &cx, PeerIx px, std::int64_t tick, long long quiet); // coop-hostsilent (netplay_link.cpp)
void SilentApartFromHold(const CatchRef &cx, PeerIx px, const char *why); // coop-silencehold: a held copy that played past its hold: the same close
void SilentApartTick(); // coop-hostsilent: each tick of a copy apart from a silent host (its peer 0, the root peer)
bool SilentApartLeaveHeard(PeerIx px, std::uint32_t session, const void *data); // coop-p3close: the host's Leave while apart from his silence (a Busy)
void NetplayExitSay(); // coop-leavefirst: a closing copy's Leave and closing word, answered, before its teardown (once)
bool SilentApartRelinkSession(PeerIx px, std::uint32_t session); // coop-hostsilent: px's catch-up pieces of the session it merges back under
bool SilentApartRelinkSessionIs(PeerIx px, std::uint32_t session); // (coop-silentrejoin: the session alone, no twin)
void StallNotice(coop::MaybePlayer player); // coop-hostsilent (R5): player not heard (none: no one is), this tick
void StallNoticeTick();                     // coop-hostsilent (R5): a notice no longer said goes

void Receive(const CatchRef &cx, PeerIx px);
void CatchReceiverTick(const CatchRef &cx, PeerIx px); // coop-joinbudget (below, with Receive)
void TakePrelinkPieces(const CatchRef &cx, PeerIx px); // coop-small1b (below, with the receiver)
extern std::vector<Chunk> g_prelink_pieces;
extern std::uint32_t      g_prelink_session;
extern int                g_prelink_seen;
extern bool               g_hello_asked;
void DiagWrite(const std::string &line); // coop-redsB: a line of the diagnostics file, by the log's queue
void Diagnose(PeerIx px);

NetplayHello HelloMake(const CatchRef &cx, PeerIx px, bool fresh); // (below; coop-linkdir's line in Begin)
} // namespace netplay_internal

void JoinGiveUp(PeerIx px, const char *how, const char *note); // (below, outside this file's anonymous namespace)
void JoinReset(const char *how, const char *note);  // coop-joinagain: its first half (the title menu's reset)
void SessionForget(PeerIx px);                               // coop-joinagain: its second: all that belonged to the session
extern int g_sessions_over;                         // coop-joinagain
namespace netplay_internal {
extern bool g_test_take_held;
int TakeHeldTestTick();
bool CatchServeHeldTest(std::int64_t tick); // coop-joinsums (tests: DC_NETPLAY_TEST_TAKE_AT_MERGE)
int LateJoinTestTick();
bool StartWithoutTest(coop::PlayerNum p); // coop-giveupleave (tests: DC_NETPLAY_TEST_START_WITHOUT)
int LoneRestTestTicks(); // coop-sixdesync (tests: DC_NETPLAY_TEST_LONE_REST)
bool LoneRestTestHolds(const CatchRef &cx);
void JoinsForget(); // coop-joinagain
bool PadsHoldTest(PeerIx px); // coop-catchuploss (tests: DC_NETPLAY_TEST_PADS_HOLD_MS)
bool QaStopSeen();
bool QaStopInWait();
bool StarRefusalSettingsOnly(PeerIx px, const NetplayHello &mine, coop::PlayerNum p, const std::string &refusal);
void StarRefuse(PeerIx px, coop::PlayerNum p, const std::string &refusal);
bool Handshake(PeerIx px);
bool StartByStateTest();

void Listen(PeerIx px);            // (below)
bool AtCheckpointPlace(); // (below)
void PreloadStandStill(PeerIx px);
void UnderCardTick(PeerIx px);
void HoldBudgetForJoin();
extern std::int64_t g_serve_input_base;

// Test hook (DC_TEST_INPUT_HOLD="F:event[,F:event...]"): the --input script runs to its frame F, then holds there until the
// game marks that event (NetplayTestInputMark), and goes on from F after it: a press that must meet a screen waits for the
// screen, not for a tick count that races it (coop-lobby, 2026-11-01: l-lobby -Case local's load screen came after its
// Crosses). Several holds in frame order, each on its own event (coop-lobbyslots, 2026-11-03: l-local-play -HostPauseAt held
// its Crosses for the load screen and its Start for the link: a fixed-frame Start had cut off the load screen's Crosses).
// Events: "load" (the title's load screen opened by Continue), "lobby" (the host's lobby shown), "linked" (the first link),
// "peer-busy" (apart, the other copy's player in a talk indoors: coop_worlds.cpp's presence), "warp" (the linked test warp,
// DC_WORLDS_TEST_GATE_WARP).
struct InputHold {
    std::int64_t at;
    std::string  event;
    bool         marked = false;
};
extern std::vector<InputHold> g_input_holds;
extern bool                   g_input_holds_read;
} // namespace netplay_internal
void NetplayTestInputMark(const char *event);
extern std::int64_t g_script_frame;

void HostlessJoinOff(coop::PlayerNum p, coop::PlayerNum first); // coop-groupquit: the host, to first: p's join to its group is over
void HostlessOutHeard(const CatchRef &cx, PeerIx px, coop::MaybePlayer p, std::int64_t at = -1, bool drop = false); // coop-six wave 4 (the host-less group, H4; below)
std::uint8_t HostlessGroupOf(coop::MaybePlayer player); // coop-zonegroups (netplay_hold.cpp)
void         HostlessGroupAdd(std::uint8_t group);
bool         HostlessLeads(coop::MaybePlayer player);
std::uint8_t HostlessPairGroup();
int  HostlessLowest(std::uint8_t members);              // R1: the host-less group's lowest player of members (netplay_hold.cpp)
coop::MaybePlayer HostlessFirst(); // (coop-zonegroups)
coop::MaybePlayer LowestOf(std::uint8_t members);
bool HostlessMemberOut(const CatchRef &cx, PeerIx px, coop::PlayerNum p, const char *whose);       // R1: p out of the host-less group on this copy; false: this copy left alone
extern std::int64_t g_hostless_out_at[coop::kMaxPlayers]; // (below)
void HostlessWatch(PeerIx px);         // (ditto)
void ApartWatch();                    // coop-missedstop: the host: each player alone elsewhere
void CountedOut(std::uint8_t players); // coop-missedstop: these are out of the game, found so and told (bit player - 1): ApartWatch leaves them
void CountedOutForget();
bool LeavesAnew(coop::PlayerNum p); // coop-gonetold: the leave played now is their old game's, their new one known
bool ApartGoing(PeerIx px);           // coop-missedstop: the host: this peer's player asks from a new game, the old one not yet out
void HostlessGroupEnd();      // (onepath S7d, coop-pairstar3)
void HostlessOneEnd(coop::PlayerNum player); // (coop-zonegroups)
namespace netplay_internal {
// coop-zonegroups (netplay_meet.cpp): two players apart from player 1 meet, their datagrams passed on by his copy
constexpr std::uint32_t kViaMagic = 0x44435649;
bool ViaTake(unsigned char *buffer, int &got);                   // a wrapped datagram: passed on (false), or unwrapped here
bool ViaPassBack(PeerIx px, int from, std::uint32_t magic, const void *data, int got); // the host: a served player's own, to the copy that serves it
// coop-v04-relay (design part 6, step 6.3): what the passing on of meetings and Vias reads, as the relay plan carries it to the socket
// reader (MeetPlanNow, the game thread's); the passing itself (MeetPassBy) sends from the reader, by the plan, never from the game thread
// (save a datagram the plan could not judge: kNetRxStale). ViaTake / ViaPassBack keep the game thread's bookkeeping alone.
struct MeetPlan {
    bool              up = false;
    coop::MaybePlayer lone_other[coop::kMaxPlayers];          // (by player) the other one of the lone pair's merge it is in, none
    bool              lone_joined[coop::kMaxPlayers] = {};     // (by player) that merge's arriver plays with the first already
    std::uint32_t     lone_number[coop::kMaxPlayers] = {};     // role: by_number (by player: that merge's meeting's number, coop-backpieces)
    bool              via_on[coop::kMaxPlayers] = {};          // (by arriver) its meeting on, a group's (not lone): its own words behind a Via
    bool              via_over[coop::kMaxPlayers] = {};        // role: by_number (the arriver: it left that meeting, its Hellos stay here)
    coop::MaybePlayer served_by[coop::kMaxPlayers];           // (by arriver) the first, whose copy serves it (Link::served_by)
    std::uint32_t     hello_session[kNetSocketPeers] = {};     // (each peer's last Hello's session: a lone pair's words of an earlier link stay)
};
void MeetPlanNow(MeetPlan &plan);
// One datagram (from peer from_peer, its joiner sender) passed on by plan as this copy's own (session; the peers by player, peer_of); false:
// none of it to pass. heard_session: the reader's own last Hello session from that peer (a Hello read since the plan was made).
bool MeetPassBy(const MeetPlan &plan, const int (&peer_of)[coop::kMaxPlayers], std::uint32_t session, int from_peer, coop::MaybePlayer sender,
                std::uint32_t heard_session, const unsigned char *data, int got);
coop::MaybePlayer MeetOther();                                   // (a joiner) the other player of the merge this link began for, else nobody
void HostlessFromHere(PeerIx px, const char *why);                          // (a joiner) its lockstep's set is a group without player 1
void MeetOver(coop::PlayerNum player);
void MeetServe(PeerIx px);
void SumsCountFrom(coop::PlayerNum player, std::int64_t tick);
bool SumsLeftOut(coop::PlayerNum player); // coop-threefaults: the host: none of its sums is this lockstep's yet
void LeadOutForget(); // coop-threefaults: the session is over (netplay_checksum.cpp)
void LeadOutDone(); // coop-threefaults: this copy is in a lockstep again, or on a new link: its leave as the leader is over (netplay_checksum.cpp)
void SumsCatchForget(); // coop-threefaults: a link's start: no copy is out to catch up in it yet, no sum of it heard (netplay_checksum.cpp)
void MeetByHost(coop::PlayerNum first);
bool ComingTo(coop::PlayerNum player); // (the host: that lone player leads a group of one till it has taken him in)
void MeetForget();
void ThereWatch();                                               // (each tick) the one there while another joins: its worst gap, its pad's rests
void JoinGaveUpSay(PeerIx px);                                             // (netplay_join.cpp) the peer in scope hears that its join is given up
void BeginRelay(int k);                                          // (netplay_link.cpp) the host apart opens his link to pass datagrams on
void PeerLinkFresh(PeerIx px); // (netplay_join.cpp) the scope's peer, as its link to this copy begins
void LoadReturnRun(PeerIx px, bool host); // (netplay_join.cpp) coop-v04-steps: a join's load's return on this copy (the host's side or the joiner's)

void CatchReceiverStopAtExit(); // (coop-quitcrash: below, beside the receiver)
bool Open(PeerIx px);

// The parts of the checksum, logged when the copies part so the two logs show which differed first.
struct Parts {
    std::uint32_t rand = 0;
    int           task = 0;
    float         camera = 0.0f;
    float         camera2 = 0.0f; // coop: cameras
    std::uint32_t view = 0;       // coop: cameras
    float         player[3] = {};
    float         partner[3] = {};
    float         partner_frame[6] = {}; // cand1112d: her frame's place and turn (summed as partner_frame_sum)
    std::uint32_t partner_frame_sum = 0;
    float         town[3] = {};
    std::uint32_t monsters = 0;
    std::uint32_t hits = 0; // coop-p2absent: the live hits (NowColData)
    float         partner_out[4] = {}; // coop-pt1108b: whether she is shown outdoors, and where; said with a desync
    int           partner_left = 0, partner_revive = 0;
    // R3 S1 (r3-design.md 0R S-5): every player's own record and body, one hash a slot, said with a desync
    std::uint32_t slot_sums[6] = {};
    std::uint32_t stages[3] = {}; // the checksum as it stood after the settings, the partner, pad 2
    // repin (Jep, 2026-11-10): what goes in between the first two stages besides the status, said with a desync (t-triangle-menu-menudown:
    // stage 2 alone parted): the event script's fields, motionDrive's counter, the weapon fx slot, the melt timer.
    std::uint32_t event_sum = 0;
    int           heal = 0, weapon_fx = 0, melt_frame = 0, melt_pending = 0, melt_on = 0;
    std::uint32_t status = 0;
    std::uint32_t in_menu = 0; // coop-localmenu
    std::uint32_t present = 0; // coop-opt7
    std::uint32_t seats = 0;   // coop-six wave 2b (tests): SeatsHash
    std::uint32_t copyset = 0; // R1 (registry): the copy set at the tick and its changes due (CopySetSum)
    // coop-meltdesync2 (soak seed 20261118315: stage 1 alone parted, none of its printed parts): the rest of stage 1, said with a desync
    int           rot_count = 0, held_out = 0, hand_motion = -1;
    float         hand_time = 0.0f;
    float         indoor[4] = {};
    // coop-meltdesync2: each carried part's hash as this checksum read it (the desync's report printed them as they stood when the
    // other copy's sum came in, a few ticks on: the melt timer, ticking, looked parted where the checksum had it alike)
    std::uint32_t carried[16] = {};
    int           partner_chara = -1;
    int           partner_down = 0;
    int           partner_choice = -1;
    bool          georama_two = false;
    std::uint32_t p2_bag = 0; // coop-inventory
    std::uint32_t fish_pools = 0; // coop-fishpools: each player's own fishing record and the save's view of them
    bool          combat_panel = false;
    int           combat_lock = -1;
    std::uint32_t menus = 0;  // coop-menus
    std::uint32_t floor = 0;  // coop: gaps2 (the floor's chests, events, trap circles and map)
    std::uint32_t shots = 0; // pad 2's shots in the air
    std::uint32_t save = 0;  // the SaveData
    std::uint32_t town_modes = 0; // coop-town: CoopTownModeSum
    std::uint32_t pond = 0;       // coop-pondfish: CoopPondHash
    float         town_cam[6] = {}; // coop-localfix: the town camera's eye and look (logged only, not summed)
    float         view_m[16] = {};  // coop-localfix: the view matrix summed as "view" (logged only)
    // R2 step 4: the registry's sum of each shared raw block (an element each of a per-player one), in its walk order (SumRaw), said
    // by name at a desync (SayRawParts)
    std::uint32_t raw[640] = {};
    std::size_t   raw_count = 0;
};
extern Parts g_parts;
extern Parts g_parts_at[8];
extern std::int64_t g_parts_tick[8];

int         CarriedCount();      // (below, by kCarried)
const char *CarriedName(int i); // (below)
void TestPartnerTick(std::int64_t tick, const char *where);
void ReplayStageTwoSay(std::int64_t tick, const char *how);
void ReplaySumCompare(std::int64_t tick, std::uint32_t sum);

void StarJoinRecordSum(std::int64_t tick, std::uint32_t sum); // (below, by StarJoinRecordCommand)
void StarJoinRecordCopies(std::int64_t tick);                  // (below)
bool StarJoinRecording();                                    // (below)
bool HostSumAt(std::int64_t tick);
extern std::vector<unsigned char> g_status_at[8];
extern std::string g_floor_text;
extern std::string g_floor_at[8];
extern std::vector<unsigned char> g_save_bytes;
extern std::vector<unsigned char> g_save_at[8];
void HoldRegAt(int slot, std::int64_t tick); // coop-desyncreg: the ring's slot takes this check's registry bytes
void SayRegCost(const char *when);            // coop-desyncreg: the registry bytes held and the sum's time a check
extern std::string g_monsters_text;
extern std::string g_hits_text;
extern std::vector<unsigned char> g_status;
std::uint32_t SaveSum(const unsigned char *bytes = nullptr);

std::uint32_t CarriedHash(std::uint32_t *each = nullptr); // coop-carried (below, with the list)
void          CarriedSay(const CatchRef &cx, long long frame, const std::uint32_t *each); // coop-choosing: each carried part's hash, said with a desync (below)
std::uint32_t Checksum();

// coop-six wave 2b (tests; six-players.md D4, "seats per copy"): DC_COOP_TEST_SEATS="3=1,4=2" makes player 1's copy play seat 3
// too and player 2's seat 4 (both copies read the same map, so the wire and the Hello stay as two players have them). An extra
// seat's pad is a seeded walk (DC_COOP_TEST_SEAT_SEED) made on its own copy alone, sent in packets of its own whose player is the
// seat; every copy's lockstep waits for every seat's pad, so players 3-6's agreed pads (synced) are alike on both copies: what
// their bodies' step will read once they have bodies. Off unless set: two players' links are exactly as before.
// The one reading of DC_COOP_TEST_SEATS, for every module (coop-sendtarget's listed seat too): comma-separated "N=owner" (seat N played
// by player owner's copy: a body, pads in the lockstep) or "N=Name[:full]" (coop-sendtarget's: seat N listed in the session with a
// bag of the party's size, empty or full of Bread, and that name, but no body or pads). Seats 3-6.
struct Seats {
    bool         on = false; // a seat is played (pads in the lockstep)
    int          owner[coop::kMaxPlayers + 1] = {}; // the copy (player 1 or 2) that plays seat n, 0 none
    bool         listed[coop::kMaxPlayers + 1] = {}; // seat n is in the session (played or listed)
    bool         full[coop::kMaxPlayers + 1] = {};
    char         name[coop::kMaxPlayers + 1][32] = {};
    std::uint32_t seed = 1;
    Slot         ring[coop::kMaxPlayers + 1][kRing];
};
extern Seats g_seats;
void SeatsFill(std::int64_t at);
bool SeatsHave(std::int64_t tick);
void SeatsTake(std::int64_t tick);
bool StarCopies();
std::uint8_t PairCopies(); // B seat runs, G4: the host's and the pair partner's copy bits (netplay_members.cpp)
bool StarHostWaits();
const Slot &PadSlot(coop::PlayerNum player, std::int64_t tick);
double PeerRttMs(const Peer &peer); // coop-laghitch: its tick packets' average round trip, the Hellos' before their first sample
double StarSlowestRtt(int but);

void HoldFilter(Packet &packet); // coop-dropfreeze (below, with LinkedCheckIn)
// coop-relaythread: a player's hold as HoldFilter reads it (HostHolds' ticks, HeldNoTrips' start), for the relay plan's copy
struct HoldView {
    bool         on = false;
    std::int64_t from = -1, release = -1, trips_from = -1;
    bool         rest = false; // coop-v04-relay: held on in the host-less group, its rest the socket reader's (HostlessRestBy)
};
void HoldViewsNow(HoldView (&views)[coop::kMaxPlayers]);
void HostlessRestBy(const HoldView (&views)[coop::kMaxPlayers], std::uint8_t hostless, int delay, std::uint32_t session,
                    const int (&peer_of)[coop::kMaxPlayers], const std::int64_t (&newest_of)[coop::kMaxPlayers]); // (netplay_hold.cpp)
void HoldFilterBy(const HoldView (&views)[coop::kMaxPlayers], Packet &packet);
bool PadsHave(std::int64_t tick);

void CopiesSet(std::uint8_t copies, std::int64_t since, int how = -1); // (below; how -1: the change due at since's, else none)
bool TestStallOnPress(std::int64_t tick);
extern std::int64_t g_test_six_from;
extern std::int64_t g_test_state_set_from;
extern std::int64_t g_test_copies_from[]; // coop-jointick (netplay_members.cpp)
extern std::int64_t g_test_copies_back[]; // (netplay_members.cpp: NetplayTestCopiesBack)
void CopiesCommit(PeerIx px, std::int64_t tick);
void PairPartnerPeerZero(std::int64_t tick); // the pair's partner back on peer 0 when the lockstep is the pair's alone (netplay_join.cpp)

void CompareChecksum(const CatchRef &cx, const Roster &at, std::uint32_t theirs, coop::MaybePlayer from); // (below; at: the sum's tick's Roster; from: whose sum)
void SayOwnPartsAt(const CatchRef &cx, std::int64_t frame, const char *why);
bool DesyncFilesStop(); // coop-desyncfiles: netplay's exit: the desync file writer stopped and joined; true if it ran
void Send(const CatchRef &cx, PeerIx px, std::int64_t newest = -1, Packet *kept = nullptr);

// coop-gatelost (w-world-next-floor-harsh, 1 run in 3): the copy that goes apart at a split sent its last inputs twice and
// went quiet (NetplayGoApart). The other copy, a few ticks behind, still needs them to play on to the split; at 10% loss
// both copies of one were lost, it waited kWaitMs for that tick and dropped the link instead of splitting, so the pair
// came apart in place and never merged where the floor change put them. Now the copy that left keeps its last packets and
// its Leave for a while (2 x kWaitMs), and while the other copy's pads still come under the link it left (that copy waits
// and resends, as a lockstep wait does every 20 ms), each one is answered with them again: never a wait here, only an
// answer to what comes. DC_NETPLAY_MUTATE=leave_blind (twin): sent twice and gone, as before.
struct Linger {
    std::uint32_t                         peer_session = 0;
    std::int64_t                          split = -1;
    std::vector<Packet>                   packets;
    std::chrono::steady_clock::time_point until{}, last{};
    int                                   answered = 0;
};
extern Linger g_linger;
void HostLeftKeep(PeerIx px, std::uint8_t to); // player 1 leaving a group linked: his last inputs kept for it,
void HostLeftSend();                // and sent again for a while (he sends it no ticks after)
extern std::int64_t g_test_compared;

// coop-ackbatch: the joiner's acknowledgements go once a pass of Receive, not once a piece. Each carries every piece held
// (its bitmap), so the last of a pass tells the host all the others would; once a piece, a real Steam join's joiner sent
// 8,382 of them (2.3 MB, run log 2026-10-28a) for some 8,300 pieces. The pieces of one pass came in together, so none is
// acknowledged later than before.
struct AckDue {
    bool          resync = false;
    std::uint32_t resync_tick = 0;
    bool          catchup = false;
    std::uint32_t catch_id = 0;
    bool          catch_all = false;
};
extern AckDue g_ack_due;
void SendAckNow(PeerIx px, std::uint32_t tick);
void SendAck(PeerIx px, std::uint32_t tick);
bool AllHeld(PeerIx px, std::uint32_t count);
bool RttSpiked();
double RttSpikeMs(std::int64_t tick);

// coop-inputdelay2 (Jep 11-23): the input delay by the trips measured. A copy reads the others' tick packets once a tick; one
// sent on tick S and read on tick R (before R's pads are needed: its first pass) took R - S ticks, one more when this copy had
// already waited on it (a stall). Each copy says the longest trip it saw of every player's packets in its own (Packet::trip,
// the last one to two kSlackBlock), and each player's delay is the longest any copy says of its own: the ticks its pads are
// read before they are needed. On one PC and a wired LAN that is 1 tick; a stall or a longer trip grows it on the next tick.
// The round trip's half stays a floor (a spike, a lagged link), and a sample across a slow tick (kRttQuietMs after a gap of
// RttStallMs between reads or sends: a load) is no trip, as for the round trip. DC_NETPLAY_MUTATE=slack_off (the twin): the
// round trip alone (coop-inputdelay).
constexpr int kSlackNone = 127;

struct SlackBlock {
    std::int64_t block = -1;
    int          cur = kSlackNone, prev = kSlackNone; // the longest of this block and of the last
};

struct SlackState {
    SlackBlock seen[coop::kMaxPlayers]; // the trips of each player's packets to this copy
    SlackBlock told;                    // what the others say of this copy's
    bool       waiting = false;         // a pass of NetplayTick's wait: the tick's pads were not there at its first pass
};
extern SlackState g_slack;
int SlackTrip();
InputPadState LinkPad(const InputPadState &pad);
void SteamLinkLine(PeerIx px, const char *what, std::uint32_t id);
void CatchBlob(const CatchRef &cx, PeerIx px, std::int64_t from, std::int64_t to, bool checkpoint, std::int64_t join, bool snap_follows = false);
void SnapDeltasSkip(const CatchRef &cx, const char *when);
void SnapBlob(const CatchRef &cx, PeerIx px, std::size_t part, std::size_t parts, const unsigned char *data, std::size_t length, std::uint32_t mark = kSnapMark);
int PieceOverdueMs(PeerIx px);
void SendPieces(PeerIx px, PieceSender &out, const std::vector<unsigned char> &data, const std::uint32_t *held, std::uint32_t tick, std::uint32_t magic = kChunkMagic);
bool CatchOutHeld(const CatchRef &cx, PeerIx px);
bool CatchOutRoom(const CatchRef &cx, PeerIx px); // coop-resendrtt: the next blob may go (all held, or pipelined and the last all sent once)
void CatchSend(const CatchRef &cx, PeerIx px);
void RestartAskServe(const CatchRef &cx); // coop-v04-answered: (netplay_wire.cpp) a joiner's held ask for a fresh state set, taken once it can be
void ApplyPrepareOnce();
void SendAcksDue(const CatchRef &cx, PeerIx from);
bool      CatchReceiverOn();
long long CatchReceiverPieceMs();                   // coop-small1 (below)
void CatchReceiverStopAtExit();
void ReceiveChunk(const CatchRef &cx, PeerIx px, const Chunk &chunk);
void ReceiveAck(const CatchRef &cx, PeerIx px, const Ack &ack);

// coop-joinbudget (her late floor join under 100 ms of lag, paced: 6.7 s black against Jep's 4.9 s budget): the host's
// checkpoint came as her copy loaded its floor, one frame of some 1.3 s, and the game thread read nothing in it (3
// acknowledgements for 79 pieces, all read at once after), so the host's window could not grow and the first 2 MB part
// started its climb only after. While a catch-up runs on the copy that takes the state, a thread of its own reads the
// socket: each datagram goes, in order, to a queue the game thread's Receive reads as it read the socket, and the pieces of a
// catch-up blob are acknowledged from here at once (a piece queued is held: it is in this copy and cannot be lost). The thread
// touches only the socket, the queue and its own record of the blob's pieces; the game thread does all the rest, the pads
// and the game state included, so the lockstep is the same. It stops once the catch-up is over; the game thread reads the
// queue to its end before the socket again, so nothing is lost or reordered at either end. Direct links only (Steam's own
// queue holds its messages).
// coop-small1 (coop-offthread's open: "her parts all go and are acknowledged within ~170 ms, but his game thread takes them
// 400-600 ms later"): the game thread read every piece the thread had read and acknowledged again, one datagram at a time
// (13-26 us each quiet, some 400 us beside a busy PC), in Receive's passes of kReceivePassMs once a frame, so a whole part
// waited 96-130 ms quiet, and up to some 900 ms under load, for the frames to get through its 2048 pieces. The thread puts a
// catch-up blob together itself and queues it whole (one item, in its place among the datagrams: where its last piece came);
// the game thread takes it in one (CatchReceiveWhole).
struct RxItem {
    std::vector<unsigned char> bytes; // a datagram as read; or, whole, a blob's bytes (the thread's own, moved: no copy)
    bool                       whole = false;
    std::uint32_t              session = 0, tick = 0, total = 0, count = 0; // (whole: its pieces' head)
    std::uint16_t              mark = 0; // (whole: its join's, kJoinMark)
    // coop-stayer36b (R2): the socket's peer it came from (NetSocketSenderPeer as the thread read it; -1 a sender it does not know): the
    // queue gave every datagram as peer 0's, so a third copy's Hellos during a catch-up (player 2's, while the host took player 3's state)
    // became peer 0's and its whole blobs were dropped on their session. DC_NETPLAY_MUTATE=rx_queue_peer_zero (twin): peer 0's, as before.
    int peer = 0;
};

struct CatchReceiver {
    std::mutex                             lock;
    std::deque<RxItem>                     queue;
    std::atomic<bool>                      stop{false}; // (coop-relaythread: no thread of its own: a taker on the socket reader's)
    bool                                   running = false;
    // The thread's own (set before it starts, read back after it stops): the blob whose pieces it has seen, as the host's
    // acknowledgement wants them.
    std::uint32_t player = 0, session = 0, peer_session = 0;
    std::uint32_t peer_player = 0; // coop-foldlink: the link's peer, the pieces' sender (LinkPeerPlayer when the job is set)
    PeerIx        peer = PeerIx::Zero(); // coop-peerargs: that peer, the thread's acks' (was the game thread's scope as it sent)
    std::uint32_t id = 0, done = 0, count = 0;
    std::uint16_t mark = 0; // coop-joinpieces: the join it takes the pieces of (0: the first piece says)
    std::uint32_t held[kChunks / 32] = {};
    std::uint32_t acks = 0, datagrams = 0;
    std::uint32_t link = 0; // g_links_up as it started (the stall hook's link)
    // coop-small1: when each blob was whole on this thread (acknowledged to the host), by id % 64, so the game thread's take
    // says how long a whole blob waited for it ("whole on the receiver N ms before").
    std::atomic<std::uint32_t> whole_id[64] = {};
    std::atomic<long long>     whole_ms[64] = {};
    // coop-small1: the blob it puts together (id's): its bytes and its Chunk head; the last piece's time (NetplayCatchMoving);
    // the blobs it handed over whole and the catch-up pieces it queued one by one (the twin's, or a partial blob at its stop).
    std::vector<unsigned char> blob;
    Chunk                      head{};
    std::atomic<long long>     piece_ms{0};
    std::uint32_t              wholes = 0, pieces_out = 0, part_out = 0;
    // coop-resendrtt: the blobs whose pieces came ahead of their turn (a pipelined sender's), parked by id with their bytes, held bits and
    // head; a whole one waits there till the blobs before it are taken, then goes on the queue in its order.
    struct Parked {
        std::vector<unsigned char> blob;
        std::uint32_t              held[kChunks / 32] = {};
        std::uint32_t              count = 0;
        Chunk                      head{};
        bool                       whole = false;
    };
    std::map<std::uint32_t, Parked> ahead;
    std::uint32_t                   parked = 0; // (the log's: blobs that waited there)
};
extern CatchReceiver g_rx;
void CatchReceiveWhole(const CatchRef &cx, PeerIx px, RxItem &item);

// coop-small1: a whole blob from the thread is not a datagram: it goes to g_rx_whole and ReceiveNext says kRxWholeGot.
constexpr int kRxWholeGot = -2;
extern RxItem        g_rx_whole;
extern int g_rx_from_peer;
extern std::deque<int> g_star_queue;
} // namespace netplay_internal
namespace dc::quest {

std::string SaveJson();                 // quest/framework.cpp (coop-pt1111e: the quests' progress, carried)
bool        LoadJson(std::string_view json);
void        QuestHostSetup();           // quest/host.cpp
} // namespace dc::quest
namespace netplay_internal {
std::vector<unsigned char> TakeState(bool keep_stands = true);
int PlaceNow(char *out, std::size_t size);
void ZoneModeEnded();
void TakeState(const std::vector<unsigned char> &state, bool own = false, bool raw_put = false, coop::TakeWhy why = coop::TakeWhy::CatchUp);
// mainred-4: a resync's raw blocks (the host's, as it took the state), put as the mode ends, before its own resets (NetplayModeEnded)
bool PutResyncRaw(const std::vector<unsigned char> &state);
int Resync(PeerIx px); // coop-resyncspread: 1 taken, 0 the transfer goes on (the mode holds), -1 the link closed
extern int g_test_epoch;
extern int g_test_epoch_resyncs;
extern std::int64_t g_test_press_since;
extern std::int64_t g_test_gate_put; // (coop-v04-apartback: NetplayTestGatePut)
extern int          g_test_gate_epoch;
extern std::int64_t g_test_press_start;
extern std::int64_t g_test_press_adopt;
extern std::string g_test_shot;
extern long        g_test_series_frame;
extern long        g_test_series_mark;
extern long        g_test_series_count;
extern long        g_test_series_from;
extern std::int64_t g_shot_due;
extern int          g_shot_walk_after;
extern std::int64_t g_test_lockstep_from;
extern std::int64_t g_test_press_lockstep; // coop-jointick: the press clock's lockstep start (kPressLockstepOwn: this copy's own, g_test_lockstep_from)
constexpr std::int64_t kPressLockstepOwn = -2;
std::int64_t           TestPressLockstepFrom();

bool StateFileLoadPending(); // coop-fixtures (below, with the state files)
void TestMenuPresses();

// coop-shotthread (l-local-play-houseout-seamless: the host series' 601 frames cost 29 ms a frame of PNG on his game thread,
// so his house-out replay ran at 61 ticks a second for 59-83 s and never gained on her 60): a taken frame's PNG is encoded and
// written on one writer thread. The readback stays on the game thread (it is the frame); the writer prints "frame written"
// once the file is on disk, so a test waiting on that line can open it. At most kShotQueueMax frames wait (the game thread
// blocks past that and says so once); the queue drains at exit. DC_NETPLAY_MUTATE=shots_inline (twin): written on the game
// thread, as before.

struct TakenShot {
    std::string                           path;
    std::vector<std::uint8_t>             rgba;
    std::uint32_t                         width = 0, height = 0;
    double                                readback_ms = 0.0;
    std::string                           same_as; // (the arrival hold's first frame: these pixels again, linked to it)
    std::chrono::steady_clock::time_point taken;
};

struct ShotWriter {
    std::mutex              lock;
    std::condition_variable changed;
    std::deque<TakenShot>   queue;
    bool                    busy = false, stopping = false, started = false, said_full = false;
    std::thread             thread;
    // The writer's "frame written" lines, said by the game thread (SayShotsDone): two threads printing to the one log
    // interleaved the game's own lines mid-line (run 4: "ecatchadback up: lockstep ..."), and the writer's flush held the
    // stream's lock against the game thread's next line.
    std::vector<std::string> done;
};
extern ShotWriter g_shots;
extern std::string g_replay_lines;
} // namespace netplay_internal
void PadProbe();
extern std::uint16_t g_player_pressed[coop::kMaxPlayers];
void MesPresses();
namespace netplay_internal {
extern std::vector<NetCommand> g_command_queue;
void CommandsEnd(bool closed); // coop-cmdqueue
void CommandsLand(PeerIx px);
std::size_t CommandsBack(std::int64_t from); // coop-lostword
void CommandsRejoin();                          // likewise

// coop-stabfix1 (soak seed 1342, join: OUT OF SYNC at 660 on random and stages): the sender of a catch-up records a command
// of its own on g_link.tick, which SoloTick has already moved on to the next tick as the game's step runs, and the joiner's
// replay applies it as that next tick starts (SoloTick, before its step). Applied at once here, it took effect in the step
// before: his local Georama parts menu, shut by his Circle mid catch-up (CoopGeoramaPartsMenuStep: the close applied in his own
// step returns 1 there), closed the town's menu one tick sooner on his copy than on hers, and the close's drawing (random
// draws a tick, from the town's mode 4 on) ran a tick apart; his next Triangle cut his run a draw longer: random 48bba50c
// against 12205ac8. A recorded command now waits, on the sender too, for the start of the tick it is recorded on, as it
// does on the replay and as a linked command waits for its frame. DC_NETPLAY_MUTATE=recorded_command_at_once (twin): at once.
struct RecordedCommand {
    int          player;
    NetCommand   command;
    std::int64_t tick;
};
extern std::vector<RecordedCommand> g_recorded_commands;
void ApplyCommand(const CatchRef &cx, PeerIx px, coop::PlayerNum player, const NetCommand &command, std::int64_t tick);
void Route(PeerIx px, bool presses_done = false); // (coop-join120b: the lockstep tick applies the test presses before its recordings)

// DC_NETPLAY_TEST_PRESS_FRAMES=1 (load-input-drift): each button this copy's pad starts to press, with the frame it is
// given to; a script's presses keep their spacing in frames whatever the delay did.
// coop-fx51a (coordinator 2026-11-05, b2: what a fixture load leaves behind): DC_QA_GLOBALS_DUMP=<regions>|<frames>|<dir> hashes
// each global <regions> lists (debug\build\globals-outside.py: the game's writable globals outside the state set) <frames>
// frames after each fixture load or save and writes "<name> <hash> [<bytes, for one of 4 KB or less>]" lines to
// <dir>\globals-p<player>-<n>.txt, n counting
// them (x-fixture-fidelity -Globals: the maker pair at its save + frames against the loader at its load + frames).
// warm-repeat-selftest's globals case diffs them by name: a fresh pair's load against a warm pair's after another row.
struct GlobalsDump {
    struct Region {
        std::uintptr_t offset;
        std::size_t    size;
        std::string    name;
    };
    std::vector<Region> regions;
    std::string         dir;
    int                 frames = 0;
    int                 loads = 0;
    long long           due = -1;
    bool                read = false;
};
extern GlobalsDump g_globals;
void GlobalsDumpAfterLoad();
void GlobalsDumpFrame();
extern std::int64_t g_state_file_applied;
extern bool g_building_started;
int CheckpointBuilding(const std::vector<unsigned char> &state);
extern bool g_floor_started;
void TestExit();
std::uint32_t TripChecksum();
void TickTrace(std::int64_t tick, const char *kind);
void SumLog(std::int64_t tick, std::uint32_t sum);
void TestTickDump(std::int64_t tick, const char *how);
void ApplyRecordedCommands(PeerIx px, const char *where);
void SoloTick(PeerIx px);
void TripFrameStart();
extern std::int64_t g_log_hold_tick, g_log_hold_by;
void LogHoldEnd();
bool PlaysOnToSplit(PeerIx px);

// coop-catchupdrop test hook (DC_NETPLAY_TEST_CATCH_GIVE_UP=P:MS[:N]): player P's copy gives its Nth catch-up (1: the
// first) up MS ms after it began there (closes, as its quiet clock would after kLoadWaitMs), once a run; the copy that
// takes the state holds its catch-up still till then (CatchGiveUpHolds: a stuck one, his "not walking yet" of Jep's 11-04
// third try). Its line says how much of the other copy's log came meanwhile (the partner log beside a waiting catch-up).
struct CatchGiveUp {
    int           player = -1, ms = 0, nth = 1;
    bool          done = false;
    std::uint64_t log_from = 0;
    bool          log_from_set = false;
};
CatchGiveUp &GiveUpTest();
bool PageDiffLink(PeerIx px);
void PageWhole(const CatchRef &cx);

void SnapJobPoll(const CatchRef &cx);
void SnapUnpackStart(const CatchRef &cx);  // coop-applyspread: the whole set's unpack on a thread of its own
bool SnapUnpackPending(const CatchRef &cx); // ... still under way: the apply waits for it
void SnapJobStart(const CatchRef &cx, const std::shared_ptr<SnapJob> &job);
bool PageStep(const CatchRef &cx);
bool CatchHostTick(PeerIx px);
// coop-onesender: what ServeArriver came to this tick.
enum class Served {
    kOnTheWay,  // the place to land, the state set or its wait
    kBegan,     // ... the first of it just now
    kPadsBegan, // the set is over: the first buttons pressed since went
    kPadsDue,   // the buttons since: the caller's, with the moment the two start together
    kNoSet,     // no state set can be taken here
    kRefused,   // the arriver could not take the set
};
Served ServeArriver(const CatchRef &cx, PeerIx px, const NetplayHello &hello, std::int64_t tick);
bool   ServePadsDue(const CatchRef &cx, PeerIx px, std::int64_t tick); // coop-onesender: the buttons pressed since: some due now
bool   JoinNear(const CatchRef &cx, std::int64_t tick);     // coop-onesender: the arriver near enough for J
void StallWatchStart();

struct StallWatchScope {
    StallWatchScope() {
        g_stall_watch.inside = true;
        g_stall_watch.calls++;
    }
    ~StallWatchScope() { g_stall_watch.inside = false; }
};
bool CatchJoinTick(PeerIx px);
} // namespace netplay_internal
bool NetplaySnapshotAvailable();
bool NetplayPeerLinking();
bool StarApplyWaits(const CatchRef &cx);
bool NetplayCatchingUp();
extern int g_own_black_key;
int OwnFloorKey();
int OwnArrivalPhase();
void FakeSteamPad();

void NatSteamTick(PeerIx px);
void PunchLogTick(PeerIx px);

// coop-snapshot stage 4: the co-op modules' heap objects the snapshot carries beside the state set, by id: the partner's
// camera (coop_camera.cpp; the lockstep's checksum reads its angle).
constexpr std::uint64_t kExtraPartnerCamera = 0xC0000001u;
constexpr std::uint64_t kExtraTownPlace = 0xC0000002u; // coop-localfix: her town place (CoopTownSyncBytes)
constexpr std::uint64_t kExtraLinkPads = 0xC0000003u;  // coop-splashmove: the link's pads as the set was taken (SnapPads)
constexpr std::uint64_t kExtraOpenGates = 0xC0000004u; // coop-gateopen: the floors whose gate is open (coop::OpenGatesBytes)
constexpr std::uint64_t kExtraTownPause = 0xC0000005u; // coop-mergecam: her town pause (CoopP2TownPauseBytes)
constexpr std::uint64_t kExtraHerGeorama = 0xC0000006u; // coop-stage4 r4: her own Georama (CoopGeoramaSyncBytes)
constexpr std::uint64_t kExtraSwapDefer = 0xC0000007u;  // coop-stage4 4e part 2: her event's due swap (CoopTownSwapDeferBytes)
constexpr std::uint64_t kExtraTalks = 0xC0000008u;      // opt8: every player's talk slot (CoopTownTalksBytes)
constexpr std::uint64_t kExtraScriptMenu = 0xC0000009u; // coop-small2 (9 in train 56: opt8 has 8): a script's menu open, carried local (CoopScriptMenuSyncBytes)
constexpr std::uint64_t kExtraQuests = 0xC000000Au;     // coop-pt1111e: the quests' progress (QuestsPartTake's text, its length first)
constexpr std::uint64_t kExtraDialog = 0xC000000Bu;     // coop-pt1111e: the dialog framework's sessions and windows (SnapDialogFill)
constexpr std::uint64_t kExtraClockWord = 0xC000000Du;  // boxclock: the lone town clock's recording word as the set was taken (CoopTownClockWordBytes)
constexpr std::uint64_t kExtraUraOpen = 0xC000000Cu;    // coop-choosing: the floors whose back half is unlocked (coop::UraOpenBytes)
constexpr std::uint64_t kExtraPartyHooks = 0xC000000Eu; // coop-gaprejoin: the party test hooks' progress (coop::PartyHooksBytes)
constexpr std::uint64_t kExtraScriptDirs = 0xC0000010u;   // coop-splitoverlay: the event scripts' folders (SnapScriptDirsFill)
constexpr std::uint64_t kExtraReady = 0xC0000011u;        // coop-storyresync: an open story start's ready check (CoopWorldsReadyExtra)
constexpr std::uint64_t kExtraPackRecords = 0xC000000Fu; // coop-splitoverlay: the pack records of the packs in the set (SnapPackRecordsFill)
constexpr std::uint64_t kExtraSceneReads = 0xC0000012u;  // coop-joinnpc: a scene's pack reads, every mode (CoopWorldsSceneReadsBytes)
std::vector<SnapshotExtra> SnapExtras();
extern bool g_state_file_applying;
namespace coop {

void OwnSoundApplyBefore(); // coop-soundset (coop_ownlook.cpp): the special sound set, each copy's own across an apply
void OwnSoundApplyAfter();
void OwnSoundFrame();
void OwnLookApplyBefore(); // coop-wave4 (coop_ownlook.cpp): the message look, each copy's own across an apply
void OwnLookApplyAfter();
void OwnLookFrame();
} // namespace coop
bool StateSetApplyCore(const std::vector<unsigned char> &unpacked, std::string &why, std::size_t *regions, std::size_t *bytes, coop::TakeWhy take);
void StateSetAfterApply(const CatchRef &cx, PeerIx px, coop::TakeWhy take);
void SnapFrameStart(const CatchRef &cx, PeerIx px);

void StarDrop(PeerIx px, coop::PlayerNum player, std::int64_t tick, const char *why, bool apart = false); // coop-six wave 4 (4f): wave 3's T9 (below), for StarJoinEnd
namespace netplay_internal {

void NatCodecCheck(); // coop-natcode (tests)

struct CatchCtx {
    Catch c;
    Snap  s;
    Solo  so;
};

// coop-peerargs (fable-netreview row 5): the catch-up a function serves is its argument, never globals a caller swaps in (the old CatchScope
// and StarJoinDatagram did; a call in the wrong scope served the wrong player's). The own lockstep's (RootCatch) or a star join's (its CatchCtx, star: true).
struct CatchRef {
    Catch &c;
    Snap  &s;
    Solo  &so;
    bool   star; // a star join's (was g_star_blob)
};
CatchRef RootCatch(); // the own lockstep's (code that serves no join's catch-up)

// How late a joiner's pads come: the tick they were last nearer, and how many ticks behind they were then.
struct JoinLate {
    std::int64_t at = -1, behind = 0;
};
struct StarJoin {
    bool         want = false; // its Hello asked (taken at this tick's end)
    bool         on = false;
    int          peer = -1;
    int          player = 0;
    std::int64_t from = -1; // the recording's first tick
    std::int64_t join = -1; // J, once named
    bool         last_sent = false;
    bool         pick_sent = false;
    int          pick = -1; // its lobby seat's member (LateJoin + JoinPickTake at the join's start: the lobby's pick word is one for all joins)
    bool         back = false;  // coop-six wave 4 (4g): a player that left the group by a split, back in its zone (StarBack): no seat, pick or bag again
    bool         cut = false;   // coop-samewalk: and on a floor, its own arrival under way as the join forms (its Hello's arrival_cut): it walks on at J
    bool         stand_held = false; // coop-gatewalk: a cut join's stand, held till J says whether its arrival walks on (then none) or was over (then it)
    NetCommand   stand{};
    std::string  pick_name;
    std::chrono::steady_clock::time_point began{};
    std::unique_ptr<CatchCtx> ctx;
    int                       rec_copies = -1; // coop-replayseats: the group's set its recording last got
    std::uint8_t              rec_quits = 0;   // coop-rejointwin3: and the group's marks of who quit
    std::int64_t              rec_live[coop::kMaxPlayers] = {}; // coop-sixdesync: each player's first own tick its recording last got
    bool                      members_asked = false; // R1 step 2: its join's kCmdMembers queued (J named once a frame takes it)
    JoinLate                  late;                  // coop-joinresend: how late its pads of the lockstep it joins come
};
extern StarJoin g_sjs[kNetSocketPeers];
bool StarJoinAny();
void StarJoinTestCommandAt(std::int64_t frame, NetCommand &command);
bool StarJoinMembersPlaced(const NetCommand &command, std::int64_t frame); // R1 step 2: a join's kCmdMembers on frame: J = frame + 1

// The host, no join served and no load going: the first joiner waiting in T10's queue is taken at once (its load if it asks one, else its
// star join), not at its next Hello (twice a second: four joins in turn lost up to 2 s that way, past the lobby 3+3's budget). One that
// is gone or in the lockstep already leaves the queue.
bool JoinLoadHostAnswers(const CatchRef &cx, PeerIx px, const NetplayHello &mine);
bool JoinLoadUnread(PeerIx px); // the friend's copy: no load of player 1's could be read: it gives up its join
bool LoneHostLoads();   // coop-seattwo
void JoinLoadStarTick(); // coop-seattwo
NetplayHello HelloMake(const CatchRef &cx, PeerIx px, bool fresh);
void ServeFrameStart(PeerIx px);
extern bool g_state_load_pending;
bool dc_coop_ring_chooser_up();
void TestHostMenuFrame();
void StateFileFrameStart(PeerIx px);
// coop-v04-steps (slice 1): a leave on this copy alone of a player gone from its link (netplay_link.cpp: Close, NetplayPeerGoneApart): the
// site's facts its steps read. quit: their word they are gone (Quit: their member free), else a drop.
struct AloneLeave {
    const CatchRef *cx = nullptr;          // (the catch-up it serves; kept alive by the site across LeaveAlone)
    PeerIx          px = PeerIx::Zero();   // the link whose player is gone (its hello: the notice's name)
    const char     *why = "";
    const char     *release_how = "";      // (a quit's member release, its log)
    bool            opener = false;        // its opening ends here
    bool            forget = false;        // its per-player tables (PlayerForget)
    bool            seat = false;          // the host's lobby frees its seat
    bool            seat_keep = true;      // (kept for its player to take back while free; a Quit Game's outright)
    bool            apart_dropped = false; // the session Dropped from Apart (no link to close: NetplayPeerGoneApart)
};
void LeaveAlone(const AloneLeave &a, bool quit, std::uint8_t players, const char *site); // (players: bit player - 1; none: its session alone)
// coop-v04-steps (slice 4, netplay_link.cpp): the host's link of a joiner past the pair as a return (ReturnPart::StarLinks): the peer's
// session, and by its site the player's seat (seat_player, 0 none), its quit forgotten and its split pane back.
void LinkReturnStar(PeerIx px, int player, int seat_player, bool quit_back, bool pane, const char *site);
} // namespace netplay_internal
bool NetplayStateFileLoaded();
bool NetplayStateFileChecked();
extern std::string                           g_seat_refused;
extern std::string                           g_title_note;
extern std::chrono::steady_clock::time_point g_title_note_until;
void ApplyQuit(coop::PlayerNum player, const NetCommand &, std::int64_t tick);
extern std::uint8_t g_quit_out; // coop-quitgone (netplay_hold.cpp)
void ReleaseGoneMember(const CatchRef &cx, coop::PlayerNum player, const char *how); // coop-quitgone (netplay_hold.cpp)
extern bool g_quit_at_title_due;
void QuitAtTitleTick();
void JoinCancelTick(PeerIx px);
void NatLostTick();

// coop-falsedrop (a landing's 17 copies at once: copy A dropped copy B at tick 181 while B's game was held by its state set's
// save, B's keepalive silent 5.5 s on the loaded PC; it passes unloaded): the wait for the other copy's tick gave the link up
// on silence alone, 5 s with no Busy, though the other was still there. Jep's rule (2026-11-17): never a drop from silence
// alone; a slow PC, a long load or a save must never drop anyone. Now, as the apart check-in does (coop_worlds.cpp
// QuietWatchTick): quiet for kCheckInAfterMs, this copy checks in: kCheckProbes probes (its own pads sent again, which the other's
// link answers with its own, or its keepalive's Busy while its game is held), the gaps growing, and any word of the link's at
// any point ends the check. Unanswered, the transport is asked (NetSocketPeerTransport): gone only when it says the connection
// is closed (Steam's session closed or failed; the system's word that a datagram found no one at the other's UDP port; or,
// where UDP cannot tell, nothing at all heard for kCheckUnknownSilentMs), or when the other's own Hellos say its side of the
// link is closed (a new session). A connection that still says open keeps the check going: a new round, never a drop.
constexpr int kCheckInAfterMs = 2000;
constexpr int kCheckProbes = 5;

struct LinkCheck {
    int                                   probes = 0; // probes sent this round (0 with rounds 0: no check under way)
    int                                   rounds = 0; // rounds the transport said open
    long long                             resets = 0, heard = 0;
    std::chrono::steady_clock::time_point next{}, heard_at{}, began{};
};
// probes false (coop-hostsilent: a copy apart from a silent host, its link down): no probe sent, its Hellos the probe; the rest alike.
bool LinkedCheckIn(PeerIx px, LinkCheck &c, std::int64_t tick, long long quiet, int after, bool probes = true);

// The host's wait for a tick in a star: each copy whose pad has not come is checked on by itself, in its own scope (its Leave,
// its silence and the check-in's probes, as the one peer's are below). True when one is gone (the set changed: look again).
bool HoldAllowed(PeerIx px, coop::PlayerNum player, std::int64_t tick);                                          // coop-dropfreeze (below)
void HoldBegin(coop::PlayerNum player, std::int64_t tick, long long quiet, const LinkCheck &check, long long busy_ms = -1, long long talking_ms = -1,
               long long own_paused_ms = 0); // (below; v03pt2 G9e: own_paused_ms, this copy's own pauses in the wait)
bool PeerLoading(PeerIx px);
long long HeardQuietMs(std::chrono::steady_clock::time_point since, std::chrono::steady_clock::time_point now);
bool StarWaitStep(std::int64_t tick, LinkCheck *checks);
extern std::int64_t g_hostless_out_at[coop::kMaxPlayers];
extern std::int64_t g_test_command_placed_tick;
void FreezeTest(std::int64_t tick);
void HubFreezeTest(); // coop-v04-relay (DC_NETPLAY_TEST_FREEZE=hub:MS, from Receive)
constexpr int kHoldWires = 40;
#pragma pack(push, 1)
struct HoldWire {
    std::uint8_t player; // whose pad
    std::uint8_t mask;   // the tick's copies the record holds (bit player - 1)
    Entry        e;      // (its frame the tick)
};

struct LinkHoldPacket {
    std::uint32_t magic;
    std::uint32_t player;  // the sender (the host)
    std::uint32_t session;
    std::uint32_t held;    // the player held
    std::uint32_t from;    // the first held tick
    std::uint32_t held_to; // the host's last tick played (kNone: none yet)
    std::uint32_t release; // the tick its pads count again (kNone: not named yet)
    std::uint32_t base;    // the record's first tick for this hold
    std::uint32_t count;
    HoldWire      wires[kHoldWires];
};
#pragma pack(pop)
static_assert(sizeof(LinkHoldPacket) <= sizeof(Chunk), "a hold packet fits the receive buffer");

// One tick of the lockstep as the host played it: every copy's pad and command.
struct PlayedTick {
    std::int64_t tick = -1;
    std::uint8_t mask = 0;
    Entry        pads[coop::kMaxPlayers] = {};
};
extern std::deque<PlayedTick>  g_played;

// The held copy's side.
struct LinkHeld {
    bool                                  in = false;
    bool                                  cannot = false;
    char                                  why[96] = "";
    std::int64_t                          from = -1, release = -1, held_to = -1, base = -1, have_to = -1, began_tick = -1;
    std::int64_t                          done_from = -1; // the last hold played through (its late packets are not a new one)
    std::vector<PlayedTick>               got;            // from base
    std::vector<std::uint8_t>             have;           // the pads come of each tick (bit player - 1)
    std::chrono::steady_clock::time_point report_at{}, began{};
};
extern LinkHeld g_held;
bool HeldNoTrips();
bool HoldsAny();
bool ApartSilentOut(); // coop-hostsilent: the host: a player whose copy went on apart through a silence is still out of its lockstep (test pacing)
void HoldReset();
bool HostHolds(coop::MaybePlayer player, std::int64_t tick);
std::uint32_t HostHave(coop::MaybePlayer player);
void HoldBeat();
void HostHasHeard(const CatchRef &cx, PeerIx px, std::uint32_t have, std::uint16_t silence_ms);
// coop-silencehold: a datagram of px's link came (before its word_at moves); px's silence time now; a link's start; a hold's or apart's log line
void SilenceGapNote(PeerIx px, std::chrono::steady_clock::time_point now);
int  SilenceHoldMs(PeerIx px);
void SilenceGapReset(PeerIx px);
void SilenceSay(PeerIx px);
bool HostHasBehind();
bool HoldWordDue(PeerIx px, std::int64_t tick);
InputPadState HoldPadOf(const Entry &entry);
void HoldRecordPlayed(std::int64_t tick, std::uint8_t copies, const NetCommand *commands);
bool HoldsTick(PeerIx px, std::int64_t tick);
void HoldsServe();
void HoldReceive(std::uint32_t magic, const unsigned char *buffer, int got, int from);
bool HeldSkipsInput(std::int64_t frame);
bool HeldTick(PeerIx px, std::int64_t tick, bool &link_down);
const PlayedTick *HeldPlayed(std::int64_t tick);
bool NetplayHeldReplaying();
void NetplayTiming(const char *what);
int NetplayPairPartner();
bool NetplaySeatPlays(coop::MaybePlayer player);
std::int64_t NetplayLinkTick();
void NetplayTestShot(const char *path);
int NetplayLocalPlayer();
std::string NetplayPlayerName(coop::MaybePlayer player);
std::string NetplayShownName(coop::MaybePlayer player);
int NetplayHostlessLeader();
bool NetplayHostRelaysOnly();
void NetplayResyncEntranceMerge(bool merge);
int MarkFloorScenesSeen(int map, int up_to);
bool NetplayLinkedByCatchup();
bool NetplayCatchupSetting();
bool NetplayArrivalHold(PeerIx px);
void NetplayGoToFloor(int map, int floor);
void NetplayGoToTown(int map);
void NetplayStopThreads();
void NetplayExitSaySends();
int NetplayOwnPlayer();
int NetplayLinkPlayer(); // (coop-whoami: co-op code reads coop::LinkedAs())
namespace netplay_internal {

// One client's address entry on the main menu (SELECT opens it): Up/Down change the last character
// (0-9 and the dot), Right adds one, Left (or Backspace) takes the last off, Cross or Start (Return)
// joins at it, Circle or Triangle (Tab) closes it; a keyboard's digit and dot keys type. It starts
// from the address joined last time (game.netplay_peer), else this PC's own up to its last dot.
// A NAT code: an IPv4 address and port in base 30: 0-9 and the letters but B, I, L, O, S and Z, which read as 8, 1, 1,
// 0, 5 and 2 (coop-natcode, Jep, 2026-10-28: a friend typed 1 for I and joined a wrong port; base 36 since 2026-10-25).
// 8 characters ("K3F9-Q2XY") when the router kept a port near the game's (kNatPortBase up to 151 above it: the address
// times 152 plus that, under 30^8), else 10 ("K3F9Q-2XY7M": the address's 32 bits and the port's 16, under 30^10), so
// every port has a code (STUN gave Jep 11169, 29380, 31392: all 10). A typed look-alike is refused, never read as its twin.
constexpr char     kNatDigits[] = "0123456789ACDEFGHJKMNPQRTUVWXY";
constexpr unsigned kNatBase = sizeof kNatDigits - 1;
} // namespace netplay_internal
namespace {
static_assert(kNatBase == 30, "the code lengths are worked out for base 30");
} // namespace
namespace netplay_internal {

struct AddressEntry {
    bool          open = false;
    bool          code = false; // a NAT code (kNatDigits), not an address
    bool          swallow = false; // the buttons that closed it, held: the menu must not see them
    std::string   text;
    std::string   note;
    std::uint16_t last = 0;
    bool          keys[37] = {}; // 0-9 and the dot, then A-Z
    bool          steam = false; // looking for a Steam friend hosting (Square)
    bool          port = false;  // coop-upnp: an address may end in ":port" (a host whose router forwarded another port)
    bool          colon_key = false;
};
extern AddressEntry g_entry;
} // namespace netplay_internal
const char *NetplayTitleNote();
namespace netplay_internal {
extern dc::platform::Config g_shared;
} // namespace netplay_internal
void NetplayProfileNameTick(PeerIx px, std::int64_t tick);
void NetplayOwnOptionsTick(PeerIx px, std::int64_t tick);
void NetplayOwnOptionsFromCheckpoint(const std::vector<unsigned char> &state); // coop-fishjoin: a join with no state set: this copy's row as its checkpoint has it
void NetplaySharedSettingsLinked();
void NetplaySharedSettingsEnded();
void NetplayAdoptSession(bool on);
void NetplayLobbyStartedWindow(int host_pad);
int NetplayLinkPlayers();
bool NetplayLobbyServesSeatJoin();

// NAT by Steam, each tick: the host puts its code in its lobby and punches towards the code a guest sends; a guest sends
// its own code to the host over Steam until the link is up, and after 15 s without one takes the Steam relay.
// coop-wave7 (six-players.md Y3: Steam for six): a NAT > Steam host took one friend's code (g_nat_friend) and punched towards it only
// until the link was up, so once player 2 played, a later friend's code over Steam (player 3-6 joining the game under way) was never
// read and this router was never opened to their Hello. Now, linked, each later friend's code is taken beside the first's and punched
// towards (as the first's, every 250 ms) until a peer of the link is at it (its Hello came: the star join is under way) or 60 s pass;
// player 2's code and peer are left as they are. Steam itself runs only while the lobby screen is open with a seat free (coop_lobby's
// SteamGate). DC_NETPLAY_MUTATE=nat_one_friend (twin): no code taken once linked, as before. Test hook DC_NETPLAY_TEST_NAT_HEARD=T:ADDRESS:PORT:
// at link tick T a later friend's code is heard, as if over Steam (no Steam in the tests).
struct NatLater {
    std::string                           address;
    std::chrono::steady_clock::time_point heard{}, punched{};
    bool                                  said = false;
};
extern std::vector<NatLater> g_nat_later;
void NetplayQueueCommand(const NetCommand &command);
void NetplaySetCommandHandler(std::uint8_t kind, NetCommandHandler handler);
void NetplayTestSeriesMark();

int CoopTownRoomModeNow(); // coop_town.cpp: a house's own mode (-1 outdoors)
