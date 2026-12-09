// coop_combat_test.cpp's part: wear, ailments, traps and falls. Included by coop_combat_test.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// --- bothdown: the player down while P2 is up, then P2 down too: the game's death runs to its game
// over (out of the dungeon), not to another member, though the party has others alive.
void BothDownTest() {
    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                UserStatus->hp[UserStatus->cur_chara] = 0;
                BtActStatus.invincible_frames = 0;
                Next();
            }
            break;
        case 1:
            if (g_bot.t == 30) {
                // Setup: P2 knocked down too.
                SetLife(0);
                CurBody().down = kDownTicks;
                CurBody().attacking = false;
                PlayMotion(kDownMotion, 2);
            }

            if (gameTask == GAME_TASK_DEAD_GAMEOVER) {
                std::printf("coop-test: both down: the game over after %d ticks\n", g_bot.t);
                Finish(true, "");
            } else if (gameTask == GAME_TASK_DEAD_CHANGE_CHARA) {
                Fail("both down went to another member, not the game over");
            } else if (g_bot.t > 900) {
                std::printf("coop-test: task %#x\n", (int) gameTask);
                Fail("both down never reached the game over");
            }
            break;
    }
}

// --- deathwall: a bat the bot kills five units off a wall, its knockback thrown at the wall, falls to
// the ground and is gone as one killed in the open is: on the ground within kDeathFallTicks of the kill
// (the script's first 33 ticks are its death cry, the fall from flying height about 20 more), gone
// (state -1) within kDeathGoneTicks. Retail hung it in the air until its death script's timeout (180
// ticks) and then put it on the ground (Jep's playtest note 39); DC_COOP_MUTATE=deathwall is that, the twin.
// Setup: the floor's bats sleep far off, so the bot takes one to a spot near the player (where it wakes)
// with a wall within reach, and holds it there until it is awake and its height above the ground measured.
// The kill is the game's own: life 0, the hit's knockback, and the monster's script 120 (its death), as
// CheckDmg's kill has CMonstorUnit::Step run it.
constexpr int kDeathFallTicks = 120;
constexpr int kDeathGoneTicks = 170;
constexpr int kDeathPolys = 4096;

CCPoly g_death_polys[kDeathPolys];
COOP_LOCAL(g_death_polys, "a test's hook or line (this copy's)");

bool IsBat(int i) {
    const MONSTOR &monster = NowMonstorUnit->monster[i];
    int            base = monster.base_model;

    if (base < 0 || base >= 9) {
        return false;
    }

    const char *script = NowMonstorUnit->model[base].script_name;
    return std::strcmp(script, "e60a") == 0 || std::strcmp(script, "e61a") == 0;
}

// The nearest wall within 28 units of position, as a unit direction and a distance, looked for at the
// height a monster's own wall check uses (5 above it), in sixteen directions.
bool NearWall(const float *position, float *direction, float *distance) {
    float at[4];
    float from[4];
    float to[4];
    float hit[4];

    sceVu0CopyVector(at, (float *) position);
    int count = setCollisionData(NowDngMap, g_death_polys, at, 30.0f, 2.0f);

    if (count <= 0 || count >= kDeathPolys) {
        return false;
    }

    float best = 1.0e9f;

    for (int k = 0; k < 16; k++) {
        float angle = (float) k * (2.0f * PI / 16.0f);
        float d[4] = {std::sin(angle), 0.0f, std::cos(angle), 0.0f};

        sceVu0CopyVector(from, at);
        from[1] += 5.0f;
        sceVu0CopyVector(to, from);
        to[0] += 28.0f * d[0];
        to[2] += 28.0f * d[2];

        if (CheckHit(g_death_polys, count, from, to, hit, 1, 0) >= 0) {
            float h = std::hypot(hit[0] - from[0], hit[2] - from[2]);

            if (h < best) {
                best = h;
                sceVu0CopyVector(direction, d);
            }
        }
    }

    *distance = best;
    return best < 28.0f;
}

