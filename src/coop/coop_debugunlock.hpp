// coop-debugunlock: debug mode lends every member not yet joined (coop_party.cpp, by DebugLoanStep), never in the save.
#pragma once

namespace dc::game {
class CUserStatus;
class CDngStatusData;
class CSaveData;
} // namespace dc::game

// The members on offer where retail reads the party's size to mean "who may be picked" (the Characters, weapon and item pages,
// the quick ring, the status board): the save's party, or all six while the session's debug mode lends them. Never written back:
// the story's own reads and writes of party_size stay the save's.
int CoopPartyOpen(const dc::game::CUserStatus *status);
// Whether the session's debug mode lends the members not yet joined (retail's own debug party writes stand down meanwhile).
bool CoopDebugLoans();
// The save image (BuildImage): the loans taken out, the members' own data as the save had it.
void CoopDebugLoanScrub(dc::game::CSaveData *image);
