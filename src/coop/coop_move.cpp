// coop_move.cpp: each player's movement tuning (coop-onemove, coop_move.hpp).

#include "coop/coop_move.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // ActorSwapped (the twin)
#include "coop/coop_core.hpp" // Mutated
#include "coop/coop_player.hpp" // ResidentPlayer
#include "coop/netplay.hpp"     // NetplayLinkTick
#include "coop/coop_state.hpp"
#include "coop/player_no.hpp"

#include <cstdio>
#include <cstdlib>

namespace coop {
namespace {
// Each player's run tuning, players 1-6 alike; 0: none of its own (this copy's game-wide one, the same on every linked copy). A
// per-player mod writes its player's value here, so every copy moves that player's body by it and the checksum compares it.
float g_run_scale[kPlayerNoMax] = {};
COOP_SHARED(g_run_scale);
} // namespace

float OwnRunScale() {
    static const float scale = [] {
        const char *env = TestEnv("DC_COOP_TEST_RUN_SCALE");
        const float value = env != nullptr ? std::strtof(env, nullptr) : 1.0f;

        if (env != nullptr) {
            std::fprintf(stderr, "coop-move: test: this copy's run is retail's times %.3f\n", value);
        }
        return value > 0.0f ? value : 1.0f;
    }();
    return scale;
}

float MoveRunScale(PlayerNum player) {
    const float own = g_run_scale[player.slot()];

    return own != 0.0f ? own : OwnRunScale();
}

float ResidentRunScale() {
    if (ActorSwapped() > 0 && MoveBodiesUntuned()) {
        return 1.0f; // (the twin: a body's step, swapped in, runs untuned)
    }
    const int resident = ResidentPlayer(); // (the game's int entry: 0 with nobody resident, player 1's tuning then)

    for (const PlayerNum player : Players()) {
        if (player.slot() + 1 == resident) {
            return MoveRunScale(player);
        }
    }
    return MoveRunScale(kHost);
}

void SayBodyRunForTest(PlayerNum player, float pace, const char *where) {
    static const bool test = TestEnv("DC_COOP_TEST_RUN_SCALE") != nullptr;

    if (test && NetplayLinkTick() % 60 == 0) {
        std::fprintf(stderr, "coop-move: test: tick %lld: player %d's body runs %.4f a tick (%s)\n", (long long) NetplayLinkTick(), player.slot() + 1,
                     pace, where);
    }
}

bool MoveBodiesUntuned() {
    return Mutated("onemove_resident");
}
} // namespace coop
