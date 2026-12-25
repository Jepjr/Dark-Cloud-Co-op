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
#include "platform/paths.hpp" // coop-savefail-older: PathsDisplay (on a blank line: COOP_STATE names go by line number)
#include <chrono> // coop-b1mergehide2: DrawBlocksSnapshotApplied's timing (on a blank line: a COOP_LOCAL is keyed by its line in this one translation unit)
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
#include "coop/netplay_test.hpp" // coop-rejointwin: NetplayMutated (on a blank line: as <chrono> above)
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
#include "weaponeffect.hpp" // root1 step 5: each body's weapon trail
#include "shot_effect.hpp"           // root1 step 6: each body's shot pools
#include "shot_firebar.hpp"
#include "hit_machingun_effect.hpp"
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
extern CSHOT           *NowShotData; // root1 step 6 (gameloop.cpp): the game's player's pools
extern CSHOT_MACHINGUN OzumondShot;
extern CSHOT_FIREBAR   OzumondFire;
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
bool Pickable(int chara) {
    bool joined = MemberAvailable(UserStatus, chara) || (UserStatus->party_size <= 1 && (chara <= CHARA_XIAO));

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

bool TestStarterWeapon(int chara) {
    static const int starter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                   ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};

    if (UserStatus == nullptr || chara < 0 || chara >= 6) {
        return false;
    }
    if (UserStatus->equipped_weapon_slot[chara] < 0) {
        ((CDngStatusData *) UserStatus)->GetItem(starter[chara], 0);
        UserStatus->equipped_weapon_slot[chara] = 0;
    }
    return UserStatus->chara_weapons[chara][UserStatus->equipped_weapon_slot[chara]].item_no > 0;
}

