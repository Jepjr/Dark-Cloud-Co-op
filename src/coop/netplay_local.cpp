// Parse JSON before including game headers, which define single-letter macros.
#include "coop/game_ns.hpp"
#include <nlohmann/json.hpp>

#include "coop/netplay_local.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "app/gameloop.hpp"       // coop-pt6c-dunfade: GameFastLoad
#include "coop/netplay_test.hpp" // coop-p2config: NetplayMutated
#include "platform/paths.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

namespace {

// coop-rehost: the windows this copy started, each with its process handle kept open (so its id is never another
// process's by then), for NetplayLocalCloseWindows.
struct Window {
    unsigned long pid = 0;
    void         *process = nullptr;
};
std::vector<Window> g_windows;
COOP_LOCAL(g_windows, "this copy's local seats and handed windows (before the link: each copy's own)");

// Player 2's own keys: her window and its title, her controller and her copy's link settings (the Local spawn sets the link).
bool OwnKey(const std::string &section, const std::string &key) {
    if (section == "game") {
        return key == "window_title" || key == "coop" || key.rfind("netplay", 0) == 0;
    }
    return key == "fullscreen" || key == "width" || key == "height" || key == "window_left" || key == "window_top";
}

// A seat's folder: local-pN under this copy's save folder, N the seat's player (Local's plain copy: player 2). coop-panefolders (Jep's
// v0.3 playtest, 11-23: his split screen of three ran seat 3's pane in local-p2 beside seat 2's, both copies writing one log, one config
// and one diag file): each seat's copy its own. (A seat window's saves are its profile's, in the seats' shared folder whichever seat it
// takes: netplay_slots.cpp.) DC_NETPLAY_MUTATE=seats_share_p2 (twin): every seat's copy in local-p2, as before.
// Its config is made from this one's (the this-PC script's
// settings: a window of 960x720 on the right, coop on, its own title). coop-p2config (Jep's 2026-10-28 run: the aerial map
// on for player 1 and off for player 2): on every Local start, player 1's game and display options (config "game" and
// "video") are copied again over hers, so a choice he made since her folder was first made reaches her too; her own keys
// (OwnKey) and her other sections (input, audio) stay hers. His config is only read. DC_NETPLAY_MUTATE=local_config_once
// (twin): made once and never again, as before.
std::filesystem::path PrepareFolder(int player) {
    const std::filesystem::path folder = PathsSaveRoot() / ("local-p" + std::to_string(player));
    const std::filesystem::path config = folder / "config.json";
    const bool                  fresh = !std::filesystem::exists(config);
    std::error_code             error;

    std::filesystem::create_directories(folder, error);
    if (!fresh && NetplayMutated("local_config_once")) {
        return folder;
    }

    auto read = [](const std::filesystem::path &path) {
        std::ifstream  in(path);
        nlohmann::json root = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json::object();

        return root.is_discarded() || !root.is_object() ? nlohmann::json::object() : root;
    };
    const nlohmann::json his = read(PathsSaveRoot() / "config.json");
    nlohmann::json       root = fresh ? his : read(config);
    int                  copied = 0;

    if (fresh) {
        root["game"]["window_title"] = "Dark Cloud - Local player " + std::to_string(player);
        root["game"]["coop"] = true;
        root["video"]["fullscreen"] = false;
        root["video"]["width"] = 960;
        root["video"]["height"] = 720;
        root["video"]["window_left"] = 960;
        root["video"]["window_top"] = 120;
    } else {
        for (const char *section : {"game", "video"}) {
            if (!his.contains(section) || !his[section].is_object()) {
                continue;
            }
            for (const auto &[key, value] : his[section].items()) {
                if (!OwnKey(section, key) && (!root[section].contains(key) || root[section][key] != value)) {
                    root[section][key] = value;
                    copied++;
                }
            }
        }
    }
    std::ofstream(config) << root.dump(2);
    std::fprintf(stderr, "netplay-local: player %d's config %s (%d of player 1's game and display options changed)\n", player,
                 fresh ?"made from player 1's" : "takes player 1's game and display options", copied);
    return folder;
}

// coop-lobby: the copy started for a lobby's seat (NetplayLocalSpawnToLobby), -1 the plain Local one; the controller and
// identity a lobby's start hands a copy (NetplayLocalSpawnHanded), -1 and 0 none.
int           g_lobby_seat = -1;
COOP_LOCAL(g_lobby_seat, "this copy's local seats and handed windows (before the link: each copy's own)");
int           g_handed_seat = -1; // (coop-panefolders: the handed copy's seat, 0 up)
COOP_LOCAL(g_handed_seat, "this copy's local seats and handed windows (before the link: each copy's own)");
int           g_handed_pad = -1;
COOP_LOCAL(g_handed_pad, "this copy's local seats and handed windows (before the link: each copy's own)");
std::uint64_t g_handed_id = 0;
COOP_LOCAL(g_handed_id, "this copy's local seats and handed windows (before the link: each copy's own)");
} // namespace

