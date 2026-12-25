// coop_core.cpp's part: the joiners' bodies and seats. Included by coop_core.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-p2hurt: DC_COOP_TEST_P2HURT=case:N (test hook, x-p2-hurt): on the Nth tick of play, on both copies at the same
// tick, after (poison, corner) the partner was put 40 units to the player's right on the 60th: poison (her life 1, poisoned, the bite 10
// ticks off), blow (a monster's blow, kind 3, thrown the way with the most open floor), heavy (a heavy blow, kind 4), thirst (her water out) or corner (nothing) on her. For 300 ticks after
// it, every 10th, a line with her motion, its clock, her life, place and down count, so a test reads both copies' alike.
void HurtForTest() {
    // (coop-warmconvert, WS7: the case is a warm pair job's own, read again at each job, ServePool's job switches; and the
    // case's counts start again with it, as a fresh copy's. DC_COOP_MUTATE=p2hurt_job_kept, the twin: kept from the job before.)
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_P2HURT"));
    COOP_LOCAL_FN(test) static int         ticks = 0;
    COOP_LOCAL_FN(test) static int         at = -1;
    COOP_LOCAL_FN(test) static std::string kind;
    COOP_LOCAL_FN(test) static float       thrown[2] = {0.0f, 0.0f};
    COOP_LOCAL_FN(test) static int         p1_blow_at = -1;
    COOP_LOCAL_FN(test) static int         hurt_job = TestJobGeneration();

    if (hurt_job != TestJobGeneration()) {
        hurt_job = TestJobGeneration();
        if (!TestJobResetKept("p2hurt_job_kept")) {
            ticks = 0;
            at = -1;
            kind.clear();
            thrown[0] = thrown[1] = 0.0f;
            p1_blow_at = -1;
        }
    }

    if (spec == nullptr || !CoopPlainPlay() || CurBody().loaded_chara < 0 || CurBody().chara == nullptr) {
        return;
    }

    if (at < 0) {
        const char *colon = std::strchr(spec, ':');

        kind = colon != nullptr ? std::string(spec, colon) : std::string(spec);
        at = colon != nullptr ? std::atoi(colon + 1) : 300;
    }

    // coop-rumble (fixture, Jep 11-04: no tick waits): the rumble case counts from the dun1-f1 fixture's load, the same
    // lockstep tick on both copies, and places her on its 2nd tick (the others on their 60th from the floor's start).
    // coop-fx51d: every case counts from a state file's load when the copy has one to load (x-p2-hurt -Fixture), and
    // places her on its 2nd tick then; with none, as before.
    // (coop-warmconvert: a warm pair's job loads its fixture at its begin, DC_QA_SERVE: counted from there as well)
    static const bool loads = TestEnv("DC_STATE_LOAD_AT") != nullptr || TestEnv("DC_QA_SERVE") != nullptr;

    if ((kind == "rumble" || loads) && NetplayStateLoadPending()) {
        return;
    }

    ticks++;

    // (Only for poison and corner: past the revive reach. A blow's case keeps her where the game put her, on open floor.)
    // 40 units out the first of eight ways from his right that his walk's MoveCheck reaches without a drop: a fixed spot
    // to his right was over a hole on some floor 1 layouts (train 49, floor fa0f4a02), the fall put her back 14 from him
    // and his still stand revived her.
    if (ticks == (kind == "rumble" || loads ? 2 : 60) && (kind == "poison" || kind == "corner" || kind == "rumble" || kind == "swing")) {
        sceVu0FVECTOR rotation;
        sceVu0FVECTOR spot = {0.0f, 0.0f, 0.0f, 1.0f};
        int           way = -1;

        CharaMain.GetRotation(rotation);

        for (int w = 0; w < 8 && way < 0; w++) {
            float yaw = rotation[1] - HALF_PI + (float) w * 0.7853982f;

            sceVu0FVECTOR step = {sinf(yaw), 0.0f, cosf(yaw), 0.0f};
            bool          fell = false;

            sceVu0CopyVector(spot, CharaMain.pos);

            for (int t = 0; t < 40 && !fell; t++) {
                CCPoly       *polys;
                int           count = GatherPolys(spot, &polys);
                sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see Walk)
                MoveCheckInfo info;

                MoveCheck(spot, step, moved, &info, polys, count, 1);
                step[1] = info.landed != 0 ? 0.0f : std::max(-10.0f, step[1] - 0.1f);
                sceVu0CopyVector(spot, moved);
                fell = spot[1] < CharaMain.pos[1] - 5.0f;
            }

            float dx = spot[0] - CharaMain.pos[0];
            float dz = spot[2] - CharaMain.pos[2];

            if (!fell && dx * dx + dz * dz >= 36.0f * 36.0f) {
                way = w;
            }
        }

        if (way >= 0) {
            sceVu0CopyVector(CurBody().pos, spot);
            CurBody().pos[3] = 1.0f;
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->SetPosition(CurBody().pos);
        }

        std::fprintf(stderr, "coop-p2hurt: test puts her way %d at (%.1f %.1f), player at (%.1f %.1f)\n", way, CurBody().pos[0], CurBody().pos[2],
                     CharaMain.pos[0], CharaMain.pos[2]);
    }

    if (ticks == at) {
        BodyAct().recoil_frames = 0; // (root1 step 7b: her retail counts)
        BodyAct().invincible_frames = 0;

        if (kind == "thirst") {
            // coop-p2hurt: her water out, as walking dry leaves it (her thirst's messages follow; DngMessMan's are his).
            UserStatus->water_now[CurBody().loaded_chara] = 0.0f;
        } else if (kind == "corner" || kind == "swing" || kind == "downs") {
            // Nothing on her: the corner icon case's ailments come from DC_COOP_STAMINA_AT and DC_COOP_PLAYER_POISON; the swing's
            // hits are set below, every tick of its window.
            BtActStatus.recoil_frames = 0;
        } else if (kind == "heal") {
            // root1 step 7a: her weapon heals by a synthesis sphere's ability (flag 0x800 in its first attachment), as retail's weapon
            // status counts it (WeaponAllValueSet), at 1 life: a point back every 240 ticks.
            const int    member = CurBody().loaded_chara;
            ATTACH_LIST &gem = UserStatus->chara_weapons[member][UserStatus->equipped_weapon_slot[member]].attach[0];

            gem.item_no = ITEM_ATTACH_SYNTHESIS_SPHERE;
            gem.sphere_flags = 0x800;
            SetLife(1);
        } else if (kind == "poison") {
            SetLife(1);
            PartnerSetAilment(AILMENT_POISON);
            coop::ActorPoisonClock(CurSlot()) = 170;
        } else {
            float position[4];

            sceVu0CopyVector(position, CurBody().pos);
            position[1] += 8.0f;

            int hit = NowColData->Set(position, 1, 6, 8.0f, 0.0f, 1, kind == "heavy" ? 4 : 3, 0, 0);

            // Thrown a unit a tick the way of the eight with the most open floor: each tried by 30 ticks of her walk's
            // MoveCheck (a wall stops it; a drop of over 5 rules the way out), the same on both copies.
            float best = -1.0f;

            for (int way = 0; way < 8; way++) {
                float         yaw = (float) way * 0.7853982f;
                sceVu0FVECTOR at;
                sceVu0FVECTOR step = {sinf(yaw), 0.0f, cosf(yaw), 0.0f};
                bool          fell = false;

                sceVu0CopyVector(at, CurBody().pos);

                for (int t = 0; t < 30 && !fell; t++) {
                    CCPoly       *polys;
                    int           count = GatherPolys(at, &polys);
                    sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see Walk)
                    MoveCheckInfo info;

                    MoveCheck(at, step, moved, &info, polys, count, 1);
                    step[1] = info.landed != 0 ? 0.0f : std::max(-10.0f, step[1] - 0.1f);
                    sceVu0CopyVector(at, moved);
                    fell = at[1] < CurBody().pos[1] - 5.0f;
                }

                float dx = at[0] - CurBody().pos[0];
                float dz = at[2] - CurBody().pos[2];
                float open = fell ? 0.0f : sqrtf(dx * dx + dz * dz);

                if (open > best) {
                    best = open;
                    thrown[0] = sinf(yaw);
                    thrown[1] = cosf(yaw);
                }
            }

            if (hit >= 0) {
                NowColData->hit[hit].velocity[0] = thrown[0];
                NowColData->hit[hit].velocity[1] = 0.0f;
                NowColData->hit[hit].velocity[2] = thrown[1];
            }
        }

        std::fprintf(stderr, "coop-p2hurt: test %s at tick %d on member %d, life %d/%d at (%.1f %.1f) thrown (%.2f %.2f), player at (%.1f %.1f)\n", kind.c_str(), ticks,
                     CurBody().loaded_chara, Life(), MaxLife(), CurBody().pos[0], CurBody().pos[2], thrown[0], thrown[1], CharaMain.pos[0],
                     CharaMain.pos[2]);
    }

    // coop-rumble: her blow's window (30 ticks: a blow shakes for 22 from the tick it lands) over, and once her flinch is
    // over (game state, alike on both copies) a blow on him, with his window's end 30 ticks after it; each copy's
    // controller lines between show whose hit shook it, and the test stops on the second window's line.

    if (kind == "rumble" && ticks == at + 30) {
        std::fprintf(stderr, "coop-p2hurt: test rumble: her window over at tick %d\n", ticks);
    }

    if (kind == "rumble" && p1_blow_at >= 0 && ticks == p1_blow_at + 30) {
        std::fprintf(stderr, "coop-p2hurt: test rumble: his window over at tick %d\n", ticks);
        std::fflush(stdout);
    }

    if (kind == "rumble" && p1_blow_at < 0 && ticks > at + 30 && !BodyHurt()) {
        p1_blow_at = ticks;
        float position[4];

        sceVu0CopyVector(position, CharaMain.pos);
        position[1] += 8.0f;

        int hit = NowColData->Set(position, 1, 6, 8.0f, 0.0f, 1, 3, 0, 0);

        std::fprintf(stderr, "coop-p2hurt: test rumble's blow on the player at tick %d (hit %d), player at (%.1f %.1f), she at (%.1f %.1f)\n", ticks, hit,
                     CharaMain.pos[0], CharaMain.pos[2], CurBody().pos[0], CurBody().pos[2]);
    }

    // coop-p2iframes: swing (DC_COOP_TEST_P2HURT=swing:N; DC_COOP_TEST_SWING=<model>, e.g. e77a Rockanoff, else the floor's first
    // monster): on tick N that monster is woken where it is (state 2) if it sleeps; once its script has given it an attack
    // sphere of kind 2 to 4 (_SET_DMG_COL/_SET_DMG_PARA) it is held still (stop_timer: its own CheckDmg sets nothing), and from
    // there for 600 ticks that sphere's hit (its kind and radius, damage 1, no side effects) is set afresh on each player's body
    // every tick, as CheckDmg sets a swing's hit every tick of its motion's window, owned by that monster. Each copy writes a
    // line on the tick a body's recoil starts (the player's BtActStatus.recoil_frames, hers CurBody().invincible: each rises
    // only where a hit lands), counted from the window's start, and one at its end. All game state, the same on both copies.
    // coop-p2hurt2: downs (DC_COOP_TEST_P2HURT=downs:N): on tick N she goes down (no life), and 700 ticks on he does (his life
    // out, PlayerGoesDown, as his walk calls it), each getting up by the down rule; GetUp and PlayerGetsUp write what each got.
    if (kind == "downs" && ticks == at && CurBody().down == 0) {
        SetLife(0);
        PartnerFalls("the downs test");
    }
    if (kind == "downs" && ticks == at + 700) {
        UserStatus->hp[(int) UserStatus->cur_chara] = 0;
        BtActStatus.invincible_frames = 0;
        PlayerGoesDown();
    }
    if (kind == "downs" && ticks == at + 1500) {
        std::fprintf(stderr, "coop-p2hurt2: downs over\n");
    }

    COOP_LOCAL_FN(test) static int swing_from = -1;

    if (kind == "swing" && ticks >= at && (swing_from < 0 ? ticks <= at + 900 : ticks <= swing_from + 600)) {
        COOP_LOCAL_FN(test) static int monster = -2;
        COOP_LOCAL_FN(test) static int sphere = -1;
        COOP_LOCAL_FN(test) static int was[2] = {0, 0};
        CMonstorUnit *unit = NowMonstorUnit;

        if (monster == -2 && unit != nullptr) {
            const char *want = TestEnv("DC_COOP_TEST_SWING");

            monster = -1;
            for (int m = 0; m < 16 && monster < 0; m++) {
                const int model = unit->monster[m].base_model;
                const char *name = model >= 0 && model < 9 ? unit->model[model].model_name[0] : "";

                std::fprintf(stderr, "coop-p2iframes: floor monster %d state %d model '%s'\n", m, unit->monster[m].state, name);
                if (unit->monster[m].state < 1 || unit->monster[m].hp <= 0 || (want != nullptr && std::strncmp(name, want, 4) != 0)) {
                    continue;
                }
                monster = m;
                unit->monster[m].state = 2;
            }
            std::fprintf(stderr, "coop-p2iframes: woke monster %d\n", monster);
        }

        // (DC_COOP_TEST_SWING_GUARD: from the wake on, and the window starts once both guards are up)
        static const bool guards = TestEnvOn("DC_COOP_TEST_SWING_GUARD");
        // (root1 step 5a: DC_COOP_TEST_SWING_GUARD=walk: the locks and guards alone, the monster held still and no window: their guard walks)
        static const bool walk_only = TestEnvIs("DC_COOP_TEST_SWING_GUARD", "walk");

        if (monster >= 0 && guards) {
            // (retail's guard drops when nothing is locked on: he is held locked on the swinging monster, as camtest locks)
            lockOnTargetNo = monster;
            lockOnTargetFlag = 1;
            targetCursorCnt = 0.0f; // (held: a lock out of its keep range lets go once the count reaches 8)
            CurLockSet(monster); // (root1 step 5a: and she on it, her R1 held by the row's input: retail's guard for both;
            CurLockCursor() = 0.0f; // her keep's count held as his)
            if (walk_only) {
                unit->monster[monster].stop_timer = 100000;
            }
        }

        if (monster >= 0 && swing_from < 0) {
            for (int i = 0; i < 16 && sphere < 0; i++) {
                if (unit->effect2[monster].active[i] != 0 && unit->effect2[monster].kind[i] >= 2 && unit->effect2[monster].kind[i] <= 4) {
                    sphere = i;
                }
            }
            if (sphere >= 0 && !walk_only && (!guards || (BtActStatus.action_on == 6 && GuardStage() != 0))) {
                const int model = unit->monster[monster].base_model;

                swing_from = ticks;
                unit->monster[monster].stop_timer = 100000;
                std::fprintf(stderr, "coop-p2iframes: swing of monster %d '%s' sphere %d kind %d radius %.1f damage %d from tick %d\n", monster,
                             unit->model[model].model_name[0], sphere, unit->effect2[monster].kind[sphere],
                             unit->effect2[monster].radius[sphere], unit->effect2[monster].damage[sphere], ticks);
            } else if (ticks == at + 900) {
                std::fprintf(stderr, "coop-p2iframes: no attack sphere on monster %d\n", monster);
            }
        }

        if (swing_from >= 0 && ticks < swing_from + 600) {
            const float radius = std::min(unit->effect2[monster].radius[sphere], 12.0f); // under her 36 from him
            float      *bodies[2] = {CharaMain.pos, CurBody().pos};
            // coop-p2hurt2: DC_COOP_TEST_SWING_KIND=K sets the sphere's hits as kind K (a heavy hit: 2); DC_COOP_TEST_SWING_GUARD=1
            // keeps him locked on the swinging monster from its wake on (his R1, held by the test's input, then
            // raises retail's own guard: action_on 6) and holds hers up (guard 9), as R1 held keeps raising it after each hit.
            static const int  forced_kind = TestEnvInt("DC_COOP_TEST_SWING_KIND", 0);
            const int         hit_kind = forced_kind > 0 ? forced_kind : unit->effect2[monster].kind[sphere];

            for (float *body : bodies) {
                float position[4];

                sceVu0CopyVector(position, body);
                position[1] += 5.0f;
                NowColData->Set(position, 1, 2, radius, 0.0f, 1, hit_kind, 0, 0);
                NowColData->SetUserID(monster * 5 + 200, sphere);
            }
        }

        const int now[2] = {(int) BtActStatus.recoil_frames, (int) BodyAct().recoil_frames};
        float    *gauges[2] = {&BtActStatus.action_gauge, &BodyAct().action_gauge};
        // (root1 step 7b: DC_COOP_TEST_SWING_GAUGE=1: both gauges emptied each tick of the window after its line; a hit refills it)
        static const bool emptied = TestEnvOn("DC_COOP_TEST_SWING_GAUGE");

        for (int b = 0; b < 2; b++) {
            if (now[b] > was[b] && swing_from >= 0 && ticks > swing_from) {
                std::fprintf(stderr, "coop-p2iframes: player %d hit at +%d (recoil %d, gauge %.0f)\n", b + 1, ticks - swing_from, now[b], *gauges[b]);
            }
            was[b] = now[b];
            if (emptied && swing_from >= 0 && ticks < swing_from + 600) {
                *gauges[b] = 0.0f;
            }
        }
        if (swing_from >= 0 && ticks == swing_from + 600) {
            std::fprintf(stderr, "coop-p2iframes: swing over at +600\n");
        }
    }

    if (ticks > at && ticks <= at + 300 && (ticks - at) % 10 == 0) {
        std::fprintf(stderr, "coop-p2hurt: test +%d: motion %d time %.1f life %d/%d down %d hurt %d at (%.1f %.1f); his motion %d at (%.1f %.1f)\n",
                     ticks - at, CurBody().motion, CurBody().chara->motion_type.state.time, Life(), MaxLife(), CurBody().down, BodyHurt() ? (BodyAct().action_on == 5 ? 6 : 4) : 0,
                     CurBody().pos[0], CurBody().pos[2], (int) BtActStatus.motion_no, CharaFrame->position[0], CharaFrame->position[2]);

        if (ticks == at + 300) {
            std::fflush(stdout); // the mode lines (stdout), before the test stops the copy
        }
    }
}

