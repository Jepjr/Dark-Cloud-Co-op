// coop_core.cpp's part: the test walker and the test hooks' places. Included by coop_core.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-six wave 2d: the walk of the body in scope (CurBody): the partner body's (slot 1, player 2's pad through the game's port 2)
// as before, or a test seat's (players 3-6: its own agreed pad, the floor's axes for its stick, as no camera of its own is stepped).
// What runs once a tick whoever walks (player 1's ring, the prompt step, the test hooks) runs with the partner body alone; what
// players 3-6 do not do yet (fight, pick up, key picks, their wheel, a steal's arrival) waits for those modules' own per-player waves.
void Walk() {
    const bool partner_body = coop::BodyPlayerNo() == coop::FirstJoinerSeat(); // (pair rule: once a tick (the ring, the prompt step, the test hooks: with the first body)
    const int  me = coop::PlayerToWire(coop::BodyPlayerNo()); // (the int entries below: the trade question's, key picker's, prompt's, door's)
    SoundFrom sound_from(CurBody().pos); // coop-soundpt: her step's sounds come from where she stands
    // coop-seat3r2: the joiner's test hooks run with the joiner's body at its seat (TestJoiner); they ran with player 2's alone and at
    // --seat 3 never placed anyone.
    if (coop::BodyPlayerNo() == coop::TestJoiner()) {
        PlaceForWakeTest();
        SwitchHitTest(); // G11b
        KeyDoorTest(); // coop-p2keys
    }
    if (!partner_body) {
        SeatGateKeyTest(); // coop-six6: test hook DC_COOP_TEST_SEAT_GATEKEY (players 3-6 at the gate's lock)
    }
    // Linked copies (game.netplay) both read the second player's pad as the two agreed on it.
    InputPadState linked;
    // (coop-onepath S3: every walker's lane, one read for players 2-6 (its own menu's, presentation's and scene's holds are the routing's);
    // with no link, its own controller at the couch's input edge. Player 2 read the routing's port 1, players 3-6 their bare agreed pads.)
    InputPadState        pad = NetplayJoinerPad(coop::BodyPlayerNo(), linked) ? linked : NetplayCouchPad(coop::BodyPlayerNo());
    bool                 menu = partner_body && MenuHoldsPartner(pad); // coop-menus: P2's overlay holds the partner
    // coop-six6: a question that holds players 3-6 (the trade question asking or asked: CoopWorldsQuestionHolds) holds their body as it
    // holds hers (MenuHoldsPartner): it stands, its combat let go. DC_COOP_MUTATE=trade_two_only (twin): never.
    // coop-six6 (wave 6 leftovers): and their own pause, as hers holds her (it walked on paused). DC_COOP_MUTATE=seat_pause_walks (twin).
    // coop-p12sweep: and a Toan story scene it plays as the game's player (CoopWorldsStoryTaker): its body, the old game's player's member,
    // stands where it stood (player 2's port is at rest for it in NetplayRoute; players 3-6's agreed pads drove it on).
    if (!partner_body && ((CoopWorldsQuestionHolds(me - 1) && !Mutated("trade_two_only")) || (PausePlayer(me) && !Mutated("seat_pause_walks")) ||
                          me == CoopWorldsStoryTaker())) {
        CombatCancel(pad.buttons);
        pad = InputPadState{};
        pad.connected = true;
        menu = true;
    }
    float                lx = Stick(pad.left_x);
    float                ly = Stick(pad.left_y);
    if (partner_body) {
        CamTestStick(lx, ly); // coop-strafe: the strafe check's stick (DC_COOP_CAMTEST=strafe)
    }
    bool                 cross = (pad.buttons & kInputCross) != 0;
    bool                 pressed = cross && !CurOwn().cross_held;
    CCharacter          *partner = CurBody().chara;
    CFrameVu1           *frame = (CFrameVu1 *) partner->frame;

    CurOwn().cross_held = cross;

    if (pressed && PlaceBesideChest()) { // test hook (DC_COOP_PLACE=chestside; coop-six: any body's Cross)
        pressed = false;
    }
    StepHerLock(); // coop-lockon1118: her lock-on kept or let go by player 1's rule, every tick (whatever holds her)
    if (partner_body) {
        PartnerWeaponWarning(); // coop-soundpt: her weapon about to break, on her copy
        StepWheel(pad); // coop-party: pad 2's character wheel (her Select; coop-wheelcrash)
    } else {
        if (!Mutated("wear_partner_slot")) {
            PartnerWeaponWarning(); // coop-six6: players 3-6's worn weapon beeps on their own copy, as hers (twin wear_partner_slot: none)
        }
        if (!Mutated("wheel_two_only")) {
            StepWheel(pad); // coop-six6: players 3-6's own character wheel, as hers (DC_COOP_MUTATE=wheel_two_only, twin: none)
        }
    }
    // Test hook (DC_COOP_TEST_UNHURT=1, t-wheel): neither player takes a blow, so the floor's monsters cannot knock either
    // out of play (a blow's recoil holds Select's wheel shut, as retail's). DC_COOP_TEST_UNHURT=p2 (q-chest-face): player 2
    // only, so a row whose setup needs player 1 knocked out by the floor's monsters keeps that.
    COOP_TEST_SWITCH(bool, unhurt, TestEnvOn("DC_COOP_TEST_UNHURT"));
    COOP_TEST_SWITCH(bool, hers_only, TestEnvIs("DC_COOP_TEST_UNHURT", "p2"));
    // (coop-six6: DC_COOP_TEST_UNHURT=p2:<T>: hers throughout, his from link tick T on: a row that has him knocked out first, then needs
    // him unhurt through what follows, every copy alike)
    static const char     *unhurt_spec = TestEnv("DC_COOP_TEST_UNHURT");
    static const long long his_from = unhurt_spec != nullptr && std::strncmp(unhurt_spec, "p2:", 3) == 0 ? std::atoll(unhurt_spec + 3) : -1;

    if (unhurt) {
        if (!hers_only && (his_from < 0 || NetplayLinkTick() >= his_from)) {
            BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
        }
        BodyHoldUnhurt(2);
    }
    bool picking = false;

    // coop-p12sweep2: player 1's own ring steps once a tick with the pair partner's walk, whoever the pair partner is (it was player 2's body's
    // alone: with player 3 the host's pair partner his ring never stepped, his Select opened nothing). DC_COOP_MUTATE=ownwheels_slot_two (twin).
    // (coop-taintcheck4: the pair partner is the link's for its life, alike on every linked copy: the host's other end, the joiner's by the
    // host's Hello, netplay_link.cpp Begin; a star joiner's by the host's word, MeetHelloFrom, and its state set, NetplayPairPartnerTake)
    // localtaint: the pair partner is alike on every linked copy (above); unlinked, one copy steps alone
    if (Mutated("ownwheels_slot_two") ? partner_body : me == NetplayPairPartner()) {
        // (coop-ownobjsweep: the game's player's pad, GameRingPlayer: player 1's while he is the game's player)
        if (InputPadState one; NetplayPlayerPad(Mutated("ring_roles_kept") ? coop::MaybePlayer{coop::kHost} : coop::MaybePlayer{GameRingPlayer()}, one)) {
            StepPlayerWheel(one); // coop-wheelcrash: player 1's own ring (his Select, linked)
        }
    }
    if (partner_body) {
        picking = StepKeyPick(pad); // coop-keypick: her key picker at a gate's lock holds her, the game plays on
    } else {
        picking = StepKeyPickFor(me, pad); // coop-six6: players 3-6's own pickers, as hers (opened only for a player with a copy of its own)
    }
    picking = StepUsePrompt(me, pad) || picking; // coop-p2prompt: her chest's or gate's prompt holds her, the game plays on (coop-six: any body's)
    picking = DoorRefusing(me) || picking;       // coop-skeldoor: her wrong item's refusal at a key door holds her
    if (partner_body && Mutated("once_on_body_two")) {
        StepPrompt(); // (the twin: on player 2's body's walk alone, as before: CoopStep steps it now)
    }
    if (partner_body || !Mutated("wheel_two_only")) {
        StepSwap(pad); // coop-party (coop-six6: players 3-6's L3 swap, as hers)
    }

    // coop-wr-hold (same rules): the world's hold stands this body's play step as it stands player 1's (movechara: retail's pause runs
    // none of the play step). A presentation's hold leaves driveStepHold off, so the walk runs under it for every body, the opener's
    // for its presentation; a body held beside it (paused, in a menu, a question, a prompt or a ring) steps only what is its own
    // above (its ring, picker, prompt) and stands: its counts (invincible frames, its shots, its flinch) with it. Its invincible frames
    // were stood alone (coop-recoilhold) and the rest ran on. DC_COOP_MUTATE=held_play_step (twin): its step runs on, as before.
    if (PauseWorldHolds() && !PartnerPresenting() && !Mutated("held_play_step")) {
        return;
    }
    CurBody().since_attack = std::min(CurBody().since_attack + 1, 3600);
    StepShots();

    bool hurt = BodyHurt(); // coop-p2hurt: a blow's flinch or knockdown holds her until it has played (root1 step 7b: its step ends it)

    // coop-p2actions: the press that closed her picker or her prompt is not combat's (her Circle or Triangle closed it while combat
    // was not stepped, so its own last buttons were from before: a new press, a lock-on or her panel, one tick later).
    InputPadState combat_pad = pad;

    combat_pad.buttons &= ~(KeyPickHeldAfter(me) | UsePromptHeldAfter(me));

    // (coop-serve, DC_COOP_DEBUG: her stick held but her walk held back, and by what, once a second: a job after her Atla
    // job left her standing, 2026-11-01)
    const bool  stick_held = lx != 0.0f || ly != 0.0f;
    const char *held_by = nullptr;
    // root1 step 5a: the buttons its step reads (its own pad under the swap, ActorFeedPad: retail's R1 for its guard): combat's, as
    // combat took them this tick (a test bot's too); none while a hold stands it (down, a blow, busy, a menu or a picker).
    const std::uint16_t step_was = CurCombat().buttons;
    bool                step_reads = false;

    // Down, the partner lies still until it gets up (StepDown has the revive rule). // coop-party
    if (StepDown() || StepBusy(pad) || hurt) { // coop-party: StepBusy holds it still while it opens a chest
        lx = ly = 0.0f;
        held_by = CurBody().down > 0 ? "down" : hurt ? "hurt" : "busy";
    } else if (menu || picking) { // coop-menus, coop-keypick
        lx = ly = 0.0f;
        held_by = menu ? "menu" : "picking";
    } else if (step_reads = true; CombatInput(combat_pad, pressed)) { // coop: combat (swings, charge, lock-on, aim, items, panel; coop-six: any body's)
        lx = ly = 0.0f;
        held_by = "combat";
    }
    if (COOP_LOCAL_FN(log) static int said = 0; CoopDebug() && stick_held && held_by != nullptr && ++said % 60 == 1) {
        std::fprintf(stderr, "coop-debug: p2 stick held, her walk held by %s (busy %d attacking %d)\n", held_by, (int) CurBody().busy,
                     (int) CurBody().attacking);
    }

    // coop: cameras. coop-wave3: the steer row, the yaw her own copy's camera had as her pad was read. coop-six5 F0b: players 3-6 theirs
    // (their own copy's camera), the floor's axes for a test seat (BodySteerAngle).
    float angle = BodySteerAngle(PartnerCameraAngleH());
    SeatWalkIntoForTest(angle, lx, ly); // coop-six6 test hook (DC_COOP_TEST_SEAT_WALK_INTO)
    ArrivalStickForTest(angle, lx, ly); // coop-v04-doorstuck test hook (DC_COOP_TEST_ARRIVAL_STICK)

    // Test hook (DC_COOP_SEEK): with the stick at rest the partner turns to the nearest monster taking
    // part, walks the last 60 units to it (it does not find a way round walls) and swings once within reach, so a headless run can fight without knowing
    // the floor's layout.
    // DC_COOP_SEEK=passive walks up without swinging, to let the monster land its blows.
    static const char *seek_mode = TestEnv("DC_COOP_SEEK");
    static const bool  seek = seek_mode != nullptr;
    static const bool  passive = seek && std::string(seek_mode) == "passive";
    // DC_COOP_SEEK=wake walks all the way to the nearest monster still asleep, without swinging.
    static const bool  wake = seek && std::string(seek_mode) == "wake";
    // coop-monsterpush: DC_COOP_SEEK=into walks straight at the nearest monster, asleep or awake, and keeps walking into it
    // without swinging (the monster-body walk test).
    static const bool  into = seek && std::string(seek_mode) == "into";

    if (seek && lx == 0.0f && ly == 0.0f && CurBody().down == 0) {
        float best = 1.0e9f;
        float to[4] = {0.0f, 0.0f, 0.0f, 0.0f};

        for (int i = 0; i < 16; i++) {
            float position[4];
            int   state = NowMonstorUnit->monster[i].state;

            if ((into ? state != 1 && state != 2 : state != (wake ? 1 : 2)) || NowMonstorUnit->monster[i].hp <= 0) {
                continue;
            }

            NowMonstorUnit->chara[i][0].GetPosition(position);
            float distance = DistVector(position, CurBody().pos);

            if (distance < best) {
                best = distance;
                to[0] = position[0] - CurBody().pos[0];
                to[2] = position[2] - CurBody().pos[2];
            }
        }

        if (best < 1.0e9f) {
            float length = sqrtf(to[0] * to[0] + to[2] * to[2]);

            if (length > 0.0f) {
                ((CFrameVu1 *) CurBody().chara->frame)->SetRotation(0.0f, atan2f(to[0], to[2]), 0.0f);
            }

            if (best <= 18.0f && !CurBody().attacking && !into) {
                if (!passive && !wake && AttackReady()) {
                    StartAttack();
                }
            } else if (!CurBody().attacking && length > 0.0f && (best < 60.0f || wake || into)) {
                // (its stick as the step reads it: the way to the monster turned back by the yaw it steers by; SeatWalkIntoForTest's turn)
                lx = to[0] / length * cosf(angle) - to[2] / length * sinf(angle);
                ly = to[0] / length * sinf(angle) + to[2] / length * cosf(angle);
            }
        }
    }
    // root1 step 8: locked on, her step walks her as the player locked on (retail's lock-on lines: the stick's own pace, facing the
    // monster, the strafe motions); the run's pace is told only unlocked.
    const bool strafe = CurLock() >= 0;
    int  motion = CurBody().motion;
    bool motion_cut = false; // root1 step 5a: its step cut the motion (driveNoInterpolate)

    // coop-openpos: her opening and her Atla put her on their spot (StartOpening, TakeAtla) and the presentation owns it until it ends, as
    // retail's holds its player (step_disable, no DunMoveChara): held, nothing moves her. DC_COOP_MUTATE=openshove: her step runs on.
    if (PartnerPresenting() && !Mutated("openshove")) {
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
    } else {
        // coop-comboaudio: her leap is a swing's (a leap cut short, a hit or a fall back to P1, lets go of it).
        if (CurCombat().jumping && !CurBody().attacking) {
            CurCombat().jumping = false;
        }
        // root1 step 3 (v0.4 root 1, Jep 12-05: players 2-6 on the game's own routines): the body moves by the game's player's own step
        // (retail's DunPlayerStep, DunBodyStep: its move area) with its actor swapped in, so the stick, goo, freeze, the run and the
        // feather, the turn, the walk motion, the monsters' check, the walls (every other player's body: CoopBodyWalls), the floor,
        // gravity and the fall below the floor are retail's for every player, a mod's change to them every player's. Co-op's holds stand
        // its stick at rest (above); its lock, swing, blow and leap go in as retail's state. It replaced co-op's own copy (its run, its
        // goo, its MoveCheck, KeepApart), whose rows stay the proof.
        sceVu0FVECTOR    place = {CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], 1.0f};
        const float      before = MonsterBodyDepth(CurBody().pos, true);
        dc::game::DunBodyMove move;

        move.pos = place;
        move.velocity = CurBody().velocity;
        move.lx = lx;
        move.ly = ly;
        move.angle = angle;
        // root1 step 5a: and its guard (retail's R1 lines: GuardStage). DC_COOP_MUTATE=body_guard_off (twin): no body guards.
        move.areas = dc::game::kDunStepMove | (Mutated("body_guard_off") ? 0 : dc::game::kDunStepGuard);
        // root1 step 7b: and its hits (retail's BtCheckDamageProc, the hurt's end, its recoil and invincible counts), none while it lies
        // down or its own presentation holds its harm (HurtHeld: the counts stand, as the game's player's under his). It replaced co-op's
        // copy (TakeHits, BeginHurt, StepHurt). DC_COOP_MUTATE=body_hits_off (twin): no body is hit.
        if (CurBody().down == 0 && !HurtHeld() && !Mutated("body_hits_off")) {
            move.areas |= dc::game::kDunStepHits;
        }
        // root1 step 5: and its melee, a retail key's member (RetailKey: its swings, chain, charge and leap, its own action state between
        // ticks), its Cross the step's OK only when its combat let it swing (KeyPress). It replaced co-op's copy (MeleeRule, StartMelee,
        // StepMelee, the melee charge). DC_COOP_MUTATE=body_melee_off (twin): no body's melee area (it never swings).
        const bool key = KeyOwns() && !Mutated("body_melee_off");
        const bool key_press = TakeKeyPress();

        if (key) {
            move.areas |= dc::game::kDunStepMelee;
        }
        // root1 step 8: and its lock-on (retail's Circle, L1's shift, its battle stance, facing the target and the strafe motions), its
        // lock retail's own fields in its step state (ActorLock), not while it lies down or its own view or panel holds its buttons
        // (aiming, the panel open, a Circle they took this tick). It replaced co-op's copy (HerLockCircle, HerLockL1, Strafing,
        // StrafeMotion, CombatFace's turn to the lock). DC_COOP_MUTATE=body_lock_off (twin): no body's lock-on area.
        if (CurBody().down == 0 && !CurCombat().aiming && !CurCombat().panel && !CurCombat().circle_spent && !Mutated("body_lock_off")) {
            move.areas |= dc::game::kDunStepLockon;
        }
        // root1 step 9: and its items (retail's quick-use slot and its Left and Right, Square's drink, eat, throw and feather, its thirst's
        // stand), not while it lies down, its own view or panel holds its buttons, its own presentation holds it, or it sits out the
        // floor's fight zone (its Square refused there, CombatInput). It replaced co-op's copy (BeginDrink/StepDrink, BeginThrow/
        // StepThrowAction, the feather's boost, PartnerSlotItem's Left and Right). DC_COOP_MUTATE=body_items_off (twin): no body's item area.
        if (CurBody().down == 0 && !CurCombat().aiming && !CurCombat().panel && !PartnerPresenting() && !SitsOutFightZone() && !Mutated("body_items_off")) {
            move.areas |= dc::game::kDunStepItems;
        }
        const int lock_was = CurLock();

        move.swinging = CurBody().attacking;
        move.leaping = CurCombat().jumping;
        move.blow[0] = CurCombat().blow[0];
        move.blow[1] = CurCombat().blow[2];
        move.leap_vy = CurCombat().jump_vy;
        move.motion = motion;

        KeyHitsTaken taken; // root1 step 5: what its key's hits took in its step (BodyKeyHits)

        if (ResidentPlayer() == me || CurBody().loaded_chara < 0) { // (no body of its own to swap in: it stands)
            CurBody().velocity[0] = CurBody().velocity[2] = 0.0f;
        } else {
            InputPadState step_pad = combat_pad, step_before = combat_pad;

            step_pad.buttons = step_reads ? CurCombat().buttons : 0;
            step_before.buttons = step_reads ? step_was : 0;
            if (key) { // (root1 step 5: retail's OK held as its Cross is, down only on the press its combat let swing)
                const auto ok = (std::uint16_t) dc::game::PadInput_OK;
                const bool held = (step_pad.buttons & kInputCross) != 0;

                step_pad.buttons = (std::uint16_t) ((step_pad.buttons & ~(ok | kInputCross)) | (held || key_press ? ok : 0));
                step_before.buttons = (std::uint16_t) ((step_before.buttons & ~(ok | kInputCross)) | (key_press ? 0 : (step_pad.buttons & ok)));
            }
            if (CurCombat().square_spent) { // root1 step 9: a Square its co-op took (the send, its key picker, a gate's note) uses no item
                step_pad.buttons = (std::uint16_t) (step_pad.buttons & ~kInputSquare);
                step_before.buttons = (std::uint16_t) (step_before.buttons & ~kInputSquare);
            }
            coop::ActorFeedPad(CurSlot(), step_pad, step_before);
            const int key_chara = CurBody().loaded_chara; // (taken before the swap: inside it, its record holds the game's player's)

            if (ActorSwap swap(CurSlot(), "move"); swap.in()) {
                BodyStepWorldSounds world; // root1 step 7b: its hits' sounds are the world's, from where it stands (its voice its own set's)
                BodyKeyHits         hits(key, key_chara, taken); // root1 step 5: the hits its key sets are its own (tags; counted below)

                const int light = dc::game::ruby_effect_id; // root1 step 6c: her charge's light, retail's (BattleActionPlay_Ruby), told

                // root1 step 9: its items as retail's (BodySlotModels: its slots' items and its hand items' models); its drink never holds
                // the world (CMonUnitHold, CEffectHold: put back, the rule the game's player has with others on his floor,
                // PresentationWorldRuns) and its end never clears this copy's message window (its own messages go by MessageBy).
                const int        hold_units = dc::game::CMonUnitHold, hold_effects = dc::game::CEffectHold;
                const auto       window = std::make_tuple(DngMessMan.message, DngMessMan.timer, DngMessMan.steev_window, DngMessMan.steev_index, DngMessMan.hide_timer);
                const BodyItemSeen item_was = BodyItemLook();

                if ((move.areas & dc::game::kDunStepItems) != 0) {
                    coop::BodySlotModels();
                }
                const std::uint32_t slings = SlingInUse(); // coop-slingaim (test line)
                dc::game::DunBodyStep(move);
                SlingLaunchSay(slings);
                dc::game::CMonUnitHold = hold_units;
                dc::game::CEffectHold = hold_effects;
                if (DngMessMan.message == -1 && std::get<0>(window) != -1) {
                    std::tie(DngMessMan.message, DngMessMan.timer, DngMessMan.steev_window, DngMessMan.steev_index, DngMessMan.hide_timer) = window;
                }
                BodyItemSay(item_was, BodyItemLook());
                if (key_chara == CHARA_RUBY && light != dc::game::ruby_effect_id) {
                    RubyLightSay(CurSlot() + 1, light, dc::game::ruby_effect_id);
                }
                if (move.struck && move.hit_kind >= 2 && move.hit_kind <= 4) {
                    HitTakenSay(move.hit_kind, move.blocked, move.hurt ? move.motion : 0, move.blow[0], move.blow[1]);
                }
            }
        }
        EffectHitsTake(CurSlot(), taken); // root1 design E: its charged blow's shot, landed after its swing
        if (key) { // root1 step 5: its swing is its step's
            if (move.swinging && !CurBody().attacking) {
                SwingStarted();
            }
            if (taken.any && !CurBody().attack_hit) { // (a run's first hit is a blow)
                CurCombat().blows++;
                CurCombat().last_blow_damage = taken.damage;
                if (taken.motion >= 0) {
                    CurCombat().release_blow_motion = taken.motion;
                }
            }
            CurBody().attack_hit = taken.any;
            CurBody().attacking = move.swinging;
            CurCombat().jumping = move.leaping;
        }
        sceVu0CopyVector(CurBody().pos, place);
        CurBody().pos[3] = 1.0f;
        CurCombat().blow[0] = move.blow[0];
        CurCombat().blow[2] = move.blow[1];
        CurCombat().jump_vy = move.leap_vy;
        if (move.struck) { // root1 step 7b: a hit ends its swing, charge and aim (retail's BtCheckDamageProc: action_on 0, the throw's aim)
            CurBody().attacking = false;
            CurCombat().charging = false;
            CurCombat().aiming = false;
        }
        BodyLockSay(lock_was, move.struck && move.unlocked); // root1 step 8: its lock as its step left it (a hit or its Circle let go)
        if (move.behind) {
            PartnerCameraBehind(); // (retail's Circle with nothing to lock: the camera behind the player)
        }
        CurCombat().ground_height = move.ground_height; // coop-comboaudio: BtActStatus.ground_height's, the step's own
        if (move.move_x != 0.0f || move.move_z != 0.0f) {
            CurBody().heading[0] = move.move_x;
            CurBody().heading[1] = 0.0f;
            CurBody().heading[2] = move.move_z;
            sceVu0Normalize(CurBody().heading, CurBody().heading);
        }
        if (!strafe && (lx != 0.0f || ly != 0.0f)) {
            coop::SayBodyRunForTest(coop::BodyPlayerNo(), move.run, "dungeon"); // (coop-onemove's row: the pace retail's step ran by)
        }
        if (move.landed) {
            sceVu0CopyVector(CurBody().ground, CurBody().pos); // v03-cavefall: its last ground (w 1: one is known)
            CurBody().ground[3] = 1.0f;
            partner->SetFootSoundID(move.foot_sound);
        }
        MonsterWalkLog(before, MonsterBodyDepth(CurBody().pos, true), CurBody().velocity); // coop-monsterpush test line
        if (CurBody().down == 0 && !CurBody().attacking && CurBody().busy == 0 && CurBody().key_stage == 0 &&
            !(PartnerAtlaPresenting() && !Mutated("atlagrab"))) { // coop-party: busy; coop-p2hurt; coop-actorswap: her Atla grab
            motion = move.motion; // (root1 step 5a, 8: its guard's and its lock-on's motions are the step's)
            motion_cut = move.cut;
        } else if (key && CurBody().attacking && CurBody().down == 0) { // root1 step 5: its swing's motions are its key's
            motion = move.motion;
            motion_cut = move.cut;
        }
    }

    CombatFace(); // coop: combat

    float dx = CurBody().pos[0] - CharaFrame->position[0];
    float dz = CurBody().pos[2] - CharaFrame->position[2];

    // A test placement (DC_COOP_PLACE) may stand the partner past the leash.
    static const bool placed = TestEnv("DC_COOP_PLACE") != nullptr;

    // coop: cameras, combat
    // The two may go anywhere apart on a floor (Jep); only a fall off the floor brings the partner back.
    // The cameras' twin (pullback) puts the old leash back.
    bool leashed = !placed && CoopMutate("pullback");

    // v03-cavefall (Jep 11-30, same rules for everyone): a body that falls off the floor (below -100) is put back on the last ground it
    // stood on (Partner::ground: where it last landed), not beside player 1, who may be far off. (The Divine Beast Cave's "water" rule
    // that stood here is gone: retail's pos <= -30 test there is its fell-below-the-floor handling, script 5, which normal walking never
    // reaches: the one such spot, floor 12's Xiao-only key passage drop, is walled off for every body as for the game's player.)
    // DC_COOP_MUTATE=fall_beside_player (twin): beside player 1, as before. Test hook DC_COOP_TEST_FALL=<player>:<n>: on that body's
    // nth walk step it is dropped to -150, below the floor.
    if (static const char *fall = TestEnv("DC_COOP_TEST_FALL"); fall != nullptr && coop::TestNamedPlayer(std::atoi(fall)) == coop::BodyPlayerNo() && std::strchr(fall, ':') != nullptr) {
        COOP_LOCAL_FN(test) static int steps = 0;

        if (++steps == std::atoi(std::strchr(fall, ':') + 1)) {
            std::printf("coop: test: P%d dropped below the floor from (%.1f %.1f %.1f), its last ground (%.1f %.1f %.1f)\n", coop::BodyPlayerNo().n(), CurBody().pos[0],
                        CurBody().pos[1], CurBody().pos[2], CurBody().ground[0], CurBody().ground[1], CurBody().ground[2]);
            CurBody().pos[1] = -150.0f;
        }
    }
    const bool fell = CurBody().pos[1] < -100.0f;

    if (fell && CurBody().ground[3] != 0.0f && !Mutated("fall_beside_player")) {
        sceVu0CopyVector(CurBody().pos, CurBody().ground);
        CurBody().pos[3] = 1.0f;
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().attacking = false;
        if (CurBody().down == 0) {
            motion = 0;
        }
        std::printf("coop: P%d fell off the floor: back on its last ground at (%.1f %.1f %.1f)\n", coop::BodyPlayerNo().n(), CurBody().pos[0], CurBody().pos[1],
                    CurBody().pos[2]);
    } else if (fell || (leashed && dx * dx + dz * dz > kLeashDistance * kLeashDistance)) {
        PlaceBesidePlayer();
        CurBody().attacking = false;

        if (CurBody().down == 0) {
            motion = 0;
        }
    }

    frame->SetPosition(CurBody().pos);
    PoseBusy(); // coop-party: an opening chest's pose, as retail's

    if (CurBody().attacking && !KeyOwns()) {
        StepAttack();
    } else if (motion != CurBody().motion) {
        PlayMotion(motion, motion_cut ? 4 : 0); // (root1 step 5a: motionDrive's blend: none on the step's cut, flag 4)
    }

    // root1 step 4: the body's own half of the game's motionDrive (DunPlayerDrive: its special's cooldown, its action gauge's refill and
    // flash) with its actor swapped in, so its gauge is retail's, by its own weapon as retail reads it (NowWeaponHave: its attachments
    // counted), its goo and stamina, its swings. It replaced co-op's copy (StepGauge), whose rows stay the proof. DC_COOP_MUTATE=
    // body_drive_off (twin): no body's gauge fills.
    // root1 step 7a: its ailments' clock, poison's bite (on its own clock: ActorPoisonClock) and its healing weapon's life too, the lines
    // co-op's StepThirst copied (deleted); its own presentation holds the ailments' step (HurtHeld). A bite that leaves it no life lays it
    // down, as poison ends the game's player.
    if (ResidentPlayer() != me && CurBody().loaded_chara >= 0 && !Mutated("body_drive_off")) {
        const bool held = HurtHeld();

        if (ActorSwap swap(CurSlot(), "drive"); swap.in()) {
            dc::game::DunPlayerDrive(held);
            // root1 step 9: and its thirst, retail's (StatusThirstStep: its water drains unless its step's stick stood at rest, an empty
            // gauge's bite), not while it lies down or its presentation holds it. It replaced co-op's StepThirst drain. DC_COOP_MUTATE=
            // thirst (twin): no body's thirst.
            if (!held && CurBody().down == 0 && !Mutated("thirst")) {
                const int life = UserStatus->hp[UserStatus->cur_chara];

                dc::game::StatusThirstStep(UserStatus);
                if (UserStatus->hp[UserStatus->cur_chara] < life || (UserStatus->life_step[UserStatus->cur_chara] < 0 && UserStatus->next_hp[UserStatus->cur_chara] < life)) {
                    ThirstBiteSay();
                }
            }
        }
        if (Life() <= 0 && CurBody().down == 0) {
            PartnerFalls("poison");
        }
    }

    // root1 step 7b: a hit that leaves it no life lays it down, as retail's fall lines lay the game's player (its life aimed at, its
    // invincible count out, not mid-flinch); the step's own fall lines are the frame's.
    if (CurBody().down == 0 && CurBody().loaded_chara >= 0 && LifeAimed() <= 0 && BodyAct().invincible_frames == 0 && BodyAct().action_on != 5) {
        PartnerFalls("a blow");
    }
    if (CurBody().down == 0) {
        PickUp(); // coop-party (coop-six G1: any body's, into its own bag and purse)
        PartnerStealArrives(); // coop-stealback (coop-six6: any body's, its own steals)
        if (partner_body || !Mutated("trap_two_only")) {
            PartnerTrapCircle(); // coop: gaps2 (coop-six6: players 3-6's bodies spring a ready circle as hers; DC_COOP_MUTATE=trap_two_only, twin: hers alone)
        }
    }

    // coop: gaps2
    // The rooms the partner walks into show on the mini-map, as the player's do (DunMoveChara's
    // checkMask, there every fifth tick; here every tick, so no count to keep in step). Both copies.
    // Only inside the floor's 20 by 20 cells, which checkMask does not check.
    int cell_x = (int) ((80.0f + CurBody().pos[0]) / 160.0f);
    int cell_z = (int) ((80.0f + CurBody().pos[2]) / 160.0f);

    if (!Mutated("minimap") && CurBody().pos[0] > -80.0f && CurBody().pos[2] > -80.0f && cell_x < 20 && cell_z < 20) {
        NowDngMap->checkMask(CurBody().pos[0], CurBody().pos[2]);
    }
    PropellerHum(); // coop-osmondhum: its Osmond's propeller, as the game's player's play step hums his (coop_audio.cpp)
}

