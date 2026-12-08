#include "coop/game_ns.hpp"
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
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h> // (the GPU-burn test hook only)
#undef DrawState // (wingdi.h's, not gfx::DrawState)
#endif

#include "coop/coop_ready.hpp" // coop-splitgather: the story gather
#include "coop/coop_state.hpp" // R2: COOP_LOCAL
#include "coop/coop_lobby.hpp" // coop-pt4lobbyshape: the window's lobby (PlayingFrame)
#include "nowload.hpp"           // coop-splitcard: the held area card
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
// process handle alone, not its exit code: the spike's late Vulkan teardown), two_windows (the owner's window shown before view
// 0's is hidden), slot_height_lost (the ring's slots sized with 1080 for every height: the developer's 2560x1440 black panes),
// strict_pane_size (the owner's pane texture the pane's own size whatever the header agreed), frame_walks (the window's frame
// walks every window on the desktop for its trace line's real count, coop-townhitch2).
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
    char    line[1024];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (n > 0) {
        const std::int64_t start = NowNs();
        std::fwrite(line, 1, std::min<std::size_t>(static_cast<std::size_t>(n), sizeof line - 1), stderr);
        std::fflush(stderr);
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
constexpr std::uint32_t kVersion = 15; // (15: unheard_bits, coop-panedropback) // (14: refused, coop-refusedpane) // (13: lobby_ask and lobby_for, coop-pt4lobbyshape) // (12: taken, coop-pt3-split4fps) // (11: owner_focus, coop-v03pt2-g13) // (10: first_load and in_play, coop-splitfirstload) // (9: left_bits, coop-splitclose) // (8: lobby_view and lobby_pad, coop-ingamelobby's shared screen) // (6: solo_view, coop-splitgather) // (3: the mouse, coop-splitmouse; 4: the display settings, coop-splitsettings)
constexpr int           kSlots = 3;          // triple buffer: one being written, one newest, one being read

// Hand-over (coop_split.hpp, D3 in debug\scratch\splitscreen\NOTES.md): the window owner's window replaces view 0's.
enum Handover : std::uint32_t {
    kHandoverNone = 0,      // nothing asked yet
    kHandoverWindowless = 1, // view 0 never had a window (it started as a view): the owner shows its own when ready
    kHandoverSwap = 2,       // view 0 shows a window now: the owner's replaces it (rect, fullscreen below)
    kHandoverReady = 3,      // the owner's window is made, hidden, its first frame drawn
    kHandoverHidden = 4,     // view 0 hid its window (right after a composition)
    kHandoverDone = 5,       // the owner's window shown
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
    std::atomic<std::int64_t>  handover_ns[6];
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
        while (static_cast<std::uint64_t>(width) * height * 4 > slot_bytes_) { // (never with the layouts: a slot holds half a display)
            width = width * 7 / 8;
            height = height * 7 / 8;
        }
        v.req_lock.fetch_add(1);
        v.pane_w = width;
        v.pane_h = height;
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

// ---- the spanning top layer (view 0) ----
std::atomic<bool>         g_span_tick{false}; // a SplitSpan lived this tick (the game thread)
COOP_LOCAL(g_span_tick, "this copy's split-screen windows (presentation)");
std::int64_t              g_span_drawn = -1;  // the tick whose layer the tiles hold (render thread)
COOP_LOCAL(g_span_drawn, "this copy's split-screen windows (presentation)");
bool                      g_span_was = false;
COOP_LOCAL(g_span_was, "this copy's split-screen windows (presentation)");
std::vector<std::uint8_t> g_span_black;
COOP_LOCAL(g_span_black, "this copy's split-screen windows (presentation)");
std::vector<std::uint8_t> g_span_white;
COOP_LOCAL(g_span_white, "this copy's split-screen windows (presentation)");
// coop-fpsdip (Jep's v0.3 playtest 12-05: "fps about 40 when both players died"): a changed layer's reads are queued without the wait
// (each pane: over black, then over white), taken by PublishFinishedPaneFrames like a pane's frame, one pane drawn a hook call.
struct SpanRead {
    std::uint64_t token = 0;
    std::uint64_t job = 0;
    int           v = 0;
    bool          white = false;
    std::uint64_t pair = 0; // (white: its black's token)
};
std::vector<SpanRead> g_span_reads;
COOP_LOCAL(g_span_reads, "this copy's split-screen windows (presentation)");
struct SpanJob {
    bool                  on = false;
    std::uint64_t         id = 0;
    SplitTickFrame        chosen;
    std::uint32_t         width = 0, height = 0;
    int                   views = 0, next = 0, queued = 0, built = 0;
    int                   window_w = 0, window_h = 0;
    Clock::time_point     start;
    double                hook_ms = 0.0, longest_ms = 0.0;
    std::string           boxes;
};
SpanJob g_span_job;
COOP_LOCAL(g_span_job, "this copy's split-screen windows (presentation)");
std::uint64_t g_span_black_token = 0;
COOP_LOCAL(g_span_black_token, "this copy's split-screen windows (presentation)");
std::uint32_t g_span_black_w = 0, g_span_black_h = 0;
COOP_LOCAL(g_span_black_w, "this copy's split-screen windows (presentation)");
COOP_LOCAL(g_span_black_h, "this copy's split-screen windows (presentation)");
// A finished read of the layer's (true: it was one, taken here).
bool SpanTaken(std::uint64_t token, std::uint32_t w, std::uint32_t h);

// View 0, after its pane's frame: the layer's tiles, once a tick while it has one (its 2D alone, each pane's part of the whole
// window's layout, over black then white: premultiplied colour = over black, alpha = 255 - (over white - over black)).
void SpanTiles(const SplitTickFrame &chosen, std::uint32_t width, std::uint32_t height);

} // namespace

SplitRole SplitRoleNow() {
    std::call_once(g_once, Start);
    return S().role.load(std::memory_order_acquire);
}

int SplitViewIndex() {
    SplitRoleNow();
    return g_view_now.load();
}

std::vector<SplitLayout> SplitLayoutsFor(int panes) {
    if (panes == 2) {
        return {SplitLayout::SideBySide, SplitLayout::TopBottom};
    }
    if (panes == 3) {
        return {SplitLayout::Quadrants, SplitLayout::Wide0, SplitLayout::Wide1, SplitLayout::Wide2,
                SplitLayout::Tall0,     SplitLayout::Tall1, SplitLayout::Tall2};
    }
    return {SplitLayout::SideBySide};
}

const char *SplitLayoutKey(SplitLayout layout) {
    switch (layout) {
        case SplitLayout::SideBySide: return "side";
        case SplitLayout::TopBottom: return "stacked";
        case SplitLayout::Quadrants: return "quadrants";
        case SplitLayout::Wide0: return "wide0";
        case SplitLayout::Wide1: return "wide1";
        case SplitLayout::Wide2: return "wide2";
        case SplitLayout::Tall0: return "tall0";
        case SplitLayout::Tall1: return "tall1";
        case SplitLayout::Tall2: return "tall2";
    }
    return "?";
}


std::vector<SplitRect> SplitPanes(int panes, int width, int height, SplitLayout layout) {
    std::vector<SplitRect> out;
    if (panes <= 0 || width <= 0 || height <= 0) {
        return out;
    }
    // coop-splitlayout: 3 panes by the developer's table (quadrants and the wide and tall strips)
    if (panes == 3) {
        const int w2 = width / 2, h2 = height / 2;
        const SplitRect tl{0, 0, w2, h2}, tr{w2, 0, width - w2, h2}, bl{0, h2, w2, height - h2}, br{w2, h2, width - w2, height - h2};
        const SplitRect top{0, 0, width, h2}, bottom{0, h2, width, height - h2}, left{0, 0, w2, height}, right{w2, 0, width - w2, height};
        switch (layout) {
            case SplitLayout::Wide0: return {top, bl, br};
            case SplitLayout::Wide1: return {bl, top, br};
            case SplitLayout::Wide2: return {tl, tr, bottom};
            case SplitLayout::Tall0: return {left, tr, br};
            case SplitLayout::Tall1: return {tl, right, bl};
            case SplitLayout::Tall2: return {tl, bl, right};
            default: return {tl, tr, bl};
        }
    }
    int cols = 1;
    int rows = 1;
    if (panes == 2) {
        cols = layout == SplitLayout::TopBottom ? 1 : 2;
        rows = layout == SplitLayout::TopBottom ? 2 : 1;
    } else if (panes <= 4 && panes > 2) {
        cols = rows = 2;
    } else if (panes > 4) {
        cols = 3;
        rows = 2;
    }
    for (int i = 0; i < panes; i++) {
        const int c = i % cols;
        const int r = i / cols;
        const int x0 = width * c / cols;
        const int x1 = width * (c + 1) / cols;
        const int y0 = height * r / rows;
        const int y1 = height * (r + 1) / rows;
        out.push_back({x0, y0, x1 - x0, y1 - y0});
    }
    return out;
}

SplitLayout SplitLayoutNow() {
#if defined(_WIN32)
    if (SplitView()) {
        // coop-lobbycards5 (the README clips, 12-03: "Layout < Vertical >" over three panes in quadrants): a layout kept from another count
        // of panes (a third one added to two side by side) is drawn as its count's first (SplitPanes), so that is the one it is.
        // DC_SPLIT_MUTATE=layout_as_kept (twin): the kept one, as before.
        const SplitLayout kept = static_cast<SplitLayout>(C().layout.load());
        int               players[kSplitMaxViews] = {};
        const auto        offered = SplitLayoutsFor(SplitPanePlayers(players));
        return SplitMutated("layout_as_kept") || std::find(offered.begin(), offered.end(), kept) != offered.end() ? kept : offered[0];
    }
#endif
    return SplitLayout::SideBySide;
}

int SplitPanePlayers(int players[kSplitMaxViews]) {
#if defined(_WIN32)
    if (!SplitView()) {
        return 0;
    }
    const int views = static_cast<int>(std::clamp<std::uint32_t>(C().views.load(), 1, kSplitMaxViews));
    int       n = 0;
    for (int v = 0; v < views; v++) {
        if (V(v).left.load() == 0) {
            players[n++] = std::max(1, static_cast<int>(V(v).player.load()));
        }
    }
    return n;
#else
    (void) players;
    return 0;
#endif
}

bool SplitSetLayout(SplitLayout layout) {
#if defined(_WIN32)
    if (!SplitView()) {
        return false;
    }
    int        players[kSplitMaxViews] = {};
    const int  panes = SplitPanePlayers(players); // (the panes shown: one whose player quit has none)
    const auto offered = SplitLayoutsFor(panes);
    if (std::find(offered.begin(), offered.end(), layout) == offered.end()) {
        return false;
    }
    C().layout.store(static_cast<std::uint32_t>(layout));
    SplitLog("split: view %d picks the layout %s (%d panes)\n", S().view, SplitLayoutKey(layout), panes);
    return true;
#else
    (void) layout;
    return false;
#endif
}

bool SplitViewWindowSize(int &width, int &height) {
    if (!SplitView()) {
        return false;
    }
#if defined(_WIN32)
    Session      &s = S();
    const auto    start = Clock::now();
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    while (!s.ring->PaneSize(s.view, w, h)) {
        if (MsSince(start) > 10000.0) {
            SplitLog("split: view %d: no pane size from the window owner in 10 s\n", s.view);
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    width = static_cast<int>(w);
    height = static_cast<int>(h);
    SplitLog("split: view %d renders offscreen at %dx%d (its pane)\n", s.view, width, height);
    // The session's adapter (the window owner's, made before it laid the panes out): this copy's renderer prefers it.
    if (C().luid_valid.load() != 0) {
        _putenv_s("KZ_DEVICE_LUID", LuidHex(C().luid).c_str());
    }
    return true;
#else
    return false;
#endif
}

namespace {
bool g_view_headless = false; // coop-splitowner: this copy's window is a test's headless one (none to show again)
COOP_LOCAL(g_view_headless, "this copy's split-screen windows (presentation)");

[[maybe_unused]] bool ThisCopyHeadless() {
    return g_view_headless;
}
} // namespace

namespace {
struct PadClaims {
    std::atomic<std::uint32_t> owner[8]; // the claiming copy's pid, 0 none
    std::atomic<std::uint32_t> main_pid; // coop-pt3-focusstart: the PC's main window's copy (player 1's: the block's maker), 0 none
    std::atomic<std::uint32_t> front;    // the copy whose game window is in front (SplitNoteFront), 0 none of ours
    std::atomic<std::uint32_t> front_ms; // when it last said so (GetTickCount)
};

PadClaims *Claims() {
#if defined(_WIN32)
    COOP_LOCAL_FN(own) static PadClaims *claims = [] {
        char name[96] = "";
        if (const char *given = Env("DC_LOBBY_PADS_BLOCK"); given != nullptr && given[0] != '\0') {
            std::snprintf(name, sizeof name, "%s", given);
        } else {
            std::snprintf(name, sizeof name, "dc_coop_pads_%lu", GetCurrentProcessId());
            SetEnvironmentVariableA("DC_LOBBY_PADS_BLOCK", name); // (every copy this one starts reads the same block)
        }
        const std::string map_name = std::string("Local\\") + name;
        HANDLE            map = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(PadClaims), map_name.c_str());
        auto *block = map != nullptr ? static_cast<PadClaims *>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(PadClaims))) : nullptr;
        SplitLog("split: the PC's controller claims in %s%s\n", map_name.c_str(), block != nullptr ? "" : " (not made: every copy its own)");
        if (std::uint32_t none = 0; block != nullptr && block->main_pid.compare_exchange_strong(none, GetCurrentProcessId())) {
            SplitLog("split: this copy is the PC's main window (pid %lu)\n", GetCurrentProcessId());
        }
        return block; // (kept open for the copy's life)
    }();
    return claims;
#else
    return nullptr;
#endif
}

bool PidAlive(std::uint32_t pid) {
#if defined(_WIN32)
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (process == nullptr) {
        return false;
    }
    const bool alive = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return alive;
#else
    (void) pid;
    return false;
#endif
}
} // namespace

bool SplitPadClaim(int pad) {
#if defined(_WIN32)
    PadClaims *claims = Claims();
    if (claims == nullptr || pad < 0 || pad >= 8 || SplitMutated("pads_per_window")) { // (DC_SPLIT_MUTATE=pads_per_window, twin: no claims)
        return true;
    }
    const std::uint32_t me = GetCurrentProcessId();
    for (;;) {
        std::uint32_t owner = claims->owner[pad].load();
        if (owner == me) {
            return true;
        }
        if (owner != 0 && PidAlive(owner)) {
            SplitLog("split: controller %d is another window's (pid %u): no seat here\n", pad + 1, owner);
            return false;
        }
        if (claims->owner[pad].compare_exchange_strong(owner, me)) {
            SplitLog("split: controller %d claimed by this window (pid %u)\n", pad + 1, me);
            return true;
        }
    }
#else
    (void) pad;
    return true;
#endif
}

void SplitPadRelease(int pad) {
#if defined(_WIN32)
    PadClaims *claims = Claims();
    if (claims == nullptr || pad < 0 || pad >= 8) {
        return;
    }
    std::uint32_t me = GetCurrentProcessId();
    if (claims->owner[pad].compare_exchange_strong(me, 0u)) {
        SplitLog("split: controller %d given back by this window\n", pad + 1);
    }
#else
    (void) pad;
#endif
}

// coop-pt3-multiwin (Jep's playtest 3, 12-01: "they still have their input from the first window active so they control p2 and p3"): a
// Multiwindow pick gave its controller back to nobody, and its window claimed it only once its own lobby was up, seconds later; in between
// the old window (still in front: the new one not shown yet) took that controller's next Start as a seat of its own. Its claim moves to the
// new window's copy in one step. DC_SPLIT_MUTATE=window_pad_freed (twin): given back to nobody, as before.
void SplitPadHand(int pad, unsigned long pid) {
#if defined(_WIN32)
    PadClaims *claims = Claims();
    if (claims == nullptr || pad < 0 || pad >= 8 || SplitMutated("window_pad_freed")) {
        SplitPadRelease(pad);
        return;
    }
    std::uint32_t me = GetCurrentProcessId();
    if (claims->owner[pad].compare_exchange_strong(me, static_cast<std::uint32_t>(pid))) {
        SplitLog("split: controller %d handed by this window to its new window (pid %lu)\n", pad + 1, pid);
    }
#else
    (void) pad;
    (void) pid;
#endif
}

bool SplitWindowInFront() {
    if (SplitView()) {
        return SplitWindowFocused();
    }
    SDL_Window *window = WindowHandle();
    return window != nullptr && SDL_GetKeyboardFocus() == window;
}

void SplitNoteFront() {
#if defined(_WIN32)
    if (PadClaims *claims = Claims(); claims != nullptr && Env("DC_LOBBY_TEST_FOCUS") == nullptr && !ThisCopyHeadless()) {
        const bool in_front = SplitWindowInFront();
        std::uint32_t me = GetCurrentProcessId();
        if (in_front) {
            claims->front.store(me);
            claims->front_ms.store(static_cast<std::uint32_t>(GetTickCount()));
        } else {
            claims->front.compare_exchange_strong(me, 0u);
        }
    }
#endif
}

bool SplitMainTakesStart() {
#if defined(_WIN32)
    PadClaims *claims = Claims();
    if (claims == nullptr) {
        return true; // (no block: every copy its own PC's main)
    }
    const std::uint32_t me = GetCurrentProcessId();
    const std::uint32_t front = claims->front.load();
    const bool ours_in_front = front != 0 && front != me && static_cast<std::uint32_t>(GetTickCount()) - claims->front_ms.load() < 2000 && PidAlive(front);
    const std::uint32_t main_pid = claims->main_pid.load();
    return !ours_in_front && (main_pid == me || main_pid == 0 || !PidAlive(main_pid));
#else
    return true;
#endif
}

bool SplitCopyHeadless() {
    return ThisCopyHeadless();
}

bool SplitWindowFocused() {
#if defined(_WIN32)
    return SplitView() && C().owner_focus.load() != 0;
#else
    return false;
#endif
}

void SplitViewWindowMade(bool headless) {
    g_view_headless = headless;
    if (SplitView() && !headless) {
        SDL_ResetHint(SDL_HINT_AUDIO_DRIVER);
    }
}

#if defined(_WIN32)
namespace {

bool g_handover_pending = false; // view 0 to be: its window still shown, the owner not ready yet
COOP_LOCAL(g_handover_pending, "this copy's split-screen windows (presentation)");
bool g_handover_headless = false;
COOP_LOCAL(g_handover_headless, "this copy's split-screen windows (presentation)");

// The game's display settings, after a hand-over, are the owner's window's (platform/display.hpp's DisplayUseWindow).
WindowModeResult ForwardSetMode(const WindowConfig &config) {
    Control         &c = C();
    WindowModeResult result;
    result.before = {c.mode_fullscreen.load() != 0, static_cast<int>(c.mode_w.load()), static_cast<int>(c.mode_h.load())};
    result.requested = {config.fullscreen, config.width, config.height};
    result.observed = result.requested;
    if (result.before.fullscreen != config.fullscreen) {
        result.fullscreen_request = config.fullscreen;
    }
    c.want_lock.fetch_add(1);
    c.want_fullscreen = config.fullscreen ? 1u : 0u;
    c.want_w = static_cast<std::uint32_t>(std::max(config.width, 0));
    c.want_h = static_cast<std::uint32_t>(std::max(config.height, 0));
    c.want_lock.fetch_add(1);
    c.want_seq.fetch_add(1);
    SplitLog("split: the display settings ask the window for %s %dx%d\n", config.fullscreen ? "fullscreen" : "a window",
                 config.width, config.height);
    return result;
}

bool ForwardCurrentMode(WindowMode &mode) {
    Control &c = C();
    mode = {c.mode_fullscreen.load() != 0, static_cast<int>(c.mode_w.load()), static_cast<int>(c.mode_h.load())};
    return true;
}

bool ForwardTakeEvent() {
    COOP_LOCAL_FN(own) static std::uint32_t seen = 0;
    const std::uint32_t  now = C().mode_seq.load();
    return std::exchange(seen, now) != now;
}

// View 0's keyboard: the owner's window has the focus, so the keys held there come as this copy's own key events.
void ApplyForwardedKeys() {
    COOP_LOCAL_FN(own) static std::uint32_t seen = 0;
    COOP_LOCAL_FN(own) static std::uint32_t held[16] = {};
    Control             &c = C();
    if (c.key_seq.load() == seen) {
        return;
    }
    std::uint32_t bits[16];
    std::uint32_t mod = 0;
    for (;;) {
        const std::uint32_t lock = c.key_lock.load();
        if ((lock & 1u) != 0) {
            continue;
        }
        seen = c.key_seq.load();
        std::memcpy(bits, c.key_bits, sizeof bits);
        mod = c.key_mod;
        if (c.key_lock.load() == lock) {
            break;
        }
    }
    SDL_Window *window = WindowHandle();
    for (int word = 0; word < 16; word++) {
        const std::uint32_t changed = bits[word] ^ held[word];
        for (int bit = 0; bit < 32; bit++) {
            if ((changed & (1u << bit)) == 0) {
                continue;
            }
            const bool down = (bits[word] & (1u << bit)) != 0;
            SDL_Event  event{};
            event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            event.key.timestamp = SDL_GetTicksNS();
            event.key.windowID = window != nullptr ? SDL_GetWindowID(window) : 0;
            event.key.scancode = static_cast<SDL_Scancode>(word * 32 + bit);
            event.key.key = SDL_GetKeyFromScancode(event.key.scancode, static_cast<SDL_Keymod>(mod), false);
            event.key.mod = static_cast<SDL_Keymod>(mod);
            event.key.down = down;
            SDL_PushEvent(&event);
        }
        held[word] = bits[word];
    }
}

// coop-splitmouse (the developer 11-20, round B: "mouse for player 1"): the owner's window has the mouse too: what moves, turns and is pressed
// there comes as this copy's own mouse events (Kazarov's mouse.cpp reads only events: relative motion, the wheel, the buttons), so the
// game's mouse (its menus' pointer, the camera when its setting is on) is player 1's as in his own window. And the other way: while
// the game's pointer owns the cursor, the owner hides the system one over its window, as his own window did.
// DC_SPLIT_MUTATE=mouse_unforwarded (twin): nothing forwarded, as before.
void ApplyForwardedMouse() {
    COOP_LOCAL_FN(own) static std::uint32_t seen = 0;
    COOP_LOCAL_FN(own) static double        x = 0.0, y = 0.0, wheel = 0.0;
    COOP_LOCAL_FN(own) static std::uint32_t held = 0;
    COOP_LOCAL_FN(own) static bool          first = true;
    Control             &c = C();
    c.cursor_hidden.store(MouseOwnsCursor() ? 1u : 0u);
    if (c.mouse_seq.load() == seen) {
        return;
    }
    double        nx = 0.0, ny = 0.0, nw = 0.0;
    std::uint32_t buttons = 0;
    for (;;) {
        const std::uint32_t lock = c.mouse_lock.load();
        if ((lock & 1u) != 0) {
            continue;
        }
        seen = c.mouse_seq.load();
        nx = c.mouse_x;
        ny = c.mouse_y;
        nw = c.mouse_wheel;
        buttons = c.mouse_buttons;
        if (c.mouse_lock.load() == lock) {
            break;
        }
    }
    if (std::exchange(first, false)) { // (what moved before this copy looked is not its)
        x = nx;
        y = ny;
        wheel = nw;
    }
    SDL_Window         *window = WindowHandle();
    const SDL_WindowID  id = window != nullptr ? SDL_GetWindowID(window) : 0;
    const float         dx = static_cast<float>(nx - x);
    const float         dy = static_cast<float>(ny - y);
    const float         dw = static_cast<float>(nw - wheel);
    x = nx;
    y = ny;
    wheel = nw;
    if (dx != 0.0f || dy != 0.0f) {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.timestamp = SDL_GetTicksNS();
        event.motion.windowID = id;
        event.motion.xrel = dx;
        event.motion.yrel = dy;
        event.motion.state = buttons;
        SDL_PushEvent(&event);
    }
    if (dw != 0.0f) {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.timestamp = SDL_GetTicksNS();
        event.wheel.windowID = id;
        event.wheel.y = dw;
        event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        SDL_PushEvent(&event);
    }
    for (int b = 1; b <= 5; b++) {
        const std::uint32_t bit = SDL_BUTTON_MASK(b);
        if (((buttons ^ held) & bit) == 0) {
            continue;
        }
        SDL_Event event{};
        event.type = (buttons & bit) != 0 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.timestamp = SDL_GetTicksNS();
        event.button.windowID = id;
        event.button.button = static_cast<std::uint8_t>(b);
        event.button.down = (buttons & bit) != 0;
        event.button.clicks = 1;
        SDL_PushEvent(&event);
    }
    held = buttons;
    if (EnvInt("DC_SPLIT_TEST_MOUSE_LOG", 0) != 0) {
        SplitLog("split: view 0's mouse from the window: motion %.0f %.0f, wheel %.1f, buttons %#x (the game's mouse held %#x)\n", dx, dy, dw, buttons, MouseButtons());
    }
}

// The swap (D3): right after a composition, this copy's window hidden (its own thread: at once), then the owner shows its
// own within the same display frame; the renderer drops its swapchain and draws the pane offscreen from now on.
void HandOverNow() {
    Session &s = S();
    Control &c = C();
    SDL_Window *window = WindowHandle();
    if (!g_handover_headless) {
        DwmCall("DwmFlush", nullptr, 0, nullptr, 0);
    }
    if (window != nullptr) {
        SDL_HideWindow(window);
    }
    V(0).shown.store(0);
    c.handover_ns[kHandoverHidden].store(NowNs());
    c.handover.store(kHandoverHidden);
    gfx::RendererDetachWindow();
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    if (window != nullptr) {
        // A fullscreen or maximised window keeps its size whatever is asked (the visible check's fullscreen run: its frames
        // stayed 1920x1080, too big for the pane): hidden, it leaves both first. (The owner's window took the state over.)
        SDL_SetWindowFullscreen(window, false);
        SDL_RestoreWindow(window);
        SDL_SyncWindow(window);
    }
    if (s.ring->PaneSize(0, w, h)) {
        gfx::RendererSetOffscreenSize(static_cast<int>(w), static_cast<int>(h));
    }
    if (!g_handover_headless) {
        DisplayUseWindow({ForwardSetMode, ForwardCurrentMode, ForwardTakeEvent});
    }
    s.view = 0;
    s.served = {0};
    g_view_now.store(0);
    g_handover_pending = false;
    s.role.store(SplitRole::View, std::memory_order_release);
    SplitLog("split: view 0: this copy's window handed to the window owner (hidden; its pane %ux%u offscreen)\n", w, h);
}

} // namespace
#endif

