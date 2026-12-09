// coop_combat_test.cpp's part: lock, aim, weapons, rings and the HUD. Included by coop_combat_test.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// --- ring: Ruby's shot is her ring magic, from the partner's own effect for her weapon's element, not
// the plain shot (basefx01) nor the controlled character's effect.
void Ring() {
    int active = 0;
    int element = -1;
    int shots = RingShots(&active, &element);

    switch (g_bot.step) {
        case 0:
            if (CurBody().loaded_chara != CHARA_RUBY) {
                if (g_bot.t > 600) {
                    Fail("setup: P2 is not Ruby (DC_COOP_PARTY=6 DC_COOP_PARTNER=3)");
                }

                return;
            }

            if (g_bot.t >= 60 && Idle()) {
                g_bot.count0 = shots;
                g_bot.value0 = 0;
                Next();
            }
            break;
        case 1: {
            TapAt(0, kInputCross);

            const WEAPON_HAVE *weapon = EquippedWeapon(CHARA_RUBY);
            int                want = weapon != nullptr && weapon->best_elem >= 0 && weapon->best_elem <= 4 ? weapon->best_elem : 0;

            for (const Shot &shot : CurBody().shots) {
                if (shot.life > 0) {
                    Fail("Ruby's shot went out as the plain shot");
                    return;
                }
            }

            if (active > 0) {
                g_bot.value0 = std::max(g_bot.value0, active);
            }

            if (shots > g_bot.count0 && g_bot.value0 > 0) {
                std::printf("coop-test: ring shot %d, element %d (weapon's %d), %d in flight\n", shots, element, want, g_bot.value0);

                if (element != want) {
                    Fail("the ring loaded is not her weapon's element");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 240) {
                Fail("no ring magic went out");
            }
            break;
        }
    }
}

// --- flash: Osmond's shot sets off his own gun's muzzle flash (his main effect, loaded into the
// partner's effect, on the gun's dcol0 frame), and his bullet still goes.
void Flash() {
    bool osmond = false;
    int  flashes = MuzzleFlashes(&osmond);

    switch (g_bot.step) {
        case 0:
            if (CurBody().loaded_chara != CHARA_OSMOND) {
                if (g_bot.t > 600) {
                    Fail("setup: P2 is not Osmond (DC_COOP_PARTY=6 DC_COOP_PARTNER=5)");
                }

                return;
            }

            if (g_bot.t >= 60 && Idle()) {
                g_bot.count0 = flashes;
                g_bot.value0 = CurCombat().blows;
                Next();
            }
            break;
        case 1:
            TapAt(0, kInputCross);

            if (flashes > g_bot.count0 && CurCombat().blows > g_bot.value0) {
                std::printf("coop-test: muzzle flash %d, Osmond's own effect %d, gun model %d\n", flashes, (int) osmond,
                            (int) CurBody().weapon_loaded);

                if (!osmond) {
                    Fail("the flash is not Osmond's gun's effect");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 240) {
                Fail(CurCombat().blows > g_bot.value0 ? "Osmond fired without a muzzle flash" : "Osmond never fired");
            }
            break;
    }
}

// --- effectblock: P2's own effect (Osmond's muzzle flash, in the partner's effect block) keeps its
// textures when pad 2 opens its character wheel. When the wheel's faces shared that block, opening the
// wheel freed the effect's textures under it while the effect stayed loaded, its texture copies went
// on into handles the next textures took, and a floor's waterfall showed P2's faces, boots and cloth
// (Jep, 2026-10-20).
std::vector<u_long> EffectTextures() {
    std::vector<u_long> keys;

    for (const CTexture &texture : TexManager.textures) {
        if (texture.name[0] != 0 && texture.block == PartnerEffectBlock()) {
            keys.push_back(texture.tex0);
        }
    }

    return keys;
}

std::vector<u_long> g_effect_textures;
COOP_LOCAL(g_effect_textures, "a test's hook or line (this copy's)");

void EffectBlock() {
    bool osmond = false;
    int  flashes = MuzzleFlashes(&osmond);

    switch (g_bot.step) {
        case 0:
            if (CurBody().loaded_chara != CHARA_OSMOND) {
                if (g_bot.t > 600) {
                    Fail("setup: P2 is not Osmond (DC_COOP_PARTY=6 DC_COOP_PARTNER=5)");
                }

                return;
            }

            if (g_bot.t >= 60 && Idle()) {
                g_bot.count0 = flashes;
                Next();
            }
            break;
        case 1:
            TapAt(0, kInputCross);

            if (flashes > g_bot.count0 && osmond) {
                // coop-osmondflash: the reference is what the effect itself loaded (PartnerEffectLoaded), not the block as it
                // stands after the shot: since the HUD's faces (coop-hudicon) a face block shared with it is filled again at
                // once, so the block before and with the wheel open were both the faces, and the twin passed.
                g_effect_textures = PartnerEffectLoaded();
                std::sort(g_effect_textures.begin(), g_effect_textures.end());

                if (g_effect_textures.empty()) {
                    Fail("setup: Osmond's effect has no texture in its block");
                    return;
                }

                Next();
            } else if (g_bot.t > 240) {
                Fail("setup: Osmond never fired his own muzzle flash");
            }
            break;
        case 2:
            if (g_bot.t >= 30 && Idle()) {
                Next();
            }
            break;
        case 3:
            // The script's pad 2 R3 opens the wheel.
            if (WheelOpen()) {
                std::vector<u_long> now = EffectTextures();

                std::sort(now.begin(), now.end());

                std::printf("coop-test: effect textures %zu before the wheel, %zu with it open, same %d\n", g_effect_textures.size(), now.size(),
                            (int) (now == g_effect_textures));

                if (now != g_effect_textures) {
                    Fail("opening the wheel freed P2's effect textures");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 1200) {
                Fail("setup: the script's R3 never opened the wheel");
            }
            break;
    }
}


// --- weaponpanel (linked): on the copy whose player is P2 the bottom-left panel is P2's (its weapon,
// its gauge, dropping while it charges and full again after); on player 1's copy it is the
// player's. Both copies hold the same pad 2 buttons, so they stay in step. A stand-in with no weapon
// equipped (a party of one) shows its character's starting weapon.
void WeaponPanel() {
    const coop::MaybePlayer local = coop::LinkPlayer();
    WEAPON_HAVE        starter{};
    const WEAPON_HAVE *weapon = EquippedWeapon(CurBody().loaded_chara);

    if (weapon == nullptr && StarterWeapon(CurBody().loaded_chara) > 0) {
        WepDataListToHaveCopy(StarterWeapon(CurBody().loaded_chara), &starter);
        weapon = &starter;
    }

    int                want_item = weapon != nullptr ? weapon->item_no : -1;
    const auto        &shown = g_weapon_panel_shown;

    switch (g_bot.step) {
        case 0:
            if (!local.has()) {
                Fail("setup: this copy is not linked (game.netplay)");
                return;
            }

            // Game state only, so both copies start the charge on the same tick.
            if (g_bot.t >= 60 && Idle()) {
                Next();
            }
            break;
        case 1:
            g_bot.buttons = kInputCross;

            if (CurCombat().charging && CurCombat().charge_ticks >= 20) {
                std::printf("coop-test: copy of player %d, charging: panel drawn %d, item %d (P2's %d), gauge %d (P2's %d), icon %d\n", local.n(),
                            (int) shown.drawn, shown.item, want_item, shown.gauge, PartnerGauge(), (int) shown.icon);

                // (a test hook's check of player 2's own screen)
                if (local.joiner() && (!shown.drawn || shown.item != want_item || shown.gauge >= 100 || shown.gauge <= 0)) {
                    Fail("player 2's copy does not show P2's weapon and charging gauge");
                    return;
                }

                if (local.host() && shown.drawn) {
                    Fail("player 1's copy shows P2's panel");
                    return;
                }

                // The picture, and the top-left status: P2's life and weapon line on its copy, the
                // player's on the other.
                const auto &top = g_top_status_shown;

                std::printf("coop-test: copy of player %d: icon item %d, top-left drawn %d chara %d life %d/%d (P2's %d/%d) WHP %d/%d (P2's %d)\n",
                            local.n(), shown.icon_item, (int) top.drawn, top.chara, top.life, top.life_max, Life(), MaxLife(), top.whp,
                            top.whp_max, weapon != nullptr ? (int) weapon->durability : 0);

                // (a test hook's check of player 2's own screen)
                if (local.joiner() && (shown.icon_item != want_item || !shown.icon)) {
                    Fail("player 2's copy does not show P2's weapon picture");
                    return;
                }

                // (a test hook's check of player 2's own screen)
                if (local.joiner() && (!top.drawn || top.chara != CurBody().loaded_chara || top.life != Life() || top.life_max != MaxLife() ||
                                   weapon == nullptr || top.whp_max != weapon->durability || top.whp != (int) weapon->durability_f ||
                                   std::fabs(top.water - UserStatus->water_now[CurBody().loaded_chara]) > 0.05f)) {
                    Fail("player 2's copy does not show P2's life and weapon line top left");
                    return;
                }

                if (local.host() && top.drawn) {
                    Fail("player 1's copy shows P2's status top left");
                    return;
                }

                Next();
            } else if (g_bot.t > 400) {
                Fail("setup: the charge never started");
            }
            break;
        case 2:
            // The charge emptied the gauge; it fills back at the weapon's speed (DunPlayerDrive), and the
            // panel draws it a frame later.
            g_bot.seen = PartnerGauge() >= 100 ? g_bot.seen + 1 : 0;

            if (g_bot.t >= 30 && Idle() && g_bot.seen >= 3) {
                // (a test hook's check of player 2's own screen)
                if (local.joiner() && (!shown.drawn || shown.gauge != 100)) {
                    Fail("player 2's copy does not show P2's gauge full again at rest");
                    return;
                }

                std::printf("coop-test: copy of player %d at rest: panel drawn %d, gauge %d\n", local.n(), (int) shown.drawn, shown.gauge);
                Finish(true, "");
            } else if (g_bot.t > 600) {
                Fail("the partner never came back to rest");
            }
            break;
    }
}

// --- swapicon (linked): on the copy whose player is P2 the weapon picture by the gauge is P2's
// member's, copied from the menus' icon sheet (itemlst.img's, which shares the HUD's
// palette; allicon.img's in a block of its own drew Xiao's slingshot in the wrong colours), and after
// pad 2 swaps member (L3) it is the new member's, from the same sheet. Both copies hold the same pad 2
// buttons, so they stay in step; player 1's copy checks only that it never draws P2's panel.
void SwapIcon() {
    constexpr int kHudSheet = 1; // itemlst.img's (g_weapon_panel_shown.icon_sheet)
    const coop::MaybePlayer local = coop::LinkPlayer();
    int           chara = CurBody().loaded_chara;
    int           want = EquippedWeapon(chara) != nullptr ? EquippedWeapon(chara)->item_no : StarterWeapon(chara);
    const auto   &shown = g_weapon_panel_shown;
    bool          right = shown.drawn && shown.icon && shown.icon_item == want && shown.icon_sheet == kHudSheet;

    if (local.host() && shown.drawn) {
        Fail("player 1's copy shows P2's panel");
        return;
    }

    switch (g_bot.step) {
        case 0:
            if (!local.has()) {
                Fail("setup: this copy is not linked (game.netplay)");
                return;
            }

            if (g_bot.t >= 300 && Idle() && CurBody().visible) {
                g_bot.chara = chara;
                Next();
            }
            break;
        case 1:
        case 3:
            // The picture settles within two seconds of the member (re)loading.
            if (g_bot.t == 120) {
                std::printf("coop-test: copy of player %d, %s: member %d, weapon %d, panel drawn %d, icon %d item %d sheet %d\n", local.n(),
                            g_bot.step == 1 ? "before the swap" : "after the swap", chara, want, (int) shown.drawn, (int) shown.icon,
                            shown.icon_item, shown.icon_sheet);

                // (a test hook's check of player 2's own screen)
                if (local.joiner() && !right) {
                    Fail(g_bot.step == 1 ? "player 2's copy does not show P2's weapon picture from the HUD's sheet"
                                         : "player 2's copy does not show the new member's weapon picture from the HUD's sheet after the swap");
                    return;
                }

                if (g_bot.step == 3) {
                    Finish(true, "");
                    return;
                }

                Next();
            }
            break;
        case 2:
            // The script taps L3 on pad 2 at a fixed frame (the bot's buttons reach combat, not the swap).
            if (chara != g_bot.chara && chara >= 0 && CurBody().visible && Idle()) {
                std::printf("coop-test: pad 2 swapped from member %d to %d\n", g_bot.chara, chara);
                Next();
            } else if (g_bot.t > 3000) {
                Fail("setup: pad 2's swap never loaded another member");
            }
            break;
    }
}

// --- swapspeed (linked): a tap of pad 2's Cross costs P2's "speed" gauge what a tap costs the player's
// for that member, before and after pad 2 swaps member (the script taps L3 on copy B): a melee
// member's swing let go before its end spends nothing (ToanKey_Play), Xiao's and Ruby's shot spends
// the whole gauge (BattleActionOn_Jinn, _Ruby). It used to show a whole gauge spent on every swing
// (Jep's playtest note 31), then Xiao's shot spent none (Jep's 2026-10-27 playtest, coop-xiaostamina).
// Both copies hold the same pad 2 buttons and read only the shared simulation, so they stay in step.
void SwapSpeed() {
    const coop::MaybePlayer local = coop::LinkPlayer();
    int chara = CurBody().loaded_chara;

    switch (g_bot.step) {
        case 0:
            if (!local.has()) {
                Fail("setup: this copy is not linked (game.netplay)");
                return;
            }

            // From play on (the bot starts under the floor's arrival scene, which takes no swing).
            if (!CoopPlainPlay()) {
                g_bot.t = 0;
            }

            // Pad 2 walks away from the player first: Cross beside the player asks the swap question
            // instead of swinging.
            g_bot.steer = g_bot.t >= 100 && g_bot.t < 160;
            g_bot.lx = kInputAxisCentre;
            g_bot.ly = 0;

            if (g_bot.t >= 300 && Idle() && CurBody().visible && PartnerGauge() >= 100) {
                g_bot.chara = chara;
                g_bot.value0 = 100;
                Next();
            }
            break;
        case 1:
        case 3:
            // One tap; the lowest gauge from the swing's start until 30 ticks after it ends.
            TapAt(10, kInputCross);

            if (g_bot.t > 10) {
                g_bot.value0 = std::min(g_bot.value0, PartnerGauge());
                g_bot.seen = CurBody().attacking ? 1 : g_bot.seen;
            }

            if (g_bot.seen == 1 && !CurBody().attacking && Idle()) {
                g_bot.tries++;
            }

            if (g_bot.tries >= 30) {
                int cost = 100 - g_bot.value0;

                std::printf("coop-test: copy %d, %s: member %d, a tap's swing cost %d of the gauge (P1's gauge %.0f)\n", local.n(),
                            g_bot.step == 1 ? "before the swap" : "after the swap", chara, cost, BtActStatus.action_gauge);

                // The bot looks a tick after the shot spends it, so a refill tick (1.5 or more) is back by then.
                if ((chara == CHARA_XIAO || chara == CHARA_RUBY) && cost < 95) {
                    Fail("P2's shot does not spend her whole gauge");
                    return;
                }

                if (chara != CHARA_XIAO && chara != CHARA_RUBY && cost >= 50) {
                    Fail("a tap's swing costs P2 half its gauge or more");
                    return;
                }

                if (g_bot.step == 3) {
                    Finish(true, "");
                    return;
                }

                Next();
                g_bot.seen = 0;
                g_bot.tries = 0;
            } else if (g_bot.t > 600) {
                Fail("setup: the tap's swing never ended");
            }
            break;
        case 2:
            // The script taps L3 on pad 2 at a fixed frame.
            if (chara != g_bot.chara && chara >= 0 && CurBody().visible && Idle() && PartnerGauge() >= 100) {
                std::printf("coop-test: pad 2 swapped from member %d to %d\n", g_bot.chara, chara);
                g_bot.value0 = 100;
                Next();
            } else if (g_bot.t > 3000) {
                Fail("setup: pad 2's swap never loaded another member");
            }
            break;
    }
}

// --- p2guard: P2 guards as the player does (R1 held while locked on) and a blow (hit kind 3) that lands
// on the held guard does no harm. With DC_COOP_SEEK=passive P2 walks up to the nearest awake monster;
// the bot taps Circle until it is locked on and holds R1. A monster facing a raised guard waits (as it
// waits on the player's), so the blows are the bot's own: a monster's blow record (Set, players' mask,
// kind 3) on P2's body once the guard has held for 30 ticks, and again with R1 let go and the guard
// down, which must hurt (so the blow is a real one). It fails on harm through the held guard.
bool g_guard_held_hurt = false; // (P2Guard: the held guard's blow hurt, said after the guard-down blow)
COOP_LOCAL(g_guard_held_hurt, "a test's hook or line (this copy's)");

void P2Guard() {
    auto blow = []() {
        float at[4] = {CurBody().pos[0], CurBody().pos[1] + 6.0f, CurBody().pos[2], 1.0f};
        return NowColData->Set(at, 10, 4, 4.0f, 0.0f, 1, 3, 0, 0);
    };

    switch (g_bot.step) {
        case 0:
            if (!CoopPlainPlay()) {
                g_bot.t = 0;
            }

            if (g_bot.t >= 60 && CurBody().visible) {
                Next();
            }
            break;
        case 1:
            // Circle tapped every 30 ticks while not locked (a tap locks on as it is let go), R1 held.
            g_bot.buttons = kInputR1 | (CurLock() < 0 && g_bot.t % 30 < 4 ? kInputCircle : 0);
            g_bot.seen = GuardStage() == 9 ? g_bot.seen + 1 : 0;

            if (g_bot.seen >= 30 && !BodyUnhittable()) {
                g_bot.count0 = Life();
                g_bot.value0 = CurCombat().blocks;
                g_guard_held_hurt = false;
                std::printf("coop-test: P2 guard up (lock %d), life %d/%d; a blow on it\n", CurLock(), Life(), MaxLife());
                g_bot.target = blow();
                Next();
                g_bot.buttons = kInputR1;
            } else if (g_bot.t > 7500) {
                Fail("setup: P2 never held its guard up for 30 ticks");
            }
            break;
        case 2:
            g_bot.buttons = kInputR1;

            if (g_bot.t == 20) {
                std::printf("coop-test: on the guard: blocks %d, life %d/%d (%d before)\n", CurCombat().blocks - g_bot.value0, Life(), MaxLife(),
                            g_bot.count0);

                // (coop-twinfix: the held guard's verdict waits for the guard-down blow, the test's mode evidence that the
                // bot's blow is a real one; failing here ended the run first and the p2guard twin was TWIN-NOT-RUN)
                g_guard_held_hurt = Life() < g_bot.count0 || CurCombat().blocks <= g_bot.value0;
                Next();
            }
            break;
        case 3:
            // R1 let go: the guard comes down, and a blow then hurts.
            g_bot.buttons = 0;
            g_bot.seen = GuardStage() == 0 ? g_bot.seen + 1 : 0;

            if (g_bot.seen >= 30 && !BodyUnhittable()) {
                g_bot.count0 = Life();
                blow();
                Next();
            } else if (g_bot.t > 600) {
                Fail("setup: P2's guard never came down");
            }
            break;
        case 4:
            if (g_bot.t == 20) {
                std::printf("coop-test: guard down: life %d/%d (%d before)\n", Life(), MaxLife(), g_bot.count0);

                if (Life() >= g_bot.count0) {
                    Fail("setup: the bot's blow did not hurt P2 with its guard down");
                    return;
                }
                if (g_guard_held_hurt) {
                    Fail("a blow on P2's held guard hurt it");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// --- thirst: P2's own water drains while it walks (the script walks pad 2), the player's stands
// still with the player; P2 drinks water from the pack; empty, P2 loses life and the player does not.
void Thirst() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && CurBody().down == 0) {
                if (ItemCount(ITEM_REGULAR_WATER) <= 0) {
                    Fail("setup: no water in the pack (--give 145)");
                    return;
                }

                g_bot.p1[0] = UserStatus->water_now[chara];
                g_bot.p1[1] = UserStatus->water_now[player];
                Next();
            }
            break;
        case 1:
            if (g_bot.t == 600) {
                float p2 = UserStatus->water_now[chara];
                float p1 = UserStatus->water_now[player];

                std::printf("coop-test: after 600 ticks walking: P2 water %.2f -> %.2f, P1 water %.2f -> %.2f\n", g_bot.p1[0], p2, g_bot.p1[1],
                            p1);

                if (!(p2 < g_bot.p1[0] - 0.5f)) {
                    Fail("P2's own water did not drain while it walked");
                    return;
                }

                if (std::fabs(p1 - g_bot.p1[1]) > 0.001f) {
                    Fail("the player's water changed with P2's walking");
                    return;
                }

                g_bot.p2[0] = p2;
                Next();
            }
            break;
        case 3:
            TapAt(2, kInputSquare);

            if (g_bot.t == 240) {
                {
                    {
                        int   vol = ITEM_LIST[ITEM_REGULAR_WATER - ITEM_ATTACH_START].vol;
                        float now = UserStatus->water_now[chara];

                        std::printf("coop-test: water item: P2 water %.2f -> %.2f (volume %d), %d -> %d in the pack\n", g_bot.p2[0], now, vol,
                                    g_bot.count0, ItemCount(ITEM_REGULAR_WATER));

                        if (!(now > g_bot.p2[0] + 0.5f * (float) std::min(vol, 15)) || ItemCount(ITEM_REGULAR_WATER) != g_bot.count0 - 1) {
                            Fail("P2 did not drink the water itself");
                            return;
                        }

                        Next();
                    }
                }
            }
            break;
        case 2:
            if (CurCombat().item == ITEM_REGULAR_WATER && (g_bot.buttons & kInputRight) == 0) {
                // Setup: room in P2's gauge for the drink.
                UserStatus->water_now[chara] = 10.0f;
                g_bot.p2[0] = UserStatus->water_now[chara];
                g_bot.count0 = ItemCount(ITEM_REGULAR_WATER);
                Next();
            } else {
                TapAt((g_bot.t / 14) * 14, kInputRight);

                if (g_bot.t > 14 * 10) {
                    Fail("Right never picked the water");
                }
            }
            break;
        case 4:
            if (g_bot.t == 1) {
                // Setup: P2's water gone.
                UserStatus->water_now[chara] = 0.0f;
                g_bot.value0 = Life();
                g_bot.count0 = UserStatus->hp[player];
            }

            if (g_bot.t == 300) {
                std::printf("coop-test: empty: P2 life %d -> %d, P1 life %d -> %d\n", g_bot.value0, Life(), g_bot.count0,
                            (int) UserStatus->hp[player]);

                if (!(Life() < g_bot.value0)) {
                    Fail("P2 lost no life with its water empty");
                    return;
                }

                if (UserStatus->hp[player] != g_bot.count0) {
                    Fail("the player lost life to P2's thirst");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// The ABS a kill gives a member's equipped weapon by the game's rule, worked out here on its own.
int ExpectedAbs(int chara, int monster_exp) {
    int slot = UserStatus->equipped_weapon_slot[chara];

    if (slot < 0 || slot >= 11) {
        return 0;
    }

    const WEAPON_HAVE &weapon = UserStatus->chara_weapons[chara][slot];

    if (((CDngStatusData *) UserStatus)->CheckDefaultWeapon(chara) == 0) {
        return 0;
    }

    int exp = monster_exp * (NowMonstorUnit->back_dungeon != 0 ? 2 : 1);

    if ((weapon.flags & 0x2000) != 0) {
        exp = (int) ((float) exp * 1.2f);
    }

    return std::min(exp, std::max(0, GetWeaponMaxExp((WEAPON_HAVE *) &weapon) - weapon.experience));
}

int WeaponExp(int chara) {
    int slot = UserStatus->equipped_weapon_slot[chara];

    return slot >= 0 && slot < 11 ? UserStatus->chara_weapons[chara][slot].experience : 0;
}

// --- abs: the killing blow decides whose weapon takes the ABS: a monster P2 finishes gives P2's
// weapon exactly its ABS and the player's none; one the player finishes (a hit of the player's,
// placed on it) gives the player's weapon its ABS by the game's own rule and P2's none.
void Abs() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    switch (g_bot.step) {
        case 0: {
            // The awake monster nearest P2 (the game keeps a far one asleep), one point of life left;
            // then a hit on it of P2's own, marked as its blows and shots are (MarkHit), for "abs", or
            // of the player's (owner the controlled character, as basic_damage records) for "absp1".
            float best = 1.0e9f;

            g_bot.target = -1;

            for (int i = 0; i < 16; i++) {
                float position[4];

                if (NowMonstorUnit->monster[i].state != 2 || NowMonstorUnit->monster[i].hp <= 0) {
                    continue;
                }

                NowMonstorUnit->chara[i][0].GetPosition(position);

                if (DistVector(position, CurBody().pos) < best) {
                    best = DistVector(position, CurBody().pos);
                    g_bot.target = i;
                }
            }

            if (g_bot.target >= 0 && g_bot.t >= 60 && Idle()) {
                // Setup: P2 holds a weapon that is not its default (default weapons take no ABS), given
                // here as joining the party gives one (a --give at start lays the floor out otherwise).
                int slots[11];
                int count = WeaponSlots(slots, 11);
                bool has = false;

                for (int i = 0; i < count; i++) {
                    has = has || UserStatus->chara_weapons[chara][slots[i]].item_no == ITEM_WEAPON_STEEL_SLINGSHOT;
                }

                if (!has) {
                    ((CDngStatusData *) UserStatus)->GetItem(ITEM_WEAPON_STEEL_SLINGSHOT, 0);
                    count = WeaponSlots(slots, 11);
                }

                for (int i = 0; i < count; i++) {
                    if (UserStatus->chara_weapons[chara][slots[i]].item_no == ITEM_WEAPON_STEEL_SLINGSHOT) {
                        UserStatus->equipped_weapon_slot[chara] = (s8) slots[i];
                    }
                }

                g_bot.first = std::strcmp(g_bot.test, "absp1") == 0 ? player : chara;
                NowMonstorUnit->monster[g_bot.target].hp = 1;
                g_bot.value0 = WeaponExp(chara);
                g_bot.count0 = WeaponExp(player);
                g_bot.expect = ExpectedAbs(g_bot.first, NowMonstorUnit->monster[g_bot.target].exp);
                std::printf("coop-test: %s to finish monster %d (exp %d): P2 ABS %d, P1 ABS %d, expect +%d to %s\n",
                            g_bot.first == chara ? "P2" : "P1", g_bot.target, NowMonstorUnit->monster[g_bot.target].exp, g_bot.value0,
                            g_bot.count0, g_bot.expect, g_bot.first == chara ? "P2" : "P1");
                Next();
            } else if (g_bot.t > 6000) {
                Fail("no awake monster on the floor");
            }
            break;
        }
        case 1:
            if (g_bot.t % 10 == 1 && NowMonstorUnit->monster[g_bot.target].hp > 0) {
                float position[4];

                NowMonstorUnit->chara[g_bot.target][0].GetPosition(position);
                position[1] += 8.0f;

                int hit = NowColData->Set(position, 5, 1, 12.0f, 0.0f, 2, 2, 0, 0);

                if (g_bot.first == chara) {
                    MarkHit(hit, HitKind::Melee);
                } else if (hit >= 0) {
                    NowColData->hit[hit].owner = player;
                }
            }

            if (NowMonstorUnit->monster[g_bot.target].hp <= 0 && g_bot.t > 2) {
                Next();
            } else if (g_bot.t > 600) {
                Fail("the hit never finished the monster");
            }
            break;
        case 2:
            // The game credits a kill once the death has played out (state -1).
            if (NowMonstorUnit->monster[g_bot.target].state != -1) {
                if (g_bot.t > 900) {
                    Fail("the monster's death never played out");
                }

                break;
            }

            if (++g_bot.tries == 10) {
                int p2_gain = WeaponExp(chara) - g_bot.value0;
                int p1_gain = WeaponExp(player) - g_bot.count0;

                std::printf("coop-test: monster %d down, last attacker %d: P2 ABS +%d, P1 ABS +%d (expect +%d to %s)\n", g_bot.target,
                            NowMonstorUnit->monster[g_bot.target].last_attacker, p2_gain, p1_gain, g_bot.expect,
                            g_bot.first == chara ? "P2" : "P1");

                if (NowMonstorUnit->monster[g_bot.target].last_attacker != g_bot.first) {
                    Fail("the killing blow was not recorded as the killer's");
                    return;
                }

                if (g_bot.first == chara ? (p2_gain != g_bot.expect || p1_gain != 0) : (p1_gain != g_bot.expect || p2_gain != 0)) {
                    Fail("the ABS did not go to the killer's weapon alone");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// The durability of a member's equipped weapon (0 with none).
float Durability(int chara) {
    int slot = UserStatus->equipped_weapon_slot[chara];

    return slot >= 0 && slot < 11 && UserStatus->chara_weapons[chara][slot].item_no > 0 ? UserStatus->chara_weapons[chara][slot].durability_f
                                                                                         : 0.0f;
}

// --- wear: as P2 (Goro, DC_COOP_PARTNER=2) with a mallet, P2's hits on a monster wear P2's weapon and
// not the player's (the game's CheckDmg wears the controlled character's for owners 0, 2 and 4);
// Repair Powder from the pack mends it; worn out it breaks, the member's weapon changes and the hand
// model follows.
void Wear() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    switch (g_bot.step) {
        case 0: {
            float best = 1.0e9f;

            g_bot.target = -1;

            for (int i = 0; i < 16; i++) {
                float position[4];

                if (NowMonstorUnit->monster[i].state != 2 || NowMonstorUnit->monster[i].hp <= 0) {
                    continue;
                }

                NowMonstorUnit->chara[i][0].GetPosition(position);

                if (DistVector(position, CurBody().pos) < best) {
                    best = DistVector(position, CurBody().pos);
                    g_bot.target = i;
                }
            }

            if (chara != CHARA_GORO) {
                if (g_bot.t > 600) {
                    Fail("setup: P2 is not Goro (DC_COOP_PARTNER=2)");
                }

                return;
            }

            if (g_bot.target >= 0 && g_bot.t >= 60 && Idle()) {
                // Setup: Goro holds a mallet (not his default, so it wears), and the monster has life
                // enough for the hits.
                ((CDngStatusData *) UserStatus)->GetItem(ITEM_WEAPON_MALLET, 0);

                int slots[11];
                int count = WeaponSlots(slots, 11);

                for (int i = 0; i < count; i++) {
                    if (UserStatus->chara_weapons[chara][slots[i]].item_no == ITEM_WEAPON_MALLET) {
                        UserStatus->equipped_weapon_slot[chara] = (s8) slots[i];
                    }
                }

                NowMonstorUnit->monster[g_bot.target].hp = 999;
                g_bot.p1[0] = Durability(chara);
                g_bot.p1[1] = Durability(player);
                Next();
            } else if (g_bot.t > 6000) {
                Fail("no awake monster on the floor");
            }
            break;
        }
        case 1:
            // Five hits of P2's on the monster, a few ticks apart.
            if (g_bot.t % 12 == 1 && g_bot.t < 60) {
                float position[4];

                NowMonstorUnit->chara[g_bot.target][0].GetPosition(position);
                position[1] += 8.0f;
                MarkHit(NowColData->Set(position, 1, 1, 12.0f, 0.0f, 2, 2, 0, 0), HitKind::Melee);
            }

            if (g_bot.t == 90) {
                std::printf("coop-test: after P2's hits: P2 weapon %d durability %.2f -> %.2f, P1's %.2f -> %.2f\n",
                            EquippedWeapon(chara) != nullptr ? EquippedWeapon(chara)->item_no : -1, g_bot.p1[0], Durability(chara),
                            g_bot.p1[1], Durability(player));

                if (!(Durability(chara) < g_bot.p1[0] - 0.01f)) {
                    Fail("P2's hits did not wear P2's weapon");
                    return;
                }

                if (Durability(player) != g_bot.p1[1]) {
                    Fail("P2's hits wore the player's weapon");
                    return;
                }

                ((CDngStatusData *) UserStatus)->GetItem(ITEM_REPAIR_POWDER, 0);
                Next();
            }
            break;
        case 2:
            if (CurCombat().item == ITEM_REPAIR_POWDER && (g_bot.buttons & kInputRight) == 0) {
                Next();
            } else {
                TapAt((g_bot.t / 14) * 14, kInputRight);

                if (g_bot.t > 14 * 12) {
                    Fail("Right never picked the Repair Powder");
                }
            }
            break;
        case 3:
            TapAt(2, kInputSquare);

            if (g_bot.t == 30) {
                const WEAPON_HAVE *weapon = EquippedWeapon(chara);

                std::printf("coop-test: Repair Powder: P2 durability %.2f of %d\n", Durability(chara), weapon != nullptr ? weapon->durability : 0);

                if (weapon == nullptr || Durability(chara) != (float) weapon->durability) {
                    Fail("Repair Powder did not mend P2's weapon");
                    return;
                }

                // Setup: the mallet all but worn out.
                ((WEAPON_HAVE *) weapon)->durability_f = 0.05f;
                g_bot.value0 = CurCombat().breaks;
                g_bot.count0 = CurCombat().reloads;
                g_bot.first = weapon->item_no;
                Next();
            }
            break;
        case 4:
            if (g_bot.t % 12 == 1 && CurCombat().breaks == g_bot.value0) {
                float position[4];

                NowMonstorUnit->chara[g_bot.target][0].GetPosition(position);
                position[1] += 8.0f;
                MarkHit(NowColData->Set(position, 1, 1, 12.0f, 0.0f, 2, 2, 0, 0), HitKind::Melee);
            }

            if (CurCombat().breaks > g_bot.value0 && g_bot.tries++ == 20) {
                const WEAPON_HAVE *weapon = EquippedWeapon(chara);
                int                now = weapon != nullptr ? weapon->item_no : -1;

                std::printf("coop-test: broke: P2 weapon %d -> %d, hand reloads %d -> %d, model %d\n", g_bot.first, now, g_bot.count0,
                            CurCombat().reloads, (int) CurBody().weapon_loaded);

                if (now == g_bot.first) {
                    Fail("the broken weapon is still the one equipped");
                    return;
                }

                if (CurCombat().reloads <= g_bot.count0) {
                    Fail("the hand model did not follow the weapon change");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 600) {
                Fail("the worn-out weapon never broke");
            }
            break;
    }
}

// A monster's hit with flags at the partner, as a monster's attack records one (users' mask).
void MonsterHitOnPartner(int flags) {
    float position[4];

    sceVu0CopyVector(position, CurBody().pos);
    position[1] += 8.0f;
    NowColData->Set(position, 1, 6, 8.0f, 0.0f, 1, 2, flags, 0);
}

// --- ailment: a poisoning hit poisons P2 (its member's ailment, not the player's), the poison bites
// 4% of its life every three seconds while the player is untouched, an Antidote from the pack cures it;
// a freezing hit freezes it, and frozen it cannot swing until it thaws.
void Ailment() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                UserStatus->ailments[chara] = 0;
                g_bot.value0 = UserStatus->hp[player];
                g_bot.count0 = UserStatus->ailments[player];
                Next();
            }
            break;
        case 1:
            // Hits until the 65% roll poisons it (the partner is not made invincible in this test).
            if (g_bot.t % 70 == 1 && !PartnerAilment(AILMENT_POISON)) {
                MonsterHitOnPartner(0x200);
            }

            if (PartnerAilment(AILMENT_POISON)) {
                SetLife(MaxLife());
                g_bot.tries = Life();
                Next();
            } else if (g_bot.t > 1400) {
                Fail("poisoning hits never poisoned P2");
            }
            break;
        case 2:
            if (g_bot.t == 400) {
                int bite = std::max(1, (int) (0.04 * UserStatus->max_hp[chara]));

                std::printf("coop-test: poisoned: P2 life %d -> %d (bite %d each 180 ticks), P1 life %d -> %d, P1 ailments %#x -> %#x\n",
                            g_bot.tries, Life(), bite, g_bot.value0, (int) UserStatus->hp[player], g_bot.count0,
                            (unsigned) UserStatus->ailments[player]);

                if (Life() != g_bot.tries - 2 * bite) {
                    Fail("the poison did not bite P2 4% every three seconds");
                    return;
                }

                if (UserStatus->hp[player] != g_bot.value0 || UserStatus->ailments[player] != g_bot.count0) {
                    Fail("P2's poison touched the player");
                    return;
                }

                ((CDngStatusData *) UserStatus)->GetItem(ITEM_ANTIDOTE_DRINK, 0);
                Next();
            }
            break;
        case 3:
            if (CurCombat().item == ITEM_ANTIDOTE_DRINK && (g_bot.buttons & kInputRight) == 0) {
                Next();
            } else {
                TapAt((g_bot.t / 14) * 14, kInputRight);

                if (g_bot.t > 14 * 12) {
                    Fail("Right never picked the Antidote");
                }
            }
            break;
        case 4:
            TapAt(2, kInputSquare);

            if (g_bot.t == 30) {
                if (PartnerAilment(AILMENT_POISON)) {
                    Fail("the Antidote did not cure P2");
                    return;
                }

                MonsterHitOnPartner(0x100000);
                g_bot.count0 = CurCombat().blows;
                Next();
            }
            break;
        case 5:
            if (g_bot.t < 200) {
                g_bot.buttons = (g_bot.t / 6) % 2 == 0 ? kInputCross : 0;

                if (g_bot.t == 10 && !PartnerAilment(AILMENT_FREEZE)) {
                    Fail("a freezing hit did not freeze P2");
                    return;
                }

                if (CurCombat().blows != g_bot.count0 || CurBody().attacking) {
                    Fail("frozen P2 swung");
                    return;
                }
            } else if (!PartnerAilment(AILMENT_FREEZE)) {
                std::printf("coop-test: P2 thawed after %d ticks\n", g_bot.t);
                Finish(true, "");
            } else if (g_bot.t > 600) {
                Fail("P2 never thawed");
            }
            break;
    }
}

// --- trap: a trapped chest P2 opened (TrapOpenedByPartner, as coop_interact marks it) springs on P2:
// the game's own trap opcodes put the bomb at P2 and the ailment on P2, the player untouched.
void Trap() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    if (g_bot.step == 0 && g_bot.t >= 60 && Idle()) {
        UserStatus->ailments[chara] = 0;
        UserStatus->ailments[player] = 0;
        TrapOpenedByPartner();

        RS_STACKDATA argument;

        argument.type = RS_INT;
        argument.i = AILMENT_POISON;
        _SET_STATUS_ERR(&argument, 1);
        _BOM_SET(&argument, 0);

        int   bomb = NowColData->now_hit;
        float at[4];

        sceVu0CopyVector(at, NowColData->hit[bomb].pos);
        std::printf("coop-test: trap: P2 ailments %#x, P1 ailments %#x; bomb at (%.0f %.0f %.0f), %.0f from P2, %.0f from P1\n",
                    (unsigned) UserStatus->ailments[chara], (unsigned) UserStatus->ailments[player], at[0], at[1], at[2],
                    DistVector(at, CurBody().pos), DistVector(at, CharaMain.pos));

        if ((UserStatus->ailments[chara] & AILMENT_POISON) == 0 || (UserStatus->ailments[player] & AILMENT_POISON) != 0) {
            Fail("the trap's ailment did not go to P2 alone");
            return;
        }

        if (!(DistVector(at, CurBody().pos) < 20.0f) || (DistVector(CurBody().pos, CharaMain.pos) > 25.0f && DistVector(at, CharaMain.pos) < 20.0f)) {
            Fail("the trap's bomb did not go off at P2");
            return;
        }

        Finish(true, "");
    }
}

// --- spring: P2 standing in a heal spring's zone (the bot finds one on the floor and holds P2 there)
// is healed and its water refilled by its own position; the hurt player, away from it, is not.
void Spring() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                // A part on the floor with a healing zone, and the zone's centre.
                g_bot.target = -1;

                for (int i = 0; i < 400 && g_bot.target < 0; i++) {
                    int parts_no = NowDngMap->cells[i].parts_no;

                    if (parts_no != MAP_PARTS_NONE && NowDngMap->parts[parts_no].heal_on != 0) {
                        const CDungeonParts &part = NowDngMap->parts[parts_no];

                        g_bot.target = i;
                        g_bot.p2[0] = part.heal_pos[0] + 160.0f * (i % 20);
                        g_bot.p2[1] = part.heal_pos[1] - 2.0f;
                        g_bot.p2[2] = part.heal_pos[2] + 160.0f * (i / 20);
                    }
                }

                if (g_bot.target < 0) {
                    Fail("setup: no heal spring on this floor");
                    return;
                }

                // Setup: both hurt and P2 thirsty.
                SetLife(std::max(1, MaxLife() - 20));
                UserStatus->water_now[chara] = 10.0f;
                UserStatus->hp[player] = (s16) std::max(1, UserStatus->max_hp[player] - 10);
                g_bot.value0 = Life();
                g_bot.count0 = UserStatus->hp[player];
                g_bot.p1[0] = UserStatus->water_now[chara];
                std::printf("coop-test: heal spring at cell %d (%.0f %.0f %.0f); P2 life %d water %.1f, P1 life %d\n", g_bot.target,
                            g_bot.p2[0], g_bot.p2[1], g_bot.p2[2], g_bot.value0, g_bot.p1[0], g_bot.count0);
                Next();
            }
            break;
        case 1:
            // Setup: P2 held in the zone.
            CurBody().pos[0] = g_bot.p2[0];
            CurBody().pos[1] = g_bot.p2[1];
            CurBody().pos[2] = g_bot.p2[2];

            if (g_bot.t == 120) {
                std::printf("coop-test: in the spring: P2 life %d -> %d of %d, water %.1f -> %.1f; P1 life %d -> %d\n", g_bot.value0, Life(),
                            MaxLife(), g_bot.p1[0], UserStatus->water_now[chara], g_bot.count0, (int) UserStatus->hp[player]);

                if (Life() != MaxLife() || !(UserStatus->water_now[chara] > g_bot.p1[0] + 5.0f)) {
                    Fail("the spring did not heal P2 and refill its water");
                    return;
                }

                if (DistVector(CurBody().pos, CharaMain.pos) > 60.0f && UserStatus->hp[player] != g_bot.count0) {
                    Fail("P2's spring healed the player");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// --- motion: the member pad 2 plays (DC_COOP_PARTNER) walks with its run or walk motion playing on
// (its frame advancing), and after a tapped attack goes back to standing or moving within two seconds,
// not held on an attack pose. The script walks pad 2.
void Motion() {
    CCharacter *partner = CurBody().chara;
    float       time = partner->motion_type.state.time;
    bool        moving = CurBody().velocity[0] != 0.0f || CurBody().velocity[2] != 0.0f;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle() && moving) {
                g_bot.p1[0] = time;
                g_bot.value0 = 0;
                Next();
            } else if (g_bot.t > 2000) {
                Fail("setup: P2 never walked");
            }
            break;
        case 1:
            // Counts the ticks the motion's frame moved on while walking, and how far.
            if (moving && time != g_bot.p1[0]) {
                g_bot.value0++;

                if (time > g_bot.p1[0]) {
                    g_bot.p1[1] += time - g_bot.p1[0];
                }
            }

            g_bot.p1[0] = time;

            if (g_bot.t == 60) {
                std::printf("coop-test: chara %d walking: motion %d, frame %.1f, frame moved on %d of 60 ticks, %.3f frames a tick\n",
                            CurBody().loaded_chara, CurBody().motion, time, g_bot.value0, g_bot.p1[1] / 60.0f);

                if (CurBody().motion != 1 && CurBody().motion != 2) {
                    Fail("P2 walks without its walk or run motion");
                    return;
                }

                if (g_bot.value0 < 40) {
                    Fail("P2's walk motion does not play (it slides)");
                    return;
                }

                Next();
            }
            break;
        case 2: {
            // A tapped attack plays only the motions the game's tap plays for the character (Xiao's
            // wind-up and throw; Ruby's and Osmond's one shot motion; the others' swing), never a
            // charge or hold pose.
            static const int kTap[6][2] = {{0x24, -1}, {11, 13}, {0x24, -1}, {11, -1}, {0x25, -1}, {11, -1}};
            int              chara = CurBody().loaded_chara;

            TapAt(0, kInputCross);

            if (CurBody().attacking && CurBody().motion != kTap[chara][0] && CurBody().motion != kTap[chara][1] && CurBody().motion != 1 &&
                CurBody().motion != 0) {
                std::printf("coop-test: chara %d's tapped attack played motion %d\n", chara, CurBody().motion);
                Fail("a tapped attack played a motion the game's tap does not");
                return;
            }

            if (g_bot.t > 6 && !CurBody().attacking) {
                std::printf("coop-test: chara %d's tapped attack took %d ticks\n", chara, g_bot.t);
                Next();
            } else if (g_bot.t > 400) {
                Fail("the attack never ended");
            }
            break;
        }
        case 3:
            if (CurBody().motion == 0 || CurBody().motion == 1 || CurBody().motion == 2) {
                std::printf("coop-test: chara %d back to motion %d %d ticks after the attack\n", CurBody().loaded_chara, CurBody().motion, g_bot.t);
                Finish(true, "");
            } else if (g_bot.t > 120) {
                std::printf("coop-test: chara %d still on motion %d (frame %.1f) after the attack\n", CurBody().loaded_chara, CurBody().motion, time);
                Fail("P2 stays on an attack pose after the attack");
            }
            break;
    }
}

// --- propeller: P2 Osmond's propeller (the "tukene1" frame) turns from tick to tick, as the player's.
void Propeller() {
    CFrame *propeller = CurBody().chara != nullptr && CurBody().chara->frame != nullptr
                            ? CurBody().chara->frame->SearchFrame((char *) "tukene1")
                            : nullptr;

    if (CurBody().loaded_chara != CHARA_OSMOND || propeller == nullptr) {
        if (g_bot.t > 600) {
            Fail("setup: P2 is not Osmond with a propeller frame (DC_COOP_PARTY=6 DC_COOP_PARTNER=5)");
        }

        return;
    }

    // The turn as drawn, not the rotation asked for.
    sceVu0FVECTOR rotation = {0.0f, PropellerTurn(CurBody().chara), 0.0f, 0.0f};

    if (g_bot.t > 60 && g_bot.t <= 120) {
        if (std::fabs(rotation[1] - g_bot.p1[0]) > 0.01f) {
            g_bot.value0++;
        }
    }

    g_bot.p1[0] = rotation[1];

    if (g_bot.t == 121) {
        std::printf("coop-test: Osmond's propeller turned on %d of 60 ticks (now %.2f)\n", g_bot.value0, rotation[1]);

        if (g_bot.value0 < 50) {
            Fail("P2 Osmond's propeller does not spin");
            return;
        }

        Finish(true, "");
    }
}

// --- sparkle: a heal spring's heal on P2 (PartnerSpringHeal, as standing in one does) sets off P2's
// own heal sparkle, drawn around P2, and not the player's.
void Sparkle() {
    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                // Setup: the partner hurt, so the spring heals it and the sparkle plays.
                SetLife(std::max(1, MaxLife() - 20));
                PartnerSpringHeal();
                Next();
            }
            break;
        case 1:
            if (g_bot.t == 20) {
                float at[4] = {g_heal_drawn_at[0], g_heal_drawn_at[1], g_heal_drawn_at[2], 1.0f};

                std::printf("coop-test: P2 sparkle %d drawn at (%.0f %.0f %.0f), %.1f from P2, %.1f from P1; the player's sparkle %d\n",
                            (int) g_heal.active, at[0], at[1], at[2], DistVector(at, CurBody().pos), DistVector(at, CharaMain.pos),
                            (int) HealEffect.active);

                if (g_heal.active == 0 || DistVector(at, CurBody().pos) > 3.0f) {
                    Fail("P2's spring heal did not set off a sparkle around P2");
                    return;
                }

                if (HealEffect.active != 0) {
                    Fail("P2's spring heal set off the player's sparkle");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// --- leash: P2 walks away from the player (the script walks pad 2 each way in turn) and is never put
// back beside it: it gets well past the old leash (220) and no tick moves it more than a step.
void Leash() {
    float dx = CurBody().pos[0] - CharaMain.pos[0];
    float dz = CurBody().pos[2] - CharaMain.pos[2];
    float apart = sqrtf(dx * dx + dz * dz);

    if (g_bot.t > 60) {
        float step = sqrtf((CurBody().pos[0] - g_bot.p1[0]) * (CurBody().pos[0] - g_bot.p1[0]) +
                           (CurBody().pos[2] - g_bot.p1[2]) * (CurBody().pos[2] - g_bot.p1[2]));

        // A pull-back: P2 far out (past where a floor's arrival places it) and then moved in by more than
        // a step in one tick. The arrival's own placement, near the player, is not one.
        if (step > 20.0f && CurBody().pos[1] > -90.0f && g_bot.p2[0] > 150.0f && apart < g_bot.p2[0]) {
            std::printf("coop-test: P2 jumped %.0f in a tick at %.0f apart (tick %d)\n", step, g_bot.p2[0], g_bot.t);
            Fail("P2 was put back beside the player");
            return;
        }

        g_bot.p2[1] = std::max(g_bot.p2[1], apart);
    }

    g_bot.p2[0] = apart;
    sceVu0CopyVector(g_bot.p1, CurBody().pos);

    if (g_bot.t == 2400) {
        std::printf("coop-test: P2 got %.0f from the player (the old leash was 220)\n", g_bot.p2[1]);

        if (g_bot.p2[1] < 240.0f) {
            Fail("P2 never got past the old leash distance");
            return;
        }

        Finish(true, "");
    }
}

// --- p1down: the player's life runs out while P2 is up and beside it: the game plays on (no death, no
// leaving the dungeon), the player lies down, and P2 standing by gets it up.
void P1Down() {
    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                // Setup: the player's life gone, as a monster's last blow would leave it.
                UserStatus->hp[UserStatus->cur_chara] = 0;
                BtActStatus.invincible_frames = 0;
                Next();
            }
            break;
        case 1:
            if (!CoopPlainPlay()) {
                std::printf("coop-test: task %#x with P2 up\n", (int) gameTask);
                Fail("the player's death ended the run while P2 was up");
                return;
            }

            if (ResidentOwn().down_ticks > 0) {
                // p1still (Jep's 2026-10-20 playtest: down, Toan still spun with the stick): the script holds
                // pad 1's stick over from tick 700, and the player lying down must not turn.
                sceVu0FVECTOR rotation;

                CharaFrame->GetRotation(rotation);
                if (g_bot.value0 == 0) {
                    g_bot.yaw0 = rotation[1];
                    g_bot.seen = 0;
                } else if (std::strcmp(g_bot.test, "p1still") == 0 && std::fabs(rotation[1] - g_bot.yaw0) > 0.01f) {
                    std::printf("coop-test: the player turned while down (%.3f to %.3f)\n", g_bot.yaw0, rotation[1]);
                    Fail("the player turned while down");
                    return;
                }
                g_bot.seen++;
                g_bot.value0 = 1;
            }

            if (g_bot.value0 != 0 && ResidentOwn().down_ticks == 0 && UserStatus->hp[UserStatus->cur_chara] > 0) {
                std::printf("coop-test: the player was down %d ticks and got up after %d ticks, life %d/%d\n", g_bot.seen, g_bot.t,
                            (int) UserStatus->hp[UserStatus->cur_chara], (int) UserStatus->max_hp[UserStatus->cur_chara]);
                Finish(true, "");
            } else if (g_bot.t > 900) {
                Fail("the player never got up");
            }
            break;
    }
}

// --- p1poison / p1fall (Jep's 2026-10-24 playtest: Toan died to poison and no death animation played):
// the player's life runs out while P2 is up, to poison (p1poison: the drain shown over frames, so the
// game counts it dead while the bar still moves) or all at once (p1fall); it goes down and its fall,
// the death motion (0x17), plays to its end, as the game's own death plays it. p1press (Jep's retest:
// he could still attack while down, in slow attack motions): as p1fall with pad 1 mashing Cross (attack) and
// the stick held (p1-press-down.txt); lying down it never acts, its motion only the fall.
void P1Fall() {
    bool poison = std::strcmp(g_bot.test, "p1poison") == 0;
    bool press = std::strcmp(g_bot.test, "p1press") == 0;
    int  chara = UserStatus->cur_chara;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= (press ? 300 : 60) && Idle()) {
                if (poison) {
                    UserStatus->hp[chara] = 1;
                    UserStatus->next_hp[chara] = 1;
                    UserStatus->life_step[chara] = 0;
                    UserStatus->ailments[chara] |= AILMENT_POISON;
                    std::printf("coop-test: the player poisoned at life 1/%d\n", (int) UserStatus->max_hp[chara]);
                } else {
                    UserStatus->hp[chara] = 0;
                }
                BtActStatus.invincible_frames = 0;
                g_bot.value0 = 0;
                g_bot.count0 = 0;
                g_bot.swing = -1.0f;
                Next();
            }
            break;
        case 1: {
            if (!CoopPlainPlay()) {
                std::printf("coop-test: task %#x with P2 up\n", (int) gameTask);
                Fail("the player's death ended the run while P2 was up");
                return;
            }

            if (ResidentOwn().down_ticks <= 0) {
                if (g_bot.value0 != 0) {
                    std::printf("coop-test: up after %d ticks down; furthest into the fall %.1f\n", g_bot.count0, g_bot.swing);
                    Fail("the player got up before its fall played");
                } else if (g_bot.t > 600) {
                    Fail("the player never went down");
                }
                return;
            }

            float start = CharaMain.motion_type.motion_info[23].start;
            float end = CharaMain.motion_type.motion_info[23].end;
            float time = CharaMain.motion_type.state.time;

            if (g_bot.value0 == 0) {
                std::printf("coop-test: the player is down at tick %d (motion %d, time %.1f, fall %.1f to %.1f)\n", g_bot.t,
                            (int) CharaMain.motion_no, time, start, end);
                g_bot.value0 = 1;
            }

            g_bot.count0++;

            // Lying down, no attack, item or action starts and no other motion plays.
            if (g_bot.count0 >= 3 && (BtActStatus.action_on != 0 || CharaMain.motion_no != 0x17)) {
                std::printf("coop-test: %d ticks down: action %d, motion %d\n", g_bot.count0, (int) BtActStatus.action_on,
                            (int) CharaMain.motion_no);
                Fail("the player acted while down");
                return;
            }

            if (CharaMain.motion_no == 0x17) {
                g_bot.swing = std::max(g_bot.swing, time - start);
            }

            // At the fall's end it lies still on its last frame (no second fall) for 20 ticks.
            if (g_bot.value0 >= 2) {
                if (CharaMain.motion_no != 0x17 || time < end - 3.0f || time > end + 1.0f) {
                    std::printf("coop-test: %d ticks after the fall: motion %d, time %.1f of %.1f\n", g_bot.value0 - 2,
                                (int) CharaMain.motion_no, time, end);
                    Fail("the player did not lie still after its fall");
                } else if (++g_bot.value0 >= 22) {
                    Finish(true, "");
                }
            } else if (CharaMain.motion_no == 0x17 && time >= end - 3.0f && time <= end + 1.0f) {
                std::printf("coop-test: the fall played to its end (%.1f of %.1f) %d ticks after going down\n", time, end, g_bot.count0);
                g_bot.value0 = 2;
            } else if (g_bot.count0 > 100) {
                std::printf("coop-test: down %d ticks: motion %d, time %.1f, furthest into the fall %.1f of %.1f\n", g_bot.count0,
                            (int) CharaMain.motion_no, time, g_bot.swing, end - start);
                Fail("the player went down without its fall");
            }
            break;
        }
    }
}
