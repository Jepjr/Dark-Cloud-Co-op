// coop_split.cpp's part: the window owner. Included by coop_split.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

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
    int               lit = -1; // coop-splitscene: the share of its last frame's sampled pixels that are lit, per mille (-1 none read)
    bool              gone_by_link = false; // (coop-panedropback: gone by the link's word, its copy still there: back with the link)
    Clock::time_point gone_seen;
    double            wanted = 0.0;   // the position asked for this frame, by the last
    bool              size_said = false; // a frame of another size than its texture, said once
    std::uint32_t     tile_seq = 0;   // the top layer's piece over this pane, as composited
    bool              tile_on = false;
    std::int32_t      tile_box[4] = {};
    std::vector<std::uint8_t> tile;   // its pixels (premultiplied), the pane's size
    std::vector<std::uint8_t> frame;  // the view's last frame (while a piece is on: to lay a new piece over it)
    std::uint32_t     frame_seq = 0;  // coop-p2camstart: the frame `frame` holds (its seq; 0 none)
    std::vector<std::uint8_t> laid;     // the frame with the piece laid over it
    std::uint64_t     src_hash = 0;   // DC_SPLIT_VERIFY: the frame as it came from the ring, whole
    std::uint64_t     src_sub = 0;    // and the part of it no divider covers
    std::int64_t      lag_window = 0; // the clock's tick less the view's newest, max this window
    std::int64_t      unseen_before = -1; // coop-walkinnojoin: a pane given back from under a view across: black till a frame of this moment on
                                          // (steady clock ns; coop-p2blackpane: a moment, not a tick: see relayout)
    std::uint64_t     unseen_at = 0;      // (the window's frame it began: its line says how long it held)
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

