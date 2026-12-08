#include "coop/coop_deathmenu.hpp" // coop-downrevive: DeathMenuStandInFor
#include "coop/coop_zonechara.hpp" // coop-pt1111k
#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_present.hpp" // v03pt-effects: the swap sparkle's sound, its player's
#include "coop/coop_audio.hpp" // coop-menuse
#include "coop/coop_perf.hpp"
#include "coop/coop_player.hpp" // R3 S11: ResidentHintTick
#include "coop/netplay.hpp"
#include "coop/coop_combat.hpp" // coop: p2weapon (StarterWeapon, EquippedWeapon)
#include "coop/coop_camera.hpp" // coop-joinvisuals: PlayerDrawnPlace
#include "coop/coop_worlds.hpp" // coop-joinvisuals: CoopWorldsEntryStandIn
#include "coop/coop_members.hpp" // (DC_COOP_TEST_DRAWN_MEMBERS: GamePlayer)
#include "coop/coop_faces.hpp"  // coop-faces

#include <SDL3/SDL.h>
#include <libvu0.h>


#include <algorithm>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <new>
#include <system_error>

#include "btactstatus.hpp"
#include "text/caption_text.hpp"
#include "rect.hpp"
#include "shot_freefuncs.hpp"
#include "snd.hpp"
#include "btitem.hpp"
#include "btmisc.hpp"
#include "camerafollow.hpp"
#include "character.hpp"
#include "cloth.hpp" // coop-entrance9: the stand-in's cloth
#include "clothread.hpp"
#include "collision.hpp"
#include "collisiondata.hpp"
#include "common.h" // coop-hudicon: GS_Y_OFFSET
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "dngstatusdata.hpp"
#include "platform/files.hpp"
#include "platform/config.hpp" // coop-debugunlock: game.debug_mode
#include "savedata.hpp"
#include "dranmapfield.hpp"
#include "dun/gameloop.hpp"
#include "dngmessageman.hpp"
#include "dungeoneventdata.hpp"
#include "dungeoneventman.hpp"
#include "dungeonmap.hpp"
#include "sysmes.hpp"
#include "frame.hpp"
#include "frameattr.hpp"
#include "gamepad.hpp"
#include "gameutil.hpp"
#include "hitvalue.hpp"
#include "itemdata.hpp"
#include "menu_draw.hpp"
#include "menu_inventory.hpp" // WepDataListToHaveCopy (the stand-in wipe test hook)
#include "mglib.hpp"
#include "monstorunit.hpp"
#include "input/mouse_collision.hpp"
#include "shot_utils.hpp"
#include "platform/config.hpp"
#include "platform/input.hpp"
#include "main.hpp" // coop-keydoor: GAME_MODE_DUNGEON
#include "texture.hpp"
#include "render/texture_registry.hpp" // coop-keydoor: PortMoveKeys (the HUD sheet after a join)
#include "textureanime.hpp"
#include "userstatus.hpp"

#include "coop/coop_core.hpp"
#include "coop/coop_camtest.hpp"
#include "coop/coop_party.hpp"
#include "coop/coop_actor.hpp" // coop-pt1109b: ActorLocalIndex
#include "coop/coop_inventory.hpp" // coop-revive (the test hook's powders)
#include "coop/coop_prompt.hpp"    // coop-revive
#include "coop/coop_interact.hpp"  // coop-openercam: DrawPartnerPresentation
#include "coop/coop_town.hpp"     // towncrash: TownModelArenaTaken
#include "coop/coop_wheel.hpp"     // coop-p2controls: CoopWheelBank
#include "coop/coop_state.hpp"
#include "coop/coop_pause.hpp" // coop-pausedraw: PauseStepBodyModel

namespace dc::game {
int keyCtrl(float x, float y, MOTION_INFO *motion);
extern const std::array<const char *, 6> charaNameTbl; // btitem.cpp: each member's .chr pack

extern CFrameVu1 *CharaFrame;
extern int        statusAlarmRate;
extern s32        gameTask;
extern s32        iventMarker;
extern s32        mode; // coop-keydoor: the HUD sheet after a join, dungeons only
} // namespace dc::game

void PortWeaponFxSlotSet(int slot); // coop-kocatchup (coop_combat_damage.cpp)
int  PortWeaponFxSlot();

namespace coop {

bool BlockEmpty() {
    for (const CTexture &texture : TexManager.textures) {
        if (texture.block == PartnerTextureBlock()) {
            return false;
        }
    }

    return true;
}

// Whether pad 2 may take chara: it has joined (in a party of one, any member stands in, as a fresh
// save plays together), the player is not playing it, and it is not lying down (no life left in the
// party status, or a down count still running from when it was left).
// A party of one lends pad 2 Xiao (or Toan) as a stand-in, never a later member: Goro and the others
// wait for the story (Jep, 2026-10-25: no Goro stand-in, and no mallet in the starting inventory).
// DC_COOP_MUTATE=standin_any: any member, as before.
bool Pickable(int chara) {
    bool joined = MemberAvailable(UserStatus, chara) || (UserStatus->party_size <= 1 && (chara <= CHARA_XIAO || Mutated("standin_any")));

    return chara >= 0 && chara < 6 && joined && chara != UserStatus->cur_chara && !(OwnLife(chara) && UserStatus->hp[chara] <= 0) &&
           CurBody().down_left[chara] == 0;
}

// The partner: the member pad 2 picked (StepSwap), else Xiao when she has joined and is not in
// control, else the next member who has joined. When the player takes pad 2's member, pad 2 moves
// on to the next one it may take, and keeps it. A downed partner stays where it lies until it gets
// up. A party of one still gets Xiao (or Toan, when Xiao is in control), so that a fresh save can be
// played together. Reads only party status and choice, so linked copies pick alike.
// Test hooks, once: DC_COOP_PARTY=N makes the first N members joined (a --jump save has Toan
// alone), DC_COOP_PARTNER=n has pad 2 start as member n.
// coop-chestsync (train 49, q-chest-face-xiao): they ran at the first pick, which a catch-up host (alone on its floor
// until player 2 comes) reaches only at the join, inside the lockstep: on the host alone, whose env has them (status,
// save and choice parted at tick 1980). Now at the floor's start, before the host's checkpoint and recording, so its
// state set carries them; a joiner taking that state spends them unapplied. (Its twin party_hook_late retired with
// q-chest-face-xiao~partyhook, coop-fx51b 2026-11-05: the ordering exists only with a test-hook party.)
// coop-gaprejoin (Jep 12-01; test_gapscene's drop and rejoin mid-jump, OUT OF SYNC at 120 on main 3 runs in 5): the party test hooks'
// progress is the game's: whether they were taken (hooked: applied, or passed over by a copy taking the host's game), the member
// DC_COOP_TEST_P1_CHARA has still to load (due, -1 none) and the calm ticks counted towards it. Each copy kept its own, so a copy that
// came in by a catch-up's state set had them unhooked: its first partner pick (PickPartner) applied them inside the lockstep on that copy
// alone, and 60 calm ticks on its game player changed (gameTask CHARA_CHANGED a tick) where the host's did not; on the host's Cross's
// tick (3 runs in 5) his gap's script started there and not on the joiner. Now a catch-up's state set carries the host's (an extra, not
// summed), so a joiner does what the host still has to do, on the same tick (a host that has not taken them yet takes them with it, as
// test_pairstep's row does); a test's state file keeps this copy's own (its env's hooks apply after the load, as before).
// DC_COOP_MUTATE=party_hooks_after_join (twin): a joiner keeps its own, as before.
struct PartyHooks {
    bool hooked = false;
    int  due = -1;
    int  calm = 0;
};
PartyHooks g_party_hooks;
COOP_CARRIED(g_party_hooks, "party hooks", "the party test hooks' progress (taken, the member due, its calm count): a catch-up joiner takes the host's");
PartyHooks g_party_hooks_own; // (this copy's across a state file's apply)
COOP_LOCAL(g_party_hooks_own, "this copy's party test hooks' progress, kept across a test's state file apply");

unsigned char *PartyHooksBytes(std::size_t *size) {
    *size = sizeof g_party_hooks;
    return reinterpret_cast<unsigned char *>(&g_party_hooks);
}

void PartyHooksKeep(bool before, bool state_file) {
    if (!state_file && !Mutated("party_hooks_after_join")) {
        return; // (a catch-up's set: the host's progress, this copy's own goes)
    }
    if (before) {
        g_party_hooks_own = g_party_hooks;
    } else {
        g_party_hooks = g_party_hooks_own;
    }
}

void PartyTestHooks(bool apply) {
    bool &hooked = g_party_hooks.hooked;

    if (!hooked) {
        hooked = true;

        if (!apply) {
            if (TestEnv("DC_COOP_PARTY") != nullptr || TestEnv("DC_COOP_PARTNER") != nullptr || TestEnv("DC_COOP_TEST_P1_LIFE") != nullptr ||
                TestEnv("DC_COOP_TEST_WEAPONFX_SLOT") != nullptr) {
                std::printf("coop: party test hooks not applied: this copy takes the host's game\n");
            }
            return;
        }

        if (const char *party = TestEnv("DC_COOP_PARTY")) {
            static const int starter[6] = {ITEM_WEAPON_DAGGER,        ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                           ITEM_WEAPON_GOLD_RING,     ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};

            UserStatus->party_size = (s8) std::clamp(std::atoi(party), 1, 6);

            // Each member joined this way gets its starting weapon, as joining the party gives it, so
            // the player's own swap onto it finds one equipped.
            for (int i = 1; i < UserStatus->party_size; i++) {
                if (UserStatus->equipped_weapon_slot[i] < 0) {
                    ((CDngStatusData *) UserStatus)->GetItem(starter[i], 0);
                    UserStatus->equipped_weapon_slot[i] = 0;
                }
            }
        }

        if (const char *chosen = TestEnv("DC_COOP_PARTNER")) {
            SetPick(TestJoinerPlayer() - 1, std::clamp(std::atoi(chosen), 0, 5), MemberWhy::kTest); // (coop-seatswap: the joiner's, at its seat)
        }
        // coop-entrance2: DC_COOP_TEST_P1_CHARA=n: player 1 plays member n (a party member: DC_COOP_PARTY), for the entrance rows
        // with another lead than Toan (each character's own delay and spot: Xiao leading, Toan beside her).
        // (taken inside the floor's opening, a jump start's first partner tick: his member now, its model once the opening is over: a
        // model reloaded under the running script broke the Temple's and the cave's walk-ins)
        if (const char *p1 = TestEnv("DC_COOP_TEST_P1_CHARA")) {
            g_party_hooks.due = std::clamp(std::atoi(p1), 0, CoopPartyOpen(UserStatus) - 1); // (coop-debugunlock: a loan too)
            // coop-toanpick (the #308 sweep: P1_CHARA=1 with player 2 Toan on dun1-f1 crashed both copies at the load): the game's player
            // was made the member at once, under the body the floor loaded (retail's Toan): the floor's opening then loaded the member's
            // own stairs motion (Wise Owl Forest, dun/d02/stair_mos/c04d02s) into Toan's frames, and its vertex keys found none (a null
            // visual read in MotionProc). No real start does that: the lobby's pick (CoopPartyLobbyPicks) and a trade are his member
            // record alone, retail's Toan plays the opening (stood in for by the member, coop-notoan) and his member comes back, model
            // and all, at the floor's first tick of play (MemberRestoreTick). The hook now starts him so. DC_COOP_MUTATE=p1chara_early
            // (twin): the member made the game's player at once, as before.
            if (Mutated("p1chara_early")) {
                UserStatus->cur_chara = (s8) g_party_hooks.due;
            }
            // coop-statefix: his member with it, as the lobby's pick seeds it (CoopPartyLobbyPicks): the jump seeded the save's
            // Toan, and her bump off this member then found Toan held and was refused (dun0-f1-xiao came out Toan and Xiao).
            MemberSeed(g_party_hooks.due);
        }

        // DC_COOP_TEST_P1_LIFE=N: the player's member starts with N life of N (coop-chestsync: a catch-up host waiting
        // alone on B1 through a slow join is not knocked out first, in a row that tests something else). In the save,
        // before the checkpoint, so the joiner takes it with the host's state.
        if (const char *life = TestEnv("DC_COOP_TEST_P1_LIFE")) {
            const int chara = UserStatus->cur_chara;
            const s16 n = (s16) std::clamp(std::atoi(life), 1, 9999);

            UserStatus->max_hp[chara] = n;
            UserStatus->hp[chara] = n;
            UserStatus->next_hp[chara] = n;
        }
        // DC_COOP_TEST_WEAPONFX_SLOT=n (coop-kocatchup): the slot the next elemental hit lights (CWeaponElFx) starts at n, as
        // a host that fought alone up to a catch-up join leaves it; at the floor's start, so the joiner takes it with his state.
        if (const char *slot = TestEnv("DC_COOP_TEST_WEAPONFX_SLOT")) {
            PortWeaponFxSlotSet(std::atoi(slot));
            std::fprintf(stderr, "coop: party test hooks: weapon element slot %d\n", PortWeaponFxSlot());
        }
        std::printf("coop: party test hooks applied: party %d, choice %d, player life %d/%d\n", (int) UserStatus->party_size, g_own[coop::BesidePlayer().slot()].choice,
                    (int) UserStatus->hp[UserStatus->cur_chara], (int) UserStatus->max_hp[UserStatus->cur_chara]);
    }
}

// coop-onepath S2: the party test hooks once a floor tick, at the first body's pick (they ran in the pair partner's alone; with every body
// picking, a count per pick would run as fast as the bodies are many).
static long long g_party_hooks_tick = -1;
COOP_LOCAL(g_party_hooks_tick, "a call's: the link tick the party test hooks last ran");

static void PartyHooksTick() {
    if (g_party_hooks_tick == (long long) NetplayLinkTick() && NetplayLinkTick() != 0) {
        return;
    }
    g_party_hooks_tick = (long long) NetplayLinkTick();
    PartyTestHooks(true);
    // (a second after the opening's end: at its very end the cave's last camera pan still ran, and the swap there left its view black)
    // cand1112d (x-fixture-fidelity-globals: the loader's calm unlike the maker's after the dun1-f1 load): counted only while the
    // hook's member is still due, so it is 0 on every copy otherwise and a load leaves nothing of a copy's own count behind.
    int &calm = g_party_hooks.calm; // (coop-gaprejoin: carried with the hooks' progress)

    calm = g_party_hooks.due >= 0 && BtEventMode == 0 ? calm + 1 : 0;
    if (g_party_hooks.due >= 0 && UserStatus->cur_chara == g_party_hooks.due && !Mutated("p1chara_early")) {
        g_party_hooks.due = -1; // (coop-toanpick: the floor's restore made him his member, model and all)
        calm = 0;
    }
    if (g_party_hooks.due >= 0 && calm > 60) {
        PromptChangePlayer(g_party_hooks.due); // (the test hook's member, as the party menu's change: model and all)
        g_party_hooks.due = -1;
    }
}

int PickPartner() {
    PartyHooksTick();
    const coop::PlayerNum body = coop::BodyPlayerNo(); // (coop-onepath S2: the body in scope's own player, any joiner)
    const int             index = body.slot();         // (its members' index, 0-based)

    // coop-p12sweep: a player who plays a Toan story scene as the game's player (CoopWorldsStoryTaker) has the old game's player's member in
    // its body for it (StoryTakeToan's swap), not its own (the swap's Toan is the globals'): its own pick would load its own member again,
    // two Toans. (coop-onepath S2: every joiner's; it was the seats' alone, SeatMember.)
    if (const int taker = CoopWorldsStoryTaker(); body.joiner() && coop::PlayerFromWire(taker) == body && SeatMember(taker) >= 0) {
        return SeatMember(taker);
    }

    // coop-pt1111k: its own pick (its ring, menu, L3) is taken here, on every copy on one tick: on a character-limited floor one
    // that would leave its member unplayed is refused on its screen and it keeps its member (ZonePickLegal; Jep 11-11).
    if (CurBody().loaded_chara >= 0 && CurOwn().choice >= 0 && CurOwn().choice != CurBody().loaded_chara && CurOwn().choice != UserStatus->cur_chara &&
        CurBody().down == 0 && !ZonePickLegal(index, CurOwn().choice)) {
        ZonePickRefused(index, CurOwn().choice, "her pick");
        SetPartnerPick(CurBody().loaded_chara, MemberWhy::kKeep);
    }

    int current = UserStatus->cur_chara;
    int party = std::min<int>(CoopPartyOpen(UserStatus), 6); // (coop-debugunlock: every member while debug mode lends them)
    int loaded = CurBody().loaded_chara;

    if (party <= 1) {
        if (CurBody().down > 0 && loaded >= 0 && loaded != current) {
            return loaded;
        }

        return Pickable(CurOwn().choice) ? CurOwn().choice : current == CHARA_XIAO ? CHARA_TOAN : CHARA_XIAO;
    }

    // (coop-downrevive: a Stand-in from its death menu is loaded though it lies down; DC_COOP_MUTATE=standin_waits, the twin: kept)
    if (const int stand_in = DeathMenuStandInFor(coop::BodyPlayerNo().n()); stand_in >= 0 && !Mutated("standin_waits")) {
        return stand_in;
    }
    if (CurBody().down > 0 && loaded >= 0 && loaded < party && loaded != current) {
        return loaded;
    }

    // coop-swapcombo (A): the floor's start made player 1 Toan (retail's reset) and her pick is Toan, a trade's: his kept member comes
    // back at the floor's first tick of play (MemberRestoreTick), so her pick stands meanwhile (both Toan through the opening scene).
    if (MemberRestorePending() && CurOwn().choice == current && CurOwn().choice >= 0) {
        return CurOwn().choice;
    }

    if (Pickable(CurOwn().choice) || (Mutated("p1takes") && CurOwn().choice >= 0)) {
        return CurOwn().choice;
    }

    int start = CurOwn().choice >= 0 ? CurOwn().choice : current != CHARA_XIAO ? CHARA_XIAO : CHARA_TOAN;

    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < 6; k++) {
            int i = (start + k) % 6;

            // The second pass takes a member lying down when no other is standing.
            // (coop-memberowner: one another player holds is passed over. coop-onepath-p3body: before its bump, not by the bump's refusal: with
            // every body picking here (S2), player 3's body tried player 2's Xiao each tick, a refused line a tick (3300 in a row's run).
            // DC_COOP_MUTATE=bump_held (twin): tried and refused, as before.)
            const bool free = index < 1 || MemberFree(index, i, MemberWhy::kBump) || Mutated("bump_held");

            if ((pass == 0 ? Pickable(i) : i < party && i != current) && free && SetPartnerPick(i, MemberWhy::kBump)) {
                return i;
            }
        }
    }

    // coop-onepath S2: no member to bump to (each held by another player or not to be played): the body keeps its own member word, as the
    // members' rules left it (a seat's lobby or test pick, "keeps 2"). It stood in as Xiao (or Toan) whoever held them: with players 3-6
    // picking here too, player 3 kept Goro by the members' word while its body loaded player 2's Xiao (test_six6's voice row: one port for
    // both). DC_COOP_MUTATE=step_pair_body (twin): the stand-in, as before.
    if (CurOwn().choice >= 0 && CurOwn().choice != current && !Mutated("step_pair_body")) {
        return CurOwn().choice;
    }
    return current == CHARA_XIAO ? CHARA_TOAN : CHARA_XIAO;
}

// Pad 2's member swap: press L3 for the next member who may play, Select+L3 for the one before (pad 2's
// other buttons belong to its camera and combat). Not while lying down or mid-swing; the new member
// loads on the next tick where the old one stood (CoopStep reloads the model when PickPartner's
// answer changes).
// coop-six6 (wave 6 item 2): the body in scope's, players 3-6's too (their member by their own number, SetPick).
void StepSwap(const InputPadState &pad) {
    const int  player = coop::BodyPlayerNo().n();
    SoundOwner sound(player); // coop-menuse: its player's swap
    bool l3 = (pad.buttons & kInputL3) != 0;
    int  step = !l3 || Mutated("swap") ? 0 : (pad.buttons & kInputSelect) != 0 ? -1 : 1;
    bool pressed = step != 0 && !CurOwn().swap_held;

    CurOwn().swap_held = step != 0;

    if (!pressed || CurBody().down > 0 || CurBody().attacking || CurBody().loaded_chara < 0) {
        return;
    }

    for (int k = 1; k < 6; k++) {
        int i = (CurBody().loaded_chara + step * k + 6) % 6;

        if (Pickable(i) && SetPick(player - 1, i, MemberWhy::kPick)) {
            SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
            std::printf("coop: pad %d swaps to %d (%s)\n", player, i, charaNameTbl[i]);
            return;
        }
    }
}

namespace {

// coop-p2hurt2: each other player's pulse state (entry k is player k + 1; entry 0 unused, player 1's is retail's statics).
struct Pulse {
    float rgb[3] = {0.0f, 0.0f, 0.0f};
    float count = 0.0f;
    float speed = 1.0f;
    int   timer = 0;
    int   flag = 0;
};
Pulse g_pulse[kMaxPlayers];
COOP_LOCAL(g_pulse, "a draw's: each player's hit pulse, stepped once a draw of them (PulseStep, presentation)");

// Retail's routine on player's own state: swapped in, run, swapped out (player 1 runs on the statics themselves).
template <typename Run> auto PulseRun(coop::MaybePlayer player, Run run) {
    Pulse *mine = player.joiner() ? &g_pulse[player.get().slot()] : nullptr;

    if (mine != nullptr) {
        UnitAmbientAnimeExchange(mine->rgb, &mine->count, &mine->speed, &mine->timer, &mine->flag);
    }
    auto result = run();
    if (mine != nullptr) {
        UnitAmbientAnimeExchange(mine->rgb, &mine->count, &mine->speed, &mine->timer, &mine->flag);
    }
    return result;
}

} // namespace

// v03pt-b (classes review F, same rules for players 2-6): the pulse of the body in scope is its own player's: a hit, a get-up
// and a charge glow on player 3's body pulsed player 2's (set by 2, stepped by 2 for every body drawn), so player 3-6 never
// showed one. DC_COOP_MUTATE=pulse_player_two (twin): player 2's, as before.
coop::PlayerNum PulseOwner() {
    return Mutated("pulse_player_two") ? coop::PlayerNum{2} : coop::BodyPlayerNo(); // (the twin: player 2's, as before)
}

