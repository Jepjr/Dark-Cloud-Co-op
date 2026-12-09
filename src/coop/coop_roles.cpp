#include "coop/game_ns.hpp"
#include "coop/coop_roles.hpp"

#include "coop/coop_actor.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp"
#include "coop/coop_state.hpp"
#include "coop/coop_steps.hpp"
#include "coop/netplay.hpp"

#include <cstdio>

// coop-v04-roles: the one hand-over (coop_roles.hpp).
namespace coop {

namespace {

struct Mover {
    const char *name;
    RoleMover   mover;
};
constexpr int kMovers = 24;
Mover         g_movers[kMovers] = {}; // (registered at start-up, before any tick: not game state)
COOP_LOCAL(g_movers, "the roles' movers, registered at start-up (code, not game state)");
int g_mover_count = 0;
COOP_LOCAL(g_mover_count, "the roles' movers, registered at start-up (code, not game state)");

const char *g_roles_why = nullptr; // the RolesMove since the last look (nullptr: none)
COOP_LOCAL(g_roles_why, "the roles' hand-over check: the transition that said it changes the game's player, till its change or kWhyGrace");
std::int64_t g_roles_why_at = -1; // (its link tick)
COOP_LOCAL(g_roles_why_at, "the roles' hand-over check: the link tick of the RolesMove kept");
// A transition marks its hand-over where it decides; the game's player can change a little later (the game over's way off a floor: the
// jump's tick after it). The mark waits for its change this long, then lapses (a mark that changed nothing).
constexpr std::int64_t kWhyGrace = 30;
int g_roles_last = -1; // the game's player at the last look (ResidentPlayer's int, 0 off a floor; -1 none seen yet)
COOP_LOCAL(g_roles_last, "the roles' hand-over check: the game's player at the last look");
bool g_roles_skipped = false; // (the twin's one skip done)
COOP_LOCAL(g_roles_skipped, "tests: the roles' twin skipped its hand-over");

// The leave check: who was in this copy's copies at the last look, each leave's baseline marked, each leave not yet matched (its link tick).
constexpr std::int64_t kLeaveGrace = 60; // link ticks between a player out of the copies and its baseline, either order (one second)
std::uint8_t g_leave_in = 0; // (bit player - 1)
COOP_LOCAL(g_leave_in, "the roles' leave check: the players in this copy's copies at the last look");
std::uint8_t g_leave_marked = 0; // (bit player - 1)
COOP_LOCAL(g_leave_marked, "the roles' leave check: a leaver's baseline run, not yet matched with its leave");
std::int64_t g_leave_since[kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // role: by_number (a leaver's own; -1 none waiting)
COOP_LOCAL(g_leave_since, "the roles' leave check: a leave seen with no baseline yet, from this link tick");

std::int64_t g_leave_tick = -1;
COOP_LOCAL(g_leave_tick, "the roles' leave check: the link tick of the last look (a new link starts again at 0)");

void LeaveTick() {
    const std::int64_t tick = NetplayLinkTick();
    const bool         again = tick < g_leave_tick; // (a new link: its copies are its own, no leave from the old one's)

    g_leave_tick = tick;
    if (!NetplayLinkUp() || again) { // (this copy apart: it left too, or the link is down; nothing it stays in)
        g_leave_in = 0;
        g_leave_marked = 0;
        for (std::int64_t &since : g_leave_since) {
            since = -1;
        }
        return;
    }
    std::uint8_t in = 0;
    bool         self_in = false, other_in = false;

    for (const PlayerNum each : Players()) {
        if (NetplayPlayerInCopies(each)) {
            in |= (std::uint8_t) (1u << each.slot());
            (each == LinkPlayer() ? self_in : other_in) = true;
        }
    }
    // A stayer only: this copy plays on in its copies with another player. (The leaver's own copy, a host left to relay alone, or the copies
    // set empty while a pair's catch-up steps from a state set: no one stays, nothing to keep a baseline for.)
    const bool stays = self_in && other_in;
    for (const PlayerNum each : Players()) {
        const std::uint8_t bit = (std::uint8_t) (1u << each.slot());
        std::int64_t      &since = g_leave_since[each.slot()];

        if (stays && (g_leave_in & bit) != 0 && (in & bit) == 0 && each != LinkPlayer()) {
            since = tick; // (out of the copies now: its baseline marked already, or within the grace)
        }
        if (since >= 0 && (g_leave_marked & bit) != 0) {
            since = -1;
            g_leave_marked &= (std::uint8_t) ~bit;
        } else if (since >= 0 && tick - since > kLeaveGrace) {
            std::fprintf(stderr, "coop: ROLES FAIL: %s left this copy's copies at link tick %lld without its leave step (no RolesLeft: "
                         "slotsync::StarLeft, no RolesGone: PlayerForget) [link tick %lld]\n", NetplayShownName(each).c_str(), (long long) since, (long long) tick);
            std::fflush(stderr);
            since = -1;
        }
    }
    // (a baseline marked for a player still in, or long matched: kept one grace, then let go)
    g_leave_in = in;
}

} // namespace

void RolesLeft(int leaver) {
    if (leaver < 1 || leaver > kMaxPlayers || Mutated("roles_leave_skipped")) {
        return;
    }
    g_leave_marked |= (std::uint8_t) (1u << (leaver - 1));
}

void RolesGone(PlayerNum player) {
    if (!Mutated("roles_leave_skipped")) {
        g_leave_marked |= (std::uint8_t) (1u << player.slot());
    }
}

RoleMoverAdd::RoleMoverAdd(const char *name, RoleMover mover) {
    if (g_mover_count < kMovers) {
        g_movers[g_mover_count++] = Mover{name, mover};
    } else {
        std::fprintf(stderr, "coop: roles: no room for the mover %s (raise kMovers)\n", name);
    }
}

void RolesMove(const char *why) {
    if (Mutated("roles_handover_skipped")) {
        if (!g_roles_skipped) {
            g_roles_skipped = true;
            std::fprintf(stderr, "coop: roles: test: no hand-over is marked (DC_COOP_MUTATE=roles_handover_skipped), the first %s\n", why);
        }
        return;
    }
    g_roles_why = why;
    g_roles_why_at = NetplayLinkTick();
}

void RolesTick() {
    LeaveTick();
    if (ActorSwapped() >= 0) {
        return; // (a transient swap: its own player, back the same call)
    }
    const int now = ResidentPlayer();
    const int was = g_roles_last;
    const char        *why = g_roles_why;
    const std::int64_t tick = NetplayLinkTick();

    g_roles_last = now;
    // coop-v04 (12-08, test_groups' 4 ROLES FAIL rows): a floor merge marks its hand-over on the old link (her floor merge, link tick 402)
    // and the game's player changes on the new link's first tick (tick 0): the mark goes on into the new link, its grace from there; it was
    // dropped as a new link's, and the change said no hand-over. A mark that changes nothing still lapses after kWhyGrace.
    if (why != nullptr && tick < g_roles_why_at) {
        g_roles_why_at = tick;
    }
    if (why != nullptr && tick - g_roles_why_at > kWhyGrace) {
        why = g_roles_why = nullptr; // (lapsed)
    }
    // (off a floor, or the first look: the game's player of no floor's roles; a floor's load is no hand-over)
    if (was <= 0 || now <= 0 || now == was) {
        return;
    }
    g_roles_why = nullptr; // (taken by this change)
    StepsSeen(StepKind::HandOver, "the game's player changed", kStepKindsAll); // coop-v04-steps (the check's (b): a hand-over's, or any kind's roles step)
    if (why == nullptr) {
        std::fprintf(stderr, "coop: ROLES FAIL: the game's player went from player %d to player %d without a hand-over (no RolesMove) [link tick %lld]\n", was, now,
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
        return;
    }
    const RoleChange change{was, now, why};

    std::fprintf(stderr, "coop: roles: the game's player goes from player %d to player %d (%s) [link tick %lld]\n", was, now, why, (long long) NetplayLinkTick());
    for (int i = 0; i < g_mover_count; i++) {
        g_movers[i].mover(change);
    }
}

} // namespace coop