bool g_first_load_wanted = false; // coop-splitfirstload: the lobby's split start, its first load shared (taken at the hand-over)
COOP_LOCAL(g_first_load_wanted, "this copy's split-screen windows (presentation)");

bool SplitStartSession(int views, char *why, std::size_t why_size) {
#if defined(_WIN32)
    g_first_load_wanted = !SplitMutated("first_load_per_pane");
    Session &s = S();
    if (SplitRoleNow() != SplitRole::None || g_handover_pending) {
        std::snprintf(why, why_size, "already split");
        return false;
    }
    if (gfx::ActiveRenderThreadMode() != gfx::RenderThreadMode::Async) {
        std::snprintf(why, why_size, "the render thread is off (Options)");
        return false;
    }
    char name[64];
    std::snprintf(name, sizeof name, "%s", SessionName(Env("DC_SPLIT_SESSION")).c_str());
    if (name[0] == '\0') {
        std::snprintf(name, sizeof name, "s%lu", GetCurrentProcessId());
    }
    // coop-drop33 (tests): DC_SPLIT_TEST_STALE_SESSION=1: an earlier session's block under this very name, held open (its player 1 dropped
    // and left: the teardown of the lane's test before) as this session is made
    if (EnvInt("DC_SPLIT_TEST_STALE_SESSION", 0) == 1) {
        COOP_LOCAL_FN(own) static HANDLE       stale = nullptr;
        const std::string   stale_name = std::string("Local\\dc_split_") + name;
        const std::uint64_t slot_bytes = SlotPixelsWanted(0, 0) * 4;
        const std::size_t   total = HeaderBytes() + slot_bytes * (kSlots + 1) * kSplitMaxViews;

        stale = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(total >> 32), static_cast<DWORD>(total & 0xffffffffu),
                                   stale_name.c_str());
        if (stale != nullptr) {
            if (auto *head = static_cast<Header *>(MapViewOfFile(stale, FILE_MAP_ALL_ACCESS, 0, 0, HeaderBytes())); head != nullptr) {
                head->version = kVersion;
                head->max_views = kSplitMaxViews;
                head->slots = kSlots;
                head->slot_bytes = slot_bytes;
                head->control.dropped_bits.store(1u << 1);
                head->control.owner_pid.store(4);
                head->magic.store(kMagic);
                UnmapViewOfFile(head);
                SplitLog("split: test: an earlier session's block held under %s (its player 1 dropped)\n", stale_name.c_str());
            }
        }
    }
    auto ring = std::make_unique<SharedRing>();
    int window_px_w = 0;
    int window_px_h = 0;
    if (SDL_Window *window = WindowHandle()) {
        SDL_GetWindowSizeInPixels(window, &window_px_w, &window_px_h);
    }
    if (!ring->Open(name, SlotPixelsWanted(window_px_w, window_px_h))) {
        std::snprintf(why, why_size, "no shared memory");
        return false;
    }
    s.ring = std::move(ring);
    s.name = name;
    Control &c = C();
    c.views.store(static_cast<std::uint32_t>(std::clamp(views, 1, kSplitMaxViews)));
    c.layout.store(static_cast<std::uint32_t>(SplitFirstLayout()));
    c.solo_view.store(-1);
    c.lobby_view.store(-1);
    c.lobby_ask.store(-1);
    c.lobby_for.store(-1);
    // coop-splitfirstload (the developer 11-21): the lobby's start loads everyone together: view 0's load across the window, the panes once
    // every pane's game is in play (FirstLoadPump). DC_SPLIT_MUTATE=first_load_per_pane (twin): each pane its own load, as before.
    c.first_load.store(g_first_load_wanted ? 1u : 0u);
    if (g_first_load_wanted) {
        c.solo_view.store(0);
        SplitLog("split: the first load is shared: view 0's across the window till every pane plays\n");
    }
    c.host_closing.store(0);
    c.left_bits.store(0);
    if (!SplitMutated("session_block_kept")) {
        c.dropped_bits.store(0); // coop-drop33: as the Leave bits (the block's maker starts it afresh as well, Open)
        c.unheard_bits.store(0);
    }
    std::atexit([] {
        // (coop-v03pt2-g13d: player 1's view 0 alone: another window's first player is one of its panes, its exit closes nothing)
        if (SplitView() && S().view == 0 && !SplitMutated("host_exit_waits") &&
            (V(0).player.load() <= 1 || SplitMutated("first_player_closes_window"))) {
            // (DC_SPLIT_TEST_HOST_EXIT_LATE_MS=N: this word N ms late, as a loaded PC's exit: his Leave reaches the others first)
            if (const int late = EnvInt("DC_SPLIT_TEST_HOST_EXIT_LATE_MS", 0); late > 0) {
                SplitLog("split: test: view 0's exit word %d ms late\n", late);
                Sleep(static_cast<DWORD>(late));
            }
            C().host_closing.store(1); // coop-splitclose: his game's exit: the window goes with it
        }
    });
    // The window to take over: its place, size, fullscreen state, title.
    g_handover_headless = Env("DC_SPLIT_OWNER_HEADLESS") != nullptr || (g_view_headless && !SplitMutated("owner_shown_headless")); // (coop-splitname)
    if (SDL_Window *window = WindowHandle()) {
        int x = 0, y = 0, w = 0, h = 0;
        SDL_GetWindowPosition(window, &x, &y);
        SDL_GetWindowSize(window, &w, &h);
        const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
        c.win_x = x;
        c.win_y = y;
        c.win_w = w;
        c.win_h = h;
        c.win_fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0 ? 1u : 0u;
        c.win_maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0 ? 1u : 0u;
        c.win_handle = reinterpret_cast<std::uint64_t>(
            SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
        std::snprintf(c.title, sizeof c.title, "%s", SDL_GetWindowTitle(window));
        c.mode_fullscreen.store(c.win_fullscreen);
        c.mode_w.store(static_cast<std::uint32_t>(w));
        c.mode_h.store(static_cast<std::uint32_t>(h));
        SplitLog("split: view 0's window to hand over: %d,%d %dx%d%s%s\n", x, y, w, h, c.win_fullscreen ? " fullscreen" : "",
                     c.win_maximized ? " maximised" : "");
    }
    if (std::uint8_t luid[8] = {}; gfx::RendererDeviceLuid(luid)) { // (the owner and every view go on this copy's adapter)
        std::memcpy(c.luid, luid, 8);
        c.luid_valid.store(1);
    }
    V(0).provider_pid.store(GetCurrentProcessId());
    // coop-sixseats: view 0 is this PC's first player: the host's player 1, or on a joining PC its own player (the lobby's seat)
    V(0).player.store(static_cast<std::uint32_t>(coop::OwnPlayer().or_host().n()));
    V(0).shown.store(1); // (this copy's window is up until the swap)
    c.handover_ns[kHandoverSwap].store(NowNs());
    c.handover.store(kHandoverSwap);
    g_handover_pending = true;
    if (!StartWindowOwner()) {
        std::snprintf(why, why_size, "the window owner did not start");
        g_handover_pending = false;
        return false;
    }
    SplitLog("split: session %s: %d pane(s); the window owner takes this copy's window over when ready\n", name,
                 static_cast<int>(c.views.load()));
    return true;
#else
    (void) views;
    std::snprintf(why, why_size, "Windows only");
    return false;
#endif
}

const char *SplitSessionName() {
    return S().name.c_str();
}

int SplitAddView(char *why, std::size_t why_size) {
#if defined(_WIN32)
    if (!SplitView() || S().view != 0 || !S().ring) {
        std::snprintf(why, why_size, "%s", SplitView() ? "only the window's first pane adds one" : "not split");
        return -1;
    }
    Control      &c = C();
    std::uint32_t views = c.views.load();
    if (views >= static_cast<std::uint32_t>(kSplitMaxViews)) {
        std::snprintf(why, why_size, "the window has %d panes already", kSplitMaxViews);
        return -1;
    }
    const int view = static_cast<int>(views);
    V(view).left.store(0);
    V(view).in_play.store(0);
    V(view).refused.store(0);
    V(view).player.store(0);
    c.views.store(views + 1);
    SplitLog("split: session %s: pane %d added in play (%u panes now)\n", S().name.c_str(), view, views + 1);
    return view;
#else
    std::snprintf(why, why_size, "Windows only");
    return -1;
#endif
}

#if defined(_WIN32)
namespace {
// coop-splitowner (the developer 11-20, round D: "owner (window) crash -> player 1's game must get its window back"): the owner's process is
// gone without the session's quit (a crash, a kill): no window shows any pane, and every view's game ran on with none of its own,
// player 1's too (his window handed over and hidden). Each view takes its own window back: shown where his was (view 0: its place,
// size and fullscreen; another view at its pane's size), the renderer drawing to it again (RendererAttachWindow), the display settings
// its own again; it is no split view from then on (a plain window of its own, as multi screen: the lockstep goes on untouched).
// DC_SPLIT_MUTATE=owner_gone_ignored (twin): nothing done, every game windowless, as before.
bool OwnerGone() {
    COOP_LOCAL_FN(own) static HANDLE        process = nullptr;
    COOP_LOCAL_FN(own) static std::uint32_t opened_for = 0;
    const std::uint32_t  pid = C().owner_pid.load();
    if (pid == 0 || C().quit.load() != 0) {
        return false;
    }
    if (pid != opened_for) {
        if (process != nullptr) {
            CloseHandle(process);
        }
        process = OpenProcess(SYNCHRONIZE, FALSE, pid);
        opened_for = pid;
    }
    return process == nullptr || WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
}

void TakeOwnWindowBack(bool headless) {
    Session &s = S();
    Control &c = C();
    SDL_Window *window = WindowHandle();
    const int   view = s.view;
    std::uint32_t pane_w = 0, pane_h = 0;
    s.ring->PaneSize(view, pane_w, pane_h);
    bool attached = false;
    if (!headless && window != nullptr) {
        if (view == 0 && c.win_w > 0 && c.win_h > 0) {
            SDL_SetWindowSize(window, c.win_w, c.win_h);
            SDL_SetWindowPosition(window, c.win_x, c.win_y);
        } else if (pane_w > 0 && pane_h > 0) {
            SDL_SetWindowSize(window, static_cast<int>(pane_w), static_cast<int>(pane_h));
        }
        attached = gfx::RendererAttachWindow();
        SDL_ShowWindow(window);
        if (view == 0 && c.mode_fullscreen.load() != 0) {
            SDL_SetWindowFullscreen(window, true);
        }
        DisplayUseWindow(DisplayWindow{});
    } else {
        gfx::RendererSetOffscreenSize(0, 0);
    }
    V(view).shown.store(window != nullptr && !headless ? 1u : 0u);
    s.role.store(SplitRole::None, std::memory_order_release);
    SplitLog("split: view %d: the window owner is gone (pid %u, no quit): this copy takes its own window back (%s), link tick %lld\n", view,
             c.owner_pid.load(), headless ? "headless: none to show" : attached ? "shown, drawn to again" : "shown; the renderer could not draw to it",
             static_cast<long long>(NetplayLinkTick()));
}
} // namespace
#endif

#if defined(_WIN32)
namespace {
// coop-splitfirstload: each view says whether its game is in play (a town or a floor, its load done, no catch-up under way; a view other
// than player 1's also linked); view 0 gives the panes back once every view that has not left plays (a view whose render thread has
// stood 5 s, gone, is not waited for).
void FirstLoadPump() {
    Session  &s = S();
    Control  &c = C();
    const bool playing = (dc::game::mode == 2 || dc::game::mode == 3) /* (main.hpp's GAME_MODE_EDIT, GAME_MODE_DUNGEON) */ && !NetplayCatchUnderWay() &&
                         (s.view == 0 || NetplayLinkUp()) && dc::game::end_flag != 0;
    V(s.view).in_play.store(playing ? 1u : 0u);
    V(s.view).refused.store(NetplaySeatRefused()[0] != '\0' ? 1u : 0u);
    if (s.view != 0 || c.first_load.load() == 0) {
        return;
    }
    // coop-undercards (Jep 12-02: "screen splitting when both players join the town should happen under the splash card ... so that when the
    // splash card ends, they're already set up"): the panes are laid out the moment view 0's own card is over (its load done: the card faded
    // to black), while the window is black, never after its game was shown across the window; till every pane plays each pane stays black
    // (the window owner's FirstLoadBlack), view 0's held card black too. The first frame after the card is the final layout, and no frame of
    // a pane's game shows before every pane plays. Same for every pane count and every view. DC_SPLIT_MUTATE=panes_after_card (twin): the
    // panes only once every pane plays, the card held at full across the window over his first play, as before.
    COOP_LOCAL_FN(own) static bool card_seen = false; // (its load's card seen running: the panes never laid out before it)
    card_seen = card_seen || dc::game::end_flag == 0;
    if (playing && card_seen && !SplitMutated("panes_after_card")) {
        std::int32_t across = 0;
        if (c.solo_view.compare_exchange_strong(across, -1)) {
            SplitLog("split: view 0's area card is over: the panes laid out under its black till every pane plays, link tick %lld\n",
                     static_cast<long long>(NetplayLinkTick()));
        }
    }
    const int          views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    const std::int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    // (a view not started yet is still loading; one that started and stood 5 s is gone; a seat whose copy never starts is not waited
    // for past 3600 link ticks of player 1's play; coop-refusedpane: nor one whose join the host refused: every pane stayed black for those 3600)
    COOP_LOCAL_FN(own) static std::int64_t played_from = -1;
    if (V(0).in_play.load() != 0 && played_from < 0) {
        played_from = NetplayLinkTick();
    }
    const bool waited_long = played_from >= 0 && NetplayLinkTick() - played_from > 3600;
    for (int v = 0; v < views && !waited_long; v++) {
        const std::int64_t beat = V(v).heartbeat_ns.load();
        const bool         gone = beat != 0 && now - beat > 5'000'000'000LL;
        if (V(v).left.load() == 0 && !gone && V(v).in_play.load() == 0 && V(v).refused.load() == 0) {
            return;
        }
    }
    c.first_load.store(0);
    std::int32_t mine = 0;
    c.solo_view.compare_exchange_strong(mine, -1);
    SplitLog("split: the first load is done on every pane: the panes, link tick %lld\n", static_cast<long long>(NetplayLinkTick()));
}

// coop-splitgather (the developer 11-20, option 1): the story gather's sharing, decided on the starter's copy each pump. Shared once every split
// player on this screen is in the gather (its starter, or accepted: a player still asked keeps their own pane and question; one who said
// no plays on in their own pane, so nothing is shared), through the gather's load (nowload's end_flag 0) until it ends; a gather that
// closes without a load (cancelled) gives the panes back 120 ticks on. DC_SPLIT_MUTATE=gather_per_pane (twin): each pane its own.
void GatherPump() {
    COOP_LOCAL_FN(own) static bool         shared = false;
    COOP_LOCAL_FN(own) static bool         loaded = false;
    COOP_LOCAL_FN(own) static std::int64_t closed_at = -1;
    Session            &s = S();
    Control            &c = C();
    const int           me = coop::LinkPlayer().n();
    const std::int64_t  tick = NetplayLinkTick();
    const int           views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    // (open now, or closed since the last pump: an answer that completes the gather starts it on the same tick, the box never seen
    // open with everyone in; Get() is then the closed session's statuses)
    COOP_LOCAL_FN(own) static bool         was_open = false;
    const bool          open_now = coop::ready::IsOpen();
    bool                everyone = (open_now || was_open) && me > 0 && coop::ready::Get().initiator == me && !SplitMutated("gather_per_pane");
    was_open = open_now;
    // coop-gatherpump: a pane with no player yet (a seat taken in play, SplitAddView: its copy on its own card, not linked) is nobody in the
    // gather: it keeps the panes (its card drawn, never hidden behind the gather), as the shared lobby leaves it (coop-pt4joinflow).
    // DC_SPLIT_MUTATE=gather_skips_unseated (twin): it counts as in, the gather across the window, its pane hidden, as before.
    COOP_LOCAL_FN(own) static bool told_unseated = false;
    told_unseated = told_unseated && (open_now || was_open);
    for (int v = 0; v < views && everyone; v++) {
        const int p = static_cast<int>(V(v).player.load());
        everyone = V(v).left.load() != 0 || (p <= 0 && SplitMutated("gather_skips_unseated")) || (p > 0 && coop::ready::Accepted(p));
        if (p <= 0 && V(v).left.load() == 0 && !told_unseated) {
            told_unseated = true;
            SplitLog("split: view %d: view %d's pane has no player yet (player %d, a seat joining) in player %d's story gather: %s, link tick %lld\n", s.view, v, p,
                     me, everyone ? "counted in" : "the panes stay", static_cast<long long>(tick));
        }
    }
    if (everyone && !shared) {
        shared = true;
        loaded = false;
        closed_at = -1;
        c.solo_view.store(s.view);
        SplitLog("split: view %d: every split player is in player %d's story gather: its box, black and load across the window, link tick %lld\n",
                 s.view, me, static_cast<long long>(tick));
    }
    if (!shared || coop::ready::IsOpen()) {
        return;
    }
    closed_at = closed_at < 0 ? tick : closed_at;
    loaded = loaded || dc::game::end_flag == 0;
    if ((loaded && dc::game::end_flag != 0) || (!loaded && tick - closed_at > 120)) {
        shared = false;
        if (c.solo_view.load() == s.view) {
            c.solo_view.store(-1);
        }
        SplitLog("split: view %d: the story gather %s: the panes again, link tick %lld\n", s.view,
                 loaded ? "loaded" : "began (no load of its own: its scene plays in each pane)",
                 static_cast<long long>(tick));
    }
}
} // namespace

namespace {
// coop-splitsettings (the developer 11-20: "every Options > display/graphics row still works in split screen"): one window and one screen, so
// the display and graphics settings are the session's: a split player's change (any copy's Options) goes into the shared header,
// every other view takes the same fields into its own settings (ConfigChange: its change hooks apply them, as its own Options would),
// and the window owner takes what is its own (the present mode and the fps cap; fullscreen and the window's size come to it from view 0's
// display settings as before). The session starts with player 1's. DC_SPLIT_MUTATE=settings_per_copy (twin): each copy its own, as before.
using dc::platform::Config;

bool g_settings_applying = false;
COOP_LOCAL(g_settings_applying, "this copy's split-screen windows (presentation)");

void CopyDisplaySettings(Config &to, const Config &from) {
    to.present_mode = from.present_mode;
    to.max_fps = from.max_fps;
    to.window_width = from.window_width;
    to.window_height = from.window_height;
    to.fullscreen = from.fullscreen;
    to.show_fps = from.show_fps;
    to.fps_detail = from.fps_detail;
    to.interpolation = from.interpolation;
    to.aspect = from.aspect;
    to.ui_scale = from.ui_scale;
    to.render_scale = from.render_scale;
    to.detail_distance = from.detail_distance;
    to.shadow_distance = from.shadow_distance;
    to.anisotropy = from.anisotropy;
    to.enhanced_cloth = from.enhanced_cloth;
    to.options.soft_focus = from.options.soft_focus;
    to.text_shadow = from.text_shadow;
    to.glyph_shadow = from.glyph_shadow;
    to.name_shadow = from.name_shadow;
    to.floor_shadow = from.floor_shadow;
    to.boss_shadow = from.boss_shadow;
}

bool SameDisplay(const Config &a, const Config &b) {
    Config copy = a;
    CopyDisplaySettings(copy, b);
    return copy == a;
}

std::string DisplaySummary(const Config &c) {
    char line[320];
    std::snprintf(line, sizeof line,
                  "window %dx%d%s, present %d, max fps %.0f, interpolation %d, aspect %d, ui scale %.2f, render scale %.2f, detail %.0f, "
                  "shadow distance %.0f, anisotropy %d, cloth %d, soft focus %d",
                  c.window_width, c.window_height, c.fullscreen ? " fullscreen" : "", static_cast<int>(c.present_mode), c.max_fps,
                  c.interpolation ? 1 : 0, static_cast<int>(c.aspect), c.ui_scale, c.render_scale, c.detail_distance, c.shadow_distance,
                  c.anisotropy, c.enhanced_cloth ? 1 : 0, c.options.soft_focus ? 1 : 0);
    return line;
}

void PublishSettings(const Config &config, int view, const char *why) {
    SettingsBlock     &b = S().ring->H().settings;
    const std::string text = dc::platform::ConfigSerialize(config);
    if (text.size() >= sizeof b.text) {
        SplitLog("split: view %d's settings too long to share (%zu bytes)\n", view, text.size());
        return;
    }
    b.lock.fetch_add(1);
    std::memcpy(b.text, text.data(), text.size());
    b.length = static_cast<std::uint32_t>(text.size());
    b.writer = view;
    b.lock.fetch_add(1);
    b.seq.fetch_add(1);
    SplitLog("split: view %d's display settings for the session (%s): %s\n", view, why, DisplaySummary(config).c_str());
}

bool ReadSettings(std::uint32_t &seen, Config &out, int &writer) {
    SettingsBlock &b = S().ring->H().settings;
    if (b.seq.load() == seen || b.seq.load() == 0) {
        return false;
    }
    std::string text;
    for (;;) {
        const std::uint32_t lock = b.lock.load();
        if ((lock & 1u) != 0) {
            continue;
        }
        seen = b.seq.load();
        writer = b.writer;
        text.assign(b.text, std::min<std::uint32_t>(b.length, sizeof b.text));
        if (b.lock.load() == lock) {
            break;
        }
    }
    out = dc::platform::ConfigParse(text);
    return true;
}

void SettingsChanged(const Config &before, const Config &after) {
    if (!SplitView() || g_settings_applying || SameDisplay(before, after) || SplitMutated("settings_per_copy")) {
        return;
    }
    PublishSettings(after, S().view, "its Options");
}

void SettingsPump() {
    COOP_LOCAL_FN(own) static bool          hooked = false;
    COOP_LOCAL_FN(own) static std::uint32_t seen = 0;
    Session             &s = S();
    if (!hooked) {
        hooked = true;
        dc::platform::ConfigAddChangeHook(SettingsChanged);
        if (s.view == 0 && !SplitMutated("settings_per_copy")) {
            PublishSettings(dc::platform::ConfigGet(), 0, "player 1's, at the session's start");
        }
    }
    // Test hook DC_SPLIT_TEST_SETTINGS=<link tick>:<key>=<value>,... (a view's copy): its player changes these in its Options then
    // (present, max_fps, ui_scale, render_scale, aspect, detail_distance, shadow_distance, anisotropy, cloth, soft_focus, interpolation,
    // width, height, fullscreen).
    if (COOP_LOCAL_FN(test) static const char *spec = Env("DC_SPLIT_TEST_SETTINGS"); spec != nullptr) {
        COOP_LOCAL_FN(test) static bool done = false;
        const char *colon = std::strchr(spec, ':');
        if (!done && colon != nullptr && NetplayLinkTick() >= std::atoll(spec)) {
            done = true;
            Config c = dc::platform::ConfigGet();
            for (const char *at = colon + 1; at != nullptr && *at != 0;) {
                char  key[32] = {};
                float v = 0.0f;
                if (std::sscanf(at, "%31[a-z_]=%f", key, &v) == 2) {
                    const std::string k = key;
                    if (k == "present") c.present_mode = static_cast<ConfigPresentMode>(static_cast<int>(v));
                    if (k == "max_fps") c.max_fps = v;
                    if (k == "ui_scale") c.ui_scale = v;
                    if (k == "render_scale") c.render_scale = v;
                    if (k == "aspect") c.aspect = static_cast<dc::platform::ConfigAspect>(static_cast<int>(v));
                    if (k == "detail_distance") c.detail_distance = v;
                    if (k == "shadow_distance") c.shadow_distance = v;
                    if (k == "anisotropy") c.anisotropy = static_cast<int>(v);
                    if (k == "cloth") c.enhanced_cloth = v != 0.0f;
                    if (k == "soft_focus") c.options.soft_focus = v != 0.0f;
                    if (k == "interpolation") c.interpolation = v != 0.0f;
                    if (k == "width") c.window_width = static_cast<int>(v);
                    if (k == "height") c.window_height = static_cast<int>(v);
                    if (k == "fullscreen") c.fullscreen = v != 0.0f;
                }
                at = std::strchr(at, ',');
                at = at != nullptr ? at + 1 : nullptr;
            }
            SplitLog("split: test: view %d's player changes the display settings at link tick %lld\n", s.view, static_cast<long long>(NetplayLinkTick()));
            dc::platform::ConfigChange(c);
        }
    }
    Config theirs;
    int    writer = -1;
    if (SplitMutated("settings_per_copy") || !ReadSettings(seen, theirs, writer) || writer == s.view) {
        return;
    }
    Config mine = dc::platform::ConfigGet();
    CopyDisplaySettings(mine, theirs);
    g_settings_applying = true;
    dc::platform::ConfigChange(mine);
    g_settings_applying = false;
    SplitLog("split: view %d took view %d's display settings: %s\n", s.view, writer, DisplaySummary(dc::platform::ConfigGet()).c_str());
}
} // namespace
#endif

