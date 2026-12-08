// netplay_testhooks.cpp: test hooks: the Test* bots and switches (the menu-press bot, shots, probes, dumps).
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

#include <climits>

namespace netplay_internal {

void TestSceneAtJoin(bool join_began) {
    static const int script = TestEnvInt("DC_COOP_TEST_SCENE_AT_JOIN", -1);
    int             &state = g_test_scene_state;
    COOP_LOCAL_FN(test) static long long ran = 0;

    if (script < 0 || state == 3) {
        return;
    }
    if (state == 0 && join_began && mode == GAME_MODE_DUNGEON && CoopPlainPlay() && BtEventMode == 0) {
        DebugStatus[11] = script;
        DebugStatus[12] = 0;
        gameTask = GAME_TASK_DEBUG_RUN_EVENT;
        state = 1;
        std::fprintf(stderr, "netplay: test: floor system script %d starts as the join begins (tick %lld)\n", script, (long long) g_link.tick);
    } else if (state == 1 && BtEventMode != 0) {
        state = 2;
    } else if (state == 2) {
        ran++;
        if (BtEventMode == 0 && CoopPlainPlay()) {
            state = 3;
            std::fprintf(stderr, "netplay: test: floor system script %d ended after %lld ticks (tick %lld)\n", script, ran, (long long) g_link.tick);
        }
    }
}

// Test hook (DC_NETPLAY_TEST_JOIN_TABLE=1, the host alone on a dungeon floor; j-joinload-table, design for 3): the join decision
// for three player ids at once, as the host's table has them (by id, never "player 2"): one dropped on this floor's build, one
// dropped on this floor's earlier build (the floor built again since), one never dropped; then the first again after its rejoin
// (its entry spent). Each line "joinload: table: id N (...) -> beside|load"; then the copy stops (its stop file's way).
void JoinLoadTestTable() {
    static const bool on = TestEnvOn("DC_NETPLAY_TEST_JOIN_TABLE");
    COOP_LOCAL_FN(test) static bool       done = false;

    if (!on || done || !g_link.player.host() || mode != GAME_MODE_DUNGEON || UserStatus == nullptr || CoopWorldsHereFloor() < 0 || !CoopPlainPlay()) {
        return;
    }
    done = true;
    const std::uint64_t ids[3] = {0x1111, 0x2222, 0x3333};

    JoinLoadNoteDropOf(ids[0]);
    JoinLoadNoteDropOf(ids[1]);
    if (const auto drop = g_join_drops.find(ids[1]); drop != g_join_drops.end()) {
        drop->second.builds--; // (as dropped before the floor was built again)
    }
    const char *const what[3] = {"dropped on this floor's build", "dropped on this floor's earlier build", "never dropped"};

    for (int i = 0; i < 3; i++) {
        std::fprintf(stderr, "joinload: table: id %d (%s) -> %s\n", i + 1, what[i], JoinLoadException(ids[i]) ? "beside" : "load");
    }
    g_join_drops.erase(ids[0]); // (its rejoin spends it, JoinLoadHostAnswers)
    std::fprintf(stderr, "joinload: table: id 1 again after its rejoin -> %s\n", JoinLoadException(ids[0]) ? "beside" : "load");
    std::fprintf(stderr, "joinload: table: done (dungeon %d floor %d build %d)\n", (int) selectMapNo, (int) UserStatus->cur_floor + 1, g_floor_builds);
}

int TakeHeldTestTick() { // coop-soakapart (TestMenuPresses)
    static const int at = TestEnvInt("DC_NETPLAY_TEST_HOST_MENU_CLOSE_RECORDED", 0);
    // coop-joinsums test hook (DC_NETPLAY_TEST_TAKE_AT_MERGE=N, every copy): once the host's link is up again (a merge back into its group;
    // the first link's joins go as ever), a join's state set is taken no sooner than J+1 of the host's own catch-up (not come yet: held).
    static const int at_merge = TestEnvInt("DC_NETPLAY_TEST_TAKE_AT_MERGE", 0);

    if (at_merge > 0 && g_links_up >= 2 && g_link.player.host()) {
        return g_link.joined_at >= 0 ? (int) g_link.joined_at + 1 : INT_MAX;
    }
    return at;
}

// coop-joinsums test hook (DC_NETPLAY_TEST_TAKE_AT_MERGE=N, every copy): the copy serving a merge back into the group (not the host) sends
// its checkpoint no sooner than its link tick N, so the host stands linked with no catch-up of its own yet while a third player's join
// comes in (with TakeHeldTestTick: that join's take at the host's J+1). What came by chance once in a sweep (test_groups' door inside
// player 3's catch-up: a join in before the merge's checkpoint), every run.
bool CatchServeHeldTest(std::int64_t tick) {
    static const int at_merge = TestEnvInt("DC_NETPLAY_TEST_TAKE_AT_MERGE", 0);

    return at_merge > 0 && g_links_up >= 2 && !g_link.player.host() && tick < at_merge;
}

// coop-catchuploss test hook (DC_NETPLAY_TEST_PADS_HOLD_MS=N, the sender): once its first blob of pads after the state set is held,
// the next one waits N ms (the pads since go together then), as a blob late by a lost piece's overdue time on a lossy link: the
// joiner's replay runs out of pads and the next blob lands a whole wait of ticks at once, every run.
bool PadsHoldTest() {
    static const int ms = TestEnvInt("DC_NETPLAY_TEST_PADS_HOLD_MS", 0);
    COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point from{};
    COOP_LOCAL_FN(test) static bool done = false;

    if (ms <= 0 || done || !g_snap.on || !g_snap.pads_begun || g_catch.join_tick >= 0 || !CatchOutHeld()) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();

    if (from == std::chrono::steady_clock::time_point{}) {
        from = now;
        std::fprintf(stderr, "catchup: test: the pads after the first held %d ms [t %lld]\n", ms, LogMs());
    }
    done = now - from >= std::chrono::milliseconds(ms);
    return !done;
}

int LateJoinTestTick() {
    static const int at = TestEnvInt("DC_NETPLAY_TEST_LATE_JOIN", 0);

    return g_links_up <= 1 ? at : 0;
}

// coop-sixdesync test hook (DC_NETPLAY_TEST_LONE_REST=N, every copy): load's order, every run: a lone join's joiner is heard playing no sooner
// than N ticks after its J (LoneJoinServe), and a star join's state set is taken only once no player of the set is at rest (here), so the
// command saying it plays falls between a star join's recording's start and its state set.
int LoneRestTestTicks() {
    static const int ticks = TestEnvInt("DC_NETPLAY_TEST_LONE_REST", 0);

    return ticks;
}
bool LoneRestTestHolds() {
    if (LoneRestTestTicks() <= 0 || !g_star_blob) {
        return false;
    }
    for (const coop::PlayerNum p : coop::Players()) {
        if ((CopiesAt(g_link.tick) & CopyBit(p)) != 0 && g_link.live_from[p.slot()] > g_link.tick) {
            return true;
        }
    }
    return false;
}

// coop-replayload test hook (DC_NETPLAY_TEST_JOIN_BY_HOST=1, both copies): the first link goes by the host's state, as
// -HostFirst's late join does, but with no tick of its own: her first Hellos say she has not stayed, so the host sends its
// state at its link (the opening a l-local-play row's checks expect, beside Toan) every run.
bool JoinByHostTest() {
    static const bool on = TestEnvOn("DC_NETPLAY_TEST_JOIN_BY_HOST");

    return on;
}

// Test hook (DC_NETPLAY_TEST_START_BY_STATE=1, the host and its windows: they inherit it): no window stands still, the host links none before
// its tick 0: every pane joins by the host's state set (the way a window too slow or not alike goes), its card held over that.
bool StartByStateTest() {
    static const bool on = TestEnvOn("DC_NETPLAY_TEST_START_BY_STATE");

    return on;
}
} // namespace netplay_internal

void NetplayTestInputMark(const char *event) {
    for (InputHold &hold : g_input_holds) {
        if (!hold.marked && hold.event == event) {
            hold.marked = true;
            std::fprintf(stderr, "netplay: test: input hold: %s marked\n", event);
            return;
        }
    }
}

static std::int64_t TestInputFrameBelowAnchors(std::int64_t frame) {
    static const bool    on = TestEnvOn("DC_NETPLAY_TEST_INPUT_FROM_LINK");
    COOP_LOCAL_FN(test) static std::int64_t linked_at = -1;
    COOP_LOCAL_FN(test) static std::size_t   next = 0;      // the hold the script meets next
    COOP_LOCAL_FN(test) static std::int64_t  offset = 0;    // boot frames spent held so far
    COOP_LOCAL_FN(test) static std::int64_t  held_from = -1; // the boot frame the current hold began

    if (g_serve_input_base >= 0) {
        return frame - g_serve_input_base;
    }
    if (!g_input_holds_read) {
        g_input_holds_read = true;
        for (const char *at = TestEnv("DC_TEST_INPUT_HOLD"); at != nullptr && *at != '\0';) {
            const char *colon = std::strchr(at, ':');
            const char *comma = std::strchr(at, ',');

            if (colon == nullptr || (comma != nullptr && comma < colon)) {
                break;
            }
            g_input_holds.push_back({std::atoll(at), comma != nullptr ? std::string(colon + 1, comma) : std::string(colon + 1)});
            at = comma != nullptr ? comma + 1 : nullptr;
        }
    }
    while (next < g_input_holds.size() && frame - offset >= g_input_holds[next].at) {
        InputHold &hold = g_input_holds[next];

        if (!hold.marked) {
            if (held_from < 0) {
                held_from = frame;
            }
            return hold.at;
        }
        // (marked: on from F, the frames held left out)
        offset = frame - hold.at;
        held_from = -1;
        next++;
        std::fprintf(stderr, "netplay: test: input hold: on from script frame %lld at boot frame %lld\n", (long long) hold.at, (long long) frame);
    }
    if (next > 0) {
        return frame - offset; // (after a hold: as the hold left it; before the first, as before)
    }    if (!on || NetplayMutated("no_input_link")) {
        return frame;
    }
    if (linked_at < 0) {
        if (!g_link.up) {
            return 0;
        }
        linked_at = frame;
        std::fprintf(stderr, "netplay: test: the input script counts from the link (boot frame %lld)\n", (long long) frame);
    }
    return frame - linked_at;
}

