// netplay_catchup.cpp: catch-up and replay: the recording, checkpoints, the solo play, the lockstep's start and the catch ticks.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"
#include "coop/coop_duntest.hpp" // coop-duntestonce
#include "coop/coop_items.hpp"   // coop-arrivaldesync: ItemsJoinTake

namespace netplay_internal {

bool Catchup() {
    return NetplayCatchupSetting() && SendsState(); // coop-localfix2: the merge's source (the host but for a stayer's merge)
}
} // namespace netplay_internal
namespace {

// DC_NETPLAY_RECORD=<file> (tests): the checkpoint, the pads and the checksums so far, rewritten each second.
void WriteRecording() {
    static const char *path = TestEnv("DC_NETPLAY_RECORD");

    if (path == nullptr || g_solo.replay) {
        return;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    auto          put = [&](const void *data, std::size_t size) { out.write((const char *) data, (std::streamsize) size); };
    std::uint32_t sizes[3] = {(std::uint32_t) g_solo.checkpoint.size(), (std::uint32_t) g_solo.pads.size(), (std::uint32_t) g_solo.sums.size()};

    put(sizes, sizeof sizes);
    put(g_solo.checkpoint.data(), g_solo.checkpoint.size());
    put(g_solo.pads.data(), g_solo.pads.size() * sizeof(InputPadState));
    put(g_solo.sum_ticks.data(), g_solo.sums.size() * sizeof(std::int64_t));
    put(g_solo.sums.data(), g_solo.sums.size() * sizeof(std::uint32_t));
}

bool ReadRecording(const char *path) {
    std::ifstream in(path, std::ios::binary);
    auto          get = [&](void *data, std::size_t size) { return (bool) in.read((char *) data, (std::streamsize) size); };
    std::uint32_t sizes[3] = {};

    if (!get(sizes, sizeof sizes) || sizes[0] == 0) {
        return false;
    }

    g_solo.checkpoint.resize(sizes[0]);
    g_solo.pads.resize(sizes[1]);
    g_solo.sum_ticks.resize(sizes[2]);
    g_solo.sums.resize(sizes[2]);
    return get(g_solo.checkpoint.data(), sizes[0]) && get(g_solo.pads.data(), sizes[1] * sizeof(InputPadState)) &&
           get(g_solo.sum_ticks.data(), sizes[2] * sizeof(std::int64_t)) && get(g_solo.sums.data(), sizes[2] * sizeof(std::uint32_t));
}
} // namespace
namespace netplay_internal {

// The host alone, armed for Option B: not linked, listening, not a replaying copy.
// Before the link starts (the title, the opening) the host is the copy set as player 1: its arrival in its first town or
// dungeon from the title (Continue, a New Game's opening) is its first checkpoint, so a join soon after needs no reload.
bool CatchupArmed() {
    static const bool replaying = TestEnv("DC_NETPLAY_REPLAY") != nullptr;
    const bool        on = dc::platform::ConfigGet().netplay_catchup || TestEnvOn("DC_NETPLAY_CATCHUP");

    if (!g_link.started) {
        return on && !replaying && Settings().netplay == 1 && !NetplayMutated("no_first_checkpoint");
    }

    // coop-snapshot: a copy just gone apart (coop-worlds: it took a floor's gate alone) is not listening again until its
    // new place, yet the floor it lands on must be a checkpoint, so player 2 can join him there (the parked
    // coop-dungeonp2-follow found this). DC_NETPLAY_MUTATE=no_apart_checkpoint (twin) keeps the old rule.
    const bool apart = CoopWorldsPairApart() && !NetplayMutated("no_apart_checkpoint");

    return Catchup() && !replaying && !g_link.up && (g_link.listening || apart) && !g_link.dead;
}

// The host, as one of its modes ends for a town or a dungeon on its own (NetplayModeEnded): its state now and where the
// mode was going is the checkpoint, which it takes itself as well (the resets a copy taking it gets), all inside the
// loading screen the change of place shows anyway. Recording starts over from the first tick in the new place.
// coop-snapshot: floor >= 0 is the floor-start checkpoint, taken as a floor's "go dungeon" puts the party on floor
// `floor` of the dungeon it is in (NetplayFloorStarted): the state now, going to this dungeon's entrance (leave_map) and
// from there straight onto the floor (ResyncHeader::floor, GameTakeJumpFloor). The mode goes on, so the self-take keeps
// the main loop's map numbers as they are. Recording starts over from the floor's first tick.
// coop-housemerge: a building's interior set up on this copy (NetplayInteriorStarted), not yet taken as a catch-up's tick 0:
// the host as it took its building-start checkpoint, a joiner as it took that checkpoint's state again inside.
bool g_building_started = false;
COOP_LOCAL(g_building_started, "the catch-up's machinery: this copy is where the catch-up's tick 0 is (a building)");

// coop-housemerge: building is the building-start checkpoint, taken as the host alone inside a town's building has its
// interior set up (NetplayInteriorStarted): the state now, going to this town (leave_map, no event) and from there in by
// the door it took (ResyncHeader::building). The mode goes on, as for a floor's.
// coop-bldgsnap: place is a place checkpoint, taken as a link starts in a town or a building with no recording on this
// copy (PlaceCheckpoint): where the host stands now (the town, and the building it is in if any), for the joiner to land
// in before the host's state set goes over hers. No self-take (the snapshot carries the state; the host plays on as it is).
void Checkpoint(int floor, bool building, bool place) {
    // Where the mode is going: NextMapNo, or for the title's Continue (which sets the town's mode itself) the town.
    int next = floor >= 0 ? (mode == GAME_MODE_DUNGEON && selectMapNo >= 0 && selectMapNo <= 6 ? selectMapNo + 200 : -1)
               : building || place ? (mode == GAME_MODE_EDIT && MapNo >= 0 && MapNo < 200 ? MapNo : -1)
               : NextMapNo >= 0 ? NextMapNo : mode == GAME_MODE_EDIT && MapNo >= 0 && MapNo < 200 ? MapNo : -1;
    const bool goes_on = floor >= 0 || building || place; // the mode plays on: the self-take keeps the main loop's map numbers
    const auto took_from = std::chrono::steady_clock::now(); // coop-resyncblack: what a place checkpoint holds the game thread

    if (next < 0 || next >= 300) {
        return;
    }

    std::vector<unsigned char> state = TakeState(false); // coop-mergestand: no stands in a checkpoint
    ResyncHeader               header;

    std::memcpy(&header, state.data(), sizeof header);
    header.has_next = 1;
    header.next_map_no = goes_on ? next : NextMapNo;
    header.start_event_no = goes_on ? -1 : StartEventNo;
    header.next_mode = mode;
    header.old_map_no = OldMapNo;
    header.leave_map = next;
    header.floor = floor;
    header.floor_rand = floor >= 0 ? g_floor_build_rand : header.rand; // (coop-stalestart: a mode end's, the next place's load's; tick 0 then puts its own in rand)

    if (building || (place && EdInteriorFlag != 0)) {
        header.building = CoopWorldsInteriorId(EdInteriorName);
        std::snprintf(header.building_name, sizeof header.building_name, "%s", EdInteriorName);
        header.building_entrance = EdInteriorPartsNo;
        header.building_jump = EdInteriorJumpID;
        header.building_start_event = EdInteriorStartEvent;
        header.building_time = NowTime;
    }
    std::memcpy(state.data(), &header, sizeof header);
    // coop-fishjoin (a lobby join with no snapshot, OUT OF SYNC at its first compare on 'fish pools': the seats' names the host's
    // slot file gave at its load, empty on hers): a joiner replaying from this checkpoint kept her own carried parts (each checked
    // part the save does not hold), as no resync would: they go with it, as with a resync's state and the preload's (CarriedTake),
    // put on the joiner as she leaves for it (CatchJoinTick). A place checkpoint's join goes by the state set.
    // DC_NETPLAY_MUTATE=checkpoint_uncarried (twin): none, as before.
    if (!place && !NetplayMutated("checkpoint_uncarried")) {
        CarriedTake(state);
    }

    if (!place && !NetplayMutated("own_checkpoint")) {
        const int next_map_no = NextMapNo, start_event_no = StartEventNo, old_map_no = OldMapNo, at_mode = mode;

        TakeState(state, true);

        if (goes_on) {
            // The floor (the building) plays on: the jump a copy taking the state makes is not this copy's.
            NextMapNo = next_map_no;
            StartEventNo = start_event_no;
            OldMapNo = old_map_no;
            mode = at_mode;
            g_link.restart_floor = -1;
        }
    }

    g_solo = Solo{};
    g_solo.checkpoint = std::move(state);
    g_solo.due = true;
    g_solo.place = place;

    if (place) {
        std::fprintf(stderr, "catchup: place checkpoint in map %d%s%s (no recording: the join goes by snapshot from here, %zu bytes)\n", (int) header.map_no,
                     header.building > 0 ? ", inside building " : "", header.building > 0 ? header.building_name : "", g_solo.checkpoint.size());
        std::fprintf(stderr, "catchup: the place checkpoint held the game thread %.0f ms\n",
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - took_from).count());
    } else if (floor >= 0) {
        std::fprintf(stderr, "catchup: checkpoint at the start of floor %d in map %d (for map %d, %zu bytes)\n", floor + 1, (int) header.map_no,
                     (int) header.leave_map, g_solo.checkpoint.size());
    } else if (building) {
        g_building_started = true; // this copy is where the catch-up's tick 0 is
        std::fprintf(stderr, "catchup: checkpoint at the start of building %s in map %d (entrance %d, jump %d, event %d, %zu bytes)\n",
                     header.building_name, (int) header.map_no, (int) header.building_entrance, (int) header.building_jump,
                     (int) header.building_start_event, g_solo.checkpoint.size());
    } else {
        std::fprintf(stderr, "catchup: checkpoint as map %d ends, for map %d (event %d, %zu bytes)\n", (int) header.map_no, (int) header.leave_map,
                     (int) header.start_event_no, g_solo.checkpoint.size());
    }
}

// coop-snapshot: the floor the checkpoint was taken at the start of (ResyncHeader::floor), -1 for a mode end's.
int CheckpointFloor(const std::vector<unsigned char> &state) {
    ResyncHeader header;

    if (state.size() < sizeof header) {
        return -1;
    }

    std::memcpy(&header, state.data(), sizeof header);
    return header.floor;
}
} // namespace netplay_internal
namespace {

// coop-floorsnap: the random state the checkpoint's floor was built from (ResyncHeader::floor_rand), 0 for none.
std::uint32_t CheckpointFloorRand(const std::vector<unsigned char> &state) {
    ResyncHeader header;

    if (state.size() < sizeof header) {
        return 0;
    }

    std::memcpy(&header, state.data(), sizeof header);
    return header.floor_rand;
}
} // namespace
namespace netplay_internal {

// coop-housemerge: the building (its InteriorId) a building-start checkpoint was taken in, 0 for any other.
int CheckpointBuilding(const std::vector<unsigned char> &state) {
    ResyncHeader header;

    if (state.size() < sizeof header) {
        return 0;
    }

    std::memcpy(&header, state.data(), sizeof header);
    return header.building;
}

// coop-snapshot: a floor started on this copy ("go dungeon": the party is on the floor, under control), not yet taken as
// a catch-up's tick 0.
bool g_floor_started;
COOP_LOCAL(g_floor_started, "the catch-up's machinery: this copy took the floor's checkpoint");

// swapfix2: each recording's or replay's tick 0 counted (NetplayCatchupStarts: a reader's per-recording state starts over there)
int g_solo_starts;
COOP_LOCAL(g_solo_starts, "the catch-up's machinery: how many recordings or replays this copy started");
} // namespace netplay_internal
namespace {

// Whether this copy is where the checkpoint's catch-up starts (tick 0): in the checkpoint's town or dungeon, and for a
// floor-start checkpoint on its floor as it started (the host as it took it; a copy that took the state once its
// entrance has put it on that floor).
// coop-floorjoin3 (wave 7's 3-copy soak: a mid-game join on a dungeon floor took 1500+ ticks; paced, 5 to 11 s from the state's last
// part to its apply): a snapshot joiner on the checkpoint's floor in its own arrival there (the floor's script 100, the walk-in down the
// stairs, no story scene) waited through the whole walk-in: on that floor when the join came, "not walking yet" (InCheckpointZone); come
// onto it by the join's own load, for the floor's "go dungeon" at the walk-in's end (AtCheckpointPlace). The host's state set throws all
// of it away at the apply, as the pair's own pick join lands over that arrival (CoopWorldsPickJoining): it lands over it now.
// DC_NETPLAY_MUTATE=floor_join_waits_intro (twin): it waits for the walk-in's end, as before.
bool OwnFloorIntro() {
    return mode == GAME_MODE_DUNGEON && g_snap.expected && TakesState() && g_catch.active && BtEventMode != 0 && BtEventInfo.running_script_no == 100 &&
           !CoopWorldsArrivalPlaysScene() && !NetplayMutated("floor_join_waits_intro");
}
} // namespace
namespace netplay_internal {

bool AtCheckpointPlace() {
    if (RestartTarget(mode, MapNo, selectMapNo) < 0) {
        return false;
    }

    const int floor = CheckpointFloor(g_solo.checkpoint);

    // coop-housemerge: a building-start checkpoint's tick 0 is the interior's start (the town's load is not it).
    if (CheckpointBuilding(g_solo.checkpoint) > 0) {
        return mode == GAME_MODE_EDIT && g_building_started && EdInteriorFlag != 0;
    }

    if (floor < 0) {
        return true;
    }

    return mode == GAME_MODE_DUNGEON && (g_floor_started || OwnFloorIntro()) && UserStatus != nullptr && UserStatus->cur_floor == floor;
}
} // namespace netplay_internal
namespace {

// coop-snapjoin: whether this copy, before it leaves for the checkpoint, is in the checkpoint's zone already, under control:
// on its floor of its dungeon, in its building, or outdoors in its town. Only for a snapshot join (the apply puts the
// host's whole state over this copy's, so how this copy came here does not matter).
bool InCheckpointZone() {
    ResyncHeader header;

    // coop-localfix (path block 2026-10-26: P1 knocked out alone on his floor as she arrived, her copy reloaded hers): on a
    // floor, a knocked-out player's change screen is under control too: the host's state set lands over it.
    // DC_NETPLAY_MUTATE=floor_place_reload (twin): play only, as before.
    const bool knocked_out = mode == GAME_MODE_DUNGEON && (gameTask == GAME_TASK_DEAD || gameTask == GAME_TASK_DEAD_CHANGE_CHARA || gameTask == GAME_TASK_CHARA_SELECT_LOOP) &&
                             !NetplayMutated("floor_place_reload");

    // coop-cutscenejoin: and her own arrival on his floor, under way (CoopWorldsPickJoining): his state lands over it.
    // coop-b1lesson: or her floor's start held for his opening scene of it, which she joins (CoopWorldsSceneJoining).
    const bool scene_join = mode == GAME_MODE_DUNGEON && CoopWorldsSceneJoining() == 2;
    const bool arriving = mode == GAME_MODE_DUNGEON && (CoopWorldsPickJoining() || scene_join || OwnFloorIntro());

    // coop-houseblack (Jep's 2026-11-04 pack 8, second try: he back in town by Circle at the floor menu, she in town, his
    // copy "in the checkpoint's place, not walking yet" for good): in a town gameTask is the dungeon's leftover, as in
    // SnapshotQuietTick. DC_NETPLAY_MUTATE=town_quiet_task (twin): it counts here too, as before.
    static const bool town_task_counts = NetplayMutated("town_quiet_task");
    const bool        town = mode == GAME_MODE_EDIT && !town_task_counts;

    if (g_solo.checkpoint.size() < sizeof header || (!CoopPlainPlay() && !town && !knocked_out && !arriving)) {
        return false;
    }
    std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
    // The place LeaveForState would leave for (a mode-end checkpoint's, or a floor start's: its next map, the dungeon) is
    // where this copy is.
    const int target = header.has_next ? header.leave_map : RestartTarget(header.mode, header.map_no, header.select_map_no);

    if (target < 0 || target != RestartTarget(mode, MapNo, selectMapNo)) {
        return false;
    }

    const int floor = CheckpointFloor(g_solo.checkpoint);
    const int building = CheckpointBuilding(g_solo.checkpoint);

    if (mode == GAME_MODE_DUNGEON) {
        // coop-b1lesson: his floor not started yet (its start comes after the scene), his checkpoint is the dungeon's: her
        // floor is his (built from his random state, CoopWorldsSceneJoining), and his state set goes over it here.
        if (floor < 0 && scene_join && !NetplayMutated("scene_join_reload")) {
            return true;
        }
        return floor >= 0 && UserStatus != nullptr && UserStatus->cur_floor == floor && (BtEventMode == 0 || knocked_out || arriving);
    }
    if (mode == GAME_MODE_EDIT) {
        return building > 0 ? EdInteriorFlag != 0 && CoopWorldsInteriorId(EdInteriorName) == building && CoopTownIndoorWalks()
                            : EdInteriorFlag == 0 && ::GameMode == ED_MODE_WALK;
    }
    return false;
}

// coop-bldgsnap: whether this copy is in the checkpoint's town, and in its building (or outdoors) as the checkpoint is,
// walking or not: InCheckpointZone's place without its "under control".
bool InCheckpointPlace() {
    ResyncHeader header;

    if (g_solo.checkpoint.size() < sizeof header || (mode != GAME_MODE_EDIT && mode != GAME_MODE_DUNGEON)) {
        return false;
    }
    std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
    const int target = header.has_next ? header.leave_map : RestartTarget(header.mode, header.map_no, header.select_map_no);
    const int building = CheckpointBuilding(g_solo.checkpoint);

    if (target < 0 || target != RestartTarget(mode, MapNo, selectMapNo)) {
        return false;
    }
    // coop-localfix (path block 2026-10-26: she was in an event on his floor as his merge came, and her copy reloaded the
    // floor, "not in its zone"): on the checkpoint's floor, not under control yet, she plays on there until she is, then
    // lands. DC_NETPLAY_MUTATE=floor_place_reload (twin): leaves for the checkpoint's map, as before.
    if (mode == GAME_MODE_DUNGEON) {
        const int floor = CheckpointFloor(g_solo.checkpoint);

        return floor >= 0 && UserStatus != nullptr && UserStatus->cur_floor == floor && !NetplayMutated("floor_place_reload");
    }
    // (Its door into the building opening counts, as for coop-worlds' zones: the merge links her there, outdoors still; and
    // the map jump that follows it, before the interior starts.)
    return building > 0 ? (EdInteriorFlag != 0 || ::GameMode == ED_MODE_DOOR_OPEN || ::GameMode == ED_MODE_MAP_JUMP) &&
                                 CoopWorldsInteriorId(EdInteriorName) == building
                        : EdInteriorFlag == 0;
}
} // namespace
namespace netplay_internal {

// coop-stabfix1: the sender's recorded commands, as the tick they are recorded on starts (see g_recorded_commands).
void ApplyRecordedCommands(const char *where) {
    if (g_recorded_commands.empty()) {
        return;
    }
    const std::vector<RecordedCommand> due = std::move(g_recorded_commands);

    g_recorded_commands.clear();
    for (const RecordedCommand &c : due) {
        if (g_link.up) { // (alone, quiet: every command of a host's own play)
            std::fprintf(stderr, "catchup: command %d for player %d applied on the catch-up's recorded tick %lld, %s (link tick %lld)\n", (int) c.command.kind,
                         c.player, (long long) c.tick, where, (long long) g_link.tick);
        }
        if (const coop::MaybePlayer p = coop::PlayerFromWire(c.player); p.has()) { // (a recording's word)
            ApplyCommand(p.get(), c.command, g_link.tick);
        }
    }
}

void SoloTick() {
    ApplyRecordedCommands("as its tick starts");
    if (!g_solo.on) {
        static const char *replay = TestEnv("DC_NETPLAY_REPLAY");
        COOP_LOCAL_FN(own) static int         settled = 0;

        // A replaying copy, a second into a town or a dungeon, leaves for the recording's checkpoint as a joiner would.
        if (replay != nullptr && !g_solo.left) {
            settled = RestartTarget(mode, MapNo, selectMapNo) < 0 ? 0 : settled + 1;

            if (settled < kChecksumTicks) {
                return;
            }

            g_solo = Solo{};
            g_solo.left = true;
            g_solo.replay = ReadRecording(replay);
            std::size_t pressed = 0;

            for (std::size_t i = 0; i < g_solo.pads.size(); i += 2) {
                pressed += g_solo.pads[i].buttons != 0 ? 1 : 0;
            }

            std::fprintf(stderr, g_solo.replay ? "catchup: replaying %s (%zu ticks, %zu with a button held, %zu checksums)\n" : "catchup: could not read %s\n",
                         replay, g_solo.pads.size() / 2, pressed, g_solo.sums.size());

            if (!g_solo.replay) {
                return;
            }

            g_link.resync_state = g_solo.checkpoint;
            LeaveForState(g_solo.checkpoint, "replay: DC_NETPLAY_REPLAY leaves for the recording's checkpoint", "SoloTick");
            g_solo.due = true;
            std::fprintf(stderr, "catchup: leaving for the checkpoint's map %lld\n", (long long) g_link.resync_target);
            return;
        }

        if (!g_solo.due || !AtCheckpointPlace()) {
            return;
        }

        // Tick 0: the first tick in the checkpoint's new place (coop-snapshot: a floor-start checkpoint's floor).
        g_solo.on = true;
        g_solo_starts++;
        g_floor_started = false;
        ControllersOnly();
        g_link.tick = 0;
        LinkPadsRest(false);
        // coop-p2tick: with the clock's owed boundaries (a load's last slow ticks, repaid as a burst of ticks after it)
        g_tick0_made_up = CoopPerfMadeUp();
        // coop-p2tick: a window that holds this checkpoint links on this tick (Listen), and its join's state set waits for its
        // preparation (the arenas' watch and zero test, 60-70 ms on threads of their own): made under the card (PreloadHostTick),
        // or here, not at the link.
        // DC_NETPLAY_MUTATE=prep_at_link (twin): at the link, as before.
        if (!g_solo.replay && PreloadWaitsLink() && !SnapshotTakePrepHeld() && !NetplayMutated("prep_at_link")) {
            SnapshotTakePrepare(); // (none made under the card)
            std::fprintf(stderr, "catchup: the state set's preparation starts at tick 0: a window holding this checkpoint links now\n");
        }
        std::fprintf(stderr, g_solo.replay ? "catchup: replay from tick 0 in map %d%s [t %lld; clock owes %lld]\n" : "catchup: recording from tick 0 in map %d%s [t %lld; clock owes %lld]\n",
                     (int) MapNo, CheckpointFloor(g_solo.checkpoint) >= 0 ? " (the floor's start)" : "", LogMs(), (long long) CoopPerfOwed());

        // coop-localfix2 (the room merge's OUT OF SYNC, w-town-apart -Case samebuilding, on main too): a building-start
        // checkpoint is taken as the room starts, and the room's own start rolls the random state before the recording's tick
        // 0 (a6735655 there, f1a5bd0c in the checkpoint); the joiner took the checkpoint's and replayed from it, parted from
        // tick 0 on. The recording's tick 0 state goes in the checkpoint (sent at the link, later) and the joiner sets it at
        // its own tick 0 (CatchJoinTick). DC_NETPLAY_MUTATE=tick0_rand_own (twin): as before.
        if (!g_solo.replay && g_solo.checkpoint.size() >= sizeof(ResyncHeader) && !NetplayMutated("tick0_rand_own")) {
            ResyncHeader header;

            std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
            header.rand = PortRandState();
            std::memcpy(g_solo.checkpoint.data(), &header, sizeof header);
        }
        // coop-matajoin (R1's late slot row with Matataki unseen, OUT OF SYNC at 120 on main): the town's own arrival (EditInit's
        // RunEvent) is held or run by this copy's load, before tick 0, by what this copy knows then (CoopWorldsTownArrivalHolds:
        // apart, whether another player is heard yet). A copy loading this checkpoint to replay these ticks asked the same on its own
        // load and answered by its own knowledge: his arrival had played alone (player 2 not heard yet), hers held it for a gather
        // (him heard by then), so her replay stepped his scene's ticks with no scene. The answer of this tick 0 goes in the
        // checkpoint, and the copy taking it takes the answer (NetplayCheckpointArrivalHeld).
        if (!g_solo.replay && g_solo.checkpoint.size() >= sizeof(ResyncHeader)) {
            ResyncHeader header;

            std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
            header.arrival_held = CoopWorldsArrivalHeldAs();
            std::memcpy(g_solo.checkpoint.data(), &header, sizeof header);
        }
    }

    // coop-bldgsnap: the host alone out of the building its recording started in (a building-start checkpoint): a merge out
    // here must not catch up from inside (w-town-apart -Case bags -Opening: her replay of his way out by the door did not
    // take it, she merged inside the house while he stood in Norune, then a resync). The recording ends; the merge goes
    // by a place checkpoint and the host's snapshot where snapshots are on, else by the resync.
    // DC_NETPLAY_MUTATE=keep_building_recording (twin): kept, as before.
    if (g_link.player.host() && !g_solo.replay && !g_catch.active && mode == GAME_MODE_EDIT && EdInteriorFlag == 0 && CoopPlainPlay() &&
        CheckpointBuilding(g_solo.checkpoint) > 0 && !NetplayMutated("keep_building_recording")) {
        std::fprintf(stderr, "catchup: out of the building the recording started in (at tick %lld): the recording ends\n", (long long) g_link.tick);
        g_solo = Solo{};
        g_building_started = false;
        return;
    }

    std::int64_t tick = g_link.tick;

    // coop-p1follows: DC_NETPLAY_TICK_TRACE_LINK=N: a catch-up's recorded and replayed ticks too, to diff with the lockstep's.
    if (static const int link_trace = TestEnvInt("DC_NETPLAY_TICK_TRACE_LINK", 0); link_trace > 0 && tick > 0 && tick <= link_trace) {
        TickTrace(tick, g_solo.replay ? " replayed" : " recorded");
    }

    // coop-worlds: the replay applies player 2's progress on the tick the host applied it, before the tick's checksum.
    std::vector<Solo::Delta> after_route; // (coop-replayseats: a star join's commands of this tick, after its Route as the lockstep's)

    while (g_solo.replay && g_solo.next_delta < g_solo.deltas.size() && g_solo.deltas[g_solo.next_delta].tick <= tick) {
        const Solo::Delta &delta = g_solo.deltas[g_solo.next_delta++];

        // coop-replaysums: the host's checksum of a tick of the group's, kept for this replay's own of that tick (ReplaySumCompare)
        if (delta.value[0] == kWhatHostSum) {
            g_host_sums.push_back({delta.tick, (std::uint32_t) delta.value[1], {(std::uint32_t) delta.value[2], (std::uint32_t) delta.value[3],
                                                                                (std::uint32_t) delta.value[4]}});
            continue;
        }
        if (delta.value[0] == kWhatHostCopies) { // (coop-replayseats: the group's set from this tick on, for CopiesAt in this replay)
            MembersRecorded(delta.value);
            continue;
        }
        if (delta.value[0] == kWhatHostStage1) { // (coop-replayseats: stage 1's parts of the host's sum just kept)
            if (!g_host_sums.empty() && g_host_sums.back().tick == delta.tick) {
                HostSum &host = g_host_sums.back();

                if (delta.value[1] < 0) {
                    host.rand = (std::uint32_t) delta.value[2];
                    host.modes = (std::uint32_t) delta.value[3];
                } else {
                    for (int k = 0; k < 3 && delta.value[1] + k < 18; k++) {
                        host.carried[delta.value[1] + k] = (std::uint32_t) delta.value[2 + k];
                    }
                }
                host.has_stage1 = true;
            }
            continue;
        }
        if (delta.value[0] == kWhatHostSumParts) {
            if (!g_host_sums.empty() && g_host_sums.back().tick == delta.tick) {
                for (int k = 0; k < 4; k++) {
                    g_host_sums.back().parts[k] = (std::uint32_t) delta.value[k + 1];
                }
                g_host_sums.back().has_parts = true;
            }
            continue;
        }
        if (delta.value[0] == kWhatCommandDelta) {
            g_host_sum_command_at = delta.tick;
        }
        // (coop-replaysums: the host's sum of this tick is before this tick's commands and changes, as its lockstep sums them: this replay's
        // own, compared before the first of them)
        if (delta.tick == tick && HostSumAt(tick)) {
            ReplaySumCompare(tick, Checksum());
        }
        // coop-replayseats (seed 015: player 2's town menu closed inside player 3's window; the replay's walk took its stick a tick before
        // the group's): a star join's recording is the lockstep's, whose commands come after the tick's Route (NetplayTick), so a command
        // that frees a pad (a menu's close) frees it from the next tick on: the replay applies them there too, after its Route.
        // DC_NETPLAY_MUTATE=replay_commands_first (twin): before the Route, as a solo recording's (stabfix1: applied as its tick starts).
        if (delta.value[0] == kWhatCommandDelta && delta.tick == tick && g_catch.active && g_catch.star_join &&
            !NetplayMutated("replay_commands_first")) {
            after_route.push_back(delta);
            continue;
        }
        CoopWorldsApplyProgress(delta.value);
    }

    SnapshotDumpTick(tick, mode, MapNo, g_solo.replay); // coop-snapshot: stage 0's dumps (tests)
    TestTickDump(tick, g_solo.replay ? "replayed" : "recorded"); // coop-houseexit (tests)
    // coop-duntestonce (tests): a star join's replay plays the group's lockstep ticks, whose test driver (DC_COOP_DUNTEST: its steps in the
    // state set) ran on each (NetplayTestTick): it runs here too, so its counts and steps reach the lockstep where the group's are.
    if (g_catch.active && g_catch.star_join) {
        coop::DunTestTick(tick);
    }

    // coop-snapshot: stage 1's round trip (tests), recording only: each tick's hashes, and while ticks T to T + K play
    // again the pads recorded the first time (NetplayFrameStart takes and puts back the state).
    // DC_SNAPSHOT_TRIP_WHERE=town|dungeon|floor:N (tests): the trip runs in that place only (floor N, 1 up, of a
    // dungeon); every floor's start is a checkpoint now, so a trip meant for the town or for floor 2 would otherwise
    // run on the floor the host started on.
    const char *place = mode == GAME_MODE_DUNGEON ? "dungeon" : mode == GAME_MODE_EDIT ? "town" : "other";
    static const std::string trip_where = TestEnvOr("DC_SNAPSHOT_TRIP_WHERE", "");
    const bool  trip_here = trip_where.empty() || trip_where == place ||
                           (trip_where.rfind("floor:", 0) == 0 && mode == GAME_MODE_DUNGEON && UserStatus != nullptr &&
                            UserStatus->cur_floor + 1 == std::atoi(trip_where.c_str() + 6));
    const bool  trip_again = !g_solo.replay && trip_here && SnapshotTripTick(tick, place, MapNo, TripChecksum) == SnapshotStep::Again;

    // coop-replaysums: the host's sum of a tick between the checksum ticks (a star join's window): this replay's own of it, compared
    if (g_solo.replay && tick > 0 && tick % kChecksumTicks != 0 && !trip_again && HostSumAt(tick)) {
        ReplaySumCompare(tick, Checksum());
    }
    if (tick > 0 && tick % kChecksumTicks == 0 && !trip_again) {
        std::uint32_t sum = Checksum();

        // coop-housemerge (tests, DC_NETPLAY_TEST_SOLO_SUMS=1): each recorded or replayed checksum and its main parts, so the
        // host's recording and a joiner's replay of it can be diffed tick by tick.
        static const bool solo_sums = TestEnvOn("DC_NETPLAY_TEST_SOLO_SUMS");

        if (solo_sums) {
            std::fprintf(stderr, "catchup: sum %s tick %lld %08x random %08x save %08x town (%.2f %.2f %.2f) modes %08x menus %08x stages %08x %08x her %.0f (%.2f %.2f) pad2 %04x %d %d %d\n",
                         g_solo.replay ? "replayed" : "recorded", (long long) tick, sum, g_parts.rand, g_parts.save, g_parts.town[0],
                         g_parts.town[1], g_parts.town[2], g_parts.town_modes, g_parts.menus, g_parts.stages[0], g_parts.stages[1], g_parts.partner_out[0],
                         g_parts.partner_out[1], g_parts.partner_out[3], (unsigned) g_link.synced[1].buttons, (int) g_link.synced[1].left_x,
                         (int) g_link.synced[1].left_y, (int) g_link.synced[1].steer);

            // The save itself at the first two checksums, beside the log (solo-save-<recorded|replayed>-<tick>.bin).
            if (tick <= 2 * kChecksumTicks && SaveData != nullptr) {
                char path[64];

                std::snprintf(path, sizeof path, "solo-save-%s-%lld.bin", g_solo.replay ? "replayed" : "recorded", (long long) tick);
                std::ofstream((std::string(TestEnvOr("DC_NETPLAY_TEST_SOLO_DIR", ".")) + "/" + path).c_str(), std::ios::binary)
                    .write((const char *) SaveData, sizeof(CSaveData));
            }
        }

        ReplaySumCompare(tick, sum); // coop-replaysums

        if (!g_solo.replay) {
            g_solo.sum_ticks.push_back(tick);
            g_solo.sums.push_back(sum);
            WriteRecording();
        } else if (g_solo.next_sum < g_solo.sums.size() && g_solo.sum_ticks[g_solo.next_sum] == tick) {
            if (g_solo.sums[g_solo.next_sum] == sum) {
                g_solo.matched++;
            } else if (g_solo.parted < 0) {
                g_solo.parted = tick;
                std::fprintf(stderr, "catchup: replay parted at tick %lld (%08x, recorded %08x)\n", (long long) tick, sum,
                             g_solo.sums[g_solo.next_sum]);
            }

            g_solo.next_sum++;
        }
    }

    if (trip_again) {
        g_link.synced[0] = g_solo.pads[(std::size_t) tick * 2];
        g_link.synced[1] = g_solo.pads[(std::size_t) tick * 2 + 1];
    } else if (!g_solo.replay) {
        // coop-localfix2: the recording copy's own pad as its player's (player 2's for a stayer's merge), the other's at rest.
        // coop-stayer36b (step 2): a player 3-6 stayer's own pad in its own player's lane (Solo::more), as the taker's replay routes it there.
        const bool any = !NetplayMutated("stayer_source_two_only");
        const int  own = g_link.player == g_link.source && !g_link.player.host() ? (any ? g_link.player.get().slot() : 1) : 0;

        for (InputPadState &pad : g_link.synced) {
            pad = Neutral();
        }
        g_link.synced[own] = LinkPad(OwnInput(own + 1));
        g_link.synced[own].steer = OwnSteer(own != 0 ? 1 : 0); // coop-wave3: its camera's yaw goes in the record with its stick
        g_solo.pads.push_back(g_link.synced[0]);
        g_solo.pads.push_back(g_link.synced[1]);
        g_solo.asked.resize(g_solo.pads.size() / 2 - 1);
        g_solo.asked.push_back(CoopWorldsOwnQuestionUp() ? 1 : 0); // coop-questionhold
        if (own >= 2 || !g_solo.more.empty()) {
            const std::size_t at = g_solo.pads.size() / 2 - 1;

            g_solo.more.resize((at + 1) * 4, Neutral());
            for (int lane = 2; lane < coop::kMaxPlayers; lane++) {
                g_solo.more[at * 4 + (std::size_t) (lane - 2)] = g_link.synced[lane];
            }
        }
    } else {
        // The replay_skip_tick twin plays each tick the pads recorded for the one after it.
        std::size_t at = (std::size_t) (tick + (NetplayMutated("replay_skip_tick") ? 1 : 0)) * 2;

        if (at + 1 < g_solo.pads.size()) {
            g_link.synced[0] = g_solo.pads[at];
            g_link.synced[1] = g_solo.pads[at + 1];
            // coop-six wave 4 (4g): a star join's players 3 to 6, as the group played them (none recorded: as before)
            if (const std::size_t more = at / 2 * 4; more + 3 < g_solo.more.size()) {
                for (int lane = 2; lane < coop::kMaxPlayers; lane++) {
                    g_link.synced[lane] = g_solo.more[more + (std::size_t) (lane - 2)];
                }
            }
            // coop-p2toan: DC_NETPLAY_MUTATE=pause_not_replayed (l-local-play-pausejoin~twin): his Start (his pause) left out of
            // the pads her catch-up replays, so his pause inside her catch-up never reaches her copy.
            if (NetplayMutated("pause_not_replayed") && (g_link.synced[0].buttons & kInputStart) != 0) {
                g_link.synced[0].buttons &= ~kInputStart;
                COOP_LOCAL_FN(log) static bool said = false;

                if (!said) {
                    said = true;
                    std::fprintf(stderr, "catchup: test: his Start left out of the replay at tick %lld (DC_NETPLAY_MUTATE=pause_not_replayed)\n", (long long) tick);
                }
            }
        } else {
            g_link.synced[0] = g_link.synced[1] = Neutral();

            if (!g_solo.replay_done) {
                g_solo.replay_done = true;
                std::fprintf(stderr, "catchup: replay done at tick %lld: %d of %zu checksums matched%s\n", (long long) tick, g_solo.matched,
                             g_solo.sums.size(), g_solo.parted < 0 ? "" : ", parted");
            }
        }
    }

    Route();
    for (const Solo::Delta &delta : after_route) {
        CoopWorldsApplyProgress(delta.value);
    }
    // coop-replayseats (3+3: player 3's member set at its J, 356, inside player 4's window, which its replay never set: "members" parted
    // from 357, OUT OF SYNC at 360): a seat's member comes in the lockstep's tick after its commands (SeatMembersTick), so a star join's
    // replay, stepping the group's seats, runs it there too. DC_NETPLAY_MUTATE=replay_seat_members_off (twin): not run, as before.
    if (g_solo.replay && g_catch.active && g_catch.star_join && !NetplayMutated("replay_seat_members_off")) {
        coop::SeatMembersTick();
    }
    g_link.tick++;
}

// coop-snapshot: stage 1's round trip (tests), at the main loop's frame start. The pad routing is the link's, outside
// the state set, so it is kept with the state and put back with it, and the tick goes back to T.
void TripFrameStart() {
    COOP_LOCAL_FN(test) static InputPadState trip_previous[coop::kMaxPlayers];

    switch (SnapshotTripFrame()) {
    case SnapshotStep::Taken:
        trip_previous[0] = g_link.previous[0];
        trip_previous[1] = g_link.previous[1];
        break;
    case SnapshotStep::Restored:
        g_link.previous[0] = trip_previous[0];
        g_link.previous[1] = trip_previous[1];
        g_link.tick = SnapshotTripFrom();
        break;
    default:
        break;
    }
}

// Both copies, at J: the lockstep starts on this tick, the inputs for J to J + delay - 1 neutral on both (Begin's
// start, moved to J); the pads' routing (previous, the menu's owner) goes on as the catch-up left it, alike on both.
// WS5: the tick and the time the held log lines of his lockstep go out (EnterLockstep); -1 none held.
std::int64_t g_log_hold_tick = -1, g_log_hold_by = 0;
COOP_LOCAL(g_log_hold_by, "a log's hold (wall clock)");
COOP_LOCAL(g_log_hold_tick, "a log's hold: the tick the held lines go out");

void LogHoldEnd() {
    if (g_log_hold_tick >= 0) {
        g_log_hold_tick = -1;
        QaLogHold(false);
    }
}
} // namespace netplay_internal
namespace {

void EnterLockstep(std::int64_t join) {
    // coop-pilotfix (CompareChecksum): a catch-up that ends in a worlds merge leaves J and J+1 out of the compare.
    // coop-p2tick (l-lobby-join-card OUT OF SYNC at tick 60, about 1 lobby join in 15): each copy went by its own CoopWorldsPairApart(),
    // and a lobby joiner, reset to together for the host's state, compared J while the host (apart) left it out: a J on a
    // checksum tick read his unmerged sum against hers. Both copies now go by the sender's word with the last blob
    // (g_catch.join_merge). DC_NETPLAY_MUTATE=join_skip_own (twin): each copy by its own, as before.
    const bool merge = NetplayMutated("join_skip_own") ? CoopWorldsPairApart() : g_catch.join_merge;
    g_link.joined_at = merge || g_link.joined_at == join ? join : -1; // (the host-less group's J kept: H5)
    // coop-swapmove: a replay this copy took is spent from J (the predicates below read a due replay as one still to come).
    // DC_NETPLAY_MUTATE=replay_spent_kept (twin): never marked, a taker's replay due for good, as before.
    g_solo.spent = g_solo.replay && !NetplayMutated("replay_spent_kept");
    std::fprintf(stderr, "netplay: the lockstep from tick %lld %s (the sender's word %d, this copy apart %d)\n", (long long) join,
                 merge ? "ends in a worlds merge: J and J+1 not compared" : "compares from J", g_catch.join_merge ? 1 : 0, CoopWorldsPairApart() ? 1 : 0);
    // WS5: his dozen lines here to the merge go out as one write, two ticks on: a test copy's log file beside a full PC costs
    // some 10 ms a line on this thread, in the first ticks whose pads she waits on. DC_NETPLAY_MUTATE=lockstep_lines (twin): line by line.
    if (TakesState() && !NetplayMutated("lockstep_lines")) {
        QaLogHold(true);
        g_log_hold_tick = join + 2;
        g_log_hold_by = NowMs() + 500;
    }

    for (Slot &slot : g_link.local) {
        slot.frame = -1;
    }

    // The other copy's inputs from J on, already here, stay (this link's own: Begin cleared the ring): a joiner still
    // replaying as the host's first lockstep ticks came, the host's last ones before a split among them (coop-leaverace).
    for (Slot &slot : LinkPeer().remote) {
        if (slot.frame < join) {
            slot.frame = -1;
        }
    }

    for (std::int64_t &frame : g_link.sums_frame) {
        frame = -1;
    }

    g_link.tick = join;
    g_test_lockstep_from = join; // coop-keydoor (NetplayTestLockstepFrom)
    g_test_press_lockstep = kPressLockstepOwn; // coop-jointick: a pair's J is both copies' (a star join's: the host's, below)
    g_link.floor_arrival = false; // coop-dungeonjoin: caught up (NetplayArrivalHold)
    // coop-arrivalfull: the arriver's arrival on the floor, from its start, on both copies (the one there first plays on).
    if (g_link.arrival_walk.has()) {
        // (coop-b4arrive: a cut one goes on from the last blob's word, alike on both copies)
        coop::ArrivalWalkStart(g_link.arrival_walk, g_link.arrival_cut, std::max(g_catch.entrance_from, 0));
        g_link.arrival_walk = coop::MaybePlayer{};
        g_link.arrival_cut = false;
    }
    // coop-entrwin: the walker's own entrance, from its start, at its entrance spot beside the lead, on both copies.
    if (g_link.entrance_walk.has()) {
        // (its walker number by the window's plan: the lead began first, this walker after it, within its walk-in; coop-foldlink: the
        // lead the one that stayed, the catch-up's source, was the walker's other of the two: player 0 for a walker 3)
        const coop::EntranceArrival arrivals[2] = {{g_link.source.n(), 0}, {g_link.entrance_walk.n(), 1}};
        int                         plan[2] = {0, 0};

        coop::EntrancePlan(arrivals, 2, 2, plan);
        coop::EntranceWalkStart(g_link.entrance_walk, plan[1] >= 2 ? plan[1] : 2, g_link.entrance_gap, g_link.source);
        g_link.entrance_walk = coop::MaybePlayer{};
    }
    JoinStateTaken(join); // coop-p2skin: a catch-up join's replay showed nothing (NetplayCatchingUp)
    coop::FullMenuFullToLocal(); // coop-soakfix4: his menu beside the world, opened during the catch-up, as a local menu
    // coop-joinlobby: the joiner's card's pick, on both copies at J: player 2's member (the partner's own load follows
    // the choice, as the wheel's pick does) and her profile's bag (the host files the one she had: never dropped).
    if (g_catch.pick_set) {
        g_catch.pick_set = false;
        // (R3 S7b, Jep: the joiner's own member, whoever joins: it was player 2's alone, so a pair partner 3 had none and its town walker never
        // stepped (TownWalkerStep's member < 0). DC_NETPLAY_MUTATE=joiner_pick_two_only (twin): player 2's, as before.)
        const int picker = NetplayMutated("joiner_pick_two_only") ? 2 : JoinerPlayer();

        if (g_catch.pick_member >= 0 && g_catch.pick_member < 6) {
            coop::SetPick(picker - 1, g_catch.pick_member, coop::MemberWhy::kNet);
        }
        if (!g_catch.pick_bag.empty()) {
            coop::ProfileBagsJoinTake(JoinerPlayer(), g_catch.pick_name, g_catch.pick_bag, !TakesState());
        }
        std::fprintf(stderr, "catchup: the joiner's pick at tick %lld: player %d plays %d (%s)\n", (long long) join, picker, coop::Member(picker - 1),
                     g_catch.pick_name.empty() ? "no profile" : g_catch.pick_name.c_str());
        g_catch.pick_bag.clear();
    }

    // coop-floorjoin2 (tests): the frame DC_COOP_SHOT_AFTER_JOIN ticks from here, to DC_COOP_SHOT_PATH.
    static const int shot_after = TestEnvInt("DC_COOP_SHOT_AFTER_JOIN", -1);

    if (shot_after >= 0 && TestEnv("DC_COOP_SHOT_PATH") != nullptr) {
        // coop-joinlate: DC_COOP_SHOT_AFTER_WALK=1: N after the arriver's replayed walk has played out instead (coop-arrivalonce:
        // its own screen is black through it), on both copies on one tick (the walk ends on the same link tick); no walk: from here.
        static const bool after_walk = TestEnv("DC_COOP_SHOT_AFTER_WALK") != nullptr;

        if (after_walk && coop::ArrivalWalkPlayer().has()) {
            g_shot_walk_after = shot_after;
        } else {
            g_shot_due = join + shot_after;
        }
    }
    // coop-joinresend: a star joiner's first input delay, its join's word (its pads in time on a slow link from the start; AdaptDelay brings it down)
    if (TakesState() && g_catch.star_join && g_catch.star_join_at >= 0 && g_link.adaptive) {
        g_link.delay = std::max(g_link.delay, g_link.join_delay);
    }
    // coop-joindelay (Jep 12-03, a 10% loss link): a pair's first tick of each copy's own pads is J and the input delay, so both must start from one delay: the
    // one the link began at. A copy whose delay had grown on the ticks before its catch-up made its first pad 3 ticks later than the other one waited for:
    // both stood for good. It grows again from here (AdaptDelay). DC_NETPLAY_MUTATE=join_delay_own (twin): each copy's own, as before.
    if (!g_catch.star_join && !NetplayMutated("join_delay_own")) {
        g_link.delay = g_link.begun_delay;
    }
    g_link.first_delay = join + g_link.delay;
    // coop-mergepads (Jep 12-03: whoever is there already never notices a join): a pad read on a tick plays the input delay later, so J's first ticks
    // have none of anybody's. At rest, the player that stayed let go of every button for them, and a held one was a new press after. Its last pad apart
    // goes on instead, from the recording both copies have. (A star join's group plays on by its own running pads.)
    // DC_NETPLAY_MUTATE=stayer_pad_rests (twin): at rest, as before.
    g_link.stayer = g_catch.star_join || NetplayMutated("stayer_pad_rests") ? coop::MaybePlayer{} : coop::MaybePlayer{g_link.source};
    g_link.stayer_pad = g_link.stayer.has() ? SoloPadAt(join - 1, SourceLane()) : Neutral();
    SlackReset(); // coop-inputdelay2: a join's lockstep
    g_link.script_delay = g_link.delay;
    g_link.script_read = -1;
    g_link.newest = join + g_link.delay - 1;
    // coop-six wave 4 (4f): a star join (the host served this copy beside its running lockstep): the group's copies from J, the
    // others' pads from J (their live packets, held since the host named J), this copy's own at rest by agreement until its first
    // own tick (every copy of the group holds it at rest so long).
    // R1 step 2: the copy set at J and every change due past it are this copy's replay's own: the group's schedule at S (the recording's
    // first entries), each change on its tick, its own join's command last (tick J - 1, which also said its first own tick). Nothing comes
    // with the last blob and no word heard meanwhile is merged (coop-joinnext, coop-join120, coop-desync33: each a word lost that way).
    if (TakesState() && g_catch.star_join && g_catch.star_join_at >= 0) {
        const std::int64_t live = std::max<std::int64_t>(g_link.live_from[g_link.player.get().slot()], join + g_link.delay);
        const std::uint8_t hostless_back = HostlessGroupOf(g_link.source); // (coop-zonegroups: the group whose state it took; others go on)

        // (coop-six wave 4, the host-less group H5: the host taking its group's state ends the group here (its copy set set at once, no
        // copies_next): its own again, comparing every member's sum; J and J + 1 not compared, its worlds merge at J + 1)
        if (g_link.player.host() && hostless_back != 0) {
            std::fprintf(stderr, "netplay: star: tick %lld: this copy (player 1) is back in the lockstep: the host-less group (%02x) ends\n", (long long) join,
                         (unsigned) hostless_back);
            g_link.hostless &= (std::uint8_t) ~hostless_back;
            g_link.star_left |= g_link.hostless; // (coop-zonegroups: the groups going on: apart from his lockstep, as it has company now)
            g_link.source = coop::kHost;
            if (!NetplayMutated("hostless_join_compared")) {
                g_link.joined_at = join;
                std::fprintf(stderr, "netplay: star: the host's join at tick %lld ends in its worlds merge: J and J+1 not compared\n", (long long) join);
            }
        }

        // (the host back into its host-less group, H5: the group and itself; it played alone through its catch-up, its own set)
        CopiesSet(g_link.player.host() && hostless_back != 0 ? (std::uint8_t) (hostless_back | CopyBit(coop::kHost)) : CopiesAt(join), join);
        // (twin DC_NETPLAY_MUTATE=members_due_dropped_at_j: the changes due past J forgotten, as the last blob's one word missed them)
        if (NetplayMutated("members_due_dropped_at_j")) {
            MembersForgetDue();
        }
        g_link.live_from[g_link.player.get().slot()] = live;
        g_link.first_delay = join;
        // (coop-joinresend: its pads go from here on, so the group hears it play; they count from live on. The twin: none before live)
        g_link.newest = NetplayMutated("star_join_second") ? live - 1 : join + g_link.delay - 1;
        std::fprintf(stderr, "netplay: star: this copy (player %d) joins the group's lockstep at tick %lld by catch-up: the copies %02x, its own pads from tick %lld\n",
                     g_link.player.n(), (long long) join, (unsigned) MembersNow(), (long long) live);
        // coop-blipcatchup (netfail R4): landed in place (its catch-up over it where it stands, no load), this copy takes its own player's stand
        // at J, as every other copy's load of its body takes it there (PlaceAfterLoad, the seats' load). Its own body is no town body loaded
        // here, so the stand the host's state set carried stayed set on this copy alone: a player back from a blip in the place it went apart
        // in, OUT OF SYNC on g_stands at the next compare. Its body is where its own copy had it, the stand's place (the group's word).
        // DC_NETPLAY_MUTATE=own_stand_kept_at_j (twin): kept, as before.
        if (coop::SpawnStand own; g_catch.land_here && g_link.player.joiner() && mode == GAME_MODE_EDIT && !NetplayMutated("own_stand_kept_at_j") &&
                                  coop::SpawnTakeStandFor(g_link.player, EdInteriorFlag != 0 ? (MapNo | coop::kIndoorStand) : MapNo, &own)) {
            std::fprintf(stderr, "netplay: star: this copy landed in place: its own player's stand (%.0f %.0f %.0f) taken at J %lld, as the others' load of it\n",
                         own.pos[0], own.pos[1], own.pos[2], (long long) join);
        }
        // (coop-zonegroups: served into a group player 1 is not in, its datagrams passed on by his copy: that group's from here)
        if (!g_link.player.host() && (MembersNow() & CopyBit(coop::kHost)) == 0) {
            HostlessFromHere("a joiner in a group without player 1");
        }
        if ((MembersNow() & CopyBit(g_link.player)) == 0) {
            std::fprintf(stderr, "netplay: members: this copy (player %d) is not in the set at its J %lld (%02x): its join's command never came in its replay\n",
                         g_link.player.n(), (long long) join, (unsigned) MembersNow());
        }
        // coop-presshook: the menu presses' clock on the host's start (TestMenuPresses), not this copy's J
        g_test_press_adopt = NetplayMutated("presshook_own_anchor") ? -1 : g_catch.star_press;
        g_catch.star_press = -1;
        // coop-jointick: and the press clock's lockstep start, the host's (its J is this copy's own: after a resync it counted from it,
        // (J - the host's start) ticks behind every other copy: test_seed6 906). DC_NETPLAY_MUTATE=press_lockstep_own (twin): its own J.
        g_test_press_lockstep = NetplayMutated("press_lockstep_own") ? kPressLockstepOwn : g_catch.star_press_lockstep;
        g_catch.star_press_lockstep = -1;
    } else if (!g_catch.star_join) {
        // R1 step 7 (Jep 11-26): a pair's catch-up: no lockstep S..J (an empty set from the sender's catch-up start, Begin, and the taker's
        // first piece, CatchReceiveChunk), both copies from J, on both copies at the tick.
        // (R1 11-27: the set's how says a pair's catch-up's J, by a snapshot if one was taken or applied: agreed on both, a part of the sum)
        CopiesSet(g_link.meet_copies != 0 ? g_link.meet_copies : g_link.catch_copies != 0 ? g_link.catch_copies : MembersNow(), join,
                  kHowPair | (g_snap.taken || g_snap.applied ? kHowSnap : 0)); // (the link's own set, Begin's)
        if (g_link.meet_copies != 0) {
            HostlessFromHere("two players met, player 1 elsewhere"); // coop-zonegroups
        }
        if (const coop::MaybePlayer joiner = CatcherPlayer(); g_catch.joiner_rests && joiner.has()) {
            LoneJoinLive(joiner.get(), join, SendsState());
        }
        std::fprintf(stderr, "netplay: members: the pair's lockstep from tick %lld: the copies %02x\n", (long long) join, (unsigned) MembersNow());
    }
    g_link.last_input = g_link.player == g_link.stayer ? g_link.stayer_pad : Neutral(); // (a delay that grows on J repeats it)
    g_link.last_checksum_frame = -1;
    g_link.desync_tick = -1;
    g_link.resync_tick = -1;
    g_link.awaiting_sync = false;
    g_solo.on = false;

    // coop-housemerge: the host's recording is spent once the pair is linked: a later split in the same place (a building
    // in this town) must not record on from tick 0 over this checkpoint's pads (a catch-up then replayed them from the
    // old checkpoint). The next checkpoint (a mode end, a floor's or a building's start) starts it again.
    // DC_NETPLAY_MUTATE=no_building_checkpoint (twin): kept, as before.
    if (g_link.player.host() && !NetplayMutated("no_building_checkpoint")) {
        g_solo.due = false;
    }

    // coop-houseexit: the host's replay of her state (a merge where she stayed) is spent here too. Left marked a replay, his
    // copy never recorded or took a place checkpoint again, so her next merge on his state (she out of the mayor's house to
    // him outside, l-local-play -HerHouseOut) was a resync that reloaded both copies. DC_NETPLAY_MUTATE=host_keeps_replay
    // (twin): kept, as before.
    if ((g_link.player.host() || g_link.meet_copies != 0) && g_solo.replay && !NetplayMutated("host_keeps_replay")) {
        g_solo = Solo{};
        std::fprintf(stderr, "catchup: the host's replay of her state is spent at tick %lld\n", (long long) join);
    }

    g_catch.active = false;
    g_link.meet_copies = 0;
    g_catch.join_tick = join;
    g_test_epoch++;
    g_test_epoch_resyncs = g_link.resyncs;

    // T24 desync B: in a town, the joiner takes the town's Georama in the host's SaveData as it was at J (the last blob
    // carries it), and its town's live plots from it. While apart the host's live sync writes the town's live Georama into its SaveData by the wall clock, twice a
    // second (CoopTownGeoramaToSave in coop_worlds' slotsync), and takes player 2's changes as they come: neither is on a
    // tick its recording marks, so the joiner's replay rebuilt the town without them (w-world-split -Case merge-catchup,
    // about one run in three: Matataki's plots, their obtained and stock, at the first checksum after the lockstep).
    // DC_NETPLAY_MUTATE=no_join_save (twin, on the host): no save in the last blob, each copy's own as the replay left it.
    SV_GEORAMA_DATA *town = TakesState() && SaveData != nullptr && mode == GAME_MODE_EDIT && g_catch.join_town == MapNo && MapNo >= 0 && MapNo < 200
                                ? SaveData->GetGrdData(MapNo)
                                : nullptr;

    if (town != nullptr && g_catch.join_save.size() == sizeof *town) {
        std::size_t differed = 0;

        for (std::size_t i = 0; i < sizeof *town; i++) {
            differed += ((const unsigned char *) town)[i] != g_catch.join_save[i];
        }

        std::memcpy((void *) town, g_catch.join_save.data(), sizeof *town);

        for (int plot = 0; plot < 24; plot++) {
            CoopTownGeoramaPlotFromSave(MapNo, plot);
        }
        CoopWorldsGeoramaAfterStateSet(); // coop-staleaudit: and every other copy held of a town (the board's), requests too
        if (std::vector<unsigned char> items; !g_catch.join_items.empty() && SnapshotUnpack(g_catch.join_items, items)) { // coop-arrivaldesync: the list's ids with it (CatchBlob)
            coop::ItemsJoinTake(items.data(), items.size());
            std::fprintf(stderr, "catchup: the host's ids of the party's lists at tick %lld taken with its town\n", (long long) join);
        }

        std::fprintf(stderr, "catchup: the host's save at tick %lld taken (town %d's Georama, %zu bytes differed)\n", (long long) join, MapNo, differed);
    }

    g_catch.join_save.clear();
    g_catch.join_items.clear();
    g_catch.join_town = -1;

    // coop-catchuprace (train 53's cold red, in sync only; w-world-merge-catchup-latemid): a change of hers the host took on
    // its tick J itself (as its catch-up closed) is in his state at J, and recorded at J, but her replay ends with tick J-1
    // and applies a tick's changes as it replays it (SoloTick): it was never applied here, OUT OF SYNC at the next checksum.
    // Applied now, before tick J, as the host had it. DC_NETPLAY_MUTATE=join_tick_delta_left (twin): left, as before.
    ApplyRecordedCommands("as the lockstep starts"); // coop-stabfix1 (the sender's)
    if (TakesState() && !NetplayMutated("join_tick_delta_left")) {
        while (g_solo.next_delta < g_solo.deltas.size() && g_solo.deltas[g_solo.next_delta].tick <= join) {
            if (g_solo.deltas[g_solo.next_delta].value[0] == kWhatHostSum || g_solo.deltas[g_solo.next_delta].value[0] == kWhatHostSumParts ||
                g_solo.deltas[g_solo.next_delta].value[0] == kWhatHostCopies || g_solo.deltas[g_solo.next_delta].value[0] == kWhatHostStage1) { // (coop-replaysums, coop-replayseats)
                g_solo.next_delta++;
                continue;
            }
            // coop-soak6desync (v0.3 soak, seed 20261126703: player 3 OUT OF SYNC at tick 120, only under load): a star join's recording holds
            // the group's lockstep commands of tick J too (StarJoinRecordCommand, as the host's tick J applies them), and this copy plays tick J
            // in the lockstep with those same commands (its copy set holds it from J). Applied here as well, a command on tick J landed twice:
            // a later joiner's bag word on player 3's J made its bag "3 of its 2 words: not given" on that copy alone. Whether a command falls
            // on a J is the joins' timing (a loaded PC moves J), so it parted one run in several. Tick J's lockstep commands are the lockstep's.
            // DC_NETPLAY_MUTATE=star_join_tick_command_twice (twin): applied here too, as before.
            if (g_catch.star_join && g_solo.deltas[g_solo.next_delta].value[0] == kWhatCommandDelta && g_solo.deltas[g_solo.next_delta].tick == join &&
                !NetplayMutated("star_join_tick_command_twice")) {
                std::fprintf(stderr, "catchup: the group's command recorded at tick %lld is the lockstep's (J %lld): played there, not here\n",
                             (long long) g_solo.deltas[g_solo.next_delta].tick, (long long) join);
                g_solo.next_delta++;
                continue;
            }
            std::fprintf(stderr, "catchup: player 2's change recorded at tick %lld applied as the lockstep starts (J %lld)\n",
                         (long long) g_solo.deltas[g_solo.next_delta].tick, (long long) join);
            CoopWorldsApplyProgress(g_solo.deltas[g_solo.next_delta++].value);
        }
    }

    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_catch.replay_began).count();