// v03pt-fx2 (retail's swap, every player's): retail's change of character draws its sparkle model (ceffe_s, NewChangeFx: motion 0
// from 1.0, stepped once a tick, drawn at the game's player till 0.3 before its end, gameloop.cpp) at the game's player alone; a body's
// swap had its flash and sound (v03pt-effects) but no sparkle. Here each body that swaps keeps its own sparkle motion: on its draw the one
// model is given that body's motion state, stepped by the ticks gone since its last draw (held still for a second pane's draw, motion
// flag 1), drawn at the body, and retail's own state put back, so the game's player's sparkle runs on untouched. Drawing only: this
// copy's own (the step does not read it). DC_COOP_MUTATE=sparkle_model_off (twin): none drawn, as before. DC_COOP_TEST_SPARKLE=1:
// "coop: test: P<n>'s sparkle model drawn at (X Z), time T of E, stepped S".
namespace {
struct BodySparkle {
    bool         on = false;
    MOTION_STATE state{};
    int          flags = 6; // (retail's 6: its restart (4) taken by the first step, then 2)
    long long    ticks = 0, stepped = 0;
};
BodySparkle g_sparkles[kMaxPlayers + 1];
COOP_LOCAL(g_sparkles, "this copy's drawing: each body's swap sparkle (presentation)");
} // namespace

void SparkleStart(int player) {
    if (player < 1 || player > kMaxPlayers || NewChangeFx.motion_type.motion_info == nullptr || Mutated("sparkle_model_off")) {
        return;
    }
    BodySparkle &s = g_sparkles[player];

    s = BodySparkle{};
    s.on = true;
    s.state = NewChangeFx.motion_type.state;
    s.state.time = 1.0f; // (as GAME_TASK_CHARA_CHANGED starts the game's player's)
}

void SparkleTick(int player) {
    if (player >= 1 && player <= kMaxPlayers && g_sparkles[player].on) {
        g_sparkles[player].ticks++;
    }
}

void DrawSwapSparkle() {
    const int player = coop::BodyPlayerNo().n();

    if (player < 1 || player > kMaxPlayers || !g_sparkles[player].on || CurBody().chara == nullptr || NewChangeFx.motion_type.motion_info == nullptr) {
        return;
    }
    BodySparkle &s = g_sparkles[player];
    // (retail's own sparkle state, put back after)
    const MOTION_STATE saved_state = NewChangeFx.motion_type.state;
    const int          saved_no = NewChangeFx.motion_no, saved_flags = NewChangeFx.motion_flags, saved_motion_state = NewChangeFx.motion_state;
    const float        saved_speed = NewChangeFx.motion_speed;
    sceVu0FVECTOR      saved_pos, saved_rot, pos, rot;

    NewChangeFx.GetPosition(saved_pos);
    NewChangeFx.GetRotation(saved_rot);
    NewChangeFx.motion_type.state = s.state;
    NewChangeFx.motion_no = 0;
    NewChangeFx.motion_speed = -1.0f;
    const long long due = std::min<long long>(s.ticks - s.stepped, 3);

    if (due > 0) {
        NewChangeFx.motion_flags = s.flags;
        for (long long i = 0; i < due; i++) {
            NewChangeFx.Step();
        }
        s.flags = NewChangeFx.motion_flags;
    } else {
        NewChangeFx.motion_flags = (s.flags & ~4) | 1; // (a second draw this tick: posed, not moved on)
        NewChangeFx.Step();
    }
    s.stepped = s.ticks;
    s.state = NewChangeFx.motion_type.state;
    const float end = static_cast<float>(NewChangeFx.motion_type.motion_info[0].end);

    sceVu0CopyVector(pos, CurBody().pos);
    CurBody().chara->GetRotation(rot);
    TexManager.ReloadTexture(Vif1Packet, 0xB);
    NewChangeFx.SetPosition(pos);
    NewChangeFx.SetRotation(rot);
    NewChangeFx.Draw();
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_SPARKLE"); trace) {
        std::fprintf(stderr, "coop: test: P%d's sparkle model drawn at (%.0f %.0f), time %.1f of %.0f, stepped %lld\n", player, pos[0], pos[2], s.state.time, end,
                     due);
    }
    if (s.state.time >= end - 0.3f) {
        s.on = false;
    }
    NewChangeFx.motion_type.state = saved_state;
    NewChangeFx.motion_no = saved_no;
    NewChangeFx.motion_flags = saved_flags;
    NewChangeFx.motion_state = saved_motion_state;
    NewChangeFx.motion_speed = saved_speed;
    NewChangeFx.SetPosition(saved_pos);
    NewChangeFx.SetRotation(saved_rot);
}

void PulseSet(coop::MaybePlayer player, float speed, float time, float red, float green, float blue) {
    PulseRun(player, [&] {
        setUnitAmbientAnime(speed, time, red, green, blue);
        return 0;
    });
}

bool PulseStep(coop::MaybePlayer player, float *colour) {
    return PulseRun(player, [&] { return unitAmbientAnime(colour) != 0; });
}

void PulseRead(coop::MaybePlayer player, int *flag, int *timer, float *count) {
    Pulse read;
    Pulse swap;

    UnitAmbientAnimeExchange(swap.rgb, &swap.count, &swap.speed, &swap.timer, &swap.flag); // the statics' (player 1's) out
    read = swap;
    UnitAmbientAnimeExchange(swap.rgb, &swap.count, &swap.speed, &swap.timer, &swap.flag); // and back, untouched
    if (player.joiner()) {
        read = g_pulse[player.get().slot()];
    }
    *flag = read.flag;
    *timer = read.timer;
    *count = read.count;
}

namespace {

// coop-p2hurt2 (p2-like-p1): up again as retail revives the player (GAME_TASK_REVIVE_DONE): invincible 0xA0 and the model's red
// pulse over 160 draws. DC_COOP_MUTATE=p2revive (twin): twice kInvincibleTicks (120) and no pulse, as before.
void GetUp(int life) {
    CurBody().down = 0;
    CurOwn().revive = 0;
    SetLife(std::max(1, life));
    if (Mutated("p2revive")) {
        CurBody().invincible = kInvincibleTicks * 2;
    } else {
        CurBody().invincible = kReviveInvincible;
        PulseSet(PulseOwner(), 160.0f, 1.0f, 255.0f, 0.0f, 0.0f); // (v03pt-b: the body's own player's, players 2-6)
    }
    std::fprintf(stderr, "coop-p2hurt2: player %d up: invincible %d\n", coop::BodyPlayerNo().n(), CurBody().invincible);
    PlayMotion(0, 0);
}

} // namespace

void PartnerUpToLeave(int life) {
    GetUp(life);
    std::printf("coop: partner gets up to leave the dungeon, life %d/%d\n", Life(), MaxLife());
}

// The revive rule (coop-revive2, Jep 11-18: the base game needs a Revive Powder). A partner with no life left lies down. An
// alive player near it is asked with Cross whether to use a Revive Powder (coop_prompt.hpp ReviveAsk), which gets it up with half
// its life. Only while the session's debug mode is on does it get up by itself, after kDownTicks (3 s), with a quarter
// (ReviveFreeGetUp). Each member keeps its own down count: one the player takes over while it lies down (down_left) goes on
// counting and gets up the same way in debug mode. Everything here reads the shared simulation (positions, party status, the
// agreed pads), so linked copies agree. True while the partner lies down.
bool StepDown() {
    CurOwn().player_last[0] = CharaFrame->position[0];
    CurOwn().player_last[2] = CharaFrame->position[2];

    // coop-revive: test hook (DC_COOP_REVIVETEST=<case>). On the 60th tick of play the reviver gets one
    // Revive Powder (case p2revives: player 2's bag, nopowder: none, else player 1's pack); from tick 90 the partner is
    // held 15 beside the player, and on tick 150 the partner goes down (p2revives: the player's life runs out instead);
    // coop-revive2: on tick 180 the reviver presses Cross (ReviveTestCross).
    // Ticks of the shared simulation, so linked copies do it alike. coop_prompt.cpp answers the question.
    static const char *revive_test = TestEnv("DC_COOP_REVIVETEST");
    COOP_LOCAL_FN(test) static int         revive_ticks = 0;

    if (revive_test != nullptr && revive_ticks < 1000) {
        std::string test = revive_test;
        bool        p2 = test == "p2revives";
        int         tick = ++revive_ticks;

        if (tick == 60) {
            if (p2) {
                PartnerGetItem(ITEM_REVIVAL_POWDER, -1, false);
            } else if (test != "nopowder") {
                ((CDngStatusData *) UserStatus)->GetItem(ITEM_REVIVAL_POWDER, 0);
            }

            std::printf("coop-debug: revivetest %s: switch %s, powders P1 %d, the joiner %d\n", revive_test, RevivePowderOn() ? "on" : "off",
                        RevivePowders(1), RevivePowders(coop::BodyPlayerNo().slot() + 1));
        }

        if (tick >= 90 && tick <= 150) {
            CurBody().pos[0] = CharaFrame->position[0] + 15.0f;
            CurBody().pos[1] = CharaFrame->position[1];
            CurBody().pos[2] = CharaFrame->position[2];
            CurBody().chara->frame->SetPosition(CurBody().pos);
        }

        if (tick == 180) { // coop-revive2: the reviver's Cross, 30 ticks after the down
            // (the revive test hook's two players: player 1 and the body this step steps, any joiner; coop-onepath S2: it was player 2's)
            ReviveTestCross(p2 ? coop::MaybePlayer(coop::BodyPlayerNo()) : coop::MaybePlayer(coop::kHost));
            std::printf("coop-debug: revivetest: %s presses Cross\n", p2 ? "the joiner" : "1P");
        }

        if (tick == 150 && p2) {
            UserStatus->hp[(int) UserStatus->cur_chara] = 0;
            BtActStatus.invincible_frames = 0;
            std::printf("coop-debug: revivetest: the player's life runs out\n");
        } else if (tick == 150 && CurBody().down == 0) {
            SetLife(0);
            CurBody().down = kDownTicks;
            CurBody().attacking = false;
            PlayMotion(kDownMotion, 2);
            std::printf("coop-debug: revivetest: partner knocked down\n");
        }
    }

    // Test hook (DC_COOP_DOWN_AT=N): the partner is knocked down on its Nth tick of play.
    // coop-fx51d: DC_COOP_DOWN_AT=loaded:N counts its ticks from a state file's load (x-dungeon-descent-down -Fixture).
    static const char *down_at = TestEnv("DC_COOP_DOWN_AT");
    static const bool  down_loaded = down_at != nullptr && std::strncmp(down_at, "loaded:", 7) == 0;
    COOP_LOCAL_FN(test) static int         played = 0;

    if (down_at != nullptr && !(down_loaded && NetplayStateLoadPending()) && ++played == std::atoi(down_loaded ? down_at + 7 : down_at) &&
        CurBody().down == 0) {
        SetLife(0);
        CurBody().down = kDownTicks;
        CurBody().attacking = false;
        PlayMotion(kDownMotion, 2);
        std::printf("coop-debug: partner knocked down\n");
    }

    // Test hook (DC_COOP_RELOAD_WEAPON=N): once, the partner's member gets its next two weapons, and the
    // three are equipped and reloaded N times in the order w01 w02 w03 w01 w03 w02 ...; the arena's use
    // must stay at the body plus the weapon in hand, never growing over the cycles.
    static const char *reloads = TestEnv("DC_COOP_RELOAD_WEAPON");
    COOP_LOCAL_FN(test) static bool        reloaded = false;

    if (reloads != nullptr && !reloaded && CurBody().loaded_chara > 0 && OwnLife(CurBody().loaded_chara)) {
        static const int starter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                       ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};
        static const int order[6] = {0, 1, 2, 0, 2, 1};
        int              chara = CurBody().loaded_chara;
        int              used[3] = {-1, -1, -1};
        bool             steady = true;

        reloaded = true;
        ((CDngStatusData *) UserStatus)->GetItem(starter[chara] + 1, 0);
        ((CDngStatusData *) UserStatus)->GetItem(starter[chara] + 2, 0);

        for (int i = 0, n = std::atoi(reloads); i < n; i++) {
            int slot = order[i % 6];

            UserStatus->equipped_weapon_slot[chara] = (s8) slot;
            ReloadWeapon();

            if (used[slot] == -1) {
                used[slot] = CurBody().arena.used;
            } else if (used[slot] != CurBody().arena.used) {
                steady = false;
            }
        }

        std::printf("coop-debug: weapon reloaded %d times, body %d, arena with w0 %d w1 %d w2 %d, %s; slot %d holds item %d\n",
                    std::atoi(reloads), CurBody().weapon_mark, used[0], used[1], used[2], steady ? "steady" : "GROWING",
                    (int) UserStatus->equipped_weapon_slot[chara],
                    UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]].item_no);
    }

    // Test hook (DC_COOP_PARTYSAVE_TEST=<dir>): once, pad 2's pick saved into dir, forgotten and loaded
    // back; then the player's member written as the pick, which loading must skip.
    static const char *party_dir = TestEnv("DC_COOP_PARTYSAVE_TEST");
    COOP_LOCAL_FN(test) static bool        party_tested = false;

    if (party_dir != nullptr && !party_tested && CurBody().loaded_chara > 0) {
        party_tested = true;

        int picked = CurOwn().choice;

        CoopPartyDelete(party_dir); // nothing from an earlier run

        CoopPartySave(party_dir);
        SetPick(1, -1, MemberWhy::kTest);
        CoopPartyLoad(party_dir);
        std::printf("coop-debug: party save test: picked %d, after load %d\n", picked, CurOwn().choice);

        SetPick(1, UserStatus->cur_chara, MemberWhy::kTest);
        CoopPartySave(party_dir);
        CoopPartyLoad(party_dir);
        std::printf("coop-debug: party save test: player's member saved, after load %d\n", CurOwn().choice);
        SetPick(1, picked, MemberWhy::kTest);
    }

    // Test hook (DC_COOP_DOWN_FLOOR): the partner is held down at no life for as long as the party is
    // on the floor the run started on, so only a floor change can bring it up.
    static const bool down_floor = TestEnv("DC_COOP_DOWN_FLOOR") != nullptr;
    COOP_LOCAL_FN(test) static int        start_floor = -100;

    if (down_floor) {
        if (start_floor == -100) {
            start_floor = UserStatus->cur_floor;
        }

        if (UserStatus->cur_floor == start_floor) {
            if (CurBody().down == 0) {
                SetLife(0);
                CurBody().attacking = false;
                PlayMotion(kDownMotion, 2);
                std::printf("coop-debug: partner held down on floor %d\n", start_floor);
            }

            CurBody().down = kDownTicks;
            CurOwn().revive = -1;
        }
    }

    for (int i = 0; i < 6; i++) {
        if (i == CurBody().loaded_chara || CurBody().down_left[i] == 0) {
            continue;
        }

        if (!ReviveFreeGetUp()) { // coop-revive2: base game: it waits for a powder
            continue;
        }

        if (--CurBody().down_left[i] == 0 && OwnLife(i) && UserStatus->hp[i] <= 0 && i != UserStatus->cur_chara) {
            UserStatus->AddNowLife(i, (s16) std::max(1, UserStatus->max_hp[i] / 4), 0.0f);
        }
    }

    // coop-six6 (B7, D7): the body in scope's player (2, or 3-6), and every other player whose body is on the floor may revive it: player 1,
    // player 2 (for players 3-6), players 3-6 by theirs. With two players: player 1 for player 2, as before.
    const int  downed = coop::BodyPlayerNo().n();
    const auto reviver_plays = [&](int r) {
        // (coop-onepath S1: player 1, or any joiner by one rule, NetplayJoinerPlays)
        return r != downed && (r == 1 || NetplayJoinerPlays(coop::PlayerFromWire(r))) && (r == 1 || r == NetplayPairPartner() || !Mutated("revive_two_only")) &&
               (downed <= 2 || !Mutated("revive_two_only"));
    };

    // coop-downrevive (DCO-513): a life given back while it lies down (a Revival Powder from a player's Items
    // page on its member: retail's ItemUseFunc, half the life, menu_misc.cpp) gets it up with that life, as the Cross question's powder
    // does. It lay on with its life back. DC_COOP_MUTATE=menurevive_down (twin): it lies on, as before.
    if (CurBody().down > 0 && Life() > 0 && !Mutated("menurevive_down")) {
        const int life = Life();

        GetUp(life);
        std::printf("coop-downrevive: player %d gets up: its life came back while down (life %d/%d)\n", downed, Life(), MaxLife());
    }

    if (CurBody().down == 0) {
        CurOwn().revive = 0;
        for (int r = 1; r <= kMaxPlayers; r++) {
            if (reviver_plays(r)) {
                ReviveAsk(r, downed, false); // coop-revive: up some other way: no question left waiting
            }
        }
        return false;
    }

    // coop-revivecross: the one rule the red mark reads too (near, up, and no nearer chest or door in reach of his Cross)
    bool near = false;
    int  revived_by = 0;

    for (int r = 1; r <= kMaxPlayers && revived_by == 0; r++) {
        if (!reviver_plays(r)) {
            continue;
        }
        const bool here = ReviveOffered(r, downed);

        near = near || here;
        if (ReviveAsk(r, downed, here)) {
            revived_by = r;
        }
    }

    CurOwn().revive = near ? CurOwn().revive + 1 : 0; // (ticks near, for the HUD's line)

    if (revived_by != 0) {
        GetUp(MaxLife() / 2);
        // (coop-onepath S2: one line for every reviver and downed player; it read "player revives partner" for player 2 by player 1 alone)
        std::printf("coop: P%d revives P%d with a Revive Powder, life %d/%d\n", revived_by, downed, Life(), MaxLife());
        return false;
    }

    // DC_COOP_MUTATE=getup_base (twin): the base game's partner gets up by itself, as before.
    if ((ReviveFreeGetUp() || Mutated("getup_base")) && --CurBody().down == 0) {
        GetUp(Mutated("getup") ? MaxLife() / 2 : MaxLife() / 4);
        std::printf("coop: partner gets up, life %d/%d\n", Life(), MaxLife());
        return false;
    }

    return true;
}

// The partner's life is its character's own in the party status, as the party menu shows it, so it
// carries between floors and the game revives it as it does any member. A character that has not
// joined has no life there; it stands in with a pool of its own for the floor, as large as that
// character's own most life (CDngStatusData::Initialize gives every member its starting life, Xiao 60,
// Goro 100, ...), kept for each member across swaps. coop-party
bool OwnLife(int chara) {
    return chara >= 0 && chara < 6 && MemberAvailable(UserStatus, chara) && UserStatus->max_hp[chara] > 0; // (coop-debugunlock: a loan's own)
}

// R3 S11 (lane D, Jep 11-29): a player's life by that player's own record (its member, its stand-in lives), given: Life() and MaxLife()
// are the body in scope's. A record is a body's or, for the game's player in her floor's opening scene (the globals still the party's
// status, cur_chara player 1's member, till the scene's hand-over), the one that still names her member: the six6 lives line read hers there.
int MaxLifeOf(const Partner &record) {
    const int chara = record.loaded_chara;

    if (chara < 0 || chara >= 6) {
        return 1;
    }

    return Mutated("standin") ? 70 : UserStatus->max_hp[chara] > 0 ? UserStatus->max_hp[chara] : 70;
}

int LifeOf(const Partner &record) {
    const int chara = record.loaded_chara;

    if (OwnLife(chara)) {
        return UserStatus->hp[chara];
    }

    if (chara < 0 || chara >= 6) {
        return 0;
    }

    return record.stand_in_life[chara] < 0 ? MaxLifeOf(record) : std::min(record.stand_in_life[chara], MaxLifeOf(record));
}

int MaxLife() {
    return MaxLifeOf(CurBody());
}

int Life() {
    return LifeOf(CurBody());
}

void SetLife(int life) {
    int chara = CurBody().loaded_chara;

    if (OwnLife(chara)) {
        UserStatus->AddNowLife(chara, (s16) (life - UserStatus->hp[chara]), 0.0f);
    } else if (chara >= 0 && chara < 6) {
        CurBody().stand_in_life[chara] = std::clamp(life, 0, MaxLife());
    }
}

void PlayMotion(int motion, int flags) {
    CCharacter *partner = CurBody().chara;

    partner->motion_no = motion;
    partner->motion_flags = flags;
    partner->motion_speed = -1.0f;
    CurBody().motion = motion;
}

bool HasMotion(int motion) {
    const MOTION_INFO &info = CurBody().chara->motion_type.motion_info[motion];
    return info.end > info.start && info.start >= 0;
}

// The two do not stand in each other. coop-nopush (Jep's 2026-10-27 playtest: "P1 can push P2 around, while P1 is solid
// to P2"; his rule: neither pushes the other): each is a wall in the other's walk (CoopBodyWalls, and the player's
// body in Walk), so walking into the other stops, 12 from them (the body's 7 and MoveCheck's 5). Only a pair already in
// each other (a placement, a landing on the other's spot) gets here: the partner steps out of the player to kApart,
// through MoveCheck so it crosses no wall (wedged in, it may stay closer). Exactly on top, it steps back from the way it
// faces. The player is the game's and is never moved. Reads only simulation state.
void KeepApart(CCPoly *polys, int count) {
    if (Mutated("apart")) {
        return;
    }

    float dx = CurBody().pos[0] - CharaFrame->position[0];
    float dz = CurBody().pos[2] - CharaFrame->position[2];
    float distance = sqrtf(dx * dx + dz * dz);

    if (distance >= kApart || std::fabs(CurBody().pos[1] - CharaFrame->position[1]) > kApart) {
        return;
    }

    float ux = -CurBody().heading[0];
    float uz = -CurBody().heading[2];

    if (distance > 0.01f) {
        ux = dx / distance;
        uz = dz / distance;
    } else if (ux * ux + uz * uz < 0.01f) {
        ux = 1.0f;
        uz = 0.0f;
    }

    sceVu0FVECTOR push = {ux * (kApart - distance), 0.0f, uz * (kApart - distance), 0.0f};
    sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see coop_core.cpp Walk)
    MoveCheckInfo info;

    MoveCheck(CurBody().pos, push, moved, &info, polys, count, 1);
    sceVu0CopyVector(CurBody().pos, moved);
}

