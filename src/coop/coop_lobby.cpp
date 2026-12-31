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
#include "platform/files.hpp" // coop-wholefiles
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
constexpr std::uint8_t  kLobbyVersion = 6; // 6: coop-seataddress's asker; 5: coop-hostdead's door; 2: the cards and models live (coop-lobbyleave); 3: coop-joinlobby's kTablePlaying; 4: coop-seatkind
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
    // coop-seataddress: whose copy speaks, when it speaks for a seat that is not its own (a joining PC's other controller: SendLocal): that
    // copy's identity. 0: the seat's own copy.
    std::uint64_t asker;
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
        std::chrono::steady_clock::time_point handed{}; // its copy started (coop-seatkept: KeepAskedSeats)
    } locals[kSeats];
    std::chrono::steady_clock::time_point keep_due{}; // (KeepAskedSeats' next)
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

#include "coop/coop_lobby_profiles.ipp" // (profiles)
#include "coop/coop_lobby_seats.ipp" // (local seats and the live parts)
#include "coop/coop_lobby_messages.ipp" // (the messages)
#include "coop/coop_lobby_net.ipp" // (the IP way's checks, players on this PC, the host's Friend's code)
#include "coop/coop_lobby_connection.ipp" // (the Connection panel and the scripted test presses)
#include "coop/coop_lobby_draw.ipp" // (drawing)
#include "coop/coop_lobby_step.ipp" // (opening, stepping and drawing the lobby)
#include "coop/coop_lobby_playing.ipp" // (the playing mode (the in-game lobby))
}