// coop-handoverflash test hook DC_SPLIT_TEST_CAPTURE=1 (its row: a visible run on PC-02): the screen as the display shows it (DXGI desktop
// duplication of the output the window is on), each new frame from the hand-over's start till StopAfter. Each frame: its time, how far its
// picture is from the first one, the picture before the hand-over (a 32x18 grid over view 0's window's rect: the mean |difference| of each
// colour, 0-255), and how lit it is (the grid's mean). A frame of neither window (the desktop) or a black one is far from it.
// One "split-hc: frame" line a frame, "split-hc: mark" lines for the hand-over's moments (same clock: ms since the capture began), and the
// summary the row reads.
class ScreenCapture {
public:
    explicit ScreenCapture(RECT rect) : rect_(rect), thread_([this] { Run(); }) {}
    ~ScreenCapture() {
        stop_ns_.store(1);
        thread_.join();
    }
    void Mark(const char *what, std::int64_t ns) {
        if (ns != 0) {
            SplitLog("split-hc: mark %s at %.3f ms\n", what, static_cast<double>(ns - start_ns_) / 1e6);
        }
    }
    void StopAfter(std::int64_t ns) { stop_ns_.store(ns); }

private:
    template <class T> static void Drop(T *&p) {
        if (p != nullptr) {
            p->Release();
            p = nullptr;
        }
    }
    // coop-redsB: why the screen gave no picture: the session's desktop (another than Default: locked) and the display's power state, as Windows
    // says it the moment it is asked for (GUID_CONSOLE_DISPLAY_STATE's first word). Read only: nothing is set.
    static const char *DisplayState() {
        wchar_t name[64] = {};
        HDESK   desk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
        if (desk != nullptr) {
            GetUserObjectInformationW(desk, UOI_NAME, name, sizeof name - sizeof name[0], nullptr);
            CloseDesktop(desk);
        }
        if (desk == nullptr || lstrcmpiW(name, L"Default") != 0) {
            return "the session is locked, or its desktop another's";
        }
        struct Asked {
            ULONG(CALLBACK *callback)(PVOID, ULONG, PVOID);
            PVOID context;
        };
        using Register = DWORD(WINAPI *)(LPCGUID, DWORD, HANDLE, PVOID *);
        using Unregister = DWORD(WINAPI *)(PVOID);
        static const GUID          kDisplay = {0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};
        COOP_LOCAL_FN(log) static std::atomic<int> state{-1};
        HMODULE                    power = LoadLibraryW(L"powrprof.dll");
        auto  ask = power != nullptr ? reinterpret_cast<Register>(reinterpret_cast<void *>(GetProcAddress(power, "PowerSettingRegisterNotification"))) : nullptr;
        auto  end = power != nullptr ? reinterpret_cast<Unregister>(reinterpret_cast<void *>(GetProcAddress(power, "PowerSettingUnregisterNotification"))) : nullptr;
        Asked asked{[](PVOID, ULONG, PVOID setting) -> ULONG {
                        state = static_cast<const POWERBROADCAST_SETTING *>(setting)->Data[0];
                        return 0;
                    },
                    nullptr};
        PVOID handle = nullptr;
        if (ask != nullptr && end != nullptr && ask(&kDisplay, 2 /* DEVICE_NOTIFY_CALLBACK */, &asked, &handle) == ERROR_SUCCESS) {
            for (int i = 0; i < 100 && state < 0; i++) {
                Sleep(5);
            }
            end(handle);
        }
        return state == 0 ? "the session is not locked, its display is off" : state == 1 ? "the session is not locked, its display is on"
               : state == 2 ? "the session is not locked, its display is dimmed" : "the session is not locked, its display's state unknown";
    }
    void Run() {
        constexpr int kW = 32, kH = 18;
        IDXGIFactory1          *factory = nullptr;
        IDXGIAdapter1          *adapter = nullptr;
        IDXGIOutput            *output = nullptr;
        IDXGIOutput1           *output1 = nullptr;
        ID3D11Device           *device = nullptr;
        ID3D11DeviceContext    *context = nullptr;
        IDXGIOutputDuplication *dup = nullptr;
        ID3D11Texture2D        *staging = nullptr;
        DXGI_OUTPUT_DESC        desc{};
        const auto fail = [&](const char *what, HRESULT hr) { SplitLog("split-hc: no capture: %s (hr %08lx)\n", what, static_cast<unsigned long>(hr)); };
        using CreateFactory = HRESULT(WINAPI *)(REFIID, void **);
        HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
        HMODULE d3d = LoadLibraryW(L"d3d11.dll");
        auto    create_factory = dxgi != nullptr ? reinterpret_cast<CreateFactory>(reinterpret_cast<void *>(GetProcAddress(dxgi, "CreateDXGIFactory1"))) : nullptr;
        auto    create_device = d3d != nullptr ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(reinterpret_cast<void *>(GetProcAddress(d3d, "D3D11CreateDevice"))) : nullptr;
        HRESULT hr = create_factory != nullptr && create_device != nullptr ? create_factory(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)) : E_FAIL;
        const LONG cx = (rect_.left + rect_.right) / 2, cy = (rect_.top + rect_.bottom) / 2;
        for (UINT a = 0; SUCCEEDED(hr) && output == nullptr && factory->EnumAdapters1(a, &adapter) == S_OK; a++) {
            IDXGIOutput *o = nullptr;
            for (UINT i = 0; output == nullptr && adapter->EnumOutputs(i, &o) == S_OK; i++) {
                o->GetDesc(&desc);
                const RECT &d = desc.DesktopCoordinates;
                if (cx >= d.left && cx < d.right && cy >= d.top && cy < d.bottom) {
                    output = o;
                } else {
                    Drop(o);
                }
            }
            if (output == nullptr) {
                Drop(adapter);
            }
        }
        if (FAILED(hr) || output == nullptr) {
            fail("no output under the window", hr);
        } else if (FAILED(hr = create_device(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) {
            fail("D3D11CreateDevice", hr);
        } else if (FAILED(hr = output->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void **>(&output1))) ||
                   FAILED(hr = output1->DuplicateOutput(device, &dup))) {
            fail("DuplicateOutput (a locked or disconnected desktop?)", hr);
        } else {
            LARGE_INTEGER freq{};
            QueryPerformanceFrequency(&freq);
            std::int64_t offset = 0; // (the frames' present times on this copy's clock: set at the first frame, its read ~1 ms after it)
            std::vector<float> ref, grid(kW * kH * 3);
            int    frames = 0, missed = 0, worst_at = -1, quiet = 0, blank = 0; // (quiet: 50 ms waits with no change of the screen; blank: changes with no picture)
            double ref_lit = 0.0, worst = 0.0, worst_ms = 0.0, first_ms = 0.0, last_ms = 0.0;
            for (;;) {
                const std::int64_t stop = stop_ns_.load();
                if ((stop != 0 && NowNs() >= stop) || NowNs() - start_ns_ > 30000000000ll) {
                    break;
                }
                DXGI_OUTDUPL_FRAME_INFO info{};
                IDXGIResource          *res = nullptr;
                hr = dup->AcquireNextFrame(50, &info, &res);
                if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
                    quiet++;
                    continue;
                }
                if (FAILED(hr)) {
                    fail("AcquireNextFrame", hr);
                    break;
                }
                ID3D11Texture2D *tex = nullptr;
                const bool       image = info.LastPresentTime.QuadPart != 0 && SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&tex)));
                D3D11_TEXTURE2D_DESC td{};
                if (image) {
                    tex->GetDesc(&td);
                    if (staging == nullptr) {
                        D3D11_TEXTURE2D_DESC sd = td;
                        sd.Usage = D3D11_USAGE_STAGING, sd.BindFlags = 0, sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ, sd.MiscFlags = 0;
                        sd.MipLevels = 1, sd.ArraySize = 1, sd.SampleDesc = {1, 0};
                        device->CreateTexture2D(&sd, nullptr, &staging);
                    }
                    if (staging != nullptr) {
                        context->CopyResource(staging, tex);
                    }
                }
                Drop(tex);
                Drop(res);
                dup->ReleaseFrame();
                if (!image || staging == nullptr) {
                    blank++;
                    continue;
                }
                if (td.Format != DXGI_FORMAT_B8G8R8A8_UNORM && td.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) {
                    fail("the desktop is not 8-bit BGRA (HDR?)", static_cast<HRESULT>(td.Format));
                    break;
                }
                D3D11_MAPPED_SUBRESOURCE m{};
                if (FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &m))) {
                    continue;
                }
                const LONG x0 = std::clamp<LONG>(rect_.left - desc.DesktopCoordinates.left, 0, static_cast<LONG>(td.Width));
                const LONG y0 = std::clamp<LONG>(rect_.top - desc.DesktopCoordinates.top, 0, static_cast<LONG>(td.Height));
                const LONG x1 = std::clamp<LONG>(rect_.right - desc.DesktopCoordinates.left, x0 + 1, static_cast<LONG>(td.Width));
                const LONG y1 = std::clamp<LONG>(rect_.bottom - desc.DesktopCoordinates.top, y0 + 1, static_cast<LONG>(td.Height));
                double lit = 0.0;
                for (int gy = 0; gy < kH; gy++) {
                    for (int gx = 0; gx < kW; gx++) {
                        float sum[3] = {};
                        for (int sy = 0; sy < 4; sy++) {
                            for (int sx = 0; sx < 4; sx++) {
                                const LONG px = std::min(x1 - 1, x0 + (x1 - x0) * (gx * 4 + sx) / (kW * 4) + (x1 - x0) / (kW * 8));
                                const LONG py = std::min(y1 - 1, y0 + (y1 - y0) * (gy * 4 + sy) / (kH * 4) + (y1 - y0) / (kH * 8));
                                const std::uint8_t *p = static_cast<const std::uint8_t *>(m.pData) + static_cast<std::size_t>(py) * m.RowPitch + static_cast<std::size_t>(px) * 4;
                                sum[0] += p[2], sum[1] += p[1], sum[2] += p[0];
                            }
                        }
                        for (int ch = 0; ch < 3; ch++) {
                            grid[(gy * kW + gx) * 3 + ch] = sum[ch] / 16.0f;
                            lit += sum[ch] / 16.0f;
                        }
                    }
                }
                context->Unmap(staging, 0);
                lit /= kW * kH * 3;
                if (ref.empty()) {
                    ref = grid;
                    ref_lit = lit;
                }
                double diff = 0.0;
                for (std::size_t i = 0; i < grid.size(); i++) {
                    diff += std::fabs(grid[i] - ref[i]);
                }
                diff /= static_cast<double>(grid.size());
                const std::int64_t present_ns = static_cast<std::int64_t>(static_cast<double>(info.LastPresentTime.QuadPart) * 1e9 / static_cast<double>(freq.QuadPart));
                offset = frames == 0 ? NowNs() - present_ns : offset;
                const double at_ms = static_cast<double>(offset + present_ns - start_ns_) / 1e6;
                missed += frames > 0 && info.AccumulatedFrames > 1 ? static_cast<int>(info.AccumulatedFrames) - 1 : 0;
                if (diff > worst) {
                    worst = diff, worst_ms = at_ms, worst_at = frames;
                }
                first_ms = frames == 0 ? at_ms : first_ms;
                last_ms = at_ms;
                SplitLog("split-hc: frame %d at %.3f ms: difference %.1f, lit %.1f, accumulated %u\n", frames, at_ms, diff, lit, info.AccumulatedFrames);
                frames++;
            }
            if (frames == 0) {
                SplitLog("split-hc: no capture: the screen gave no picture in %.0f ms (%d waits of 50 ms with no change, %d changes with no picture): %s\n",
                         static_cast<double>(NowNs() - start_ns_) / 1e6, quiet, blank, DisplayState());
            }
            SplitLog("split-hc: %d frames over %.0f ms, the picture before the hand-over lit %.1f; the most different frame %d by %.1f at %.3f ms; %d frames missed\n",
                     frames, last_ms - first_ms, ref_lit, worst_at, worst, worst_ms, missed);
        }
        Drop(staging), Drop(dup), Drop(output1), Drop(context), Drop(device), Drop(output), Drop(adapter), Drop(factory);
    }
    RECT                      rect_;
    std::int64_t              start_ns_ = NowNs();
    std::atomic<std::int64_t> stop_ns_{0};
    std::thread               thread_; // (last: started once the rest is made)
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