// coop-pt3-split4fps test hook DC_GFX_TEST_GPU_BURN=<ms>:<hz> (Jep's playtest 3 #5: another program drawing, World of Warcraft, beside his split
// screen): this copy opens a Vulkan device of its own on a thread of its own (to the GPU another program: a context of its own) and, <hz> times a
// second, submits clears of a 4096x4096 image calibrated at its start to take about <ms> of GPU time, waiting for each. Fixed work, so every
// run of a comparison has the same load beside it. Says "gpuburn:" lines (its calibration, then each second's bursts and their GPU time).
void GpuBurnTestStart() {
    COOP_LOCAL_FN(test) static bool started = false;
    const char *spec = Env("DC_GFX_TEST_GPU_BURN");
    if (started || spec == nullptr) {
        return;
    }
    started = true;
    const double burn_ms = std::atof(spec);
    const char  *colon = std::strchr(spec, ':');
    const int    hz = colon != nullptr ? std::max(1, std::atoi(colon + 1)) : 60;
    // (one burner: the copies this one starts later, a split seat's, inherit its environment)
    SetEnvironmentVariableW(L"DC_GFX_TEST_GPU_BURN", nullptr);
    std::thread([burn_ms, hz] {
        const HMODULE lib = LoadLibraryW(L"vulkan-1.dll");
        const auto gipa = lib != nullptr ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void *>(GetProcAddress(lib, "vkGetInstanceProcAddr"))) : nullptr;
        if (gipa == nullptr) {
            SplitLog("gpuburn: no Vulkan loader\n");
            return;
        }
#define DC_VK(name) const auto name = reinterpret_cast<PFN_##name>(gipa(instance, #name))
        VkInstance instance = VK_NULL_HANDLE;
        DC_VK(vkCreateInstance);
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ici.pApplicationInfo = &app;
        if (vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS) {
            SplitLog("gpuburn: no instance\n");
            return;
        }
        DC_VK(vkEnumeratePhysicalDevices);
        DC_VK(vkGetPhysicalDeviceProperties);
        DC_VK(vkGetPhysicalDeviceQueueFamilyProperties);
        DC_VK(vkGetPhysicalDeviceMemoryProperties);
        DC_VK(vkCreateDevice);
        DC_VK(vkGetDeviceProcAddr);
        std::uint32_t count = 0;
        vkEnumeratePhysicalDevices(instance, &count, nullptr);
        std::vector<VkPhysicalDevice> phys(count);
        vkEnumeratePhysicalDevices(instance, &count, phys.data());
        VkPhysicalDevice           gpu = VK_NULL_HANDLE;
        VkPhysicalDeviceProperties props{};
        for (VkPhysicalDevice d : phys) { // (the discrete one, as the game picks)
            vkGetPhysicalDeviceProperties(d, &props);
            if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                gpu = d;
                break;
            }
        }
        if (gpu == VK_NULL_HANDLE) {
            SplitLog("gpuburn: no discrete GPU\n");
            return;
        }
        std::uint32_t families = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &families, nullptr);
        std::vector<VkQueueFamilyProperties> fam(families);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &families, fam.data());
        std::uint32_t family = 0;
        while (family < families && (fam[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) {
            family++;
        }
        const float             priority = 1.0f;
        VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qci.queueFamilyIndex = family;
        qci.queueCount = 1;
        qci.pQueuePriorities = &priority;
        VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        VkDevice device = VK_NULL_HANDLE;
        if (vkCreateDevice(gpu, &dci, nullptr, &device) != VK_SUCCESS) {
            SplitLog("gpuburn: no device\n");
            return;
        }
#define DC_VKD(name) const auto name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(device, #name))
        DC_VKD(vkGetDeviceQueue);
        DC_VKD(vkCreateImage);
        DC_VKD(vkGetImageMemoryRequirements);
        DC_VKD(vkAllocateMemory);
        DC_VKD(vkBindImageMemory);
        DC_VKD(vkCreateCommandPool);
        DC_VKD(vkAllocateCommandBuffers);
        DC_VKD(vkBeginCommandBuffer);
        DC_VKD(vkEndCommandBuffer);
        DC_VKD(vkResetCommandBuffer);
        DC_VKD(vkCmdPipelineBarrier);
        DC_VKD(vkCmdClearColorImage);
        DC_VKD(vkCreateFence);
        DC_VKD(vkResetFences);
        DC_VKD(vkWaitForFences);
        DC_VKD(vkQueueSubmit);
        VkQueue queue = VK_NULL_HANDLE;
        vkGetDeviceQueue(device, family, 0, &queue);
        VkImageCreateInfo img{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        img.imageType = VK_IMAGE_TYPE_2D;
        img.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        img.extent = {4096, 4096, 1};
        img.mipLevels = 1;
        img.arrayLayers = 1;
        img.samples = VK_SAMPLE_COUNT_1_BIT;
        img.tiling = VK_IMAGE_TILING_OPTIMAL;
        img.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkImage image = VK_NULL_HANDLE;
        vkCreateImage(device, &img, nullptr, &image);
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, image, &req);
        VkPhysicalDeviceMemoryProperties mem{};
        vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
        std::uint32_t type = 0;
        while (type < mem.memoryTypeCount && !((req.memoryTypeBits >> type & 1u) && (mem.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) {
            type++;
        }
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mai.allocationSize = req.size;
        mai.memoryTypeIndex = type;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        vkAllocateMemory(device, &mai, nullptr, &memory);
        vkBindImageMemory(device, image, memory, 0);
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = family;
        VkCommandPool pool = VK_NULL_HANDLE;
        vkCreateCommandPool(device, &pci, nullptr, &pool);
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        vkAllocateCommandBuffers(device, &cai, &cmd);
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(device, &fci, nullptr, &fence);
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        // one burst: `clears` clears of the image, submitted and waited for; its GPU time back in ms
        const auto burst = [&](int clears) {
            vkResetCommandBuffer(cmd, 0);
            VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            vkBeginCommandBuffer(cmd, &begin);
            VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange = range;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            for (int i = 0; i < clears; i++) {
                const VkClearColorValue color{{static_cast<float>(i & 1), 0.5f, 0.25f, 1.0f}};
                vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
                barrier.oldLayout = barrier.newLayout;
                barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            }
            vkEndCommandBuffer(cmd);
            vkResetFences(device, 1, &fence);
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            submit.commandBufferCount = 1;
            submit.pCommandBuffers = &cmd;
            const auto start = Clock::now();
            vkQueueSubmit(queue, 1, &submit, fence);
            vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
            return MsSince(start);
        };
        // calibration: the least of 5 bursts of 20 clears is one clear's GPU time x 20 (the game's own start beside it, so the least)
        double twenty = 1e9;
        for (int i = 0; i < 5; i++) {
            twenty = std::min(twenty, burst(20));
        }
        const int clears = std::max(1, static_cast<int>(burn_ms / (twenty / 20.0) + 0.5));
        SplitLog("gpuburn: %s: one clear %.3f ms: %d clears a burst (~%.1f ms of GPU), %d a second\n", props.deviceName, twenty / 20.0, clears, burn_ms, hz);
        const auto   period = std::chrono::nanoseconds(1'000'000'000 / hz);
        auto         next = Clock::now();
        auto         said = Clock::now();
        int          bursts = 0;
        double       sum = 0.0;
        for (;;) {
            sum += burst(clears);
            bursts++;
            if (MsSince(said) >= 1000.0) {
                SplitLog("gpuburn: %d bursts, %.1f ms each from submit to done\n", bursts, sum / bursts);
                said = Clock::now(), bursts = 0, sum = 0.0;
            }
            next += period;
            while (Clock::now() < next) {
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
        }
#undef DC_VK
#undef DC_VKD
    }).detach();
}

bool SplitViewPump() {
#if defined(_WIN32)
    GpuBurnTestStart(); // (a test's other program drawing beside the game)
    // Test hook DC_SPLIT_TEST_HANDOVER=<link tick>: this copy (not a view yet) starts a session of DC_SPLIT_VIEWS panes at that
    // tick, as the lobby's start does, and hands its window over (tests/test_split.py's hand-over).
    // (unlinked, a lone windowed copy: its pumps count instead of the link's ticks)
    COOP_LOCAL_FN(test) static long pumps = 0;
    pumps++;
    if (static const int at = EnvInt("DC_SPLIT_TEST_HANDOVER", -1); at >= 0 && SplitRoleNow() == SplitRole::None && !g_handover_pending &&
                                                                       std::max<long long>(NetplayLinkTick(), pumps) >= at) {
        COOP_LOCAL_FN(test) static bool tried = false;
        if (!tried) {
            tried = true;
            char why[96] = "";
            const bool started = SplitStartSession(std::clamp(EnvInt("DC_SPLIT_VIEWS", 2), 1, kSplitMaxViews), why, sizeof why);
            SplitLog("split: test hand-over at link tick %lld: %s\n", static_cast<long long>(NetplayLinkTick()),
                         started ? "session started" : why);
        }
    }
    if (g_handover_pending && C().handover.load() == kHandoverReady) {
        HandOverNow();
    }
#endif
    if (!SplitView()) {
        return true;
    }
#if defined(_WIN32)
    Session &s = S();
    if (COOP_LOCAL_FN(log) static bool said = false; !said) { // (after RendererInit: the adapter this copy got)
        said = true;
        std::uint8_t luid[8] = {};
        if (gfx::RendererDeviceLuid(luid)) {
            SplitLog("split: view %d renders on adapter LUID %s (the session's: %s)\n", s.view, LuidHex(luid).c_str(),
                         C().luid_valid.load() == 0 ? "none" : std::memcmp(luid, C().luid, 8) == 0 ? "same" : "DIFFERENT");
        }
    }
    if (OwnerGone() && !SplitMutated("owner_gone_ignored")) { // coop-splitowner
        TakeOwnWindowBack(g_view_headless);
        return true;
    }
    SettingsPump(); // coop-splitsettings
    FirstLoadPump(); // coop-splitfirstload
    GatherPump();   // coop-splitgather
    if (s.view == 0) {
        ApplyForwardedKeys();
        if (static const bool mouse_on = EnvInt("DC_SPLIT_MOUSE", 0) != 0; mouse_on) {
            ApplyForwardedMouse(); // coop-splitmouse (held: DC_SPLIT_MOUSE=1)
        }
    }
    SplitSameScreenTestTick();
    // Test hook DC_SPLIT_TEST_CLOSE_AT=<link tick> (view 0): player 1 closes his game then (the program's own close: SDL's quit, as
    // his window's close button gives it).
    if (static const int close_at = EnvInt("DC_SPLIT_TEST_CLOSE_AT", -1); close_at >= 0 && s.view == 0 && NetplayLinkTick() >= close_at) {
        COOP_LOCAL_FN(test) static bool closed = false;
        if (!closed) {
            closed = true;
            SplitLog("split: test: player 1 closes his game at link tick %lld\n", static_cast<long long>(NetplayLinkTick()));
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
        }
    }
    // Test hook DC_SPLIT_TEST_ADD_PANE_AT=<link tick> (view 0): a pane added in play then (SplitAddView, as a seat taken in play), its copy
    // never started: a seat joining, its player number not yet known (coop-gatherpump's row); after the first load, as a seat in play.
    if (static const int add_at = EnvInt("DC_SPLIT_TEST_ADD_PANE_AT", -1); add_at >= 0 && s.view == 0 && C().first_load.load() == 0 && NetplayLinkTick() >= add_at) {
        COOP_LOCAL_FN(test) static bool added = false;
        if (!added) {
            added = true;
            char why[96] = {};
            SplitLog("split: test: a pane added in play at link tick %lld: view %d %s\n", static_cast<long long>(NetplayLinkTick()),
                     SplitAddView(why, sizeof why), why);
        }
    }
    // Test hook DC_SPLIT_TEST_PICK_LAYOUT=<link tick>:<key> (a view's copy): this split player picks that layout then (the LAYOUT row's).
    if (COOP_LOCAL_FN(test) static const char *pick = Env("DC_SPLIT_TEST_PICK_LAYOUT"); pick != nullptr) {
        COOP_LOCAL_FN(test) static bool picked = false;
        const char *colon = std::strchr(pick, ':');
        if (!picked && colon != nullptr && NetplayLinkTick() >= std::atoll(pick)) {
            picked = true;
            for (std::uint32_t l = 0; l <= static_cast<std::uint32_t>(SplitLayout::Tall2); l++) {
                if (std::strcmp(colon + 1, SplitLayoutKey(static_cast<SplitLayout>(l))) == 0) {
                    SplitSetLayout(static_cast<SplitLayout>(l));
                }
            }
        }
    }
    // (coop-v03pt2-g13d: a view whose player quit keeps its number: at its title the link's answer is no player of the game's, and view 0 read as
    // player 1 closed its window as his game's end)
    if (const int me = coop::LinkPlayer().n(); me > 0 && V(s.view).left.load() == 0 && V(s.view).player.load() != static_cast<std::uint32_t>(me)) {
        V(s.view).player.store(static_cast<std::uint32_t>(me)); // (its netplay number: the lobby's seat order may differ)
    }
    // Test hook DC_SPLIT_TEST_HANG=<link tick>: a view's copy freezes there for good, its game thread and its keepalive (its render
    // thread still serves the owner's requests from what it kept): the lockstep waits until the link's drop detection says it is
    // gone (silence: the check-in, then the transport's word; a hang whose keepalive still says Busy waits kLoadWaitMs, 120 s).
    if (static const int hang = EnvInt("DC_SPLIT_TEST_HANG", -1); hang >= 0 && s.view > 0 && NetplayLinkTick() >= hang) {
        SplitLog("split: test: view %d's game hangs at link tick %lld\n", s.view, static_cast<long long>(NetplayLinkTick()));
        std::fflush(stderr);
        NetplayTestFreezeKeepalive(10 * 60 * 1000); // (frozen whole: its keepalive too, so the link's check finds silence, not a load)
        for (;;) { // (until the test stops this copy: its stop file, which a hung game never reads)
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if (const char *stop = std::getenv("DC_QA_STOP_FILE"); stop != nullptr && GetFileAttributesA(stop) != INVALID_FILE_ATTRIBUTES) {
                std::fflush(stderr);
                std::_Exit(0);
            }
        }
    }
    // A new pane size (the window resized, the layout changed): the offscreen window follows, the renderer at its next frame.
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    // (the renderer's own size, not the window's: a hidden window may keep the size SDL gave it)
    // (DC_SPLIT_MUTATE=pane_window_size, the pane UI test's twin: the view draws at the whole window's size, as the spike's
    // cropped pane did)
    if (SplitMutated("pane_window_size") && C().window_w.load() != 0 && s.ring->PaneSize(s.view, w, h)) {
        w = C().window_w.load();
        h = C().window_h.load();
    }
    if (COOP_LOCAL_FN(own) static std::uint32_t asked_w = 0, asked_h = 0; (w != 0 || s.ring->PaneSize(s.view, w, h)) && (w != asked_w || h != asked_h)) {
        const gfx::LogicalMapping now = gfx::GetLogicalMapping(gfx::kMainTarget);
        asked_w = w;
        asked_h = h;
        gfx::RendererSetOffscreenSize(static_cast<int>(w), static_cast<int>(h));
        SplitLog("split: view %d's pane is now %ux%u (was %ux%u)\n", s.view, w, h, now.pixel_width, now.pixel_height);
    }
    if (s.view == 0 && C().quit.load() != 0) {
        COOP_LOCAL_FN(log) static bool said = false;
        if (!said) {
            said = true;
            SplitLog("split: the window was closed: the session closes\n");
        }
        return false;
    }
#endif
    return true;
}

double SplitGameTick(const SplitTickFrame &frame) {
    if (!SplitView()) {
        return -1.0;
    }
#if defined(_WIN32)
    Session &s = S();
    // Unlinked (player 1 alone, before anyone joins): the link tick stands still, so this copy's own tick count is the clock.
    COOP_LOCAL_FN(own) static std::int64_t own = 0;
    own++;
    SplitTickFrame kept = frame;
    kept.span = g_span_tick.exchange(false);
    if (!NetplayHasPlayer()) {
        kept.tick = own;
    }
    const SplitTickFrame &frame_now = kept;
    {
        std::scoped_lock lock(g_kept_mutex);
        kept.serial = own;
        g_kept[static_cast<std::size_t>(own) % kKept] = frame_now;
    }
    for (const int v : s.served) {
        V(v).newest_tick.store(frame_now.tick);
    }
    if (s.view == 0) { // the lockstep clock the owner paces every view by
        Control &c = C();
        c.clock_lock.fetch_add(1);
        c.clock_tick = frame_now.tick;
        c.clock_start_ns = frame.start_ns;
        c.clock_length_ns = frame.length_ns;
        c.clock_lock.fetch_add(1);
    }
    // coop-splitfps: its pane's new frames a second as the window showed them (the owner's last second), the view's FPS counter's
    return static_cast<double>(V(s.view).shown_fps_milli.load()) / 1000.0;
#else
    return -1.0;
#endif
}

#if defined(_WIN32)
// A pane frame's pixels (g_readback) into the ring with its tag; false when it is bigger than a pane (its window kept its size).
bool PublishPaneFrame(Session &s, const PaneFrame &frame, std::uint32_t w, std::uint32_t h) {
    const int v = frame.v;
    if (static_cast<std::uint64_t>(w) * h > s.ring->MaxPanePixels()) {
        COOP_LOCAL_FN(log) static bool said = false;
        if (!said) {
            said = true;
            SplitLog("split: view %d's frame %ux%u is bigger than a pane (its window kept its size): not published\n", v, w, h);
        }
        return false;
    }
    const SplitTickFrame &chosen = frame.chosen;
    SplitFrameTag         tag;
    tag.seq = ++g_published[v];
    tag.request = frame.request;
    tag.tick = chosen.list ? chosen.tick : V(v).newest_tick.load();
    tag.alpha = frame.alpha;
    tag.length_ns = chosen.length_ns;
    tag.newest_ns = g_newest_ns;
    tag.shown_ns = chosen.list ? chosen.start_ns + static_cast<std::int64_t>(static_cast<double>(frame.alpha) * static_cast<double>(chosen.length_ns))
                               : NowNs();
    tag.width = w;
    tag.height = h;
    tag.render_ms = static_cast<float>(frame.render_ms);
    tag.readback_ms = static_cast<float>(frame.queue_ms);
    if (Verify()) {
        tag.hash = HashRgb(g_readback.data(), w, 0, 0, w, h);
    }
    const auto         publish_start = Clock::now();
    const std::int64_t publish_ns0 = NowNs();
    s.ring->Publish(v, tag, g_readback.data());
    if (ServeStatsOn() && frame.served_ns != 0 && v >= 0 && v < 8) {
        ServeStats  &st = g_serve_stats[v];
        const double gpu = static_cast<double>(NowNs() - frame.served_ns) / 1e6 - frame.render_ms;
        const double total = static_cast<double>(NowNs() - frame.asked_ns) / 1e6;
        const double pub = static_cast<double>(NowNs() - publish_ns0) / 1e6;
        const double wait = frame.taken_ns != 0 && frame.queued_ns != 0 ? static_cast<double>(frame.taken_ns - frame.queued_ns) / 1e6 : 0.0;
        st.queue += frame.queue_only_ms, st.queue_max = std::max(st.queue_max, frame.queue_only_ms);
        st.wait += wait, st.wait_max = std::max(st.wait_max, wait);
        st.take += frame.take_ms, st.take_max = std::max(st.take_max, frame.take_ms);
        st.pub += pub, st.pub_max = std::max(st.pub_max, pub);
        st.published++;
        st.gpu += gpu, st.gpu_max = std::max(st.gpu_max, gpu);
        st.total += total, st.total_max = std::max(st.total_max, total);
        st.late += total > 1000.0 / 144.0 ? 1 : 0;
    }
    if (const char *dump = Env("DC_SPLIT_DUMP"); dump != nullptr && v == s.view &&
                                                  tag.seq == static_cast<std::uint32_t>(EnvInt("DC_SPLIT_DUMP_SEQ", 600))) {
        gfx::WritePng(dump, g_readback.data(), w, h);
        SplitLog("split-v: frame %u (tick %lld) written to %s\n", tag.seq, static_cast<long long>(tag.tick), dump);
    }
    // coop-splitfps (DC_SPLIT_VERIFY, each 60th frame of a pane): its FPS counter by the numbers: the text the frame was drawn with
    // and the white pixels in its top left corner (the counter's: white letters on a dark backdrop; a scene seldom has pure white).
    if (Verify() && tag.seq % 60 == 0) {
        const std::uint32_t cw = std::min<std::uint32_t>(w, w / 2), ch = std::min<std::uint32_t>(h, 64);
        int                 white = 0;
        for (std::uint32_t y = 0; y < ch; y++) {
            const std::uint8_t *row = g_readback.data() + static_cast<std::size_t>(y) * w * 4;
            for (std::uint32_t x = 0; x < cw; x++) {
                white += row[x * 4] >= 0xF8 && row[x * 4 + 1] >= 0xF8 && row[x * 4 + 2] >= 0xF8 ? 1 : 0;
            }
        }
        SplitLog("split-fps: v %d seq %u counter %s '%s': %d white pixels in its corner (%ux%u of %ux%u)\n", v, tag.seq,
                 chosen.fps && !SplitMutated("fps_left_out") ? "drawn" : "none", chosen.fps ? chosen.fps_text.c_str() : "", white, cw, ch, w, h);
    }
    static const bool frame_trace = EnvInt("DC_SPLIT_FRAME_TRACE", 1) != 0; // (coop-sixperf: off in a measurement, as the owner's)
    if (frame_trace) {
        SplitLog("split-v: v %d seq %u req %u rt %lld ra %.4f t %lld a %.4f %ux%u render %.3f readback %.3f copy %.3f%s hash %016llx\n", v, tag.seq,
                 frame.request, static_cast<long long>(chosen.serial), 0.0f, static_cast<long long>(tag.tick), frame.alpha, w, h, frame.render_ms,
                 frame.queue_ms, MsSince(publish_start), frame.rendered ? "" : " still", static_cast<unsigned long long>(tag.hash));
    }
    return true;
}

// coop-sixperf: every pane frame whose readback the GPU has finished, oldest first, each published once with its own tag (a copy may
// serve several panes: each its own frames, in order; the ring keeps a pane's newest, so an older one published just before it is never
// shown after it). Waits for nothing.
void PublishFinishedPaneFrames(Session &s) {
    const auto window_took = [&](int v) { return V(v).taken.load() >= g_published[v] || SplitMutated("publish_all"); };
    for (const int v : s.served) { // (a held frame, once the window has read the one before it)
        if (HeldFrame &held = g_held[v]; held.on && window_took(v)) {
            held.on = false;
            g_readback.swap(held.pixels);
            PublishPaneFrame(s, held.frame, held.w, held.h);
        }
    }
    while (!g_pane_frames.empty() || !g_span_reads.empty()) {
        const auto         take_start = Clock::now();
        const std::int64_t take_ns = NowNs();
        std::uint32_t      w = 0, h = 0;
        std::uint64_t token = 0;
        if (!gfx::TakeFrameReadback(g_readback, w, h, token)) {
            return;
        }
        const double take_ms = MsSince(take_start);
        if (SpanTaken(token, w, h)) {
            continue;
        }
        const auto   it = std::find_if(g_pane_frames.begin(), g_pane_frames.end(), [&](const PaneFrame &f) { return f.token == token; });
        if (it == g_pane_frames.end()) {
            continue;
        }
        PaneFrame frame = *it;
        g_pane_frames.erase(it);
        frame.queue_ms += take_ms;
        frame.taken_ns = take_ns, frame.take_ms = take_ms;
        if (frame.v < 0 || frame.v >= kSplitMaxViews || (!g_held[frame.v].on && window_took(frame.v))) {
            PublishPaneFrame(s, frame, w, h);
            continue;
        }
        HeldFrame &held = g_held[frame.v];
        g_held_replaced += held.on ? 1 : 0;
        held.on = true, held.frame = frame, held.w = w, held.h = h;
        held.pixels.swap(g_readback); // (the readback buffer refilled by the next take)
    }
}
#endif

int SplitViewService() {
#if defined(_WIN32)
    Session &s = S();
    int      sleep_us = 250;
    // coop-sixperf: this hook's calls a second and the longest gap between two (a request waits for the next call), each second into
    // DC_PERF_LOG's folder (splitview-<pid>.txt) when it is set.
    {
        COOP_LOCAL_FN(log) static std::FILE *file = [] {
            const char *dir = std::getenv("DC_PERF_LOG");
            return dir != nullptr && *dir != '\0' ? std::fopen((std::string(dir) + "/splitview-" + std::to_string(GetCurrentProcessId()) + ".txt").c_str(), "w")
                                                   : static_cast<std::FILE *>(nullptr);
        }();
        COOP_LOCAL_FN(log) static std::int64_t from = 0, last = 0;
        COOP_LOCAL_FN(log) static long         calls = 0;
        COOP_LOCAL_FN(log) static double       worst = 0.0;
        const std::int64_t  now = NowNs();
        if (file != nullptr) {
            if (last != 0) {
                worst = std::max(worst, static_cast<double>(now - last) / 1e6);
            }
            last = now;
            calls++;
            if (from == 0) {
                from = now;
            } else if (now - from >= 1'000'000'000) {
                std::fprintf(file, "split-vs: views %d: %.0f calls/s, worst gap %.2f ms\n", s.served.empty() ? -1 : s.served.front(),
                             calls * 1e9 / static_cast<double>(now - from), worst);
                std::fflush(file);
                from = now, calls = 0, worst = 0.0;
            }
        }
    }
    if (ServeStatsOn()) {
        const std::int64_t now = NowNs();
        if (g_serve_last_call != 0) {
            const double gap = static_cast<double>(now - g_serve_last_call) / 1e6;
            g_serve_gap_max = std::max(g_serve_gap_max, gap);
            g_serve_gap_long += gap > 3.0 ? gap : 0.0, g_serve_gaps_long += gap > 3.0 ? 1 : 0;
        }
        g_serve_last_call = now;
        for (const int v : s.served) {
            ServeStats &st = g_serve_stats[v & 7];
            if (st.from == 0) {
                st.from = now;
            } else if (now - st.from >= 1'000'000'000) {
                const double n = static_cast<double>(std::max(1L, st.served)), p = static_cast<double>(std::max(1L, st.published));
                SplitLog("split-vserve: v %d: %ld served, %ld overwritten, %ld in a load's frame, %ld published (%ld over 6.94 ms), %ld held replaced; pickup %.2f ms "
                         "(worst %.2f), draw %.2f (worst %.2f), gpu %.2f (worst %.2f), request to publish %.2f (worst %.2f); hook gap worst %.2f ms, %ld over 3 ms (%.0f ms); "
                         "of the gpu: queue %.2f (worst %.2f), fence wait %.2f (worst %.2f), take %.2f (worst %.2f), publish %.2f (worst %.2f)\n",
                         v, st.served, st.overwritten, st.in_frame, st.published, st.late, g_held_replaced, st.pickup / n, st.pickup_max, st.render / n, st.render_max,
                         st.gpu / p, st.gpu_max, st.total / p, st.total_max, g_serve_gap_max, g_serve_gaps_long, g_serve_gap_long, st.queue / p, st.queue_max, st.wait / p, st.wait_max,
                         st.take / p, st.take_max, st.pub / p, st.pub_max);
                st = ServeStats{};
                st.from = now;
                g_serve_gap_max = 0.0, g_serve_gap_long = 0.0, g_serve_gaps_long = 0;
            }
        }
    }
    if (!SplitMutated("sync_readback")) {
        PublishFinishedPaneFrames(s); // (coop-sixperf: the frames queued by earlier calls, once the GPU has them)
        if (!g_pane_frames.empty() || std::any_of(std::begin(g_held), std::end(g_held), [](const HeldFrame &h) { return h.on; })) {
            sleep_us = 100; // (a readback on the GPU or a frame held for the window: look again in 0.1 ms, not the idle 0.25)
        }
    }
    for (const int v : s.served) {
        V(v).heartbeat_ns.store(NowNs());
        SplitRequest request;
        // Never block here: the render thread runs the game thread's device work (a load's texture uploads) between hook
        // calls, and a wait in the hook made every one of them wait too (the spike: an area load 150 ms -> 2.5 s).
        if (!s.ring->PendingRequest(v, g_served[v], request)) {
            continue;
        }
        if (ServeStatsOn() && g_served[v] != 0 && request.seq > g_served[v] + 1) {
            g_serve_stats[v & 7].overwritten += static_cast<long>(request.seq - g_served[v] - 1);
        }
        g_served[v] = request.seq;
        // The tick asked for, else the nearest kept (newest when it asks ahead of this copy: alpha 1 of the newest).
        // The frame this copy's own window would show at the moment asked for: its newest kept tick begun by then, at
        // (moment - its start) / its length (presentation.cpp's alpha); asked before any began, the oldest at 0. By time, never
        // by the link's tick, which stands still while the pair is apart (the developer's playtest 2: her pane 16 ticks old indoors).
        // DC_SPLIT_MUTATE=pace_by_tick (the twin): the newest kept frame of the link tick player 1's clock is at, as before.
        SplitTickFrame chosen;
        float          alpha = 0.0f;
        {
            std::scoped_lock      lock(g_kept_mutex);
            const SplitTickFrame *pick = nullptr;
            const SplitTickFrame *oldest = nullptr;
            for (const SplitTickFrame &k : g_kept) {
                if (!k.list) {
                    continue;
                }
                if (oldest == nullptr || k.serial < oldest->serial) {
                    oldest = &k;
                }
                if (k.start_ns <= request.target_ns && (pick == nullptr || k.serial > pick->serial)) {
                    pick = &k;
                }
            }
            if (SplitMutated("pace_by_tick") && oldest != nullptr) { // (the old pick: the kept frame of player 1's link tick)
                const std::int64_t clock = C().clock_tick;
                pick = nullptr;
                for (const SplitTickFrame &k : g_kept) {
                    if (k.list && k.tick == clock && (pick == nullptr || k.serial < pick->serial)) {
                        pick = &k;
                    }
                }
                pick = pick != nullptr ? pick : oldest;
            }
            for (const SplitTickFrame &k : g_kept) {
                if (k.list && k.length_ns > 0) {
                    g_newest_ns = std::max(g_newest_ns, k.start_ns + k.length_ns);
                }
            }
            if (pick != nullptr) {
                chosen = *pick;
                alpha = chosen.length_ns > 0
                            ? std::clamp(static_cast<float>(static_cast<double>(request.target_ns - chosen.start_ns) / static_cast<double>(chosen.length_ns)),
                                         0.0f, std::nextafter(1.0f, 0.0f))
                            : 0.0f;
            } else if (oldest != nullptr) {
                chosen = *oldest;
            }
        }
        // the developer's playtest 3 log (view 1, at each load): "gfx: RenderList inside a frame" / "ReadbackFrame inside a frame". A load draws its
        // own frames straight from the game thread (BeginFrame .. EndFrame); this service, on the render thread's idle hook, came in
        // while one was open and Kazarov refused both calls (no harm done: nothing drawn, nothing read, the request answered later). It
        // waits for the game's frame to close instead of asking (gfx::InFrame), so no call is refused and no readback wasted.
        if (gfx::InFrame() && !SplitMutated("serve_in_frame")) {
            g_serve_stats[v & 7].in_frame += ServeStatsOn() ? 1 : 0;
            sleep_us = std::min(sleep_us, 1000);
            continue;
        }
        const auto start = Clock::now();
        bool       rendered = false;
        if (chosen.list) {
            if (chosen.interpolation) {
                gfx::RenderOptions options;
                options.previous = chosen.previous.get();
                options.present = true;
                // (coop-splitfps: the FPS counter, in this pane as on a window of its own; DC_SPLIT_MUTATE=fps_left_out, the twin: none, as before)
                options.overlay = SplitMutated("fps_left_out") ? nullptr : chosen.fps.get();
                // the top layer is not the pane's (DC_SPLIT_MUTATE=span_in_panes, the twin: it is, in every pane)
                options.suppressed_2d_key = SplitMutated("span_in_panes") ? 0 : kSplitSpanKey;
                rendered = gfx::RenderList(*chosen.list, alpha, options);
            } else if (chosen.overlay) { // (the game's own non-interpolated frame: the arrival hold's black)
                rendered = gfx::RenderList(*chosen.overlay, 1.0f, {.present = true, .host = true});
                alpha = 1.0f;
            } else { // (not the canonical image itself: it holds the top layer, which no pane shows)
                gfx::RenderOptions options;
                options.present = true;
                options.overlay = SplitMutated("fps_left_out") ? nullptr : chosen.fps.get(); // (coop-splitfps)
                options.suppressed_2d_key = SplitMutated("span_in_panes") ? 0 : kSplitSpanKey;
                rendered = gfx::RenderList(*chosen.list, 1.0f, options);
                alpha = 1.0f;
            }
        }
        // No list to draw (a load's own frames): the newest image as it is, so the pane shows the load as a window would.
        PaneFrame frame;
        frame.v = v;
        frame.request = request.seq;
        frame.chosen = chosen;
        frame.alpha = alpha;
        frame.render_ms = MsSince(start);
        frame.rendered = rendered;
        if (ServeStatsOn()) {
            ServeStats &st = g_serve_stats[v & 7];
            frame.asked_ns = request.target_ns;
            frame.served_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(start.time_since_epoch()).count();
            const double pickup = static_cast<double>(frame.served_ns - request.target_ns) / 1e6;
            st.served++;
            st.pickup += pickup, st.pickup_max = std::max(st.pickup_max, pickup);
            st.render += frame.render_ms, st.render_max = std::max(st.render_max, frame.render_ms);
        }
        // coop-sixperf (the v0.3 bar, Jep: over 144 fps a pane): the readback without the wait. gfx::ReadbackFrame waited for the GPU to
        // finish everything queued (this frame's draw included) and made a buffer each time: ~2.9 ms of this hook's 6.9 a 144 Hz frame
        // (PC-02, 11-22), on the render thread the game thread's tick lease waits for (DCO-331: the hook must stay short). Now the copy is
        // queued behind the frame and published by a later call of this hook once the GPU has it (PublishFinishedPaneFrames, the hook's
        // first step), with the tag it had here: each frame once, in order, never after a newer one. DC_SPLIT_MUTATE=sync_readback
        // (twin): ReadbackFrame, waiting, as before.
        if (!SplitMutated("sync_readback")) {
            const auto queue_start = Clock::now();
            frame.token = ++g_readback_token;
            if (gfx::QueueFrameReadback(frame.token)) {
                frame.queue_ms = MsSince(queue_start);
                frame.queue_only_ms = frame.queue_ms, frame.queued_ns = NowNs();
                g_pane_frames.push_back(frame);
            } else if (g_unqueued++ % 600 == 0) {
                SplitLog("split: view %d: a pane frame's readback found every slot on the GPU: not published (%ld so far)\n", v, g_unqueued);
            }
            if (v == 0 && s.view == 0) {
                SpanTiles(chosen, request.width, request.height);
            }
            sleep_us = 0;
            continue;
        }
        const auto    read_start = Clock::now();
        std::uint32_t w = 0;
        std::uint32_t h = 0;
        if (!gfx::ReadbackFrame(g_readback, w, h)) {
            sleep_us = std::min(sleep_us, 1000);
            continue;
        }
        frame.queue_ms = MsSince(read_start);
        if (PublishPaneFrame(s, frame, w, h) && v == 0 && s.view == 0) {
            SpanTiles(chosen, w, h);
        }
        sleep_us = 0;
    }
    return sleep_us;
#else
    return 1000;
#endif
}

// ---- the window owner ----------------------------------------------------------------------------------------------------
namespace {

struct OwnerView {
    gfx::TextureHandle texture = gfx::kNullTexture;
    std::uint32_t      tex_w = 0, tex_h = 0;
    std::uint32_t      composed_seq = 0; // the frame in the texture
    SplitFrameTag      composed;
    std::uint32_t      pid = 0;
#if defined(_WIN32)
    HANDLE process = nullptr;
#endif
    bool              gone = false;
    bool              gone_said = false;
    bool              gone_by_link = false; // (coop-panedropback: gone by the link's word, its copy still there: back with the link)
    Clock::time_point gone_seen;
    double            wanted = 0.0;   // the position asked for this frame, by the last
    bool              size_said = false; // a frame of another size than its texture, said once
    std::uint32_t     tile_seq = 0;   // the top layer's piece over this pane, as composited
    bool              tile_on = false;
    std::int32_t      tile_box[4] = {};
    std::vector<std::uint8_t> tile;   // its pixels (premultiplied), the pane's size
    std::vector<std::uint8_t> frame;  // the view's last frame (while a piece is on: to lay a new piece over it)
    std::vector<std::uint8_t> laid;     // the frame with the piece laid over it
    std::uint64_t     src_hash = 0;   // DC_SPLIT_VERIFY: the frame as it came from the ring, whole
    std::uint64_t     src_sub = 0;    // and the part of it no divider covers
    std::int64_t      lag_window = 0; // the clock's tick less the view's newest, max this window
    std::int64_t      lag = 0;        // the lockstep phase in use
    std::int64_t      stall_tick = -1; // (its game's newest tick and since when: tick_timeout's, and coop-panedropback's "its game stands")
    Clock::time_point stall_since;
};

// A pane's frame (o.frame) with the top layer's piece (o.tile) laid over it, inside the piece's box: premultiplied colour + the
// frame's x (255 - alpha) / 255. Returns the composed pixels (o.composed).
const std::uint8_t *ComposeTile(OwnerView &o, std::uint32_t width) {
    o.laid = o.frame;
    for (int y = o.tile_box[1]; y < o.tile_box[3]; y++) {
        const std::size_t row = static_cast<std::size_t>(y) * width * 4;
        for (int x = o.tile_box[0]; x < o.tile_box[2]; x++) {
            const std::size_t   i = row + static_cast<std::size_t>(x) * 4;
            const std::uint8_t *t = o.tile.data() + i;
            std::uint8_t       *d = o.laid.data() + i;
            const int           keep = 255 - t[3];
            d[0] = static_cast<std::uint8_t>(std::min(255, t[0] + d[0] * keep / 255));
            d[1] = static_cast<std::uint8_t>(std::min(255, t[1] + d[1] * keep / 255));
            d[2] = static_cast<std::uint8_t>(std::min(255, t[2] + d[2] * keep / 255));
        }
    }
    return o.laid.data();
}

// The part of a pane the top layer's dividers leave alone: they are drawn inside the pane to their left / above, 2 pixels.
SplitRect Uncovered(const SplitRect &r, int window_w, int window_h) {
    return {0, 0, r.w - (r.x + r.w < window_w ? 2 : 0), r.h - (r.y + r.h < window_h ? 2 : 0)};
}

#if defined(_WIN32)

// Top-level windows shown (visible, not cloaked) by the session's processes: the owner's and every view's. Headless runs
// have none (their windows are SDL's offscreen ones); the intent count (each process's shown flag) is the tests' number.
int RealWindowsShown(const std::vector<DWORD> &pids) {
    struct Walk {
        const std::vector<DWORD> *pids;
        int                       count;
    } walk{&pids, 0};
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            auto *w = reinterpret_cast<Walk *>(data);
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            if (std::find(w->pids->begin(), w->pids->end(), pid) == w->pids->end() || !IsWindowVisible(window) ||
                GetWindow(window, GW_OWNER) != nullptr) {
                return TRUE;
            }
            DWORD cloaked = 0;
            DwmCall("DwmGetWindowAttribute", window, kDwmCloaked, &cloaked, sizeof cloaked);
            if (cloaked == 0) {
                w->count++;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&walk));
    return walk.count;
}

// coop-townhitch2 (Jep's split playtest 12-05: 47-55 ms freezes, five of six in the window's per-frame trace, its log write
// under 1 ms): RealWindowsShown walks EVERY top-level window on the desktop, and on a desktop of many apps' windows that walk took
// ~50 ms. The window's frame never walks: this thread counts the session's real windows every 100 ms, the frame's trace line
// reads its newest count. (The hand-over's 1 ms sampling stays where it is: once, before the window shows, its 2 s at most.)
class RealWindowsWatch {
public:
    RealWindowsWatch() : thread_([this] { Run(); }) {}
    ~RealWindowsWatch() {
        {
            std::lock_guard<std::mutex> hold(mutex_);
            stop_ = true;
        }
        wake_.notify_all();
        thread_.join();
    }
    // The session's processes, from the frame (a copy only when they changed).
    void SetPids(const std::vector<DWORD> &pids) {
        std::lock_guard<std::mutex> hold(mutex_);
        if (pids_ != pids) {
            pids_ = pids;
        }
    }
    int Newest() const { return newest_.load(std::memory_order_relaxed); }

private:
    void Run() {
        std::unique_lock<std::mutex> hold(mutex_);
        while (!stop_) {
            const std::vector<DWORD> pids = pids_;
            hold.unlock();
            newest_.store(RealWindowsShown(pids), std::memory_order_relaxed);
            hold.lock();
            wake_.wait_for(hold, std::chrono::milliseconds(100), [this] { return stop_; });
        }
    }
    std::mutex              mutex_;
    std::condition_variable wake_;
    std::vector<DWORD>      pids_;
    bool                    stop_ = false;
    std::atomic<int>        newest_{0};
    std::thread             thread_; // (last: started once the rest is made)
};

// coop-townhitch2 test hook DC_SPLIT_TEST_DESKTOP_WINDOWS=N: N more top-level windows on the desktop (hidden, made on a thread of
// the owner's that keeps their messages; a process may hold 10,000), as Jep's desktop of many apps' windows. Said once made.
void TestDesktopWindows() {
    const int n = EnvInt("DC_SPLIT_TEST_DESKTOP_WINDOWS", 0);
    if (n <= 0) {
        return;
    }
    std::thread([n] {
        int made = 0;
        for (int i = 0; i < n; i++) {
            made += CreateWindowExW(0, L"STATIC", L"desktop", 0, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr) != nullptr ? 1 : 0;
        }
        SplitLog("split-h: test: %d more windows on the desktop\n", made);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            DispatchMessageW(&msg);
        }
    }).detach();
}
#endif

} // namespace

int SplitWindowOwnerRun(SplitOwnerRendererSettings settings) {
#if defined(_WIN32)
    if (!SplitWindowOwner()) {
        return 1;
    }
    Session &s = S();
    Control &c = C();
    // What view 0 hands over: its window's place, size and fullscreen state (kHandoverSwap); else the settings' size.
    const auto wait_start = Clock::now();
    while (c.handover.load() < kHandoverWindowless && MsSince(wait_start) < 10000.0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const bool swap = c.handover.load() == kHandoverSwap;
    int        win_w = settings.width > 0 ? settings.width : 1280;
    int        win_h = settings.height > 0 ? settings.height : 720;
    int        win_x = SDL_WINDOWPOS_CENTERED;
    int        win_y = SDL_WINDOWPOS_CENTERED;
    bool       fullscreen = false;
    if (swap && c.win_w > 0 && c.win_h > 0) {
        win_x = c.win_x;
        win_y = c.win_y;
        win_w = c.win_w;
        win_h = c.win_h;
        fullscreen = c.win_fullscreen != 0;
    }
    if (settings.headless) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, settings.offscreen ? "offscreen" : "windows");
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SplitLog("split-h: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (!settings.offscreen) {
        flags |= SDL_WINDOW_VULKAN;
    }
    if (fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }
    const char      *title = c.title[0] != '\0' ? c.title : "Dark Cloud";
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, win_x);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, win_y);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, win_w);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, win_h);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>(flags));
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, settings.offscreen);
    SDL_Window *window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (window == nullptr) {
        SplitLog("split-h: SDL_CreateWindow: %s\n", SDL_GetError());
        return 1;
    }
    if (swap && c.win_maximized != 0 && !fullscreen) {
        SDL_MaximizeWindow(window); // (applied when shown)
    }
    HWND owner_hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    // coop-spliticon (the developer 11-20, round C: "the owner's window shows the exe default"): player 1's window has the game's icon, drawn at
    // run time from the game data (GameIconInstall -> WindowSetIcon); the owner loads none. It takes his window's icons (big and small)
    // as it takes his window over: copies of its own (CopyIcon), so they outlive anything his copy does with its own.
    // DC_SPLIT_MUTATE=icon_default (twin): the exe's default, as before.
    if (swap && c.win_handle != 0 && owner_hwnd != nullptr && !SplitMutated("icon_default")) {
        HWND from = reinterpret_cast<HWND>(c.win_handle);
        int  copied = 0;
        for (const WPARAM which : {static_cast<WPARAM>(ICON_BIG), static_cast<WPARAM>(ICON_SMALL)}) {
            DWORD_PTR got = 0;
            HICON     icon = nullptr;
            if (SendMessageTimeoutW(from, WM_GETICON, which, 0, SMTO_ABORTIFHUNG, 500, &got) != 0 && got != 0) {
                icon = reinterpret_cast<HICON>(got);
            }
            if (icon == nullptr) {
                icon = reinterpret_cast<HICON>(GetClassLongPtrW(from, which == ICON_BIG ? GCLP_HICON : GCLP_HICONSM));
            }
            if (HICON mine = icon != nullptr ? CopyIcon(icon) : nullptr; mine != nullptr) {
                SendMessageW(owner_hwnd, WM_SETICON, which, reinterpret_cast<LPARAM>(mine));
                copied++;
            }
        }
        SplitLog("split-h: the window's icon: %d of 2 taken from player 1's window\n", copied);
    }
    // (the tests' read back: the icons the window has now, as the taskbar asks for them)
    if (EnvInt("DC_SPLIT_TEST_ICON_LOG", 0) != 0 && owner_hwnd != nullptr) {
        const auto big = SendMessageW(owner_hwnd, WM_GETICON, ICON_BIG, 0);
        const auto small = SendMessageW(owner_hwnd, WM_GETICON, ICON_SMALL, 0);
        const auto his = c.win_handle != 0 ? SendMessageW(reinterpret_cast<HWND>(c.win_handle), WM_GETICON, ICON_BIG, 0) : 0;
        SplitLog("split-h: test: the window's icons: big %s, small %s; player 1's window's big %s\n", big != 0 ? "set" : "none",
                 small != 0 ? "set" : "none", his != 0 ? "set" : "none");
    }
    const auto cloak_start = Clock::now();
    gfx::RendererConfig renderer = settings.renderer;
    renderer.offscreen = settings.offscreen;
    renderer.render_thread = gfx::RenderThreadMode::Off; // (the owner's one thread draws and presents)
    SDL_setenv_unsafe("KZ_RENDER_THREAD", "off", 1);
    if (c.luid_valid.load() != 0) { // (a hand-over: view 0's renderer came first; the window goes on its adapter)
        _putenv_s("KZ_DEVICE_LUID", LuidHex(c.luid).c_str());
    }
    gfx::RendererInit(window, renderer);
    {
        std::uint8_t luid[8] = {};
        if (gfx::RendererDeviceLuid(luid)) {
            if (c.luid_valid.load() == 0) {
                std::memcpy(c.luid, luid, 8);
                c.luid_valid.store(1);
            }
            SplitLog("split-h: adapter LUID %s (the session's: %s)\n", LuidHex(luid).c_str(),
                         std::memcmp(luid, c.luid, 8) == 0 ? "same" : "DIFFERENT");
        }
    }

    std::vector<OwnerView> views(kSplitMaxViews);
    int                    panes_n = 0;
    SplitLayout            layout = SplitLayout::SideBySide;
    int                    pixel_w = 0;
    int                    pixel_h = 0;
    std::vector<SplitRect> panes;
    std::uint32_t          left_mask = 0; // coop-splitquit: the views whose players quit (no pane)
    std::int32_t           solo = -1;     // coop-splitgather: the view shown across the window, -1 none
    auto relayout = [&]() {
        const gfx::LogicalMapping m = gfx::GetLogicalMapping(gfx::kMainTarget);
        pixel_w = static_cast<int>(m.pixel_width);
        pixel_h = static_cast<int>(m.pixel_height);
        panes_n = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
        layout = static_cast<SplitLayout>(c.layout.load());
        // coop-splitquit: the views still there, in order, take the panes of their count; a view whose player quit has none
        std::vector<int> here;
        left_mask = 0;
        for (int v = 0; v < panes_n; v++) {
            if (V(v).left.load() != 0 && !SplitMutated("quit_pane_kept")) {
                left_mask |= 1u << v;
            } else {
                here.push_back(v);
            }
        }
        const std::vector<SplitRect> laid = SplitPanes(static_cast<int>(here.size()), pixel_w, pixel_h, layout);
        panes.assign(static_cast<std::size_t>(panes_n), SplitRect{});
        for (std::size_t i = 0; i < here.size() && i < laid.size(); i++) {
            panes[static_cast<std::size_t>(here[i])] = laid[i];
        }
        // coop-splitgather: a story gather shared by every split player: the starter's view alone, across the whole window
        solo = c.solo_view.load();
        if (solo >= 0 && solo < panes_n && panes[static_cast<std::size_t>(solo)].w > 0) {
            // coop-splitcard (Jep's 11-23 playtest: the first load showed the game before the screen split): a view hidden under the shared
            // screen still gets the size its pane will have, so its copy makes its renderer now. With none, each pane's copy waited out
            // SplitViewWindowSize's 10 s for one (the first load gives none till every pane plays): it booted 10 s late and joined after
            // player 1's load was long over. DC_SPLIT_MUTATE=hidden_pane_unsized (twin): no size, as before.
            if (!SplitMutated("hidden_pane_unsized")) {
                for (int v = 0; v < panes_n; v++) {
                    if (v != solo && panes[static_cast<std::size_t>(v)].w > 0) {
                        std::uint32_t had_w = 0, had_h = 0;
                        if (!s.ring->PaneSize(v, had_w, had_h)) {
                            s.ring->SetPane(v, static_cast<std::uint32_t>(panes[v].w), static_cast<std::uint32_t>(panes[v].h));
                            SplitLog("split-h: view %d hidden under the shared screen: its pane's size %dx%d given now\n", v, panes[v].w, panes[v].h);
                        }
                    }
                }
            }
            panes.assign(static_cast<std::size_t>(panes_n), SplitRect{});
            panes[static_cast<std::size_t>(solo)] = SplitRect{0, 0, pixel_w, pixel_h};
            SplitLog(c.lobby_view.load() == solo ? "split-h: view %d shown across the whole window (its shared lobby)\n"
                     : c.first_load.load() != 0   ? "split-h: view %d shown across the whole window (the first load, everyone's)\n"
                                                 : "split-h: view %d shown across the whole window (a story gather every split player is in)\n", solo);
        }
        c.window_w.store(static_cast<std::uint32_t>(pixel_w));
        c.window_h.store(static_cast<std::uint32_t>(pixel_h));
        for (int v = 0; v < panes_n; v++) {
            if (panes[v].w <= 0) {
                SplitLog(solo >= 0 && V(v).left.load() == 0 && c.lobby_view.load() == solo ? "split-h: view %d has no pane: another view's shared lobby is across the window\n"
                         : solo >= 0 && V(v).left.load() == 0 && c.first_load.load() != 0 ? "split-h: view %d has no pane: the first load is across the window\n"
                         : solo >= 0 && V(v).left.load() == 0 ? "split-h: view %d has no pane: another view's story gather is across the window\n"
                                                            : "split-h: view %d has no pane: its player quit\n", v);
                continue;
            }
            s.ring->SetPane(v, static_cast<std::uint32_t>(panes[v].w), static_cast<std::uint32_t>(panes[v].h));
            V(v).pane_x = panes[v].x;
            V(v).pane_y = panes[v].y;
            SplitLog("split-h: pane %d at %d,%d %dx%d of %dx%d (%s)\n", v, panes[v].x, panes[v].y, panes[v].w, panes[v].h,
                         pixel_w, pixel_h, SplitLayoutKey(layout));
        }
    };
    relayout();

    // A canonical image first (a display render needs one): the black window.
    {
        gfx::BeginRecording(gfx::RecordingKind::Game);
        const std::uint8_t black[4] = {0, 0, 0, 0xff};
        gfx::Clear(true, black, true, 1.0f);
        gfx::DisplayListRef list = gfx::EndRecording();
        if (list) {
            gfx::RenderList(*list, 1.0f, {.canonical = true});
        }
    }

    static const int fake_hz = EnvInt("DC_QA_FAKE_VSYNC_HZ", 0);
    // coop-sixperf (the v0.3 bar's measurement, Jep: over 144 fps for all six): DC_SPLIT_PACE_HZ=N paces a real window too, at N a second
    // (its present then the session's own, immediate in the measurement): a stand-in for a faster screen than the PC's own (PC-02's is 60 Hz).
    static const int pace_hz = EnvInt("DC_SPLIT_PACE_HZ", 0);
    double           period = pace_hz > 0 ? 1.0 / pace_hz : fake_hz > 0 ? 1.0 / fake_hz : 1.0 / 60.0;
    if (fake_hz <= 0 && pace_hz <= 0) {
        if (const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)); mode != nullptr &&
                                                                                                       mode->refresh_rate > 1.0f) {
            period = 1.0 / mode->refresh_rate;
        }
    }
    SplitLog("split-h: window %dx%d%s, %d pane(s), display period %.3f ms, %s\n", pixel_w, pixel_h,
                 fullscreen ? " fullscreen" : "", panes_n, period * 1000.0, swap ? "taking over view 0's window" : "view 0 has none");

    const double      display_period = period; // coop-splitsettings: the display's own; the fps cap may lengthen the frame
    std::uint32_t     settings_seen = 0;
    std::uint64_t     frames = 0;
    std::int64_t      next_due = NowNs();
    bool              shown = false;
    bool              closing = false;
    Clock::time_point closing_since;
    Clock::time_point all_gone_since;
    bool              all_gone = false;
    bool              host_exited = false; // coop-splitclose: view 0's process ended
    std::uint32_t     handover_logged = 0;
    double            mouse_x = 0.0, mouse_y = 0.0, mouse_wheel = 0.0; // coop-splitmouse: the running totals
    bool              mouse_moved = false;
    bool              cursor_hidden = false;
    // Test hook (DC_SPLIT_TEST_MOUSE=F): from owner frame F, 60 frames of the mouse moving 3,2 a frame and turning its wheel once, the
    // left button held through frames F+20..F+39 (as a window's own events, focus or not).
    static const int  test_mouse_at = EnvInt("DC_SPLIT_TEST_MOUSE", -1);
    bool              test_mouse = false;
    std::uint32_t     test_buttons = 0;
    static const int  test_crash_at = EnvInt("DC_SPLIT_TEST_OWNER_CRASH", -1); // coop-splitowner test hook: the owner dies at that frame
    // coop-sixperf: each second, the window's frames (and its worst interval), its compose (the panes' uploads and the draw list) and present
    // times, and per pane the new frames it showed and the worst gap between two (frames actually shown per pane): one "split-hp" line.
    // DC_SPLIT_FRAME_TRACE=0: the per-frame lines (split-h: f, split-hf) left out, so a measurement's numbers carry no logging of their own.
    static const bool frame_trace = EnvInt("DC_SPLIT_FRAME_TRACE", 1) != 0;
    struct PerfWindow {
        std::int64_t              start_ns = 0, last_ns = 0;
        int                       frames = 0;
        double                    worst_ms = 0.0, compose_sum = 0.0, compose_max = 0.0, present_sum = 0.0, present_max = 0.0;
        std::vector<int>          fresh;
        std::vector<std::int64_t> last_fresh_ns;
        std::vector<double>       worst_gap_ms;
        std::vector<double>       render_sum, render_max, readback_sum, readback_max, copy_sum; // (each new frame's, as its copy timed it)
        std::vector<double>       latency_sum, latency_max; // (each new frame: from its request to its arrival here, ms)
        std::vector<int>          late;                     // (and how many came more than a display period after their request)
        std::array<double, 4>     worst_parts{};            // (coop-townhitch: the worst interval's frame: compose, present, trace, after)
    } pw;
    // coop-townhitch (Jep's v0.3 split playtest 12-05: 50-210 ms freezes in town, both panes at once, landing in the compose, the present
    // or after it): each frame's parts, so the second's worst interval says where its time went. The trace: the per-frame split-hf line
    // and its windows' walk; after: from there to the next frame's start (the end checks and the pace's wait for the views' answers).
    std::array<double, 4> last_parts{};
    std::int64_t          after_trace_ns = 0;
    std::vector<std::array<std::int64_t, 64>> requested(kSplitMaxViews); // (each pane's requests' issue times, by their seq's low bits)
    std::vector<std::uint32_t>                requests(kSplitMaxViews, 0);
    TestDesktopWindows();
    RealWindowsWatch real_windows; // (coop-townhitch2: the real windows counted off the frame)
    for (;;) {
        frames++;
        const std::int64_t loop_ns = NowNs();
        if (pw.fresh.size() != static_cast<std::size_t>(panes_n)) {
            pw.fresh.assign(panes_n, 0);
            pw.last_fresh_ns.assign(panes_n, 0);
            pw.worst_gap_ms.assign(panes_n, 0.0);
        }
        if (pw.latency_sum.size() != static_cast<std::size_t>(panes_n)) {
            pw.latency_sum.assign(panes_n, 0.0), pw.latency_max.assign(panes_n, 0.0), pw.late.assign(panes_n, 0);
        }
        if (pw.render_sum.size() != static_cast<std::size_t>(panes_n)) {
            pw.render_sum.assign(panes_n, 0.0), pw.render_max.assign(panes_n, 0.0), pw.readback_sum.assign(panes_n, 0.0);
            pw.readback_max.assign(panes_n, 0.0), pw.copy_sum.assign(panes_n, 0.0);
        }
        if (pw.start_ns == 0) {
            pw.start_ns = loop_ns;
        }
        if (pw.last_ns != 0) {
            last_parts[3] = after_trace_ns != 0 ? static_cast<double>(loop_ns - after_trace_ns) / 1e6 : 0.0;
            if (const double interval = static_cast<double>(loop_ns - pw.last_ns) / 1e6; interval > pw.worst_ms) {
                pw.worst_ms = interval;
                pw.worst_parts = last_parts;
            }
        }
        pw.last_ns = loop_ns;
        pw.frames++;
        // coop-splitsettings: the session's present mode (vsync) and fps cap, as a game window would take them
        // coop-sixperf: DC_SPLIT_PRESENT=immediate|mailbox|fifo: the window's present mode whatever the session's settings say (the
        // measurement's: a frame presented as soon as composed, the 144 bar measured on a 60 Hz screen)
        static const char *const forced_present = Env("DC_SPLIT_PRESENT");
        if (forced_present != nullptr && frames == 1) {
            const std::string mode = forced_present;
            gfx::SetPresentMode(mode == "immediate" ? gfx::PresentMode::Immediate : mode == "mailbox" ? gfx::PresentMode::Mailbox : gfx::PresentMode::Fifo);
            SplitLog("split-h: the window presents %s (DC_SPLIT_PRESENT)\n", forced_present);
        }
        if (Config set; ReadSettings(settings_seen, set, *[] { static int w; return &w; }())) {
            if (forced_present != nullptr) {
                set.present_mode = std::string(forced_present) == "immediate" ? ConfigPresentMode::Immediate
                                   : std::string(forced_present) == "mailbox" ? ConfigPresentMode::Mailbox
                                                                               : ConfigPresentMode::Fifo;
            }
            gfx::SetPresentMode(set.present_mode == ConfigPresentMode::Mailbox     ? gfx::PresentMode::Mailbox
                                : set.present_mode == ConfigPresentMode::Immediate ? gfx::PresentMode::Immediate
                                                                                                : gfx::PresentMode::Fifo);
            period = set.max_fps > 0.0 ? std::max(display_period, 1.0 / set.max_fps) : display_period;
            SplitLog("split-h: the window takes the session's display settings: present %d, max fps %.0f: a frame every %.3f ms\n",
                     static_cast<int>(set.present_mode), set.max_fps, period * 1000.0);
        }
        if (test_crash_at >= 0 && frames == static_cast<std::uint64_t>(test_crash_at)) {
            SplitLog("split-h: test: the window owner dies at frame %llu (no quit)\n", static_cast<unsigned long long>(frames));
            std::fflush(stderr);
            std::_Exit(3);
        }
        if (test_mouse_at >= 0) {
            const long long k = static_cast<long long>(frames) - test_mouse_at;
            test_mouse = k >= 0 && k < 60;
            test_buttons = k >= 20 && k < 40 ? SDL_BUTTON_LMASK : 0;
            if (test_mouse) {
                SDL_Event motion{};
                motion.type = SDL_EVENT_MOUSE_MOTION;
                motion.motion.xrel = 3.0f;
                motion.motion.yrel = 2.0f;
                SDL_PushEvent(&motion);
                if (k == 10) {
                    SDL_Event wheel{};
                    wheel.type = SDL_EVENT_MOUSE_WHEEL;
                    wheel.wheel.y = 1.0f;
                    wheel.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
                    SDL_PushEvent(&wheel);
                }
            }
        }
        c.owner_beat_ns.store(NowNs());
        // events: close, resize
        SDL_Event event;
        bool      resized = false;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                if (!closing) {
                    closing = true;
                    closing_since = Clock::now();
                    c.quit.store(1);
                    SplitLog("split-h: the window was closed: the session closes\n");
                }
            } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                resized = true;
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) { // coop-splitmouse
                mouse_x += event.motion.xrel;
                mouse_y += event.motion.yrel;
                mouse_moved = true;
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                mouse_wheel += event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
                mouse_moved = true;
            }
        }
        if (resized) {
            gfx::RendererResize();
        }
        // coop-splitmouse: the mouse, while this window has the focus (as the keyboard), for view 0.
        // (the developer 11-20: held, not a priority: off unless DC_SPLIT_MOUSE=1; linked games drop the mouse anyway: netplay's DropKeyboardAndMouse)
        static const bool mouse_on = EnvInt("DC_SPLIT_MOUSE", 0) != 0;
        if (mouse_on && !SplitMutated("mouse_unforwarded") && (mouse_moved || SDL_GetKeyboardFocus() == window || test_mouse)) {
            const std::uint32_t buttons = SDL_GetKeyboardFocus() == window ? SDL_GetMouseState(nullptr, nullptr) : test_buttons;
            if (mouse_moved || buttons != c.mouse_buttons) {
                c.mouse_lock.fetch_add(1);
                c.mouse_x = mouse_x;
                c.mouse_y = mouse_y;
                c.mouse_wheel = mouse_wheel;
                c.mouse_buttons = buttons;
                c.mouse_lock.fetch_add(1);
                c.mouse_seq.fetch_add(1);
            }
            mouse_moved = false;
        }
        // the system cursor hidden over the window while the game's pointer owns it (view 0 says)
        if (const bool hide = c.cursor_hidden.load() != 0; hide != cursor_hidden) {
            cursor_hidden = hide;
            hide ? SDL_HideCursor() : SDL_ShowCursor();
        }
        c.owner_focus.store(SDL_GetKeyboardFocus() == window ? 1u : 0u); // (coop-v03pt2-g13: the lobby's new seats, SplitWindowFocused)
        // The keyboard (view 0's copy has no focus): the keys held while this window has it.
        {
            std::uint32_t bits[16] = {};
            if (SDL_GetKeyboardFocus() == window) {
                int         count = 0;
                const bool *keys = SDL_GetKeyboardState(&count);
                for (int k = 0; keys != nullptr && k < std::min(count, 512); k++) {
                    if (keys[k]) {
                        bits[k / 32] |= 1u << (k % 32);
                    }
                }
            }
            const std::uint32_t mod = static_cast<std::uint32_t>(SDL_GetModState());
            if (std::memcmp(bits, c.key_bits, sizeof bits) != 0 || mod != c.key_mod) {
                c.key_lock.fetch_add(1);
                std::memcpy(c.key_bits, bits, sizeof bits);
                c.key_mod = mod;
                c.key_lock.fetch_add(1);
                c.key_seq.fetch_add(1);
            }
        }
        // The game's display settings (view 0's Options): fullscreen or a window of their size.
        if (COOP_LOCAL_FN(own) static std::uint32_t want_seen = 0; c.want_seq.load() != want_seen) {
            want_seen = c.want_seq.load();
            const bool fs = c.want_fullscreen != 0;
            if (!settings.headless) {
                SDL_SetWindowFullscreen(window, fs);
                if (!fs && c.want_w > 0 && c.want_h > 0) {
                    SDL_SetWindowSize(window, static_cast<int>(c.want_w), static_cast<int>(c.want_h));
                }
            }
            SplitLog("split-h: the display settings ask for %s %ux%u\n", fs ? "fullscreen" : "a window", c.want_w, c.want_h);
        }
        {
            int w = 0;
            int h = 0;
            SDL_GetWindowSize(window, &w, &h);
            const std::uint32_t fs = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0 ? 1u : 0u;
            if (fs != c.mode_fullscreen.load() || static_cast<std::uint32_t>(w) != c.mode_w.load() ||
                static_cast<std::uint32_t>(h) != c.mode_h.load()) {
                c.mode_fullscreen.store(fs);
                c.mode_w.store(static_cast<std::uint32_t>(w));
                c.mode_h.store(static_cast<std::uint32_t>(h));
                c.mode_seq.fetch_add(1);
            }
        }
        {
            const gfx::LogicalMapping m = gfx::GetLogicalMapping(gfx::kMainTarget);
            if (static_cast<int>(m.pixel_width) != pixel_w || static_cast<int>(m.pixel_height) != pixel_h ||
                static_cast<int>(c.views.load()) != panes_n || static_cast<SplitLayout>(c.layout.load()) != layout ||
                [&] { std::uint32_t m = 0; for (int v = 0; v < panes_n; v++) { m |= V(v).left.load() != 0 && !SplitMutated("quit_pane_kept") ? 1u << v : 0u; } return m; }() != left_mask ||
                c.solo_view.load() != solo) {
                relayout();
                SplitLog("split-h: f %llu laid out: %s\n", static_cast<unsigned long long>(frames), solo >= 0 ? "one view across the window" : "the panes");
            }
        }
        // coop-undercards: the shared first load's panes, laid out under view 0's card's black, are black till every pane plays (FirstLoadPump)
        const bool first_black = c.first_load.load() != 0 && solo < 0 && !SplitMutated("panes_after_card");
        // (2 black, 1 the load still across the window; coop-hostdead: 1 to 0 too: every pane played, or was refused, before his card was over)
        const int  first_now = first_black ? 2 : c.first_load.load() != 0 ? 1 : 0;
        COOP_LOCAL_FN(log) static int first_was = 0;
        const int  first_before = std::exchange(first_was, first_now);
        if ((first_now == 2) != (first_before == 2) || (first_before == 1 && first_now == 0)) {
            SplitLog("split-h: f %llu %s\n", static_cast<unsigned long long>(frames),
                     first_black ? "the panes black under the first load: a pane's game not yet playing" : "the panes' games shown: every pane plays");
        }
        // The hand-over: shown once ready (view 0 windowless), or right after view 0 hid its window (D3).
        if (!shown) {
            std::uint32_t h = c.handover.load();
            if (h == kHandoverWindowless || h == kHandoverSwap) {
                // The window shown now but cloaked (DWM draws nothing of it, no Alt-Tab entry): SDL_ShowWindow takes ~15 ms, too
                // long for the swap; at the swap only the cloak comes off (microseconds), right after view 0's window is hidden.
                if (!settings.headless) {
                    BOOL on = TRUE;
                    DwmCall("DwmSetWindowAttribute", owner_hwnd, kDwmCloak, &on, sizeof on);
                    SDL_ShowWindow(window);
                    SplitLog("split-h: window shown cloaked, %.3f ms\n", MsSince(cloak_start));
                }
                c.handover_ns[kHandoverReady].store(NowNs());
                c.handover.store(h == kHandoverWindowless ? kHandoverHidden : kHandoverReady);
                h = c.handover.load();
            }
            if (h == kHandoverReady) {
                // view 0 hides its window right after a composition; poll tightly so the gap stays inside one display frame.
                // The one-window rule sampled all the while: this window (not shown yet) and view 0's.
                if (SplitMutated("two_windows") && !settings.headless) {
                    BOOL off = FALSE;
                    DwmCall("DwmSetWindowAttribute", owner_hwnd, kDwmCloak, &off, sizeof off);
                }
                const bool early = SplitMutated("two_windows");
                c.owner_shown.store(early ? 1u : 0u);
                const std::vector<DWORD> session = {GetCurrentProcessId(), V(0).provider_pid.load()};
                int        most = 0;
                int        most_real = 0;
                long       samples = 0;
                auto       last_real = Clock::now() - std::chrono::seconds(1);
                const auto ready_since = Clock::now();
                for (;;) {
                    const bool done = c.handover.load() != kHandoverReady;
                    most = std::max<int>(most, static_cast<int>(c.owner_shown.load() + V(0).shown.load()));
                    samples++;
                    if (MsSince(last_real) >= 1.0) {
                        last_real = Clock::now();
                        most_real = std::max(most_real, RealWindowsShown(session));
                    }
                    if (done || MsSince(ready_since) >= 2000.0) {
                        break;
                    }
                    std::this_thread::yield();
                }
                SplitLog("split-h: hand-over: windows shown at most %d (%ld samples), real at most %d, %.3f ms waiting\n", most,
                             samples, most_real, MsSince(ready_since));
                h = c.handover.load();
            }
            if (h == kHandoverHidden) {
                if (!settings.headless) {
                    BOOL off = FALSE;
                    DwmCall("DwmSetWindowAttribute", owner_hwnd, kDwmCloak, &off, sizeof off);
                    SetForegroundWindow(owner_hwnd);
                }
                shown = true;
                c.owner_shown.store(1);
                c.handover_ns[kHandoverDone].store(NowNs());
                c.handover.store(kHandoverDone);
                const std::int64_t hidden_ns = c.handover_ns[kHandoverHidden].load();
                SplitLog("split-h: window shown, %.3f ms after view 0's was hidden\n",
                             hidden_ns != 0 ? static_cast<double>(NowNs() - hidden_ns) / 1e6 : 0.0);
                {
                    int x = 0, y = 0, w = 0, h2 = 0;
                    SDL_GetWindowPosition(window, &x, &y);
                    SDL_GetWindowSize(window, &w, &h2);
                    const SDL_WindowFlags f = SDL_GetWindowFlags(window);
                    SplitLog("split-h: the window now: %d,%d %dx%d%s%s%s (view 0's was %d,%d %dx%d%s%s)\n", x, y, w, h2,
                                 (f & SDL_WINDOW_FULLSCREEN) != 0 ? " fullscreen" : "", (f & SDL_WINDOW_MAXIMIZED) != 0 ? " maximised" : "",
                                 (f & SDL_WINDOW_HIDDEN) != 0 ? " HIDDEN" : "", c.win_x, c.win_y, c.win_w, c.win_h,
                                 c.win_fullscreen ? " fullscreen" : "", c.win_maximized ? " maximised" : "");
                    // (coop-splitname: whether the system shows it on the desktop: never under --headless)
                    SplitLog("split-h: the window on the desktop: %s%s\n", IsWindowVisible(owner_hwnd) ? "visible" : "not visible",
                             settings.headless ? " (headless)" : "");
                }
            }
        }
        // A view's copy gone: its process handle, held from the pid it put in the header (exit code checked too: a killed
        // Vulkan process's handle is signalled late, the spike's (e)).
        std::vector<DWORD> pids = {GetCurrentProcessId()};
        int                alive = 0;
        for (int v = 0; v < panes_n; v++) {
            OwnerView          &o = views[v];
            const std::uint32_t pid = V(v).provider_pid.load();
            if (pid != 0 && pid != o.pid) {
                if (o.process != nullptr) {
                    CloseHandle(o.process);
                }
                o.pid = pid;
                o.process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                o.gone = false;
                o.gone_said = false;
            }
            DWORD code = STILL_ACTIVE;
            if (o.process != nullptr && !o.gone &&
                (WaitForSingleObject(o.process, 0) == WAIT_OBJECT_0 ||
                 (!SplitMutated("handle_only") && GetExitCodeProcess(o.process, &code) && code != STILL_ACTIVE))) {
                o.gone = true;
                o.gone_by_link = false;
                o.gone_seen = Clock::now();
                FILETIME created, exited, kernel, user, now_ft;
                GetSystemTimePreciseAsFileTime(&now_ft);
                double since_exit_ms = -1.0;
                if (GetProcessTimes(o.process, &created, &exited, &kernel, &user)) {
                    const auto as64 = [](FILETIME f) { return (static_cast<std::uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
                    // (its exit code is set before its exit time is: seen in that moment, the copy is still ending, seen at its exit (0 ms);
                    // the 11-21 run under load read the time as 0 and said 13439734331056 ms)
                    since_exit_ms = as64(exited) == 0 ? 0.0 : static_cast<double>(as64(now_ft) - as64(exited)) / 10000.0;
                }
                SplitLog("split-h: view %d's copy (pid %u, player %u) gone, seen %.2f ms after it exited\n", v, pid,
                             V(v).player.load(), since_exit_ms);
                // coop-splitclose (the developer's playtest of 07a03cdd: player 1 closed his game and the window showed PLAYER 1 DISCONNECTED on
                // black for about 5 s): view 0 is player 1's game, the session's own; its process gone (closed, or ended) closes the
                // window at once, as his own window would close with it; his seats' copies end with him (netplay_local's job).
                // DC_SPLIT_MUTATE=host_exit_waits (twin): his pane's drop like any other, the 3 s wait after every view, as before.
                // coop-v03pt2-g13d (Jep 11-30: "whatever player starts the multiwindow needs no such consideration"): only player 1's game is the
                // session's; another window's first player is one of its panes (its quit's pane left, the window laid out for the rest; the
                // window closes with its last player). DC_SPLIT_MUTATE=first_player_closes_window (twin): its view 0 closes it, as before.
                if (v == 0 && !SplitMutated("host_exit_waits") && (V(0).player.load() <= 1 || SplitMutated("first_player_closes_window"))) {
                    host_exited = true;
                }
            }
            // coop-splitclose (flaky under load, 11-20: his Leave reached player 2's copy before his own exit word): view 0's player said
            // Leave (his game closed): the window closes with it now, never his pane dropped. DC_SPLIT_MUTATE=left_as_drop (twin): a
            // Leave taken as a drop, as before.
            if (const std::uint32_t player = V(v).player.load(); v == 0 && !host_exited && !SplitMutated("host_exit_waits") &&
                                                                 (player <= 1 || SplitMutated("first_player_closes_window")) &&
                                                                 !SplitMutated("left_as_drop") && player < 32 && (c.left_bits.load() & (1u << player)) != 0) {
                host_exited = true;
                SplitLog("split-h: view 0's player %u said Leave (his game closed): the window closes with it\n", player);
            }
            // coop-panedropback (the steps audit's S15, its last half: a pane whose copy stays alive, dropped by the link, back by the star
            // join in the same copy): the link's word that a pane's player is gone was kept for that copy's process, so a player taken back
            // into the game (same copy, same number, in sync) stayed PLAYER n DISCONNECTED on black for good. The word is the link's to
            // take back: a pane it dropped whose copy is still there shows its game again once no copy says its player gone (any pane).
            // DC_SPLIT_MUTATE=link_gone_for_pid (twin): gone for the process's life, as before.
            // And a copy that lost its own host said him gone as the host says a joiner gone: player 3's network down, its copy alive,
            // put PLAYER 1 DISCONNECTED over player 1's pane while his game played on (the copy cut off was the speaker). Such a word
            // (unheard_bits: no Leave of theirs, no command of the host's) is taken only while that player's game stands in this window
            // too (a hung copy's, 2 s with no new tick). DC_SPLIT_MUTATE=host_unheard_drops (twin, at SplitPlayerGone): a drop, as before.
            if (const std::int64_t newest = V(v).newest_tick.load(); newest != o.stall_tick) {
                o.stall_tick = newest;
                o.stall_since = Clock::now();
            }
            const std::uint32_t link_player = V(v).player.load();
            const bool          link_gone = link_player < 32 && ((c.dropped_bits.load() & (1u << link_player)) != 0 ||
                                                                 ((c.unheard_bits.load() & (1u << link_player)) != 0 && MsSince(o.stall_since) > 2000.0));
            if (!o.gone && !(v == 0 && host_exited) && o.pid != 0 && link_gone) {
                o.gone = true;
                o.gone_by_link = true;
                o.gone_seen = Clock::now();
                SplitLog("split-h: view %d's player %u dropped by the link's drop detection (its copy pid %u still there)\n", v,
                             link_player, o.pid);
            } else if (o.gone && o.gone_by_link && !link_gone && !SplitMutated("link_gone_for_pid")) {
                o.gone = o.gone_said = o.gone_by_link = false;
                SplitLog("split-h: view %d's player %u is back by the link (its copy pid %u still there): its pane shows its game again\n", v,
                             link_player, o.pid);
            }
            // (DC_SPLIT_MUTATE=tick_timeout, the hang test's twin: a view whose game stood 2 s called gone by a timeout of ours)
            if (SplitMutated("tick_timeout") && !o.gone && o.pid != 0 && MsSince(o.stall_since) > 2000.0) {
                o.gone = true;
                o.gone_seen = Clock::now();
                SplitLog("split-h: view %d's game stood 2 s: gone (tick_timeout)\n", v);
            }
            if (o.pid != 0 && !o.gone) {
                alive++;
                if (std::find(pids.begin(), pids.end(), static_cast<DWORD>(o.pid)) == pids.end()) {
                    pids.push_back(o.pid);
                }
            }
        }
        // Each view's newest frame into its texture (once per new frame), and what it shows measured.
        std::int64_t clock_tick = -1;
        std::int64_t clock_start = 0;
        std::int64_t clock_length = 0;
        for (int attempt = 0; attempt < 8; attempt++) {
            const std::uint32_t lock = c.clock_lock.load();
            if ((lock & 1u) != 0) {
                continue;
            }
            clock_tick = c.clock_tick;
            clock_start = c.clock_start_ns;
            clock_length = c.clock_length_ns;
            if (c.clock_lock.load() == lock) {
                break;
            }
        }
        const std::int64_t now_ns = NowNs();
        // the moment this display frame shows: a real window's FIFO present at the next vblank, a period on; the fake vblank's at once
        const std::int64_t display_ns = now_ns + (settings.headless || settings.offscreen || pace_hz > 0 ? 0 : static_cast<std::int64_t>(period * 1e9));
        const double       position =
            clock_tick >= 0 && clock_length > 0
                ? static_cast<double>(clock_tick) - 1.0 +
                      std::clamp(static_cast<double>(now_ns - clock_start) / static_cast<double>(clock_length), 0.0, 1.0)
                : 0.0;
        // coop-v03pt2-g5 (Jep's v0.3 playtest 2, #2: "P1 FPS in town with splitscreen open can dip below 90", ~140 on a floor): each
        // pane's request for its next frame goes out at this frame's start, before the panes' reads and uploads. Asked after them
        // (~1.2 ms in at 2560x1440), a view's answer (~5-6 ms in town: its draw, ~2.5-3 ms of GPU, its take and publish) came after
        // the answered-wait's 0.95 of a period, so two answers fell in one window frame and the older was never shown: town (more to
        // draw) 115 new frames a second in P1's pane, a floor 137 (PC-02, 144 Hz FIFO pairs, 2560x1440); asked first, 141 and 144.
        // DC_SPLIT_MUTATE=request_after_reads (twin): asked after the reads, as before.
        // coop-v03pt2-g14 (Jep, main's pacing rows red after g5: test_split's two/four panes "a frame shown again" 182 and 53/55 of
        // ~1200, the 60 Hz fake vblank): asked first only where the owner then waits for the answers (the answered-wait below: a real
        // window's present, the FIFO pairs). Paced by the clock instead (headless, offscreen, DC_SPLIT_PACE_HZ) nothing waits, and an
        // answer asked at the start came back (~5.5 ms) in the middle of the same frame's reads (pane 1 read ~6 ms in, after pane 0's
        // upload): taken in some frames and not in others, so a pane showed one frame twice and then two answers fell in one frame.
        // There the request goes out after the reads, as before g5: its answer has the whole period. DC_SPLIT_MUTATE=request_early_paced
        // (twin): asked first there too, as g5 had it.
        const bool paced = (settings.headless || settings.offscreen || pace_hz > 0) &&
                           !(EnvInt("DC_SPLIT_TEST_FIFO_PAIRS", 0) == 1 && (settings.headless || settings.offscreen)); // (the pace below)
        const bool request_early = !SplitMutated("request_after_reads") && (!paced || SplitMutated("request_early_paced"));
        const auto ask = [&] {
            const std::int64_t next_ns = SplitMutated("request_shown_moment") ? display_ns + static_cast<std::int64_t>(period * 1e9) : NowNs();
            for (int v = 0; v < panes_n; v++) {
                if (views[v].gone || panes[v].w <= 0) {
                    continue; // (a gone view is asked for nothing: a hung copy's render thread rests; a quit one has no pane)
                }
                views[v].wanted = static_cast<double>(next_ns - display_ns) * 60.0 / 1e9; // (logged: ticks ahead of this frame)
                s.ring->Request(v, next_ns);
                requested[v][++requests[v] & 63] = NowNs(); // (coop-sixperf: the request's seq is the owner's own count)
            }
        };
        if (request_early) {
            ask();
        }
        for (int v = 0; v < panes_n; v++) {
            OwnerView          &o = views[v];
            const SplitRect    &r = panes[v];
            if (r.w <= 0) {
                continue; // (coop-splitquit: its player quit)
            }
            // the size the header agreed for this pane: the pane's own, or smaller when the ring's slots could not hold it (its
            // frames then shown scaled to the pane). DC_SPLIT_MUTATE=strict_pane_size (the twin): the pane's own whatever the
            // header says, as before (the developer's black panes: no frame of that size ever came).
            std::uint32_t agreed_w = static_cast<std::uint32_t>(r.w);
            std::uint32_t agreed_h = static_cast<std::uint32_t>(r.h);
            if (std::uint32_t hw = 0, hh = 0; !SplitMutated("strict_pane_size") && s.ring->PaneSize(v, hw, hh)) {
                agreed_w = hw;
                agreed_h = hh;
            }
            if (o.texture == gfx::kNullTexture || o.tex_w != agreed_w || o.tex_h != agreed_h) {
                if (o.texture != gfx::kNullTexture) {
                    gfx::DestroyTexture(o.texture);
                }
                if (agreed_w != static_cast<std::uint32_t>(r.w) || agreed_h != static_cast<std::uint32_t>(r.h)) {
                    SplitLog("split-h: pane %d is %dx%d but the ring's slots hold %ux%u: its frames are shown scaled to it\n", v, r.w, r.h,
                             agreed_w, agreed_h);
                }
                gfx::TextureDesc desc;
                desc.width = agreed_w;
                desc.height = agreed_h;
                o.texture = gfx::CreateTexture(desc);
                o.tex_w = desc.width;
                o.tex_h = desc.height;
                o.composed_seq = 0;
                o.composed = SplitFrameTag{};
                std::vector<std::uint8_t> black(static_cast<std::size_t>(desc.width) * desc.height * 4, 0);
                gfx::UpdateTextureNow(o.texture, 0, 0, 0, desc.width, desc.height, black.data());
            }
            SplitFrameTag       tag;
            const std::uint8_t *pixels = nullptr;
            bool                fresh = false;
            double              upload_ms = 0.0;
            // the top layer's piece over this pane, when view 0 made a new one
            bool tile_new = false;
            if (SpanTile &t = s.ring->H().tiles[v]; t.seq != o.tile_seq) {
                const std::uint32_t lock = t.lock.load();
                if ((lock & 1u) == 0) {
                    const bool on = t.on != 0 && t.width == o.tex_w && t.height == o.tex_h;
                    if (on) {
                        // coop-fpsdip: only the box's rows (the piece is drawn only there; the rows outside it are not written)
                        const std::size_t row = static_cast<std::size_t>(t.width) * 4;
                        const int         y0 = std::clamp<int>(t.y0, 0, static_cast<int>(t.height));
                        const int         y1 = std::clamp<int>(t.y1, y0, static_cast<int>(t.height));
                        o.tile.resize(row * t.height);
                        std::memcpy(o.tile.data() + row * y0, s.ring->TilePixels(v) + row * y0, row * static_cast<std::size_t>(y1 - y0));
                        o.tile_box[0] = t.x0, o.tile_box[1] = y0, o.tile_box[2] = t.x1, o.tile_box[3] = y1;
                    }
                    if (t.lock.load() == lock) {
                        if (on != o.tile_on || on) {
                            SplitLog("split-hs: f %llu v %d top layer %s box %d,%d-%d,%d tick %lld\n",
                                         static_cast<unsigned long long>(frames), v, on ? "over" : "gone", o.tile_box[0], o.tile_box[1],
                                         o.tile_box[2], o.tile_box[3], static_cast<long long>(t.tick));
                        }
                        o.tile_seq = t.seq;
                        o.tile_on = on;
                        tile_new = true;
                    }
                }
            }
            if (!(SplitMutated("stale") && frames % 2 == 0) && s.ring->BeginRead(v, o.composed_seq, tag, pixels)) {
                const auto start = Clock::now();
                V(v).taken.store(tag.seq); // (read, shown or not: its view publishes the frame it holds next, coop-pt3-split4fps)
                if ((tag.width != o.tex_w || tag.height != o.tex_h) && !o.size_said) {
                    o.size_said = true;
                    SplitLog("split-h: view %d's frame is %ux%u, its pane's texture %ux%u: left out until they agree\n", v, tag.width, tag.height,
                             o.tex_w, o.tex_h);
                }
                if (tag.width == o.tex_w && tag.height == o.tex_h) {
                    if (o.tile_on) { // the view's frame kept, the layer's piece laid over it (premultiplied: piece + frame x (1 - a))
                        o.frame.assign(pixels, pixels + static_cast<std::size_t>(tag.width) * tag.height * 4);
                        pixels = ComposeTile(o, tag.width);
                    }
                    gfx::UpdateTextureNow(o.texture, 0, 0, 0, tag.width, tag.height, pixels);
                    fresh = true;
                    o.composed_seq = tag.seq;
                    o.composed = tag;
                    if (pw.last_fresh_ns[v] != 0) { // (coop-sixperf: a new frame shown in this pane)
                        pw.worst_gap_ms[v] = std::max(pw.worst_gap_ms[v], static_cast<double>(now_ns - pw.last_fresh_ns[v]) / 1e6);
                    }
                    pw.last_fresh_ns[v] = now_ns;
                    pw.fresh[v]++;
                    pw.render_sum[v] += tag.render_ms, pw.render_max[v] = std::max<double>(pw.render_max[v], tag.render_ms);
                    pw.readback_sum[v] += tag.readback_ms, pw.readback_max[v] = std::max<double>(pw.readback_max[v], tag.readback_ms);
                    pw.copy_sum[v] += tag.copy_ms;
                    if (requests[v] - tag.request < 64 && requested[v][tag.request & 63] != 0) {
                        const double latency = static_cast<double>(now_ns - requested[v][tag.request & 63]) / 1e6;
                        pw.latency_sum[v] += latency, pw.latency_max[v] = std::max(pw.latency_max[v], latency);
                        pw.late[v] += latency > period * 1000.0 ? 1 : 0;
                    }
                    if (Verify()) {
                        // (a frame smaller than its pane, shown scaled: the ring's slots hold less than the pane, as the gather's whole-window
                        // view: its pixels are not the pane's, nothing to compare, and the pane's size would read past the frame's end)
                        const SplitRect sub = Uncovered(r, pixel_w, pixel_h);
                        const bool      whole = static_cast<int>(tag.width) >= sub.w && static_cast<int>(tag.height) >= sub.h;
                        o.src_hash = HashRgb(pixels, tag.width, 0, 0, tag.width, tag.height);
                        o.src_sub = whole ? HashRgb(pixels, tag.width, 0, 0, static_cast<std::uint32_t>(sub.w), static_cast<std::uint32_t>(sub.h)) : 0;
                    }
                }
                s.ring->EndRead(v);
                upload_ms = MsSince(start);
            }
            if (tile_new && !fresh && !o.frame.empty() && o.tex_w * o.tex_h * 4 == o.frame.size()) { // a new piece over the same frame
                const std::uint8_t *over = o.tile_on ? ComposeTile(o, o.tex_w) : o.frame.data();
                gfx::UpdateTextureNow(o.texture, 0, 0, 0, o.tex_w, o.tex_h, over);
            }
            // its age: how far the moment it shows is behind the moment this display frame shows, in its ticks
            const double tick_ns = o.composed.length_ns > 0 ? static_cast<double>(o.composed.length_ns) : 1e9 / 60.0;
            const std::int64_t could = o.composed.newest_ns != 0 ? std::min(display_ns, o.composed.newest_ns) : display_ns;
            const double age = o.composed.shown_ns != 0 ? static_cast<double>(could - o.composed.shown_ns) / tick_ns : 0.0;
            const double shown_pos = 0.0;
            const double since_ms = o.composed.published_ns != 0 ? static_cast<double>(now_ns - o.composed.published_ns) / 1e6 : -1.0;
            const std::int64_t newest = V(v).newest_tick.load();
            if (o.composed_seq != 0 && frame_trace) {
                SplitLog(
                             "split-h: f %llu v %d seq %u req %u vt %lld va %.4f want %.4f age %.4f new %d up %.3f off %.4f lag %lld "
                             "vnew %lld pub %.3f\n",
                             static_cast<unsigned long long>(frames), v, o.composed.seq, o.composed.request,
                             static_cast<long long>(o.composed.tick), o.composed.alpha, o.wanted, age, fresh ? 1 : 0, upload_ms,
                             age + shown_pos, static_cast<long long>(o.lag), static_cast<long long>(newest), since_ms);
            }
            if (newest >= 0 && clock_tick >= 0) {
                o.lag_window = std::max(o.lag_window, clock_tick - newest);
            }
        }
        // the lockstep phase: the most the clock ran ahead of each view over the last 60 frames, never below 0
        if (frames % 60 == 0) {
            for (int v = 0; v < panes_n; v++) {
                views[v].lag = std::max<std::int64_t>(0, views[v].lag_window);
                views[v].lag_window = 0;
            }
        }
        // The request for the next display frame, by time whatever each view's ticks are (apart, the link's tick stands still).
        // coop-splitsmooth (Jep's v0.3 playtest 11-30: "make sure smooth motion is also working"): the moment asked for is now, as
        // a window of the view's own draws its frame (presentation.cpp's alpha at the render): the newest moment its game has (its
        // newest tick began on time and ends about now), so the frame lies between its last two ticks. It asked for the moment the
        // frame shows (one display period after this one's), always past the newest tick's end: alpha clamped to 1, the tick's own
        // frame (his log: 85% of the pane frames at alpha 1 at 144 Hz; at 60 Hz every one), the motion in whole ticks.
        // DC_SPLIT_MUTATE=request_shown_moment (twin): the moment it shows, as before.
        if (!request_early) {
            ask();
        }
        // The window as composed: each view's pane, a black one with PLAYER n DISCONNECTED for a gone one, then the top
        // layer once (the dividers, drawn inside the pane to the left / above so a view's pane stays its frame exactly).
        const gfx::LogicalMapping m = gfx::GetUiMapping(gfx::kMainTarget);
        auto vertex = [&](int px, int py, float u, float v) {
            return gfx::Vertex2D{(static_cast<float>(px) - m.offset_x) / m.scale_x, (static_cast<float>(py) - m.offset_y) / m.scale_y,
                                 0.0f, u, v, {0x80, 0x80, 0x80, 0x80}};
        };
        auto fill = [&](int x, int y, int w, int h, std::uint8_t grey) {
            std::vector<gfx::Vertex2D> q = {vertex(x, y, 0, 0), vertex(x + w, y, 0, 0), vertex(x + w, y + h, 0, 0), vertex(x, y + h, 0, 0)};
            for (gfx::Vertex2D &vx : q) {
                vx.color[0] = vx.color[1] = vx.color[2] = grey;
            }
            gfx::Draw2D(gfx::Primitive::Quads, q, {}, gfx::DrawState{});
        };
        gfx::BeginRecording(gfx::RecordingKind::Overlay);
        fill(0, 0, pixel_w, pixel_h, 0);
        for (int v = 0; v < panes_n; v++) {
            const SplitRect &r = panes[v];
            OwnerView       &o = views[v];
            // coop-splitquit (the developer's playtest of 07a03cdd: "a fragment of PLAYER 2 DISCONNECTED in the top-left corner" after her quit): a
            // view with no pane (its player quit, or another view's gather across the window) shows nothing at all; a quit is not a drop.
            // DC_SPLIT_MUTATE=quit_text_drawn (twin): its message drawn on its empty pane, as before.
            if (r.w <= 0 && !SplitMutated("quit_text_drawn")) {
                continue;
            }
            // coop-splitclose: player 1's game ended (closed): the window closes with it this frame, his pane black till then, never his
            // DISCONNECTED (a close is not a drop)
            if ((o.gone && v == 0 && host_exited) || first_black) {
                fill(r.x, r.y, r.w, r.h, 0);
                continue;
            }
            if (o.gone) {
                fill(r.x, r.y, r.w, r.h, 0);
                const std::string text = "PLAYER " + std::to_string(V(v).player.load()) + " DISCONNECTED";
                const int         pixel = std::max(2, OverlayPixelSize(m) * 2);
                const int         text_w = static_cast<int>(text.size()) * kOverlayAdvance * pixel;
                OverlayDrawText(text, m, pixel, r.x + (r.w - text_w) / 2, r.y + r.h / 2 - kOverlayGlyphHeight * pixel / 2);
                if (!o.gone_said) {
                    o.gone_said = true;
                    SplitLog("split-h: view %d's pane shows PLAYER %u DISCONNECTED, %.2f ms after it was seen gone\n", v,
                                 V(v).player.load(), MsSince(o.gone_seen));
                }
                continue;
            }
            const float w = static_cast<float>(o.tex_w); // (texels: the frame's whole, over the whole pane)
            const float h = static_cast<float>(o.tex_h);
            std::vector<gfx::Vertex2D> q = {vertex(r.x, r.y, 0, 0), vertex(r.x + r.w, r.y, w, 0), vertex(r.x + r.w, r.y + r.h, w, h),
                                            vertex(r.x, r.y + r.h, 0, h)};
            gfx::TextureBinding binding;
            binding.texture = o.texture;
            binding.filter = o.tex_w == static_cast<std::uint32_t>(r.w) && o.tex_h == static_cast<std::uint32_t>(r.h) ? gfx::Filter::Nearest
                                                                                                                   : gfx::Filter::Linear;
            gfx::Draw2D(gfx::Primitive::Quads, q, binding, gfx::DrawState{});
        }
        for (int v = 1; v < panes_n; v++) {
            const SplitRect &r = panes[v];
            if (r.w <= 0) {
                continue;
            }
            if (r.x > 0) {
                fill(SplitMutated("divider_over") ? r.x : r.x - 2, r.y, 2, r.h, 0x10);
            }
            if (r.y > 0) {
                fill(r.x, r.y - 2, r.w, 2, 0x10);
            }
        }
        gfx::DisplayListRef list = gfx::EndRecording();
        const std::int64_t  present_ns = NowNs();
        const bool          presented = list && gfx::RenderList(*list, 1.0f, {.present = true, .host = true});
        {
            const double compose_ms = static_cast<double>(present_ns - loop_ns) / 1e6;
            const double present_ms = static_cast<double>(NowNs() - present_ns) / 1e6;
            last_parts[0] = compose_ms, last_parts[1] = present_ms;
            pw.compose_sum += compose_ms;
            pw.compose_max = std::max(pw.compose_max, compose_ms);
            pw.present_sum += present_ms;
            pw.present_max = std::max(pw.present_max, present_ms);
            if (const double seconds = static_cast<double>(NowNs() - pw.start_ns) / 1e9; seconds >= 1.0) {
                std::string panes_said;
                for (int v = 0; v < panes_n; v++) {
                    char       one[384];
                    const int  n = std::max(1, pw.fresh[v]);
                    std::snprintf(one, sizeof one,
                                  " | pane %d player %u: %.1f new/s, worst gap %.1f ms; its copy's render %.2f ms (worst %.2f), readback %.2f ms (worst %.2f), copy %.2f ms; "
                                  "request to arrival %.2f ms (worst %.2f), %d later than a frame",
                                  v, V(v).player.load(), pw.fresh[v] / seconds, pw.worst_gap_ms[v], pw.render_sum[v] / n, pw.render_max[v],
                                  pw.readback_sum[v] / n, pw.readback_max[v], pw.copy_sum[v] / n, pw.latency_sum[v] / n, pw.latency_max[v], pw.late[v]);
                    pw.latency_sum[v] = pw.latency_max[v] = 0.0, pw.late[v] = 0;
                    V(v).shown_fps_milli.store(static_cast<std::uint32_t>(pw.fresh[v] / seconds * 1000.0)); // (coop-splitfps: its FPS counter's)
                    panes_said += one;
                    pw.fresh[v] = 0;
                    pw.worst_gap_ms[v] = 0.0;
                }
                char said[3200];
                const long long unix_ms = static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                                     std::chrono::system_clock::now().time_since_epoch())
                                                                     .count());
                std::snprintf(said, sizeof said, "split-hp: at %lld, %.2f s: %.1f frames/s, worst interval %.1f ms; compose %.2f ms (worst %.2f), present %.2f ms (worst %.2f)%s"
                                                 " | the worst interval: compose %.1f, present %.1f, trace %.1f, after %.1f ms; slowest log write %.1f ms\n",
                              unix_ms, seconds, pw.frames / seconds, pw.worst_ms, pw.compose_sum / pw.frames, pw.compose_max, pw.present_sum / pw.frames,
                              pw.present_max, panes_said.c_str(), pw.worst_parts[0], pw.worst_parts[1], pw.worst_parts[2], pw.worst_parts[3],
                              static_cast<double>(g_log_write_worst_us.exchange(0)) / 1e3);
                SplitLog("%s", said);
                // (and into the perf log's folder, DC_PERF_LOG, beside the copies' own: the measurement's table reads it there)
                COOP_LOCAL_FN(log) static std::FILE *file = [] {
                    const char *dir = std::getenv("DC_PERF_LOG");
                    if (dir == nullptr || *dir == '\0') {
                        return static_cast<std::FILE *>(nullptr);
                    }
                    const std::string path = std::string(dir) + "/split-" + std::to_string(GetCurrentProcessId()) + ".txt";
                    return std::fopen(path.c_str(), "w");
                }();
                if (file != nullptr) {
                    std::fputs(said, file);
                    std::fflush(file);
                }
                const std::vector<int>          fresh = std::move(pw.fresh);
                const std::vector<std::int64_t> last_fresh = std::move(pw.last_fresh_ns);
                pw = PerfWindow{};
                pw.fresh.assign(panes_n, 0);
                pw.last_fresh_ns = last_fresh;
                pw.worst_gap_ms.assign(panes_n, 0.0);
                pw.start_ns = pw.last_ns = NowNs();
            }
        }
        // The one-window rule's count, every frame: the processes' shown flags (the tests'), and the real windows.
        int intent = shown ? 1 : 0;
        for (int v = 0; v < panes_n; v++) {
            if (!views[v].gone && views[v].pid != 0 && V(v).shown.load() != 0) {
                intent++;
            }
        }
        const std::int64_t trace_ns = NowNs();
        // (real: the watch's newest count, at most 100 ms old. DC_SPLIT_MUTATE=frame_walks (twin): the frame walks the desktop
        // itself, as before)
        real_windows.SetPids(pids);
        if (frame_trace) SplitLog("split-hf: f %llu ct %lld pos %.4f presented %d shown %d windows %d real %d alive %d\n",
                     static_cast<unsigned long long>(frames), static_cast<long long>(clock_tick), position, presented ? 1 : 0,
                     shown ? 1 : 0, intent, SplitMutated("frame_walks") ? RealWindowsShown(pids) : real_windows.Newest(), alive);
        after_trace_ns = NowNs();
        last_parts[2] = static_cast<double>(after_trace_ns - trace_ns) / 1e6;
        if (presented && (Verify() || Env("DC_SPLIT_DUMP") != nullptr)) {
            std::vector<std::uint8_t> rgba;
            std::uint32_t             w = 0;
            std::uint32_t             h = 0;
            if (gfx::ReadbackFrame(rgba, w, h)) {
                if (const char *dump = Env("DC_SPLIT_DUMP"); dump != nullptr && frames == static_cast<std::uint64_t>(EnvInt("DC_SPLIT_DUMP_SEQ", 600))) {
                    const std::string path = std::string(dump) + ".owner.png";
                    gfx::WritePng(path.c_str(), rgba.data(), w, h);
                }
                for (int v = 0; v < panes_n && Verify(); v++) {
                    const SplitRect &r = panes[v];
                    if (r.w <= 0 || first_black) {
                        continue; // (no pane: its player quit, or another view's gather is across the window; Uncovered would go negative; or black)
                    }
                    // the frame as the view published it (src: the ring's copy, whole), and the window's pixels in its pane
                    // equal to it wherever the top layer (the dividers) does not cover them
                    const SplitRect sub = Uncovered(r, pixel_w, pixel_h);
                    if (static_cast<int>(w) >= r.x + r.w && static_cast<int>(h) >= r.y + r.h && views[v].composed_seq != 0 && !views[v].gone) {
                        const std::uint64_t shown = HashRgb(rgba.data(), w, static_cast<std::uint32_t>(r.x), static_cast<std::uint32_t>(r.y),
                                                            static_cast<std::uint32_t>(sub.w), static_cast<std::uint32_t>(sub.h));
                        SplitLog("split-hv: f %llu v %d seq %u hash %016llx shown %s (%dx%d of %dx%d)\n",
                                     static_cast<unsigned long long>(frames), v, views[v].composed_seq,
                                     static_cast<unsigned long long>(views[v].src_hash), shown == views[v].src_sub ? "equal" : "DIFFERENT",
                                     sub.w, sub.h, r.w, r.h);
                    }
                }
            }
        }
        // the end: every view gone for 3 s, or the window closed and the views gone (10 s at most)
        if (alive == 0 && frames > 1) {
            if (!all_gone) {
                all_gone = true;
                all_gone_since = Clock::now();
            }
        } else {
            all_gone = false;
        }
        if (!SplitMutated("host_exit_waits") && !host_exited) {
            DWORD code = STILL_ACTIVE;
            host_exited = c.host_closing.load() != 0 ||
                          ((V(0).player.load() <= 1 || SplitMutated("first_player_closes_window")) && views[0].process != nullptr &&
                           (WaitForSingleObject(views[0].process, 0) == WAIT_OBJECT_0 || (GetExitCodeProcess(views[0].process, &code) && code != STILL_ACTIVE)));
        }
        if (host_exited) {
            SplitLog("split-h: player 1's game (view 0) ended: the window closes with it, frame %llu\n", static_cast<unsigned long long>(frames));
            c.quit.store(1);
            break;
        }
        if ((all_gone && MsSince(all_gone_since) > (closing ? 0.0 : 3000.0)) || (closing && MsSince(closing_since) > 10000.0)) {
            SplitLog("split-h: the window closes (%s)\n", closing ? "closed" : "every view gone");
            break;
        }
        (void) handover_logged;
        // coop-splitsmooth test hook DC_SPLIT_TEST_FIFO_PAIRS=1 (a headless owner): its present as Jep's 144 Hz FIFO gave his (11-30):
        // in pairs, every other frame held to the next vblank of a grid two display periods apart and the next one at once. The
        // owner then paces as a real window does (the present's own wait), not by the fake vblank.
        static const bool fifo_pairs = EnvInt("DC_SPLIT_TEST_FIFO_PAIRS", 0) == 1 && (settings.headless || settings.offscreen);
        if (fifo_pairs && frames % 2 == 0) {
            const std::int64_t grid = static_cast<std::int64_t>(2.0 * period * 1e9);
            const std::int64_t until = (NowNs() / grid + 1) * grid;
            while (NowNs() < until - 1'000'000) {
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
            while (NowNs() < until) {
                std::this_thread::yield();
            }
        }
        // Pace: a real window's FIFO present already waited for the display; headless, the fake vblank (DC_QA_FAKE_VSYNC_HZ).
        if ((settings.headless || settings.offscreen || pace_hz > 0) && !fifo_pairs) {
            next_due += static_cast<std::int64_t>(period * 1e9);
            const std::int64_t now = NowNs();
            if (next_due < now - static_cast<std::int64_t>(period * 1e9)) {
                next_due = now; // (fell behind: a new start, not a burst)
            }
            while (NowNs() < next_due - 1'000'000) {
                std::this_thread::sleep_for(std::chrono::microseconds(500));
            }
            while (NowNs() < next_due) {
                std::this_thread::yield();
            }
        } else if (!SplitMutated("frames_in_pairs")) {
            // coop-splitsmooth (Jep's v0.3 playtest 11-30, 2560x1440 at 144 Hz, FIFO): the present waits for the display on average
            // only: it gave the frames in pairs, ~12 ms then ~2 ms (his log: a fresh pane frame's age at the read 6-8 or 12-15 ms, the
            // pair's second frame read 2 ms after the first). A view answers a request in ~1-4 ms, so the pair's second read found
            // nothing new: each pane 72 new frames a second of the window's 144, every one shown twice. The next frame now starts
            // once every pane's view has answered its newest request, or 0.95 of a display period after this one began, whichever
            // is first (the present still holds the rate: a frame early waits in it). A fixed 0.8 of a period was not enough where
            // the views answer in ~5-6 ms at 144 Hz (PC-02: 80% new frames). DC_SPLIT_MUTATE=frames_in_pairs (twin): as the present
            // gives them, as before.
            const std::int64_t latest = loop_ns + static_cast<std::int64_t>(0.95 * period * 1e9);
            const auto         answered = [&] {
                for (int v = 0; v < panes_n; v++) {
                    if (views[v].gone || panes[v].w <= 0) {
                        continue;
                    }
                    SplitFrameTag       tag;
                    const std::uint8_t *pixels = nullptr;
                    if (!s.ring->BeginRead(v, views[v].composed_seq, tag, pixels)) {
                        return false; // (nothing newer than the frame it shows)
                    }
                    s.ring->EndRead(v);
                    if (tag.request != requests[v]) {
                        return false; // (a newer frame, but an answer to an older request)
                    }
                }
                return true;
            };
            while (NowNs() < latest && !answered()) {
                if (latest - NowNs() > 1'000'000) {
                    std::this_thread::sleep_for(std::chrono::microseconds(200));
                } else {
                    std::this_thread::yield();
                }
            }
        }
    }
    for (OwnerView &o : views) {
        if (o.process != nullptr) {
            CloseHandle(o.process);
        }
    }
    gfx::RendererShutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