    if (TakesState()) {
        g_arrival.lockstep = NowMs(); // coop-offthread
        std::fprintf(stderr, "catchup: lockstep from tick %lld, %.1f s after the replay began (%.0f ticks a second) [t %lld]\n", (long long) join, seconds,
                     seconds > 0.0 ? (double) join / seconds : 0.0, LogMs());
        std::fprintf(stderr, "catchup: the replay's time: %ld ticks, %.0f ms outside the netplay tick (%.2f a tick), %.0f ms waiting for pads in %ld waits\n",
                     g_catch.replay_ticks, g_catch.replay_rest_ms, g_catch.replay_ticks > 0 ? g_catch.replay_rest_ms / g_catch.replay_ticks : 0.0, g_catch.replay_wait_ms,
                     g_catch.replay_waits);
        g_stall_watch.replaying = false;
        if (TestEnvInt("DC_NETPLAY_TEST_STALL_WATCH", 0) > 0) {
            std::fprintf(stderr, "catchup: the replay's parts: %lld calls for %ld ticks; first Receive %.0f ms (most %.1f), pace hook %.0f ms (most %.1f), SoloTick %.0f ms (most %.1f); %lld datagrams (most %lld a pass), partner log %lld of all this copy's so far, %.0f ms (most %.1f)\n",
                         g_stall_watch.calls.load(), g_catch.replay_ticks, g_stall_watch.receive_ms, g_stall_watch.receive_most, g_stall_watch.hook_ms, g_stall_watch.hook_most,
                         g_stall_watch.solo_ms, g_stall_watch.solo_most, g_stall_watch.datagrams, g_stall_watch.pass_most, g_stall_watch.log_pieces, g_stall_watch.log_ms,
                         g_stall_watch.log_most);
        }
        if (TestEnvInt("DC_NETPLAY_TEST_STALL_WATCH", 0) > 0) {
            for (int i = 0; i < 8 && g_stall_watch.magics[i] != 0; i++) {
                std::fprintf(stderr, "catchup: the replay's datagrams: magic %08x: %lld\n", g_stall_watch.magics[i], g_stall_watch.magic_count[i]);
            }
        }
        std::fprintf(stderr, "catchup: the replay's work: %ld shot lines said on the game thread, %ld frames read back from the screen\n",
                     g_catch.replay_lines_said, g_catch.replay_readbacks);
        // (coop-sendstop: from his first tick at her newest pads to the lockstep, what his word there costs: l-local-play
        // -EdgeCloseMs)
        if (g_link.stayer_merge && g_catch.edge_at != std::chrono::steady_clock::time_point{}) {
            std::fprintf(stderr, "catchup: at her newest pads %.0f ms before the lockstep\n",
                         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_catch.edge_at).count());
        }
        if (g_catch.replay_free > 0) {
            std::fprintf(stderr, "netplay: test: the frame budget gave back the replay's %lld frames\n", (long long) g_catch.replay_free);
        }
        g_catch.replay_frame = -1;
    } else {
        g_arrival.lockstep = NowMs(); // coop-offthread
        std::fprintf(stderr, "catchup: lockstep from tick %lld [t %lld]\n", (long long) join, LogMs());
    }
    CoopWorldsBagDump("lockstep"); // coop-p2toan: whose bags the join left (DC_WORLDS_TEST_BAGDUMP)
    NetplayTestLockstep(join);     // coop-fx51b (tests)
    std::snprintf(g_link.status, sizeof g_link.status, "Linked as %s (player %d)", NetplayShownName(g_link.player).c_str(), g_link.player.n());
    g_link.source = coop::kHost; // coop-localfix2: the catch-up is done; the host's again (both copies alike, on this tick)
    g_link.arriving = false;
    // coop-replayseats: the replay's copy set ends with the replay; the live set from here (it stayed the last recorded one, the joiner's
    // own bit missing: the seats' and the bags' parts parted at the first checksum after J)
}
} // namespace
namespace netplay_internal {

// coop-leaverace: the other copy went apart (a split) on a tick this copy has not played yet: it plays on to that tick,
// where its own game splits the same way (the split is in both copies' play), and the Leave alone closes nothing. A
// joiner still replaying the catch-up when the host split just after the lockstep began (o-opening-resync house runs,
// 2026-10-25) closed the link mid-replay and never split. Only with the pads to get there: the joiner's last blob held
// (J known; the ticks from J to the split are the lockstep's first, neutral up to J + delay) or, in the lockstep, the
// host's last inputs as they come. DC_NETPLAY_MUTATE=close_on_leave (twin): the Leave closes at once, as before.
bool PlaysOnToSplit() {
    if (!LinkPeer().peer_left || LinkPeer().peer_apart_at < 0 || g_link.tick >= LinkPeer().peer_apart_at) {
        return false;
    }

    if (g_catch.active && (!TakesState() || g_catch.join_tick < 0)) {
        return false;
    }

    const bool on = !NetplayMutated("close_on_leave");

    if (!LinkPeer().apart_heard) {
        LinkPeer().apart_heard = true;
        // sixlint: the link's other end (a link joins two copies)
        std::fprintf(stderr, "netplay: player %d went apart at tick %lld; this copy, at tick %lld%s, %s\n", LinkPeerPlayer().n(),
                     (long long) LinkPeer().peer_apart_at, (long long) g_link.tick, g_catch.active ? " (still replaying the catch-up)" : "",
                     on ? "plays on to it" : "stops here (close_on_leave)");
    }

    return on;
}
} // namespace netplay_internal
namespace {

bool CatchGiveUpHolds() {
    CatchGiveUp &test = GiveUpTest();

    if (test.player != g_link.player.n() || test.done || !g_catch.active || g_catches_begun != test.nth) {
        return false;
    }
    if (!test.log_from_set) {
        test.log_from_set = true;
        test.log_from = PartnerLogTakenBytes();
        std::fprintf(stderr, "netplay: test: this copy gives its catch-up %d up in %d ms (%s)%s [t %lld]\n", test.nth, test.ms,
                     TakesState() ? "it takes the state" : "it sends its state", TakesState() ? ", held still till then" : "", LogMs());
    }
    return TakesState();
}

bool CatchGiveUpDue() {
    CatchGiveUp &test = GiveUpTest();

    if (test.player != g_link.player.n() || test.done || !g_catch.active || g_catches_begun != test.nth) {
        return false;
    }
    CatchGiveUpHolds(); // (its first line and log mark, if the hold has not run)

    if (std::chrono::steady_clock::now() - g_catch.began < std::chrono::milliseconds(test.ms)) {
        return false;
    }
    test.done = true;
    std::fprintf(stderr, "netplay: test: this copy gives its catch-up up (%llu bytes of the other copy's log came during it) [t %lld]\n",
                 (unsigned long long) (PartnerLogTakenBytes() - test.log_from), LogMs());
    LinkPeer().last_peer_session = 0; // (coop-joinparts: as the host's own giving up of a join has it, CatchLost: its next join is taken)
    Close("this copy gave up the catch-up (the test's)");
    g_catch.active = false;
    return true;
}

// The other copy gone during the catch-up: as the lockstep's wait would decide it.
bool CatchLost() {
    if (CatchGiveUpDue()) {
        return true;
    }
    if (g_catch.refused) { // coop-badpackets
        Close("the state sent to this copy does not read");
        g_catch.active = false;
        return true;
    }

    auto now = std::chrono::steady_clock::now();
    auto quiet = std::chrono::duration_cast<std::chrono::milliseconds>(now - std::max(g_catch.heard, LinkPeer().peer_busy_at)).count();

    // (coop-zonegroups: a copy that died as another arrived: the arriver asks after it as every other wait does (LinkedCheckIn) and plays on alone.
    // It stood behind its loading screen for kLoadWaitMs. DC_NETPLAY_MUTATE=catch_waits_silent (twin))
    COOP_LOCAL_FN(own) static LinkCheck check;
    const long long  word = HeardQuietMs(std::max({g_catch.heard, LinkPeer().peer_busy_at, LinkPeer().word_at}), now);
    const bool       gone = TakesState() && !LinkPeer().peer_left && !NetplayMutated("catch_waits_silent") && LinkedCheckIn(check, g_link.tick, word, kCheckInAfterMs);

    if ((!LinkPeer().peer_left || PlaysOnToSplit()) && quiet <= kLoadWaitMs && !gone) {
        return false;
    }
    check = LinkCheck{};

    // coop-joinreroute (Jep 12-01): a star join the host gave up (its leave from its group, StarJoinsRestartForHostLeave) is taken again under the
    // host's same session (his link never went down): this copy forgets that session as the one it last linked with, or the pieces of its join again
    // were dropped as that link's lingering ones ("a piece dropped unread: Hello not heard", 400+ ticks, the join never done).
    // DC_NETPLAY_MUTATE=gave_up_session_kept (twin): kept, as before.
    if (LinkPeer().peer_gave_up && !g_link.player.host() && !NetplayMutated("gave_up_session_kept")) {
        LinkPeer().last_peer_session = 0;
    }
    Close(LinkPeer().peer_gave_up ? "the other copy gave up the catch-up" : LinkPeer().peer_left ? "the other copy left during the catch-up"
                                                                                        : "the other copy stopped answering during the catch-up");
    g_catch.active = false;
    return true;
}
} // namespace
namespace netplay_internal {

// The host, each tick of a catch-up: the next blob once the last is held and the joiner has replayed it, then a tick
// alone as before. True when the lockstep starts on this tick instead.
// coop-pagediff: the pages alone pay off on a slow link: Steam, or the internet (Tailscale, a public address). On this PC or a
// LAN the whole set goes in about 100 ms, under the cost of the page exchange (its round trip, the arriver's own take, and
// the pages no longer going over during the arriver's load): l-local-play's house-out merge caught up in 709 ms whole and in
// 772-1047 ms by pages on 127.0.0.1. So there it goes whole, as before. The peer as the link knows it (learnt, or the
// configured one, as the diagnostics name it); none: whole; a name, not an address (Tailscale's): by pages.
// DC_NETPLAY_MUTATE=pagediff_always: by pages on any link (the tests on this PC); no_pagediff: whole on any.
bool PageDiffLink() {
    if (NetplayMutated("no_pagediff")) {
        return false;
    }
    if (NetplayMutated("pagediff_always")) {
        return true;
    }
    int queued = 0, rate = 0;

    if (NetSocketQueueOf(LinkSocketPeer(), queued, rate)) {
        return true; // Steam
    }
    const std::string peer = NetSocketLearnsPeer() ? std::string(NetSocketPeerTextOf(LinkSocketPeer())) : Settings().peer;
    unsigned          a = 0, b = 0, c = 0, d = 0;

    if (peer.empty() || peer.rfind("localhost", 0) == 0) {
        return false;
    }
    if (std::sscanf(peer.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4) {
        return true;
    }
    const bool near = a == 127 || a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 169 && b == 254);

    return !near;
}

// coop-pagediff, the host: from the page list or pages to the whole state set (packed as SnapFrameStart packs it).
void PageWhole() {
    std::vector<unsigned char> packed;

    if (NetplayMutated("snap_raw")) {
        packed = *g_snap.raw;
    } else {
        SnapshotPack(*g_snap.raw, packed); // (a failed rebuild, never seen: on the game thread still)
    }
    g_snap.bytes.swap(packed);
    g_snap.parts = (g_snap.bytes.size() + kSnapPartBytes - 1) / kSnapPartBytes;
    g_snap.sent = 0;
    g_snap.mark = kSnapMark;
    g_snap.page_step = 0;
    std::fprintf(stderr, "pagediff: the taker asked for the whole state set: %zu bytes in %zu parts [t %lld]\n", g_snap.bytes.size(), g_snap.parts, LogMs());
}
} // namespace netplay_internal
namespace {

// coop-offthread: a SnapJob's work (its own thread; the game thread's under pack_on_tick). It reads only what it holds.
void SnapJobRun(SnapJob &job) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto       ms_since = [](Clock::time_point at) { return (long long) std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - at).count(); };

    if (job.kind == 1) {
        job.taken_size = job.bytes.size();
        if (job.by_pages) {
            job.raw = std::make_shared<std::vector<unsigned char>>(job.bytes);
        }
        // coop-localfix2 (Jep, 2026-10-26: the arriving copy's black while it catches up): the state set packed for the
        // link (about a third of its size). DC_NETPLAY_MUTATE=snap_raw (twin): sent as it is.
        if (!job.raw_send) {
            const auto                 pack_start = Clock::now();
            std::vector<unsigned char> packed;

            SnapshotPack(job.bytes, packed);
            job.bytes.swap(packed);
            job.pack_ms = ms_since(pack_start);
        }
        // coop-localfix2 test hook (DC_NETPLAY_TEST_SNAP_DUMP=PATH): the whole state set as it would be sent, to measure its compression.
        if (const char *dump = TestEnv("DC_NETPLAY_TEST_SNAP_DUMP"); dump != nullptr) {
            std::ofstream(PathsFromUtf8(dump), std::ios::binary).write(reinterpret_cast<const char *>(job.bytes.data()), (std::streamsize) job.bytes.size());
        }
        // coop-pagediff: the page list goes first (the whole set kept as taken for the pages the taker needs, or its ask).
        if (job.by_pages) {
            const auto                 list_start = Clock::now();
            std::vector<unsigned char> list;

            if (SnapshotPageList(*job.raw, list, &job.list_pages)) {
                SnapshotPack(list, job.list_packed);
                job.list_size = list.size();
                job.listed = true;
            }
            job.list_ms = ms_since(list_start);
        }
    } else if (job.kind == 2) {
        std::vector<unsigned char> diff;

        job.diff_ok = SnapshotPageDiff(*job.raw, job.need, diff, &job.diff_pages);
        if (job.diff_ok) {
            job.diff_size = diff.size();
            SnapshotPack(diff, job.bytes);
        }
    }
    job.work_ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
} // namespace
namespace netplay_internal {

// coop-offthread: starts a SnapJob on a thread of its own; g_snap holds it until SnapJobPoll takes what it made (a new
// session's g_snap = Snap{} lets it go: the thread ends on its own copy of the inputs).
void SnapJobStart(const std::shared_ptr<SnapJob> &job) {
    g_snap.job = job;
    if (NetplayMutated("pack_on_tick")) {
        const auto at = std::chrono::steady_clock::now();

        SnapJobRun(*job);
        job->tick_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count();
        job->done.store(true);
        SnapJobPoll();
        return;
    }
    g_snap_threads++; // coop-cand58: NetplayStopThreads waits for it
    std::thread([job] {
        SnapJobRun(*job);
        job->done.store(true);
        g_snap_threads--;
    }).detach();
}

// coop-offthread: the game thread, each frame start and catch-up tick: a SnapJob done is taken up (the logs as before).
void SnapJobPoll() {
    if (!g_snap.job || !g_snap.job->done.load()) {
        return;
    }
    const std::shared_ptr<SnapJob> job = std::move(g_snap.job);
    const auto                     at = std::chrono::steady_clock::now();

    g_snap.job.reset();
    if (job->kind == 1) {
        g_snap.bytes.swap(job->bytes);
        if (!job->raw_send) {
            std::fprintf(stderr, "catchup: state set packed: %zu of %zu bytes (%lld ms)\n", g_snap.bytes.size(), job->taken_size, job->pack_ms);
        }
        g_snap.parts = (g_snap.bytes.size() + kSnapPartBytes - 1) / kSnapPartBytes;
        if (job->by_pages && job->listed) {
            g_snap.raw = job->raw;
            std::fprintf(stderr, "pagediff: page list of %zu pages: %zu bytes, %zu packed (%lld ms); the whole set packed was %zu\n", job->list_pages, job->list_size,
                         job->list_packed.size(), job->list_ms, g_snap.bytes.size());
            g_snap.bytes.swap(job->list_packed);
            g_snap.parts = (g_snap.bytes.size() + kSnapPartBytes - 1) / kSnapPartBytes;
            g_snap.mark = kPageListMark;
            g_snap.page_step = 1;
        } else if (job->by_pages) {
            g_snap.raw.reset();
            std::fprintf(stderr, "pagediff: no page list: the whole state set\n");
        }
        g_snap.taken = true;
        std::fprintf(stderr, "catchup: snapshot taken at tick %lld: %zu bytes in %zu parts (%lld ms) [t %lld]\n", (long long) g_snap.tick, g_snap.bytes.size(),
                     g_snap.parts, (long long) std::chrono::duration_cast<std::chrono::milliseconds>(at - job->began).count(), LogMs());
        // (x-town-stayermenu reads it: the game thread's share of the take)
        const bool on_tick = NetplayMutated("pack_on_tick");

        std::fprintf(stderr, "catchup: the state set's take held the game thread %.0f ms (its copy %.0f ms); its pack and page list %.0f ms %s\n",
                     job->tick_ms, job->tick_ms - (on_tick ? job->work_ms : 0.0), job->work_ms, on_tick ? "on the game thread" : "on a thread of their own");
        return;
    }
    if (job->kind == 2 && g_snap.page_step == 4) { // (not a whole set asked for meanwhile)
        if (!job->diff_ok) { // (never seen) the whole set instead
            g_snap.whole_asked = true;
            PageWhole();
            return;
        }
        g_snap.bytes.swap(job->bytes);
        g_snap.parts = std::max<std::size_t>(1, (g_snap.bytes.size() + kSnapPartBytes - 1) / kSnapPartBytes);
        g_snap.sent = 0;
        g_snap.mark = kPageDiffMark;
        g_snap.page_step = 3;
        std::fprintf(stderr, "pagediff: sending %zu pages (%zu bytes, %zu packed) of the state set's %zu bytes, in %zu parts (%lld ms) [t %lld]\n", job->diff_pages,
                     job->diff_size, g_snap.bytes.size(), g_snap.raw ? g_snap.raw->size() : 0, g_snap.parts,
                     (long long) std::chrono::duration_cast<std::chrono::milliseconds>(at - job->began).count(), LogMs());
    }
}

// coop-pagediff, the host, its parts all held: the next step (true), or none (false: the pads from S go).
bool PageStep() {
    if (g_snap.page_step == 1) {
        g_snap.page_step = 2;
        std::fprintf(stderr, "pagediff: the page list is over: waiting for the taker's need [t %lld]\n", LogMs());
        return true;
    }
    if (g_snap.page_step == 2) {
        if (g_snap.need_got.empty() || std::find(g_snap.need_got.begin(), g_snap.need_got.end(), false) != g_snap.need_got.end()) {
            return true;
        }
        // coop-offthread: the pages' diff and pack off the game thread (SnapJob kind 2; step 4 while it runs, SnapJobPoll ends it)
        auto job = std::make_shared<SnapJob>();

        job->kind = 2;
        job->began = std::chrono::steady_clock::now();
        job->raw = g_snap.raw;
        job->need = g_snap.need;
        g_snap.page_step = 4;
        SnapJobStart(job);
        return true;
    }
    if (g_snap.page_step == 4) {
        return true; // (the pages' diff under way)
    }
    if (g_snap.page_step == 3) {
        g_snap.page_step = 0;
    }
    return false;
}

long long g_take_last_due = -1; // coop-bodyload: the drawn frame the last state set to send is counted from (ServeArriver)
COOP_LOCAL(g_take_last_due, "this copy's own drawn frames, as g_frames_drawn");

// coop-onesender: an arriver served for one tick, up to the buttons pressed since its state set, by whoever was there first: alone (CatchHostTick) or in a
// group (StarJoinServeOne, in its join's scope). The place to land first, then the state set once a quiet frame comes, then those buttons.
Served ServeArriver(const NetplayHello &hello, std::int64_t tick) {
    const auto now = std::chrono::steady_clock::now();
    bool       answered = LinkPeer().peer_ticking || g_catch.out_id > 1; // (a blob follows one it holds)

    for (std::uint32_t word : g_catch.out_held) {
        answered = answered || word != 0;
    }
    // (the Hellos that said the link may all be lost: again, twice a second)
    if (!answered && now - g_catch.hello_at > std::chrono::milliseconds(500)) {
        g_catch.hello_at = now;
        LinkSend(&hello, sizeof hello);
    }
    SnapJobPoll();
    if (g_snap.on && g_snap.whole_asked && g_snap.mark != kSnapMark && g_snap.raw && !g_snap.raw->empty()) {
        PageWhole(); // (its rebuild from pages failed)
    }
    if (g_catch.out_id == 0) {
        g_snap.on = SnapshotJoinOn() && SnapshotJoinHere();
        if (!g_snap.on) {
            return Served::kNoSet;
        }
        CatchBlob(0, 0, true, -1, true); // the checkpoint alone: the place to land
        g_snap.take_due = true;
        g_snap.due_at = now;
        // coop-bodyload: several who come at once (a game of six starts): a state set a frame (four on one held the player there 54 ms).
        // DC_NETPLAY_MUTATE=takes_one_frame (twin): all on one frame, as before.
        g_snap.due_drawn = NetplayMutated("takes_one_frame") ? g_frames_drawn : std::max<long long>(g_frames_drawn, g_take_last_due + 1);
        g_take_last_due = g_snap.due_drawn;
        if (g_star_blob || !SnapshotTakePrepHeld() || NetplayMutated("prep_at_link")) { // (alone, one made at its tick 0 is kept)
            SnapshotTakePrepare();
        }
        return Served::kBegan;
    }
    if (!g_snap.on) {
        return Served::kPadsDue;
    }
    if (g_snap.refused) {
        return Served::kRefused;
    }
    if (g_snap.pads_begun && g_snap.sent >= g_snap.parts) {
        return Served::kPadsDue;
    }
    if (!CatchOutHeld() || !g_snap.taken) {
        return Served::kOnTheWay;
    }
    if (g_snap.sent < g_snap.parts) {
        const std::size_t at = g_snap.sent * kSnapPartBytes;

        SnapBlob(g_snap.sent, g_snap.parts, g_snap.bytes.data() + at, std::min(kSnapPartBytes, g_snap.bytes.size() - at), g_snap.mark);
        g_snap.sent++;
        return Served::kOnTheWay;
    }
    if (PageStep()) {
        return Served::kOnTheWay; // (the page list is over, the need not yet in, or the pages begin)
    }
    g_snap.pads_begun = true;
    g_catch.sent_to = g_snap.tick;
    CatchBlob(g_snap.tick, tick, false, -1);
    return Served::kPadsBegan;
}

// coop-onesender: whether the arriver has come near enough for the moment the two start together (J), for one served by a player alone or by a group.
struct Near {
    bool         now;
    bool         fallback; // (after a fresh set: kRestartMagic)
    std::int64_t gap;
};
static Near ArriverNear(std::int64_t tick) {
    // coop-localfix2: for her merge (she stayed, he arrives behind his door's fade) the lockstep starts only once he is
    // within the link's delay (or kStayerGapTicks) of her tick, so her copy never waits long on his replay (a 90-tick gap held her frame 0.75 s,
    // l-local-play -HerSeries); after 8 s of closing (a copy too slow to close) the usual gap. DC_NETPLAY_MUTATE=
    // stayer_wide_gap (twin): the usual gap at once.
    if (g_catch.closing_from == std::chrono::steady_clock::time_point{}) {
        g_catch.closing_from = std::chrono::steady_clock::now();
    }
    const bool tight = SourceIsJoiner() && !NetplayMutated("stayer_wide_gap") &&
                       std::chrono::steady_clock::now() - g_catch.closing_from < std::chrono::milliseconds(kStayerTightMs);
    static const bool  no_gap = NetplayMutated("stayer_gap_0");
    static const int   stayer_gap = no_gap ? 0 : TestEnvInt("DC_NETPLAY_TEST_STAYER_GAP", kStayerGapTicks);
    // coop-fx51c test hook (DC_NETPLAY_TEST_JOIN_GAP=N, the host): the lockstep's J named once she is within N ticks, not
    // kJoinGapTicks, so with DC_NETPLAY_TEST_SLOW_LAST_BLOB her last blob holds that much play at the game's pace: the host's
    // first lockstep ticks, and a split among them, come while she still replays every run (w-world-split -SplitAfterJoin on
    // a fixture: its catch-up of some 90 ticks closed in blobs of 2 and the race was never hit).
    static const int   join_gap = TestEnvInt("DC_NETPLAY_TEST_JOIN_GAP", kJoinGapTicks);
    // coop-reds2: after a fresh set (its parts all sent, his word at or past its tick), the close within kFallbackGapTicks:
    // the fallback's one wait (a known exception to merge-no-wait, kRestartMagic).
    const bool         fallback = g_catch.restarts > 0 && g_snap.taken && g_snap.sent >= g_snap.parts && g_catch.caught >= g_catch.restart_tick;
    // coop-closegap (S7d's entrance under the lag profile, 12-03: "52 behind, the gap 8" through 23 blobs, 8 s): his word is a
    // round trip old when it reaches her (her pads out, his replay of them, his word back), and the link's delay stays at its
    // start (2) until the lockstep's own round trips, so past ~130 ms the tight gap was never met and her merge ran on to
    // kStayerTightMs. The tight gap counts from his word's age: two of the round trips her blobs' acknowledgements take (the
    // piece sender's, direct links; none yet or over Steam: as before). Two, because her pads go one blob per acknowledgement:
    // the blob in flight spans one round trip of her ticks, and his word on the one before it comes back a round trip late
    // (seen at 320 ms: "38 behind" on every blob, one round trip 20 ticks). DC_NETPLAY_MUTATE=gap_no_word_age (twin): as before.
    static const bool  no_word_age = NetplayMutated("gap_no_word_age");
    const double       ack_ms = g_catch.out_pieces.pacer.ack_ms;
    const std::int64_t word_age = no_word_age || ack_ms <= 0.0 ? 0 : (std::int64_t) (2.0 * ack_ms * 60.0 / 1000.0 + 0.999);
    // (coop-onesender: a group waits for nobody, so the usual gap does, a slow copy's too. Alone it is tight: the arriver's screen stays black till it is level)
    const std::int64_t gap = g_star_blob ? join_gap : fallback ? kFallbackGapTicks : tight ? (no_gap ? 0 : std::max<std::int64_t>(stayer_gap, g_link.delay) + word_age) : join_gap;
    // coop-soakfix4 (soak seeds 1079, 1135, 1183, 1303, 1367: a rejoin under 90 ticks after the host's recording began
    // again): no word from the joiner yet (caught -1, she has not begun her replay: still in her floor's start event) is
    // no tick of hers, so never "within the gap". Read as tick -1, the host's tick 12 was 13 behind: the catch-up closed
    // at once, the host's first lockstep tick waited for a copy 5 s from landing, and the link dropped (a rejoin's
    // OUT OF SYNC, B2's crash, a hang). DC_NETPLAY_MUTATE=close_on_no_word (twin): as before.
    const bool         heard_word = g_catch.caught >= 0 || NetplayMutated("close_on_no_word");
    // (a fresh set under way: no close by the usual gaps on his 50 ms words of the replay it replaces)
    return {heard_word && tick - g_catch.caught <= gap && (fallback || g_catch.restarts == 0), fallback, gap};
}
bool JoinNear(std::int64_t tick) {
    return ArriverNear(tick).now;
}

// coop-onesender: the buttons pressed since go on as they come, two ticks of them at a time, each once the last is held.
bool ServePadsDue(std::int64_t tick) {
    return CatchOutHeld() && tick - g_catch.sent_to >= 2;
}

bool CatchHostTick() {
    CostScope cost{g_costs.catch_ms};
    Receive();

    if (CatchLost()) {
        return false;
    }
    // coop-zonegroups: two apart merging, and the one whose state goes walks out of the place before the other holds it: the merge is off, each
    // plays on where it is. The other was taken along out of the house it had just come into. DC_NETPLAY_MUTATE=merge_follows_source (twin)
    // (by the place it was in as the link began, not the checkpoint's: a floor come to in its walk-in has the floor before's end for a checkpoint,
    // so every merge there was off at once, again and again)
    if (!g_catch.star_join && CoopWorldsApart() && LinkPeer().peer_hello.start_mode != kJoinAsks && g_snap.on && !g_snap.pads_begun && g_catch.place != -1 &&
        CoopWorldsPlaceWord() != g_catch.place && !NetplayMutated("merge_follows_source")) {
        LinkPeer().last_peer_session = 0; // (its next link is taken, as after any catch-up given up)
        CloseGroupOver("this copy left the place they were to meet in");
        g_catch.active = g_snap.on = g_snap.take_due = false;
        return false;
    }

    std::int64_t tick = g_link.tick;

    const bool   held = g_catch.out_id == 0 && CatchServeHeldTest(tick);
    const Served served = !held ? ServeArriver(g_link.my_hello, tick) : Served::kPadsDue;

    if (held) {
        // (coop-joinsums test hook, DC_NETPLAY_TEST_TAKE_AT_MERGE: the merge's checkpoint not sent yet; this copy plays on and records)
    } else if (served == Served::kNoSet) {
        // (no set can be taken here: alone, its recording goes back to its place's start, and the arriver plays it all)
        if (!g_solo.replay && !g_catch.star_join) {
            MembersAlikeFrom(tick, g_link.source, "the pads from tick 0");
        }
        CatchBlob(0, tick, true, -1);
    } else if (served == Served::kRefused && !g_snap.pads_begun) {
        if (CatchOutHeld()) { // (as above)
            g_snap.pads_begun = true;
            g_catch.sent_to = 0;
            CatchBlob(0, tick, false, -1);
            std::fprintf(stderr, "catchup: the joiner refused the snapshot: the pads from tick 0 instead\n");
        }
    } else if (served != Served::kPadsDue && served != Served::kRefused) {
        if (served == Served::kBegan) {
            std::fprintf(stderr, "catchup: the join goes by snapshot: the checkpoint first, the state set once a quiet frame comes\n");
        }
    } else if (PadsHoldTest()) {
        // coop-catchuploss test hook: the pads after the first held once (a lossy link's late blob)
    } else if (g_catch.join_tick < 0 && g_catch.test_close_at > tick && TestEnvOn("DC_NETPLAY_TEST_CLOSE_ON_CHECKSUM")) {
        // coop-p2tick test hook: held for its checksum tick (above)
    } else if (g_catch.join_tick < 0 && (ServePadsDue(tick) || (g_catch.test_close_at == tick && CatchOutHeld()))) {
        // coop-localfix2: her merge's pads go on as they come (a blob each 2 ticks once the last is held, his word of how far he is each 8 ms while he waits), not only once he
        // has replayed the last: waiting on his reply each time held his replay to her own pace (61 ticks a second, 9.8 s).
        const Near         at = ArriverNear(tick);
        const bool         fallback = at.fallback;
        const std::int64_t gap = at.gap;
        bool               last = at.now || g_catch.test_close_at == tick;

        // coop-p2tick test hook (DC_NETPLAY_TEST_CLOSE_ON_CHECKSUM=1, the sender): a close due off a checksum tick moves to the next
        // one (no blob till then), so J falls on a compared tick every run, not 1 join in 15 (l-lobby-join-sumtick).
        if (static const bool on_sum = TestEnvOn("DC_NETPLAY_TEST_CLOSE_ON_CHECKSUM"); on_sum && last && tick % kChecksumTicks != 0) {
            g_catch.test_close_at = (tick / kChecksumTicks + 1) * kChecksumTicks;
            last = false;
            std::fprintf(stderr, "catchup: test: the close due at tick %lld moved to checksum tick %lld\n", (long long) tick, (long long) g_catch.test_close_at);
        }

        // coop-b9arrive test hook (DC_NETPLAY_TEST_CLOSE_AFTER_FLOOR=1, x-entrwin -Case p2late): her merge's close (she sends) held
        // until her walk-in is over and she has played 2 ticks: her walk-in ends between the merge's start and its lockstep, as on Jep's
        // rc1 B9 (his arrival late in her walk-in over the internet: her floor start fell inside the catch-up).
        if (static const bool after_floor = TestEnvOn("DC_NETPLAY_TEST_CLOSE_AFTER_FLOOR"); after_floor && SendsState() && g_link.stayer_merge && last) { // (the stayer's own close: she sends)
            COOP_LOCAL_FN(test) static std::int64_t started_at = -1;

            if (mode != GAME_MODE_DUNGEON || !CoopPlainPlay() || BtEventMode != 0) { // (her walk-in, its script, still on)
                started_at = -1;
                last = false;
            } else if (started_at < 0 || tick < started_at) {
                started_at = tick;
                last = false;
            } else if (tick < started_at + 2) {
                last = false;
            } else {
                std::fprintf(stderr, "catchup: test: her close held past her walk-in (tick %lld, her play from %lld)\n", (long long) tick, (long long) started_at);
            }
        }

        // (coop-joinbudget: a blob of pads sent before her word reached the last one's end, x-floor-join -Seamless's check of
        // the stream)
        if (!SourceIsJoiner() && g_catch.caught < g_catch.sent_to) {
            std::fprintf(stderr, "catchup: pads streamed: ticks %lld to %lld before her word reached %lld (her word %lld)\n", (long long) g_catch.sent_to,
                         (long long) tick, (long long) g_catch.sent_to, (long long) g_catch.caught);
        }
        if (!SourceIsJoiner() && CoopDebug()) { // (coop-joinbudget: the host's own join's close, under DC_COOP_DEBUG)
            std::fprintf(stderr, "catchup: closing at the host's tick %lld, her word %lld (%lld behind, the gap %lld) [t %lld]\n", (long long) tick, (long long) g_catch.caught,
                         (long long) (tick - g_catch.caught), (long long) gap, LogMs());
        }
        if (SourceIsJoiner()) {
            std::fprintf(stderr, "catchup: closing at her tick %lld, his word %lld (%lld behind, the gap %lld) [t %lld]\n", (long long) tick, (long long) g_catch.caught,
                         (long long) (tick - g_catch.caught), (long long) gap, LogMs());
        }

        CatchBlob(g_catch.sent_to, tick, false, last ? tick : -1);

        if (last) {
            g_close_watch = CloseWatch{120, fallback};
            if (fallback) {
                std::fprintf(stderr, "catchup: the fallback's close at tick %lld, his word %lld (%lld behind): this copy waits on his last ticks once\n",
                             (long long) tick, (long long) g_catch.caught, (long long) (tick - g_catch.caught));
            }
            EnterLockstep(tick);
            CatchSend();
            return true;
        }
    }

    CatchSend();
    std::snprintf(g_link.status, sizeof g_link.status, "Player 2 is joining");
    SoloTick();
    g_last_tick_ms = NowMs();
    return false;
}
} // namespace netplay_internal
namespace {

void SayCaught(std::int64_t tick) {
    Busy caught{};

    caught.magic = kCaughtMagic;
    caught.player = (std::uint32_t) g_link.player.n();
    caught.session = g_link.session;
    caught.unused = (std::uint32_t) tick;
    LinkSend(&caught, sizeof caught);
    g_catch.said = std::chrono::steady_clock::now();
    // coop-b4arrive: and, with each, what this copy's screen showed of its own arrival before the state set landed (the host's
    // close needs a word of hers first, so the last blob has it)
    if (g_catch.entrance_shown >= 0) {
        Busy shown = caught;

        shown.magic = kEntranceShownMagic;
        shown.unused = (std::uint32_t) g_catch.entrance_shown;
        LinkSend(&shown, sizeof shown);
    }
}

// The joiner, each tick of a catch-up: leave for the checkpoint once it is whole; from the first tick there, the host's
// pads, as fast as the game runs them (NetplayCatchingUp); out of pads, say so and wait for the next blob. True when the
// lockstep starts on this tick.
// Test hook (DC_NETPLAY_TEST_REPLAY_FREE=1): the joiner's replay frames do not count against its --frames budget,
// given back as they run. The replay is as long as the host's lead, which grows the later the joiner gets to Join (its
// boot under load), and a title-join test's joiner spent its whole budget catching up and never synced
// (n-debug-start-pick-town: the host 2227+ ticks ahead, 2026-10-24). Mutation replay_counts: the old budget.
void ReplayFree() {
    static const bool on = TestEnvOn("DC_NETPLAY_TEST_REPLAY_FREE");

    if (!on || g_catch.replay_frame < 0 || NetplayMutated("replay_counts")) {
        return;
    }

    std::int64_t now = dc::app::GameFrameCount();
    dc::app::GameExtendFrameBudget(now - g_catch.replay_frame);
    g_catch.replay_free += now - g_catch.replay_frame;
    g_catch.replay_frame = now;
}

double SinceMs(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

// coop-desync33 test hook (DC_NETPLAY_TEST_REPLAY_LAST_WAITS=MS, a star joiner): its replay holds before its last tick (J - 1) till the host's
// word of the group's next change, past J, has come in its catch-up (at most MS ms): test_sixsplit's 3+3 race (the earlier of two joins a few
// ticks apart hearing the later one's J first, one run in 5-6), every run.
static bool ReplayLastHolds(std::int64_t tick) {
    static const int                             ms = TestEnvInt("DC_NETPLAY_TEST_REPLAY_LAST_WAITS", 0);
    COOP_LOCAL_FN(own) static std::int64_t                          held_for = -1;
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point since{};

    if (ms <= 0 || !g_catch.star_join || g_link.player.host() || g_catch.star_join_at < 0 || tick != g_catch.star_join_at - 1) {
        return false;
    }
    const auto entries = MembersEntries(); // (R1 step 2: the schedule this replay has built)
    const bool heard = std::any_of(entries.begin() + 1, entries.end(), [](const auto &w) { return w.first > g_catch.star_join_at; });

    if (held_for != g_catch.star_join_at) {
        held_for = g_catch.star_join_at;
        since = std::chrono::steady_clock::now();
    }
    const double waited = SinceMs(since);

    // (R1 step 3: no host's word reaches a replay any more: a later change is in the schedule it replays, applied on its tick, or it is
    // a command past J. A held replay applies nothing, so holding cannot bring one: the hook says which it is and holds no more, as a
    // stall of 1.5 s here had the host hold a starved pane in test_sixsplit's game of six.)

    if (COOP_LOCAL_FN(log) static std::int64_t said = -1; said != g_catch.star_join_at) {
        said = g_catch.star_join_at;
        std::fprintf(stderr, "catchup: test: the replay held before its last tick %lld (J %lld) %.0f ms: %s\n", (long long) tick,
                     (long long) g_catch.star_join_at, waited, heard ? "a later change in its schedule already" : "no later change in its schedule");
    }
    return false;
}
} // namespace
namespace netplay_internal {

// coop-onesender test hook (DC_NETPLAY_TEST_LONE_START_LATE=MS): this copy's joins that a lone player serves start that much after the first one's last blob at
// the earliest. It waits in CatchJoinTick's own wait for pads: a tick answered with "not yet" there would play this copy's game on, past the sender's.
static bool TestStartLate() {
    static const int late = TestEnvInt("DC_NETPLAY_TEST_LONE_START_LATE", 0);

    if (late < 0) { // (a slow PC: every join's start, however it is served, is -MS late)
        g_catch.test_late_from = g_catch.test_late_from < 0 ? NowMs() : g_catch.test_late_from;
        return NowMs() - g_catch.test_late_from < -late;
    }
    if (late <= 0 || !g_catch.joiner_rests) {
        return false;
    }
    static const auto from = std::chrono::steady_clock::now();

    return SinceMs(from) < late;
}

bool CatchJoinTick() {
    StallWatchStart();
    StallWatchScope watch_scope;
    const auto      receive_from = std::chrono::steady_clock::now();

    const long long datagrams_from = LinkPeer().heard_datagrams;

    StallWhere("the first Receive");
    g_stall_watch.receive_from = NowMs();
    Receive();
    g_stall_watch.receive_from = 0;
    g_stall_watch.receive_ms += SinceMs(receive_from);
    g_stall_watch.receive_most = std::max(g_stall_watch.receive_most, SinceMs(receive_from));
    g_stall_watch.datagrams += LinkPeer().heard_datagrams - datagrams_from;
    g_stall_watch.pass_most = std::max(g_stall_watch.pass_most, (long long) LinkPeer().heard_datagrams - datagrams_from);
    g_catch.walk_wait = false;
    StallWhere("CatchJoinTick's start");

    if (CatchLost()) {
        return false;
    }
    if (CatchGiveUpHolds()) { // (coop-catchupdrop's test hook: a stuck catch-up; Busy as the "not walking yet" wait's)
        COOP_LOCAL_FN(own) static auto busy_at = std::chrono::steady_clock::now();

        if (std::chrono::steady_clock::now() - busy_at > std::chrono::seconds(1)) {
            Busy busy{kBusyMagic, (std::uint32_t) g_link.player.n(), g_link.session, 0};

            LinkSend(&busy, sizeof busy);
            busy_at = std::chrono::steady_clock::now();
        }
        return false;
    }

    std::snprintf(g_link.status, sizeof g_link.status, "Joining player 1: catching up");

    if (!g_solo.left) {
        if (g_solo.checkpoint.empty()) {
            return false;
        }

        g_solo.left = true;
        g_solo.due = true;
        g_link.resync_state = g_solo.checkpoint;
        // coop-snapjoin: the host's state set follows and this copy is in the checkpoint's place already (her own way onto
        // his floor, into his building or town): it lands where it stands, and the apply puts his state over it, with no
        // load of the zone she is in (Jep's 2026-10-25: from the first scene to both on floor 1 "the zone must never
        // reset"). DC_NETPLAY_MUTATE=snap_land_reload (twin): she leaves for the checkpoint's map and loads it again.
        // Until the first part of the state set comes, this copy plays on where it is: the host may yet send the pads from
        // tick 0 instead (a scene under way on its side), and those replay from the checkpoint's load.
        const bool land_here = g_snap.expected && InCheckpointZone() && !NetplayMutated("snap_land_reload");

        if (land_here && g_snap.in_total == 0 && g_catch.have_to <= 0) {
            ApplyPrepareOnce(); // coop-firsttick: it lands here, the set to come: prepared while its parts come
            g_solo.left = false;
            g_solo.due = false;
            return false;
        }
        if (!CoopWorldsJoinWaitTaken(land_here)) { // coop-joinbuilds: it waited for its player to walk: their changes to the host first
            g_catch.walk_wait = !NetplayMutated("wait_pads_neutral");
            g_solo.left = false;
            g_solo.due = false;
            return false;
        }
        if (land_here && g_snap.in_total > 0) {
            g_catch.land_here = true;
            ZoneLeaveLog(RestartTarget(mode, MapNo, selectMapNo), "join: the host's snapshot lands over this copy where it stands", "CatchJoinTick", true);
            std::fprintf(stderr, "catchup: this copy is in the checkpoint's place already (mode %d, map %d, floor %d, building %d): it lands here\n", (int) mode,
                         (int) MapNo, UserStatus != nullptr ? (int) UserStatus->cur_floor : -1, CheckpointBuilding(g_solo.checkpoint));
            return false;
        }
        // coop-bldgsnap: in the checkpoint's town and building but not walking yet (her own door into it still opening, the
        // room's start event, a talk): she plays on until she walks there, then lands (w-town-apart -Case outback: linked as
        // she went back in, she left for the town and came in again by his door). DC_NETPLAY_MUTATE=snap_no_settle (twin).
        // (Not once the host sends the pads from tick 0 instead: those replay from the checkpoint's own load.)
        if (g_snap.expected && (g_catch.have_to <= 0 || g_snap.in_total > 0) && InCheckpointPlace() && !NetplayMutated("snap_no_settle") && !NetplayMutated("snap_land_reload")) {
            COOP_LOCAL_FN(own) static std::int64_t said = -1;

            if (said != (std::int64_t) g_link.session) {
                said = (std::int64_t) g_link.session;
                std::fprintf(stderr, "catchup: this copy is in the checkpoint's place, not walking yet: it lands once it walks\n");
                g_catch.walk_wait_said = std::chrono::steady_clock::now();
            }
            // coop-pt1106-lockup (Jep's 2026-11-06 playtest, P1's menu open as his merge by her state linked: "locked up", no
            // dump): the link's up, so the game reads g_link.routed, Neutral from the link's start until the lockstep. What
            // ends by itself (a door, a start event) came to its walk; his menu waits for a press that never reached it, so
            // he never walked, never landed, and her Busy-fed catch-up ran on till he closed the game. He plays on with his
            // own pad till he lands. DC_NETPLAY_MUTATE=wait_pads_neutral (twin): Neutral, as before.
            g_catch.walk_wait = !NetplayMutated("wait_pads_neutral");
            if (std::chrono::steady_clock::now() - g_catch.walk_wait_said > std::chrono::seconds(10)) {
                g_catch.walk_wait_said = std::chrono::steady_clock::now();
                std::fprintf(stderr, "catchup: still not walking: mode %d, town mode %d, task %d, interior %d, event %d, have to tick %lld\n", (int) mode, (int) ::GameMode,
                             (int) gameTask, (int) EdInteriorFlag, (int) BtEventMode, (long long) g_catch.have_to);
            }
            // coop-localfix (a floor's long event or a knockout as he arrived, 2026-10-26: the host closed the link after
            // kLoadWaitMs of nothing heard): a Busy each second keeps the host waiting while this copy plays on to its landing.
            COOP_LOCAL_FN(own) static auto busy_at = std::chrono::steady_clock::now();

            if (std::chrono::steady_clock::now() - busy_at > std::chrono::seconds(1) && !NetplayMutated("wait_no_busy")) {
                Busy busy{kBusyMagic, (std::uint32_t) g_link.player.n(), g_link.session, 0};

                LinkSend(&busy, sizeof busy);
                busy_at = std::chrono::steady_clock::now();
            }
            g_solo.left = false;
            g_solo.due = false;
            return false;
        }
        LeaveForState(g_solo.checkpoint, g_snap.expected ? "join: catching up to the host's checkpoint (snapshot expected, this copy not in its zone)"
                                                        : "join: catching up to the host's checkpoint (its pads replay from there)", "CatchJoinTick");
        CarriedPut(g_solo.checkpoint); // coop-fishjoin: the checkpoint's carried parts (Checkpoint), as a resync puts its own after LeaveForState
        std::fprintf(stderr, "catchup: leaving for the checkpoint's map %lld\n", (long long) g_link.resync_target);
        return false;
    }

    if (!g_solo.on) {
        if (!g_solo.due || !(g_catch.land_here || AtCheckpointPlace())) {
            return false;
        }

        g_solo.on = true;
        g_solo_starts++;
        g_floor_started = false;
        g_link.tick = 0;
        LinkPadsRest(false);
        std::fprintf(stderr, "catchup: replay from tick 0 in map %d%s\n", (int) MapNo, CheckpointFloor(g_solo.checkpoint) >= 0 ? " (the floor's start)" : "");
        if (g_snap.expected) { // coop-firsttick: landed after a load, the set to come (ApplyPrepareOnce)
            ApplyPrepareOnce();
        }

        // coop-localfix2: the random state the host's recording had at its tick 0 (SoloTick puts it in the checkpoint).
        if (g_solo.checkpoint.size() >= sizeof(ResyncHeader) && !NetplayMutated("tick0_rand_own")) {
            ResyncHeader header;

            std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
            if (header.rand != PortRandState()) {
                std::fprintf(stderr, "catchup: tick 0's random state is the host's %08x (this copy's was %08x)\n", header.rand, PortRandState());
                PortRandSetState(header.rand);
            }
        }

        // coop-housemerge: the bags home for tick 0 itself: the frames before it (apart, not yet replaying) had her bag in
        // the game's pack, and the worlds' tick puts it back only after this tick's play, so a gift on the host's first
        // tick (the mayor's, at his house's start) went into her bag here (house-after, 2026-10-25).
        // DC_NETPLAY_MUTATE=swapped_tick0 (twin): as before.
        if (!NetplayMutated("swapped_tick0")) {
            CoopWorldsBagsBack();
        }
        g_catch.replay_began = std::chrono::steady_clock::now();
        g_catch.replay_frame = dc::app::GameFrameCount();
        g_catch.replay_free = 0;
        g_catch.replay_wait_ms = g_catch.replay_rest_ms = 0.0;
        g_catch.replay_waits = g_catch.replay_ticks = 0;
        g_catch.replay_lines_said = g_catch.replay_readbacks = 0;
        g_catch.edge_at = {};
        g_catch.replay_left = {};
        g_stall_watch.replaying = true;
    }
    ReplayFree();
    StallWhere("the state set's wait");

    // coop-snapshot stage 4: while the host's state set is arriving or waits for the frame start that puts it back, no
    // tick plays (the pads from S would otherwise play from tick 0).
    auto snap_pending = [] {
        return g_snap.apply_due || (g_snap.in_total > 0 && g_snap.in_parts < g_snap.in_total && !g_snap.applied) ||
               ((g_snap.list_in || g_snap.asked_whole) && !g_snap.applied && !g_snap.said_refused); // coop-pagediff
    };

    if (snap_pending()) {
        return false;
    }

    StallWhere("the wait for pads");
    std::int64_t tick = g_link.tick;
    auto         start = std::chrono::steady_clock::now();
    auto         pumped = start;
    bool         waited = false;

    for (;;) {
        if (tick == g_catch.join_tick && !TestStartLate()) {
            EnterLockstep(tick);
            return true;
        }

        if (snap_pending()) {
            return false;
        }

        if (tick < g_catch.have_to && !ReplayLastHolds(tick)) {
            break;
        }

        auto now = std::chrono::steady_clock::now();

        waited = true;

        // (coop-inlinetwin test hook DC_NETPLAY_TEST_NO_PADS_WORD=1: in her merges after the first link no word out of pads,
        // as when he never runs out. Not the first link's: its lockstep is the test's mode.)
        static const bool no_pads_word = TestEnvOn("DC_NETPLAY_TEST_NO_PADS_WORD");

        if (now - g_catch.said > std::chrono::milliseconds(g_link.stayer_merge && !NetplayMutated("stayer_wide_gap") ? 8 : 100)) { // coop-localfix2: her merge waits on word of each tick he has
            if (!(g_link.stayer_merge && no_pads_word && g_links_up >= 2)) {
                SayCaught(tick);
            }
        }

        if (now - pumped > std::chrono::milliseconds(100)) {
            SDL_PumpEvents();
            pumped = now;

            if (SDL_HasEvent(SDL_EVENT_QUIT)) {
                Close("this copy is closing");
                return false;
            }
        }
        if (QaStopInWait()) {
            Close("this copy is stopping (the test's stop file)");
            return false;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        Receive();

        if (CatchLost()) {
            return false;
        }
    }

    if (waited) {
        g_catch.replay_waits++;
        g_catch.replay_wait_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
    // A word each 500 ms while replaying keeps the host hearing of this copy. Not in her merge (coop-lockgap, 2026-11-01): her
    // blobs' acknowledgements keep the link heard there, and a word from mid-replay (60-130 behind under load, his replay at
    // 64-100 ticks a second) was his first word past the state set's tick, so her close counted a run of 2-tick blobs before
    // the word that ends it (l-local-play -HouseOutCross under 15 other copies). His first word is now the one he says out of
    // pads. DC_NETPLAY_MUTATE=keepalive_word (twin): the word goes on in her merge, each 8 ms (the wait's own) so it lands
    // mid-replay at any load, not only when the replay outlasts 500 ms.
    // coop-inlinetwin (kEdgeWordTicks): in her merge, his word as he plays her newest pads. DC_NETPLAY_MUTATE=edge_word_late
    // (twin, coop-sendstop): only 5 s after he first plays them, so the merge still closes (with the test hook, nothing else
    // would) and the test's mode holds, but late.
    static const bool keepalive_word = NetplayMutated("keepalive_word");
    static const bool edge_word_late = NetplayMutated("edge_word_late");
    const auto        now = std::chrono::steady_clock::now();
    const bool        at_edge = g_link.stayer_merge && g_catch.have_to - tick <= kEdgeWordTicks;

    if (at_edge && g_catch.edge_at == std::chrono::steady_clock::time_point{}) {
        g_catch.edge_at = now;
    }
    const bool keepalive = !g_link.stayer_merge || keepalive_word || g_catch.restarts_asked > 0; // (coop-reds2: after an ask, each 50 ms)
    const bool edge = at_edge && (!edge_word_late || now - g_catch.edge_at >= std::chrono::seconds(5));

    if ((keepalive || edge) && now - g_catch.said > std::chrono::milliseconds(g_catch.restarts_asked > 0 ? 50 : g_link.stayer_merge ? 8 : 500)) {
        SayCaught(tick);
    }

    // coop-reds2 (kRestartMagic): his lag over the window; not gaining enough to close in kFallbackCloseMs, a fresh state set.
    static const bool fallback_off = NetplayMutated("no_replay_fallback");
    // coop-catchuploss (S7d's entrance under the lag profile, 12-03: "59 ticks behind (23 1.3 s ago, -26.8 a second)" on the
    // tick blob 30 landed, his replay at blob 29's end): this check runs only once a pad is here, so a replay that ran out of pads
    // (the sender's blobs a round trip apart, one late by a lost piece's overdue time) was sampled as the next blob landed, and
    // the pads just landed counted as replay lag: a blob bigger than the last sampled one read as not gaining, and a fresh state
    // set (7 MB over the lossy link, 18 s) replaced a replay that was keeping up. A replay that waited on pads had replayed all it
    // held: the window starts again from here. DC_NETPLAY_MUTATE=starved_lag (twin): sampled at the landing, as before.
    static const bool starved_lag = NetplayMutated("starved_lag");

    if (waited && !starved_lag) {
        g_catch.lag_at_from = -1;
    }

    if (!fallback_off && g_snap.applied && g_catch.join_tick < 0 && !g_catch.restart_waiting) {
        const std::int64_t lag = g_catch.have_to - tick;

        if (g_catch.lag_at_from < 0) {
            g_catch.lag_from = now;
            g_catch.lag_at_from = lag;
        } else if (now - g_catch.lag_from >= std::chrono::milliseconds(kFallbackWindowMs)) {
            const double seconds = std::chrono::duration<double>(now - g_catch.lag_from).count();
            const double gain = (double) (g_catch.lag_at_from - lag) / seconds; // ticks a second
            const bool   closes = lag <= kFallbackGapTicks || (gain > 0.0 && (double) (lag - kFallbackGapTicks) / gain * 1000.0 <= kFallbackCloseMs);

            if (!closes) {
                g_catch.restart_waiting = true;
                g_catch.restarts_asked++;
                g_catch.restart_said = {};
                std::fprintf(stderr, "catchup: this copy's replay is not gaining on the sender: %lld ticks behind (%lld %.1f s ago, %.1f a second): asking for a fresh state set (fallback %d) [t %lld]\n",
                             (long long) lag, (long long) g_catch.lag_at_from, seconds, gain, g_catch.restarts_asked, LogMs());
            }
            g_catch.lag_from = now;
            g_catch.lag_at_from = lag;
        }
    }
    if (g_catch.restart_waiting && now - g_catch.restart_said > std::chrono::milliseconds(200)) {
        Busy ask{kRestartMagic, (std::uint32_t) g_link.player.n(), g_link.session, (std::uint32_t) tick};

        LinkSend(&ask, sizeof ask);
        g_catch.restart_said = now;
    }

    // coop-loadreds (test-time plan WS5, train 52: l-local-play-houseout~keepalive passed under load, its mutation unseen): test
    // hook DC_NETPLAY_TEST_REPLAY_TPS=N holds his replay to N ticks a second on a fixed clock, the pace of a busy PC (64-100 a
    // second, the comment above). Unheld, his replay of a fixture's merge is some 12 ticks in 0.1-0.2 s, and whether a word from
    // mid-replay costs her a third blob went by the PC's timing: 3 alone (the twin's FAIL), 2 beside other copies. N stays over
    // her 60 a second, or his replay never reaches her.
    static const int replay_tps = TestEnvInt("DC_NETPLAY_TEST_REPLAY_TPS", 0);

    StallWhere("the replay pace hook");
    const auto hook_from = std::chrono::steady_clock::now();

    if (replay_tps > 0) {
        COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point due{};
        const auto                                   at = std::chrono::steady_clock::now();

        if (at - due > std::chrono::seconds(1)) { // (a new replay)
            due = at;
        }
        std::this_thread::sleep_until(due);
        due += std::chrono::microseconds(1000000 / replay_tps);
    }

    g_stall_watch.hook_ms += SinceMs(hook_from);
    g_stall_watch.hook_most = std::max(g_stall_watch.hook_most, SinceMs(hook_from));
    StallWhere("SoloTick");
    const auto solo_from = std::chrono::steady_clock::now();

    g_catch.replay_ticks++;
    SoloTick();
    g_stall_watch.solo_ms += SinceMs(solo_from);
    g_stall_watch.solo_most = std::max(g_stall_watch.solo_most, SinceMs(solo_from));
    g_stall_watch.ticks++;
    StallWhere("past the replay tick");
    g_last_tick_ms = NowMs();
    g_catch.replay_left = std::chrono::steady_clock::now();
    return false;
}
} // namespace netplay_internal

// The joiner replaying the host's pads with more held: its ticks skip the wait for the next display boundary.
bool NetplayCatchUnderWay() {
    return g_catch.active;
}

coop::MaybePlayer NetplayCatchSourceTaken() {
    return g_link.up && g_catch.active && TakesState() ? coop::MaybePlayer(g_link.source) : coop::MaybePlayer();
}

// coop-stayer36: this copy is the arriver at a stayer's merge, not landed yet (from the link's start to its lockstep: g_link.arriving).
bool NetplayArrivingNow() {
    return g_link.up && (g_link.arriving || LoneJoinRests());
}

// coop-pt1106-lockup: in the catch-up's place, playing on till it walks and lands (the test hook's clock; its twin's too).
bool NetplayCatchWaitsToWalk() {
    return g_catch.active && !g_solo.on && g_catch.walk_wait_said != std::chrono::steady_clock::time_point{};
}

// DC_NETPLAY_MUTATE=catch_log_paused (twin): moving for the whole catch-up (the partner log waits it out), as before.
bool NetplayCatchMoving() {
    constexpr int kCatchMovingMs = 500;

    if (!g_catch.active) {
        return false;
    }
    if (NetplayMutated("catch_log_paused")) {
        return true;
    }
    if (SendsState()) {
        return !g_catch.out.empty() && !CatchOutHeld();
    }
    // (coop-small1: a blob's pieces reach the game thread whole, so the receiver thread's last piece counts too)
    return std::chrono::steady_clock::now() - g_catch.piece_at < std::chrono::milliseconds(kCatchMovingMs) ||
           (CatchReceiverOn() && NowMs() - CatchReceiverPieceMs() < kCatchMovingMs);
}

bool NetplaySnapshotApplied() {
    return TakesState() && g_catch.active && g_snap.applied;
}

// v0.3 playtest 2 (G2, Jep 11-30; never-see-Toan): a snapshot joiner running the host's checkpoint, the state set not taken yet: the
// checkpoint holds the save's story, not the members' words, so what the game's player plays is not known on this copy till the take.
bool NetplaySnapshotAwaited() {
    return TakesState() && g_catch.active && g_snap.expected && !g_snap.applied;
}

bool NetplaySnapshotAvailable() {
    return SnapshotLayoutPinned() && !NetplayMutated("no_snapshot");
}

// coop-linkrace: the session the other copy's last Hello gave (0: none heard yet), for coop-worlds' test hooks.
std::uint32_t NetplayPeerHelloSession() {
    return LinkPeer().peer_hello.session;
}

// coop-stayerhello (train 49, x-floor-join-reverse-latefall every run): whether the stayer bit this copy's Hellos give is
// the one it has now. Her copy, alone on the floor first, became the stayer only as his presence said he arrived (there
// first), and the merge started in that frame: her last Hello still said 0, both copies went by it (HeardHello), and his
// state reloaded hers. Not said yet: a Hello saying it goes now, ahead of the ready presence that MergeReady's caller sends
// (the same socket, so the other copy holds it before it can link on that presence). No frame is held: a merge held back
// let his copy play on past its arrival into its next floor event, and x-floor-join-reverse-start parted (OUT OF SYNC).
// DC_NETPLAY_MUTATE=merge_before_stayer_hello (twin): none, and apart the half-second Hellos keep a bit that became 1 out (Listen).
// coop-areacard (option 5, Jep 2026-11-09): the arriver waited 0.2-0.7 s with both copies ready before its merge began. The
// cause: a copy starts the merge's link only in a frame in which a Hello of the other's came (peer_hello_got is that frame's
// alone), and Hellos go on a half-second clock; the ready word goes by presence, at once. So both copies ready, the link
// waited for the other's next timed Hello: 0-500 ms, and a second wait of up to 500 ms when the host was ready last (her
// copy links only on the host's link, the host only on her Hello). Now a copy whose ready word changes, or which hears the
// other's turn ready while it is, sends a Hello at once (on the next listening pass), so the other links on it.
// DC_NETPLAY_MUTATE=ready_hello_timed (twin): the timed Hellos alone, as before.
void NetplayHelloNow() {
    if (g_link.up || NetplayMutated("ready_hello_timed")) {
        return;
    }
    if (!g_hello_asked && CoopDebug()) {
        NetplayTiming("a Hello goes now (the merge's ready word changed)");
    }
    g_hello_asked = true;
    g_link.hello_due = std::chrono::steady_clock::now();
}

void NetplayHelloSaysStayer() {
    if (g_link.up || NetplayMutated("merge_before_stayer_hello")) {
        return;
    }

    NetplayHello hello = HelloMake(false);

    // (coop-entrwin: and its place in a floor's entrance window, which the host's entrance word reads from this Hello)
    if (g_link.sent_hello_set && g_link.sent_hello.session == hello.session && g_link.sent_hello.stayer == hello.stayer &&
        g_link.sent_hello.walk_in == hello.walk_in && g_link.sent_hello.walk_gap == hello.walk_gap && g_link.sent_hello.arrival_cut == hello.arrival_cut) {
        return;
    }

    std::fprintf(stderr, "netplay: this copy's stayer bit is now %d, its last Hello said %d: a Hello says so before the merge\n", (int) hello.stayer,
                 g_link.sent_hello_set ? (int) g_link.sent_hello.stayer : -1);
    LinkSend(&hello, sizeof hello);
    g_link.sent_hello = hello;
    g_link.sent_hello_set = true;
    g_link.hello_due = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
}

bool NetplayPeerFirstLink() {
    return !g_link.up && LinkPeer().peer_hello_got && LinkPeer().peer_hello.first_link != 0;
}

bool NetplayPeerLinking() {
    // Test hook (DC_NETPLAY_TEST_PEER_LINKING_WINDOW_S=N): the window is N s, not 2 (w-world-split -LinkSecond: a split
    // however long after the link is one inside the window, so a stamp the split kept is always still in it).
    static const int window_s = TestEnvInt("DC_NETPLAY_TEST_PEER_LINKING_WINDOW_S", 2);

    if (g_link.up || LinkPeer().peer_linking_at == std::chrono::steady_clock::time_point{} ||
        std::chrono::steady_clock::now() - LinkPeer().peer_linking_at >= std::chrono::seconds(window_s)) {
        return false;
    }

    // coop-linkrace (natsplitflake's open bug 1): the stamp is the traffic that came before this copy's own Begin, under
    // the session this copy then linked with; a split under 2 s after that link read it as the other copy starting the
    // merge's link, and this copy linked alone. Traffic of the session last linked with is that link's, never a new one.
    // DC_NETPLAY_MUTATE=stale_peer_linking (twin): it counts, as before.
    const bool stale = LinkPeer().peer_linking_session == LinkPeer().last_peer_session;
    COOP_LOCAL_FN(log) static std::uint32_t said_session = 0;
    COOP_LOCAL_FN(log) static bool          said_stale = false;

    if (said_session != LinkPeer().peer_linking_session || said_stale != stale) {
        said_session = LinkPeer().peer_linking_session;
        said_stale = stale;
        std::fprintf(stderr, stale && !NetplayMutated("stale_peer_linking")
                                 ? "netplay: the other copy's link traffic of session %08x is the last link's: not a new link of its\n"
                                 : "netplay: the other copy counts as linking: its link traffic of session %08x%s\n",
                     (unsigned) LinkPeer().peer_linking_session, stale ? " (the last link's)" : "");
    }

    return !stale || NetplayMutated("stale_peer_linking");
}

// coop-joinstagger (test_sixsplit's 3+3 with every linked player walking, 11-25): a star joiner's state set applied before the host's next
// blob (its pads past S, the recorded changes with them) left its first replayed tick, S, without the group's copy set (coop-replayseats,
// g_replay_copies: a recorded change, kWhatHostCopies): CopiesAt read its own link's set, {the host, itself}, players 3-4 were not stepped at S,
// their bodies' first load came on S+1, a step behind the group's for good; player 2's body ran into them where the group's did not (stage 2,
// some 40 ticks on, the late joiner alone; whether its blob came first was a race: one of the two late joiners parted in most runs). The apply
// waits for that blob: the copy set is there from S. DC_NETPLAY_MUTATE=star_apply_early (twin): applied as the set is whole, as before.
bool StarApplyWaits() {
    if (!g_catch.star_join || g_link.player.host() || g_catch.have_to > g_snap.in_tick || NetplayMutated("star_apply_early")) {
        return false;
    }
    if (COOP_LOCAL_FN(log) static std::int64_t said = -1; said != g_snap.in_tick) {
        said = g_snap.in_tick;
        std::fprintf(stderr, "catchup: the state set of tick %lld is whole: its apply waits for the host's pads past it (pads to tick %lld)\n", (long long) g_snap.in_tick,
                     (long long) g_catch.have_to);
    }
    return true;
}

// coop-firsttick (l-lobby-handed as played: the taker's last part took at 123-146 ms after his first play tick, its apply began
// 14-16 ms later): the apply waits for the next frame start (SnapFrameStart: no game frame on the stack), and the frame that took
// the last part first waited out its clock's tick like any other, on a copy that plays no tick till the set is in (black). That
// frame now ends without the wait, so the next one starts, and applies, at once (CoopPerfCatchingUp, as a late frame does).
// DC_NETPLAY_MUTATE=apply_next_tick (twin): the wait, as before.
bool NetplayStateSetDue() {
    static const bool twin = NetplayMutated("apply_next_tick");
    const bool        due = TakesState() && g_snap.apply_due && g_solo.on && g_catch.active && !twin && !StarApplyWaits(); // (SnapFrameStart's apply condition)

    if (COOP_LOCAL_FN(log) static std::int64_t said = -1; due && said != (std::int64_t) g_link.session * 1000003 + g_snap.in_tick) {
        said = (std::int64_t) g_link.session * 1000003 + g_snap.in_tick;
        std::fprintf(stderr, "catchup: the state set is whole: this frame ends without its clock's wait, the apply next [t %lld]\n", LogMs());
    }
    return due;
}

// coop-joinresend: a star joiner in the lockstep, its own pads not counting yet, behind the group (its last blob came late): the group's pads past the
// next ticks are here, so it plays them as fast as it can and is level before the group waits for its pads (it stayed as far behind as it came in).
// (coop-onesender-open: on a slow link it keeps a few of those pads in hand: with none, each late packet stood its picture. DC_NETPLAY_MUTATE=none_in_hand, twin)
// (tests, DC_NETPLAY_TEST_STAYS_BEHIND=1: this copy's first join plays no faster than the game, as a slow PC's, so one that started late stays behind)
static bool JoinerBehind() {
    static const bool   stays = TestEnvOn("DC_NETPLAY_TEST_STAYS_BEHIND");
    COOP_LOCAL_FN(test) static std::int64_t first_live = -1;
    const std::int64_t  live = g_link.live_from[g_link.player.get().slot()];

    if (stays && LoneJoinRests() && (first_live < 0 || first_live == live)) {
        first_live = live;
        return false;
    }
    return g_link.up && !g_catch.active && g_link.tick < g_link.live_from[g_link.player.get().slot()] && PadsHave(g_link.tick + 2 + (NetplayMutated("none_in_hand") ? 0 : g_link.join_delay / 4)) &&
           !NetplayMutated("star_join_second");
}

bool NetplayCatchingUp() {
    // Test hook (DC_NETPLAY_TEST_SLOW_LAST_BLOB=1): the last blob (J known) replays at the game's own pace, as a slow PC's
    // would, so the host's first lockstep ticks, and a split among them, come while this copy is still replaying
    // (w-world-split -Case merge-catchup -SplitAfterJoin, coop-leaverace).
    static const bool slow_last = TestEnvOn("DC_NETPLAY_TEST_SLOW_LAST_BLOB");

    // coop-dropfreeze: and a held copy playing the host's hold, as fast as it can and undrawn
    return (g_catch.active && TakesState() && g_solo.on && g_link.tick + 1 < g_catch.have_to && !NetplayMutated("slow_catchup") &&
            !(slow_last && g_catch.join_tick >= 0)) ||
           NetplayHeldReplaying() || JoinerBehind();
}

// coop-b4arrive: this copy joins the other's floor over its own arrival as it plays (a pick join: before the link
// CoopWorldsArrivalCut, after it the host's cut word naming this copy): 1 while its screen shows that arrival live (the game's
// floor entrance, on its own copy, until the state set lands), 2 from the apply to the lockstep (its last frame held: the replay's
// frames are the other's, not shown), 0 none. At the lockstep both copies go on with it from the record's tick its screen had
// reached (the last blob's word). DC_NETPLAY_MUTATE=cut_arrival_black (twin): none (black, as before).
// An arrival whose first ticks went by in another black of this copy's (before 11-14 an entrance window's wait for its merge,
// x-entrwin -Case closed; that wait shows live now, ArrivalHoldNow's window_wait, so its twin window_wait_black alone comes here):
// none of it was shown, so it is not shown from the middle: black through the sync, and both copies play it from its start
// (its word 0). The floor's key, -1000 none (NetplayArrivalHold notes it).
int g_own_black_key = -1000;
COOP_LOCAL(g_own_black_key, "this copy's own floor arrival's black (presentation)");

int OwnFloorKey() {
    return UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1000;
}

int OwnArrivalPhase() {
    if (NetplayMutated("cut_arrival_black") || !TakesState() && g_link.up || g_own_black_key == OwnFloorKey()) {
        return 0;
    }
    if (!g_link.up) {
        return CoopWorldsArrivalCut() ? 1 : 0;
    }
    if (g_link.cut_word.none() || g_link.cut_word != g_link.player || !g_link.floor_arrival) {
        return 0;
    }
    return g_snap.applied ? 2 : 1;
}

bool NetplayHoldsJoinFrame() {
    if (!TakesState() || !g_link.up) {
        return false;
    }
    // coop-b4arrive: its own arrival shown live through the state set's transfer, its last frame held from the apply to the lockstep
    if (const int own = OwnArrivalPhase(); own != 0) {
        (own == 2 ? g_join_hold.held : g_join_hold.shown)++; // sixlint: own is the arrival's phase (2: the state set applied), no player
        return own == 2;                                      // sixlint: (the phase)
    }

    const bool before = g_link.awaiting_sync && g_join_hold.state_tick < 0;
    const bool leaving = g_join_hold.state_tick >= 0 && g_link.tick <= g_join_hold.state_tick + 1;

    if (!before && !leaving) {
        if (g_join_hold.state_tick >= 0 && !g_join_hold.said) {
            g_join_hold.said = true;
            std::fprintf(stderr, "netplay: before the host's first state (taken at tick %lld) this copy held its frame %d ticks, showed %d\n",
                         (long long) g_join_hold.state_tick, g_join_hold.held, g_join_hold.shown);
        }

        return false;
    }

    const bool hold = !NetplayMutated("show_join");

    (hold ? g_join_hold.held : g_join_hold.shown)++;
    return hold;
}

// R1 step 4's twin (DC_NETPLAY_MUTATE=split_skipped_in_replay): a joiner's replay makes no split (NetplayStarLeaverOut), as before step 4.
namespace netplay_internal {
bool SplitSkippedInReplay() {
    return g_catch.active && NetplayMutated("split_skipped_in_replay");
}
} // namespace netplay_internal

bool NetplayReplaying() {
    return g_catch.active && TakesState() && g_solo.on;
}

// swapfix2: a checkpoint taken (or a replay due), its place's tick 0 not yet: the place's first frames, which every copy that takes the
// checkpoint steps from it alike, before a recording or a replay has a tick to carry anything on
bool NetplayCatchupBeforeTick0() {
    return g_solo.due && !g_solo.on && !g_solo.spent; // (coop-swapmove: a spent replay's due is none)
}

bool NetplayCatchupTicks() {
    return g_solo.on; // (the taker's too, whose own catch-up switch may be off: its replay is the recording's)
}

// coop-questionhold (12-04: players 1 and 3 OUT OF SYNC at 120: player 3's go-along question was up as it replayed player 1's ticks, and held
// player 1's monsters on its copy for 16 of them): whether a question holds the game's player of the world this copy steps now, apart. On a
// recording's or its replay's ticks it is the recording's word of that tick, alike on both (the recorder's own player is the one playing there);
// before a replay's tick 0 and in the lockstep from J till the merge places, no copy's own question is everyone's: none; else this copy's own.
bool NetplayQuestionHolds(bool own) {
    if (!g_solo.on) {
        return own && !(g_solo.due && g_solo.replay && !g_solo.spent) && !(g_link.up && NetplayStepsAlike()); // (coop-swapmove: a spent replay is none)
    }
    const std::int64_t at = g_link.tick - 1; // (the tick this step's pads are of)

    if (g_solo.replay) {
        return at >= 0 && (std::size_t) at < g_solo.asked.size() && g_solo.asked[(std::size_t) at] != 0;
    }
    return at >= 0 && (std::size_t) at + 1 == g_solo.asked.size() ? g_solo.asked.back() != 0 : own; // (not ticking: its own)
}

int NetplayCatchupStarts() {
    return g_solo_starts;
}

// coop-seed071 (the v0.3 release soak's 3-copy seed 20261124071, a load-only red, red on main: OUT OF SYNC at tick 1860 on player 3's copy):
// a joiner replaying ticks that its sender stepped with no partner in its lockstep (a two-copy catch-up), which a player's own halves (a
// question's hand, a prompt, a talk's window: each on its player's copy, the rest by its command) did not run on. A star join replays the
// ticks of a group linked together, whose copies stepped those halves locally (NetplayPartnerLinked: the star join's, true on every copy),
// so its replay steps them the same way and takes their commands from the recording. It went by NetplayReplaying, this copy's own role:
// player 2's Circle withdrew her trade question in the lockstep's way on the joiner's replay alone (tick 1812), on the others her own copy's
// command did (tick 1814), and the copies parted. DC_NETPLAY_MUTATE=star_replay_lockstep (twin): any replay, a star join's too, as before.
// (R1 step 6: NetplayReplayingAlone went: a catch-up's S..J is a tick with no lockstep on both copies, NetplayPartnerLinked by the schedule)

bool NetplayTwinReplayLockstep() {
    return NetplayMutated("star_replay_lockstep") && NetplayReplaying();
}

bool NetplayTwinReplayTicks() {
    return NetplayCatchingUp();
}

// coop-atlamenu (Jep's 2026-11-04 pack 8 playtest: "P2 can't open menu while P1 is in long loading screen" after he came back
// to her town): the catch-up's ticks that both copies step: the sender's from its state set's take on (all of them when the
// pads go from tick 0), the taker's as it replays them after the set (or from tick 0). The pair is still apart in them
// (CoopWorldsTick waits for the lockstep), so what goes by the pair's link alone (her own town menu and pause) may run there
// too, the same on both copies. The sender's ticks before the take are in no replay: the set carries their end alone.
std::int64_t NetplayCatchupStateTick() {
    if (!g_link.up || !g_catch.active) {
        return -1;
    }
    // (the host's from the take's own tick, not once its pack is done a few frames on: the hooks reading it act on one tick on both)
    return SendsState() ? (g_snap.on && g_snap.tick >= 0 ? (std::int64_t) g_snap.tick : -1) : (g_snap.applied ? (std::int64_t) g_snap.in_tick : -1);
}

// (R1 11-27: NetplayCatchupStepsAlike went: the schedule's window, NetplayStepsAlike in netplay.cpp, MembersAlikeFrom)

void NetplayFloorBuilding() {
    CoopWorldsFloorBuilding(); // coop-twinfix: player 2's copy apart hides the floor's Toan from its build

    // T24 desync A: the monsters' records start from zeros on each floor a linked or apart copy builds. The floor's set-up
    // (CleanViewMonstor, SetupViewMonstor) puts back only some of each record's fields, so a copy that had played a floor
    // kept the rest as that floor left them (the last hit, the ground under it, the lock-on point, the knockback, the hit
    // spheres) and a copy that had not held zeros: after a merge at the entrance the next floor's monsters started alike in
    // what the checksum sees and apart in the rest, and one of them walked another way now and then (w-world-split -Case
    // next-floor, about one run in twenty). Here, before the build, and never under a live floor (a resync's TakeState did
    // it first, which could leave a floor that went on a moment with its monsters' frames gone). DC_NETPLAY_MUTATE=
    // keep_monsters (twin): each copy keeps its own.
    if (NowMonstorUnit != nullptr && (g_link.up || CoopWorldsPairApart()) && !NetplayMutated("keep_monsters")) {
        std::memset((void *) NowMonstorUnit->monster, 0, sizeof NowMonstorUnit->monster);
        std::memset((void *) NowMonstorUnit->effect, 0, sizeof NowMonstorUnit->effect);
        std::memset((void *) NowMonstorUnit->effect2, 0, sizeof NowMonstorUnit->effect2);
        std::memset((void *) NowMonstorUnit->effect3, 0, sizeof NowMonstorUnit->effect3);
        std::memset((void *) NowMonstorUnit->event, 0, sizeof NowMonstorUnit->event);
        std::memset((void *) NowMonstorUnit->event2, 0, sizeof NowMonstorUnit->event2);
        std::memset((void *) NowMonstorUnit->event_flags, 0, sizeof NowMonstorUnit->event_flags);

        for (MONSTOR &monster : NowMonstorUnit->monster) {
            monster.state = -1; // none until the floor's set-up makes them (as CleanViewMonstor leaves them)
        }
    }
    // A joiner catching up to a floor-start checkpoint, building that floor: from the host's random state (see
    // ResyncHeader::floor_rand), so the floor comes out as the host's did. The host built it before its checkpoint, whose
    // own random state is the one after the build; a joiner from the title or a town rolled its own way here, and from the
    // checkpoint's state it built another floor (train 9, 2026-10-24: n-debug-start-floor and q-p2-quickslot-p1menu parted
    // on the first checksum after the lockstep, random, player and monsters alike). DC_NETPLAY_MUTATE=own_floor_rand
    // (twin): the joiner builds from the state it has.
    if (TakesState() && g_catch.active && !g_solo.on && UserStatus != nullptr && CheckpointFloor(g_solo.checkpoint) >= 0 &&
        CheckpointFloor(g_solo.checkpoint) == UserStatus->cur_floor && !NetplayMutated("own_floor_rand")) {
        const std::uint32_t rand = CheckpointFloorRand(g_solo.checkpoint);
        std::size_t         differed = 0;

        // The host's SaveData as well, before the build: a joiner from the title or a town came into the dungeon through the
        // game's own entry, which starts the dungeon's status afresh (UserStatus->Init: the floors' first-visit flags among
        // it) before the jump onto the host's floor, so the floor's opening scene ran on the joiner and not on the host, and
        // the two generators had parted before "go dungeon" (n-debug-start-floor: random alone at the first checksum).
        // The host's floor was built from its own save, which is this one but for what the intro changed.
        if (SaveData != nullptr && g_solo.checkpoint.size() >= sizeof(ResyncHeader) + sizeof(CSaveData) && !NetplayMutated("own_floor_save")) {
            const unsigned char *bytes = g_solo.checkpoint.data() + sizeof(ResyncHeader);

            for (std::size_t i = 0; i < sizeof(CSaveData); i++) {
                differed += ((const unsigned char *) SaveData)[i] != bytes[i];
            }

            std::memcpy((void *) SaveData, bytes, sizeof(CSaveData));
        }

        std::fprintf(stderr, "catchup: floor %d built from the host's random state %08x (this copy's was %08x), its save put back (%zu bytes differed)\n",
                     (int) UserStatus->cur_floor + 1, rand, PortRandState(), differed);
        PortRandSetState(rand);
    } else if (std::uint32_t peer_rand = 0; UserStatus != nullptr && CoopWorldsPeerFloorRand(UserStatus->cur_floor, &peer_rand)) {
        // coop-localfix (Jep's 2026-10-26 note H: "When P2 joins the dungeon after P1, it still causes P2 to join a different
        // version of P1"): apart, onto the floor the other copy plays: built from the state the other built it from, so the
        // floor comes out as the other's and the merge's state set that follows changes nothing that shows. Either player
        // may come second. DC_WORLDS_MUTATE=own_floor_apart (twin): its own roll, as before.
        std::fprintf(stderr, "worlds: floor %d built from the other copy's floor's random state %08x (this copy's was %08x)\n",
                     (int) UserStatus->cur_floor + 1, peer_rand, PortRandState());
        PortRandSetState(peer_rand);
    } else if (static const char *forced = TestEnv("DC_NETPLAY_TEST_FLOOR_RAND"); forced != nullptr) {
        // coop-keydoor (test hook): every floor built from this random state, on both copies alike, so a test plays a layout
        // from a run's log (x-key-door: the B1 of Jep's 2026-10-27 run, d6abbc68, with its Bone Key door).
        PortRandSetState((std::uint32_t) std::strtoul(forced, nullptr, 16));
        std::fprintf(stderr, "netplay: test: floor built from random state %s (DC_NETPLAY_TEST_FLOOR_RAND)\n", forced);
    } else if (std::uint32_t agreed = 0; UserStatus != nullptr && CoopWorldsAgreedFloorRand(UserStatus->cur_floor, &agreed)) {
        // coop-floorrand (found by coop-rc3misc, 2026-11-18): apart, onto a floor whose build the other copy has not been
        // heard making. Each copy's own random state parted from the other's at the split, so when both took the same floor
        // within a presence's way across (a resync that landed both at the floor menu, each picking within half a second)
        // each built its own version of it: hers showed his opening scene's camera over another layout until the merge put
        // his in. A copy that has not heard the other's build now builds from a state both copies compute alike (the link's
        // word, the dungeon, the floor and how many times it was built apart), so both copies' builds of a floor are one
        // floor whichever comes first. DC_WORLDS_MUTATE=own_floor_race (twin): its own roll, as before.
        std::fprintf(stderr, "worlds: floor %d built from the agreed random state %08x (this copy's was %08x)\n", (int) UserStatus->cur_floor + 1,
                     agreed, PortRandState());
        PortRandSetState(agreed);
    }

    g_floor_build_rand = PortRandState();
    g_floor_build_key = UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1;
    g_floor_builds++; // coop-cutscenejoin (NetplayFloorBuilds)

    // coop-localfix: which floor each copy built (the layout follows from it), so two logs show whether they built one floor.
    if (UserStatus != nullptr && (g_link.up || CoopWorldsPairApart())) {
        std::fprintf(stderr, "netplay: floor %d of dungeon %d built from random state %08x\n", (int) UserStatus->cur_floor + 1, (int) selectMapNo,
                     g_floor_build_rand);
    }
}

std::uint32_t NetplayFloorBuildRand() {
    return g_floor_build_rand;
}

int NetplayCheckpointArrivalHeld() {
    if (!g_solo.left || !g_solo.due || g_solo.on || g_solo.checkpoint.size() < sizeof(ResyncHeader)) {
        return -1;
    }
    ResyncHeader header;

    std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
    return header.arrival_held;
}

bool NetplayLinkFloorSeed(std::uint32_t *seed) {
    *seed = g_link_floor_seed;
    return g_link_floor_seed_set;
}

int NetplayFloorBuilds() {
    return g_floor_builds;
}

bool NetplayFloorBuilt(int *map, int *floor) {
    if (mode != GAME_MODE_DUNGEON || UserStatus == nullptr || g_floor_build_key < 0 || g_floor_build_key != selectMapNo * 256 + UserStatus->cur_floor) {
        return false;
    }

    *map = selectMapNo;
    *floor = UserStatus->cur_floor;
    return true;
}

// coop-floorjoin2: the story scenes the floors of dungeon `map` up to floor `up_to` (0 up) play on arrival, marked seen: the
// floors reached (UserStatus) and, in the save, the game flag each sets (GameTakeJumpFloor's list, recipe 0019: Divine Beast Cave's floors 1, 2, 3, 5, 6 and
// 7, Sun and Moon Temple's 4 and 7, Moon Sea's 8; coop-floorgate: and the inter floors 9 of Wise Owl Forest, Shipwreck, Sun and Moon Temple; a debug start skips the same ones). How many were unset. The floor's
// system script reads the flags as it starts, so this must come at the dungeon's entrance (NetplayTakeRestartFloor), not
// at "go dungeon" (NetplayFloorStarted): set there, the flags came too late and the scene ran (x-floor-join -Case late,
// 2026-10-25, set 2).
struct FloorScene {
    int map, floor, flag;
};
// coop-floorgate: and the "inter" (mid-dungeon) floors' scenes, Wise Owl Forest's, Shipwreck's and Sun and Moon Temple's floor 9
// (111, 121, 132).
constexpr FloorScene kFloorScenes[] = {{0, 0, 103}, {0, 1, 100}, {0, 2, 106}, {0, 4, 104}, {0, 5, 101}, {0, 6, 105}, {1, 8, 111},
                                       {2, 8, 121}, {3, 3, 130}, {3, 6, 131}, {3, 8, 132}, {4, 7, 140}};

int MarkFloorScenesSeen(int map, int up_to) {
    const auto &scenes = kFloorScenes;
    int         marked = 0;

    if (SaveData == nullptr) {
        return 0;
    }
    CoopWorldsLocalFlags(true); // coop-floorscene2: this copy's own marks, not progress for the other copy
    for (const FloorScene &scene : scenes) {
        if (scene.map == map && scene.floor <= up_to) {
            marked += SaveData->GetGameFlag(scene.flag) == 0 ? 1 : 0;
            SaveData->SetGameFlag(scene.flag, 1);
        }
    }
    CoopWorldsLocalFlags(false);
    // The floor's first visit is what plays the scene (UserStatus->floor_reached, as GameTakeJumpFloor marks it): with the
    // game flags alone set, the scene still ran (x-floor-join -Case late, 2026-10-25, set 4).
    if (UserStatus != nullptr && map >= 0 && map < 7 && UserStatus->floor_reached[map] < up_to) {
        UserStatus->floor_reached[map] = static_cast<s8>(up_to);
        marked++;
    }
    return marked;
}

int NetplayFloorSceneFlag(int map, int floor) {
    for (const FloorScene &scene : kFloorScenes) {
        if (scene.map == map && scene.floor == floor) {
            return scene.flag;
        }
    }
    return -1;
}

// coop-b4story (Jep's LAN pack 7 playtest, 2026-11-01: "P2 still ran down the stairs 2 times on B4 when joining late. I think B4
// was supposed to still be tagged a story floor since it had a cinematic and miniboss on it"): the floors whose story plays
// after the arrival, not at it, so neither retail's jump list nor kFloorScenes names them. Never marked seen by
// MarkFloorScenesSeen: a join or a debug start onto the floor would skip them.
// pt1111c (Jep's 11-11 playtest, item 18: "Dran's Cave B8: a cutscene plays as soon as you step onto the floor ... but the floor
// is not tagged"): the rule. A floor is a story floor while any game flag one of ITS OWN events sets is unset, whichever way
// the event starts: the floor start's own scene (program 100, kFloorScenes), an event marker of the floor's map that fires as
// the player walks into it (a PT_MARKER of dun\<map>.cfg whose program writes a story flag), or a monster's death
// (_SET_MONSTOR_ID's script). The audit (debug\notes\floor-story-audit: audit.py over data\dun and its README, 2026-11-11: every
// map cfg's markers, every program of the seven event.stb that writes a game flag, and program 100's _SET_DUNGEON_MAP per
// floor) found these besides kFloorScenes and the bosses (kGatherBoss):
// - Divine Beast Cave floor 4 (d01inter2): marker event02 (program 102, radius 40) starts the skeleton scene, its miniboss's
//   win (program 110) sets 102.
// - Divine Beast Cave floor 8 (d01inter): marker event00_2 (program 300, radius 50 around the entrance: it fires on the first
//   step after the entrance, Jep's case) plays Seda's scene and duel; it sets 37 as the scene is seen and 25 as the duel is
//   won, and the floor's start switches the marker off only once 25 is set (program 100: _SGET_GAME_FLAG 25 ->
//   _SET_EVENT_SW 300, 0). So 25, not 37, is when the story is over (a lost duel plays it again).
// - Shipwreck floor 9 (d03inter): after its arrival scene (121) its three monsters' deaths each play one (programs 197, 196,
//   195: 122, 123, 124).
// - Sun and Moon Temple floor 9 (d04inter): after its arrival scene (132) two monsters' deaths (programs 197, 196: 133, 134).
// Not tagged: Wise Owl Forest floor 9's event10_2 (program 300, flag 48) needs an item used on it, as a key does (no walk-in);
// Moon Sea floor 8 (d05inter), Gallery of Time and Demon Shaft have no story but their arrival or boss; Shipwreck floor 17's
// gatekey_3 (400, flag 28) is a key. DC_NETPLAY_MUTATE=midfloor_story_off (twin): none of these; walkin_story_off (twin): all
// but floor 8's walk-in.
struct FloorStory {
    int  map, floor, flag;
    bool walk_in; // started by walking into its marker (the pt1111c twin's)
};
constexpr FloorStory kFloorStories[] = {{0, 3, 102, false}, {0, 7, 25, true},   {2, 8, 122, false},
                                        {2, 8, 123, false}, {2, 8, 124, false}, {3, 8, 133, false}, {3, 8, 134, false}};

int NetplayFloorStoryFlag(int map, int floor) {
    const int scene = NetplayFloorSceneFlag(map, floor);
    int       first = scene;

    // The first of the floor's story flags still unset (its opening scene's first), else its first one.
    if (scene >= 0 && (SaveData == nullptr || SaveData->GetGameFlag(scene) == 0)) {
        return scene;
    }
    for (const FloorStory &story : kFloorStories) {
        if (story.map != map || story.floor != floor || NetplayMutated("midfloor_story_off") || (story.walk_in && NetplayMutated("walkin_story_off"))) {
            continue;
        }
        if (SaveData == nullptr || SaveData->GetGameFlag(story.flag) == 0) {
            return story.flag;
        }
        first = first >= 0 ? first : story.flag;
    }
    return first;
}

void NetplayFloorStarted() {
    g_floor_started = true;
    CoopWorldsFloorStarted(); // coop-worlds: the zone names the floor from here
    coop::LogFloorGateKey(); // coop-gatekeyno

    // coop-chestsync: the party test hooks before the checkpoint, so the host's state carries them (coop_party.cpp).
    if (UserStatus != nullptr) {
        coop::PartyTestHooks(!(TakesState() && g_catch.active));
    }

    // The host alone: the floor's start is the checkpoint (not while a joiner is catching up to the last one, nor under
    // DC_NETPLAY_MUTATE=no_floor_checkpoint, the twin that keeps the mode ends' checkpoints only).
    if (CatchupArmed() && !g_catch.active && UserStatus != nullptr && !NetplayMutated("no_floor_checkpoint")) {
        Checkpoint(UserStatus->cur_floor);
    } else if (TakesState() && g_catch.active && !g_solo.on && UserStatus != nullptr && CheckpointFloor(g_solo.checkpoint) == UserStatus->cur_floor &&
               SaveData != nullptr && g_solo.checkpoint.size() >= sizeof(ResyncHeader) + sizeof(CSaveData) && !NetplayMutated("own_floor_save")) {
        // A joiner catching up to this floor's start, at the very point the host took its checkpoint ("go dungeon", before
        // the floor's first play tick): the host's SaveData and random state again, as the checkpoint holds them. A joiner
        // from the title or a town came onto the floor through the game's own dungeon entry, which counts the entry in the
        // save (quest_dungeon, now_time) on top of the host's state, which already held the host's own entry; a joiner
        // from inside the dungeon did not (w-floor-pick). Not a frame later (CatchJoinTick): a play tick runs between, and
        // putting the state back after it rewound the random generator by that tick (n-debug-start-floor: random, status
        // and save parted at the first checksum). DC_NETPLAY_MUTATE=own_floor_save (twin): the save as the entry left it.
        ResyncHeader         header;
        const unsigned char *bytes = g_solo.checkpoint.data() + sizeof header;
        std::size_t          differed = 0;

        std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);

        for (std::size_t i = 0; i < sizeof(CSaveData); i++) {
            differed += ((const unsigned char *) SaveData)[i] != bytes[i];
        }

        std::memcpy((void *) SaveData, bytes, sizeof(CSaveData));
        std::fprintf(stderr, "catchup: floor %d started: the host's save put back (%zu bytes differed), random state %08x (this copy's was %08x)\n",
                     (int) UserStatus->cur_floor + 1, differed, header.rand, PortRandState());
        PortRandSetState(header.rand);
    } else if (UserStatus != nullptr) {
        std::fprintf(stderr, "catchup: floor %d started, no checkpoint (armed %d: catchup %d up %d listening %d apart %d dead %d; catch active %d)\n",
                     (int) UserStatus->cur_floor + 1, (int) CatchupArmed(), (int) Catchup(), (int) g_link.up, (int) g_link.listening,
                     (int) CoopWorldsPairApart(), (int) g_link.dead, (int) g_catch.active);
    }
}

void NetplayInteriorStarted() {
    g_building_started = false;

    // The host alone inside a building it went into apart (player 2's copy stayed outside): the interior's start is the
    // checkpoint, so when she follows him in her copy catches up from here, not from the last mode end's checkpoint and
    // the pads recorded after it (the house merge, 2026-10-25: a catch-up from the opening's checkpoint replayed the
    // opening's pads, and the copies parted 50 ticks after the merge). DC_NETPLAY_MUTATE=no_building_checkpoint (twin):
    // no checkpoint, as before.
    if (g_link.player.host() && mode == GAME_MODE_EDIT && CoopWorldsPairApart() && CatchupArmed() && !g_catch.active &&
        !NetplayMutated("no_building_checkpoint")) {
        Checkpoint(-1, true);
        return;
    }

    // A joiner catching up to that checkpoint, in by the host's door (NetplayCatchupBuildingDoor): the host's state again
    // here, at the point it took it (the town's load, its walk to the door and the door itself had run on this copy
    // alone), the mode's map numbers kept as the host kept its own. Its tick 0 is the next.
    const int building = CheckpointBuilding(g_solo.checkpoint);

    if (TakesState() && g_catch.active && g_solo.left && !g_solo.on && !g_link.state_due && building > 0 &&
        building == CoopWorldsInteriorId(EdInteriorName)) {
        const int    next_map_no = NextMapNo, start_event_no = StartEventNo, old_map_no = OldMapNo, at_mode = mode;
        const std::uint32_t rand_was = PortRandState();

        ResyncHeader header;

        std::memcpy(&header, g_solo.checkpoint.data(), sizeof header);
        TakeState(g_solo.checkpoint);
        NextMapNo = next_map_no;
        StartEventNo = start_event_no;
        OldMapNo = old_map_no;
        mode = at_mode;
        // The town's clock too: the save holds it, but the town's next frame writes NowTime over it, and this copy's had
        // run on through its walk to the door (OUT OF SYNC on the save's now_time as the pair walked out, 2026-10-25).
        // DC_NETPLAY_MUTATE=own_building_clock (twin): this copy's own.
        if (!NetplayMutated("own_building_clock")) {
            NowTime = header.building_time;
        }
        g_building_started = true;
        std::fprintf(stderr, "catchup: building %s started: the host's state taken again, random state %08x (this copy's was %08x)\n", EdInteriorName,
                     PortRandState(), rand_was);
    }
}

bool NetplayLinkedByCatchup() {
    return g_link.up && !g_catch.active && g_catch.join_tick >= 0;
}

// (R1 11-27: NetplayLinkedByStarJoin went: the schedule's, NetplayJoinsRunningSet)

// coop-six6 (C3): a star joiner replaying the group's ticks from the host's state set (its worlds come up on its next worlds tick)
bool NetplayStarReplaying() {
    return g_link.up && !g_link.player.host() && g_catch.active && g_catch.star_join && g_snap.applied;
}

// coop-six6 (C3): this copy's lockstep holds a player past player 2 (now, or from its next copy set), or this copy joined a running group
bool NetplayGroupPastTwo() {
    const std::uint8_t pair = PairCopies(); // (G4: the pair partner at any number)

    // (and a host whose group has players past 2 apart from it, or serves one back in: the reloads of its rejoin come before its copy set)
    // (coop-replayseats, review S3: not the star join's own word inside its replay, where CopiesAt is the group's set at the tick: the first
    // joiner's window, the group still the pair {1,2}, read past two on the joiner alone. DC_NETPLAY_MUTATE=replay_copies_own (twin): as before)
    const bool joining = g_catch.star_join && !(g_solo.replay && g_catch.active);

    return g_link.up && ((CopiesAt(g_link.tick) & ~pair) != 0 || (MembersNextFrom() >= 0 && (MembersNext() & ~pair) != 0) || joining ||
                         (g_link.star_left & ~pair) != 0 || StarJoinAny());
}

bool NetplayCatchLastBlobGone() {
    return g_link.up && g_link.player.host() && g_catch.join_tick >= 0;
}

bool NetplayCatchupSetting() {
    return dc::platform::ConfigGet().netplay_catchup || TestEnvOn("DC_NETPLAY_CATCHUP"); // (the session's, MenuOnline)
}