// coop-six wave 2d: the body in scope keeps kApart from every other body on the floor too (players 3-6's, and the partner's from
// theirs), as KeepApart keeps it from player 1: two players' bodies never stand in one place. Only while test seats play bodies 3-6:
// with two players there is no other body, and nothing changes. DC_COOP_MUTATE=bodies_overlap (twin): not kept.
void KeepApartBodies(CCPoly *polys, int count) {
    if (Mutated("bodies_overlap")) {
        return;
    }
    for (int slot = 1; slot < kMaxPlayers; slot++) {
        const Partner &other = g_bodies[slot];

        if (slot == CurSlot() || !BodyStands(slot) || !BodySlotPlays(slot)) {
            continue;
        }
        float dx = CurBody().pos[0] - other.pos[0];
        float dz = CurBody().pos[2] - other.pos[2];
        float distance = sqrtf(dx * dx + dz * dz);

        if (distance >= kApart || std::fabs(CurBody().pos[1] - other.pos[1]) > kApart) {
            continue;
        }
        // coop-six6 (wave 6 #6, coop-nopush's rule: neither pushes the other): a body standing still is not stepped aside by one walking
        // into it (that one stops at its wall, Walk, and takes the step out itself); two standing on one spot still part. Before, the one
        // walked into was shoved along ahead of the walker. DC_COOP_MUTATE=wall_partner_only (twin): pushed, as before.
        const bool still = CurBody().velocity[0] == 0.0f && CurBody().velocity[2] == 0.0f;
        const bool other_still = other.velocity[0] == 0.0f && other.velocity[2] == 0.0f;

        if (still && !other_still && !Mutated("wall_partner_only")) {
            continue;
        }
        // (the same spot: away along the slot's own way, so two bodies standing on one point part alike on every copy)
        float ux = distance > 0.01f ? dx / distance : cosf((float) CurSlot());
        float uz = distance > 0.01f ? dz / distance : sinf((float) CurSlot());
        sceVu0FVECTOR push = {ux * (kApart - distance), 0.0f, uz * (kApart - distance), 0.0f};
        sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see coop_core.cpp Walk)
        MoveCheckInfo info;

        MoveCheck(CurBody().pos, push, moved, &info, polys, count, 1);
        sceVu0CopyVector(CurBody().pos, moved);
    }
}

void PlaceBesidePlayer(const char *reason) {
    sceVu0FVECTOR rotation;

    // Beside the player, at its right hand: the way it faces is (sin, cos) of its yaw.
    CharaFrame->GetRotation(rotation);
    CurBody().pos[0] = CharaFrame->position[0] - kSpawnDistance * cosf(rotation[1]);
    CurBody().pos[1] = CharaFrame->position[1];
    CurBody().pos[2] = CharaFrame->position[2] + kSpawnDistance * sinf(rotation[1]);
    CurBody().pos[3] = 1.0f;
    CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;

    CFrame *frame = CurBody().chara->frame;
    frame->SetPosition(CurBody().pos);
    frame->SetRotation(0.0f, rotation[1], 0.0f);
    CurBody().chara->SetPosition(CurBody().pos);
    CurBody().chara->SetRotation(0.0f, rotation[1], 0.0f);
    std::printf("coop: P2 placed beside P1 (%s) at (%.0f %.0f %.0f)\n", reason, CurBody().pos[0], CurBody().pos[1], CurBody().pos[2]);
}

// Loads the partner's equipped weapon from commenu/weapon into its arena and weapon block, as
// LoadWeapon2 loads the player's into WeaponModelBuffer and block 0x1D, and puts it in the hand
// ("weapon" frame): Goro's hammer, Ruby's ring, Ungaga's staff, Osmond's gun. A member with no weapon
// equipped (one who has not joined) holds its character's first sound weapon (model 1). body is the model that
// holds it: the dungeon partner by default, the town partner in town (coop_town.cpp).
void LoadWeapon(int chara, CCharacter *body) {
    CurBody().held_out = false; // (the weapon goes to the body's "weapon" frame: PartnerHandStep hangs it from her hand again)
    LoadWeaponInto(chara, body != nullptr ? body : CurBody().chara, CurBody().pack, CurBody().arena, CurBody().weapon, CurBody().weapon_mark,
                   PartnerWeaponBlock(), CurBody().weapon_loaded, "partner");
}

// coop-p1body: the same load for any body's set (the partner's, a town body's of any player: coop_town.cpp's ModelSet): the
// weapon into that set's pack buffer, arena (rewound to weapon_mark, just above its body) and texture block, held by holder's
// "weapon" frame. loaded says whether it is in hand. One routine for every player's body (Jep's rule: P2 like P1, design for 6).
void LoadWeaponInto(int chara, CCharacter *holder, u_int *pack, CDataAlloc2<1> &arena, CCharacter *&weapon, int weapon_mark, int block, bool &loaded,
                    const char *whose, bool shared_block) {
    static const int first[6] = {ITEM_WEAPON_DAGGER_BROKEN,     ITEM_WEAPON_WOODENSLINGSHOT_BROKEN, ITEM_WEAPON_MALLET_BROKEN,
                                 ITEM_WEAPON_GOLD_RING_BROKEN, ITEM_WEAPON_FIGHTING_STICK_BROKEN,  ITEM_WEAPON_MACHINE_GUN_BROKEN};

    loaded = false;

    // The weapon goes just above the body every time, in its own block, so a reload takes no more room.
    if (!Mutated("reload")) {
        arena.used = weapon_mark;
    }
    if (!shared_block) {
        TexManager.DeleteTextureBlock(block);
        TexManager.CleanUpBuffer();
        TexManager.CleanUpTextureList();
    }

    if (weapon == nullptr) {
        weapon = new CCharacter();
    }

    // In town UserStatus is unset; the save's dungeon status is the same party.
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData->GetDngStatus();
    int          model_no = 1;
    int          slot = status->equipped_weapon_slot[chara];

    if (MemberAvailable(status, chara) && slot >= 0 && slot < 11) { // (coop-debugunlock: a loan's weapon too)
        int item_no = status->chara_weapons[chara][slot].item_no;

        if (item_no >= first[chara] && item_no - first[chara] < 64) {
            model_no = item_no - first[chara];
        }
    }

    char name[64];
    char cfg[64];
    char path[128];
    int  size = 0;

    BtGetWeaponNamePath2(name, cfg, chara, model_no);
    std::snprintf(path, sizeof path, "commenu/weapon/%s", name);

    if (LoadFile(path, pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "coop: cannot load %s\n", path);
        return;
    }

    CFrame *hand = holder->frame->SearchFrame((char *) "weapon");

    weapon->Initialize();
    weapon->LoadPackData3(pack, cfg, &arena, block, &arena, 1, 0);

    if (weapon->frame == nullptr || hand == nullptr) {
        std::fprintf(stderr, "coop: %s cannot hold %s\n", charaNameTbl[chara], path);
        return;
    }

    weapon->SetPosition(0.0f, 0.0f, 0.0f);
    weapon->SetRotation(0.0f, 0.0f, 0.0f);
    weapon->frame->SetReference(hand);
    weapon->Step();
    loaded = true;
    std::printf("coop: %s weapon %s (slot %d), arena %d\n", whose, path, slot, arena.used);
}

// Puts the weapon pad 2's member has equipped now in its hand, in place of the one it held: the arena
// rewinds to just above the body and block 0x41 is reused, so it may be called on any tick, as often as
// wanted (combat calls it when pad 2 equips). Loads a file and reads only party status, so linked
// copies agree. False when no partner is loaded or the weapon could not be.
bool ReloadWeapon() {
    if (CurBody().chara == nullptr || CurBody().chara->frame == nullptr || CurBody().loaded_chara < 0) {
        return false;
    }

    LoadWeapon(CurBody().loaded_chara);
    return CurBody().weapon_loaded;
}

namespace {

// "P2St" in a weapon's unused tail (WEAPON_HAVE::unk_F4): the starting weapon co-op gave a stand-in.
constexpr char kStandInMark[4] = {'P', '2', 'S', 't'};

bool StandInMarked(const WEAPON_HAVE &weapon) {
    return std::memcmp(weapon.unk_F4, kStandInMark, sizeof kStandInMark) == 0;
}

// The starting weapon, or its broken model one below it.
bool IsStarter(int chara, int item) {
    int starter = StarterWeapon(chara);
    return starter > 0 && (item == starter || item == starter - 1);
}

} // namespace

// A stand-in P2 that has not joined (Xiao on a fresh save) gets its character's starting weapon in the
// save, equipped, as joining the party gives it: it gains ABS, wears and shows in P2's HUD as a
// member's does (Jep, 2026-10-20). The weapon is marked, so the story's own grant when the member
// joins is undone (StandInWeaponStep), and the mark comes off at the first partner load after the
// join. Party status only, at a partner load, so linked copies agree. DC_COOP_MUTATE=standin_weapon: none.
void GrantStandInWeapon(int chara) {
    CDngStatusData *status = (CDngStatusData *) UserStatus;

    for (int c = 1; c < 6; c++) {
        if (c < status->party_size) {
            for (WEAPON_HAVE &weapon : status->chara_weapons[c]) {
                if (StandInMarked(weapon)) {
                    std::memset(weapon.unk_F4, 0, sizeof weapon.unk_F4);
                }
            }
        }
    }

    // Xiao alone is a stand-in (Pickable), so only her slingshot is given; never Goro's mallet or a later
    // member's weapon.
    if (chara <= 0 || chara >= 6 || (chara != CHARA_XIAO && !Mutated("standin_any")) || chara < status->party_size || EquippedWeapon(chara) != nullptr || Mutated("standin_weapon")) {
        return;
    }

    auto find = [&] {
        for (int slot = 0; slot < 10; slot++) {
            if (IsStarter(chara, status->chara_weapons[chara][slot].item_no)) {
                return slot;
            }
        }

        return -1;
    };

    int slot = find();

    if (slot < 0) {
        int overflow = status->overflow_flag;

        status->GetItem(StarterWeapon(chara), 0);
        status->overflow_flag = overflow;
        slot = find();
    }

    if (slot < 0) {
        return;
    }

    std::memcpy(status->chara_weapons[chara][slot].unk_F4, kStandInMark, sizeof kStandInMark);
    status->equipped_weapon_slot[chara] = (s8) slot;
    std::printf("coop: stand-in %d gets its starting weapon %d in the save (slot %d)\n", chara, status->chara_weapons[chara][slot].item_no,
                slot);
}

// The story's grant of a starting weapon to a member co-op already gave it to (GrantStandInWeapon):
// the new copy, which carries no mark, goes again and the marked one, hers from the start with its
// levels, ABS and wear, stays (equipped where the copy was; Jep, 2026-10-25: never remove the one she
// had from the beginning). The game rebuilds a weapon from its data, mark and all, when it breaks, is
// repaired or builds up (WepDataListToHaveCopy, weapon_buildup), so while the member is still a
// stand-in the weapon she holds is marked again each tick (DC_COOP_MUTATE=standin_remark: not, and a
// wiped mark leaves both copies at the join). Each tick, in town and in the dungeon. Party status
// only, so linked copies agree.
void StandInWeaponStep() {
    // coop-debugunlock: the loans in town too (UserStatus is unset there; the save's dungeon status is the same party), where the
    // story takes its members.
    if (Enabled() && (UserStatus != nullptr || SaveData != nullptr)) {
        DebugLoanStep(UserStatus != nullptr ? (CDngStatusData *) UserStatus : SaveData->GetDngStatus());
    }
    if (!Enabled() || UserStatus == nullptr) {
        return;
    }

    CDngStatusData *status = (CDngStatusData *) UserStatus;

    // A stand-in (not in the party) holds weapons only because co-op gave them: if none is marked any
    // more, the one she holds (equipped, or else her starting weapon in either model) is marked again.
    // Only when none is: a copy the story gives before the party takes her stays unmarked.
    for (int c = 1; c < 6 && !Mutated("standin_remark"); c++) {
        WEAPON_HAVE *weapons = status->chara_weapons[c];
        int          hold = -1;

        if (c < status->party_size || DebugLoaned(status, c)) { // (coop-debugunlock: a loan's weapon carries the loan's mark)
            continue;
        }

        for (int slot = 0; slot < 10; slot++) {
            if (weapons[slot].item_no > 0 && StandInMarked(weapons[slot])) {
                hold = -2;
                break;
            }

            if (hold == -1 && IsStarter(c, weapons[slot].item_no)) {
                hold = slot;
            }
        }

        int equipped = status->equipped_weapon_slot[c];

        if (hold != -2 && equipped >= 0 && equipped < 10 && weapons[equipped].item_no > 0) {
            hold = equipped;
        }

        if (hold >= 0) {
            std::memcpy(weapons[hold].unk_F4, kStandInMark, sizeof kStandInMark);
            std::printf("coop: stand-in %d's weapon %d (slot %d) marked again\n", c, weapons[hold].item_no, hold);
        }
    }

    // Test hooks: DC_COOP_STANDIN_WIPE=1, the game rebuilding the stand-in's weapon from its data, as a
    // repair does (its mark goes), then four levels gained on it (a level-up keeps the mark); once.
    // DC_COOP_STORY_JOIN=1: the story's join of the next member, a stand-in co-op armed, as its event
    // does it: the starting weapon again, and the party takes the member (with the wipe, on a later tick).
    COOP_LOCAL_FN(test) static bool wiped = false;
    const bool  wiped_before = wiped;

    if (!wiped && TestEnvOn("DC_COOP_STANDIN_WIPE")) {
        int c = status->party_size;

        for (int slot = 0; c >= 1 && c < 6 && slot < 10; slot++) {
            WEAPON_HAVE &weapon = status->chara_weapons[c][slot];

            if (StandInMarked(weapon)) {
                WepDataListToHaveCopy(weapon.item_no, &weapon);
                weapon.level = 4;
                wiped = true;
                std::printf("coop-debug: stand-in %d's weapon rebuilt (slot %d, mark gone), level %d\n", c, slot, weapon.level);
                break;
            }
        }
    }

    if (TestEnvOn("DC_COOP_STORY_JOIN") && (wiped_before || !TestEnvOn("DC_COOP_STANDIN_WIPE"))) {
        int c = status->party_size;

        if (c >= 1 && c < 6) {
            for (const WEAPON_HAVE &weapon : status->chara_weapons[c]) {
                if (weapon.item_no > 0) {
                    status->GetItem(StarterWeapon(c), 0);
                    status->SetPartySize((s8) (c + 1));
                    std::printf("coop-debug: story join of member %d (its starting weapon given again)\n", c);
                    break;
                }
            }
        }
    }

    if (Mutated("standin_dedupe")) {
        return;
    }

    for (int c = 1; c < 6; c++) {
        WEAPON_HAVE *weapons = status->chara_weapons[c];
        int          marked = -1;

        for (int slot = 0; slot < 10; slot++) {
            if (weapons[slot].item_no > 0 && StandInMarked(weapons[slot]) && (marked < 0 || IsStarter(c, weapons[slot].item_no))) {
                marked = slot;

                if (IsStarter(c, weapons[slot].item_no)) {
                    break;
                }
            }
        }

        if (marked < 0) {
            continue;
        }

        for (int slot = 0; slot < 10; slot++) {
            if (slot != marked && weapons[slot].item_no == StarterWeapon(c) && !StandInMarked(weapons[slot])) {
                if (status->equipped_weapon_slot[c] == slot) {
                    status->equipped_weapon_slot[c] = (s8) marked;
                }

                weapons[slot] = WEAPON_HAVE{};
                std::printf("coop: member %d got its starting weapon again (slot %d); co-op's (slot %d, level %d) stays\n", c, slot,
                            marked, weapons[marked].level);

                for (WEAPON_HAVE &weapon : status->chara_weapons[c]) {
                    std::memset(weapon.unk_F4, 0, sizeof weapon.unk_F4);
                }

                break;
            }
        }
    }
}

// coop-debugunlock (Jep 11-20: "debug mode on, all characters unlocked for testing ... unlocked exclusively while debug mode was
// on, and if it was turned off it would lock them again"; saving stays allowed, the unlock is never in the save).
//
// Retail keys "joined" on CUserStatus::party_size alone (members join in story order: member c has joined when c < party_size;
// the story's scripts read and write it, _SGET_PARTY_NUM / _SSET_PARTY_NUM). Retail's own debug (PAL battlemenu, DebugMode)
// writes it: the menu's opening raises party_size to the played member, and its Characters page adds or takes members on
// Cross / Circle, with the starting weapon. That is a save write (a debug session's save has them joined for good, the story's
// party count past its events). So the save's party_size is never touched here: while the session's debug mode is on (the
// game.debug_mode a link shares: the host's wins, NetplayHelloAdopt), a member not yet joined is LOANED: available everywhere
// availability is read (the lobby, the rings, the Characters / weapon / item pages: CoopPartyOpen), with retail's starting data
// (Initialize gives every member its starting life; the loan adds its starting weapon, level 1, marked "DbgL" in the weapon's
// unused tail). What the loan made is put back to what the save had (the snapshot, taken before the first loan, in the state set
// so every copy holds the same one) wherever it could leak: in every save image (BuildImage: the loaned members' own data, the
// loan's weapons, the player's member), and in the game itself when the story really takes the member (their own data back,
// the loan's weapons out; the story's own grant stays). Items they pick up into the bags are game progress and save as usual.
// DC_COOP_MUTATE=debugunlock_off (the feature's twin): no loans, as before. DC_COOP_MUTATE=debugunlock_leak (the scrub's twin):
// loans on, the save image written as it stands.
namespace {

constexpr char kLoanMark[4] = {'D', 'b', 'g', 'L'};

bool LoanMarked(const WEAPON_HAVE &weapon) {
    return std::memcmp(weapon.unk_F4, kLoanMark, sizeof kLoanMark) == 0;
}

// One member's own data in the party status (every field indexed by member).
struct LoanMember {
    s16         max_hp, hp, next_hp, life_step, ailment_frames, drink_next, drink_step;
    s32         ailments, skill_owned, defense, unk_8A74, unk_8A8C;
    float       water_max, water_now, thirst_damage;
    s8          equipped;
    WEAPON_HAVE weapons[11];
};

void TakeMember(const CUserStatus &s, int c, LoanMember &m) {
    m.max_hp = s.max_hp[c];
    m.hp = s.hp[c];
    m.next_hp = s.next_hp[c];
    m.life_step = s.life_step[c];
    m.ailment_frames = s.ailment_frames[c];
    m.drink_next = s.drink_next[c];
    m.drink_step = s.drink_step[c];
    m.ailments = s.ailments[c];
    m.skill_owned = s.skill_owned[c];
    m.defense = s.defense[c];
    m.unk_8A74 = s.unk_8A74[c];
    m.unk_8A8C = s.unk_8A8C[c];
    m.water_max = s.water_max[c];
    m.water_now = s.water_now[c];
    m.thirst_damage = s.thirst_damage[c];
    m.equipped = s.equipped_weapon_slot[c];
    std::memcpy(m.weapons, s.chara_weapons[c], sizeof m.weapons);
}

// A digest of the party count and the own data of every member not joined (field by field: no padding read), for the log: the save
// image's and the snapshot's agree when nothing of a loan reached the image.
// kept: the snapshot's own data of those members instead of the status's (the party count still the status's).
std::uint32_t NotJoinedDigest(const CUserStatus &s, const LoanMember *kept = nullptr) {
    std::uint32_t h = 2166136261u;
    auto          mix = [&h](const void *data, std::size_t size) {
        for (std::size_t i = 0; i < size; i++) {
            h = (h ^ ((const unsigned char *) data)[i]) * 16777619u;
        }
    };
    mix(&s.party_size, sizeof s.party_size);
    for (int c = std::max<int>(s.party_size, 1); c < 6; c++) {
        LoanMember m;
        if (kept != nullptr) {
            m = kept[c];
        } else {
            TakeMember(s, c, m);
        }
        mix(&m.max_hp, sizeof m.max_hp), mix(&m.hp, sizeof m.hp), mix(&m.next_hp, sizeof m.next_hp), mix(&m.life_step, sizeof m.life_step);
        mix(&m.ailment_frames, sizeof m.ailment_frames), mix(&m.drink_next, sizeof m.drink_next), mix(&m.drink_step, sizeof m.drink_step);
        mix(&m.ailments, sizeof m.ailments), mix(&m.skill_owned, sizeof m.skill_owned), mix(&m.defense, sizeof m.defense);
        mix(&m.unk_8A74, sizeof m.unk_8A74), mix(&m.unk_8A8C, sizeof m.unk_8A8C), mix(&m.water_max, sizeof m.water_max);
        mix(&m.water_now, sizeof m.water_now), mix(&m.thirst_damage, sizeof m.thirst_damage), mix(&m.equipped, sizeof m.equipped);
        mix(m.weapons, sizeof m.weapons);
    }
    return h;
}

} // namespace

// The loans' state (in the state set, build\snapshot-allow.txt: a joiner or a resync takes the host's, so a story join's put-back
// writes alike on every copy). Reset at each start (a slot's load, the lobby's open).
struct DebugLoans {
    int        taken;     // the snapshot was taken (this start)
    int        loaned;    // members loaned this start (bit per member)
    int        cur_chara; // the save's player at the snapshot
    LoanMember member[6]; // each member's own data at the snapshot
};
DebugLoans g_debug_loans = {};
COOP_SHARED(g_debug_loans);

bool DebugUnlock() {
    // DC_COOP_MUTATE=debugunlock_always (the debug-off control's twin): lent with debug mode off too.
    return Enabled() && (dc::platform::ConfigGet().debug_mode || Mutated("debugunlock_always")) && !Mutated("debugunlock_off");
}