// Beside the player: at its right hand, else its left, behind or before it, the first the player could walk to.
void PutBesidePlayer() {
    sceVu0FVECTOR rotation;

    CharaMain.GetRotation(rotation);
    static const float kSides[4] = {0.0f, PI, HALF_PI, -HALF_PI};

    for (float side : kSides) {
        float yaw = rotation[1] + side;

        CurBody().pos[0] = CharaMain.pos[0] - kSpawnDistance * cosf(yaw);
        CurBody().pos[1] = CharaMain.pos[1];
        CurBody().pos[2] = CharaMain.pos[2] + kSpawnDistance * sinf(yaw);

        if (PathClear(CharaMain.pos, CurBody().pos)) {
            break;
        }
    }

    CurBody().pos[3] = 1.0f;
    CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
    CurBody().chara->frame->SetPosition(CurBody().pos);
}

void FollowAfterEvent(bool in_event) {
    // R3 S11 (lane D, Jep 11-29): the body that follows is the pair scope's, never the game's player's own slot (ResidentPlayer(), by
    // number: a joiner's copy apart, or her own floor's scene, its pair partner its own player): that slot is a record no step keeps, and
    // an event's end put it beside the player (the runtime scope lint: PutBesidePlayer's places, the group and her-floor rows). The
    // event's own record (ResidentOwn) is kept as before. DC_COOP_MUTATE=follow_resident (twin): followed, as before.
    const bool  own_slot = CurSlot() == ResidentPlayer() - 1;
    const bool  body_follows = !own_slot || Mutated("follow_resident");
    const char *own_note = own_slot ? " (the game's player's own slot)" : "";

    if (in_event) {
        if (!ResidentOwn().event_held) {
            ResidentOwn().event_held = true;
            std::memcpy(ResidentOwn().event_from, CharaMain.pos, sizeof ResidentOwn().event_from);
            std::memcpy(ResidentOwn().event_last, CharaMain.pos, sizeof ResidentOwn().event_last);
            return;
        }

        // coop-startcell (g-minimap red: P2's start cell never shown): a floor's opening scene first stands the player where
        // the floor loaded him ((200 0 150) on a --jump) and cuts him to the stairs a few ticks in. She was placed beside the
        // first spot and stood there, drawn (CoopWorldsPartnerStandsInScene), the whole scene, in a room nobody entered,
        // until the follow at its end. A cut (the player more than kEventFollow from his last tick's spot) while she stands
        // through the scene puts her beside him again. With a camera each the opening's own placing has her
        // (StandBesideArrival, FloorIntro), and this is not called. DC_COOP_MUTATE=scene_cut (twin): left where she was.
        float dx = CharaMain.pos[0] - ResidentOwn().event_last[0];
        float dz = CharaMain.pos[2] - ResidentOwn().event_last[2];
        float jump = sqrtf(dx * dx + dz * dz);

        std::memcpy(ResidentOwn().event_last, CharaMain.pos, sizeof ResidentOwn().event_last);

        if (jump > kEventFollow && body_follows && CurBodyObject() != nullptr && CoopWorldsPartnerStandsInScene() && !Mutated("scene_cut")) {
            PutBesidePlayer();
            std::fprintf(stderr, "coop: the scene cut the player %.0f; p2 stands beside him at (%.0f %.0f %.0f)%s\n", jump, CurBody().pos[0],
                         CurBody().pos[1], CurBody().pos[2], own_note);
        }

        return;
    }

    WarpForTest();
    CrystalForTest(); // coop: minimap2
    if (!own_slot) {  // coop-scopefix: these use the body that follows: none where this copy's player became the game's (player 1's game closed)
        StaminaForTest(); // coop-hudicon
        HurtForTest();    // coop-p2hurt
    }

    if (!ResidentOwn().event_held) {
        return;
    }

    ResidentOwn().event_held = false;
    float dx = CharaMain.pos[0] - ResidentOwn().event_from[0];
    float dz = CharaMain.pos[2] - ResidentOwn().event_from[2];
    float moved = sqrtf(dx * dx + dz * dz);

    if (moved <= kEventFollow || !body_follows || CurBodyObject() == nullptr || Mutated("follow")) {
        return;
    }

    PutBesidePlayer();
    std::printf("coop: the player moved %.0f in an event; p2 follows to (%.0f %.0f %.0f)%s\n", moved, CurBody().pos[0],
                CurBody().pos[1], CurBody().pos[2], own_note);
}

} // namespace

// coop-six wave 2c: the bodies of players 3-6 (test seats only, DC_COOP_TEST_SEATS: a 3rd may not join yet), each stepped in its own
// BodyScope as the partner body is, from its player's agreed pad (NetplayPlayerPad), on every copy alike. What runs is the body's own
// part of the partner's step: its member (the first nobody holds, a test seat's own), its load into its own blocks (150 up), a walk on
// the floor's axes (no camera of its own yet: the steer row of wave 3 cameras comes with real players) through the same move check,
// keep-apart and motions as hers (Walk, in its BodyScope), and its frame's step. Fights, pickups, prompts and menus stay
// player 2's until their waves.

// coop-six: a test seat's member (coop_core.hpp). The first nobody holds, never the game's player's (a --jump state may not have kept it
// as a member yet) and never a member another player holds (a plain pick's rule: the test exemption would take it from them).
int CoopTownPartnerMember(); // coop_town.cpp: player 2's town member (the town state's, every copy alike)

static int SeatDefaultMember(int player, const char *where) {
    // (Jep 11-22, two Xiaos in the town rows: in a town player 2's member is the town's own, not yet in the members' table, so it was
    // free to take; it is held there too now.)
    const int partner_town = Member(1) < 0 && mode == GAME_MODE_EDIT ? CoopTownPartnerMember() : -1;

    // (wave 4's 3+3 loop, 1 run in 10 OUT OF SYNC at 240: the first free member in seat order depends on which seats a copy knows on that
    // tick, so a joiner that learned players 5 and 6 together paired them otherwise than the copies that had player 5 already. Now seat p's
    // default is a function of p and the agreed members of players 1 and 2 alone: the (p - 3)th member, in ascending order, neither holds
    // (four seats, four such members); only when a lobby's pick holds it does it fall to the next free one after it, said.
    // DC_COOP_MUTATE=seat_member_first_free (twin): the first free member, as before.)
    const int p1 = UserStatus != nullptr ? (int) UserStatus->cur_chara : -1;
    const int p2 = Member(1) >= 0 ? Member(1) : partner_town;
    int       candidates[6];
    int       count = 0;

    for (int chara = 0; chara < 6; chara++) {
        if (chara != p1 && chara != p2) {
            candidates[count++] = chara;
        }
    }
    const bool first_free = Mutated("seat_member_first_free");
    // (coop-a3-moonseat: player 2 a seat too, behind a pair partner past 2: the last of the order, (2 - 3 + count) % count; 3-6 as before)
    const int  start = first_free || count == 0 ? 0 : (player - 3 + count) % count;

    for (int k = 0; k < count; k++) {
        const int chara = candidates[(start + k) % count];

        if (MemberFree(player - 1, chara, MemberWhy::kPick) && SetPick(player - 1, chara, MemberWhy::kTest)) {
            std::fprintf(stderr, "seats: player %d's member %d set on link tick %lld, %s%s\n", player, chara, (long long) NetplayLinkTick(), where,
                         k == 0 || first_free ? "" : " (its own was held: the next free)");
            return chara;
        }
    }
    return -1;
}

