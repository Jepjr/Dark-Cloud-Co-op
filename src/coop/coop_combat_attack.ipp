// coop_combat.cpp's part: shots, attacks, guard and the lock. Included by coop_combat.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

void RingJobLeftovers(int *loaded, int *shots, int *flashes) {
    *loaded = *shots = *flashes = 0;
    for (const Ring &ring : g_rings) {
        *loaded += ring.loaded ? 1 : 0;
        *shots += ring.shots;
        *flashes += ring.flashes;
    }
}

// coop-flooracts: what a player did on the last floor ends as a floor starts, for every player and every floor, as each one's step state does
// (ActorStepFloorStart, the same call). CheckFloor below asks one floor key for all and clears the body in scope: the first of players 2-6 to
// step on a new floor cleared its own and the rest kept theirs, and the same floor started again kept everybody's.
// DC_COOP_MUTATE=floor_start_acts_kept (twin): CheckFloor alone, as before.
void CombatFloorStart() {
    if (Mutated("floor_start_acts_kept")) {
        return;
    }
    for (const PlayerNum player : Joiners()) {
        Combat &combat = g_combats[player.slot()];

        RingFloorOff(player.slot());
        combat.charging = false;
        combat.charged_blow = false;
        combat.scale = 1.0f;
        combat.aiming = false;
        combat.panel = false;
        for (Throw &thrown : combat.throws) {
            thrown.life = 0;
        }
    }
}

void CombatResetForSession() {
    // (coop-r3-resets, Jep 11-28: every body player's combat record, players 2-6, as PartyResetForSession's bodies; twin reset_two_only:
    // the first joiner's alone. coop-onepath S2: each by its own slot, no scope of player 2's by number)
    const int beside = coop::BesidePlayer().slot();
    const int lock = coop::ActorLock(beside);

    for (int player = 2; player <= (Mutated("reset_two_only") ? 2 : kMaxPlayers); player++) {
        g_combats[PlayerSlot(player)] = Combat{};
        coop::ActorLockSet(PlayerSlot(player), -1); // (root1 step 8: its lock, retail's own in its step state)
    }

    g_heal.active = 0;
    g_trap_by_partner = false; // (R2 5c: shared, alike after a resync)

    g_floor_key = -1;
    CoopTargetReset();
    RingsReset();

    // The reset test's mutation twin: the lock target survives.
    if (Mutated("resetlock")) {
        coop::ActorLockSet(beside, lock);
    }
}

int PartnerGauge() {
    // coop-comboaudio (Jep's rc3 playtest 11-13): a melee member's panel is retail's, the gauge itself through the charge as DunMainDraw
    // draws BtActStatus.action_gauge (gameloop.cpp:2561-2576); it showed the charge's ticks, full half a second into the hold.
    if (CurCombat().charging && !KeyOwns()) {
        int full = UserStatus->skill_owned[CurBody().loaded_chara] != 0 ? kChargeLevel2 : kChargeLevel1;

        return std::min(100, CurCombat().charge_ticks * 100 / full);
    }

    // The twin: every swing empties it, as before (Jep's playtest note 31).

    return std::clamp((int) CurGauge(), 0, 100);
}

float &CurGauge() {
    return coop::ActorAct(CurSlot()).action_gauge;
}

int CurLock() {
    return coop::ActorLock(CurSlot());
}

void CurLockSet(int monster) {
    coop::ActorLockSet(CurSlot(), monster);
}

float &CurLockCursor() {
    return coop::ActorLockCursor(CurSlot());
}

int RingShots(int *active, int *element) {
    *active = 0;

    const Ring &ring = g_rings[CurSlot()];

    for (int i = 0; i < 8; i++) {
        *active += ring.loaded && ring.effect.active[i] != 0 ? 1 : 0;
    }

    *element = ring.loaded ? ring.element : -1;
    return ring.shots;
}

int PartnerEffectBlock() {
    return RingBlock(CurSlot());
}

const std::vector<u_long> &PartnerEffectLoaded() {
    return g_rings[CurSlot()].textures;
}

int MuzzleFlashes(bool *loaded_osmond) {
    const Ring &ring = g_rings[CurSlot()];

    *loaded_osmond = ring.loaded && ring.entry != nullptr && ring.entry == OsmondEffect();
    return ring.flashes;
}

// root1 design E: a body slot's main effect (retail's NowMainEffect while its swap, step or draw lasts), and its load with the body's
// weapon (LoadWeapon): its member's entry as Get_Main_EffectPtr picks it (Ruby's by her weapon's element, Osmond's by his gun).
CSHOT_EFFECT *BodyMainEffect(int slot) {
    return &g_rings[slot].effect;
}

bool BodyMainEffectLoaded(int slot) {
    return g_rings[slot].loaded;
}

// DC_COOP_MUTATE=once_on_body_two (coop-p12sweep5's twin): player 2's body's alone, as the one ring effect stepped before.
bool BodyMainEffectSteps(coop::PlayerNum player) {
    return g_rings[player.slot()].loaded && !(Mutated("once_on_body_two") && player != coop::PlayerNum{2});
}

void BodyEffectLoad(int slot, int chara) {
    if (slot < 0 || slot >= kMaxPlayers || chara < 0 || chara >= 6) {
        return;
    }
    if (chara == CHARA_OSMOND && slot >= 1) { // root1 step 6b: his gun's type in his own action state, as MainChara_Effect's pick sets the player's
        s32 gun = 0;

        OsmondEffect(&gun);
        coop::ActorAct(slot).gun_type = gun;
    }
    if (Mutated("body_effect_off")) {
        return;
    }
    if (chara == CHARA_RUBY) {
        const WEAPON_HAVE *weapon = EquippedWeapon(CHARA_RUBY);
        const int          element = weapon != nullptr && weapon->best_elem >= 0 && weapon->best_elem <= 4 ? weapon->best_elem : 0;

        EffectReady(slot, Get_Main_EffectPtr(CHARA_RUBY, element), element);
    } else if (chara == CHARA_OSMOND) {
        EffectReady(slot, OsmondEffect(), -1);
    } else {
        EffectReady(slot, Get_Main_EffectPtr(chara, 0), -1);
    }
}

bool CombatIsFresh(char *why, int size) {
    if (!(CurCombat() == Combat{})) {
        std::snprintf(why, size, "CurCombat() differs from a fresh Combat (lock %d, charging %d, aim %d, panel %d, item %d, buttons %x)",
                      CurLock(), (int) CurCombat().charging, (int) CurCombat().aiming, (int) CurCombat().panel, CurCombat().item,
                      (unsigned) CurCombat().buttons);
        return false;
    }

    if (g_floor_key != -1) {
        std::snprintf(why, size, "the floor key is %d", g_floor_key);
        return false;
    }

    for (int i = 0; i < 16; i++) {
        if (CoopMonsterTarget(i) != 0) {
            std::snprintf(why, size, "monster %d still goes after the partner", i);
            return false;
        }
    }

    return true;
}

