#include "coop/coop_zonechara.hpp" // coop-pt1111k
#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_audio.hpp" // coop-menuse
#include "coop/coop_perf.hpp"

#include <libvu0.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional> // coop-p12sweep4: the wear hook's body scope
#include <cstring>

#include "mainselect.hpp" // coop-gameover: DebugMode (the test hook)
#include <cstdlib>
#include <tuple>

#include "character.hpp"
#include "clothread.hpp"
#include "collisiondata.hpp"
#include "dun/gameloop.hpp"
#include "btactstatus.hpp"
#include "frame.hpp"
#include "btmisc.hpp"
#include "hitmark.hpp"
#include "healeffect.hpp"
#include "gameutil.hpp"
#include "shot_freefuncs.hpp"
#include "runscript_opcodes.hpp"
#include "runscript.hpp"
#include "savedata.hpp"
#include "dngmessageman.hpp"
#include "dngstatusdata.hpp"
#include "mathutil.hpp"
#include "dungeonparts.hpp"
#include "dungeonmap.hpp"
#include "framevu1.hpp"
#include "hitvalue.hpp"
#include "itembombeffect.hpp"
#include "itemdata.hpp"
#include "mainitemmodel.hpp" // coop-actorswap: the throw parity rows
#include "coop/coop_present.hpp" // v03pt-b: the eat/drink glow's sounds, its user's
#include "motionmodel.hpp"
#include "menu_draw.hpp"
#include "menu_inventory.hpp"
#include "menu_misc.hpp" // gaps2: WeaponDataChangeByRGate
#include "menu_save.hpp" // coop-actorswap: BattleSubWeaponDmg
#include "clsmes.hpp"    // gaps2: MES_POS_BOTTOM
#include "sysmes.hpp"    // gaps2: SetSystemMes
#include "mglib.hpp"
#include "monstorunit.hpp"
#include "rect.hpp"
#include "shot_utils.hpp"
#include "snd.hpp"
#include "sound_effect.h"
#include "texture.hpp"
#include "dataread.hpp"
#include "shot_effect.hpp"
#include "userstatus.hpp"

#include "coop/coop_core.hpp"
#include "coop/coop_actor.hpp" // coop-actorswap
#include "coop/coop_menu.hpp" // coop-menus
#include "coop/coop_camera.hpp" // coop-p2circle: PartnerCameraBehind
#include "coop/coop_camtest.hpp"
#include "coop/coop_combat.hpp"
#include "coop/coop_inventory.hpp" // coop-inventory
#include "coop/coop_interact.hpp"
#include "coop/coop_player.hpp" // R3 S3: ResidentPlayer, DownOf
#include "coop/coop_lockhud.hpp" // coop-lockhud
#include "coop/coop_party.hpp"
#include "platform/config.hpp" // G15: game.coop_member_spots_any
#include "dungeoneventman.hpp" // G15: SearchDataSlotPosAny
#include "coop/coop_prompt.hpp" // coop-revive
#include "coop/coop_rumble.hpp"
#include "coop/coop_members.hpp" // coop-p2rumble: PartnerPlayer
#include "coop/coop_wheel.hpp"
#include "coop/coop_worlds.hpp" // coop-kojoin: CoopWorldsApart
#include "coop/netplay.hpp"     // coop-kojoin: NetplayPartnerLinked
#include "coop/coop_message.hpp" // coop-itemprompt
#include "coop/coop_state.hpp"
#include "coop/coop_pause.hpp" // coop-pausedraw: PauseStepBodyModel

namespace dc::game {
extern CFrame *bombCursorFrame; // gameloop.cpp: retail's landing-point cursor of a thrown bomb (coop-p2throw)
extern float   targetCursorCnt; // gameloop.cpp: his lock-on cursor's count (coop-lockon1118's test hook)
extern s32     autoDemo; // gameloop.cpp: the title's demo play (coop-lockon1118: setTargetCursor's gate)
extern CSHOT  *NowShotData; // gameloop.cpp: the slingshot's pool (coop-slingaim's launch line; a body's under its swap)
} // namespace dc::game