// coop-six5 (wave 4's 3+3 desync at tick 240): a body step, a draw or a row never picks a member: each copy steps (F0a) and draws its own
// set of bodies, so a lazy pick took them in a different order on each copy. A seat's member is the lobby's pick or kCmdJoinPick's, or
// this test default, set here alone: in the lockstep's tick after its commands (NetplayStep), in seat order, on every copy alike.
void coop::SeatMembersTick() {
    // coop-six5 M5 test hook (DC_COOP_TEST_JOINED_AT=<tick>:<size>): on that link tick, every copy alike, the party holds its first size
    // members (a fixture's party is its own), each with life: a member free for players 3-6 to pick.
    if (static const char *joined = TestEnv("DC_COOP_TEST_JOINED_AT"); joined != nullptr && std::strchr(joined, ':') != nullptr && UserStatus != nullptr &&
        NetplayLinkTick() == std::atoll(joined)) {
        UserStatus->party_size = (s8) std::clamp(std::atoi(std::strchr(joined, ':') + 1), 1, 6);
        for (int chara = 0; chara < UserStatus->party_size; chara++) {
            UserStatus->hp[chara] = UserStatus->hp[chara] > 0 ? UserStatus->hp[chara] : UserStatus->max_hp[chara];
        }
        std::fprintf(stderr, "coop-test: the party holds %d members from link tick %lld\n", (int) UserStatus->party_size,
                     (long long) NetplayLinkTick());
    }
    // (DC_COOP_TEST_SEAT_ORDER=reverse, a test's: this copy visits the seats from 6 down, as a copy that learned them in another order)
    static const bool reverse = TestEnv("DC_COOP_TEST_SEAT_ORDER") != nullptr && std::strcmp(TestEnv("DC_COOP_TEST_SEAT_ORDER"), "reverse") == 0;

    // coop-a3-moonseat (same rules): players 2-6, player 2 too when it is a seat (another player the pair partner: NetplaySeatPlays); it was
    // 3-6 by number, so a player 2 seated behind a pair partner 3 never had a member, no body, nothing in the opening's line.
    const int first = 2;

    for (int k = 0; k <= kMaxPlayers - first; k++) {
        const int player = reverse ? kMaxPlayers - k : first + k;

        if (NetplaySeatPlays(coop::PlayerFromWire(player)) && Member(player - 1) < 0) {
            SeatDefaultMember(player, "the lockstep's tick");
        }
    }
}

int coop::SeatMember(int player) {
    // coop-p12sweep: a player 3-6 who plays a Toan story scene as the game's player (CoopWorldsStoryTaker) has the old game's player's member in
    // its body for it (StoryTakeToan's swap), not its own (the swap's Toan is the globals'): its step would load its own member again, two Toans.
    if (player >= 1 && player == CoopWorldsStoryTaker() && g_story_role.p1_member >= 0) {
        return g_story_role.p1_member;
    }
    if (const int kept = Member(player - 1); true) {
        return kept;
    }
    return SeatDefaultMember(player, "a body step (twin)");
}

namespace {

// coop-six6 (C3): whether this floor's opening together was on at the seat's last step (its end places the seat: StepSeatBody).
bool g_seat_in_opening[kMaxPlayers + 1] = {};
COOP_SHARED(g_seat_in_opening);

} // namespace

// coop-six6reds (test_six6's floor gate alone, red since coop-stayer36: player 3 back on floor 1 from its floor menu, OUT OF SYNC at 420): the
// opening's latch was this copy's own, and a state set did not carry it. Player 3's copy, arrived on the floor apart, had its own opening on;
// the group's state set at its J had none, so on that copy alone the opening "ended" at J and stood player 3 at its formation spot, the
// group's copies leaving it where its stand put it. A state set's apply takes the latch from the set: on for each seat exactly when the set's
// opening is (FloorIntro and EntranceTogether, the set's own), as every copy of the group had it. DC_COOP_MUTATE=opening_latch_own (twin):
// this copy's own, as before.
namespace coop {
void SeatOpeningsStateSetApplied() {
    if (Mutated("opening_latch_own")) {
        return;
    }
    const bool on = FloorIntro() && EntranceTogether();

    for (bool &in : g_seat_in_opening) {
        in = on;
    }
}
} // namespace coop