void CombatCancel(std::uint16_t buttons) {
    // The wheel test's mutation twin: nothing is dropped.
    if (Mutated("wheelcancel")) {
        return;
    }

    GuardDrop(); // coop-swapfix

    if (BodyAct().action_on == 2 || BodyAct().action_on == 3) { // root1 step 9: its throw or drink not finished is let go, its item kept
        ActorItemDrop(CurSlot());
    }

    // A charge held when something else takes pad 2 is dropped without its blow; a swing already
    // under way plays out.
    if (CurCombat().charging) {
        CurCombat().charging = false;
        CurCombat().charged_blow = false;
        CurCombat().scale = 1.0f;
        CurBody().attacking = false;
        PlayMotion(0, 0);
    }

    CurCombat().held = false;
    CurCombat().aiming = false;
    CurCombat().panel = false;
    CurCombat().circle_spent = true;

    // Buttons held now are not pressed again when pad 2 comes back.
    CurCombat().buttons = buttons;
    CurCombat().cross_down = false;
}

namespace {

// Whether pos stands in a part's healing zone or its healing water: CheckHealZone's and
// CheckHealingWater's tests, taken at the partner's position (theirs read the player's and set the
// player's in_water and splash, which this leaves alone).
bool InHealingWater(const float *pos) {
    if (NowDngMap == nullptr) {
        return false;
    }

    int column = (int) ((80.0f + pos[0]) / 160.0f);
    int row = (int) ((80.0f + pos[2]) / 160.0f);

    if (column >= 0 && column < 20 && row >= 0 && row < 20) {
        int parts_no = NowDngMap->cells[row * 20 + column].parts_no;

        if (parts_no != MAP_PARTS_NONE) {
            const CDungeonParts &part = NowDngMap->parts[parts_no];

            if (part.heal_on != 0) {
                float cx = part.heal_pos[0] + 160.0f * column;
                float cz = part.heal_pos[2] + 160.0f * row;

                if (pos[0] >= cx - part.heal_width / 2.0f && pos[0] <= cx + part.heal_width / 2.0f && pos[2] >= cz - part.heal_depth / 2.0f &&
                    pos[2] < cz + part.heal_depth / 2.0f && pos[1] < part.heal_pos[1]) {
                    return true;
                }
            }
        }
    }

    const PARTS_WATER *nearest = nullptr;
    float              nearest_distance = 160.0f;
    float              water_at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 16; c++) {
            int parts_no = NowDngMap->cells[r * 20 + c].parts_no;

            if (parts_no == -1 || NowDngMap->parts[parts_no].water.used == 0) {
                continue;
            }

            const PARTS_WATER &water = NowDngMap->parts[parts_no].water;
            float              at[4] = {160.0f * c, water.vertex[0][1], 160.0f * r, 1.0f};
            float              distance = DistVector((float *) pos, at);

            if (distance < nearest_distance) {
                nearest = &water;
                nearest_distance = distance;
                sceVu0CopyVector(water_at, at);
            }
        }
    }

    return nearest != nullptr && pos[0] >= water_at[0] + nearest->vertex[0][0] && pos[0] < water_at[0] + nearest->vertex[3][0] &&
           pos[2] >= water_at[2] + nearest->vertex[0][2] && pos[2] < water_at[2] + nearest->vertex[3][2] && pos[1] < water_at[1];
}

}  // namespace

CHealEffect g_heal;
// R2 5c (Jep 11-28): the partner's heal sparkle. Not presentation alone: its Set draws rand() (160 numbers) and only when it is not
// active, so whether it plays parts the game's random numbers. What the step reads, while it plays (its position is the draw's: it
// follows the body there); a resync's session reset puts active to 0 alike, and a Set writes the rest again.
std::uint32_t HealSum(int) {
    state::Fnv sum;

    sum.Add(g_heal.active);
    if (g_heal.active != 0) {
        sum.Add(g_heal.phase), sum.Add(g_heal.angle), sum.Add(g_heal.angular_velocity), sum.Add(g_heal.radius);
    }
    return sum.value;
}
COOP_SHARED_SUM(g_heal, HealSum, COOP_IMAGE_ONLY, "CombatResetForSession puts active to 0; its sum reads the rest only while active");

void PartnerSpringHeal() {
    int chara = CurBody().loaded_chara;

    // HealingWater's sparkle, at the partner: set off when it is not already playing and the
    // partner's life is not full.
    if (g_heal.active == 0 && Life() != MaxLife() && !Mutated("sparkle")) {
        g_heal.Set(CurBody().pos);
        PartnerVoiceSound(SE_CHARA_RECOVER); // coop-wellsound: her member's voice
    }

    UserStatus->AddDrink(chara, 0xFF, 255.0f);
    SetLife(MaxLife());
    CurCombat().heal_wait = 10;
}

namespace {

// The partner's water's messages, its weapon's reload and the healing water (it refills and heals every ten ticks, as HealingWater does
// the player's); its thirst itself is retail's since root1 step 9 (StatusThirstStep under its swap, Walk).
void StepThirst() {
    int chara = CurBody().loaded_chara;

    if (chara < 0) {
        return;
    }

    // coop-pt1109c test hook (DC_COOP_TEST_DRY=K, x-atla-beside): at K on the press clock, both players' water to 0, both copies alike.
    if (static const int dry_at = TestEnvInt("DC_COOP_TEST_DRY", -1); dry_at >= 0) {
        COOP_LOCAL_FN(test) static bool done = false;

        if (!done && NetplayTestPressClock() >= dry_at) {
            done = true;
            UserStatus->water_now[chara] = 0.0f;
            UserStatus->water_now[UserStatus->cur_chara] = 0.0f;
            std::fprintf(stderr, "coop-drymes: test: both players' water to 0 at clock %lld\n", (long long) NetplayTestPressClock());
        }
    }

    PartnerDryStep(chara, UserStatus->water_max[chara], UserStatus->water_now[chara]); // coop-p2hurt: her thirst's messages

    // The weapon in the partner's hand follows the save: a change made anywhere (the Start menu's
    // equip, build-up or synthesis, a break) loads the new one.
    const WEAPON_HAVE *equipped = EquippedWeapon(chara);
    int                held = equipped != nullptr ? equipped->item_no : -1;
    int                slot = UserStatus->equipped_weapon_slot[chara];

    if ((held != CurCombat().held_item || slot != CurCombat().held_slot) && chara == CurCombat().chara) {
        if (CurCombat().held_item != -2 && !Mutated("stale")) {
            std::printf("coop: P%d's weapon is now %d (slot %d): hand model %s\n", CurSlot() + 1, held, slot, ReloadWeapon() ? "reloaded" : "unchanged");
            CurCombat().reloads++;
        }

        CurCombat().held_item = held;
        CurCombat().held_slot = slot;
    }

    if (UserStatus->step_disable != 0) {
        return;
    }

    if (CurCombat().heal_wait > 0) {
        CurCombat().heal_wait--;
    } else if (!Mutated("spring") && InHealingWater(CurBody().pos) && (CurBody().down == 0 || Mutated("spring_heals_down"))) {
        // (coop-downrevive: a body lying down is not healed by the spring, as the game's player is not: its life back would be a revive)
        PartnerSpringHeal();
    }

    // The partner's heal sparkle plays on in the tick, as the game steps the player's.
    if (g_heal.active != 0) {
        g_heal.Step();
    }

    // (root1 step 9: its drain and an empty gauge's bite are retail's, StatusThirstStep in its drive swap: Walk)
}

} // namespace

