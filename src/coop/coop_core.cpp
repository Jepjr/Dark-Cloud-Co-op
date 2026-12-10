#include "coop/coop_zonechara.hpp" // coop-pt1111k
#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_perf.hpp"
#include "coop/netplay.hpp"

#include <SDL3/SDL.h>

#include "render/texture_registry.hpp" // coop-floorjoin2: the debug line's texture misses (after SDL: libgraph.h's macros)
#include <libvu0.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <cmath>
#include <tuple>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <chrono>
#include <thread>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <new>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#include "btactstatus.hpp"
#include "text/caption_text.hpp"
#include "rect.hpp"
#include "shot_freefuncs.hpp"
#include "snd.hpp"
#include "btitem.hpp"
#include "main.hpp" // coop-six5: GAME_MODE_EDIT (a seat's town default)
#include "camerafollow.hpp"
#include "character.hpp"
#include "cloth.hpp"
#include "clothread.hpp"
#include "collision.hpp"
#include "collisiondata.hpp"
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "dataset.hpp" // WorkBuffer (WorkBuffer__2 at 6ec3b808 was its alias)
#include "dranmapfield.hpp"
#include "dun/gameloop.hpp"
#include "motionmodel.hpp" // G15: GetWeaponElementAttr (the switch hit hook)
#include "dngmessageman.hpp"
#include "dungeoneventdata.hpp"
#include "dungeoneventman.hpp"
#include "dungeonmap.hpp"
#include <array> // coop-six6: the trap test hook
#include "sysmes.hpp"
#include "frame.hpp"
#include "frameattr.hpp"
#include "gamepad.hpp"
#include "gameutil.hpp"
#include "hitvalue.hpp"
#include "itemdata.hpp"
#include "menu_draw.hpp"
#include "mglib.hpp"
#include "monstorunit.hpp"
#include "input/mouse_collision.hpp"
#include "shot_utils.hpp"
#include "platform/config.hpp"
#include "platform/input.hpp"
#include "texture.hpp"
#include "textureanime.hpp"
#include "userstatus.hpp"

#include "coop/coop_core.hpp"
#include "coop/coop_roles.hpp" // coop-v04-roles: RolesGone (coop_core_joiner.ipp)
#include "coop/coop_player.hpp"
#include "coop/coop_ready.hpp" // coop-readyscreen: the table test
#include "savedata.hpp" // coop-pt1109a: the floor hour hook
#include "editloop.hpp"
#include "coop/coop_actor.hpp" // coop-players
#include "coop/coop_audio.hpp" // coop-soundpt
#include "coop/coop_actor.hpp"   // coop-actorswap
#include "coop/coop_townmenu.hpp"
#include "coop/coop_fullmenu.hpp"
#include "coop/coop_camera.hpp"
#include "coop/coop_camtest.hpp"
#include "coop/coop_combat.hpp"
#include "coop/coop_interact.hpp"
#include "coop/coop_inventory.hpp" // coop-inventory
#include "coop/coop_pause.hpp"     // coop-six6: a seat's own pause holds its body
#include "coop/coop_menu.hpp"      // coop-menus
#include "coop/coop_move.hpp"      // coop-onemove: DunRunSpeed
#include "dun/motiondrive.hpp"     // root1 step 4: DunPlayerDrive
#include "coop/coop_party.hpp"
#include "coop/coop_wheel.hpp"
#include "coop/coop_prompt.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_georama.hpp"
#include "coop/coop_worlds.hpp" // coop-worlds
#include "coop/coop_state.hpp"
#include "coop/coop_logq.hpp" // coop-loghitch

namespace dc::game {
int keyCtrl(float x, float y, MOTION_INFO *motion);

extern CFrameVu1 *CharaFrame;
extern int        statusAlarmRate;
extern s32        gameTask;
extern s32        iventMarker;
extern float      targetCursorCnt; // gameloop.cpp: his lock-on cursor's count (coop-p2hurt2's guard hook)
unsigned int PortRandState();               // coop-entrance2: the desync test hook (app/runtime.cpp)
void         PortRandSetState(unsigned int state);
} // namespace dc::game

// coop-harness3 (Jep, 2026-10-31; harness-review-2 N2): DC_QA_ONE_STREAM=1, which the harness's Start-Copy sets on every
// test copy and no player ever does, makes a copy's log one file in write order: stdout unbuffered (a pipe is block
// buffered, so stdout lines reached the harness's .out file in 4 KB blocks, after stderr lines written later) and
// stderr sent to stdout's handle. Two files could never keep cross-stream order (the mergeview false red). Done once,
// on the first TestEnv call, which is before the first test line is printed.
static void TestLogStreamsOnce() {
    static const bool once = [] {
        const char *one = std::getenv("DC_QA_ONE_STREAM");
        if (one != nullptr && *one != '\0' && *one != '0') {
            std::fflush(stdout);
            std::fflush(stderr);
            std::setvbuf(stdout, nullptr, _IONBF, 0);
#ifdef _WIN32
            _dup2(_fileno(stdout), _fileno(stderr));
#else
            dup2(fileno(stdout), fileno(stderr));
#endif
        }
        return true;
    }();
    (void) once;
}
// At load, before main: the port's config loader prints on stderr before any TestEnv call.
static const bool g_test_log_streams_at_load = (TestLogStreamsOnce(), true);
COOP_LOCAL(g_test_log_streams_at_load, "a test's hook or line (this copy's)");
#ifdef DCO_QA_STAMP
// WS5 (a test's, DC_QA_LOG_COST_MS=N): each line the game thread writes on stdout or stderr costs it N ms more, as a write
// does on a PC whose CPUs are pinned (l-local-play-houseout-slowreplay's red: his replay's pad blobs' log lines, some 10 ms
// each beside a full PC, held the game thread in its first Receive for seconds). Taken here, before main, on the game thread.
static const std::thread::id g_log_cost_thread = std::this_thread::get_id();
COOP_LOCAL(g_log_cost_thread, "this copy's threads and locks");
#endif

namespace {
std::vector<std::pair<std::string, std::string>> g_job_env; // coop-serve: the running job's switches
COOP_LOCAL(g_job_env, "coop-serve: this process's running job's switches");
int                                              g_job_generation = 0;
COOP_LOCAL(g_job_generation, "coop-serve: this process's job count");
}

void TestEnvSetJob(const char *name, const char *value) {
    for (auto &kv : g_job_env) {
        if (kv.first == name) {
            kv.second = value;
            ++g_job_generation;
            return;
        }
    }
    g_job_env.emplace_back(name, value);
    ++g_job_generation;
}

void TestEnvClearJob() {
    g_job_env.clear();
    ++g_job_generation;
}

void TestJobBegin() {
    ++g_job_generation;
}

bool TestJobResetKept(const char *mutation) {
    const char *list = std::getenv("DC_COOP_MUTATE"); // (the process's own: a pair's twin, its signature)
    return list != nullptr && std::strstr(list, mutation) != nullptr;
}

int TestJobGeneration() {
    return g_job_generation;
}

namespace {
std::atomic<long long> g_log_frame{0};
COOP_LOCAL(g_log_frame, "this copy's threads and locks");
}

void TestLogFrame(long long frame) {
    g_log_frame.store(frame, std::memory_order_relaxed);
}

// The dev build links with --wrap=__stdio_common_vfprintf (every printf and fprintf of the UCRT goes through it): a fixture
// test copy's lines on stdout and stderr start with its frame. Off (any other copy, a player's), it passes straight through.
// (DCO_QA_STAMP: the dev build's alone; the published game links no wrap, so it has none of this.)
#ifdef DCO_QA_STAMP
namespace dc::game {
extern "C" int __real___stdio_common_vfprintf(unsigned long long options, FILE *stream, const char *format, _locale_t locale, va_list args);
extern "C" int __stdio_common_vsprintf(unsigned long long options, char *buffer, size_t count, const char *format, _locale_t locale, va_list args);
} // namespace dc::game
// WS5 (a test copy's alone: DC_QA_ONE_STREAM, one file): QaLogHold(true) keeps its stamped lines here, in write order, and
// QaLogHold(false) writes them as one (l-local-play-houseout's 250-290 ms on her screen: his lockstep's dozen lines, some 10 ms
// each beside a full PC, held his first ticks on the game thread, and she waits on his pads).
static std::atomic<bool> g_log_held{false};
COOP_LOCAL(g_log_held, "this copy's threads and locks");
static std::string       g_log_held_text;
COOP_LOCAL(g_log_held_text, "this copy's log lines");
static std::mutex        g_log_held_lock;
COOP_LOCAL(g_log_held_lock, "this copy's threads and locks");

void QaLogHold(bool hold) {
    static const bool one_stream = [] {
        const char *v = std::getenv("DC_QA_ONE_STREAM");
        return v != nullptr && *v != '\0' && *v != '0';
    }();

    if (!one_stream) {
        return;
    }
    static const bool at_exit = (std::atexit([] { QaLogHold(false); }), true); // (a copy stopping in the hold keeps its lines)
    (void) at_exit;

    std::lock_guard<std::mutex> guard(g_log_held_lock);

    g_log_held = hold;
    if (!hold && !g_log_held_text.empty()) {
        CoopLogWrite(stdout, g_log_held_text.data(), g_log_held_text.size()); // coop-loghitch: queued, the writer thread's
        g_log_held_text.clear();
    }
}