// coop-anchors: the script's own @tick and @event anchors hold it on top of the clocks above (input_anchors.hpp).
std::int64_t NetplayTestInputFrame(std::int64_t frame) {
    COOP_LOCAL_FN(test) static int released = 0;
    // coop-loadharness (tests): DC_QA_TICK_EVERY=N names this copy's own game frame each N frames, linked or apart, so the
    // test harness counts only frames the game really played (never a clock of its own; a slow PC is slow, not red).
    static const int qa_every = TestEnvInt("DC_QA_TICK_EVERY", 0);
    COOP_LOCAL_FN(test) static std::int64_t qa_said = -1;

    if (qa_every > 0 && frame % qa_every == 0 && frame != qa_said) {
        qa_said = frame;
        std::fprintf(stderr, "qa: game frame %lld\n", (long long) frame);
    }

    g_script_frame = CoopInputAnchorsFrame(TestInputFrameBelowAnchors(frame));
    if (CoopInputAnchorsReleases() != released) {
        released = CoopInputAnchorsReleases();
        g_link.script_delay = g_link.delay; // (the lines after it from the delay of now: ScriptInputFor)
    }
    return g_script_frame;
}
namespace netplay_internal {

// Test hook (DC_NETPLAY_TEST_PARTNER_TICKS=<from>-<to>; coop-replayseats): the host's recorded ticks and the joiner's replayed ones say
// player 2's body, and its pad lane at each tick of the range, so the first tick they part on can be named.
void TestPartnerTick(std::int64_t tick, const char *where) {
    COOP_LOCAL_FN(test) static long long from = -1, to = -1;
    COOP_LOCAL_FN(test) static bool      read = false;

    if (!read) {
        read = true;
        if (const char *range = TestEnv("DC_NETPLAY_TEST_PARTNER_TICKS"); range != nullptr) {
            std::sscanf(range, "%lld-%lld", &from, &to);
        }
    }
    if (from < 0 || tick < from || tick > to) {
        return;
    }
    const auto rec = [](std::int64_t at) {
        const std::size_t i = (std::size_t) at * 2 + 1;

        return g_solo.replay && at >= 0 && i < g_solo.pads.size() ? g_solo.pads[i] : Neutral();
    };

    std::fprintf(stderr, "netplay: test: partner at tick %lld (%s, player %d, link tick %lld): out %g (%.4f %.4f %.4f) Toan (%.4f %.4f) pad2 %04x stick %d %d steer %d town modes %08x menus %08x; recorded pad2 here %d %d, next %d %d; pad1 %04x stick %d %d steer %d\n",
                 (long long) tick, where, g_link.player.n(), (long long) g_link.tick, g_parts.partner_out[0], g_parts.partner_out[1], g_parts.partner_out[2],
                 g_parts.partner_out[3], g_parts.town[0], g_parts.town[2], (unsigned) g_link.synced[1].buttons, (int) g_link.synced[1].left_x, (int) g_link.synced[1].left_y,
                 (int) g_link.synced[1].steer, g_parts.town_modes, g_parts.in_menu, rec(tick).left_x, rec(tick).left_y, rec(tick + 1).left_x, rec(tick + 1).left_y,
                 (unsigned) g_link.synced[0].buttons, (int) g_link.synced[0].left_x, (int) g_link.synced[0].left_y, (int) g_link.synced[0].steer);
}

// coop-gatedesync test hook (DC_NETPLAY_TEST_STALL_ON_PRESS=<copy>:<player>:<ms>): once, copy <copy>, every pad of a tick here, stalls ms
// before it plays the first tick whose agreed pad for that player presses Cross, and reads what came meanwhile (true): every other copy plays
// that tick first and their words of it (the host's on the copies) are here before this copy plays it, as the slowest copy of a group under load.
bool TestStallOnPress(std::int64_t tick) {
    static const char *press = TestEnv("DC_NETPLAY_TEST_STALL_ON_PRESS");
    COOP_LOCAL_FN(test) static bool        done = false;
    int                copy = 0, who = 0, ms = 0;

    if (press == nullptr || done || std::sscanf(press, "%d:%d:%d", &copy, &who, &ms) != 3 || TestSeatOf(copy) != g_link.player.n() || (who = TestSeatOf(who)) < 1 || who > coop::kMaxPlayers ||
        who == g_link.player.n() || tick < 1 || (CopiesAt(tick) & CopyBit(coop::PlayerFromWire(who))) == 0) {
        return false;
    }
    const Slot &now = PadSlot(coop::PlayerFromWire(who).get(), tick); // (1-6, checked above)
    const Slot &before = PadSlot(coop::PlayerFromWire(who).get(), tick - 1);

    if (now.frame != tick || (now.pad.buttons & kInputCross) == 0 || (before.frame == tick - 1 && (before.pad.buttons & kInputCross) != 0)) {
        return false;
    }
    done = true;
    std::fprintf(stderr, "netplay: test: player %d presses Cross at tick %lld: this copy (player %d) stalls %d ms before it plays it\n", who, (long long) tick,
                 g_link.player.n(), ms);
    std::fflush(stderr);
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    return true;
}
} // namespace netplay_internal
namespace {

// coop-twinfix test hook (DC_COOP_TEST_DOOR_ON_EASE=T:G, both copies; w-town-apart -Case houseout -SplitCam): from link tick T,
// player 1's Cross for 4 ticks on the first tick her town camera's eye stands G or more off its target (CoopTownCamEaseGap),
// once. His door then opens while her eye still eases in, the state the split's camera handover is for, on a state of the
// game, not a tick a test tuned (its -CrossDelay 150 had let her eye settle: eye 34.0 = target 34.0, and the handover's twin
// split_cam_targets passed, nightly 2026-11-01).
void TestDoorOnEase() {
    static const char *spec = TestEnv("DC_COOP_TEST_DOOR_ON_EASE");
    COOP_LOCAL_FN(test) static std::int64_t pressed_at = -1;

    if (spec == nullptr || !g_link.up) {
        return;
    }

    long  from = 0;
    float gap_min = 0.0f;

    if (std::sscanf(spec, "%ld:%f", &from, &gap_min) != 2 || g_link.tick < from) {
        return;
    }
    if (pressed_at < 0) {
        const float gap = CoopTownCamEaseGap();

        if (gap < gap_min) {
            return;
        }
        pressed_at = g_link.tick;
        std::fprintf(stderr, "netplay: test: player 1 presses cross at tick %lld, her camera's eye %.1f off its target\n", (long long) g_link.tick, gap);
    }
    if (g_link.tick < pressed_at + 4) {
        g_link.synced[0].buttons |= kInputCross;
    }
}
} // namespace
namespace netplay_internal {

void TestMenuPresses() {
    TestDoorOnEase();
    // coop-pt1106-lockup test hook (DC_NETPLAY_TEST_HOST_MENU_CLOSE=1 on both copies): in the lockstep, player 1's local menu takes a
    // Circle on his agreed pad each 16 ticks till it closes (a page's own Circle first, then the ring's).
    // =N: from N ticks after the lockstep (a hit's row keeps the menu up till it came).
    static const int host_menu_close = TestEnvInt("DC_NETPLAY_TEST_HOST_MENU_CLOSE", -1);
    // coop-ports2: =N: only from N ticks after the menu's write was applied (the same link tick on both copies), not by the clock from the lockstep.
    static const int host_menu_after_write = TestEnvInt("DC_NETPLAY_TEST_HOST_MENU_CLOSE_AFTER_WRITE", -1);

    // DC_NETPLAY_TEST_MENU_PLAYER=P: player P's menu and pad, not player 1's (x-floor-hermenu).
    static const int host_menu_player = TestEnvPlayer("DC_NETPLAY_TEST_MENU_PLAYER", 1);

    // (coop-pt1109d: with DC_NETPLAY_TEST_HOST_MENU_AGAIN the next menu stays up: these Circles are for the first)
    static const bool host_menu_once = TestEnvOn("DC_NETPLAY_TEST_HOST_MENU_AGAIN");
    COOP_LOCAL_FN(test) static int        host_menu_stage = 0;

    if (host_menu_once && g_link.up && !g_catch.active && g_test_lockstep_from >= 0) {
        const bool in = coop::PlayerInMenu(host_menu_player, coop::kActorMenuLocal);

        host_menu_stage = host_menu_stage == 0 && in ? 1 : host_menu_stage == 1 && !in ? 2 : host_menu_stage;
    }

    if (host_menu_close >= 0 && host_menu_stage < 2 && g_link.up && !g_catch.active && g_test_lockstep_from >= 0 && g_link.tick >= g_test_lockstep_from + host_menu_close &&
        (host_menu_after_write < 0 || (coop::FullMenuTestWriteTick() >= 0 && g_link.tick >= coop::FullMenuTestWriteTick() + host_menu_after_write)) &&
        (coop::PlayerInMenu(host_menu_player, coop::kActorMenuLocal) || (mode == GAME_MODE_EDIT && EdInteriorFlag == 0 && ::GameMode == ED_MODE_GEORAMA_MENU)) && g_link.tick % 16 < 4) { // (coop-p1parts: or his parts menu)
        g_link.synced[host_menu_player - 1].buttons |= kInputCircle;
    }
    static const char *spec = TestEnv("DC_COOP_MENUPRESS");
    COOP_LOCAL_FN(test) static std::int64_t start = -1;
    COOP_LOCAL_FN(test) static int          generation = TestJobGeneration();
    COOP_LOCAL_FN(test) static bool         job_reset = false; // coop-serve: the exit's latch, cleared per job (below)

    // coop-serve: a persistent client's next job brings its own presses: read again, their clock from the job's first tick
    if (generation != TestJobGeneration()) {
        generation = TestJobGeneration();
        spec = TestEnv("DC_COOP_MENUPRESS");
        start = g_link.up ? g_link.tick : -1;
        job_reset = true;
    }

    // coop-usebands (x-floor-join -GateLock -HerMenus N): N times before the hook's lock (DC_COOP_BONEDOOR), on the link's ticks
    // since the merge's lockstep, her Triangle opens her game menu and her Circle 120 ticks later shuts it, as Jep's partner
    // did six times between the merge and his picker.
    static const int her_menus = TestEnvInt("DC_COOP_BONEDOOR_HERMENUS", 0);
    static const bool lock_test = TestEnvOn("DC_COOP_BONEDOOR_LOCK");

    // (and his picker at the lock is left open for the frames: his input script's Crosses, on its own frame clock, are kept from
    // it from the lock's tick to 60 after)
    if (lock_test && g_test_lockstep_from >= 0 && !CoopWorldsPairApart() && g_link.tick >= g_test_lockstep_from) {
        static const int   lock_tick = TestEnvInt("DC_COOP_BONEDOOR", -1);
        const std::int64_t clock = g_link.tick - g_test_lockstep_from;

        if (clock >= lock_tick && clock <= lock_tick + 60) {
            g_link.synced[0].buttons &= ~kInputCross;
        }
    }

    if (her_menus > 0 && g_test_lockstep_from >= 0 && !CoopWorldsPairApart() && g_link.tick >= g_test_lockstep_from) {
        static const int   lock_at = TestEnvInt("DC_COOP_BONEDOOR", -1);
        const std::int64_t clock = g_link.tick - g_test_lockstep_from;

        for (int i = 0; i < her_menus; i++) {
            const std::int64_t open = lock_at - 400 - 250 * (her_menus - i);

            if (clock >= open && clock < open + 4) {
                g_link.synced[1].buttons |= kInputTriangle;
            } else if (clock >= open + 120 && clock < open + 124) {
                g_link.synced[1].buttons |= kInputCircle;
            }
            if (clock == open || clock == open + 120) {
                std::fprintf(stderr, "netplay: test: her menu %s (%d of %d) at clock %lld\n", clock == open ? "opens" : "shuts", i + 1, her_menus,
                             (long long) clock);
            }
        }
    }

    g_test_press_since = -1;
    g_test_press_start = -1;
    COOP_LOCAL_FN(test) static int          epoch = -1;
    // coop-stophang (found by coop-suiteaudit on t-triangle-menu-town with -Mutate menubit_here, 2026-11-01): the clock counts
    // again from the epoch after a desync's resync, so a twin whose presses desync the pair pressed them all again after the
    // resync, desynced again, and looped (77 RESETs) until its 285 s timeout. A resync puts the host's state on both copies,
    // which already holds what a press before it did: a press is spent once its first tick came, and after a resync it does
    // not come again. A merge with no resync between (a catch-up's new epoch) presses as before. Bit = the press's place in
    // the spec (the first 64); a persistent client's next job starts with none spent. DC_NETPLAY_MUTATE=press_replay (twin):
    // pressed again, as before.
    COOP_LOCAL_FN(test) static std::uint64_t spent = 0;
    COOP_LOCAL_FN(test) static int           spent_resyncs[64] = {};

    if (job_reset) {
        spent = 0;
        // coop-fx51a: a job's presses count from its own free play (a warm pair's next job kept the last one's start).
        // DC_NETPLAY_MUTATE=press_start_kept (warm-repeat-selftest's twin): kept, as before.
        if (!NetplayMutated("press_start_kept")) {
            start = -1;
        }
    }

    if (spec == nullptr) {
        return;
    }

    float partner[4];

    if (epoch != g_test_epoch) {
        epoch = g_test_epoch;
        start = -1;
    }
    // Before the copies are alike (a resync not yet taken, a catch-up still replaying) nothing counts; nor before a state
    // file the copy is to load has been put back (coop-fixtures: in Norune free play came before the load at tick 60, so
    // a press at clock 10 opened her menu before it and the loaded game was not the saved one: town-both, 2026-11-01).
    if (g_test_epoch == 0 || g_test_epoch_resyncs != g_link.resyncs || g_catch.active || StateFileLoadPending()) {
        start = -1;
        // coop-pairdesync (DCO-484's OUT OF SYNC, 1 in 6 on main: player 2's star join while player 3 lay down by the row's DC_COOP_TEST_DOWN): with
        // DC_COOP_MENUPRESS_FROM_LOCKSTEP=link the clock is the link's own tick numbers, every copy's alike, and a star joiner's replay steps
        // the host's ticks by those numbers; but here it stood at -1 through the replay, so every test hook keyed on it that changes the game
        // (a body knocked down, water to 0, a monster put by a body) fired on the host's copies and never in the joiner's replay: the join's
        // state set covered what came before its own tick, and a hook's tick between it and J was the joiner's alone to miss (player 3 down
        // at 780 on the group's copies, up on the joiner's: stage 2 parted from 781). The replay counts the clock by its replayed tick now;
        // its presses stay unpressed (they are in the recorded pads). DC_NETPLAY_MUTATE=press_clock_stops_in_replay (twin): -1, as before.
        if (static const bool from_link = TestEnvIs("DC_COOP_MENUPRESS_FROM_LOCKSTEP", "link");
            from_link && g_catch.active && NetplayReplaying() && !NetplayMutated("press_clock_stops_in_replay")) {
            g_test_press_since = g_link.tick;
        }
        return;
    }
    // coop-presshook: a star joiner (it joined the group's running lockstep by catch-up, its own EnterLockstep at its J) counts on the
    // host's clock, the start the host sent with the join's last blob: the presses are player 1's and 2's agreed input, applied on every
    // copy, so every copy must count them alike. Before, it counted from its own J (FROM_LOCKSTEP: g_test_lockstep_from) and replayed the
    // host's whole schedule on its copy alone, player 1's presses ~1440 ticks late there: OUT OF SYNC some 300 ticks after its join (wave 5's
    // test_sixperf_town_one_pc). Presses due before its J are past on that clock and never pressed there. DC_NETPLAY_MUTATE=presshook_own_anchor
    // (twin): its own start, as before.
    const bool counted_before = start >= 0; // (coop-jointick: a clock started this tick spends the presses already past on it, below)

    if (start < 0 && g_test_press_adopt >= 0) {
        start = g_test_press_adopt;
        g_test_press_adopt = -1;
        std::fprintf(stderr, "netplay: test: menu presses count from tick %lld (the host's clock, this copy a star joiner)\n", (long long) start);
    }
    // coop-fixtures: DC_COOP_MENUPRESS_FROM_DOOR=N: the clock stands at N on the tick the cave door test armed
    // (DC_COOP_DOORPROMPT: a player put on the door and landed there, the key given), the step the presses depend on, not
    // free play: a row's press times stay as they were (its first press just past N), each now that far past the door.
    static const int from_door = TestEnvInt("DC_COOP_MENUPRESS_FROM_DOOR", -1);

    if (start < 0 && from_door >= 0) {
        if (CoopTownDoorPromptArmed() < 0) {
            return;
        }
        start = CoopTownDoorPromptArmed(); // (N is added to since below: a start before tick 0 would read as none)
        std::fprintf(stderr, "netplay: test: menu presses count from tick %lld, at %d there (the cave door test armed)\n", (long long) start, from_door);
    }
    // coop-cand1111fix: DC_COOP_MENUPRESS_FROM_DOOR_READY=P: the clock from the link tick player P stood at Norune's opened cave door
    // with its event ready (CaveDoorSquares' own test for P's Square), the state x-cave-square's Square depends on, not a count of
    // ticks after the load. Both copies read it alike (the walker is Toan on every copy, her partner's pose is the shared one).
    static const int from_door_ready = TestEnvPlayer("DC_COOP_MENUPRESS_FROM_DOOR_READY", 0);

    if (start < 0 && from_door_ready > 0) {
        if (CoopTownCaveDoorReadyTick(from_door_ready) < 0) {
            return;
        }
        start = CoopTownCaveDoorReadyTick(from_door_ready);
        std::fprintf(stderr, "netplay: test: menu presses count from tick %lld (player %d at the opened cave door, its event ready)\n", (long long) start, from_door_ready);
    }
    // coop-pt1106-lockup: DC_COOP_MENUPRESS_FROM_LOCKSTEP=1: the clock from the lockstep, a menu still up (free play is its close).
    static const bool from_lockstep = TestEnvOn("DC_COOP_MENUPRESS_FROM_LOCKSTEP");

    // (coop-six6: =link: the link's own tick numbers, from 0: every copy of one link alike, a copy that joined it later by a star join too,
    // whose lockstep starts at its join)
    if (static const bool from_link = TestEnvIs("DC_COOP_MENUPRESS_FROM_LOCKSTEP", "link"); start < 0 && from_link && g_link.up) {
        start = 0;
        std::fprintf(stderr, "netplay: test: menu presses count from the link's tick 0\n");
    }
    // (coop-six4, the 3+3 family: =six: from the tick all six copies first played in one lockstep, every copy alike: the joins' time varies)
    if (static const bool from_six = TestEnvIs("DC_COOP_MENUPRESS_FROM_LOCKSTEP", "six"); start < 0 && from_six && g_test_six_from >= 0) {
        start = g_test_six_from;
        std::fprintf(stderr, "netplay: test: menu presses count from tick %lld (all six in one lockstep)\n", (long long) start);
    }
    if (static const bool from_six = TestEnvIs("DC_COOP_MENUPRESS_FROM_LOCKSTEP", "six"); start < 0 && from_six) {
        return;
    }
    // coop-jointick: the group's lockstep start (a star joiner's is the host's, TestPressLockstepFrom), not this copy's own J: a resync
    // starts the clock again on every copy, and a joiner that took its J there counted (J - the host's start) ticks behind the others
    // (test_seed6 906: joins at 68/70/77/78 on a host clock from 46, a resync at 301, then every Cross 22-32 ticks late on players 3-6's
    // copies, their town bodies and parked slots apart; 11-26's soak6-703 on main alike). A host with no catch-up lockstep (-1) counts
    // from its plain play's first tick, and the joiner by the same rule.
    if (const std::int64_t lockstep = TestPressLockstepFrom(); start < 0 && from_lockstep && lockstep >= 0) {
        start = lockstep;
        std::fprintf(stderr, "netplay: test: menu presses count from tick %lld (the lockstep%s)\n", (long long) start,
                     g_test_press_lockstep != kPressLockstepOwn ? ", the host's" : "");
    }
    if (coop::BodyScope two(coop::PlayerSlot(TestJoinerPlayer())); // (R3 lane D, Jep 11-28: the presses count once the joiner's body stands; coop-seatswap: its seat)
        start < 0 && ((CoopPlainPlay() && CoopPartnerTarget(partner, nullptr, nullptr, nullptr)) || coop::MenuTownWalk())) {
        start = g_link.tick;
        std::fprintf(stderr, "netplay: test: menu presses count from tick %lld\n", (long long) start);
        coop::InventoryTestSeed(); // coop-itemsend: DC_COOP_BAGSEED
        coop::InventoryTestQuick(); // coop-p2controls: DC_COOP_TEST_QUICK
    }
    if (start < 0) {
        return;
    }
    g_test_press_start = start;

    // The test's own script taps player 1's Cross for the floor select (after the join's resync too); from
    // free play on it is not his. coop-loadpull: DC_COOP_MENUPRESS_APART_CROSS=1 leaves his own Cross apart alone (his
    // copy steps its pads as linked player 1 then: w-town-apart -Case saveloadin's menu presses apart, DC_WORLDS_TEST_APART_PRESS).
    static const bool apart_cross = TestEnvOn("DC_COOP_MENUPRESS_APART_CROSS");

    // (coop-askyes: nor while player 1 is asked to go along: his own copy's test answer is a press on his pad, as a player's, and was taken off
    // here on every copy, so his yes never counted in any row with presses; the question is lockstep state, alike on every copy)
    if (!(apart_cross && CoopWorldsApart()) && !CoopWorldsAlongAsking(1)) {
        g_link.synced[0].buttons &= ~kInputCross;
    }

    std::int64_t since = g_link.tick - start + (from_door > 0 ? from_door : 0);

    g_test_press_since = since;

    // coop-menuflake: DC_COOP_MENUPRESS_EXIT=N: N ticks of the same clock on, this copy quits as a closed window does (exit 0, its
    // logs flushed). The test's window after the presses is then the same ticks whatever the join cost, where a frame budget ran
    // out inside a slow join's catch-up on a loaded PC.
    static std::int64_t quit_after = TestEnvInt("DC_COOP_MENUPRESS_EXIT", -1);
    COOP_LOCAL_FN(test) static bool         quit_sent = false;

    if (job_reset) {
        job_reset = false;
        quit_after = TestEnvInt("DC_COOP_MENUPRESS_EXIT", -1);
        quit_sent = false;
    }
    // (a persistent client's job: the exit's tick ends the job's presses, logged, and the copy runs on for the next job)
    if (quit_after >= 0 && since >= quit_after && !quit_sent && TestEnv("DC_QA_SERVE") != nullptr) {
        quit_sent = true;
        std::fprintf(stderr, "netplay: test: menu presses clock at %lld ticks: the job's presses are over\n", (long long) since);
        std::fflush(stdout);
    }
    if (quit_after >= 0 && since >= quit_after && !quit_sent) {
        SDL_Event quit{};

        quit_sent = true;
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
        std::fprintf(stderr, "netplay: test: menu presses clock at %lld ticks: this copy quits\n", (long long) since);
        std::fflush(stdout);
    }
    // coop-menulocal: DC_COOP_MENUPRESS_EXIT_CLOSED=1: the quit on the presses' last event instead of a tick: once the clock is
    // past the last press and its player is in no menu (that menu's close has run). The in-menu bits are alike on every copy,
    // so both copies quit on one link tick, where a test's poll of its stop files let a fast copy run on into a resync.
    // =compare: and then on the first checksum compare of a frame after that close (a check that the copies stayed alike
    // through the menu needs one; its twin parts them there, before the resync it sets).
    static const char *quit_closed_mode = TestEnv("DC_COOP_MENUPRESS_EXIT_CLOSED");
    static const bool  quit_closed = quit_closed_mode != nullptr && *quit_closed_mode != '\0' && std::strcmp(quit_closed_mode, "0") != 0;
    static const bool  quit_compare = quit_closed && std::strcmp(quit_closed_mode, "compare") == 0;
    COOP_LOCAL_FN(test) static std::int64_t closed_tick = -1;

    if (quit_closed && !quit_sent && spec != nullptr) {
        long last_at = -1;
        int  last_player = 0;

        // (each press is P:BUTTON:T)
        for (const char *at = spec; at != nullptr && *at != '\0';) {
            const char *next = std::strchr(at, ',');
            const char *first = std::strchr(at, ':');
            const char *second = first != nullptr ? std::strchr(first + 1, ':') : nullptr;

            if (second != nullptr && (next == nullptr || second < next) && std::atol(second + 1) > last_at) {
                last_at = std::atol(second + 1);
                last_player = std::atoi(at);
            }
            at = next != nullptr ? next + 1 : nullptr;
        }
        if (last_at < 0 || since <= last_at) {
            closed_tick = -1;
        } else if (closed_tick < 0 && !coop::PlayerInMenu(last_player, coop::kActorMenuFull | coop::kActorMenuTown | coop::kActorMenuLocal)) {
            closed_tick = g_link.tick;
        }
        if (closed_tick >= 0 && (!quit_compare || g_test_compared > closed_tick)) {
            SDL_Event quit{};

            quit_sent = true;
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
            std::fprintf(stderr, "netplay: test: menu presses clock at %lld ticks: player %d's last menu closed%s, this copy quits\n",
                         (long long) since, last_player, quit_compare ? " and a compare after it ran" : "");
            std::fflush(stdout);
        }
    }

    // coop-itemsend: DC_COOP_MENUSHOTS=DIR:T,T,... writes this copy's frame to DIR/p<player>-<T>.png at those ticks of
    // the same clock, so a test sees what a press left on the screen (the game's own frame, not the desktop). The
    // capture waits for the frame's end (NetplayTestShotAfterFrame): a frame can only be read outside one.
    static const char *shots = TestEnv("DC_COOP_MENUSHOTS");
    COOP_LOCAL_FN(test) static int         shots_generation = TestJobGeneration();

    if (shots_generation != TestJobGeneration()) { // coop-serve: a job's own frames
        shots_generation = TestJobGeneration();
        shots = TestEnv("DC_COOP_MENUSHOTS");
    }

    if (shots != nullptr) {
        const char *ticks = std::strrchr(shots, ':');

        for (const char *at = ticks != nullptr ? ticks + 1 : nullptr; at != nullptr && *at != '\0';) {
            if (std::atoll(at) == since) {
                char path[512];

                std::snprintf(path, sizeof path, "%.*s/p%d-%lld.png", (int) (ticks - shots), shots, coop::LinkPlayer().n(), (long long) since);
                g_test_shot = path;
            }
            at = std::strchr(at, ',');
            at = at != nullptr ? at + 1 : nullptr;
        }
    }

    int index = 0;

    for (const char *at = spec; at != nullptr && *at != '\0'; index++) {
        int  player = TestSeatOf(std::atoi(at)); // (coop-seatswap: a press spec's player 2 is the joiner, at its seat)
        char name[16] = {};
        long when = -1;
        const bool          parsed = std::sscanf(at, "%*d:%15[a-z0-9]:%ld", name, &when) == 2;
        const std::uint64_t bit = index < 64 ? (std::uint64_t) 1 << index : 0;
        const bool          replay = bit != 0 && (spent & bit) != 0 && spent_resyncs[index] != g_link.resyncs && !NetplayMutated("press_replay");

        // coop-latepick: spent only by a press into the shared lockstep. A copy apart presses on its own clock (its link ticks
        // start over), so its presses are its alone: player 1's copy, apart at its floor menu, pressed his Cross at clocks 100,
        // 160 and 220 again, hers (whose pads are not his apart) none, and after a resync on the floor his skipped 220 as
        // "before the resync" while hers pressed it: OUT OF SYNC on the next compare (dun1-f1 descent, her pick 180 frames
        // late, DC_NETPLAY_TEST_DESYNC_AT=340: tick 1140, 3 of 3). DC_NETPLAY_MUTATE=press_spent_apart (twin): apart too.
        if (parsed && since == when && bit != 0 && !replay && (!CoopWorldsPairApart() || NetplayMutated("press_spent_apart"))) {
            spent |= bit;
            spent_resyncs[index] = g_link.resyncs;
        }
        // coop-jointick: a clock that starts past a press (a star joiner on the host's clock: its J came after it) spends it too, as
        // every copy that counted through it did: its first tick came, on the group's clock. Unspent, a resync's new clock pressed it
        // again on the joiner's copy alone (test_presshook's early holds at 100/200 after the resync: OUT OF SYNC at the next compare).
        // DC_NETPLAY_MUTATE=press_past_unspent (twin): unspent, as before.
        if (parsed && !counted_before && when < since && bit != 0 && (spent & bit) == 0 && !CoopWorldsPairApart() && !NetplayMutated("press_past_unspent")) {
            spent |= bit;
            spent_resyncs[index] = g_link.resyncs;
            std::fprintf(stderr, "netplay: test: player %d's %s at clock %ld came before this copy counted: spent\n", player, name, when);
        }
        if (parsed && since == when && replay) {
            std::fprintf(stderr, "netplay: test: player %d's %s at clock %ld came before the resync: not pressed again\n", player, name, when);
        }

        // coop-feathersync: <button>hold (squarehold): that button held 60 ticks, as a stick is.
        const std::size_t length = std::strlen(name);
        const bool        hold = length > 4 && std::strcmp(name + length - 4, "hold") == 0;
        char              base[16] = {};

        std::memcpy(base, name, hold ? length - 4 : length);
        // (coop-six5, the 3+3 town playthrough: players 3-6's agreed pads too)
        if (parsed && !replay && player >= 1 && player <= coop::kMaxPlayers && since >= when && since < when + (std::strncmp(name, "stick", 5) == 0 || hold ? 60 : 4)) {
            std::uint16_t button = std::strcmp(base, "triangle") == 0 ? kInputTriangle
                                   : std::strcmp(base, "start") == 0  ? kInputStart
                                   : std::strcmp(base, "circle") == 0 ? kInputCircle
                                   : std::strcmp(base, "cross") == 0  ? kInputCross
                                   : std::strcmp(base, "square") == 0 ? kInputSquare
                                   : std::strcmp(base, "up") == 0     ? kInputUp
                                   : std::strcmp(base, "down") == 0   ? kInputDown
                                   : std::strcmp(base, "left") == 0   ? kInputLeft
                                   : std::strcmp(base, "right") == 0  ? kInputRight
                                   : std::strcmp(base, "select") == 0 ? kInputSelect // coop-itemsend
                                   : std::strcmp(base, "r1") == 0     ? kInputR1     // coop-keytab: the board's pages
                                   : std::strcmp(base, "l1") == 0     ? kInputL1
                                   : std::strcmp(base, "r2") == 0     ? kInputR2 // coop-dranscheat: the cheat's chord
                                   : std::strcmp(base, "l2") == 0     ? kInputL2
                                   : std::strcmp(base, "l3") == 0     ? kInputL3 // coop-entrance: a member swap (the next free member)
                                                                      : 0;

            g_link.synced[player - 1].buttons |= button;
            // stickleft / stickright / stickup / stickdown: the left stick held over for 60 ticks (a walk), not a button.
            if (std::strncmp(base, "stick", 5) == 0 && since < when + 60) {
                if (std::strcmp(base, "stickup") == 0 || std::strcmp(base, "stickdown") == 0) {
                    g_link.synced[player - 1].left_y = std::strcmp(base, "stickup") == 0 ? 0 : 255;
                } else {
                    g_link.synced[player - 1].left_x = std::strcmp(base, "stickleft") == 0 ? 0 : 255;
                }
            }
            if (since == when) {
                std::fprintf(stderr, "netplay: test: player %d presses %s at tick %lld\n", player, name, (long long) g_link.tick);
                std::printf("coop-test: player %d presses %s at tick %lld\n", player, name, (long long) g_link.tick); // the game's own lines' stream
            }
        }
        at = std::strchr(at, ',');
        at = at != nullptr ? at + 1 : nullptr;
    }
}
} // namespace netplay_internal