namespace {

// R3 S2 (r3-design.md 4, Jep 11-27): a body's model stepped for its tick, the pair partner's and every seat's alike (one step for player p):
// its frame where the body stands (on the box while it opens a chest, on the ball in its Atla pose: PartnerFramePlace), its motion, shadow and
// cloth (Goro's cape hangs from it, as the game steps the player's each tick: CharaMain.ClothStep), shown or not, then its first-person hand.
// The seats' step had only the first three: a seat opening a chest stood its frame 10 in front of the box (the opening carried it out to 19,
// coop-openpos), a seat's cape was never stepped (a flat square on Goro's back, as the partner's was before coop-party) and its view's hand
// never moved. The cloth is draw-only (no tick reads it). DC_COOP_MUTATE=cloth (twin): no body's cloth stepped.
void StepBodyModel(int player, bool shown) {
    CCharacter   *body = CurBody().chara;
    sceVu0FVECTOR rotation;
    sceVu0FVECTOR place;

    body->frame->GetRotation(rotation);
    PartnerFramePlace(place); // coop-openpos: on the box while it opens a chest
    body->SetPosition(place);
    body->SetRotation(rotation[0], rotation[1], rotation[2]);
    SpotJumpPoseFor(player, body); // coop-xiaogap2, coop-six6: its jump at a character spot (a Xiao gap), its real motion (every copy)
    PauseStepBodyModel(body); // coop-pausedraw: it stands with the world's hold as player 1's does
    body->ShadowStep();
    if (!Mutated("cloth")) {
        body->ClothStep(0);
    }
    CurBody().visible = shown;
    PartnerHandStep(); // coop-p2eyehand (after visible: its view needs it shown)
}

// coop-pairdesync: the seat whose copy comes into the lockstep this step (its body loads afresh on every copy: StepSeatBodies), else 0
int g_seat_enters = -1;
COOP_LOCAL(g_seat_enters, "a call's: the slot of the body entering during its own step, -1 after it");
// coop-onepath-p3body: the slot of the body beside the game's player once its step reached its once-a-tick hooks, -1 none: the camera
// checks run in its scope after every body has stepped
int g_camtest_slot = -1;
COOP_LOCAL(g_camtest_slot, "a call's: the slot whose step reached the camera checks this tick, -1 after them");

// coop-onepath S2 (Jep 12-02, one path for every joiner 2-6: debug\scratch\onepath\design.md): one body step for every player whose body this
// floor steps (players 2-6; player 1 while his walk-in is a walker of her scene's, EntranceWalkByPartner), whichever link it came by. The
// pair partner (the host's first link's other end) had its own step (StepPairPartnerBody: presence, its pick, the menu's leave, the retail
// partner spot, a stand-still when not playing, its camera on every copy) and every other joiner a seat's (no presence or rejoin, a
// member by the members' word alone, no stand-still): each rule written for one kind and not the other was a 3-6 bug. Now: its presence
// (StepPresence, per player), its pick (PickPartner, its own player's), its walk and model alike; the one beside the game's player
// (StepBesideSlot: second in the opening's line, retail's partner spot) walks the opening's own way (StandBesideArrival), the others theirs
// (EntranceSeatPose), and its camera steps on every copy as its once-a-tick hooks run with it. DC_COOP_MUTATE=step_pair_body (twin): the
// old split: only the one beside him hidden at the tick's start and stood still when not playing, no fresh load at its entry.
void StepJoinerBody(coop::PlayerNum who, bool playing, bool scene_stand, bool present, bool rejoined) {
    BodyScope  scope(who.slot());
    const bool beside = CurSlot() == StepBesideSlot();
    const int  player = coop::PlayerToWire(who); // (the seats' test hooks below name players by number)

    // R3 S11 (lane D, Jep 11-29): not when its scope is the game's player's own slot (its body the globals, its slot a record no step keeps).
    // Her scene's hand-over runs inside this tick's scope (CoopWorldsSimTick): his walker of her walk-in became the game's player there, and
    // the rest of the tick loaded, walked and pointed the camera at his slot as a body (the runtime scope lint: ~200 places on two copies,
    // test_six6's taken-back rows). (coop-onepath S2: every player's, the story taker's slot a body: ScopeIsResident.)
    // DC_COOP_MUTATE=pair_step_resident (twin): stepped, as before.
    if (ScopeIsResident()) {
        if (!Mutated("pair_step_resident")) {
            return;
        }
        if (static const bool lives = TestEnvOn("DC_COOP_TEST_LIVES"); lives) {
            std::fprintf(stderr, "coop-step: tick %lld: a body step steps player %d's body, the game's player\n", (long long) NetplayLinkTick(),
                         player);
        }
    }
    // coop-party: no body without its player (solo, or an online host still waiting for its guest); a pad or link that drops out for a
    // moment changes nothing, and one who comes back after a real absence finds its body where it was left (StepPresence). Only the twin
    // re-places it.
    if (!present || !BodySlotPlays(CurSlot())) {
        return;
    }
    CurBody().visible = false;
    if (rejoined && CurBodyObject() != nullptr) {
        PlaceBesidePlayer("rejoin (twin)");
    }

    // coop-six6 test hook (DC_COOP_TEST_SEAT_MEMBER=<player>:<member>[,<player>:<member>...]): once the fixture is put back, that seat
    // takes that member, every copy alike (a test pick moves nobody off it: a row gives the member's holder another first, in the list's
    // order, as "2:2,3:1" moves player 2 off the fixture's Xiao for player 3). The member is given its starting weapon when it holds none
    // (root1 design E: the fixture's Osmond had no gun; DC_COOP_PARTY's, which the fixture's load undoes).
    // (coop-onepath-seda: not while the game's player plays it: every seat's body picks by PickPartner since S2, so a seat given the game's
    // player's member was bumped off it at once, as the members' rule has it; the hook waits for the game's player to change off it.)
    if (static const char *give = TestEnv("DC_COOP_TEST_SEAT_MEMBER"); give != nullptr) {
        COOP_LOCAL_FN(test) static bool given[kMaxPlayers + 1] = {};
        int member = -1;

        for (const char *at = give; at != nullptr && *at != '\0'; at = std::strchr(at, ',') != nullptr ? std::strchr(at, ',') + 1 : nullptr) {
            const char *colon = std::strchr(at, ':');

            if (std::atoi(at) == player && colon != nullptr) {
                member = std::atoi(colon + 1);
                break;
            }
        }
        if (member >= 0 && !given[player] && NetplayStateFileLoaded() && !NetplayStateLoadPending() &&
            (UserStatus == nullptr || UserStatus->cur_chara != member)) {
            given[player] = true;
            // (its holder given this seat's member in its place, as a trade swaps them: the fixture's member for player 2 is the row's for
            // player 3, and a test pick displaces nobody; moved off to none, its body stayed the member's, and the kill was both theirs)
            const int was = Member(player - 1);

            for (int other = 0; other < kMaxPlayers; other++) {
                if (other != player - 1 && Member(other) == member) {
                    SetMember(player - 1, -1, MemberWhy::kTest);
                    SetPick(other, was, MemberWhy::kTest);
                }
            }
            const bool armed = TestStarterWeapon(member);
            const bool took = SetPick(player - 1, member, MemberWhy::kTest);

            std::fprintf(stderr, "seats: test: player %d takes member %d at link tick %lld: %s%s\n", player, member, (long long) NetplayLinkTick(),
                         took ? "taken" : "refused", armed ? "" : " (no weapon)");
        }
    }

    // coop-entrwin: player 1's member as a walker of her walk-in; every joiner's its own pick (PickPartner: its member, its stand-in, its
    // bump when its member cannot play). (coop-onepath S2: the seats' was the members' word alone, SeatMember.)
    const int chara = who.host() ? EntranceWalkMember() : PickPartner();

    if (chara < 0) {
        return;
    }
    COOP_LOCAL_FN(test) static int loads[kMaxPlayers + 1] = {};

    // (coop-ownobjsweep: a load every copy makes by the record, or the object alone on a copy without one: LoadObjectAlone keeps the record)
    const bool record_loads = CurBody().loaded_chara != chara || BlockEmpty() || g_seat_enters == CurSlot();

    if (record_loads || CurBody().chara == nullptr) {
        if (!(record_loads ? Load(chara) : LoadObjectAlone(chara))) {
            CurBody().loaded_chara = -1;
            return;
        }
        std::fprintf(stderr, "seats: player %d's body loaded as member %d (blocks %d %d) at link tick %lld\n", player, chara, PartnerTextureBlock(),
                     PartnerWeaponBlock(), (long long) NetplayLinkTick());
        loads[player]++; // (the test hook below places it again after every load: a state file's load reloads it)
        if (NetplayStateFileLoaded()) {
            COOP_LOCAL_FN(test) static bool slotted[kMaxPlayers + 1] = {};

            if (!slotted[player]) {
                slotted[player] = true;
                InventoryTestSeatSlot(player); // (DC_COOP_TEST_SEAT_SLOT: after the fixture's load, which would take it back)
            }
        }
    }

    // Test hook (DC_COOP_TEST_SEAT_AT_MONSTER=<player>): once loaded, that seat's body is put 12 units from the floor's nearest
    // living monster (and stands still), so the monsters' rules over every body (wake, target, the body stop) meet it. (Again after its floor
    // opening's end, which stands it at its own spot: a fixture's opening can end after the load, on a special map at a formation spot.)
    static const int at_monster = TestEnvInt("DC_COOP_TEST_SEAT_AT_MONSTER", 0);
    COOP_LOCAL_FN(test) static int       placed[kMaxPlayers + 1] = {};
    COOP_LOCAL_FN(test) static int       opening_ends[kMaxPlayers + 1] = {};

    if (at_monster == player && placed[player] != loads[player] + opening_ends[player] && NowMonstorUnit != nullptr) {
        float best = 1.0e9f, spot[4] = {};
        int   nearest = -1;

        for (int i = 0; i < 16; i++) {
            float position[4];

            if (NowMonstorUnit->monster[i].state < 1 || NowMonstorUnit->monster[i].hp <= 0) {
                continue;
            }
            NowMonstorUnit->chara[i][0].GetPosition(position);
            if (const float d = DistVector(position, CharaMain.pos); d < best) {
                best = d;
                nearest = i;
                sceVu0CopyVector(spot, position);
            }
        }
        // (DC_COOP_TEST_SEAT_NEAR_P1=1: that monster is put 30 units in front of player 1 first, so the seat fights within his reach:
        // what another player's lock corners need to show on a copy, as the partner's do)
        if (static const bool near_p1 = TestEnvOn("DC_COOP_TEST_SEAT_NEAR_P1"); near_p1 && nearest >= 0 && CharaFrame != nullptr) {
            float rotation[4] = {};

            CharaFrame->GetRotation(rotation);
            spot[0] = CharaMain.pos[0] + 30.0f * sinf(rotation[1]);
            spot[1] = CharaMain.pos[1];
            spot[2] = CharaMain.pos[2] + 30.0f * cosf(rotation[1]);
            spot[3] = 1.0f;
            NowMonstorUnit->chara[nearest][0].SetPosition(spot);
            std::fprintf(stderr, "seats: test: monster %d put 30 in front of player 1 (%.0f %.0f)\n", nearest, spot[0], spot[2]);
        }
        if (best < 1.0e9f) {
            placed[player] = loads[player] + opening_ends[player];
            CurBody().pos[0] = spot[0] + 12.0f;
            CurBody().pos[1] = spot[1] + 5.0f;
            CurBody().pos[2] = spot[2];
            CurBody().pos[3] = 1.0f;
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put beside the nearest monster (%.0f %.0f)\n", player, CurBody().pos[0], CurBody().pos[2]);
        }
    }

    // coop-menus: a player who left the floor by its overlay's System page: not stepped, drawn or targeted. (coop-onepath: every joiner by its
    // own leave, MenuPartnerAway(player); it was the one beside the game's player alone.)
    if (MenuPartnerAway(who)) {
        return;
    }
    // The one beside the game's player walks the opening as retail's partner (its spot by his side, the forest's niche, Moon Sea's pad).
    if (beside) {
        StandBesideArrival(); // coop: cameras
    }

    // coop-six6 (C3, N walkers): this floor's opening together: the seat walks in on its own lane beside the partner's way, with the partner's
    // timing (EntranceSeatPose: walker = its OpeningRank), and stands at its spot beside the lead as the opening ends; its pad waits.
    bool(&in_opening)[kMaxPlayers + 1] = g_seat_in_opening;
    const coop::MaybePlayer seat_player = who;
    COOP_LOCAL_FN(test) static float opening_near[kMaxPlayers + 1][2] = {};
    float       seat_place[4] = {};
    float       seat_yaw = 0.0f;
    int         seat_motion = 0;
    bool        seat_shown = true;
    bool        seat_stays = false; // (wave 6: on a map with its own opening rules it waits hidden where it is, EntranceSeatPose)
    const bool  opening = EntranceSeatPose(seat_player, false, seat_place, &seat_yaw, &seat_motion, &seat_shown, &seat_stays);
    const bool  opening_end = !opening && in_opening[player] && EntranceSeatPose(seat_player, true, seat_place, &seat_yaw, &seat_motion, &seat_shown, &seat_stays);

    if ((opening || opening_end) && !seat_stays) {
        int index = -1;

        if (seat_motion < 0 || CurBody().chara->GetMotionParam(seat_motion, &index, nullptr, nullptr, nullptr) == nullptr || index < 0) {
            seat_motion = std::hypot(seat_place[0] - CurBody().pos[0], seat_place[2] - CurBody().pos[2]) > 0.05f ? 1 : 0;
        }
        if (!in_opening[player]) { // (on a map with its own opening rules, it takes no part: SpecialOpening)
            std::fprintf(stderr, "seats: player %d walks into the floor's opening as walker %d at (%.0f %.0f %.0f), on the partner's way, link tick %lld\n",
                         player, OpeningRank(seat_player), seat_place[0], seat_place[1], seat_place[2], (long long) NetplayLinkTick());
        }
        sceVu0CopyVector(CurBody().pos, seat_place);
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->frame->SetRotation(0.0f, seat_yaw, 0.0f);
        if (seat_motion != CurBody().motion) {
            PlayMotion(seat_motion, 4);
        }
        if (opening_end) {
            opening_ends[player]++;
            std::fprintf(stderr, "seats: player %d's opening played out at (%.0f %.0f %.0f), link tick %lld; it came %.1f from the lead and %.1f from the "
                                 "partner at their nearest\n",
                         player, seat_place[0], seat_place[1], seat_place[2], (long long) NetplayLinkTick(), opening_near[player][0], opening_near[player][1]);
        }
    }
    // (the nearest it came to the lead's and the partner's bodies while both are drawn, the bodies' hips as the opening's own count reads them)
    if (opening && !in_opening[player]) {
        opening_near[player][0] = opening_near[player][1] = 1.0e9f;
    }
    if (opening && seat_shown && CurBody().chara->frame->child != nullptr) {
        sceVu0FMATRIX mine;

        CurBody().chara->frame->child->GetLWMatrix(mine);
        const Partner &partner = OpeningPartner(); // (R3 S2b slice A: the pair partner is second in line)

        if (CharaMain.frame != nullptr && CharaMain.frame->child != nullptr && !EntranceLeadHidden()) {
            sceVu0FMATRIX his;

            CharaMain.frame->child->GetLWMatrix(his);
            opening_near[player][0] = std::min(opening_near[player][0], std::hypot(his[3][0] - mine[3][0], his[3][2] - mine[3][2]));
        }
        if (BodyObject(RecordSlot(partner)) != nullptr && partner.chara->frame != nullptr && partner.chara->frame->child != nullptr && !EntrancePartnerHidden()) {
            sceVu0FMATRIX hers;

            partner.chara->frame->child->GetLWMatrix(hers);
            opening_near[player][1] = std::min(opening_near[player][1], std::hypot(hers[3][0] - mine[3][0], hers[3][2] - mine[3][2]));
        }
    }
    in_opening[player] = opening;

    // coop-samecam (same rules, group 6): its arrival or entrance walk plays on it as the partner's does (CoopStep: ArrivalWalkPartner before
    // Walk), the same steps; DC_COOP_MUTATE=walk_two_only (twin): no walk for players 3-6 (ArrivalWalkStart refuses it), as before.
    const bool walking = !opening && ArrivalWalkPartner();

    if (walking) {
    } else if (beside && ForestTailOn()) { // coop-entrance2: the forest walk-in curving to its end past his (StandBesideArrival)
    } else if (playing && !opening && !scene_stand) {
        Walk(); // coop-six wave 2d: the body's own walk (its pad, its hits, its fall, its motions)
    } else if (!opening && !FloorIntro() && CurBody().down == 0 && !CurBody().attacking && CurBody().motion != 0 &&
               (!PartnerPresenting() || Mutated("presreset")) && (beside || !Mutated("step_pair_body"))) { // coop: cameras
        // coop-atlachest (Jep's 2026-11-04 playtest: "P1 opened a atla while P2 was opening a chest and P2 got warped inside the
        // chest"): his Cross on the Atla gives one tick of GAME_TASK_ATRA_GET_INIT (not played through), and this stood her
        // still mid-opening: her chest's motion went to standing while her frame stands on the box (PartnerFramePlace), so
        // her body stood in the box until her hold's motion. Her own presentation's motion (chest, Atla, gate key) is
        // kept. DC_COOP_MUTATE=presreset (twin): stood still, as before. (coop-onepath S2: every body not playing stands, the seats too.)
        PlayMotion(0, 0);
    }
    // coop-six5 F0b: this copy's own player's body: its camera (each copy's own, as hers is on her copy), stepped below with the body
    const bool own_camera = coop::PlayerFromWire(player) == coop::LinkPlayer();

    // (coop-six6 C3: one waiting for its way in is not drawn; coop-samecam: nor its own walk held at its start, as the partner's)
    StepBodyModel(player, beside || ((!opening || seat_shown) && !(walking && EntrancePartnerHidden())));
    SeatStealTest(); // coop-six6: test hook DC_COOP_TEST_SEAT_STEAL (a real steal's hit comes while the body is up: after its step)
    // coop-six6 test hook (DC_COOP_TEST_SEAT_OFFSET=right:along, frames of candidate spots for Jep's pick): once, at link tick 90 or after,
    // player 3's body put that far from player 1's body in his own frame (right of him, along his facing) and turned his way, every copy alike
    if (static const char *offset = TestEnv("DC_COOP_TEST_SEAT_OFFSET"); offset != nullptr && player == 3 && NetplayLinkTick() >= 90 &&
                                                                       !NetplayStateLoadPending() && CharaFrame != nullptr) {
        COOP_LOCAL_FN(test) static bool done = false;
        float       right = 0.0f, along = 0.0f;

        if (!done && std::sscanf(offset, "%f:%f", &right, &along) == 2) {
            done = true;
            sceVu0FVECTOR turned;

            CharaFrame->GetRotation(turned);
            const float yaw = turned[1];

            CurBody().pos[0] = CharaMain.pos[0] - right * cosf(yaw) + along * sinf(yaw);
            CurBody().pos[1] = CharaMain.pos[1];
            CurBody().pos[2] = CharaMain.pos[2] + right * sinf(yaw) + along * cosf(yaw);
            CurBody().pos[3] = 1.0f;
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->frame->SetRotation(0.0f, yaw, 0.0f);
            std::fprintf(stderr, "seats: test: player 3's body put %.0f right, %.0f along of player 1 at (%.0f %.0f %.0f), link tick %lld\n", right, along,
                         CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_CHEST=<player>): once, at link tick 120 or after, that body put on the event point of the
    // small chest second nearest player 1 (the nearest is the duntest's, DC_COOP_DUNTEST=small: two openers, two chests), every copy alike.
    if (static const int chest = TestEnvInt("DC_COOP_TEST_SEAT_CHEST", 0); chest == player && NowDngMap != nullptr && NetplayLinkTick() >= 120 &&
                                                                            !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        float       best[2] = {1.0e9f, 1.0e9f};
        int         chosen[2] = {-1, -1};

        for (int i = 0; !done && i < 48; i++) {
            const DUNGEON_EVENT &event = NowDngMap->events[i];

            if (event.kind != DNG_EVENT_TREASURE_BOX || NowDngMap->boxes[event.index].kind == TREASURE_BOX_LARGE) {
                continue;
            }
            const float d = DistVector((float *) event.pos, CharaMain.pos);

            if (d < best[0]) {
                best[1] = best[0];
                chosen[1] = chosen[0];
                best[0] = d;
                chosen[0] = i;
            } else if (d < best[1]) {
                best[1] = d;
                chosen[1] = i;
            }
        }
        if (!done && chosen[1] >= 0) {
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = NowDngMap->events[chosen[1]].pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put on chest event %d (box %d) at link tick %lld\n", player, chosen[1],
                         NowDngMap->events[chosen[1]].index, (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_EVENT=<player>:<prefix>[:<game flag>]): once, at link tick 120 or after, that body put on the
    // first event slot whose name starts with prefix (chr1_: a Xiao gap's spot), every copy alike, so its Cross there is the slot's; the game
    // flag set first when given (18: Xiao joined, which a gap's spot asks).
    if (static const char *spot = TestEnv("DC_COOP_TEST_SEAT_EVENT"); spot != nullptr && std::atoi(spot) == player && std::strchr(spot, ':') != nullptr &&
                                                                    NowEventMan != nullptr && NetplayLinkTick() >= 120 && !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        COOP_LOCAL_FN(test) static char prefix[32] = {};
        const char *named = std::strchr(spot, ':') + 1;
        const char *flag = std::strchr(named, ':');

        std::snprintf(prefix, sizeof prefix, "%.*s", flag != nullptr ? (int) (flag - named) : (int) std::strlen(named), named);
        if (!done && flag != nullptr && SaveData != nullptr) {
            SaveData->SetGameFlag(std::atoi(flag + 1), 1);
        }

        for (CDungeonEventData &data : NowEventMan->event) {
            if (done || data.event == nullptr || !data.enabled || std::strncmp(data.event->name, prefix, std::strlen(prefix)) != 0) {
                continue;
            }
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = data.pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put on event %s (script %d) at link tick %lld\n", player, data.event->name,
                         data.event->script_no, (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_ATLA=<player>): once, at link tick 120 or after, that body put on the event point of the
    // floor's Atla nearest player 1 still to take, every copy alike, so its Cross takes it.
    if (static const int atla = TestEnvInt("DC_COOP_TEST_SEAT_ATLA", 0); atla == player && NowDngMap != nullptr && NetplayLinkTick() >= 120 &&
                                                                          !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        float       best = 1.0e9f;
        int         chosen = -1;

        for (int i = 0; !done && i < 48; i++) {
            const DUNGEON_EVENT &event = NowDngMap->events[i];

            if (event.kind == DNG_EVENT_ATRA && NowDngMap->atra[event.index].used != 0 && DistVector((float *) event.pos, CharaMain.pos) < best) {
                best = DistVector((float *) event.pos, CharaMain.pos);
                chosen = i;
            }
        }
        if (!done && chosen >= 0) {
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = NowDngMap->events[chosen].pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "seats: test: player %d's body put on Atla event %d (ball %d) at link tick %lld\n", player, chosen,
                         NowDngMap->events[chosen].index, (long long) NetplayLinkTick());
        }
    }
    // (the one beside the game's player: its camera on every copy, alike, and the floor's once-a-tick hooks with its step)
    if (own_camera || beside) {
        if (beside) {
            EntranceWalkDrawnTrace(); // candfix2b: the walker drawn at its start, said once
        }
        StepPartnerCamera(playing); // coop: cameras
    }
    if (beside) {
        // coop-onepath-p3body: the camera checks once every body has stepped (CoopStep, after the bodies' loop), in this scope. Every body is
        // hidden at the tick's start till its own step shows it (S2), so a check here, inside player 2's step, read player 3's body as hidden
        // each tick (test_p2dungeon's drop beside player 3 never started). DC_COOP_MUTATE=camtest_mid_step (twin): here, as before.
        if (Mutated("camtest_mid_step")) {
            CamTestTick(); // coop: cameras
        } else {
            g_camtest_slot = CurSlot();
        }
        ActorTableTrace(); // coop-players: test hook
        DebugLog();
        ActorTestTick();   // coop-actorswap: the swap-roundtrip self-test
        ActorSwapCostTick(); // root1 step 0: the swap's cost (DC_COOP_TEST_SWAP_COST)
    }

    // coop-six6 test hook (DC_COOP_TEST_SEAT_TRAP=<player>:<kind>): once the fixture is back and that seat stands in play, a ready trap circle
    // of that kind is put where its body stands and every player's purse is set to 100 gilda, every copy alike; once the circle has gone
    // off, every player's purse is logged.
    if (static const char *trap = TestEnv("DC_COOP_TEST_SEAT_TRAP"); trap != nullptr && std::atoi(trap) == player && std::strchr(trap, ':') != nullptr &&
                                                                     NetplayStateFileLoaded() && !NetplayStateLoadPending() && UserStatus != nullptr &&
                                                                     NowDngMap != nullptr && CurBody().visible && CurBody().loaded_chara >= 0) {
        COOP_LOCAL_FN(test) static int  put = -1;
        COOP_LOCAL_FN(test) static bool said = false;
        const auto  ailments = [] {
            const int m1 = UserStatus->cur_chara, m2 = g_bodies[PlayerSlot(2)].loaded_chara, m3 = g_bodies[2].loaded_chara; // (R3 S11, by number: a test hook's log (players 1-3's members))
            char      line[96];

            std::snprintf(line, sizeof line, "ailments P1 %d P2 %d P3 %d", (int) UserStatus->ailments[m1], m2 >= 0 ? (int) UserStatus->ailments[m2] : -1,
                          m3 >= 0 ? (int) UserStatus->ailments[m3] : -1);
            return std::string(line);
        };
        const auto  purses = [] {
            int gilda[kMaxPlayers] = {};

            gilda[0] = UserStatus->money;
            for (const coop::PlayerNum joiner : coop::Joiners()) {
                if (const int slot = PlayerSlot(joiner); BodySlotPlays(slot)) {
                    BodyScope body(slot);

                    gilda[slot] = PartnerGilda();
                }
            }
            return std::array<int, kMaxPlayers>{gilda[0], gilda[1], gilda[2], gilda[3], gilda[4], gilda[5]};
        };

        if (put < 0) {
            for (MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
                if (circle.state == 0) {
                    UserStatus->money = 100;
                    for (const coop::PlayerNum joiner : coop::Joiners()) {
                        if (const int slot = PlayerSlot(joiner); BodySlotPlays(slot)) {
                            BodyScope body(slot);

                            PartnerSetGilda(100);
                        }
                    }
                    sceVu0CopyVector(circle.pos, CurBody().pos);
                    circle.state = 1;
                    circle.kind = std::atoi(std::strchr(trap, ':') + 1);
                    circle.timer = 0.0f;
                    put = (int) (&circle - NowDngMap->trap_circle);
                    std::fprintf(stderr, "seats: test: trap circle %d kind %d put at player %d's body at link tick %lld: %s\n", put, circle.kind, player,
                                 (long long) NetplayLinkTick(), ailments().c_str());
                    break;
                }
            }
        } else if (!said && NowDngMap->trap_circle[put].state != 1) {
            said = true;
            const auto g = purses();

            std::fprintf(stderr, "seats: test: trap circle %d gone off: purses P1 %d P2 %d P3 %d, %s at link tick %lld\n", put, g[0], g[1], g[2],
                         ailments().c_str(), (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_DRY=<player>): once the fixture is back and that seat plays its member, its member's water is
    // put to 0, every copy alike (its thirst at its limit).
    if (static const char *dry = TestEnv("DC_COOP_TEST_SEAT_DRY"); dry != nullptr && std::atoi(dry) == player && NetplayStateFileLoaded() &&
                                                                   !NetplayStateLoadPending() && UserStatus != nullptr && CurBody().loaded_chara >= 0) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done) {
            done = true;
            UserStatus->water_now[CurBody().loaded_chara] = 0.0f;
            std::fprintf(stderr, "seats: test: player %d's member %d's water to 0 at link tick %lld\n", player, CurBody().loaded_chara,
                         (long long) NetplayLinkTick());
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_WEAR=<player>): once the fixture is back and that seat plays its member, its weapon is put just
    // above a tenth of its durability and worn once by 1.0 as its hit wears it (PartnerWeaponWear in its body), every copy alike; player 2's
    // weapon is logged beside it (a wear that went to her would show).
    if (static const char *wear = TestEnv("DC_COOP_TEST_SEAT_WEAR"); wear != nullptr && std::atoi(wear) == player && NetplayStateFileLoaded() &&
                                                                     !NetplayStateLoadPending() && UserStatus != nullptr && CurBody().loaded_chara >= 0) {
        COOP_LOCAL_FN(test) static bool done = false;
        const int   chara = CurBody().loaded_chara, hers = g_bodies[PlayerSlot(2)].loaded_chara; // (R3 S11, by number: a test hook's log (player 2's weapon beside the seat's))

        if (!done && UserStatus->equipped_weapon_slot[chara] >= 0 && hers >= 0 && UserStatus->equipped_weapon_slot[hers] >= 0) {
            done = true;
            WEAPON_HAVE       &weapon = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];
            const WEAPON_HAVE &her = UserStatus->chara_weapons[hers][(int) UserStatus->equipped_weapon_slot[hers]];
            const float        her_from = her.durability_f;

            weapon.durability_f = 0.1f * weapon.durability + 0.05f;
            const float from = weapon.durability_f;

            DngMessMan.message = 0;
            const int          result = PartnerWeaponWear(1.0f, 0);
            const WEAPON_HAVE &now = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];

            std::fprintf(stderr, "seats: test: wear: player %d (member %d): result %d, message %d, durability %.2f -> %.2f; player 2's (member %d) %.2f -> %.2f at link tick %lld\n",
                         player, chara, result, (int) DngMessMan.message, from, now.durability_f, hers, her_from, her.durability_f, (long long) NetplayLinkTick());
        }
    }

    if (NetplayLinkTick() % 60 == 0) {
        // (R3 S2: and where its frame stands, the model's place: on the box while it opens a chest, StepBodyModel)
        const float *frame = CurBody().chara->frame->position;

        std::fprintf(stderr, "seats: tick %lld: player %d's body at (%.2f %.2f %.2f) motion %d frame (%.2f %.2f %.2f) busy %d\n", (long long) NetplayLinkTick(),
                     player, CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], CurBody().motion, frame[0], frame[1], frame[2], CurBody().busy);
    }
}

} // namespace

// R3 S11 (lane D, Jep 11-28): every body a floor's draw draws, each in its own scope, as CoopStep steps them: the one beside the game's player
// first (StepBesideSlot: the once-a-frame parts go with it), then every other player who plays (BodySlotPlays) in number order; the game's
// player of a group (CoopWorldsGroupResident: in the globals) and the game's player (ResidentPlayer) are no body. coop-onepath S2: the first
// was the pair partner's, the others the seats' (NetplaySeatPlays).
void coop::DrawEachBody(void (*draw)(bool pair, void *with), void *with) {
    const int first = StepBesideSlot();

    if (first != CoopWorldsGroupResident() - 1) { // (R3 S11: his walker of her walk-in his own)
        BodyScope scope(first);

        draw(true, with);
    }
    for (const coop::PlayerNum player : coop::Joiners()) {
        if (player.slot() != first && BodySlotPlays(player.slot()) && player.slot() != CoopWorldsGroupResident() - 1 &&
            (player.slot() != ResidentPlayer() - 1 || Mutated("resident_body_read"))) {
            BodyScope scope(player.slot());

            draw(false, with);
        }
    }
}

// R3 S11 (Jep 11-29): coop_core.hpp. A joiner's copy apart plays its own player in the globals (ResidentPlayer() its own), and its view,
// draws and voice still read that player's slot, a record no step keeps (the runtime scope lint's "resident's body", ~280 places:
// its HUD, wheel, view, marks, shadow, voice, each frame apart).
coop::LintSite::LintSite(const char *site) : was_(g_lint_site) {
    g_lint_site = site;
}

coop::LintSite::~LintSite() {
    g_lint_site = was_;
}

bool coop::ScopeIsResident() {
    return CurSlot() == ResidentSlotPlayer() - 1 && !Mutated("resident_body_read"); // (coop-p12sweep: a story taker's slot is a body)
}

void StepJoinerBodies(bool playing, bool scene_stand) {
    // coop-six6 test hook (DC_COOP_TEST_SEAT_PARTY=<n>): once the fixture is put back, the party is n members, each one joined so with its
    // starting weapon equipped (DC_COOP_PARTY's rule, which runs at a floor's start and so is undone by the fixture's load), every copy
    // alike: a party past the fixture's three gives players 3-6 a free member to pick.
    if (static const char *party = TestEnv("DC_COOP_TEST_SEAT_PARTY"); party != nullptr && UserStatus != nullptr && NetplayStateFileLoaded() &&
                                                                       !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done) {
            static const int starter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                           ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};

            done = true;
            UserStatus->party_size = (s8) std::clamp(std::atoi(party), 1, 6);
            for (int i = 1; i < UserStatus->party_size; i++) {
                if (UserStatus->equipped_weapon_slot[i] < 0) {
                    ((CDngStatusData *) UserStatus)->GetItem(starter[i], 0);
                    UserStatus->equipped_weapon_slot[i] = 0;
                }
            }
            std::fprintf(stderr, "seats: test: the party is %d members at link tick %lld\n", (int) UserStatus->party_size, (long long) NetplayLinkTick());
        }
    }
    // coop-onepath S2: every body by one step, in number order (player 1's as a walker of her walk-in): each joiner's presence first, once a
    // tick (its join and leave lines, its latch). The game's player of its group (R3 S9b: its body in the globals) is neither stepped nor drawn:
    // its slot's record by number, not in a scope (a scope of the resident's slot is the body-read lint's "resident's body", Jep 11-28).
    bool present[kMaxPlayers] = {true}; // (by slot: player 1's walker needs no presence)
    bool rejoined[kMaxPlayers] = {};

    for (const coop::PlayerNum joiner : coop::Joiners()) {
        present[joiner.slot()] = StepPresence(joiner, &rejoined[joiner.slot()]);
    }
    for (const coop::PlayerNum each : coop::Players()) {
        if (each.joiner() && each.slot() == CoopWorldsGroupResident() - 1) {
            g_bodies[each.slot()].visible = false;
            continue;
        }
        // (R3 S11 test line, DC_COOP_TEST_LIVES: a body step about to step the game's player's own record, its member the globals' (no swap,
        // no story role, no walk-in of his in her scene - coop-entrwin's EntranceWalkByPartner, his member loaded there - which put another
        // player's body in its slot): test_descent's scene handover row. coop-onepath S2: any joiner's; it was the pair partner's.)
        if (static const bool lives = TestEnvOn("DC_COOP_TEST_LIVES"); lives && each.joiner() && each.slot() == ResidentPlayer() - 1 &&
                                                                       BodySlotPlays(each.slot()) && ActorSwapped() < 0 && CoopWorldsStoryOwner() == 0 &&
                                                                       !EntranceWalkByPartner()) {
            std::fprintf(stderr, "coop-step: tick %lld: a body step steps player %d's body, the game's player\n", (long long) NetplayLinkTick(),
                         each.slot() + 1);
        }
        // coop-pairdesync (DCO-484's OUT OF SYNC, and every star join of a seat into a slot that held a body before): a player coming into the
        // lockstep loads its body on the copies that had none in its slot (the joiner's, the others that never stepped it), but the host of a
        // pair's state kept the body its slot held (a fixture's partner, a player who left): no load there, its record went on (its motion,
        // its down) where every other copy's started fresh, and they parted within the first compare. Now every copy loads it afresh on the
        // tick the schedule brings it in. DC_COOP_MUTATE=seat_entry_keeps_body (twin): the held body kept, as before. (coop-onepath S2: the
        // pair partner's too; step_pair_body (twin): not the pair partner's, as before.)
        // (its record's member kept: the load's own place rule, "loaded again on its floor", is then every copy's alike)
        if (NetplaySeatEnters(each) && !Mutated("seat_entry_keeps_body") && !(Mutated("step_pair_body") && each == coop::BesidePlayer())) {
            g_seat_enters = each.slot();
            std::fprintf(stderr, "seats: player %d comes into the lockstep at link tick %lld: its body loads afresh on every copy\n", each.slot() + 1,
                         (long long) NetplayLinkTick());
        }
        StepJoinerBody(each, playing, scene_stand, present[each.slot()], rejoined[each.slot()]);
        g_seat_enters = -1;
    }
    if (g_camtest_slot >= 0) { // (the camera checks, every body stepped: coop-onepath-p3body)
        BodyScope scope(g_camtest_slot);

        g_camtest_slot = -1;
        CamTestTick(); // coop: cameras
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_HURT=<player>:<life>[,<player>:<life>...]): once, at link tick 120 or after, each named player's
    // life set to <life> (player 1 the resident's member, 2-6 their bodies'), every copy alike: an item that heals has something to heal,
    // and a heal that went to the wrong player would show (DC_COOP_TEST_UNHURT keeps the monsters off everyone meanwhile).
    if (static const char *hurt = TestEnv("DC_COOP_TEST_SEAT_HURT"); hurt != nullptr && UserStatus != nullptr) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done && NetplayLinkTick() >= 120 && !NetplayStateLoadPending()) {
            done = true;
            for (const char *at = hurt; at != nullptr && *at != 0;) {
                const int   player = std::atoi(at);
                const char *colon = std::strchr(at, ':');
                const char *comma = std::strchr(at, ',');
                const int   life = colon != nullptr ? std::atoi(colon + 1) : 0;
                int         now = -1;

                if (player == 1) {
                    const int member = UserStatus->cur_chara;

                    UserStatus->AddNowLife(member, (s16) (life - UserStatus->hp[member]), 0.0f);
                    now = UserStatus->hp[member];
                } else if (player >= 2 && player <= kMaxPlayers && BodyObject(BodySlotOf(player)) != nullptr) {
                    BodyScope body(BodySlotOf(player));

                    SetLife(life);
                    now = Life();
                }
                std::fprintf(stderr, "seats: test: player %d's life set to %d at link tick %lld\n", player, now, (long long) NetplayLinkTick());
                at = comma != nullptr ? comma + 1 : nullptr;
            }
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_SEAT_REVIVE=<downed>:<reviver>, players 1-6, one of them 3-6): DC_COOP_REVIVETEST's timeline for any
    // two players, counted in ticks of play from the fixture's load, every copy alike: at 60 the reviver gets one Revive Powder (player 1:
    // the party's pack; 2-6: their own bag); from 90 to 150 the two are held 15 apart (the one who is not player 1 moved); at 150 the downed
    // goes down; at 180 the reviver presses Cross; its YES comes a second after it is asked (coop_prompt).
    if (static const char *revive = TestEnv("DC_COOP_TEST_SEAT_REVIVE"); revive != nullptr && UserStatus != nullptr && std::strchr(revive, ':') != nullptr &&
                                                                          !NetplayStateLoadPending() && NetplayStateFileLoaded()) {
        COOP_LOCAL_FN(test) static int t = 0;
        const int  downed = std::atoi(revive);
        const int  reviver = std::atoi(std::strchr(revive, ':') + 1);
        const auto slot = [](int p) { return BodySlotOf(p); };

        t++;
        if (t == 60) {
            if (reviver == 1) {
                ((CDngStatusData *) UserStatus)->GetItem(ITEM_REVIVAL_POWDER, 0);
            } else {
                BodyScope body(slot(reviver));

                PartnerGetItem(ITEM_REVIVAL_POWDER, -1, false);
            }
            std::fprintf(stderr, "seats: test: revive: P%d's Revive Powders %d, P%d down next\n", reviver, RevivePowders(reviver), downed);
        }
        if (t >= 90 && t <= 150) {
            const int moved = downed != 1 ? downed : reviver;
            const int other = moved == downed ? reviver : downed;
            float     at[3] = {CharaMain.pos[0], CharaMain.pos[1], CharaMain.pos[2]};

            if (other != 1) {
                BodyScope body(slot(other));

                at[0] = CurBody().pos[0];
                at[1] = CurBody().pos[1];
                at[2] = CurBody().pos[2];
            }
            BodyScope body(slot(moved));

            if (CurBodyObject() != nullptr) {
                CurBody().pos[0] = at[0] + 15.0f;
                CurBody().pos[1] = at[1];
                CurBody().pos[2] = at[2];
                CurBody().chara->frame->SetPosition(CurBody().pos);
            }
        }
        if (t == 150) {
            if (downed == 1) {
                UserStatus->hp[(int) UserStatus->cur_chara] = 0;
                BtActStatus.invincible_frames = 0;
                PlayerGoesDown(); // (as the downmenu hook downs him: at once, whatever the test's unhurt keeps off)
            } else {
                BodyScope body(slot(downed));

                SetLife(0);
                PartnerFalls("the seat revive test");
            }
            std::fprintf(stderr, "seats: test: revive: P%d goes down at link tick %lld\n", downed, (long long) NetplayLinkTick());
        }
        if (t == 180) {
            ReviveTestCross(coop::PlayerFromWire(reviver)); // (the seat test's setting)
            std::fprintf(stderr, "seats: test: revive: P%d presses Cross\n", reviver);
        }
    }
    // coop-six6 test hook (DC_COOP_TEST_LIVES=1): every 30 link ticks on a floor, each player's life (player 1 the resident's, 2-6 their
    // bodies'), every copy, so a test sees whose life an item use changed.
    if (static const bool lives = TestEnvOn("DC_COOP_TEST_LIVES"); lives && NetplayLinkTick() % 30 == 0 && UserStatus != nullptr) {
        char line[160];
        int  at = std::snprintf(line, sizeof line, "p1 %d", (int) UserStatus->hp[UserStatus->cur_chara]);

        for (const coop::PlayerNum joiner : coop::Joiners()) {
            const int slot = PlayerSlot(joiner);

            if (at >= (int) sizeof line - 16) {
                break;
            }
            if (BodyLoaded(slot)) {
                // (R3 S11, Jep 11-29: each player's own record, by its slot: in her floor's opening scene she is the game's player but the
                // globals' status is still player 1's member's, her life her record's. DC_COOP_MUTATE=lives_by_scope (twin): read in its
                // scope, as before: the runtime lint's "resident's body" there.)
                if (Mutated("lives_by_scope")) {
                    BodyScope body(slot);
                    LintSite  site("lives");
                    at += std::snprintf(line + at, sizeof line - at, " p%d %d", coop::BodyPlayerNo().n(), Life());
                } else {
                    at += std::snprintf(line + at, sizeof line - at, " p%d %d", slot + 1, LifeOf(g_bodies[slot]));
                }
            }
        }
        std::fprintf(stderr, "coop-lives: tick %lld %s\n", (long long) NetplayLinkTick(), line);
    }
}

// coop-entrance2 test hook (DC_NETPLAY_TEST_DESYNC_AT=N, the cave's desync path): copy 2's game random knocked once at link tick N,
// so the next checksum parts the copies and the link resyncs as after a real desync (read each tick: no test switch in the state set).
// coop-jointick: the town's tick asks too (CoopTalkIntoSlots; CoopStep is the dungeon's), once a tick whichever asks first.
void CoopTestDesyncKnock() {
    // (=+N, coop-jointick: N ticks after the lockstep first held three copies, a third's join, every copy's one tick: no wall time;
    // =^N, R3 S7b item 3's row: N ticks after it last grew back to three, a third's rejoin)
    static const char *desync_at = TestEnv("DC_NETPLAY_TEST_DESYNC_AT");
    COOP_LOCAL_FN(test) static long long   knocked = -1;

    // (coop-v04-firstthere, 4.5's row: DC_NETPLAY_TEST_DESYNC_HOST=1 knocks player 1's copy too, the group's leader alone; rows that set
    // DC_NETPLAY_TEST_DESYNC_AT on every copy still knock the joiners only)
    static const bool host_too = TestEnv("DC_NETPLAY_TEST_DESYNC_HOST") != nullptr;

    if (desync_at == nullptr || (!coop::LinkPlayer().joiner() && !host_too)) {
        return;
    }
    const bool      after_three = desync_at[0] == '+' || desync_at[0] == '^';
    const long long three = !after_three ? 0 : (long long) (desync_at[0] == '^' ? NetplayTestCopiesBack(3) : NetplayTestCopiesFrom(3));
    long long at = std::atoll(desync_at + (after_three ? 1 : 0)) + three;

    // (=N,N2,...: a knock at each, desyncs in a row: coop-desyncfiles' row of the last few kept)
    for (const char *next = std::strchr(desync_at, ','); !after_three && next != nullptr; next = std::strchr(next + 1, ',')) {
        if (std::atoll(next + 1) == (long long) NetplayLinkTick()) {
            at = std::atoll(next + 1);
        }
    }
    if ((!after_three || three >= 0) && (long long) NetplayLinkTick() == at && knocked != at) {
        knocked = at;
        PortRandSetState(PortRandState() ^ 0x5a5a5a5au);
        std::fprintf(stderr, "netplay: test: copy 2's game random knocked at link tick %lld (a desync)\n", at);
    }
}

void CoopStep(bool playing) {
    ActorSwapCostMark(2);              // root1 step 0: and motionDrive here (DC_COOP_TEST_SWAP_COST)
    CoopPerfScope perf(kCoopPerfStep); // coop: perf
    ResidentHintTick();                // (R3 S11: the lint's hint, the roles as they are now, before the pair's scope opens: coop_player.cpp)
    // R3 S2 (r3-design.md 0R S-2, Jep 11-27): the floor's step runs in the scope of the body beside the game's player (StepBesideSlot: its
    // once-a-tick reads below), never in no scope (slot 1, player 2's, whoever played). Every body steps in its own scope inside it
    // (StepJoinerBodies). (coop-onepath S2: it was the pair partner's, NetplayPairPartner.)
    BodyScope beside(StepBesideSlot()); // (R3 S11: his walker of her walk-in his own)
    EntranceTableForgetForTest();      // (coop-desynce test hook)
    // coop-fpsound test hooks. DC_COOP_TEST_FP_TRACE=1: every 10 link ticks, player 1's view, down, lock, motion, heading and place,
    // player 2's place and swing, and whether her step runs (playing). DC_COOP_TEST_FP_FREEZE_AT=N[,N...]: player 1 frozen (his
    // AILMENT_FREEZE, 300 ticks, as a freezing item's) at each link tick N, every copy alike.
    static const std::vector<long long> freeze_at = [] {
        std::vector<long long> ticks;
        for (const char *at = TestEnv("DC_COOP_TEST_FP_FREEZE_AT"); at != nullptr && *at != 0;) {
            char *end = nullptr;
            ticks.push_back(std::strtoll(at, &end, 10));
            at = end != nullptr && *end == ',' ? end + 1 : "";
        }
        return ticks;
    }();
    if (!freeze_at.empty() && UserStatus != nullptr && std::find(freeze_at.begin(), freeze_at.end(), (long long) NetplayLinkTick()) != freeze_at.end()) {
        const int frozen = UserStatus->cur_chara;
        UserStatus->ailments[frozen] |= AILMENT_FREEZE;
        UserStatus->ailment_frames[frozen] = 300;
        std::fprintf(stderr, "coop-test: player 1 frozen at link tick %lld\n", (long long) NetplayLinkTick());
    }
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_FP_TRACE"); trace && NetplayLinkTick() % 10 == 0 && UserStatus != nullptr) {
        sceVu0FVECTOR rot;
        CharaMain.GetRotation(rot);
        const Partner *const her = ScopeIsResident() ? nullptr : &CurBody(); // (a copy left alone at the run's end has no body: the scope lint's)
        std::fprintf(stderr, "fp-trace: tick %lld view %d down %d locked %d motion %d rot %.3f pos %.1f %.1f her %.1f %.1f swings %d playing %d\n",
                     (long long) NetplayLinkTick(), (int) viewMode__2, (int) PlayerLiesDown(), (int) BtActStatus.movement_locked,
                     (int) BtActStatus.motion_no, rot[1], CharaMain.pos[0], CharaMain.pos[2], her ? her->pos[0] : 0.0f, her ? her->pos[2] : 0.0f,
                     her ? (int) her->attacking : 0, (int) playing);
    }
    // The camera stepped with the distance CoopBeforeMotion widened; DunMoveChara gets its own back.
    if (ResidentOwn().camera_widened) {
        NowCamera__3->SetDistance(ResidentOwn().camera_distance);
        ResidentOwn().camera_widened = false;
    }

