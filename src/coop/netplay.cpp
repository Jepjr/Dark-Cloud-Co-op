// netplay.cpp: the lockstep's core: the link and its settings, the pads, the commands, NetplayTick and the game's calls.
#include "coop/netplay_internal.hpp"
#include "coop/coop_members.hpp" // ShownMember
#include "coop/coop_state.hpp"
#include "platform/glyphs.hpp" // coop-padart: the style the art takes (logged)

std::chrono::steady_clock::time_point g_wait_began{}; // this tick's wait for the other copies' pads (NetplayTick), for StarWaitStep
COOP_LOCAL(g_wait_began, "this copy's wall-clock timing");
namespace netplay_internal {
StallWatch g_stall_watch;
COOP_LOCAL(g_stall_watch, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// coop-small1b: where the netplay tick's own time goes, part by part (a part runs from its TickPart to the next), for the
// long-frame line (coop_town's "a N ms wait between frames"; NetplayTickPartsSay). Only the game thread marks; a few clock
// reads a tick.
struct TickParts {
    const char                                  *at = nullptr;
    std::chrono::steady_clock::time_point        since{};
    std::vector<std::pair<const char *, double>> ms; // since the last NetplayTickPartsSay
    std::vector<std::pair<const char *, double>> window; // coop-apartfps: since the last NetplayTickPartsWindow (tick-stats)
};
TickParts g_tick_parts;
COOP_LOCAL(g_tick_parts, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void TickPart(const char *name) {
    const auto now = std::chrono::steady_clock::now();

    if (g_tick_parts.at != nullptr) {
        const double spent = std::chrono::duration<double, std::milli>(now - g_tick_parts.since).count();
        bool         found = false;

        for (auto &part : g_tick_parts.ms) {
            if (part.first == g_tick_parts.at) {
                part.second += spent;
                found = true;
                break;
            }
        }
        if (!found) {
            g_tick_parts.ms.emplace_back(g_tick_parts.at, spent);
        }
        found = false;
        for (auto &part : g_tick_parts.window) {
            if (part.first == g_tick_parts.at) {
                part.second += spent;
                found = true;
                break;
            }
        }
        if (!found) {
            g_tick_parts.window.emplace_back(g_tick_parts.at, spent);
        }
    }
    g_tick_parts.at = name;
    g_tick_parts.since = now;
}

struct TickPartsScope {
    TickPartsScope() { TickPart("its start"); }
    ~TickPartsScope() { TickPart(nullptr); }
};
} // namespace
namespace netplay_internal {

void StallWhere(const char *where) {
    g_stall_watch.where = where;
    TickPart(where);
}

// (the watch's counts in Receive only while the test switch is on: a player's copy does none of this)
bool StallWatchOn() {
    static const bool on = TestEnvInt("DC_NETPLAY_TEST_STALL_WATCH", 0) > 0;
    return on;
}

// One client (game.netplay 3, or DC_NETPLAY=3: the LAN pack's "Play Dark Cloud (LAN).cmd"): a copy that starts or
// loads a game is player 1, a host listening for anyone; one whose main menu's Join was picked, with an address
// typed there (NetplayTitleJoin), is player 2 at that address. 0 until one or the other.
int         g_role = 0;
COOP_LOCAL(g_role, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::string g_join_peer;
COOP_LOCAL(g_join_peer, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// The title's Multi-player > Host (NetplayTitleHost): 0 not picked (a game started or loaded hosts both ways, as before),
// 1 IP only (no Steam lobby; coop-upnp: the router asked to forward the port, netplay_upnp.hpp), 2 Steam, 3 Local (IP on
// this PC; player 2's copy started by this one, netplay_local.hpp).
int         g_host_via = 0;
COOP_LOCAL(g_host_via, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-lobby: this copy hosts a lobby (its own Start-on-a-controller starts the players' windows, so Local's spawn at the
// game's start stays out), and the lobby started a window for a player on this PC (this copy then keeps its own controller,
// as Local's player 1 does).
bool g_lobby_hosts = false;
COOP_LOCAL(g_lobby_hosts, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-lobby: the address entry's Square asked for JOIN > STEAM's list (the title menu opens it: NetplayTitleTakeSteamList).
bool g_entry_steam_list = false;
COOP_LOCAL(g_entry_steam_list, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool g_lobby_spawned = false;
COOP_LOCAL(g_lobby_spawned, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
int  g_lobby_pad = -1; // coop-lanpack7: the host's lobby's own controller (NetplayLobbyPinPad), or -1
COOP_LOCAL(g_lobby_pad, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::vector<HandOff> g_handoffs;
COOP_LOCAL(g_handoffs, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
int         g_local_pad = 0; // Local: player 1's controller, the one pressed on the title when Local was picked
COOP_LOCAL(g_local_pad, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// One client (Jep, 2026-10-21): a copy started with no online setting (Play Dark Cloud.cmd) is single player until the
// title's Multi-player commits to a way (Host or Local Start/Continue, a Join); this run is then one client
// (DC_NETPLAY=3) with the online launchers' settings for the session only (MenuOnline), and Back undoes it.
bool        g_menu_online = false;
COOP_LOCAL(g_menu_online, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// NAT codes (Multi-player > Host or Join > NAT > Code; Jep, 2026-10-21): 1 hosting, 2 joining by a code; the host's
// friend's mapped address ("a.b.c.d:port") it punches towards until the link is up (NetSocketPunch).
int         g_nat = 0; // 1 hosting by code, 2 joining by code, 3 hosting by Steam, 4 joining by Steam
COOP_LOCAL(g_nat, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::string g_nat_friend;
COOP_LOCAL(g_nat_friend, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::uint64_t g_nat_steam_host = 0; // joining by Steam: the host, for the code and the fallback
COOP_LOCAL(g_nat_steam_host, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool        g_nat_published = false; // hosting by Steam: this host's code is in its lobby
COOP_LOCAL(g_nat_published, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
NatSteamTimes g_nat_times;
COOP_LOCAL(g_nat_times, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
long long NatSince() {
    if (g_nat_times.picked == std::chrono::steady_clock::time_point{}) {
        g_nat_times.picked = std::chrono::steady_clock::now();
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_nat_times.picked).count();
}
PunchLog g_punch;
COOP_LOCAL(g_punch, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-natonly (Jep, 2026-10-29: Steam is the NAT handoff only, it never carries play): Steam's own ways in (Host > Steam,
// Join > Steam, the address entry's Square, an invite taken) go by NAT > Steam: Steam finds the friend and the two swap
// codes, and play goes direct (or not at all). nat: 3 hosting, 4 joining. DC_NETPLAY_MUTATE=steam_plays (twin): play over
// Steam, as before.
bool SteamAsNat(int nat, const char *way) {
    if (NetplayMutated("steam_plays")) {
        return false;
    }
    const bool was = g_nat == nat;

    g_nat = nat;
    g_nat_times = NatSteamTimes{}; // (a search again: its 20 s from now)
    g_punch = PunchLog{};
    NatSince();
    if (!was) {
        std::fprintf(stderr, "netplay: %s goes by NAT > Steam: Steam hands the codes over, play goes direct\n", way);
    }
    return true;
}

// coop-apartfps (Jep's rc1 playtest: alone in the mayor's house after a split, player 1's copy ran 40.9 tps with "netplay wait 20.01" ms a
// tick, 144 fps down to 20): the environment's switches here are read once a job (COOP_TEST_SWITCH), not on every call. Each getenv scans
// the process's environment under the CRT's lock, and NetplayRole (worlds' MyRole() and Self(), the storage's Me()) is a whole Settings(): eight of them
// a call, 10-20 us. The apart slot scan asked it for each of the storage's 120 slots every tick: 2.3 ms a tick on the host's copy apart and
// 4.4 on the other's on the x-apart-fps fixture (headless, no draw; tick-stats' netplay tick's parts), more where the environment is larger.
// A player's environment never changes these in a run (netplay_local's SetEnvironmentVariableA, for a child, is not the CRT's getenv).
// DC_NETPLAY_MUTATE=settings_env_each_call (twin, x-apart-fps~env): read on every call, as before.
LinkSettings Settings() {
    const dc::platform::Config &config = dc::platform::ConfigGet();
    LinkSettings  out{config.netplay, config.netplay_peer, config.netplay_port};
    COOP_TEST_SWITCH(bool, each_call, NetplayMutated("settings_env_each_call"));
    COOP_TEST_SWITCH(int, env_netplay, TestEnvInt("DC_NETPLAY", -1000));
    COOP_TEST_SWITCH(bool, env_plain_online, TestEnvIs("DC_NETPLAY_MUTATE", "plain_online"));
    COOP_TEST_SWITCH(const char *, env_peer, TestEnv("DC_NETPLAY_PEER"));
    COOP_TEST_SWITCH(int, env_port, TestEnvInt("DC_NETPLAY_PORT", -1000));
    COOP_TEST_SWITCH(int, env_delay, TestEnvInt("DC_NETPLAY_DELAY", -1000));
    COOP_TEST_SWITCH(bool, env_join_menu, TestEnvOn("DC_NETPLAY_JOIN_MENU"));

    if (each_call) {
        env_netplay = TestEnvInt("DC_NETPLAY", -1000);
        env_plain_online = TestEnvIs("DC_NETPLAY_MUTATE", "plain_online");
        env_peer = TestEnv("DC_NETPLAY_PEER");
        env_port = TestEnvInt("DC_NETPLAY_PORT", -1000);
        env_delay = TestEnvInt("DC_NETPLAY_DELAY", -1000);
        env_join_menu = TestEnvOn("DC_NETPLAY_JOIN_MENU");
    }
    out.netplay = env_netplay != -1000 ? env_netplay : out.netplay;
    if (out.netplay == 0 && (g_menu_online || env_plain_online)) {
        out.netplay = 3; // (plain_online: the test's twin, a plain copy always online)
    }
    if (env_peer != nullptr) {
        out.peer = env_peer;
    }
    out.port = env_port != -1000 ? env_port : out.port;
    out.delay = env_delay != -1000 ? env_delay : out.delay;
    out.join_menu = env_join_menu;

    if (out.netplay == 3) {
        out.one_client = true;
        out.netplay = g_role == 2 ? 2 : 1;
        out.peer = g_role == 2 ? g_join_peer : "any";
        out.join_menu = g_role != 1;
    }

    return out;
}

// Player 2's main-menu Join (NetplayTitleJoin): whether the launcher asked for it (or one client has not yet
// hosted), and whether it was picked.
bool JoinMenu() {
    const LinkSettings config = Settings();

    return (config.netplay == 2 || config.one_client) && config.join_menu;
}

bool g_join_picked = false;
COOP_LOCAL(g_join_picked, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// One client (one player on this PC): the controller last pressed, not always the first. Jep's host PC lists two
// "Xbox One Controller" pads (045e:02ff) with Steam running, the first of them not the one in his hands, so the first
// alone left his pad dead (2026-10-21). The keyboard folds into the first. Local only: the pad read is what the link sends.
// DC_NETPLAY_MUTATE=first_pad_only (the test's twin): always the first.
// Local's player 2 (DC_NETPLAY_LOCAL_CLAIM): the first controller, not player 1's, with a button pressed (or its stick
// pushed, as ActivePad takes it); -1 until one
// is (its input then reads released: OwnInput). Player 1's keyboard reaches player 1's window, which has the focus.
// DC_NETPLAY_MUTATE=local_port_pads (the test's twin): controller 2 by port, as before.
int PadNamed(const char *variable, int number);

int ClaimPad(int except) {
    COOP_LOCAL_FN(own) static int claimed = -1;

    if (NetplayMutated("local_port_pads")) {
        return 1;
    }
    except = PadNamed("DC_NETPLAY_LOCAL_CLAIM_DEVICE", except); // (player 1's controller by its device)
    for (int i = 0; i < kInputPadCount && claimed < 0; i++) {
        InputPadState state = InputGetPad(i);

        bool          stick = std::abs((int) state.left_x - 128) > 60 || std::abs((int) state.left_y - 128) > 60;

        if (i != except && state.connected && (state.buttons != 0 || stick)) {
            claimed = i;
            std::fprintf(stderr, "netplay: local: player 2 claimed controller %d\n", i + 1);
        }
    }
    return claimed;
}
} // namespace
namespace netplay_internal {

int ActivePad() {
    COOP_LOCAL_FN(own) static int active = 0;

    if (NetplayMutated("first_pad_only")) {
        return 0;
    }
    // coop-pt6c-lobbyseat test hook (DC_NETPLAY_TEST_ACTIVE_PAD=N): the lone player last pressed controller N (Jep's: 4), no device needed
    if (static const int test = TestEnvInt("DC_NETPLAY_TEST_ACTIVE_PAD", 0); test > 0 && test <= kInputPadCount) {
        return test - 1;
    }

    // coop-padpick: each pad as itself (a lone player's pad 0 adds the others: read merged, it would win every press).
    const bool merged = InputPadsMerged();

    InputSetPadsMerged(false);
    for (int i = 0; i < kInputPadCount; i++) {
        InputPadState state = InputGetPad(i);
        bool          stick = std::abs((int) state.left_x - 128) > 60 || std::abs((int) state.left_y - 128) > 60;

        if (state.connected && (state.buttons != 0 || stick)) {
            if (i != active) {
                std::fprintf(stderr, "netplay: one client plays controller %d (it was pressed)\n", i + 1);
                active = i;
            }
            break;
        }
    }
    InputSetPadsMerged(merged);

    return active;
}
} // namespace netplay_internal
namespace {

// Local's player 2's copy: the controller player 1's copy named by its device (DC_NETPLAY_LOCAL_PAD_DEVICE for the lobby's
// hand-off, DC_NETPLAY_LOCAL_CLAIM_DEVICE for the controller a claim passes over), as this copy numbers it; -1 not open
// here (yet). Each copy numbers the pads in the order it opened them, so two of one make ("Xbox One Controller" twice,
// Jep's PC) can swap numbers between the copies: his pack 7 playtest, 2026-11-02, P2's copy took "controller 2", which
// there was P1's pad, and P1's pad played both. (No twin: two pads of one make need real devices, so the untested
// pad_by_number mutation was dropped, train 50's audit.)
int PadNamed(const char *variable, int number) {
    static const char *const handed = TestEnv("DC_NETPLAY_LOCAL_PAD_DEVICE");
    static const char *const claim = TestEnv("DC_NETPLAY_LOCAL_CLAIM_DEVICE");
    const char *const        device = std::strcmp(variable, "DC_NETPLAY_LOCAL_PAD_DEVICE") == 0 ? handed : claim;

    if (device == nullptr || device[0] == '\0') {
        return number; // (no device name given: the copies agree on the numbers, or nothing better is known)
    }
    const int here = NetplayPadOfDevice(device);
    COOP_LOCAL_FN(log) static int said[2] = {-2, -2};
    int       &last = said[device == handed ? 0 : 1];

    if (here != last) {
        last = here;
        std::fprintf(stderr, "netplay: local: %s %s is controller %d on this copy (player 1's copy numbered it %d)\n",
                     device == handed ? "the handed controller" : "player 1's controller", device, here + 1, number + 1);
    }
    return here;
}

// coop-padpick (Jep, 2026-11-12): a lone player (one player on this PC, no controller handed to anyone else) is played
// by every connected controller at once, with the keyboard and mouse, on every screen: Kazarov's pad 0 then reads them
// all (InputSetPadsMerged). Chronicle reads player 1 from pad 0 alone (the first controller opened), and one client read
// only the controller last pressed, which Chronicle's own screens never saw: Jep's v0.1.1 install (an Azeron keypad
// opened first, two Xbox pads) had dead Xbox pads in OPTION, and the lobby kept him on one pad. Picking a controller per
// player is only for players to hand pads to: Local's two copies, a lobby (open, or started with another seat on this
// PC), a copy bound to one (input.controller, DC_NETPLAY_PAD), two copies numbered by game.netplay 1/2.
// Returns why it is not lone, or nullptr. DC_NETPLAY_MUTATE=pads_unmerged (the twin): never merged, as before;
// pads_always_merged (l-lobby -Case handed's twin): merged even with controllers handed out.
const char *PadsHandedOut() {
    static const int  pad = TestEnvInt("DC_NETPLAY_PAD", 0);
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0 || TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1) >= 0;
    const LinkSettings settings = Settings();

    if (NetplayMutated("pads_always_merged")) {
        return nullptr;
    }
    if (NetplayMutated("pads_unmerged")) {
        return "pads_unmerged (test twin)";
    }
    if (pad > 0 || dc::platform::ConfigGet().controller != 0) {
        return "this copy is bound to one controller";
    }
    if (handed || g_host_via == 3 || g_lobby_spawned) {
        return "another copy on this PC has a controller";
    }
    if (g_lobby_pad >= 0) {
        return "the lobby gave each seat its controller";
    }
    if (settings.netplay != 0 && !settings.one_client) {
        return "two copies numbered by game.netplay";
    }
    return nullptr;
}

// coop-padart (Jep's 12-01 split playtest: "showing PS5 controls despite player one being xbox one controller. A PS4/5 controller is
// plugged in though"): the button art (Chronicle's glyphs::Find, Kazarov's InputActiveGlyphFamily) followed the first controller this
// process opened (Kazarov's pad 0), the same in every copy on the PC, whoever played it. Each copy's art now follows its own player's
// controller (the one its screens read, NetplayScreenPadIndex; a lone player's, the one last pressed), so in split every pane and in
// multi screen every window shows its own player's pad. DC_NETPLAY_MUTATE=padart_first_pad (twin): the first one opened, as before.
void GlyphPadTick() {
    const int          pad = NetplayMutated("padart_first_pad") ? -1 : NetplayScreenPadIndex();
    const std::string  style = glyphs::CurrentStyle(); // (the style the last poll found: the pad set a tick ago)
    COOP_LOCAL_FN(log) static int         said = -2;
    COOP_LOCAL_FN(log) static std::string said_style;

    InputSetGlyphPad(pad);
    if (pad != said || style != said_style) {
        said = pad;
        said_style = style;
        std::fprintf(stderr, "netplay: pads: the button art follows controller %d (%s): style '%s'\n", pad + 1,
                     pad < 0 ? "the first one opened" : "this copy's own player's", style.c_str());
    }
}

// Each tick, before the pads are read (NetplayPad): merged while lone.
void PadsMergeTick() {
    const char *why = PadsHandedOut();
    COOP_LOCAL_FN(log) static int  said = -1;

    InputSetPadsMerged(why == nullptr);
    if (why == nullptr) {
        ActivePad(); // (still followed: a lone player's rumble, and the lobby's host seat when one opens)
    }
    GlyphPadTick();
    if (said != (why == nullptr ? 1 : 0)) {
        said = why == nullptr ? 1 : 0;
        if (why == nullptr) {
            std::fprintf(stderr, "netplay: pads: every controller plays player 1 (one player on this PC)\n");
        } else {
            std::fprintf(stderr, "netplay: pads: one controller a player (%s)\n", why);
        }
    }
}
} // namespace
namespace netplay_internal {

// This copy's controller: player 1's copy reads controller 1, player 2's controller 2 (two copies on one PC),
// or the one DC_NETPLAY_PAD names (1 for the first: a joiner on its own PC). One client plays controller 1.
int OwnPad(int player) {
    static const int pad = TestEnvInt("DC_NETPLAY_PAD", 0) - 1;

    if (pad >= 0 && pad < kInputPadCount) {
        return pad;
    }
    // coop-padpick: a lone player's pad 0 is every controller (PadsHandedOut).
    if (InputPadsMerged()) {
        return 0;
    }

    // Local (two copies on this PC, netplay_local.hpp): player 1's copy keeps the controller pressed on its title
    // (g_local_pad); player 2's copy (DC_NETPLAY_LOCAL_CLAIM=player 1's) the first other one a button is pressed on.
    if (g_host_via == 3 || g_lobby_spawned) {
        return g_local_pad;
    }
    if (g_lobby_pad >= 0) {
        return g_lobby_pad;
    }
    // coop-lobby: a Multi screen seat's copy plays the controller its lobby seat had (handed over at the lobby's start; Jep,
    // 2026-11-01), from its first frame: no claim.
    if (static const int handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1); handed >= 0 && handed < kInputPadCount) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "netplay: local: player 2 claimed controller %d (handed over by the lobby)\n", handed + 1);
        }
        return PadNamed("DC_NETPLAY_LOCAL_PAD_DEVICE", handed); // (by its device: this copy's number for it)
    }
    static const int except = TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1);
    if (except >= 0) {
        return ClaimPad(except);
    }

    return Settings().one_client ? ActivePad() : player - 1;
}

// coop-upnp: whether a host asks the router for its port by UPnP: hosting by Multi-player > Host > IP or NAT > Code, unless
// game.netplay_upnp is false (Jep, 2026-10-28: part of Host > IP, not a row of its own). DC_NETPLAY_UPNP=1 or 0 decides
// instead (the tests: 0 in every copy, so none asks the real router; 1 with the mock gateway).
bool UpnpOn() {
    if (TestEnv("DC_NETPLAY_UPNP") != nullptr) {
        return TestEnvInt("DC_NETPLAY_UPNP", 0) != 0;
    }
    return (g_host_via == 1 || g_host_via == 4) && dc::platform::ConfigGet().netplay_upnp;
}

// "Waiting for player N", with this PC's address when one client hosts (the other player types it to join).
void SetWaiting(char *status, std::size_t size, int player) {
    const char *here = NetSocketLocalAddress();

    int         wan_port = 0;
    const char *wan = NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp = NetUpnpOutside(upnp_port);
    char        forward[96];
    // coop-consent (Jep, 2026-11-02): this line is on the HUD; the internet address only as the lobby's R1 left it
    // (game.lobby_show_ip). DC_CONSENT_MUTATE=ip_shown (the twin): shown, as before.
    const bool  ip_shown = dc::platform::ConfigGet().lobby_show_ip || TestEnvIs("DC_CONSENT_MUTATE", "ip_shown");

    // coop-upnp: how the port is open: by UPnP, already forwarded, or (UPnP failed or off) by hand.
    if (NetUpnpState() == kUpnpFailed) {
        std::snprintf(forward, sizeof forward, "%s: forward UDP %d by hand, if not done", NetUpnpWhy(), Settings().port + 1);
    } else {
        std::snprintf(forward, sizeof forward, "forward UDP %d", Settings().port + 1);
    }
    if (player == 1 && upnp[0] != '\0' && NetUpnpPublic()) {
        // coop-upnp: the router forwards the port, so the friend joins at its outside address and port as they are.
        std::snprintf(status, size, "Waiting for players - internet %s (%s) - LAN %s%s", ip_shown ? (std::string(upnp) + ":" + std::to_string(upnp_port)).c_str() : "IP hidden",
                      NetUpnpState() == kUpnpForwarded ? "port already forwarded" : "UPnP opened it", here[0] != '\0' ? here : "none",
                      NetSteamSelf() != 0 ? " - or a Steam friend" : "");
    } else if (Settings().one_client && player == 1 && wan[0] != '\0' && !NetSocketWanLikelyCgnat()) {
        // The internet address first (a friend outside this network needs it, and the router must forward the port),
        // then the LAN one, then Steam.
        std::snprintf(status, size, "Waiting for players - internet %s (%s) - LAN %s%s", ip_shown ? wan : "IP hidden", forward,
                      here[0] != '\0' ? here : "none", NetSteamSelf() != 0 ? " - or a Steam friend" : "");
    } else if (Settings().one_client && player == 1 && wan[0] != '\0') {
        std::snprintf(status, size, "Waiting for players - internet: strict NAT, use a Steam friend - LAN %s", here[0] != '\0' ? here : "none");
    } else if (Settings().one_client && player == 1 && here[0] != '\0') {
        std::snprintf(status, size, "Waiting for players: join at %s%s", here, NetSteamSelf() != 0 ? " or as a Steam friend" : "");
    } else if (player == 1 && NetUpnpState() == kUpnpFailed) { // coop-upnp
        std::snprintf(status, size, "Waiting for players (%s)", forward);
    } else {
        // (coop-samevote, Jep 11-23 same rules: a joiner waits for the host, by name; the host for whoever joins)
        std::snprintf(status, size, "Waiting for %s", player == 1 ? "players" : NetplayShownName(coop::kHost).c_str());
    }
}
} // namespace netplay_internal
namespace {

// CSaveData's config (s32[18], first) and play_time (after map_no at 0x1C8, its word, now_time).
constexpr std::size_t kSaveConfigOffset = 0;
constexpr std::size_t kSaveConfigBytes = 18 * 4;
constexpr std::size_t kSavePlayTimeOffset = 0x1D4;
// coop-menucursor: CSaveData's menu_cursor (CMenuCursor, 0x2C bytes after unk_5E0), where each menu page keeps its cursor
// (ExitItemSelect on the Items page's Back). Since local menus run on their player's copy alone, it is that copy's own, as
// the config is: Jep's 11-01 Back from his bag parted the copies at its pos[0] (4 on his, 5 on hers).
constexpr std::size_t kSaveMenuCursorOffset = 0x650;
constexpr std::size_t kSaveMenuCursorBytes = 0x2C;

// Blanks the parts of a SaveData copy that each copy keeps for itself (config, play time, menu cursor).
// DC_NETPLAY_MUTATE=save_sums_cursor (twin): the menu cursor summed as before.
// coop-settings (Jep's option C, 11-17): the dungeon map's status (UserStatus->minimap_status, in the SaveData's dungeon status) is
// each player's own Dungeon Map row, read by the mini-map's draw alone (dungeonmap.cpp, and infoMap, which only the draw reads):
// out of the sum, as the config words are. (Its offset from any CSaveData: the dungeon status sits at one place in the class.)
std::size_t SaveMinimapOffset() {
    COOP_LOCAL_FN(cache) static CSaveData *const probe = (CSaveData *) ::operator new(sizeof(CSaveData));

    return (std::size_t) ((const unsigned char *) &((CUserStatus *) probe->GetDngStatus())->minimap_status - (const unsigned char *) probe);
}
} // namespace
namespace netplay_internal {

void BlankOwnSaveParts(unsigned char *save) {
    std::memset(save + kSaveConfigOffset, 0, kSaveConfigBytes);
    std::memset(save + SaveMinimapOffset(), 0, sizeof(s32));
    std::memset(save + kSavePlayTimeOffset, 0, 4);
    if (!NetplayMutated("save_sums_cursor")) {
        std::memset(save + kSaveMenuCursorOffset, 0, kSaveMenuCursorBytes);
    }
}
} // namespace netplay_internal
namespace {
constexpr std::uint8_t kOptCharaQuick = 8; // coop-dpadwheel: game.chara_quick_select (D-pad Down, the character ring)
} // namespace
namespace netplay_internal {
std::uint8_t           g_player_options[coop::kMaxPlayers] = {};
COOP_SHARED(g_player_options);
std::int64_t           g_own_options_sent = -1; // the link tick this copy last sent its row (this copy's own, not state)
COOP_LOCAL(g_own_options_sent, "the link tick this copy last sent its row (this copy's own, not state)");
// coop-six5 U6 (Jep 11-22: the party rows name each player by profile): every player's profile name as every copy has it, each copy's own
// sent to all (kCmdProfileName) as its options are, so a star copy knows the other joiners' too (it hears no hello but the host's). State
// (snapshot-allow.txt): a join's or a resync's take carries it.
char                   g_player_names[coop::kMaxPlayers][17] = {};
COOP_SHARED(g_player_names);
std::int64_t           g_own_name_sent = -1; // the link tick this copy last sent its name (this copy's own, not state)
COOP_LOCAL(g_own_name_sent, "the link tick this copy last sent its name (this copy's own, not state)");

std::uint8_t OwnOptionBits() {
    const dc::platform::Config &config = dc::platform::ConfigGet();
    // Test hook (coop-six6, DC_COOP_TEST_OWN_QUICK=1): this copy's own Element Quick Select on, whatever its config (a third copy's
    // config is the state's: a test of player 3's element ring sets it on that copy alone).
    static const bool quick = TestEnvOn("DC_COOP_TEST_OWN_QUICK");

    return (std::uint8_t) ((config.element_quick_select || quick ? kOptQuickSelect : 0) | (config.swap_keeps_lock_on ? kOptKeepsLock : 0) |
                           (config.qte_always_win ? kOptQteWin : 0) | (config.chara_quick_select ? kOptCharaQuick : 0) |
                           (config.options.fast_messages ? kOptFastMessages : 0) | kOptInGame);
}

// coop-settings (Jep's option C, 11-17): this copy's own options (Clock, Dungeon Map, Enemy and Party Damage, and the other
// config words) written again into the SaveData after it took another copy's (a resync's, a load's or a state set's), so each
// player keeps their own through them; the mini-map's switch follows its own map (a hidden map shown, or a shown one hidden, as
// the game's mode start sets it). Before, a joiner took the host's rows at the join and the state carried the host's words.
void KeepOwnOptions(const char *why) {
    if (SaveData == nullptr) {
        return;
    }
    const dc::platform::ConfigGameOptions &own = dc::platform::ConfigGet().options;
    CUserStatus *const status = (CUserStatus *) SaveData->GetDngStatus();
    const s32 took = status->minimap_status;

    dc::options::GameOptionsApply(own);
    g_own_options_sent = -1; // (the taken state's table may lack this copy's row: sent again on the next tick, not after the wait)
    if (status->minimap_status == 3) {
        infoMap = 0;
        infoMapOld = 0;
    } else if (infoMap == 0 && infoMapOld == 0) {
        infoMap = 1;
        infoMapOld = 1;
    }
    std::fprintf(stderr, "netplay: own options kept (%s): clock %s, map %d (minimap %d, took %d), enemy damage %s, party damage %s\n", why,
                 own.clock ? "on" : "off", own.map, (int) status->minimap_status, (int) took, own.enemy_damage ? "on" : "off",
                 own.player_damage ? "on" : "off");
}
} // namespace netplay_internal
namespace {

// The first tick waits a minute for the other copy to start and load; later ones give up after five
// seconds and leave the link, each copy then playing on alone.
constexpr int kFirstWaitMs = 60000;
} // namespace
namespace netplay_internal {

// The first wait, or DC_NETPLAY_FIRST_WAIT_MS (tests that would rather not wait a minute).
int FirstWaitMs() {
    static const int ms = TestEnvInt("DC_NETPLAY_FIRST_WAIT_MS", kFirstWaitMs);

    return ms;
}
} // namespace netplay_internal
namespace {
constexpr int kWaitMs = 5000;

// A copy whose ticks stop for kBusyAfterMs (a slow load: a town, a floor, a save) says so every
// kBusyEveryMs from a thread of its own (Keepalive), and the other copy then waits for it up to kLoadWaitMs
// instead of kWaitMs.
// coop-dropfreeze: from 200 ms, every 100 ms (was 1000 and 500), so a copy whose game is only busy (a load, a save) is never
// quiet as long as kHoldAfterMs: only a copy whose whole process or network has stopped is held.
constexpr int kBusyAfterMs = 200;
constexpr int kBusyEveryMs = 100;
// coop-silencehold: a silent copy is held after its link's own silence time, 150 ms at the least (SilenceHoldMs), so a copy whose game only runs
// late (a slow tick, a load's first 200 ms, a wait for another copy's pads) must never be quiet that long either: from kBeatAfterMs without a
// tick, every kBeatEveryMs, the keepalive says a beat (a Busy whose word is kBusyBeat: heard, and nothing more; the Busy proper as before).
// DC_NETPLAY_MUTATE=no_beat (twin): none, as before (a copy 200 ms late is silent that long).
constexpr int kBeatAfterMs = 30;
constexpr int kBeatEveryMs = 20;
// coop-joinbudget (Jep, 2026-11-03: her join at 100 ms of lag took 3.4 s against 1.0 s with none): a link's first blob starts at
// kPieceWindowFirst, its window's floor (a halving's) stays kPieceWindowStart. From 32 the checkpoint's 79 pieces took two round
// trips and the first 2 MB part five more of doubling (1.1 s of the 3.4); 128 KB at once is half a home router's queue (the
// 2 MB/s relay's 256 KB, mp-direct-join-bottleneck). DC_NETPLAY_MUTATE=window_start_small (twin): 32, as before.
constexpr int kPieceWindowFirst = 128;
} // namespace
namespace netplay_internal {
int PieceWindowFirst() {
    static const bool small = NetplayMutated("window_start_small");

    // coop-p2tick (her first play tick after his: the state set's first 2 MB part took 4 rounds, 64 ms, its window doubling
    // from the checkpoint's 286 to 2048, the next parts 1 round, 15 ms): a link between a host and a window it started on
    // this PC goes straight to 127.0.0.1, with no router or relay queue between them, and each copy's socket holds 4 MB
    // (two whole windows). There the first window is a whole part. DC_NETPLAY_MUTATE=window_first_ramp (twin): 128 there too.
    if (!small && OwnWindowLink() && !NetplayMutated("window_first_ramp")) {
        return kChunks;
    }
    return small ? kPieceWindowStart : kPieceWindowFirst;
}

// Round-trip samples that crossed a stall are not the network's: a packet that waited in the socket
// while this copy loaded (a resync, a town, a floor), or one the other copy sent from before its own
// load, comes back seconds late. A gap of kRttStallMs between two reads of the socket on this copy, or
// between two of the other copy's sends, starts kRttQuietMs in which samples are not taken.
// coop-inputdelay (Jep 11-23): a gap of kRttStallMs is any slow tick, not only a load's seconds. A link's state set applied at its
// start (link tick 60: a test's saved state, a join's catch-up) takes one slow tick of 100-200 ms on each copy; the sample that
// crossed it read 34-53 ms against 18 steady, and every link went to 4 ticks of input delay for its first 2 s. 40 ms is past a tick
// and a half at 60 a second; a copy that only waits on the other's pads reads the socket all the while (its wait loops' Receive),
// so a wait is no gap. DC_NETPLAY_MUTATE=startup_rtt (the twin): 250 ms, as before.
int RttStallMs() {
    static const int ms = NetplayMutated("startup_rtt") ? 250 : 40;

    return ms;
}

// coop-inputdelay (Jep 11-23): DC_NETPLAY_MUTATE=delay_floor_three, the twin: the input delay as before, its floor 3 ticks and two
// ticks to spare over half the round trip (now 2 and one: a press reaches the game 33 ms after the pad, was 50, on a LAN or one PC).
bool Twin3() {
    static const bool on = NetplayMutated("delay_floor_three");

    return on;
}
} // namespace netplay_internal
namespace {

bool Latency(); // (below: DC_NETPLAY_LATENCY)

#pragma pack(push, 1)

// coop-offthread (shared-state review 2026-11-09, section 4; option 2): over UDP each piece was one sendto on the game thread,
// a 2 MB part 2048 of them: the stayer's frames waited 112-276 ms a tick on them while her state set went (catch-up host in
// the merge's "wait between frames" lines). SendPieces still decides on the game thread what goes (the window, the pace,
// the acknowledgements, as before); the pieces it picks go to this thread, which sends them in order. While it still sends
// one call's pieces, the next call picks none (before, the game thread itself was busy that long), so the pace is unchanged.
// Over Steam the sends stay on the game thread: Steam's send only queues (no system call), and a refused send must be known
// at once (coop-steamrate). DC_NETPLAY_MUTATE=send_on_tick (twin): every piece sent on the game thread, as before.
// coop-cand58 (train 57's landing: mp-nat-lobbywait's seed copy ended 0xC0000005 at its --frames exit, before the exit's Leave
// line, no dump; not reproduced in 20 tries): netplay's own threads ran on, detached, through the game's teardown (the renderer,
// the audio, the window), the atexit handlers and the static destructors, touching what they tore down. NetplayStopThreads (main,
// as RunGame returns; an atexit fallback) stops and joins each of them first, in one order. DC_NETPLAY_MUTATE=exit_threads_run
// (twin): they run on, as before. DC_NETPLAY_TEST_EXIT_HOLD_MS (tests): the exit waits that long after it (the race window held
// open: Keepalive's Busy is due 1 s after the last tick), and the atexit says how many sends those threads made after it.
std::atomic<bool> g_exit_stop{false}; // the threads end their loops
COOP_LOCAL(g_exit_stop, "this copy's threads and locks");
std::atomic<bool> g_exit_past{false}; // NetplayStopThreads ran (the count runs in the twin too)
COOP_LOCAL(g_exit_past, "this copy's threads and locks");
std::atomic<int>  g_exit_sends{0};    // sends from netplay's threads after it
COOP_LOCAL(g_exit_sends, "this copy's threads and locks");
} // namespace
namespace netplay_internal {
std::atomic<int>  g_snap_threads{0};  // SnapJob threads still packing
COOP_LOCAL(g_snap_threads, "this copy's threads and locks");

void ExitCountSend() {
    if (g_exit_past.load()) {
        g_exit_sends++;
    }
}

// (never destroyed: its thread may wait on it as the process ends)
PieceSendThread &PieceSends() {
    COOP_LOCAL_FN(own) static auto *sends = new PieceSendThread();
    return *sends;
}
} // namespace netplay_internal
namespace {
#pragma pack(pop)
} // namespace
namespace netplay_internal {

Link g_link;
COOP_LOCAL(g_link, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");


// coop-six wave 3: the peer the link's code reads as "the other copy" now (peer 0 outside any PeerScope).
Peer &LinkPeer() {
    return g_link.peers[g_link.cur_peer];
}

int LinkSocketPeer() {
    return g_link.cur_peer;
}

bool LinkSend(const void *data, std::size_t size) {
    return NetSocketSendTo(LinkSocketPeer(), data, size);
}

// The host: the peer that is player p's copy (named by its Hello; peer 0's at Open), -1 none.
int PeerOfPlayer(coop::MaybePlayer player) {
    for (int k = 0; player.has() && k < kNetSocketPeers; k++) {
        if (g_link.peers[k].player == player) {
            return k;
        }
    }
    return -1;
}

// coop-six wave 4 (4c, D2): this copy leads its group: the lockstep's decisions (its resync's tick and state, a resync held back,
// the link's input delay at its start) are its group's leader's, the group's lowest player (the host's table; before one, player 1).
// The host stays the star's centre for transport alone (relays, the copy set, the table). Two players: player 1 leads, as before.
bool Leads() {
    const int lead = g_link.player.has() ? (int) g_link.group_of[g_link.player.get().slot()] : 0;

    return g_link.player == (lead != 0 ? coop::PlayerFromWire(lead) : coop::MaybePlayer{coop::kHost});
}

// The player at the other end of the link: its peer's own (Open names peer 0's, a star host each joiner's by its Hello), nobody for a
// peer no copy holds. coop-playerno-a3: an unnamed peer was "the other of two" (OtherOf: player 2 on the host), the peer-0-is-player-2 rule.
coop::MaybePlayer LinkPeerPlayer() {
    return LinkPeer().player;
}

// coop-foldlink (v0.3 same rules): the player who catches up in a catch-up: the link's peer when this copy is the source (the one that
// stayed), else this copy's own player. It was the source's "other of the two": player 2 for a player 3 catching up to the host.
coop::MaybePlayer CatcherPlayer() {
    return g_link.player != g_link.source ? g_link.player : MeetOther().has() ? MeetOther() : LinkPeerPlayer();
}
// coop-six wave 2b: the checksum without the test seats, for a state file's own check (its saved sum was taken with no seats).
bool          g_sum_without_seats = false;
COOP_LOCAL(g_sum_without_seats, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-six wave 2: every player's agreed pad (and the one before) at rest; with routed, the routed ones too.
void LinkPadsRest(bool routed) {
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        g_link.synced[k] = g_link.previous[k] = Neutral();
        if (routed) {
            g_link.routed[k] = Neutral();
        }
    }
}
} // namespace netplay_internal
namespace {
int  g_game_pad_player = 1; // coop-scriptmenus: whose agreed pad port 0 carries (NetplayGamePadPlayer)
COOP_LOCAL(g_game_pad_player, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace
namespace netplay_internal {

// coop-localfix2: this copy sends the catch-up's state (and plays on), or takes it (and catches up).
bool SendsState() {
    // (coop-zonegroups: and inside a star join's scope, whoever serves it: the leader of a group without player 1 was no source of the third player's
    // join, so it never took the state set. DC_NETPLAY_MUTATE=serve_by_source (twin): the link's source alone, as before)
    return g_link.player == g_link.source || (g_star_blob && !NetplayMutated("serve_by_source"));
}

bool TakesState() {
    return g_link.player.has() && !SendsState();
}

// coop-stayer36b (step 2, v0.3 same rules): the merge's source is a joiner (it stayed, the host catches up from it): any player 2-6, not
// player 2 alone (a lone host links whichever player comes first, coop-stayer36b1). DC_NETPLAY_MUTATE=stayer_source_two_only (twin): player
// 2 alone, as before.
bool SourceIsJoiner() {
    return NetplayMutated("stayer_source_two_only") ? g_link.source == coop::PlayerNum{2} : g_link.source.joiner(); // pair: the twin's old pair
}

// The lane a merge's recording carries its source's pads in: its player's (0-1 in Solo::pads, 2-5 in Solo::more, four a tick).
int SourceLane() {
    return SourceIsJoiner() ? g_link.source.slot() : 0;
}

JoinHold g_join_hold;
COOP_LOCAL(g_join_hold, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void JoinStateTaken(std::int64_t tick) {
    if (TakesState() && g_join_hold.state_tick < 0) {
        g_join_hold.state_tick = tick;
    }
}

Solo g_solo;
COOP_LOCAL(g_solo, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::vector<HostSum> g_host_sums;
COOP_LOCAL(g_host_sums, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::int64_t         g_host_sum_command_at = -1; // the last recorded command's tick the replay applied (the host's sum is before its tick's commands)
COOP_LOCAL(g_host_sum_command_at, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool                 g_host_sum_parted = false;
COOP_LOCAL(g_host_sum_parted, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool                 g_host_sum_said = false; // the window's first compare said (every window says one, alike or not)
COOP_LOCAL(g_host_sum_said, "this copy's log lines");

// coop-doublereset: a copy that takes the other's state drops what it kept of its own (its last catch-up's checkpoint); the
// line is what o-opening-resync house-stay's taker check reads (its twin taker_keeps_solo says it keeps it instead).
void TakerDropsSolo() {
    if (g_solo.on || !g_solo.checkpoint.empty()) {
        std::fprintf(stderr, "catchup: this copy takes the other's state and drops its own %scheckpoint\n", g_solo.place ? "place " : "");
    }
    g_solo = Solo{};
}
CloseWatch g_close_watch;
COOP_LOCAL(g_close_watch, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

Catch g_catch;
COOP_LOCAL(g_catch, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
int   g_catches_begun = 0; // coop-catchupdrop: catch-ups begun on this copy in this game (the give-up hook's N)
COOP_LOCAL(g_catches_begun, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::int64_t g_tick0_made_up = 0; // coop-p2tick: CoopPerfMadeUp at the recording's tick 0
COOP_LOCAL(g_tick0_made_up, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

Snap g_snap;
COOP_LOCAL(g_snap, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
NetplayCostTotals g_costs; // coop-ws5left: where this copy's time went (NetplayCosts)
COOP_LOCAL(g_costs, "coop-ws5left: where this copy's time went (NetplayCosts)");
long long g_frames_drawn = 0; // coop-ws5left: frames this copy drew (NetplayTestShotAfterFrame), its own
COOP_LOCAL(g_frames_drawn, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// game.netplay_snapshot (the Online launchers set DC_NETPLAY_SNAPSHOT=1), a floor join, the link's start that found one, or
// a floor-start checkpoint (the host on a floor, whoever joins: a joiner from the title or a town builds the floor its own
// way, through the game's dungeon entry, and however much of the host's save it takes first the floor's scripts, monsters
// and random table come out unlike the host's, train 9, 2026-10-24; the snapshot carries all of them); only on a pinned
// layout.
bool SnapshotJoinOn() {
    const bool asked = dc::platform::ConfigGet().netplay_snapshot || TestEnvOn("DC_NETPLAY_SNAPSHOT") || g_snap.want || CoopWorldsFloorJoin() ||
                       CheckpointFloor(g_solo.checkpoint) >= 0;

    return asked && SnapshotLayoutPinned() && !NetplayMutated("no_snapshot");
}

// coop-samedoorfix (w-flagsync -Case samedoor, red with the story gather off, before coop-gatherpicker made it always on): whether a merge goes by the state of
// the copy that was there first (the Hellos' stayer). It asked for the snapshot as the session's setting, which only the
// Online launchers set (DC_NETPLAY_SNAPSHOT), so from the title's Multi-player or a test without it the host sent always:
// she in the mayor's house first and he following, her copy caught up to his walk-in and played the mayor's scene that
// both copies held for her merge. A merge by her state takes the snapshot by itself now (g_snap.want, Begin).
// DC_NETPLAY_MUTATE=stayer_needs_snapshot (twin): by the session's setting, as before.
bool StayerMergeOn() {
    return SnapshotJoinOn() || (SnapshotLayoutPinned() && !NetplayMutated("no_snapshot") && !NetplayMutated("stayer_needs_snapshot"));
}

// What Keepalive reads from its own thread: whether the link is up, as whom, and when this copy last ticked.
std::atomic<bool>          g_keepalive_on{false};
COOP_LOCAL(g_keepalive_on, "this copy's threads and locks");
std::atomic<std::uint32_t> g_keepalive_player{0};
COOP_LOCAL(g_keepalive_player, "this copy's threads and locks");
std::atomic<std::uint32_t> g_keepalive_session{0};
COOP_LOCAL(g_keepalive_session, "this copy's threads and locks");
std::atomic<std::int64_t>  g_last_tick_ms{0};
COOP_LOCAL(g_last_tick_ms, "this copy's threads and locks");
// coop-talkhold: this copy's game thread is in a lockstep wait for the other copies' pads (its Busy says so: kBusyWaitingLink)
std::atomic<bool>          g_in_link_wait{false};
COOP_LOCAL(g_in_link_wait, "this copy's threads and locks");

std::int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
ArrivalStamps g_arrival;
COOP_LOCAL(g_arrival, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-replayspeed: the "[t N]" stamp on a catch-up's lines: the machine's steady clock in ms (two copies on one PC read
// the same clock), so a merge's stages can be timed across both logs.
long long LogMs() {
    return (long long) (NowMs() % 10000000);
}
} // namespace netplay_internal
namespace {

// While the link is up and this copy has not ticked for kBusyAfterMs (it is loading), a Busy every
// kBusyEveryMs keeps the other copy waiting for it.
// coop-cand58: its wait ends at once as the game ends (NetplayStopThreads), and the thread is joined.
std::mutex              g_keepalive_lock;
COOP_LOCAL(g_keepalive_lock, "this copy's threads and locks");
std::condition_variable g_keepalive_wake;
COOP_LOCAL(g_keepalive_wake, "this copy's threads and locks");
} // namespace
namespace netplay_internal {
std::thread             g_keepalive_thread;
COOP_LOCAL(g_keepalive_thread, "this copy's threads and locks");

// coop-falsedrop (test hook DC_NETPLAY_TEST_FREEZE): until this time (NowMs) the copy is frozen whole, as a starved or paging PC's
// process is: its game thread sleeps and its keepalive says nothing either (FreezeTest).
std::atomic<std::int64_t> g_test_frozen_until_ms{0};
COOP_LOCAL(g_test_frozen_until_ms, "a test's hook or line (this copy's)");

void Keepalive() {
    const bool off = NetplayMutated("no_keepalive");

    for (;;) {
        {
            std::unique_lock<std::mutex> hold(g_keepalive_lock);

            if (g_keepalive_wake.wait_for(hold, std::chrono::milliseconds(kBeatEveryMs), [] { return g_exit_stop.load(); })) {
                return;
            }
        }

        HoldBeat(); // coop-holdwake

        // (coop-dropfreeze: apart, still every 500 ms, as before the linked Busy's pace went to kBusyEveryMs)
        COOP_LOCAL_FN(own) static std::int64_t apart_said = 0;

        const std::int64_t now = NowMs();

        if (!off && !g_keepalive_on.load() && now - apart_said >= 500) {
            apart_said = now;
            CoopWorldsKeepaliveApart(); // coop-hostquit: apart, the same word on the worlds channel (its game not ticking: a load)
        }
        const std::int64_t late = now - g_last_tick_ms.load();

        if (off || !g_keepalive_on.load() || late < kBeatAfterMs || now < g_test_frozen_until_ms.load()) {
            continue;
        }
        COOP_LOCAL_FN(own) static std::int64_t busy_said = 0;
        const bool                             beat = late < kBusyAfterMs || now - busy_said < kBusyEveryMs; // (coop-silencehold)

        if (beat && NetplayMutated("no_beat")) {
            continue;
        }
        busy_said = beat ? busy_said : now;

        Busy busy{kBusyMagic, g_keepalive_player.load(), g_keepalive_session.load(),
                  beat ? kBusyBeat : g_in_link_wait.load() && !NetplayMutated("busy_reason_unsaid") ? kBusyWaitingLink : 0u}; // (coop-talkhold)

        ExitCountSend();
        LinkSend(&busy, sizeof busy);
    }
}

// As the game quits while linked, a few Leaves tell the other copy at once (it would else wait out kWaitMs).
// apart_at: the copies go apart (a split), this copy's link tick as it does; the other copy plays on to that tick and
// splits there itself (coop-leaverace), instead of stopping wherever the Leave found it.
// coop-quittitle: ended, the host's Quit Game ended the session for every player (kLeaveEnded).
void SayLeaving(std::int64_t apart_at, bool ended, bool ending) {
    if (!g_link.up || NetplayMutated("no_leave")) {
        return;
    }

    // The last word: 1 when the run ended on its --frames budget (a test's end), so the other copy can tell a test
    // that ran out from a player who quit; kCatchBit with the tick for a split.
    const std::uint32_t word = ending ? kLeaveEnding : ended ? kLeaveEnded : dc::app::GameFrameBudgetSpent() ? 1u : apart_at >= 0 ? kCatchBit | (std::uint32_t) apart_at : 0u;
    Busy                leave{kLeaveMagic, (std::uint32_t) g_link.player.n(), g_link.session, word};

    for (int i = 0; i < 3; i++) {
        LinkSend(&leave, sizeof leave);
    }
    // coop-walkinred: the host's game closing is every joiner's word, not its pair partner's alone: players 3-6 stood frozen, waiting for his
    // pads, till their own drop detection. (A split, apart_at, is its pair's.) DC_NETPLAY_MUTATE=close_told_one (twin): one told, as before.
    if (apart_at < 0 && g_link.player.host() && !NetplayMutated("close_told_one")) {
        for (int k = 1; k < kNetSocketPeers; k++) {
            if (g_link.peers[k].player.has() && g_link.peers[k].peer_hello_got) {
                PeerScope scope(k);

                for (int i = 0; i < 3; i++) {
                    LinkSend(&leave, sizeof leave);
                }
            }
        }
    }
    g_link.told_session = g_link.session;

    // sixlint: the link's other end (a link joins two copies)
    std::fprintf(stderr, "netplay: told player %d this copy is leaving\n", LinkPeerPlayer().n());
}

// coop-catchupdrop (Jep's 2026-11-04 pack 8, third try: his copy gave up her house-out catch-up after kLoadWaitMs with
// nothing heard and closed, telling her nothing; his "not walking yet" Busy had kept her catch-up's quiet clock fresh till
// then, so she sat out kLoadWaitMs more, his Toan at the dungeon's door on her screen): a copy that closes the link during a
// catch-up for its own reasons (the other's silence, its window closed, the test's stop) says so under the link's session
// before it takes a new one, a Leave with kLeaveGaveUp; the other copy closes at once (CatchLost). Not after a SayLeaving of
// this link's (a split's word carries its tick, coop-leaverace). DC_NETPLAY_MUTATE=catch_drop_untold (twin): untold, as before.
void SayGaveUp(bool went_on) {
    if (!g_link.up || !g_catch.active || g_link.told_session == g_link.session || NetplayMutated("no_leave") || NetplayMutated("catch_drop_untold")) {
        return;
    }

    Busy leave{kLeaveMagic, (std::uint32_t) g_link.player.n(), g_link.session, went_on ? kLeaveWentOn : kLeaveGaveUp};

    for (int i = 0; i < 3; i++) {
        LinkSend(&leave, sizeof leave);
    }
    g_link.told_session = g_link.session;
    // sixlint: the link's other end (a link joins two copies)
    std::fprintf(stderr, "netplay: told player %d this copy gave up the catch-up\n", LinkPeerPlayer().n());
}
} // namespace netplay_internal
namespace {

// While linked, mouse events never reach the queue Kazarov's input reads (an SDL event filter runs before it), so neither
// copy's game sees them: the mouse turns this copy's camera alone and would steer one copy apart. The keyboard's events pass
// (userdata non-null): its keys fold into this copy's pad, which the link sends, so both copies see them. Window events,
// closing the window among them, still pass. (coopoptions: game.netplay_controller_only and game.netplay_keyboard retired:
// always so; DC_NETPLAY_MUTATE=no_keyboard keeps the keyboard out too, for a test.)
// coop-mousecam (wave3-cameras.md, Left 1): the mouse turns this copy's own player's camera while linked, and nothing else. The
// filter still keeps every mouse event from the queue the step reads (first-person aim, menu pointers, talk clicks), but gathers
// the motion for the own camera (g_mouse_cam), taken a link tick at a time (MouseCamTick) and read only by the camera readers of
// the copy's own player (NetplayCameraMouse: coop_camera.cpp's CameraRX/RY and her dungeon camera, coop_town.cpp's town and room
// cameras). Cameras are local (out of the checksum; the step reads the steer row), so one copy's mouse never parts the copies.
// The click that takes the mouse (relative mode) goes to Kazarov's own capture (MouseHandleEvent), which spends it; a click on a
// captured mouse, and every button's release, still reach nothing. DC_NETPLAY_MUTATE=mouse_camera_off (twin): every mouse event
// dropped, as before. DC_COOP_TEST_MOUSE_CAMERA=1 (tests): motion counts uncaptured (a headless copy has no window to capture).
struct MouseCam {
    float        dx = 0.0f, dy = 0.0f;       // counts gathered since the last tick's take
    float        yaw = 0.0f, pitch = 0.0f;   // this tick's share, radians
    float        carry_yaw = 0.0f, carry_pitch = 0.0f; // beyond a tick's cap, kept for the next ticks
    std::int64_t tick = -1;
    float        said_yaw = 0.0f, said_from = 0.0f;
    std::int64_t said_tick = -1;
};
MouseCam g_mouse_cam;
COOP_LOCAL(g_mouse_cam, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

bool MouseCamOn() {
    return !NetplayMutated("mouse_camera_off");
}

bool SDLCALL DropKeyboardAndMouse(void *keyboard, SDL_Event *event) {
    switch (event->type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_TEXT_EDITING:
            return keyboard != nullptr;
        case SDL_EVENT_MOUSE_MOTION: {
            static const bool test_live = TestEnvOn("DC_COOP_TEST_MOUSE_CAMERA");

            if (MouseCamOn() && (MouseInputLive() || test_live)) {
                g_mouse_cam.dx += event->motion.xrel;
                g_mouse_cam.dy += event->motion.yrel;
            }
            return false;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (MouseCamOn() && !MouseInputLive()) {
                MouseHandleEvent(*event); // (the capturing click: Kazarov takes the mouse and spends the click)
            }
            return false;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (MouseCamOn()) {
                MouseHandleEvent(*event); // (its release: the click's swallowed bit; no button is held for the game)
            }
            return false;
        case SDL_EVENT_MOUSE_WHEEL:
            return false;
        default:
            return true;
    }
}
} // namespace
namespace netplay_internal {

// From the first link on (or the start of Option B's recording).
void ControllersOnly() {
    COOP_LOCAL_FN(own) static bool filtered = false;

    if (!filtered && !NetplayMutated("no_filter")) {
        filtered = true;
        COOP_LOCAL_FN(own) static int keyboard = 1;
        const bool keys = !NetplayMutated("no_keyboard");

        SDL_SetEventFilter(DropKeyboardAndMouse, keys ? &keyboard : nullptr);
        std::fprintf(stderr, keys ? "netplay: mouse ignored while linked; the keyboard plays this copy's pad\n"
                                  : "netplay: keyboard and mouse ignored while linked (controllers only)\n");
    }
}

InputPadState OwnInput(int player) {
    const int     pad = OwnPad(player);
    InputPadState state = pad >= 0 ? InputGetPad(pad) : Neutral();

    // coop-pt4joinflow (tests: DC_LOBBY_TEST_PRESS pad-* on a guest's card): the card's scripted presses come in as its own controller's,
    // through every gate below (the shared lobby's hold among them), as a player's would
    if (const std::uint16_t test = CoopLobbyTestGuestDown(); test != 0) {
        state.buttons |= test;
        state.connected = true; // (a test's controller may be none: the press is as its own)
    }

    // coop-splitcard: player 1's own game under its held area card (the split screen's first load still waiting for a pane): no press
    // reaches it, as under the card of a load
    if (SplitFirstLoadCardHeld()) {
        state = Neutral();
        state.connected = pad >= 0;
        return state;
    }

    // coop-ingamelobby stage 3: held under another split player's shared lobby screen, this player's game gets no press (they are in
    // a menu: the pause rule) and the newly pressed ones go to that lobby (any pane-mate can move its rows, change the layout, close it).
    // (DC_SPLIT_TEST_LOBBY_PRESS=K:B,...: on a held copy, its K-th held tick presses B: up/down/left/right/cross/circle, the tests'.)
    COOP_LOCAL_FN(own) static std::uint32_t lobby_held = 0;
    if (SplitHeldByLobby()) {
        const std::uint32_t now = ((state.buttons & kInputUp) ? kLobbyUp : 0u) | ((state.buttons & kInputDown) ? kLobbyDown : 0u) |
                                  ((state.buttons & kInputLeft) ? kLobbyLeft : 0u) | ((state.buttons & kInputRight) ? kLobbyRight : 0u) |
                                  ((state.buttons & kInputCross) ? kLobbyCross : 0u) | ((state.buttons & kInputCircle) ? kLobbyCircle : 0u);
        std::uint32_t       pressed = now & ~lobby_held;
        lobby_held = now;
        COOP_LOCAL_FN(test) static int held_ticks = 0;
        held_ticks++;
        if (const char *spec = TestEnv("DC_SPLIT_TEST_LOBBY_PRESS")) {
            for (const char *at = spec; at != nullptr && *at != '\0'; at = std::strchr(at, ',') != nullptr ? std::strchr(at, ',') + 1 : nullptr) {
                const int   k = std::atoi(at);
                const char *b = std::strchr(at, ':');
                if (k == held_ticks && b != nullptr) {
                    const std::string name(b + 1, std::strcspn(b + 1, ","));
                    pressed |= name == "up" ? kLobbyUp : name == "down" ? kLobbyDown : name == "left" ? kLobbyLeft : name == "right" ? kLobbyRight
                             : name == "cross" ? kLobbyCross : name == "circle" ? kLobbyCircle : 0u;
                    std::fprintf(stderr, "netplay: test: held player %d presses %s for the shared lobby\n", player, name.c_str());
                }
            }
        }
        SplitLobbyForward(pressed);
        return Neutral();
    }
    lobby_held = 0;

    CamTestOwnPad(player, state.buttons); // coop-lockpress: the lockpress check's Circle, sent as her controller's
    if (CoopGeoramaParkedPress(player)) {
        state.buttons |= kInputSelect; // coop-stage4 4d: a Georama parked for a merge opens again as it was opened
    }
    // coop-soakapart test hook (DC_NETPLAY_TEST_HOST_MENU_CLOSE_RECORDED=N, the host): a merge's state set is taken no sooner than its
    // recorded tick N (TakeHeldTestTick: a loaded PC's later take, soak seed 1142's at 3), and before it player 1's own pad (what his
    // local menu reads in the catch-up, NetplayMenuPad, and what is recorded) takes a Circle each 8 recorded ticks: his menu's close
    // and melt are recorded after the checkpoint and before the take, where seed 1142's were (they reach her after the state set).
    // coop-soakapart2: =N:K, the Circles from recorded tick K on (each 8 ticks from it), to put his menu's close on a chosen tick.
    static const int close_recorded = TestEnvInt("DC_NETPLAY_TEST_HOST_MENU_CLOSE_RECORDED", 0);
    static const int circle_from = [] {
        const char *spec = TestEnv("DC_NETPLAY_TEST_HOST_MENU_CLOSE_RECORDED");
        const char *colon = spec != nullptr ? std::strchr(spec, ':') : nullptr;

        return colon != nullptr ? std::atoi(colon + 1) : 1;
    }();

    if (close_recorded > 0 && player == 1 && g_link.player.host() && g_link.up && g_catch.active && SendsState() && !g_solo.replay && !g_snap.taken &&
        g_link.tick >= circle_from && (g_link.tick - circle_from) % 8 < 4 && coop::PlayerInMenu(1, coop::kActorMenuLocal)) {
        state.buttons |= kInputCircle;
        if (COOP_LOCAL_FN(log) static std::int64_t said = -1; said != g_link.tick) {
            said = g_link.tick;
            std::fprintf(stderr, "netplay: test: player 1's Circle on the recorded tick %lld, before the state set's take\n", (long long) g_link.tick);
        }
    }
    // coop-six wave 4 (4g) test hook (DC_NETPLAY_TEST_WANDER=T0:T1): linked, from link tick T0 to T1, this copy's own player walks: its stick
    // right for 30 ticks, then left for 30 (a step each way, back where it was), the walk starting at a tick by its player so the players differ.
    // The steps are its pad's: they go into the lockstep and every recording as a player's own would (the star join's lanes, 4g).
    static const char *const wander = TestEnv("DC_NETPLAY_TEST_WANDER");
    COOP_LOCAL_FN(test) static long long         wander_from = -1, wander_to = -1;

    if (wander != nullptr && wander_from < 0 && std::sscanf(wander, "%lld:%lld", &wander_from, &wander_to) != 2) {
        wander_from = wander_to = 0;
    }
    // (coop-joinstagger: not !g_solo.replay, which stays set after a join by snapshot (coop-bots): the 3+3's joined copies never wandered,
    // so no join's replay had a player past 2 moving and star_lanes_two's case never came. A catch-up's replayed ticks take the recording's pads.)
    if (wander != nullptr && g_link.up && g_link.tick >= wander_from && g_link.tick < wander_to) {
        const long long phase = (g_link.tick + g_link.player.n() * 11) % 60;

        state.left_x = phase < 30 ? 255 : 0;
        if (COOP_LOCAL_FN(log) static bool said = false; !said) {
            said = true;
            std::fprintf(stderr, "netplay: test: player %d wanders (right and left) from link tick %lld\n", g_link.player.n(), (long long) g_link.tick);
        }
    }
    // coop-bots (Jep, 11-23; test hook DC_COOP_BOT=1, coop_bot.cpp): a bot's copy: linked, its player's pad is the bot's, whatever its
    // controller holds; it goes into the lockstep as a controller's would. Apart (its world its own, the link held back) too, on a 60 Hz
    // clock of its own: its questions there are its own copy's (a call to come along). (A catch-up's replayed ticks take the recording's pads, not this
    // read; g_solo.replay itself stays set after a join by snapshot, so it is no guard: the joining copies of the lobby's 3+3 never played.)
    if (coop::BotPlays() && (g_link.up || CoopWorldsPairApart())) {
        return coop::BotPad(g_link.player, g_link.up ? (long long) g_link.tick : -(long long) (NowMs() / 17) - 1);
    }
    return state;
}

InputPadState Neutral() {
    InputPadState pad;
    pad.connected = true;
    // R2 step 4 (Jep): a neutral pad is the same on every copy, its steer row too. With none (kInputNoSteer) the step read this copy's own
    // camera (coop::SteerAngle): a still stick by a camera's yaw is a zero whose sign each copy had its own (player 2's body's velocity,
    // her menu running: test_seed3 seed 3). DC_NETPLAY_MUTATE=neutral_unsteered (twin): no row, as before.
    pad.steer = NetplayMutated("neutral_unsteered") ? kInputNoSteer : 0;
    return pad;
}

// coop-wave3 (local-first Wave 3, cameras local): the steer row. Each player's pad carries the yaw its left stick is read against, as
// its own copy's camera has it when the pad is read (port: where the pad goes, 0 the game's player, 1 the partner), so the step on
// every copy turns the stick by the one yaw the player saw, never by a camera stepped on each copy. 65536ths of a turn, so every copy
// (the sender's too) reads the same rounded value. DC_NETPLAY_MUTATE=steer_off (twin): no row, the step reads its camera as before.
std::int32_t OwnSteer(int port) {
    if (NetplayMutated("steer_off")) {
        return kInputNoSteer;
    }
    const std::int32_t steer = coop::SteerQuantize(coop::SteerOwnAngle(port));

    coop::SteerViewTrace(steer); // coop-p2rot90: beside the yaw this copy's screen shows
    return steer;
}

std::uint32_t NewSession() {
    COOP_LOCAL_FN(own) static std::mt19937 random((unsigned) std::chrono::steady_clock::now().time_since_epoch().count() ^ (unsigned) std::random_device{}());
    std::uint32_t       session;

    do {
        session = (std::uint32_t) random();
    } while (session == 0);

    return session;
}
} // namespace netplay_internal
namespace {

// The link went down: this copy plays on alone and listens for the other copy (a restarted game, or
// the same one back), which then links again from the host's state.
// The join notice (Jep, 2026-10-21): "<name> has joined" in the game's own lettering at the top left for a few seconds,
// the player's profile name (coop-joinname); "<name> has left" when the link goes. Local and draw-only (a wall clock,
// never the game's tick or random generator), so the two copies may show it at different moments.
struct Notice {
    std::string                           text;
    std::chrono::steady_clock::time_point until{};
    bool                                  drawn = false;
    // coop-areanotice: a notice naming a player by the member's face: the member (-1 none) and the line drawn after the face
    // (text is the line drawn when the face will not draw: the member named in words).
    int         face = -1;
    std::string after_face;
    // coop-six5 U6 (Jep 11-22, his A for notices): the player the notice is about (0 none): its party row shows it, not the top left.
    int         player = 0;
    // (Jep 11-22) what the row shows in place of the player's name for the notice's time: the verb alone ("Joined Area", "Left
    // Game"), never the verb and the name together (the name is the row's own, back after it; any name fits the row's width).
    std::string row;
};
constexpr const char *kRowLeftArea = "Left Area";

Notice g_notice;
COOP_LOCAL(g_notice, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace
namespace netplay_internal {

// The player a join or leave notice names: peer, that player's Hello.
// coop-joinname (Jep 11-16: "when a player joins the game, it shouldn't show their IP anymore since they will always join with an
// associated profile"): the player's profile name as the lobby shows it, never an address or a Steam name: the lobby's table
// names it for its player id when a seat has it (the host's table, or a joiner's copy of it), else its own Hello's profile (each
// player's Hello carries its own, so with more players each notice names its own player), else "Player N" as the lobby says
// an unnamed seat. The address stays in the log alone. DC_NETPLAY_MUTATE=notice_address (twin): a Steam friend's name, else the
// address without its port, as before.
std::string PeerName(const NetplayHello &peer) {
    const std::string address = NetSocketLearnsPeer() ? std::string(NetSocketPeerTextOf(LinkSocketPeer())) : Settings().peer;

    if (NetplayMutated("notice_address")) {
        std::fprintf(stderr, "netplay: notice names the peer by its address (DC_NETPLAY_MUTATE=notice_address)\n");
        if (address.rfind("steam:", 0) == 0) {
            const char *name = NetSteamName(std::strtoull(address.c_str() + 6, nullptr, 10));

            return name[0] != '\0' ? std::string(name) : std::string("A Steam friend");
        }
        const std::size_t colon = address.find(':');

        return colon == std::string::npos ? address : address.substr(0, colon);
    }
    std::string name = coop::lobby::NameFor(peer.player_id);
    const char *from = "the lobby's table";

    if (name.empty()) {
        name.assign(peer.profile, strnlen(peer.profile, sizeof peer.profile));
        from = "its Hello's profile";
    }
    if (name.empty()) {
        // sixlint: a peer with no number: the link's other end
        name = "Player " + std::to_string(peer.player >= 1 && peer.player <= 6 ? (int) peer.player : LinkPeerPlayer().n());
        from = "no profile";
    }
    std::fprintf(stderr, "netplay: notice names player %u (id %016llx) '%s' (%s; at %s, the log alone)\n", (unsigned) peer.player,
                 (unsigned long long) peer.player_id, name.c_str(), from, address.c_str());
    return name;
}

// coop-uinotice (Jep's 2026-10-30 playtest, item 35): a split or a merge is not a connect or a disconnect: "P2 (Xiao) has left
// the area" / "has entered the area", the other player by number and the character they play now; "<address> has
// joined" / "has left" only when the link itself comes or goes. DC_NETPLAY_MUTATE=notice_area_as_link (twin): the
// address for those too, as before.
// coop-pt1106-batch (Jep's 2026-11-06 playtest, item 1: "when P1 leaves, P1's screen says P2 left the area", and the other
// way round): the notice names the player who moved, the same on both screens: the leaver at a split (NetplayGoApart's
// mover), the arriver at a merge (the copy that was not there first: the merge's source 2 or 3). A split or merge with no
// mover known names the other player, as before. DC_NETPLAY_MUTATE=notice_names_other (twin): always the other player.
coop::MaybePlayer g_apart_mover; // the player who left at this link's split (NetplayGoApart), 0 none known
COOP_LOCAL(g_apart_mover, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
coop::MaybePlayer g_merge_mover; // coop-six wave 3: this link's arriver at a stayer's merge as Begin decided it (MergeArriver), 0 no stayer
COOP_LOCAL(g_merge_mover, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool g_handed_title_pressed = false; // coop-pt1106-batch: the handed window's controller pressed on its title before its first link
COOP_LOCAL(g_handed_title_pressed, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-p2boot: the lobby's Multi screen window (started by the host's copy with seat 2's controller handed over:
// DC_NETPLAY_LOCAL_PAD), as against a friend's own copy or the plain Local one.
bool HandedWindow() {
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0;

    return handed;
}

AreaLine AreaNotice(bool entered, coop::MaybePlayer mover) {
    static const char *const names[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};
    // (an unnamed mover, and the twin notice_names_other: the link's other end; coop-playerno-a3: nobody named, its number 0)
    const int                who = (mover.has() && !NetplayMutated("notice_names_other") ? mover : LinkPeerPlayer()).n();
    AreaLine                 line;

    line.player = who; // (coop-six5 U6)

    // The mover's own member, players 1-6 alike (ShownMember, the one rule). On a floor players 3-6 were named with player 2's body's
    // member, and in a town player 1 always as Toan. DC_NETPLAY_MUTATE=notice_member_first (twin): the first player's, whoever moved.
    const int chara = coop::ShownMember(NetplayMutated("notice_member_first") ? 1 : who);

    const std::string name = NetplayShownName(coop::PlayerFromWire(who));
    const std::string verb = std::string(" has ") + (entered ? "entered" : "left") + " the area";

    line.member = chara >= 0 && chara < 6 ? chara : -1;
    line.text = name + " (" + (line.member >= 0 ? names[line.member] : "?") + ")" + verb;
    line.after_face = name + verb;
    line.row = entered ? kRowJoined : kRowLeftArea;
    line.shown = coop::PlayerFromWire(who) != g_link.player || NetplayMutated("notice_to_self");
    if (!line.shown) {
        std::fprintf(stderr, "netplay: notice not shown: this copy's own move (player %d): %s\n", who, line.text.c_str());
    }
    return line;
}

// coop-areanotice: each player's profile name as last heard (index player - 1), kept while the copies are apart (no link, so no
// Hello of theirs on hand): what a box, question or notice names them by then. Filled from every Hello taken (RememberPeerName).
std::string g_known_names[coop::kMaxPlayers];
COOP_LOCAL(g_known_names, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void RememberPeerName() {
    const int player = (int) LinkPeer().peer_hello.player;

    if (player < 1 || player > coop::kMaxPlayers) {
        return;
    }

    std::string name = coop::lobby::NameFor(LinkPeer().peer_hello.player_id);

    if (name.empty()) {
        name.assign(LinkPeer().peer_hello.profile, strnlen(LinkPeer().peer_hello.profile, sizeof LinkPeer().peer_hello.profile));
    }
    if (!name.empty() && name != g_known_names[player - 1]) {
        g_known_names[player - 1] = name;
        std::fprintf(stderr, "netplay: player %d's name is '%s' (kept for while apart)\n", player, name.c_str());
    }
}

std::string g_adopt_note; // coop-pt1111o: the host's settings this joiner took, for the joined notice
COOP_LOCAL(g_adopt_note, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool g_last_close_apart = false; // the link last went down by a split (its next coming up is a merge)
COOP_LOCAL(g_last_close_apart, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void SetNotice(const std::string &text) {
    g_notice.text = text;
    g_notice.until = std::chrono::steady_clock::now() + std::chrono::seconds(6);
    g_notice.drawn = false;
    g_notice.face = -1;
    g_notice.after_face.clear();
    g_notice.player = 0;
    g_notice.row.clear();
    std::fprintf(stderr, "netplay: notice: %s\n", text.c_str());
}

// coop-six5 U6 (Jep's A): a notice about one player (a join, a leave): shown in that player's party row, its row words (row) in place
// of the name; the whole sentence (text) stays the log's (and the top left's where there are no rows).
void SetPlayerNotice(int player, const std::string &text, const char *row) {
    SetNotice(text);
    g_notice.player = player;
    g_notice.row = row;
}

// coop-areanotice: an area notice, on the copies it is for (none on the mover's own).
void SetAreaNotice(const AreaLine &line) {
    if (!line.shown) {
        return;
    }
    SetNotice(line.text);
    g_notice.face = line.member;
    g_notice.after_face = line.after_face;
    g_notice.player = line.player;
    g_notice.row = line.row;
}
// coop-hostsilent (netfail R5): nothing on screen said why a player stood or a game stopped (5 to 38 s with no word, the first "has left").
// Now, from 1 s of a player's silence while this copy plays on past it (the host's hold of a joiner, a joiner apart from its silent host),
// our notice says so: "Waiting for <name>..." in that player's party row, or "Connection lost: reconnecting..." at the top left when this
// copy hears none of two or more others. It stays while the silence lasts (each tick's StallNotice keeps it) and goes as the player is
// heard again (StallNoticeTick, the next tick without one). DC_NETPLAY_MUTATE=no_stall_notice (twin): none, as before.
struct StallShown {
    std::string                           text;
    std::chrono::steady_clock::time_point at{};
};
static StallShown g_stall;
COOP_LOCAL(g_stall, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void StallNotice(coop::MaybePlayer player) {
    if (NetplayMutated("no_stall_notice")) {
        return;
    }
    const auto        now = std::chrono::steady_clock::now();
    const std::string text = player.none() ? std::string("Connection lost: reconnecting...") : "Waiting for " + NetplayShownName(player) + "...";

    if (g_stall.text != text || g_notice.text != text) {
        SetNotice(text);
        g_notice.player = player.none() ? 0 : player.get().slot() + 1; // (the notice's int: 0 none)
        g_notice.row = player.none() ? "" : "Waiting...";
    }
    g_notice.until = now + std::chrono::milliseconds(1500); // (kept while it is said each tick)
    g_stall.text = text;
    g_stall.at = now;
}

void StallNoticeTick() {
    const auto now = std::chrono::steady_clock::now();

    if (g_stall.text.empty() || now - g_stall.at < std::chrono::milliseconds(200)) {
        return;
    }
    if (g_notice.text == g_stall.text) {
        g_notice.until = now;
    }
    std::fprintf(stderr, "netplay: notice cleared: %s (heard again)\n", g_stall.text.c_str());
    g_stall = StallShown{};
}

std::string g_quit_note;
COOP_LOCAL(g_quit_note, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

JoinLoad                          g_joinload;
COOP_LOCAL(g_joinload, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::map<std::uint64_t, JoinDrop> g_join_drops; // the host: who dropped from which floor build (the rejoin exception)
COOP_LOCAL(g_join_drops, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

Preload g_preload;
COOP_LOCAL(g_preload, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::vector<unsigned char> g_preload_star_out; // (the checkpoint and the carried parts, one for every window past player 2)
COOP_LOCAL(g_preload_star_out, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-replayload (train 48's red house-out merges: his copy read 31 of her checkpoint's first 32 pieces while still
// listening, her link already up, and dropped them; she sent them again only once overdue, 1000 ms, and the "loss" backed
// her pace off for the state set's parts after): a catch-up's pieces under the session of the Hello this copy is about to
// link with are kept until it links, then taken. DC_NETPLAY_MUTATE=pieces_before_link_dropped (twin,
// l-local-play-houseout-stall~prelink): dropped, as before.
std::vector<Chunk> g_prelink_pieces;
COOP_LOCAL(g_prelink_pieces, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal

// coop-splitdigest: the parts of a SaveData copy each copy keeps for itself blanked (BlankOwnSaveParts), for netplay_hello's state digest.
void NetplaySaveBlankOwn(unsigned char *save) {
    BlankOwnSaveParts(save);
}
namespace netplay_internal {

// Test hook (DC_NETPLAY_TEST_INPUT_FROM_LINK=1): this copy's --input script counts frames from the first link, not from
// boot; it stays at its frame 0 until then. A host runs unpaced while alone (about 200 frames a second), so a press at
// a fixed host frame landed before or after a title join depending on when the joiner came: n-debug-start-ingame's
// L3+R3 at host frame 3600 opened the picker on the host alone whenever the joiner was late (a RAM wait, a loaded PC;
// red on the coop tip on 2026-10-21, the host had held 8710 frames for the join). Mutation no_input_link: boot frames.
std::int64_t g_serve_input_base = -1; // coop-serve: the running job's start frame (its input script counts from it), or -1
COOP_LOCAL(g_serve_input_base, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::vector<InputHold> g_input_holds;
COOP_LOCAL(g_input_holds, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
bool                   g_input_holds_read = false;
COOP_LOCAL(g_input_holds_read, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal

// The script frame the pump applied this frame (ScriptInputFor reads the script round it); -1 before the first.
std::int64_t g_script_frame = -1;
COOP_LOCAL(g_script_frame, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
namespace netplay_internal {

// The party status as each checksum saw it, written out beside the parts when the copies part
// (netplay-desync-p<player>-<tick>.bin in the desync folder beside the log: coop-desyncfiles) so the two files show which bytes differ.
std::vector<unsigned char> g_status_at[8];
COOP_LOCAL(g_status_at, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// The floor's slots as each checksum saw them, as text (chests, events, trap circles: every slot, in use or free), written
// beside the status dump when the copies part (netplay-desync-floor-p<player>-<tick>.txt), so a floor-part desync
// shows which slot differs.
std::string g_floor_text;
COOP_LOCAL(g_floor_text, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::string g_floor_at[8];
COOP_LOCAL(g_floor_at, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-floorsnap: the SaveData as each checksum saw it (SaveSum's bytes, config and play time blanked), written out when
// the copies part on the save part alone (netplay-desync-save-p<player>-<tick>.bin), so cmp names the field.
std::vector<unsigned char> g_save_bytes;
COOP_LOCAL(g_save_bytes, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::vector<unsigned char> g_save_at[8];
COOP_LOCAL(g_save_at, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-floorsnap: the monsters as each checksum saw them (state, hp, where), appended to the floor text, so a desync in
// the monsters part alone (w-world-split next-floor, 2026-10-24, one run in eight) names the monster that differs.
std::string g_monsters_text;
COOP_LOCAL(g_monsters_text, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-joindesync: the live hits (every active slot, as summed) and the settings stage's inputs at full precision, appended to
// the floor text, so a hits-only or stage-0 desync on a floor (Jep's 2026-10-28e B1 ticks 23100, 25980) names its field.
std::string g_hits_text;
COOP_LOCAL(g_hits_text, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::vector<unsigned char> g_status;
COOP_LOCAL(g_status, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

Linger g_linger;
COOP_LOCAL(g_linger, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

CatchReceiver g_rx;
COOP_LOCAL(g_rx, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
RxItem        g_rx_whole;
COOP_LOCAL(g_rx_whole, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-six wave 3 (T10, the queue): the host, a Hello from a joiner past player 2 (peer from) whose copy is not in the lockstep while
// the game runs: it waits, and is told so twice a second while its Hellos come (one catch-up at a time; a running game takes a third
// copy with wave 4's per-group join). DC_NETPLAY_MUTATE=star_wait_unsaid (the queue test's twin): nothing said, as before.
std::deque<int> g_star_queue; // coop-six wave 4 (4f): the peers told to wait, in the order they came (StarQueueNext takes the first in turn)
COOP_LOCAL(g_star_queue, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

std::string g_test_shot; // coop-itemsend: DC_COOP_MENUSHOTS's next frame to write
COOP_LOCAL(g_test_shot, "a test's hook or line (this copy's)");
ShotWriter g_shots;
COOP_LOCAL(g_shots, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// The game thread's own shot lines ("series frame", "frame taken") while it replays: a test copy's stdout is unbuffered
// (DC_QA_ONE_STREAM), so each line is a write to the harness's pipe, and through his catch-up they cost a tick about 7 ms
// (run 5: 9.5 ms a tick outside the netplay tick with the captures at 1.4 ms, 2.8 with no series: 60 ticks a second). Held
// here and said, in order, at the first frame after the replay.
std::string g_replay_lines;
COOP_LOCAL(g_replay_lines, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal

// coop-dranscheat (coop_inventory.hpp): each player's L1+R1 held, then Select+Triangle, on the agreed pads gives that player a Dran's
// Feather once per press of the whole chord; while L1 and R1 are both held, and after until Select, Triangle and Start are all up,
// that player's Select, Triangle and Start are taken off the agreed pad, so no ring, menu, menu claim or pause opens for the press.
// Before Route reads the pads, so every reader and a catch-up's replay (whose recorded pads come before this) see the same. The two
// flags follow the agreed pads alone. The chord keeps clear of the game's own pad-1 debug chords, which read the copy's raw pad and
// so cannot be masked here: Select+Start (the developer menu while DebugMode is on, which a --jump turns on), R3 with all four
// shoulders (the debug mode toggle), Select+L2 (the debug pad's modifier), L3+R3 (the debug start picker) and L3 (the town's debug
// overlay, her member swap). DC_COOP_MUTATE=dranscheat_mask: Select, Triangle and Start go on to the game as before (twin).
static bool g_cheat_chord[2] = {};
COOP_LOCAL(g_cheat_chord, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
static bool g_cheat_mask[2] = {};
COOP_LOCAL(g_cheat_mask, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

static void DransCheatPads() {
    if (!coop::DransCheatOn()) {
        return;
    }

    constexpr std::uint16_t kHeld = kInputL1 | kInputR1;
    constexpr std::uint16_t kChord = kHeld | kInputSelect | kInputTriangle;
    constexpr std::uint16_t kMasked = kInputSelect | kInputTriangle | kInputStart;

    for (int i = 0; i < 2; ++i) {
        auto      &buttons = g_link.synced[i].buttons;
        const bool chord = (buttons & kChord) == kChord;

        if (chord && !g_cheat_chord[i]) {
            coop::DransCheatGive(i);
        }
        g_cheat_chord[i] = chord;

        if ((buttons & kHeld) == kHeld) {
            g_cheat_mask[i] = true;
        } else if ((buttons & kMasked) == 0) {
            g_cheat_mask[i] = false;
        }
        if (g_cheat_mask[i] && !coop::Mutated("dranscheat_mask")) {
            buttons &= ~kMasked;
        }
    }
}
namespace netplay_internal {

// Hands port 1 (the menus) to player 2 or back; see netplay.hpp. Runs on the agreed pads and the
// game's state as the tick starts, the same in both copies.
// ---- coop-localmenu: commands (netplay_cmd.hpp) ----------------------------------------------------------------------------
std::vector<NetCommand> g_command_queue;           // this copy's own player's, not yet on a frame
COOP_LOCAL(g_command_queue, "this copy's own player's, not yet on a frame");
std::vector<NetCommand> g_commands_left; // coop-cmdqueue: a closed link's, to be done here (CommandsLand)
COOP_LOCAL(g_commands_left, "this copy's own player's, left by the link that closed");
} // namespace netplay_internal
namespace {
NetCommandHandler       g_command_handlers[256] = {};
COOP_LOCAL(g_command_handlers, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace
namespace netplay_internal {
std::vector<RecordedCommand> g_recorded_commands;
COOP_LOCAL(g_recorded_commands, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// coop-asktwice test hook (DC_NETPLAY_TEST_QUEUE_HOLD=KIND): this copy's first queued command of that kind, and all behind it, go on no frame of the link they
// were made in, as where the link closes before a long queue (one command a frame) has gone out.
std::uint32_t g_test_queue_session = 0;
COOP_LOCAL(g_test_queue_session, "a test hook's: the link this copy's queue is held in");

bool TestQueueHeld(const NetCommand &front) {
    static const int kind = TestEnvInt("DC_NETPLAY_TEST_QUEUE_HOLD", 0);

    if (kind <= 0 || front.kind != kind || (g_test_queue_session != 0 && g_test_queue_session != (std::uint32_t) g_link.session)) {
        return false;
    }
    if (g_test_queue_session == 0) {
        std::fprintf(stderr, "netplay: test: the queue is held from command %d on [link tick %lld]\n", (int) front.kind, (long long) g_link.tick);
    }
    g_test_queue_session = (std::uint32_t) g_link.session;
    return true;
}

// (R1 step 2: the lockstep source's kCmdMembers first, then its player's own: one a frame either way)
NetCommand TakeQueuedCommand(std::int64_t frame) {
    for (NetCommand members{}; MembersCommandTake(members);) {
        if (StarJoinMembersPlaced(members, frame)) {
            for (const coop::PlayerNum p : coop::Joiners()) { // (R1 step 3: a drop's hold at rest ends where its command puts it out)
                if ((members.b & CopyBit(p)) != 0) {
                    HoldDropPlaced(p, frame + 1);
                }
            }
            return members;
        }
    }
    if (g_command_queue.empty() || TestQueueHeld(g_command_queue.front())) {
        return NetCommand{};
    }

    NetCommand command = g_command_queue.front();

    g_command_queue.erase(g_command_queue.begin());
    return command;
}
} // namespace
namespace netplay_internal {

// R3 S2b (Jep 11-28, same rules for everyone): any joiner's, player 2 too: with player 3 the pair partner, player 2 joins as a star seat and
// its pick (sent: "player 2's pick 2 goes to every copy") was refused by the 3-6 bound, so it had no member: its town body stood Xiao in
// and on a floor its seat never loaded (no body, no place in the opening). DC_NETPLAY_MUTATE=star_pick_from_three (twin): 3-6, as before.
void JoinPickApply(coop::PlayerNum from, int player, int member, std::int64_t tick) {
    const int first = NetplayMutated("star_pick_from_three") ? 3 : 2; // (the twin: the old bound)

    if (from != coop::kHost || player < first || player > coop::kMaxPlayers || member < 0 || member >= 6) {
        return;
    }
    const bool set = coop::SetPick(player - 1, member, coop::MemberWhy::kNet);

    std::fprintf(stderr, "netplay: star: player %d plays member %d from tick %lld, the host's word (its lobby pick)%s\n", player, member, (long long) tick,
                 set ? "" : ": refused (held by another player)");
}

void ApplyCommand(coop::PlayerNum player, const NetCommand &command, std::int64_t tick) {
    if (command.kind == kCmdNone) {
        return;
    }

    std::fprintf(stderr, "netplay: command %d (a %d b %d c %u) from player %d applied at tick %lld\n", (int) command.kind, (int) command.a,
                 (int) command.b, (unsigned) command.c, player.n(), (long long) tick);

    // coop-six wave 4 (4f): a star joiner's pick, the host's word, on every copy of the group alike (players 3-6: their member; DC_NETPLAY_MUTATE=
    // star_pick_unsaid on the host is its twin: never sent)
    // R1 step 2: the lockstep source's change of its copy set (netplay_members.cpp)
    if (command.kind == kCmdMembers) {
        MembersCommandApply(player, command, tick);
        return;
    }

    if (command.kind == kCmdJoinPick) { // (coop-bodyload: the twin's alone, join_pick_late; a join's command carries it, MembersCommandApply)
        JoinPickApply(player, command.a, command.b, tick);
        return;
    }

    // (tests, DC_NETPLAY_TEST_STAR_JOIN_CLOCK on the host: a test command whose b is 0xC1 puts the town's clock to c / 10000 on every copy at
    // its tick, a command of the group's lockstep that a star joiner's replay applies on its tick too)
    if (command.kind == kCmdTest && command.b == 0xC1 && mode == GAME_MODE_EDIT && SaveData != nullptr) {
        NowTime = (float) command.c / 10000.0f;
        SaveData->SetNowTime(NowTime);
        std::fprintf(stderr, "netplay: test: the town's clock to %.4f at tick %lld (player %d's test command)\n", NowTime, (long long) tick, player.n());
        return;
    }
    // (tests, DC_NETPLAY_TEST_JOIN_AFTER_SPLIT on the host: b 0xC4 says that join's state set went (a = its player), a command of the group's lockstep
    // its replay applies too: every copy's gate warp "setof+K" counts from its tick, so the row's split comes past the state set's tick whatever the
    // PC's load made of the joins before it; a fixed link tick raced them: test_sixsplit's split_inside_a_joiners_catch_up, red under load)
    if (command.kind == kCmdTest && command.b == 0xC4) {
        g_test_state_set_from = g_test_state_set_from < 0 ? tick : g_test_state_set_from;
        std::fprintf(stderr, "netplay: test: player %d's state set went (the host's word) at tick %lld\n", (int) command.a, (long long) tick);
        return;
    }
    // (tests, DC_NETPLAY_TEST_STAR_J_COMMAND on the host: b 0xC3 moves the town's clock on by c / 10000, a command that parts a copy applying it
    // twice; the host puts it on a star join's J, StarJoinTestCommandAt)
    if (command.kind == kCmdTest && command.b == 0xC3 && mode == GAME_MODE_EDIT && SaveData != nullptr) {
        NowTime += (float) command.c / 10000.0f;
        SaveData->SetNowTime(NowTime);
        std::fprintf(stderr, "netplay: test: the town's clock on by %.4f to %.4f at tick %lld (player %d's test command)\n", (float) command.c / 10000.0f, NowTime,
                     (long long) tick, player.n());
        return;
    }

    // coop-six wave 4 (4f): a star joiner's profile bag, the host's words (kCmdJoinBag), on every copy of the group on their ticks (the joiner's
    // in its replay); the host's own copy files the bag its seat held (as a pair's join)
    if (command.kind == kCmdJoinBag && player == coop::kHost) {
        const int who = command.b & 7;

        if ((command.b & 0x4000) != 0) {
            coop::ProfileBagsJoinWordsBegin(who, (int) command.c);
        } else if ((command.b & 0x8000) != 0) {
            coop::ProfileBagsJoinWordsEnd(who, (int) command.c, g_link.player.host());
        } else {
            coop::ProfileBagsJoinWord(who, (int) command.a | (int) (command.b >> 3) << 8, command.c);
        }
        return;
    }

    if (NetCommandHandler handler = g_command_handlers[command.kind]; handler != nullptr) {
        handler(player.n(), command, tick); // (netplay.hpp's handlers: co-op code's int, A3's next slices)
    }
}
} // namespace netplay_internal
namespace {

// coop-hookpads (test_groups' host-less door call, once a test's answer came as a press): the press that answered a ready question went on
// to the game on the tick the world ran again, the question closed: player 2's Cross at her door took her in and ended her group. A
// person's Cross does the same. The buttons an answer took (NetplayTakeAnswerPress, every copy on one tick: the answer comes from the
// agreed pads) are kept from the game until that player lets them go: the routed ports and the per-player presses, players 3-6's pads
// (NetplayPlayerPad); the agreed pads themselves (the lockstep's, a catch-up's record) are untouched. DC_NETPLAY_MUTATE=
// answer_press_reaches_game (twin): it reaches the game, as before.
std::uint16_t g_answer_taken[coop::kMaxPlayers] = {};
COOP_LOCAL(g_answer_taken, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void StripAnswerTaken() {
    if (NetplayMutated("answer_press_reaches_game")) {
        return;
    }
    // (coop-onepath S3: the game's pad by its player, whoever it is, and every joiner's lane by its own; it was players 1 and 2's ports alone)
    if (g_game_pad_player >= 1 && g_game_pad_player <= coop::kMaxPlayers) {
        g_link.routed[0].buttons &= (std::uint16_t) ~g_answer_taken[g_game_pad_player - 1];
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (k > 0) {
            g_link.routed[k].buttons &= (std::uint16_t) ~g_answer_taken[k];
        }
        g_player_pressed[k] &= (std::uint16_t) ~g_answer_taken[k];
    }
}
} // namespace
namespace netplay_internal {

void Route(bool presses_done) {
    if (!presses_done) {
        TestMenuPresses();
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) { // (coop-hookpads: an answer's buttons, let go: the game's again)
        if ((g_link.synced[k].buttons & g_answer_taken[k]) == 0) {
            g_answer_taken[k] = 0;
        }
    }

    // coop-wave2 (localaudit 3.6, design for three): player 2's claim of port 1 (her Start or Triangle took retail's menu, menu_owner
    // 2, a 2-player single field) is retired. Linked play is always co-op, where each player's Triangle opens their own local menu
    // (coop_fullmenu.cpp) and Start their own pause (coop_pause.cpp): the claim's buttons were all masked off there, so port 1 was
    // player 1's every tick; it now is by rule. (Its twins DC_COOP_MUTATE=menuclaim/triangleclaim and DC_NETPLAY_MUTATE=menu_claim/
    // fullmenu_owner go with it.)
    // coop-arrivalfull: the arriver's pad, while its arrival plays again (coop::ArrivalWalkPlayer), is neutral on both copies.
    // (coop-samewalk: any walker's, players 1-6: the pads of the lockstep are every player's)
    if (const coop::MaybePlayer walker = coop::ArrivalWalkPlayer(); walker.has()) {
        g_link.synced[walker.get().slot()] = Neutral();
    }
    // coop-hookpads (b3's host door call: as the call closed, every copy of the host-less group took player 1's body in by the mayor's door
    // and the group ended): a copy of the host-less group takes no ticks of the host's, so player 1's agreed pad kept its last value from
    // before he left the group, the Cross that took him in, held for good; nothing read it while the world held for the call, and the
    // game, running again, read it as a new press at the door. His pad in the group is at rest. DC_NETPLAY_MUTATE=hostless_host_pad_stale
    // (twin): his last pad held, as before.
    if (g_link.hostless != 0 && !g_link.player.host() && !NetplayMutated("hostless_host_pad_stale")) {
        g_link.synced[0] = Neutral();
    }
    PadProbe(); // coop-padswap test hook
    MesPresses(); // coop-closetitem test hook
    DransCheatPads(); // coop-dranscheat
    const InputPadState &one = g_link.synced[0];
    std::uint16_t        pressed[coop::kMaxPlayers] = {};

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        pressed[k] = (std::uint16_t) (g_link.synced[k].buttons & ~g_link.previous[k].buttons);
    }
    g_link.routed[0] = one;
    g_game_pad_player = 1; // coop-scriptmenus
    g_link.routed[0].buttons &= ~coop::PlayerWheelMask(); // coop-wheelcrash: his ring's buttons are the ring's
    if (coop::ElementRingOpen(coop::kHost)) {
        // coop-p2controls3: his element ring is a menu of his: he stands while it is open, as in his own menu
        const InputPadState still = Neutral();

        g_link.routed[0].left_x = still.left_x;
        g_link.routed[0].left_y = still.left_y;
        g_link.routed[0].right_x = still.right_x;
        g_link.routed[0].right_y = still.right_y;
    }
    // coop-onepath S3 (Jep 12-02, one path for every joiner 2-6): each joiner's lane, routed[p - 1] for player p 2-6: its agreed pad, at
    // rest where the routing holds it (below), by one rule for all. Port 1 was player 2's alone (its pad by number, held by its menus and its
    // scenes) and players 3-6 read their agreed pads unheld: a seat walked on in its own menu as player 2 stood. routed[0] stays the
    // game's pad (its player any player: g_game_pad_player). DC_NETPLAY_MUTATE=lanes_two_only (twin): players 3-6's lanes unheld, as before.
    // coop-fullmenu: a joiner's pad reaches the world while it has no menu of its own (the first menu shut while his second
    // stays open gives it back; its second menu beside his first keeps it).
    const bool lanes_two_only = NetplayMutated("lanes_two_only");
    std::uint8_t lanes_held = 0; // (bit k: routed[k] the twin leaves unheld)

    for (int k = 1; k < coop::kMaxPlayers; k++) {
        const bool unheld = lanes_two_only && k >= 2;

        g_link.routed[k] = unheld || !coop::FullMenuRunsFor(k + 1) ? g_link.synced[k] : Neutral();
        lanes_held = (std::uint8_t) (lanes_held | (unheld ? 1u << k : 0u));
    }
    // coop-sceneowner: her floor's opening scene, joined, is hers to the end: the game's pad (port 1, the scene's text and its
    // player) is hers, and his reaches nothing while he watches (there is no partner of his on the floor yet).
    // (The handover is in the state set: the same on both copies, a catch-up's replay included.)
    // (coop-stage4 4e part 2: so too her own talk or event carried through her merge, till its swap)
    // (a Toan story scene another player plays for the game's player: below, for any player)
    // (coop-onepath S3: the scene's or the carried event's player, CoopTownSwapDeferredPlayer: a joiner 2-6; it was player 2's pad whoever's)
    const int owner = CoopWorldsSceneOwner() >= 2 ? CoopWorldsSceneOwner() : CoopTownSwapDeferred() ? coop::CoopTownSwapDeferredPlayer() : 0;
    if (owner >= 2 && owner <= coop::kMaxPlayers) {
        g_link.routed[0] = g_link.synced[owner - 1];
        g_game_pad_player = owner; // coop-scriptmenus
        g_link.routed[owner - 1] = Neutral();
        // (test hook DC_COOP_TEST_DEFER_CROSS, both copies: her Cross reads her carried talk through)
        static const bool defer_cross = TestEnvOn("DC_COOP_TEST_DEFER_CROSS");
        if (defer_cross && CoopTownSwapDeferred() && !CoopWorldsPairApart() && g_link.tick % 30 < 4) { // (read through once together: apart it would only start her talk again)
            g_link.routed[0].buttons |= kInputCross;
        }
    }
    // coop-localmenu stage 3a: a player in a menu of their own copy (the bit, the same on every copy) reaches the world with
    // nothing; the menu's engine reads their agreed pad itself.
    // (coop-onepath S3: every player's, 1-6: routed[0] player 1's here, routed[p] player p + 1's lane)
    for (int p = 0; p < coop::kMaxPlayers; p++) {
        // (coop-stage4: twins DC_COOP_MUTATE=townmenu_walks / p1townmenu_walks, both copies: a joiner's / his pad reaches the town under
        // the town menu, as before)
        // (coop-opt7: so too a player in a presentation of their own; its engine reads their agreed pad)
        if ((lanes_held & (1u << p)) == 0 &&
            (coop::PlayerPresenting(coop::PlayerFromWire(p + 1)) || (coop::PlayerInMenu(p + 1, coop::kActorMenuLocal) &&
            !(coop::PlayerInMenu(p + 1, coop::kActorMenuTown) && coop::Mutated(p > 0 ? "townmenu_walks" : "p1townmenu_walks"))))) {
            g_link.routed[p] = Neutral();
            pressed[p] = 0;
        }
    }
    // R3 S9b (Jep): a group without player 1 on a floor plays its leader as the game's player (CoopWorldsGroupResident): the game's pad is its
    // leader's, as a menu or presentation of its own leaves it at rest; player 1's (absent: at rest) reached the game's player, which stood
    // where he left it for good. Its own pad stays its own too (its ready check and menus read it; its body is not stepped). DC_COOP_MUTATE=hostless_no_resident
    // (twin): no swap, his pad the game's, as before.
    // (coop-toanfix3: and in town a story scene the group watches together: CoopTownSceneLeader)
    if (const int r = std::max(CoopWorldsGroupResident(), CoopTownSceneLeader()); r >= 2 && r <= coop::kMaxPlayers) {
        const bool rests = coop::PlayerPresenting(coop::PlayerFromWire(r)) || coop::PlayerInMenu(r, coop::kActorMenuLocal);

        g_link.routed[0] = rests ? Neutral() : g_link.synced[r - 1];
        g_game_pad_player = r; // coop-scriptmenus
    }
    // swapduel: a Toan story scene another player plays for the game's player (CoopWorldsStoryTaker: the roles swapped for it): the game's
    // pad is that player's, its own port (player 2's) at rest; players 3-6's bodies are held by Walk.
    // coop-p12sweep: any player (it was player 2's alone: CoopWorldsStoryOwner() == 2), after a group's leader's routing (the scene's taker
    // plays the game's player in its place), a menu or presentation of its own at rest as the leader's.
    if (const int s = CoopWorldsStoryTaker(); s >= 2 && s <= coop::kMaxPlayers) {
        const bool rests = coop::PlayerPresenting(coop::PlayerFromWire(s)) || coop::PlayerInMenu(s, coop::kActorMenuLocal);

        g_link.routed[0] = rests ? Neutral() : g_link.synced[s - 1];
        g_game_pad_player = s; // coop-scriptmenus
        if ((lanes_held & (1u << (s - 1))) == 0) { // (coop-onepath S3: its own lane at rest, any joiner's; it was player 2's alone)
            g_link.routed[s - 1] = Neutral();
        }
    }
    // swapduel test hook (DC_WORLDS_TEST_STORY_CROSS=1, x-story-role, both copies alike): a Cross every 8 ticks on the game's pad while
    // a dungeon event plays (its text; game.qte_always_win wins its duel), so a row's scene reaches its end.
    static const bool story_cross = TestEnvOn("DC_WORLDS_TEST_STORY_CROSS");
    if (story_cross && mode == GAME_MODE_DUNGEON && BtEventMode != 0 && g_link.tick % 8 < 3) {
        g_link.routed[0].buttons |= kInputCross;
    }
    NetplayTestPad(g_link.tick, g_link.routed[0]);
    // coop-atlacross; coop-six wave 2: every player's presses and last pads alike (at rest, so none, for a player not in the game)
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        g_player_pressed[k] = pressed[k];
        g_link.previous[k] = g_link.synced[k];
    }

    StripAnswerTaken(); // coop-hookpads
    if (g_link.desync_tick < 0 && g_link.tick >= g_link.resynced_status_until) {
        std::snprintf(g_link.status, sizeof g_link.status, "Linked as %s (player %d)", NetplayShownName(g_link.player).c_str(), g_link.player.n());
    }
}
} // namespace netplay_internal
namespace {

// DC_NETPLAY_LATENCY=1: log each press's way from the pad to the game ("netplay-latency: ...").
bool Latency() {
    static const bool on = TestEnvOn("DC_NETPLAY_LATENCY");

    return on;
}
} // namespace
namespace netplay_internal {

void RttLargestNote(double rtt) {
    COOP_LOCAL_FN(log) static double largest = -1.0;
    COOP_LOCAL_FN(log) static bool   said = false;

    if (!Latency() || said) {
        return;
    }
    if (g_link.tick < 300) {
        largest = std::max(largest, rtt);
        return;
    }
    said = true;
    std::fprintf(stderr, "netplay-latency: the largest round-trip sample to link tick 300: %.0f ms\n", largest);
}
} // namespace netplay_internal
namespace {

// coop-delayrise2: the round trip that counts is that of the players who wait for this copy's pads (-1: not measured yet). The host counted peer 0's
// always, so after a slow player 2 went apart his buttons stayed late until it was back; every other player's counted only while it was in the
// lockstep. Nobody else in it: no trip at all. (An empty set is a pair's catch-up, no lockstep: its one peer's.)
// DC_NETPLAY_MUTATE=delay_counts_gone (twin): peer 0's always, as before.
double PadsRoundTrip() {
    const double own = LinkPeer().rtt_avg_ms;

    if (!g_link.player.host()) {
        return own < 0.0 ? own : own + g_link.relay_rtt_ms;
    }
    const std::uint8_t copies = CopiesAt(g_link.tick);

    if (copies == 0 || NetplayMutated("delay_counts_gone")) {
        return own < 0.0 ? own : std::max(own, StarSlowestRtt(-1));
    }
    return (copies & ~CopyBit(coop::kHost)) == 0 ? 0.0 : StarSlowestRtt(-1);
}

// The input delay follows the round trip: an input must cross to the other copy (half the round
// trip) before its tick, with one tick to spare (coop-inputdelay: was two; the round trip read on a LAN or one PC, 18 ms, is
// mostly both copies reading the socket once a tick, so one tick to spare covers it). It grows a tick at a time, each tick it wants more:
// a tick that grows gives two frames an input, so each input still goes out in four of the packets'
// last eight (it grew by six, then by three on the next tick, which left the frames of the first
// growth in one packet only: that one lost at link start, both copies waited for each other until the
// link went down, net-lag-300ms-5pct, 2026-10-20). It shrinks a tick after a second of wanting less,
// or after a quarter second while it is more than four ticks over (a shrink only skips reading the pad
// once). The stale_rtt mutation keeps the old five seconds, fast_growth the old six ticks at once.
void AdaptDelay() {
    // coop-ws5left (train 53's warm red of load-input-drift): a test's RTT spike (DC_NETPLAY_TEST_RTT_SPIKE) lands on its
    // ticks whether or not a round trip was read yet: with none, it is the spike alone (127.0.0.1's own round trip is
    // under a ms). Under load the fixture load's quiet held the first sample past the spike's ticks and the delay never
    // moved. DC_NETPLAY_MUTATE=spike_waits_average (load-input-drift-lateavg~twin): no delay change before a sample, as
    // before. Players set no spike: unchanged for them.
    double own = PadsRoundTrip();

    // coop-onesender-open (12-04, a 10% loss link: the arriver's picture stood 50 to 75 ms at a time in its first second): no sample counts while the one who
    // comes says it was slow (QuietSay), so the delay of the one there first stayed at 2 ticks and each late packet of its buttons stood the arriver's picture.
    // It served the join: the pieces' acknowledgements say the trip till a sample does. DC_NETPLAY_MUTATE=served_trip_unknown (twin): none, as before.
    if (own < 0.0 && g_catch.joiner_rests && g_catch.out_pieces.pacer.ack_ms > 0.0 && !NetplayMutated("served_trip_unknown")) {
        own = g_catch.out_pieces.pacer.ack_ms;
    }
    const bool   spike_alone = own < 0.0 && RttSpiked() && !NetplayMutated("spike_waits_average");

    if (!g_link.adaptive || (own < 0.0 && !spike_alone)) {
        return;
    }

    double tick_ms = 1000.0 / dc::platform::ConfigGet().tick_rate;
    // coop-six wave 3 (T11, the star): the host's inputs go to every joiner, so its trip is the slowest joiner's; a joiner's go to the
    // host and on from it, so its trip is its own and the slowest other joiner's (the host's word). Two players: the one peer's.
    double       rtt = (spike_alone ? 0.0 : own) + RttSpikeMs(g_link.tick);
    // coop-inputdelay2: once the others say how early this copy's pads come, the delay is its pads' longest trip of the last one
    // to two seconds (a tick at least: lockstep), never under the round trip's half; the round trip's own margin goes.
    const int    trip = SlackTrip();
    // coop-inputdelay (Jep 11-23): one tick to spare, was two (DC_NETPLAY_MUTATE=delay_floor_three, the twin: two, floor 3)
    int    want = std::clamp((int) std::ceil(rtt / 2.0 / tick_ms) + (Twin3() ? 2 : 1), g_link.least_delay, 30);

    if (trip != kSlackNone && !Twin3()) {
        // coop-paceslack (Jep 11-27): a trip counts up to the round trip's half and one tick to spare, no more. A trip is ticks (the
        // reader's tick less the sender's, one more when the reader waited), so it holds the copies' pace too: while this copy runs
        // behind (a loaded PC), the reader runs ahead on the pads it has and waits at this copy's delay, a trip of the delay and one,
        // and each wait grew the delay a tick with no end (player 2 at 13 ticks on a 3 ms round trip, test_chests under load). A
        // longer delay cannot make up a slower pace, only the network's time. DC_NETPLAY_MUTATE=slack_pace_grows (twin): unbounded.
        const int half = (int) std::ceil(rtt / 2.0 / tick_ms);
        const int counted = NetplayMutated("slack_pace_grows") ? trip : std::min(trip, half + 1);

        // (DC_NETPLAY_MUTATE=slack_no_floor, the floor's twin: 1 tick whatever the trips and the round trip say)
        want = NetplayMutated("slack_no_floor") ? 1 : std::clamp(std::max({counted, half, 1}), 1, 30);
    }

    if (want > g_link.delay) {
        g_link.delay = std::min(want, g_link.delay + (NetplayMutated("fast_growth") ? 6 : 1));
        g_link.shrink_wait = 0;

        static const bool drop = TestEnvOn("DC_NETPLAY_DROP_GROWTH");

        if (drop && g_link.drop_tick < 0) {
            g_link.drop_tick = g_link.tick;
            std::fprintf(stderr, "netplay: test drop of tick %lld's packets (the first delay growth)\n", (long long) g_link.tick);
        }
        std::fprintf(stderr, "netplay: input delay %d ticks at tick %lld (round trip %.0f ms)\n", g_link.delay, (long long) g_link.tick,
                     own); // (coop-six wave 3: the trip it follows; two players: the one peer's, as before)
    } else if (want < g_link.delay && ++g_link.shrink_wait >= (NetplayMutated("stale_rtt") ? 300 : g_link.delay - want > 4 ? 15 : 60)) {
        g_link.delay--;
        g_link.shrink_wait = 0;
        std::fprintf(stderr, "netplay: input delay %d ticks at tick %lld (round trip %.0f ms)\n", g_link.delay, (long long) g_link.tick,
                     own);
    } else if (want >= g_link.delay) {
        g_link.shrink_wait = 0;
    }
}

// coop-loadcause (2026-11-04): a test's input script reaches the game on the frames a quiet PC gives it. The pad is read
// once a tick, for frame tick + delay, and the delay follows the round trip, which a busy PC sends up (a copy stopped
// 300 ms in a tick reads as a 50 ms round trip on 127.0.0.1). Each growth moved every later press a frame later (the
// frames it passes over keep the last input) and each shrink a frame earlier, its tick reading nothing (a one-frame
// press there was lost). x-p2-lock-cam's floor comes from the Cross at its floor select: delay 3 built the floor its
// check passes on, 4 another, and which one a run got followed the PC's load (train 51 land 8 and 9). So with a script
// installed, frame at gets the script's input from the frame it holds at the link's first delay, read for each frame
// given (two on a growth); on a quiet PC that is the frame the pump applied, as before. Players have no script.
// DC_NETPLAY_MUTATE=script_follows_reads (load-input-drift's twin): the reads as before.
bool ScriptReads() {
    return g_script_frame >= 0 && InputScriptActive() && !NetplayMutated("script_follows_reads");
}
} // namespace
namespace netplay_internal {
GlobalsDump g_globals;
COOP_LOCAL(g_globals, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// coop-fx51a (coordinator 2026-11-05, shortest in ticks: a run's waste is read from its copies' logs, lib\Waste.ps1):
// DC_QA_TICK_MARK=1 stamps every line with the copy's game frame (coop.hpp TestLogFrame) and says each scripted press and
// stick move with the frame it applies on.
bool QaTickMark() {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_QA_TICK_MARK"));
    return on;
}

void ScriptPressTrace(const InputPadState &pad, std::int64_t at, std::int64_t tick) {
    static const bool    on = TestEnvOn("DC_NETPLAY_TEST_PRESS_FRAMES");
    COOP_LOCAL_FN(log) static std::uint16_t last = 0;
    COOP_LOCAL_FN(log) static std::uint32_t last_stick = 0x80808080u;

    if (!on && !QaTickMark()) {
        return;
    }
    if ((pad.buttons & ~last) != 0) {
        std::fprintf(stderr, "netplay: test: press %04x on frame %lld (read at tick %lld, delay %d)\n", pad.buttons & ~last,
                     (long long) at, (long long) tick, g_link.delay);
    }
    last = pad.buttons;
    const std::uint32_t stick = (std::uint32_t) pad.left_x << 24 | (std::uint32_t) pad.left_y << 16 | (std::uint32_t) pad.right_x << 8 | pad.right_y;

    if (stick != last_stick && QaTickMark()) {
        std::fprintf(stderr, "netplay: test: stick %08x on frame %lld (read at tick %lld, delay %d)\n", stick, (long long) at,
                     (long long) tick, g_link.delay);
    }
    last_stick = stick;
}

// coop-v03pt2-g9 (Jep 11-30): the script frame a read gives never goes back past one already given. Under an anchor's hold the
// script frame stands still while the link's delay moves, so a shrink below the delay of the last release (script_delay) read
// the frames before the hold again: a press that ended there came back for as long as the shrink lasted (test_daytrans' 17- and
// 23-tick Cross on her pad at a 2 -> 1 shrink in the hold, her talk closed before the day's load; players have no script).
// DC_NETPLAY_MUTATE=script_reads_back (the twin): the frame as the delay puts it, back too.
InputPadState ScriptInputFor(std::int64_t at, std::int64_t tick) {
    // (never past an anchor not yet happened: the lines after it wait for it, coop-anchors)
    std::int64_t read = std::min(g_script_frame + (at - tick) - g_link.script_delay, CoopInputAnchorsLimit());

    if (static const bool back = NetplayMutated("script_reads_back"); !back) {
        read = std::max(read, g_link.script_read);
        g_link.script_read = read;
    }
    InputScriptApply(read);

    InputPadState input = OwnInput(g_link.player.n());

    input.connected = true;
    return input;
}

// A trace of each copy's inputs and state checksums, with DC_COOP_NETTRACE set, to diff when they part.
void Trace(const InputPadState &one, const InputPadState &two, std::uint32_t sum) {
    static const bool trace = TestEnv("DC_COOP_NETTRACE") != nullptr;

    if (trace) {
        float angle = NowCamera__3 != nullptr ? NowCamera__3->angle : 0.0f;
        float next = NowCamera__3 != nullptr ? NowCamera__3->next_angle : 0.0f;

        // (coop-fx51a: "here", the floor this copy's worlds take it to be on (CoopWorldsHereFloor), outside the checksum: the
        // fixture fidelity self-test compares it between the copy that saved a state and one that loaded it)
        std::fprintf(stderr, "nettrace %lld p1 %04x %02x%02x p2 %04x %02x%02x state %08x task %d mode %d camera %.4f>%.4f random %08x here %d\n",
                     (long long) g_link.tick, one.buttons, one.left_x, one.left_y, two.buttons, two.left_x, two.left_y, sum, (int) gameTask,
                     (int) mode, angle, next, PortRandState(), CoopWorldsHereFloor());
    }
}
} // namespace
namespace netplay_internal {

// DC_NETPLAY_SAVE_AT=N (the host): on tick N the host writes save 0 as the save screen does. DC_NETPLAY_LOAD_AT=M (the
// host): on tick M the host calls a resync whose state is save 0 read back, so both copies go on from it. Test save
// folders only: these are test variables, which the launchers never set.
// coop-fx51a (Jep, 2026-11-04: no fixed tick waits): DC_NETPLAY_SAVE_AT=loaded: the save on the first link tick after a
// state fixture was put back (StateFileApply), so a test that starts on a fixture saves at its moment, not at a tick count.
std::int64_t g_state_file_applied = -1; // the link tick a state file was last put back on (-1: none)
COOP_LOCAL(g_state_file_applied, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

void SaveLoadHooks(std::int64_t tick) {
    static const char *const  save_spec = TestEnv("DC_NETPLAY_SAVE_AT");
    static const bool         save_on_load = save_spec != nullptr && std::strcmp(save_spec, "loaded") == 0;
    static const std::int64_t save_at = save_on_load ? -1 : TestEnvInt("DC_NETPLAY_SAVE_AT", -1);
    // coop-fx51b (no fixed tick waits): DC_NETPLAY_LOAD_AT=saved: the load once both copies compared in sync after the save
    // and the save data has moved on from it (its checksum no longer the save's), so what the load brings back differs from
    // what both copies have (a joiner that kept its own would show it).
    static const char *const  load_spec = TestEnv("DC_NETPLAY_LOAD_AT");
    static const bool         load_on_save = load_spec != nullptr && std::strcmp(load_spec, "saved") == 0;
    static const std::int64_t load_at = load_on_save ? -1 : TestEnvInt("DC_NETPLAY_LOAD_AT", -1);
    COOP_LOCAL_FN(test) static bool               saved_on_load = false;
    COOP_LOCAL_FN(test) static std::int64_t       checked_at_save = -1; // g_link.checked as the save was written (-1: no save yet)
    COOP_LOCAL_FN(test) static std::uint32_t      saved_sum = 0;        // the save's checksum as written

    if (!g_link.player.host() || SaveData == nullptr) {
        return;
    }

    const bool load_save = save_on_load && !saved_on_load && g_state_file_applied >= 0 && tick > g_state_file_applied;

    if (load_save) {
        saved_on_load = true;
        std::fprintf(stderr, "netplay: test: the fixture was put back at tick %lld: saving on tick %lld\n", (long long) g_state_file_applied,
                     (long long) tick);
    }
    if (tick == save_at || load_save) {
        std::vector<unsigned char> written;
        bool                       saved = SaveSlotWriteNumbered(0, &written);

        // The checksum of the save as written, which a load gives back.
        std::fprintf(stderr, saved ? "netplay: saved at tick %lld to slot 0 (checksum %08x)\n" : "netplay: could not save at tick %lld (checksum %08x)\n",
                     (long long) tick, saved ? SaveSum(written.data()) : SaveSum());
        if (saved) {
            checked_at_save = g_link.checked;
            saved_sum = SaveSum(written.data());
        }
    }

    const bool load_saved = load_on_save && checked_at_save >= 0 && g_link.checked > checked_at_save && SaveSum() != saved_sum;

    // The load itself waits for the resync's state (TakeState), so what both copies take is the save as written.
    if (load_saved) {
        checked_at_save = -1; // (once)
        std::fprintf(stderr, "netplay: test: in sync since the save and its data moved on (checksum %08x, the save's %08x): loading on tick %lld\n",
                     SaveSum(), saved_sum, (long long) tick);
    }
    if (tick == load_at || load_saved) {
        g_link.loaded_tick = tick;
        ResyncCause("test: the host loaded slot 0 (DC_NETPLAY_LOAD_AT)", "SaveLoadTick");
        g_link.resync_tick = tick + g_link.delay + 30;
        std::fprintf(stderr, "netplay: the host loaded slot 0 at tick %lld; both take it at tick %lld\n", (long long) tick,
                     (long long) g_link.resync_tick);
    }
}
} // namespace

void LogPads() {
    FakeSteamPad();

    COOP_LOCAL_FN(log) static int         every = 0;
    COOP_LOCAL_FN(log) static std::string last = "(not yet)"; // so the first look is logged, pads or none

    if (every-- > 0) {
        return;
    }
    every = 120;

    int             count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    std::string     now;

    for (int i = 0; ids != nullptr && i < count; i++) {
        char        one[160];
        const char *name = SDL_GetGamepadNameForID(ids[i]);

        std::snprintf(one, sizeof one, "%s%04x:%04x %s", i ? "; " : "", SDL_GetGamepadVendorForID(ids[i]), SDL_GetGamepadProductForID(ids[i]),
                      name != nullptr ? name : "?");
        now += one;
    }
    SDL_free(ids);

    // coop-nopads: the guard (dcq reds a run whose copy prints it): a joystick no copy made itself, under the test harness.
    if (TestEnv("DC_QA_STOP_FILE") != nullptr) {
        int             sticks = 0;
        SDL_JoystickID *all = SDL_GetJoysticks(&sticks);

        for (int i = 0; all != nullptr && i < sticks; i++) {
            if (!SDL_IsJoystickVirtual(all[i])) {
                const char *name = SDL_GetJoystickNameForID(all[i]);
                std::fprintf(stderr, "nopads: a real controller reached this test copy: %04x:%04x %s\n", SDL_GetJoystickVendorForID(all[i]),
                             SDL_GetJoystickProductForID(all[i]), name != nullptr ? name : "?");
            }
        }
        SDL_free(all);
    }

    if (now != last) {
        last = now;
        std::fprintf(stderr, "netplay: pads: %s (raw HID: hidapi_xbox=%s rawinput=%s)\n", now.empty() ? "none" : now.c_str(),
                     SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX) != nullptr ? SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX) : "default",
                     SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT) != nullptr ? SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT) : "default");
    }
}

// Steam Input: while Steam owns the controllers (this copy runs as Spacewar), the pad Steam reads for us plays as the
// first pad whenever something on it is pressed; otherwise SDL's pads and the keyboard do, as always.
void SteamPadOverride() {
    COOP_LOCAL_FN(own) static bool          set = false;
    COOP_LOCAL_FN(log) static bool          said = false;
    COOP_LOCAL_FN(own) static InputPadState state;
    NetSteamPadState     pad;

    if (NetSteamPad(pad) && pad.input) {
        state = InputPadState{};
        state.connected = true;
        state.buttons = pad.buttons;
        state.left_x = pad.left_x;
        state.left_y = pad.left_y;
        state.right_x = pad.right_x;
        state.right_y = pad.right_y;
        InputSetOverride(0, &state);
        set = true;

        if (!said) {
            said = true;
            std::fprintf(stderr, "netplay: steam input plays the first pad (buttons %04x)\n", pad.buttons);
        }
    } else if (set) {
        InputSetOverride(0, nullptr);
        set = false;
    }
}
namespace netplay_internal {
// coop-six wave 4 (4f, item 3): one join per joiner's peer, served at once (a lobby start of six sends five joins within a second: each its own
// catch-up beside the lockstep; only the naming of J goes one at a time, a copy set due at a time). DC_NETPLAY_MUTATE=star_joins_one (twin):
// one join at a time, the rest in T10's queue, as before.
StarJoin g_sjs[kNetSocketPeers];
COOP_LOCAL(g_sjs, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

bool g_state_load_pending = TestEnv("DC_STATE_LOAD_AT") != nullptr; // coop-fixtures: a state file still to be put back
COOP_LOCAL(g_state_load_pending, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal

void NetplayFrameStart() {
    // (the copy's own frames on its lines, linked or apart: the link tick stands still while apart, fx51d 2026-11-05)
    TestLogFrame((long long) dc::app::GameFrameCount());
    g_mode_frames++; // coop-splitcard (PreloadStandStill: after the mode's first frame)
    CoopViewTickStart(); // coop-camflash2: this tick's floor draw not yet made
    GlobalsDumpFrame(); // coop-fx51a: DC_QA_GLOBALS_DUMP
    TownAgainFrame();   // coop-fx51a: DC_COOP_TEST_TOWN_AGAIN
    SplitNoteFront();   // coop-pt3-focusstart: which of the PC's game windows is in front (a controller's Start seats there)
    QaStopSeen();          // coop-qastop (DC_QA_STOP_FILE)
    StateFileFrameStart(); // coop-stateload
    ServeFrameStart();     // coop-serve
    coop::WhereIsFrame();  // coop-whereis: its test lines (DC_COOP_TEST_WHEREIS)
    coop::OwnSoundFrame(); // coop-soundset: its test hooks (DC_COOP_TEST_SOUND_LOAD, DC_COOP_TEST_SOUND_TRACE)
    coop::OwnLookFrame();  // coop-wave4: its test hooks (DC_COOP_TEST_LOOK_SCRAMBLE, DC_COOP_TEST_LOOK_TRACE)
    if (COOP_LOCAL_FN(own) static bool checked = false; !checked) {
        checked = true;
        if (TestEnvInt("DC_NETPLAY_NAT_CHECK", 0) != 0) {
            NatCodecCheck();
        }
    }
    // The hold ends at the first frame in the resync's place itself (a joiner from the title passes a mode on the way, whose
    // one frame let tick 34 run before her town: one tick behind the host for good, 2026-10-26), or after kLoadWaitMs.
    if (g_link.load_hold) {
        COOP_LOCAL_FN(test) static auto held_since = std::chrono::steady_clock::time_point{};

        if (held_since == std::chrono::steady_clock::time_point{}) {
            held_since = std::chrono::steady_clock::now();
        }
        const bool there = RestartTarget(mode, MapNo, selectMapNo) == g_link.resync_target;
        const bool late = std::chrono::steady_clock::now() - held_since > std::chrono::milliseconds(kLoadWaitMs);

        if (there || late) {
            g_link.load_hold = false;
            held_since = {};
            std::fprintf(stderr, "netplay: resync load done: the lockstep goes on from tick %lld (player %d, %s)\n", (long long) g_link.tick, g_link.player.n(),
                         there ? "in the resync's place" : "the wait ran out");
            // coop-resyncblack (tests): DC_COOP_SHOT_AFTER_RESYNC=N with DC_COOP_SHOT_PATH: the frame N ticks after the resync's load.
            if (static const int shot_resync = TestEnvInt("DC_COOP_SHOT_AFTER_RESYNC", -1); shot_resync >= 0 && TestEnv("DC_COOP_SHOT_PATH") != nullptr) {
                g_shot_due = g_link.tick + shot_resync;
                std::fprintf(stderr, "netplay: test: the frame %d ticks after the resync's load is due at tick %lld\n", shot_resync, (long long) g_shot_due);
            }
        }
    }
    TripFrameStart(); // coop-snapshot
    {
        PeerScope from(NetplayHostTakesGroupState() ? PeerOfPlayer(g_link.source) : g_link.cur_peer);

        SnapFrameStart(); // coop-snapshot stage 4
    }
    StarJoinFrameStart(); // coop-six wave 4 (4f): a star join's state set, in its own scope

    // coop-floorjoin2 (tests): the frame after the join (NetplayTestShotAfterFrame writes it, outside the frame).
    if (g_shot_walk_after >= 0 && coop::ArrivalWalkPlayer().none()) {
        g_shot_due = g_link.tick + g_shot_walk_after;
        std::fprintf(stderr, "netplay: test: the arrival walk played out by tick %lld: the frame after the join is due at tick %lld\n",
                     (long long) g_link.tick, (long long) g_shot_due);
        g_shot_walk_after = -1;
    }
    if (g_shot_due >= 0 && g_link.up && !g_catch.active && g_link.tick >= g_shot_due) {
        // coop-onher: "%d" in the path is the shot's number (1 the join's, 2 the next catch-up's ...): a later merge's frame
        // no longer writes over the join's.
        COOP_LOCAL_FN(test) static int shot_no = 0;

        g_test_shot = TestEnv("DC_COOP_SHOT_PATH");
        if (const std::size_t at = g_test_shot.find("%d"); at != std::string::npos) {
            g_test_shot.replace(at, 2, std::to_string(++shot_no));
        }
        std::fprintf(stderr, "netplay: test: the frame at tick %lld, after the join, goes to %s\n", (long long) g_link.tick, g_test_shot.c_str());
        // coop-toanvis: model blocks whose meshes were not this copy's own models any more (a state set over a copy that had
        // changed its player), and how many were built again (w-town-apart -P2Follows -HerShotAt).
        std::fprintf(stderr, "draw3d: by the frame after the join: %d draws of a stale model block, %d blocks built again\n", dc::render::Draw3DStaleVisuals(),
                     dc::render::Draw3DRebuiltVisuals());
        // coop-joinvisuals: where the frame before it put the two (the tests' frame checks: her body, his).
        int spots[8];

        CoopScreenSpots(spots);
        std::fprintf(stderr, "coop-debug: screen spots at the shot: player feet (%d %d) head (%d %d), partner feet (%d %d) head (%d %d)\n", spots[0],
                     spots[1], spots[2], spots[3], spots[4], spots[5], spots[6], spots[7]);
        g_shot_due = -1;
    }
}

// coop-natsplit (Jep, 2026-10-28: "if you hit NAT Join you have no way of cancelling that"): a join from the title not yet
// answered (an address, a NAT code or NAT > Steam, punching or on Steam's way) is given up with Circle or Triangle, as the
// entry's back: no more Hellos, Steam shut down (its lobby left), and the title's menu as before the join.
// DC_NETPLAY_MUTATE=join_no_cancel (twin): no way back, as before.
// The join from the title given up (Circle, or a NAT > Steam punch that never got through): back to the title's menu,
// with a note under its line for a while when one is given.
std::string                           g_seat_refused; // coop-refusedpane: why the host refused this seat's window ("": it did not)
COOP_LOCAL(g_seat_refused, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::string                           g_title_note;
COOP_LOCAL(g_title_note, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::chrono::steady_clock::time_point g_title_note_until{};
COOP_LOCAL(g_title_note_until, "this copy's wall-clock timing");
std::deque<PlayedTick>  g_played;                   // the host: the lockstep as played (kHoldBackTicks, all of it while held)
COOP_LOCAL(g_played, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
LinkHeld g_held;
COOP_LOCAL(g_held, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// The lobby's seats on this PC: each one's copy started now, its controller handed over (a window of its own, or a split screen's
// pane: SplitChildEnv). At the game's start (NetplayTick, as it begins hosting) and, mid-game, from the in-game lobby
// (NetplayLobbyHandOffsNow).
std::string g_spawn_join; // coop-sixseats: the address a joining PC's seat copies join (NetplayLocalJoinAddress)
COOP_LOCAL(g_spawn_join, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

const char *NetplayLocalJoinAddress() {
    return g_spawn_join.empty() ? "127.0.0.1" : g_spawn_join.c_str();
}

void SpawnHandOffs() {
    if (!g_handoffs.empty()) {
        for (const HandOff &handoff : g_handoffs) {
            char          why[96];
            // coop-splitscreen: a Split screen seat's copy is a view of this copy's session (its pane, no window)
            if (!handoff.split_session.empty()) {
                SplitChildEnv(handoff.split_session.c_str(), handoff.split_view);
            }
            unsigned long pid = NetplayMutated("local_no_spawn") ? 0
                                                                  : NetplayLocalSpawnHanded(handoff.host_pad, handoff.seat, handoff.pad, handoff.identity, why, sizeof why);
            if (!handoff.split_session.empty()) {
                SplitChildEnv(nullptr, -1);
                std::fprintf(stderr, "netplay: local: seat %d's copy is view %d of split session %s\n", handoff.seat + 1,
                             handoff.split_view, handoff.split_session.c_str());
            }

            if (pid != 0) {
                std::fprintf(stderr, "netplay: local: seat %d's copy started on controller %d (pid %lu)\n", handoff.seat + 1, handoff.pad + 1, pid);
            } else {
                std::fprintf(stderr, "netplay: local: seat %d's copy did not start: %s\n", handoff.seat + 1, NetplayMutated("local_no_spawn") ? "(twin)" : why);
            }
        }
        NetplayLobbyStartedWindow(g_handoffs.front().host_pad);
        g_handoffs.clear();
    }
}

namespace {
// The load profile's pad (DC_COOP_TEST_LOAD_PROFILE): this copy's player's, linked the lockstep's for the tick, else its controller.
unsigned LoadProfilePad() {
    const int player = g_link.up ? g_link.player.n() : 1;
    const int pad = OwnPad(player);
    return g_link.up ? g_link.synced[player - 1].buttons : pad >= 0 ? InputGetPad(pad).buttons : 0u;
}
} // namespace

void NetplayTick() {
    CostScope      cost{g_costs.tick_ms}; // coop-ws5left
    CoopLoadTickBegins(); // coop-dunload: a new tick, no zone load in it yet
    // coop-dunload (a test's: DC_COOP_TEST_LOAD_PROFILE): this copy's control, as the perf log's rule has it
    // (coop-splitcard: none while a split screen's first load holds its card, OwnInput's pad at rest)
    CoopLoadControlTick(SplitFirstLoadCardHeld() ? false
                        : mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? CoopTownRoomModeNow() == 0 : ::GameMode == ED_MODE_WALK)
                        : mode == GAME_MODE_DUNGEON ? gameTask == GAME_TASK_PLAY && BtEventMode == 0
                                                    : false,
                        mode, mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? 1000 + CoopTownRoomModeNow() : (int) ::GameMode) : gameTask, LoadProfilePad(),
                        (int) mode * 100000 + (int) MapNo * 100 + (mode == GAME_MODE_DUNGEON && UserStatus != nullptr ? UserStatus->cur_floor + 1 : 0) +
                            (mode == GAME_MODE_EDIT && EdInteriorFlag != 0 ? 50 : 0)); // (+50 inside a house)
    // coop-loadmark: the press marks at the tick's end, every return: a link's lockstep gives this tick's pad in the tick
    struct PressMarks {
        ~PressMarks() { CoopLoadPressTick(LoadProfilePad()); }
    } press_marks;
    TickPartsScope parts; // coop-small1b
    if (g_log_hold_tick >= 0 && (g_link.tick >= g_log_hold_tick || NowMs() >= g_log_hold_by)) {
        LogHoldEnd();
    }
    ThereWatch(); // coop-zonegroups
    TickPart("the receiver's start");
    CatchReceiverTick(); // coop-joinbudget: the joiner's catch-up receiver on or off
    coop::WriteGuardTick(g_link.tick, g_link.player.n(), g_link.up && !g_catch.active); // coop-review1109 (a test's: DC_QA_WRITE_GUARD)
    TickPart("the hooks");
    // coop-joinbudget (a test's): whether this copy's clock keeps the game's pace, once, under DC_COOP_DEBUG (x-floor-join
    // -Seamless's timings: its copies ran unbounded, 200-480 ticks a second, so a catch-up chased a host no player has).
    if (COOP_LOCAL_FN(log) static bool said = false; !said && CoopDebug()) {
        said = true;
        std::fprintf(stderr, "netplay: test: this copy's clock %s\n", ClockUnbounded() ? "runs unbounded" : "keeps the game's pace");
    }
    TestSceneAtJoin(false); // coop-joinfix (a test hook)
    NetplayHelloLogSha();   // coop-buildid
    coop::ActorMenuSync();     // coop-localmenu: this copy's players' menu opens and closes, as commands
    if (COOP_LOCAL_FN(own) static bool quit_handler = false; !quit_handler) { // coop-quittitle (every copy, before any command can come)
        quit_handler = true;
        NetplaySetCommandHandler(kCmdQuit, [](int player, const NetCommand &command, std::int64_t tick) { // (netplay.hpp's int handler)
            if (const coop::MaybePlayer p = coop::PlayerFromWire(player); p.has()) {
                ApplyQuit(p.get(), command, tick);
            }
        });
    }
    QuitAtTitleTick(); // coop-quittitle: the line once this copy, its session over, stands at the title
    // coop-rehost test hook (DC_NETPLAY_TEST_QUIT_ON=regex[>>regex...], l-rehost): once, on the first tick after this copy's
    // log has said those lines (input_anchors.hpp CoopLogEventAdd), its player's Quit Game is sent as the in-game menu's Yes
    // sends it (coop_fullmenu.hpp FullMenuQuitSent): no menu walk, no tick count.
    if (static const char *quit_on = TestEnv("DC_NETPLAY_TEST_QUIT_ON"); quit_on != nullptr && quit_on[0] != '\0') {
        COOP_LOCAL_FN(test) static int  event = CoopLogEventAdd(quit_on);
        COOP_LOCAL_FN(test) static bool sent = false;

        // (DC_NETPLAY_TEST_QUIT_COPIES=<set>, bit player - 1: these copies alone, where every copy's lines are in one log)
        static const int copies = TestEnvInt("DC_NETPLAY_TEST_QUIT_COPIES", 0);

        if (!sent && mode != GAME_MODE_TITLE && (copies == 0 || (copies & CopyBit(g_link.player)) != 0) && CoopLogEventSeen(event)) {
            sent = true;
            std::fprintf(stderr, "netplay: test: Quit Game on its lines (DC_NETPLAY_TEST_QUIT_ON)\n");
            coop::FullMenuQuitSent();
        }
    }
    // coop-testspeed2 (Jep, 2026-10-30): DC_HEADLESS_PACED=alone (headless tests): the game's own pace while this copy plays
    // without its partner (a catch-up join needs the host in real time), as fast as the pair can once both play in lockstep
    // (the lockstep keeps them together). 15 of a day's 22 hours of game rows were paced from start to end.
    // DC_NETPLAY_MUTATE=paced_always is the twin.
    static const char *pace = std::getenv("DC_HEADLESS_PACED");
    static const bool   pace_alone = pace != nullptr && std::strcmp(pace, "alone") == 0;
    COOP_LOCAL_FN(test) static int          paced_now = -1;

    if (pace_alone) {
        // (coop-dropfreeze: a host holding a silent player plays at the game's pace, as alone: the held copy's time is real time)
        // (onepath H6 part 2: alone is alone in its own lockstep, not unlinked: a host apart relaying its host-less group keeps the link,
        // so it ran unbounded alone, hundreds of ticks a second, and a member it served back replayed in sync but never gained on it: her
        // catch-up gave up as he quit. A copy with no other copy in its lockstep plays at the game's pace, a linked group's as fast as it can)
        const bool alone_here = g_link.up && (CopiesAt(g_link.tick) & ~CopyBit(g_link.player)) == 0;
        // (one who comes in is waited for by nobody till it is heard playing: a copy there first that ran flat out ran on ahead of it, and its buttons
        // counted at the latest tick alone, 474 ticks on, which at the game's pace takes a moment)
        bool arriving = false;

        for (const coop::PlayerNum p : coop::Players()) {
            arriving = arriving || (g_link.player != p && NetplayArriverRests(p));
        }
        // (coop-hostsilent: a player out as apart through a silence is on the game's pace, its merge back on the wall clock (a 3 s wait for a word
        // of its play apart): its group flat out meanwhile ran thousands of ticks on ahead of it, past any row's ticks, as no real game runs)
        const int  unbounded = NetplayPartnerLinked() && !alone_here && !arriving && !HoldsAny() && !ApartSilentOut() && !NetplayMutated("paced_always") ? 1 : 0;

        if (unbounded != paced_now) {
            ClockSetUnbounded(unbounded == 1);
            std::fprintf(stderr, "netplay: test: headless clock %s at tick %lld\n", unbounded ? "unbounded (partner linked)" : "paced (alone)",
                         (long long) g_link.tick);
            paced_now = unbounded;
        }
        // coop-owed1112: the twin's own line, once, when the partner is linked and the clock stays paced (its stop: line, so
        // the twin ends on its mutation instead of running a real-time row to the twin deadline).
        COOP_LOCAL_FN(log) static bool kept_said = false;

        if (!kept_said && unbounded == 0 && NetplayPartnerLinked()) {
            kept_said = true;
            std::fprintf(stderr, "netplay: test: headless clock kept paced with the partner linked (paced_always) at tick %lld\n", (long long) g_link.tick);
        }
    }
    // Test hook (DC_NETPLAY_TEST_ALONE_LOG=1, net-quit): after the link went down, a line each 600 ticks this copy plays
    // on alone, so a test sees it still ticking. coop-quittitle: a value over 1 is the line's interval in ticks (net-quit: 60).
    static const bool alone_log = TestEnv("DC_NETPLAY_TEST_ALONE_LOG") != nullptr;
    static const int  alone_every = TestEnvInt("DC_NETPLAY_TEST_ALONE_LOG", 1) > 1 ? TestEnvInt("DC_NETPLAY_TEST_ALONE_LOG", 1) : 600;
    COOP_LOCAL_FN(log) static std::int64_t alone = 0;

    if (alone_log && g_went_down && !g_link.up && ++alone % alone_every == 0) {
        std::fprintf(stderr, "netplay: test: %lld ticks alone since the link went down\n", (long long) alone);
    }

    // Local's player 2: asks for a button until it has a controller.
    COOP_LOCAL_FN(own) static bool asked = false;

    if (asked && OwnPad(2) >= 0) {
        asked = false;
        g_notice.text.clear(); // claimed: the prompt goes at once
        std::fprintf(stderr, "netplay: local: player 2's prompt cleared\n");
    }
    if (TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1) >= 0 && OwnPad(2) < 0) {
        asked = true;
        COOP_LOCAL_FN(own) static auto next = std::chrono::steady_clock::now();

        if (std::chrono::steady_clock::now() >= next) {
            next = std::chrono::steady_clock::now() + std::chrono::seconds(4);
            SetNotice("Player 2: press any button on your controller");
        }
    }
    // NAT code, hosting at the title: the socket is open but the link is not reading it yet; read it here, so STUN's
    // answer (the code to show) comes in. (A Hello read here is lost; the joiner sends them again.)
    // coop-lobby: so too the host's lobby, whose guests' messages are read here (coop_lobby.hpp).
    if ((g_nat == 1 || coop::lobby::Listening()) && !g_link.started) {
        alignas(8) unsigned char scratch[2048];
        int                      got;

        while ((got = NetSocketReceive(scratch, sizeof scratch)) > 0) {
            std::uint32_t magic = 0;

            if (got >= 8) {
                std::memcpy(&magic, scratch, 4);
                coop::lobby::Receive(magic, scratch, got);
            }
        }
    }
    coop::lobby::NetTick();

    // NAT code, hosting: towards the friend's mapped address until the link is up, so this router lets their Hello in.
    NatSteamTick();
    NatCodeWaitTick();
    if ((g_nat == 1 || g_nat == 3) && !g_nat_friend.empty() && !g_link.up && !NetplayMutated("no_punch")) {
        COOP_LOCAL_FN(own) static auto next = std::chrono::steady_clock::now();
        COOP_LOCAL_FN(log) static bool said = false;
        auto        now = std::chrono::steady_clock::now();

        if (now >= next) {
            const std::size_t colon = g_nat_friend.rfind(':');

            next = now + std::chrono::milliseconds(250);
            NetSocketPunch(g_nat_friend.substr(0, colon).c_str(), std::atoi(g_nat_friend.c_str() + colon + 1));
            if (!said) {
                said = true;
                std::fprintf(stderr, "netplay: nat: punching towards %s\n", g_nat_friend.c_str());
            }
        }
    }
    PunchLogTick();
    PartnerLogTick(); // coop-partnerlog: this copy's log to the other PC

    NetSteamPump();
    SteamPadOverride();
    LogPads();

    if (!g_link.started) {
        // The link starts on the first tick the game is in a town or a dungeon (a jump, or a save
        // loaded), never at the title or its menus.
        if (Settings().netplay == 0) {
            g_link.started = true;
            return;
        }
        if (!g_seat_refused.empty()) { // coop-refusedpane: it joins no more, and hosts nothing
            return;
        }

        // One client: Join picked (with an address) makes this copy player 2; a town or a dungeon first, player 1.
        if (Settings().one_client && g_role == 0) {
            // Test hook (DC_NETPLAY_TEST_JOIN=address): join at once, as Join with that address typed would (a test
            // that must not drive pad 1 with an input script, whose override hides the live keyboard).
            static const char *test_join = TestEnv("DC_NETPLAY_TEST_JOIN");

            if (test_join != nullptr && !g_join_picked && (NetplayTestTurn() == '\0' || NetplayTestTurn() == 'j')) {
                g_join_peer = test_join;
                g_join_picked = true;
                std::fprintf(stderr, "netplay: test: joining at %s without the menu\n", test_join);
            }

            if (g_join_picked) {
                g_role = 2;
                std::fprintf(stderr, "netplay: one client: joining player 1 at %s\n", g_join_peer.c_str());
            } else if (mode == GAME_MODE_DUNGEON || mode == GAME_MODE_EDIT) {
                g_role = 1;
                // Test hook DC_NETPLAY_TEST_NOTICE=text: that notice now (a frame of the notice's drawing).
                if (const char *notice = TestEnv("DC_NETPLAY_TEST_NOTICE")) {
                    SetNotice(notice);
                }
                std::fprintf(stderr, "netplay: one client: hosting as player 1; this PC's address %s\n",
                             NetSocketLocalAddress()[0] != '\0' ? NetSocketLocalAddress() : "unknown");
                // Over Steam too, when steam_api64.dll and Steam are there: a friends-only lobby a friend joins.
                // Over Steam only when Host > Steam picked it (g_host_via 2); otherwise Steam is never touched. Test hook
                // DC_NETPLAY_TEST_HOST=steam: as if Host > Steam was picked (a host that --jumps past the title).
                if (g_host_via == 0 && TestEnvIs("DC_NETPLAY_TEST_HOST", "steam")) {
                    g_host_via = SteamAsNat(3, "the test's Host > Steam") ? 5 : 2; // coop-natonly
                }
                if (!NetplayMutated("no_steam_lobby") && (g_host_via == 2 || g_host_via == 5 || NetplayMutated("steam_always"))) {
                    NetSteamHost(kSteamTag);
                } else {
                    std::fprintf(stderr, "netplay: one client: hosting by IP only (no Steam lobby)\n");
                }

                // The lobby's Multi screen seats: each one's window now, its controller handed over (Jep, 2026-11-01: no
                // second window until the lobby is settled and calls for it).
                SpawnHandOffs();
                // Local without a lobby (a host that --jumps past the title): player 2's copy, joining this one on
                // 127.0.0.1. Never after a lobby: only its start opens a window, for the seats that asked.
                if (g_host_via == 3 && !g_lobby_spawned && !g_lobby_hosts) {
                    char          why[96];
                    unsigned long pid = NetplayMutated("local_no_spawn") ? 0 : NetplayLocalSpawn(g_local_pad, why, sizeof why);

                    if (pid != 0) {
                        std::fprintf(stderr, "netplay: local: player 2's copy started (pid %lu)\n", pid);
                    } else {
                        std::fprintf(stderr, "netplay: local: player 2's copy did not start: %s\n", NetplayMutated("local_no_spawn") ? "(twin)" : why);
                    }
                }
            } else {
                return;
            }
        }

        // Player 2 with the main menu's Join (DC_NETPLAY_JOIN_MENU): the link starts when Join is
        // picked, and nowhere else.
        const bool join_menu = JoinMenu();

        if (join_menu ? !g_join_picked : mode != GAME_MODE_DUNGEON && mode != GAME_MODE_EDIT && !NetplayMutated("link_at_title")) {
            return;
        }

        g_link.started = true;
        g_link.dead = false; // coop-hostdead: a join refused by one host says nothing of the next (its Listen did nothing for good)

        if (!Open()) {
            g_link.dead = true;
            std::snprintf(g_link.status, sizeof g_link.status, "Link failed");
            return;
        }
        // coop-session: player 1 hosts, player 2 joins (from its title's Join, or told the host's address).
        NetSessionTo(g_link.player.host() ? NetSession::Hosting : NetSession::Joining, join_menu ? "Join picked" : "the link opened");

        // Joined from the menu: it listens at once, the menu still up, until the host answers; the host's
        // state then brings this copy to the host's place. Two copies told each other's address wait a
        // minute for each other here, so copies launched together start on the same tick; a host told no
        // address plays on and listens at once.
        if (join_menu) {
            g_link.listening = true;
            g_link.hello_due = std::chrono::steady_clock::now();
            std::snprintf(g_link.status, sizeof g_link.status, "Joining player 1 at %s...", Settings().peer.c_str());
            std::fprintf(stderr, "netplay: joining player 1 from the main menu (mode %d)\n", (int) mode);
        } else if ((NetSocketLearnsPeer() || !Handshake()) && !g_link.dead) {
            g_link.listening = true;
            g_link.hello_due = std::chrono::steady_clock::now();

            if (std::strncmp(g_link.status, "Link refused", 12) != 0) {
                SetWaiting(g_link.status, sizeof g_link.status, g_link.player.n());
            }
        }
    }

    TickPart("the link's set-up");
    JoinCancelTick(); // coop-natsplit
    NatLostTick();    // coop-natonly
    TickPart("CoopWorldsTick");

    // coop-worlds (apart from a catch-up, as the host recorded it). coop-floorsnap: nor while this copy still awaits the host's
    // state: a joiner knows its join is a catch-up only from the first chunk, and took the ticks before it as the merge held,
    // then "did not hold" as the catch-up began and went apart again mid-catch-up (w-floor-pick, 2026-10-24).
    // coop-six wave 4 (4f, item 6): but a star join's replay is of a game that ran linked on the host (its group plays on beside the
    // catch-up, its worlds up): from the host's state set's apply the joiner's worlds are up through it too (its link still awaits
    // the sync till J), as NetplayPartnerLinked keeps player 2 present. Down, a town left "not together" on the joiner alone (its time
    // of day's scene in retail's event mode, 14, where the group's ran in its world slot in the walk: OUT OF SYNC at J's first
    // compares, the town modes 0e against 01). DC_NETPLAY_MUTATE=star_replay_apart (twin): down through it, as for two players.
    const bool star_replay = g_link.up && g_catch.active && g_catch.star_join && g_snap.applied && !NetplayMutated("star_replay_apart");

    CoopWorldsTick(g_link.up && (star_replay || (!g_catch.active && !g_link.awaiting_sync)), g_link.tick);
    CommandsLand(); // coop-cmdqueue
    NetplayTestSwapInCatchup(g_link.tick); // coop-mergeload (a test's: DC_COOP_TEST_P1_SWAP_IN_CATCHUP)

    PreloadStandStill(); // coop-splitcard: a pane's window, its load of the host's checkpoint done: still till linked
    if (!g_link.up && g_link.listening) {
        TickPart("Listen");
        Listen();
    }
    SilentApartTick(); // coop-hostsilent
    StallNoticeTick(); // coop-hostsilent (R5)

    TickPart("HoldBudgetForJoin");
    HoldBudgetForJoin();
    TickPart("apart");

    if (!g_link.up) {
        if (Catchup() && g_link.listening && !g_link.dead) {
            TestExit();
            SoloTick();
        }

        return;
    }

    // (coop-shotthread: the joiner's replay time outside this tick, from the end of the last one)
    if (g_catch.active && !SendsState() && g_solo.on && g_catch.replay_left != std::chrono::steady_clock::time_point{}) {
        g_catch.replay_rest_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_catch.replay_left).count();
    }
    TickPart("the catch-up");
    {
        // (coop-zonegroups: the host taking a group's state: its leader's peer, whichever it is. He answered peer 0's player, and was never in)
        PeerScope from(NetplayHostTakesGroupState() ? PeerOfPlayer(g_link.source) : g_link.cur_peer);

        if (g_catch.active && !(SendsState() ? CatchHostTick() : CatchJoinTick())) {
            return;
        }
    }
    TickPart("the lockstep tick");

    // coop-stable1: the resync's load (see Link::load_hold): no tick until this copy's new mode runs its first frame.
    if (g_link.load_hold) {
        Receive();
        return;
    }

    std::int64_t tick = g_link.tick;

    // R1 step 3: a joiner linked at the start plays no tick 0 before the host's start set (StartSetWait, netplay_wire.cpp).
    if (tick == 0 && !StartSetWait()) {
        return;
    }

    // The host holds a resync back while it is somewhere a resync cannot send both copies (the title,
    // the opening, a loading screen), deciding it early enough that the joiner hears before the tick.
    if (Leads() && g_link.resync_tick >= 0 && tick >= g_link.resync_tick - g_link.delay - 10 && tick < g_link.resync_tick &&
        RestartTarget(mode, MapNo, selectMapNo) < 0 && !NetplayMutated("no_postpone")) {
        std::fprintf(stderr, "netplay: resync postponed at tick %lld: the host is in mode %d, map %d\n", (long long) tick, (int) mode,
                     (int) MapNo);
        g_link.resync_tick = tick + g_link.delay + 60;
        ResyncCause("postponed: the host had no town or dungeon", "NetplayTick");
    }

    if (tick == g_link.resync_tick && !Resync()) {
        return;
    }

    // The state as this tick starts, before either copy's input for it (not on a resync tick, which
    // is taken before both copies leave for the same map).
    // coop-p2absent: test hook (DC_NETPLAY_TICK_TRACE=N): the first N ticks after a resync.
    static const int tick_trace = TestEnvInt("DC_NETPLAY_TICK_TRACE", 0);
    // coop-p1follows: DC_NETPLAY_TICK_TRACE_LINK=N: the first N ticks of every link too (a catch-up merge is no resync).
    static const int link_trace = TestEnvInt("DC_NETPLAY_TICK_TRACE_LINK", 0);

    if ((tick_trace > 0 && g_link.resynced_at >= 0 && tick > g_link.resynced_at && tick <= g_link.resynced_at + tick_trace) ||
        (link_trace > 0 && tick > 0 && tick <= link_trace)) {
        TickTrace(tick, "");
    }

    ApplyRecordedCommands("as a lockstep tick starts"); // coop-stabfix1 (none left by now: a fallback)
    // coop-joinnextproof test hook (DC_NETPLAY_TEST_STALL_BEFORE_NEXT=ms): a joiner's copy, 5 ticks before the first copy set change it
    // will apply, stops ms once: the host plays on past it (up to the held delay) and names the next join, whose change this copy then holds
    // with its own still to come (coop-joinnext's case: a copy a few ticks behind the host as two joins close). (R1 step 2: the change is the
    // host's command on a frame of its already here, a transport read; a test's alone.)
    if (static const int stall = TestEnvInt("DC_NETPLAY_TEST_STALL_BEFORE_NEXT", 0); stall > 0 && !g_link.player.host()) {
        COOP_LOCAL_FN(test) static bool stalled = false;
        const Slot &ahead = PadSlot(coop::PlayerNum{1}, tick + 5);

        if (!stalled && ahead.frame == tick + 5 && ahead.command.kind == kCmdMembers) {
            stalled = true;
            std::fprintf(stderr, "netplay: test: this copy stops %d ms at tick %lld, 5 before the host's change of the copies on tick %lld\n", stall,
                         (long long) tick, (long long) (tick + 5));
            std::this_thread::sleep_for(std::chrono::milliseconds(stall));
        }
    }
    TestTickDump(tick, "lockstep"); // coop-houseexit (tests)

    // coop-replaysums: while a star join records, every tick's sum goes into its recording (a join's window is a few dozen ticks, often
    // with no checksum tick in it: the six-player start's joins at 37 and 51 parted at 60 unnamed)
    // Test hook (DC_NETPLAY_TEST_PARTS_TICKS=<from>-<to>; coop-replaygap): every copy in the lockstep says, at each tick of the range, its sum's
    // stage parts, its copy set and players 3-6's agreed pads, so the first tick a copy parts on can be named (a checksum tick's dump is 60 late).
    if (COOP_LOCAL_FN(test) static long long parts_from = -2, parts_to = -1; parts_from != -1) {
        if (parts_from == -2) {
            parts_from = -1;
            if (const char *range = TestEnv("DC_NETPLAY_TEST_PARTS_TICKS"); range != nullptr) {
                std::sscanf(range, "%lld-%lld", &parts_from, &parts_to);
            }
        }
        if (parts_from >= 0 && tick >= parts_from && tick <= parts_to) {
            const std::uint32_t sum = Checksum();

            TestPartnerTick(tick, "lockstep");
            std::fprintf(stderr, "netplay: test: tick parts %lld (player %d): sum %08x stages %08x %08x %08x; copies %02x (next %02x from %lld) seats %08x bag2 %08x "
                                 "members %08x; pads 3-6 %04x/%d/%d %04x/%d/%d %04x/%d/%d %04x/%d/%d\n",
                         (long long) tick, g_link.player.n(), sum, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], (unsigned) CopiesAt(tick),
                         (unsigned) MembersNext(), (long long) MembersNextFrom(), g_parts.seats, g_parts.p2_bag, g_parts.menus,
                         (unsigned) g_link.synced[2].buttons, (int) g_link.synced[2].left_x, (int) g_link.synced[2].left_y, (unsigned) g_link.synced[3].buttons,
                         (int) g_link.synced[3].left_x, (int) g_link.synced[3].left_y, (unsigned) g_link.synced[4].buttons, (int) g_link.synced[4].left_x,
                         (int) g_link.synced[4].left_y, (unsigned) g_link.synced[5].buttons, (int) g_link.synced[5].left_x, (int) g_link.synced[5].left_y);
            // (coop-p2body: and stage 1's carried parts and every part of stage 2, so the line names the field a copy parts on)
            std::string carried;

            for (int c = 0; c < CarriedCount() && c < 16; c++) {
                char one[48];

                std::snprintf(one, sizeof one, "%s%s %08x", c == 0 ? "" : ", ", CarriedName(c), g_parts.carried[c]);
                carried += one;
            }
            std::fprintf(stderr, "netplay: test: tick parts %lld (player %d): rand %08x task %d; carried: %s\n", (long long) tick, g_link.player.n(), g_parts.rand,
                         g_parts.task, carried.c_str());
            ReplayStageTwoSay(tick, "lockstep");
        }
    }
    if (tick > 0 && tick % kChecksumTicks != 0 && StarJoinRecording()) {
        StarJoinRecordSum(tick, Checksum());
        TestPartnerTick(tick, "host");
    }
    if (tick > 0 && tick % kChecksumTicks == 0 && tick != g_link.resynced_at) {
        std::uint32_t sum = Checksum();
        int           slot = (int) ((tick / kChecksumTicks) % 8);

        StarJoinRecordSum(tick, sum); // coop-replaysums
        // Test hook (DC_NETPLAY_TEST_PARTS_EVERY=1; coop-replayseats): every copy says its sum's parts at every checksum tick, so the copies'
        // lines can be diffed whichever one finds the desync (only the finder dumps its own)
        if (static const bool parts_every = TestEnvOn("DC_NETPLAY_TEST_PARTS_EVERY"); parts_every) {
            std::fprintf(stderr, "netplay: test: parts at tick %lld (player %d): sum %08x stages %08x %08x %08x; seats %08x town modes %08x menus %08x present %08x; "
                                 "town (%a %a %a) partner out (%a %a %a) save %08x bag2 %08x members %08x pond %08x fish %08x\n",
                         (long long) tick, g_link.player.n(), sum, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], g_parts.seats, g_parts.town_modes,
                         g_parts.in_menu, g_parts.present, g_parts.town[0], g_parts.town[1], g_parts.town[2], g_parts.partner_out[0], g_parts.partner_out[1],
                         g_parts.partner_out[2], g_parts.save, g_parts.p2_bag, g_parts.menus, g_parts.pond, g_parts.fish_pools);
        }

        g_link.sums_frame[slot] = tick;
        g_link.sums[slot] = sum;
        g_parts_at[slot] = g_parts;
        g_parts_tick[slot] = tick;
        g_status_at[slot] = g_status;
        g_floor_at[slot] = g_floor_text;
        g_save_at[slot] = g_save_bytes;
        HoldRegAt(slot, tick); // coop-desyncreg
        g_link.last_checksum_frame = tick;
        g_link.last_checksum = sum;
        SumLog(tick, sum); // coop-six (tests)
        // coop-six6 test hook (DC_NETPLAY_TEST_PARTS_ALL=1): every copy's parts at each checksum as it is taken (the out-of-sync line's, which
        // only the copy that finds a difference says), so a star joiner's can be set beside the group's at the same tick
        if (static const bool parts_all = TestEnvOn("DC_NETPLAY_TEST_PARTS_ALL"); parts_all) {
            std::fprintf(stderr, "netplay: test: all parts at tick %lld: sum %08x random %08x player (%a %a %a) partner (%a %a %a) monsters %08x status %08x save %08x "
                                 "stages %08x %08x %08x floor %08x hits %08x shots %08x menus %08x\n",
                         (long long) tick, sum, g_parts.rand, g_parts.player[0], g_parts.player[1], g_parts.player[2], g_parts.partner[0], g_parts.partner[1],
                         g_parts.partner[2], g_parts.monsters, g_parts.status, g_parts.save, g_parts.stages[0], g_parts.stages[1], g_parts.stages[2], g_parts.floor,
                         g_parts.hits, g_parts.shots, g_parts.menus);
        }
    }
    // coop-pilotfix test hook (DC_NETPLAY_TEST_CHECK_JOIN=1, both copies): a worlds merge's lockstep ticks J and J+1 checksummed
    // and sent whatever J is (slots 4 and 5 checks from J's neighbours), so CompareChecksum meets them every run, not only when
    // one falls on a checksum tick (1 in 5 in the town stayer merges): their own states, the catch-up's timing untouched.
    if (static const bool check_join = TestEnvOn("DC_NETPLAY_TEST_CHECK_JOIN"); check_join && g_link.joined_at >= 0 &&
        (tick == g_link.joined_at || tick == g_link.joined_at + 1) && tick % kChecksumTicks != 0) {
        const std::uint32_t sum = Checksum();
        const int           slot = (int) ((tick / kChecksumTicks + 4 + (tick - g_link.joined_at)) % 8);

        g_link.sums_frame[slot] = tick;
        g_link.sums[slot] = sum;
        g_parts_at[slot] = g_parts;
        g_parts_tick[slot] = tick;
        g_status_at[slot] = g_status;
        g_floor_at[slot] = g_floor_text;
        g_save_at[slot] = g_save_bytes;
        HoldRegAt(slot, tick); // coop-desyncreg
        g_link.last_checksum_frame = tick;
        g_link.last_checksum = sum;
        std::fprintf(stderr, "netplay: test: the lockstep's tick %lld checksummed (J+%lld, %08x)\n", (long long) tick, (long long) (tick - g_link.joined_at), sum);
    }

    NetplayTestTick(tick);
    SaveLoadHooks(tick);

    AdaptDelay();

    // The input read now is for frame tick + delay. Each frame gets one input, from the copy that owns
    // it, so the delay can change on one copy alone: when it grows, the frames it passes over keep the
    // last input; when it shrinks, nothing is read until the frames already given are passed.
    std::int64_t frame = tick + g_link.delay;

    if (frame > g_link.newest && !HeldSkipsInput(frame)) { // (coop-dropfreeze: a held copy reads none till the host's release)
        // (coop-bots: a bot's copy plays its bot past any input script: the script brought it to the link, its pads are the bot's)
        const bool    scripted = ScriptReads() && !coop::BotPlays();
        InputPadState input = scripted ? ScriptInputFor(frame, tick) : OwnInput(g_link.player.n());

        // coop-hookpads: a test's ready answer as this player's own press, in the frame the lockstep takes (once: OwnInput's other readers
        // took it for nothing and the press was lost, or gave it twice)
        input.buttons |= CoopWorldsTestAnswerPress(g_link.player.n());

        // coop-inputdelay2: a press begun on the tick a shrink skipped (no frame to give it) comes now, one frame at least, so a
        // tap that short is not lost. DC_COOP_MUTATE=shrink_drops_press (the twin): lost, as before.
        input.buttons |= g_link.carry;
        g_link.carry = 0;
        CoopWorldsAlongPadMade(g_link.player, input.buttons); // (coop-sixback: a go-along answer in flight)
        // coop-wave3: the steer row, read once for every frame this read fills (the camera as this copy's player sees it now)
        const std::int32_t steer = OwnSteer(g_link.player == coop::PlayerFromWire(g_game_pad_player) ? 0 : 1);

        input.connected = true;
        input.steer = steer;
        // coop-wave3 test hook (DC_COOP_TEST_CAMERA_TURN=1): the tick this copy's right stick first leaves the centre, as read
        static const bool turn_trace = TestEnvOn("DC_COOP_TEST_CAMERA_TURN");
        COOP_LOCAL_FN(log) static bool       turn_said = false;

        if (turn_trace && !turn_said && input.right_x != kInputAxisCentre) {
            turn_said = true;
            std::fprintf(stderr, "coop-wave3: test: player %d's right stick read at link tick %lld (for tick %lld, input delay %d)\n",
                         g_link.player.n(), (long long) tick, (long long) frame, (int) g_link.delay);
        }

        if (Latency() && (input.buttons & ~g_link.last_input.buttons) != 0) {
            g_link.presses[frame % 16] = Link::Press{tick, frame, std::chrono::steady_clock::now()};
        }

        for (std::int64_t at = g_link.newest + 1; at <= frame; at++) {
            Slot &slot = g_link.local[at % kRing];

            slot.frame = at;
            slot.pad = at == frame ? input : scripted ? ScriptInputFor(at, tick) : g_link.last_input;
            slot.pad.steer = steer; // coop-wave3
            // coop-localmenu: one a frame, in the order queued (coop-joinresend: none on a frame that does not count yet, a joiner's at rest)
            slot.command = at >= g_link.live_from[g_link.player.get().slot()] ? TakeQueuedCommand(at) : NetCommand{};
            StarJoinTestCommandAt(at, slot.command); // (tests: DC_NETPLAY_TEST_STAR_J_COMMAND)
            if (slot.command.kind != kCmdNone && g_test_command_placed_tick < 0 && NetplayStateFileChecked()) {
                g_test_command_placed_tick = tick; // (coop-dropfreeze2: DC_NETPLAY_TEST_FREEZE=command's tick)
            }
            ScriptPressTrace(slot.pad, at, tick);
            SeatsFill(at); // coop-six wave 2b (tests)
        }

        if (scripted) {
            InputScriptApply(g_script_frame); // (the pad as the pump left it, for the rest of the frame)
        }

        g_link.newest = frame;
        g_link.last_input = input;

        // Once a second while linked: how many ticks this copy's own pad held a button or a stick off centre,
        // and where the partner stands, so a log shows whether this PC's controller (or keyboard) plays.
        COOP_LOCAL_FN(log) static int held = 0, ticks = 0;
        COOP_LOCAL_FN(log) static std::uint16_t last_held = 0;
        bool       stick = std::abs((int) input.left_x - 128) > 40 || std::abs((int) input.left_y - 128) > 40;

        if (input.buttons != 0 || stick) {
            held++;
            last_held = input.buttons;
        }

        if (++ticks >= 60) {
            float town[4] = {};
            int   member = -1;
            bool  in_town = mode == GAME_MODE_EDIT && coop::TownPartnerShown(town, &member);

            std::fprintf(stderr, "netplay: input: player %d's own pad held %d/60 ticks (buttons %04x); partner %d at (%.1f, %.1f)\n",
                         g_link.player.n(), held, last_held, in_town ? member : g_parts.partner_chara, in_town ? town[0] : g_parts.partner[0],
                         in_town ? town[2] : g_parts.partner[2]);
            // coop-localfix (DC_COOP_DEBUG): on a floor, whether the game draws its player (Toan on P2's screen after a join).
            if (mode == GAME_MODE_DUNGEON && CoopDebug()) {
                std::fprintf(stderr, "netplay: floor player draw: visible %d, event draw %d, chara %d\n", (int) BtActStatus.player_visible,
                             (int) EdEventInfo.player_draw, UserStatus != nullptr ? (int) UserStatus->cur_chara : -1);
            }
            held = ticks = 0;
        }
    } else if (frame <= g_link.newest && !ScriptReads() && !HeldSkipsInput(frame) && !coop::Mutated("shrink_drops_press")) {
        // coop-inputdelay2: a shrink's tick: no frame to give, but the pad is read, and what it first presses is kept for the next
        const InputPadState skipped = OwnInput(g_link.player.n());

        g_link.carry |= (std::uint16_t) (skipped.buttons & ~g_link.last_input.buttons);
        if (g_link.carry != 0) {
            std::fprintf(stderr, "netplay: test: a shrink's tick %lld read %04x newly pressed: kept for the next frame\n", (long long) tick,
                         (unsigned) g_link.carry);
        }
    }

    // coop-apartsync test hook DC_NETPLAY_TEST_BLACKOUT=T:MS: at link tick T the network cuts out for MS (both copies set it,
    // as a router dropping out does): longer than the wait's timeout, the link goes down with both copies playing on.
    static const char *const blackout = TestEnv("DC_NETPLAY_TEST_BLACKOUT");
    COOP_LOCAL_FN(test) static bool              blackout_done = false;
    long long                blackout_at = -1;
    int                      blackout_ms = 0;

    // coop-partnerlog: DC_NETPLAY_TEST_BLACKOUT=file:<go file>:MS: the cut once the test writes the go file (it does when both
    // copies' logs show the lockstep), not at a link tick each copy reaches on its own clock.
    if (blackout != nullptr && !blackout_done && std::strncmp(blackout, "file:", 5) == 0) {
        static const std::string go_file = [] {
            const std::string spec(blackout + 5);
            return spec.substr(0, spec.rfind(':'));
        }();
        std::error_code missing;

        if (std::filesystem::exists(go_file, missing)) {
            blackout_done = true;
            std::fprintf(stderr, "netplay: test: the network cuts out at link tick %lld (go file)\n", (long long) tick);
            NetSocketBlackout(std::atoi(std::strrchr(blackout, ':') + 1));
        }
    } else if (blackout != nullptr && !blackout_done && std::strncmp(blackout, "synced:", 7) == 0) {
        // coop-fx51c (Jep, 2026-11-04: no fixed tick waits): DC_NETPLAY_TEST_BLACKOUT=synced:MS: the cut on the tick the link's
        // first checksum after a state file's load is taken (NetplayStateFileChecked: a row's fixture, alike on both copies).
        if (NetplayStateFileChecked()) {
            blackout_done = true;
            std::fprintf(stderr, "netplay: test: the network cuts out at link tick %lld (the fixture's first compare)\n", (long long) tick);
            NetSocketBlackout(std::atoi(blackout + 7));
        }
    } else if (blackout != nullptr && !blackout_done && std::sscanf(blackout, "%lld:%d", &blackout_at, &blackout_ms) == 2 && tick >= blackout_at) {
        blackout_done = true;
        std::fprintf(stderr, "netplay: test: the network cuts out at link tick %lld\n", (long long) tick);
        NetSocketBlackout(blackout_ms);
    }
    // coop-silencehold test hook DC_NETPLAY_TEST_PAUSES=T:MS:EVERY:N: from link tick T this copy's network pauses MS (both ways), N times, EVERY ticks
    // apart: a link that pauses (a Wi-Fi scan), which its silence time learns.
    static const char *const pauses = TestEnv("DC_NETPLAY_TEST_PAUSES");
    COOP_LOCAL_FN(test) static int pauses_done = 0;
    long long                      pause_at = -1;
    int                            pause_ms = 0, pause_every = 0, pause_n = 0;

    if (pauses != nullptr && std::sscanf(pauses, "%lld:%d:%d:%d", &pause_at, &pause_ms, &pause_every, &pause_n) == 4 && pauses_done < pause_n &&
        tick >= pause_at + (long long) pauses_done * pause_every) {
        pauses_done++;
        std::fprintf(stderr, "netplay: test: the network pauses %d ms at link tick %lld (%d of %d)\n", pause_ms, (long long) tick, pauses_done, pause_n);
        NetSocketBlackout(pause_ms);
    }

    FreezeTest(tick);
    CopiesCommit(tick); // coop-six wave 3 (T5): a set of copies due from this tick on

    {
        CostScope sent{g_costs.send_ms}; // coop-ws5left
        CatchSend(); // the last blob, until the joiner holds it
        Send();
        // coop-joinpads (12-03): a joiner plays the group's pads from its J on, some as old as the input delay and older than a packet's newest
        // kResend on a slow link: they went only once someone waited, so it stood 1.2 s at J and the group then stood for it. While its own pads
        // don't count yet the older ones go too, a packet a tick. DC_NETPLAY_MUTATE=join_pads_newest (twin): the newest alone, as before.
        for (const coop::PlayerNum p : coop::Players()) {
            if (g_link.player != p && (MembersNowAndNext() & CopyBit(p)) != 0 && g_link.live_from[p.slot()] > tick && !NetplayMutated("join_pads_newest")) {
                const std::int64_t back = 1 + tick % (g_link.delay / kResend + 2);

                Send(std::max<std::int64_t>(0, g_link.newest - back * kResend));
                // (coop-neverwait: one that starts seconds late needs them all, a lost one too: a second packet a tick goes through them from its J on)
                if (const std::int64_t since = tick - (g_link.live_from[p.slot()] - JoinRoom()); since > 60) {
                    Send(std::max<std::int64_t>(0, g_link.newest - (1 + tick % ((since + g_link.delay) / kResend + 1)) * kResend));
                }
                break;
            }
        }
    }

    InputPadState theirs = Neutral();
    InputPadState ours = Neutral();
    NetCommand    their_command;
    NetCommand    our_command;

    // coop-dropfreeze: the host's holds go on (each held player's check-in, record, rest relayed, release); a held copy plays the
    // host's hold instead of the wait: hold_play 2 (or 3, heard in this tick's wait).
    int hold_play = 0;

    if (tick >= g_link.first_delay) {
        bool down = false;

        if (!HoldsTick(tick)) {
            return;
        }
        if (HeldTick(tick, down)) {
            hold_play = 2;
        } else if (down) {
            return;
        }
    }

    const auto wait_start = std::chrono::steady_clock::now();
    g_wait_began = wait_start; // (coop-dropfreeze2: StarWaitStep's Busy bound)
    LinkCheck  wait_check; // coop-falsedrop: this wait's check-in on the other's silence

    if (tick >= g_link.first_delay && hold_play == 0) {
        auto start = wait_start;
        auto resent = start;
        auto pumped = start;
        LinkWaitScope waiting; // (coop-talkhold: while it waits here its Busy says so, kBusyWaitingLink)
        int  limit = tick == g_link.first_delay ? FirstWaitMs() : kWaitMs;
        LinkCheck &check = wait_check;
        LinkCheck star_checks[kNetSocketPeers]; // coop-six wave 3 (T9): each star joiner's
        bool      first_pass = true;              // coop-inputdelay2: a pad read after the first pass stalled this tick
        // v03pt2 G9e: this copy's own pauses in this wait (a look at the socket more than 20 ms after the last: its thread not run, a loaded
        // PC), for the talking hold's line, so a reader tells its own stall from the other's silence.
        auto      looked = start;
        long long own_paused_ms = 0;

        for (;;) {
            g_slack.waiting = !first_pass;
            first_pass = false;
            if (const auto at = std::chrono::steady_clock::now(); at - looked > std::chrono::milliseconds(20)) {
                own_paused_ms += std::chrono::duration_cast<std::chrono::milliseconds>(at - looked).count();
                looked = at;
            } else {
                looked = at;
            }
            Receive();
            g_slack.waiting = false;

            HoldsServe(); // coop-stall015: a held copy gets the record it lacks while this copy waits (its release tick's pads)
            if (NetplayHeldReplaying() || g_held.cannot) { // coop-dropfreeze: the host held this copy while it waited
                hold_play = 3;
                break;
            }
            const bool ask = HoldWordDue(tick); // coop-holdwake: a copy that stood hears first whether it was held

            if (!ask && PadsHave(tick) && SeatsHave(tick)) { // coop-six wave 2b: and the test seats'; wave 3: every copy's (the star's)
                if (TestStallOnPress(tick)) {
                    Receive(); // (what the other copies said while this one stalled)
                }
                break;
            }
            // (coop-stayer36c: a wait past half a second says whose pad of the tick is missing here, once a tick, with that ring's newest frame)
            if (COOP_LOCAL_FN(log) static std::int64_t said_missing = -1; said_missing != tick && std::chrono::steady_clock::now() - wait_start > std::chrono::milliseconds(500)) {
                said_missing = tick;
                const std::uint8_t copies = CopiesAt(tick);

                for (const coop::PlayerNum p : coop::Players()) {
                    if (g_link.player != p && (copies & CopyBit(p)) != 0 && tick >= g_link.live_from[p.slot()] && PadSlot(p, tick).frame != tick && !HostHolds(p, tick)) {
                        std::int64_t newest = -1;

                        for (int i = 0; i < kRing; i++) {
                            newest = std::max(newest, PadSlot(p, (std::int64_t) i).frame);
                        }
                        std::fprintf(stderr, "netplay: the wait for tick %lld: player %d's pad not here after 500 ms (its ring's newest frame %lld, its own from %lld)\n",
                                     (long long) tick, p.n(), (long long) newest, (long long) g_link.live_from[p.slot()]);
                    }
                }
            }
            if (StarWaitStep(tick, star_checks)) { // coop-six wave 3 (T9): a star joiner gone: the set changed
                if (!g_link.up) {
                    return; // (star_drop_ends_link, the twin: the link closed)
                }
                continue;
            }
            if (COOP_LOCAL_FN(log) static std::int64_t said = -1; PadsHave(tick) && said != tick &&
                std::chrono::steady_clock::now() - start > std::chrono::seconds(1)) {
                said = tick;
                std::fprintf(stderr, "seats: tick %lld waits on a test seat's pad over a second\n", (long long) tick);
            }

            // The joiner, waiting for a host that sends a catch-up instead of its ticks.
            if (g_catch.active) {
                return;
            }

            // The other copy quit and said so: no need to wait out the timeout (a split on a tick still ahead: its
            // last inputs may yet come, PlaysOnToSplit).
            if (LinkPeer().peer_left && !PlaysOnToSplit() && !StarHostWaits()) { // (coop-six wave 3: a star's joiners: StarWaitStep)
                char why[48];

                // coop-giveupword (l-local-play-houseout-giveup-p2): the taker's catch-up starts on the sender's first piece
                // (CatchReceiveChunk), so a sender that gave up before any piece finds this copy here, not in CatchLost: its
                // word is still a give-up. DC_NETPLAY_MUTATE=gave_up_as_left (twin): read as a plain leave, as before.
                if (LinkPeer().peer_gave_up && !NetplayMutated("gave_up_as_left")) {
                    Close("the other copy gave up the catch-up");
                    return;
                }
                // sixlint: the link's other end (a link joins two copies)
                std::snprintf(why, sizeof why, LinkPeer().peer_left_done ? "player %d left at the end of its run" : "player %d left", LinkPeerPlayer().n());
                Close(why);
                return;
            }

            auto now = std::chrono::steady_clock::now();
            auto ms = [&](auto since) { return std::chrono::duration_cast<std::chrono::milliseconds>(now - since).count(); };
            auto heard_ms = [&](auto since) { return HeardQuietMs(since, now); }; // coop-r3-holdrace: as far as this copy listened

            // coop-falsedrop: a link the other copy has spoken in is never given up on silence alone (Jep's rule, 2026-11-17): a
            // check-in first (LinkedCheckIn), any word of its link ending it. One it never spoke in (coop-linkrace's lone link)
            // and a wait past kLoadWaitMs in all (its keepalive's Busy all along, its ticks never) give up as before.
            // DC_NETPLAY_MUTATE=linked_drop_on_silence (twin): gone once nothing but a Busy came for limit, as before.
            const bool old_rule = !LinkPeer().link_heard || NetplayMutated("linked_drop_on_silence");
            const auto word = std::max({start, LinkPeer().peer_busy_at, old_rule ? start : LinkPeer().word_at});
            const int  after = tick == g_link.first_delay ? limit : kCheckInAfterMs;
            const bool too_long = ms(start) > std::max(limit, kLoadWaitMs);
            const bool gone = old_rule ? ms(word) > limit || too_long : LinkedCheckIn(check, tick, heard_ms(word), after) || (too_long && ms(word) <= after);

            // Gone once nothing came for limit, a Busy (the other copy loading) counting as word from it, up
            // to kLoadWaitMs in all. (coop-six wave 3: in a star, each joiner by itself: StarWaitStep)
            if (gone && !StarHostWaits()) { // (coop-starfirstlink: a star's joiner too, its host gone)
                // coop-linkrace (natsplitflake's open bug 2): nothing of the other copy's came under its session all this
                // link: it never linked with this one (it was not ready, or it linked a moment after this copy gave up).
                // Its session is no last link's then, so its Hellos and its own link, which still carry it, start the next
                // one. Kept, the other copy's link a moment after this one gave up went unanswered, it gave up in turn, and
                // the pair linked out of phase for good. DC_NETPLAY_MUTATE=keep_lone_session (twin): kept, as before.
                const bool lone = !LinkPeer().link_heard;
                const std::uint32_t was = LinkPeer().peer_hello.session;

                // (Once per session of its: a second lone link under the same one keeps it, so a copy that hears that
                // session's Hellos but never links, whatever holds it, costs this one wait more at most.)
                COOP_LOCAL_FN(own) static std::uint32_t forgot = 0;

                std::fprintf(stderr, "netplay: the wait for player %d's tick %lld gave up after %lld ms (its last Busy %lld ms ago, %lld datagrams heard)\n",
                             // sixlint: the link's other end (a link joins two copies)
                             LinkPeerPlayer().n(), (long long) tick, (long long) ms(start),
                             LinkPeer().peer_busy_at == std::chrono::steady_clock::time_point{} ? -1LL : (long long) ms(LinkPeer().peer_busy_at),
                             (long long) LinkPeer().heard_datagrams);
                Close("the other copy stopped answering");
                if (lone && was != forgot && !NetplayMutated("keep_lone_session")) {
                    forgot = was;
                    LinkPeer().last_peer_session = 0;
                    std::fprintf(stderr, "netplay: nothing of player %d's came under its session %08x in that link: a link of this copy's alone; "
                                         // sixlint: the link's other end (a link joins two copies)
                                         "its session may start the next\n", LinkPeerPlayer().n(), (unsigned) was);
                }
                return;
            }

            // coop-hostsilent (netfail R1, same rules: a joiner plays on past a silent host as the host does past a silent joiner): quiet for
            // kHoldAfterMs, this joiner's copy goes apart in place and plays on, listening on for the host (SilentApartBegin); heard again,
            // the merge brings them together, and the host's hold of it ends as apart (HoldsTick). Before, it stood up to the UDP drop.
            if (!old_rule && heard_ms(word) > SilenceHoldMs() && SilentApartAllowed(tick)) { // (coop-silencehold: the link's own silence time)
                SilentApartBegin(tick, heard_ms(word));
                return;
            }
            // coop-dropfreeze: quiet for kHoldAfterMs, this host plays on, the other player held (the check-in goes on beside its
            // play; a star's joiners: StarWaitStep). Its pad of this tick is then the hold's: the wait ends on the next pass.
            if (!old_rule && !StarCopies() && HoldAllowed(LinkPeer().player.get(), tick) && heard_ms(word) > SilenceHoldMs()) {
                HoldBegin(LinkPeer().player.get(), tick, heard_ms(word), check);
                check = LinkCheck{};
                continue;
            }
            // coop-talkhold (wave 4's 3+3 rejoin under load: player 3 resent its old pads and said Busy from its own lockstep wait for
            // the host's next tick, its pad for the host's tick 354 never came, and the host stood 49 s): a copy heard but whose pad for
            // this tick has not come within kHoldAfterMs, and which is not loading, is held the same way; its replay of the hold brings
            // it the host's pads it lacked. DC_NETPLAY_MUTATE=talking_wait (twin): held on silence alone, as before.
            if (!old_rule && !StarCopies() && heard_ms(start) > kHoldAfterMs && !PeerLoading() && !NetplayMutated("talking_wait") &&
                HoldAllowed(LinkPeer().player.get(), tick)) {
                HoldBegin(LinkPeer().player.get(), tick, heard_ms(word), check, -1, heard_ms(start), own_paused_ms);
                check = LinkCheck{};
                continue;
            }
            // coop-dropfreeze2: a copy saying Busy all through a wait past the longest real load (kBusyHoldMs) is held the same way.
            if (!old_rule && !StarCopies() && heard_ms(start) > BusyHoldMs() && !NetplayMutated("busy_wait_long") && HoldAllowed(LinkPeer().player.get(), tick)) {
                HoldBegin(LinkPeer().player.get(), tick, heard_ms(word), check, heard_ms(start));
                check = LinkCheck{};
                continue;
            }

            // A long wait keeps the window answering, and closing it ends the wait.
            if (ms(start) > 250 && ms(pumped) > 100) {
                SDL_PumpEvents();
                pumped = now;
                // coop-netfail (DC_TICK_STATS_WALL=1, a measure): a stalled wait says so each second, on the steady clock
                COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point walled{};
                if (now - walled > std::chrono::seconds(1) && TestEnvOn("DC_TICK_STATS_WALL")) {
                    walled = now;
                    std::fprintf(stderr, "tick-stats: wall %lld ms waiting at link tick %lld for %lld ms\n",
                                 (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count(), (long long) tick, (long long) ms(start));
                }

                // (coop-splitscreen: the split window closed while the link stalls: view 0's own window is hidden)
                if (SDL_HasEvent(SDL_EVENT_QUIT) || SplitQuitAsked()) {
                    SayLeaving(); // coop-fx51b: a quit while waiting for the other's pads tells it too (it waited out its 5 s)
                    Close("this copy is closing");
                    return;
                }
            }
            if (QaStopInWait()) {
                SayLeaving(); // coop-fx51b (p-p2-absent-town on a fixture: her stop came in this wait, unsaid)
                Close("this copy is stopping (the test's stop file)");
                return;
            }

            // coop-joinresend: standing at a joiner's latest first own tick (StarJoinWaitServe brings it in): one that never
            // started, or is far behind still, is given up there, this copy playing on apart (coop-neverwait: it stood 10 s first; the twin lone_waits_late).
            // With player 1 there his copy holds it (StarWaitStep), and the group stays.
            bool joining = false, over = ms(start) > 10000;

            for (const coop::PlayerNum p : coop::Players()) {
                joining = joining || (g_link.player != p && (CopiesAt(tick) & CopyBit(p)) != 0 && tick > 0 && tick == g_link.live_from[p.slot()] &&
                                      PadSlot(p, tick).frame != tick && !HostHolds(p, tick));
                over = over || (joining && ms(start) > kJoinerHoldMs && (p == coop::kHost || (CopiesAt(tick) & CopyBit(coop::kHost)) == 0) &&
                                 JoinRoomOver(p) && JoinNotLevel(p, tick) && !NetplayMutated("lone_waits_late"));
            }
            if (joining && !g_link.player.host() && over && !NetplayMutated("star_join_second")) {
                Close("a player's join never finished");
                return;
            }

            if (now - resent > std::chrono::milliseconds(20) && !(NetplayMutated("no_resend") && g_link.tick >= 600)) {
                CatchSend();
                StarJoinWaitServe(tick);
                // (and the pads another copy may lack, older than a packet's: an outage longer than kResend frames. coop-oldpads (Jep 12-03, 10% loss): any
                // wait's, not a joiner's first own tick's alone: at a long input delay the copy that waits is up to two delays past the frame the other
                // one lacks, so its newest kResend never had it and both stood for good. DC_NETPLAY_MUTATE=old_pads_joiner_only (twin): as before.)
                if (ms(start) > 100 && (joining ? !NetplayMutated("star_join_second") : !NetplayMutated("old_pads_joiner_only"))) {
                    COOP_LOCAL_FN(test) static int back = 0;
                    const int  packets = joining ? kOldPadPackets : std::clamp(2 * g_link.delay / kResend + 1, 1, kOldPadPackets);

                    back = back % packets + 1;
                    Send(std::max<std::int64_t>(0, g_link.newest - (std::int64_t) back * kResend));
                }
                Send();
                LinkPeer().resends++;
                resent = now;
            }

            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }

        if (hold_play == 3) {
            bool down = false;

            if (!HeldTick(tick, down)) {
                if (!down) {
                    Close("this copy's hold ended before it played any of it");
                }
                return;
            }
        }
    }
    if (tick >= g_link.first_delay && hold_play == 0) {
        const auto start = wait_start;
        LinkCheck &check = wait_check;
        double waited = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (check.probes > 0 || check.rounds > 0) { // coop-falsedrop
            // sixlint: the link's other end (a link joins two copies)
            std::fprintf(stderr, "netplay: player %d answered the check-in (its tick %lld came) after %d probes, %.0f ms: still here\n", LinkPeerPlayer().n(),
                         (long long) tick, check.rounds * kCheckProbes + check.probes, waited);
        }

        g_costs.wait_ms += waited; // coop-ws5left
        if (g_close_watch.left > 0) { // coop-reds2
            g_close_watch.longest = std::max(g_close_watch.longest, waited);
            g_close_watch.total += waited;
            if (--g_close_watch.left == 0) {
                std::fprintf(stderr, "catchup: this copy's waits on the other's pads in the 120 ticks after its close (%s): longest %.0f ms, %.0f ms in all\n",
                             g_close_watch.fallback ? "the fallback's" : "the usual close", g_close_watch.longest, g_close_watch.total);
            }
        }
        if (waited > 2.0) {
            g_link.stalls++;
            g_link.stall_ms += waited;
            g_link.stall_max_ms = std::max(g_link.stall_max_ms, waited);
        }

        theirs = LinkPeer().remote[tick % kRing].pad;
        ours = g_link.local[tick % kRing].pad;
        their_command = LinkPeer().remote[tick % kRing].command;
        our_command = g_link.local[tick % kRing].command;

        if (Link::Press &press = g_link.presses[tick % 16]; Latency() && press.frame == tick) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - press.at).count();

            std::fprintf(stderr, "netplay-latency: press read at tick %lld for tick %lld, applied at tick %lld: %lld ticks, %.1f ms\n",
                         (long long) press.read_tick, (long long) press.frame, (long long) tick, (long long) (tick - press.read_tick), ms);
            press.frame = -1;
        }
    } else if (tick < g_link.first_delay) {
        Receive();
    }

    // coop-six wave 3 (T5): every copy's agreed pad and command (two players: this copy's and the one peer's, as before; a star's
    // other joiners from their relayed rings). A copy not in the set is at rest. Before the first delay, every other's at rest.
    const std::uint8_t copies = CopiesAt(tick);
    NetCommand         commands[coop::kMaxPlayers];

    // (theirs and their_command: the one peer's, as PadSlot gives it for that player; a copy that left was put at rest, CopiesSet)
    const bool waited = tick >= g_link.first_delay;

    if (waited) {
        g_link.stayer = coop::MaybePlayer{};
    }

    (void) theirs;
    (void) their_command;
    // coop-dropfreeze: a held copy plays the host's record of the tick (every copy's pad, its own at rest from the hold's from)
    const PlayedTick *held_played = hold_play != 0 ? HeldPlayed(tick) : nullptr;

    for (const coop::PlayerNum p : coop::Players()) {
        commands[p.slot()] = NetCommand{};
        // (coop-six wave 4, 4f: a player that joined a running group is at rest by agreement until its first own tick, on every copy)
        const bool live = tick >= g_link.live_from[p.slot()];

        // (coop-dropfreeze: a held copy plays the host's record of the tick: the pads the host played, its live gating already in them)
        if (held_played != nullptr && (copies & CopyBit(p)) != 0) {
            const bool in = (held_played->mask & CopyBit(p)) != 0;

            g_link.synced[p.slot()] = in ? HoldPadOf(held_played->pads[p.slot()]) : Neutral();
            commands[p.slot()] = in ? held_played->pads[p.slot()].command : NetCommand{};
        } else if (!waited && p == g_link.stayer && (copies & CopyBit(p)) != 0) {
            g_link.synced[p.slot()] = g_link.stayer_pad; // coop-mergepads: it was there first: its pad goes on (EnterLockstep)
        } else if (p == g_link.player) {
            g_link.synced[p.slot()] = live ? ours : Neutral();
            commands[p.slot()] = live ? our_command : NetCommand{};
        } else if ((copies & CopyBit(p)) != 0 && g_link.leaver_rest[p.slot()] > 0 && tick == g_link.leaver_rest[p.slot()]) {
            g_link.synced[p.slot()] = Neutral(); // (coop-gatedesync: a split's leaver, on its last tick in the set: at rest, no command, on every copy)
        } else if ((copies & CopyBit(p)) != 0 && waited && HostHolds(p, tick)) {
            g_link.synced[p.slot()] = Neutral(); // (coop-dropfreeze: held: at rest, no command, on every copy)
        } else if ((copies & CopyBit(p)) != 0) {
            g_link.synced[p.slot()] = waited && live ? PadSlot(p, tick).pad : Neutral();
            commands[p.slot()] = waited && live ? PadSlot(p, tick).command : NetCommand{};
        } else if ((MembersNow() & CopyBit(p)) != 0) {
            g_link.synced[p.slot()] = Neutral(); // (coop-six wave 3, T9: out of the set from this tick: at rest, on every copy)
        }
    }
    SeatsTake(tick); // coop-six wave 2b (tests)
    // coop-join120b (tests): the test's presses (DC_COOP_MENUPRESS: its presses, and player 1's script Cross taken off) are the agreed
    // pads' own, so they go in before the recordings: a star joiner's replay routes the recorded pads with no presses of its own (its
    // clock does not count through a catch-up), and the host's game had played them. Recorded before them, a joiner's replay got the
    // script's Cross taps the host's game never saw: test_seed6 906, player 6 joined at 74 on a host clock from 45, its replay of 45..73
    // pressed player 1's Cross, and its copy alone parted at 120 (player 1's parked slot, player 2's body). DC_NETPLAY_MUTATE=
    // press_after_record (twin): after the recordings, in Route, as before.
    const bool presses_first = !NetplayMutated("press_after_record");

    if (presses_first) {
        TestMenuPresses();
    }
    StarJoinRecord(tick); // coop-six wave 4 (4f): a star join's recording of the group's pads, as a replay routes them (before Route, as SoloTick's)
    if (waited) {
        HoldRecordPlayed(tick, copies, commands); // coop-dropfreeze: the host keeps the lockstep as played (the pads after live gating)
    }
    Route(presses_first);
    coop::CameraScrambleTick(tick); // coop-wave3 test hook
    // coop-localmenu: the tick's commands, player 1's first, on every copy alike.
    for (const coop::PlayerNum p : coop::Players()) {
        if ((copies & CopyBit(p)) != 0) {
            ApplyCommand(p, commands[p.slot()], tick);
            StarJoinRecordCommand(p, commands[p.slot()], tick); // coop-six wave 4 (4f): and into a star join's recording
        }
    }
    NetplayOwnOptionsTick(tick); // coop-settings
    NetplayProfileNameTick(tick); // coop-six5 U6: every copy names every player
    coop::SeatMembersTick();      // coop-six5: a seat's test member on its tick, every copy alike (never in a body step)
    Diagnose();
    Trace(g_link.synced[0], g_link.synced[1], tick % kChecksumTicks == 0 ? g_link.last_checksum : 0);
    g_link.tick++;
    g_last_tick_ms = NowMs();
    // coop-replayseats: the set the game's step of this tick reads (CopiesAt(g_link.tick), the tick just counted on), into a star join's
    // recording on this netplay tick (the joiner takes it at its replay of the same tick, before its step)
    StarJoinRecordCopies(g_link.tick);
    HostLeftSend();
    // coop-friendjoin (OUT OF SYNC where J is a checksum tick): player 1 apart with his link up to relay a group gets company at this tick (J):
    // the step that comes now reads that set, so his worlds are together from it, as the joiner's replay plays it. They came together a frame
    // later, so the joiner's body stood there a step later on his copy. DC_NETPLAY_MUTATE=host_company_late (twin): a frame later, as before.
    if (g_link.up && g_link.player.host() && g_link.hostless != 0 && !g_catch.active && !g_link.awaiting_sync &&
        CopiesAt(g_link.tick - 1) == CopyBit(coop::kHost) && !NetplayHostRelaysOnly() && !NetplayMutated("host_company_late")) {
        CoopWorldsHostCompany(g_link.tick);
    }
    StarJoinServe(); // coop-six wave 4 (4f): and its serving, beside the lockstep
}

// coop-worlds: a notice at the top left (the other player's news while apart, as a join's or leave's).
void NetplayShowNotice(const char *text) {
    SetNotice(text);
}

// coop-downrevive: a notice about one player, shown in that player's party row (row's words in place of its name), text the log's.
void NetplayShowPlayerNotice(coop::MaybePlayer player, const char *text, const char *row) {
    SetPlayerNotice(player.n(), text, row);
}

// coop-saveload: player 1's load from his menu (both copies step it; the host's own save is the one that counts): the
// host takes both copies to its state now, as DC_NETPLAY_LOAD_AT does, the resync marked as the load's.
// DC_COOP_MUTATE=saveload_noresync (twin): no resync, each copy keeps what its own load gave it.
void NetplayTiming(const char *what) {
    if (CoopDebug()) {
        std::fprintf(stderr, "netplay: timing: %s [t %lld]\n", what, LogMs());
    }
}

void NetplayMenuLoadResync() {
    if (!g_link.up || !Leads() || coop::Mutated("saveload_noresync")) {
        return;
    }

    g_link.menu_load = true;
    ResyncCause("player 1 loaded a save from his menu", "NetplayMenuLoadResync");
    if (g_link.resync_tick < 0 || g_link.resync_tick > g_link.tick + g_link.delay + 30) {
        g_link.resync_tick = g_link.tick + g_link.delay + 30;
    }
    std::fprintf(stderr, "netplay: player 1 loaded a save at tick %lld; both take his state at tick %lld\n", (long long) g_link.tick,
                 (long long) g_link.resync_tick);
}

// coop-loadpull: player 1 loaded a save from his menu while apart (CoopWorldsLoaded, as the load's data is in and before the
// town's reload): what this copy recorded before it is not a catch-up's start (her replay would load her own save 0); the
// reload's mode end takes the next checkpoint (NetplayModeEnded), else the merge's link takes a place checkpoint.
void NetplayLoadPull() {
    if (g_solo.on || !g_solo.checkpoint.empty()) {
        std::fprintf(stderr, "catchup: player 1 loaded a save apart: this copy drops its %scheckpoint from before the load\n", g_solo.place ? "place " : "");
    }
    g_solo = Solo{};
}

// coop-savelocal (Jep 11-19, option C: the save and load screens run on their opener's copy alone, and list that player's own
// PC's saves): a save or load screen opening (InitMenuSave: the ring's Save or Load, the Georama's Save page). Linked, every
// menu is its opener's local engine, so no other copy steps it. A copy that records for a catch-up (alone, or apart) steps its
// screens in retail's mode, and a catch-up replays that recording on the joining copy: it would step this player's screen over
// the joiner's own saves (another list, another cursor, another confirm) and part. The recording ends here, as a load's did
// (NetplayLoadPull): a join or merge from here takes the next checkpoint (a mode's end) or the link's place checkpoint.
// DC_NETPLAY_MUTATE=savescreen_recorded (twin): the recording goes on through the screen, as before.
void NetplaySaveScreenOpens(int mode) {
    std::printf("coop-savelocal: a save screen opens on this copy (mode %d, player %d, link tick %lld)\n", mode, coop::LinkPlayer().n(),
                (long long) g_link.tick);
    // (the saves it lists, and where: the tests read whose saves each copy's screen shows)
    std::printf("coop-savelocal: its list: %s, in '%s'\n", NetplaySlotsList().c_str(), dc::save::SaveSlotsRoot().string().c_str());
    std::fflush(stdout);
    if (g_solo.replay) {
        std::fprintf(stderr, "coop-savelocal: a save screen opens in a catch-up's replay (mode %d)\n", mode);
        return;
    }
    // (a place checkpoint too: with the snapshot off, a join replays from it)
    if ((!g_solo.on && g_solo.checkpoint.empty()) || NetplayMutated("savescreen_recorded")) {
        return;
    }
    if (g_catch.active) { // (a catch-up under way sends from its snapshot; a menu open at its take goes on as a local engine)
        std::fprintf(stderr, "catchup: a save screen opens on this copy (mode %d) during a catch-up: its recording stays\n", mode);
        return;
    }
    std::fprintf(stderr, "catchup: a save screen opens on this copy (mode %d): it drops its checkpoint and recording (no replay steps it)\n", mode);
    g_solo = Solo{};
}

namespace {
bool LanePad(int k, InputPadState &out); // (coop-onepath S3: below, NetplayJoinerPad's)
} // namespace

// coop-onepath S3: the game's pad (port 0). A joiner's lane is NetplayJoinerPad's (port k > 0 here is player k + 1's lane, the same read:
// the old callers of "port 1", player 2's pad by number, until their slices move them to NetplayJoinerPad).
bool NetplayPad(int port, InputPadState &out) {
    if (port < 0 || port >= coop::kMaxPlayers) {
        return false;
    }
    if (port > 0) {
        return LanePad(port, out);
    }
    PadsMergeTick(); // coop-padpick

    // coop-pt1106-batch (Jep's 2026-11-06 playtest, item 6: "Multiscreen now starts at the main menu instead of in game, so P2
    // can press things she shouldn't"): the lobby's handed window boots to its title and joins from there (coop-p2toan: never a
    // blank town of its own), so until its first link its title and front end take no presses, its controller's or anyone's:
    // the host's state brings it into the game. A friend's own copy (no handed controller) is as before, and so is this
    // window once it has linked (apart later, it plays on alone). DC_NETPLAY_MUTATE=handed_title_presses (twin): its presses
    // reach its title, as before.
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0;

    if (handed && !g_link.up && g_links_up == 0 && g_sessions_over == 0 && InputGetPad(port).buttons != 0) {
        g_handed_title_pressed = true; // (the test's link hook waits for it)
    }
    if (handed && !g_link.up && g_links_up == 0 && g_sessions_over == 0 && !NetplayMutated("handed_title_presses")) {
        const InputPadState held = InputGetPad(port);
        COOP_LOCAL_FN(log) static std::uint16_t said = 0;

        if (held.buttons != 0 && (held.buttons & ~said) != 0) {
            said = (std::uint16_t) (said | held.buttons);
            std::fprintf(stderr, "netplay: local: the handed window's title takes no presses before its link (controller %d held %04x)\n", port + 1,
                         (unsigned) held.buttons);
        }
        out = Neutral();
        return true;
    }

    // Player 2 with the menu's Join plays alone, until it links, with its own controller and no second
    // pad: two copies on one PC would otherwise both read controller 1 at their menus.
    if (!g_link.up && JoinMenu() && !NetplayMutated("join_any_pad")) {
        out = OwnInput(2);
        out.connected = true;
        return true;
    }

    // coop-menustays: his town menu running on alone (the link went down under it, coop_townmenu GoesOnAlone: any player's menu or pause
    // since G9) takes his controller (NetplayAgreedPad): the world's pad is at rest under it, as linked (Route), so a press there never walks him.
    // DC_NETPLAY_MUTATE=alone_menu_walks (twin): his controller's, as before.
    if (!g_link.up && !g_solo.on && CoopTownOwnMenuAlone() && !NetplayMutated("alone_menu_walks")) {
        out = Neutral();
        return true;
    }

    // One client hosting alone (not linked, no catch-up recording): its own controller, the one last pressed
    // (ActivePad), as at the title. Retail's read took the first pad, which on Jep's PC is not his (2026-10-21: the
    // controller worked on the menu and not in the game). DC_NETPLAY_MUTATE=host_first_pad (the test's twin): as before.
    if (!g_link.up && !g_solo.on && Settings().one_client && g_link.player.host() && !NetplayMutated("host_first_pad")) {
        out = OwnInput(1);
        out.connected = true;
        return true;
    }

    if (!g_link.up && !g_solo.on) {
        return false;
    }

    // coop-pt1106-lockup: waiting to land where it stands, this copy still plays alone (CatchJoinTick).
    if (g_link.up && g_catch.active && g_catch.walk_wait) {
        out = OwnInput(g_link.player.n());
        out.connected = true;
        return true;
    }

    out = g_link.routed[0];
    return true;
}

// coop: cameras
// coop-party: which player holds the game's menus (1 or 2) while the link is up, else 1.
bool NetplayPlayerPressed(coop::MaybePlayer player, std::uint16_t buttons) {
    return g_link.up && player.has() && (g_player_pressed[player.get().slot()] & buttons) != 0;
}

// coop-stage4 4c: a local town menu's pad: the player's agreed pad, and its own controller through a merge's own ticks (the menu it
// carries, while the lockstep's pads are not up yet): the menu moves on this copy alone, so nothing need agree.
// coop-scriptmenus: the player whose agreed pad is the game's (port 0) this tick, as the routing above set it (every copy alike): what an
// event's script reads, so whose its menus are.
int NetplayGamePadPlayer() {
    return g_link.up ? g_game_pad_player : NetplayHasPlayer() ? coop::LinkPlayer().n() : 1;
}

// coop-settings: one of the per-player options (Element Quick Select, Swap Keeps Lock-On, QTE Always Win) as the step reads it: the
// game pad's player's (whose pad DunMoveChara and a duel read) while linked together, every copy alike; this copy's own config alone.
static bool PlayerOption(std::uint8_t bit) {
    if (!g_link.up || CoopWorldsPairApart()) {
        return (OwnOptionBits() & bit) != 0;
    }
    const int player = g_game_pad_player;

    return player >= 1 && player <= coop::kMaxPlayers && (g_player_options[player - 1] & bit) != 0;
}
bool CoopQuickSelectOn() {
    return PlayerOption(kOptQuickSelect);
}
bool CoopSwapKeepsLockOn() {
    return PlayerOption(kOptKeepsLock);
}
bool CoopQteAlwaysWin() {
    return PlayerOption(kOptQteWin);
}
// coop-p2controls: one player's own option, every copy alike while linked together (their row of the table), else this copy's
// own config: what that player's own ring reads (coop_wheel.cpp), whoever holds the game's pad.
// coop-seed324: the table while the link is up, apart too (a merge's lockstep ticks: the rings step there on every copy, and each
// copy's own config is its own player's alone); DC_COOP_MUTATE=slotown (twin): this copy's own config there, as before.
static bool PlayerOptionOf(int player, std::uint8_t bit) {
    if (!g_link.up || (CoopWorldsPairApart() && coop::Mutated("slotown"))) {
        return (OwnOptionBits() & bit) != 0;
    }
    return player >= 1 && player <= coop::kMaxPlayers && (g_player_options[player - 1] & bit) != 0;
}
bool CoopQuickSelectOnFor(coop::MaybePlayer player) {
    return PlayerOptionOf(player.n(), kOptQuickSelect);
}
// coop-dpadwheel: game.chara_quick_select, the stepped player's (DunMoveChara's own ring) and one player's own (their co-op ring).
bool CoopCharaQuickSelectOn() {
    return PlayerOption(kOptCharaQuick);
}
bool CoopCharaQuickSelectOnFor(coop::MaybePlayer player) {
    return PlayerOptionOf(player.n(), kOptCharaQuick);
}
bool CoopSwapKeepsLockOnFor(coop::MaybePlayer player) {
    return PlayerOptionOf(player.n(), kOptKeepsLock);
}
// coop-wave2: the message speed of player's own talks: their row, every copy alike while linked together; this copy's own config else.
// DC_NETPLAY_MUTATE=message_speed_shared (twin): player 1's for every talk, as when Message Speed was a shared key.
bool CoopMessagesFastFor(coop::MaybePlayer player) {
    if (NetplayMutated("message_speed_shared") && g_link.up && !CoopWorldsPairApart()) {
        player = coop::kHost;
    }
    return PlayerOptionOf(player.n(), kOptFastMessages);
}
// coop-wave2: the message speed of the windows every player shares (retail's EdInitMesParam and the floor events' init read it): player
// 1's row while linked together, every copy alike; own (this copy's own config) apart or alone.
bool CoopSharedMessagesFast(bool own) {
    if (!g_link.up || CoopWorldsPairApart()) {
        return own;
    }
    return (g_player_options[0] & kOptFastMessages) != 0;
}
int CoopOptionPlayer() {
    return g_link.up && !CoopWorldsPairApart() ? g_game_pad_player : NetplayHasPlayer() ? coop::LinkPlayer().n() : 1;
}

// coop-wave3 part 2: the camera pad. A camera whose player plays on this copy turns by that player's controller as read now (the
// right stick, R1, L1 and L2: the freshest read, the one the steer row goes out with), not by the agreed pad that comes the input
// delay later: turning answers at once. Everything else is the agreed pad (the left stick the camera leans with, Circle's swing).
// A port's pad the routing held (another's menu claim, a ring) or a menu of the player's own on this copy holds the camera still.
// Another copy's player's camera here is never drawn and the step reads none (the steer row): it keeps the agreed pad (false).
// DC_NETPLAY_MUTATE=camera_agreed_pad (twin): every camera turns by the agreed pad, as before.
// (whose camera port's is: port 0 the game pad's player, port 1 the body's this copy presents beside it)
// coop-foldlink (v0.3 same rules): port 1 is this copy's own player's camera on every copy whose player is not the game pad's
// (players 2-6 alike: SteerOwnAngle's port 1 is the copy's own body, OwnSlot). It was "the other of the two", player 2 on every
// copy, so a player 3-6's camera never took its own fresh pad and turned by the agreed one, the input delay later.
// DC_NETPLAY_MUTATE=camera_port_two (twin): the other of the two, as before.
int CameraPortPlayer(int port) {
    if (port == 0) {
        return g_game_pad_player;
    }
    if (g_link.player.has() && g_link.player.n() != g_game_pad_player && !NetplayMutated("camera_port_two")) {
        return g_link.player.n();
    }
    return coop::OtherOf(g_game_pad_player); // sixlint: the game pad's player's own copy: port 1 its partner body's, players 1 and 2 swapped or not
}

int NetplayCameraPortPlayer(int port) {
    return CameraPortPlayer(port);
}

// (the camera of port's player is held this tick: a routing hold, its own menu or ring)
// coop-camfix (the six5 Georama cursor red on main): the pad the routing gave the camera's own player. Ports 0 and 1 route players 1 and
// 2's pads (g_link.routed); players 3-6 have no routing of their own, so theirs is their agreed pad (their menus and rings hold their
// camera below). coop-fold-link made port 1 a player 3-6's own camera on its copy and read routed[1], player 2's pad, against player 3's
// agreed one: the two differed whenever player 3's stick came agreed, so its camera stood held (it turned only within the input delay).
// DC_NETPLAY_MUTATE=camera_routed_port (twin): the port's routed pad whoever's camera it is, as before.
// (R3 S7b: player's routed pad, 1-6, one rule for its camera and its doors: NetplayRoutedPadOf)
// coop-onepath S3: player p's routed pad is routed[p - 1] for every player (player 1's the game's pad, port 0; a joiner's its lane, Route).
const InputPadState &CameraRouted(int port, int player) {
    if (player >= 1 && player <= coop::kMaxPlayers && !NetplayMutated("camera_routed_port")) {
        return g_link.routed[player - 1];
    }
    return g_link.routed[port];
}

// R3 S7b (Jep): player's routed pad (player 1: the game's pad; 2-6: their lanes, as CameraRouted), for a walker's doors and
// the game's pad while a town event it started runs; false while not linked.
bool NetplayRoutedPadOf(coop::MaybePlayer player, InputPadState &out) {
    if (!g_link.up || player.none()) {
        return false;
    }
    out = g_link.routed[player.get().slot()];
    return true;
}

bool CameraHeld(int port, int player) {
    constexpr std::uint16_t kCamera = kInputR1 | kInputL1 | kInputL2;
    const InputPadState    &routed = CameraRouted(port, player);
    const InputPadState    &agreed = g_link.synced[player - 1];

    return routed.right_x != agreed.right_x || routed.right_y != agreed.right_y || (routed.buttons & kCamera) != (agreed.buttons & kCamera) ||
           coop::FullMenuOpenFor(player) || coop::ElementRingOpen(coop::PlayerFromWire(player)) || coop::PlayerInMenu(player);
}

bool NetplayCameraPad(int port, InputPadState &out) {
    if (!g_link.up || port < 0 || port > 1 || NetplayMutated("camera_agreed_pad")) {
        return false;
    }
    const int player = CameraPortPlayer(port);

    if (player != g_link.player.n()) {
        return false;
    }
    constexpr std::uint16_t kCamera = kInputR1 | kInputL1 | kInputL2;
    const InputPadState    &routed = CameraRouted(port, player);
    const bool              held = CameraHeld(port, player);

    out = routed;
    if (held) {
        out.right_x = out.right_y = kInputAxisCentre;
        out.buttons = (std::uint16_t) (out.buttons & ~kCamera);
    } else {
        out.right_x = g_link.last_input.right_x;
        out.right_y = g_link.last_input.right_y;
        out.buttons = (std::uint16_t) ((out.buttons & ~kCamera) | (g_link.last_input.buttons & kCamera));
    }
    return true;
}

// coop-mousecam: each link tick, the mouse's motion gathered by the filter becomes this tick's turn (radians, at Kazarov's own
// sensitivity and invert), at most the dungeon camera's full-stick turn a tick (0.04): the rest is carried to the next ticks (up to
// a second's worth), so a quick flick turns the camera all the way, a little later, and no camera reader sees more than a stick.
constexpr float kMouseCamTickRadians = 0.04f;

void MouseCamTick() {
    if (g_mouse_cam.tick == g_link.tick) {
        return;
    }
    g_mouse_cam.tick = g_link.tick;
    const InputMouseSettings &settings = InputGetMouseSettings();
    const float               per = settings.sensitivity * 3.14159265f / 180.0f;
    float                     yaw = g_mouse_cam.carry_yaw + g_mouse_cam.dx * per;
    float                     pitch = g_mouse_cam.carry_pitch + (settings.invert_y ? g_mouse_cam.dy : -g_mouse_cam.dy) * per;

    g_mouse_cam.dx = g_mouse_cam.dy = 0.0f;
    g_mouse_cam.yaw = std::clamp(yaw, -kMouseCamTickRadians, kMouseCamTickRadians);
    g_mouse_cam.pitch = std::clamp(pitch, -kMouseCamTickRadians, kMouseCamTickRadians);
    g_mouse_cam.carry_yaw = std::clamp(yaw - g_mouse_cam.yaw, -60.0f * kMouseCamTickRadians, 60.0f * kMouseCamTickRadians);
    g_mouse_cam.carry_pitch = std::clamp(pitch - g_mouse_cam.pitch, -60.0f * kMouseCamTickRadians, 60.0f * kMouseCamTickRadians);
}

// The mouse's share of the camera of port this tick, in a reader's stick units (rate: the radians its full stick turns a tick):
// x turns (as the right stick's x), y tilts (as its y: mouse up looks up). False and none unless the camera is this copy's own
// player's and not held (NetplayCameraPad's rule); an unread share is spent, never stored up behind a menu.
bool NetplayCameraMouse(int port, float rate, float &x, float &y, bool take_x, bool take_y) {
    x = y = 0.0f;
    if (!g_link.up || port < 0 || port > 1 || !MouseCamOn() || NetplayMutated("camera_agreed_pad")) {
        return false;
    }
    MouseCamTick();
    const int player = CameraPortPlayer(port);

    if (player != g_link.player.n() || CameraHeld(port, player)) {
        g_mouse_cam.carry_yaw = g_mouse_cam.carry_pitch = 0.0f;
        return false;
    }
    x = g_mouse_cam.yaw / rate;
    y = -g_mouse_cam.pitch / kMouseCamTickRadians;
    if ((take_x && g_mouse_cam.yaw != 0.0f) || (take_y && g_mouse_cam.pitch != 0.0f)) {
        g_mouse_cam.said_yaw += take_x ? g_mouse_cam.yaw : 0.0f;
        if (g_mouse_cam.said_tick < 0) {
            g_mouse_cam.said_tick = g_link.tick;
            g_mouse_cam.said_from = coop::SteerOwnAngle(port); // (the angle as this second's turn begins, before this tick's share)
        }
        if (g_link.tick - g_mouse_cam.said_tick >= 60) {
            std::fprintf(stderr, "coop-mousecam: player %d's camera (port %d) turned by the mouse %.3f radians from link tick %lld to %lld, its angle %.3f then, now %.3f\n",
                         player, port, g_mouse_cam.said_yaw, (long long) g_mouse_cam.said_tick, (long long) g_link.tick, g_mouse_cam.said_from,
                         coop::SteerOwnAngle(port));
            g_mouse_cam.said_yaw = 0.0f;
            g_mouse_cam.said_tick = -1;
        }
        // (one reader a tick takes each axis it reads: a second reader of the same camera sees none of it)
        g_mouse_cam.yaw = take_x ? 0.0f : g_mouse_cam.yaw;
        g_mouse_cam.pitch = take_y ? 0.0f : g_mouse_cam.pitch;
    }
    return true;
}

// coop-six5 F0b: player p's steer row as the copies agreed on it this tick (kInputNoSteer: none).
bool NetplayPlayerHasPort(coop::MaybePlayer player) {
    constexpr int kGamePorts = 2; // (the PS2's pads, R2: players 3-6 never read a game port)

    return player.has() && player.n() <= kGamePorts; // (a port index)
}

bool NetplayCopyPlays(coop::MaybePlayer player) {
    return g_link.up && player.has() && (CopiesAt(g_link.tick) & CopyBit(player.get())) != 0;
}

// pt4-sendlist (Jep's playtest 4 #9: player 1 apart from the joiners' group could send to player 2 alone, the joiners to everyone): player is
// in this game wherever it plays, on every copy alike: its copy in this lockstep, or a player of this link (its own options' row, every copy's by
// kCmdOwnOptions and the state set: it was its profile name, which a player without a profile never sends, so one apart had no party row and no
// place in the send list: DC_NETPLAY_MUTATE=in_game_by_name (twin), as before; the host, player 1; this copy's own and its link's other end; the host's joiners apart, and the host-less group it relays) not gone (MembersGone: a quit, a leave or
// a drop, on its tick on every copy). A player apart, in a group of its own, is in it. Was read as "in this copy's lockstep" (NetplayCopyPlays).
bool NetplayPlayerInGame(coop::MaybePlayer player) {
    if (player.none()) {
        return false;
    }
    if (NetplayCopyPlays(player)) {
        return true;
    }
    return (MembersGone() & CopyBit(player.get())) == 0 && (player == coop::kHost || player == g_link.player || player == g_link.peers[0].player ||
                                                       ((NetplayApartFromHost() | g_link.hostless) & CopyBit(player.get())) != 0 ||
                                                       (NetplayMutated("in_game_by_name") ? g_player_names[player.get().slot()][0] != '\0'
                                                                                           : (g_player_options[player.get().slot()] & kOptInGame) != 0));
}

std::int32_t NetplayPlayerSteer(int player) {
    if (!g_link.up || player < 1 || player > coop::kMaxPlayers) {
        return kInputNoSteer;
    }
    return g_link.synced[player - 1].steer;
}

// coop-wave3: the steer row of the pad the step reads on a port this tick (kInputNoSteer: none, the game reads its camera).
// (coop-onepath S3: port k > 0 is player k + 1's lane, as NetplayPad)
std::int32_t NetplaySteer(int port) {
    if (port < 0 || port >= coop::kMaxPlayers || (!g_link.up && !g_solo.on)) {
        return kInputNoSteer;
    }
    // coop-joinbuilds: waiting to land where it stands, this copy plays alone on its own pad (NetplayPad's): its stick by its own camera. The resting
    // pads' row turned it along the map. DC_NETPLAY_MUTATE=wait_steer_rests (twin): that row, as before.
    if (g_link.up && g_catch.active && g_catch.walk_wait && !NetplayMutated("wait_steer_rests")) {
        return kInputNoSteer;
    }
    return g_link.routed[port].steer;
}

bool NetplayMenuPad(coop::MaybePlayer player, InputPadState &out) {
    if (!g_link.up || player.none()) {
        return false;
    }
    // (coop-replayseats: not in a star joiner's replay of the group's ticks, where its own player is not in the group till J: the recorded
    // lane there, as the group had it. DC_NETPLAY_MUTATE=replay_menu_own (twin): its live controller, as before)
    // (R1 step 6: by the schedule: its own controller while no lockstep (a catch-up's S..J, a star joiner's before its state set), the agreed
    // lane in a lockstep, a star join's replay of the group's too)
    const bool own = player == g_link.player && (NetplayNoLockstep() || (NetplayMutated("replay_menu_own") && NetplayTwinReplayTicks()));

    out = own ? OwnInput(player.n()) : g_link.synced[player.get().slot()];
    return true;
}

bool NetplaySeatInSession(coop::MaybePlayer player) {
    SeatsOn();
    return player.joiner() && g_seats.listed[player.n()]; // (the test seats: 3-6, and 2 under the seat swap: SeatsRead)
}

const char *NetplaySeatName(int player) {
    return NetplaySeatInSession(coop::PlayerFromWire(player)) ? g_seats.name[player] : "";
}

bool NetplaySeatFull(coop::MaybePlayer player) {
    return NetplaySeatInSession(player) && g_seats.full[player.n()];
}

// coop-stayer36b (step 3, v0.3 same rules: the pair partner is a player, not player 2): the player whose body the pair layer steps as its
// partner (PartnerStep, "her" walk), alike on every copy: linked, player 2 when it is in the lockstep's copies, else the lowest player in them
// past the host (a lone host linked player 3 first: coop-stayer36b1/2); apart, the host's peer 0's player, a joiner's own. Player 2's body
// was the partner whoever the link's other end was: a phantom player 2 walked where player 3 stood (test_stayerany).
// DC_NETPLAY_MUTATE=pair_partner_slot_two (twin): player 2 always, as before.
int NetplayPairPartner() {
    if (NetplayMutated("pair_partner_slot_two")) {
        return 2; // pair: the twin's old pair
    }
    if (!g_link.up) {
        const int own = g_link.player.host() ? g_link.peers[0].player.n() : g_link.player.n();

        return own >= 2 && own <= coop::kMaxPlayers ? own : 2; // pair: no link's other end known: player 2's, as before
    }
    // (for the link's life, not by the lockstep's copies: a partner that changed as another player came in, player 2 star-joining a pair
    // of the host and player 3, left player 3's copy with no pair state of player 2's: OUT OF SYNC at its first checksum)
    return g_link.pair_partner.n(); // (netplay.hpp's int)
}

// B seat runs, G2 (Jep 12-01): whether this copy is a star joiner: a joiner whose link's pair partner is another player (the host's group runs
// on with it, and its way back is the host's star take-back). The pair partner itself, any player 2-6 (the lobby seated the joiner at 3, or
// player 2 left first), comes back by the pair's own link, as player 2 does. Apart (the link down) the last link's word stands. It was read
// by number (player 3 or more): a pair partner at 3 held its ready word through its whole entrance on a floor ("not ready mid-arrival", the
// star take-back's rule), and the entrance window closed before the merge (test_entrance's follower row at seat 3).
// DC_NETPLAY_MUTATE=star_joiner_by_number (twin): player 3 or more, as before.
bool NetplayStarJoiner() {
    if (NetplayMutated("star_joiner_by_number")) {
        return PastFirstSeat(g_link.player); // (the twin: past player 2 by number, as before)
    }
    return g_link.player.joiner() && g_link.player != g_link.pair_partner;
}

// coop-starleave (Jep 12-01; G17's 3-copy town row: player 2 quit with player 3 in the star, the host heard it, "player 2 is gone (it left)",
// and player 2's town body stood shown and drawn on the host's and player 3's copies to the end): the pair partner stays the pair partner
// for the link's life (above), and the bodies' rules (TownBodyPlays, BodySlotPlays, PlayerBodyPlays) played it for that reason alone, while
// a seat's body (players 3-6) plays only while its copy is in the lockstep's set. With a star the link outlives the pair partner's leave or
// drop, so its body played on. Now: its body plays unless it is gone (MembersGone: out by a members command, a leave, a drop or a quit, on
// its tick on every copy alike; a split out of the group is not gone: its trade and member go on, its body by
// OutOfLinkedGroup below). A plain pair's end (the link down) is as before. DC_NETPLAY_MUTATE=pair_partner_out_plays (twin): it plays on, as before.
bool NetplayPairPartnerIn() {
    return (MembersGone() & CopyBit(coop::PlayerFromWire(NetplayPairPartner()))) == 0 || NetplayMutated("pair_partner_out_plays");
}

std::uint8_t NetplayGone() {
    return MembersGone();
}

void NetplayGoneTake(std::uint8_t gone) {
    MembersGoneTake(gone);
}

// A star joiner taking the host's state set: the pair partner the host's town sync was taken with.
void NetplayPairPartnerTake(coop::MaybePlayer player) {
    if (const coop::MaybePlayer said = player; said.joiner() && !g_link.player.host() && said != g_link.pair_partner) {
        std::fprintf(stderr, "netplay: the pair partner is player %d, the host's word with its state set (was %d)\n", player.n(), g_link.pair_partner.n());
        g_link.pair_partner = said.get();
    }
}

// coop-six6reds: netplay.hpp
bool NetplayCopyMakesPad(coop::MaybePlayer player) {
    return player == coop::LinkPlayer() || (SeatsOn() && player.joiner() && g_seats.owner[player.n()] == g_link.player.n());
}

static std::uint8_t GroupCopiesNow(); // (below)

// coop-zg-door: who plays is read from the group's set (GroupCopiesNow), as its resident is. The host replaying the ticks of a group that was there
// first (H5) read its own lone set, where none of the group plays: player 3's body was put away in the replay, loaded anew at J and stood at the
// room's door on that copy alone (OUT OF SYNC at 120). DC_NETPLAY_MUTATE=seat_own_set (twin): this copy's own set, as before.
static std::uint8_t SeatCopies() {
    return NetplayMutated("seat_own_set") ? CopiesAt(g_link.tick) : GroupCopiesNow();
}

bool NetplaySeatPlays(coop::MaybePlayer player) {
    // (coop-stayer36b step 3: every player but the pair partner; player 2 too when another is the partner)
    const bool seat = player.joiner() && player != coop::PlayerFromWire(NetplayPairPartner());
    if (!g_link.up || !seat) {
        return false;
    }
    // coop-six5 (wave 5, F0a): a star copy whose own player is 3-6, in the lockstep's copies, plays that player's body on every copy as a
    // test seat's does (its agreed pads, g_link.synced). DC_NETPLAY_MUTATE=star_no_body (twin): pads only, no body, as before.
    // coop-six6 (C3, the floor rejoin): a star joiner still catching up replays the group's ticks before its J, which its own player is not
    // in (the group plays without it till J: the host's copy set gains it at J). Its link's set (itself and the host, from the link's start)
    // played its own body from the snapshot's first replayed tick, a body the group's copies had not stepped: the replay parted from the
    // group (its seat's load, the model buffers, every checksum stage at its first compared tick), as its J fell. DC_NETPLAY_MUTATE=
    // star_joiner_plays_early (twin, MembersTakeRecorded): played from the replay's start, as before.
    // (by the tick, as the group's copy set gains it at J: CopiesAt(g_link.tick) there, J its own tick on; "catch-up under way" was a tick
    // late, the group's copies loading its body on the step their tick read J, the joiner's on the next)
    // R1 step 6 (Jep 11-26): the schedule alone says it: the replay's set is the group's (MembersTakeRecorded: this copy's player out till
    // its join's command at J - 1; before its state set its sender's alone, CatchReceiveChunk), no "a star joiner catching up" read.
    if ((SeatCopies() & CopyBit(player.get())) != 0 && !NetplayMutated("star_no_body")) {
        return true;
    }
    return SeatsOn() && player.has() && g_seats.owner[player.n()] != 0;
}

// coop-onepath S1 (Jep 12-02, one path for every joiner 2-6: debug\scratch\onepath\design.md): netplay.hpp. Each rule read "the pair partner,
// or a seat" its own way, some with the pair partner's leave (NetplayPairPartnerIn, coop-starleave) and most without: a pair partner gone
// from a star kept its voice, minimap mark, revive and bag sends where its body had gone. One rule now. The pair partner's own clause (it
// plays apart and unlinked, by the link's presence: StepPresence) is the one place left; coop-onepath S7 takes it out with the worlds'
// apart model.
// coop-gateghost: nor while the player is apart from a linked lockstep of two players or more (it left by a split, the rest stay linked): the pair
// partner's body stood on at the floor's gate it had taken, drawn and fought by monsters, as no other player's apart does.
// DC_NETPLAY_MUTATE=pair_partner_split_plays (twin): it plays on, as before.
static bool OutOfLinkedGroup(coop::MaybePlayer player) {
    std::uint8_t copies = g_link.up ? SeatCopies() : 0;

    // (coop-zonegroups: two brought together by player 1, their lockstep not begun: the two. Its set is empty till then, and player 2, outside with
    // player 1, stood in the room of players 3 and 4 as they met)
    if (copies == 0 && g_link.up) {
        copies = g_link.meet_copies;
    }
    // (coop-zg-door: a group without player 1 too, also of one: player 2, outside, was drawn in the room of player 3 alone there for the second
    // player 1 took to come in)
    // (coop-zonegroups: and player 1's alone as a joiner replays it: player 2, apart from him, was shown in his room in that copy's replay)
    const bool group = copies != 0 && (copies != CopyBit(coop::kHost) || !NetplayMutated("lone_host_partner_in"));

    return group && (copies & CopyBit(player)) == 0 && !NetplayMutated("pair_partner_split_plays");
}

bool NetplayJoinerPlays(coop::MaybePlayer player) {
    return player.joiner() &&
           (NetplaySeatPlays(player) || (player == coop::PlayerFromWire(NetplayPairPartner()) && NetplayPairPartnerIn() && !OutOfLinkedGroup(player)));
}

// coop-onepath S1: netplay.hpp (coop_town's TalkerPad rule, moved here as the one entry). coop-onepath S3: one read for every joiner 2-6, its
// lane (routed[p - 1], Route: its agreed pad, at rest under its own menu, presentation or scene, its taken answer's buttons kept back). Player 2
// read the routing's second port and players 3-6 their bare agreed pads (unheld). With no lockstep routing (no link, no recording) a joiner's
// lane is at rest where the game's pad has a rule of its own (NetplayPad: the handed title, the menu's Join, a menu going on alone, a host
// alone), else none (NetplayCouchPad); waiting to land (a catch-up's walk wait) at rest too.
bool NetplayJoinerPad(coop::MaybePlayer player, InputPadState &out) {
    return player.joiner() && LanePad(player.get().slot(), out);
}

namespace {
// (NetplayJoinerPad's read by lane index k, 1-5: routed[k], player k + 1's)
bool LanePad(int k, InputPadState &out) {
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0;

    if (!g_link.up && !g_solo.on) {
        const bool rests = (handed && g_links_up == 0 && g_sessions_over == 0 && !NetplayMutated("handed_title_presses")) || (JoinMenu() && !NetplayMutated("join_any_pad")) ||
                           (CoopTownOwnMenuAlone() && !NetplayMutated("alone_menu_walks")) ||
                           (Settings().one_client && g_link.player.host() && !NetplayMutated("host_first_pad"));
        if (!rests) {
            return false;
        }
        out = Neutral();
        out.connected = false;
        return true;
    }
    if (g_link.up && g_catch.active && g_catch.walk_wait) {
        out = Neutral();
        out.connected = false;
        return true;
    }
    out = g_link.routed[k];
    return true;
}
} // namespace

// coop-onepath S3: the input edge of one copy with no link (the couch): player p's own controller is the PC's controller p - 1. A joiner's
// step reads it only where NetplayJoinerPad has no lane; it was "port 1 = the partner" (InputGetPad(1)) in each reader.
InputPadState NetplayCouchPad(coop::MaybePlayer player) {
    return player.has() ? InputGetPad(player.get().slot()) : InputPadState{};
}

// coop-pairdesync: player's copy comes into the lockstep's copies at this tick (it was not in them at the tick before), by the schedule: every
// copy alike, a joiner's replay too (its set is the group's: MembersTakeRecorded).
bool NetplaySeatEnters(coop::MaybePlayer player) {
    if (!g_link.up || !player.joiner()) {
        return false;
    }
    return (CopiesAt(g_link.tick) & CopyBit(player.get())) != 0 && (CopiesAt(g_link.tick - 1) & CopyBit(player.get())) == 0;
}

// coop-menushut: netplay.hpp. Its controller as read now (OwnInput), not the recording's routed pad: a catch-up recording alone
// (the leave checkpoint's) records the world's ticks, and under a held world's menu its routed pad is not this tick's.
bool NetplayAloneMenuPad(coop::MaybePlayer player, InputPadState &out) {
    if (g_link.up || player.none() || player != g_link.player) {
        return false;
    }
    out = OwnInput(player.n());
    return true;
}

void NetplayTakeAnswerPress(coop::MaybePlayer player, std::uint16_t buttons) {
    if (player.none() || buttons == 0) {
        return;
    }
    g_answer_taken[player.get().slot()] |= buttons;
    StripAnswerTaken();
}

bool NetplayPlayerPad(coop::MaybePlayer player, InputPadState &out) {
    if (!g_link.up || player.none()) {
        return false;
    }
    out = g_link.synced[player.get().slot()];
    if (!NetplayMutated("answer_press_reaches_game")) {
        out.buttons &= (std::uint16_t) ~g_answer_taken[player.get().slot()]; // coop-hookpads
    }
    return true;
}

// coop-i269 (GitHub #269, v0.2.3: hosting a lobby with no one joined, a chest's or an Atla's item message never closed): a host alone
// recording for a catch-up (game.netplay_catchup) plays each tick as the link would (SoloTick: its own pad as player 1's agreed pad,
// then Route), so a player in a presentation or a menu of their own has the world's pad at rest and their engine reads the agreed
// pad, as linked; but NetplayPlayerPad gives none with no link up, so the engine read the world's pad at rest and never saw a press.
// Here the agreed pad is the solo tick's too (as NetplaySteer reads its routed pads), so a group of one plays as a linked group does.
// coop-rumblepad (class B, "who am I while unlinked", the round 1 review 11-30): and a copy whose link is down and that is not recording
// (apart, playing on alone: players 2-6's copies, which never record) has its own player's pad as that player's agreed pad: its own
// controller as this copy reads it (OwnInput), nobody else to agree with. Every other player has none there. (It was false: the
// caller fell back to the game's routed port, emptied while that player's own menu or ring holds it, and froze it: report 5.)
// DC_NETPLAY_MUTATE=agreed_pad_apart_none (twin): none, as before.
bool NetplayAgreedPad(coop::MaybePlayer player, InputPadState &out) {
    if (g_link.up) {
        return NetplayPlayerPad(player, out);
    }
    if (player.none()) {
        return false;
    }
    if (!g_solo.on) {
        if (player != coop::OwnPlayer() || NetplayMutated("agreed_pad_apart_none")) {
            return false;
        }
        out = OwnInput(player.n());
        return true;
    }
    out = g_link.synced[player.get().slot()];
    return true;
}

std::int64_t NetplayLinkTick() {
    return g_link.tick;
}

// R3 S9b (Jep): this copy joined its group's lockstep by catch-up at J and is at J or J + 1 (apart until its worlds merge at J + 1, its
// state already the group's)
bool NetplayJoiningAtMerge() {
    return g_link.up && g_link.joined_at >= 0 && g_link.tick >= g_link.joined_at && g_link.tick <= g_link.joined_at + 1;
}

int NetplayLocalPlayer() {
    // A host recording for a catch-up plays as linked player 1 does (independent cameras and the rest), so a joiner
    // replaying it linked, as player 2, steps alike.
    return g_link.up ? g_link.player.n() : g_solo.on ? 1 : 0;
}

// coop-whoami (A2, Jep 12-01): the typed answers (player_no.hpp); the int entries above stay for the recipes.
coop::MaybePlayer coop::LinkPlayer() {
    return MaybePlayer{NetplayLocalPlayer()};
}

coop::MaybePlayer coop::OwnPlayer() {
    return MaybePlayer{NetplayOwnPlayer()};
}

coop::MaybePlayer coop::LinkedAs() {
    return MaybePlayer{NetplayLinkPlayer()};
}

bool NetplayHasPlayer() {
    return coop::LinkPlayer().has();
}

// The same on both copies: the host stops recording and the joiner stops replaying at the join tick (EnterLockstep).
bool NetplayNoLockstep() {
    return g_link.up && CopiesAt(g_link.tick) == 0;
}

bool NetplayPartnerLinked() {
    // coop-floorsnap: nor while a catch-up is under way on either copy: a joiner taking a floor-start checkpoint spends the
    // entrance and the floor's build with the link up but no tick yet, and loaded a partner of its own there (snapjoin run
    // 4: her presence latch then held into the host's state, and she loaded again at the apply while the host loaded her
    // at J). Both load her at J, the lockstep's start.
    // coop-six wave 4 (4f): but a star join's catch-up (a joiner past player 2 joining a running group): player 2 plays in the host's
    // game all through it, so she is there in the replay too (her presence left on the joiner alone: OUT OF SYNC at J's first compare,
    // her body gone from the replay's tick 985).
    // R1 step 6 (Jep 11-26): by the schedule: a lockstep at this tick (a set not empty). A catch-up's S..J is no lockstep on either copy (its
    // set empty, step 7); a star join's replay is the group's lockstep (its recorded schedule); a host whose group went apart plays a lockstep
    // of one, linked. (Its twin star_join_absent went (Jep 11-27): with no star-join case here it only put one back, and that misread parted
    // nothing (player 2's presence latch holds through the replay, her body goes by the schedule, NetplaySeatPlays); the third-copy row is
    // proved on star_joiner_plays_early, the schedule's own read.)
    return g_link.up && CopiesAt(g_link.tick) != 0;
}

// coop-sendtarget: the profile name a player's lobby shows, by player number (the bag screen's send list), "" for none. Draw only.
// coop-samerules (Jep 11-23: "same rules for every player"; his six-player playtest: the HUD rows, notices and questions named player 1
// alone, the others "Player 4"): the one name for player n wherever it is shown, by one rule for every player (the HUD's own reader,
// coop-six5's NetplayProfileName beside this one, is gone). In order: the lockstep's table (kCmdProfileName: every copy hears every
// player's, a star copy its fellow joiners' too); this copy's own profile, or its link peer's Hello (a joiner's link is the host alone);
// a test seat's; the name last heard (apart: no link, no table). DC_NETPLAY_MUTATE=names_from_hello (twin): own name or the one link
// peer's, then the last Hello's, as before.
std::string NetplayPlayerName(coop::MaybePlayer player) {
    if (player.none()) {
        return std::string();
    }
    const bool  before = NetplayMutated("names_from_hello");
    std::string name = before ? std::string() : std::string(g_player_names[player.get().slot()]);

    if (name.empty() && player == g_link.player.or_host()) { // (no link: this copy is the game's player 1)
        name = coop::lobby::OwnName();
    } else if (name.empty() && LinkPeer().peer_hello_got && coop::PlayerFromWire((int) LinkPeer().peer_hello.player) == player) {
        name = coop::lobby::NameFor(LinkPeer().peer_hello.player_id);
        if (name.empty()) {
            name.assign(LinkPeer().peer_hello.profile, strnlen(LinkPeer().peer_hello.profile, sizeof LinkPeer().peer_hello.profile));
        }
    }
    if (name.empty() && !before) {
        name = NetplaySeatName(player.n());
    }
    if (name.empty()) {
        name = g_known_names[player.get().slot()];
    }
    return name;
}

std::string NetplayShownName(coop::MaybePlayer player) {
    const std::string name = NetplayMutated("names_by_number") ? std::string() : NetplayPlayerName(player);

    return name.empty() ? "Player " + std::to_string(player.n()) : name;
}

int NetplayLinkPlayer() {
    return g_link.player.n();
}

bool NetplayLinkUp() {
    return g_link.up;
}

// coop-zonegroups: the copies a split comes out of: the schedule's at this tick, without those whose own split took them out on this same tick
// (three players going along at once: each leaver was counted in, or put back, by the next one's split). Under the switch alone as yet.
static std::uint8_t SplitCopies() {
    std::uint8_t copies = CopiesAt(g_link.tick);

    for (const coop::PlayerNum p : coop::Joiners()) {
        if (NetplayPairStar() && g_link.leaver_rest[p.slot()] > 0 && g_link.leaver_rest[p.slot()] == g_link.tick) {
            copies &= (std::uint8_t) ~CopyBit(p);
        }
    }
    return copies;
}

bool NetplayStarLeaverOut(coop::MaybePlayer leaver) {
    // (R1 step 4, Jep 11-26: the set the split comes out of is the schedule's at this tick, on every copy and in a joiner's replay alike: no
    // host's word of the split comes to any copy any more (step 3), so none has it before its own split runs; the old reads of the set
    // before that word went)
    const std::uint8_t copies = SplitCopies();
    const std::uint8_t left = (std::uint8_t) (copies & ~CopyBit(leaver.get()));
    int                stay = 0;

    for (const coop::PlayerNum p : coop::Players()) {
        stay += (left & CopyBit(p)) != 0 ? 1 : 0;
    }
    // (coop-six wave 4, the host-less group H1: player 1 leaving, two joiners or more stay one group, their own lockstep the host relays.
    // DC_NETPLAY_MUTATE=hostless_all_apart (twin): everyone apart, as before.)
    const bool hostless = leaver == coop::kHost && !NetplayMutated("hostless_all_apart");
    // (H4: a member leaving the host-less group by a split, two or more staying: the rest stay one group, as 4e's)
    const bool in_hostless = !hostless && g_link.hostless != 0 && (g_link.hostless & CopyBit(leaver.get())) != 0 && (g_link.hostless & CopyBit(g_link.player)) != 0;

    // (R1 step 4: a joiner's replay makes the split as the group did, on its tick: no catch-up term, and no "this copy is in the set left"
    // either: the leaver is never this copy (its own way out is its own), and a joiner is in no change of the schedule before its J's
    // command, its replay's last. DC_NETPLAY_MUTATE=split_skipped_in_replay (twin): no split in a replay, as before; its set then comes
    // only from the recording's realized set, MembersRecorded.)
    if (!g_link.up || SplitSkippedInReplay() || leaver.none() || leaver == g_link.player ||
        (copies & CopyBit(leaver.get())) == 0 || stay < 2 || ((left & CopyBit(coop::kHost)) == 0 && !hostless && !in_hostless) || NetplayMutated("star_split_all")) {
        return false;
    }
    if (hostless || in_hostless) {
        std::uint8_t made[coop::kMaxPlayers];

        g_link.hostless = left;
        MembersChange(left, g_link.tick);
        GroupsMake(left, made);
        made[0] = 1;
        GroupsSet(made, "player 1 left: the host-less group");
        std::fprintf(stderr, "netplay: star: player 1 left the group (a split): the copies %02x play on as a group of their own from tick %lld, "
                             "the host relaying; this copy (player %d) %s [link tick %lld]\n",
                     (unsigned) left, (long long) g_link.tick, g_link.player.n(), Leads() ? "leads it" : "is led by its lowest player", (long long) g_link.tick);
        return true;
    }
    // coop-gatedesync (test_six6's gate-alone red, 1 run in 47, OUT OF SYNC at tick 300: one byte, the floor menu's floors reached): a split
    // runs in a game step, whose link tick already reads the next tick (the step's own tick + 1), so its leaver was out of the lockstep from
    // that next tick. The host sends that word at once; a joiner a tick behind (the slowest copy of the group, under load) had it before its
    // own step of the same tick, whose reads of the next tick's set (NetplaySeatPlays) then had the leaver out already: its body and Cross
    // played on the host and on its own copy, not on that joiner, and the split itself (the gate's Cross) never ran there. Now the leaver is
    // out from the tick after the next: every copy's step of the split's tick reads the set as it was, whenever the word comes; the next tick
    // its pad is at rest on every copy (its copy has left; nobody waits for it). DC_NETPLAY_MUTATE=split_next_tick (twin): out from the
    // next tick, as before.
    const bool         next_tick = NetplayMutated("split_next_tick");
    const std::int64_t out_from = next_tick ? g_link.tick : g_link.tick + 1;

    if (CopiesAt(out_from) != left) {
        MembersChange(left, out_from);
    }
    if (!next_tick) {
        g_link.leaver_rest[leaver.get().slot()] = g_link.tick;
    }
    g_test_split_tick = g_link.tick; // (tests: DC_NETPLAY_TEST_JOIN_AFTER_SPLIT, StarJoinTick)
    if (g_link.player.host()) {
        g_link.star_left |= CopyBit(leaver.get()); // (4g: its progress apart comes to the host, the group's goes to it)
    }
    std::fprintf(stderr, "netplay: star: player %d left the group (a split): out of the lockstep from tick %lld, the copies %02x; this copy (player %d) "
                         "plays on linked [link tick %lld]\n",
                 leaver.n(), (long long) out_from, (unsigned) left, g_link.player.n(), (long long) g_link.tick);
    return true;
}

// onepath S7d: DC_NETPLAY_PAIR_STAR (default on, 0 off): how a group of two or more without player 1 and player 1 come together. A player alone plays
// on as a copy apart, its link closed, players 1 to 6 alike, with the switch on or off.
bool NetplayPairStar() {
    static const bool on = [] {
        const char *v = std::getenv("DC_NETPLAY_PAIR_STAR");

        return v == nullptr || v[0] != '0';
    }();

    return on;
}

// coop-six wave 4 (the host-less group, H1): the host leaving its group of two joiners or more: it plays on alone (its lockstep's copies
// its own from the split's tick), its link up, relaying the joiners' group (RelayTick by the table), sending it none of its own ticks.
// False (the copies apart as before) under the twin DC_NETPLAY_MUTATE=hostless_all_apart, or with fewer than two joiners staying.
bool NetplayStarHostLeaves() {
    const std::uint8_t copies = SplitCopies();
    const std::uint8_t left = (std::uint8_t) (copies & ~CopyBit(coop::kHost));
    int                stay = 0;

    for (const coop::PlayerNum p : coop::Joiners()) {
        stay += (left & CopyBit(p)) != 0 ? 1 : 0;
    }
    if (!g_link.player.host() || !g_link.up || NetplayNoLockstep() || stay < 2 || NetplayMutated("hostless_all_apart")) { // (R1 step 6: the schedule's)
        return false;
    }
    HostLeftKeep(left);
    HostlessGroupAdd(left);
    CommandsEnd(false);
    g_link.hostless_back_at = -1; // (coop-groupsres)
    MembersChange(CopyBit(coop::kHost), g_link.tick);
    g_test_split_tick = g_link.tick; // (tests, coop-joinreroute: the host's own leave is a split for DC_NETPLAY_TEST_JOIN_AFTER_SPLIT too)
    StarJoinsRestartForHostLeave(); // coop-joinreroute: a join still catching up starts again, from his lone lockstep
    std::fprintf(stderr, "netplay: star: this copy (player 1) left its group (a split): it plays on alone from tick %lld, linked, relaying the copies "
                         "%02x as a group of their own [link tick %lld]\n",
                 (long long) g_link.tick, (unsigned) left, (long long) g_link.tick);
    return true;
}

// coop-six4 (b2): the host-less group's players (bit player - 1), 0 none.
std::uint8_t NetplayHostlessCopies() {
    return g_link.player.host() ? HostlessPairGroup() : g_link.hostless;
}

// coop-groupsres (Jep 12-03; test_groups' player 1 back, red on main about 1 run in 3): the copy set the game's step reads of who is in this
// copy's group at this tick. The schedule's (CopiesAt), but on the host that took its host-less group's state (H5, NetplayHostTakesGroupState:
// its game the group's from that state on; it keeps its own lone set through its catch-up, MembersRecorded) the group's (g_link.hostless,
// till its J, where EnterLockstep ends the group and sets the set). Since coop-pt4-replayapart its worlds merge at the set's apply, so its
// replay is not apart: the group's reads took its lone set (player 1 in it) from the first replayed tick, and the host made player 1 the
// game's player again inside its replay (tick 532) where the group's copies did on J + 1 (556). From J (the group's command taking it back
// in names it, on its tick J - 1, the host's replay too) the group with it, as on the group's copies: its lockstep's hand-over at J (a load
// among it) can come after its step of J. DC_NETPLAY_MUTATE=group_host_own_set (twin): the host's own set, as before.
static std::uint8_t GroupCopiesNow() {
    if (NetplayHostTakesGroupState() && !NetplayMutated("group_host_own_set")) {
        const bool         back = g_link.hostless_back_at >= 0 && g_link.tick >= g_link.hostless_back_at;
        const std::uint8_t group = HostlessGroupOf(g_link.source); // (coop-zonegroups: the one whose state he takes)

        return back ? (std::uint8_t) (group | CopyBit(coop::kHost)) : group;
    }
    return CopiesAt(g_link.tick);
}

// netplay.hpp
bool NetplayGroupPlays(coop::MaybePlayer player) {
    return g_link.up && player.has() && (GroupCopiesNow() & CopyBit(player.get())) != 0;
}

// coop-six wave 4 (the host-less group): its leader (its lowest player), 0 none.
// R3 S9b (Jep): the player the game's globals of this copy's group play while player 1 is not in it: the group's lowest player, by the schedule
// at this tick (the same on every copy of the group, a joiner's replay of the group's ticks too); 0 while player 1 is in it, unlinked.
int NetplayGroupResident() {
    if (!g_link.up) {
        return 0;
    }
    const std::uint8_t copies = GroupCopiesNow();

    if ((copies & CopyBit(coop::kHost)) != 0) {
        return 0;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((copies & CopyBit(p)) != 0) {
            return p.n(); // (0 none)
        }
    }
    return 0;
}

// coop-zonegroups: the host relays several groups: the one his worlds layer merges with (NetplayPairLead: the one in his place), else the lowest.
int NetplayHostlessLeader() {
    if (const std::uint8_t group = g_link.player.host() ? HostlessGroupOf(g_link.pair_lead) : 0; group != 0) {
        return HostlessLowest(group);
    }
    return HostlessFirst().n(); // (netplay.hpp's int, 0 none)
}

void NetplayPairLead(coop::PlayerNum member) {
    if (g_link.player.host() && g_link.pair_lead != member) {
        g_link.pair_lead = member;
        std::fprintf(stderr, "netplay: star: player 1 apart merges with the group %02x next [link tick %lld]\n", (unsigned) HostlessGroupOf(member),
                     (long long) g_link.tick);
    }
}

// coop-six wave 4 (the host-less group, H1): the host left its group and plays alone, its link up only to relay the joiners' group.
bool NetplayHostRelaysOnly() {
    return g_link.up && g_link.player.host() && g_link.hostless != 0 && (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost)) == 0;
}

// coop-pt4-replayapart: the host taking its host-less group's state (H5: the group's leader serves its join), a running group's state set
// it joins as any joiner does (NetplayJoinsRunningSet's, though it keeps its own copy set through it).
bool NetplayHostTakesGroupState() {
    return g_link.up && g_link.player.host() && g_link.hostless != 0 && g_link.source.joiner() &&
           HostlessLeads(g_link.source);
}

// R1 step 5 (Jep 11-26): the group table at this tick, made from the schedule's set at it (GroupsMake), what the step reads (door and
// host calls, the cross asks): the link's table (the relays) is made from the set due next, ahead of its tick, and a joiner took it
// from the host's packets as they came (the set due next differs from the set at the tick for one tick, a command's own).
int NetplayGroupLeader(coop::MaybePlayer player) {
    if (!g_link.up || player.none()) {
        return 0;
    }
    std::uint8_t made[coop::kMaxPlayers];

    GroupsMake(GroupCopiesNow(), made); // (coop-groupsres: the group's on the host's replay of it)
    return (int) made[player.get().slot()];
}

bool NetplayLeadsGroup() {
    return !g_link.up || Leads();
}

// coop-cavedoorfix: a state file (DC_STATE_LOAD_AT) still to be put back on this copy: the tests' link-tick hooks wait for it.
bool NetplayStateLoadPending() {
    return StateFileLoadPending();
}

static bool g_resync_at_menu = false; // coop-resyncmenu (NetplayResyncAtMenu)
COOP_LOCAL(g_resync_at_menu, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-rc2 (resyncmenu x w-world-next-floor): a merge at a dungeon's entrance always goes by the resync (Begin: the host's floor play
// cannot be replayed), landing both at the floor menu they met at. resyncmenu split every player to their own menu there, apart in
// one place, so they merged again, by the resync again, endlessly (w-world-next-floor-refuse: 200 links). The split is for a
// resync that left a floor (a desync, Jep's B9), not for the merge's own: that one lands together, the floor menu shared, as before.
// Set alike on both copies at the link's Begin; taken (and cleared) where the resync lands.
static bool g_resync_entrance_merge = false;
COOP_LOCAL(g_resync_entrance_merge, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void NetplayResyncEntranceMerge(bool merge) {
    g_resync_entrance_merge = merge;
}

bool NetplayResyncAtMenu() {
    return g_resync_at_menu && g_link.up;
}

void NetplayResyncAtMenuTaken() {
    g_resync_at_menu = false;
    std::fprintf(stderr, "netplay: the resync's floor menu: every player their own (player %d)\n", g_link.player.n());
}

// coop-harnessfix: a debug start (--jump, tests only) takes a dungeon's resync straight back onto the host's floor
// (DebugStartOnResync), never to the floor menu that takes the flag, so it stayed set through the whole floor: a fixture maker
// whose opening link went by a resync (the copies' Hellos unlike under load) kept it, the pair that loaded its file did not
// (x-fixture-fidelity-globals red: g_resync_at_menu), and its next floor menu would have split the players as a resync's.
// DC_NETPLAY_MUTATE=resync_menu_kept (twin): left set, as before.
void NetplayResyncLandedOnFloor() {
    if (!g_resync_at_menu || NetplayMutated("resync_menu_kept")) {
        return;
    }
    g_resync_at_menu = false;
    std::fprintf(stderr, "netplay: the resync landed on a floor, not its menu: the menu split is not owed (player %d)\n", g_link.player.n());
}

void NetplayModeEnded() {
    // mainred-4: a resync's raw blocks first (the host's mid-mode), so this mode end's resets below stand over them on every copy, as
    // over the host's own. DC_NETPLAY_MUTATE=resync_raw_after_end (twin): put in TakeState after the resets, as before.
    const bool raw_put = g_link.state_due && !NetplayMutated("resync_raw_after_end") && PutResyncRaw(g_link.resync_state);

    g_resync_at_menu = false; // coop-resyncmenu: only the mode a resync leaves into
    g_mode_frames = 0; // coop-splitcard
    ZoneModeEnded(); // coop-stable1: the zone line, before NextMapNo is followed
    coop::PresentFloorEnded(); // coop-atlaleave: no presentation outlives its floor
    coop::FloorKeepModeEnded(); // coop-floorkeep2: nor what this copy heard of it (g_floor_keep, summed)
    g_floor_started = false; // coop-snapshot: whatever floor this mode had is left behind
    g_floor_build_key = -1; // coop-localfix: and its build (NetplayFloorBuilt)

    if (g_link.state_due) {
        g_link.state_due = false;
        coop::RingStateTake(true); // coop-ringguard
        TakeState(g_link.resync_state, false, raw_put);
        coop::RingStateTake(false);
        coop::ArrivalWalkEndAtResync(); // coop-b9arrive: the resync left the floor (even the host's state set's walk)
        g_test_epoch++;
        g_test_epoch_resyncs = g_link.resyncs;
        std::fprintf(stderr, "netplay: took the host's state as the mode ended\n");

        // coop-snapshot: a floor-start checkpoint: from the entrance this copy goes straight onto its floor
        // (GameTakeJumpFloor). DC_NETPLAY_MUTATE=no_restart_floor (twin): the entrance's floor menu, as before.
        const int floor = CheckpointFloor(g_link.resync_state);

        if (floor >= 0 && !NetplayMutated("no_restart_floor")) {
            g_link.restart_floor = floor;
            std::fprintf(stderr, "catchup: the checkpoint is floor %d's start: this copy goes onto it from the entrance\n", floor + 1);
        }
        // coop-resyncmenu: no floor to go on to: a dungeon's resync lands at its floor menu (every player their own there).
        g_resync_at_menu = g_link.restart_floor < 0 && g_link.resync_target >= 200 && (!g_resync_entrance_merge || NetplayMutated("entrance_merge_split"));
        if (g_resync_entrance_merge && g_resync_at_menu == false && g_link.restart_floor < 0 && g_link.resync_target >= 200) {
            std::fprintf(stderr, "netplay: the resync was the merge at the dungeon's entrance: the floor menu stays shared\n");
        }
        g_resync_entrance_merge = false;
    } else if (CatchupArmed()) {
        Checkpoint();
    }
}
namespace {

// coop-pt1111h: the arrival's black as the last presented frame had it (NetplayArrivalHold), read only.
bool g_arrival_black = false;
COOP_LOCAL(g_arrival_black, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

bool ArrivalHoldNow() {
    if (NetplayMutated("arrival_shown")) {
        return false;
    }
    if (!g_seat_refused.empty()) { // coop-refusedpane: the reason on black, never a place it can't play in
        return true;
    }
    // coop-p2boot: a window that left its title by the host's checkpoint before the link: black there, its own place unshown,
    // till the link has landed the host's state over it and the lockstep is on (or 20 s: a link that never came shows it).
    if (PreloadBlack()) {
        return true;
    }
    // coop-onesender: the black it arrived behind goes on till its player's own pads count (behind the other, it plays the ticks between fast and at rest;
    // not over its own arrival's walk, which both copies play from J). DC_NETPLAY_MUTATE=lone_rest_shown (twin): to J, as before.
    if (LoneJoinRests() && g_arrival_black && !(coop::ArrivalWalkPlayer().has() && coop::ArrivalWalkPlayer() == coop::LinkPlayer()) && !NetplayMutated("lone_rest_shown")) {
        return true;
    }
    // Taking her state for her merge, until the lockstep (EnterLockstep gives the source back to the host).
    // (coop-b4arrive: not over his own arrival as it plays, a pick join onto her floor, x-floor-join -Case reverse -Seamless: it
    // shows live as hers does, OwnArrivalPhase; held here it went black from its 8th tick to the lockstep, its walk going on from 24.)
    if (g_link.up && g_link.stayer_merge && SourceIsJoiner() && TakesState() && OwnArrivalPhase() == 0) { // (not after: the source is the host again, she would "take")
        return true;
    }
    // coop-arrivalonce (Jep, 2026-11-01, on "it played the cinematic dungeon floor entrance then it played it a second time ... xiao
    // just walked down the stairs": "only the cinematic"): the arriver's own screen has had its arrival as the game's floor
    // entrance (the stairs down); the arrival walk replayed after the catch-up (coop::ArrivalWalkStart, on both copies) is for the
    // other screen, so the arriver's stays black through it. (coop-joinlate: no walk again since, Jep "i wanted it not to happen";
    // this holds only under the twin arrival_walk_twice, so its walk is not shown either; arrival_walk_shown's twin row is gone.)
    // (coop-entrwin: not the walker's own entrance in a floor's entrance window: its screen shows it, from its start.)
    // (coop-b4arrive: nor an arrival the merge landed over on the arriver's own copy: its screen goes on with it from where it was.
    // DC_NETPLAY_MUTATE=cut_arrival_black (twin): held black as any other.)
    if (g_link.up && coop::ArrivalWalkPlayer().has() && coop::ArrivalWalkPlayer() == coop::LinkPlayer() && !coop::EntranceWalkOn() &&
        !(coop::ArrivalWalkCut() && !NetplayMutated("cut_arrival_black"))) {
        return true;
    }
    // coop-dungeonjoin (Jep, 2026-10-27: a floor join's catch-up hidden inside the arriving copy's floor loading): the copy
    // that set out for a floor the other already plays shows its stairs down (the game's loading animation), then black
    // from the floor's first frame to its lockstep: not its own floor's first frame held through the transfer and the
    // replay (some 11 s, x-floor-join -Case late -Seamless). Before the link, at most 20 s (a merge that never came shows
    // the floor). DC_NETPLAY_MUTATE=floor_shown_early (twin): shown, as before.
    const bool floor_on = !NetplayMutated("floor_shown_early");
    const bool floor_arriving = CoopWorldsArrivingOnFloor(20000); // (asked each frame: it notes when this copy sets out)

    // coop-cutscenejoin: a join from her own arrival (CoopWorldsPickJoining): the arrival shows until his state lands over
    // it, black from there to the lockstep. coop-arrivalfull (Jep, 2026-10-27): no more: its arrival plays after the
    // catch-up, from its start, on both copies (coop::ArrivalWalkStart), so the stairs down and then black hide the whole
    // catch-up. DC_NETPLAY_MUTATE=arrival_skipped (twin): shown, as before.
    // coop-b4arrive (Jep 11-13, on "P2 joined P1 on B4 and the floor entrance animation didn't play": "start playing the animation,
    // and sync while the animation is playing"): its screen shows its own arrival, the game's floor entrance, from the floor's first
    // frame until the state set lands, and its last frame from there to the lockstep (NetplayHoldsJoinFrame), where both copies go
    // on with it from that frame (OwnArrivalPhase). DC_NETPLAY_MUTATE=cut_arrival_black (twin): black from the first frame, as before.
    const bool own_arrival = (CoopWorldsPickJoining() && !(g_link.up && g_snap.applied) && NetplayMutated("arrival_skipped")) || OwnArrivalPhase() != 0;

    if (floor_on && g_link.up && g_link.floor_arrival && !own_arrival) {
        return true;
    }
    // coop-cutscenejoin: its floor's start held while the other plays that floor's opening scene: the black after its
    // arrival (the floor's entrance animation) goes on until the scene is over and it has joined. coop-cutsceneview: but for
    // the other's view of that scene, while it comes in (CoopWorldsSceneView): this copy shows the scene, from its camera.
    // coop-camflash2: and never for a floor frame drawn from another camera (CoopViewDrewScene 0): his first view could land
    // between her draw and this ask, and her own arrival's frame came out of the black. (A tick that drew no floor, -1, goes by
    // the view as before.) DC_NETPLAY_MUTATE=scene_hold_now (proof): the view as fresh now, whatever the frame, as before.
    if (floor_on && CoopWorldsFloorStartHeld() &&
        !(CoopWorldsSceneView(nullptr, nullptr, nullptr) && (CoopViewDrewScene() != 0 || NetplayMutated("scene_hold_now")))) {
        return true;
    }
    // coop-houseexit: and her copy taking his where he stayed (she out of the mayor's house to him outside), until the
    // lockstep: her house's last frame drawn again was shown through her catch-up (l-local-play -HerHouseOut).
    // (A floor arrival is held here too; floor_shown_early leaves it out as well, or its twin, x-floor-join -Seamless, passed.)
    if (g_link.up && g_link.arriving && TakesState() && (floor_on || !g_link.floor_arrival) && !own_arrival) {
        return true;
    }
    // Arrived in her town, the link not up yet: until it comes (at most 8 s, a merge that never came shows the town).
    const bool arrived = CoopWorldsArrivedWhereStayer(8000); // (asked each frame: it notes where this copy is drawing)
    // coop-b4arrive (Jep 11-14, the join after the lead's entrance window closed: "drop the window's black: she plays live the whole
    // time"): a walker waiting in the lead's entrance window (CoopWorldsWalkInRole 2) for the merge's link shows its own arrival live.
    // The window may close before the link (the lead's walk-in ends first, x-entrwin -Case closed): the join is then one over its own
    // arrival (OwnArrivalPhase), which goes on from the tick its screen reached; black in that wait (3 s of it there), none of it was
    // shown and it played from its start after the sync. No copy can tell before the link which way the window ends, so the wait
    // shows live either way: in a window join the black starts at the link (some 5 ticks later than before, x-entrwin -Case late).
    // DC_NETPLAY_MUTATE=window_wait_black (twin): black from the floor's first frame, as before.
    const bool window_wait = CoopWorldsWalkInRole() == 2 && !NetplayMutated("window_wait_black");
    // (coop-zonegroups: player 1 coming to a group he relays keeps his link up: black till its leader takes him in as any arriver, then to the
    // lockstep by g_link.arriving. His screen showed the room, froze 109 ms as the group's state landed, and moved him. DC_NETPLAY_MUTATE=
    // relay_arrival_shown (twin))
    const bool relays = NetplayHostRelaysOnly() && !NetplayMutated("relay_arrival_shown");
    // coop-joinmap (Jep 12-05, the tram he took after her: 4.5 s black): a copy riding into the half where the other plays shows its
    // own ride's scene live, as one player alone does; black only from its end (the merge waits for it). DC_NETPLAY_MUTATE=half_ride_black
    // (twin): black from the swap, as before.
    const bool half_ride = CoopWorldsOwnHalfRide() && !NetplayMutated("half_ride_black");
    const bool hold = (relays && arrived) || (!g_link.up && (arrived || (floor_on && floor_arriving && !own_arrival && !window_wait && !half_ride))); // (her Hello may not have come yet: her presence says she stayed there)

    if (COOP_LOCAL_FN(log) static bool said = false; CoopDebug() && hold != said) {
        said = hold;
        NetplayTiming(hold ? "arrival hold on" : "arrival hold off");
        std::fprintf(stderr, "netplay: arrival hold %s (link %d, hello %d, her stayer %d, arrived %d, on a floor %d)\n", hold ? "on" : "off", (int) g_link.up,
                     (int) LinkPeer().peer_hello_got, (int) LinkPeer().peer_hello.stayer, (int) arrived, (int) floor_arriving);
    }
    return hold;
}
} // namespace

// coop-replayspeed: how long each arrival's black lasted, and how much of it came after the link was up (her state set, its
// apply, the replay): the time the catch-up adds to the arriving copy's transition.
// coop-b4arrive: what this copy's own screen showed of its own arrival in a join over it (OwnArrivalPhase), by the record's ticks:
// live before the state set (ArrivalOwnShown), its frame held to the lockstep, then the walk both copies play (ArrivalWalkRecordTick);
// said once at the walk's end (its rows read it: from the first tick, black never, the walk going on where the live one stopped).
// Counts are of the hold's asks (a drawn copy asks it more than once a tick).
static void OwnArrivalTrace(bool hold) {
    struct Trace {
        bool on = false;
        int  first = -1, live = -1, live_black = 0, held = 0, walk_first = -1, walk_last = -1, walk_black = 0;
    };
    COOP_LOCAL_FN(log) static Trace s;
    const int    phase = OwnArrivalPhase();
    const bool   walking = coop::ArrivalWalkCut() && coop::ArrivalWalkPlayer() == coop::LinkPlayer();

    const int    rec = coop::ArrivalOwnShown();

    // (any own arrival on a floor, merged over or not: its black before a join's phase marks it unshown, OwnArrivalPhase)
    if (rec > 0 && phase != 2 && !walking) {
        if (!s.on) {
            s = Trace{};
            s.on = true;
            g_own_black_key = -1000; // (a new arrival: a black of an earlier one on this floor is not its)
        }
        if (hold) {
            s.live_black++;
            // (any black of it before a join's phase, not only from its first tick: x-entrwin -Case closed showed record tick 1,
            // then 168 ticks black in the window's wait, and went on from 178, its start never seen)
            if (phase == 0) {
                g_own_black_key = OwnFloorKey();
            }
        } else {
            s.first = s.first < 0 ? rec : s.first;
            s.live = std::max(s.live, rec);
        }
    } else if (phase == 2 && s.on) {
        s.held++;
        s.live_black += hold ? 1 : 0;
    } else if (walking && s.on) {
        const int at = coop::ArrivalWalkRecordTick();

        if (hold) {
            s.walk_black++;
        } else {
            s.walk_first = s.walk_first < 0 ? at : s.walk_first;
            s.walk_last = std::max(s.walk_last, at);
        }
    } else if (s.on && (!g_link.up || !g_link.floor_arrival)) {
        std::fprintf(stderr, "netplay: own arrival on this copy's screen: record ticks %d to %d live before the state set (%d black), its frame held %d, "
                             "then the walk's %d to %d (%d black)\n",
                     s.first, s.live, s.live_black, s.held, s.walk_first, s.walk_last, s.walk_black);
        s = Trace{};
    }
}

bool NetplayArrivalHold() {
    COOP_LOCAL_FN(log) static std::int64_t began = -1, linked = -1;
    COOP_LOCAL_FN(log) static double       log_ms_from = 0.0; // coop-small1b: the game thread's log writes at the black's start (QaLogTotals)
    COOP_LOCAL_FN(log) static long long    log_lines_from = 0;
    const bool          hold = ArrivalHoldNow();

    if (hold && began < 0) {
        began = NowMs();
        QaLogTotals(&log_ms_from, &log_lines_from);
    }
    // coop-pt1111l: DC_NETPLAY_MUTATE=black_polled_link (twin, x-town-stayermenu-herevent~polled) reads the link as these calls
    // see it, as before fcda4155; a test copy that draws nothing (DC_QA_NO_DRAW) made none of them in the black then, so the
    // link went unseen ("catching up" 0 ms, no phases line). efa20fb4 (coop-pilot) has its every tick ask the hold as a drawn
    // copy does, so the polled link now came within a tick of the stamped one and the twin passed. Under the twin a no-draw
    // copy's calls see no link, as before that: it fails on its own check again.
    if (hold && linked < 0 && g_link.up && !(NetplayMutated("black_polled_link") && NetplayTestNoDraw())) {
        linked = NowMs();
    }
    if (!hold && began >= 0) {
        const std::int64_t now = NowMs();
        // coop-offthread: the link as stamped where it came (a catch-up's frames call this no more); DC_NETPLAY_MUTATE=black_polled_link
        // (twin): as this call saw it alone, as before (the catching up read 0 ms).
        auto               in_black = [&](std::int64_t at) { return at >= began && at <= now ? at : (std::int64_t) -1; };
        const std::int64_t link = NetplayMutated("black_polled_link") ? linked : in_black(g_arrival.link);

        std::fprintf(stderr, "netplay: arrival black %lld ms (%lld ms before the link, %lld ms catching up) [t %lld]\n", (long long) (now - began),
                     (long long) ((link < 0 ? now : link) - began), (long long) (link < 0 ? 0 : now - link), LogMs());
        // coop-offthread: and its phases, each edge on this copy's clock (-1: none in this black): x-town-stayermenu -HerEvent and
        // w-town-cavereach -Case herevent hold each to its own limit.
        if (link >= 0) {
            const std::int64_t from = in_black(g_arrival.apply_from), to = in_black(g_arrival.apply_to), lock = in_black(g_arrival.lockstep);

            std::fprintf(stderr, "netplay: arrival phases: before the link %lld ms, the state set %lld ms, its apply %lld ms, the catch-up %lld ms, after the lockstep %lld ms\n",
                         (long long) (link - began), (long long) (from >= 0 ? from - link : -1), (long long) (from >= 0 && to >= 0 ? to - from : -1),
                         (long long) (to >= 0 && lock >= 0 ? lock - to : -1), (long long) (lock >= 0 ? now - lock : -1));
        }
        // coop-small1b: what this copy's game thread spent writing its log lines in the black (a test copy's: QaLogTotals)
        double    log_ms = 0.0;
        long long log_lines = 0;

        QaLogTotals(&log_ms, &log_lines);
        if (log_lines > log_lines_from) {
            std::fprintf(stderr, "netplay: arrival log writes: %lld lines, %.1f ms (%.2f ms a line) on the game thread\n", log_lines - log_lines_from,
                         log_ms - log_ms_from, (log_ms - log_ms_from) / (double) (log_lines - log_lines_from));
        }
        began = linked = -1;
    }
    OwnArrivalTrace(hold); // coop-b4arrive
    g_arrival_black = hold; // coop-pt1111h
    return hold;
}

bool NetplayArrivalBlack() {
    return g_arrival_black;
}

NetplayCostTotals NetplayCosts() {
    return g_costs;
}

// coop-small1b: the netplay tick's parts since the last call, the dearest first (those of 5 ms or more), and the game
// thread's log writes (QaLogCost: the lines' own write calls, wherever they were made), for the long-frame line.
std::string NetplayTickPartsSay() {
    auto parts = g_tick_parts.ms;

    g_tick_parts.ms.clear();
    std::sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.second > b.second; });

    std::string out;
    char        piece[128];

    for (const auto &part : parts) {
        if (part.second < 5.0) {
            break;
        }
        std::snprintf(piece, sizeof piece, "%s%s %.0f", out.empty() ? "" : ", ", part.first, part.second);
        out += piece;
    }
    long long    lines = 0;
    const double log_ms = QaLogCost(&lines);

    std::snprintf(piece, sizeof piece, "%slog writes %.0f ms in %lld lines", out.empty() ? "" : "; ", log_ms, lines);
    out += piece;
    return out;
}

// coop-apartfps (Jep's rc1 playtest: 20 ms of "netplay wait" a tick, alone in the mayor's house): the netplay tick's parts over
// a tick-stats window, per tick, the dearest first (those of 0.05 ms a tick or more), for the line after tick-stats' own.
void NetplayTickPart(const char *name) {
    TickPart(name);
}

std::string NetplayTickPartsWindow(long long ticks) {
    auto parts = g_tick_parts.window;

    g_tick_parts.window.clear();
    std::sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.second > b.second; });

    std::string out;
    char        piece[128];

    for (const auto &part : parts) {
        const double each = ticks > 0 ? part.second / (double) ticks : 0.0;

        if (each < 0.05) {
            break;
        }
        std::snprintf(piece, sizeof piece, "%s%s %.2f", out.empty() ? "" : ", ", part.first, each);
        out += piece;
    }
    return out.empty() ? "none of 0.05 ms or more" : out;
}

bool NetplayStayerMerge() {
    return g_link.up && g_link.stayer_merge && (CoopWorldsPairApart() || NetplayNoLockstep()); // (a join from her waiting walk: its catch-up; R1 step 6)
}

// R1 (Jep 11-27): how the lockstep's set at this tick came, from the schedule (MembersHowAt: recorded, summed, alike on every copy), not
// from this copy's catch-up's history. By a catch-up: a pair's J, or a join's command that brought this copy's player in (a star join).
static std::uint8_t HowNow() {
    return g_link.up && CopiesAt(g_link.tick) != 0 ? MembersHowAt(g_link.tick) : 0; // (a lockstep's set; the empty set's is the window's below)
}
// coop-atlamenu, coop-mergeload: a pair's catch-up's ticks that both copies step alike, by the schedule (MembersAlikeFrom): the player whose
// state they step (the sender's), 0 outside such a window.
int NetplayAlikeSource() {
    if (!g_link.up || CopiesAt(g_link.tick) != 0) {
        return 0;
    }
    const std::uint8_t how = MembersHowAt(g_link.tick);

    for (const coop::PlayerNum p : coop::Players()) {
        if (!((how & kHowPair) != 0)) {
            break;
        }
        if ((how & CopyBit(p)) != 0) {
            return p.n(); // (0 none)
        }
    }
    return 0;
}
// The ticks both copies of a link step alike while their worlds are still apart: a pair's catch-up's window, then the lockstep from J
// (coop-soakapart: a catch-up that ends in a worlds merge goes into the lockstep at J still apart, the merge placing at J+1).
// DC_NETPLAY_MUTATE=merge_lockstep_apart (twin): the lockstep's part not, as before.
bool NetplayStepsAlike() {
    if (g_link.up && g_link.joined_at >= 0 && g_link.tick >= g_link.joined_at && !NetplayMutated("merge_lockstep_apart")) {
        return true;
    }
    return NetplayAlikeSource() != 0;
}
bool NetplayTookState() {
    return g_link.up && TakesState();
}
bool NetplaySetByCatchup() {
    const std::uint8_t how = HowNow();

    return (how & kHowPair) != 0 || (g_link.player.has() && (how & CopyBit(g_link.player.get())) != 0);
}
bool NetplaySetByMyJoin() {
    return g_link.player.has() && (HowNow() & CopyBit(g_link.player.get())) != 0;
}
// A running lockstep without this copy's player at this tick (its set not empty): the group's schedule this copy took with the group's
// state set (a star join, or a player back into its group), its own join's command still to come at J - 1.
bool NetplayJoinsRunningSet() {
    const std::uint8_t copies = g_link.up ? CopiesAt(g_link.tick) : 0;

    return copies != 0 && g_link.player.has() && (copies & CopyBit(g_link.player.get())) == 0;
}
bool NetplayLinkedBySnapshot() {
    const std::uint8_t how = HowNow();

    // (a star join always goes by the group's state set)
    return ((how & kHowPair) != 0 && (how & kHowSnap) != 0) || NetplaySetByMyJoin();
}

bool NetplayCatchupBuildingDoor(char *name, int name_size, int *entrance, int *jump, int *start_event) {
    if (!TakesState() || !g_catch.active || !g_solo.left || g_solo.on || g_link.state_due || g_building_started || g_catch.building_door ||
        CheckpointBuilding(g_solo.checkpoint) <= 0) {
        return false;
    }

    ResyncHeader header;

    std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);

    if (MapNo != header.map_no) {
        return false;
    }

    g_catch.building_door = true;
    std::snprintf(name, (std::size_t) name_size, "%s", header.building_name);
    *entrance = header.building_entrance;
    *jump = header.building_jump;
    *start_event = header.building_start_event;
    std::fprintf(stderr, "catchup: in by the host's door to building %s (entrance %d, jump %d, event %d)\n", name, *entrance, *jump, *start_event);
    return true;
}

void NetplayGoToFloor(int map, int floor) {
    // As a floor-start checkpoint's copy goes (NetplayModeEnded): out of this mode mid-frame, wherever it is, into the dungeon's
    // entrance and from there straight onto the floor (GameTakeJumpFloor), not its floor menu.
    selectMapNo = map;
    g_link.restart_map = 200 + map;
    g_link.restart_floor = floor;
    g_link.restart_own = true;
    std::fprintf(stderr, "netplay: this copy goes onto dungeon %d floor %d (from mode %d map %d)\n", map, floor + 1, (int) mode, (int) MapNo);
    std::fflush(stderr);
}

// coop-gateflow: this copy back to a town from a dungeon's floor menu (its Circle there), out of the mode as a resync leaves.
void NetplayGoToTown(int map) {
    g_link.restart_map = map;
    g_link.restart_floor = -1;
    g_link.restart_own = true;
    std::fprintf(stderr, "netplay: this copy goes back to town map %d (from mode %d dungeon %d)\n", map, (int) mode, (int) selectMapNo);
    std::fflush(stderr);
}

bool NetplayRestartWasOwn() {
    return g_link.restart_took_own;
}

bool NetplayRestartDue() {
    return g_link.restart_map >= 0 || g_ending_due;
}

int NetplayTakeRestartFloor() {
    const int floor = g_link.restart_floor;

    g_link.restart_floor = -1;
    if (floor >= 0) {
        // coop-floorsnap: the host's SaveData again, here at the floor's entry, before any of the floor's scripts run. A
        // joiner from the title or a town came into the dungeon through the game's own entry, which starts the dungeon's
        // status afresh (UserStatus->Init: the floors' first-visit flags among it); the floor's system script reads those
        // flags as it starts, so with the host's save put back only at the build (_SET_RANDOM_MAP, an opcode of that
        // script) the floor's opening scene still ran on the joiner alone (n-debug-start-floor: at the replay's tick 0
        // the joiner had a script under way, CScript, the message and event managers live, and RandTbl parted).
        // coop-floorjoin2: when the host's state set follows (a snapshot join: everything this copy plays before tick S goes
        // at the apply), the floor's opening scene is marked seen here too, so the landing goes straight to play and the
        // apply finds no scene under way. (x-floor-join -Case late, 2026-10-25: the host's checkpoint already carried the
        // cave's flag, set as its floor's script began, before its "go dungeon"; this guards a scene whose flag comes
        // later.) DC_NETPLAY_MUTATE=replay_floor_scene (the twin) leaves it.
        if (g_snap.expected && selectMapNo >= 0 && !NetplayMutated("replay_floor_scene")) {
            std::fprintf(stderr, "catchup: entering floor %d for a snapshot join: its opening scene is marked seen (%d flags set; the host's state set follows)\n",
                         floor + 1, MarkFloorScenesSeen(selectMapNo, floor));
        }
        return floor;
    }

    // coop-floorjoin2 (Jep's 2026-10-25 playtest, note 36: "P2 joined B1 after Toan did and had to watch the cutscene again
    // even though P1 had finished it"): player 2's copy, apart, at the entrance of the dungeon the host is in. A pick of his
    // floor merges by his snapshot as soon as both copies see each other there, and throws her build of the floor away, yet
    // the floor's own opening scene (the cave's floor 1: game flag 103, set as script 100 begins; the flags are not shared
    // while apart) played first, from start to end, before the merge could form (x-floor-join -Case late's first runs: the
    // scene ran on her build, the merge came after it). The scenes of his floor and the floors before it (he is past them)
    // are marked seen here, before the floor's system script reads the flags: her build goes straight to play, and the
    // merge forms at once. DC_NETPLAY_MUTATE=replay_floor_scene (the twin): the scene, as before.
    // coop-cutscenejoin: or his floor whose opening scene he plays now (her arrival there waits for it: CoopWorldsHoldFloorStart).
    const int peer_on = selectMapNo >= 0 ? CoopWorldsPeerFloorIn(selectMapNo) : -1;
    const int peer_floor = peer_on >= 0 ? peer_on : CoopWorldsPeerOpeningFloor();

    if (peer_floor >= 0 && NetplayJoins() && CoopWorldsPairApart() && NetplaySnapshotAvailable() && !NetplayMutated("replay_floor_scene")) {
        // coop-floorscene2 test hook (DC_NETPLAY_TEST_UNSEE=F, x-floor-join -Case late): her copy has not seen game flag F's
        // scene (cleared here, on her copy alone), so the marks below set it, as in Jep's run (his floor 3's scene she had not
        // seen): whether that mark reaches his copy is the test.
        if (static const int unsee = TestEnvInt("DC_NETPLAY_TEST_UNSEE", -1); unsee >= 0 && SaveData != nullptr) {
            CoopWorldsLocalFlags(true);
            SaveData->SetGameFlag(unsee, 0);
            CoopWorldsLocalFlags(false);
            std::fprintf(stderr, "catchup: test: game flag %d cleared on this copy alone\n", unsee);
        }
        std::fprintf(stderr, "catchup: at the entrance with the host on floor %d: the opening scenes up to it are marked seen (%d flags set; a pick of his floor merges by his snapshot)\n",
                     peer_floor + 1, MarkFloorScenesSeen(selectMapNo, peer_floor));
    }

    // Test hook (DC_NETPLAY_TEST_PICK_FLOOR=N, 1 up; w-floor-pick): player 2's copy, apart, picks floor N at the entrance
    // window once, as a player's choice would.
    static const int pick = TestEnvInt("DC_NETPLAY_TEST_PICK_FLOOR", 0);
    COOP_LOCAL_FN(test) static bool      picked = false;
    COOP_TEST_JOB_RESET(picked, false, "job_hook_kept"); // (coop-warmreset, WS7: once a job on a warm pair)

    if (pick > 0 && !picked && NetplayJoins() && CoopWorldsPairApart()) {
        picked = true;
        std::fprintf(stderr, "catchup: test: player 2 picks floor %d at the entrance\n", pick);
        // coop-startjoin (DC_NETPLAY_TEST_PICK_SEEN=1, x-floor-join -StartJoin): as a floor she has been on before, so her
        // floor starts at once with its arrival alone (a first visit's scene comes before the floor starts).
        if (TestEnvInt("DC_NETPLAY_TEST_PICK_SEEN", 0) != 0) {
            std::fprintf(stderr, "catchup: test: floor %d's first visit marked done (%d flags set)\n", pick, MarkFloorScenesSeen(selectMapNo, pick - 1));
        }
        return pick - 1;
    }
    return -1;
}

// coop-mergetime: milliseconds since this copy last held a resync's state, -1 before any (the area card's log line).
long long NetplayResyncAgeMs() {
    if (g_link.resynced_clock == std::chrono::steady_clock::time_point{}) {
        return -1;
    }

    return (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_link.resynced_clock).count();
}

bool NetplayJoinLoaded() {
    return g_joinload.loaded;
}

bool NetplayTakeRestart(int &next_map) {
    // coop-savelocal test hook (DC_COOP_TEST_ENDING_AT=N): at link tick N, linked and playing (a town or a dungeon), this copy's
    // game reaches the ending as the last scene's jump takes it (NextMapNo 1000), once.
    if (static const int ending_at = TestEnvInt("DC_COOP_TEST_ENDING_AT", -1); ending_at >= 0 && !g_ending_taken && !g_ending_due && g_link.up &&
                                                                              g_link.tick >= ending_at && (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON)) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done) {
            done = true;
            g_ending_due = true;
            std::fprintf(stderr, "netplay: test: the ending at link tick %lld (DC_COOP_TEST_ENDING_AT)\n", (long long) g_link.tick);
        }
    }
    // coop-apartending test hook (DC_COOP_TEST_ENDING_ON=regex[>>regex...]): once, on the first tick after this copy's log has said those
    // lines, playing (a town or a dungeon), linked or apart, this copy's game reaches the ending as DC_COOP_TEST_ENDING_AT's does.
    if (static const char *ending_on = TestEnv("DC_COOP_TEST_ENDING_ON"); ending_on != nullptr && ending_on[0] != '\0' && !g_ending_taken && !g_ending_due) {
        COOP_LOCAL_FN(test) static int  event = CoopLogEventAdd(ending_on);
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done && (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON) && CoopLogEventSeen(event)) {
            done = true;
            g_ending_due = true;
            std::fprintf(stderr, "netplay: test: the ending on its lines (DC_COOP_TEST_ENDING_ON), %s\n", g_link.up ? "linked" : "apart");
        }
    }
    if (g_ending_due) { // coop-savelocal: the host's ending heard (Close)
        g_ending_due = false;
        if (!g_ending_taken) {
            next_map = 1000;
            std::fprintf(stderr, "netplay: ending: this copy leaves mode %d for its own ending save screen (map 1000)\n", (int) mode);
            return true;
        }
    }
    if (g_link.restart_map < 0) {
        return false;
    }

    next_map = (int) g_link.restart_map;
    g_link.restart_map = -1;
    g_link.restart_took_own = g_link.restart_own;
    g_link.restart_own = false;
    // coop-joinload: a joiner's load in, as retail's title Load does (GameApplyLoopResult's Load): no map before it (OldMapNo -1),
    // the town's own start event (StartEventNo -1: event 128), the town's menu as a load opens it. The joiner is at its title.
    if (g_joinload.jump_due) {
        g_joinload.jump_due = false;
        MapNo = -1;
        StartEventNo = -1;
        main_select_menu_no = 1;
        std::snprintf(main_select_param, sizeof main_select_param, "%s", "e01");
        std::fprintf(stderr, "joinload: town map %d loads as a save load (its start event 128)\n", next_map);
    }
    // coop-houseblack (Jep's 2026-11-04 pack 8 playtest): a restart from a dungeon to a town (coop-gateflow's Circle at the floor
    // menu, mid the gate's script) left gameTask at GAME_TASK_SCRIPT_RUN in the town for good, and every town check that asks
    // for play (the merge's quiet frame, its landing, the place checkpoint) refused: black for good at the next merge. The
    // dungeon's task is play again as the dungeon is left; its next floor sets its own. DC_NETPLAY_MUTATE=town_task_kept
    // (twin, x-gate-flow-back-p1~town_task_kept): it stays, as before.
    if (mode == GAME_MODE_DUNGEON && next_map >= 0 && next_map < 200 && !CoopPlainPlay() && !NetplayMutated("town_task_kept")) {
        std::fprintf(stderr, "netplay: back to town map %d from a dungeon: its task %#x is play again\n", next_map, (unsigned) gameTask);
        gameTask = GAME_TASK_PLAY;
    }
    return true;
}

// coop-cand58: netplay's own threads stopped and joined, in one order, before the game's teardown (main, as RunGame returns):
// Keepalive, the piece sender, a SnapJob still packing (waited for, up to 10 s), the catch-up receiver, the STUN asker and the
// exe hasher. Once; the atexit calls it again for an exit that skipped main's.
void NetplayStopThreads() {
    COOP_LOCAL_FN(own) static bool done = false;

    if (done) {
        return;
    }
    done = true;
    g_exit_past = true;
    if (NetplayMutated("exit_threads_run")) {
        std::fprintf(stderr, "netplay: test: the exit leaves netplay's threads running (exit_threads_run)\n");
    } else {
        g_exit_stop = true;
        std::string stopped;
        const auto  say = [&stopped](const char *name) { stopped += (stopped.empty() ? "" : ", ") + std::string(name); };

        {
            std::lock_guard<std::mutex> hold(g_keepalive_lock); // (no wake lost between its check and its wait)
        }
        g_keepalive_wake.notify_all();
        if (g_keepalive_thread.joinable()) {
            g_keepalive_thread.join();
            say("keepalive");
        }
        if (PieceSends().Stop()) {
            say("piece sender");
        }
        if (g_snap_threads.load() > 0) {
            for (int i = 0; i < 2000 && g_snap_threads.load() > 0; i++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            say(g_snap_threads.load() > 0 ? "state-set packer (STILL RUNNING after 10 s)" : "state-set packer");
        }
        if (CatchReceiverOn()) {
            CatchReceiverStopAtExit();
            say("catch-up receiver");
        }
        if (NetSocketStunStop()) {
            say("STUN asker");
        }
        if (NetSocketReaderStop()) {
            say("socket reader"); // coop-relaythread
        }
        if (NetplayHelloStop()) {
            say("exe hasher");
        }
        if (PartnerLogStop()) {
            say("partner log writer");
        }
        SayRegCost("at exit"); // coop-desyncreg (its cost a check, for the 3+3 bar)
        if (DesyncFilesStop()) {
            say("desync file writer");
        }
        std::fprintf(stderr, "netplay: exit: netplay's threads stopped and joined before the teardown: %s\n", stopped.empty() ? "none ran" : stopped.c_str());
    }
    // coop-exitcrash: the GL driver pinned before the teardown frees the GL library (coop_crashlog.cpp CoopPinGlDriver: its own thread ran on
    // in it once unloaded). DC_NETPLAY_MUTATE=gl_driver_unpinned (twin): not pinned, as before.
    if (NetplayMutated("gl_driver_unpinned")) {
        std::fprintf(stderr, "netplay: exit: the GL driver left unpinned (gl_driver_unpinned)\n");
    } else {
        std::fprintf(stderr, "netplay: exit: the GL driver pinned before the teardown: %s\n", CoopPinGlDriver().c_str());
    }
    std::fflush(stderr);
    static const int hold_ms = TestEnvInt("DC_NETPLAY_TEST_EXIT_HOLD_MS", 0);

    if (hold_ms > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(hold_ms));
    }
}

// coop-cand58 (tests, DC_NETPLAY_TEST_EXIT_HOLD_MS): the sends netplay's threads made after NetplayStopThreads.
void NetplayExitSaySends() {
    static const int hold_ms = TestEnvInt("DC_NETPLAY_TEST_EXIT_HOLD_MS", 0);

    if (hold_ms > 0) {
        std::fprintf(stderr, "netplay: exit: sends from netplay's threads after the stop: %d\n", g_exit_sends.load());
        std::fflush(stderr);
    }
}

bool NetplayOwnsPads() {
    return Settings().netplay != 0 && (!g_link.started || g_link.up || g_solo.on);
}

// coop-nopads (12-06): a copy the test harness starts (dcq gives every copy DC_QA_STOP_FILE; a player's launcher, playtests too,
// never does) reaches none of this PC's controllers, whoever plays on it: every SDL driver of a real device is off, so only the
// copy's own virtual pads (coop_vpad, the test hooks: the tests' feed) exist, and a device no driver sees is never opened,
// initialized, rumbled or lit. Done at load, before main: on Windows the entry is the port's wmain, which never calls
// NetplayPadHints (that runs from main only), so a hint there never reached a Windows copy. Each driver is off twice: in the
// environment (read whenever SDL starts its drivers, even after an SDL_Quit drops the hints) and as an override hint (no later
// hint turns it back on). DC_NETPLAY_MUTATE=real_pads (the twin): the drivers stay as a player's.
static bool TestCopyPadsOff() {
    if (TestEnv("DC_QA_STOP_FILE") == nullptr || NetplayMutated("real_pads")) {
        return false;
    }
    for (const char *driver : {SDL_HINT_JOYSTICK_HIDAPI, SDL_HINT_JOYSTICK_RAWINPUT, SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_GAMEINPUT,
                               SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_XINPUT_ENABLED}) {
        SDL_setenv_unsafe(driver, "0", 1);
        SDL_SetHintWithPriority(driver, "0", SDL_HINT_OVERRIDE);
    }
    std::fprintf(stderr, "nopads: test copy: every real controller driver off (hidapi, rawinput, wgi, gameinput, directinput, xinput): "
                         "virtual pads only\n");
    return true;
}
static const bool g_test_copy_pads_off = TestCopyPadsOff();
COOP_LOCAL(g_test_copy_pads_off, "a test's hook or line (this copy's)");

// coop-rawhid (12-07): from dc::app::Run, which every entry reaches (main, Windows' wmain, Android's SDL_main, Switch), before SDL
// starts. It ran from main only, and Windows enters through wmain, so a Windows copy started without the launcher's variables
// (the game's exe on its own, a playtest launcher) read Xbox pads over XInput, which Steam's Spacewar hides. main_entry: main's own
// call, which sets nothing now; DC_NETPLAY_MUTATE=pad_hints_main_only (the twin): only main's call sets them, as before.
void NetplayPadHints(bool main_entry) {
    if (main_entry != NetplayMutated("pad_hints_main_only")) {
        return;
    }
    // Every copy, single player too (Jep, 2026-10-21): the one client may go online from its title.
    if (NetplayMutated("xinput_pads")) {
        std::fprintf(stderr, "netplay: pad hints: none (xinput_pads): SDL's own drivers\n");
        return;
    }

    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX_ONE, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "1");
    const char *hid = SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX), *one = SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX_ONE),
               *raw = SDL_GetHint(SDL_HINT_JOYSTICK_RAWINPUT);
    std::fprintf(stderr, "netplay: pad hints: Xbox pads over raw HID before SDL starts (hidapi_xbox=%s hidapi_xbox_one=%s rawinput=%s)\n",
                 hid != nullptr ? hid : "default", one != nullptr ? one : "default", raw != nullptr ? raw : "default");
}

// sixlint: its definition
LinkRole NetplayRole() {
    return static_cast<LinkRole>(Settings().netplay); // (one client's 3 before its pick is neither role, as before)
}

int NetplayOwnPlayer() {
    return g_link.player.has() ? g_link.player.n() : Settings().netplay;
}

bool NetplayHosts() {
    return Settings().netplay == 1;
}

bool NetplayJoins() {
    return Settings().netplay == 2;
}

bool NetplayConfigured() {
    return Settings().netplay != 0;
}
namespace netplay_internal {

AddressEntry g_entry;
COOP_LOCAL(g_entry, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
dc::platform::Config g_shared{};               // the shared keys as every copy runs them (the rest of it unused)
COOP_LOCAL(g_shared, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
std::vector<NatLater> g_nat_later;
COOP_LOCAL(g_nat_later, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-six5 U6 (Jep 11-22, his A): a notice about player (a join, a leave, an area's), while it lasts: its words and its fade (its last
// second), for that player's party row. False when none is, or the rows are off (the top left draws it, as before).
bool NetplayRowNotice(coop::MaybePlayer player, std::string *text, float *fade) {
    const auto now = std::chrono::steady_clock::now();

    if (player.none() || coop::PlayerFromWire(g_notice.player) != player || g_notice.text.empty() || now >= g_notice.until || NetplayMutated("no_notice") ||
        NetplayMutated("notice_top_left") || !coop::PartyRowsOn()) {
        return false;
    }
    *text = g_notice.row.empty() || NetplayMutated("row_notice_sentence") ? g_notice.text : g_notice.row; // (twin: the sentence, as before)
    *fade = std::min(1.0f, (float) std::chrono::duration_cast<std::chrono::milliseconds>(g_notice.until - now).count() / 1000.0f);
    return true;
}

int NetplayRowNoticePlayer() {
    std::string text;
    float       fade = 0.0f;

    return NetplayRowNotice(coop::PlayerFromWire(g_notice.player), &text, &fade) ? g_notice.player : 0;
}

void NetplayDrawNotice() {
    auto now = std::chrono::steady_clock::now();

    // coop-ingamelobby: under the lobby's screen the notice is held, not drawn: its clock stands (until moves on with the time hidden),
    // so it shows its time after the lobby closes, unless a newer one took its place. (coop-noticefix: a party row's notice too, held
    // here before the row's way below: since U6 the hold sat after it, so a row's notice ran out under the screen. And a held notice's
    // time is given back before its end is read: one hidden past its end came back gone. DC_NETPLAY_MUTATE=row_notice_runs_hidden
    // (twin): a row's notice not held, as since U6.)
    // coop-noticepause (coop-partyanchor hid the rows under this player's own game UI, its Triangle menu, a shop, a talk, while the notice's
    // clock ran: a notice held under the lobby's screen ran out under the menu it closed back to, unseen): a row's notice stands whenever its
    // row is hidden, for any reason: under the lobby's screen and under the own game UI alike. DC_NETPLAY_MUTATE=notice_runs_under_ui (twin):
    // it runs under the own UI, as since coop-partyanchor.
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point hidden_at{};
    COOP_LOCAL_FN(own) static bool                                  held_row = false, held_lobby = false;
    const bool held = hidden_at != std::chrono::steady_clock::time_point{};

    if (g_notice.text.empty() || (!held && now >= g_notice.until) || NetplayMutated("no_notice")) {
        return;
    }
    std::string row_text;
    float       row_fade = 0.0f;
    bool        row = held ? held_row : NetplayRowNotice(coop::PlayerFromWire(g_notice.player), &row_text, &row_fade);
    const bool  under_lobby = !(row && NetplayMutated("row_notice_runs_hidden")) && coop::lobby::PlayingHidesHud("the notice");
    const bool  under_ui = !under_lobby && row && coop::PartyRowsOn() && coop::PartyRowsHiddenByUi() && !NetplayMutated("notice_runs_under_ui");

    if (under_lobby || under_ui) {
        if (!held) {
            hidden_at = now;
            held_row = row;
            held_lobby = false;
        }
        if (under_ui && !held_lobby) {
            COOP_LOCAL_FN(log) static std::string said;
            if (said != g_notice.text) {
                said = g_notice.text;
                std::fprintf(stderr, "netplay: notice held: player %d's party row hidden under this player's game UI: %s\n", g_notice.player, g_notice.text.c_str());
            }
        }
        held_lobby = held_lobby || under_lobby;
        return;
    }
    if (coop::lobby::PlayingActive()) { // (only the twin's way here: drawn while the screen is up, said once a notice)
        COOP_LOCAL_FN(log) static std::string said;
        if (said != g_notice.text) {
            said = g_notice.text;
            std::fprintf(stderr, "netplay: notice drawn over the lobby's screen: %s\n", g_notice.text.c_str());
        }
    }
    if (hidden_at != std::chrono::steady_clock::time_point{}) {
        g_notice.until += now - hidden_at;
        hidden_at = {};
        std::fprintf(stderr, held_lobby ? "netplay: notice held under the lobby's screen, shown again: %s\n"
                                        : "netplay: notice held while its party row was hidden under this player's game UI, shown again: %s\n",
                     g_notice.text.c_str());
        row = NetplayRowNotice(coop::PlayerFromWire(g_notice.player), &row_text, &row_fade); // (its end moved on: read again)
    }
    if (now >= g_notice.until) {
        return;
    }
    // coop-six5 U6 (Jep's A): a notice about a player goes in that player's party row (DrawPartyRows), nothing at the top left over the
    // own status. DC_NETPLAY_MUTATE=notice_top_left (twin): the top left, as before.
    if (row) {
        COOP_LOCAL_FN(log) static std::string said;

        if (said != g_notice.text) {
            said = g_notice.text;
            std::fprintf(stderr, "netplay: notice in player %d's party row, none at the top left: %s\n", g_notice.player, g_notice.text.c_str());
        }
        return;
    }

    // The game's own lettering (not the status font), white with its dark edge, fading over the last second.
    float              left_ms = (float) std::chrono::duration_cast<std::chrono::milliseconds>(g_notice.until - now).count();
    float              fade = std::min(1.0f, left_ms / 1000.0f);
    dc::text::caption::LineStyle  style;
    dc::text::caption::LineBounds bounds;

    style.edge_width = 1.5f;
    // Measured off the screen: a fade of 0 draws the lettering black, not unseen (it showed as a black copy in the middle).
    // (DC_NETPLAY_MUTATE=notice_measure_seen: measured at 320, as before: the test's twin.)
    const float measure = NetplayMutated("notice_measure_seen") ? 320.0f : -1000.0f;

    // coop-areanotice: a player's notice with its member's face (the ready box's, quickchara) at the line's left, the size of the
    // lettering's line, and the name after it; the face fades with the line. The words-only line where the face will not draw.
    constexpr int      kFace = 18;
    const bool         face = g_notice.face >= 0 && !g_notice.after_face.empty() &&
                              CoopDrawHudFaceFaded(g_notice.face, 24, 10, kFace, (int) (0x80 * fade));
    const std::string &line = face ? g_notice.after_face : g_notice.text;
    const float        left = face ? 24.0f + kFace + 5.0f : 24.0f;

    dc::text::caption::DrawLine(line, measure, 14.0f, 12.0f, 1.0f, 600.0f, style, 0.0f, 1.0f, &bounds);
    float centre = left + (measure - bounds.left);
    dc::text::caption::DrawLine(line, centre, 14.0f, 12.0f, 1.0f, 600.0f, style, fade, 1.0f, nullptr);

    if (!g_notice.drawn) {
        g_notice.drawn = true;
        if (face) {
            std::fprintf(stderr, "netplay: notice drawn: [face %d] %s\n", g_notice.face, line.c_str());
        } else {
            std::fprintf(stderr, "netplay: notice drawn: %s\n", line.c_str());
        }
    }
    // Test hook (DC_NETPLAY_TEST_NOTICE_SHOT=DIR): a player's notice's 40th drawn frame written to DIR/notice.png (in-process), once.
    COOP_LOCAL_FN(own) static int face_frames = 0;

    if (static const char *const shot = TestEnv("DC_NETPLAY_TEST_NOTICE_SHOT"); shot != nullptr && g_notice.face >= 0 && ++face_frames == 40) {
        COOP_LOCAL_FN(test) static char path[512];

        std::snprintf(path, sizeof path, "%s/notice.png", shot);
        NetplayTestShot(path);
    }
}

const char *NetplayStatus(bool &desync) {
    desync = g_link.desync_tick >= 0;
    return g_link.status;
}

// coop-relayfreeze: player 1 and the one player with him part (either of them going) while he relays a group in another place: his link closed, and
// that group, whose pads all come through him, stood for good. He plays on alone with his link up, as when he leaves a group of two or more
// (NetplayStarHostLeaves); the other's own link ends at its own split. DC_NETPLAY_MUTATE=apart_ends_relay (twin): his link closes, as before.
static bool HostApartRelaying(const char *why) {
    const std::uint8_t others = (std::uint8_t) (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost));

    if (!g_link.player.host() || g_link.hostless == 0 || NetplayMutated("apart_ends_relay")) {
        return false;
    }
    StarJoinsRestartForHostLeave("went apart from its lockstep");
    // (his inputs up to the split, which the other may yet lack: given twice, as at a link's end below)
    for (int round = 0; round < 2; round++) {
        for (std::int64_t newest = g_link.newest; newest >= 0 && newest > g_link.tick - g_link.delay - kResend; newest -= kResend) {
            Send(newest, nullptr);
        }
    }
    CommandsEnd(false);
    g_link.star_left |= others;
    g_link.hostless_back_at = -1;
    MembersChange(CopyBit(coop::kHost), g_link.tick);
    g_test_split_tick = g_link.tick;
    std::fprintf(stderr, "netplay: star: this copy (player 1) is apart from the copies %02x (%s): it plays on alone from tick %lld, linked, relaying the "
                         "group %02x\n", (unsigned) others, why, (long long) g_link.tick, (unsigned) g_link.hostless);
    return true;
}

// coop-worlds: the copies go apart (the link's Leave first, so the other copy hears at once).
void NetplayGoApart(const char *why, int mover) {
    if (!g_link.up || HostApartRelaying(why)) {
        return;
    }
    // coop-six6 (C3, the floor rejoin): the host going apart from its lockstep (its own split, or a way out that took the whole group apart)
    // leaves every other player of it apart from the host (star_left, as a split that takes one player out marks it): when the host links
    // again with one of them (a fresh link, a merge on the next floor) the others are still players apart from its group, their presence
    // and progress the host's to hear and its to them, and their Hellos back rejoins (StarBack) once in the group's place. Unmarked, the
    // host read player 3's Hello on the next floor as a new player's join, stopped its presence to it while serving that join, and player
    // 3's copy, never hearing the host, held the link back: the join was given up every 30 s. DC_NETPLAY_MUTATE=star_left_forgotten (twin).
    if (g_link.player.host() && !NetplayMutated("star_left_forgotten")) {
        const std::uint8_t others = (std::uint8_t) (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost));

        if ((others & ~PairCopies()) != 0) { // (a lockstep of the pair alone: as before; G4: the pair partner at any number)
            g_link.star_left |= others;
            std::fprintf(stderr, "netplay: star: this host goes apart from its lockstep (copies %02x): every other player of it is apart from the host's "
                                 "group, taken back when in its place (star_left %02x)\n",
                         (unsigned) CopiesAt(g_link.tick), (unsigned) g_link.star_left);
        }
    }
    // coop-replayown (G11's class, test_groups' pair split row: player 2's door inside player 3's catch-up of the pair): a split that leaves no
    // group of two behind (NetplayStarLeaverOut) takes every copy apart, the host's too, and a star join still catching up had its recording
    // and replay of the pair's lockstep up to here: its replay made the split as the host did and went apart itself (its own player's apart
    // rules, not the host's, and its own link closed), alone for good. Given up here, as the host's leave from a group of joiners gives it up
    // (StarJoinsRestartForHostLeave): its next Hello is a fresh join to this copy where it is. DC_NETPLAY_MUTATE=join_kept_through_host_apart
    // (twin): the join goes on, as before.
    if (g_link.player.host() && !NetplayMutated("join_kept_through_host_apart")) {
        StarJoinsRestartForHostLeave("went apart from its lockstep");
    }
    // (the guard: a joiner's replay never goes apart itself, its sender's split giving its join up first; said if one ever does: once a
    // link, its close below takes the link down)
    // coop-replayguard: a LINT line, as the scope's (coop_core.cpp, R3 S11): under the test harness (DC_QA_STOP_FILE, every dcq copy) it is an
    // assertion's, so dcq's CRASH pattern makes whatever row hits it red; the shipped exe says it plain.
    if (g_catch.active && g_solo.replay) {
        std::fprintf(stderr, "%snetplay: LINT: REPLAY APART: this copy (player %d) goes apart inside its catch-up's replay (%s) at link tick %lld: its own "
                             "player's apart rules would step its sender's world\n",
                     TestEnv("DC_QA_STOP_FILE") != nullptr ? "assertion failed: " : "", g_link.player.n(), why, (long long) g_link.tick);
    }
    g_apart_mover = coop::PlayerFromWire(mover);
    NetSessionTo(NetSession::Apart, why); // coop-session

    char text[128];

    // coop-leaverace: this copy's inputs the other copy may lack for the ticks up to the split (it plays on to it, and
    // this copy sends nothing more): every one given, twice, a packet's kResend at a time.
    g_linger = Linger{};
    if (!g_catch.active && !NetplayMutated("close_on_leave")) {
        const bool keep = !NetplayMutated("leave_blind");

        for (int round = 0; round < 2; round++) {
            for (std::int64_t newest = g_link.newest; newest >= 0 && newest > g_link.tick - g_link.delay - kResend && g_link.newest - newest < kRing;
                 newest -= kResend) {
                Packet kept{};

                Send(newest, &kept);
                if (keep && round == 0 && kept.magic == kMagic) {
                    g_linger.packets.push_back(kept);
                }
            }
        }
        if (keep && !g_linger.packets.empty()) {
            g_linger.peer_session = LinkPeer().peer_hello.session;
            g_linger.split = g_link.tick;
            g_linger.leave = Busy{kLeaveMagic, (std::uint32_t) g_link.player.n(), g_link.session, kCatchBit | (std::uint32_t) g_link.tick};
            g_linger.until = std::chrono::steady_clock::now() + std::chrono::milliseconds(2 * kWaitMs);
        }

        // The host just after a catch-up join: the last blob (J, the joiner's way to the split) held first, for up to
        // kLeaveBlobWaitMs; on a link that lost none of it this returns at once.
        constexpr int kLeaveBlobWaitMs = 1000;
        const auto    began = std::chrono::steady_clock::now();

        while (SendsState() && !g_catch.out.empty() && g_catch.join_tick >= 0 && !CatchOutHeld() &&
               std::chrono::steady_clock::now() - began < std::chrono::milliseconds(kLeaveBlobWaitMs)) {
            CatchSend();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            Receive();
        }
    }

    SayLeaving(g_link.tick);
    std::snprintf(text, sizeof text, "went apart (%s)", why);
    Close(text);
}

bool NetplayPeerQuit() {
    return LinkPeer().peer_left;
}

bool NetplayPeerClosed() {
    return LinkPeer().peer_left && !LinkPeer().peer_ended && !LinkPeer().peer_ending;
}

// coop-quittitle: netplay.hpp.
bool NetplaySessionOpen() {
    return g_link.started && Settings().netplay != 0;
}

static void EndSessionHere(bool ending);

bool NetplayTakeQuitToTitle() {
    if (!g_quit_title) {
        return false;
    }
    g_quit_title = false;
    EndSessionHere(false);
    return true;
}

// coop-savelocal (Jep 11-20, rule 3): retail's ending (NextMapNo 1000: the ending save screen, SAVE_MENU_MODE_ENDING, then the
// main menu by GAME_MODE_MENU, which a game without debug mode turns into the attract movie and the title). A session ends
// there, on every copy that reaches it: a seat window on the host's PC (Local's player 2, a Multi or Split screen seat) closes,
// and the host's window is his alone again (the host's teardown also closes the seat windows it started, NetplayLocalCloseWindows);
// the host saves the clear on his own screen; an online player's copy (its own PC) ends its link and shows its own ending save
// screen, of its own saves (coop-savelocal), then its own title. The host's Leave says so (kLeaveEnding), so a copy that has not
// reached the ending on the same tick goes to its own (Close, NetplayTakeRestart). Alone (no session): retail's, untouched.
// DC_NETPLAY_MUTATE=ending_kept_linked (twin): nothing ends, as before.
void NetplayEndingReached() {
    if (g_ending_taken) {
        return;
    }
    g_ending_due = false;
    const bool session = g_link.up || NetplaySessionOpen() || NetSessionNow() == NetSession::Apart || NetSessionNow() == NetSession::Dropped;

    if (!session || NetplayMutated("ending_kept_linked")) {
        std::fprintf(stderr, "netplay: ending: this copy reached the ending save screen (map 1000) %s\n", session ? "with its session kept (twin)" : "alone (no session)");
        std::fflush(stderr);
        return;
    }
    g_ending_taken = true;
    const int player = g_link.player.has() ? g_link.player.n() : 1;
    {
        std::error_code error;
        g_ending_state_was = std::filesystem::last_write_time(dc::save::SaveStatePath(), error);
    }

    if (NetplaySeatWindow()) {
        std::fprintf(stderr, "netplay: ending: this copy (player %d) is a seat window on the host's PC: it closes, the host saves the clear on his screen\n",
                     player);
        std::fflush(stderr);
        std::fflush(stdout);
        SayLeaving();
        // coop-splitending (the developer, 11-20: the split window falls back to one view at the ending): a split screen pane's copy
        // closes as a quit closes it (SplitViewQuits: its pane leaves the window first, so the window lays out again without it and
        // never shows it dropped; then the main loop's own end, never an exit from inside the frame); the host's own teardown gives
        // him the whole window (EndSessionHere: SplitHostQuits). DC_NETPLAY_MUTATE=ending_pane_dropped (twin): it exits as a drop.
        if (SplitView() && !NetplayMutated("ending_pane_dropped")) {
            SplitViewQuits();
            return;
        }
        std::exit(0);
    }
    g_quit_ends = player == 1;
    g_quit_note = player == 1 ? "The game is cleared: the session has ended" : "The host's game is cleared: the session has ended";
    std::fprintf(stderr, "netplay: ending: this copy (player %d, %s) ends the session and shows its own ending save screen (its saves in '%s')\n", player,
                 player == 1 ? "the host" : "an online player", dc::save::SaveSlotsRoot().string().c_str());
    EndSessionHere(true);
}

static void EndSessionHere(bool ending) {
    const bool         was_up = g_link.up;
    const std::int64_t tick = g_quit_tick >= 0 ? g_quit_tick : g_link.tick;
    const int          player = g_link.player.n();
    const bool         hosted = g_role == 1; // (JoinGiveUp below forgets the role)
    const bool         own = g_quit_tick >= 0; // coop-hostquit: this copy's player's quit (ApplyQuit), not one heard (a Leave's, apart)

    g_quit_tick = -1;
    // coop-hostquit: apart (the link down), no Leave can go (SayLeaving: linked only, and the other copy reads no link traffic
    // apart): the quit goes on the worlds channel, the one that crosses apart, so the others hear it as a linked copy would,
    // resent till acknowledged (at most 1 s). (Linked, the quit's command reached every copy on its tick.)
    if (!was_up && (own || ending)) {
        // (coop-apartending: the host's ending says so, 2, not his Quit Game's 1: the others go to their own ending save screens)
        CoopWorldsSayLeft(!(g_quit_ends && player == 1) ? 0 : ending && !NetplayMutated("ending_apart_as_quit") ? 2 : 1, 1, 1000);
    }
    // The Leave first, as a closed game's (atexit) says it: the others close on it at once, "player N left" (the host's
    // carries kLeaveEnded, so a copy that missed the quit's tick still goes to the title).
    SayLeaving(-1, g_quit_ends && player == 1 && !ending, ending && player == 1);
    SayGaveUp();
    // The link closed and the session over on this copy: nothing listens, no Hello, no recording or catch-up, the role
    // forgotten, as a copy that has just booted to its title. Its socket is kept (NetSocketOpen keeps it on the same port).
    g_link.up = false;
    g_keepalive_on = false;
    g_link.listening = false;
    g_link.dead = false;
    g_link.awaiting_sync = false;
    g_link.load_hold = false;
    g_link.state_due = false;
    g_link.resync_tick = -1;
    g_link.session = NewSession();
    CatchTakeFresh();
    g_solo = Solo{};
    g_command_queue.clear();
    g_commands_left.clear();
    g_went_down = false;
    if (!NetSessionTo(NetSession::Title, ending ? "the ending" : "Quit Game") && !NetSessionOff()) {
        std::fprintf(stderr, "netplay: quit: the session table refused the title (now %s)\n", NetSessionName(NetSessionNow()));
    }
    JoinReset(ending ? "ended by the ending" : "ended by Quit Game", g_quit_note.c_str()); // (the title menu's reset: started, the join, the role, Steam, NAT)
    g_host_via = 0;
    g_handoffs.clear();
    // coop-rehost (Jep's rc3 playtest, 2026-11-13): the host's session over, the seats its lobby handed to windows on this PC
    // go with it: each window closed (netplay_local.hpp), this copy's controllers its own again (no seat pinned, no window
    // holding one), so the next Host's lobby starts as the first did. A guest's quit leaves the windows it never started.
    // coop-splitquit: player 1's own quit that ended the session (linked by the lobby or directly): his window his alone again, before
    // the seats' copies end
    if (g_quit_ends && player == 1) {
        SplitHostQuits();
    }
    if (hosted) {
        NetplayLocalCloseWindows(ending ? "the host's session ended (the ending)" : "the host's session ended (Quit Game)");
        if (g_lobby_spawned || g_lobby_pad >= 0) {
            std::fprintf(stderr, "netplay: quit: the lobby's controllers released (window %d, pinned controller %d)\n", g_lobby_spawned ? 1 : 0,
                         g_lobby_pad + 1);
        }
        g_lobby_spawned = false;
        g_lobby_pad = -1;
    }
    MenuOnline(false); // (a plain copy that went online at its title goes back to single player, as it booted)
    NetplayAdoptSession(false); // coop-pt1111p: and its own of the rest the host's had been
    NetplaySharedSettingsEnded(); // coop-soakjoin
    coop::KeyPickEndRunsForQuit(); // coop-xiaogap2: player 1's run too (the reset below keeps it through a drop or a join)
    CoopResetForSession();   // every co-op module's own state as a fresh session starts it
    coop::lobby::SessionEnded(ending ? "the ending" : "Quit Game"); // coop-lobbyreset: the session's seats with it (its windows closed above)
    // coop-soloxiao (Jep's 11-18 playtest: a host who started the next game alone saw Xiao stand in town for a few seconds): whether
    // player 2 counts as there (coop_party.cpp's presence latch, held 5 s past her last sign) is the session's own, and went
    // on into the next session; with a Quit Game it ends with the session. DC_COOP_MUTATE=presence_kept (twin): kept, as before.
    if (!NetplayMutated("presence_kept")) {
        coop::PresenceResetForSession();
    }
    CoopWorldsSessionEnded(); // the pair's apart and merge state gone
    if (ending) {
        std::fprintf(stderr, "netplay: ending: this copy (player %d) left the session at link tick %lld (link was %s): link closed, its own ending save screen\n",
                     player, (long long) tick, was_up ? "up" : "down");
    } else {
        std::fprintf(stderr, "netplay: quit: this copy (player %d) left the session at link tick %lld (%s, link was %s): link closed, back to the title\n",
                     player, (long long) tick, g_quit_ends ? "the host's quit: the session over for every player" : "its own player's quit: the others play on",
                     was_up ? "up" : "down");
    }
    std::fflush(stderr);
    g_quit_ends = false;
    g_quit_at_title_due = !ending;
    // coop-splitquit (the developer, 11-20): a split-screen player's own quit (not player 1's) closes their copy, its pane leaving the
    // window; so does the host's quit (own here too: his command reached this copy on its tick): every split copy of his PC ends with it.
    if (own && !hosted && SplitView() && !NetplayMutated("split_quit_to_title")) {
        SplitViewQuits();
    }
    SessionForget(); // coop-joinagain (last: what is above still reads the session)
}

// coop-localmenu: netplay_cmd.hpp. Linked, the command waits for this copy's next input frame (TakeQueuedCommand) and is
// applied on that frame's tick on both copies. Alone, it is applied at once as this copy's player and, while a catch-up
// records, kept for the joiner's replay. DC_NETPLAY_MUTATE=command_here_only (twin): applied at once on this copy alone, never
// sent, as a menu in the lockstep's place would have it.
// coop-menustick (Jep's 2026-11-04 pack 8 playtest: his long load back into her town, her Triangle menu open, and her stick
// moved the menu and walked her too): linked, but the sender of a catch-up still records its ticks (the lockstep has not
// started, its last blob not made), so no input frame takes a queued command till the lockstep: her menu's bit
// (coop_actor's kCmdMenu, what stands her walk) waited on it, and for his whole load. Those ticks are recorded, so the
// command goes as it does alone: applied at once and kept for his replay, which applies it on the same tick.
// DC_NETPLAY_MUTATE=catchup_command_queued (twin): queued for the lockstep, as before.
static bool SenderRecordsCatchup() {
    return g_link.up && g_catch.active && g_catch.join_tick < 0 && SendsState() && Catchup() && g_solo.on && !g_solo.replay &&
           !g_solo.checkpoint.empty() && !NetplayMutated("catchup_command_queued");
}

namespace netplay_internal {
// coop-cmdqueue: this copy's commands no tick has played yet, on its coming frames and in its queue, as its link closes (Close): each by its kind's rule
// (CommandEndOf). closed false: player 1 leaves a group with his link up (he relays it): his frames go on and play them on his copy alone, but for
// those their module takes itself. DC_NETPLAY_MUTATE=closed_queue_kept, closed_slots_kept (twins: every kind, slot records alone): the next link's, as before.
void CommandsEnd(bool closed) {
    std::vector<NetCommand> queue;
    const std::size_t       had = g_commands_left.size();
    int                     over = 0;
    const auto              stays = [&](const NetCommand &command) {
        const CommandEnd end = CommandEndOf((NetCommandKind) command.kind);

        if ((!closed && end != CommandEnd::kBack) || (command.kind == kCmdFanSlot && NetplayMutated("closed_slots_kept"))) {
            return true;
        }
        if (end == CommandEnd::kOwn || end == CommandEnd::kHeard) {
            g_commands_left.push_back(command);
        } else {
            over++;
        }
        return false;
    };

    if (NetplayMutated("closed_queue_kept")) {
        return;
    }
    for (std::int64_t frame = g_link.tick; frame <= g_link.newest; frame++) {
        Slot &slot = g_link.local[frame % kRing];

        if (slot.frame == frame && slot.command.kind != kCmdNone && !stays(slot.command)) {
            slot.command = NetCommand{};
        }
    }
    for (const NetCommand &command : g_command_queue) {
        if (stays(command)) {
            queue.push_back(command);
        }
    }
    g_command_queue = std::move(queue);
    if (over > 0 || g_commands_left.size() > had) {
        std::fprintf(stderr, "netplay: the link's end at tick %lld: %zu commands of this copy were on no tick yet and are done here, %d end with it\n",
                     (long long) g_link.tick, g_commands_left.size() - had, over);
    }
}

// Once this copy's worlds know it is apart (what changes here from now on is told to the others), in the order they were made.
void CommandsLand() {
    const std::vector<NetCommand> left = std::exchange(g_commands_left, {});

    for (const NetCommand &command : left) {
        if (CommandEndOf((NetCommandKind) command.kind) == CommandEnd::kHeard) {
            ApplyCommand(g_link.player.or_host(), command, g_link.tick); // (taken as one heard apart, which records itself)
        } else {
            NetplayQueueCommand(command);
        }
    }
}
} // namespace netplay_internal

void NetplayQueueCommand(const NetCommand &command) {
    if (command.kind == kCmdNone) {
        return;
    }

    if (!g_link.up && !g_commands_left.empty()) { // (coop-cmdqueue: behind those made before it, this tick)
        g_commands_left.push_back(command);
        return;
    }

    const int  player = g_link.player.has() ? g_link.player.n() : 1;
    // coop-stayer36: inside a star join's own scope (its catch-up swapped in: StarJoinServe, StarJoinStart, or a datagram of the joiner's,
    // StarJoinDatagram) the group's lockstep goes on: a command made there is the group's, queued for the lockstep, and the join's recording
    // takes it as every lockstep command, as it is applied (StarJoinRecordCommand). It was taken as the join's alone (recorded, applied on
    // the serving copy only): a slot record of the joiner's from apart, heard as a datagram of its while its join was served (its town menu
    // open apart wrote Norune's request count), was fanned out on the host alone, OUT OF SYNC at J + 4. DC_NETPLAY_MUTATE=
    // star_scope_command_alone (twin): the join's alone, as before.
    const bool star_scope = g_link.up && g_star_blob && !NetplayMutated("star_scope_command_alone");
    const bool recorded = !star_scope && SenderRecordsCatchup();

    if (star_scope) {
        std::fprintf(stderr, "netplay: star: command %d made inside a join's scope goes to the group's lockstep [link tick %lld]\n", (int) command.kind,
                     (long long) g_link.tick);
    }
    if (g_link.up && !recorded && !NetplayMutated("command_here_only")) {
        if (LoneJoinRests()) { // coop-onesender
            std::fprintf(stderr, "netplay: one sender: command %d waits for this copy's first tick (%zu wait) [link tick %lld]\n", (int) command.kind, g_command_queue.size() + 1,
                         (long long) g_link.tick);
        }
        g_command_queue.push_back(command);
        return;
    }

    const std::int32_t delta[5] = {kWhatCommandDelta, player | command.kind << 8 | command.a << 16, (std::int32_t) command.b,
                                   (std::int32_t) command.c, 0};

    const std::size_t had = g_solo.deltas.size();

    if (!g_link.up || recorded) {
        NetplayCatchupDelta(delta);
    }
    // coop-stabfix1: recorded (alone or as a catch-up's sender), it waits for the start of its recorded tick, as the replay has it.
    if (g_solo.deltas.size() > had && !g_solo.replay && !NetplayMutated("recorded_command_at_once")) {
        g_recorded_commands.push_back({player, command, g_solo.deltas.back().tick});
        if (recorded) {
            std::fprintf(stderr, "catchup: command %d for player %d recorded at tick %lld, applied as that tick starts\n", (int) command.kind, player,
                         (long long) g_solo.deltas.back().tick);
        }
        return;
    }
    if (recorded) {
        std::fprintf(stderr, "catchup: command %d for player %d applied on the catch-up's recorded tick %lld\n", (int) command.kind, player,
                     (long long) g_link.tick);
    }
    ApplyCommand(g_link.player.or_host(), command, g_link.tick); // (as player above: no link, the game's own player 1)
}

void NetplaySetCommandHandler(std::uint8_t kind, NetCommandHandler handler) {
    g_command_handlers[kind] = handler;
}

void NetplayApplyRecordedCommand(const std::int32_t delta[5]) {
    NetCommand command;

    command.kind = (std::uint8_t) ((delta[1] >> 8) & 0xFF);
    command.a = (std::uint8_t) ((delta[1] >> 16) & 0xFF);
    command.b = (std::uint16_t) delta[2];
    command.c = (std::uint32_t) delta[3];
    if (const coop::MaybePlayer p = coop::PlayerFromWire(delta[1] & 0xFF); p.has()) { // (a recording's word: a player or none)
        ApplyCommand(p.get(), command, g_link.tick);
    }
}

bool NetplayCatchupDelta(const std::int32_t delta[5], std::int64_t tick) {
    // The no_catchup_deltas twin: the recording leaves the change out (the old order), so the joiner's replay lacks it.
    if (!SendsState() || g_solo.replay || g_solo.checkpoint.empty() || !Catchup() || NetplayMutated("no_catchup_deltas")) {
        return false;
    }

    Solo::Delta entry{!g_solo.on ? 0 : tick >= 0 ? tick : g_link.tick, {}};

    std::memcpy(entry.value, delta, sizeof entry.value);
    g_solo.deltas.push_back(entry);
    std::fprintf(stderr, "catchup: player 2's change from apart recorded at tick %lld\n", (long long) entry.tick);
    // coop-catchuprace test hook (DC_NETPLAY_TEST_CLOSE_ON_DELTA=1, the host): a change recorded after the first blob closes the
    // catch-up on its own tick, so it is recorded at J every run (train 53's in-sync red: her replay ended before J).
    if (TestEnvOn("DC_NETPLAY_TEST_CLOSE_ON_DELTA") && g_catch.out_id >= 1 && g_catch.join_tick < 0) {
        g_catch.test_close_at = entry.tick;
    }
    return true;
}

// coop-lobbyslots: a controller's device as SDL names it, the same in every copy on this PC (pad numbers are each copy's
// own order). The pads' slots are numbered by their player index (input.cpp sets it to the slot), so pad's gamepad is the
// one with that index; its HID path, else its serial, else "" (the number is then all there is).
std::string NetplayPadDevice(int pad) {
    SDL_Gamepad *gamepad = pad >= 0 ? SDL_GetGamepadFromPlayerIndex(pad) : nullptr;
    const char  *path = gamepad != nullptr ? SDL_GetGamepadPath(gamepad) : nullptr;
    const char  *serial = gamepad != nullptr ? SDL_GetGamepadSerial(gamepad) : nullptr;

    return path != nullptr && path[0] != '\0' ? std::string(path) : serial != nullptr && serial[0] != '\0' ? std::string("serial:") + serial : std::string();
}

int NetplayPadOfDevice(const std::string &device) {
    for (int pad = 0; pad < kInputPadCount && !device.empty(); pad++) {
        if (NetplayPadDevice(pad) == device) {
            return pad;
        }
    }
    return -1;
}

// coop-ingamelobby stage 4: a seat taken in the in-game lobby, its copy started now. The link holds two players: only on the copy
// that hosts (player 1) while it plays alone (no link up), listening for its joiner.
// coop-sixseats (step 4): a joining PC's local seats' copies: started as the host's are, each joining the host this copy joins (not
// 127.0.0.1). Refused on the host (its own NetplayLobbyHandOffsNow) and on a copy not joining.
// coop-v03pt2-g13e (same rules on every PC): a joining PC's Multiwindow pick opens its window now, joining the host this copy joined
// (NetplayLocalSpawnWindowPc, as the host's PC's pick does).
unsigned long NetplayLobbyGuestOpenWindowPc(int pad, std::uint64_t identity, char *why, unsigned long why_size) {
    if (g_role != 2 || g_join_peer.empty()) {
        std::snprintf(why, why_size, "%s", g_role != 2 ? "this copy is not a joiner" : "no host address to join");
        return 0;
    }
    g_spawn_join = g_join_peer;
    const unsigned long pid = NetplayLocalSpawnWindowPc(NetplayActivePad(), pad, identity, why, why_size);
    g_spawn_join.clear();
    return pid;
}

bool NetplayLobbyGuestHandOffsNow(char *why, unsigned long why_size) {
    if (g_role != 2 || g_join_peer.empty()) {
        std::snprintf(why, why_size, "%s", g_role != 2 ? "this copy is not a joiner" : "no host address to join");
        g_handoffs.clear();
        return false;
    }
    g_spawn_join = g_join_peer;
    SpawnHandOffs();
    g_spawn_join.clear();
    return true;
}

// coop-six wave 4 (4f, item 6): a linked host's in-game seat for players 3-6 too (its copy joins by the star join beside the lockstep),
// where the lobby serves a seat's join while linked (NetplayLobbyServesSeatJoin). DC_NETPLAY_MUTATE=star_play_seats_off (twin): a linked
// game takes no seat, as before.
bool NetplayLobbyHandOffsNow(char *why, unsigned long why_size) {
    const bool  star = g_link.up && NetplayLobbyServesSeatJoin() && !NetplayMutated("star_play_seats_off");
    const char *refused = g_role != 1 ? "this game is not hosting (host it from the title's MULTIPLAYER)" : g_link.up && !star ? "a player is in already"
                        : !g_link.up && !g_link.listening ? "this game is not listening for players" : nullptr;
    if (refused != nullptr) {
        std::snprintf(why, why_size, "%s", refused);
        g_handoffs.clear();
        return false;
    }
    SpawnHandOffs();
    return true;
}

// (the tick of this step's pads: live_from is the schedule's, alike on every copy and in a replay of it)
bool NetplayArriverRests(coop::PlayerNum player) {
    const std::int64_t tick = g_link.tick - 1;

    return g_link.up && (CopiesAt(tick) & CopyBit(player)) != 0 && tick < g_link.live_from[player.slot()];
}

// coop-six wave 4 (the measurement step): coop_perf.hpp's CoopPerfLogTick, fed from here (the game's mode and this copy's pad).
void NetplayPerfLogTick() {
    static const bool on = TestEnv("DC_PERF_LOG") != nullptr;

    if (!on) {
        return;
    }
    const int  player = g_link.up ? g_link.player.n() : 1;
    const int  zone = mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? 2 : 1) : mode == GAME_MODE_DUNGEON ? 3 : 0;
    // (a house runs its own loop, its own mode: the town's stays a map jump inside, CoopTownRoomModeNow is the room's, 0 its walk)
    const bool control = mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? CoopTownRoomModeNow() == 0 : ::GameMode == ED_MODE_WALK) : mode == GAME_MODE_DUNGEON ? gameTask == GAME_TASK_PLAY && BtEventMode == 0 : false;
    const int  pad = OwnPad(player);
    const unsigned buttons = g_link.up ? g_link.synced[player - 1].buttons : pad >= 0 ? InputGetPad(pad).buttons : 0u;

    const int where = (int) mode * 100000 + (int) MapNo * 100 + (mode == GAME_MODE_DUNGEON && UserStatus != nullptr ? UserStatus->cur_floor + 1 : 0);
    const int state = mode == GAME_MODE_EDIT ? (EdInteriorFlag != 0 ? 1000 + CoopTownRoomModeNow() : (int) ::GameMode) : mode == GAME_MODE_DUNGEON ? (int) gameTask : -1;

    CoopPerfLogTick((long long) (g_link.up ? g_link.tick : -1), player, zone, buttons, control, where, state);
    // coop-entrancewait: its entrance plays (a floor's scene, or its own walk), and its presses taken: control, no walk of its own (its
    // pad neutral) and its own pads live (at rest by agreement from its join's J, live_from)
    const bool walks = g_link.up && coop::ArrivalWalkPlayer().has() && coop::ArrivalWalkPlayer() == coop::LinkPlayer();
    const bool live = !g_link.up || g_link.tick >= g_link.live_from[g_link.player.get().slot()];
    CoopPerfLogEntrance(mode == GAME_MODE_DUNGEON && (BtEventMode != 0 || walks), g_arrival_black, control && !walks && live);
}
