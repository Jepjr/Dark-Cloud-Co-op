// coop-xiaofish (Jep 11-16): each player fishes as their own character. See coop_fishbody.hpp.
#include "coop/coop_fishbody.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include <libvu0.h>

#include "character.hpp"
#include "cloth.hpp"
#include "dataread.hpp"
#include "frame.hpp"
#include "framevu1.hpp"
#include "gameutil.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_core.hpp"
#include "coop/coop_loadprof.hpp" // coop-dooranim: the reads timed (test hook)
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

using namespace coop;

namespace dc::game {
extern const std::array<const char *, 6> charaNameTbl; // btitem.cpp: each member's .chr pack
} // namespace dc::game

namespace coop::fishbody {
namespace {

// A role is one bone of the body as both models have it. bone: the frame's name in that model. tip and (x, y, z): for an arm or leg
// bone, the joint it points at and the direction it points along in the shared reference pose (arms level, legs down), so models that
// rest differently (Toan and Xiao arms out, Goro, Ruby and Ungaga arms down) share one reference. (0, 0, 0): the rest pose as it is.
// The model's space: y up, its face +z, its right -x. debug\tools\anim\fishbody.py reads these tables from this file.
struct Role {
    const char *role;
    const char *bone;
    const char *tip;
    int         x, y, z;
};

// (the tables' rows, by number)
enum : int {
    kCentre = 0,
    kHips = 2,
    kSpine = 3,
    kNeck = 4,
    kHead = 5,
    kLeftArm = 7,
    kLeftFore = 8,
    kLeftHand = 9,
    kRightArm = 11,
    kRightFore = 12,
    kRightHand = 13,
    kRightThigh = 14,
    kRightShin = 15,
    kRightFoot = 16,
    kRightToe = 17,
    kLeftThigh = 18,
    kLeftShin = 19,
    kLeftFoot = 20,
    kLeftToe = 21,
    kRoles = 22
};

// Toan's fishing model, chara/c01d_turi.chr (his dungeon body's skeleton with the rod, float and hook beside it)
// fishbody-map toan
const Role kToan[kRoles] = {
    {"centre", "ctr", "", 0, 0, 0},
    {"root", "c01d_1_2_1_1", "", 0, 0, 0},
    {"hips", "jnt1_1", "", 0, 0, 0},
    {"spine", "jnt2_1", "", 0, 0, 0},
    {"neck", "jnt11_1", "", 0, 0, 0},
    {"head", "jnt12_1", "", 0, 0, 0},
    {"lcollar", "jnt8_1", "", 0, 0, 0},
    {"larm", "jnt9_1", "jnt9_2", 1, 0, 0},
    {"lfore", "jnt9_2", "eff9", 1, 0, 0},
    {"lhand", "jnt10_1", "eff10", 1, 0, 0},
    {"rcollar", "jnt16_1", "", 0, 0, 0},
    {"rarm", "jnt17_1", "jnt17_2", -1, 0, 0},
    {"rfore", "jnt17_2", "eff17", -1, 0, 0},
    {"rhand", "jnt18_1", "eff18", -1, 0, 0},
    {"rthigh", "jnt22_1", "jnt22_2", 0, -1, 0},
    {"rshin", "jnt22_2", "eff22", 0, -1, 0},
    {"rfoot", "jnt23_1", "", 0, 0, 0},
    {"rtoe", "jnt24_1", "", 0, 0, 0},
    {"lthigh", "jnt5_1", "jnt5_2", 0, -1, 0},
    {"lshin", "jnt5_2", "eff5", 0, -1, 0},
    {"lfoot", "jnt6_1", "", 0, 0, 0},
    {"ltoe", "jnt7_1", "", 0, 0, 0},
};
// fishbody-map end

// Xiao, dun/mainchara/c04b.chr. Her right hand holds the rod at its item point, in her palm (her weapon point is her left hand's).
// fishbody-grip xiao item
// fishbody-lgrip xiao weapon
// fishbody-map xiao
const Role kXiao[kRoles] = {
    {"centre", "c_ctr", "", 0, 0, 0},
    {"root", "g_ctr", "", 0, 0, 0},
    {"hips", "jnt1_1", "", 0, 0, 0},
    {"spine", "jnt2_1", "", 0, 0, 0},
    {"neck", "jnt11_1", "", 0, 0, 0},
    {"head", "jnt12_1", "", 0, 0, 0},
    {"lcollar", "jnt6_1", "", 0, 0, 0},
    {"larm", "jnt10_1", "jnt10_2", 1, 0, 0},
    {"lfore", "jnt10_2", "eff10", 1, 0, 0},
    {"lhand", "jnt9_1", "eff9", 1, 0, 0},
    {"rcollar", "jnt19_1", "", 0, 0, 0},
    {"rarm", "jnt20_1", "jnt20_2", -1, 0, 0},
    {"rfore", "jnt20_2", "eff20", -1, 0, 0},
    {"rhand", "jnt21_1", "eff21", -1, 0, 0},
    {"rthigh", "jnt25_1", "jnt25_2", 0, -1, 0},
    {"rshin", "jnt25_2", "eff25", 0, -1, 0},
    {"rfoot", "jnt26_1", "", 0, 0, 0},
    {"rtoe", "jnt27_1", "", 0, 0, 0},
    {"lthigh", "jnt3_1", "jnt3_2", 0, -1, 0},
    {"lshin", "jnt3_2", "eff3", 0, -1, 0},
    {"lfoot", "jnt4_1", "", 0, 0, 0},
    {"ltoe", "jnt5_1", "", 0, 0, 0},
};
// fishbody-map end

// Goro, dun/mainchara/c06b.chr. He rests arms down, his hammer in his left hand (its weapon point); his right hand's item point
// is in its palm. One spine bone less than Toan (hips and spine are his two), his legs hang from his centre.
// fishbody-grip goro item
// fishbody-lgrip goro weapon
// fishbody-map goro
const Role kGoro[kRoles] = {
    {"centre", "null69", "", 0, 0, 0},
    {"root", "null71_1", "", 0, 0, 0},
    {"hips", "jnt3_1", "", 0, 0, 0},
    {"spine", "jnt4_1", "", 0, 0, 0},
    {"neck", "jnt5_1", "", 0, 0, 0},
    {"head", "jnt6_1", "", 0, 0, 0},
    {"lcollar", "jnt8_1", "", 0, 0, 0},
    {"larm", "jnt9_1", "jnt9_2", 1, 0, 0},
    {"lfore", "jnt9_2", "eff9", 1, 0, 0},
    {"lhand", "jnt10_1", "eff10", 1, 0, 0},
    {"rcollar", "jnt17_1", "", 0, 0, 0},
    {"rarm", "jnt18_1", "jnt18_2", -1, 0, 0},
    {"rfore", "jnt18_2", "eff18", -1, 0, 0},
    {"rhand", "jnt19_1", "eff19", -1, 0, 0},
    {"rthigh", "jnt22_1", "jnt22_2", 0, -1, 0},
    {"rshin", "jnt22_2", "eff22", 0, -1, 0},
    {"rfoot", "jnt28_1", "", 0, 0, 0},
    {"rtoe", "jnt31_1", "", 0, 0, 0},
    {"lthigh", "jnt11_1", "jnt11_2", 0, -1, 0},
    {"lshin", "jnt11_2", "eff11", 0, -1, 0},
    {"lfoot", "jnt24_1", "", 0, 0, 0},
    {"ltoe", "jnt33_1", "", 0, 0, 0},
};
// fishbody-map end

// Ruby, dun/mainchara/c05a.chr. Her bones are named, not numbered, and her hands have no end joint: a hand's direction is its
// forearm's ("-<frame>": from that frame to this one). Her right hand has no holding point (her weapon point hangs on her
// forearm, at the wrist): her left hand's item point, mirrored ("~item"). Her centre is her hips.
// fishbody-grip ruby ~item
// fishbody-lgrip ruby item
// fishbody-map ruby
const Role kRuby[kRoles] = {
    {"centre", "hip", "", 0, 0, 0},
    {"root", "ruby_3_2_4", "", 0, 0, 0},
    {"hips", "hip", "", 0, 0, 0},
    {"spine", "spine", "", 0, 0, 0},
    {"neck", "neck", "", 0, 0, 0},
    {"head", "face", "", 0, 0, 0},
    {"lcollar", "l_sdr", "", 0, 0, 0},
    {"larm", "l_arm", "l_farm", 1, 0, 0},
    {"lfore", "l_farm", "l_hand", 1, 0, 0},
    {"lhand", "l_hand", "-l_farm", 1, 0, 0},
    {"rcollar", "r_sdr", "", 0, 0, 0},
    {"rarm", "r_arm", "r_farm", -1, 0, 0},
    {"rfore", "r_farm", "r_hand", -1, 0, 0},
    {"rhand", "r_hand", "-r_farm", -1, 0, 0},
    {"rthigh", "r_upleg", "r_leg", 0, -1, 0},
    {"rshin", "r_leg", "r_foot", 0, -1, 0},
    {"rfoot", "r_foot", "", 0, 0, 0},
    {"rtoe", "r_toe", "", 0, 0, 0},
    {"lthigh", "l_upleg", "l_leg", 0, -1, 0},
    {"lshin", "l_leg", "l_foot", 0, -1, 0},
    {"lfoot", "l_foot", "", 0, 0, 0},
    {"ltoe", "l_toe", "", 0, 0, 0},
};
// fishbody-map end

// Ungaga, dun/mainchara/c10b.chr. His staff's weapon point is in his right palm.
// fishbody-grip ungaga weapon
// fishbody-lgrip ungaga item
// fishbody-map ungaga
const Role kUngaga[kRoles] = {
    {"centre", "null84", "", 0, 0, 0},
    {"root", "c10a_2", "", 0, 0, 0},
    {"hips", "jnt1_1", "", 0, 0, 0},
    {"spine", "jnt27_1", "", 0, 0, 0},
    {"neck", "jnt3_1", "", 0, 0, 0},
    {"head", "jnt4_1", "", 0, 0, 0},
    {"lcollar", "jnt16_1", "", 0, 0, 0},
    {"larm", "jnt32_1", "jnt32_2", 1, 0, 0},
    {"lfore", "jnt32_2", "eff32", 1, 0, 0},
    {"lhand", "jnt29_1", "eff29", 1, 0, 0},
    {"rcollar", "jnt38_1", "", 0, 0, 0},
    {"rarm", "jnt39_1", "jnt39_2", -1, 0, 0},
    {"rfore", "jnt39_2", "eff39", -1, 0, 0},
    {"rhand", "jnt40_1", "eff40", -1, 0, 0},
    {"rthigh", "jnt22_1", "jnt22_2", 0, -1, 0},
    {"rshin", "jnt22_2", "eff22", 0, -1, 0},
    {"rfoot", "jnt24_1", "", 0, 0, 0},
    {"rtoe", "jnt26_1", "", 0, 0, 0},
    {"lthigh", "jnt12_1", "jnt12_2", 0, -1, 0},
    {"lshin", "jnt12_2", "eff12", 0, -1, 0},
    {"lfoot", "jnt13_1", "", 0, 0, 0},
    {"ltoe", "jnt14_1", "", 0, 0, 0},
};
// fishbody-map end

// Osmond, dun/mainchara/c18a.chr. His gun's weapon point is in his right palm. His head is one bone (neck2); the neck role is
// the chain's start under it (chn3, where neck2 sits). His feet rest below his root: he hovers.
// fishbody-grip osmond weapon
// fishbody-lgrip osmond item
// fishbody-hover osmond
// fishbody-map osmond
const Role kOsmond[kRoles] = {
    {"centre", "null11", "", 0, 0, 0},
    {"root", "null13", "", 0, 0, 0},
    {"hips", "hip", "", 0, 0, 0},
    {"spine", "spine", "", 0, 0, 0},
    {"neck", "chn3", "", 0, 0, 0},
    {"head", "neck2", "", 0, 0, 0},
    {"lcollar", "l_srd", "", 0, 0, 0},
    {"larm", "l_arm", "l_farm", 1, 0, 0},
    {"lfore", "l_farm", "eff5", 1, 0, 0},
    {"lhand", "l_hand", "eff6", 1, 0, 0},
    {"rcollar", "r_srd", "", 0, 0, 0},
    {"rarm", "r_arm", "r_farm", -1, 0, 0},
    {"rfore", "r_farm", "eff16", -1, 0, 0},
    {"rhand", "r_hand", "eff17", -1, 0, 0},
    {"rthigh", "r_upleg", "r_leg", 0, -1, 0},
    {"rshin", "r_leg", "eff21", 0, -1, 0},
    {"rfoot", "r_foot", "", 0, 0, 0},
    {"rtoe", "r_toe", "", 0, 0, 0},
    {"lthigh", "l_upleg", "l_leg", 0, -1, 0},
    {"lshin", "l_leg", "eff8", 0, -1, 0},
    {"lfoot", "l_foot", "", 0, 0, 0},
    {"ltoe", "l_toe", "", 0, 0, 0},
};
// fishbody-map end

const Role *MapOf(int member) {
    static const Role *const maps[6] = {nullptr, kXiao, kGoro, kRuby, kUngaga, kOsmond};

    return member >= 0 && member < 6 ? maps[member] : nullptr;
}

// The bones a door's pose goes onto (coop-dooranim): every member's, Toan's own too (a player 2-6 who plays him wears his dungeon
// pack: the same bones, none of his town pack's door motions).
const Role *BodyMap(int member) {
    return member == 0 ? kToan : MapOf(member);
}

// The members who hover (as the fishbody-hover lines above): no foot planted, the centre as high as their own idle holds it.
bool HoversOf(int member) {
    return member == 5; // (Osmond)
}

// The frame in the member's right hand that holds the rod (as the fishbody-grip lines above): "~<frame>" is the left hand's
// frame mirrored onto the right hand.
const char *GripOf(int member) {
    static const char *const grips[6] = {nullptr, "item", "item", "~item", "weapon", "weapon"};

    return member >= 0 && member < 6 ? grips[member] : nullptr;
}

// The frame in the member's left hand that holds what Toan's left hand holds (as the fishbody-lgrip lines above; Toan's: item).
// coop-fishhold: his left hand holds the float as he stands and the hook, with the catch on it, as he holds it up.
const char *LeftGripOf(int member) {
    static const char *const grips[6] = {"item", "weapon", "weapon", "item", "item", "item"};

    return member >= 0 && member < 6 ? grips[member] : nullptr;
}

// ---- small sums: rotations as m[row][column] (column c the bone's axis c), no trigonometry anywhere (every copy must get the
// same bits: the rod's step goes into the fishing line's simulation)
struct M3 {
    float m[3][3];
};
struct V3 {
    float v[3];
};

M3 Mul(const M3 &a, const M3 &b) {
    M3 out;

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            out.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        }
    }
    return out;
}

