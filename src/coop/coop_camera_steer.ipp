// coop_camera.cpp's part: the camera object, steering and turning. Included by coop_camera.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-p12sweep (the class coop-menuresident listed: "the other player is player 2's slot"): a session reset (a resync, a state taken) reset
// player 2's body camera alone: a player 3-6's camera on its own copy went on from where it was before the state (ready, its last place), no
// fresh start behind its body as player 2's had. Now every body camera but the game's player's (its camera is the game's own). (Its twin,
// camera_reset_slot_two, player 2's alone, went with coop-onepath S5: no player-2 path left to put back.)
// coop-rejoin (12-04: player 2 came in as player 1 walked into floor 2 of Wise Owl Forest: OUT OF SYNC at the first compare): a floor's opening
// loads its walkers' stairs motion on its first tick (StandBesideArrival). A joiner's body, loaded for a state set taken later in it, had none:
// it walked the cave's way there, 7 to the side, on its own copy alone. DC_COOP_MUTATE=join_opening_no_stairs (twin): none, as before.
void ArrivalSnapshotApplied() {
    if (g_opening && CurBodyObject() != nullptr && !CoopMutate("join_opening_no_stairs")) {
        LoadArrival();
    }
}

void CameraResetForSession() {
    const coop::MaybePlayer resident = coop::PlayerFromWire(ResidentPlayer());

    // coop-wr-steer (week review 12-02, DCO-634: Jep's playtest 4 #12): every player's camera, the game's player's too. It skipped the
    // copy's resident (a player 2-6 apart, or a group's leader: a read of its record in its own scope is the scope lint's), so that player's
    // body camera stayed "ready" at the yaw its last floor left, and a stick read by it walked the player off the way the screen showed.
    // Now its record is reset by number, read in no scope. DC_COOP_MUTATE=steer_two_rules (twin, with SteerOwnAngle): skipped, as before.
    for (coop::PlayerNum player : coop::Players()) {
        if (resident == player && Mutated("steer_two_rules")) {
            continue;
        }
        PartnerCamera &camera = g_cameras[player.slot()];

        camera.ready = false;
        camera.intro = false;
        camera.idle = 0;

        for (float &axis : camera.last) {
            axis = 0.0f;
        }

        camera.last[3] = 1.0f;
    }
    g_view_active = false;
    g_view_swapped = false;
    g_view_shown = nullptr;
    g_opening = false;
    ResidentOwn().camera_widened = false;
    ResidentOwn().camera_distance = 0.0f;
    ResidentOwn().camera_shift = 0.0f;
    ResidentOwn().midpoint_clear = false;
    ResidentOwn().midpoint_wait = 0;
}

CCameraFollow *CoopCameraObject() {
    if (CurCamera().camera == nullptr) {
        CurCamera().camera = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
    }
    return CurCamera().camera;
}

std::int32_t SteerQuantize(float yaw) {
    return (std::int32_t) std::lround(std::remainder(yaw, 2.0f * PI) * (65536.0f / (2.0f * PI)));
}

// coop-p2rot90: the yaw this copy's own player's stick goes out read by (its steer row) beside the yaw its screen was last drawn at. A stick
// turned by any other yaw walks the player off the way the screen shows (Jep's playtest 4 #12). On a floor in plain play, from a play view
// (no scene's, jump's or presentation's camera), a gap of over 10 degrees is logged, at most once in 10 s, whatever the switches; with
// DC_COOP_TEST_STEER_VIEW=1 every second (the rows' trace).
float g_view_drawn_yaw = 0.0f;
bool  g_view_drawn_any = false;
bool  g_view_drawn_play = false;
COOP_LOCAL(g_view_drawn_yaw, "this copy's last floor draw's yaw (the steer check's), never the step's");
COOP_LOCAL(g_view_drawn_any, "this copy's last floor draw's yaw (the steer check's), never the step's");
COOP_LOCAL(g_view_drawn_play, "this copy's last floor draw's yaw (the steer check's), never the step's");

void SteerViewDrawn(float look_x, float look_z, bool play) {
    g_view_drawn_any = look_x != 0.0f || look_z != 0.0f;
    g_view_drawn_play = play && mode == GAME_MODE_DUNGEON;
    g_view_drawn_yaw = std::atan2(-look_x, -look_z); // (retail's yaw of a look: CCamera's angle_h)
}