unsigned long NetplayLocalSpawnToLobby(int player1_pad, int seat, char *why, unsigned long why_size) {
    g_lobby_seat = seat;
    const unsigned long pid = NetplayLocalSpawn(player1_pad, why, why_size);

    g_lobby_seat = -1;
    return pid;
}

unsigned long NetplayLocalSpawnHanded(int player1_pad, int seat, int pad, std::uint64_t identity, char *why, unsigned long why_size) {
    g_handed_seat = seat;
    g_handed_pad = pad;
    g_handed_id = identity;
    const unsigned long pid = NetplayLocalSpawn(player1_pad, why, why_size);

    g_handed_seat = -1;
    g_handed_pad = -1;
    g_handed_id = 0;
    return pid;
}

bool g_window_pc = false; // coop-v03pt2-g13d: the copy started is a Multiwindow pick's window, a PC of its own (NetplayLocalSpawnWindowPc)
COOP_LOCAL(g_window_pc, "this copy's spawn of its seats' copies (a parameter of the spawn, never state)");

unsigned long NetplayLocalSpawnWindowPc(int player1_pad, int pad, std::uint64_t identity, char *why, unsigned long why_size) {
    g_window_pc = true;
    g_handed_pad = pad;
    g_handed_id = identity; // (its own player id: a copy's config is made from player 1's, his id in it)
    const unsigned long pid = NetplayLocalSpawn(player1_pad, why, why_size);

    g_window_pc = false;
    g_handed_pad = -1;
    g_handed_id = 0;
    return pid;
}

