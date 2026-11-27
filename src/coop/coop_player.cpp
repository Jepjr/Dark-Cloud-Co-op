#include "coop/game_ns.hpp"
#include "coop/coop_player.hpp"

#include "dun/gameloop.hpp"
#include "main.hpp"

#include "coop/coop_actor.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_members.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"

// R3 (r3-design.md 0R): where player p's state lives. See coop_player.hpp.

namespace coop {

int ResidentPlayer() {
    if (const int swapped = ActorSwapped(); swapped >= 0) {
        return ActorNumber(swapped);
    }
    if (const int owner = CoopWorldsStoryOwner(); owner != 0) {
        return owner;
    }
    // (GamePlayer: 0 the roles of player 1's group; 1 a group apart without him, on a floor; -1 off a floor)
    const int game = GamePlayer();

    if (game == 0) {
        return 1;
    }
    if (game < 0) {
        return 0;
    }
    // S1a's probe (r3-design.md 0R): in a group apart without player 1 (players 2 and 3), BOTH copies hold player 2 in the globals
    // (player 3's copy plays her member as the game's player): what the split's role swap makes ("player 2's copy stays with player 2
    // as the game's own player"), and the group's leader. A group apart without player 2 (or a joiner alone) would also name player
    // 2 here, absent: that two-player shape is S9b's (the worlds' roles), with its row; R3 S1 changes no behaviour.
    return 2;
}

PlayerOwn &ResidentOwn() {
    const int resident = ResidentPlayer();

    return g_own[resident >= 1 && resident <= kMaxPlayers ? resident - 1 : 0];
}

bool PosOf(int player, float *out) {
    if (player < 1 || player > kMaxPlayers) {
        return false;
    }
    if (mode == GAME_MODE_EDIT) { // (a town)
        return CoopTownPlayerPos(player, out);
    }
    if (mode != GAME_MODE_DUNGEON) {
        return false;
    }
    if (player == ResidentPlayer()) {
        for (int i = 0; i < 3; i++) {
            out[i] = CharaMain.pos[i];
        }
        out[3] = 1.0f;
        return true;
    }
    const Partner &body = g_bodies[PlayerSlot(player)];

    if (body.chara == nullptr || !BodyStands(PlayerSlot(player))) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        out[i] = body.pos[i];
    }
    out[3] = 1.0f;
    return true;
}

void ResidentHintTick() {
    g_resident_slot_hint = ResidentPlayer() - 1;
}

bool PlaysAsBody(int player) {
    return player >= 1 && player <= kMaxPlayers && player != ResidentPlayer() && PlayerBodyPlays(player);
}

} // namespace coop