void SteerViewTrace(std::int32_t steer) {
    static const bool on = TestEnvOn("DC_COOP_TEST_STEER_VIEW");
    COOP_LOCAL_FN(log) static long long  said = -1000;
    COOP_LOCAL_FN(log) static long long  warned = -1000000;
    const long long   tick = NetplayLinkTick();

    if (mode != GAME_MODE_DUNGEON || !g_view_drawn_any || steer == kInputNoSteer) {
        return;
    }
    const float read = (float) steer * (2.0f * PI / 65536.0f);
    const float off = std::fabs(std::remainder(read - g_view_drawn_yaw, 2.0f * PI)) * 180.0f / PI;
    const char *where = "floor";
    const char *how = coop::LinkPlayer().has() ? "linked or recording" : "alone";

    if (on && (tick < said || tick - said >= 60)) {
        said = tick;
        std::fprintf(stderr, "coop-steerview: %s: this copy's player's stick read by yaw %.3f, its screen drawn at yaw %.3f (%.0f degrees off), %s, link tick %lld\n",
                     where, read, g_view_drawn_yaw, off, how, tick);
    }
    if (off > 10.0f && g_view_drawn_play && CoopPlainPlay() && (tick < warned || tick - warned >= 600)) {
        warned = tick;
        std::fprintf(stderr, "coop-steerview: WARNING: this copy's player's stick is read by yaw %.3f, its screen drawn at yaw %.3f (%.0f degrees off) on a %s, %s, link tick %lld\n",
                     read, g_view_drawn_yaw, off, where, how, tick);
    }
}

float SteerOwnAngle(int port) {
    // coop-six5 F0b: the partner port's camera is this copy's own presented body's (player 2's copy: slot 1, as before; players 3-6's:
    // their own slot's). DC_COOP_MUTATE=steer_partner_slot (twin): slot 1's whatever the copy, as before.
    // (R3 S11, Jep 11-28: otherwise player 2's slot by number, the one it read outside any scope: port 0 reads no body, player 1's copy's
    // port 1 is player 2's camera)
    BodyScope own(port != 0 && OwnSlot() > 0 && !CoopMutate("steer_partner_slot") ? OwnSlot() : PlayerSlot(2));
    if (mode == GAME_MODE_DUNGEON && NowCamera__3 != nullptr) {
        // coop-p2rot90 (Jep's playtest 4 #12: "P2's camera is moving around visually, but that doesn't change P2's control orientation"):
        // the yaw of the camera this copy's screen shows its player, by the draw's own rule (OwnBodyCameraShown, in the view's slot), never
        // by the lane the pad goes in. A copy of players 2-6 recording apart (its pad in its own lane, its body the game's player there,
        // drawn by the game's camera its right stick turns) read its body camera as the link left it: the stick turned by a frozen yaw.
        // (coop-wr-steer: landed with the week review 12-02, the root of DCO-634, closed then as not reachable.)
        // DC_COOP_MUTATE=steer_two_rules (twin, with the session reset above): by the lane, as before.
        if (!CoopMutate("steer_two_rules")) {
            if (port == 0 && (OwnSlot() == 0 || CoopMutate("steer_partner_slot"))) {
                return NowCamera__3->GetAngleH();
            }
            BodyScope view(CameraViewSlot());
            return OwnBodyCameraShown() ? CurCamera().camera->GetAngleH() : NowCamera__3->GetAngleH();
        }
        return port == 0 ? NowCamera__3->GetAngleH() : PartnerCameraAngleH();
    }
    if (port != 0) {
        // coop-integrate1118: in her own Georama the view she sees is her editor's (its cursor reads her row: MoveEditCursor)
        if (float georama = 0.0f; CoopP2GeoramaCameraAngle(&georama)) {
            return georama;
        }
        return CoopTownPartnerCameraAngle();
    }
    if (GameMode == ED_MODE_GEORAMA) { // his Georama: the cursor moves by the Georama view's angle (MoveEditCursor), retail's GetAngle
        return EditCamera.GetAngle();
    }
    return EdMoveCharaInfo.camera != nullptr ? EdMoveCharaInfo.camera->GetAngleH() : MainCamera.GetAngleH();
}

bool CollisionCellNear(int x, int z, const float *pos, float camera_dist, bool wide) {
    if (CoopMutate("collision_cells_camera")) {
        return camera_dist <= 240.0f;
    }
    const float reach = wide ? 400.0f : 240.0f;

    return std::fabs(160.0f * (float) x - pos[0]) <= reach && std::fabs(160.0f * (float) z - pos[2]) <= reach;
}

// coop-wave3 test hook (DC_COOP_TEST_CAMERA_TURN=1): the tick a camera of this copy's own player first turns by the right stick.
void CameraTurnTrace(int port, float rx) {
    static const bool on = TestEnv("DC_COOP_TEST_CAMERA_TURN") != nullptr;
    COOP_LOCAL_FN(log) static bool       said = false;
    const int         player = NetplayCameraPortPlayer(port); // (coop-foldlink: the one map)

    if (on && !said && rx != 0.0f && coop::PlayerFromWire(player) == coop::LinkPlayer()) {
        said = true;
        std::fprintf(stderr, "coop-wave3: test: player %d's camera turns by the right stick at link tick %lld\n", player, (long long) NetplayLinkTick());
    }
}

