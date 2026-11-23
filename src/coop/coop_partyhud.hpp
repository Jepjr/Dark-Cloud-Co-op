#pragma once

// coop-six5 U6 (Jep's A2): the other players' rows under this player's own status (coop_partyhud.cpp). Written by Jep.
namespace coop {

// The rows replace the other player's full bar and the where-is box (DC_COOP_MUTATE=hud_rows_off: as before).
bool PartyRowsOn();

// Draws the rows from y top (the HUD's 640 by 448 places), at the status block's left; returns the y under the last row.
int DrawPartyRows(float top);

// The own status block's bottom, this frame (the rows' test line: the rows below it); -1 where retail draws none (a town).
void PartyRowsStatusBottom(int y);

} // namespace coop