// Osmond's propeller ("tukene1", and "obj46" in its shadow) turns 0.357 a tick, as the battle tick
// turns the player's; angle is the model's own. The dungeon partner's (StepParts) and the town
// partner's (coop_town.cpp: retail never has Osmond walk a town, so nothing turned it there).
void SpinPropeller(CCharacter *chara, float *angle) {
    if (chara == nullptr || chara->frame == nullptr || Mutated("propeller")) {
        return;
    }

    CFrame *propeller = chara->frame->SearchFrame((char *) "tukene1");
    CFrame *shadow = chara->shadow_frame != nullptr ? chara->shadow_frame->SearchFrame((char *) "obj46") : nullptr;

    *angle += 0.35699910f;

    if (!(*angle < PI_SHORT)) {
        *angle -= TWO_PI_SHORT;
    }

    if (propeller != nullptr) {
        propeller->SetRotType(2);
        propeller->SetRotation(0.0f, AngleLimit(*angle), 0.0f);
    }

    if (shadow != nullptr) {
        shadow->SetRotType(2);
        shadow->SetRotation(0.0f, AngleLimit(*angle), 0.0f);
    }
}

// The propeller's turn as drawn: its world x axis in its parent's world axes, -9 when the model has
// no propeller. What the tests read, rather than the rotation asked for.
float PropellerTurn(CCharacter *chara) {
    CFrame *propeller = chara != nullptr && chara->frame != nullptr ? chara->frame->SearchFrame((char *) "tukene1") : nullptr;

    if (propeller == nullptr || propeller->parent == nullptr) {
        return -9.0f;
    }

    sceVu0FMATRIX own;
    sceVu0FMATRIX parent;

    propeller->GetLWMatrix(own);
    propeller->parent->GetLWMatrix(parent);
    return std::atan2(sceVu0InnerProduct(own[0], parent[2]), sceVu0InnerProduct(own[0], parent[0]));
}

// The parts the game turns in code for the controlled character, for the partner's model: Osmond's
// propeller ("tukene1", and "obj46" in its shadow) spins 0.357 a tick as the battle tick spins the
// player's; Xiao locked on looks at the monster ("jnt2_1"), as the player's does.
void StepParts() {
    CCharacter *partner = CurBody().chara;

    if (partner == nullptr || partner->frame == nullptr) {
        return;
    }

    if (CurBody().loaded_chara == CHARA_OSMOND) {
        SpinPropeller(partner, &CurCombat().propeller);
    }

    float at[4];

    if (CurBody().loaded_chara == CHARA_XIAO && LockPoint(at)) {
        partner->motion_type.state.look_frame = (CFrameVu1 *) partner->frame->SearchFrame((char *) "jnt2_1");
        sceVu0CopyVector(partner->motion_type.state.look_position, at);
        partner->motion_type.state.look_at = true;
        partner->motion_type.state.look_constraint = FRAME_CONSTRAINT_X;
    } else {
        partner->motion_type.state.look_at = false;
    }
}

// coop-pt1111f test hook (DC_COOP_TEST_LIMIT_ZONE=Z): once a state file is put back, the floor is in limited zone Z
// (res_limit_zone_current, as a floor's zone script sets it) and its message is raised (CDngMessageMan::LimmitZone, as the
// floor's start does: 10, "Limited zone / Cannot disarm weapon"). Both linked copies on the same tick.
static void LimitZoneForTest() {
    static const int zone = TestEnvInt("DC_COOP_TEST_LIMIT_ZONE", -1);
    COOP_LOCAL_FN(test) static bool      done = false;

    if (zone < 0 || done || UserStatus == nullptr || !NetplayStateFileLoaded()) {
        return;
    }
    done = true;
    UserStatus->res_limit_zone_current = zone;
    // coop-pt1111h: DC_COOP_TEST_LIMIT_ZONE_QUIET=1: the zone alone, no message (the players on the floor without its start:
    // arrived on it, as a merge or a join brings them).
    if (static const bool quiet = TestEnvOn("DC_COOP_TEST_LIMIT_ZONE_QUIET"); !quiet) {
        DngMessMan.LimmitZone();
    }
    std::fprintf(stderr, "coop-test: limited zone %d: the dungeon's message %d raised (timer %d) at link tick %lld\n", zone, (int) DngMessMan.message,
                 (int) DngMessMan.timer, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

void CombatFace() {
    LimitZoneForTest(); // coop-pt1111f
    StepThirst();
    StepParts();

    // The motion test's twin: the partner's motion stands still on its frame.
    if (Mutated("motion") && CurBodyObject() != nullptr) {
        CurBody().chara->motion_type.state.time = (float) CurBody().chara->motion_type.motion_info[CurBody().motion].start;
    }

    if (CurBody().down > 0 || BodyHurt()) { // coop-p2hurt: she faces the blow (root1 step 7b: retail's hit turned her: unitBlowActionRot)
        return;
    }

    CFrameVu1 *frame = (CFrameVu1 *) CurBody().chara->frame;
    float      at[4];

    if (CurCombat().aiming) {
        frame->SetRotation(0.0f, CurCombat().aim_yaw, 0.0f);
    } // (root1 step 8: locked on, her step turns her to it, retail's lock-on lines)
}

// root1 step 9: what a body's item area did in its step, told for the rows (its step's own state, inside its swap).

BodyItemSeen BodyItemLook() {
    BodyItemSeen s;

    s.act = dc::game::BtActStatus.action_on;
    s.slot = std::clamp((int) dc::game::itemNowSel, 1, 3);
    s.item = UserStatus->item_pack.quick_item_slot[s.slot - 1];
    s.qty = UserStatus->item_pack.quick_item_qty[s.slot - 1];
    s.vol = UserStatus->active_item_vol[s.slot - 1];
    s.kind = dc::game::activeItem.CheckStatusType();
    s.chara = std::clamp((int) UserStatus->cur_chara, 0, 5);
    s.time = dc::game::CharaMain.motion_type.state.time;
    s.aim[0] = dc::game::BombInfo.pos[0];
    s.aim[1] = dc::game::BombInfo.pos[2];
    s.aiming = dc::game::BombInfo.aiming;
    return s;
}

void BodyItemSay(const BodyItemSeen &was, const BodyItemSeen &now) {
    constexpr float kDrinkFrame[6] = {628.0f, 474.0f, 285.0f, 474.0f, 474.0f, 474.0f}; // (BattleActionDrink's, told only)
    const int       p = coop::PlayerToWire(coop::BodyPlayerNo()); // (the lines' number)
    const long long tick = (long long) NetplayLinkTick();
    const int       life = UserStatus->hp[now.chara], most = UserStatus->max_hp[now.chara];

    if (was.act != 3 && now.act == 3) {
        std::printf("coop: P%d drinks item %d (retail's drink motion) at link tick %lld\n", p, was.item, tick);
    }
    if (was.act != 2 && now.act == 2) {
        std::fprintf(stderr, "coop-p2throw: begin item %d (%s) at link tick %lld, aim (%.0f %.0f)\n", was.item, now.aiming ? "aiming" : "at her lock", tick, now.aim[0], now.aim[1]);
    }
    // (BattleActionDrink's own windows: each tick in one plays its sound, so a step of 0.2 plays it twice, as the game's player's does)
    if (now.act == 3 && now.time >= kDrinkFrame[now.chara] && now.time < kDrinkFrame[now.chara] + 0.3f) {
        std::printf("coop: P%d's drink sound at frame %.1f\n", p, now.time);
    }
    if (now.act == 3 && now.time >= kDrinkFrame[now.chara] + 10.0f && now.time < kDrinkFrame[now.chara] + 10.3f) {
        std::printf("coop: P%d drink glow, item %d\n", p, was.item);
    }
    if (was.slot == now.slot && was.item >= 0 && (now.item != was.item || now.qty < was.qty)) {
        const int left = now.item == was.item ? now.qty : 0;

        if (was.act == 2) {
            const float dx = was.aim[0] - dc::game::CharaMain.pos[0], dz = was.aim[1] - dc::game::CharaMain.pos[2];

            float hand[4] = {dc::game::CharaMain.pos[0], dc::game::CharaMain.pos[1], dc::game::CharaMain.pos[2], 1.0f};
            float offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};

            if (CFrame *item = dc::game::CharaMain.frame != nullptr ? dc::game::CharaMain.frame->SearchFrame((char *) "item") : nullptr; item != nullptr) {
                item->GetWorldPosition(hand, offset); // (where retail's throw left from: BattleActionThlow's "item" frame)
            }
            std::fprintf(stderr, "coop-p2throw: release item %d at link tick %lld, to (%.0f %.0f), %.0f from her, player %d's hand at (%.0f %.0f %.0f)\n", was.item,
                         tick, was.aim[0], was.aim[1], std::sqrt(dx * dx + dz * dz), p, hand[0], hand[1], hand[2]);
            std::printf("coop: P%d used item %d (throw, retail's wind-up), %d left, life %d/%d\n", p, was.item, left, life, most);
        } else {
            if (was.kind == dc::game::ACTIVE_ITEM_EAT) {
                std::printf("coop: P%d eat glow, item %d\n", p, was.item);
            }
            std::printf("coop: P%d used item %d (retail, swapped in), %d left, life %d/%d\n", p, was.item, left, life, most);
        }
    }
    static const bool trace = TestEnvOn("DC_COOP_TEST_FEATHER_TRACE"); // (x-p2feather-run: its slot's uses as its feather spends them)
    if (trace && was.slot == now.slot && now.vol != was.vol && was.item >= 0) {
        std::fprintf(stderr, "coop-test: P%d quick slot %d (item %d x%d) has %d uses left at link tick %lld\n", p, now.slot, was.item, now.qty, now.vol, tick);
    }
}


void ThirstBiteSay() {
    std::printf("coop: P%d thirst costs a point of life, %d/%d\n", coop::BodyPlayerNo().n(), (int) UserStatus->next_hp[UserStatus->cur_chara],
                (int) UserStatus->max_hp[UserStatus->cur_chara]);
}

bool SpeedBoosted() {
    return ActorBoosted(CurSlot()); // root1 step 9: its feather is its step's (BtBySpeedFlag, its own)
}


int UsableItems(int *out, int max) {
    const ITEM_PACK &pack = PartnerPack(); // coop-inventory: P2's own bag
    int              count = 0;

    for (int i = 0; i < pack.num && i < 103 && count < max; i++) {
        int item = pack.item[i];

        if (UseOf(item) == ITEM_USE_NONE || std::find(out, out + count, item) != out + count) {
            continue;
        }

        out[count++] = item;
    }

    return count;
}

int ItemCount(int item) {
    // coop-inventory: P2's own bag, its quick-use slots counted.
    return BagCount(item);
}

int WeaponSlots(int *out, int max) {
    int chara = CurBody().loaded_chara;
    int count = 0;

    for (int slot = 0; slot < 11 && count < max; slot++) {
        if (UserStatus->chara_weapons[chara][slot].item_no > 0) {
            out[count++] = slot;
        }
    }

    return count;
}

} // namespace coop

