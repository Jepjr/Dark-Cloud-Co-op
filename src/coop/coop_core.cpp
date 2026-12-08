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
#include <utility>
#include <vector>
#include <cmath>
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
#include "coop/coop_party.hpp"
#include "coop/coop_wheel.hpp"
#include "coop/coop_prompt.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_georama.hpp"
#include "coop/coop_worlds.hpp" // coop-worlds
#include "coop/coop_state.hpp"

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
        std::fwrite(g_log_held_text.data(), 1, g_log_held_text.size(), stdout);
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
        const char *v = std::getenv("DC_QA_LOG_COST_MS");
        return v != nullptr ? std::atoi(v) : 0;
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

    COOP_LOCAL_FN(log) static std::mutex lock;
    COOP_LOCAL_FN(log) static bool       line_start = true; // (one stream: DC_QA_ONE_STREAM)
    std::lock_guard<std::mutex> hold(lock);
    std::string out;
    char        stamp[24];
    const int   stamp_size = std::snprintf(stamp, sizeof stamp, "f%lld ", g_log_frame.load(std::memory_order_relaxed));

    out.reserve(text.size() + 32);
    for (const char c : text) {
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
            return size;
        }
    }
    std::fwrite(out.data(), 1, out.size(), stream);
    return size;
}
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
    std::fwrite(text.data(), 1, (std::size_t) size, stream);
    return size;
}
#endif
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
    // joiner, DC_COOP_TEST_SEATS=3=Kim at --seat 3, was the joiner itself). DC_COOP_MUTATE=seatof_one_way (twin): 2 alone mapped.)
    return named == 2 ? TestJoinerPlayer() : named == TestJoinerPlayer() && named != 2 && !coop::Mutated("seatof_one_way") ? 2 : named;
}