// coop-small1b: the game thread's time in its log lines' writes (on stdout or stderr, the format included), and their
// count, since the last QaLogCost: the long-frame line says it beside the netplay tick's parts.
static double    g_log_cost_ms = 0.0;
COOP_LOCAL(g_log_cost_ms, "this copy's wall-clock timing");
static long long g_log_cost_lines = 0;
COOP_LOCAL(g_log_cost_lines, "this copy's log lines");
static double    g_log_total_ms = 0.0; // (and since the start: QaLogTotals)
COOP_LOCAL(g_log_total_ms, "this copy's wall-clock timing");
static long long g_log_total_lines = 0;
COOP_LOCAL(g_log_total_lines, "this copy's log lines");

void QaLogTotals(double *ms, long long *lines) {
    *ms = g_log_total_ms;
    *lines = g_log_total_lines;
}

double QaLogCost(long long *lines) {
    const double ms = g_log_cost_ms;

    *lines = g_log_cost_lines;
    g_log_cost_ms = 0.0;
    g_log_cost_lines = 0;
    return ms;
}

static int QaLogWrite(unsigned long long options, FILE *stream, const char *format, _locale_t locale, va_list args);
static void QaLogText(FILE *stream, const char *text, std::size_t size);

extern "C" int __wrap___stdio_common_vfprintf(unsigned long long options, FILE *stream, const char *format, _locale_t locale, va_list args) {
    if ((stream != stdout && stream != stderr) || std::this_thread::get_id() != g_log_cost_thread) {
        return QaLogWrite(options, stream, format, locale, args);
    }
    const auto from = std::chrono::steady_clock::now();
    const int  size = QaLogWrite(options, stream, format, locale, args);

    const double spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();

    g_log_cost_ms += spent;
    g_log_cost_lines++;
    g_log_total_ms += spent;
    g_log_total_lines++;
    return size;
}

static int QaLogWrite(unsigned long long options, FILE *stream, const char *format, _locale_t locale, va_list args) {
    static const bool on = [] {
        const char *v = std::getenv("DC_QA_TICK_MARK");
        return v != nullptr && *v != '\0' && *v != '0';
    }();

    static const int cost_ms = [] {
        return 0;
    }();

    if (cost_ms > 0 && (stream == stdout || stream == stderr) && !g_log_held.load() && std::this_thread::get_id() == g_log_cost_thread) {
        std::this_thread::sleep_for(std::chrono::milliseconds(cost_ms));
    }
    // coop-small1b (the arriver's long frames in the black, 11-10 quiet runs: his state set's apply frame 231-241 ms, of it 144-153
    // ms in 17 log lines): a test copy's stdout is unbuffered (DC_QA_ONE_STREAM, above) and a file, not a console, and the UCRT
    // batches an unbuffered stream's characters only for a console: to a file every character of a printf is a write call of its
    // own (scratch\small1b\wtest: 10.9-12.5 ms a 120-character line, against 0.11-0.14 ms for one fwrite of it). So a line on
    // stdout or stderr is formatted here and written whole, in one call, stamped or not.
    // DC_QA_LOG_MUTATE=char_writes (l-local-play-houseout~charlog): the CRT's own, a write a character, as before.
    static const bool char_writes = [] {
        const char *v = std::getenv("DC_QA_LOG_MUTATE");
        return v != nullptr && std::strcmp(v, "char_writes") == 0;
    }();

    if ((char_writes && !on && !g_log_held.load()) || (stream != stdout && stream != stderr)) {
        return __real___stdio_common_vfprintf(options, stream, format, locale, args);
    }
    va_list copy;
    va_copy(copy, args);
    const int size = __stdio_common_vsprintf(options, nullptr, 0, format, locale, copy);
    va_end(copy);
    if (size <= 0) {
        return __real___stdio_common_vfprintf(options, stream, format, locale, args);
    }
    std::string text((std::size_t) size + 1, '\0');
    __stdio_common_vsprintf(options, text.data(), text.size(), format, locale, args);
    text.resize((std::size_t) size);
    QaLogText(stream, text.data(), text.size());
    return size;
}

// A line's text on stdout or stderr, however it was written (the printf above, the wraps below): stamped, held or queued.
static void QaLogText(FILE *stream, const char *text, std::size_t size) {
    static const bool on = [] {
        const char *v = std::getenv("DC_QA_TICK_MARK");
        return v != nullptr && *v != '\0' && *v != '0';
    }();
    COOP_LOCAL_FN(log) static std::mutex lock;
    COOP_LOCAL_FN(log) static bool       line_start = true; // (one stream: DC_QA_ONE_STREAM)
    std::lock_guard<std::mutex> hold(lock);
    std::string out;
    char        stamp[24];
    const int   stamp_size = std::snprintf(stamp, sizeof stamp, "f%lld ", g_log_frame.load(std::memory_order_relaxed));

    out.reserve(size + 32);
    for (const char c : std::string_view(text, size)) {
        if (on && line_start && c != '\n') {
            out.append(stamp, (std::size_t) stamp_size);
        }
        out.push_back(c);
        line_start = c == '\n';
    }
    {
        std::lock_guard<std::mutex> guard(g_log_held_lock);

        if (g_log_held.load()) {
            g_log_held_text += out;
            return;
        }
    }
    CoopLogWrite(stream, out.data(), out.size()); // coop-loghitch: queued, written by the log's own thread
}
#define DCO_LOG_TEXT QaLogText
#else
void QaLogHold(bool) {}
double QaLogCost(long long *lines) {
    *lines = 0;
    return 0.0;
}
void QaLogTotals(double *ms, long long *lines) {
    *ms = 0.0;
    *lines = 0;
}
#ifdef DCO_LINES_WHOLE
// pt6c-hitches (Jep's 12-03 timing playtest on the published exe: a hitch of 200-375 ms at each Georama part picked up or put down, of
// 40-70 ms each second with tick-stats on, of ~55 ms a tick as her bag's records came in, all on player 1's copy): coop-small1b's
// whole-line write (above) was the dev build's alone, so the published game still wrote each character of a line on stdout or stderr
// as a write call of its own (the UCRT batches an unbuffered stream only for a console; a player's log is a file). His copy's ~30
// record lines of a Georama move were ~3,000 write calls on the game thread, in a file the split window's owner writes too (its
// lines landed between his letters: "frasplit-h:"). build\reproducible.cmake now links this wrap into every Windows build, the
// published one too (DCO_LINES_WHOLE): each line formatted here and written in one call. (The dev build's own, above, does the same.)
namespace dc::game {
extern "C" int __real___stdio_common_vfprintf(unsigned long long options, FILE *stream, const char *format, _locale_t locale, va_list args);
extern "C" int __stdio_common_vsprintf(unsigned long long options, char *buffer, size_t count, const char *format, _locale_t locale, va_list args);
} // namespace dc::game

extern "C" int __wrap___stdio_common_vfprintf(unsigned long long options, FILE *stream, const char *format, _locale_t locale, va_list args) {
    if (stream != stdout && stream != stderr) {
        return __real___stdio_common_vfprintf(options, stream, format, locale, args);
    }
    va_list copy;
    va_copy(copy, args);
    const int size = __stdio_common_vsprintf(options, nullptr, 0, format, locale, copy);
    va_end(copy);
    if (size <= 0) {
        return __real___stdio_common_vfprintf(options, stream, format, locale, args);
    }
    std::string text((std::size_t) size + 1, '\0');
    __stdio_common_vsprintf(options, text.data(), text.size(), format, locale, args);
    CoopLogWrite(stream, text.data(), (std::size_t) size); // coop-loghitch: queued, written by the log's own thread
    return size;
}
#define DCO_LOG_TEXT CoopLogWrite
#endif
#endif

#ifdef DCO_LOG_TEXT
// coop-lobbyflake (the in-game lobby's split row 12-09: "netplay: one client: hosting by IP only (no Steam lobby)" ran into the
// next line, its newline two lines later): the printf wrap above took only printf's own calls, but the compiler makes a printf
// of a plain string a fwrite, fputs, puts or fputc, and code calls those too. The UCRT wrote such a line straight to the file on
// the caller's thread, past the log's queue, and an unbuffered stream in pieces (its last byte of an odd length, puts' newline,
// fputc's each character, each a WriteFile): the queue's lines, or the split window owner's, landed between them. The build links
// these four wrapped too (build\reproducible.cmake): on stdout and stderr each goes the printf's way, whole lines, one write each.
// (DC_COOP_MUTATE=log_pieces, the twin: the UCRT's own, as before.)
extern "C" size_t __real_fwrite(const void *data, size_t size, size_t count, FILE *stream);
extern "C" int    __real_fputs(const char *text, FILE *stream);
extern "C" int    __real_puts(const char *text);
extern "C" int    __real_fputc(int c, FILE *stream);

extern "C" size_t __wrap_fwrite(const void *data, size_t size, size_t count, FILE *stream) {
    if ((stream != stdout && stream != stderr) || size == 0 || count == 0 || CoopLogPieces()) {
        return __real_fwrite(data, size, count, stream);
    }
    DCO_LOG_TEXT(stream, static_cast<const char *>(data), size * count);
    return count;
}

extern "C" int __wrap_fputs(const char *text, FILE *stream) {
    if ((stream != stdout && stream != stderr) || CoopLogPieces()) {
        return __real_fputs(text, stream);
    }
    DCO_LOG_TEXT(stream, text, std::strlen(text));
    return 0;
}

extern "C" int __wrap_puts(const char *text) {
    if (CoopLogPieces()) {
        return __real_puts(text);
    }
    std::string line(text);
    line.push_back('\n');
    DCO_LOG_TEXT(stdout, line.data(), line.size());
    return 0;
}