void DeathWall() {
    MONSTOR *bat = g_bot.target >= 0 ? &NowMonstorUnit->monster[g_bot.target] : nullptr;

    BtActStatus.invincible_frames = std::max((int) BtActStatus.invincible_frames, 2); // P1 waits unharmed

    switch (g_bot.step) {
        case 0: { // a bat, and a spot by the player 5 units off a wall at a bat's flying height
            if (g_bot.t < 60) {
                break;
            }

            for (int i = 0; i < 16 && g_bot.target < 0; i++) {
                const MONSTOR &monster = NowMonstorUnit->monster[i];

                if (monster.state != -1 && monster.hp > 0 && monster.revealed != 0 && IsBat(i)) {
                    g_bot.target = i;
                }
            }

            if (g_bot.target < 0) {
                Fail("precondition: no bat on the floor");
                return;
            }

            for (int r = 20; r <= 140; r += 20) {
                for (int k = 0; k < 16; k++) {
                    float angle = (float) k * (2.0f * PI / 16.0f);
                    float spot[4] = {CharaMain.pos[0] + r * std::sin(angle), CharaMain.pos[1] + 21.0f, CharaMain.pos[2] + r * std::cos(angle), 1.0f};
                    float direction[4];
                    float distance;

                    if (!NearWall(spot, direction, &distance) || distance < 6.0f) {
                        continue;
                    }

                    spot[0] += (distance - 5.0f) * direction[0];
                    spot[2] += (distance - 5.0f) * direction[2];
                    sceVu0CopyVector(g_bot.p1, spot);
                    sceVu0CopyVector(g_bot.p2, direction);
                    std::printf("coop-test: deathwall: bat %d (%s) taken to (%.0f %.0f %.0f), %d from the player, 5 off a wall (%.0f %.0f)\n",
                                g_bot.target, NowMonstorUnit->model[NowMonstorUnit->monster[g_bot.target].base_model].script_name, spot[0], spot[1],
                                spot[2], r, direction[0] * 100.0f, direction[2] * 100.0f);
                    Next();
                    return;
                }
            }

            Fail("precondition: no wall within reach of a spot near the player");
            break;
        }
        case 1: // held at the spot until awake and measured, then the kill
            NowMonstorUnit->chara[g_bot.target][0].SetPosition(g_bot.p1);

            if (bat->state == 2 && g_bot.t >= 30 && bat->ground_distance >= 10.0f) {
                sceVu0CopyVector(bat->knockback_direction, g_bot.p2);
                bat->knockback[0] = 1.5f;
                bat->knockback[1] = 0.15f;
                bat->last_attacker = UserStatus->cur_chara;
                bat->hp = 0;
                NowMonstorUnit->alive_count--;

                int saved = NowMonstorUnit->current_monster;

                NowMonstorUnit->current_monster = g_bot.target;
                NowMonstorUnit->interpreter[g_bot.target].run(120);
                NowMonstorUnit->script_state[g_bot.target] = 1;
                NowMonstorUnit->current_monster = saved;
                g_bot.first = -1;
                std::printf("coop-test: deathwall: bat %d (%s) killed %.1f above the ground, 5 off a wall, knocked at it\n", g_bot.target,
                            NowMonstorUnit->model[bat->base_model].script_name, bat->ground_distance);
                Next();
            } else if (g_bot.t > 600) {
                char why[128];

                std::snprintf(why, sizeof why, "precondition: the bat at the spot never woke in the air (state %d, %.1f above the ground)", bat->state,
                              bat->ground_distance);
                Fail(why);
            }
            break;
        case 2: // the fall, then gone
            if (g_bot.first < 0 && bat->state == 2 && bat->ground_distance < 5.0f) {
                g_bot.first = g_bot.t;
                std::printf("coop-test: deathwall: on the ground %d ticks after the kill\n", g_bot.t);
            }

            if (bat->state == -1) {
                std::printf("coop-test: deathwall: gone %d ticks after the kill, on the ground at %d\n", g_bot.t, g_bot.first);

                if (g_bot.first < 0 || g_bot.first > kDeathFallTicks) {
                    Fail("the bat hung in the air against the wall instead of falling");
                } else if (g_bot.t > kDeathGoneTicks) {
                    Fail("the bat took too long to go");
                } else {
                    Finish(true, "");
                }
            } else if (g_bot.t > 600) {
                Fail("the bat never went");
            }
            break;
    }
}

