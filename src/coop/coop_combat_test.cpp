// The co-op combat test bot (DC_COOP_TEST=charge|lock|aim|item|weapon|panel|stats): an in-game
// player for pad 2's combat buttons that steps one feature through with timeouts and asserts on the
// game's own state, then prints "RESULT: PASS <test>" or "RESULT: FAIL <test>: why" and ends the
// run. scenarios/combat/run.ps1 runs each test and its mutation twin (DC_COOP_MUTATE, which must
// make it fail). The bot reads only game state and holds only pad 2's buttons, so it is the same in
// every copy; nothing here runs unless DC_COOP_TEST is set.

#include "coop/game_ns.hpp"
#include "coop/coop.hpp"

#include <libvu0.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "btactstatus.hpp"
#include "character.hpp"
#include "dun/gameloop.hpp"
#include "framevu1.hpp"
#include "app/gameloop.hpp"
#include "itemdata.hpp"
#include "mathutil.hpp"
#include "monstorunit.hpp"
#include "userstatus.hpp"
#include "hitmark.hpp"
#include "dungeonparts.hpp"
#include "dungeonmap.hpp"
#include "runscript_opcodes.hpp"
#include "btsysscript.hpp"
#include "runscript.hpp"
#include "collisiondata.hpp"
#include "collision.hpp"
#include "dngstatusdata.hpp"
#include "menu_inventory.hpp"

#include "coop/coop_combat.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp" // R3 S3
#include "coop/coop_actor.hpp" // coop-actorswap
#include "coop/coop_audio.hpp" // coop-comboaudio: KeySoundsRead
#include "coop/coop_party.hpp"
#include "coop/coop_wheel.hpp"
#include "coop/coop_prompt.hpp"   // coop-swapcombo
#include "coop/coop_fullmenu.hpp" // coop-swapcombo
#include "coop/netplay.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

namespace dc::game {
extern CFrameVu1 *CharaFrame;
extern s32        gameTask;
} // namespace dc::game

namespace coop {

namespace {

// The whole run's limit, in ticks of play.
constexpr int kRunTicks = 9000;

struct Bot {
    const char   *test = nullptr;
    bool          mode = false;
    bool          playing = false; // the floor's first tick of play seen (Started)
    bool          done = false;
    int           stop_in = 0;
    int           ticks = 0;
    int           step = 0;
    int           t = 0;
    std::uint16_t buttons = 0;
    bool          steer = false;
    std::uint8_t  lx = kInputAxisCentre;
    std::uint8_t  ly = kInputAxisCentre;

    // Per test.
    int   chara = -1;
    int   expect = 0;
    int   count0 = 0;
    int   value0 = 0;
    int   blow_first = -1; // root1 design E: the charged release's first blow's damage
    int   target = -1;
    int   first = -1;
    int   candidates = 0;
    int   tries = 0;
    float yaw0 = 0.0f;
    float swing = 0.0f;
    float p1[4] = {};
    float p2[4] = {};
    float p1_last[4] = {};
    int   moving = 0;
    int   seen = 0;
    int   last = -1;

    // Pad 2 as the script holds it (the wheel reads it, not the bot), and what the wheel test saw.
    std::uint16_t live = 0;
    std::uint16_t live_was = 0;
    bool          opened_charging = false;

    // coop-comboaudio: pad 1's buttons the bot presses (CombatTestP1Buttons, through the pad's read; 0 none).
    std::uint16_t p1_buttons = 0;
};

Bot g_bot;
COOP_LOCAL(g_bot, "a test's hook or line (this copy's)");

void Next() {
    g_bot.step++;
    g_bot.t = 0;
    g_bot.buttons = 0;
    g_bot.steer = false;
}

void Finish(bool pass, const char *why) {
    std::printf("RESULT: %s %s%s%s\n", pass ? "PASS" : "FAIL", g_bot.test, pass ? "" : ": ", pass ? "" : why);
    std::fflush(stdout);
    g_bot.done = true;
    g_bot.stop_in = 30;
    g_bot.buttons = 0;
    g_bot.steer = false;
}

void Fail(const char *why) {
    Finish(false, why);
}

// Holds mask on ticks t0 to t0+3 of the step, so it is one press.
void TapAt(int t0, std::uint16_t mask) {
    if (g_bot.t >= t0 && g_bot.t < t0 + 4) {
        g_bot.buttons |= mask;
    } else if (g_bot.t >= t0 + 4 && g_bot.t < t0 + 6) {
        g_bot.buttons &= ~mask;
    }
}

bool Idle() {
    return !CurBody().attacking && !CurCombat().charging && CurBody().down == 0 && !CurCombat().panel;
}

// The blow a member makes before any charge, worked out here from the save and the game's tables on
// their own (not through the combat code): its equipped weapon, or its starting weapon's table entry,
// Ruby and Osmond half attack and half magic, doubled by its own stamina.
int ExpectedAttack(int chara) {
    static const int kStarter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                    ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};
    int slot = UserStatus->equipped_weapon_slot[chara];
    int attack = 0;
    int magic = 0;

    if (slot >= 0 && slot < 11 && UserStatus->chara_weapons[chara][slot].item_no > 0) {
        attack = UserStatus->chara_weapons[chara][slot].attack;
        magic = UserStatus->chara_weapons[chara][slot].magic;
    } else if (COM_ITEM_INFO *info = GetCommonItemInfo(kStarter[chara])) {
        if (WEAPON_DATA *data = GetWeaponDataInfo((s32) info->index)) {
            attack = data->attack;
            magic = data->magic;
        }
    }

    int damage = chara == CHARA_RUBY || chara == CHARA_OSMOND ? (attack >> 1) + (magic >> 1) : attack;

