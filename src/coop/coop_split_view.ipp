// coop_split.cpp's part: the spanning top layer (view 0). Included by coop_split.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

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
    if (claims == nullptr || pad < 0 || pad >= 8) {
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

// The swap (D3), coop-handoverflash (Jep's 12-09 split playtest: as the game started the screen vanished and came back): this copy's
// window was hidden first and the owner's shown ~2 ms after, two changes the screen takes in its own frames, so a frame could show
// neither (the desktop), and the owner's then showed black till pane 0's first frame came (its first second's worst 76 ms). Now in
// two steps. At the owner's Ready (its window shown cloaked, its first frame drawn): this copy draws offscreen for its pane from now on,
// its window still up with its last frame on it, over the owner's (put under it), the owner let take the foreground (HandOverDetach). The
// owner shows its window over this one once pane 0's first frame is on it, and says Covered once the screen has composed it; only
// then is this copy's window hidden (HandOverHide), under the owner's: every frame of the screen shows one of the two, the same
// picture. The same for every split window (the lobby's start, a joining PC's, the in-game lobby's split mid-game).
// DC_SPLIT_MUTATE=hide_first (twin): this window hidden at Ready, then the owner's shown, as before.
void HandOverHide() {
    Session &s = S();
    Control &c = C();
    SDL_Window *window = WindowHandle();
    if (window != nullptr) {
        SDL_HideWindow(window);
    }
    V(0).shown.store(0);
    c.handover_ns[kHandoverHidden].store(NowNs());
    c.handover.store(kHandoverHidden);
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    if (window != nullptr) {
        // A fullscreen or maximised window keeps its size whatever is asked (the visible check's fullscreen run: its frames
        // stayed 1920x1080, too big for the pane): hidden, it leaves both first. (The owner's window took the state over.)
        SDL_SetWindowFullscreen(window, false);
        SDL_RestoreWindow(window);
        SDL_SyncWindow(window);
    }
    g_handover_pending = false;
    s.ring->PaneSize(0, w, h);
    SplitLog("split: view 0: this copy's window handed to the window owner (hidden; its pane %ux%u offscreen)\n", w, h);
}

void HandOverDetach() {
    Session &s = S();
    Control &c = C();
    SDL_Window *window = WindowHandle();
    const bool  hide_first = SplitMutated("hide_first");
    if (hide_first && !g_handover_headless) {
        DwmCall("DwmFlush", nullptr, 0, nullptr, 0);
    }
    if (hide_first && window != nullptr) {
        SDL_HideWindow(window);
        V(0).shown.store(0);
    }
    const std::int64_t detach_ns = NowNs();
    // (its pane resized below: its main targets made again, empty: a pane frame not drawn from a list reads black, so none is published
    // till a drawn one, PublishPaneFrame)
    g_drawn_wait_ns.store(detach_ns);
    gfx::RendererDetachWindow(); // (its swapchain kept: the window keeps its last frame till it is hidden, K012)
    c.handover_ns[kHandoverDetached].store(NowNs());
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    if (s.ring->PaneSize(0, w, h)) { // (after the detach: asked while the window is drawn to, a resize makes its swapchain again)
        gfx::RendererSetOffscreenSize(static_cast<int>(w), static_cast<int>(h));
    }
    if (!g_handover_headless) {
        DisplayUseWindow({ForwardSetMode, ForwardCurrentMode, ForwardTakeEvent});
        AllowSetForegroundWindow(c.owner_pid.load()); // (the owner raises its window over this one and takes the foreground)
    }
    s.view = 0;
    s.served = {0};
    g_view_now.store(0);
    s.role.store(SplitRole::View, std::memory_order_release);
    SplitLog("split: view 0: this copy draws its pane %ux%u offscreen (detached in %.3f ms); its window %s\n", w, h,
             static_cast<double>(c.handover_ns[kHandoverDetached].load() - detach_ns) / 1e6,
             hide_first ? "hidden first (hide_first)" : "up over the owner's, its last frame on it, till the owner's goes over it");
    if (hide_first) {
        HandOverHide();
    } else {
        c.handover.store(kHandoverDetached);
    }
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
    c.scene_view.store(-1);
    for (int v = 0; v < kSplitMaxViews; v++) {
        V(v).pixel_lit.store(-1); // (coop-splitscene: none shown yet)
    }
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
    V(0).player.store(static_cast<std::uint32_t>(coop::PlayerToWire(coop::OwnPlayer().or_host()))); // (the split board's number)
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
    const coop::MaybePlayer me = coop::LinkPlayer();
    const std::int64_t  tick = NetplayLinkTick();
    const int           views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    // (open now, or closed since the last pump: an answer that completes the gather starts it on the same tick, the box never seen
    // open with everyone in; Get() is then the closed session's statuses)
    COOP_LOCAL_FN(own) static bool         was_open = false;
    const bool          open_now = coop::ready::IsOpen();
    bool                everyone = (open_now || was_open) && me.has() && coop::PlayerFromWire(coop::ready::Get().initiator) == me && !SplitMutated("gather_per_pane");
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
            SplitLog("split: view %d: view %d's pane has no player yet (player %d, a seat joining) in player %d's story gather: %s, link tick %lld\n", s.view, v, p, me.n(),
                     everyone ? "counted in" : "the panes stay", static_cast<long long>(tick));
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

// coop-splitscene (Jep's 12-09 playtest: the Mayor's first-visit scene "as one screen instead of a splitscreen ... if everybody in the
// splitscreen session was in the cutscene"; and the dungeon's picture lessons, the Gate Key's): every view says the story scene its game
// plays (CoopWorldsStorySceneKey) and how black its screen is; view 0 shows one view across the window (scene_view) while every split
// player's game plays the same one (each seated, in play, no question of its own up), and the panes again once one does not. Both changes
// under black (transitions-under-cards: the scene's own fades, a load, or the shown frames read dark by the window: a black backdrop); with
// none within kSceneNoBlackTicks the window dips to black for the change itself (kSceneDip, coop_split_owner.ipp). A split player out of the
// scene, a question up or a pane joining parts it the same way. (kSceneDip false: wait for a black, kScenePartTicks at most.) The view shown: a gather's across
// already, else the game's player's (the scene's lead: player 1, or the group's leader), else the first. All copies in the scene draw
// it from the game's camera, so one frame shows what every pane would. DC_SPLIT_MUTATE=scene_per_pane (twin): each pane its own.
constexpr int kSceneBlack = 120;     // (of 128: the screen black enough to change the window's shape under it)
constexpr int kScenePartTicks = 90;  // (a parting with no black: the panes come back after this anyway)
constexpr int kSceneSettle = 10;     // (ticks every view holds the key before it counts)
constexpr int kSceneNoBlackTicks = 30; // (kSceneDip: no black this long, the change is made under the window's own dip)
constexpr std::int64_t kSceneCoverMaxNs = 15'000'000'000; // (coop-b1mergehide2: a late merge's cover, 15 s at most)
void ScenePump() {
    Session &s = S();
    Control &c = C();
    const std::int64_t tick = NetplayLinkTick();
    const std::uint32_t key = CoopWorldsStorySceneKey();
    const std::uint32_t had = V(s.view).scene_key.exchange(key);
    V(s.view).scene_black.store(dc::game::end_flag == 0 ? 128 : CoopScreenBlack()); // (a load's screen is black)
    SplitSceneMergeSaid(); // coop-b1mergehide2
    if (key != had) {
        SplitLog("split: view %d: story scene %08x %s, link tick %lld\n", s.view, key != 0 ? key : had, key != 0 ? "began" : "ended",
                 static_cast<long long>(tick));
    }
    if (s.view != 0) {
        return;
    }
    COOP_LOCAL_FN(own) static std::int64_t parted_at = -1;
    COOP_LOCAL_FN(own) static std::int64_t settled_at = -1; // (the tick every view first had the scene's key, -1 none)
    COOP_LOCAL_FN(own) static std::uint32_t settled_key = 0;
    COOP_LOCAL_FN(log) static std::string  told; // (the last state said: one line a change)
    const int views = static_cast<int>(std::clamp<std::uint32_t>(c.views.load(), 1, kSplitMaxViews));
    const int lead = NetplayGroupResident() > 0 ? NetplayGroupResident() : 1;
    std::uint32_t common = 0;
    int           here = 0;
    int           pick = -1;
    int           black = 128;
    int           out = -1;
    const char   *why = nullptr;
    for (int v = 0; v < views; v++) {
        const int p = static_cast<int>(V(v).player.load());
        // (DC_SPLIT_MUTATE=scene_skips_unseated (twin): a pane with no player yet, a seat joining, left out, so the rest share over it)
        if (V(v).left.load() != 0 || (p <= 0 && SplitMutated("scene_skips_unseated"))) {
            continue;
        }
        here++;
        const std::uint32_t k = V(v).scene_key.load();
        // (its black: the game's fade, or the frame the window showed of it read dark: a load, a black backdrop; a pane hidden under a view
        // across the window, its game in the same scene, as that view's frame)
        const int across = c.scene_view.load();
        const int lit = V(v).pixel_lit.load() >= 0 || across < 0 ? V(v).pixel_lit.load() : V(across).pixel_lit.load();
        black = std::min(black, std::max(static_cast<int>(V(v).scene_black.load()), lit >= 0 && lit <= 10 ? 128 : 0));
        const char *no = p <= 0                       ? "has no player yet (a seat joining)"
                         : k == 0                     ? "is not in it"
                         : common != 0 && k != common ? "plays another scene"
                         : coop::ready::Asking(p)     ? "has a question of its own up"
                                                      : nullptr;
        if (no != nullptr && why == nullptr) {
            why = no;
            out = v;
        }
        common = common != 0 ? common : k;
        if (pick < 0 || p == lead) {
            pick = v;
        }
    }
    const int  gather = c.solo_view.load();
    const bool all = why == nullptr && here >= 2 && c.lobby_view.load() < 0 && c.first_load.load() == 0 && !SplitMutated("scene_per_pane");
    pick = gather >= 0 && gather < views && V(gather).left.load() == 0 ? gather : pick;
    const int now = c.scene_view.load();
    // (a key every view has held kSceneSettle ticks: a state set's or a load's passing modes are no scene)
    if (!all || common != settled_key) {
        settled_key = all ? common : 0;
        settled_at = all ? tick : -1;
    }
    const bool settled = all && tick - settled_at >= kSceneSettle;
    char state[160];
    if (common == 0) {
        state[0] = '\0';
    } else if (all) {
        std::snprintf(state, sizeof state, "story scene %08x: every split player's game plays it: %s", common,
                      now >= 0 ? "across the window" : settled ? "the panes till a black" : "settling");
    } else {
        std::snprintf(state, sizeof state, "story scene %08x: view %d (player %d) %s", common, out, out >= 0 ? static_cast<int>(V(out).player.load()) : 0,
                      why != nullptr ? why : "-: the window's panes changed");
    }
    if (told != state) {
        told = state;
        if (state[0] != '\0') {
            SplitLog("split: view 0: %s, black %d, link tick %lld\n", state, black, static_cast<long long>(tick));
        }
    }
    // coop-b1mergehide (Jep 12-10, split, B1's opening: "can the splitscreen transition to single screen ... be more obscured?"): the walk
    // down the stairs fades to black and the lesson's script begins under it (link tick 1939 of his log), but the game's black lifts 3
    // ticks on, and the settle above made the change 10 ticks after the scene's start, at its fade 111 of 128: his panes showed the room
    // coming up dim in two halves, then the window's black at once, then one view. Now a scene every split player's game plays that begins
    // under black (each game's fade or a black frame shown) covers the window from that tick (scene_cover: the window holds black from
    // its first black frame) till the change is made under it at the settle's end, or the scene is no longer every split player's (the
    // cover lifts; 10 ticks of black at most past the game's own). A cover counts as the black the change waits for.
    // DC_SPLIT_MUTATE=scene_no_cover (twin): no cover, and a frame read dark by the old bar (a channel over 32 lit), as before.
    // coop-b1mergehide2 (Jep 12-10: no split lesson while a late merge finishes): a scene that began under black on a split player's game
    // while every other split player's copy is apart with its merge into that place coming (an agreed meeting, or its catch-up under way:
    // the copies share no key till they are together) is covered the same way, from that black till the panes change, however late the
    // merge is (kSceneCoverMax at most: a merge that never comes gives the window back). Each copy says its scene's key as if together.
    // DC_SPLIT_MUTATE=scene_late_seen (twin): no cover till every split player's game has the key, as before.
    COOP_LOCAL_FN(own) static std::int64_t cover_ns = 0; // (when the cover began, steady ns: the link's tick stops while the copies are apart)
    std::uint32_t soon = 0;
    int           soon_black = 128;
    bool          late = !all && here >= 2 && c.lobby_view.load() < 0 && c.first_load.load() == 0 && !SplitMutated("scene_late_seen");
    for (int v = 0; v < views && late; v++) {
        const int p = static_cast<int>(V(v).player.load());
        if (V(v).left.load() != 0) {
            continue;
        }
        const std::uint32_t mine = V(v).scene_key.load() & ~(0xfu << 24);
        const std::uint32_t k = mine != 0 ? mine : V(v).scene_coming.load();
        const int lit = V(v).pixel_lit.load();
        late = p > 0 && !coop::ready::Asking(p) && (k != 0 ? soon == 0 || k == soon : V(v).merge_coming.load() != 0);
        if (k != 0) {
            soon = k;
            soon_black = std::min(soon_black, std::max(static_cast<int>(V(v).scene_black.load()), lit >= 0 && lit <= 10 ? 128 : 0));
        }
    }
    late = late && soon != 0 && now < 0 && (c.scene_cover.load() != 0 ? NowNs() - cover_ns < kSceneCoverMaxNs : soon_black >= kSceneBlack);
    const bool cover = now < 0 && !SplitMutated("scene_no_cover") &&
                       ((all && common == settled_key && (c.scene_cover.load() != 0 || black >= kSceneBlack)) || late);
    cover_ns = cover && c.scene_cover.load() == 0 ? NowNs() : cover_ns;
    if (cover != (c.scene_cover.load() != 0)) {
        // (across the window already: the window's own hold after its change takes it on; 2: a late merge's, which the window may dip to)
        c.scene_cover.store(!cover ? 0u : all ? 1u : 2u);
        if (now < 0) SplitLog("split: view 0: story scene %08x %s, black %d, link tick %lld\n", common != 0 ? common : soon != 0 ? soon : settled_key,
                 cover ? (all ? "began under black: the window held black till its change" : "began under black, a split player's merge into it still coming: the window held black till its change")
                       : "no longer every split player's (or coming): the window's black lifts",
                 all ? black : soon_black, static_cast<long long>(tick));
    }
    if (all) {
        parted_at = -1;
        // (under black, or straight from a gather's view across the window: the window's shape seen to change neither way)
        const bool waited = kSceneDip && tick - settled_at >= kSceneSettle + kSceneNoBlackTicks;
        if (now < 0 && settled && (black >= kSceneBlack || gather == pick || waited || c.scene_cover.load() != 0)) {
            c.scene_view.store(pick);
            SplitLog("split: view 0: every split player's game plays story scene %08x: view %d (player %d) across the window, black %d%s, link tick %lld\n",
                     common, pick, static_cast<int>(V(pick).player.load()), black,
                     gather == pick ? " (from the gather's)" : black >= kSceneBlack ? "" : c.scene_cover.load() != 0 ? " (under the window's black held since the scene began)"
                     : " (no black came: under the window's dip)", static_cast<long long>(tick));
        }
        return;
    }
    if (now < 0) {
        return;
    }
    parted_at = parted_at < 0 ? tick : parted_at;
    // (a parting held kSceneSettle ticks first, black or not: a scene's chained scripts (the cave's walk-in, then its lesson) leave a tick or
    // two with no scene between them, black or not, which is no end. DC_SPLIT_MUTATE=scene_parts_at_once (twin): parted on its first tick.)
    // coop-walkinnojoin (Jep 12-09: hide the split back at a scene's end too, under its own black or else the window's dip, the panes split as
    // the picture comes back): a parting under black goes at once, while it is black (the lesson's end: its black could lift within the hold);
    // a scene's next script, if one follows the black, joins again under it. With no black, the dip comes once the hold is over, not after a
    // wait for a black that a scene's end does not bring (the cat's end: the joined view of play lit 30 ticks first). DC_SPLIT_MUTATE=
    // scene_end_waits (twin): held under black too, and a wait for a black after the hold, as before.
    const bool waits = SplitMutated("scene_end_waits");
    const bool held = tick - parted_at >= kSceneSettle || SplitMutated("scene_parts_at_once") || (black >= kSceneBlack && !waits);
    if (held && (black >= kSceneBlack || tick - parted_at >= (!kSceneDip ? kScenePartTicks : waits ? kSceneNoBlackTicks : kSceneSettle) ||
                 SplitMutated("scene_parts_at_once"))) {
        c.scene_view.store(-1);
        SplitLog("split: view 0: story scene shared no more (view %d %s): the panes again, black %d%s, link tick %lld\n", out,
                 why != nullptr ? why : "-: the window's panes changed", black, black >= kSceneBlack ? "" : kSceneDip ? " (no black came: under the window's dip)" : " (no black came: after the wait)", static_cast<long long>(tick));
        parted_at = -1;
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
    // (unlinked, a lone windowed copy: its pumps count instead of the link's ticks; once the display is lit, where the test asks for that)
    COOP_LOCAL_FN(test) static long pumps = 0;
    pumps++;
    const bool lit = TestDisplayLit(g_view_headless);
    if (static const int at = EnvInt("DC_SPLIT_TEST_HANDOVER", -1); at >= 0 && SplitRoleNow() == SplitRole::None && !g_handover_pending &&
                                                                       lit && std::max<long long>(NetplayLinkTick(), pumps) >= at) {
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
        HandOverDetach();
    } else if (g_handover_pending && C().handover.load() == kHandoverCovered) {
        HandOverHide();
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
    ScenePump();    // coop-splitscene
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
    if (const int me = coop::PlayerToWire(coop::LinkPlayer()); me > 0 && V(s.view).left.load() == 0 && V(s.view).player.load() != static_cast<std::uint32_t>(me)) {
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
        // coop-walkinnojoin test hook DC_SPLIT_TEST_RESIZE_MS=N: a new pane size after the first costs this copy's game N ms, as a loaded PC's
        // render-target rebuild did (landing v04t22: 1.7 s), so a row sees the change's stall every run.
        if (static const int slow = EnvInt("DC_SPLIT_TEST_RESIZE_MS", 0); slow > 0 && now.pixel_width != 0 && now.pixel_width != w) {
            SplitLog("split: test: view %d's resize takes %d ms\n", s.view, slow);
            std::this_thread::sleep_for(std::chrono::milliseconds(slow));
        }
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
    CamFlashList(frame.list.get(), frame.previous.get()); // coop-p2camjump (test hook)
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
    if (v == 0 && g_drawn_wait_ns.load() != 0) { // coop-handoverflash: after the detach, its first frame drawn (HandOverDetach)
        if (!frame.rendered && NowNs() - g_drawn_wait_ns.load() < 250000000ll) {
            return false;
        }
        SplitLog("split: view 0: its first pane frame after the detach %s, %.3f ms after it\n", frame.rendered ? "drawn" : "NOT drawn (250 ms)",
                 static_cast<double>(NowNs() - g_drawn_wait_ns.exchange(0)) / 1e6);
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
    tag.look = CamFlashOn() && tag.tick <= CamFlashLookUntil() ? 1u : 0u; // coop-p2camstart: the window owner sees no opening of its own
    if (Verify()) {
        tag.hash = HashRgb(g_readback.data(), w, 0, 0, w, h);
    }
    const auto         publish_start = Clock::now();
    const std::int64_t publish_ns0 = NowNs();
    // coop-p2camjump (test hook, DC_COOP_TEST_CAMFLASH): each published pane frame's look, an 8x8 grid of mean luma 0-255, through an
    // opening on this copy (CamFlashLookUntil) and the one frame before it. Read only.
    COOP_LOCAL_FN(test) static std::string look_before[kSplitMaxViews];
    if (CamFlashOn() && w >= 8 && h >= 8 && v >= 0 && v < kSplitMaxViews) {
        std::string grid;
        for (std::uint32_t gy = 0; gy < 8; gy++) {
            for (std::uint32_t gx = 0; gx < 8; gx++) {
                std::uint64_t sum = 0, n = 0;
                for (std::uint32_t y = gy * h / 8; y < (gy + 1) * h / 8; y += 16) { // (every 16th pixel each way: about 7000 reads a frame)
                    const std::uint8_t *row = g_readback.data() + static_cast<std::size_t>(y) * w * 4;
                    for (std::uint32_t x = gx * w / 8; x < (gx + 1) * w / 8; x += 16, n++) {
                        sum += (row[x * 4] * 2u + row[x * 4 + 1] * 5u + row[x * 4 + 2]) / 8u;
                    }
                }
                grid += ' ' + std::to_string(n != 0 ? sum / n : 0);
            }
        }
        char head[224];
        // (render and readback ms; age: how old the picture's moment is as it goes to the window, ms)
        std::snprintf(head, sizeof head, "pane-look: v %d seq %u tick %lld alpha %.3f render %.2f readback %.2f age %.2f", v, tag.seq,
                      static_cast<long long>(tag.tick), tag.alpha, tag.render_ms, tag.readback_ms,
                      static_cast<double>(NowNs() - tag.shown_ns) / 1e6);
        if (tag.tick <= CamFlashLookUntil()) {
            if (!look_before[v].empty()) {
                std::fprintf(stderr, "%s\n", look_before[v].c_str());
            }
            std::fprintf(stderr, "%s%s\n", head, grid.c_str());
            look_before[v].clear();
        } else {
            look_before[v] = head + grid;
        }
    }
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
    // (DC_SPLIT_FRAME_TRACE=1: each published frame's line, as the owner's per-frame lines; coop-loghitch: off unless asked)
    static const bool frame_trace = EnvInt("DC_SPLIT_FRAME_TRACE", SplitMutated("frame_trace_on") ? 1 : 0) != 0;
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
    // coop-v04present test hook: DC_SPLIT_TEST_GPU_LATE_MS=N, a pane frame's readback counted unfinished till N ms after it was queued,
    // as on a slower GPU (Jep's PC: a readback still on the GPU when an area load opens its frame; PC-02's finish at once). Kazarov's take
    // asks the frame first and the fence after, so inside a frame the take is still asked (its refusal), as there.
    static const std::int64_t gpu_late_ns = static_cast<std::int64_t>(EnvInt("DC_SPLIT_TEST_GPU_LATE_MS", 0)) * 1'000'000;
    while (!g_pane_frames.empty() || !g_span_reads.empty()) {
        if (gpu_late_ns > 0 && !gfx::InFrame() && !g_pane_frames.empty() && NowNs() - g_pane_frames.front().queued_ns < gpu_late_ns) {
            return;
        }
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
    // coop-v04present (Jep's v0.4 playtest 12-09: "gfx: TakeFrameReadback inside a frame", 1325 times on player 1's copy and 504 on
    // player 2's, at area loads): a load draws its own frames from the game thread, and this hook came in while one was open; Kazarov
    // refuses the take there (the same flag as RenderList's, below) and it was asked again each call till the frame closed. The publish
    // waits for the game's frame to close, as the render below does, so no take is refused; the frames stay queued till then.
    // DC_SPLIT_MUTATE=publish_in_frame (twin): taken inside the frame, as before.
    {
        COOP_LOCAL_FN(log) static bool waiting = false; // (a test's line: each wait's start, its frames queued)
        const bool                     now = gfx::InFrame() && (!g_pane_frames.empty() || !g_span_reads.empty());
        if (now && !waiting) {
            SplitLog("split: the pane frames' publish waits for the game's frame to close (%zu queued)\n", g_pane_frames.size() + g_span_reads.size());
        }
        waiting = now;
    }
    if (!SplitMutated("sync_readback") && (!gfx::InFrame() || SplitMutated("publish_in_frame"))) {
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

// coop-b1mergehide2: this view's word of a merge coming and its scene's key as if together, said each pump and at once as its merge
// starts (CoopWorldsMergeComing's caller there): a joiner's game thread may stop right after it (a slow catch-up, a loaded PC's apply)
// before its next pump, and view 0 then read no merge coming.
void SplitSceneMergeSaid() {
#if defined(_WIN32)
    if (!SplitView()) {
        return;
    }
    V(S().view).scene_coming.store(CoopWorldsStorySceneKeyComing());
    V(S().view).merge_coming.store(CoopWorldsMergeComing() ? 1u : 0u);
#endif
}

