// coop_combat.cpp's part: using and throwing items. Included by coop_combat.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

void StartCharge() {
    int chara = CurBody().loaded_chara;

    CurCombat().charging = true;
    CurCombat().charge_ticks = 0;
    CurCombat().charge_level = 0;
    CurGauge() = 0.0f; // a charge spends the whole gauge, as the player's (ToanKey_Play's action 14)

    if (chara == CHARA_XIAO && HasMotion(kXiaoHoldMotion)) {
        PlayMotion(kXiaoHoldMotion, 0);
    } else if (chara == CHARA_RUBY && HasMotion(kRubyChargeMotion)) {
        PlayMotion(kRubyChargeMotion, 0);
        CurCombat().ruby_charge_time = 0;
        ChargeLightOn(CurBody().chara);
    } else if (!Ranged(chara) && HasMotion(kChargeMotion)) {
        PlayMotion(kChargeMotion, 0);
    }
}

} // namespace

const WEAPON_HAVE *EquippedWeapon(int chara) {
    if (chara < 0 || chara >= 6) {
        return nullptr;
    }

    int slot = UserStatus->equipped_weapon_slot[chara];

    if (slot < 0 || slot >= 11 || UserStatus->chara_weapons[chara][slot].item_no <= 0) {
        return nullptr;
    }

    return &UserStatus->chara_weapons[chara][slot];
}

// The weapon a member starts with: a stand-in that has not joined swings that one's base attack.
int StarterWeapon(int chara) {
    static const int kStarter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                    ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};

    return chara >= 0 && chara < 6 ? kStarter[chara] : -1;
}

// A blow's damage before the charge: the partner's own weapon as the player's key or battle action
// takes it (ToanKey_Play and BattleActionPlay_Jinn the attack, BattleActionShotRuby and
// BattleActionPlay_Ozumond half the attack and half the magic), or the starting weapon's for a
// member with none. Never the controlled character's weapon (NowWeaponHave).
int BaseAttack(int chara) {
    if (Mutated("stats")) {
        chara = UserStatus->cur_chara;
    }

    const WEAPON_HAVE *weapon = EquippedWeapon(chara);
    int                attack = 0;
    int                magic = 0;

    if (weapon != nullptr) {
        attack = weapon->attack;
        magic = weapon->magic;
    } else if (const COM_ITEM_INFO *info = GetCommonItemInfo(StarterWeapon(chara))) {
        // WeaponList is indexed by the item's table index, as the menus look it up (menu_draw.cpp).
        if (const WEAPON_DATA *data = GetWeaponDataInfo((s32) info->index)) {
            attack = data->attack;
            magic = data->magic;
        }
    }

    int damage = chara == CHARA_RUBY || chara == CHARA_OSMOND ? (attack >> 1) + (magic >> 1) : attack;

    return damage > 0 ? damage : 1;
}

// Stamina (AILMENT_STAMINA, from a Stamina Drink) doubles a member's damage and its guard, as
// StatusErrCheck does the player's; the partner's comes from its own ailments in the save.
bool Stamina(int chara) {
    return chara >= 0 && chara < 6 && (UserStatus->ailments[chara] & AILMENT_STAMINA) != 0;
}

// The defence a monster's hit on the partner is reduced by: its own, doubled by its own stamina.
int Guard(int chara) {
    if (Mutated("stats")) {
        chara = UserStatus->cur_chara;
    }

    return UserStatus->defense[chara] * (Stamina(chara) ? 2 : 1);
}

int Damage() {
    int chara = CurBody().loaded_chara;
    int damage = BaseAttack(chara) * (Stamina(chara) ? 2 : 1) + (Mutated("desync") ? 1 : 0);

    return (int) ((float) damage * CurCombat().scale);
}

// R3 S4: player p's member (the game's player's own, or its body's loaded one).
static int AilingMember(int player) {
    if (player == ResidentPlayer()) {
        return UserStatus->cur_chara;
    }
    return player >= 1 && player <= kMaxPlayers ? g_bodies[PlayerSlot(player)].loaded_chara : -1;
}

