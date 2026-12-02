#include "coop/game_ns.hpp"
#include "coop/coop_bot.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp"  // PlayerInMenu, kMaxPlayers
#include "coop/coop_camera.hpp" // SteerOwnAngle
#include "coop/coop_core.hpp"   // Mutated, TestEnv
#include "coop/coop_town.hpp"   // CoopTownPlayerPos
#include "coop/coop_worlds.hpp" // CoopWorldsAsks, CoopWorldsApart
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

// coop-bots (Jep, 11-23; Jep: a way to test, not a feature): the test hook DC_COOP_BOT=1 plays this copy's player (and the pane windows
// it starts, which inherit it) with no controller, for a playtest with fewer controllers than seats. Each tick its pad is the first of:
//   1. A menu of its own open: Circle till it shuts (it never presses Triangle, Start, Select or a shoulder button).
//   2. A question for its player (a ready check, a gate's vote or go-along, a door's, a gathered gate's, apart a call to come along) is
//      answered yes: Cross 40 ticks after it shows (past the question's half-second grace; the hand starts on yes), again every 90.
//   3. Apart (its leader elsewhere): nothing; his call brings it (2.).
//   4. Its leader (DC_COOP_BOT_LEADER, player 1 by default) shown on this copy: past 40 units the stick toward him at full tilt, 20-40
//      half, nearer nothing (no bumping); held toward him 90 ticks while 2 units nearer at most (a wall): 30 ticks 45 degrees aside, the
//      side changing each time. In town it never steps onto event ground (a town exit, a door, the way into a dungeon: its walk onto one
//      would take it there alone, a split): the ground 8, 16 and 24 units ahead is looked at first, and with an event there it stands.
// Each change of what it does is one line, "coop-bot: player P ...". Twins (DC_COOP_MUTATE): bot_no_follow (4. off), bot_no_answer (2. off),
// bot_walks_onto_events (4.'s look ahead off).

int CoopTownGroundEventAt(const float *at); // coop_town.cpp: the town event of the ground under at (0 none, -1 no ground)

