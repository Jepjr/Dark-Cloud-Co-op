#pragma once

// coop-splitscreen (the developer 11-20, option B; built on coop-splitspike's transport): split screen in ONE OS window.
//
// Roles (a role in code, never "player 1"):
//   window owner - the helper: the game exe started with DC_SPLIT_WINDOW=<session>, which loads no game. It owns the only
//                  window (taskbar, Alt-Tab, fullscreen), lays the panes out, asks each view for the display frame it shows
//                  next (pull pacing through the shared header), composes the panes and the spanning top layer, and shows
//                  "PLAYER n DISCONNECTED" on a dead view's pane.
//   view         - every player's game copy, player 1's included: no visible window; it renders what the owner asks for
//                  (link tick N, alpha a) at its pane's size, offscreen, and publishes it through the transport. View 0 is
//                  the lockstep clock the owner paces every view by (its newest tick and when it began).
// DC_SPLIT=<session>: the shared mapping's name (one per session). DC_SPLIT_VIEW=<i>: this copy's view (0-based; view 0 starts
// the window owner). DC_SPLIT_VIEWS=<n>: the panes laid out (view 0 says, 1..kSplitMaxViews). DC_SPLIT_TEST_LAYOUT=<key>: the first layout (tests; the lobby's LAYOUT row picks it in play)
// (default side by side). DC_SPLIT_VERIFY=1: hash every published / composed pane. Nothing goes through netplay: presentation
// never writes lockstep state.

#include "coop/player_no.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gfx/gfx.hpp"

inline constexpr int kSplitMaxViews = 4; // up to 4 split views on one window (design-for-six: 2x2; no 2-only assumptions)

enum class SplitRole { None, WindowOwner, View };

SplitRole SplitRoleNow();
inline bool SplitWindowOwner() { return SplitRoleNow() == SplitRole::WindowOwner; }
inline bool SplitView() { return SplitRoleNow() == SplitRole::View; }
// coop-seatkind: this PC, as the game's copies on it know it: a random number the first copy draws, the same for every copy on this
// PC's desktop (a named mapping), so a seat's PC tells "on this PC" from "online" and says nothing of the PC.
// DC_LOBBY_TEST_PC=<word> (tests): the copy is on another PC of that name (its own number).
std::uint64_t ThisPcId();

// coop-forwardtype (the developer 11-21: the in-game lobby's FRIEND'S CODE took no typing): on view 0, a key the owner's window forwards
// is held now (the session's key_bits: SDL_GetKeyboardState never sees forwarded keys). SplitTestForwardKey: a test's key, written as the
// owner writes them.
bool SplitForwardedKeyHeld(int scancode);
void SplitTestForwardKey(int scancode, bool down);

// coop-ingamelobby part 2, stage 3: the in-game lobby on a split screen is the shared screen. Its opener's copy begins it (true: shared,
// its view across the window) and ends it; every other split copy is held while it is open (its player in a menu, its own game given no
// press) and sends its player's presses for it (SplitLobbyPad bits), which the opener's lobby takes as its own.
enum SplitLobbyPad : std::uint32_t { kLobbyUp = 1, kLobbyDown = 2, kLobbyLeft = 4, kLobbyRight = 8, kLobbyCross = 16, kLobbyCircle = 32 };
bool          SplitLobbySpanBegin(int for_view = -1); // (for_view: the pane-mate whose ask view 0 answers, coop-pt4lobbyshape)
void          SplitLobbySpanEnd();
bool          SplitHeldByLobby();
void          SplitFrameEnd(); // (the game loop's, each frame before it is shown: the held card, view 0's window lobby)
bool          SplitFirstLoadCardHeld(); // coop-splitcard: view 0's card held over its first play till every pane plays (its pad at rest)
void          SplitLobbyForward(std::uint32_t pressed);
std::uint32_t SplitLobbyTakeForwarded(int *player);
// coop-pt4lobbyshape: a split window's lobby is view 0's whoever opens it: a view past 0 asks (held till it opens), view 0 takes the ask
// (the asking view, its player in *player; -1 none).
bool          SplitLobbyAsk();
int           SplitLobbyTakeAsk(int *player);
// This copy is a view now (a lobby hand-over makes player 1's copy one at run time).
int SplitViewIndex();