#else
    (void) settings;
    return 1;
#endif
}

void SplitChildEnv(const char *session, int view) {
#if defined(_WIN32)
    const std::string index = std::to_string(view);
    SetEnvironmentVariableA("DC_SPLIT", session);
    SetEnvironmentVariableA("DC_SPLIT_VIEW", session != nullptr ? index.c_str() : nullptr);
#else
    (void) session, (void) view;
#endif
}

void SplitPublishVolume(float master_volume, bool surround) {
#if defined(_WIN32)
    if (!SplitView()) {
        return;
    }
    std::uint32_t bits = 0;
    std::memcpy(&bits, &master_volume, sizeof bits);
    C().volume_bits.store(bits);
    C().surround.store(surround ? 1u : 0u);
#else
    (void) master_volume, (void) surround;
#endif
}

bool SplitSessionVolume(float &master_volume) {
#if defined(_WIN32)
    if (!SplitView()) {
        return false;
    }
    const std::uint32_t bits = C().volume_bits.load();
    if (bits == 0xffffffffu) {
        return false;
    }
    std::memcpy(&master_volume, &bits, sizeof bits);
    return true;
#else
    (void) master_volume;
    return false;
#endif
}

namespace coop {
bool  AudioMusicHere(); // coop_audio.cpp (coop-splitaudio)
float AudioMusicGain();
}