unsigned long NetplayLocalSpawn(int player1_pad, char *why, unsigned long why_size) {
#if defined(_WIN32)
    wchar_t exe[1024];

    if (GetModuleFileNameW(nullptr, exe, 1024) == 0) {
        std::snprintf(why, why_size, "cannot find this game's exe");
        return 0;
    }

    // (the seat's player: a handed seat's or a lobby seat's, 0 up; Local's plain copy player 2)
    const int                   seat_index = g_handed_seat >= 0 ? g_handed_seat : g_lobby_seat;
    // (a Multiwindow pick's window: a folder of its own by its controller, local-p11.. : its seat is its own lobby's to give)
    const int                   player = g_window_pc ? 11 + g_handed_pad : seat_index >= 1 && !NetplayMutated("seats_share_p2") ? seat_index + 1 : 2;
    const std::filesystem::path folder = PrepareFolder(player);
    std::fprintf(stderr, "netplay: local: player %d's copy saves in %s\n", player, folder.filename().string().c_str());
    std::wstring line = L"\"" + std::wstring(exe) + L"\" --data \"" + PathsDataRoot().wstring() + L"\" --save \"" + folder.wstring() + L"\"";
    // Straight into a town, no logos or title (the host's state then brings it to the host's place, its debug mode too).
    // coop-lobby: a lobby's copy to the title instead, where its join opens the host's lobby on its own window.
    // coop-p2toan (Jep's LAN pack 7 playtest, 2026-11-02: her window reached Norune before his, on an empty save of its own;
    // her menu there was Toan's with nothing in it, and once he linked, her walk there had made her the stayer: her blank
    // world went over his loaded save as the merge's state set, both bags empty): a lobby's handed copy to the title too. Its
    // join waits there, as a friend's copy does, and the host's state (his save, the lobby's picks, both profiles' bags)
    // brings it into his town as player 2. No world of her own exists before his. DC_NETPLAY_MUTATE=p2_blank_town (twin):
    // straight into a town, as before.
    const bool handed_waits = g_handed_pad >= 0 && !NetplayMutated("p2_blank_town");

    line += g_lobby_seat >= 0 || handed_waits ? L" --jump title" : L" --jump edit:0";
    // coop-pt6c-dunfade (Jep's playtest 6c, 12-03: on one PC's split screen her pane "blinked black and showed a square for a frame or
    // two" as she went into the cave): every copy started here had --fast-load, a test hook that cuts a load's area card to 8 ticks
    // (nowload's "short (--fast-load)"), so each own load of players 2-6 flashed its card for 131 ms where player 1's showed the
    // card his settings plan (6.6 s). A seat's copy loads as player 1's does: --fast-load only when this copy has it (a test's).
    // DC_NETPLAY_MUTATE=local_fast_load (twin): every seat's copy with --fast-load, as before.
    if (dc::app::GameFastLoad() || NetplayMutated("local_fast_load")) {
        line += L" --fast-load";
    }

    if (const char *extra = std::getenv("DC_NETPLAY_LOCAL_ARGS")) {
        line += L" " + std::filesystem::path(extra).wstring();
    }

    // Player 2's settings, for the child only: this copy's environment is put back right after.
    struct Var {
        const char *name;
        const char *value;
        std::string was;
        bool        had;
    } vars[] = {
        {"DC_NETPLAY",           "3",         {}, false},
        {"DC_NETPLAY_TEST_JOIN", NetplayLocalJoinAddress(), {}, false}, // (coop-sixseats: a joining PC's seats join its host)
        {"DC_NETPLAY_LOCAL_CLAIM", nullptr,    {}, false},
        {"DC_NETPLAY_LOCAL_ARGS", nullptr,    {}, false},
        {"DC_LOBBY_SEAT",        nullptr,     {}, false},
        {"DC_NETPLAY_LOCAL_PAD", nullptr,     {}, false},
        {"DC_NETPLAY_PLAYER_ID", nullptr,     {}, false},
        {"DC_NETPLAY_LOCAL_PAD_DEVICE", nullptr, {}, false},
        {"DC_NETPLAY_LOCAL_CLAIM_DEVICE", nullptr, {}, false},
        // coop-fx51e: the title's test pick (front-local-seed's Local > Continue) is player 1's alone: in hers it picked Local
        // again and took her controller for a player 1.
        {"DC_TITLE_MP_TEST_HOST", nullptr, {}, false},
        {"DC_LOBBY_WINDOW_PC", nullptr, {}, false}, // (coop-v03pt2-g13d: a Multiwindow pick's window, a PC of its own)
    };

    const std::string claim = std::to_string(player1_pad);
    const std::string seat = std::to_string(g_lobby_seat);
    const std::string handed = std::to_string(g_handed_pad);
    char              id[17] = "";

    std::snprintf(id, sizeof id, "%016llx", (unsigned long long) g_handed_id);
    vars[2].value = claim.c_str();
    vars[4].value = g_lobby_seat >= 0 ? seat.c_str() : nullptr;
    vars[5].value = g_handed_pad >= 0 ? handed.c_str() : nullptr;
    vars[6].value = g_handed_id != 0 ? id : nullptr;
    // The controllers by their devices too (this copy's numbers can be other ones in hers: two of one make).
    const std::string handed_device = g_handed_pad >= 0 ? NetplayPadDevice(g_handed_pad) : std::string();
    const std::string claim_device = NetplayPadDevice(player1_pad);

    vars[7].value = !handed_device.empty() ? handed_device.c_str() : nullptr;
    vars[8].value = !claim_device.empty() ? claim_device.c_str() : nullptr;
    // (coop-v03pt2-g13e: named under this copy's own PC's name, so a joining PC's windows are its own: never another PC's window's)
    const char       *own_pc = std::getenv("DC_LOBBY_WINDOW_PC") != nullptr ? std::getenv("DC_LOBBY_WINDOW_PC") : std::getenv("DC_LOBBY_TEST_PC");
    const std::string window_pc = (own_pc != nullptr ? std::string(own_pc) + "_" : std::string()) + "w" + std::to_string(g_handed_pad + 1);
    vars[10].value = g_window_pc ? window_pc.c_str() : nullptr;
    std::fprintf(stderr, "netplay: local: player 2's copy gets controller %d (%s), player 1 keeps controller %d (%s)\n", g_handed_pad + 1,
                 handed_device.empty() ? "no device name" : handed_device.c_str(), player1_pad + 1, claim_device.empty() ? "no device name" : claim_device.c_str());
    // Test hook DC_NETPLAY_LOCAL_CHILD_ENV="K=V;K=V": more variables for player 2's copy alone (its virtual pads).
    std::vector<std::pair<std::string, std::string>> extra;
    // coop-p3join test hook: DC_NETPLAY_LOCAL_CHILD_ENV_PAD<n>="K=V;K=V" more for the copy handed controller n (1 up) alone, after the shared
    // list (seat 2's first copy quits; the next controller's copy, given that seat again, plays on).
    const std::string pad_key = g_handed_pad >= 0 ? "DC_NETPLAY_LOCAL_CHILD_ENV_PAD" + std::to_string(g_handed_pad + 1) : std::string();
    std::string       lists;
    if (const char *more = std::getenv("DC_NETPLAY_LOCAL_CHILD_ENV")) {
        lists = more;
    }
    if (const char *own = !pad_key.empty() ? std::getenv(pad_key.c_str()) : nullptr) {
        lists += lists.empty() ? own : ";" + std::string(own);
        std::fprintf(stderr, "netplay: local: test: %s for the copy on controller %d\n", pad_key.c_str(), g_handed_pad + 1);
    }
    if (!lists.empty()) {
        std::string list = lists;
        std::size_t at = 0;

        while (at < list.size()) {
            std::size_t end = list.find(';', at);
            std::string item = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
            std::size_t eq = item.find('=');

            if (eq != std::string::npos) {
                extra.emplace_back(item.substr(0, eq), item.substr(eq + 1));
            }
            at = end == std::string::npos ? list.size() : end + 1;
        }
    }
    std::vector<std::pair<std::string, std::string>> extra_was;
    for (auto &[key, value] : extra) {
        const char *now = std::getenv(key.c_str());

        extra_was.emplace_back(key, now != nullptr ? now : std::string("\x01"));
        SetEnvironmentVariableA(key.c_str(), value.c_str());
    }

    for (Var &var : vars) {
        const char *now = std::getenv(var.name);

        var.had = now != nullptr;
        var.was = now != nullptr ? now : "";
        SetEnvironmentVariableA(var.name, var.value);
    }

    STARTUPINFOW        start{};
    PROCESS_INFORMATION process{};

    start.cb = sizeof start;
    start.dwFlags = STARTF_USESHOWWINDOW;
    start.wShowWindow = SW_SHOWNOACTIVATE; // no focus taken from player 1's window

    // The log beside its saves, as the launchers keep one.
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE log = INVALID_HANDLE_VALUE;
    // coop-faceeyes test hook (DC_NETPLAY_TEST_LOCAL_LOG_HERE=1): the seat's copy writes its log into this copy's own stream instead,
    // so a test that starts the pair from the lobby (the seat's copy is this one's child, no copy of the harness's) reads what it
    // logged (its lines name their player). Off in play.
    if (static const char *here = std::getenv("DC_NETPLAY_TEST_LOCAL_LOG_HERE"); here != nullptr && here[0] == '1') {
        if (!DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE), GetCurrentProcess(), &log, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
            log = INVALID_HANDLE_VALUE;
        }
    }
    if (log == INVALID_HANDLE_VALUE) {
        log = CreateFileW((folder / "log.txt").wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, CREATE_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    if (log != INVALID_HANDLE_VALUE) {
        start.dwFlags |= STARTF_USESTDHANDLES;
        start.hStdOutput = log;
        start.hStdError = log;
        start.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    }

    BOOL made = CreateProcessW(nullptr, line.data(), nullptr, nullptr, log != INVALID_HANDLE_VALUE, CREATE_SUSPENDED, nullptr,
                               PathsSaveRoot().wstring().c_str(), &start, &process);

    for (Var &var : vars) {
        SetEnvironmentVariableA(var.name, var.had ? var.was.c_str() : nullptr);
    }
    for (auto &[key, was] : extra_was) {
        SetEnvironmentVariableA(key.c_str(), was == "\x01" ? nullptr : was.c_str());
    }
    if (log != INVALID_HANDLE_VALUE) {
        CloseHandle(log);
    }
    if (!made) {
        std::snprintf(why, why_size, "CreateProcess failed (%lu)", GetLastError());
        return 0;
    }

    // Closes with this copy: a job that kills what it holds once its last handle (this process's) goes.
    // coop-v03pt2-g13d (Jep 11-30: "if P4-5-6 are all in window 2, it shouldnt matter which one quits, the other two should still keep the
    // window"): a Multiwindow pick's window (DC_LOBBY_WINDOW_PC) holds its panes' copies in no job of its own: they stay in the host's (every
    // copy it starts is in it), so its own player's quit leaves them playing, and they end with the host. DC_NETPLAY_MUTATE=window_panes_with_it
    // (twin): in a job of the window's own, as every spawner's.
    static const bool in_window_pc = std::getenv("DC_LOBBY_WINDOW_PC") != nullptr && !NetplayMutated("window_panes_with_it");
    COOP_LOCAL_FN(own) static HANDLE     job = in_window_pc ? nullptr : CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};

    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job != nullptr) {
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
        AssignProcessToJobObject(job, process.hProcess);
    }
    ResumeThread(process.hThread);
    CloseHandle(process.hThread);
    g_windows.push_back(Window{process.dwProcessId, process.hProcess}); // (its handle closed by NetplayLocalCloseWindows)
    std::snprintf(why, why_size, "started");
    return process.dwProcessId;
