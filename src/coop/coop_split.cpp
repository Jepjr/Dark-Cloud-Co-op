#include "coop/game_ns.hpp"
#include "coop/coop_logq.hpp" // coop-loghitch: the log's own writer
#include "coop/coop_split.hpp"

// coop-splitscreen: see coop_split.hpp. DC_SPLIT / DC_SPLIT_WINDOW unset: every entry returns at once.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include <SDL3/SDL.h>

#include "platform/overlay.hpp"
#include "platform/paths.hpp"
#include "platform/config.hpp"
#include "platform/display.hpp"
#include "platform/window.hpp"
#include "platform/mouse.hpp" // coop-splitmouse: MouseOwnsCursor, MouseButtons

#include "coop/netplay.hpp"

#if defined(_WIN32)
#include <windows.h>
#include <d3d11.h>   // (coop-handoverflash's test capture only: DXGI desktop duplication, loaded at run time)
#include <dxgi1_2.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h> // (the GPU-burn test hook only)
#undef DrawState // (wingdi.h's, not gfx::DrawState)
#endif

#include "coop/coop_ready.hpp" // coop-splitgather: the story gather
#include "coop/coop_worlds.hpp" // coop-splitscene: CoopWorldsStorySceneKey
#include "coop/coop.hpp"        // coop-splitscene: CoopScreenBlack
#include "coop/coop_state.hpp" // R2: COOP_LOCAL
#include "coop/coop_lobby.hpp" // coop-pt4lobbyshape: the window's lobby (PlayingFrame)
#include "coop/coop_camtest.hpp" // coop-p2camjump: CamFlashList (test hook)
#include "nowload.hpp"           // coop-splitcard: the held area card

// coop-splitscene: a story scene's change of shape with no black within kSceneNoBlackTicks is made under the window's own short dip to black
// (B1, Jep's pick 12-09); false: it waits for a black, kScenePartTicks at most, then changes in sight (B2).
inline constexpr bool kSceneDip = true;
namespace dc::game {
extern int end_flag; // nowload.cpp: 0 while a load runs (coop-splitgather)
extern int mode;     // main.cpp: the game's mode (coop-splitfirstload)
} // namespace dc::game

namespace {

using Clock = std::chrono::steady_clock;

std::int64_t NowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
}

double MsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

const char *Env(const char *name) {
    const char *value = std::getenv(name);
    return value != nullptr && *value != '\0' ? value : nullptr;
}

int EnvInt(const char *name, int fallback) {
    const char *value = Env(name);
    return value != nullptr ? std::atoi(value) : fallback;
}

// The tests' twins, DC_SPLIT_MUTATE=<name>[,<name>]: stale (the owner takes a view's new frame every other display frame:
// repeats), divider_over (the divider drawn inside the pane to its right, over a view's frame), handle_only (a view gone by its
// process handle alone, not its exit code: the spike's late Vulkan teardown), slot_height_lost (the ring's slots sized with 1080 for every height: the developer's 2560x1440 black panes),
// strict_pane_size (the owner's pane texture the pane's own size whatever the header agreed), frame_walks (the window's frame
// walks every window on the desktop for its trace line's real count, coop-townhitch2), hide_first (coop-handoverflash: view 0's
// window hidden before the owner's is shown over it, as before: a moment of neither).
bool SplitMutated(const char *name) {
    static const std::string list = [] {
        const char *value = std::getenv("DC_SPLIT_MUTATE");
        return value != nullptr ? std::string(",") + value + "," : std::string();
    }();
    return !list.empty() && list.find(std::string(",") + name + ",") != std::string::npos;
}

bool Verify() {
    static const bool on = EnvInt("DC_SPLIT_VERIFY", 0) == 1;
    return on;
}

// coop-townhitch: the slowest SplitLog write since the window's last split-hp line, in microseconds (its log is a file the owner
// and player 1's copy share, written on the window's own thread)
std::atomic<std::int64_t> g_log_write_worst_us{0};
COOP_LOCAL(g_log_write_worst_us, "this copy's split-screen log timing (a measurement, never game state)");

// One line in one write: the owner and player 1's copy share a log (a line written in pieces by one met the other's midway).
void SplitLog(const char *format, ...) {
    // (a longer line whole: the window's second with three panes or more passes 1024, and cut there it lost its line end too: 32 seconds in one line)
    char        fixed[1024];
    std::string whole;
    const char *line = fixed;
    va_list     args, again;
    va_start(args, format);
    va_copy(again, args);
    const int n = std::vsnprintf(fixed, sizeof fixed, format, args);
    va_end(args);
    if (n >= static_cast<int>(sizeof fixed)) {
        whole.resize(static_cast<std::size_t>(n) + 1);
        std::vsnprintf(whole.data(), whole.size(), format, again);
        line = whole.c_str();
    }
    va_end(again);
    if (n > 0) {
        const std::int64_t start = NowNs();
        CoopLogWrite(stderr, line, static_cast<std::size_t>(n)); // coop-loghitch: queued
        const std::int64_t us = (NowNs() - start) / 1000;
        std::int64_t       was = g_log_write_worst_us.load(std::memory_order_relaxed);
        while (us > was && !g_log_write_worst_us.compare_exchange_weak(was, us, std::memory_order_relaxed)) {
        }
    }
}

std::string LuidHex(const std::uint8_t luid[8]) {
    char text[17];
    for (int i = 0; i < 8; i++) {
        std::snprintf(text + 2 * i, 3, "%02x", luid[i]);
    }
    return text;
}