    // (R3 S11, Jep 11-29: the pair partner the game's player, a joiner's copy apart: no partner body shown, its slot not read)
    const Partner *const pair_body = ScopeIsResident() ? nullptr : &CurBody();
    PresenceTrace("dungeon", pair_body != nullptr && pair_body->visible); // coop-p2absent
    CoopBodyBudgetFloorTest();                    // coop-memberstage4 (test only: DC_COOP_TEST_BODY_BUDGET)

    // coop-floorjoin2 (DC_COOP_DEBUG): once a second of floor ticks, whether the last tick left the partner to be drawn and
    // where (the draw itself does not run headless), with the renderer's texture misses so far, for x-floor-join -Case
    // late's "the partner is visible on both copies" after a snapshot join; and the floor's events as they begin and end
    // (BtEventMode, the running script), so a test sees an opening scene run. On stderr, unbuffered, as the catch-up's
    // lines are: the tests cut their logs at those lines.
    COOP_LOCAL_FN(log) static int  ticks = 0;
    // (coop-warmreset, WS7: put back at each warm-pair job as a fresh copy has it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(ticks, 0);
    COOP_LOCAL_FN(log) static bool was_event = false;
    COOP_LOCAL_FN(log) static int  event_began = 0;
    COOP_LOCAL_FN(log) static int  event_script = -1;
    const bool  event = BtEventMode != 0;

