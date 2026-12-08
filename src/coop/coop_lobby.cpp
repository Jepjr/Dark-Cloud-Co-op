#include "coop/game_ns.hpp"
#include "coop/wire_reader.hpp" // coop-badpackets
#include "coop/coop_lobby.hpp"
#include "coop/coop_perf.hpp" // coop-firstopen

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "coop/coop.hpp"
#include "coop/coop_inventory.hpp" // coop-lobbyslots: each bag is its profile's
#include "coop/coop_actor.hpp" // (kMaxPlayers)
#include "coop/coop_members.hpp" // coop-tram: a seat back plays the member its player holds
#include "coop/coop_party.hpp"
#include "coop/coop_town.hpp" // coop-mainred-trade: TownMemberHook (a test's join pick)
#include "coop/netplay.hpp"
#include "coop/netplay_hello.hpp" // version-scheme: NetplayHelloRelease
#include "coop/netplay_local.hpp"
#include "coop/coop_split.hpp" // coop-splitscreen: a Split screen seat's pane
#include "platform/window.hpp" // coop-v03pt2-g13: WindowHandle (a new controller's Start takes a seat in the focused window only)
#include "coop/coop_wheel.hpp" // coop-ingamelobby: a portrait where no model
#include "coop/coop_loadprof.hpp" // coop-splitcard: the load guard's start mark
#include "app/gameloop.hpp" // (coop-quitgone: GameFrameCount)
#include "app/presentation.hpp" // coop-pt6roulette: GameScreenshot (the test hook's half-way frame)
#include "coop/input_anchors.hpp" // coop-sixticks: the test presses' "@event" anchors
#include "coop/netplay_socket.hpp"
#include "coop/netplay_steam.hpp"
#include "coop/netplay_upnp.hpp"
#include "coop/steam_check.hpp" // coop-steamsetup
#include "common.h"
#include "dataread.hpp"
#include "dngstatusdata.hpp"
#include "dun/gameloop.hpp"
#include "gamepad.hpp"
#include "memcard.hpp"
#include "menu_draw.hpp"
#include "mglib.hpp"
#include "rect.hpp"
#include "render/draw2d.hpp" // coop-lobbyglyphs
#include "save/save_slots.hpp" // coop-lobbyslots: DC_LOBBY_TEST_RELOAD_SLOT
#include "snd.hpp"
#include "sound.hpp"
#include "main.hpp" // coop-titleopen51: mode, GAME_MODE_TITLE
#include "texture.hpp"
#include "title/scfader.hpp"
#include "title/title.hpp"
#include "title/title_menu.hpp"   // coop-lobbycards2: the title rows' places (DC_LOBBY_TEST_WELLS)
#include "title/title_mpmenu.hpp" // coop-lobbycards2: whether its submenu is open (DC_LOBBY_TEST_WELLS)
#include "text/glyph_draw.hpp" // coop-lobbyglyphs
#include "text/textwipe.hpp"
#include "platform/config.hpp"
#include "platform/glyphs.hpp" // coop-lobbyglyphs: the hint box's button art
#include "platform/input.hpp"
#include "platform/paths.hpp"
#include "ui/framework.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

#if __has_include("coop/coop_lobby_models.hpp")
#include "coop/coop_lobby_models.hpp" // coop-lobbymodels: the 3D models in the wells (plan 4.9)
#define DC_LOBBY_MODELS 1
#else
#define DC_LOBBY_MODELS 0
#endif

namespace dc::game {
extern s32 mode; // coop-titleopen51: the game's mode (main.hpp's GameMode)
void TiPlayVolSE(int group, int no, int voice, float volume);
void MenuHelpWinDraw(int x, int y, float width, float height, int alpha);
void setbilinear(int n);
} // namespace dc::game
bool NetplayMutated(const char *name); // netplay_test.cpp (coop-reds1109: friend_code_late)

namespace coop {
namespace lobby {
namespace {

// The party in story order (plan 4.2: the boards across, in party order).
constexpr const char *kMembers[kSeats] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};

// Seat colours, the same on every screen (player-colours: P1 pink, P2 teal; P3 to P6 the plan's proposal, a picker later).
struct Rgb {
    unsigned char r, g, b;
};
constexpr Rgb kSeatColour[kSeats] = {
    {244, 142, 226}, // pink
    {40,  220, 230}, // teal
    {240, 190, 60 }, // amber
    {120, 220, 90 }, // green
    {170, 130, 240}, // violet
    {250, 140, 60 }, // orange
};

// The texture block the message windows' parts come from: the Options screen's own pack (option.pac), loaded as the title's
// Options screen loads it, into the block the title gives its child screens.
constexpr int kBlock = 2;
// The Items menu's pack (its boards): a block of its own beside the models' 0x3A-0x3F.
constexpr int kBoardBlock = 0x39;

// Layout C in the UI's 640 x 480 (lobby-mock-C2-host.png at half size; the seat cards 48 high, the stone plate's least).
constexpr int kLeft = 60;
constexpr int kPitch = 88;
constexpr int kColumn = 84;
constexpr int kHeaderY = 20;
constexpr int kHeaderH = 56;
// coop-connpanel: the Connection panel takes the header's place, taller (title row, the cells' row, the router's row: PanelY, PanelH)
constexpr int kSeatY = 82;
constexpr int kSeatH = 48;
constexpr int kBoardY = 136;
constexpr int kBoardH = 222;
constexpr int kWellInset = 8;
constexpr int kWellTop = 30;
constexpr int kWellH = 150;
constexpr int kHintX = 56;
constexpr int kHintY = 364;
constexpr int kHintW = 282;
constexpr int kHintH = 110;
constexpr int kNoteX = 346;
constexpr int kNoteY = 364;
constexpr int kNoteW = 238;
constexpr int kNoteH = 62;
constexpr int kPillY = 434;

enum class Phase { Closed, FadeIn, Run, FadeOut };

// Where the host's hand is: on the boards (choosing), or on one of the two check rows (Up from the boards; Cross opens its
// dialog box).
enum class Focus { Boards, PortRow, UpnpRow };

// ---- the lobby's messages (plan 4.7) ----
// "BLCD" datagrams over the link's own socket (or Steam path), before the lockstep: a guest's Hello (wants a seat) and
// Request (its hover, its wanted member, its leave question; each 250 ms and at once on a change: the state, never an
// event, so a lost one costs nothing), the host's Table (the whole seat table, the guest's seat, its refusals; each 250 ms
// and every frame of its fade out) and a guest's Bye. Their own version byte: the table may grow without a Hello bump.
constexpr std::uint32_t kLobbyMagic = 0x44434C42; // "BLCD"
constexpr std::uint8_t  kLobbyVersion = 5; // 5: coop-hostdead's door; 2: the cards and models live (coop-lobbyleave); 3: coop-joinlobby's kTablePlaying; 4: coop-seatkind
enum Kind : std::uint8_t { kHello = 1, kTable = 2, kRequest = 3, kBye = 4 };
enum TablePhase : std::uint8_t { kTableOpen = 0, kTableStarted = 1, kTableClosed = 2, kTablePlaying = 3 }; // 3: coop-joinlobby, the host's game takes a joiner
constexpr std::uint8_t kNone = 0xFF;

#pragma pack(push, 1)
struct WireSeat {
    std::uint8_t  present;
    std::uint8_t  pick;
    std::uint8_t  hover;
    std::uint8_t  leaving;
    std::uint64_t identity;
    char          name[16];
    std::uint8_t  naming; // the seat's card asks for its profile (plan 4.10)
    std::uint8_t  active; // the player pressed Start on their controller (the seat lit)
    std::int8_t   drive_x; // its locked model's stick (-127..127) and swing, its naming card's text (coop-lobbyleave)
    std::int8_t   drive_y;
    std::uint8_t  attack;
    std::uint8_t  typing;
    char          shown[16];
    std::uint64_t pc;    // coop-seatkind: the PC its copy is on (ThisPcId; 0 not known yet) and whether that copy is a split pane
    std::uint8_t  split;
};
struct Wire {
    std::uint32_t magic;
    std::uint32_t player; // the sender's link player (1 host, 2 guest), as the link's own packets carry it
    std::uint8_t  version;
    std::uint8_t  kind;
    std::uint16_t seq;
    std::uint64_t identity; // the sender's
    // kTable
    std::uint8_t  your_seat;
    std::uint8_t  party;
    std::uint8_t  phase;
    std::uint8_t  refused; // the member last refused to your seat
    std::uint16_t refuse_seq;
    std::uint16_t echo; // the guest's last Request seq heard (its round trip)
    WireSeat      seats[kSeats];
    char          profiles[8][16]; // the host's profiles free for the guest to pick ("" past the last)
    std::uint8_t  name_refused;    // the name the guest asked for is in use
    // kHello / kRequest
    std::uint8_t  hover;
    std::uint8_t  want;
    std::uint8_t  leaving;
    char          name[16];
    std::uint8_t  named; // the guest picked or made its profile: name is it
    std::uint8_t  active; // the guest has pressed Start (its seat lit)
    std::int8_t   drive_x; // the guest's locked model's stick and swing, its naming card's text (coop-lobbyleave)
    std::int8_t   drive_y;
    std::uint8_t  attack;
    std::uint8_t  typing;
    char          shown[16];
    // every kind: the sender's PC and whether it is a split pane (coop-seatkind)
    std::uint64_t pc;
    std::uint8_t  split_view;
    std::uint32_t door; // coop-hostdead: NetplayHelloDoorKey
};
#pragma pack(pop)

// One check's row word and its dialog box's text (plan 4.3), and the log's names for it.
struct Check {
    std::string row;
    std::string text;
    std::string state; // the log's state
    std::string from;  // what it was built from
};

struct State {
    Phase       phase = Phase::Closed;
    Result      leaving = Result::Running; // what the fade out ends in
    bool        pending = false;
    bool        local_only = false;
    bool        new_game = false;
    int         party = 1;
    Seat        seats[kSeats];
    bool        tex_loading = false;
    bool        tex_ready = false;
    int         tex_rereads = 0; // the background reads given again after another reader took the slot (LoadTextures)
    CTexture   *board_tex = nullptr; // the Items menu's stone board ("status"), once its pack is read
    std::string note;
    int         note_frames = 0;
    int         frames = 0;
    int         shot_frames = 0;
    // The IP way's checks (stage 3): the host's own.
    Focus                                 focus = Focus::Boards;
    bool                                  lan_shown = false;
    std::chrono::steady_clock::time_point opened{};
    std::string                           port_said, upnp_said, code_said;
    // The guests' side (stage 4).
    bool                                  guest = false; // this copy joined another's lobby
    int                                   me = 0;        // this copy's seat
    int                                   want = -1;     // a guest's wanted member (its lock, until the host's table says)
    int                                   refuse_seen = 0;
    std::uint16_t                         seq = 0;
    std::uint16_t                         echo_seen = 0;
    int                                   rtt_ms = -1;
    std::chrono::steady_clock::time_point sent_at[16]{};
    std::chrono::steady_clock::time_point heard{};    // a guest: the host's last table
    std::chrono::steady_clock::time_point send_due{}; // the next periodic send
    bool                                  starting = false; // a guest: the host started
    bool                                  playing = false;  // coop-joinlobby: the host's game serves a joiner's card (the lobby closed here)
    std::vector<std::string>              guest_profiles;   // a guest: the host's profiles it may pick
    std::string                           asked_name;       // a guest: the profile it asked for
    // The host's Friend's code (plan 4.3a): the entry open (Triangle), its letters, the letter under change; the code taken.
    bool                                  code_open = false;
    std::string                           code_text;
    int                                   code_letter = 0;
    std::string                           friend_code;
    std::chrono::steady_clock::time_point friend_at{};
    // DC_LOBBY_TEST_PRESS: the scripted presses done so far.
    std::size_t                           pressed = 0;
    // DC_LOBBY_TEST_PAD_PRESS: the controller presses done so far and the frame of the last (coop-rehost: per lobby, so a
    // lobby hosted again after a quit runs the script again, as its other player on this PC takes a seat again).
    std::size_t                           pad_pressed = 0;
    int                                   pad_pressed_frame = -100;
    std::chrono::steady_clock::time_point shown_at{};
    // coop-sixticks: the clock each list's times count on (PressDue): the lobby's shown moment, then each "@event" anchor's.
    std::chrono::steady_clock::time_point press_at{};
    std::chrono::steady_clock::time_point pad_press_at{};
    int                                   press_frame = 0;
    int                                   pad_press_frame = 0;
    // Per seat input (Jep's playtest): the keyboard's keys last frame (KeyboardTyping); the locking Cross let go (a swing
    // only after it); a guest picking its profile again (its card asks though the host's table says it is named).
    bool          presses_done = false; // every DC_LOBBY_TEST_PRESS press made (or none given)
    bool          keys[38] = {};
    bool          attack_armed = true;
    bool          renaming = false;
    bool          steam_waiting = false; // coop-pt1108s: Select asked while Steam was not up: the helper tries again, the lobby opens when it can
    bool          steam_asked = false; // the host's Select asked for Steam (listening, or its lobby still opening)
    // coop-lobbystatus (Jep 11-21: "only used for NAT connections and must not stay open longer than it has to"): the host wants Steam
    // invites (Select / STEAM INVITES; kept from the pre-game lobby into play, a new lobby starts without); the helper is running for
    // them; it never came up (not tried again until asked again or the screen opens again).
    bool          steam_wanted = false;
    // coop-connpanel (Jep 11-21, mockup B): the host's Connection panel: the cell the cursor is on (-1: the seat cards have it),
    // and in play the split screen's LAYOUT under the cards (Down from them); a test's pad presses (DC_LOBBY_TEST_PRESS pad-*)
    int           conn = -1;
    // coop-sixseats (step 4, split screen on a JOINING PC): this guest copy's other controllers' seats. Each asks the host for a seat as a
    // player of its own (its identity), its card's screen question answered here; at the start each gets its copy (a pane or a window)
    // that joins the host as that seat's player. seat -1 until the host's table names it.
    struct GuestLocal {
        int           pad = -1;
        std::uint64_t identity = 0;
        int           seat = -1;
        bool          screen_ask = true;
        bool          screen_multi = true; // (the card's answer; a new card's first is Split Screen, CardMultiFirst)
        int           hover = 0;
        int           want = -1;
    } locals[kSeats];
    bool          on_layout = false;
    std::uint16_t test_down = 0;
    bool          steam_running = false;
    bool          steam_failed = false;
    // coop-consent (Jep, 2026-11-02: never decided for the player): the host's outside IP shown in the header
    // (game.lobby_show_ip, R1; hidden until its player shows it).
    bool          ip_shown = false;
    // Each character card's state (Card, -1 not drawn yet), its brightness this frame, the frame its state began and
    // whether its ease has settled (CardShade).
    int           card_state[kSeats] = {-1, -1, -1, -1, -1, -1};
    float         card_shade[kSeats] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    int           card_since[kSeats] = {};
    bool          card_settled[kSeats] = {};
    // Players on this PC (plan 4.6): the controller that walked the title (the host's own seat), each controller's last
    // buttons (Start on one nobody holds takes a seat).
    int           host_pad = 0;
    std::uint16_t host_down = 0; // the host's own controller this frame (StepLocalPads), for its seat (OwnPad)
    std::uint16_t host_on = 0;
    std::uint16_t pad_last[kInputPadCount] = {};
    // A guest copy's own controller (StepGuestPad): this frame's presses, its buttons, and its stick for a locked model.
    std::uint16_t guest_down = 0;
    std::uint16_t guest_on = 0;
    std::uint16_t guest_last = 0;
    InputPadState guest_pad;
    // The live parts this copy last sent (LiveSign: its seats' cards and models), and when.
    std::uint64_t                         live_sent = 0;
    std::chrono::steady_clock::time_point live_at{};
    bool                                  live_said[kSeats] = {};
};

// The code's letters (natcode: base 30, no B I L O S Z).
constexpr char kCodeLetters[] = "0123456789ACDEFGHJKMNPQRTUVWXY";
constexpr int  kCodeLetterCount = 30;

dc::ui::DialogBox g_dialog;
COOP_LOCAL(g_dialog, "this copy's lobby screen and its join picks (before the link: each copy's own)");

State g;
COOP_LOCAL(g, "this copy's lobby screen and its join picks (before the link: each copy's own)");

// This copy's identity in the lobby: game.netplay_player_id (made once, kept in its own config), as its Hello carries it.
std::uint64_t Identity() {
    return NetplayPlayerId();
}

// ---- profiles (plan 4.10: Smash-style, kept by the host in its save folder, netplay-profiles.json) ----
struct Profile {
    std::string                name;
    int                        last = -1; // the member last played
    std::vector<std::uint64_t> ids;       // the identities that used it (a returning player is matched by itself)
};
std::vector<Profile> g_profiles;
COOP_LOCAL(g_profiles, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool                 g_profiles_read = false;
COOP_LOCAL(g_profiles_read, "this copy's lobby screen and its join picks (before the link: each copy's own)");

std::filesystem::path ProfilesPath() {
    return PathsSaveRoot() / "netplay-profiles.json";
}

void ReadProfiles() {
    if (g_profiles_read) {
        return;
    }
    g_profiles_read = true;
    std::ifstream in(ProfilesPath());

    if (!in) {
        return;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(in);

        for (const auto &item : root.value("profiles", nlohmann::json::array())) {
            Profile profile;

            profile.name = item.value("name", std::string());
            profile.last = item.value("last", -1);
            for (const auto &id : item.value("ids", nlohmann::json::array())) {
                profile.ids.push_back(std::strtoull(id.get<std::string>().c_str(), nullptr, 16));
            }
            if (!profile.name.empty()) {
                g_profiles.push_back(profile);
            }
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "lobby: profiles not read (%s)\n", e.what());
    }
    std::fprintf(stderr, "lobby: %zu profiles\n", g_profiles.size());
}

void WriteProfiles() {
    nlohmann::json root;

    root["profiles"] = nlohmann::json::array();
    for (const Profile &profile : g_profiles) {
        nlohmann::json item;
        char           id[17];

        item["name"] = profile.name;
        item["last"] = profile.last;
        item["ids"] = nlohmann::json::array();
        for (std::uint64_t value : profile.ids) {
            std::snprintf(id, sizeof id, "%016llx", (unsigned long long) value);
            item["ids"].push_back(id);
        }
        root["profiles"].push_back(item);
    }
    std::ofstream out(ProfilesPath(), std::ios::trunc);

    out << root.dump(2) << "\n";
}

// Profile names match whatever their letters' case (the lobby types capitals: JEP is Jep's profile, never a second one).
bool SameName(const std::string &a, const std::string &b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::toupper((unsigned char) x) == std::toupper((unsigned char) y); });
}

Profile *ProfileNamed(const std::string &name) {
    for (Profile &profile : g_profiles) {
        if (SameName(profile.name, name)) {
            return &profile;
        }
    }
    return nullptr;
}

Profile *ProfileOf(std::uint64_t identity) {
    for (Profile &profile : g_profiles) {
        if (std::find(profile.ids.begin(), profile.ids.end(), identity) != profile.ids.end()) {
            return &profile;
        }
    }
    return nullptr;
}

// Per seat, the host's bookkeeping of a guest: when it was last heard, the member it wants, the last refusal.
struct Remote {
    std::chrono::steady_clock::time_point heard{};
    int                                   want = -1;
    int                                   refused = -1;
    int                                   refuse_seq = 0;
    std::uint16_t                         echo = 0;
    bool                                  name_refused = false;
};
Remote g_remote[kSeats];
COOP_LOCAL(g_remote, "this copy's lobby screen and its join picks (before the link: each copy's own)");

// coop-joinlobby: the joiner's link Hellos wait for its card (its pick accepted by the host's game, or the host's lobby
// started: JoinHoldsHello); and the host's pick for the joiner at its link (LateJoin), carried by the catch-up's last blob
// (JoinPickTake) and given on both copies at the lockstep.
bool        g_join_go = false;
COOP_LOCAL(g_join_go, "this copy's lobby screen and its join picks (before the link: each copy's own)");
std::string g_taken_seat_name;          // coop-playnames: this copy's seat's name in the host's table, the seat taken with no card (OwnName)
COOP_LOCAL(g_taken_seat_name, "this copy's lobby screen and its join picks (before the link: each copy's own)");
Wire        g_last_table{};             // coop-reds1109: the host's last table, for DC_LOBBY_TEST_STALE_TABLE
COOP_LOCAL(g_last_table, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool        g_have_last_table = false;
COOP_LOCAL(g_have_last_table, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool        g_join_carded = false;      // coop-reds1109: this join went on from its card (the host took its seat)
COOP_LOCAL(g_join_carded, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool        g_stale_fed = false;        // coop-reds1109: DC_LOBBY_TEST_STALE_TABLE fed its one stale table
COOP_LOCAL(g_stale_fed, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool        g_join_pick_set = false;
COOP_LOCAL(g_join_pick_set, "this copy's lobby screen and its join picks (before the link: each copy's own)");
int         g_join_pick_member = -1;
COOP_LOCAL(g_join_pick_member, "this copy's lobby screen and its join picks (before the link: each copy's own)");
std::string g_join_pick_name;
COOP_LOCAL(g_join_pick_name, "this copy's lobby screen and its join picks (before the link: each copy's own)");

constexpr std::chrono::milliseconds kSendEvery{250};
constexpr std::chrono::seconds      kSilence{10};

void Send(Kind kind);

bool Mutated(const char *what) {
    COOP_TEST_MUTATED("DC_LOBBY_MUTATE", what, kMutateWhole);
}

// coop-pt3models test hook (DC_LOBBY_TEST_GHOST=N): the models drawn until the lobby's Nth frame, none after; after the frames N-1 (the
// last with them), N (the first without) and N+20 (settled) the frame shown is read back and, over seat 1's well, what of the models'
// change (N-1 against N+20, on the pixels it moved by over 48 of 255) is still on screen a frame after they went: "lobby: test: ghost G of
// the models a frame after they went (P pixels)". The feedback over the lobby left 35/128 of them (0.27); under it, none.
struct GhostTest {
    int                  frame = 0; // (the lobby's frames drawn running)
    gfx::LogicalRect     well{};
    std::vector<uint8_t> shown, gone;
};
GhostTest g_ghost;
COOP_LOCAL(g_ghost, "a test hook's frames read back (presentation)");

// coop-pt6roulette test hook (DC_LOBBY_TEST_BETWEEN=A:B): the lobby's frames A to B as an interpolating window shows them between
// ticks. After each, the frame (the tick's own image) is read back, and the display frame half way from the tick before to it
// (DC_SCREENSHOT_ALPHA's); over each seat's well, the pixels of the half-way frame off both ticks' (no pixel of either tick within 6
// (of 640) of it within 48 in every channel: a pan moves a model a few pixels, it does not bring one) are counted: "lobby: test: between frame F seat S: P pixels off both ticks". A member through another's camera
// (the renderer's cameras paired by index across a reordered tick) lays a whole model where neither tick had one.
struct BetweenTest {
    int                  from = -1, to = -1;
    gfx::LogicalRect     well[kSeats]{};
    bool                 drawn[kSeats] = {};
    std::vector<uint8_t> last; // (the tick before's image)
};
BetweenTest g_between;
COOP_LOCAL(g_between, "a test hook's frames read back (presentation)");

// coop-lobbycards2 test hook (DC_LOBBY_TEST_WELLS=1; Jep 12-03: "the title menu rows showed over Goro's card" in the card sheets, drawn
// in the demo's wells on the title menu): each frame the lobby is up, the title menu's rows drawn that frame under it, each as its hit
// box (title_menu.cpp's: x 193, 256 wide, from 6 above its capitals to the next row's), against the six card wells, said once a change:
// "lobby: test: title rows under the lobby: N, over a card well: M (...)". The Multi-player submenu's rows as TitleMpDraw draws them
// (TitleRowDrawn); the title's own rows where its TitleDraw draws them (title::menu::Draw: a menu step, its submenu not open).
std::vector<int> g_title_rows;
COOP_LOCAL(g_title_rows, "a test hook's frames read back (presentation)");

bool g_demo_wells = false; // (the card sheets' wells drawn: coop-lobbycards3)
COOP_LOCAL(g_demo_wells, "a test hook's frames read back (presentation)");
std::vector<dc::ui::Rect> g_title_hand; // (the title's hand drawn this frame: coop-lobbycards3)
COOP_LOCAL(g_title_hand, "a test hook's frames read back (presentation)");

void WellsSaid(bool demo = false) {
    static const bool on = TestEnvOn("DC_LOBBY_TEST_WELLS");
    COOP_LOCAL_FN(log) static std::string said;
    if (!on) {
        g_title_rows.clear();
        g_title_hand.clear();
        return;
    }
    if (const int step = CProcess.no; !demo && (step == TITLE_STEP_RETURN_FADE_IN || step == TITLE_STEP_MENU || step == TITLE_STEP_MENU_BLINK ||
                                       step == TITLE_STEP_MENU_FADE_OUT) && !TitleMpOpen()) {
        for (int row = 0; row < dc::title::menu::RowCount(); row++) {
            g_title_rows.push_back(row);
        }
    }
    std::vector<dc::ui::Rect> rows;
    for (const int row : g_title_rows) {
        const int top = dc::title::menu::TextTop(row);
        rows.emplace_back(193, top - 6, 256, dc::title::menu::TextTop(row + 1) - top);
    }
    rows.insert(rows.end(), g_title_hand.begin(), g_title_hand.end()); // (coop-lobbycards3: the hand, a 32 square, among them)
    std::string wells, over;
    int         n_over = 0;
    char        part[96];
    for (int s = 0; s < kSeats; s++) {
        const dc::ui::Rect well(kLeft + s * kPitch + kWellInset, kBoardY + kWellTop, kColumn - 2 * kWellInset, kWellH);
        std::snprintf(part, sizeof part, "%s%d,%d %dx%d", s > 0 ? "; " : "", well.x, well.y, well.w, well.h);
        wells += part;
        for (const dc::ui::Rect &row : rows) {
            if (row.x < well.x + well.w && well.x < row.x + row.w && row.y < well.y + well.h && well.y < row.y + row.h) {
                std::snprintf(part, sizeof part, "%srow %d,%d %dx%d over well %d", n_over > 0 ? "; " : "", row.x, row.y, row.w, row.h, s + 1);
                over += part;
                n_over++;
            }
        }
    }
    const std::string line = std::string(demo ? "title rows over the card sheets' wells: " : "title rows under the lobby: ") + std::to_string(g_title_rows.size()) +
                             (demo ? ", hands " + std::to_string(g_title_hand.size()) : std::string()) + ", over a card well: " + std::to_string(n_over) +
                             (over.empty() ? "" : " (" + over + ")") + "; wells " + wells;
    if (line != said) {
        said = line;
        std::fprintf(stderr, "lobby: test: %s\n", line.c_str());
    }
    g_title_rows.clear();
    g_title_hand.clear();
}

int GhostAt() {
    static const int at = TestEnvInt("DC_LOBBY_TEST_GHOST", -1);
    return at;
}

bool GhostHides() {
    return GhostAt() >= 0 && g_ghost.frame >= GhostAt();
}

// coop-sixseats (step 3, Y1): the seats the link takes (coop-wave7: six; a test's DC_NETPLAY_TEST_PLAYERS fewer: NetplayLinkPlayers). DC_LOBBY_MUTATE=seats_two
// (twin): two, as before.
struct State;
bool GuestLocalsOn();
int  GuestLocalOfSeat(int s);

int LinkSeats() {
    return std::min(kSeats, Mutated("seats_two") ? kLinkPlayers : NetplayLinkPlayers());
}

// coop-sixseats: a guest's seat s is the star's peer s - 1 (its player s + 1, the joiners by player - 2): seat 2's is peer 0, the link's
// own. The host learns a guest's address as its seat's peer and sends its table there, so a third guest never takes over seat 2's peer.
// DC_LOBBY_MUTATE=seats_one_peer (twin): every guest at peer 0, as before.
// coop-sixregroup: that peer is where the link has the seat's player now (NetplaySeatPeer). DC_LOBBY_MUTATE=seat_peer_fixed (twin): seat s at
// peer s - 1 for good, as before.
int SeatPeer(int s) {
    if (s < 1 || Mutated("seats_one_peer")) {
        return 0;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (p.slot() == s && !Mutated("seat_peer_fixed")) {
            return NetplaySeatPeer(p);
        }
    }
    return s - 1;
}

void AimSeat(int s) {
    if (SeatPeer(s) == 0) {
        NetSocketAnswerHello();
    } else if (NetSocketSenderPeer() != SeatPeer(s)) {
        NetSocketTakeSenderAs(SeatPeer(s));
    }
}

int Present() {
    int n = 0;

    for (const Seat &seat : g.seats) {
        n += seat.present ? 1 : 0;
    }
    return n;
}

// Members on offer: the save's party, and the next members in story order until there are as many as players (Jep, 20:45Z:
// N players always have N members; a party of one still lends Xiao, as the game's stand-in rule does).
// coop-debugunlock: while the session's debug mode is on, all six (CoopPartyOpen: those not joined are lent, never saved).
int Usable() {
    if (CoopDebugLoans()) {
        return kSeats;
    }
    // coop-pickfix (main 850f1fc2's red test_starjoin pick test): a player in seat N means N players, so N members can play, whatever the
    // story's party (a third player in a Toan + Xiao story takes Goro); Present() alone missed a seat below it left open.
    int top = 0;

    for (int s = 0; s < kSeats; s++) {
        top = g.seats[s].present ? s + 1 : top;
    }
    return std::clamp(std::max({g.party, 2, Present(), top}), 1, kSeats);
}

bool IsUsable(int member) {
    return member >= 0 && member < Usable();
}

// Every member's model, those not yet in the story too (Jep, 2026-10-31: all six on screen, those as silhouettes; the
// cards set each one's silhouette as they first draw, CardShade).
void OpenModels() {
#if DC_LOBBY_MODELS
    int members[kSeats];
    for (int m = 0; m < kSeats; m++) {
        members[m] = m;
        g.card_state[m] = -1;
    }
    lobbymodels::Open(members, kSeats);
#endif
}

// The seat that locked member, -1 none.
int LockedBy(int member) {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].pick == member) {
            return s;
        }
    }
    return -1;
}

bool Free(int member, int for_seat) {
    const int by = LockedBy(member);

    // DC_LOBBY_MUTATE=pick_shared (l-lobby-two-lock's twin): a face locked by one seat may be locked by another too.
    return IsUsable(member) && (by < 0 || by == for_seat || Mutated("pick_shared"));
}

bool EveryoneLocked() {
    if (Mutated("start_unlocked")) {
        return true;
    }
    for (const Seat &seat : g.seats) {
        if (seat.present && seat.pick < 0) {
            return false;
        }
    }
    return Present() > 0;
}

std::string SeatName(int s) {
    return g.seats[s].name.empty() ? "Player " + std::to_string(s + 1) : g.seats[s].name;
}

void Note(const std::string &text) {
    if (g.playing) {
        return; // (coop-joinlobby: the host's game draws no lobby: its player sees nothing of a joiner's card)
    }
    g.note = text;
    g.note_frames = 180;
}

void SoundMove() {
    TiPlayVolSE(MIDI_PORT_UNK_D, 122, 24, 1.0f);
}

void SoundPick() {
    TiPlayVolSE(MIDI_PORT_SE_DEFAULT, 38, 20, 1.0f);
}

void SoundRefuse() {
    TiPlayVolSE(MIDI_PORT_UNK_D, 122, 25, 1.0f);
}

// The first member at or after from (in step's direction) the seat may take; from itself if none.
int NextFree(int s, int from, int step) {
    const int usable = Usable();

    for (int i = 0; i < usable; i++) {
        const int member = ((from + step * i) % usable + usable) % usable;

        if (Free(member, s)) {
            return member;
        }
    }
    return from;
}

// The member Left / Right shows next in seat s's own slot (Jep, 2026-11-01: each player's own slot, Left/Right changes who
// is in it): every member in turn, those another seat has locked (darkened) and those not yet in the story (silhouettes)
// too, so the slot shows why one is not on offer; Cross refuses those (Lock). DC_LOBBY_MUTATE=slots_free_only
// (l-lobby -Case slots' twin): the old board walk, free members only.
int NextShown(int s, int from, int step) {
    if (Mutated("slots_free_only")) {
        return NextFree(s, from + step, step);
    }
    return ((from + step) % kSeats + kSeats) % kSeats;
}

// A new seat's first member: the first free one no other seat's slot shows (two players never start on one face), else
// the first free one.
int FirstShown(int s) {
    for (int member = 0; member < Usable(); member++) {
        bool shown = false;

        for (int other = 0; other < kSeats; other++) {
            shown = shown || (other != s && g.seats[other].present && (g.seats[other].pick == member || g.seats[other].hover == member));
        }
        if (!shown && Free(member, s)) {
            return member;
        }
    }
    return NextFree(s, 0, 1);
}

bool NameInUse(const std::string &name, int except) {
    for (int s = 0; s < kSeats; s++) {
        if (s != except && g.seats[s].present && !g.seats[s].naming && SameName(g.seats[s].name, name)) {
            return true;
        }
    }
    return false;
}

// The host: seat s takes profile name (made if new), remembered for its identity.
bool Name(int s, const std::string &name) {
    Seat &seat = g.seats[s];

    // DC_LOBBY_MUTATE=join_refuse_off (l-lobby-join-card-taken's twin): the host's game takes a joiner's profile in use.
    if (name.empty() || (NameInUse(name, s) && !(g.playing && Mutated("join_refuse_off")))) {
        std::fprintf(stderr, "lobby: seat %d profile %s refused (in use)\n", s + 1, name.c_str());
        return false;
    }
    Profile *profile = ProfileNamed(name);

    if (profile == nullptr) {
        g_profiles.push_back(Profile{name});
        profile = &g_profiles.back();
        std::fprintf(stderr, "lobby: profile %s made\n", name.c_str());
    }
    if (seat.identity != 0 && std::find(profile->ids.begin(), profile->ids.end(), seat.identity) == profile->ids.end()) {
        for (Profile &other : g_profiles) {
            other.ids.erase(std::remove(other.ids.begin(), other.ids.end(), seat.identity), other.ids.end());
        }
        profile->ids.push_back(seat.identity);
    }
    seat.name = profile->name; // (the profile's own spelling)
    seat.naming = false;
    WriteProfiles();
    std::fprintf(stderr, "lobby: seat %d is %s\n", s + 1, name.c_str());
    return true;
}

// The profiles a seat may pick: the host's, less those another present seat uses.
std::vector<std::string> FreeProfiles(int s) {
    std::vector<std::string> out;

    for (const Profile &profile : g_profiles) {
        if (!NameInUse(profile.name, s)) {
            out.push_back(profile.name);
        }
    }
    return out;
}

// coop-playseatfree (Jep's 11-23 playtest: seats 4-6 stayed "online - Locked in" after their copies were refused or stopped): the host's
// game frees the seat of a player its link calls gone, and keeps what the seat held under its owner's identity: while nobody else takes
// the seat, the owner's copy saying Hello again takes it back as it was (no card), as before (SeatGone, HostReceive).
Seat g_gone_seats[kSeats];
COOP_LOCAL(g_gone_seats, "this copy's lobby screen and its join picks (before the link: each copy's own)");

void TakeSeat(int s, bool local, std::uint64_t identity = 0) {
    Seat &seat = g.seats[s];

    g_gone_seats[s] = Seat{}; // (coop-playseatfree: taken by another: no longer its old owner's to take back)
    seat = Seat{};
    seat.present = true;
    seat.local = local;
    seat.identity = identity;
    seat.hover = FirstShown(s);
    // The seat is lit by its player's Start (Jep, 2026-10-31); the host's own already pressed through the title.
    seat.active = local && s == 0;
    // A returning player is matched to its profile by itself; else its card asks (plan 4.10). DC_LOBBY_TEST_NAME=name: the
    // host's own seat takes that profile without the ask (a later test's).
    ReadProfiles();
    const Profile *known = identity != 0 ? ProfileOf(identity) : nullptr;
    const char    *test_name = s == 0 ? TestEnv("DC_LOBBY_TEST_NAME") : nullptr;

    seat.naming = true;
    if (known != nullptr && !NameInUse(known->name, s)) {
        Name(s, known->name);
        if (known->last >= 0 && Free(known->last, s)) {
            seat.hover = known->last;
        }
    } else if (test_name != nullptr) {
        Name(s, test_name);
    }
    std::fprintf(stderr, "lobby: seat %d taken (%s, on %s)\n", s + 1, seat.naming ? "asking its profile" : SeatName(s).c_str(), local ? "this PC" : "the link");
}

// A player on this PC takes seat s with its controller: lit at once (its Start took the seat), the screen question first,
// then its profile on its card. Its identity is this copy's and the seat's (one per seat on this PC, never 0): its window
// joins the game with it later, and its profile keeps it (a returning player on that seat picks its profile again).
// coop-splitfirst (Jep 11-23, the v0.3 playtest: his third controller's straight Cross took Multiwindow, its own window behind his
// fullscreen split): a local seat's card, the host's and a joining PC's, in the lobby and in play, opens with its hand on Split Screen
// (players on one PC share its one screen); Up/Down still change it. DC_LOBBY_MUTATE=card_multi_first (twin): on Multiwindow, as before.
bool CardMultiFirst() {
    return Mutated("card_multi_first");
}

// coop-v03pt2-g13 (Jep 11-30: "do not do a 6 player in one window screen, if they want to do 5 people on one device, they need to also use
// multiwindow"): one PC's split window holds at most kSplitMaxViews (4) panes: player 1's (or a joining PC's own player's) and three Split
// seats. A seat's card past that offers Multiwindow alone: its hand on it, Split Screen drawn dim and refused. Before, a fifth Split seat
// was taken and lost at the start (no pane, no window). Counted on this PC: the host's own seats, or a joining PC's own locals; in play
// the panes the window has already. DC_LOBBY_MUTATE=split_past_four (twin): Split Screen offered on every card, as before.
bool PlayingShown();

bool SplitRoomFor(int s) {
    if (Mutated("split_past_four")) {
        return true;
    }
    int panes = 1;
    if (g.guest) {
        if (std::none_of(std::begin(g.locals), std::end(g.locals), [s](const auto &l) { return l.seat == s; })) {
            return true; // (another PC's seat: its own window's count)
        }
        for (const auto &l : g.locals) {
            panes += l.pad >= 0 && l.seat >= 0 && l.seat != s && !l.screen_ask && !l.screen_multi ? 1 : 0;
        }
    } else {
        if (s < 0 || s >= kSeats || !g.seats[s].local) {
            return true;
        }
        for (int o = 1; o < kSeats; o++) {
            const Seat &seat = g.seats[o];
            panes += o != s && seat.present && seat.local && !seat.screen_ask && !seat.screen_multi && seat.pad >= 0 ? 1 : 0;
        }
    }
    if (PlayingShown()) {
        int players[kSplitMaxViews] = {};
        panes = std::max(panes, SplitPanePlayers(players)); // (view 0's among them)
    }
    return panes < kSplitMaxViews;
}

// The card's hand goes to Multiwindow when the window has no pane left (said once a card).
void SplitRoomCheck(int s, bool &multi) {
    if (!multi && !SplitRoomFor(s)) {
        multi = true;
        std::fprintf(stderr, "lobby: seat %d's card: the split window has %d panes: Multiwindow only\n", s + 1, kSplitMaxViews);
    }
}

// coop-v03pt2-g13 (Jep 11-30: "make sure a start button after a multi window doesnt open the controller for both windows. Maybe whichever
// window is active"): one copy on a PC takes its new controllers' seats (the host's own copy, or a joining PC's: a Multiwindow seat's copy
// never does, GuestLocalsOn), and only while its window has the focus: its own window, or its split screen's (the owner's, SplitWindowFocused).
// A Start pressed while another of the PC's game windows is in front (another seat's Multiwindow window) takes no seat; with another program in
// front, the PC's main window takes it (coop-pt3-focusstart). A headless test copy has no desktop: always. DC_LOBBY_TEST_FOCUS=other (tests):
// another game window in front (other_in_play: in play only); none: another program in front. DC_LOBBY_MUTATE=start_any_window (twin): any focus.
bool PlayingShown();

// coop-v03pt2-g13d: this copy's own player's controller is its window's (the host's, or a Multiwindow window's handed one): claimed once seen.
void ClaimOwnPad(int pad) {
    COOP_LOCAL_FN(own) static int claimed = -1;
    if (pad >= 0 && pad != claimed && SplitPadClaim(pad)) {
        claimed = pad;
    }
}

// coop-pt3-focusstart: no game window of this PC in front (another program is), and this copy's is the PC's main window: it takes the Start.
bool MainTakesStart(int pad) {
    if (Mutated("start_front_only") || !SplitMainTakesStart()) {
        return false;
    }
    std::fprintf(stderr, "lobby: controller %d's Start: no game window of this PC in front: the main window seats it\n", pad + 1);
    return true;
}

bool StartTakesSeatHere(int pad) {
    if (Mutated("start_any_window")) {
        return true;
    }
    bool focused = true;
    // (DC_LOBBY_TEST_FOCUS=pads:N,M (coop-v03pt2-g13d): this window is in front for those controllers' Starts alone, as a player turns to
    // the window they play on)
    if (const char *test = TestEnv("DC_LOBBY_TEST_FOCUS"); test != nullptr && std::strncmp(test, "pads:", 5) == 0) {
        focused = false;
        for (const char *at = test + 5; *at != '\0'; at = std::strchr(at, ',') != nullptr ? std::strchr(at, ',') + 1 : at + std::strlen(at)) {
            focused = focused || std::atoi(at) == pad + 1;
        }
    } else if (test != nullptr && std::strcmp(test, "none") == 0) {
        focused = MainTakesStart(pad); // (coop-pt3-focusstart: no game window of the PC in front)
    } else if (test != nullptr) {
        focused = std::strcmp(test, "other") != 0 && !(std::strcmp(test, "other_in_play") == 0 && PlayingShown());
    } else if (SplitCopyHeadless()) {
        focused = true;
    } else {
        // coop-pt3-focusstart (Jep's playtest 3 #7, 12-01: "the other 2 controllers beside P1 aren't being accepted", a console in front):
        // the rule is among the PC's own game windows: this one in front, or none of them in front (another program: controllers play in
        // the background) and this is the PC's main window (player 1's). DC_LOBBY_MUTATE=start_front_only (twin): this window in front only.
        focused = SplitWindowInFront() || MainTakesStart(pad);
    }
    if (!focused) {
        std::fprintf(stderr, "lobby: controller %d's Start: another window has the focus: no seat in this one\n", pad + 1);
        return false;
    }
    // coop-v03pt2-g13d: one controller, one seat, across the PC's windows (each a lobby of its own): a controller another window seated is
    // that window's (the PC's claims, SplitPadClaim)
    if (!SplitPadClaim(pad)) {
        std::fprintf(stderr, "lobby: controller %d's Start: another window of this PC has it: no seat in this one\n", pad + 1);
        return false;
    }
    return true;
}

void TakeLocalSeat(int s, int pad) {
    TakeSeat(s, true);

    Seat &seat = g.seats[s];

    seat.identity = (Identity() ^ (0x9E3779B97F4A7C15ull * (std::uint64_t) (s + 1))) | 1;
    seat.pad = pad;
    seat.active = true;
    seat.screen_ask = true;
    seat.screen_multi = CardMultiFirst();
    SplitRoomCheck(s, seat.screen_multi);
}

// One seat's controller this frame (Jep's playtest, 2026-10-31: P2's presses reached P1's hand and P1's Leave?): the host's
// own seat takes its own controller alone (LAN pack 7, 2026-11-01: the game's pad was P2's controller, so masking her
// presses out of it left P1 none); each other local controller drives its own seat; a guest copy's seat its own controller
// (StepGuestPad).
struct Pad {
    std::uint16_t down = 0;
    std::uint16_t on = 0;

    bool Down(int mask) const {
        return (down & mask) != 0;
    }
    bool On(int mask) const {
        return (on & mask) != 0;
    }
};

Pad OwnPad() {
    Pad pad;

    // The host's seat: its own controller as StepLocalPads read it this frame, never the game's pad (on the title that is the
    // first controller, or the one client's controller last pressed: P2's in Jep's LAN pack 7 playtest).
    // DC_LOBBY_MUTATE=pad_follows (l-lobby -Case pads' twin): the game's pad, as before.
    if (!g.guest && !Mutated("pad_follows")) {
        // (DC_LOBBY_TEST_OWN_PAD_OFF=1: a test's own controller presses only, DC_LOBBY_TEST_PRESS pad-*: the title's script's Crosses
        // keep coming into the lobby)
        static const bool own_off = TestEnvIs("DC_LOBBY_TEST_OWN_PAD_OFF", "1");
        pad.down = (own_off ? 0 : g.host_down) | g.test_down;
        pad.on = (own_off ? 0 : g.host_on) | g.test_down;
        g.test_down = 0;
        return pad;
    }
    // A guest's seat (coop-lobbyleave, LAN pack 8, 2026-11-04: the friend's Start never lit his seat): its own controller's
    // presses as StepGuestPad read them. The game's pad cannot give them: GamePad.Down and On answer 0 or 1, not the buttons,
    // and Down is 0 for any mask with L3 or R3 in it, so Down(0xFFFF) read nothing at all; the tests lit a guest's seat by
    // DC_LOBBY_TEST_PRESS, past the pad. DC_LOBBY_MUTATE=guest_gamepad (l-lobby -Case guest-pad's twin): the game's pad, as before.
    if (g.guest && !Mutated("guest_gamepad")) {
        pad.down = g.guest_down;
        pad.on = g.guest_on;
        return pad;
    }
    pad.down = (std::uint16_t) GamePad.Down(0xFFFF);
    pad.on = (std::uint16_t) GamePad.On(0xFFFF);
    return pad;
}

// A guest copy's own controller this frame (NetplayLobbyOwnPad: the one its join reads), read every frame of its lobby so
// a press is new once. (kInput* and PAD_* are the same bits; a controller pulled out reads released.)
// ---- coop-sixseats step 4: local seats on a joining PC (DC_NETPLAY_TEST_PLAYERS; the third seat stays shut for players until wave 7)

// This copy is a guest that may seat its own other controllers: not a seat's copy a PC started (handed: its one controller is its
// seat's). DC_LOBBY_MUTATE=guest_locals_off (twin): never, as before (a joining PC had no local seats).
bool GuestLocalsOn() {
    // (coop-v03pt2-g13d: a Multiwindow pick's window, DC_LOBBY_WINDOW_PC, is a PC of its own: its controllers' Starts take its seats)
    static const bool handed = std::getenv("DC_LOBBY_WINDOW_PC") == nullptr &&
                               (std::getenv("DC_NETPLAY_LOCAL_PAD") != nullptr || std::getenv("DC_NETPLAY_PLAYER_ID") != nullptr);
    return g.guest && !handed && !Mutated("guest_locals_off");
}

int GuestLocalOfSeat(int s) {
    for (int k = 0; k < kSeats; k++) {
        if (g.locals[k].pad >= 0 && g.locals[k].seat == s) {
            return k;
        }
    }
    return -1;
}

Wire          Make(Kind kind);
void          CopyName(char out[16], const std::string &name);
std::uint16_t TestPadPress(int pad);

// coop-pt6c-lobbyseat (Jep's playtest 6c, 12-02: "P2 can press start to join, but then cant move up or down or press x to select splitscreen or
// cancel, you can hear them press start again"): a lone player's pad 0 reads every controller at once (InputSetPadsMerged), so a seat step
// reading pad 0 as "controller 1" saw each other controller's press on it too. His own controller was controller 4, so pad 0 was not his to
// skip: controller 2's Start took seat 2 for "controller 1" (its card then read controller 1, nobody's) and the same Start on controller 2
// itself found seat 2 held; every later Start of it was refused, its Up/Down/Cross/Circle read by no card. Every seat step (in play, the
// host's and a joining PC's; before the start, a joining PC's, whose pads nothing pins) reads each controller as itself. The test's presses
// (tests[pad]) are made as the device makes them: a merged pad 0 shows every other one's too.
// DC_LOBBY_MUTATE=seat_pads_merged (twin): read as the game reads them, merged, as before.
InputPadState PadAlone(int pad, const std::uint16_t (&tests)[kInputPadCount]) {
    const bool merged = InputPadsMerged();
    const bool alone = !Mutated("seat_pads_merged");
    if (alone) {
        InputSetPadsMerged(false);
    }
    InputPadState state = InputGetPad(pad); // (a copy: the merge is put back before the next read)
    InputSetPadsMerged(merged);
    state.buttons |= tests[pad];
    for (int other = 1; other < kInputPadCount && pad == 0 && merged && !alone; other++) {
        state.buttons |= tests[other];
    }
    return state;
}
constexpr std::uint16_t kNoTests[kInputPadCount] = {};

// A local seat's message to the host: its own identity, its card's answers (its profile is "Player N", its seat's number).
void SendLocal(Kind kind, int k) {
    const auto &l = g.locals[k];
    Wire        wire = Make(kind);
    wire.identity = l.identity;
    wire.your_seat = kNone;
    wire.hover = l.hover >= 0 ? (std::uint8_t) l.hover : kNone;
    wire.want = l.want >= 0 ? (std::uint8_t) l.want : kNone;
    wire.active = 1;
    wire.named = l.seat >= 0 && !l.screen_ask ? 1 : 0;
    CopyName(wire.name, l.seat >= 0 ? "Player " + std::to_string(l.seat + 1) : std::string());
    wire.split_view = !l.screen_ask && !l.screen_multi ? 1 : 0;
    NetSocketSend(&wire, sizeof wire);
}

void StepGuestPad();

// The guest's other controllers (as the host's StepLocalPads): Start asks the host for a seat; its card asks Split Screen or
// Multiwindow (Up/Down/Left/Right, Cross picks, Circle gives it back); then Left/Right its member, Cross locks it.
void StepGuestLocalPads() {
    if (!GuestLocalsOn()) {
        return;
    }
    static const int own = std::max(0, NetplayActivePad());
    ClaimOwnPad(own); // (coop-v03pt2-g13d: this window's own player's controller)
    std::uint16_t tests[kInputPadCount] = {};
    for (int pad = 0; pad < kInputPadCount; pad++) {
        tests[pad] = TestPadPress(pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        InputPadState       state = PadAlone(pad, tests);
        const std::uint16_t test = tests[pad];
        state.connected = state.connected || test != 0;
        const std::uint16_t down = static_cast<std::uint16_t>(state.buttons & ~g.pad_last[pad]);
        g.pad_last[pad] = state.buttons;
        if (pad == own || !state.connected || down == 0) {
            continue;
        }
        int k = -1;
        for (int i = 0; i < kSeats; i++) {
            k = g.locals[i].pad == pad ? i : k;
        }
        if (k < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            for (int i = 0; i < kSeats && k < 0; i++) {
                k = g.locals[i].pad < 0 ? i : -1;
            }
            auto &l = g.locals[k];
            l = State::GuestLocal{};
            l.pad = pad;
            l.screen_multi = CardMultiFirst();
            l.identity = (Identity() ^ (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(pad + 11))) | 1;
            SoundPick();
            std::fprintf(stderr, "lobby: controller %d on this joining PC asks the host for a seat\n", pad + 1);
            SendLocal(kHello, k);
            continue;
        }
        auto &l = g.locals[k];
        if (l.seat < 0) {
            continue; // (the host's table names its seat)
        }
        if (l.screen_ask) {
            SplitRoomCheck(l.seat, l.screen_multi);
            if (down & (kInputLeft | kInputRight | kInputUp | kInputDown)) {
                l.screen_multi = !l.screen_multi;
                SoundMove();
                SplitRoomCheck(l.seat, l.screen_multi);
            } else if (down & kInputCircle) {
                SoundMove();
                std::fprintf(stderr, "lobby: controller %d gave seat %d back\n", pad + 1, l.seat + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
                SendLocal(kBye, k);
                l = State::GuestLocal{};
            } else if (down & kInputCross) {
                // coop-v03pt2-g13e (same rules on every PC): a joining PC's Multiwindow pick opens its window now, as the host's PC's
                // does (PickScreen): its own lobby joining the host, this seat given back for it to take. DC_LOBBY_MUTATE=window_at_start (twin).
                if (l.screen_multi && !PlayingShown() && !Mutated("window_at_start")) {
                    char                why[128] = "";
                    const unsigned long pid = NetplayLobbyGuestOpenWindowPc(pad, l.identity, why, sizeof why);
                    if (pid == 0) {
                        SoundRefuse();
                        Note(std::string("No window: ") + why);
                        std::fprintf(stderr, "lobby: seat %d (this joining PC)'s Multiwindow: its window did not start: %s\n", l.seat + 1, why);
                        continue;
                    }
                    SoundPick();
                    std::fprintf(stderr, "lobby: seat %d (this joining PC)'s Multiwindow opens its window now (controller %d, pid %lu): a PC of its "
                                         "own joins the host's lobby; the seat is given back\n", l.seat + 1, pad + 1, pid);
                    SplitPadHand(pad, pid); // (coop-pt3-multiwin: its window's from now)
                    SendLocal(kBye, k);
                    l = State::GuestLocal{};
                    continue;
                }
                SoundPick();
                l.screen_ask = false;
                l.hover = NextFree(l.seat, 0, 1);
                std::fprintf(stderr, "lobby: seat %d on this joining PC (controller %d): %s\n", l.seat + 1, pad + 1, l.screen_multi ? "Multiwindow" : "Split Screen");
                SendLocal(kRequest, k);
            }
            continue;
        }
        if (g.seats[l.seat].pick >= 0) {
            continue; // (locked: the host's table says so)
        }
        if (down & (kInputLeft | kInputRight)) {
            l.hover = NextFree(l.seat, l.hover, down & kInputLeft ? -1 : 1);
            SoundMove();
            SendLocal(kRequest, k);
        } else if (down & kInputCross) {
            l.want = l.hover;
            SoundPick();
            std::fprintf(stderr, "lobby: seat %d on this joining PC asks to lock %s\n", l.seat + 1, IsUsable(l.want) ? kMembers[l.want] : "?");
            SendLocal(kRequest, k);
        }
    }
}

// The start on a joining PC: its local seats' copies, a pane of this window each (Split Screen) or a window (Multiwindow), each joining
// the host as its seat's player (its identity, its controller), as the host's own HandOffLocalSeats does on the host's PC.
void HandOffGuestLocals() {
    if (!GuestLocalsOn()) {
        return;
    }
    int split = 0;
    for (const auto &l : g.locals) {
        split += l.pad >= 0 && l.seat >= 0 && !l.screen_ask && !l.screen_multi ? 1 : 0;
    }
    bool split_on = false;
    if (split > 0) {
        char why[96] = "";
        split_on = SplitStartSession(std::min(1 + split, kSplitMaxViews), why, sizeof why);
        std::fprintf(stderr, "lobby: split screen on this joining PC for %d seat(s): %s\n", split, split_on ? "this window is split" : why);
    }
    int  view = 1;
    bool any = false;
    for (const auto &l : g.locals) {
        if (l.pad < 0 || l.seat < 0 || l.screen_ask) {
            continue;
        }
        any = true;
        if (!l.screen_multi && split_on && view < kSplitMaxViews) {
            NetplayLobbyHandOffSplit(l.seat, NetplayActivePad(), l.pad, l.identity, SplitSessionName(), view);
            std::fprintf(stderr, "lobby: seat %d (this joining PC) hands controller %d to its pane (view %d)\n", l.seat + 1, l.pad + 1, view);
            view++;
        } else {
            NetplayLobbyHandOff(l.seat, NetplayActivePad(), l.pad, l.identity);
            std::fprintf(stderr, "lobby: seat %d (this joining PC) hands controller %d to its own window\n", l.seat + 1, l.pad + 1);
        }
    }
    char why[128] = "";
    if (any && !NetplayLobbyGuestHandOffsNow(why, sizeof why)) {
        std::fprintf(stderr, "lobby: this joining PC's seats' copies not started: %s\n", why);
    }
}

void StepGuestPad() {
    g.guest_pad = NetplayLobbyOwnPad();
    const std::uint16_t buttons = g.guest_pad.connected ? g.guest_pad.buttons : 0;

    g.guest_down = (std::uint16_t) (buttons & ~g.guest_last);
    g.guest_on = buttons;
    g.guest_last = buttons;
    g.test_down = 0; // (coop-pt4joinflow: a guest's scripted pad-* presses came in through its controller's read above, OwnInput)
}

// The keyboard's typing for a name or a code (Jep: the keyboard should work for both): letters and digits as typed (only
// those in allowed), Backspace deletes, Enter is done. True when a key was typed or is still held this frame (its pad presses
// then go unread: the keyboard's letters are the pad's buttons too). Read every frame of a typing seat (StepLocalPads), so a
// key's last state is never stale.
// Test hook (DC_LOBBY_TEST_KEYS="keys@from-to,..."): the keyboard as if each item's keys (A-Z, 0-9; '<' Backspace, '>'
// Enter) were held from..to seconds after the lobby showed, beside the real keyboard (an input script's keys never reach
// SDL's keyboard state, which the lobby reads). A row's typist on the lobby's own clock (l-lobby -Case typist).
bool TestKeyHeld(SDL_Scancode code) {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_KEYS");

    if (spec == nullptr || g.phase != Phase::Run) {
        return false;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.shown_at).count();

    for (const char *at = spec; at != nullptr && *at != '\0';) {
        const char *sign = std::strchr(at, '@');
        double      from = 0.0, to = -1.0;

        if (sign == nullptr || std::sscanf(sign + 1, "%lf-%lf", &from, &to) != 2) {
            return false;
        }
        for (const char *c = at; c < sign && now >= from && now <= to; c++) {
            const SDL_Scancode key = *c >= 'A' && *c <= 'Z' ? (SDL_Scancode) (SDL_SCANCODE_A + (*c - 'A'))
                                     : *c == '0'            ? SDL_SCANCODE_0
                                     : *c >= '1' && *c <= '9' ? (SDL_Scancode) (SDL_SCANCODE_1 + (*c - '1'))
                                     : *c == '<'            ? SDL_SCANCODE_BACKSPACE
                                     : *c == '>'            ? SDL_SCANCODE_RETURN
                                                            : SDL_SCANCODE_UNKNOWN;
            if (key == code) {
                return true;
            }
        }
        at = std::strchr(sign, ',');
        at = at != nullptr ? at + 1 : nullptr;
    }
    return false;
}

// Whether any key is held for the test (DC_LOBBY_TEST_KEYS).
bool TestAnyKeyHeld() {
    for (int code = SDL_SCANCODE_A; code <= SDL_SCANCODE_0; code++) {
        if (TestKeyHeld((SDL_Scancode) code)) {
            return true;
        }
    }
    return TestKeyHeld(SDL_SCANCODE_RETURN) || TestKeyHeld(SDL_SCANCODE_BACKSPACE);
}

bool KeyboardTyping(std::string &text, const char *allowed, std::size_t most, bool *enter) {
    const bool *state = SDL_GetKeyboardState(nullptr);
    bool        typed = false;

    *enter = false;
    if (state == nullptr) {
        return false;
    }
    for (int i = 0; i < 38; i++) {
        const bool      letter = i < 26;
        const char      c = letter ? (char) ('A' + i) : i < 36 ? (char) ('0' + (i - 26)) : 0;
        const SDL_Scancode code = letter ? (SDL_Scancode) (SDL_SCANCODE_A + i)
                                  : i < 36 ? (SDL_Scancode) (i == 26 ? SDL_SCANCODE_0 : SDL_SCANCODE_1 + (i - 27))
                                  : i == 36 ? SDL_SCANCODE_BACKSPACE : SDL_SCANCODE_RETURN;
        // (coop-forwardtype: on a split screen the keys held in the owner's window come forwarded; DC_LOBBY_MUTATE=forwarded_keys_unread: not read)
        const bool      held = state[code] || TestKeyHeld(code) || (SplitForwardedKeyHeld(code) && !Mutated("forwarded_keys_unread"));

        if (held && !g.keys[i]) {
            typed = true;
            if (i == 36) {
                if (!text.empty()) {
                    text.pop_back();
                }
            } else if (i == 37) {
                *enter = true;
            } else if (std::strchr(allowed, c) != nullptr && text.size() < most) {
                text += c;
            }
        }
        g.keys[i] = held;
        // (a key still held keeps the pad's read off too: the keyboard's keys are the first controller's buttons and stick)
        typed = typed || held;
    }
    return typed;
}

// The profile ask on this copy's own card: Left/Right through the free profiles and "New", Cross picks; "New" opens the
// name entry: the keyboard types it, or the pad (Up/Down a letter, Right add, Left delete); Cross or Enter done, Circle back.
// A seat's locking Cross let go: this copy's own seat's, or another local player's on the host's copy (each its own).
bool &Armed(int s) {
    return !g.guest && s != 0 && g.seats[s].local ? g.seats[s].armed : g.attack_armed;
}

// Another seat on this copy types its profile's name (the keyboard has one typist at a time: Jep's playtest).
bool OtherTyping(int s) {
    for (int other = 0; other < kSeats; other++) {
        if (other != s && g.seats[other].present && g.seats[other].typing) {
            return true;
        }
    }
    return false;
}

// The seat on this copy the keyboard belongs to now: the one typing its profile's name, or the host's while its friend's
// NAT code entry is open; -1 none.
int KeyboardTypist() {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].naming && g.seats[s].typing) {
            return s;
        }
    }
    return g.code_open ? 0 : -1;
}

// Whether a key is held for a typist other than seat s (its keys are not s's buttons).
bool KeyboardHeldByOther(int s) {
    const int typist = KeyboardTypist();

    if (typist < 0 || typist == s) {
        return false;
    }
    int         count = 0;
    const bool *state = SDL_GetKeyboardState(&count);

    for (int i = 0; state != nullptr && i < count; i++) {
        if (state[i]) {
            return true;
        }
    }
    return TestAnyKeyHeld();
}

void StepNaming(int s, const Pad &pad) {
    Seat                          &seat = g.seats[s];
    const std::vector<std::string> names = g.guest ? g.guest_profiles : FreeProfiles(s);
    const int                      count = (int) names.size() + 1; // the last is "New"

    if (seat.typing) {
        static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        constexpr int         kLetterCount = 36;
        bool                  enter = false;

        if (KeyboardTyping(seat.entry, kLetters, 10, &enter) && !enter) {
            return;
        }
        if (enter && !seat.entry.empty()) {
            seat.typing = false;
            if (g.guest) {
                g.asked_name = seat.entry;
                Send(kRequest);
            } else if (!Name(s, seat.entry)) {
                SoundRefuse();
                Note(seat.entry + " is in use");
                return;
            }
            SoundPick();
            return;
        }
        if (pad.Down(PAD_UP) || pad.Down(PAD_DOWN)) {
            if (seat.entry.empty()) {
                seat.entry = "A";
            }
            seat.letter = (seat.letter + (pad.Down(PAD_UP) ? kLetterCount - 1 : 1)) % kLetterCount;
            seat.entry.back() = kLetters[seat.letter];
            SoundMove();
        } else if (pad.Down(PAD_RIGHT) && seat.entry.size() < 10) {
            seat.entry += kLetters[seat.letter];
            SoundMove();
        } else if (pad.Down(PAD_LEFT) && !seat.entry.empty()) {
            seat.entry.pop_back();
            SoundMove();
        } else if (pad.Down(PAD_CROSS) && !seat.entry.empty()) {
            seat.typing = false;
            if (g.guest) {
                g.asked_name = seat.entry;
                Send(kRequest);
            } else if (!Name(s, seat.entry)) {
                SoundRefuse();
                Note(seat.entry + " is in use");
                return;
            }
            SoundPick();
        } else if (pad.Down(PAD_CIRCLE)) {
            seat.typing = false;
            SoundMove();
        }
        return;
    }
    if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT)) {
        seat.profile = (seat.profile + (pad.Down(PAD_LEFT) ? count - 1 : 1)) % count;
        SoundMove();
    } else if (pad.Down(PAD_CROSS)) {
        if (seat.profile >= (int) names.size()) {
            // One typist at a time on this copy: not while the friend's NAT code or another local player's name is typed.
            if (g.code_open || OtherTyping(s)) {
                SoundRefuse();
                return;
            }
            seat.typing = true;
            seat.entry.clear();
            seat.letter = 0;
            SoundPick();
            return;
        }
        SoundPick();
        if (g.guest) {
            g.asked_name = names[seat.profile];
            Send(kRequest);
        } else if (!Name(s, names[seat.profile])) {
            SoundRefuse();
        }
    }
}

// ---- the live parts (coop-lobbyleave, Jep's pack 8 playtest, 2026-11-04: "it didn't sync that P2 was selecting their profile
// until they had already picked it. Neither player can see each other moving in the lobby"): a seat's naming card and its
// locked model's stick and swing go to the other copies as they change, not only its hand and its lock.
// DC_LOBBY_MUTATE=live_local (l-lobby -Case live's twin): neither is sent or shown, as before.

std::string NameOf(const char in[16]);

// Whether this copy plays seat s (the host: its own seat and its local controllers'; a guest: its own).
bool PlayedHere(int s) {
    // coop-sixseats: a guest plays its own seat and its PC's local seats (a joining PC's split screen). DC_LOBBY_MUTATE=guest_locals_off: its own alone.
    return g.guest ? s == g.me || (GuestLocalsOn() && GuestLocalOfSeat(s) >= 0) : g.seats[s].local;
}

// coop-seatkind: the seat's PC and pane. A seat played here is on this PC (this copy's own seat: a pane if this copy is one; a
// lobby seat of this PC not yet handed: a pane if its player chose Split screen); another's as its copy said (or the table).
std::uint64_t SeatPc(int s) {
    const Seat &seat = g.seats[s];
    return seat.pc != 0 ? seat.pc : PlayedHere(s) ? ThisPcId() : 0;
}

bool SeatSplit(int s) {
    const Seat &seat = g.seats[s];
    if (seat.pc != 0) {
        return seat.split;
    }
    if (s == g.me || (!g.guest && s == 0)) {
        return SplitView();
    }
    return PlayedHere(s) && !seat.screen_ask && !seat.screen_multi;
}

// The seat as this copy sees it (the developer 11-20: "same PC split -> split screen, same PC own window -> multiwindow, other PC -> online").
// DC_LOBBY_MUTATE=seat_kind_local (twin): Seat::local read as "this PC", as before.
std::string SeatWhere(int s) {
    if (Mutated("seat_kind_local")) {
        return g.seats[s].local ? "this PC" : "online";
    }
    const std::uint64_t pc = SeatPc(s);
    if (pc == 0) {
        return "joining";
    }
    if (pc != ThisPcId()) {
        return "online";
    }
    return SeatSplit(s) ? "split screen" : "multiwindow";
}

// A seat played here: its naming card's text as this copy shows it (the name typed, else the profile under its hand).
std::string CardText(int s) {
    const Seat &seat = g.seats[s];

    if (!seat.naming) {
        return "";
    }
    if (seat.typing) {
        return seat.entry;
    }
    const std::vector<std::string> names = g.guest ? g.guest_profiles : FreeProfiles(s);

    return seat.profile < (int) names.size() ? names[seat.profile] : "New";
}

std::int8_t StickByte(float v) {
    return (std::int8_t) std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f);
}

// The live parts of the seats this copy plays, as one number (a change sends them at once).
std::uint64_t LiveSign() {
    std::uint64_t sign = 1469598103934665603ull;

    for (int s = 0; s < kSeats; s++) {
        const Seat &seat = g.seats[s];

        if (!seat.present || !PlayedHere(s)) {
            continue;
        }
        const std::string text = CardText(s) + (seat.typing ? "_" : "");
        const int         parts[] = {s, StickByte(seat.drive_x) / 16, StickByte(seat.drive_y) / 16, seat.drive_attack ? 1 : 0};

        for (int part : parts) {
            sign = (sign ^ (std::uint64_t) (part + 1000)) * 1099511628211ull;
        }
        for (char c : text) {
            sign = (sign ^ (std::uint8_t) c) * 1099511628211ull;
        }
    }
    return sign;
}

// Another copy's seat, as its message carried it: its model's stick and swing, its card's text (logged as it changes).
void TakeLive(int s, std::int8_t x, std::int8_t y, std::uint8_t attack, std::uint8_t typing, const char shown[16]) {
    Seat             &seat = g.seats[s];
    const std::string text = NameOf(shown);

    seat.drive_x = x / 127.0f;
    seat.drive_y = y / 127.0f;
    seat.drive_attack = attack != 0;
    if (text != seat.shown || (typing != 0) != seat.shown_typing) {
        seat.shown = text;
        seat.shown_typing = typing != 0;
        if (!text.empty() || seat.shown_typing) {
            std::fprintf(stderr, "lobby: seat %d's card shows %s%s%s (its copy's)\n", s + 1, seat.shown_typing ? "Name: " : "< ", text.c_str(),
                         seat.shown_typing ? "_" : " >");
        }
    }
    if ((x != 0 || y != 0 || attack != 0) && !g.live_said[s]) {
        g.live_said[s] = true;
        std::fprintf(stderr, "lobby: seat %d's model driven by its copy (stick %d %d, swing %d)\n", s + 1, x, y, attack);
    }
}

// Each frame: the locked models of the seats played on other copies, driven as those copies sent them.
void DriveOthers() {
#if DC_LOBBY_MODELS
    if (Mutated("live_local")) {
        return;
    }
    for (int s = 0; s < kSeats; s++) {
        const Seat &seat = g.seats[s];

        if (seat.present && seat.pick >= 0 && !PlayedHere(s)) {
            lobbymodels::Drive(seat.pick, seat.drive_x, seat.drive_y, seat.drive_attack);
        }
    }
#endif
}

void Lock(int s) {
    Seat &seat = g.seats[s];

    if (seat.naming) {
        return;
    }
    if (!Free(seat.hover, s)) {
        SoundRefuse();
        const int by = LockedBy(seat.hover);
        std::fprintf(stderr, "lobby: seat %d refused %s (%s)\n", s + 1, seat.hover >= 0 ? kMembers[seat.hover] : "?",
                     by >= 0 ? ("taken by seat " + std::to_string(by + 1)).c_str() : "not yet in the story");
        // (refused, the hand stays: Jep's playtest, 2026-11-03, the slot already says why. DC_LOBBY_MUTATE=refuse_moves (twin):
        // it moves on to the next free face, as before)
        if (Mutated("refuse_moves")) {
            seat.hover = NextFree(s, seat.hover, 1);
        }
        return;
    }
    SoundPick();
    if (g.guest) {
        // A guest asks; the host's table says whether it got it (one owner: two locks on one face cannot both win).
        g.want = seat.hover;
        std::fprintf(stderr, "lobby: seat %d asks to lock %s\n", s + 1, kMembers[g.want]);
        Send(kRequest);
        return;
    }
    Armed(s) = false; // (the Cross that locked is not also a swing: Jep's playtest)
    seat.pick = seat.hover;
    std::fprintf(stderr, "lobby: seat %d locked %s\n", s + 1, kMembers[seat.pick]);
#if DC_LOBBY_MODELS
    lobbymodels::SetLocked(seat.pick, true);
#endif
    Note(!EveryoneLocked() ? "" : Mutated("status_old") ? "Everyone is locked in: Start when ready" : "All locked in: press Start");
}

void Unlock(int s) {
    Seat &seat = g.seats[s];

    SoundMove();
    std::fprintf(stderr, "lobby: seat %d unlocked %s\n", s + 1, kMembers[seat.pick]);
#if DC_LOBBY_MODELS
    lobbymodels::SetLocked(seat.pick, false);
#endif
    seat.hover = seat.pick;
    seat.pick = -1;
    if (g.guest) {
        g.want = -1;
        Send(kRequest);
    }
}

void Leave(int s) {
    std::fprintf(stderr, "lobby: seat %d left\n", s + 1);
    if (g.guest && s == g.me) {
        // A guest leaves: its Bye (three, in case one is lost), then its join is given up, back to JOIN's level.
        for (int i = 0; i < 3; i++) {
            Send(kBye);
        }
        NetplayLobbyLeaveJoin(nullptr);
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
        // coop-pt4joinflow (Jep's playtest 4, report 4: "if P3 joins and hits multiscreen, they can't leave afterwards"): a copy this PC
        // started for a seat (its pane or its window, handed its controller) joins by its start's join-at-once, which a join given up
        // starts again: its Leave was a new Hello, the seat taken again at once (his log 12-02 02:20: "seat 3 said bye / left / a guest
        // takes seat 3" three times). It has no title of its own to go back to: it closes, as its player's Quit closes it (a pane leaves
        // its window). Players 2-6 alike. DC_LOBBY_MUTATE=handed_leave_rejoins (twin): back to its title, joining again, as before.
        static const bool handed = std::getenv("DC_NETPLAY_LOCAL_PAD") != nullptr || std::getenv("DC_NETPLAY_PLAYER_ID") != nullptr;
        if (handed && !Mutated("handed_leave_rejoins")) {
            std::fprintf(stderr, "lobby: seat %d's copy was started for its seat: it closes (%s)\n", s + 1, SplitView() ? "its pane leaves" : "its window");
            if (SplitView()) {
                SplitViewQuits();
            } else {
                SDL_Event quit{};
                quit.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit);
            }
        }
        return;
    }
    if (s == 0) {
        // The host's Leave closes the lobby (plan 4.1): back to MULTIPLAYER > HOST's Start / Continue.
        std::fprintf(stderr, "lobby: closed by the host\n");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
        return;
    }
    Note(SeatName(s) + " left");
    g.seats[s] = Seat{};
    g_remote[s] = Remote{};
}

// One local seat's pad this frame (OwnPad: the host's own seat, or a guest copy's).
void StepSeat(int s, const Pad &pad) {
    Seat &seat = g.seats[s];

    if (seat.pick < 0) {
        seat.drive_x = seat.drive_y = 0.0f; // (its model stands, for the other copies too)
        seat.drive_attack = false;
    }

    if (seat.naming && !seat.leaving) {
        // The profile ask first (plan 4.10); Circle there still asks Leave? (not while typing a name).
        if (pad.Down(PAD_CIRCLE) && !seat.typing) {
            SoundMove();
            seat.leaving = true;
            seat.leave_yes = false;
            return;
        }
        StepNaming(s, pad);
        return;
    }
    if (seat.leaving) {
        // "Leave?  Yes / No", No first; Left/Right choose, Cross answers, Circle is No (plan 4.4).
        if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT)) {
            SoundMove();
            seat.leave_yes = !seat.leave_yes;
        } else if (pad.Down(PAD_CROSS)) {
            seat.leaving = false;
            std::fprintf(stderr, "lobby: seat %d leave? %s\n", s + 1, seat.leave_yes ? "yes" : "no");
            if (seat.leave_yes) {
                SoundPick();
                Leave(s);
            } else {
                SoundMove();
            }
        } else if (pad.Down(PAD_CIRCLE)) {
            SoundMove();
            seat.leaving = false;
            std::fprintf(stderr, "lobby: seat %d leave? no (circle)\n", s + 1);
        }
        return;
    }

    if (seat.pick >= 0) {
        // Locked: Circle unlocks; the stick and Cross run the model (plan 4.9), nothing else.
        if (pad.Down(PAD_CIRCLE)) {
            Unlock(s);
            return;
        }
#if DC_LOBBY_MODELS
        // The stick (this copy's own controller), else the d-pad. Cross swings only once the Cross that locked was let go.
        // (another local player's seat: its own controller's stick)
        const InputPadState own = g.guest ? g.guest_pad : InputGetPad(s != 0 && seat.local ? seat.pad : g.host_pad);
        float               x = std::abs((int) own.left_x - 128) > 24 ? ((int) own.left_x - 128) / 127.0f : 0.0f;
        float               y = std::abs((int) own.left_y - 128) > 24 ? ((int) own.left_y - 128) / 127.0f : 0.0f;

        if (x == 0.0f && y == 0.0f) {
            x = pad.On(PAD_LEFT) ? -1.0f : pad.On(PAD_RIGHT) ? 1.0f : 0.0f;
            y = pad.On(PAD_UP) ? -1.0f : pad.On(PAD_DOWN) ? 1.0f : 0.0f;
        }
        if (!pad.On(PAD_CROSS)) {
            Armed(s) = true;
        }
        seat.drive_x = std::clamp(x, -1.0f, 1.0f);
        seat.drive_y = std::clamp(y, -1.0f, 1.0f);
        seat.drive_attack = Armed(s) && pad.On(PAD_CROSS);
        lobbymodels::Drive(seat.pick, seat.drive_x, seat.drive_y, seat.drive_attack);
#endif
        return;
    }

    if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT)) {
        const int step = pad.Down(PAD_LEFT) ? -1 : 1;
        const int was = seat.hover;

        seat.hover = NextShown(s, seat.hover, step);
        if (seat.hover != was) {
            SoundMove();
            std::fprintf(stderr, "lobby: seat %d on %s\n", s + 1, kMembers[seat.hover]);
            if (g.guest) {
                Send(kRequest);
            }
        }
    } else if (pad.Down(PAD_CROSS)) {
        Lock(s);
    } else if (pad.Down(PAD_SQUARE) && !g.code_open) {
        // The profile again (Jep: after picking one, there was no way back to it).
        SoundPick();
        seat.naming = true;
        seat.typing = false;
        seat.profile = 0;
        g.renaming = g.guest;
        std::fprintf(stderr, "lobby: seat %d changes its profile\n", s + 1);
    } else if (pad.Down(PAD_CIRCLE)) {
        SoundMove();
        seat.leaving = true;
        seat.leave_yes = false;
        std::fprintf(stderr, "lobby: seat %d asked leave?\n", s + 1);
    }
}

// ---- the messages ----

void CopyName(char out[16], const std::string &name) {
    std::memset(out, 0, 16);
    std::memcpy(out, name.data(), std::min<std::size_t>(name.size(), 15));
}

std::string NameOf(const char in[16]) {
    return std::string(in, strnlen(in, 16));
}

Wire Make(Kind kind) {
    Wire wire{};

    wire.magic = kLobbyMagic;
    wire.player = kind == kTable ? 1 : 2;
    wire.version = kLobbyVersion;
    wire.kind = kind;
    wire.seq = ++g.seq;
    wire.identity = Identity();
    wire.door = NetplayHelloDoorKey();
    wire.pc = Mutated("seat_pc_unsent") ? 0 : ThisPcId(); // (DC_LOBBY_MUTATE=seat_pc_unsent, a twin: its PC not said)
    wire.split_view = SplitView() ? 1 : 0;
    return wire;
}

// The host's table, as this guest (seat for) sees it.
Wire TableFor(int seat) {
    Wire wire = Make(kTable);

    wire.your_seat = seat >= 0 ? (std::uint8_t) seat : kNone;
    wire.party = (std::uint8_t) g.party;
    wire.phase = g.playing ? kTablePlaying : g.phase == Phase::FadeOut ? (g.leaving == Result::Start ? kTableStarted : kTableClosed) : kTableOpen;
    if (seat >= 0) {
        wire.refused = g_remote[seat].refused >= 0 ? (std::uint8_t) g_remote[seat].refused : kNone;
        wire.refuse_seq = (std::uint16_t) g_remote[seat].refuse_seq;
        wire.echo = g_remote[seat].echo;
    }
    for (int s = 0; s < kSeats; s++) {
        const Seat &from = g.seats[s];
        WireSeat   &to = wire.seats[s];

        to.present = from.present ? 1 : 0;
        to.pick = from.pick >= 0 ? (std::uint8_t) from.pick : kNone;
        to.hover = from.hover >= 0 ? (std::uint8_t) from.hover : kNone;
        to.leaving = from.leaving ? 1 : 0;
        to.identity = from.identity;
        CopyName(to.name, SeatName(s));
        to.naming = from.naming ? 1 : 0;
        to.active = from.active ? 1 : 0;
        to.pc = SeatPc(s);
        to.split = SeatSplit(s) ? 1 : 0;
        if (!Mutated("live_local")) {
            const bool here = PlayedHere(s);

            to.drive_x = StickByte(from.drive_x);
            to.drive_y = StickByte(from.drive_y);
            to.attack = from.drive_attack ? 1 : 0;
            to.typing = here ? (from.typing ? 1 : 0) : (from.shown_typing ? 1 : 0);
            CopyName(to.shown, here ? CardText(s) : from.shown);
        }
    }
    if (seat >= 0) {
        const std::vector<std::string> names = FreeProfiles(seat);

        for (std::size_t i = 0; i < names.size() && i < 8; i++) {
            CopyName(wire.profiles[i], names[i]);
        }
        wire.name_refused = g_remote[seat].name_refused ? 1 : 0;
    }
    return wire;
}

void Send(Kind kind) {
    Wire wire = Make(kind);

    if (kind == kHello) {
        // A multi-screen copy started for a seat (DC_LOBBY_SEAT) asks for that seat.
        static const int seat = TestEnvInt("DC_LOBBY_SEAT", -1);

        wire.your_seat = seat >= 0 && seat < kSeats ? (std::uint8_t) seat : kNone;
    }
    if (kind != kTable) {
        const Seat &mine = g.seats[g.me];

        wire.hover = mine.hover >= 0 ? (std::uint8_t) mine.hover : kNone;
        wire.want = g.want >= 0 ? (std::uint8_t) g.want : kNone;
        wire.leaving = mine.leaving ? 1 : 0;
        wire.named = g.asked_name.empty() ? 0 : 1;
        wire.active = mine.active ? 1 : 0;
        CopyName(wire.name, g.asked_name);
        if (!Mutated("live_local")) {
            wire.drive_x = StickByte(mine.drive_x);
            wire.drive_y = StickByte(mine.drive_y);
            wire.attack = mine.drive_attack ? 1 : 0;
            wire.typing = mine.typing ? 1 : 0;
            CopyName(wire.shown, CardText(g.me));
        }
        g.sent_at[wire.seq & 15] = std::chrono::steady_clock::now();
    }
    NetSocketSend(&wire, sizeof wire);
}

// The host's table to the guest at the socket's peer (the link is two copies: one guest, whose address the socket kept).
// Seats past kLinkPlayers need the N-player link's per-guest addresses.
void SendTable(int seat) {
    const Wire wire = TableFor(seat);

    if (seat >= 0 && SeatPeer(seat) != 0) {
        NetSocketSendTo(SeatPeer(seat), &wire, sizeof wire);
    } else {
        NetSocketSend(&wire, sizeof wire);
    }
}

// coop-sixseats (Y1): the seat a joiner of the host's running game takes: its own (by identity, after a drop too), else the first free one the
// link takes, the seats kept for a dropped player last; -1: none now (coop-seattwo: seat 2 was the answer then, whoever held it: player 2
// apart lost it to any new friend). DC_LOBBY_MUTATE=held_seat_given (twin): as before. join_seat_two (twin): seat 2 always.
int JoinSeat(const Wire &wire) {
    const bool given = Mutated("held_seat_given");

    if (Mutated("join_seat_two")) {
        return 1;
    }
    for (int s = 1; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].identity == wire.identity) {
            return s;
        }
    }
    // (a window of this PC started for its seat: its Hello carries the seat; a dropped player back while its seat is free)
    if (wire.your_seat < kSeats && g.seats[wire.your_seat].present && g.seats[wire.your_seat].awaiting_copy && !given) {
        return wire.your_seat;
    }
    for (int s = 1; s < kSeats && !given; s++) {
        if (!g.seats[s].present && g_gone_seats[s].present && g_gone_seats[s].identity == wire.identity) {
            return s;
        }
    }
    for (const bool kept : {false, true}) {
        for (int s = 1; s < LinkSeats(); s++) {
            // (coop-six wave 4, 4f item 6: in play, nor a seat whose player the host's game already plays: a game not started from the lobby
            // has no seat table for its players)
            // (coop-p3join: the seats the link can take now, NetplayLinkTakesJoiner, the one rule: unlinked, seat 2 alone; twin as before)
            const bool takes = Mutated("play_seats_two") ? true
                             : Mutated("unlinked_seats_past_two") ? !(NetplayLinkUp() && NetplayPlayerTaken(coop::PlayerFromWire(s + 1))) : NetplayLinkTakesJoiner(coop::PlayerFromWire(s + 1));
            if (!g.seats[s].present && (given || g_gone_seats[s].present == kept) && (takes || (!given && NetplayLoneTakesSeat(s)))) {
                return s;
            }
        }
    }
    return given ? 1 : -1;
}

int SeatOf(std::uint64_t identity) {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && !g.seats[s].local && g.seats[s].identity == identity) {
            return s;
        }
    }
    return -1;
}

// The host: a guest's message.
void HostReceive(const Wire &wire) {
    int s = SeatOf(wire.identity);

    // coop-playseatfree: a player the link called gone, back while its freed seat is still nobody's: its seat as it was (no card).
    if (s < 0 && g.playing && wire.identity != 0 && !Mutated("gone_seat_kept")) {
        for (int k = 1; k < kSeats; k++) {
            if (!g.seats[k].present && g_gone_seats[k].present && g_gone_seats[k].identity == wire.identity) {
                g.seats[k] = g_gone_seats[k];
                g_gone_seats[k] = Seat{};
                g_remote[k] = Remote{};
                s = k;
                std::fprintf(stderr, "lobby: seat %d's player is back (its seat was freed when it went): its seat as it was (%s)\n", k + 1, SeatName(k).c_str());
                break;
            }
        }
    }

    NetSocketKeepSender();
    // (the reply goes to whoever spoke: a known seat's peer now, a new guest's once its seat is chosen below)
    if (s >= 0 || Mutated("seats_one_peer")) {
        AimSeat(std::max(s, 1));
    } else if (!g.seats[1].present || g.seats[1].local) {
        NetSocketAnswerHello();
    }

    if (wire.kind == kBye) {
        if (s >= 0) {
            std::fprintf(stderr, "lobby: seat %d said bye\n", s + 1);
            Leave(s);
        }
        return;
    }
    // A multi-screen copy started for a seat asks for it (its Hello carries the seat).
    if (s < 0 && g.playing && wire.your_seat < kSeats && g.seats[wire.your_seat].present && g.seats[wire.your_seat].awaiting_copy) {
        // coop-joinlobby: the handed window of a seat locked in the lobby, joining the host's game: its seat as it was locked
        // (its card is done: the table says so and its copy goes on at once).
        s = wire.your_seat;
        g.seats[s].identity = wire.identity;
        g.seats[s].awaiting_copy = false;
        g.seats[s].local = false;
        g_remote[s] = Remote{};
        std::fprintf(stderr, "lobby: the host's game: seat %d's own window joins as locked (%s, %s)\n", s + 1, SeatName(s).c_str(),
                     g.seats[s].pick >= 0 ? kMembers[g.seats[s].pick] : "nobody");
    }
    // coop-joinlobby round 3: the lobby's handed window (its Multi seat on this PC, handed its controller at the start) says
    // Hello with that seat's identity and no seat number: its seat as it was locked, no card (its card was done in the
    // lobby). Before, local seats were never matched here, so the host's game gave it a new card that only her title
    // presses locked. DC_LOBBY_MUTATE=handed_card (l-lobby-handed~card): not matched, a card as before.
    if (s < 0 && g.playing && wire.kind == kHello && !Mutated("handed_card")) {
        for (int h = 1; h < kSeats; h++) {
            Seat &handed = g.seats[h];

            // coop-splitscreen (the developer's playtest 2: her pane showed the card, her seat empty, until she pressed Start again): a
            // Split screen seat's copy is handed too (its pane, not a window): any seat that chose its screen, not Multi alone.
            // DC_LOBBY_MUTATE=split_seat_card (the twin): Multi seats only, as before.
            const bool handed_kind = Mutated("split_seat_card") ? handed.screen_multi : !handed.screen_ask;
            if (handed.present && handed.local && handed_kind && handed.pad >= 0 && handed.identity == wire.identity) {
                s = h;
                handed.local = false;
                g_remote[s] = Remote{};
                // Test hook (DC_LOBBY_TEST_HANDED_CARD=1, l-lobby-handed-card): its member taken as if player 1 had swapped to
                // it before the window's join (PlayingReceive's "player 1's now"): its card opens, its profile kept, and the
                // window's presses go to the card only (its title stays locked until its link).
                if (TestEnvIs("DC_LOBBY_TEST_HANDED_CARD", "1") && handed.pick >= 0) {
                    std::fprintf(stderr, "lobby: test: seat %d's member %s taken as if by player 1: its card\n", s + 1, kMembers[handed.pick]);
                    handed.pick = -1;
                }
                std::fprintf(stderr, "lobby: the host's game: seat %d's handed window joins as locked (%s, %s)\n", s + 1, SeatName(s).c_str(),
                             handed.pick >= 0 ? kMembers[handed.pick] : "its card: its member is taken");
                break;
            }
        }
    }
    if (s < 0 && wire.kind == kHello && wire.your_seat < kSeats && g.seats[wire.your_seat].awaiting_copy) {
        s = wire.your_seat;
        const int pad = g.seats[s].pad;

        g_remote[s] = Remote{};
        TakeSeat(s, false, wire.identity);
        std::fprintf(stderr, "lobby: seat %d's own window joined (controller %d)\n", s + 1, pad + 1);
    }
    if (s < 0) {
        if (wire.kind != kHello && wire.kind != kRequest) {
            return;
        }
        // A new guest: the first open seat within the link's capacity, else "full".
        for (int free = 0; free < LinkSeats(); free++) {
            if (!g.seats[free].present) {
                s = free;
                break;
            }
        }
        // DC_LOBBY_TEST_AUTOSTART=1: the host starts alone, so a joiner comes in after the start as a late joiner.
        if (TestEnvIs("DC_LOBBY_TEST_AUTOSTART", "1")) {
            s = -1;
        }
        if (g.playing) {
            s = JoinSeat(wire); // (coop-joinlobby: the host's game takes a joiner in its seat)
        }
        if (s < 0 || (g.phase != Phase::Run && !g.playing)) {
            std::fprintf(stderr, "lobby: a guest asked for a seat: %s\n", s < 0 ? "full" : "not open");
            SendTable(-1);
            return;
        }
        g_remote[s] = Remote{};
        AimSeat(s);
        if (s >= 2) {
            std::fprintf(stderr, "lobby: a guest takes seat %d (its own peer %d)\n", s + 1, SeatPeer(s));
        }
        TakeSeat(s, false, wire.identity);
        Note(SeatName(s) + " joined");
        if (!g.playing) {
            SoundPick();
        } else {
            std::fprintf(stderr, "lobby: the host's game: a joiner's card for seat %d (%s)\n", s + 1, g.seats[s].naming ? "asking its profile" : SeatName(s).c_str());
        }
    }
    Seat   &seat = g.seats[s];
    Remote &remote = g_remote[s];

    seat.pc = wire.pc; // (coop-seatkind: as its own copy says)
    seat.split = wire.split_view != 0;
    remote.heard = std::chrono::steady_clock::now();
    remote.echo = wire.seq;
    if (wire.kind == kRequest) {
        TakeLive(s, wire.drive_x, wire.drive_y, wire.attack, wire.typing, wire.shown);
    }
    if (wire.kind == kRequest && wire.named && (seat.naming || NameOf(wire.name) != seat.name)) {
        const std::string asked = NameOf(wire.name);

        remote.name_refused = !Name(s, asked);
        if (!remote.name_refused) {
            Note(asked + " joined");
            const Profile *profile = ProfileNamed(asked);

            if (profile != nullptr && profile->last >= 0 && Free(profile->last, s)) {
                seat.hover = profile->last;
            }
        }
    }
    if (wire.kind == kRequest && !seat.naming) {
        // (any member: its slot may show one taken or not yet in the story; its lock asks Free)
        seat.hover = wire.hover < kSeats ? wire.hover : seat.hover;
        seat.leaving = wire.leaving != 0;
        if (wire.active != 0 && !seat.active) {
            seat.active = true;
            std::fprintf(stderr, "lobby: seat %d pressed Start: lit\n", s + 1);
        }

        const int want = wire.want != kNone ? wire.want : -1;

        if (want != seat.pick) {
            if (want < 0) {
                std::fprintf(stderr, "lobby: seat %d unlocked %s\n", s + 1, kMembers[seat.pick]);
#if DC_LOBBY_MODELS
                if (!g.playing) {
                    lobbymodels::SetLocked(seat.pick, false);
                }
#endif
                seat.pick = -1;
                remote.refused = -1;
            } else if (Free(want, s) || (g.playing && Mutated("join_refuse_off"))) { // (the twin: a member in use taken)
                seat.pick = want;
                remote.refused = -1;
                std::fprintf(stderr, "lobby: seat %d locked %s\n", s + 1, kMembers[want]);
#if DC_LOBBY_MODELS
                if (!g.playing) {
                    lobbymodels::SetLocked(want, true);
                }
#endif
            } else if (remote.refused != want) {
                remote.refused = want;
                remote.refuse_seq++;
                const int by = LockedBy(want);
                std::fprintf(stderr, "lobby: seat %d refused %s (%s)\n", s + 1, IsUsable(want) ? kMembers[want] : "?",
                             by >= 0 ? ("taken by seat " + std::to_string(by + 1)).c_str() : "joins later");
            }
        }
    }
    SendTable(s);
}

// coop-joinlobby (Jep, 2026-11-07): a first join into the host's game in progress gets its card on its own copy, its
// profile preselected (by its player id), and locks profile and member before it loads on. The host's game answers here,
// from the link's receive on its own frame, with nothing on its screen or in its play: the table (kTablePlaying) with
// its free profiles and members. Seat 1 is the host (its member the game's player now); the joiner's is JoinSeat's: another
// player's is never given up to it while they are in the session; one of the same identity (it was in this game) keeps its
// profile and member and needs no card, unless that member is the host's now (then its card, its profile preselected).
// coop-playlobby (Jep's 11-23 playtest: a split-screen pane's MULTIPLAYER opened a lobby of its own): a copy the host's game took from the
// lobby with no card (a pane on the host's PC, a joining PC's copy) kept none of the host's table, so its in-game lobby found no seat of its
// own, made one up as a game not started from the lobby (PlayingSeatHere: itself as seat 1) and drew no other seat: a solo lobby on the
// screen its device shares. Each table the host sends it (every quarter second) is now its view of the game's seats, its own seat this
// copy's. DC_LOBBY_MUTATE=pane_table_own (twin): kept none, as before.
void TableTakeInPlay(const Wire &wire) {
    if (Mutated("pane_table_own") || wire.your_seat >= kSeats || Active()) {
        return; // (and never under its open lobby's own handling)
    }
    if (!g.guest || g.me != wire.your_seat) {
        std::fprintf(stderr, "lobby: this copy keeps the host's game's seats (it plays seat %d)\n", wire.your_seat + 1);
    }
    g.guest = true;
    g.me = wire.your_seat;
    g.party = std::clamp<int>(wire.party, 1, kSeats);
    for (int s = 0; s < kSeats; s++) {
        Seat &seat = g.seats[s];

        seat.present = wire.seats[s].present != 0;
        seat.identity = wire.seats[s].identity;
        seat.name = NameOf(wire.seats[s].name);
        seat.pick = wire.seats[s].pick != kNone ? wire.seats[s].pick : -1;
        seat.naming = wire.seats[s].naming != 0;
        seat.active = seat.present;
        seat.local = s == g.me;
    }
}

int PlayingSeatMember(int s); // (below, by the in-game seats)

std::uint64_t g_told_wait = 0; // coop-seattwo: the joiner last told to wait for a seat (its log line, once)
COOP_LOCAL(g_told_wait, "this copy's lobby screen and its join picks (before the link: each copy's own)");

void PlayingReceive(const Wire &wire) {
    const auto now = std::chrono::steady_clock::now();

    if (!g.playing) {
        g.playing = true;
        std::fprintf(stderr, "lobby: the host's game answers a joiner's lobby (its own frame, nothing on its screen)\n");
    }
    Seat &host = g.seats[0];

    if (!host.present) {
        host = Seat{};
        host.present = true;
        host.local = true;
        host.active = true;
        host.identity = Identity();
        ReadProfiles();
        if (const Profile *profile = ProfileOf(Identity())) {
            host.name = profile->name;
        }
    }
    host.naming = false;
    if (UserStatus != nullptr) {
        host.pick = PlayingSeatMember(0);
    }
    if (UserStatus != nullptr) {
        g.party = std::clamp<int>(UserStatus->party_size, 1, kSeats);
    }
    // coop-sixseats (Y1): the joiner's seat (its own, else the first free the link takes), not seat 2 alone.
    // coop-seattwo: a seat is its player's while they are in this session, linked or playing apart (one who leaves or drops has its seat freed by
    // the link: SeatFreed). One whose player went silent and never reached the game (a copy that stopped on its way in) is nobody's.
    for (int s = 1; s < kSeats; s++) {
        Seat &held = g.seats[s];

        if (held.present && !held.local && !held.awaiting_copy && held.identity != wire.identity && now - g_remote[s].heard > kSilence &&
            !NetplayKnowsPlayerId(held.identity)) {
            std::fprintf(stderr, "lobby: the host's game: seat %d (%s, silent, never in the game) given up to a new joiner\n", s + 1, SeatName(s).c_str());
            held = Seat{};
            g_remote[s] = Remote{};
        }
    }
    const int js = JoinSeat(wire);

    // coop-seattwo: no seat now (player 2 plays apart: the others' open once player 1 is linked again): told so, its sender alone, and no
    // peer's address or seat is touched. It keeps asking, and is seated once there is one.
    if (js < 0) {
        const Wire table = TableFor(-1);

        if (g_told_wait != wire.identity) {
            g_told_wait = wire.identity;
            std::fprintf(stderr, "lobby: the host's game: no seat for a new joiner now: told to wait\n");
        }
        NetSocketSendBack(&table, sizeof table);
        return;
    }
    Seat &seat = g.seats[js];

    if (seat.present && seat.identity == wire.identity && seat.pick >= 0 && seat.pick == host.pick) {
        std::fprintf(stderr, "lobby: the host's game: seat 2's member %s is player 1's now: its card\n", kMembers[seat.pick]);
        seat.pick = -1;
    }
    HostReceive(wire);
    // Test hook (DC_LOBBY_TEST_AUTOSTART=1, the rows that host through the title and test what comes after the lobby): the
    // joiner's card is locked for it as it opens: no profile (as before the card), the first free member. Not with
    // DC_LOBBY_TEST_JOIN_CARD=1 (l-join rows: the joiner's own presses lock it).
    static const bool autolock = TestEnvIs("DC_LOBBY_TEST_AUTOSTART", "1") && !TestEnvIs("DC_LOBBY_TEST_JOIN_CARD", "1");

    if (autolock && seat.present && seat.identity == wire.identity && (seat.naming || seat.pick < 0)) {
        seat.naming = false;
        for (int m = 0; m < Usable() && seat.pick < 0; m++) {
            seat.pick = Free(m, js) ? m : -1;
        }
        std::fprintf(stderr, "lobby: test autostart: the joiner's card locked for it (seat %d %s, %s)\n", js + 1, SeatName(js).c_str(),
                     seat.pick >= 0 ? kMembers[seat.pick] : "nobody free");
        SendTable(js);
    }
}

// A guest: the host's table.
void GuestReceive(const Wire &wire_in) {
    if (wire_in.kind != kTable) {
        return;
    }
    Wire wire = wire_in;

    // coop-sixseats test hook (DC_LOBBY_TEST_FOREIGN_TABLE=<seat>): this copy's first table names that seat, held by another copy's
    // identity, as a table the host sent this copy's address for a seat of this PC's panes did (wave 4's 3+3 loop, 2 runs in 10).
    if (static int foreign = TestEnvInt("DC_LOBBY_TEST_FOREIGN_TABLE", 0); foreign >= 1 && foreign <= kSeats) {
        wire.your_seat = (std::uint8_t) (foreign - 1);
        wire.seats[foreign - 1].identity = Identity() ^ 0x5EA75EA75EA75EA7ull;
        std::fprintf(stderr, "lobby: test: this table names seat %d, another copy's\n", foreign);
        foreign = 0;
    }
    const auto now = std::chrono::steady_clock::now();

    g_last_table = wire;
    g_have_last_table = true;
    if (!g.guest || !Active()) {
        if (wire.phase == kTableStarted) {
            g_join_go = true; // (a lobby already starting: the join goes on as before)
        }
        // coop-reds1109 (train 55's mp-natwait red: the joiner's card opened twice): once the host's game took this copy's seat
        // and its join went on (its card closed, its Hellos out), no later table opens a card. A table sent before the seat
        // was locked can come after it (the test's autostart locks the card on the host, the card's own first message unlocks
        // it there for a moment): it opened a second card over the link. DC_LOBBY_MUTATE=card_reopens (l-lobby-join-card~stale):
        // it does, as before.
        if (g_join_go && g_join_carded && !Mutated("card_reopens")) {
            return;
        }
        // coop-joinlobby: the host's game took this copy's seat as it is (its handed window, locked in the lobby): no card.
        if (wire.phase == kTablePlaying && wire.your_seat < kSeats && wire.seats[wire.your_seat].pick != kNone && wire.seats[wire.your_seat].naming == 0 &&
            wire.seats[wire.your_seat].identity == Identity()) {
            TableTakeInPlay(wire); // coop-playlobby: the game's seats, as its in-game lobby shows them
            // coop-splitcard (11-25, test_sixsplit's 3+3 with the joining PC's panes sized at once): its seat's player by every such table,
            // not only the first that finds its join not yet gone on. A pane that boots early hears the host's lobby while it is still
            // starting (kTableStarted, above: g_join_go), so the in-play table that names its seat came with its join already going on: it
            // stayed player 2 and never linked (players 5 and 6 never in the lockstep, every run). NetplayLobbyJoinAsPlayer is a no-op once
            // it is that player or linked. DC_LOBBY_MUTATE=seat_player_first_table (twin): only the first, as before.
            if (g_join_go && !Mutated("seat_player_first_table")) {
                NetplayLobbyJoinAsPlayer(coop::PlayerFromWire(wire.your_seat + 1));
            }
            if (!g_join_go) {
                g_join_go = true;
                NetplayLobbyJoinAsPlayer(coop::PlayerFromWire(wire.your_seat + 1)); // (coop-sixseats: its seat's player)
                g_taken_seat_name = NameOf(wire.seats[wire.your_seat].name); // coop-playnames: this copy's own name (OwnName)
                std::fprintf(stderr, "lobby: the host's game takes seat %d as %s (%s), no card: the join goes on\n", wire.your_seat + 1,
                             wire.seats[wire.your_seat].pick < kSeats ? kMembers[wire.seats[wire.your_seat].pick] : "?", NameOf(wire.seats[wire.your_seat].name).c_str());
            }
            return;
        }
        if (wire.phase != kTableOpen && wire.phase != kTablePlaying) {
            return; // (a lobby already starting or closed: the join goes on as today)
        }
        // coop-sixseats (wave 4's 3+3 loop, 2 runs in 10: the joining PC's main copy joined as player 5, its pane's seat, and the host never
        // linked player 2): the main copy asks the host for its panes' seats from its own address, so the host sent seat 5's table there
        // too. A table whose seat another copy's identity holds is not this copy's: it is left for that copy (its pane), said once.
        // DC_LOBBY_MUTATE=foreign_seat_taken (twin): taken, as before.
        if (wire.your_seat < kSeats && wire.seats[wire.your_seat].identity != 0 && wire.seats[wire.your_seat].identity != Identity() &&
            !Mutated("foreign_seat_taken")) {
            COOP_LOCAL_FN(log) static int said = -1;

            if (said != wire.your_seat) {
                said = wire.your_seat;
                std::fprintf(stderr, "lobby: a table for seat %d, another copy's (not this copy's identity): left for it\n", wire.your_seat + 1);
            }
            return;
        }
        // The first table opens this copy's lobby over its title (its join was picked: NetplayLobbyJoining).
        if (wire.your_seat == kNone || wire.your_seat >= kSeats) {
            COOP_LOCAL_FN(log) static bool said = false;

            if (!said) {
                said = true;
                std::fprintf(stderr, "lobby: the host's lobby has no seat for this copy\n");
            }
            if (wire.phase == kTablePlaying) {
                NetplayJoinWaits(); // (coop-seattwo: said on its title)
            }
            return;
        }
        // coop-titleopen51 (Jep, 2026-11-04; train 51: a guest joined while its boot movie still ran, its lobby opened
        // there, and the title's load after the movie crashed: at InitProcI on a frame the lobby's reads had overwritten, or
        // in LoadTextures on a read the title's load had emptied): the lobby opens on the title only; the host's table comes
        // again every quarter second. DC_LOBBY_MUTATE=open_before_title (l-lobby-guest-pad~boot): opened at once, as before;
        // it says so and first gives the test's stop file 3 s (the twin stops on that line, before the crash it leads to).
        if (mode != GAME_MODE_TITLE && Mutated("open_before_title")) {
            std::fprintf(stderr, "lobby: the host's table opens this copy's lobby off its title (mode %d)\n", mode);
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);

            while (std::chrono::steady_clock::now() < until) {
                if (NetplayQaStopSeen()) {
                    return;
                }
                SDL_Delay(50);
            }
        }
        if (mode != GAME_MODE_TITLE && !Mutated("open_before_title")) {
            COOP_LOCAL_FN(log) static bool waited = false;

            if (!waited) {
                waited = true;
                std::fprintf(stderr, "lobby: the host's table waits for this copy's title (mode %d)\n", mode);
            }
            return;
        }
        g = State{};
        g.guest = true;
        g.me = wire.your_seat;
        NetplayLobbyJoinAsPlayer(coop::PlayerFromWire(g.me + 1)); // (coop-sixseats: seat 3 joins as player 3)
        g.phase = Phase::FadeIn;
        g.opened = now;
        CFade.value = 0;
        u_long128 *data = MenuCalcBufAlignment((u_long128 *) read_buffer);
        StartReadBG();
        g.tex_loading = LoadFileBGMenuData(const_cast<char *>("option.pac"), data) > 0;
        g.party = std::clamp<int>(wire.party, 1, kSeats);
        g.guest_last = NetplayLobbyOwnPad().buttons; // (the press that picked Join is not a Start)
        std::fprintf(stderr, "lobby: joined the host's %s as seat %d%s\n", wire.phase == kTablePlaying ? "game (its card)" : "lobby", g.me + 1,
                     mode == GAME_MODE_TITLE ? "" : " (not on its title)");
        // A window this PC's host started for a controller that pressed Start already: lit at once (Jep's playtest).
        if (TestEnvInt("DC_LOBBY_SEAT", -1) >= 0) {
            g.seats[g.me].active = true;
            std::fprintf(stderr, "lobby: seat %d pressed Start: lit (its window was started by that Start)\n", g.me + 1);
        }
        OpenModels();
    }
    // coop-sixseats: a table for one of this PC's local seats (the host sends each seat's to its own peer: here too) names its seat; the
    // rest of the table is the same table.
    if (wire.your_seat < kSeats && wire.your_seat != g.me && GuestLocalsOn()) {
        for (auto &l : g.locals) {
            if (l.pad >= 0 && l.seat < 0 && wire.seats[wire.your_seat].identity == l.identity) {
                l.seat = wire.your_seat;
                std::fprintf(stderr, "lobby: the host gives controller %d on this joining PC seat %d: split screen or multiwindow?\n", l.pad + 1, l.seat + 1);
            }
        }
        if (GuestLocalOfSeat(wire.your_seat) >= 0) {
            for (int s = 0; s < kSeats; s++) {
                const int k = GuestLocalOfSeat(s);
                if (k >= 0) {
                    g.seats[s].present = wire.seats[s].present != 0;
                    g.seats[s].identity = wire.seats[s].identity;
                    g.seats[s].name = NameOf(wire.seats[s].name);
                    const int was_pick = g.seats[s].pick;
                    g.seats[s].pick = wire.seats[s].pick != kNone ? wire.seats[s].pick : -1;
                    if (static const bool said = TestEnv("DC_LOBBY_TEST_PAD_PRESS") != nullptr; said && g.seats[s].pick >= 0 && was_pick != g.seats[s].pick) {
                        std::fprintf(stderr, "lobby: seat %d locked %s (the host's table: another seat)\n", s + 1, kMembers[g.seats[s].pick]); // (coop-sixticks)
                    }
                    g.seats[s].naming = wire.seats[s].naming != 0;
                    g.seats[s].active = true;
                    g.seats[s].local = true;
                    g.seats[s].screen_ask = g.locals[k].screen_ask;
                    g.seats[s].screen_multi = g.locals[k].screen_multi;
                    g.seats[s].hover = g.locals[k].hover;
                    g.seats[s].pad = g.locals[k].pad;
                }
            }
            return;
        }
    }
    g.heard = now;
    if (wire.echo != 0 && wire.echo != g.echo_seen) {
        g.echo_seen = wire.echo;
        g.rtt_ms = (int) std::chrono::duration_cast<std::chrono::milliseconds>(now - g.sent_at[wire.echo & 15]).count();
    }
    g.party = std::clamp<int>(wire.party, 1, kSeats);

    // The table, but this copy's own hand and question stay its own (they answer at once on this screen).
    const Seat mine = g.seats[g.me];

    for (int s = 0; s < kSeats; s++) {
        const WireSeat &from = wire.seats[s];
        Seat           &to = g.seats[s];
        const int       was_pick = to.pick;

        to.present = from.present != 0;
        to.local = s == g.me || GuestLocalOfSeat(s) >= 0;
        if (const int k = GuestLocalOfSeat(s); k >= 0) {
            to.screen_ask = g.locals[k].screen_ask;
            to.screen_multi = g.locals[k].screen_multi;
            to.pad = g.locals[k].pad;
        }
        to.identity = from.identity;
        to.pc = from.pc;
        to.split = from.split != 0;
        to.name = NameOf(from.name);
        to.pick = from.pick != kNone ? from.pick : -1;
        to.hover = from.hover != kNone ? from.hover : -1;
        to.leaving = from.leaving != 0;
        to.naming = from.naming != 0;
        to.active = from.active != 0;
        // coop-sixticks (test only: a test's pad presses given): another seat's lock as this table brings it, a later seat's "@event" anchor
        // (a card on this PC opens its hand on the next free face once the seats before it have locked)
        if (static const bool said = TestEnv("DC_LOBBY_TEST_PAD_PRESS") != nullptr; said && s != g.me && to.pick >= 0 && was_pick != to.pick) {
            std::fprintf(stderr, "lobby: seat %d locked %s (the host's table: another seat)\n", s + 1, kMembers[to.pick]);
        }
#if DC_LOBBY_MODELS
        if (was_pick != to.pick) {
            if (was_pick >= 0) {
                lobbymodels::SetLocked(was_pick, false);
            }
            if (to.pick >= 0) {
                lobbymodels::SetLocked(to.pick, true);
            }
        }
#else
        (void) was_pick;
#endif
    }
    for (int s = 0; s < kSeats; s++) {
        if (s != g.me && g.seats[s].present) {
            TakeLive(s, wire.seats[s].drive_x, wire.seats[s].drive_y, wire.seats[s].attack, wire.seats[s].typing, wire.seats[s].shown);
        }
    }
    Seat &me = g.seats[g.me];

    me.hover = mine.hover >= 0 && !mine.naming ? mine.hover : me.hover;
    me.leaving = mine.leaving;
    me.leave_yes = mine.leave_yes;
    me.active = mine.active || me.active; // (its own Start answers at once on this screen)
    me.typing = mine.typing;
    me.entry = mine.entry;
    me.letter = mine.letter;
    me.profile = mine.profile;
    g.guest_profiles.clear();
    for (const auto &name : wire.profiles) {
        if (name[0] != '\0') {
            g.guest_profiles.push_back(NameOf(name));
        }
    }
    if (me.naming && !g.asked_name.empty() && wire.name_refused) {
        SoundRefuse();
        Note(g.asked_name + " is in use");
        std::fprintf(stderr, "lobby: profile %s refused by the host (in use)\n", g.asked_name.c_str());
        g.asked_name.clear();
    }
    if (!me.naming && mine.naming) {
        std::fprintf(stderr, "lobby: seat %d is %s (the host's table)\n", g.me + 1, me.name.c_str());
    }
    if (me.pick >= 0 && me.pick != mine.pick) {
        g.attack_armed = false; // (the Cross that asked is not also a swing)
        std::fprintf(stderr, "lobby: seat %d locked %s (the host's table)\n", g.me + 1, kMembers[me.pick]);
    }
    // Picking its profile again (Square): its card keeps asking until the host's table carries the new name.
    if (g.renaming) {
        if (!g.asked_name.empty() && me.name == g.asked_name) {
            g.renaming = false;
            g.asked_name.clear();
        } else {
            me.naming = true;
        }
    }
    // Refused: the face was taken first; the hand stays on it, darkened (Jep, 2026-11-03).
    if (wire.refuse_seq != g.refuse_seen) {
        g.refuse_seen = wire.refuse_seq;
        if (wire.refused != kNone && g.want == wire.refused) {
            SoundRefuse();
            std::fprintf(stderr, "lobby: seat %d refused %s (taken)\n", g.me + 1, kMembers[wire.refused]);
            Note(std::string(kMembers[wire.refused]) + " is taken");
            g.want = -1;
            me.hover = Mutated("refuse_moves") ? NextFree(g.me, wire.refused, 1) : wire.refused; // (the hand stays on it, refused)
        }
    }
    // coop-joinlobby: the host's game accepted this card (its profile named, its member locked): the card closes and the
    // join goes on (its link Hellos, JoinHoldsHello). The host's player saw nothing of it.
    if (wire.phase == kTablePlaying && !g.starting && me.pick >= 0 && !me.naming && !g.renaming) {
        g.starting = true;
        g_join_go = true;
        g_join_carded = true;
        std::fprintf(stderr, "lobby: the host's game took seat %d as %s (%s): the card closes, the join goes on\n", g.me + 1, kMembers[me.pick], me.name.c_str());
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
        return;
    }
    if (wire.phase == kTableStarted && !g.starting) {
        g.starting = true;
        g_join_go = true;
        std::fprintf(stderr, "lobby: the host started (seat %d plays %s)\n", g.me + 1, me.pick >= 0 ? kMembers[me.pick] : "?");
        HandOffGuestLocals(); // (coop-sixseats: this joining PC's other seats' copies)
        Note("The host is starting the game...");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
    } else if (wire.phase == kTableClosed && g.phase != Phase::FadeOut) {
        std::fprintf(stderr, "lobby: the host closed the lobby\n");
        NetplayLobbyLeaveJoin("The host closed the lobby");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
    }
}

// Each frame from the link's tick (NetTick): the host's table and timeouts; a guest's Hello or Request, and the host's
// silence.
void HostNet() {
    const auto now = std::chrono::steady_clock::now();
    bool       due = now >= g.send_due || g.phase == Phase::FadeOut;

    // (a card or a model of a seat played here changed: sent now, at most each 33 ms)
    if (const std::uint64_t live = LiveSign(); live != g.live_sent && now - g.live_at >= std::chrono::milliseconds(33) && !Mutated("live_local")) {
        g.live_sent = live;
        g.live_at = now;
        due = true;
    }
    if (due) {
        g.send_due = now + kSendEvery;
    }
    for (int s = 0; s < kSeats; s++) {
        if (!g.seats[s].present || (g.seats[s].local && !g.seats[s].awaiting_copy)) {
            continue;
        }
        if (now - g_remote[s].heard > (g.seats[s].awaiting_copy ? 3 * kSilence : kSilence) && g.phase == Phase::Run) {
            std::fprintf(stderr, "lobby: seat %d lost connection (%lld s silent)\n", s + 1, (long long) kSilence.count());
            Note(SeatName(s) + " lost connection");
            g.seats[s] = Seat{};
            g_remote[s] = Remote{};
            continue;
        }
        if (due && !g.seats[s].awaiting_copy) {
            SendTable(s);
        }
    }
}

void GuestNet() {
    const auto now = std::chrono::steady_clock::now();

    // DC_LOBBY_TEST_NAME=name[,name...] (a test's guest): its card's profile ask answered with that name; after a refusal the
    // next one (l-lobby-join-card-taken: the host's own profile first), the last again when none is left.
    if (static const char *test_name = TestEnv("DC_LOBBY_TEST_NAME"); test_name != nullptr && g.seats[g.me].naming && g.asked_name.empty()) {
        COOP_LOCAL_FN(test) static std::size_t asked = 0;
        const std::string  all = test_name;
        std::size_t        at = 0;

        for (std::size_t i = 0; i < asked && all.find(',', at) != std::string::npos; i++) {
            at = all.find(',', at) + 1;
        }
        const std::size_t end = all.find(',', at);

        g.asked_name = all.substr(at, end == std::string::npos ? std::string::npos : end - at);
        asked++;
        std::fprintf(stderr, "lobby: seat %d asks for profile %s (test)\n", g.me + 1, g.asked_name.c_str());
        g.send_due = now;
    }
    if (const std::uint64_t live = LiveSign(); live != g.live_sent && now - g.live_at >= std::chrono::milliseconds(33) && !Mutated("live_local")) {
        g.live_sent = live;
        g.live_at = now;
        g.send_due = now;
    }
    if (now >= g.send_due) {
        g.send_due = now + kSendEvery;
        Send(kRequest);
        for (int k = 0; k < kSeats && GuestLocalsOn(); k++) {
            if (g.locals[k].pad >= 0) {
                SendLocal(g.locals[k].seat < 0 ? kHello : kRequest, k);
            }
        }
    }
    if (g.phase == Phase::Run && now - g.heard > kSilence) {
        std::fprintf(stderr, "lobby: the host's connection was lost (%lld s silent)\n", (long long) kSilence.count());
        NetplayLobbyLeaveJoin("The host's connection was lost");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
    }
}

// coop-lobbystatus (Jep 11-21: "I was able to launch Steam from the lobby but it always reads steam dll not detected"): the host's
// Steam invites as they truly are, one word set for the header, the hints, the in-game row and the Select's note. Before, the in-game
// row read the lobby's own flags, which end at the start (Steam carried on into the game read "off"), and a Select with Steam
// unable to start (no steam_api64.dll: the helper retries for good) read "starting..." beside the header's "no Steam DLL".
// DC_LOBBY_MUTATE=status_old (the twin): the old words and flags.
enum class Invites { Off, Opening, Setup, OpenSteam, Waiting, On, Paused, Full };

bool PlayingShown();
bool PlayingGuestWaits();                  // (coop-six wave 4, 4f item 6: below, with the in-game seats)
void PlayingGuestReceive(const Wire &wire);

// DC_LOBBY_MUTATE=steam_linger (the twin of Jep's 11-21 rule): Steam as before: on from the Select until turned off, carried into the
// game at the start, opened again by the game when player 2 drops.
bool SteamLinger() {
    return Mutated("steam_linger") || Mutated("status_old");
}

// A seat a friend could take: one the link can carry (kLinkPlayers: two now; design-for-six), with nobody in it (a local split or
// multiwindow seat is somebody).
bool SeatFree() {
    for (int s = 1; s < LinkSeats(); s++) {
        if (!g.seats[s].present) {
            return true;
        }
    }
    return false;
}

// The host's lobby screen is up: the pre-game lobby (not fading out to the game), or the in-game MULTIPLAYER screen on player 1's copy.
bool SteamScreenOpen() {
    if (g.guest || g.local_only) {
        return false;
    }
    return (Active() && g.phase != Phase::FadeOut) || (PlayingActive() && !coop::LinkPlayer().joiner());
}

Invites SteamInvitesNow();

Invites SteamInvites() {
    if (!SteamLinger()) {
        return SteamInvitesNow();
    }
    const int  net = NetplaySteamInvites();
    const bool play = PlayingShown(); // (in play the game's NAT > Steam is the truth: the lobby's flags are the pre-game lobby's)
    const bool asked = play ? net != 0 : g.steam_asked || g.steam_waiting;

    if (!asked) {
        return Invites::Off;
    }
    if (net == 3) {
        return Invites::Paused;
    }
    if (NetSteamListening() || (play && net == 2)) {
        return Invites::On;
    }
    if (net == 2 || (!play && g.steam_asked)) {
        return Invites::Opening; // (Steam up, its lobby for friends not open yet)
    }
    const steamcheck::State &steam = steamcheck::Get();

    return !steam.lib ? Invites::Setup : !steam.running ? Invites::OpenSteam : Invites::Waiting;
}

// (Jep's rule) Steam runs only while wanted, a lobby screen is open and a seat is free: what it is doing then, else why not.
Invites SteamInvitesNow() {
    if (!g.steam_wanted) {
        return Invites::Off;
    }
    if (!SeatFree()) {
        return Invites::Full;
    }
    if (!g.steam_running) {
        return Invites::Off; // (the screen just closed, or the helper never came up: its note said so)
    }
    const int net = NetplaySteamInvites();
    if (net == 3) {
        return Invites::Paused;
    }
    if (NetSteamListening() || (PlayingShown() && net == 2)) {
        return Invites::On;
    }
    if (net == 2 || g.steam_asked) {
        return Invites::Opening;
    }
    const steamcheck::State &steam = steamcheck::Get();
    return !steam.lib ? Invites::Setup : !steam.running ? Invites::OpenSteam : Invites::Waiting;
}

// The in-game STEAM INVITES row's value.
const char *InvitesWord(Invites i) {
    switch (i) {
        case Invites::Off: return "off";
        case Invites::Opening: return "opening...";
        case Invites::Setup: return "needs setup";
        case Invites::OpenSteam: return "open Steam";
        case Invites::Waiting: return "waiting for Steam";
        case Invites::On: return "on";
        case Invites::Paused: return "paused (full)";
        case Invites::Full: return "off (game full)";
    }
    return "off";
}

// The header's Steam line: invites asked for, what they are; else what Steam needs (steamcheck::Line).
std::string SteamHeaderLine() {
    switch (SteamInvites()) {
        case Invites::On: return "Steam: on - friends can join from Steam";
        case Invites::Opening: return "Steam: opening for friends...";
        case Invites::Paused: return "Steam: paused - game full (reopens if a player leaves)";
        case Invites::Full: return "Steam: off - game full (opens when a seat is free)";
        case Invites::Setup: return "Steam: can't start - run Set up Steam.bat";
        case Invites::OpenSteam: return "Steam: waiting - open Steam";
        case Invites::Waiting: return "Steam: waiting for Steam to answer";
        case Invites::Off: break;
    }
    return steamcheck::Line();
}

// (each status row's words as drawn, once a change, with where they end against their room: "lobby: row <name>: '<words>' x..x2
// (room ..R)"; the address itself is never written: the IP row logs its kind)
int WordWidth(const std::string &text, float scale);

void RowSaid(const char *name, const std::string &text, int x, float scale, int room) {
    COOP_LOCAL_FN(log) static std::map<std::string, std::string> said;
    const int                                 x2 = x + WordWidth(text, scale);
    char                                      line[320];

    std::snprintf(line, sizeof line, "'%s' %d..%d (room ..%d%s)", text.c_str(), x, x2, room, x2 > room ? ", PAST IT" : "");
    if (said[name] != line) {
        said[name] = line;
        std::fprintf(stderr, "lobby: row %s: %s\n", name, line);
    }
}

// The host's Select (plan 4.3): Steam listens for friends' Join Game, or stops; never on a guest's copy.
void SteamGate();

void SteamSelect() {
    if (g.guest || g.local_only) {
        return;
    }
    if (!SteamLinger()) {
        SoundPick();
        g.steam_wanted = !g.steam_wanted;
        g.steam_failed = false;
        std::fprintf(stderr, "lobby: select: Steam invites %s\n", g.steam_wanted ? "wanted" : "not wanted");
        SteamGate();
        if (g.steam_wanted && !SeatFree()) {
            Note("Game full: Steam opens when a seat is free");
        }
        return;
    }
    // (asked, not yet open: Select again still turns it off; NetSteamListening is true only once Steam's lobby is open)
    const bool on = Mutated("status_old") ? !g.steam_asked && !g.steam_waiting : SteamInvites() == Invites::Off;

    SoundPick();
    std::fprintf(stderr, "lobby: select: Steam %s\n", on ? "listen" : "off");
    g.steam_asked = NetplayLobbySteam(on) && on;
    g.steam_waiting = on && !g.steam_asked && NetSteamListenWaits();
    if (!g.steam_asked && on) {
        // (Steam's own words start "Steam: "; the note shows one short line, the log the whole of it)
        std::string why = NetSteamStatus();

        if (why.rfind("Steam: ", 0) == 0) {
            why = why.substr(7);
        }
        if (Mutated("status_old")) {
            Note(why.find("helper") != std::string::npos ? "Steam helper missing" : "Steam is not available");
        } else if (!g.steam_waiting) {
            // (the helper never came up: nothing waits on it, so nothing is left asked for: NAT > Steam's hosting goes too)
            NetplayLobbySteam(false);
            Note(why.find("helper") != std::string::npos ? "Steam helper missing: reinstall the mod" : "Steam couldn't start");
        } else {
            const Invites now = SteamInvites();
            Note(now == Invites::Setup ? "Run Set up Steam.bat first" : now == Invites::OpenSteam ? "Open Steam: invites start then" : "Waiting for Steam...");
        }
        std::fprintf(stderr, "lobby: select: Steam not up: %s (invites %s)\n", why.c_str(), InvitesWord(SteamInvites()));
    }
}

// Jep 11-21: Steam's helper runs only while a lobby screen is open AND a seat is free AND invites are wanted, and stops as soon as one
// is no longer so (the friend's link made fills the seat: two players now). Each tick (NetTick) and on each Select. Logged
// "lobby: Steam invites start (...)" / "lobby: Steam invites stop (...)".
void SteamGate() {
    if (SteamLinger() || g.guest || g.local_only) {
        return;
    }
    const bool open = SteamScreenOpen();
    const bool free = SeatFree();
    const bool should = g.steam_wanted && open && free && !g.steam_failed;

    if (!open) {
        g.steam_failed = false; // (the next screen tries again)
    }
    if (should == g.steam_running) {
        return;
    }
    if (should) {
        std::fprintf(stderr, "lobby: Steam invites start (%s open, a seat free)\n", PlayingActive() ? "the MULTIPLAYER screen" : "the lobby");
        g.steam_asked = NetplayLobbySteam(true);
        g.steam_waiting = !g.steam_asked && NetSteamListenWaits();
        if (!g.steam_asked && !g.steam_waiting) {
            // (the helper never came up: nothing waits on it)
            const std::string why = NetSteamStatus();
            NetplaySteamInvitesStop("the Steam helper did not come up");
            g.steam_failed = true;
            Note(why.find("helper") != std::string::npos ? "Steam helper missing: reinstall the mod" : "Steam couldn't start");
            std::fprintf(stderr, "lobby: select: Steam not up: %s (invites off)\n", why.c_str());
            return;
        }
        g.steam_running = true;
        if (!g.steam_asked) {
            const std::string why = NetSteamStatus();
            const Invites     now = SteamInvites();
            Note(now == Invites::Setup ? "Run Set up Steam.bat first" : now == Invites::OpenSteam ? "Open Steam: invites start then" : "Waiting for Steam...");
            std::fprintf(stderr, "lobby: select: Steam not up: %s (invites %s)\n", why.c_str(), InvitesWord(now));
        }
        return;
    }
    const char *why = !g.steam_wanted ? "turned off" : !open ? "the lobby screen closed" : !free ? "every seat is taken" : "it did not come up";
    std::fprintf(stderr, "lobby: Steam invites stop (%s)\n", why);
    NetplaySteamInvitesStop(why);
    g.steam_running = false;
    g.steam_asked = false;
    g.steam_waiting = false;
}

// coop-consent (Jep, 2026-11-02): R1 shows or hides the host's outside IP in the header, kept for the next lobby
// (game.lobby_show_ip). DC_CONSENT_MUTATE=ip_forget (a twin): this lobby only, as if never kept.
void ToggleIp() {
    SoundPick();
    g.ip_shown = !g.ip_shown;
    std::fprintf(stderr, "lobby: R1: outside IP %s\n", g.ip_shown ? "shown" : "hidden");
    if (!TestEnvIs("DC_CONSENT_MUTATE", "ip_forget")) {
        dc::platform::Config config = dc::platform::ConfigGet();

        config.lobby_show_ip = g.ip_shown;
        ConfigChange(config);
    }
}

void TryStart() {
    if (!EveryoneLocked()) {
        SoundRefuse();
        for (int s = 0; s < kSeats; s++) {
            if (g.seats[s].present && g.seats[s].pick < 0) {
                std::fprintf(stderr, "lobby: start refused (seat %d not locked)\n", s + 1);
                Note("Waiting for " + SeatName(s) + " to lock in");
                break;
            }
        }
        return;
    }
    SoundPick();
    std::string picks;
    for (int s = 0; s < kSeats; s++) {
        // DC_LOBBY_MUTATE=start_unlocked lets an unlocked seat start: it plays the face it shows (its hover), never
        // member -1 (kMembers[-1] crashed l-lobby-host-alone's twin instead of letting it fail on its check).
        if (g.seats[s].present && g.seats[s].pick < 0) {
            g.seats[s].pick = g.seats[s].hover >= 0 ? g.seats[s].hover : 0;
            std::fprintf(stderr, "lobby: seat %d started unlocked: plays %s (mutation start_unlocked)\n", s + 1, kMembers[g.seats[s].pick]);
        }
        if (g.seats[s].present) {
            picks += " seat" + std::to_string(s + 1) + "=" + kMembers[g.seats[s].pick];
        }
    }
    std::fprintf(stderr, "lobby: start (%d players, picks%s)\n", Present(), picks.c_str());
    CoopLoadMark("lobby: start pressed"); // coop-splitcard (a test's load guard: from here to the first press taken)
    g.leaving = Result::Start;
    g.phase = Phase::FadeOut;
}

// The game's own menu parts, read one pack at a time in the background: option.pac's picture (the dark message window)
// into kBlock, as the Options screen loads it; then the Items menu's pack (dungeon/dunmenu4.pak's btlmenu.img: its stone
// boards, "status") into kBoardBlock, as the in-game menu loads it (Jep, 2026-10-31: the lobby looked unpolished on
// Chronicle's generic plates).
void LoadTextures() {
    if (!g.tex_loading) {
        return;
    }
    ReadBG();
    if (ReadBGSync() != 0) {
        return;
    }
    const bool        boards = g.tex_ready; // (the second pack)
    const int         block = boards ? kBoardBlock : kBlock;
    LOADTEXTURE_INFO2 textures[2] = {
        {nullptr, block, 0},
        {nullptr, block, 0},
    };
    BG_READ_INFO *file = GetReadBGFile(0);
    // coop-lobbytex51 (train 51: l-lobby-guest-pad's guest crashed here, file null): the background reader is shared, and
    // anything that starts its own read (StartReadBG) between the read and this take empties the slot; the guest's lobby
    // opens over its title, whose own map change does (and drops textures loaded before it, so the take stays where it
    // was, a frame after the read). The pack is read again and taken at once (twice at most), else the lobby goes on with
    // Chronicle's plates. (coop-titleopen51 found the cause, the guest's lobby opened in its boot movie; this stays as a guard.)
    if (file == nullptr || file->buffer == nullptr) {
        const char *pack = boards ? "dungeon/dunmenu4.pak" : "option.pac";

        if (++g.tex_rereads > 2) {
            std::fprintf(stderr, "lobby: the background read of %s was taken by another reader, not read again\n", pack);
            g.tex_loading = false;
            return;
        }
        std::fprintf(stderr, "lobby: the background read of %s was taken by another reader, read again (frame %d)\n", pack, g.frames);
        StartReadBG();
        g.tex_loading = LoadFileBGMenuData(const_cast<char *>(pack), MenuCalcBufAlignment((u_long128 *) read_buffer)) > 0;
        if (g.tex_loading) {
            LoadTextures();
        }
        return;
    }
    textures[0].name = (char *) GetPackFile((u_int *) file->buffer, const_cast<char *>(boards ? "btlmenu.img" : "option.img"), nullptr);
    TexManager.DeleteTextureBlock(block);
    TexManager.CleanUpTextureList();
    if (textures[0].name != nullptr) {
        TexManager.LoadTextureBlockEX(-1, textures);
    }
    if (!boards) {
        g.tex_ready = true;
        std::fprintf(stderr, "lobby: window parts loaded (frame %d)\n", g.frames);
        u_long128 *data = MenuCalcBufAlignment((u_long128 *) read_buffer);
        StartReadBG();
        g.tex_loading = LoadFileBGMenuData(const_cast<char *>("dungeon/dunmenu4.pak"), data) > 0;
        if (!g.tex_loading) {
            std::fprintf(stderr, "lobby: dunmenu4.pak not read: Chronicle's plates instead of the game's boards\n");
        }
        return;
    }
    g.tex_loading = false;
    g.board_tex = TexManager.GetTexture(const_cast<char *>("status"), kBoardBlock);
    std::fprintf(stderr, "lobby: the Items menu's boards %s (frame %d)\n", g.board_tex != nullptr ? "loaded" : "not found", g.frames);
}

// ---- the IP way's checks (plan 4.3) ----

// a.b.c.d's four numbers, false for anything else.
bool Quad(const char *text, int out[4]) {
    return text != nullptr && std::sscanf(text, "%d.%d.%d.%d", &out[0], &out[1], &out[2], &out[3]) == 4;
}

// Inside a home or carrier network: never an outside sender's address.
bool PrivateAddress(const char *text) {
    int q[4];

    if (!Quad(text, q)) {
        return true;
    }
    return q[0] == 10 || q[0] == 127 || (q[0] == 192 && q[1] == 168) || (q[0] == 172 && q[1] >= 16 && q[1] < 32) || (q[0] == 169 && q[1] == 254) ||
           (q[0] == 100 && q[1] >= 64 && q[1] < 128);
}

bool CarrierAddress(const char *text) {
    int q[4];

    return Quad(text, q) && q[0] == 100 && q[1] >= 64 && q[1] < 128;
}

double Seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g.opened).count();
}

// Port forward: open / closed / unknown, claimed only as far as what was seen bears it out (the nat-punch audit: a
// changed STUN port alone is not "closed", Consistent NAT changes it too).
// (DC_LOBBY_TEST_WAN=a.b.c.d:port: STUN's answer as if it came, for the port check and its lines: the harness has no STUN server)
const char *TestWan(int &port) {
    static const char *const fake = TestEnv("DC_LOBBY_TEST_WAN");
    COOP_LOCAL_FN(test) static std::string       address;
    if (fake == nullptr) {
        return nullptr;
    }
    const char *colon = std::strrchr(fake, ':');
    address = colon != nullptr ? std::string(fake, colon) : fake;
    port = colon != nullptr ? std::atoi(colon + 1) : 0;
    return address.c_str();
}

Check PortCheck() {
    const int   port = NetplayLobbyPort();
    int         wan_port = 0;
    const char *wan = TestWan(wan_port) != nullptr ? TestWan(wan_port) : NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp_outside = NetUpnpOutside(upnp_port);
    const int   upnp = NetUpnpState();
    long long   sent = 0, heard = 0;
    const char *last_from = "";
    char        buf[200];

    NetSocketUdpCounts(sent, heard, last_from);

    // coop-pt1108s (Jep's 11-08 playtest: proven by any datagram): only a datagram from an address this socket had not sent to
    // proves the way in (a reply to our own punch or Hello comes through the hole we opened). DC_LOBBY_TEST_PUBLIC_OK=1: the
    // loopback addresses of one PC count as outside (the row's two copies).
    long long   fresh = 0;
    const char *fresh_from = "";

    NetSocketUdpFresh(fresh, fresh_from);
    if (fresh > 0 && fresh_from != nullptr && fresh_from[0] != '\0' && (!PrivateAddress(fresh_from) || TestEnvIs("DC_LOBBY_TEST_PUBLIC_OK", "1"))) {
        return {"open", "Your port is open. Friends can join by your address", "open (proven)", std::string("a datagram from ") + fresh_from};
    }
    if (CarrierAddress(wan) || (upnp_outside[0] != '\0' && !NetUpnpPublic())) {
        return {"closed", "Your router is behind another one (carrier NAT).\nJoining by address will not work here; use CODE or STEAM", "closed (carrier NAT)",
                CarrierAddress(wan) ? std::string("STUN address ") + wan : std::string("UPnP outside address ") + upnp_outside};
    }
    if ((upnp == kUpnpMapped || upnp == kUpnpForwarded) && NetUpnpPublic()) {
        return {"open", "Your port looks open.\nIt is proven once a friend's first packet arrives", "open (likely)", upnp == kUpnpMapped ? "UPnP mapped" : "UPnP: forwarded by hand"};
    }
    if (wan[0] != '\0' && wan_port == port && !PrivateAddress(wan)) {
        return {"open", "Your port looks open.\nIt is proven once a friend's first packet arrives", "open (likely)", "STUN kept the port"};
    }
    if (wan[0] != '\0' && wan_port != port && upnp == kUpnpFailed) {
        std::snprintf(buf, sizeof buf, "Your port is closed. Forward UDP %d to this PC,\nor enable UPnP on your router to make this work", port);
        return {"closed", buf, "closed", "STUN changed the port and UPnP failed"};
    }
    if (wan[0] != '\0' && wan_port != port) {
        return {"unknown", "Your router changed the port; it may still work.\nIt is proven once a friend's first packet arrives", "unknown (port changed)",
                "STUN changed the port, UPnP " + std::string(upnp == kUpnpTrying ? "asking" : "off")};
    }
    if (Seconds() > 10.0) {
        return {"unknown", "Could not check your port:\nno answer from the STUN server", "unknown (no STUN answer)", "10 s without STUN"};
    }
    return {"checking", "Still checking your port...", "unknown (checking)", "STUN asked"};
}

Check UpnpCheck() {
    if (!NetplayLobbyUpnpWanted()) {
        return {"disabled", "UPnP is turned off in your settings", "off", "game.netplay_upnp"};
    }
    switch (NetUpnpState()) {
        case kUpnpMapped:
            return {"on", "Your router forwarded the port for you", "on", "mapped"};
        case kUpnpForwarded:
            return {"already forwarded", "Your port was already forwarded by hand.\nNothing to do", "already forwarded", "forwarded"};
        case kUpnpFailed: {
            std::string why = NetUpnpWhy();
            const bool  none = why.find("no UPnP") != std::string::npos;

            return {none ? "not detected" : "failed", "Enable UPnP on your router to make this work.\n(Reason: " + why + ".)", none ? "no router" : "failed", why};
        }
        default:
            return {"asking", "Asking your router...", "asking", "trying"};
    }
}

// coop-lobbystatus (Jep 11-21: "I'm never sure what UPnP is trying to tell me"): the rows' words, short and plain. The port is whether
// a friend can reach this PC by its address (or NAT code) without help; UPnP is whether the router opened it when asked.
std::string PortWord(const Check &port) {
    const std::string &st = port.state;
    if (st == "open (proven)") return "open, proven";      // a friend's first packet came in unasked
    if (st == "open (likely)") return "likely open";      // UPnP opened it, or STUN saw the port kept
    if (st == "closed (carrier NAT)") return port.from.rfind("STUN", 0) == 0 ? "ISP blocks" : "2nd router"; // the ISP's NAT, or a router in front of this one
    if (st == "closed") return "closed";
    if (st == "unknown (port changed)") return "may work";
    if (st == "unknown (no STUN answer)") return "can't check";
    return "checking...";
}

std::string UpnpWord(const Check &upnp) {
    const std::string &st = upnp.row;
    if (st == "disabled") return "off";
    if (st == "on") return NetUpnpPublic() ? "opened it" : "partial"; // (a router behind another: its opening reaches only the inner one)
    if (st == "already forwarded") return "by hand";
    if (st == "not detected") return "no reply";
    if (st == "failed") return "refused";
    return "asking...";
}

// coop-lobbystatus layout A (Jep 11-21): the note window's two connection lines, in place of the Port and UPnP words: what the router
// did, then what friends can do. "Closed" only where it was detected closed (the router changed the port and nothing opened it, the
// ISP's NAT, a router in front), and then that it can be forwarded by hand; unknown is never called closed.
std::pair<std::string, std::string> ConnectionLines(const Check &port, const Check &upnp) {
    const std::string &st = port.state;
    const std::string  forward = "Forward it, or friends join by NAT code or Steam";
    const std::string  either = "Friends can join by address or NAT code";
    const std::string  closed_why = upnp.state == "off" ? "UPnP is off" : upnp.state == "failed" ? "router refused UPnP" : "router didn't open it";

    if (st == "open (proven)") return {"Port open: a friend got in directly", either};
    if (st == "open (likely)") {
        if (port.from == "UPnP mapped") return {"Port opened by your router (UPnP)", either};
        if (port.from.rfind("UPnP", 0) == 0) return {"Port forwarded by hand", either};
        return {"Port may be open (not proven yet)", "Friends can try your address or NAT code"};
    }
    if (st == "closed (carrier NAT)") {
        if (port.from.rfind("STUN", 0) == 0) return {"Port closed (your ISP blocks it)", "Friends join by NAT code or Steam"};
        return {"Port closed (another router in front)", forward};
    }
    if (st == "closed") return {"Port closed (" + closed_why + ")", forward};
    if (st == "unknown (port changed)") {
        if (upnp.state == "off") return {"Port closed (UPnP is off)", forward}; // (the port changed and nothing asked the router to open it)
        return {"Checking your router...", ""};
    }
    if (st == "unknown (no STUN answer)") return {"Can't check the port (no internet answer)", "Friends can try Steam"};
    return {"Checking your port...", ""};
}

// The checks' log lines, once per change (plan 4.8).
void SayChecks() {
    if (g.local_only) {
        return;
    }
    const Check port = PortCheck();
    const Check upnp = UpnpCheck();
    const std::string code = NetplayLobbyCode();

    if (port.state != g.port_said) {
        g.port_said = port.state;
        std::fprintf(stderr, "lobby: port forward %s (%s)\n", port.state.c_str(), port.from.c_str());
    }
    if (upnp.state != g.upnp_said) {
        g.upnp_said = upnp.state;
        std::fprintf(stderr, "lobby: upnp %s (%s)\n", upnp.state.c_str(), upnp.from.c_str());
    }
    if (code != g.code_said) {
        g.code_said = code;
        std::fprintf(stderr, "lobby: code %s\n", code.empty() ? "(none yet)" : code.c_str());
    }
}

// ---- players on this PC (plan 4.6, Jep 21:22Z) ----

// coop-splitscreen (the developer 11-20): the seat card's Cross on Split screen or Multi screen. Split is built: the seat's pane opens in this
// window at the start. DC_LOBBY_MUTATE=split_refused (the twin): "coming later", the question stays up, as before.
void PickScreen(int s) {
    Seat &seat = g.seats[s];

    SplitRoomCheck(s, seat.screen_multi);
    if (!seat.screen_multi && Mutated("split_refused")) {
        SoundRefuse();
        Note("Split screen is coming later");
        std::fprintf(stderr, "lobby: seat %d split screen: coming later\n", s + 1);
        return;
    }
    // coop-v03pt2-g13d (Jep 11-30: "given a player chooses multiwindow, all players that press start on that window get a splitscreen on that
    // window"): in the lobby before the start, Multiwindow opens that player's window now: a copy that is a PC of its own on this one,
    // joining this lobby over loopback with its own lobby view, its own seat taken by its own Start (this seat given back), and its own
    // window's seats after it (its controllers' Starts while it is in front, their Split Screen its own panes). DC_LOBBY_MUTATE=window_at_start
    // (twin): the window opens at the start, the seat this lobby's, as before.
    if (seat.screen_multi && !PlayingShown() && !g.guest && !Mutated("window_at_start")) {
        char                why[128] = "";
        const int           pad = seat.pad;
        const unsigned long pid = NetplayLocalSpawnWindowPc(g.host_pad, pad, seat.identity, why, sizeof why);
        if (pid == 0) {
            SoundRefuse();
            Note(std::string("No window: ") + why);
            std::fprintf(stderr, "lobby: seat %d's Multiwindow: its window did not start: %s\n", s + 1, why);
            return;
        }
        SoundPick();
        std::fprintf(stderr, "lobby: seat %d's Multiwindow opens its window now (controller %d, pid %lu): a PC of its own joins this lobby; the seat "
                             "is given back\n", s + 1, pad + 1, pid);
        SplitPadHand(pad, pid); // (its window's from now: never free between, coop-pt3-multiwin)
        g.seats[s] = Seat{};
        return;
    }
    SoundPick();
    seat.screen_ask = false;
    if (seat.screen_multi) {
        std::fprintf(stderr, "lobby: seat %d multi screen: its window opens at the start\n", s + 1);
    } else {
        std::fprintf(stderr, "lobby: seat %d split screen: its pane opens in this window at the start\n", s + 1);
    }
}

int SeatOfPad(int pad) {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].local && g.seats[s].pad == pad) {
            return s;
        }
    }
    return -1;
}

// coop-sixticks (Jep 11-25: no wall-clock presses in tests; the six-player 3+3 ran quiet because its lobby presses were timed in
// seconds): DC_LOBBY_TEST_PRESS's and DC_LOBBY_TEST_PAD_PRESS's items take two more forms. "what@Nf": N lobby frames (a loaded PC
// runs fewer frames a second, but each frame does the same: the lobby's own steps keep their order), "what@N" seconds as before.
// "@event REGEX": an anchor (input_anchors.hpp CoopLogEventAdd: a line of this copy's own log, ">>" steps; no comma in it): the
// items after it wait until it happens and count their times from that frame: another copy's steps (a seat the host's table locked,
// a seat it gave) on an event, never on a guess at its time.
bool PressDue(const std::string &item, std::chrono::steady_clock::time_point at, int frame) {
    const std::size_t sign = item.find('@');

    if (sign == std::string::npos) {
        return true;
    }
    char        *end = nullptr;
    const double when = std::strtod(item.c_str() + sign + 1, &end);

    if (end != nullptr && *end == 'f') {
        return g.frames - frame >= when;
    }
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - at).count() >= when;
}

// An "@event" item: false while it has not happened (or not an anchor: kind -1); true once, its clock moved to this frame.
int PressAnchor(const std::string &item, std::chrono::steady_clock::time_point &at, int &frame) {
    COOP_LOCAL_FN(test) static std::map<std::string, int> ids;

    if (item.rfind("@event ", 0) != 0) {
        return -1;
    }
    const std::string pattern = item.substr(7);
    auto              found = ids.find(pattern);

    if (found == ids.end()) {
        found = ids.emplace(pattern, CoopLogEventAdd(pattern)).first;
    }
    if (!CoopLogEventSeen(found->second)) {
        return 0;
    }
    at = std::chrono::steady_clock::now();
    frame = g.frames;
    std::fprintf(stderr, "lobby: test press anchor happened (frame %d)\n", g.frames); // (not the pattern: the line would match it)
    return 1;
}

// The host's copy: Start on a controller nobody holds takes the next open seat for a player on this PC; that seat's card
// asks "Split screen / Multi screen" with that controller (Left/Right, Cross; Circle gives the seat back), then the seat is
// that controller's in this window like any other: its profile, its hand, its lock, its Leave? (Jep, 2026-11-01: no second
// window until the lobby is settled and calls for it). At the start each Multi screen seat's window opens, its controller
// handed over to it (HandOffLocalSeats); split screen is not built: "coming later", the question stays up. The separate
// shape (game.lobby_local): HOST's lobby refuses, MULTIPLAYER > LOCAL's takes.
// Test hook (DC_LOBBY_TEST_PAD_PRESS="N:what@seconds,..."): controller N's presses (start, left, right, up, down, cross,
// circle), each at its time after the lobby showed, as if made on that controller: a row's other local player on the
// lobby's own clock (not a script's tick count that races the lobby's show on a busy PC: Jep's root-cause rule). One press
// a frame at most, three frames apart, so a stall delays the presses and never merges them. Logged "lobby: test pad press".
std::uint16_t TestPadPress(int pad) {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_PAD_PRESS");
    std::size_t             &done = g.pad_pressed;
    int                     &last_frame = g.pad_pressed_frame;

    if (spec == nullptr || g.phase != Phase::Run || g.frames - last_frame < 3) {
        return 0;
    }
    // (a list may open on an "@event" anchor, coop-sixticks: its items each name their controller, and the anchor's colons are its own)
    const bool  anchored = spec[0] == '@';
    const char *list = anchored ? spec : std::strchr(spec, ':');
    const int   first = std::atoi(spec) - 1;

    if (list == nullptr) {
        return 0;
    }
    const std::string all = anchored ? list : list + 1;
    std::size_t       at = 0;
    std::size_t       index = 0;

    while (at < all.size()) {
        const std::size_t end = all.find(',', at);
        const std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);

        at = end == std::string::npos ? all.size() : end + 1;
        if (index++ < done) {
            continue;
        }
        if (const int anchor = PressAnchor(item, g.pad_press_at, g.pad_press_frame); anchor >= 0) {
            if (anchor == 0) {
                return 0;
            }
            done++;
            continue;
        }
        // (an item may name its own controller, "N:what@seconds"; else the spec's first; the presses keep their order)
        const std::size_t colon = item.find(':');
        const int         item_pad = colon != std::string::npos ? std::atoi(item.c_str()) - 1 : first;
        const std::size_t from = colon != std::string::npos ? colon + 1 : 0;
        const std::size_t sign = item.find('@');
        const std::string what = item.substr(from, sign == std::string::npos ? std::string::npos : sign - from);

        if (item_pad != pad) {
            return 0;
        }
        if (!PressDue(item, g.pad_press_at, g.pad_press_frame)) {
            return 0;
        }
        done++;
        last_frame = g.frames;
        std::fprintf(stderr, "lobby: test pad press %s on controller %d\n", what.c_str(), pad + 1);
        return what == "start"   ? kInputStart
               : what == "left"  ? kInputLeft
               : what == "right" ? kInputRight
               : what == "up"    ? kInputUp
               : what == "down"  ? kInputDown
               : what == "cross" ? kInputCross
               : what == "circle" ? kInputCircle
                                  : 0;
    }
    return 0;
}

void StepLocalPads() {
    ClaimOwnPad(g.host_pad); // (coop-v03pt2-g13d: the host's own controller)
    for (int pad = 0; pad < kInputPadCount; pad++) {
        InputPadState state = InputGetPad(pad);

        const std::uint16_t test = TestPadPress(pad);

        state.buttons |= test;
        state.connected = state.connected || test != 0;
        std::uint16_t down = (std::uint16_t) (state.buttons & ~g.pad_last[pad]);

        g.pad_last[pad] = state.buttons;
        // The keyboard is its typist's (Jep, 2026-11-01: whoever has the keyboard open uses it): it folds into the first
        // controller, so while another seat on this PC types a name (or the host its friend's NAT code) and a key is held,
        // the first controller's seat reads nothing this frame (its letters are that seat's buttons too). DC_LOBBY_MUTATE=
        // keys_shared (l-lobby -Case typist's twin): the keys reach it, as before.
        if (pad == 0 && KeyboardHeldByOther(pad == g.host_pad ? 0 : SeatOfPad(pad)) && !Mutated("keys_shared")) {
            if (down != 0) {
                std::fprintf(stderr, "lobby: controller 1's press held back (seat %d types)\n", KeyboardTypist() + 1);
            }
            down = 0;
            state.buttons = 0;
        }
        if (pad == g.host_pad) {
            g.host_down = state.connected ? down : 0;
            g.host_on = state.connected ? state.buttons : 0;
            continue;
        }
        const int s = SeatOfPad(pad);

        // A seated controller's seat steps every frame, as the host's own does, pressed or not (Jep's LAN pack 7 playtest,
        // 2026-11-01): stepped only on a frame with a new press, its locked model was driven on press frames alone (the
        // stick never read, a d-pad press ran on until the next press, a swing re-armed only by another press) and its
        // name's keyboard was read on those frames alone (letters with no button of their own never typed; Backspace's
        // key state went stale after one press). DC_LOBBY_MUTATE=step_on_press (l-lobby -Case pads' twin): as before.
        if (s >= 0 && !g.seats[s].screen_ask && !(Mutated("step_on_press") && down == 0)) {
            // (kInput* and PAD_* are the same bits; a controller pulled out reads released)
            StepSeat(s, state.connected ? Pad{down, state.buttons} : Pad{});
            continue;
        }
        if (!state.connected || down == 0) {
            continue;
        }

        if (s < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            if (Local() == LocalShape::Separate && !g.local_only) {
                SoundRefuse();
                Note("Local players: MULTIPLAYER > LOCAL");
                std::fprintf(stderr, "lobby: controller %d's Start refused (local players are MULTIPLAYER > LOCAL's)\n", pad + 1);
                continue;
            }
            int free = -1;

            for (int i = 1; i < LinkSeats() && free < 0; i++) {
                free = !g.seats[i].present ? i : -1;
            }
            if (free < 0) {
                SoundRefuse();
                Note("No open seat");
                std::fprintf(stderr, "lobby: controller %d's Start: no open seat\n", pad + 1);
                continue;
            }
            SoundPick();
            TakeLocalSeat(free, pad);
            std::fprintf(stderr, "lobby: controller %d took seat %d: split or multi screen?\n", pad + 1, free + 1);
            continue;
        }
        Seat &seat = g.seats[s];

        if (!seat.screen_ask) {
            continue; // (step_on_press's frame with no press)
        }
        // Split above Multi on the card: Up/Down choose (Jep's LAN pack 7 playtest: Left/Right alone moved between them);
        // Left/Right still do. DC_LOBBY_MUTATE=screen_lr_only (twin): Left/Right alone, as before.
        const std::uint16_t choose = Mutated("screen_lr_only") ? kInputLeft | kInputRight : kInputLeft | kInputRight | kInputUp | kInputDown;

        if (down & choose) {
            seat.screen_multi = !seat.screen_multi;
            SoundMove();
            SplitRoomCheck(s, seat.screen_multi);
        } else if (down & kInputCircle) {
            SoundMove();
            std::fprintf(stderr, "lobby: controller %d gave seat %d back\n", pad + 1, s + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
            g.seats[s] = Seat{};
        } else if (down & kInputCross) {
            PickScreen(s);
        }
    }
}

// The start: each Multi screen seat on this PC gets its own window, its controller handed over to it (Jep, 2026-11-01: "if
// they have multiscreen selected, it hands that controller off to the multiscreen instance"). netplay starts the copies once
// this one hosts; each joins as that seat's identity (its profile and member, LateJoin) on that controller alone.
void HandOffLocalSeats() {
    // coop-splitscreen: the Split screen seats' panes. This copy's window goes to the split screen's window owner now, at the
    // start's black, and each split seat's copy comes in as a view of it (its pane, in seat order); a refused split (the render
    // thread off) falls back to that seat's own window.
    int split = 0;

    for (int s = 1; s < kSeats; s++) {
        split += g.seats[s].present && g.seats[s].local && !g.seats[s].screen_ask && !g.seats[s].screen_multi && g.seats[s].pad >= 0 ? 1 : 0;
    }
    bool split_on = false;

    if (split > 0) {
        char why[96] = "";

        split_on = SplitStartSession(std::min(1 + split, kSplitMaxViews), why, sizeof why);
        if (!split_on) {
            Note("Split screen: " + std::string(why) + " - its own window instead");
        }
        std::fprintf(stderr, "lobby: split screen for %d seat(s): %s\n", split, split_on ? "this window is split" : why);
    }
    int view = 1;

    for (int s = 1; s < kSeats; s++) {
        const Seat &seat = g.seats[s];

        if (seat.present && seat.local && !seat.screen_ask && !seat.screen_multi && seat.pad >= 0 && split_on && view < kSplitMaxViews) {
            NetplayLobbyHandOffSplit(s, g.host_pad, Mutated("handoff_unpaired") ? -1 : seat.pad, seat.identity, SplitSessionName(), view);
            std::fprintf(stderr, "lobby: seat %d hands controller %d to its pane (view %d, %s as %s)\n", s + 1, seat.pad + 1, view,
                         SeatName(s).c_str(), seat.pick >= 0 ? kMembers[seat.pick] : "?");
            view++;
            continue;
        }
        // coop-v03pt2-g13 (Jep): a Split Screen seat with no pane left (the window holds kSplitMaxViews) takes a window of its own,
        // as a refused split does: never no copy at all (it was lost at the start: neither branch took it).
        if (seat.present && seat.local && !seat.screen_ask && seat.pad >= 0) {
            // DC_LOBBY_MUTATE=handoff_unpaired (l-lobby -Case local's twin): the window gets no controller (it waits for a
            // press to claim one, as Local's plain window did).
            NetplayLobbyHandOff(s, g.host_pad, Mutated("handoff_unpaired") ? -1 : seat.pad, seat.identity);
            std::fprintf(stderr, "lobby: seat %d hands controller %d to its own window (%s as %s)\n", s + 1, seat.pad + 1,
                         SeatName(s).c_str(), seat.pick >= 0 ? kMembers[seat.pick] : "?");
        }
    }
}

// ---- the host's Friend's code (plan 4.3a) ----

// The entry: Up/Down change the last letter, Right adds one, Left deletes one, Cross takes the code, Circle cancels (the
// code entry's keys, Join > Code).
// ---- coop-connpanel (Jep 11-21, mockup B with his changes): one Connection panel in the header for everything network, the same
// pre-game and in play: the NAT code at the top (hyphenated), cells IP and STEAM (Cross acts on each; coop-friendrow: the friend's code
// in a window of its own, opened by Select, no cell), and the router's two lines. Triangle opens it (Up too where the d-pad drives nothing), Circle leaves it.
// DC_LOBBY_MUTATE=connection_header_old (the twin): the header, hints and in-game rows as before.
bool ConnOld() {
    return Mutated("connection_header_old");
}

// The host's own panel: never a guest's (its header says its link), never a local-only lobby (nothing network).
bool ConnPanel() {
    return !ConnOld() && !g.guest && !g.local_only && !coop::LinkPlayer().joiner();
}

enum class Conn { Ip, Steam, Friend };
struct ConnCell {
    Conn        what;
    int         col, row;
    const char *label;
};
constexpr ConnCell kConnCells[] = {{Conn::Ip, 0, 0, "IP"}, {Conn::Steam, 1, 0, "STEAM"}, {Conn::Friend, 0, 1, "FRIEND'S CODE"}};
// coop-friendrow (Jep 11-22, "drop the friend code row, open it from the hint"): the panel's cells are IP and STEAM, one row; the
// friend's code window opens from Select ({select} in the hints), wherever the panel is offered. DC_LOBBY_MUTATE=friend_row (twin):
// the FRIEND'S CODE row as before (Cross on it opens the window), Select nothing.
bool FriendRow() {
    return Mutated("friend_row");
}
int ConnCellCount() {
    return FriendRow() ? 3 : 2;
}
int ConnRows() {
    return FriendRow() ? 2 : 1;
}
// (Up / Triangle land on the cell nearest the cards: FRIEND'S CODE in the twin, else IP)
int ConnEnter() {
    return FriendRow() ? 2 : 0;
}
// The panel's place: the title row, the cells' rows, the router's row (closed up by the row gone, its foot where it was).
int PanelY() {
    return FriendRow() ? 6 : 21;
}
int PanelH() {
    return FriendRow() ? 74 : 59;
}

std::string CodeClean(const std::string &text); // (below)

// A NAT code for reading: 8 letters 4-4, 10 letters 5-5 (as typed: up to 8 grouped by 4, past 8 by 5). DC_LOBBY_MUTATE=code_plain (twin): plain.
// Its letters first (CodeClean): netplay's own code comes hyphenated already (NatCode, 5-5), and the lobby's hyphen went in beside
// it: "44NVX--G95PC" on Jep's 11-23 playtest. DC_LOBBY_MUTATE=code_as_given (twin): grouped as given, as before.
std::string CodeShow(const std::string &given) {
    if (Mutated("code_plain") || ConnOld()) {
        return given;
    }
    const std::string code = Mutated("code_as_given") ? given : CodeClean(given);
    const std::size_t cut = code.size() > 8 ? 5 : 4;
    return code.size() > cut ? code.substr(0, cut) + "-" + code.substr(cut) : code;
}

// A shown code's shape for the log, its letters as #: "#####-#####".
std::string CodeShape(const std::string &shown) {
    std::string shape = shown;

    for (char &c : shape) {
        c = c == '-' ? '-' : '#';
    }
    return shape;
}

// A code as pasted or typed, cleaned: letters upper case, the look-alikes the code never uses read as the digits they mean (O 0,
// I and L 1, S 5, Z 2, B 8), spaces, hyphens, line ends and anything else dropped; ten at most.
std::string CodeClean(const std::string &text) {
    std::string out;
    for (const char raw : text) {
        char c = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 'a' + 'A') : raw;
        c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c == 'S' ? '5' : c == 'Z' ? '2' : c == 'B' ? '8' : c;
        if (c != '\0' && std::strchr(kCodeLetters, c) != nullptr && out.size() < 10) {
            out += c;
        }
    }
    return out;
}

// The friend's code entry opens: the code taken this session, else the one taken last time (game.lobby_friend_code: Jep 11-21, "no
// re-typing"). DC_LOBBY_MUTATE=friend_code_unsaved (twin): empty, as before.
void OpenCodeEntry() {
    SoundPick();
    g.code_open = true;
    g.code_text = g.friend_code;
    const char *from = "this game's";
    if (g.code_text.empty() && !Mutated("friend_code_unsaved")) {
        g.code_text = CodeClean(dc::platform::ConfigGet().lobby_friend_code);
        from = "the last one taken";
    }
    g.code_letter = 0;
    std::fprintf(stderr, "lobby: %sfriend's code entry opened (%s)\n", PlayingShown() ? "in-game: " : "",
                 g.code_text.empty() ? "empty" : (std::string("prefilled ") + g.code_text + " from " + from).c_str());
}

// What a Cross on a cell does, in the hints' words.
std::string ConnAct(Conn what) {
    switch (what) {
        case Conn::Ip: return g.ip_shown ? "Hide my IP" : "Show my IP";
        case Conn::Steam: return SteamInvites() == Invites::Off ? "Turn Steam on" : "Turn Steam off";
        case Conn::Friend: return "Enter a code";
    }
    return "";
}

void ConnSay(const char *why) {
    if (g.conn >= 0) {
        std::fprintf(stderr, "lobby: connection: on %s (%s)\n", kConnCells[g.conn].label, why);
    } else {
        std::fprintf(stderr, "lobby: connection: left (%s)\n", why);
    }
}

void StepCodeEntry(const Pad &pad);
bool LayoutOffered();
void LayoutStep(int step);

// The host's panel and the in-game LAYOUT, before the seat card: true when the press was theirs. `drive` is whether the d-pad drives
// a locked member's model here (pre-game, locked in): then only Triangle opens the panel.
bool StepConnection(const Pad &pad, bool drive) {
    if (g.code_open) {
        StepCodeEntry(pad);
        return true;
    }
    if (ConnPanel() && !FriendRow() && pad.Down(PAD_SELECT)) {
        // coop-friendrow: Select opens the friend's code window from the cards, the panel or the layout alike (the panel's cursor
        // stays where it was for after)
        OpenCodeEntry();
        return true;
    }
    if (g.conn >= 0) {
        const ConnCell &cell = kConnCells[g.conn];
        int             next = g.conn;
        if (pad.Down(PAD_CIRCLE) || pad.Down(PAD_TRIANGLE)) {
            SoundMove();
            g.conn = -1;
            ConnSay("Circle");
            return true;
        }
        if (pad.Down(PAD_CROSS)) {
            if (cell.what == Conn::Ip) {
                ToggleIp();
            } else if (cell.what == Conn::Steam) {
                SteamSelect();
            } else {
                OpenCodeEntry();
            }
            return true;
        }
        const int dr = pad.Down(PAD_UP) ? -1 : pad.Down(PAD_DOWN) ? 1 : 0;
        const int dc = pad.Down(PAD_LEFT) ? -1 : pad.Down(PAD_RIGHT) ? 1 : 0;
        if (dr == 0 && dc == 0) {
            return true; // (the cards' presses stay off while the panel has the cursor)
        }
        if (dr > 0 && cell.row == ConnRows() - 1) {
            SoundMove();
            g.conn = -1; // (Down off the bottom row: back to the cards)
            ConnSay("Down");
            return true;
        }
        // the cell that way: its row and column, else the other row's in that column (a column one cell short)
        for (int i = 0; i < ConnCellCount(); i++) {
            const ConnCell &c = kConnCells[i];
            if (dr != 0 && c.col == cell.col && c.row == cell.row + dr) {
                next = i;
            }
            if (dc != 0 && c.col == cell.col + dc && (c.row == cell.row || next == g.conn)) {
                next = i;
            }
        }
        if (next != g.conn) {
            SoundMove();
            g.conn = next;
            ConnSay("moved");
        }
        return true;
    }
    if (g.on_layout) {
        if (pad.Down(PAD_CIRCLE) || pad.Down(PAD_UP)) {
            SoundMove();
            g.on_layout = false;
            std::fprintf(stderr, "lobby: in-game: layout left\n");
        } else if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT) || pad.Down(PAD_CROSS)) {
            LayoutStep(pad.Down(PAD_LEFT) ? -1 : 1);
        }
        return true;
    }
    if (ConnPanel() && (pad.Down(PAD_TRIANGLE) || (pad.Down(PAD_UP) && !drive))) {
        SoundMove();
        g.conn = ConnEnter();
        ConnSay(pad.Down(PAD_TRIANGLE) ? "Triangle" : "Up from the cards");
        return true;
    }
    if (PlayingShown() && LayoutOffered() && pad.Down(PAD_DOWN)) {
        SoundMove();
        g.on_layout = true;
        std::fprintf(stderr, "lobby: in-game: on the layout\n");
        return true;
    }
    return false;
}

// Ctrl+V in the code entry: the clipboard's text, cleaned (CodeClean), in place of what was typed. DC_LOBBY_TEST_PASTE=text@s: as if
// that text were pasted that many seconds after the lobby showed (its line ends as \n). DC_LOBBY_MUTATE=paste_off (twin): no paste.
bool PasteCode() {
    COOP_LOCAL_FN(own) static bool       held = false;
    COOP_LOCAL_FN(test) static std::size_t test_done = 0;
    std::string       text;
    bool              pasted = false;
    const bool       *keys = SDL_GetKeyboardState(nullptr);
    const bool        ctrl = keys != nullptr && (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
    const bool        v = keys != nullptr && keys[SDL_SCANCODE_V];

    if (ctrl && v && !held) {
        if (char *clip = SDL_GetClipboardText()) {
            text = clip;
            SDL_free(clip);
            pasted = true;
        }
    }
    held = ctrl && v;
    if (const char *test = TestEnv("DC_LOBBY_TEST_PASTE"); test != nullptr && test_done == 0) {
        const std::string spec = test;
        const std::size_t at = spec.rfind('@');
        const double      when = at != std::string::npos ? std::atof(spec.c_str() + at + 1) : 0.0;
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - g.shown_at).count() >= when) {
            test_done = 1;
            text = spec.substr(0, at);
            for (std::size_t i; (i = text.find("\\n")) != std::string::npos;) {
                text.replace(i, 2, "\n");
            }
            pasted = true;
        }
    }
    if (!pasted || Mutated("paste_off")) {
        return ctrl; // (Ctrl held: its V is no letter)
    }
    g.code_text = CodeClean(text);
    g.code_letter = 0;
    SoundMove();
    std::fprintf(stderr, "lobby: friend's code pasted: %zu characters in, '%s' taken\n", text.size(), g.code_text.c_str());
    return true;
}

// The code entry's Enter / Cross: taken (and kept for next time), or refused.
void TakeFriendCode() {
    if (NetplayLobbyFriendCode(g.code_text.c_str())) {
        SoundPick();
        g.friend_code = g.code_text;
        g.friend_at = std::chrono::steady_clock::now();
        g.code_open = false;
        std::fprintf(stderr, "lobby: friend's code %s taken: punching\n", g.friend_code.c_str());
        if (!Mutated("friend_code_unsaved")) {
            dc::platform::Config config = dc::platform::ConfigGet();
            config.lobby_friend_code = g.friend_code;
            ConfigChange(config);
            std::fprintf(stderr, "lobby: friend's code kept for next time\n");
        }
    } else {
        SoundRefuse();
        Note("A code is 8 or 10 letters and digits");
    }
}

void StepCodeEntry(const Pad &pad) {
    bool enter = false;

    if (!ConnOld() && PasteCode()) {
        std::string none;
        KeyboardTyping(none, "", 0, &enter); // (the keys' state kept: Ctrl+V's V typed nothing)
        return;
    }
    if (KeyboardTyping(g.code_text, kCodeLetters, 10, &enter) && !enter) {
        return;
    }
    if (enter) {
        TakeFriendCode();
        return;
    }
    if ((pad.Down(PAD_UP) || pad.Down(PAD_DOWN)) && !g.code_text.empty()) {
        g.code_letter = (g.code_letter + (pad.Down(PAD_UP) ? 1 : kCodeLetterCount - 1)) % kCodeLetterCount;
        g.code_text.back() = kCodeLetters[g.code_letter];
        SoundMove();
    } else if (pad.Down(PAD_RIGHT)) {
        // (the same keys as Join > Code's entry: Right adds a 0, Up / Down count it on)
        if (g.code_text.size() < 10) {
            g.code_text += '0';
            g.code_letter = 0;
            SoundMove();
        }
    } else if (pad.Down(PAD_LEFT)) {
        if (!g.code_text.empty()) {
            g.code_text.pop_back();
            SoundMove();
        }
    } else if (pad.Down(PAD_CROSS)) {
        TakeFriendCode();
    } else if (pad.Down(PAD_CIRCLE) || pad.Down(PAD_TRIANGLE)) {
        SoundMove();
        g.code_open = false;
        std::fprintf(stderr, "lobby: friend's code entry closed\n");
    }
}

// What the Friend's code row says: the code and its punch ("punching... 4 s", "heard"); empty once a guest has a seat.
std::string FriendLine() {
    if (g.code_open) {
        return g.code_text + "_";
    }
    if (g.friend_code.empty()) {
        return "_ _ _ _ _ - _ _ _ _ _";
    }
    for (int s = 1; s < kSeats; s++) {
        if (g.seats[s].present && !g.seats[s].local) {
            return g.friend_code + (Mutated("status_old") ? "   linked" : "   joined");
        }
    }
    long long   sent = 0, heard = 0;
    const char *last_from = "";
    std::string friend_ip = NetplayLobbyFriend();

    NetSocketUdpCounts(sent, heard, last_from);
    friend_ip = friend_ip.substr(0, friend_ip.rfind(':'));
    if (last_from != nullptr && !friend_ip.empty() && std::string(last_from).rfind(friend_ip, 0) == 0) {
        return g.friend_code + (Mutated("status_old") ? "   heard" : "   answered");
    }
    const long long s = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g.friend_at).count();

    return g.friend_code + (Mutated("status_old") ? "   punching... " : "   connecting... ") + std::to_string(s) + " s";
}

// ---- DC_LOBBY_TEST_PRESS (a later test's scripted player, plan 5): "what@seconds,..." from the lobby's first shown frame,
// what one of left, right, lock, unlock, leave, yes, no, start, up, down, cross, circle, square, triangle, select, r1
// (coop-consent); done on this copy's own seat as its pad would. Logged "lobby: test press <what>".
void TestPresses() {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_PRESS");

    if (spec == nullptr) {
        g.presses_done = true;
        return;
    }
    std::string all = spec;
    std::size_t at = 0;
    std::size_t index = 0;

    while (at < all.size()) {
        std::size_t       end = all.find(',', at);
        const std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);

        at = end == std::string::npos ? all.size() : end + 1;
        if (index++ < g.pressed) {
            g.presses_done = at >= all.size();
            continue;
        }
        if (const int anchor = PressAnchor(item, g.press_at, g.press_frame); anchor >= 0) {
            if (anchor == 0) {
                return;
            }
            g.pressed++;
            g.presses_done = at >= all.size();
            continue;
        }
        const std::size_t sign = item.find('@');
        const std::string what = item.substr(0, sign);

        if (!PressDue(item, g.press_at, g.press_frame)) {
            return;
        }
        // "startall": Start, held until every seat in the link's capacity is present and locked (a test's host that waits
        // for its guest, whatever the guest's timing). (coop-wave7: "startallN", until N seats are: the link takes six now.)
        const bool start_all = what.rfind("startall", 0) == 0;

        if (start_all) {
            const int need = what.size() > 8 ? std::clamp(std::atoi(what.c_str() + 8), 1, kSeats) : LinkSeats();
            bool      ready = Present() >= need && EveryoneLocked();

            for (int s = 0; s < kSeats; s++) {
                ready = ready && !(g.seats[s].present && g.seats[s].naming);
            }
            if (!ready) {
                return;
            }
        }
        g.pressed++;
        std::fprintf(stderr, "lobby: test press %s\n", what.c_str());

        Seat &seat = g.seats[g.me];

        if (what == "left" || what == "right") {
            const int step = what == "left" ? -1 : 1;

            seat.hover = NextShown(g.me, seat.hover, step);
            std::fprintf(stderr, "lobby: seat %d on %s\n", g.me + 1, kMembers[seat.hover]);
            if (g.guest) {
                Send(kRequest);
            }
        } else if (what == "lock" && seat.pick < 0) {
            Lock(g.me);
        } else if (what == "unlock" && seat.pick >= 0) {
            Unlock(g.me);
        } else if (what == "leave") {
            seat.leaving = true;
            seat.leave_yes = false;
        } else if (what == "yes" || what == "no") {
            seat.leaving = false;
            std::fprintf(stderr, "lobby: seat %d leave? %s\n", g.me + 1, what.c_str());
            if (what == "yes") {
                Leave(g.me);
            }
        } else if (what == "start" && g.guest && !seat.active) {
            seat.active = true;
            std::fprintf(stderr, "lobby: seat %d pressed Start: lit\n", g.me + 1);
            Send(kRequest);
        } else if ((what == "start" || start_all) && !g.guest) {
            TryStart();
        } else if (what.rfind("want", 0) == 0 && g.guest) {
            // A guest's lock request for a member whatever its own screen shows (a request crossing another's lock).
            g.want = std::atoi(what.c_str() + 4);
            std::fprintf(stderr, "lobby: seat %d asks to lock %s\n", g.me + 1, IsUsable(g.want) ? kMembers[g.want] : "?");
            Send(kRequest);
        } else if (what == "select") {
            if (g.guest) {
                std::fprintf(stderr, "lobby: select ignored on a guest\n");
            } else {
                SteamSelect();
            }
        } else if (what.rfind("pad-", 0) == 0) {
            // coop-connpanel: a button on this copy's own controller this frame, as its pad would (the Connection panel's tests)
            const std::string b = what.substr(4);
            g.test_down |= b == "up" ? PAD_UP : b == "down" ? PAD_DOWN : b == "left" ? PAD_LEFT : b == "right" ? PAD_RIGHT : b == "cross" ? PAD_CROSS
                         : b == "circle" ? PAD_CIRCLE : b == "triangle" ? PAD_TRIANGLE : b == "square" ? PAD_SQUARE : b == "start" ? PAD_START : b == "select" ? PAD_SELECT : 0;
        } else if (what == "r1" && !g.guest && !g.local_only) {
            ToggleIp(); // coop-consent
        }
    }
}

// ---- drawing ----

void Fill(int x, int y, int w, int h, Rgb c, int alpha) {
    spRGBA rgba = {c.r, c.g, c.b, (unsigned char) std::clamp(alpha, 0, 128)};

    set2DSpriteC4(GetVif1Packet(), CRect_i_(x, y, w, h), &rgba, &rgba, &rgba, &rgba);
}

void Frame(int x, int y, int w, int h, int thick, Rgb c, int alpha) {
    Fill(x, y, w, thick, c, alpha);
    Fill(x, y + h - thick, w, thick, c, alpha);
    Fill(x, y, thick, h, c, alpha);
    Fill(x + w - thick, y, thick, h, c, alpha);
}

void Text(const std::string &text, int x, int y, int alpha, float scale = 1.0f, dc::ui::Alignment align = dc::ui::Alignment::Left) {
    dc::ui::Label label(text, dc::ui::ColorWhite, align, true, scale);

    label.Draw(x, y, alpha);
}

void TextRgb(const std::string &text, int x, int y, Rgb c, int alpha, float scale = 1.0f, dc::ui::Alignment align = dc::ui::Alignment::Left) {
    dc::ui::Label label(text, dc::ui::ColorWhite, align, true, scale);

    label.SetCustomRgb(c.r, c.g, c.b);
    label.Draw(x, y, alpha);
}

void TextColour(const std::string &text, int x, int y, u32 colour, int alpha, float scale = 1.0f, dc::ui::Alignment align = dc::ui::Alignment::Left) {
    dc::ui::Label label(text, colour, align, true, scale);

    label.Draw(x, y, alpha);
}

constexpr Rgb kDim = {120, 124, 132};
constexpr Rgb kBlack = {0, 0, 0};

// The type sizes: names on boards and the header's words, the body, the small print (one grid: Jep's "unpolished", 10-31).
constexpr float kTitleSize = 0.9f;
constexpr float kBodySize = 0.62f;
constexpr float kSmallSize = 0.52f;

// The Items menu's stone board ("status": its character panel, 248 x 133 at 0, 80), drawn as a nine-slice so it takes any
// size: 16-texel corners, edges and middle taken from plain stretches of it (no icons). Chronicle's BlueStone plate until
// the pack is read, or if it is missing.
bool PlayingShown(); // (the in-game screen: its plates are Chronicle's own window, below)
std::string LayoutName(SplitLayout layout, const int players[kSplitMaxViews]);
bool        LayoutOffered();
void        LayoutPart(const std::string &part, int x, int y, int w, int h);
float       Fitting(const std::string &text, int x, int room, float from);

void Plate(int x, int y, int w, int h, int alpha) {
    // coop-ingamelobby part 2: in play the lobby's texture blocks hold the game's own textures (the boards' 0x39, option.pac's 2): the
    // in-game screen draws Chronicle's stone window, never the pre-game lobby's boards. DC_LOBBY_MUTATE=ingame_boards (twin): its boards.
    if (g.board_tex == nullptr || w < 32 || h < 32 || (PlayingShown() && !Mutated("ingame_boards"))) {
        dc::ui::Window::Draw(x, y, w, h, alpha, dc::ui::WindowPreset::BlueStone);
        return;
    }
    MenuTextureReload(kBoardBlock);
    setbilinear(1);
    constexpr int c = 16;                       // corner
    const int     sx[3] = {0, 120, 232};        // source columns: left corner, middle, right corner
    const int     sw[3] = {c, 100, c};
    const int     sy[3] = {80, 100, 197};       // source rows: top corner, middle, bottom corner
    const int     sh[3] = {c, 90, c};
    const int     dx[3] = {x, x + c, x + w - c};
    const int     dw[3] = {c, w - 2 * c, c};
    const int     dy[3] = {y, y + c, y + h - c};
    const int     dh[3] = {c, h - 2 * c, c};

    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            // (edges: the side strips from a plain stretch, x 0..16 at y 100..138 holds no icon)
            CRect_i_ src(sx[col], sy[row], sw[col], sh[row]);

            if (col == 0 && row == 1) {
                src = CRect_i_(0, 100, c, 38);
            }
            DrawMenu2DSprite(g.board_tex, CRect_i_(dx[col], dy[row], dw[col], dh[row]), src, alpha);
        }
    }
}

// A seat's badge: its number on a chip of its colour (the mock's round marks, square-cornered in the game's flat sprites).
void Badge(int s, int x, int y, int alpha) {
    const Rgb c = kSeatColour[s];

    Fill(x - 1, y - 1, 20, 20, {16, 20, 32}, alpha);
    Fill(x, y, 18, 18, c, alpha);
    TextRgb(std::to_string(s + 1), x + 9, y + 1, {20, 24, 36}, alpha, kBodySize, dc::ui::Alignment::Center);
}

// The dark message window (the game's help window, as the Options screen's).
void MessageWindow(int x, int y, int w, int h, int alpha) {
    if (PlayingShown() && !Mutated("ingame_boards")) {
        dc::ui::Window::Draw(x, y, w, h, alpha, dc::ui::WindowPreset::BlueStone); // (in play: see Plate)
        return;
    }
    if (!g.tex_ready) {
        return;
    }
    MenuTextureReload(kBlock);
    MenuHelpWinDraw(x, y, std::max(0.0f, (w - 48) / 16.0f), std::max(0.0f, (h - 44) / 16.0f), alpha);
}

// version-scheme (Jep 11-14: one numbering): the version, small and dim at the header's top right, on every lobby (host, guest,
// local), inside the lobby's own plate; said in the log once.
// The host's NAT code, or why there is none: STUN (an outside server) tells this PC its outside address and the code is made from it;
// with no answer in 10 s there will be none (no internet, or the STUN server blocked). Before: "..." for good, as if still coming.
std::string CodeWord() {
    const char *code = NetplayLobbyCode();

    if (code[0] != '\0') {
        return code;
    }
    return Mutated("status_old") || Seconds() <= 10.0 ? "..." : "unavailable";
}

void DrawVersion(int alpha) {
    COOP_LOCAL_FN(log) static bool said = false;

    if (!said) {
        said = true;
        std::fprintf(stderr, "lobby: version shown %s\n", NetplayHelloRelease());
    }
    TextRgb(NetplayHelloRelease(), kLeft + kSeats * kPitch - 18, ConnOld() ? kHeaderY + 6 : PanelY() + 6, kDim, alpha, kSmallSize, dc::ui::Alignment::Right);
}

void DrawPanel(int alpha);

void DrawHeader(int alpha) {
    if (!ConnOld()) {
        DrawPanel(alpha);
        return;
    }
    Plate(kLeft, kHeaderY, kSeats * kPitch - 4, kHeaderH, alpha);
    DrawVersion(alpha);
    if (g.guest) {
        // A guest's header: whose game, linked and its round trip; never how it got in (Jep).
        TextColour(SeatName(0) + "'s game", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
        const char *linked = Mutated("status_old") ? "linked" : "connected";
        Text(g.rtt_ms >= 0 ? linked + std::string(", ") + std::to_string(g.rtt_ms) + " ms" : linked, kLeft + 280, kHeaderY + 11, alpha, kBodySize);
        RowSaid("guest-link", g.rtt_ms >= 0 ? linked + std::string(", N ms") : linked, kLeft + 280, kBodySize, kLeft + kSeats * kPitch - 4 - 10);
        Text(g.starting ? "The host is starting the game..." : "Waiting for the host to start", kLeft + 18, kHeaderY + 34, alpha, kBodySize);
        return;
    }
    if (g.local_only) {
        TextColour("Local game", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
        Text("Everyone plays on this PC", kLeft + 18, kHeaderY + 34, alpha, kBodySize);
        return;
    }
    // The outside address and the code (plan 4.2: "IP", never the LAN address unless Square shows it for a LAN party).
    int         wan_port = 0;
    const char *wan = NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp = NetUpnpOutside(upnp_port);
    const bool  by_upnp = upnp[0] != '\0' && NetUpnpPublic();
    const char *code = NetplayLobbyCode();
    std::string address;
    // coop-consent (Jep, 2026-11-02): the outside IP only once its player shows it (R1, ToggleIp); the NAT code stays
    // (Jep: "leave that one"). DC_CONSENT_MUTATE=ip_shown (the twin): shown from the start, as before.
    const bool  ip_shown = g.ip_shown || TestEnvIs("DC_CONSENT_MUTATE", "ip_shown");
    const char *kind = "address";

    if (g.lan_shown) {
        address = std::string(NetSocketLocalAddress()) + " : " + std::to_string(NetplayLobbyPort());
    } else if (!ip_shown) {
        address = "hidden";
        kind = "hidden";
    } else if (by_upnp) {
        address = std::string(upnp) + " : " + std::to_string(upnp_port);
    } else if (wan[0] != '\0') {
        address = std::string(wan) + " : " + std::to_string(wan_port);
    } else {
        address = Seconds() > 10.0 ? "unknown" : "checking...";
        kind = Seconds() > 10.0 ? "unknown" : "checking";
    }
    // (what the header draws, never the address itself: a log may go to the partner, partner-log.txt)
    COOP_LOCAL_FN(log) static std::string said;

    if (said != kind) {
        said = kind;
        std::fprintf(stderr, "lobby: header IP: %s\n", kind);
    }
    // One baseline: the word, then each label small and its value in gold.
    TextColour("Hosting", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
    Text(g.lan_shown ? "LAN" : "IP", kLeft + 150, kHeaderY + 12, alpha, kSmallSize);
    if (std::strcmp(kind, "hidden") == 0) {
        Text(address, kLeft + 176, kHeaderY + 10, alpha, kBodySize);
    } else {
        TextColour(address, kLeft + 176, kHeaderY + 10, dc::ui::ColorGold, alpha, kBodySize);
    }
    // "NAT code", the same words Join's way uses (Jep, 2026-10-31).
    Text("NAT code", kLeft + 340, kHeaderY + 12, alpha, kSmallSize);
    TextColour(CodeWord(), kLeft + 396, kHeaderY + 10, dc::ui::ColorGold, alpha, kBodySize);
    RowSaid("code", code[0] != '\0' ? "(a code)" : CodeWord(), kLeft + 396, kBodySize, kLeft + kSeats * kPitch - 4 - 10);
    RowSaid("ip", std::string(g.lan_shown ? "LAN " : "IP ") + kind, kLeft + 150, kSmallSize, kLeft + 340);
    if (NetSteamListening() && Mutated("status_old")) {
        TextColour("Steam: listening", kLeft + 396, kHeaderY + 34, dc::ui::ColorYellow, alpha, kSmallSize);
    }
    // coop-steamsetup (Jep, 2026-11-03): what Steam joins need, checked only (steam_check.hpp); the Friend's NAT code entry
    // takes this line while open.
    if (!g.code_open) {
        const steamcheck::State &steam = steamcheck::Get();

        const std::string line = Mutated("status_old") ? steamcheck::Line() : SteamHeaderLine();
        const Invites     invites = SteamInvites();
        const bool        good = Mutated("status_old") ? steam.Ready() : invites == Invites::On || invites == Invites::Paused || (invites == Invites::Off && steam.Ready());

        TextColour(line, kLeft + 18, kHeaderY + 35, good ? dc::ui::ColorGold : dc::ui::ColorYellow, alpha, kSmallSize);
        RowSaid("steam", line, kLeft + 18, kSmallSize, kLeft + kSeats * kPitch - 4 - 10);
    }
    // The friend's NAT code (plan 4.3a) only while its entry is open (Jep, 2026-10-31: visible only when selected).
    if (g.code_open) {
        Text("Friend's NAT code", kLeft + 18, kHeaderY + 35, alpha, kSmallSize);
        TextColour(FriendLine(), kLeft + 130, kHeaderY + 33, dc::ui::ColorYellow, alpha, kBodySize);
    }
}

// ---- coop-connpanel: the Connection panel (DrawPanel), its words

// The router's two lines (Jep 11-21): what was found about the port, then what friends can do. "Not reachable" only where it was
// detected closed (the router changed the port and nothing opened it, the ISP's NAT, a router in front); unknown never.
std::pair<std::string, std::string> RouterLines(const Check &port, const Check &upnp) {
    const std::string &st = port.state;
    const std::string  forward = "Port forward, use NAT code, or use Steam";
    const std::string  either = "Friends can join by address or NAT code";
    const std::string  why = upnp.state == "off" ? "UPnP off" : "UPnP failed";

    if (st == "open (proven)") return {"Port reachable (a friend got in)", either};
    if (st == "open (likely)") {
        if (port.from == "UPnP mapped") return {"Port reachable (UPnP opened it)", either};
        if (port.from.rfind("UPnP", 0) == 0) return {"Port reachable (forwarded)", either};
        return {"Port may be reachable (not proven yet)", "Try address or NAT code, or use Steam"};
    }
    if (st == "closed (carrier NAT)") {
        if (port.from.rfind("STUN", 0) == 0) return {"Port not reachable (your ISP's NAT)", "Use NAT code, or use Steam"};
        return {"Port not reachable (a router in front)", forward};
    }
    if (st == "closed") return {"Port not reachable (" + why + ")", forward};
    if (st == "unknown (port changed)") {
        if (upnp.state == "off") return {"Port not reachable (UPnP off)", forward}; // (the port changed and nothing asked to open it)
        return {"Checking your router...", ""};
    }
    if (st == "unknown (no STUN answer)") return {"Port unknown (no internet answer)", "Use Steam"};
    return {"Checking your port...", ""};
}

// The STEAM cell's value: what Steam is doing for invites, or (off) whether it could.
std::string SteamValue() {
    if (Mutated("status_old")) {
        return g.steam_asked ? "on" : g.steam_waiting ? "starting..." : "off"; // (the twin: the lobby's own flags, as before)
    }
    switch (SteamInvites()) {
        case Invites::On: return "on - friends can join";
        case Invites::Opening: return "opening...";
        case Invites::Paused: return "paused - game full";
        case Invites::Full: return "off - game full";
        case Invites::Setup: return "can't start (run Set up Steam.bat)";
        case Invites::OpenSteam: return "waiting - open Steam";
        case Invites::Waiting: return "waiting for Steam";
        case Invites::Off: break;
    }
    const steamcheck::State &steam = steamcheck::Get();
    return steam.Ready() ? "off" : !steam.lib ? "off (run Set up Steam.bat)" : "off (Steam not running)";
}

// The FRIEND'S CODE cell's value: the code taken and how its join goes; nothing until one is taken (its window takes the typing).
std::string FriendValue() {
    if (g.friend_code.empty()) {
        return "";
    }
    for (int s = 1; s < kSeats; s++) {
        if (g.seats[s].present && !g.seats[s].local) {
            return CodeShow(g.friend_code) + "  joined";
        }
    }
    long long   sent = 0, heard = 0;
    const char *last_from = "";
    std::string friend_ip = NetplayLobbyFriend();
    NetSocketUdpCounts(sent, heard, last_from);
    friend_ip = friend_ip.substr(0, friend_ip.rfind(':'));
    if (last_from != nullptr && !friend_ip.empty() && std::string(last_from).rfind(friend_ip, 0) == 0) {
        return CodeShow(g.friend_code) + "  answered";
    }
    const long long secs = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g.friend_at).count();
    return CodeShow(g.friend_code) + "  connecting... " + std::to_string(secs) + " s";
}

// The largest of the small sizes at which text fits between x and room.
float Fitting(const std::string &text, int x, int room, float from) {
    float size = from;
    for (const float tried : {from, 0.48f, 0.44f, 0.40f}) {
        size = tried;
        if (x + WordWidth(text, tried) <= room) {
            break;
        }
    }
    return size;
}

// The screen's parts as drawn (coop-connpanel's in-game = pre-game check): "lobby: layout <screen>: <part> x,y wxh; ..." once a change.
std::string g_layout_parts;
COOP_LOCAL(g_layout_parts, "this copy's lobby screen and its join picks (before the link: each copy's own)");
void LayoutPart(const std::string &part, int x, int y, int w, int h) {
    g_layout_parts += part + " " + std::to_string(x) + "," + std::to_string(y) + " " + std::to_string(w) + "x" + std::to_string(h) + "; ";
}
void LayoutSaid(const char *screen) {
    COOP_LOCAL_FN(log) static std::string said[2];
    std::string &last = said[std::strcmp(screen, "in-game") == 0 ? 1 : 0];
    if (last != g_layout_parts) {
        last = g_layout_parts;
        std::fprintf(stderr, "lobby: layout %s: %s\n", screen, g_layout_parts.c_str());
    }
    g_layout_parts.clear();
}

int WordWidth(const std::string &text, float scale);

// coop-v03pt2-lobby: a header's text rows against its plate, by numbers (DC_LOBBY_TEST_ROWS=1): "lobby: rows <screen>: <row> Y0..Y1; ...
// (box T..B[, PAST IT])", once a change. A row's letters span the label's cap line (ui text.cpp Label::Draw: y + 3 + (14.5 - cap) / 2)
// to its descenders (a third of the cap height below it).
struct RowAt {
    const char *name;
    int         y;
    float       scale;
};
void RowsSaid(const char *screen, std::initializer_list<RowAt> rows, int top, int bottom) {
    static const bool                         on = TestEnvOn("DC_LOBBY_TEST_ROWS");
    COOP_LOCAL_FN(log) static std::map<std::string, std::string> said;
    if (!on) {
        return;
    }
    std::string line;
    bool        past = false;
    char        part[96];
    for (const RowAt &row : rows) {
        const float cap = 14.5f * row.scale;
        const int   y0 = static_cast<int>(std::floor(row.y + 3.0f + (14.5f - cap) * 0.5f));
        const int   y1 = static_cast<int>(std::ceil(y0 + cap * 4.0f / 3.0f));
        past = past || y0 < top || y1 > bottom;
        std::snprintf(part, sizeof part, "%s %d..%d; ", row.name, y0, y1);
        line += part;
    }
    std::snprintf(part, sizeof part, "(box %d..%d%s)", top, bottom, past ? ", PAST IT" : "");
    line += part;
    if (said[screen] != line) {
        said[screen] = line;
        std::fprintf(stderr, "lobby: rows %s: %s\n", screen, line.c_str());
    }
}

void DrawPanel(int alpha) {
    const int kTop = PanelY();
    const int right = kLeft + kSeats * kPitch - 4 - 10;
    Plate(kLeft, kTop, kSeats * kPitch - 4, PanelH(), alpha);
    LayoutPart("panel", kLeft, kTop, kSeats * kPitch - 4, PanelH());
    DrawVersion(alpha);
    if (g.guest) {
        // A guest's: whose game; its link and round trip; what it waits on. Never how it got in (Jep).
        // coop-v03pt2-lobby (Jep's v0.3 playtest 2, 11-30, report 18: the guest's third line, "Waiting for the host to start", ran
        // under the panel's foot over the seat cards): its rows as the host's (the title, the cells' row, the router's row), each
        // inside the panel. DC_LOBBY_MUTATE=guest_rows_old (twin): the rows as before (LINK at +34, the wait line at +52).
        const bool        old_rows = Mutated("guest_rows_old");
        const int         link_y = old_rows ? kTop + 33 : kTop + 22, wait_y = old_rows ? kTop + 52 : kTop + 38;
        // coop-lobbycards4 (the README clips, 12-03: "The host is starting the game..." in play): g.starting, set as the host starts (or his
        // game takes this card), stays set for the game it led to, so in play it says nothing. DC_LOBBY_MUTATE=starting_in_play (twin): first.
        const bool        playing = PlayingShown() && !(g.starting && Mutated("starting_in_play"));
        const std::string wait = playing ? "Playing" : g.starting ? "The host is starting the game..." : "Waiting for the host to start";
        TextColour(SeatName(0) + "'s game", kLeft + 18, kTop + 4, dc::ui::ColorGold, alpha, kTitleSize);
        Text("LINK", kLeft + 18, link_y + 1, alpha, kSmallSize);
        const std::string link = g.rtt_ms >= 0 ? "connected, " + std::to_string(g.rtt_ms) + " ms" : "connected";
        Text(link, kLeft + 110, link_y, alpha, kBodySize);
        RowSaid("guest-link", g.rtt_ms >= 0 ? "connected, N ms" : link, kLeft + 110, kBodySize, right);
        Text(wait, kLeft + 18, wait_y, alpha, kBodySize);
        RowSaid("guest-wait", wait, kLeft + 18, kBodySize, right);
        RowsSaid("guest", {{"title", kTop + 4, kTitleSize}, {"link", link_y, kBodySize}, {"wait", wait_y, kBodySize}}, kTop, kTop + PanelH());
        LayoutPart("link", kLeft + 18, link_y + 1, 0, 0);
        return;
    }
    if (g.local_only || coop::LinkPlayer().joiner()) {
        const std::string line = g.local_only ? "Everyone plays on this PC" : "The host's network settings are on the host's screen";
        TextColour(g.local_only ? "Local game" : "MULTIPLAYER", kLeft + 18, kTop + 4, dc::ui::ColorGold, alpha, kTitleSize);
        Text(line, kLeft + 18, kTop + 40, alpha, kBodySize);
        RowSaid(g.local_only ? "local-line" : "seat-line", line, kLeft + 18, kBodySize, right);
        RowsSaid(g.local_only ? "local" : "seat", {{"title", kTop + 4, kTitleSize}, {"line", kTop + 40, kBodySize}}, kTop, kTop + PanelH());
        return;
    }
    // the title row: Hosting, the NAT code (hyphenated), the version (DrawVersion)
    TextColour("Hosting", kLeft + 18, kTop + 4, dc::ui::ColorGold, alpha, kTitleSize);
    Text("NAT code", kLeft + 130, kTop + 9, alpha, kSmallSize);
    const char       *code = NetplayLobbyCode();
    const std::string code_shown = code[0] != '\0' ? CodeShow(code) : CodeWord();
    TextColour(code_shown, kLeft + 182, kTop + 7, dc::ui::ColorGold, alpha, kBodySize);
    // (the row as drawn, its letters hidden: one hyphen between two groups of letters, or the code as it came)
    RowSaid("code", code[0] != '\0' ? CodeShape(code_shown) : code_shown, kLeft + 182, kBodySize, right);
    LayoutPart("code", kLeft + 182, kTop + 7, 0, 0);

    // the cells
    int         wan_port = 0;
    const char *wan = NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp = NetUpnpOutside(upnp_port);
    const bool  ip_shown = g.ip_shown || TestEnvIs("DC_CONSENT_MUTATE", "ip_shown");
    std::string address;
    const char *kind = "address";
    if (g.lan_shown) {
        address = std::string(NetSocketLocalAddress()) + " : " + std::to_string(NetplayLobbyPort());
    } else if (!ip_shown) {
        address = "hidden";
        kind = "hidden";
    } else if (upnp[0] != '\0' && NetUpnpPublic()) {
        address = std::string(upnp) + " : " + std::to_string(upnp_port);
    } else if (wan[0] != '\0') {
        address = std::string(wan) + " : " + std::to_string(wan_port);
    } else {
        address = Seconds() > 10.0 ? "unknown" : "checking...";
        kind = Seconds() > 10.0 ? "unknown" : "checking";
    }
    COOP_LOCAL_FN(log) static std::string said;
    if (said != kind) {
        said = kind;
        std::fprintf(stderr, "lobby: header IP: %s\n", kind);
    }
    for (int i = 0; i < ConnCellCount(); i++) {
        const ConnCell &cell = kConnCells[i];
        const int       x = kLeft + 18 + cell.col * 252;
        const int       y = kTop + 25 + cell.row * 15;
        const bool      on = g.conn == i;
        const int       value_x = x + (cell.what == Conn::Friend ? 92 : 50);
        std::string     value = cell.what == Conn::Ip ? address : cell.what == Conn::Steam ? SteamValue() : FriendValue();
        if (on) {
            Fill(x - 6, y - 1, 246, 15, kDim, 0x30);
        }
        TextColour(cell.what == Conn::Ip && g.lan_shown ? "LAN" : cell.label, x, y + 1, on ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, kSmallSize);
        const float size = Fitting(value, value_x, x + 240, kSmallSize);
        if (cell.what == Conn::Steam) {
            const Invites now = SteamInvites();
            TextColour(value, value_x, y + 1, now == Invites::On || now == Invites::Paused ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, size);
        } else if (cell.what == Conn::Ip && std::strcmp(kind, "hidden") != 0) {
            TextColour(value, value_x, y + 1, dc::ui::ColorGold, alpha, size);
        } else {
            Text(value, value_x, y + 1, alpha, size);
        }
        RowSaid((std::string("panel ") + cell.label).c_str(), cell.what == Conn::Ip ? std::string("IP ") + kind : value, value_x, size, x + 240);
        LayoutPart(cell.label, x, y, 246, 15);
    }
    // the router's two lines, read only
    const Check port = PortCheck();
    const Check upnp_check = UpnpCheck();
    const auto  lines = RouterLines(port, upnp_check);
    const int   y = kTop + 25 + ConnRows() * 15;
    Text("ROUTER", kLeft + 18, y + 1, alpha, kSmallSize);
    const int   x1 = kLeft + 70;
    const float s1 = Fitting(lines.first, x1, x1 + 210, kSmallSize);
    Text(lines.first, x1, y + 1, alpha, s1);
    const int   x2 = x1 + WordWidth(lines.first, s1) + 14;
    const float s2 = Fitting(lines.second, x2, right, kSmallSize);
    TextRgb(lines.second, x2, y + 1, kDim, alpha, s2);
    RowsSaid("host", {{"title", kTop + 4, kTitleSize}, {"cells", kTop + 26, kSmallSize}, {"router", y + 1, std::min(s1, s2)}}, kTop, kTop + PanelH());
    RowSaid("router", lines.first, x1, s1, x1 + 210);
    RowSaid("friends", lines.second, x2, s2, right);
    LayoutPart("router", kLeft + 18, y, 0, 0);
}

// The friend's code window (Jep 11-21: no permanent row; a window of its own, opened from the panel): the code as typed or pasted,
// hyphenated for reading.
void DrawCodePopup(int alpha) {
    if (!g.code_open || ConnOld()) {
        return;
    }
    constexpr int kX = 170, kY = 150, kW = 300, kH = 96;
    Fill(-64, 0, 768, 480, kBlack, 0x30);
    MessageWindow(kX, kY, kW, kH, alpha);
    MenuTextureReload(0x1A);
    TextColour("FRIEND'S CODE", kX + 18, kY + 12, dc::ui::ColorGold, alpha, kBodySize);
    const std::string shown = CodeShow(g.code_text) + "_";
    TextColour(shown, kX + 18, kY + 34, dc::ui::ColorYellow, alpha, kTitleSize);
    Text("Type or paste (Ctrl+V) the code your friend sees", kX + 18, kY + 66, alpha, Fitting("Type or paste (Ctrl+V) the code your friend sees", kX + 18, kX + kW - 12, kSmallSize));
    RowSaid("popup", shown, kX + 18, kTitleSize, kX + kW - 12);
}

// coop-seatcard: a word's width as drawn (its letters' own: a Label never narrows them).
int WordWidth(const std::string &text, float scale) {
    dc::ui::Label label(text, dc::ui::ColorWhite, dc::ui::Alignment::Left, true, scale);
    return label.GetWidth();
}

struct CardWord {
    std::string text;
    int         x;
    float       scale;
};

// (DC_LOBBY_TEST_CARD_WORDS=1: each seat card's words as drawn, once a change: "lobby: seat card S: 'W' at X..X2 (size Z); ... card X..X2")
void CardWordsSaid(int s, const std::vector<CardWord> &words, int x) {
    static const bool on = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1");
    COOP_LOCAL_FN(log) static std::string said[kSeats];
    if (!on) {
        return;
    }
    std::string line;
    for (const CardWord &word : words) {
        char part[128];
        std::snprintf(part, sizeof part, "'%s' at %d..%d (size %.2f); ", word.text.c_str(), word.x, word.x + WordWidth(word.text, word.scale), word.scale);
        line += part;
    }
    line += "card " + std::to_string(x) + ".." + std::to_string(x + kColumn);
    if (said[s] != line) {
        said[s] = line;
        std::fprintf(stderr, "lobby: seat card %d: %s\n", s + 1, line.c_str());
    }
}

// coop-ingamelobby part 2: the lobby's screen shown in play (PlayingDraw); a seat's line as the in-game screen says it ("P2  A  (split
// screen)"), and the test hook's line for it (DC_LOBBY_TEST_SEAT_KINDS=1, once a change).
std::string SeatWhere(int s);

std::string SeatLine(int s) {
    const Seat &seat = g.seats[s];
    return "P" + std::to_string(s + 1) + "  " + (seat.name.empty() ? std::string("Player ") + std::to_string(s + 1) : seat.name) + "  (" + SeatWhere(s) + ")";
}

void SeatKindSaid(int s) {
    static const bool  on = TestEnvIs("DC_LOBBY_TEST_SEAT_KINDS", "1");
    COOP_LOCAL_FN(log) static std::string shown[kSeats];
    const std::string  line = SeatLine(s);
    if (on && shown[s] != line) {
        shown[s] = line;
        std::fprintf(stderr, "lobby: in-game: seat %d drawn as '%s' (player %d's copy)\n", s + 1, line.c_str(), coop::OwnPlayer().or_host().n());
    }
}

void SeatCardSaid(int s, const std::string &what); // (coop-cardframes, below)

constexpr int kSeatRim = 6; // (a seat box's bevelled edge: its words end before it)

void DrawSeat(int s, int alpha) {
    const Seat &seat = g.seats[s];
    const int   x = kLeft + s * kPitch;
    const int   a = alpha;

    Plate(x, kSeatY, kColumn, kSeatH, a);
    Badge(s, x + 8, kSeatY + 15, a);
    // Open, then Connected / press Start to join, then the player's profile (Jep's playtest, 2026-10-31). Every seat can be
    // joined (no "later": the link's capacity is the host's to grow, never the player's to see).
    if (!seat.present) {
        Text("Open", x + 32, kSeatY + 18, alpha * 3 / 4, kBodySize);
        return;
    }
    if (!seat.active && !PlayingShown()) { // (in play a present seat is a player in the game: its name and connection, below)
        Text("Connected", x + 32, kSeatY + 9, alpha, kBodySize);
        TextColour("press Start", x + 30, kSeatY + 28, dc::ui::ColorYellow, alpha, 0.46f);
        return;
    }
    if (seat.screen_ask) {
        // A player on this PC: which screen (on this PC only; its controller answers).
        // coop-seatcard (the developer 11-20): "Split Screen" and "Multiwindow", the pick in yellow, each at its letters' own width inside the
        // card (the largest of the card's sizes both fit at); no controller number (the developer: the P# badge and the seat's colour say who
        // is who; the controller's own mapping is unchanged). DC_LOBBY_MUTATE=seat_card_old (twin): "Controller N" over "Split" /
        // "Multi screen", as before (the controller's words ran past the card).
        if (Mutated("seat_card_old")) {
            Text("Controller " + std::to_string(seat.pad + 1), x + 28, kSeatY + 4, alpha, 0.56f);
            TextColour("Split", x + 28, kSeatY + 18, seat.screen_multi ? dc::ui::ColorWhite : dc::ui::ColorYellow, alpha, 0.56f);
            TextColour("Multi", x + 28, kSeatY + 32, seat.screen_multi ? dc::ui::ColorYellow : dc::ui::ColorWhite, alpha, 0.56f);
            Text("screen", x + 58, kSeatY + 25, alpha * 2 / 3, 0.56f);
            CardWordsSaid(s, {{"Controller " + std::to_string(seat.pad + 1), x + 28, 0.56f}, {"Split", x + 28, 0.56f}, {"Multi", x + 28, 0.56f}, {"screen", x + 58, 0.56f}}, x);
            return;
        }
        constexpr int kWordX = 28;
        float         size = 0.56f;
        for (const float tried : {0.56f, 0.52f, 0.48f}) {
            size = tried;
            if (WordWidth("Split Screen", tried) <= kColumn - kWordX - 3 && WordWidth("Multiwindow", tried) <= kColumn - kWordX - 3) {
                break;
            }
        }
        if (!Mutated("seat_words_edge")) { // (inside the plate's bevel, as the in-game words below)
            const int room = x + kColumn - kSeatRim;
            size = std::min(Fitting("Split Screen", x + kWordX, room, size), Fitting("Multiwindow", x + kWordX, room, size));
        }
        // (coop-v03pt2-g13: no pane left on this PC's window: Split Screen dim, as the lobby's closed seats)
        const bool split_room = SplitRoomFor(s);
        TextColour("Split Screen", x + kWordX, kSeatY + 9, seat.screen_multi ? dc::ui::ColorWhite : dc::ui::ColorYellow, split_room ? alpha : alpha / 3, size);
        TextColour("Multiwindow", x + kWordX, kSeatY + 27, seat.screen_multi ? dc::ui::ColorYellow : dc::ui::ColorWhite, alpha, size);
        CardWordsSaid(s, {{"Split Screen", x + kWordX, size}, {"Multiwindow", x + kWordX, size}}, x);
        return;
    }
    if (seat.awaiting_copy) {
        Text(SeatName(s), x + 28, kSeatY + 7, alpha, 0.56f);
        Text("window...", x + 28, kSeatY + 25, alpha, 0.56f);
        return;
    }
    if (seat.naming && !seat.leaving) {
        // The profile ask, on that player's own copy only (the host's copy for every player on this PC); others see
        // "naming..." (plan 4.10).
        if (s != g.me && !(seat.local && !g.guest)) {
            // Another copy's card as that copy shows it (coop-lobbyleave); "naming..." until its first message says.
            if (seat.shown.empty() && !seat.shown_typing) {
                Text("naming...", x + 28, kSeatY + 16, alpha, 0.56f);
            } else if (seat.shown_typing) {
                Text("Name:", x + 28, kSeatY + 7, alpha, 0.56f);
                TextColour(seat.shown + "_", x + 28, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
            } else {
                Text("Profile:", x + 28, kSeatY + 7, alpha, 0.56f);
                TextColour("< " + seat.shown + " >", x + 24, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
            }
            return;
        }
        if (seat.typing) {
            Text("Name:", x + 28, kSeatY + 7, alpha, 0.56f);
            TextColour(seat.entry + "_", x + 28, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
            return;
        }
        const std::vector<std::string> names = g.guest ? g.guest_profiles : FreeProfiles(s);
        const std::string              shown = seat.profile < (int) names.size() ? names[seat.profile] : "New";

        Text("Profile:", x + 28, kSeatY + 7, alpha, 0.56f);
        TextColour("< " + shown + " >", x + 24, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
        return;
    }
    if (seat.leaving) {
        // The leave question takes the whole card (Jep, 21:19Z).
        Text("Leave?", x + 28, kSeatY + 7, alpha, 0.56f);
        TextColour("Yes", x + 28, kSeatY + 25, seat.leave_yes ? dc::ui::ColorYellow : dc::ui::ColorWhite, seat.leave_yes ? alpha : alpha * 2 / 3, 0.56f);
        TextColour("No", x + 58, kSeatY + 25, seat.leave_yes ? dc::ui::ColorWhite : dc::ui::ColorYellow, seat.leave_yes ? alpha * 2 / 3 : alpha, 0.56f);
        return;
    }
    if (PlayingShown()) {
        SeatKindSaid(s);
        Text(SeatName(s), x + 28, kSeatY + 7, alpha, kBodySize);
        const std::string where = SeatWhere(s);
        // coop-lobbycards5 (the README clips, 12-03: "split screen" ran onto the box's edge): inside the plate's bevel, kSeatRim.
        // DC_LOBBY_MUTATE=seat_words_edge (twin): up to its edge, as before.
        float size = kSmallSize;
        if (!Mutated("seat_words_edge")) {
            size = Fitting(where, x + 28, x + kColumn - kSeatRim, kSmallSize);
        } else {
            for (const float tried : {kSmallSize, 0.48f, 0.44f}) {
                size = tried;
                if (WordWidth(where, tried) <= kColumn - 28 - 3) {
                    break;
                }
            }
        }
        TextRgb(where, x + 28, kSeatY + 27, kSeatColour[s], alpha, size);
        CardWordsSaid(s, {{SeatName(s), x + 28, kBodySize}, {where, x + 28, size}}, x);
        return;
    }
    Text(SeatName(s), x + 32, kSeatY + 9, alpha, kBodySize);
    if (seat.pick >= 0) {
        // coop-cardframes: the card below says "Locked in"; the seat card says it no more (twin card_frames_old: both, as before)
        if (Mutated("card_frames_old")) {
            TextRgb("LOCKED IN", x + 32, kSeatY + 27, kSeatColour[s], alpha, kSmallSize);
            SeatCardSaid(s, "'LOCKED IN'");
        } else {
            SeatCardSaid(s, "");
        }
    } else {
        Text("choosing", x + 32, kSeatY + 27, alpha * 3 / 4, kSmallSize);
    }
}

// The slots (Jep, 2026-11-01 17:16Z): board s is seat s's own, showing the member its player has on it (Left / Right change
// who), never all six at once. A slot's state: the member not yet in the story a silhouette, a member another seat has
// locked darkened, else bright in full colour; locked, the same brightness with the model run by its player (plan 4.9).
// The card is drawn in game every frame, so a change of state eases (CardShade) instead of snapping. A seat not present
// or not lit has an empty slot.
enum class Card { Selected, Darkened, Silhouette };

const char *CardName(Card card) {
    return card == Card::Selected ? "bright" : card == Card::Darkened ? "darkened" : "a silhouette";
}

// The member slot s shows, -1 none (an empty seat, or one not lit yet).
int SlotMember(int s) {
    const Seat &seat = g.seats[s];

    if (!seat.present || !seat.active) {
        return -1;
    }
    return seat.pick >= 0 ? seat.pick : seat.hover;
}

Card CardOf(int s) {
    const int member = SlotMember(s);
    const int by = LockedBy(member);

    if (!IsUsable(member)) {
        return Card::Silhouette;
    }
    return by >= 0 && by != s ? Card::Darkened : Card::Selected;
}

// The coop-lobbymodels SetShade switch (defined with it in coop_lobby_models.hpp).
#ifndef DC_LOBBY_MODELS_SHADE
#define DC_LOBBY_MODELS_SHADE 0
#endif

// This frame's brightness of slot s's card (kCardDark .. 1), eased a fifth of the way to its state's each frame (about a
// quarter second). DC_LOBBY_MUTATE=cards_flat (l-lobby -Case slots' twin): every card at full brightness. Logged once per
// change of member or state ("lobby: slot N <member> <state>"), and once more when the ease settles.
constexpr float kCardDark = 0.45f;

float CardShade(int s) {
    const int   member = SlotMember(s);
    const Card  card = CardOf(s);
    const float target = card == Card::Selected || Mutated("cards_flat") ? 1.0f : kCardDark;
    float      &shade = g.card_shade[s];
    const bool  locked = g.seats[s].pick == member;
    const int   key = (member * 4 + (int) card) * 2 + (locked ? 1 : 0); // (a lock is a new state too: its line says so)

    if (g.card_state[s] != key) {
        g.card_state[s] = key;
        g.card_since[s] = g.frames;
        g.card_settled[s] = false;
        std::fprintf(stderr, "lobby: slot %d %s %s%s\n", s + 1, kMembers[member], CardName(card), locked ? " (locked in)" : "");
    }
    shade += (target - shade) * 0.2f;
    if (std::abs(target - shade) < 0.01f) {
        shade = target;
        if (!g.card_settled[s]) {
            g.card_settled[s] = true;
            std::fprintf(stderr, "lobby: slot %d settled at %.2f after %d frames\n", s + 1, shade, g.frames - g.card_since[s]);
        }
    }
    return shade;
}

void DrawSlotFace(int s, int member, int alpha, bool step);

// One slot's board: its face, then its state's darkness over the whole card (plate, well, model and words alike). step: the
// first slot this frame to show its member (a second draws the model as it stands).
void DrawSlot(int s, int alpha, bool step) {
    const int member = SlotMember(s);
    const int x = kLeft + s * kPitch;

    if (member < 0) {
        // An empty seat: the board dimmed, its well empty.
        const dc::ui::Rect well(x + kWellInset, kBoardY + kWellTop, kColumn - 2 * kWellInset, kWellH);

        if (g.card_state[s] != -2) {
            g.card_state[s] = -2;
            g.card_shade[s] = kCardDark;
            std::fprintf(stderr, "lobby: slot %d empty\n", s + 1);
        }
        Plate(x, kBoardY, kColumn, kBoardH, alpha / 2);
        dc::ui::TrackerWindow::DrawIndentation(well, true, alpha / 2);
        Text(g.seats[s].present ? (PlayingShown() ? "playing" : "press Start") : "Open", x + kColumn / 2, kBoardY + kWellTop + kWellH + 12, alpha / 2, kBodySize,
             dc::ui::Alignment::Center);
        return;
    }
    const float shade = CardShade(s);

#if DC_LOBBY_MODELS && DC_LOBBY_MODELS_SHADE
    // The model takes the card's brightness itself (its lights scaled, set before each draw: two slots may show one member
    // at two brightnesses), so the wash below leaves its well alone: the plate, its frames and words only.
    lobbymodels::SetShade(member, shade);
    constexpr bool kWashWell = false;
#else
    constexpr bool kWashWell = true;
#endif
    DrawSlotFace(s, member, alpha, step);
    if (shade < 1.0f) {
        const int a = (int) ((1.0f - shade) * (float) alpha);

        if (kWashWell) {
            Fill(x - 1, kBoardY - 1, kColumn + 2, kBoardH + 2, {0, 0, 0}, a);
        } else {
            // Round the well: above it, below it, and its two sides.
            const int wx = x + kWellInset;
            const int ww = kColumn - 2 * kWellInset;
            const int wy = kBoardY + kWellTop;

            Fill(x - 1, kBoardY - 1, kColumn + 2, kWellTop + 1, {0, 0, 0}, a);
            Fill(x - 1, wy + kWellH, kColumn + 2, kBoardH - kWellTop - kWellH + 1, {0, 0, 0}, a);
            Fill(x - 1, wy, wx - x + 1, kWellH, {0, 0, 0}, a);
            Fill(wx + ww, wy, x + kColumn + 1 - (wx + ww), kWellH, {0, 0, 0}, a);
        }
    }
}

extern int g_play_opens; // (below)

// (DC_LOBBY_TEST_CARD_WORDS=1: a locked card's frame and words, and its seat card's second line, once a change on one lobby screen: an
// in-game lobby says them again, as a split window's opens on view 0's copy, whose pre-game lobby said the same words: coop-pt4lobbyshape)
bool CardWordsChanged(std::string (&said)[kSeats], int &said_open, int s, const std::string &what) {
    if (said_open != g_play_opens) {
        said_open = g_play_opens;
        for (std::string &words : said) {
            words.clear();
        }
    }
    if (said[s] == what) {
        return false;
    }
    said[s] = what;
    return true;
}

void SlotSaid(int s, int member, const std::string &what) {
    static const bool  on = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1");
    COOP_LOCAL_FN(log) static std::string said[kSeats];
    COOP_LOCAL_FN(log) static int         said_open = 0;
    if (on && CardWordsChanged(said, said_open, s, what)) {
        std::fprintf(stderr, "lobby: slot card %d (%s, locked): %s\n", s + 1, kMembers[member], what.c_str());
    }
}

void SeatCardSaid(int s, const std::string &what) {
    static const bool  on = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1");
    COOP_LOCAL_FN(log) static std::string said[kSeats];
    COOP_LOCAL_FN(log) static int         said_open = 0;
    if (on && CardWordsChanged(said, said_open, s, "locked:" + what)) {
        std::fprintf(stderr, "lobby: seat card %d locked line: [%s]\n", s + 1, what.c_str());
    }
}

void DrawSlotFace(int s, int member, int alpha, bool step) {
    const Seat &seat = g.seats[s];
    const int   x = kLeft + s * kPitch;
    const bool  usable = IsUsable(member);
    const int   by = LockedBy(member);
    const int   a = usable ? alpha : alpha / 2;
    const int   cx = x + kColumn / 2;
    const bool  choosing = seat.pick < 0 && !seat.naming && !seat.leaving;
    const dc::ui::Rect well(x + kWellInset, kBoardY + kWellTop, kColumn - 2 * kWellInset, kWellH);

    Plate(x, kBoardY, kColumn, kBoardH, a);
    TextColour(kMembers[member], cx, kBoardY + 7, usable ? dc::ui::ColorGold : dc::ui::ColorWhite, a, kTitleSize, dc::ui::Alignment::Center);
    // The well: recessed into the board, then a soft light from above over its floor (no black hole). The indentation's own
    // dark floor (three near-black fills) goes under the light, not over it.
    dc::ui::TrackerWindow::DrawIndentation(well, true, a);
    if (usable) {
        // (the card's darkness on the well's light too, when the model takes it itself and the wash leaves the well)
        const float  k = DC_LOBBY_MODELS && DC_LOBBY_MODELS_SHADE ? g.card_shade[s] : 1.0f;
        const auto   c = [k](int v) { return (unsigned char) std::clamp((int) ((float) v * k), 0, 255); };
        spRGBA       top = {c(58), c(70), c(96), (unsigned char) std::clamp(alpha, 0, 128)};
        spRGBA       bottom = {c(14), c(17), c(28), (unsigned char) std::clamp(alpha, 0, 128)};

        set2DSpriteC4(GetVif1Packet(), CRect_i_(well.x + 2, well.y + 2, well.w - 4, well.h - 4), &top, &top, &bottom, &bottom);
    }

#if DC_LOBBY_MODELS
    // coop-ingamelobby stage 2: in play where the models could not open (no room: said why), the member's portrait in the well
    // (DC_LOBBY_MUTATE=play_portraits_off, the fallback's twin: an empty well, as before)
    if (PlayingShown() && !lobbymodels::Loaded(member) && !Mutated("play_portraits_off")) {
        const int size = std::min(well.w - 8, 56);
        CoopDrawHudFaceFaded(member, well.x + (well.w - size) / 2, well.y + (well.h - size) / 2, size, a);
        if (COOP_LOCAL_FN(log) static bool said[kSeats] = {}; !said[s]) {
            said[s] = true;
            std::fprintf(stderr, "lobby: in-game: slot %d shows %s's portrait (no model)\n", s + 1, kMembers[member]);
        }
    }
    // (its rect in the title's 640 x 448 menu space; drawn over the board and its well, in the void; a member not yet in the
    // story drawn as its silhouette, set by the member, the same in every slot)
    // (coop-lobbycarousel: every member stands in each slot's ring, so each one's silhouette is set, not the slot's alone)
    for (int m = 0; m < kSeats; m++) {
        lobbymodels::SetSilhouette(m, !IsUsable(m));
    }
    if (s == 0) {
        g_ghost.well = {static_cast<float>(well.x), static_cast<float>(well.y), static_cast<float>(well.w), static_cast<float>(well.h)};
    }
    g_between.well[s] = {static_cast<float>(well.x), static_cast<float>(well.y), static_cast<float>(well.w), static_cast<float>(well.h)};
    g_between.drawn[s] = true; // (coop-pt6roulette test hook DC_LOBBY_TEST_BETWEEN)
    if (!GhostHides()) { // (coop-pt3models test hook DC_LOBBY_TEST_GHOST: none drawn from its frame)
        lobbymodels::Draw(member, (float) well.x, (float) (well.y - (SCREEN_HEIGHT - 448) / 2), (float) well.w, (float) well.h, alpha, step, s);
    }
#else
    (void) step;
#endif
    // coop-cardframes (the developer, 11-20): no player-colour frame round the card (a player can't change slots any more, so it said
    // nothing; the seat card above has the badge). DC_LOBBY_MUTATE=card_frames_old (twin): the seat's colour round its slot, as before.
    // (nor the 1 px dark outline the coloured frame stood in: an open card never had it)
    const bool old_card = Mutated("card_frames_old");
    if (old_card) {
        Frame(x - 1, kBoardY - 1, kColumn + 2, kBoardH + 2, 1, {16, 20, 32}, alpha);
        Frame(x, kBoardY, kColumn, kBoardH, seat.pick >= 0 ? 4 : 2, kSeatColour[s], seat.pick >= 0 ? alpha : alpha * 3 / 4);
    }
    // Left / Right change who is in the slot: the game's own arrows, either side of the name while choosing.
    if (choosing && seat.active) {
        Text("<", x + 7, kBoardY + 9, alpha * 3 / 4, kBodySize);
        Text(">", x + kColumn - 13, kBoardY + 9, alpha * 3 / 4, kBodySize);
    }

    const int text_y = kBoardY + kWellTop + kWellH + 7;

    if (!usable) {
        // Not yet in the story: "Locked" on the card (Jep, 2026-10-31), under its silhouette.
        Text("Locked", cx, text_y + 5, alpha * 2 / 3, kBodySize, dc::ui::Alignment::Center);
        return;
    }
    if (seat.pick == member) {
        // coop-cardframes: "Locked in", once (the developer: no "P1 runs it"; the seat card above no longer says it too)
        if (old_card) {
            TextRgb("LOCKED IN", cx, text_y - 3, kSeatColour[s], alpha, kSmallSize, dc::ui::Alignment::Center);
            Text("P" + std::to_string(s + 1) + " runs it", cx, text_y + 14, alpha * 3 / 4, kSmallSize, dc::ui::Alignment::Center);
            SlotSaid(s, member, "frame outline and seat colour; 'LOCKED IN'; 'P" + std::to_string(s + 1) + " runs it'");
        } else {
            TextColour("Locked in", cx, text_y + 5, dc::ui::ColorGold, alpha, kBodySize, dc::ui::Alignment::Center);
            SlotSaid(s, member, "frame none; 'Locked in'");
        }
        return;
    }
    if (by >= 0) {
        // Another seat's: whose, in its colour.
        TextRgb("P" + std::to_string(by + 1) + " has it", cx, text_y + 5, kSeatColour[by], alpha, kBodySize, dc::ui::Alignment::Center);
        return;
    }
    Text(seat.naming ? "naming..." : "free", cx, text_y + 5, alpha * 3 / 4, kBodySize, dc::ui::Alignment::Center);
}

// The game's hand (the title's icon01), beside this PC's choosing player's own slot.
void DrawHand(int alpha) {
    const Seat &seat = g.seats[g.me];

    if (!seat.present || !seat.active || seat.naming || seat.pick >= 0 || seat.leaving || seat.hover < 0 || g.focus != Focus::Boards || g.conn >= 0 || g.code_open ||
        g.want >= 0) {
        return;
    }
    RECT rect = {0, 0, 32, 32};

    setbilinear(0);
    DrawObjectVibe(kLeft + g.me * kPitch - 22, kBoardY + kWellTop + kWellH / 2 - 16, TexManager.GetTexture("icon01", -1), rect, 128, alpha);
    setbilinear(1);
}

// coop-lobbyglyphs (Jep 11-29, Jep's lobby.webm: "SELECT"/"START" far too big, over the line's words and out of the box): the hint
// box's button pictures. A token drawn as text takes its art's own width, and without Chronicle's pad art (input.glyphs "original",
// or no glyphs\ folder) that is retail's font art: Select and Start there (GaijiDataTbl -0x300/-0x2FF, gameutil.cpp) are a bar AND
// the word, 110 x 22 (8 cells), five times a round button's 22 x 22, so centred in the 30-wide cell they covered the words and left
// the box. Every picture now goes in one round button's square (kGlyphSlot, the 22 x 22 the font gives Circle): the player's pad art
// when Chronicle has it (input.glyphs "new", the pad in use or the one forced: glyphs::Find), drawn and sized as the game's text
// draws it (GlyphDrawSlot); without it, Select and Start take the PS3 pad's plain bar and arrow (Chronicle's glyphs\ps3: the PS2
// art's shapes without the word, sized like the round ones), the rest retail's own (22 x 22, as before). The words start after the
// picture. DC_LOBBY_MUTATE=glyph_cell (twin): the token drawn as text, centred in the cell, as before.
constexpr int kGlyph = 30;     // the picture's cell: every word starts at the same x (a wider key's after it)
constexpr int kGlyphSlot = 22; // a round button's square in the message font

struct HintBox {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

bool HintButton(const std::string &name, glyphs::Button &out) {
    COOP_LOCAL_FN(cache) static const std::pair<const char *, glyphs::Button> kButtons[] = {
        {"select",      glyphs::Button::Select    },
        {"start",       glyphs::Button::Start     },
        {"circle",      glyphs::Button::Circle    },
        {"cross",       glyphs::Button::Cross     },
        {"triangle",    glyphs::Button::Triangle  },
        {"square",      glyphs::Button::Square    },
        {"dpad",        glyphs::Button::Dpad      },
        {"dpad-updown", glyphs::Button::DpadUpDown},
        {"dpad-sides",  glyphs::Button::DpadSides },
        {"L1",          glyphs::Button::L1        },
        {"R1",          glyphs::Button::R1        },
        {"L2",          glyphs::Button::L2        },
        {"R2",          glyphs::Button::R2        },
    };
    for (const auto &[token, button] : kButtons) {
        if (name == token) {
            out = button;
            return true;
        }
    }
    return false;
}

// Where GlyphDrawSlot (text/glyph_draw.cpp, grow 0: a symbol in text) puts an image in a slot: a round button 0.84 of the slot's
// height by kReference (a key 0.92 by its own height), no wider than 0.96 of the slot (a key 1.7), centred.
HintBox SymbolBox(const glyphs::Image &image, const HintBox &slot) {
    const float scale = static_cast<float>(slot.h) * (image.key ? 0.92f : 0.84f) / (image.key ? image.height : glyphs::kReference);
    const float reach = static_cast<float>(slot.w) * (image.key ? 1.7f : 0.96f);
    float       w = image.width * scale;
    float       h = image.height * scale;
    if (w > reach) {
        h *= reach / w;
        w = reach;
    }
    return {slot.x + static_cast<int>(std::lround((static_cast<float>(slot.w) - w) / 2)),
            slot.y + static_cast<int>(std::lround((static_cast<float>(slot.h) - h) / 2)), static_cast<int>(std::lround(w)),
            static_cast<int>(std::lround(h))};
}

// An image of a named style (not the setting's) in its box, as GlyphDrawSlot draws one (no shadow: the font's art beside it has none).
void DrawSymbol(const glyphs::Image &image, const HintBox &box, int alpha) {
    const auto                       a = static_cast<u_char>(std::min(alpha, 0x80));
    const float                      x0 = static_cast<float>(box.x);
    const float                      y0 = static_cast<float>(box.y);
    const float                      x1 = x0 + static_cast<float>(box.w);
    const float                      y1 = y0 + static_cast<float>(box.h);
    const std::vector<gfx::Vertex2D> quad = {
        dc::render::draw2d::Vertex(x0, y0, 0.0f, image.u0, image.v0, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(x1, y0, 0.0f, image.u1, image.v0, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(x1, y1, 0.0f, image.u1, image.v1, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(x0, y1, 0.0f, image.u0, image.v1, 0x80, 0x80, 0x80, a),
    };
    dc::text::textwipe::Draw2D(gfx::Primitive::Quads, quad, image.binding, dc::render::draw2d::SpriteState());
    dc::render::draw2d::RestoreTestZbuf();
}

// Draws a hint's "{name}" in its cell (cell_x, on the row's middle); its drawn box.
HintBox HintGlyph(const std::string &token, int cell_x, int mid, int alpha) {
    const std::string name = token.size() > 2 ? token.substr(1, token.size() - 2) : std::string();
    const HintBox     slot{cell_x + (kGlyph - kGlyphSlot) / 2, mid - kGlyphSlot / 2, kGlyphSlot, kGlyphSlot};
    glyphs::Button    button{};
    glyphs::Image     image;

    if (!Mutated("glyph_cell") && HintButton(name, button)) {
        if (glyphs::Find(button, image)) {
            dc::text::GlyphDrawSlot(button, CRect_i_(slot.x, slot.y, slot.w, slot.h), alpha);
            return SymbolBox(image, slot);
        }
        if ((button == glyphs::Button::Select || button == glyphs::Button::Start) && glyphs::FindNamed("ps3", name.c_str(), image)) {
            const HintBox box = SymbolBox(image, slot);
            DrawSymbol(image, box, alpha);
            return box;
        }
    }
    // Retail's font art at its own size (a round one 22 x 22), centred in the cell on the row's middle; one wider than the cell (no
    // glyphs\ at all: a broken install) from the cell's left, so it stays in the box and the words follow it.
    dc::ui::Label label(token, dc::ui::ColorWhite, dc::ui::Alignment::Center, true, 1.0f);
    const int     w = label.GetWidth();
    const int     left = Mutated("glyph_cell") || w <= kGlyph ? cell_x + kGlyph / 2 - w / 2 : cell_x;

    label.Draw(left + w / 2, mid - 11, alpha);
    return {left, mid - kGlyphSlot / 2, w, kGlyphSlot};
}

void DrawHints(int alpha) {
    // Test hook DC_LOBBY_TEST_GLYPHS=original: Button Symbols "Original" (input.glyphs) from the lobby's first frame, as a player sets it in
    // Options (the row's case where the token draws retail's font art).
    if (COOP_LOCAL_FN(own) static bool set = false; !set) {
        set = true;
        if (TestEnvIs("DC_LOBBY_TEST_GLYPHS", "original")) {
            dc::platform::Config config = dc::platform::ConfigGet();
            config.glyphs_new = false;
            ConfigChange(config);
        }
    }
    MessageWindow(kHintX, kHintY, kHintW, kHintH, alpha);
    MenuTextureReload(0x1A);

    // One button a line, two columns of up to four rows on a fixed grid inside the window (Jep, 2026-10-31: the bottom row
    // was off its line and the words ran out of the box). No LAN address hint (Square still shows it).
    std::string lines[8];
    int         n = 0;

    if (g.code_open) {
        lines[n++] = "{dpad-updown} Letter";
        lines[n++] = "{dpad-sides} Add / delete";
        lines[n++] = Mutated("status_old") ? "{cross} Punch" : "{cross} Connect";
        lines[n++] = "{circle} Cancel";
    } else if (!g.seats[g.me].active) {
        lines[n++] = "{start} Take your seat";
    } else if (g.seats[g.me].naming && g.seats[g.me].typing) {
        lines[n++] = "{cross} Done (or Enter)";
        lines[n++] = "{circle} Back";
        lines[n++] = "{dpad-updown} Letter (or type)";
        lines[n++] = "{dpad-sides} Add / delete";
    } else if (g.seats[g.me].naming) {
        lines[n++] = "{dpad-sides} Pick a profile";
        lines[n++] = "{cross} Use it (New: make one)";
        lines[n++] = "{circle} Leave";
    } else if (g.seats[g.me].pick >= 0) {
        // Locked in: unlock, move and attack only (Jep, 2026-10-31); the host's Start begins.
        lines[n++] = "{circle} Unlock";
        lines[n++] = "{dpad} Move";
        lines[n++] = "{cross} Attack";
        if (!g.guest) {
            lines[n++] = "{start} Start the game";
        }
        if (!g.guest && !g.local_only) {
            lines[n++] = g.ip_shown ? "{R1} Hide my IP" : "{R1} Show my IP"; // coop-consent
        }
    } else {
        lines[n++] = "{cross} Lock in";
        lines[n++] = "{circle} Unlock / leave";
        lines[n++] = "{dpad-sides} Choose";
        lines[n++] = "{square} Profile";
        if (Local() == LocalShape::Combined || g.local_only) {
            lines[n++] = "{start} New player";
        }
        // The host's own: the friend's NAT code, Steam (coop-lobbysteam).
        if (!g.local_only && !g.guest) {
            lines[n++] = "{triangle} Friend's NAT code";
            lines[n++] = Mutated("status_old") ? (NetSteamListening() ? "{select} Steam off" : "{select} Listen on Steam")
                         : SteamInvites() == Invites::Off ? "{select} Steam invites on" : "{select} Steam invites off";
            RowSaid("hint-select", lines[n - 1].substr(lines[n - 1].find('}') + 2), 0, kBodySize, 1 << 20);
            lines[n++] = g.ip_shown ? "{R1} Hide my IP" : "{R1} Show my IP"; // coop-consent
        }
    }
    if (!ConnOld()) {
        // coop-connpanel: the panel has the network (Triangle); its cursor, the code window and in play their own lines
        std::string kept[8];
        int         k = 0;
        if (g.code_open) {
            kept[k++] = "{dpad-updown} Letter";
            kept[k++] = "{dpad-sides} Add / delete";
            kept[k++] = "{cross} Connect";
            kept[k++] = "{circle} Cancel";
        } else if (g.conn >= 0) {
            kept[k++] = "{dpad} Move";
            kept[k++] = "{cross} " + ConnAct(kConnCells[g.conn].what);
            kept[k++] = "{circle} Back";
            if (!FriendRow()) {
                kept[k++] = "{select} Friend's code";
            }
        } else if (g.on_layout) {
            kept[k++] = "{dpad-sides} Layout";
            kept[k++] = "{circle} Back";
        } else if (PlayingShown()) {
            // in play: the host plays his member (no lock or profile to change here); a free controller's Start takes a seat
            if (!g.guest && !NetplayLinkUp() && !coop::LinkPlayer().joiner() && !SplitView() && !g.seats[1].present) {
                kept[k++] = "{start} New player";
            }
            if (ConnPanel()) {
                kept[k++] = "{triangle} Connection";
                if (!FriendRow()) {
                    kept[k++] = "{select} Friend's code";
                }
            }
            if (LayoutOffered()) {
                kept[k++] = "{dpad-updown} Layout";
            }
            kept[k++] = "{circle} Close";
        } else {
            for (int i = 0; i < n; i++) {
                if (lines[i].rfind("{triangle}", 0) != 0 && lines[i].rfind("{select}", 0) != 0 && lines[i].rfind("{R1}", 0) != 0) {
                    kept[k++] = lines[i];
                }
            }
            if (ConnPanel() && k < 8) {
                kept[k++] = "{triangle} Connection";
            }
            if (ConnPanel() && !FriendRow() && k < 8) {
                kept[k++] = "{select} Friend's code";
            }
        }
        for (int i = 0; i < 8; i++) {
            lines[i] = i < k ? kept[i] : std::string();
        }
        n = k;
        std::string all;
        for (int i = 0; i < n; i++) {
            all += lines[i] + "; ";
        }
        RowSaid(PlayingShown() ? "hints in-game" : "hints", all, 0, kBodySize, 1 << 20);
    }
    LayoutPart("hints", kHintX, kHintY, kHintW, kHintH);
    constexpr int kRow = 22;
    const int     column = (kHintW - 36) / 2;
    std::string   said;

    for (int i = 0; i < n; i++) {
        // The button's picture in its cell on the row's middle (HintGlyph), then its words in the scaled lettering on the same
        // middle, after the picture.
        const std::size_t close = lines[i].find('}');
        const int         x = kHintX + 18 + (i / 4) * column;
        const int         mid = kHintY + 22 + (i % 4) * kRow;
        const std::string token = lines[i].substr(0, close + 1);
        HintBox art;
        {
            CoopPerfTimedPart part("a lobby hint's picture"); // coop-firstopen
            art = HintGlyph(token, x, mid, alpha);
        }
        const int words = std::max(x + kGlyph, art.x + art.w + 2);
        {
            CoopPerfTimedPart part("a lobby hint's words"); // coop-firstopen
            Text(lines[i].substr(close + 2), words, mid - 8, alpha, kBodySize);
        }
        said += token + " " + std::to_string(art.x) + "," + std::to_string(art.y) + " " + std::to_string(art.w) + "x" + std::to_string(art.h) +
                " words " + std::to_string(words) + " row " + std::to_string(mid - kRow / 2) + "+" + std::to_string(kRow) + "; ";
    }
    // The pictures' drawn boxes, once a change (the row's numbers: test_lobbyglyphs).
    COOP_LOCAL_FN(log) static std::string last;
    if (said != last) {
        last = said;
        std::fprintf(stderr, "lobby: hint glyphs (box %d,%d %dx%d, style '%s'): %s\n", kHintX, kHintY, kHintW, kHintH,
                     glyphs::CurrentStyle().c_str(), said.c_str());
    }
}

void DrawNote(int alpha) {
    MessageWindow(kNoteX, kNoteY, kNoteW, kNoteH, alpha);
    MenuTextureReload(0x1A);

    // A guest's own line: its seat and pick.
    if (g.guest) {
        const Seat &me = g.seats[g.me];

        const std::string line = "Your seat: " + std::to_string(g.me + 1) + "   " + (me.pick >= 0 ? std::string(kMembers[me.pick]) + ", locked" : g.want >= 0 ? "locking..." : "choosing");

        Text(line, kNoteX + 20, kNoteY + 12, alpha, 0.62f);
        RowSaid("your-seat", line, kNoteX + 20, 0.62f, kNoteX + kNoteW - 8);
    }
    LayoutPart("note", kNoteX, kNoteY, kNoteW, kNoteH);
    // The host's two checks (plan 4.3), with the hand when the host is on them (Up from the boards; Cross explains).
    if (!g.local_only && !g.guest && ConnOld()) {
        const Check port = PortCheck();
        const Check upnp = UpnpCheck();
        const int   port_x = kNoteX + 20;
        const int   upnp_x = kNoteX + 142;

        // (shown, not chosen: Jep, 2026-10-31)
        // coop-lobbystatus: each word short enough for its room (the UPnP row's "already forwarded" ran past the window), plain
        // (PortWord, UpnpWord); the twin status_old: the log's words, as before.
        if (Mutated("status_old") || Mutated("connection_rows")) {
            // (the twins: the two short rows, the log's words or this branch's first words)
            const std::string port_row = "Port: " + (Mutated("status_old") ? port.row : PortWord(port));
            const std::string upnp_row = "UPnP: " + (Mutated("status_old") ? upnp.row : UpnpWord(upnp));
            Text(port_row, port_x, kNoteY + 12, alpha, 0.62f);
            Text(upnp_row, upnp_x, kNoteY + 12, alpha, 0.62f);
            RowSaid("port", port_row, port_x, 0.62f, upnp_x - 6);
            RowSaid("upnp", upnp_row, upnp_x, 0.62f, kNoteX + kNoteW - 8);
        } else {
            // layout A: two lines, each at the largest small size that fits the window; the news line stays third
            const auto lines = ConnectionLines(port, upnp);
            const int  room = kNoteX + kNoteW - 8;
            const auto fit = [&](const std::string &text) {
                float size = kSmallSize;
                for (const float tried : {kSmallSize, 0.48f, 0.44f}) {
                    size = tried;
                    if (port_x + WordWidth(text, tried) <= room) {
                        break;
                    }
                }
                return size;
            };
            const float s1 = fit(lines.first), s2 = fit(lines.second);
            Text(lines.first, port_x, kNoteY + 6, alpha, s1);
            TextRgb(lines.second, port_x, kNoteY + 21, kDim, alpha, s2);
            RowSaid("router", lines.first, port_x, s1, room);
            RowSaid("friends", lines.second, port_x, s2, room);
        }
    }

    // coop-friendrow: the friend's code taken and how its join goes (the dropped row's words), above the news, once one is taken
    if (ConnPanel() && !FriendRow()) {
        const std::string value = FriendValue();
        if (!value.empty()) {
            const std::string line = "Friend's code  " + value;
            const float       size = Fitting(line, kNoteX + 20, kNoteX + kNoteW - 8, kSmallSize);
            Text(line, kNoteX + 20, kNoteY + 12, alpha, size);
            RowSaid("friend", line, kNoteX + 20, size, kNoteX + kNoteW - 8);
        }
    }
    // Only news here (who joined, left, was refused): each seat card already says choosing or locked (Jep, 2026-10-31).
    const bool lines_a = !g.local_only && !g.guest && !Mutated("status_old") && !Mutated("connection_rows") && ConnOld();
    // coop-pt6c-lobbyseat: the news in its box's room, as the friend's row (Jep's 6c frame: a refusal's words ran 54 past the box's edge).
    // DC_LOBBY_MUTATE=note_unfitted (twin): one size and the refusal's old words, past the box, as before.
    const float note_size = lines_a ? kSmallSize : 0.62f;
    const float note_fit = Mutated("note_unfitted") ? note_size : Fitting(g.note, kNoteX + 20, kNoteX + kNoteW - 8, note_size);
    TextColour(g.note, kNoteX + 20, kNoteY + (lines_a ? 38 : ConnOld() ? 34 : 34), dc::ui::ColorYellow, alpha, note_fit);
    RowSaid("note", g.note, kNoteX + 20, note_fit, kNoteX + kNoteW - 8);

    // coop-lobbycards5 (the README clips, 12-03: a joined PC's split screen offered Layout and never showed which one): the layout is its
    // window's own, so a guest's lobby shows it as the host's does. DC_LOBBY_MUTATE=guest_layout_hidden (twin): the host's alone, as before.
    if (g.guest && (!PlayingShown() || Mutated("guest_layout_hidden"))) {
        return; // (START is the host's)
    }
    if (PlayingShown()) {
        // coop-connpanel: in play the game is running: where START stands, CLOSE (Circle), and a split screen's layout beside it
        if (!g.guest) {
            dc::ui::BevelButton::Draw(dc::ui::Rect(kNoteX, kPillY, 120, 28), "CLOSE", dc::ui::ButtonStyle::Thick(dc::ui::ButtonPreset::StoneGreen, 0x38), alpha * 2 / 3);
            LayoutPart("pill", kNoteX, kPillY, 120, 28);
        }
        if (LayoutOffered()) {
            int players[kSplitMaxViews] = {};
            SplitPanePlayers(players);
            const std::string layout = "Layout < " + LayoutName(SplitLayoutNow(), players) + " >";
            if (g.on_layout) {
                Fill(kNoteX + 126, kPillY + 4, 110, 18, kDim, 0x30);
            }
            TextColour(layout, kNoteX + 132, kPillY + 8, g.on_layout ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, Fitting(layout, kNoteX + 132, 640 - 8, kSmallSize));
            RowSaid("layout", layout, kNoteX + 132, kSmallSize, 640 - 8);
        }
        return;
    }
    LayoutPart("pill", kNoteX, kPillY, 120, 28);
    // START, lit only when every seat present is locked (plan 4.4); Start on the pad presses it.
    const bool lit = EveryoneLocked();

    // Lit: the game's gold button, breathing a little; unlit: the same button greyed down.
    const int pulse = lit ? (int) (10.0f * (1.0f + std::sin(g.frames * 0.08f))) : 0;

    dc::ui::BevelButton::Draw(dc::ui::Rect(kNoteX, kPillY, 120, 28), "START",
                          dc::ui::ButtonStyle::Thick(lit ? dc::ui::ButtonPreset::AmberGold : dc::ui::ButtonPreset::StoneGreen, lit ? 0x70 + pulse : 0x38),
                          lit ? alpha : alpha * 2 / 3);
    Text(lit ? "Everyone is locked in" : "All must lock in", kNoteX + 132, kPillY + 8, lit ? alpha : alpha * 2 / 3, kSmallSize);
    RowSaid("start", lit ? "Everyone is locked in" : "All must lock in", kNoteX + 132, kSmallSize, 640 - 8);
}

} // namespace

LocalShape Local() {
    COOP_LOCAL_FN(log) static int        said = -1;
    const char       *env = std::getenv("DC_LOBBY_LOCAL");
    const std::string set = env != nullptr ? env : dc::platform::ConfigGet().lobby_local;
    const LocalShape  shape = set == "separate" ? LocalShape::Separate : LocalShape::Combined;

    if (said != (int) shape) {
        said = (int) shape;
        std::fprintf(stderr, "lobby: local players %s (%s)\n", LocalName(shape), env != nullptr ? "DC_LOBBY_LOCAL" : "game.lobby_local");
    }
    return shape;
}

const char *LocalName(LocalShape shape) {
    return shape == LocalShape::Separate ? "separate" : "combined";
}

void Pend(bool pend, bool local_only) {
    if (g.pending != pend || g.local_only != local_only) {
        std::fprintf(stderr, "lobby: %s%s\n", pend ? "pending after the save's pick" : "not pending", pend && local_only ? " (local only)" : "");
    }
    g.pending = pend;
    g.local_only = pend && local_only;
}

bool Pending() {
    return g.pending;
}

void Open(bool new_game) {
    const bool local_only = g.local_only;
    const bool pending = g.pending;

    coop::ProfileBagsSeatsClear(); // (a new lobby: its players are named at its start)
    g = State{};
    g.pending = pending;
    g.local_only = local_only;
    g.new_game = new_game;
    g.party = new_game || UserStatus == nullptr ? 1 : std::clamp<int>(UserStatus->party_size, 1, kSeats);
    coop::DebugLoansReset("lobby", new_game || UserStatus == nullptr ? 0 : UserStatus->cur_chara, new_game ? nullptr : UserStatus); // coop-debugunlock: a start's loans are its own
    // Test hook (DC_LOBBY_TEST_PARTY=N, a look's only): the party as if N members had joined (Ruby's card is the 4th).
    if (const int party = TestEnvInt("DC_LOBBY_TEST_PARTY", 0); party > 0) {
        g.party = std::clamp(party, 1, kSeats);
        std::fprintf(stderr, "lobby: test party %d\n", g.party);
    }
    g.phase = Phase::FadeIn;
    CFade.value = 0;

    // The message windows' parts, read in the background (LoadTextures takes them once read).
    u_long128 *data = MenuCalcBufAlignment((u_long128 *) read_buffer);
    StartReadBG();
    g.tex_loading = LoadFileBGMenuData(const_cast<char *>("option.pac"), data) > 0;
    if (!g.tex_loading) {
        std::fprintf(stderr, "lobby: option.pac not read: no message windows\n");
    }

    std::fprintf(stderr, "lobby: open (%s, party %d, usable %d%s, local players %s%s)\n", new_game ? "new game" : "slot loaded", g.party, Usable(),
                 CoopDebugLoans() ? " (debug mode lends every member)" : "", LocalName(Local()), local_only ? ", local only" : "");
    g.opened = std::chrono::steady_clock::now();
    // coop-consent: the outside IP as its player left it (hidden until shown once). DC_CONSENT_MUTATE=ip_forget: never kept.
    g.ip_shown = !TestEnvIs("DC_CONSENT_MUTATE", "ip_forget") && dc::platform::ConfigGet().lobby_show_ip;
    if (!local_only) {
        std::fprintf(stderr, "lobby: outside IP %s (game.lobby_show_ip)\n", g.ip_shown ? "shown" : "hidden");
    }
    g.host_pad = NetplayActivePad();
    std::fprintf(stderr, "lobby: the host's seat plays controller %d\n", g.host_pad + 1);
    if (!g.guest) {
        NetplayLobbyPinPad(g.host_pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        g.pad_last[pad] = InputGetPad(pad).buttons; // (the press that opened the lobby is not a Start to join)
    }
    // The host always listens (plan 4.6): the port and UPnP rows, and a friend may join later; a local-only lobby for its own
    // windows' copies alone (no outside address, no router asked).
    NetplayLobbyListen(!local_only);
    // Test hook (DC_LOBBY_TEST_FRIEND_CODE=code): the host's friend's NAT code taken as if typed in its entry.
    // coop-reds1109 (mp-natwait-port-answer red): taken as the socket opens, not at the fade-in's end. The socket reads from
    // the moment it listens, so a friend's datagram that came in the ~1 s fade-in was from an address this copy had not yet
    // sent to and proved the port open (rightly: nothing had punched yet); the row's "A punches before it hears of B" rested
    // on which copy booted first. Now the first punch (NetplayLobbyFriendCode) goes out before the socket's first read.
    // DC_NETPLAY_MUTATE=friend_code_late (mp-natwait-port-answer~late): taken at the fade-in's end, as before.
    if (const char *code = TestEnv("DC_LOBBY_TEST_FRIEND_CODE");
        code != nullptr && !local_only && !g.guest && !NetplayMutated("friend_code_late") && NetplayLobbyFriendCode(code)) {
        g.friend_code = code;
        g.friend_at = std::chrono::steady_clock::now();
        std::fprintf(stderr, "lobby: friend's code %s taken: punching (test)\n", code);
    }
    TakeSeat(0, true, Identity());
    OpenModels();
}

bool Active() {
    return g.phase != Phase::Closed;
}

Result Step() {
    if (!Active()) {
        return Result::Closed;
    }
    g.frames++;
    LoadTextures();
    if (g.note_frames > 0 && --g.note_frames == 0) {
        g.note.clear();
    }

    switch (g.phase) {
        case Phase::FadeIn:
            if (CFade.In()) {
                g.phase = Phase::Run;
                g.shown_at = std::chrono::steady_clock::now();
                g.press_at = g.pad_press_at = g.shown_at;
                g.press_frame = g.pad_press_frame = g.frames;
                if (const char *code = TestEnv("DC_LOBBY_TEST_FRIEND_CODE");
                    code != nullptr && !g.guest && NetplayMutated("friend_code_late") && NetplayLobbyFriendCode(code)) {
                    g.friend_code = code;
                    g.friend_at = g.shown_at;
                    std::fprintf(stderr, "lobby: friend's code %s taken: punching (test)\n", code);
                }
                std::fprintf(stderr, "lobby: shown (frame %d)\n", g.frames);
                NetplayTestInputMark("lobby"); // (a test's held --input script goes on: DC_TEST_INPUT_HOLD)
            }
            break;
        case Phase::Run:
            // (a face another seat locks under this seat's slot stays shown there, darkened, until its player moves on:
            // the slot says it is taken, CardOf; before the slots the hand moved off by itself)
            // Test hook (DC_LOBBY_TEST_AUTOSTART=1, for rows that host through the title and test what comes after the
            // lobby): the host's seat takes the profile "Host", locks the face under its hand and starts at once, alone
            // (no guest is seated). Logged "lobby: test autostart".
            // (after the scripted presses, DC_LOBBY_TEST_PRESS, so a row can press Select or the like first)
            // DC_LOBBY_TEST_LOCAL_SEAT=N with it: controller N's Start first (seat 2 on this PC, Multi screen, profile
            // "Player 2", locked on the next free member), so its window opens at the start with controller N handed over.
            TestPresses();
            // coop-seatcard test hook (DC_LOBBY_TEST_SEAT_ASK=N): controller N takes seat 2 and its card asks Split Screen / Multiwindow,
            // left open (DC_LOBBY_TEST_SEAT_ASK_MULTI=1: its hand on Multiwindow).
            if (static const int ask_pad = TestEnvInt("DC_LOBBY_TEST_SEAT_ASK", 0) - 1;
                ask_pad >= 0 && !g.guest && g.phase == Phase::Run && g.presses_done && !g.seats[1].present && ask_pad != g.host_pad) {
                TakeLocalSeat(1, ask_pad);
                g.seats[1].screen_multi = TestEnvIs("DC_LOBBY_TEST_SEAT_ASK_MULTI", "1");
                std::fprintf(stderr, "lobby: test: controller %d took seat 2, its card asks which screen\n", ask_pad + 1);
            }
            if (static const bool autostart = TestEnvIs("DC_LOBBY_TEST_AUTOSTART", "1"); autostart && !g.guest && g.phase == Phase::Run && g.presses_done) {
                Seat     &host = g.seats[0];
                const int local_pad = TestEnvInt("DC_LOBBY_TEST_LOCAL_SEAT", 0) - 1;

                if (local_pad >= 0 && local_pad != g.host_pad && !g.seats[1].present) {
                    TakeLocalSeat(1, local_pad);
                    Name(1, "Player 2");
                    // coop-splitscreen: DC_LOBBY_TEST_LOCAL_SPLIT=1: the seat picks Split screen, as its Cross on the card does
                    if (TestEnvIs("DC_LOBBY_TEST_LOCAL_SPLIT", "1")) {
                        g.seats[1].screen_multi = false;
                        PickScreen(1);
                    } else {
                        g.seats[1].screen_ask = false;
                    }
                    std::fprintf(stderr, "lobby: test autostart: controller %d took seat 2 (%s screen)\n", local_pad + 1,
                                 g.seats[1].screen_multi ? "multi" : "split");
                }
                if (host.naming) {
                    Name(0, "Host");
                }
                if (host.pick < 0) {
                    std::fprintf(stderr, "lobby: test autostart\n");
                    Lock(0);
                }
                if (host.pick >= 0 && g.seats[1].present && g.seats[1].local && g.seats[1].pick < 0) {
                    Lock(1);
                }
                if (EveryoneLocked()) {
                    TryStart();
                }
            }
            if (g.phase != Phase::Run) {
                break;
            }
            SayChecks();
            if (!g.guest) {
                StepLocalPads(); // (the other controllers; the host's own walks the screen below)
            } else {
                StepGuestPad();
                StepGuestLocalPads(); // (coop-sixseats: this joining PC's other controllers)
            }
            DriveOthers();
            if (g_dialog.IsOpen()) {
                g_dialog.HandleInput();
                if (!g_dialog.IsOpen()) {
                    std::fprintf(stderr, "lobby: dialog closed\n");
                }
            } else if (g.guest) {
                const Pad pad = OwnPad();

                if (pad.Down(PAD_SELECT)) {
                    std::fprintf(stderr, "lobby: select ignored on a guest\n");
                }
                if (!g.seats[g.me].active) {
                    // Not lit until its player presses Start on their controller (which also gives this copy that pad).
                    if (pad.Down(PAD_START)) {
                        SoundPick();
                        g.seats[g.me].active = true;
                        std::fprintf(stderr, "lobby: seat %d pressed Start: lit\n", g.me + 1);
                        Send(kRequest);
                    }
                } else if (g.want < 0 || g.seats[g.me].pick >= 0) {
                    StepSeat(g.me, pad);
                }
            } else {
                // The host's own seat: its own controller (and the keyboard), never another local player's presses.
                const Pad   pad = OwnPad();
                const Seat &host = g.seats[0];

                if (!ConnOld() && !host.typing && !host.naming && !host.leaving && !OtherTyping(0) && StepConnection(pad, host.pick >= 0)) {
                    // (coop-connpanel: the Connection panel, its friend's code window)
                } else if (!ConnOld() && g.code_open) {
                    StepCodeEntry(pad);
                } else if (!ConnOld()) {
                    if (pad.Down(PAD_START) && !host.leaving && !host.naming) {
                        TryStart();
                    } else {
                        StepSeat(0, pad);
                    }
                } else if (g.code_open) {
                    StepCodeEntry(pad);
                } else if (!g.local_only && pad.Down(PAD_R1) && !host.typing) {
                    ToggleIp(); // coop-consent
                } else if (!g.local_only && pad.Down(PAD_SELECT) && host.pick < 0) {
                    // (locked in, only Circle, the stick and Cross do anything, and the host's Start: Jep, 2026-10-31)
                    SteamSelect();
                } else if (!g.local_only && pad.Down(PAD_TRIANGLE) && !host.leaving && !host.typing && !OtherTyping(0) && host.pick < 0) {
                    // (one typist at a time: not while this seat types its profile's name)
                    SoundPick();
                    g.code_open = true;
                    g.code_text = g.friend_code;
                    g.code_letter = 0;
                    std::fprintf(stderr, "lobby: friend's code entry opened\n");
                } else if (pad.Down(PAD_START) && !host.leaving && !host.naming) {
                    TryStart();
                } else {
                    StepSeat(0, pad);
                }
            }
            break;
        case Phase::FadeOut:
            if (CFade.Out()) {
                const Result result = g.leaving;

#if DC_LOBBY_MODELS
                lobbymodels::Close();
#endif
                g.phase = Phase::Closed;
                g.pending = result == Result::Start ? false : g.pending;
                if (result == Result::Start && !g.guest) {
                    // Each profile remembers the member it played (a returning player's hand starts there).
                    for (const Seat &seat : g.seats) {
                        if (Profile *profile = seat.present ? ProfileNamed(seat.name) : nullptr) {
                            profile->last = seat.pick;
                        }
                    }
                    WriteProfiles();
                    int guest = -1;

                    for (int s = 1; s < kSeats && guest < 0; s++) {
                        guest = g.seats[s].present ? g.seats[s].pick : -1;
                    }
                    CoopPartyLobbyPicks(g.seats[0].pick, guest, g.new_game);
                    // Each player's bag is their profile's (Jep, 2026-11-01 23:57Z).
                    std::string guest_name;

                    for (int s = 1; s < kSeats && guest_name.empty(); s++) {
                        guest_name = g.seats[s].present ? SeatName(s) : std::string();
                    }
                    coop::ProfileBagsStart({SeatName(0), guest_name}, g.new_game);
                    // Test hook (DC_LOBBY_TEST_RELOAD_SLOT=N): slot N read again right after the start, as a load made then (Jep's
                    // pack 7 session, 2026-11-03: his load after the start put the slot's old bags back).
                    if (const int reload = TestEnvInt("DC_LOBBY_TEST_RELOAD_SLOT", -1); reload >= 0 && !g.new_game) {
                        // coop-worldkeys (DC_LOBBY_TEST_SAVE_FIRST=1): the slot written first, as the save screen does, so the
                        // reload reads back what this start saved (the ring in coop-p2.dat).
                        if (TestEnvIs("DC_LOBBY_TEST_SAVE_FIRST", "1")) {
                            std::fprintf(stderr, "lobby: test save of slot %d before the reload: %s\n", reload, SaveSlotWriteNumbered(reload, nullptr) ? "written" : "not written");
                        }
                        std::fprintf(stderr, "lobby: test reload of slot %d after the start: %s\n", reload, SaveSlotReadNumbered(reload) ? "read" : "not read");
                        coop::ProfileBagsSay("after the test reload");
                    }
                    HandOffLocalSeats();
                }
                // coop-padpick (Jep, 2026-11-12): a start where no other seat is a player on this PC hands no controller to
                // anyone, so the host is a lone player again and plays every controller (netplay.cpp PadsLone); with
                // one, each keeps its own. DC_LOBBY_MUTATE=lone_pin_kept (the twin): the host's pin kept, as before.
                bool local_seat = false;

                for (int s = 1; s < kSeats; s++) {
                    local_seat = local_seat || (g.seats[s].present && g.seats[s].local);
                }
                if (result == Result::Start && !g.guest && !local_seat && !Mutated("lone_pin_kept")) {
                    std::fprintf(stderr, "lobby: no other seat on this PC: the host plays every controller\n");
                    NetplayLobbyPinPad(-1);
                } else if (result != Result::Start && !g.guest) {
                    NetplayLobbyPinPad(-1);
                }
                std::fprintf(stderr, "lobby: %s\n", result == Result::Start ? "faded out: the game starts" : "faded out: back to the menu");
                // Test hook (DC_LOBBY_TEST_START_FILE=<file>): the start's go file once its fade is over, for a mock that
                // waits on it (DC_MOCK_STEAM_LOBBY_GO): Steam's lobby opens only after the whole start.
                if (const char *file = result == Result::Start ? TestEnv("DC_LOBBY_TEST_START_FILE") : nullptr) {
                    std::ofstream(file) << "start\n";
                }
                return result;
            }
            break;
        case Phase::Closed:
            break;
    }
    return Result::Running;
}

static void SetScreenshotAlpha(const char *alpha) {
#ifdef _WIN32
    _putenv_s("DC_SCREENSHOT_ALPHA", alpha);
#else
    if (*alpha != '\0') {
        setenv("DC_SCREENSHOT_ALPHA", alpha, 1);
    } else {
        unsetenv("DC_SCREENSHOT_ALPHA");
    }
#endif
}

static void TestBetweenAfterFrame() {
    BetweenTest &t = g_between;
    if (t.from < 0) {
        const char *spec = TestEnv("DC_LOBBY_TEST_BETWEEN");
        if (spec == nullptr || std::sscanf(spec, "%d:%d", &t.from, &t.to) != 2) {
            t.from = t.to = 1 << 30;
        }
    }
    const int k = g_ghost.frame;
    if (k < t.from - 1 || k > t.to) {
        t.last.clear();
        return;
    }
    std::vector<uint8_t> now, mid;
    uint32_t             w = 0, h = 0, mw = 0, mh = 0;
    if (!gfx::ReadbackFrame(now, w, h)) {
        t.last.clear();
        return;
    }
    if (t.last.size() == now.size() && k >= t.from) {
        SetScreenshotAlpha("0.5");
        const bool between = dc::app::GameScreenshot(mid, mw, mh);
        SetScreenshotAlpha("");
        if (between && mw == w && mh == h && mid.size() == now.size()) {
            const gfx::LogicalRect vis = gfx::VisibleLogicalRect(gfx::kMainTarget);
            const auto px = [&](float x) { return std::clamp(static_cast<int>((x - vis.x) / vis.w * static_cast<float>(w)), 0, static_cast<int>(w)); };
            const auto py = [&](float y) { return std::clamp(static_cast<int>((y - vis.y) / vis.h * static_cast<float>(h)), 0, static_cast<int>(h)); };
            for (int s = 0; s < kSeats; s++) {
                if (!t.drawn[s]) {
                    continue;
                }
                const gfx::LogicalRect &r = t.well[s];
                const int               x0 = px(r.x), x1 = px(r.x + r.w), y0 = py(r.y), y1 = py(r.y + r.h);
                const int               reach = std::max(1, static_cast<int>(6.0f * static_cast<float>(w) / vis.w)); // (6 of 640 across)
                const int               step = std::max(1, reach / 4);
                long                    off = 0;
                for (int y = y0; y < y1; y++) {
                    for (int x = x0; x < x1; x++) {
                        const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 4;
                        bool              near = false; // (a pixel of either tick about it, the same colour: a model moved, not one come from nowhere)
                        for (int dy = -reach; dy <= reach && !near; dy += step) {
                            for (int dx = -reach; dx <= reach && !near; dx += step) {
                                const int yy = std::clamp(y + dy, y0, y1 - 1), xx = std::clamp(x + dx, x0, x1 - 1);
                                const std::size_t j = (static_cast<std::size_t>(yy) * w + xx) * 4;
                                for (const std::vector<uint8_t> *tick : {&t.last, &now}) {
                                    int d = 0;
                                    for (int c = 0; c < 3; c++) {
                                        d = std::max(d, std::abs(mid[i + c] - (*tick)[j + c]));
                                    }
                                    near = near || d <= 48;
                                }
                            }
                        }
                        off += near ? 0 : 1;
                    }
                }
                std::fprintf(stderr, "lobby: test: between frame %d seat %d: %ld pixels off both ticks\n", k, s + 1, off);
            }
        }
    }
    t.last = std::move(now);
}

void TestGhostAfterFrame() {
    TestBetweenAfterFrame(); // (coop-pt6roulette's hook, after each frame too)
    GhostTest &t = g_ghost;
    const int  k = t.frame - GhostAt(); // (-1: the last frame drawn with them, 0: the first without, 20: settled)
    if (GhostAt() < 0 || (k != -1 && k != 0 && k != 20)) {
        return;
    }
    std::vector<uint8_t> rgba;
    uint32_t             w = 0, h = 0;
    if (!gfx::ReadbackFrame(rgba, w, h)) {
        return;
    }
    if (k == -1) {
        t.shown = std::move(rgba);
        return;
    }
    if (k == 0) {
        t.gone = std::move(rgba);
        return;
    }
    const gfx::LogicalRect vis = gfx::VisibleLogicalRect(gfx::kMainTarget);
    const auto px = [&](float x) { return std::clamp(static_cast<int>((x - vis.x) / vis.w * static_cast<float>(w)), 0, static_cast<int>(w)); };
    const auto py = [&](float y) { return std::clamp(static_cast<int>((y - vis.y) / vis.h * static_cast<float>(h)), 0, static_cast<int>(h)); };
    double     moved = 0.0, left = 0.0;
    long       pixels = 0;
    if (t.shown.size() == rgba.size() && t.gone.size() == rgba.size()) {
        for (int y = py(t.well.y); y < py(t.well.y + t.well.h); y++) {
            for (int x = px(t.well.x); x < px(t.well.x + t.well.w); x++) {
                const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 4;
                int               change = 0, still = 0;
                for (int c = 0; c < 3; c++) {
                    change += std::abs(t.shown[i + c] - rgba[i + c]);
                    still += std::abs(t.gone[i + c] - rgba[i + c]);
                }
                if (std::max({std::abs(t.shown[i] - rgba[i]), std::abs(t.shown[i + 1] - rgba[i + 1]), std::abs(t.shown[i + 2] - rgba[i + 2])}) > 48) {
                    moved += change;
                    left += still;
                    pixels++;
                }
            }
        }
    }
    std::fprintf(stderr, "lobby: test: ghost %.3f of the models a frame after they went (%ld pixels)\n", moved > 0.0 ? left / moved : -1.0, pixels);
}

// coop-pt3models (Jep's v0.3 playtest 3, 12-01: "a lot of visual artifacting in the models", worst on Goro's card and on a lock-in):
// the title ends each frame with retail's feedback (TitlePortFeedback(35): the frame shown last, laid over the whole frame at 35 of
// 128), and the lobby was drawn before it, so every card kept 27% of its model's last frame: a moving model (a pan, a lock's blend, the
// flourish) trailed copies of itself. The feedback is the title backdrop's own; the lobby lays it here, under itself, from the backdrop
// as it stood before last frame's lobby (its first frame: the frame shown last, which had no lobby), and the title's is skipped.
// DC_LOBBY_MUTATE=feedback_over (twin): the feedback laid over the lobby from the frame shown last, as the title's was.
static void Feedback(int alpha, bool under) {
    COOP_LOCAL_FN(own) static bool held = false; // (the backdrop of the frame before, taken by this: the lobby drawn on it)
    constexpr const char *kBackdrop = "lobby backdrop frame";
    gfx::TextureHandle    from = held && under ? gfx::FindNamedRenderTarget(kBackdrop) : gfx::kPreviousFrame;
    if (from == gfx::kNullTexture) {
        from = gfx::kPreviousFrame;
    }
    const auto                       a = static_cast<u_char>(std::clamp(alpha, 0, 0x80));
    const gfx::TextureBinding        binding{.texture = from, .ignore_alpha = true};
    const std::vector<gfx::Vertex2D> quad = {
        dc::render::draw2d::Vertex(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(640.0f, 0.0f, 0.0f, 640.0f, 0.0f, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(640.0f, 480.0f, 0.0f, 640.0f, 480.0f, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(0.0f, 480.0f, 0.0f, 0.0f, 480.0f, 0x80, 0x80, 0x80, a),
    };
    gfx::Draw2D(gfx::Primitive::Quads, quad, binding, dc::render::draw2d::SpriteState());
    dc::render::draw2d::RestoreTestZbuf();
    const gfx::TextureHandle to = under ? gfx::NamedRenderTarget(kBackdrop, 640, 480, false, false, true) : gfx::kNullTexture;
    held = to != gfx::kNullTexture && gfx::SnapshotFrame(to);
}

static void DrawLobby();

void TitleRowDrawn(int row) {
    if (Active() || g_demo_wells) {
        g_title_rows.push_back(row);
    }
}

void TitleHandDrawn(int x, int y) {
    if (g_demo_wells) {
        g_title_hand.emplace_back(x, y, 32, 32);
    }
}

void DemoWellsDrawn() {
    if (g_demo_wells) {
        WellsSaid(true);
    }
    g_demo_wells = true;
}

void Draw() {
    if (!Active()) {
        return;
    }
    const bool over = Mutated("feedback_over");
    if (!over) {
        Feedback(35, true);
    }
    DrawLobby();
    if (over) {
        Feedback(35, false);
    }
}

static void DrawLobby() {
    const int alpha = CFade.Get(128);
    g_ghost.frame += g.phase == Phase::Run ? 1 : 0; // (coop-pt3models test hook DC_LOBBY_TEST_GHOST)
    std::fill(std::begin(g_between.drawn), std::end(g_between.drawn), false); // (coop-pt6roulette's: the wells drawn this frame)

    setbilinear(1);
    // The title's art dimmed behind the lobby, so its boards stand out.
    Fill(-64, 0, 768, 480, kBlack, alpha * 3 / 8);
    DrawHeader(alpha);
    for (int s = 0; s < kSeats; s++) {
        DrawSeat(s, alpha);
    }
    // Each seat's slot; a member shown in two slots steps once (the first).
    bool stepped[kSeats] = {};

    for (int s = 0; s < kSeats; s++) {
        const int member = SlotMember(s);
        const bool step = member >= 0 && !stepped[member];

        if (member >= 0) {
            stepped[member] = true;
        }
        DrawSlot(s, alpha, step);
    }
    DrawHints(alpha);
    DrawNote(alpha);
    DrawHand(alpha);
    DrawCodePopup(alpha);
    WellsSaid(); // (coop-lobbycards2 test hook DC_LOBBY_TEST_WELLS)
    for (int s = 0; s < kSeats; s++) {
        LayoutPart("seat" + std::to_string(s + 1), kLeft + s * kPitch, kSeatY, kColumn, kSeatH);
    }
    LayoutSaid("pre-game");
    if (g_dialog.IsOpen()) {
        g_dialog.Draw(alpha);
    }

    // Test hook (DC_LOBBY_TEST_SHOT=PATH): a frame of the lobby written to PATH (in-process), once: its 90th shown frame, or
    // with DC_LOBBY_TEST_SHOT_WHEN=mixed (Jep, 2026-10-31: show both views) the 60th frame (the lock's ease done) on which
    // seat 1 is locked and seat 2 is present and still choosing.
    static const char *const shot = TestEnv("DC_LOBBY_TEST_SHOT");
    // DC_LOBBY_TEST_SHOT_WHEN=darkened (l-lobby -Case slots): the 40th frame (its ease settled) on which seat 1 is locked and
    // seat 2's slot shows seat 1's member, darkened.
    static const bool        mixed = TestEnvIs("DC_LOBBY_TEST_SHOT_WHEN", "mixed");
    static const bool        darkened = TestEnvIs("DC_LOBBY_TEST_SHOT_WHEN", "darkened");

    if (shot != nullptr && g.phase == Phase::Run && g.shot_frames >= 0) {
        const bool both = g.seats[0].present && g.seats[0].pick >= 0 && g.seats[1].present && g.seats[1].active && g.seats[1].pick < 0 && !g.seats[1].naming;
        const bool now = darkened ? both && g.seats[1].hover == g.seats[0].pick : !mixed || both;
        const bool held = mixed || darkened;

        g.shot_frames = now ? g.shot_frames + 1 : (held ? 0 : g.shot_frames);
        if (g.shot_frames == (darkened ? 40 : mixed ? 60 : 90)) {
            NetplayTestShot(shot);
            g.shot_frames = -1;
            std::fprintf(stderr, "lobby: test shot written to %s%s\n", shot,
                         darkened ? " (seat 1 locked, seat 2's slot on its member)" : mixed ? " (seat 1 locked, seat 2 choosing)" : "");
        }
    }
}

int LateJoin(std::uint64_t identity, int player) {
    ReadProfiles();
    // The seat this identity had (the lobby's table lives on after the start), else the first open seat in the link.
    // coop-soak3seat (the 3-copy soak's seeds 20261124001/015, 11-24): a joiner whose player number the link knows takes seat player - 1,
    // as the lobby aims it (AimSeat: seat s at peer s - 1): before, it took the first open seat, so player 3 linked while player 2's seat
    // was open (player 2 linked by no lobby: a test's, or seat 2 left open) sat in seat 2. Its "member it holds" then read player 2's
    // record (coop::Member(seat)), its pick came back as Toan though player 1 held him (SELF-TEST FAIL players 1 and 3 both hold member
    // 0), and the copies parted. DC_LOBBY_MUTATE=late_join_first_seat (twin): the first open seat, as before.
    int seat = -1;
    const int own = player >= 2 && player <= kSeats && player - 1 < LinkSeats() && !Mutated("late_join_first_seat") ? player - 1 : -1;

    if (own >= 0 && (!g.seats[own].present || g.seats[own].identity == identity)) {
        seat = own;
    }
    for (int s = 1; s < kSeats && seat < 0; s++) {
        seat = g.seats[s].present && g.seats[s].identity == identity ? s : -1;
    }
    const bool had = seat >= 0 && g.seats[seat].present && g.seats[seat].identity == identity;

    for (int s = 1; s < LinkSeats() && seat < 0; s++) {
        seat = !g.seats[s].present ? s : -1;
    }
    if (seat < 0) {
        std::fprintf(stderr, "lobby: late join: no seat for %016llx\n", (unsigned long long) identity);
        return -1;
    }
    // In use: another present seat's member, and the host's own (the save's player member when it never had a lobby).
    const int was = had ? g.seats[seat].pick : -1;
    int       member = -1;

    // coop-tram (Jep's 0.1.6 playtest: P2 became Toan when P1 took the back floor's tram): a seat coming back (every merge of the
    // copies links again) plays the member its player holds now, the members' own record (coop_members), not its lobby pick again
    // (Jep's member rules: the lobby is the start only; a trade, a swap or a forced member sticks). Before, the pick came back
    // whenever it was free of the lobby's seats and was not the game's player (in a town always Toan): P1 had traded for her Xiao,
    // the merge gave her Xiao again, both held Xiao, and her copy's change to her member was refused at the tram's split
    // (MemberFree): her copy played on as Toan. DC_LOBBY_MUTATE=back_lobby_pick (twin): the lobby pick again, as before.
    // coop-soak3seat: a joiner in its own player's seat (seat == own) is that player back too: its member record is its own.
    if (const int holds = (had || (seat == own && !Mutated("late_join_first_seat"))) && !Mutated("back_lobby_pick") ? coop::Member(seat) : -1; holds >= 0) {
        bool other = false;

        for (int p = 0; p < coop::kMaxPlayers; p++) {
            other = other || (p != seat && coop::Member(p) == holds);
        }
        if (!other) {
            member = holds;
            std::fprintf(stderr, "lobby: late join: seat %d plays its member %d (%s) again, as its player holds it (its lobby pick %d)\n", seat + 1, holds,
                         kMembers[holds], was);
        }
    }
    // coop-soak3seat: and a member another player holds (the members' own record, every player's: coop::MemberFree, as every plain pick
    // asks it) is not free either, as a lobby seat's lock is not: a host or a player with no lobby seat holds its member all the same.
    const auto held = [&](int m) { return !Mutated("late_join_first_seat") && !coop::MemberFree(seat, m, coop::MemberWhy::kPick); };
    // coop-pickfix: the joiner counts among the players before its member is chosen (Usable(): a third player makes three members usable).
    // Before, its seat was marked present only after: a third joiner in a Toan + Xiao story found both held, "nobody free", and no pick.
    // DC_LOBBY_MUTATE=late_join_uncounted (twin): marked after, as before.
    if (!Mutated("late_join_uncounted")) {
        g.seats[seat].present = true;
    }

    // coop-mainred-trade (test_town's two player-3 apart-trade rows, red since coop-g2toan2): a test's DC_COOP_TOWN_MEMBER (player p plays member
    // n in town) is the joiner's pick, as a lobby card's pick of n is, so the members' word is n on every copy. It set the town body alone
    // (TownWalkerMember): the word stayed the first free member (Xiao), and since g2toan2 a copy apart offers its word in a trade across zones
    // (ApartOwnMember: ShownMember), so player 3 drawn as Goro offered Xiao. DC_LOBBY_MUTATE=join_pick_town_body_only (twin): the body alone, as before.
    if (const int test = Mutated("join_pick_town_body_only") ? -1 : coop::TownMemberHook(seat + 1); member < 0 && test >= 0 && Free(test, seat) && !held(test)) {
        member = test;
        std::fprintf(stderr, "lobby: late join: test: seat %d's pick is its town member %d (%s), DC_COOP_TOWN_MEMBER\n", seat + 1, test, kMembers[test]);
    }
    if (member < 0 && was >= 0 && Free(was, seat) && !held(was) && (UserStatus == nullptr || was != UserStatus->cur_chara)) {
        member = was;
    }
    for (int m = 0; m < Usable() && member < 0; m++) {
        member = Free(m, seat) && !held(m) && (UserStatus == nullptr || m != UserStatus->cur_chara) ? m : -1;
    }
    Seat &taken = g.seats[seat];

    taken.present = true;
    taken.identity = identity;
    taken.pick = member;
    if (const Profile *profile = ProfileOf(identity); profile != nullptr && taken.name.empty()) {
        taken.name = profile->name;
    }
    std::fprintf(stderr, "lobby: late join: seat %d (%s) %s as %s%s\n", seat + 1, SeatName(seat).c_str(), had ? "is back" : "joined",
                 member >= 0 ? kMembers[member] : "nobody free", was >= 0 && member != was ? " (its member was in use)" : "");
    // coop-joinlobby: the join's member and profile, for the catch-up's last blob (both copies give them at the lockstep:
    // JoinPickTake). DC_LOBBY_MUTATE=join_pick_ignored (twin): not carried, player 2 plays on as the host had her.
    g_join_pick_set = member >= 0 && !Mutated("join_pick_ignored");
    g_join_pick_member = member;
    g_join_pick_name = taken.name;
    if (Mutated("join_pick_ignored")) {
        std::fprintf(stderr, "lobby: late join: the pick is not carried (DC_LOBBY_MUTATE=join_pick_ignored)\n");
    }
    return member;
}

bool Listening() {
    return Active() && !g.guest;
}

bool JoinedAtStart() {
    return NetplayLobbyJoining() && g_join_go && !g_join_carded;
}

bool JoinHoldsHello() {
    // (coop-reds1109 test hook DC_LOBBY_TEST_STALE_TABLE: held after the card closed until NetTick fed its stale table)
    if (g_join_carded && !g_stale_fed && NetplayLobbyJoining() && TestEnvIs("DC_LOBBY_TEST_STALE_TABLE", "1")) {
        return true;
    }
    if (!NetplayLobbyJoining() || g_join_go) {
        return false;
    }
    // A joining copy already in a town or a dungeon (a test's straight-into-a-town copy: l-lobby-handed's twin,
    // p2_blank_town) can never open the card (its table waits for the title), so its Hellos go as before the card;
    // holding them there left the pair unlinked for good. DC_LOBBY_MUTATE=hold_in_world (twin): held there too.
    if (mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON || mode == GAME_MODE_LOADER) {
        COOP_LOCAL_FN(log) static bool said = false;
        const bool  held = Mutated("hold_in_world");

        if (!said) {
            said = true;
            std::fprintf(stderr, "lobby: this copy joins from a world of its own (mode %d): %s\n", (int) mode,
                         held ? "held (DC_LOBBY_MUTATE=hold_in_world)" : "no card, its Hellos go");
        }
        return held;
    }
    return true;
}

bool JoinPickTake(int &member, std::string &name) {
    const bool set = g_join_pick_set;

    member = g_join_pick_member;
    name = g_join_pick_name;
    g_join_pick_set = false;
    return set;
}

// coop-playseatfree: the host's game frees player p's seat (seat p, 0 up p - 1): `gone` (its link called it gone: kept for its owner to take
// back while free) or refused (its copy cannot play here: freed outright). Its player's word in the notices: said once. DC_LOBBY_MUTATE=
// gone_seat_kept (twin): the seat stays as it was, as before.
void SeatFreed(int player, bool gone, const char *why) {
    const int s = player - 1;

    if (!g.playing || s < 1 || s >= kSeats || !g.seats[s].present || g.seats[s].local || Mutated("gone_seat_kept")) {
        return;
    }
    g_gone_seats[s] = gone ? g.seats[s] : Seat{};
    std::fprintf(stderr, "lobby: seat %d (%s) freed: %s%s\n", s + 1, SeatName(s).c_str(), why, gone ? " (its player may take it back while it is free)" : "");
    g.seats[s] = Seat{};
    g_remote[s] = Remote{};
}

// coop-hostdead: the seat of a copy the link refused, by its identity (the player number it names may be another's)
void SeatRefused(std::uint64_t identity, const char *why) {
    for (int s = 1; s < kSeats && identity != 0; s++) {
        if (g.seats[s].present && g.seats[s].identity == identity) {
            SeatFreed(s + 1, false, why);
        }
    }
}

// coop-lobbyreset (Jep's 12-03 playtest: host + a split player 2, Quit Game, the title's own CONTINUE: his in-game lobby showed seat 2
// locked in with no window, controller 2's Start refused, "this game plays unlinked and seat 2 is held"): the seat table is the session's,
// and only the next lobby's Open emptied it; Quit Game and the ending closed the session and its seats' windows but left every seat in it, so
// the next game not started from a lobby read the last one's seats as its own (PlayingSeatHere took seat 1 as seated already). Every seat
// now ends with the session, local and remote alike, with what a seat's player may take back, the rejoins, the join's pick and the start's
// players for the bags (a plain load after it gave the last lobby's players their bags again). DC_LOBBY_MUTATE=seats_kept_past_session
// (twin): kept, as before.
void SessionEnded(const char *why) {
    int seated = 0;
    for (const Seat &seat : g.seats) {
        seated += seat.present ? 1 : 0;
    }
    if (Mutated("seats_kept_past_session")) {
        std::fprintf(stderr, "lobby: session ended (%s): %d seat(s) kept (DC_LOBBY_MUTATE=seats_kept_past_session)\n", why, seated);
        return;
    }
    coop::ProfileBagsSeatsClear();
    g = State{};
    for (int s = 0; s < kSeats; s++) {
        g_gone_seats[s] = Seat{};
        g_remote[s] = Remote{};
    }
    g_taken_seat_name.clear();
    g_join_pick_set = false;
    g_join_pick_member = -1;
    g_join_pick_name.clear();
    std::fprintf(stderr, "lobby: session ended (%s): the seat table emptied (%d seat(s) were present)\n", why, seated);
}

std::string OwnName() {
    // Test hook (coop-areanotice; DC_LOBBY_TEST_OWN_NAME=Name): a copy started from a saved moment, with no lobby or profile file,
    // plays as profile Name (its Hello carries it, so the other copy names it so too).
    if (static const char *const test_name = TestEnv("DC_LOBBY_TEST_OWN_NAME"); test_name != nullptr && test_name[0] != '\0') {
        return test_name;
    }
    const Seat &mine = g.seats[g.me];
    // (coop-playnames2: a taken seat's copy has its seats from the host's table since coop-playlobby, TableTakeInPlay, so its own seat's
    // name is read here too: the twin below leaves that out as well for a taken seat, the profile file's alone, as at the bug)
    const bool profile_only = Mutated("own_name_profile_only") && !g_taken_seat_name.empty();

    if (mine.present && mine.identity == Identity() && !mine.naming && !mine.name.empty() && !profile_only) {
        return mine.name;
    }
    ReadProfiles();
    const Profile *profile = ProfileOf(Identity());

    // coop-playnames (Jep's 11-23 playtest: the party rows said "Player N" for everyone but player 1): a seat's copy the host's game took from
    // its lobby (a pane on the host's PC, a joining PC's copy: no card) has no profile file of its own; its own name is its seat's name in the
    // host's table. Read empty before, it matched its empty entry in the players' names and was never sent (kCmdProfileName): no other copy
    // ever learned it. DC_LOBBY_MUTATE=own_name_profile_only (twin): the profile file's alone, as before.
    if (profile == nullptr && !g_taken_seat_name.empty() && !Mutated("own_name_profile_only")) {
        return g_taken_seat_name;
    }
    return profile != nullptr ? profile->name : std::string();
}

std::string NameFor(std::uint64_t identity) {
    for (int s = 0; s < kSeats && identity != 0; s++) {
        if (g.seats[s].present && g.seats[s].identity == identity && !g.seats[s].naming && !g.seats[s].name.empty()) {
            return g.seats[s].name;
        }
    }
    return std::string();
}

bool WasGuest() {
    return g.guest;
}

bool GuestIn() {
    return g.guest && Active();
}

// coop-seattwo: a linked host's game serves this seat's join (none: told to wait): the pair partner's too while its player is out of the link
// (dropped: back by the star join; before, never answered). DC_LOBBY_MUTATE=linked_seat_two_shut (twin): seats 3-6 alone, as before.
static bool ServesSeatLinked(int s) {
    if (s >= 2 || Mutated("linked_seat_two_shut")) {
        return s >= 2;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (p.slot() == s) {
            return NetplayLinkTakesJoiner(p);
        }
    }
    return true; // (no seat: told so)
}

// coop-hostdead: a guest whose game this host's can't play with (another build, release, disc or language) gets no seat: told why at once
// (NetplayAnswerRefusal). Seated first, its card took seat 2 and the address of whoever plays there apart, and it was refused only once it had
// chosen. A seat's own copy here already (a window this PC started) is refused at its Hello, which frees the seat.
static bool RefusedAtTheDoor(const Wire &wire, bool same_lobby) {
    const bool hosts = Listening() || (!Active() && (NetplayLobbyServesJoin() || NetplayLobbyServesSeatJoin()));

    // (the wire's role byte: 1 the host's own message, else a guest's)
    if (wire.player == 1 || !hosts || NetplayMutated("refused_ends_joining")) {
        return false;
    }
    if (same_lobby) {
        bool seated = wire.identity == Identity() || (wire.your_seat < kSeats && g.seats[wire.your_seat].awaiting_copy);

        for (const Seat &seat : g.seats) {
            seated = seated || (seat.present && seat.identity == wire.identity);
        }
        if (seated || wire.door == NetplayHelloDoorKey()) {
            return false;
        }
    }
    NetplayAnswerRefusal("lobby: a guest has another build, release, disc or language: no seat, told why");
    return true;
}

bool Receive(std::uint32_t magic, const void *data, int size) {
    if (magic != kLobbyMagic) {
        return false;
    }
    Wire wire{};

    std::memcpy(&wire, data, std::min<std::size_t>(std::max(size, 0), sizeof wire));
    const bool same_lobby = size == (int) sizeof(Wire) && wire.version == kLobbyVersion;

    if (RefusedAtTheDoor(wire, same_lobby) || !same_lobby) {
        return true; // (another version's: dropped)
    }
    // coop-badpackets: its members and seats are the game's six, or none
    coop::WireReader read("a lobby message", data, (std::size_t) size);
    const auto       six = [&](std::uint8_t value, const char *name) { read.fits(value < kSeats || value == kNone, name, value); };

    six(wire.your_seat, "seat");
    six(wire.refused, "member refused");
    six(wire.hover, "member shown");
    six(wire.want, "member wanted");
    for (const WireSeat &seat : wire.seats) {
        six(seat.pick, "seat's member");
        six(seat.hover, "seat's member shown");
    }
    if (!read.ok()) {
        return true;
    }
    // coop-lobbyleave (LAN pack 8, 2026-11-04: the friend's pack carried Jep's save\config.json, so his copy had Jep's
    // game.netplay_player_id and Jep's lobby took his Hellos for its own and dropped them, unsaid): a message of the other
    // side (a guest's at a listening host, a host's at a guest or a joiner) is never this copy's own, so the same identity
    // there is another copy sharing this one's. Still dropped (seats and profiles go by identity), but said in the log and
    // on the screen. DC_LOBBY_MUTATE=same_id_silent (l-lobby -Case same-id's twin): dropped unsaid, as before.
    if (wire.identity == Identity()) {
        // sixlint: the lobby wire's role byte (1 the host's message, 2 a guest's: every joiner's)
        const bool other_side = (Listening() && wire.player == 2) || (wire.player == 1 && ((g.guest && Active()) || NetplayLobbyJoining()));

        if (other_side && !Mutated("same_id_silent")) {
            COOP_LOCAL_FN(log) static auto said = std::chrono::steady_clock::time_point{};
            const auto  now = std::chrono::steady_clock::now();

            if (now - said > std::chrono::seconds(10)) {
                said = now;
                std::fprintf(stderr, "lobby: a %s's message carries this copy's own player id (%016llx): two copies share one "
                                     "game.netplay_player_id (a config.json copied from another PC); not seated\n",
                             wire.player == 2 ? "guest" : "host", (unsigned long long) wire.identity); // sixlint: the wire's role byte (above)
                // sixlint: the wire's role byte (above)
            Note(wire.player == 2 ? "A player with this PC's player ID can't join: delete save\\config.json on their PC"
                                      : "The host has this PC's player ID: delete save\\config.json here and start again");
            }
        }
        return true;
    }
    // sixlint: the wire's role byte (2: a guest's hello, every joiner's)
    if (Listening() && wire.player == 2) {
        HostReceive(wire);
    // sixlint: the wire's role byte (2: a guest's hello, every joiner's)
    } else if (wire.player == 2 && !Active() && (NetplayLobbyServesJoin() || (NetplayLobbyServesSeatJoin() && ServesSeatLinked(JoinSeat(wire))))) {
        // (coop-six wave 4, 4f: a linked host's game takes a joiner of seats 3-6 too: its load beside the lockstep, then the star join)
        PlayingReceive(wire);
    } else if (wire.player == 1 && ((g.guest && Active()) || (!Active() && NetplayLobbyJoining()))) {
        GuestReceive(wire);
    } else if (wire.player == 1 && g.guest && !Active() && NetplayLinkUp() && PlayingGuestWaits()) {
        PlayingGuestReceive(wire); // (coop-six wave 4, 4f item 6: a seat asked in play on this joining PC)
    }
    return true;
}

void NetTick() {
    SteamGate();
    if (!NetplayLobbyJoining()) {
        g_join_go = false; // (coop-joinlobby: the next join's Hellos wait for its card again)
        g_join_carded = false;
        g_have_last_table = false;
    }
    // coop-reds1109 test hook (DC_LOBBY_TEST_STALE_TABLE=1, l-lobby-join-card): once this joiner's card closed with its join going
    // on, the host's last table comes once more with this copy's seat unpicked (a table sent before the host locked it, as
    // the train 55 race had it), on the first net tick after the card closed (its Hellos held till then, JoinHoldsHello: a loopback join links before its card
    // has faded, the NAT join of the red did not); the guard in GuestReceive keeps the card shut.
    if (!g_stale_fed && g_join_carded && !Active() && g_have_last_table && NetplayLobbyJoining() &&
        TestEnvIs("DC_LOBBY_TEST_STALE_TABLE", "1") && g_last_table.your_seat < kSeats) {
        g_stale_fed = true;
        Wire stale = g_last_table;

        stale.phase = kTablePlaying;
        stale.seats[stale.your_seat].pick = kNone;
        std::fprintf(stderr, "lobby: test: a stale table after the join went on (seat %d unpicked)\n", stale.your_seat + 1);
        GuestReceive(stale);
    }
    if (Listening() && g.phase != Phase::Closed) {
        HostNet();
        // coop-pt1108s (Jep's 11-08 playtest: Steam started after the helper never took): the helper tries Steam again by itself;
        // the lobby is listening as soon as it opens.
        if (g.steam_waiting && NetSteamListening()) {
            g.steam_waiting = false;
            g.steam_asked = true;
            std::fprintf(stderr, "lobby: Steam came up after the Select: listening\n");
            Note("Steam is up: friends can join");
        }
        if (NetSteamListening()) {
            const Wire table = TableFor(-1);

            NetplayLobbySteamTick(&table, (int) sizeof table);
        }
        // Closed by itself as the lobby closes (plan 4.3); at the start carried into the game instead, so a friend can
        // still join after it and a dropped player 2 can come back (no feature lost: NAT > Steam's host did both). Keyed on
        // the Select's ask, not on Steam's lobby being open yet: a start right after the Select carries it too (the
        // Steam thread's find, 2026-11-01). DC_LOBBY_MUTATE=steam_start_unseen (mp-nat-steam~unseen): only once it is
        // open, as before: Steam left up with no lobby.
        const bool asked = Mutated("steam_start_unseen") ? NetSteamListening() : g.steam_asked || g.steam_waiting;

        if (g.phase == Phase::FadeOut && asked && SteamLinger()) {
            g.steam_asked = false;
            g.steam_waiting = false;
            if (g.leaving == Result::Start) {
                NetplayLobbySteamToGame();
            } else {
                NetplayLobbySteam(false);
            }
        }
        return;
    }
    if (g.guest && Active()) {
        if (NetplayLinkUp() || NetplayJoinLoaded()) { // (coop-joinload: or loaded in from the host's game, no link)
            // Linked (the host's game is up and the catch-up began): the lobby is done on this copy.
            std::fprintf(stderr, "lobby: %s: the guest's lobby closes\n", NetplayLinkUp() ? "linked" : "loaded in");
#if DC_LOBBY_MODELS
            lobbymodels::Close();
#endif
            g.phase = Phase::Closed;
            return;
        }
        GuestNet();
        return;
    }
    // A join picked and not yet in a lobby: a Hello each 250 ms (a host already playing ignores it: the join goes in
    // as today, plan 4.5).
    if (NetplayLobbyJoining()) {
        const auto now = std::chrono::steady_clock::now();

        if (now >= g.send_due) {
            g.send_due = now + kSendEvery;
            // coop-seatline (Jep's 12-03 playtest: "keeps the host's game's seats" 3,882 times): a copy the host's game has seated keeps that seat while
            // its join waits. It went back to seat 1 for each Hello and took its own again from the host's answer, 4 times a second.
            // DC_LOBBY_MUTATE=hello_seat_one (twin): seat 1 for each Hello, as before.
            if (!g.guest || Mutated("hello_seat_one")) {
                g.me = 0;
            }
            Send(kHello);
        }
    }
}

int PickOf(int seat) {
    return seat >= 0 && seat < kSeats && g.seats[seat].present ? g.seats[seat].pick : -1;
}

bool NewGame() {
    return g.new_game;
}

int SeatOfPad(int pad) {
    if (!Active()) {
        return -1;
    }

    for (int k = 0; k < kSeats; k++) {
        const Seat &seat = g.seats[k];

        if (seat.present && seat.local && (seat.pad >= 0 ? seat.pad : 0) == pad) {
            return k;
        }
    }

    return -1;
}

// ---- coop-ingamelobby: the playing mode (coop_lobby.hpp). The pre-game lobby's own screen is not reused: its fade is the game's
// (CFade), its window textures are read into the game's read buffer and its boards load the members' models, none of which a running
// game can give up; this mode draws with fills and text alone and keeps the seat table (g) as the game's start left it.
void PlayingShut();
namespace {
enum class PlayRow { Layout, MyCode, FriendCode, Steam, Close };

struct Playing {
    bool on = false;
    std::uint16_t pad_last[kInputPadCount] = {}; // coop-ingamelobby stage 4: each controller's buttons last frame (a seat's Start)
    std::size_t   test_done = 0;                 // (DC_LOBBY_TEST_INGAME_PAD's presses made)
    std::int64_t  stepped = 0;                   // coop-quitgone: the game frame its menu last stepped it (PlayingStep)
    bool shared = false; // coop-ingamelobby stage 3: the split screen's shared screen (this copy opened it)
    bool        models = false; // coop-ingamelobby stage 2: the members' 3D models in the wells (else their portraits: models_why)
    std::string models_why;
    int  row = 0;
    int  frames = 0;
    std::chrono::steady_clock::time_point pressed{}; // coop-lobbystall: the open's press (its first frames timed from it)
    std::chrono::steady_clock::time_point drawn{};   // (the last frame's draw)
    double longest = 0.0;                            // (the longest frame-to-frame gap of the first frames, ms)
    int    draws = 0;
    double draw_ms = 0.0;
    bool   seats_said = false; // (coop-v03pt2-g1: each present seat's member said once an open)
    int    for_view = -1;      // (coop-pt4lobbyshape: view 0's lobby opened on that pane-mate's ask; -1 its own player's)
    std::int64_t drawn_frame = -1; // (the game frame it was last drawn: PlayingFrame draws it once a frame)
};
Playing g_play;
COOP_LOCAL(g_play, "this copy's lobby screen and its join picks (before the link: each copy's own)");
int g_play_opens = 0; // (tests: DC_LOBBY_TEST_INGAME_PAD's "/k": this copy's in-game lobby opens so far)
COOP_LOCAL(g_play_opens, "a test hook's count of this copy's own lobby opens");

std::vector<PlayRow> PlayRows() {
    std::vector<PlayRow> rows;
    int                  players[kSplitMaxViews] = {};
    const int            split = SplitPanePlayers(players);
    if (split >= 2 && SplitLayoutsFor(split).size() > 1) {
        rows.push_back(PlayRow::Layout); // (a split screen's players alone: never a multi-screen or online player's)
    }
    if (!g.guest && !g.local_only && !coop::LinkPlayer().joiner()) {
        rows.push_back(PlayRow::MyCode);
        rows.push_back(PlayRow::FriendCode);
        rows.push_back(PlayRow::Steam);
    }
    rows.push_back(PlayRow::Close);
    return rows;
}

std::string LayoutName(SplitLayout layout, const int players[kSplitMaxViews]) {
    const auto p = [&](int i) { return "P" + std::to_string(players[i]); };
    switch (layout) {
        // (the developer, 11-21: two players' choices are "Vertical" (the window split by a vertical line: side by side) and "Horizontal"
        // (by a horizontal line: one over the other), wherever they show)
        // (DC_LOBBY_MUTATE=layout_names_old, the twin: "Side by side" and "Stacked", as before)
        case SplitLayout::SideBySide: return Mutated("layout_names_old") ? "Side by side" : "Vertical";
        case SplitLayout::TopBottom: return Mutated("layout_names_old") ? "Stacked" : "Horizontal";
        case SplitLayout::Quadrants: return "Quadrants";
        case SplitLayout::Wide0: return p(0) + " wide";
        case SplitLayout::Wide1: return p(1) + " wide";
        case SplitLayout::Wide2: return p(2) + " wide";
        case SplitLayout::Tall0: return p(0) + " tall";
        case SplitLayout::Tall1: return p(1) + " tall";
        case SplitLayout::Tall2: return p(2) + " tall";
    }
    return "?";
}

// coop-connpanel: the split screen's LAYOUT (in play, under the cards: Down; Left/Right change it).
bool LayoutOffered() {
    if (!PlayingShown()) {
        return false;
    }
    int players[kSplitMaxViews] = {};
    const int split = SplitPanePlayers(players);
    return split >= 2 && SplitLayoutsFor(split).size() > 1;
}

void LayoutStep(int step) {
    int                            players[kSplitMaxViews] = {};
    const int                      split = SplitPanePlayers(players);
    const std::vector<SplitLayout> offered = SplitLayoutsFor(split);
    if (offered.empty()) {
        return;
    }
    const auto at = std::find(offered.begin(), offered.end(), SplitLayoutNow());
    int        i = at == offered.end() ? 0 : static_cast<int>(at - offered.begin());
    i = (i + (step > 0 ? 1 : static_cast<int>(offered.size()) - 1)) % static_cast<int>(offered.size());
    if (SplitSetLayout(offered[static_cast<std::size_t>(i)])) {
        SoundMove();
        std::fprintf(stderr, "lobby: in-game: player %d picks the layout %s (%s)\n", coop::OwnPlayer().or_host().n(),
                     SplitLayoutKey(offered[static_cast<std::size_t>(i)]), LayoutName(offered[static_cast<std::size_t>(i)], players).c_str());
    }
}

Pad PlayPad() {
    Pad pad;
    constexpr int kButtons[] = {PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CROSS, PAD_CIRCLE, PAD_TRIANGLE, PAD_SQUARE, PAD_SELECT}; // (Select: coop-friendrow)
    for (const int b : kButtons) {
        pad.down |= GamePad.Down(b) != 0 ? b : 0;
        pad.on |= GamePad.On(b) != 0 ? b : 0;
    }
    return pad;
}
// coop-ingamelobby stage 4 test hook (DC_LOBBY_TEST_INGAME_PAD="N:what@frame,..."): controller N's presses (start, left, right, up, down,
// cross, circle) at that frame of the in-game screen, in order, as if made on it. Logged "lobby: in-game: test pad press".
std::uint16_t PlayingTestPadPress(int pad) {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_INGAME_PAD");
    if (spec == nullptr) {
        return 0;
    }
    const std::string all = spec;
    std::size_t       at = 0, index = 0;
    while (at < all.size()) {
        const std::size_t end = all.find(',', at);
        const std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? all.size() : end + 1;
        if (index++ < g_play.test_done) {
            continue;
        }
        // (coop-v03pt2-g1: "N:what@frame/k" is made at the k-th open of this copy's in-game lobby alone (1 up), skipped at the others)
        if (const std::size_t slash = item.find('/'); slash != std::string::npos && std::atoi(item.c_str() + slash + 1) != g_play_opens) {
            g_play.test_done++;
            continue;
        }
        const int         item_pad = std::atoi(item.c_str()) - 1;
        const std::size_t colon = item.find(':'), sign = item.find('@');
        const std::string what = colon != std::string::npos ? item.substr(colon + 1, sign == std::string::npos ? std::string::npos : sign - colon - 1) : "";
        if (item_pad != pad || g_play.frames < (sign != std::string::npos ? std::atoi(item.c_str() + sign + 1) : 0)) {
            return 0;
        }
        g_play.test_done++;
        std::fprintf(stderr, "lobby: in-game: test pad press %s on controller %d\n", what.c_str(), pad + 1);
        return what == "start" ? kInputStart : what == "left" ? kInputLeft : what == "right" ? kInputRight : what == "up" ? kInputUp
             : what == "down" ? kInputDown : what == "cross" ? kInputCross : what == "circle" ? kInputCircle : 0;
    }
    return 0;
}

// DCO-NEW-coop-starpaneback (the steps audit's S15, its pane half): a seat taken in play starts a new copy in a new pane. Its player's
// number may carry the split session's "gone" marks of whoever had that seat before (SplitPlayerGone: a player 3-6 who quit or dropped,
// marked as the members command took them out). Only a link's start cleared them, and a player past the second comes back by the star
// join, which has none of its own on this copy: the window's owner read the new pane's player as dropped as soon as its copy said its
// number (PLAYER 3 DISCONNECTED on a pane whose game joined and played). The new pane starts with no marks, whatever the seat.
// DC_LOBBY_MUTATE=play_pane_marks_kept (twin): kept, as before.
static void PlayingPaneFresh(int seat) {
    if (!Mutated("play_pane_marks_kept")) {
        SplitPlayerBack(seat + 1);
    }
}

// coop-pt4joinflow (Jep's playtest 4, report 4: "if P3 joins and hits multiscreen, they can't leave afterwards"): a split screen's shared lobby
// (SplitLobbySpanBegin) shows its opener's view across the window and holds every other view, its presses forwarded to that lobby. A pane added
// for a seat taken in play is no pane-mate in this lobby: its copy runs its own card (profile, member, Leave?). Held, its card was never drawn
// and its Left/Right moved this lobby's Layout row, its Circle closed it, its Leave? never moved. The seat's pane comes in, so the shared screen
// ends: every pane shows again, this lobby stays open in its opener's pane. Players 1-6 alike (any view that opened it).
// DC_SPLIT_MUTATE=span_holds_joiner (the twin, with the split side): the shared screen kept over the new pane, as before.
void PlayingSpanYields(int s) {
    if (!g_play.shared || SplitTwinOn("span_holds_joiner")) {
        return;
    }
    SplitLobbySpanEnd();
    g_play.shared = false;
    // coop-pt4lobbyshape: a lobby view 0 opened on a pane-mate's ask is that window's shared screen alone: no menu of view 0's own player lies
    // under it (he plays on), and its asker's presses reach it only while held. Its shared screen over, it closes (the asker back on its ring,
    // the seat's card on its pane), as the asker's own Circle would. DC_LOBBY_MUTATE=mate_lobby_stays (twin): left up in view 0's pane over
    // his free play, its asker no longer driving it.
    if (g_play.for_view > 0 && !Mutated("mate_lobby_stays")) {
        const int asker = g_play.for_view;
        PlayingShut();
        std::fprintf(stderr, "lobby: in-game lobby closed: seat %d's pane runs its own card, and this lobby was view %d's ask (its shared screen alone)\n",
                     s + 1, asker);
        return;
    }
    std::fprintf(stderr, "lobby: in-game: seat %d's pane runs its own card: the shared screen ends, this lobby in its own pane\n", s + 1);
}

// The seat's copy started now: its own window, or a pane (this one window made a split screen first); it joins this game as a load,
// its card asking its profile and member on its own screen.
void HandOffPlaying(int s) {
    Seat       &seat = g.seats[s];
    bool        split = !seat.screen_multi;
    char        why[128] = "";
    int         view = 1;
    if (split && !SplitView()) {
        split = SplitStartSession(2, why, sizeof why);
        if (!split) {
            Note("Split screen: " + std::string(why) + " - its own window instead");
        }
        std::fprintf(stderr, "lobby: in-game: split screen for seat %d: %s\n", s + 1, split ? "this window is split" : why);
    } else if (split) {
        // coop-six wave 4 (4f, item 6): a window split already (this copy its view 0) lays out one more pane for the seat
        view = SplitAddView(why, sizeof why);
        split = view > 0;
        if (!split) {
            Note("Split screen: " + std::string(why) + " - its own window instead");
        }
        std::fprintf(stderr, "lobby: in-game: split screen for seat %d: %s\n", s + 1, split ? ("pane " + std::to_string(view) + " added").c_str() : why);
    }
    if (split) {
        PlayingSpanYields(s);
        PlayingPaneFresh(s);
        NetplayLobbyHandOffSplit(s, g.host_pad, seat.pad, seat.identity, SplitSessionName(), view);
    } else {
        NetplayLobbyHandOff(s, g.host_pad, seat.pad, seat.identity);
    }
    if (!NetplayLobbyHandOffsNow(why, sizeof why)) {
        SoundRefuse();
        Note(std::string("No seat now: ") + why);
        std::fprintf(stderr, "lobby: in-game: seat %d's copy not started: %s\n", s + 1, why);
        seat = Seat{};
        NetplayLobbyPinPad(-1);
        return;
    }
    std::fprintf(stderr, "lobby: in-game: seat %d's %s started on controller %d: it joins this game as a load\n", s + 1,
                 split ? "pane" : "own window", seat.pad + 1);
}

// coop-ingamelobby part 2, stage 4 (the developer, 11-20: "mid-game seats join from it (a local multi window, or a split seat from a one-window
// game), each as join-as-load, nobody reset"): a controller on this PC other than player 1's takes a seat with Start; its card asks
// Split Screen or Multiwindow (Up/Down/Left/Right, Circle gives it back) and Cross starts its copy. The link holds two players: a seat
// while player 1 plays alone, on the copy that hosts. DC_LOBBY_MUTATE=ingame_seats_off (twin): no seat in play, as before.
// coop-six wave 4 (4f, item 6): a host whose game is linked takes a seat too, for players 3-6, where its lobby serves their joins while
// linked (NetplayLobbyServesSeatJoin): the first seat whose player is neither seated nor in the link; its copy joins by the star join
// beside the lockstep. A window split already (this copy its view 0) adds a pane. DC_LOBBY_MUTATE=play_seats_two (twin): seat 2 alone,
// the host unlinked and unsplit, as before.
int PlayingFreeSeat() {
    if (Mutated("play_seats_two")) {
        return g.seats[1].present ? -1 : 1;
    }
    // coop-p3join: a seat the link can take now (NetplayLinkTakesJoiner, the one rule); before, any seat not "taken", where nobody is taken
    // while unlinked: seat 3 given with seat 2 held, its copy black for good. DC_LOBBY_MUTATE=unlinked_seats_past_two (twin): as before.
    for (int s = 1; s < LinkSeats(); s++) {
        if (!g.seats[s].present && (Mutated("unlinked_seats_past_two") ? !NetplayPlayerTaken(coop::PlayerFromWire(s + 1)) : NetplayLinkTakesJoiner(coop::PlayerFromWire(s + 1)))) {
            return s;
        }
    }
    return -1;
}

void StepPlayingGuestSeats();

void StepPlayingSeats() {
    if (g.guest) {
        StepPlayingGuestSeats();
        return;
    }
    const bool linked_ok = NetplayLobbyServesSeatJoin() && !Mutated("play_seats_two");
    const bool split_ok = SplitView() && SplitViewIndex() == 0 && !Mutated("play_seats_two");
    if (Mutated("ingame_seats_off") || g.guest || (NetplayLinkUp() && !linked_ok) || coop::LinkPlayer().joiner() || (SplitView() && !split_ok)) {
        return;
    }
    if (g.host_pad < 0) {
        g.host_pad = NetplayActivePad();
    }
    std::uint16_t tests[kInputPadCount] = {};
    for (int pad = 0; pad < kInputPadCount; pad++) {
        tests[pad] = PlayingTestPadPress(pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        const InputPadState state = PadAlone(pad, tests);
        const std::uint16_t down = static_cast<std::uint16_t>(state.buttons & ~g_play.pad_last[pad]);
        g_play.pad_last[pad] = static_cast<std::uint16_t>(state.buttons);
        if (pad == g.host_pad || down == 0) {
            continue;
        }
        const int s = SeatOfPad(pad);
        if (s < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            const int free = PlayingFreeSeat();
            if (free < 0) {
                SoundRefuse();
                // (coop-p3join: unlinked, seats 3-6 open once player 2 plays with him again)
                const bool waits_link = !NetplayLinkUp() && !Mutated("unlinked_seats_past_two");
                Note(waits_link ? (Mutated("note_unfitted") ? "No open seat until player 2 plays with you again" : "Seats 3-6 open once player 2 is in")
                               : "No open seat"); // (coop-pt6c-lobbyseat: fits its box; note_unfitted's twin: the old words too)
                std::fprintf(stderr, "lobby: in-game: controller %d gets no seat%s\n", pad + 1,
                             waits_link ? ": this game plays unlinked and seat 2 is held, and seats 3-6 join only a linked game" : "");
                continue;
            }
            SoundPick();
            TakeLocalSeat(free, pad);
            NetplayLobbyPinPad(g.host_pad); // (player 1's rows his controller's alone now)
            std::fprintf(stderr, "lobby: in-game: controller %d took seat %d: split screen or multiwindow?\n", pad + 1, free + 1);
            continue;
        }
        Seat &seat = g.seats[s];
        if (!seat.screen_ask) {
            continue;
        }
        if (down & (kInputLeft | kInputRight | kInputUp | kInputDown)) {
            seat.screen_multi = !seat.screen_multi;
            SoundMove();
        } else if (down & kInputCircle) {
            SoundMove();
            std::fprintf(stderr, "lobby: in-game: controller %d gave seat %d back\n", pad + 1, s + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
            seat = Seat{};
            NetplayLobbyPinPad(-1);
        } else if (down & kInputCross) {
            PickScreen(s);
            HandOffPlaying(s);
        }
    }
}

// coop-six wave 4 (4f, item 6): a joining PC's controllers take seats in play too, as before the start (StepGuestLocalPads): Start asks the
// host's game for a seat (this copy's link to it carries the lobby's words), the host's table names it (PlayingGuestReceive), its card asks
// Split Screen or Multiwindow, Cross starts its copy: a pane of this window (split already: one more pane) or a window, joining the host as
// that seat's player by the star join. DC_LOBBY_MUTATE=play_seats_two (twin): no seat on a guest in play, as before.
void PlayingGuestHandOff(int k) {
    auto       &l = g.locals[k];
    bool        split = !l.screen_multi;
    char        why[128] = "";
    int         view = 1;
    if (split && !SplitView()) {
        split = SplitStartSession(2, why, sizeof why);
    } else if (split) {
        view = SplitAddView(why, sizeof why);
        split = view > 0;
    }
    if (!l.screen_multi && !split) {
        Note("Split screen: " + std::string(why) + " - its own window instead");
    }
    if (split) {
        PlayingSpanYields(l.seat);
        PlayingPaneFresh(l.seat);
        NetplayLobbyHandOffSplit(l.seat, NetplayActivePad(), l.pad, l.identity, SplitSessionName(), view);
    } else {
        NetplayLobbyHandOff(l.seat, NetplayActivePad(), l.pad, l.identity);
    }
    if (!NetplayLobbyGuestHandOffsNow(why, sizeof why)) {
        SoundRefuse();
        Note(std::string("No seat now: ") + why);
        std::fprintf(stderr, "lobby: in-game: seat %d's copy (this joining PC) not started: %s\n", l.seat + 1, why);
        SendLocal(kBye, k);
        l = State::GuestLocal{};
        return;
    }
    std::fprintf(stderr, "lobby: in-game: seat %d's %s started on controller %d (this joining PC): it joins the host's game\n", l.seat + 1,
                 split ? ("pane (view " + std::to_string(view) + ")").c_str() : "own window", l.pad + 1);
}

void StepPlayingGuestSeats() {
    if (Mutated("ingame_seats_off") || Mutated("play_seats_two") || !GuestLocalsOn() || !NetplayLinkUp() || (SplitView() && SplitViewIndex() != 0)) {
        return;
    }
    const int own = NetplayActivePad();
    std::uint16_t tests[kInputPadCount] = {};
    for (int pad = 0; pad < kInputPadCount; pad++) {
        tests[pad] = PlayingTestPadPress(pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        const InputPadState state = PadAlone(pad, tests);
        const std::uint16_t down = static_cast<std::uint16_t>(state.buttons & ~g_play.pad_last[pad]);
        g_play.pad_last[pad] = static_cast<std::uint16_t>(state.buttons);
        if (pad == own) {
            continue;
        }
        int k = -1;
        for (int i = 0; i < kSeats; i++) {
            k = g.locals[i].pad == pad ? i : k;
        }
        if (k >= 0 && g.locals[k].seat < 0 && g_play.frames % 15 == 0) {
            SendLocal(kHello, k); // (again till the host's table names its seat: a datagram may be lost)
        }
        if (down == 0) {
            continue;
        }
        if (k < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            for (int i = 0; i < kSeats && k < 0; i++) {
                k = g.locals[i].pad < 0 ? i : -1;
            }
            if (k < 0) {
                continue;
            }
            auto &l = g.locals[k];
            l = State::GuestLocal{};
            l.pad = pad;
            l.screen_multi = CardMultiFirst();
            l.identity = (Identity() ^ (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(pad + 11))) | 1;
            SoundPick();
            std::fprintf(stderr, "lobby: in-game: controller %d on this joining PC asks the host for a seat\n", pad + 1);
            SendLocal(kHello, k);
            continue;
        }
        auto &l = g.locals[k];
        if (l.seat < 0 || !l.screen_ask) {
            continue;
        }
        if (down & (kInputLeft | kInputRight | kInputUp | kInputDown)) {
            l.screen_multi = !l.screen_multi;
            SoundMove();
        } else if (down & kInputCircle) {
            SoundMove();
            std::fprintf(stderr, "lobby: in-game: controller %d gave seat %d back (this joining PC)\n", pad + 1, l.seat + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
            SendLocal(kBye, k);
            l = State::GuestLocal{};
        } else if (down & kInputCross) {
            SoundPick();
            l.screen_ask = false;
            PlayingGuestHandOff(k);
        }
    }
}

// A guest in play: the host's table for one of this PC's seats asked in play names it (the rest of the table is the game's, not this copy's).
bool PlayingGuestWaits() {
    for (const auto &l : g.locals) {
        if (l.pad >= 0 && l.seat < 0) {
            return true;
        }
    }
    return false;
}

void PlayingGuestReceive(const Wire &wire) {
    if (wire.kind != kTable || wire.your_seat >= kSeats) {
        return;
    }
    for (auto &l : g.locals) {
        if (l.pad >= 0 && l.seat < 0 && wire.seats[wire.your_seat].identity == l.identity) {
            l.seat = wire.your_seat;
            l.screen_ask = true;
            std::fprintf(stderr, "lobby: in-game: the host gives controller %d on this joining PC seat %d: split screen or multiwindow?\n", l.pad + 1, l.seat + 1);
        }
    }
}

bool PlayingShown() {
    return g_play.on && !Mutated("ingame_box");
}

// The member seat s's player holds now (coop_members), else -1; this copy's own seat falls back on the game's player (a game with no member
// record yet). DC_LOBBY_MUTATE=play_seat_game_player (twin): this copy's seat the game's player, the others their lobby picks, as before.
int PlayingSeatMember(int s) {
    const bool own = s == (g.guest ? g.me : 0);
    if (const int holds = coop::Member(s); holds >= 0 && !Mutated("play_seat_game_player")) {
        return holds;
    }
    return own && UserStatus != nullptr ? UserStatus->cur_chara : -1;
}

// coop-v03pt2-g1 (Jep's v0.3 playtest 2, report 19: he played Xiao (a swap), his in-game lobby showed his seat as Toan, so her rejoining card
// locked Xiao; the host's late join gave her Goro while her copy had locked Xiao): a seat in play shows the member its player holds now (the
// members' own record, coop_members: a swap, a trade or a forced member sticks; the lobby is the start only), never its lobby pick nor the
// game's player (cur_chara: Toan for player 1 since R3, whoever he plays). Every present seat, each draw, players 1-6 alike.
void PlayingSeatsHold() {
    for (int s = 0; s < kSeats; s++) {
        Seat &seat = g.seats[s];
        if (!seat.present || seat.naming || seat.leaving) {
            continue;
        }
        if (const int holds = PlayingSeatMember(s); holds >= 0 && holds != seat.pick) {
            std::fprintf(stderr, "lobby: in-game: seat %d shows %s, the member its player holds now (its pick was %d)\n", s + 1, kMembers[holds], seat.pick);
            seat.pick = holds;
        }
    }
}

// A game not started from the lobby has no seat table: this copy's own player takes seat 1 (the host) or its own seat, as
// PlayingReceive seats the host for a joiner's card.
void PlayingSeatHere() {
    Seat &mine = g.seats[g.guest ? g.me : 0];
    if (mine.present) {
        return;
    }
    mine = Seat{};
    mine.present = true;
    mine.local = true;
    mine.active = true;
    mine.identity = Identity();
    ReadProfiles();
    if (const Profile *profile = ProfileOf(Identity())) {
        mine.name = profile->name;
    }
    if (UserStatus != nullptr) {
        mine.pick = PlayingSeatMember(g.guest ? g.me : 0);
    }
    std::fprintf(stderr, "lobby: in-game: seat %d is this copy's own player (a game not started from the lobby)\n", (g.guest ? g.me : 0) + 1);
}
} // namespace

namespace {
// The lobby's screen opens on this copy: by its own player's MULTIPLAYER (for_view -1), or, on a split window's view 0, for the pane-mate
// of that view who asked (coop-pt4lobbyshape: player `for_player`).
bool PlayingOpenHere(int for_view, int for_player) {
    const auto pressed = std::chrono::steady_clock::now();
    // coop-lobbycards4 (player 2, joined into a running game, read "Your seat: 1  Toan, locked"): her card closes as the host's game takes
    // it, and the join's Hellos after it start afresh at seat 1 (NetTick). In play a joined copy's seat is its player's own, 2 to 6 alike.
    // DC_LOBBY_MUTATE=play_seat_stale (twin): whatever the join left.
    if (const coop::MaybePlayer own = coop::OwnPlayer(); g.guest && own.has() && !Mutated("play_seat_stale")) {
        g.me = own.get().slot();
    }
    g_play = Playing{};
    g_play.on = true;
    g_play.for_view = for_view;
    g_play_opens++;
    g_play.pressed = pressed;
    g_play.stepped = static_cast<std::int64_t>(dc::app::GameFrameCount());
    g_play.shared = SplitLobbySpanBegin(for_view); // (a split screen's: the shared screen across the window, the pane-mates held)
    if (for_view > 0 && !g_play.shared) {
        g_play.on = false;
        std::fprintf(stderr, "lobby: in-game: player %d's ask for this window's lobby dropped: its shared screen did not begin\n", for_player);
        return false;
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        g_play.pad_last[pad] = static_cast<std::uint16_t>(PadAlone(pad, kNoTests).buttons); // (coop-pt6c-lobbyseat: each as itself)
    }
#if DC_LOBBY_MODELS
    // the members' models, in the lobby's own blocks, where there is room (else portraits); each seated player's model locked in
    lobbymodels::GameTexturesSaid("before the lobby's models");
    {
        // (coop-lobbystall: loaded one a frame after the press, the seated players' members first: their wells fill first)
        int  members[kSeats];
        int  queued = 0;
        bool taken[kSeats] = {};
        for (int pass = 0; pass < 2; pass++) {
            for (int m = 0; m < kSeats; m++) {
                const bool seated = std::any_of(std::begin(g.seats), std::end(g.seats), [m](const Seat &seat) { return seat.present && seat.pick == m; });
                if (!taken[m] && (pass == 1 || seated)) {
                    taken[m] = true;
                    members[queued++] = m;
                }
            }
        }
        for (int m = 0; m < kSeats; m++) {
            g.card_state[m] = -1;
        }
        g_play.models = !Mutated("play_models_off") && lobbymodels::OpenInPlay(members, queued, g_play.models_why);
        for (int s = 0; s < kSeats && g_play.models; s++) {
            if (g.seats[s].present && g.seats[s].pick >= 0) {
                lobbymodels::SetLocked(g.seats[s].pick, true);
            }
        }
        std::fprintf(stderr, "lobby: in-game: the wells show %s%s\n", g_play.models ? "the members' models" : "the members' portraits: ",
                     g_play.models ? "" : g_play.models_why.c_str());
    }
#endif
    int       players[kSplitMaxViews] = {};
    const int split = SplitPanePlayers(players);
    std::fprintf(stderr, "lobby: in-game lobby opened by player %d (mode %d, %s, rows %zu)\n", for_view > 0 ? for_player : coop::OwnPlayer().or_host().n(),
                 (int) mode, split > 0 ? ("split screen of " + std::to_string(split)).c_str() : "its own window", PlayRows().size());
    if (for_view > 0) {
        std::fprintf(stderr, "lobby: in-game: the window's lobby is this copy's (view 0, %s): opened on view %d's ask\n",
                     g.guest || coop::LinkPlayer().joiner() ? "a joined PC's guest lobby" : "the host's full lobby", for_view);
    }
    std::fprintf(stderr, "lobby: in-game open took %.1f ms on the game thread\n",
                 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pressed).count());
    return true;
}
} // namespace

bool PlayingOpen() {
    if (Active() || g_play.on || Mutated("ingame_lobby_off")) { // (DC_LOBBY_MUTATE=ingame_lobby_off, the row's twin: nothing opens)
        return false;
    }
    // coop-pt4lobbyshape (Jep's playtest 4 #3, 12-02: player 2 split with player 1 opened a guest's lobby on her own copy, where player 3
    // could not join and the layout did not change; "the people in the splitscreen session should open up the same lobby since they all
    // control it together"): the lobby is the window's, chosen by the window, never by a player's number: on a split window it is view 0's
    // (the window's lead copy: on the host's PC the host's full lobby, on a joined PC that PC's guest lobby), whichever pane opens it. A view
    // past 0 asks view 0 (PlayingFrame there opens it, this copy held under it as a pane-mate). A Multiwindow window is a PC of its own
    // (its own copy's simplified lobby, as before). DC_LOBBY_MUTATE=lobby_opener_copy (twin): the opener's own copy's lobby, as before.
    if (SplitView() && SplitViewIndex() != 0 && !Mutated("lobby_opener_copy")) {
        const bool asked = SplitLobbyAsk();
        std::fprintf(stderr, "lobby: in-game: view %d's player %s\n", SplitViewIndex(),
                     asked ? "asks this window's lead copy (view 0) for the window's lobby" : "gets no lobby: view 0 cannot take an ask now");
        return asked;
    }
    return PlayingOpenHere(-1, 0);
}

bool PlayingOutlived();

// coop-pt4lobbyshape: each frame on a split window's view 0 (the game loop, after the mode's frame): a pane-mate's ask opens the window's
// lobby here, in play; one opened so is stepped and drawn here each frame its own menu (if open) did not already.
void PlayingFrame() {
    if (!SplitView() || SplitViewIndex() != 0) {
        return;
    }
    int player = 0;
    if (const int view = SplitLobbyTakeAsk(&player); view > 0) {
        const bool in_play = mode == GAME_MODE_EDIT || mode == GAME_MODE_DUNGEON;
        if (!in_play || Active() || g_play.on) {
            std::fprintf(stderr, "lobby: in-game: player %d's ask for this window's lobby dropped (%s)\n", player,
                         !in_play ? "this copy is not in play" : g_play.on ? "its lobby is open already" : "the pre-game lobby is up");
        } else {
            PlayingOpenHere(view, player);
        }
    }
    if (!g_play.on || g_play.for_view <= 0 || PlayingOutlived()) {
        return;
    }
    const std::int64_t now = static_cast<std::int64_t>(dc::app::GameFrameCount());
    if (g_play.stepped != now) {
        PlayingStep();
    }
    if (g_play.on && g_play.drawn_frame != now) {
        PlayingDraw();
    }
}

bool PlayingOutlived();

bool PlayingHidesHud(const char *what) {
    if (PlayingOutlived() || !g_play.on || Mutated("hud_over_lobby")) {
        return false;
    }
    COOP_LOCAL_FN(log) static std::string said;
    if (said.find(std::string(what) + ";") == std::string::npos) {
        said += std::string(what) + ";";
        std::fprintf(stderr, "lobby: in-game: %s hidden under the lobby's screen\n", what);
    }
    return true;
}

bool PlayingActive() {
    PlayingOutlived();
    return g_play.on;
}

// The in-game screen ends: its models given back, the split screen's shared screen ended.
void PlayingShut() {
    g_play.on = false;
    g.conn = -1;
    g.on_layout = false;
    g.code_open = false;
    if (g_play.shared) {
        SplitLobbySpanEnd();
    }
#if DC_LOBBY_MODELS
    if (g_play.models) {
        lobbymodels::Close();
        g_play.models = false;
        lobbymodels::GameTexturesSaid("after the lobby's models closed");
    }
#endif
}

// The in-game screen closes (Circle).
void PlayingClose(int by) {
    SoundMove();
    PlayingShut();
    std::fprintf(stderr, "lobby: in-game lobby closed by player %d\n", by);
}

// coop-quitgone (the sweep of Jep's playtest 1): the screen lives only while the menu it lies over steps it (the ring's step, PlayingStep).
// A menu closed under it (player 2 left his linked town: his town menu's local engine ends, coop_townmenu HisEnd "the town changed") left it
// on: it hid the party rows and notices for good and kept its models' texture blocks, and his next ring showed it again instead of his menu.
// Ended here once its menu has not stepped it for more than 2 frames. DC_LOBBY_MUTATE=lobby_outlives_menu (twin): kept on, as before.
bool PlayingOutlived() {
    const std::int64_t now = static_cast<std::int64_t>(dc::app::GameFrameCount());

    if (!g_play.on || now - g_play.stepped <= 2 || Mutated("lobby_outlives_menu")) {
        return false;
    }
    std::fprintf(stderr, "lobby: in-game lobby closed: the menu under it closed (%lld frames unstepped)\n", static_cast<long long>(now - g_play.stepped));
    PlayingShut();
    return true;
}

void PlayingStep() {
    if (!g_play.on) {
        return;
    }
    g_play.stepped = static_cast<std::int64_t>(dc::app::GameFrameCount());
    g_play.frames++;
#if DC_LOBBY_MODELS
    // coop-lobbystall: the next member's model, one a frame; a seated player's member locked in as it comes
    if (g_play.models) {
        if (const int m = lobbymodels::LoadNext(); m >= 0) {
            for (const Seat &seat : g.seats) {
                if (seat.present && seat.pick == m) {
                    lobbymodels::SetLocked(m, true);
                    break;
                }
            }
        }
    }
#endif
    if (g_play.frames == 1) {
        g.note.clear();
        g.note_frames = 0;
    } else if (g.note_frames > 0 && --g.note_frames == 0) {
        g.note.clear();
    }
    StepPlayingSeats();
    Pad pad = PlayPad();
    // a pane-mate's presses are the lobby's own (any split player moves its rows, changes the layout, closes it)
    int                 from = 0;
    const std::uint32_t mates = g_play.shared ? SplitLobbyTakeForwarded(&from) : 0u;
    if (mates != 0) {
        const int map[][2] = {{kLobbyUp, PAD_UP}, {kLobbyDown, PAD_DOWN}, {kLobbyLeft, PAD_LEFT}, {kLobbyRight, PAD_RIGHT}, {kLobbyCross, PAD_CROSS},
                              {kLobbyCircle, PAD_CIRCLE}};
        for (const auto &m : map) {
            pad.down |= (mates & static_cast<std::uint32_t>(m[0])) != 0 ? m[1] : 0;
        }
        std::fprintf(stderr, "lobby: in-game: player %d's presses (pane-mate) taken by the shared lobby: %u\n", from, mates);
    }
    // (DC_SPLIT_TEST_TYPE=CODE, view 0 of a split screen: once the code entry opens, CODE's keys and Return come as the owner forwards
    // them, a key every 6 frames: held 3, let go 3)
    if (static const char *const typed = TestEnv("DC_SPLIT_TEST_TYPE"); typed != nullptr && g.code_open) {
        COOP_LOCAL_FN(test) static int  frame = 0;
        const int   i = frame / 6;
        const int   n = static_cast<int>(std::strlen(typed));
        const auto  scan = [&](int k) {
            const char c = k < n ? typed[k] : '>';
            return c == '>' ? SDL_SCANCODE_RETURN : c >= 'A' && c <= 'Z' ? static_cast<SDL_Scancode>(SDL_SCANCODE_A + (c - 'A')) : c == '0' ? SDL_SCANCODE_0
                                                                                                  : static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (c - '1'));
        };
        if (i <= n) {
            SplitTestForwardKey(scan(i), frame % 6 < 3);
            if (frame % 6 == 0) {
                std::fprintf(stderr, "lobby: in-game: test: the owner forwards key %c\n", i < n ? typed[i] : '>');
            }
        }
        frame++;
    }
    if (!ConnOld()) {
        // coop-connpanel: the pre-game lobby's own keys (the Connection panel, its code window, the layout under the cards), Circle closes
        if (StepConnection(pad, false)) {
            return;
        }
        if (pad.Down(PAD_CIRCLE)) {
            PlayingClose(mates != 0 && (mates & kLobbyCircle) != 0 ? from : coop::OwnPlayer().or_host().n());
        }
        return;
    }
    if (g.code_open) {
        StepCodeEntry(pad);
        return;
    }
    const std::vector<PlayRow> rows = PlayRows();
    g_play.row = std::clamp(g_play.row, 0, static_cast<int>(rows.size()) - 1);
    const PlayRow row = rows[static_cast<std::size_t>(g_play.row)];
    int           players[kSplitMaxViews] = {};
    const int     split = SplitPanePlayers(players);

    if (pad.Down(PAD_CIRCLE) || (pad.Down(PAD_CROSS) && row == PlayRow::Close)) {
        PlayingClose(mates != 0 && (mates & kLobbyCircle) != 0 ? from : coop::OwnPlayer().or_host().n());
        return;
    }
    if (pad.Down(PAD_UP) || pad.Down(PAD_DOWN)) {
        g_play.row = (g_play.row + (pad.Down(PAD_DOWN) ? 1 : static_cast<int>(rows.size()) - 1)) % static_cast<int>(rows.size());
        SoundMove();
        return;
    }
    if (row == PlayRow::Layout && (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT))) {
        const std::vector<SplitLayout> offered = SplitLayoutsFor(split);
        const auto                     at = std::find(offered.begin(), offered.end(), SplitLayoutNow());
        int                            i = at == offered.end() ? 0 : static_cast<int>(at - offered.begin());
        i = (i + (pad.Down(PAD_RIGHT) ? 1 : static_cast<int>(offered.size()) - 1)) % static_cast<int>(offered.size());
        if (SplitSetLayout(offered[static_cast<std::size_t>(i)])) {
            SoundMove();
            std::fprintf(stderr, "lobby: in-game: player %d picks the layout %s (%s)\n", coop::OwnPlayer().or_host().n(),
                         SplitLayoutKey(offered[static_cast<std::size_t>(i)]), LayoutName(offered[static_cast<std::size_t>(i)], players).c_str());
        }
        return;
    }
    if (pad.Down(PAD_CROSS)) {
        if (row == PlayRow::FriendCode) {
            SoundPick();
            g.code_open = true;
            g.code_text = g.friend_code;
            g.code_letter = 0;
            std::fprintf(stderr, "lobby: in-game: friend's code entry opened\n");
        } else if (row == PlayRow::Steam) {
            SteamSelect();
        }
    }
}

// coop-ingamelobby part 2, stage 1 (the developer, 11-20: "MULTIPLAYER opens the REAL pre-game lobby screen ... in a playing mode that
// replaces the view while open"): the lobby's own screen, not a box over the ring (the own-UI rule: the box drew over the game's menu).
// An opaque backdrop takes the view (the menu still draws beneath it: its draw steps state the copies share); on it the lobby's header,
// its six seat cards (in play: each player's name and how they are connected) and six slot boards, and the in-game rows (LAYOUT for a
// split screen's players, the host's network rows, CLOSE) where the hints stand, each value measured to its panel.
// DC_LOBBY_MUTATE=ingame_box (twin): the box over the menu, as before.
static void PlayingDrawBox(const std::vector<PlayRow> &rows, const int players[kSplitMaxViews]);

void PlayingDraw() {
    if (PlayingOutlived() || !g_play.on) {
        return;
    }
    g_play.drawn_frame = static_cast<std::int64_t>(dc::app::GameFrameCount());
    // coop-lobbystall: the open's stall, by numbers: the press to the screen's first frame, and the longest gap between its first 30 frames
    // (the press's own frame and the faces built at the first draws included)
    if (const auto now = std::chrono::steady_clock::now(); g_play.draws < 30) {
        const double since = std::chrono::duration<double, std::milli>(now - (g_play.draws == 0 ? g_play.pressed : g_play.drawn)).count();
        g_play.longest = std::max(g_play.longest, since);
        if (since > 34.0) { // (past a 30 Hz frame: which frame, and how much of it the lobby's own draw before it took)
            std::fprintf(stderr, "lobby: in-game open: frame %d after the press took %.1f ms (the lobby's draw before it %.1f ms)\n", g_play.draws, since,
                         g_play.draw_ms);
        }
        if (g_play.draws == 0) {
            std::fprintf(stderr, "lobby: in-game first frame %.1f ms after the press\n", since);
        }
        g_play.drawn = now;
        if (++g_play.draws == 30) {
            std::fprintf(stderr, "lobby: in-game open: longest frame %.1f ms from the press through its first 30 frames\n", g_play.longest);
        }
    }
    struct DrawTimer { // (this draw's own time, for the next frame's line)
        std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
        ~DrawTimer() { g_play.draw_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
    } draw_timer;
    const std::vector<PlayRow> rows = PlayRows();
    int                        players[kSplitMaxViews] = {};
    SplitPanePlayers(players);
    if (Mutated("ingame_box")) {
        PlayingDrawBox(rows, players);
        return;
    }
    PlayingSeatHere();
    PlayingSeatsHold();
    if (!g_play.seats_said) {
        g_play.seats_said = true;
        for (int s = 0; s < kSeats; s++) {
            if (g.seats[s].present && g.seats[s].pick >= 0 && g.seats[s].pick < 6) {
                std::fprintf(stderr, "lobby: in-game: seat %d shows %s\n", s + 1, kMembers[g.seats[s].pick]);
            }
        }
    }
    const int alpha = 128;

    const auto part_at = [] { return std::chrono::steady_clock::now(); };
    const auto part_ms = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };
    const auto t0 = part_at();
    setbilinear(1);
    Fill(-400, -40, 1440, 560, kBlack, 128); // (the view replaced, the widest window's too: the game and its menu are under it)
    if ((g.guest || g.local_only) && ConnOld()) {
        Plate(kLeft, kHeaderY, kSeats * kPitch - 4, kHeaderH, alpha);
        DrawVersion(alpha);
        TextColour("MULTIPLAYER", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
        Text(g.guest ? SeatName(0) + "'s game, playing" : "Everyone plays on this PC", kLeft + 18, kHeaderY + 34, alpha, kBodySize);
    } else {
        DrawHeader(alpha);
    }
    const auto t1 = part_at();
    for (int s = 0; s < kSeats; s++) {
        DrawSeat(s, alpha);
    }
    const auto t2 = part_at();
    bool stepped[kSeats] = {};
    for (int s = 0; s < kSeats; s++) {
        const int  member = SlotMember(s);
        const bool step = member >= 0 && !stepped[member];
        if (member >= 0) {
            stepped[member] = true;
        }
        DrawSlot(s, alpha, step);
    }
    const auto t3 = part_at();
    if (!ConnOld()) {
        // coop-connpanel (Jep 11-21: "mimics the pre-game lobby almost exactly"): its hints and note windows, the code window
        DrawHints(alpha);
        DrawNote(alpha);
        DrawCodePopup(alpha);
        if (const auto t4 = part_at(); part_ms(t0, t4) > 10.0 && g_play.draws <= 30) {
            std::fprintf(stderr, "lobby: in-game draw %.1f ms: header %.1f, seats %.1f, slots %.1f, hints %.1f\n", part_ms(t0, t4), part_ms(t0, t1),
                         part_ms(t1, t2), part_ms(t2, t3), part_ms(t3, t4));
        }
        for (int s = 0; s < kSeats; s++) {
            LayoutPart("seat" + std::to_string(s + 1), kLeft + s * kPitch, kSeatY, kColumn, kSeatH);
        }
        LayoutSaid("in-game");
        if (COOP_LOCAL_FN(log) static int said = -1; said != g.conn || g_play.frames % 120 == 1) {
            said = g.conn;
            // (on row 0: the seat cards have the cursor; 1.. the panel's cells)
            std::fprintf(stderr, "lobby: in-game lobby drawn: %d rows, on row %d, layout %s (the lobby's screen, the view replaced)\n", ConnPanel() ? ConnCellCount() : 0,
                         g.conn + 1, SplitLayoutKey(SplitLayoutNow()));
        }
        if (static const char *const shot = TestEnv("DC_LOBBY_TEST_SHOT"); shot != nullptr && g_play.frames == 60) {
            NetplayTestShot(shot);
            std::fprintf(stderr, "lobby: test shot written to %s (the in-game screen)\n", shot);
        }
        return;
    }
    // the rows, in the hints' panel
    Plate(kHintX, kHintY, kHintW, kHintH, alpha);
    constexpr int kRowH = 20;
    const int     right = kHintX + kHintW - 10;
    int           y = kHintY + 8;
    std::string   extents;
    for (std::size_t i = 0; i < rows.size(); i++, y += kRowH) {
        const bool  on = static_cast<int>(i) == g_play.row;
        std::string label, value;
        switch (rows[i]) {
            case PlayRow::Layout:
                label = "LAYOUT";
                value = "< " + LayoutName(SplitLayoutNow(), players) + " >";
                break;
            case PlayRow::MyCode:
                label = "NAT CODE";
                value = CodeWord();
                break;
            case PlayRow::FriendCode:
                label = "FRIEND'S CODE";
                value = FriendLine();
                break;
            case PlayRow::Steam:
                label = "STEAM INVITES";
                value = Mutated("status_old") ? (g.steam_asked ? "on" : g.steam_waiting ? "starting..." : "off") : InvitesWord(SteamInvites());
                break;
            case PlayRow::Close:
                label = "CLOSE";
                break;
        }
        if (on) {
            Fill(kHintX + 6, y - 2, kHintW - 12, kRowH - 2, kDim, 0x30);
        }
        TextColour(label, kHintX + 14, y, on ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, kBodySize);
        // the value right-aligned to the panel, at the largest size that fits beside its label
        const int room = right - (kHintX + 14 + WordWidth(label, kBodySize) + 10);
        float     size = kBodySize;
        for (const float tried : {kBodySize, kSmallSize, 0.46f, 0.40f}) {
            size = tried;
            if (WordWidth(value, tried) <= room) {
                break;
            }
        }
        if (!value.empty()) {
            Text(value, right, y + (size < kBodySize ? 2 : 0), alpha, size, dc::ui::Alignment::Right);
            RowSaid(("in-game " + label).c_str(), value, right - WordWidth(value, size), size, right);
        }
        char part[160];
        std::snprintf(part, sizeof part, "%s'%s' %d..%d (size %.2f); ", extents.empty() ? "" : "", label.c_str(), right - WordWidth(value, size), right, size);
        extents += part;
    }
    // the note panel: the in-game screen's own words (the pre-game lobby's note says "Start when ready" and draws its START pill)
    MessageWindow(kNoteX, kNoteY, kNoteW, kNoteH, alpha);
    // (two lines, each at the largest size that fits the panel: the buttons' icons draw wider than their words)
    const std::string hint_lines[2] = {g.code_open ? (Mutated("status_old") ? "{dpad-updown} Letter   {cross} Punch" : "{dpad-updown} Letter   {cross} Connect") : "{dpad-updown} Row   {cross} Choose",
                                       g.code_open ? "{circle} Cancel" : "{circle} Back"};
    std::string       hint_extents;
    for (int line = 0; line < 2; line++) {
        float size = kSmallSize;
        for (const float tried : {kSmallSize, 0.46f, 0.40f, 0.34f}) {
            size = tried;
            if (WordWidth(hint_lines[line], tried) <= kNoteW - 32) {
                break;
            }
        }
        Text(hint_lines[line], kNoteX + 16, kNoteY + 8 + line * 24, alpha, size);
        hint_extents += "'" + hint_lines[line] + "' " + std::to_string(kNoteX + 16) + ".." + std::to_string(kNoteX + 16 + WordWidth(hint_lines[line], size)) + "; ";
    }
    if (static const bool words = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1"); words) {
        COOP_LOCAL_FN(log) static std::string said_hints;
        const std::string  line = hint_extents + "panel " + std::to_string(kNoteX) + ".." + std::to_string(kNoteX + kNoteW);
        if (line != said_hints) {
            said_hints = line;
            std::fprintf(stderr, "lobby: in-game hints: %s\n", line.c_str());
        }
    }
    if (COOP_LOCAL_FN(log) static int said = -1; said != g_play.row || g_play.frames % 120 == 1) {
        said = g_play.row;
        std::fprintf(stderr, "lobby: in-game lobby drawn: %zu rows, on row %d, layout %s (the lobby's screen, the view replaced)\n", rows.size(), g_play.row,
                     SplitLayoutKey(SplitLayoutNow()));
    }
    // (DC_LOBBY_TEST_SHOT=PATH: the in-game screen's 60th frame written to PATH, once, as the pre-game lobby's own hook)
    if (static const char *const shot = TestEnv("DC_LOBBY_TEST_SHOT"); shot != nullptr && g_play.frames == 60) {
        NetplayTestShot(shot);
        std::fprintf(stderr, "lobby: test shot written to %s (the in-game screen)\n", shot);
    }
    // (DC_LOBBY_TEST_CARD_WORDS=1: the rows' values against their panel, once a change)
    if (static const bool words = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1"); words) {
        COOP_LOCAL_FN(log) static std::string said_rows;
        const std::string line = extents + "panel " + std::to_string(kHintX) + ".." + std::to_string(kHintX + kHintW);
        if (line != said_rows) {
            said_rows = line;
            std::fprintf(stderr, "lobby: in-game rows: %s\n", line.c_str());
        }
    }
}

// The old box (the twin's, ingame_box).
static void PlayingDrawBox(const std::vector<PlayRow> &rows, const int players[kSplitMaxViews]) {
    constexpr int kX = 90, kY = 70, kW = 460, kRowH = 26;
    const int     alpha = 0x80;
    int           seats = 0;
    for (int s = 0; s < kSeats; s++) {
        seats += g.seats[s].present ? 1 : 0;
    }
    const int h = 80 + (seats + (g.seats[0].present ? 0 : 1)) * 18 + static_cast<int>(rows.size()) * kRowH;
    Fill(0, 0, 640, 448, kBlack, 0x50);
    Fill(kX, kY, kW, h, kBlack, 0x70);
    Frame(kX, kY, kW, h, 2, kDim, alpha);
    TextColour("MULTIPLAYER", kX + 16, kY + 10, dc::ui::ColorGold, alpha, 1.0f);
    int y = kY + 40;
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present) {
            SeatKindSaid(s);
            Text(SeatLine(s), kX + 20, y, alpha, 0.8f);
            y += 18;
        }
    }
    y += 10;
    for (std::size_t i = 0; i < rows.size(); i++, y += kRowH) {
        const bool on = static_cast<int>(i) == g_play.row;
        if (on) {
            Fill(kX + 8, y - 3, kW - 16, kRowH - 2, kDim, 0x30);
        }
        const char *label = rows[i] == PlayRow::Layout ? "LAYOUT" : rows[i] == PlayRow::MyCode ? "NAT CODE" : rows[i] == PlayRow::FriendCode ? "FRIEND'S CODE"
                          : rows[i] == PlayRow::Steam ? "STEAM INVITES" : "CLOSE";
        const std::string value = rows[i] == PlayRow::Layout ? "< " + LayoutName(SplitLayoutNow(), players) + " >" : rows[i] == PlayRow::MyCode ? std::string(NetplayLobbyCode())
                                : rows[i] == PlayRow::FriendCode ? FriendLine() : std::string();
        TextColour(label, kX + 20, y, on ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, 0.9f);
        Text(value, kX + 170, y, alpha, rows[i] == PlayRow::FriendCode ? 0.75f : 0.9f);
    }
}

} // namespace lobby
} // namespace coop

std::uint16_t CoopLobbyTestGuestDown() {
    return coop::lobby::g.guest ? coop::lobby::g.test_down : 0;
}