void PartnerSetAilment(int player, int status) {
    int chara = AilingMember(player);

    if (chara < 0 || chara >= 6 || Mutated("ailment")) {
        return;
    }

    s32 &ailments = UserStatus->ailments[chara];

    // BtSetStatusErr's rules, for the partner's member.
    switch (status) {
        case AILMENT_FREEZE:
            ailments |= status;
            ailments &= ~(AILMENT_STAMINA | AILMENT_POISON | AILMENT_GOO);
            UserStatus->ailment_frames[chara] = 300;
            SndSePlay(SE_STATUS_AILMENT, -1, 0);
            break;
        case AILMENT_STAMINA:
            if ((ailments & AILMENT_FREEZE) == 0) {
                ailments |= status;
                UserStatus->ailment_frames[chara] = 1800;
            }

            break;
        case AILMENT_POISON:
            if ((ailments & (AILMENT_FREEZE | AILMENT_STAMINA)) == 0) {
                ailments |= status;
                ailments &= ~AILMENT_GOO;
                SndSePlay(SE_STATUS_AILMENT, -1, 0);
            }

            break;
        case AILMENT_CURSE:
            ailments |= status;
            SndSePlay(SE_STATUS_AILMENT, -1, 0);
            break;
        case AILMENT_GOO:
            if ((ailments & (AILMENT_FREEZE | AILMENT_STAMINA | AILMENT_POISON)) == 0) {
                ailments |= status;
                SndSePlay(SE_STATUS_AILMENT, -1, 0);
            }

            break;
    }

    std::printf("coop: P%d ailment %#x, now %#x\n", player, status, (unsigned) ailments);
}

bool PartnerAilment(int player, int status) {
    int chara = AilingMember(player);

    return chara >= 0 && chara < 6 && (UserStatus->ailments[chara] & status) != 0;
}

// (the body in scope's: BodyPlayer)
void PartnerSetAilment(int status) {
    PartnerSetAilment(coop::PlayerToWire(coop::BodyPlayerNo()), status); // (the ailing member's read: by number)
}

bool PartnerAilment(int status) {
    return PartnerAilment(coop::PlayerToWire(coop::BodyPlayerNo()), status);
}

// coop-six wave 2d: a hit's owner is its maker's member, and no two players hold one member, so the member names the body: the
// slot of the body on the floor playing owner (the partner body's 1 as PartnerHit always answered; players 3-6's 2-5 while test
// seats play them), or -1 for the game's player's own.
int HitBodySlot(int owner) {
    if (!Enabled() || owner < 0 || owner == UserStatus->cur_chara) {
        return -1;
    }
    for (const coop::PlayerNum joiner : coop::Joiners()) {
        const int      slot = PlayerSlot(joiner);
        const Partner &body = g_bodies[slot];

        if (body.visible && body.loaded_chara == owner && BodySlotPlays(slot) && !(NetplaySeatPlays(joiner) && Mutated("bodies_two_only"))) {
            return slot;
        }
    }
    return -1;
}

