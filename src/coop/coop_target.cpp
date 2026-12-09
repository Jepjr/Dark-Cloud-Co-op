#include "coop/game_ns.hpp"
#include "coop/netplay.hpp" // coop-six: NetplayLinkTick (a test line)
#include "coop/coop_camera.hpp" // coop-onepath S2: BesidePlayer (a test line)
#include <libvu0.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "btactstatus.hpp"
#include "coop/coop.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp" // R3 S3
#include "coop/coop_actor.hpp"  // coop-downmenu: kMaxPlayers
#include "coop/coop_combat.hpp" // coop-downmenu: PlayerDown
#include "coop/coop_opener.hpp" // coop-v03pt2-chests: PlayerPresenting
#include "coop/netplay.hpp"     // coop-downtarget: NetplayLinkTick
#include "dun/gameloop.hpp"
#include "mathutil.hpp"
#include "monstorunit.hpp"
#include "runscript.hpp"
#include "runscript_opcodes.hpp"
#include "userstatus.hpp"
#include "coop/coop_state.hpp"

// The monster script opcodes that read where the player stands, retail's (ps2/src/runscript_opcodes.cpp)
// with CharaMain's position replaced by that of whichever co-op player the monster goes after. Without co-op, or
// with the partner off the floor, that is always the player; a player lying down is no one's (coop-downmenu).