    damage = std::max(damage, 1);
    return (UserStatus->ailments[chara] & AILMENT_STAMINA) != 0 ? damage * 2 : damage;
}

bool Candidate(int i, float range_scale) {
    const MONSTOR &monster = NowMonstorUnit->monster[i];
    float          position[4];

    if (monster.state != 2 || monster.hp <= 0 || monster.revealed == 0 || monster.lockon_enabled == 0 ||
        monster.kind == MONSTER_KIND_NO_LOCK_ON) {
        return false;
    }

    NowMonstorUnit->chara[i][0].GetPosition(position);
    return DistVector(position, CurBody().pos) < monster.lock_range * range_scale && std::fabs(position[1] - CurBody().pos[1]) < 60.0f;
}

int CountCandidates() {
    int count = 0;

    for (int i = 0; i < 16; i++) {
        count += Candidate(i, 0.9f) ? 1 : 0;
    }

    return count;
}

float Wrap(float angle) {
    while (angle > PI) {
        angle -= 2.0f * PI;
    }

    while (angle < -PI) {
        angle += 2.0f * PI;
    }

    return angle;
}

float Yaw() {
    sceVu0FVECTOR rotation;

    CurBody().chara->frame->GetRotation(rotation);
    return rotation[1];
}

// --- charge: a level-one release lands base x1.5; a level-two release lands base x1.5 and a wave
// of base x1.5.
void Charge() {
    int chara = CurBody().loaded_chara;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                g_bot.chara = chara;
                g_bot.expect = (int) ((float) ExpectedAttack(chara) * 1.5f);
                std::printf("coop-test: charge chara %d base %d, expect %d at both levels\n", chara, ExpectedAttack(chara), g_bot.expect);
                Next();
            }
            break;
        case 1:
            g_bot.buttons = kInputCross;

            if (CurCombat().charging && CurCombat().charge_level >= 1) {
                g_bot.buttons = 0;
                g_bot.count0 = CurCombat().blows;
                Next();
            } else if (g_bot.t > 400) {
                Fail("the charge never reached level 1");
            }
            break;
        case 2:
            if (CurCombat().blows > g_bot.count0) {
                std::printf("coop-test: level-1 release %d damage (expect %d)\n", CurCombat().last_blow_damage, g_bot.expect);

                if (CurCombat().last_blow_damage != g_bot.expect) {
                    Fail("level-1 release damage is not base x1.5");
                    return;
                }

                Next();
            } else if (g_bot.t > 240) {
                Fail("no blow after the level-1 release");
            }
            break;
        case 3:
            if (g_bot.t >= 30 && Idle()) {
                // Setup: the member's event skill, which the second level needs.
                UserStatus->skill_owned[chara] = 1;
                g_bot.value0 = CurCombat().waves;
                Next();
            }
            break;
        case 4:
            g_bot.buttons = kInputCross;

            if (CurCombat().charging && CurCombat().charge_level >= 2) {
                g_bot.buttons = 0;
                g_bot.count0 = CurCombat().blows;
                Next();
            } else if (g_bot.t > 600) {
                Fail("the charge never reached level 2");
            }
            break;
        case 5:
            if (CurCombat().blows > g_bot.count0 && CurCombat().waves > g_bot.value0) {
                std::printf("coop-test: level-2 release %d damage, wave %d (expect %d each)\n", CurCombat().last_blow_damage,
                            CurCombat().last_wave_damage, g_bot.expect);

                if (CurCombat().last_blow_damage != g_bot.expect || CurCombat().last_wave_damage != g_bot.expect) {
                    Fail("level-2 release or wave damage is not base x1.5");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 240) {
                Fail("no blow and wave after the level-2 release");
            }
            break;
    }
}

// coop-comboaudio: one player's combo and charged attack by numbers, for P2's against P1's own with the same member and weapon:
// the key sounds in order, the gauge at the combo's end, at the release, at the charged attack's end and 20 ticks on, and the
// height over the release's spot each tick of the charged attack (its peak and its ticks above 0.5).
struct ComboTrace {
    bool  done = false;
    int   sounds[64] = {};
    int   sound_count = 0;
    float gauge_combo = 0.0f;
    float gauge_release = 0.0f;
    float gauge_end = 0.0f;
    float gauge_after = 0.0f;
    float y0 = 0.0f;
    float peak = 0.0f;
    int   air = 0;
};

ComboTrace g_trace[2];
COOP_LOCAL(g_trace, "a test's hook or line (this copy's)");

void TraceSounds(int player) {
    const int *list = nullptr;
    int        n = KeySoundsRead(player, &list);

    g_trace[player - 1].sound_count = n;
    std::copy(list, list + n, g_trace[player - 1].sounds);
}

void TraceRise(int player, float y) {
    ComboTrace &trace = g_trace[player - 1];
    float       rise = y - trace.y0;

    trace.peak = std::max(trace.peak, rise);
    trace.air += rise > 0.5f ? 1 : 0;
}

std::string SoundList(const ComboTrace &trace) {
    std::string out;

    for (int i = 0; i < trace.sound_count; i++) {
        out += (i ? " " : "") + std::to_string(trace.sounds[i]);
    }

    return out;
}

// P2's against P1's: the three lines the rows read, and the first way they differ (nullptr: alike).
const char *CompareTraces(int member) {
    const ComboTrace &a = g_trace[0];
    const ComboTrace &b = g_trace[1];
    bool sounds = a.sound_count == b.sound_count && std::equal(a.sounds, a.sounds + a.sound_count, b.sounds);
    auto near = [](float x, float y) { return std::fabs(x - y) <= 1.5f; };
    bool gauge = near(a.gauge_combo, b.gauge_combo) && near(a.gauge_release, b.gauge_release) && near(a.gauge_end, b.gauge_end) && near(a.gauge_after, b.gauge_after);
    bool leap = std::fabs(a.peak - b.peak) <= 1.0f && std::abs(a.air - b.air) <= 2;

    std::printf("coop-test: combo vs P1 member %d: sounds %s, P1 [%s] P2 [%s]\n", member, sounds ? "alike" : "differ", SoundList(a).c_str(), SoundList(b).c_str());
    std::printf("coop-test: combo vs P1 member %d: gauge %s, P1 %.2f/%.2f/%.2f/%.2f P2 %.2f/%.2f/%.2f/%.2f (combo end/release/attack end/20 on)\n", member,
                gauge ? "alike" : "differs", a.gauge_combo, a.gauge_release, a.gauge_end, a.gauge_after, b.gauge_combo, b.gauge_release, b.gauge_end,
                b.gauge_after);
    std::printf("coop-test: combo vs P1 member %d: leap %s, P1 peak %.2f air %d P2 peak %.2f air %d\n", member, leap ? "alike" : "differs", a.peak, a.air, b.peak, b.air);
    return !sounds ? "her key's sounds are not P1's" : !gauge ? "her gauge is not P1's" : !leap ? "her leap does not rise as P1's" : nullptr;
}