int PartnerWeaponWear(float amount, int kind) {
    static const int kDefault[6] = {ITEM_WEAPON_DAGGER_BROKEN,     ITEM_WEAPON_WOODENSLINGSHOT_BROKEN, ITEM_WEAPON_MALLET_BROKEN,
                                    ITEM_WEAPON_GOLD_RING_BROKEN, ITEM_WEAPON_FIGHTING_STICK_BROKEN,  ITEM_WEAPON_MACHINE_GUN_BROKEN};
    int chara = CurBody().loaded_chara;

    if (chara < 0 || chara >= 6 || EquippedWeapon(chara) == nullptr || Mutated("wear")) {
        return 0;
    }

    // coop-actorswap: retail's own wear (BattleSubWeaponDmg) with her swapped in: her weapon worn by its attachments'
    // endurance, its auto-repair powder, its break and swap, and the "about to break" messages at a tenth and a twentieth
    // (Jep's playtest item 19: she had no warning), shown on her screen. DC_COOP_MUTATE=actorswap_wear_off: the copy below (twin).
    if (ActorPorted("wear")) {
        const WEAPON_HAVE &before = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];
        const int          item = before.item_no;
        const float        durability = before.durability_f;
        int                broke = 0;

        // coop-six6 (wave 6 #3): the body's own actor entry (players 3-6's slot), so its hit wears its own member's weapon and its messages
        // and sounds are its player's. Entry 1 for every body before: player 3's hits wore player 2's member's weapon and told her.
        // DC_COOP_MUTATE=wear_partner_slot (twin): entry 1, as before.
        if (ActorSwap swap(Mutated("wear_partner_slot") ? 1 : CurSlot(), "wear"); swap.in()) {
            broke = BattleSubWeaponDmg(amount, kind);
        }

        const WEAPON_HAVE &now = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];

        if (now.durability_f != durability || now.item_no != item) {
            CurCombat().wear_ticks++;
        }
        if (broke != 0) {
            CurCombat().breaks++;
            std::printf("coop: P%d's weapon %d broke\n", coop::BodyPlayerNo().n(), item);
        }

        return broke;
    }

    WEAPON_HAVE *weapon = &UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];
    int          default_weapon = kDefault[chara];

    if (weapon->item_no == ITEM_WEAPON_SERPENT_SWORD && SaveData->GetGameFlag(0x30) == 0) {
        return 0;
    }

    if ((weapon->flags & 0x200) != 0) {
        amount *= 0.5f;
    }

    if ((weapon->flags & 0x100) != 0) {
        amount *= 2.0f;
    }

    if (weapon->item_no == default_weapon) {
        return 0;
    }

    weapon->durability_f -= (1.5f - 0.01f * weapon->endurance) * amount + 0.1f * kind;
    CurCombat().wear_ticks++;

    if (weapon->durability_f <= 0.0f) {
        int powder = ((CDngStatusData *) UserStatus)->CheckActItemSlot(ITEM_AUTO_REPAIR_POWDER);

        if (powder != -1) {
            DelActiveItem(powder + 1);
            weapon->durability_f = weapon->durability;
            DngMessMan.message = 0xBC;
            DngMessMan.timer = 0xF0;
            DngMessMan.steev_window = false;
            DngMesBy(coop::BodyPlayerNo()); // coop-itemprompt: on its player's screen only
            SndSePlay(SE_WEAPON_REPAIR, -1, 0);
            return 0;
        }
    }

    if (weapon->durability_f > 0.0f) {
        return 0;
    }

    // Broken, as BattleSubWeaponDmg breaks the player's: the member's first weapon turns into its broken
    // default; any other goes, and the default (or the first weapon) is taken up.
    weapon->durability_f = 0.0f;
    SndSePlay(SE_WEAPON_BREAK, -1, 0);
    CurCombat().breaks++;
    std::printf("coop: P%d's weapon %d broke\n", coop::BodyPlayerNo().n(), weapon->item_no);

    if (weapon->item_no == default_weapon + 1) {
        DngMessMan.insert_mes_1 = GetCommonItemDataSystemMsg(weapon->item_no);
        DngMessMan.insert_value_1 = weapon->level;
        DngMessMan.message = 0xA1;
        DngMessMan.timer = 0x1E0;
        DngMessMan.steev_window = false;
        DngMesBy(coop::BodyPlayerNo()); // coop-itemprompt: on its player's screen only
        WepDataListToHaveCopy(default_weapon, weapon);
        weapon->durability_f = 0.0f;
        return 1;
    }

    WEAPON_HAVE *replacement = UserStatus->chara_weapons[chara];

    for (int slot = 0; slot < 10; replacement++, slot++) {
        if (replacement->item_no == default_weapon || replacement->item_no == default_weapon + 1) {
            UserStatus->equipped_weapon_slot[chara] = (s8) slot;
            DngMessMan.insert_mes_1 = GetCommonItemDataSystemMsg(weapon->item_no);
            DngMessMan.insert_value_1 = weapon->level;
            DngMessMan.insert_mes_2 = GetCommonItemDataSystemMsg(replacement->item_no);
            DngMessMan.insert_value_2 = replacement->level;
            DngMessMan.message = 0xA0;
            DngMessMan.timer = 0x1E0;
            DngMessMan.steev_window = false;
            DngMesBy(coop::BodyPlayerNo()); // coop-itemprompt: on its player's screen only

            if (chara == CHARA_RUBY && replacement->item_no == default_weapon + 1) {
                replacement->best_elem = 0;
            }

            weapon->item_no = -1;
            return 2;
        }
    }

    weapon->item_no = -1;
    return 2;
}