namespace coop {

Combat  g_combats[kMaxPlayers];
COOP_SHARED(g_combats);
Combat *g_body_combat = nullptr; // (R3 S0: no scope; CurCombat() reads UnscopedCombat())
COOP_LOCAL(g_body_combat, "a BodyScope's pointer into g_combats (shared), null outside one");

// Where the partner's heal sparkle was last drawn (for the tests; draw-side only).
float g_heal_drawn_at[3] = {0.0f, 0.0f, 0.0f};
COOP_LOCAL(g_heal_drawn_at, "this copy's drawing: what it drew and how (presentation)");

// The motions a tapped attack plays, as each character's key or battle action plays them, -1 past the
// last: Toan's swing, Xiao's wind-up and throw, Goro's swing, Ruby's one cast (BattleActionPlay_Ruby's
// motion 11: 14 is her charge, held, and 16 the charged cast), Ungaga's swing, Osmond's burst.
constexpr int kTapMotions[6][2] = {{0x24, -1}, {11, 13}, {0x24, -1}, {11, -1}, {0x25, -1}, {11, -1}};

// Ruby's charge, held with the ring raised, and the cast it lets go with.
constexpr int kRubyChargeMotion = 14;
constexpr int kRubyChargedCast = 16;

namespace {

// The floor (dungeon and floor number) CheckFloor last saw.
int g_floor_key = -1;
COOP_SHARED(g_floor_key);

// root1 design E (12-06): each body's own main effect (retail's CharaMainEffect: Ruby's ring, Osmond's muzzle flash and charged
// shots, Ungaga's charged blow, Goro's shock wave, Toan's charged slash), loaded as MainChara_Effect loads the game's player's but with
// ITS member's entry (Get_Main_EffectPtr) into a pack, model arena and texture block of its slot's own (texture.hpp 172 to 177, one a
// player). Retail's routines reach it through NowMainEffect, which the body's swap points at it (coop_party MainEffectIn/Back) and
// its step and draw too (StepBodyShots/DrawBodyShots); co-op's own Ruby and Osmond shots (until root 1 step 6b/6c) Set it directly.
// Before: one partner effect (block 0x42) for every body, and a body under its swap fired the game's player's effect.
constexpr int kBodyEffectBlocks = 172;
constexpr int kRingQuads = 0x20000;
constexpr int kRingPackBytes = 2 * 1024 * 1024;

struct Ring {
    CSHOT_EFFECT   effect;
    CDataAlloc2<1> arena;
    u_char        *model = nullptr;
    u_int         *pack = nullptr;
    BT_SHOT_EFFECT *entry = nullptr;
    int            element = -1;
    bool           loaded = false;
    int            shots = 0;
    int            flashes = 0;
    std::vector<u_long> textures; // its block's textures as it loaded them
};

Ring g_rings[kMaxPlayers];
COOP_LOCAL(g_rings, "cache: each body slot's main-effect models and pack (made again from the same file); its shots' hits land in NowColData");

int RingBlock(int slot) {
    return kBodyEffectBlocks + slot;
}

bool RingBlockEmpty(int slot) {
    for (const CTexture &texture : TexManager.textures) {
        if (texture.block == RingBlock(slot)) {
            return false;
        }
    }

    return true;
}

void UnloadRing(int slot) {
    g_rings[slot].effect.Initialize();
    g_rings[slot].loaded = false;
    g_rings[slot].entry = nullptr;
    g_rings[slot].element = -1;
}

// Loads an effect of the controlled characters' set into the body slot's own (once per effect, and again when a new floor has
// emptied its block), as MainChara_Effect loads the player's. element is what the ring test reads back (-1 for none). False when
// the file cannot be read.
bool EffectReady(int slot, BT_SHOT_EFFECT *entry, int element) {
    Ring &ring = g_rings[slot];

    if (entry == nullptr) {
        return false;
    }

    if (ring.loaded && ring.entry == entry && (ring.textures.empty() || !RingBlockEmpty(slot))) {
        return true;
    }

    if (ring.model == nullptr) {
        ring.model = new (std::nothrow) u_char[(std::size_t) kRingQuads * 16];
        ring.pack = new (std::nothrow) u_int[kRingPackBytes / 4];
    }

    if (ring.model == nullptr || ring.pack == nullptr) {
        return false;
    }

    char path[64];
    int  size = 0;

    std::snprintf(path, sizeof path, "dun/mainchara/wep_eff/%s.chr", entry->model_name);
    UnloadRing(slot);
    TexManager.DeleteTextureBlock(RingBlock(slot));

    if (LoadFile(path, ring.pack, &size) == 0 || size <= 0 || size > kRingPackBytes) {
        std::fprintf(stderr, "coop: cannot load %s\n", path);
        return false;
    }

    ring.arena.base = ring.model;
    ring.arena.buffer = ring.model;
    ring.arena.used = 0;
    ring.arena.limit = kRingQuads;

    if (ring.effect.Entry2(entry, ring.pack, RingBlock(slot), &ring.arena, 4) == 0) {
        std::fprintf(stderr, "coop: cannot set up %s\n", path);
        return false;
    }

    ring.loaded = true;
    ring.entry = entry;
    ring.element = element;
    ring.textures.clear(); // coop-osmondflash: what it loaded, for the effectblock test

    for (const CTexture &texture : TexManager.textures) {
        if (texture.name[0] != 0 && texture.block == RingBlock(slot)) {
            ring.textures.push_back(texture.tex0);
        }
    }

    std::printf("coop: P%d effect %s (element %d, block %d), %d quadwords, %d textures\n", slot + 1, path, element, RingBlock(slot), ring.arena.used,
                (int) ring.textures.size());
    return true;
}

// A new floor: the body's live effects go; its models stay (its load on the new floor reloads them where GameInit emptied them).
void RingFloorOff(int slot) {
    if (g_rings[slot].loaded) {
        g_rings[slot].effect.OffEffect(-1);
    }
}

void RingsReset() {
    for (int slot = 0; slot < kMaxPlayers; slot++) {
        UnloadRing(slot);
        g_rings[slot].shots = 0;
        g_rings[slot].flashes = 0;
    }
}

// The ring Ruby's weapon element draws.
bool RingReady(int element) {
    if (element < 0 || element > 4) {
        element = 0;
    }

    return EffectReady(CurSlot(), Get_Main_EffectPtr(CHARA_RUBY, element), element);
}

// Osmond's gun's effect, as Get_Main_EffectPtr picks it from his equipped gun. It also sets the
// controlled character's gun_type, which is put back: the partner's gun is not the player's.
// root1 step 6b: gun says the gun type it picks (retail's BattleAction*_Ozumond read it: machine gun, _H or _F).
BT_SHOT_EFFECT *OsmondEffect(s32 *gun = nullptr) {
    s32             gun_type = BtActStatus.gun_type;
    BT_SHOT_EFFECT *entry = Get_Main_EffectPtr(CHARA_OSMOND, 0);

    if (gun != nullptr) {
        *gun = BtActStatus.gun_type;
    }
    BtActStatus.gun_type = gun_type;
    return entry;
}

// Osmond's muzzle flash, as BattleActionPlay_Ozumond sets it off with each burst: his main effect on
// the gun's "dcol0" frame (the partner's weapon model), or at the muzzle point without one.
bool ShootFlash(const float *from, const float *direction) {
    if (Mutated("flash") || !EffectReady(CurSlot(), OsmondEffect(), -1)) {
        return false;
    }

    CFrame       *muzzle = CurBody().weapon_loaded && CurBody().weapon != nullptr && CurBody().weapon->frame != nullptr
                               ? CurBody().weapon->frame->SearchFrame((char *) "dcol0")
                               : nullptr;
    sceVu0FVECTOR position;
    sceVu0FVECTOR target;

    for (int axis = 0; axis < 3; axis++) {
        position[axis] = from[axis];
        target[axis] = from[axis] + 10.0f * direction[axis];
    }

    position[3] = target[3] = 1.0f;

    if (g_rings[CurSlot()].effect.Set(position, target, -1, -1, 0, muzzle, -1) < 0) {
        return false;
    }

    g_rings[CurSlot()].flashes++;
    return true;
}

// Launches Ruby's ring as BattleActionShotRuby does: from the partner's hand toward where the shot
// goes, its damage and weapon bonuses the partner's own. Owner 3 is Ruby's, as the game's.
bool ShootRing(const float *from, const float *direction) {
    const WEAPON_HAVE *weapon = EquippedWeapon(CHARA_RUBY);

    if (Mutated("ring") || !RingReady(weapon != nullptr ? weapon->best_elem : 0)) {
        return false;
    }

    sceVu0FVECTOR position;
    sceVu0FVECTOR target;

    for (int axis = 0; axis < 3; axis++) {
        position[axis] = from[axis];
        target[axis] = from[axis] + 10.0f * direction[axis];
    }

    position[3] = target[3] = 1.0f;

    Ring &ring = g_rings[CurSlot()];

    if (ring.effect.Set(position, target, 3, weapon != nullptr ? weapon->best_elem : 0, 0, nullptr, 1) < 0) {
        return false;
    }

    if (weapon != nullptr) {
        ring.effect.SetWepStatus(weapon->flags);
        ring.effect.SetVsMonster((char *) weapon->vs_monster);
    }

    ring.effect.SetDmg(Damage());
    ring.shots++;
    return true;
}

// v03pt-b (Jep 11-30, Jep's playtest 1 report 11: "rubys charge attack light stopped showing up" after his swap made Ruby
// player 2's): retail lights Ruby's ring while she charges, BattleActionPlay_Ruby's NowMainEffect->Set(pos, aim, 3, element, 0,
// the "item" frame, 0) + SetLoop(1) as motion 14 starts, put out as the charged cast lets go (its frame 216, 216.5 short); the
// partner's charge never set it: only the game's player had the light. Here every body's Ruby sets it in the partner ring
// effect (the effect her shots use), on her own hand's frame, and puts it out once she is no longer charging nor casting it.
// DC_COOP_MUTATE=ruby_charge_light_off (twin): no light, as before.
void ChargeLightOn(CCharacter *body) {
    const WEAPON_HAVE *weapon = EquippedWeapon(CHARA_RUBY);
    const int          element = weapon != nullptr ? weapon->best_elem : 0;
    CFrame            *hand = body != nullptr && body->frame != nullptr ? body->frame->SearchFrame((char *) "item") : nullptr;

    if (Mutated("ruby_charge_light_off") || CurCombat().charge_light >= 0 || hand == nullptr || !RingReady(element)) {
        return;
    }
    sceVu0FVECTOR position = {0.0f, 0.0f, 0.0f, 1.0f};
    sceVu0FVECTOR target = {0.0f, 0.0f, 1.0f, 1.0f};
    const int     slot = g_rings[CurSlot()].effect.Set(position, target, 3, element, 0, hand, 0);

    if (slot >= 0) {
        g_rings[CurSlot()].effect.SetLoop(1);
        CurCombat().charge_light = slot;
        std::printf("coop: P%d Ruby's charge light on (ring slot %d, element %d) at link tick %lld\n", coop::BodyPlayerNo().n(), slot, element,
                    (long long) NetplayLinkTick());
    }
}

void ChargeLightOff(const char *why) {
    const int slot = CurCombat().charge_light;

    if (slot < 0) {
        return;
    }
    CurCombat().charge_light = -1;
    if (Ring &ring = g_rings[CurSlot()]; slot < 8 && ring.loaded && ring.effect.active[slot] != 0 && ring.effect.loop[slot] == 1) {
        ring.effect.OffEffect(slot);
    }
    const CCharacter *body = CurBody().chara;
    std::printf("coop: P%d Ruby's charge light off (%s) at motion %d frame %.1f, charge_time %d, link tick %lld\n", coop::BodyPlayerNo().n(), why, CurBody().motion,
                body != nullptr ? body->motion_type.state.time : -1.0f, CurCombat().ruby_charge_time, (long long) NetplayLinkTick());
}

// Each tick: the light lasts while she charges and through her charged cast up to retail's moment (frame 216 after a full
// charge, 216.5 after a short one), never past the cast, a hit that stops it or a member change.
void StepChargeLight() {
    if (CurCombat().charge_light < 0) {
        return;
    }
    const CCharacter *body = CurBody().chara;
    const bool        ruby = CurBody().loaded_chara == CHARA_RUBY && body != nullptr;
    const bool        casting = ruby && CurBody().attacking && CurBody().attack_motion == kRubyChargedCast && CurBody().motion == kRubyChargedCast &&
                         body->motion_type.state.time < (CurCombat().ruby_charge_time >= 60 ? 216.0f : 216.5f);

    if (!(ruby && CurCombat().charging && CurBody().attacking) && !casting) {
        ChargeLightOff(ruby && CurBody().motion == kRubyChargedCast ? "her charged cast lets go" : "her charge ended");
    }
}

// Charging, as ToanKey_Play charges the player's sword: the ticks to each level (charge_time from 1.0
// to 1.5 and 2.5 at a sixtieth a tick), the most counted, the damage a charged release scales by (its
// blow is damage * 1.5 at either level), and the second level's rising wave, NowMainEffect's
// SetDmg(1.5 * damage) from where the player stands, here a hit that size round the partner.
constexpr int   kChargeLevel1 = 30;
constexpr int   kChargeLevel2 = 90;
constexpr int   kChargeMost = 180;
constexpr float kChargeScale = 1.5f;
constexpr float kWaveRadius = 12.0f;

// Circle held this long lets go of the lock.

// The motions a held swing waits in: Xiao's drawn slingshot, as BattleActionPlay_Jinn holds it, and
// the sword charge ToanKey_Play holds.
constexpr int kXiaoHoldMotion = 12;
constexpr int kChargeMotion = 14;

// Throws: ticks in the air, the pull down each tick, how far ahead one lands with nothing locked and
// the farthest a locked monster may be to be thrown at.
constexpr int   kThrowTicks = 30;
constexpr float kThrowGravity = 0.15f;
constexpr float kThrowAhead = 40.0f;
constexpr float kThrowReach = 110.0f;

// The way the partner faces, as a yaw.
float Yaw() {
    sceVu0FVECTOR rotation;

    CurBody().chara->frame->GetRotation(rotation);
    return rotation[1];
}

bool Lockable(int i, float range_scale) {
    const MONSTOR &monster = NowMonstorUnit->monster[i];

    if (monster.state != 2 || monster.hp <= 0 || monster.revealed == 0 || monster.lockon_enabled == 0 ||
        monster.kind == MONSTER_KIND_NO_LOCK_ON) {
        return false;
    }

    float position[4];

    NowMonstorUnit->chara[i][0].GetPosition(position);
    return DistVector(position, CurBody().pos) < monster.lock_range * range_scale && std::fabs(position[1] - CurBody().pos[1]) < 80.0f;
}

// Where the partner's shots and throws go at the locked monster: its lock-on point, as
// setTargetCursor takes it.
bool LockPoint(float *out) {
    if (CurLock() < 0) {
        return false;
    }

    const MONSTOR &monster = NowMonstorUnit->monster[CurLock()];

    if (monster.lockon_frame != nullptr) {
        sceVu0CopyVector(out, (float *) monster.lockon_position);
    } else {
        NowMonstorUnit->chara[CurLock()][0].GetPosition(out);
        out[1] += 8.0f;
    }

    out[3] = 1.0f;
    return true;
}

void ReleaseLock(const char *why) {
    if (CurLock() >= 0) {
        std::printf("coop: P%d lock on monster %d %s\n", CurSlot() + 1, CurLock(), why);
    }

    CurLockSet(-1);
}

// Test hook (coop-p2controls3, DC_COOP_TEST_LOCK_FRONT=N:D:T): at press clock T the floor's first N sleeping monsters are put in front
// of her heading, the k-th D + 12k ahead and k * 6 to her right, and woken, on every copy alike, for her lock-on's order.
void TestLockFront() {
    static const char *spec = TestEnv("DC_COOP_TEST_LOCK_FRONT");
    int                n = 0;
    int                distance = 0;
    long               when = 0;

    if (spec == nullptr || NowMonstorUnit == nullptr || std::sscanf(spec, "%d:%d:%ld", &n, &distance, &when) != 3 || NetplayTestPressClock() != when) {
        return;
    }
    float rotation[4] = {};

    CurBody().chara->frame->GetRotation(rotation);
    const float yaw = rotation[1];
    int         placed = 0;

    for (int i = 0; i < 16 && placed < n; i++) {
        if (NowMonstorUnit->monster[i].state != 1 || NowMonstorUnit->monster[i].hp <= 0) {
            continue;
        }
        const float ahead = (float) (distance + 12 * placed);
        const float side = 6.0f * (float) placed;
        float       at[4] = {CurBody().pos[0] + ahead * sinf(yaw) + side * cosf(yaw), CurBody().pos[1], CurBody().pos[2] + ahead * cosf(yaw) - side * sinf(yaw),
                             1.0f};

        NowMonstorUnit->chara[i][0].SetPosition(at);
        NowMonstorUnit->monster[i].state = 2;
        std::fprintf(stderr, "coop: test: monster %d woken %.0f ahead of her at (%.0f %.0f)\n", i, ahead, at[0], at[2]);
        placed++;
    }
}

} // namespace

void BodyLockSay(int was, bool by_blow) {
    const int now = CurLock();

    if (was < 0 && now >= 0) {
        std::printf("coop: P%d locked on monster %d\n", CurSlot() + 1, now);
    } else if (was >= 0 && now < 0) {
        std::printf("coop: P%d lock on monster %d %s\n", CurSlot() + 1, was, by_blow ? "let go by a blow" : "let go (her Circle)");
    }
}

// coop-p2controls: her ring's swap and her lock-on, by retail's rule (DunMoveChara's quick change: the change drops the lock, and
// with Swap Keeps Lock-On it comes back while its monster can still be locked on, which Lockable checks every tick). Her lock
// stayed through every swap whatever her setting.
void PartnerSwapLock(bool keep) {
    std::fprintf(stderr, "coop: player %d's swap: her lock-on %s (monster %d; her Swap Keeps Lock-On %s) at link tick %lld\n", coop::BodyPlayerNo().n(),
                 CurLock() < 0 ? "none" : keep ? "kept" : "dropped", CurLock(), keep ? "on" : "off", (long long) NetplayLinkTick());
    if (!keep) {
        ReleaseLock("dropped by the swap");
    }
}

// Test hook (coop-lockon1118, DC_COOP_TEST_LOCK_SLIP=F[/F...]:T, with two monsters woken in front of her: DC_COOP_TEST_LOCK_FRONT): a
// phase per F, 250 ticks each from press clock T. At its start player 1 is locked on the first awake lockable monster and she on the
// second (retail's lock-on fields, her CurLock(); both cursors at 8, as a new lock's), each held at half its player's reach; 40 ticks on, each monster is held every tick
// F hundredths of its lock range times its player's reach away from that player, on the line from him or her to it, until its lock lets
// go. Each copy logs how many ticks each player's lock held after the move, seen here before her step (his lets go in the draw before),
// the same way for both. Every copy alike (the press clock).
namespace {

struct LockSlip {
    int  factor[4] = {};
    int  phases = 0;
    long start = -1;
    int  monster[2] = {-1, -1};
    bool held[2] = {};
    int  phase = -1;
};

LockSlip g_slip;
COOP_LOCAL(g_slip, "a test's hook (DC_COOP_TEST_LOCK_SLIP)");

void Hold(int i, const float *from, float reach) {
    float at[4];

    NowMonstorUnit->chara[i][0].GetPosition(at);
    float dx = at[0] - from[0];
    float dz = at[2] - from[2];
    float flat = std::sqrt(dx * dx + dz * dz);

    if (flat < 0.01f) {
        dx = 1.0f;
        dz = 0.0f;
        flat = 1.0f;
    }
    float put[4] = {from[0] + reach * dx / flat, from[1], from[2] + reach * dz / flat, 1.0f};

    NowMonstorUnit->chara[i][0].SetPosition(put);
}

void TestLockSlip() {
    static const char *spec = TestEnv("DC_COOP_TEST_LOCK_SLIP");
    COOP_LOCAL_FN(test) static bool        parsed = false;

    if (spec == nullptr || NowMonstorUnit == nullptr) {
        return;
    }
    if (!parsed) {
        parsed = true;
        const char *colon = std::strrchr(spec, ':');

        if (colon == nullptr) {
            return;
        }
        g_slip.start = std::atol(colon + 1);
        for (const char *p = spec; p < colon && g_slip.phases < 4;) {
            g_slip.factor[g_slip.phases++] = std::atoi(p);
            const char *slash = std::strchr(p, '/');

            if (slash == nullptr || slash > colon) {
                break;
            }
            p = slash + 1;
        }
    }
    const long clock = NetplayTestPressClock();

    if (g_slip.start < 0 || clock < g_slip.start || clock >= g_slip.start + 250L * g_slip.phases) {
        return;
    }
    const int  phase = (int) ((clock - g_slip.start) / 250);
    const long in = (clock - g_slip.start) % 250;
    const int  factor = g_slip.factor[phase];

    if (in == 0) {
        int found = 0;

        for (int i = 0; i < 16 && found < 2; i++) {
            const MONSTOR &m = NowMonstorUnit->monster[i];

            if (m.state == 2 && m.hp > 0 && m.lockon_enabled != 0 && m.kind != MONSTER_KIND_NO_LOCK_ON) {
                g_slip.monster[found++] = i;
            }
        }
        g_slip.phase = found == 2 ? phase : -1;
        if (found < 2) {
            std::fprintf(stderr, "coop: test: lock slip: phase %d: only %d monsters to lock\n", phase, found);
            return;
        }
        lockOnTargetNo = g_slip.monster[0];
        lockOnTargetFlag = 1;
        targetCursorCnt = 8.0f;
        CurLockSet(g_slip.monster[1]);
        g_slip.held[0] = g_slip.held[1] = true;
        Hold(g_slip.monster[0], CharaMain.pos, 0.5f * NowMonstorUnit->monster[g_slip.monster[0]].lock_range * LockRangeRateOf(UserStatus->cur_chara));
        Hold(g_slip.monster[1], CurBody().pos, 0.5f * NowMonstorUnit->monster[g_slip.monster[1]].lock_range * LockRangeRateOf(CurBody().loaded_chara));
        std::fprintf(stderr, "coop: test: lock slip: phase %d: player 1 locked on monster %d, player %d on monster %d\n", phase, g_slip.monster[0],
                     coop::BodyPlayerNo().n(), g_slip.monster[1]); // (the stepping body's player: the joiner at its seat, --seat N)
        return;
    }
    if (g_slip.phase != phase) {
        return;
    }
    if (in < 40) { // (each monster held at half its player's reach until the move, so each lock starts held)
        Hold(g_slip.monster[0], CharaMain.pos, 0.5f * NowMonstorUnit->monster[g_slip.monster[0]].lock_range * LockRangeRateOf(UserStatus->cur_chara));
        Hold(g_slip.monster[1], CurBody().pos, 0.5f * NowMonstorUnit->monster[g_slip.monster[1]].lock_range * LockRangeRateOf(CurBody().loaded_chara));
        return;
    }
    const long after = in - 40;
    const int  body = coop::PlayerToWire(coop::BodyPlayerNo()); // (by number, for the lines and BodyMember; the other lock's player: the stepping body's, the joiner at its seat)

    for (int p = 0; p < 2; p++) {
        if (!g_slip.held[p]) {
            continue;
        }
        const int  i = g_slip.monster[p];
        const bool kept = p == 0 ? lockOnTargetFlag != 0 && lockOnTargetNo == i : CurLock() == i;

        if (!kept) {
            g_slip.held[p] = false;
            std::fprintf(stderr, "coop: test: lock slip: phase %d factor %d: player %d's lock let go %ld ticks after the move\n", phase, factor, p == 0 ? 1 : body,
                         after);
            continue;
        }
        if (in == 249) {
            std::fprintf(stderr, "coop: test: lock slip: phase %d factor %d: player %d's lock still held %ld ticks after the move\n", phase, factor,
                         p == 0 ? 1 : body, after);
            continue;
        }
        const float rate = LockRangeRateOf(std::max(0, BodyMember(p == 0 ? 1 : body))); // (G2 round 3: coop_members' one rule)

        Hold(i, p == 0 ? CharaMain.pos : CurBody().pos, (float) factor / 100.0f * NowMonstorUnit->monster[i].lock_range * rate);
    }
    if (after == 0) {
        std::fprintf(stderr, "coop: test: lock slip: phase %d factor %d: both monsters moved at link tick %lld\n", phase, factor,
                     (long long) NetplayLinkTick());
    }
}

} // namespace

// coop-lockon1118 (Jep: her lock-on is player 1's; p2-like-p1): each tick her lock is kept or let go by setTargetCursor's own rule, run
// for her body: LockOnKeep (awake, alive, lockable, within the monster's lock range times her member's reach, not stood on it, not 80
// above or below) and LockOnCountdown (slipping, it lets go 32 ticks on, with the refuse sound; back in reach, it holds again). Run where
// DunMainDraw runs his (no battle cleared, no monsters hidden, no demo), but in her step, on every copy alike: her lock and count are
// state the step reads. Her rule was her own: let go at once past 1.25 times the monster's lock range (any member) or not revealed.
// DC_COOP_MUTATE=lockon1118 (twin): that rule again.
void StepHerLock() {
    TestLockSlip();

    if (CurLock() < 0 || NowMonstorUnit == nullptr) {
        return;
    }

    // coop-downmenu (the developer's rc5b playtest, 11-19: "dead players can still lock onto enemies"): lying down she holds no lock, as retail's
    // death lets go of his (LockOffTargte, and its task never runs his lock-on again). Her keep rule had no down in it (retail's never
    // needed one), so a lock she held as she fell stayed, its corners and bar on her screen. DC_COOP_MUTATE=down_lock (twin).
    if (CurBody().down > 0 && !Mutated("down_lock")) { // (her step: she is on the floor; visible is set after it)
        ReleaseLock("let go: she is down");
        return;
    }

    if (Mutated("lockon1118")) {
        if (!Lockable(CurLock(), 1.25f)) {
            ReleaseLock("lost");
        }
        return;
    }

    if (BtAllClear != 0 || DebugStatus[10] != 0 || autoDemo != 0 || CMonUnitHyde != 0) {
        return;
    }

    float     target[4];
    const int keep = LockOnKeep(CurBody().pos, CurLock(), LockRangeRateOf(CurBody().loaded_chara), target);

    // coop-slingaim (Jep's v0.4 playtest 12-09: player 2's Xiao, locked on, shot the wrong way): setTargetCursor sets the lock's point
    // (BtActStatus.target_position: the monster's lock-on point, 8 over its feet without one) each tick it keeps a lock; retail's locked
    // shots and throws aim at it (BattleActionPlay_Jinn, BattleActionShotRuby, _Ozumond's, the throw's lock_vector). A body's step runs
    // them under its swap with its own BtActStatus, which nothing set: its shots flew at a floor start's zero or an old lock's point.
    // Set here as setTargetCursor sets his, for every body. DC_COOP_MUTATE=lock_point (twin): never set, as before.
    if (!Mutated("lock_point") && LockPoint(target)) {
        sceVu0CopyVector(coop::ActorAct(CurSlot()).target_position, target);
    }

    if (LockOnCountdown(keep, &CurLockCursor()) != 0) {
        // coop-a3-callees (same rules, found by A3's typing): the refuse sound of a lock that slips away is its body's player's, heard on that
        // player's copy (as player 1's is his). It was player 2's by number in every body's step: player 3's lock let go with the sound on player
        // 2's copy, none on its own. DC_COOP_MUTATE=lockrefuse_two (twin): player 2's, as before.
        SoundOwner sound(Mutated("lockrefuse_two") ? coop::MaybePlayer(coop::PlayerNum{2}) : coop::BodyPlayerNo(), true); // sixlint: the twin's old player 2

        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        std::fprintf(stderr, "coop: player %d's lock on monster %d slipped away at link tick %lld\n", CurSlot() + 1, CurLock(), (long long) NetplayLinkTick());
        ReleaseLock("lost");
    }
}

// coop-slingaim (test line): inside a body's swap, its slingshot pool's slots in use before its step (SlingLaunchSay's before).
std::uint32_t SlingInUse() {
    std::uint32_t used = 0;

    for (int i = 0; NowShotData != nullptr && i < 12; i++) {
        used |= NowShotData->used[i] != 0 ? 1u << i : 0u;
    }
    return used;
}

// coop-slingaim: two headings apart, in degrees (0 to 180).
float SlingOff(float a, float b) {
    return std::fabs(std::remainder(a - b, 6.2831853f)) * 57.29578f;
}

// coop-slingaim: each shot its step launched (a slot in use now and not before): where it starts, its heading against the way the
// body faces (its frame's turn, what retail's unlocked shot reads as CharaMain's rotation) and against its lock point, in degrees.
void SlingLaunchSay(std::uint32_t before) {
    const std::uint32_t now = SlingInUse();
    float               rotation[4] = {};
    float               at[4];

    if (now == before || CharaMain.frame == nullptr) {
        return;
    }
    CharaMain.frame->GetRotation(rotation);
    const bool locked = LockPoint(at);

    for (int i = 0; i < 12; i++) {
        if ((now & ~before & (1u << i)) == 0) {
            continue;
        }
        const float *pos = NowShotData->pos[i];
        const float *way = NowShotData->vector[i];
        const float  heading = std::atan2(way[0], way[2]);
        const float  to_lock = locked ? std::atan2(at[0] - pos[0], at[2] - pos[2]) : 0.0f;

        std::fprintf(stderr, "coop: test: P%d sling shot from (%.1f %.1f %.1f) heading %.3f: %.1f degrees off her facing %.3f, lock %d %.1f degrees off its point (%.1f %.1f %.1f), link tick %lld\n",
                     CurSlot() + 1, pos[0], pos[1], pos[2], heading, SlingOff(heading, rotation[1]), rotation[1], CurLock(), locked ? SlingOff(heading, to_lock) : -1.0f,
                     locked ? at[0] : 0.0f, locked ? at[1] : 0.0f, locked ? at[2] : 0.0f, (long long) NetplayLinkTick());
    }
}

namespace {

// What Square does with an item: heals the partner, is thrown, or is not the partner's to use.
enum ItemUse { ITEM_USE_NONE, ITEM_USE_HEAL, ITEM_USE_THROW, ITEM_USE_DRINK, ITEM_USE_REPAIR, ITEM_USE_CURE, ITEM_USE_BOOST };

ItemUse UseOf(int item) {
    // coop-p2feather: retail's running item (ACTIVE_ITEM_FEATHER), held with Square, not used by one press (SpeedBoosted); her own
    // bag's slot spends it. DC_COOP_MUTATE=p2feather (twin): not hers, as before.
    if (item == ITEM_DRAN_S_FEATHER) {
        return OwnBags() && !Mutated("p2feather") ? ITEM_USE_BOOST : ITEM_USE_NONE;
    }

    switch (item) {
        case ITEM_REPAIR_POWDER:
            return ITEM_USE_REPAIR;
        case ITEM_STAMINA_DRINK:
        case ITEM_ANTIDOTE_DRINK:
        case ITEM_SOAP:
        case ITEM_MIGHTY_HEALING:
            return ITEM_USE_CURE;
        case ITEM_BOMB:
        case ITEM_STONE:
        case ITEM_THROBBING_CHERRY:
        case ITEM_GOOEY_PEACH:
        case ITEM_POISONOUS_APPLE:
            return ITEM_USE_THROW;
        case ITEM_MELLOW_BANANA:
            return ITEM_USE_HEAL;
    }

    if (item < ITEM_ATTACH_START || item > ITEM_FRUIT_OF_EDEN) {
        return ITEM_USE_NONE;
    }

    const ITEM_DATA &data = ITEM_LIST[item - ITEM_ATTACH_START];

    // coop-actorswap: with her throw on retail's path, everything retail's quick-use throws (CActiveItemPack::CheckStatusType's
    // ACTIVE_ITEM_ACTION: the gems and holy water too; Jep's playtest item 23, her quick-slot gem did nothing).
    if ((data.kind_flags & 2) != 0 && ActorPorted("throw")) {
        return ITEM_USE_THROW;
    }

    if ((data.kind_flags & ITEMKINDF_CONSUMABLE) != 0 && (data.use_flags & ITEMUSE_HEAL_HP) != 0) {
        return ITEM_USE_HEAL;
    }

    // Water, as usedActiveItem gives the player's: the partner drinks it itself.
    if ((data.kind_flags & ITEMKINDF_CONSUMABLE) != 0 && (data.use_flags & ITEMUSE_DRINK) != 0) {
        return ITEM_USE_DRINK;
    }

    return ITEM_USE_NONE;
}

// Life an item gives back, as usedActiveItem gives the player's.
int HealOf(int item) {
    return item == ITEM_MELLOW_BANANA ? 200 : ITEM_LIST[item - ITEM_ATTACH_START].vol;
}

void SpendItem(int item) {
    // coop-inventory: P2's own bag, from its selected quick-use slot first.
    if (!SpendFromSlot(item)) {
        DeleteItemAfterUseItem((short) item, &PartnerPack());
    }
}

// coop-six6 (B4: throws per player): the actor table's entry a throw swaps in, the body in scope's (players 3-6 threw from player 2's
// entry: her hand, her body's place, ActorThrowItem(1)). DC_COOP_MUTATE=throw_partner_slot (twin): entry 1 for every body, as before.
int ThrowEntry() {
    return Mutated("throw_partner_slot") ? 1 : CurSlot();
}

bool ThrowItem(int item) {
    // coop-actorswap: retail's throw with her swapped in (ActorThrowItem): retail's item model, flight and landing effect.
    // DC_COOP_MUTATE=actorswap_throw_off: the mod's own throw below (twin).
    if (ActorPorted("throw")) {
        float yaw = CurCombat().aiming ? CurCombat().aim_yaw : Yaw();
        float to[4];
        bool  locked = LockPoint(to) && DistVector(to, CurBody().pos) <= kThrowReach;

        if (!locked) {
            to[0] = CurBody().pos[0] + kThrowAhead * sinf(yaw);
            to[1] = CurBody().pos[1];
            to[2] = CurBody().pos[2] + kThrowAhead * cosf(yaw);
        }

        return ActorThrowItem(ThrowEntry(), item, to, locked) == 1;
    }

    for (Throw &thrown : CurCombat().throws) {
        if (thrown.life > 0) {
            continue;
        }

        float yaw = CurCombat().aiming ? CurCombat().aim_yaw : Yaw();
        float to[4];

        if (!LockPoint(to) || DistVector(to, CurBody().pos) > kThrowReach) {
            to[0] = CurBody().pos[0] + kThrowAhead * sinf(yaw);
            to[1] = CurBody().pos[1];
            to[2] = CurBody().pos[2] + kThrowAhead * cosf(yaw);
        }

        float t = (float) kThrowTicks;

        thrown.pos[0] = CurBody().pos[0];
        thrown.pos[1] = CurBody().pos[1] + 12.0f;
        thrown.pos[2] = CurBody().pos[2];
        thrown.pos[3] = 1.0f;
        thrown.vector[0] = (to[0] - thrown.pos[0]) / t;
        thrown.vector[1] = (to[1] - thrown.pos[1] + 0.5f * kThrowGravity * t * t) / t;
        thrown.vector[2] = (to[2] - thrown.pos[2]) / t;
        thrown.vector[3] = 0.0f;
        thrown.item = item;
        thrown.life = kThrowTicks + 15;
        CoopPartnerSound(SE_THROW, thrown.pos, kCoopSoundThrow);
        return true;
    }

    return false;
}

// Lands a thrown item where it falls or strikes, as CActiveItemPack lands the player's.
void Land(Throw &thrown) {
    switch (thrown.item) {
        case ITEM_STONE:
            NowColData->Set(thrown.pos, 8, 5, 8.0f, 1.0f, 2, 2, 0, 0);
            break;
        case ITEM_GOOEY_PEACH:
            NowColData->Set(thrown.pos, 8, 5, 8.0f, 1.0f, 2, 2, 0x800, 0);
            break;
        case ITEM_THROBBING_CHERRY:
            NowColData->Set(thrown.pos, 2, 5, 8.0f, 1.0f, 2, 2, 0x100, 0);
            break;
        case ITEM_POISONOUS_APPLE:
            NowColData->Set(thrown.pos, 2, 5, 8.0f, 1.0f, 2, 2, 0x200, 0);
            break;
        default:
            SetBombEffect(thrown.pos, 3, (selectMapNo + 1) * 30, 1.0f);
            break;
    }

    std::printf("coop: P%d throw of item %d landed at (%.0f %.0f %.0f)\n", CurSlot() + 1, thrown.item, thrown.pos[0], thrown.pos[1], thrown.pos[2]);
    thrown.life = 0;
    CurCombat().throws_landed++;
}

void StepThrows() {
    for (Throw &thrown : CurCombat().throws) {
        if (thrown.life <= 0) {
            continue;
        }

        sceVu0FVECTOR hit_position;

        if (--thrown.life == 0 || checkCollision(hit_position, thrown.pos, thrown.vector, 2, 3.0f) != SHOT_COLLISION_NONE) {
            Land(thrown);
            continue;
        }

        thrown.pos[0] += thrown.vector[0];
        thrown.pos[1] += thrown.vector[1];
        thrown.pos[2] += thrown.vector[2];
        thrown.vector[1] -= kThrowGravity;
    }
}

// coop-playfix (Jep's 2026-10-31 Local playtest: "when P2 presses circle, they hear the noise that plays when you hit the back
// button in the main menu. Same with pressing square"): the field's Square with nothing it can use says nothing in retail
// (DunMoveChara's Square: no usable item, no sound); a menu's refusal is the menu's sound. `quick`: her field Square.
// DC_COOP_MUTATE=quick_refuse_sound (twin): the refusal's sound on her Square too, as before.
void Refuse(bool quick) {
    if (!quick || Mutated("quick_refuse_sound")) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
    }
}

// The use itself, by retail's own rule with the body's member swapped in (coop-actorswap): false when refused.
bool ActorUse(int item, bool quick) {
    // coop-six (G1): the body in scope's entry. coop-six6: DC_COOP_MUTATE=items_partner_slot (twin): entry 1 for every body (a use by
    // player 3 on player 2's member), the mistake the throws had.
    const bool used = ActorUseItem(Mutated("items_partner_slot") ? 1 : CurSlot(), item, quick) == 1;

    if (!used) {
        std::printf("coop: P%d item %d refused by retail's rule\n", coop::BodyPlayerNo().n(), item);
        return false;
    }
    SpendItem(item);
    CurCombat().item_wait = 30;
    std::printf("coop: P%d used item %d (retail, swapped in), %d left, life %d/%d\n", coop::BodyPlayerNo().n(), item, ItemCount(item), Life(), MaxLife());
    return true;
}

void UseItem(int item, bool quick = false) {
    ItemUse use = UseOf(item);

    if (use == ITEM_USE_BOOST) {
        return; // coop-p2feather: the held Square runs it (CombatInput), a press alone does nothing
    }

    if (item < 0 || ItemCount(item) <= 0 || use == ITEM_USE_NONE || CurCombat().item_wait > 0) {
        Refuse(quick);

        if (CoopDebug()) {
            std::printf("coop-debug: P%d item %d refused (%d in the pack, wait %d)\n", CurSlot() + 1, item, item < 0 ? 0 : ItemCount(item), CurCombat().item_wait);
        }

        return;
    }

    // coop-actorswap: food, water and cures by retail's own rule and use with her swapped in as the main character
    // (ActorUseItem). DC_COOP_MUTATE=actorswap_items_off: the cases below (twin).
    if ((use == ITEM_USE_HEAL || use == ITEM_USE_DRINK || use == ITEM_USE_CURE) && ActorPorted("items") && !Mutated("item")) {
        ActorUse(item, quick); // (root1 step 9: the field Square's drink and eat are its step's, retail's)
        return;
    }

    if (use == ITEM_USE_CURE) {
        int  chara = CurBody().loaded_chara;
        s32 &ailments = UserStatus->ailments[chara];
        bool used = true;

        // checkItemUsed's and usedActiveItem's rules, for the partner's member.
        switch (item) {
            case ITEM_STAMINA_DRINK:
                PartnerSetAilment(AILMENT_STAMINA);
                SndSePlay(SE_POWER_UP, -1, 0);
                break;
            case ITEM_ANTIDOTE_DRINK:
                used = (ailments & AILMENT_POISON) != 0;
                break;
            case ITEM_SOAP:
                used = (ailments & AILMENT_GOO) != 0;
                break;
            default:
                used = (ailments & (AILMENT_FREEZE | AILMENT_POISON | AILMENT_CURSE | AILMENT_GOO)) != 0;
                break;
        }

        if (!used) {
            Refuse(quick);
            std::printf("coop: P%d item %d refused: nothing to cure\n", CurSlot() + 1, item);
            return;
        }

        if (item != ITEM_STAMINA_DRINK) {
            ailments = 0;
            UserStatus->ailment_frames[chara] = 0;
            PartnerVoiceSound(SE_CHARA_RECOVER); // coop-wellsound: her member's voice
        }
    } else if (use == ITEM_USE_REPAIR) {
        WEAPON_HAVE *weapon = (WEAPON_HAVE *) EquippedWeapon(CurBody().loaded_chara);

        // Repair Powder mends the partner's weapon to full, as the weapon menu's does a member's.
        if (weapon == nullptr || weapon->durability_f >= (float) weapon->durability) {
            Refuse(quick);
            std::printf("coop: P%d item %d refused: the weapon needs no repair\n", CurSlot() + 1, item);
            return;
        }

        weapon->durability_f = (float) weapon->durability;
        SndSePlay(SE_WEAPON_REPAIR, -1, 0);
    } else if (use == ITEM_USE_DRINK) {
        int chara = CurBody().loaded_chara;

        // usedActiveItem's rule (checkItemUsed): no drink while the gauge is within 0.2 of full.
        if (!(0.2f + UserStatus->water_now[chara] < UserStatus->water_max[chara])) {
            Refuse(quick);
            std::printf("coop: P%d item %d refused at full water\n", CurSlot() + 1, item);
            return;
        }

        UserStatus->AddDrink(chara, ITEM_LIST[item - ITEM_ATTACH_START].vol, 5.0f);
        PartnerVoiceSound(SE_CHARA_RECOVER); // coop-wellsound: her member's voice
    } else if (use == ITEM_USE_HEAL) {
        if (Life() >= MaxLife()) {
            Refuse(quick);
            std::printf("coop: P%d item %d refused at full life\n", CurSlot() + 1, item);
            return;
        }

        if (!Mutated("item")) {
            SetLife(std::min(MaxLife(), Life() + HealOf(item)));
        }

        PartnerVoiceSound(SE_CHARA_RECOVER); // coop-wellsound: her member's voice
    } else if (!Mutated("item") && !ThrowItem(item)) {
        Refuse(quick);
        return;
    }

    SpendItem(item);
    CurCombat().item_wait = 30;
    std::printf("coop: P%d used item %d (%s), %d left, life %d/%d\n", CurSlot() + 1, item,
                use == ITEM_USE_HEAL     ? "heal"
                : use == ITEM_USE_DRINK  ? "drink"
                : use == ITEM_USE_REPAIR ? "repair"
                : use == ITEM_USE_CURE   ? "cure"
                                         : "throw",
                ItemCount(item),
                Life(), MaxLife());
}

// coop-actorswap: the items parity rows (DC_COOP_TEST_ITEM_PARITY=<item>[,<item>...]): once the partner has stood two
// seconds, each item is used once by player 1 the way retail's Square uses it (checkItemUsed on a quick-use slot, then
// usedActiveItem) and once by player 2 the way her Square does (UseItem), each from the same start for its member (half
// life, half water, poisoned), and what it changed is logged, then everything is put back:
// "coop-parity: item I player N (member M): used U, life +L (full F), water +W, ailments A". "coop-parity: done" after the last.
// coop-actorswap: the throw parity rows (DC_COOP_TEST_THROW_PARITY=<item>[,<item>...]): once the partner has stood two
// seconds, each item is thrown by player 1 (retail's thrown model from his hand: ActorThrowItem as the resident) and then by
// player 2 (her Square: UseItem), each 60 ahead of the thrower, one after the other, and each throw is followed until
// retail's item pool lands it: "coop-parity: throw I player N: thrown U (slot S, item C), landed L after T ticks, spent P".
// "coop-parity: throws done" after the last, "throws settled" three seconds later.
// coop-actorswap: the wear parity rows (DC_COOP_TEST_WEAR=1): once the partner has stood two seconds, each player's equipped
// weapon is worn once by 1.0 from just above a tenth of its durability, from just above a twentieth, and from 0.1 (it
// breaks), player 1's by retail's wear (BattleSubWeaponDmg) and player 2's by hers (PartnerWeaponWear), each put back after:
// "coop-parity: wear CASE player N (member M): result R, message G, durability D -> E, item I -> J". "coop-parity: wear done".
void WearParityTick() {
    static const bool on = TestEnvOn("DC_COOP_TEST_WEAR");
    COOP_LOCAL_FN(test) static int        up = 0;

    if (!on || up < 0 || UserStatus == nullptr || CurBody().loaded_chara < 0 || ++up < 120) {
        return;
    }

    up = -1;

    for (const auto &[name, fraction] : {std::pair{"tenth", 0.1f}, std::pair{"twentieth", 0.05f}, std::pair{"break", 0.0f}}) {
        // (coop-p12sweep4: every player 1-6: the game's player's (ResidentPlayer) by retail's wear, each other player whose body plays here by
        // its body's, in its own scope; it was player 1 and the body in scope)
        for (const coop::PlayerNum player : coop::Players()) {
            const bool resident = player == coop::Resident();

            if (!resident && !(PlayerBodyPlays(player) && g_bodies[PlayerSlot(player)].loaded_chara >= 0)) {
                continue;
            }
            std::optional<BodyScope> body;

            if (!resident) {
                body.emplace(PlayerSlot(player));
            }
            const int    chara = resident ? UserStatus->cur_chara : CurBody().loaded_chara;
            WEAPON_HAVE *weapon = &UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];
            const WEAPON_HAVE kept = *weapon;
            const s8          slot = UserStatus->equipped_weapon_slot[chara];
            const s32         message = DngMessMan.message, timer = DngMessMan.timer;

            weapon->durability_f = fraction > 0.0f ? fraction * weapon->durability + 0.05f : 0.1f;
            const float from = weapon->durability_f;
            const int   item = weapon->item_no;

            DngMessMan.message = 0;
            const int result = resident ? BattleSubWeaponDmg(1.0f, 0) : PartnerWeaponWear(1.0f, 0);
            const WEAPON_HAVE &now = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];

            std::fprintf(stderr, "coop-parity: wear %s player %d (member %d): result %d, message %d, durability %.2f -> %.2f, item %d -> %d\n", name,
                         player.n(), chara, result, (int) DngMessMan.message, from, now.durability_f, item, now.item_no);

            *weapon = kept;
            UserStatus->equipped_weapon_slot[chara] = slot;
            DngMessMan.message = message;
            DngMessMan.timer = timer;
        }
    }

    std::fprintf(stderr, "coop-parity: wear done\n");
}

