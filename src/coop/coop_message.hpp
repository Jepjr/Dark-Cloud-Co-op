#pragma once

#include "coop/game_ns.hpp"
#include "coop/player_no.hpp"

// coop-itemprompt
// A got-item, Atla or weapon message is its getter's (Jep's playtest, 2026-10-27: "P2's weapon-break and item-acquisition
// messages show on both screens ... the Atla acquired message sticks on P2's screen and never clears"). Both linked copies
// set the same message on the same tick (the system message, SetSystemMes, and the dungeon's own, DngMessMan); each
// message is tagged with the player it is for, and a copy draws it only when that is its own player. A key item's message
// (SharedItem: gate keys, the map and magic crystal, quest and key items; FloorKeyItem) is the party's and shows on both.
// Draw only: what the tick reads (the messages' counts, numbers and texts) is untouched, so the copies stay alike.
// Unlinked (solo, couch), or apart (the copy's world is its own player's alone), every message is drawn as before.
// DC_COOP_MUTATE=mesboth: every message on both copies again (the screens check's twin); meskeyown: a key item's message is
// its getter's alone (the shared check's twin); atlawait (coop_interact): her Atla's name waits for his Cross again.

namespace coop {

// Whose the next system message set is (1 player 1, 2 player 2), for as long as it lives: coop code that sets one for
// player 2 (her chest, Atla, pickup, trap) makes one round the call. Without one, a message is player 1's (the game's
// own, run for him), or player 2's while she drives a town event.
class MessageBy {
  public:
    explicit MessageBy(int player);
    explicit MessageBy(MaybePlayer player) : MessageBy(PlayerToWire(player)) {} // (the message records keep the wire number)
    ~MessageBy();

  private:
    int was_;
};

// sysmes.cpp: ItemGetMes names its item before it sets the message; SetSystemMes tags the message it set.
void SystemMesItem(int item);
void SystemMesSet(int message_no);
// coop-eventslots: the tag as a range of each player's own message slot, its reset, the next message's owner (0: the party's).
void MessageTagRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context);
void MessageTagClear();
int  MessageOwnerNext();
// SystemMesDraw: whether this copy draws the system message.
bool SystemMesShown();
// coop-splitscreen: the system message up is said on every player's screen at once: split screen's spanning top layer.
bool SystemMesForEveryone();
// coop-closetitem: SystemMesStep: whether the player a system message waiting for a button is for pressed Cross this tick
// (game_pad: the game pad's Cross, the answer unlinked or apart).
bool SystemMesCross(bool game_pad);
// coop-closetglow: the player the system message up now is for (as SystemMesCross reads its Cross), or 0 unlinked, apart or none.
int SystemMesFor();

// coop-opt7: on a copy other than the opener's, a key item's got message from the opener's own presentation (which runs on the
// opener's copy alone): the party's, so shown here too, and it fades by itself as an Atla's name does for the others (Jep,
// 2026-10-27 and 10-31). Not a key item: nothing (the message is the opener's). Presentation only: this copy's message slot.
// DC_COOP_MUTATE=keymes_opener_only (twin): never shown on the others' screens.
void OthersKeyItemMes(int player, int item, int volume);
// coop-pt1111b (Jep's 11-11 choice B): on a copy other than the opener's, the opener's Atla find as this copy's own notice, for an
// item drop's time, gone by itself (never waiting for the opener's Cross).
void OthersAtlaNotice(int opener, int map_no, int atla);

// coop-notices (Jep 11-18): who hears of a find. Picker: its finder alone; SameFloor: every player on the find's dungeon floor
// (together that is everyone in the pair's world; apart, a player in the floor's other half); Everyone: every player in the session,
// wherever they are (an Atla: the Georama is everyone's). PickupAudience: an item's (an Atla's is Everyone).
enum class Audience { Picker, SameFloor, Everyone };
Audience PickupAudience(int item);
Audience AtlaAudience();
// Apart: another player's find heard by the progress channel (kind 0 an Atla: map_no its dungeon, id its atla; kind 1 an item: id
// the item). Queued, and shown in the game's own message window on this player's screen for an item drop's time once this player
// is free (ApartNoticeTick's free: playing or walking, no menu, talk, event or message of their own up); it holds nobody (no key,
// no walk held) and waits on nobody. Together again before it showed: dropped (said).
void ApartNoticeHeard(int finder, int kind, int map_no, int id);
void ApartNoticeTick(bool free);
// The system message up now is such a notice (the town's walk is not held by it).
bool SystemMesNotice();
// The message an apart find notice showed, while it is still up (-1: none): the tests' line.
int  ApartNoticeUp();

// Coop code that set DngMessMan's message for player 2 (her weapon's wear, break, build-up) says so after it.
void DngMesBy(int player);
void DngMesBy(MaybePlayer player);
// The tag's end as the game's dungeon message ends: once a tick on every copy (CoopWorldsTick), never by a draw.
void DngMesTagStep();
// The dungeon's draw: whether this copy draws DngMessMan's message.
bool DngMesShown();
// coop-pt1111h: the name the drawn message inserts (this copy's own floor notice's, else DngMessMan's).
int  DngMesInsert1();
bool DngMesEnabledHere(); // coop-pt1109c: the game's DngMessMan.enabled as this copy's screen has it
// coop-p2hurt: the message the dungeon's draw shows (her own thirst's on her copy, in place of none or his), and her thirst's
// messages stepped each tick from her member's water (StepThirst), as CDngMessageMan::SetStatus_Dry steps his.
int  DngMesDrawn();
void PartnerDryStep(int chara, float water_max, float water_now);

// coop_interact's PickUp: player 2 raised a pickup event for item (an attachment or story item), which the game's tick shows
// as the player's own (BtGetAttach_Init): its message is hers.
void PartnerPickupRaised(int item, int player); // (R3 S11: its picker, 2-6)
inline void PartnerPickupRaised(int item, PlayerNum player) { // (the message records are by number)
    PartnerPickupRaised(item, PlayerToWire(player));
}

} // namespace coop