// Gives one of the partner's hits its own weapon's element, monster bonuses and special flags, as
// basic_damage gives the player's theirs, and its character as the owner, as each character's own
// attacks carry theirs, so a monster it finishes records it as last_attacker and StepKills gives its
// weapon the ABS. attack_no stays -1, so no weapon wears from it (CheckDmg wears the controlled
// character's on attack 0); the water-on-kill flag (0x10) is left to StepKills, since the game's own
// kill code would give the water to the controlled character.
// G11b (same rules for everyone, found by G11's #16 reading 11-30): tagged as retail tags the game's player's: a member's switch
// (dungeoneventman.cpp CheckCollisionDataHit: hit.owner == its member, and its attack when it names one) opens only to that member's
// own special or shot, never a plain blow (retail's blows carry owner -1). Every co-op blow carried owner = its member, so player 2 as
// Goro opened Goro's switches with a plain swing, and no attack number, so players 2-6 as Ungaga never opened Ungaga's (its attack 2,
// his special's shot). Now a blow is kBodyMeleeOwner + its member (no switch's member; HitMember reads it back for the kill's credit,
// the ABS, a steal and the wear), its special and its shot the member with retail's numbers where a switch reads one (Ungaga's special
// 2; Xiao's shot 0, Ruby's her weapon's element, Osmond's 6; else -1, so no weapon wears more than before). DC_COOP_MUTATE=hit_tags_plain
// (twin): every hit the member with attack -1, as before.
int HitMember(int owner) {
    return owner >= kBodyMeleeOwner && owner < kBodyMeleeOwner + 6 ? owner - kBodyMeleeOwner : owner;
}

// G15 (Jep 12-01, playtest 2 #16, design G11-estimate16.md "the rule per spot"): game.coop_member_spots_any (the host's, shared by the
// Hello and kCmdSetting, default off). Retail's member switches open only to that member's own tagged hits (owner its member: retail's
// plain blows carry -1, a co-op body's kBodyMeleeOwner + its member, MarkHit; specials and shots their member). With the option on and
// the switch's member joined, any player's tagged hit opens it by that member's rule, the rest of retail's test as it is (the radius,
// the switch's own state): Ruby's (chara 3, key = the floor's element BtRubyDoorKey) a hit carrying that element (its weapon's best
// element, hit.flags, as retail tags every special and shot); Goro's (chara 2, key -1) any special or shot; Ungaga's (chara 4, key 2, his
// held special's shot) any ranged shot: Xiao's (1), Ruby's (3), Osmond's (5) and Ungaga's own (4, attack 2). Every copy runs the same
// test on the same lockstep state, so the switch opens on one tick everywhere; a hit never carries the player who dealt it, so players
// 1-6 alike. DC_COOP_MUTATE=spots_any_off (twin): retail's rule with the option on; spots_any_element_ignored (twin): Ruby's open to
// any tagged hit; spots_any_always (twin): the rule with the option off.
bool MemberSpotsAny(int member) {
    const bool on = Mutated("spots_any_always") || dc::platform::ConfigGet().coop_member_spots_any;

    if (!on || !Enabled() || Mutated("spots_any_off")) {
        return false;
    }
    return member == -2 || (member >= 0 && member < 6 && UserStatus != nullptr && MemberAvailable(UserStatus, member)); // (-2: the option alone)
}

bool MemberSwitchHitAny(int chara_no, int key_id, const COLLISION_HIT &hit) {
    const int owner = hit.owner; // (-1 a plain blow, kBodyMeleeOwner + member a co-op body's, 200 up a monster's)

    if (owner < 0 || owner > 5 || !MemberSpotsAny(chara_no)) {
        return false;
    }
    if (owner == chara_no && (key_id == -1 || hit.attack_no == key_id)) {
        return false; // (retail's own: its test took it)
    }
    if (chara_no == CHARA_RUBY && key_id >= 0) {
        return Mutated("spots_any_element_ignored") || hit.flags == GetWeaponElementAttr(key_id);
    }
    if (chara_no == CHARA_GORO && key_id == -1) {
        return true;
    }
    if (chara_no == CHARA_UNGAGA) {
        return owner == CHARA_XIAO || owner == CHARA_RUBY || owner == CHARA_OSMOND || (owner == CHARA_UNGAGA && hit.attack_no == 2);
    }
    return false;
}