using namespace coop;

static void DrawShotsOne();

// coop-six wave 2d: every body's shots, aim and lock corners: the partner body's, then each test seat's in its BodyScope.
void CoopDrawShots() {
    CoopPerfScope perf(kCoopPerfDraw); // coop: perf

    DrawEachBody([](bool, void *) { // (R3 S11: every body in its own scope, coop_core.cpp; the game's player's are the game's)
        if (!ScopeIsResident()) {
            DrawShotsOne();
        }
    }, nullptr);
    DrawBodyWeaponFx(); // root1 step 5: the bodies' trails (their own records, coop_party.cpp)
    DrawBodyShots();    // root1 step 6: their shots, each with its own weapon
}

static void DrawShotsOne() {
    if (!CurBody().visible) {
        return;
    }

    // CSHOT::draw's sprite: the cell of basefx01 the character's slingshot ammunition picks.
    int                chara = CurBody().loaded_chara;
    const WEAPON_HAVE *weapon = EquippedWeapon(chara);
    int                cell = chara == CHARA_XIAO && weapon != nullptr ? std::max(0, weapon->item_no - 300) : 0;

    for (int i = 0; i < kShots; i++) {
        Shot &shot = CurBody().shots[i];

        if (shot.life <= 0) {
            continue;
        }

        // Osmond's bullets fly unseen, as CSHOT_MACHINGUN's do, but for a spark of basefx00 at the tip.
        if (chara == CHARA_OSMOND) {
            set3DCellModel(shot.pos, (char *) "basefx00", 2.5f * CurCombat().shot_scale[i], 0, 0x70, 0x10, 0x10, 0x80);
        } else {
            set3DCellModel(shot.pos, (char *) "basefx01", CurCombat().shot_scale[i] * (chara == CHARA_RUBY ? 1.6f : 1.0f), (cell % 4) << 5,
                           (cell / 4) << 5, 32, 32, 128);
        }
    }

    for (Throw &thrown : CurCombat().throws) {
        if (thrown.life > 0) {
            set3DCellModel(thrown.pos, (char *) "basefx01", 1.5f, 0, 0, 32, 32, 128);
        }
    }

    // The partner's heal sparkle, as CHealEffect::Draw draws the player's, around the partner (Draw
    // itself centres it on the player).
    if (g_heal.active != 0) {
        CTexture *texture = TexManager.GetTexture("basefx00", -1); // CHealEffect::Draw's (HealEffectTextureName at 6ec3b808)

        sceVu0CopyVector(g_heal.position, CurBody().pos);
        g_heal_drawn_at[0] = CurBody().pos[0];
        g_heal_drawn_at[1] = CurBody().pos[1];
        g_heal_drawn_at[2] = CurBody().pos[2];

        for (int i = 0; i < 32; i++) {
            if (g_heal.phase[i] < PI) {
                float world[4] = {g_heal.position[0] + g_heal.particle_offset[i][0], g_heal.position[1] + g_heal.particle_offset[i][1],
                                  g_heal.position[2] + g_heal.particle_offset[i][2], 1.0f};

                BtSet3DCellModel(world, texture, g_heal.size[i], 0x10, 0, 0x20, 0x20, (int) g_heal.alpha[i]);
            }
        }
    }

    // coop-p2throw: her throw's landing point, retail's bomb cursor (BombInfo.aiming's), on both copies (root1 step 9: its own BombInfo).
    if (BodyAct().action_on == 2 && ActorBomb(CurSlot()).aiming && bombCursorFrame != nullptr) {
        float at[4] = {ActorBomb(CurSlot()).pos[0], ActorBomb(CurSlot()).pos[1], ActorBomb(CurSlot()).pos[2], 1.0f};

        bombCursorFrame->SetPosition(at);
        MGDraw(bombCursorFrame);
    }

    // Aiming a shot, a line of dots along its way.
    if (CurCombat().aiming && Ranged(chara)) {
        float flat = cosf(CurCombat().aim_pitch);
        float dot[4];

        for (int i = 1; i <= 10; i++) {
            dot[0] = CurBody().pos[0] + 12.0f * i * flat * sinf(CurCombat().aim_yaw);
            dot[1] = CurBody().pos[1] + 10.0f + 12.0f * i * sinf(CurCombat().aim_pitch);
            dot[2] = CurBody().pos[2] + 12.0f * i * flat * cosf(CurCombat().aim_yaw);
            dot[3] = 1.0f;
            set3DCellModel(dot, (char *) "basefx01", 0.4f, 0, 0, 32, 32, 96);
        }
    }

    // The partner's lock-on cursor: DrawtargetCursor's four corners round the monster, tinted dim so it
    // reads apart from the player's. coop-lockhud: on her own copy at full strength, and on the player's
    // only while the monster is near him (LockHudPartnerCursor).
    float at[4];

    if (!LockPoint(at)) {
        return;
    }

    int alpha = LockHudPartnerCursor(CurLock());

    if (alpha != 0) {
        // coop-lockon1118: sized by her count, as setTargetCursor sizes his (12 + count by 6 + count / 2): it closes in on a new lock
        // and opens out as the lock slips (it was a still 14 by 7).
        const float count = CurLockCursor();

        // coop-six: tinted in the body's player's colour (the partner body's player as its code names it, 2; players 3-6 their own)
        const coop::MaybePlayer tint = !LockHudP2Teal() ? coop::MaybePlayer(coop::kHost) : coop::MaybePlayer(coop::BodyPlayerNo());

        DrawLockCorners(at, (12.0f + count) * NowMonstorUnit->monster[CurLock()].lockon_scale_x,
                        (6.0f + count / 2.0f) * NowMonstorUnit->monster[CurLock()].lockon_scale_y, alpha, tint);
        // (test hook DC_COOP_TEST_MAP_BODIES: once a player, a body of players 3-6 drawn locked on, and the tint it drew in)
        if (COOP_LOCAL_FN(log) static int said = 0; CurSlot() >= 2 && (said & (1 << CurSlot())) == 0 && TestEnvOn("DC_COOP_TEST_MAP_BODIES")) {
            said |= 1 << CurSlot();
            std::fprintf(stderr, "coop-six: player %d's lock corners drawn on monster %d in %s\n", CurSlot() + 1, CurLock(),
                         tint.joiner() ? PlayerColourName(tint) : "retail's untinted grey");
        }
    }
}

