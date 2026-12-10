// coop_party.cpp's part: the bodies' blocks and motions through a snapshot. Included by coop_party.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// The run's jump motions (its _LOAD_CHARA(-1) cfg of its pack) put on the stand-in, as LoadGapMotions puts them on Xiao's own body.
bool GapStandInJump(const SpotStandIn &pose) {
    GapStandIn &g = g_gap_stand_in;
    char        want[96];

    if (pose.scene_file[0] == '\0' || pose.body_cfg[0] == '\0') {
        return false;
    }
    std::snprintf(want, sizeof want, "%s|%s", pose.scene_file, pose.body_cfg);
    if (std::strcmp(want, g.jump) == 0) {
        return true;
    }

    int size = 0;

    if (LoadFile(const_cast<char *>(pose.scene_file), reinterpret_cast<u_int *>(g.jump_pack), &size) == 0 || size <= 0 || size > (int) kGapJumpBytes) {
        std::fprintf(stderr, "coop-gapstandin: cannot load %s\n", pose.scene_file);
        return false;
    }
    g.jump_arena.base = g.jump_model;
    g.jump_arena.buffer = g.jump_model;
    g.jump_arena.used = 0;
    g.jump_arena.limit = kGapJumpQuads;
    g.body->LoadPackData(reinterpret_cast<u_int *>(g.jump_pack), const_cast<char *>(pose.body_cfg), &g.jump_arena, &g.jump_arena);
    for (tagMOTION_TYPE *set : g.body->motion) { // (a body's motion never moves a camera)
        if (set != nullptr && set != &g.body->motion_type) {
            set->state.camera = nullptr;
        }
    }
    std::snprintf(g.jump, sizeof g.jump, "%s", want);
    std::fprintf(stderr, "coop-gapstandin: the stand-in takes %s of %s (%d quadwords)\n", pose.body_cfg, pose.scene_file, g.jump_arena.used);
    return true;
}

void GapStandInPutAway() {
    GapStandIn &g = g_gap_stand_in;

    if (!g.loaded) {
        return;
    }
    std::fprintf(stderr, "coop-gapstandin: Xiao's stand-in put away (drawn %d times)\n", g.drawn);
    g.loaded = false;
    g.jump[0] = '\0';
    g.drawn = 0;
    TexManager.DeleteTextureBlock(kGapStandInBlock);
    TexManager.CleanUpTextureList();
}

// The stand-in posed for one jumper (before its draw): place, turn, the run's motion at its tick (as SpotJumpPose poses Xiao's own body).
bool GapStandInPose(int player, const SpotStandIn &pose) {
    GapStandIn &g = g_gap_stand_in;
    CCharacter *body = g.body;

    if (pose.moving && !GapStandInJump(pose)) {
        return false;
    }
    body->frame->SetPosition(const_cast<float *>(pose.pos));
    body->frame->SetRotation(0.0f, pose.yaw, 0.0f);
    body->SetPosition(const_cast<float *>(pose.pos));
    body->SetRotation(0.0f, pose.yaw, 0.0f);

    int             index = -1;
    tagMOTION_TYPE *set = body->GetMotionParam(pose.motion, &index, nullptr, nullptr, nullptr);

    if (set == nullptr || set->motion_info == nullptr || index < 0) {
        return false;
    }
    const MOTION_INFO &info = set->motion_info[index];
    const float        time = pose.moving ? std::min((float) info.start + info.speed * (float) pose.tick, (float) info.end - 0.01f) : (float) info.start;

    body->motion_no = pose.motion;
    body->motion_flags = 2;
    body->motion_speed = -1.0f;
    set->state.motion_no = index;
    set->state.playing_no = index;
    set->state.blending = 0;
    set->state.blend = 0.0f;
    set->state.time = time;
    body->Step();
    for (int i = 0; body->cloth != nullptr && i < 8 && body->cloth[i] != nullptr; i++) {
        body->cloth[i]->Clear(); // (one model for every jumper: its cloth put on at rest for each)
    }
    body->ClothStep(0);
    body->ShadowStep();
    if (g.weapon_loaded) {
        g.weapon->Step();
    }

    // Test line (DC_COOP_TEST_GAP_TRACE): once a tick a jumper, the stand-in's pose: its frame, place, turn and the centre of its bones.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_GAP_TRACE"); trace && pose.moving && g.said_tick[player] != pose.tick + 1) {
        g.said_tick[player] = pose.tick + 1;

        sceVu0FVECTOR at = {0.0f, 0.0f, 0.0f, 1.0f};
        sceVu0FVECTOR zero = {0.0f, 0.0f, 0.0f, 1.0f};
        CFrame       *stack[256];
        int           n = 0;
        int           bones = 0;

        stack[n++] = body->frame->child;
        while (n > 0) {
            CFrame *f = stack[--n];

            if (f == nullptr) {
                continue;
            }
            sceVu0FVECTOR w;

            f->GetWorldPosition(w, zero);
            for (int k = 0; k < 3; k++) {
                at[k] += w[k];
            }
            bones++;
            if (n < 254) {
                stack[n++] = f->brother;
                stack[n++] = f->child;
            }
        }
        for (int k = 0; k < 3 && bones > 0; k++) {
            at[k] /= (float) bones;
        }
        std::fprintf(stderr, "coop-gapstandin: player %d tick %d motion %d time %.2f at (%.1f %.1f %.1f) turn %.3f bone (%.1f %.1f %.1f)\n", player, pose.tick,
                     pose.motion, time, pose.pos[0], pose.pos[1], pose.pos[2], pose.yaw, at[0], at[1], at[2]);
    }
    return true;
}

} // namespace