extern "C" int __wrap_fputc(int c, FILE *stream) {
    if ((stream != stdout && stream != stderr) || CoopLogPieces()) {
        return __real_fputc(c, stream);
    }
    const char one = static_cast<char>(c);
    DCO_LOG_TEXT(stream, &one, 1);
    return static_cast<unsigned char>(one);
}

// coop-lobbyflake (landing v04t25: test_checksum_sees_each_part's copy, DC_UNIT=checksum, logged its cases, fflush(nullptr) and
// std::_Exit: its last lines never reached the file): since coop-loghitch a line is in the file only once the log's thread wrote it,
// and atexit (CoopLogSync) runs on exit() alone. _Exit, _exit and abort now write what is queued, and every thread's unended line,
// before the process ends. (fflush stays the CRT's: the game flushes every frame, and a wait there for the file is loghitch's hitch.
// A crash: CrashFlush, coop_logq.cpp. DC_COOP_MUTATE=log_exit_unsynced, the twin: as before.)
extern "C" [[noreturn]] void __real__Exit(int code);
extern "C" [[noreturn]] void __real__exit(int code);
extern "C" [[noreturn]] void __real_abort();

static bool LogExitUnsynced() {
    COOP_LOCAL_FN(log) static const bool on = [] {
        const char *list = std::getenv("DC_COOP_MUTATE");
        return list != nullptr && std::strstr(list, "log_exit_unsynced") != nullptr;
    }();
    return on;
}

extern "C" [[noreturn]] void __wrap__Exit(int code) {
    if (!LogExitUnsynced()) {
        CoopLogSync();
    }
    __real__Exit(code);
}

extern "C" [[noreturn]] void __wrap__exit(int code) {
    if (!LogExitUnsynced()) {
        CoopLogSync();
    }
    __real__exit(code);
}

extern "C" [[noreturn]] void __wrap_abort() {
    if (!LogExitUnsynced()) {
        CoopLogSync();
    }
    __real_abort();
}
#endif

bool TestTraceKept() {
    static const bool kept = [] {
        const char *list = std::getenv("DC_COOP_MUTATE");
        return list != nullptr && std::strstr(list, "trace_once_kept") != nullptr;
    }();
    return kept;
}

bool TestSwitchStale() {
    // (the process's own environment: Mutated reads its list through COOP_TEST_SWITCH itself)
    static const bool stale = [] {
        const char *list = std::getenv("DC_COOP_MUTATE");
        return list != nullptr && std::strstr(list, "switch_stale") != nullptr;
    }();
    return stale;
}

const char *TestEnv(const char *name) {
    TestLogStreamsOnce();
    for (const auto &kv : g_job_env) {
        if (kv.first == name) {
            return kv.second.empty() ? nullptr : kv.second.c_str();
        }
    }
    const char *value = std::getenv(name);
    return value != nullptr && *value != '\0' ? value : nullptr;
}

const char *TestEnvOr(const char *name, const char *fallback) {
    const char *value = TestEnv(name);
    return value != nullptr ? value : fallback;
}

// coop-rekeyptrs test hook (DC_COOP_TEST_HEAP_SHIFT=<MB>): that many megabytes taken from the heap before anything else is allocated (a static
// initializer), never given back, so every later heap allocation of this process lies elsewhere than in the copy that made the saved state
// this one loads. A pointer the state set carries into the maker's heap (never made again here) then points at nothing on every run,
// where it pointed at this copy's like buffer by chance before (the lobby models' texture hook's crash, coop-rekeyptrs). Test runs only.
static volatile unsigned char *g_heap_shift_kept = nullptr; // (the megabytes taken, never given back)
COOP_LOCAL(g_heap_shift_kept, "a test's hook (this copy's heap)");
static const bool g_heap_shifted = [] {
    const char *mb = std::getenv("DC_COOP_TEST_HEAP_SHIFT");
    if (mb == nullptr || std::atoi(mb) <= 0) {
        return false;
    }
    g_heap_shift_kept = new unsigned char[static_cast<std::size_t>(std::atoi(mb)) << 20];
    g_heap_shift_kept[0] = 1;
    return true;
}();
COOP_CONST(g_heap_shifted, "a test's hook, set once at start");

int TestEnvInt(const char *name, int fallback) {
    const char *value = TestEnv(name);
    return value != nullptr ? std::atoi(value) : fallback;
}

int TestJoinerPlayer() {
    static const int seat = TestEnvInt("DC_NETPLAY_TEST_SEAT", 0);
    return seat >= 2 && seat <= coop::kMaxPlayers ? seat : 2; // (a joiner's seat 2-6; unset: 2)
}

int TestSeatOf(int named) {
    // (coop-seat3r2: a swap, as dcq reads the logs: the joiner's seat N named in a spec is the free player 2 (a test seat beside the
    // joiner, DC_COOP_TEST_SEATS=3=Kim at --seat 3, was the joiner itself).)
    return named == 2 ? TestJoinerPlayer() : named == TestJoinerPlayer() && named != 2 ? 2 : named;
}

coop::MaybePlayer coop::TestSeatPlayer(int named) {
    return coop::PlayerFromWire(TestSeatOf(named));
}

coop::MaybePlayer coop::TestNamedPlayer(int named) {
    return coop::PlayerFromWire(named);
}

coop::MaybePlayer coop::TestJoiner() {
    return coop::TestSeatPlayer(2); // (the joiner's seat named 2 in a spec: DC_NETPLAY_TEST_SEAT's, TestSeatOf)
}

bool TestJoinerCopy() {
    return coop::LinkPlayer() == coop::TestJoiner();
}

int TestEnvPlayer(const char *name, int fallback) {
    return TestSeatOf(TestEnvInt(name, fallback));
}

bool TestEnvOn(const char *name) {
    const char *value = TestEnv(name);
    return value != nullptr && *value != '0';
}

bool TestEnvIs(const char *name, const char *value) {
    const char *set = TestEnv(name);
    return set != nullptr && std::strcmp(set, value) == 0;
}

// R0 (Jep 11-26): COOP_TEST_MUTATED's match (coop.hpp), each way as the helper it came from had it.
bool TestMutateMatches(const char *value, const char *what, TestMutateMatch how) {
    if (value == nullptr) {
        return false;
    }
    if (how == kMutateSubstring) {
        return std::strstr(value, what) != nullptr;
    }
    if (how == kMutateWhole) {
        return std::strcmp(value, what) == 0;
    }
    // One name, or several separated by commas (a twin that needs one mutation to cause a fault and another to break
    // what reports it); kMutateListPlus: or by plus signs (coop-onher: a test's --prove=DC_COOP_MUTATE=a+b).
    const std::size_t length = std::strlen(what);

    for (const char *at = value; *at != '\0';) {
        const char       *end = std::strpbrk(at, how == kMutateListPlus ? ",+" : ",");
        const std::size_t size = end != nullptr ? (std::size_t) (end - at) : std::strlen(at);

        if (size == length && std::strncmp(at, what, length) == 0) {
            return true;
        }
        at += size + (end != nullptr ? 1 : 0);
    }
    return false;
}

bool CoopDebug() {
    static const bool debug = TestEnv("DC_COOP_DEBUG") != nullptr;
    return debug;
}