    if (CoopDebug() && ++ticks % 60 == 0) {
        std::fprintf(stderr, "coop-debug: draw %d: partner %s at (%.0f %.0f %.0f), player at (%.0f %.0f %.0f), task %d, texture misses %lu\n", ticks,
                    pair_body != nullptr && pair_body->visible ? "drawn" : "hidden", pair_body != nullptr ? pair_body->pos[0] : CharaMain.pos[0],
                    pair_body != nullptr ? pair_body->pos[1] : CharaMain.pos[1], pair_body != nullptr ? pair_body->pos[2] : CharaMain.pos[2], CharaMain.pos[0],
                    CharaMain.pos[1], CharaMain.pos[2], (int) gameTask, dc::render::PortTextureMisses());
    }
    if (CoopDebug() && event != was_event) {
        if (event) {
            event_began = ticks;
            event_script = (int) BtEventInfo.running_script_no;
            std::fprintf(stderr, "coop-debug: floor event begins: script %d, task %d, floor %d, at tick %d\n", event_script, (int) gameTask,
                         UserStatus != nullptr ? (int) UserStatus->cur_floor + 1 : 0, ticks);
        } else {
            std::fprintf(stderr, "coop-debug: floor event ends: script %d ran %d ticks, task %d, floor %d, at tick %d\n", event_script, ticks - event_began,
                         (int) gameTask, UserStatus != nullptr ? (int) UserStatus->cur_floor + 1 : 0, ticks);
        }
        was_event = event;
    }