namespace {

// Distance the other player has to be nearer by before a monster turns to it, so that one standing
// between the two does not swap every tick.
constexpr float kSwitchMargin = 15.0f;

// Whom each monster goes after: 0 the player, 1 the partner; coop-six wave 2d: 2-5 the bodies of players 3-6 (test seats only).
int g_target[16];
COOP_SHARED(g_target);

int GetStackInt(RS_STACKDATA *argument) {
    if (argument->type == RS_FLOAT) {
        return (int) argument->f;
    }

    return argument->i;
}

float GetStackFloat(RS_STACKDATA *argument) {
    if (argument->type == RS_INT) {
        return (float) argument->i;
    }

    return argument->f;
}

void SetStack(RS_STACKDATA *argument, int value) {
    if (argument->type == RS_PTR) {
        argument->p->i = value;
    }
}

void SetStack(RS_STACKDATA *argument, float value) {
    if (argument->type == RS_PTR) {
        argument->p->f = value;
    }
}

struct Target {
    float position[4];
    float heading[4];
    int   since_attack;
    int   chara;
    bool  globals; // (the game's player: his swing timer is BtActStatus's, _GUARD_SEARCH writes it)
};

// Retail's one player, the game's globals (CharaMain): what every monster reads with no player it can go after.
Target GlobalsTarget() {
    Target out;

    sceVu0CopyVector(out.position, CharaMain.pos);
    sceVu0CopyVector(out.heading, BtActStatus.input_direction);
    out.since_attack = BtActStatus.frames_since_attack;
    out.chara = UserStatus->cur_chara;
    out.globals = true;
    return out;
}

// The body of player index + 1 as a monster's target: where it stands, its heading, its swing timer and member. False while it cannot be
// gone after: no body on the floor (players 3-6: test seats only, coop-six), or lying down.
// coop-downmenu (the developer's rc5b playtest, 11-19: "enemies dont stop targeting dead players"): the pick began from player 1 whatever he was and
// asked only the partner whether she stood (CoopPartnerTarget), so with him down every monster near him kept going after him, swinging at
// a body its blows cannot hurt, while she stood by untouched. Retail never had a player lying down in play (its down is the game over),
// so its scripts never asked. Now a player lying down is no one's target; a revived one is again. With every player down the game's death
// runs that tick (PlayerDownStep: the game over), and the monsters read player 1 as retail's do through it.
// DC_COOP_MUTATE=target_down (twin): a downed player is a target as before (any one).
// R3 S3 (r3-design.md 8, Lane A): one rule for player p = index + 1, the game's player (the resident) or a body alike (coop_player.cpp
// TargetPoseOf). It was index 0 = the globals, 1 = slot 1 read outside any scope, 2-5 the seats: in a group apart without player 1
// the game's player was named player 1 (a target gone after by the wrong number), and player 2's slot was read for whoever paired.
// coop-v03pt2-chests (Jep's v0.3 playtest 2, items 10/10b): an opener stays unhurt through its chest's or Atla's presentation (Jep's
// rule), and a monster kept that player as its target and stood over it, so another player walking up was left alone ("enemies can be
// cheesed"). Now a player in its own presentation (PlayerPresenting: the world's, alike on every copy) is no target while another
// player can be one; the rest is the rules above and below unchanged: the nearest target by distance, and a monster with no target
// within its wake reach idles (CoopMonsterIdles, coop-downtarget: never a chase across the floor). With no other player to go after
// (alone, or every other down or presenting) the monsters read the opener as before. DC_COOP_MUTATE=opener_targeted (twin): the opener
// a target throughout, as before.
bool Presents(int player) {
    return coop::PlayerPresenting(coop::PlayerFromWire(player)) && !coop::Mutated("opener_targeted");
}

bool TargetFor(int index, Target &out, bool openers = true) {
    const int player = index + 1; // (Presents and PlayerDown: their int entries)

    if (!coop::TargetPoseOf(coop::PlayerAtSlot(index), out.position, out.heading, &out.since_attack, &out.chara, &out.globals)) {
        return false;
    }
    if (!openers && Presents(player)) {
        return false;
    }
    return !coop::PlayerDown(player) || coop::Mutated("target_down");
}

// Whether an opener in its presentation is a target now: only while no other player is (coop-v03pt2-chests).
bool OpenersTargeted() {
    Target any;

    for (int i = 0; i < coop::kMaxPlayers; i++) {
        if (TargetFor(i, any, false)) {
            return false;
        }
    }
    return true;
}

bool g_probe_asks = false; // (TargetOpcodeCheck asking: its pick is put back, so no "goes after" line)
COOP_LOCAL(g_probe_asks, "set and cleared inside one TargetOpcodeCheck call (a log switch)");

// The player the current monster goes after: the nearest it can go after, held until another is nearer by kSwitchMargin (or the one
// held can no longer be gone after).
Target TargetOf(int monster_no) {
    Target players[coop::kMaxPlayers];
    bool   can[coop::kMaxPlayers];
    float  distance[coop::kMaxPlayers] = {};
    int    any = 0;

    const bool openers = OpenersTargeted(); // (coop-v03pt2-chests)

    for (int i = 0; i < coop::kMaxPlayers; i++) {
        can[i] = TargetFor(i, players[i], openers);
        any += can[i] ? 1 : 0;
    }
    // (DC_COOP_TEST_TARGETS: and each change of whether a player can be gone after at all, with where it stands, by link tick)
    if (static const bool said = TestEnvOn("DC_COOP_TEST_TARGETS"); said) {
        COOP_LOCAL_FN(log) static int was[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};

        for (int i = 0; i < coop::kMaxPlayers; i++) {
            if (was[i] != (can[i] ? 1 : 0)) {
                was[i] = can[i] ? 1 : 0;
                std::fprintf(stderr, "coop-target: player %d %s at (%.1f %.1f) at link tick %lld\n", i + 1, can[i] ? "can be gone after" : "cannot be gone after",
                             players[i].position[0], players[i].position[2], (long long) NetplayLinkTick());
            }
        }
    }

    if (monster_no < 0 || monster_no >= 16) {
        return GlobalsTarget();
    }
    if (any == 0) { // every player down: retail's player (the game's death runs)
        g_target[monster_no] = 0;
        return GlobalsTarget();
    }

    float monster_position[4];

    NowMonstorUnit->chara[monster_no][0].GetPosition(monster_position);

    int nearest = -1;

    for (int i = 0; i < coop::kMaxPlayers; i++) {
        if (can[i]) {
            distance[i] = DistVector(monster_position, players[i].position);
            nearest = nearest < 0 || distance[i] < distance[nearest] ? i : nearest;
        }
    }

    int held = g_target[monster_no];

    if (held < 0 || held >= coop::kMaxPlayers || !can[held] || distance[nearest] + kSwitchMargin < distance[held]) {
        // Test hook (DC_COOP_TEST_TARGETS=1): each change of whom a monster goes after, by player number (index + 1).
        if (static const bool said = TestEnvOn("DC_COOP_TEST_TARGETS"); said && held != nearest && !g_probe_asks) {
            std::fprintf(stderr, "coop-target: monster %d goes after player %d (was %d) at link tick %lld\n", monster_no, nearest + 1, held + 1,
                         (long long) NetplayLinkTick());
        }
        held = nearest;
    }
    g_target[monster_no] = held;
    return players[held];
}

} // namespace

void CoopTargetReset() {
    for (int &target : g_target) {
        target = 0;
    }
}