namespace coop {

Partner  g_bodies[kMaxPlayers];
// R2 step 4 (Jep 11-27): what the step reads of a body, the same fields for every player's slot. Its loaded objects and arenas
// (chara, pack, model, weapon, hand, ex_*: this copy's heap) and the motion clocks kept for a take (body_kept, hand_kept) are each
// copy's own.
static std::uint32_t BodySum(int slot) {
    const Partner    &b = g_bodies[slot];
    state::Fnv        sum;

    sum.Add(b.loaded_chara), sum.Add(b.motion), sum.Add(b.visible), sum.Add(b.pos), sum.Add(b.velocity), sum.Add(b.heading);
    sum.Add(b.attacking), sum.Add(b.attack_motion), sum.Add(b.attack_stage), sum.Add(b.attack_ticks), sum.Add(b.attack_hit);
    sum.Add(b.since_attack), sum.Add(b.swings), sum.Add(b.down), sum.Add(b.stand_in_life), sum.Add(b.ground);
    for (const Shot &shot : b.shots) {
        sum.Add(shot.pos), sum.Add(shot.vector), sum.Add(shot.damage), sum.Add(shot.life);
    }
    sum.Add(b.down_left);
    sum.Add(b.hand_motion), sum.Add(b.held_out), sum.Add(b.floor), sum.Add(b.load_floor), sum.Add(b.busy);
    // coop-exchara: whose chest motions this copy's own CCharacter has loaded is this copy's alone (a body loaded again at an apply has
    // none, LoadChestMotions loads them at its next opening), kept across a state set with the body's buffers: summed, a joiner's copy
    // parted from the host's after anyone's chest. DC_COOP_MUTATE=ex_chara_shared (twin): summed and taken from the sender, as before.
    if (Mutated("ex_chara_shared")) {
        sum.Add(b.ex_chara);
    }
    sum.Add(b.open_tick), sum.Add(b.open_box), sum.Add(b.open_item), sum.Add(b.open_volume), sum.Add(b.open_big), sum.Add(b.open_hold);
    sum.Add(b.open_buttons), sum.Add(b.open_message), sum.Add(b.key_item), sum.Add(b.key_stage), sum.Add(b.key_message);
    return sum.value;
}
COOP_SHARED_SUM(g_bodies, BodySum, COOP_KEPT_BY("body buffers"), "PartyResetForSession makes every player's record fresh (players 1-6), its heap objects kept");
PlayerOwn g_own[kMaxPlayers];
// R2 step 4 over R3 S1's split (Jep 11-27): a player's own what the step reads, every slot alike; the camera's widening and shift
// (camera_*, midpoint_*) are its draw's.
static std::uint32_t OwnSum(int slot) {
    const PlayerOwn &o = g_own[slot];
    state::Fnv       sum;

    sum.Add(o.choice), sum.Add(o.swap_held), sum.Add(o.cross_held), sum.Add(o.revive), sum.Add(o.player_last);
    sum.Add(o.event_held), sum.Add(o.event_from), sum.Add(o.event_last), sum.Add(o.arrive_floor), sum.Add(o.arrive_pos), sum.Add(o.arrive_yaw);
    return sum.value;
}
COOP_SHARED_SUM(g_own, OwnSum, COOP_IMAGE_ONLY, carried); // (wr-rawarena: plain values: a resync carries them, every player's pick too)
Partner *g_body = nullptr; // (R3 S0: no scope; CurBody() reads UnscopedBody())
COOP_LOCAL(g_body, "the step's current body: a BodyScope's pointer (this process's address), restored as the scope ends");

// R3 S0: a body or combat read outside any BodyScope: the reading place (its address in the exe, relative to the image, which
// scopelint.py --runs looks up in the link map) said once per place, at most 512 places; then slot 1, as before.
#ifdef _WIN32
extern "C" char __ImageBase; // (the linker's: the exe's own load address)
#endif
namespace {
const char *g_lint_site = nullptr; // the reader running now (LintSite), named on its lint lines
COOP_LOCAL(g_lint_site, "R3 S11: the lint's reader name, set and put back by each LintSite (a call's own)");
const void *g_unscoped_said[512] = {}; // the places said so far (per copy: a log's own memory)
int         g_unscoped_count = 0;
COOP_LOCAL(g_unscoped_said, "R3 S0: the unscoped reads this copy has said (its log)");
COOP_LOCAL(g_unscoped_count, "R3 S0: the unscoped reads this copy has said (its log)");

// R3 S11's clock (Jep 11-28): DC_SCOPE_LINT_LOG=<folder> also writes each LINT line to <folder>\<thread>-<time>.txt (made at its
// first line; its first line is this copy's working folder: the run and copy), so a green run's lines outlive its run folder
// (dcq drops a green run's logs): the nightly sets it, and scopelint.py --runs <folder> reads them. Off unless set.
void LintLog(const char *line) {
    static const char *dir = std::getenv("DC_SCOPE_LINT_LOG");
    COOP_LOCAL_FN(log) static std::FILE  *file = nullptr;
    COOP_LOCAL_FN(log) static bool        tried = false;

    if (dir == nullptr || *dir == 0) {
        return;
    }
    if (!tried) {
        tried = true;
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const std::string path = std::string(dir) + "/" + std::to_string((unsigned long) SDL_GetCurrentThreadID()) + "-" +
                                 std::to_string((long long) std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt";
        file = std::fopen(path.c_str(), "w");
        if (file != nullptr) {
            std::fprintf(file, "%s\n", std::filesystem::current_path(ec).string().c_str());
        }
    }
    if (file != nullptr) {
        std::fputs(line, file);
        std::fflush(file);
    }
}

void SayUnscoped(const char *what, const void *from) {
#ifdef _WIN32
    const auto base = reinterpret_cast<std::uintptr_t>(&__ImageBase);
#else
    const std::uintptr_t base = 0;
#endif

    for (int i = 0; i < g_unscoped_count; i++) {
        if (g_unscoped_said[i] == from) {
            return;
        }
    }
    if (g_unscoped_count < 512) {
        g_unscoped_said[g_unscoped_count++] = from;
        const char *where = std::strcmp(what, "resident's body") == 0 ? "in its own scope"
                            : std::strstr(what, "talker") != nullptr     ? "outside a talker scope"
                                                                         : "outside a BodyScope";
        char line[224];
        char site[64] = "";

        if (g_lint_site != nullptr) { // (R3 S11, Jep 11-29: the reader's name, LintSite)
            std::snprintf(site, sizeof site, " in %s", g_lint_site);
        }
        std::snprintf(line, sizeof line, "scope: LINT: %s read %s at rva 0x%llx%s\n", what, where, (unsigned long long) (reinterpret_cast<std::uintptr_t>(from) - base),
                      site);
        // R3 S11 (r3-design.md 0R S-9, Jep 11-29): under the test harness (every dcq copy has DC_QA_STOP_FILE) the line is an assertion's, so
        // dcq's CRASH pattern makes the run red with no harness line; the shipped exe says it as before and takes the logged fallback (S12
        // takes that away). The lint folder's line (LintLog, below) is the plain one either way.
        static const bool asserts = TestEnv("DC_QA_STOP_FILE") != nullptr;
        char              said[256];

        std::snprintf(said, sizeof said, "%s%s", asserts ? "assertion failed: " : "", line);
        CoopLogWrite(stderr, said, std::strlen(said));
        // (R3 S11, Jep 11-29: the lint folder's line also says when, the link tick and whom the game's globals hold: a place read once, at
        // a moment a green run's log no longer shows)
        std::snprintf(line, sizeof line, "scope: LINT: %s read %s at rva 0x%llx at link tick %lld, resident %d%s\n", what, where,
                      (unsigned long long) (reinterpret_cast<std::uintptr_t>(from) - base), (long long) NetplayLinkTick(), ResidentPlayer(), site);
        LintLog(line);
    }
}
} // namespace

// R3 S7b item 4 (Jep 11-28): a town talker read outside any TalkerFor (coop_town.cpp Talker(), LiveTalker() with no live event): said
// once per place, as a body read outside a BodyScope is, to find the reads that still take player 2 by default.
__attribute__((noinline)) void SayUnscopedTalker(const char *what, const void *from) {
    SayUnscoped(what, from);
}

// R3 S12 (r3-design.md 8.1, Jep 11-29): outside any scope there is no body: a read there gets a zeroed record (its chara null, which
// every reader checks), made afresh at each such read so nothing written to it is read back; no player's slot (until S12 slot 1's,
// player 2's, whoever asked). Its line (SayUnscoped) is said as before.
Partner g_no_body;
Combat  g_no_combat;
COOP_LOCAL(g_no_body, "R3 S12: the zeroed record a read outside any BodyScope gets (made afresh at each)");
COOP_LOCAL(g_no_combat, "R3 S12: the zeroed record a combat read outside any BodyScope gets (made afresh at each)");

namespace {
Partner &OutsideAnyScope() {
    g_no_body = Partner{};
    return g_no_body;
}
} // namespace

PlayerOwn g_no_own;
COOP_LOCAL(g_no_own, "R3 S12: the zeroed record a CurOwn() read outside any BodyScope gets (made afresh at each)");

__attribute__((noinline)) PlayerOwn &UnscopedOwn() {
    SayUnscoped("body", __builtin_return_address(0));
    g_no_own = PlayerOwn{};
    return g_no_own;
}

// R3 S12: the per-body tables' index outside any scope (CurSlot(): her camera, voice, wheel ... by slot): said once as a body read is; a
// table's index, not a record (no read of a body's own fields goes through it). coop-onepath S2: the slot beside the game's player
// (StepBesideSlot), as the floor's step's own scope; it was player 2's by number.
__attribute__((noinline)) int UnscopedSlot() {
    SayUnscoped("body", __builtin_return_address(0));
    return StepBesideSlot();
}

__attribute__((noinline)) Partner &UnscopedBody() {
    SayUnscoped("body", __builtin_return_address(0));
    return OutsideAnyScope();
}

int g_resident_slot_hint = -1;
COOP_LOCAL(g_resident_slot_hint, "R3 S1: the lint's hint of the resident's slot, as the roles last were (ResidentHintTick)");

__attribute__((noinline)) Partner &OddBody() {
    if (g_body == nullptr) {
        SayUnscoped("body", __builtin_return_address(0));
        return OutsideAnyScope();
    }
    // R3 S11 (lane D, Jep 11-29): the hint only finds the read; the roles as they are at it say whether it is the game's player's slot
    // (ResidentPlayer(), as ScopeIsResident reads them). Roles that changed in the tick after the hint was taken (a link's drop, a floor
    // left for a town, a merge's start) said a reader that already goes by the new roles was reading the old ones: the hint taken again
    // here. DC_COOP_MUTATE=lint_hint_unverified (twin): the hint alone, as before.
    if (g_body - g_bodies != ResidentPlayer() - 1 && !Mutated("lint_hint_unverified")) {
        ResidentHintTick();
        return *g_body;
    }
    SayUnscoped("resident's body", __builtin_return_address(0));
    return *g_body;
}

__attribute__((noinline)) Combat &UnscopedCombat() {
    SayUnscoped("combat", __builtin_return_address(0));
    g_no_combat = Combat{}; // (R3 S12: no player's, as OutsideAnyScope's)
    return g_no_combat;
}

BodyScope::BodyScope(int slot) : body_(g_body), combat_(g_body_combat) {
    const bool in = slot >= 0 && slot < kMaxPlayers; // (R3 S12: a slot out of range is no scope: its reads are said and get no body)

    g_body = in ? &g_bodies[slot] : nullptr;
    g_body_combat = in ? &g_combats[slot] : nullptr;
}

BodyScope::~BodyScope() {
    g_body = body_;
    g_body_combat = combat_;
}

bool Enabled() {
    return dc::platform::ConfigGet().coop;
}

float Stick(std::uint8_t axis) {
    return static_cast<float>(AxisCalibration(axis)) / 128.0f;
}

// coop: gaps2 (the Atla test's measure: GatherPolys without the Atlas)
bool g_skip_atla = false;
COOP_LOCAL(g_skip_atla, "a test's measure (gaps2), set and cleared around one call");

// The collision polygons around pos, gathered the way DunMoveChara gathers the player's.
int GatherPolys(const float *pos, CCPoly **out) {
    CBoxVu0 bound;

    WorkBuffer->used = 0;
    CCPoly *polys = (CCPoly *) WorkBuffer->Alloc(0x7D0);
    int     count = 0;

    bound.max[0] = pos[0] + 20.0f;
    bound.max[1] = pos[1] + 20.0f;
    bound.max[2] = pos[2] + 20.0f;
    bound.min[0] = pos[0] - 20.0f;
    bound.min[1] = pos[1] - 40.0f;
    bound.min[2] = pos[2] - 20.0f;

    auto turn_of = [](int turn) {
        if (turn > 3) {
            turn -= 3;
        }

        if (turn == 3) {
            turn = -1;
        }

        return PI * (-90.0f * turn) / 180.0f;
    };

    if (NowDngMap->map_type != 1) {
        for (int i = 0; NowDngMap->parts[i].frame[0] != nullptr; i++) {
            CDungeonParts *part = &NowDngMap->parts[i];
            CFrame        *collision = part->collision;

            if (collision != nullptr) {
                sceVu0FVECTOR parts_pos;

                sceVu0CopyVector(parts_pos, part->frame_offset[0]);
                collision->SetRotation(0.0f, turn_of((int) part->frame_turn[0] + part->collision_turn), 0.0f);
                collision->SetPosition(parts_pos);
                count += collision->PickUpNearPoly(&polys[count], bound);
            }
        }
    } else {
        for (int z = 0; z < 20; z++) {
            for (int x = 0; x < 20; x++) {
                MAP_CELL *cell = &NowDngMap->cells[x + z * 20];
                int       parts_no = cell->parts_no;

                if (parts_no == -1) {
                    continue;
                }

                CFrame *collision = NowDngMap->parts[parts_no].collision;

                // The player's own pass keeps the cells near the camera; the partner's keeps the
                // ones its bound reaches.
                float cx = 160.0f * x;
                float cz = 160.0f * z;

                if (collision == nullptr || std::fabs(cx - pos[0]) > 240.0f || std::fabs(cz - pos[2]) > 240.0f) {
                    continue;
                }

                collision->SetRotation(0.0f, turn_of(cell->direction + NowDngMap->parts[parts_no].collision_turn), 0.0f);
                collision->SetPosition(cx, 0.0f, cz);
                count += collision->PickUpNearPoly(&polys[count], bound);
            }
        }
    }

    for (int i = 0; i < 24; i++) {
        if (NowDngMap->boxes[i].used != 0) {
            CFrame *collision = NowDngMap->box_collision_model;

            collision->SetPosition(NowDngMap->boxes[i].pos);
            count += collision->PickUpNearPoly(&polys[count], bound);
        }
    }

    // coop: gaps2
    // The Atlas, round pos: retail's CreateCollision gathers the ones within 400 of the player only,
    // so a partner far from the player (a camera each) walked through them. DC_COOP_MUTATE=atla
    // gathers them as retail, for the test's twin; g_skip_atla leaves them out, for its measure.
    if (Mutated("atla")) {
        count = NowDngMap->CreateCollision(polys, bound, count);
    } else if (!g_skip_atla && NowDngMap->collision_model != nullptr) {
        for (int i = 0; i < NowDngMap->atra_num; i++) {
            if (NowDngMap->atra[i].used != 0 && DistVector(NowDngMap->atra[i].pos, (float *) pos) <= 400.0f) {
                NowDngMap->collision_model->SetPosition(NowDngMap->atra[i].pos);
                count += NowDngMap->collision_model->PickUpNearPoly(&polys[count], bound);
            }
        }
    }

    if (NowDngMap->map_type != 1) {
        count = NowDranMapField->AddCollision(polys, count, bound);
    }

    *out = polys;
    return count;
}

} // namespace coop

using namespace coop;

namespace {

// Logs which gamepad drives which player whenever the set changes: Kazarov's input numbers each
// gamepad it opens with the pad it drives (SDL_SetGamepadPlayerIndex), the first player's pad 0.
void LogPads() {
    COOP_LOCAL_FN(log) static std::string last;
    int                count = 0;
    SDL_JoystickID    *ids = SDL_GetGamepads(&count);
    std::string        now;

    for (int i = 0; i < count; i++) {
        char line[192];
        int  player = SDL_GetGamepadPlayerIndexForID(ids[i]);
        const char *name = SDL_GetGamepadNameForID(ids[i]);

        std::snprintf(line, sizeof line, "coop: gamepad %u \"%s\" (%04x:%04x) -> %s\n", (unsigned) ids[i], name ? name : "?",
                      SDL_GetGamepadVendorForID(ids[i]), SDL_GetGamepadProductForID(ids[i]),
                      player == 0 ? "player 1" : player == 1 ? "player 2" : "unused");
        now += line;
    }

    SDL_free(ids);

    if (now != last) {
        const char *said = now.empty() ? "coop: no gamepads\n" : now.c_str();
        CoopLogWrite(stderr, said, std::strlen(said));
        last = now;
    }
}

// G11b test hook (DC_COOP_TEST_SWITCH_HIT=T:kind:prefix, kind melee|special|shot): at link tick T, linked (every copy of the lockstep
// alike, the body in scope: player 2's), one hit of that kind of this body's lands on the first event whose name starts with prefix (a
// member's switch: chr2_ Goro's, chr3_ Ruby's, chr4_ Ungaga's), tagged by MarkHit as its blows, waves and shots are; then every 30 ticks
// for 600 that event's state: retail's own switch test (CheckCollisionDataHit, run by the game's slot search) opens it or not.
// G15: T:kind:prefix:who:elem, who p1 (the game's player's hit, tagged as retail's charakey.cpp basic_damage and shot_effect.cpp tag his:
// a blow owner -1, a special or shot his member with retail's attack numbers, his weapon's element bits) or p2 (as above); elem right or
// wrong: first the hitter's weapon's best element set to the floor's Ruby element (BtRubyDoorKey) or the next one (every copy alike, on
// the lockstep's tick), - unchanged.
void SwitchHitTest() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_SWITCH_HIT"));
    COOP_LOCAL_FN(test) static long long at = -1;
    COOP_LOCAL_FN(test) static char      kind[16] = {}, prefix[16] = {}, who[8] = {}, elem[8] = {};
    COOP_LOCAL_FN(test) static int       said = 0;