// --- stats: each member pad 2 takes up (the script presses L3) plays on its own life, defence and
// attack, worked out here from the save on their own; none on the controlled character's (Toan's).
void Stats() {
    int chara = CurBody().loaded_chara;
    int player = UserStatus->cur_chara;

    if (chara == g_bot.last || !Idle() || CurCombat().scale != 1.0f) {
        if (g_bot.t > 7000) {
            Fail("fewer than five members were taken up");
        }

        return;
    }

    g_bot.last = chara;

    int  life_max = UserStatus->max_hp[chara];
    int  guard = UserStatus->defense[chara] * ((UserStatus->ailments[chara] & AILMENT_STAMINA) != 0 ? 2 : 1);
    int  attack = ExpectedAttack(chara);
    bool ok = MaxLife() == life_max && Life() <= MaxLife() && Guard(chara) == guard && Damage() == attack;

    std::printf("coop-test: stats chara %d: life max %d (save %d), guard %d (save %d), attack %d (expect %d); player chara %d max %d "
                "guard %d attack %d -> %s\n",
                chara, MaxLife(), life_max, Guard(chara), guard, Damage(), attack, player, UserStatus->max_hp[player],
                UserStatus->defense[player], ExpectedAttack(player), ok ? "ok" : "WRONG");

    if (!ok) {
        Fail("a member's stats are not its own");
        return;
    }

    if (chara != player) {
        g_bot.seen |= 1 << chara;
    }

    int members = 0;

    for (int i = 0; i < 6; i++) {
        members += (g_bot.seen >> i) & 1;
    }

    if (members >= 5) {
        Finish(true, "");
    }
}

} // namespace