void ThrowParityTick() {
    static const char *spec = TestEnv("DC_COOP_TEST_THROW_PARITY");
    COOP_LOCAL_FN(test) static int         up = 0;
    COOP_LOCAL_FN(test) static const char *at = nullptr;
    COOP_LOCAL_FN(test) static int         item = -1, player = 0, slot = -1, ticks = 0, had = 0, kind = -1;

    if (spec == nullptr || UserStatus == nullptr || CurBody().loaded_chara < 0 || activeItem.models == nullptr) {
        return;
    }
    // Three seconds after the last throw (three lockstep checksums on a linked pair): "coop-parity: throws settled".
    if (up < 0) {
        if (--up == -180) {
            std::fprintf(stderr, "coop-parity: throws settled\n");
        }
        return;
    }
    if (up < 120) {
        if (++up == 120) {
            at = spec;
        }
        return;
    }

    CMainItemModel *pool = activeItem.models;

    // A throw under way: until its model slot is free again (landed), or 300 ticks.
    if (item >= 0 && player > 0) {
        ticks++;
        if (slot >= 0 && pool->model[slot] == ITEM_MODEL_THROWN && ticks < 300) {
            return;
        }

        const int spent = coop::PlayerFromWire(player) == coop::FirstJoinerSeat() ? had - ItemCount(item) : 0; // (the parity log counts player 2's bag, the scope outside any)

        std::fprintf(stderr, "coop-parity: throw %d player %d: thrown %d (slot %d, item %d), landed %d after %d ticks, spent %d\n", item, player,
                     slot >= 0 ? 1 : 0, slot, kind, slot >= 0 && pool->model[slot] != ITEM_MODEL_THROWN ? 1 : 0, ticks, spent);
        if (player == 1) {
            player = 2;
        } else {
            player = 0;
            item = -1;
        }
        slot = -1;
    }

    if (item < 0) {
        char *end = nullptr;

        item = at != nullptr ? (int) std::strtol(at, &end, 10) : -1;
        if (at == nullptr || end == at) {
            std::fprintf(stderr, "coop-parity: throws done\n");
            up = -1;
            return;
        }
        at = *end == ',' ? end + 1 : end;
        player = 1;
    }

    // The thrower's next throw: 60 ahead of where it faces, the slot it takes noted (the first thrown slot it adds).
    int before[16];

    std::memcpy(before, pool->model, sizeof before);
    ticks = 0;
    kind = -1;
    if (player == 1) {
        sceVu0FVECTOR turned;

        CharaMain.frame->GetRotation(turned);
        const float yaw = turned[1];
        const float to[3] = {CharaMain.pos[0] + 60.0f * sinf(yaw), CharaMain.pos[1], CharaMain.pos[2] + 60.0f * cosf(yaw)};

        ActorThrowItem(0, item, to, false);
    } else {
        PartnerGetItem(item, 1, false);
        had = ItemCount(item);
        CurCombat().item_wait = 0;
        UseItem(item);
    }
    for (int i = 0; i < 16; i++) {
        if (pool->model[i] == ITEM_MODEL_THROWN && before[i] != ITEM_MODEL_THROWN) {
            slot = i;
            kind = pool->model_cash[i] >= 0 ? pool->cash_item[pool->model_cash[i]] : -1;
            break;
        }
    }
}