// coop-downtarget (the developer's playtest 3: "if a monster is targeting a player that dies, that monster will switch to another player and try to
// attack them no matter how far away they are instead of following normal distance rules"): retail ends a chase by the monster's sleep
// past its wake distance + 10 of its player (CheckViewLevel below). A downed player's body keeps the monsters round it awake
// (coop-dungeonp2, OLD-50: they froze and vanished), and an awake monster's script goes after the player it reads (TargetOf: a standing
// one) however far: the downtrace showed it come from 658 to 353 of her across the floor. A monster kept up only by a downed body (no
// standing player within its wake distance + 10) now idles: its think waits (CMonstorUnit's step, recipe 0061) and its body stands in
// its first motion; once a standing player is within reach its think starts again from its own beginning, as from a sleep.
// DC_COOP_MUTATE=downtarget_keeps_chase (twin): its think goes on, after the far player.
bool CoopMonsterIdles(int monster_no) {
    static bool idle[16] = {};

    if (!coop::Enabled() || NowMonstorUnit == nullptr || monster_no < 0 || monster_no >= 16 || coop::Mutated("downtarget_keeps_chase")) {
        return false;
    }
    MONSTOR &monster = NowMonstorUnit->monster[monster_no];
    bool     now = false;

    if (monster.state == 2 && monster.hp > 0) {
        float at[4];

        NowMonstorUnit->chara[monster_no][0].GetPosition(at);
        bool       near = false;
        const bool openers = OpenersTargeted(); // (coop-v03pt2-chests: an opener in its presentation keeps none up while another can be gone after)

        for (int i = 0; i < coop::kMaxPlayers && !near; i++) {
            Target player;

            near = TargetFor(i, player, openers) && DistVector(at, player.position) <= 10.0f + monster.clip_distance;
        }
        now = !near;
    }
    // (stateless, so a copy that joined by the state set does as the others: idle, its think kept at its beginning and its body in its
    // first motion; the edges only logged)
    if (now) {
        NowMonstorUnit->script_state[monster_no] = 0;
        for (int j = 0; j <= monster.attachment_count; j++) {
            if (NowMonstorUnit->chara[monster_no][j].motion_no != 0) {
                NowMonstorUnit->chara[monster_no][j].SetMotion(0, 1);
            }
        }
    }
    if (now != idle[monster_no]) {
        idle[monster_no] = now;
        if (CoopDebug()) {
            std::printf("coop-target: monster %d %s, link tick %lld\n", monster_no,
                        now ? "idles: no standing player within its reach (a downed one keeps it up)" : "thinks again: a standing player within its reach",
                        (long long) NetplayLinkTick());
        }
    }
    return now;
}

int CoopMonsterTarget(int monster_no) {
    return monster_no >= 0 && monster_no < 16 ? g_target[monster_no] : 0;
}

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _GET_DISTANCE(RS_STACKDATA *stack, int argc) {
    int   monster_no = NowMonstorUnit->current_monster;
    float monster_position[4];
    float target_position[4];

    NowMonstorUnit->chara[monster_no][0].GetPosition(monster_position);

    if (argc == 1) {
        sceVu0CopyVector(target_position, TargetOf(monster_no).position);
    } else {
        target_position[0] = GetStackFloat(stack++);
        target_position[1] = GetStackFloat(stack++);
        target_position[2] = GetStackFloat(stack++);
    }

    SetStack(stack, DistVector(monster_position, target_position));
    return 1;
}
} // namespace dc::game

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _GET_POSITION(RS_STACKDATA *stack, int argc) {
    int   monster_no = NowMonstorUnit->current_monster;
    int   target = (int) GetStackFloat(stack++);
    float position[4];

    if (target == -1) {
        NowMonstorUnit->chara[monster_no][0].GetPosition(position);
    }

    if (target == -2) {
        sceVu0CopyVector(position, TargetOf(monster_no).position);
    }

    SetStack(stack++, position[0]);
    SetStack(stack++, position[1]);
    SetStack(stack, position[2]);
    return 1;
}
} // namespace dc::game