// The layouts (the developer 11-20, the lobby's LAYOUT row). The split players in join order on this screen are the panes 0, 1, 2, ... (their
// views). 2 panes: SideBySide (default) or TopBottom ("Stacked"). 3 panes (the developer's placement rule: the 1st and 2nd on the top row, the
// 3rd below; the 1st and 3rd in the left column, the 2nd on the right): Quadrants (default: 0 TL, 1 TR, 2 BL, BR empty); Wide0/1/2
// (that player across a full-width strip: Wide0 = 0 top, 1 BL, 2 BR; Wide1 = 1 top, 0 BL, 2 BR; Wide2 = 0 TL, 1 TR, 2 bottom);
// Tall0/1/2 (a full-height strip: Tall0 = 0 left, 1 TR, 2 BR; Tall1 = 0 TL, 2 BL, 1 right; Tall2 = 0 TL, 1 BL, 2 right).
// A layout that does not fit the pane count falls back to that count's default. 4+ panes: the grid.
enum class SplitLayout : std::uint32_t {
    SideBySide = 0,
    TopBottom = 1,
    Quadrants = 2,
    Wide0 = 3,
    Wide1 = 4,
    Wide2 = 5,
    Tall0 = 6,
    Tall1 = 7,
    Tall2 = 8,
};
// The layouts a count of panes offers (its default first), and a layout's name ("side by side", "stacked", "quadrants",
// "player 2 wide" with `player` its pane's player number, ...).
std::vector<SplitLayout> SplitLayoutsFor(int panes);
const char *SplitLayoutKey(SplitLayout layout); // ("side", "stacked", "quadrants", "wide0", ..., "tall2": logs and test hooks)
// This session's layout now; a split player's pick (any view's copy: the shared header; the owner lays the panes out again).
SplitLayout SplitLayoutNow();
// The players (1 up) of this split screen's views still there, in pane order (join order); returns how many (0: not split).
int SplitPanePlayers(int players[kSplitMaxViews]);
bool        SplitSetLayout(SplitLayout layout);

struct SplitRect {
    int x = 0, y = 0, w = 0, h = 0;
};

// The panes of a w x h window: 1 whole; 2 side by side (8:9 halves on 16:9) or top/bottom; 3-4 in a 2x2 grid (the 4th empty
// with 3); 5-6 in 3x2. Pure (the unit test's).
std::vector<SplitRect> SplitPanes(int panes, int width, int height, SplitLayout layout);

// A frame's identity: the link tick of the list it was drawn from and the interpolation alpha (position tick - 1 + alpha).
struct SplitFrameTag {
    std::uint32_t seq = 0;      // the publisher's own count (1, 2, ...)
    std::uint32_t request = 0;  // the request it answers
    std::int64_t  tick = 0;
    float         alpha = 0.0f;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    float         render_ms = 0.0f;   // the view's display render
    float         readback_ms = 0.0f; // its ReadbackFrame
    float         copy_ms = 0.0f;     // its copy into the transport
    std::uint64_t hash = 0;           // RGB hash under DC_SPLIT_VERIFY
    std::int64_t  published_ns = 0;   // steady clock (QueryPerformanceCounter: the same in both processes)
    std::int64_t  shown_ns = 0;       // the moment it shows (its tick's start + alpha x its length), steady clock
    std::int64_t  length_ns = 0;      // a tick of its copy
    std::int64_t  newest_ns = 0;      // the latest moment its copy could show then (its newest kept tick's end)
    std::uint32_t look = 0;           // coop-p2camstart (test hook, DC_COOP_TEST_CAMFLASH): 1 inside an opening on its copy (CamFlashLookUntil)
};

