#pragma once

#include "coop/game_ns.hpp"

// coop-p2absent: motionDrive's regeneration counter (port/src/dun/motiondrive.cpp), a function static on
// the PS2. The co-op link zeroes it on both copies at a resync and holds it in its checksum.
extern int MotionDriveHealCounter;
namespace dc::game {
// root1 steps 4, 7a: motionDrive's player half (the freeze's and stamina's clock, the special's cooldown, the action gauge's refill and
// flash, the ailments' step with poison's bite, a healing weapon's life), the game's player's from motionDrive and every body's under its
// swap (coop_core.cpp Walk). held: the player's own presentation holds its ailments' step (a body's: co-op's opener rule).
void DunPlayerDrive(bool held);
// root1 step 9: the active character's thirst (CUserStatus::Step's drain and empty-gauge bite, game/dngstatusdata.cpp): the game's
// player's from Step, every body's under its swap (Walk).
class CUserStatus;
void StatusThirstStep(CUserStatus *self);
} // namespace dc::game
