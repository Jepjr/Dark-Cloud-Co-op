#pragma once

#include "coop/game_ns.hpp"

#include "coop/coop_bits.hpp" // coop-v04-flagbits: COOP_BITS_APART

#include <cstdint>

// coop-localmenu (cause 3, stage 1): commands. A player's committed action that changes the
// shared world (a menu's equip, use, send, escape ...) goes into the lockstep as a command: it rides that player's next input
// frame (the Entry beside its pad, resent with it) and every linked copy applies it on that frame's link tick, player 1's
// before player 2's, after the tick's pads are taken. A copy alone applies its own at once, and a catch-up's recording keeps
// it (a progress delta, kWhatCommand) so the joiner's replay applies it on the same tick. Up to N players: the player is the
// link's number (1 up), never a "his" or "hers".
struct NetCommand {
    std::uint8_t  kind = 0; // NetCommandKind; 0 none
    std::uint8_t  a = 0;
    std::uint16_t b = 0;
    std::uint32_t c = 0;
};

enum NetCommandKind : std::uint8_t {
    kCmdNone = 0,
    kCmdTest = 1, // the tests' (DC_NETPLAY_TEST_COMMAND): applied, it logs who sent it and the tick
    kCmdMenu = 2, // a player's menus opened or closed: a = the ActorMenuKind bits open now, b = the player (coop_actor.hpp)
    kCmdPoke = 3, // a local menu's write to the party status: b = the 4-byte word, c = its value (coop_fullmenu.cpp)
    kCmdPick = 4, // player 2's member pick in her local menu: a = the member (coop_fullmenu.cpp)
    kCmdGive = 5, // a local menu's bag screen send: b = the item, c = its uses, into the other player's bag (coop_inventory.cpp)
    kCmdServe = 6, // the tests' (DC_QA_SERVE, a linked pair): this copy has read serve job c (netplay.cpp ServeFrameStart)
    kCmdSlot = 7,  // coop-catchuprace: player 2's live-sync record c, reached the host after its catch-up's last blob (coop_worlds.cpp)
    kCmdProgress = 8, // coop-catchuprace: player 2's progress c (a flag, floor, Atla ...), likewise (coop_worlds.cpp ApplyLateProgress)
    kCmdGeoMenu = 9, // a Georama parts menu run on its player's copy alone shut: a = EditMenuStatus.mode, b = its part + 1, c = its event
                     // (coop_georama_own.cpp, coop-stage4; 9 because train 55 gave 7 and 8 to coop-catchuprace)
    kCmdPartsPoke = 10, // coop-pt1108: a Georama parts menu's write outside the party status: b = the word (coop_georama_own.cpp), a = which of its bytes, c = its value
    kCmdScriptMenuEnd = 11, // coop-scriptmenus: a menu an event's script opened, run on its opener's copy alone, ended: a = its kind (ED_MENU_*), c = its result
                            // (the item, the map; coop_scriptmenu.cpp), applied on every copy after its pokes, where the script takes it
    kCmdStorageClaim = 12, // coop-small2 (storage C): a pick-up from the party's storage claims its cell: a = page | take<<2 | swap<<3, b = the cell, c = the item seen (coop_storage.cpp)
    kCmdStorageMove = 13,  // coop-small2: a put-down (or a sort, or a staged word of a record) into the party's storage: a = page | what<<2 | staged<<4, b = the cell, c = the value
    kCmdPresent = 14, // coop-opt7 (14 in train 56: 11 is coop-scriptmenus', 12-13 coop-small2's): a chest's presentation on its opener's copy ended (c = 1: instead, it came to its message: every copy shows its own on this command's tick): a = its kind, b = the player (coop_opener.cpp; 11 is the next free on cand56: renumber at the merge)
    kCmdQuit = 15, // coop-quittitle (15 at the repin's rebase onto train 56: 12-14 are coop-small2's and coop-opt7's): the sender's Quit Game from its in-game menu (no fields): the host's (player 1's) ends the session for
                   // every player, anyone else's takes that player alone to the title (netplay.cpp ApplyQuit)
    kCmdDialogPick = 16, // coop-pt1111e: a pointer's click on a dialog framework choice: b = the choice + 1, selected in the clicker's session on every copy (coop_town.cpp)
    kCmdSetting = 17, // coop-soakjoin: player 1's change of a shared setting (one of netplay_hello's adopted keys) while linked: a = the key, c = its
                      // value; every copy runs by it from that tick (netplay.cpp ApplySetting)
    kCmdOwnOptions = 18, // coop-settings: the sender's own Element Quick Select, Swap Keeps Lock-On and QTE Always Win: a = their bits (1, 2, 4);
                         // every copy sets that player's row from that tick (netplay.cpp ApplyOwnOptions)
    kCmdFishBuy = 19, // coop-fishpools2: a buy at the fishing exchange claimed: b = the item, c = its price; granted or refused on every copy (coop_inventory.cpp)
    kCmdTalkEnd = 20, // coop-wave2: the sender's talk in retail's window, run on its copy alone, ended: a = retail's result | the villager's talk flags it set << 4,
                      // b = the shop it named, c = its choice (the event of result 4); every copy ends the talk on its tick (coop_town.cpp CoopTalkStep)
    kCmdQuestion = 21, // coop-wave2: the swap question answered on the asked player's copy (a = 1 YES, 2 Circle, 3 NO) or withdrawn on the asker's (a = 4),
                       // c = the question (the link tick it was asked on); every copy takes it at the question's step (coop_prompt.cpp StepSwapQuestion)
    kCmdArrivalWalk = 41, // coop-samewalk (same rules, group 6): the host's word, at a player 3-6's join back into its group on a floor whose own arrival
                          // the join cut (its Hello's arrival_cut), as player 2's pick join: a = the player, c = the record tick its own screen had shown;
                          // every copy (and the join's recording) plays the rest of its arrival walk from there (coop_camera.cpp, ArrivalWalkStart)
    kCmdProfileName = 40, // coop-six5 U6 (six5's range 40-47 till v0.3): a piece of the sender's profile name, so every copy names every player (the party rows): a = the piece (0-2),
                          // b and c its six bytes (the hello's 16 in three) (netplay.cpp)
    kCmdPrompt = 22, // coop-wave2: a use prompt's press on its player's copy (a chest's, the clown's, a gate's, a floor or door message): a = the transition
                     // (coop_useprompt.cpp PromptAct), b = its row, c = which prompt and step (id << 16 | seq); every copy runs it at that player's step
    kCmdJoinPick = 23, // coop-six wave 4 (4f): the host's word of a joiner past player 2's pick (its lobby seat's, LateJoin), sent once that joiner is in
                       // the group's lockstep (a star join's J + 1): a = the player, b = the member; every copy of the group gives it on its tick (netplay.cpp); coop-bodyload: the twin join_pick_late alone, kCmdMembers carries it
    kCmdJoinBag = 24, // coop-six wave 4 (4f): the host's word of a star joiner's profile bag, from its join's start (in the group's lockstep and the join's
                      // recording): b = 0x4000 | the player, c = its bytes: begin; b = the player | index >> 8 << 3, a = index & 0xFF, c = the word: one word
                      // that differs from an empty bag; b = 0x8000 | the player, c = the words sent: end, every copy gives it then (coop_inventory.cpp)
    kCmdFanProgress = 25, // coop-six wave 4 (4g, W4): the host's word of a progress from a player apart for every copy of its group: a = the player |
                          // the word's index (0-4: what, a-d) << 4, b = its id's low 16 bits, c = the word; applied with the last (coop_worlds.cpp)
    kCmdFanSlot = 26, // coop-six wave 4 (4g, W4): the host's word of a slot record from a player apart for every copy of its group: a = step | the player << 4;
                      // step 0: b = region | slot << 5, c = length | id << 8; step 1: b = the word's index, c = a non-zero word; step 2: b = the words, c = id;
                      // step 3 (coop-pt4geo): the Georama records held since land together
    kCmdHostlessCall = 29, // coop-six wave 4 (the host-less group, b3): the host apart's call to its group, by the group's leader (coop_worlds.cpp
                           // hostcall): a = 1 open (b = the floor | the dungeon << 8, c = the floor called from), 2 the host's pick in its box (c),
                           // 3 withdrawn, 4 a door's call (b = the room's row, c = 1 the cave)
    kCmdStarTrade = 28, // coop-six wave 4 (4g): a trade across zones asked of a player in the host's group (coop_prompt.cpp): a = 1 the host
                        // opens it (b = the asker | the asked << 4, c = the offer | the member wanted << 8), 2 the asked player's answer (c 1 yes, 0 no),
                        // 3 the host: the asker withdrew it (b = the asker)
    kCmdMesShown = 32, // coop-pal: a script window read to its end on its player's copy (each copy pages its own language): c = its serial (coop_mestext.cpp)
    kCmdTalkMotion = 31, // v03pt2-g10 (Jep's playtest 2 #8): the motion the sender's talk window (run on its copy alone) asks of the talked villager
                         // changed: a = the motion (retail's 3 talking while the villager speaks, 0 standing); every copy plays it from that tick (coop_town.cpp)
    kCmdMembers = 30, // R1 step 2 (debug/notes/r1-design.md): the lockstep source's change of its copy set, in from the next tick on every copy and
                      // in a joiner's replay: a = the players in (bit player - 1), b = out | the player whose own pads start << 12, c = how many
                      // ticks after the change they start (netplay_members.cpp). Applied from the source alone.
    kCmdSeatStand = 48, // coop-six6 (wave 4's 4h, N8; six6's range 48-55): the host's word, as it begins serving a player 3-6 back into its group in
                        // a town, of where that player's own copy has its body: a = the player | indoor << 3, b = x (int16), c = z (int16) |
                        // y (int8) << 16 | the facing in 256ths of a turn << 24; every copy of the group (and the join's recording) puts it there (coop_town.cpp)
    kCmdGoAlong = 49, // coop-six6 (C3, six6's range 48-55): a player of a linked group says yes to going along with a floor gate's player: a = that
                      // player (the sender); every copy splits it out of the group on that tick, its own copy to its floor menu; b = 3, 4: its yes to
                      // a player apart takes it onto a floor, to a town (coop_worlds.cpp YesGoes)
    kCmdGroupPart = 50, // coop-groupmeet: the leader of a group without player 1: it came where others were first: each of its players plays on
                        // apart from this tick on (coop_worlds.cpp MeetTick), to be taken in by them one by one
    kCmdItem = 51, // coop-itemloss: a thing of the party's lists a player elsewhere got, changed or used, into this group's (coop_items.cpp): a = 0 begin
                   // (b = list | gone << 8, c = how often it changed), 1 a word (b its index, c it), 2 end (c = the words), 3 the next ids are another world's
    kCmdKeyGone = 52, // coop-floorkey: a floor key whose floor has nobody on it any more goes from the ring: b = its slot, c = the key << 16 | its uses
                      // (coop_inventory.cpp)
    kCmdUraGone = 53, // coop-oilvisit: a floor's back-half unlock kept (a = 1: someone is on it) or gone (a = 0: nobody is on it any more): b = dungeon << 8 |
                      // floor, c = its unlocking script + 1 (coop_interact.cpp UraVisitEnds)
    kCmdLeadOut = 54, // coop-v04-firstthere (v0.4 item 4.5): the lockstep's leader, its sum of tick c in the minority (most of its group agree on another): it
                      // leaves the group where it stands on every copy, as a split's leaver, and catches up as an arriver; the lowest of the rest leads
                      // (coop_worlds.cpp ApplyLeadOut)
    kCmdStorageAsk = 27, // coop-six wave 4 (4g): the host's word of a party storage ask from a player apart for every copy of its group: a = step
                         // (0 a record word: b its index, c it; 1 the ask: b = page | op << 2 | swap << 4 | purpose << 5 | (slot + 1) << 6,
                         // c = the cell's item seen | the ask's id << 16) | the asker << 4 (coop_storage.cpp)
};