// The trap a chest the partner opened springs (event scripts 0xF and 0x10, coop_interact): its bomb and
// its ailment go off where the partner stands and on the partner, not on the player. The flag is set
// when the partner starts the script and dropped once play (and pad 2) is back.
namespace dc::game {
extern s32 gameTask;         // ps2/src/dun/gameloop.cpp (gaps2)
extern const std::array<s32, 6> defWeapon__6; // game/dun/gameloop.cpp: each member's broken starter weapon (gaps2)
} // namespace dc::game

namespace coop {

bool g_trap_by_partner = false;
// R2 5c (Jep 11-28): a trap the partner opened goes off at the partner: set by the box's step, read by the trap's script ticks later
// (gameTask script), every copy alike.
COOP_SHARED(g_trap_by_partner);

void TrapOpenedByPartner() {
    g_trap_by_partner = !Mutated("trap");
}

// coop: gaps2
// Retail's trap circles test only where the player stands (CDungeonMap::DistTrapCircle) and act on the
// controlled character (Run_TrapCircle, ps2/src/dun/gameloop.cpp). This is the same for the partner:
// within 5 units of a ready circle (state 1) it goes off (state 2, StepTrapCircle plays it out), with
// the circle's message and sound, on the partner's member: Stamina on its own ailments, the weapon
// circles (ABS full, WHP up, cure, down, quarter, stat down) on its own equipped weapon, money up and
// down on its purse, all monsters' stamina as retail. A member whose weapon is its broken starter gets
// Stamina, as retail gives the player. DC_COOP_MUTATE=trapcircle leaves the circles to the player.
// coop-six6 (wave 6 #4): the body in scope's (players 3-6's too: their member, weapon, bag and screen); stepped in each body's walk.

void PartnerTrapCircle() {
    int chara = CurBody().loaded_chara;

    if (Mutated("trapcircle") || chara < 0 || chara >= 6 || NowDngMap == nullptr || gameTask != GAME_TASK_PLAY) {
        return;
    }

    MAP_TRAP_CIRCLE *trap = nullptr;

    for (MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
        if (circle.state == 1 && DistVector(circle.pos, CurBody().pos) <= 5.0f) {
            circle.state = 2;
            trap = &circle;
            break;
        }
    }

    if (trap == nullptr) {
        return;
    }

    WEAPON_HAVE *weapon = (WEAPON_HAVE *) EquippedWeapon(chara);
    int          kind = trap->kind;
    int          element = -1;
    int          se = 0;
    int          gilda = PartnerGilda();

    if (weapon != nullptr && (weapon->item_no == defWeapon__6[chara] || weapon->item_no == defWeapon__6[chara] + 1)) {
        kind = TRAP_CIRCLE_STAMINA;
    }

    switch (kind) {
        case TRAP_CIRCLE_STAMINA:
            PartnerSetAilment(AILMENT_STAMINA);
            se = 0xE1;
            break;
        case TRAP_CIRCLE_MONEY_UP:
            PartnerSetGilda(gilda + (int) (gilda * 1.2f) + 10);
            se = 0xE1;
            break;
        case TRAP_CIRCLE_ABS_FULL:
            element = RGATE_ABS_FULL;
            se = 0xE1;
            break;
        case TRAP_CIRCLE_WHP_UP:
            element = RGATE_WHP_UP;
            se = 0xE1;
            break;
        case TRAP_CIRCLE_WHP_CURE:
            element = RGATE_WHP_CURE;
            se = 0xE1;
            break;
        case TRAP_CIRCLE_ALL_MONSTER_STAMINA:
            NowMonstorUnit->AllBin2();
            se = 0xE2;
            break;
        case TRAP_CIRCLE_MONEY_DOWN:
            PartnerSetGilda((int) (gilda - 0.2f * gilda));
            se = 0xE2;
            break;
        case TRAP_CIRCLE_STAT_DOWN:
            element = RGATE_STAT_DOWN;
            se = 0xE2;
            break;
        case TRAP_CIRCLE_WHP_DOWN:
            element = RGATE_WHP_DOWN;
            se = 0xE2;
            break;
        case TRAP_CIRCLE_WHP_QUARTER:
            element = RGATE_WHP_QUARTER;
            se = 0xE2;
            break;
    }

    if (element != -1 && weapon != nullptr) {
        WeaponDataChangeByRGate(weapon, element);
    }

    SndSePlay(se, -1, 0);
    {
        MessageBy by(coop::BodyPlayerNo()); // coop-itemprompt: on its player's screen only (coop-six6: players 3-6's too)
        SetSystemMes(kind + 0x12C, 0x96, MES_POS_BOTTOM, 0, NULL, NULL);
    }
    DngMessMan.hide_timer = 0x96;
    std::printf("coop: P%d springs trap circle kind %d (as %d) at (%.0f %.0f %.0f)\n", coop::BodyPlayerNo().n(), trap->kind, kind, trap->pos[0], trap->pos[1],
                trap->pos[2]);
    std::fprintf(stderr, "coop: P%d springs trap circle %d kind %d (as %d) at link tick %lld\n", coop::BodyPlayerNo().n(), (int) (trap - NowDngMap->trap_circle), trap->kind,
                 kind, (long long) NetplayLinkTick());
}

} // namespace coop