#if defined(_WIN32)
// dwmapi.dll's calls, loaded at run time (the build links no dwmapi).
HRESULT DwmCall(const char *name, HWND window, DWORD attribute, void *value, DWORD size) {
    using GetAttr = HRESULT(WINAPI *)(HWND, DWORD, PVOID, DWORD);
    COOP_LOCAL_FN(own) static HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm == nullptr) {
        return E_FAIL;
    }
    if (std::strcmp(name, "DwmSetWindowAttribute") == 0) {
        using SetAttr = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
        COOP_LOCAL_FN(own) static auto set = reinterpret_cast<SetAttr>(reinterpret_cast<void *>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
        return set != nullptr ? set(window, attribute, value, size) : E_FAIL;
    }
    if (std::strcmp(name, "DwmFlush") == 0) {
        COOP_LOCAL_FN(own) static auto flush = reinterpret_cast<HRESULT(WINAPI *)()>(reinterpret_cast<void *>(GetProcAddress(dwm, "DwmFlush")));
        return flush != nullptr ? flush() : E_FAIL;
    }
    COOP_LOCAL_FN(own) static auto get = reinterpret_cast<GetAttr>(reinterpret_cast<void *>(GetProcAddress(dwm, "DwmGetWindowAttribute")));
    return get != nullptr ? get(window, attribute, value, size) : E_FAIL;
}
constexpr DWORD kDwmCloaked = 14; // DWMWA_CLOAKED
constexpr DWORD kDwmCloak = 13;   // DWMWA_CLOAK
#endif

// FNV-1a over the RGB of a rect of RGBA8 rows (alpha left out: it is the target's, not what a player sees).
std::uint64_t HashRgb(const std::uint8_t *rgba, std::uint32_t stride_px, std::uint32_t x, std::uint32_t y, std::uint32_t w,
                      std::uint32_t h) {
    std::uint64_t hash = 1469598103934665603ull;
    for (std::uint32_t row = 0; row < h; row++) {
        const std::uint8_t *p = rgba + (static_cast<std::size_t>(y + row) * stride_px + x) * 4;
        for (std::uint32_t col = 0; col < w; col++, p += 4) {
            hash = (hash ^ p[0]) * 1099511628211ull;
            hash = (hash ^ p[1]) * 1099511628211ull;
            hash = (hash ^ p[2]) * 1099511628211ull;
        }
    }
    return hash;
}

// ---- the shared mapping: a control block, then per view a request/answer block and a triple buffer of frames -----------
constexpr std::uint32_t kMagic = 0x53504c32; // 'SPL2'
constexpr std::uint32_t kVersion = 19; // (19: scene_coming and merge_coming, coop-b1mergehide2) // (18: scene_cover, coop-b1mergehide) // (17: the hand-over's detached and covered steps, coop-handoverflash) // (16: scene_key, scene_black and scene_view, coop-splitscene) // (15: unheard_bits, coop-panedropback) // (14: refused, coop-refusedpane) // (13: lobby_ask and lobby_for, coop-pt4lobbyshape) // (12: taken, coop-pt3-split4fps) // (11: owner_focus, coop-v03pt2-g13) // (10: first_load and in_play, coop-splitfirstload) // (9: left_bits, coop-splitclose) // (8: lobby_view and lobby_pad, coop-ingamelobby's shared screen) // (6: solo_view, coop-splitgather) // (3: the mouse, coop-splitmouse; 4: the display settings, coop-splitsettings)
constexpr int           kSlots = 3;          // triple buffer: one being written, one newest, one being read

// Hand-over (coop_split.hpp, D3 in debug\scratch\splitscreen\NOTES.md): the window owner's window replaces view 0's.
enum Handover : std::uint32_t {
    kHandoverNone = 0,      // nothing asked yet
    kHandoverWindowless = 1, // view 0 never had a window (it started as a view): the owner shows its own when ready
    kHandoverSwap = 2,       // view 0 shows a window now: the owner's replaces it (rect, fullscreen below)
    kHandoverReady = 3,      // the owner's window is made, shown cloaked, its first frame drawn
    kHandoverHidden = 4,     // view 0 hid its window (the owner's composed over it)
    kHandoverDone = 5,       // the owner's window shown
    // coop-handoverflash (Jep's 12-09 split playtest: the screen vanished and came back as the game started): view 0's window stays up,
    // its last frame on it, till the owner's window is on the screen over it with view 0's own picture; never a frame of neither.
    kHandoverDetached = 6,   // view 0 draws offscreen for its pane now (its window still up, its last frame on it)
    kHandoverCovered = 7,    // the owner's window shown over view 0's with pane 0's frame, the screen composed with it
};

struct Slot {
    std::atomic<std::uint32_t> state; // even: stable; odd: being written
    SplitFrameTag              tag;
};