coop::MaybePlayer coop::TestJoiner() {
    return coop::PlayerFromWire(TestJoinerPlayer()); // sixlint: a test's setting (DC_NETPLAY_TEST_SEAT)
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
    sum.Add(b.since_attack), sum.Add(b.swings), sum.Add(b.invincible), sum.Add(b.down), sum.Add(b.stand_in_life), sum.Add(b.ground);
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
COOP_SHARED_SUM(g_bodies, BodySum);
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
COOP_SHARED_SUM(g_own, OwnSum, carried); // (wr-rawarena: plain values: a resync carries them, every player's pick too)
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
        std::fputs(said, stderr);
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
        std::fputs(now.empty() ? "coop: no gamepads\n" : now.c_str(), stderr);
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

                // DC_COOP_MEMBER_EVENT=N: the event becomes member N's (no early floor has one), for the test.
                if (const char *member = TestEnv("DC_COOP_MEMBER_EVENT")) {
                    data.event->chara_no = std::atoi(member);
                }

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
    // one places her. DC_COOP_MUTATE=place_hurt (twin): placed in the hurt motion, as before.
    // DC_COOP_TEST_PLACE_BLOW=1 (q-chest-face -PlaceBlow): the first press that would place her starts her flinch first, so the
    // case comes on every run. Knocked back across her side of the chest at 0.66 (the red run's blow was 1.0 and slid her 16
    // in its 19 ticks): some 9, which leaves her past the chest's reach (8) but inside twice its radius, where this hook no
    // longer places her again, as the red run's 15.5 did.
    COOP_LOCAL_FN(test) static bool blown = false;

    if (!blown && TestEnvOn("DC_COOP_TEST_PLACE_BLOW") && HasMotion(6)) {
        const float length = std::sqrt(dx * dx + dz * dz);

        blown = true;
        CurCombat().blow[0] = 0.66f * (length > 0.0f ? dz / length : 0.0f);
        CurCombat().blow[1] = 0.0f;
        CurCombat().blow[2] = 0.66f * (length > 0.0f ? -dx / length : 1.0f);
        BeginHurt(6, 3);
        std::fprintf(stderr, "coop-debug: test: her flinch at the placement's press, knock-back (%.2f %.2f)\n", CurCombat().blow[0], CurCombat().blow[2]);
    }
    if (CurCombat().hurt != 0 && !Mutated("place_hurt")) {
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
bool coop::PlayerBodyPlays(int player) {
    return player == 1 || NetplayJoinerPlays(coop::PlayerFromWire(player)); // (coop-onepath S1: one rule for every joiner)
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

bool coop::BodyStands(int slot) {
    const Partner &body = g_bodies[slot];

    return body.chara != nullptr && (body.visible || (slot >= 0 && slot < kMaxPlayers && g_shown_at_start[slot] && !Mutated("wall_partner_only")));
}

namespace {

// coop-six6 test hook (DC_COOP_TEST_SEAT_WALK_INTO=<p>:<q>:<K>): from the Kth tick after the fixture's load, for 300 ticks, player p's
// body (3-6) is steered at player q's body (2-6) by its stick as its walk reads it, every copy alike (a second's walk away first, for a
// run-up); every 30 ticks both places, the flat distance, the nearest it has come and q's body width.
void SeatWalkIntoForTest(float angle, float &lx, float &ly) {
    static const char *spec = TestEnv("DC_COOP_TEST_SEAT_WALK_INTO");

    if (spec == nullptr || coop::BodyPlayerNo().n() != std::atoi(spec) || std::strchr(spec, ':') == nullptr || !NetplayStateFileLoaded() || NetplayStateLoadPending()) {
        return;
    }
    const int   q = std::atoi(std::strchr(spec, ':') + 1);
    const char *third = std::strchr(std::strchr(spec, ':') + 1, ':');
    const int   at = third != nullptr ? std::atoi(third + 1) : 60;
    COOP_LOCAL_FN(test) static int  ticks = 0;
    COOP_LOCAL_FN(test) static float nearest = 0.0f;

    if (q < 2 || q > kMaxPlayers || q == coop::BodyPlayerNo().n()) {
        return;
    }
    const Partner &other = g_bodies[BodySlotOf(q)];
    const int      steps = ticks++ - at;

    if (steps < 0 || steps >= 300 || other.chara == nullptr) {
        return;
    }
    const float dx = other.pos[0] - CurBody().pos[0], dz = other.pos[2] - CurBody().pos[2];
    const float flat = std::hypot(dx, dz);

    nearest = steps <= 60 ? flat : std::min(nearest, flat);
    if (steps % 30 == 0) {
        std::fprintf(stderr, "seats: test: player %d walks into player %d at step %d: it at (%.1f %.1f %.1f), they at (%.1f %.1f %.1f), %.1f flat, nearest %.1f, their width %.1f\n",
                     coop::BodyPlayerNo().n(), q, steps, CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], other.pos[0], other.pos[1], other.pos[2], flat, nearest,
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

// coop-six wave 2d: the walk of the body in scope (CurBody): the partner body's (slot 1, player 2's pad through the game's port 2)
// as before, or a test seat's (players 3-6: its own agreed pad, the floor's axes for its stick, as no camera of its own is stepped).
// What runs once a tick whoever walks (player 1's ring, the prompt step, the test hooks) runs with the partner body alone; what
// players 3-6 do not do yet (fight, pick up, key picks, their wheel, a steal's arrival) waits for those modules' own per-player waves.
void Walk() {
    const bool partner_body = coop::BodyPlayerNo() == coop::PlayerNum{2}; // sixlint: once a tick (the ring, the prompt step, the test hooks: with the first body)
    const int  me = coop::BodyPlayerNo().n();
    SoundFrom sound_from(CurBody().pos); // coop-soundpt: her step's sounds come from where she stands
    // coop-seat3r2: the joiner's test hooks run with the joiner's body at its seat (TestJoiner); they ran with player 2's alone and at
    // --seat 3 never placed anyone. DC_COOP_MUTATE=walkhooks_two (twin): player 2's body alone, as before.
    if (Mutated("walkhooks_two") ? partner_body : coop::BodyPlayerNo() == coop::TestJoiner()) {
        PlaceForWakeTest();
        SwitchHitTest(); // G11b
        KeyDoorTest(); // coop-p2keys
    }
    if (!partner_body) {
        SeatGateKeyTest(); // coop-six6: test hook DC_COOP_TEST_SEAT_GATEKEY (players 3-6 at the gate's lock)
    }
    // Linked copies (game.netplay) both read the second player's pad as the two agreed on it.
    InputPadState linked;
    // (coop-onepath S3: every walker's lane, one read for players 2-6 (its own menu's, presentation's and scene's holds are the routing's);
    // with no link, its own controller at the couch's input edge. Player 2 read the routing's port 1, players 3-6 their bare agreed pads.)
    InputPadState        pad = NetplayJoinerPad(coop::BodyPlayerNo(), linked) ? linked : NetplayCouchPad(coop::BodyPlayerNo());
    bool                 menu = partner_body && MenuHoldsPartner(pad); // coop-menus: P2's overlay holds the partner
    // coop-six6: a question that holds players 3-6 (the trade question asking or asked: CoopWorldsQuestionHolds) holds their body as it
    // holds hers (MenuHoldsPartner): it stands, its combat let go. DC_COOP_MUTATE=trade_two_only (twin): never.
    // coop-six6 (wave 6 leftovers): and their own pause, as hers holds her (it walked on paused). DC_COOP_MUTATE=seat_pause_walks (twin).
    // coop-p12sweep: and a Toan story scene it plays as the game's player (CoopWorldsStoryTaker): its body, the old game's player's member,
    // stands where it stood (player 2's port is at rest for it in NetplayRoute; players 3-6's agreed pads drove it on).
    if (!partner_body && ((CoopWorldsQuestionHolds(me - 1) && !Mutated("trade_two_only")) || (PausePlayer(me) && !Mutated("seat_pause_walks")) ||
                          me == CoopWorldsStoryTaker())) {
        CombatCancel(pad.buttons);
        pad = InputPadState{};
        pad.connected = true;
        menu = true;
    }
    float                lx = Stick(pad.left_x);
    float                ly = Stick(pad.left_y);
    if (partner_body) {
        CamTestStick(lx, ly); // coop-strafe: the strafe check's stick (DC_COOP_CAMTEST=strafe)
    }
    bool                 cross = (pad.buttons & kInputCross) != 0;
    bool                 pressed = cross && !CurOwn().cross_held;
    CCharacter          *partner = CurBody().chara;
    CFrameVu1           *frame = (CFrameVu1 *) partner->frame;

    CurOwn().cross_held = cross;

    if (pressed && PlaceBesideChest()) { // test hook (DC_COOP_PLACE=chestside; coop-six: any body's Cross)
        pressed = false;
    }
    StepHerLock(); // coop-lockon1118: her lock-on kept or let go by player 1's rule, every tick (whatever holds her)
    if (partner_body) {
        PartnerWeaponWarning(); // coop-soundpt: her weapon about to break, on her copy
        StepWheel(pad); // coop-party: pad 2's character wheel (her Select; coop-wheelcrash)
    } else {
        if (!Mutated("wear_partner_slot")) {
            PartnerWeaponWarning(); // coop-six6: players 3-6's worn weapon beeps on their own copy, as hers (twin wear_partner_slot: none)
        }
        if (!Mutated("wheel_two_only")) {
            StepWheel(pad); // coop-six6: players 3-6's own character wheel, as hers (DC_COOP_MUTATE=wheel_two_only, twin: none)
        }
    }
    // Test hook (DC_COOP_TEST_UNHURT=1, t-wheel): neither player takes a blow, so the floor's monsters cannot knock either
    // out of play (a blow's recoil holds Select's wheel shut, as retail's). DC_COOP_TEST_UNHURT=p2 (q-chest-face): player 2
    // only, so a row whose setup needs player 1 knocked out by the floor's monsters keeps that.
    COOP_TEST_SWITCH(bool, unhurt, TestEnvOn("DC_COOP_TEST_UNHURT"));
    COOP_TEST_SWITCH(bool, hers_only, TestEnvIs("DC_COOP_TEST_UNHURT", "p2"));
    // (coop-six6: DC_COOP_TEST_UNHURT=p2:<T>: hers throughout, his from link tick T on: a row that has him knocked out first, then needs
    // him unhurt through what follows, every copy alike)
    static const char     *unhurt_spec = TestEnv("DC_COOP_TEST_UNHURT");
    static const long long his_from = unhurt_spec != nullptr && std::strncmp(unhurt_spec, "p2:", 3) == 0 ? std::atoll(unhurt_spec + 3) : -1;

    if (unhurt) {
        if (!hers_only && (his_from < 0 || NetplayLinkTick() >= his_from)) {
            BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
        }
        CurBody().invincible = std::max(CurBody().invincible, 2);
    }
    bool picking = false;

    // coop-p12sweep2: player 1's own ring steps once a tick with the pair partner's walk, whoever the pair partner is (it was player 2's body's
    // alone: with player 3 the host's pair partner his ring never stepped, his Select opened nothing). DC_COOP_MUTATE=ownwheels_slot_two (twin).
    if (Mutated("ownwheels_slot_two") ? partner_body : me == NetplayPairPartner()) {
        if (InputPadState one; NetplayPlayerPad(coop::kHost, one)) {
            StepPlayerWheel(one); // coop-wheelcrash: player 1's own ring (his Select, linked)
        }
    }
    if (partner_body) {
        picking = StepKeyPick(pad); // coop-keypick: her key picker at a gate's lock holds her, the game plays on
    } else {
        picking = StepKeyPickFor(me, pad); // coop-six6: players 3-6's own pickers, as hers (opened only for a player with a copy of its own)
    }
    picking = StepUsePrompt(me, pad) || picking; // coop-p2prompt: her chest's or gate's prompt holds her, the game plays on (coop-six: any body's)
    picking = DoorRefusing(me) || picking;       // coop-skeldoor: her wrong item's refusal at a key door holds her
    if (partner_body && Mutated("once_on_body_two")) {
        StepPrompt(); // (the twin: on player 2's body's walk alone, as before: CoopStep steps it now)
    }
    if (partner_body || !Mutated("wheel_two_only")) {
        StepSwap(pad); // coop-party (coop-six6: players 3-6's L3 swap, as hers)
    }

    // coop-wr-hold (same rules): the world's hold stands this body's play step as it stands player 1's (movechara: retail's pause runs
    // none of the play step). A presentation's hold leaves driveStepHold off, so the walk runs under it for every body, the opener's
    // for its presentation; a body held beside it (paused, in a menu, a question, a prompt or a ring) steps only what is its own
    // above (its ring, picker, prompt) and stands: its counts (invincible frames, its shots, its flinch) with it. Its invincible frames
    // were stood alone (coop-recoilhold) and the rest ran on. DC_COOP_MUTATE=held_play_step (twin): its step runs on, as before.
    if (PauseWorldHolds() && !PartnerPresenting() && !Mutated("held_play_step")) {
        return;
    }
    CurBody().since_attack = std::min(CurBody().since_attack + 1, 3600);
    if (CurBody().invincible > 0) {
        CurBody().invincible--;
    }
    StepShots();

    bool hurt = StepHurt(); // coop-p2hurt: a blow's flinch or knockdown holds her until it has played

    // coop-p2actions: the press that closed her picker or her prompt is not combat's (her Circle or Triangle closed it while combat
    // was not stepped, so its own last buttons were from before: a new press, a lock-on or her panel, one tick later).
    InputPadState combat_pad = pad;

    combat_pad.buttons &= ~(KeyPickHeldAfter(me) | (Mutated("pick_press_leaks") ? 0 : UsePromptHeldAfter(me)));

    // (coop-serve, DC_COOP_DEBUG: her stick held but her walk held back, and by what, once a second: a job after her Atla
    // job left her standing, 2026-11-01)
    const bool  stick_held = lx != 0.0f || ly != 0.0f;
    const char *held_by = nullptr;

    // Down, the partner lies still until it gets up (StepDown has the revive rule). // coop-party
    if (StepDown() || StepBusy(pad) || hurt) { // coop-party: StepBusy holds it still while it opens a chest
        lx = ly = 0.0f;
        held_by = CurBody().down > 0 ? "down" : hurt ? "hurt" : "busy";
    } else if (menu || picking) { // coop-menus, coop-keypick
        lx = ly = 0.0f;
        held_by = menu ? "menu" : "picking";
    } else if (CombatInput(combat_pad, pressed)) { // coop: combat (swings, charge, lock-on, aim, items, panel; coop-six: any body's)
        lx = ly = 0.0f;
        held_by = "combat";
    }
    if (COOP_LOCAL_FN(log) static int said = 0; CoopDebug() && stick_held && held_by != nullptr && ++said % 60 == 1) {
        std::fprintf(stderr, "coop-debug: p2 stick held, her walk held by %s (busy %d attacking %d)\n", held_by, (int) CurBody().busy,
                     (int) CurBody().attacking);
    }
    if (held_by != nullptr) {
    } else if (CurCombat().guard != 0) { // coop-swapfix: guarding, it walks slowly, as the player does
        lx *= 0.4f;
        ly *= 0.4f;
    }

    // coop: cameras. coop-wave3: the steer row, the yaw her own copy's camera had as her pad was read. coop-six5 F0b: players 3-6 theirs
    // (their own copy's camera), the floor's axes for a test seat (BodySteerAngle).
    float angle = BodySteerAngle(PartnerCameraAngleH());
    SeatWalkIntoForTest(angle, lx, ly); // coop-six6 test hook (DC_COOP_TEST_SEAT_WALK_INTO)
    float move_x = lx * cosf(angle) + ly * sinf(angle);
    float move_z = ly * cosf(angle) - lx * sinf(angle);

    // Test hook (DC_COOP_SEEK): with the stick at rest the partner turns to the nearest monster taking
    // part, walks the last 60 units to it (it does not find a way round walls) and swings once within reach, so a headless run can fight without knowing
    // the floor's layout.
    // DC_COOP_SEEK=passive walks up without swinging, to let the monster land its blows.
    static const char *seek_mode = TestEnv("DC_COOP_SEEK");
    static const bool  seek = seek_mode != nullptr;
    static const bool  passive = seek && std::string(seek_mode) == "passive";
    // DC_COOP_SEEK=wake walks all the way to the nearest monster still asleep, without swinging.
    static const bool  wake = seek && std::string(seek_mode) == "wake";
    // coop-monsterpush: DC_COOP_SEEK=into walks straight at the nearest monster, asleep or awake, and keeps walking into it
    // without swinging (the monster-body walk test).
    static const bool  into = seek && std::string(seek_mode) == "into";

    if (seek && lx == 0.0f && ly == 0.0f && CurBody().down == 0) {
        float best = 1.0e9f;
        float to[4] = {0.0f, 0.0f, 0.0f, 0.0f};

        for (int i = 0; i < 16; i++) {
            float position[4];
            int   state = NowMonstorUnit->monster[i].state;

            if ((into ? state != 1 && state != 2 : state != (wake ? 1 : 2)) || NowMonstorUnit->monster[i].hp <= 0) {
                continue;
            }

            NowMonstorUnit->chara[i][0].GetPosition(position);
            float distance = DistVector(position, CurBody().pos);

            if (distance < best) {
                best = distance;
                to[0] = position[0] - CurBody().pos[0];
                to[2] = position[2] - CurBody().pos[2];
            }
        }

        if (best < 1.0e9f) {
            float length = sqrtf(to[0] * to[0] + to[2] * to[2]);

            if (length > 0.0f) {
                ((CFrameVu1 *) CurBody().chara->frame)->SetRotation(0.0f, atan2f(to[0], to[2]), 0.0f);
            }

            if (best <= 18.0f && !CurBody().attacking && !into) {
                if (!passive && !wake && AttackReady()) {
                    StartAttack();
                }
            } else if (!CurBody().attacking && length > 0.0f && (best < 60.0f || wake || into)) {
                move_x = to[0] / length;
                move_z = to[2] / length;
                lx = 1.0f;
            }
        }
    }
    // coop-strafe: locked on, she walks as the player does locked on (DunMoveChara's lock-on branch): at the stick's own
    // pace, not the run's, facing the monster (CombatFace) while the strafe motions show which way she steps (Jep's
    // 2026-10-27 playtest: her lock-on strafe had the wrong facing; she ran sideways and backwards on the run's motion).
    bool  strafe = Strafing();
    float speed = strafe ? 1.0f : SpeedBoosted() ? kBoostSpeed : kRunSpeed; // coop-p2feather

    CurBody().velocity[0] = move_x * speed;
    CurBody().velocity[2] = move_z * speed;
    HurtPush(CurBody().velocity); // coop-p2hurt

    if (move_x != 0.0f || move_z != 0.0f) {
        if (!strafe) {
            frame->SetRotation(0.0f, unitRotation(frame, atan2f(move_x, move_z)), 0.0f);
        }
        CurBody().heading[0] = move_x;
        CurBody().heading[1] = 0.0f;
        CurBody().heading[2] = move_z;
        sceVu0Normalize(CurBody().heading, CurBody().heading);
    }

    CombatFace(); // coop: combat

    int motion = CurBody().motion;

    if (CurBody().down == 0 && !CurBody().attacking && CurBody().busy == 0 && CurCombat().guard == 0 && CurCombat().hurt == 0 && CurBody().key_stage == 0 &&
        !(PartnerAtlaPresenting() && !Mutated("atlagrab"))) { // coop-party: busy; coop-swapfix: guard; coop-p2hurt; coop-actorswap: her Atla grab
        partner->motion_type.motion_info->speed = 0.05f;
        motion = keyCtrl(lx, ly, partner->motion_type.motion_info);

        if (strafe) {
            motion = StrafeMotion(move_x, move_z, motion);
        }
    }

    CCPoly       *polys;
    int           count = GatherPolys(CurBody().pos, &polys);
    // R2 (Jep 11-27, test_six6's player_3_stops_at_player_2s_body under the registry's sum): retail's MoveCheck writes x, y, z of its
    // out vector, never w, so a bare stack vector copied back into a body gave its pos[3] whatever the stack held, each copy its own.
    sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f};
    MoveCheckInfo info;

    // coop-nopush: she stops at the player's body as he stops at hers (CoopBodyWalls); standing still she has no wall,
    // so his walk up to her never steps her aside. DC_COOP_MUTATE=push_through (twin): none (KeepApart steps her out).
    if ((CurBody().velocity[0] != 0.0f || CurBody().velocity[2] != 0.0f) && !Mutated("push_through")) {
        count += CharaMain.PickUpPoly(CurBody().pos, &polys[count]);
        // coop-six6 (wave 6 #6): and at every other body on the floor (players 2-6 walked through each other). DC_COOP_MUTATE=
        // wall_partner_only (twin): player 1's alone, as before.
        for (int slot = 1; slot < kMaxPlayers && !Mutated("wall_partner_only"); slot++) {
            const Partner &other = g_bodies[slot];

            if (&other != &CurBody() && BodySlotPlays(slot) && BodyStands(slot)) {
                count += other.chara->PickUpPoly(CurBody().pos, &polys[count]);
            }
        }
    }

    // coop-openpos (Jep's 2026-10-28 playtest: her Atla's place "still off", her chest's opening "sometimes too far from the
    // chest"): her opening and her Atla put her on their spot (StartOpening, TakeAtla) and the presentation owns it until it
    // ends, as retail's holds its player (step_disable, no DunMoveChara). Her walk's checks kept running on it, from the
    // Cross's own tick (Interact, inside CombatInput above): KeepApart stepped her out of player 1 whenever he stood within
    // kApart of the spot, which carried her chest frame (PoseBusy) and her Atla stance off with it. Held, nothing moves her.
    // DC_COOP_MUTATE=openshove: the checks run on, as before.
    if (PartnerPresenting() && !Mutated("openshove")) {
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        info.landed = 0;
    } else {
        // coop-monsterpush (Jep's 2026-10-30 playtest: "P2 can walk straight through enemies"): her step goes through
        // retail's monster check first, as the player's does in DunMoveChara (CMonstorUnit::MoveCheck before MoveCheck):
        // a step that ends within 6 of an awake monster's body, heading at it, is cut to a fall in place. Her own place,
        // step, lock-on and height (CharaHeight reads the save's cur_chara: hers for the one call). The monsters already
        // stop at her (MoveCheck2, coop_target.cpp). DC_COOP_MUTATE=monsterpush_off (twin): no check, she walks through.
        // coop-comboaudio: her leap's tick as the player's (DunMoveChara, movechara.cpp:1068-1135: his step zeroed while he can't act,
        // then the jump's speed added, which loses 0.1 a tick); a leap cut short (a hit, a fall back to P1) lets go of it.
        if (CurCombat().jumping && !CurBody().attacking) {
            CurCombat().jumping = false;
        }

        if (CurCombat().jumping) {
            CurBody().velocity[0] = CurBody().velocity[2] = 0.0f;
            CurBody().velocity[1] = CurCombat().jump_vy;
            CurCombat().jump_vy -= 0.1f;
        }

        float before = MonsterBodyDepth(CurBody().pos, true);
        float step[4];

        sceVu0CopyVector(step, CurBody().velocity);

        if (!Mutated("monsterpush_off") && CurBody().loaded_chara >= 0) {
            s8 cur_chara = UserStatus->cur_chara;

            UserStatus->cur_chara = (s8) CurBody().loaded_chara;
            NowMonstorUnit->MoveCheck(CurBody().pos, CurBody().velocity, CurCombat().lock >= 0 ? 1 : 0);
            UserStatus->cur_chara = cur_chara;
        }

        MoveCheck(CurBody().pos, CurBody().velocity, moved, &info, polys, count, 1);
        CurBody().velocity[1] -= 0.1f;

        if (info.ground_found != 0) {
            CurCombat().ground_height = moved[1] - info.ground_point[1]; // coop-comboaudio: BtActStatus.ground_height's (movechara.cpp:1247)
        }

        if (CurBody().velocity[1] < -10.0f) {
            CurBody().velocity[1] = -10.0f;
        }

        sceVu0CopyVector(CurBody().pos, moved);
        KeepApart(polys, count); // coop-party
        KeepApartBodies(polys, count); // coop-six wave 2d
        MonsterWalkLog(before, MonsterBodyDepth(CurBody().pos, true), step); // coop-monsterpush test line
    }

    if (info.landed != 0) {
        CurBody().velocity[1] = 0.0f;
        sceVu0CopyVector(CurBody().ground, CurBody().pos); // v03-cavefall: its last ground (w 1: one is known)
        CurBody().ground[3] = 1.0f;
        partner->SetFootSoundID(info.poly.attr.foot_sound);
    }

    float dx = CurBody().pos[0] - CharaFrame->position[0];
    float dz = CurBody().pos[2] - CharaFrame->position[2];

    // A test placement (DC_COOP_PLACE) may stand the partner past the leash.
    static const bool placed = TestEnv("DC_COOP_PLACE") != nullptr;

    // coop: cameras, combat
    // The two may go anywhere apart on a floor (Jep); only a fall off the floor brings the partner back.
    // The cameras' twin (pullback) puts the old leash back.
    bool leashed = !placed && CoopMutate("pullback");

    // v03-cavefall (Jep 11-30, same rules for everyone): a body that falls off the floor (below -100) is put back on the last ground it
    // stood on (Partner::ground: where it last landed), not beside player 1, who may be far off. (The Divine Beast Cave's "water" rule
    // that stood here is gone: retail's pos <= -30 test there is its fell-below-the-floor handling, script 5, which normal walking never
    // reaches: the one such spot, floor 12's Xiao-only key passage drop, is walled off for every body as for the game's player.)
    // DC_COOP_MUTATE=fall_beside_player (twin): beside player 1, as before. Test hook DC_COOP_TEST_FALL=<player>:<n>: on that body's
    // nth walk step it is dropped to -150, below the floor.
    if (static const char *fall = TestEnv("DC_COOP_TEST_FALL"); fall != nullptr && std::atoi(fall) == coop::BodyPlayerNo().n() && std::strchr(fall, ':') != nullptr) {
        COOP_LOCAL_FN(test) static int steps = 0;

        if (++steps == std::atoi(std::strchr(fall, ':') + 1)) {
            std::printf("coop: test: P%d dropped below the floor from (%.1f %.1f %.1f), its last ground (%.1f %.1f %.1f)\n", coop::BodyPlayerNo().n(), CurBody().pos[0],
                        CurBody().pos[1], CurBody().pos[2], CurBody().ground[0], CurBody().ground[1], CurBody().ground[2]);
            CurBody().pos[1] = -150.0f;
        }
    }
    const bool fell = CurBody().pos[1] < -100.0f;

    if (fell && CurBody().ground[3] != 0.0f && !Mutated("fall_beside_player")) {
        sceVu0CopyVector(CurBody().pos, CurBody().ground);
        CurBody().pos[3] = 1.0f;
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().attacking = false;
        if (CurBody().down == 0) {
            motion = 0;
        }
        std::printf("coop: P%d fell off the floor: back on its last ground at (%.1f %.1f %.1f)\n", coop::BodyPlayerNo().n(), CurBody().pos[0], CurBody().pos[1],
                    CurBody().pos[2]);
    } else if (fell || (leashed && dx * dx + dz * dz > kLeashDistance * kLeashDistance)) {
        PlaceBesidePlayer();
        CurBody().attacking = false;

        if (CurBody().down == 0) {
            motion = 0;
        }
    }

    frame->SetPosition(CurBody().pos);
    PoseBusy(); // coop-party: an opening chest's pose, as retail's

    if (CurBody().attacking) {
        StepAttack();
    } else if (motion != CurBody().motion) {
        PlayMotion(motion, 0);
    }

    StepGauge(); // coop-swapfix: the partner's speed gauge

    if (CurBody().down == 0) {
        TakeHits();
        PickUp(); // coop-party (coop-six G1: any body's, into its own bag and purse)
        PartnerStealArrives(); // coop-stealback (coop-six6: any body's, its own steals)
        if (partner_body || !Mutated("trap_two_only")) {
            PartnerTrapCircle(); // coop: gaps2 (coop-six6: players 3-6's bodies spring a ready circle as hers; DC_COOP_MUTATE=trap_two_only, twin: hers alone)
        }
    }

    // coop: gaps2
    // The rooms the partner walks into show on the mini-map, as the player's do (DunMoveChara's
    // checkMask, there every fifth tick; here every tick, so no count to keep in step). Both copies.
    // Only inside the floor's 20 by 20 cells, which checkMask does not check.
    int cell_x = (int) ((80.0f + CurBody().pos[0]) / 160.0f);
    int cell_z = (int) ((80.0f + CurBody().pos[2]) / 160.0f);

    if (!Mutated("minimap") && CurBody().pos[0] > -80.0f && CurBody().pos[2] > -80.0f && cell_x < 20 && cell_z < 20) {
        NowDngMap->checkMask(CurBody().pos[0], CurBody().pos[2]);
    }
    PropellerHum(); // coop-osmondhum: its Osmond's propeller, as the game's player's play step hums his (coop_audio.cpp)
}

// With DC_COOP_DEBUG set, once a second: where the two stand, the partner's life, and each monster
// taking part with its life, distances and whom it goes after.
void DebugLog() {
    static const bool enabled = CoopDebug();
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (!enabled) {
        return;
    }

    // coop: gaps2
    // How far the awake monsters have come into the partner's body (retail's 6 units plus the
    // monster's body radius, flat, which the monsters keep from the player), the deepest since the
    // copy started, for the monster-body test.
    COOP_LOCAL_FN(log) static float deepest = 0.0f;
    COOP_LOCAL_FN(log) static int   deep_ticks = 0;
    // (coop-warmreset, WS7: put back at each warm-pair job as a fresh copy has it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(wait, 0);
    COOP_TEST_TRACE_RESET(deepest, 0.0f);
    COOP_TEST_TRACE_RESET(deep_ticks, 0);

    for (int i = 0; i < 16 && CurBody().down == 0; i++) {
        const MONSTOR &monster = NowMonstorUnit->monster[i];
        float          position[4];

        if (monster.state != 2 || monster.hp <= 0) {
            continue;
        }

        NowMonstorUnit->chara[i][0].GetPosition(position);
        float dx = position[0] - CurBody().pos[0];
        float dz = position[2] - CurBody().pos[2];
        float into = 6.0f + monster.body_radius - sqrtf(dx * dx + dz * dz);

        if (into > 2.0f && position[1] < 18.0f + CurBody().pos[1]) {
            deep_ticks++;
        }

        deepest = std::max(deepest, into);
    }

    if (static const bool each = TestEnvOn("DC_COOP_TEST_PROBE_EACH"); each) {
        TargetOpcodeCheck(); // (tests: the target probe every tick, coop_target.cpp)
    }
    if (--wait > 0) {
        return;
    }

    wait = 60;
    std::printf("coop-debug: monsters into p2 deepest %.1f, ticks over 2 %d\n", deepest, deep_ticks);

    TargetOpcodeCheck(); // coop: gaps2 (the monster-script test)

    // coop: gaps2 (the Atla test): each Atla on the floor, how far from the player, and how many of its
    // collision polygons GatherPolys picks up standing on it (with them less without them).
    for (int i = 0; i < NowDngMap->atra_num; i++) {
        if (NowDngMap->atra[i].used == 0) {
            continue;
        }

        CCPoly *polys;
        float   at[4];

        sceVu0CopyVector(at, NowDngMap->atra[i].pos);
        at[1] += 10.0f;
        g_skip_atla = true;
        int without = GatherPolys(at, &polys);
        g_skip_atla = false;
        int with = GatherPolys(at, &polys);
        std::printf("coop-debug: atla %d %.0f from p1, its polys gathered %d\n", i, DistVector(NowDngMap->atra[i].pos, CharaMain.pos),
                    with - without);
    }

    // coop: gaps2 (the minimap test): the mini-map cells the two stand in and whether each shows.
    int p1_cell = (int) ((80.0f + CharaMain.pos[0]) / 160.0f) + 20 * (int) ((80.0f + CharaMain.pos[2]) / 160.0f);
    int p2_cell = (int) ((80.0f + CurBody().pos[0]) / 160.0f) + 20 * (int) ((80.0f + CurBody().pos[2]) / 160.0f);

    if (p1_cell >= 0 && p1_cell < 400 && p2_cell >= 0 && p2_cell < 400) {
        std::printf("coop-debug: map p1 cell %d seen %d, p2 cell %d seen %d\n", p1_cell, NowDngMap->mask[p1_cell], p2_cell,
                    NowDngMap->mask[p2_cell]);
    }
    std::printf("coop-debug: p1 (%.0f %.0f %.0f) p%d (%.0f %.0f %.0f) p%d life %d/%d down %d\n", CharaMain.pos[0], CharaMain.pos[1],
                CharaMain.pos[2], TestJoinerPlayer(), CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], TestJoinerPlayer(), Life(), MaxLife(), CurBody().down); // (coop-seat3r2: the joiner by its number)

    // coop-party: where the partner's cloth (Goro's cape) hangs, for the party tests.
    for (int i = 0; CurBody().chara != nullptr && CurBody().chara->cloth != nullptr && i < 8 && CurBody().chara->cloth[i] != nullptr; i++) {
        CCloth      *cloth = CurBody().chara->cloth[i];
        const float *corner = cloth->point[0][0];

        std::printf("coop-debug: p2 cloth %d '%s' (found %d) at (%.0f %.0f %.0f), %.0f from p2\n", i, cloth->material.texture,
                    TexManager.GetTextureHandle(cloth->material.texture, -1) >= 0, corner[0], corner[1], corner[2],
                    DistVector((float *) corner, CurBody().pos));
    }

    for (int i = 0; i < 16; i++) {
        MONSTOR &monster = NowMonstorUnit->monster[i];
        float    position[4];

        if (monster.state != 2 && monster.state != 1) {
            continue;
        }

        NowMonstorUnit->chara[i][0].GetPosition(position);
        std::printf("coop-debug:   monster %d %s hp %d/%d wakes at %.0f to p1 %.0f to p2 %.0f target p%d\n", i,
                    monster.state == 2 ? "awake" : "asleep", monster.hp, monster.max_hp, monster.clip_distance,
                    DistVector(position, CharaMain.pos), DistVector(position, CurBody().pos), CoopMonsterTarget(i) + 1);
    }
}

// coop: gaps2
// An event script (a Gate Key door, a back-floor door, a boss's arena, a fall) may move the player
// while the partner is hidden; nothing brought the partner along, so it came back where it stood,
// behind the door or outside the arena (with a camera each there is no leash). When an event ends
// with the player more than kEventFollow from where it began, the partner is put beside the player:
// at its right hand, else its left, behind or before it, the first the player could walk to.
// DC_COOP_WARP_AT=N (test hook): on the Nth tick of play, an event's worth of moving: the player is
// put in the farthest room cell of the floor within 200 units, as a script would. DC_COOP_MUTATE=follow
// leaves the partner where it was, for the test's twin.
constexpr float kEventFollow = 40.0f;

void WarpForTest() {
    static const char *warp_at = TestEnv("DC_COOP_WARP_AT");
    COOP_LOCAL_FN(test) static int         ticks = 0;

    if (warp_at == nullptr || !CoopPlainPlay() || ++ticks != std::atoi(warp_at)) {
        return;
    }

    float best = 0.0f;
    float to[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    for (int i = 0; i < 400; i++) {
        if (NowDngMap->cells[i].parts_no == MAP_PARTS_NONE) {
            continue;
        }

        float cell[4] = {160.0f * (i % 20), CharaMain.pos[1], 160.0f * (i / 20), 1.0f};
        float distance = DistVector(cell, CharaMain.pos);

        if (distance > best && distance <= 200.0f) {
            best = distance;
            sceVu0CopyVector(to, cell);
        }
    }

    if (best <= 0.0f) {
        std::printf("coop: warp test found no cell\n");
        return;
    }

    ResidentOwn().event_held = true;
    sceVu0CopyVector(ResidentOwn().event_from, CharaMain.pos);
    CharaMain.SetPosition(to);
    sceVu0CopyVector(CharaMain.pos, to);
    std::printf("coop: warp test moves p1 %.0f to (%.0f %.0f %.0f)\n", best, to[0], to[1], to[2]);
}

// coop: minimap2
// DC_COOP_CRYSTAL_AT=N (test hook): on the Nth tick of play the magic crystal is taken, as its small
// chest gives it (BtEquipMasuisyou), on both copies at the same tick.
void CrystalForTest() {
    static const char *crystal_at = TestEnv("DC_COOP_CRYSTAL_AT");
    COOP_LOCAL_FN(test) static int         ticks = 0;

    if (crystal_at == nullptr || !CoopPlainPlay() || ++ticks != std::atoi(crystal_at)) {
        return;
    }

    BtEquipMasuisyou = 1;
    std::printf("coop: crystal test takes the magic crystal\n");
}

// coop-hudicon: DC_COOP_STAMINA_AT=N (test hook): on the Nth tick of play the partner's member drinks a Stamina Drink
// (PartnerSetAilment, as its own use does), on both copies at the same tick. Before it, on its 60th tick, the partner is
// put 30 units to the player's right (PlaceBesidePlayer's side), clear of his body in his camera's view. Logged on stdout,
// the stream the frame series' lines are on, so a test can tell which frames came before the drink.
// coop-fx51e (Jep, 2026-11-04: rows start on a fixture at their moment): DC_COOP_STAMINA_AT=loaded:N counts its ticks from
// the state fixture's load (DC_STATE_LOAD_AT, the same link tick on both copies) instead of from play: she is put at his
// right on the first tick after the load, the frame series is marked there (DC_COOP_TEST_SHOT_SERIES_MARK), and she drinks
// on the Nth.
void StaminaForTest() {
    static const char *stamina_at = TestEnv("DC_COOP_STAMINA_AT");
    static const bool  on_load = stamina_at != nullptr && std::strncmp(stamina_at, "loaded:", 7) == 0;
    static const int   drink_at = stamina_at == nullptr ? -1 : std::atoi(on_load ? stamina_at + 7 : stamina_at);
    COOP_LOCAL_FN(test) static int         ticks = 0;

    // (Not CurBody().visible: the tick clears it before this runs and draws set it again.)
    if (stamina_at == nullptr || !CoopPlainPlay() || CurBody().loaded_chara < 0 || CurBody().chara == nullptr) {
        return;
    }
    if (on_load && NetplayStateLoadPending()) {
        return;
    }

    ticks++;

    if (ticks == (on_load ? 1 : 60)) {
        sceVu0FVECTOR rotation;

        CharaMain.GetRotation(rotation);
        CurBody().pos[0] = CharaMain.pos[0] - 30.0f * cosf(rotation[1]);
        CurBody().pos[1] = CharaMain.pos[1];
        CurBody().pos[2] = CharaMain.pos[2] + 30.0f * sinf(rotation[1]);
        CurBody().pos[3] = 1.0f;
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->SetPosition(CurBody().pos);
        std::printf("coop: stamina test puts the partner at the player's right at (%.0f %.0f %.0f)\n", CurBody().pos[0], CurBody().pos[1],
                    CurBody().pos[2]);
        if (on_load) {
            NetplayTestSeriesMark();
        }
    }

    if (ticks != drink_at) {
        return;
    }

    PartnerSetAilment(AILMENT_STAMINA);
    std::printf("coop: stamina test gives partner %d stamina (ailments %#x)\n", CurBody().loaded_chara,
                (unsigned) UserStatus->ailments[CurBody().loaded_chara]);

    // coop-statusicons: DC_COOP_PLAYER_POISON=1 poisons the player's member on the same tick (BtSetStatusErr, as a
    // monster's bite does), so each bar has its own ailment.
    if (TestEnv("DC_COOP_PLAYER_POISON") != nullptr) {
        BtSetStatusErr(AILMENT_POISON);
        std::printf("coop: stamina test poisons player %d (ailments %#x)\n", (int) UserStatus->cur_chara,
                    (unsigned) UserStatus->ailments[UserStatus->cur_chara]);
    }
    std::fflush(stdout);
}

// coop-p2hurt: DC_COOP_TEST_P2HURT=case:N (test hook, x-p2-hurt): on the Nth tick of play, on both copies at the same
// tick, after (poison, corner) the partner was put 40 units to the player's right on the 60th: poison (her life 1, poisoned, the bite 10
// ticks off), blow (a monster's blow, kind 3, thrown the way with the most open floor), heavy (a heavy blow, kind 4), thirst (her water out) or corner (nothing) on her. For 300 ticks after
// it, every 10th, a line with her motion, its clock, her life, place and down count, so a test reads both copies' alike.
void HurtForTest() {
    // (coop-warmconvert, WS7: the case is a warm pair job's own, read again at each job, ServePool's job switches; and the
    // case's counts start again with it, as a fresh copy's. DC_COOP_MUTATE=p2hurt_job_kept, the twin: kept from the job before.)
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_P2HURT"));
    COOP_LOCAL_FN(test) static int         ticks = 0;
    COOP_LOCAL_FN(test) static int         at = -1;
    COOP_LOCAL_FN(test) static std::string kind;
    COOP_LOCAL_FN(test) static float       thrown[2] = {0.0f, 0.0f};
    COOP_LOCAL_FN(test) static int         p1_blow_at = -1;
    COOP_LOCAL_FN(test) static int         hurt_job = TestJobGeneration();

    if (hurt_job != TestJobGeneration()) {
        hurt_job = TestJobGeneration();
        if (!TestJobResetKept("p2hurt_job_kept")) {
            ticks = 0;
            at = -1;
            kind.clear();
            thrown[0] = thrown[1] = 0.0f;
            p1_blow_at = -1;
        }
    }

    if (spec == nullptr || !CoopPlainPlay() || CurBody().loaded_chara < 0 || CurBody().chara == nullptr) {
        return;
    }

    if (at < 0) {
        const char *colon = std::strchr(spec, ':');

        kind = colon != nullptr ? std::string(spec, colon) : std::string(spec);
        at = colon != nullptr ? std::atoi(colon + 1) : 300;
    }

    // coop-rumble (fixture, Jep 11-04: no tick waits): the rumble case counts from the dun1-f1 fixture's load, the same
    // lockstep tick on both copies, and places her on its 2nd tick (the others on their 60th from the floor's start).
    // coop-fx51d: every case counts from a state file's load when the copy has one to load (x-p2-hurt -Fixture), and
    // places her on its 2nd tick then; with none, as before.
    // (coop-warmconvert: a warm pair's job loads its fixture at its begin, DC_QA_SERVE: counted from there as well)
    static const bool loads = TestEnv("DC_STATE_LOAD_AT") != nullptr || TestEnv("DC_QA_SERVE") != nullptr;

    if ((kind == "rumble" || loads) && NetplayStateLoadPending()) {
        return;
    }

    ticks++;

    // (Only for poison and corner: past the revive reach. A blow's case keeps her where the game put her, on open floor.)
    // 40 units out the first of eight ways from his right that his walk's MoveCheck reaches without a drop: a fixed spot
    // to his right was over a hole on some floor 1 layouts (train 49, floor fa0f4a02), the fall put her back 14 from him
    // and his still stand revived her. DC_COOP_MUTATE=p2hurt_fixed_spot: the fixed spot, as before.
    if (ticks == (kind == "rumble" || loads ? 2 : 60) && (kind == "poison" || kind == "corner" || kind == "rumble" || kind == "swing")) {
        sceVu0FVECTOR rotation;
        sceVu0FVECTOR spot = {0.0f, 0.0f, 0.0f, 1.0f};
        int           way = -1;

        CharaMain.GetRotation(rotation);

        for (int w = 0; w < 8 && way < 0; w++) {
            float yaw = rotation[1] - HALF_PI + (float) w * 0.7853982f;

            if (Mutated("p2hurt_fixed_spot")) {
                spot[0] = CharaMain.pos[0] + 40.0f * sinf(yaw);
                spot[1] = CharaMain.pos[1];
                spot[2] = CharaMain.pos[2] + 40.0f * cosf(yaw);
                way = 0;
                break;
            }

            sceVu0FVECTOR step = {sinf(yaw), 0.0f, cosf(yaw), 0.0f};
            bool          fell = false;

            sceVu0CopyVector(spot, CharaMain.pos);

            for (int t = 0; t < 40 && !fell; t++) {
                CCPoly       *polys;
                int           count = GatherPolys(spot, &polys);
                sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see Walk)
                MoveCheckInfo info;

                MoveCheck(spot, step, moved, &info, polys, count, 1);
                step[1] = info.landed != 0 ? 0.0f : std::max(-10.0f, step[1] - 0.1f);
                sceVu0CopyVector(spot, moved);
                fell = spot[1] < CharaMain.pos[1] - 5.0f;
            }

            float dx = spot[0] - CharaMain.pos[0];
            float dz = spot[2] - CharaMain.pos[2];

            if (!fell && dx * dx + dz * dz >= 36.0f * 36.0f) {
                way = w;
            }
        }

        if (way >= 0) {
            sceVu0CopyVector(CurBody().pos, spot);
            CurBody().pos[3] = 1.0f;
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->SetPosition(CurBody().pos);
        }

        std::fprintf(stderr, "coop-p2hurt: test puts her way %d at (%.1f %.1f), player at (%.1f %.1f)\n", way, CurBody().pos[0], CurBody().pos[2],
                     CharaMain.pos[0], CharaMain.pos[2]);
    }

    if (ticks == at) {
        CurBody().invincible = 0;

        if (kind == "thirst") {
            // coop-p2hurt: her water out, as walking dry leaves it (her thirst's messages follow; DngMessMan's are his).
            UserStatus->water_now[CurBody().loaded_chara] = 0.0f;
        } else if (kind == "corner" || kind == "swing" || kind == "downs") {
            // Nothing on her: the corner icon case's ailments come from DC_COOP_STAMINA_AT and DC_COOP_PLAYER_POISON; the swing's
            // hits are set below, every tick of its window.
            BtActStatus.recoil_frames = 0;
        } else if (kind == "poison") {
            SetLife(1);
            PartnerSetAilment(AILMENT_POISON);
            CurCombat().poison_ticks = 170;
        } else {
            float position[4];

            sceVu0CopyVector(position, CurBody().pos);
            position[1] += 8.0f;

            int hit = NowColData->Set(position, 1, 6, 8.0f, 0.0f, 1, kind == "heavy" ? 4 : 3, 0, 0);

            // Thrown a unit a tick the way of the eight with the most open floor: each tried by 30 ticks of her walk's
            // MoveCheck (a wall stops it; a drop of over 5 rules the way out), the same on both copies.
            float best = -1.0f;

            for (int way = 0; way < 8; way++) {
                float         yaw = (float) way * 0.7853982f;
                sceVu0FVECTOR at;
                sceVu0FVECTOR step = {sinf(yaw), 0.0f, cosf(yaw), 0.0f};
                bool          fell = false;

                sceVu0CopyVector(at, CurBody().pos);

                for (int t = 0; t < 30 && !fell; t++) {
                    CCPoly       *polys;
                    int           count = GatherPolys(at, &polys);
                    sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see Walk)
                    MoveCheckInfo info;

                    MoveCheck(at, step, moved, &info, polys, count, 1);
                    step[1] = info.landed != 0 ? 0.0f : std::max(-10.0f, step[1] - 0.1f);
                    sceVu0CopyVector(at, moved);
                    fell = at[1] < CurBody().pos[1] - 5.0f;
                }

                float dx = at[0] - CurBody().pos[0];
                float dz = at[2] - CurBody().pos[2];
                float open = fell ? 0.0f : sqrtf(dx * dx + dz * dz);

                if (open > best) {
                    best = open;
                    thrown[0] = sinf(yaw);
                    thrown[1] = cosf(yaw);
                }
            }

            if (hit >= 0) {
                NowColData->hit[hit].velocity[0] = thrown[0];
                NowColData->hit[hit].velocity[1] = 0.0f;
                NowColData->hit[hit].velocity[2] = thrown[1];
            }
        }

        std::fprintf(stderr, "coop-p2hurt: test %s at tick %d on member %d, life %d/%d at (%.1f %.1f) thrown (%.2f %.2f), player at (%.1f %.1f)\n", kind.c_str(), ticks,
                     CurBody().loaded_chara, Life(), MaxLife(), CurBody().pos[0], CurBody().pos[2], thrown[0], thrown[1], CharaMain.pos[0],
                     CharaMain.pos[2]);
    }

    // coop-rumble: her blow's window (30 ticks: a blow shakes for 22 from the tick it lands) over, and once her flinch is
    // over (game state, alike on both copies) a blow on him, with his window's end 30 ticks after it; each copy's
    // controller lines between show whose hit shook it, and the test stops on the second window's line.

    if (kind == "rumble" && ticks == at + 30) {
        std::fprintf(stderr, "coop-p2hurt: test rumble: her window over at tick %d\n", ticks);
    }

    if (kind == "rumble" && p1_blow_at >= 0 && ticks == p1_blow_at + 30) {
        std::fprintf(stderr, "coop-p2hurt: test rumble: his window over at tick %d\n", ticks);
        std::fflush(stdout);
    }

    if (kind == "rumble" && p1_blow_at < 0 && ticks > at + 30 && CurCombat().hurt == 0) {
        p1_blow_at = ticks;
        float position[4];

        sceVu0CopyVector(position, CharaMain.pos);
        position[1] += 8.0f;

        int hit = NowColData->Set(position, 1, 6, 8.0f, 0.0f, 1, 3, 0, 0);

        std::fprintf(stderr, "coop-p2hurt: test rumble's blow on the player at tick %d (hit %d), player at (%.1f %.1f), she at (%.1f %.1f)\n", ticks, hit,
                     CharaMain.pos[0], CharaMain.pos[2], CurBody().pos[0], CurBody().pos[2]);
    }

    // coop-p2iframes: swing (DC_COOP_TEST_P2HURT=swing:N; DC_COOP_TEST_SWING=<model>, e.g. e77a Rockanoff, else the floor's first
    // monster): on tick N that monster is woken where it is (state 2) if it sleeps; once its script has given it an attack
    // sphere of kind 2 to 4 (_SET_DMG_COL/_SET_DMG_PARA) it is held still (stop_timer: its own CheckDmg sets nothing), and from
    // there for 600 ticks that sphere's hit (its kind and radius, damage 1, no side effects) is set afresh on each player's body
    // every tick, as CheckDmg sets a swing's hit every tick of its motion's window, owned by that monster. Each copy writes a
    // line on the tick a body's recoil starts (the player's BtActStatus.recoil_frames, hers CurBody().invincible: each rises
    // only where a hit lands), counted from the window's start, and one at its end. All game state, the same on both copies.
    // coop-p2hurt2: downs (DC_COOP_TEST_P2HURT=downs:N): on tick N she goes down (no life), and 700 ticks on he does (his life
    // out, PlayerGoesDown, as his walk calls it), each getting up by the down rule; GetUp and PlayerGetsUp write what each got.
    if (kind == "downs" && ticks == at && CurBody().down == 0) {
        SetLife(0);
        PartnerFalls("the downs test");
    }
    if (kind == "downs" && ticks == at + 700) {
        UserStatus->hp[(int) UserStatus->cur_chara] = 0;
        BtActStatus.invincible_frames = 0;
        PlayerGoesDown();
    }
    if (kind == "downs" && ticks == at + 1500) {
        std::fprintf(stderr, "coop-p2hurt2: downs over\n");
    }

    COOP_LOCAL_FN(test) static int swing_from = -1;

    if (kind == "swing" && ticks >= at && (swing_from < 0 ? ticks <= at + 900 : ticks <= swing_from + 600)) {
        COOP_LOCAL_FN(test) static int monster = -2;
        COOP_LOCAL_FN(test) static int sphere = -1;
        COOP_LOCAL_FN(test) static int was[2] = {0, 0};
        CMonstorUnit *unit = NowMonstorUnit;

        if (monster == -2 && unit != nullptr) {
            const char *want = TestEnv("DC_COOP_TEST_SWING");

            monster = -1;
            for (int m = 0; m < 16 && monster < 0; m++) {
                const int model = unit->monster[m].base_model;
                const char *name = model >= 0 && model < 9 ? unit->model[model].model_name[0] : "";

                std::fprintf(stderr, "coop-p2iframes: floor monster %d state %d model '%s'\n", m, unit->monster[m].state, name);
                if (unit->monster[m].state < 1 || unit->monster[m].hp <= 0 || (want != nullptr && std::strncmp(name, want, 4) != 0)) {
                    continue;
                }
                monster = m;
                unit->monster[m].state = 2;
            }
            std::fprintf(stderr, "coop-p2iframes: woke monster %d\n", monster);
        }

        // (DC_COOP_TEST_SWING_GUARD: from the wake on, and the window starts once his guard is up)
        static const bool guards = TestEnvOn("DC_COOP_TEST_SWING_GUARD");

        if (monster >= 0 && guards) {
            // (retail's guard drops when nothing is locked on: he is held locked on the swinging monster, as camtest locks)
            lockOnTargetNo = monster;
            lockOnTargetFlag = 1;
            targetCursorCnt = 0.0f; // (held: a lock out of its keep range lets go once the count reaches 8)
            CurCombat().guard = 9;
        }

        if (monster >= 0 && swing_from < 0) {
            for (int i = 0; i < 16 && sphere < 0; i++) {
                if (unit->effect2[monster].active[i] != 0 && unit->effect2[monster].kind[i] >= 2 && unit->effect2[monster].kind[i] <= 4) {
                    sphere = i;
                }
            }
            if (sphere >= 0 && (!guards || BtActStatus.action_on == 6)) {
                const int model = unit->monster[monster].base_model;

                swing_from = ticks;
                unit->monster[monster].stop_timer = 100000;
                std::fprintf(stderr, "coop-p2iframes: swing of monster %d '%s' sphere %d kind %d radius %.1f damage %d from tick %d\n", monster,
                             unit->model[model].model_name[0], sphere, unit->effect2[monster].kind[sphere],
                             unit->effect2[monster].radius[sphere], unit->effect2[monster].damage[sphere], ticks);
            } else if (ticks == at + 900) {
                std::fprintf(stderr, "coop-p2iframes: no attack sphere on monster %d\n", monster);
            }
        }

        if (swing_from >= 0 && ticks < swing_from + 600) {
            const float radius = std::min(unit->effect2[monster].radius[sphere], 12.0f); // under her 36 from him
            float      *bodies[2] = {CharaMain.pos, CurBody().pos};
            // coop-p2hurt2: DC_COOP_TEST_SWING_KIND=K sets the sphere's hits as kind K (a heavy hit: 2); DC_COOP_TEST_SWING_GUARD=1
            // keeps him locked on the swinging monster from its wake on (his R1, held by the test's input, then
            // raises retail's own guard: action_on 6) and holds hers up (guard 9), as R1 held keeps raising it after each hit.
            static const int  forced_kind = TestEnvInt("DC_COOP_TEST_SWING_KIND", 0);
            const int         hit_kind = forced_kind > 0 ? forced_kind : unit->effect2[monster].kind[sphere];

            for (float *body : bodies) {
                float position[4];

                sceVu0CopyVector(position, body);
                position[1] += 5.0f;
                NowColData->Set(position, 1, 2, radius, 0.0f, 1, hit_kind, 0, 0);
                NowColData->SetUserID(monster * 5 + 200, sphere);
            }
        }

        const int now[2] = {(int) BtActStatus.recoil_frames, CurBody().invincible};

        for (int b = 0; b < 2; b++) {
            if (now[b] > was[b] && swing_from >= 0 && ticks > swing_from) {
                std::fprintf(stderr, "coop-p2iframes: player %d hit at +%d (recoil %d)\n", b + 1, ticks - swing_from, now[b]);
            }
            was[b] = now[b];
        }
        if (swing_from >= 0 && ticks == swing_from + 600) {
            std::fprintf(stderr, "coop-p2iframes: swing over at +600\n");
        }
    }

    if (ticks > at && ticks <= at + 300 && (ticks - at) % 10 == 0) {
        std::fprintf(stderr, "coop-p2hurt: test +%d: motion %d time %.1f life %d/%d down %d hurt %d at (%.1f %.1f)\n", ticks - at, CurBody().motion,
                     CurBody().chara->motion_type.state.time, Life(), MaxLife(), CurBody().down, CurCombat().hurt, CurBody().pos[0],
                     CurBody().pos[2]);

        if (ticks == at + 300) {
            std::fflush(stdout); // the mode lines (stdout), before the test stops the copy
        }
    }
}

// Beside the player: at its right hand, else its left, behind or before it, the first the player could walk to.
void PutBesidePlayer() {
    sceVu0FVECTOR rotation;

    CharaMain.GetRotation(rotation);
    static const float kSides[4] = {0.0f, PI, HALF_PI, -HALF_PI};

    for (float side : kSides) {
        float yaw = rotation[1] + side;

        CurBody().pos[0] = CharaMain.pos[0] - kSpawnDistance * cosf(yaw);
        CurBody().pos[1] = CharaMain.pos[1];
        CurBody().pos[2] = CharaMain.pos[2] + kSpawnDistance * sinf(yaw);

        if (PathClear(CharaMain.pos, CurBody().pos)) {
            break;
        }
    }

    CurBody().pos[3] = 1.0f;
    CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
    CurBody().chara->frame->SetPosition(CurBody().pos);
}

void FollowAfterEvent(bool in_event) {
    // R3 S11 (lane D, Jep 11-29): the body that follows is the pair scope's, never the game's player's own slot (ResidentPlayer(), by
    // number: a joiner's copy apart, or her own floor's scene, its pair partner its own player): that slot is a record no step keeps, and
    // an event's end put it beside the player (the runtime scope lint: PutBesidePlayer's places, the group and her-floor rows). The
    // event's own record (ResidentOwn) is kept as before. DC_COOP_MUTATE=follow_resident (twin): followed, as before.
    const bool  own_slot = CurSlot() == ResidentPlayer() - 1;
    const bool  body_follows = !own_slot || Mutated("follow_resident");
    const char *own_note = own_slot ? " (the game's player's own slot)" : "";

    if (in_event) {
        if (!ResidentOwn().event_held) {
            ResidentOwn().event_held = true;
            std::memcpy(ResidentOwn().event_from, CharaMain.pos, sizeof ResidentOwn().event_from);
            std::memcpy(ResidentOwn().event_last, CharaMain.pos, sizeof ResidentOwn().event_last);
            return;
        }

        // coop-startcell (g-minimap red: P2's start cell never shown): a floor's opening scene first stands the player where
        // the floor loaded him ((200 0 150) on a --jump) and cuts him to the stairs a few ticks in. She was placed beside the
        // first spot and stood there, drawn (CoopWorldsPartnerStandsInScene), the whole scene, in a room nobody entered,
        // until the follow at its end. A cut (the player more than kEventFollow from his last tick's spot) while she stands
        // through the scene puts her beside him again. With a camera each the opening's own placing has her
        // (StandBesideArrival, FloorIntro), and this is not called. DC_COOP_MUTATE=scene_cut (twin): left where she was.
        float dx = CharaMain.pos[0] - ResidentOwn().event_last[0];
        float dz = CharaMain.pos[2] - ResidentOwn().event_last[2];
        float jump = sqrtf(dx * dx + dz * dz);

        std::memcpy(ResidentOwn().event_last, CharaMain.pos, sizeof ResidentOwn().event_last);

        if (jump > kEventFollow && body_follows && CurBody().chara != nullptr && CoopWorldsPartnerStandsInScene() && !Mutated("scene_cut")) {
            PutBesidePlayer();
            std::fprintf(stderr, "coop: the scene cut the player %.0f; p2 stands beside him at (%.0f %.0f %.0f)%s\n", jump, CurBody().pos[0],
                         CurBody().pos[1], CurBody().pos[2], own_note);
        }

        return;
    }

    WarpForTest();
    CrystalForTest(); // coop: minimap2
    if (!own_slot) {  // coop-scopefix: these use the body that follows: none where this copy's player became the game's (player 1's game closed)
        StaminaForTest(); // coop-hudicon
        HurtForTest();    // coop-p2hurt
    }

    if (!ResidentOwn().event_held) {
        return;
    }

    ResidentOwn().event_held = false;
    float dx = CharaMain.pos[0] - ResidentOwn().event_from[0];
    float dz = CharaMain.pos[2] - ResidentOwn().event_from[2];
    float moved = sqrtf(dx * dx + dz * dz);

    if (moved <= kEventFollow || !body_follows || CurBody().chara == nullptr || Mutated("follow")) {
        return;
    }

    PutBesidePlayer();
    std::printf("coop: the player moved %.0f in an event; p2 follows to (%.0f %.0f %.0f)%s\n", moved, CurBody().pos[0],
                CurBody().pos[1], CurBody().pos[2], own_note);
}

} // namespace

// coop-six wave 2c: the bodies of players 3-6 (test seats only, DC_COOP_TEST_SEATS: a 3rd may not join yet), each stepped in its own
// BodyScope as the partner body is, from its player's agreed pad (NetplayPlayerPad), on every copy alike. What runs is the body's own
// part of the partner's step: its member (the first nobody holds, a test seat's own), its load into its own blocks (150 up), a walk on
// the floor's axes (no camera of its own yet: the steer row of wave 3 cameras comes with real players) through the same move check,
// keep-apart and motions as hers (Walk, in its BodyScope), and its frame's step. Fights, pickups, prompts and menus stay
// player 2's until their waves.

// coop-six: a test seat's member (coop_core.hpp). The first nobody holds, never the game's player's (a --jump state may not have kept it
// as a member yet) and never a member another player holds (a plain pick's rule: the test exemption would take it from them).
int CoopTownPartnerMember(); // coop_town.cpp: player 2's town member (the town state's, every copy alike)

static int SeatDefaultMember(int player, const char *where) {
    // (Jep 11-22, two Xiaos in the town rows: in a town player 2's member is the town's own, not yet in the members' table, so it was
    // free to take; it is held there too now. DC_COOP_MUTATE=seat_member_town_partner_free (twin): free, as before)
    const int partner_town = Member(1) < 0 && mode == GAME_MODE_EDIT && !Mutated("seat_member_town_partner_free") ? CoopTownPartnerMember() : -1;

    // (wave 4's 3+3 loop, 1 run in 10 OUT OF SYNC at 240: the first free member in seat order depends on which seats a copy knows on that
    // tick, so a joiner that learned players 5 and 6 together paired them otherwise than the copies that had player 5 already. Now seat p's
    // default is a function of p and the agreed members of players 1 and 2 alone: the (p - 3)th member, in ascending order, neither holds
    // (four seats, four such members); only when a lobby's pick holds it does it fall to the next free one after it, said.
    // DC_COOP_MUTATE=seat_member_first_free (twin): the first free member, as before.)
    const int p1 = UserStatus != nullptr ? (int) UserStatus->cur_chara : -1;
    const int p2 = Member(1) >= 0 ? Member(1) : partner_town;
    int       candidates[6];
    int       count = 0;

    for (int chara = 0; chara < 6; chara++) {
        if (chara != p1 && chara != p2) {
            candidates[count++] = chara;
        }
    }
    const bool first_free = Mutated("seat_member_first_free");
    // (coop-a3-moonseat: player 2 a seat too, behind a pair partner past 2: the last of the order, (2 - 3 + count) % count; 3-6 as before)
    const int  start = first_free || count == 0 ? 0 : (player - 3 + count) % count;

    for (int k = 0; k < count; k++) {
        const int chara = candidates[(start + k) % count];

        if (MemberFree(player - 1, chara, MemberWhy::kPick) && SetPick(player - 1, chara, MemberWhy::kTest)) {
            std::fprintf(stderr, "seats: player %d's member %d set on link tick %lld, %s%s\n", player, chara, (long long) NetplayLinkTick(), where,
                         k == 0 || first_free ? "" : " (its own was held: the next free)");
            return chara;
        }
    }
    return -1;
}

// coop-six5 (wave 4's 3+3 desync at tick 240): a body step, a draw or a row never picks a member: each copy steps (F0a) and draws its own
// set of bodies, so a lazy pick took them in a different order on each copy. A seat's member is the lobby's pick or kCmdJoinPick's, or
// this test default, set here alone: in the lockstep's tick after its commands (NetplayStep), in seat order, on every copy alike.
// DC_COOP_MUTATE=seat_member_on_step (twin): the first body step or row that asks picks it, as before.
void coop::SeatMembersTick() {
    // coop-six5 M5 test hook (DC_COOP_TEST_JOINED_AT=<tick>:<size>): on that link tick, every copy alike, the party holds its first size
    // members (a fixture's party is its own), each with life: a member free for players 3-6 to pick.
    if (static const char *joined = TestEnv("DC_COOP_TEST_JOINED_AT"); joined != nullptr && std::strchr(joined, ':') != nullptr && UserStatus != nullptr &&
        NetplayLinkTick() == std::atoll(joined)) {
        UserStatus->party_size = (s8) std::clamp(std::atoi(std::strchr(joined, ':') + 1), 1, 6);
        for (int chara = 0; chara < UserStatus->party_size; chara++) {
            UserStatus->hp[chara] = UserStatus->hp[chara] > 0 ? UserStatus->hp[chara] : UserStatus->max_hp[chara];
        }
        std::fprintf(stderr, "coop-test: the party holds %d members from link tick %lld\n", (int) UserStatus->party_size,
                     (long long) NetplayLinkTick());
    }
    if (Mutated("seat_member_on_step")) {
        return;
    }
    // (DC_COOP_TEST_SEAT_ORDER=reverse, a test's: this copy visits the seats from 6 down, as a copy that learned them in another order)
    static const bool reverse = TestEnv("DC_COOP_TEST_SEAT_ORDER") != nullptr && std::strcmp(TestEnv("DC_COOP_TEST_SEAT_ORDER"), "reverse") == 0;

    // coop-a3-moonseat (same rules): players 2-6, player 2 too when it is a seat (another player the pair partner: NetplaySeatPlays); it was
    // 3-6 by number, so a player 2 seated behind a pair partner 3 never had a member, no body, nothing in the opening's line.
    // DC_COOP_MUTATE=seat_members_from_three (twin): from player 3, as before.
    const int first = Mutated("seat_members_from_three") ? 3 : 2;

    for (int k = 0; k <= kMaxPlayers - first; k++) {
        const int player = reverse ? kMaxPlayers - k : first + k;

        if (NetplaySeatPlays(coop::PlayerFromWire(player)) && Member(player - 1) < 0) {
            SeatDefaultMember(player, "the lockstep's tick");
        }
    }
}

int coop::SeatMember(int player) {
    // coop-p12sweep: a player 3-6 who plays a Toan story scene as the game's player (CoopWorldsStoryTaker) has the old game's player's member in
    // its body for it (StoryTakeToan's swap), not its own (the swap's Toan is the globals'): its step would load its own member again, two Toans.
    if (player >= 1 && player == CoopWorldsStoryTaker() && g_story_role.p1_member >= 0) {
        return g_story_role.p1_member;
    }
    if (const int kept = Member(player - 1); kept >= 0 || !Mutated("seat_member_on_step")) {
        return kept;
    }
    return SeatDefaultMember(player, "a body step (twin)");
}

namespace {

// coop-six6 (C3): whether this floor's opening together was on at the seat's last step (its end places the seat: StepSeatBody).
bool g_seat_in_opening[kMaxPlayers + 1] = {};
COOP_SHARED(g_seat_in_opening);

} // namespace

// coop-six6reds (test_six6's floor gate alone, red since coop-stayer36: player 3 back on floor 1 from its floor menu, OUT OF SYNC at 420): the
// opening's latch was this copy's own, and a state set did not carry it. Player 3's copy, arrived on the floor apart, had its own opening on;
// the group's state set at its J had none, so on that copy alone the opening "ended" at J and stood player 3 at its formation spot, the
// group's copies leaving it where its stand put it. A state set's apply takes the latch from the set: on for each seat exactly when the set's
// opening is (FloorIntro and EntranceTogether, the set's own), as every copy of the group had it. DC_COOP_MUTATE=opening_latch_own (twin):
// this copy's own, as before.
namespace coop {
void SeatOpeningsStateSetApplied() {
    if (Mutated("opening_latch_own")) {
        return;
    }
    const bool on = FloorIntro() && EntranceTogether();

    for (bool &in : g_seat_in_opening) {
        in = on;
    }
}
} // namespace coop

namespace {

// R3 S2 (r3-design.md 4, Jep 11-27): a body's model stepped for its tick, the pair partner's and every seat's alike (one step for player p):
// its frame where the body stands (on the box while it opens a chest, on the ball in its Atla pose: PartnerFramePlace), its motion, shadow and
// cloth (Goro's cape hangs from it, as the game steps the player's each tick: CharaMain.ClothStep), shown or not, then its first-person hand.
// The seats' step had only the first three: a seat opening a chest stood its frame 10 in front of the box (the opening carried it out to 19,
// coop-openpos), a seat's cape was never stepped (a flat square on Goro's back, as the partner's was before coop-party) and its view's hand
// never moved. The cloth is draw-only (no tick reads it). DC_COOP_MUTATE=cloth (twin): no body's cloth stepped.
void StepBodyModel(int player, bool shown) {
    CCharacter   *body = CurBody().chara;
    sceVu0FVECTOR rotation;
    sceVu0FVECTOR place;

    body->frame->GetRotation(rotation);
    PartnerFramePlace(place); // coop-openpos: on the box while it opens a chest
    body->SetPosition(place);
    body->SetRotation(rotation[0], rotation[1], rotation[2]);
    SpotJumpPoseFor(player, body); // coop-xiaogap2, coop-six6: its jump at a character spot (a Xiao gap), its real motion (every copy)
    PauseStepBodyModel(body); // coop-pausedraw: it stands with the world's hold as player 1's does
    body->ShadowStep();
    if (!Mutated("cloth")) {
        body->ClothStep(0);
    }
    CurBody().visible = shown;
    PartnerHandStep(); // coop-p2eyehand (after visible: its view needs it shown)
}

// coop-pairdesync: the seat whose copy comes into the lockstep this step (its body loads afresh on every copy: StepSeatBodies), else 0
int g_seat_enters = -1;
COOP_LOCAL(g_seat_enters, "a call's: the slot of the body entering during its own step, -1 after it");
// coop-onepath-p3body: the slot of the body beside the game's player once its step reached its once-a-tick hooks, -1 none: the camera
// checks run in its scope after every body has stepped
int g_camtest_slot = -1;
COOP_LOCAL(g_camtest_slot, "a call's: the slot whose step reached the camera checks this tick, -1 after them");

// coop-onepath S2 (Jep 12-02, one path for every joiner 2-6: debug\scratch\onepath\design.md): one body step for every player whose body this
// floor steps (players 2-6; player 1 while his walk-in is a walker of her scene's, EntranceWalkByPartner), whichever link it came by. The
// pair partner (the host's first link's other end) had its own step (StepPairPartnerBody: presence, its pick, the menu's leave, the retail
// partner spot, a stand-still when not playing, its camera on every copy) and every other joiner a seat's (no presence or rejoin, a
// member by the members' word alone, no stand-still): each rule written for one kind and not the other was a 3-6 bug. Now: its presence
// (StepPresence, per player), its pick (PickPartner, its own player's), its walk and model alike; the one beside the game's player
// (StepBesideSlot: second in the opening's line, retail's partner spot) walks the opening's own way (StandBesideArrival), the others theirs
// (EntranceSeatPose), and its camera steps on every copy as its once-a-tick hooks run with it. DC_COOP_MUTATE=step_pair_body (twin): the
// old split: only the one beside him hidden at the tick's start and stood still when not playing, no fresh load at its entry.
void StepJoinerBody(coop::PlayerNum who, bool playing, bool scene_stand, bool present, bool rejoined) {
    BodyScope  scope(who.slot());
    const bool beside = CurSlot() == StepBesideSlot();
    const int  player = who.n(); // (the seats' test hooks below name players by number)

    // R3 S11 (lane D, Jep 11-29): not when its scope is the game's player's own slot (its body the globals, its slot a record no step keeps).
    // Her scene's hand-over runs inside this tick's scope (CoopWorldsSimTick): his walker of her walk-in became the game's player there, and
    // the rest of the tick loaded, walked and pointed the camera at his slot as a body (the runtime scope lint: ~200 places on two copies,
    // test_six6's taken-back rows). (coop-onepath S2: every player's, the story taker's slot a body: ScopeIsResident.)
    // DC_COOP_MUTATE=pair_step_resident (twin): stepped, as before.
    if (ScopeIsResident()) {
        if (!Mutated("pair_step_resident")) {
            return;
        }
        if (static const bool lives = TestEnvOn("DC_COOP_TEST_LIVES"); lives) {
            std::fprintf(stderr, "coop-step: tick %lld: a body step steps player %d's body, the game's player\n", (long long) NetplayLinkTick(),
                         player);
        }
    }
    // coop-party: no body without its player (solo, or an online host still waiting for its guest); a pad or link that drops out for a
    // moment changes nothing, and one who comes back after a real absence finds its body where it was left (StepPresence). Only the twin
    // re-places it.
    if (!present || !BodySlotPlays(CurSlot())) {
        return;
    }
    CurBody().visible = false;
    if (rejoined && CurBody().chara != nullptr && CurBody().loaded_chara >= 0) {
        PlaceBesidePlayer("rejoin (twin)");
    }

    // coop-six6 test hook (DC_COOP_TEST_SEAT_MEMBER=<player>:<member>): once the fixture is put back, that seat takes that member, every
    // copy alike (the members' test exemption moves its holder off it: a Xiao gap for player 3 while the fixture gives player 2 Xiao).
    // (coop-onepath-seda: not while the game's player plays it: every seat's body picks by PickPartner since S2, so a seat given the game's
    // player's member was bumped off it at once, as the members' rule has it; the hook waits for the game's player to change off it.)
    if (static const char *give = TestEnv("DC_COOP_TEST_SEAT_MEMBER"); give != nullptr && std::atoi(give) == player && std::strchr(give, ':') != nullptr) {
        COOP_LOCAL_FN(test) static bool given = false;
        const int   member = std::atoi(std::strchr(give, ':') + 1);

        if (!given && NetplayStateFileLoaded() && !NetplayStateLoadPending() && (UserStatus == nullptr || UserStatus->cur_chara != member)) {
            given = true;
            const bool took = SetPick(player - 1, member, MemberWhy::kTest);

            std::fprintf(stderr, "seats: test: player %d takes member %d at link tick %lld: %s\n", player, member, (long long) NetplayLinkTick(),
                         took ? "taken" : "refused");
        }
    }

    // coop-entrwin: player 1's member as a walker of her walk-in; every joiner's its own pick (PickPartner: its member, its stand-in, its
    // bump when its member cannot play). (coop-onepath S2: the seats' was the members' word alone, SeatMember.)
    const int chara = who.host() ? EntranceWalkMember() : PickPartner();

    if (chara < 0) {
        return;
    }
    COOP_LOCAL_FN(test) static int loads[kMaxPlayers + 1] = {};

    if (CurBody().chara == nullptr || CurBody().loaded_chara != chara || BlockEmpty() || g_seat_enters == CurSlot()) {
        if (!Load(chara)) {
            CurBody().loaded_chara = -1;
            return;
        }
        std::fprintf(stderr, "seats: player %d's body loaded as member %d (blocks %d %d) at link tick %lld\n", player, chara, PartnerTextureBlock(),
                     PartnerWeaponBlock(), (long long) NetplayLinkTick());
        loads[player]++; // (the test hook below places it again after every load: a state file's load reloads it)
        if (NetplayStateFileLoaded()) {
            COOP_LOCAL_FN(test) static bool slotted[kMaxPlayers + 1] = {};

            if (!slotted[player]) {
                slotted[player] = true;
                InventoryTestSeatSlot(player); // (DC_COOP_TEST_SEAT_SLOT: after the fixture's load, which would take it back)
            }
        }
    }

    // Test hook (DC_COOP_TEST_SEAT_AT_MONSTER=<player>): once loaded, that seat's body is put 12 units from the floor's nearest
    // living monster (and stands still), so the monsters' rules over every body (wake, target, the body stop) meet it. (Again after its floor
    // opening's end, which stands it at its own spot: a fixture's opening can end after the load, on a special map at a formation spot.)
    static const int at_monster = TestEnvInt("DC_COOP_TEST_SEAT_AT_MONSTER", 0);
    COOP_LOCAL_FN(test) static int       placed[kMaxPlayers + 1] = {};
    COOP_LOCAL_FN(test) static int       opening_ends[kMaxPlayers + 1] = {};

    if (at_monster == player && placed[player] != loads[player] + opening_ends[player] && NowMonstorUnit != nullptr) {
        float best = 1.0e9f, spot[4] = {};
        int   nearest = -1;

        for (int i = 0; i < 16; i++) {
            float position[4];

            if (NowMonstorUnit->monster[i].state < 1 || NowMonstorUnit->monster[i].hp <= 0) {
                continue;
            }
            NowMonstorUnit->chara[i][0].GetPosition(position);
            if (const float d = DistVector(position, CharaMain.pos); d < best) {
                best = d;
                nearest = i;
                sceVu0CopyVector(spot, position);
            }
        }
        // (DC_COOP_TEST_SEAT_NEAR_P1=1: that monster is put 30 units in front of player 1 first, so the seat fights within his reach:
        // what another player's lock corners need to show on a copy, as the partner's do)
        if (static const bool near_p1 = TestEnvOn("DC_COOP_TEST_SEAT_NEAR_P1"); near_p1 && nearest >= 0 && CharaFrame != nullptr) {
            float rotation[4] = {};

            CharaFrame->GetRotation(rotation);
            spot[0] = CharaMain.pos[0] + 30.0f * sinf(rotation[1]);
            spot[1] = CharaMain.pos[1];
            spot[2] = CharaMain.pos[2] + 30.0f * cosf(rotation[1]);
            spot[3] = 1.0f;
            NowMonstorUnit->chara[nearest][0].SetPosition(spot);
            std::fprintf(stderr, "seats: test: monster %d put 30 in front of player 1 (%.0f %.0f)\n", nearest, spot[0], spot[2]);
        }
        if (best < 1.0e9f) {
            placed[player] = loads[player] + opening_ends[player];
            CurBody().pos[0] = spot[0] + 12.0f;
            CurBody().pos[1] = spot[1] + 5.0f;
            CurBody().pos[2] = spot[2];
            CurBody().pos[3] = 1.0f;
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put beside the nearest monster (%.0f %.0f)\n", player, CurBody().pos[0], CurBody().pos[2]);
        }
    }

    // coop-menus: a player who left the floor by its overlay's System page: not stepped, drawn or targeted. (coop-onepath: every joiner by its
    // own leave, MenuPartnerAway(player); it was the one beside the game's player alone.)
    if (MenuPartnerAway(who)) {
        return;
    }
    // The one beside the game's player walks the opening as retail's partner (its spot by his side, the forest's niche, Moon Sea's pad).
    if (beside) {
        StandBesideArrival(); // coop: cameras
    }

    // coop-six6 (C3, N walkers): this floor's opening together: the seat walks in on its own lane beside the partner's way, with the partner's
    // timing (EntranceSeatPose: walker = its OpeningRank), and stands at its spot beside the lead as the opening ends; its pad waits.
    bool(&in_opening)[kMaxPlayers + 1] = g_seat_in_opening;
    const coop::MaybePlayer seat_player = who;
    COOP_LOCAL_FN(test) static float opening_near[kMaxPlayers + 1][2] = {};
    float       seat_place[4] = {};
    float       seat_yaw = 0.0f;
    int         seat_motion = 0;
    bool        seat_shown = true;
    bool        seat_stays = false; // (wave 6: on a map with its own opening rules it waits hidden where it is, EntranceSeatPose)
    const bool  opening = EntranceSeatPose(seat_player, false, seat_place, &seat_yaw, &seat_motion, &seat_shown, &seat_stays);
    const bool  opening_end = !opening && in_opening[player] && EntranceSeatPose(seat_player, true, seat_place, &seat_yaw, &seat_motion, &seat_shown, &seat_stays);

    if ((opening || opening_end) && !seat_stays) {
        int index = -1;

        if (seat_motion < 0 || CurBody().chara->GetMotionParam(seat_motion, &index, nullptr, nullptr, nullptr) == nullptr || index < 0) {
            seat_motion = std::hypot(seat_place[0] - CurBody().pos[0], seat_place[2] - CurBody().pos[2]) > 0.05f ? 1 : 0;
        }
        if (!in_opening[player]) { // (on a map with its own opening rules, it takes no part: SpecialOpening)
            std::fprintf(stderr, "seats: player %d walks into the floor's opening as walker %d at (%.0f %.0f %.0f), on the partner's way, link tick %lld\n",
                         player, OpeningRank(seat_player), seat_place[0], seat_place[1], seat_place[2], (long long) NetplayLinkTick());
        }
        sceVu0CopyVector(CurBody().pos, seat_place);
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->frame->SetRotation(0.0f, seat_yaw, 0.0f);
        if (seat_motion != CurBody().motion) {
            PlayMotion(seat_motion, 4);
        }
        if (opening_end) {
            opening_ends[player]++;
            std::fprintf(stderr, "seats: player %d's opening played out at (%.0f %.0f %.0f), link tick %lld; it came %.1f from the lead and %.1f from the "
                                 "partner at their nearest\n",
                         player, seat_place[0], seat_place[1], seat_place[2], (long long) NetplayLinkTick(), opening_near[player][0], opening_near[player][1]);
        }
    }
    // (the nearest it came to the lead's and the partner's bodies while both are drawn, the bodies' hips as the opening's own count reads them)
    if (opening && !in_opening[player]) {
        opening_near[player][0] = opening_near[player][1] = 1.0e9f;
    }
    if (opening && seat_shown && CurBody().chara->frame->child != nullptr) {
        sceVu0FMATRIX mine;

        CurBody().chara->frame->child->GetLWMatrix(mine);
        const Partner &partner = OpeningPartner(); // (R3 S2b slice A: the pair partner is second in line)

        if (CharaMain.frame != nullptr && CharaMain.frame->child != nullptr && !EntranceLeadHidden()) {
            sceVu0FMATRIX his;

            CharaMain.frame->child->GetLWMatrix(his);
            opening_near[player][0] = std::min(opening_near[player][0], std::hypot(his[3][0] - mine[3][0], his[3][2] - mine[3][2]));
        }
        if (partner.chara != nullptr && partner.loaded_chara >= 0 && partner.chara->frame != nullptr && partner.chara->frame->child != nullptr && !EntrancePartnerHidden()) {
            sceVu0FMATRIX hers;

            partner.chara->frame->child->GetLWMatrix(hers);
            opening_near[player][1] = std::min(opening_near[player][1], std::hypot(hers[3][0] - mine[3][0], hers[3][2] - mine[3][2]));
        }
    }
    in_opening[player] = opening;

    // coop-samecam (same rules, group 6): its arrival or entrance walk plays on it as the partner's does (CoopStep: ArrivalWalkPartner before
    // Walk), the same steps; DC_COOP_MUTATE=walk_two_only (twin): no walk for players 3-6 (ArrivalWalkStart refuses it), as before.
    const bool walking = !opening && ArrivalWalkPartner();

    if (walking) {
    } else if (beside && ForestTailOn()) { // coop-entrance2: the forest walk-in curving to its end past his (StandBesideArrival)
    } else if (playing && !opening && !scene_stand) {
        Walk(); // coop-six wave 2d: the body's own walk (its pad, its hits, its fall, its motions)
    } else if (!opening && !FloorIntro() && CurBody().down == 0 && !CurBody().attacking && CurBody().motion != 0 &&
               (!PartnerPresenting() || Mutated("presreset")) && (beside || !Mutated("step_pair_body"))) { // coop: cameras
        // coop-atlachest (Jep's 2026-11-04 playtest: "P1 opened a atla while P2 was opening a chest and P2 got warped inside the
        // chest"): his Cross on the Atla gives one tick of GAME_TASK_ATRA_GET_INIT (not played through), and this stood her
        // still mid-opening: her chest's motion went to standing while her frame stands on the box (PartnerFramePlace), so
        // her body stood in the box until her hold's motion. Her own presentation's motion (chest, Atla, gate key) is
        // kept. DC_COOP_MUTATE=presreset (twin): stood still, as before. (coop-onepath S2: every body not playing stands, the seats too.)
        PlayMotion(0, 0);
    }
    // coop-six5 F0b: this copy's own player's body: its camera (each copy's own, as hers is on her copy), stepped below with the body
    const bool own_camera = player == coop::LinkPlayer().n();

    // (coop-six6 C3: one waiting for its way in is not drawn; coop-samecam: nor its own walk held at its start, as the partner's)
    StepBodyModel(player, beside || ((!opening || seat_shown) && !(walking && EntrancePartnerHidden())));
    SeatStealTest(); // coop-six6: test hook DC_COOP_TEST_SEAT_STEAL (a real steal's hit comes while the body is up: after its step)
    // coop-six6 test hook (DC_COOP_TEST_SEAT_OFFSET=right:along, frames of candidate spots for Jep's pick): once, at link tick 90 or after,
    // player 3's body put that far from player 1's body in his own frame (right of him, along his facing) and turned his way, every copy alike
    if (static const char *offset = TestEnv("DC_COOP_TEST_SEAT_OFFSET"); offset != nullptr && player == 3 && NetplayLinkTick() >= 90 &&
                                                                       !NetplayStateLoadPending() && CharaFrame != nullptr) {
        COOP_LOCAL_FN(test) static bool done = false;
        float       right = 0.0f, along = 0.0f;

        if (!done && std::sscanf(offset, "%f:%f", &right, &along) == 2) {
            done = true;
            sceVu0FVECTOR turned;

            CharaFrame->GetRotation(turned);
            const float yaw = turned[1];

            CurBody().pos[0] = CharaMain.pos[0] - right * cosf(yaw) + along * sinf(yaw);
            CurBody().pos[1] = CharaMain.pos[1];
            CurBody().pos[2] = CharaMain.pos[2] + right * sinf(yaw) + along * cosf(yaw);
            CurBody().pos[3] = 1.0f;
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->frame->SetRotation(0.0f, yaw, 0.0f);
            std::fprintf(stderr, "seats: test: player 3's body put %.0f right, %.0f along of player 1 at (%.0f %.0f %.0f), link tick %lld\n", right, along,
                         CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_CHEST=<player>): once, at link tick 120 or after, that body put on the event point of the
    // small chest second nearest player 1 (the nearest is the duntest's, DC_COOP_DUNTEST=small: two openers, two chests), every copy alike.
    if (static const int chest = TestEnvInt("DC_COOP_TEST_SEAT_CHEST", 0); chest == player && NowDngMap != nullptr && NetplayLinkTick() >= 120 &&
                                                                            !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        float       best[2] = {1.0e9f, 1.0e9f};
        int         chosen[2] = {-1, -1};

        for (int i = 0; !done && i < 48; i++) {
            const DUNGEON_EVENT &event = NowDngMap->events[i];

            if (event.kind != DNG_EVENT_TREASURE_BOX || NowDngMap->boxes[event.index].kind == TREASURE_BOX_LARGE) {
                continue;
            }
            const float d = DistVector((float *) event.pos, CharaMain.pos);

            if (d < best[0]) {
                best[1] = best[0];
                chosen[1] = chosen[0];
                best[0] = d;
                chosen[0] = i;
            } else if (d < best[1]) {
                best[1] = d;
                chosen[1] = i;
            }
        }
        if (!done && chosen[1] >= 0) {
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = NowDngMap->events[chosen[1]].pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put on chest event %d (box %d) at link tick %lld\n", player, chosen[1],
                         NowDngMap->events[chosen[1]].index, (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_EVENT=<player>:<prefix>[:<game flag>]): once, at link tick 120 or after, that body put on the
    // first event slot whose name starts with prefix (chr1_: a Xiao gap's spot), every copy alike, so its Cross there is the slot's; the game
    // flag set first when given (18: Xiao joined, which a gap's spot asks).
    if (static const char *spot = TestEnv("DC_COOP_TEST_SEAT_EVENT"); spot != nullptr && std::atoi(spot) == player && std::strchr(spot, ':') != nullptr &&
                                                                    NowEventMan != nullptr && NetplayLinkTick() >= 120 && !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        COOP_LOCAL_FN(test) static char prefix[32] = {};
        const char *named = std::strchr(spot, ':') + 1;
        const char *flag = std::strchr(named, ':');

        std::snprintf(prefix, sizeof prefix, "%.*s", flag != nullptr ? (int) (flag - named) : (int) std::strlen(named), named);
        if (!done && flag != nullptr && SaveData != nullptr) {
            SaveData->SetGameFlag(std::atoi(flag + 1), 1);
        }

        for (CDungeonEventData &data : NowEventMan->event) {
            if (done || data.event == nullptr || !data.enabled || std::strncmp(data.event->name, prefix, std::strlen(prefix)) != 0) {
                continue;
            }
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = data.pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put on event %s (script %d) at link tick %lld\n", player, data.event->name,
                         data.event->script_no, (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_ATLA=<player>): once, at link tick 120 or after, that body put on the event point of the
    // floor's Atla nearest player 1 still to take, every copy alike, so its Cross takes it.
    if (static const int atla = TestEnvInt("DC_COOP_TEST_SEAT_ATLA", 0); atla == player && NowDngMap != nullptr && NetplayLinkTick() >= 120 &&
                                                                          !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        float       best = 1.0e9f;
        int         chosen = -1;

        for (int i = 0; !done && i < 48; i++) {
            const DUNGEON_EVENT &event = NowDngMap->events[i];

            if (event.kind == DNG_EVENT_ATRA && NowDngMap->atra[event.index].used != 0 && DistVector((float *) event.pos, CharaMain.pos) < best) {
                best = DistVector((float *) event.pos, CharaMain.pos);
                chosen = i;
            }
        }
        if (!done && chosen >= 0) {
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = NowDngMap->events[chosen].pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put on Atla event %d (ball %d) at link tick %lld\n", player, chosen,
                         NowDngMap->events[chosen].index, (long long) NetplayLinkTick());
        }
    }
    // (the one beside the game's player: its camera on every copy, alike, and the floor's once-a-tick hooks with its step)
    if (own_camera || beside) {
        if (beside) {
            EntranceWalkDrawnTrace(); // candfix2b: the walker drawn at its start, said once
        }
        StepPartnerCamera(playing); // coop: cameras
    }
    if (beside) {
        // coop-onepath-p3body: the camera checks once every body has stepped (CoopStep, after the bodies' loop), in this scope. Every body is
        // hidden at the tick's start till its own step shows it (S2), so a check here, inside player 2's step, read player 3's body as hidden
        // each tick (test_p2dungeon's drop beside player 3 never started). DC_COOP_MUTATE=camtest_mid_step (twin): here, as before.
        if (Mutated("camtest_mid_step")) {
            CamTestTick(); // coop: cameras
        } else {
            g_camtest_slot = CurSlot();
        }
        ActorTableTrace(); // coop-players: test hook
        DebugLog();
        ActorTestTick();   // coop-actorswap: the swap-roundtrip self-test
    }

    // coop-six6 test hook (DC_COOP_TEST_SEAT_TRAP=<player>:<kind>): once the fixture is back and that seat stands in play, a ready trap circle
    // of that kind is put where its body stands and every player's purse is set to 100 gilda, every copy alike; once the circle has gone
    // off, every player's purse is logged.
    if (static const char *trap = TestEnv("DC_COOP_TEST_SEAT_TRAP"); trap != nullptr && std::atoi(trap) == player && std::strchr(trap, ':') != nullptr &&
                                                                     NetplayStateFileLoaded() && !NetplayStateLoadPending() && UserStatus != nullptr &&
                                                                     NowDngMap != nullptr && CurBody().visible && CurBody().loaded_chara >= 0) {
        COOP_LOCAL_FN(test) static int  put = -1;
        COOP_LOCAL_FN(test) static bool said = false;
        const auto  ailments = [] {
            const int m1 = UserStatus->cur_chara, m2 = g_bodies[PlayerSlot(2)].loaded_chara, m3 = g_bodies[2].loaded_chara; // (R3 S11, by number: a test hook's log (players 1-3's members))
            char      line[96];

            std::snprintf(line, sizeof line, "ailments P1 %d P2 %d P3 %d", (int) UserStatus->ailments[m1], m2 >= 0 ? (int) UserStatus->ailments[m2] : -1,
                          m3 >= 0 ? (int) UserStatus->ailments[m3] : -1);
            return std::string(line);
        };
        const auto  purses = [] {
            int gilda[kMaxPlayers] = {};

            gilda[0] = UserStatus->money;
            for (int slot = 1; slot < kMaxPlayers; slot++) {
                if (BodySlotPlays(slot)) {
                    BodyScope body(slot);

                    gilda[slot] = PartnerGilda();
                }
            }
            return std::array<int, kMaxPlayers>{gilda[0], gilda[1], gilda[2], gilda[3], gilda[4], gilda[5]};
        };

        if (put < 0) {
            for (MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
                if (circle.state == 0) {
                    UserStatus->money = 100;
                    for (int slot = 1; slot < kMaxPlayers; slot++) {
                        if (BodySlotPlays(slot)) {
                            BodyScope body(slot);

                            PartnerSetGilda(100);
                        }
                    }
                    sceVu0CopyVector(circle.pos, CurBody().pos);
                    circle.state = 1;
                    circle.kind = std::atoi(std::strchr(trap, ':') + 1);
                    circle.timer = 0.0f;
                    put = (int) (&circle - NowDngMap->trap_circle);
                    std::fprintf(stderr, "seats: test: trap circle %d kind %d put at player %d's body at link tick %lld: %s\n", put, circle.kind, player,
                                 (long long) NetplayLinkTick(), ailments().c_str());
                    break;
                }
            }
        } else if (!said && NowDngMap->trap_circle[put].state != 1) {
            said = true;
            const auto g = purses();

            std::fprintf(stderr, "seats: test: trap circle %d gone off: purses P1 %d P2 %d P3 %d, %s at link tick %lld\n", put, g[0], g[1], g[2],
                         ailments().c_str(), (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_DRY=<player>): once the fixture is back and that seat plays its member, its member's water is
    // put to 0, every copy alike (its thirst at its limit).
    if (static const char *dry = TestEnv("DC_COOP_TEST_SEAT_DRY"); dry != nullptr && std::atoi(dry) == player && NetplayStateFileLoaded() &&
                                                                   !NetplayStateLoadPending() && UserStatus != nullptr && CurBody().loaded_chara >= 0) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done) {
            done = true;
            UserStatus->water_now[CurBody().loaded_chara] = 0.0f;
            std::fprintf(stderr, "seats: test: player %d's member %d's water to 0 at link tick %lld\n", player, CurBody().loaded_chara,
                         (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_WEAR=<player>): once the fixture is back and that seat plays its member, its weapon is put just
    // above a tenth of its durability and worn once by 1.0 as its hit wears it (PartnerWeaponWear in its body), every copy alike; player 2's
    // weapon is logged beside it (a wear that went to her would show).
    if (static const char *wear = TestEnv("DC_COOP_TEST_SEAT_WEAR"); wear != nullptr && std::atoi(wear) == player && NetplayStateFileLoaded() &&
                                                                     !NetplayStateLoadPending() && UserStatus != nullptr && CurBody().loaded_chara >= 0) {
        COOP_LOCAL_FN(test) static bool done = false;
        const int   chara = CurBody().loaded_chara, hers = g_bodies[PlayerSlot(2)].loaded_chara; // (R3 S11, by number: a test hook's log (player 2's weapon beside the seat's))

        if (!done && UserStatus->equipped_weapon_slot[chara] >= 0 && hers >= 0 && UserStatus->equipped_weapon_slot[hers] >= 0) {
            done = true;
            WEAPON_HAVE       &weapon = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];
            const WEAPON_HAVE &her = UserStatus->chara_weapons[hers][(int) UserStatus->equipped_weapon_slot[hers]];
            const float        her_from = her.durability_f;

            weapon.durability_f = 0.1f * weapon.durability + 0.05f;
            const float from = weapon.durability_f;

            DngMessMan.message = 0;
            const int          result = PartnerWeaponWear(1.0f, 0);
            const WEAPON_HAVE &now = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];

            std::fprintf(stderr, "seats: test: wear: player %d (member %d): result %d, message %d, durability %.2f -> %.2f; player 2's (member %d) %.2f -> %.2f at link tick %lld\n",
                         player, chara, result, (int) DngMessMan.message, from, now.durability_f, hers, her_from, her.durability_f, (long long) NetplayLinkTick());
        }
    }

    if (NetplayLinkTick() % 60 == 0) {
        // (R3 S2: and where its frame stands, the model's place: on the box while it opens a chest, StepBodyModel)
        const float *frame = CurBody().chara->frame->position;

        std::fprintf(stderr, "seats: tick %lld: player %d's body at (%.2f %.2f %.2f) motion %d frame (%.2f %.2f %.2f) busy %d\n", (long long) NetplayLinkTick(),
                     player, CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], CurBody().motion, frame[0], frame[1], frame[2], CurBody().busy);
    }
}

} // namespace

// R3 S11 (lane D, Jep 11-28): every body a floor's draw draws, each in its own scope, as CoopStep steps them: the one beside the game's player
// first (StepBesideSlot: the once-a-frame parts go with it), then every other player who plays (BodySlotPlays) in number order; the game's
// player of a group (CoopWorldsGroupResident: in the globals) and the game's player (ResidentPlayer) are no body. coop-onepath S2: the first
// was the pair partner's, the others the seats' (NetplaySeatPlays).
void coop::DrawEachBody(void (*draw)(bool pair, void *with), void *with) {
    const int first = StepBesideSlot();

    if (first != CoopWorldsGroupResident() - 1) { // (R3 S11: his walker of her walk-in his own)
        BodyScope scope(first);

        draw(true, with);
    }
    for (const coop::PlayerNum player : coop::Joiners()) {
        if (player.slot() != first && BodySlotPlays(player.slot()) && player.slot() != CoopWorldsGroupResident() - 1 &&
            (player.slot() != ResidentPlayer() - 1 || Mutated("resident_body_read"))) {
            BodyScope scope(player.slot());

            draw(false, with);
        }
    }
}

// R3 S11 (Jep 11-29): coop_core.hpp. A joiner's copy apart plays its own player in the globals (ResidentPlayer() its own), and its view,
// draws and voice still read that player's slot, a record no step keeps (the runtime scope lint's "resident's body", ~280 places:
// its HUD, wheel, view, marks, shadow, voice, each frame apart).
coop::LintSite::LintSite(const char *site) : was_(g_lint_site) {
    g_lint_site = site;
}

coop::LintSite::~LintSite() {
    g_lint_site = was_;
}

bool coop::ScopeIsResident() {
    return CurSlot() == ResidentSlotPlayer() - 1 && !Mutated("resident_body_read"); // (coop-p12sweep: a story taker's slot is a body)
}

void StepJoinerBodies(bool playing, bool scene_stand) {
    // coop-six6 test hook (DC_COOP_TEST_SEAT_PARTY=<n>): once the fixture is put back, the party is n members, each one joined so with its
    // starting weapon equipped (DC_COOP_PARTY's rule, which runs at a floor's start and so is undone by the fixture's load), every copy
    // alike: a party past the fixture's three gives players 3-6 a free member to pick.
    if (static const char *party = TestEnv("DC_COOP_TEST_SEAT_PARTY"); party != nullptr && UserStatus != nullptr && NetplayStateFileLoaded() &&
                                                                       !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done) {
            static const int starter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                           ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};

            done = true;
            UserStatus->party_size = (s8) std::clamp(std::atoi(party), 1, 6);
            for (int i = 1; i < UserStatus->party_size; i++) {
                if (UserStatus->equipped_weapon_slot[i] < 0) {
                    ((CDngStatusData *) UserStatus)->GetItem(starter[i], 0);
                    UserStatus->equipped_weapon_slot[i] = 0;
                }
            }
            std::fprintf(stderr, "seats: test: the party is %d members at link tick %lld\n", (int) UserStatus->party_size, (long long) NetplayLinkTick());
        }
    }
    // coop-onepath S2: every body by one step, in number order (player 1's as a walker of her walk-in): each joiner's presence first, once a
    // tick (its join and leave lines, its latch). The game's player of its group (R3 S9b: its body in the globals) is neither stepped nor drawn:
    // its slot's record by number, not in a scope (a scope of the resident's slot is the body-read lint's "resident's body", Jep 11-28).
    bool present[kMaxPlayers] = {true}; // (by slot: player 1's walker needs no presence)
    bool rejoined[kMaxPlayers] = {};

    for (const coop::PlayerNum joiner : coop::Joiners()) {
        present[joiner.slot()] = StepPresence(joiner, &rejoined[joiner.slot()]);
    }
    for (const coop::PlayerNum each : coop::Players()) {
        if (each.joiner() && each.slot() == CoopWorldsGroupResident() - 1) {
            g_bodies[each.slot()].visible = false;
            continue;
        }
        // (R3 S11 test line, DC_COOP_TEST_LIVES: a body step about to step the game's player's own record, its member the globals' (no swap,
        // no story role, no walk-in of his in her scene - coop-entrwin's EntranceWalkByPartner, his member loaded there - which put another
        // player's body in its slot): test_descent's scene handover row. coop-onepath S2: any joiner's; it was the pair partner's.)
        if (static const bool lives = TestEnvOn("DC_COOP_TEST_LIVES"); lives && each.joiner() && each.slot() == ResidentPlayer() - 1 &&
                                                                       BodySlotPlays(each.slot()) && ActorSwapped() < 0 && CoopWorldsStoryOwner() == 0 &&
                                                                       !EntranceWalkByPartner()) {
            std::fprintf(stderr, "coop-step: tick %lld: a body step steps player %d's body, the game's player\n", (long long) NetplayLinkTick(),
                         each.slot() + 1);
        }
        // coop-pairdesync (DCO-484's OUT OF SYNC, and every star join of a seat into a slot that held a body before): a player coming into the
        // lockstep loads its body on the copies that had none in its slot (the joiner's, the others that never stepped it), but the host of a
        // pair's state kept the body its slot held (a fixture's partner, a player who left): no load there, its record went on (its motion,
        // its down) where every other copy's started fresh, and they parted within the first compare. Now every copy loads it afresh on the
        // tick the schedule brings it in. DC_COOP_MUTATE=seat_entry_keeps_body (twin): the held body kept, as before. (coop-onepath S2: the
        // pair partner's too; step_pair_body (twin): not the pair partner's, as before.)
        // (its record's member kept: the load's own place rule, "loaded again on its floor", is then every copy's alike)
        if (NetplaySeatEnters(each) && !Mutated("seat_entry_keeps_body") && !(Mutated("step_pair_body") && each == coop::BesidePlayer())) {
            g_seat_enters = each.slot();
            std::fprintf(stderr, "seats: player %d comes into the lockstep at link tick %lld: its body loads afresh on every copy\n", each.slot() + 1,
                         (long long) NetplayLinkTick());
        }
        StepJoinerBody(each, playing, scene_stand, present[each.slot()], rejoined[each.slot()]);
        g_seat_enters = -1;
    }
    if (g_camtest_slot >= 0) { // (the camera checks, every body stepped: coop-onepath-p3body)
        BodyScope scope(g_camtest_slot);

        g_camtest_slot = -1;
        CamTestTick(); // coop: cameras
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_HURT=<player>:<life>[,<player>:<life>...]): once, at link tick 120 or after, each named player's
    // life set to <life> (player 1 the resident's member, 2-6 their bodies'), every copy alike: an item that heals has something to heal,
    // and a heal that went to the wrong player would show (DC_COOP_TEST_UNHURT keeps the monsters off everyone meanwhile).
    if (static const char *hurt = TestEnv("DC_COOP_TEST_SEAT_HURT"); hurt != nullptr && UserStatus != nullptr) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done && NetplayLinkTick() >= 120 && !NetplayStateLoadPending()) {
            done = true;
            for (const char *at = hurt; at != nullptr && *at != 0;) {
                const int   player = std::atoi(at);
                const char *colon = std::strchr(at, ':');
                const char *comma = std::strchr(at, ',');
                const int   life = colon != nullptr ? std::atoi(colon + 1) : 0;
                int         now = -1;

                if (player == 1) {
                    const int member = UserStatus->cur_chara;

                    UserStatus->AddNowLife(member, (s16) (life - UserStatus->hp[member]), 0.0f);
                    now = UserStatus->hp[member];
                } else if (player >= 2 && player <= kMaxPlayers && g_bodies[BodySlotOf(player)].chara != nullptr) {
                    BodyScope body(BodySlotOf(player));

                    SetLife(life);
                    now = Life();
                }
                std::fprintf(stderr, "seats: test: player %d's life set to %d at link tick %lld\n", player, now, (long long) NetplayLinkTick());
                at = comma != nullptr ? comma + 1 : nullptr;
            }
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_REVIVE=<downed>:<reviver>, players 1-6, one of them 3-6): DC_COOP_REVIVETEST's timeline for any
    // two players, counted in ticks of play from the fixture's load, every copy alike: at 60 the reviver gets one Revive Powder (player 1:
    // the party's pack; 2-6: their own bag); from 90 to 150 the two are held 15 apart (the one who is not player 1 moved); at 150 the downed
    // goes down; at 180 the reviver presses Cross; its YES comes a second after it is asked (coop_prompt).
    if (static const char *revive = TestEnv("DC_COOP_TEST_SEAT_REVIVE"); revive != nullptr && UserStatus != nullptr && std::strchr(revive, ':') != nullptr &&
                                                                          !NetplayStateLoadPending() && NetplayStateFileLoaded()) {
        COOP_LOCAL_FN(test) static int t = 0;
        const int  downed = std::atoi(revive);
        const int  reviver = std::atoi(std::strchr(revive, ':') + 1);
        const auto slot = [](int p) { return BodySlotOf(p); };

        t++;
        if (t == 60) {
            if (reviver == 1) {
                ((CDngStatusData *) UserStatus)->GetItem(ITEM_REVIVAL_POWDER, 0);
            } else {
                BodyScope body(slot(reviver));

                PartnerGetItem(ITEM_REVIVAL_POWDER, -1, false);
            }
            std::fprintf(stderr, "seats: test: revive: P%d's Revive Powders %d, P%d down next\n", reviver, RevivePowders(reviver), downed);
        }
        if (t >= 90 && t <= 150) {
            const int moved = downed != 1 ? downed : reviver;
            const int other = moved == downed ? reviver : downed;
            float     at[3] = {CharaMain.pos[0], CharaMain.pos[1], CharaMain.pos[2]};

            if (other != 1) {
                BodyScope body(slot(other));

                at[0] = CurBody().pos[0];
                at[1] = CurBody().pos[1];
                at[2] = CurBody().pos[2];
            }
            BodyScope body(slot(moved));

            if (CurBody().chara != nullptr) {
                CurBody().pos[0] = at[0] + 15.0f;
                CurBody().pos[1] = at[1];
                CurBody().pos[2] = at[2];
                CurBody().chara->frame->SetPosition(CurBody().pos);
            }
        }
        if (t == 150) {
            if (downed == 1) {
                UserStatus->hp[(int) UserStatus->cur_chara] = 0;
                BtActStatus.invincible_frames = 0;
                PlayerGoesDown(); // (as the downmenu hook downs him: at once, whatever the test's unhurt keeps off)
            } else {
                BodyScope body(slot(downed));

                SetLife(0);
                PartnerFalls("the seat revive test");
            }
            std::fprintf(stderr, "seats: test: revive: P%d goes down at link tick %lld\n", downed, (long long) NetplayLinkTick());
        }
        if (t == 180) {
            ReviveTestCross(coop::PlayerFromWire(reviver)); // (the seat test's setting)
            std::fprintf(stderr, "seats: test: revive: P%d presses Cross\n", reviver);
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_LIVES=1): every 30 link ticks on a floor, each player's life (player 1 the resident's, 2-6 their
    // bodies'), every copy, so a test sees whose life an item use changed.
    if (static const bool lives = TestEnvOn("DC_COOP_TEST_LIVES"); lives && NetplayLinkTick() % 30 == 0 && UserStatus != nullptr) {
        char line[160];
        int  at = std::snprintf(line, sizeof line, "p1 %d", (int) UserStatus->hp[UserStatus->cur_chara]);

        for (int slot = 1; slot < kMaxPlayers && at < (int) sizeof line - 16; slot++) {
            if (g_bodies[slot].chara != nullptr && g_bodies[slot].loaded_chara >= 0) {
                // (R3 S11, Jep 11-29: each player's own record, by its slot: in her floor's opening scene she is the game's player but the
                // globals' status is still player 1's member's, her life her record's. DC_COOP_MUTATE=lives_by_scope (twin): read in its
                // scope, as before: the runtime lint's "resident's body" there.)
                if (Mutated("lives_by_scope")) {
                    BodyScope body(slot);
                    LintSite  site("lives");
                    at += std::snprintf(line + at, sizeof line - at, " p%d %d", coop::BodyPlayerNo().n(), Life());
                } else {
                    at += std::snprintf(line + at, sizeof line - at, " p%d %d", slot + 1, LifeOf(g_bodies[slot]));
                }
            }
        }
        std::fprintf(stderr, "coop-lives: tick %lld %s\n", (long long) NetplayLinkTick(), line);
    }
}

// coop-entrance2 test hook (DC_NETPLAY_TEST_DESYNC_AT=N, the cave's desync path): copy 2's game random knocked once at link tick N,
// so the next checksum parts the copies and the link resyncs as after a real desync (read each tick: no test switch in the state set).
// coop-jointick: the town's tick asks too (CoopTalkIntoSlots; CoopStep is the dungeon's), once a tick whichever asks first.
void CoopTestDesyncKnock() {
    // (=+N, coop-jointick: N ticks after the lockstep first held three copies, a third's join, every copy's one tick: no wall time;
    // =^N, R3 S7b item 3's row: N ticks after it last grew back to three, a third's rejoin)
    static const char *desync_at = TestEnv("DC_NETPLAY_TEST_DESYNC_AT");
    COOP_LOCAL_FN(test) static long long   knocked = -1;

    if (desync_at == nullptr || !coop::LinkPlayer().joiner()) {
        return;
    }
    const bool      after_three = desync_at[0] == '+' || desync_at[0] == '^';
    const long long three = !after_three ? 0 : (long long) (desync_at[0] == '^' ? NetplayTestCopiesBack(3) : NetplayTestCopiesFrom(3));
    long long at = std::atoll(desync_at + (after_three ? 1 : 0)) + three;

    // (=N,N2,...: a knock at each, desyncs in a row: coop-desyncfiles' row of the last few kept)
    for (const char *next = std::strchr(desync_at, ','); !after_three && next != nullptr; next = std::strchr(next + 1, ',')) {
        if (std::atoll(next + 1) == (long long) NetplayLinkTick()) {
            at = std::atoll(next + 1);
        }
    }
    if ((!after_three || three >= 0) && (long long) NetplayLinkTick() == at && knocked != at) {
        knocked = at;
        PortRandSetState(PortRandState() ^ 0x5a5a5a5au);
        std::fprintf(stderr, "netplay: test: copy 2's game random knocked at link tick %lld (a desync)\n", at);
    }
}

void CoopStep(bool playing) {
    CoopPerfScope perf(kCoopPerfStep); // coop: perf
    ResidentHintTick();                // (R3 S11: the lint's hint, the roles as they are now, before the pair's scope opens: coop_player.cpp)
    // R3 S2 (r3-design.md 0R S-2, Jep 11-27): the floor's step runs in the scope of the body beside the game's player (StepBesideSlot: its
    // once-a-tick reads below), never in no scope (slot 1, player 2's, whoever played). Every body steps in its own scope inside it
    // (StepJoinerBodies). (coop-onepath S2: it was the pair partner's, NetplayPairPartner.)
    BodyScope beside(StepBesideSlot()); // (R3 S11: his walker of her walk-in his own)
    EntranceTableForgetForTest();      // (coop-desynce test hook)
    // coop-fpsound test hooks. DC_COOP_TEST_FP_TRACE=1: every 10 link ticks, player 1's view, down, lock, motion, heading and place,
    // player 2's place and swing, and whether her step runs (playing). DC_COOP_TEST_FP_FREEZE_AT=N[,N...]: player 1 frozen (his
    // AILMENT_FREEZE, 300 ticks, as a freezing item's) at each link tick N, every copy alike.
    static const std::vector<long long> freeze_at = [] {
        std::vector<long long> ticks;
        for (const char *at = TestEnv("DC_COOP_TEST_FP_FREEZE_AT"); at != nullptr && *at != 0;) {
            char *end = nullptr;
            ticks.push_back(std::strtoll(at, &end, 10));
            at = end != nullptr && *end == ',' ? end + 1 : "";
        }
        return ticks;
    }();
    if (!freeze_at.empty() && UserStatus != nullptr && std::find(freeze_at.begin(), freeze_at.end(), (long long) NetplayLinkTick()) != freeze_at.end()) {
        const int frozen = UserStatus->cur_chara;
        UserStatus->ailments[frozen] |= AILMENT_FREEZE;
        UserStatus->ailment_frames[frozen] = 300;
        std::fprintf(stderr, "coop-test: player 1 frozen at link tick %lld\n", (long long) NetplayLinkTick());
    }
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_FP_TRACE"); trace && NetplayLinkTick() % 10 == 0 && UserStatus != nullptr) {
        sceVu0FVECTOR rot;
        CharaMain.GetRotation(rot);
        std::fprintf(stderr, "fp-trace: tick %lld view %d down %d locked %d motion %d rot %.3f pos %.1f %.1f her %.1f %.1f swings %d playing %d\n",
                     (long long) NetplayLinkTick(), (int) viewMode__2, (int) PlayerLiesDown(), (int) BtActStatus.movement_locked,
                     (int) BtActStatus.motion_no, rot[1], CharaMain.pos[0], CharaMain.pos[2], CurBody().pos[0], CurBody().pos[2],
                     (int) CurBody().attacking, (int) playing);
    }
    // The camera stepped with the distance CoopBeforeMotion widened; DunMoveChara gets its own back.
    if (ResidentOwn().camera_widened) {
        NowCamera__3->SetDistance(ResidentOwn().camera_distance);
        ResidentOwn().camera_widened = false;
    }

    // (R3 S11, Jep 11-29: the pair partner the game's player, a joiner's copy apart: no partner body shown, its slot not read)
    const Partner *const pair_body = ScopeIsResident() ? nullptr : &CurBody();
    PresenceTrace("dungeon", pair_body != nullptr && pair_body->visible); // coop-p2absent
    CoopBodyBudgetFloorTest();                    // coop-memberstage4 (test only: DC_COOP_TEST_BODY_BUDGET)

    // coop-floorjoin2 (DC_COOP_DEBUG): once a second of floor ticks, whether the last tick left the partner to be drawn and
    // where (the draw itself does not run headless), with the renderer's texture misses so far, for x-floor-join -Case
    // late's "the partner is visible on both copies" after a snapshot join; and the floor's events as they begin and end
    // (BtEventMode, the running script), so a test sees an opening scene run. On stderr, unbuffered, as the catch-up's
    // lines are: the tests cut their logs at those lines.
    COOP_LOCAL_FN(log) static int  ticks = 0;
    // (coop-warmreset, WS7: put back at each warm-pair job as a fresh copy has it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(ticks, 0);
    COOP_LOCAL_FN(log) static bool was_event = false;
    COOP_LOCAL_FN(log) static int  event_began = 0;
    COOP_LOCAL_FN(log) static int  event_script = -1;
    const bool  event = BtEventMode != 0;

    if (CoopDebug() && ++ticks % 60 == 0) {
        std::fprintf(stderr, "coop-debug: draw %d: partner %s at (%.0f %.0f %.0f), player at (%.0f %.0f %.0f), task %d, texture misses %lu\n", ticks,
                    pair_body != nullptr && pair_body->visible ? "drawn" : "hidden", pair_body != nullptr ? pair_body->pos[0] : CharaMain.pos[0],
                    pair_body != nullptr ? pair_body->pos[1] : CharaMain.pos[1], pair_body != nullptr ? pair_body->pos[2] : CharaMain.pos[2], CharaMain.pos[0],
                    CharaMain.pos[1], CharaMain.pos[2], (int) gameTask, dc::render::PortTextureMisses());
    }
    if (CoopDebug() && event != was_event) {
        if (event) {
            event_began = ticks;
            event_script = (int) BtEventInfo.running_script_no;
            std::fprintf(stderr, "coop-debug: floor event begins: script %d, task %d, floor %d, at tick %d\n", event_script, (int) gameTask,
                         UserStatus != nullptr ? (int) UserStatus->cur_floor + 1 : 0, ticks);
        } else {
            std::fprintf(stderr, "coop-debug: floor event ends: script %d ran %d ticks, task %d, floor %d, at tick %d\n", event_script, ticks - event_began,
                         (int) gameTask, UserStatus != nullptr ? (int) UserStatus->cur_floor + 1 : 0, ticks);
        }
        was_event = event;
    }

    CoopTestDesyncKnock();
    StandInWeaponStep(); // coop: p2weapon
    ArrivalTrailTick();  // coop-arrivalfull: this copy's own arrival, recorded
    ArrivalWalkTick();   // coop-arrivalfull: the arriver's, played again
    // coop-onepath S2: every body is hidden here till its own step shows it again (a tick whose step ends early shows none: an event, apart),
    // its shown mark as the tick began kept for the others' walls (BodyStands). It was the pair partner's body alone: the seats' stayed
    // shown through a floor's event and its early ends. The game's player's slot (its body the globals) is no body: not read.
    for (int slot = 0; slot < kMaxPlayers; slot++) {
        if (slot != ResidentSlotPlayer() - 1 || Mutated("resident_body_read")) {
            g_shown_at_start[slot] = g_bodies[slot].visible && !(Mutated("step_pair_body") && slot != StepBesideSlot());
            g_bodies[slot].visible = g_bodies[slot].visible && Mutated("step_pair_body") && slot != StepBesideSlot();
        }
    }
    // R3 S11 (Jep 11-29): the game's player's slot shows no body, every player alike (players 1-6): its body is the globals, its slot a
    // record no step keeps. The pair step's hide above (each tick, its slot) skips the game's player since coop-r3-ownbody (DCO-463), so a
    // joiner's copy apart kept its own player's last "shown" there: the pause counted a second player 2 on her floor, playing, and her
    // apart question never held her world (test_zonechara, DCO-454's row). Its state, by number (not a body read). DC_COOP_MUTATE=
    // resident_shown_kept (twin): kept, as since DCO-463.
    if (const int resident = ResidentPlayer(); resident >= 1 && resident <= kMaxPlayers && !Mutated("resident_shown_kept")) {
        g_bodies[PlayerSlot(resident)].visible = false;
    }
    PartnerCameraTick(); // coop: cameras
    CoopWorldsSimTick(); // coop-worlds: its test exit
    KeyRingTest();       // coop-keyring: its test hook, apart too
    ItemSceneTest();     // pt1111c: the item scene's test hook
    // coop-readyscreen test hook (DC_COOP_TEST_READY_TABLE=1, x-ready-table): the ready check's decision for three and four players,
    // once, on the first floor tick after its fixture's load (the link holds two copies today: a third player's own run is not possible yet).
    if (static bool ready_table = TestEnvOn("DC_COOP_TEST_READY_TABLE"); ready_table && CoopWorldsStateFileWasLoaded()) {
        ready_table = false;
        coop::ready::TableTest();
    }
    GateOpenTick();      // coop-gateopen: a gate opened once stays open, apart too
    KeyDoorTick();       // coop-keydoor: key doors opening beside the game, apart too

    // coop: gaps2
    if (Enabled() && BtAllDrawFlag != 0 && NowDngMap != nullptr && CharaFrame != nullptr) {
        FollowAfterEvent(BtEventMode != 0 && !FloorIntro());
    }

    // coop: cameras (FloorIntro: the partner stands through the floor's opening)
    // coop-worlds: apart, the partner is on neither copy. coop-dungeonjoin: but for her own floor merge (her copy was there first),
    // from its start: she is the partner already while the other copy catches up (CoopWorldsFloorBecomePartner).
    // coop-b1lesson (Jep: "neither P2 or the old man ... show up"): and the floor's opening scene both copies play together
    // (B1's elder lesson): she stands there, drawn, through it (CoopWorldsPartnerStandsInScene).
    const bool scene_stand = CoopWorldsPartnerStandsInScene();
    // coop-sceneowner (Jep's 2026-11-04 playtest of the fix: "When P2 starts the cutscene and p1 joins, p1 turns into xiao"): her
    // joined floor scene plays on with her copy's player, her member drawn as it, and the partner stood beside it as her member
    // too (PickPartner: the party's next, hers): two of her, nothing of his. He is not on the floor until her scene's end (the
    // handover places him): no partner through it. DC_COOP_MUTATE=scene_partner_shown (twin): she stands beside herself, as before.
    // (coop-entrwin: but for his own entrance as a walker of her walk-in, which the partner draws as his member: EntranceWalkByPartner)
    const bool her_scene = CoopWorldsSceneOwner() == 2 && !Mutated("scene_partner_shown") && !EntranceWalkByPartner();

    ZoneTestFloorStep(); // coop-forcefloor: the test floor's force, at its start script, apart too

    // coop-six6 (C3, the floor rejoin): a star joiner's first replayed tick read "apart" and stepped no partner (player 2 untargetable on the
    // joiner alone, OUT OF SYNC). R1 (Jep 11-27): its worlds merge at the group's state set's apply now (CoopWorldsJoinedGroupApplied), so
    // the replay plays together from its first tick: no replay read here. Twin DC_COOP_MUTATE=star_replay_partner_apart: there.

    if (!Enabled() || BtAllDrawFlag == 0 || (BtEventMode != 0 && !FloorIntro() && !scene_stand) || NowDngMap == nullptr || CharaFrame == nullptr ||
        (CoopWorldsPairApart() && !NetplayStayerMerge()) || her_scene) {
        return;
    }

    COOP_LOCAL_FN(log) static int log_wait = 0;

    if (--log_wait <= 0) {
        LogPads();
        log_wait = 120;
    }

    // coop-party: test hook (DC_COOP_RESET_AT=N): on the Nth tick of play, a session reset, then the
    // state both copies must agree on after it.
    static const char *reset_at = TestEnv("DC_COOP_RESET_AT");
    COOP_LOCAL_FN(test) static int         reset_ticks = 0;

    if (reset_at != nullptr && playing && ++reset_ticks == std::atoi(reset_at)) {
        CoopResetForSession();
        std::printf("coop: session state loaded %d choice %d down %d revive %d busy %d wheel %d editor %d lives %d %d %d %d %d %d\n",
                    CurBody().loaded_chara, CurOwn().choice, CurBody().down, CurOwn().revive, CurBody().busy, (int) WheelOpen(),
                    (int) CoopGeoramaPartnerHolds(), CurBody().stand_in_life[0], CurBody().stand_in_life[1], CurBody().stand_in_life[2],
                    CurBody().stand_in_life[3], CurBody().stand_in_life[4], CurBody().stand_in_life[5]);
    }

    NewFloorCheck();     // coop-party
    // coop-p12sweep5 (the class "player 2's body alone"): what is the floor tick's own, once (StepPrompt: the game's player's member and the item
    // sheet's reload after a scene; the one ring effect's step), on every copy every tick of play, whatever bodies walk: it ran inside player 2's
    // body's walk alone (with player 3 the host's pair partner, or player 2 off the floor, the reload never came and a ring player 3 cast stood
    // still). DC_COOP_MUTATE=once_on_body_two (twin): player 2's body's walk alone, as before.
    if (playing && UserStatus != nullptr && !Mutated("once_on_body_two")) {
        StepPrompt();
        RingEffectStep();
    }

    // R3 S2b (Jep 11-28): the floor's zone step (the leave-floor switch: nobody on the floor plays the floor's member, its lowest player is
    // switched to it; the zone test hooks) is the floor's, once a tick before any body's pick loads; then every body's step, then the floor's
    // own inventory step (P1's send and its test bot). (coop-onepath S2: both ran inside the pair partner's step, or after it when it ended early.)
    ZoneStep();
    StepJoinerBodies(playing, scene_stand);
    InventoryStep(playing); // coop-inventory: P1's send (R3) and its test bot
}

// coop-wave1a: his first-person view as his own row (coop.hpp). In the twin his view is retail's GAME_TASK_EYE_CAMERA again.
bool CoopPlainPlay() {
    return gameTask == GAME_TASK_PLAY && viewMode__2 == 0;
}

bool CoopEyePlay() {
    return gameTask == GAME_TASK_EYE_CAMERA || (gameTask == GAME_TASK_PLAY && viewMode__2 != 0);
}

// coop-wave1a (localaudit 3.2, class R): this copy's own player's first-person view, for the look on the left stick (the
// keyboard's and mouse's look and the gyro's "first person": a local input mapping), on a floor or in a town. Linked on her copy, hers (her R2,
// PartnerFirstPerson); else his row. It read the world's task, so his view turned her look on and hers never did.
// DC_COOP_MUTATE=look_left_shared (twin): his view on every copy, as before.
// coop-six6 (wave 6 #5): a copy of players 3-6 its own player's (their body's R2 view, PartnerFirstPerson in their slot), as hers.
// DC_COOP_MUTATE=eye_partner_only (twin): player 2's copy alone; a copy of players 3-6 read player 1's view, as before.
bool CoopOwnFirstPerson(bool dungeon, bool town_view) {
    const int  own = coop::LinkPlayer().n();
    const bool hers = own >= 2 && own <= kMaxPlayers && !(own >= 3 && Mutated("eye_partner_only")) && !CoopWorldsPairApart() && !Mutated("look_left_shared");
    bool       body_view = false;

    if (hers && dungeon) {
        BodyScope body(BodySlotOf(own));

        body_view = PartnerFirstPerson();
    }
    const bool on = dungeon ? (hers ? body_view : CoopEyePlay()) : town_view && !hers; // (a town's view is his alone)
    COOP_LOCAL_FN(log) static bool said = false;

    if (on != said) {
        said = on;
        std::fprintf(stderr, "coop: this copy's look on the left stick %s (player %d's first-person view) at link tick %lld\n", on ? "on" : "off",
                     hers ? own : 1, (long long) NetplayLinkTick());
    }
    return on;
}

int CoopEyeTask() {
    return Mutated("eye_task_shared") ? GAME_TASK_EYE_CAMERA : GAME_TASK_PLAY;
}

bool CoopPartnerTarget(float *out_position, float *out_heading, int *out_since_attack, int *out_chara) {
    // (R3 S11, lane D, Jep 11-29: the game's player's own slot is no target body: CoopStep hides it each tick, by number; not read)
    if (!Enabled() || ScopeIsResident() || !CurBody().visible || CurBody().down > 0) {
        return false;
    }

    sceVu0CopyVector(out_position, CurBody().pos);

    if (out_heading != nullptr) {
        sceVu0CopyVector(out_heading, CurBody().heading);
    }

    if (out_since_attack != nullptr) {
        *out_since_attack = CurBody().since_attack;
    }

    if (out_chara != nullptr) {
        *out_chara = CurBody().loaded_chara;
    }

    return true;
}

// coop-forestback (12-04, the scope lint's "resident's body read in its own scope" as player 1's game closed): this copy's player (2-6) becomes
// the game's player on a floor: player 1's game closed, or he left it there. What ran beside the game then, stepped by the group's lockstep alone,
// had no end: player 1's open ring stayed up, a door's question stood unanswered on its screen, a door's run went on with the record that is no body
// any more. It all ends here, every player's, while that record is still its body (a group that plays on without player 1: its leader's alone). DC_COOP_MUTATE=beside_runs_kept (twin): not ended, as before.
void coop::BesideRunsEnd(int slot_alone) {
    if (Mutated("beside_runs_kept")) {
        return;
    }
    WheelsEnd(slot_alone);
    KeyPickEndRunsForStay(slot_alone);
}

// coop-rejoin (12-04): a player (2-6) is gone from the game (a quit, a drop, a crash): all this copy still has of them ends here, so who comes
// again comes as a first-time joiner does. Player 2, who quit beside player 1 in a house, was still "in the room" on his copy and on no other:
// back in the house they stood at two places (OUT OF SYNC). Called where their going takes effect: on a lockstep's one tick on every copy that
// stays (MembersCommandApply), and on a copy left alone (Close, NetplayPeerGoneApart). What is theirs to come back to (bag, profile, member,
// seat) is not here. DC_COOP_MUTATE=leaver_kept (twin): kept, as before.
void coop::PlayerForget(coop::PlayerNum player) {
    if (player.host() || Mutated("leaver_kept")) {
        return;
    }
    const int slot = player.slot();

    WheelsEnd(slot);
    KeyPickResetForSession(slot); // (a jump across a gap is the world's: it goes on)
    PartyResetForSession(slot);
    g_combats[slot] = Combat{};
    UsePromptResetForSession(slot);
    TownForget(player);
    CoopP2TownMenuResetForSession(slot);
    ActorMenusResetForResync(slot);
}

void CoopResetForSession(bool own_take) {
    // Party (coop_party.cpp): the partner unloaded, no pick, nobody down, stand-in lives full.
    // The DC_COOP_MUTATE=sessionreset twin skips it, and its test must then fail.
    if (!Mutated("sessionreset")) {
        PartyResetForSession();
    }

    ActorSequencesReset();        // coop-actorswap: no retail sequence held
    WheelResetForSession();       // pad 2's wheel closed (coop_wheel.cpp)
    KeyPickResetForSession();     // coop-keypick: her key picker closed (coop_interact.cpp)
    UsePromptResetForSession();   // coop-p2prompt: no prompt open (coop_useprompt.cpp)
    PromptResetForSession();      // no swap question waiting (coop_prompt.cpp)
    FullMenuResetForSession(own_take); // the game's menu not open beside the world (coop_fullmenu.cpp; a self-take keeps its own local one)
    TownResetForSession();        // the town partner reloads on the next town tick (coop_town.cpp)
    CoopGeoramaResetForSession(); // the town editor back to player 1 (coop_georama.cpp)
    CoopP2GeoramaResetForSession(); // coop-town: player 2's own Georama closed
    CoopP2TownMenuResetForSession(); // coop-town: player 2's own menu closed

    CombatResetForSession(); // combat as a fresh boot has it (coop_combat.cpp, combat thread)
    CameraResetForSession(); // the cameras as they boot (coop_camera.cpp, cameras thread)
    MenuResetForSession();   // coop-menus: both overlays closed, P2 on the floor
    ResidentOwn().event_held = false; // no event under way (FollowAfterEvent, gaps2)
    // coop-stalestart (Jep 11-28): the partner body's shown mark is written on a floor's tick only (CoopStep) and neither a resync nor a
    // merge's checkpoint carries a raw block: a copy that left the floor apart kept its own last floor value into the town, the other
    // its own, and the checksum compares it (OUT OF SYNC at 60 after the merge, again after every resync). A fresh session's: none.
    // DC_COOP_MUTATE=floor_marks_kept (twin): each copy's own, as before.
    if (!Mutated("floor_marks_kept")) {
        std::fill(std::begin(g_shown_at_start), std::end(g_shown_at_start), false);
    }
    // Audio (coop_audio.cpp): its reset, if it keeps any, goes here.

    // coop-r3-resets test hook (DC_COOP_TEST_RESETTRACE=1): each body player's record (players 2-6) as the reset leaves it: the next session
    // starts from these (test_downmenu's session-end row).
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_RESETTRACE"); trace) {
        for (int player = 2; player <= kMaxPlayers; player++) {
            const int slot = PlayerSlot(player);
            int       downs = 0;

            for (const int left : g_bodies[slot].down_left) {
                downs += left > 0 ? 1 : 0;
            }
            std::printf("coop: session reset: player %d down %d members down %d revive %d lock %d swings %d\n", player, g_bodies[slot].down, downs,
                        g_own[slot].revive, g_combats[slot].lock, g_bodies[slot].swings);
        }
    }
}

void CoopResetForJob() {
    // (job_menu_kept, warm-repeat-selftest's -MenuTwin: the last job's menu is kept, so its session reset, which resets the menus
    // too, is left out with it, as before this reset)
    if (!TestJobResetKept("job_session_kept") && !TestJobResetKept("job_menu_kept")) {
        CoopResetForSession();
    }
    CoopWorldsResetForJob(); // (its own twins: job_gate_kept, job_trace_kept)
    if (!TestJobResetKept("job_scratch_kept")) {
        PartyResetForJob();
        AudioResetForJob();
        MessageResetForJob();
        CamtestResetForJob();
    }
}

std::string CoopJobLeftovers() {
    char vote[64];
    char line[256];
    int  loaded = 0, shots = 0, flashes = 0;

    CoopWorldsJobLeftovers(vote, sizeof vote);
    RingJobLeftovers(&loaded, &shots, &flashes);
    std::snprintf(line, sizeof line, "wheel opens %d stepped %lld, targets on p2 %d, ring %d shots %d flashes %d, %s, presence %d, voice %d, dry %d",
                  WheelJobOpens(), WheelJobStepped(), TargetsOnPartner(), loaded, shots, flashes, vote, PartyJobPresenceCalls(), VoiceJobChara(),
                  MessageJobDry());
    return line;
}

// coop-six5 F0b: coop_core.hpp.
namespace coop {
int OwnSlot() {
    const int me = coop::LinkPlayer().n();
    return me >= 2 && me <= kMaxPlayers ? me - 1 : 0; // (player 2: me - 1 is the partner slot)
}

bool PresentsOwnBody() {
    return OwnSlot() != 0;
}

bool ThisCopyJoins() {
    return OwnSlot() != 0;
}
} // namespace coop