    if (spec == nullptr || NowEventMan == nullptr || !NetplayLinkUp()) {
        return;
    }
    if (at < 0) {
        const int got = std::sscanf(spec, "%lld:%15[a-z]:%15[^:]:%7[a-z0-9]:%7[a-z-]", &at, kind, prefix, who, elem);

        if (got < 3) {
            at = 1LL << 40;
            return;
        }
        if (got < 4) {
            std::strcpy(who, "p2");
        }
    }
    const long long tick = NetplayLinkTick();
    const bool      p1 = std::strcmp(who, "p1") == 0;

    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event == nullptr || !data.enabled || std::strncmp(data.event->name, prefix, std::strlen(prefix)) != 0) {
            continue;
        }
        if (tick == at) {
            const int  member = p1 ? (UserStatus != nullptr ? (int) UserStatus->cur_chara : -1) : CurBody().loaded_chara;
            const auto how = std::strcmp(kind, "special") == 0 ? HitKind::Special : std::strcmp(kind, "shot") == 0 ? HitKind::Shot : HitKind::Melee;

            if ((std::strcmp(elem, "right") == 0 || std::strcmp(elem, "wrong") == 0) && member >= 0 && member < 6 && EquippedWeapon(member) != nullptr) {
                auto *weapon = const_cast<WEAPON_HAVE *>(EquippedWeapon(member));

                weapon->best_elem = (s8) ((BtRubyDoorKey + (std::strcmp(elem, "right") == 0 ? 0 : 1)) % 5);
                std::fprintf(stderr, "coop-test: switch hit: member %d's weapon's best element set to %d (the floor's Ruby element %d, %s)\n", member,
                             (int) weapon->best_elem, BtRubyDoorKey, elem);
            }
            float     position[4] = {data.pos[0], data.pos[1] + std::min(4.0f, data.event->radius * 0.5f), data.pos[2], 1.0f}; // (G15: inside Ruby's 3.0 too)
            const int hit = NowColData->Set(position, 1, 1, 4.0f, 0.0f, 2, 2, 0, 0);

            if (!p1) {
                MarkHit(hit, how);
            } else if (hit >= 0) {
                const WEAPON_HAVE *weapon = EquippedWeapon(member);
                int                attack = -1;

                if (how == HitKind::Special) {
                    attack = member == CHARA_UNGAGA ? 2 : member == CHARA_GORO ? 1 : 0;
                } else if (how == HitKind::Shot) {
                    attack = member == CHARA_XIAO ? 0 : member == CHARA_RUBY ? (weapon != nullptr ? weapon->best_elem : 0) : member == CHARA_OSMOND ? 6
                           : member == CHARA_UNGAGA ? 2 : -1;
                }
                NowColData->hit[hit].owner = how == HitKind::Melee ? -1 : member;
                NowColData->hit[hit].attack_no = how == HitKind::Melee ? -1 : attack;
                NowColData->hit[hit].flags = GetWeaponElementAttr(weapon != nullptr ? weapon->best_elem : -1);
            }
            std::fprintf(stderr, "coop-test: switch hit: player %d (member %d) lands a %s on %s (script %d, its member %d, key %d): owner %d attack %d at link tick %lld\n",
                         p1 ? 1 : 2, member, kind, data.event->name, data.event->script_no, data.event->chara_no, data.event->key_id,
                         hit >= 0 ? NowColData->hit[hit].owner : -9, hit >= 0 ? NowColData->hit[hit].attack_no : -9, tick);
        }
        if (tick > at && tick <= at + 600 && (tick - at) % 30 == 0 && said++ < 40) {
            std::fprintf(stderr, "coop-test: switch %s: switch_on %d enabled %d hold %d, %lld ticks after the hit\n", data.event->name, (int) data.switch_on,
                         (int) data.enabled, (int) data.hold, tick - at);
        }
        return;
    }
}