namespace {

int TrapStackInt(RS_STACKDATA *argument) {
    return argument->type == RS_FLOAT ? (int) argument->f : argument->i;
}

} // namespace

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _BOM_SET(RS_STACKDATA *stack, int argument_count) {
    sceVu0FVECTOR pos;
    sceVu0FVECTOR push = {0.0f, 0.0f, 1.0f, 1.0f};
    sceVu0FVECTOR direction;

    // coop: combat (the partner's trap goes off at the partner)
    sceVu0CopyVector(pos, coop::g_trap_by_partner ? coop::CurBody().pos : CharaMain.pos);
    pos[1] += 16.0f;
    pos[2] -= 3.0f;
    int bomb = SetBombEffect(pos, 1, selectMapNo * 20 + 20, 0.8f);

    if (bomb != -1) {
        CCollisionData *collision = NowColData;
        sceVu0Normalize(direction, push);
        sceVu0ScaleVectorXYZ(collision->hit[bomb].velocity, direction, 0.8f);
    }

    BtActStatus.event_block_frames = 30;
    return 1;
}
} // namespace dc::game

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _SET_STATUS_ERR(RS_STACKDATA *stack, int argument_count) {
    sceVu0FVECTOR pos;

    // coop: combat (the partner's trap ails the partner)
    if (coop::g_trap_by_partner) {
        coop::PartnerSetAilment(TrapStackInt(stack));
        sceVu0CopyVector(pos, coop::CurBody().pos);
    } else {
        BtSetStatusErr(TrapStackInt(stack));
        sceVu0CopyVector(pos, CharaMain.pos);
    }

    pos[1] += 16.0f;
    NowColData->Set(pos, 2, 2, 5.0f, 0.0f, 1, 2, 0, 0);
    return 1;
}
} // namespace dc::game

// coop-menus: player 2's overlay (coop_menu.cpp) uses an item and equips a weapon as the panel does.
namespace coop {
} // namespace coop

namespace coop {

// The player's own down in co-op (Jep's rule): while the partner is up, a player with no life left
// does not end the run; it lies down as the partner does (the dead pose, no moving or acting, no hits)
// until player 2 uses a Revive Powder on it (half its life; coop-revive2), or, in debug mode only, after kDownTicks
// (3 s) with a quarter. When both are down the game's own death runs, to its game over
// and out of the dungeon. A Revival Powder still works first, as the game's death would use it.
namespace {

// R3 S3 (r3-design.md 8, Lane A): player r may revive the player in the game's globals (the resident, ResidentPlayer): any other
// player whose body plays here, the pair partner or a seat. DC_COOP_MUTATE=revive_two_only (twin): the seats never (as before six6).
bool ReviverPlays(int r) {
    return r != ResidentPlayer() && (Mutated("revive_two_only") ? r == NetplayPairPartner() : NetplayJoinerPlays(coop::PlayerFromWire(r))); // (coop-onepath S1)
}

// Whether a player who may revive the resident stands on this floor (RevivePlayerStands: its body up, with life).
// R3 S3: it read player 2's body outside any scope (CurBody(), slot 1) and the seats from player 3: with player 3 the pair partner
// (player 2 never linked, coop-stayer36b3) the resident's fall asked an empty slot and was the game's death while player 3 stood.
// DC_COOP_MUTATE=reviver_slot_two (twin): the old reads (slot 1's body, then the seats 3-6).
bool ReviverStands() {
    if (Mutated("reviver_slot_two")) {
        const Partner &two = g_bodies[PlayerSlot(2)]; // (the twin: player 2's body by number)
        bool up = two.visible && two.down == 0;

        for (const coop::PlayerNum reviver : coop::PlayersAfter(coop::FirstJoinerSeat())) { // (the twin: the seats 3-6)
            if (up) {
                break;
            }
            up = NetplaySeatPlays(reviver) && !Mutated("revive_two_only") && RevivePlayerStands(coop::PlayerToWire(reviver));
        }
        return up;
    }
    for (const coop::PlayerNum reviver : coop::Players()) {
        const int r = coop::PlayerToWire(reviver); // (the revive's int entries, by number)

        if (ReviverPlays(r) && RevivePlayerStands(r)) {
            return true;
        }
    }
    return false;
}

} // namespace

bool PlayerGoesDown() {
    // (the player in the game's globals lies down only while another player stands to revive him, any of the others (coop-six6 B7:
    // with player 2 down or gone but player 3 up, his fall was the game's death); ReviverStands)
    const bool others_up = ReviverStands();

    if (!Enabled() || !others_up || Mutated("p1down")) {
        return false;
    }

    if (((CDngStatusData *) UserStatus)->CheckActItemSlot(ITEM_REVIVAL_POWDER) != -1) {
        return false;
    }

    int chara = UserStatus->cur_chara;

    UserStatus->hp[chara] = 0;
    UserStatus->ailments[chara] = 0;
    UserStatus->ailment_frames[chara] = 0;
    LockOffTargte();
    ResidentOwn().down_ticks = kDownTicks;
    BtActStatus.movement_locked = 1;
    BtActStatus.can_act = 0;
    BtActStatus.action_on = 0;
    BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
    SndSePlay(SE_CHARA_KNOCKED_OUT, -1, 0);
    std::printf("coop: the player is down; P2 plays on\n");
    return true;
}

namespace {

void PlayerGetsUp(int life) {
    int chara = UserStatus->cur_chara;

    UserStatus->hp[chara] = (s16) std::max(1, life);
    UserStatus->next_hp[chara] = UserStatus->hp[chara];
    UserStatus->life_step[chara] = 0;
    ResidentOwn().down_ticks = 0;
    BtActStatus.movement_locked = 0;
    BtActStatus.can_act = 1;
    BtActStatus.motion_no = 0;
    // coop-p2hurt2: up as retail revives him (GAME_TASK_REVIVE_DONE): invincible 0xA0 and his model's red pulse over 160 draws
    // (it was 120 and no pulse); the partner's GetUp does the same for hers.
    BtActStatus.invincible_frames = kReviveInvincible;
    setUnitAmbientAnime(160.0f, 1.0f, 255.0f, 0.0f, 0.0f);
    std::fprintf(stderr, "coop-p2hurt2: player 1 up: invincible %d\n", (int) BtActStatus.invincible_frames);
    std::printf("coop: the player gets up, life %d/%d\n", (int) UserStatus->hp[chara], (int) UserStatus->max_hp[chara]);
}

} // namespace

int PlayerDownStep() {
    // coop-six6 (B7, D7): every player but the resident whose body is on the floor may revive him (ReviverPlays; R3 S3: the resident, not
    // player 1 by number: in a group apart without player 1 the game's player is the group's).
    const int resident = ResidentPlayer();

    if (ResidentOwn().down_ticks <= 0) {
        for (const coop::PlayerNum reviver : coop::Players()) {
            const int r = coop::PlayerToWire(reviver); // (the revive's int entries, by number)

            if (ReviverPlays(r)) {
                ReviveAsk(r, resident, false); // coop-revive: up some other way: no question left waiting
            }
        }
        return 0;
    }

    int chara = UserStatus->cur_chara;

    // Every player down: the game's own death, to its game over. (coop-six6: every player on the floor, players 3-6's bodies too; with two,
    // the partner down or gone as before.)
    if (!ReviverStands()) {
        ResidentOwn().down_ticks = 0;
        BtActStatus.movement_locked = 0;
        BtActStatus.can_act = 1;
        std::printf("coop: both players are down\n");
        return 2;
    }

    // coop-downrevive (DCO-513): a life given back while he lies down (another player's Revival Powder from its
    // Items page on his member: retail's ItemUseFunc, half the life) gets him up with it; the down's hold below set it back to 0 every
    // tick. DC_COOP_MUTATE=menurevive_down (twin): set back, as before.
    if (UserStatus->hp[chara] > 0 && !Mutated("menurevive_down")) {
        const int life = UserStatus->hp[chara];

        PlayerGetsUp(life);
        std::printf("coop-downrevive: player %d gets up: its life came back while down (life %d/%d)\n", resident, (int) UserStatus->hp[chara],
                    (int) UserStatus->max_hp[chara]);
        for (const coop::PlayerNum reviver : coop::Players()) {
            const int r = coop::PlayerToWire(reviver); // (the revive's int entries, by number)

            if (ReviverPlays(r)) {
                ReviveAsk(r, resident, false); // (no question left waiting)
            }
        }
        return 0;
    }

    UserStatus->hp[chara] = 0;
    BtActStatus.movement_locked = 1;
    BtActStatus.can_act = 0;
    BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);

