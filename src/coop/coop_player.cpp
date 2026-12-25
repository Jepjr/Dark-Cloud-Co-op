#include "coop/game_ns.hpp"
#include "coop/coop_player.hpp"
#include "coop/coop_camera.hpp" // coop-onepath S2: BesidePlayer
#include <libvu0.h>

#include "btactstatus.hpp"
#include "coop/coop.hpp"
#include "userstatus.hpp"

#include "dun/gameloop.hpp"
#include "main.hpp"

#include "coop/coop_actor.hpp"
#include "coop/coop_combat.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_members.hpp"
#include "coop/coop_roles.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/coop_steps.hpp"
#include "coop/netplay.hpp"

// R3 (r3-design.md 0R): where player p's state lives. See coop_player.hpp.

namespace coop {

coop::MaybePlayer Resident() {
    return coop::PlayerFromWire(ResidentPlayer());
}

int ResidentPlayer() {
    if (const int swapped = ActorSwapped(); swapped >= 0) {
        return ActorNumber(swapped);
    }
    return RolesResidentPlayer();
}

// coop-ownobjsweep: the game's player by the roles alone (ResidentPlayer but an actor swap's: a swap is a step's own, inside one call).
int RolesResidentPlayer() {
    if (const int owner = CoopWorldsStoryOwner(); owner != 0) {
        return owner;
    }
    // R3 S11 (Jep 11-29): her floor's opening scene, joined, is hers to its end on every copy (coop-sceneowner: her pad, her member the
    // game's player, the handover in the state set): his copy said player 1 there, hers 2, so the two read the pair's slots differently
    // (her record a body on his copy, none on hers) and, once his walk-in was his own body, parted (g_bodies[1], test_descent). Twin
    // walker_partner_slot: as before (his copy player 1).
    // (coop-onepath S2: hers is the joiner beside him, BesidePlayer, whatever its number: it said player 2, so at --seat 3 player 3's body,
    // the game's player in her scene, was stepped as a body on its own record: test_descent's walk-in rows OUT OF SYNC at --seat 3)
    // (coop-lessonowner: by the scene's own word, in or out of the lockstep: the joiner beside him was another while its owner caught up)
    if (const coop::MaybePlayer scene = CoopWorldsSceneOwner(); scene.has() && !Mutated("walker_partner_slot")) {
        return (CoopWorldsMutated("scene_owner_two") ? coop::BesidePlayer() : scene.get()).slot() + 1;
    }
    // (GamePlayer: 0 the roles of player 1's group; the leader of a group without him, or a joiner's own player apart, on a floor; -1 off a floor)
    const int game = GamePlayer();

    if (game == 0) {
        return 1;
    }
    if (game < 0) {
        return 0;
    }
    // R3 S9b: the player GamePlayer names (it was 2 for every group apart without player 1, player 3's copy alone too)
    return game + 1;
}

int RoleEntryPlayer(int entry) {
    const int resident = ResidentPlayer();

    if (resident <= 1 || resident > kMaxPlayers || Mutated("role_entry_one")) {
        return entry;
    }
    return entry == 1 ? resident : entry == resident ? 1 : entry;
}

int PlayerRoleEntry(int player) {
    return RoleEntryPlayer(player); // (the trade is its own inverse)
}

PlayerOwn &ResidentOwn() {
    const int resident = ResidentPlayer();

    return g_own[resident >= 1 && resident <= kMaxPlayers ? resident - 1 : 0];
}

bool PosOf(coop::MaybePlayer player, float *out) {
    if (player.none()) {
        return false;
    }
    if (mode == GAME_MODE_EDIT) { // (a town)
        return CoopTownPlayerPos(player, out);
    }
    if (mode != GAME_MODE_DUNGEON) {
        return false;
    }
    if (player == coop::Resident()) {
        for (int i = 0; i < 3; i++) {
            out[i] = CharaMain.pos[i];
        }
        out[3] = 1.0f;
        return true;
    }
    const Partner &body = g_bodies[player.get().slot()];

    if (!BodyStands(player.get().slot())) { // (coop-ownobjsweep: BodyStands reads the body by shared state)
        return false;
    }
    for (int i = 0; i < 3; i++) {
        out[i] = body.pos[i];
    }
    out[3] = 1.0f;
    return true;
}

bool DownOf(coop::MaybePlayer player) {
    if (player.has() && player == coop::Resident()) {
        return PlayerLiesDown();
    }
    return BodyDown(player);
}

bool TargetPoseOf(coop::MaybePlayer player, float *pos, float *heading, int *since_attack, int *chara, bool *globals) {
    if (player.none()) {
        return false;
    }
    if (player == coop::Resident()) {
        sceVu0CopyVector(pos, CharaMain.pos);
        if (heading != nullptr) {
            sceVu0CopyVector(heading, BtActStatus.input_direction);
        }
        if (since_attack != nullptr) {
            *since_attack = BtActStatus.frames_since_attack;
        }
        if (chara != nullptr) {
            *chara = UserStatus->cur_chara;
        }
        if (globals != nullptr) {
            *globals = true;
        }
        return true;
    }
    if (globals != nullptr) {
        *globals = false;
    }
    // (a body: playing here and on the floor, CoopPartnerTarget's test without its down; DC_COOP_MUTATE=bodies_two_only (test_six's
    // twin): the seats' bodies never, as before wave 2d)
    const int slot = player.get().slot();

    if (!Enabled() || !BodySlotPlays(slot) || (NetplaySeatPlays(player) && Mutated("bodies_two_only"))) {
        return false;
    }
    const Partner &body = g_bodies[slot];

    if (!body.visible) {
        return false;
    }
    sceVu0CopyVector(pos, (float *) body.pos);
    if (heading != nullptr) {
        sceVu0CopyVector(heading, (float *) body.heading);
    }
    if (since_attack != nullptr) {
        *since_attack = body.since_attack;
    }
    if (chara != nullptr) {
        *chara = body.loaded_chara;
    }
    return true;
}

// (R3 S11, Jep 11-29: also at the motion's, the step's and the draw's starts: a stay, split or merge changes the roles inside the world's
// tick, after its start, and the lint then named the new body scopes by the old resident: CoopBeforeMotion's every-body loop, which
// skips the live resident, said "resident's body" for player 1's body the tick she became the game's player. A lint's hint, no rule.)
void ResidentHintTick() {
    g_resident_slot_hint = ResidentSlotPlayer() - 1;
    RolesTick(); // coop-v04-roles: a change of the game's player runs its movers, or says the hand-over missing
    StepsTick(); // coop-v04-steps: a primitive change with no transition of its kind (the check's (b))
}

// coop-ownobjsweep: the player whose body slot holds no body by the roles (ResidentSlotPlayer, an actor swap's aside): BodyLoaded's.
int NoBodySlotPlayer() {
    if (CoopWorldsStoryTaker() >= 2 && g_story_role.from >= 1) {
        return g_story_role.from;
    }
    return RolesResidentPlayer();
}

int ResidentSlotPlayer() {
    // (DC_WORLDS_MUTATE=story_role_slot_two, the story's twin, gives no taker but player 2)
    if (CoopWorldsStoryTaker() >= 2 && g_story_role.from >= 1) {
        return g_story_role.from;
    }
    return ResidentPlayer();
}

// coop-scopecrash2: DC_COOP_MUTATE=sender_resident_body (twin): any player 2-6's slot opened, the game's player's too, as before.
PlayerBodyScope::PlayerBodyScope(int player) {
    if (player >= 1 && player <= kMaxPlayers && (player != ResidentSlotPlayer() || (player >= 2 && Mutated("sender_resident_body")))) {
        open_.emplace(BodySlotOf(player));
    }
}

bool PlaysAsBody(coop::MaybePlayer player) {
    return player.has() && player != coop::Resident() && PlayerBodyPlays(player);
}

} // namespace coop