void CombatTestTick() {
    static const char *test = TestEnv("DC_COOP_TEST");

    if (test == nullptr) {
        return;
    }
    // (R3 lane D, Jep 11-28: the combat bot plays player 2's body, slot 1, the one every check below always read: one scope for all)
    BodyScope two(PlayerSlot(2));

    g_bot.test = test;

    if (g_bot.done) {
        if (g_bot.stop_in > 0 && --g_bot.stop_in == 0) {
            dc::app::GameRequestStop();
        }

        return;
    }

    // The mode first: a dungeon floor, co-op on and the partner on it.
    if (!g_bot.mode) {
        if (!Enabled() || NowDngMap == nullptr || CharaFrame == nullptr || !CurBody().visible || CurBody().loaded_chara < 0) {
            return;
        }

        g_bot.mode = true;
        std::printf("coop-test: mode dungeon %d floor %d, task %d, P2 chara %d (%s), P1 chara %d, test %s, mutation %s\n",
                    (int) selectMapNo, (int) UserStatus->cur_floor, (int) gameTask, CurBody().loaded_chara,
                    OwnLife(CurBody().loaded_chara) ? "joined" : "stand-in", (int) UserStatus->cur_chara, test,
                    TestEnvOr("DC_COOP_MUTATE", "none"));
        sceVu0CopyVector(g_bot.p1_last, CharaFrame->position);
    }

    // coop-osmondflash: the steps begin at the floor's first tick of play. The partner is up from the floor's arrival
    // scene on (B1's script 100, some 350 ticks, the partner standing in it), and a bot that started there pressed while
    // neither player could act: effectblock's one Cross went nowhere and it gave up before play began. Once in play, a
    // task the test itself starts (a menu, a death) no longer holds it.
    if (!g_bot.playing) {
        if (!CoopPlainPlay()) {
            return;
        }

        g_bot.playing = true;
        std::printf("coop-test: play from task %d\n", (int) gameTask);
    }

    if (++g_bot.ticks > kRunTicks) {
        char why[96];

        std::snprintf(why, sizeof why, "timed out at step %d", g_bot.step);
        Fail(why);
        return;
    }

    g_bot.t++;

    // The scripted player's walk, for the panel test.
    g_bot.moving = DistVector(g_bot.p1_last, CharaFrame->position) > 0.3f ? g_bot.moving + 1 : 0;
    sceVu0CopyVector(g_bot.p1_last, CharaFrame->position);

    // Setup for the single-player feature tests: the partner takes no harm, so a monster cannot
    // knock it down mid-test. Not for the tests that read life (stats, ailment, bothdown, p2guard).
    if (std::strcmp(test, "stats") != 0 && std::strcmp(test, "ailment") != 0 && std::strcmp(test, "bothdown") != 0 &&
        std::strcmp(test, "p2guard") != 0) {
        BodyHoldUnhurt(2);
    }

    if (std::strcmp(test, "combo") == 0) { // coop-swapcombo
        Combo();
    } else if (std::strcmp(test, "charge") == 0) {
        Charge();
    } else if (std::strcmp(test, "lock") == 0) {
        Lock();
    } else if (std::strcmp(test, "aim") == 0) {
        Aim();
    } else if (std::strcmp(test, "item") == 0) {
        Item();
    } else if (std::strcmp(test, "weapon") == 0) {
        Weapon();
    } else if (std::strcmp(test, "weaponzone") == 0) { // coop: gaps2
        WeaponZone();
    } else if (std::strcmp(test, "fightzone") == 0) { // coop: gaps2
        FightZone();
    } else if (std::strcmp(test, "panel") == 0) {
        Panel();
    } else if (std::strcmp(test, "stats") == 0) {
        Stats();
    } else if (std::strcmp(test, "wheel") == 0) {
        Wheel();
    } else if (std::strcmp(test, "reset") == 0) {
        Reset();
    } else if (std::strcmp(test, "ring") == 0) {
        Ring();
    } else if (std::strcmp(test, "flash") == 0) {
        Flash();
    } else if (std::strcmp(test, "effectblock") == 0) {
        EffectBlock();
    } else if (std::strcmp(test, "weaponpanel") == 0) {
        WeaponPanel();
    } else if (std::strcmp(test, "swapicon") == 0) {
        SwapIcon();
    } else if (std::strcmp(test, "swapspeed") == 0) {
        SwapSpeed();
    } else if (std::strcmp(test, "p2guard") == 0) {
        P2Guard();
    } else if (std::strcmp(test, "thirst") == 0) {
        Thirst();
    } else if (std::strcmp(test, "abs") == 0 || std::strcmp(test, "absp1") == 0) {
        Abs();
    } else if (std::strcmp(test, "wear") == 0) {
        Wear();
    } else if (std::strcmp(test, "ailment") == 0) {
        Ailment();
    } else if (std::strcmp(test, "trap") == 0) {
        Trap();
    } else if (std::strcmp(test, "spring") == 0) {
        Spring();
    } else if (std::strcmp(test, "motion") == 0) {
        Motion();
    } else if (std::strcmp(test, "propeller") == 0) {
        Propeller();
    } else if (std::strcmp(test, "sparkle") == 0) {
        Sparkle();
    } else if (std::strcmp(test, "leash") == 0) {
        Leash();
    } else if (std::strcmp(test, "p1down") == 0 || std::strcmp(test, "p1still") == 0) {
        P1Down();
    } else if (std::strcmp(test, "p1poison") == 0 || std::strcmp(test, "p1fall") == 0 || std::strcmp(test, "p1press") == 0) {
        P1Fall();
    } else if (std::strcmp(test, "bothdown") == 0) {
        BothDownTest();
    } else if (std::strcmp(test, "deathwall") == 0) { // coop: deathwall
        DeathWall();
    } else {
        Fail("unknown test");
    }
}

std::uint16_t CombatTestP1Buttons() {
    return g_bot.test != nullptr && g_bot.mode && !g_bot.done ? g_bot.p1_buttons : 0;
}

bool CombatTestPad(InputPadState &pad) {
    g_bot.live_was = g_bot.live;
    g_bot.live = pad.buttons;

    if (g_bot.test == nullptr || !g_bot.mode || std::strcmp(g_bot.test, "stats") == 0) {
        return false;
    }

    pad.buttons = g_bot.buttons;

    if (g_bot.steer) {
        pad.left_x = g_bot.lx;
        pad.left_y = g_bot.ly;
    }

    return true;