// coop-mousecam: an own camera's stick reading plus the mouse's share this tick (NetplayCameraMouse), at most a full stick.
float CameraMouseAdd(float stick, float mouse) {
    return mouse == 0.0f ? stick : std::clamp(stick + mouse, -1.0f, 1.0f);
}

float CameraRX(int port, float game) {
    InputPadState pad;
    float         mx = 0.0f, my = 0.0f;
    const float   rx = NetplayCameraPad(port, pad) ? (NetplayCameraMouse(port, 0.04f, mx, my, true, false), CameraMouseAdd(Stick(pad.right_x), mx)) : game;

    CameraTurnTrace(port, rx);
    return rx;
}

float CameraRY(int port, float game) {
    InputPadState pad;

    float mx = 0.0f, my = 0.0f;

    return NetplayCameraPad(port, pad) ? (NetplayCameraMouse(port, 0.04f, mx, my, false, true), CameraMouseAdd(Stick(pad.right_y), my)) : game; // (coop-mousecam)
}

int CameraOn(int port, int game, CameraButton button) {
    InputPadState pad;

    if (!NetplayCameraPad(port, pad)) {
        return game;
    }
    const std::uint16_t bit = button == kCameraR1 ? kInputR1 : button == kCameraL1 ? kInputL1 : kInputL2;

    return (pad.buttons & bit) != 0 ? 1 : 0;
}

float BodySteerAngle(float camera) {
    // coop-onepath S3 (one path for every joiner 2-6): the body's player's own lane's steer row (NetplaySteer's index k > 0: player k + 1's
    // lane). With none: linked, the floor's axes (a camera read there is each copy's own: the neutral_unsteered class); with no link (one copy,
    // the couch) the body's camera. Player 2's body read port 1's row (SteerAngle: a Georama builder's on that port, its camera with none),
    // players 3-6 their agreed rows.
    const std::int32_t steer = NetplaySteer(coop::BodyPlayerNo().slot());
    if (steer == kInputNoSteer) {
        return NetplayLinkUp() ? 0.0f : camera;
    }
    return (float) steer * (2.0f * PI / 65536.0f);
}

float SteerAngle(int port, float camera) {
    // root1 step 9: inside a body's step (retail's routines under its swap: the throw's aim, BattleActionThlow) port 0's row is that body's
    // player's own, as the game's player's is his: its stick turned by player 1's camera aimed it into her and the aim never moved.
    // DC_COOP_MUTATE=body_steer_p1 (twin): player 1's row, as before.
    if (port == 0 && dc::game::DunStepBody != 0 && !CoopMutate("body_steer_p1")) {
        BodyScope stepping(dc::game::DunStepBody - 1); // (the body whose step runs: ActorNumber's player, its slot)
        return BodySteerAngle(camera);
    }
    // coop-six5 (N5): a Georama editor of players 3-6 steps on the partner's port; its row is that player's own.
    // DC_COOP_MUTATE=georama_steer_partner (twin): the partner's row for every editor on that port, player 2's camera, as before N5.
    const int          builder = port == 1 && !CoopMutate("georama_steer_partner") ? CoopGeoramaStepPlayer() : 0;
    // (coop-onepath S3: the builder's own lane's row, any player 2-6: NetplaySteer's index k > 0 is player k + 1's lane)
    const std::int32_t steer = NetplaySteer(builder > 0 ? builder - 1 : port);

    return steer == kInputNoSteer ? camera : (float) steer * (2.0f * PI / 65536.0f);
}

// coop-wave3 test hook (DC_COOP_TEST_CAMERA_SCRAMBLE=1, on player 2's copy alone): every 90 ticks every camera of this copy (his
// dungeon and script cameras, her own, the town's and hers there) turns by half a radian on this copy alone, as a local camera may.
// The cameras are each player's own (out of the checksum), so a step that still reads one parts the copies' world: the tripwire for
// a step read of a camera (the test's red, DC_NETPLAY_MUTATE=steer_off: the stick read against the copy's own camera).
void CameraScrambleTick(long long tick) {
    BodyScope          two(coop::BesidePlayer().slot()); // (a test's: copy B's own camera; coop-onepath S5: BesidePlayer's copy, was player 2's by number)
    static const char *value = TestEnv("DC_COOP_TEST_CAMERA_SCRAMBLE");
    static const bool  on = value != nullptr;
    static const bool  far = on && std::strcmp(value, "far") == 0;
    COOP_LOCAL_FN(test) static int         turned = 0;

    // DC_COOP_TEST_CAMERA_SCRAMBLE=far: instead, every tick his camera on her copy stands 500 back from him (the cells' distances
    // her copy puts back after its draw are from it): a step that picks his collision's cells near the camera loses his own cell
    // there (the test's red: DC_COOP_MUTATE=collision_cells_camera).
    // (a test hook's copy B: BesidePlayer's copy, coop-onepath S5)
    if (far && coop::LinkPlayer() == coop::BesidePlayer() && mode == GAME_MODE_DUNGEON) {
        MainCamera__4.distance = 500.0f;
        if (turned++ == 0) {
            std::fprintf(stderr, "coop-wave3: test: his camera stands 500 back on this copy alone from link tick %lld\n", tick);
        }
        return;
    }
    if (!on || far || coop::LinkPlayer() != coop::BesidePlayer() || tick % 90 != 45) {
        return;
    }
    // coop-localrest: and the Georama view (EditCamera: his editor's, or hers while it is swapped in), each copy's own too
    // (seat3r3: the town camera of copy B's own player, by its slot; it was slot 1's, player 2's by number: seated at 3 hers never turned)
    CCameraFollow *cameras[] = {&MainCamera__4, &SubCamera, CurCamera().camera, &MainCamera, CoopTownPlayerFollowCamera(coop::BesidePlayer().slot()), CoopRoomCamera(), &EditCamera};

    for (CCameraFollow *camera : cameras) {
        if (camera != nullptr) {
            camera->angle += 0.5f;
            camera->next_angle += 0.5f;
        }
    }
    turned++;
    std::fprintf(stderr, "coop-wave3: test: this copy's cameras turned alone at link tick %lld (%d times)\n", tick, turned);
}