struct ViewBlock {
    // owner -> view (a seqlock: odd while written)
    std::atomic<std::uint32_t> req_lock;
    std::atomic<std::uint32_t> req_seq;
    std::int64_t               req_target_ns;
    std::uint32_t              pane_w;
    std::uint32_t              pane_h;
    std::int32_t               pane_x, pane_y; // its place in the window (the top layer's tiles)
    std::uint32_t              pane_full_w, pane_full_h; // coop-cutjoinalign: its size in the window (pane_w x pane_h is that shrunk to a slot)
    std::atomic<std::uint32_t> shown_fps_milli; // coop-splitfps: its pane's new frames a second (x1000), the window's last second
    std::atomic<std::uint32_t> taken;           // coop-pt3-split4fps: the seq of the newest frame the window has read of it
    // view -> owner
    std::atomic<std::uint32_t> provider_pid;
    std::atomic<std::uint32_t> player;   // the player it shows (1..)
    std::atomic<std::uint32_t> shown;    // its process shows a window (the one-window rule's count)
    std::atomic<std::uint32_t> left;     // coop-splitquit: its player quit: no pane any more
    std::atomic<std::uint32_t> in_play;   // coop-splitfirstload: its game is in play (loaded; a joiner's catch-up done, linked)
    std::atomic<std::uint32_t> refused;   // coop-refusedpane: the host refused its join: it never plays (its pane says why)
    std::atomic<std::uint32_t> lobby_pad; // coop-ingamelobby: its player's presses for the shared lobby (SplitLobbyPad bits), taken by its opener
    std::atomic<std::uint32_t> scene_key;   // coop-splitscene: the story scene its game plays now (CoopWorldsStorySceneKey), 0 none
    std::atomic<std::int32_t>  scene_black; // coop-splitscene: how black its screen is now (CoopScreenBlack, 0 to 128)
    std::atomic<std::uint32_t> merge_coming; // coop-b1mergehide2: its copy is apart with a merge into its place coming (CoopWorldsMergeComing)
    std::atomic<std::uint32_t> scene_coming; // coop-b1mergehide2: then its scene's key as if together, group bits out (CoopWorldsStorySceneKeyComing)
    std::atomic<std::int32_t>  pixel_lit;   // owner -> view 0 (coop-splitscene): its last frame shown, lit per mille (-1 none shown)
    std::atomic<std::int64_t>  newest_tick;
    std::atomic<std::int64_t>  heartbeat_ns; // the view's render thread, each time it looks for a request
    std::atomic<std::int32_t>  latest;  // slot index of the newest published frame, -1 none
    std::atomic<std::int32_t>  reading; // slot index the owner reads, -1 none
    Slot                       slots[kSlots];
};

struct Control {
    // view 0 -> owner: the lockstep clock (seqlock)
    std::atomic<std::uint32_t> clock_lock;
    std::int64_t               clock_tick;
    std::int64_t               clock_start_ns;
    std::int64_t               clock_length_ns;
    // view 0 -> owner: the session's shape and the window to take over
    std::atomic<std::uint32_t> views;  // panes laid out (1..kSplitMaxViews)
    std::atomic<std::uint32_t> layout; // SplitLayout
    std::atomic<std::uint32_t> handover;
    std::atomic<std::int64_t>  handover_ns[8];
    std::int32_t               win_x, win_y, win_w, win_h;
    std::uint32_t              win_fullscreen, win_maximized;
    std::uint64_t              win_handle; // view 0's HWND
    char                       title[128];
    // owner -> all
    std::atomic<std::uint32_t> owner_pid;
    std::atomic<std::uint32_t> owner_shown;
    std::atomic<std::int64_t>  owner_beat_ns;
    std::atomic<std::uint32_t> quit; // the window was closed: the session ends as when player 1's own window closes
    std::atomic<std::uint32_t> window_w, window_h;
    // the session's adapter (the first renderer's: view 0's at a hand-over, else the owner's): every other one prefers it
    std::atomic<std::uint32_t> luid_valid;
    std::uint8_t               luid[8];
    // owner -> view 0: the keyboard (the window has the focus; view 0's copy has none): SDL scancodes held, the mods
    std::atomic<std::uint32_t> key_lock;
    std::atomic<std::uint32_t> key_seq;
    std::uint32_t              key_bits[16];
    std::uint32_t              key_mod;
    // owner -> view 0: the mouse in the window (coop-splitmouse): running totals of its motion (pixels) and wheel (notches) since the
    // owner began, the buttons held (SDL's bits)
    std::atomic<std::uint32_t> mouse_lock;
    std::atomic<std::uint32_t> mouse_seq;
    double                     mouse_x, mouse_y, mouse_wheel;
    std::uint32_t              mouse_buttons;
    // view 0 -> owner: the game's pointer owns the cursor (Kazarov's MouseOwnsCursor): the owner hides it over its window
    std::atomic<std::uint32_t> cursor_hidden;
    // view 0 -> owner: the game's display settings (fullscreen, the window's size) asked of the window; owner -> view 0:
    // the window's mode now (DisplayUseWindow's read back)
    std::atomic<std::uint32_t> want_lock;
    std::atomic<std::uint32_t> want_seq;
    std::uint32_t              want_fullscreen, want_w, want_h;
    std::atomic<std::uint32_t> mode_seq;
    std::atomic<std::uint32_t> mode_fullscreen, mode_w, mode_h;
    // view 0 -> every view: player 1's volume (float bits; 0xffffffff: not said yet)
    std::atomic<std::uint32_t> volume_bits;
    std::atomic<std::uint32_t> surround;
    // any view -> owner: players its link's drop detection said gone (bit n: player n)
    std::atomic<std::uint32_t> dropped_bits;
    // any view -> owner (coop-splitclose): players whose own copy said Leave (closed its game or quit: not a drop) (bit n: player n)
    std::atomic<std::uint32_t> left_bits;
    // any view -> owner (coop-panedropback): players a copy's own link stopped hearing, with no word of theirs and none of the host's
    // (a joiner that lost its host): taken as gone only while that player's game stands in this window too (bit n: player n)
    std::atomic<std::uint32_t> unheard_bits;
    // view 0 -> every view and the owner (coop-splitfirstload): the lobby's start's first load is shared (view 0 across the window) till
    // every pane's game is in play
    std::atomic<std::uint32_t> first_load;
    // view 0 -> owner (coop-splitclose): player 1's game is closing (its exit), so the window closes with it now
    std::atomic<std::uint32_t> host_closing;
    // a view -> owner (coop-splitgather): that view's whole picture across the window (its pane the window), every other pane hidden;
    // -1 none. Set and cleared by the story gather's starter's copy.
    std::atomic<std::int32_t> solo_view;
    // view 0 -> owner (coop-splitscene): the view shown across the window through a story scene every split player's game plays (its
    // pane the window, every other pane hidden), set and cleared under the screen's black; -1 none. solo_view goes first when both are set.
    std::atomic<std::int32_t> scene_view;
    // a view -> every view and the owner (coop-ingamelobby): the view whose in-game lobby is open as the shared screen (across the
    // window), every other split player held under it; -1 none. Set and cleared by that view's copy.
    std::atomic<std::int32_t> lobby_view;
    // owner -> view 0 (coop-v03pt2-g13): the window has the keyboard focus (a new controller's Start takes a seat only in the focused window)
    std::atomic<std::uint32_t> owner_focus;
    // a view -> view 0 (coop-pt4lobbyshape): that view's player picked MULTIPLAYER; the window's lobby is view 0's (the window's lead copy:
    // the host's full lobby on the host's PC, a joined PC's own lobby there), which takes the ask; -1 none
    std::atomic<std::int32_t> lobby_ask;
    // view 0 -> every view: the view whose ask the open lobby answers (its own player held under it too); -1 none (opened by view 0's own)
    std::atomic<std::int32_t> lobby_for;
    // view 0 -> owner (coop-b1mergehide): a story scene every split player's game plays began under the screen's black: the window holds
    // black from then till the scene's view is across it (or the scene is no longer every split player's), so its change of shape is made
    // under that black though the game's own lifts within the scene's settle (ScenePump). 0 none.
    std::atomic<std::uint32_t> scene_cover;
};