// P1 at his member's charge level 1 (ToanKey_Play: charge_level; GoroKey_Play: 45 ticks into his pose 13; UngagaKey_Play keeps no
// level: his held pose 14, after 13, is the charge, charakey.cpp:844-849).
// (root1 step 5: a body's the same, its own BtActStatus: its key runs in its step)
bool ChargeLevel1(const dc::game::BT_ACT_STATUS &act, int member) {
    return member == CHARA_GORO     ? act.action_no == 13 && act.action_step >= 45
           : member == CHARA_UNGAGA ? act.action_no == 14
           : member == CHARA_RUBY   ? act.action_no == 14 && act.charge_time >= 60.0f // (root1 6c: retail's BattleActionPlay_Ruby, full)
                                    : act.charge_level >= 1;
}

bool P1ChargeLevel1(int member) {
    return ChargeLevel1(BtActStatus, member);
}

// Ticks a charge is held past its first level before the release: Ungaga's charged blow is UngagaKey_Play's main-effect shot, set off
// once its hold at action 14 has waited 30 ticks (root1 design E: the body's own effect and wait); the others' let go at once.
int ChargeHoldTicks(int member) {
    return member == CHARA_UNGAGA ? 31 : 5;
}

// --- combo (coop-swapcombo; DC_COOP_TEST_COMBO=<member>:<trade|pick>): player 2 becomes the member, by a trade as the
// last move (player 1 plays it first, then they trade: Jep's rc1 playtest) or by her own pick with player 1 on another;
// then, from a full gauge, taps of Cross every 10 ticks make one attack whose blows are the member's retail chain (Toan
// five, ToanKey_Play's 0x24 to 0x28; Ungaga three; Goro, Xiao, Ruby, Osmond one), and a held Cross charges to the first
// level (the gauge rising) and lets go into a charged blow of base x1.5 that lands in retail's release motion (Toan's
// strike 3 of his leap, Goro's smash 14; Ungaga's, a shot from his effect after a 30-tick hold, and a ranged member's shot in any).
void Combo() {
    static const int kChain[6] = {5, 1, 1, 1, 3, 1};
    static const int kReleaseMotion[6] = {3, -1, 14, -1, -1, -1}; // (Ungaga's charged blow is a shot: it lands where it flies, in any)
    static const int kStarter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                    ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};
    COOP_LOCAL_FN(test) static int  member = -1;
    COOP_LOCAL_FN(test) static bool trade = true;
    COOP_LOCAL_FN(test) static bool traded = false;
    int         chara = CurBody().loaded_chara;

    switch (g_bot.step) {
        case 0: {
            if (g_bot.t < 30 || !Idle()) {
                break;
            }

            const char *spec = TestEnvOr("DC_COOP_TEST_COMBO", "0:trade");

            member = std::clamp(std::atoi(spec), 0, 5);
            trade = std::strstr(spec, "pick") == nullptr;

            // Setup: every member joined with its starting weapon, as the party hook gives them (the solo fixture's party is two).
            if (UserStatus->party_size < 6) {
                UserStatus->party_size = 6;

                for (int i = 0; i < 6; i++) {
                    if (UserStatus->equipped_weapon_slot[i] < 0) {
                        ((CDngStatusData *) UserStatus)->GetItem(kStarter[i], 0);
                        UserStatus->equipped_weapon_slot[i] = 0;
                    }
                }
            }

            std::printf("coop-test: combo setup: member %d by %s; P1 member %d, P2 member %d\n", member, trade ? "trade" : "pick",
                        (int) UserStatus->cur_chara, chara);
            Next();
            break;
        }
        case 1: {
            // One move a time, each waited out in case 2.
            const int p1 = UserStatus->cur_chara;

            if (++g_bot.tries > 8) {
                Fail("setup: the members never came to the case's");
                return;
            }

            if (trade) {
                if (traded && chara == member) {
                    g_bot.step = 3;
                    g_bot.t = 0;
                    return;
                }

                // coop-comboaudio: a melee member's own combo and charge played by P1 first, by numbers (steps 20 to 25).
                if (p1 == member && (member == CHARA_TOAN || member == CHARA_GORO || member == CHARA_UNGAGA) && !g_trace[0].done) {
                    g_bot.step = 20;
                    g_bot.t = 0;
                    g_bot.tries--;
                    return;
                }

                if (p1 == member) {
                    traded = PromptTradeForTest();
                    std::printf("coop-test: combo trade: player 1 member %d gives it to player 2 (%s)\n", member, traded ? "traded" : "refused");
                } else if (chara == member) {
                    PromptTradeForTest();
                    std::printf("coop-test: combo first trade: player 1 takes member %d\n", member);
                } else {
                    PromptChangePlayer(member);
                    std::printf("coop-test: combo: player 1 becomes member %d\n", member);
                }
            } else {
                if (chara == member) {
                    g_bot.step = 3;
                    g_bot.t = 0;
                    return;
                }

                if (p1 == member) {
                    int other = 0;

                    while (other == member || other == chara) {
                        other++;
                    }

                    PromptChangePlayer(other);
                    std::printf("coop-test: combo: player 1 becomes member %d\n", other);
                } else {
                    FullMenuApplyPickForTest(2, member);
                    std::printf("coop-test: combo pick: player 2 picks member %d\n", member);
                }
            }

            Next();
            break;
        }
        case 2:
            if (g_bot.t >= 60 && Idle() && CurBody().visible) {
                g_bot.step = 1;
                g_bot.t = 0;
            } else if (g_bot.t > 900) {
                Fail("setup: the members' models never settled");
            }
            break;
        case 3:
            if (g_bot.t >= 30 && Idle() && PartnerGauge() == 100) {
                std::printf("coop-test: combo play: P1 member %d, P2 member %d (%s)\n", (int) UserStatus->cur_chara, chara,
                            trade ? "after a trade" : "her pick");

                if (chara != member) {
                    Fail("setup: player 2 is not the case's member");
                    return;
                }

                g_bot.count0 = CurCombat().blows;
                g_bot.seen = 0;
                KeySoundsClear(2); // coop-comboaudio
                g_trace[1] = ComboTrace{};
                Next();
            } else if (g_bot.t > 900) {
                Fail("setup: player 2's gauge never filled");
            }
            break;
        case 4: {
            if (CurBody().attacking) {
                g_bot.seen = 1;
            }

            bool over = g_bot.seen != 0 && !CurBody().attacking;

            g_bot.buttons = !over && g_bot.t % 10 < 4 ? kInputCross : 0;

            if (over) {
                int hits = CurCombat().blows - g_bot.count0;

                std::printf("coop-test: combo member %d: %d hits in one attack (expect %d)\n", chara, hits, kChain[chara]);

                if (hits != kChain[chara]) {
                    Fail("the combo's hit count is not the member's chain length");
                    return;
                }

                g_trace[1].gauge_combo = CurGauge(); // coop-comboaudio
                Next();
            } else if (g_bot.t > 900) {
                Fail("the combo never ended");
            }
            break;
        }
        case 5:
            if (g_bot.t >= 30 && Idle() && PartnerGauge() == 100) {
                g_bot.expect = (int) ((float) ExpectedAttack(chara) * 1.5f);
                g_bot.value0 = 0;
                g_bot.last = -1;
                Next();
            } else if (g_bot.t > 900) {
                Fail("setup: player 2's gauge never filled after the combo");
            }
            break;
        case 6: {
            g_bot.buttons = kInputCross;

            const bool key = RetailKey(chara); // (root1 step 5: its charge is its key's, in its own BtActStatus)
            const bool charging = key ? coop::ActorAct(CurSlot()).action_on == 1 : CurCombat().charging;
            const bool level1 = key ? ChargeLevel1(coop::ActorAct(CurSlot()), chara) : CurCombat().charging && CurCombat().charge_level >= 1;

            if (charging) {
                g_bot.value0 = std::max(g_bot.value0, PartnerGauge());
            }

            if (level1) {
                if (g_bot.last < 0) {
                    g_bot.last = g_bot.t;
                } else if (g_bot.t >= g_bot.last + ChargeHoldTicks(chara)) {
                    g_bot.buttons = 0;
                    g_bot.count0 = CurCombat().blows;
                    g_bot.blow_first = -1;
                    std::printf("coop-test: combo charge member %d: level %d, gauge %d\n", chara, key ? 1 : CurCombat().charge_level, g_bot.value0);
                    g_trace[1].gauge_release = CurGauge(); // coop-comboaudio
                    g_trace[1].y0 = CurBody().pos[1];
                    Next();
                }
            } else if (g_bot.t > 600) {
                Fail("the charge never reached level 1");
            }
            break;
        }
        case 7:
            TraceRise(2, CurBody().pos[1]); // coop-comboaudio

            // (root1 design E: the release's first blow is the charged one; Goro's wave after it, retail's 1.2x main effect (GoroKey_Play),
            // is a blow of its own now that his body steps its main effect)
            if (CurCombat().blows > g_bot.count0 && g_bot.blow_first < 0) {
                g_bot.blow_first = CurCombat().last_blow_damage;
            }
            if (CurCombat().blows > g_bot.count0 && !CurBody().attacking) {
                std::printf("coop-test: combo charged blow member %d: %d damage (expect %d), motion %d (expect %d); %d blows, the last %d\n", chara,
                            g_bot.blow_first, g_bot.expect, CurCombat().release_blow_motion, kReleaseMotion[chara], CurCombat().blows - g_bot.count0,
                            CurCombat().last_blow_damage);

                if (g_bot.blow_first != g_bot.expect) {
                    Fail("the charged blow is not base x1.5");
                    return;
                }

                if (kReleaseMotion[chara] >= 0 && CurCombat().release_blow_motion != kReleaseMotion[chara]) {
                    Fail("the charged blow is not in retail's release motion");
                    return;
                }

                if (!g_trace[0].done) {
                    Finish(true, "");
                    return;
                }

                g_trace[1].gauge_end = CurGauge(); // coop-comboaudio: on to P2's against P1's
                g_bot.tries = 0;
                Next();
            } else if (g_bot.t > 600) {
                Fail("no charged blow after the release");
            }
            break;
        case 8:
            // root1 design E: her sounds to 20 ticks after her key's action ends, as P1's (case 25): Ungaga's charged blow is a shot that
            // lands before her key ends, and her list stopped short of its last sound
            if (RetailKey(chara) && coop::ActorAct(CurSlot()).action_on != 0 && g_bot.tries++ < 600) {
                g_bot.t = 0;
                break;
            }
            if (g_bot.t >= 20) {
                g_trace[1].gauge_after = CurGauge();
                TraceSounds(2);

                const char *why = CompareTraces(chara);

                Finish(why == nullptr, why != nullptr ? why : "");
            }
            break;

        // coop-comboaudio: P1's own, with the member before he gives it to her (pad 1's presses from the bot: CombatTestP1Buttons).
        case 20:
            g_bot.p1_buttons = 0;

            if (g_bot.t >= 30 && BtActStatus.action_on == 0) {
                BtActStatus.action_gauge = 100.0f; // (the setup's: the row starts his attack full, as hers)
                KeySoundsClear(1);
                g_trace[0] = ComboTrace{};
                g_bot.seen = 0;
                g_bot.step = 21;
                g_bot.t = 0;
            } else if (g_bot.t > 900) {
                Fail("setup: player 1 never stood still");
            }
            break;
        case 21: {
            if (BtActStatus.action_on != 0) {
                g_bot.seen = 1;
            }

            bool over = g_bot.seen != 0 && BtActStatus.action_on == 0;

            g_bot.p1_buttons = !over && g_bot.t % 10 < 4 ? kInputCross : 0;

            if (over) {
                g_trace[0].gauge_combo = BtActStatus.action_gauge;
                std::printf("coop-test: combo P1 member %d: combo over, gauge %.2f\n", member, BtActStatus.action_gauge);
                g_bot.step = 22;
                g_bot.t = 0;
            } else if (g_bot.t > 900) {
                Fail("player 1's combo never ended");
            }
            break;
        }
        case 22:
            g_bot.p1_buttons = 0;

            if (g_bot.t >= 10 && BtActStatus.action_on == 0) {
                BtActStatus.action_gauge = 100.0f; // (the setup's, as her row waits hers full)
                g_bot.last = -1;
                g_bot.step = 23;
                g_bot.t = 0;
            }
            break;
        case 23:
            g_bot.p1_buttons = kInputCross;

            if (P1ChargeLevel1(member)) {
                if (g_bot.last < 0) {
                    g_bot.last = g_bot.t;
                } else if (g_bot.t >= g_bot.last + ChargeHoldTicks(member)) {
                    g_bot.p1_buttons = 0;
                    g_trace[0].gauge_release = BtActStatus.action_gauge;
                    g_trace[0].y0 = CharaMain.pos[1];
                    g_bot.step = 24;
                    g_bot.t = 0;
                }
            } else if (g_bot.t > 600) {
                Fail("player 1's charge never reached level 1");
            }
            break;
        case 24:
            g_bot.p1_buttons = 0;
            TraceRise(1, CharaMain.pos[1]);

            if (g_bot.t >= 2 && BtActStatus.action_on == 0) {
                g_trace[0].gauge_end = BtActStatus.action_gauge;
                g_bot.step = 25;
                g_bot.t = 0;
            } else if (g_bot.t > 600) {
                Fail("player 1's charged attack never ended");
            }
            break;
        case 25:
            if (g_bot.t >= 20) {
                g_trace[0].gauge_after = BtActStatus.action_gauge;
                TraceSounds(1);
                g_trace[0].done = true;
                std::printf("coop-test: combo P1 member %d: %d key sounds, gauge %.2f/%.2f/%.2f/%.2f, leap peak %.2f air %d\n", member,
                            g_trace[0].sound_count, g_trace[0].gauge_combo, g_trace[0].gauge_release, g_trace[0].gauge_end, g_trace[0].gauge_after,
                            g_trace[0].peak, g_trace[0].air);
                g_bot.step = 1; // on to the trade
                g_bot.t = 0;
            }
            break;
    }
}