float PartnerCameraAngleH() {
    if (!IndependentCameras() || !CurCamera().ready || CoopMutate("shared_cameras")) {
        return NowCamera__3->GetAngleH();
    }

    return CurCamera().camera->GetAngleH();
}

void PartnerCameraTick() {
    CurCamera().idle++;
}

// coop-entrance10b (the candidate's landing set, 11-13: v-hud-face "copy B: her body turns orange on screen", x-p2-circle-cam
// 0.55 rad): her camera starts from the player's (CopyCamera) as an opening ends or a load puts her beside him, and keeps his
// angle; since entrance10 his is set behind his walk-on, toward the niche's boulders, at the length clear from HIM (46): from
// her, 14 to 30 aside, the same line runs into the boulders (fixture dun1-f1: angle 2.62, 49 back, her body hidden). Now her
// camera keeps his angle only when its line from her own follow point is clear; else it goes behind her, then round from
// there by 45 degrees each side, to the first angle whose line is clear 30 or more (the longest if none), at that clear
// length up to the game's own 60 (MainCamera__4's at the floor's load), his height kept. Both copies alike (game state).
// coop-knownissues (issue 270): behind its own body first, as retail's opening leaves its player's (BtSystemScriptAfter); the angle
// copied from player 1's is the second try. DC_COOP_MUTATE=last_left_in_niche (twin): the copied angle first, as before.
void PartnerCameraClearStart(CCameraFollow *camera) {
    if (CurBodyObject() == nullptr || CurBody().chara->frame == nullptr || NowDngMap == nullptr) {
        return;
    }
    sceVu0FVECTOR rotation;

    CurBody().chara->frame->GetRotation(rotation);
    const float follow[4] = {CurBody().pos[0], CurBody().pos[1] + 13.5f, CurBody().pos[2], 1.0f};
    const float copied = camera->angle;
    const float behind = rotation[1] + PI;
    const bool  copied_first = CoopMutate("last_left_in_niche");
    const float tries[] = {copied_first ? copied : behind, copied_first ? behind : copied, behind + PI / 4.0f, behind - PI / 4.0f, behind + PI / 2.0f, behind - PI / 2.0f,
                           behind + 3.0f * PI / 4.0f, behind - 3.0f * PI / 4.0f, behind + PI};
    float       best = copied;
    float       best_back = -1.0f;

    for (const float a : tries) {
        const float back = ForestCameraBack(follow, a, camera->height, 60.0f);

        if (back > best_back) {
            best = a;
            best_back = back;
        }
        if (back >= 30.0f) {
            break;
        }
    }
    best = std::remainder(best, 2.0f * PI);
    std::fprintf(stderr, "coop: a camera from the player's: his angle %.2f clear %.0f from her; set %.2f (%.0f from behind her), %.0f back, %.1f up\n",
                 copied, ForestCameraBack(follow, copied, camera->height, 60.0f), best,
                 std::fabs(std::remainder(best - behind, 2.0f * PI)) * 180.0f / PI, best_back, camera->height);
    camera->angle = best;
    camera->next_angle = best;
    camera->distance = best_back;
    camera->SetFollow(follow[0], follow[1], follow[2]);
}

void PartnerCameraClearAtCut() {
    CurCamera().clear_at_cut = true;
}

void PartnerCameraCutNext() {
    CurCamera().idle = std::max(CurCamera().idle, 2); // (StepPartnerCamera's "back from an event": idle over 1)
}

void PartnerCameraFromPlayer() {
    if (CurCamera().camera == nullptr) {
        CurCamera().camera = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
    }
    CopyCamera(CurCamera().camera, &MainCamera__4);
    PartnerCameraClearStart(CurCamera().camera);
    CurCamera().ready = true;
    CurCamera().intro = FloorIntro();
    CurCamera().idle = 0;
    sceVu0CopyVector(CurCamera().last, CurBody().pos);
}