void ItemParityTick() {
    static const char *spec = TestEnv("DC_COOP_TEST_ITEM_PARITY");
    COOP_LOCAL_FN(test) static int         up = 0;

    if (spec == nullptr || up < 0 || UserStatus == nullptr || CurBody().loaded_chara < 0 || ++up < 120) {
        return;
    }

    up = -1;

    struct Out {
        int   used, life;
        float water;
        int   ailments;
        int   full;
    };
    // The member's start, and its outcome as targets (a gauge stepping there counts as there).
    const auto start = [](int chara) {
        UserStatus->hp[chara] = UserStatus->next_hp[chara] = (s16) (UserStatus->max_hp[chara] / 2);
        UserStatus->life_step[chara] = 0;
        UserStatus->water_now[chara] = UserStatus->water_max[chara] / 2.0f;
        UserStatus->drink_next[chara] = (s16) UserStatus->water_now[chara];
        UserStatus->drink_step[chara] = 0;
        UserStatus->ailments[chara] = AILMENT_POISON;
        UserStatus->ailment_frames[chara] = 0;
    };
    const auto outcome = [](int chara, int used) {
        const int   life = UserStatus->life_step[chara] != 0 ? UserStatus->next_hp[chara] : UserStatus->hp[chara];
        const float water = UserStatus->drink_step[chara] != 0 ? (float) UserStatus->drink_next[chara] : UserStatus->water_now[chara];

        return Out{used, life - UserStatus->max_hp[chara] / 2, water - UserStatus->water_max[chara] / 2.0f, UserStatus->ailments[chara],
                   life >= UserStatus->max_hp[chara] ? 1 : 0};
    };

    for (const char *at = spec; *at != '\0';) {
        char     *end = nullptr;
        const int item = (int) std::strtol(at, &end, 10);

        if (end == at) {
            break;
        }
        at = *end == ',' ? end + 1 : end;

        const CUserStatus status = *UserStatus;
        const ITEM_PACK   bag = PartnerPack();
        int               stand_in[6];

        std::memcpy(stand_in, CurBody().stand_in_life, sizeof stand_in);

        // Player 1: retail's Square, his own member.
        const int one = UserStatus->cur_chara;

        start(one);
        s16 &slot = UserStatus->item_pack.quick_item_slot[0];
        const s16 kept = slot;

        slot = (s16) item;
        const int used_one = checkItemUsed(0);
        slot = kept;
        if (used_one != 0) {
            usedActiveItem(UserStatus, item);
        }
        const Out p1 = outcome(one, used_one);

        *UserStatus = status;

        // Player 2: her Square, her member.
        const int two = CurBody().loaded_chara;
        const int wait = CurCombat().item_wait;

        start(two);
        PartnerGetItem(item, 1, false);
        CurCombat().item_wait = 0;
        const int had = ItemCount(item);
        UseItem(item);
        const Out p2 = outcome(two, ItemCount(item) < had ? 1 : 0);

        CurCombat().item_wait = wait;
        *UserStatus = status;
        PartnerPack() = bag;
        std::memcpy(CurBody().stand_in_life, stand_in, sizeof stand_in);

        for (const auto &[number, chara, o] : {std::tuple{1, one, p1}, std::tuple{2, two, p2}}) {
            std::fprintf(stderr, "coop-parity: item %d player %d (member %d): used %d, life %+d (full %d), water %+.1f, ailments %x\n", item, number,
                         chara, o.used, o.life, o.full, o.water, o.ailments);
        }
    }

    std::fprintf(stderr, "coop-parity: done\n");
}

