// coop-houseload: see coop_loadprof.hpp.
#include "coop/coop_loadprof.hpp"

#include <chrono>
#include <cstdio>
#include <thread>

#include "coop/coop.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

void CoopLoadMark(const char *what) {
    static const bool on = TestEnvOn("DC_COOP_TEST_LOAD_PROFILE");
    if (!on) {
        return;
    }
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    static double                  last = 0.0;
    const double                   now = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::fprintf(stderr, "houseload: %s at %.1f ms (+%.1f)\n", what, now, now - last);
    last = now;
}

namespace {
bool g_load_ran = false;
COOP_LOCAL(g_load_ran, "this copy's load timings (the log's)");
bool g_place_changed = false; // (the watcher: a place changed since control last came back)
COOP_LOCAL(g_place_changed, "this copy's load timings (the log's)");
}

void CoopLoadTickBegins() {
    g_load_ran = false;
}

void CoopLoadNoteLoadRan() {
    g_load_ran = true;
    CoopLoadMark("load: a zone's load done"); // (test hook)
}

bool CoopLoadRanThisTick() {
    return g_load_ran;
}

bool CoopLoadMutated(const char *what) {
    COOP_TEST_MUTATED("DC_COOP_MUTATE", what, kMutateWhole);
}

void CoopLoadControlTick(bool control, int mode, int task, unsigned buttons, int where) {
    static const bool on = TestEnvOn("DC_COOP_TEST_LOAD_PROFILE");
    if (!on) {
        return;
    }
    using Clock = std::chrono::steady_clock;
    static Clock::time_point last{};
    static int               last_control = -1;
    static int               last_mode = -1;
    const Clock::time_point  now = Clock::now();
    char                     line[96];
    if (last != Clock::time_point{}) {
        const double ms = std::chrono::duration<double, std::milli>(now - last).count();
        if (ms > 25.0) {
            std::snprintf(line, sizeof line, "slow tick of %.1f ms (mode %d task %d)", ms, mode, task);
            CoopLoadMark(line);
        }
    }
    last = now;
    static int last_where = -1;
    if (where != last_where) {
        std::snprintf(line, sizeof line, "place %d -> %d", last_where, where);
        CoopLoadMark(line);
        g_place_changed = last_where >= 0;
        last_where = where;
    }
    static int last_task = -1;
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
    static unsigned held = 0;
    if ((buttons & ~held) != 0) {
        std::snprintf(line, sizeof line, "press %04x (mode %d task %d)", buttons & ~held, mode, task);
        CoopLoadMark(line);
    }
    held = buttons;
    if ((control ? 1 : 0) != last_control) {
        // (the guards' twin, DC_COOP_MUTATE=load_tick_slow: a load 100 ms slower, its time spent before control comes back after a
        // change of place, where the paced clock cannot make it up)
        if (control && g_place_changed && CoopLoadMutated("load_tick_slow")) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (control) {
            g_place_changed = false;
        }
        last_control = control ? 1 : 0;
        std::snprintf(line, sizeof line, "control %s (mode %d task %d)", control ? "on" : "off", mode, task);
        CoopLoadMark(line);
    }
}