// coop-framecap: every test frame this copy writes goes through here, under one cap a copy: DC_COOP_TEST_SHOT_MAX frames
// (1500 unset) and DC_COOP_TEST_SHOT_MAX_MB megabytes (6144 unset), whichever comes first. A frame is 3.5 MB at 1080p:
// test captures filled 700 GB of Jep's disk in a day (2026-10-28; a merge that never locked in wrote 46 GB a run). Past the
// cap nothing more is written and the copy says so once, "coop-test: frame cap hit", which CoopTest's Complete-Test turns
// into a failed check (the run's frames stop, so what it checks from them cannot be trusted).
bool NetplayTestWritePng(const char *path, const std::uint8_t *rgba, std::uint32_t width, std::uint32_t height, const char *same_as) {
    COOP_LOCAL_FN(test) static std::mutex          lock; // (coop-shotthread: the shot writer's thread and coop_worlds' game-thread hooks both write)
    std::lock_guard            hold(lock);
    static const long          max_frames = TestEnvInt("DC_COOP_TEST_SHOT_MAX", 1500);
    static const std::uint64_t max_bytes = (std::uint64_t) TestEnvInt("DC_COOP_TEST_SHOT_MAX_MB", 6144) << 20;
    COOP_LOCAL_FN(test) static long                frames = 0;
    COOP_LOCAL_FN(test) static std::uint64_t       bytes = 0;
    COOP_LOCAL_FN(test) static bool                said = false;
    // coop-warmreset (WS7 step 1): the cap is a job's, not a process's: a warm pair's jobs together reached it, so one job failed on
    // a cap it did not earn and every later one wrote no frames and said nothing (said already). DC_COOP_MUTATE=job_shots_kept
    // (twin): counted over the process, as before.
    COOP_TEST_JOB_RESET(frames, 0L, "job_shots_kept");
    COOP_TEST_JOB_RESET(bytes, (std::uint64_t) 0, "job_shots_kept");
    COOP_TEST_JOB_RESET(said, false, "job_shots_kept");

    if (frames >= max_frames || bytes >= max_bytes) {
        if (!said) {
            said = true;
            std::printf("coop-test: frame cap hit: %ld frames, %llu MB written (cap %ld frames, %llu MB); %s and later not written\n", frames,
                        (unsigned long long) (bytes >> 20), max_frames, (unsigned long long) (max_bytes >> 20), path);
            std::fprintf(stderr, "coop-test: frame cap hit: %ld frames, %llu MB written\n", frames, (unsigned long long) (bytes >> 20));
            std::fflush(stdout);
        }
        return false;
    }
    std::error_code linked;

    if (same_as != nullptr) {
        std::filesystem::remove(PathsFromUtf8(path), linked);
        std::filesystem::create_hard_link(PathsFromUtf8(same_as), PathsFromUtf8(path), linked);
        if (linked) {
            std::filesystem::copy_file(PathsFromUtf8(same_as), PathsFromUtf8(path), std::filesystem::copy_options::overwrite_existing, linked);
        }
    }
    // (coop-shotthread: written beside it and renamed, so a test that waits for the file never opens half of it: l-local-play
    // -HerSeries stops both copies once her last frame's file is there)
    if (same_as == nullptr || linked) {
        const std::string part = std::string(path) + ".part";
        std::error_code   renamed;

        if (!gfx::WritePng(PathsFromUtf8(part.c_str()), rgba, width, height)) {
            return false;
        }
        std::filesystem::rename(PathsFromUtf8(part.c_str()), PathsFromUtf8(path), renamed);
        if (renamed) {
            return false;
        }
    }
    frames++;
    if (std::FILE *f = std::fopen(path, "rb"); f != nullptr) {
        std::fseek(f, 0, SEEK_END);
        bytes += (std::uint64_t) std::max(0L, std::ftell(f));
        std::fclose(f);
    } else {
        bytes += (std::uint64_t) width * height * 4; // (unreadable: count it as raw)
    }
    return true;
}