// --- lock: Circle's tap locks a monster in range, a second tap moves to another when there is one,
// the partner faces the locked monster, and holding Circle lets go.
void Lock() {
    switch (g_bot.step) {
        case 0:
            g_bot.candidates = CountCandidates();

            // Waits for a monster in range, and up to 20 s more for a second, so "next" can be checked.
            if (g_bot.candidates >= 2 || (g_bot.candidates == 1 && g_bot.value0++ > 1200)) {
                std::printf("coop-test: %d monsters in lock range\n", g_bot.candidates);
                Next();
            } else if (g_bot.t > 6000) {
                Fail("no monster came into lock range");
            }
            break;
        case 1:
            TapAt(0, kInputCircle);

            if (g_bot.t == 14) {
                if (CurLock() < 0 || !Candidate(CurLock(), 1.0f)) {
                    Fail("Circle's tap did not lock a monster in range");
                    return;
                }

                g_bot.first = CurLock();
                std::printf("coop-test: locked monster %d\n", g_bot.first);
                Next();
            }
            break;
        case 2:
            TapAt(0, kInputCircle);

            if (g_bot.t == 14) {
                if (CurLock() < 0) {
                    Fail("the second tap dropped the lock");
                    return;
                }

                if (CountCandidates() >= 2 && CurLock() == g_bot.first) {
                    Fail("the second tap did not move the lock to another monster");
                    return;
                }

                std::printf("coop-test: second tap: monster %d (%s)\n", CurLock(),
                            CurLock() == g_bot.first ? "only one in range" : "moved on");
                Next();
            }
            break;
        case 3:
            if (g_bot.t == 40) {
                float position[4];

                if (CurLock() < 0) {
                    Fail("the lock was lost before the facing check");
                    return;
                }

                NowMonstorUnit->chara[CurLock()][0].GetPosition(position);

                float want = atan2f(position[0] - CurBody().pos[0], position[2] - CurBody().pos[2]);
                float error = std::fabs(Wrap(want - Yaw()));

                std::printf("coop-test: facing error %.2f rad\n", error);

                if (error > 0.35f) {
                    Fail("the partner does not face the locked monster");
                    return;
                }

                Next();
            }
            break;
        case 4:
            g_bot.buttons = g_bot.t < 40 ? kInputCircle : 0;

            if (g_bot.t == 46) {
                if (CurLock() >= 0) {
                    Fail("holding Circle did not let go of the lock");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// --- aim: under R2 the left stick turns and tilts the aim (the bot turns well away first, so the
// stick must do the work) and a shot fired along it strikes the monster.
void Aim() {
    float at[4];

    if (g_bot.step >= 1 && (g_bot.target < 0 || NowMonstorUnit->monster[g_bot.target].hp <= 0 ||
                            NowMonstorUnit->monster[g_bot.target].state != 2)) {
        Fail("the target monster went away");
        return;
    }

    if (g_bot.target >= 0) {
        NowMonstorUnit->chara[g_bot.target][0].GetPosition(at);
        at[1] += 8.0f;
    }

    float dx = g_bot.target >= 0 ? at[0] - CurBody().pos[0] : 0.0f;
    float dz = g_bot.target >= 0 ? at[2] - CurBody().pos[2] : 0.0f;
    float want_yaw = atan2f(dx, dz);
    float want_pitch = g_bot.target >= 0 ? atan2f(at[1] - (CurBody().pos[1] + 10.0f), sqrtf(dx * dx + dz * dz)) : 0.0f;

    switch (g_bot.step) {
        case 0: {
            // Close enough that the trees between are unlikely; the awake monster walks up to the pair.
            float best = 80.0f;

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

            if (g_bot.target >= 0 && Idle()) {
                std::printf("coop-test: aiming at monster %d, %.0f away\n", g_bot.target, best);
                Next();
            } else if (g_bot.t > 6000) {
                Fail("no awake monster came within 80");
            }
            break;
        }
        case 1:
            g_bot.buttons = kInputR2;

            if (g_bot.t == 3) {
                g_bot.yaw0 = CurCombat().aim_yaw;
            }

            // Turns well away from the monster first.
            if (g_bot.t > 3 && g_bot.t < 40 && std::fabs(Wrap(want_yaw - CurCombat().aim_yaw)) < 0.8f) {
                g_bot.steer = true;
                g_bot.lx = 255;
                g_bot.ly = kInputAxisCentre;
            } else if (g_bot.t >= 40) {
                Next();
                g_bot.buttons = kInputR2;
            }
            break;
        case 2: {
            float yaw_error = Wrap(want_yaw - CurCombat().aim_yaw);
            float pitch_error = want_pitch - CurCombat().aim_pitch;

            g_bot.buttons = kInputR2;
            g_bot.steer = true;
            g_bot.swing = std::max(g_bot.swing, std::fabs(Wrap(CurCombat().aim_yaw - g_bot.yaw0)));
            g_bot.lx = std::fabs(yaw_error) <= 0.05f ? kInputAxisCentre : yaw_error > 0.0f ? 255 : 0;
            g_bot.ly = std::fabs(pitch_error) <= 0.03f ? kInputAxisCentre : pitch_error > 0.0f ? 0 : 255;

            if (std::fabs(yaw_error) <= 0.05f && std::fabs(pitch_error) <= 0.03f && g_bot.t > 5) {
                g_bot.count0 = CurCombat().shots_hit;
                Next();
                g_bot.buttons = kInputR2;
            } else if (g_bot.t > 600) {
                Fail("the aim never came round to the monster");
            }
            break;
        }
        case 3:
            g_bot.buttons = g_bot.t < 4 ? (kInputR2 | kInputCross) : kInputR2;

            if (CurCombat().shots_hit > g_bot.count0) {
                std::printf("coop-test: aimed shot hit after the aim turned %.2f rad\n", g_bot.swing);

                if (g_bot.swing < 0.3f) {
                    Fail("the aim hit without the stick turning it");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 120) {
                if (++g_bot.tries >= 6) {
                    Fail("six aimed shots and none hit the monster");
                    return;
                }

                g_bot.step = 2;
                g_bot.t = 0;
            }
            break;
    }
}

// --- item: Right picks bread from the pack and Square heals the partner by its volume, one fewer
// in the pack; then a bomb is thrown, lands and leaves the pack.
void Item() {
    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                if (ItemCount(ITEM_BREAD) <= 0 || ItemCount(ITEM_BOMB) <= 0) {
                    Fail("setup: the pack holds no bread or no bomb (--give 148,159)");
                    return;
                }

                // Setup: the partner hurt, so bread has something to heal.
                SetLife(std::max(1, MaxLife() - 30));
                Next();
            }
            break;
        case 1:
        case 4: {
            int want = g_bot.step == 1 ? ITEM_BREAD : ITEM_BOMB;

            if (CurCombat().item == want && (g_bot.buttons & kInputRight) == 0) {
                g_bot.value0 = Life();
                g_bot.count0 = ItemCount(want);
                g_bot.tries = CurCombat().throws_landed;
                Next();
            } else {
                TapAt((g_bot.t / 14) * 14, kInputRight);

                if (g_bot.t > 14 * 10) {
                    Fail("Right never picked the item");
                }
            }
            break;
        }
        case 2:
            TapAt(0, kInputSquare);

            // coop-actorswap: retail's use moves the life gauge over its steps (usedActiveItem): read it once settled.
            if (g_bot.t == (ActorPorted("items") ? 120 : 20)) {
                int heal = ITEM_LIST[ITEM_BREAD - ITEM_ATTACH_START].vol;
                int expect = std::min(MaxLife(), g_bot.value0 + heal);

                std::printf("coop-test: bread life %d -> %d (expect %d), %d -> %d in the pack\n", g_bot.value0, Life(), expect,
                            g_bot.count0, ItemCount(ITEM_BREAD));

                if (Life() != expect || ItemCount(ITEM_BREAD) != g_bot.count0 - 1) {
                    Fail("bread did not heal the partner by its volume and leave the pack");
                    return;
                }

                Next();
            }
            break;
        case 3:
            if (g_bot.t >= 40) {
                Next();
            }
            break;
        case 5:
            TapAt(0, kInputSquare);

            // coop-actorswap: retail's thrown item (ActorThrowItem) lands in retail's item pool, 45 ticks on: the bomb left the pack.
            if (ActorPorted("throw") ? g_bot.t > 60 : CurCombat().throws_landed > g_bot.tries && g_bot.t > 6) {
                std::printf("coop-test: bomb landed, %d -> %d in the pack\n", g_bot.count0, ItemCount(ITEM_BOMB));

                if (ItemCount(ITEM_BOMB) != g_bot.count0 - 1) {
                    Fail("the thrown bomb did not leave the pack");
                    return;
                }

                Finish(true, "");
            } else if (g_bot.t > 150) {
                Fail("the bomb was not thrown or never landed");
            }
            break;
    }
}

// --- weapon: Down equips the next weapon (the slot, its damage and the hand model all follow), Up
// the one before.
void Weapon() {
    int chara = CurBody().loaded_chara;
    int slots[11];
    int count = WeaponSlots(slots, 11);

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                if (count < 2) {
                    Fail("setup: the partner has fewer than two weapons (--give 300,301)");
                    return;
                }

                Next();
            }
            break;
        case 1:
        case 2: {
            if (g_bot.t == 1) {
                g_bot.value0 = UserStatus->equipped_weapon_slot[chara];
                g_bot.count0 = CurCombat().reloads;
            }

            std::uint16_t button = g_bot.step == 1 ? kInputDown : kInputUp;

            TapAt(2, button);

            if (g_bot.t == 24) {
                // From no weapon (a stand-in's slot -1) Down takes the first and Up the last.
                int at = g_bot.step == 1 ? count - 1 : 0;

                for (int i = 0; i < count; i++) {
                    if (slots[i] == g_bot.value0) {
                        at = i;
                    }
                }

                int want = slots[(at + (g_bot.step == 1 ? 1 : count - 1)) % count];
                int slot = UserStatus->equipped_weapon_slot[chara];

                std::printf("coop-test: %s: slot %d -> %d (expect %d), damage %d (expect %d), hand reloads %d -> %d, model %d\n",
                            g_bot.step == 1 ? "Down" : "Up", g_bot.value0, slot, want, Damage(), ExpectedAttack(chara), g_bot.count0,
                            CurCombat().reloads, (int) CurBody().weapon_loaded);

                if (slot != want) {
                    Fail("the D-pad did not equip the next weapon");
                    return;
                }

                if (Damage() != ExpectedAttack(chara)) {
                    Fail("the damage does not follow the new weapon");
                    return;
                }

                if (CurCombat().reloads != g_bot.count0 + 1 || !CurBody().weapon_loaded) {
                    Fail("the hand model was not reloaded");
                    return;
                }

                if (g_bot.step == 2) {
                    Finish(true, "");
                } else {
                    Next();
                }
            }
            break;
        }
    }
}

// coop: gaps2
// --- weaponzone: in a floor's no-weapon-change zone (res_limit_zone_current 10, set here as a zone
// script sets it) pad 2's D-pad does not change the partner's weapon, as the player's weapon menu
// refuses; once the zone is gone it does.
void WeaponZone() {
    int chara = CurBody().loaded_chara;
    int slots[11];
    int count = WeaponSlots(slots, 11);

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                if (count < 2) {
                    Fail("setup: the partner has fewer than two weapons (--give 300,301)");
                    return;
                }

                UserStatus->res_limit_zone_current = RES_LIMIT_ZONE_NO_WEAPON_CHANGE;
                std::printf("coop-test: weaponzone: in the no-weapon-change zone, slot %d\n", UserStatus->equipped_weapon_slot[chara]);
                Next();
            }
            break;
        case 1:
        case 2:
            if (g_bot.t == 1) {
                g_bot.value0 = UserStatus->equipped_weapon_slot[chara];
            }

            TapAt(2, kInputDown);

            if (g_bot.t == 24) {
                int slot = UserStatus->equipped_weapon_slot[chara];

                std::printf("coop-test: weaponzone: %s: slot %d -> %d\n", g_bot.step == 1 ? "in the zone" : "out of it", g_bot.value0, slot);

                if (g_bot.step == 1 && slot != g_bot.value0) {
                    Fail("the weapon changed in the no-weapon-change zone");
                    return;
                }

                if (g_bot.step == 2 && slot == g_bot.value0) {
                    Fail("the weapon did not change once the zone was gone");
                    return;
                }

                if (g_bot.step == 1) {
                    UserStatus->res_limit_zone_current = RES_LIMIT_ZONE_NONE;
                    Next();
                } else {
                    Finish(true, "");
                }
            }
            break;
    }
}