void GapStandInTick() {
    bool        any = false;
    SpotStandIn pose{};

    for (const coop::PlayerNum player : coop::Players()) {
        if (any) {
            break;
        }
        any = SpotStandInPose(coop::PlayerToWire(player), &pose); // (interact's int entry)
    }
    if (!any || UserStatus == nullptr || CoopWorldsHereFloor() == -1000) {
        GapStandInPutAway();
        return;
    }
    const int floor = selectMapNo * 256 + UserStatus->cur_floor;
    bool      block_there = false;

    for (const CTexture &texture : TexManager.textures) {
        block_there = block_there || (texture.name[0] != 0 && texture.block == kGapStandInBlock);
    }
    if (!g_gap_stand_in.loaded || !block_there || g_gap_stand_in.floor != floor) {
        g_gap_stand_in.floor = floor;
        GapStandInLoad();
    }
}

// A state set's apply: its texture table is the sender's, so the stand-in's block goes and is loaded again on the next tick.
void GapStandInSnapshotOut() {
    if (g_gap_stand_in.loaded) {
        g_gap_stand_in.loaded = false;
        g_gap_stand_in.jump[0] = '\0';
        TexManager.DeleteTextureBlock(kGapStandInBlock);
        TexManager.CleanUpTextureList();
    }
}

// Each copy's draw (CoopDrawShadow): the stand-in in every stand-in jumper's place, shadow and body (and her weapon).
void GapStandInDraw() {
    GapStandIn &g = g_gap_stand_in;

    if (!g.loaded || g.body == nullptr || g.body->frame == nullptr) {
        return;
    }
    for (const coop::PlayerNum who : coop::Players()) {
        const int   player = coop::PlayerToWire(who); // (the stand-ins' int entries, by number)
        SpotStandIn pose{};

        if (!SpotStandInPose(player, &pose) || !GapStandInPose(player, pose)) {
            continue;
        }
        CCharacter *body = g.body;

        if (BtActStatus.shadow_visible != 0) {
            float light[4][4];
            float colour[4][4];
            float saved[4][4];

            MGGetPLight(light, colour);
            sceVu0CopyMatrix(saved, light);
            light[0][0] *= 0.2f;
            light[2][0] *= 0.2f;
            MGSetPLight(light, colour);
            TexManager.ReloadTexture(Vif1Packet, 15);
            MGBeginDrawShadow(*(sceGsTex0 *) &TexManager.GetTexture((char *) "shadow_buf", -1)->tex0);
            body->DrawShadow();
            MGEndDrawShadow(0x40);
            sceVu0CopyMatrix(light, saved);
            MGSetPLight(light, colour);
        }
        TexManager.ReloadTexture(Vif1Packet, kGapStandInBlock);
        body->TextureAnime(kGapStandInBlock);
        coop::FacesDraw(body, kGapStandInBlock, -1, "the gap stand-in"); // coop-faces
        body->Draw();
        if (g.weapon_loaded) {
            g.weapon->Draw();
        }
        g.drawn++;
        DrawnMembersGapStandIn(player); // (DC_COOP_TEST_DRAWN_MEMBERS)
    }
}

} // namespace coop

using namespace coop;

// coop-nopush: the partner's body as a wall in the player's walk (port/src/dun/movechara.cpp's DunMoveChara, before each MoveCheck), as
// EdMoveChara walls a villager's: he stops at her. Only while he moves: standing still, the wall's MoveCheck would step
// him off her as she walks up (she stops at him in Walk). Her place is simulation state, the same on linked copies.
// DC_COOP_MUTATE=push_through (twin): no wall, and she steps aside as he walks into her.
// coop-six6 (wave 6 #6): every body on the floor, players 3-6's too (he walked through them). DC_COOP_MUTATE=wall_partner_only (twin):
// player 2's alone, as before.
int CoopBodyWalls(float *pos, const float *velocity, CCPoly *out) {
    if (!Enabled() || Mutated("push_through") || (velocity[0] == 0.0f && velocity[2] == 0.0f)) {
        return 0;
    }
    int count = 0;

    for (const coop::PlayerNum joiner : coop::Joiners()) {
        const int slot = PlayerSlot(joiner);

        if (!BodySlotPlays(slot) || (NetplaySeatPlays(joiner) && Mutated("wall_partner_only"))) {
            continue;
        }
        const Partner &body = g_bodies[slot];

        if (BodyStands(slot)) {
            count += body.chara->PickUpPoly(pos, out + count);
        }
    }
    return count;
}

