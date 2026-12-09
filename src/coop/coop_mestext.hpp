#pragma once

#include "coop/game_ns.hpp"

#include <cstdint>

namespace dc::game {
class ClsMes;
} // namespace dc::game

// coop-pal (Jep 12-03: "language is a local setting, not synced"; each player picks their own). On PAL data (several languages)
// two linked copies may run in different languages and must stay in lockstep (debug\scratch\pal\language.md). Three parts:
//
// 1. The language is each copy's own: LanguageCode is kept across a state set's apply (a join, a resync, a state file); the Hello
//    neither refuses a different language nor hashes it; a language chosen in Options while linked is taken at once on that copy
//    alone (its text read again in place) instead of the area's load again (a load on one copy parts the copies).
// 2. A message file's text is each copy's own, at the same addresses on every copy: a language's file (name "..._N.mes") is loaded
//    with the size of the largest of the disc's languages' files of that name (zeros after its own text), so the arenas the game
//    lays its files out in stand alike on every copy whatever the language; and each such load is noted (the text regions, carried
//    by the state set), so after an apply each copy reads its own language's text back into the regions the sender's text came in.
// 3. A window an event script runs (the town's and building's events, a floor's story: EdEventInfo.messages; and a fishing catch's, EdMenuLoop) is shown, revealed and
//    paged by each copy in its own language; what the script reads of it is the same on every copy: where its player's own window
//    stands (the one it is said to: MessageOwnerNext, CoopWorldsSpokenTo or a fishing catch's fisher), said by that player's copy by a
//    command (kCmdMesShown) as it reaches a page's end and its last, applied on one tick everywhere. So the script turns its pages and
//    closes it as retail's does in that player's language (a page turn restarts the speaker's talking, as retail's); that player's own
//    window turns with the script, every other copy's by its own player's Cross.
// All of it only while linked together on data with several languages: US data and a game alone run as before.
// DC_COOP_MUTATE twins: mes_lang_shared (part 1: the sender's language taken with its state), mes_size_raw (part 2: each file its own
// size, no text read back), mes_window_shared (part 3: the window's own reveal and pages read by the script, as before).
// Two entries for the game's code (R3 7: as few as can be): MesTextLoaded (the loader) and MesWindow (the script window's steps).

namespace coop {

// The data has several languages (PAL): the parts above apply.
bool MesLanguagesMany();

// dataread.cpp, after a file is read (and localized): a language's message file's size made the largest of its languages' (the rest
// zeroed), and the region noted. size: its size, given back padded.
void MesTextLoaded(const char *path, void *buffer, int *size);

// A script window's steps (EdEventInfo.messages), each answering as below.
enum class MesStep {
    Made,     // editloop3 _MES_MAKE, after MakeMesWin: linked on several languages, its text and pages each copy's own (0)
    State,    // _CHECK_MES_COMPLETE / _CHECK_MES_WAIT / _CHECK_MES: its CLSMES_* state as the script reads it, the same on every copy
    PagesOwn, // _MES_NEXTPAGE: 1 when each copy pages its own (the script's page turn does nothing), else 0
    Revealed, // clsmes MyTextureMake (its reveal, each tick it is drawn): this copy's own side: laid out again in this copy's language
              // when it is not, its page turned by this copy's player's Cross, and, on its player's copy, "read to its end" said once (0)
};
int MesWindow(dc::game::ClsMes *mes, MesStep step);

// The part of a window (a ClsMes's bytes, as a slot keeps them) that is the same on every copy whatever its language, for a checksum:
// its message, fade, serial and the message and value slots its script gave it (its text, layout, reveal and pages left out).
std::uint32_t MesWindowNeutralSum(const void *window);

} // namespace coop