    CoopTestDesyncKnock();
    StandInWeaponStep(); // coop: p2weapon
    ArrivalTrailTick();  // coop-arrivalfull: this copy's own arrival, recorded
    ArrivalWalkTick();   // coop-arrivalfull: the arriver's, played again
    // coop-onepath S2: every body is hidden here till its own step shows it again (a tick whose step ends early shows none: an event, apart),
    // its shown mark as the tick began kept for the others' walls (BodyStands). It was the pair partner's body alone: the seats' stayed
    // shown through a floor's event and its early ends. The game's player's slot (its body the globals) is no body: not read.
    for (int slot = 0; slot < kMaxPlayers; slot++) {
        if (slot != ResidentSlotPlayer() - 1 || Mutated("resident_body_read")) {
            g_shown_at_start[slot] = g_bodies[slot].visible && !(Mutated("step_pair_body") && slot != StepBesideSlot());
            g_bodies[slot].visible = g_bodies[slot].visible && Mutated("step_pair_body") && slot != StepBesideSlot();
        }
    }
    // R3 S11 (Jep 11-29): the game's player's slot shows no body, every player alike (players 1-6): its body is the globals, its slot a
    // record no step keeps. The pair step's hide above (each tick, its slot) skips the game's player since coop-r3-ownbody (DCO-463), so a
    // joiner's copy apart kept its own player's last "shown" there: the pause counted a second player 2 on her floor, playing, and her
    // apart question never held her world (test_zonechara, DCO-454's row). Its state, by number (not a body read). DC_COOP_MUTATE=
    // resident_shown_kept (twin): kept, as since DCO-463.
    if (const int resident = ResidentPlayer(); resident >= 1 && resident <= kMaxPlayers && !Mutated("resident_shown_kept")) {
        g_bodies[PlayerSlot(resident)].visible = false;
    }
    PartnerCameraTick(); // coop: cameras
    CoopWorldsSimTick(); // coop-worlds: its test exit
    KeyRingTest();       // coop-keyring: its test hook, apart too
    ItemSceneTest();     // pt1111c: the item scene's test hook
    GateOpenTick();      // coop-gateopen: a gate opened once stays open, apart too
    KeyDoorTick();       // coop-keydoor: key doors opening beside the game, apart too

    // coop: gaps2
    if (Enabled() && BtAllDrawFlag != 0 && NowDngMap != nullptr && CharaFrame != nullptr) {
        FollowAfterEvent(BtEventMode != 0 && !FloorIntro());
    }

    // coop: cameras (FloorIntro: the partner stands through the floor's opening)
    // coop-worlds: apart, the partner is on neither copy. coop-dungeonjoin: but for her own floor merge (her copy was there first),
    // from its start: she is the partner already while the other copy catches up (CoopWorldsFloorBecomePartner).
    // coop-b1lesson (Jep: "neither P2 or the old man ... show up"): and the floor's opening scene both copies play together
    // (B1's elder lesson): she stands there, drawn, through it (CoopWorldsPartnerStandsInScene).
    const bool scene_stand = CoopWorldsPartnerStandsInScene();
    // coop-sceneowner (Jep's 2026-11-04 playtest of the fix: "When P2 starts the cutscene and p1 joins, p1 turns into xiao"): her
    // joined floor scene plays on with her copy's player, her member drawn as it, and the partner stood beside it as her member
    // too (PickPartner: the party's next, hers): two of her, nothing of his. He is not on the floor until her scene's end (the
    // handover places him): no partner through it.
    // (coop-entrwin: but for his own entrance as a walker of her walk-in, which the partner draws as his member: EntranceWalkByPartner)
    const bool her_scene = CoopWorldsSceneOwner().has() && !EntranceWalkByPartner();

    ZoneTestFloorStep(); // coop-forcefloor: the test floor's force, at its start script, apart too
    WheelInCatchupForTest(); // coop-fishjoin2 (a test's; apart too)

    // coop-six6 (C3, the floor rejoin): a star joiner's first replayed tick read "apart" and stepped no partner (player 2 untargetable on the
    // joiner alone, OUT OF SYNC). R1 (Jep 11-27): its worlds merge at the group's state set's apply now (CoopWorldsJoinedGroupApplied), so
    // the replay plays together from its first tick: no replay read here. Twin DC_COOP_MUTATE=star_replay_partner_apart: there.

    if (!Enabled() || BtAllDrawFlag == 0 || (BtEventMode != 0 && !FloorIntro() && !scene_stand) || NowDngMap == nullptr || CharaFrame == nullptr ||
        (CoopWorldsPairApart() && !NetplayStayerMerge()) || her_scene) {
        return;
    }

    COOP_LOCAL_FN(log) static int log_wait = 0;

