// netplay.cpp: the lockstep's core: the link and its settings, the pads, the commands, NetplayTick and the game's calls.
#include "coop/netplay_internal.hpp"
#include "coop/coop_items.hpp" // coop-seatwaits: ItemsForget
#include "coop/coop_members.hpp" // ShownMember
#include "coop/coop_state.hpp"
#include "coop/detmath.hpp"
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
// codes, and play goes direct (or not at all). nat: 3 hosting, 4 joining.
bool SteamAsNat(int nat, const char *way) {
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
LinkSettings Settings() {
    const dc::platform::Config &config = dc::platform::ConfigGet();
    LinkSettings  out{config.netplay, config.netplay_peer, config.netplay_port};
    COOP_TEST_SWITCH(int, env_netplay, TestEnvInt("DC_NETPLAY", -1000));
    COOP_TEST_SWITCH(bool, env_plain_online, TestEnvIs("DC_NETPLAY_MUTATE", "plain_online"));
    COOP_TEST_SWITCH(const char *, env_peer, TestEnv("DC_NETPLAY_PEER"));
    COOP_TEST_SWITCH(int, env_port, TestEnvInt("DC_NETPLAY_PORT", -1000));
    COOP_TEST_SWITCH(int, env_delay, TestEnvInt("DC_NETPLAY_DELAY", -1000));
    COOP_TEST_SWITCH(bool, env_join_menu, TestEnvOn("DC_NETPLAY_JOIN_MENU"));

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
// coop-lostwords: a lobby join's own seat, named by the host's table (NetplayLobbyJoinAsPlayer); till then its player is a guess (2)
bool g_lobby_seat_named = false;
COOP_LOCAL(g_lobby_seat_named, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace netplay_internal
namespace {

// One client (one player on this PC): the controller last pressed, not always the first. Jep's host PC lists two
// "Xbox One Controller" pads (045e:02ff) with Steam running, the first of them not the one in his hands, so the first
// alone left his pad dead (2026-10-21). The keyboard folds into the first. Local only: the pad read is what the link sends.
// Local's player 2 (DC_NETPLAY_LOCAL_CLAIM): the first controller, not player 1's, with a button pressed (or its stick
// pushed, as ActivePad takes it); -1 until one
// is (its input then reads released: OwnInput). Player 1's keyboard reaches player 1's window, which has the focus.
int PadNamed(const char *variable, int number);

int ClaimPad(int except) {
    COOP_LOCAL_FN(own) static int claimed = -1;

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
// Returns why it is not lone, or nullptr.
const char *PadsHandedOut() {
    static const int  pad = TestEnvInt("DC_NETPLAY_PAD", 0);
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0 || TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1) >= 0;
    const LinkSettings settings = Settings();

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
void SetWaiting(PeerIx px, char *status, std::size_t size, int player) {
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
int PieceWindowFirst(PeerIx px) {
    static const bool small = NetplayMutated("window_start_small");

    // coop-p2tick (her first play tick after his: the state set's first 2 MB part took 4 rounds, 64 ms, its window doubling
    // from the checkpoint's 286 to 2048, the next parts 1 round, 15 ms): a link between a host and a window it started on
    // this PC goes straight to 127.0.0.1, with no router or relay queue between them, and each copy's socket holds 4 MB
    // (two whole windows). There the first window is a whole part.
    if (!small && OwnWindowLink(px)) {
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
// at once (coop-steamrate).
// coop-cand58 (train 57's landing: mp-nat-lobbywait's seed copy ended 0xC0000005 at its --frames exit, before the exit's Leave
// line, no dump; not reproduced in 20 tries): netplay's own threads ran on, detached, through the game's teardown (the renderer,
// the audio, the window), the atexit handlers and the static destructors, touching what they tore down. NetplayStopThreads (main,
// as RunGame returns; an atexit fallback) stops and joins each of them first, in one order.
// DC_NETPLAY_TEST_EXIT_HOLD_MS (tests): the exit waits that long after it (the race window held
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


bool LinkSend(PeerIx px, const void *data, std::size_t size) {
    // coop-v04-firsttick: each Hello says when it went and echoes the peer's last (NetplayHello::echo_ms): the trip before tick 0
    if (std::uint32_t magic = 0; size == sizeof(NetplayHello) && (std::memcpy(&magic, data, sizeof magic), magic == kNetplayHelloMagic)) {
        NetplayHello hello;
        const auto   now = std::chrono::steady_clock::now();

        std::memcpy(&hello, data, sizeof hello);
        // coop-threefaults test hook (DC_NETPLAY_TEST_START_HELLO_LOST=P, the host): his link's Hellos to player P are lost till he has played tick 0,
        // as when his start set overtakes them
        if (static const int lost = TestSeatOf(TestEnvInt("DC_NETPLAY_TEST_START_HELLO_LOST", 0));
            lost > 0 && g_link.player.host() && g_link.up && g_link.tick == 0 && hello.link_source != 0 && (int) LinkPeer(px).peer_hello.player == lost) {
            COOP_LOCAL_FN(test) static bool said = false;

            if (!said) {
                said = true;
                std::fprintf(stderr, "netplay: test: the link's Hellos to player %d are lost (input delay %d)\n", lost, hello.delay);
            }
            return true;
        }
        hello.hello_ms = (std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(now - g_link.epoch).count() + 1;
        hello.echo_ms = LinkPeer(px).hello_heard_ms;
        hello.echo_hold_ms = hello.echo_ms == 0 ? 0 : (std::uint16_t) std::min<long long>(
            60000, std::chrono::duration_cast<std::chrono::milliseconds>(now - LinkPeer(px).hello_heard_at).count());
        return NetSocketSendTo(px.k(), &hello, sizeof hello);
    }
    return NetSocketSendTo(px.k(), data, size);
}

Peer &LinkPeer(PeerIx px) {
    return g_link.peers[px.k()];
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
coop::MaybePlayer LinkPeerPlayer(PeerIx px) {
    return LinkPeer(px).player;
}

// coop-foldlink (v0.3 same rules): the player who catches up in a catch-up: the link's peer when this copy is the source (the one that
// stayed), else this copy's own player. It was the source's "other of the two": player 2 for a player 3 catching up to the host.
coop::MaybePlayer CatcherPlayer(PeerIx px) {
    return g_link.player != g_link.source ? g_link.player : MeetOther().has() ? MeetOther() : LinkPeerPlayer(px);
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
bool SendsState(const CatchRef &cx) {
    // (coop-zonegroups: and inside a star join's scope, whoever serves it: the leader of a group without player 1 was no source of the third player's
    // join, so it never took the state set. DC_NETPLAY_MUTATE=serve_by_source (twin): the link's source alone, as before)
    return g_link.player == g_link.source || (cx.star && !NetplayMutated("serve_by_source"));
}

bool TakesState(const CatchRef &cx) {
    return g_link.player.has() && !SendsState(cx);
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
    if (TakesState(RootCatch()) && g_join_hold.state_tick < 0) {
        g_join_hold.state_tick = tick;
    }
}

// coop-peerargs (fable-netreview row 5): the own lockstep's catch-up (its Catch, Snap and Solo), reachable through RootCatch() alone: a function
// that serves a catch-up takes it as its argument (a star join's is its CatchRef of the join's own CatchCtx). Nothing swaps it any more.
static CatchCtx g_own_catch;
COOP_LOCAL(g_own_catch, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

CatchRef RootCatch() {
    return CatchRef{g_own_catch.c, g_own_catch.s, g_own_catch.so, false};
}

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
    if (RootCatch().so.on || !RootCatch().so.checkpoint.empty()) {
        std::fprintf(stderr, "catchup: this copy takes the other's state and drops its own %scheckpoint\n", RootCatch().so.place ? "place " : "");
    }
    RootCatch().so = Solo{};
}
CloseWatch g_close_watch;
COOP_LOCAL(g_close_watch, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

int   g_catches_begun = 0; // coop-catchupdrop: catch-ups begun on this copy in this game (the give-up hook's N)
COOP_LOCAL(g_catches_begun, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
std::int64_t g_tick0_made_up = 0; // coop-p2tick: CoopPerfMadeUp at the recording's tick 0
COOP_LOCAL(g_tick0_made_up, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

NetplayCostTotals g_costs; // coop-ws5left: where this copy's time went (NetplayCosts)
COOP_LOCAL(g_costs, "coop-ws5left: where this copy's time went (NetplayCosts)");
long long g_frames_drawn = 0; // coop-ws5left: frames this copy drew (NetplayTestShotAfterFrame), its own
COOP_LOCAL(g_frames_drawn, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// game.netplay_snapshot (the Online launchers set DC_NETPLAY_SNAPSHOT=1), a floor join, the link's start that found one, or
// a floor-start checkpoint (the host on a floor, whoever joins: a joiner from the title or a town builds the floor its own
// way, through the game's dungeon entry, and however much of the host's save it takes first the floor's scripts, monsters
// and random table come out unlike the host's, train 9, 2026-10-24; the snapshot carries all of them); only on a pinned
// layout.
bool SnapshotJoinOn(const CatchRef &cx, PeerIx px) {
    const bool asked = dc::platform::ConfigGet().netplay_snapshot || TestEnvOn("DC_NETPLAY_SNAPSHOT") || cx.s.want || CoopWorldsFloorJoin() ||
                       CheckpointFloor(cx.so.checkpoint) >= 0;

    return asked && SnapshotLayoutPinned();
}

// coop-samedoorfix (w-flagsync -Case samedoor, red with the story gather off, before coop-gatherpicker made it always on): whether a merge goes by the state of
// the copy that was there first (the Hellos' stayer). It asked for the snapshot as the session's setting, which only the
// Online launchers set (DC_NETPLAY_SNAPSHOT), so from the title's Multi-player or a test without it the host sent always:
// she in the mayor's house first and he following, her copy caught up to his walk-in and played the mayor's scene that
// both copies held for her merge. A merge by her state takes the snapshot by itself now (g_snap.want, Begin).
bool StayerMergeOn(PeerIx px) {
    return SnapshotJoinOn(RootCatch(), px) || SnapshotLayoutPinned();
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
// coop-v04-busykeep: the peers Keepalive speaks to (bit k: peer k), set by the game thread each tick: peer 0, the link's own, and on the
// host every joiner linked at another peer (players 3-6 of a star). Their copies wait on his pads too, so his hang's silence was theirs.
std::atomic<std::uint32_t> g_keepalive_peers{1};
COOP_LOCAL(g_keepalive_peers, "this copy's threads and locks");

void KeepalivePeersTick() {
    std::uint32_t peers = 1;

    // DC_NETPLAY_MUTATE=busy_root_only (twin): peer 0 alone, as before.
    if (g_link.player.host() && !NetplayMutated("busy_root_only")) {
        for (int k = 1; k < kNetSocketPeers; k++) {
            if (g_link.peers[k].player.has() && g_link.peers[k].peer_hello_got) {
                peers |= 1u << k;
            }
        }
    }
    g_keepalive_peers = peers;
}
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
    // (its own thread: the Busy goes to the peers the game thread last named, g_keepalive_peers: peer 0, the link's own, and on the host every
    // joiner at another peer; it reads no Peer itself)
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
        const std::uint32_t peers = g_keepalive_peers.load();

        for (int k = 0; k < kNetSocketPeers; k++) {
            if ((peers & (1u << k)) != 0) {
                LinkSend(PeerIx::Of(k), &busy, sizeof busy);
            }
        }
    }
}

// As the game quits while linked, a few Leaves tell the other copy at once (it would else wait out kWaitMs).
// apart_at: the copies go apart (a split), this copy's link tick as it does; the other copy plays on to that tick and
// splits there itself (coop-leaverace), instead of stopping wherever the Leave found it.
// coop-quittitle: ended, the host's Quit Game ended the session for every player (kLeaveEnded).
void SayLeaving(PeerIx px, std::int64_t apart_at, bool ended, bool ending) {
    if (!g_link.up || NetplayMutated("no_leave")) {
        return;
    }

    // The last word: 1 when the run ended on its --frames budget (a test's end), so the other copy can tell a test
    // that ran out from a player who quit; kCatchBit with the tick for a split.
    const std::uint32_t word = ending ? kLeaveEnding : ended ? kLeaveEnded : dc::app::GameFrameBudgetSpent() ? 1u : apart_at >= 0 ? kCatchBit | (std::uint32_t) apart_at : 0u;
    Busy                leave{kLeaveMagic, (std::uint32_t) g_link.player.n(), g_link.session, word};

    CtlSend(px, &leave, sizeof leave); // (coop-v04-answered: answered, not said 3 times)
    // coop-walkinred: the host's game closing is every joiner's word, not its pair partner's alone: players 3-6 stood frozen, waiting for his
    // pads, till their own drop detection. (A split, apart_at, is its pair's.) DC_NETPLAY_MUTATE=close_told_one (twin): one told, as before.
    if (apart_at < 0 && g_link.player.host() && !NetplayMutated("close_told_one")) {
        for (int k = 1; k < kNetSocketPeers; k++) {
            if (g_link.peers[k].player.has() && g_link.peers[k].peer_hello_got) {
                [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

                CtlSend(px, &leave, sizeof leave);
            }
        }
    }
    g_link.told_session = g_link.session;

    // sixlint: the link's other end (a link joins two copies)
    std::fprintf(stderr, "netplay: told player %d this copy is leaving\n", LinkPeerPlayer(px).n());
}

// coop-catchupdrop (Jep's 2026-11-04 pack 8, third try: his copy gave up her house-out catch-up after kLoadWaitMs with
// nothing heard and closed, telling her nothing; his "not walking yet" Busy had kept her catch-up's quiet clock fresh till
// then, so she sat out kLoadWaitMs more, his Toan at the dungeon's door on her screen): a copy that closes the link during a
// catch-up for its own reasons (the other's silence, its window closed, the test's stop) says so under the link's session
// before it takes a new one, a Leave with kLeaveGaveUp; the other copy closes at once (CatchLost). Not after a SayLeaving of
// this link's (a split's word carries its tick, coop-leaverace).
void SayGaveUp(const CatchRef &cx, PeerIx px, bool went_on) {
    if (!g_link.up || !cx.c.active || g_link.told_session == g_link.session || NetplayMutated("no_leave")) {
        return;
    }

    Busy leave{kLeaveMagic, (std::uint32_t) g_link.player.n(), g_link.session, went_on ? kLeaveWentOn : kLeaveGaveUp};

    CtlSend(px, &leave, sizeof leave);
    g_link.told_session = g_link.session;
    // sixlint: the link's other end (a link joins two copies)
    std::fprintf(stderr, "netplay: told player %d this copy gave up the catch-up\n", LinkPeerPlayer(px).n());
}
} // namespace netplay_internal
namespace {

// While linked, mouse events never reach the queue Kazarov's input reads (an SDL event filter runs before it), so neither
// copy's game sees them: the mouse turns this copy's camera alone and would steer one copy apart. The keyboard's events pass
// (userdata non-null): its keys fold into this copy's pad, which the link sends, so both copies see them. Window events,
// closing the window among them, still pass. (coopoptions: game.netplay_controller_only and game.netplay_keyboard retired:
// always so)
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

        SDL_SetEventFilter(DropKeyboardAndMouse, &keyboard);
        std::fprintf(stderr, "netplay: mouse ignored while linked; the keyboard plays this copy's pad\n");
    }
}

InputPadState OwnInput(const CatchRef &cx, int player) {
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

    if (close_recorded > 0 && player == 1 && g_link.player.host() && g_link.up && cx.c.active && SendsState(cx) && !cx.so.replay && !cx.s.taken &&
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
std::string PeerName(PeerIx px, const NetplayHello &peer) {
    const std::string address = NetSocketLearnsPeer() ? std::string(NetSocketPeerTextOf(px.k())) : Settings().peer;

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
        name = "Player " + std::to_string(peer.player >= 1 && peer.player <= 6 ? (int) peer.player : LinkPeerPlayer(px).n());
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
// mover known names the other player, as before.
coop::MaybePlayer g_apart_mover; // the player who left at this link's split (NetplayGoApart), 0 none known
COOP_LOCAL(g_apart_mover, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
coop::MaybePlayer g_merge_mover; // coop-six wave 3: this link's arriver at a stayer's merge as Begin decided it (MergeArriver), 0 no stayer
COOP_LOCAL(g_merge_mover, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

// coop-p2boot: the lobby's Multi screen window (started by the host's copy with seat 2's controller handed over:
// DC_NETPLAY_LOCAL_PAD), as against a friend's own copy or the plain Local one.
bool HandedWindow() {
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0;

    return handed;
}

AreaLine AreaNotice(const CatchRef &cx, PeerIx px, bool entered, coop::MaybePlayer mover) {
    static const char *const names[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};
    // (an unnamed mover, and the twin notice_names_other: the link's other end; coop-playerno-a3: nobody named, its number 0)
    const int                who = (mover.has() ? mover : LinkPeerPlayer(px)).n();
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

void RememberPeerName(PeerIx px) {
    const int player = (int) LinkPeer(px).peer_hello.player;

    if (player < 1 || player > coop::kMaxPlayers) {
        return;
    }

    std::string name = coop::lobby::NameFor(LinkPeer(px).peer_hello.player_id);

    if (name.empty()) {
        name.assign(LinkPeer(px).peer_hello.profile, strnlen(LinkPeer(px).peer_hello.profile, sizeof LinkPeer(px).peer_hello.profile));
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
// link with are kept until it links, then taken.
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

#include "coop/netplay_commands.ipp" // (commands (netplay_cmd.hpp), routing and the delay)
#include "coop/netplay_tick.ipp" // (the frame and NetplayTick)
#include "coop/netplay_api.ipp" // (notices, pads and the link's questions)
#include "coop/netplay_loads.ipp" // (catch-ups, floors, towns, restarts and resyncs)
}