float SplitMusicGain() {
    static const bool all = [] {
        const char *m = std::getenv("DC_COOP_AUDIO_MUTATE");
        return m != nullptr && std::strstr(m, "split_all") != nullptr;
    }();
    return all ? 1.0f : coop::AudioMusicGain();
}

bool SplitMusicHere() {
    // (DC_COOP_AUDIO_MUTATE=split_all, the sound rule's twin: every view plays the music too)
    static const bool all = [] {
        const char *m = std::getenv("DC_COOP_AUDIO_MUTATE");
        return m != nullptr && std::strstr(m, "split_all") != nullptr;
    }();
    // coop-splitaudio (Jep 11-22): the music is the copy's of the lowest player on this audio output (coop_audio.cpp's rule), in
    // split screen and in windows on one output alike; a copy alone on its output plays its own.
    return all || coop::AudioMusicHere();
}

bool SplitWindowOwnerWanted() {
    return Env("DC_SPLIT_WINDOW") != nullptr;
}

bool SplitPerfLog() {
    return EnvInt("DC_SPLIT_PERF_LOG", 0) == 1;
}

void SplitPlayerGone(int player, const char *why, bool left, bool unheard) {
#if defined(_WIN32)
    if (!SplitView() || player <= 0 || player >= 32) {
        return;
    }
    if (unheard && !left && !SplitMutated("host_unheard_drops")) { // coop-panedropback (the owner's rule, where it reads these)
        C().unheard_bits.fetch_or(1u << player);
        SplitLog("split: player %d not heard by this copy (%s): the owner shows it on their pane only while their game stands too\n", player,
                 why != nullptr ? why : "?");
        return;
    }
    if (left && !SplitMutated("left_as_drop")) { // (its own copy said Leave: a close or a quit, not a drop)
        C().left_bits.fetch_or(1u << player);
    }
    C().dropped_bits.fetch_or(1u << player);
    SplitLog("split: player %d gone by the link (%s): the owner shows it on their pane\n", player, why != nullptr ? why : "?");
#else
    (void) player, (void) why, (void) left, (void) unheard;
#endif
}