// Retail's falls off its end without a return value; the port's returns 1, as every other opcode
// that goes on with the script does.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _CHK_USER_INNER_PRODUCT(RS_STACKDATA *stack, int argc) {
    int   in_view;
    int   monster_no = NowMonstorUnit->current_monster;
    float min_cosine;
    float max_distance;
    float position[4];
    float rotation[4];
    float player[4];
    float away_from_player[4];

    in_view = 0;
    min_cosine = 1.0f - 0.011111111f * GetStackInt(stack++);
    max_distance = 100000;

    if (argc == 3) {
        max_distance = GetStackFloat(stack++);
    }

    sceVu0CopyVector(player, TargetOf(monster_no).position);
    NowMonstorUnit->chara[monster_no][0].GetPosition(position);
    NowMonstorUnit->chara[monster_no][0].GetRotation(rotation);
    float direction[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    float identity[4][4];
    float facing_matrix[4][4];

    sceVu0UnitMatrix(identity);
    sceVu0RotMatrixY(facing_matrix, identity, rotation[1]);
    sceVu0ApplyMatrix(direction, facing_matrix, direction);
    sceVu0Normalize(direction, direction);
    away_from_player[0] = position[0] - player[0];
    away_from_player[2] = position[2] - player[2];
    away_from_player[1] = 0.0f;
    away_from_player[3] = 1.0f;
    sceVu0Normalize(away_from_player, away_from_player);

    if (sceVu0InnerProduct(direction, away_from_player) >= min_cosine && DistVector(position, player) < max_distance) {
        in_view = 1;
    }

    SetStack(stack, in_view);
    return 1;
}
} // namespace dc::game

// For the partner, its own heading, swing timer and character stand in for the player's input
// direction, BtActStatus.frames_since_attack and the character in control.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _GUARD_SEARCH(RS_STACKDATA *stack, int argc) {
    int    monster_no = NowMonstorUnit->current_monster;
    Target target = TargetOf(monster_no);
    float  position[4];
    float  direction[4];
    float  distance;

    NowMonstorUnit->chara[monster_no][0].GetPosition(position);
    distance = DistVector(target.position, position);
    direction[0] = position[0] - target.position[0];
    direction[1] = 0.0f;
    direction[2] = position[2] - target.position[2];
    direction[3] = 1.0f;
    sceVu0Normalize(direction, direction);

    if (!target.globals) {
        if (sceVu0InnerProduct(target.heading, direction) >= 0.35) {
            target.since_attack = 3600;
        }
    } else if (sceVu0InnerProduct(BtActStatus.input_direction, direction) >= 0.35) {
        BtActStatus.frames_since_attack = 3600;
        target.since_attack = 3600;
    }

    SetStack(stack++, target.since_attack);
    SetStack(stack++, distance);
    SetStack(stack, target.chara);
    return 1;
}
} // namespace dc::game