// Test hook (DC_COOP_PLACE=wake): once, puts the partner on the line from the player to the nearest
// monster still asleep, 40 units inside the distance it wakes at, when that is within the leash, to
// show the partner waking a monster the player is too far from to wake.
void PlaceForWakeTest() {
    static const char *mode = TestEnv("DC_COOP_PLACE"); // (the pair's: every row of a set has the same)
    COOP_LOCAL_FN(test) static bool        done = false;

    // coop-warmconvert (WS7 round 4): once a job on a warm pair (its fixture put her back where she stood). keydoor_job_kept: once a
    // process, as before.
    COOP_TEST_JOB_RESET(done, false, "keydoor_job_kept");

    // coop-pt1109b: DC_COOP_PLACE=far:<dx>: from link tick 200 the partner is held dx to the player's side, at his height, on both copies
    // alike (the draw-distance row: the far player's body is hidden past retail's 300).
    if (mode != nullptr && std::strncmp(mode, "far:", 4) == 0) {
        if (NetplayLinkTick() >= 200 && CurBody().chara != nullptr) {
            CurBody().pos[0] = CharaMain.pos[0] + (float) std::atof(mode + 4);
            CurBody().pos[1] = CharaMain.pos[1];
            CurBody().pos[2] = CharaMain.pos[2];
            CurBody().chara->frame->SetPosition(CurBody().pos);
        }
        return;
    }

    if (done || mode == nullptr) {
        return;
    }

    // DC_COOP_PLACE=chest: the partner on the nearest chest's event point, where the player's Cross
    // opens it.
    // coop-party: DC_COOP_PLACE=event:<prefix>: on each floor that has one, once, the partner on the first
    // event whose name starts with prefix (e.g. chr1_ for Xiao's spots).
    if (std::strncmp(mode, "event:", 6) == 0) {
        COOP_LOCAL_FN(test) static int placed_floor = -1;
        int        floor = selectMapNo * 256 + UserStatus->cur_floor;

        if (placed_floor == floor) {
            return;
        }

        for (CDungeonEventData &data : NowEventMan->event) {
            if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, mode + 6, std::strlen(mode + 6)) == 0) {
                placed_floor = floor;

                for (int axis : {0, 1, 2}) {
                    CurBody().pos[axis] = data.pos[axis];
                }

                CurBody().chara->frame->SetPosition(CurBody().pos);
                std::printf("coop-debug: partner placed on event %s (script %d) on floor %d, player at (%.0f %.0f %.0f)\n",
                            data.event->name, data.event->script_no, (int) UserStatus->cur_floor, CharaMain.pos[0], CharaMain.pos[1],
                            CharaMain.pos[2]);
                return;
            }
        }

        return;
    }

    // coop-party: DC_COOP_PLACE=gate: the partner on the floor's exit gate event ("out"), or its gate key's
    // ("gatekey") when the gate is locked behind it, where the player's Cross runs its script.
    if (std::string(mode) == "gate" || std::string(mode) == "gatekey") {
        done = true;

        for (CDungeonEventData &data : NowEventMan->event) {
            bool key = std::string(mode) == "gatekey";

            if (data.event != nullptr && data.enabled &&
                (key ? std::strncmp(data.event->name, "gatekey", 7) == 0 : std::strcmp(data.event->name, "out") == 0)) {
                for (int axis : {0, 1, 2}) {
                    CurBody().pos[axis] = data.pos[axis];
                }

                CurBody().chara->frame->SetPosition(CurBody().pos);

                std::printf("coop-debug: partner placed on event %s (script %d), player at (%.0f %.0f %.0f)\n", data.event->name,
                            data.event->script_no, CharaMain.pos[0], CharaMain.pos[1], CharaMain.pos[2]);
                return;
            }
        }

        std::printf("coop-debug: no %s event on the floor\n", mode);
        return;
    }

    // coop: gaps2
    // DC_COOP_PLACE=trapcircle:<kind>: once, on the 60th tick of play, a ready trap circle of that kind
    // (TrapCircleKind) where the partner stands, in the first free slot, as buildEventData lays them.
    if (std::strncmp(mode, "trapcircle:", 11) == 0) {
        COOP_LOCAL_FN(test) static int ticks = 0;

        if (++ticks < 60) {
            return;
        }

        done = true;

        for (MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
            if (circle.state == 0) {
                sceVu0CopyVector(circle.pos, CurBody().pos);
                circle.state = 1;
                circle.kind = std::atoi(mode + 11);
                circle.timer = 0.0f;
                std::printf("coop-debug: trap circle kind %d laid under the partner at (%.0f %.0f %.0f), player %.0f away\n", circle.kind,
                            circle.pos[0], circle.pos[1], circle.pos[2], DistVector(circle.pos, CharaMain.pos));
                return;
            }
        }

        std::printf("coop-debug: no free trap circle slot\n");
        return;
    }

    if (std::string(mode) == "chest") {
        float best = 1.0e9f;
        int   chosen = -1;

        for (int i = 0; i < 48; i++) {
            if (NowDngMap->events[i].kind != DNG_EVENT_TREASURE_BOX) {
                continue;
            }

            float distance = DistVector(NowDngMap->events[i].pos, CharaMain.pos);

            if (distance < best) {
                best = distance;
                chosen = i;
            }
        }

        done = true;

        if (chosen == -1) {
            std::printf("coop-debug: no chest on the floor\n");
            return;
        }

        const float *event = NowDngMap->events[chosen].pos;

        for (int axis : {0, 1, 2}) {
            CurBody().pos[axis] = event[axis];
        }

        CurBody().chara->frame->SetPosition(CurBody().pos);
        std::printf("coop-debug: partner placed on chest event %d (box %d, reach %.0f), player %.0f from it\n", chosen,
                    NowDngMap->events[chosen].index, NowDngMap->events[chosen].radius, best);
        return;
    }
    if (std::string(mode) != "wake") {
        return;
    }
    // coop-fx51e (g-monster-body on a fixture): not before a state fixture is put back, which would undo it.
    if (NetplayStateLoadPending()) {
        return;
    }

    float best = 1.0e9f;
    int   chosen = -1;

    for (int i = 0; i < 16; i++) {
        float position[4];

        if (NowMonstorUnit->monster[i].state != 1) {
            continue;
        }

        NowMonstorUnit->chara[i][0].GetPosition(position);
        float distance = DistVector(position, CharaMain.pos);

        if (distance < best) {
            best = distance;
            chosen = i;
        }
    }

    if (chosen == -1) {
        return;
    }

    float monster_position[4];
    float reach = NowMonstorUnit->monster[chosen].clip_distance - 40.0f;

    NowMonstorUnit->chara[chosen][0].GetPosition(monster_position);

    float along = best - reach;

    if (along <= 0.0f || along > kLeashDistance - 20.0f) {
        return;
    }

    done = true;

    for (int axis : {0, 2}) {
        CurBody().pos[axis] = CharaMain.pos[axis] + (monster_position[axis] - CharaMain.pos[axis]) * along / best;
    }

    CurBody().pos[1] = CharaMain.pos[1] + 20.0f;
    CurBody().chara->frame->SetPosition(CurBody().pos);
    std::printf("coop-debug: partner placed %.0f from monster %d (wakes at %.0f), player %.0f from it\n", reach, chosen,
                NowMonstorUnit->monster[chosen].clip_distance, best);
}