void Equip(int slot) {
    int chara = CurBody().loaded_chara;

    if (UserStatus->equipped_weapon_slot[chara] == slot) {
        return;
    }

    // coop: gaps2
    // The player's weapon menu refuses a change in a floor's no-weapon-change zone and while the
    // member is cursed (battlemenu.cpp's WepMenu warnings 4 and 3); so does pad 2's.
    // DC_COOP_MUTATE=weaponzone lets it change, for the test's twin.
    if (!Mutated("weaponzone") &&
        (UserStatus->res_limit_zone_current == RES_LIMIT_ZONE_NO_WEAPON_CHANGE || (UserStatus->ailments[chara] & AILMENT_CURSE) != 0)) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        std::printf("coop: P%d's weapon change refused (zone %d, ailments %#x)\n", CurSlot() + 1, (int) UserStatus->res_limit_zone_current,
                    (unsigned) UserStatus->ailments[chara]);
        return;
    }

    UserStatus->equipped_weapon_slot[chara] = (s8) slot;
    SndSePlay(MENU_SOUND_CONFIRM, -1, 0);

    // The hand's model follows; the damage and the HUD already have the new weapon if it cannot.
    bool shown = !Mutated("weapon") && ReloadWeapon();

    if (shown) {
        CurCombat().reloads++;
    }

    // The hand has this weapon now (or, with the weapon twin, is left as it was): the every-tick check
    // (StepThirst) is for changes made elsewhere.
    CurCombat().held_item = UserStatus->chara_weapons[chara][slot].item_no;
    CurCombat().held_slot = slot;

    std::printf("coop: P%d weapon slot %d (item %d, attack %d)%s\n", CurSlot() + 1, slot, UserStatus->chara_weapons[chara][slot].item_no, Damage(),
                shown ? "" : ", hand model unchanged");
}

