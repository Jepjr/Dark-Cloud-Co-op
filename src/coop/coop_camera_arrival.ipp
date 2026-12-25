// coop_camera.cpp's part: the arrival record and walk. Included by coop_camera.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-v04-doorstuck test hook (DC_COOP_TEST_ARRIVAL_STICK): the link tick each player's last arrival walk ended at, by slot.
long long g_arrival_stood[kPlayerNoMax] = {-1, -1, -1, -1, -1, -1}; // (by slot)
COOP_SHARED(g_arrival_stood);

// Where the walk puts the arriver at a sample (the twin arrival_path_side: 12 units off the way, to the record's right).
// coop-entrwin: a walker's own entrance at its spot beside the lead's way.
void SamplePlace(const ArrivalSample &s, float *place) {
    place[0] = s.place[0];
    place[1] = s.place[1];
    place[2] = s.place[2];
    place[3] = 1.0f;

    if (g_arrival_walk.entrance) {
        float turn = 0.0f;

        EntranceSpotPlace(s.place, s.yaw, g_arrival_walk.walker, place, &turn, false);
        return;
    }
}

// coop-entrwin: the way the arriver faces at a sample (its spot's turn on a walker's entrance).
float SampleYaw(const ArrivalSample &s) {
    if (g_arrival_walk.entrance) {
        float place[4];
        float turn = 0.0f;

        EntranceSpotPlace(s.place, s.yaw, g_arrival_walk.walker, place, &turn, false);
        return s.yaw + turn;
    }
    return s.yaw;
}

// The record's tick a walk stands at (coop-entrance2 rule 1's twin, entrance_delay_apart: a separate arrival held its character's delay
// at the record's first tick).
int WalkAt() {
    const int delay = g_arrival_walk.entrance ? EntranceWalkDelay() : 0;

    return std::clamp(g_arrival_walk.tick - delay, 0, std::max(g_arrival_trail.count - 1, 0));
}

// The script's end puts the arriver's follow camera where the arrival leaves it (BtSystemScriptAfter's two resets: behind the
// player at its yaw plus reset_yaw, or where the event's camera stood, following on from there).
void ResetArrivalCamera(CCameraFollow *camera, const float *place, float yaw) {
    const ArrivalTrail &t = g_arrival_trail;
    sceVu0FVECTOR       pos;
    sceVu0FVECTOR       ref;

    if (camera == nullptr || t.count <= 0) {
        return;
    }

    if (t.reset_angle > 0) {
        float angle = yaw + t.reset_yaw;

        if (!(angle <= PI_SHORT)) {
            angle -= TWO_PI;
        }

        camera->SetAngleSoon(angle);
        camera->SetFollow(place[0], place[1] + 16.0f - 3.0f, place[2]);
        camera->Step(-1);
    } else if (t.reset_angle < 0) {
        const ArrivalSample &s = t.samples[t.count - 1];

        pos[0] = s.eye[0], pos[1] = s.eye[1], pos[2] = s.eye[2], pos[3] = 1.0f;
        ref[0] = s.ref[0], ref[1] = s.ref[1], ref[2] = s.ref[2], ref[3] = 1.0f;
        camera->FollowOff();
        camera->SetPos(pos);
        camera->SetRef(ref);
        camera->Step(-1);
        camera->Step(1);
        camera->FollowOn();
        camera->SetHeight(pos[1] - ref[1]);
        camera->SetFollow(ref[0], ref[1], ref[2]);
        camera->SetAngleSoon(atan2(pos[0] - ref[0], pos[2] - ref[2]));
        camera->Step(-1);
        camera->Step(1);
    }
}

} // namespace