// Test hook (DC_COOP_PLACE=chestside:<dx>:<dz>): pad 2's Cross, with the partner away from the closed
// chest nearest the player, puts the partner dx, dz from that chest's event point (where Cross reaches
// it) and does nothing else; the next Cross opens it from there, as if the partner had walked up from
// that side. Again after a resync put it back beside the player. A press, not a tick, so linked copies
// (which see pad 2's presses on the same tick) place it alike. True when it took the press.
bool PlaceBesideChest() {
    static const char *mode = TestEnv("DC_COOP_PLACE");
    float              dx = 0.0f;
    float              dz = 0.0f;

    if (mode == nullptr || !CoopPlainPlay() || std::sscanf(mode, "chestside:%f:%f", &dx, &dz) != 2) {
        return false;
    }

    // coop-kocatchup (q-chest-face-xiao red under load, 2026-11-03): a monster hit her as she came, and her hurt motion's
    // knock-back went on after the placement, 16 from the event, past the chest's reach, so every Cross after it shot.
    // A partner who walked up was not reeling: a Cross during the hurt motion is hers (it does nothing then), the next
    // one places her.
    // DC_COOP_TEST_PLACE_BLOW=1 (q-chest-face -PlaceBlow): the first press that would place her starts her flinch first, so the
    // case comes on every run. Knocked back across her side of the chest at 0.66 (the red run's blow was 1.0 and slid her 16
    // in its 19 ticks): some 9, which leaves her past the chest's reach (8) but inside twice its radius, where this hook no
    // longer places her again, as the red run's 15.5 did.
    COOP_LOCAL_FN(test) static bool blown = false;

    if (BodyHurt()) {
        return false;
    }

    // The chest is picked once and kept: once it is open, no more placing (the test's look after the
    // opening must find the partner where the opening left it).
    COOP_LOCAL_FN(test) static int target = -1;
    float      best = 1.0e9f;
    int        chosen = target;

    for (int i = 0; target == -1 && i < 48; i++) {
        const TREASURE_BOX &box = NowDngMap->boxes[NowDngMap->events[i].index];

        // Not a trapped large chest: that one still runs retail's presentation with the player.
        if (NowDngMap->events[i].kind != DNG_EVENT_TREASURE_BOX || box.closed == 0 || (box.kind == TREASURE_BOX_LARGE && box.trap_no != 0)) {
            continue;
        }

        float distance = DistVector(NowDngMap->events[i].pos, CharaMain.pos);

        if (distance < best) {
            best = distance;
            chosen = i;
        }
    }

    target = chosen;

    if (chosen == -1 || NowDngMap->events[chosen].kind != DNG_EVENT_TREASURE_BOX || NowDngMap->boxes[NowDngMap->events[chosen].index].closed == 0 ||
        DistVector(NowDngMap->events[chosen].pos, CurBody().pos) <= 2.0f * NowDngMap->events[chosen].radius) {
        return false;
    }

    const float *box = NowDngMap->boxes[NowDngMap->events[chosen].index].pos;
    const float *event = NowDngMap->events[chosen].pos;

    CurBody().pos[0] = event[0] + dx;
    CurBody().pos[2] = event[2] + dz;
    CurBody().chara->frame->SetPosition(CurBody().pos);
    // On stderr with the netplay lines, so a test can tell a desync before the placement from one after.
    std::fprintf(stderr, "coop-debug: partner placed beside chest event %d at %.1f %.1f %.1f (box %d at %.1f %.1f %.1f, reach %.0f), "
                "%.1f %.1f from the event, partner y %.1f\n",
                chosen, event[0], event[1], event[2], NowDngMap->events[chosen].index, box[0], box[1], box[2],
                NowDngMap->events[chosen].radius, dx, dz, CurBody().pos[1]);
    return true;
}

// coop-monsterpush test line (DC_COOP_SEEK=into): how far her place is inside an awake monster's body (flat, the body below her
// head; negative: outside), the deepest over the floor's monsters; -1000 for none. The body: 6 plus its body radius round the
// monster; with retail set, as CMonstorUnit::MoveCheck draws it (a monster with effect bodies has 6 plus each one's radius round
// it instead: they follow its motions, so an attack's swing moves them into her while she stands). which and reach: the deepest
// body's monster and its 6 plus radius.
bool MonsterWalkLogged() {
    static const bool on = TestEnvIs("DC_COOP_SEEK", "into");
    return on;
}

float MonsterBodyDepth(const float *pos, bool retail, int *which = nullptr, float *reach = nullptr) {
    float deepest = -1000.0f;

    if (!MonsterWalkLogged()) {
        return deepest;
    }

    auto body = [&](int i, const float *center, float radius) {
        float dx = center[0] - pos[0];
        float dz = center[2] - pos[2];
        float depth = 6.0f + radius - sqrtf(dx * dx + dz * dz);

        if (center[1] < 18.0f + pos[1] && depth > deepest) {
            deepest = depth;

            if (which != nullptr) {
                *which = i;
            }

            if (reach != nullptr) {
                *reach = 6.0f + radius;
            }
        }
    };

    for (int i = 0; i < 16; i++) {
        const MONSTOR &monster = NowMonstorUnit->monster[i];

        if (monster.state != 2 || monster.revealed == 0 || monster.hp <= 0) {
            continue;
        }

        if (!retail || NowMonstorUnit->effect3[i].count == 0) {
            float position[4];

            NowMonstorUnit->chara[i][0].GetPosition(position);
            body(i, position, monster.body_radius);
        } else {
            for (int j = 0; j < NowMonstorUnit->effect3[i].count; j++) {
                body(i, NowMonstorUnit->effect3[i].position[j], NowMonstorUnit->effect3[i].radius[j]);
            }
        }
    }

    return deepest;
}

// Every 30 of her steps: her place, the nearest monster's, how deep she is in its body round it, the deepest yet, the steps of
// her own that took her deeper into a body as retail's check draws it (before: from before the step's check; after: its end)
// and the steps she stood at a body (within 4). On stderr, both copies.
void MonsterWalkLog(float before, float after, const float *step) {
    COOP_LOCAL_FN(log) static int   steps = 0;
    COOP_LOCAL_FN(log) static int   deeper = 0;
    COOP_LOCAL_FN(log) static int   at_body = 0;
    COOP_LOCAL_FN(log) static float deepest = -1000.0f;

    if (!MonsterWalkLogged() || CurBody().down > 0) {
        return;
    }

    float in = MonsterBodyDepth(CurBody().pos, false);

    steps++;

    if (after > 0.0f && after > before + 0.01f) {
        int   which = -1;
        float at[4] = {0.0f, 0.0f, 0.0f, 0.0f};

        deeper++;
        MonsterBodyDepth(CurBody().pos, true, &which);

        if (which >= 0) {
            NowMonstorUnit->chara[which][0].GetPosition(at);
        }

        // Why the check let it through: her step before it, both heights, the monster's state and effect bodies.
        std::fprintf(stderr,
                     "coop: test: P2 step %d went deeper %.2f -> %.2f: step (%.2f %.2f %.2f), she y %.1f, monster %d y %.1f state %d "
                     "revealed %d effect bodies %d\n",
                     steps, before, after, step[0], step[1], step[2], CurBody().pos[1], which, at[1],
                     which >= 0 ? NowMonstorUnit->monster[which].state : -1, which >= 0 ? NowMonstorUnit->monster[which].revealed : 0,
                     which >= 0 ? NowMonstorUnit->effect3[which].count : -1);
    }

    at_body += in > -4.0f;
    deepest = std::max(deepest, in);

    if (steps % 30 != 0) {
        return;
    }

    int   which = -1;
    float reach = 0.0f;
    float now = MonsterBodyDepth(CurBody().pos, false, &which, &reach);
    float at[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    if (which >= 0) {
        NowMonstorUnit->chara[which][0].GetPosition(at);
    }

    std::fprintf(stderr,
                 "coop: test: P2 walks into monsters at step %d: she at (%.1f %.1f), monster %d at (%.1f %.1f) body %.1f, in %.2f, "
                 "deepest %.2f, her steps deeper %d, at a body %d\n",
                 steps, CurBody().pos[0], CurBody().pos[2], which, at[0], at[2],
                 reach, now, deepest, deeper, at_body);
}

// coop-six6 (wave 6 #6): whether a body stands on this floor for the others' walls and keep-apart. A body's draw mark is cleared as the
// floor's step begins, before the bodies step, so one stepped later read "gone" to those before it: they walked through it and never kept
// apart from it. Each is what it was as the tick began (one tick old at most, alike on every copy) till its own step shows it again.
// DC_COOP_MUTATE=wall_partner_only (twin): the draw mark alone, as before. (coop-onepath S2: every body's; it was the pair partner's alone.)
// Written on every floor tick before any read of it (CoopStep), so a copy's own: no state set carries it.
bool g_shown_at_start[kMaxPlayers] = {};
COOP_LOCAL(g_shown_at_start, "coop-onepath S2: each body's shown mark as the floor's tick began, written each floor tick before its reads");

} // namespace

// coop-sixlintdown (Jep 11-24, same rules for everyone): whether body slot plays here. coop-onepath S2: one rule for every joiner 2-6,
// NetplayJoinerPlays (it was the pair partner's "whenever linked" beside the seats' copies); player 1's slot while his walk-in is a walker of
// her scene's (EntranceWalkByPartner: his body stepped and drawn in his own slot).
bool coop::BodySlotPlays(int slot) {
    const coop::MaybePlayer player = coop::PlayerFromWire(slot + 1);

    return player == coop::kHost ? EntranceWalkByPartner() : NetplayJoinerPlays(player);
}

// coop-stayer36c: a player's body plays here: player 1, the pair partner (player 2 unless another linked first) or a seat in the copies.
bool coop::PlayerBodyPlays(coop::MaybePlayer player) {
    return player.host() || NetplayJoinerPlays(player); // (coop-onepath S1: one rule for every joiner)
}

bool coop::PlayerBodyPlays(int player) {
    return PlayerBodyPlays(coop::PlayerFromWire(player));
}

// coop-stayer36c: the body a stayer merge's handover makes "the partner": a joiner's copy its own player's, the host the body beside him
// (StepBesideSlot). coop-onepath S2: the step's slot and this were the pair partner's (NetplayPairPartner); kept by these names till their
// callers in other files move (coop_audio, coop_menu, coop_town, coop_worlds: the integrator's merge), then gone.
int coop::PairStepPlayer() {
    return StepBesideSlot() + 1;
}

int coop::PairBodySlot() {
    return OwnOrBesideSlot();
}

int coop::OwnOrBesideSlot() {
    const coop::MaybePlayer local = coop::LinkPlayer();

    return local.joiner() ? local.get().slot() : StepBesideSlot();
}