// coop-splitscene: the share of a frame's pixels that are lit (any channel over 12 of 255), per mille, from every 16th pixel of every
// 16th row: a fade's black, a load's and a black backdrop (the dungeon's picture lessons) all read dark. coop-b1mergehide: over 12, not
// 32 (a room at the game's fade 111 of 128, its brightest a seventh of full, read dark and its change of shape was made in sight; 12 is
// the game's fade 120, kSceneBlack, over full white). DC_SPLIT_MUTATE=scene_no_cover (twin): over 32, as before.
static int LitPerMille(const std::uint8_t *rgba, std::uint32_t width, std::uint32_t height) {
    static const int bar = SplitMutated("scene_no_cover") ? 32 : 12;
    std::uint32_t lit = 0, seen = 0;
    for (std::uint32_t y = 8; y < height; y += 16) {
        const std::uint8_t *row = rgba + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 8; x < width; x += 16, seen++) {
            const std::uint8_t *px = row + static_cast<std::size_t>(x) * 4;
            lit += std::max({px[0], px[1], px[2]}) > bar ? 1u : 0u;
        }
    }
    return seen == 0 ? -1 : static_cast<int>(lit * 1000 / seen);
}
constexpr int kDarkLit = 10;  // (per mille: a window this dark hides a change of shape)
constexpr int kDipFrames = 8; // (display frames out, and again back: about a quarter second at 60 Hz)
constexpr int kSettleTicks = 3;       // (coop-walkinnojoin: a pane's game plays at its new size once its frames are this many ticks past the change)
constexpr int kSettleMaxFrames = 240; // (and the dip holds black for that 4 s at most)

// The view shown across the window, -1 none: a gather's, the shared lobby's or the first load's (solo_view) first, else a story scene's
// every split player's game plays (scene_view, coop-splitscene).
static int AcrossView(Control &c) {
    const int solo = c.solo_view.load();
    return solo >= 0 ? solo : c.scene_view.load();
}