CDungeonEventData *SearchDataSlotPosAny(float *pos) {
    CDungeonEventData *found = NowEventMan->SearchDataSlotPos(pos);

    if (found != nullptr || !MemberSpotsAny(-2) || NowColData == nullptr) {
        return found;
    }
    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.CheckSwitch() == 0 || data.event->chara_no == -1) {
            continue;
        }
        for (int i = 0; i < (int) std::size(NowColData->active); i++) {
            if (NowColData->active[i] != 0 && MemberSwitchHitAny(data.event->chara_no, data.event->key_id, NowColData->hit[i]) &&
                DistVector(NowColData->hit[i].pos, data.pos) <= data.event->radius) {
                std::fprintf(stderr, "coop: member %d's switch %s (script %d, key %d) opens to member %d's hit (attack %d, element bits %d) by game.coop_member_spots_any at link tick %lld\n",
                             data.event->chara_no, data.event->name, data.event->script_no, data.event->key_id, NowColData->hit[i].owner,
                             NowColData->hit[i].attack_no, NowColData->hit[i].flags, NetplayLinkTick());
                return &data;
            }
        }
    }
    return nullptr;
}

int MemberSpotMember(int script_no) {
    return script_no == 360 || script_no == 361 ? CHARA_GORO : script_no == 365 || script_no == 366 ? CHARA_RUBY
         : script_no == 370                     ? CHARA_UNGAGA : script_no == 375 ? CHARA_OSMOND : -1;
}

int MemberSpotUser(int script_no, int user) {
    const int member = MemberSpotMember(script_no);

    if (member < 0 || member == user || !MemberSpotsAny(member)) {
        return user;
    }
    std::fprintf(stderr, "coop: spot script %d answers its user (member %d) as member %d by game.coop_member_spots_any\n", script_no, user, member);
    return member;
}

void MarkHit(int hit, HitKind kind) {
    const int          chara = CurBody().loaded_chara;
    const WEAPON_HAVE *weapon = EquippedWeapon(chara);

    if (hit < 0 || hit >= 96) {
        return;
    }

    if (!Mutated("abs")) {
        const bool plain = Mutated("hit_tags_plain") || chara < 0 || chara > 5;
        int        attack = -1;

        if (!plain && kind == HitKind::Special && chara == CHARA_UNGAGA) {
            attack = 2;
        } else if (!plain && kind == HitKind::Shot) {
            attack = chara == CHARA_XIAO ? 0 : chara == CHARA_RUBY ? (weapon != nullptr ? weapon->best_elem : 0) : chara == CHARA_OSMOND ? 6 : -1;
        }
        NowColData->hit[hit].owner = !plain && kind == HitKind::Melee ? kBodyMeleeOwner + chara : chara;
        NowColData->hit[hit].attack_no = attack;
    }

    if (weapon == nullptr) {
        return;
    }

    NowColData->hit[hit].vs_monster = (char *) weapon->vs_monster;
    NowColData->hit[hit].flags = GetWeaponElementAttr(weapon->best_elem);
    NowColData->hit[hit].weapon_flags = weapon->flags & ~0x10;
}