namespace {

bool StandInEligible(const CUserStatus *status, int c) {
    return status->party_size <= 1 && c == CHARA_XIAO; // (Pickable's stand-in: a party of one lends Xiao, debug or not)
}

// Member c's weapons and equipped slot put back as the save had them: each loan-marked weapon gives way to the snapshot's slot;
// any other (the story's grant, a weapon the game gave) stays; the equipped slot is the snapshot's while it holds a weapon, else
// an unmarked starting weapon's (the story's), else none.
void PutBackWeapons(CUserStatus *status, int c, const LoanMember &was) {
    for (int slot = 0; slot < 11; slot++) {
        if (LoanMarked(status->chara_weapons[c][slot])) {
            status->chara_weapons[c][slot] = was.weapons[slot];
        }
    }
    s8 equipped = was.equipped;
    if (!(equipped >= 0 && equipped < 11 && status->chara_weapons[c][equipped].item_no > 0)) {
        for (int slot = 0; slot < 10; slot++) {
            if (IsStarter(c, status->chara_weapons[c][slot].item_no)) {
                equipped = (s8) slot;
                break;
            }
        }
    }
    status->equipped_weapon_slot[c] = equipped;
}

void PutBackMember(CUserStatus *status, int c, const LoanMember &m, bool weapons) {
    status->max_hp[c] = m.max_hp;
    status->hp[c] = m.hp;
    status->next_hp[c] = m.next_hp;
    status->life_step[c] = m.life_step;
    status->ailment_frames[c] = m.ailment_frames;
    status->drink_next[c] = m.drink_next;
    status->drink_step[c] = m.drink_step;
    status->ailments[c] = m.ailments;
    status->skill_owned[c] = m.skill_owned;
    status->defense[c] = m.defense;
    status->unk_8A74[c] = m.unk_8A74;
    status->unk_8A8C[c] = m.unk_8A8C;
    status->water_max[c] = m.water_max;
    status->water_now[c] = m.water_now;
    status->thirst_damage[c] = m.thirst_damage;
    if (weapons) {
        PutBackWeapons(status, c, m);
    }
}

// The loan's starting weapon (as retail's debug gives one: GetItem of the starting weapon, equipped), marked; once its mark is
// gone (the game rebuilds a weapon from its data when it breaks, is repaired or built up), the one held is marked again.
void ArmLoan(CDngStatusData *status, int c) {
    WEAPON_HAVE *weapons = status->chara_weapons[c];
    int          hold = -1;

    for (int slot = 0; slot < 11; slot++) {
        if (weapons[slot].item_no > 0 && LoanMarked(weapons[slot])) {
            return;
        }
        if (hold < 0 && slot < 10 && IsStarter(c, weapons[slot].item_no)) {
            hold = slot;
        }
    }
    const int equipped = status->equipped_weapon_slot[c];
    if (equipped >= 0 && equipped < 10 && weapons[equipped].item_no > 0) {
        hold = equipped;
    }
    if (hold < 0) {
        const int overflow = status->overflow_flag;
        status->GetItem(StarterWeapon(c), 0);
        status->overflow_flag = overflow;
        for (int slot = 0; hold < 0 && slot < 10; slot++) {
            if (IsStarter(c, weapons[slot].item_no)) {
                hold = slot;
            }
        }
        if (hold < 0) {
            return;
        }
        std::printf("coop-debugunlock: member %d (not joined) lent its starting weapon %d (slot %d)\n", c, weapons[hold].item_no, hold);
    }
    std::memcpy(weapons[hold].unk_F4, kLoanMark, sizeof kLoanMark);
    status->equipped_weapon_slot[c] = (s8) hold;
}

} // namespace

bool DebugLoaned(const CUserStatus *status, int chara) {
    return status != nullptr && chara > 0 && chara < 6 && chara >= status->party_size && !StandInEligible(status, chara) && DebugUnlock();
}

bool MemberAvailable(const CUserStatus *status, int chara) {
    return status != nullptr && chara >= 0 && chara < 6 && (chara < status->party_size || DebugLoaned(status, chara));
}

namespace {

// The snapshot: every member's own data as status has it, a loan's weapon never in it (a snapshot taken from a game a loan already
// armed, as a menu's local load before its resync steps the world it left, keeps the loan's slot as the empty slot it was).
void TakeLoanSnapshot(const CUserStatus &status, const char *why) {
    g_debug_loans.taken = 1;
    for (int m = 0; m < 6; m++) {
        TakeMember(status, m, g_debug_loans.member[m]);
        for (WEAPON_HAVE &weapon : g_debug_loans.member[m].weapons) {
            if (LoanMarked(weapon)) {
                weapon = WEAPON_HAVE{};
                weapon.item_no = -1;
                g_debug_loans.member[m].equipped = -1;
            }
        }
    }
    std::printf("coop-debugunlock: the save's own data of the members not joined kept aside (%s, party %d, digest %08x)\n", why,
                (int) status.party_size, NotJoinedDigest(status, g_debug_loans.member));
}

} // namespace

void DebugLoansReset(const char *why, int save_player, const CUserStatus *loaded) {
    if (g_debug_loans.taken != 0) {
        std::printf("coop-debugunlock: loans reset (%s)\n", why);
    }
    g_debug_loans = DebugLoans{};
    g_debug_loans.cur_chara = save_player;
    // coop-debugunlock: a slot's load keeps the loaded save's own data aside at once (with debug mode on): a menu's load is this copy's
    // alone until its resync, and the world it steps meanwhile is the one it left, the loans in it.
    if (loaded != nullptr && DebugUnlock()) {
        TakeLoanSnapshot(*loaded, why);
    }
}

// Each tick (StandInWeaponStep, town and dungeon), on every copy alike (party status and the session's debug mode only).
void DebugLoanStep(CDngStatusData *status) {
    // The story took a loaned member (its party count grew past them): their own data back as the save had it, the loan's weapons
    // out; the story's own grant (its starting weapon) stays, and from here they are the story's.
    for (int c = 1; c < 6; c++) {
        if ((g_debug_loans.loaned & (1 << c)) != 0 && c < status->party_size) {
            g_debug_loans.loaned &= ~(1 << c);
            PutBackMember(status, c, g_debug_loans.member[c], true);
            std::printf("coop-debugunlock: member %d joined in the story: the loan's data put back, the story's kept (weapon slot %d)\n", c,
                        (int) status->equipped_weapon_slot[c]);
        }
    }
    for (int c = 1; c < 6; c++) {
        if (!DebugLoaned(status, c)) {
            continue;
        }
        if (g_debug_loans.taken == 0) {
            TakeLoanSnapshot(*status, "before the first loan");
        }
        g_debug_loans.loaned |= 1 << c;
        ArmLoan(status, c);
    }
}

} // namespace coop

int CoopPartyOpen(const CUserStatus *status) {
    return status == nullptr ? 0 : coop::DebugUnlock() ? 6 : status->party_size;
}

bool CoopDebugLoans() {
    return coop::DebugUnlock();
}

// The save image (memorycardaccess.cpp's BuildImage, every save: a slot, the autosave, the link's): the loans taken out, so a
// debug session's save holds the save's own story and party (party_size is never changed by a loan) and its members as they were.
void CoopDebugLoanScrub(CSaveData *image) {
    using namespace coop;
    CDngStatusData *status = image != nullptr ? image->GetDngStatus() : nullptr;

    if (status == nullptr) {
        return;
    }
    if (coop::Mutated("debugunlock_leak")) { // (the twin: the image as it stands, said with its digest)
        std::printf("coop-debugunlock: the save written without the loans (twin: as it stands, party %d, player %d, digest %08x, kept aside %08x)\n",
                    (int) status->party_size, (int) status->cur_chara, NotJoinedDigest(*status), NotJoinedDigest(*status, g_debug_loans.member));
        return;
    }
    int put = 0;
    for (int c = 1; c < 6; c++) {
        const bool loaned = (g_debug_loans.loaned & (1 << c)) != 0; // (joined since, not yet put back in the game: put back here too)
        bool       marked = false;
        for (const WEAPON_HAVE &weapon : status->chara_weapons[c]) {
            marked = marked || LoanMarked(weapon);
        }
        if (loaned && g_debug_loans.taken != 0) {
            PutBackMember(status, c, g_debug_loans.member[c], true);
            put++;
        } else if (marked) { // (no snapshot on this copy: the loan's weapons out all the same)
            for (WEAPON_HAVE &weapon : status->chara_weapons[c]) {
                if (LoanMarked(weapon)) {
                    weapon = WEAPON_HAVE{};
                    weapon.item_no = -1;
                }
            }
            status->equipped_weapon_slot[c] = -1;
            put++;
        }
    }
    const int cur = status->cur_chara;
    if (cur > 0 && cur < 6 && cur >= status->party_size && (g_debug_loans.loaned & (1 << cur)) != 0) {
        const int was = g_debug_loans.cur_chara >= 0 && g_debug_loans.cur_chara < status->party_size ? g_debug_loans.cur_chara : CHARA_TOAN;
        std::printf("coop-debugunlock: the save's player %d (loaned) saved as %d\n", (int) status->cur_chara, was);
        status->cur_chara = (s8) was;
        put++;
    }
    if (put > 0 || g_debug_loans.taken != 0) {
        std::printf("coop-debugunlock: the save written without the loans (%d put back, party %d, player %d, digest %08x, kept aside %08x)\n", put,
                    (int) status->party_size, (int) status->cur_chara, NotJoinedDigest(*status), NotJoinedDigest(*status, g_debug_loans.member));
    }
}

