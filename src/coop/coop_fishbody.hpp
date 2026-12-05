#pragma once

#include "coop/game_ns.hpp"

namespace dc::game {
class CCharacter;
} // namespace dc::game

// coop-xiaofish (Jep 11-16: each player fishes as their own character): retail has one fishing model, Toan's (c01d_turi), with the
// only fishing motions. A fisher who plays another member keeps that model for the game's fishing (its motions, its rod, float and
// hook, everything retail's code reads), but what is drawn is their own member's body in Toan's pose, the rod in its right hand.
// Nothing is made ahead or kept in the repo: the pose is worked out in the game from the player's own disc data, bone by bone
// through a bone map (coop_fishbody.cpp; the same sums as debug\tools\anim\fishbody.py, which checks them by numbers).
namespace coop::fishbody {

// The member has a bone map (Xiao, Goro, Ruby, Ungaga, Osmond: every member but Toan) and its model and Toan's fishing model read as the map expects.
// DC_COOP_MUTATE=fishbody_toan (twin): no member has one, every fisher is drawn as Toan, as before.
bool Mapped(int member);

// The member's right wrist's frame name in its own model (the rows hold the drawn body's to the pose).
const char *RightWrist(int member);

// fisher holds the fishing model (retail's _LOAD_MAIN_CHARA of c01d_turi, or the co-op's load into a walker's body).
bool HoldsFishingModel(dc::game::CCharacter *fisher);

// One frame's numbers, in the model's units (Toan stands 16.5 tall) and degrees; what the rows read.
struct Numbers {
    float hand[3];          // the member's right wrist, in the model's space
    float left[3];          // and its left wrist
    float hold[3];          // the right hand's holding point (the rod runs through it), in the model's space
    float tip[3];           // the rod's tip, in the model's space
    float hand_world[3];    // the right wrist in the world (what a draw's frames are held to)
    float palm, palm_toan;  // the right palm to the rod's line, theirs and Toan's
    float left_rod, left_rod_toan; // the left wrist to the rod's line
    float left_hold, left_hold_toan, left_held; // coop-fishline: the left hand's holding point to the rod's line, Toan's item point to his; how much his left hand holds the rod (HeldOn)
    float ankle_rise[2];    // each ankle's height against Toan's scaled (right, left)
    float ankle_slide[2];   // and its drift across the ground against Toan's scaled
    float floor;            // the lowest foot joint against where it rests (negative: into the ground)
    float bend[4], bend_toan[4]; // right elbow, left elbow, right knee, left knee
    float arm_scale, leg_scale;
    float left_in, right_in; // coop-gorofish: how deep each forearm's line goes inside the torso (negative: outside it); -9: no torso read
    float left_holds;        // and how much the left arm placed on the rod is taken (0: let go, out of the torso)
};

// Where the rod is while the member holds it, in the world. It hangs on the drawn body's right hand: its line runs through the
// hand's holding point (the member's grip frame, in its palm) and it turns with that hand, as Toan's rod turns with his.
struct Rod {
    float root[3];     // the rod's own origin (its butt end)
    float turn[3][3];  // its turn, [row][column]
    float tip[3];      // its tip (where the fishing line starts)
    float tip_step[3]; // from Toan's rod's tip to this one (the float and the hook hang as far from it)
    float hold[3];     // the holding point in the hand
    // coop-fishhold: the float and the hook move as far as what holds them: the drawn left hand where Toan's left hand holds them
    // (the float as he stands, the hook with the catch on it as he holds it up), the rod's tip where they hang on the line.
    float left_hold[3]; // the drawn left hand's holding point (its item or weapon frame), in the world
    float hand_step[3]; // from Toan's left hand's item point to it
    float prop_step[3]; // the float's and the hook's step: tip_step, hand_step, or part of each (held)
    float held;         // how much they are held in the hand: 1 within 2 of Toan's, 0 past 6
    float hook_off;     // the hook as the motion keys it from Toan's left hand's item point (retail's own offset)
};

// Works the member's pose out from the fisher's (the fishing model's) pose now, and where the rod is in its hand (rod may be
// null). False when the member has no map or the model is not the fishing model. numbers may be null. A pure sum of the fishing
// model's frames and the two models' rest poses: every copy gets the same answer on the same tick, whether or not it draws the
// body. DC_COOP_MUTATE=fishbody_rod_toan (twin): the rod stays where Toan's hidden hand holds it. DC_COOP_MUTATE=fishbody_hook_tip
// (twin): the float and the hook move by the rod tip's step alone, also where Toan's left hand holds them.
bool Solve(dc::game::CCharacter *fisher, int member, Rod *rod, Numbers *numbers);

// The frame in the member's right hand that holds the rod ("~<frame>": the left hand's frame mirrored onto the right hand, as
// Ruby's, whose right hand has none), and how far up the rod's line from its origin the hold is.
const char *Grip(int member);

// The frame in the member's left hand that holds what Toan's left hand holds (the float, the hook with a catch): coop-fishhold.
const char *LeftGrip(int member);

// The holding point in the member's right wrist's own frame (unit axes), whatever its grip is made of.
bool HoldInHand(int member, float *out);
float       HoldAlong();

// Every part a draw of chara draws now, by the engine's own rules (a frame with a mesh whose draw bits are on and no parent
// skipping it; every cloth the character wears), names apart by spaces; returns how many.
int DrawnParts(dc::game::CCharacter *chara, const char **names);

// The box round the joints of the body a fisher is drawn as (the member's solved pose, or Toan's own when the member has no
// map), in the world.
bool DrawnBox(dc::game::CCharacter *fisher, int member, float *low, float *high);

// Puts the pose of the last Solve of that member onto body (the member's own model, loaded by the caller) and bends its skin and
// its shadow's; PoseEnd gives the body's frames their own transforms back (its walk's). For a draw: Pose, draw, PoseEnd.
bool Pose(dc::game::CCharacter *body, int member);
void PoseEnd(dc::game::CCharacter *body);

// coop-dooranim: Toan's door motions (his town pack's 3 push, 4 pull, 10 a double door) on any member's body, Toan's own dungeon body
// too. DoorClipOf: the motion's frames and how many it plays a tick (false: no door motion). SolveDoor: the pose on a motion frame, for
// Pose; stand (x, y, z in the model's space): where the body stands from the door's own spot, the same through the motion.
struct DoorNumbers {
    float palm[3], toan[3]; // the right palm and Toan's, from the door's spot, in the model's space
    float wrist[3];         // the right wrist in the model's space
    float on_door;          // how much the hand is on the door (0 to 1)
};
bool DoorClipOf(int motion, float *start, float *end, float *speed);
bool SolveDoor(int member, int motion, float time, float *stand, DoorNumbers *numbers);

// coop-toanfix: Toan's town model as a scene poses it now (toan), put on the member's body: for Pose. at: where the model's first frame
// stands in the world. False when the body is no town model of his or the member has no map.
bool SolveScene(dc::game::CCharacter *toan, int member, float *at);
// What a scene hangs on one of Toan's bones (a got item, its glow, a cat in his arms) held by the member's body as it stands now (body, posed
// or not): for the draw each of Toan's role bones and both hands' holding points stand where the member's do, their turns his own.
// Until ScenePropsEnd. between: how far what Toan has at his chest stands from there at the
// member's (as much lower or higher as the hands, ahead by the thicker body).
bool ScenePropsBegin(dc::game::CCharacter *toan, dc::game::CCharacter *body, int member, float *between);
void ScenePropsEnd();

// The fishing model's draw with none of Toan in it: his meshes, his cloth (the shawl and turban are cloth, drawn after the
// frames) and his shadow left out, the rod put in the member's hand (rod), the float and hook moved as far as its tip, until
// PropsOnlyEnd puts every byte back as it was. For a draw only: begin before the model's draw, end after it.
// DC_COOP_MUTATE=fishbody_shawl_left (twin): Toan's cloth stays in the draw.
void PropsOnlyBegin(dc::game::CCharacter *fisher, const Rod &rod);
void PropsOnlyEnd(dc::game::CCharacter *fisher);

} // namespace coop::fishbody