// coop: gaps2
// --- fightzone: on a floor only one member may fight (res_limit_zone_current 0 to 5; set here to the
// player's member, as a zone script sets it), pad 2's Cross does not swing; once the zone is gone it does.
void FightZone() {
    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                UserStatus->res_limit_zone_current = UserStatus->cur_chara;
                std::printf("coop-test: fightzone: only member %d may fight; P2 is %d, swings %d\n", (int) UserStatus->cur_chara,
                            CurBody().loaded_chara, CurBody().swings);
                Next();
            }
            break;
        case 1:
        case 2:
            if (g_bot.t == 1) {
                g_bot.count0 = CurBody().swings;
            }

            TapAt(2, kInputCross);

            if (g_bot.t == 60) {
                std::printf("coop-test: fightzone: %s: swings %d -> %d\n", g_bot.step == 1 ? "in the zone" : "out of it", g_bot.count0,
                            CurBody().swings);

                if (g_bot.step == 1 && CurBody().swings != g_bot.count0) {
                    Fail("P2 swung on a floor only another member may fight");
                    return;
                }

                if (g_bot.step == 2 && CurBody().swings == g_bot.count0) {
                    Fail("P2 did not swing once the zone was gone");
                    return;
                }

                if (g_bot.step == 1) {
                    UserStatus->res_limit_zone_current = RES_LIMIT_ZONE_NONE;
                    Next();
                } else {
                    Finish(true, "");
                }
            }
            break;
    }
}