// view 0 -> owner: the top layer's piece over one pane (premultiplied RGBA, the pane's size; only its box is meaningful)
struct SpanTile {
    std::atomic<std::uint32_t> lock; // seqlock: odd while written
    std::uint32_t              seq;  // each new piece
    std::uint32_t              on;   // 0: no top layer over this pane now
    std::uint32_t              width, height;
    std::int32_t               x0, y0, x1, y1; // its box (pixels of the pane), x1/y1 past the end
    std::int64_t               tick;
};

// any view -> every view and the owner: the display and graphics settings a split player set last (coop-splitsettings): that copy's
// whole config.json text; each reader takes the display fields of it (CopyDisplaySettings).
struct SettingsBlock {
    std::atomic<std::uint32_t> lock; // seqlock
    std::atomic<std::uint32_t> seq;
    std::int32_t               writer; // the view that set them
    std::uint32_t              length;
    char                       text[48 * 1024];
};

struct Header {
    std::atomic<std::uint32_t> magic;
    std::uint32_t              version;
    std::uint32_t              max_views;
    std::uint32_t              slots;
    std::uint64_t              slot_bytes;
    Control                    control;
    ViewBlock                  views[kSplitMaxViews];
    SpanTile                   tiles[kSplitMaxViews];
    SettingsBlock              settings;
};

std::size_t HeaderBytes() { return (sizeof(Header) + 4095) & ~std::size_t{4095}; }