M3 Transpose(const M3 &a) {
    M3 out;

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            out.m[i][j] = a.m[j][i];
        }
    }
    return out;
}

// a with its axes' lengths taken out: a pure turn (a frame's matrix may carry a scale, as Ungaga's forearms' ends do).
M3 Ortho(const M3 &a) {
    M3 out = a;

    for (int c = 0; c < 3; c++) {
        const float n = std::sqrt(a.m[0][c] * a.m[0][c] + a.m[1][c] * a.m[1][c] + a.m[2][c] * a.m[2][c]);

        for (int r = 0; n > 0.0f && r < 3; r++) {
            out.m[r][c] = a.m[r][c] / n;
        }
    }
    return out;
}

// The inverse (a frame's matrix may carry a scale: its transpose is not its inverse).
M3 Inverse(const M3 &a) {
    const float(&m)[3][3] = a.m;
    const float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                      m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    const float k = det != 0.0f ? 1.0f / det : 0.0f;

    return {{{(m[1][1] * m[2][2] - m[1][2] * m[2][1]) * k, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * k, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * k},
             {(m[1][2] * m[2][0] - m[1][0] * m[2][2]) * k, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * k, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * k},
             {(m[1][0] * m[2][1] - m[1][1] * m[2][0]) * k, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * k, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * k}}};
}

V3 Apply(const M3 &a, const V3 &v) {
    return {{a.m[0][0] * v.v[0] + a.m[0][1] * v.v[1] + a.m[0][2] * v.v[2], a.m[1][0] * v.v[0] + a.m[1][1] * v.v[1] + a.m[1][2] * v.v[2],
             a.m[2][0] * v.v[0] + a.m[2][1] * v.v[1] + a.m[2][2] * v.v[2]}};
}

V3 Add(const V3 &a, const V3 &b) {
    return {{a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2]}};
}

V3 Sub(const V3 &a, const V3 &b) {
    return {{a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2]}};
}

V3 Scale(const V3 &a, float k) {
    return {{a.v[0] * k, a.v[1] * k, a.v[2] * k}};
}

float Dot(const V3 &a, const V3 &b) {
    return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2];
}

float Length(const V3 &a) {
    return std::sqrt(Dot(a, a));
}

V3 Unit(const V3 &a) {
    const float n = Length(a);

    return n > 0.0f ? Scale(a, 1.0f / n) : a;
}