void SplitPlayerBack(int player) {
#if defined(_WIN32)
    if (!SplitView() || player <= 0 || player >= 32) {
        return;
    }
    C().dropped_bits.fetch_and(~(1u << player));
    C().unheard_bits.fetch_and(~(1u << player));
    C().left_bits.fetch_and(~(1u << player));
#else
    (void) player;
#endif
}

bool SplitQuitAsked() {
#if defined(_WIN32)
    return SplitView() && SplitViewIndex() == 0 && C().quit.load() != 0;
#else
    return false;
#endif
}

namespace {

#if defined(_WIN32)
// One pane's tile from its layer over black and over white (premultiplied colour = over black, alpha = 255 - (over white - over
// black)). coop-fpsdip: a row the layer leaves untouched (black over black, white over white) is skipped, word by word, and written
// clear only inside the box (the owner reads the box's rows alone); every_row (the old path's twin) goes through each pixel of each.
std::string BuildSpanTile(int v, std::int64_t tick, const std::uint8_t *black, const std::uint8_t *white, std::uint32_t w, std::uint32_t h,
                          bool every_row) {
    Session      &s = S();
    SpanTile     &t = s.ring->H().tiles[v];
    std::uint8_t *dst = s.ring->TilePixels(v);
    int           x0 = static_cast<int>(w), y0 = static_cast<int>(h), x1 = 0, y1 = 0;
    std::uint32_t clear_from = 0; // (rows skipped since the last row drawn: written clear once a later row is drawn)
    t.lock.fetch_add(1);
    for (std::uint32_t y = 0; y < h; y++) {
        const std::uint8_t *k = black + static_cast<std::size_t>(y) * w * 4;
        const std::uint8_t *wh = white + static_cast<std::size_t>(y) * w * 4;
        std::uint8_t       *o = dst + static_cast<std::size_t>(y) * w * 4;
        if (!every_row) {
            std::uint32_t any_black = 0, all_white = 0xffffffffu;
            for (std::uint32_t x = 0; x < w; x++) {
                std::uint32_t kb = 0, wb = 0;
                std::memcpy(&kb, k + x * 4, 4);
                std::memcpy(&wb, wh + x * 4, 4);
                any_black |= kb;
                all_white &= wb;
            }
            if ((any_black & 0x00ffffffu) == 0 && (all_white & 0x00ffffffu) == 0x00ffffffu) {
                continue; // (untouched: no colour over black, none taken from white)
            }
            if (y1 > 0) {
                std::memset(dst + static_cast<std::size_t>(clear_from) * w * 4, 0, static_cast<std::size_t>(y - clear_from) * w * 4);
            }
        }
        clear_from = y + 1;
        for (std::uint32_t x = 0; x < w; x++, k += 4, wh += 4, o += 4) {
            const int spread = std::max({wh[0] - k[0], wh[1] - k[1], wh[2] - k[2], 0});
            const int alpha = 255 - std::min(spread, 255);
            o[0] = k[0];
            o[1] = k[1];
            o[2] = k[2];
            o[3] = static_cast<std::uint8_t>(alpha);
            if (alpha != 0) {
                x0 = std::min(x0, static_cast<int>(x));
                y0 = std::min(y0, static_cast<int>(y));
                x1 = std::max(x1, static_cast<int>(x) + 1);
                y1 = std::max(y1, static_cast<int>(y) + 1);
            }
        }
    }
    t.width = w;
    t.height = h;
    t.x0 = x0;
    t.y0 = y0;
    t.x1 = x1;
    t.y1 = y1;
    t.tick = tick;
    t.on = x1 > x0 ? 1u : 0u;
    t.seq++;
    t.lock.fetch_add(1);
    return " pane " + std::to_string(v) +
           (x1 > x0 ? " box " + std::to_string(x0) + "," + std::to_string(y0) + "-" + std::to_string(x1) + "," + std::to_string(y1) : std::string(" empty"));
}

gfx::RenderOptions SpanOptions(const ViewBlock &b, int window_w, int window_h, std::uint32_t clear) {
    gfx::RenderOptions options;
    options.present = true;
    options.only_2d_key = kSplitSpanKey;
    options.ui_window_w = window_w;
    options.ui_window_h = window_h;
    options.ui_window_x = b.pane_x;
    options.ui_window_y = b.pane_y;
    options.clear_rgba = clear;
    return options;
}

void SpanJobDone() {
    SpanJob &j = g_span_job;
    j.on = false;
    SplitLog("split-span: tick %lld: the top layer drawn over%s (%.3f ms, the longest piece on the render hook %.3f ms)\n",
             static_cast<long long>(j.chosen.tick), j.boxes.c_str(), j.hook_ms, j.longest_ms);
}

// The layer's next pane: drawn over black and over white, each read queued (no wait); one pane a call. A queue refused (every
// readback slot on the GPU) is tried again at the next call.
void SpanJobStep() {
    SpanJob &j = g_span_job;
    if (MsSince(j.start) > 1000.0) { // (a read never came back: the layer drawn again from the next tick)
        SplitLog("split-span: tick %lld: the top layer's reads not back after 1 s (%d of %d): drawn again\n", static_cast<long long>(j.chosen.tick),
                 j.built, j.queued);
        j.on = false;
        g_span_drawn = -1;
        return;
    }
    const auto start = Clock::now();
    while (j.next < j.views) {
        const int        v = j.next;
        const ViewBlock &b = V(v);
        if (b.pane_w != j.width || b.pane_h != j.height) {
            j.next++;
            continue; // (a pane of another size: not in the layouts made today)
        }
        if (!gfx::RenderList(*j.chosen.list, 1.0f, SpanOptions(b, j.window_w, j.window_h, 0x000000ffu))) {
            j.next++;
            continue;
        }
        const std::uint64_t black = ++g_readback_token;
        if (!gfx::QueueFrameReadback(black)) {
            break;
        }
        g_span_reads.push_back({black, j.id, v, false, 0});
        if (!gfx::RenderList(*j.chosen.list, 1.0f, SpanOptions(b, j.window_w, j.window_h, 0xffffffffu))) {
            j.next++;
            continue;
        }
        const std::uint64_t white = ++g_readback_token;
        if (!gfx::QueueFrameReadback(white)) {
            break; // (its black, read alone, is left unpaired: both drawn again)
        }
        g_span_reads.push_back({white, j.id, v, true, black});
        j.queued++;
        j.next++;
        break;
    }
    const double ms = MsSince(start);
    j.hook_ms += ms;
    j.longest_ms = std::max(j.longest_ms, ms);
    if (j.next >= j.views && j.built >= j.queued) {
        SpanJobDone();
    }
}
#endif

void SpanTiles(const SplitTickFrame &chosen, std::uint32_t width, std::uint32_t height) {
#if defined(_WIN32)
    Session &s = S();
    Header  &head = s.ring->H();
    const int views = static_cast<int>(std::clamp<std::uint32_t>(C().views.load(), 1, kSplitMaxViews));
    const bool on = chosen.list && chosen.span;
    if (!on) {
        g_span_job.on = false; // (its reads still on the GPU are let go as they come)
        if (g_span_was) {
            g_span_was = false;
            g_span_drawn = -1;
            for (int v = 0; v < views; v++) {
                SpanTile &t = head.tiles[v];
                t.lock.fetch_add(1);
                t.on = 0;
                t.seq++;
                t.lock.fetch_add(1);
            }
            SplitLog("split-span: tick %lld: no top layer\n", static_cast<long long>(chosen.tick));
        }
        return;
    }
    // coop-fpsdip: DC_SPLIT_MUTATE=span_sync (twin): each pane's two reads waited for here, every pixel of both gone through, as before
    const bool sync = SplitMutated("span_sync");
    if (!sync && g_span_job.on) {
        SpanJobStep();
        return;
    }
    if (chosen.serial == g_span_drawn) {
        return;
    }
    // coop-spanskip (the developer 11-20, round D): drawn again (two renders and two read-backs a pane) and sent to the owner (a pane's pixels)
    // only when the layer's draws changed (their print), or 30 ticks after its last draw (a texture changed in place under the same
    // draws). DC_SPLIT_MUTATE=span_every_tick (twin): every tick, as before.
    COOP_LOCAL_FN(own) static std::uint64_t printed = 0;
    COOP_LOCAL_FN(own) static std::int64_t  printed_tick = 0;
    COOP_LOCAL_FN(own) static long          skipped = 0;
    std::uint64_t        print = gfx::DisplayList2DPrint(*chosen.list, kSplitSpanKey);
    print ^= (static_cast<std::uint64_t>(C().window_w.load()) << 32) ^ C().window_h.load() ^ (static_cast<std::uint64_t>(views) << 48);
    if (!SplitMutated("span_every_tick") && g_span_was && print == printed && chosen.tick - printed_tick < 30 && chosen.tick >= printed_tick) {
        g_span_drawn = chosen.serial;
        skipped++;
        return;
    }
    if (skipped > 0) {
        SplitLog("split-span: tick %lld: the top layer unchanged for %ld tick(s): neither drawn nor sent again\n", static_cast<long long>(chosen.tick), skipped);
        skipped = 0;
    }
    printed = print;
    printed_tick = chosen.tick;
    g_span_drawn = chosen.serial;
    g_span_was = true;
    const int window_w = static_cast<int>(C().window_w.load());
    const int window_h = static_cast<int>(C().window_h.load());
    if (!sync) {
        SpanJob &j = g_span_job;
        j.on = true;
        j.id++;
        j.chosen = chosen;
        j.width = width, j.height = height;
        j.views = views, j.next = 0, j.queued = 0, j.built = 0;
        j.window_w = window_w, j.window_h = window_h;
        j.start = Clock::now();
        j.hook_ms = j.longest_ms = 0.0;
        j.boxes.clear();
        SpanJobStep();
        return;
    }
    const auto  start = Clock::now();
    std::string boxes;
    for (int v = 0; v < views; v++) {
        ViewBlock &b = V(v);
        if (b.pane_w != width || b.pane_h != height) {
            continue; // (a pane of another size: not in the layouts made today)
        }
        std::uint32_t w = 0, h = 0, w2 = 0, h2 = 0;
        if (!gfx::RenderList(*chosen.list, 1.0f, SpanOptions(b, window_w, window_h, 0x000000ffu)) || !gfx::ReadbackFrame(g_span_black, w, h)) {
            continue;
        }
        if (!gfx::RenderList(*chosen.list, 1.0f, SpanOptions(b, window_w, window_h, 0xffffffffu)) || !gfx::ReadbackFrame(g_span_white, w2, h2) ||
            w2 != w || h2 != h || static_cast<std::uint64_t>(w) * h > s.ring->MaxPanePixels()) {
            continue;
        }
        boxes += BuildSpanTile(v, chosen.tick, g_span_black.data(), g_span_white.data(), w, h, true);
    }
    const double ms = MsSince(start);
    SplitLog("split-span: tick %lld: the top layer drawn over%s (%.3f ms, the longest piece on the render hook %.3f ms)\n",
             static_cast<long long>(chosen.tick), boxes.c_str(), ms, ms);
#else
    (void) chosen, (void) width, (void) height;
#endif
}

bool SpanTaken(std::uint64_t token, std::uint32_t w, std::uint32_t h) {
#if defined(_WIN32)
    const auto it = std::find_if(g_span_reads.begin(), g_span_reads.end(), [&](const SpanRead &r) { return r.token == token; });
    if (it == g_span_reads.end()) {
        return false;
    }
    const SpanRead read = *it;
    g_span_reads.erase(it);
    SpanJob &j = g_span_job;
    if (!j.on || read.job != j.id) {
        return true; // (a layer since gone or drawn again)
    }
    const auto start = Clock::now();
    if (!read.white) {
        g_span_black.swap(g_readback); // (the readback buffer refilled by the next take)
        g_span_black_token = token, g_span_black_w = w, g_span_black_h = h;
        return true;
    }
    if (g_span_black_token == read.pair && g_span_black_w == w && g_span_black_h == h &&
        static_cast<std::uint64_t>(w) * h <= S().ring->MaxPanePixels()) {
        j.boxes += BuildSpanTile(read.v, j.chosen.tick, g_span_black.data(), g_readback.data(), w, h, false);
    }
    j.built++;
    const double ms = MsSince(start);
    j.hook_ms += ms;
    j.longest_ms = std::max(j.longest_ms, ms);
    if (j.next >= j.views && j.built >= j.queued) {
        SpanJobDone();
    }
    return true;
#else
    (void) token, (void) w, (void) h;
    return false;
#endif
}

} // namespace