#if defined(_WIN32)
class SharedRing final : public SplitTransport {
public:
    // The first opener (view 0, with slot_pixels > 0) makes the mapping at the size it chose; the others (slot_pixels 0) find
    // it made and read the size from its header. False: none yet (an opener waits and tries again).
    bool Open(const char *name, std::uint64_t slot_pixels) {
        const std::string map_name = std::string("Local\\dc_split_") + name;
        if (slot_pixels == 0) {
            HANDLE probe = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, map_name.c_str());
            if (probe == nullptr) {
                return false;
            }
            auto *head = static_cast<Header *>(MapViewOfFile(probe, FILE_MAP_ALL_ACCESS, 0, 0, HeaderBytes()));
            if (head == nullptr || head->magic.load() != kMagic) {
                if (head != nullptr) {
                    UnmapViewOfFile(head);
                }
                CloseHandle(probe);
                return false;
            }
            slot_bytes_ = head->slot_bytes;
            UnmapViewOfFile(head);
            mapping_ = probe;
        } else {
            slot_bytes_ = slot_pixels * 4;
            const std::size_t total = HeaderBytes() + slot_bytes_ * (kSlots + 1) * kSplitMaxViews;
            mapping_ = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(total >> 32),
                                          static_cast<DWORD>(total & 0xffffffffu), map_name.c_str());
            if (mapping_ == nullptr) {
                SplitLog("split: cannot make the shared mapping %s (%lu)\n", map_name.c_str(), GetLastError());
                return false;
            }
            held_before_ = GetLastError() == ERROR_ALREADY_EXISTS;
        }
        const std::size_t total = HeaderBytes() + slot_bytes_ * (kSlots + 1) * kSplitMaxViews;
        base_ = static_cast<std::uint8_t *>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, total));
        if (base_ == nullptr) {
            return false;
        }
        header_ = reinterpret_cast<Header *>(base_);
        // coop-drop33 (test_sixsplit's 3+3 CRASH, 11-25: "split-h: view 0's player 1 dropped by the link's drop detection" at the window's
        // first frames, every copy still at its title, none linked, no copy's "gone by the link" line): the tests' sessions are named by
        // the link's port (DC_SPLIT_SESSION=auto), the same for each test of a lane, and a copy of the test before still held the mapping
        // as the next made its own, so the maker took the old session's block as it was, its drop and Leave bits (that test's teardown:
        // player 1's link down) among them; the window owner read player 1 dropped and closed the session. The maker of a session starts
        // its block afresh, whatever held the name.
        // DC_SPLIT_MUTATE=session_block_kept (twin): an existing block taken as it is, as before.
        if (slot_pixels != 0 && held_before_ && header_->magic.load() != 0 && !SplitMutated("session_block_kept")) {
            SplitLog("split: the shared mapping %s was still held (an earlier session's, owner pid %u): its block starts afresh\n", map_name.c_str(),
                     header_->control.owner_pid.load());
            std::memset(static_cast<void *>(base_), 0, HeaderBytes());
        }
        if (slot_pixels != 0 && header_->magic.load() == 0) {
            header_->version = kVersion;
            header_->max_views = kSplitMaxViews;
            header_->slots = kSlots;
            header_->slot_bytes = slot_bytes_;
            for (ViewBlock &view : header_->views) {
                view.latest.store(-1);
                view.newest_tick.store(-1);
                view.reading.store(-1);
            }
            header_->control.clock_tick = -1;
            header_->control.volume_bits.store(0xffffffffu);
            std::uint32_t expected = 0;
            header_->magic.compare_exchange_strong(expected, kMagic);
        }
        SplitLog("split: shared ring %s: %zu MB (%d views x %d slots x %llu pixels)\n", map_name.c_str(), total >> 20,
                     kSplitMaxViews, kSlots, static_cast<unsigned long long>(slot_bytes_ / 4));
        return header_->magic.load() == kMagic;
    }

    Header &H() { return *header_; }

    void SetPane(int view, std::uint32_t width, std::uint32_t height) override {
        ViewBlock &v = header_->views[view];
        const std::uint32_t full_w = width, full_h = height;
        while (static_cast<std::uint64_t>(width) * height * 4 > slot_bytes_) { // (never with the layouts: a slot holds half a display)
            width = width * 7 / 8;
            height = height * 7 / 8;
        }
        v.req_lock.fetch_add(1);
        v.pane_w = width;
        v.pane_h = height;
        v.pane_full_w = full_w;
        v.pane_full_h = full_h;
        v.req_lock.fetch_add(1);
    }

    void Request(int view, std::int64_t target_ns) override {
        ViewBlock &v = header_->views[view];
        v.req_lock.fetch_add(1);
        v.req_target_ns = target_ns;
        v.req_lock.fetch_add(1);
        v.req_seq.fetch_add(1);
    }

    bool BeginRead(int view, std::uint32_t after_seq, SplitFrameTag &tag, const std::uint8_t *&pixels) override {
        ViewBlock &v = header_->views[view];
        for (int attempt = 0; attempt < 4; attempt++) {
            const std::int32_t slot = v.latest.load();
            if (slot < 0) {
                return false;
            }
            v.reading.store(slot);
            if (v.latest.load() != slot) {
                continue; // (a newer one came between: the writer may pick the old one again)
            }
            const Slot &s = v.slots[slot];
            if ((s.state.load() & 1u) != 0) {
                continue;
            }
            tag = s.tag;
            if (tag.seq == after_seq) {
                v.reading.store(-1);
                return false;
            }
            pixels = SlotPixels(view, slot);
            return true;
        }
        v.reading.store(-1);
        return false;
    }

    void EndRead(int view) override { header_->views[view].reading.store(-1); }

    bool PaneSize(int view, std::uint32_t &width, std::uint32_t &height) override {
        ViewBlock &v = header_->views[view];
        for (;;) {
            const std::uint32_t lock = v.req_lock.load();
            if ((lock & 1u) != 0) {
                continue;
            }
            width = v.pane_w;
            height = v.pane_h;
            if (v.req_lock.load() == lock) {
                return width != 0 && height != 0;
            }
        }
    }

    bool PendingRequest(int view, std::uint32_t after_seq, SplitRequest &request) override {
        ViewBlock &v = header_->views[view];
        if (v.req_seq.load() == after_seq) {
            return false;
        }
        for (;;) {
            const std::uint32_t lock = v.req_lock.load();
            if ((lock & 1u) != 0) {
                continue;
            }
            request.seq = v.req_seq.load();
            request.target_ns = v.req_target_ns;
            request.width = v.pane_w;
            request.height = v.pane_h;
            if (v.req_lock.load() == lock) {
                return true;
            }
        }
    }

    void Publish(int view, SplitFrameTag tag, const std::uint8_t *rgba) override {
        ViewBlock         &v = header_->views[view];
        const std::int32_t latest = v.latest.load();
        const std::int32_t reading = v.reading.load();
        std::int32_t       slot = 0;
        while (slot == latest || slot == reading) {
            slot++;
        }
        Slot      &s = v.slots[slot];
        const auto start = Clock::now();
        s.state.fetch_add(1);
        const std::size_t bytes = std::min<std::size_t>(static_cast<std::size_t>(tag.width) * 4 * tag.height, slot_bytes_);
        std::memcpy(SlotPixels(view, slot), rgba, bytes);
        tag.copy_ms = static_cast<float>(MsSince(start));
        tag.published_ns = NowNs();
        s.tag = tag;
        s.state.fetch_add(1);
        v.latest.store(slot);
    }

    std::uint64_t MaxPanePixels() const override { return slot_bytes_ / 4; }

    // The top layer's tile over pane `view` (after every view's frame slots).
    std::uint8_t *TilePixels(int view) {
        return base_ + HeaderBytes() + slot_bytes_ * (static_cast<std::size_t>(kSplitMaxViews) * kSlots + view);
    }

private:
    std::uint8_t *SlotPixels(int view, int slot) {
        return base_ + HeaderBytes() + slot_bytes_ * (static_cast<std::size_t>(view) * kSlots + slot);
    }

    HANDLE        mapping_ = nullptr;
    std::uint8_t *base_ = nullptr;
    bool          held_before_ = false; // coop-drop33: the maker found the name's mapping held already (an earlier session's)
    Header       *header_ = nullptr;
    std::uint64_t slot_bytes_ = 0;
};

// The largest display's pixels (a pane is at most half of it: 2 panes or more), else DC_SPLIT_MAX_W x DC_SPLIT_MAX_H.
// The widest and tallest of every display, and of the window handed over (its pixels), so a pane (half of the window at most)
// always fits a slot. (the developer's playtest 11-20, 2560x1440: the monitors' sizes went to a two-element array that was two separate
// locals; the height never counted, the slots held half of 2560x1080, his panes were shrunk and every frame was left out.)
// DC_SPLIT_TEST_DISPLAY=WxH (tests): one display more, read as the monitors are. DC_SPLIT_MAX_W/H: the size itself (tests).
struct Biggest {
    long long w = 0;
    long long h = 0;
    void Take(long long width, long long height) {
        w = std::max(w, width);
        h = std::max(h, height);
    }
};

