#pragma once

#include "coop/player_no.hpp" // coop-playerno-a3: the player type

// coop-bots (Jep, 11-23; Jep: a way to test, not a feature): test hook DC_COOP_BOT=1, this copy's player (and the pane windows it
// starts) played with no controller: it follows its leader and answers its questions yes (coop_bot.cpp). Each tick its pad goes where
// a controller's would be read (netplay's OwnInput), so its presses go into the lockstep as a player's own: the other copies only ever
// see its inputs. It reads its own copy's state alone and never writes any.

#include <cstdint>

#include "platform/input.hpp"

namespace coop {

// DC_COOP_BOT=1: this copy's own player is a bot.
bool BotPlays();
// The bot's pad for player (1 up) at clock value tick (a link tick, or apart a clock of its own): one decision for each new value.
InputPadState BotPad(coop::MaybePlayer player, long long tick);
// Apart (the copy alone, its game's own pad read): the bot's buttons now, 0 when no bot plays here (coop_worlds' call keys).
std::uint16_t BotButtonsApart();

// (coop_target.cpp) where player (1 up) stands on this floor on this copy, false with no body here or lying down.
bool FloorPlayerPos(coop::MaybePlayer player, float *out);
// (coop_interact.cpp) this copy plays a floor now.
bool BotOnFloor();

} // namespace coop