// --- panel: Triangle opens the partner's panel; while it is open the game keeps going (the scripted
// player walks on, the task stays play) and the partner stands; its pages turn; Triangle closes it.
void Panel() {
    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle() && g_bot.moving >= 10) {
                Next();
            } else if (g_bot.t > 4000) {
                Fail("setup: the scripted player never walked");
            }
            break;
        case 1:
            TapAt(0, kInputTriangle);

            if (g_bot.t == 8) {
                if (!CurCombat().panel) {
                    Fail("Triangle did not open the panel");
                    return;
                }

                sceVu0CopyVector(g_bot.p1, CharaFrame->position);
                sceVu0CopyVector(g_bot.p2, CurBody().pos);
                Next();
            }
            break;
        case 2:
            TapAt(20, kInputRight);
            TapAt(60, kInputDown);
            TapAt(80, kInputLeft);

            if (g_bot.t == 35 && CurCombat().page != 1) {
                Fail("Right did not turn the panel's page");
                return;
            }

            if (g_bot.t == 120) {
                float p1_moved = DistVector(g_bot.p1, CharaFrame->position);
                float p2_moved = DistVector(g_bot.p2, CurBody().pos);

                std::printf("coop-test: panel open 120 ticks: P1 moved %.1f, P2 moved %.1f, task %d, page %d\n", p1_moved, p2_moved,
                            (int) gameTask, CurCombat().page);

                if (!CoopPlainPlay() || p1_moved < 8.0f) {
                    Fail("the game did not keep going while the panel was open");
                    return;
                }

                if (p2_moved > 2.0f) {
                    Fail("the partner moved while its panel was open");
                    return;
                }

                Next();
            }
            break;
        case 3:
            TapAt(0, kInputTriangle);

            if (g_bot.t == 8) {
                if (CurCombat().panel) {
                    Fail("Triangle did not close the panel");
                    return;
                }

                Finish(true, "");
            }
            break;
    }
}