// Retail's, with each monster's distance taken to the nearer of the two players: a monster wakes
// (state 2) when either comes within its clip distance and sleeps when both are past it, and the four
// nearest awake kept when more are up are the four nearest to either.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void CMonstorUnit::CheckViewLevel() {
    sceVu0FVECTOR player_position;
    sceVu0FVECTOR monster_position;
    int           sorted[16];
    int           active[16];
    sceVu0CopyVector(player_position, CharaMain.pos);
    // coop-dungeonp2: a body counts while it is on the floor, standing or down. Waking only by a standing
    // partner put the monsters round a downed one to sleep: they froze, and on her copy, far from the player,
    // stopped drawing (Jep: "enemies freeze and vanish when P2 dies"). Monsters still go after a player only
    // while it stands (TargetFor). DC_COOP_MUTATE=viewdown is the twin (a body down wakes none).
    // coop-six wave 2d (Jep 11-17: anything that responds to a character responds to the nearest of all players) and R3 S3: every
    // player but the game's (the resident, CharaMain above) by its body alike (TargetPoseOf); it was slot 1 outside any scope, then
    // the seats standing only.
    sceVu0FVECTOR more[coop::kMaxPlayers];
    int           more_count = 0;

    for (const coop::PlayerNum player : coop::Players()) {
        bool globals = true;

        if (coop::TargetPoseOf(player, more[more_count], nullptr, nullptr, nullptr, &globals) && !globals &&
            (!coop::PlayerDown(player.n()) || !coop::Mutated("viewdown"))) {
            more[more_count++][3] = 1;
        }
    }

    int active_count = 0;

    for (int i = 0; i < 16; i++) {
        active[i] = -1;
    }

    for (int i = 0; i < 16; i++) {
        sorted[i] = -1;
        monster[i].view_held = false;

        if (monster[i].state == -1 || monster[i].revealed == 0) {
            continue;
        }

        CCharacter *character = &chara[i][0];
        character->GetPosition(monster_position);
        monster_position[3] = 1;
        player_position[3] = 1;
        float distance = DistVector(player_position, monster_position);

        bool  by_partner = false; // (woken by a body, not the game's player)

        for (int k = 0; k < more_count; k++) {
            const float to_body = DistVector(more[k], monster_position);

            by_partner = by_partner || to_body < distance;
            distance = std::min(distance, to_body);
        }

        monster[i].player_distance = distance;

        if (monster[i].state == 1 && distance < monster[i].clip_distance) {
            monster[i].state = 2;

            if (by_partner && CoopDebug()) {
                std::printf("coop-debug: monster %d woken by the partner at %.0f\n", i, distance);
            }
        }

        if (monster[i].state == 2 && distance > 10.0f + monster[i].clip_distance) {
            monster[i].state = 1;
        }

        if (monster[i].hp <= 0) {
            monster[i].state = 2;
        }

        if (monster[i].state == 2) {
            active[active_count] = i;
            active_count++;
        }
    }

    int sorted_count = 0;

    if (active_count > 4) {
        int floor = UserStatus->cur_floor;
        int max_floor = maxFloorTbl__3[selectMapNo];

        if (floor + 1 == max_floor) {
            return;
        }

        for (int i = 0; i < active_count; i++) {
            int   closest = -1;
            float distance = 3200.0f;

            for (int j = 0; j < active_count; j++) {
                if (active[j] != -1 && !(distance <= monster[active[j]].player_distance)) {
                    distance = monster[active[j]].player_distance;
                    closest = j;
                }
            }

            if (closest != -1) {
                sorted[sorted_count] = active[closest];
                active[closest] = -1;
                sorted_count++;
            }
        }

        for (int i = 4; i < active_count; i++) {
            if (sorted[i] != -1 && monster[sorted[i]].state == 2 && monster[sorted[i]].hp > 0 && monster[sorted[i]].kind != MONSTER_KIND_NO_LOCK_ON) {
                monster[sorted[i]].state = 1;
                monster[sorted[i]].view_held = true;
            }
        }
    }
}
} // namespace dc::game
// coop: gaps2
// Retail's, with the partner as a second body: a monster stepping into either player stops, so the
// monsters crowd round the partner as they do round the player instead of walking through it. The
// partner counts while it is on the floor and standing (TargetPoseOf). (R3, Jep 11-27: its twin monster_body is gone: no row ever
// went red under it, and no log line says where a monster stopped; a twin no test proves claims a check nobody has.)
namespace {

// Whether the current monster's step from position by displacement runs into a player standing at
// player_position (retail's test: within 6 units plus its body radius, below the player's head, and
// heading toward it).
bool StepsInto(const MONSTOR &monster, const float *position, const float *next_position, const float *displacement,
               const float *player_position) {
    sceVu0FVECTOR flat_player;
    sceVu0FVECTOR flat_next;
    sceVu0FVECTOR towards_player;

    sceVu0CopyVector(flat_player, (float *) player_position);
    sceVu0CopyVector(flat_next, (float *) next_position);
    flat_player[1] = 1;
    flat_next[1] = 1;

    if (!(DistVector(flat_player, flat_next) <= 6.0f + monster.body_radius && next_position[1] < 18.0f + player_position[1])) {
        return false;
    }

    towards_player[0] = player_position[0] - position[0];
    towards_player[2] = player_position[2] - position[2];
    towards_player[1] = 0;
    towards_player[3] = 1;
    sceVu0Normalize(towards_player, towards_player);
    return !(sceVu0InnerProduct((float *) displacement, towards_player) <= 0.0f);
}

} // namespace

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void CMonstorUnit::MoveCheck2() {
    sceVu0FVECTOR player_position;
    sceVu0FVECTOR partner_position;
    sceVu0FVECTOR next_position;
    sceVu0FVECTOR position;
    sceVu0FVECTOR displacement;
    MONSTOR      &self = monster[current_monster];

    sceVu0CopyVector(player_position, CharaMain.pos);
    chara[current_monster][0].GetPosition(position);
    next_position[0] = position[0] + self.movement[0] * self.movement_speed;
    next_position[1] = position[1] + self.movement[1] * self.movement_speed;
    next_position[2] = position[2] + self.movement[2] * self.movement_speed;
    displacement[0] = next_position[0] - position[0];
    displacement[1] = 0;
    displacement[2] = next_position[2] - position[2];
    displacement[3] = 1;
    sceVu0Normalize(displacement, displacement);

    bool stopped = StepsInto(self, position, next_position, displacement, player_position);

    // coop-six wave 2d and R3 S3: and into every other player's body standing on the floor, by player (TargetPoseOf; it was slot 1
    // outside any scope, then the seats).
    for (const coop::PlayerNum player : coop::Players()) {
        if (stopped) {
            break;
        }
        bool globals = true;

        if (coop::TargetPoseOf(player, partner_position, nullptr, nullptr, nullptr, &globals) && !globals && !coop::PlayerDown(player)) {
            stopped = StepsInto(self, position, next_position, displacement, partner_position);
        }
    }

    if (stopped) {
        self.movement[0] = 0;
        self.movement[1] = 0;
        self.movement[2] = 0;
        self.movement_speed = 0;
    }
}
} // namespace dc::game