std::uint64_t SlotPixelsWanted(int window_w = 0, int window_h = 0) {
    Biggest biggest;
    if (EnvInt("DC_SPLIT_MAX_W", 0) > 0 && EnvInt("DC_SPLIT_MAX_H", 0) > 0) {
        biggest.Take(EnvInt("DC_SPLIT_MAX_W", 0), EnvInt("DC_SPLIT_MAX_H", 0));
    } else {
        EnumDisplayMonitors(
            nullptr, nullptr,
            [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
                MONITORINFO info{};
                info.cbSize = sizeof info;
                if (GetMonitorInfoW(monitor, &info)) {
                    reinterpret_cast<Biggest *>(data)->Take(info.rcMonitor.right - info.rcMonitor.left, info.rcMonitor.bottom - info.rcMonitor.top);
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&biggest));
        if (const char *test = Env("DC_SPLIT_TEST_DISPLAY"); test != nullptr && std::strchr(test, 'x') != nullptr) {
            biggest.Take(std::atoll(test), std::atoll(std::strchr(test, 'x') + 1));
        }
        biggest.Take(window_w, window_h);
        if (biggest.w <= 0 || biggest.h <= 0) {
            biggest.Take(1920, 1080);
        }
        if (SplitMutated("slot_height_lost")) { // (the twin: the bug's own slots, every height read lost, 1080 kept)
            biggest.h = 1080;
        }
    }
    SplitLog("split: the ring's slots hold half of %lldx%lld (the largest display or window)\n", biggest.w, biggest.h);
    return static_cast<std::uint64_t>(biggest.w) * static_cast<std::uint64_t>(biggest.h) / 2;
}
#endif

// ---- the session ---------------------------------------------------------------------------------------------------------
struct Session {
    std::atomic<SplitRole>      role{SplitRole::None};
#if defined(_WIN32)
    std::unique_ptr<SharedRing> ring;
#endif
    std::string                 name;
    int                         view = 0;     // view: its own index
    std::vector<int>            served;       // view: the indices it renders (its own; DC_SPLIT_TEST_MIRROR adds more)
};

// DC_SPLIT_TEST_LAYOUT=<key> (tests; the old DC_SPLIT_LAYOUT=tb gone): the session's first layout.
SplitLayout SplitFirstLayout() {
    const char *key = Env("DC_SPLIT_TEST_LAYOUT");
    for (std::uint32_t l = 0; key != nullptr && l <= static_cast<std::uint32_t>(SplitLayout::Tall2); l++) {
        if (std::strcmp(key, SplitLayoutKey(static_cast<SplitLayout>(l))) == 0) {
            return static_cast<SplitLayout>(l);
        }
    }
    return SplitLayout::SideBySide;
}

Session &S() {
    COOP_LOCAL_FN(own) static Session session;
    return session;
}

#if defined(_WIN32)
Control &C() { return S().ring->H().control; }
ViewBlock &V(int view) { return S().ring->H().views[view]; }
#endif

std::once_flag g_once;
COOP_LOCAL(g_once, "this copy's split-screen windows (presentation)");
std::atomic<int> g_view_now{-1};
COOP_LOCAL(g_view_now, "this copy's split-screen windows (presentation)");

bool ThisCopyHeadless(); // coop-splitname (below, beside SplitViewWindowMade)

// View 0 starts the window owner: this exe, DC_SPLIT_WINDOW=<session>, its stderr this copy's (one log), in this copy's job.
bool StartWindowOwner() {
#if defined(_WIN32)
    wchar_t exe[MAX_PATH];
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH) == 0) {
        return false;
    }
    std::wstring line = L"\"" + std::wstring(exe) + L"\" --save \"" + PathsSaveRoot().wstring() + L"\"";
    // (coop-splitname, Jep 11-25: a test's window on PC-02's desktop, Toan at an odd size top-left: a headless copy's owner opened a real
    // window. A headless copy's owner is headless too: its window never shown, still drawn. DC_SPLIT_MUTATE=owner_shown_headless (twin):
    // shown, as before)
    if (Env("DC_SPLIT_HEADLESS") != nullptr || EnvInt("DC_SPLIT_OWNER_HEADLESS", 0) == 1 || (ThisCopyHeadless() && !SplitMutated("owner_shown_headless"))) {
        line += L" --headless";
    }
    if (const char *more = Env("DC_SPLIT_OWNER_ARGS")) { // tests: --width W --height H
        line += L" ";
        for (const char *p = more; *p != '\0'; p++) {
            line += static_cast<wchar_t>(*p);
        }
    }
    SetEnvironmentVariableA("DC_SPLIT_WINDOW", S().name.c_str());
    CoopLogRace(S().name.c_str(), 0); // coop-lobbyflake test hook (DC_QA_LOG_RACE): this copy and its owner write one log at once
    STARTUPINFOW start{};
    start.cb = sizeof start;
    HANDLE err = nullptr;
    HANDLE out = nullptr;
    const BOOL had_err = DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE), GetCurrentProcess(), &err, 0, TRUE,
                                         DUPLICATE_SAME_ACCESS);
    const BOOL had_out = DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_OUTPUT_HANDLE), GetCurrentProcess(), &out, 0, TRUE,
                                         DUPLICATE_SAME_ACCESS);
    if (had_err || had_out) {
        start.dwFlags |= STARTF_USESTDHANDLES;
        start.hStdError = had_err ? err : nullptr;
        start.hStdOutput = had_out ? out : nullptr;
        start.hStdInput = nullptr;
    }
    PROCESS_INFORMATION process{};
    const BOOL made = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &process);
    SetEnvironmentVariableA("DC_SPLIT_WINDOW", nullptr);
    if (err != nullptr) {
        CloseHandle(err);
    }
    if (out != nullptr) {
        CloseHandle(out);
    }
    if (!made) {
        SplitLog("split: the window owner did not start (%lu)\n", GetLastError());
        return false;
    }
    AllowSetForegroundWindow(process.dwProcessId); // (its window takes the foreground from this copy's at the hand-over)
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    SplitLog("split: window owner started (pid %lu)\n", process.dwProcessId);
    return true;