// coop-framecap: a frame's mean level (0-255) and FNV-1a hash of its pixels on a 16-pixel grid from (4, 4), x outer, the
// numbers x-floor-join's $readSeries took from the PNG, so a series check needs no file.
static void TestFrameLook(const std::vector<std::uint8_t> &rgba, std::uint32_t width, std::uint32_t height, double &level, std::uint32_t &hash) {
    double sum = 0.0;
    long   n = 0;

    hash = 2166136261u;
    for (std::uint32_t x = 4; x < width; x += 16) {
        for (std::uint32_t y = 4; y < height; y += 16) {
            const std::uint8_t *p = &rgba[((std::size_t) y * width + x) * 4];

            sum += p[0] + p[1] + p[2];
            n++;
            hash = (std::uint32_t) (((std::uint64_t) (hash ^ ((std::uint32_t) p[0] << 16 | (std::uint32_t) p[1] << 8 | p[2])) * 16777619u) % 4294967296ull);
        }
    }
    level = sum / (3.0 * std::max(1L, n));
}
namespace {

constexpr std::size_t kShotQueueMax = 32; // (4.9 MB a frame at 1280x960: 157 MB at most)

std::string ShotWrittenLine(const TakenShot &shot, bool ok, std::chrono::steady_clock::time_point write_from) {
    const auto now = std::chrono::steady_clock::now();
    char       line[1024];

    std::snprintf(line, sizeof line, "coop-test: frame written to %s: %s (%ux%u) in %.1f ms (readback %.1f, png %.1f)\n", shot.path.c_str(), ok ? "ok" : "failed", shot.width,
                  shot.height, shot.readback_ms + std::chrono::duration<double, std::milli>(now - write_from).count(), shot.readback_ms,
                  std::chrono::duration<double, std::milli>(now - write_from).count());
    return line;
}

void SayShotWritten(const TakenShot &shot, bool ok, std::chrono::steady_clock::time_point write_from) {
    std::fputs(ShotWrittenLine(shot, ok, write_from).c_str(), stdout);
    std::fflush(stdout);
}

void SayShotLine(const char *line) {
    if (NetplayCatchingUp() && !NetplayMutated("shots_inline")) { // (the twin: said at once, as before)
        g_replay_lines += line;
        return;
    }
    if (!g_replay_lines.empty()) {
        std::fputs(g_replay_lines.c_str(), stdout);
        g_replay_lines.clear();
    }
    if (NetplayCatchingUp()) {
        g_catch.replay_lines_said++;
    }
    std::fputs(line, stdout);
}

// The game thread, each frame outside a replay (a flush there costs his catch-up a timer quantum) and at exit: the files
// the writer has put on disk since, said in the order written, after the replay's held lines.
void SayShotsDone() {
    std::vector<std::string> lines;

    {
        std::lock_guard hold(g_shots.lock);

        lines.swap(g_shots.done);
    }
    if (!g_replay_lines.empty()) {
        std::fputs(g_replay_lines.c_str(), stdout);
        g_replay_lines.clear();
    }
    for (const std::string &line : lines) {
        std::fputs(line.c_str(), stdout);
    }
    if (!lines.empty()) {
        std::fflush(stdout);
    }
}

void ShotWriterRun() {
    std::unique_lock held(g_shots.lock);

    for (;;) {
        g_shots.changed.wait(held, [] { return !g_shots.queue.empty() || g_shots.stopping; });
        if (g_shots.queue.empty()) {
            return;
        }
        TakenShot shot = std::move(g_shots.queue.front());

        g_shots.queue.pop_front();
        g_shots.busy = true;
        held.unlock();
        g_shots.changed.notify_all(); // (a game thread waiting on a full queue)

        const auto from = std::chrono::steady_clock::now();
        const bool ok = NetplayTestWritePng(shot.path.c_str(), shot.rgba.data(), shot.width, shot.height, shot.same_as.empty() ? nullptr : shot.same_as.c_str());

        std::string line = ShotWrittenLine(shot, ok, from);

        held.lock();
        g_shots.done.push_back(std::move(line));
        g_shots.busy = false;
        g_shots.changed.notify_all();
    }
}

// At exit (registered at the writer's start): every frame taken is written before the copy goes.
void ShotWriterDrain() {
    {
        std::lock_guard hold(g_shots.lock);

        if (!g_shots.started) {
            return;
        }
        g_shots.stopping = true;
    }
    g_shots.changed.notify_all();
    if (g_shots.thread.joinable()) {
        g_shots.thread.join();
    }
    SayShotsDone();
}

void QueueShot(TakenShot &&shot) {
    std::unique_lock held(g_shots.lock);

    if (!g_shots.started) {
        g_shots.started = true;
        g_shots.thread = std::thread(ShotWriterRun);
        std::atexit(ShotWriterDrain);
    }
    bool &said_full = g_shots.said_full; // (coop-warmreset, WS7: said once a job)
    COOP_TEST_TRACE_RESET(said_full, false);
    if (g_shots.queue.size() >= kShotQueueMax) {
        if (!g_shots.said_full) {
            g_shots.said_full = true;
            std::fprintf(stderr, "coop-test: frame writer behind: %zu frames wait; the game waits for it (said once)\n", g_shots.queue.size());
        }
        g_shots.changed.wait(held, [] { return g_shots.queue.size() < kShotQueueMax; });
    }
    g_shots.queue.push_back(std::move(shot));
    held.unlock();
    g_shots.changed.notify_all();
}
} // namespace

