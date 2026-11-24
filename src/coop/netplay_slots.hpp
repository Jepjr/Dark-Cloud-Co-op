#pragma once

#include "coop/game_ns.hpp"

#include <filesystem>
#include <string>

// The save slots of a linked session (coop-savelocal, Jep 11-19, option C): every copy's save and load screens are its own
// player's, run on that copy alone, and list, load and write the saves of that player's own PC. No copy's save files go with
// a state, a join's load or a checkpoint; the host's load reaches the others as its state (NetplayMenuLoadResync).

// This copy's own slots' numbers as text ("1 3"), for the log.
std::string NetplaySlotsList();

// coop-savelocal (Jep 11-20, rule 2): a seat window, a copy the host's copy started on this PC for a lobby's seat (Local's player
// 2, a Multi or Split screen seat: DC_NETPLAY_LOCAL_CLAIM; tests DC_COOP_TEST_SEAT_WINDOW=1). Such copies share the host's PC
// and one seat folder (local-p2), so whoever sits in a seat would see the saves of whoever sat there before: a seat window's
// saves are its lobby profile's own instead, local-p2/profiles/<profile>/saves, whichever seat the profile takes (coop-panefolders:
// each seat's copy has its own folder, local-p<seat>, but the profiles' saves stay in local-p2's).
// Every other copy (player 1, an online player on their own PC) keeps its PC's own folder. NetplayOwnSlotsRoot: that folder
// (save_slots.cpp's SaveSlotsRoot takes it), empty for the copy's own. DC_NETPLAY_MUTATE=seat_saves_shared (twin): the seat's.
bool                  NetplaySeatWindow();
std::filesystem::path NetplayOwnSlotsRoot();