// coop-v04-flagbits: the bits and fields of a command's word, one block each with its check (coop_bits.hpp).
// kCmdJoinBag's b: the player, a word's index above its low 8 bits (those in a), begin, end.
constexpr int kJoinBagIndexShift = 3;
enum : std::uint16_t { kJoinBagWho = 7, kJoinBagIndexHigh = 0x7FF << kJoinBagIndexShift, kJoinBagBegin = 0x4000, kJoinBagEnd = 0x8000 };
COOP_BITS_APART("kCmdJoinBag's b", kJoinBagWho, kJoinBagIndexHigh, kJoinBagBegin, kJoinBagEnd);
constexpr int kJoinBagWordsMax = ((kJoinBagIndexHigh >> kJoinBagIndexShift) + 1) << 8; // the indexes a word's a and b hold
// kCmdSeatStand's a: the player, its stand indoors, its stand on a floor.
enum : std::uint8_t { kSeatStandWho = 7, kSeatStandIndoor = 8, kSeatStandFloor = 16 };
COOP_BITS_APART("kCmdSeatStand's a", kSeatStandWho, kSeatStandIndoor, kSeatStandFloor);

// This copy's own player's command, applied on every copy on its frame's tick (see above).
void NetplayQueueCommand(const NetCommand &command);
std::size_t NetplayCommandsWaiting(); // this copy's own not on a frame yet: one goes a tick
bool NetplayCommandOnItsWay(std::uint8_t kind); // coop-bagload2: one of this copy's own, not played yet