// coop: gaps2
// The character in control and its ailment time, as a monster script reads them (retail's take
// UserStatus->cur_chara): for a monster after the partner, the partner's member and its own ailment.
// DC_COOP_MUTATE=chrid answers with the player's, as before, for the test's twin.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _GET_CHR_ID(RS_STACKDATA *stack, int argc) {
    int chara = UserStatus->cur_chara;

    if (!coop::Mutated("chrid")) {
        chara = TargetOf(NowMonstorUnit->current_monster).chara;
    }

    SetStack(stack, chara);
    return 1;
}
} // namespace dc::game

namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int _GET_USER_STATUS(RS_STACKDATA *stack, int argc) {
    int kind = GetStackInt(stack++);
    int chara = UserStatus->cur_chara;
    int ailment = 0;

    if (!coop::Mutated("chrid")) {
        chara = TargetOf(NowMonstorUnit->current_monster).chara;
    }

    if (UserStatus->ailments[chara] != 0 && kind != 0) {
        ailment = UserStatus->ailment_frames[chara];
    }

    SetStack(stack, ailment);
    return 1;
}
} // namespace dc::game

namespace coop {

int TargetsOnPartner() {
    int n = 0;
    for (int t : g_target) {
        n += t == 1;
    }
    return n;
}

// coop: gaps2 (the monster-script test, under DC_COOP_DEBUG once a second): for each awake monster
// after the partner, what _GET_CHR_ID tells its script.
// R1 (Jep 11-26, soak seed 20261124042: a monster went after player 1 on player 3's copy and after player 3 on the others from tick
// ~2050): asking _GET_CHR_ID runs TargetOf, which holds the target it picks (g_target, with its switch margin). The probe's "once a
// second" counts from each copy's own start, so each copy asked at a tick of its own, and a copy whose ask fell where the nearest
// player was past the margin switched its monster's target there alone. A probe reads: each monster's held target is put back after.
// DC_COOP_TEST_PROBE_EACH=1 (tests): the probe every tick on the copy that sets it, for every awake monster.
// DC_COOP_MUTATE=probe_holds_target (twin): the probe's pick is kept, as before.
void TargetOpcodeCheck() {
    static const bool each = TestEnvOn("DC_COOP_TEST_PROBE_EACH");

    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state != 2 || (g_target[i] != 1 && !each)) {
            continue;
        }

        RS_STACKDATA answer{};
        RS_STACKDATA slot{};
        int          saved = NowMonstorUnit->current_monster;

        answer.type = RS_INT;
        slot.type = RS_PTR;
        slot.p = &answer;
        const int  held = g_target[i];
        const bool keeps = coop::Mutated("probe_holds_target");

        g_probe_asks = !keeps;
        NowMonstorUnit->current_monster = i;
        _GET_CHR_ID(&slot, 1);
        NowMonstorUnit->current_monster = saved;
        g_probe_asks = false;
        if (!keeps) {
            g_target[i] = held;
        }
        if (each) {
            continue;
        }
        std::printf("coop-debug: monster %d after p2 reads chr id %d (p2 member %d, p1 member %d)\n", i, answer.i, g_bodies[coop::BesidePlayer().slot()].loaded_chara,
                    (int) UserStatus->cur_chara);
    }
}

// coop-bots: where player (1 up) stands on this floor on this copy, as the monsters see it (false: no body here, or lying down).
bool FloorPlayerPos(coop::MaybePlayer player, float *out) {
    Target target{};

    if (!player.has() || !TargetFor(player.get().slot(), target)) {
        return false;
    }
    sceVu0CopyVector(out, target.position);
    return true;
}

} // namespace coop