namespace coop {

// coop-fx51b (tests; v-standin-weapon on a fixture): DC_COOP_TEST_STANDIN_REGRANT=1: once a state fixture is put back,
// the stand-in's co-op weapon comes out and GrantStandInWeapon gives it again, as a fresh party's partner load does. The
// fixture was taken with the grant in its save already, so without this a row starting from it (and its standin_weapon
// twin, no grant) would see the maker's grant, not its own. The host alone, before its checkpoint: a joiner takes it.
// DC_COOP_TEST_STANDIN_UNARMED=1 (coop-standinunarmed): every weapon of hers taken out (the fixture's member holds her own,
// unmarked) and none given, so she starts with no weapon of her own (Jep's save), on each copy that loads the fixture.
void StandInRegrantAfterLoad() {
    BodyScope pair(coop::OwnOrBesideSlot()); // (R3 lane D, Jep 11-28: the pair partner's stand-in, the body the test's state load gives one)
    const bool unarmed = TestEnvOn("DC_COOP_TEST_STANDIN_UNARMED");

    if ((!TestEnvOn("DC_COOP_TEST_STANDIN_REGRANT") && !unarmed) || UserStatus == nullptr || CurBody().loaded_chara <= 0) {
        return;
    }

    CDngStatusData *status = (CDngStatusData *) UserStatus;
    const int       chara = CurBody().loaded_chara;
    int             removed = 0;

    for (int slot = 0; slot < 10; slot++) {
        WEAPON_HAVE &weapon = status->chara_weapons[chara][slot];

        if (weapon.item_no > 0 && (unarmed || StandInMarked(weapon))) {
            if (status->equipped_weapon_slot[chara] == slot) {
                status->equipped_weapon_slot[chara] = -1;
            }
            std::memset(&weapon, 0, sizeof weapon);
            removed++;
        }
    }

    std::printf("coop: test: stand-in %d's co-op weapon taken out after the state load (%d), %s\n", chara, removed,
                unarmed ? "left unarmed" : "given again");
    if (unarmed) {
        status->equipped_weapon_slot[chara] = -1;
    } else {
        GrantStandInWeapon(chara);
    }
    ReloadWeapon();
}

// How many of its starting weapon (either model) a member holds, for the test log.
int StarterCopies(int chara) {
    int count = 0;

    for (int slot = 0; chara > 0 && chara < 6 && slot < 10; slot++) {
        count += IsStarter(chara, UserStatus->chara_weapons[chara][slot].item_no) ? 1 : 0;
    }

    return count;
}

// A new floor (another floor number, or GameInit emptied the partner's block): nobody arrives lying
// down. The down counts and the revive are dropped, a stand-in's pool is full again, and a member the
// party status still has at no life (the game refills it on the way out; this is the backstop) gets up
// with a quarter, as the timer would give it. CoopStep calls it each tick before PickPartner.
void NewFloorCheck() {
    LintSite site("floor check"); // (R3 S11: the reader's name on the runtime lint's lines)

    if (Mutated("floor")) {
        return;
    }
    // R3 S11 (lane D, Jep 11-29): not on the game's player's own slot (ResidentPlayer(), by number: a host-less group's copies, player 2
    // the game's player and the pair partner on each; a joiner's copy apart): its body is the globals, its slot a record no step keeps,
    // and the game's own floor start stands its member up. Its stale record read as a new floor and could top up the game's player's
    // member from it (the runtime scope lint: NewFloorCheck, Life, MaxLife at the group gate). DC_COOP_MUTATE=floor_check_resident (twin):
    // checked, as before.
    const bool own_slot = coop::ScopeIsResident();

    if (own_slot && !Mutated("floor_check_resident")) {
        return;
    }

    int key = selectMapNo * 256 + UserStatus->cur_floor;

    if (key == CurBody().floor && !(CurBody().chara != nullptr && BlockEmpty())) {
        return;
    }

    bool was_down = CurBody().down > 0;
    int  chara = CurBody().loaded_chara;

    CurBody().floor = key;
    CurBody().down = 0;
    CurOwn().revive = 0;
    CurBody().invincible = 0;
    for (int &life : CurBody().stand_in_life) {
        life = -1;
    }

    for (int &left : CurBody().down_left) {
        left = 0;
    }

    if (chara < 0) {
        return;
    }

    if (OwnLife(chara) && UserStatus->hp[chara] <= 0) {
        UserStatus->AddNowLife(chara, (s16) std::max(1, UserStatus->max_hp[chara] / 4), 0.0f);
    }

    if (was_down && CurBody().chara != nullptr) {
        PlayMotion(0, 0);
    }

    std::printf("coop: floor %d, partner standing%s, life %d/%d%s\n", (int) UserStatus->cur_floor, was_down ? " (was down)" : "", Life(), MaxLife(),
                own_slot ? " (the game's player's own slot)" : "");
}

// Loads the partner's pack into its own arena and texture block, as LoadChara2 loads the player's
// into CharaModelBuffer and block 0x11, then its weapon, without Xiao's raised hand. A swap (another
// member on the same floor) puts the new one where the old one stood; otherwise it starts beside the
// player.
bool Load(int chara) {
    if (CurBody().chara == nullptr) {
        CurBody().chara = new CCharacter();
        CurBody().tex_anime = new CTexAnimeData[64];
        CurBody().pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        CurBody().model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }

    int size = 0;

    if (LoadFile(const_cast<char *>(charaNameTbl[chara]), CurBody().pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "coop: cannot load %s\n", charaNameTbl[chara]);
        return false;
    }

    // An empty block means GameInit ran; either that or another floor number means a new floor.
    bool          floor_load = BlockEmpty();
    int           was_loaded = CurBody().loaded_chara;
    const int     was_floor = CurBody().load_floor; // (coop-six6 C3: the floor it stood on, before this load)
    bool          swap =CurBody().loaded_chara >= 0 && CurBody().loaded_chara != chara && !floor_load &&
                         CurBody().load_floor == selectMapNo * 256 + UserStatus->cur_floor;
    sceVu0FVECTOR stood;
    sceVu0FVECTOR rotation = {0.0f, 0.0f, 0.0f, 0.0f};

    if (swap) {
        sceVu0CopyVector(stood, CurBody().pos);
        CurBody().chara->frame->GetRotation(rotation);
    }

    // What the load empties that is not a character's (c0..): a floor's texture in the partner's block (v-partner-block).
    for (const CTexture &texture : TexManager.textures) {
        if (texture.name[0] != 0 && (texture.block == PartnerTextureBlock() || texture.block == PartnerWeaponBlock()) &&
            std::strncmp(texture.name, "c0", 2) != 0) {
            std::printf("coop: the partner's load empties %s (block %d), not the partner's\n", texture.name, texture.block);
        }
    }

    TexManager.DeleteTextureBlock(PartnerTextureBlock());
    TexManager.DeleteTextureBlock(PartnerWeaponBlock());
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();

    // towncrash: the town body's model lived in this arena too; it goes with what this load writes over it (coop_town.cpp).
    TownModelArenaTaken(CurBody().model);

    CurBody().arena.base = CurBody().model;
    CurBody().arena.buffer = CurBody().model;
    CurBody().arena.used = 0;
    CurBody().arena.limit = kModelQuads;

    CCharacter *partner = CurBody().chara;

    partner->Initialize();

    for (int i = 0; i < 64; i++) {
        CurBody().tex_anime[i].Initialize();
    }

    partner->InitializeTexAnime(CurBody().tex_anime, 64);
    partner->LoadPackData2(CurBody().pack, (char *) "base.cfg", &CurBody().arena, PartnerTextureBlock(), &CurBody().arena, 0);
    coop::FacesPrepare(); // coop-faces: the face sheets with a body's load, once

    if (partner->frame == nullptr) {
        std::fprintf(stderr, "coop: %s has no model\n", charaNameTbl[chara]);
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = true;
    attr.clip_enable = false;
    attr.program_option = 0;
    partner->frame->SetAttr(attr, 1, 4);
    // Footsteps, by the ground under the partner (Walk). The motions' own sound events stay off: they are
    // the character's voice, from the bank of the character in control.
    partner->FootSoundEnable(CoopMutate("no_sfx") ? 0 : 1);
    partner->EventEnable(0);

    // Each member keeps its own down count; the one left goes on counting in StepDown.
    if (CurBody().loaded_chara != chara) {
        if (CurBody().loaded_chara >= 0) {
            CurBody().down_left[CurBody().loaded_chara] = CurBody().down;
        }

        CurBody().down = CurBody().down_left[chara];
        CurBody().down_left[chara] = 0;
        CurOwn().revive = 0;
    }

    CurBody().load_floor = selectMapNo * 256 + UserStatus->cur_floor;
    if (CurBody().load_floor != was_floor) {
        CurBody().ground[3] = 0.0f; // v03-cavefall: a new floor: no ground known on it yet
    }
    CurBody().loaded_chara = chara;
    CurBody().ex_chara = -1;
    CurBody().busy = 0;
    CurBody().motion = -1;
    CurBody().attacking = false;

    for (Shot &shot : CurBody().shots) {
        shot.life = 0;
    }

    // coop-p2eyehand: her first-person view's raised hand, as GameInit loads the player's CharaHand from his own pack (Xiao's and
    // Ruby's hand_up.cfg, clipped, into CharaModelBuffer with the body's textures): here into her arena just above her body, below
    // the weapon's mark, its textures her body's block. DC_COOP_MUTATE=p2_no_hand (twin): no hand loaded, as before.
    CurBody().hand_loaded = false;
    CurBody().hand_motion = -1;
    CurBody().held_out = false;
    if ((chara == CHARA_XIAO || chara == CHARA_RUBY) && !Mutated("p2_no_hand")) {
        if (CurBody().hand == nullptr) {
            CurBody().hand = new CCharacter();
        }

        CFrameAttr hand_attr;

        hand_attr.clip_enable = true;
        hand_attr.unk_09 = 0;
        CurBody().hand->Initialize();
        CurBody().hand->LoadPackData(CurBody().pack, (char *) "hand_up.cfg", &CurBody().arena, &CurBody().arena, nullptr);
        if (CurBody().hand->frame != nullptr) {
            CurBody().hand->frame->SetAttr(hand_attr, 1, 0);
            CurBody().hand_loaded = true;
            if (TestEnvOn("DC_COOP_TEST_P2_EYE") && CurBody().hand->motion_type.motion_info != nullptr) { // (x-p2-eye: the hand's motions)
                for (int m = 0; m < 48; m++) {
                    const MOTION_INFO &info = CurBody().hand->motion_type.motion_info[m];
                    if (info.end > info.start && info.start >= 0) {
                        std::fprintf(stderr, "coop: test: p%d hand motion %d frames %d-%d\n", TestJoinerPlayer(), m, (int) info.start, (int) info.end);
                    }
                }
            }
        }
        std::printf("coop: P2 %s hand %s, arena %d\n", charaNameTbl[chara], CurBody().hand_loaded ? "loaded" : "has no model", CurBody().arena.used);
    }

    CurBody().weapon_mark = CurBody().arena.used;
    GrantStandInWeapon(chara);
    LoadWeapon(chara);

    if (swap) {
        sceVu0CopyVector(CurBody().pos, stood);
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        partner->frame->SetPosition(CurBody().pos);
        partner->frame->SetRotation(0.0f, rotation[1], 0.0f);
        partner->SetPosition(CurBody().pos);
        partner->SetRotation(0.0f, rotation[1], 0.0f);
        // v03pt-effects (classes review C'): retail's change of character ends with a white flash and its sparkle sound
        // (movechara.cpp GAME_TASK_CHARA_CHANGED: setUnitAmbientAnime(90, 1, 250, 250, 250) + SE_SPARKLE); a body's swap had
        // neither. On its own pulse, the sound its player's. (Retail's ceffe_s sparkle model, NewChangeFx, is one model drawn
        // at the game's player: not drawn at a body.) DC_COOP_MUTATE=swap_sparkle_off (twin): none, as before.
        if (!Mutated("swap_sparkle_off")) {
            present::Scope swapper(present::For{coop::BodyPlayerNo().n()}, COOP_PRESENT_HERE);
            swapper.MayStep();
            PulseSet(PulseOwner(), 90.0f, 1.0f, 250.0f, 250.0f, 250.0f);
            SndSePlay(SE_SPARKLE, -1, 0);
            std::printf("coop: P%d's swap sparkle, member %d -> %d\n", coop::BodyPlayerNo().n(), was_loaded, chara);
            SparkleStart(coop::BodyPlayerNo().n()); // v03pt-fx2: and retail's sparkle model at the body
        }
    } else if (CurOwn().arrive_floor == CurBody().load_floor) {
        // coop-cutscenejoin: she joined his floor by his state: where she came onto it (CoopWorldsArriverStand), once.
        CurOwn().arrive_floor = -100;
        CurBody().pos[0] = CurOwn().arrive_pos[0];
        CurBody().pos[1] = CurOwn().arrive_pos[1];
        CurBody().pos[2] = CurOwn().arrive_pos[2];
        CurBody().pos[3] = 1.0f;
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        partner->frame->SetPosition(CurBody().pos);
        partner->frame->SetRotation(0.0f, CurOwn().arrive_yaw, 0.0f);
        partner->SetPosition(CurBody().pos);
        partner->SetRotation(0.0f, CurOwn().arrive_yaw, 0.0f);
        std::fprintf(stderr, "coop: P%d placed where it arrived at (%.0f %.0f %.0f)\n", coop::BodyPlayerNo().n(), CurBody().pos[0], CurBody().pos[1], CurBody().pos[2]);
    } else if ((was_loaded >= 0 || !Mutated("group_word_unloaded")) && was_floor == selectMapNo * 256 + UserStatus->cur_floor &&
               (NetplayGroupPastTwo() || (NetplayHostTakesGroupState() && !Mutated("group_replay_placed"))) && !Mutated("group_reload_placed")) {
        // coop-six6 (C3, the floor rejoin): a body loaded again on the floor it already stands on (its block emptied, a member's change at a
        // player's rejoin) keeps its place, the group's state set's, on every copy. Placed beside player 1 again, each copy put it where its own
        // spot search found room: players 2 and 3 stacked on one spot on the group's copies, player 2 elsewhere on player 3's (459 against 483).
        // A pair keeps the floor rule as before. DC_COOP_MUTATE=group_reload_placed (twin): placed beside player 1, as before.
        // (coop-zonegroups: and player 1's copy replaying the ticks of the group whose state it took, its own set still him alone: player 3's body,
        // loaded there since coop-zg-door, was placed beside player 2 on his copy alone, OUT OF SYNC. DC_COOP_MUTATE=group_replay_placed (twin))
        // coop-forestback: loaded before or not: the floor kept in its record is the one its place is on (a record with no place on it says none), and the
        // group's word for where it stands (ApplySeatStand) comes before its first load where player 1 linked with another player first: placed
        // beside player 1, it stood on that other player. DC_COOP_MUTATE=group_word_unloaded (twin): a body loaded before alone, as before.
        partner->frame->SetPosition(CurBody().pos);
        partner->SetPosition(CurBody().pos);
        std::fprintf(stderr, "coop: player %d's body loaded again on its floor: it stays at (%.0f %.0f %.0f)\n", coop::BodyPlayerNo().n(), CurBody().pos[0], CurBody().pos[1],
                     CurBody().pos[2]);
    } else {
        PlaceBesidePlayer(was_loaded < 0 ? "load: first" : floor_load ? "load: new floor" : "load: floor changed");
    }

    // A member with no life left in the party status comes in lying down.
    if (CurBody().down == 0 && OwnLife(chara) && UserStatus->hp[chara] <= 0) {
        CurBody().down = kDownTicks;
    }

    if (CurBody().down > 0) {
        PlayMotion(kDownMotion, 2);
    }

    int steps = 0;

    for (const CHARA_FOOT_SOUND &sound : partner->foot_sound) {
        steps += sound.frame >= 0;
    }

    std::printf("coop: partner %d (%s), %d quadwords, %d footsteps\n", chara, charaNameTbl[chara], CurBody().arena.used, steps);
    TownBodyAfterFloorLoad(); // towncrash
    return true;
}

// coop-joinvisuals (Jep's 2026-10-27 run: P1 joined her floor and saw only her shadow): this copy's partner, loaded on its own
// floor before the join, kept its model while the state set brought her copy's texture table, whose partner entries named
// pixels at her copy's addresses. As the town does (CoopTownSnapshotTexturesOut / Applied): those entries out before the
// registry is made again, her model loaded again after it. DC_COOP_MUTATE=partner_stale_tex (twin): left as it was.
void PartnerSnapshotTexturesOut() {
    GapStandInSnapshotOut(); // coop-v03pt2-g16
    if (Mutated("partner_stale_tex")) {
        return;
    }
    // (coop-onepath S2: every joiner's body, each its own blocks (slot 1's the game's fixed 0x34/0x35); it was player 2's alone, slot 1)
    // coop-residentscope (12-03, the scope LINT's "resident's body read in its own scope" after a state set in her joined floor scene):
    // a joiner that is the game's player (player 2 in her scene, ResidentPlayer(); player 3 on its own copy) has no body: its slot is
    // the game's player's, its body the globals. Every other joiner's slot, none for the game's player. DC_COOP_MUTATE=snapshot_out_slot_two
    // (twin): every joiner's slot by number, the game's player's too, as before.
    static const bool old = Mutated("snapshot_out_slot_two");

    for (const coop::PlayerNum joiner : coop::Joiners()) {
        BodyScope body(joiner.slot());

        if ((old || !ScopeIsResident()) && CurBody().chara != nullptr) {
            TexManager.DeleteTextureBlock(PartnerTextureBlock());
            TexManager.DeleteTextureBlock(PartnerWeaponBlock());
        }
    }
    TexManager.CleanUpTextureList();
}

// coop-keydoor (Jep's 2026-10-27 run: "Interacting with this bone key door breaks the use item hud for P1, who is the joiner";
// x-floor-join -BoneDoor showed his HUD's pictures gone from the merge on, door or no door: the hearts, water drops, quick-use
// cells, floor badge, weapon icon and both faces). Pictures entered from a file read into a load buffer or a buffer of the mod's
// own (not in the state set) came with the host's texture table in the join's state set: the re-key could not carry their pixels
// and made placeholders (blank pictures) of the ones this copy had not entered itself, and their loaders, finding the names in
// the table, never entered them again. They are:
//   itempack   the HUD's sheet (hearts, drops, cells, badge, frames), a fixed picture the dungeon's start enters from
//              itempack.img; a joiner that took the state set in its arrival never ran that start.
//   0x43       coop_hud's icon sheets (wepicon, itemicon) from itemlst.img.
//   0x44       coop_wheel's faces and element icons (quickchara, wepicon) from quickchr.pac's quickchr.img (CoopWheelBank).
// Each file is entered again here and each picture it enters moved onto the table's entry of its name (its keys), the new entries
// emptied and the manager's counters put back, so the table stays the host's (a picture loaded fresh at a key of this copy's own
// drew nothing on the joiner's HUD: its faces, tried that way first). The ring's effect (0x42) and the key picker's window (0x45)
// load lazily where their blocks are empty, so those blocks just go. The HUD's item cells are filled again once the icon sheet
// is back. DC_COOP_MUTATE=hudstale (twin): all left as the re-key leaves them.
namespace {

// Enters a file's pictures again (enter) and moves each onto the table's entry of the same name and block. The pictures moved.
template <typename Enter>
int ReloadAtTableKeys(int block, Enter enter) {
    bool                used[kTextureCount];
    const CTextureBlock kept = block >= 0 && block < 72 ? TexManager.blocks[block] : CTextureBlock{};
    const int           fix = TexManager.vram_fix;
    const int           buffer_used = TexManager.buffer_used;
    const int           texture_max = TexManager.texture_max;
    int                 moved = 0;

    for (int i = 0; i < kTextureCount; i++) {
        used[i] = TexManager.textures[i].name[0] != 0;
    }

    enter();

    for (int i = 0; i < kTextureCount; i++) {
        CTexture &fresh = TexManager.textures[i];

        if (used[i] || fresh.name[0] == 0) {
            continue;
        }

        const sceGsTex0 keys = *reinterpret_cast<const sceGsTex0 *>(&fresh.tex0);
        bool            done = false;

        for (int j = 0; j < kTextureCount && !done; j++) {
            CTexture &old = TexManager.textures[j];

            if (used[j] && old.block == fresh.block && std::strcmp(old.name, fresh.name) == 0) {
                const sceGsTex0 &at = *reinterpret_cast<const sceGsTex0 *>(&old.tex0);

                done = dc::render::PortMoveKeys(keys.TBP0, at.TBP0, keys.CBP, at.CBP);
                // coop-rekeyptrs (the in-game lobby's Rockanoff row crashed in its texture hook, now and then and on some builds alone): the table's
                // entry kept the pixel and palette pointers of the copy the state set came from (the state's maker, the host), addresses in
                // another process; only the keys moved. Nothing of this copy's lived there (a heap walk: in no allocated block), and whether the
                // page was mapped at all here was the heap's chance: a read through them (the lobby's texture hook hashes every picture's
                // pixels) faulted when it was not. The keys stay the host's (the HUD draws by them); the pixels are this copy's own, as it just
                // entered them. DC_COOP_MUTATE=rekey_pointers_kept (twin): the host's addresses kept, as before.
                if (done && !Mutated("rekey_pointers_kept")) {
                    for (int level = 0; level < 4; level++) {
                        old.image[level] = fresh.image[level];
                    }
                    old.clut = fresh.clut;
                }
                // Test hook (DC_COOP_TEST_REKEY_TRACE=1): whether the table's entry now names this copy's own pixels and palette.
                if (static const bool trace = TestEnvOn("DC_COOP_TEST_REKEY_TRACE"); trace && done) {
                    std::fprintf(stderr, "coop: test: rekeyed %s (block %d): the table's entry names this copy's pixels %d palette %d\n", old.name,
                                 (int) old.block, old.image[0] == fresh.image[0] ? 1 : 0, old.clut == fresh.clut ? 1 : 0);
                }
            }
        }

        if (!done) {
            dc::render::PortReleaseKey(keys.TBP0);
            if (keys.CBP != 0) {
                dc::render::PortReleaseKey(keys.CBP);
            }
        }
        moved += done ? 1 : 0;
        fresh.Initialize();
    }

    if (block >= 0 && block < 72) {
        TexManager.blocks[block] = kept;
    }
    TexManager.vram_fix = fix;
    TexManager.buffer_used = buffer_used;
    TexManager.texture_max = texture_max;
    return moved;
}

bool TableHasBlock(int block) {
    for (const CTexture &texture : TexManager.textures) {
        if (texture.name[0] != 0 && texture.block == block) {
            return true;
        }
    }

    return false;
}

} // namespace

void DrawBlocksSnapshotApplied() {
    if (Mutated("hudstale")) {
        return;
    }

    TexManager.DeleteTextureBlock(0x42);
    TexManager.DeleteTextureBlock(0x45);
    CoopHudIconsAgain();

    COOP_LOCAL_FN(own) static std::vector<u_long128> file;
    // (64-byte aligned, as the loaders' own buffers)
    auto data = [] { return reinterpret_cast<u_char *>(file.data()) + (64 - reinterpret_cast<std::uintptr_t>(file.data()) % 64) % 64; };

    file.assign((512 * 1024 + 64) / sizeof(u_long128), u_long128{});

    int  size = 0;
    char itempack[] = "itempack.img";
    char icons[] = "itemlst.img";

    if (mode == GAME_MODE_DUNGEON && TexManager.GetTexture((char *) "itempack", -1) != nullptr &&
        (size = LoadFileMenuData(itempack, reinterpret_cast<unsigned int *>(data()))) > 0) {
        const int moved = ReloadAtTableKeys(-1, [&] { TexManager.EnterIMGFile(data(), -1, 0, 0); });
        std::fprintf(stderr, "coop: after the state set: the HUD sheet (itempack.img) entered again, %d picture(s) at the table's keys\n", moved);
    }

    if (TableHasBlock(0x43) && (size = LoadFileMenuData(icons, reinterpret_cast<unsigned int *>(data()))) > 0) {
        LOADTEXTURE_INFO2 table[2] = {{(char *) data(), 0x43, 0}, {nullptr, 0, 0}};
        const int         moved = ReloadAtTableKeys(0x43, [&] { TexManager.LoadTextureBlockEX(0x43, table); });
        HudIconSheetEntered();
        std::fprintf(stderr, "coop: after the state set: the HUD's icon sheets (itemlst.img) entered again, %d picture(s) at the table's keys\n", moved);
    }

    if (u_char *bank = TableHasBlock(kWheelTextureBlock) ? CoopWheelBank() : nullptr; bank != nullptr) { // (coop-p2controls: retail's bank)
        LOADTEXTURE_INFO2 table[2] = {{(char *) bank, kWheelTextureBlock, 0}, {nullptr, 0, 0}};
        const int         moved = ReloadAtTableKeys(kWheelTextureBlock, [&] { TexManager.LoadTextureBlockEX(kWheelTextureBlock, table); });
        CoopWheelSheetNote("state set apply (rekeyed to the table)");
        std::fprintf(stderr, "coop: after the state set: the faces (quickchr.img) entered again, %d picture(s) at the table's keys\n", moved);
    }
}

// coop-p2eyehand: a character's motion clock into a BodyKept and back (the hand's and its slingshot's, PartnerMotionTake and
// PartnerSnapshotApplied; the body's own has its yaw and place besides, written out there).
static void HandMotionTake(const CCharacter &c, Partner::BodyKept &m) {
    const MOTION_STATE &state = c.motion_type.state;

    m.set = true;
    m.no = c.motion_no;
    m.flags = c.motion_flags;
    m.speed = c.motion_speed;
    m.time = state.time;
    m.blend = state.blend;
    m.blend_step = state.blend_step;
    m.frame = state.frame;
    m.next_frame = state.next_frame;
    m.asked = state.motion_no;
    m.playing = state.playing_no;
    m.blending = state.blending;
}

static void HandMotionPut(CCharacter &c, const Partner::BodyKept &m) {
    if (!m.set) {
        return;
    }
    MOTION_STATE &state = c.motion_type.state;

    c.motion_no = m.no;
    c.motion_flags = m.flags;
    c.motion_speed = m.speed;
    state.time = m.time;
    state.blend = m.blend;
    state.blend_step = m.blend_step;
    state.frame = m.frame;
    state.next_frame = m.next_frame;
    state.motion_no = m.asked;
    state.playing_no = m.playing;
    state.blending = m.blending;
}

// R3 S10 (Jep 11-28): the pair partner's body (NetplayPairPartner, alike on every copy), here and in PartnerMotionTake: both ran in no
// scope, so slot 1's (player 2's) whoever the pair partner was; with player 3 the pair partner a joiner's copy loaded its body again
// facing its own old way (the sender's facing and motion clock never taken), and the frame's turn parted the copies (test_pairstep's
// first row, OUT OF SYNC at its first checksum once every slot's frame is summed). DC_COOP_MUTATE=partner_motion_slot_two (twin):
// player 2's, as before.
static int PartnerMotionSlot() {
    return Mutated("partner_motion_slot_two") ? PlayerSlot(2) : PlayerSlot(coop::PairStepPlayer()); // pair: the twin's old body (R3 S11: the step's)
}

// coop-backonfloor (12-04, three players, OUT OF SYNC 70 ticks after player 1 came back to the floor players 2 and 3 stayed on: player 3's
// body slot alone apart on his copy): the set took the facing and motion clock of the pair partner's body alone, and loaded only that one
// again. Player 3's body, loaded again on the taking copy at its next step ("loaded again on its floor"), kept its place but faced the
// fresh frame's way, its motion started over; on the group's copies it faced where it had turned. Every body the set took goes on from its
// own (each slot's body_kept), the pair partner's as before. DC_COOP_MUTATE=body_kept_pair_only (twin): the pair partner's alone, as before.
static bool BodyKeptPairOnly() {
    return Mutated("body_kept_pair_only");
}

static void BodySnapshotApplied(bool pair_slot);

void PartnerSnapshotApplied() {
    coop::ResidentHintTick(); // (R3 S11: the lint's hint, the roles as the state set just applied has them: a joiner's merge)
    const int pair = PartnerMotionSlot();

    for (const coop::PlayerNum each : coop::Players()) {
        const int slot = each.slot();

        if (slot != pair && (BodyKeptPairOnly() || !g_bodies[slot].body_kept.set)) { // (a body the set took; the pair partner's always, as before)
            continue;
        }
        BodyScope scope(slot);
        LintSite  site("snapshot"); // (R3 S11: the reader's name on the runtime lint's lines)

        BodySnapshotApplied(slot == pair);
    }
}

static void BodySnapshotApplied(bool pair_slot) {

    // R3 S11 (lane D, Jep 11-29): the pair partner the game's player as the set has the roles (her floor's scene, joined: hers on every
    // copy, ResidentPlayer()): her body is the globals the set brought, her slot a record no step keeps and no sum reads (PlaysAsBody).
    // It loaded a body for that slot from its stale record (her copy's: the motion PartnerMotionTake took from it too). The sender takes
    // nothing for it either (PartnerMotionTake). DC_COOP_MUTATE=snapshot_resident_load (twin): loaded, as before.
    if (ScopeIsResident() && !Mutated("snapshot_resident_load")) {
        std::printf("coop: the state set's pair partner (player %d) is the game's player: no body loaded in its slot\n", coop::BodyPlayerNo().n());
        return;
    }
    const int chara = CurBody().loaded_chara;

    // Test hook (DC_COOP_TEST_NO_PARTNER_BODY=1; coop-stayerhello, x-floor-join-reverse-nobody): at its first state set this
    // copy has no partner body of its own, as his copy alone on her floor had (the old body is let go, not freed: a test's).
    if (COOP_LOCAL_FN(test) static bool done = false; pair_slot && !done && TestEnvOn("DC_COOP_TEST_NO_PARTNER_BODY") && CurBody().chara != nullptr) {
        done = true;
        CurBody().chara = nullptr;
        CurBody().tex_anime = nullptr;
        CurBody().pack = nullptr;
        CurBody().model = nullptr;
        std::printf("coop: test: no partner body here at the state set\n");
    }

    // coop-stayerhello (x-floor-join-reverse-start, OUT OF SYNC at the lockstep's first checksum): a copy with no partner body
    // of its own yet (his copy on the floor alone, her state taken) loads it here too. Left to its next frame's load, the body
    // went beside the player ("load: floor changed"), not where the state set has her. DC_COOP_MUTATE=partner_unloaded_skip
    // (twin): skipped, as before.
    if (Mutated("partner_stale_tex") || (CurBody().chara == nullptr && Mutated("partner_unloaded_skip")) || chara < 0 || chara > 5 ||
        UserStatus == nullptr) {
        return;
    }

    // The state set's fields are the pair's (the lockstep reads them): only the model, its arenas and what they hold are this
    // copy's own. The load's placing, motion and counters go back to the state set's.
    const Partner kept = CurBody();
    sceVu0FVECTOR facing = {0.0f, 0.0f, 0.0f, 0.0f};

    if (CurBody().chara != nullptr && CurBody().chara->frame != nullptr) {
        CurBody().chara->frame->GetRotation(facing);
    }
    std::printf("coop: partner %d loaded again for the floor's state set%s\n", chara, CurBody().chara == nullptr ? " (no body here before)" : "");
    std::fflush(stdout);
    if (!Load(chara)) {
        CurBody().loaded_chara = -1;
        return;
    }

    Partner &now = CurBody();
    Partner  fresh = now;

    now = kept;
    now.chara = fresh.chara;
    now.tex_anime = fresh.tex_anime;
    now.arena = fresh.arena;
    now.pack = fresh.pack;
    now.model = fresh.model;
    now.weapon = fresh.weapon;
    now.weapon_loaded = fresh.weapon_loaded;
    now.weapon_mark = fresh.weapon_mark;
    now.hand = fresh.hand; // coop-p2eyehand: the hand loaded with the body (its weapon in the body's hand until the next step)
    now.hand_loaded = fresh.hand_loaded;
    now.hand_motion = fresh.hand_motion;
    now.held_out = fresh.held_out;
    now.ex_pack = fresh.ex_pack;
    now.ex_model = fresh.ex_model;
    now.ex_arena = fresh.ex_arena;
    now.ex_chara = fresh.ex_chara; // (the chest motions went with the old model)
    ArrivalSnapshotApplied();

    // coop-p1follows (w-town-apart -P1Follows, OUT OF SYNC at the merge's first checksum): the body goes on from the sender's
    // motion clock and facing. Restarted at its first frame, a swing under way at the take reached its blow (StepAttack: 0.4
    // of the motion's length) ticks later here: her Xiao's shot and its weapon wear on her copy only; faced as this copy's old
    // body faced, her shot flew another way (Shoot reads the body's yaw). DC_COOP_MUTATE=partner_motion_restart (twin): this
    // copy's own facing and a restart, as before.
    const Partner::BodyKept &m = kept.body_kept;
    const bool               go_on = m.set && m.no >= 0 && !Mutated("partner_motion_restart");
    const float              yaw = go_on ? m.yaw : facing[1];
    CCharacter              *body = now.chara;

    body->frame->SetPosition(now.pos);
    body->frame->SetRotation(0.0f, yaw, 0.0f);
    body->SetPosition(now.pos);
    body->SetRotation(0.0f, yaw, 0.0f);

    if (go_on) {
        MOTION_STATE &state = body->motion_type.state;

        body->motion_no = m.no;
        body->motion_flags = m.flags;
        body->motion_speed = m.speed;
        state.time = m.time;
        state.blend = m.blend;
        state.blend_step = m.blend_step;
        state.frame = m.frame;
        state.next_frame = m.next_frame;
        state.motion_no = m.asked;
        state.playing_no = m.playing;
        state.blending = m.blending;
        std::printf("coop: partner motion %d goes on at time %.3f yaw %.3f (the state set's)\n", m.no, m.time, yaw);
    } else if (kept.motion >= 0) {
        PlayMotion(kept.motion, 0);
        std::printf("coop: partner motion %d starts again at time %.3f yaw %.3f\n", kept.motion, body->motion_type.state.time, yaw);
    }

    // coop-p2eyehand: her view's hand and the slingshot it holds go on from the sender's (the state set's hand_kept, taken by
    // PartnerMotionTake): loaded again here they start as no step has stepped them, held_out off and hand_motion -1, so a join or a
    // resync in her view restarted the hand's clock on this copy alone and her shot (EyeShotStart, EyeHandClock) went from another
    // place at another tick. DC_COOP_MUTATE=p2_hand_unsent (twin, in PartnerMotionTake): nothing taken, as before.
    const Partner::HandKept &h = kept.hand_kept;

    if (h.set && now.hand_loaded && now.hand != nullptr) {
        const bool held = h.held_out && PartnerWeaponHold(true);

        HandMotionPut(*now.hand, h.hand);
        if (held) {
            HandMotionPut(*now.weapon, h.weapon);
        }
        now.hand_motion = h.motion;
        std::fprintf(stderr, "coop: P%d hand goes on from the state set's: motion %d time %.3f, weapon %s at link tick %lld\n", CurSlot() + 1, h.motion,
                     h.hand.time, held ? "held out" : "in her body's hand", (long long) NetplayLinkTick());
    }
    std::fflush(stdout);
}

// coop-p1follows: as the state set is taken on a floor, the partner body's motion clock and facing into the set
// (PartnerSnapshotApplied).
static void BodyMotionTake();

void PartnerMotionTake() {
    const int pair = PartnerMotionSlot(); // (R3 S10: the pair partner's, PartnerSnapshotApplied)

    // coop-backonfloor: every body in play, each in its own scope (the pair partner's as before); a slot not in play takes nothing, so no
    // old take of its goes with the set.
    for (const coop::PlayerNum each : coop::Players()) {
        const int slot = each.slot();

        if (slot != pair && BodyKeptPairOnly()) {
            continue;
        }
        BodyScope scope(slot);
        LintSite  site("snapshot"); // (R3 S11: the reader's name on the runtime lint's lines)

        if (slot != pair && !PlaysAsBody(each)) {
            g_bodies[slot].body_kept = Partner::BodyKept{};
            g_bodies[slot].hand_kept = Partner::HandKept{};
            continue;
        }
        BodyMotionTake();
    }
}

static void BodyMotionTake() {
    // (R3 S11, lane D: nothing of the game's player's own slot, its body the globals: PartnerSnapshotApplied loads none for it; the set's
    // record of it says nothing taken, by its slot. Twin snapshot_resident_load: taken from the slot's stale body, as before.)
    if (ScopeIsResident() && !Mutated("snapshot_resident_load")) {
        g_bodies[CurSlot()].body_kept = Partner::BodyKept{};
        g_bodies[CurSlot()].hand_kept = Partner::HandKept{};
        return;
    }
    Partner::BodyKept &m = CurBody().body_kept;

    m = Partner::BodyKept{};
    // coop-mainred3p (12-03, three players, OUT OF SYNC at the merge's first checksum): player 1 who leaves his group linked keeps the others'
    // records of the floor he left (a split that takes the link down starts them fresh), each saying its member is loaded, though the next
    // floor's start emptied its block. With such a set the taking copy loaded the body at the apply, this one at its first step after the merge,
    // and the two records parted. Nothing is loaded here: the record says so, and every copy loads the body on the merge's first step.
    // DC_COOP_MUTATE=body_emptied_loaded (twin): the record as it was.
    if (CurBody().loaded_chara >= 0 && BlockEmpty() && !Mutated("body_emptied_loaded")) {
        std::fprintf(stderr, "coop: player %d's body is not loaded here (its floor left): the state set says so\n", CurSlot() + 1);
        CurBody().loaded_chara = -1;
        CurBody().load_floor = -100; // (its place is the left floor's)
    }
    if (CurBody().chara == nullptr || CurBody().loaded_chara < 0) {
        return;
    }

    const CCharacter   &body = *CurBody().chara;
    const MOTION_STATE &state = body.motion_type.state;
    sceVu0FVECTOR       rotation = {0.0f, 0.0f, 0.0f, 0.0f};

    body.frame->GetRotation(rotation);
    m.set = true;
    m.yaw = rotation[1];
    m.no = body.motion_no;
    m.flags = body.motion_flags;
    m.speed = body.motion_speed;
    m.time = state.time;
    m.blend = state.blend;
    m.blend_step = state.blend_step;
    m.frame = state.frame;
    m.next_frame = state.next_frame;
    m.asked = state.motion_no;
    m.playing = state.playing_no;
    m.blending = state.blending;
    std::printf("coop: partner motion %d taken at time %.3f yaw %.3f\n", m.no, m.time, m.yaw);

    // coop-p2eyehand: her view's hand (and the slingshot it holds) with it, in or out of her view (a blend into the view's next
    // motion starts from the hand's last pose). DC_COOP_MUTATE=p2_hand_unsent (twin): not taken, the taker's hand starts again.
    Partner::HandKept &h = CurBody().hand_kept;

    h = Partner::HandKept{};
    if (CurBody().hand_loaded && CurBody().hand != nullptr && !Mutated("p2_hand_unsent")) {
        h.set = true;
        h.motion = CurBody().hand_motion;
        h.held_out = CurBody().held_out;
        HandMotionTake(*CurBody().hand, h.hand);
        if (CurBody().held_out && CurBody().weapon != nullptr) {
            HandMotionTake(*CurBody().weapon, h.weapon);
        }
        std::fprintf(stderr, "coop: P%d hand taken with the state set: motion %d time %.3f, weapon %s\n", CurSlot() + 1, h.motion, h.hand.time,
                     h.held_out ? "held out" : "in her body's hand");
    }
    std::fflush(stdout);
}

// coop-joinvisuals: her member drawn in the hidden player's place through her floor's entrance (CoopWorldsEntryStandIn), on
// player 2's copy apart: a model of its own (its own arena and texture block, nothing of the partner's or the state's),
// standing where the game draws its player (a scene's node carries him in the cave) and playing what he plays when her
// model has that motion, else standing. Loaded once a floor; its textures out once the entrance is over.
namespace {

constexpr int kStandInBlock = 0x3C; // (no other user on a floor: the partner's are 0x34 and 0x35, the town's villagers 0x36 on)

struct StandIn {
    CCharacter    *body = nullptr;
    CCharacter    *weapon = nullptr; // coop-standinweapon: its member's weapon in its "weapon" frame, in the stand-in's block
    bool           weapon_loaded = false;
    int            drawn = 0;        // coop-standinweapon: frames the body was drawn since it was loaded,
    int            weapon_drawn = 0; // and its weapon with it (the put-away's line)
    float          grip_off = 0.0f;  // coop-standingrip: the worst drawn frame's weapon grip (its root) from the hand's weapon point,
    float          grip_turn = 0.0f; // its turn off the point's (largest axis difference), and the point from the hand bone it hangs on
    float          hand_off = 0.0f;
    const char    *hand_bone = nullptr; // (its frame's name: the body's, kept while the stand-in is)
    CTexAnimeData *tex_anime = nullptr;
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    int            chara = -1;
    int            floor = -1000;
} g_stand_in;
COOP_LOCAL(g_stand_in, "this copy's loaded stand-in model (heap), made again for its member and floor");

bool StandInReady(int chara) {
    const int floor = selectMapNo * 256 + UserStatus->cur_floor;
    bool      block_there = false;

    for (const CTexture &texture : TexManager.textures) {
        block_there = block_there || (texture.name[0] != 0 && texture.block == kStandInBlock);
    }
    if (g_stand_in.chara == chara && g_stand_in.floor == floor && block_there) {
        return true;
    }
    if (g_stand_in.body == nullptr) {
        g_stand_in.body = new CCharacter();
        g_stand_in.tex_anime = new CTexAnimeData[64];
        g_stand_in.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        g_stand_in.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }
    g_stand_in.chara = -1;

    int size = 0;

    if (LoadFile(const_cast<char *>(charaNameTbl[chara]), g_stand_in.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        return false;
    }
    TexManager.DeleteTextureBlock(kStandInBlock);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    g_stand_in.arena.base = g_stand_in.model;
    g_stand_in.arena.buffer = g_stand_in.model;
    g_stand_in.arena.used = 0;
    g_stand_in.arena.limit = kModelQuads;

    CCharacter *body = g_stand_in.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        g_stand_in.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(g_stand_in.tex_anime, 64);
    body->LoadPackData2(g_stand_in.pack, (char *) "base.cfg", &g_stand_in.arena, kStandInBlock, &g_stand_in.arena, 0);
    coop::FacesPrepare(); // coop-faces
    if (body->frame == nullptr) {
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = true;
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    body->FootSoundEnable(0);
    body->EventEnable(0);
    // coop-standinweapon (Jep's v0.3 playtest 11-30, report 6: "ungaga isnt holding his weapon during the level start animation in divine
    // beast cave"): the stand-in was its member's body alone, so every member other than Toan walked a floor's entrance empty-handed,
    // where retail's player walks in with his weapon (the game's own weapon goes with the hidden Toan). Its member's equipped weapon in
    // its hand now, as the partner's (LoadWeaponInto), in the stand-in's own block beside its body, as the lobby's models hold theirs.
    // DC_COOP_MUTATE=standin_unarmed (twin): no weapon, as before.
    g_stand_in.weapon_loaded = false;
    g_stand_in.drawn = 0;
    g_stand_in.weapon_drawn = 0;
    g_stand_in.grip_off = g_stand_in.grip_turn = g_stand_in.hand_off = 0.0f;
    g_stand_in.hand_bone = nullptr;
    if (!Mutated("standin_unarmed")) {
        LoadWeaponInto(chara, body, g_stand_in.pack, g_stand_in.arena, g_stand_in.weapon, g_stand_in.arena.used, kStandInBlock,
                       g_stand_in.weapon_loaded, "the stand-in's", true);
        // (DC_COOP_MUTATE=standin_weapon_root, coop-standingrip's twin: the weapon held from the body's root, not the hand's weapon point:
        // drawn, but off the hand)
        if (g_stand_in.weapon_loaded && Mutated("standin_weapon_root")) {
            g_stand_in.weapon->frame->SetReference(body->frame);
        }
    }
    g_stand_in.chara = chara;
    g_stand_in.floor = floor;
    std::printf("coop: her member %d (%s) loaded to stand in for the hidden player through the floor's entrance\n", chara, charaNameTbl[chara]);
    return true;
}

// coop-entryshadow test measure: the stand-in's body and shadow as posed this frame, each frame's world origin in its tree
// (CFrame::GetLWMatrix), the widest flat reach from the body's place (a bind T-pose's hands reach out, a walk's stay in),
// and the mean gap between the frames of one name in both trees. The shadow model's frames are its own, so a frame only
// in one tree counts in its reach, not in the gap.
EntryStandInPoseInfo g_stand_in_pose;
COOP_LOCAL(g_stand_in_pose, "a test's measure (this copy's)");
int                  g_stand_in_posed = 0; // poses since the start
COOP_LOCAL(g_stand_in_posed, "a test's measure (this copy's)");

struct PoseNode {
    std::string name;
    float       x, y, z;
};

void PoseFrames(CFrame *frame, std::vector<PoseNode> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        out.push_back({frame->name, world[3][0], world[3][1], world[3][2]});
        PoseFrames(frame->child, out);
    }
}

void StandInPoseMeasure(CCharacter *body, const sceVu0FVECTOR place) {
    static const bool on = TestEnv("DC_WORLDS_TEST_ENTRY_SHOT") != nullptr;

    if (!on || body->frame == nullptr) {
        return;
    }

    std::vector<PoseNode> bones;
    std::vector<PoseNode> shadow;

    PoseFrames(body->frame, bones);
    if (body->shadow_frame != nullptr) {
        PoseFrames(body->shadow_frame, shadow);
    }

    const auto reach = [&](const std::vector<PoseNode> &nodes) {
        float most = 0.0f;

        for (const auto &node : nodes) {
            most = std::max(most, std::hypot(node.x - place[0], node.z - place[2]));
        }
        return most;
    };

    EntryStandInPoseInfo info;
    float                gaps = 0.0f;

    info.frame = ++g_stand_in_posed;
    info.motion = body->motion_no;
    info.time = body->motion_type.state.time;
    info.body_reach = reach(bones);
    info.shadow_reach = reach(shadow);
    info.shadow_frames = static_cast<int>(shadow.size());
    for (const auto &node : shadow) {
        for (const auto &bone : bones) {
            if (node.name == bone.name) {
                gaps += std::hypot(node.x - bone.x, node.y - bone.y, node.z - bone.z);
                info.matched++;
                break;
            }
        }
    }
    info.gap = info.matched > 0 ? gaps / static_cast<float>(info.matched) : -1.0f;
    g_stand_in_pose = info;
}

// Posed where the game draws its player, this frame's motion.
CCharacter *StandInPosed() {
    int   chara = CoopWorldsEntryStandIn();
    float swap_place[4];
    float swap_yaw = 0.0f;
    int   swap_motion = 0;
    int   swap_flags = 0;
    // coop-entrance2 option C: the game's player drawn as his member on his lagged way while she plays the walk-in (EntranceSwapStandIn)
    const bool swap = chara < 0 && EntranceSwapStandIn(&chara, swap_place, &swap_yaw, &swap_motion, &swap_flags);

    // (loaded and put away on the tick, EntryStandInTick: a texture table cleaned up inside a draw left that frame black)
    if (chara < 0 || chara != g_stand_in.chara || UserStatus == nullptr || g_stand_in.floor != selectMapNo * 256 + UserStatus->cur_floor) {
        return nullptr;
    }
    if (swap && EntranceSwapStandInWaiting()) { // (coop-entrance2: waiting its delay at his way's start: not drawn yet)
        return nullptr;
    }

    CCharacter   *body = g_stand_in.body;
    sceVu0FVECTOR place;
    float         axis_x[2];
    float         axis_z[2];

    PlayerDrawnPlace(place, axis_x, axis_z);

    const float yaw = swap ? swap_yaw : atan2f(axis_z[0], axis_z[1]);

    if (swap) {
        sceVu0CopyVector(place, swap_place);
    }

    body->frame->SetPosition(place);
    body->frame->SetRotation(0.0f, yaw, 0.0f);
    body->SetPosition(place);
    body->SetRotation(0.0f, yaw, 0.0f);

    const int          player_motion = swap ? swap_motion : CharaMain.motion_no;
    const int          player_flags = swap ? swap_flags : CharaMain.motion_flags;
    const MOTION_INFO &info = body->motion_type.motion_info[std::max(player_motion, 0)];
    const int          motion = player_motion >= 0 && info.end > info.start && info.start >= 0 ? player_motion : 0;

    if (body->motion_no != motion || (swap && body->motion_flags != (motion == player_motion ? player_flags : 0))) {
        body->motion_no = motion;
        body->motion_flags = motion == player_motion ? player_flags : 0;
        body->motion_speed = -1.0f;
    }
    body->Step();
    // coop-entrance9 (Jep 11-12, clip e57: "right as the opening turns from the cinematic into Toan actually running, Toan loses his
    // outer layer of clothes"): his poncho is a cloth (CCloth), which hangs from the body only as ClothStep steps it, as the partner's
    // and the player's are each tick; the stand-in's never was, so it stayed where it was made while the stand-in walked on (the
    // orange piece left at the niche's end, frame 412 of e58) and he walked on without it. DC_COOP_MUTATE=standin_cloth_unstepped
    // (twin): not stepped, as before.
    if (!Mutated("standin_cloth_unstepped")) {
        // (a cloth far from the body, its first draw or a jump: put on it at rest first, as the game's Clear does, not swung across)
        for (int i = 0; body->cloth != nullptr && i < 8 && body->cloth[i] != nullptr; i++) {
            const float *corner = body->cloth[i]->point[0][0];

            if (std::hypot(corner[0] - place[0], corner[2] - place[2]) > 25.0f) {
                body->cloth[i]->Clear();
            }
        }
        body->ClothStep(0);
    }
    // coop-entryshadow (Jep's 2026-10-27 run: "her shadow is T-posing" in her entrance): the shadow is a model of its own
    // with its own motions, set to the body's motion and frame by ShadowStep, as the partner's and the town body's are
    // each tick. Never stepped, it stood in its bind pose. DC_COOP_MUTATE=entry_shadow_bind (twin): not stepped, as before.
    if (!Mutated("entry_shadow_bind")) {
        body->ShadowStep();
    }
    if (g_stand_in.weapon_loaded) {
        g_stand_in.weapon->Step(); // coop-standinweapon: follows the hand the body's Step posed
    }
    StandInPoseMeasure(body, place);
    return body;
}

// coop-standinweapon: the stand-in's weapon, drawn after its body (StandInPosed stepped it), null when it holds none.
CCharacter *StandInWeapon() {
    return g_stand_in.weapon_loaded && g_stand_in.body != nullptr ? g_stand_in.weapon : nullptr;
}

void StandInDrawCount(bool with_weapon) {
    g_stand_in.drawn++;
    g_stand_in.weapon_drawn += with_weapon ? 1 : 0;
}

// coop-standingrip (Jep 11-30: a weapon drawn but floating off the hand would be the next playtest report): on each drawn frame, the
// drawn weapon's grip (its root frame, which the game's weapon models hold at the hand) against the body's "weapon" point, where the
// game's own players hold theirs, in place and turn, and that point against the hand bone it hangs from. The worst of each goes in the
// put-away line.
void StandInGripMeasure() {
    CCharacter *weapon = g_stand_in.weapon;
    CFrame     *point = g_stand_in.body != nullptr && g_stand_in.body->frame != nullptr ? g_stand_in.body->frame->SearchFrame((char *) "weapon") : nullptr;

    if (weapon == nullptr || weapon->frame == nullptr || point == nullptr) {
        g_stand_in.grip_off = 1e9f; // (nothing to hold it: as far off as can be)
        return;
    }
    const auto distance = [](const sceVu0FMATRIX a, const sceVu0FMATRIX b) {
        return std::sqrt((a[3][0] - b[3][0]) * (a[3][0] - b[3][0]) + (a[3][1] - b[3][1]) * (a[3][1] - b[3][1]) + (a[3][2] - b[3][2]) * (a[3][2] - b[3][2]));
    };
    // (its turn: retail's EquipWeaponFrame holds the weapon at the point with no turn of its own, so its root is the point's turn times
    // the root's own (frame.cpp's MulFrameMatrix: each row of the root's local carried by the point's world), on this frame's hand)
    sceVu0FMATRIX held;
    float         turn = 0.0f;

    for (int r = 0; r < 4; r++) {
        sceVu0ApplyMatrix(held[r], point->world, weapon->frame->local[r]);
    }
    for (int r = 0; r < 3; r++) {
        const float length = std::sqrt(held[r][0] * held[r][0] + held[r][1] * held[r][1] + held[r][2] * held[r][2]);

        for (int c = 0; c < 3 && length > 0.0f; c++) {
            turn = std::max(turn, std::fabs(weapon->frame->world[r][c] - held[r][c]) / length);
        }
    }
    g_stand_in.grip_off = std::max({g_stand_in.grip_off, distance(weapon->frame->world, point->world), distance(weapon->frame->world, held)});
    g_stand_in.grip_turn = std::max(g_stand_in.grip_turn, turn);
    if (point->parent != nullptr) {
        g_stand_in.hand_off = std::max(g_stand_in.hand_off, distance(point->world, point->parent->world));
        g_stand_in.hand_bone = point->parent->name;
    }
}

} // namespace

// coop-entrance9: how many of the drawn lead's cloths (Toan's poncho) hang on him: the stand-in's while it is drawn in his place,
// else the game's player's; a cloth hangs on him when its first vertex is within 25 of where the body is drawn (x-entrance-forest).
int DrawnLeadClothsOn(int *all) {
    int         chara = -1;
    float       swap_place[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float       swap_yaw = 0.0f;
    int         swap_motion = 0;
    int         swap_flags = 0;
    const bool  swap = EntranceSwapStandIn(&chara, swap_place, &swap_yaw, &swap_motion, &swap_flags) && g_stand_in.body != nullptr &&
                      g_stand_in.chara == chara;
    CCharacter *body = swap ? g_stand_in.body : &CharaMain;
    float       at[4];

    if (swap) {
        sceVu0CopyVector(at, swap_place);
    } else {
        PlayerDrawnAt(at);
    }
    int on = 0;
    int n = 0;

    for (int i = 0; body->cloth != nullptr && i < 8 && body->cloth[i] != nullptr; i++) {
        const float *corner = body->cloth[i]->point[0][0];

        n++;
        on += std::hypot(corner[0] - at[0], corner[2] - at[2]) < 25.0f ? 1 : 0;
        if (COOP_LOCAL_FN(log) static int said = 0; TestEnv("DC_COOP_TEST_ENTRANCE_BODIES") != nullptr && said++ % 90 == 0) {
            std::fprintf(stderr, "coop: lead cloth %d (%s) corner (%.1f %.1f %.1f) body at (%.1f %.1f %.1f) stop %d\n", i, swap ? "stand-in" : "player",
                         corner[0], corner[1], corner[2], at[0], at[1], at[2], body->cloth[i]->stop);
        }
    }
    *all = n;
    return on;
}

bool EntryStandInPose(EntryStandInPoseInfo *out) {
    if (g_stand_in_pose.frame < 0) {
        return false;
    }
    *out = g_stand_in_pose;
    return true;
}

void EntryStandInTick() {
    int   chara = CoopWorldsEntryStandIn();

    if (chara < 0) {
        chara = CoopWorldsStandInAhead(); // (v0.3 playtest 2 7b: loaded before the floor's first draw stands it in)
    }
    float swap_place[4];
    float swap_yaw = 0.0f;
    int   swap_motion = 0;
    int   swap_flags = 0;

    if (chara < 0) {
        EntranceSwapStandIn(&chara, swap_place, &swap_yaw, &swap_motion, &swap_flags); // (coop-entrance2 option C)
    }

    if (chara >= 0 && UserStatus != nullptr && CoopWorldsHereFloor() != -1000) { // (on a floor)
        StandInReady(chara);
    } else if (g_stand_in.chara >= 0) {
        // (coop-standinweapon: what it drew, the test's numbers)
        std::printf("coop: the stand-in (member %d) put away: its body drawn %d frames, its weapon in its hand on %d\n",
                    g_stand_in.chara, g_stand_in.drawn, g_stand_in.weapon_drawn);
        // (coop-standingrip: the worst drawn frame, the test's numbers)
        std::printf("coop: the stand-in (member %d) grip: weapon root at most %.4f from the hand's weapon point, turned at most %.4f off the hand's turn; "
                    "the point at most %.3f from its bone %s\n",
                    g_stand_in.chara, g_stand_in.grip_off, g_stand_in.grip_turn, g_stand_in.hand_off, g_stand_in.hand_bone != nullptr ? g_stand_in.hand_bone : "(none)");
        g_stand_in.chara = -1;
        TexManager.DeleteTextureBlock(kStandInBlock);
        TexManager.CleanUpTextureList();
    }
    GapStandInTick(); // coop-v03pt2-g16
}

// coop-v03pt2-g16 (#16, Jep 12-01; G11-estimate16.md B2): the Xiao stand-in of a stand-in jump at Xiao's gap (coop_interact.cpp
// SpotStandInPose): Xiao's own body (base.cfg) with her weapon and the gap's jump motions (the run's _LOAD_CHARA pack, c04bjump), a model
// of each copy's own (heap, its own texture block 165), loaded on the tick while any player's stand-in jump runs on this floor and put
// away after. Nothing of it is game state: its pose is read each draw from the shared run alone (the run's tick), so every copy draws the
// same jump, a copy joined mid-jump too (it loads the model on its first tick). Never Toan: it is always Xiao. One model serves every
// jumper on the floor (posed and drawn for each in turn).
namespace {

constexpr int         kGapStandInBlock = 165; // (texture.hpp's kTextureBlockCount note)
constexpr std::size_t kGapJumpBytes = 384u * 1024;
constexpr int         kGapJumpQuads = 0x10000;

struct GapStandIn {
    CCharacter    *body = nullptr;
    CCharacter    *weapon = nullptr;
    bool           weapon_loaded = false;
    CTexAnimeData *tex_anime = nullptr;
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    u_char        *jump_pack = nullptr;
    u_char        *jump_model = nullptr;
    CDataAlloc2<1> jump_arena;
    bool           loaded = false;     // (Xiao's body, weapon and textures in its block)
    char           jump[96] = {};      // (the jump pack and cfg its motions came from, "" none yet)
    int            floor = -1000;
    int            drawn = 0;
    int            said_tick[kMaxPlayers + 1] = {};
} g_gap_stand_in;
COOP_LOCAL(g_gap_stand_in, "this copy's Xiao stand-in for a stand-in gap jump (heap model, drawn from the shared run)");

bool GapStandInLoad() {
    GapStandIn &g = g_gap_stand_in;

    if (g.body == nullptr) {
        g.body = new CCharacter();
        g.tex_anime = new CTexAnimeData[64];
        g.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        g.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
        g.jump_pack = new (std::align_val_t{64}) u_char[kGapJumpBytes];
        g.jump_model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kGapJumpQuads) * 16];
    }
    g.loaded = false;
    g.jump[0] = '\0';

    int size = 0;

    if (LoadFile(const_cast<char *>(charaNameTbl[1]), g.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "coop-gapstandin: cannot load %s\n", charaNameTbl[1]);
        return false;
    }
    TexManager.DeleteTextureBlock(kGapStandInBlock);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    g.arena.base = g.model;
    g.arena.buffer = g.model;
    g.arena.used = 0;
    g.arena.limit = kModelQuads;

    CCharacter *body = g.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        g.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(g.tex_anime, 64);
    body->LoadPackData2(g.pack, (char *) "base.cfg", &g.arena, kGapStandInBlock, &g.arena, 0);
    coop::FacesPrepare(); // coop-faces
    if (body->frame == nullptr) {
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = true;
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    body->FootSoundEnable(0);
    body->EventEnable(0);
    LoadWeaponInto(1, body, g.pack, g.arena, g.weapon, g.arena.used, kGapStandInBlock, g.weapon_loaded, "the gap stand-in's", true);
    g.loaded = true;

    int pictures = 0;

    for (const CTexture &texture : TexManager.textures) {
        pictures += texture.name[0] != 0 && texture.block == kGapStandInBlock ? 1 : 0;
    }
    std::fprintf(stderr, "coop-gapstandin: Xiao's stand-in loaded for a gap jump (block %d: %d pictures, weapon %s)\n", kGapStandInBlock, pictures,
                 g.weapon_loaded ? "in hand" : "none");
    return true;
}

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

    for (int player = 1; player <= kMaxPlayers && !any; player++) {
        any = SpotStandInPose(player, &pose);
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
    for (int player = 1; player <= kMaxPlayers; player++) {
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

    for (int slot = 1; slot < kMaxPlayers; slot++) {
        if (!BodySlotPlays(slot) || (NetplaySeatPlays(coop::PlayerFromWire(slot + 1)) && Mutated("wall_partner_only"))) {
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

    if (Mutated("farplayer_main_pos")) {
        sceVu0CopyVector(out, CharaMain.pos);
        out[3] = 1.0f;
        return;
    }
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

bool coop::PairPartnerCopy() { // (coop-onepath S2: JoinerCopy, till coop_camera's caller moves; then gone)
    return JoinerCopy();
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
    // on both screens from link tick 100 to 285. DC_COOP_MUTATE=farplayer_main_pos (twin): CharaMain.pos, as before.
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
    far_now = BeyondFloorDraw(other, &cull) && !Mutated("farplayer_drawn");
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

    // coop-entrancereds (x-entrance-temple-p1, copy B "no walk-in line"): option C's stand-in (EntranceSwapStandIn, no joinvisuals
    // member) is him drawn in his place on her copy, which CoopDrawPlayer leaves out through the opening (CoopPlayerShown): so it
    // takes his draw gate too, as he would (her copy draws him only inside the distance the floor draws at, OtherBeyondClip).
    if (body != nullptr && CoopWorldsEntryStandIn() < 0 && coop::JoinerCopy() && coop::OtherBeyondClip()) {
        body = nullptr;
    }
    if (body != nullptr) {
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
        coop::EntrancePartnerHidden() || coop::SpotBodyHidden(coop::BodyPlayerNo().n())) { // coop-pt1109b: past the draw distance; coop-entrance2: before her beam; coop-v03pt2-g16: her Xiao stand-in in her place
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
    }
    // (R3 S11 test hook DC_COOP_TEST_BODIES_DRAWN=1: the players whose bodies the floor's draw drew, every 60 draws: test_pairstep)
    if (static const bool said = TestEnvOn("DC_COOP_TEST_BODIES_DRAWN"); said) {
        COOP_LOCAL_FN(log) static int draws = 0;
        COOP_LOCAL_FN(log) static int seen = 0;
        char       players[16] = "";

        seen |= drawn;
        if (++draws % 60 == 0) {
            for (int player = 2; player <= coop::kMaxPlayers; player++) {
                if ((seen & (1 << player)) != 0) {
                    std::snprintf(players + std::strlen(players), sizeof players - std::strlen(players), " %d", player);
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

void DrawnMembersBody(int player, int member) {
    if (player >= 1 && player <= kMaxPlayers) {
        g_drawn_now.body[player] = member;
    }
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

    for (int p = 1; p <= kMaxPlayers && n > 0 && n < (int) sizeof line; p++) {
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
    if (coop::SceneHidesBodies()) {
        return;
    }
    if (coop::SpotBodyHidden(coop::BodyPlayerNo().n())) { // coop-v03pt2-g16: her Xiao stand-in jumps Xiao's gap in her place (body, weapon, shadow hidden)
        return;
    }

    // coop-pt1109b: his copy draws her only inside the distance retail draws a monster at (OtherBeyondClip)
    // coop-cand56 (the merge's x-chest-seen/x-atla-open reds; Jep 11-09: the other sees the world half of an opening): only her body
    // goes; her chest's or Atla's box, glow and item are the world's and still draw. DC_COOP_MUTATE=farplayer_hides_world (twin): all of it went.
    if (coop::ActorLocalIndex() == 0 && coop::OtherBeyondClip()) {
        if (!Mutated("farplayer_hides_world")) {
            DrawPartnerPresentation(); // coop-openercam
        }
        return;
    }

    // coop-p2hurt2 (p2-like-p1): no blink. Retail's player never blinks while it cannot be hit; a hit or a revive lights its model
    // red and back (its pulse, PulseStep below). DC_COOP_MUTATE=p2blink (twin): the partner blinks while it cannot be hit, as before.
    const bool blinked = Mutated("p2blink") && CurBody().down == 0 && CurBody().invincible > 0 && (CurBody().invincible & 4) != 0;

    // (Test hook DC_COOP_TEST_PULSE=1: each draw while she cannot be hit, whether her body was drawn.)
    if (static const bool safe_draws = TestEnvOn("DC_COOP_TEST_PULSE"); safe_draws && CurBody().down == 0 && CurBody().invincible > 0) {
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
    // DC_COOP_MUTATE=featherglow_off (twin): no pulse, as before.
    bool boosted = false;
    // coop-featherpres (Jep's rc1 playtest: "P2 does NOT GLOW while using Dran's Feather when P1 is opening a chest"): retail's
    // Draw_MainUnit holds the glow and the status tint off through the player's own presentation (BtActStatus.in_presentation);
    // hers read that same flag, which is the game's player's (player 1's, set on every copy by his chest or Atla's world half),
    // so his chest put out her glow on every screen. Hers now read her own (PartnerPresenting: her presentation, the world's).
    // DC_COOP_MUTATE=featherglow_hispres (twin): his flag, as before.
    const bool presenting = Mutated("featherglow_hispres") ? BtActStatus.in_presentation != 0 : PartnerPresenting();

    if (BtEventMode == 0 && !presenting && SpeedBoosted() && !Mutated("featherglow_off")) {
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
    // nothing. DC_COOP_MUTATE=partner_draw_writes (twin): the character's own, as before.
    if (CFrame *frame = CurBody().chara->frame; frame != nullptr && !Mutated("partner_draw_writes")) {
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
    *drawn |= 1 << coop::BodyPlayerNo().n();
    coop::DrawnMembersBody(coop::BodyPlayerNo().n(), CurBody().loaded_chara); // (DC_COOP_TEST_DRAWN_MEMBERS)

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

namespace coop {

// coop-six wave 2c: the body in scope's (CurSlot) model and weapon blocks: the partner body's (slot 1) 0x34 and 0x35 as before,
// every other slot's two of 150 to 159 (texture.hpp kTextureBlockCount), so bodies on one floor never empty each other's pictures.
constexpr int kBodyBlocks = 150; // (after main's 140-149: the ponds' fish and the in-game lobby's models)

int BodyBlockPair() {
    const int slot = CurSlot();

    return kBodyBlocks + 2 * (slot == 0 ? 0 : slot - 1);
}

int PartnerTextureBlock() {
    static const int block = Mutated("oldblock") ? 0x40 : 0x34;
    return CurSlot() == 1 ? block : BodyBlockPair(); // (each slot its own blocks: slot 1's the game's fixed 0x34/0x35, a resource by slot)
}

int PartnerWeaponBlock() {
    static const int block = Mutated("oldblock") ? 0x41 : 0x35;
    return CurSlot() == 1 ? block : BodyBlockPair() + 1; // (as above)
}

bool Mutated(const char *feature) {
    COOP_TEST_MUTATED("DC_COOP_MUTATE", feature, kMutateListPlus);
}

} // namespace coop

namespace coop {

// Session reset (CoopResetForSession, at a resync): the partner as at the start of a session, so both
// copies, which restart from the host's save, pick and load it alike on the next tick. Its buffers
// are kept; everything it was doing is forgotten: no member loaded (the next CoopStep loads it again,
// beside the player), no pick (choice -1), nobody lying down or getting up, each stand-in's life full,
// no swing, shot, chest opening or swap button held. The wheel closes with WheelResetForSession.
void PartyResetForSession(int slot_alone) {
    // coop-r3-resets (Jep 11-28, same rules): every body player's record, players 2-6, as a session starts (it reset player 2's alone: a
    // player 3 down as a session ended kept its down, its members' downs and its own record into the next, where its body's load took
    // them back up). Each keeps its own heap objects. DC_COOP_MUTATE=reset_two_only (twin): player 2's alone, as before.
    // (wr-rawarena, same rules: player 1's record too, players 1-6: on a copy where player 1 is a body (another's game: he plays there
    // as players 2-6 do here) its record went through a resync as it was, OUT OF SYNC at every compare. DC_COOP_MUTATE=sum_blocks_kept
    // (twin): from player 2, as before.)
    for (int player = Mutated("sum_blocks_kept") ? 2 : 1; player <= kMaxPlayers; player++) {
        if (player >= 3 && Mutated("reset_two_only")) {
            break;
        }
        if (slot_alone >= 0 && PlayerSlot(player) != slot_alone) {
            continue; // (coop-rejoin: one gone player's alone, PlayerForget)
        }
        // coop-p2rot90: the game's player of this copy (a player 2-6 apart, or a group's leader) has no body record in play: its body is in
        // the globals, and a read of its record in its own scope is the scope lint's "resident's body" (an assertion in the rows; Jep's
        // playtest 4's log, 9 lines at P2's reset apart). Its record was never reset here (the read went to the lint's zeroed stand-in):
        // its own record (the pick kept) still is, by number. Same result, no read. DC_COOP_MUTATE=reset_reads_resident (twin): read, as before.
        if (player == ResidentPlayer() && !Mutated("reset_reads_resident")) {
            const int choice = g_own[PlayerSlot(player)].choice;

            // (wr-rawarena: its record made fresh too, as every other player's, its heap objects kept: a copy whose game player had a
            // record from before (the host's player 1) kept it through a resync while the others made theirs fresh: OUT OF SYNC at
            // every compare. By the array, not its scope's read. DC_COOP_MUTATE=sum_blocks_kept (twin): kept, as before.)
            if (!Mutated("sum_blocks_kept")) {
                Partner &record = g_bodies[PlayerSlot(player)];
                Partner  fresh;

                fresh.chara = record.chara, fresh.tex_anime = record.tex_anime, fresh.pack = record.pack, fresh.model = record.model;
                fresh.weapon = record.weapon, fresh.hand = record.hand, fresh.ex_pack = record.ex_pack, fresh.ex_model = record.ex_model;
                record = fresh;
            }

            g_own[PlayerSlot(player)] = PlayerOwn{};
            g_own[PlayerSlot(player)].choice = choice;
            continue;
        }
        BodyScope body(PlayerSlot(player));
        Partner   fresh;

        fresh.chara = CurBody().chara;
        fresh.tex_anime = CurBody().tex_anime;
        fresh.pack = CurBody().pack;
        fresh.model = CurBody().model;
        fresh.weapon = CurBody().weapon;
        fresh.hand = CurBody().hand; // coop-p2eyehand (loaded again with the body)
        fresh.ex_pack = CurBody().ex_pack;
        fresh.ex_model = CurBody().ex_model;
        CurBody() = fresh;

        PlayerOwn &own = CurOwn(); // (R3 S1: the pick is kept, the rest of the player's own record as a session starts)
        const int  choice = own.choice;

        own = PlayerOwn{};
        own.choice = choice;
    }
    if (slot_alone >= 0) {
        return;
    }
    SetPick(1, -1, MemberWhy::kNet); // coop-memberowner: no pick, through the members' writer (the host's follows with its state)
    std::printf("coop: party reset for the session\n");
}

} // namespace coop

// Pad 2's pick beside the save slot (saves/<N>/coop-party.dat): written with the save, read as it
// loads, removed with it. The pick comes back only if that member has joined and is not the player's;
// a slot without the file starts with no pick (Xiao, or the next member, as on a new game).
// save6 (Jep 11-12: a save made now holds 6 players, so it never has to change shape later): the file is the 8 bytes it
// always was (magic CPP1, pad 2's pick: v0.1.0/v0.1.1 read only those 8, FilesRead stopping at their buffer) and, after
// them, a section: magic CPPN, the layout version (3), a count, then one byte per player from 3 on (their pick, 0xFF none).
// Players 3 to 6 have no pick of their own yet (nobody plays them): the bytes are kept as read and written back, so a
// later release that fills them loses nothing through this one. A file of 8 bytes is an older release's.
namespace {

constexpr std::uint32_t kPartyMagic = 0x31505043; // "CPP1"
constexpr std::uint32_t kPartyMoreMagic = 0x4E505043; // "CPPN" (save6)
constexpr std::uint32_t kPartyLayout = 3;            // save6: coop-p2.dat's layout version, the same number
const char *const       kPartyFile = "coop-party.dat";
int                     g_more_picks[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // players 3 up (index p: player p+1); -1 none
COOP_LOCAL(g_more_picks, "this copy's slot file's picks for players 3-6 (coop-party.dat), put into the members at its load");

} // namespace

bool CoopPartyFileWrite(const std::filesystem::path &save_directory) {
    unsigned char bytes[8 + 12 + coop::kMaxPlayers] = {};
    std::size_t   size = 0;
    const auto    put = [&](std::uint32_t v) {
        std::memcpy(bytes + size, &v, sizeof v);
        size += sizeof v;
    };

    put(kPartyMagic);
    const int two = coop::g_own[coop::PlayerSlot(2)].choice; // (R3 lane D, Jep 11-28: player 2's pick first, players 3-6's below)

    put((std::uint32_t) (two >= 0 ? two : 0xFF));
    put(kPartyMoreMagic);
    put(kPartyLayout);
    put((std::uint32_t) (coop::kMaxPlayers - 2));
    for (int p = 2; p < coop::kMaxPlayers; p++) {
        bytes[size++] = (unsigned char) (g_more_picks[p] >= 0 ? g_more_picks[p] : 0xFF);
    }
    if (FilesWrite(save_directory / kPartyFile, bytes, size, true) != FilesResult::kWritten) {
        std::fprintf(stderr, "coop: could not write %s\n", (save_directory / kPartyFile).string().c_str());
        return false;
    }
    return true;
}

int CoopPartyFileRead(const std::filesystem::path &save_directory, int picks[coop::kMaxPlayers]) {
    unsigned char bytes[256] = {};
    std::size_t   size = FilesRead(save_directory / kPartyFile, bytes, sizeof bytes);
    std::uint32_t word[5] = {};

    for (int p = 0; p < coop::kMaxPlayers; p++) {
        picks[p] = -1;
    }
    if (size < 8) {
        return size == 0 ? -1 : 0;
    }
    std::memcpy(word, bytes, std::min<std::size_t>(size, sizeof word));
    if (word[0] != kPartyMagic) {
        return 0;
    }
    picks[1] = word[1] <= 5 ? (int) word[1] : -1;
    if (size < 20 || word[2] != kPartyMoreMagic || word[3] < 3) {
        return 2; // (an older release's file: pad 2's pick alone)
    }
    for (std::uint32_t i = 0; i < word[4] && 20 + i < size && 2 + i < (std::uint32_t) coop::kMaxPlayers; i++) {
        picks[2 + i] = bytes[20 + i] <= 5 ? bytes[20 + i] : -1;
    }
    return (int) word[3];
}

bool CoopPartySave(const std::filesystem::path &save_directory) {
    // The host writes it; a joiner's copy (players 2-6, coop-six5 F0b: was player 2's alone) writes none of its own.
    // DC_COOP_MUTATE=save_p2_only (twin): player 2's copy alone writes none, as before coop-six5.
    const bool joiner = coop::Mutated("save_p2_only") ? coop::LinkPlayer() == coop::PlayerNum{2} : coop::ThisCopyJoins();

    if (!coop::Enabled() || joiner || coop::Mutated("partysave")) {
        return true;
    }
    coop::CoopSlotKeepOldLayout(save_directory); // save6: an older release's files kept once before the first write

    if (!CoopPartyFileWrite(save_directory)) {
        return false;
    }

    std::printf("coop: pad 2's pick %d saved beside the slot\n", coop::g_own[coop::PlayerSlot(2)].choice);
    return true;
}

void CoopPartyLoad(const std::filesystem::path &save_directory) {
    int picks[coop::kMaxPlayers];
    const int layout = CoopPartyFileRead(save_directory, picks);

    coop::SetPick(1, -1, coop::MemberWhy::kLoad);
    if (SaveData != nullptr) {
        coop::DebugLoansReset("slot load", SaveData->GetDngStatus()->cur_chara, SaveData->GetDngStatus()); // coop-debugunlock
        coop::MemberSeed(SaveData->GetDngStatus()->cur_chara); // (the save's player, until the lobby's pick)
    }
    for (int p = 2; p < coop::kMaxPlayers; p++) {
        g_more_picks[p] = picks[p];
    }

    if (layout <= 0 || picks[1] < 0) {
        return;
    }

    CDngStatusData *status = SaveData->GetDngStatus();
    int             pick = picks[1];

    if (status == nullptr || !coop::MemberAvailable(status, pick) || pick == status->cur_chara) { // (coop-debugunlock: a loan while debug mode is on)
        std::printf("coop: pad 2's saved pick %d skipped (not joined, or the player's)\n", pick);
        return;
    }

    coop::SetPick(1, pick, coop::MemberWhy::kLoad);
    std::printf("coop: pad 2's pick %d restored from the slot\n", pick);
}

int CoopPartyMorePick(int p) {
    return p >= 2 && p < coop::kMaxPlayers ? g_more_picks[p] : -1;
}

void CoopPartyMorePickSet(int p, int pick) {
    if (p >= 2 && p < coop::kMaxPlayers) {
        g_more_picks[p] = pick;
    }
}

void CoopPartyDelete(const std::filesystem::path &save_directory) {
    std::error_code error;

    std::filesystem::remove(save_directory / kPartyFile, error);
    std::filesystem::remove(save_directory / (std::string(kPartyFile) + coop::kSlotBackupSuffix), error); // (save6: its backup with it)
}

namespace {
// coop-lobby: the lobby's picks for a new game, applied once the new game's party is made (CoopPartyNewGame); -1 none.
int g_lobby_host = -1;
COOP_LOCAL(g_lobby_host, "this copy's lobby's picks, applied once its new game's party is made");
int g_lobby_guest = -1;
COOP_LOCAL(g_lobby_guest, "this copy's lobby's picks, applied once its new game's party is made");
} // namespace

void CoopPartyNewGame() {
    coop::SetPick(1, -1, coop::MemberWhy::kLoad);
    if (SaveData != nullptr) {
        coop::MemberSeed(SaveData->GetDngStatus()->cur_chara); // (a new game's player, Toan, until the lobby's pick below)
    }
    if (g_lobby_host >= 0 || g_lobby_guest >= 0) {
        const int host = g_lobby_host, guest = g_lobby_guest;

        g_lobby_host = g_lobby_guest = -1;
        CoopPartyLobbyPicks(host, guest, false);
    }
}

// coop-lobby (plan 4.4): the lobby's locked members become the game's at its start, on the host (the joiner takes them with the
// host's state): player 2's member is pad 2's pick (as if chosen, so no swap question at the start), player 1's the save's
// player member when it has joined the party (a stand-in member is pad 2's only). A new game's wait for its party.
void CoopPartyLobbyPicks(int host, int guest, bool new_game) {
    if (new_game) {
        g_lobby_host = host;
        g_lobby_guest = guest;
        std::fprintf(stderr, "lobby: picks held for the new game (player 1 %d, player 2 %d)\n", host, guest);
        return;
    }
    CDngStatusData *status = SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;

    if (status != nullptr && coop::MemberAvailable(status, host) && host != status->cur_chara) { // (coop-debugunlock: a loan too)
        status->cur_chara = (s8) host;
    }
    // coop-memberowner (Jep's rule 11-14: the lobby's pick is the member each player starts as, his first recorded one): player 1's
    // member is the one he starts as, so retail's Toan at the dungeon's load is undone at the floor's first tick of play.
    if (status != nullptr) {
        coop::MemberSeed(status->cur_chara);
    }
    if (guest >= 0 && guest < 6 && (status == nullptr || guest != status->cur_chara)) {
        coop::SetPick(1, guest, coop::MemberWhy::kLoad);
    }
    std::fprintf(stderr, "lobby: picks applied: player 1 plays %d (asked %d), player 2's pick %d (asked %d)\n", status != nullptr ? status->cur_chara : -1, host,
                 coop::g_own[coop::PlayerSlot(2)].choice, guest);
}

namespace coop {

// Whether a player 2 is there to play the partner: on a link (any copy with game.netplay set), only
// while it is up (the guest has connected; not while an online host waits, and not after the link goes
// down, which netplay decides on its own timeout); otherwise while pad 2 has a controller (a scripted
// pad counts). A plain solo game has no
// partner. Read from the link's shared state or the local pads, never from anything one linked copy
// alone sees.
//
// Latched: player 2 joins at once but leaves only after kAbsentTicks without a controller (or link) in a
// row, so a pad that drops out for a moment (a wireless pad's hiccup, a device re-enumerating) or a link
// flag that blinks for a tick changes nothing: the partner stays loaded where it stands. Nothing here
// moves the partner, even after a real absence; it comes back where it was left. Counted in calls (one a
// tick of play), so linked copies count alike.
//
// DC_COOP_MUTATE=presence shows the partner always (twin of the gate). DC_COOP_MUTATE=blip drops the
// latch and puts a returning partner beside the player, as before (twin of p2-blip-stays-put).
// DC_COOP_BLIP=start,ticks (test hook): pad 2 or the link reads as absent for that many calls from the
// start'th. Logs each join and leave.
namespace {

constexpr int kAbsentTicks = 300; // 5 s

// coop-onepath S2 (Jep 12-02, one path for every joiner 2-6): the latch per player (slot by player - 1; slot 0 unused), each joiner's own.
// It was player 2's alone (the pair partner's step): a seat had no latch, no rejoin, no join or leave line.
int g_presence_was[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};   // -1 never decided, else whether that player counted as there
COOP_LOCAL(g_presence_was, "this copy's controllers and link (IO)");
int g_presence_absent[kMaxPlayers] = {}; // calls in a row without a controller or link
COOP_LOCAL(g_presence_absent, "this copy's controllers and link (IO)");
int g_presence_calls[kMaxPlayers] = {};
COOP_LOCAL(g_presence_calls, "this copy's controllers and link (IO)");

} // namespace

// coop-pt1111k: whether player counts as there now (StepPresence's last answer), loaded or not yet (a floor's start).
bool PresenceCounted(coop::MaybePlayer player) {
    return player.joiner() && g_presence_was[player.get().slot()] == 1;
}

// (coop-onepath S2: the town's and the zone's callers still ask for the one beside the game's player; S6 moves them to PresenceCounted)
bool PartnerCounted() {
    return PresenceCounted(coop::BesidePlayer());
}

// coop-onepath-putaway (12-03, starback[3]'s OUT OF SYNC ~20 ticks after a long star-join catch-up's J): the latch is this copy's own (its
// pads, its link's blinks; COOP_LOCAL). The host and player 2 counted player 3 out kAbsentTicks into its catch-up and put its town body away,
// to load it afresh at J; player 3's own copy, replaying, never did, and the copies parted. Summed state reads membership instead, the
// lockstep's on every copy alike; a lone copy (no link: one copy, its own pads) keeps its latch. DC_COOP_MUTATE=putaway_by_presence
// (twin): the latch, as before.
bool PresencePlays(coop::MaybePlayer player) {
    if (!NetplayConfigured() || Mutated("putaway_by_presence")) {
        return PresenceCounted(player);
    }
    return NetplayJoinerPlays(player);
}

bool StepPresence(coop::MaybePlayer who, bool *rejoined) {
    bool present;

    if (rejoined != nullptr) {
        *rejoined = false;
    }
    if (!who.joiner()) {
        return false;
    }
    const int slot = who.get().slot();

    if (Mutated("presence")) {
        present = true;
    } else if (NetplayConfigured() && !Mutated("presence_pad")) {
        // coop-p2absent: Online and Linked copies have a player 2 only while the link is up, on the
        // same tick on both (the session's own state). A host waiting for its guest, or after the guest
        // left, has none, whatever pads this PC has (it read its own pad 2 then: Xiao stood in the town
        // before anyone joined). DC_COOP_MUTATE=presence_pad is that old reading, for the test's twin.
        // coop-xiaoback: nor while a catch-up host records its solo play (NetplayLocalPlayer reads 1 then, e25c5592:
        // Xiao stood beside the lone host again). DC_COOP_MUTATE=presence_catchup is that reading, for the twin.
        // (coop-onepath S2: and the player plays here, NetplayJoinerPlays: every joiner by one rule)
        present = (Mutated("presence_catchup") ? coop::LinkPlayer().has() : NetplayPartnerLinked() || NetplayStayerMerge()) && NetplayJoinerPlays(who); // coop-localfix2
    } else if (NetplayOwnsPads()) {
        InputPadState state;

        present = NetplayJoinerPad(who, state); // (its own pad, coop-onepath S3)
    } else {
        present = InputGetPad(slot).connected;
    }

    COOP_LOCAL_FN(test) static int blip_start = -1;
    COOP_LOCAL_FN(test) static int blip_ticks = 0;

    if (blip_start == -1) {
        blip_start = -2;

        if (const char *blip = TestEnv("DC_COOP_BLIP")) {
            std::sscanf(blip, "%d,%d", &blip_start, &blip_ticks);
        }
    }

    int &calls = g_presence_calls[slot];

    calls++;

    if (blip_start >= 0 && calls >= blip_start && calls < blip_start + blip_ticks) {
        if (calls == blip_start) {
            std::printf("coop: test: player %d drops out for %d ticks at %d\n", slot + 1, blip_ticks, calls);
        }

        present = false;
    }

    // coop-quitgone (Jep's v0.3 playtest 1, report 12: "P2 sticks around for 5 seconds after they quit"): the latch is for a pad or a link
    // flag that blinks, never for a player who quit (their Quit Game, applied on every copy on one tick): gone at once. Before, the host's
    // session reset unloaded her body as the link went down, the latch still counted her for kAbsentTicks, and the next step loaded her
    // again beside him (by her pick, the floor checkpoint's) for 5 s. Her Leave (a closed game) and a drop the same: a link down is no blink.
    // DC_NETPLAY_MUTATE=gone_latched (twin): latched, as before.
    bool latch = !Mutated("blip") && !(NetplayConfigured() && NetplayLinkGone(who));

    int &was = g_presence_was[slot];
    int &absent = g_presence_absent[slot];

    absent = present ? 0 : absent + 1;

    bool counted = present || (latch && was == 1 && absent < kAbsentTicks);

    if ((int) counted != was) {
        if (was != -1 || counted) {
            std::printf("coop: player %d %s\n", slot + 1, counted ? "joins" : "leaves");
            std::fflush(stdout); // coop-p2absent: the tests stop an online host by its PID
        }

        // The old behaviour, for the twin only: back again beside the player.
        if (counted && was == 0 && !latch && rejoined != nullptr) {
            *rejoined = true;
        }

        was = counted;
    }

    return counted;
}

// (coop-onepath S2: the town's caller still steps the one beside the game's player; S6 calls it per joiner)
bool StepPresence(bool *rejoined) {
    return StepPresence(coop::BesidePlayer(), rejoined);
}

// coop-xiaoback: "link" is the player this copy plays in lockstep, 0 while a catch-up host records alone.
void PresenceTrace(const char *where, bool drawn) {
    static const bool on = TestEnvOn("DC_COOP_PRESENCE_TRACE");
    COOP_LOCAL_FN(log) static int        calls = 0;

    if (!on || calls++ % 60 != 0) {
        return;
    }

    std::printf("coop-presence: %s call %d link %d counted %d drawn %d\n", where, calls, NetplayPartnerLinked() ? coop::LinkPlayer().n() : 0, g_presence_was[coop::BesidePlayer().slot()], (int) drawn);
    std::fflush(stdout); // the tests stop an online host by its PID
}

// (coop-onepath S2: the town sync carries one latch, the one beside the game's player's; per player with the state set, S6/S8)
void PresenceGet(int *was, int *absent) {
    *was = g_presence_was[coop::BesidePlayer().slot()];
    *absent = g_presence_absent[coop::BesidePlayer().slot()];
}

void PresenceSet(int was, int absent) {
    g_presence_was[coop::BesidePlayer().slot()] = was;
    g_presence_absent[coop::BesidePlayer().slot()] = absent;
}

void PresenceResetForSession() {
    std::fill(std::begin(g_presence_was), std::end(g_presence_was), -1);
    std::fill(std::begin(g_presence_absent), std::end(g_presence_absent), 0);
}

// coop-warmreset (WS7): the DC_COOP_BLIP drop-out counts its ticks from the job's start, as from a fresh copy's.
void PartyResetForJob() {
    std::fill(std::begin(g_presence_calls), std::end(g_presence_calls), 0);
}

int PartyJobPresenceCalls() {
    int calls = 0;

    for (const int n : g_presence_calls) {
        calls += n;
    }
    return calls;
}

} // namespace coop

// coop-farcull (Jep's rc1 playtest: player 1 saw player 2's damage numbers from all the way across the floor): a damage number
// (CHitValue::Draw, a 2D sprite with no depth, so it showed through every wall) is drawn only where this copy's floor draws the
// world (coop::BeyondFloorDraw), as the other player's body is. Retail's own are always by its one player, whose cells are drawn.
// Linked copies on a floor only. DC_COOP_MUTATE=farcull_numbers (twin): every number drawn, as before.
bool CoopHitValueCulled(const void *slot, const float *world) {
    COOP_LOCAL_FN(log) static const void *seen[32] = {};
    COOP_LOCAL_FN(log) static signed char said[32] = {};
    COOP_LOCAL_FN(log) static float       at[32][3] = {};

    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer()) {
        return false;
    }

    coop::FloorCull cull;
    // (the twin's numbers are said too, drawn, so its row ends on them and fails on its own check)
    const bool      hidden = coop::BeyondFloorDraw(world, &cull) && !coop::Mutated("farcull_numbers");
    int             k = 0;

    while (k < 32 && seen[k] != nullptr && seen[k] != slot) {
        k++;
    }
    if (k < 32) {
        // (one line a number as it first draws or hides, and again when that changes; a number newly put in the slot, at
        // another place, says itself anew)
        const auto *value = static_cast<const CHitValue *>(slot);
        const bool  fresh = seen[k] == nullptr || value->pos[0] != at[k][0] || value->pos[1] != at[k][1] || value->pos[2] != at[k][2];
        const int   state = hidden ? 1 : 2;

        seen[k] = slot;
        if (fresh || said[k] != state) {
            std::fprintf(stderr, "coop-farcull: damage number %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws within %.0f), link tick %lld\n",
                         hidden ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist, cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach,
                         (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
        said[k] = (signed char) state;
        at[k][0] = value->pos[0];
        at[k][1] = value->pos[1];
        at[k][2] = value->pos[2];
    }
    return hidden;
}

// coop-farcull2 (Jep's rc1 notes, left by coop-farcull: a monster the other player woke, and its hit sparks, drawn floating in the dark
// across the floor): a monster only another player woke (this copy's own player past its wake distance, clip_distance, so retail would
// not have it awake for him) is drawn only where this copy's floor draws the cell under it (coop::BeyondFloorDraw), as her body and her
// damage numbers are. One this copy's own player woke is drawn as retail draws it. Linked copies on a floor only.
// What CMonstorUnit::DrawMonstor writes that the tick reads (its motion step, the frame's place, its effects' and events' points, the
// events' timers) runs for a hidden monster too, as before; only the drawing is left out (monstorunit.cpp, the recipe).
// 0 drawn; 1 hidden (posed, not drawn); 2 skipped whole, writes and all (DC_COOP_MUTATE=farcull_monster_skip, the twin: the naive cull,
// which parts the copies). DC_COOP_MUTATE=farcull_monster_drawn (twin): every monster drawn, as before, and said.
namespace {
// coop-drawwrite: this copy's own player, as this copy draws the floor round it (her body on her copy).
// B seat runs, G8 (Jep 12-01): a joiner's copy, any player 2-6 linked, measures from its own player's body; the host's copy and a copy apart
// from the game's player, as before. It was player 2's copy by number (ActorLocalIndex() == 1), so players 3-6 measured from player 1's place:
// a monster he woke across the floor was drawn floating in the dark on their screens (test_farcull's mirror row at seat 3).
// DC_COOP_MUTATE=farcull_own_two (twin): player 2's copy by number, as before.
void OwnPlayerAt(float *own) {
    const coop::MaybePlayer me = coop::LinkPlayer();

    if (coop::Mutated("farcull_own_two") ? coop::ActorLocalIndex() == 1 : me.joiner()) {
        const int slot = coop::Mutated("farcull_own_two") ? coop::PlayerSlot(2) : me.get().slot(); // pair: the twin's old body

        sceVu0CopyVector(own, coop::g_bodies[slot].pos);
    } else {
        coop::PlayerDrawnAt(own);
    }
    own[3] = 1.0f;
}

// coop-drawwrite: the centre this copy's floor draw goes round (DrawDungeon's CoopViewFrame: her body on her copy while it shows
// her view), the "player" a detail distance is measured from.
void ViewCentreAt(float *own) {
    CFrameVu1 *centre = CoopViewFrame();

    if (centre != nullptr) {
        sceVu0CopyVector(own, centre->position);
    } else {
        sceVu0CopyVector(own, CharaMain.pos);
    }
    own[3] = 1.0f;
}

bool g_dormant_hidden[16] = {}; // (this copy's own: which sleeping monsters this draw poses but does not draw)
COOP_LOCAL(g_dormant_hidden, "(this copy's own: which sleeping monsters this draw poses but does not draw)");
} // namespace

// coop-drawwrite (localaudit 3.8 / Jep's 5.3: detail distance is each player's own): whether this copy draws sleeping monster i,
// that is, whether it is within this copy's own video.detail_distance of this copy's own player. Only the drawing goes by it: the
// motion of every sleeping monster on the floor is stepped on every copy alike (DrawMonstorDetail, recipe 0036), so what one
// player's setting leaves out of their screen never stops what another's shows, and the copies never part over it.
bool CoopDormantDrawn(int i) {
    if (NowMonstorUnit == nullptr || i < 0 || i >= 16) {
        return false;
    }
    sceVu0FVECTOR at;
    sceVu0FVECTOR own;

    NowMonstorUnit->chara[i][0].GetPosition(at);
    at[3] = 1.0f;
    ViewCentreAt(own);
    return DistVector(own, at) < dc::platform::ConfigDetailDistance();
}

void CoopDormantHide(int i, bool hide) {
    if (i >= 0 && i < 16) {
        g_dormant_hidden[i] = hide;
    }
}

// coop-herscreen: where this copy's floor draw measures "near" from: its draw centre (her body on her copy while it shows her view),
// player 1 unlinked as retail. DC_COOP_MUTATE=herscreen_p1 (twin): player 1 on every copy, as before.
void CoopDrawCentreAt(float *out) {
    if (coop::LinkPlayer().has() && !coop::Mutated("herscreen_p1")) {
        ViewCentreAt(out);
    } else {
        sceVu0CopyVector(out, CharaMain.pos);
        out[3] = 1.0f;
    }
}

// coop-herscreen: DC_COOP_TEST_TRAP_TRACE=1, each draw of a revealed trap circle (CDungeonMap::DrawTrapCircle): "coop-trapdraw: circle N
// drawn|not drawn on this copy, D from this copy's centre (the floor draws within R), state S, link tick T".
void CoopTrapCircleTrace(int i, bool drawn, float from, float reach, int state) {
    static const bool on = TestEnvOn("DC_COOP_TEST_TRAP_TRACE");

    if (on) {
        std::fprintf(stderr, "coop-trapdraw: circle %d %s on this copy, %.0f from this copy's centre (the floor draws within %.0f), state %d, link tick %lld\n", i,
                     drawn ? "drawn" : "not drawn", from, reach, state, (long long) NetplayLinkTick());
    }
}

// coop-drawwrite: DC_COOP_DETAIL_TRACE=1, each draw of a sleeping monster: whether this copy drew it, its distance from this copy's
// player, this copy's setting and its motion's frame, "coop-detail: monster ..." (what a test compares frame by frame).
void CoopDormantTrace(int i, bool drawn) {
    static const bool on = TestEnvOn("DC_COOP_DETAIL_TRACE");

    if (!on || NowMonstorUnit == nullptr || i < 0 || i >= 16) {
        return;
    }
    CCharacter   &chara = NowMonstorUnit->chara[i][0];
    sceVu0FVECTOR at;
    sceVu0FVECTOR own;
    int           index = -1;
    int           set = 0;

    chara.GetPosition(at);
    at[3] = 1.0f;
    ViewCentreAt(own);
    tagMOTION_TYPE *motion = chara.motion_no >= 0 ? chara.GetMotionParam(chara.motion_no, &index, nullptr, nullptr, &set) : nullptr;
    const float     detail = dc::platform::ConfigDetailDistance();
    COOP_LOCAL_FN(log) static int      draws = 0;

    std::fprintf(stderr,
                 "coop-detail: monster %d asleep, %s on this copy, %.0f from this copy's player (detail %s%.0f), %.0f from player 1 and %.0f from player 2, motion %d "
                 "time %.3f, draw %d, link tick %lld\n",
                 i, drawn ? "drawn" : "hidden", DistVector(own, at), std::isinf(detail) ? "all, " : "", std::isinf(detail) ? 0.0f : detail, DistVector(CharaMain.pos, at),
                 coop::g_bodies[coop::PlayerSlot(2)].visible ? DistVector(coop::g_bodies[coop::PlayerSlot(2)].pos, at) : -1.0f, chara.motion_no, motion != nullptr ? motion->state.time : -1.0f, ++draws,
                 (long long) NetplayLinkTick());
}

int CoopMonsterCulled(int i) {
    COOP_LOCAL_FN(log) static signed char said[16] = {};
    COOP_LOCAL_FN(log) static const void *unit_seen = nullptr;

    if (i >= 0 && i < 16 && g_dormant_hidden[i]) { // coop-drawwrite: asleep past this copy's own detail distance: posed and stepped, not drawn
        return 1;
    }
    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer() || NowMonstorUnit == nullptr || i < 0 || i >= 16) {
        return 0;
    }
    if (unit_seen != NowMonstorUnit) { // (a new floor's unit: every monster says itself anew)
        unit_seen = NowMonstorUnit;
        std::memset(said, 0, sizeof said);
    }
    sceVu0FVECTOR at;
    sceVu0FVECTOR own;

    NowMonstorUnit->chara[i][0].GetPosition(at);
    OwnPlayerAt(own);
    at[3] = 1.0f;
    const float     from_own = DistVector(own, at);
    const float     wake = NowMonstorUnit->monster[i].clip_distance;
    coop::FloorCull cull;
    const bool      dark = coop::BeyondFloorDraw(at, &cull);
    const bool      hidden = from_own >= wake && dark && !coop::Mutated("farcull_monster_drawn");
    const int       state = hidden ? 1 : 2;

    if (said[i] != state) {
        said[i] = (signed char) state;
        std::fprintf(stderr, "coop-farcull: monster %d %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws within %.0f), %.0f from this copy's player (wakes within %.0f), link tick %lld\n",
                     i, hidden ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist, cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach,
                     from_own, wake, (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    if (!hidden) {
        return 0;
    }
    return coop::Mutated("farcull_monster_skip") ? 2 : 1;
}

// coop-farcull2: a hit spark, a hit's point mark or a weapon's element burst (gameloop.cpp's MainDraw; each one's Draw only draws, its
// Step is the tick's) is drawn only where this copy's floor draws the cell it is in, as a damage number is. Linked copies on a floor only.
// kind: 0 spark (CHitMark), 1 point mark (CHitPointMark), 2 element (CWeaponElement). DC_COOP_MUTATE=farcull_sparks (twin): every one
// drawn, as before, and said.
bool CoopSparkCulled(int kind, int slot, const float *world) {
    COOP_LOCAL_FN(log) static float said_at[3][32][3] = {};
    COOP_LOCAL_FN(log) static signed char said[3][32] = {};

    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer() || world == nullptr || kind < 0 || kind > 2) {
        return false;
    }
    coop::FloorCull cull;
    const bool      hidden = coop::BeyondFloorDraw(world, &cull) && !coop::Mutated("farcull_sparks");

    if (slot >= 0 && slot < 32) {
        const int  state = hidden ? 1 : 2;
        float     *was = said_at[kind][slot];
        const bool fresh = was[0] != world[0] || was[1] != world[1] || was[2] != world[2];

        if (fresh || said[kind][slot] != state) {
            static const char *const names[3] = {"hit spark", "hit mark", "element burst"};

            std::fprintf(stderr, "coop-farcull: %s %d %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws within %.0f), link tick %lld\n",
                         names[kind], slot, hidden ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist,
                         cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach, (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
        said[kind][slot] = (signed char) state;
        was[0] = world[0];
        was[1] = world[1];
        was[2] = world[2];
    }
    return hidden;
}