SplitSpan::SplitSpan(bool on) {
    if (!on || !SplitView()) {
        return;
    }
    on_ = true;
    was_ = gfx::CurrentInterp2D();
    gfx::SetInterp2D({.key = kSplitSpanKey});
    g_span_tick.store(true);
}

SplitSpan::~SplitSpan() {
    if (on_) {
        gfx::SetInterp2D(was_);
    }
}

void SplitMusicNote(int port, const char *track, int played_volume) {
    if (!SplitView() || port > 2) {
        return;
    }
    SplitLog("split-sound: view %d music port %d %s: %s (port volume %d)\n", SplitViewIndex(), port, track != nullptr ? track : "?",
             SplitMusicHere() ? "played" : "muted", played_volume);
}

// coop-pt4joinflow: a split twin read from another file (the in-game lobby's side of span_holds_joiner: one twin, both halves)
bool SplitTwinOn(const char *name) {
    return SplitMutated(name);
}

void SplitViewQuits() {
#if defined(_WIN32)
    // (coop-v03pt2-g13d: view 0 of another player's window is a pane like the others: only player 1's view 0 holds the session)
    if (!SplitView() || (S().view == 0 && (!coop::OwnPlayer().joiner() || SplitMutated("first_player_closes_window")))) {
        return;
    }
    Session  &s = S();
    Control  &c = C();
    const int views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    int       here = 0;
    for (int v = 0; v < views; v++) {
        here += v != s.view && V(v).left.load() == 0 ? 1 : 0;
    }
    // the count's own layout for those left (the developer: 3 -> side by side, 4 -> quadrants, 2 -> one whole view)
    if (!SplitMutated("quit_layout_kept")) {
        c.layout.store(static_cast<std::uint32_t>(SplitLayoutsFor(here)[0]));
    }
    V(s.view).left.store(1);
    SplitLog("split: view %d's player quit: its pane leaves the window (%d left, layout %s); this copy closes\n", s.view, here,
             SplitLayoutKey(static_cast<SplitLayout>(c.layout.load())));
    // (closed as a closed window closes it: the main loop's own end, not an exit from inside the frame: 0xC0000374 at teardown)
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
#endif
}