// coop-floorexit: her member, the partner until now, becomes the game's player where she stands (she stays on a floor he left):
// the player's camera goes on from hers as it is (no cut on her screen), and the cells' distances from it, which the player's
// collision reads on a cell-built floor, are hers from this tick. Left at his gate, the camera was too far from her for her
// floor's cells: she fell through (Divine Beast Cave, its fall respawn over and over).
void PlayerCameraFromPartner() {
    // (Apart, the link is down and IndependentCameras off: her camera as the link left it.)
    if (CurCamera().ready && CurCamera().camera != nullptr) {
        CopyCamera(&MainCamera__4, CurCamera().camera);
    }

    if (NowDngMap != nullptr && NowDngMap->map_type == 1) {
        CellDistances(&MainCamera__4);
    }
}

void PartnerCameraBehind() {
    if (!IndependentCameras() || !CurCamera().ready) {
        return;
    }

    sceVu0FVECTOR rotation;

    CurBody().chara->frame->GetRotation(rotation);
    CurCamera().camera->SetAngle(rotation[1] - PI);
}

void StepPartnerCamera(bool playing) {
    if (!IndependentCameras()) {
        CurCamera().ready = false;
        return;
    }

    if (CurCamera().camera == nullptr) {
        CurCamera().camera = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
        std::printf("coop: independent cameras on (player %d)\n", coop::LinkPlayer().n());
    }

    CCameraFollow *camera = CurCamera().camera;
    bool           cut = false;

    // The opening leaves the player's camera behind the player (BtSystemScriptAfter); the partner's
    // starts again from it.
    if (CurCamera().intro && !FloorIntro()) {
        CurCamera().ready = false;
    }

    CurCamera().intro = FloorIntro();

    if (!CurCamera().ready) {
        CopyCamera(camera, &MainCamera__4);
        PartnerCameraClearStart(camera);
        CurCamera().ready = true;
        cut = true;
        // (coop-p12sweep: a row's word that a body camera started fresh, a session reset's included)
        std::fprintf(stderr, "camera: player %d's body camera starts fresh from the game's at link tick %lld\n", coop::BodyPlayerNo().n(), (long long) NetplayLinkTick());
    }

    // Back from an event or a floor change, or put back beside the player: the camera cuts to the
    // partner, keeping its angle and height.
    float away[4] = {CurBody().pos[0] - camera->follow[0], 0.0f, CurBody().pos[2] - camera->follow[2], 0.0f};

    if (CurCamera().idle > 1 || DistVector(away) > kCameraCut) {
        cut = true;
    }

    CurCamera().idle = 0;

    // DunMoveChara's ref_off: how far the partner moved this tick, which the camera looks ahead by.
    sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 0.0f};

    if (!cut) {
        sceVu0SubVector(moved, CurBody().pos, CurCamera().last);
    }

    sceVu0CopyVector(CurCamera().last, CurBody().pos);
    camera->SetSpeed(8.0f);

    float lx = 0.0f;

    // The partner's own lock-on (coop_combat), which her camera swings round to as the player's does
    // round his. The mutation twin keeps the camera as it was, as if she were not locked on.
    int lock = CurLock() >= 0 && NowMonstorUnit != nullptr ? CurLock() : -1;

    if (playing) {
        // coop-wave3 part 2: her own controller as read now on her copy (the right stick, R1, L1, L2), the agreed pad elsewhere
        InputPadState        linked;
        const bool           own = NetplayCameraPad(1, linked);
        const InputPadState &pad = own || NetplayJoinerPad(coop::BodyPlayerNo(), linked) ? linked : NetplayCouchPad(coop::BodyPlayerNo()); // (coop-onepath S3: the camera's body's lane)
        float                mx = 0.0f, my = 0.0f;

        if (own) {
            NetplayCameraMouse(1, 0.04f, mx, my); // coop-mousecam: her own camera, her copy's mouse
        }
        float                rx = CameraMouseAdd(Stick(pad.right_x), mx);

        CameraTurnTrace(1, rx); // coop-wave3 test hook
        float                ry = CameraMouseAdd(Stick(pad.right_y), my);

        // autoCamTrial turns the camera with a partner walking sideways.
        lx = Stick(pad.left_x);

        // The retail sums, without the mouse's share the port's AddHeight and AddAngle take for the
        // game's own cameras.
        camera->height -= ry;
        camera->next_angle += 0.04f * -rx;

        // R1 and L1 turn the camera only while not locked on, as DunMoveChara has them.
        if (lock < 0) {
            if ((pad.buttons & kInputR1) != 0) {
                camera->next_angle -= 0.034906585f;
            }

            if ((pad.buttons & kInputL1) != 0) {
                camera->next_angle += 0.034906585f;
            }
        }

        // L2 brings the camera round behind the partner.
        if ((pad.buttons & kInputL2) != 0) {
            sceVu0FVECTOR rotation;

            CurBody().chara->frame->GetRotation(rotation);
            camera->next_angle = rotation[1] - PI;
        }
    }

    // DunMoveChara's cap on the stick's height.
    camera->height = std::min(camera->height, kCameraHeightMax);

    // DunMoveChara's follow point: ahead of the partner by its step, at the player's look height.
    camera->SetFollow(CurBody().pos[0] + 7.0f * moved[0], CurBody().pos[1] + 6.0f + 2.0f * moved[1] + 7.5f,
                      CurBody().pos[2] + 7.0f * moved[2]);

    // Locked on, DunMoveChara's follow point leans toward the monster, by up to 20 units, level.
    if (lock >= 0) {
        sceVu0FVECTOR target;
        sceVu0FVECTOR to_target;

        NowMonstorUnit->chara[lock][0].GetPosition(target);

        float dist = std::min(DistVector(target, CurBody().pos), 20.0f);

        to_target[0] = target[0] - CurBody().pos[0];
        to_target[1] = target[1] - CurBody().pos[1];
        to_target[2] = target[2] - CurBody().pos[2];
        to_target[3] = 1.0f;
        sceVu0Normalize(to_target, to_target);
        sceVu0ScaleVectorXYZ(to_target, to_target, dist);
        camera->SetFollow(CurBody().pos[0] + to_target[0], CurBody().pos[1] + 6.0f + 7.5f, CurBody().pos[2] + to_target[2]);
    }

    if (cut && CurCamera().clear_at_cut) {
        CurCamera().clear_at_cut = false;
        // (the clear start's search, from the angle the cut keeps)
        const float follow[4] = {CurBody().pos[0], CurBody().pos[1] + 13.5f, CurBody().pos[2], 1.0f};
        std::fprintf(stderr, "coop: p%d camera at a test's put: angle %.2f clear %.0f from her%s\n", coop::CurSlot() + 1, camera->angle,
                     ForestCameraBack(follow, camera->angle, camera->height, 60.0f), "");
        PartnerCameraClearStart(camera);
    }
    if (cut) {
        camera->Step(-1);
    }

    AutoCamera(camera, lx, moved, lock);
    camera->Step(1);

    COOP_LOCAL_FN(log) static int report = 0;
    // (coop-warmreset, WS7: put back at each warm-pair job as a fresh copy has it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(report, 0);

    if (CoopDebug() && (cut || --report <= 0)) {
        std::printf("coop-debug: p%d camera%s angle %.2f distance %.1f height %.1f eye (%.0f %.0f %.0f) lock %d\n", coop::CurSlot() + 1, cut ? " cut" : "",
                    camera->angle, camera->distance, camera->height, camera->pos[0], camera->pos[1], camera->pos[2], lock);
        report = 60;
    }
}

} // namespace coop