    // coop-revivecross: the one rule the red mark reads too (near, up, and no nearer chest or door in reach of her Cross)
    // coop-revive2 (Jep 11-18): player 2 near asks with Cross whether to use a Revive Powder (coop_prompt.hpp); the free get-up after
    // kDownTicks (3 s) only in debug mode (ReviveFreeGetUp; DC_COOP_MUTATE=getup_base, the twin: in the base game too, as before).
    // coop-six6: any player near (players 3-6 too), one question at a time (the first to ask).
    int revived_by = 0;

    for (const coop::PlayerNum reviver : coop::Players()) {
        const int r = coop::PlayerToWire(reviver); // (the revive's int entries, by number)

        if (revived_by != 0) {
            break;
        }
        if (ReviverPlays(r) && ReviveAsk(r, resident, ReviveOffered(r, resident))) {
            revived_by = r;
        }
    }
    if (revived_by != 0) {
        PlayerGetsUp(UserStatus->max_hp[chara] / 2);
        std::printf("coop: P%d revives the player with a Revive Powder\n", revived_by);
    } else if ((ReviveFreeGetUp() || Mutated("getup_base")) && --ResidentOwn().down_ticks == 0) {
        PlayerGetsUp(UserStatus->max_hp[chara] / 4);
    }

    return 1;
}

bool PlayerLiesDown() {
    // (root1 step 7b: inside a body's step, the body's own down: the step's lying-down lines are every player's; it read the game's
    // player's, so a body walking while player 1 lay down could not turn)
    if (const int slot = ActorSwapped(); slot > 0) {
        return g_bodies[slot].down > 0 && !Mutated("p1spin");
    }
    return ResidentOwn().down_ticks > 0 && !Mutated("p1spin");
}

// coop-foldcombat (v0.3 same rules: one path for players 2-6): the down and the down menu asked player 2's body alone ("a player past 2
// has no body on a floor yet"), so a downed player 3-6 opened its whole menu, every page, and leaving by it never got it up; revive asked
// each player's own body by its own pair of rules (ReviveBodyPlays / ReviveBodySlot). One rule now, here (with coop_core's BodySlotOf), for all three. Its body is on
// the floor when its member is loaded and its body made (the simulation's word: the draw's visible flag is cleared mid-tick).
// DC_COOP_MUTATE=down_two_only (twin): players 3-6 never down, as before (revive_two_only: neither revived nor reviving, as before).
bool BodyPlays(coop::MaybePlayer player) {
    // (coop-sixlintdown: by its body slot's one rule, BodySlotPlays; the twin's seats out)
    // (R3 S3: every player but the resident, whose body is the game's globals: it was players 2-6 by number)
    return player.has() && player != coop::Resident() && BodySlotPlays(player.get().slot()) &&
           !(NetplaySeatPlays(player) && Mutated("revive_two_only"));
}

bool BodyPlays(int player) {
    return BodyPlays(coop::PlayerFromWire(player));
}

bool BodyDown(coop::MaybePlayer player) {
    if (!BodyPlays(player) || (player.get().slot() >= 2 && Mutated("down_two_only"))) { // (the twin: players 3-6 never down)
        return false;
    }
    const Partner &body = g_bodies[player.get().slot()];

    return BodyLoaded(player.get().slot()) && body.down > 0; // (coop-ownobjsweep: shared state)
}

bool BodyDown(int player) {
    return BodyDown(coop::PlayerFromWire(player));
}

bool PlayerDown(coop::MaybePlayer player) {
    if (!Enabled()) {
        return false;
    }
    return DownOf(player); // (R3 S3: the resident by his co-op down, every other player by its body: coop_player.cpp)
}

bool PlayerDown(int player) {
    return PlayerDown(coop::PlayerFromWire(player));
}

void DownPlayerLeaves(coop::PlayerNum player) {
    if (!PlayerDown(player) || UserStatus == nullptr) {
        return;
    }
    if (player == coop::Resident()) {
        PlayerGetsUp(UserStatus->max_hp[(int) UserStatus->cur_chara] / 4);
    } else {
        BodyScope body(PlayerSlot(player));

        PartnerUpToLeave(MaxLife() / 4);
    }
    std::printf("coop-downmenu: player %d, down, leaves the dungeon by the menu and gets up\n", player.n());
}

void DownPlayerLeaves(int player) {
    if (const coop::MaybePlayer who = coop::PlayerFromWire(player); who.has()) {
        DownPlayerLeaves(who.get());
    }
}