void SplitHostQuits() {
#if defined(_WIN32)
    if (!SplitView() || S().view != 0 || SplitMutated("host_quit_panes_kept")) {
        return;
    }
    Control  &c = C();
    const int views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    for (int v = 1; v < views; v++) {
        V(v).left.store(1);
    }
    c.layout.store(static_cast<std::uint32_t>(SplitLayout::SideBySide));
    SplitLog("split: player 1 quit: every other view's pane leaves; his own is the whole window again\n");
#endif
}

bool SplitSameScreen(int player) {
#if defined(_WIN32)
    if (!SplitView() || player <= 0 || SplitMutated("trackers_for_pane_mates")) { // (the twin: nobody counts as on the same screen)
        return false;
    }
    const int views = static_cast<int>(std::clamp<std::uint32_t>(C().views.load(), 1, kSplitMaxViews));
    for (int v = 0; v < views; v++) {
        if (V(v).provider_pid.load() != 0 && V(v).player.load() == static_cast<std::uint32_t>(player)) {
            return true;
        }
    }
    return false;
#else
    (void) player;
    return false;
#endif
}

namespace {

// Test hook DC_SPLIT_TEST_SAMESCREEN=table: the per-pair rule's table, said once ("split: same-screen table: N of M right"): the developer's
// example (players 1 and 2 on one split screen, player 3 over the internet) and six players on two split screens and none.
// DC_SPLIT_MUTATE=trackers_for_pane_mates (the twin): every line shown, as before.
void SameScreenTable() {
    struct Case {
        const char *name;
        unsigned    screens[6];
        int         players;
        const char *shown; // viewer by viewer, other by other (itself skipped): 1 shown, 0 not
    };
    static const Case cases[] = {
        {"P1+P2 split, P3 over IP", {7, 7, 0}, 3, "01" "01" "11"},
        {"six: P1+P2 one window, P4+P5 another, P3 and P6 alone", {7, 7, 0, 9, 9, 0}, 6,
         "01111" "01111" "11111" "11101" "11101" "11111"},
    };
    int right = 0;
    int total = 0;
    for (const Case &c : cases) {
        std::string got;
        for (int viewer = 0; viewer < c.players; viewer++) {
            for (int other = 0; other < c.players; other++) {
                if (other == viewer) {
                    continue;
                }
                const bool shown = SplitMutated("trackers_for_pane_mates") || SplitLocationShown(c.screens[viewer], c.screens[other]);
                got += shown ? '1' : '0';
            }
        }
        const bool ok = got == c.shown;
        right += ok ? 1 : 0;
        total++;
        SplitLog("split: same-screen table: %s: %s %s%s\n", c.name, got.c_str(), ok ? "right" : "WRONG, want ", ok ? "" : c.shown);
    }
    SplitLog("split: same-screen table: %d of %d right\n", right, total);
}

} // namespace

void SplitSameScreenTestTick() {
    COOP_LOCAL_FN(test) static bool done = false;
    if (!done && std::getenv("DC_SPLIT_TEST_SAMESCREEN") != nullptr) {
        done = true;
        SameScreenTable();
    }
}

std::uint64_t ThisPcId() {
    static const std::uint64_t id = [] {
        std::random_device random;
        std::uint64_t      mine = 0;
        while (mine == 0) {
            mine = (static_cast<std::uint64_t>(random()) << 32) ^ random();
        }
        // (coop-v03pt2-g13d: a Multiwindow pick's window is a PC of its own on this one, DC_LOBBY_WINDOW_PC)
        const char       *window_pc = std::getenv("DC_LOBBY_WINDOW_PC");
        const char       *test = window_pc != nullptr ? window_pc : std::getenv("DC_LOBBY_TEST_PC");
        const std::string name = std::string("Local\\dc_coop_pc") + (test != nullptr ? std::string("_") + test : std::string());
        // (kept open for the copy's life: the number lives while any copy on this PC does)
        HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(std::uint64_t), name.c_str());
        auto  *shared = map != nullptr ? static_cast<std::uint64_t *>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(std::uint64_t))) : nullptr;
        if (shared == nullptr) {
            return mine;
        }
        const LONG64 was = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64 *>(shared), static_cast<LONG64>(mine), 0);
        return was != 0 ? static_cast<std::uint64_t>(was) : mine;
    }();
    return id;
}

// coop-ingamelobby part 2, stage 3 (the developer, 11-20: "for split screen it is the shared spanning screen: opener's view across the window,
// every pane-mate held under the pause rule, any pane-mate can close it or change the layout"). DC_SPLIT_MUTATE=lobby_per_pane (twin):
// the lobby in its opener's pane alone, the others playing on, as before.
bool SplitLobbySpanBegin(int for_view) {
#if defined(_WIN32)
    if (!SplitView() || SplitMutated("lobby_per_pane")) {
        return false;
    }
    Session  &s = S();
    Control  &c = C();
    const int views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    int       others = 0;
    for (int v = 0; v < views; v++) {
        others += v != s.view && V(v).left.load() == 0 ? 1 : 0;
    }
    // coop-pt4joinflow: a pane whose game is not in play yet (a seat taken in play: its copy on its own card, or catching up) is nobody's
    // pane-mate here: never held nor hidden, so no shared screen while one is (this lobby opens in its own pane).
    // DC_SPLIT_MUTATE=span_holds_joiner (twin): it is held, as before.
    for (int v = 0; v < views && others > 0 && !SplitMutated("span_holds_joiner"); v++) {
        if (v != s.view && V(v).left.load() == 0 && V(v).in_play.load() == 0) {
            SplitLog("split: view %d's lobby in its own pane: view %d's game is not in play yet (its own card), link tick %lld\n", s.view, v,
                     static_cast<long long>(NetplayLinkTick()));
            return false;
        }
    }
    std::int32_t none = -1;
    if (others == 0 || !c.lobby_view.compare_exchange_strong(none, s.view)) {
        return false;
    }
    for (int v = 0; v < views; v++) {
        V(v).lobby_pad.store(0);
    }
    c.lobby_for.store(for_view);
    std::int32_t free = -1;
    c.solo_view.compare_exchange_strong(free, s.view);
    SplitLog("split: view %d's lobby is the shared screen: across the window, %d pane-mate(s) held, link tick %lld\n", s.view, others,
             static_cast<long long>(NetplayLinkTick()));
    return true;
#else
    return false;
#endif
}

void SplitLobbySpanEnd() {
#if defined(_WIN32)
    if (!SplitView()) {
        return;
    }
    Session     &s = S();
    Control     &c = C();
    std::int32_t mine = s.view;
    if (!c.lobby_view.compare_exchange_strong(mine, -1)) {
        return;
    }
    mine = s.view;
    c.solo_view.compare_exchange_strong(mine, -1);
    c.lobby_for.store(-1);
    SplitLog("split: view %d's shared lobby closed: the panes again, link tick %lld\n", s.view, static_cast<long long>(NetplayLinkTick()));
#endif
}

// coop-splitcard (Jep's 11-23 playtest, his rule: the first load does not finish till the screen is split and every local player's
// character is in; the wait is behind the area card, never a half-ready screen): view 0, its own load done, while the shared first load
// waits for a pane's game (and a few ticks after, while the window takes the panes): its card stays up and its player's pad is at rest.
// DC_SPLIT_MUTATE=first_load_card_lifts (twin): the card goes at its load's end, as before.
bool SplitFirstLoadCardHeld() {
#if defined(_WIN32)
    COOP_LOCAL_FN(own) static int                                   after = 0;
    COOP_LOCAL_FN(own) static bool                                  held = false;
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point from{};
    if (!SplitView() || S().view != 0 || SplitMutated("first_load_card_lifts") || dc::game::end_flag == 0 ||
        (dc::game::mode != 2 && dc::game::mode != 3)) {
        return false;
    }
    if (C().first_load.load() != 0) {
        if (!held) {
            held = true;
            from = std::chrono::steady_clock::now();
            SplitLog("split: view 0's area card held over its first play: a pane's game still loading, link tick %lld\n", static_cast<long long>(NetplayLinkTick()));
        }
        after = SplitMutated("panes_after_card") ? 4 : 1; // (coop-undercards: the panes were laid out under its black: no frames to wait for)
        return true;
    }
    if (after > 0) {
        after--;
        if (after == 0 && held) {
            held = false;
            SplitLog("split: view 0's area card lifted: every pane plays, held %lld ms past its load, link tick %lld\n",
                     static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count()),
                     static_cast<long long>(NetplayLinkTick()));
        }
        return after > 0 || SplitMutated("panes_after_card");
    }
#endif
    return false;
}

// The game loop's one call at a frame's end, before it is shown (coop-splitcard; coop-pt4lobbyshape): view 0's window lobby opened on a
// pane-mate's ask, stepped and drawn (coop::lobby::PlayingFrame, every copy: it returns at once off a split view 0), then the held area card.
void SplitFrameEnd() {
    coop::lobby::PlayingFrame();
    if (SplitFirstLoadCardHeld()) {
        // coop-undercards: the card was over (faded to black) and the panes laid out under it: held black, never the card shown again at
        // full over his first play (DC_SPLIT_MUTATE=panes_after_card, twin: the card, as before)
        if (SplitMutated("panes_after_card")) {
            now_loading_draw_held_card();
        } else {
            const std::uint8_t black[4] = {0, 0, 0, 0x80};
            gfx::Clear(true, black, true, 0.0f);
        }
    }
}

bool SplitHeldByLobby() {
#if defined(_WIN32)
    if (!SplitView()) {
        return false;
    }
    const Session &s = S();
    const int      at = C().lobby_view.load();
    // coop-pt4lobbyshape: a view that asked view 0 for the window's lobby takes no press till it opens (view 0 there: an ask view 0 cannot
    // answer it drops); view 0 itself is held under a lobby it opened on a pane-mate's ask, its presses that lobby's as any pane-mate's
    if (at < 0 && C().lobby_ask.load() == s.view && s.view != 0 && V(0).left.load() == 0) {
        return true;
    }
    if (at == s.view) {
        const int asker = C().lobby_for.load();
        return asker >= 0 && asker != s.view && V(s.view).left.load() == 0;
    }
    // (an opener that quit or closed holds nobody)
    // (coop-pt4joinflow: a view not in play yet runs its own card: never held; DC_SPLIT_MUTATE=span_holds_joiner, the twin: held, as before)
    return at >= 0 && at < static_cast<int>(kSplitMaxViews) && V(s.view).left.load() == 0 && V(at).left.load() == 0 &&
           (V(s.view).in_play.load() != 0 || SplitMutated("span_holds_joiner"));
#else
    return false;
#endif
}

void SplitLobbyForward(std::uint32_t pressed) {
#if defined(_WIN32)
    if (pressed != 0 && SplitView()) {
        V(S().view).lobby_pad.fetch_or(pressed);
    }
#else
    (void) pressed;
#endif
}

std::uint32_t SplitLobbyTakeForwarded(int *player) {
#if defined(_WIN32)
    if (!SplitView() || C().lobby_view.load() != S().view) {
        return 0;
    }
    std::uint32_t pressed = 0;
    for (int v = 0; v < static_cast<int>(kSplitMaxViews); v++) { // (its own view's too: held under a pane-mate's ask, coop-pt4lobbyshape)
        if (const std::uint32_t got = V(v).lobby_pad.exchange(0); got != 0) {
            pressed |= got;
            if (player != nullptr) {
                *player = static_cast<int>(V(v).player.load());
            }
        }
    }
    return pressed;
#else
    (void) player;
    return 0;
#endif
}

// coop-pt4lobbyshape (Jep's playtest 4 #3, 12-02: "the people in the splitscreen session should open up the same lobby since they all control
// it together"): a split window's lobby is its lead copy's, view 0's (player 1's on the host's PC: the host's full lobby, where a new
// controller joins as player 3; a joined PC's lead: that PC's guest lobby), whichever pane's player picks MULTIPLAYER. A view past 0 asks.
bool SplitLobbyAsk() {
#if defined(_WIN32)
    if (!SplitView() || S().view == 0 || C().lobby_view.load() >= 0 || V(0).left.load() != 0) {
        return false;
    }
    std::int32_t none = -1;
    if (!C().lobby_ask.compare_exchange_strong(none, S().view)) {
        return false;
    }
    for (int v = 0; v < static_cast<int>(kSplitMaxViews); v++) {
        V(v).lobby_pad.store(0);
    }
    SplitLog("split: view %d asks view 0 for the window's lobby, link tick %lld\n", S().view, static_cast<long long>(NetplayLinkTick()));
    return true;
#else
    return false;
#endif
}

int SplitLobbyTakeAsk(int *player) {
#if defined(_WIN32)
    if (!SplitView() || S().view != 0) {
        return -1;
    }
    const int view = C().lobby_ask.exchange(-1);
    if (view > 0 && view < static_cast<int>(kSplitMaxViews) && player != nullptr) {
        *player = static_cast<int>(V(view).player.load());
    }
    return view > 0 && view < static_cast<int>(kSplitMaxViews) ? view : -1;
#else
    (void) player;
    return -1;
#endif
}

bool SplitForwardedKeyHeld(int scancode) {
#if defined(_WIN32)
    if (!SplitView() || S().view != 0 || scancode < 0 || scancode >= 512) {
        return false;
    }
    return (C().key_bits[scancode / 32] & (1u << (scancode % 32))) != 0;
#else
    (void) scancode;
    return false;
#endif
}

void SplitTestForwardKey(int scancode, bool down) {
#if defined(_WIN32)
    if (!SplitView() || scancode < 0 || scancode >= 512) {
        return;
    }
    Control &c = C();
    c.key_lock.fetch_add(1); // (as the owner writes them)
    if (down) {
        c.key_bits[scancode / 32] |= 1u << (scancode % 32);
    } else {
        c.key_bits[scancode / 32] &= ~(1u << (scancode % 32));
    }
    c.key_lock.fetch_add(1);
    c.key_seq.fetch_add(1);
#else
    (void) scancode, (void) down;
#endif
}

// coop-refusedpane: the black frame of a seat's window the host refused, with the reason: the pixel font a gone pane's DISCONNECTED has (it
// needs no game font), broken at words to the window's width, its middle the window's. Recorded again when the window's size changes. Empty: not refused.
const gfx::DisplayListRef &SplitRefusedFrame() {
    COOP_LOCAL_FN(cache) static gfx::DisplayListRef list;
    COOP_LOCAL_FN(cache) static gfx::LogicalMapping of{};
    const std::string          text = NetplaySeatRefused();
    if (text.empty()) {
        return list;
    }
    const gfx::LogicalMapping m = gfx::GetUiMapping(gfx::kMainTarget);

    if (list && m.pixel_width == of.pixel_width && m.pixel_height == of.pixel_height && m.scale_x == of.scale_x && m.scale_y == of.scale_y) {
        return list;
    }
    gfx::BeginRecording(gfx::RecordingKind::Overlay);
    if (!gfx::Recording()) {
        return list;
    }
    const std::uint8_t black[4] = {0, 0, 0, 0x80};
    gfx::Clear(true, black, false, 0.0f);

    const int                width = static_cast<int>(m.pixel_width), height = static_cast<int>(m.pixel_height);
    const int                pixel = std::max(2, OverlayPixelSize(m) * 2);
    const std::size_t        columns = static_cast<std::size_t>(std::max(12, width * 9 / 10 / (kOverlayAdvance * pixel)));
    std::vector<std::string> lines = {""};

    for (std::size_t at = 0; at < text.size();) {
        const std::size_t end = std::min(text.find(' ', at), text.size());
        const std::string word = text.substr(at, end - at);
        if (!lines.back().empty() && lines.back().size() + 1 + word.size() > columns) {
            lines.emplace_back();
        }
        lines.back() += (lines.back().empty() ? "" : " ") + word;
        at = end + 1;
    }
    const int line_h = (kOverlayGlyphHeight + 2 * kOverlayPadding) * pixel;
    int       y = (height - line_h * static_cast<int>(lines.size())) / 2;
    int       widest = 0;
    for (const std::string &line : lines) {
        const int w = static_cast<int>(line.size()) * kOverlayAdvance * pixel;
        widest = std::max(widest, w);
        OverlayDrawText(line, m, pixel, (width - w) / 2, y);
        y += line_h;
    }
    list = gfx::EndRecording();
    of = m;
    std::fprintf(stderr, "netplay: refused seat: this window is black with the reason, %d line(s) %dx%d in %dx%d: %s\n", static_cast<int>(lines.size()), widest,
                 line_h * static_cast<int>(lines.size()), width, height, text.c_str());
    return list;
}