// With DC_COOP_DEBUG set, once a second: where the two stand, the partner's life, and each monster
// taking part with its life, distances and whom it goes after.
void DebugLog() {
    static const bool enabled = CoopDebug();
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (!enabled) {
        return;
    }

    // coop: gaps2
    // How far the awake monsters have come into the partner's body (retail's 6 units plus the
    // monster's body radius, flat, which the monsters keep from the player), the deepest since the
    // copy started, for the monster-body test.
    COOP_LOCAL_FN(log) static float deepest = 0.0f;
    COOP_LOCAL_FN(log) static int   deep_ticks = 0;
    // (coop-warmreset, WS7: put back at each warm-pair job as a fresh copy has it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(wait, 0);
    COOP_TEST_TRACE_RESET(deepest, 0.0f);
    COOP_TEST_TRACE_RESET(deep_ticks, 0);

    for (int i = 0; i < 16 && CurBody().down == 0; i++) {
        const MONSTOR &monster = NowMonstorUnit->monster[i];
        float          position[4];

        if (monster.state != 2 || monster.hp <= 0) {
            continue;
        }

        NowMonstorUnit->chara[i][0].GetPosition(position);
        float dx = position[0] - CurBody().pos[0];
        float dz = position[2] - CurBody().pos[2];
        float into = 6.0f + monster.body_radius - sqrtf(dx * dx + dz * dz);

        if (into > 2.0f && position[1] < 18.0f + CurBody().pos[1]) {
            deep_ticks++;
        }

        deepest = std::max(deepest, into);
    }

    if (static const bool each = TestEnvOn("DC_COOP_TEST_PROBE_EACH"); each) {
        TargetOpcodeCheck(); // (tests: the target probe every tick, coop_target.cpp)
    }
    if (--wait > 0) {
        return;
    }

    wait = 60;
    std::printf("coop-debug: monsters into p2 deepest %.1f, ticks over 2 %d\n", deepest, deep_ticks);

    TargetOpcodeCheck(); // coop: gaps2 (the monster-script test)

    // coop: gaps2 (the Atla test): each Atla on the floor, how far from the player, and how many of its
    // collision polygons GatherPolys picks up standing on it (with them less without them).
    for (int i = 0; i < NowDngMap->atra_num; i++) {
        if (NowDngMap->atra[i].used == 0) {
            continue;
        }

        CCPoly *polys;
        float   at[4];

        sceVu0CopyVector(at, NowDngMap->atra[i].pos);
        at[1] += 10.0f;
        g_skip_atla = true;
        int without = GatherPolys(at, &polys);
        g_skip_atla = false;
        int with = GatherPolys(at, &polys);
        std::printf("coop-debug: atla %d %.0f from p1, its polys gathered %d\n", i, DistVector(NowDngMap->atra[i].pos, CharaMain.pos),
                    with - without);
    }

    // coop: gaps2 (the minimap test): the mini-map cells the two stand in and whether each shows.
    int p1_cell = (int) ((80.0f + CharaMain.pos[0]) / 160.0f) + 20 * (int) ((80.0f + CharaMain.pos[2]) / 160.0f);
    int p2_cell = (int) ((80.0f + CurBody().pos[0]) / 160.0f) + 20 * (int) ((80.0f + CurBody().pos[2]) / 160.0f);

    if (p1_cell >= 0 && p1_cell < 400 && p2_cell >= 0 && p2_cell < 400) {
        std::printf("coop-debug: map p1 cell %d seen %d, p2 cell %d seen %d\n", p1_cell, NowDngMap->mask[p1_cell], p2_cell,
                    NowDngMap->mask[p2_cell]);
    }
    std::printf("coop-debug: p1 (%.0f %.0f %.0f) p%d (%.0f %.0f %.0f) p%d life %d/%d down %d\n", CharaMain.pos[0], CharaMain.pos[1],
                CharaMain.pos[2], TestJoinerPlayer(), CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], TestJoinerPlayer(), Life(), MaxLife(), CurBody().down); // (coop-seat3r2: the joiner by its number)

    // coop-party: where the partner's cloth (Goro's cape) hangs, for the party tests.
    for (int i = 0; CurBody().chara != nullptr && CurBody().chara->cloth != nullptr && i < 8 && CurBody().chara->cloth[i] != nullptr; i++) {
        CCloth      *cloth = CurBody().chara->cloth[i];
        const float *corner = cloth->point[0][0];

        std::printf("coop-debug: p2 cloth %d '%s' (found %d) at (%.0f %.0f %.0f), %.0f from p2\n", i, cloth->material.texture,
                    TexManager.GetTextureHandle(cloth->material.texture, -1) >= 0, corner[0], corner[1], corner[2],
                    DistVector((float *) corner, CurBody().pos));
    }

    for (int i = 0; i < 16; i++) {
        MONSTOR &monster = NowMonstorUnit->monster[i];
        float    position[4];

        if (monster.state != 2 && monster.state != 1) {
            continue;
        }

        NowMonstorUnit->chara[i][0].GetPosition(position);
        std::printf("coop-debug:   monster %d %s hp %d/%d wakes at %.0f to p1 %.0f to p2 %.0f target p%d\n", i,
                    monster.state == 2 ? "awake" : "asleep", monster.hp, monster.max_hp, monster.clip_distance,
                    DistVector(position, CharaMain.pos), DistVector(position, CurBody().pos), CoopMonsterTarget(i) + 1);
    }
}