void DownTestTick() {
    static const char *spec = TestEnv("DC_COOP_TEST_DOWN");
    static const bool  trace = TestEnvOn("DC_COOP_TEST_DOWNTRACE");
    const long         now = (long) NetplayTestPressClock();
    int                who = 0;
    long               when = -1;

    // coop-gameover test hook (DC_COOP_TEST_GAMEOVER=1): debug mode off on every copy at press clock 1 (a test's --jump start turns it on, and
    // with it on the game over gets the party up again: GAME_TASK_DEAD_GAMEOVER's PAL debug branch), so the game over leaves as a player's does.
    if (static const bool gameover = TestEnvOn("DC_COOP_TEST_GAMEOVER"); gameover && now == 1 && DebugMode != 0) {
        DebugMode = 0;
        std::printf("coop-downmenu: test: debug mode off at press clock 1 (the game over leaves the floor)\n");
    }
    // (coop-gameover: P:T,P:T,... downs each player at its own clock)
    for (const char *at = spec; at != nullptr && UserStatus != nullptr; at = std::strchr(at, ','), at = at != nullptr ? at + 1 : nullptr) {
        if (std::sscanf(at, "%d:%ld", &who, &when) != 2 || now != when || (who = TestSeatOf(who)) < 1) { // (its player 2: the joiner, at its seat)
            continue;
        }
        if (who == ResidentPlayer() && !PlayerDown(who)) { // (R3 S3: the game's player, whoever it is)
            UserStatus->hp[(int) UserStatus->cur_chara] = 0;
            BtActStatus.invincible_frames = 0;
            std::printf("coop-downmenu: test: player %d goes down at press clock %ld: %s\n", who, now, PlayerGoesDown() ? "down" : "refused");
        } else if (who >= 1 && who <= kMaxPlayers && who != ResidentPlayer() && BodySlotPlays(PlayerSlot(who))) { // (each its own body)
            BodyScope body(PlayerSlot(who));

            if (CurBody().chara != nullptr && CurBody().down == 0) {
                SetLife(0);
                PartnerFalls("the downmenu test");
                std::printf("coop-downmenu: test: player %d goes down at press clock %ld: down\n", who, now);
            }
        }
    }

    if (!trace || now < 0 || now % 30 != 0 || NowMonstorUnit == nullptr) {
        return;
    }
    for (const coop::PlayerNum player : coop::Players()) {
        const bool resident = player == coop::Resident(); // (R3 S3: his lock is the game's; every other player's its own record)

        if (!resident && !g_bodies[PlayerSlot(player)].visible) {
            continue; // (no body on the floor)
        }
        const int lock = resident ? (lockOnTargetFlag != 0 ? (int) lockOnTargetNo : -1) : coop::ActorLock(PlayerSlot(player));
        const int ready = resident && lockOnTargetFlag == 0 ? (int) lockOnTargetNo : -1;
        int       after = 0;

        for (int i = 0; i < 16; i++) {
            after += NowMonstorUnit->monster[i].state == 2 && NowMonstorUnit->monster[i].hp > 0 && CoopMonsterTarget(i) == player.slot() ? 1 : 0;
        }
        std::printf("coop-downmenu: clock %ld player %d down %d lock %d ready %d monsters after it %d\n", now, player.n(), (int) PlayerDown(player), lock,
                    ready, after);
    }
    // coop-downtarget: and each awake monster, whom it goes after and how far it stands from each player.
    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state != 2 || NowMonstorUnit->monster[i].hp <= 0) {
            continue;
        }
        float at[4];

        NowMonstorUnit->chara[i][0].GetPosition(at);
        // (coop-onepath S2: the other is the one beside the game's player, its number said; it was player 2's by number)
        const int      other_slot = coop::BesidePlayer().slot();
        Partner       &other = g_bodies[other_slot];

        std::printf("coop-downmenu: clock %ld monster %d after player %d, %.0f from player 1, %.0f from player %d (wakes at %.0f)\n", now, i,
                    CoopMonsterTarget(i) + 1, DistVector(at, CharaMain.pos), other.visible ? DistVector(at, other.pos) : -1.0f,
                    other_slot + 1, NowMonstorUnit->monster[i].clip_distance);
    }
}

bool BothDown() {
    // (R3 lane D, Jep 11-28: its readers run only once the game over is under way: the dead task, its message and its way out follow
    // PlayerDownStep's ReviverStands, which counts every player. coop-onepath S2: every joiner's body that plays, none standing; it was
    // player 2's record, slot 1, by number.)
    int loaded = 0;

    for (const coop::PlayerNum joiner : coop::Joiners()) {
        const Partner &body = g_bodies[joiner.slot()];

        if (BodySlotPlays(joiner.slot()) && body.loaded_chara >= 0) {
            if (body.down == 0 && body.visible) {
                return false;
            }
            loaded++;
        }
    }
    return Enabled() && loaded > 0 && !Mutated("bothdown");
}

} // namespace coop

// coop-kojoin: P2 came to the floor of a knocked-out P1. Apart, alone on it, his knockout ran the game's own way, to the
// member change ("Use Stand-in Powder / Leave"); once she is linked there with him, the co-op down rule holds instead: he
// lies down and she plays on. His knockout's member change asks this each tick (DunMoveChara's GAME_TASK_DEAD_CHANGE_CHARA
// and its menu's key step, CharaChangeKey): true ends it as a cancel does, and the game's own check of his life then takes
// him down (coop::PlayerGoesDown). The same game state on both copies, so the same tick on both. Before this, her copy
// showed his menu over black (the menu draws over a frame the game captured as it opened, and her copy never drew that
// frame) and her Xiao never came. (R3, Jep 11-27: its twin ko_stays is gone: no row ever went red under it; the case needs player 1
// knocked out alone, the game's member menu up, and then a join, which no fixture stages.)
bool CoopKnockoutEndsForPartner() {
    using namespace coop;

    if (!Enabled() || (gameTask != GAME_TASK_DEAD_CHANGE_CHARA && gameTask != GAME_TASK_CHARA_SELECT_LOOP) || UserStatus == nullptr ||
        UserStatus->hp[UserStatus->cur_chara] > 0 || !NetplayConfigured() || CoopWorldsPairApart() || !NetplayPartnerLinked() ||
        // (R3 S3: it read slot 1 outside any scope, player 2's whoever linked. coop-onepath S2: a player who may revive him stands,
        // ReviverStands, every joiner alike; it was the pair partner's body alone)
        !ReviverStands()) {
        return false;
    }

    std::fprintf(stderr, "coop: P2 is here with the knocked-out player: his member change ends (task %d), he lies down\n", (int) gameTask);
    return true;
}

namespace coop {

// coop-pt1111b (item 14, DC_COOP_DEBUG): a thunder hit's bolts as this copy drew them (weaponelement.cpp's Draw_Thunder), summed
// over its frames and said once every 30 frames it drew any: how many it drew, how many had an end behind this copy's view and
// how many of those it drew all the same (0 unless DC_COOP_MUTATE=bolts_behind, retail's). The rows read it.
void ElementBoltsDrawn(int kind, int drawn, int behind, int behind_drawn, const float *at) {
    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static int        frames = 0, total = 0, behind_total = 0, behind_drawn_total = 0;

    if (!debug || drawn + behind == 0) {
        return;
    }
    frames++;
    total += drawn;
    behind_total += behind;
    behind_drawn_total += behind_drawn;
    if (frames == 1 || frames % 30 == 0) {
        std::fprintf(stderr, "coop-fx: p%d element %d bolts at (%.0f %.0f %.0f) over %d frames: drawn %d, an end behind the view %d, of those drawn %d\n",
                     coop::LinkPlayer().n(), kind, at[0], at[1], at[2], frames, total, behind_total, behind_drawn_total);