// The shortest turn taking direction a onto direction b (a quaternion from the cross and dot, made a matrix).
M3 Between(const V3 &from, const V3 &to) {
    const V3    a = Unit(from), b = Unit(to);
    float       x = a.v[1] * b.v[2] - a.v[2] * b.v[1], y = a.v[2] * b.v[0] - a.v[0] * b.v[2], z = a.v[0] * b.v[1] - a.v[1] * b.v[0];
    float       w = 1.0f + Dot(a, b);
    const float n = std::sqrt(x * x + y * y + z * z + w * w);

    if (n > 0.0f) {
        x /= n, y /= n, z /= n, w /= n;
    } else {
        w = 1.0f;
    }
    return {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
             {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
             {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
}

// The angle between two directions, in degrees (the numbers' only: never in the pose).
float Angle(const V3 &a, const V3 &b) {
    return std::acos(std::clamp(Dot(Unit(a), Unit(b)), -1.0f, 1.0f)) * 57.29578f;
}

float OffLine(const V3 &point, const V3 &origin, const V3 &axis) {
    const V3    v = Sub(point, origin);
    const float along = Dot(v, axis);

    return std::sqrt(std::max(0.0f, Dot(v, v) - along * along));
}

// How much a prop the motion keys this far from Toan's left hand's item point is held in it (coop-fishhold): all of it within 2
// (held: 0.3 to 1.8), none past 6 (on the line: 6.4 and up, debug	oolsnim\check.py --props), a straight ramp between.
float HeldBy(float far) {
    return std::min(1.0f, std::max(0.0f, (6.0f - far) / 4.0f));
}

// coop-fishline: how much Toan's left hand holds the rod, his item point this far from his right hand's weapon point: all within
// kLeftNear, none past kLeftFar (wide: his hand comes off the rod fast, and a placed arm's difference from his is eased over it).
constexpr float kLeftNear = 1.0f, kLeftFar = 8.0f;

float HeldOn(float far) {
    return std::min(1.0f, std::max(0.0f, (kLeftFar - far) / (kLeftFar - kLeftNear)));
}

// A turn as a quaternion (x, y, z, w) and back: square roots only.
struct Q4 {
    float x, y, z, w;
};

Q4 QuatOf(const M3 &turn) {
    const M3   a = Ortho(turn);
    const auto &m = a.m;
    const float t = m[0][0] + m[1][1] + m[2][2];

    if (t > 0.0f) {
        const float r = std::sqrt(1.0f + t);

        return {(m[2][1] - m[1][2]) / (2 * r), (m[0][2] - m[2][0]) / (2 * r), (m[1][0] - m[0][1]) / (2 * r), 0.5f * r};
    }
    if (m[0][0] >= m[1][1] && m[0][0] >= m[2][2]) {
        const float r = std::sqrt(1.0f + m[0][0] - m[1][1] - m[2][2]);

        return {0.5f * r, (m[0][1] + m[1][0]) / (2 * r), (m[0][2] + m[2][0]) / (2 * r), (m[2][1] - m[1][2]) / (2 * r)};
    }
    if (m[1][1] >= m[2][2]) {
        const float r = std::sqrt(1.0f + m[1][1] - m[0][0] - m[2][2]);

        return {(m[0][1] + m[1][0]) / (2 * r), 0.5f * r, (m[1][2] + m[2][1]) / (2 * r), (m[0][2] - m[2][0]) / (2 * r)};
    }
    const float r = std::sqrt(1.0f + m[2][2] - m[0][0] - m[1][1]);

    return {(m[0][2] + m[2][0]) / (2 * r), (m[1][2] + m[2][1]) / (2 * r), 0.5f * r, (m[1][0] - m[0][1]) / (2 * r)};
}

M3 TurnOf(const Q4 &q) {
    const float x = q.x, y = q.y, z = q.z, w = q.w;

    return {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
             {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
             {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
}

// t of a turn, from none: the quaternion's straight blend from no turn, made unit (never the long way round; no trigonometry).
M3 Part(const M3 &turn, float t) {
    if (t <= 0.0f) {
        return {{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
    }
    if (t >= 1.0f) {
        return Ortho(turn);
    }
    Q4 q = QuatOf(turn);

    if (q.w < 0.0f) {
        q = {-q.x, -q.y, -q.z, -q.w};
    }
    Q4          b = {q.x * t, q.y * t, q.z * t, 1.0f + (q.w - 1.0f) * t};
    const float n = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z + b.w * b.w);

    b = {b.x / n, b.y / n, b.z / n, b.w / n};
    return TurnOf(b);
}

// coop-gorofish (Jep's v0.3 playtest 12-05, Goro: "when goro is fishing his arm is going through his body"). The retarget had no body
// volume: the left arm reaching the rod in the right hand (coop-fishline) crossed the torso (its forearm's line up to 2.89 inside
// Goro's, 2.35 Osmond's, 2.13 Xiao's, 1.78 Ungaga's, 1.11 Ruby's; Toan's own never: 0.19 outside at the nearest). The torso: the
// model's skin mesh (its "skin" frame's MDT) at rest, the vertices whose nearest bone is none of the arms', legs' or the head's and
// that lie within the shoulders' width (kTorsoWide of it), from the spine joint in the model's axes. Its shape: kTorsoBands heights
// from the hips joint to the neck joint, each centred on the line between them, kTorsoSectors directions round it, each the furthest
// vertex out that way within a band's step and half a sector (a direction short of half the band's furthest: its mirror's across the
// body, then its nearest full neighbours' between: the hanging arms take the vertices beside the torso at rest, a cape's wearer has no
// back in the skin). A point's depth: the shape's reach that way at its height (straight lines between bands and directions) less
// how far out it lies, and beyond the shape's top or bottom, less how far too: no step anywhere. debug\tools\anim\fishbody.py has the
// same sums (TORSO_BANDS ... CLEAR) and check.py holds every member's every half frame to them (lin).
constexpr int   kTorsoBands = 8, kTorsoSectors = 16;
constexpr float kTorsoWide = 1.1f;
constexpr float kSectorCos = 0.980785f; // (half a sector: 11.25 degrees)
constexpr float kSector[kTorsoSectors][2] = {{1.0f, 0.0f},        {0.92388f, 0.382683f},   {0.707107f, 0.707107f},   {0.382683f, 0.92388f},
                                             {0.0f, 1.0f},        {-0.382683f, 0.92388f},  {-0.707107f, 0.707107f},  {-0.92388f, 0.382683f},
                                             {-1.0f, 0.0f},       {-0.92388f, -0.382683f}, {-0.707107f, -0.707107f}, {-0.382683f, -0.92388f},
                                             {0.0f, -1.0f},       {0.382683f, -0.92388f},  {0.707107f, -0.707107f},  {0.92388f, -0.382683f}};
// The left arm: Toan's turns swung out from the shoulder by part of kSwing (45 degrees about the line forward and up, the model's axes
// at rest: an arm down swings out to the left and forward, one across the belly out and up off it; about the forward line alone or
// the up line alone Goro's forearm stayed 0.72 and 0.35 inside), as far as its forearm is in the torso; then the arm placed on the
// rod over it, as far as Toan's hand holds the rod and that arm's forearm is clear: kClear outside the torso or more: whole; at its
// outline (kClearNone): none (let go: Jep 12-05 picked the rod one-handed where both hands can't hold it clear of the body).
const M3        kSwing = {{{0.707107f, -0.5f, 0.5f}, {0.5f, 0.853553f, 0.146447f}, {-0.5f, 0.146447f, 0.853553f}}};
constexpr float kClearNone = 0.0f, kClear = 0.6f;

// ---- a model as its pack has it: the frames' names, parents and rest places
struct Bone {
    char name[32];
    int  parent;
    bool mesh;
    M3   rot; // rest, local to the parent
    V3   pos;
};

struct Rig {
    bool              read = false; // tried
    bool              ok = false;
    std::vector<Bone> bones;
    std::vector<M3>   rest_rot; // rest, in the model's space
    std::vector<V3>   rest_pos;
    int               of[kRoles] = {};
    M3                ref[kRoles] = {};
    float             leg = 1.0f, arm = 1.0f;
    int               grip = -1, rod = -1, shown[3] = {-1, -1, -1}; // Toan's fishing model: the hand's weapon point, the rod, the three props
    int               tip = -1;                                     // and the rod's tip
    M3                rod_in_grip = {};                             // the rod's turn in the weapon point's frame (it is rigid there)
    float             hold_along = 0.0f;                            // from the rod's origin up its line to where Toan's palm holds it
    V3                tip_pos = {};                                 // the tip in the rod's own frame
    V3                hold_off = {};                                // a member's model: the rod's holding point in its right hand's frame
    V3                left_off = {};                                // and its left hand's holding point in its left hand's frame
    int               lgrip = -1, hook = -1, flt = -1;              // Toan's fishing model: his left hand's item point, the hook, the float
    bool              hovers = false;                               // and whether it hovers (no foot planted, its centre lifted)
    float             lift = 0.0f;                                  // (how high: its own idle's centre over its rest)
    bool              torso = false;                                // coop-gorofish: a member's torso's shape (kTorsoBands), read
    float             torso_low = 0.0f, torso_step = 1.0f;          // its lowest band's height and the step between bands, from the spine joint
    float             torso_cx[kTorsoBands] = {}, torso_cz[kTorsoBands] = {};
    float             torso_reach[kTorsoBands][kTorsoSectors] = {};
};

int Find(const Rig &rig, const char *name) {
    for (size_t i = 0; i < rig.bones.size(); i++) {
        if (std::strcmp(rig.bones[i].name, name) == 0) {
            return (int) i;
        }
    }
    return -1;
}

int LittleInt(const u_char *at) {
    int value;

    std::memcpy(&value, at, 4);
    return value;
}

// A pack's member by name: each has an 80-byte header (its name, the header's size, the member's size, the step to the next).
const u_char *Member(const u_char *pack, int size, const char *name, int *member_size) {
    for (int at = 0; at + 76 <= size;) {
        const char *here = reinterpret_cast<const char *>(pack + at);
        const int   head = LittleInt(pack + at + 64), bytes = LittleInt(pack + at + 68), step = LittleInt(pack + at + 72);

        if (here[0] == 0) {
            break;
        }
        if (name == nullptr ? (std::strlen(here) > 4 && std::strcmp(here + std::strlen(here) - 4, ".cfg") == 0) : std::strcmp(here, name) == 0) {
            if (head < 0 || bytes < 0 || at + head + bytes > size) {
                return nullptr;
            }
            *member_size = bytes;
            return pack + at + head;
        }
        if (step < 76) {
            break;
        }
        at += step;
    }
    return nullptr;
}

// The file a configuration names for a command (its MODEL "name" line, not SHADOW_MODEL's; its MOTION line).
bool CfgName(const u_char *cfg, int size, const char *command, char *out, size_t out_size) {
    const char  *text = reinterpret_cast<const char *>(cfg);
    const size_t n = std::strlen(command);

    for (int at = 0; at < size;) {
        int end = at;

        while (end < size && text[end] != '\n') {
            end++;
        }
        if (end - at > (int) n + 1 && std::strncmp(text + at, command, n) == 0 && (text[at + n] == ' ' || text[at + n] == '\t')) {
            const char *open = static_cast<const char *>(std::memchr(text + at, '"', end - at));
            const char *close = open != nullptr ? static_cast<const char *>(std::memchr(open + 1, '"', text + end - open - 1)) : nullptr;

            if (close != nullptr && (size_t) (close - open - 1) < out_size) {
                std::memcpy(out, open + 1, close - open - 1);
                out[close - open - 1] = 0;
                return true;
            }
        }
        at = end + 1;
    }
    return false;
}

// The first frame of a configuration's first motion (its first "KEY start, end, speed" line), or -1.
int FirstMotionStart(const u_char *cfg, int size) {
    const char *text = reinterpret_cast<const char *>(cfg);

    for (int at = 0; at < size;) {
        int end = at;

        while (end < size && text[end] != '\n') {
            end++;
        }
        while (at < end && (text[at] == ' ' || text[at] == '\t')) {
            at++;
        }
        if (end - at > 4 && std::strncmp(text + at, "KEY", 3) == 0 && (text[at + 3] == ' ' || text[at + 3] == '\t')) {
            int start = 0, digits = 0;

            for (at += 3; at < end && (text[at] == ' ' || text[at] == '\t'); at++) {
            }
            for (; at < end && text[at] >= '0' && text[at] <= '9'; at++, digits++) {
                start = start * 10 + (text[at] - '0');
            }
            if (digits > 0) {
                return start;
            }
        }
        at = end + 1;
    }
    return -1;
}

// A frame's place keyed by a motion file at a motion frame (its translation channel's keys, blended between the two either side
// as the game does), or false. The file: channels of a 32-byte header (frame, target, kind, a spare word, key count, more
// follow) and 32-byte keys (the motion frame at 0, four floats at 16); kind 2 is a translation.
bool KeyedPlace(const u_char *mot, int size, int frame, int at_frame, V3 &out) {
    for (int at = 0; at + 32 <= size;) {
        const int channel = LittleInt(mot + at), kind = LittleInt(mot + at + 8), count = LittleInt(mot + at + 16), more = LittleInt(mot + at + 20);
        const int keys = at + 32;

        if (count < 0 || keys + count * 32 > size) {
            return false;
        }
        if (channel == frame && kind == 2 && count > 0) {
            int before = 0;

            for (int k = 0; k < count && LittleInt(mot + keys + k * 32) <= at_frame; k++) {
                before = k;
            }
            float a[3], b[3];
            const int t0 = LittleInt(mot + keys + before * 32);

            std::memcpy(a, mot + keys + before * 32 + 16, sizeof a);
            std::memcpy(b, a, sizeof b);
            float t = 0.0f;

            if (before + 1 < count && t0 < at_frame) {
                const int t1 = LittleInt(mot + keys + (before + 1) * 32);

                std::memcpy(b, mot + keys + (before + 1) * 32 + 16, sizeof b);
                t = t1 > t0 ? (float) (at_frame - t0) / (float) (t1 - t0) : 0.0f;
            }
            out = {{a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}};
            return true;
        }
        at = keys + count * 32;
        if (more == 0) {
            break;
        }
    }
    return false;
}

// Where a two-bone leg reaches for a point want away (most: its full length): as far, until the last kSoft of its length,
// which it eases into (t / (1 + t): no step in the knee's bend as the leg straightens, where a straight reach turns the knee
// fastest; Ruby's and Ungaga's knees snapped there). Never its full length. Sums and a division: every copy gets the same bits.
constexpr float kSoft = 0.025f;

float SoftReach(float want, float most) {
    const float start = most * (1.0f - kSoft), soft = most * kSoft - 0.01f;

    if (want <= start) {
        return want;
    }
    const float t = (want - start) / soft;

    return start + soft * t / (1.0f + t);
}

// The pack read through the game's own loader (so stripped data comes back as the disc's), into a buffer of this unit's own.
// Where a role's bone ends at rest: its tip frame; for a tip "-<frame>" (a bone with no end joint, as Ruby's hands), as far
// past the joint as that frame is before it (the bone points along its parent's line).
bool RestEnd(const Rig &rig, const Role *map, int role, V3 &end) {
    const char *tip = map[role].tip;
    const int   at = Find(rig, tip[0] == '-' ? tip + 1 : tip);

    if (at < 0) {
        return false;
    }
    const V3 joint = rig.rest_pos[rig.of[role]];

    end = tip[0] == '-' ? Add(joint, Sub(joint, rig.rest_pos[at])) : rig.rest_pos[at];
    return true;
}

// The rod's holding point in the right hand's own frame: the grip frame's rest place from the wrist; "~<frame>": the left hand's
// frame mirrored onto the right hand (Ruby: her right hand has none).
bool HoldOffset(const Rig &rig, const char *grip, V3 &out) {
    const int at = grip != nullptr ? Find(rig, grip[0] == '~' ? grip + 1 : grip) : -1;

    if (at < 0) {
        return false;
    }
    const int rhand = rig.of[kRightHand];
    V3        v = Sub(rig.rest_pos[at], rig.rest_pos[grip[0] == '~' ? rig.of[kLeftHand] : rhand]);

    if (grip[0] == '~') {
        v.v[0] = -v.v[0];
    }
    out = Apply(Inverse(rig.rest_rot[rhand]), v);
    return true;
}

// The left hand's holding point in the left hand's own frame: the frame's rest place from the wrist (coop-fishhold).
bool LeftHoldOffset(const Rig &rig, const char *grip, V3 &out) {
    const int at = grip != nullptr ? Find(rig, grip) : -1;

    if (at < 0) {
        return false;
    }
    const int lhand = rig.of[kLeftHand];

    out = Apply(Inverse(rig.rest_rot[lhand]), Sub(rig.rest_pos[at], rig.rest_pos[lhand]));
    return true;
}

// coop-gorofish: the torso's shape from the model's skin mesh (see kTorsoBands). False (no shape: nothing is kept out of it) when the
// model has no skin mesh or too little of one.
bool ReadTorso(Rig &rig, const u_char *mds, int mds_size, int first) {
    const int count = (int) rig.bones.size();
    int       skin = -1;

    for (int i = 0; i < count && skin < 0; i++) {
        skin = rig.bones[i].mesh && std::strcmp(rig.bones[i].name, "skin") == 0 ? i : -1;
    }
    const int mdt = skin >= 0 ? LittleInt(mds + first + skin * 112 + 40) : -1;

    if (mdt <= 0 || mdt + 20 > mds_size) {
        return false;
    }
    const int vertices = LittleInt(mds + mdt + 12), offset = LittleInt(mds + mdt + 16);

    if (vertices <= 0 || offset <= 0 || mdt + offset + 16 * vertices > mds_size) {
        return false;
    }
    // (the limbs: the arms', legs' and the head's bones and every bone under them; a frame's parent comes before it)
    std::vector<char> limb(count, 0);

    for (int role : {kRightArm, kLeftArm, kRightThigh, kLeftThigh, kHead}) {
        limb[rig.of[role]] = 1;
    }
    for (int i = 0; i < count; i++) {
        limb[i] = limb[i] || (rig.bones[i].parent >= 0 && limb[rig.bones[i].parent]);
    }
    const float wide = std::max(std::fabs(rig.rest_pos[rig.of[kRightArm]].v[0]), std::fabs(rig.rest_pos[rig.of[kLeftArm]].v[0])) * kTorsoWide;
    const V3    spine = rig.rest_pos[rig.of[kSpine]];
    const V3    hips = Sub(rig.rest_pos[rig.of[kHips]], spine), neck = Sub(rig.rest_pos[rig.of[kNeck]], spine);
    const M3   &skin_turn = rig.rest_rot[skin];
    const V3   &skin_at = rig.rest_pos[skin];
    std::vector<V3> pts;

    for (int k = 0; k < vertices; k++) {
        V3 local;

        std::memcpy(local.v, mds + mdt + offset + 16 * k, sizeof local.v);
        const V3 v = Add(Apply(skin_turn, local), skin_at);
        float    best = 1.0e30f;
        int      owner = -1;

        // (its nearest bone at rest: the segment from each frame to each of its children)
        for (int c = 0; c < count; c++) {
            const int p = rig.bones[c].parent;

            if (p < 0) {
                continue;
            }
            const V3    ab = Sub(rig.rest_pos[c], rig.rest_pos[p]);
            const float n = Dot(ab, ab);
            const float t = n == 0.0f ? 0.0f : std::max(0.0f, std::min(1.0f, Dot(Sub(v, rig.rest_pos[p]), ab) / n));
            const float off = Length(Sub(v, Add(rig.rest_pos[p], Scale(ab, t))));

            if (off < best) {
                best = off;
                owner = p;
            }
        }
        if (owner >= 0 && !limb[owner] && std::fabs(v.v[0]) <= wide) {
            pts.push_back(Sub(v, spine));
        }
    }
    if (pts.size() < 8 || neck.v[1] <= hips.v[1]) {
        return false;
    }
    rig.torso_low = hips.v[1];
    rig.torso_step = (neck.v[1] - hips.v[1]) / (kTorsoBands - 1);
    for (int b = 0; b < kTorsoBands; b++) {
        const float h = rig.torso_low + rig.torso_step * b, t = (float) b / (kTorsoBands - 1);
        const float cx = hips.v[0] + (neck.v[0] - hips.v[0]) * t, cz = hips.v[2] + (neck.v[2] - hips.v[2]) * t;
        bool        any = false;
        float       row[kTorsoSectors] = {};

        for (const V3 &p : pts) {
            any = any || std::fabs(p.v[1] - h) <= rig.torso_step;
        }
        for (const V3 &p : pts) {
            if (any && std::fabs(p.v[1] - h) > rig.torso_step) {
                continue;
            }
            const float x = p.v[0] - cx, z = p.v[2] - cz, r = std::sqrt(x * x + z * z);

            for (int k = 0; r > 0.0f && k < kTorsoSectors; k++) {
                if (x * kSector[k][0] + z * kSector[k][1] >= r * kSectorCos) {
                    row[k] = std::max(row[k], r);
                }
            }
        }
        const float most = *std::max_element(row, row + kTorsoSectors);
        float       mirrored[kTorsoSectors], filled[kTorsoSectors];

        for (int k = 0; k < kTorsoSectors; k++) {
            mirrored[k] = std::max(row[k], row[(kTorsoSectors / 2 - k + kTorsoSectors) % kTorsoSectors]);
        }
        for (int k = 0; k < kTorsoSectors; k++) {
            filled[k] = mirrored[k];
            if (mirrored[k] >= 0.5f * most) {
                continue;
            }
            int back = -1, ahead = -1;

            for (int d = 1; d < kTorsoSectors && back < 0; d++) {
                back = mirrored[(k - d + kTorsoSectors) % kTorsoSectors] >= 0.5f * most ? d : -1;
            }
            for (int d = 1; d < kTorsoSectors && ahead < 0; d++) {
                ahead = mirrored[(k + d) % kTorsoSectors] >= 0.5f * most ? d : -1;
            }
            if (back > 0 && ahead > 0) {
                const float from = mirrored[(k - back + kTorsoSectors) % kTorsoSectors], to = mirrored[(k + ahead) % kTorsoSectors];

                filled[k] = from + (to - from) * back / (float) (back + ahead);
            }
        }
        rig.torso_cx[b] = cx;
        rig.torso_cz[b] = cz;
        std::copy(filled, filled + kTorsoSectors, rig.torso_reach[b]);
    }
    return true;
}

bool ReadRig(Rig &rig, const char *path, const Role *map, bool hovers, const u_char **pack = nullptr, int *pack_size = nullptr) {
    COOP_LOCAL_FN(cache) static u_char *buffer = nullptr; // (kept for the run, as the bodies' pack buffers are)

    rig.read = true;
    if (buffer == nullptr) {
        buffer = new (std::align_val_t{64}) u_char[kPackBytes];
    }
    int size = 0;

    if (pack != nullptr) { // (the pack as read, till the next read: a door's motions)
        *pack = buffer;
        *pack_size = 0;
    }
    if (LoadFile(const_cast<char *>(path), buffer, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "coop-fishbody: cannot read %s\n", path);
        return false;
    }
    int           cfg_size = 0, mds_size = 0;
    char          model[64] = "";
    const u_char *cfg = Member(buffer, size, nullptr, &cfg_size);
    const u_char *mds = cfg != nullptr && CfgName(cfg, cfg_size, "MODEL", model, sizeof model) ? Member(buffer, size, model, &mds_size) : nullptr;

    if (mds == nullptr || mds_size < 16 || std::memcmp(mds, "MDS", 3) != 0) {
        std::fprintf(stderr, "coop-fishbody: %s: no model (%s)\n", path, model);
        return false;
    }
    const int count = LittleInt(mds + 8), first = LittleInt(mds + 12);

    if (count <= 0 || count > 512 || first < 16 || first + count * 112 > mds_size) {
        std::fprintf(stderr, "coop-fishbody: %s: %d frames do not fit its model\n", path, count);
        return false;
    }
    rig.bones.resize(count);
    rig.rest_rot.resize(count);
    rig.rest_pos.resize(count);
    for (int i = 0; i < count; i++) {
        const u_char *at = mds + first + i * 112;
        Bone         &bone = rig.bones[i];
        float         m[16];

        std::memcpy(bone.name, at + 8, 32);
        bone.name[31] = 0;
        bone.mesh = LittleInt(at + 40) != 0;
        bone.parent = LittleInt(at + 44);
        std::memcpy(m, at + 48, sizeof m);
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                bone.rot.m[r][c] = m[4 * c + r];
            }
            bone.pos.v[r] = m[12 + r];
        }
        if (bone.parent >= i) {
            std::fprintf(stderr, "coop-fishbody: %s: frame %d's parent %d comes after it\n", path, i, bone.parent);
            return false;
        }
        if (bone.parent < 0) {
            rig.rest_rot[i] = bone.rot;
            rig.rest_pos[i] = bone.pos;
        } else {
            rig.rest_rot[i] = Mul(rig.rest_rot[bone.parent], bone.rot);
            rig.rest_pos[i] = Add(rig.rest_pos[bone.parent], Apply(rig.rest_rot[bone.parent], bone.pos));
        }
    }
    for (int role = 0; role < kRoles; role++) {
        const int i = Find(rig, map[role].bone);

        if (i < 0) {
            std::fprintf(stderr, "coop-fishbody: %s has no frame %s (%s)\n", path, map[role].bone, map[role].role);
            return false;
        }
        rig.of[role] = i;
        rig.ref[role] = Ortho(rig.rest_rot[i]); // (a pure turn: a frame above may carry a scale)
        if (map[role].x != 0 || map[role].y != 0 || map[role].z != 0) {
            V3 end;

            if (!RestEnd(rig, map, role, end)) {
                std::fprintf(stderr, "coop-fishbody: %s has no frame %s (%s's tip)\n", path, map[role].tip, map[role].role);
                return false;
            }
            const V3 canon = {{(float) map[role].x, (float) map[role].y, (float) map[role].z}};

            rig.ref[role] = Mul(Between(Sub(end, rig.rest_pos[i]), canon), rig.ref[role]);
        }
    }
    // A member who hovers (Osmond): his centre as high over its rest as his own idle holds it (motion 0's first frame).
    if (hovers) {
        char          motion[64] = "";
        int           mot_size = 0;
        const u_char *mot = CfgName(cfg, cfg_size, "MOTION", motion, sizeof motion) ? Member(buffer, size, motion, &mot_size) : nullptr;
        const int     start = FirstMotionStart(cfg, cfg_size);
        V3            keyed;

        if (mot == nullptr || start < 0 || !KeyedPlace(mot, mot_size, rig.of[kCentre], start, keyed)) {
            std::fprintf(stderr, "coop-fishbody: %s: no idle centre to hover at (motion %s, first key %d)\n", path, motion, start);
            return false;
        }
        rig.hovers = true;
        rig.lift = keyed.v[1] - rig.bones[rig.of[kCentre]].pos.v[1];
    }
    if (pack_size != nullptr) {
        *pack_size = size;
    }
    rig.torso = map != kToan && ReadTorso(rig, mds, mds_size, first); // coop-gorofish (a member's own model)
    rig.leg = rig.rest_pos[rig.of[kRightThigh]].v[1] - rig.rest_pos[rig.of[kRightFoot]].v[1];
    rig.arm = Length(Sub(rig.rest_pos[rig.of[kRightFore]], rig.rest_pos[rig.of[kRightArm]])) +
              Length(Sub(rig.rest_pos[rig.of[kRightHand]], rig.rest_pos[rig.of[kRightFore]]));
    rig.ok = rig.leg > 0.0f && rig.arm > 0.0f;
    return rig.ok;
}

Rig g_toan;    // Toan's fishing model
COOP_LOCAL(g_toan, "this copy's fishing bodies' models and their solves (presentation)");
Rig g_rigs[6]; // each member's own model
COOP_LOCAL(g_rigs, "this copy's fishing bodies' models and their solves (presentation)");

const Rig *Source() {
    if (!g_toan.read) {
        if (ReadRig(g_toan, "chara/c01d_turi.chr", kToan, false)) {
            g_toan.grip = Find(g_toan, "weapon");
            g_toan.rod = Find(g_toan, "turizao");
            g_toan.shown[0] = g_toan.rod;
            g_toan.shown[1] = Find(g_toan, "maru_uki");
            g_toan.shown[2] = Find(g_toan, "turibari");
            g_toan.tip = Find(g_toan, "sao");
            g_toan.lgrip = Find(g_toan, LeftGripOf(0));
            g_toan.hook = Find(g_toan, "hari");
            g_toan.flt = Find(g_toan, "uki");
            g_toan.ok = g_toan.grip >= 0 && g_toan.rod >= 0 && g_toan.shown[1] >= 0 && g_toan.shown[2] >= 0 && g_toan.tip >= 0 && g_toan.lgrip >= 0 &&
                        g_toan.hook >= 0 && g_toan.flt >= 0;
            if (g_toan.ok) {
                // (at rest the rod lies on the hand's weapon point, its line through the palm: halfway from the wrist to the hand's end)
                const int end = Find(g_toan, kToan[kRightHand].tip);
                const V3  axis = Apply(g_toan.rest_rot[g_toan.rod], {{0.0f, 1.0f, 0.0f}});
                const V3  palm = Scale(Add(g_toan.rest_pos[g_toan.of[kRightHand]], g_toan.rest_pos[end]), 0.5f);

                g_toan.rod_in_grip = Mul(Transpose(g_toan.rest_rot[g_toan.grip]), g_toan.rest_rot[g_toan.rod]);
                g_toan.hold_along = Dot(Sub(palm, g_toan.rest_pos[g_toan.grip]), axis);
                g_toan.tip_pos = g_toan.bones[g_toan.tip].pos;
            }
        }
        std::fprintf(stderr, "coop-fishbody: Toan's fishing model read: %s, %d frames, leg %.2f, arm %.2f\n", g_toan.ok ? "ok" : "NOT as the map expects",
                     (int) g_toan.bones.size(), g_toan.leg, g_toan.arm);
    }
    return g_toan.ok ? &g_toan : nullptr;
}

const Rig *Target(int member) {
    const Role *map = BodyMap(member); // (Mapped says who fishes in their own body: never Toan)

    if (map == nullptr) {
        return nullptr;
    }
    Rig &rig = g_rigs[member];

    if (!rig.read) {
        CoopLoadMark("coop-fishbody: a member's model to read");
        if (ReadRig(rig, charaNameTbl[member], map, HoversOf(member))) {
            rig.ok = member == 0 || (HoldOffset(rig, GripOf(member), rig.hold_off) && LeftHoldOffset(rig, LeftGripOf(member), rig.left_off)); // (Toan's door needs no rod's hold)
        }
        std::fprintf(stderr, "coop-fishbody: member %d's model %s read: %s, %d frames, leg %.2f, arm %.2f, hold (%.3f %.3f %.3f), lift %.2f\n", member,
                     charaNameTbl[member], rig.ok ? "ok" : "NOT as the map expects", (int) rig.bones.size(), rig.leg, rig.arm, rig.hold_off.v[0],
                     rig.hold_off.v[1], rig.hold_off.v[2], rig.lift);
        CoopLoadMark("coop-fishbody: a member's model read");
    }
    return rig.ok ? &rig : nullptr;
}

// A model's frames as the game holds them: one array, in the model's order (MotionProc indexes it so). Null unless the model's
// frames carry the rig's names.
CFrameVu1 *Frames(CCharacter *chara, const Rig &rig) {
    if (chara == nullptr || chara->frame == nullptr) {
        return nullptr;
    }
    CFrameVu1 *frames = static_cast<CFrameVu1 *>(chara->frame);

    // (the first, a role bone and the last: a model of another make fails one of them)
    for (int i : {0, rig.of[kRightHand], (int) rig.bones.size() - 1}) {
        if (std::strncmp(frames[i].name, rig.bones[i].name, 31) != 0) {
            return nullptr;
        }
    }
    return frames;
}

// A frame's place in the world as (rotation with its axes' lengths taken out, position).
void World(CFrame &frame, M3 &rot, V3 &pos) {
    sceVu0FMATRIX m;

    frame.GetLWMatrix(m);
    for (int c = 0; c < 3; c++) {
        const float n = std::sqrt(m[c][0] * m[c][0] + m[c][1] * m[c][1] + m[c][2] * m[c][2]);

        for (int r = 0; r < 3; r++) {
            rot.m[r][c] = n > 0.0f ? m[c][r] / n : (r == c ? 1.0f : 0.0f);
        }
    }
    pos = {{m[3][0], m[3][1], m[3][2]}};
}

// The pose of a member's last Solve: every frame of its model, local to its parent, and in the model's space.
struct Solved {
    bool            on = false;
    std::vector<M3> rot, world_rot;
    std::vector<V3> pos, world_pos;
};
Solved g_solved[6];
COOP_LOCAL(g_solved, "this copy's fishing bodies' models and their solves (presentation)");

// coop-gorofish: the deepest of a forearm's elbow, middle and wrist inside the torso (negative: outside it by that much), the pose
// out's (the model's space); -9 when the model has no torso's shape.
float ForearmDepth(const Rig &d, const Solved &out, int fore) {
    if (!d.torso) {
        return -9.0f;
    }
    const int sp = d.of[kSpine];
    const M3  into = Mul(Ortho(d.rest_rot[sp]), Transpose(Ortho(out.world_rot[sp]))); // (posed, carried back to rest by the spine's turn)
    const V3  elbow = out.world_pos[d.of[fore]], wrist = out.world_pos[d.of[fore + 1]];
    const V3  points[3] = {elbow, Scale(Add(elbow, wrist), 0.5f), wrist};
    float     deepest = -9.0f;

    for (const V3 &q : points) {
        const V3 l = Apply(into, Sub(q, out.world_pos[sp]));
        float    f = (l.v[1] - d.torso_low) / d.torso_step, beyond = 0.0f;

        if (f < 0.0f) {
            beyond = -f * d.torso_step;
            f = 0.0f;
        } else if (f > kTorsoBands - 1) {
            beyond = (f - (kTorsoBands - 1)) * d.torso_step;
            f = (float) (kTorsoBands - 1);
        }
        const int   b = std::min((int) f, kTorsoBands - 2);
        const float t = f - b;
        const float dx = l.v[0] - (d.torso_cx[b] + (d.torso_cx[b + 1] - d.torso_cx[b]) * t);
        const float dz = l.v[2] - (d.torso_cz[b] + (d.torso_cz[b + 1] - d.torso_cz[b]) * t);
        const float r = std::sqrt(dx * dx + dz * dz);
        float       reach = 0.0f;

        if (r <= 1.0e-6f) {
            for (int k = 0; k < kTorsoSectors; k++) {
                reach += (d.torso_reach[b][k] + (d.torso_reach[b + 1][k] - d.torso_reach[b][k]) * t) / kTorsoSectors;
            }
        } else {
            const float ux = dx / r, uz = dz / r;
            const auto  facing = [&](int k) { return kSector[k][0] * ux + kSector[k][1] * uz; };
            int         k = 0;

            for (int i = 1; i < kTorsoSectors; i++) {
                k = facing(i) > facing(k) ? i : k;
            }
            const int   next = (k + 1) % kTorsoSectors, before = (k - 1 + kTorsoSectors) % kTorsoSectors;
            const int   k2 = facing(next) > facing(before) ? next : before;
            const float off = std::min(1.0f, std::fabs(kSector[k][0] * uz - kSector[k][1] * ux) / 0.382683f); // (toward k2: the sine's share)
            const auto  at = [&](int band) { return d.torso_reach[band][k] + (d.torso_reach[band][k2] - d.torso_reach[band][k]) * off; };

            reach = at(b) + (at(b + 1) - at(b)) * t;
        }
        deepest = std::max(deepest, reach - r - beyond);
    }
    return deepest;
}

// Limbs whose end is placed: their bones' turns in the model's space.
struct Placed {
    M3   turn[kRoles];
    bool on[kRoles] = {};
};

// Every bone of d's model posed as Toan's role bones are (rot, pos in his model's space; s his model, moved his centre's move from rest
// by d's leg): the fishing's and a door's. A pass over every bone.
void PoseBones(const Rig &s, const Rig &d, const M3 *rot, const V3 *pos, const V3 &moved, float leg_scale, Placed &held, Solved &out) {
    const int count = (int) d.bones.size();

    out.rot.resize(count);
    out.pos.resize(count);
    out.world_rot.resize(count);
    out.world_pos.resize(count);
    int role_of[512];

    std::fill(role_of, role_of + count, -1);
    for (int role = 1; role < kRoles; role++) {
        role_of[d.of[role]] = role;
    }
    for (int i = 0; i < count; i++) {
        const Bone &bone = d.bones[i];
        M3          r = bone.rot;
        V3          p = bone.pos;
        const bool  top = bone.parent < 0;

        if (i == d.of[kCentre]) {
            p = Add(p, moved);
        }
        if (const int role = role_of[i]; role >= 0 && !top) {
            // how far Toan's bone has turned from its reference, taken from this model's reference
            M3 want = Mul(Mul(rot[role], Transpose(s.ref[role])), d.ref[role]);

            if ((role == kRightThigh || role == kLeftThigh) && !d.hovers) {
                // The leg bent so its ankle stands where Toan's does: its rest place plus Toan's ankle's move from rest, by the leg's
                // length. A planted foot of Toan's then stays planted whatever the hips do (the plain turns let it drift 0.63 in the
                // hook-set's lunge: debug\tools\anim\check.py). The knee keeps the side it bends to.
                const int shin = role + 1, foot = role + 2;
                const V3  hip = Add(out.world_pos[bone.parent], Apply(out.world_rot[bone.parent], p));
                const M3  shin_want = Mul(Mul(rot[shin], Transpose(s.ref[shin])), d.ref[shin]);
                const V3  upper = d.bones[d.of[shin]].pos;
                const V3  lower = Apply(Inverse(d.rest_rot[d.of[shin]]), Sub(d.rest_pos[d.of[foot]], d.rest_pos[d.of[shin]]));
                const V3  knee0 = Add(hip, Apply(want, upper));
                const V3  ankle0 = Add(knee0, Apply(shin_want, lower));
                const V3  ankle = Add(d.rest_pos[d.of[foot]], Scale(Sub(pos[foot], s.rest_pos[s.of[foot]]), leg_scale));
                const float l1 = Length(upper), l2 = Length(lower);
                const V3    to = Sub(ankle, hip);
                const float reach = SoftReach(std::max(Length(to), std::fabs(l1 - l2) + 0.01f), l1 + l2);
                const V3    along = Unit(to);
                const float x = (l1 * l1 - l2 * l2 + reach * reach) / (2.0f * reach);
                const float y = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
                const V3    off = Sub(knee0, hip);
                const V3    bend = Sub(off, Scale(along, Dot(off, along)));

                if (Length(bend) >= 1.0e-4f) {
                    const V3 knee = Add(hip, Add(Scale(along, x), Scale(Unit(bend), y)));
                    const M3 first = Between(off, Sub(knee, hip));
                    const M3 second = Between(Apply(first, Sub(ankle0, knee0)), Sub(Add(hip, Scale(along, reach)), knee));

                    held.turn[role] = Mul(first, want);
                    held.turn[shin] = Mul(second, Mul(first, shin_want));
                    held.on[role] = held.on[shin] = true;
                }
            }
            if (held.on[role]) {
                want = held.turn[role];
            }
            r = Mul(Inverse(out.world_rot[bone.parent]), want); // (a frame above may carry a scale: its inverse, not its transpose)
        }
        out.rot[i] = r;
        out.pos[i] = p;
        out.world_rot[i] = top ? r : Mul(out.world_rot[bone.parent], r);
        out.world_pos[i] = top ? p : Add(out.world_pos[bone.parent], Apply(out.world_rot[bone.parent], p));
    }
}

// The arm role arm (its forearm and hand the next two roles) of the pose out bent so the hand's point in_hand (from the wrist) is at want,
// the elbow on the side the pose has it: two bones, the hand's turn kept. Out of the arm's reach, want slides along axis toward the
// shoulder as far as the reach needs. False when the elbow has no side. The bones again after it (PoseBones).
bool ReachArm(const Rig &d, const Solved &out, int arm, V3 want, const V3 &in_hand, const V3 &axis, Placed &held) {
    const V3    shoulder = out.world_pos[d.of[arm]], elbow0 = out.world_pos[d.of[arm + 1]], wrist0 = out.world_pos[d.of[arm + 2]];
    const float l1 = Length(Sub(elbow0, shoulder)), l2 = Length(Sub(wrist0, elbow0));
    const float most = (l1 + l2) * 0.97f;
    const auto reach_of = [&](float t) { return Length(Sub(Sub(Add(want, Scale(axis, t)), in_hand), shoulder)); };

    if (reach_of(0.0f) > most) {
        const float toward = Dot(Sub(Add(shoulder, in_hand), want), axis); // (along the rod to its point nearest the shoulder)
        float       lo = 0.0f, hi = 1.0f;

        if (reach_of(toward) >= most) {
            hi = 1.0f;
        } else {
            for (int step = 0; step < 20; step++) {
                const float mid = 0.5f * (lo + hi);

                (reach_of(toward * mid) > most ? lo : hi) = mid;
            }
        }
        want = Add(want, Scale(axis, toward * hi));
    }
    const V3    target = Sub(want, in_hand);
    const V3    to = Sub(target, shoulder);
    const float reach = SoftReach(std::max(Length(to), std::fabs(l1 - l2) + 0.01f), l1 + l2);
    const V3    along = Unit(to);
    const float x = (l1 * l1 - l2 * l2 + reach * reach) / (2.0f * reach);
    const float y = std::sqrt(std::max(0.0f, l1 * l1 - x * x));
    const V3    straight = Unit(Sub(wrist0, shoulder));
    const V3    off = Sub(elbow0, shoulder);
    V3          pole = Sub(off, Scale(straight, Dot(off, straight))); // (the side Toan's arm bends to)

    if (Length(pole) < 1.0e-3f) {
        pole = off;
    }
    const V3 bend = Sub(pole, Scale(along, Dot(pole, along)));

    if (Length(bend) >= 1.0e-4f) {
        const V3 elbow = Add(shoulder, Add(Scale(along, x), Scale(Unit(bend), y)));
        const M3 first = Between(off, Sub(elbow, shoulder));
        const M3 second = Between(Apply(first, Sub(wrist0, elbow0)), Sub(Add(shoulder, Scale(along, reach)), elbow));

        held.turn[arm] = Mul(first, out.world_rot[d.of[arm]]);
        held.turn[arm + 1] = Mul(second, Mul(first, out.world_rot[d.of[arm + 1]]));
        held.on[arm] = held.on[arm + 1] = true;
        return true;
    }
    return false;
}

} // namespace

bool Mapped(int member) {
    if (Mutated("fishbody_toan") || member < 0 || member >= 6 || MapOf(member) == nullptr) {
        return false;
    }
    return Source() != nullptr && Target(member) != nullptr;
}

const char *RightWrist(int member) {
    const Role *map = BodyMap(member);

    return map != nullptr ? map[kRightHand].bone : nullptr;
}

const char *Grip(int member) {
    return member >= 0 && member < 6 ? GripOf(member) : nullptr;
}

const char *LeftGrip(int member) {
    return member >= 0 && member < 6 ? LeftGripOf(member) : nullptr;
}

float HoldAlong() {
    const Rig *toan = Source();

    return toan != nullptr ? toan->hold_along : 0.0f;
}

bool HoldInHand(int member, float *out) {
    const Rig *rig = Mapped(member) ? Target(member) : nullptr;

    if (rig == nullptr) {
        return false;
    }
    std::memcpy(out, rig->hold_off.v, sizeof rig->hold_off.v);
    return true;
}

namespace {
void WalkParts(CFrame *frame, std::string &names, int &count) {
    // (CFrameVu1::DrawVu1's own rules: draw bit 1 off with 2 on skips the frame and all below it; a mesh draws while any bit is
    // on; bit 2 skips the children; a child with bit 4 is skipped by its parent)
    const short on = frame->attr.draw_on;

    if (!(on & 1) && (on & 2)) {
        return;
    }
    if (static_cast<CFrameVu1 *>(frame)->visual != nullptr && on != 0) {
        names += names.empty() ? "" : " ";
        names += frame->name;
        count++;
    }
    if (!(on & 2)) {
        for (CFrame *child = frame->child; child != nullptr; child = child->brother) {
            if (!(child->attr.draw_on & 4)) {
                WalkParts(child, names, count);
            }
        }
    }
}
} // namespace

int DrawnParts(CCharacter *chara, const char **names) {
    COOP_LOCAL_FN(log) static std::string list;
    int                count = 0;

    list.clear();
    if (chara != nullptr && chara->frame != nullptr) {
        WalkParts(chara->frame, list, count);
        // (CCharacter::Draw draws every cloth it wears after its frames, whatever their frames' bits)
        for (int i = 0; chara->cloth != nullptr && i < CHARA_CLOTH_MAX; i++) {
            if (chara->cloth[i] != nullptr) {
                list += list.empty() ? "" : " ";
                list += "cloth:";
                list += chara->cloth[i]->frame != nullptr ? chara->cloth[i]->frame->name : "?";
                count++;
            }
        }
    }
    *names = list.c_str();
    return count;
}

bool DrawnBox(CCharacter *fisher, int member, float *low, float *high) {
    const Rig *toan = Source();
    CFrameVu1 *frames = toan != nullptr ? Frames(fisher, *toan) : nullptr;

    if (frames == nullptr) {
        return false;
    }
    const bool own = Mapped(member) && Solve(fisher, member, nullptr, nullptr);
    M3         root_rot;
    V3         root_pos;

    World(frames[0], root_rot, root_pos);
    for (int i = 0; i < 3; i++) {
        low[i] = 1.0e9f;
        high[i] = -1.0e9f;
    }
    for (int role = 0; role < kRoles; role++) {
        M3 w;
        V3 p;

        if (own) {
            p = Add(root_pos, Apply(root_rot, g_solved[member].world_pos[Target(member)->of[role]]));
        } else {
            World(frames[toan->of[role]], w, p);
        }
        for (int i = 0; i < 3; i++) {
            low[i] = std::min(low[i], p.v[i]);
            high[i] = std::max(high[i], p.v[i]);
        }
    }
    return true;
}

// ---- coop-dooranim (Jep 12-03: "make sure every character has an animation to open the door ... and if not, map toans over to them like you
// did for the fishing animation"). Only Toan's town pack has door motions (3 push, 4 pull, 10 a double door); no other member's pack has
// one, nor the dungeon pack a player 2-6 wears as Toan. A door's pose is Toan's, sampled from the player's own disc data and put on the
// opener's body by the fishing's sums; debug\tools\anim\doorbody.py checks the same sums by numbers.
namespace {
constexpr const char *kDoorPack = "chara/c01d.chr";
constexpr int         kDoorHold = 12;                     // frames into each door motion where Toan's hand is on the door
constexpr float       kDoorFar = 4.0f, kDoorNear = 1.0f;  // his palm from there: the arm free past the first, all placed within the second

struct DoorKeys { // one frame's keys of one channel
    int                frame = 0, kind = 0; // (kind 0 a rotation, 2 a place)
    std::vector<int>   at;
    std::vector<float> value; // four a key
};
struct DoorClip {
    int   motion = 0, start = 0, end = 0;
    float speed = 0.0f;
};
struct DoorSource {
    Rig                   rig;
    std::vector<DoorKeys> keys;
    DoorClip              clips[3] = {{3}, {4}, {10}};
    bool                  ok = false;
};
DoorSource g_door;
COOP_LOCAL(g_door, "Toan's door motions as the player's disc has them, read once");

// The configuration's motion row (its "KEY start, end, speed" lines in order), or false.
bool MotionRow(const u_char *cfg, int size, DoorClip &clip) {
    const char *text = reinterpret_cast<const char *>(cfg);

    for (int at = 0, row = 0; at < size; at++) {
        char line[96];
        int  n = 0;

        for (; at < size && text[at] != '\n'; at++) {
            if (n < (int) sizeof line - 1) {
                line[n++] = text[at] == ',' || text[at] == '\t' ? ' ' : text[at];
            }
        }
        line[n] = 0;
        if (std::strncmp(line, "KEY ", 4) == 0 && row++ == clip.motion) {
            // (coop-detmath: the speed by atof, the exe's own: sscanf's %f is the C runtime's)
            int past = 0;
            if (std::sscanf(line + 4, "%d %d%n", &clip.start, &clip.end, &past) != 2) {
                return false;
            }
            clip.speed = (float) std::atof(line + 4 + past);
            return clip.end > clip.start && clip.speed > 0.0f;
        }
    }
    return false;
}

const DoorSource *Door() {
    if (g_door.rig.read) {
        return g_door.ok ? &g_door : nullptr;
    }
    const u_char *pack = nullptr;
    int           size = 0, cfg_size = 0, mot_size = 0;
    char          name[64] = "";
    const bool    read = ReadRig(g_door.rig, kDoorPack, kToan, false, &pack, &size);
    const u_char *cfg = read ? Member(pack, size, nullptr, &cfg_size) : nullptr;
    const u_char *mot = cfg != nullptr && CfgName(cfg, cfg_size, "MOTION", name, sizeof name) ? Member(pack, size, name, &mot_size) : nullptr;

    g_door.ok = mot != nullptr;
    for (DoorClip &clip : g_door.clips) {
        g_door.ok = g_door.ok && MotionRow(cfg, cfg_size, clip);
    }
    for (int at = 0; g_door.ok && at + 32 <= mot_size;) { // (the file's layout: KeyedPlace)
        DoorKeys  k;
        const int count = LittleInt(mot + at + 16), more = LittleInt(mot + at + 20), keys = at + 32;

        k.frame = LittleInt(mot + at);
        k.kind = LittleInt(mot + at + 8);
        if (count < 0 || keys + count * 32 > mot_size || k.frame < 0 || k.frame >= (int) g_door.rig.bones.size()) {
            g_door.ok = false;
            break;
        }
        for (int i = 0; i < count; i++) {
            float v[4];

            std::memcpy(v, mot + keys + i * 32 + 16, sizeof v);
            k.at.push_back(LittleInt(mot + keys + i * 32));
            k.value.insert(k.value.end(), v, v + 4);
        }
        if (count > 0 && (k.kind == 0 || k.kind == 2)) {
            g_door.keys.push_back(std::move(k));
        }
        at = keys + count * 32;
        if (more == 0) {
            break;
        }
    }
    std::fprintf(stderr, "coop-doorbody: Toan's door motions read: %s, %d channels\n", g_door.ok ? "ok" : "NOT as expected", (int) g_door.keys.size());
    CoopLoadMark("coop-doorbody: Toan's door motions read");
    return g_door.ok ? &g_door : nullptr;
}

const DoorClip *ClipOf(const DoorSource &door, int motion) {
    for (const DoorClip &clip : door.clips) {
        if (clip.motion == motion) {
            return &clip;
        }
    }
    return nullptr;
}

// Toan's role bones on a motion frame, against his model's first frame (root: where the motion keys it from the door's spot, 5.95 back).
void DoorToan(const DoorSource &door, float time, M3 *rot, V3 *pos, V3 &root) {
    const Rig      &s = door.rig;
    const int       count = (int) s.bones.size();
    std::vector<M3> local(count), world(count);
    std::vector<V3> place(count), at(count);

    for (int i = 0; i < count; i++) {
        local[i] = s.bones[i].rot;
        place[i] = s.bones[i].pos;
    }
    for (const DoorKeys &k : door.keys) {
        size_t before = 0;

        while (before + 1 < k.at.size() && (float) k.at[before + 1] <= time) {
            before++;
        }
        const float *a = &k.value[before * 4];
        float        v[4] = {a[0], a[1], a[2], a[3]};

        if (before + 1 < k.at.size() && (float) k.at[before] < time) {
            const float *b = a + 4;
            const float  t = (time - (float) k.at[before]) / (float) (k.at[before + 1] - k.at[before]);
            const float  side = k.kind == 0 && a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0.0f ? -1.0f : 1.0f;

            for (int i = 0; i < 4; i++) {
                v[i] = a[i] + (b[i] * side - a[i]) * t;
            }
        }
        if (k.kind == 2) {
            place[k.frame] = {{v[0], v[1], v[2]}};
            continue;
        }
        // (stored w, x, y, z, the inverse turn)
        const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
        const float w = v[0] / n, x = -v[1] / n, y = -v[2] / n, z = -v[3] / n;

        local[k.frame] = {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                           {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                           {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
    }
    for (int i = 0; i < count; i++) {
        const int up = s.bones[i].parent;

        world[i] = up < 0 ? local[i] : Mul(world[up], local[i]);
        at[i] = up < 0 ? place[i] : Add(at[up], Apply(world[up], place[i]));
    }
    root = at[0];
    for (int role = 0; role < kRoles; role++) {
        rot[role] = world[s.of[role]];
        pos[role] = Sub(at[s.of[role]], root);
    }
}

// The middle of the right hand, from the wrist, in the hand's own frame: halfway to its end (RestEnd).
V3 PalmInHand(const Rig &rig, const Role *map) {
    V3 end = rig.rest_pos[rig.of[kRightHand]];

    RestEnd(rig, map, kRightHand, end);
    return Apply(Inverse(rig.rest_rot[rig.of[kRightHand]]), Scale(Sub(end, rig.rest_pos[rig.of[kRightHand]]), 0.5f));
}

struct DoorStand { // a member at a kind of door, worked out once
    bool on = false;
    V3   stand = {}, grip = {};
};
DoorStand g_stand[6][3];
COOP_LOCAL(g_stand, "where a member's body stands at a door: a sum of the two models alone");
} // namespace

bool DoorClipOf(int motion, float *start, float *end, float *speed) {
    const DoorSource *door = motion == 3 || motion == 4 || motion == 10 ? Door() : nullptr;
    const DoorClip   *clip = door != nullptr ? ClipOf(*door, motion) : nullptr;

    if (clip == nullptr) {
        return false;
    }
    *start = (float) clip->start;
    *end = (float) clip->end;
    *speed = clip->speed;
    return true;
}

bool SolveDoor(int member, int motion, float time, float *stand_out, DoorNumbers *numbers) {
    const DoorSource *door = Door();
    const DoorClip   *clip = door != nullptr ? ClipOf(*door, motion) : nullptr;
    const Rig        *target = clip != nullptr ? Target(member) : nullptr;

    if (target == nullptr) {
        return false;
    }
    const Rig  &s = door->rig, &d = *target;
    const V3    s_palm = PalmInHand(s, kToan), d_palm = PalmInHand(d, BodyMap(member));
    const float leg_scale = d.leg / s.leg;
    Solved     &out = g_solved[member];
    M3          rot[kRoles];
    V3          pos[kRoles], root, moved;
    Placed      held;
    const auto  toan = [&](float at) { // (his palm from the door's spot)
        DoorToan(*door, at, rot, pos, root);
        moved = Scale(Sub(pos[kCentre], s.bones[s.of[kCentre]].pos), leg_scale);
        moved.v[1] += d.lift;
        return Add(Add(pos[kRightHand], Apply(rot[kRightHand], s_palm)), root);
    };
    const auto  palm = [&]() { return Apply(out.world_rot[d.of[kRightHand]], d_palm); };
    DoorStand  &at_door = g_stand[member][clip - door->clips];

    // Where they stand: their hand comes to the handle by their own arm's bend (a tall member nearer, his arm reaching down to it).
    if (!at_door.on) {
        at_door.on = true;
        at_door.grip = toan((float) (clip->start + kDoorHold));
        PoseBones(s, d, rot, pos, moved, leg_scale, held, out);
        held = {};
        const V3    shoulder = out.world_pos[d.of[kRightArm]];
        const V3    arm = Sub(Add(out.world_pos[d.of[kRightHand]], palm()), shoulder);
        const float flat = std::max(0.01f, std::sqrt(arm.v[0] * arm.v[0] + arm.v[2] * arm.v[2])), full = Dot(arm, arm);
        const float up = at_door.grip.v[1] - shoulder.v[1];
        const float k = std::sqrt(std::max(full - up * up, 0.16f * full)) / flat;

        at_door.stand = {{at_door.grip.v[0] - shoulder.v[0] - arm.v[0] * k, 0.0f, at_door.grip.v[2] - shoulder.v[2] - arm.v[2] * k}};
    }
    if (stand_out != nullptr) {
        std::memcpy(stand_out, at_door.stand.v, sizeof at_door.stand.v);
    }
    const V3    his = toan(time);
    const float near = time >= (float) (clip->start + kDoorHold) ? 1.0f : std::clamp((kDoorFar - Length(Sub(his, at_door.grip))) / (kDoorFar - kDoorNear), 0.0f, 1.0f);

    PoseBones(s, d, rot, pos, moved, leg_scale, held, out);
    out.on = true;
    if (near > 0.0f) { // (the hand on the door where Toan's is)
        const V3 in_hand = palm(), now = Add(out.world_pos[d.of[kRightHand]], in_hand);

        if (ReachArm(d, out, kRightArm, Add(now, Scale(Sub(Sub(his, at_door.stand), now), near)), in_hand, {{0.0f, 1.0f, 0.0f}}, held)) {
            PoseBones(s, d, rot, pos, moved, leg_scale, held, out);
        }
    }
    if (numbers != nullptr) {
        std::memcpy(numbers->palm, Add(Add(out.world_pos[d.of[kRightHand]], palm()), at_door.stand).v, sizeof numbers->palm);
        std::memcpy(numbers->toan, his.v, sizeof numbers->toan);
        std::memcpy(numbers->wrist, out.world_pos[d.of[kRightHand]].v, sizeof numbers->wrist);
        numbers->on_door = near;
    }
    return true;
}

namespace {
// Toan's role bones as his model (s) is posed now, against its first frame (root: where that stands in the world).
void ToanRoles(CFrameVu1 *frames, const Rig &s, M3 &root_rot, V3 &root_pos, M3 *rot, V3 *pos) {
    World(frames[0], root_rot, root_pos);
    const M3 into = Transpose(root_rot);

    for (int role = 0; role < kRoles; role++) {
        M3 w;
        V3 p;

        World(frames[s.of[role]], w, p);
        rot[role] = Mul(into, w);
        pos[role] = Apply(into, Sub(p, root_pos));
    }
}

// Toan's centre (in its parent's space) moved from where it rests: the member's (d) moves as far, by its leg's length.
V3 CentreMove(CFrameVu1 *frames, const Rig &s, const Rig &d, const M3 &into, const V3 &root_pos, const V3 &centre) {
    M3 w;
    V3 p;

    World(frames[s.bones[s.of[kCentre]].parent], w, p);
    w = Mul(into, w);
    p = Apply(into, Sub(p, root_pos));
    V3 moved = Scale(Sub(Apply(Transpose(w), Sub(centre, p)), s.bones[s.of[kCentre]].pos), d.leg / s.leg);
    moved.v[1] += d.lift; // (a member who hovers: as high as their own idle holds them)
    return moved;
}
} // namespace

bool SolveScene(CCharacter *toan, int member, float *at) {
    const DoorSource *door = member > 0 ? Door() : nullptr;
    const Rig        *target = door != nullptr ? Target(member) : nullptr;
    CFrameVu1        *frames = target != nullptr ? Frames(toan, door->rig) : nullptr;

    if (frames == nullptr) {
        return false;
    }
    const Rig &s = door->rig, &d = *target;
    M3         root_rot, rot[kRoles];
    V3         root_pos, pos[kRoles];
    Placed     held;

    ToanRoles(frames, s, root_rot, root_pos, rot, pos);
    PoseBones(s, d, rot, pos, CentreMove(frames, s, d, Transpose(root_rot), root_pos, pos[kCentre]), d.leg / s.leg, held, g_solved[member]);
    g_solved[member].on = true;
    std::memcpy(at, root_pos.v, sizeof root_pos.v);
    return true;
}

bool HoldsFishingModel(CCharacter *fisher) {
    const Rig *toan = Source();

    return toan != nullptr && Frames(fisher, *toan) != nullptr;
}

bool Solve(CCharacter *fisher, int member, Rod *rod_out, Numbers *numbers) {
    if (!Mapped(member)) {
        return false;
    }
    const Rig &s = *Source();
    const Rig &d = *Target(member);
    CFrameVu1 *frames = Frames(fisher, s);

    if (frames == nullptr) {
        return false;
    }
    // Toan's role bones in the model's space (against the model's first frame, which stands where the fisher does)
    M3 root_rot, rot[kRoles];
    V3 root_pos, pos[kRoles];

    ToanRoles(frames, s, root_rot, root_pos, rot, pos);
    const M3 into = Transpose(root_rot);
    M3 grip_rot;
    V3 grip_pos;

    World(frames[s.grip], grip_rot, grip_pos);
    grip_rot = Mul(into, grip_rot);
    grip_pos = Apply(into, Sub(grip_pos, root_pos));
    // Toan's centre in its parent's space, against where it rests: the member's moves as far, by its leg's length
    const float leg_scale = d.leg / s.leg, arm_scale = d.arm / s.arm;
    const V3    moved = CentreMove(frames, s, d, into, root_pos, pos[kCentre]);
    Solved   &out = g_solved[member];
    Placed     held;
    const auto pose_bones = [&]() { PoseBones(s, d, rot, pos, moved, leg_scale, held, out); }; // (coop-fishline: run again once the left arm is placed, below)

    pose_bones();
    out.on = true;
    // The rod hangs on the drawn body's right hand (Jep 11-16: "the fishing pole isn't in Xiao's hand and it doesn't move in
    // relation to her hand"; the first cut carried it beside Toan's hidden hand, moved by the wrists' difference): its line runs
    // through the hand's holding point and it turns with the hand, rigid in it as Toan's is in his weapon point; its origin as far
    // down its line from the hold as from Toan's palm.
    const V3 hand = out.world_pos[d.of[kRightHand]];
    const M3 turn = Mul(grip_rot, s.rod_in_grip);
    const V3 axis = Apply(turn, {{0.0f, 1.0f, 0.0f}});
    const V3 hold = Add(hand, Apply(out.world_rot[d.of[kRightHand]], d.hold_off));
    const V3 root = Sub(hold, Scale(axis, s.hold_along));
    // coop-fishline (Jep's v0.3 playtest 11-30, Ruby: "the string misaligned"): the motions key the rod's tip frame (sao) in the
    // rod's frame (226 keys: the rod bends, e.g. (-10.2 19.1 0) against its rest (0 26.4 0) as a fish pulls), and the drawn rod bends
    // with it: the tip where this frame's key has it, as the draw composes it (the rod's place given, the tip's local kept), not
    // where it rests (the line started up to 10 off the drawn tip). DC_COOP_MUTATE=fishline_rest_tip (twin): the rest place, as before.
    V3 tip_local = s.tip_pos;

    if (!Mutated("fishline_rest_tip")) {
        sceVu0FMATRIX rod_m, tip_m;

        frames[s.rod].GetLWMatrix(rod_m);
        frames[s.tip].GetLWMatrix(tip_m);
        const V3 off = {{tip_m[3][0] - rod_m[3][0], tip_m[3][1] - rod_m[3][1], tip_m[3][2] - rod_m[3][2]}};

        for (int c = 0; c < 3; c++) { // (each of the rod frame's axes, its length kept: the tip's local as the frame composes it)
            const V3    axis_c = {{rod_m[c][0], rod_m[c][1], rod_m[c][2]}};
            const float n = Dot(axis_c, axis_c);

            tip_local.v[c] = n > 0.0f ? Dot(off, axis_c) / n : s.tip_pos.v[c];
        }
    }
    const V3 tip = Add(root, Apply(turn, tip_local));

    // coop-fishline (Jep's v0.3 playtest 11-30, Ruby: "the left hand not aligned"): Toan's arm turns put another member's left hand
    // beside the rod (1.5 to 3.5 off it: their shoulders stand elsewhere against the rod in their right hand). Where Toan's left hand
    // holds the rod, near his right hand (his item point within kLeftNear of his weapon point: all of it, none past kLeftFar), the
    // left arm reaches (two bones, its elbow on the side Toan's bends it to) so the left hand's holding point is where his item point
    // is against his rod, on theirs (the same turn: theirs is his moved to their hand). Out of the arm's reach (Goro's short arms), the
    // place slides down the rod toward the shoulder as far as the reach needs. The hand keeps Toan's turn. Then every bone again.
    // DC_COOP_MUTATE=fishbody_left_free (twin): the left arm takes Toan's turns alone, as before.
    float left_holds = 1.0f; // (coop-gorofish: how much of the arm placed on the rod is taken)

    if (!Mutated("fishbody_left_free")) {
        M3 lw;
        V3 his_item;

        World(frames[s.lgrip], lw, his_item);
        his_item = Apply(into, Sub(his_item, root_pos));
        const float near = HeldOn(Length(Sub(his_item, grip_pos)));
        const int   wrist = d.of[kLeftHand];
        const M3    plain_arm = out.world_rot[d.of[kLeftArm]], plain_fore = out.world_rot[d.of[kLeftFore]]; // (Toan's turns)
        bool        reached = false;

        if (near > 0.0f) {
            const V3 wrist0 = out.world_pos[wrist];
            const V3 in_hand = Apply(out.world_rot[wrist], d.left_off); // (the holding point from the wrist, the hand's turn kept)
            const V3 now = Add(wrist0, in_hand);
            V3       want = Add(his_item, Sub(root, grip_pos));

            want = Add(now, Scale(Sub(want, now), near));
            reached = ReachArm(d, out, kLeftArm, want, in_hand, axis, held);
        }
        // coop-gorofish (see kSwing): the left arm kept out of the torso. DC_COOP_MUTATE=fishbody_arm_in_body (twin): placed on the rod
        // wherever Toan's hand holds it, through the torso, as before.
        if (d.torso && !Mutated("fishbody_arm_in_body")) {
            const M3   held_arm = held.turn[kLeftArm], held_fore = held.turn[kLeftFore];
            const auto clear = [&](const M3 &arm_turn, const M3 &fore_turn) {
                held.turn[kLeftArm] = arm_turn;
                held.turn[kLeftFore] = fore_turn;
                held.on[kLeftArm] = held.on[kLeftFore] = true;
                pose_bones();
                return std::min(1.0f, std::max(0.0f, (-ForearmDepth(d, out, kLeftFore) - kClearNone) / (kClear - kClearNone)));
            };
            const float own = clear(plain_arm, plain_fore);
            const float weight = reached ? clear(held_arm, held_fore) * near : 0.0f;
            const int   sp = d.of[kSpine];
            const M3    carry = Mul(Ortho(out.world_rot[sp]), Transpose(Ortho(d.rest_rot[sp]))); // (from rest, by the spine's turn)
            const M3    swing = Part(Mul(carry, Mul(kSwing, Transpose(carry))), 1.0f - own);
            M3          arm_turn = Mul(swing, plain_arm), fore_turn = Mul(swing, plain_fore);

            if (weight > 0.0f) {
                arm_turn = Mul(Part(Mul(held_arm, Transpose(arm_turn)), weight), arm_turn);
                fore_turn = Mul(Part(Mul(held_fore, Transpose(fore_turn)), weight), fore_turn);
            }
            left_holds = reached ? weight / near : 0.0f;
            held.turn[kLeftArm] = arm_turn;
            held.turn[kLeftFore] = fore_turn;
            held.on[kLeftArm] = held.on[kLeftFore] = true;
            pose_bones();
        } else if (reached) {
            pose_bones();
        }
    }
    const V3 at_left = out.world_pos[d.of[kLeftHand]];

    if (rod_out != nullptr) {
        Rod     &rod = *rod_out;
        M3       w;
        V3       keyed;
        const M3 turn_world = Mul(root_rot, turn);

        World(frames[s.tip], w, keyed); // (Toan's rod's tip as the motion keys it)
        std::memcpy(rod.root, Add(root_pos, Apply(root_rot, root)).v, sizeof rod.root);
        std::memcpy(rod.turn, turn_world.m, sizeof rod.turn);
        std::memcpy(rod.tip, Add(root_pos, Apply(root_rot, tip)).v, sizeof rod.tip);
        std::memcpy(rod.hold, Add(root_pos, Apply(root_rot, hold)).v, sizeof rod.hold);
        if (Mutated("fishbody_rod_toan")) {
            std::memcpy(rod.tip, keyed.v, sizeof rod.tip);
        }
        for (int i = 0; i < 3; i++) {
            rod.tip_step[i] = rod.tip[i] - keyed.v[i];
        }
        // coop-fishhold (Jep 11-20: "Xiao doesn't hold the fish in the right spot after a catch"): the motions key the float and
        // the hook in Toan's left hand at times (the float as he stands, 0.3 from his item point; the hook, the catch hanging on
        // it, as he lands it and holds it up, 0.3 to 1.8 from it), elsewhere on the line, 6 or more from it. Held, they move as
        // far as the drawn left hand's holding point is from his; on the line, as far as the rod's tip (the first cut moved them
        // by the tip alone: the catch hung up to 12-15 from the drawn hand). Both together, as the one held carries the other on its
        // short line; between 2 and 6 from his hand, part of each. DC_COOP_MUTATE=fishbody_hook_tip (twin): the tip's step alone.
        M3 lw;
        V3 his_left, hook, flt;

        World(frames[s.lgrip], lw, his_left);
        World(frames[s.hook], lw, hook);
        World(frames[s.flt], lw, flt);
        const V3    left = Add(root_pos, Apply(root_rot, Add(at_left, Apply(out.world_rot[d.of[kLeftHand]], d.left_off))));
        const float held = std::max(HeldBy(Length(Sub(hook, his_left))), HeldBy(Length(Sub(flt, his_left))));
        const float by_hand = Mutated("fishbody_hook_tip") ? 0.0f : held;

        std::memcpy(rod.left_hold, left.v, sizeof rod.left_hold);
        for (int i = 0; i < 3; i++) {
            rod.hand_step[i] = left.v[i] - his_left.v[i];
            rod.prop_step[i] = rod.tip_step[i] + (rod.hand_step[i] - rod.tip_step[i]) * by_hand;
        }
        rod.held = held;
        rod.hook_off = Length(Sub(hook, his_left));
    }

    if (numbers != nullptr) {
        Numbers &n = *numbers;
        auto     at = [&](int role) { return out.world_pos[d.of[role]]; };
        // (the palms: halfway from the wrist to the hand's end; a hand with no end joint (Ruby's) points along its forearm)
        const int   s_tip = Find(s, kToan[kRightHand].tip);
        const char *d_name = MapOf(member)[kRightHand].tip;
        const int   d_tip = Find(d, d_name[0] == '-' ? d_name + 1 : d_name);
        const V3    d_end = d_name[0] == '-' ? Add(hand, Sub(hand, out.world_pos[d_tip])) : out.world_pos[d_tip];
        M3          w;
        V3          s_end;

        World(frames[s_tip], w, s_end);
        s_end = Apply(into, Sub(s_end, root_pos));
        std::memcpy(n.hand, hand.v, sizeof n.hand);
        std::memcpy(n.left, at(kLeftHand).v, sizeof n.left);
        std::memcpy(n.hold, hold.v, sizeof n.hold);
        std::memcpy(n.tip, tip.v, sizeof n.tip);
        std::memcpy(n.hand_world, Add(root_pos, Apply(root_rot, hand)).v, sizeof n.hand_world);
        n.palm_toan = OffLine(Scale(Add(pos[kRightHand], s_end), 0.5f), grip_pos, axis);
        n.palm = OffLine(Scale(Add(hand, d_end), 0.5f), root, axis);
        n.left_rod_toan = OffLine(pos[kLeftHand], grip_pos, axis);
        n.left_rod = OffLine(at(kLeftHand), root, axis);
        {
            M3 lw;
            V3 his_item;

            World(frames[s.lgrip], lw, his_item);
            his_item = Apply(into, Sub(his_item, root_pos));
            n.left_hold = OffLine(Add(at(kLeftHand), Apply(out.world_rot[d.of[kLeftHand]], d.left_off)), root, axis);
            n.left_hold_toan = OffLine(his_item, grip_pos, axis);
            n.left_held = HeldOn(Length(Sub(his_item, grip_pos)));
        }
        n.floor = 1.0e9f;
        for (int side = 0; side < 2; side++) {
            const int foot = side == 0 ? kRightFoot : kLeftFoot, toe = side == 0 ? kRightToe : kLeftToe;
            const V3  his = Sub(pos[foot], s.rest_pos[s.of[foot]]), theirs = Sub(at(foot), d.rest_pos[d.of[foot]]);

            n.ankle_rise[side] = theirs.v[1] - his.v[1] * leg_scale;
            n.ankle_slide[side] = std::hypot(theirs.v[0] - his.v[0] * leg_scale, theirs.v[2] - his.v[2] * leg_scale);
            n.floor = std::min({n.floor, theirs.v[1], at(toe).v[1] - d.rest_pos[d.of[toe]].v[1]});
        }
        const int joints[4][3] = {{kRightArm, kRightFore, kRightHand}, {kLeftArm, kLeftFore, kLeftHand}, {kRightThigh, kRightShin, kRightFoot}, {kLeftThigh, kLeftShin, kLeftFoot}};

        for (int j = 0; j < 4; j++) {
            n.bend_toan[j] = Angle(Sub(pos[joints[j][1]], pos[joints[j][0]]), Sub(pos[joints[j][2]], pos[joints[j][1]]));
            n.bend[j] = Angle(Sub(at(joints[j][1]), at(joints[j][0])), Sub(at(joints[j][2]), at(joints[j][1])));
        }
        n.arm_scale = arm_scale;
        n.leg_scale = leg_scale;
        n.left_in = ForearmDepth(d, out, kLeftFore);
        n.right_in = ForearmDepth(d, out, kRightFore);
        n.left_holds = left_holds;
    }
    return true;
}

namespace {
// A frame's own transform, kept while a pose stands in for it.
struct Kept {
    CFrame       *frame;
    sceVu0FMATRIX local;
    sceVu0FVECTOR scale, position, rotation;
    int           no_rotation, rot_type, srt;
};
struct KeptBody {
    CCharacter       *body = nullptr;
    std::vector<Kept> frames;
};
KeptBody g_kept[kMaxPlayers];
COOP_LOCAL(g_kept, "this copy's fishing bodies' models and their solves (presentation)");

void Keep(KeptBody &kept, CFrame *frame) {
    Kept k;

    k.frame = frame;
    sceVu0CopyMatrix(k.local, frame->local);
    sceVu0CopyVector(k.scale, frame->scale);
    sceVu0CopyVector(k.position, frame->position);
    sceVu0CopyVector(k.rotation, frame->rotation);
    k.no_rotation = frame->no_rotation;
    k.rot_type = frame->rot_type;
    k.srt = frame->srt;
    kept.frames.push_back(k);
}

// The frames' own transforms put back.
void PutBack(std::vector<Kept> &frames) {
    for (Kept &k : frames) {
        sceVu0CopyMatrix(k.frame->local, k.local);
        sceVu0CopyVector(k.frame->scale, k.scale);
        sceVu0CopyVector(k.frame->position, k.position);
        sceVu0CopyVector(k.frame->rotation, k.rotation);
        k.frame->no_rotation = k.no_rotation;
        k.frame->rot_type = k.rot_type;
        k.frame->srt = k.srt;
        k.frame->world_valid = false;
    }
    frames.clear();
}

// The frame's local transform is m and nothing else (no scale, rotation or position parts on top).
void Put(CFrame *frame, sceVu0FMATRIX m) {
    frame->srt = 0;
    frame->SetTransMatrix(m);
}
} // namespace

bool Pose(CCharacter *body, int member) {
    const Rig *rig = member >= 0 && member < 6 ? Target(member) : nullptr;
    Solved    &pose = g_solved[member >= 0 && member < 6 ? member : 0];
    CFrameVu1 *frames = rig != nullptr ? Frames(body, *rig) : nullptr;

    if (frames == nullptr || !pose.on || member < 0 || member >= 6) {
        return false;
    }
    KeptBody *kept = nullptr;

    for (KeptBody &k : g_kept) {
        if (k.body == body) {
            return true; // (posed already: PoseEnd first)
        }
        kept = kept == nullptr && k.body == nullptr ? &k : kept;
    }
    if (kept == nullptr) {
        return false;
    }
    kept->body = body;
    kept->frames.clear();
    const int count = (int) rig->bones.size();

    // The first frame stands where the character does (its own place and turn, on top of its local transform): its local
    // transform its rest, as the solve has it. coop-fishing3: Ungaga's own motions key a small turn on it, which turned his
    // whole drawn body off the pose (his drawn wrist 0.036 off, the rod's hold 0.084 off his drawn hand); the others' are not keyed.
    // DC_COOP_MUTATE=fishbody_root_motion (twin): the first frame left as the body's motion has it.
    if (!Mutated("fishbody_root_motion")) {
        Keep(*kept, &frames[0]);
        for (int c = 0; c < 3; c++) {
            for (int r = 0; r < 3; r++) {
                frames[0].local[c][r] = pose.rot[0].m[r][c];
            }
            frames[0].local[3][c] = pose.pos[0].v[c];
        }
        frames[0].world_valid = false;
    }
    // Every frame below the first: the solved place, a frame with no role its rest.
    for (int i = 1; i < count; i++) {
        if (rig->bones[i].parent < 0) {
            continue;
        }
        sceVu0FMATRIX m;

        Keep(*kept, &frames[i]);

        sceVu0UnitMatrix(m);
        for (int c = 0; c < 3; c++) {
            for (int r = 0; r < 3; r++) {
                m[c][r] = pose.rot[i].m[r][c];
            }
            m[3][c] = pose.pos[i].v[c];
        }
        Put(&frames[i], m);
    }
    // The skin is bent in the motion's step from the frames (MotionProc2, the frame table's pass): again, from the posed frames.
    if (body->motion_no < 0) {
        body->SetMotion(0, 0);
    }
    int             index = -1;
    tagMOTION_TYPE *motion = body->GetMotionParam(body->motion_no, &index, nullptr, nullptr, nullptr);

    if (motion != nullptr) {
        for (Mot_List *list = motion->proc_list2; list != nullptr;) {
            list = MotionProc2(body->frame, motion, motion->frame_info, list);
        }
    }
    // Its shadow's own skeleton, by name: the role bones' turns and the centre's place (the rest of it stays as its motion left it).
    if (body->shadow_frame != nullptr) {
        const Role *map = BodyMap(member);

        for (int role = 0; role < kRoles; role++) {
            CFrame *frame = body->shadow_frame->SearchFrame(const_cast<char *>(map[role].bone));
            const int i = rig->of[role];

            if (frame == nullptr || frame == body->shadow_frame) {
                continue;
            }
            sceVu0FMATRIX m;

            Keep(*kept, frame);
            sceVu0UnitMatrix(m);
            for (int c = 0; c < 3; c++) {
                for (int r = 0; r < 3; r++) {
                    m[c][r] = pose.rot[i].m[r][c];
                }
                m[3][c] = pose.pos[i].v[c];
            }
            Put(frame, m);
        }
        if (tagMOTION_TYPE *shadow = body->shadow_motion[0]; shadow != nullptr) {
            for (Mot_List *list = shadow->proc_list2; list != nullptr;) {
                list = MotionProc2(body->shadow_frame, shadow, shadow->frame_info, list);
            }
        }
    }
    return true;
}

void PoseEnd(CCharacter *body) {
    for (KeptBody &kept : g_kept) {
        if (kept.body != body) {
            continue;
        }
        PutBack(kept.frames);
        kept.body = nullptr;
    }
}

namespace {
// What PropsOnlyBegin changed, to put back: per fisher (six at most at once).
struct Hidden {
    CCharacter       *fisher = nullptr;
    short             draw_on[512];
    short             shadow_draw_on = 0;
    CCloth           *cloth[CHARA_CLOTH_MAX] = {};
    std::vector<Kept> frames; // the rod's, the float's and the hook's own transforms
};
Hidden g_hidden[kMaxPlayers];
COOP_LOCAL(g_hidden, "this copy's fishing bodies' models and their solves (presentation)");

Hidden *HiddenFor(CCharacter *fisher, bool make) {
    for (Hidden &h : g_hidden) {
        if (h.fisher == fisher) {
            return &h;
        }
    }
    for (Hidden &h : g_hidden) {
        if (make && h.fisher == nullptr) {
            return &h;
        }
    }
    return nullptr;
}

// a * b, [column][row] as the frames keep them.
void Mul4(sceVu0FMATRIX out, const sceVu0FMATRIX a, const sceVu0FMATRIX b) {
    sceVu0FMATRIX m;

    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            m[c][r] = a[0][r] * b[c][0] + a[1][r] * b[c][1] + a[2][r] * b[c][2] + a[3][r] * b[c][3];
        }
    }
    std::memcpy(out, m, sizeof m);
}

// frame stands at world (a world matrix) for the draw: its local transform against its parent's place, its own kept.
void PlaceInWorld(std::vector<Kept> &kept, CFrame *frame, sceVu0FMATRIX world) {
    sceVu0FMATRIX parent, inverse, local;

    if (frame->parent == nullptr) {
        return;
    }
    frame->parent->GetLWMatrix(parent);
    sceVu0InversMatrix(inverse, parent);
    Mul4(local, inverse, world);
    KeptBody one;

    Keep(one, frame);
    kept.push_back(one.frames[0]);
    Put(frame, local);
}
} // namespace

static std::vector<Kept> g_scene_props;
COOP_LOCAL(g_scene_props, "Toan's bones' own transforms while this copy draws a scene's props (presentation)");

bool ScenePropsBegin(CCharacter *toan, CCharacter *body, int member, float *between) {
    const DoorSource *door = member > 0 ? Door() : nullptr;
    const Rig        *d = door != nullptr ? Target(member) : nullptr;
    CFrameVu1        *from = d != nullptr ? Frames(toan, door->rig) : nullptr, *to = d != nullptr ? Frames(body, *d) : nullptr;

    if (from == nullptr || to == nullptr || !g_scene_props.empty()) {
        return false;
    }
    float hands = 0.0f;
    struct Moved {
        int           frame;
        sceVu0FMATRIX world;
    };
    std::vector<Moved> moved;
    const auto         move = [&](int frame, int bone, const V3 &in_bone) {
        if (frame < 0) {
            return;
        }
        Moved m;
        M3    turn;
        V3    at;

        m.frame = frame;
        from[frame].GetLWMatrix(m.world);
        World(to[bone], turn, at);
        at = Add(at, Apply(turn, in_bone));
        if (bone == d->of[kRightHand] || bone == d->of[kLeftHand]) { // (the wrist and the holding point of each)
            hands += 0.25f * (at.v[1] - m.world[3][1]);
        }
        std::memcpy(m.world[3], at.v, sizeof at.v);
        moved.push_back(m);
    };

    for (int role = 1; role < kRoles; role++) {
        move(door->rig.of[role], d->of[role], {{0.0f, 0.0f, 0.0f}});
    }
    move(Find(door->rig, "weapon"), d->of[kRightHand], d->hold_off);
    move(Find(door->rig, "item"), d->of[kLeftHand], d->left_off);
    // (the model's order: a bone before what hangs under it)
    std::sort(moved.begin(), moved.end(), [](const Moved &a, const Moved &b) { return a.frame < b.frame; });
    for (Moved &m : moved) {
        PlaceInWorld(g_scene_props, &from[m.frame], m.world);
    }
    M3 turn;
    V3 feet;

    World(from[0], turn, feet);
    // (a body as much thicker as its shoulders are wider: what is at its chest stands that much further ahead)
    const auto wide = [](const Rig &rig) { return 0.5f * std::fabs(rig.rest_pos[rig.of[kLeftArm]].v[0] - rig.rest_pos[rig.of[kRightArm]].v[0]); };
    const V3   ahead = Apply(turn, {{0.0f, 0.0f, std::max(0.0f, wide(*d) - wide(door->rig))}});

    for (int c = 0; c < 3; c++) {
        between[c] = ahead.v[c] + (c == 1 ? hands : 0.0f);
    }
    return true;
}

void ScenePropsEnd() {
    PutBack(g_scene_props);
}

void PropsOnlyBegin(CCharacter *fisher, const Rod &rod) {
    const Rig *toan = Source();
    CFrameVu1 *frames = toan != nullptr ? Frames(fisher, *toan) : nullptr;
    Hidden    *h = frames != nullptr ? HiddenFor(fisher, true) : nullptr;

    if (h == nullptr || h->fisher == fisher) {
        return; // (not the fishing model, or begun already)
    }
    const int count = (int) toan->bones.size();

    h->fisher = fisher;
    h->frames.clear();
    for (int i = 0; i < count; i++) {
        h->draw_on[i] = frames[i].attr.draw_on;
        // (a prop and what hangs under it stay; every other mesh of the model is Toan's body)
        bool prop = false;

        for (int up = i; up >= 0; up = toan->bones[up].parent) {
            prop = prop || up == toan->shown[0] || up == toan->shown[1] || up == toan->shown[2];
        }
        if (toan->bones[i].mesh && !prop) {
            frames[i].attr.draw_on = 0;
        }
    }
    // His cloth (Jep 11-16: "Toan's shawl is also showing over Xiao's model"): the turban and the poncho are cloth, which
    // CCharacter::Draw draws after the frames whatever the frames' draw bits say; out of the character for the draw.
    for (int i = 0; i < CHARA_CLOTH_MAX; i++) {
        h->cloth[i] = fisher->cloth != nullptr ? fisher->cloth[i] : nullptr;
        if (fisher->cloth != nullptr && !Mutated("fishbody_shawl_left")) {
            fisher->cloth[i] = nullptr;
        }
    }
    if (fisher->shadow_frame != nullptr) {
        h->shadow_draw_on = fisher->shadow_frame->attr.draw_on;
        fisher->shadow_frame->attr.draw_on = 2; // (the whole shadow model left out)
    }
    if (Mutated("fishbody_rod_toan")) {
        return; // (the twin: the rod where Toan's hidden hand holds it)
    }
    // The rod in the member's hand; the float and the hook as far from where the motion keys them as the line's step has them.
    sceVu0FMATRIX world;

    sceVu0UnitMatrix(world);
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            world[c][r] = rod.turn[r][c];
        }
        world[3][c] = rod.root[c];
    }
    PlaceInWorld(h->frames, &frames[toan->shown[0]], world);
    for (int prop = 1; prop < 3; prop++) {
        frames[toan->shown[prop]].GetLWMatrix(world);
        for (int c = 0; c < 3; c++) {
            world[3][c] += rod.prop_step[c];
        }
        PlaceInWorld(h->frames, &frames[toan->shown[prop]], world);
    }
}

void PropsOnlyEnd(CCharacter *fisher) {
    Hidden *h = HiddenFor(fisher, false);

    if (h == nullptr) {
        return;
    }
    h->fisher = nullptr;
    const Rig *toan = Source();
    CFrameVu1 *frames = toan != nullptr ? Frames(fisher, *toan) : nullptr;

    if (frames == nullptr) {
        h->frames.clear();
        return; // (another model loaded into the body meanwhile: nothing of the old one to put back)
    }
    const int count = (int) toan->bones.size();

    for (int i = 0; i < count; i++) {
        frames[i].attr.draw_on = h->draw_on[i];
    }
    for (int i = 0; fisher->cloth != nullptr && i < CHARA_CLOTH_MAX; i++) {
        fisher->cloth[i] = h->cloth[i];
    }
    if (fisher->shadow_frame != nullptr) {
        fisher->shadow_frame->attr.draw_on = h->shadow_draw_on;
    }
    for (Kept &k : h->frames) {
        sceVu0CopyMatrix(k.frame->local, k.local);
        sceVu0CopyVector(k.frame->scale, k.scale);
        sceVu0CopyVector(k.frame->position, k.position);
        sceVu0CopyVector(k.frame->rotation, k.rotation);
        k.frame->no_rotation = k.no_rotation;
        k.frame->rot_type = k.rot_type;
        k.frame->srt = k.srt;
        k.frame->world_valid = false;
    }
    h->frames.clear();
    // Every frame's world matrix made again from where the model stands, so nothing of the draw is left in the frames.
    for (int i = 0; i < count; i++) {
        sceVu0FMATRIX m;

        frames[i].GetLWMatrix(m);
    }
}

} // namespace coop::fishbody