// --- wheel: the scripted R3 does not open the wheel mid-charge; opened mid-aim it drops the aim, the
// partner stands and neither blows nor shots go off while it is open (the bot keeps pressing Cross),
// and the Cross held when the scripted Circle closes it does not fire. The script presses R3 at frames
// 1000 and 1400 and Circle at 1600 (wheel.txt); the bot follows them by what the game shows.
void Wheel() {
    bool r3 = (g_bot.live & kInputR3) != 0 && (g_bot.live_was & kInputR3) == 0;

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 30 && Idle()) {
                Next();
            }
            break;
        case 1:
            // Charges, through the script's first R3.
            g_bot.buttons = kInputCross;

            if (CurCombat().charging && WheelOpen()) {
                g_bot.opened_charging = true;
            }

            if (r3) {
                if (!CurCombat().charging) {
                    Fail("setup: the bot was not charging at the first R3");
                    return;
                }

                g_bot.value0 = 1;
            }

            if (g_bot.value0 != 0 && ++g_bot.count0 > 30) {
                if (g_bot.opened_charging || WheelOpen()) {
                    Fail("the wheel opened mid-charge");
                    return;
                }

                std::printf("coop-test: R3 mid-charge left the wheel shut\n");
                Next();
            } else if (g_bot.t > 1500) {
                Fail("the script's first R3 never came");
            }
            break;
        case 2:
            if (g_bot.t >= 20 && Idle()) {
                Next();
            } else if (g_bot.t > 400) {
                Fail("the charged release never ended");
            }
            break;
        case 3:
            // Aims, turning slowly, until the script's second R3 opens the wheel.
            g_bot.buttons = kInputR2;
            g_bot.steer = true;
            g_bot.lx = 200;
            g_bot.ly = kInputAxisCentre;

            if (WheelOpen()) {
                g_bot.count0 = CurCombat().blows;
                g_bot.value0 = CurCombat().shots_hit;
                g_bot.tries = 0;
                sceVu0CopyVector(g_bot.p2, CurBody().pos);
                Next();
            } else if (g_bot.t > 1500) {
                Fail("the script's second R3 never opened the wheel");
            }
            break;
        case 4:
            // The wheel is open: the bot holds R2 and presses Cross over and over, then holds Cross down
            // through the close (as a Cross that picks a member would be).
            g_bot.buttons = g_bot.t >= 20 || (g_bot.t / 6) % 2 == 0 ? (kInputR2 | kInputCross) : kInputR2;

            if (WheelOpen()) {
                if (CurCombat().aiming || CurCombat().charging || CurBody().attacking) {
                    Fail("the open wheel left the aim, a charge or a swing going");
                    return;
                }

                if (CurCombat().blows != g_bot.count0) {
                    Fail("a blow or shot went off while the wheel was open");
                    return;
                }

                g_bot.tries++;
            } else {
                // Closed by the script's Circle; Cross is held through it.
                g_bot.buttons = kInputCross;
                std::printf("coop-test: wheel open %d ticks, P2 moved %.1f\n", g_bot.tries, DistVector(g_bot.p2, CurBody().pos));

                if (g_bot.tries < 30 || DistVector(g_bot.p2, CurBody().pos) > 2.0f) {
                    Fail("the wheel was open too briefly, or the partner moved while it was open");
                    return;
                }

                Next();
                g_bot.buttons = kInputCross;
            }

            if (g_bot.t > 1200) {
                Fail("the script's Circle never closed the wheel");
            }
            break;
        case 5:
            g_bot.buttons = kInputCross;

            if (CurBody().attacking || CurCombat().blows != g_bot.count0) {
                Fail("the Cross held through the wheel fired when it closed");
                return;
            }

            if (g_bot.t >= 60) {
                Finish(true, "");
            }
            break;
    }
}

