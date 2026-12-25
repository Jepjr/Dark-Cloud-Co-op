#pragma once

#include "coop/game_ns.hpp"

// coop-lobby (Jep, 2026-10-30): the multiplayer lobby between the title's hosting pick
// and the game. MULTIPLAYER > HOST > START or CONTINUE picks the save first (a new game, or a slot loaded by the load
// screen), then the lobby opens over the title's backdrop: a header board, six seat cards, six character boards in party
// order and two message windows (layout C, lobby-mock-C2-host.png). Each player chooses a member with Left and Right, locks
// it with Cross (a locked member is nobody else's), unlocks with Circle; Circle while choosing asks "Leave? Yes / No" on
// that player's own seat card. When every seat present is locked the host's START lights and Start begins the game.
//
// The seat table is the host's and the only shape: six seats, no player 1 / player 2 branches. Seats past the link's
// capacity (kLinkPlayers) are drawn dimmed "coming later". Every change logs one "lobby: ..." line.
//
// Local players (game.lobby_local, DC_LOBBY_LOCAL overrides; Jep, 2026-10-30 21:42Z: both shapes, a switch to flip):
// "combined" (the default) has no LOCAL row in the title menu and any lobby takes a local player by Start on a free
// controller; "separate" keeps MULTIPLAYER > LOCAL, whose lobby is local only, and the HOST's lobby refuses local pads.

#include <cstdint>
#include <string>