// From CoopWorldsAfterFrame, outside a frame: DC_COOP_MENUSHOTS's pending capture.
void NetplayTestShotAfterFrame() {
    g_frames_drawn++; // coop-ws5left: a frame drawn (the state set's take waits for one after its checkpoint)
    if (!NetplayCatchingUp()) {
        SayShotsDone(); // (coop-shotthread)
    }

    // coop-localfix test hook (DC_COOP_TEST_CATCHUP_SHOTS=DIR, the joiner): every 6th frame while its catch-up is under way (a
    // merge's: the link up, his state not yet in or its replay running), what it shows, to DIR/catch-NNN.png (Jep's 2026-10-26
    // retest: "if Toan leaves the house, Xiao's screen shows the skybox for a second").
    if (static const char *const dir = TestEnv("DC_COOP_TEST_CATCHUP_SHOTS"); dir != nullptr && g_test_shot.empty()) {
        COOP_LOCAL_FN(test) static int frames = 0, taken = 0;
        COOP_LOCAL_FN(test) static char path[512];

        if (TakesState() && g_catch.active && taken < 60) {
            if (frames++ % 6 == 0) {
                std::snprintf(path, sizeof path, "%s/catch-%03d.png", dir, taken++);
                g_test_shot = path;
            }
        } else {
            frames = 0;
        }
    }

    // coop-dungeonjoin test hook (DC_COOP_TEST_MERGE_SERIES=DIR:EVERY:AFTER): a floor merge as this copy shows it, every
    // EVERY-th frame to DIR/merge-NNNNN.png: from the first frame apart in a dungeon with the other copy heard on a floor of
    // it and this copy off the entrance's floor menu (the arriver from its pick, the one already there from the other's
    // floor start) to AFTER frames into the lockstep that follows (x-floor-join -Seamless).
    if (static const char *const merge = TestEnv("DC_COOP_TEST_MERGE_SERIES"); merge != nullptr && g_test_shot.empty()) {
        COOP_LOCAL_FN(test) static long        frame = 0, after = -1, every = 1, lock_frames = -1;
        COOP_LOCAL_FN(test) static bool        started = false, done = false, linked = false;
        COOP_LOCAL_FN(test) static std::string dir;
        COOP_LOCAL_FN(test) static char        path[512];

        if (after < 0) {
            const std::string spec = merge;
            const std::size_t c2 = spec.rfind(':');
            const std::size_t c1 = spec.rfind(':', c2 - 1);

            dir = spec.substr(0, c1);
            every = std::max(1L, std::strtol(spec.c_str() + c1 + 1, nullptr, 10));
            after = std::max(0L, std::strtol(spec.c_str() + c2 + 1, nullptr, 10));
        }

        const int here = CoopWorldsHereFloor();
        // (coop-cutscenejoin: or on its way onto one, its opening scene playing, with this copy arriving there: x-floor-join
        // -Case scene's wait. Each line says whether this copy shows its own arrival, joining from it: -Case pick.)
        const int  peer = selectMapNo >= 0 && mode == GAME_MODE_DUNGEON ? CoopWorldsPeerFloorIn(selectMapNo) : -1;
        const bool opening = peer < 0 && mode == GAME_MODE_DUNGEON && CoopWorldsPeerOpeningFloor() >= 0 && CoopWorldsArrivingApart();
        const bool own_arrival = CoopWorldsPickJoining() && !(g_link.up && g_snap.applied);

        if (done) {
            std::fflush(stdout); // (the lines after it reach the log before the test stops this copy)
        }
        if (!started && !done && CoopWorldsPairApart() && (peer >= 0 || opening) && here != -1 && here != -1000) {
            started = true;
            std::fprintf(stderr, "coop-test: merge series starts (here floor %d, the other's %d)\n", here, peer);
        }
        // coop-joinlate (train 49's x-floor-join-late-seamless red, "0 frames ... to its lockstep (frame none)"): a replayed tick of
        // a catch-up is never shown (GameRenderTick skips it, the window holds), but each counted as a frame here, so a replay of
        // 1214 ticks behind a host that ran on unbounded through a 100 ms-lag transfer ate the series' 2400 frames before the
        // lockstep. The series counts and takes the frames shown. DC_NETPLAY_MUTATE=series_counts_replay (twin): each, as before.
        if (started && !done && (!NetplayCatchingUp() || NetplayMutated("series_counts_replay"))) {
            linked = linked || g_link.up;
            if (linked && g_link.up && !g_catch.active && !CoopWorldsPairApart()) {
                lock_frames++;
            }
            if (frame % every == 0) {
                // coop-framecap: the frame's level and hash are taken here and put on the line (a check reads them, no file);
                // DC_COOP_TEST_MERGE_SERIES_PNG=K writes the PNG of every K-th capture only (1 unset: all, 0: none).
                static const long         png_every = TestEnvInt("DC_COOP_TEST_MERGE_SERIES_PNG", 1);
                COOP_LOCAL_FN(test) static long               captures = 0;
                std::vector<std::uint8_t> rgba;
                std::uint32_t             width = 0, height = 0;
                double                    level = -1.0;
                std::uint32_t             hash = 0;

                // (coop-joinlate: no capture in a catch-up's replay any more, above, so none of its 6.5 ms a tick of read-backs)
                if (dc::app::GameScreenshot(rgba, width, height) && width >= 8 && height >= 8) {
                    TestFrameLook(rgba, width, height, level, hash);
                }
                if (png_every > 0 && captures % png_every == 0) {
                    std::snprintf(path, sizeof path, "%s/merge-%05ld.png", dir.c_str(), frame);
                    g_test_shot = path;
                }
                captures++;
                // (coop-cutsceneview: and the other's view of its scene this copy shows, by the other's count of it, 0 none.)
                // (coop-joinlate: said through SayShotLine, held while the replay runs: each line a pipe write on a test copy)
                char frame_line[384];

                std::snprintf(frame_line, sizeof frame_line,
                              "coop-test: merge frame %ld: link %d catch-up %d apart %d here %d other %d task %d lockstep %ld arrival %d hold %d scene %u walk %d level %.3f hash %u replay %d t %lld\n",
                              frame, (int) g_link.up, g_catch.active ? 1 : 0, CoopWorldsPairApart() ? 1 : 0, here, peer, (int) gameTask, lock_frames,
                              own_arrival ? 1 : 0, NetplayArrivalHold() ? 1 : 0, CoopWorldsSceneViewSeq(), coop::ArrivalWalkPlayer().n(), level, hash, NetplayCatchingUp() ? 1 : 0, (long long) NowMs());
                SayShotLine(frame_line);
            }
            frame++;
            // (coop-latefall: at most DC_COOP_TEST_MERGE_SERIES_MAX frames, 20000 unset: a merge that never came wrote 13334 PNGs, 46 GB)
            static const long max_frames = TestEnvInt("DC_COOP_TEST_MERGE_SERIES_MAX", 20000);

            if (lock_frames >= after || frame > max_frames) {
                done = true;
                std::fprintf(stderr, "coop-test: merge series done (%ld frames, %ld in the lockstep)\n", frame, lock_frames + 1);
            }
        }
    }

    // coop-localfix test hook (DC_COOP_TEST_SHOT_SERIES=DIR:FROM:TO:EVERY): this copy's frames FROM to TO (counted from its
    // start), every EVERY-th, to DIR/series-FRAME.png, whatever the link is doing (a windowed run's skybox second).
    // coop-warmconvert (WS7 round 4, t-georama-bar and v-hud-face as warm jobs): the series is a job's own on a warm pair (its
    // folder the row's, its frames and mark counted from the job's begin, as a fresh copy's from its start).
    // DC_COOP_MUTATE=switch_stale (warm-switch-selftest's twin): read once, as before.
    // (its counts put back in ServeResetForJob, before the job's fixture load can mark it)
    COOP_TEST_SWITCH(const char *, series, TestEnv("DC_COOP_TEST_SHOT_SERIES"));
    if (series != nullptr) {
        long              &frame = g_test_series_count;
        COOP_LOCAL_FN(test) static std::string dir;
        long              &from = g_test_series_from;
        COOP_LOCAL_FN(test) static long        to = -1, every = 1;
        COOP_LOCAL_FN(test) static char        path[512];

        if (from < 0) {
            const std::string spec = series;
            const std::size_t c3 = spec.rfind(':');
            const std::size_t c2 = spec.rfind(':', c3 - 1);
            const std::size_t c1 = spec.rfind(':', c2 - 1);

            dir = spec.substr(0, c1);
            from = std::strtol(spec.c_str() + c1 + 1, nullptr, 10);
            to = std::strtol(spec.c_str() + c2 + 1, nullptr, 10);
            every = std::max(1L, std::strtol(spec.c_str() + c3 + 1, nullptr, 10));
        }
        // coop-herexit2: DC_COOP_TEST_SHOT_SERIES_MARK=1: FROM and TO count from the frame a test hook marks (her own exit
        // out of the house, NetplayTestSeriesMark), none before it.
        COOP_TEST_SWITCH(bool, marked_only, TestEnvOn("DC_COOP_TEST_SHOT_SERIES_MARK"));

        if (marked_only && g_test_series_mark >= 0 && from >= 0 && !g_test_series_moved) {
            g_test_series_moved = true;
            from += g_test_series_mark;
            to += g_test_series_mark;
        }
        if (g_test_shot.empty() && (!marked_only || g_test_series_moved) && frame >= from && frame <= to && (frame - from) % every == 0) {
            std::snprintf(path, sizeof path, "%s/series-%05ld.png", dir.c_str(), frame);
            g_test_shot = path;
            char line[128];

            std::snprintf(line, sizeof line, "coop-test: series frame %ld at link tick %lld, catch-up %d\n", frame, (long long) g_link.tick, g_catch.active ? 1 : 0);
            SayShotLine(line); // (coop-shotthread)
        }
        frame++;
        g_test_series_frame = frame;
    }

    if (g_test_shot.empty()) {
        return;
    }

    // coop-shotthread: through his arrival hold (his replay draws nothing) every capture renders the same black list again
    // and reads it back (10 ms a frame, the host series' 601 frames held his replay at 61 ticks a second): the hold's first
    // capture is kept and handed out again until the hold ends, and its file is linked, not encoded again (run 3: the
    // writer's encodes beside a loaded PC's 18 copies still held his replay at 62). (Not with shots_inline, the twin.)
    COOP_LOCAL_FN(test) static std::vector<std::uint8_t> held_rgba;
    COOP_LOCAL_FN(test) static std::string               held_path;
    COOP_LOCAL_FN(test) static std::uint32_t             held_width = 0, held_height = 0;
    const bool                       inline_shots = NetplayMutated("shots_inline");
    const bool                       hold = NetplayArrivalHold() && !inline_shots;
    TakenShot                        shot;
    const auto                       began = std::chrono::steady_clock::now();
    bool                             read = false;

    if (hold && !held_rgba.empty()) {
        shot.rgba = held_rgba;
        shot.width = held_width;
        shot.height = held_height;
        shot.same_as = held_path;
        read = true;
    } else {
        read = dc::app::GameScreenshot(shot.rgba, shot.width, shot.height) && shot.width * shot.height > 0;
        if (NetplayCatchingUp()) {
            g_catch.replay_readbacks++;
        }
    }
    if (!hold) {
        held_rgba.clear();
    } else if (read && held_rgba.empty()) {
        held_rgba = shot.rgba;
        held_width = shot.width;
        held_height = shot.height;
        held_path = g_test_shot;
    }

    shot.taken = std::chrono::steady_clock::now();
    shot.readback_ms = std::chrono::duration<double, std::milli>(shot.taken - began).count();
    shot.path = g_test_shot;
    // (the line at the frame itself, in order with the game's own lines: t-menuleak's arrow and l-local-play's wait window
    // read what came before it; "frame written" comes later, from the writer)
    char taken_line[640];

    std::snprintf(taken_line, sizeof taken_line, "coop-test: frame taken for %s (%ux%u) in %.1f ms\n", shot.path.c_str(), shot.width, shot.height, shot.readback_ms);
    SayShotLine(taken_line);
    const bool replaying = NetplayCatchingUp(); // (no flush in a replay: a timer quantum each)
    if (!read) {
        SayShotWritten(shot, false, shot.taken);
    } else if (inline_shots) {
        // (coop-pacerdark: the frame's cost on the game thread, the readback and the PNG apart)
        SayShotWritten(shot, NetplayTestWritePng(shot.path.c_str(), shot.rgba.data(), shot.width, shot.height), shot.taken);
    } else {
        if (!replaying) {
            std::fflush(stdout);
        }
        QueueShot(std::move(shot));
    }
    // coop-inlinetwin: the frame's whole cost on the game thread (readback, and the PNG with shots_inline, or the queue's wait
    // when full), what the replay pays for it: l-local-play -HostSeries checks it inside his catch-up.
    char held_line[640];

    std::snprintf(held_line, sizeof held_line, "coop-test: frame for %s held the game thread %.1f ms%s\n", g_test_shot.c_str(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), replaying ? " (in a catch-up)" : "");
    SayShotLine(held_line);
    g_test_shot.clear();
}

// coop-padswap test hook (DC_COOP_TEST_PAD_PROBE=K, w-indoor -Case closetpads): K link ticks after the room's event player 2
// started (NetplayPadProbeArm, the same tick on both copies), each player's agreed pad holds its stick down alone in turn,
// no buttons: player 1's for ticks 0-119 of the probe, then none to 179, then player 2's for 180-299, none to 359. Whose
// character walks shows who drives whom. NetplayPadProbePhase: 1 his stick, 2 hers, 3 a pause, 0 no probe.
static std::int64_t g_pad_probe_from = -1;
COOP_LOCAL(g_pad_probe_from, "a test's hook or line (this copy's)");

void NetplayPadProbeArm() {
    static const char *const spec = TestEnv("DC_COOP_TEST_PAD_PROBE");

    if (spec != nullptr && g_pad_probe_from < 0) {
        g_pad_probe_from = g_link.tick + std::atoll(spec);
        std::fprintf(stderr, "netplay: test: pad probe from link tick %lld\n", (long long) g_pad_probe_from);
    }
}