namespace {

// A monster the partner finished (last_attacker its character) gives the partner's weapon its ABS,
// as the game's kill code gives the controlled character's (CMonstorUnit, monstorunit.cpp ~2165): the
// monster's exp, doubled on the back dungeon and by a fifth more with weapon flag 0x2000, none for a
// member's default weapon or the Serpent Sword before its flag, taken away in the no-weapon-change
// zone, up to the weapon's next build-up; and the water a 0x10 weapon gives on a kill goes to the
// partner. Each monster once, until it is alive again.
void StepKills() {
    int chara = CurBody().loaded_chara;

    if (NowMonstorUnit == nullptr || chara < 0) {
        return;
    }

    // v0.3 follow-up test hook (DC_COOP_TEST_SEAT_BUILDUP=<player>): once the fixture is back, that body's weapon one point short of its
    // build-up and the floor's live monsters at 1 life, in its own kill step on every copy alike: its next kill reaches the build-up.
    if (static const int buildup = TestEnvInt("DC_COOP_TEST_SEAT_BUILDUP", 0); coop::TestNamedPlayer(buildup) == coop::BodyPlayerNo() && NetplayStateFileLoaded() && !NetplayStateLoadPending()) {
        COOP_LOCAL_FN(test) static bool done = false;
        const int   slot = UserStatus->equipped_weapon_slot[chara];

        if (!done && slot >= 0 && slot < 11 && UserStatus->chara_weapons[chara][slot].item_no > 0) {
            done = true;
            WEAPON_HAVE &weapon = UserStatus->chara_weapons[chara][slot];

            weapon.experience = (s16) std::max(0, GetWeaponMaxExp(&weapon) - 1);
            for (int i = 0; i < 16; i++) {
                if (NowMonstorUnit->monster[i].hp > 1) {
                    NowMonstorUnit->monster[i].hp = 1;
                }
            }
            std::fprintf(stderr, "seats: test: player %d's weapon %d at %d of %d ABS, the monsters at 1 life, at link tick %lld\n", coop::BodyPlayerNo().n(), weapon.item_no,
                         (int) weapon.experience, GetWeaponMaxExp(&weapon), (long long) NetplayLinkTick());
        }
    }

    for (int i = 0; i < 16; i++) {
        MONSTOR &monster = NowMonstorUnit->monster[i];

        if (monster.hp > 0) {
            CurCombat().credited[i] = false;
            continue;
        }

        // Credited when the death has played out (state -1), as the game credits the player's.
        if (CurCombat().credited[i] || monster.state != -1 || monster.last_attacker != chara || chara == UserStatus->cur_chara) {
            continue;
        }

        CurCombat().credited[i] = true;

        int slot = UserStatus->equipped_weapon_slot[chara];

        if (slot < 0 || slot >= 11 || UserStatus->chara_weapons[chara][slot].item_no <= 0) {
            continue;
        }

        WEAPON_HAVE *weapon = &UserStatus->chara_weapons[chara][slot];
        bool         no_exp = ((CDngStatusData *) UserStatus)->CheckDefaultWeapon(chara) == 0 ||
                      (weapon->item_no == ITEM_WEAPON_SERPENT_SWORD && SaveData->GetGameFlag(0x30) == 0);
        int          exp = monster.exp;

        if (NowMonstorUnit->back_dungeon != 0) {
            exp *= 2;
        }

        if ((weapon->flags & 0x2000) != 0) {
            exp = (int) ((float) exp * 1.2f);
        }

        if (!no_exp) {
            int max_exp = GetWeaponMaxExp(weapon);

            if (UserStatus->res_limit_zone_current == RES_LIMIT_ZONE_NO_WEAPON_CHANGE) {
                weapon->experience = (s16) std::max(0, weapon->experience - exp);
            } else if (weapon->experience < max_exp) {
                weapon->experience = (s16) std::min(max_exp, weapon->experience + exp);

                if (weapon->experience >= max_exp) {
                    DngMessMan.insert_mes_1 = GetCommonItemDataSystemMsg(weapon->item_no);
                    DngMessMan.insert_value_1 = weapon->level;
                    DngMessMan.message = 150;
                    DngMessMan.timer = 480;
                    DngMessMan.steev_window = false;
                    DngMesBy(Mutated("buildup_mes_two") ? coop::FirstJoinerSeat() : coop::BodyPlayerNo()); // coop-itemprompt: on its player's screen only (v0.3 class A: it was player 2's by number; twin buildup_mes_two)
                }
            }
        }

        if ((weapon->flags & 0x10) != 0) {
            UserStatus->AddDrink(chara, 10, 255.0f);
        }

        CurCombat().kills++;
        CurCombat().last_kill_exp = no_exp ? 0 : exp;
        std::printf("coop: P%d killed monster %d: weapon %d ABS +%d -> %d\n", CurSlot() + 1, i, weapon->item_no, no_exp ? 0 : exp, weapon->experience);
    }
}

} // namespace

