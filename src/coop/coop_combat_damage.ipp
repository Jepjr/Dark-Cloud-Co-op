// coop_combat.cpp's part: charge, weapons, damage and ailments. Included by coop_combat.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// Launches a shot from the partner's hand, as BattleActionPlay_Jinn launches the player's at five
// units a tick: the way the partner aims under R2, at the locked monster, or the way it faces.
void Shoot() {
    float yaw = Yaw();

    for (int i = 0; i < kShots; i++) {
        Shot &shot = CurBody().shots[i];

        if (shot.life > 0) {
            continue;
        }

        float at[4];

        shot.pos[0] = CurBody().pos[0] + 4.0f * sinf(yaw);
        shot.pos[1] = CurBody().pos[1] + 10.0f;
        shot.pos[2] = CurBody().pos[2] + 4.0f * cosf(yaw);
        shot.pos[3] = 1.0f;

        // coop-p2eyehand (rc4 known issue: her first-person shot left from above her feet): in her view it starts where retail's
        // aimed shot does, her view's hand.
        float      retail[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        const bool has_eye_start = EyeShotStart(retail);
        const bool eye_start = has_eye_start;

        if (eye_start) {
            sceVu0CopyVector(shot.pos, retail);
        }
        if (has_eye_start || TestEnvOn("DC_COOP_TEST_P2_EYE")) { // (x-p2-eye: the start against retail's aimed start)
            std::fprintf(stderr, "coop: test: p%d shot starts at (%.2f %.2f %.2f), retail's aimed start (%.2f %.2f %.2f), her feet (%.2f %.2f %.2f), %s, link tick %lld\n", CurSlot() + 1,
                         shot.pos[0], shot.pos[1], shot.pos[2], retail[0], retail[1], retail[2], CurBody().pos[0], CurBody().pos[1], CurBody().pos[2],
                         eye_start ? "her view's hand" : "her body", (long long) NetplayLinkTick());
        }

        if (CurCombat().aiming) {
            float flat = cosf(CurCombat().aim_pitch);
            // coop-p2eyehand: Xiao's shot from her view flies at retail's aimed 3.5 a tick (setShotVector(.., 3.5, H, V)), not the
            // thrown 5.
            float speed = eye_start && CurBody().loaded_chara == CHARA_XIAO ? 3.5f : kShotSpeed;

            shot.vector[0] = speed * flat * sinf(CurCombat().aim_yaw);
            shot.vector[1] = speed * sinf(CurCombat().aim_pitch);
            shot.vector[2] = speed * flat * cosf(CurCombat().aim_yaw);
        } else if (LockPoint(at)) {
            float to[4] = {at[0] - shot.pos[0], at[1] - shot.pos[1], at[2] - shot.pos[2], 1.0f};

            sceVu0Normalize(to, to);
            shot.vector[0] = kShotSpeed * to[0];
            shot.vector[1] = kShotSpeed * to[1];
            shot.vector[2] = kShotSpeed * to[2];
        } else {
            shot.vector[0] = kShotSpeed * sinf(yaw);
            shot.vector[1] = 0.0f;
            shot.vector[2] = kShotSpeed * cosf(yaw);
        }

        // Osmond's gun fires at OzumondShot's ten units a tick.
        if (CurBody().loaded_chara == CHARA_OSMOND) {
            for (int axis = 0; axis < 3; axis++) {
                shot.vector[axis] *= 2.0f;
            }
        }

        shot.vector[3] = 0.0f;

        // Osmond's gun flashes at the muzzle as each bullet goes.
        if (CurBody().loaded_chara == CHARA_OSMOND) {
            float direction[3] = {shot.vector[0] / (2.0f * kShotSpeed), shot.vector[1] / (2.0f * kShotSpeed),
                                  shot.vector[2] / (2.0f * kShotSpeed)};

            ShootFlash(shot.pos, direction);
        }

        // Ruby's is her ring magic, from an effect of the partner's own; the plain shot only if it
        // cannot load.
        if (CurBody().loaded_chara == CHARA_RUBY) {
            float direction[3] = {shot.vector[0] / kShotSpeed, shot.vector[1] / kShotSpeed, shot.vector[2] / kShotSpeed};

            if (ShootRing(shot.pos, direction)) {
                CoopPartnerSound(SE_THROW, shot.pos, kCoopSoundThrow);
                return;
            }
        }

        shot.damage = Damage();
        shot.life = kShotLife;
        CurCombat().shot_scale[i] = CurCombat().scale;
        CoopPartnerSound(SE_THROW, shot.pos, kCoopSoundThrow);
        return;
    }
}

// Plays the attack's stages through and makes its one blow on the last stage, two fifths of the way
// in: a hit in front of the partner for a weapon in hand, a shot for Xiao's, Ruby's and Osmond's. The
// hit's owner is -1, as an item's: no member's weapon wears or levels from it. Cross held past a
// stage's end charges (StepCharge) before the next stage, or before a second, charged blow.
void StepAttack() {

    if (!CurCombat().cross_down) {
        CurCombat().held = false;
    }

    if (CurCombat().charging) {
        StepCharge();
        return;
    }

    CCharacter        *partner = CurBody().chara;
    // coop-p2eyehand: in her first-person view Xiao's and Ruby's shot runs on the view's hand, as retail's aimed shot does
    // (BattleActionPlay_Jinn(&CharaHand, 1), BattleActionPlay_Ruby(&CharaHand, 1)): the hand's motion clock times the stages and the
    // shot goes at retail's aimed moment on it (Xiao's motion 13 past 21, Ruby's motion 11 past 128), not 0.4 of the body's.
    CCharacter        *clock = EyeHandClock() ? CurBody().hand : partner;
    const MOTION_INFO &info = clock->motion_type.motion_info[CurBody().attack_motion];
    float              time = clock->motion_type.state.time;
    float              length = (float) (info.end - info.start);
    int                chara = CurBody().loaded_chara;
    int                next = CurBody().attack_stage + 1;
    bool               last = next >= 2 || kTapMotions[chara][next] < 0 || !HasMotion(kTapMotions[chara][next]);
    const float        blow_at = clock != partner ? (chara == CHARA_XIAO ? 21.0f : 128.0f) : info.start + 0.4f * length;

    CurBody().attack_ticks++;

    if (last && !CurBody().attack_hit && (time >= blow_at || CurBody().attack_ticks >= kAttackTicks / 2)) {
        if (clock != partner || TestEnvOn("DC_COOP_TEST_P2_EYE")) {
            std::fprintf(stderr, "coop: test: p%d shot released at link tick %lld, attack tick %d, %s clock motion %d time %.2f (%d-%d)\n", CurSlot() + 1,
                         (long long) NetplayLinkTick(), CurBody().attack_ticks, clock != partner ? "her view's hand" : "her body",
                         CurBody().attack_motion, time, (int) info.start, (int) info.end);
        }
        CurBody().attack_hit = true;
        CurCombat().blows++;
        CurCombat().last_blow_damage = Damage();

        if (Ranged(chara)) {
            // The weapon wears with each shot, as the player's does (BattleActionPlay_Jinn, _Ruby,
            // _Ozumond: SwordDmgCheck1 1.0, 0.8, 0.5).
            PartnerWeaponWear(chara == CHARA_XIAO ? 1.0f : chara == CHARA_RUBY ? 0.8f : 0.5f, 0);
            Shoot();
            std::printf("coop: attack %d shot, %d damage\n", CurBody().swings, Damage());
        } else {
            float         reach = CurCombat().scale > 1.0f ? 1.5f : 1.0f;
            sceVu0FVECTOR rotation;
            sceVu0FVECTOR at;

            partner->frame->GetRotation(rotation);
            at[0] = CurBody().pos[0] + 9.0f * reach * sinf(rotation[1]);
            at[1] = CurBody().pos[1] + 8.0f;
            at[2] = CurBody().pos[2] + 9.0f * reach * cosf(rotation[1]);
            at[3] = 1.0f;

            int hit = NowColData->Set(at, Damage(), 1, 7.0f * reach, 0.0f, 2, 2, 0, 0);

            MarkHit(hit, HitKind::Melee);

            NowColData->SetKickBack(CurBody().pos, 1.5f * CurCombat().scale, 0.3f, 2);
            std::printf("coop: attack %d hit record %d, %d damage\n", CurBody().swings, hit, Damage());
        }
    }

    if (time >= info.end - 1.0f || CurBody().attack_ticks >= kAttackTicks) {
        if (CurCombat().held && !CurCombat().charged_blow && CurBody().attack_stage == 0) {
            StartCharge();
            return;
        }

        if (!last && CurBody().attack_ticks < kAttackTicks) {
            StartStage(next);
            return;
        }

        CurBody().attacking = false;
        CurCombat().charged_blow = false;
        CurCombat().scale = 1.0f;
        PlayMotion(0, 0);
    }
}

void StepShots() {
    CheckFloor();
    StepChargeLight(); // v03pt-b
    SparkleTick(coop::BodyPlayerNo()); // v03pt-fx2: its swap sparkle's ticks (drawn in its draw)
    StepThrows();
    StepKills();

    for (Shot &shot : CurBody().shots) {
        if (shot.life <= 0) {
            continue;
        }

        sceVu0FVECTOR         hit_position;
        SHOT_COLLISION_RESULT struck = checkCollision(hit_position, shot.pos, shot.vector, 2, 2.0f);

        if (CoopDebug() && struck != SHOT_COLLISION_NONE) {
            std::printf("coop-debug: shot struck %d at (%.0f %.0f %.0f)\n", (int) struck, hit_position[0], hit_position[1], hit_position[2]);
        }

        if (struck == SHOT_COLLISION_NONE) {
            shot.pos[0] += shot.vector[0];
            shot.pos[1] += shot.vector[1];
            shot.pos[2] += shot.vector[2];
            shot.life--;
        } else {
            MarkHit(NowColData->Set(shot.pos, shot.damage, 1, 3.0f, 0.0f, 2, 2, 0, 0), HitKind::Shot);
            shot.life = 0;

            if (CurBody().loaded_chara == CHARA_OSMOND) {
                OzumondShotEffect.Set(hit_position);
            }

            if (struck == SHOT_COLLISION_MONSTER) {
                CoopPartnerSound(SE_MONSTER_HIT, shot.pos, kCoopSoundHit);
                CurCombat().shots_hit++;
                std::printf("coop: P%d shot hit a monster for %d\n", CurSlot() + 1, shot.damage);
            }
        }

        // (coop-loghitch: each 30 ticks of its life and its end, not a tick's line; the first-person rows read its whole flight)
        static const bool each = TestEnvOn("DC_COOP_TEST_P2_EYE");

        if (CoopDebug() && (shot.life % 30 == 0 || each)) {
            std::printf("coop-debug: shot (%.0f %.0f %.0f) life %d\n", shot.pos[0], shot.pos[1], shot.pos[2], shot.life);
        }
    }
}

// coop-p12sweep3 (Jep's round 1 report: "when P2 gets hit, P1's controller vibrates"; the class "the other player is player 2's"): a body's blows
// and ailments are its own player's. Every body's step ran these with player 2's use prompt (UsePromptOpen(2): a player 3-6 in its own chest or
// gate question took blows, and player 2's question spared every body) and shook the pair partner's motors (PartnerPlayer() + 1: player 3's
// blow shook player 2's controller). Now the body's own player (BodyPlayer). DC_COOP_MUTATE=hit_body_two (twin): player 2's and the pair
// partner's, as before.
static int HitPromptPlayer() {
    return Mutated("hit_body_two") ? 2 : coop::BodyPlayerNo().n();
}

bool HurtHeld() {
    return (PartnerPresenting() || (UsePromptOpen(coop::PlayerFromWire(HitPromptPlayer())) && !Mutated("prompt_runs"))) && !Mutated("openhurt");
}

// root1 step 7b (v0.4 root 1: players 2-6 on the game's own routines): a hit retail's BtCheckDamageProc took, for whoever's step ran it
// (a body's under its swap, DunBodyStep's hits area; the game's player's in his own): said for the tests, a block counted. Co-op's own copy
// of it (TakeHits, BeginHurt, StepHurt, RecoilTicks: its damage, guard, recoil, ailments, knock-back and hurt motions) is gone.
bool BodyHurt() {
    return BodyAct().action_on == 4 || BodyAct().action_on == 5;
}

void HitTakenSay(int kind, bool blocked, int hurt_motion, float blow_x, float blow_z) {
    const int                slot = ActorSwapped();
    const int player = ResidentPlayer(); // (the swapped player inside a swap: ActorSwapIn's resident)

    if (slot > 0) { // (retail's GamePad.SetVibration under the swap: the body's player's motors, CoopRumbleNote)
        std::fprintf(stderr, "coop-rumble: a blow (kind %d) on player %d's body shakes player %d's motors at link tick %lld\n", kind, player,
                     coop::SoundOwnerPlayer(), (long long) NetplayLinkTick());
    }
    if (!blocked && hurt_motion != 0) {
        std::fprintf(stderr, "coop-p2hurt: P%d hurt motion %d (hit kind %d), knock-back (%.2f %.2f)\n", player, hurt_motion, kind, blow_x, blow_z);
    }
    if (blocked && slot > 0) {
        g_combats[slot].blocks++;
    }
    if (blocked && (kind == 2 || kind == 4)) {
        std::fprintf(stderr, "coop-p2hurt2: player %d blocked a heavy hit (kind %d)\n", player, kind);
    } else if (blocked) {
        std::printf("coop: player %d blocked a blow\n", player);
    } else if (kind >= 2 && kind <= 4) {
        std::fprintf(stderr, "coop-p2hurt: player %d hit (kind %d) at link tick %lld\n", player, kind, (long long) NetplayLinkTick());
    }
}

// coop-residenteye (the wide soak's gate seed 53, the scope lint's "resident's body read in its own scope" on player 2's copy at the hand-over's
// tick): player 2 looked in first person as player 1 took the gate, and so became the game's player of their group. Its own record, which no
// step keeps from there, still said it looked: the floor's draw and the look's rule read its body by it, and the view would come up by itself
// once player 1 was back. What a body does ends as its role changes hands, in its own scope: at every swap of the floor's roles
// (FloorRolesSwap: a group's hand-over, a story's Toan, a floor merge) and as a copy stays on a floor alone, apart (StayOnFloorNow). The same
// five a change of member ends (the combat step).
// DC_COOP_MUTATE=handover_acts_kept (twin): kept, as before.
void BodyActsEnd() {
    if (Mutated("handover_acts_kept")) {
        return;
    }
    CurCombat().charging = false;
    CurCombat().aiming = false;
    CurCombat().panel = false;
    CurCombat().scale = 1.0f;
    CurCombat().charged_blow = false;
}

void PartnerFalls(const char *why) {
    SetLife(0); // (coop-downrevive: a fall is no life, whoever calls it: a life above 0 while down is a revive)
    CurBody().down = kDownTicks;
    CurBody().attacking = false;
    CurCombat().charging = false;
    CurCombat().aiming = false;
    CurCombat().panel = false;
    if (!Mutated("down_lock")) { // coop-downmenu: her lock goes as she falls (StepHerLock keeps it gone while she lies there)
        ReleaseLock("let go: she is down");
    }
    // Played once and held on its last frame (motion_flags 2) until the partner gets up.
    PlayMotion(kDownMotion, 2);

    // coop-joinfix (Jep's 2026-10-29 playtest, parked 4: revived after poison she was still poisoned, kept dying and took
    // damage lying down): her ailments end as she falls, as retail's player's do at his knockout (gameloop's GAME_TASK_DEAD
    // entry clears ailments and ailment_frames). DC_COOP_MUTATE=fall_keeps_ailments (twin): kept, as before.
    const int chara = CurBody().loaded_chara;
    unsigned  was = 0;

    if (chara >= 0 && chara < 6 && !Mutated("fall_keeps_ailments")) {
        was = (unsigned) UserStatus->ailments[chara];
        UserStatus->ailments[chara] = 0;
        UserStatus->ailment_frames[chara] = 0;
    }
    std::fprintf(stderr, "coop: P%d is down (%s), life %d/%d, ailments %#x cleared\n", coop::BodyPlayerNo().n(), why, Life(), MaxLife(), was); // (coop-six6: the body's player)
}

namespace {

// Whenever pad 2 takes up a member: the stats its play reads, all of them that member's own (for the
// headless check that P2 never plays on the controlled character's).
void LogStats() {
    int                chara = CurBody().loaded_chara;
    const WEAPON_HAVE *weapon = EquippedWeapon(chara);

    std::printf("coop: P2 stats chara %d (%s): life %d/%d, defence %d, attack %d, weapon %d (attack %d magic %d element %d), skill %d; "
                "player chara %d life %d/%d defence %d\n",
                chara, OwnLife(chara) ? "joined" : "stand-in", Life(), MaxLife(), (int) UserStatus->defense[chara], BaseAttack(chara),
                weapon != nullptr ? weapon->item_no : StarterWeapon(chara), weapon != nullptr ? weapon->attack : -1,
                weapon != nullptr ? weapon->magic : -1, weapon != nullptr ? weapon->best_elem : -1, (int) UserStatus->skill_owned[chara],
                (int) UserStatus->cur_chara, UserStatus->hp[(int) UserStatus->cur_chara], UserStatus->max_hp[(int) UserStatus->cur_chara],
                (int) UserStatus->defense[(int) UserStatus->cur_chara]);
}

} // namespace

// coop: gaps2
bool SitsOutFightZone() {
    int zone = UserStatus->res_limit_zone_current;

    // coop-pt1111k/n: the sit-out of a player not on the floor's member, one switch, off by Jep's 11-11 decision (ZoneNonHoldersSitOut): the same rule as player 1's (ZoneSitsOut).
    // (coop-six6, v0.3 b: the body in scope's member, so players 3-6 sit out by their own, test_six6's zone row; R3 S6b: ZoneSitsOutBody,
    // where ZoneSitsOut(1) spelled it)
    return zone >= RES_LIMIT_ZONE_TOAN && zone <= RES_LIMIT_ZONE_OSMOND && ZoneSitsOutBody() && !Mutated("fightzone");
}

// root1 step 5a (v0.4 root 1: players 2-6 on the game's own routines): the body's guard is the game's player's own R1 lines
// (DunPlayerStep's guard area, run for it under its swap in its walk: DunBodyStep), so raising, holding, its slow walk (motion 33
// at 0.4, held alone: none while it rises or drops) and lowering are retail's for every player. It replaced co-op's copy
// (StepGuard, GuardMotion: a walk at 0.4 in every stage, the guard's pose sliding), whose rows stay the proof.
int GuardStage() {
    const dc::game::BT_ACT_STATUS &act = coop::ActorAct(CurSlot());

    return act.action_on == 6 ? (int) act.action_no : 0;
}

void GuardDrop() {
    dc::game::BT_ACT_STATUS &act = coop::ActorAct(CurSlot());

    if (act.action_on == 6) {
        act.action_on = 0;
        act.guard_mode = 0;
    }
}

// coop-p2actions: her first-person view is on (every copy alike), and where it looks from: retail's EyeCamera, the eye at her
// feet plus her member's height (CharaHeight's table) less 1.5, looking 10 along the view's two angles.
bool PartnerFirstPerson() {
    return CurCombat().aiming && CurBody().visible && CurBody().down == 0 && !Mutated("p2_aim_hold");
}

// coop-p2eyehand: the same, for the simulation's own reads in her step (her hand, her shot): CurBody().visible is this tick's
// draw mark, cleared at the step's start and set after her body's step, so her combat (before it) would read her view off.
static bool PartnerEyeStep() {
    return CurCombat().aiming && CurBodyLoaded() && CurBody().down == 0 && !Mutated("p2_aim_hold");
}

// Retail's CharaHeight, for her member.
static float PartnerHeight() {
    constexpr float kHeight[6] = {16.0f, 14.0f, 16.0f, 16.0f, 18.0f, 15.0f};
    const int       chara = CurBody().loaded_chara;

    return chara >= 0 && chara < 6 ? kHeight[chara] : 16.0f;
}

void PartnerEyeView(float *eye, float *ref) {
    const float flat = cosf(CurCombat().aim_pitch);

    eye[0] = CurBody().pos[0];
    eye[1] = CurBody().pos[1] + PartnerHeight() - 1.5f;
    eye[2] = CurBody().pos[2];
    eye[3] = 1.0f;
    ref[0] = eye[0] + 10.0f * flat * sinf(CurCombat().aim_yaw);
    ref[1] = eye[1] + 10.0f * sinf(CurCombat().aim_pitch);
    ref[2] = eye[2] + 10.0f * flat * cosf(CurCombat().aim_yaw);
    ref[3] = 1.0f;
}

// coop-p2eyehand: her weapon hung from her view's hand's "pati1" (hold) or back in her body's "weapon" frame, as retail's
// EquipReAttach(NowWeapon, 1 / 0); held_out says which. PartnerHandStep's, and a state set's apply (PartnerSnapshotApplied) puts
// the sender's back with it. False when there is no weapon or frame to hang it from.
bool PartnerWeaponHold(bool hold) {
    CCharacter *weapon = CurBody().weapon;

    if (weapon == nullptr || weapon->frame == nullptr || (hold && (CurBody().hand == nullptr || CurBody().hand->frame == nullptr)) ||
        CurBodyObject() == nullptr || CurBody().chara->frame == nullptr) {
        return false;
    }

    CFrame *holder = hold ? CurBody().hand->frame->SearchFrame((char *) "pati1") : CurBody().chara->frame->SearchFrame((char *) "weapon");

    if (holder == nullptr) {
        return false;
    }
    weapon->SetPosition(0.0f, 0.0f, 0.0f);
    weapon->SetRotation(0.0f, 0.0f, 0.0f);
    weapon->frame->SetReference(holder);
    weapon->motion_no = 0;
    weapon->motion_flags = 0;
    weapon->motion_speed = -1.0f;
    CurBody().held_out = hold;
    std::fprintf(stderr, "coop: P%d %s at link tick %lld\n", CurSlot() + 1, hold ? "holds her weapon out in her view's hand" : "has her weapon back in her body's hand",
                 (long long) NetplayLinkTick());
    return true;
}

// coop-p2eyehand: her first-person view's hand, stepped as DunMoveChara steps the player's CharaHand while CharaMainHandViewFlag
// (Xiao's in the view, Ruby's always): at her body's frame plus her member's height less 3, turned by the view's two angles
// (retail's viewAngleV is the opposite of aim_pitch: RotX(V) lifts the view for a negative V), playing her body's motion (retail's
// BtActStatus.motion_no, the body's and the hand's one number) and blending into a new one. Xiao's slingshot hangs from the
// hand's "pati1" while the view is on (EquipReAttach(NowWeapon, 1) at InitEyeCamera, (.., 0) as it ends) and plays the same
// motion, stepped here (retail steps NowWeapon in the step): the simulation's, on every copy alike, so the shot's start read
// from it agrees. Draw only reads them (CoopDraw).
void PartnerHandStep() {
    CCharacter *hand = CurBody().hand;
    CCharacter *weapon = CurBody().weapon;
    const int   chara = CurBody().loaded_chara;
    const bool  eye = PartnerEyeStep() && CurBody().hand_loaded && hand != nullptr;
    const bool  hold = eye && chara == CHARA_XIAO && CurBody().weapon_loaded && weapon != nullptr && weapon->frame != nullptr;

    if (hold != CurBody().held_out) {
        PartnerWeaponHold(hold);
    }

    if (!eye) {
        CurBody().hand_motion = -1;
        return;
    }

    sceVu0FVECTOR at;

    sceVu0CopyVector(at, CurBody().chara->frame->position);
    at[1] += PartnerHeight() - 3.0f;
    hand->SetPosition(at);
    hand->SetRotation(-CurCombat().aim_pitch, CurCombat().aim_yaw, 0.0f);

    const int motion = CurBody().chara->motion_no;

    if (motion != CurBody().hand_motion) {
        // (retail's blend: none as a shot starts (BattleActionOn_Jinn/_Ruby's driveNoInterpolate: 4), else a blend (0))
        const int blend = CurBody().attacking && CurBody().attack_stage == 0 && motion == CurBody().attack_motion ? 4 : 0;

        hand->motion_no = motion;
        hand->motion_flags = blend;
        hand->motion_speed = -1.0f;
        if (CurBody().held_out) {
            weapon->motion_no = motion;
            weapon->motion_flags = blend;
            weapon->motion_speed = -1.0f;
        }
        CurBody().hand_motion = motion;
    }

    if (CurBody().held_out) {
        PauseStepBodyModel(weapon); // coop-pausedraw: as player 1's hand and weapon stand with the world's hold
    }
    PauseStepBodyModel(hand);

    // (x-p2-eye: the hand's pose every 10 ticks: its motion, and where its root, "pati1" and the slingshot's "eff30" are from her eye)
    if (static const bool traced = TestEnvOn("DC_COOP_TEST_P2_EYE"); traced && NetplayLinkTick() % 10 == 0) {
        float   offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        float   eye[4] = {CurBody().pos[0], CurBody().pos[1] + PartnerHeight() - 1.5f, CurBody().pos[2], 1.0f};
        float   root[4] = {};
        float   grip[4] = {};
        float   tip[4] = {};
        CFrame *pati = hand->frame->SearchFrame((char *) "pati1");
        CFrame *eff = CurBody().held_out ? weapon->frame->SearchFrame((char *) "eff30") : nullptr;

        hand->frame->GetWorldPosition(root, offset);
        if (pati != nullptr) {
            pati->GetWorldPosition(grip, offset);
        }
        if (eff != nullptr) {
            eff->GetWorldPosition(tip, offset);
        }
        std::fprintf(stderr, "coop: test: p%d hand pose: link tick %lld motion %d state %d time %.1f yaw %.2f pitch %.2f, from her eye: root (%.2f %.2f %.2f) pati1 (%.2f %.2f %.2f) eff30 (%.2f %.2f %.2f)\n", CurSlot() + 1,
                     (long long) NetplayLinkTick(), hand->motion_no, hand->motion_state, hand->motion_type.state.time, CurCombat().aim_yaw, CurCombat().aim_pitch,
                     root[0] - eye[0], root[1] - eye[1], root[2] - eye[2], grip[0] - eye[0], grip[1] - eye[1], grip[2] - eye[2], tip[0] - eye[0],
                     tip[1] - eye[1], tip[2] - eye[2]);
    }
}

// coop-p2eyehand: where her shot starts in her first-person view, as retail's aimed shots start: Xiao's from her slingshot's
// "eff30" (BattleActionPlay_Jinn, the weapon in the view's hand), Ruby's from the hand's "weapon" (BattleActionShotRuby),
// Osmond's 10 over her feet (BattleActionPlay_Ozumond). False when this member's view has no such start (the caller's own).
static bool EyeShotStart(float *start) {
    float     offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const int chara = CurBody().loaded_chara;

    if (!PartnerEyeStep()) {
        return false;
    }

    if (chara == CHARA_OSMOND) {
        sceVu0CopyVector(start, CurBody().pos);
        start[1] += 10.0f;
        start[3] = 1.0f;
        return true;
    }

    CFrame *from = nullptr;

    if (chara == CHARA_XIAO && CurBody().held_out) {
        from = CurBody().weapon->frame->SearchFrame((char *) "eff30");
    } else if (chara == CHARA_RUBY && CurBody().hand_loaded && CurBody().hand_motion >= 0) {
        from = CurBody().hand->frame->SearchFrame((char *) "weapon");
    }

    if (from == nullptr) {
        return false;
    }

    sceVu0FMATRIX fresh;

    // (the slingshot hangs by reference, and a frame below it keeps a world matrix the draw's moves leave behind (CoopDraw
    // draws it in her body's hand on another copy): its root made again first clears its frames', so every copy reads the same)
    if (chara == CHARA_XIAO) {
        CurBody().weapon->frame->GetLWMatrix(fresh);
    }
    from->GetWorldPosition(start, offset);
    start[3] = 1.0f;
    return true;
}

// coop-p2actions (x-skel-door herclose): the ticks her combat input took a new Circle, Triangle or Square press, counted for the
// test's line alone (nothing reads it in play).
int g_combat_presses = 0;
COOP_LOCAL(g_combat_presses, "a test's count (this copy's)");

int CombatPressCount() {
    return g_combat_presses;
}

// coop-six wave 2d: the fighting of the body in scope (CurBody/CurCombat). The partner body (slot 1) as before; players 3-6's (test
// seats) swing, charge, lock on and guard as hers, while what reads player 2's bag or prompts (the item slot and Square's use,
// send and key pick, the panel, Cross on a chest or door, the test bots) stays the partner body's until bags are per player.
bool CombatInput(const InputPadState &live_pad, bool live_cross_pressed) {
    // (coop-onepath S2: the test bots drive the joiner beside the game's player, BesidePlayer, the row's joiner at any seat; it was player 2 by number)
    const bool bot_body = CurSlot() == coop::BesidePlayer().slot();

    // coop-menuse: her pad's refuse, confirm and lock-on sounds are hers (Jep's 2026-10-25 "Xiao pressing square or
    // circle in the dungeon plays the menu cancel noise and p1 can hear it"); her swings and items stay everyone's.
    SoundOwner sound(coop::BodyPlayerNo(), true); // (coop-lintdown: every body's player, by number)

    g_trap_by_partner = false;

    // A test bot (DC_COOP_TEST, coop_combat_test.cpp) may hold pad 2's combat buttons instead.
    InputPadState pad = live_pad;
    bool          cross_pressed = live_cross_pressed;

    if (bot_body && (CombatTestPad(pad) || InventoryTestPad(pad) || CamTestPad(pad.buttons))) { // coop-inventory, coop-p2circle: their bots too
        cross_pressed = (pad.buttons & kInputCross) != 0 && (CurCombat().buttons & kInputCross) == 0;
    }

    // Frozen, the partner can do nothing until it thaws.
    if (PartnerAilment(AILMENT_FREEZE)) {
        CombatCancel(pad.buttons);
        return true;
    }

    // coop-party: pad 2's wheel owns its D-pad, Cross and Circle while open; what combat had going stops.
    // The tick it closes is the wheel's too: the Cross that picks a member must not also swing.
    bool wheel = WheelOpen();

    if (wheel || CurCombat().wheel) {
        CurCombat().wheel = wheel;
        CombatCancel(pad.buttons);
        return true;
    }

    std::uint16_t buttons = pad.buttons;
    std::uint16_t was = CurCombat().buttons;
    std::uint16_t pressed = buttons & ~was;

    g_combat_presses += (pressed & (kInputCircle | kInputTriangle | kInputSquare)) != 0 ? 1 : 0; // (coop-p2actions: x-skel-door's count)
    CurCombat().buttons = buttons;
    CurCombat().circle_spent = false; // (root1 step 8: set below where its view or panel takes it)
    CurCombat().square_spent = false; // (root1 step 9: set below where its co-op takes it)
    CurCombat().cross_down = (buttons & kInputCross) != 0;

    if (CurCombat().chara != CurBody().loaded_chara) {
        CurCombat().chara = CurBody().loaded_chara;

        LogStats();
        GuardDrop(); // coop-swapfix
        CurCombat().charging = false;
        CurCombat().aiming = false;
        CurCombat().panel = false;
        CurCombat().scale = 1.0f;
        CurCombat().charged_blow = false;
    }

    if (CurCombat().item_wait > 0) {
        CurCombat().item_wait--;
    }

    ItemParityTick();  // coop-actorswap: its test hooks
    ThrowParityTick();
    WearParityTick();

    // coop-inventory: Square's item is the one in P2's selected quick-use slot, which D-pad Left and Right move
    // (PartnerSlotItem), as player 1's are. coop-six: players 3-6 have no item of their own until their bags.
    CurCombat().item = PartnerSlotItem(); // (coop-six G1: any body's own slot; root1 step 9: its Left and Right are its step's)

    // coop-p2controls: her Triangle opened pad 2's first panel (weapons and items under her life bar, from before her own menus)
    // when it reached here: with co-op menus off, on a tick his Triangle took the game's pad from her claim (Route) but the game
    // opened no menu for him (he was walking). Player 1's Triangle has no other use than the menu (DunMoveChara), so hers here
    // does nothing; nothing opens the panel now (its state stays for the reset test's bot, coop_combat_test.cpp, which sets it).

    if (CurCombat().panel) { // (any body's: only the reset test's bot sets it)
        PanelInput(pressed);

        // The panel's mutation twin holds the game still while it is open, as a pause would.
        if (Mutated("panel") && CurCombat().panel) {
            driveStepHold = 1;
        }

        return true;
    }

    // Circle: a tap locks on (or moves the lock along), a hold lets go.
    // coop-lockpress: with nothing locked, the press itself locks, as retail's PadInput_NO does on its Down; that press is
    // spent (its hold and its release do nothing more). Locking only at the release read as "hold Circle to lock on" to
    // Jep's friend over Steam (2026-10-28), the lock showing a tap's length plus the link's delay after the press.
    // DC_COOP_MUTATE=lockpress locks at the release only, as before (the twin).
    // coop-p2actions (Jep's rc3 playtest, 11-13: "Xiao goes into first person in the base game while aiming her slingshot"): R2 is
    // retail's first-person view for her as for player 1. DunMoveChara: GamePad.Down(PAD_R2) goes in (InitEyeCamera: the view starts
    // on the character's heading, level; the lock let go; the body hidden) and GAME_TASK_EYE_CAMERA's Down of R2, L1 or Circle
    // comes out; EyeCamera turns the view by the left stick at 0.02 a tick, 1.0 up and 0.65 down; Cross shoots from the view for
    // Xiao, Ruby and Osmond alone. Her R2 was a third-person aim while held. The view's state is the aim's (CurCombat().aiming and its
    // two angles, in the checksum), stepped on every copy: the other copy sees her stand and turn with it, her own copy draws from
    // her eye with her body left out (coop_camera's CoopViewChoose, draw only). The view's hand and slingshot (retail's CharaHand)
    // are hers since coop-p2eyehand (PartnerHandStep, DrawPartnerEyeHand). DC_COOP_MUTATE=p2_aim_hold (twin): the held aim from behind her, as before.
    const bool eye_view = !Mutated("p2_aim_hold");
    bool       eye_left = false;

    if (eye_view && CurCombat().aiming && (pressed & (kInputR2 | kInputL1 | kInputCircle)) != 0) {
        CurCombat().aiming = false;
        eye_left = true;
        CurCombat().circle_spent = true; // (a Circle that left the view is spent: its release locks nothing)
        PartnerCameraBehind(); // (retail's camera follows again from behind the heading the view left her on)
        std::fprintf(stderr, "coop: P%d first-person view off (her %s) at link tick %lld, heading %.2f\n", coop::BodyPlayerNo().n(),
                     (pressed & kInputR2) != 0 ? "R2" : (pressed & kInputL1) != 0 ? "L1" : "Circle", (long long) NetplayLinkTick(), CurCombat().aim_yaw);
    }

    if (eye_view && (CurCombat().aiming || eye_left)) {
        // (the view has no lock-on, as retail's)
    } else {
        // root1 step 8: her Circle and L1 are her step's (retail's lock-on lines, DunPlayerStep's lock-on area, Walk); co-op's copy of
        // them (HerLockCircle, HerLockL1) is gone.
        TestLockFront();
    }

    // coop: gaps2
    // On a floor only one member may fight (res_limit_zone_current 0 to 5, e.g. Ungaga's), P2 never is
    // that member (the two are never the same), so it sits out: it walks and opens things, but its
    // swing, shot, aim and items are refused with the game's refuse sound, as the player's character
    // menu refuses there. DC_COOP_MUTATE=fightzone lets it fight, for the test's twin.
    const bool sitting_out = SitsOutFightZone();

    if (sitting_out && (pressed & (kInputSquare | kInputR2)) != 0) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        std::printf("coop: P%d sits out this floor (zone %d)\n", coop::BodyPlayerNo().n(), (int) UserStatus->res_limit_zone_current);
    }

    if (eye_view) {
        if (!CurCombat().aiming && !eye_left && (pressed & kInputR2) != 0 && !sitting_out && !CurBody().attacking && GuardStage() == 0) {
            CurCombat().aiming = true;
            CurCombat().aim_yaw = Yaw();
            CurCombat().aim_pitch = 0.0f;
            CurCombat().charging = false;
            if (CurLock() >= 0) {
                ReleaseLock("first person"); // (retail's LockOffTargte)
            }
            std::fprintf(stderr, "coop: P%d first-person view on at link tick %lld, heading %.2f\n", coop::BodyPlayerNo().n(), (long long) NetplayLinkTick(), CurCombat().aim_yaw);
        }
        if (CurCombat().aiming && !Mutated("aim")) {
            CurCombat().aim_yaw += 0.02f * Stick(pad.left_x);
            CurCombat().aim_pitch = std::clamp(CurCombat().aim_pitch - 0.02f * Stick(pad.left_y), -0.65f, 1.0f);
        }
    } else if ((buttons & kInputR2) != 0 && !sitting_out) {
        if (!CurCombat().aiming) {
            CurCombat().aiming = true;
            CurCombat().aim_yaw = Yaw();
            CurCombat().aim_pitch = 0.0f;
        }

        if (!Mutated("aim")) {
            CurCombat().aim_yaw += 0.04f * Stick(pad.left_x);
            CurCombat().aim_pitch = std::clamp(CurCombat().aim_pitch - 0.02f * Stick(pad.left_y), -0.5f, 0.5f);
        }
    } else {
        CurCombat().aiming = false;
    }

    // coop-swapfix: R1 held while locked on guards (root1 step 5a: retail's lines in its walk, GuardStage); it neither swings nor
    // uses items until the guard is down.
    if (GuardStage() != 0) {
        return false;
    }

    if (!CurBody().attacking) {
        // root1 step 9: its Square's item (the quick-use slot's drink, eat, throw, the feather held) is its step's, retail's (Walk's item
        // area); here only what co-op's Square takes first, its press then spent for the step (square_spent): with Select held the send
        // to player 1 (SendItem), its own key picker at a slot that wants an item, a gate's lock that wants one (its note).
        if ((buttons & kInputSelect) != 0) {
            CurCombat().square_spent = true; // (Select held: Square sends, never uses; the feather does not run, as before)
        }
        if ((pressed & kInputSquare) != 0 && !sitting_out) {
            // coop-inventory: with Select held, Square sends the item to player 1 instead of using it.
            if (coop::BodyPlayerNo() != coop::FirstJoinerSeat()) { // (pair rule: player 2's bag is g_bag till coop-onepath S4's one g_bags; then one path
                // coop-six6 (B4: keys as P1's): a player 3-6 with a copy of its own (where its picker is drawn) opens its own key picker at a
                // slot that wants an item, as hers; else its quick-use item. DC_COOP_MUTATE=keypick_p2_only (twin): the item, as before.
                const coop::PlayerNum me = coop::BodyPlayerNo();

                // coop-six6 (wave 6): with Select held, its Square sends the item to player 1 from its own bag, as hers does (SendItem).
                // DC_COOP_MUTATE=send_partner_only (twin): its item used instead, as before.
                if ((buttons & kInputSelect) != 0 && OwnBags() && !Mutated("send_partner_only")) {
                    SendItem(me, CurCombat().item);
                } else if (NetplayCopySteps(me) && !Mutated("keypick_p2_only") && OpenKeyPickFor(coop::PlayerToWire(me), nullptr)) { // (the picker's int entry)
                    CurCombat().square_spent = true;
                } else if ((buttons & kInputSelect) != 0) {
                    CurCombat().square_spent = false; // (the send's twin: its item used, as before)
                }
            } else if ((buttons & kInputSelect) != 0 && OwnBags()) {
                SendItem(coop::BodyPlayerNo(), CurCombat().item); // coop-foldbags: its own number, as players 3-6's (the partner body's: 2)
            } else if (OpenKeyPick()) { // coop-keypick: her own picker at a gate's lock, the game plays on
                CurCombat().square_spent = true;
                return true;
            } else if (const int task_before = MenuTaskNow(); MenuNotePrompt(InteractItem(), task_before)) { // coop-p2keys: a gate's lock that wants an item
                CurCombat().square_spent = true;
                return true;
            }
        }
    }

    if (CurBody().attacking) {
        if (cross_pressed) {
            MeleePress(); // coop-swapcombo: a press mid-swing queues the chain's next stage
        }

        return !KeyOwns(); // (root1 step 5: its step reads the stick in its swing, as the game's player's)
    }

    if (cross_pressed) {
        const int task_before = MenuTaskNow(); // coop-pt1109c

        // coop-revivecross: as retail's Cross takes the interaction in reach instead of a swing, a player lying down that is
        // offered to her (ReviveOffered: nearer than any chest or door) takes it: the revive's question (PlayerDownStep).
        const bool revive = !CurCombat().aiming && ReviveTakesCross(coop::PlayerToWire(coop::BodyPlayerNo())); // (coop-six6: the body's own player's, players 3-6 too)

        ReviveCrossDecided(coop::PlayerToWire(coop::BodyPlayerNo()), revive); // one Cross, one action
        if (revive) {
            return true;
        }

        // Aiming, Cross only fires.
        if (CurCombat().aiming || !MenuNotePrompt(Interact(), task_before)) { // coop-menus: her prompt (coop-six G1: any body's Cross)
            if (sitting_out) { // coop: gaps2
                SndSePlay(MENU_SOUND_REFUSE, -1, 0);
                std::printf("coop: P%d sits out this floor (zone %d)\n", coop::BodyPlayerNo().n(), (int) UserStatus->res_limit_zone_current);
            } else if (eye_view && CurCombat().aiming && !Ranged(CurBody().loaded_chara)) {
                // coop-p2actions: retail's view shoots for Xiao, Ruby and Osmond alone; the others only look
            } else if (AttackReady()) { // coop-xiaostamina: a shot waits for her full gauge
                ZoneNoteBodySwing(); // (coop-six6: every body's swing, its own player's)
                StartAttack();
                if (KeyOwns()) {
                    return false; // (root1 step 5: its step takes the press, with the stick as the game's player's)
                }
            }
        }

        return true;
    }

    return CurCombat().aiming;
}