// The panel's buttons: Up and Down the row, Left and Right the page, Cross equips or uses, Triangle
// or Circle closes.
void PanelInput(std::uint16_t pressed) {
    int rows[32];
    int count = CurCombat().page == 0 ? WeaponSlots(rows, 11) : CurCombat().page == 1 ? UsableItems(rows, 32) : BagItems(rows, 32); // coop-inventory

    if ((pressed & (kInputTriangle | kInputCircle)) != 0) {
        CurCombat().panel = false;
        CurCombat().circle_spent = true;
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        return;
    }

    if ((pressed & (kInputLeft | kInputRight)) != 0) {
        // coop-inventory: a third page, the Bag, while the players have a bag each.
        CurCombat().page = (CurCombat().page + ((pressed & kInputRight) != 0 ? 1 : PanelPages() - 1)) % PanelPages();
        CurCombat().row = 0;
        SndSePlay(MENU_SOUND_CURSOR, -1, 0);
        return;
    }

    if (count > 0 && (pressed & (kInputUp | kInputDown)) != 0) {
        CurCombat().row = (CurCombat().row + ((pressed & kInputDown) != 0 ? 1 : count - 1)) % count;
        SndSePlay(MENU_SOUND_CURSOR, -1, 0);
    }

    CurCombat().row = count > 0 ? std::clamp(CurCombat().row, 0, count - 1) : 0;

    // coop-inventory: Square on the Bag page puts the item in P2's selected quick-use slot.
    if (count > 0 && CurCombat().page == 2 && (pressed & kInputSquare) != 0 && OwnBags()) {
        PartnerSlotAssign(rows[CurCombat().row]);
        return;
    }

    // coop-inventory: Square on the Items page, and Cross on the Bag page, send the item to player 1.
    if (count > 0 && CurCombat().page >= 1 && (pressed & (CurCombat().page == 1 ? kInputSquare : kInputCross)) != 0 && OwnBags()) {
        SendItem(2, rows[CurCombat().row]);
        return;
    }

    if (count > 0 && (pressed & kInputCross) != 0) {
        if (CurCombat().page == 0) {
            Equip(rows[CurCombat().row]);
        } else {
            CurCombat().item = rows[CurCombat().row];
            UseItem(rows[CurCombat().row]);
        }
    }
}