bool Ranged(int chara) {
    return chara == CHARA_XIAO || chara == CHARA_RUBY || chara == CHARA_OSMOND;
}

// root1 step 5 (v0.4 root 1: players 2-6 on the game's own routines): a member whose swing is retail's key (charakey: ToanKey,
// GoroKey, UngagaKey) swings, chains, charges and leaps by it, in its step's melee area (Walk, DunBodyStep) with its actor swapped in;
// co-op's own copy of them (MeleeRule, StartMelee, StepMelee, the melee charge) is gone. Its combat only decides that a Cross swings
// (not a revive, a prompt, a fight zone it sits out): KeyPress, taken by its step the same tick (TakeKeyPress) as the Down of retail's
// OK. Xiao's, Ruby's and Osmond's actions (BattleAction*) are step 6's.
bool RetailKey(int chara) {
    // (root1 step 6: Xiao's BattleAction*; 6b: Osmond's, his machine gun, _H and _F by his gun type; 6c: Ruby's, her charge's light the
    // loop effect retail sets on her own hand in her own main effect)
    return chara == CHARA_TOAN || chara == CHARA_GORO || chara == CHARA_UNGAGA || chara == CHARA_XIAO || (chara == CHARA_OSMOND && !Mutated("body_osmond_off")) ||
           (chara == CHARA_RUBY);
}

// root1 step 6: the body in scope's swing is its key's now: retail's routine in its step (RetailKey), but a shot from its first-person
// view (R2: CurCombat().aiming) stays co-op's (Shoot): retail runs the aimed shot in DunMoveChara, the game's player's alone (CharaHand).
bool KeyOwns() {
    const int chara = CurBody().loaded_chara;

    return RetailKey(chara) && !(CurCombat().aiming && Ranged(chara));
}

bool g_key_press[kMaxPlayers] = {};
COOP_LOCAL(g_key_press, "a tick's: a body's Cross for its step's key, pressed in its combat and taken by its step in the same Walk");

// root1 step 6c: her charge's light as retail's BattleActionPlay_Ruby sets and puts it out in her step (ruby_effect_id, her own), told
// as co-op's was (the light row reads it). Inside her swap: BtActStatus and CharaMain are hers.
// (root1 6c: an off said only after its on: retail's id starts at 0, a zeroed global, and her first shot's start sets it -1 with no
// light lit)
bool g_ruby_lit[kMaxPlayers + 1] = {};
COOP_LOCAL(g_ruby_lit, "a log line's: whether this player's Ruby light was said on");

void RubyLightSay(int player, int was, int now) {
    const WEAPON_HAVE *weapon = EquippedWeapon(CHARA_RUBY);

    if (player < 1 || player > kMaxPlayers || (now < 0 && !g_ruby_lit[player])) {
        return;
    }
    g_ruby_lit[player] = now >= 0;
    if (now >= 0) {
        std::printf("coop: P%d Ruby's charge light on (ring slot %d, element %d) at link tick %lld\n", player, now, weapon != nullptr ? weapon->best_elem : 0,
                    (long long) NetplayLinkTick());
    } else {
        std::printf("coop: P%d Ruby's charge light off (%s) at motion %d frame %.1f, charge_time %d, link tick %lld\n", player,
                    BtActStatus.motion_no == 16 ? "her charged cast lets go" : "retail's step", (int) BtActStatus.motion_no,
                    CharaMain.motion_type.state.time, (int) BtActStatus.charge_time, (long long) NetplayLinkTick());
    }
    (void) was;
}

void KeyPress() {
    g_key_press[CurSlot()] = true;
}

bool TakeKeyPress() {
    const bool pressed = g_key_press[CurSlot()];

    g_key_press[CurSlot()] = false;
    return pressed;
}

BodyKeyHits::BodyKeyHits(bool on, int chara, KeyHitsTaken &out) : on_(on && NowColData != nullptr), chara_(chara), out_(out) {
    out_ = KeyHitsTaken{};
    for (int i = 0; on_ && i < 96; i++) {
        was_[i] = NowColData->active[i] != 0 ? 1 : 0;
    }
}

