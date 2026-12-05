// coop-houseload: see coop_loadprof.hpp.
#include "coop/coop_loadprof.hpp"

#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

#include "coop/coop.hpp"
#include "coop/coop_perf.hpp" // CoopLoadStepTimer
#include "coop/coop_state.hpp" // R2: COOP_LOCAL
#include "coop/coop_transitions.hpp" // CoopFastTransitions
#include "coop/coop_worlds.hpp" // CoopWorldsApart
#include "coop/netplay.hpp" // NetplayLinkUp

namespace {
long long g_load_tick = 0; // (coop-loadbase: CoopLoadControlTick's count, a mark's " tick N": the loads' ticks, noise-free)
COOP_LOCAL(g_load_tick, "this copy's load timings (the log's)");
}

void CoopLoadMark(const char *what) {
    static const bool on = TestEnvOn("DC_COOP_TEST_LOAD_PROFILE");
    if (!on) {
        return;
    }
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    COOP_LOCAL_FN(log) static double                  last = 0.0;
    const double                   now = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::fprintf(stderr, "houseload: %s at %.1f ms (+%.1f) tick %lld\n", what, now, now - last, g_load_tick);
    last = now;
}

namespace {
bool g_load_ran = false;
COOP_LOCAL(g_load_ran, "this copy's load timings (the log's)");
bool g_place_changed = false; // (the watcher: a place changed since control last came back)
COOP_LOCAL(g_place_changed, "this copy's load timings (the log's)");
// coop-loadbase: under DC_COOP_TEST_LOAD_PROFILE a zone's load and then its ticks to control, each timed by Chronicle's load
// profile (CoopLoadStepTimer's "coop-wepmenu: <what> held the game thread ..." line: reads, png, textures, visual, mesh)
std::unique_ptr<CoopLoadStepTimer> g_load_step;
COOP_LOCAL(g_load_step, "this copy's load timings (the log's)");
bool LoadProfileOn() {
    static const bool on = TestEnvOn("DC_COOP_TEST_LOAD_PROFILE");
    return on;
}
}

void CoopLoadStepStart() {
    if (LoadProfileOn()) {
        g_load_step.reset();
        g_load_step = std::make_unique<CoopLoadStepTimer>("loadstep: a zone's load");
    }
}

void CoopLoadTickBegins() {
    g_load_ran = false;
}

void CoopLoadNoteLoadRan() {
    g_load_ran = true;
    CoopLoadMark("load: a zone's load done"); // (test hook)
    if (g_load_step) {
        g_load_step.reset(); // (its line)
        g_load_step = std::make_unique<CoopLoadStepTimer>("loadstep: the load's end to control");
    }
}

bool CoopLoadRanThisTick() {
    return g_load_ran;
}

bool CoopLoadMutated(const char *what) {
    COOP_TEST_MUTATED("DC_COOP_MUTATE", what, kMutateWhole);
}

namespace {
int g_press_mode = -1; // (this tick's mode and task, as CoopLoadControlTick saw them: a press mark's)
COOP_LOCAL(g_press_mode, "this copy's load timings (the log's)");
int g_press_task = -1;
COOP_LOCAL(g_press_task, "this copy's load timings (the log's)");
unsigned g_press_held = 0;
COOP_LOCAL(g_press_held, "this copy's load timings (the log's)");

void MarkPresses(unsigned buttons) {
    if ((buttons & ~g_press_held) != 0) {
        char line[96];
        std::snprintf(line, sizeof line, "press %04x (mode %d task %d)", buttons & ~g_press_held, g_press_mode, g_press_task);
        CoopLoadMark(line);
    }
    g_press_held = buttons;
}
} // namespace

void CoopLoadPressTick(unsigned buttons) {
    if (!LoadProfileOn() || CoopLoadMutated("press_mark_tick_start")) {
        return;
    }
    MarkPresses(buttons);
}

void CoopLoadControlTick(bool control, int mode, int task, unsigned buttons, int where) {
    static const bool on = TestEnvOn("DC_COOP_TEST_LOAD_PROFILE");
    if (!on) {
        return;
    }
    using Clock = std::chrono::steady_clock;
    COOP_LOCAL_FN(log) static Clock::time_point last{};
    COOP_LOCAL_FN(log) static int               last_control = -1;
    COOP_LOCAL_FN(log) static int               last_mode = -1;
    const Clock::time_point  now = Clock::now();
    char                     line[96];
    g_load_tick++;
    if (last != Clock::time_point{}) {
        const double ms = std::chrono::duration<double, std::milli>(now - last).count();
        if (ms > 25.0) {
            std::snprintf(line, sizeof line, "slow tick of %.1f ms (mode %d task %d)", ms, mode, task);
            CoopLoadMark(line);
        }
    }
    last = now;
    COOP_LOCAL_FN(log) static int last_where = -1;
    if (where != last_where) {
        std::snprintf(line, sizeof line, "place %d -> %d", last_where, where);
        CoopLoadMark(line);
        g_place_changed = last_where >= 0;
        last_where = where;
    }
    COOP_LOCAL_FN(log) static int last_task = -1;
    if (task != last_task) { // (the mode's state: a floor's task, a town's own mode, 1000 + a room's)
        std::snprintf(line, sizeof line, "state %d -> %d (mode %d)", last_task, task, mode);
        CoopLoadMark(line);
        last_task = task;
    }
    if (mode != last_mode) {
        std::snprintf(line, sizeof line, "mode %d -> %d", last_mode, mode);
        CoopLoadMark(line);
        last_mode = mode;
    }
    g_press_mode = mode;
    g_press_task = task;
    if (CoopLoadMutated("press_mark_tick_start")) { // (the twin: the pad as the tick starts, before a link has given this tick's)
        MarkPresses(buttons);
    }
    if ((control ? 1 : 0) != last_control) {
        // (the guards' twin, DC_COOP_MUTATE=load_tick_slow: a load 100 ms slower, its time spent before control comes back after a
        // change of place, where the paced clock cannot make it up)
        // (wr-harness: load_tick_slow_coop, the same on a co-op copy only, linked or apart: the town guard's pair, alone and co-op in one job; its co-op row goes to town apart;
        // wr-loadpair: load_tick_slow_fast, the same under Fast Transitions only: the Fast town row's pair with Normal's alone run)
        if (control && g_place_changed && (CoopLoadMutated("load_tick_slow") || ((NetplayLinkUp() || CoopWorldsPairApart()) && CoopLoadMutated("load_tick_slow_coop")) ||
                                           (CoopFastTransitions() && CoopLoadMutated("load_tick_slow_fast")))) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (control) {
            g_place_changed = false;
            g_load_step.reset(); // (coop-loadbase: its line, the load's end to control)
        }
        last_control = control ? 1 : 0;
        std::snprintf(line, sizeof line, "control %s (mode %d task %d)", control ? "on" : "off", mode, task);
        CoopLoadMark(line);
    }
}