// coop-cmdqueue (review 12-04): what becomes of this copy's own commands that were not played yet as its link closes (netplay_link.cpp Close). They
// stayed queued for its next link, minutes later and in whatever group. Every kind has its rule: a new kind without one does not build.
enum class CommandEnd : std::uint8_t {
    kOwn,   // the player's own action: done here as a copy alone does it
    kHeard, // a word passed on for a player elsewhere, said to be heard: taken here as one heard apart (its handler)
    kBack,  // likewise, but its module still holds it whole and takes it itself (slotsync::GroupOver)
    kOver,  // dropped: means something only to that link
};
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch"
constexpr CommandEnd CommandEndOf(NetCommandKind kind) {
    switch (kind) { // (no default)
        case kCmdMenu:
        case kCmdPoke:
        case kCmdPick:
        case kCmdGive:
        case kCmdGeoMenu:
        case kCmdPartsPoke:
        case kCmdScriptMenuEnd:
        case kCmdStorageClaim:
        case kCmdStorageMove:
        case kCmdPresent:
        case kCmdQuit:
        case kCmdDialogPick:
        case kCmdSetting:
        case kCmdOwnOptions:
        case kCmdFishBuy:
        case kCmdTalkEnd:
        case kCmdProfileName:
        case kCmdPrompt:
        case kCmdTalkMotion:
        case kCmdMesShown: // (its own window, read on this copy: a copy alone still turns its script on)
        case kCmdGoAlong:
        case kCmdKeyGone:
        case kCmdUraGone:
            return CommandEnd::kOwn;
        case kCmdProgress:
        case kCmdFanProgress:
        case kCmdStorageAsk:
        case kCmdJoinPick:
            return CommandEnd::kHeard;
        case kCmdSlot:
        case kCmdFanSlot:
            return CommandEnd::kBack;
        case kCmdNone:
        case kCmdTest:
        case kCmdServe:
        case kCmdMembers:
        case kCmdJoinBag:     // (its load or its join asks again, and says these again)
        case kCmdSeatStand:
        case kCmdArrivalWalk:
        case kCmdItem:         // (its copy still knows it, and puts it into the world it is in then)
        case kCmdGroupPart:    // (its group is over already)
        case kCmdLeadOut:      // (likewise: a lockstep's own word)
        case kCmdQuestion:     // (a question between players of that group, as the next two: every copy has to have the answer, so none does)
        case kCmdStarTrade:
        case kCmdHostlessCall:
            break;
    }
    return CommandEnd::kOver;
}
#pragma GCC diagnostic pop

// What applies a kind: player is 1 up, tick the link tick it is applied on (the recording's on a replay).
using NetCommandHandler = void (*)(int player, const NetCommand &command, std::int64_t tick);
void NetplaySetCommandHandler(std::uint8_t kind, NetCommandHandler handler);

// The progress delta's kind (coop_worlds' What) for a recorded command.
constexpr std::int32_t kWhatCommandDelta = 15;

// A command as a catch-up's recording carries it (coop_worlds' kWhatCommand delta: [1] player | kind << 8 | a << 16, [2] b,
// [3] c), applied on the replay's tick.
void NetplayApplyRecordedCommand(const std::int32_t delta[5]);