BodyKeyHits::~BodyKeyHits() {
    for (int i = 0; on_ && i < 96; i++) {
        COLLISION_HIT &hit = NowColData->hit[i];

        if (was_[i] != 0 || NowColData->active[i] == 0 || (hit.target_mask & 2) == 0) {
            continue;
        }
        if (!Mutated("hit_tags_plain")) {
            hit.owner = hit.attack_no == 0 ? kBodyMeleeOwner + chara_ : chara_;
            hit.attack_no = hit.attack_no == 0 ? -1 : hit.attack_no;
        }
        hit.weapon_flags &= ~0x10;
        if (!out_.any) {
            out_.damage = hit.damage;
            out_.motion = hit.attack_no >= 0 ? BtActStatus.motion_no : -1; // (its own, in the swap)
        }
        out_.any = true;
    }
}

void MeleePress() {
    if (KeyOwns()) {
        KeyPress(); // root1 step 5: its key queues the chain (ToanKey_On: combo_window, the gauge's need)
    }
}

// Starts one stage of the attack: its motion from its first frame.
void StartStage(int stage) {
    CurBody().attack_stage = stage;
    CurBody().attack_motion = kTapMotions[CurBody().loaded_chara][stage];
    PlayMotion(CurBody().attack_motion, 4);
    CurBody().chara->motion_type.state.time = (float) CurBody().chara->motion_type.motion_info[CurBody().attack_motion].start;
}

// coop-xiaostamina: Xiao's and Ruby's shot waits for a full gauge and spends all of it, as the player's
// (BattleActionOn_Jinn, BattleActionOn_Ruby); a melee member's tap spends none (ToanKey_On).
// The twin: her shot is free, as before (Jep's 2026-10-27 playtest).
bool ShotSpendsGauge(int chara) {
    return chara == CHARA_XIAO || chara == CHARA_RUBY;
}

bool AttackReady() {
    if (KeyOwns()) {
        return true; // root1 step 5: its key decides (GoroKey_On waits for a full gauge)
    }

    return !ShotSpendsGauge(CurBody().loaded_chara) || (int) CurGauge() == 100;
}

// Starts an attack with the character's own motions, or, for a model without them, the run.
// coop-p2eyehand: her attack runs on the view's hand's clock (StepAttack): her first-person view is on, Xiao's or Ruby's hand is
// stepped and plays the attack's motion (PartnerHandStep mirrors the body's motion a tick later; the hand has that motion).
static bool EyeShotStart(float *start); // coop-p2eyehand (below, by PartnerHandStep)
static bool PartnerEyeStep();

static bool EyeHandClock() {
    const int chara = CurBody().loaded_chara;

    if ((chara != CHARA_XIAO && chara != CHARA_RUBY) || !PartnerEyeStep() || !CurBody().hand_loaded || CurBody().hand == nullptr ||
        CurBody().hand_motion != CurBody().attack_motion) {
        return false;
    }

    const MOTION_INFO *infos = CurBody().hand->motion_type.motion_info;

    return infos != nullptr && infos[CurBody().attack_motion].end > infos[CurBody().attack_motion].start;
}

// A swing starts (co-op's own, or its key's in its step: root1 step 5, Walk): counted, the revive test's line.
void SwingStarted() {
    CurBody().since_attack = 0;
    CurBody().swings++;
    if (CoopDebug()) {
        std::printf("coop: P%d starts swing %d\n", coop::BodyPlayerNo().n(), CurBody().swings); // coop-revivecross (the revive test reads it)
    }
}

void StartAttack() {
    if (KeyOwns()) {
        KeyPress(); // root1 step 5
        return;
    }

    if (ShotSpendsGauge(CurBody().loaded_chara)) {
        CurGauge() = 0.0f;
    }

    CurBody().attacking = true;
    CurBody().attack_ticks = 0;
    CurBody().attack_hit = false;
    SwingStarted();
    CurCombat().held = true;
    CurCombat().charging = false;
    CurCombat().charge_level = 0;
    CurCombat().charged_blow = false;
    CurCombat().scale = 1.0f;

    if (!HasMotion(kTapMotions[CurBody().loaded_chara][0])) {
        CurBody().attack_stage = 0;
        CurBody().attack_motion = 1;
        PlayMotion(1, 4);
        return;
    }

    StartStage(0);
}