int NetplayPadProbePhase() {
    const std::int64_t at = g_pad_probe_from < 0 ? -1 : g_link.tick - g_pad_probe_from;

    return at < 0 || at >= 360 ? 0 : at < 120 ? 1 : at >= 180 && at < 300 ? 2 : 3;
}

void PadProbe() {
    const int phase = NetplayPadProbePhase();

    if (phase == 0) {
        return;
    }

    for (int i = 0; i < 2; ++i) {
        g_link.synced[i] = Neutral();
        if (phase == i + 1) {
            g_link.synced[i].left_y = 0xff;
        }
    }
}

// coop-atlacross: each player's buttons pressed this tick on the agreed pads (down now, up on the tick before), taken in Route
// before the tick's pads become the previous ones; the same on both copies (NetplayPlayerPressed).
std::uint16_t g_player_pressed[coop::kMaxPlayers] = {}; // coop-six wave 2: by player number - 1
COOP_LOCAL(g_player_pressed, "a test's hook or line (this copy's)");

// coop-closetitem test hook (DC_COOP_TEST_MES_PRESSES=1, w-indoor -Case closetmes): from the tick after a system message that
// waits for a button is set for player 2 (NetplayMesPressArm, the same tick on both copies), the agreed pads' Crosses are the
// test's, sticks kept: for ticks 0-239 player 1's Cross down 4 ticks in every 20 and hers up; 240-299 both up; 300-599 hers
// down 4 ticks in every 40 and his up. NetplayMesPressPhase: 1 his presses, 2 a pause, 3 hers, 0 none.
// coop-closetglow (DC_COOP_TEST_MES_PRESSES=walk, w-indoor -Case closetwalk): his stick in place of his Crosses, a second each
// way in turn for ticks 0-299 while her box is up (his walk through it), then centred; her Crosses as above.
static std::int64_t g_mes_press_from = -1;
COOP_LOCAL(g_mes_press_from, "a test's hook or line (this copy's)");

void NetplayMesPressArm() {
    static const bool on = TestEnv("DC_COOP_TEST_MES_PRESSES") != nullptr;

    if (on && g_mes_press_from < 0) {
        g_mes_press_from = g_link.tick + 1;
        std::fprintf(stderr, "netplay: test: message presses from link tick %lld\n", (long long) g_mes_press_from);
    }
}

int NetplayMesPressPhase() {
    const std::int64_t at = g_mes_press_from < 0 ? -1 : g_link.tick - g_mes_press_from;

    return at < 0 || at >= 600 ? 0 : at < 240 ? 1 : at < 300 ? 2 : 3;
}

void MesPresses() {
    const int phase = NetplayMesPressPhase();

    if (phase == 0) {
        return;
    }

    const std::int64_t at = g_link.tick - g_mes_press_from;

    static const bool walk = [] {
        const char *v = TestEnv("DC_COOP_TEST_MES_PRESSES");
        return v != nullptr && std::strcmp(v, "walk") == 0;
    }();

    for (int i = 0; i < 2; ++i) {
        g_link.synced[i].buttons &= ~kInputCross;
    }
    if (walk) {
        // (a second each way in turn: up, right, down, left, so a wall ahead stops only one of them)
        static const std::uint8_t ways[4][2] = {{128, 0}, {255, 128}, {128, 255}, {0, 128}};
        const int                 way = (int) (at / 60 % 4);

        g_link.synced[0].left_x = phase <= 2 ? ways[way][0] : 128;
        g_link.synced[0].left_y = phase <= 2 ? ways[way][1] : 128;
    } else if (phase == 1 && at % 20 < 4) {
        g_link.synced[0].buttons |= kInputCross;
    }
    if (phase == 3 && (at - 300) % 40 < 4) {
        g_link.synced[1].buttons |= kInputCross;
    }
}
namespace {
namespace {

void GlobalsDumpRead() {
    if (g_globals.read) {
        return;
    }
    g_globals.read = true;
    const char *spec = TestEnv("DC_QA_GLOBALS_DUMP");

    if (spec == nullptr) {
        return;
    }
    const std::string s = spec;
    const std::size_t a = s.find('|'), b = a == std::string::npos ? a : s.find('|', a + 1);

    if (b == std::string::npos) {
        std::fprintf(stderr, "qa-globals: DC_QA_GLOBALS_DUMP is <regions>|<frames>|<dir>, not %s\n", spec);
        return;
    }
    g_globals.frames = std::atoi(s.substr(a + 1, b - a - 1).c_str());
    g_globals.dir = s.substr(b + 1);
    std::ifstream in(PathsFromUtf8(s.substr(0, a).c_str()));
    std::string   line;

    while (std::getline(in, line)) {
        unsigned long long offset = 0, size = 0;
        char               name[512] = {};

        if (line.empty() || line[0] == '#' || std::sscanf(line.c_str(), "%llx %llx %511s", &offset, &size, name) != 3) {
            continue;
        }
        g_globals.regions.push_back({(std::uintptr_t) offset, (std::size_t) size, name});
    }
    std::fprintf(stderr, "qa-globals: %zu globals to hash %d frames after each load\n", g_globals.regions.size(), g_globals.frames);
}

#ifdef _WIN32
extern "C" char __ImageBase; // (lld's, at the exe's base: the region file's offsets are from it)
#endif

void GlobalsDumpWrite() {
#ifdef _WIN32
    const auto        base = (std::uintptr_t) &__ImageBase;
#else
    const std::uintptr_t base = 0; // (the Linux port has no region file: snapregions is the Windows link map's)
    if (base == 0) {
        return;
    }
#endif
    const std::string path = g_globals.dir + "/globals-p" + std::to_string(g_link.player.n()) + "-" + std::to_string(g_globals.loads) + ".txt";
    std::ofstream  out(PathsFromUtf8(path.c_str()));

    for (const auto &r : g_globals.regions) {
        std::uint64_t hash = 1469598103934665603ull;
        const auto   *at = (const unsigned char *) (base + r.offset);

        for (std::size_t i = 0; i < r.size; i++) {
            hash = (hash ^ at[i]) * 1099511628211ull;
        }
        out << r.name << ' ' << std::hex << hash;
        // (a global of 4 KB or fewer also as its bytes, so a difference is read field by field against its type)
        if (r.size <= 4096) {
            out << ' ';
            for (std::size_t i = 0; i < r.size; i++) {
                static const char kHex[] = "0123456789abcdef";
                out << kHex[at[i] >> 4] << kHex[at[i] & 15];
            }
        }
        out << std::dec << '\n';
    }
    std::fprintf(stderr, "qa-globals: load %d hashed %zu globals at frame %lld to %s\n", g_globals.loads, g_globals.regions.size(),
                 (long long) dc::app::GameFrameCount(), path.c_str());
}
} // namespace
} // namespace
namespace netplay_internal {

void GlobalsDumpAfterLoad() {
    GlobalsDumpRead();
    if (g_globals.regions.empty()) {
        return;
    }
    g_globals.loads++;
    g_globals.due = (long long) dc::app::GameFrameCount() + g_globals.frames;
}

// coop-fx51a (d-solo-town -Fixture, coordinator 2026-11-05: its twin's missing town pack must break the row past the load):
// DC_COOP_TEST_TOWN_AGAIN=<map>:<file>: once a state file is loaded and <file> exists, this copy goes to town <map> again
// (NetplayGoToTown, as a serve job's go-there-first does), its textures (gedit/system/esys_cmn.pak) and message files read
// anew. Once. The test writes <file> when it is ready (its twin first takes its own copy of the pack away).
void TownAgainFrame() {
    static const char *spec = TestEnv("DC_COOP_TEST_TOWN_AGAIN");
    COOP_LOCAL_FN(test) static bool        done = false;
    COOP_LOCAL_FN(test) static int         poll = 0;

    if (spec == nullptr || done || !NetplayStateFileLoaded() || ++poll % 30 != 0) {
        return;
    }
    const char *colon = std::strchr(spec, ':');

    if (colon == nullptr || !std::ifstream(PathsFromUtf8(colon + 1)).good()) {
        return;
    }
    done = true;
    const int map = std::atoi(spec);

    std::fprintf(stderr, "coop-test: town %d again after the state file (DC_COOP_TEST_TOWN_AGAIN)\n", map);
    NetplayGoToTown(map);
}

void GlobalsDumpFrame() {
    if (g_globals.due >= 0 && (long long) dc::app::GameFrameCount() >= g_globals.due) {
        g_globals.due = -1;
        GlobalsDumpWrite();
    }
}

// DC_NETPLAY_TEST_EXIT_AT=N (tests): N ticks after the host starts listening, on a dungeon floor, it takes the
// dungeon's way out (as its exit fade starts), a change of place that ends its mode.
void TestExit() {
    static const std::int64_t exit_at = TestEnvInt("DC_NETPLAY_TEST_EXIT_AT", -1);
    COOP_LOCAL_FN(test) static std::int64_t       alone = 0;

    if (exit_at >= 0 && alone++ == exit_at) {
        if (mode == GAME_MODE_DUNGEON && CoopPlainPlay()) {
            gameTask = GAME_TASK_EXIT_FADE_START;
            std::fprintf(stderr, "catchup: test: the host takes the dungeon's way out\n");
        } else {
            std::fprintf(stderr, "catchup: test: no way out (mode %d, task %d)\n", (int) mode, (int) gameTask);
        }
    }

    // coop-snapshot (tests): with DC_NETPLAY_NEXT_FLOOR=N the host alone takes the floor's gate N ticks after it starts
    // listening, as netplay_test's floor hook drives it linked: the next floor ends its mode, so it records there
    // (snaptrip.ps1 -Place floor).
    static const bool   next_floor = TestEnv("DC_NETPLAY_NEXT_FLOOR") != nullptr;
    COOP_LOCAL_FN(test) static std::int64_t alone_floor = 0;

    if (next_floor) {
        NetplayTestFloorApart(alone_floor++);
    }
}

// The host alone with game.netplay_catchup (see Solo): a tick as the link would run it with no delay, pad 2 neutral.
// coop-houseexit test hook (DC_NETPLAY_TEST_TICK_DUMP=T[,T...]:PREFIX): on each of these link ticks, as it starts (a catch-up's
// recorded or replayed tick, or a lockstep's, whichever this copy plays it as), the writable image and arenas (snapdiff.py)
// to PREFIX-l<link>-p<player>-t<T>[-r<n>].bin, and her town camera's state on one line: the two copies' bytes at one tick, to
// diff, where a per-tick trace changed the timing the desync needs (the house-exit merge's OUT OF SYNC under load). Each link
// counts from 1 (a merge's link starts its ticks again: the first run dumped her title join only); DC_NETPLAY_TEST_TICK_DUMP_LINK=N
// dumps link N alone (each dump is ~350 MB). -r<n>: a file of that name already there (the row's rerun alone) is kept.
void TestTickDump(std::int64_t tick, const char *how) {
    // DC_NETPLAY_TEST_TICK_LINE=T[,T...]: her town line alone (no dump) on those ticks of every link, and at the state set's
    // take (tick -1 in the line): where her copy had her when it sent, against where each copy has her as the tick starts.
    if (static const char *lines = TestEnv("DC_NETPLAY_TEST_TICK_LINE"); lines != nullptr && tick > 0) {
        for (const char *at = lines; *at != '\0';) {
            char *end = nullptr;
            if (std::strtoll(at, &end, 10) == tick) {
                const std::uint32_t sum = Checksum();
                std::fprintf(stderr, "tickline: tick %lld as %s, checksum %08x view %08x stages %08x %08x town %.5f %.5f %.5f\n", (long long) tick, how,
                             sum, g_parts.view, g_parts.stages[0], g_parts.stages[1], g_parts.town[0], g_parts.town[1], g_parts.town[2]);
                CoopTownCamTestLine(tick);
                break;
            }
            if (end == at) {
                break;
            }
            at = *end == ',' ? end + 1 : end;
        }
    }
    static const char *spec = TestEnv("DC_NETPLAY_TEST_TICK_DUMP");
    static const int    only_link = TestEnvInt("DC_NETPLAY_TEST_TICK_DUMP_LINK", 0);
    COOP_LOCAL_FN(test) static std::int64_t done[16] = {};
    COOP_LOCAL_FN(test) static int          done_count = 0;
    COOP_LOCAL_FN(test) static int          link = 1;
    COOP_LOCAL_FN(test) static std::int64_t last = 0;

    const char *colon = spec != nullptr ? std::strchr(spec, ':') : nullptr;

    if (colon == nullptr || tick <= 0) {
        return;
    }
    if (tick < last) { // a new link's ticks
        link++;
        done_count = 0;
    }
    last = tick;
    if (only_link > 0 && link != only_link) {
        return;
    }
    for (int i = 0; i < done_count; i++) {
        if (done[i] == tick) {
            return;
        }
    }
    for (const char *at = spec; at < colon;) {
        char *end = nullptr;
        const long long want = std::strtoll(at, &end, 10);

        if (end == at) {
            break;
        }
        if (want == tick && done_count < 16) {
            done[done_count++] = tick;
            const std::string stem = std::string(colon + 1) + "-l" + std::to_string(link) + "-p" + std::to_string(g_link.player.n()) + "-t" + std::to_string((long long) tick);
            std::string       path = stem + ".bin";

            for (int n = 1; std::filesystem::exists(PathsFromUtf8(path.c_str())) && n < 100; n++) {
                path = stem + "-r" + std::to_string(n) + ".bin";
            }
            std::fprintf(stderr, "tickdump: link %d tick %lld as %s, checksum %08x\n", link, (long long) tick, how, Checksum());
            CoopTownCamTestLine(tick);
            SnapshotDumpTo(path, tick, mode, MapNo, g_solo.replay);
            return;
        }
        at = *end == ',' ? end + 1 : end;
    }
}

CatchGiveUp &GiveUpTest() {
    COOP_LOCAL_FN(test) static CatchGiveUp test = [] {
        CatchGiveUp out;

        if (const char *v = TestEnv("DC_NETPLAY_TEST_CATCH_GIVE_UP"); v != nullptr && std::sscanf(v, "%d:%d:%d", &out.player, &out.ms, &out.nth) < 2 || (out.player = TestSeatOf(out.player)) < -1) {
            out.player = -1;
        }
        return out;
    }();
    return test;
}
} // namespace netplay_internal
namespace {

// WS5 (test hook DC_NETPLAY_TEST_STALL_WATCH=<ms>): his replay's time by part, and what the game thread is doing whenever no
// replay tick has played for <ms> (l-local-play-houseout-slowreplay's stalls of 6-10 s, whose cause no log named).
void StallWatchRun(int limit_ms) {
    long seen = -1;
    auto seen_at = std::chrono::steady_clock::now();
    auto said_at = seen_at;

    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const long ticks = g_stall_watch.ticks.load();
        const auto now = std::chrono::steady_clock::now();
        COOP_LOCAL_FN(test) static int inside_said = 0;

        // (a long first Receive, whatever the limit: the part that held the replay)
        if (const long long from = g_stall_watch.receive_from.load(); g_stall_watch.replaying.load() && from != 0 && NowMs() - from >= 100 && inside_said < 40) {
            inside_said++;
            CoopStallSample("the first Receive", true, NowMs() - from, ticks, g_stall_watch.calls.load());
        }

        if (ticks != seen || !g_stall_watch.replaying.load()) {
            seen = ticks;
            seen_at = said_at = now;
            continue;
        }
        const auto quiet = std::chrono::duration_cast<std::chrono::milliseconds>(now - seen_at).count();

        if (quiet >= limit_ms && now - said_at >= std::chrono::milliseconds(limit_ms)) {
            said_at = now;
            CoopStallSample(g_stall_watch.where.load(), g_stall_watch.inside.load(), (long long) quiet, ticks, g_stall_watch.calls.load());
        }
    }
}
} // namespace
namespace netplay_internal {

void StallWatchStart() {
    static const int limit_ms = TestEnvInt("DC_NETPLAY_TEST_STALL_WATCH", 0);
    COOP_LOCAL_FN(test) static bool      started = false;

    if (limit_ms > 0 && !started) {
        started = true;
        CoopStallAdopt();
        std::thread(StallWatchRun, limit_ms).detach();
    }
}
} // namespace netplay_internal

