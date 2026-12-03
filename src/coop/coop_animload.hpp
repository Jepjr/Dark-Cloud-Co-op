// anim-next (Jep 12-03): new motions in the game, a dev switch, off by default.
#pragma once

// A motion file made by debug\tools\anim\motionfile.py (.dcmot: the game's own motion channels behind a 48-byte header, from
// MoonMod's editor or a Blender glTF, gated there against the pack) played on this copy's own player's body by a motion number
// of its own. DC_COOP_ANIM_LOAD=<file.dcmot>: the file is put in a free motion set of the body (the set's motion data its own,
// the model's frame bindings, bind matrices and skin weights set 0's), numbered after set 0's last motion + 100; retail's
// motions are never touched. Unset (every player's game): nothing runs.
// Test hooks: DC_COOP_TEST_ANIM_LOAD_MATCH=<N>: once, every frame of the loaded motion posed beside retail motion N's same frame,
// each driven frame's local matrix compared ("coop-animload: test: ..." lines). DC_COOP_TEST_ANIM_LOAD_PLAY=1: after the
// town's own step each tick, the game's step plays the loaded motion on the body (drawn in it; the town's motion number kept; its
// time traced every tick). DC_COOP_MUTATE=animload_shift (twin): keys one frame late.
namespace coop::animload {

// From the town's step (the body is loaded and stands): loads once a body is there, puts the set back when a reload cleared it.
void Step();

// The loaded motion's number on this copy's own body, or -1.
int MotionNo();

} // namespace coop::animload