int SplitWindowOwnerRun(SplitOwnerRendererSettings settings) {
#if defined(_WIN32)
    if (!SplitWindowOwner()) {
        return 1;
    }
    Session &s = S();
    Control &c = C();
    CoopLogRace(Env("DC_SPLIT_WINDOW"), 1); // coop-lobbyflake test hook (DC_QA_LOG_RACE): view 0's session name, as it set it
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
    int                    dip = 0;       // coop-splitscene: the window's dip to black (0 to 128) hiding a scene's change of shape
    bool                   dipping = false;
    std::int64_t           last_clock_tick = -1; // (the clock's tick as last read: a pane given back waits for a frame from it on)
    std::int64_t           settle_at = -1;     // coop-walkinnojoin: a scene's change made under the dip: its moment (steady ns), -1 none
    int                    settle_frames = 0;    // (and the frames the dip has been held for it since)
    auto relayout = [&]() {
        const std::vector<SplitRect> had = panes;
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
        solo = AcrossView(c);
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
                     : c.solo_view.load() < 0     ? "split-h: view %d shown across the whole window (a story scene every split player's game plays)\n"
                                                 : "split-h: view %d shown across the whole window (a story gather every split player is in)\n", solo);
        }
        c.window_w.store(static_cast<std::uint32_t>(pixel_w));
        c.window_h.store(static_cast<std::uint32_t>(pixel_h));
        for (int v = 0; v < panes_n; v++) {
            if (panes[v].w <= 0) {
                V(v).pixel_lit.store(-1);
                views[v].lit = -1;
                SplitLog(solo >= 0 && V(v).left.load() == 0 && c.lobby_view.load() == solo ? "split-h: view %d has no pane: another view's shared lobby is across the window\n"
                         : solo >= 0 && V(v).left.load() == 0 && c.first_load.load() != 0 ? "split-h: view %d has no pane: the first load is across the window\n"
                         : solo >= 0 && V(v).left.load() == 0 && c.solo_view.load() < 0 ? "split-h: view %d has no pane: another view's story scene is across the window\n"
                         : solo >= 0 && V(v).left.load() == 0 ? "split-h: view %d has no pane: another view's story gather is across the window\n"
                                                            : "split-h: view %d has no pane: its player quit\n", v);
                continue;
            }
            s.ring->SetPane(v, static_cast<std::uint32_t>(panes[v].w), static_cast<std::uint32_t>(panes[v].h));
            // coop-walkinnojoin (Jep 12-09: the panes back after a scene with no frame of before in sight): a pane given back from under a view
            // across the window holds the frame it showed before it was hidden (B1's lesson: player 2's of 2200 ticks before, lit 872 per mille,
            // the first two frames after the change under black); black till its view's first frame from now on. DC_SPLIT_MUTATE=pane_back_stale
            // (twin): its old frame shown, as before.
            // coop-p2blackpane (Jep's 12-10 playtest: a new game's split, player 2's pane black for good while she played): the frame wanted is
            // one that shows a moment from now on (its tag's shown_ns, the steady clock every copy shares), never a tick: the clock's tick is
            // view 0's own count while he is not linked yet (4070 at his new game's first card's end) and her frames carry link ticks from 0,
            // so a tick from before his link held her pane black some 4000 ticks. DC_SPLIT_MUTATE=pane_back_by_tick (twin): by the tick, as before.
            const bool back = v < static_cast<int>(had.size()) && had[static_cast<std::size_t>(v)].w <= 0 && last_clock_tick >= 0;
            const bool by_tick = SplitMutated("pane_back_by_tick");
            views[v].unseen_before = back && !SplitMutated("pane_back_stale") ? (by_tick ? last_clock_tick : NowNs()) : -1;
            if (views[v].unseen_before >= 0) {
                views[v].unseen_at = 0; // (the frame loop's next frame: its first)
                SplitLog("split-h: pane %d back from under a view across: black till its view's first frame of now (%s %lld)\n", v,
                         by_tick ? "tick" : "moment", static_cast<long long>(by_tick ? last_clock_tick : 0));
            }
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
    bool              cloaked = false;      // (coop-handoverflash: the window shown cloaked)
    bool              pw_from_shown = false;
    std::atomic<std::int64_t> uncover_ns{0}; // when it was put over view 0's
    std::atomic<bool> covered_ok{false};    // the screen composed it before view 0's was hidden (DwmFlush twice)
    std::atomic<bool> over_his{false};      // it was over his then (the z-order read back)
    bool              raising = false;      // (the raise asked: the covering thread's)
    struct Joined { std::thread t; ~Joined() { if (t.joinable()) { t.join(); } } } covering; // (those two flushes, off the window's frame)
    // Test hook DC_SPLIT_TEST_CAPTURE=1 (coop-handoverflash's row, a visible run on PC-02): the screen as composed, frame by frame,
    // through the hand-over (ScreenCapture: each frame's difference from the picture before it began).
    std::unique_ptr<ScreenCapture> capture;
    if (swap && !settings.headless && EnvInt("DC_SPLIT_TEST_CAPTURE", 0) == 1) {
        capture = std::make_unique<ScreenCapture>(RECT{c.win_x, c.win_y, c.win_x + c.win_w, c.win_y + c.win_h});
    }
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
    // DC_SPLIT_FRAME_TRACE=1: the per-frame lines (split-h: f, split-hf), the tests' that read each frame. coop-loghitch (Jep's 12-09 split
    // playtest: a hitch every few seconds, ~4 lines a frame at 140 frames/s, 6 MB of log a minute): off unless asked, the split-hp line a
    // second and the event lines kept. DC_SPLIT_MUTATE=frame_trace_on (the loghitch row's twin): on unless asked off, as before.
    static const bool frame_trace = EnvInt("DC_SPLIT_FRAME_TRACE", SplitMutated("frame_trace_on") ? 1 : 0) != 0;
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
        if (std::exchange(pw_from_shown, false)) {
            pw = PerfWindow{};
        }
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
        const double frame_ms = pw.last_ns != 0 ? static_cast<double>(loop_ns - pw.last_ns) / 1e6 : 0.0; // (coop-walkinnojoin: the trace's)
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
                AcrossView(c) != solo) {
                // coop-splitscene: a story scene's change of shape (scene_view alone: no gather, lobby or first load across) is made where the
                // window is dark (every shown pane's frame lit under kDarkLit); view 0 changes it without a black after kSceneNoBlackTicks, so
                // the window dips to black first (kDipFrames out, the change, kDipFrames back). DC_SPLIT_MUTATE=scene_no_dip (twin): at once.
                const bool scene_change = AcrossView(c) != solo && c.solo_view.load() < 0 && c.lobby_view.load() < 0 && c.first_load.load() == 0;
                int        lit = 0;
                for (int v = 0; v < panes_n; v++) {
                    lit = panes[v].w > 0 ? std::max(lit, views[v].lit) : lit;
                }
                const bool dark = lit <= kDarkLit || dip >= 128;
                if (scene_change && !dark && kSceneDip && !SplitMutated("scene_no_dip")) {
                    dip = std::min(128, dip + 128 / kDipFrames + 1);
                    dipping = true;
                } else {
                    relayout();
                    // (under the dip or the scene's own black alike: the window held black from here, dark already, till the panes play)
                    // (coop-p2blackpane: a moment, as a pane given back: a scene's change of shape at a link's start would mix his own count and link ticks)
                    settle_at = scene_change && !SplitMutated("dip_lifts_at_once") ? (SplitMutated("pane_back_by_tick") ? last_clock_tick : NowNs()) : -1;
                    settle_frames = 0;
                    dip = settle_at >= 0 ? 128 : dip;
                    SplitLog("split-h: f %llu laid out: %s\n", static_cast<unsigned long long>(frames), solo >= 0 ? "one view across the window" : "the panes");
                    if (scene_change) {
                        SplitLog("split-h: f %llu a story scene's change of shape under %s (lit %d per mille)\n", static_cast<unsigned long long>(frames),
                                 dip >= 128 ? "a dip to black" : lit <= kDarkLit ? "black" : "NOTHING", dip >= 128 ? 0 : lit);
                    }
                    dipping = false;
                }
            } else if (c.scene_cover.load() != 0 && solo < 0 && kSceneDip && !SplitMutated("scene_no_cover")) {
                // coop-b1mergehide: a story scene every split player's game plays began under black (ScenePump's scene_cover): the window
                // holds black from its first dark frame (its frames a tick or two behind the game's) till its change (the branch above,
                // under it) or the cover's end (the dip back up below). Never dipped out for it: a cover asked over lit frames (a state
                // set's passing scene at a load, its old picture still shown) is taken only once they are dark, or not at all.
                int lit = 0;
                for (int v = 0; v < panes_n; v++) {
                    lit = panes[v].w > 0 ? std::max(lit, views[v].lit) : lit;
                }
                if (lit <= kDarkLit && dip < 128) {
                    SplitLog("split-h: f %llu a story scene began under black: the window held black till its change (lit %d per mille)\n",
                             static_cast<unsigned long long>(frames), lit);
                    dip = 128;
                } else if (c.scene_cover.load() == 2 && dip < 128) {
                    // coop-b1mergehide2: a late merge's cover (a split player's game in the scene under black, another's merge still coming,
                    // its pane its own game's lit picture): the window dips to black over kDipFrames and holds it
                    if (dip == 0) {
                        SplitLog("split-h: f %llu a story scene began under black, a merge into it still coming: the window dips to black and holds "
                                 "it till its change (lit %d per mille)\n", static_cast<unsigned long long>(frames), lit);
                    }
                    dip = std::min(128, dip + 128 / kDipFrames + 1);
                }
            } else if (dip > 0) { // (the dip back up: after its change, or its change no longer wanted)
                dipping = false;
                // coop-walkinnojoin (landing v04t22, PC-02 loaded: the join's resize of view 0's targets, ResizeOffscreen's device wait and
                // rebuild, took that copy's game 1.7 s, the lockstep with it, and the dip lifted on its still picture; a parting under the scene's
                // own black, 150 ms of it, the game's black lifting on it first): after a scene's change of shape the window holds black till
                // every shown pane's game plays at its new size (a frame of its size, kSettleTicks past the change), kSettleMaxFrames at most.
                // DC_SPLIT_MUTATE=dip_lifts_at_once (twin): it lifts right after the change, as before.
                bool settled = true;
                for (int v = 0; v < panes_n && settle_at >= 0; v++) {
                    const OwnerView &o = views[v];
                    const std::int64_t tick_ns = o.composed.length_ns > 0 ? o.composed.length_ns : 16666667;
                    const bool         past = SplitMutated("pane_back_by_tick") ? static_cast<std::int64_t>(o.composed.tick) >= settle_at + kSettleTicks
                                                                                : o.composed.shown_ns >= settle_at + kSettleTicks * tick_ns;
                    settled = settled && (panes[v].w <= 0 || (o.composed_seq != 0 && o.composed.width == o.tex_w && o.composed.height == o.tex_h && past));
                }
                if (settle_at >= 0 && !settled && ++settle_frames < kSettleMaxFrames) {
                    dip = 128;
                } else {
                    if (settle_at >= 0) {
                        SplitLog("split-h: f %llu every pane's game plays at its size%s: the dip lifts, held %d frames\n", static_cast<unsigned long long>(frames),
                                 settled ? "" : " (NOT: held its longest)", settle_frames);
                        settle_at = -1;
                    }
                    dip = std::max(0, dip - 128 / kDipFrames - 1);
                }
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
        // The hand-over (D3; coop-handoverflash, the order in coop_split_view.ipp's HandOverDetach): the window shown cloaked at once (DWM
        // draws nothing of it, no Alt-Tab entry; SDL_ShowWindow takes ~15 ms), Ready once its first frame is drawn (the panes' textures
        // made, its draw warm: Jep's 12-09 log had that first frame at 75 ms, after his window was already gone). View 0 then draws its
        // pane offscreen, its window still up (Detached); once pane 0's frame is on this window (after_present below) it is shown over his
        // and Covered once the screen has composed it; view 0 hides his under it (Hidden), and the window is the session's (Done).
        if (!shown) {
            std::uint32_t h = c.handover.load();
            if ((h == kHandoverWindowless || h == kHandoverSwap) && !cloaked) {
                cloaked = true;
                if (!settings.headless) {
                    BOOL on = TRUE;
                    DwmCall("DwmSetWindowAttribute", owner_hwnd, kDwmCloak, &on, sizeof on);
                    SDL_ShowWindow(window);
                    SplitLog("split-h: window shown cloaked, %.3f ms\n", MsSince(cloak_start));
                }
            } else if (h == kHandoverWindowless || h == kHandoverSwap) { // (its first frame drawn: the frame before this one)
                // (a swap: the cloak off now, the window put right under his: his covers it, and the screen takes its frames as any
                // window's (a cloaked window's presents were held: shown, its queued black played out, 4 frames in the 12-09 capture))
                if (HWND his = reinterpret_cast<HWND>(c.win_handle); h == kHandoverSwap && !settings.headless && his != nullptr && !SplitMutated("hide_first")) {
                    SetWindowPos(owner_hwnd, his, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    BOOL off = FALSE;
                    DwmCall("DwmSetWindowAttribute", owner_hwnd, kDwmCloak, &off, sizeof off);
                    SplitLog("split-h: window under his (the cloak off: his covers it)\n");
                }
                c.handover_ns[kHandoverReady].store(NowNs());
                c.handover.store(h == kHandoverWindowless ? kHandoverHidden : kHandoverReady);
                h = c.handover.load();
            }
            if (h == kHandoverHidden) {
                if (uncover_ns.load() == 0) { // (no window of view 0's under it: view 0 windowless, or hidden first: the twin)
                    uncover_ns.store(NowNs());
                    if (!settings.headless) {
                        BOOL off = FALSE;
                        DwmCall("DwmSetWindowAttribute", owner_hwnd, kDwmCloak, &off, sizeof off);
                        SetWindowPos(owner_hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    }
                }
                if (!settings.headless) {
                    SetForegroundWindow(owner_hwnd);
                }
                if (covering.t.joinable()) {
                    covering.t.join();
                }
                shown = true;
                c.owner_shown.store(1);
                c.handover_ns[kHandoverDone].store(NowNs());
                c.handover.store(kHandoverDone);
                pw_from_shown = true; // (coop-handoverflash: the split-hp seconds from the window shown; its first frame, drawn cloaked, is not one the player saw)
                const std::int64_t hidden_ns = c.handover_ns[kHandoverHidden].load();
                const std::int64_t detached_ns = c.handover_ns[kHandoverDetached].load();
                if (swap) {
                    SplitLog("split-h: hand-over: his window hidden %.3f ms after this one was shown over it (%s); his last frame to this one's first shown %.3f ms\n",
                             static_cast<double>(hidden_ns - uncover_ns.load()) / 1e6,
                             settings.headless ? "headless" : !over_his.load() ? "NOT over his" : covered_ok ? "the screen composed it first" : "the screen's composition not confirmed",
                             detached_ns != 0 ? static_cast<double>(uncover_ns.load() - detached_ns) / 1e6 : -1.0);
                } else {
                    SplitLog("split-h: window shown (view 0 has none)\n");
                }
                if (capture) {
                    capture->Mark("hidden", hidden_ns), capture->Mark("shown", uncover_ns.load()), capture->Mark("detached", detached_ns);
                    capture->StopAfter(NowNs() + 4000000000ll);  // 4 s: the window's first 3 perf lines (split-hp) come before its summary
                }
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
            last_clock_tick = clock_tick;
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
            // (DC_SPLIT_TEST_TAKE_EVERY=N, test hook: a pane's frame taken on every Nth window frame alone, as a pane slower than the window)
            static const int take_every = std::max(1, EnvInt("DC_SPLIT_TEST_TAKE_EVERY", 1));
            if (!(SplitMutated("stale") && frames % 2 == 0) && frames % static_cast<std::uint64_t>(take_every) == 0 &&
                s.ring->BeginRead(v, o.composed_seq, tag, pixels)) {
                const auto start = Clock::now();
                V(v).taken.store(tag.seq); // (read, shown or not: its view publishes the frame it holds next, coop-pt3-split4fps)
                if ((tag.width != o.tex_w || tag.height != o.tex_h) && !o.size_said) {
                    o.size_said = true;
                    SplitLog("split-h: view %d's frame is %ux%u, its pane's texture %ux%u: left out until they agree\n", v, tag.width, tag.height,
                             o.tex_w, o.tex_h);
                }
                if (tag.width == o.tex_w && tag.height == o.tex_h) {
                    o.lit = LitPerMille(pixels, tag.width, tag.height);
                    V(v).pixel_lit.store(o.lit);
                    if (o.tile_on) { // the view's frame kept, the layer's piece laid over it (premultiplied: piece + frame x (1 - a))
                        o.frame.assign(pixels, pixels + static_cast<std::size_t>(tag.width) * tag.height * 4);
                        o.frame_seq = tag.seq;
                        pixels = ComposeTile(o, tag.width);
                    }
                    gfx::UpdateTextureNow(o.texture, 0, 0, 0, tag.width, tag.height, pixels);
                    fresh = true;
                    o.composed_seq = tag.seq;
                    o.composed = tag;
                    if (tag.look != 0) { // coop-p2camjump (test hook): the window's take of a pane frame in an opening (coop-p2camstart: as its publisher saw it; the owner has none)
                        std::fprintf(stderr, "pane-shown: v %d seq %u tick %lld window frame %llu present tick %lld age %.2f ms\n", v, tag.seq,
                                     static_cast<long long>(tag.tick), static_cast<unsigned long long>(frames), static_cast<long long>(NetplayLinkTick()),
                                     static_cast<double>(now_ns - tag.published_ns) / 1e6);
                    }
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
            // coop-p2camstart (Jep's v0.4 split playtest 12-10, a camera jump at an Atla's start: a candidate): `frame` is kept only while a
            // piece is on, so a piece that came on a window frame with no new pane frame was laid over the frame of the last piece, which
            // could be minutes old: one frame of an old picture under the box. The frame shown (o.composed_seq) is still the ring's latest
            // then (no newer one came): read again from there, and laid over that. A newer one there (it came since): this piece goes
            // with it next frame, nothing laid over an old one. DC_SPLIT_MUTATE=tile_stale_frame (twin): laid over `frame` as it is, as before.
            const auto composed_again = [&](std::vector<std::uint8_t> &into) {
                SplitFrameTag       again;
                const std::uint8_t *px = nullptr;
                bool                read = false;
                if (s.ring->BeginRead(v, 0, again, px)) { // (seq 0 is none: the latest, whatever it is)
                    read = again.seq == o.composed_seq && again.width == o.tex_w && again.height == o.tex_h;
                    if (read) {
                        into.assign(px, px + static_cast<std::size_t>(o.tex_w) * o.tex_h * 4);
                    }
                    s.ring->EndRead(v);
                }
                return read;
            };
            if (tile_new && !fresh && o.composed_seq != 0 && o.frame_seq != o.composed_seq && !SplitMutated("tile_stale_frame") && composed_again(o.frame)) {
                o.frame_seq = o.composed_seq;
            }
            if (tile_new && !fresh && !o.frame.empty() && o.tex_w * o.tex_h * 4 == o.frame.size() &&
                (o.frame_seq == o.composed_seq || SplitMutated("tile_stale_frame"))) { // a new piece over the same frame
                const std::uint8_t *over = o.tile_on ? ComposeTile(o, o.tex_w) : o.frame.data();
                gfx::UpdateTextureNow(o.texture, 0, 0, 0, o.tex_w, o.tex_h, over);
                if (Verify()) { // (the window's check: the frame shown with the piece as it is now laid over it, read again from the ring)
                    std::vector<std::uint8_t> kept;
                    std::vector<std::uint8_t> truth;
                    if (composed_again(truth)) {
                        kept.swap(o.frame);
                        o.frame.swap(truth);
                        const std::uint8_t *want = o.tile_on ? ComposeTile(o, o.tex_w) : o.frame.data();
                        const SplitRect     sub = Uncovered(r, pixel_w, pixel_h);
                        o.src_hash = HashRgb(want, o.tex_w, 0, 0, o.tex_w, o.tex_h);
                        o.src_sub = HashRgb(want, o.tex_w, 0, 0, static_cast<std::uint32_t>(sub.w), static_cast<std::uint32_t>(sub.h));
                        o.frame.swap(kept);
                        if (o.tile_on) {
                            ComposeTile(o, o.tex_w); // (o.laid back to what was uploaded)
                        }
                    } else if (o.frame_seq == o.composed_seq) { // (a newer one in the ring already: `frame` is the frame shown, as taken)
                        const SplitRect sub = Uncovered(r, pixel_w, pixel_h);
                        o.src_hash = HashRgb(over, o.tex_w, 0, 0, o.tex_w, o.tex_h);
                        o.src_sub = HashRgb(over, o.tex_w, 0, 0, static_cast<std::uint32_t>(sub.w), static_cast<std::uint32_t>(sub.h));
                    }
                    SplitLog("split-hs: f %llu v %d top layer %s laid over seq %u, the frame shown seq %u\n", static_cast<unsigned long long>(frames), v,
                             o.tile_on ? "over" : "gone", o.frame_seq, o.composed_seq);
                }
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
        auto fill = [&](int x, int y, int w, int h, std::uint8_t grey, std::uint8_t alpha = 0x80) {
            std::vector<gfx::Vertex2D> q = {vertex(x, y, 0, 0), vertex(x + w, y, 0, 0), vertex(x + w, y + h, 0, 0), vertex(x, y + h, 0, 0)};
            for (gfx::Vertex2D &vx : q) {
                vx.color[0] = vx.color[1] = vx.color[2] = grey;
                vx.color[3] = alpha;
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
            o.unseen_at = o.unseen_before >= 0 && o.unseen_at == 0 ? frames : o.unseen_at;
            if (o.unseen_before >= 0 && o.composed_seq != 0 &&
                (SplitMutated("pane_back_by_tick") ? static_cast<std::int64_t>(o.composed.tick) : o.composed.shown_ns) >= o.unseen_before) {
                o.unseen_before = -1; // (its view's frame of now: shown)
                SplitLog("split-h: f %llu pane %d shows its view's frame of now (tick %lld): black %llu frames\n", static_cast<unsigned long long>(frames), v,
                         static_cast<long long>(o.composed.tick), static_cast<unsigned long long>(frames - o.unseen_at));
            }
            if ((o.gone && v == 0 && host_exited) || first_black || o.unseen_before >= 0) {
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
        if (dip > 0) { // coop-splitscene: the dip to black over the whole window
            fill(0, 0, pixel_w, pixel_h, 0, static_cast<std::uint8_t>(std::min(dip, 128)));
        }
        gfx::DisplayListRef list = gfx::EndRecording();
        const std::int64_t  present_ns = NowNs();
        // coop-handoverflash: through a swap, nothing presented till pane 0's frame is here (drawn all the same: the first frame warms
        // the draw): a cloaked window's presents are held and played out when it shows (the 12-09 capture's 2-4 black frames after it
        // went over his), so its first present is his picture; the present's wait a display period's sleep meanwhile.
        const bool          present_now = settings.headless || !swap || shown || uncover_ns.load() != 0 || views[0].composed_seq != 0 ||
                                 SplitMutated("hide_first");
        const bool          presented = list && gfx::RenderList(*list, 1.0f, {.present = present_now, .host = true}) && present_now;
        if (!present_now) {
            std::this_thread::sleep_for(std::chrono::duration<double>(period));
        }
        // coop-handoverflash: view 0 draws its pane offscreen now, his window up with his last frame over this one: once pane 0's frame
        // is presented here, on a thread (the window's frames go on): a DWM flush (that present on the screen's side, under his), this
        // window raised over his and given the foreground (view 0 allowed it), two more flushes (the screen composed it so), Covered.
        // A second with no frame of pane 0's: raised as it is.
        if (!shown && !raising && c.handover.load() == kHandoverDetached &&
            (views[0].composed_seq != 0 || static_cast<double>(NowNs() - c.handover_ns[kHandoverDetached].load()) / 1e6 > 1000.0)) {
            raising = true;
            SplitLog("split-h: f %llu pane 0's frame %s: this window goes over view 0's\n", static_cast<unsigned long long>(frames),
                     views[0].composed_seq != 0 ? "presented" : "NOT YET (1 s)");
            if (settings.headless) {
                uncover_ns.store(NowNs());
                c.owner_shown.store(1);
                c.handover_ns[kHandoverCovered].store(NowNs());
                c.handover.store(kHandoverCovered);
            } else {
                covering.t = std::thread([&c, &covered_ok, &over_his, &uncover_ns, owner_hwnd] {
                    DwmCall("DwmFlush", nullptr, 0, nullptr, 0);
                    // SDL keeps a focused fullscreen window in the topmost band: this one goes into his band, or HWND_TOP stops under it.
                    const bool his_topmost = (GetWindowLongPtrW(reinterpret_cast<HWND>(c.win_handle), GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
                    SetWindowPos(owner_hwnd, his_topmost ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    // Raising alone is not enough: with neither window in the foreground (another one has it) Windows takes the raise and
                    // leaves this one under his. Putting his directly under this one always holds (a window may always go down).
                    const BOOL placed = SetWindowPos(reinterpret_cast<HWND>(c.win_handle), owner_hwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    const DWORD place_error = placed ? 0 : GetLastError();
                    const BOOL fore = SetForegroundWindow(owner_hwnd);
                    uncover_ns.store(NowNs());
                    c.owner_shown.store(1);
                    bool over = false;
                    int above = 0;
                    for (HWND w = GetWindow(reinterpret_cast<HWND>(c.win_handle), GW_HWNDPREV); w != nullptr && !over; w = GetWindow(w, GW_HWNDPREV)) {
                        over = w == owner_hwnd, ++above;
                    }
                    over_his.store(over);
                    const bool own_topmost = (GetWindowLongPtrW(owner_hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
                    SplitLog("split-h: raised: his put under this one %d (error %lu), foreground asked %d, now %s; his topmost %d, this one's %d; over his %d (%d windows above his)\n",
                             placed, place_error, fore, GetForegroundWindow() == owner_hwnd ? "this one" : GetForegroundWindow() == reinterpret_cast<HWND>(c.win_handle) ? "his" : "another",
                             his_topmost, own_topmost, over, above);
                    covered_ok.store(SUCCEEDED(DwmCall("DwmFlush", nullptr, 0, nullptr, 0)) && SUCCEEDED(DwmCall("DwmFlush", nullptr, 0, nullptr, 0)));
                    c.handover_ns[kHandoverCovered].store(NowNs());
                    c.handover.store(kHandoverCovered);
                });
            }
        }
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
        // (coop-handoverflash: view 0's window under this one, through the hand-over, is not one the player sees)
        int intent = shown || c.owner_shown.load() != 0 ? 1 : 0;
        for (int v = 0; v < panes_n; v++) {
            if (!views[v].gone && views[v].pid != 0 && V(v).shown.load() != 0 && !(v == 0 && c.owner_shown.load() != 0)) {
                intent++;
            }
        }
        const std::int64_t trace_ns = NowNs();
        // (real: the watch's newest count, at most 100 ms old. DC_SPLIT_MUTATE=frame_walks (twin): the frame walks the desktop
        // itself, as before)
        real_windows.SetPids(pids);
        // (coop-walkinnojoin: and what the frame showed: its shown panes' lit share, per mille, the window's dip (of 128), the view across
        // the window (-1 the panes), and the interval since the last frame: a story scene's changes of shape read frame by frame)
        int shown_lit = 0;
        for (int v = 0; v < panes_n; v++) {
            shown_lit = panes[v].w > 0 && views[v].unseen_before < 0 ? std::max(shown_lit, views[v].lit) : shown_lit; // (a pane drawn black: none)
        }
        if (frame_trace) SplitLog("split-hf: f %llu ct %lld pos %.4f presented %d shown %d windows %d real %d alive %d lit %d dip %d across %d ms %.1f\n",
                     static_cast<unsigned long long>(frames), static_cast<long long>(clock_tick), position, presented ? 1 : 0,
                     shown ? 1 : 0, intent, SplitMutated("frame_walks") ? RealWindowsShown(pids) : real_windows.Newest(), alive, shown_lit, dip,
                     solo, frame_ms);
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
                        SplitLog("split-hv: f %llu v %d seq %u hash %016llx shown %s (%dx%d of %dx%d) lit %d\n",
                                     static_cast<unsigned long long>(frames), v, views[v].composed_seq,
                                     static_cast<unsigned long long>(views[v].src_hash), shown == views[v].src_sub ? "equal" : "DIFFERENT",
                                     sub.w, sub.h, r.w, r.h, views[v].lit); // (coop-p2blackpane: its frame's lit share, per mille)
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
    // coop-cutjoinalign (Jep's 12-10 playtest: the Cave Key's box cut off at the window's bottom, its scene across the window): a pane its
    // ring slot could not hold draws at a smaller size (SetPane: 2560x1440 as 1960x1102), shown scaled to the pane; its piece of the layer is
    // drawn at that size, so the window and the pane's place in it are scaled alike (else the layer laid out on the whole window's pixels
    // lands 1.3x too big from the top left, its bottom off the frame). DC_SPLIT_MUTATE=span_unscaled (twin): the window's own pixels, as before.
    const bool scaled = b.pane_full_w > b.pane_w && b.pane_full_h > 0 && !SplitMutated("span_unscaled");
    const auto scale = [&](int n, std::uint32_t part, std::uint32_t full) {
        return scaled ? static_cast<int>((static_cast<std::int64_t>(n) * part + full / 2) / full) : n;
    };
    options.ui_window_w = scale(window_w, b.pane_w, b.pane_full_w);
    options.ui_window_h = scale(window_h, b.pane_h, b.pane_full_h);
    options.ui_window_x = scale(b.pane_x, b.pane_w, b.pane_full_w);
    options.ui_window_y = scale(b.pane_y, b.pane_h, b.pane_full_h);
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
    // (DC_SPLIT_TEST_SPAN_BLINK=N, test hook: the layer left out on every other N ticks, so it comes and goes over the panes)
    static const int blink = EnvInt("DC_SPLIT_TEST_SPAN_BLINK", 0);
    const bool on = chosen.list && chosen.span && !(blink > 0 && (chosen.tick / blink) % 2 == 1);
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
    return SplitSameScreen(coop::PlayerFromWire(player)); // (nobody, 0 or past 6, is on no screen: as the int's own test said)
}

bool SplitSameScreen(coop::MaybePlayer player) {
#if defined(_WIN32)
    if (!SplitView() || !player.has() || SplitMutated("trackers_for_pane_mates")) { // (the twin: nobody counts as on the same screen)
        return false;
    }
    const int views = static_cast<int>(std::clamp<std::uint32_t>(C().views.load(), 1, kSplitMaxViews));
    for (int v = 0; v < views; v++) {
        // (a view's player: the split session's shared number, its wire)
        if (V(v).provider_pid.load() != 0 && coop::PlayerFromWire(static_cast<int>(V(v).player.load())) == player) {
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
    COOP_LOCAL_FN(own) static bool                                  played = false; // (from: view 0's play past its last load's card)
    if (!SplitView() || S().view != 0 || SplitMutated("first_load_card_lifts") || dc::game::end_flag == 0 ||
        (dc::game::mode != 2 && dc::game::mode != 3)) {
        // coop-newgamelink (Jep's 12-10 new game: "held 17133 ms past its load" was timed from the hold's start at the title, over the
        // opening's card, the opening and the town's card, every one single player's too): a card or another mode in between starts it again
        played = false;
        return false;
    }
    if (C().first_load.load() != 0) {
        if (!held) {
            held = true;
            SplitLog("split: view 0's area card held over its first play: a pane's game still loading, link tick %lld\n", static_cast<long long>(NetplayLinkTick()));
        }
        if (!played) {
            played = true;
            from = std::chrono::steady_clock::now();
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
    NetplayResyncHeldFrameEnd(); // coop-resyncspread: a frame a resync's transfer held: its area card (no mode loop ran)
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