namespace coop {

namespace {

constexpr float kFollowFar = 40.0f;
constexpr float kFollowNear = 20.0f;

struct Bot {
    long long     key = 0; // the clock value last decided (a link tick, or apart its own clock), and its pad
    bool          started = false;
    long long     tick = -1; // the bot's own steps, one a decision: every timer below counts these
    InputPadState pad{};
    long long     asked_at = -1;
    long long     stuck_from = -1;
    float         stuck_d = 0.0f;
    long long     aside_until = -1;
    int           aside = 1;
    std::string   doing;
};

Bot g_bot;
COOP_LOCAL(g_bot, "a test's bot (this copy's)");

std::uint8_t Axis(float v) {
    return (std::uint8_t) std::clamp((int) std::lround(128.0f + v * 127.0f), 0, 255);
}

// The world's (dx, dz) turned by turn, as a unit step.
void Heading(float dx, float dz, float turn, float *mx, float *mz) {
    const float flat = std::hypot(dx, dz);
    const float x = dx / flat, z = dz / flat;

    *mx = x * cosf(turn) - z * sinf(turn);
    *mz = x * sinf(turn) + z * cosf(turn);
}

// The stick that walks player that way at tilt: its copy's camera yaw undone, as the walk turns the stick by it.
void StickToward(InputPadState &pad, coop::MaybePlayer player, float mx, float mz, float tilt) {
    const float angle = SteerOwnAngle(player == coop::kHost ? 0 : 1);

    pad.left_x = Axis(tilt * (mx * cosf(angle) - mz * sinf(angle)));
    pad.left_y = Axis(tilt * (mx * sinf(angle) + mz * cosf(angle)));
}

// In town: no event ground 8, 16 or 24 units from me that way (on a floor: always clear).
bool ClearAhead(const float *me, float mx, float mz) {
    if (BotOnFloor() || Mutated("bot_walks_onto_events")) {
        return true;
    }
    for (float k = 8.0f; k <= 24.0f; k += 8.0f) {
        const float at[4] = {me[0] + mx * k, me[1], me[2] + mz * k, 1.0f};

        if (CoopTownGroundEventAt(at) > 0) {
            return false;
        }
    }
    return true;
}

bool PlayerPos(coop::MaybePlayer player, float *out) {
    return BotOnFloor() ? FloorPlayerPos(player.n(), out) : CoopTownPlayerPos(player.n(), out);
}

void Doing(coop::MaybePlayer player, const char *what, float d = -1.0f) {
    if (g_bot.doing == what) {
        return;
    }
    g_bot.doing = what;
    if (d >= 0.0f) {
        std::fprintf(stderr, "coop-bot: player %d %s (%.0f units) at bot step %lld\n", player.n(), what, d, g_bot.tick);
    } else {
        std::fprintf(stderr, "coop-bot: player %d %s at bot step %lld\n", player.n(), what, g_bot.tick);
    }
}

InputPadState Decide(coop::MaybePlayer player, long long tick) {
    InputPadState pad{};

    pad.connected = true;
    // 1. a menu of its own: Circle till it shuts
    if (PlayerInMenu(player.n())) {
        pad.buttons = tick % 20 < 2 ? kInputCircle : 0;
        Doing(player, "shuts a menu of its own (Circle)");
        return pad;
    }
    // 2. its question: yes
    if (CoopWorldsAsks(player.n()) && !Mutated("bot_no_answer")) {
        if (g_bot.asked_at < 0) {
            g_bot.asked_at = tick;
        }
        const long long up = tick - g_bot.asked_at;

        pad.buttons = up >= 40 && (up - 40) % 90 < 2 ? kInputCross : 0;
        Doing(player, "answers its question yes (Cross)");
        return pad;
    }
    g_bot.asked_at = -1;
    // 3. apart: this copy plays its player in the resident's place, its leader elsewhere
    if (CoopWorldsApart()) {
        Doing(player, "waits apart (its leader's call brings it)");
        return pad;
    }

    float            me[4] = {}, lead[4] = {};
    static const int leader = std::clamp(TestEnvPlayer("DC_COOP_BOT_LEADER", 1), 1, kMaxPlayers);

    if (coop::PlayerFromWire(leader) == player || !PlayerPos(player, me) || !PlayerPos(coop::PlayerFromWire(leader), lead)) {
        Doing(player, "waits (its leader is not here)");
        return pad;
    }
    // 4. its leader
    const float to_lead = std::hypot(lead[0] - me[0], lead[2] - me[2]);

    if (Mutated("bot_no_follow") || to_lead < kFollowNear) {
        g_bot.stuck_from = -1;
        Doing(player, Mutated("bot_no_follow") ? "stands (bot_no_follow)" : "waits by its leader", to_lead);
        return pad;
    }
    const bool aside = tick < g_bot.aside_until;
    float      mx = 0.0f, mz = 0.0f;

    Heading(lead[0] - me[0], lead[2] - me[2], aside ? g_bot.aside * 0.785f : 0.0f, &mx, &mz);
    if (!ClearAhead(me, mx, mz)) {
        g_bot.stuck_from = -1;
        Doing(player, "stands short of event ground (an exit or a door ahead)", to_lead);
        return pad;
    }
    if (aside) {
        StickToward(pad, player, mx, mz, 1.0f);
        Doing(player, "steps aside (held by a wall)", to_lead);
        return pad;
    }
    if (g_bot.stuck_from < 0 || to_lead < g_bot.stuck_d - 2.0f) {
        g_bot.stuck_from = tick;
        g_bot.stuck_d = to_lead;
    } else if (tick - g_bot.stuck_from >= 90) {
        g_bot.aside = -g_bot.aside;
        g_bot.aside_until = tick + 30;
        g_bot.stuck_from = -1;
    }
    StickToward(pad, player, mx, mz, to_lead > kFollowFar ? 1.0f : 0.5f);
    Doing(player, "follows its leader", to_lead);
    return pad;
}

} // namespace

bool BotPlays() {
    static const bool on = TestEnvInt("DC_COOP_BOT", 0) != 0;

    return on;
}

std::uint16_t BotButtonsApart() {
    return BotPlays() && g_bot.started ? g_bot.pad.buttons : 0;
}

InputPadState BotPad(coop::MaybePlayer player, long long tick) {
    if (!g_bot.started || tick != g_bot.key) {
        if (!g_bot.started) {
            std::fprintf(stderr, "coop-bot: player %d is a bot (leader player %d) from link tick %lld\n", player.n(),
                         std::clamp(TestEnvPlayer("DC_COOP_BOT_LEADER", 1), 1, kMaxPlayers), tick);
        }
        g_bot.started = true;
        g_bot.key = tick;
        g_bot.tick++;
        g_bot.pad = Decide(player, g_bot.tick);
    }
    return g_bot.pad;
}

} // namespace coop