// coop-nopush test hook (DC_COOP_P1_WALK_INTO=K): from the Kth walk of the player's with the partner on the floor, for 360
// walks, his stick (as his walk reads it, on both copies alike) points him at her, as a walk into her by hand (after a second's walk away from her). Every 30
// steps (stderr): his place and hers, the flat distance, the nearest he has come, and her body's width.
// (coop-six6: DC_COOP_P1_WALK_INTO=K:P walks him into player P's body, 2-6; its lines then say "player P" for "her")
void CoopP1WalkIntoForTest(const float *pos, float angle, float *lx, float *ly) {
    coop::ActorSwapCostMark(0); // root1 step 0: DunMoveChara's start (DC_COOP_TEST_SWAP_COST)
    static const int at = TestEnvInt("DC_COOP_P1_WALK_INTO", -1);
    static const char *spec = TestEnv("DC_COOP_P1_WALK_INTO");
    static const int   target = spec != nullptr && std::strchr(spec, ':') != nullptr ? std::atoi(std::strchr(spec, ':') + 1) : 2;
    COOP_LOCAL_FN(test) static int       walks = 0;
    COOP_LOCAL_FN(test) static float     nearest = 0.0f;
    // (the line's names by number: "her" is player 2's, the tests' word)
    static const char *const kWalkIntoNames[] = {"", "", "her", "player 3", "player 4", "player 5", "player 6"};

    // (coop-scopefix: the one walked into is the game's player itself on its own copy once player 1's game closed: no body to walk into)
    if (at < 0 || target < 2 || target > kMaxPlayers || target == ResidentPlayer()) {
        return;
    }
    BodyScope body(BodySlotOf(target));

    if (!CurBody().visible || CurBody().chara == nullptr) {
        return;
    }

    const int steps = walks++ - at;

    if (steps < 0 || steps >= 360) {
        return;
    }

    const float dx = CurBody().pos[0] - pos[0];
    const float dz = CurBody().pos[2] - pos[2];
    const float flat = std::hypot(dx, dz);

    nearest = steps <= 60 ? flat : std::min(nearest, flat);
    if (steps % 30 == 0) {
        std::fprintf(stderr, "coop: test: P1 walks into %s at step %d: he at (%.1f %.1f %.1f), she at (%.1f %.1f %.1f), %.1f flat, nearest %.1f, her width %.1f\n",
                     kWalkIntoNames[std::clamp(target, 2, 6)], steps,
                     pos[0], pos[1], pos[2], CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], flat, nearest, CurBody().chara->body_width);
    }

    if (flat < 0.5f) {
        *lx = *ly = 0.0f;
        return;
    }

    const float away = steps < 60 ? -1.0f : 1.0f; // first a second's walk away from her, for a run-up
    const float mx = away * dx / flat;
    const float mz = away * dz / flat;

    *lx = mx * cosf(angle) - mz * sinf(angle);
    *ly = mx * sinf(angle) + mz * cosf(angle);
}

void coop::PlayerDrawnAt(float *out) {
    float axis_x[2];
    float axis_z[2];

    PlayerDrawnPlace(out, axis_x, axis_z);
}

namespace {

bool OtherBeyondClipDecide();

// coop-entrancereds (x-entrance-cave-p1/moon-p1 red since farcull's floor gate, rc2): "the other player drawn throughout the
// walk-in" read every hidden decision from the opening's first tick, where the cave's in01 holds both at (0 0 0) with the camera
// still at the last floor's place (cell 0, no part: hidden for that one tick, as the floor round them), and Moon Sea's lead stands
// off the pad till his beam (hidden by the beam then too). Both before the walk-in draws them. Now said once an opening: the ticks
// the walk-in drew both (EntranceWalkInShowsBoth, the bodies' span) and those of them the gate hid the other on (stderr: x-entrance).
void WalkInFarTrack(bool far) {
    COOP_LOCAL_FN(log) static bool      on = false;
    COOP_LOCAL_FN(log) static int       seen = 0;
    COOP_LOCAL_FN(log) static int       hidden = 0;
    COOP_LOCAL_FN(log) static long long first = -1;
    COOP_LOCAL_FN(log) static long long last_tick = -1;
    COOP_LOCAL_FN(log) static int       map = -1;
    const bool       intro = FloorIntro();
    const long long  tick = NetplayLinkTick();

    if (intro && !on) {
        seen = hidden = 0;
        first = last_tick = -1;
        map = selectMapNo;
    }
    if (intro && tick != last_tick && EntranceWalkInShowsBoth()) { // (once a tick: his copy asks twice a draw)
        last_tick = tick;
        seen++;
        if (far) {
            hidden++;
            first = first < 0 ? tick : first;
        }
    }
    if (!intro && on && seen > 0) {
        std::fprintf(stderr, "coop-farplayer: the walk-in on map %d: the other player hidden as far away on %d of the %d ticks it drew both (first at link tick %lld)\n",
                     map, hidden, seen, first);
        std::fflush(stderr);
    }
    on = intro;
}

} // namespace

// B seat runs, G7 (Jep 12-01): this copy is the pair partner's, whatever its number (2-6): the copy whose own body is the pair's and which
// draws player 1 only within the floor's draw distance. It was player 2's copy by number (ActorLocalIndex() == 1), so the pair partner seated
// at 3 drew him at any distance, his draw's frame matrices made there alone (test_combat's far Xiao row at seat 3). The seats' copies (a
// third player's) are neither, as before. DC_COOP_MUTATE=farclip_two_only (twin): player 2's copy by number, as before.
// coop-onepath S2: every joiner's copy (its own body measured, OtherBeyondClip): it was the pair partner's alone, a seat's copy drawing
// player 1 at any distance.
bool coop::JoinerCopy() {
    if (Mutated("farclip_two_only")) {
        return ActorLocalIndex() == 1; // pair: the twin's old copy
    }
    return coop::LinkPlayer().joiner();
}

bool coop::OtherBeyondClip() {
    // (R3 lane D, Jep 11-28: the pair's body, the one DrawEachBody draws first. R3 S11, Jep 11-29: PairStepPlayer's, not player 2's by
    // number: his walker of her walk-in is his own body, and her slot, the game's player's, read 1800 away hid him all down the cave stairs)
    // (coop-onepath S2: this copy's own body, a joiner's, else the one beside him: it was the pair's on every copy)
    BodyScope  own(coop::OwnOrBesideSlot());
    const bool far = OtherBeyondClipDecide();

    WalkInFarTrack(far);
    return far;
}

namespace {

bool OtherBeyondClipDecide() {
    COOP_LOCAL_FN(own) static bool far_now = false;
    COOP_LOCAL_FN(log) static bool said = false; // (the first decision on a floor is said too, drawn or hidden)

    // (R3 S11, lane D, Jep 11-29: the game's player's own slot is no body to measure: CoopStep hides it each tick, by number; not read)
    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer() || coop::ScopeIsResident() || !CurBody().visible) {
        far_now = false;
        said = false;
        return false;
    }

