// coop-houseload: see coop_loadprof.hpp.
#include "coop/coop_loadprof.hpp"

#include <chrono>
#include <cstdio>

#include "coop/coop.hpp"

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

bool CoopLoadMutated(const char *what) {
    return TestEnvIs("DC_COOP_MUTATE", what);
}
