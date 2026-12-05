// netplay_title.cpp: the title's online rows, NAT codes, the lobby's calls and the NAT/Steam session.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"

namespace netplay_internal {
void NatCodeWaitTick() {
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point since{}, again{};
    COOP_LOCAL_FN(own) static bool                                  said = false, done = false;

    const auto now = std::chrono::steady_clock::now();
    const bool waiting = (g_nat == 2 || (g_nat == 1 && !g_nat_friend.empty())) && g_link.listening && !g_link.up && !g_link.dead;

    if (g_nat != 1 && g_nat != 2) {
        since = {};
        said = done = false;
        return;
    }
    if (g_link.up) {
        done = true;
    }
    if (done || !waiting) {
        return;
    }
    // coop-joinbudget (Jep's 11-03 internet join: "use Steam instead" shown while P2 sat in his lobby): an open lobby is the
    // host answering over this path; the 20 s count starts at its close. DC_NETPLAY_MUTATE=nat_note_in_lobby (twin): counted
    // through the lobby, as before.
    if (coop::lobby::Active() && !NetplayMutated("nat_note_in_lobby")) {
        since = {};
        return;
    }
    if (since == std::chrono::steady_clock::time_point{}) {
        since = now;
        return;
    }

    const double waited = std::chrono::duration<double>(now - since).count();

    if (waited < 20.0) {
        return;
    }
    // coop-fx51f: the twin's 20 s said too (a test line, nothing shown), so a test can start the late copy on this moment
    // instead of a fixed wait, the twin's run as the row's.
    if (NetplayMutated("nat_no_wait_note")) {
        if (!said) {
            said = true;
            std::fprintf(stderr, "netplay: punch: test: %.0f s unanswered on NAT > Code (%s), the note not shown (nat_no_wait_note)\n", waited,
                         g_nat == 1 ? "hosting" : "joining");
        }
        return;
    }
    if (g_nat == 2 && std::strncmp(g_link.status, "Joining player 1 at", 19) == 0) {
        std::snprintf(g_link.status, sizeof g_link.status, "%s", kNatWaitNote);
    }
    if (g_nat == 1 && (!said || now >= again)) {
        again = now + std::chrono::seconds(60);
        SetNotice(kNatWaitNote);
    }
    if (said) {
        return;
    }
    said = true;
    std::fprintf(stderr, "netplay: punch: no answer after %.0f s on NAT > Code (%s): shown \"%s\"; still punching\n", waited,
                 g_nat == 1 ? "hosting" : "joining", kNatWaitNote);
    if (g_link.diag != nullptr) {
        std::fprintf(g_link.diag,
                     "{\"t\":%.1f,\"event\":\"punch\",\"text\":\"no answer after %.0f s on NAT > Code; still punching\",\"side\":\"%s\","
                     "\"shown\":\"%s\"}\n",
                     std::chrono::duration<double>(now - g_link.epoch).count(), waited, g_nat == 1 ? "host" : "joiner", kNatWaitNote);
        std::fflush(g_link.diag);
    }
}
std::uint32_t g_floor_build_rand = 0; // coop-floorsnap: the random state the floor on this copy was built from (NetplayFloorBuilding)
COOP_SHARED(g_floor_build_rand);
int           g_floor_builds = 0;     // coop-cutscenejoin: floors built so far (NetplayFloorBuilds)
COOP_LOCAL(g_floor_builds, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
int           g_floor_build_key = -1; // coop-localfix: selectMapNo * 256 + cur_floor of that build (NetplayFloorBuilt)
COOP_SHARED(g_floor_build_key);
// coop-floorrand: player 1's session of the last link that came up (both copies of that link hold the same word), for the
// floor builds apart that neither copy has heard the other make (CoopWorldsAgreedFloorRand). Unset before any link.
std::uint32_t g_link_floor_seed = 0;
COOP_LOCAL(g_link_floor_seed, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
bool          g_link_floor_seed_set = false;
COOP_LOCAL(g_link_floor_seed_set, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");

int  g_links_up = 0;      // links come up so far (DC_NETPLAY_TEST_LATE_JOIN)
COOP_LOCAL(g_links_up, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
bool g_went_down = false; // coop-quitown: the link went down and has not come up again (DC_NETPLAY_TEST_ALONE_LOG)
COOP_LOCAL(g_went_down, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");

// coop-quittitle (ApplyQuit, NetplayTakeQuitToTitle): this copy leaves its session for the title at its frame's end; whether
// it is the host's quit (the session over for every player); the title's line for it.
bool        g_quit_title = false;
COOP_LOCAL(g_quit_title, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
bool        g_quit_ends = false;
COOP_LOCAL(g_quit_ends, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
std::int64_t g_quit_tick = -1; // the link tick the quit applied on (the take runs at that frame's end, the link's tick already the next)
COOP_LOCAL(g_quit_tick, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
// coop-savelocal (NetplayEndingReached): the host's ending heard, this copy to its own ending save screen; this copy's ending taken.
bool        g_ending_due = false;
COOP_LOCAL(g_ending_due, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
bool        g_ending_taken = false;
COOP_LOCAL(g_ending_taken, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
std::filesystem::file_time_type g_ending_state_was{}; // (the state file's write time as the ending began: the log's 'written')
COOP_LOCAL(g_ending_state_was, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
} // namespace netplay_internal
namespace {
constexpr unsigned kNatPortSpan = 152;
constexpr char     kNatLookAlikes[] = "BILOSZ";

// The lowest port an 8-character code holds (the game's 47201 and 47202 are in), or DC_NETPLAY_NAT_PORT_BASE (a test
// lane's ports are elsewhere).
unsigned NatPortBase() {
    static const int base = TestEnvInt("DC_NETPLAY_NAT_PORT_BASE", 47200);

    return (unsigned) base;
}

std::string NatCode(const char *address, int port) {
    std::uint32_t parts[4] = {};

    if (address == nullptr || std::sscanf(address, "%u.%u.%u.%u", &parts[0], &parts[1], &parts[2], &parts[3]) != 4 || port <= 0 || port > 0xFFFF) {
        return "";
    }
    const unsigned long long ip = (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
    const bool               short_code = (unsigned) port >= NatPortBase() && (unsigned) port - NatPortBase() < kNatPortSpan;
    unsigned long long       value = short_code ? ip * kNatPortSpan + ((unsigned) port - NatPortBase()) : (ip << 16) | (unsigned) port;
    const int                length = short_code ? 8 : 10;
    std::string              text(length, '0');

    for (int i = length - 1; i >= 0; i--) {
        text[i] = kNatDigits[value % kNatBase];
        value /= kNatBase;
    }
    return text.substr(0, length / 2) + "-" + text.substr(length / 2);
}

// A code (letters either case; dashes, spaces and other marks ignored) back to "a.b.c.d:port"; false unless 8 or 10
// characters make a sane one. A letter or digit the codes do not use (a look-alike: B, I, L, O, S, Z) refuses the code.
bool NatDecode(const std::string &code, std::string &out) {
    unsigned long long value = 0;
    int                length = 0;

    for (char c : code) {
        char upper = c >= 'a' && c <= 'z' ? (char) (c - 'a' + 'A') : c;

        if (!(upper >= '0' && upper <= '9') && !(upper >= 'A' && upper <= 'Z')) {
            continue;
        }
        if (NetplayMutated("nat_lookalikes")) {
            // (the test's twin: a decoder that forgives look-alikes, the bandaid this code must not have)
            const char *alike = std::strchr(kNatLookAlikes, upper);

            upper = alike != nullptr ? "811052"[alike - kNatLookAlikes] : upper;
        }
        const char *at = std::strchr(kNatDigits, upper);

        if (at == nullptr) {
            return false;
        }
        if (length < 10) {
            value = value * kNatBase + (unsigned long long) (at - kNatDigits);
        }
        length++;
    }
    if (length != 8 && length != 10) {
        return false;
    }
    unsigned long long ip = length == 8 ? value / kNatPortSpan : value >> 16;
    unsigned           port = length == 8 ? NatPortBase() + (unsigned) (value % kNatPortSpan) : (unsigned) (value & 0xFFFF);
    char               text[32];

    if (NetplayMutated("nat_bad_code")) {
        port ^= 1; // (the test's twin: the port read wrong)
    }
    if (port == 0 || port > 0xFFFF || ip == 0 || ip > 0xFFFFFFFFull) {
        return false;
    }
    std::snprintf(text, sizeof text, "%llu.%llu.%llu.%llu:%u", (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
    out = text;
    return true;
}
} // namespace
namespace netplay_internal {

// coop-natcode (tests, DC_NETPLAY_NAT_CHECK=1 at the first frame): every code made for a spread of addresses and ports
// (Jep's STUN ports among them) is 8 or 10 characters, holds no look-alike and reads back, in either case; each code
// with one character typed as its look-alike (0 as O, 1 as I or L, 5 as S, 8 as B, 2 as Z) or one character short is
// refused (qa\tests\mp-natcode.ps1).
void NatCodecCheck() {
    static const char *const kAddresses[] = {"1.2.3.4", "100.64.0.1", "127.0.0.1", "203.0.113.7", "81.21.150.5", "255.255.255.255"};
    static const int         kPorts[] = {1, 1024, 11169, 29380, 31392, 47199, 47200, 47201, 47202, 47351, 47352, 50000, 65535};
    static const char        kTyped[][3] = {{'0', 'O'}, {'1', 'I'}, {'1', 'L'}, {'5', 'S'}, {'8', 'B'}, {'2', 'Z'}};
    int                      codes = 0, refused = 0, failures = 0;

    auto fail = [&](const std::string &code, const char *why) {
        failures++;
        std::fprintf(stderr, "netplay: nat: codec check FAIL %s: %s\n", code.c_str(), why);
    };
    for (const char *address : kAddresses) {
        for (int port : kPorts) {
            const std::string code = NatCode(address, port);
            const bool        near = (unsigned) port >= NatPortBase() && (unsigned) port - NatPortBase() < kNatPortSpan;
            char              want[32];
            std::string       back, lower = code;

            std::snprintf(want, sizeof want, "%s:%d", address, port);
            codes++;
            if (code.size() != (near ? 9u : 11u) || code[code.size() / 2] != '-') {
                fail(code + " for " + want, near ? "not 8 characters and a dash" : "not 10 characters and a dash");
            }
            if (code.find_first_of(kNatLookAlikes) != std::string::npos) {
                fail(code, "holds a look-alike");
            }
            for (char &c : lower) {
                c = c >= 'A' && c <= 'Z' ? (char) (c - 'A' + 'a') : c;
            }
            if (!NatDecode(code, back) || back != want) {
                fail(code + " for " + want, ("read back as " + back).c_str());
            }
            if (!NatDecode(lower, back) || back != want) {
                fail(lower, "lower case not read back");
            }
            for (std::size_t i = 0; i < code.size(); i++) {
                for (const auto &pair : kTyped) {
                    if (code[i] == pair[0]) {
                        std::string typo = code;

                        typo[i] = pair[1];
                        if (NatDecode(typo, back)) {
                            fail(typo, ("a look-alike typed, read as " + back).c_str());
                        } else {
                            refused++;
                        }
                    }
                }
            }
            if (NatDecode(code.substr(1), back)) {
                fail(code.substr(1), "one character short, read as a code");
            }
        }
    }
    std::fprintf(stderr, "netplay: nat: codec check %s: %d codes (base %u, port base %u), %d look-alike typings refused, %d failures\n",
                 failures == 0 ? "PASS" : "FAIL", codes, kNatBase, NatPortBase(), refused, failures);
}
} // namespace netplay_internal
namespace {

// This copy's own code, once STUN has answered ("" until then). coop-upnp: a host whose router forwarded its port by
// UPnP gives that outside address and port instead (a forward, where STUN's is only the last mapping it saw).
std::string NatOwnCode() {
    int         port = 0;
    const char *wan = NetSocketWan(port);
    int         upnp_port = 0;
    const char *upnp = NetUpnpOutside(upnp_port);
    const bool  by_upnp = upnp[0] != '\0' && NetUpnpPublic();
    std::string code = by_upnp ? NatCode(upnp, upnp_port) : wan[0] != '\0' ? NatCode(wan, port) : "";
    COOP_LOCAL_FN(log) static std::string said;

    if (code != said && !code.empty()) {
        said = code;
        std::fprintf(stderr, "netplay: nat: this PC's code %s (%s:%d%s)\n", code.c_str(), by_upnp ? upnp : wan, by_upnp ? upnp_port : port,
                     by_upnp ? ", UPnP" : "");
    }
    return code;
}

constexpr char kEntryChars[] = "0123456789.";
constexpr char kEntryPortChars[] = "0123456789.:"; // coop-upnp: with a port

void EntryOpen() {
    g_entry.open = true;
    g_entry.note.clear();
    g_entry.text = dc::platform::ConfigGet().netplay_peer;

    if (!NetSocketValidAddress(g_entry.text.c_str()) || g_entry.text == "127.0.0.1") { // the setting's default
        std::string here = NetSocketLocalAddress();
        std::size_t dot = here.rfind('.');

        g_entry.text = dot == std::string::npos ? std::string() : here.substr(0, dot + 1);
    }

    g_entry.port = true; // coop-upnp
    std::fprintf(stderr, "netplay: address entry opened at \"%s\"\n", g_entry.text.c_str());
}

void EntryStep(std::uint16_t buttons) {
    // coop-natsplit test hook (DC_NETPLAY_TEST_ENTRY_KEY=K, a letter or digit): in a code's entry, K's key held on its
    // frames 30-32 and Select, the button the keyboard's C also plays, held a frame later (31-34), as a hand typing C does;
    // the code's text logged at frame 40.
    static const char *const fake = TestEnv("DC_NETPLAY_TEST_ENTRY_KEY");
    COOP_LOCAL_FN(test) static int               fake_at = 0;
    const bool               fake_held = fake != nullptr && g_entry.code && fake_at >= 30 && fake_at < 33;

    if (fake != nullptr && g_entry.code) {
        if (fake_at >= 31 && fake_at < 35) {
            buttons |= kInputSelect;
        }
        if (fake_at == 40) {
            std::fprintf(stderr, "netplay: test: entry key %c typed: the code's text \"%s\"\n", fake[0], g_entry.text.c_str());
        }
        fake_at++;
    }

    std::uint16_t down = buttons & ~g_entry.last;
    g_entry.last = buttons;

    const bool *state = SDL_GetKeyboardState(nullptr);
    static constexpr SDL_Scancode kDigits[11] = {SDL_SCANCODE_0, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
                                                 SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_PERIOD};
    static constexpr SDL_Scancode kPad[11] = {SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5,
                                              SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_PERIOD};

    // An address takes digits and dots (15 at most; with a port, ":" and 5 more), a code digits and letters (10 at most,
    // the dash shown, not typed); a look-alike letter is not typed at all, the note says what the code's character is.
    const std::size_t most = g_entry.code ? 10 : g_entry.port ? 21 : 15;
    const std::string before = g_entry.text;
    bool              key_typed = false;

    for (int i = 0; i < 37; i++) {
        const bool letter = i >= 11;
        bool       held = state != nullptr && (letter ? (bool) state[SDL_SCANCODE_A + (i - 11)] : (state[kDigits[i]] || state[kPad[i]]));
        const char typed = letter ? (char) ('A' + (i - 11)) : kEntryChars[i];

        held = held || (fake_held && std::toupper((unsigned char) fake[0]) == typed);
        key_typed = key_typed || (held && !g_entry.keys[i] && (letter ? g_entry.code : true));
        if (held && !g_entry.keys[i] && letter && g_entry.code && std::strchr(kNatDigits, typed) == nullptr) {
            g_entry.note = "Codes have no B, I, L, O, S or Z: those are 8, 1, 1, 0, 5 and 2";
        } else if (held && !g_entry.keys[i] && g_entry.text.size() < most && (letter ? g_entry.code : !g_entry.code || i < 10)) {
            g_entry.text += typed;
        }
        g_entry.keys[i] = held;
    }
    if (g_entry.port) { // coop-upnp: the ":" before a port (the key that types it, with or without Shift)
        const bool held = state != nullptr && state[SDL_SCANCODE_SEMICOLON];

        if (held && !g_entry.colon_key && g_entry.text.size() < most && g_entry.text.find(':') == std::string::npos) {
            g_entry.text += ':';
        }
        g_entry.colon_key = held;
    }
    // coop-natsplit (Jep, 2026-10-28: "I couldnt type C during the code entry for NAT Code"): a letter or digit key that also
    // plays a pad button (C is Select, which deletes) types its character alone; the pad's presses that frame are not read.
    // (That frame and the next: the pad may take the key a frame later than the keyboard's state shows it.)
    // DC_NETPLAY_MUTATE=entry_key_buttons (twin): read as before.
    COOP_LOCAL_FN(own) static int key_frames = 0;

    key_frames = key_typed ? 2 : std::max(0, key_frames - 1);
    if (key_frames > 0 && !NetplayMutated("entry_key_buttons")) {
        down = 0;
    }

    if ((down & kInputRight) && g_entry.text.size() < most) {
        g_entry.text += '0';
    }

    if ((down & (kInputLeft | kInputSelect)) && !g_entry.text.empty()) {
        g_entry.text.pop_back();
    }

    if ((down & (kInputUp | kInputDown)) && !g_entry.text.empty()) {
        // Up counts on (a code 0-9 then its letters A-Y, an address 0-9, the dot, then ":" with a port), Down back, each round
        // to the start.
        const char *chars = g_entry.code ? kNatDigits : g_entry.port ? kEntryPortChars : kEntryChars;
        const int   count = (int) std::strlen(chars);
        const char *at = std::strchr(chars, g_entry.text.back());
        int         i = at != nullptr ? (int) (at - chars) : 0;

        i = (i + ((down & kInputUp) ? 1 : count - 1)) % count;
        g_entry.text.back() = chars[i];
    }
    if (g_entry.code && g_entry.text != before) {
        g_entry.note.clear(); // (a look-alike's or a bad code's note goes once the code is typed on: the friend's code shows again)
    }

    if (g_entry.steam) {
        std::uint64_t host = 0;
        char          name[64] = "";
        int           found = NetSteamFindHost(kSteamTag, host, name, sizeof name);
        // coop-lobbysteam-deadpick (2026-11-01): the friend picked from JOIN > STEAM's list would not take this copy (their game
        // closed after the list showed it, or another build): back to the list, which looks again, with the reason as the
        // menu's note. Before, the NAT search below retried the dead lobby every 2 s for 20 s and then opened NAT > Code
        // saying no friend hosts. DC_NETPLAY_MUTATE=steam_dead_pick_retry (the twin): as before.
        if (found < 0 && !NetplayMutated("steam_dead_pick_retry")) {
            const std::string refused = NetSteamPickRefused();

            if (!refused.empty()) {
                g_entry.open = false;
                g_entry.swallow = true;
                g_entry.steam = false;
                g_nat = 0;
                g_nat_steam_host = 0;
                g_nat_times = NatSteamTimes{};
                g_punch = PunchLog{};
                g_title_note = refused + ": pick again";
                g_title_note_until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
                NetSteamJoinPick(0);
                if (g_host_via == 0) {
                    MenuOnline(false);
                }
                std::fprintf(stderr, "netplay: steam: the picked friend's lobby refused this copy (%s): back to the friend list\n", refused.c_str());
                return;
            }
        }

        if (found > 0 && !NetplayMutated("no_join")) {
            char peer[32];

            std::snprintf(peer, sizeof peer, "steam:%llu", (unsigned long long) host);
            // NAT > Steam: straight to the host's code from its lobby; the Steam relay only if it has none (or later, if the
            // punch does not get through: NatSteamTick).
            if (g_nat == 4) {
                std::string direct;

                g_nat_steam_host = host;
                g_nat_times.lobby = NatSince();
                if (NatDecode(NetSteamLobbyGet("nat"), direct)) {
                    std::snprintf(peer, sizeof peer, "%s", direct.c_str());
                    std::fprintf(stderr, "netplay: nat: host's code from the lobby: %s\n", peer);
                } else if (!NetplayMutated("nat_steam_fallback")) {
                    // coop-natsplit (Jep, 2026-10-29: the whole NAT connection settled at the menu, no Steam play by
                    // itself): no code in the lobby (yet: the host puts it there once its STUN answers): look again every
                    // 2 s within the search's 20 s, then NAT > Code's entry with a note. Twin nat_steam_fallback: the relay.
                    COOP_LOCAL_FN(own) static auto next = std::chrono::steady_clock::time_point{};
                    const auto  now = std::chrono::steady_clock::now();

                    if (now < next) {
                        return;
                    }
                    next = now + std::chrono::seconds(2);
                    std::fprintf(stderr, "netplay: nat: no code in the host's lobby yet (%lld ms): looking again\n", NatSince());
                    NetSteamFindReset();
                    if (NatSince() >= kNatLobbySearchMs) {
                        NetSteamStop("NAT > Steam: no code in the host's lobby");
                        g_nat = 2;
                        g_nat_steam_host = 0;
                        g_punch = PunchLog{};
                        g_entry.steam = false;
                        g_entry.code = true;
                        g_entry.port = false;
                        g_entry.text.clear();
                        g_entry.note = "The host's game gave no NAT code: type the code shown on their screen";
                        std::fprintf(stderr, "netplay: nat: no code in the host's lobby in %d s: Join > NAT > Code instead\n", kNatLobbySearchMs / 1000);
                    }
                    return;
                } else {
                    std::fprintf(stderr, "netplay: nat: no code in the host's lobby: the Steam relay\n");
                }
            }
            g_entry.open = false;
            g_entry.swallow = true;
            g_entry.steam = false;
            g_join_peer = peer;
            g_join_picked = true;
            std::fprintf(stderr, "netplay: Steam friend chosen: %s (%s)\n", name, peer);
            std::fprintf(stderr, "netplay: Join picked on the main menu (mode %d)\n", (int) mode);
            return;
        }

        // coop-natsplit (Jep's 2026-10-28 play: his friend's NAT > Steam found no lobby, as it looked once before his game
        // was up, and fell to the address box, whose join by address his router never lets in): NAT > Steam looks again
        // every 2 s for 20 s, then turns to NAT > Code, the way that gets through without Steam.
        // DC_NETPLAY_MUTATE=nat_no_lobby_ip (twin): the address box at once, as before.
        COOP_LOCAL_FN(own) static auto again = std::chrono::steady_clock::now();

        if (found < 0 && g_nat == 4 && !NetplayMutated("nat_no_lobby_ip")) {
            const auto now = std::chrono::steady_clock::now();

            if (NatSince() < kNatLobbySearchMs) {
                if (now >= again) {
                    again = now + std::chrono::seconds(2);
                    NetSteamFindReset();
                }
                found = 0;
            } else {
                NetSteamStop("NAT > Steam found no lobby");
                g_nat = 2;
                g_nat_friend.clear();
                g_punch = PunchLog{};
                g_entry.steam = false;
                g_entry.code = true;
                g_entry.port = false;
                g_entry.text.clear();
                g_entry.note = "No friend hosting on Steam: type the host's NAT code (shown on their screen)";
                std::fprintf(stderr, "netplay: nat: no friend's lobby in %d s: Join > NAT > Code instead\n", kNatLobbySearchMs / 1000);
                return;
            }
        }
        if (found < 0) {
            g_entry.steam = false;
            g_entry.note = NetSteamStatus();
        }

        if ((down & (kInputCircle | kInputTriangle)) == 0) {
            return;
        }
        g_entry.steam = false;
    }

    // coop-lobby: the entry's Square opens JOIN > STEAM's list of friends hosting (coop-lobbysteam: a friend is picked there,
    // never the first found joined); the entry closes for it.
    if ((down & kInputSquare) && !g_entry.code) {
        g_entry.open = false;
        g_entry.swallow = true;
        g_entry_steam_list = true;
        std::fprintf(stderr, "netplay: address entry: Square opens Join > Steam's list\n");
        return;
    }

    if (down & (kInputCircle | kInputTriangle)) {
        g_entry.open = false;
        g_entry.swallow = true;
        g_entry.port = false;
        std::fprintf(stderr, "netplay: address entry closed\n");
        // A Steam search closed without a join: Steam goes (unless Host > Steam still wants it).
        if (g_host_via != 2 && !NetplayMutated("steam_kept")) {
            NetSteamStop("the join closed");
        }
        if (g_entry.code) {
            g_entry.code = false;
            g_nat = 0;
            g_nat_friend.clear();
            if (g_host_via == 4) {
                g_host_via = 0;
            }
        }
        if (g_host_via == 0) {
            MenuOnline(false);
        }
        return;
    }

    if ((down & (kInputCross | kInputStart)) && g_entry.code) {
        std::string friend_address;

        if (!NatDecode(g_entry.text, friend_address)) {
            g_entry.note = "A code is 8 or 10 characters, 0-9 and letters but B, I, L, O, S, Z (the dash optional)";
            return;
        }
        g_entry.open = false;
        g_entry.swallow = true;
        g_entry.code = false;
        if (g_nat == 1) {
            g_nat_friend = friend_address;
            std::fprintf(stderr, "netplay: nat: friend's code taken: %s\n", friend_address.c_str());
        } else {
            g_join_peer = friend_address;
            std::fprintf(stderr, "netplay: nat: host's code taken: %s\n", friend_address.c_str());
            // coop-lobby (Jep, 2026-10-30: no Rejoin button; the entries remember their last value through a close).
            dc::platform::Config config = dc::platform::ConfigGet();

            config.netplay_last_code = g_entry.text;
            ConfigChange(config);
            if (!NetplayMutated("no_join")) {
                g_join_picked = true;
                std::fprintf(stderr, "netplay: Join picked on the main menu (mode %d)\n", (int) mode);
            }
        }
        return;
    }

    if (down & (kInputCross | kInputStart)) {
        // coop-upnp: "address:port" too (the port a host's router forwarded by UPnP, when not the usual one).
        const std::size_t colon = g_entry.port ? g_entry.text.find(':') : std::string::npos;
        const std::string address = g_entry.text.substr(0, colon);
        const int         port = colon == std::string::npos ? 0 : std::atoi(g_entry.text.c_str() + colon + 1);

        if (!NetSocketValidAddress(address.c_str())) {
            g_entry.note = "Not an address: four numbers with dots, like 192.168.1.23";
            return;
        }
        if (colon != std::string::npos && (port <= 0 || port > 65535)) {
            g_entry.note = "The port after the colon is a number from 1 to 65535, like :47201";
            return;
        }

        g_entry.open = false;
        g_entry.swallow = true;
        g_entry.port = false;
        g_join_peer = colon != std::string::npos ? address + ":" + std::to_string(port) : address;

        // Remembered for next time (the address alone: Join > IP starts from it too).
        dc::platform::Config config = dc::platform::ConfigGet();

        config.netplay_peer = address;
        ConfigChange(config);
        std::fprintf(stderr, "netplay: address typed: %s\n", g_join_peer.c_str());

        if (!NetplayMutated("no_join")) {
            g_join_picked = true;
            std::fprintf(stderr, "netplay: Join picked on the main menu (mode %d)\n", (int) mode);
        }
    }
}
} // namespace

bool NetplayTitleEntryOpen() {
    if (!g_entry.open && g_entry.swallow) {
        if ((OwnInput(2).buttons & (kInputCross | kInputStart | kInputCircle | kInputTriangle)) == 0) {
            g_entry.swallow = false;
        }
        return true;
    }

    return g_entry.open;
}

bool NetplayTitleJoin(bool pressed) {
    if (g_link.started || !JoinMenu()) {
        return g_link.started && JoinMenu();
    }

    if (Settings().one_client) {
        // Steam only while it is in use (Jep, 2026-10-21): not from the title on any more; Host > Steam, Join > Steam or
        // the entry's Square start it, and an invite accepted in Steam is taken once Steam is up (Join > Steam).
        if (!g_entry.open && !g_join_picked && NetSteamInvited() && !NetplayMutated("no_invite")) {
            g_entry.open = true;
            g_entry.steam = true;
            g_entry.note.clear();
            g_entry.last = OwnInput(2).buttons;
            std::fprintf(stderr, "netplay: Steam invite: joining from the main menu\n");
            SteamAsNat(4, "a Steam invite"); // coop-natonly
        }

        if (g_entry.open) {
            EntryStep(OwnInput(2).buttons);
        } else if (pressed && !g_join_picked) {
            g_entry.last = OwnInput(2).buttons;
            EntryOpen();
        }

        return g_join_picked || g_entry.open;
    }

    if (pressed && !g_join_picked && !NetplayMutated("no_join")) {
        g_join_picked = true;
        std::fprintf(stderr, "netplay: Join picked on the main menu (mode %d)\n", (int) mode);
    }

    return g_join_picked;
}

const char *NetplayTitleNote() {
    return !g_title_note.empty() && std::chrono::steady_clock::now() < g_title_note_until ? g_title_note.c_str() : "";
}

const char *NetplaySeatRefused() {
    return g_seat_refused.c_str();
}

void NetplayDrawTitleJoin() {
    if (!JoinMenu()) {
        return;
    }

    char line[160];

    char under[160] = "";
    const char *here = NetSocketLocalAddress();

    if (g_link.started && NetplayHandedTitleHeld()) {
        std::snprintf(line, sizeof line, "Joining player 1..."); // coop-p2boot: no address (her window's 127.0.0.1)
    } else if (g_link.started) {
        std::snprintf(line, sizeof line, "%s", g_link.status);
        if (g_nat == 2) {
            const std::string own = NatOwnCode();

            std::snprintf(under, sizeof under, "%s", !own.empty() ? ("Your code for the host: " + own).c_str() : "Finding your internet address...");
        }
    } else if (Settings().one_client && g_entry.open && g_entry.code) {
        const std::string own = NatOwnCode();

        if (g_nat == 1) {
            std::snprintf(line, sizeof line, "%s", !own.empty() ? ("Your code: " + own + "  (send it to your friend)").c_str() : "Finding your internet address...");
            std::snprintf(under, sizeof under, "%s", !g_entry.note.empty() ? g_entry.note.c_str() : ("Friend's code: " + g_entry.text + "_   Cross: done  Circle: back").c_str());
        } else {
            std::snprintf(line, sizeof line, "Host's code: %s_", g_entry.text.c_str());
            std::snprintf(under, sizeof under, "%s", !g_entry.note.empty() ? g_entry.note.c_str() : "Up/Down: 0-9, A-Y  Right: add  Left: delete  Cross: join  Circle: back");
        }
    } else if (Settings().one_client && g_entry.open) {
        if (g_entry.steam) {
            std::snprintf(line, sizeof line, "%s", NetSteamStatus());
            std::snprintf(under, sizeof under, "Looking for a Steam friend hosting Dark Cloud co-op  (Circle: back)");
        } else {
            std::snprintf(line, sizeof line, "Join at: %s_", g_entry.text.c_str());
            std::snprintf(under, sizeof under, "%s",
                          !g_entry.note.empty() ? g_entry.note.c_str()
                                                : "Up/Down: digit  Right: add  Left: delete  Cross: join  Circle: back");
        }
    } else if (Settings().one_client) {
        // coop-titlehint (2026-11-12): no hint text under the title's copyright lines any more (the "Online: MULTIPLAYER to host
        // or join" line and the Host-by-IP / Steam / Local hosting lines said nothing the menu rows and the lobby do not).
        // Kept: what the player needs there to act or to know why a join failed: the NAT code once Host > NAT is picked, the
        // Steam-is-down warning, and the note for a given-up join (coop-natsplit). Plain START / an idle menu draws nothing.
        line[0] = '\0';
        // DC_NETPLAY_MUTATE=title_hint (a test's twin): the idle hint back, as before.
        if (TestEnvIs("DC_NETPLAY_MUTATE", "title_hint")) {
            std::snprintf(line, sizeof line, "Online: MULTIPLAYER to host or join");
            std::snprintf(under, sizeof under, "SELECT joins by address (this PC: %s)", here[0] != '\0' ? here : "no network");
        }
        if (!g_title_note.empty() && std::chrono::steady_clock::now() < g_title_note_until) {
            std::snprintf(line, sizeof line, "%s", g_title_note.c_str());
        }
        if (g_host_via == 4) {
            std::snprintf(line, sizeof line, "NAT: your code %s", NatOwnCode().c_str());
            std::snprintf(under, sizeof under, "Friend's code taken (%s): start or load a game", g_nat_friend.c_str());
        } else if ((g_host_via == 2 || g_host_via == 5) && NetSteamSelf() == 0) {
            // Steam is not up for this game (no steam_api64.dll, Steam not running, ...): said, not hosted offline in silence.
            COOP_LOCAL_FN(log) static bool said = false;

            if (!said) {
                said = true;
                std::fprintf(stderr, "netplay: title menu: Host > Steam but Steam is not up: %s\n", NetSteamStatus());
            }
            const char *why = NetSteamStatus();

            std::snprintf(line, sizeof line, "Steam is not available: %s", std::strncmp(why, "Steam: ", 7) == 0 ? why + 7 : why);
            std::snprintf(under, sizeof under, "Start or load still hosts by IP (this PC: %s); for Steam, start Steam and the game again",
                          here[0] != '\0' ? here : "no network");
        }
    } else {
        std::snprintf(line, sizeof line, "Online: press SELECT to join player 1 at %s", Settings().peer.c_str());
    }

    // What the title draws under its copyright lines, as lines (0 on an idle menu, 2026-11-12), logged on each change.
    COOP_LOCAL_FN(log) static int lines_said = -1;
    const int  lines = (line[0] != '\0' ? 1 : 0) + (under[0] != '\0' ? 1 : 0);

    if (lines != lines_said) {
        lines_said = lines;
        std::fprintf(stderr, "netplay: title notice lines: %d\n", lines);
    }
    if (lines == 0) {
        return;
    }

    dc::text::caption::LineStyle style;

    style.status_font = true;
    style.edge_width = 1.5f;
    if (line[0] != '\0') {
        dc::text::caption::DrawLine(line, 320.0f, NetplayTitleNoticeY(0), 10.0f, 1.0f, 560.0f, style, 1.0f, 1.0f, nullptr); // centred
    }

    if (under[0] != '\0') {
        dc::text::caption::DrawLine(under, 320.0f, NetplayTitleNoticeY(1), 8.0f, 1.0f, 560.0f, style, 1.0f, 1.0f, nullptr);
    }
    COOP_LOCAL_FN(log) static std::string said;
    if (said != line) {
        said = line;
        std::fprintf(stderr, "netplay: title notice at %.0f and %.0f (the trademark lines end at %d): %s | %s\n", NetplayTitleNoticeY(0), NetplayTitleNoticeY(1),
                     kTitleTrademarkBottom, line, under);
        std::fprintf(stderr, "netplay: title notice band: %s\n", NetplayTitleNoticeBand() ? "drawn" : "none");
    }
}

bool NetplayTitleNoticeBand() {
    // DC_NETPLAY_MUTATE=notice_band (a test's twin): the band under the lines in their new place too, as the merge left it.
    return TestEnvIs("DC_NETPLAY_MUTATE", "notice_old_place") || TestEnvIs("DC_NETPLAY_MUTATE", "notice_band");
}

float NetplayTitleNoticeY(int which) {
    // Under the title's trademark and copyright lines (the "start" picture's lower half, drawn at MENU_Y(362): its two
    // lines end 56 texels down it, screen row 434, their soft edge 436), so they stay legible (Jep, 2026-10-24); on the
    // 480-row screen with a margin. DC_NETPLAY_MUTATE=notice_old_place (a test's twin): over them, as before.
    if (TestEnvIs("DC_NETPLAY_MUTATE", "notice_old_place")) {
        return which == 0 ? 410.0f : 426.0f;
    }
    return which == 0 ? 446.0f : 460.0f;
}

// The online launchers' settings, for this session only (config.json keeps its own): co-op and catch-up (MenuOnline).
// (coopoptions: own bags and the keyboard are always on now.)
void OnlineSession(dc::platform::Config &config) {
    config.coop = true;
    config.netplay_catchup = true;
}

void OnlineSessionRestore(dc::platform::Config &config, const dc::platform::Config &saved) {
    config.coop = saved.coop;
    config.netplay_catchup = saved.netplay_catchup;
}
namespace {

// coop-pt1111p: this copy's run-only settings in one session (ConfigSetSession keeps one): the title's online ones (MenuOnline) and,
// on a joiner, the host's it took (NetplayHelloAdopt). Each kept out of config.json by its restore.
bool g_adopt_session = false;
COOP_LOCAL(g_adopt_session, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");

// coop-soakjoin (soak seed 1545, a join's DESYNC at tick 1980): the shared settings (the adopted keys, which the checksum reads
// as NetplaySettingsHash) change on every copy on one tick. Each player's menus are local (Jep 11-07), and a menu's Options page
// changed them with ConfigChange on its own copy alone: the host's Clock turned off there and nowhere else, the next compare
// was out of sync and the resync (a load for both) carried his settings over. Linked, a change of one now goes out as a command
// (kCmdSetting) and runs on no copy before that command's tick: the running settings keep the ones every copy shares
// (g_shared). Player 1's change is sent; player 2's is not (whose changes count for the pair is Jep's call, asked 11-17): it
// snaps back, as the resync made it, without the resync. DC_NETPLAY_MUTATE=settings_unshared (the fix-off): changed at once
// on the changer's copy alone, as before.
bool                 g_shared_session = false; // from the first link of a session to its end: the shared keys are kept
COOP_LOCAL(g_shared_session, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
enum SharedMode { kSharedChange, kSharedTake, kSharedKeep };
SharedMode           g_shared_mode = kSharedChange; // take: a link's adopt or a command sets them; keep: the session's own set
COOP_LOCAL(g_shared_mode, "this copy's link: its title, session and quit machinery (agreed by the link's messages)");
bool                 g_shared_keep_file = false;    // another player's change: this copy's config.json keeps its own
COOP_LOCAL(g_shared_keep_file, "another player's change: this copy's config.json keeps its own");

void RunSession(dc::platform::Config &config) {
    if (g_menu_online) {
        OnlineSession(config);
    }
    // (the adopted keys need no apply: the running settings hold the host's from the adopt's change on, and a later change of
    // them is this run's too)
    if (!g_shared_session) {
        return;
    }
    if (g_shared_mode == kSharedKeep) { // (the session set again: from config.json's values, which are no change of anyone's)
        NetplayHelloAdoptedKeys(config, g_shared);
        return;
    }
    if (g_shared_mode == kSharedTake || !g_link.up || NetplayMutated("settings_unshared")) {
        NetplayHelloAdoptedKeys(g_shared, config);
        return;
    }
    for (int key = 0; key < NetplaySharedKeyCount(); key++) {
        const std::uint32_t want = NetplaySharedKeyGet(config, key);

        if (want == NetplaySharedKeyGet(g_shared, key)) {
            continue;
        }
        if (g_link.player.host()) {
            NetCommand command;

            command.kind = kCmdSetting;
            command.a = (std::uint8_t) key;
            command.c = want;
            NetplayQueueCommand(command);
            std::fprintf(stderr, "netplay: settings: this copy's %s changed to %u at link tick %lld: sent, every copy runs by it from its tick\n",
                         NetplaySharedKeyName(key), (unsigned) want, (long long) g_link.tick);
        } else {
            std::fprintf(stderr, "netplay: settings: this copy's %s changed to %u at link tick %lld: player 1's settings are the pair's, kept %u\n",
                         NetplaySharedKeyName(key), (unsigned) want, (long long) g_link.tick, (unsigned) NetplaySharedKeyGet(g_shared, key));
        }
    }
    NetplayHelloAdoptedKeys(config, g_shared);
}

void RunSessionRestore(dc::platform::Config &config, const dc::platform::Config &saved) {
    if (g_menu_online) {
        OnlineSessionRestore(config, saved);
    }
    if (g_adopt_session || (g_shared_session && g_shared_keep_file)) {
        NetplayHelloAdoptedKeys(config, saved);
    }
}

void RunSessionSet() {
    const bool       on = g_menu_online || g_adopt_session || g_shared_session;
    const SharedMode was = std::exchange(g_shared_mode, kSharedKeep);

    ConfigSetSession(on ? RunSession : nullptr, on ? RunSessionRestore : nullptr);
    g_shared_mode = was;
}

// kCmdSetting on every copy, on its tick: the key's value runs from here (and, on the copy that changed it, is in its config.json).
void ApplySetting(int player, const NetCommand &command, std::int64_t tick) {
    if (command.a >= NetplaySharedKeyCount()) {
        return;
    }
    dc::platform::Config config = dc::platform::ConfigGet();

    NetplaySharedKeySet(config, command.a, command.c);
    const SharedMode was = std::exchange(g_shared_mode, kSharedTake);

    g_shared_keep_file = player != g_link.player.n();
    dc::platform::ConfigChange(config);
    g_shared_keep_file = false;
    g_shared_mode = was;
    std::fprintf(stderr, "netplay: settings: player %d's %s is %u on this copy from link tick %lld (settings hash %08x)\n", player,
                 NetplaySharedKeyName(command.a), (unsigned) command.c, (long long) tick, NetplaySettingsHash());
}
} // namespace

// coop-settings: kCmdOwnOptions on every copy, on its tick: the sender's own options (a = the bits) from here.
static void ApplyOwnOptions(int player, const NetCommand &command, std::int64_t tick) {
    if (player < 1 || player > coop::kMaxPlayers) {
        return;
    }
    g_player_options[player - 1] = command.a;
    std::fprintf(stderr, "netplay: player %d's own options on this copy from link tick %lld: quick select %s, swap keeps lock-on %s, QTE always win %s, message speed %s\n",
                 player, (long long) tick, (command.a & kOptQuickSelect) != 0 ? "on" : "off", (command.a & kOptKeepsLock) != 0 ? "on" : "off",
                 (command.a & kOptQteWin) != 0 ? "on" : "off", (command.a & kOptFastMessages) != 0 ? "fast" : "normal");
}

// coop-six5 U6: kCmdProfileName on every copy, on its tick: six bytes of the sender's profile name, piece a.
static void ApplyProfileName(int player, const NetCommand &command, std::int64_t tick) {
    const int piece = command.a;

    if (player < 1 || player > coop::kMaxPlayers || piece > 2) {
        return;
    }
    char                *name = g_player_names[player - 1];
    const unsigned char  bytes[6] = {(unsigned char) (command.b & 0xFF), (unsigned char) (command.b >> 8), (unsigned char) (command.c & 0xFF),
                                     (unsigned char) (command.c >> 8),   (unsigned char) (command.c >> 16), (unsigned char) (command.c >> 24)};

    for (int i = 0; i < 6 && piece * 6 + i < 16; i++) {
        name[piece * 6 + i] = (char) bytes[i];
    }
    name[16] = '\0';
    if (piece == 2) {
        std::fprintf(stderr, "netplay: player %d's profile name on this copy from link tick %lld: \"%s\"\n", player, (long long) tick, name);
        if (name[0] != '\0' && !NetplayMutated("names_from_hello")) {
            g_known_names[player - 1] = name; // (coop-samerules: kept for while apart, as a Hello's)
        }
    }
}

// coop-six5 U6: each tick of the link, this copy's own profile name goes out in its three pieces when the table's differs from it (a
// link's first ticks, after a take), again after 120 ticks if it has not landed by then.
void NetplayProfileNameTick(std::int64_t tick) {
    // coop-samerules test hook (DC_NETPLAY_TEST_NAMES=K): at link tick K, every copy says the name it shows for each player (NetplayShownName,
    // what every notice, question and row reads).
    if (static const int names_at = TestEnvInt("DC_NETPLAY_TEST_NAMES", -1); names_at >= 0 && tick == names_at) {
        std::string line;

        for (const coop::PlayerNum p : coop::Players()) {
            line += " " + std::to_string(p.n()) + " '" + NetplayShownName(p) + "'";
        }
        std::fprintf(stderr, "netplay: test: player %d's copy names the players:%s\n", (int) g_link.player.n(), line.c_str());
    }
    if (!g_link.up || CoopWorldsPairApart() || g_link.player.none() || NetplayMutated("profile_names_kept")) {
        return;
    }
    char own[17] = {};

    std::snprintf(own, sizeof own, "%s", coop::lobby::OwnName().c_str());
    if (std::strncmp(g_player_names[g_link.player.get().slot()], own, 16) == 0 || (g_own_name_sent >= 0 && tick >= g_own_name_sent && tick < g_own_name_sent + 120)) {
        return;
    }
    for (int piece = 0; piece < 3; piece++) {
        unsigned char bytes[6] = {};
        NetCommand    command;

        for (int i = 0; i < 6 && piece * 6 + i < 16; i++) {
            bytes[i] = (unsigned char) own[piece * 6 + i];
        }
        command.kind = kCmdProfileName;
        command.a = (std::uint8_t) piece;
        command.b = (std::uint16_t) (bytes[0] | bytes[1] << 8);
        command.c = (std::uint32_t) bytes[2] | (std::uint32_t) bytes[3] << 8 | (std::uint32_t) bytes[4] << 16 | (std::uint32_t) bytes[5] << 24;
        NetplayQueueCommand(command);
    }
    g_own_name_sent = tick;
}

// coop-settings: each tick of the link, this copy's own row goes out when the table's differs from its config (a link's first
// ticks, after a take, after a change in its Options), again after 120 ticks if it has not landed by then.
void NetplayOwnOptionsTick(std::int64_t tick) {
    if (!g_link.up || CoopWorldsPairApart() || g_link.player.none()) {
        return;
    }
    const std::uint8_t mine = OwnOptionBits();

    if (g_player_options[g_link.player.get().slot()] == mine || (g_own_options_sent >= 0 && tick >= g_own_options_sent && tick < g_own_options_sent + 120)) {
        return;
    }
    NetCommand command;

    command.kind = kCmdOwnOptions;
    command.a = mine;
    NetplayQueueCommand(command);
    g_own_options_sent = tick;
}

// coop-settings (Jep's option C, 11-17): Time Speed stays shared, set by player 1 (every copy's town clock reads it; Message Speed was
// shared too till coop-wave2 made it each player's own for their own talks). On another player's copy, from a session's first link to its end, the Options screen
// draws those rows dimmed, refuses their Left and Right with the game's refusal and says in its help line who sets them
// (port/src/options/screen.cpp, draw.cpp). Before, her change went through on her screen and snapped back (coop-soakjoin's interim).
// coopoptions: every shared key (NetplaySharedKeyName, the ones a link carries as kCmdSetting) that has an Options row: Time Speed,
// Message Speed, and the Co-op page's Trade Only Together (game.coop_swap_same_zone).
bool CoopOptionRowHostSet(const char *key) {
    if (!g_shared_session || g_link.player.host() || key == nullptr) {
        return false;
    }
    for (int k = 0; k < NetplaySharedKeyCount(); k++) {
        if (std::strcmp(key, NetplaySharedKeyName(k)) == 0) {
            return true;
        }
    }
    return false;
}

// coop-soakjoin: a link is up: the shared keys from here are those running now (the joiner's are the host's it adopted).
void NetplaySharedSettingsLinked() {
    COOP_LOCAL_FN(own) static bool handler = false;

    if (!handler) {
        handler = true;
        NetplaySetCommandHandler(kCmdSetting, ApplySetting);
        NetplaySetCommandHandler(kCmdOwnOptions, ApplyOwnOptions); // coop-settings
        NetplaySetCommandHandler(kCmdProfileName, ApplyProfileName); // coop-six5 U6
    }
    NetplayHelloAdoptedKeys(g_shared, dc::platform::ConfigGet());
    if (!g_shared_session) {
        g_shared_session = true;
        RunSessionSet();
    }
}

// coop-soakjoin: the session over (Quit Game): this copy's settings its own to change again.
void NetplaySharedSettingsEnded() {
    if (g_shared_session) {
        g_shared_session = false;
        RunSessionSet();
    }
}

// A copy's adopt of the host's settings (NetplayHelloAdopt's ConfigChange): taken as they come, never a change of its player's.
void NetplaySharedSettingsTaking(bool on) {
    g_shared_mode = on ? kSharedTake : kSharedChange;
}

void NetplayAdoptSession(bool on) {
    if (NetplayMutated("adopt_saved") || on == g_adopt_session) {
        return;
    }
    g_adopt_session = on;
    RunSessionSet();
    std::fprintf(stderr, on ? "netplay: the host's settings are this run's (config.json keeps this copy's own)\n"
                            : "netplay: this copy's own settings again (the host's were this run's)\n");
}
namespace netplay_internal {

// A plain copy (no online setting) goes online for the title's Multi-player, or back to single player. Only at the
// title: nothing has linked, so the link may start again from there.
void MenuOnline(bool on) {
    if (TestEnvInt("DC_NETPLAY", dc::platform::ConfigGet().netplay) != 0 || on == g_menu_online) {
        return;
    }

    g_menu_online = on;
    g_link.started = false;
    g_role = 0;
    g_join_picked = false;
    if (!NetplayMutated("no_session")) {
        RunSessionSet(); // (coop-pt1111p: with the adopted keys, when a joiner's)
    }
    if (on) {
        // As the LAN pack's launcher sets before the game starts: Xbox pads over raw HID (SDL applies these as they change).
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX, "1");
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX_ONE, "1");
    }
    std::fprintf(stderr, on ? "netplay: title menu: online for this session (co-op, own bags, catch-up, keyboard; config.json unchanged)\n"
                            : "netplay: title menu: single player again\n");
}
} // namespace netplay_internal

bool NetplayTitleMenuShown() {
    // A plain copy shows it too: one client on demand.
    if (TestEnvInt("DC_NETPLAY", dc::platform::ConfigGet().netplay) == 0) {
        return true;
    }
    return Settings().one_client && JoinMenu();
}

void NetplayTitleOpenJoin(bool steam) {
    if (!NetplayTitleMenuShown() || g_join_picked || g_entry.open) {
        return;
    }
    MenuOnline(true);
    if (g_link.started) {
        return;
    }

    // What SELECT (and its Square) opens; the buttons held now are not read as presses there.
    g_entry.last = OwnInput(2).buttons;
    EntryOpen();
    std::fprintf(stderr, "netplay: title menu: Join > %s\n", steam ? "Steam" : "IP");

    if (steam) {
        NetSteamFindReset();
        g_entry.steam = true;
        std::fprintf(stderr, "netplay: looking for a Steam friend hosting\n");
        SteamAsNat(4, "Join > Steam"); // coop-natonly (NAT > Steam's own pick sets it again, the same)
    }
}

void NetplayTitleHost(int via) {
    const int  was = g_host_via;
    const bool steam = via == 2;

    // coop-natonly: Host > Steam is NAT > Steam's host (its lobby carries this host's code; play goes direct).
    if (via == 2 && SteamAsNat(3, "Host > Steam")) {
        via = 5;
    }

    if (via == 3) {
        g_local_pad = ActivePad();
        std::fprintf(stderr, "netplay: local: player 1 plays controller %d\n", g_local_pad + 1);
    }

    MenuOnline(via != 0);
    if (via == 0) {
        g_nat = 0;
        g_nat_friend.clear();
    }

    g_host_via = via;
    // Host > Steam starts Steam now (Spacewar shows, the line under the menu says if it cannot); leaving it stops it.
    if (via == 2 || via == 5) {
        NetSteamStart();
    } else if ((was == 2 || was == 5) && !NetplayMutated("steam_kept")) {
        NetSteamStop("Host > Steam left");
    }
    std::fprintf(stderr, "netplay: title menu: Host > %s\n", steam ? "Steam (start or load a game to host)" : via == 1 ? "IP (start or load a game to host)" : via == 3 ? "Local (start or load a game; player 2's copy follows)" : "none (back)");
}

void NetplayTitleNat(int role) {
    if (!NetplayTitleMenuShown() || g_join_picked || g_entry.open) {
        return;
    }
    MenuOnline(true);
    g_nat = role;
    g_nat_friend.clear();
    g_punch = PunchLog{};
    g_nat_times = NatSteamTimes{};
    NatSince();
    if (role == 1) {
        // Hosting: player 1's socket now, so STUN finds the router's mapping the link will keep (NetSocketOpen).
        const LinkSettings settings = Settings();
        const char        *stun = TestEnv("DC_NETPLAY_STUN");

        g_host_via = 4;
        if (NetSocketOpen(settings.port + 1, "any", settings.port + 2)) {
            NetSocketStunStart(stun != nullptr ? stun : "stun.l.google.com:19302", settings.port + 1);
            if (UpnpOn()) { // coop-upnp: the code then carries the forwarded port
                NetUpnpStart(settings.port + 1);
            }
        }
    }
    g_entry.last = OwnInput(2).buttons;
    g_entry.open = true;
    g_entry.code = true;
    g_entry.steam = false;
    // coop-lobby: Join > Code opens with the code joined last (config), so a rejoin is Cross.
    g_entry.text = role == 2 ? dc::platform::ConfigGet().netplay_last_code : std::string();
    g_entry.note.clear();
    std::fprintf(stderr, "netplay: title menu: %s > NAT > Code%s\n", role == 1 ? "Host" : "Join", !g_entry.text.empty() ? " (the last code typed in)" : "");
}

// coop-lobby: the host's lobby listens as Host > IP and Host > Code did together (the code is the outside address in letters):
// player 1's socket opens now, STUN asks the outside address (the code) and UPnP asks the router for the port.
void NetplayLobbyListen(bool outside) {
    const LinkSettings settings = Settings();
    const char        *stun = TestEnv("DC_NETPLAY_STUN");

    MenuOnline(true);
    g_lobby_hosts = true;
    if (!NetSocketOpen(settings.port + 1, "any", settings.port + 2)) {
        std::fprintf(stderr, "netplay: lobby: cannot listen on UDP port %d\n", settings.port + 1);
        return;
    }
    // (a local-only lobby listens for its own windows' copies alone: no outside address, no router asked)
    if (outside && dc::platform::ConfigGet().netplay_wan_lookup) {
        NetSocketStunStart(stun != nullptr ? stun : "stun.l.google.com:19302", settings.port + 1);
    }
    if (outside && UpnpOn()) {
        NetUpnpStart(settings.port + 1);
    }
    std::fprintf(stderr, "netplay: lobby: listening on UDP port %d (STUN %s, UPnP %s)\n", settings.port + 1,
                 outside && dc::platform::ConfigGet().netplay_wan_lookup ? "asked" : "off", outside && UpnpOn() ? "asked" : "off");
}

int NetplayActivePad() {
    return ActivePad();
}

int NetplayOwnPad() {
    // coop-rumblepad: this copy's player (NetplayOwnPlayer: the link's, kept while it plays on alone, recording or not), never
    // NetplayLocalPlayer's 0 (link down) or 1 (any copy recording for a catch-up).
    const int player = coop::OwnPlayer().n();

    if (player != 0 && InputPadsMerged()) {
        return ActivePad(); // coop-padpick: a lone player's rumble goes to the controller in hand
    }

    return player != 0 ? OwnPad(player) : -1;
}

// The controller this copy's screens read (NetplayScreenPad; coop-padart: its button art): its player's own (OwnPad); a lone player's,
// the one last pressed (pad 0 is every controller); -1 none yet.
namespace {
int ScreenPlayer() {
    const int linked = coop::LinkPlayer().n();
    return linked != 0 ? linked : std::max(1, Settings().netplay);
}
} // namespace

int NetplayScreenPadIndex() {
    return InputPadsMerged() ? ActivePad() : OwnPad(ScreenPlayer());
}

InputPadState NetplayLobbyOwnPad() {
    return OwnInput(2);
}

// coop-optionspad (DCO-254, Jep's rc4 multi screen playtest 11-18): the controller a screen of this copy's own reads
// (Chronicle's Options screen, the menu pointer's hand back to the pad): this copy's player's own (OwnPad), as the game's own menus
// read it, never the first one opened. Kazarov's pad 0 is the first controller this process opened; a lobby that hands controllers
// out need not leave player 1 on it: Jep's lobby kept controller 2 for player 1 and handed controller 1 to player 2's window, so
// player 1's Options page read player 2's controller and his own was dead in it. A lone player's pad 0 is every controller
// (InputPadsMerged): kept. The keyboard folds into pad 0 alone (Kazarov's Compose), and only the window with the focus gets key
// events, so with another controller this copy's own its keys are added here: they stay this window's.
// DC_NETPLAY_MUTATE=screen_first_pad (the test's twin): pad 0, as before.
InputPadState NetplayScreenPad() {
    if (InputPadsMerged() || NetplayMutated("screen_first_pad")) {
        return InputGetPad(0);
    }
    const int     player = ScreenPlayer();
    const int     pad = NetplayScreenPadIndex();
    InputPadState state = pad >= 0 ? InputGetPad(pad) : Neutral();

    if (pad != 0) {
        InputKeyboardMouse held;
        int                count = 0;

        if (const bool *keys = SDL_GetKeyboardState(&count)) {
            for (int scancode = 0; scancode < count; ++scancode) {
                if (keys[scancode]) {
                    held.keys.push_back(scancode);
                }
            }
        }
        if (!held.keys.empty()) {
            const InputPadState typed = InputApplyKeyboardMouse(Neutral(), held);

            state.buttons |= typed.buttons | typed.stick_dpad;
        }
    }
    if (COOP_LOCAL_FN(log) static int said = -2; said != pad) {
        said = pad;
        std::fprintf(stderr, "netplay: screens read controller %d (player %d's own)\n", pad + 1, player);
    }
    return state;
}

void NetplayLobbyHandOff(int seat, int host_pad, int pad, std::uint64_t identity) {
    g_handoffs.push_back(HandOff{seat, host_pad, pad, identity});
}

void NetplayLobbyHandOffSplit(int seat, int host_pad, int pad, std::uint64_t identity, const char *session, int view) {
    g_handoffs.push_back(HandOff{seat, host_pad, pad, identity, session != nullptr ? session : "", view});
}

void NetplayLobbyPinPad(int pad) {
    // DC_LOBBY_MUTATE=pad_follows (l-lobby -Case pads' twin): no pin, the controller last pressed as before.
    if (TestEnvIs("DC_LOBBY_MUTATE", "pad_follows") || pad == g_lobby_pad) {
        return;
    }
    g_lobby_pad = pad;
    if (pad >= 0) {
        std::fprintf(stderr, "netplay: lobby: this copy plays controller %d alone\n", pad + 1);
    } else {
        std::fprintf(stderr, "netplay: lobby: closed, the controller last pressed again\n");
    }
}

void NetplayLobbyStartedWindow(int host_pad) {
    g_lobby_spawned = true;
    g_local_pad = host_pad;
    std::fprintf(stderr, "netplay: lobby: a window started for a player on this PC; this copy keeps controller %d\n", host_pad + 1);
}

const char *NetplayLobbyCode() {
    COOP_LOCAL_FN(own) static std::string code;

    // coop-reds2 (mp-nat's "A's code shown in its lobby before its start"): DC_NETPLAY_MUTATE=lobby_code_none (twin): the
    // lobby never has this copy's code to show ("..."), as if STUN never answered.
    if (NetplayMutated("lobby_code_none")) {
        code.clear();
        return code.c_str();
    }
    // (test hook DC_NETPLAY_TEST_LOBBY_CODE=a.b.c.d:port: the code of that address, made as this PC's is (NatCode), with no STUN server)
    if (static const char *const fake = TestEnv("DC_NETPLAY_TEST_LOBBY_CODE"); fake != nullptr) {
        const char *colon = std::strrchr(fake, ':');

        code = colon != nullptr ? NatCode(std::string(fake, colon).c_str(), std::atoi(colon + 1)) : "";
        return code.c_str();
    }
    code = NatOwnCode();
    return code.c_str();
}

// coop-lobby (plan 4.3a): the host's Friend's code: the host punches towards that code's address until the link is up (as
// Host > Code did), so a friend behind a closed router gets in. False when the code does not decode.
bool NetplayLobbyFriendCode(const char *code) {
    std::string address;

    if (code == nullptr || !NatDecode(code, address)) {
        std::fprintf(stderr, "netplay: lobby: friend's code %s does not decode\n", code != nullptr ? code : "(none)");
        return false;
    }
    g_nat = 1;
    g_nat_friend = address;
    g_punch = PunchLog{};
    NatSince();
    // coop-reds1109: the first punch goes out as the code is taken, not at the next net tick, whose socket read comes before
    // its punch: a friend's datagram read first is from an address not yet sent to (a fresh one: "open (proven)").
    // (coop-pilot: its twin is friend_code_late; the old no_punch guard copied here made the registry count no_punch as added,
    // and no test turns no_punch on)
    if (const std::size_t colon = address.rfind(':'); colon != std::string::npos && !NetplayMutated("friend_code_late")) {
        NetSocketPunch(address.substr(0, colon).c_str(), std::atoi(address.c_str() + colon + 1));
    }

    dc::platform::Config config = dc::platform::ConfigGet();

    config.netplay_last_code = code;
    ConfigChange(config);
    std::fprintf(stderr, "netplay: lobby: friend's code taken: %s, punching towards it\n", address.c_str());
    return true;
}

// coop-lobby: this copy's lobby identity (game.netplay_player_id): made once at random and kept in its own config.json (its
// save folder's, never another copy's), so a rejoin by the same way gets its seat, character and bag back.
std::uint64_t NetplayPlayerId() {
    COOP_LOCAL_FN(own) static std::uint64_t id = 0;

    if (id != 0) {
        return id;
    }
    // A Multi screen seat's copy: its lobby seat's identity (DC_NETPLAY_PLAYER_ID, the lobby's hand-off), never kept.
    const char       *handed = std::getenv("DC_NETPLAY_PLAYER_ID");
    if (handed != nullptr && std::strlen(handed) == 16 && (id = std::strtoull(handed, nullptr, 16)) != 0) {
        std::fprintf(stderr, "netplay: player id %s (the lobby's seat)\n", handed);
        return id;
    }
    const std::string kept = dc::platform::ConfigGet().netplay_player_id;

    id = kept.size() == 16 ? std::strtoull(kept.c_str(), nullptr, 16) : 0;
    if (id == 0) {
        std::random_device rd;

        id = ((std::uint64_t) rd() << 32) ^ rd();
        id = id != 0 ? id : 1;

        char   text[17];
        dc::platform::Config config = dc::platform::ConfigGet();

        std::snprintf(text, sizeof text, "%016llx", (unsigned long long) id);
        config.netplay_player_id = text;
        ConfigChange(config);
        std::fprintf(stderr, "netplay: player id made: %s\n", text);
    }
    return id;
}

const char *NetplayLobbyFriend() {
    return g_nat_friend.c_str();
}

// coop-lobby + coop-lobbysteam (plan 4.3: Steam is the host's Select in the lobby): on starts Steam and opens the friends' lobby
// for six (NetSteamLobbyListen) as NAT > Steam's host (Steam hands the codes over, play goes direct); off closes it (and at
// the game's start, so the game does not show as Spacewar while playing: Jep's rule of 2026-10-21).
bool NetplayLobbySteam(bool on) {
    if (on) {
        SteamAsNat(3, "the lobby's Select");
        NetSteamStart();
        g_nat_published = false;
        // DC_NETPLAY_MUTATE=no_steam_lobby (mp-title-menu host-steam's twin): Steam starts but no lobby opens.
        const bool open = !NetplayMutated("no_steam_lobby") && NetSteamLobbyListen(true);

        std::fprintf(stderr, "netplay: lobby: Steam %s\n", open ? "listening" : NetSteamStatus());
        return open;
    }
    NetSteamLobbyListen(false);
    if (g_nat == 3) {
        g_nat = 0;
    }
    // Steam goes with it (Spacewar only while Steam is in use: Jep, 2026-10-21). DC_NETPLAY_MUTATE=steam_kept (mp-title-menu
    // host-steam-back's twin): left running, as Host > Steam's Back once did.
    if (!NetplayMutated("steam_kept")) {
        NetSteamStop("the lobby's Steam closed");
    }
    std::fprintf(stderr, "netplay: lobby: Steam closed\n");
    return false;
}

// The lobby started with Steam listening (its Select): Steam is carried into the game as NAT > Steam's host had it, so a
// friend can still join by Join > Steam after the start, Steam stops once a player 2 is linked directly, and starts again
// when they drop (coop-steamhelper, Jep 2026-10-30: "it should still just relaunch the helper when P2 disconnects"). The
// lobby's own Steam lobby closes here; the game's hosting opens the game's (NetSteamHost, g_host_via 5).
void NetplayLobbySteamToGame() {
    NetSteamLobbyListen(false);
    g_host_via = 5;
    // The game's lobby is a new one: its code goes on it again (mp-nat -Steam's first run, 2026-11-01: "this host's code in
    // the lobby" never came, the lobby's own publish counted as done). NAT > Steam's host from here on.
    g_nat = 3;
    g_nat_published = false;
    std::fprintf(stderr, "netplay: lobby: Steam carried into the game (NAT > Steam's host)\n");
}

// coop-wave7 (six-players.md wave 7: the third seat open): the players a game takes, six (kMaxPlayers): the lobby's seats, the host's star
// joiners past player 2 (StarJoinerAllowed), Host > Steam's lobby. DC_NETPLAY_TEST_PLAYERS=N (tests) names how many a run's host expects at
// its first link (StarJoinersHeard) and takes no more. DC_NETPLAY_MUTATE=players_two (twin): two, as before wave 7.
int NetplayLinkPlayers() {
    static const int players = TestEnv("DC_NETPLAY_TEST_PLAYERS") != nullptr ? std::clamp(TestEnvInt("DC_NETPLAY_TEST_PLAYERS", 2), 2, coop::kMaxPlayers)
                               : NetplayMutated("players_two")       ? 2
                                                                      : coop::kMaxPlayers;
    return players;
}

void NetplayLobbyJoinAsPlayer(coop::MaybePlayer player) {
    const coop::MaybePlayer seat = player;

    if (!seat.joiner() || player.n() > NetplayLinkPlayers() || g_link.player.host() || g_link.player == seat || g_link.up) {
        return;
    }
    std::fprintf(stderr, "netplay: lobby: the host's lobby gives this copy seat %d: it joins as player %d (was %d)\n", player.n(), player.n(), g_link.player.n());
    g_link.player = seat;
    g_link.peers[0].player = coop::kHost;
}

void NetplaySteamInvitesStop(const char *why) {
    const bool handshake = g_nat == 3 && !g_nat_friend.empty() && !g_link.up;

    NetSteamLobbyListen(false);
    if (g_nat == 3) {
        g_nat = handshake ? 1 : 0;
    }
    if (handshake) {
        std::fprintf(stderr, "netplay: lobby: Steam stops (%s); the friend's code already came (%s): the punch towards it goes on without Steam\n", why,
                     g_nat_friend.c_str());
    }
    NetSteamStop(why);
    std::fprintf(stderr, "netplay: lobby: Steam closed (%s)\n", why);
}

int NetplaySteamInvites() {
    if (g_nat != 3) {
        return 0;
    }
    if (g_nat_times.stopped) {
        // (paused only if Steam was up when the direct link shut it; a friend linked directly while Steam never came is still 1)
        return g_nat_times.was_up ? 3 : 1;
    }
    return NetSteamSelf() != 0 ? 2 : 1;
}

// Each lobby frame while Steam listens: the host's code on the lobby once STUN has it, a guest's code taken from Steam (the
// punch towards it then runs from NetplayTick), and the seat table as the lobby's data.
void NetplayLobbySteamTick(const void *data, int size) {
    const std::string seats((const char *) data, (std::size_t) size);

    if (!NetSteamListening()) {
        return;
    }
    const std::string own = NatOwnCode();

    if (!g_nat_published && !own.empty() && NetSteamLobbySet("nat", own.c_str())) {
        g_nat_published = true;
        std::fprintf(stderr, "netplay: lobby: this host's code on the Steam lobby: %s\n", own.c_str());
    }
    std::string heard;

    if (NatDecode(NetSocketNatHeard(), heard) && heard != g_nat_friend) {
        g_nat_friend = heard;
        std::fprintf(stderr, "netplay: lobby: a guest's code by Steam: %s (punching towards it)\n", heard.c_str());
    }
    COOP_LOCAL_FN(own) static std::string said;

    if (seats != said) {
        said = seats;
        NetSteamLobbySetData(seats);
    }
}

bool NetplayTitleTakeSteamList() {
    const bool wanted = g_entry_steam_list;

    g_entry_steam_list = false;
    return wanted;
}

bool NetplayQaStopSeen() {
    return QaStopSeen();
}

bool NetplayLobbyJoining() {
    return g_join_picked && g_link.started && !g_link.up && g_link.listening && g_role == 2;
}

// coop-p2boot (Jep's rc3 playtest 11-13: "Multiscreen mode opens the game up and starts loading to the main menu, which gives
// P2 time to start pressing buttons they shouldn't be"): the lobby's handed window is the seat going straight into the
// session, so until its first link has taken it to the host's place its title stays black, as the game is between a load's fade and its card (no logo, no
// menu, no mouse hand: the title's pointer takes clicks only on its logo and menu steps), with one plain line on the black:
// "Joining player 1...". Her controller already reached nothing there (coop-pt1106-batch's NetplayPad); the title looked
// live and waited for presses all the same. A friend's own copy is as before (its menu's Join). DC_NETPLAY_MUTATE=
// handed_live_title (twin): its title runs as before.
// coop-p2boot part 2 (coop_boot's CoopAreaCardWaited): UnderCardTick; pt4-areasplash: the hub's relay (HubUnderLoadTick).
void NetplayUnderCard() {
    UnderCardTick();
    HubUnderLoadTick();
}

bool NetplayHandedTitleHeld() {
    // (through the first link too, until its catch-up leaves the title for the host's place: no title fading in between)
    if (!HandedWindow() || g_sessions_over > 0 || g_links_up > 1 || (g_links_up == 1 && !g_link.up) || mode != GAME_MODE_TITLE || NetplayMutated("handed_live_title")) {
        return false;
    }
    COOP_LOCAL_FN(log) static bool said = false;

    if (!said) {
        said = true;
        std::fprintf(stderr, "netplay: local: the handed window's title stays black until its link (no logo, no menu): Joining player 1...\n");
    }
    return true;
}

bool NetplayLobbyServesSeatJoin() {
    if (!g_link.started || !g_link.up || !g_link.player.host() || mode == GAME_MODE_TITLE || NetplayMutated("star_lobby_shut")) {
        return false;
    }
    // coop-seattwo: any player the link can take: it asked for player 3 alone, and once player 2 had gone player 3 was the link's own: nobody
    // could join the game any more. DC_NETPLAY_MUTATE=seat_join_player_three (twin): as before.
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (StarJoinerAllowed(p) && (!NetplayMutated("seat_join_player_three") || p == coop::PlayerNum{3})) {
            return true;
        }
    }
    return false;
}

// coop-six wave 4 (4f, item 6): player p (2-6) plays in this host's lockstep, is due to, or its join is being served: its seat is not free
// in play (a game not started from the lobby has no seat table for its players).
// (S2) Player p's copy plays in this copy's lockstep at its tick, for the checksum: never in a state file's two-player sum (a saved moment's,
// g_sum_without_seats: the file was made with two copies, loaded with more), as the seats' part.
bool NetplayPlayerInCopies(coop::MaybePlayer player) {
    return g_link.up && !g_sum_without_seats && player.has() && (CopiesAt(g_link.tick) & CopyBit(player.get())) != 0;
}

// coop-six wave 4 (4g, W4): the host: the joiners whose copies play apart from its own (bit player - 1): linked, those a split took out of its
// lockstep (4e, star_left; not a pair's catch-up, not one joining it now); unlinked (the host apart), every joiner it knows. Each still a peer that has not left.
std::uint8_t NetplayApartFromHost() {
    std::uint8_t out = 0;

    if (!g_link.player.host() && g_link.up) {
        return 0;
    }
    // (coop-zonegroups: a group's players too, their links kept; not the group the host apart merges with, his pair layer's)
    const std::uint8_t pair = NetplayHostRelaysOnly() ? NetplayHostlessCopies() : 0;
    const std::uint8_t away = (std::uint8_t) (g_link.star_left | (NetplayPairStar() ? g_link.hostless & ~pair : 0));

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if (k < 0) {
            continue;
        }
        // (a split's Leave names the tick it went apart at: still a player, apart; a Leave without one is a quit)
        const Peer &peer = g_link.peers[k];

        // (coop-mainreds: not peer 0's player past 2: peer 0 is the link's own, its Hello flag cleared each pass, and a player past 2 takes it only
        // by its Hello (coop-stayer36b2): player 3 apart there was never apart from the host, its call's answer never sent. DC_NETPLAY_MUTATE=
        // peer0_as_player_two (twin): as before)
        // (coop-firstlink: nor one that gave up its join back into the group: it plays on apart. Read as gone, its presence was not heard, and only its next
        // join, which needs that, ended it: alone for good. DC_NETPLAY_MUTATE=back_gave_up_gone (twin): gone, as before)
        const bool gave_up_back = g_link.up && peer.peer_gave_up && (g_link.star_left & CopyBit(p)) != 0 && !NetplayMutated("back_gave_up_gone");

        if ((PastFirstSeat(p) && !peer.peer_hello_got && (k != 0 || NetplayMutated("peer0_as_player_two"))) ||
            (((peer.peer_left && peer.peer_apart_at < 0) || peer.peer_gave_up) && !gave_up_back) || peer.peer_ended) {
            continue;
        }
        // (coop-gatedesync: a split's leaver on its rest tick, its last in the set, is apart already: the split's own step asks the others)
        const bool leaving = g_link.leaver_rest[p.slot()] > 0 && g_link.tick == g_link.leaver_rest[p.slot()];

        if (g_link.up && ((away & CopyBit(p)) == 0 || ((CopiesAt(g_link.tick) & CopyBit(p)) != 0 && !leaving) || g_sjs[k].on ||
                          (MembersNextFrom() >= 0 && (MembersNext() & CopyBit(p)) != 0))) {
            continue;
        }
        out |= CopyBit(p);
    }
    return out;
}

// The host's lockstep holds a copy past player 2 now (its group is a star's): a pair's ways (her own record replayed) do not reach it.
bool NetplayStarLockstep() {
    return g_link.up && StarCopiesAt(g_link.tick);
}

// The player whose datagram is being read (its peer's, by the link: a joiner past player 2 by its player, not its worlds role).
int NetplayDatagramPlayer() {
    return LinkPeer().player.n(); // (every peer is named: Open names peer 0's, a star host each joiner's)
}

// R3 S9a (Jep): the player at the other end of the worlds' pair layer, by its player: peer 0's (a host's pair partner, a joiner's host).
int NetplayWorldsPeer() {
    return g_link.peers[0].player.n(); // (named at Open: a joiner's host, a host's first joiner; a pair partner past 2 by coop-stayer36b1)
}

// class1fix: whether the datagram being read came by the worlds' pair layer's way: the link's own peer (peer 0: a joiner's host, a host's pair
// partner). A transport fact, not a player rule: a star joiner's words reach the worlds layer by CoopWorldsStarReceive. (Was read as "its player
// is NetplayWorldsPeer()": the same answer, every peer named and no two alike.)
bool NetplayDatagramPairWay() {
    return g_link.cur_peer == 0;
}

// The host: a worlds message to player p's copy (its peer), false if none.
bool NetplaySendToPlayer(coop::MaybePlayer player, const void *data, std::size_t size) {
    // (coop-six wave 4, the host-less group H3: a joiner's player 1 is its peer 0, the host: its leader's progress and acknowledgements to it)
    const int k = g_link.player.host() || !g_link.up ? PeerOfPlayer(player) : player == coop::kHost ? 0 : -1;

    return k >= 0 && NetSocketSendTo(k, data, size);
}

bool NetplayPlayerTaken(coop::MaybePlayer player) {
    if (player.none() || !g_link.up) {
        return player == coop::kHost;
    }
    if ((MembersNowAndNext() & CopyBit(player.get())) != 0) {
        return true;
    }
    const int k = PeerOfPlayer(player);

    return k >= 0 && k < kNetSocketPeers && (g_sjs[k].on || g_sjs[k].want || (g_joinload.sending && g_joinload.to_peer == k));
}

// coop-p3join (Jep's v0.3 playtest 1, report 16: a split seat taken in play after player 2 quit, black on 'Joining player 1...' for good): the
// one rule for which player a NEW joiner can be, read by every seat the lobby offers (PlayingFreeSeat, JoinSeat): the player numbers this
// host's link can take now. Linked, a joiner past the pair comes in by the star join (StarJoinWant's own rule: allowed, not playing, not
// joining, not a split's player that left); unlinked, by the pair's own link alone, as its partner (NetplayPairPartner: a lone host's Begin is with peer 0; the
// star join and its queue need the link up, and LinkPartnerFromAnyPeer gives peer 0 only to a player it already knows). Before, the lobby
// read "taken" (NetplayPlayerTaken: false for everyone while unlinked) and gave seat 3 whenever seat 2 was held: a join the link never took.
bool NetplayLinkTakesJoiner(coop::MaybePlayer player) {
    if (!player.joiner() || player.n() > NetplayLinkPlayers() || g_link.player.joiner()) {
        return false;
    }
    if (!g_link.up) {
        return player == coop::PlayerFromWire(NetplayPairPartner()); // (unlinked: the pair's partner, peer 0's player, the one a lone host's Begin links with)
    }
    return StarJoinerAllowed(player) && !NetplayPlayerTaken(player) && (g_link.star_left & CopyBit(player.get())) == 0;
}

// coop-seattwo: a friend from the title can be player slot + 1 now though this host is linked with nobody: it plays apart (LoneHostLoads).
bool NetplayLoneTakesSeat(int slot) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (p.slot() == slot) {
            return LoneHostLoads() && StarJoinerAllowed(p);
        }
    }
    return false;
}

bool NetplayLobbyServesJoin() {
    return g_link.started && !g_link.up && g_link.listening && g_link.player.host() && mode != GAME_MODE_TITLE;
}

void NetplayLobbyLeaveJoin(const char *note) {
    if (g_join_picked && !g_link.up) {
        JoinGiveUp("left the lobby", note);
    }
}

int NetplayLobbyPort() {
    return Settings().port + 1;
}

bool NetplayLobbyUpnpWanted() {
    return UpnpOn();
}

// coop-punchlog: one line of a NAT join's story: "netplay: punch: <text>" in the log, and an event in netplay-diag.jsonl
// (held until the file opens with the link). DC_NETPLAY_MUTATE=punch_no_log (twin): none.
void PunchSay(const char *text, const char *json_extra = "") {
    if (NetplayMutated("punch_no_log")) {
        return;
    }
    std::fprintf(stderr, "netplay: punch: %s\n", text);

    char        t[32];
    std::string line;

    std::snprintf(t, sizeof t, "%.1f", NatSince() / 1000.0);
    line = std::string("{\"t\":") + t + ",\"event\":\"punch\",\"text\":\"";
    for (const char *c = text; *c != '\0'; c++) {
        if (*c == '"' || *c == '\\') {
            line += '\\';
        }
        line += *c;
    }
    line += "\"";
    line += json_extra;
    line += "}\n";
    if (g_link.diag == nullptr) {
        // Held for the file the link opens (it starts it afresh, these first), and on disk now too: a join given up
        // before its link ever opened (coop-lobby's Join > Steam pick, the punch blocked) still leaves its story there.
        g_punch.early.push_back(line);
        const std::filesystem::path diag = PathsSaveRoot() / "netplay-diag.jsonl";

        COOP_LOCAL_FN(log) static bool started = false; // (this session's file: a last session's lines never stand in for these)

        if (std::FILE *file = std::fopen(PathsDisplay(diag).c_str(), started ? "a" : "w")) {
            started = true;
            std::fputs(line.c_str(), file);
            std::fclose(file);
        }
        return;
    }
    for (const std::string &held : g_punch.early) {
        std::fputs(held.c_str(), g_link.diag);
    }
    g_punch.early.clear();
    std::fputs(line.c_str(), g_link.diag);
    std::fflush(g_link.diag);
}

// coop-punchlog: 15 s of punching without a link (NAT > Steam's guest switches to Steam then: switching).
void PunchNoAnswer(bool switching, const char *given_up = nullptr) {
    PunchLog &p = g_punch;

    if (!p.on || p.late) {
        return;
    }
    p.late = true;

    long long   sent = 0, heard = 0;
    const char *from = "";
    char        text[256];

    NetSocketUdpCounts(sent, heard, from);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - p.at).count();
    const char  *then = given_up != nullptr ? given_up : switching ? ", switching to Steam" : g_nat == 3 ? (NetplayMutated("nat_steam_fallback") ? "; the guest switches to Steam" : "; the guest gives up at its menu, unless the link comes") : "; NAT > Code has no fallback: still punching";

    if (heard == p.heard0) {
        std::snprintf(text, sizeof text, "no answer after %.0f s (%lld probes sent)%s", seconds, sent - p.sent0, then);
    } else {
        std::snprintf(text, sizeof text, "%lld datagrams heard but no link after %.0f s (%lld probes sent)%s", heard - p.heard0, seconds,
                      sent - p.sent0, then);
    }
    PunchSay(text);
}

// coop-punchlog: the Steam leg's time on its route so far, added to its relayed or direct seconds.
void PunchLegTime(std::chrono::steady_clock::time_point now) {
    PunchLog &p = g_punch;

    if (!p.route.empty()) {
        (p.route == "direct" ? p.direct_s : p.relayed_s) += std::chrono::duration<double>(now - p.route_at).count();
    }
    p.route_at = now;
}

// coop-punchlog: a Steam leg's end (the link down, a host's lobby opened again, the game quitting): its time on each route.
void PunchLegEnd() {
    PunchLog &p = g_punch;

    if (p.route.empty() || p.ended) {
        return;
    }
    p.ended = true;
    PunchLegTime(std::chrono::steady_clock::now());

    char text[200];

    std::snprintf(text, sizeof text, "Steam leg ended: relayed %.0f s, direct %.0f s, %d route changes, last %s", p.relayed_s, p.direct_s, p.changes,
                  p.route.c_str());
    PunchSay(text);
}

// coop-punchlog, each frame of a NAT join (NAT > Code or NAT > Steam, either side): see PunchLog.
void PunchLogTick() {
    PunchLog &p = g_punch;

    if (g_nat < 1 || g_nat > 4 || p.done) {
        return;
    }

    const auto  now = std::chrono::steady_clock::now();
    long long   sent = 0, heard = 0;
    const char *from = "";
    char        text[320];

    NetSocketUdpCounts(sent, heard, from);

    // Where this copy's datagrams go: the host's punches to the friend's code, the joiner's Hellos to the host's (not
    // when its way is Steam from the start: no code in the host's lobby).
    const bool        host = g_nat == 1 || g_nat == 3;
    const std::string target = host ? g_nat_friend : g_join_picked && g_join_peer.rfind("steam:", 0) != 0 ? g_join_peer : "";

    if (!p.on && !target.empty() && !g_link.up) {
        int         port = 0;
        const char *wan = NetSocketWan(port);
        char        own[40] = "not known yet";

        if (wan[0] != '\0') {
            std::snprintf(own, sizeof own, "%s:%d", wan, port);
        }
        p.on = true;
        p.at = now;
        p.next = now + std::chrono::seconds(3);
        p.sent0 = sent;
        p.heard0 = heard;
        std::snprintf(text, sizeof text, "start towards %s, this side's outside address %s (%s)", target.c_str(), own,
                      host ? "punches 4 a second" : "a Hello twice a second");
        p.wan_said = wan[0] != '\0';
        PunchSay(text);
    }

    // (A joiner's STUN asks only once its link opens, so its own address often comes after the start line.)
    if (p.on && !p.wan_said) {
        int         port = 0;
        const char *wan = NetSocketWan(port);

        if (wan[0] != '\0') {
            p.wan_said = true;
            std::snprintf(text, sizeof text, "this side's outside address %s:%d (STUN)", wan, port);
            PunchSay(text);
        }
    }

    if (p.on && !p.heard && heard > p.heard0) {
        p.heard = true;
        std::snprintf(text, sizeof text, "first datagram heard from %s after %.1f s", from, std::chrono::duration<double>(now - p.at).count());
        PunchSay(text);
    }

    // coop-joinbudget (Jep's 11-03 internet join, pack 8: the host's log said "78 datagrams heard but no link after 15 s"
    // and a probe count every 3 s for the 290 s the two sat in the lobby, then "join time 303.3 s"): the lobby runs over
    // this path, so its datagrams prove it; the game's link opens only at the host's start. While the lobby is open the
    // punch says so once and waits; at its close the punch's clock starts again (the join time is the link's, not the
    // lobby's).
    if (p.on && !p.result && !g_link.up) {
        const bool lobby = coop::lobby::Active();

        if (lobby && !p.in_lobby) {
            p.in_lobby = true;
            p.lobby_s -= std::chrono::duration<double>(now - p.at).count();
            std::snprintf(text, sizeof text, "the lobby is open over this path after %.1f s (%lld datagrams heard): the game's link opens at the host's start",
                          std::chrono::duration<double>(now - p.at).count(), heard - p.heard0);
            PunchSay(text);
        } else if (!lobby && p.in_lobby) {
            p.in_lobby = false;
            p.lobby_s += std::chrono::duration<double>(now - p.at).count();
            p.at = now;
            p.next = now + std::chrono::seconds(3);
            p.sent0 = sent;
            p.heard0 = heard;
            std::snprintf(text, sizeof text, "the lobby closed after %.0f s in it: the game's link from now", p.lobby_s);
            PunchSay(text);
        }
        if (p.in_lobby) {
            PunchLegEnd();
            return;
        }
    }

    if (p.on && !p.result && !g_link.up && now >= p.next) {
        p.next = now + std::chrono::seconds(3);
        std::snprintf(text, sizeof text, "%.0f s: %lld probes sent, %lld datagrams heard", std::chrono::duration<double>(now - p.at).count(),
                      sent - p.sent0, heard - p.heard0);
        PunchSay(text);
    }

    // NAT > Steam's guest says it as it switches (NatSteamTick); everyone else at 15 s.
    if (p.on && !p.result && !g_link.up && g_nat != 4 && now - p.at >= std::chrono::seconds(15)) {
        PunchNoAnswer(false);
    }

    if (!g_link.up) {
        PunchLegEnd();
        return;
    }

    const std::string peer = host ? std::string(NetSocketPeerTextOf(LinkSocketPeer())) : g_join_peer;
    const bool        steam = peer.rfind("steam:", 0) == 0;
    const auto        summary = [&](const char *path) {
        char extra[96];

        p.summary = true;
        char lobby[64] = "";

        if (p.lobby_s > 0.0) {
            std::snprintf(lobby, sizeof lobby, "; %.1f s of it in the lobby", p.lobby_s);
        }
        // (coop-joinbudget: a lobby's time is in the join time, NAT picked to link up; said apart, the punch's clock from its close)
        std::snprintf(text, sizeof text, "path = %s, join time %.1f s (NAT picked to link up%s; %.1f s from the punch's start%s)", path,
                      p.link_ms / 1000.0, lobby, p.on ? std::chrono::duration<double>(p.linked - p.at).count() : 0.0,
                      p.lobby_s > 0.0 ? " or the lobby's close" : "");
        std::snprintf(extra, sizeof extra, ",\"path\":\"%s\",\"join_s\":%.1f", path, p.link_ms / 1000.0);
        PunchSay(text, extra);
    };

    if (!p.result) {
        p.result = true;
        p.linked = now;
        p.link_ms = NatSince();
        p.steam_next = now + std::chrono::seconds(2);
        if (!steam) {
            std::snprintf(text, sizeof text, "direct link in %.1f s with %s%s", p.on ? std::chrono::duration<double>(now - p.at).count() : 0.0,
                          peer.c_str(), p.lan ? " (found on the LAN)" : "");
        } else if (p.on) {
            std::snprintf(text, sizeof text, "linked by Steam %.1f s after the punch started", std::chrono::duration<double>(now - p.at).count());
        } else {
            std::snprintf(text, sizeof text, "linked by Steam, no punch (no code in the host's lobby)");
        }
        PunchSay(text);
    }

    if (!steam) {
        summary(p.lan ? "direct-lan" : "direct-punch");
        p.done = true;
        return;
    }

    // The Steam leg: Steam's own word on the session (NetSteamLine: relayed or direct, and by which relay), 2 s after the
    // link and every 5 s while it lasts, a change of route logged as it comes (Valve dropping the relay for a direct
    // way, or back); the summary goes with Steam's first answer, the time on each route with the link's end.
    if (now < p.steam_next) {
        return;
    }
    p.steam_next = now + std::chrono::seconds(5);
    if (!p.summary && ++p.steam_looks > 12) {
        summary("steam-unknown"); // (Steam never said in a minute)
        p.done = true;
        return;
    }

    char line[256];

    if (!NetSocketSteamLineOf(LinkSocketPeer(), line, sizeof line)) {
        return;
    }

    const char       *relayed = std::strstr(line, "(relayed");
    const std::string route = relayed != nullptr ? std::string(relayed + 1, std::strcspn(relayed + 1, ")")) : "direct";

    if (route != p.route) {
        const double on_steam = std::chrono::duration<double>(now - p.linked).count();

        PunchLegTime(now);
        if (p.route.empty()) {
            COOP_LOCAL_FN(log) static bool at_exit = false;

            if (!at_exit) {
                at_exit = true;
                std::atexit([] { PunchLegEnd(); });
            }
            std::snprintf(text, sizeof text, "Steam leg %s: %s", route.c_str(), line);
        } else {
            p.changes++;
            std::snprintf(text, sizeof text, "Steam leg now %s, %.0f s into the link (%s): %s", route.c_str(), on_steam,
                          relayed == nullptr ? "Steam dropped the relay for a direct way" : "Steam went back to a relay", line);
        }
        p.route = route;
        PunchSay(text);
    }
    if (!p.summary) {
        summary(relayed != nullptr ? "steam-relay" : "steam-direct");
    }
}

// NAT by Steam once linked (Jep, 2026-10-25: "still leave spacewar running at the end"): Steam only found the friend and
// carried the codes, so 3 s after a direct link (the codes' last sends done) both copies leave the lobby and shut Steam
// down, and neither shows as Spacewar any more. Play by the Steam relay, or pads read through Steam Input, keep it up.
// A host whose player 2 drops opens its lobby again, so they can come back by NAT > Steam. The join's time is logged.
// DC_NETPLAY_MUTATE=nat_keep_steam (twin): Steam never shut down; nat_stop_on_relay (twin): shut down on the relay too.
void NatSteamAfterLink() {
    NatSteamTimes &t = g_nat_times;

    if (g_nat != 3 && g_nat != 4) {
        return;
    }
    if (!g_link.up) {
        // coop-steamsplit (mp-nat -Split, red on main f87d6b82): a split before Steam's 3 s were up kept Steam (and the
        // lobby, and Spacewar on the profile) up for the whole time apart, and shut it only at the merge. The direct link
        // goes on apart (natsplit), so its 3 s count on: Steam shuts down apart as it would have linked.
        // DC_NETPLAY_MUTATE=nat_steam_apart_up (twin): up until the merge, as before.
        if (!t.stopped && t.direct && t.linked >= 0 && CoopWorldsSplitPeerAlive() && !NetSteamInputOn() && !NetplayMutated("nat_steam_apart_up")) {
            const long long now = NatSince();

            if (now - t.linked >= 3000 && !NetplayMutated("nat_keep_steam")) {
                t.stopped = true;
                std::fprintf(stderr, "netplay: nat: direct link up %lld ms: Steam no longer needed (apart, the other copy still heard directly)\n",
                             now - t.linked);
                t.was_up = NetSteamSelf() != 0;
                NetSteamStop("direct link");
            }
            return;
        }
        // coop-natsplit (Jep's 2026-10-28 NAT > Steam play: he went out of a house, she stayed in, and Spacewar came back):
        // a split is no leave. The other copy still talks to this one over the direct link, which comes back at the merge,
        // so Steam stays down; only a player gone quiet (or a dropped link) opens the lobby again for a new handoff.
        // DC_NETPLAY_MUTATE=nat_split_steam (twin): the lobby opens again at every split, as before.
        if (g_nat == 3 && t.stopped && g_link.listening && CoopWorldsSplitPeerAlive() && !NetplayMutated("nat_split_steam")) {
            if (!t.apart_said) {
                t.apart_said = true;
                std::fprintf(stderr, "netplay: nat: apart, player 2 still heard directly: Steam stays down\n");
            }
            return;
        }
        // coop-steamhelper: NetSteamHost starts the Steam helper again (it exited after the direct link) for the new lobby.
        // DC_NETPLAY_MUTATE=steam_no_relaunch (mp-nat -Rejoin's twin): no helper and no lobby after the drop.
        if (g_nat == 3 && t.stopped && g_link.listening && !NetplayMutated("steam_no_relaunch")) {
            t = NatSteamTimes{};
            PunchLegEnd();
            g_punch = PunchLog{};
            g_nat_published = false;
            NatSince();
            NetSteamHost(kSteamTag);
            std::fprintf(stderr, "netplay: nat: player 2 left: the Steam lobby opens again for NAT > Steam\n");
        }
        return;
    }

    const long long   now = NatSince();
    const std::string peer = g_nat == 3 ? std::string(NetSocketPeerTextOf(LinkSocketPeer())) : g_join_peer;
    const bool        relay = peer.rfind("steam:", 0) == 0;

    t.direct = t.direct || !relay;
    t.apart_said = false;
    if (t.linked < 0) {
        t.linked = now;
        // (The steps in ms since NAT > Steam was picked; -1, a step this copy never took.)
        std::fprintf(stderr, "netplay: nat: linked %s by %s in %.1f s (lobby code at %lld ms, codes swapped at %lld ms)\n", peer.c_str(),
                     relay ? "the Steam relay" : "a direct link", now / 1000.0, t.lobby, t.code);
    }
    if (t.stopped) {
        return;
    }
    if (relay && !NetplayMutated("nat_stop_on_relay")) {
        if (!t.said) {
            t.said = true;
            std::fprintf(stderr, "netplay: nat: play goes by the Steam relay: Steam stays up\n");
        }
        return;
    }
    if (NetSteamInputOn()) {
        if (!t.said) {
            t.said = true;
            std::fprintf(stderr, "netplay: nat: Steam Input reads the pads: Steam stays up\n");
        }
        return;
    }
    if (now - t.linked < 3000 || NetplayMutated("nat_keep_steam")) {
        return;
    }
    t.stopped = true;
    std::fprintf(stderr, "netplay: nat: direct link up %lld ms: Steam no longer needed\n", now - t.linked);
    t.was_up = NetSteamSelf() != 0;
    NetSteamStop("direct link");
}

bool NatLinkedAt(const std::string &address) {
    for (int k = 0; k < kNetSocketPeers; k++) {
        if (address == NetSocketPeerTextOf(k)) {
            return true;
        }
    }
    return false;
}

void NatLaterTick() {
    if (g_nat != 3 || !g_link.up || NetplayMutated("nat_one_friend")) {
        if (g_nat != 3) {
            g_nat_later.clear();
        }
        return;
    }
    const auto  now = std::chrono::steady_clock::now();
    std::string heard;

    if (static const char *const test = TestEnv("DC_NETPLAY_TEST_NAT_HEARD"); test != nullptr) {
        COOP_LOCAL_FN(test) static bool done = false;
        const char *colon = std::strchr(test, ':');

        if (!done && colon != nullptr && g_link.tick >= std::atoll(test)) {
            done = true;
            heard = colon + 1;
            std::fprintf(stderr, "netplay: test: a later friend's code heard at link tick %lld: %s\n", (long long) g_link.tick, heard.c_str());
        }
    }
    if (heard.empty() && !NatDecode(NetSocketNatHeard(), heard)) {
        heard.clear();
    }
    if (!heard.empty() && heard != g_nat_friend && !NatLinkedAt(heard) &&
        std::none_of(g_nat_later.begin(), g_nat_later.end(), [&](const NatLater &l) { return l.address == heard; })) {
        g_nat_later.push_back(NatLater{heard, now, {}, false});
        std::fprintf(stderr, "netplay: nat: a later friend's code by Steam (a joiner past player 2, the game under way): %s\n", heard.c_str());
    }
    for (std::size_t i = 0; i < g_nat_later.size();) {
        NatLater &l = g_nat_later[i];

        if (NatLinkedAt(l.address) || now - l.heard > std::chrono::seconds(60)) {
            std::fprintf(stderr, "netplay: nat: the later friend at %s %s: no more punches\n", l.address.c_str(),
                         NatLinkedAt(l.address) ? "is a peer of the link" : "never came in 60 s");
            g_nat_later.erase(g_nat_later.begin() + (std::ptrdiff_t) i);
            continue;
        }
        if (now - l.punched >= std::chrono::milliseconds(250) && !NetplayMutated("no_punch")) {
            const std::size_t colon = l.address.rfind(':');

            l.punched = now;
            NetSocketPunch(l.address.substr(0, colon).c_str(), std::atoi(l.address.c_str() + colon + 1));
            if (!l.said) {
                l.said = true;
                std::fprintf(stderr, "netplay: nat: punching towards %s (a later joiner, the game under way)\n", l.address.c_str());
            }
        }
        i++;
    }
}

void NatSteamTick() {
    COOP_LOCAL_FN(own) static auto next = std::chrono::steady_clock::now();
    auto        now = std::chrono::steady_clock::now();

    int &sent = g_nat_times.sent;

    // coop-natonly (Jep, 2026-10-29: "Steam being a NAT handoff only"): a NAT > Steam host takes the codes over Steam and
    // nothing else, so a guest that came over Steam (an older build's fallback) is never answered and the host waits on,
    // its lobby open for a direct join. DC_NETPLAY_MUTATE=nat_host_takes_steam (twin): taken, play over Steam, as before.
    NetSocketSteamCodesOnly(g_nat == 3 && !NetplayMutated("nat_host_takes_steam"));
    NatSteamAfterLink();

    NatLaterTick(); // (coop-wave7: a later joiner's code, linked)

    // Hosting: a guest's code heard over Steam (taken even once the link is up, for the log).
    if (g_nat == 3 && g_nat_friend.empty()) {
        std::string heard;

        if (NatDecode(NetSocketNatHeard(), heard)) {
            g_nat_friend = heard;
            if (g_nat_times.code < 0) {
                g_nat_times.code = NatSince();
            }
            std::fprintf(stderr, "netplay: nat: friend's code by Steam: %s\n", heard.c_str());
        }
    }

    // (Up already on one PC with no NAT between: the codes still go both ways for 5 s, so each side has the other's;
    // 3 sends were sometimes all spent before the host's Steam session took them.)
    if ((g_nat != 3 && g_nat != 4) || !g_link.started || (g_link.up && (g_nat == 3 || sent >= 10)) || now < next) {
        return;
    }
    next = now + std::chrono::milliseconds(500);

    const std::string own = NatOwnCode();

    if (g_nat == 3) {
        if (!g_nat_published && !own.empty() && !NetplayMutated("nat_no_lobby_code") && NetSteamLobbySet("nat", own.c_str())) {
            g_nat_published = true;
            g_nat_times.lobby = NatSince();
            std::fprintf(stderr, "netplay: nat: this host's code in the lobby: %s\n", own.c_str());
        }
        std::string heard;

        if (NatDecode(NetSocketNatHeard(), heard) && heard != g_nat_friend) {
            g_nat_friend = heard;
            if (g_nat_times.code < 0) {
                g_nat_times.code = NatSince();
            }
            std::fprintf(stderr, "netplay: nat: friend's code by Steam: %s\n", heard.c_str());
        }
        return;
    }

    // coop-natsplit: the 15 s counted from this join's start (it was from the first call of the run, so every later start of
    // a link, a split's merge among them, took the relay at once), and never once the pair has linked directly: a split or
    // a drop links again by the same direct way (Jep, 2026-10-28: Spacewar only for the handoff).
    // DC_NETPLAY_MUTATE=nat_split_steam (twin): the old clock, and the relay after a direct link too.
    static const auto first = now;
    const bool        old = NetplayMutated("nat_split_steam");

    if (g_nat_times.guest_start == std::chrono::steady_clock::time_point{}) {
        g_nat_times.guest_start = old ? first : now;
    }

    // coop-steamlobby (Jep's 11-08 playtest: the host's lobby disappeared after 15 s): sitting in the host's lobby is the direct
    // way working (the lobby's own silence check watches it; the link only comes at its start), so the 15 s count from leaving it.
    // Twins: nat_lobby_gives_up (no reset: the count runs through the lobby, as before) and nat_lobby_stale (reset once, as the lobby is
    // entered: the count that ran in the lobby is still behind the guest when the start comes, and it gives up as it leaves).
    COOP_LOCAL_FN(own) static bool in_lobby_before = false;
    const bool  in_lobby = coop::lobby::GuestIn();

    if (in_lobby && !NetplayMutated("nat_lobby_gives_up") && (!in_lobby_before || !NetplayMutated("nat_lobby_stale"))) {
        g_nat_times.guest_start = now;
    }
    in_lobby_before = in_lobby;

    const auto start = g_nat_times.guest_start;
    bool      &relay = g_nat_times.relay;

    if (!own.empty() && g_nat_steam_host != 0 && !g_nat_times.stopped) {
        const std::string message = "DCNAT " + own;

        NetSteamSend(g_nat_steam_host, message.data(), message.size());
        if (sent++ == 0) {
            g_nat_times.code = NatSince();
            std::fprintf(stderr, "netplay: nat: this guest's code sent by Steam: %s\n", own.c_str());
        }
    }
    if (g_nat_times.direct && !old) {
        if (!g_nat_times.apart_said && !g_link.up) {
            g_nat_times.apart_said = true;
            std::fprintf(stderr, "netplay: nat: link down after a direct link: linking again directly, no Steam\n");
        }
        return;
    }
    // coop-natsplit (Jep, 2026-10-29: "have it figure out the entirety of the nat connection before leaving the main menu"):
    // NAT > Steam is the direct way or none. No direct link in 15 s: the join is given up at the title, with a note, and
    // the player picks what next (Join > Steam plays over Steam on purpose). DC_NETPLAY_MUTATE=nat_steam_fallback (twin
    // and the relay tests): the Steam relay after 15 s, as before.
    if (!relay && g_nat_steam_host != 0 && g_join_peer.rfind("steam:", 0) != 0 && now - start > std::chrono::seconds(15) &&
        !NetplayMutated("nat_steam_fallback") && !old) {
        relay = true; // (once)
        PunchNoAnswer(false, ", giving up at the menu (no Steam fallback)");
        JoinGiveUp("given up", "No direct link to the host in 15 s. Try Code, or IP with the host's port forwarded");
        return;
    }
    if (!relay && g_nat_steam_host != 0 && g_join_peer.rfind("steam:", 0) != 0 && now - start > std::chrono::seconds(15)) {
        char peer[40];

        relay = true;
        std::snprintf(peer, sizeof peer, "steam:%llu", (unsigned long long) g_nat_steam_host);
        g_join_peer = peer;
        std::fprintf(stderr, "netplay: nat: no direct link in 15 s: falling back to the Steam relay\n");
        PunchNoAnswer(true);
        NetSocketOpen(Settings().port + 2, peer, 0);
        NetSocketLanSearch(0);
    }
}

void NetplayTitleNatSteam(int role) {
    if (!NetplayTitleMenuShown() || g_join_picked || g_entry.open) {
        return;
    }
    if (role == 1) {
        NetplayTitleHost(5);
        g_nat = 3;
        g_nat_times = NatSteamTimes{};
        g_punch = PunchLog{};
        NatSince();
        std::fprintf(stderr, "netplay: title menu: Host > NAT > Steam\n");
        return;
    }
    NetplayTitleOpenJoin(true);
    g_nat = 4;
    g_nat_times = NatSteamTimes{};
    g_punch = PunchLog{};
    NatSince();
    std::fprintf(stderr, "netplay: title menu: Join > NAT > Steam\n");
}

bool NetplayTitleNatReady() {
    return g_nat == 1 && !g_nat_friend.empty();
}