    // coop-entrance2 round 7 (Jep 11-12, cave clip: "each player can't see the other until the END of the walk-in"; fine on
    // lan-pack-coop7 11-02, broken since this gate, v0.1.1 too): the game's player is measured where it is drawn (PlayerDrawnPlace):
    // while a scene's node carries him (the cave's stairs) CharaMain.pos is (0 0 0), so the other read 1269 away and was hidden
    // on both screens from link tick 100 to 285.
    sceVu0FVECTOR drawn;

    PlayerDrawnAt(drawn);
    const bool   mine_is_partner = coop::JoinerCopy();
    {
        // coop-entrancereds: option C (EntranceSwapStandIn): the game's player plays her walk-in and his stand-in walks his lagged
        // way: on her copy he is where the stand-in is drawn (CoopDrawShadow asks this gate for it).
        int   swap_chara = -1;
        float swap_yaw = 0.0f;
        int   swap_motion = 0;
        int   swap_flags = 0;
        float swap_place[4];

        if (mine_is_partner && EntranceSwapStandIn(&swap_chara, swap_place, &swap_yaw, &swap_motion, &swap_flags)) {
            sceVu0CopyVector(drawn, swap_place);
        }
    }
    const float *mine = mine_is_partner ? CurBody().pos : drawn;
    const float *other = mine_is_partner ? drawn : CurBody().pos;
    const bool   was = far_now;