// coop: gaps2
// An event script (a Gate Key door, a back-floor door, a boss's arena, a fall) may move the player
// while the partner is hidden; nothing brought the partner along, so it came back where it stood,
// behind the door or outside the arena (with a camera each there is no leash). When an event ends
// with the player more than kEventFollow from where it began, the partner is put beside the player:
// at its right hand, else its left, behind or before it, the first the player could walk to.
// DC_COOP_WARP_AT=N (test hook): on the Nth tick of play, an event's worth of moving: the player is
// put in the farthest room cell of the floor within 200 units, as a script would. DC_COOP_MUTATE=follow
// leaves the partner where it was, for the test's twin.
constexpr float kEventFollow = 40.0f;

void WarpForTest() {
    static const char *warp_at = TestEnv("DC_COOP_WARP_AT");
    COOP_LOCAL_FN(test) static int         ticks = 0;

    if (warp_at == nullptr || !CoopPlainPlay() || ++ticks != std::atoi(warp_at)) {
        return;
    }

    float best = 0.0f;
    float to[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    for (int i = 0; i < 400; i++) {
        if (NowDngMap->cells[i].parts_no == MAP_PARTS_NONE) {
            continue;
        }

        float cell[4] = {160.0f * (i % 20), CharaMain.pos[1], 160.0f * (i / 20), 1.0f};
        float distance = DistVector(cell, CharaMain.pos);

        if (distance > best && distance <= 200.0f) {
            best = distance;
            sceVu0CopyVector(to, cell);
        }
    }

    if (best <= 0.0f) {
        std::printf("coop: warp test found no cell\n");
        return;
    }

    ResidentOwn().event_held = true;
    sceVu0CopyVector(ResidentOwn().event_from, CharaMain.pos);
    CharaMain.SetPosition(to);
    sceVu0CopyVector(CharaMain.pos, to);
    std::printf("coop: warp test moves p1 %.0f to (%.0f %.0f %.0f)\n", best, to[0], to[1], to[2]);
}

// coop: minimap2
// DC_COOP_CRYSTAL_AT=N (test hook): on the Nth tick of play the magic crystal is taken, as its small
// chest gives it (BtEquipMasuisyou), on both copies at the same tick.
void CrystalForTest() {
    static const char *crystal_at = TestEnv("DC_COOP_CRYSTAL_AT");
    COOP_LOCAL_FN(test) static int         ticks = 0;

    if (crystal_at == nullptr || !CoopPlainPlay() || ++ticks != std::atoi(crystal_at)) {
        return;
    }

    BtEquipMasuisyou = 1;
    std::printf("coop: crystal test takes the magic crystal\n");
}

// coop-hudicon: DC_COOP_STAMINA_AT=N (test hook): on the Nth tick of play the partner's member drinks a Stamina Drink
// (PartnerSetAilment, as its own use does), on both copies at the same tick. Before it, on its 60th tick, the partner is
// put 30 units to the player's right (PlaceBesidePlayer's side), clear of his body in his camera's view. Logged on stdout,
// the stream the frame series' lines are on, so a test can tell which frames came before the drink.
// coop-fx51e (Jep, 2026-11-04: rows start on a fixture at their moment): DC_COOP_STAMINA_AT=loaded:N counts its ticks from
// the state fixture's load (DC_STATE_LOAD_AT, the same link tick on both copies) instead of from play: she is put at his
// right on the first tick after the load, the frame series is marked there (DC_COOP_TEST_SHOT_SERIES_MARK), and she drinks
// on the Nth.
void StaminaForTest() {
    static const char *stamina_at = TestEnv("DC_COOP_STAMINA_AT");
    static const bool  on_load = stamina_at != nullptr && std::strncmp(stamina_at, "loaded:", 7) == 0;
    static const int   drink_at = stamina_at == nullptr ? -1 : std::atoi(on_load ? stamina_at + 7 : stamina_at);
    COOP_LOCAL_FN(test) static int         ticks = 0;

    // (Not CurBody().visible: the tick clears it before this runs and draws set it again.)
    if (stamina_at == nullptr || !CoopPlainPlay() || CurBody().loaded_chara < 0 || CurBody().chara == nullptr) {
        return;
    }
    if (on_load && NetplayStateLoadPending()) {
        return;
    }

    ticks++;

    if (ticks == (on_load ? 1 : 60)) {
        sceVu0FVECTOR rotation;

        CharaMain.GetRotation(rotation);
        CurBody().pos[0] = CharaMain.pos[0] - 30.0f * cosf(rotation[1]);
        CurBody().pos[1] = CharaMain.pos[1];
        CurBody().pos[2] = CharaMain.pos[2] + 30.0f * sinf(rotation[1]);
        CurBody().pos[3] = 1.0f;
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->SetPosition(CurBody().pos);
        std::printf("coop: stamina test puts the partner at the player's right at (%.0f %.0f %.0f)\n", CurBody().pos[0], CurBody().pos[1],
                    CurBody().pos[2]);
        if (on_load) {
            NetplayTestSeriesMark();
        }
    }

    if (ticks != drink_at) {
        return;
    }

    PartnerSetAilment(AILMENT_STAMINA);
    std::printf("coop: stamina test gives partner %d stamina (ailments %#x)\n", CurBody().loaded_chara,
                (unsigned) UserStatus->ailments[CurBody().loaded_chara]);

    // coop-statusicons: DC_COOP_PLAYER_POISON=1 poisons the player's member on the same tick (BtSetStatusErr, as a
    // monster's bite does), so each bar has its own ailment.
    if (TestEnv("DC_COOP_PLAYER_POISON") != nullptr) {
        BtSetStatusErr(AILMENT_POISON);
        std::printf("coop: stamina test poisons player %d (ailments %#x)\n", (int) UserStatus->cur_chara,
                    (unsigned) UserStatus->ailments[UserStatus->cur_chara]);
    }
    std::fflush(stdout);
}
