// coop-transitions: see coop_transitions.hpp.
#include "coop/coop_transitions.hpp"

#include "coop/coop.hpp"
#include "coop/coop_loadprof.hpp"
#include "coop/netplay.hpp"
#include "platform/config.hpp"

#include <cstdio>

// Test hook DC_COOP_TEST_TRANSITIONS=fast: Fast from the moment the test's saved state is loaded (a saved state is taken and
// checked under Normal, as its maker ran; Fast before it would load it otherwise). Off in play.
bool CoopFastTransitions() {
    static const bool test_fast = TestEnvIs("DC_COOP_TEST_TRANSITIONS", "fast");
    const bool        fast = dc::platform::ConfigGet().coop_fast_transitions || (test_fast && NetplayStateFileLoaded());
    return fast && !TestEnvIs("DC_COOP_MUTATE", "transitions_normal");
}

int CoopHouseDoorFadeFrames() {
    return CoopFastTransitions() ? 10 : 100;
}

#include "coop/coop_worlds.hpp"

namespace dc::game {
extern int mode;        // main.cpp: the game's mode (2 a town, 3 a dungeon)
extern int BtEventMode; // a dungeon's event running (a story scene)
} // namespace dc::game

bool CoopTransitionHere() {
    if (!CoopFastTransitions()) {
        return false;
    }
    const int game_mode = dc::game::mode;
    if (game_mode == 2) {
        return !CoopWorldsTownSceneHere();
    }
    return game_mode == 3 && dc::game::BtEventMode == 0;
}

int CoopTransitionFadeFrames(int frames) {
    if (frames <= kFastFadeFrames || !CoopTransitionHere()) {
        return frames;
    }
    char line[96];
    std::snprintf(line, sizeof line, "fade: %d frames -> %d (Transitions Fast)", frames, kFastFadeFrames);
    CoopLoadMark(line); // (DC_COOP_TEST_LOAD_PROFILE only)
    return kFastFadeFrames;
}

float CoopTransitionFadeSpeed(float speed) {
    const float fast = 128.0f / (float) kFastFadeFrames;

    if (speed <= 0.0f || speed >= fast || !CoopTransitionHere()) {
        return speed;
    }
    char line[96];
    std::snprintf(line, sizeof line, "fade: speed %.2f -> %.2f (Transitions Fast)", speed, fast);
    CoopLoadMark(line); // (DC_COOP_TEST_LOAD_PROFILE only)
    return fast;
}