    if (Mutated("farplayer_clip300")) { // (twin: the pt1109b rule, a monster's 300 between the players)
        const float away = DistVector(const_cast<float *>(mine), const_cast<float *>(other));

        far_now = far_now ? away >= 300.0f : away > 310.0f;
        if (far_now != was) {
            std::fprintf(stderr, "coop-farplayer: the other player is %s at %.0f from this copy's own, link tick %lld\n", far_now ? "hidden" : "drawn", away, (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
        return far_now;
    }

    FloorCull cull;

    // (the twin, farplayer_drawn: drawn at any distance, and said, so its row ends on the line and fails on its own check)
    far_now = BeyondFloorDraw(other, &cull);
    COOP_LOCAL_FN(log) static int  calls = 0;
    const bool  each_second = CoopDebug() && ++calls % 60 == 0; // (a test reads the drawn decision as it stands, not only on a change)

    if (far_now != was || !said || each_second) {
        said = true;
        std::fprintf(stderr, "coop-farplayer: the other player is %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws its cells within %.0f), %.0f from this copy's own, link tick %lld\n",
                     far_now ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist, cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach,
                     DistVector(const_cast<float *>(mine), const_cast<float *>(other)), (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    return far_now;
}

} // namespace

// coop-farcull: CDungeonMap::DrawMap's own rule, read where it already ran on this copy's screen (the cell's visible flag).
bool coop::BeyondFloorDraw(const float *at, FloorCull *out) {
    FloorCull cull;
    float     cam[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    if (NowCamera__3 != nullptr) {
        ((CCamera *) NowCamera__3)->GetPos(cam);
    }
    float flat[4] = {at[0] - cam[0], 0.0f, at[2] - cam[2], 0.0f};

    cull.from_camera = DistVector(flat);
    cull.cell_dist = cull.from_camera; // (off the grid: the place itself)

    if (NowDngMap == nullptr || NowDngMap->map_type != 1) { // a floor of freely placed parts draws every part (DrawMapFreeStyle)
        if (out != nullptr) {
            *out = cull;
        }
        return false;
    }

    cull.reach = 160.0f * NowDngMap->draw_dist_scale;
    const int col = (int) ((80.0f + at[0]) / 160.0f); // (the cell a place is in: retail's own, CDungeonMap's boxes and circles)
    const int row = (int) ((80.0f + at[2]) / 160.0f);
    bool      hidden = !(cull.from_camera < cull.reach); // (off the floor's 20 by 20 cells: no cell drawn there; by the distance)

    if (col >= 0 && col < 20 && row >= 0 && row < 20) {
        const MAPPARTS &cell = NowDngMap->cells[col + row * 20];
        float           centre[4] = {160.0f * col - cam[0], 0.0f, 160.0f * row - cam[2], 0.0f};

        cull.cell = col + row * 20;
        cull.cell_dist = DistVector(centre);
        cull.cell_drawn = cell.visible != 0;
        cull.has_part = cell.parts_no != MAP_PARTS_NONE;
        // A cell with a part: hidden exactly when the floor did not draw it. One with none (never drawn) by the distance alone.
        hidden = cell.parts_no != MAP_PARTS_NONE ? !cull.cell_drawn : !(cull.cell_dist < cull.reach);
    }
    if (out != nullptr) {
        *out = cull;
    }
    return hidden;
}

void CoopDrawShadow() {
    coop::GapStandInDraw(); // coop-v03pt2-g16: a stand-in jump's Xiao in its jumper's place
    // coop-joinvisuals: her member in the hidden player's place, its shadow and body (the partner's draw is off apart).
    CCharacter *body = StandInPosed();
    // coop-b2catblock: in the game's player's place under the scene's word, as the game draws its player (coop::StandInScene)
    const bool  shown = body != nullptr && coop::StandInScene(false);

    if (body != nullptr) {
        float place[4], axis_x[2], axis_z[2];

        PlayerDrawnPlace(place, axis_x, axis_z);
        coop::SceneCoverTrace("standin", place, shown); // (test hook)
    }
    if (!shown) {
        body = nullptr;
    }

    // coop-entrancereds (x-entrance-temple-p1, copy B "no walk-in line"): option C's stand-in (EntranceSwapStandIn, no joinvisuals
    // member) is him drawn in his place on her copy, which CoopDrawPlayer leaves out through the opening (CoopPlayerShown): so it
    // takes his draw gate too, as he would (her copy draws him only inside the distance the floor draws at, OtherBeyondClip).
    if (body != nullptr && CoopWorldsEntryStandIn() < 0 && coop::JoinerCopy() && coop::OtherBeyondClip()) {
        body = nullptr;
    }
    if (body != nullptr) {
        if (BtActStatus.shadow_visible != 0 && coop::StandInScene(true)) {
            float light[4][4];
            float colour[4][4];
            float saved[4][4];

            MGGetPLight(light, colour);
            sceVu0CopyMatrix(saved, light);
            light[0][0] *= 0.2f;
            light[2][0] *= 0.2f;
            MGSetPLight(light, colour);
            TexManager.ReloadTexture(Vif1Packet, 15);
            MGBeginDrawShadow(*(sceGsTex0 *) &TexManager.GetTexture((char *) "shadow_buf", -1)->tex0);
            body->DrawShadow();
            MGEndDrawShadow(0x40);
            sceVu0CopyMatrix(light, saved);
            MGSetPLight(light, colour);
        }
        TexManager.ReloadTexture(Vif1Packet, kStandInBlock);
        body->TextureAnime(kStandInBlock);
        coop::FacesDraw(body, kStandInBlock, -1, "the stand-in"); // coop-faces
        body->Draw();
        coop::DrawnMembersStandIn(g_stand_in.chara); // (DC_COOP_TEST_DRAWN_MEMBERS)
        if (CCharacter *weapon = StandInWeapon(); weapon != nullptr) {
            weapon->Draw(); // coop-standinweapon (its textures are the stand-in's block's, reloaded above)
            StandInDrawCount(true);
            StandInGripMeasure(); // coop-standingrip
        } else {
            StandInDrawCount(false);
        }
    }

    CoopPerfScope   perf(kCoopPerfDraw); // coop: perf
    coop::BodyScope two(coop::StepBesideSlot()); // (R3 lane D, Jep 11-28: the pair body's shadow, as DrawEachBody draws it first; R3 S11: its step's)
    // (R3 S11: the game's player: the game draws its shadow, its slot not read)
    if (coop::ScopeIsResident() || !CurBody().visible || BtActStatus.shadow_visible == 0 || coop::SceneHidesBodies() || (coop::ActorLocalIndex() == 0 && coop::OtherBeyondClip()) ||
        coop::EntrancePartnerHidden() || coop::SpotBodyHidden(coop::BodyPlayerNo())) { // coop-pt1109b: past the draw distance; coop-entrance2: before her beam; coop-v03pt2-g16: her Xiao stand-in in her place
        return;
    }

    float light[4][4];
    float colour[4][4];
    float saved[4][4];

    MGGetPLight(light, colour);
    sceVu0CopyMatrix(saved, light);
    light[0][0] *= 0.2f;
    light[2][0] *= 0.2f;
    MGSetPLight(light, colour);
    TexManager.ReloadTexture(Vif1Packet, 15);
    MGBeginDrawShadow(*(sceGsTex0 *) &TexManager.GetTexture((char *) "shadow_buf", -1)->tex0);
    CurBody().chara->DrawShadow();
    MGEndDrawShadow(0x40);
    sceVu0CopyMatrix(light, saved);
    MGSetPLight(light, colour);
}

// coop-p2eyehand: her own copy's draw from her first-person view draws her view's hand and the slingshot it holds, as the game
// draws the player's after the monsters while CharaMainHandViewFlag (Xiao's alone: Ruby's hand is posed for her shot, never drawn),
// the hand with her body's textures, the weapon with its own. Draw only: the simulation posed both (PartnerHandStep).
// x-p2-eye (DC_COOP_TEST_P2_EYE): once every 10 draws, how many drew the hand and the weapon.
static void DrawPartnerEyeHand() {
    COOP_LOCAL_FN(log) static int hands = 0;
    COOP_LOCAL_FN(log) static int weapons = 0;
    COOP_LOCAL_FN(log) static int traced = 0;

    if (CurBody().loaded_chara == CHARA_XIAO && CurBody().hand_loaded && CurBody().hand_motion >= 0) {
        TexManager.ReloadTexture(Vif1Packet, PartnerTextureBlock());
        CurBody().hand->Draw();
        hands++;

        if (CurBody().held_out) {
            TexManager.ReloadTexture(Vif1Packet, PartnerWeaponBlock());
            CurBody().weapon->Draw();
            weapons++;
        }
    }

    if (static const bool on = TestEnvOn("DC_COOP_TEST_P2_EYE"); on && traced++ % 10 == 0) {
        std::fprintf(stderr, "coop: test: p%d eye hand: drawn %d, weapon in it %d of %d eye draws\n", TestJoinerPlayer(), hands, weapons, traced); // (coop-seat3r2: the joiner by number)
    }
}

// coop-six wave 2c: one body's draw (CurBody); shared: the once-a-frame parts too (the beams, the other's scene actors).
static void DrawOneBody(bool shared, int *drawn);

void CoopDraw() {
    CoopPerfScope perf(kCoopPerfDraw); // coop: perf
    coop::ResidentHintTick();          // (R3 S11: the lint's hint, the roles as they are now: coop_player.cpp)

    // (R3 S11: every body in its own scope, the pair partner's with the shared parts: coop_core.cpp DrawEachBody)
    int drawn = 0;

    coop::DrawEachBody([](bool pair, void *with) { DrawOneBody(pair, static_cast<int *>(with)); }, &drawn);
    if (mode == GAME_MODE_DUNGEON) {
        coop::DrawOthersResidentChest(); // coop-v03pt2-chests: the game's player's chest on the others' copies (his body is the game's)
        coop::DrawBodyHandModels();      // root1 step 9: each body's drink or throw in its own hand
    }
    // (R3 S11 test hook DC_COOP_TEST_BODIES_DRAWN=1: the players whose bodies the floor's draw drew, every 60 draws: test_pairstep)
    if (static const bool said = TestEnvOn("DC_COOP_TEST_BODIES_DRAWN"); said) {
        COOP_LOCAL_FN(log) static int draws = 0;
        COOP_LOCAL_FN(log) static int seen = 0;
        char       players[16] = "";

        seen |= drawn;
        if (++draws % 60 == 0) {
            for (const coop::PlayerNum player : coop::Joiners()) {
                if ((seen & (1 << coop::PlayerToWire(player))) != 0) { // (seen: a bit by number)
                    std::snprintf(players + std::strlen(players), sizeof players - std::strlen(players), " %d", player.n());
                }
            }
            std::fprintf(stderr, "coop-draw: test: bodies drawn in 60 draws: players%s, copy of p%d\n", players[0] != 0 ? players : " none", coop::LinkPlayer().n());
            seen = 0;
        }
    }
    coop::DrawnMembersReport(); // (DC_COOP_TEST_DRAWN_MEMBERS)
    coop::PauseMonsterTintDraw(); // coop-pausedraw: a paused monster keeps its tint (DrawMonstorDetail is next)
}

namespace coop {
namespace {
// (test hook DC_COOP_TEST_DRAWN_MEMBERS=1, Jep 11-30 "if P2 is playing Xiao and walks down the stairs, will P2 see Toan?": on this copy's
// screen, the member each body is drawn as this frame: the game's player (its model, cur_chara), the stand-in in its place, each other
// player's body; said when it changes, with the frame's phase: the opening's scene or play)
struct DrawnMembers {
    bool player = false;
    int  stand_in = -1;
    int  body[kMaxPlayers + 1] = {-1, -1, -1, -1, -1, -1, -1};
    bool gap[kMaxPlayers + 1] = {}; // coop-v03pt2-g16: Xiao's gap stand-in drawn in that player's place
};
DrawnMembers g_drawn_now;
COOP_LOCAL(g_drawn_now, "a test's line: this frame's drawn members (presentation)");
} // namespace

void DrawnMembersPlayer(bool drawn) {
    g_drawn_now.player = drawn;
}

void DrawnMembersBody(coop::PlayerNum player, int member) {
    g_drawn_now.body[coop::PlayerToWire(player)] = member; // (1 up, by number)
}

void DrawnMembersStandIn(int member) {
    g_drawn_now.stand_in = member;
}

void DrawnMembersGapStandIn(int player) {
    if (player >= 1 && player <= kMaxPlayers) {
        g_drawn_now.gap[player] = true;
    }
}

void DrawnMembersReport() {
    static const bool on = TestEnvOn("DC_COOP_TEST_DRAWN_MEMBERS");
    COOP_LOCAL_FN(log) static char       said[384] = "";
    COOP_LOCAL_FN(log) static long long  frames = 0;

    if (!on || UserStatus == nullptr) {
        g_drawn_now = DrawnMembers{};
        return;
    }
    char line[256];
    int  n = std::snprintf(line, sizeof line, "game's player (player %d's) %d, stand-in %d,", GamePlayer() + 1,
                           g_drawn_now.player ? (int) UserStatus->cur_chara : -1, g_drawn_now.stand_in);

    for (const coop::PlayerNum player : coop::Players()) {
        const int p = coop::PlayerToWire(player); // (the drawn tables are 1 up, by number)

        if (n <= 0 || n >= (int) sizeof line) {
            break;
        }
        if (g_drawn_now.body[p] >= 0) {
            n += std::snprintf(line + n, sizeof line - n, " player %d's body %d,", p, g_drawn_now.body[p]);
        }
        if (g_drawn_now.gap[p] && n > 0 && n < (int) sizeof line) {
            n += std::snprintf(line + n, sizeof line - n, " player %d's gap stand-in 1,", p);
        }
    }
    const char *phase = BtEventMode != 0 ? (BtEventInfo.running_script_no == 100 ? "opening" : "scene") : CoopPlainPlay() ? "play" : "other";
    char        with[384];

    std::snprintf(with, sizeof with, "%s %s why: %s", phase, line, CoopWorldsHideWhy());
    ++frames;
    if (std::strcmp(with, said) != 0) {
        std::fprintf(stderr, "drawn-members: p%d screen from link tick %lld (floor %d, apart %d, %lld frames before): %s\n", coop::OwnPlayer().n(),
                     (long long) NetplayLinkTick(), (int) UserStatus->cur_floor, CoopWorldsPairApart() ? 1 : 0, frames, with);
        std::snprintf(said, sizeof said, "%s", with);
        frames = 0;
    }
    g_drawn_now = DrawnMembers{};
}
} // namespace coop

static void DrawOneBody(bool shared, int *drawn) {
    // coop-entrance2: Moon Sea's pad, each character's own beam, drawn last (whatever this returns by): over the partner, as the
    // retail beam (an event actor, drawn after the player) is over the lead, so she shows inside her beam as he does in his
    // (drawn first, the beams under her, she popped in crisp while he came up through his glow: spots2 11-12).
    // DC_COOP_MUTATE=moon_beam_under (twin, frames only): the beams first, as before.
    struct BeamsLast {
        bool on;
        ~BeamsLast() {
            if (on) {
                coop::EntranceBeamsDraw(); // (cand1112c: its switch removed, no row turned it on)
            }
        }
    } beams_last{shared};

    if (shared) {
        CoopWorldsSceneActorsDraw(); // coop-sceneactors: the other's scene's actors in its view (its partner is not drawn then)
    }
    if (coop::ScopeIsResident()) { // (R3 S11: the pair partner the game's player: no body here, the game draws it)
        return;
    }

    // coop-menutpose: her stay waiting under her menu draws her body where she stood (apart it is otherwise neither stepped nor drawn)
    if ((!CurBody().visible && !CoopWorldsStayKeepsBody()) || coop::EntrancePartnerHidden()) { // coop-entrance2: not drawn before her beam
        return;
    }
    const bool scene_hides = coop::SceneHidesBodies();

    coop::SceneCoverTrace("body", CurBody().pos, !scene_hides); // coop-b2catblock: test hook
    if (scene_hides) {
        return;
    }
    if (coop::SpotBodyHidden(coop::BodyPlayerNo())) { // coop-v03pt2-g16: her Xiao stand-in jumps Xiao's gap in her place (body, weapon, shadow hidden)
        return;
    }

    // coop-pt1109b: his copy draws her only inside the distance retail draws a monster at (OtherBeyondClip)
    // coop-cand56 (the merge's x-chest-seen/x-atla-open reds; Jep 11-09: the other sees the world half of an opening): only her body
    // goes; her chest's or Atla's box, glow and item are the world's and still draw.
    if (coop::ActorLocalIndex() == 0 && coop::OtherBeyondClip()) {
        DrawPartnerPresentation(); // coop-openercam
        return;
    }

    // coop-p2hurt2 (p2-like-p1): no blink. Retail's player never blinks while it cannot be hit; a hit or a revive lights its model
    // red and back (its pulse, PulseStep below). DC_COOP_MUTATE=p2blink (twin): the partner blinks while it cannot be hit, as before.
    const bool blinked = Mutated("p2blink") && CurBody().down == 0 && BodyUnhittable() && ((BodyAct().recoil_frames | BodyAct().invincible_frames) & 4) != 0;

    // (Test hook DC_COOP_TEST_PULSE=1: each draw while she cannot be hit, whether her body was drawn.)
    if (static const bool safe_draws = TestEnvOn("DC_COOP_TEST_PULSE"); safe_draws && CurBody().down == 0 && BodyUnhittable()) {
        std::fprintf(stderr, "coop-p2hurt2: safe draw: drawn %d\n", blinked ? 0 : 1);
    }
    if (blinked) {
        return;
    }

    // coop-p2actions: her own copy in her first-person view draws from her eye: her body is left out, as retail leaves the
    // player's (BtActStatus.player_visible 0); what she opens or holds is the world's and still draws. Draw only.
    if (CoopPartnerEyeDrawn()) {
        DrawPartnerEyeHand(); // coop-p2eyehand
        DrawPartnerPresentation();
        return;
    }

    // coop-hudicon (Jep's 2026-10-27 playtest: Xiao gets no stamina glow, Toan does): her member's ailment tint, as
    // Draw_MainUnit gives the player's (BtStatusErrColorSet, its stamina orange among them), from her own ailments.
    // Draw only: the save's cur_chara is hers for the one call. DC_COOP_MUTATE=partnerglow: no tint, as before.
    float saved_ambient[4];
    float ambient[4];
    bool  tinted = false;

    MGGetAmbient(saved_ambient);
    MGGetAmbient(ambient);

    // coop-pt1109b (Jep's 2026-11-09 playtest: no glow on her with Dran's Feather): Draw_MainUnit's speed boost, the model pulsing blue
    // while her Square runs the feather (SpeedBoosted); her ailment tint below overrides it, as retail's status colour does.
    bool boosted = false;
    // coop-featherpres (Jep's rc1 playtest: "P2 does NOT GLOW while using Dran's Feather when P1 is opening a chest"): retail's
    // Draw_MainUnit holds the glow and the status tint off through the player's own presentation (BtActStatus.in_presentation);
    // hers read that same flag, which is the game's player's (player 1's, set on every copy by his chest or Atla's world half),
    // so his chest put out her glow on every screen. Hers now read her own (PartnerPresenting: her presentation, the world's).
    const bool presenting = PartnerPresenting();

    if (BtEventMode == 0 && !presenting && SpeedBoosted()) {
        COOP_LOCAL_FN(own) static float rate = 0.0f;

        if (rate >= 3.14159274f) {
            rate -= 3.14159274f;
        } else {
            rate += 0.09817477f;
        }

        ambient[0] = 96.0f;
        ambient[1] = 96.0f;
        ambient[2] = 96.0f + 96.0f * sinf(rate);
        MGSetAmbient(ambient);
        boosted = true;
    }

    if (BtEventMode == 0 && !presenting && CurBody().loaded_chara >= 0 && !Mutated("partnerglow")) {
        s8 cur_chara = UserStatus->cur_chara;

        UserStatus->cur_chara = (s8) CurBody().loaded_chara;
        tinted = BtStatusErrColorSet() != 0;
        UserStatus->cur_chara = cur_chara;

        if (tinted) {
            ambient[0] = StatusColor[0];
            ambient[1] = StatusColor[1];
            ambient[2] = StatusColor[2];
            MGSetAmbient(ambient);
        }
    }

    // coop-p2hurt2: her pulse after a hit or a revive, last over the boost and tint as Draw_MainUnit's unitAmbientAnime is, and
    // stepped once a draw of her as his is once a draw of him. (Test hook DC_COOP_TEST_PULSE=1: each draw, both players' pulses.)
    // (v03pt-b: each body its own player's pulse, PulseOwner: player 2's stepped for every body drawn before)
    if (BtEventMode == 0 && !presenting && PulseStep(PulseOwner(), ambient)) {
        MGSetAmbient(ambient);
    }
    if (static const bool pulses = TestEnvOn("DC_COOP_TEST_PULSE"); pulses) {
        int   flag[3];
        int   timer[3];
        float count[3];

        PulseRead(coop::kHost, &flag[0], &timer[0], &count[0]);
        // (the test hook DC_COOP_TEST_PULSE logs the pulse of the joiner beside the game's player beside the drawn body's, its rows' "p2";
        // coop-onepath S2: it was player 2's by number)
        PulseRead(coop::BesidePlayer(), &flag[1], &timer[1], &count[1]);
        PulseRead(coop::BodyPlayerNo(), &flag[2], &timer[2], &count[2]);
        if (flag[0] != 0 || flag[1] != 0) {
            std::fprintf(stderr, "coop-p2hurt2: pulse draw: p1 %d %.3f, p2 %d %.3f\n", flag[0], count[0], flag[1], count[1]);
        }
        // (v03pt-b: the drawn body's own player's pulse beside player 2's, players 3-6's bodies too)
        if (flag[1] != 0 || flag[2] != 0) {
            std::fprintf(stderr, "coop-p2hurt2: body pulse draw: player %d's body, its pulse %d, player 2's %d\n", coop::BodyPlayerNo().n(), flag[2], flag[1]);
        }
    }

    // coop-atlaopen: her Atla's light on her body, as retail's lights the opener (its "light01" point light).
    float pres_light[4][4];
    float pres_colour[4][4];
    float saved_light[4][4];
    float saved_colour[4][4];

    MGGetPLight(pres_light, pres_colour);
    sceVu0CopyMatrix(saved_light, pres_light);
    sceVu0CopyMatrix(saved_colour, pres_colour);

    const bool lit = PartnerPresentationLight(CurBody().chara->frame->position, pres_light, pres_colour);

    if (lit) {
        MGSetPLight(pres_light, pres_colour);
    }

    // candfix2 (x-p2-lockpress / -lock-cam / -circle-cam OUT OF SYNC at tick 120 after the dun1-f1 load): CCharacter::Draw puts
    // the character's own place and turn onto its frame, and the frame is what the simulation reads (CoopStep takes her turn from
    // it, autoCamTrial her facing). A turn or place written to the frame alone after CoopStep's step (camtest's "facing it") was
    // undone on a copy that draws her and kept on one that does not (his copy past the draw distance, OtherBeyondClip): her yaw
    // parted the copies, then her camera's lock swing. The draw now draws the frame as the tick left it, so drawing her changes
    // nothing.
    if (CFrame *frame = CurBody().chara->frame; frame != nullptr) {
        float turn[4];

        frame->GetRotation(turn);
        CurBody().chara->pos[0] = frame->position[0];
        CurBody().chara->pos[1] = frame->position[1];
        CurBody().chara->pos[2] = frame->position[2];
        CurBody().chara->rotation.x = turn[0];
        CurBody().chara->rotation.y = turn[1];
        CurBody().chara->rotation.z = turn[2];
    }

    TexManager.ReloadTexture(Vif1Packet, PartnerTextureBlock());
    CurBody().chara->TextureAnime(PartnerTextureBlock());
    coop::FacesDraw(CurBody().chara, PartnerTextureBlock(), -1, "the dungeon partner"); // coop-faces
    CurBody().chara->Draw();
    *drawn |= 1 << coop::PlayerToWire(coop::BodyPlayerNo()); // (a bit by number)
    coop::DrawnMembersBody(coop::BodyPlayerNo(), CurBody().loaded_chara); // (DC_COOP_TEST_DRAWN_MEMBERS)

    if (lit) {
        MGSetPLight(saved_light, saved_colour);
    }

    // The weapon follows the hand the body's Step just posed.
    // coop-p2eyehand: while her view's hand holds it (another copy's draw of her in her first-person view), it is drawn in her body's
    // hand all the same: the view's hand is her own screen's alone; the simulation steps it then (PartnerHandStep), the draw does not.
    if (CurBody().weapon_loaded && CurBody().held_out) {
        CFrame *held = CurBody().weapon->frame->parent; // (the view's hand: SetReference keeps it as the parent)
        CFrame *body_hand = CurBody().chara->frame->SearchFrame((char *) "weapon");

        if (body_hand != nullptr) {
            CurBody().weapon->frame->SetReference(body_hand);
        }
        TexManager.ReloadTexture(Vif1Packet, PartnerWeaponBlock());
        CurBody().weapon->Draw();
        CurBody().weapon->frame->SetReference(held);

        sceVu0FMATRIX fresh; // (its frames' world matrices made again from the view's hand, not left from this draw's)

        CurBody().weapon->frame->GetLWMatrix(fresh);
    } else if (CurBody().weapon_loaded) {
        PauseStepBodyModel(CurBody().weapon); // coop-pausedraw: as player 1's weapon stands with the world's hold
        TexManager.ReloadTexture(Vif1Packet, PartnerWeaponBlock());
        CurBody().weapon->Draw();
    }

    coop::DrawSwapSparkle(); // v03pt-fx2
    MGSetAmbient(saved_ambient);
    DrawPartnerPresentation(); // coop-openercam
}