// A new floor numbers its monsters afresh: what the partner held from the last one goes.
void CheckFloor() {
    int key = selectMapNo * 256 + UserStatus->cur_floor;

    if (key == g_floor_key) {
        return;
    }

    g_floor_key = key;
    RingFloorOff(CurSlot());
    CurLockSet(-1);
    CurCombat().charging = false;
    CurCombat().aiming = false;
    CurCombat().panel = false;

    for (Throw &thrown : CurCombat().throws) {
        thrown.life = 0;
    }
}

// Holds the swing at its charge: the levels come with time, and letting go of Cross releases the
// blow (or the shot) the level scales. Returns once the release has started the next motion.
void StepCharge() {
    CCharacter *partner = CurBody().chara;
    int         chara = CurBody().loaded_chara;

    CurCombat().charge_ticks = std::min(CurCombat().charge_ticks + 1, kChargeMost);

    // v03pt-b: Ruby's charge counts as BattleActionPlay_Ruby's charge_time (to 60); at 58 her model glows blue, retail's
    // setUnitAmbientAnime(15, 1, 0, 122, 208), on this body's own pulse.
    if (chara == CHARA_RUBY && CurBody().motion == kRubyChargeMotion) {
        CurCombat().ruby_charge_time = std::min(CurCombat().ruby_charge_time + 1, 60);
        if (CurCombat().ruby_charge_time == 58 && !Mutated("ruby_charge_light_off")) {
            PulseSet(PulseOwner(), 15.0f, 1.0f, 0.0f, 122.0f, 208.0f);
        }
    }

    if (CurCombat().charge_level == 0 && CurCombat().charge_ticks >= kChargeLevel1) {
        CurCombat().charge_level = 1;
        SndSePlay(SE_LOCK_ON, -1, 0);
        std::printf("coop: P%d charge level 1\n", CurSlot() + 1);
    }

    if (CurCombat().charge_level == 1 && CurCombat().charge_ticks >= kChargeLevel2 && UserStatus->skill_owned[chara] != 0) {
        CurCombat().charge_level = 2;
        SndSePlay(SE_LOCK_ON, -1, 0);
        std::printf("coop: P%d charge level 2\n", CurSlot() + 1);
    }

    // A swing without a charge motion of its own waits on its last frame.
    if (CurBody().motion == CurBody().attack_motion) {
        partner->motion_type.state.time = (float) partner->motion_type.motion_info[CurBody().attack_motion].end - 1.0f;
    }

    if (CurCombat().held) {
        return;
    }

    int  next = CurBody().attack_stage + 1;
    bool staged = next < 2 && kTapMotions[chara][next] >= 0 && HasMotion(kTapMotions[chara][next]);

    CurCombat().charging = false;
    CurCombat().scale = CurCombat().charge_level > 0 && !Mutated("charge") ? kChargeScale : 1.0f;
    CurBody().attack_ticks = 0;

    if (CurCombat().charge_level == 2) {
        MarkHit(NowColData->Set(CurBody().pos, Damage(), 1, kWaveRadius, 0.0f, 2, 2, 0, 0), HitKind::Special);
        CurCombat().waves++;
        CurCombat().last_wave_damage = Damage();
        std::printf("coop: P%d charge wave, %d damage\n", CurSlot() + 1, Damage());
    }

    if (CurCombat().charge_level > 0) {
        // A charged release wears the weapon as ToanKey_Play's does (2.0, or 3.0 at the second level).
        PartnerWeaponWear(CurCombat().charge_level >= 2 ? 3.0f : 2.0f, 0);
        CurCombat().charges++;
        std::printf("coop: P%d charged release %d, level %d, %d damage\n", CurSlot() + 1, CurCombat().charges, CurCombat().charge_level, Damage());
    }

    if (chara == CHARA_RUBY && HasMotion(kRubyChargedCast)) {
        // Ruby lets her charge go with her charged cast, as BattleActionPlay_Ruby goes from 14 to 16.
        CurCombat().charged_blow = true;
        CurBody().attack_hit = false;
        CurBody().swings++;
        CurBody().since_attack = 0;
        CurBody().attack_motion = kRubyChargedCast;
        PlayMotion(kRubyChargedCast, 4);
        partner->motion_type.state.time = (float) partner->motion_type.motion_info[kRubyChargedCast].start;
    } else if (staged) {
        StartStage(next);
    } else if (CurCombat().charge_level > 0) {
        CurCombat().charged_blow = true;
        CurBody().attack_hit = false;
        CurBody().swings++;
        CurBody().since_attack = 0;

        if (HasMotion(kTapMotions[chara][0])) {
            StartStage(CurBody().attack_stage);
        } else {
            PlayMotion(1, 4);
        }
    } else {
        CurBody().attacking = false;
        PlayMotion(0, 0);
    }
}

#include "coop/coop_combat_items.ipp" // (using and throwing items)
#include "coop/coop_combat_damage.ipp" // (charge, weapons, damage and ailments)
#include "coop/coop_combat_attack.ipp" // (shots, attacks, guard and the lock)
    }
}

} // namespace coop