namespace coop {
namespace lobby {

// coop-ingamelobby (the developer 11-20, F option B): the in-game menu's MULTIPLAYER row (above OPTIONS, every mode) opens the lobby again over
// the game, in a playing mode: its seats as they are (nobody re-picks), the LAYOUT row for a split screen's players (only theirs; its
// choices name the players on this screen), the host's networking rows (his NAT code, a friend's code, Steam invites), CLOSE. It runs
// on the opener's copy alone, over their menu, which stays open: their menu is their pause form, as before. Circle closes it.
bool PlayingOpen();
bool PlayingActive();
// coop-ingamelobby (the developer, 11-20: own-UI rule both ways): the lobby's screen replaces this copy's view now: the game's and co-op's
// notices, where-is lines and HUD overlays are not drawn (a notice is held, not lost). Says it once a draw site asks ("what": its name)
// and the screen is up. DC_LOBBY_MUTATE=hud_over_lobby (twin): they draw over it, as before.
bool PlayingHidesHud(const char *what);
void PlayingStep();
void PlayingDraw();
// coop-pt4lobbyshape: each game frame (the game loop, after the mode's frame): on a split window's view 0, a pane-mate's ask opens the
// window's lobby here, and one opened so is stepped and drawn (its asker's menu is on another copy).
void PlayingFrame();

constexpr int kSeats = 6;
// The link's capacity: seats past it are dimmed "coming later" until the N-player link exists (plan 4.6).
constexpr int kLinkPlayers = 2;

// Where local players come in (plan 4.1).
enum class LocalShape { Combined, Separate };
LocalShape Local();
const char *LocalName(LocalShape shape);

struct Seat {
    bool          present = false;
    bool          local = false;   // a player on this PC (the host's own seat too)
    std::uint64_t identity = 0;    // SteamID or player_id (stage 5); 0 not known
    std::string   name;            // the profile name (stage 5); "Player N" until then
    int           hover = -1;      // the member the seat's hand is on while choosing
    int           pick = -1;       // the member locked, -1 none
    bool          leaving = false; // the "Leave?" question is up on the seat's card
    bool          leave_yes = false;
    bool          naming = false;  // the card asks for the seat's profile (plan 4.10)
    bool          active = false;  // lit: its player pressed Start on their controller (Jep, 2026-10-31)
    // This copy's own profile ask: the profile shown (past the last: "New"), and a new name being typed.
    int           profile = 0;
    bool          typing = false;
    std::string   entry;
    int           letter = 0;
    // A player on this PC (plan 4.6): its controller, the split / multi screen question, its own window's copy started and
    // not yet joined; its locking Cross let go (a swing only after it, as the host's own seat's attack_armed).
    int           pad = -1;
    bool          screen_ask = false;
    bool          screen_multi = true;
    bool          awaiting_copy = false;
    bool          armed = true;
    // coop-lobbyleave (Jep's pack 8 playtest, 2026-11-04: neither saw the other's card or locked model move): its locked
    // model's stick and swing (a seat played here: as its player drives it; another copy's: as that copy sent it), and
    // another copy's naming card as that copy shows it (its profile, or the name being typed when shown_typing).
    float         drive_x = 0.0f;
    float         drive_y = 0.0f;
    bool          drive_attack = false;
    std::string   shown;
    bool          shown_typing = false;
    // coop-seatkind: the PC its player's copy is on (ThisPcId; 0 not known yet) and whether that copy is a split screen pane
    std::uint64_t pc = 0;
    bool          split = false;
};

// What the lobby hands the title (Step).
enum class Result { Running, Start, Closed };

// The title's side. Pend: the hosting pick (START or CONTINUE) was made through the lobby's way, so the save's pick opens
// the lobby instead of starting the game; local_only: MULTIPLAYER > LOCAL under the separate shape.
void Pend(bool pend, bool local_only = false);
bool Pending();
// Opens the lobby once the save is known: new_game (the opening book follows the start), else the slot just loaded.
void Open(bool new_game);
bool Active();
// One frame of input; Start once the host has started (the screen has faded), Closed once it was left.
Result Step();
// Draws the lobby over the title's backdrop (after the 3D pass and the fog), the title's feedback under it (coop-pt3models: the
// title skips its own while the lobby is up).
void Draw();
// coop-lobbycards2 test hook (DC_LOBBY_TEST_WELLS): a Multi-player submenu row drawn this frame (title_mpmenu.cpp TitleMpDraw), by
// its row; kept while the lobby is up, said against the card wells by its next Draw.
void TitleRowDrawn(int row);
// coop-lobbycards3 test hook (DC_LOBBY_TEST_WELLS): the card sheets' view (coop_lobby_models.cpp DemoDraw, DC_LOBBY_MODELS_DEMO=lobby)
// draws its wells this frame, where the lobby's are: the submenu rows drawn after them (TitleRowDrawn), the frame before's said
// against them here, once a change.
void DemoWellsDrawn();
// coop-lobbycards3 test hook (DC_LOBBY_TEST_WELLS): the title's pointing hand drawn this frame at (x, y), 32 square (title_mpmenu.cpp TitleMpHand), said
// with the card sheets' rows.
void TitleHandDrawn(int x, int y);
// coop-pt3models test hook (DC_LOBBY_TEST_GHOST, coop_lobby.cpp): after each frame, outside it (CoopWorldsAfterFrame).
void TestGhostAfterFrame();

// The link's side (netplay.cpp): the host lobby listens (its socket read from the link's tick while no link runs); a
// "BLCD" datagram for the lobby (true when it was one, consumed); each frame's sends and timeouts; whether the lobby last
// shown was a guest's (the title's menu then stays at JOIN's level).
bool Listening();
bool Receive(std::uint32_t magic, const void *data, int size);
void NetTick();
bool WasGuest();
// coop-lobbyleave: a guest's lobby is up on this copy (its join waits there for the host's start; only its Leave? gives the
// join up, never the title's Circle cancel).
bool GuestIn();

// The host, as a player links after the lobby (or with none): the member it plays by plan 4.5 (the one it had if free, else
// the first free usable one in party order), logged "lobby: late join ...". Its apply goes with coop-localmenu's command
// channel (a change after the host's checkpoint stays in lockstep only as a command); until then the game's own choice holds.
// coop-soak3seat (the 3-copy soak's seeds 20261124001/015, 11-24): player is the joiner's player number when the link knows it
// (2-6): its seat is player - 1, the seat the lobby aims each player at (AimSeat), so the seat's member record (coop::Member) is its
// own. 0: the first open seat, as before.
int LateJoin(std::uint64_t identity, int player = 0);
// coop-strangerseat: this player's join gave its own character on every copy: the one kept for its seat is its own from here.
void SeatMemberGiven(int player);

// coop-joinlobby: a joiner's link Hellos wait while its card is open (the host's game has not accepted its pick yet, and no
// lobby of the host's started); its card closes as the host's table accepts it. The host: the pick LateJoin took for the
// joiner (its member, its profile's name), once, for the catch-up's last blob (false: none to carry).
bool JoinHoldsHello();
// coop-seat3: this joining copy's seat came from the host's lobby as it started (not a card into a game under way).
bool JoinedAtStart();
bool JoinPickTake(int &member, std::string &name);

// coop-joinname (Jep 11-16: the join and leave notices name a player by its profile, never its address): this copy's own
// profile name as the lobby shows it (its seat's, else the profile kept for its player id), "" none; and the name a seat of
// the lobby's table shows for a player id (the host's table, or a guest's copy of it), "" when no seat has that player.
std::string OwnName();
std::string NameFor(std::uint64_t identity);

// coop-playseatfree: the host's game frees player p's seat: its link called it gone (kept for its owner's identity to take back while it
// is free) or its copy was refused (freed outright). The host only; a seat of this PC or of player 1 never.
void SeatFreed(int player, bool gone, const char *why);
bool SeatHeld(int player); // somebody has that player's seat
void SeatRefused(std::uint64_t identity, const char *why); // coop-hostdead
// coop-giftgroup: whose that seat is (freed: whose it was, while they may take it back). A friend is the same one by their identity or by their profile's
// name, as their bag is (from another PC they have another identity).
struct Friend {
    std::uint64_t identity = 0;
    std::string   name;
};
Friend SeatOwner(int player);
bool   SeatHas(int player, const Friend &who);
bool   SeatNamed(int player); // somebody has it, and has said their profile

// coop-lobbyreset: the session ended on this copy (Quit Game, the ending): every seat of its table empty, as a copy that has just booted.
void SessionEnded(const char *why);

// The table, for the game after the start and for a later test: seat k's member, -1 none.
int  PickOf(int seat);
bool NewGame();

// coop-padlight: the seat (0 up) a controller of this copy plays in the open lobby, -1 none (no lobby, or no seat taken on it).
// The host's own seat plays controller 1 (its pad is not kept).
int SeatOfPad(int pad);

} // namespace lobby
} // namespace coop