// coop-arrivalfull (Jep, 2026-10-27: "let the catch up finish in the background and then just not skip the animation"): a
// floor join's catch-up ends by putting the other copy's state over the arriver's, which has no arrival running for him, so
// the arrival was cut (or its last frame stood still). Now each copy keeps the arrival it last played on a floor (the
// floor's system script 100: where its player was drawn and what it played, tick by tick, and where play started), in the
// state set (this file's globals are), so the arriver takes the record of that very floor from the one there first with
// the merge. Once both copies are in step (EnterLockstep), both play it for the arriver from its start: player 1 as the
// game's player, player 2 as the partner; the arriver's pad is neutral to its end, the other plays on (ArrivalWalkPlayer).
// The floor's own script is not run again (it loads the floor, and its event would hold both players).
// DC_NETPLAY_MUTATE=arrival_skipped (twin): no walk, as before.
// coop-arrivalcam (Jep's 2026-10-27 playtest: after B1's lesson Toan walked down the stairs "in the plain in-game walk, clipping
// through the dungeon wall, not the cinematic version"): the arrival is a scene of script 100 (B1: dun/d01/stair_mos/in01, the
// player on its node chara01a with the walk motion, a camera standing in the stairwell at (0 15 60) of the stairs' frame that
// keeps looking at him, then RESET_CAMERA_ANGLE puts the follow camera behind him as the script ends). The record now keeps
// that camera too (the event's NowCamera__3, SubCamera, each tick), and the arriver's copy draws its walk from it, not from
// its follow camera behind him in the stairwell's walls; at the walk's end the arriver's follow camera is reset as the script's
// end resets it (BtSystemScriptAfter). The other copy keeps its own camera.
namespace {

struct ArrivalSample {
    float place[3];
    float yaw;
    int   motion;
    float eye[3]; // coop-arrivalcam: the event's camera, where it stood and looked
    float ref[3];
    float door; // coop-joinatla: the stairwell door's height (in_door), as the script slides it open
    int   moon; // coop-entrance2: Moon Sea's beam clock at this tick (MoonEntranceClock), -1 none
    float halves; // cand1112c: the walk-in's door as its script has it (EntranceDoors: the temple's two halves), for a window walker's hold
};

constexpr int kArrivalSamples = 900; // the arrival is some 350 ticks (Divine Beast Cave B1); a longer one is cut here

struct ArrivalTrail {
    int           key = -1000;       // the floor (selectMapNo * 256 + floor) of the arrival recorded, -1000 none
    int           recording = -1000; // the floor of the arrival under way, -1000 none
    int           half = 0;          // coop-backmerge: the floor's half it was made in (BtUraDongeon)
    int           count = 0;
    bool          scene = false;     // coop-b2scene: it ended in a scene the arrival plays, which plays still
    float         end[3] = {};
    float         end_yaw = 0.0f;
    int           reset_angle = 0;  // coop-arrivalcam: the script's camera reset at its end (EdEventInfo.reset_camera_angle)
    float         reset_yaw = 0.0f; // and its yaw from the player's (reset_camera_yaw)
    ArrivalSample samples[kArrivalSamples];
};

ArrivalTrail g_arrival_trail;
COOP_SHARED(g_arrival_trail);

// coop-b2scene (Jep's 12-03 playtest: floor 2's cat scene "slightly different" on player 2's screen): an arrival's walk-in is over where
// the scene it plays begins. The record went on through the scene (900 ticks of it), so a walker in its window walked the scene's way as
// its walk-in, its screen drawing the scene's camera moved to its spot and late by its lag (7 aside, her own back over the cat), and a
// later arrival was played the scene's shots again. Every screen shows the scene from its own camera now; a walker still on the stairs
// walks on to its spot beside the lead. DC_COOP_MUTATE=walk_through_scene (twin): the record and the walk through it, as before.
bool ArrivalInScene() {
    return CoopWorldsArrivalPlaysScene() && !CoopMutate("walk_through_scene");
}

struct ArrivalWalk {
    coop::MaybePlayer player; // the arriver (any of 1-6) while its arrival plays, nobody none
    int   tick = 0;
    bool  entrance = false; // coop-entrwin: a walker's own entrance in a floor's entrance window (EntranceWalkStart)
    int   walker = 2;       // and its walker number (EntranceSpotFor)
    int   shift = 0;        // coop-entrance2 rule 3: its entrance's start after the walk's (+ held at its start, - begun that far in)
    int   first_at = -1;    // round 6: the record's tick it began at, and whether it has stepped on from there (not drawn till then)
    bool  stepped = false;
    bool  door = false; // coop-joinatla: the stairwell door replayed, and its height before the walk (put back at its end)
    float door_before = 0.0f;
    float start[3] = {0.0f, 0.0f, 0.0f}; // candfix2b: the walker's start (its spot at the record's first sample), and whether the
    bool  drawn_said = false;            // partner has been drawn there yet (EntranceWalkDrawnTrace)
    bool  cut = false;                   // coop-b4arrive: an arrival the merge cut on the arriver's copy (ArrivalWalkStart)
    int   stairs_want = 0;               // coop-joinentrance: her arrival walk's ticks on the record's stairs motion (100), and those
    int   stairs_played = 0;             // her body played it on (ArrivalWalkPartner), said at the walk's end
};

// coop-joinatla (Jep, 2026-10-28: P1 skipped B1's scene, P2 "joined late ... the door was closed during their animation ... so they
// walked through the wall"): an arrival's script stands the stairwell's door ('in_door') open (height 0) as the player comes down
// and slides it shut (-40) behind him; the replay moved the player alone, so the door stood shut in the way. The floor's door,
// nullptr if it has none.
CFrame *StairDoor() {
    static char name[] = "in_door";

    return mode == GAME_MODE_DUNGEON && NowDngMap != nullptr ? NowDngMap->GetFrameSearch(name) : nullptr;
}

ArrivalWalk g_arrival_walk;
COOP_SHARED(g_arrival_walk);

// coop-latefall: one bit for each of the event script's chr packs (_LOAD_CHR_FILE's 16) that is not the stairwell's (ArrivalChrFile).
unsigned g_scene_pack_bits = 0;
COOP_SHARED(g_scene_pack_bits);

int FloorKey() {
    return UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1000;
}

// The motion a sample played, where this character has it; else walking (1) while the way moves on, or standing (0).
int WalkMotion(CCharacter *chara, int motion, bool moving) {
    int index = -1;

    if (motion > 0 && chara != nullptr && chara->GetMotionParam(motion, &index, nullptr, nullptr, nullptr) != nullptr && index >= 0) {
        return motion;
    }
    return moving ? 1 : 0;
}

// coop-entrance2 round 6 (x-entrwin-near on the forest, 1.1 apart at walk tick 321): a walker held at its start (rule 3's shift, not
// drawn) had its stairs motion played on meanwhile, so it came out with its body already at the niche's one end, on the lead. Held,
// its motion stays on its first frame (as the together lead's hold).
int WalkAt(); // (below)

void WalkMotionHeld(CCharacter *chara, int motion) {
    int             index = -1;
    tagMOTION_TYPE *m = chara != nullptr ? chara->GetMotionParam(motion, &index, nullptr, nullptr, nullptr) : nullptr;

    // coop-joinentrance (Jep's v0.2.2 playtest, "xiao's level entrance animation didn't play"): a cut arrival goes on from the
    // record's tick its own screen had reached (coop-b4arrive), so its stairs motion goes on from there too: the motion's frame at
    // that record tick (the record's ticks since its stairs motion began), not its first frame at the walk's start (it would run
    // that many ticks behind her way and be cut off at the walk's end). DC_COOP_MUTATE=cut_arrival_no_stairs (twin): as before.
    if (g_arrival_walk.cut && !g_arrival_walk.entrance && motion == 100 && m != nullptr && m->motion_info != nullptr && index >= 0 &&
        !CoopMutate("cut_arrival_no_stairs")) {
        const ArrivalTrail &t = g_arrival_trail;
        const int           at = WalkAt();
        int                 began = at;

        while (began > 0 && t.samples[began - 1].motion == 100) {
            began--;
        }
        const float speed = m->motion_info[index].speed > 0.0f ? m->motion_info[index].speed : 1.0f;

        m->state.time = std::min(static_cast<float>(m->motion_info[index].start) + (at - began) * speed, static_cast<float>(m->motion_info[index].end) - 1.0f);
        return;
    }
    if (!g_arrival_walk.entrance || m == nullptr || m->motion_info == nullptr || index < 0) {
        return;
    }
    // (and on the walk's own clock, not the body's: after the scene's handover player 1's walker is the game's player, whose stairs
    // motion ran on from its own walk-in: x-entrwin-p2first 0.7 apart; the stairs motion only, a walk cycle runs on its own)
    if (g_arrival_walk.tick <= EntranceWalkDelay()) {
        m->state.time = static_cast<float>(m->motion_info[index].start);
    } else if (motion == 100) {
        const float speed = m->motion_info[index].speed > 0.0f ? m->motion_info[index].speed : 1.0f;

        m->state.time = std::min(static_cast<float>(m->motion_info[index].start) + (g_arrival_walk.tick - EntranceWalkDelay()) * speed,
                                 static_cast<float>(m->motion_info[index].end) - 1.0f);
    }
}

bool SampleMoves(int tick) {
    const ArrivalTrail &t = g_arrival_trail;

    if (tick + 1 >= t.count) {
        return false;
    }
    const ArrivalSample &a = t.samples[tick];
    const ArrivalSample &b = t.samples[tick + 1];

    return std::hypot(b.place[0] - a.place[0], b.place[2] - a.place[2]) > 0.05f;
}

// coop-entrwin: a walker's spot in the lead's frame at (place, yaw): its entrance's own (EntranceSpotFor), else kEntranceSide to his
// right (an entrance with no entry: Divine Beast Cave's stairs, where StandBesideArrival's trail walks her 7 to his right too).
constexpr float kEntranceSide = 7.0f;

void EntranceSpotPlace(const float *at, float yaw, int walker, float *place, float *turn, bool end = true) {
    const EntranceSpot *spot = EntranceSpotFor(selectMapNo, walker);

    // coop-entrance2: Moon Sea's pad: the walker's character's own spot round it (rule 2), its whole entrance.
    float moon_yaw = 0.0f;

    if (MoonEntrance() && MoonSpot(EntranceWalkChara(), place, &moon_yaw)) {
        *turn = moon_yaw - yaw;
        return;
    }
    // coop-entrance2: an entrance of the lead's own (EntranceSpot::own): the walk at his very place (its own arrival motion), the
    // table's spot only where it ends.
    if (!end && spot != nullptr && spot->own) {
        place[0] = at[0] - spot->way_right * cosf(yaw);
        place[1] = at[1];
        place[2] = at[2] + spot->way_right * sinf(yaw);
        place[3] = 1.0f;
        *turn = 0.0f;
        return;
    }
    const float         right = spot != nullptr ? spot->right : kEntranceSide * (walker == 3 ? -1.0f : 1.0f);
    const float         along = spot != nullptr ? spot->along : 0.0f;
    // (PlayerDrawnPlace's axes from a yaw: x (cos, -sin), z (sin, cos))
    const float axis_x[2] = {cosf(yaw), -sinf(yaw)};
    const float axis_z[2] = {sinf(yaw), cosf(yaw)};

    place[0] = at[0] - right * axis_x[0] + along * axis_z[0];
    place[1] = at[1];
    place[2] = at[2] - right * axis_x[1] + along * axis_z[1];
    place[3] = 1.0f;
    *turn = spot != nullptr ? spot->turn : 0.0f;
}