// The controllers SDL offers (vendor:product and name), logged when they change: a Steam virtual pad (28de:11ff) means
// Steam Input has taken the real one (Jep's 2026-10-21 Steam playtest: neither pad played).
// Test hook (DC_NETPLAY_STEAM_PAD=FROM,TO): an SDL virtual gamepad posing as Steam's virtual pad (28de:11ff), holding Cross
// from link tick FROM to TO, so a test sees whether SDL lets a Steam virtual pad play (the launcher's
// SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD).
void FakeSteamPad() {
    static const char    *spec = TestEnv("DC_NETPLAY_STEAM_PAD");
    COOP_LOCAL_FN(test) static SDL_Joystick *pad = nullptr;
    COOP_LOCAL_FN(test) static bool          tried = false;

    if (spec == nullptr) {
        return;
    }

    if (!tried) {
        tried = true;

        // DC_NETPLAY_TWO_PADS=1: an idle pad (1234:5678) first, as on Jep's host PC, so the pressed pad
        // is the second.
        // (DC_NETPLAY_TWO_PADS=N: N idle pads first.)
        for (int idle_no = 0; idle_no < TestEnvInt("DC_NETPLAY_TWO_PADS", 0); idle_no++) {
            SDL_VirtualJoystickDesc idle;

            SDL_INIT_INTERFACE(&idle);
            idle.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            idle.vendor_id = 0x1234; // (not 045e:02ff: the test lets only its own fake pads through, never this PC's real ones)
            idle.product_id = 0x5678;
            idle.naxes = SDL_GAMEPAD_AXIS_COUNT;
            idle.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            idle.name = "Xbox One Controller (test, idle)";
            SDL_JoystickID first = SDL_AttachVirtualJoystick(&idle);
            SDL_Joystick *held_open = first != 0 ? SDL_OpenJoystick(first) : nullptr; // (held open for the run)
            (void) held_open;
            std::fprintf(stderr, "netplay: test: idle first pad %s\n", first != 0 ? "attached" : SDL_GetError());
        }

        SDL_VirtualJoystickDesc desc;

        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0x28DE;
        desc.product_id = 0x11FF;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "Steam Virtual Gamepad (test)";
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
        pad = id != 0 ? SDL_OpenJoystick(id) : nullptr;
        std::fprintf(stderr, "netplay: test: fake Steam virtual pad %s\n", pad != nullptr ? "attached" : SDL_GetError());
    }

    // DC_NETPLAY_STEAM_PAD_ALONE=1: from..to counts this copy's frames, linked or not, and the pad also holds its left
    // stick right (a host waiting alone in a town walks with it).
    static const bool alone = TestEnvOn("DC_NETPLAY_STEAM_PAD_ALONE");
    COOP_LOCAL_FN(test) static long long  frames = 0;

    frames++;

    if (pad != nullptr && (g_link.up || alone)) {
        static const long long from = std::atoll(spec);
        static const long long to = std::strchr(spec, ',') != nullptr ? std::atoll(std::strchr(spec, ',') + 1) : from + 600;
        const long long        at = alone ? frames : g_link.tick;

        // (Alone: Cross for the window's first 10 frames, a press to claim a pad with, then the stick only.)
        SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, at >= from && at < (alone ? std::min(to, from + 10) : to));
        if (alone) {
            SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, at >= from && at < to ? SDL_JOYSTICK_AXIS_MAX : 0);
        }
    }
}