namespace coop {

// coop-onepath (shared S2/S5): coop_camera.hpp. The lowest joiner playing here, whichever link it came by (the pair partner's place in a 2-copy
// game, player 3's with nobody seated 2); none playing (alone, the couch's unlinked second pad), the first joiner seat.
PlayerNum BesidePlayer() {
    for (PlayerNum player : Joiners()) {
        if (NetplayJoinerPlays(player)) {
            return player;
        }
    }
    return *Joiners().begin();
}

// coop-onepath (shared S2/S5): coop_camera.hpp.
int StepBesideSlot() {
    return EntranceWalkByPartner() ? kHost.slot() : BesidePlayer().slot();
}

// This copy's own memory (outside the state set: a merge's state must not take it away) of an entrance window's join on this floor.
// coop-resyncopen (Jep's 12-03 playtest: "Xiao's screen was her moving animationless through the void"): it is of this copy's build of
// the floor, not of the floor: a resync's reload builds the same floor again, its opening begins for everyone together, and by the
// floor it read as joined mid-way still: nothing placed the others' bodies (StandBesideArrival) or played their way in till it ended,
// and each one's view was the opening's camera moved to where its body was left. DC_COOP_MUTATE=window_by_floor (twin): by the floor.
int g_entrance_local_window = -1000;
COOP_LOCAL(g_entrance_local_window, "this copy's memory of a window join on the floor (a merge must not clear it)");

const float *ArrivalRecordEnd() {
    return g_arrival_trail.end;
}

float ArrivalRecordEndYaw() {
    return g_arrival_trail.end_yaw;
}

static int EntranceWindowMark() {
    return CoopMutate("window_by_floor") ? FloorKey() : NetplayFloorBuilds();
}

bool EntranceWindowSeen() {
    return g_entrance_local_window == EntranceWindowMark();
}

bool EntranceSwapStandInWaiting() {
    return g_swap_stand_in.on && g_swap_stand_in.waiting && FloorIntro();
}

// coop-entrancereds: the together walk-in draws both players: past the script's cut from the map's corner (the bodies' span;
// before it the cave's in01 holds both at (0 0 0) for a tick, the camera still where the last floor left it) or on Moon Sea's
// pad, and neither waiting for its start or its beam. The far gate's walk-in count reads it (OtherBeyondClip).
bool EntranceWalkInShowsBoth() {
    return FloorIntro() && (g_walked_in || MoonEntrance()) && !EntranceLeadHidden() && !EntrancePartnerHidden() && !EntranceSwapStandInWaiting();
}

bool EntranceSwapStandIn(int *chara, float *place, float *yaw, int *motion, int *flags) {
    const SwapStandIn &s = g_swap_stand_in;

    if (!s.on || !FloorIntro()) {
        return false;
    }
    *chara = s.chara;
    for (int i = 0; i < 4; i++) {
        place[i] = s.place[i];
    }
    *yaw = s.yaw;
    *motion = s.motion;
    *flags = s.flags;
    return true;
}

bool EntranceTogether() {
    return g_together == FloorKey();
}

// coop-b2scene: the scene an arrival played is over and play starts: everyone stands by the game's player as they stood as it began (it moved
// him), each one's camera started again from his, which the script's end leaves behind him (StepPartnerCamera, as an opening's end). One still walking in stands at its own end (ArrivalStand).
static void ArrivalSceneEnd(const float *from, float from_yaw) {
    const ArrivalTrail &t = g_arrival_trail;
    const float         turn = t.end_yaw - from_yaw;
    const float         c = cosf(turn), s = sinf(turn);

    for (const coop::PlayerNum player : coop::Players()) {
        BodyScope body(player.slot());

        if (ScopeIsResident() || !CurBody().visible || CurBodyObject() == nullptr || CurBody().down != 0 || g_arrival_walk.player == player) {
            continue;
        }
        CurCamera().ready = false;
        const float   dx = CurBody().pos[0] - from[0], dz = CurBody().pos[2] - from[2];
        sceVu0FVECTOR at = {t.end[0] + dx * c + dz * s, t.end[1], t.end[2] - dx * s + dz * c, 1.0f};

        if (!PathClear(t.end, at)) {
            continue; // (no room there now: where it stood)
        }
        sceVu0CopyVector(CurBody().pos, at);
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->frame->SetRotation(0.0f, t.end_yaw, 0.0f);
    }
}

void ArrivalTrailTick() {
    if (CoopWorldsWalkJoinLatched() || EntranceWalkOn()) {
        g_entrance_local_window = EntranceWindowMark();
    }
    MoonEntranceTick();
    MoonShownTick();
    ArrivalTrail &t = g_arrival_trail;
    const bool    intro = BtEventMode != 0 && BtEventInfo.running_script_no == 100 && mode == GAME_MODE_DUNGEON && UserStatus != nullptr &&
                       CharaFrame != nullptr && CharaMain.frame != nullptr && (g_arrival_walk.player.none() || g_arrival_walk.entrance) &&
                       !ArrivalInScene() && !(t.scene && t.key == FloorKey());
    // (coop-entrwin: a walker's own entrance plays the lead's walk-in as it is recorded, behind it: the record goes on.)

    if (intro) {
        // (a new floor under the same script, as from the entrance's menu: the record starts again there)
        if (t.recording != FloorKey()) {
            t.recording = FloorKey();
            t.count = 0;
            t.key = -1000;
            t.half = BtUraDongeon;
            g_together = -1000; // (a new opening: StandBesideArrival says whether it is together)
        }
        sceVu0FVECTOR place;
        float         axis_x[2], axis_z[2];

        PlayerDrawnPlace(place, axis_x, axis_z);
        // (the script's first ticks stand the player at the map's corner, (0 0 0) or (200 0 150), before it puts him on the
        // stairs or a scene's node takes him: not his way. A cut that early starts the record again from it.)
        const bool origin = place[0] == 0.0f && place[1] == 0.0f && place[2] == 0.0f;

        if (!origin && t.count > 0 && t.count < 30 &&
            std::hypot(place[0] - t.samples[t.count - 1].place[0], place[2] - t.samples[t.count - 1].place[2]) > 100.0f) {
            t.count = 0;
        }
        if (t.count < kArrivalSamples && !origin) {
            ArrivalSample &s = t.samples[t.count++];
            sceVu0FVECTOR  eye = {};
            sceVu0FVECTOR  ref = {};

            if (NowCamera__3 != nullptr) {
                NowCamera__3->GetPos(eye);
                NowCamera__3->GetRef(ref);
            }

            s.place[0] = place[0];
            s.place[1] = place[1];
            s.place[2] = place[2];
            s.yaw = atan2f(axis_z[0], axis_z[1]);
            s.motion = CharaMain.motion_no;
            s.moon = MoonEntranceClock();
            if (const CFrame *door = StairDoor()) {
                s.door = door->position[1];
            } else {
                s.door = 0.0f;
            }
            {
                // (cand1112c: the script's own door, not a window walker's hold: a value other than the hold's last write is the script's)
                CFrame *pieces[2] = {nullptr, nullptr};
                int     axis = 1;

                if (EntranceDoors(pieces, &axis) > 0 && pieces[0]->position[axis] != g_door_written) {
                    g_door_script = pieces[0]->position[axis];
                }
                s.halves = g_door_script;
            }

            for (int i = 0; i < 3; i++) {
                s.eye[i] = eye[i];
                s.ref[i] = ref[i];
            }

        }
        t.reset_angle = EdEventInfo.reset_camera_angle;
        t.reset_yaw = EdEventInfo.reset_camera_yaw;
        return;
    }
    const bool scene = BtEventMode != 0 && ArrivalInScene();

    if (t.scene && BtEventMode != 0) { // (the camera's reset is the script's end's, after the scene)
        t.reset_angle = EdEventInfo.reset_camera_angle;
        t.reset_yaw = EdEventInfo.reset_camera_yaw;
    }
    if (t.scene && BtEventMode == 0 && CharaFrame != nullptr) {
        const float   from[3] = {t.end[0], t.end[1], t.end[2]};
        const float   from_yaw = t.end_yaw;
        sceVu0FVECTOR rotation;

        CharaFrame->GetRotation(rotation);
        std::copy(CharaMain.pos, CharaMain.pos + 3, t.end);
        t.end_yaw = rotation[1];
        t.scene = false;
        if (t.key == FloorKey()) {
            ArrivalSceneEnd(from, from_yaw);
        }
    }
    if (t.recording != -1000 && (BtEventMode == 0 || scene) && CharaFrame != nullptr) {
        sceVu0FVECTOR rotation;

        CharaFrame->GetRotation(rotation);
        t.key = t.count >= 30 && t.recording == FloorKey() ? t.recording : -1000;
        t.recording = -1000;
        t.end[0] = CharaMain.pos[0];
        t.end[1] = CharaMain.pos[1];
        t.end[2] = CharaMain.pos[2];
        t.end_yaw = rotation[1];
        if (scene && t.count > 0) { // (where the walk-in was drawn: a scene's node may carry the player, CharaMain.pos is its own then)
            const ArrivalSample &last = t.samples[t.count - 1];

            std::copy(last.place, last.place + 3, t.end);
            t.end_yaw = last.yaw;
            t.scene = true;
        }
        std::fprintf(stderr, "coop: arrival recorded on floor %d: %d ticks, from (%.0f %.0f %.0f) to (%.0f %.0f %.0f)\n", (t.key & 255) + 1, t.count,
                     t.samples[0].place[0], t.samples[0].place[1], t.samples[0].place[2], t.end[0], t.end[1], t.end[2]);
    }
}

static void ArrivalStand(coop::PlayerNum player, float *end); // (below)

// coop-samecam (same rules, group 6: one walk for every walker): an arrival or entrance walk is any player's, 1-6: player 1's moves the game's
// player, players 2-6's their own body (its BodySlotOf), each by the same steps (the partner's step and each seat's ask ArrivalWalkPartner
// alike). DC_COOP_MUTATE=walk_two_only (twin): players 1 and 2 alone, as before (a 3-6 walker refused: it stands where it was).
static bool WalkerRefused(coop::PlayerNum player) {
    return player.joiner() && player != coop::PlayerNum{2} && CoopMutate("walk_two_only"); // (the twin's: the old two-player bound)
}

// The walker is the body in scope (outside any scope the partner's: player 2's walk, as before). R3 S11 (Jep 11-29): player 1 is a
// walker body only as a walker of her walk-in (EntranceWalkByPartner), in his own slot (PairStepPlayer); else his walk is the game's
// player's. Twin walker_partner_slot: his walker in the pair partner's slot, as before.
bool WalkerIsBodyInScope() {
    const ArrivalWalk &w = g_arrival_walk;

    if (w.player != coop::kHost) {
        return w.player == coop::BodyPlayerNo();
    }
    return EntranceWalkByPartner() && (CoopMutate("walker_partner_slot") ? coop::BodyPlayerNo().n() == NetplayPairPartner() : coop::BodyPlayerNo().host());
}

// The walker's own stairs motion into its body's arena (players 2-6; player 1's is the game's own).
static void WalkerLoadArrival(coop::PlayerNum player) {
    if (!player.joiner()) {
        return;
    }
    BodyScope walker(player.slot()); // (players 2-6: BodySlotOf's slot)

    if (CurBodyObject() != nullptr) {
        LoadArrival();
    }
}

// coop-samecam test trace (DC_COOP_TEST_WALK_TRACE=1; review-1123-fold-fable: a per-tick trace of one format, as TownTrace's): each tick of a
// walk, the walker's place, facing and motion, the same words for every player, so a test compares player 2's walk with player 3's by numbers.
void WalkTrace(coop::PlayerNum player, const float *pos, float facing, int motion) {
    if (static const bool on = TestEnvOn("DC_COOP_TEST_WALK_TRACE"); !on) {
        return;
    }
    std::fprintf(stderr, "walk-trace: tick %lld player %d walk tick %d %s at (%.2f %.2f %.2f) facing %.3f motion %d\n", (long long) NetplayLinkTick(), player.n(),
                 g_arrival_walk.tick, g_arrival_walk.entrance ? "entrance" : "arrival", pos[0], pos[1], pos[2], facing, motion);
}

void ArrivalWalkStart(coop::MaybePlayer who, bool cut, int from) {
    const ArrivalTrail &t = g_arrival_trail;

    if (NetplayMutated("arrival_skipped")) {
        std::fprintf(stderr, "coop: arrival walk: none for player %d (arrival_skipped)\n", who.n());
        return;
    }
    if (mode != GAME_MODE_DUNGEON || t.key != FloorKey() || t.count <= 0 || who.none() || WalkerRefused(who.get())) {
        std::fprintf(stderr, "coop: arrival walk: none for player %d (no arrival of this floor recorded: here %d, recorded %d)\n", who.n(), FloorKey(), t.key);
        return;
    }
    const coop::PlayerNum player = who.get();
    // coop-backmerge (x-back-half -Away: player 1 came back to the floor, went in by the back-half door, and merged there): the
    // record is the floor's front arrival (its opening, script 100); in the back half it put him on the front's entrance spot,
    // over the back half's water, and the cave's fall took him to the floor's start. Merged in the other half, the arriver came by
    // that door's own scene and stands where it left him.
    if (t.half != BtUraDongeon) {
        std::fprintf(stderr, "coop: arrival walk: none for player %d (its floor's arrival was in the other half: it stands where it came in)\n", player.n());
        return;
    }
    // coop-joinlate (Jep, 2026-11-02, on the walk coop-arrivalonce hid: "i wanted it not to happen, xiao already walked down the
    // stairs, she shouldn't do it a second time"): the arriver has had its arrival on its own copy (the game's floor entrance), so
    // at the lockstep it stands where that arrival ended, on both copies, and plays on from there: no walk again (it held her
    // screen black some 7 s more at the game's pace). DC_NETPLAY_MUTATE=arrival_walk_twice (twin): the walk again, as before.
    // coop-b4arrive (Jep's rc3 playtest: "P2 joined P1 on B4 and the floor entrance animation didn't play"; Jep 11-13: "start
    // playing the animation, and sync while the animation is playing"): not when the merge landed over its arrival as it played (a
    // pick join, CoopWorldsPickJoining): its own screen showed the game's entrance up to `from` (the record's tick the state set
    // landed at: the host's word in the last blob, NetplayEntranceFrom), so on both copies it goes on from there, the other
    // playing on.
    if (!cut && !NetplayMutated("arrival_walk_twice")) {
        sceVu0FVECTOR end;

        ArrivalStand(player, end);
        std::fprintf(stderr, "coop: arrival walk: none again for player %d (its own copy had its arrival): it stands at (%.0f %.0f %.0f)\n", player.n(),
                     end[0], end[1], end[2]);
        return;
    }
    g_arrival_walk.player = player;
    // (coop-b4arrive: a cut arrival goes on from the record's tick its own screen had reached
    g_arrival_walk.tick = cut ? std::clamp(from, 0, std::max(t.count - 1, 0)) : 0;
    g_arrival_walk.cut = cut;
    WalkerLoadArrival(player); // its own stairs motion, where its member has one
    // coop-joinatla: the stairwell door as the record has it, tick by tick (on both copies: the door is game state), and back to
    // where it stood at the end. DC_NETPLAY_MUTATE=arrival_door_shut (twin): left as it stands.
    CFrame *door = StairDoor();

    g_arrival_walk.door = door != nullptr;
    if (g_arrival_walk.door) {
        float lowest = t.samples[0].door;

        for (int i = 0; i < t.count; i++) {
            lowest = std::min(lowest, t.samples[i].door);
        }
        g_arrival_walk.door_before = door->position[1];
        door->SetPosition(door->position[0], t.samples[g_arrival_walk.tick].door, door->position[2]);
        std::fprintf(stderr, "coop: arrival walk: the stairwell door as recorded, from %.1f (at %.1f till now) down to %.1f\n", t.samples[g_arrival_walk.tick].door,
                     g_arrival_walk.door_before, lowest);
    }
    std::fprintf(stderr, "coop: arrival walk: player %d arrives from the stairs on both copies, %d ticks, from (%.0f %.0f %.0f)\n", player.n(), t.count,
                 t.samples[0].place[0], t.samples[0].place[1], t.samples[0].place[2]);
    if (cut) {
        std::fprintf(stderr, "coop: arrival walk: player %d's own arrival goes on from record tick %d (its screen showed %d before the state set), on its own screen too\n",
                     player.n(), g_arrival_walk.tick, from);
    }
}

// coop-b4arrive: this copy's own arrival on its floor as far as it has played (its record's ticks, the game's floor entrance under
// way), 0 none: what its screen showed of it before a merge's state set landed over it.
int ArrivalOwnShown() {
    const ArrivalTrail &t = g_arrival_trail;

    return t.recording == FloorKey() || (t.scene && t.key == FloorKey()) ? t.count : 0;
}

bool ArrivalWalkCut() {
    return g_arrival_walk.player.has() && g_arrival_walk.cut;
}

int ArrivalWalkRecordTick() {
    return g_arrival_walk.player.has() ? WalkAt() : -1;
}

coop::MaybePlayer ArrivalWalkPlayer() {
    return g_arrival_walk.player;
}

// coop-b9arrive (Jep's rc1 B9: after the resync neither player could drive the floor menu): a walk is its floor's, and the arriver's
// pad is neutral on both copies while it plays (Route). A resync on the floor in a walker's entrance leaves for the dungeon's
// entrance (its floor menu, which the host's pad answers: menu_owner 1): same mode, same map, the save's floor unchanged, so the
// walk's own "left the floor" end (ArrivalWalkTick: mode or floor key changed) never came; the walk went on, his pad neutral for
// good, and the menu answered nobody. Ended here on both copies alike, as the state is taken. DC_COOP_MUTATE=walk_past_resync
// (twin): it goes on, as before.
void ArrivalWalkEndAtResync() {
    if (g_arrival_walk.player.none()) {
        return;
    }
    if (CoopMutate("walk_past_resync")) {
        std::fprintf(stderr, "coop: %s walk: player %d's goes on past the resync (walk_past_resync)\n", g_arrival_walk.entrance ? "entrance" : "arrival",
                     g_arrival_walk.player.n());
        return;
    }
    std::fprintf(stderr, "coop: %s walk: player %d's ended by the resync (at its tick %d): the resync leaves the floor\n",
                 g_arrival_walk.entrance ? "entrance" : "arrival", g_arrival_walk.player.n(), g_arrival_walk.tick);
    g_arrival_walk = ArrivalWalk{};
}

void EntranceWalkStart(coop::MaybePlayer who, int walker, int gap, coop::MaybePlayer lead) {
    const ArrivalTrail &t = g_arrival_trail;
    const int           key = FloorKey();
    const bool          recording = t.recording == key;

    // (coop-b2scene: nor once the walk-in has gone into a scene: it stands beside the lead through it)
    if (mode != GAME_MODE_DUNGEON || (t.key != key && !recording) || t.count <= 0 || who.none() || WalkerRefused(who.get()) || ArrivalInScene()) {
        std::fprintf(stderr, "coop: entrance walk: none for player %d (no walk-in of this floor recorded: here %d, recorded %d, recording %d)\n", who.n(), key,
                     t.key, t.recording);
        if (t.key == key && who.has() && !WalkerRefused(who.get())) {
            sceVu0FVECTOR end;

            ArrivalStand(who.get(), end);
        }
        return;
    }
    const coop::PlayerNum player = who.get();
    g_arrival_walk = ArrivalWalk{};
    g_arrival_walk.player = player;
    g_arrival_walk.tick = 0;
    g_arrival_walk.entrance = true;
    g_arrival_walk.walker = walker;
    // Rule 3: the lead's walk-in began t.count ticks before this lockstep (its record so far, alike on both copies) and the walker's
    // gap after it. Within the window the walker's entrance starts its arrival-order offset after the lead's: held at its start
    // till then, or begun that far in already (the merge's black took longer). Outside it, from its start now, as before.
    {
        int at[2] = {0, EntranceWalkerOffset(coop::PlayerToWire(player), coop::PlayerToWire(lead), gap)}; // (cand1112c: the window's lead first on a tie; the arrival records keep numbers)
        const bool staggered = recording && at[1] >= 0 && gap <= kArrivalWindow;

        // coop-entrance2 round 6 (Jep 11-12, "no clipping anywhere"; x-entrwin-late on the forest: 6.3 apart, her held first frame on
        // his way out 181 ticks after his start): a later arrival's entrance never starts sooner than the floor's step after the lead's
        // (the forest's 220; elsewhere 24, which a later arrival has passed anyway).
        const int  step = EntranceOrderStep(kArrivalStep);
        const bool spaced = !staggered && recording && t.count < step;

        g_arrival_walk.shift = staggered ? at[1] - t.count : spaced ? step - t.count : 0;
        std::fprintf(stderr, "coop: entrance walk: player %d arrived %d ticks after the lead (window %d): %s, the lead %d ticks in: %s %d\n", player.n(), gap,
                     kArrivalWindow, staggered ? "by arrival order" : spaced ? "spaced to the floor's step" : "as it arrived", t.count,
                     g_arrival_walk.shift >= 0 ? "held at its start" : "begun into it", std::abs(g_arrival_walk.shift));
        std::fprintf(stderr, "coop: entrance walk: player %d's entrance starts %d ticks after the lead's\n", player.n(), t.count + g_arrival_walk.shift);
    }
    WalkerLoadArrival(player); // its own stairs motion, where its member has one
    // (The stairwell's door: the lead's walk-in, still under way, slides it as its script does; a record already ended, as the
    // arrival walk replays it.)
    CFrame *door = recording ? nullptr : StairDoor();

    g_arrival_walk.door = door != nullptr;
    if (g_arrival_walk.door) {
        g_arrival_walk.door_before = door->position[1];
        door->SetPosition(door->position[0], t.samples[0].door, door->position[2]);
    }
    sceVu0FVECTOR place;

    SamplePlace(t.samples[0], place);
    for (int i = 0; i < 3; i++) {
        g_arrival_walk.start[i] = place[i];
    }
    std::fprintf(stderr, "coop: entrance walk: player %d walks in from its start as walker %d on both copies, at (%.0f %.0f %.0f), the lead's way "
                         "from (%.0f %.0f %.0f), %d ticks of it recorded (the lead %s)\n",
                 player.n(), walker, place[0], place[1], place[2], t.samples[0].place[0], t.samples[0].place[1], t.samples[0].place[2], t.count,
                 recording ? "still walking in" : "walked in already");
    // coop-issuesweep (#311's desync E, a v0.3 log: one copy started the walker on the lead's very way, the other 7 beside it, from inputs the
    // line above did not name): every input of its start place, so a repeat names the one that differed.
    {
        const EntranceSpot *spot = EntranceSpotFor(selectMapNo, g_arrival_walk.walker);

        std::fprintf(stderr, "coop: entrance walk: its start place from map %d walker %d (asked %d) entrance %d moon %d spot %s right %.1f along %.1f own %d "
                             "way_right %.1f, the lead's yaw %.3f, gap %d, link tick %lld\n",
                     selectMapNo, g_arrival_walk.walker, walker, (int) g_arrival_walk.entrance, (int) MoonEntrance(),
                     spot == nullptr ? "none (the side 7)" : "table", spot != nullptr ? spot->right : 0.0f, spot != nullptr ? spot->along : 0.0f,
                     spot != nullptr ? (int) spot->own : 0, spot != nullptr ? spot->way_right : 0.0f, t.samples[0].yaw, gap,
                     (long long) NetplayLinkTick());
    }
    // coop-entrance2, rule 1: a separate arrival's entrance takes no character delay (rule 3's order instead).
    std::fprintf(stderr, "coop: entrance walk: player %d as %s, a separate arrival: delay %d\n", player.n(), EntranceCharaName(EntranceWalkChara()),
                 EntranceWalkDelay() - g_arrival_walk.shift);
    std::fflush(stderr);
}

bool EntranceWalkOn() {
    return g_arrival_walk.player.has() && g_arrival_walk.entrance;
}

// candfix2b (x-entrwin-p2near-temple, red 1 run in 4: "draws the walker at its spot"): the first tick a walker the partner draws
// stands drawn at its start, said once (CoopStep, after the partner's step): the row read it from the once-a-second draw line
// instead, which caught the walker's 25-45 ticks at its start only when its phase fell there.
void EntranceWalkDrawnTrace() {
    ArrivalWalk &w = g_arrival_walk;

    if (!EntranceWalkOn() || w.drawn_said || (w.player == coop::kHost && !EntranceWalkByPartner())) {
        return;
    }
    BodyScope walker(w.player.get().slot()); // (the walker's body; player 1's of her walk-in his own slot, R3 S11)

    if (!CurBody().visible || std::hypot(CurBody().pos[0] - w.start[0], CurBody().pos[2] - w.start[2]) > 1.0f) {
        return;
    }
    w.drawn_said = true;
    std::fprintf(stderr, "coop: entrance walk: player %d drawn at its start (%.0f %.0f %.0f) on walk tick %d, player %d's body\n", w.player.n(), CurBody().pos[0], CurBody().pos[1],
                 CurBody().pos[2], w.tick, coop::BodyPlayerNo().n());
}

// coop-entrwin: the entrance window for any number of players (design for three). The first to walk in leads (a tie: the lower
// player number); each other whose walk-in begins before the lead's ends is a walker, numbered 2, 3 ... in the order they began
// (a tie: the lower player number first), at its own entrance spot (EntranceSpotFor); any later is a scene-arriver (0).
void EntrancePlan(const EntranceArrival *in, int n, int lead_length, int *out) {
    int lead = -1;

    for (int i = 0; i < n; i++) {
        out[i] = 0;
        if (in[i].start >= 0 && (lead < 0 || in[i].start < in[lead].start || (in[i].start == in[lead].start && in[i].player < in[lead].player))) {
            lead = i;
        }
    }
    if (lead < 0) {
        return;
    }
    out[lead] = 1;
    for (int i = 0; i < n; i++) {
        if (i == lead || in[i].start < 0 || in[i].start >= in[lead].start + lead_length) {
            continue;
        }
        int before = 0; // walkers who began before this one

        for (int j = 0; j < n; j++) {
            if (j != i && j != lead && in[j].start >= 0 && in[j].start < in[lead].start + lead_length &&
                (in[j].start < in[i].start || (in[j].start == in[i].start && in[j].player < in[i].player))) {
                before++;
            }
        }
        out[i] = 2 + before;
    }
}

// Test hook (DC_COOP_TEST_ENTRANCE_PLAN=1, the row x-entrwin-plan): the plan for three players in four cases, and each dungeon's
// walker spots (2 and 3) beside a lead at (0 0 0) facing +z, then the copy ends.
void EntrancePlanTest() {
    struct Case {
        const char     *name;
        EntranceArrival in[3];
        int             length;
    };
    static const Case kCases[] = {
        {"all within", {{1, 0}, {2, 6}, {3, 60}}, 357},
        {"third late", {{1, 0}, {2, 6}, {3, 400}}, 357},
        {"tie first", {{1, 30}, {2, 0}, {3, 0}}, 357},
        {"second late", {{1, 120}, {2, 500}, {3, 100}}, 357},
    };
    for (const Case &c : kCases) {
        int out[3];

        EntrancePlan(c.in, 3, c.length, out);
        std::fprintf(stderr, "coop: entrance plan: %s:", c.name);
        for (int i = 0; i < 3; i++) {
            std::fprintf(stderr, " p%d %s%s", c.in[i].player, out[i] == 1 ? "lead" : out[i] >= 2 ? "walker " : "arriver",
                         out[i] >= 2 ? std::to_string(out[i]).c_str() : "");
        }
        std::fprintf(stderr, "\n");
    }
    const int map_was = selectMapNo;

    for (int map = 0; map < 6; map++) {
        const float at[3] = {0.0f, 0.0f, 0.0f};
        float       two[4], three[4], turn = 0.0f;

        selectMapNo = map;
        EntranceSpotPlace(at, 0.0f, 2, two, &turn);
        EntranceSpotPlace(at, 0.0f, 3, three, &turn);
        std::fprintf(stderr, "coop: entrance table: map %d walker 2 at (%.0f %.0f) walker 3 at (%.0f %.0f), %.0f apart\n", map, two[0], two[2], three[0],
                     three[2], std::hypot(two[0] - three[0], two[2] - three[2]));
    }
    selectMapNo = map_was;
    // coop-entrance2: the six characters' rules: each one's delay together (none apart), and its spot round Moon Sea's pad (centre
    // (0 0 0), the pad facing +z), with the nearest other spot (the beams' room).
    const float centre[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    for (int chara = 0; chara < 6; chara++) {
        float spot[4];
        float nearest = 1e9f;

        MoonSpotAt(chara, centre, 0.0f, spot);
        for (int other = 0; other < 6; other++) {
            float there[4];

            if (other != chara) {
                MoonSpotAt(other, centre, 0.0f, there);
                nearest = std::min(nearest, std::hypot(spot[0] - there[0], spot[2] - there[2]));
            }
        }
        std::fprintf(stderr, "coop: entrance chara: %s apart %d, moon spot (%.1f %.1f) %.1f from the centre, nearest other %.1f\n",
                     EntranceCharaName(chara), 0, spot[0], spot[2],
                     std::hypot(spot[0], spot[2]), nearest);
    }
    // rule 3: arrivals (player @ the tick its walk-in began) and each one's entrance start by arrival order
    static const EntranceArrival kArrivalCases[][3] = {{{1, 0}, {2, 6}, {3, -1}}, {{1, 6}, {2, 0}, {3, -1}}, {{1, 0}, {2, 3}, {3, 6}},
                                                       {{1, 6}, {2, 3}, {3, 0}},  {{1, 0}, {2, 6}, {3, 30}}, {{1, 0}, {2, 30}, {3, -1}}};

    for (const auto &arrival_case : kArrivalCases) {
        int out[3];

        EntranceArrivalOffsets(arrival_case, 3, out);
        std::fprintf(stderr, "coop: entrance arrivals:");
        for (int i = 0; i < 3; i++) {
            if (arrival_case[i].start >= 0) {
                std::fprintf(stderr, " p%d@%d %d", arrival_case[i].player, arrival_case[i].start, out[i]);
            }
        }
        std::fprintf(stderr, "\n");
    }
    // cand1112c: a window walker's start after the lead's, by the walker's player and its gap in ticks (the lead first on a tie)
    // (coop-lintdown: each walker behind each lead it can have, "w<walker>/l<lead>@<gap> <offset>")
    std::fprintf(stderr, "coop: entrance walker offsets:");
    for (int lead = 1; lead <= 3; lead++) {
        for (int player = 1; player <= 3; player++) {
            for (int gap : {-1, 0, 3}) {
                if (player != lead) {
                    std::fprintf(stderr, " w%d/l%d@%d %d", player, lead, gap, EntranceWalkerOffset(player, lead, gap));
                }
            }
        }
    }
    std::fprintf(stderr, "\n");
    // the order together (round 3): each case's characters, as listed, and their offsets
    static const int kOrderCases[][4] = {{0, 1, -1, -1}, {1, 0, -1, -1}, {1, 2, 3, -1}, {3, 2, 1, -1}, {5, 0, 4, 2}, {4, -1, -1, -1}};

    for (const auto &order_case : kOrderCases) {
        int n = 0;
        int out[4] = {};

        while (n < 4 && order_case[n] >= 0) {
            n++;
        }
        EntranceOrderOffsets(order_case, n, out);
        std::fprintf(stderr, "coop: entrance order:");
        for (int i = 0; i < n; i++) {
            std::fprintf(stderr, " %s %d", EntranceCharaName(order_case[i]), out[i]);
        }
        std::fprintf(stderr, "\n");
    }
    std::fflush(stderr);
}

// coop-latefall (Jep's 2026-10-27 run: P1 joined B1 where P2 already played; Xiao fell through the floor, then the copies parted):
// every floor's arrival, script 100, loads its stairwell as an event actor (B1: dun/d01/stair_mos/in01.chr into NPC 1), so
// coop-b2join's "an actor loaded" took each plain walk-in for a scene like B2's cat (dun/d01/event/e614c04cat.chr). A scene's own
// pack is what tells them apart.
void ArrivalChrFile(int index, const char *path) {
    if (index < 0 || index >= 16) {
        return;
    }
    // coop-entrance2: nor Moon Sea's beam (dun/d05/effect/d05taiho.chr, its entrance's own effect: script 100's function 0xc428 loads it
    // as actor 0): read as a scene, its walk-in took the scene join, FloorIntro was off there and the partner stood on the pad from the
    // first tick (spots.png's moon rows). DC_COOP_MUTATE=moon_beam_scene (twin): a scene, as before.
    const bool entrance_effect = path != nullptr && std::strstr(path, "/effect/") != nullptr && std::strncmp(path, "dun/d0", 6) == 0; // (cand1112c: its switch removed, no row turned it on)
    const bool scene = path != nullptr && path[0] != 0 && std::strstr(path, "/stair_mos/") == nullptr && !entrance_effect;

    g_scene_pack_bits = scene ? g_scene_pack_bits | (1u << index) : g_scene_pack_bits & ~(1u << index);
}

bool ArrivalScenePackLoaded() {
    return g_scene_pack_bits != 0;
}

// coop-entrwin: player 1 walks in as a walker while player 2 leads the walk-in and it is still hers (coop-sceneowner: her floor
// merge in her floor's opening keeps her the game's player till its end, CoopWorldsSceneOwner): the game's player is her then, so
// his entrance is the partner's, drawn as his member (coop_core's partner pick, EntranceWalkMember); at her walk-in's end the
// handover makes him the game's player where his entrance has come to (g_scene_handover.toan, kept here each tick) and his walk
// goes on as player 1's. Probed (qr0, P2 2.3 s ahead): his walk moved the game's player, hers, to his spot, nothing of him was drawn,
// and at the handover she was put at his spot and fell through the floor.
// candfix2b (x-entrance-cave-p1-window, red whenever player 1 was the walker): her scene is read from its handover (due) itself,
// not CoopWorldsSceneOwner, whose "not apart" comes a tick after the lockstep's start: on the walk's first tick his walk took the
// game's player as his and wrote his start into it (ArrivalWalkPlayerOne). The game's player was her, carried by the cave's stairs
// node, so her local place became his start (1181 24 1861) under the node: she was drawn some 2000 away through the whole stairs
// on both screens (his walker too, on her record of it), and hidden as far away on his. The walker's entrance runs only linked
// (both copies), so the handover's due is her scene there.
bool EntranceWalkByPartner() {
    const bool handed_scene = (g_scene_handover.due.has() && mode == GAME_MODE_DUNGEON);

    return g_arrival_walk.player == coop::kHost && g_arrival_walk.entrance && handed_scene;
}

int EntranceWalkMember() {
    return EntranceWalkByPartner() ? g_scene_handover.member : -1;
}

// Player 1's arrival: the game's player put on the record's way before its motion steps (CoopBeforeMotion).
void ArrivalWalkPlayerOne() {
    const ArrivalTrail &t = g_arrival_trail;
    const ArrivalWalk  &w = g_arrival_walk;

    if (w.player != coop::kHost || CharaFrame == nullptr || t.count <= 0 || EntranceWalkByPartner()) {
        return;
    }
    const ArrivalSample &s = t.samples[WalkAt()];
    sceVu0FVECTOR        place;

    SamplePlace(s, place);
    CharaFrame->SetPosition(place);
    CharaFrame->SetRotation(0.0f, SampleYaw(s), 0.0f);
    CharaMain.SetPosition(place);
    BtActStatus.motion_no = WalkMotion(&CharaMain, s.motion, SampleMoves(WalkAt()));
    WalkTrace(coop::kHost, place, SampleYaw(s), BtActStatus.motion_no);
    if (CoopWorldsSceneOwner().none()) { // (the game's player his: under entrance_his_as_player it is hers, her walk-in's motion her own)
        WalkMotionHeld(&CharaMain, BtActStatus.motion_no);
    }
}

// Player 2's arrival: the partner on the record's way, playing it (CoopStep, in Walk's place). False when hers is not playing.
bool ArrivalWalkPartner() {
    const ArrivalTrail &t = g_arrival_trail;
    const ArrivalWalk  &w = g_arrival_walk;

    // (coop-samecam: the body in scope's, any of players 2-6: the partner's step and each seat's ask it alike. Player 1's walker drawn by
    // the partner, by_partner, is the pair's walk-in handover: the partner body's alone)
    const bool by_partner = w.player == coop::kHost && WalkerIsBodyInScope(); // (R3 S11: the pair's handover, player 1's walk as his own body)

    if (!WalkerIsBodyInScope() || CurBodyObject() == nullptr || t.count <= 0) {
        return false;
    }
    const ArrivalSample &s = t.samples[WalkAt()];

    // (round 6, x-entrwin-p2first 0.7 apart: player 1's walker drawn by the partner as his member had no stairs motion of its own
    // loaded, only player 2's walker loaded one, so his body stood idle at the niche's one end while hers walked out onto it.
    // LoadArrival loads it once for the member the partner shows.)
    if (by_partner && w.entrance) {
        LoadArrival();
    }
    // coop-joinentrance (Jep's v0.2.2 playtest, "xiao's level entrance animation didn't play"): her arrival cut by the host's state
    // (a pick join, coop-b4arrive) starts at the lockstep, and her member's body loads after it, on both copies (her copy took the
    // host's state, which had no body of hers on the floor): ArrivalWalkStart's LoadArrival found no body, so her stairs motion was
    // never loaded and the walk stood her idle at the stairs' top (the forest's record keeps her place there: its stairs motion
    // carries her down) for the whole of it, then put her at its end. Loaded once her body is there (LoadArrival loads once a body).
    // DC_COOP_MUTATE=cut_arrival_no_stairs (twin): at the walk's start only, as before.
    if (!by_partner && !w.entrance && !CoopMutate("cut_arrival_no_stairs")) {
        LoadArrival();
    }
    const int motion = WalkMotion(CurBody().chara, s.motion, SampleMoves(WalkAt()));

    if (!by_partner && !w.entrance && s.motion == 100) {
        g_arrival_walk.stairs_want++;
        g_arrival_walk.stairs_played += motion == 100 ? 1 : 0;
    }

    SamplePlace(s, CurBody().pos);
    if (by_partner) { // (where he becomes the game's player at her walk-in's end)
        g_scene_handover.toan[0] = CurBody().pos[0];
        g_scene_handover.toan[1] = CurBody().pos[1];
        g_scene_handover.toan[2] = CurBody().pos[2];
        g_scene_handover.yaw = SampleYaw(s);
        g_scene_handover.guessed = 0; // (his own walk's place: not a guess)
    }
    CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
    CurBody().chara->frame->SetPosition(CurBody().pos);
    CurBody().chara->frame->SetRotation(0.0f, SampleYaw(s), 0.0f);
    if (motion != CurBody().motion) {
        PlayMotion(motion, 4);
    }
    WalkMotionHeld(CurBody().chara, motion);
    WalkTrace(coop::BodyPlayerNo(), CurBody().pos, SampleYaw(s), motion);
    return true;
}

// coop-samecam test hook (DC_COOP_TEST_ARRIVAL_WALKS=F:P,P,...): on floor F (1 up), with no walk playing and its arrival recorded, the next listed
// player's arrival walk starts (as a cut one from its start: it plays), 60 link ticks after the last one ended, every copy alike: the same walk
// by player 2 and by player 3 for a test to compare (DC_COOP_TEST_WALK_TRACE).
static long long g_walks_ended = -1; // (the test's: the link tick its last walk ended, -1 before the first)
COOP_LOCAL(g_walks_ended, "a test's: the link tick this copy's last walk ended");

static void ArrivalWalksTestEnded() {
    if (g_walks_ended >= 0) {
        g_walks_ended = NetplayLinkTick();
    }
}

static void ArrivalWalksTest() {
    static const char *const list = TestEnv("DC_COOP_TEST_ARRIVAL_WALKS");
    COOP_LOCAL_FN(test) static std::size_t       next = 0;
    long long               &ended = g_walks_ended;

    const char *colon = list != nullptr ? std::strchr(list, ':') : nullptr;

    if (colon == nullptr || UserStatus == nullptr || UserStatus->cur_floor + 1 != std::atoi(list) || g_arrival_trail.key != FloorKey() ||
        g_arrival_trail.count <= 0 || NetplayLinkTick() <= 0) {
        return;
    }
    if (ended < 0) {
        ended = NetplayLinkTick();
    }
    const std::string all = colon + 1;
    std::size_t       at = 0;

    for (std::size_t i = 0; i < next && at != std::string::npos; i++) {
        at = all.find(',', at);
        at = at != std::string::npos ? at + 1 : at;
    }
    if (at == std::string::npos || at >= all.size() || NetplayLinkTick() < ended + 60) {
        return;
    }
    const coop::MaybePlayer player = coop::PlayerFromWire(std::atoi(all.c_str() + at)); // (a test's setting)

    next++;
    std::fprintf(stderr, "coop: test: player %d's arrival walk starts at link tick %lld\n", player.n(), (long long) NetplayLinkTick());
    ArrivalWalkStart(player, true, 0);
    ended = g_arrival_walk.player.none() ? NetplayLinkTick() : 1LL << 60; // (refused: the next one 60 on; else after its end)
}

// coop-samewalk: kCmdArrivalWalk (the host's word, netplay's star join): player a's own arrival, cut by its join back into its group, goes on
// from record tick c on every copy alike, as a pair's cut arrival does at its lockstep (ArrivalWalkStart's cut).
static void ApplyArrivalWalk(int sender, const NetCommand &command, std::int64_t tick) {
    const coop::MaybePlayer player = coop::PlayerFromWire(command.a); // (the wire's)

    if (sender != 1 || !player.joiner()) {
        return;
    }
    std::fprintf(stderr, "coop: arrival walk: player %d's cut arrival goes on from record tick %u (the host's word) at link tick %lld\n", player.n(), command.c,
                 (long long) tick);
    ArrivalWalkStart(player, true, (int) command.c);
}

[[maybe_unused]] static const bool g_arrival_walk_handler = (NetplaySetCommandHandler(kCmdArrivalWalk, ApplyArrivalWalk), true);
COOP_SHARED(g_arrival_walk_handler);

// Once a tick (CoopStep, both copies): the walk goes on, and at its end the arriver stands where play started.
void ArrivalWalkTick() {
    const ArrivalTrail &t = g_arrival_trail;
    ArrivalWalk        &w = g_arrival_walk;

    if (w.player.none()) {
        ArrivalWalksTest();
        return;
    }
    // (coop-entrwin: a walker's entrance plays the lead's walk-in while it is still recorded, behind it)
    const bool recording = w.entrance && t.recording == FloorKey();

    if (mode != GAME_MODE_DUNGEON || (t.key != FloorKey() && !recording)) {
        std::fprintf(stderr, "coop: arrival walk: player %d's ended early (left the floor)\n", w.player.n());
        w = ArrivalWalk{};
        return;
    }
    CFrame *door = w.door ? StairDoor() : nullptr;

    if (recording && WalkAt() + 1 >= t.count) {
        return; // (the record's next tick not made yet: never while the lead walks in ahead of the walker)
    }
    // cand1112c (Jep 11-12: players who pick the same floor play their entrances in the window, by arrival order; it gets the together
    // walk-in's treatment): the temple's door (EntranceDoors' two halves) shut behind the lead, before the walker was through
    // (coop-entrance2 round 7's cause, together). While a walker plays its entrance the door stands where the walker's moment of the
    // lead's way had it whenever that is more open than the script's own now: it shuts behind the last walker, on both copies alike
    // (the record is game state).
    if (w.entrance && selectMapNo == 3 && t.count > 0) {
        static float door_most = 0.0f;
        static int   lead_closing = -1;
        static int   live_closed = -1;
        static int   through = -1;
        static bool  logged = false;
        CFrame      *pieces[2] = {nullptr, nullptr};
        int          axis = 1;
        const int    door_n = EntranceDoors(pieces, &axis);
        const float  start = t.samples[0].halves;

        if (w.tick == 0) {
            door_most = start;
            lead_closing = live_closed = through = -1;
            logged = false;
            g_door_written = 1e9f;
        }
        if (door_n > 0) {
            if (pieces[0]->position[axis] != g_door_written) {
                g_door_script = pieces[0]->position[axis];
            }
            const float live = g_door_script;
            const int   at = WalkAt();
            const float mine = t.samples[std::min(at, t.count - 1)].halves;

            if (std::fabs(live - start) >= std::fabs(door_most - start)) {
                door_most = live;
            } else if (lead_closing < 0 && std::fabs(door_most - start) > 1.0f) {
                lead_closing = recording ? t.count - 1 : at;
            }
            const bool  ended = w.tick + 1 >= t.count + EntranceWalkDelay();

            (void) mine;
            if (through < 0 && lead_closing >= 0 && at >= lead_closing) {
                through = w.tick;
            }
            // (coop-entrance8: draw-only, as together: fully open till the walker reaches the lead's closing point, then the record's
            // close (the lead's door from its closing tick on), from its first frame, one a tick; nothing writes the halves but the script)
            const int   k = through >= 0 ? w.tick - through : -1;
            const int   at_close = lead_closing >= 0 && k >= 0 ? lead_closing + k : -1;
            const bool  delay = lead_closing >= 0 && !ended && (k < 0 || at_close < t.count) &&
                               std::fabs(live - start) < std::fabs(door_most - start) + 0.01f;
            const float held = !delay ? live : k < 0 ? door_most : t.samples[at_close].halves;

            g_door_draw = delay ? held : 1e9f;
            {
                // (as it has played: the record's close from the lead's closing tick, in order, one a tick; x-entrance/x-entrwin read it)
                static int close_n = -1;

                if (w.tick == 0) {
                    close_n = -1;
                    g_door_drawn = DoorDrawn{};
                }
                if (close_n < 0 && lead_closing >= 0) { // (once the record holds the close to shut)
                    int n = 0;

                    while (lead_closing + n < t.count && std::fabs(t.samples[lead_closing + n].halves - start) > 0.01f) {
                        n++;
                    }
                    close_n = lead_closing + n < t.count ? n + 1 : -1;
                }
                if (close_n > 0 && k == close_n) {
                    std::fprintf(stderr, "coop: entrance walk: map 3 door: retail's close played in order, %d frames from %.1f to %.1f, from its tick %d; the "
                                         "walker through at %d, the lead's close began at record tick %d\n",
                                 close_n, t.samples[lead_closing].halves, t.samples[lead_closing + close_n - 1].halves, through, through, lead_closing);
                    std::fprintf(stderr, "coop: entrance walk: map 3 door drawn: %d draws, the halves' largest step %.2f/%.2f, side changes %d/%d, opened again %d/%d\n",
                                 g_door_drawn.draws, g_door_drawn.most_step[0], g_door_drawn.most_step[1], g_door_drawn.side_changes[0],
                                 g_door_drawn.side_changes[1], g_door_drawn.reopened[0], g_door_drawn.reopened[1]);
                }
            }
            if (live_closed < 0 && lead_closing >= 0 && std::fabs(held - start) < std::fabs(door_most - start) - 0.5f) {
                live_closed = w.tick;
            }
            if (!logged && (live_closed >= 0 || ended)) {
                logged = true;
                std::fprintf(stderr, "coop: entrance walk: map 3 door: the lead's closing at record tick %d, the walker through at its tick %d, it closes as "
                                     "drawn at its tick %d\n",
                             lead_closing, through, live_closed);
            }
        }
    }
    // coop-entrance2 (Jep 11-12, "no clipping anywhere"): a window walker's entrance, the two bodies (hips) while both are drawn: the
    // nearest and the first tick closer than 8, said as it plays out (x-entrwin reads it); every tick with DC_COOP_TEST_ENTRANCE_BODIES.
    static float walk_near = 1e9f;
    static int   walk_near_tick = -1;
    static int   walk_close_tick = -1;

    if (w.tick == 0) {
        walk_near = 1e9f;
        walk_near_tick = walk_close_tick = -1;
    }
    BodyScope walker_body(w.player.get().slot()); // (coop-samecam: the walker's body; R3 S11: player 1's walker his own slot, PairStepPlayer's)
    LintSite  site("camera arrival walk");

    // (R3 S11, Jep 11-29: no measure while the walker is the game's player (her own walk-in in her floor's scene): its body is the globals,
    // the game's player's here too; its slot a record no step keeps. A test measure: nothing else reads it.)
    if (w.entrance && !ScopeIsResident() && CurBodyObject() != nullptr && CurBody().chara->frame != nullptr && CurBody().chara->frame->child != nullptr &&
        CharaMain.frame != nullptr && CharaMain.frame->child != nullptr && !EntranceLeadHidden() && !EntrancePartnerHidden()) {
        sceVu0FMATRIX his;
        sceVu0FMATRIX hers;

        CharaMain.frame->child->GetLWMatrix(his);
        CurBody().chara->frame->child->GetLWMatrix(hers);
        const float apart = std::hypot(his[3][0] - hers[3][0], his[3][2] - hers[3][2]);

        if (apart < walk_near) {
            walk_near = apart;
            walk_near_tick = w.tick;
        }
        if (apart < 8.0f && walk_close_tick < 0) {
            walk_close_tick = w.tick;
        }
    }
    // coop-entrance2 round 6 (Jep 11-12, "no clipping anywhere"; x-entrwin-near-temple 7.0, p2near-temple 0.2): the temple's walker
    // waits on the way while its next step would bring it within kWalkHoldBack of the other (its delay grows by the ticks it waits;
    // not drawn while that keeps it at its start), as together.
    constexpr float kWalkHoldBack = 10.0f;

    // (only while the lead still walks in: stopped at the end, the walker beside him would wait for ever: x-entrwin-p2near-temple)
    // cand1112c (x-entrance-forest-window: 0.2 apart, the walker on the lead stood at the niche's end, his walk-in played out; the
    // window's lead plays on, not held as together's stand-in that walks on): the forest's walker holds back the same way.
    const bool holds_back = selectMapNo == 3 || selectMapNo == 1;

    if (w.entrance && holds_back && recording && w.tick >= EntranceWalkDelay() && t.count > 0) {
        sceVu0FVECTOR next;

        SamplePlace(t.samples[std::min(WalkAt() + 1, t.count - 1)], next);
        const float *other = w.player != coop::kHost || EntranceWalkByPartner() ? CharaMain.pos : g_bodies[coop::BesidePlayer().slot()].pos; // (R3 S11, Jep 11-29: player 1's walker holds back from the one beside him (coop-onepath S5: BesidePlayer, was player 2 by number); not his own walker slot)

        w.shift += std::hypot(next[0] - other[0], next[2] - other[2]) < kWalkHoldBack ? 1 : 0;
    } else if (w.entrance && holds_back && !recording && w.tick > EntranceWalkDelay() && t.count > 0) {
        // (the lead's walk-in over and stopped at its end: a next step within kWalkHoldBack ends the walk where it is bound, its spot
        // beside him (14), not 7 at his side on his way: x-entrwin-near-temple, 7.0 at walk tick 435)
        sceVu0FVECTOR next;

        SamplePlace(t.samples[std::min(WalkAt() + 1, t.count - 1)], next);
        const float *other = w.player != coop::kHost || EntranceWalkByPartner() ? CharaMain.pos : g_bodies[coop::BesidePlayer().slot()].pos; // (R3 S11, Jep 11-29: player 1's walker holds back from the one beside him (coop-onepath S5: BesidePlayer, was player 2 by number); not his own walker slot)

        if (std::hypot(next[0] - other[0], next[2] - other[2]) < kWalkHoldBack) {
            w.tick = t.count + EntranceWalkDelay() - 1;
        }
    }
    if (w.entrance && w.tick > EntranceWalkDelay()) { // (round 6: it has stepped once its record's tick moves on from where it began)
        w.first_at = w.first_at < 0 ? WalkAt() : w.first_at;
        w.stepped = w.stepped || WalkAt() > w.first_at || selectMapNo != 3;
    }
    // coop-b4arrive: what the arriver's own screen showed a second into its cut arrival (its rows read it: shown, not black).
    if (w.cut && w.tick == 60 && w.player == coop::LinkPlayer()) {
        std::fprintf(stderr, "coop: arrival walk: player %d's own screen at walk tick 60: %s\n", w.player.n(), NetplayArrivalBlack() ? "black" : "shown");
    }
    if (++w.tick < t.count + (w.entrance ? EntranceWalkDelay() : 0)) {
        if (door != nullptr) {
            door->SetPosition(door->position[0], t.samples[WalkAt()].door, door->position[2]);
        }
        if (CoopDebug() && w.tick % 30 == 0) {
            const ArrivalSample &s = t.samples[WalkAt()];

            std::fprintf(stderr, "coop: arrival walk: player %d tick %d at (%.0f %.0f %.0f) motion %d door %.1f\n", w.player.n(), w.tick, s.place[0],
                         s.place[1], s.place[2], s.motion, StairDoor() != nullptr ? StairDoor()->position[1] : -999.0f);
        }
        return;
    }
    if (door != nullptr) {
        door->SetPosition(door->position[0], w.door_before, door->position[2]);
    }
    sceVu0FVECTOR end;

    ArrivalStand(w.player.get(), end);
    g_arrival_stood[w.player.get().slot()] = NetplayLinkTick(); // (DC_COOP_TEST_ARRIVAL_STICK)
    std::fprintf(stderr, "coop: %s walk: player %d's %s played out (%d ticks): at (%.0f %.0f %.0f)\n", w.entrance ? "entrance" : "arrival", w.player.n(),
                 w.entrance ? "own entrance" : "arrival", w.tick, end[0], end[1], end[2]);
    if (!w.entrance && w.player != coop::kHost) { // coop-joinentrance: its stairs motion as its body played it on this copy
        std::fprintf(stderr, "coop: arrival walk: player %d's body played its stairs motion on %d of the walk's %d stairs ticks\n", w.player.n(), w.stairs_played,
                     w.stairs_want);
    }
    // coop-b4arrive: a cut arrival's end is where the floor's start ("go dungeon", movechara's) puts up the floor's title and slides the
    // HUD in, which the other's state had taken the arriver's copy past: its own screen gets them now (draw-only counters, which no
    // checksum reads; the other copy's screen keeps its own, its title long over).
    if (w.cut && w.player == coop::LinkPlayer()) {
        FloorTitleOn();
        std::fprintf(stderr, "coop: arrival walk: player %d's floor title up on its own screen (floor %d)\n", w.player.n(),
                     UserStatus != nullptr ? UserStatus->cur_floor + 1 : -1);
    }
    if (w.entrance && walk_near_tick >= 0) {
        std::fprintf(stderr, "coop: entrance walk: on map %d the bodies came %.1f apart at their nearest (tick %d), first closer than 8 at %d\n", selectMapNo,
                     walk_near, walk_near_tick, walk_close_tick);
    }
    std::fflush(stderr);
    w = ArrivalWalk{};
    ArrivalWalksTestEnded();
}

long long ArrivalStoodTick(PlayerNum player) {
    return g_arrival_stood[player.slot()];
}

// The arriver where its arrival ends (end: where): where play started on the floor, beside the other player when that one stands
// there, with its camera reset behind it.
static void ArrivalStand(coop::PlayerNum player, float *end) {
    const ArrivalTrail &t = g_arrival_trail;

    end[0] = t.end[0];
    end[1] = t.end[1];
    end[2] = t.end[2];
    end[3] = 1.0f;

    // coop-entrwin: a walker's own entrance ends at its spot where the lead's walk-in ended (in the lead's frame there), beside the
    // lead if he still stands there; moved aside only when another player stands on that very spot.
    const bool entrance = g_arrival_walk.entrance && g_arrival_walk.player == player;
    float      end_yaw = t.end_yaw;

    if (entrance) {
        float turn = 0.0f;

        EntranceSpotPlace(t.end, t.end_yaw, g_arrival_walk.walker, end, &turn);
        end_yaw = t.end_yaw + turn;
    }

    // The other player may stand at or near where play starts (the one there first, not moved since its own arrival): the arriver ends
    // beside it, at its right hand or else its left (the way clear), not inside or behind it (x-floor-join -JoinVisuals: Toan hidden
    // under Xiao, then behind her camera, on her screen).
    // v0.3 playtest 2 (G2, Jep 11-30; R3 S11's one rule): the game's player here is the copy's resident (ResidentPlayer()), not player 1
    // by number: his game closed while her own entrance walk played on her copy, which went apart and made her the resident; the walk's
    // end then placed her by her slot (no body: "scope: LINT: resident's body read in its own scope ... in camera arrival walk", PC-02
    // run 20261130-115638). Now the resident stands by the globals (her own body and camera), every other player by its slot.
    // DC_COOP_MUTATE=stand_player1_globals (twin): player 1 by number, as before.
    const bool   game = CoopMutate("stand_player1_globals") ? player.host() : player == coop::PlayerFromWire(ResidentPlayer());
    const float *other = game ? g_bodies[PlayerSlot(player.host() ? 2 : 1)].pos : CharaMain.pos; // (by number: the game's player ends beside the pair's partner)

    // coop-v04-doorstuck test hook (DC_COOP_TEST_STAND_ON_TRAIL=<units>): the game's player, the other, is stood on the arrival's own trail that
    // many units back from its end (Jep's 12-08 case: he stood in the stairwell's doorway, walls at both hands), every copy alike, as the
    // arriver's walk ends.
    if (const int back = TestEnvInt("DC_COOP_TEST_STAND_ON_TRAIL", -1); back >= 0 && !game && CharaFrame != nullptr && t.count > 0) {
        int k = t.count - 1;

        while (k > 0 && std::hypot(t.samples[k].place[0] - t.end[0], t.samples[k].place[2] - t.end[2]) < (float) back) {
            k--;
        }
        sceVu0FVECTOR on = {t.samples[k].place[0], t.samples[k].place[1], t.samples[k].place[2], 1.0f};

        CharaFrame->SetPosition(on);
        CharaMain.SetPosition(on);
        sceVu0CopyVector(CharaMain.pos, on);
        std::fprintf(stderr, "coop: test: the game's player stood on the arrival's trail %d back from its end, at (%.1f %.1f %.1f)\n", back, on[0], on[1], on[2]);
    }

    if (std::hypot(other[0] - end[0], other[2] - end[2]) < (entrance ? 0.5f : 2.5f) * kSpawnDistance) {
        const float side[2] = {cosf(t.end_yaw), -sinf(t.end_yaw)};

        for (const float sign : {-1.0f, 1.0f}) {
            sceVu0FVECTOR beside = {other[0] + sign * kSpawnDistance * side[0], end[1], other[2] + sign * kSpawnDistance * side[1], 1.0f};

            if (PathClear(other, beside) || sign > 0.0f) {
                sceVu0CopyVector(end, beside);
                break;
            }
        }
        std::fprintf(stderr, "coop: arrival stand: the arriver beside the other at (%.1f %.1f %.1f), at (%.1f %.1f %.1f)\n", other[0], other[1], other[2],
                     end[0], end[1], end[2]);
    }

    if (game && CharaFrame != nullptr) {
        CharaFrame->SetPosition(end);
        CharaFrame->SetRotation(0.0f, end_yaw, 0.0f);
        CharaMain.SetPosition(end);
        BtActStatus.motion_no = 0;
        ResetArrivalCamera(&MainCamera__4, end, end_yaw); // coop-arrivalcam: on both copies (his camera is game state)
        return;
    }
    if (game) {
        return;
    }
    BodyScope walker(player.slot()); // (coop-samecam: any of players 2-6, the walker's own body and camera)

    if (CurBodyObject() != nullptr) {
        sceVu0CopyVector(CurBody().pos, end);
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->frame->SetRotation(0.0f, end_yaw, 0.0f);
        PlayMotion(0, 0);
        ResetArrivalCamera(CurCamera().ready ? CurCamera().camera : nullptr, end, end_yaw); // coop-arrivalcam: hers, stepped on both
    } else {
        // coop-joinlate: her member not loaded yet at the lockstep (a join by the host's state, "the copies start apart": it loads
        // after, on both copies, and its first load put her beside him, 149 from the stairs): that load puts her here, once
        // (coop_party.cpp's arrive_floor, as a join from her own arrival does).
        CurOwn().arrive_floor = FloorKey();
        CurOwn().arrive_pos[0] = end[0];
        CurOwn().arrive_pos[1] = end[1];
        CurOwn().arrive_pos[2] = end[2];
        CurOwn().arrive_yaw = t.end_yaw;
        std::fprintf(stderr, "coop: arrival walk: player %d's member loads at (%.0f %.0f %.0f), where its arrival ended\n", player.n(), end[0], end[1], end[2]);
    }
}

// coop-arrivalcam: the camera this copy draws the walk from, when it is the arriver's copy: the event's own, as the record has it at
// this tick of the walk. False otherwise (the other copy keeps its own camera) and for the twin arrival_follow_cam.
bool ArrivalWalkView(float *eye, float *ref) {
    const ArrivalTrail &t = g_arrival_trail;
    const ArrivalWalk  &w = g_arrival_walk;

    if (w.player.none() || w.player != coop::LinkPlayer() || t.count <= 0 || ArrivalInScene()) { // (a scene: its own camera)
        return false;
    }
    const ArrivalSample &s = t.samples[WalkAt()];
    // coop-entrwin: a walker's own entrance: the walk-in's camera moved by its spot from the lead's way (as FloorIntro's view
    // moves the opening's camera by where the partner stands), so its screen frames it as the lead's framed him.
    sceVu0FVECTOR place;

    SamplePlace(s, place);
    for (int i = 0; i < 3; i++) {
        const float shift = w.entrance ? place[i] - s.place[i] : 0.0f;

        eye[i] = s.eye[i] + shift;
        ref[i] = s.ref[i] + shift;
    }
    eye[3] = ref[3] = 1.0f;
    return true;
}

// coop-entrance2: the character the floor's lead is drawn as (the game's player: his, or hers while her walk-in is hers or her copy
// stands her member in for his), and a walker's (its own entrance in the window).
int EntranceLeadChara() {
    if (CoopWorldsSceneOwner().has()) {
        return g_scene_handover.her;
    }
    if (const int stand_in = CoopWorldsEntryStandIn(); stand_in >= 0) {
        return stand_in;
    }
    return UserStatus != nullptr ? UserStatus->cur_chara : 0;
}

int EntranceWalkChara() {
    const ArrivalWalk &w = g_arrival_walk;

    if (w.player != coop::kHost) {
        return g_bodies[w.player.get().slot()].loaded_chara; // (players 2-6: BodySlotOf's slot)

    }
    if (EntranceWalkByPartner()) {
        return g_scene_handover.member;
    }
    return UserStatus != nullptr ? UserStatus->cur_chara : -1;
}

// Rule 1's twin: a separate arrival's entrance delayed by its character too.
// With rule 3's shift: + held at the record's first tick, - begun that far into it.
int EntranceWalkDelay() {
    return g_arrival_walk.shift + 0;
}

// The Moon Sea clock as a walker's entrance stands in it (the lead's, as the record has it at the walk's tick), its delay taken.
int MoonWalkClock() {
    const ArrivalTrail &t = g_arrival_trail;
    const ArrivalWalk  &w = g_arrival_walk;

    if (!EntranceWalkOn() || t.count <= 0) {
        return -1;
    }
    const int at = w.tick - EntranceWalkDelay();

    return at < 0 ? -1 : t.samples[std::min(at, t.count - 1)].moon;
}

// Once a tick, every copy (ArrivalTrailTick): the clock, the script's reveal, the lead at its own spot round the pad (game state:
// both copies alike, from the beam actor's state), and the retail beam at the centre not drawn (each character has its own).
void MoonEntranceTick() {
    if (!MoonEntrance() || UserStatus == nullptr) {
        return;
    }
    const int  key = FloorKey();
    const bool script = BtEventMode != 0 && BtEventInfo.running_script_no == 100;

    if (script && g_moon.key != key) {
        g_moon = MoonClock{};
        g_moon.key = key;
    }
    if (g_moon.key != key) {
        return;
    }
    int             index = -1;
    tagMOTION_TYPE *motion = script ? BeamMotion(&NPCUnit[0], &index) : nullptr;

    if (motion != nullptr) {
        const MOTION_INFO &info = motion->motion_info[index];
        const float        speed = info.speed > 0.0f ? info.speed : 1.0f;
        const int          length = static_cast<int>((info.end - info.start) / speed);
        const int          at = static_cast<int>((motion->state.time - info.start) / speed + 0.5f);

        g_moon.length = length;
        // (on its last frame the motion holds: the clock counts on)
        g_moon.clock = g_moon.clock >= 0 && at <= g_moon.clock ? g_moon.clock + 1 : std::max(at, 0);
        EdEventInfo.npc_draw[0] = 0; // (its beam is drawn per character, EntranceBeamsDraw)
    } else if (g_moon.clock >= 0 && g_moon.clock < g_moon.length + kMoonAfter) {
        g_moon.clock++;
    }
    if (script && g_moon.clock >= 0 && g_moon.reveal < 0 && EdEventInfo.player_draw != 0) {
        g_moon.reveal = g_moon.clock;
        std::fprintf(stderr, "coop: moon entrance: the script shows the player at beam tick %d (beam %d ticks); %s\n", g_moon.reveal, g_moon.length,
                     EntranceTogether() ? "together: each at its character's delay" : "no delays");
    }
    // The lead at its character's spot from the beam's start (the script stood it at the centre just before) to the script's end.
    sceVu0FVECTOR place;
    float         yaw = 0.0f;

    if (script && g_moon.clock >= 0 && !(EntranceWalkOn() && g_arrival_walk.player == coop::kHost && !EntranceWalkByPartner()) && CharaFrame != nullptr &&
        MoonSpot(EntranceLeadChara(), place, &yaw)) {
        CharaFrame->SetPosition(place);
        CharaFrame->SetRotation(0.0f, yaw, 0.0f);
        CharaMain.SetPosition(place);
        if (g_moon.clock == 0) {
            std::fprintf(stderr, "coop: moon entrance: lead %s at its spot (%.1f %.1f %.1f)\n", EntranceCharaName(EntranceLeadChara()), place[0], place[1], place[2]);
        }
    }
}

namespace {

// The moment a character's beam stands at (ticks into the beam, -1 not begun) and whether it is drawn yet.
int LeadBeamTick() {
    const int clock = MoonEntranceClock();

    if (clock < 0) {
        return -1;
    }
    // (R3 S11, Jep 11-28: the lead's place in the order beside the other's member, as its step reads it; it read the body of no scope, slot
    // 1, from the player's draw. coop-onepath S5: StepBesideSlot, was the pair partner's)
    BodyScope pair(StepBesideSlot());

    return clock - (EntranceTogether() ? EntranceTogetherOffset(EntranceLeadChara()) : 0);
}

int PartnerBeamTick() {
    if (EntranceWalkOn() && WalkerIsBodyInScope()) {
        return MoonWalkClock();
    }
    const int clock = MoonEntranceClock();

    return clock < 0 || !EntranceTogether() ? -1 : clock - EntranceTogetherOffset(CurBody().loaded_chara);
}

bool MoonOpening() {
    return MoonEntrance() && (FloorIntro() || EntranceWalkOn() || (MoonEntranceClock() >= 0 && MoonEntranceClock() < g_moon.length + kMoonAfter));
}

bool BeamHides(int beam_tick) {
    return beam_tick < 0 || g_moon.reveal < 0 || beam_tick < g_moon.reveal;
}

} // namespace

// coop-entrance2 (the forest's step, kForestOrderStep): one waiting for its own start is not drawn: together, the lead or the partner
// held before its stairs motion (StandBesideArrival's g_wait_hidden); a walker in the entrance window held at its start (rule 3's
// shift).(R3 S11, Jep 11-28: the lead's and the body in scope's
// as two: the lead's is asked from the player's draw, in no scope, and reads no body.)
static bool EntranceWalkHeld() {
    return EntranceWalkOn() && (g_arrival_walk.tick <= EntranceWalkDelay() || !g_arrival_walk.stepped); // (round 6: and held at its start)
}

static bool EntranceLeadWaitHidden() {
    if (EntranceWalkHeld()) {
        return g_arrival_walk.player == coop::kHost && !EntranceWalkByPartner(); // (the lead held is player 1's walk alone: a seat's hides that seat)
    }
    return FloorIntro() && g_wait_hidden[0];
}

static bool EntranceBodyWaitHidden() {
    if (EntranceWalkHeld()) {
        return WalkerIsBodyInScope(); // (R3 S11: his walker of her walk-in in his own scope)
    }
    return FloorIntro() && g_wait_hidden[1];
}

bool EntranceLeadHidden() {
    if (EntranceLeadWaitHidden()) {
        return true;
    }
    if (!MoonOpening()) {
        return false;
    }
    if (EntranceWalkOn() && g_arrival_walk.player == coop::kHost && !EntranceWalkByPartner()) {
        return BeamHides(MoonWalkClock()); // (he walks in as a walker of hers on his own: the game's player)
    }
    return BtEventMode != 0 || MoonEntranceClock() >= 0 ? BeamHides(LeadBeamTick()) && MoonEntranceClock() >= 0 : false;
}

bool EntrancePartnerHidden() {
    if (EntranceBodyWaitHidden()) {
        return true;
    }
    if (!MoonOpening()) {
        return false;
    }
    if (EntranceWalkOn() && WalkerIsBodyInScope()) {
        return BeamHides(MoonWalkClock());
    }
    return EntranceTogether() && BeamHides(PartnerBeamTick());
}

// coop-six6 (C3, N walkers; Jep's load rule, 11-23: the whole entrance with N walkers never takes longer than two players' does, so
// walkers enter together or overlapped, never one after another): a player 3-6's body in this floor's opening together, as walker
// `walker` (3 up). It walks the partner's way in on its own lane of the lead's frame: walker 3 on the partner's other side (its lateral
// mirrored), walkers 4-6 a row behind those two (kSeatRowBack a row), with the partner's own timing, so it ends as the partner's does.
// Wave 6 (Jep, 11-23: the forest opening for players 3-6 too complicated): on a map with its own opening rules (the cave's stairs, the
// forest's niche, the temple's door, Moon Sea's pad: SpecialOpening) players 3-6 take no part in the walk-in: each waits hidden where it
// is and appears at its spot of one formation behind the lead as the opening ends (SeatFormationSpot), no delay added. end: its spot
// where the lead stands now. *stays: hidden where it is (no place given). False: no opening here. DC_COOP_MUTATE=seat_opening_off
// (twin): the seat stands where it loaded everywhere, as before.
constexpr float kSeatRowBack = 14.0f;

// The maps whose opening has its own rules for the walkers (above).
bool SpecialOpening() {
    return selectMapNo == 0 || selectMapNo == 1 || selectMapNo == 3 || selectMapNo == kMoonMap;
}

namespace {

// The floor under (x, z) within 12 of y, as the dungeon walk finds it (coop_duntest's GroundAt, a stair's step more).
bool FormationGround(float x, float y, float z, float *ground) {
    constexpr float kReach = 12.0f;
    float           at[4] = {x, y + kReach, z, 1.0f};
    CCPoly         *polys;
    const int       count = GatherPolys(at, &polys);
    CCPoly          poly;
    sceVu0FVECTOR   hit;

    if (count <= 0 || !GetFootPoly(at, 2.0f * kReach, &poly, hit, polys, count, 0)) {
        return false;
    }
    *ground = hit[1];
    return true;
}

} // namespace

// Wave 6 (Jep's simple formation, 11-23): walker `walker`'s (3-6) spot in one formation behind a lead at `lead` facing `yaw`: a row
// kSeatFormationBack behind him, walkers 3 and 4 either side of his line (3 on his left: the partner's spots are on his right), 5 and 6
// further out. A spot must stand on ground, be reached from the lead without a wall (PathClear: the walk's own check), and be
// kSeatFormationApart from the lead, the partner and every lower walker's spot; one that is not is nudged: turned round the lead 30
// degrees a step (either way, out to his front), then nearer, then further. The same on every copy (the lead's place and the bodies
// are the lockstep's). *nudges: the try that fit (0: the formation's own spot; -1: none fit, the formation's own spot all the same).
// DC_COOP_MUTATE=seat_formation_raw (twin): the formation's own spot, never nudged.
constexpr float kSeatFormationBack = 20.0f;
constexpr float kSeatFormationApart = 10.0f;
constexpr int   kFirstSeatRank = 3; // (an opening line's rank, not a player: 1 the lead, 2 the one beside him, 3 up the walkers behind: OpeningRank)