#else
    std::snprintf(why, why_size, "Windows only");
    return 0;
#endif
}

int NetplayLocalCloseWindows(const char *why) {
    int closed = 0;

    if (g_windows.empty()) {
        return 0;
    }
    if (NetplayMutated("local_windows_kept")) {
        std::fprintf(stderr, "netplay: local: %zu seat window(s) left running (local_windows_kept): %s\n", g_windows.size(), why);
#if defined(_WIN32)
        for (const Window &window : g_windows) {
            CloseHandle(static_cast<HANDLE>(window.process));
        }
#endif
        g_windows.clear();
        return 0;
    }
#if defined(_WIN32)
    for (const Window &window : g_windows) {
        HANDLE process = static_cast<HANDLE>(window.process);
        DWORD  code = 0;

        if (!GetExitCodeProcess(process, &code) || code != STILL_ACTIVE) {
            std::fprintf(stderr, "netplay: local: seat window (pid %lu) already gone\n", window.pid);
        } else if (TerminateProcess(process, 0)) {
            closed++;
            std::fprintf(stderr, "netplay: local: seat window (pid %lu) closed: %s\n", window.pid, why);
        } else {
            std::fprintf(stderr, "netplay: local: seat window (pid %lu) could not be closed (%lu)\n", window.pid, GetLastError());
        }
        CloseHandle(process);
    }
#endif
    g_windows.clear();
    return closed;
}