// --- reset: mid-fight, with a charge under way and every other piece of combat state dirtied (the
// rest written directly), CombatResetForSession leaves it all as a fresh boot has it, and P2 fights on.
void Reset() {
    char why[160];

    switch (g_bot.step) {
        case 0:
            if (g_bot.t >= 60 && Idle()) {
                Next();
            }
            break;
        case 1:
            g_bot.buttons = kInputCross;

            if (CurCombat().charging) {
                // Setup: everything else dirty, as a long fight would leave it.
                CurLockSet(0);
                CurCombat().circle_spent = true;
                CurCombat().aiming = true;
                CurCombat().aim_yaw = 1.0f;
                CurCombat().aim_pitch = 0.2f;
                CurCombat().item = ITEM_BREAD;
                CurCombat().item_wait = 9;
                CurCombat().panel = true;
                CurCombat().page = 1;
                CurCombat().row = 2;
                CurCombat().shot_scale[0] = 1.5f;
                CurCombat().throws[0].life = 3;
                CurCombat().wheel = true;
                CurCombat().blows = CurCombat().blows + 1;
                CurCombat().reloads = 4;

                if (CombatIsFresh(why, sizeof why)) {
                    Fail("setup: the state did not get dirty");
                    return;
                }

                CombatResetForSession();

                if (!CombatIsFresh(why, sizeof why)) {
                    std::printf("coop-test: after the reset: %s\n", why);
                    Fail("the reset left state a fresh boot does not have");
                    return;
                }

                std::printf("coop-test: reset mid-charge left combat as a fresh boot has it\n");
                Next();
            } else if (g_bot.t > 400) {
                Fail("setup: the charge never started");
            }
            break;
        case 2:
            if (g_bot.t >= 30 && Idle()) {
                g_bot.count0 = CurCombat().blows;
                Next();
            } else if (g_bot.t > 600) {
                Fail("the partner never came back to rest after the reset");
            }
            break;
        case 3:
            TapAt(0, kInputCross);

            if (CurCombat().blows > g_bot.count0) {
                Finish(true, "");
            } else if (g_bot.t > 240) {
                Fail("the partner could not swing after the reset");
            }
            break;
    }
}

#include "coop/coop_combat_test_weapons.ipp" // (lock, aim, weapons, rings and the HUD)
#include "coop/coop_combat_test_body.ipp" // (wear, ailments, traps and falls)
}

} // namespace coop
