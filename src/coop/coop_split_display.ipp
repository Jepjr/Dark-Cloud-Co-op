// coop_split.cpp's part: the PC's display. Included by coop_split.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-redsB: for the one row that reads the screen itself (test_split's real hand-over, coop_split_owner.ipp's ScreenCapture): PC-02's
// display slept through its runs, so the capture saw nothing. The display's state as Windows says it, and the test hook that wakes it.
#if defined(_WIN32)
namespace {

// The session's desktop is another than Default: locked (or a prompt's).
bool TestDesktopLocked() {
    wchar_t name[64] = {};
    HDESK   desk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (desk != nullptr) {
        GetUserObjectInformationW(desk, UOI_NAME, name, sizeof name - sizeof name[0], nullptr);
        CloseDesktop(desk);
    }
    return desk == nullptr || lstrcmpiW(name, L"Default") != 0;
}

// The display's power state the moment it is asked for (GUID_CONSOLE_DISPLAY_STATE's first word): 0 off, 1 on, 2 dimmed, -1 not said.
int TestDisplayPower() {
    struct Asked {
        ULONG(CALLBACK *callback)(PVOID, ULONG, PVOID);
        PVOID context;
    };
    using Register = DWORD(WINAPI *)(LPCGUID, DWORD, HANDLE, PVOID *);
    using Unregister = DWORD(WINAPI *)(PVOID);
    static const GUID kDisplay = {0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};
    std::atomic<int>  state{-1}; // (no call back once unregistered)
    HMODULE           power = LoadLibraryW(L"powrprof.dll");
    auto  ask = power != nullptr ? reinterpret_cast<Register>(reinterpret_cast<void *>(GetProcAddress(power, "PowerSettingRegisterNotification"))) : nullptr;
    auto  end = power != nullptr ? reinterpret_cast<Unregister>(reinterpret_cast<void *>(GetProcAddress(power, "PowerSettingUnregisterNotification"))) : nullptr;
    Asked asked{[](PVOID context, ULONG, PVOID setting) -> ULONG {
                    static_cast<std::atomic<int> *>(context)->store(static_cast<const POWERBROADCAST_SETTING *>(setting)->Data[0]);
                    return 0;
                },
                &state};
    PVOID handle = nullptr;
    if (ask != nullptr && end != nullptr && ask(&kDisplay, 2 /* DEVICE_NOTIFY_CALLBACK */, &asked, &handle) == ERROR_SUCCESS) {
        for (int i = 0; i < 100 && state < 0; i++) {
            Sleep(5);
        }
        end(handle);
    }
    return state;
}

const char *TestDisplayState() {
    if (TestDesktopLocked()) {
        return "the session is locked, or its desktop another's";
    }
    switch (TestDisplayPower()) {
    case 0: return "the session is not locked, its display is off";
    case 1: return "the session is not locked, its display is on";
    case 2: return "the session is not locked, its display is dimmed";
    default: return "the session is not locked, its display's state unknown";
    }
}

// Test hook DC_SPLIT_TEST_WAKE_DISPLAY=<computer name>: on the PC of that name alone, and never in a headless copy, the display is woken as
// this copy starts and kept on till its process ends (Windows drops the request with the thread; no power setting is changed). The wake:
// SetThreadExecutionState keeps a lit display lit but does not light a dark one, so a mouse move of no distance, then one of a pixel and
// back. True once it has been on for 2 s (a display that wakes may set its mode again), or without the hook. False for good where refused
// or where it will not come on: the hand-over is then not tried, and the row fails by that line's words.
bool TestDisplayLit(bool headless) {
    static const char *const pc = Env("DC_SPLIT_TEST_WAKE_DISPLAY");
    if (pc == nullptr) {
        return true;
    }
    COOP_LOCAL_FN(test) static std::atomic<bool> lit{false};
    COOP_LOCAL_FN(test) static bool started = false;
    if (std::exchange(started, true)) {
        return lit;
    }
    char  here[MAX_COMPUTERNAME_LENGTH + 1] = "";
    DWORD size = sizeof here;
    if (headless || GetComputerNameA(here, &size) == 0 || lstrcmpiA(here, pc) != 0) {
        SplitLog("split-hd: display not woken: refused, %s\n", headless ? "a headless copy" : "this is not the PC the test named");
        return false;
    }
    std::thread([] {
        const auto start = Clock::now();
        const auto ms = [&] { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); };
        SplitLog("split-hd: display before the wake: %s\n", TestDisplayState());
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
        const auto move = [](LONG dx) {
            INPUT in{};
            in.type = INPUT_MOUSE, in.mi.dx = dx, in.mi.dwFlags = MOUSEEVENTF_MOVE;
            SendInput(1, &in, sizeof in);
        };
        double on_since = -1.0;
        for (int i = 0; ms() < 12000.0; i++) {
            const bool on = !TestDesktopLocked() && TestDisplayPower() == 1;
            on_since = !on ? -1.0 : on_since < 0.0 ? ms() : on_since;
            if (on && ms() - on_since >= 2000.0) {
                break;
            }
            if (!on && i % 10 == 0) { // (once a second)
                if (i == 0) {
                    move(0);
                } else {
                    move(1), move(-1);
                }
            }
            Sleep(100);
        }
        if (on_since < 0.0 || ms() - on_since < 2000.0) {
            SetThreadExecutionState(ES_CONTINUOUS);
            SplitLog("split-hd: display not woken in %.0f ms: %s\n", ms(), TestDisplayState());
            return;
        }
        SplitLog("split-hd: display on, from %.0f ms after the wake\n", on_since);
        lit = true;
        for (;;) {
            Sleep(INFINITE);
        }
    }).detach();
    return false;
}

} // namespace
#endif