// coop-joinfix test hook (DC_NETPLAY_TEST_FOREIGN_CLUT=1, x-floor-join -ForeignClut; item 37b): the taking copy, on a floor,
// moves one block texture's palette into a buffer of its own heap within 1 GB of the texture manager, as Xiao's slingshot's
// was in Jep's B4 join, before it takes the state set. The table then names an address the taker never sent: the rebuild
// after the apply must make that texture a placeholder, not decode it (its twin carried_near faulted there).
void ForeignClutTestTick() {
    static const bool want = TestEnv("DC_NETPLAY_TEST_FOREIGN_CLUT") != nullptr;
    COOP_LOCAL_FN(test) static bool       done = false;

    if (!want || done || mode != GAME_MODE_DUNGEON) {
        return;
    }
    done = true;
    for (int i = 0; i < kTextureCount; i++) {
        CTexture &tex = TexManager.textures[i];

        if (tex.name[0] == 0 || tex.block < 0 || tex.block >= 72 || tex.clut == nullptr || !SnapshotStateHolds(tex.clut)) {
            continue;
        }
        const std::size_t bytes = tex.bpp == 0 ? 16 * 4 : 256 * 4;
        void             *buffer = SnapshotTestForeignBuffer(&TexManager, 0x10000);

        if (buffer == nullptr) {
            std::fprintf(stderr, "netplay: test: foreign palette: no free range within 1 GB of the texture manager\n");
            return;
        }
        std::memcpy(buffer, tex.clut, bytes);
        tex.clut = (decltype(tex.clut)) buffer;
        std::fprintf(stderr, "netplay: test: foreign palette: slot %d \"%s\" palette moved to %p (%lld MB from the texture manager, outside the state set)\n",
                     i, tex.name, buffer, (long long) (((std::uintptr_t) &TexManager - (std::uintptr_t) buffer) >> 20));
        return;
    }
    std::fprintf(stderr, "netplay: test: foreign palette: no block texture with a palette in the state set\n");
}
namespace netplay_internal {

// (tests, DC_NETPLAY_TEST_STAR_J_COMMAND=1 on the host; coop-soak6desync): the host's own command on the frame that is a star join's J, once:
// a test command moving the town's clock on (ApplyCommand, b 0xC3), so a joiner that applied tick J's command twice parts at once.
void StarJoinTestCommandAt(std::int64_t frame, NetCommand &command) {
    static const bool    on = TestEnvOn("DC_NETPLAY_TEST_STAR_J_COMMAND");
    COOP_LOCAL_FN(test) static std::int64_t done = -1;

    if (!on || !g_link.player.host() || command.kind != kCmdNone || mode != GAME_MODE_EDIT || done >= 0) {
        return;
    }
    for (const StarJoin &sj : g_sjs) {
        if (sj.on && sj.join >= 0 && sj.join == frame) {
            done = frame;
            command.kind = kCmdTest;
            command.a = 1;
            command.b = 0xC3;
            command.c = 100;
            std::fprintf(stderr, "netplay: test: the host's clock command on player %d's J %lld\n", sj.player, (long long) frame);
            return;
        }
    }
}

// coop-pt1106-lockup test hook (DC_NETPLAY_TEST_HOST_MENU=1, x-fixture-join -Case hostmenu): a copy alone, under control after its
// fixture's load, opens the game's menu on its first pad and leaves it open; the joining copy starts on this hook's line.
// =page: and takes the first page of its ring with Cross (a floor's menu, the Items page) before saying so.
// =apart: a copy apart on a floor, once it is apart (x-floor-hermenu: player 2 stayed where player 1 left).
void TestHostMenuFrame() {
    static const bool  on = TestEnvOn("DC_NETPLAY_TEST_HOST_MENU");
    static const char *how = TestEnv("DC_NETPLAY_TEST_HOST_MENU");
    // =apartpage: both (x-town-stayermenu: an apart menu inside its page, which the merge must leave there).
    static const bool  page = how != nullptr && (std::strcmp(how, "page") == 0 || std::strcmp(how, "apartpage") == 0);
    COOP_LOCAL_FN(test) static int        pressed = 0;
    COOP_LOCAL_FN(test) static bool       done = false;

    // =apartbuild: his Georama apart, by his Select (x-town-stayermenu -Build).
    // =apartbuildmenu (coop-p1parts): and his parts menu open in it, by his Triangle.
    // =buildoption (coop-soakfix4, test_fixture_join.py::test_join_his_options): alone in town, his Georama, its parts menu and
    // there its Option page (the port's Options screen), left open; the joiner starts on this hook's line.
    static const bool  option = how != nullptr && std::strcmp(how, "buildoption") == 0;
    // =partscatchup (coop-stabfix1, test_fixture_join.py::test_parts_close_mid_catchup): alone in town, his Georama and its parts
    // menu open (the joiner starts on this hook's line); once his state set for her is taken, his own Circles shut it mid catch-up.
    static const bool  shut_mid = how != nullptr && std::strcmp(how, "partscatchup") == 0;
    static const bool  parts = how != nullptr && (std::strcmp(how, "apartbuildmenu") == 0 || option || shut_mid);
    static const bool  build = how != nullptr && (std::strcmp(how, "apartbuild") == 0 || parts);
    // =apartchooser (coop-pt1109d, x-town-stayermenu -SaveChooser): apart, his town ring walked to Save and its save-or-load chooser up by his Cross, left so.
    static const bool  chooser = how != nullptr && std::strcmp(how, "apartchooser") == 0;
    static const bool  apart = how != nullptr && (std::strcmp(how, "apart") == 0 || std::strcmp(how, "apartpage") == 0 || (build && !option && !shut_mid) || chooser);
    // =catchup (coop-soakfix4, test_fixture_join.py::test_menu_into_lockstep): the host, once its state set is taken and the
    // joiner still catching up, opens its menu (the menu beside the world, the link not yet its players') and leaves it open.
    static const bool  catchup = how != nullptr && std::strcmp(how, "catchup") == 0;
    // =pretake (coop-repinfix2, test_fixture_join.py::test_menu_before_take; soak leave 2239): the same, but once linked and
    // before its state set is taken: with her body on his copy (a rejoin) it is the menu beside the world, open as the take comes.
    static const bool  pretake = how != nullptr && std::strcmp(how, "pretake") == 0;

    g_test_take_held = pretake && !done;

    // DC_NETPLAY_TEST_HOST_MENU_AGAIN=1 (with =apartchooser): once that menu has gone on through the merge and closed, his Triangle opens the next, and 90 frames on
    // (its ring up, on page 0, the Items page) one Cross.
    static const bool  again = TestEnvOn("DC_NETPLAY_TEST_HOST_MENU_AGAIN");
    // (=buildoption: his own Circle 60 ticks into the lockstep closes the page: the Options screen reads his own pad (InputGetPad);
    // the menu's own close reads the routed pad (the row's DC_COOP_MENUPRESS))
    if (option && done) {
        COOP_LOCAL_FN(test) static int  circles = 0;
        const bool  in = g_link.up && !g_catch.active && g_test_lockstep_from >= 0;
        const auto  at = in ? g_link.tick - g_test_lockstep_from : -1;
        const bool  press = at >= 60 && at < 64;

        if (press) {
            InputPadState pad{};

            pad.connected = true;
            pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
            pad.buttons = kInputCircle;
            InputSetOverride(0, &pad);
            if (at == 60) {
                std::fprintf(stderr, "netplay: test: the host's own Circle %d at link tick %lld (town mode %d, menu page %d, options open %d step %d)\n", ++circles,
                             (long long) g_link.tick, (int) ::GameMode, EditMenuPage(), dc::options::g_screen.open ? 1 : 0, (int) dc::options::g_screen.step);
            }
        } else {
            InputSetOverride(0, nullptr);
        }
        return;
    }
    if (shut_mid && done) {
        COOP_LOCAL_FN(test) static int circles = 0;
        const bool mid = g_link.up && g_catch.active && SendsState() && g_snap.taken && ::GameMode == ED_MODE_GEORAMA_MENU;

        if (mid) {
            InputPadState pad{};

            pad.connected = true;
            pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
            if (circles++ % 8 < 4) {
                pad.buttons = kInputCircle;
            }
            if (circles == 1) {
                std::fprintf(stderr, "netplay: test: the host's Circle on his parts menu mid catch-up at link tick %lld\n", (long long) g_link.tick);
            }
            InputSetOverride(0, &pad);
        } else {
            InputSetOverride(0, nullptr);
        }
        return;
    }
    if (again && done) {
        COOP_LOCAL_FN(test) static int stage = 0;
        COOP_LOCAL_FN(test) static int frames = 0;
        const bool in = coop::PlayerInMenu(1);
        InputPadState pad{};

        pad.connected = true;
        pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
        if (stage == 0 && g_link.up && in) {
            stage = 1;
        } else if (stage == 1 && g_link.up && !in) {
            stage = 2;
        } else if (stage == 2 && in) {
            stage = 3;
        }
        if (stage == 2) {
            if (::GameMode == ED_MODE_WALK && pressed++ % 8 < 4) {
                pad.buttons |= kInputTriangle;
            }
            InputSetOverride(0, &pad);
        } else if (stage == 3) {
            if (++frames == 90) {
                std::printf("netplay: test: the first Cross of his next menu\n");
            }
            if (frames >= 90 && frames < 94) {
                pad.buttons |= kInputCross;
            }
            if (frames < 94) {
                InputSetOverride(0, &pad);
            } else {
                InputSetOverride(0, nullptr);
                stage = 4;
            }
        }
        return;
    }

    if (!on || done ||
        (apart     ? !CoopWorldsApart()
         : catchup ? !(g_link.up && g_catch.active && SendsState() && g_snap.taken)
         : pretake ? !(g_link.up && g_catch.active && SendsState() && g_snap.on && !g_snap.taken)
                   : g_link.up) ||
        g_state_load_pending) {
        return;
    }
    // (=pretake: done once his menu is open by any road (the take's turn to a local menu sets the world's mode back to play))
    if (pretake && coop::PlayerInMenu(1)) {
        InputSetOverride(0, nullptr);
        done = true;
        g_test_take_held = false;
        std::fprintf(stderr, "netplay: test: the host's menu is open before the take (link tick %lld, beside the world %d, mode %d)\n",
                     (long long) g_link.tick, BtGameModeFlag == BT_GAME_MODE_BATTLE_MENU ? 1 : 0, (int) mode);
        return;
    }

    const bool town = mode == GAME_MODE_EDIT && EdInteriorFlag == 0;
    const bool floor = mode == GAME_MODE_DUNGEON;

    const bool room = mode == GAME_MODE_EDIT && EdInteriorFlag != 0; // (coop-stage4 4c: x-town-stayermenu -Indoors)

    if (parts && town && (::GameMode == ED_MODE_GEORAMA || ::GameMode == ED_MODE_GEORAMA_MENU_INIT)) {
        InputPadState pad{};

        pad.connected = true;
        pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
        if (::GameMode == ED_MODE_GEORAMA && pressed++ % 8 < 4) {
            pad.buttons |= kInputTriangle;
        }
        InputSetOverride(0, &pad);
        return;
    }
    if (option && town && ::GameMode == ED_MODE_GEORAMA_MENU) {
        // (its page cursor on Option, the fifth of the six (EditMenuSelect's next[]), then its Cross; done once the page runs)
        InputPadState pad{};

        pad.connected = true;
        pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
        if (COOP_LOCAL_FN(test) static int said = -1; said != EditMenuPage()) {
            said = EditMenuPage();
            std::fprintf(stderr, "netplay: test: the host's Georama menu on page %d (cursor %d)\n", EditMenuPage(), EditMenuCursor());
        }
        if (EditMenuOnSelect()) {
            EditMenuSetCursor(4);
            if (pressed++ % 8 < 4) {
                pad.buttons |= kInputCross;
            }
        } else if (EditMenuOnOption() && dc::options::g_screen.open && dc::options::g_screen.step == OPTION_STEP_RUN) {
            InputSetOverride(0, nullptr);
            done = true;
            std::fprintf(stderr, "netplay: test: the host's Georama Option page is open (menu page %d)\n", EditMenuPage());
            return;
        }
        InputSetOverride(0, &pad);
        return;
    }
    if (build && town && ::GameMode == (parts ? ED_MODE_GEORAMA_MENU : ED_MODE_GEORAMA)) {
        InputSetOverride(0, nullptr);
        // (=partscatchup: its opening run first, 60 frames: till then the menu takes no Circle, and her catch-up is ~20 ticks)
        if (COOP_LOCAL_FN(test) static int settling = 0; shut_mid && ++settling < 60) {
            return;
        }
        done = true;
        std::fprintf(stderr, "netplay: test: the host's Georama is open (mode %d)\n", (int) mode);
        return;
    }

    if ((town && ::GameMode == ED_MODE_MENU) || (room && CoopTownRoomModeNow() == 7) || (floor && BtGameModeFlag == BT_GAME_MODE_BATTLE_MENU)) {
        if (BtlMenuReadEndFlag != 0 && page && BattleMenuFlag != BTLMENU_STATE_ITEM) {
            InputPadState pad{};

            pad.connected = true;
            pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
            if (BattleMenuFlag == BTLMENU_STATE_MAIN && pressed++ % 8 < 4) {
                pad.buttons |= kInputCross;
            }
            InputSetOverride(0, &pad);
            return;
        }
        if (BtlMenuReadEndFlag != 0 && chooser && !dc_coop_ring_chooser_up()) {
            InputPadState pad{};

            pad.connected = true;
            pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
            if (BattleMenuFlag == BTLMENU_STATE_MAIN && pressed++ % 8 < 4) {
                pad.buttons |= MenuSelect[1] == 5 ? kInputCross : kInputUp;
            }
            InputSetOverride(0, &pad);
            return;
        }
        if (BtlMenuReadEndFlag != 0) {
            InputSetOverride(0, nullptr);
            done = true;
            std::fprintf(stderr, "netplay: test: the host's menu is open (mode %d, task %#x, page state %d)\n", (int) mode, (unsigned) gameTask, (int) BattleMenuFlag);
        }
        return;
    }
    if (!(town && ::GameMode == ED_MODE_WALK) && !(room && CoopTownIndoorWalks()) && !(floor && CoopPlainPlay() && BtGameModeFlag == BT_GAME_MODE_PLAY)) {
        return;
    }

    InputPadState pad{};

    pad.connected = true;
    pad.left_x = pad.left_y = pad.right_x = pad.right_y = 0x80;
    if (pressed++ % 8 < 4) {
        pad.buttons |= build ? kInputSelect : kInputTriangle;
    }
    InputSetOverride(0, &pad);
}
} // namespace netplay_internal

void FreezeTest(std::int64_t tick) {
    static const char *const spec = TestEnv("DC_NETPLAY_TEST_FREEZE");
    COOP_LOCAL_FN(test) static bool              done = false;

    if (spec == nullptr || done) {
        return;
    }
    const bool busy = std::strncmp(spec, "busy:", 5) == 0;
    const bool command = std::strncmp(spec, "command:", 8) == 0;

    if (busy || command) {
        const char *const at = std::strchr(spec, '@'); // coop-silencehold: busy:MS@T: at link tick T (a link past its first seconds)

        if (command ? g_test_command_placed_tick != tick : !NetplayStateFileChecked() || (at != nullptr && tick < std::atoll(at + 1))) {
            return;
        }
        done = true;
        const int ms = std::atoi(spec + (busy ? 5 : 8));

        std::fprintf(stderr, busy ? "netplay: test: this copy (player %d) hangs its game %d ms at link tick %lld (its keepalive goes on)\n"
                                  : "netplay: test: this copy (player %d) freezes whole for %d ms at link tick %lld, its command just put on a frame\n",
                     g_link.player.n(), ms, (long long) tick);
        std::fflush(stderr);
        if (command) {
            g_test_frozen_until_ms = NowMs() + ms;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        std::fprintf(stderr, busy ? "netplay: test: this copy (player %d) hung %d ms: playing again\n" : "netplay: test: this copy (player %d) was frozen %d ms: playing again\n",
                     g_link.player.n(), ms);
        std::fflush(stderr);
        return;
    }
    // coop-joinhold: =joined:MS: frozen whole MS on the tick after a catch-up's lockstep began (a star joiner's first ticks, its body's load:
    // the host holds it from its first own tick)
    const bool joined = std::strncmp(spec, "joined:", 7) == 0;

    if (joined ? !(g_test_lockstep_from >= 0 && !g_catch.active && tick > g_test_lockstep_from)
               : (std::strncmp(spec, "synced:", 7) != 0 || !NetplayStateFileChecked())) {
        return;
    }
    done = true;

    const int ms = std::atoi(spec + 7);

    std::fprintf(stderr, "netplay: test: this copy (player %d) freezes whole for %d ms at link tick %lld (its game and its keepalive)\n", g_link.player.n(), ms,
                 (long long) tick);
    std::fflush(stderr);
    g_test_frozen_until_ms = NowMs() + ms;
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    std::fprintf(stderr, "netplay: test: this copy (player %d) was frozen %d ms: playing again\n", g_link.player.n(), ms);
    std::fflush(stderr);
}

// coop-splitscreen (DC_SPLIT_TEST_HANG's): this copy's keepalive says nothing for ms from now, as when the whole copy is frozen.
void NetplayTestFreezeKeepalive(int ms) {
    g_test_frozen_until_ms = NowMs() + ms;
}

std::int64_t NetplayTestPressClock() {
    return g_test_press_since;
}

// coop-resyncblack (tests): the press clock's epoch (a resync's or a catch-up's start, DC_COOP_DUNTEST_EACH_EPOCH)
int NetplayTestEpoch() {
    return g_test_epoch;
}

std::int64_t NetplayTestSixFrom() {
    return g_test_six_from;
}

std::int64_t NetplayTestStateSetFrom() {
    return g_test_state_set_from;
}

std::int64_t NetplayTestCopiesFrom(int n) {
    return n >= 1 && n <= coop::kMaxPlayers ? g_test_copies_from[n] : -1;
}

std::int64_t NetplayTestCopiesBack(int n) {
    return n >= 1 && n <= coop::kMaxPlayers ? g_test_copies_back[n] : -1;
}

std::int64_t NetplayTestLockstepFrom() {
    return g_test_lockstep_from;
}

bool NetplayTestShotPending() {
    return !g_test_shot.empty();
}

void NetplayTestShot(const char *path) {
    g_test_shot = path;
}

void NetplayTestSeriesMark() {
    if (g_test_series_mark < 0) {
        g_test_series_mark = g_test_series_frame;
        std::fprintf(stderr, "coop-test: series marked at frame %ld\n", g_test_series_mark);
    }
}

// coop-localfix: a test hook's frame to write (the next frame drawn).
void NetplayTestShotTo(const char *path) {
    g_test_shot = path;
}

// coop-drawtwice (tests): the lockstep checksum now, for the draw-twice self-test (coop_camera.cpp).
std::uint32_t NetplayTestChecksum() {
    return TripChecksum();
}

// coop-swapcombo part 4 (tests): this frame written to path once it ends, as DC_COOP_MENUSHOTS' are (NetplayTestShotAfterFrame).
void NetplayTestShotRequest(const char *path) {
    g_test_shot = path;
}

// coop-joinagain test hook (DC_NETPLAY_TEST_TURNS=hjh): players who take turns hosting: a letter for each of this copy's games, h it hosts
// (DC_TITLE_MP_TEST_HOST's way), j it joins (DC_NETPLAY_TEST_JOIN's); past the last letter, neither.
char NetplayTestTurn() {
    static const char *const turns = TestEnv("DC_NETPLAY_TEST_TURNS");

    return turns == nullptr ? '\0' : g_sessions_over < (int) std::strlen(turns) ? turns[g_sessions_over] : '-';
}