struct SplitRequest {
    std::uint32_t seq = 0;
    std::int64_t  target_ns = 0; // the moment the frame is for (steady clock): the view shows its game as its window would then
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

// The frame transport, hidden so GPU external memory can replace the CPU ring later. One writer (the view) and one reader
// (the window owner) per view index; each view's frames are triple-buffered so neither side ever waits for the other.
class SplitTransport {
public:
    virtual ~SplitTransport() = default;
    // owner
    virtual void SetPane(int view, std::uint32_t width, std::uint32_t height) = 0;
    virtual void Request(int view, std::int64_t target_ns) = 0;
    // The newest frame newer than after_seq, borrowed until EndRead (pixels: RGBA8 rows, width*4 apart). False: none.
    virtual bool BeginRead(int view, std::uint32_t after_seq, SplitFrameTag &tag, const std::uint8_t *&pixels) = 0;
    virtual void EndRead(int view) = 0;
    // view
    virtual bool PaneSize(int view, std::uint32_t &width, std::uint32_t &height) = 0;
    virtual bool PendingRequest(int view, std::uint32_t after_seq, SplitRequest &request) = 0;
    virtual void Publish(int view, SplitFrameTag tag, const std::uint8_t *rgba) = 0;
    // The most pixels one pane may have (the ring's slot size).
    virtual std::uint64_t MaxPanePixels() const = 0;
};

// ---- the lobby ----
// Player 1's copy at the lobby's start (its fade's black), when seats on this PC picked Split screen: a session of `views`
// panes (this copy's and each split seat's). This copy becomes view 0; the window owner starts and takes this copy's window
// over (same place, size and fullscreen state; never two windows shown: D3 in debug\scratch\splitscreen\NOTES.md). False:
// not started (why: a few words for the lobby's note).
bool SplitStartSession(int views, char *why, std::size_t why_size);
// The session's name (DC_SPLIT for a split seat's copy); "" with none.
const char *SplitSessionName();
// coop-six wave 4 (4f, item 6): view 0 of a running session (in play: the in-game lobby's split seat) lays out one more pane: its index,
// or -1 (not view 0 of a session, or kSplitMaxViews panes already; why: a few words). The owner lays the panes out again at once.
int SplitAddView(char *why, std::size_t why_size);
// coop-v03pt2-g13: this copy runs headless (a test's: no desktop, no focus); and this split view's window (the owner's) has the keyboard focus.
bool SplitCopyHeadless();
bool SplitWindowFocused();
// coop-v03pt2-g13d: one controller = one seat across every game window of a PC (a Multiwindow pick's window is a lobby of its own): the
// PC's claimed controllers, in a block of the game's own (named by the first copy, inherited by every copy it starts: DC_LOBBY_PADS_BLOCK).
// SplitPadClaim: this copy's now (true), or another live copy's (false); SplitPadRelease: free again (this copy's own claim only);
// SplitPadHand: this copy's claim straight to the copy `pid` (a Multiwindow pick's window: never free between, Jep's playtest 3 12-01).
bool SplitPadClaim(int pad);
// coop-pt3-focusstart (Jep's playtest 3 #7, 12-01: controllers refused while another program was in front): SplitWindowInFront: this copy's
// game window has the keyboard focus (a split view's: its owner's window); SplitNoteFront (every frame, NetplayFrameStart): the PC's block
// keeps which of its game windows is in front; SplitMainTakesStart: none of them is (another program is) and this copy is the PC's main
// window (player 1's, the block's maker): a controller's Start seats here.
bool SplitWindowInFront();
void SplitNoteFront();
bool SplitMainTakesStart();
void SplitPadRelease(int pad);
void SplitPadHand(int pad, unsigned long pid);

// ---- main.cpp ----
// This process is the window owner (DC_SPLIT_WINDOW set): main.cpp asks before the config loads (a view's session is read
// after it: SessionName's "auto").
bool SplitWindowOwnerWanted();
// View: the pane size the window owner put in the shared header (waits up to 10 s for it). False: not a view.
bool SplitViewWindowSize(int &width, int &height);
// View, right after WindowInit (made hidden, as headless): a view that is not a test's headless copy plays its sounds on the
// real device (WindowInit's headless picked the silent driver).
void SplitViewWindowMade(bool headless);
// Window owner (DC_SPLIT_WINDOW set): its whole run, in place of the game's (called before any game data loads). The
// renderer's settings are the game's (present mode, layout); the owner makes its own window. Returns the exit code.
struct SplitOwnerRendererSettings {
    gfx::RendererConfig renderer;
    bool                headless = false;
    bool                offscreen = false;
    int                 width = 0;  // --width/--height (tests); 0: player 1's window's, from the header
    int                 height = 0;
};
int SplitWindowOwnerRun(SplitOwnerRendererSettings settings);
// View, each pump of the game thread: a new pane size (the window resized, a layout change) and the owner's quit.
// False: the owner asked the session to close (its window closed).
bool SplitViewPump();
// coop-b1mergehide2: this view says whether its merge is coming (and its scene's key as if together) now, not at its next pump
void SplitSceneMergeSaid();

// ---- presentation.cpp ----
// Game thread, each published tick (Async render thread): a view keeps the tick's lists for the owner's requests; view 0 also
// publishes the lockstep clock (start_ns: when the tick began on the steady clock; length_ns: a tick).
struct SplitTickFrame {
    std::int64_t        tick = 0;
    bool                span = false; // the tick drew some of the spanning top layer (SplitSpan)
    gfx::DisplayListRef list;
    gfx::DisplayListRef previous;
    gfx::DisplayListRef overlay;
    gfx::DisplayListRef fps;      // coop-splitfps: the FPS counter (Options' FPS Counter on), drawn over each frame of the pane
    std::string         fps_text; // (its text: the tests' numbers)
    bool                interpolation = true;
    std::int64_t        start_ns = 0;
    std::int64_t        length_ns = 0;
    std::int64_t        serial = 0; // (coop_split's own count of kept frames: the link tick stands still apart)
};
// Returns (coop-splitfps) the view's pane's new frames a second as the window showed them (its FPS counter's number, as a window's
// own presents are its counter's); -1 when this copy is not a view.
double SplitGameTick(const SplitTickFrame &frame);
// Render thread (the idle hook), view: serves the newest request, never blocking. Returns how long the hook may sleep (us).
int SplitViewService();

// ---- netplay_local (a split seat's copy) ----
// The environment the next started copy takes: view `view` of split session `session` (nullptr: back to none).
void SplitChildEnv(const char *session, int view);

// ---- coop_audio (each sound once: coop_audio.cpp) ----
// View 0, each step: player 1's volume, which every view plays at. The others: false until he said it.
void SplitPublishVolume(float master_volume, bool surround);
bool SplitSessionVolume(float &master_volume);
// sound.cpp: whether this copy plays the music ports (the music and the ambient loop: player 1's copy alone in split screen).
bool SplitMusicHere();
// sound.cpp's PlayedVolume (coop-splitaudio): the gain this copy plays the music ports at (1 the copy heard on its audio output,
// 0 another copy's, between them the music director's crossfade; coop_audio.cpp).
float SplitMusicGain();
// main.cpp: DC_SPLIT_PERF_LOG=1 (the tests'): the perf log (its "late" count) on, as --perf-log does.
bool SplitPerfLog();

// ---- netplay (a hung or dropped player) ----
// The link's drop detection said player `player` (1 up) is gone (its check-in unanswered, the transport closed; never a timeout of
// ours: drop-detect-probe): the owner shows PLAYER n DISCONNECTED on that player's pane, as for a copy that ended. A hung copy's
// pane keeps its last frame until then (the lockstep waits, as unsplit). Back: that player's link is up again.
// left: its own copy said Leave (its game closed, or its player quit): not a drop (coop-splitclose: player 1's closes the window).
// unheard (coop-panedropback): this copy's own link stopped hearing that player (a joiner's host), with no word of theirs: the copy cut off
// may be this one, so the owner takes it only while that player's game stands in the window too (never over a pane whose game plays on).
void SplitPlayerGone(int player, const char *why, bool left = false, bool unheard = false);
// coop-splitquit (the developer 11-20, Quit): this view's player quit the session (not player 1): its pane leaves the window (the others laid out
// again a level down: the new count's default layout) and this copy closes (its main loop's end, as a closed window). Called with the leave said. The host's quit ends a
// split view's copy the same way (the developer: every split copy of his PC ends).
void SplitViewQuits();
// coop-pt4joinflow: DC_SPLIT_MUTATE has this twin (its name) on, for a check outside coop_split.cpp.
bool SplitTwinOn(const char *name);
// Player 1 (the host) quit: every other view's pane leaves (his own back to the whole window); their copies are ended by netplay_local.
void SplitHostQuits();
void SplitPlayerBack(int player);
// View 0: the split window was closed (the owner's quit), for a wait that pumps no game loop (netplay's tick wait).
bool SplitQuitAsked();

// ---- the spanning top layer ----
// What every player's screen shows at once (a message said to everyone, the story gather's black and its waiting box, the join
// prompt, a shared area card) is drawn ONCE across the window, not once in each pane: in split screen its 2D is tagged with this
// key, left out of every view's pane, and player 1's copy (the lockstep's) draws it pane by pane at the whole window's layout,
// over black and over white (its alpha from the two), which the owner lays over each pane. Per-player things (a player's own
// menus, HUD, notices) stay in their own pane (local-first).
inline constexpr std::uint64_t kSplitSpanKey = 0x5350414e5350414eull; // 'SPANSPAN'
// RAII around such a draw (on false: nothing; not split: nothing).
class SplitSpan {
public:
    explicit SplitSpan(bool on = true);
    ~SplitSpan();
    SplitSpan(const SplitSpan &) = delete;
    SplitSpan &operator=(const SplitSpan &) = delete;

private:
    bool         on_ = false;
    gfx::Interp2D was_{};
};
// sound.cpp, each music track started (ports 0-2): one line per copy in split screen, whether it is heard here (player 1's copy)
// or muted (every other view): "split-sound: view <i> music port <p> <track>: played|muted (port volume <v>)".
void SplitMusicNote(int port, const char *track, int played_volume);

// ---- the same screen (the developer 11-20: no location line for a player on your own split screen) ----
// Whether player `player` (1 up) shares this copy's split screen: a view of the same session (the session's header lists its views'
// players; only they read it, so every pair agrees). Not split, or another player not in the session: false.
bool SplitSameScreen(int player);
bool SplitSameScreen(coop::MaybePlayer player);
// The rule for a pair, pure (the unit check's): a viewer in screen session `viewer_screen` sees another player's location line
// unless that player's session is the same one (0: on no split screen).
inline bool SplitLocationShown(unsigned viewer_screen, unsigned other_screen) {
    return viewer_screen == 0 || other_screen != viewer_screen;
}
// Test hook DC_SPLIT_TEST_SAMESCREEN=table (a view's pump): the per-pair rule's table, said once.
void SplitSameScreenTestTick();

// coop-refusedpane: the frame a seat's window shows once the host refused it (NetplaySeatRefused): black, with the reason (empty: it did not).
const gfx::DisplayListRef &SplitRefusedFrame();