void PartyTestHooks(bool apply) {
    bool &hooked = g_party_hooks.hooked;

    if (!hooked) {
        hooked = true;

        if (!apply) {
            if (TestEnv("DC_COOP_PARTY") != nullptr || TestEnv("DC_COOP_PARTNER") != nullptr) {
                std::printf("coop: party test hooks not applied: this copy takes the host's game\n");
            }
            return;
        }

        if (const char *party = TestEnv("DC_COOP_PARTY")) {
            UserStatus->party_size = (s8) std::clamp(std::atoi(party), 1, 6);

            // Each member joined this way gets its starting weapon, as joining the party gives it, so
            // the player's own swap onto it finds one equipped.
            for (int i = 1; i < UserStatus->party_size; i++) {
                TestStarterWeapon(i);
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
        // DC_COOP_TEST_WEAPONFX_SLOT=n (coop-kocatchup): the slot the next elemental hit lights (CWeaponElFx) starts at n, as
        // a host that fought alone up to a catch-up join leaves it; at the floor's start, so the joiner takes it with his state.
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

    if (Pickable(CurOwn().choice)) {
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
    const coop::PlayerNum player = coop::BodyPlayerNo();
    SoundOwner            sound(player); // coop-menuse: its player's swap
    bool l3 = (pad.buttons & kInputL3) != 0;
    int  step = !l3 || Mutated("swap") ? 0 : (pad.buttons & kInputSelect) != 0 ? -1 : 1;
    bool pressed = step != 0 && !CurOwn().swap_held;

    CurOwn().swap_held = step != 0;

    if (!pressed || CurBody().down > 0 || CurBody().attacking || CurBody().loaded_chara < 0) {
        return;
    }

    for (int k = 1; k < 6; k++) {
        int i = (CurBody().loaded_chara + step * k + 6) % 6;

        if (Pickable(i) && SetPick(player.slot(), i, MemberWhy::kPick)) {
            SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
            std::printf("coop: pad %d swaps to %d (%s)\n", player.n(), i, charaNameTbl[i]);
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
BodySparkle g_sparkles[kMaxPlayers]; // (by player slot) role: by_number (each body's own sparkle)
COOP_LOCAL(g_sparkles, "this copy's drawing: each body's swap sparkle (presentation)");
} // namespace

void SparkleStart(coop::PlayerNum player) {
    if (NewChangeFx.motion_type.motion_info == nullptr || Mutated("sparkle_model_off")) {
        return;
    }
    BodySparkle &s = g_sparkles[player.slot()];

    s = BodySparkle{};
    s.on = true;
    s.state = NewChangeFx.motion_type.state;
    s.state.time = 1.0f; // (as GAME_TASK_CHARA_CHANGED starts the game's player's)
}

void SparkleTick(coop::PlayerNum player) {
    if (g_sparkles[player.slot()].on) {
        g_sparkles[player.slot()].ticks++;
    }
}

void DrawSwapSparkle() {
    const coop::PlayerNum player = coop::BodyPlayerNo();

    if (!g_sparkles[player.slot()].on || CurBody().chara == nullptr || NewChangeFx.motion_type.motion_info == nullptr) {
        return;
    }
    BodySparkle &s = g_sparkles[player.slot()];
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
        std::fprintf(stderr, "coop: test: P%d's sparkle model drawn at (%.0f %.0f), time %.1f of %.0f, stepped %lld\n", player.n(), pos[0], pos[2], s.state.time, end,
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

// root1 step 7b: the swap's (ActorSwapIn/Out): a body's step sets and steps the pulse statics as the game's player's, so its own are in
// them meanwhile (retail's BtCheckDamageProc pulses the player hit).
void PulseExchange(int slot) {
    if (slot >= 1 && slot < kMaxPlayers) {
        Pulse *mine = &g_pulse[slot];

        UnitAmbientAnimeExchange(mine->rgb, &mine->count, &mine->speed, &mine->timer, &mine->flag);
    }
}

// root1 step 5: each body's weapon trail (retail's CWeaponFx: its key routines Set it as they swing, motionDrive steps it, the floor's
// draw draws it), in the global while its swap lasts (WeaponFxExchange, ActorSwapIn/Out: the pulse's way), bound to its own weapon's
// blade (InitSet, as EquipWeaponFrame binds the game's player's) and coloured by its weapon's element (SetWeaponColor). Stepped and
// drawn as the game's player's (StepBodyWeaponFx in motionDrive, DrawBodyWeaponFx in the floor's draw).
CWeaponEffect g_weapon_fx[kMaxPlayers];
COOP_LOCAL(g_weapon_fx, "a draw's: each body's weapon trail (presentation; the key routines' Set under its swap)");
CFrame *g_weapon_fx_frame[kMaxPlayers] = {};
COOP_LOCAL(g_weapon_fx_frame, "a draw's: the blade each body's trail is bound to (presentation)");

CCharacter *g_resident_weapon = nullptr;
COOP_LOCAL(g_resident_weapon, "one swap's: the resident's weapon model, put back as the swap ends (nothing between ticks)");

void WeaponFxExchange(int slot, CCharacter *weapon) {
    if (slot < 1 || slot >= kMaxPlayers) {
        return;
    }
    g_resident_weapon = NowWeapon;
    if (weapon != nullptr) {
        NowWeapon = weapon;
    }
    std::swap(CWeaponFx, g_weapon_fx[slot]);
    if (weapon != nullptr) {
        if (g_weapon_fx_frame[slot] != weapon->frame) {
            CWeaponFx = CWeaponEffect{};
            CWeaponFx.InitSet(weapon->frame, (char *) "dcol0", (char *) "dcol1");
            g_weapon_fx_frame[slot] = weapon->frame;
        }
        SetWeaponColor(); // (its weapon's element: NowWeaponHave is its own in the swap)
    }
}

void WeaponFxBack(int slot) {
    if (slot < 1 || slot >= kMaxPlayers) {
        return;
    }
    std::swap(CWeaponFx, g_weapon_fx[slot]);
    NowWeapon = g_resident_weapon;
    g_resident_weapon = nullptr;
}

namespace {

// A body's trail while the blade it is bound to is still its weapon's (a weapon put away or a floor left lets it go: unbound).
bool BodyWeaponFxBound(int slot, CFrame *blade) {
    if (g_weapon_fx_frame[slot] != nullptr && blade != g_weapon_fx_frame[slot]) {
        g_weapon_fx_frame[slot] = nullptr;
        g_weapon_fx[slot] = CWeaponEffect{};
    }
    return g_weapon_fx_frame[slot] != nullptr;
}

} // namespace

// root1 step 6: each body's shot pools (retail's: Xiao's slingshot shots *NowShotData, Osmond's gun OzumondShot, flame OzumondFire and
// hit flashes OzumondShotEffect). Retail's routines fill them in its step (BattleActionPlay_*, under its swap: ShotsExchange), and
// motionDrive's world half steps them once a tick, reading NowWeaponHave as a shot hits (its element, flags and monster table:
// CSHOT::step, CSHOT_MACHINGUN::Step) and as it draws (CSHOT::draw's cell): a body's are stepped and drawn with its own weapon in
// NowWeaponHave (StepBodyShots, DrawBodyShots). Gameplay (their hits), so shared; trivially copyable as retail's are.
namespace {

struct BodyShots {
    CSHOT                 sling; // (NowShotData's)
    CSHOT_MACHINGUN       gun;
    CSHOT_FIREBAR         fire;
    CHIT_MACHINGUN_EFFECT flash;
};
BodyShots g_body_shots[kMaxPlayers] = {};

// What a body's pools hit with (no pointers in them; the flashes are a draw's): each live shot's place, flight, life and damage.
std::uint32_t BodyShotsSum(int slot) {
    const BodyShots &mine = g_body_shots[slot];
    state::Fnv       sum;

    for (int i = 0; i < 12; i++) {
        sum.Add(mine.sling.used[i]);
        if (mine.sling.used[i] != 0) {
            sum.Add(mine.sling.pos[i]), sum.Add(mine.sling.vector[i]), sum.Add(mine.sling.life[i]), sum.Add(mine.sling.damage[i]),
                sum.Add(mine.sling.halted[i]);
        }
    }
    for (int i = 0; i < 16; i++) {
        sum.Add(mine.gun.age[i]);
        if (mine.gun.age[i] > 0) {
            sum.Add(mine.gun.position[i]), sum.Add(mine.gun.velocity[i]), sum.Add(mine.gun.damage[i]), sum.Add(mine.gun.element[i]);
        }
    }
    for (int i = 0; i < 64; i++) {
        sum.Add(mine.fire.state[i]);
        if (mine.fire.state[i] >= 0) {
            sum.Add(mine.fire.position[i]), sum.Add(mine.fire.velocity[i]), sum.Add(mine.fire.particle_element[i]);
            if (i < 63) {
                sum.Add(mine.fire.damage[i]);
            }
        }
    }
    return sum.value;
}
// (v04-bodyshots: plain values, no address in them, and emptied at a new floor alone: a resync carries them, or a shot in flight on one
// copy parts every compare after it. DC_COOP_MUTATE=not_carried=g_body_shots (twin): left as each copy had them, as before.)
COOP_SHARED_SUM(g_body_shots, BodyShotsSum, COOP_IMAGE_ONLY, carried);
int g_body_shots_floor = -1; // (the floor they were emptied for: selectMapNo * 256 + floor)
COOP_SHARED(g_body_shots_floor);

void SwapPools(int slot) {
    BodyShots &mine = g_body_shots[slot];

    if (NowShotData != nullptr) {
        std::swap(*NowShotData, mine.sling); // (by value, as the others: NowShotData stays the game's pool)
    }
    std::swap(OzumondShot, mine.gun);
    std::swap(OzumondFire, mine.fire);
    std::swap(OzumondShotEffect, mine.flash);
}

// Each body's pools empty at a new floor, as the floor's start empties the game's player's (gameloop's floor init).
void BodyShotsFloor() {
    const int floor = UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1;

    if (floor == g_body_shots_floor) {
        return;
    }
    g_body_shots_floor = floor;
    for (BodyShots &shots : g_body_shots) {
        shots = BodyShots{};
        for (int i = 0; i < 16; i++) {
            shots.gun.damage[i] = 1;
        }
        for (int i = 0; i < 64; i++) {
            shots.fire.damage[i] = 1;
            shots.fire.state[i] = -1;
        }
    }
}

// A body's pools and weapon in retail's globals for its shots' step or draw (not a whole swap: nothing else of the body is read).
class ShotScope {
public:
    explicit ShotScope(int slot)
        : slot_(slot), weapon_(NowWeaponHave), main_(NowMainEffect) {
        NowWeaponHave = const_cast<WEAPON_HAVE *>(EquippedWeapon(g_bodies[slot].loaded_chara));
        NowMainEffect = BodyMainEffect(slot); // root1 design E
        SwapPools(slot);
    }
    ~ShotScope() {
        SwapPools(slot_);
        NowMainEffect = main_;
        NowWeaponHave = weapon_;
    }
    ShotScope(const ShotScope &) = delete;
    ShotScope &operator=(const ShotScope &) = delete;
    bool ready() const {
        return NowWeaponHave != nullptr;
    }

private:
    int           slot_;
    WEAPON_HAVE  *weapon_;
    CSHOT_EFFECT *main_;
};

} // namespace

// root1 design E: the body's own main effect (BodyMainEffect, loaded with its weapon) is NowMainEffect while its swap lasts: retail's
// key and battle actions Set their charged blows, shock waves, rings and flashes on it. The resident's (CharaMainEffect, or its crash
// one) is kept for the swap alone, as the weapon model is (g_resident_weapon).
CSHOT_EFFECT *g_resident_main_effect = nullptr;
COOP_LOCAL(g_resident_main_effect, "one swap's: the resident's main effect, put back as the swap ends (nothing between ticks)");

void MainEffectIn(int slot) {
    if (slot < 1 || slot >= kMaxPlayers) {
        return;
    }
    g_resident_main_effect = NowMainEffect;
    NowMainEffect = BodyMainEffect(slot);
}

void MainEffectBack(int slot) {
    if (slot < 1 || slot >= kMaxPlayers) {
        return;
    }
    NowMainEffect = g_resident_main_effect;
    g_resident_main_effect = nullptr;
}

// root1 design E: what a body's main effect hit since its last Walk (its charged blow's shot), taken there as its key's hits.
KeyHitsTaken g_effect_taken[kMaxPlayers] = {};
COOP_SHARED(g_effect_taken);

void EffectHitsTake(int slot, KeyHitsTaken &taken) {
    if (g_effect_taken[slot].any && !taken.any) {
        taken = g_effect_taken[slot];
    }
    g_effect_taken[slot] = KeyHitsTaken{};
}

// (an exchange: called again, the game's player's are back)
void ShotsExchange(int slot) {
    if (slot >= 1 && slot < kMaxPlayers) {
        SwapPools(slot);
    }
}

// motionDrive's world half, after the game's player's pools: each body's, its hits tagged as MarkHit tags a body's shot (retail's
// tags are its member's already; the water-on-kill flag is StepKills').
void StepBodyShots() {
    BodyShotsFloor();
    for (PlayerNum p : Joiners()) {
        if (g_bodies[p.slot()].loaded_chara < 0 || NowColData == nullptr) {
            continue;
        }
        ShotScope     scope(p.slot());
        unsigned char was[96];

        if (!scope.ready()) {
            continue;
        }
        // root1 design E: its main effect, as motionDrive steps the game's player's (NowMainEffect->Step); a hit it lands is its blow
        // (a charged blow's shot lands after its swing: Walk counts it with its key's, EffectHitsTake), tagged as its key's hits are.
        if (BodyMainEffectSteps(p)) {
            KeyHitsTaken hit;

            {
                BodyKeyHits hits(true, g_bodies[p.slot()].loaded_chara, hit);
                NowMainEffect->Step();
            }
            if (hit.any && !g_effect_taken[p.slot()].any) {
                g_effect_taken[p.slot()] = hit;
                g_effect_taken[p.slot()].motion = -1; // (a shot's: no swing of its own)
            }
        }
        if (Mutated("body_shots_off")) {
            continue;
        }
        for (int i = 0; i < 96; i++) {
            was[i] = NowColData->active[i] != 0 ? 1 : 0;
        }
        OzumondShot.Step();
        OzumondFire.Step();
        OzumondShotEffect.Step();
        NowShotData->step();
        for (int i = 0; i < 96; i++) {
            if (was[i] == 0 && NowColData->active[i] != 0 && (NowColData->hit[i].target_mask & 2) != 0) {
                NowColData->hit[i].weapon_flags &= ~0x10;
            }
        }
    }
}

void DrawBodyShots() {
    for (PlayerNum p : Joiners()) {
        if (g_bodies[p.slot()].loaded_chara < 0) {
            continue;
        }
        ShotScope scope(p.slot());

        if (scope.ready()) {
            NowShotData->draw();
            OzumondFire.Draw();
            OzumondShotEffect.Draw();
            if (BodyMainEffectLoaded(p.slot())) {
                NowMainEffect->Draw(); // root1 design E
            }
        }
    }
}

void StepBodyWeaponFx() {
    for (PlayerNum p : Joiners()) {
        if (BodyWeaponFxBound(p.slot(), BodyWeaponFrame(p.slot()))) {
            g_weapon_fx[p.slot()].Step();
        }
    }
}

void DrawBodyWeaponFx() {
    for (PlayerNum p : Joiners()) {
        if (BodyWeaponFxBound(p.slot(), BodyWeaponFrame(p.slot()))) {
            g_weapon_fx[p.slot()].Draw();
        }
    }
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
        BodyHoldUnhurt(kInvincibleTicks * 2);
    } else {
        BodyHoldUnhurt(kReviveInvincible); // (root1 step 7b: her retail count, invincible_frames)
        PulseSet(PulseOwner(), 160.0f, 1.0f, 255.0f, 0.0f, 0.0f); // (v03pt-b: the body's own player's, players 2-6)
    }
    std::fprintf(stderr, "coop-p2hurt2: player %d up: invincible %d\n", coop::BodyPlayerNo().n(), (int) BodyAct().invincible_frames);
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
    COOP_LOCAL_FN(test) static bool        reloaded = false;

    // Test hook (DC_COOP_PARTYSAVE_TEST=<dir>): once, pad 2's pick saved into dir, forgotten and loaded
    // back; then the player's member written as the pick, which loading must skip.
    COOP_LOCAL_FN(test) static bool        party_tested = false;

    // Test hook (DC_COOP_DOWN_FLOOR): the partner is held down at no life for as long as the party is
    // on the floor the run started on, so only a floor change can bring it up.
    COOP_LOCAL_FN(test) static int        start_floor = -100;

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
    const int  downed = coop::PlayerToWire(coop::BodyPlayerNo()); // (the revive's int entries: ReviveAsk, ReviveOffered, by number)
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
        for (const coop::PlayerNum reviver : coop::Players()) {
            if (const int r = coop::PlayerToWire(reviver); reviver_plays(r)) {
                ReviveAsk(r, downed, false); // coop-revive: up some other way: no question left waiting
            }
        }
        return false;
    }

    // coop-revivecross: the one rule the red mark reads too (near, up, and no nearer chest or door in reach of his Cross)
    bool near = false;
    int  revived_by = 0;

    for (const coop::PlayerNum reviver : coop::Players()) {
        const int r = coop::PlayerToWire(reviver);

        if (revived_by != 0) {
            break;
        }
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
        GetUp(MaxLife() / 4);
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

int LifeAimed() {
    const int chara = CurBody().loaded_chara;

    return OwnLife(chara) && UserStatus->life_step[chara] != 0 ? UserStatus->next_hp[chara] : Life();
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
    if (body == nullptr) {
        BodyEffectLoad(CurSlot(), chara); // root1 design E: its main effect with its weapon, as retail loads the player's (btitem, menu)
    }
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
    if (CurBodyObject() == nullptr || CurBody().chara->frame == nullptr) {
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
    if (chara <= 0 || chara >= 6 || (chara != CHARA_XIAO) || chara < status->party_size || EquippedWeapon(chara) != nullptr || Mutated("standin_weapon")) {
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
// stand-in the weapon she holds is marked again each tick. Each tick, in town and in the dungeon. Party status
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
    for (int c = 1; c < 6; c++) {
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

    if (key == CurBody().floor && !(CurBodyLoaded() && BlockEmpty())) {
        return;
    }

    bool was_down = CurBody().down > 0;
    int  chara = CurBody().loaded_chara;

    CurBody().floor = key;
    CurBody().down = 0;
    CurOwn().revive = 0;
    BodyAct().recoil_frames = 0; // (root1 step 7b: her retail counts)
    BodyAct().invincible_frames = 0;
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

    if (was_down && CurBodyObject() != nullptr) {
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
    // the weapon's mark, its textures her body's block.
    CurBody().hand_loaded = false;
    CurBody().hand_motion = -1;
    CurBody().held_out = false;
    if (chara == CHARA_XIAO || chara == CHARA_RUBY) {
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
            present::Scope swapper(present::For{coop::BodyPlayerNo()}, COOP_PRESENT_HERE);
            swapper.MayStep();
            PulseSet(PulseOwner(), 90.0f, 1.0f, 250.0f, 250.0f, 250.0f);
            SndSePlay(SE_SPARKLE, -1, 0);
            std::printf("coop: P%d's swap sparkle, member %d -> %d\n", coop::BodyPlayerNo().n(), was_loaded, chara);
            SparkleStart(coop::BodyPlayerNo()); // v03pt-fx2: and retail's sparkle model at the body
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
        // (coop-taintcheck4, the else-if below: a lockstep with a copy past the pair reads "past two" on every copy (CopiesAt); it parts only in a
        // lockstep of the host and the pair partner alone (the host's star_left, StarJoinAny, a joiner's own join), and there a body loads again on
        // its record's floor only as its seat enters (a merge, a catch-up, a join: the pair's way onto a floor is a split and a merge, job
        // 00639324196637648858-43416), which the seat-entry word says on every copy)
        // localtaint: the OR is alike on every copy (above)
    } else if ((was_loaded >= 0 || !Mutated("group_word_unloaded")) && was_floor == selectMapNo * 256 + UserStatus->cur_floor &&
               (NetplayGroupPastTwo() || (SeatEnteringSlot() == CurSlot() && !Mutated("seat_entry_link_placed")) ||
                (NetplayHostTakesGroupState() && !Mutated("group_replay_placed"))) &&
               !Mutated("group_reload_placed")) {
        // coop-six6 (C3, the floor rejoin): a body loaded again on the floor it already stands on (its block emptied, a member's change at a
        // player's rejoin) keeps its place, the group's state set's, on every copy. Placed beside player 1 again, each copy put it where its own
        // spot search found room: players 2 and 3 stacked on one spot on the group's copies, player 2 elsewhere on player 3's (459 against 483).
        // A pair keeps the floor rule as before. DC_COOP_MUTATE=group_reload_placed (twin): placed beside player 1, as before.
        // (coop-floorrejoindesync, Jep's v0.4 playtest 12-09 01:42: and a body loaded afresh as its seat comes into the lockstep, a pair's too: every
        // copy loads it on that tick, but "past two" is each copy's own link word (the host serving the star join says yes, the joiner just out of
        // its replay no): after every catch-up of player 2's his copy kept her where the set had her and hers put her beside him, OUT OF SYNC at
        // the next check, and so round again. DC_COOP_MUTATE=seat_entry_link_placed (twin): by the link's word alone, as before.)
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
// is back.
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

#include "coop/coop_party_members.ipp" // (members, loans and stand-ins)
#include "coop/coop_party_snapshot.ipp" // (the bodies' blocks and motions through a snapshot)
#include "coop/coop_party_gapstandin.ipp" // (the gap stand-in, walls and walk-ins)
}