#else
    return false;
#endif
}

// DC_SPLIT=auto / DC_SPLIT_SESSION=auto (the tests'): a name of the run's own, from its link's port (two runs at once never share
// a session). Read after the config is loaded (the first SplitRoleNow of a view is main.cpp's SplitViewWindowSize).
std::string SessionName(const char *value) {
    if (value != nullptr && std::strcmp(value, "auto") == 0) {
        // coop-splitname (the six-player rows' CRASHes on PC-02 from 11-25 12:50: "view 0's player 1 dropped" and "player 1's game ended"
        // with every copy alive, in fresh blocks): a test from the title links on DC_NETPLAY_PORT, its run's own, and leaves the config's
        // port at its default (47100) for every run, so every such run's session was Local\dc_split_port47100: runs at once on one PC
        // shared one block and closed each other's windows. The port the link uses names it. DC_SPLIT_MUTATE=session_config_port (twin):
        // the config's, as before.
        const int env_port = EnvInt("DC_NETPLAY_PORT", 0);

        // (coop-v03pt2-g13d: a Multiwindow pick's window links on the host's run port too: its own window's session is named for it as well)
        const char *window_pc = Env("DC_LOBBY_WINDOW_PC");
        return "port" + std::to_string(env_port > 0 && !SplitMutated("session_config_port") ? env_port : dc::platform::ConfigGet().netplay_port) +
               (window_pc != nullptr ? std::string("_") + window_pc : std::string());
    }
    return value != nullptr ? value : "";
}