bool coop::BodyLoaded(int slot) {
    if (slot < 0 || slot >= kMaxPlayers) {
        return false;
    }
    if (Mutated("own_object_reads")) {
        return g_bodies[slot].chara != nullptr && g_bodies[slot].loaded_chara >= 0; // (the twin: this copy's object, as before)
    }
    return slot + 1 != NoBodySlotPlayer() && g_bodies[slot].loaded_chara >= 0;
}

static CCharacter *LoadedObject(int slot) { // (the record loaded: its object, saying once when this copy has none)
    CCharacter *object = coop::g_bodies[slot].chara;

    if (object == nullptr) {
        COOP_LOCAL_FN(log) static std::uint8_t said = 0;

        if ((said & (1u << slot)) == 0) {
            said |= (std::uint8_t) (1u << slot);
            std::fprintf(stderr, "coop: OWN OBJECT: player %d's body is loaded by its record (member %d) but this copy has no object for it [link tick %lld]\n",
                         slot + 1, coop::g_bodies[slot].loaded_chara, (long long) NetplayLinkTick());
        }
    }
    return object;
}

CCharacter *coop::BodyObject(int slot) {
    return BodyLoaded(slot) ? LoadedObject(slot) : nullptr;
}

CCharacter *coop::HandOverBodyObject(int slot) {
    if (Mutated("handover_body_gated")) {
        return BodyObject(slot);
    }
    return slot >= 0 && slot < kMaxPlayers && g_bodies[slot].loaded_chara >= 0 ? LoadedObject(slot) : nullptr;
}

bool coop::CurBodyLoaded() {
    return BodyLoaded(CurSlot());
}

CCharacter *coop::CurBodyObject() {
    return BodyObject(CurSlot());
}

bool coop::BodyStands(int slot) {
    const Partner &body = g_bodies[slot];

    // (coop-ownobjsweep: a body by shared state, BodyLoaded; it read the copy's own object: a wall or a place from a body one copy alone held)
    return BodyObject(slot) != nullptr && (body.visible || (slot >= 0 && slot < kMaxPlayers && g_shown_at_start[slot] && !Mutated("wall_partner_only")));
}

namespace {

// coop-six6 test hook (DC_COOP_TEST_SEAT_WALK_INTO=<p>:<q>:<K>): from the Kth tick after the fixture's load, for 300 ticks, player p's
// body (3-6) is steered at player q's body (2-6) by its stick as its walk reads it, every copy alike (a second's walk away first, for a
// run-up); every 30 ticks both places, the flat distance, the nearest it has come and q's body width.
// coop-v04-doorstuck test hook (DC_COOP_TEST_ARRIVAL_STICK=1): from 30 link ticks after the test joiner's arrival walk ended (where
// ArrivalStand stood it), its stick is held 60 ticks each way of four (the floor's +x, +z, -x, -z), every copy alike; each way's line says
// how far its body went, the last the most of the four (a body stood where the game's walk cannot take it anywhere goes nowhere).
// coop-v04-scenejoin: =floor, from 30 link ticks after the floor's play started instead (a join into his floor's opening scene has no
// arrival walk of hers); =floor:1, the game's player's stick (player 1, his pad port 0: ArrivalStickGamePadForTest). Each way's line also
// gives the walker's step state as its step reads it (ActorStepSay; from coop-floorjoinstuck's row hook).
// One run of the four ways (shared by the body's hook and the game pad's): steps ticks into it, pos the walker's place, its step state by
// step_slot; false outside the run, else the way's floor direction in (mx, mz).
bool StickWayForTest(long long steps, const float *pos, int step_slot, float &mx, float &mz) {
    COOP_LOCAL_FN(test) static float from[2] = {0.0f, 0.0f};
    COOP_LOCAL_FN(test) static float most = 0.0f;

    if (steps < 0 || steps > 240) {
        return false;
    }
    const int way = (int) (steps / 60);

    if (steps % 60 == 0) {
        if (way > 0) {
            const float went = std::hypot(pos[0] - from[0], pos[2] - from[1]);

            most = std::max(most, went);
            std::fprintf(stderr, "coop: test: the stick's player after its arrival, way %d: from (%.1f %.1f) to (%.1f %.1f %.1f), went %.1f; step %s\n", way - 1,
                         from[0], from[1], pos[0], pos[1], pos[2], went, coop::ActorStepSay(step_slot).c_str());
        }
        if (way == 4) {
            std::fprintf(stderr, "coop: test: the stick's player after its arrival went at most %.1f of the four ways\n", most);
            return false;
        }
        from[0] = pos[0];
        from[1] = pos[2];
    }
    static const float kWays[4][2] = {{1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}};

    mx = kWays[way][0];
    mz = kWays[way][1];
    return true;
}

void ArrivalStickForTest(float angle, float &lx, float &ly) {
    static const bool  on = TestEnvOn("DC_COOP_TEST_ARRIVAL_STICK");
    static const char *spec = TestEnvOr("DC_COOP_TEST_ARRIVAL_STICK", "");
    static const bool  floor = on && std::strcmp(spec, "floor") == 0;

    if (!on || std::strcmp(spec, "floor:1") == 0 || coop::BodyPlayerNo() != coop::TestJoiner()) {
        return;
    }
    const long long stood = floor ? CoopWorldsFloorStartedTick() : coop::ArrivalStoodTick(coop::BodyPlayerNo());
    float           mx = 0.0f, mz = 0.0f;

    if (!StickWayForTest(stood < 0 ? -1 : NetplayLinkTick() - stood - 30, CurBody().pos, coop::BodyPlayerNo().slot(), mx, mz)) {
        return;
    }
    lx = mx * cosf(angle) - mz * sinf(angle);
    ly = mx * sinf(angle) + mz * cosf(angle);
}

void SeatWalkIntoForTest(float angle, float &lx, float &ly) {
    static const char *spec = TestEnv("DC_COOP_TEST_SEAT_WALK_INTO");

    if (spec == nullptr || coop::BodyPlayerNo() != coop::TestNamedPlayer(std::atoi(spec)) || std::strchr(spec, ':') == nullptr || !NetplayStateFileLoaded() || NetplayStateLoadPending()) {
        return;
    }
    const coop::MaybePlayer q = coop::TestNamedPlayer(std::atoi(std::strchr(spec, ':') + 1));
    const char *third = std::strchr(std::strchr(spec, ':') + 1, ':');
    const int   at = third != nullptr ? std::atoi(third + 1) : 60;
    COOP_LOCAL_FN(test) static int  ticks = 0;
    COOP_LOCAL_FN(test) static float nearest = 0.0f;

    if (!q.joiner() || q == coop::BodyPlayerNo()) {
        return;
    }
    const Partner &other = g_bodies[BodySlotOf(q.get())];
    const int      steps = ticks++ - at;

    if (steps < 0 || steps >= 300 || other.chara == nullptr) {
        return;
    }
    const float dx = other.pos[0] - CurBody().pos[0], dz = other.pos[2] - CurBody().pos[2];
    const float flat = std::hypot(dx, dz);

    nearest = steps <= 60 ? flat : std::min(nearest, flat);
    if (steps % 30 == 0) {
        std::fprintf(stderr, "seats: test: player %d walks into player %d at step %d: it at (%.1f %.1f %.1f), they at (%.1f %.1f %.1f), %.1f flat, nearest %.1f, their width %.1f\n",
                     coop::BodyPlayerNo().n(), q.n(), steps, CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], other.pos[0], other.pos[1], other.pos[2], flat, nearest,
                     other.chara->body_width);
    }
    if (flat < 0.5f) {
        lx = ly = 0.0f;
        return;
    }
    const float away = steps < 60 ? -1.0f : 1.0f;
    const float mx = away * dx / flat, mz = away * dz / flat;

    lx = mx * cosf(angle) - mz * sinf(angle);
    ly = mx * sinf(angle) + mz * cosf(angle);
}

#include "coop/coop_core_walk.ipp" // (the test walker and the test hooks' places)
#include "coop/coop_core_joiner.ipp" // (the joiners' bodies and seats)
}
// coop-v04-scenejoin test hook (DC_COOP_TEST_ARRIVAL_STICK=floor:1, from coop-floorjoinstuck's row): the four ways for the game's player
// (player 1 together, its pad port 0, MenuFilterPort) from 30 link ticks after the floor's start, once a tick: his stick pushed full, each
// way a screen direction (right, up, left, down), its line his place as the step left it.
void ArrivalStickGamePadForTest(int &lx, int &ly) {
    static const bool resident = std::strcmp(TestEnvOr("DC_COOP_TEST_ARRIVAL_STICK", ""), "floor:1") == 0;
    COOP_LOCAL_FN(test) static long long tick = -1;
    COOP_LOCAL_FN(test) static float     mx = 0.0f, mz = 0.0f;
    COOP_LOCAL_FN(test) static bool      held = false;

    if (!resident || mode != GAME_MODE_DUNGEON || CoopWorldsFloorStartedTick() < 0) {
        return;
    }
    if (tick != NetplayLinkTick()) {
        tick = NetplayLinkTick();
        held = StickWayForTest(tick - CoopWorldsFloorStartedTick() - 30, CharaMain.pos, 0, mx, mz);
    }
    if (held) {
        lx = (int) (128.0f + 127.0f * mx);
        ly = (int) (128.0f - 127.0f * mz);
    }
}

int SeatEnteringSlot() {
    return g_seat_enters;
}
} // namespace coop
