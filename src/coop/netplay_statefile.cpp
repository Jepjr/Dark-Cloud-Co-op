// netplay_statefile.cpp: state files and serve jobs (tests start at a saved moment).
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"

namespace {

// coop-stateload (tests; Jep's "do both", 2026-10-28): state files, the catch-up's state set on disk, so a test starts at a
// place and moment without playing its way there.
//   DC_STATE_SAVE_AT=T:PATH  on the first quiet tick (SnapshotQuietTick) at T or later (the link's tick when linked, else
//                            the frame count), this copy's state set (SnapshotTakeBytes, packed) goes to PATH after a
//                            header line naming where it was taken and the game's checksum there.
//   DC_STATE_LOAD_AT=T:PATH  on the first frame at T or later in the header's place (PlaceNow: mode, map, floor,
//                            building; the test's --jump puts the copy there), PATH's state set is put back as a catch-up
//                            puts the host's (StateSetApplyCore, StateSetAfterApply). Both copies of a linked pair load it
//                            on one lockstep tick and go on alike. Logged with the checksum the file names and the one after.
// The header: "dcstate 1 tick T place <PlaceNow> sum XXXXXXXX bytes N\n", then N packed bytes.
struct StateFileSpec {
    std::int64_t at = -1;
    std::string  path;
    bool         done = false;
};

StateFileSpec ParseStateSpec(const char *env) {
    StateFileSpec spec;
    const char   *text = TestEnv(env);
    const char   *colon = text != nullptr ? std::strchr(text, ':') : nullptr;

    if (colon != nullptr) {
        spec.at = std::atoll(text);
        spec.path = colon + 1;
    }
    return spec;
}

std::int64_t StateTick() {
    return g_link.up ? g_link.tick : (std::int64_t) dc::app::GameFrameCount();
}

// coop-fixtures (tests): the checksum's parts as the last Checksum() left them, one line, so a state file's save and load
// can be compared part by part when the load does not give the saved checksum back (the town-both fixture, 2026-11-01).
void StatePartsLine(const char *what) {
    const Parts &p = g_parts;
    float        outdoors[3] = {0.0f, 0.0f, 0.0f};
    const bool   shown = mode == GAME_MODE_EDIT && coop::TownPartnerShown(outdoors, nullptr);

    std::fprintf(stderr,
                 "coop-state: %s parts: rand %08x task %d camera %.4f camera2 %.4f view %08x player (%.2f %.2f %.2f) partner (%.2f %.2f %.2f) "
                 "town (%.2f %.2f %.2f) town_modes %08x status %08x save %08x p2_bag %08x menus %08x floor %08x monsters %08x stages %08x %08x %08x "
                 "town_cam (%.1f %.1f %.1f / %.1f %.1f %.1f) partner_chara %d down %d choice %d town_partner %d (%.2f %.2f %.2f) party %d\n",
                 what, p.rand, p.task, p.camera, p.camera2, p.view, p.player[0], p.player[1], p.player[2], p.partner[0], p.partner[1], p.partner[2],
                 p.town[0], p.town[1], p.town[2], p.town_modes, p.status, p.save, p.p2_bag, p.menus, p.floor, p.monsters, p.stages[0], p.stages[1],
                 p.stages[2], p.town_cam[0], p.town_cam[1], p.town_cam[2], p.town_cam[3], p.town_cam[4], p.town_cam[5], p.partner_chara, p.partner_down,
                 p.partner_choice, shown ? 1 : 0, outdoors[0], outdoors[1], outdoors[2],
                 UserStatus != nullptr ? (int) UserStatus->party_size : -1); // (coop-fixtures: the party a recipe made, fixture-recipe-proof)
    // R3 S1 (r3-design.md 0R S-5): what each slot's sum reads (Checksum's per-slot loop), so a load's DIFFERENT names its slot and field
    char line[512];
    int  at = 0;

    for (int slot = 0; slot < coop::kMaxPlayers && at < (int) sizeof line - 80; slot++) {
        const coop::PlayerOwn &own = coop::g_own[slot];
        const coop::Partner   &body = coop::g_bodies[slot];
        int                    left = 0;

        for (const int l : body.down_left) {
            left = left * 31 + l;
        }
        at += std::snprintf(line + at, sizeof line - at, " p%d %08x (choice %d revive %d chara %d down %d left %08x)", slot + 1, p.slot_sums[slot], own.choice,
                            own.revive, body.loaded_chara, body.down, (unsigned) left);
    }
    std::fprintf(stderr, "coop-state: %s slots:%s\n", what, line);
}

// coop-twinfix (atlasync's leftover, 2026-11-01): a state file is the catch-up's state set on disk, so what the join's take
// copies into the set's own statics before it is taken goes with a file too: on a floor the partner body's motion clock and
// facing (PartnerMotionTake), else a fixture carried the body_kept of the copy's last join (or none: the partner's motion
// started again at every load, StateFileApply's PartnerSnapshotApplied). (coop-opt7 step 3: her Atla's presentation, which
// coop-atlasync carried here too, is her copy's engine now, never in the set.) DC_NETPLAY_MUTATE=file_motion_stale (twin): none.
void StateFileTakeParts() {
    std::fprintf(stderr, "coop-state: the file's take at tick %lld (mode %d)\n", (long long) StateTick(), (int) mode);
    // coop-fx51c (housecam, 2026-11-04: on the town-door fixture her eye jumped 749 in a frame through his house-exit merge): in a
    // town her place, camera and pause go with the state set as a merge's take has them. A file took none, so every town fixture's
    // load put her away ("it had none") and placed her again beside Toan, not where the file's copy had her. (Its twin,
    // DC_NETPLAY_MUTATE=file_town_unplaced, drops them at the load.) R2: the registry's takes, a file's (coop_state.hpp: the town's
    // parts in a town alone, the motion clock on a floor, a script's menu always).
    coop::state::BeforeTake(coop::state::TakeFor::File);
}

void StateFileSave(StateFileSpec &spec) {
    std::vector<unsigned char> raw, packed;
    std::string                why;
    char                       place[160];

    spec.done = true;
    PlaceNow(place, sizeof place);
    StateFileTakeParts();
    if (!SnapshotTakeBytes(raw, why, SnapExtras())) {
        std::fprintf(stderr, "coop-state: no state set to save (%s)\n", why.c_str());
        return;
    }
    SnapshotPack(raw, packed);
    // R1 (Jep 11-26): the file's checksums leave out what a link's copy set sums (the seats', the copyset's), as its load's do: a file
    // is made with one copy set and loaded into another link's (g_sum_without_seats, coop-six wave 2b).
    g_sum_without_seats = true;
    const std::uint32_t taken = Checksum();
    g_sum_without_seats = false;
    StatePartsLine("taken");
    // coop-fixtures (2026-11-01, town-both): the checksum the file names is this copy's after putting the state set it took
    // back on itself, as a loading copy will (StateSetApplyCore, StateSetAfterApply). The apply's after-steps redo what no
    // state set carries (in a town the partner's model is hidden until it is placed again), so a load is compared with a
    // load, not with the tick before one: the town partner part differed every time. The invariant: a file loaded anywhere
    // gives the checksum it gave on the copy that wrote it.
    std::uint32_t sum = taken;
    {
        std::string again_why;
        if (StateSetApplyCore(raw, again_why, nullptr, nullptr)) {
            StateSetAfterApply();
            g_sum_without_seats = true;
            sum = Checksum();
            g_sum_without_seats = false;
            StatePartsLine("saved");
        } else {
            std::fprintf(stderr, "coop-state: the taken state set did not go back on this copy (%s): the file names the taken checksum\n", again_why.c_str());
        }
    }
    std::ofstream       out(PathsFromUtf8(spec.path.c_str()), std::ios::binary);

    out << "dcstate 1 tick " << StateTick() << " place " << place << " sum " << std::hex << sum << " settings " << NetplaySettingsHash() << std::dec << " bytes "
        << packed.size() << "\n";
    out.write(reinterpret_cast<const char *>(packed.data()), (std::streamsize) packed.size());
    std::fprintf(stderr, "coop-state: taken checksum %08x, %08x once put back on this copy\n", taken, sum);
    std::fprintf(stderr, "coop-state: saved at tick %lld in %s: %zu bytes (%zu packed), checksum %08x, to %s%s\n", (long long) StateTick(), place,
                 raw.size(), packed.size(), sum, spec.path.c_str(), out.good() ? "" : " (WRITE FAILED)");
    GlobalsDumpAfterLoad(); // (a save counts as a load for the dump: the maker's frames past its save against a loader's past its load)
}

// The file's header and packed bytes, or false (said why).
bool          g_state_file_loaded = false; // coop-gatekey52: a state file was put back (NetplayStateFileLoaded)
COOP_LOCAL(g_state_file_loaded, "this copy's state-file loads (the fixtures' machinery)");
std::int64_t  g_state_file_tick = -1;      // coop-gatekey52: and the tick it was
COOP_LOCAL(g_state_file_tick, "this copy's state-file loads (the fixtures' machinery)");
int           g_state_file_loads = 0;      // coop-warmconvert (WS7 round 4): state files put back so far
COOP_LOCAL(g_state_file_loads, "this copy's state-file loads (the fixtures' machinery)");
int           g_state_file_loads_at_job = 0; // and how many before this job's (ServeResetForJob)
COOP_LOCAL(g_state_file_loads_at_job, "this copy's state-file loads (the fixtures' machinery)");
std::uint32_t g_state_read_settings = 0; // coop-fixtures: the settings hash the last read state file names (0: an older file)
COOP_LOCAL(g_state_read_settings, "this copy's state-file loads (the fixtures' machinery)");

bool StateFileRead(const std::string &path, std::string &place, std::uint32_t &sum, std::vector<unsigned char> &packed) {
    std::ifstream in(PathsFromUtf8(path.c_str()), std::ios::binary);
    std::string   line;

    if (!in || !std::getline(in, line)) {
        std::fprintf(stderr, "coop-state: cannot read %s\n", path.c_str());
        return false;
    }
    const auto at_place = line.find(" place "), at_sum = line.find(" sum "), at_bytes = line.find(" bytes ");

    if (line.rfind("dcstate 1 ", 0) != 0 || at_place == std::string::npos || at_sum == std::string::npos || at_bytes == std::string::npos) {
        std::fprintf(stderr, "coop-state: %s is not a state file\n", path.c_str());
        return false;
    }
    place = line.substr(at_place + 7, at_sum - at_place - 7);
    sum = (std::uint32_t) std::strtoul(line.c_str() + at_sum + 5, nullptr, 16);
    const auto at_settings = line.find(" settings ");
    g_state_read_settings = at_settings != std::string::npos ? (std::uint32_t) std::strtoul(line.c_str() + at_settings + 10, nullptr, 16) : 0u;
    packed.resize((std::size_t) std::strtoull(line.c_str() + at_bytes + 7, nullptr, 10));
    in.read(reinterpret_cast<char *>(packed.data()), (std::streamsize) packed.size());
    if ((std::size_t) in.gcount() != packed.size()) {
        std::fprintf(stderr, "coop-state: %s is short (%lld of %zu bytes)\n", path.c_str(), (long long) in.gcount(), packed.size());
        return false;
    }
    return true;
}

// coop-cand57 (x-arena-pins -Case moved, tests only): DC_STATE_EXIT_AFTER_LOAD=1 ends the copy straight after a state file's
// apply or refusal, before the world steps, so a row on the apply alone (its twin: arena_base_unchecked, the set loaded with
// its pointers into nothing) ends on its line, not on the crash a step would make.
static void StateFileExitAfterLoad() {
    if (TestEnvOn("DC_STATE_EXIT_AFTER_LOAD")) {
        std::fprintf(stderr, "coop-state: test: exit after the load (DC_STATE_EXIT_AFTER_LOAD)\n");
        std::fflush(nullptr);
        std::_Exit(0);
    }
}

// The state set of a read state file put back now, as a catch-up puts the host's (StateSetApplyCore, StateSetAfterApply),
// logged with the checksum before, after and the one the file names. coop-serve: also a job's fixture.
bool StateFileApply(const std::string &path, const char *place, const std::vector<unsigned char> &packed, std::uint32_t saved_sum) {
    std::vector<unsigned char> unpacked;
    std::string                why;
    std::size_t                regions = 0, bytes = 0;
    const auto                 start = std::chrono::steady_clock::now();
    g_sum_without_seats = true; // coop-six wave 2b
    const std::uint32_t        before = Checksum();
    g_sum_without_seats = false;

    if (!SnapshotUnpack(packed, unpacked)) {
        std::fprintf(stderr, "coop-state: %s did not unpack\n", path.c_str());
        return false;
    }
    g_state_file_applying = true; // coop-fx51c (the file_town_unplaced twin, StateSetApplyCore)
    const bool applied = StateSetApplyCore(unpacked, why, &regions, &bytes);

    g_state_file_applying = false;
    if (!applied) {
        std::fprintf(stderr, "coop-state: %s could not be applied (%s)\n", path.c_str(), why.c_str());
        StateFileExitAfterLoad();
        return false;
    }
    StateSetAfterApply();
    CoopWorldsStateFileLoaded(); // coop-fx51c: the floor it was saved on counts as started here too
    g_state_file_loaded = true;
    g_state_file_tick = StateTick();
    g_state_file_loads++;
    g_sum_without_seats = true; // coop-six wave 2b
    const std::uint32_t after = Checksum();
    g_sum_without_seats = false;
    StatePartsLine("loaded"); // (coop-fixtures: compared with the save's line when the sums differ)

    std::fprintf(stderr, "coop-state: loaded %s at tick %lld in %s: %zu regions, %zu bytes (%lld ms); checksum %08x before, %08x after, %08x saved: %s\n",
                 path.c_str(), (long long) StateTick(), place, regions, bytes,
                 (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(), before, after, saved_sum,
                 after == saved_sum ? "the same" : "DIFFERENT");
    if (after == saved_sum) {
        g_state_file_applied = g_link.tick; // coop-fx51a: DC_NETPLAY_SAVE_AT=loaded saves on the tick after it
    }
    // (coop-fx51a, b2: the floor counts as started here, as on the copy that saved it: a catch-up's checkpoint readiness,
    // StandsAtCheckpointStart, reads it; the load kept the jump's own, the loader against the maker)
    if (mode == GAME_MODE_DUNGEON) {
        g_floor_started = true;
    }
    coop::SeatMembersTick(); // coop-six5: a seat the state left without a member gets its test one now (the load's tick is one on all)
    // coop-meltdesync test hook (DC_NETPLAY_TEST_MELT_ON=1, every copy: the load's tick is one link tick on all): the bag's melt
    // timer started as a menu's close starts it (retail's ExitBattleMenu: Initialize), the state of any player who has shut a
    // dungeon menu once; the fixtures were made before any. w-world-split -MeltOn.
    if (TestEnvOn("DC_NETPLAY_TEST_MELT_ON")) {
        ItemVolumeStep.Initialize();
        std::fprintf(stderr, "netplay: test: the melt timer started at the load (tick %lld): %d %d %d\n", (long long) g_link.tick, (int) ItemVolumeStep.frame,
                     (int) ItemVolumeStep.pending_volume, (int) ItemVolumeStep.enabled);
    }
    GlobalsDumpAfterLoad();
    StateFileExitAfterLoad();
    return after == saved_sum;
}

// coop-serve (tests; Jep, 2026-10-31: "open 3-5 clients and iterate through 30-50 tests on each of them without having to
// close and open new clients"): DC_QA_SERVE=DIR keeps a copy running from test to test. Every 30 frames it looks for
// DIR/job-N.txt (N from 1), one item a line, the file complete once its last line is "end":
//   at T            the job starts at link tick T (the frame count when not linked); a linked pair's two copies get the
//                   same T from the harness, so both start, load and press on one lockstep tick
//   fixture PATH    a state file (DC_STATE_SAVE_AT's) put back at T; it must have been taken in the place the copy is in
//   input PATH      an --input script installed at T, its frames counted from T (NetplayTestInputFrame)
//   env NAME=VALUE  a test switch for this job (TestEnvSetJob), set at T before its fixture; cleared at its end. Only the
//                   switches that re-read per job (TestJobGeneration: the dungeon driver, the menu presses) take it mid-run
// At T it logs "qa-job: begin N" (then the load's coop-state line); once DIR/end-N.txt exists it logs "qa-job: end N",
// drops the job's input and looks for job N+1. DC_QA_STOP_FILE still ends the copy. Nothing here runs without the switch.
// That one job leaves nothing behind for the next is the serve-isolation row's to prove (a row cold and as a later job).
struct ServeJob {
    int          number = 0;
    std::int64_t at = -1;
    std::string  fixture, input;
    std::vector<std::pair<std::string, std::string>> env;
    bool         begun = false;
    bool         agreed = false; // coop-loadreds: a linked pair's job, begun on the tick both copies' reads agree on
    bool         end_seen = false;   // train53: its end file seen on this copy
    bool         end_agreed = false; // and said to the other copy: it ends on the tick both words agree on
    // coop-fx51a: a fixture taken in another place than this copy's, gone to first (ServeGoTo) and put back once there
    bool                       pending = false;
    std::string                pending_place;
    std::uint32_t              pending_sum = 0;
    std::vector<unsigned char> pending_packed;
};

// Job N's file, read once it is complete; false while it is missing or still being written.
bool ServeReadJob(const std::string &base, int number, ServeJob &job) {
    std::ifstream in(PathsFromUtf8((base + "job-" + std::to_string(number) + ".txt").c_str()));
    std::string   line;
    bool          complete = false;

    job = ServeJob{};
    while (in && std::getline(in, line)) {
        if (!line.empty() && line.back() == 13) {
            line.pop_back();
        }
        if (line == "end") {
            complete = true;
        } else if (line.rfind("at ", 0) == 0) {
            job.at = std::atoll(line.c_str() + 3);
        } else if (line.rfind("fixture ", 0) == 0) {
            job.fixture = line.substr(8);
        } else if (line.rfind("input ", 0) == 0) {
            job.input = line.substr(6);
        } else if (line.rfind("env ", 0) == 0 && line.find('=') != std::string::npos) {
            const std::size_t eq = line.find('=');
            job.env.emplace_back(line.substr(4, eq - 4), line.substr(eq + 1));
        }
    }
    job.number = complete ? number : 0;
    return complete;
}

// coop-fx51a (coordinator 2026-11-04: a warm pair on floor 2 or in town must take a dun1-f1 fixture next, as retail's own
// area change gets there): this copy leaves for a fixture's place as a resync leaves for the host's (LeaveForState): out
// of its mode on this tick, the lockstep held (load_hold) until it stands in the place, both copies of a pair alike. A
// dungeon floor goes the way a floor-start checkpoint's copy goes (NetplayGoToFloor: the entrance, then straight onto the
// floor), a town as a resync's town. False (said) for a place it has no way to: a building's interior, the title.
bool ServeGoTo(const std::string &place) {
    int at_mode = -1, map_no = -1, local = -1, floor = -1, interior = -1;

    if (std::sscanf(place.c_str(), "mode %d map %d (local %d, floor %d, interior %d)", &at_mode, &map_no, &local, &floor, &interior) != 5 ||
        interior != 0 || NetplayMutated("serve_no_goto")) {
        return false;
    }
    if (at_mode == GAME_MODE_DUNGEON && map_no >= 200 && map_no <= 206 && floor >= 0) {
        NetplayGoToFloor(map_no - 200, floor);
        g_link.resync_target = map_no;
    } else if (at_mode == GAME_MODE_EDIT && map_no >= 0 && map_no < 200) {
        NetplayGoToTown(map_no);
        g_link.resync_target = map_no;
    } else {
        return false;
    }
    g_link.load_hold = !NetplayMutated("no_load_hold");
    return true;
}

// The job's input script installed and counted from now (its fixture put back).
void ServeInstallInput(const ServeJob &job) {
    if (job.input.empty()) {
        return;
    }
    InputScript script;
    std::string error;

    if (!CoopInputScriptLoad(PathsFromUtf8(job.input.c_str()), script, error)) {
        std::fprintf(stderr, "qa-job: %d: bad input script: %s\n", job.number, error.c_str());
        return;
    }
    InputScriptInstall(std::move(script));
    // (counted from this frame, the load's: with ScriptInputFor (coop-loadcause) a job's presses land on the same ticks past
    // its load as a cold row's anchored at the load tick + 1: x-fixture-fidelity -Case dirty, a press at script frame 130 135
    // ticks past the load on both pairs)
    g_serve_input_base = (std::int64_t) dc::app::GameFrameCount();
}

// coop-warmreset (test-time plan WS7 step 1): just before a job's fixture goes back, on both copies of the pair on one tick: a new job
// generation (the per-job test counters, COOP_TEST_TRACE_RESET / COOP_TEST_JOB_RESET, start from here, not from the last job's end:
// the pair plays on idle between jobs) and every co-op module's state outside the state set as a fresh session has it
// (CoopResetForJob: before, only a resync reset it, so a job took the last one's wheels, monster targets, shot ring, door vote ...).
// What of it the state set holds the fixture then puts back, so the load's checksum is the saved one as before. Not on the
// serve_no_reload twin's later jobs (no fixture put back there).
void ServeResetForJob(const ServeJob &job) {
    TestJobBegin();
    CoopResetForJob();
    g_state_file_loads_at_job = g_state_file_loads; // (NetplayJobStateFileLoaded: from this job's own load on)
    if (!TestTraceKept()) {
        dc::render::Draw3DResetForJob(); // (the draw3d stale-block counts and their said lines: from none, as on a fresh copy)
        // coop-warmconvert (WS7 round 4): the frame series (DC_COOP_TEST_SHOT_SERIES, a job switch) counts from the job, its mark
        // from none: the job's fixture load (or a hook after it) marks it as a fresh copy's does
        g_test_series_count = 0;
        g_test_series_from = -1;
        g_test_series_mark = -1;
        g_test_series_moved = false;
        g_test_series_frame = 0;
    }
    std::fprintf(stderr, "qa-job: %d: reset for the job\n", job.number);
}

// After the fixture: what this job found outside the state set (warm-repeat-selftest compares it with the pair's first job's).
void ServeLeftoversLine(const ServeJob &job) {
    std::fprintf(stderr, "qa-job: %d leftovers: %s, draw3d stale %d rebuilt %d\n", job.number, CoopJobLeftovers().c_str(), dc::render::Draw3DStaleVisuals(), dc::render::Draw3DRebuiltVisuals());
}

// The job's start: its fixture put back (in its place, gone to first when it is another), its input script installed
// and counted from then.
void ServeBegin(ServeJob &job) {
    // coop-warmconvert (WS7 round 3): "NAME@1=value" / "NAME@2=value" is a switch of that player's copy alone (its name without the
    // suffix), as a cold row gives its two copies different env (the host's and the joiner's frame folder, a case on one side;
    // lib\Serve.ps1 Get-ServeJobLines). (No per-copy input script: a script's lines name their pad, "pad2", and each copy
    // plays its own player's, so one script serves both.) DC_NETPLAY_MUTATE=serve_env_both (warm-repeat-selftest -EnvBothTwin):
    // a @-switch set on both copies.
    for (const auto &kv : job.env) {
        const std::size_t at = kv.first.size() >= 3 ? kv.first.size() - 2 : std::string::npos;

        if (at != std::string::npos && kv.first[at] == '@' && (kv.first[at + 1] == '1' || kv.first[at + 1] == '2')) {
            if (kv.first[at + 1] - '0' == g_link.player.n() || NetplayMutated("serve_env_both")) {
                TestEnvSetJob(kv.first.substr(0, at).c_str(), kv.second.c_str());
            }
            continue;
        }
        TestEnvSetJob(kv.first.c_str(), kv.second.c_str());
    }
    std::fprintf(stderr, "qa-job: begin %d at tick %lld\n", job.number, (long long) StateTick());
    if (!job.fixture.empty()) {
        coop::FullMenuEndForJob(); // coop-fx51a: the last job's menu, if it left one open, before the fixture goes back
    }
    // (DC_NETPLAY_MUTATE=serve_no_reload, serve-isolation's twin: a later job's fixture is not put back, so what the jobs before it
    // left behind stays)
    if (!job.fixture.empty() && !(job.number > 1 && NetplayMutated("serve_no_reload"))) {
        std::string                fixture_place;
        std::uint32_t              sum = 0;
        std::vector<unsigned char> packed;
        char                       place[160];

        PlaceNow(place, sizeof place);
        if (!StateFileRead(job.fixture, fixture_place, sum, packed)) {
            std::fprintf(stderr, "qa-job: %d: its fixture could not be read\n", job.number);
        } else if (fixture_place != place) {
            // (coop-fx51a: to its place first, then put back there, ServeFrameStart; the input once it is)
            if (ServeGoTo(fixture_place)) {
                std::fprintf(stderr, "qa-job: %d: its fixture was taken in %s, this copy is in %s: going there first\n", job.number,
                             fixture_place.c_str(), place);
                job.pending = true;
                job.pending_place = fixture_place;
                job.pending_sum = sum;
                job.pending_packed = std::move(packed);
                return;
            }
            std::fprintf(stderr, "qa-job: %d: its fixture was taken in %s, this copy is in %s: not loaded\n", job.number, fixture_place.c_str(), place);
        } else {
            ServeResetForJob(job);
            StateFileApply(job.fixture, place, packed, sum);
            ServeLeftoversLine(job);
        }
    }
    ServeInstallInput(job);
}

// coop-fx51a: a job gone to its fixture's place first puts it back on the first frame there, once the lockstep goes on
// again (load_hold lifted, no catch-up), both copies of a pair on one tick; then its input script. True while it waits.
bool ServePendingLoad(ServeJob &job) {
    if (!job.pending) {
        return false;
    }
    char place[160];

    PlaceNow(place, sizeof place);
    if (job.pending_place != place || g_link.load_hold || g_catch.active || g_link.restart_map >= 0) {
        return true;
    }
    job.pending = false;
    std::fprintf(stderr, "qa-job: %d: in its fixture's place at tick %lld: putting it back\n", job.number, (long long) StateTick());
    ServeResetForJob(job);
    StateFileApply(job.fixture, place, job.pending_packed, job.pending_sum);
    ServeLeftoversLine(job);
    job.pending_packed.clear();
    ServeInstallInput(job);
    return false;
}
// coop-loadreds (test-time plan WS5, 2026-11-06: train 52's warm-repeat-selftest red under load): a linked pair's copies each
// read a job file on their own frames, so with the harness's "at" the begin was each copy's own call: copy B read job 1 at
// tick 240 and began it there, copy A read it at 241 and refused it, and the pair was parted for good (B in job 1, A on to
// job 2, OUT OF SYNC from job 2's fixture on). A busy PC moves the reads apart; no "at" the harness picks can rule it out.
// So a linked pair agrees on the begin through the lockstep itself: a copy that has read job N says so as a command
// (kCmdServe, c = N), and the tick both copies' words are applied on (alike on both: the lockstep applies every command on
// its frame's tick) gives the begin: the next tick or the job's at, the later; no copy of a pair refuses a job. A copy alone
// keeps the at and its refusal. DC_NETPLAY_MUTATE=serve_no_agree (twin): each copy of a pair by the at alone, as before.
// train53 (2026-11-07): the end too. Each copy saw its job's end file on its own frame, so the end's switches and input went
// a tick or a few apart (end 2 at tick 640 on A, 639 on B); a job left mid-play (a twin's: x-gate-flow's gatekeyno lock never
// opened, x-his-chest's chestpausep1) parted the pair 20-60 ticks later and its resync landed in the next job (warm-repeat
// -selftest-mutations-keys/misc red in the candidate's warm run). A copy that sees the end file says so (kCmdServe, c = N with
// kServeEndBit); both end on the tick after both words. DC_NETPLAY_MUTATE=serve_end_own (warm-repeat-selftest -EndOwnTwin):
// each copy on its own look, as before.
constexpr std::uint32_t kServeEndBit = 0x40000000u;

struct ServeAgree {
    std::uint32_t ready[3] = {0, 0, 0};     // the job each player's copy last said it read
    std::uint32_t number = 0;               // the job both have read
    std::int64_t  from = -1;                // its first tick
    std::uint32_t end_ready[3] = {0, 0, 0}; // the job each player's copy last said it saw end
    std::uint32_t end_number = 0;           // the job both have seen end
    std::int64_t  end_from = -1;            // the tick it ends on
};
ServeAgree g_serve_agree;
COOP_LOCAL(g_serve_agree, "this copy's state-file loads (the fixtures' machinery)");

void ApplyServeRead(int player, const NetCommand &command, std::int64_t tick) {
    // sixlint: the serve harness's pair (a test pair of copies)
    if (player < 1 || player > 2) {
        return;
    }
    if ((command.c & kServeEndBit) != 0) {
        const std::uint32_t number = command.c & ~kServeEndBit;

        g_serve_agree.end_ready[player] = number;
        if (g_serve_agree.end_ready[1] == number && g_serve_agree.end_ready[2] == number && g_serve_agree.end_number != number) {
            g_serve_agree.end_number = number;
            g_serve_agree.end_from = tick + 1;
            std::fprintf(stderr, "qa-job: end %u agreed at tick %lld: both copies have seen it\n", (unsigned) number, (long long) tick);
        }
        return;
    }
    g_serve_agree.ready[player] = command.c;
    if (g_serve_agree.ready[1] == command.c && g_serve_agree.ready[2] == command.c && g_serve_agree.number != command.c) {
        g_serve_agree.number = command.c;
        g_serve_agree.from = tick + 1;
        std::fprintf(stderr, "qa-job: %u agreed at tick %lld: both copies have read it\n", (unsigned) command.c, (long long) tick);
    }
}
} // namespace
namespace netplay_internal {

void ServeFrameStart() {
    static const char *const dir = TestEnv("DC_QA_SERVE");
    COOP_LOCAL_FN(test) static int               next = 1, every = 0;
    COOP_LOCAL_FN(test) static ServeJob          job;

    if (dir == nullptr) {
        return;
    }
    // (from the first frame: the other copy's word may be applied here before this copy has read the job, and a word with no
    // handler is lost, the pair then waiting on it for good)
    NetplaySetCommandHandler(kCmdServe, ApplyServeRead);
    const std::string base = std::string(dir) + "/";

    // coop-fx51a: the job's begin is looked for every frame, on its link tick (both copies of a pair the same tick: the
    // lockstep holds them alike, as it holds the load and the catch-up below); only the files are polled every 30 frames.
    // A job a copy reads after its at has passed is refused, said, not begun late: one copy of a pair beginning on a later
    // tick than the other parts them (x-fixture-fidelity: "read 2 (at 1050)", begun at 1079). The harness gives it a later at.
    // coop-fx51a (coordinator 2026-11-05: the harness picks a job's at from the tick the copies stand on now, with no
    // waiting on logs): a running copy writes the link tick it stands on (idle or in a job: a job's end is looked for every 30 frames, so the next job's at must come from now) to DIR/tick-p<player>.txt every kTickFileFrames
    // frames, and looks for the next job file every frame, so a job's read takes one frame, its at the file's tick plus
    // the two windows (lib\Serve.ps1 Get-ServeJobAt). DC_NETPLAY_MUTATE=serve_no_tickfile: no file (the harness then
    // falls back to the logs' pace).
    constexpr int kTickFileFrames = 10;
    COOP_LOCAL_FN(test) static int    tick_every = 0;

    if (++tick_every >= kTickFileFrames && !NetplayMutated("serve_no_tickfile")) {
        tick_every = 0;
        std::ofstream tick_file(PathsFromUtf8((base + "tick-p" + std::to_string(g_link.player.n()) + ".txt").c_str()), std::ios::trunc);
        // (with the wall clock's milliseconds it was written at and this copy's pace over the last second, so the harness
        // carries the tick forward by the file's age: a copy unpaced runs some 400 ticks a second)
        COOP_LOCAL_FN(test) static std::int64_t pace_tick = -1;
        COOP_LOCAL_FN(test) static auto         pace_at = std::chrono::steady_clock::now();
        COOP_LOCAL_FN(test) static double       pace = 0.0;
        const auto          now = std::chrono::steady_clock::now();
        const double        span = std::chrono::duration<double>(now - pace_at).count();

        if (pace_tick < 0 || span >= 1.0) {
            if (pace_tick >= 0 && span > 0.0) {
                pace = (double) (StateTick() - pace_tick) / span;
            }
            pace_tick = StateTick();
            pace_at = now;
        }
        const long long wall_ms = (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();

        tick_file << "tick " << StateTick() << " next " << next << " every " << kTickFileFrames << " ms " << wall_ms << " pace " << (long long) pace << "\n";
    }
    if (job.number == 0) {
        if (!ServeReadJob(base, next, job)) {
            return;
        }
        std::fprintf(stderr, "qa-job: read %d (at %lld)\n", job.number, (long long) job.at);
        if (g_link.up && !NetplayMutated("serve_no_agree")) {
            NetCommand command;

            command.kind = kCmdServe;
            command.c = (std::uint32_t) job.number;
            job.agreed = true;
            std::fprintf(stderr, "qa-job: %d read at tick %lld%s: the pair agrees on its begin\n", job.number, (long long) StateTick(),
                         StateTick() > job.at ? ", past its at" : "");
            NetplayQueueCommand(command);
        } else if (StateTick() > job.at) { // (a copy alone; serve_late_begin, its twin, went with coop-loadreds)
            std::fprintf(stderr, "qa-job: refused %d: read at tick %lld, past its at %lld\n", job.number, (long long) StateTick(), (long long) job.at);
            next = job.number + 1;
            job = ServeJob{};
            return;
        }
    }
    if (ServePendingLoad(job)) {
        return;
    }
    if (!job.begun) {
        // (not while a resync's load or a catch-up is under way, as a state file's load; a pair's job once both have read it)
        // (agreed past its at: the at's place against the checksum ticks kept, the next such tick, as x-fixture-fidelity
        // phases a job's load on the fresh pair's)
        if (job.agreed) {
            if (g_serve_agree.number != (std::uint32_t) job.number) {
                return;
            }
            const std::int64_t from = g_serve_agree.from;
            const std::int64_t begin = from <= job.at ? job.at : job.at + (from - job.at + kChecksumTicks - 1) / kChecksumTicks * kChecksumTicks;

            if (StateTick() < begin) {
                return;
            }
        }
        if (StateTick() < job.at || g_link.load_hold || g_catch.active) {
            return;
        }
        job.begun = true;
        ServeBegin(job);
        return;
    }
    // coop-warmconvert (test-time plan WS7 step 3, 2026-11-06: a job's end took up to 30 frames to be seen, 1.2 s on a pair
    // running 25 ticks a second, every row): looked for every frame, as the next job is. DC_NETPLAY_MUTATE=serve_end_poll30,
    // warm-repeat-selftest~endpoll's twin: every 30 frames, as before.
    static const int end_every = NetplayMutated("serve_end_poll30") ? 30 : 1;

    if (!job.end_seen) {
        if (++every < end_every) {
            return;
        }
        every = 0;
        if (!std::ifstream(PathsFromUtf8((base + "end-" + std::to_string(job.number) + ".txt").c_str())).good()) {
            return;
        }
        job.end_seen = true;
        if (job.agreed && g_link.up && !NetplayMutated("serve_end_own")) {
            NetCommand command;

            command.kind = kCmdServe;
            command.c = (std::uint32_t) job.number | kServeEndBit;
            job.end_agreed = true;
            std::fprintf(stderr, "qa-job: %d end seen at tick %lld: the pair agrees on its end\n", job.number, (long long) StateTick());
            NetplayQueueCommand(command);
        }
    }
    if (job.end_agreed && (g_serve_agree.end_number != (std::uint32_t) job.number || StateTick() < g_serve_agree.end_from)) {
        return;
    }
    {
        std::fprintf(stderr, "qa-job: end %d at tick %lld (its file looked for every %d frames)\n", job.number, (long long) StateTick(), end_every);
        if (g_serve_input_base >= 0) {
            InputScriptInstall(InputScript{}); // (the pads back to the copy's own)
            CoopInputAnchorsInstall({});
            g_serve_input_base = -1;
        }
        TestEnvClearJob();
        std::fflush(stderr);
        std::fflush(stdout);
        next = job.number + 1;
        job = ServeJob{};
    }
}

bool StateFileLoadPending() {
    return g_state_load_pending;
}

bool dc_coop_ring_chooser_up() {
    return dc::battlemenu::BattleMenuQuitConfirmActive();
}

void StateFileFrameStart() {
    TestHostMenuFrame();
    COOP_LOCAL_FN(test) static StateFileSpec save = ParseStateSpec("DC_STATE_SAVE_AT");
    COOP_LOCAL_FN(test) static StateFileSpec load = ParseStateSpec("DC_STATE_LOAD_AT");
    g_state_load_pending = load.at >= 0 && !load.done;
    COOP_LOCAL_FN(test) static std::string   load_place;
    COOP_LOCAL_FN(test) static std::uint32_t load_sum = 0;
    COOP_LOCAL_FN(test) static std::vector<unsigned char> load_packed;
    COOP_LOCAL_FN(test) static bool          load_read = false;

    static const bool    present_test = TestEnv("DC_COOP_TEST_PRESENT_RELOAD") != nullptr; // coop-opt7 (x-opener-local -Case reload)
    COOP_LOCAL_FN(test) static std::vector<unsigned char> mid_packed;
    COOP_LOCAL_FN(test) static std::uint32_t mid_sum = 0;

    if (save.at >= 0 && !save.done && StateTick() >= save.at && SnapshotQuietTick()) {
        StateFileSave(save);
    }
    // coop-opt7 (tests, DC_COOP_TEST_PRESENT_RELOAD; coop_opener.cpp PresentTestStateDue; coop-atlasync's hook before it): the
    // state set taken to memory midway through a presentation, and loaded again later in it (the one taken midway, else
    // DC_STATE_LOAD_AT's file), on the frame after the tick that asked: alike on both copies of a linked pair.
    if (const int due = present_test ? coop::PresentTestStateDue() : 0; due == 1) {
        std::vector<unsigned char> raw;
        std::string                why;

        StateFileTakeParts();
        if (SnapshotTakeBytes(raw, why, SnapExtras())) {
            SnapshotPack(raw, mid_packed);
            mid_sum = Checksum();
            std::fprintf(stderr, "coop-state: test: the state set taken midway through her Atla at tick %lld, checksum %08x\n", (long long) StateTick(), mid_sum);
        } else {
            std::fprintf(stderr, "coop-state: test: no state set midway through her Atla (%s)\n", why.c_str());
        }
    } else if (due == 2) {
        char place[160];

        PlaceNow(place, sizeof place);
        std::fprintf(stderr, "coop-state: test: loading again as her Atla's name waits (%s)\n", mid_packed.empty() ? "the file's" : "the one taken midway");
        StateFileApply(mid_packed.empty() ? load.path : std::string("her Atla midway"), place, mid_packed.empty() ? load_packed : mid_packed,
                       mid_packed.empty() ? load_sum : mid_sum);
    }
    if (load.at < 0 || load.done) {
        return;
    }
    if (!load_read) {
        load_read = true;
        if (!StateFileRead(load.path, load_place, load_sum, load_packed)) {
            load.done = true;
            return;
        }
        std::fprintf(stderr, "coop-state: %s: %zu packed bytes taken in %s, checksum %08x\n", load.path.c_str(), load_packed.size(), load_place.c_str(), load_sum);
    }
    char place[160];

    PlaceNow(place, sizeof place);
    // (not on a quiet tick: the whole state set, its scene's VM too, goes over whatever runs, as a catch-up's on landing;
    // not while a resync's load or a catch-up is under way: a link's resync loads the place again, undoing a load before it)
    if (StateTick() < load.at || load_place != place || g_link.load_hold || g_catch.active) {
        return;
    }
    load.done = true;
    // (the shared settings, config.json's and the launcher's switches (NetplaySettingsHash), are in the checksum and carried
    // by a resync, not in the state set: a copy whose settings differ from the maker's cannot give the saved checksum back)
    if (g_state_read_settings != 0) {
        std::fprintf(stderr, "coop-state: settings here %08x, the file's %08x: %s\n", NetplaySettingsHash(), g_state_read_settings,
                     NetplaySettingsHash() == g_state_read_settings ? "alike" : "DIFFERENT");
    }
    const bool loaded = StateFileApply(load.path, place, load_packed, load_sum);
    coop::StandInRegrantAfterLoad(); // coop-fx51b (tests: DC_COOP_TEST_STANDIN_REGRANT)
    // coop-quitcrash (x-fixture-join: a host alone on a fixture, a joiner after it): the loaded state is this host's
    // checkpoint, as a floor's start is (NetplayFloorStarted), so a join catches up to it by snapshot instead of the
    // reloading resync a host with no checkpoint gives.
    // (a place checkpoint on its floor, recording from here at once, as a merge's own place checkpoint does: the floor-start
    // kind waits for the floor's start, long past, and the host kept the joiner waiting "the checkpoint's place is still
    // loading")
    // coop-fx51b (p-p2-absent-town, n-join-partner: a town host alone on a fixture): in a town too, a place checkpoint as
    // a town's own is (CheckpointHere's town case: no floor).
    const bool town_alone = mode == GAME_MODE_EDIT;
    if (!g_link.up && CatchupArmed() && ((mode == GAME_MODE_DUNGEON && UserStatus != nullptr) || town_alone)) {
        Checkpoint(town_alone ? -1 : UserStatus->cur_floor, false, true);
        if (g_solo.due) {
            g_solo.on = true;
            g_link.tick = 0;
            LinkPadsRest(false);
            if (town_alone) {
                std::fprintf(stderr, "coop-state: this host alone: the loaded state is its checkpoint (town %d), a join catches up to it\n", (int) MapNo);
            } else {
                std::fprintf(stderr, "coop-state: this host alone: the loaded state is its checkpoint (floor %d), a join catches up to it\n", (int) UserStatus->cur_floor + 1);
            }
        }
    }
    // coop-fx51e (v-floor-title on a fixture): DC_FLOOR_TITLE_ON=loaded starts the floor's title on the load, as the floor's
    // own script starts it on arrival (FloorTitleOn, btsysscript's), and marks the frame series there.
    if (static const char *const title_on = TestEnv("DC_FLOOR_TITLE_ON"); loaded && title_on != nullptr && std::strcmp(title_on, "loaded") == 0) {
        FloorTitleOn();
        NetplayTestSeriesMark();
        std::fprintf(stderr, "floor-title: test: started on the fixture's load\n");
    }
    // coop-pt1111h (x-floor-join-late -Zone): DC_COOP_TEST_LIMIT_ZONE_LOADED=Z puts the loaded floor in limited zone Z and raises its
    // message (CDngMessageMan::LimmitZone, as the floor's start does), on the load itself: in the state a join's snapshot takes
    // (coop_combat's DC_COOP_TEST_LIMIT_ZONE waits for the partner's step, which a host alone only has once linked).
    if (static const int zone = TestEnvInt("DC_COOP_TEST_LIMIT_ZONE_LOADED", -1); g_state_file_loaded && zone >= 0 && UserStatus != nullptr) {
        UserStatus->res_limit_zone_current = zone;
        DngMessMan.LimmitZone(); // present: everyone's (the floor's own rule message, as its start raises it: FloorRuleMessage, owner 0)
        std::fprintf(stderr, "coop-test: limited zone %d: the dungeon's message %d raised (timer %d) on the load, link tick %lld\n", zone,
                     (int) DngMessMan.message, (int) DngMessMan.timer, (long long) g_link.tick);
    }
    if (!TestEnvIs("DC_COOP_TEST_PRESENT_RELOAD", "file")) { // coop-tripwires3: that test loads the file again later
        load_packed.clear();
        load_packed.shrink_to_fit();
    }
}
} // namespace netplay_internal

bool NetplayStateFileLoaded() { return g_state_file_loaded; }

bool NetplayJobStateFileLoaded() { return g_state_file_loads > g_state_file_loads_at_job; }

bool NetplayStateFileApplying() { return g_state_file_applying; }

bool NetplayStateFileChecked() {
    return g_state_file_loaded && NetplayLinkTick() > (g_state_file_tick / kChecksumTicks + 1) * kChecksumTicks;
}