    if (--log_wait <= 0) {
        LogPads();
        log_wait = 120;
    }

    // coop-party: test hook (DC_COOP_RESET_AT=N): on the Nth tick of play, a session reset, then the
    // state both copies must agree on after it.
    static const char *reset_at = TestEnv("DC_COOP_RESET_AT");
    COOP_LOCAL_FN(test) static int         reset_ticks = 0;

    if (reset_at != nullptr && playing && ++reset_ticks == std::atoi(reset_at)) {
        CoopResetForSession();
        std::printf("coop: session state loaded %d choice %d down %d revive %d busy %d wheel %d editor %d lives %d %d %d %d %d %d\n",
                    CurBody().loaded_chara, CurOwn().choice, CurBody().down, CurOwn().revive, CurBody().busy, (int) WheelOpen(),
                    (int) CoopGeoramaPartnerHolds(), CurBody().stand_in_life[0], CurBody().stand_in_life[1], CurBody().stand_in_life[2],
                    CurBody().stand_in_life[3], CurBody().stand_in_life[4], CurBody().stand_in_life[5]);
    }

    NewFloorCheck();     // coop-party
    // coop-p12sweep5 (the class "player 2's body alone"): what is the floor tick's own, once (StepPrompt: the game's player's member and the item
    // sheet's reload after a scene; each body's main effect steps in motionDrive's world half since root1 design E), on every copy every tick of play, whatever bodies walk: it ran inside player 2's
    // body's walk alone (with player 3 the host's pair partner, or player 2 off the floor, the reload never came and a ring player 3 cast stood
    // still). DC_COOP_MUTATE=once_on_body_two (twin): player 2's body's walk alone, as before.
    if (playing && UserStatus != nullptr && !Mutated("once_on_body_two")) {
        StepPrompt();
    }

    // R3 S2b (Jep 11-28): the floor's zone step (the leave-floor switch: nobody on the floor plays the floor's member, its lowest player is
    // switched to it; the zone test hooks) is the floor's, once a tick before any body's pick loads; then every body's step, then the floor's
    // own inventory step (P1's send and its test bot). (coop-onepath S2: both ran inside the pair partner's step, or after it when it ended early.)
    ZoneStep();
    StepJoinerBodies(playing, scene_stand);
    InventoryStep(playing); // coop-inventory: P1's send (R3) and its test bot
}

// coop-wave1a: his first-person view as his own row (coop.hpp). In the twin his view is retail's GAME_TASK_EYE_CAMERA again.
bool CoopPlainPlay() {
    return gameTask == GAME_TASK_PLAY && viewMode__2 == 0;
}

bool CoopEyePlay() {
    return gameTask == GAME_TASK_EYE_CAMERA || (gameTask == GAME_TASK_PLAY && viewMode__2 != 0);
}

// coop-wave1a (localaudit 3.2, class R): this copy's own player's first-person view, for the look on the left stick (the
// keyboard's and mouse's look and the gyro's "first person": a local input mapping), on a floor or in a town. Linked on her copy, hers (her R2,
// PartnerFirstPerson); else his row. It read the world's task, so his view turned her look on and hers never did.
// DC_COOP_MUTATE=look_left_shared (twin): his view on every copy, as before.
// coop-six6 (wave 6 #5): a copy of players 3-6 its own player's (their body's R2 view, PartnerFirstPerson in their slot), as hers.
// DC_COOP_MUTATE=eye_partner_only (twin): player 2's copy alone; a copy of players 3-6 read player 1's view, as before.
bool CoopOwnFirstPerson(bool dungeon, bool town_view) {
    const coop::MaybePlayer own = coop::LinkPlayer();
    // coop-residenteye: not while it is the game's player (its group's, player 1 away): its view is the game's then (CoopEyePlay), its body's
    // record none's. Its R2 there never turned the look on. DC_COOP_MUTATE=resident_look_body (twin): its body's, as before.
    const bool              game_player = own.has() && own.get().slot() == coop::ResidentPlayer() - 1 && !Mutated("resident_look_body");
    const bool              hers = own.joiner() && !(coop::PastFirstSeat(own) && Mutated("eye_partner_only")) && !CoopWorldsPairApart() && !Mutated("look_left_shared") && !game_player;
    bool                    body_view = false;

    if (hers && dungeon) {
        BodyScope body(BodySlotOf(own.get()));

        body_view = PartnerFirstPerson();
    }
    const bool on = dungeon ? (hers ? body_view : CoopEyePlay()) : town_view && !hers; // (a town's view is his alone)
    COOP_LOCAL_FN(log) static bool said = false;

    if (on != said) {
        said = on;
        std::fprintf(stderr, "coop: this copy's look on the left stick %s (player %d's first-person view) at link tick %lld\n", on ? "on" : "off", hers || game_player ? own.or_host().n() : 1,
                     (long long) NetplayLinkTick());
    }
    return on;
}

int CoopEyeTask() {
    return Mutated("eye_task_shared") ? GAME_TASK_EYE_CAMERA : GAME_TASK_PLAY;
}

bool CoopPartnerTarget(float *out_position, float *out_heading, int *out_since_attack, int *out_chara) {
    // (R3 S11, lane D, Jep 11-29: the game's player's own slot is no target body: CoopStep hides it each tick, by number; not read)
    if (!Enabled() || ScopeIsResident() || !CurBody().visible || CurBody().down > 0) {
        return false;
    }

    sceVu0CopyVector(out_position, CurBody().pos);

    if (out_heading != nullptr) {
        sceVu0CopyVector(out_heading, CurBody().heading);
    }

    if (out_since_attack != nullptr) {
        *out_since_attack = CurBody().since_attack;
    }

    if (out_chara != nullptr) {
        *out_chara = CurBody().loaded_chara;
    }

    return true;
}

// coop-forestback (12-04, the scope lint's "resident's body read in its own scope" as player 1's game closed): this copy's player (2-6) becomes
// the game's player on a floor: player 1's game closed, or he left it there. What ran beside the game then, stepped by the group's lockstep alone,
// had no end: player 1's open ring stayed up, a door's question stood unanswered on its screen, a door's run went on with the record that is no body
// any more. It all ends here, every player's, while that record is still its body (a group that plays on without player 1: its leader's alone). DC_COOP_MUTATE=beside_runs_kept (twin): not ended, as before.
void coop::BesideRunsEnd(int slot_alone) {
    if (Mutated("beside_runs_kept")) {
        return;
    }
    WheelsEnd(slot_alone);
    KeyPickEndRunsForStay(slot_alone);
}

// coop-rejoin (12-04): a player (2-6) is gone from the game (a quit, a drop, a crash): all this copy still has of them ends here, so who comes
// again comes as a first-time joiner does. Player 2, who quit beside player 1 in a house, was still "in the room" on his copy and on no other:
// back in the house they stood at two places (OUT OF SYNC). Called where their going takes effect: on a lockstep's one tick on every copy that
// stays (MembersCommandApply), and on a copy left alone (Close, NetplayPeerGoneApart). What is theirs to come back to (bag, profile, member,
// seat) is not here. DC_COOP_MUTATE=leaver_kept (twin): kept, as before.
void coop::PlayerForget(coop::PlayerNum player) {
    coop::RolesGone(player); // coop-v04-roles: a gone player's leave: its return is a first join, no baseline to keep (RolesTick's leave check)
    if (player.host() || Mutated("leaver_kept")) {
        return;
    }
    const int slot = player.slot();

    WheelsEnd(slot);
    KeyPickResetForSession(slot); // (a jump across a gap is the world's: it goes on)
    PartyResetForSession(slot);
    g_combats[slot] = Combat{};
    UsePromptResetForSession(slot);
    TownForget(player);
    CoopP2TownMenuResetForSession(slot);
    ActorMenusResetForResync(slot);
}

void CoopResetForSession(bool own_take) {
    // Party (coop_party.cpp): the partner unloaded, no pick, nobody down, stand-in lives full.
    PartyResetForSession();

    ActorSequencesReset();        // coop-actorswap: no retail sequence held
    coop::ActorStepsResetForSession(); // root1 slot fix: every player's step state a fresh session's (coop_actor.cpp)
    WheelResetForSession();       // pad 2's wheel closed (coop_wheel.cpp)
    KeyPickResetForSession();     // coop-keypick: her key picker closed (coop_interact.cpp)
    UsePromptResetForSession();   // coop-p2prompt: no prompt open (coop_useprompt.cpp)
    PromptResetForSession();      // no swap question waiting (coop_prompt.cpp)
    FullMenuResetForSession(own_take); // the game's menu not open beside the world (coop_fullmenu.cpp; a self-take keeps its own local one)
    TownResetForSession();        // the town partner reloads on the next town tick (coop_town.cpp)
    CoopGeoramaResetForSession(); // the town editor back to player 1 (coop_georama.cpp)
    CoopP2GeoramaResetForSession(); // coop-town: player 2's own Georama closed
    CoopP2TownMenuResetForSession(); // coop-town: player 2's own menu closed

    CombatResetForSession(); // combat as a fresh boot has it (coop_combat.cpp, combat thread)
    CameraResetForSession(); // the cameras as they boot (coop_camera.cpp, cameras thread)
    MenuResetForSession();   // coop-menus: both overlays closed, P2 on the floor
    ResidentOwn().event_held = false; // no event under way (FollowAfterEvent, gaps2)
    // coop-stalestart (Jep 11-28): the partner body's shown mark is written on a floor's tick only (CoopStep) and neither a resync nor a
    // merge's checkpoint carries a raw block: a copy that left the floor apart kept its own last floor value into the town, the other
    // its own, and the checksum compares it (OUT OF SYNC at 60 after the merge, again after every resync). A fresh session's: none.
    // DC_COOP_MUTATE=floor_marks_kept (twin): each copy's own, as before.
    if (!Mutated("floor_marks_kept")) {
        std::fill(std::begin(g_shown_at_start), std::end(g_shown_at_start), false);
    }
    // Audio (coop_audio.cpp): its reset, if it keeps any, goes here.

    // coop-r3-resets test hook (DC_COOP_TEST_RESETTRACE=1): each body player's record (players 2-6) as the reset leaves it: the next session
    // starts from these (test_downmenu's session-end row).
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_RESETTRACE"); trace) {
        for (const coop::PlayerNum player : coop::Joiners()) {
            const int slot = PlayerSlot(player);
            int       downs = 0;

            for (const int left : g_bodies[slot].down_left) {
                downs += left > 0 ? 1 : 0;
            }
            std::printf("coop: session reset: player %d down %d members down %d revive %d lock %d swings %d\n", player.n(), g_bodies[slot].down, downs,
                        g_own[slot].revive, coop::ActorLock(slot), g_bodies[slot].swings);
        }
    }
}

void CoopResetForJob() {
    // (job_menu_kept, warm-repeat-selftest's -MenuTwin: the last job's menu is kept, so its session reset, which resets the menus
    // too, is left out with it, as before this reset)
    if (!TestJobResetKept("job_session_kept") && !TestJobResetKept("job_menu_kept")) {
        CoopResetForSession();
    }
    CoopWorldsResetForJob(); // (its own twins: job_gate_kept, job_trace_kept)
    if (!TestJobResetKept("job_scratch_kept")) {
        PartyResetForJob();
        AudioResetForJob();
        MessageResetForJob();
        CamtestResetForJob();
    }
}

std::string CoopJobLeftovers() {
    char vote[64];
    char line[256];
    int  loaded = 0, shots = 0, flashes = 0;

    CoopWorldsJobLeftovers(vote, sizeof vote);
    RingJobLeftovers(&loaded, &shots, &flashes);
    std::snprintf(line, sizeof line, "wheel opens %d stepped %lld, targets on p2 %d, ring %d shots %d flashes %d, %s, presence %d, voice %d, dry %d",
                  WheelJobOpens(), WheelJobStepped(), TargetsOnPartner(), loaded, shots, flashes, vote, PartyJobPresenceCalls(), VoiceJobChara(),
                  MessageJobDry());
    return line;
}

// coop-six5 F0b: coop_core.hpp.
namespace coop {
int OwnSlot() {
    const coop::MaybePlayer me = coop::LinkPlayer();
    return me.joiner() ? me.get().slot() : 0; // (player 2: its slot 1 is the partner slot)
}

bool PresentsOwnBody() {
    return OwnSlot() != 0;
}

bool ThisCopyJoins() {
    return OwnSlot() != 0;