void Start() {
    Session    &s = S();
    const std::string owner_name = SessionName(Env("DC_SPLIT_WINDOW"));
    const std::string view_name = SessionName(Env("DC_SPLIT"));
    const char *owner = owner_name.empty() ? nullptr : owner_name.c_str();
    const char *view = view_name.empty() ? nullptr : view_name.c_str();
#if defined(_WIN32)
    if (owner != nullptr) {
        s.name = owner;
        s.ring = std::make_unique<SharedRing>();
        const auto start = Clock::now();
        while (!s.ring->Open(owner, 0)) {
            if (MsSince(start) > 10000.0) {
                SplitLog("split-h: no session %s in 10 s\n", owner);
                s.ring.reset();
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        s.role = SplitRole::WindowOwner;
        C().owner_pid.store(GetCurrentProcessId());
        SplitLog("split-h: window owner of session %s (pid %lu)\n", owner, GetCurrentProcessId());
        return;
    }
    if (view == nullptr) {
        return;
    }
    s.name = view;
    s.view = std::clamp(EnvInt("DC_SPLIT_VIEW", 0), 0, kSplitMaxViews - 1);
    s.ring = std::make_unique<SharedRing>();
    const auto start = Clock::now();
    while (!s.ring->Open(view, s.view == 0 ? SlotPixelsWanted() : 0)) {
        if (s.view == 0 || MsSince(start) > 60000.0) { // (a split seat's copy starts once player 1's session is made)
            SplitLog("split: view %d: no session %s\n", s.view, view);
            s.ring.reset();
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    s.role = SplitRole::View;
    s.served.push_back(s.view);
    for (int extra = 1; extra <= EnvInt("DC_SPLIT_TEST_MIRROR", 0) && s.view + extra < kSplitMaxViews; extra++) {
        s.served.push_back(s.view + extra); // (the 4-view test: this copy renders those panes too)
    }
    for (const int v : s.served) {
        V(v).provider_pid.store(GetCurrentProcessId());
        V(v).player.store(static_cast<std::uint32_t>(EnvInt("DC_SPLIT_PLAYER", s.view + 1) + (v - s.view)));
        V(v).shown.store(0);
    }
    g_view_now.store(s.view);
    if (s.view == 0) {
        Control &c = C();
        c.views.store(static_cast<std::uint32_t>(std::clamp(EnvInt("DC_SPLIT_VIEWS", 2), 1, kSplitMaxViews)));
        c.layout.store(static_cast<std::uint32_t>(SplitFirstLayout()));
        c.solo_view.store(-1);
        c.scene_view.store(-1);
        c.scene_cover.store(0);
        for (int v = 0; v < kSplitMaxViews; v++) {
            V(v).pixel_lit.store(-1); // (coop-splitscene: none shown yet)
        }
        c.lobby_view.store(-1);
        c.lobby_ask.store(-1);
        c.lobby_for.store(-1);
        // Started as a view: no window of its own to hand over; the owner shows its own as soon as it is ready.
        c.handover_ns[kHandoverWindowless].store(NowNs());
        c.handover.store(kHandoverWindowless);
        StartWindowOwner();
    }
    SplitLog("split: view %d of session %s (%zu pane(s) served)\n", s.view, view, s.served.size());
#else
    (void) owner, (void) view;
#endif
}

// ---- view: the ticks' lists kept for requests ----------------------------------------------------------------------------
constexpr int             kKept = 16;
std::mutex                g_kept_mutex;
COOP_LOCAL(g_kept_mutex, "this copy's split-screen windows (presentation)");
SplitTickFrame            g_kept[kKept];
COOP_LOCAL(g_kept, "this copy's split-screen windows (presentation)");
std::uint32_t             g_served[kSplitMaxViews] = {};
COOP_LOCAL(g_served, "this copy's split-screen windows (presentation)");
std::uint32_t             g_published[kSplitMaxViews] = {};
COOP_LOCAL(g_published, "this copy's split-screen windows (presentation)");
// coop-handoverflash: from view 0's detach till its first drawn pane-0 frame (or 250 ms), no undrawn one published (NowNs at the detach, 0 none)
std::atomic<std::int64_t> g_drawn_wait_ns{0};
COOP_LOCAL(g_drawn_wait_ns, "this copy's hand-over of its window (presentation)");
std::vector<std::uint8_t> g_readback;
COOP_LOCAL(g_readback, "this copy's split-screen windows (presentation)");
std::int64_t              g_newest_ns = 0; // the latest moment this copy's kept ticks reach (render thread)
COOP_LOCAL(g_newest_ns, "this copy's split-screen windows (presentation)");

// coop-sixperf: a pane frame drawn and its readback queued (gfx::QueueFrameReadback), waiting for the GPU: what its tag needs when it is
// published (PublishPaneFrame), by the token its readback was queued with. Render thread only.
struct PaneFrame {
    std::uint64_t  token = 0;
    int            v = 0;
    std::uint32_t  request = 0;
    SplitTickFrame chosen;
    float          alpha = 0.0f;
    double         render_ms = 0.0;
    double         queue_ms = 0.0; // its readback's time on this thread so far (queued, or the old wait)
    bool           rendered = false;
    std::int64_t   asked_ns = 0;  // (v03pt2-g5, DC_SPLIT_SERVE_STATS) its request's moment (the owner's clock read as it asked)
    std::int64_t   served_ns = 0; // (v03pt2-g5) when this copy began drawing it
    std::int64_t   queued_ns = 0; // (v03pt2-g5) when its readback was queued (after QueueFrameReadback returned)
    std::int64_t   taken_ns = 0;  // (v03pt2-g5) when the call that took it began (its fence seen signalled), and the take's own time
    double         queue_only_ms = 0.0, take_ms = 0.0;
};
std::vector<PaneFrame> g_pane_frames;
COOP_LOCAL(g_pane_frames, "this copy's split-screen windows (presentation)");
// coop-pt3-split4fps (Jep's playtest 3 #5: four split panes ~60 new frames a second with another program drawing beside them, World of
// Warcraft): a pane frame finished while the window has not yet read the one before it waits here (one a pane, a newer one replacing it),
// published once the window has read that one. Published at once, a frame finished late landed in the same window frame as the next and
// only the newer was shown: PC-02 with a fixed GPU load (DC_GFX_TEST_GPU_BURN=8:60), every copy made all 144 frames a second, 4 panes showed
// 96-100 of them (single player under the same load: 144). At most one display period later on screen, and only while frames come late.
// DC_SPLIT_MUTATE=publish_all (twin): each finished frame published at once, as before.
struct HeldFrame {
    bool                      on = false;
    PaneFrame                 frame;
    std::vector<std::uint8_t> pixels;
    std::uint32_t             w = 0, h = 0;
};
HeldFrame g_held[kSplitMaxViews];
COOP_LOCAL(g_held, "this copy's split-screen windows (presentation)");
long g_held_replaced = 0; // (held frames a newer one replaced before the window read: dropped, as the ring's newest-only did)
COOP_LOCAL(g_held_replaced, "this copy's split-screen windows (presentation)");
std::uint64_t          g_readback_token = 0;
COOP_LOCAL(g_readback_token, "this copy's split-screen windows (presentation)");
long                   g_unqueued = 0; // frames drawn whose readback found every slot still on the GPU (not published)
COOP_LOCAL(g_unqueued, "this copy's split-screen windows (presentation)");

// v03pt2-g5 (Jep's playtest 2, #2: "P1 FPS in town with splitscreen open can dip below 90"): DC_SPLIT_SERVE_STATS=1, a line a second per
// served pane: the requests served, those overwritten before this copy saw them, those skipped inside a load's frame; per frame the
// request's wait for this hook (pickup), its draw, its GPU wait to publish, and the hook's longest gap. Render thread only.
struct ServeStats {
    long         served = 0, overwritten = 0, in_frame = 0, published = 0;
    double       pickup = 0.0, pickup_max = 0.0, render = 0.0, render_max = 0.0, gpu = 0.0, gpu_max = 0.0, total = 0.0, total_max = 0.0;
    long         late = 0; // published more than a 144 Hz period after its request
    double       queue = 0.0, queue_max = 0.0, wait = 0.0, wait_max = 0.0, take = 0.0, take_max = 0.0, pub = 0.0, pub_max = 0.0;
    std::int64_t from = 0;
};
ServeStats   g_serve_stats[8];
COOP_LOCAL(g_serve_stats, "this copy's split-screen windows (presentation)");
double       g_serve_gap_max = 0.0;
COOP_LOCAL(g_serve_gap_max, "this copy's split-screen windows (presentation)");
double       g_serve_gap_long = 0.0; // (the gaps between two hook calls over 3 ms: their sum, and their count below)
COOP_LOCAL(g_serve_gap_long, "this copy's split-screen windows (presentation)");
long         g_serve_gaps_long = 0;
COOP_LOCAL(g_serve_gaps_long, "this copy's split-screen windows (presentation)");
std::int64_t g_serve_last_call = 0;
COOP_LOCAL(g_serve_last_call, "this copy's split-screen windows (presentation)");
bool ServeStatsOn() {
    static const bool on = std::getenv("DC_SPLIT_SERVE_STATS") != nullptr;
    return on;
}

#include "coop/coop_split_display.ipp" // (the display's state and its wake: a test's)
#include "coop/coop_split_view.ipp" // (the spanning top layer (view 0))
#include "coop/coop_split_owner.ipp" // (the window owner)
}
