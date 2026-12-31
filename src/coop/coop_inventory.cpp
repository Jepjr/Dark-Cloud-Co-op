// Per-player inventories and item sending (coop_inventory.hpp). Player 2's bag and purse, the sends
// between the two, the save slot's sidecar, and the test bot (DC_COOP_INVTEST).

#include "coop/game_ns.hpp"
#include "coop/coop_townmenu.hpp" // coop-stage4: CoopTownMenuRunsLocalHere
#include "coop/coop_inventory.hpp"
#include "coop/coop_items.hpp" // coop-bagload2: ItemsBagGiven
#include "coop/coop_interact.hpp" // coop-oilvisit: UraVisitEnds
#include "coop/coop_items.hpp" // coop-netleft: ItemRecordFits
#include "coop/coop_items_held.hpp" // coop-waitingsave: which list is what
#include "coop/coop_actor.hpp" // coop-eventslots: kMaxPlayers
#include "coop/coop_audio.hpp" // coop-menuse
#include "coop/coop_worlds.hpp" // coop-dungeonp2
#include "coop/coop_opener.hpp" // coop-atlaparts: AtlaRepairAfterLoad
#include "coop/coop_prompt.hpp" // coop-arrivegather: GamePlayerIndex
#include "coop/coop_player.hpp" // ResidentPlayer

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <nlohmann/json.hpp>

#include "battlemenu.hpp" // coop-keytab: ItemMenuMode
#include "battlemenu/internal.hpp"
#include "clsmes.hpp"
#include "menuetc.hpp" // coop-fishing3: AtoraNameMes (the fishing log's fish names)
#include "text/gametext.hpp"
#include "localize/localize.hpp"
#include "platform/glyphs.hpp"
#include "dngmessageman.hpp"
#include "dngstatusdata.hpp"
#include "edit.hpp" // coop-bags: EdAddMaxItem (the test hook)
#include "dun/gameloop.hpp"
#include "gamepad.hpp"
#include "dungeonmap.hpp"
#include "itemdata.hpp"
#include "main.hpp"
#include "memcard.hpp"
#include "menu_draw.hpp"
#include "menu_inventory.hpp"
#include "platform/config.hpp"
#include "platform/files.hpp"
#include "platform/paths.hpp" // coop-savefail-older: PathsDisplay
#include "randomitem.hpp"
#include "save/save_slots.hpp"
#include "slot_stage.hpp" // coop-savefail-older
#include "savedata.hpp"
#include "snd.hpp"
#include "sound_effect.h"
#include "shot_freefuncs.hpp"
#include "stealitem.hpp"
#include "mathutil.hpp"
#include <cmath>
#include <libvu0.h>
#include "texture.hpp"
#include "ui/framework/surfaces.hpp" // coop-sharedkeys: the shared box
#include "sysmes.hpp"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_combat.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_deathmenu.hpp" // coop-staleperson: DeathMenuPowderCameBack
#include "coop/coop_members.hpp" // coop-memberowner: SetPick
#include "coop/coop_menu.hpp" // coop-itemsend: MenuP2BagInPack
#include "coop/coop_fullmenu.hpp" // coop-bagsendlocal: FullMenuRunsLocalFor
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp" // coop-bagsendlocal: kCmdGive
#include "coop/wire_reader.hpp" // coop-bagload: BagsLoaded
#include "coop/coop_message.hpp" // coop-itemprompt
#include "coop/coop_party.hpp" // save6: coop-party.dat in the slot self-test
#include "coop/coop_state.hpp"

namespace dc::game {
extern s32        mode;
extern s32        gameTask;
extern s32        itemNowSel;
extern CFrameVu1 *CharaFrame;
unsigned int      PortRandState();               // coop-bagoverflow: the overflow desync hook
void              PortRandSetState(unsigned int state);
} // namespace dc::game

namespace coop {

ITEM_PACK g_key_ring;
COOP_SHARED(g_key_ring);

namespace {

namespace fs = std::filesystem;

constexpr const char   *kFileName = "coop-p2.dat";
constexpr std::uint32_t kFileMagic = 0x32504344; // "DCP2"
constexpr std::uint32_t kFileVersion = 2; // 2: the quick-use selection after the gilda
constexpr int           kMostGilda = 0xFFFF;
constexpr int           kNoticeTicks = 150;

// save6 (Jep 11-12: "If you can safely modify the save to be compatible with 6 players now, I'd prefer it"). coop-p2.dat is
// the version-2 bytes every release wrote (P2's bag, then the key ring: kPrefixSize, a zero ring when the ring is off, which
// every reader skips as its num is not 103), and after them the players' section: magic DCPN, the layout version (3), a
// record count and a record size, then one record per player from 3 on (player number, seeded, pack, quick-use vols,
// gilda, quick-use pick). v0.1.0/v0.1.1 read the file into a 1024-byte buffer (FilesRead stops there) and take only the
// version-2 bytes, so they still load P1 and P2 and the ring from a slot this release wrote; they drop players 3 to 6 if they
// save it again (nobody plays them on those releases). A later layout adds fields at a record's end (a larger record size)
// or a later section: this release reads what it knows and writes a record's later bytes back as it read them. Player 1
// stays in the game's own slot file, never touched here. The section is the slot's alone: the link's state (InventoryWrite,
// InventoryBytes, the checksum) is as before.
constexpr std::uint32_t kMoreMagic = 0x4E504344; // "DCPN"
constexpr std::uint32_t kLayout = 3;             // 2 was coop-p2.dat's own version (kFileVersion), still its header's
constexpr std::size_t   kPrefixSize = 8 + sizeof(ITEM_PACK) + sizeof(std::int32_t) * 3 + 3 + sizeof(ITEM_PACK);
constexpr std::size_t   kRecordSize = 2 + sizeof(ITEM_PACK) + sizeof(std::int32_t) * 3 + 2 + 1;
// coop-onepath S4 (Jep 12-02: one path for every joiner 2-6): every joiner's own bag, player p's at index p - 1 (index 0: player 1's is
// the game's own pack, never here). One storage for players 2-6 alike: made on its first use by one rule (BagOf), summed, carried and
// saved alike. coop-p2.dat keeps its bytes: player 2's bag in the version-2 prefix, players 3-6 in the DCPN records (the codec alone
// names a player by number). Was g_bag (player 2's) beside g_more (players 3-6's).
P2Bag                      g_bags[kMaxPlayers];
// coop-leaderbag: whose things lie where, as BagExchange left them: place 0 the party status (its own: player 1's), place c g_bags[c] (its own:
// player c + 1's). 0 in a cell: its own. It goes where the things it describes go (the state set, taken with every bag home).
std::uint8_t g_things_moved[kMaxPlayers]; // role: by_number
COOP_SHARED(g_things_moved);
std::uint8_t g_flag_moved[kMaxPlayers];   // role: by_number; and the overflow flags, which a body's step and the couch's shop leave where they are
COOP_SHARED(g_flag_moved);
std::vector<unsigned char> g_more_tail[kMaxPlayers]; // a later layout's bytes past a record's known ones, kept as read
COOP_LOCAL(g_more_tail, "this copy's file's bytes past a record's known ones, as read");
std::uint32_t              g_more_record = kRecordSize;
COOP_LOCAL(g_more_record, "this copy's file's record layout, as read");

std::string g_notice;
COOP_LOCAL(g_notice, "this copy's notice line (presentation)");
int         g_notice_ticks = 0;
COOP_LOCAL(g_notice_ticks, "this copy's notice line's ticks (presentation)");
int         g_ticks = 0; // ticks InventoryStep has run, for the send log (the same in linked copies)
COOP_LOCAL(g_ticks, "a log line's count");

// coop-keyring: the gate keys, as CDngStatusData::LostGateKey names them.
bool GateKeyItem(int item) {
    switch (item) {
        case ITEM_DRAN_S_CREST:
        case ITEM_SHINY_STONE:
        case ITEM_RED_BERRY:
        case ITEM_HOOK:
        case ITEM_KING_S_SLATE:
        case ITEM_GUN_POWDER:
        case ITEM_CLOCK_HANDS:
        case ITEM_POINTY_CHESTNUT:
        case ITEM_BLACK_KNIGHT_CREST:
            return true;
    }

    return false;
}

bool BagItem(int item) {
    return item >= ITEM_DUNGEON_START && item < ITEM_WEAPON_START;
}

// The gate keys DunMoveChara gives through its own sequence, and the items the menus sort as quest or
// story items: what the doors' and events' scripts look for in player 1's pack.
bool StoryItem(int item) {
    // coop-p2keys: DC_COOP_MUTATE=keybag (x-dungeon-p2 keydoor's second twin): a gate key she picks up goes to
    // her own bag, out of the party's ring that the gate's window reads.
    if (NowDngMap != nullptr && item == NowDngMap->gate_key_no && Mutated("keybag")) {
        return false;
    }

    switch (item) {
        case ITEM_DRAN_S_CREST:
        case ITEM_SHINY_STONE:
        case ITEM_RED_BERRY:
        case ITEM_HOOK:
        case ITEM_KING_S_SLATE:
        case ITEM_GUN_POWDER:
        case ITEM_CLOCK_HANDS:
        case ITEM_POINTY_CHESTNUT:
        case ITEM_BLACK_KNIGHT_CREST:
        case ITEM_MAP:
        case ITEM_MAP + 1:
        case ITEM_WORLDMAP:
            return true;
        // coop-rodring (the developer 11-18: "move the fishing rod to the key items ring then, and let it be accepted from there"): the
        // Fishing Rod is the story's one gift (retail: unsellable, never thrown) and every town's fishing board asks for it
        // (its script's item check, SearchItemIndexNo). In a bag it was the bag of whoever stood there at the gift (player 1),
        // so no other player could ever fish. It is the world's key ring's: the gift lands there on every copy, a save's rod
        // moves there on load (RingAfterLoad), and every board finds it there for every player.
        // DC_COOP_MUTATE=rodbag (twin): a bag's item again, as before.
        case ITEM_FISHING_ROD:
            return !Mutated("rodbag");
    }

    if (item < ITEM_ATTACH_START || item >= ITEM_WEAPON_START) {
        return false;
    }

    int sort = ITEM_LIST[item - ITEM_ATTACH_START].sort_key;
    return sort == ITEM_SORT_QUEST || sort == ITEM_SORT_KEY_ITEM;
}

std::string Name(int item) {
    return item > 0 ? dc::battlemenu::detail::DecodeItemNamePort(item, "?") : std::string("-");
}

// coop-bags (Jep 2026-11-09: a bag upgrade is not repeatable, so one raises EVERY profile's bag, including profiles made
// later). Retail raises the bag in one place, EdAddMaxItem (the event scripts' _SADD_MAXITEM and _ADD_MAXITEM_MES), on
// the pack the game holds in the save: player 1's, or player 2's while her bag is swapped in (apart on her copy, a menu
// of hers). So the size is a fact of the party, not of a bag, and it is written where it changes, not copied each tick:
// EdAddMaxItem (recipe: CoopBagSizeRaised) raises every bag at once, the live packs and every kept profile's; the apart
// slot sync's header apply (a remote copy's upgrade) and the loads (CoopInventoryLoad, a join's InventoryRead) take the
// largest size either live pack holds (BagSizeNow; nothing in retail ever lowers one); a profile's bag is given the
// party's size (GiveJoiner) and a profile made new starts at it (EmptyBag(status size)). A kept bag of another game's size
// never raises this one. Opened slots are cleared as retail does (EdAddMaxItem: "a slot is read up to the count").
// DC_COOP_MUTATE=bagsize (the rows' twins) turns it off: the bag keeps its own size, as before.
void BagSizeTo(ITEM_PACK &pack, int size) {
    size = std::clamp(size, 1, 100);
    if (pack.num == size) {
        return;
    }
    for (int i = std::max((int) pack.num, 0); i < size && i < 103; i++) {
        pack.item[i] = -1;
        pack.item_vol[i] = 0;
    }
    // Smaller (a kept bag from a game with a bigger bag is given to this one): what sat past the new end moves into free
    // slots below it; what does not fit is said, not dropped quietly.
    for (int i = size; i < pack.num && i < 103; i++) {
        if (pack.item[i] < ITEM_DUNGEON_START) {
            continue;
        }
        int free = 0;
        while (free < size && pack.item[free] >= ITEM_DUNGEON_START) {
            free++;
        }
        if (free < size) {
            pack.item[free] = pack.item[i];
            pack.item_vol[free] = pack.item_vol[i];
        } else {
            std::fprintf(stderr, "coop-inv: bag size: no room below slot %d for item %d (slot %d)\n", size, (int) pack.item[i], i);
        }
        pack.item[i] = -1;
        pack.item_vol[i] = 0;
    }
    pack.num = (s8) size;
}

// coop-onepath S4: the one place a joiner's bag is made: on its first use, empty at the party's size (the game's pack's), the same for
// every joiner 2-6 (was two rules: Bag() for player 2, MoreBag for players 3-6). A player outside 2-6 has no bag of its own: its index
// is 0, a scratch bag no reader sums, carries or saves, said once.
P2Bag &JoinerBagAt(int index) {
    P2Bag &bag = g_bags[index];

    if (!bag.seeded) {
        const CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

        bag = P2Bag{};
        bag.pack.num = (s8) (status != nullptr && status->item_pack.num > 0 ? status->item_pack.num : 50);
        for (int k = 0; k < 3; k++) {
            bag.pack.quick_item_slot[k] = -1;
        }
        for (int i = 0; i < 103; i++) {
            bag.pack.item[i] = -1;
        }
        bag.seeded = true;
        if (index == 0) {
            std::fprintf(stderr, "coop-inv: a bag asked for a player with none of its own (player 1's is the game's pack): a scratch bag\n");
        }
    }
    return bag;
}

} // namespace

// Player 1's pack wherever this copy keeps it: in a joiner's bag record while that joiner's bag is in the status, else the game's.
ITEM_PACK &WorldsAsidePack(ITEM_PACK &game) {
    P2Bag *record = BagRecordNow(1, true);

    return record != nullptr ? record->pack : game;
}

namespace {

// Whether pack is a joiner's bag record (outside the game's status), not the game's own pack.
bool InBagRecord(const ITEM_PACK *pack) {
    return std::any_of(std::begin(g_bags), std::end(g_bags), [pack](const P2Bag &bag) { return pack == &bag.pack; });
}

// The game's pack and every made joiner's bag take the largest size any of them holds (a load, a join's bag, the other copy's upgrade).
void BagSizeSync(CUserStatus *status) {
    int size = status->item_pack.num;

    for (PlayerNum p : Joiners()) {
        size = g_bags[p.slot()].seeded ? std::max(size, (int) g_bags[p.slot()].pack.num) : size;
    }
    size = std::min(size, 100);
    if (size <= 0) {
        return;
    }
    if (status->item_pack.num != size) {
        std::fprintf(stderr, "coop-inv: bag size: the party's is %d (the game's pack had %d) at link tick %lld\n", size, (int) status->item_pack.num,
                     (long long) NetplayLinkTick());
        BagSizeTo(status->item_pack, size);
    }
    for (PlayerNum p : Joiners()) {
        if (g_bags[p.slot()].seeded) {
            BagSizeTo(g_bags[p.slot()].pack, size);
        }
    }
}

// As CDngStatusData::CheckItemGet counts a pack: bag items in its slots and copies in its quick-use
// slots.
int Carried(const ITEM_PACK &pack) {
    int count = 0;

    for (int i = 0; i < pack.num && i < 103; i++) {
        count += BagItem(pack.item[i]) ? 1 : 0;
    }

    for (int k = 0; k < 3; k++) {
        if (pack.quick_item_slot[k] != -1) {
            count += pack.quick_item_qty[k];
        }
    }

    return count;
}

bool HasRoom(const ITEM_PACK &pack) {
    return Carried(pack) < pack.num;
}

int Held(const ITEM_PACK &pack, int item) {
    return GetNowItemNum((short) item, const_cast<ITEM_PACK *>(&pack));
}

// coop-keyloss (12-04: two players each found a key apart and one was gone for good): where the key ring takes a new item: its first free slot, as
// retail's. Apart each world fills its own copy of the ring; v04 itemsbyid: a key is told by its id (coop_items.cpp), each copy puts it in a free slot of
// its own, so two keys in one slot's two copies are two keys (keyloss gave each world a share of the slots instead). -1: no room.
int RingFree(const ITEM_PACK &ring) {
    for (int i = 0; i < std::min<int>(ring.num, 103); i++) {
        if (ring.item[i] < ITEM_DUNGEON_START) {
            return i;
        }
    }
    return -1;
}

// Puts an item into the first empty slot of the pack (the ring: RingFree); false when there is none.
bool Put(ITEM_PACK &pack, int item, int volume) {
    if (&pack == &g_key_ring) {
        const int free = RingFree(pack);

        if (free >= 0) {
            pack.item[free] = (s16) item;
            pack.item_vol[free] = (s16) volume;
        }
        return free >= 0;
    }
    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] < ITEM_DUNGEON_START) {
            pack.item[i] = (s16) item;
            pack.item_vol[i] = (s16) volume;
            return true;
        }
    }

    return false;
}

// Takes one of an item out of a pack, from its slots first and then its quick-use slots, as
// DeleteItemAfterUseItem does; returns its uses left, or -1 when the pack has none. Player 1's
// quick-use slot goes through DelActiveItem, which also lets go of its hand model.
int Take(ITEM_PACK &pack, std::int32_t *quick_vol, int item, bool players_own) {
    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] == item) {
            int volume = pack.item_vol[i];

            pack.item[i] = -1;
            pack.item_vol[i] = 0;
            return volume;
        }
    }

    for (int k = 0; k < 3; k++) {
        if (pack.quick_item_slot[k] != item || pack.quick_item_qty[k] <= 0) {
            continue;
        }

        int volume = pack.quick_item_qty[k] == 1 && quick_vol[k] > 0 ? quick_vol[k] : ItemDataToHaveCopy(item);

        if (players_own && NowDngMap != nullptr) {
            DelActiveItem(k + 1);
        } else if (--pack.quick_item_qty[k] <= 0) {
            pack.quick_item_slot[k] = -1;
            pack.quick_item_qty[k] = 0;
        }

        return volume;
    }

    return -1;
}

void Notice(const std::string &text) {
    g_notice = text;
    g_notice_ticks = kNoticeTicks;
}

const char *kPlayerNames[2] = {"Toan", "Xiao"};

// The buttons player 1's pad holds this tick, as the game's port 1 reads them (the link's agreed pad
// while linked).
std::uint16_t PlayerOneButtons() {
    InputPadState linked;
    const InputPadState &pad = NetplayPad(0, linked) ? linked : InputGetPad(0);

    return pad.buttons;
}

// Jep (note 30, 2026-10-25; coop-sendsame: the R3 send "must not exist for anything"): there is no R3 send and no
// line under player 2's bar for it. Both players send the same way, Select on the bag screen's Items page
// (BagScreenSend). Pad 1's R3 only logs, for v-no-r3-menu -Case p1
void StepPlayerOne(bool playing) {
    SoundOwner sound(1); // coop-menuse
    COOP_LOCAL_FN(log) static std::uint16_t last = 0;
    std::uint16_t        buttons = PlayerOneButtons();
    std::uint16_t        pressed = buttons & ~last;

    last = buttons;

    // debug start: L3 held makes R3 the debug start picker's chord (gameloop.cpp).
    if (!playing || !CoopPlainPlay() || (pressed & kInputR3) == 0 || (buttons & kInputL3) != 0 || !OwnBags()) {
        return;
    }

    std::printf("coop-inv: pad 1 R3, no send\n");
    return;
}

} // namespace

// coop-keypick: the items the party shares (StoryItem), which her key picker lists from the party's pack.
bool SharedItem(int item) {
    return StoryItem(item);
}

namespace {

// coop-worldkeys: the ring empty, every slot open (num 103: the pickers and the Keys tab read up to num).
void RingClear() {
    g_key_ring = ITEM_PACK{};
    g_key_ring.num = 103;
    for (int k = 0; k < 3; k++) {
        g_key_ring.quick_item_slot[k] = -1;
    }
    for (int i = 0; i < 103; i++) {
        g_key_ring.item[i] = -1;
    }
}

} // namespace

// DC_COOP_MUTATE=ringbag (twin): no ring of its own; the keys in player 1's pack, as before.
bool RingOn() {
    return OwnBags() && !Mutated("ringbag");
}

bool RingItem(int item) {
    return item >= ITEM_DUNGEON_START && item < ITEM_WEAPON_START && (unsigned) (item - ITEM_MAP) > 1 && item != ITEM_WORLDMAP && SharedItem(item);
}

ITEM_PACK &SharedRing() {
    if (RingOn()) {
        if (g_key_ring.num == 0) {
            RingClear(); // (zeroed: never set since the start, so empty)
        }
        return g_key_ring;
    }
    return WorldsAsidePack(UserStatus->item_pack);
}

int RingAdopt(ITEM_PACK &pack, const char *from) {
    if (!RingOn() || &pack == &g_key_ring) {
        return 0;
    }
    ITEM_PACK &ring = SharedRing();
    int        moved = 0;

    for (int i = 0; i < 103; i++) {
        if (!RingItem(pack.item[i])) {
            continue;
        }
        if (pack.item[i] == ITEM_FISHING_ROD && RingCount(ITEM_FISHING_ROD) > 0) {
            // coop-rodring: the rod is one (retail gives it once): the ring keeps its own, never a second
            std::fprintf(stderr, "coop-ring: item %d from %s: the ring has one already, not a second\n", pack.item[i], from);
        } else if (!Put(ring, pack.item[i], pack.item_vol[i])) {
            std::fprintf(stderr, "coop-ring: no room in the ring for item %d from %s\n", pack.item[i], from);
            continue;
        } else {
            std::fprintf(stderr, "coop-ring: item %d from %s into the ring\n", pack.item[i], from);
        }
        pack.item[i] = -1;
        pack.item_vol[i] = 0;
        moved++;
    }
    for (int k = 0; k < 3; k++) {
        if (pack.quick_item_slot[k] != -1 && RingItem(pack.quick_item_slot[k])) {
            for (int n = 0; n < pack.quick_item_qty[k]; n++) {
                Put(ring, pack.quick_item_slot[k], 0);
                moved++;
            }
            pack.quick_item_slot[k] = -1;
            pack.quick_item_qty[k] = 0;
        }
    }
    if (moved > 0) {
        pack.item_count = (s8) Carried(pack);
    }
    return moved;
}

// coop-onepath S4: every joiner's made bag gives its ring items to the ring (all: else player 2's alone, DC_COOP_MUTATE=rodkept's old two
// bags).
int RingAdoptJoinerBags(const char *from, bool all) {
    int moved = 0;

    for (PlayerNum p : Joiners()) {
        if (g_bags[p.slot()].seeded && (all || p.slot() == 1)) {
            moved += RingAdopt(g_bags[p.slot()].pack, from != nullptr ? from : "a joiner's own bag");
        }
    }
    return moved;
}

int RingCount(int item) {
    const ITEM_PACK &ring = SharedRing();
    int              count = 0;

    for (int i = 0; i < ring.num && i < 103; i++) {
        count += ring.item[i] == item ? 1 : 0;
    }
    return count;
}

// The keys a floor's visit gives, as CDngStatusData::LostGateKey drops them: the gate keys and the floor keys from the
// Bone Key to the Silver Key.
bool FloorKeyItem(int item) {
    return GateKeyItem(item) || (item >= ITEM_BONE_KEY && item <= ITEM_SILVER_KEY);
}

// coop-keyfloor (Jep: a kept key must not open a gate on any floor but its own): a floor key carries the floor it was
// found on in its slot's uses (item_vol, which a key never uses), set where the game gives it (CDngStatusData::GetItem).
// The uses go wherever the key goes (the menus' moves, the apart slot sync, RingSweep, a snapshot), so both copies agree
// on every key's floor. A key without one (co-op off when it was found) fits any floor, as before.
namespace {

constexpr int kKeyFloorMark = 0x4000;

int FloorTag(int map, int floor) {
    return kKeyFloorMark | (map & 0x3F) << 8 | (floor & 0xFF);
}

bool Tagged(int volume) {
    return (volume & 0xC000) == kKeyFloorMark;
}

// This copy's floor as a tag, -1 off a floor.
int TagHere() {
    if (mode != GAME_MODE_DUNGEON || UserStatus == nullptr || NowDngMap == nullptr) {
        return -1;
    }

    return FloorTag(selectMapNo, UserStatus->cur_floor);
}

} // namespace

int KeyFloorTag(int item, int volume) {
    const int here = TagHere();

    if (!Enabled() || !FloorKeyItem(item) || here < 0) {
        return volume;
    }

    std::fprintf(stderr, "coop-keyfloor: key %d found on map %d floor %d (player %d's copy)\n", item, (here >> 8) & 0x3F, here & 0xFF,
                 coop::OwnPlayer().n());
    return here;
}

// DC_COOP_MUTATE=keyfloor (twin): any floor's key fits, as on coop-keyring.
bool KeyFitsHere(const ITEM_PACK &pack, int slot) {
    const int item = pack.item[slot];
    const int volume = pack.item_vol[slot];

    return !FloorKeyItem(item) || !Tagged(volume) || volume == TagHere() || Mutated("keyfloor");
}

bool KeyFloorOf(const ITEM_PACK &pack, int slot, int *map, int *floor) {
    if (!FloorKeyItem(pack.item[slot]) || !Tagged(pack.item_vol[slot])) {
        return false;
    }

    *map = (pack.item_vol[slot] >> 8) & 0x3F;
    *floor = pack.item_vol[slot] & 0xFF;
    return true;
}

// coop-keyring, coop-floorkey: a copy leaving a floor for town, or starting one, drops the floors' keys (LostGateKey). The ring is everyone's, so a key
// goes only as its floor has nobody on it any more, whoever of players 1-6 that is. Where the players elsewhere are is what this copy heard: one copy
// of a group says which keys go (its lowest player's), and every copy drops them on that command's tick (a copy alone: at once). A key kept too long
// fits its own floor alone (KeyFitsHere), and goes as anyone next starts or leaves one.
// DC_COOP_MUTATE=ringdrop (twin): every floor key goes, whoever is on its floor, as retail.
namespace {

void ApplyKeyGone(int player, const NetCommand &command, std::int64_t tick) {
    ITEM_PACK &ring = SharedRing();
    const int  slot = command.b, item = (int) (command.c >> 16);

    if (slot < 103 && ring.item[slot] == item && (std::uint16_t) ring.item_vol[slot] == (std::uint16_t) command.c) {
        ring.item[slot] = -1;
        ring.item_vol[slot] = 0;
        std::fprintf(stderr, "coop-keyring: floor key %d goes, nobody is on its floor (player %d's copy) [link tick %lld]\n", item, player, (long long) tick);
    }
}
[[maybe_unused]] const bool g_key_gone_handler = (NetplaySetCommandHandler(kCmdKeyGone, ApplyKeyGone), true);
COOP_CONST(g_key_gone_handler, "a message handler's id, set once at the start");

} // namespace

// True when this took the call (co-op on).
bool RingLostGateKey(CDngStatusData *) {
    if (!Enabled() || UserStatus == nullptr) {
        return false;
    }
    const int  lead = NetplayGroupResident(); // (0: player 1)
    const bool says = !NetplayNoLockstep() && (!NetplayLinkUp() || OwnPlayer().or_host().slot() == std::max(lead - 1, 0));
    ITEM_PACK &ring = SharedRing();

    for (int i = 0; says && i < 103; i++) {
        if (!FloorKeyItem(ring.item[i])) {
            continue;
        }
        int map = -1, floor = -1;

        KeyFloorOf(ring, i, &map, &floor);
        if (CoopWorldsOthersOnFloor(map, floor) && !Mutated("ringdrop")) {
            std::fprintf(stderr, "coop-keyring: this copy (player %d) keeps floor key %d: a player is on map %d floor %d\n", OwnPlayer().n(), (int) ring.item[i], map, floor);
            continue;
        }
        NetCommand gone;

        gone.kind = kCmdKeyGone;
        gone.b = (std::uint16_t) i;
        gone.c = (std::uint32_t) ring.item[i] << 16 | (std::uint16_t) ring.item_vol[i];
        NetplayQueueCommand(gone);
    }
    UraVisitEnds(says); // coop-oilvisit: a floor's back-half unlock goes by the same rule
    return true;
}

// coopoptions (Jep 11-17): game.coop_own_bags and DC_COOP_OWN_BAGS retired: in co-op every player has a bag of their own.
bool OwnBags() {
    return Enabled();
}

namespace {
// coop-pt1111p (pt1111o's find: player 2's old overlay crashed both copies in town with the old shared bags,
// 0xC0000005 reading 0x4368 in coop_menu.cpp Rows): the party's status, as player 1's overlay reads it (coop_menu.cpp Status) and
// the game keeps it: UserStatus on a floor, the save's own in a town, where UserStatus is null. A partner that shares the party's
// bag and purse reads them there too.
CUserStatus *PartyStatus() {
    if (UserStatus != nullptr) {
        return UserStatus;
    }
    return SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
}
} // namespace

P2Bag &BodyBag();

ITEM_PACK &PartnerPack(coop::MaybePlayer player) {
    return BagNow(player).pack; // (player 1's own the party's, without own bags everyone's: BagNow)
}

ITEM_PACK &PartnerPack(int player) {
    return PartnerPack(coop::PlayerFromWire(player));
}

// coop-six (G1): the bag of the body in scope (CurBody): its player's own (g_bags). What the pickup, purse and bag checks below take, so
// the same code fills each player's own bag in its BodyScope. The player whose bag BodyBag is, for the lines that say who got what.
int BodyBagOwner();

// coop-onepath S4: player 2-6's own bag, made on its first use (JoinerBagAt): one rule for every joiner. DC_COOP_MUTATE=bodybag_partner
// (S4's twin, test_six's): every joiner's in player 2's bag, the old split's one bag (g_bag) put back.
P2Bag &BagOf(coop::MaybePlayer player) {
    const int index = Mutated("bodybag_partner") ? 1 : player.joiner() ? player.get().slot() : 0;

    return JoinerBagAt(index);
}

P2Bag &BagOf(int player) {
    return BagOf(coop::PlayerFromWire(player));
}

static int ThingsOwner(const std::uint8_t (&moved)[kMaxPlayers], int place) {
    return moved[place] != 0 ? moved[place] : place + 1;
}

static int ThingsPlace(const std::uint8_t (&moved)[kMaxPlayers], int player) {
    for (int place = 0; place < kMaxPlayers; place++) {
        if (ThingsOwner(moved, place) == player) {
            return place;
        }
    }
    return player - 1;
}

static void ThingsSwap(std::uint8_t (&moved)[kMaxPlayers], int place) {
    const int in_status = ThingsOwner(moved, 0), in_record = ThingsOwner(moved, place);

    moved[0] = (std::uint8_t) (in_record == 1 ? 0 : in_record);
    moved[place] = (std::uint8_t) (in_status == place + 1 ? 0 : in_status);
}

void BagExchange(CUserStatus &status, P2Bag &record, bool overflow_too) {
    const int place = (int) (&record - g_bags);

    std::swap(status.item_pack, record.pack);
    std::swap(status.money, record.gilda);
    std::swap(status.active_item_vol, record.active_item_vol);
    ThingsSwap(g_things_moved, place);
    if (overflow_too) {
        std::swap(status.overflow_flag, record.overflow);
        ThingsSwap(g_flag_moved, place);
    }
}

// (the record of place c for player: its own by BagOf (the bodybag_partner twin's one bag), another's by number)
static P2Bag &PlaceRecord(int place, int player) {
    return place == player - 1 ? BagOf(player) : JoinerBagAt(place);
}

BagPlace BagNow(coop::MaybePlayer player) {
    const int    number = player.joiner() ? player.get().slot() + 1 : 1;
    const bool   own = OwnBags();
    const int    things = own ? ThingsPlace(g_things_moved, number) : 0;
    const int    flag = own ? ThingsPlace(g_flag_moved, number) : 0;
    CUserStatus *status = PartyStatus();
    ITEM_PACK     &pack = things == 0 ? status->item_pack : PlaceRecord(things, number).pack;
    std::uint16_t &gilda = things == 0 ? status->money : PlaceRecord(things, number).gilda;
    std::int32_t(&vol)[3] = things == 0 ? status->active_item_vol : PlaceRecord(things, number).active_item_vol;
    std::int32_t &overflow = flag == 0 ? status->overflow_flag : PlaceRecord(flag, number).overflow;

    return BagPlace{pack, gilda, vol, overflow};
}

BagPlace BagNow(int player) {
    return BagNow(coop::PlayerFromWire(player));
}

P2Bag *BagRecordNow(int player, bool make) {
    if (player < 1 || player > kMaxPlayers) {
        return nullptr;
    }
    const int place = ThingsPlace(g_things_moved, player);

    if (place == 0) {
        return nullptr;
    }
    if (place != player - 1) {
        return &JoinerBagAt(place);
    }
    return make ? OwnBagOf(player) : MadeBagOf(player);
}

int StatusBagPlayer() {
    return ThingsOwner(g_things_moved, 0);
}

int PlayerOfRecord(const P2Bag &record) {
    return (int) (&record - g_bags) + 1;
}

// The player of the body in scope: the one place the scoped forms below ask (BodyBag, PartnerPack() ...).
static coop::MaybePlayer ScopePlayer() {
    return coop::BodyPlayerNo();
}

P2Bag &BodyBag() {
    return BagOf(ScopePlayer());
}

int BodyBagOwner() {
    return (int) (&BodyBag() - g_bags) + 1;
}

// (R3 S4: each by player, player 1's the party's own purse and pack)
int PartnerGilda(coop::MaybePlayer player) {
    return BagNow(player).gilda;
}

int PartnerGilda(int player) {
    return PartnerGilda(coop::PlayerFromWire(player));
}

std::int32_t *PartnerActiveItemVol(coop::MaybePlayer player) {
    return BagNow(player).active_item_vol;
}

void PartnerGold(coop::MaybePlayer player, int amount) {
    if (amount <= 0) {
        return;
    }

    std::uint16_t &gilda = BagNow(player).gilda;

    gilda = (std::uint16_t) std::min(kMostGilda, gilda + amount);
    if (OwnBags() && player.joiner()) {
        std::printf("coop-inv: P%d gilda +%d = %d\n", player.get().slot() + 1, amount, (int) gilda);
    }
}

void PartnerGold(int player, int amount) {
    PartnerGold(coop::PlayerFromWire(player), amount);
}

std::int32_t *PartnerActiveItemVol(int player) {
    return PartnerActiveItemVol(coop::PlayerFromWire(player));
}

// coop: gaps2
void PartnerSetGilda(coop::MaybePlayer player, int gilda) {
    gilda = std::clamp(gilda, 0, kMostGilda);

    BagNow(player).gilda = (std::uint16_t) gilda;
}

void PartnerSetGilda(int player, int gilda) {
    PartnerSetGilda(coop::PlayerFromWire(player), gilda);
}

bool PartnerKeeps(coop::MaybePlayer player, int item) {
    // (player 1 keeps nothing apart: his bag is the party's, where the game puts what he takes)
    return player.joiner() && OwnBags() && BagItem(item) && !StoryItem(item);
}

bool PartnerKeeps(int player, int item) {
    return PartnerKeeps(coop::PlayerFromWire(player), item);
}

int PartnerCheckItemGet(coop::MaybePlayer player, int item) {
    if (PartnerKeeps(player, item)) {
        return HasRoom(BagNow(player).pack) ? 0 : 1;
    }

    return ((CDngStatusData *) UserStatus)->CheckItemGet(item);
}

int PartnerCheckItemGet(int player, int item) {
    return PartnerCheckItemGet(coop::PlayerFromWire(player), item);
}

bool PartnerGetItem(coop::MaybePlayer player, int item, int volume, bool message) {
    if (!PartnerKeeps(player, item) || !HasRoom(BagNow(player).pack)) {
        return false;
    }
    const BagPlace bag = BagNow(player);

    if (!Put(bag.pack, item, volume >= 0 ? volume : ItemDataToHaveCopy(item))) {
        return false;
    }

    if (message) {
        MessageBy by(player); // coop-itemprompt: on its own screen only
        ItemGetMes(item, -1, 0x96, 0);
        DngMessMan.hide_timer = 0x96;
        SndSePlay(SE_ITEM_GET, -1, 0);
    }

    std::printf("coop-inv: P%d bag gets item %d, now %d of it, %d/%d carried\n", player.get().slot() + 1, item, Held(bag.pack, item),
                Carried(bag.pack), bag.pack.num);
    return true;
}

bool PartnerGetItem(int player, int item, int volume, bool message) {
    return PartnerGetItem(coop::PlayerFromWire(player), item, volume, message);
}

// The body in scope's (BodyPlayer), for the callers inside its step (and coop_town.cpp's, until Lane C's S7): each the player's own above.
ITEM_PACK &PartnerPack() {
    return PartnerPack(ScopePlayer());
}

int PartnerGilda() {
    return PartnerGilda(ScopePlayer());
}

std::int32_t *PartnerActiveItemVol() {
    return PartnerActiveItemVol(ScopePlayer());
}

void PartnerGold(int amount) {
    PartnerGold(ScopePlayer(), amount);
}

void PartnerSetGilda(int gilda) {
    PartnerSetGilda(ScopePlayer(), gilda);
}

bool PartnerKeeps(int item) {
    return PartnerKeeps(ScopePlayer(), item);
}

int PartnerCheckItemGet(int item) {
    return PartnerCheckItemGet(ScopePlayer(), item);
}

bool PartnerGetItem(int item, int volume, bool message) {
    return PartnerGetItem(ScopePlayer(), item, volume, message);
}

// A joiner's own bag (players 2-6, made on its first use: a star copy's has no seat to seed it), or null for player 1 (the game's pack).
P2Bag *MadeBagOf(int player) {
    return player >= 2 && player <= kMaxPlayers && g_bags[player - 1].seeded ? &g_bags[player - 1] : nullptr;
}

P2Bag *OwnBagOf(coop::MaybePlayer player) {
    return player.joiner() ? &JoinerBagAt(player.get().slot()) : nullptr;
}

P2Bag *OwnBagOf(int player) {
    return OwnBagOf(coop::PlayerFromWire(player));
}

void PartnerOverflowSet(int player) {
    if (player >= 2 && player <= kMaxPlayers) {
        const BagPlace bag = BagNow(player);

        bag.overflow = 1;
        std::printf("coop-inv: P%d's bag is past its room: overflow %d %d %d, her menu asks the throw-away\n", player, (int) bag.pack.item[bag.pack.num],
                    (int) bag.pack.item[bag.pack.num + 1], (int) bag.pack.item[bag.pack.num + 2]);
    }
}

// A bag item in one of the three slots past the bag's size: retail's CheckItemThrow (battlemenu.cpp) for this bag.
static bool PastRoom(const ITEM_PACK &pack) {
    for (int i = pack.num; i < pack.num + 3 && i < 103; i++) {
        if (pack.item[i] >= ITEM_DUNGEON_START) {
            return true;
        }
    }
    return false;
}

// A throw-away is pending while the flag is up or the bag holds items past its room: retail takes the flag as the menu opens
// (movechara) and its throw-away page sets it again (BattleMenuInit), and only the throw sends the items past the room away, so
// between the two (a resync or a save in those ticks, a menu a resync closes) the slots past the room are what is left of it.
bool PartnerOverflowPending(int player) {
    if (player < 2 || player > kMaxPlayers) {
        return false;
    }
    const BagPlace bag = BagNow(player);

    return bag.overflow != 0 || PastRoom(bag.pack);
}

void PartnerOverflowTake(int player) {
    if (player >= 2 && player <= kMaxPlayers) {
        BagNow(player).overflow = 0;
    }
}

// The things of the body in scope's bag, where they are now (player 1's body has none of its own to the panel: its scratch record, as before).
static BagPlace BodyPlace() {
    if (const coop::MaybePlayer player = ScopePlayer(); player.joiner()) {
        return BagNow(player);
    }
    P2Bag &scratch = BodyBag();

    return BagPlace{scratch.pack, scratch.gilda, scratch.active_item_vol, scratch.overflow};
}

int BagItems(int *out, int max) {
    const ITEM_PACK &pack = BodyPlace().pack; // (the panel's body's own: coop-onepath S4, was player 2's)
    int              count = 0;

    for (int i = 0; i < pack.num && i < 103 && count < max; i++) {
        int item = pack.item[i];

        if (BagItem(item) && std::find(out, out + count, item) == out + count) {
            out[count++] = item;
        }
    }

    for (int k = 0; k < 3 && count < max; k++) {
        int item = pack.quick_item_slot[k];

        if (BagItem(item) && pack.quick_item_qty[k] > 0 && std::find(out, out + count, item) == out + count) {
            out[count++] = item;
        }
    }

    return count;
}

int BagCount(int item) {
    return Held(BodyPlace().pack, item);
}

// coop-foldbags (v0.3 same rules: one path for every sender): the field send (Select with Square, the bag screen's Select) took its
// receiver, its bags and its words two ways: player 2's bag or the body in scope's, the receiver's name from a two-name table ("Sent
// Bread to Xiao" whoever played her, "Toan's bag is full" whoever played him) and its logs' other player by the two-player rule OtherOf (player 3's
// "P3->P0"), with a second log line for players 3-6 alone. Now the receiver is SendReceiver's (the one rule the send list's old
// commands read), each side's bag its player's own (player 1 the game's pack, every other player OwnBagOf), its words the receiver's
// shown name (NetplayShownName, as every notice of ours), and one log line for every sender.
// DC_COOP_MUTATE=send_two_names (twin): the two-name table's words, as before.
namespace {
int SendReceiver(int sender);
bool Elsewhere(int player);
} // namespace

Send SendItem(coop::MaybePlayer from, int item) {
    return SendItem(coop::PlayerToWire(from), item); // (the send's commands carry the number)
}

Send SendItem(int from, int item) {
    SoundOwner  sound(from); // coop-menuse: the sender's refuse
    const int   to = SendReceiver(from);
    std::string to_name = Mutated("send_two_names") ? kPlayerNames[from == 1 ? 1 : 0] : NetplayShownName(coop::PlayerFromWire(to));

    if (!OwnBags() || from < 1 || from > kMaxPlayers) {
        return Send::kOff;
    }

    if (item < ITEM_DUNGEON_START) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        Notice("Nothing to send");
        std::printf("coop-inv: send P%d->P%d refused: no item picked\n", from, to);
        return Send::kNone;
    }

    if (!BagItem(item) || StoryItem(item)) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        Notice(Name(item) + " stays with " + NetplayShownName(coop::kHost)); // (D8: the story's owner, player 1, by name)
        std::printf("coop-inv: send P%d->P%d item %d refused: a story item\n", from, to, item);
        return Send::kStory;
    }

    // (each side's bag where it is now: BagNow)
    const BagPlace source_bag = BagNow(from), target_bag = BagNow(to);
    ITEM_PACK     &source = source_bag.pack;
    ITEM_PACK     &target = target_bag.pack;
    std::int32_t  *source_vol = source_bag.active_item_vol;
    // (the game's player's quick slot is in its hand: the game's own count, DelActiveItem)
    const bool     in_hand = &source == &UserStatus->item_pack && from == std::max(ResidentPlayer(), 1);

    if (Held(source, item) <= 0) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        std::printf("coop-inv: send P%d->P%d item %d refused: none to send\n", from, to, item);
        return Send::kNone;
    }

    // pt4-sendlist: a receiver in another world: the item leaves for its world (kWhatGive), which puts it or sends it back.
    if (Elsewhere(to)) {
        const int uses = Take(source, source_vol, item, in_hand);

        if (!CoopWorldsGiveSend(to, item, uses < 0 ? ItemDataToHaveCopy(item) : uses, from, false)) {
            Put(source, item, uses < 0 ? ItemDataToHaveCopy(item) : uses); // (none can go now: kept)
            SndSePlay(MENU_SOUND_REFUSE, -1, 0);
            return Send::kNone;
        }
        SndSePlay(SE_ITEM_GET, -1, 0);
        Notice("Sent " + Name(item) + " to " + to_name);
        std::printf("coop-inv: send P%d->P%d item %d at link tick %lld: on its way to another world\n", from, to, item, (long long) NetplayLinkTick());
        return Send::kSent;
    }

    // A full bag refuses before anything leaves the sender (the invfull twin skips the check).
    if (!HasRoom(target)) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        Notice(to_name + "'s bag is full");
        std::printf("coop-inv: send P%d->P%d item %d refused: the bag is full (%d/%d)\n", from, to, item, Carried(target), target.num);
        return Send::kFull;
    }

    int volume = Take(source, source_vol, item, in_hand);

    if (volume < 0) {
        volume = ItemDataToHaveCopy(item);
    }

    Put(target, item, volume);

    // The invdesync twin: player 2's copy alone gives one more, which only the bag's part of the
    // checksum sees.

    SndSePlay(SE_ITEM_GET, -1, 0);
    Notice("Sent " + Name(item) + " to " + to_name);
    std::printf("coop-inv: send P%d->P%d item %d (uses %d) at link tick %lld: sent; P%d has %d, P%d has %d (\"Sent %s to %s\")\n", from, to, item,
                volume, (long long) NetplayLinkTick(), from, Held(source, item), to, Held(target, item), Name(item).c_str(), to_name.c_str());
    return Send::kSent;
}

bool BagScreenSendOn() {
    return OwnBags();
}

namespace {

// coop-sendguard: a refused send's line in the help box, in the game's own window (BagScreenHelp): the player whose bag
// was full and the cursor it was refused at. Each copy's own (the sender's screen), outside the state set; the Send line
// comes back when the cursor moves.
int g_full_to = 0;
COOP_LOCAL(g_full_to, "the sender's screen's refused-send line");
int g_full_cursor = -1;
COOP_LOCAL(g_full_cursor, "the sender's screen's refused-send line");

// coop-sendguard: a send's command on its way (the owner's copy alone): its slot, so a second Select on it before its tick
// is refused at once rather than heard as a send.
int g_give_slot = -1;
COOP_LOCAL(g_give_slot, "the owner's copy's send on its way");

// coop-six5 (M5): the player whose pack the party status holds now (StatusBagPlayer: what BagExchange noted, so every swap there is counts).
// DC_COOP_MUTATE=statuspack_p2 (twin): 2 for any swap, as before.
int StatusPackPlayer() {
    const int held = StatusBagPlayer();

    return held != 1 && Mutated("statuspack_p2") ? 2 : held;
}

// The bag a player keeps, where it lies now (BagNow); null for no player.
ITEM_PACK *PlayerPack(CUserStatus *, coop::MaybePlayer player) {
    return player.has() ? &BagNow(player).pack : nullptr;
}

ITEM_PACK *PlayerPack(CUserStatus *status, int player) {
    return PlayerPack(status, coop::PlayerFromWire(player));
}

int SessionPlayers(int out[kMaxPlayers]);

// Who a player's send goes to with no list (two players; the field's Select with Square; an old command with no receiver: the sendguard_poke
// twin): player 1, and player 1's the lowest other player in the game (pt4-sendlist: was player 2 by number, there or not).
// DC_COOP_MUTATE=session_lockstep_only (twin): player 2's, as before.
int SendReceiver(int sender) {
    int       players[kMaxPlayers];
    const int count = SessionPlayers(players);

    // (one in this copy's world first, alike on every copy of it: the field's send is decided in the lockstep)
    for (int pass = 0; pass < 2 && sender == 1 && !Mutated("session_lockstep_only"); pass++) {
        for (int i = 0; i < count; i++) {
            if (players[i] != 1 && (pass == 1 || !Elsewhere(players[i]))) {
                return players[i];
            }
        }
    }
    return sender == 1 ? 2 : 1; // pair: no other player listed (the old rule)
}

// pt4-sendlist: player plays in another world than this copy's (apart: not in this lockstep, not a test seat this copy plays): a send to it
// goes to its world (kWhatGive), which puts it, as a revive from apart does; this copy's view of its bag is not written. Before, the send wrote
// that view, which the apart slot sync carries for players 1 and 2 alone (a later player's bag only from its own copy): player 1's send to
// player 3 apart never reached player 3. DC_COOP_MUTATE=give_elsewhere_mirror (twin): written here, as before.
// pt6c-send (Jep's playtest 6c: player 1's Repair Powder sent to player 2 apart never reached her): this copy's own player is OwnPlayer, kept
// through the split; LinkPlayer is nobody apart (the link down), so on player 2's copy apart its own player read as elsewhere and the give
// that came to it (InventoryGiveHeard) was left to "its own world": no copy put it. Every receiver 2-6 apart, and a full bag's send back.
// DC_COOP_MUTATE=give_link_player (twin): LinkPlayer, as before.
bool Elsewhere(int player) {
    const coop::MaybePlayer own = Mutated("give_link_player") ? coop::LinkPlayer() : coop::OwnPlayer();

    return (NetplayLinkUp() || CoopWorldsPairApart()) && own != coop::PlayerFromWire(player) && !NetplayCopySteps(coop::PlayerFromWire(player)) && !NetplaySeatInSession(coop::PlayerFromWire(player)) &&
           !Mutated("give_elsewhere_mirror");
}

// coop-sendtarget's test seat, coop-six's seats too: DC_COOP_TEST_SEATS (netplay.cpp's one reading of it). A seat N of 3-6 is in
// the session played ("N=1": a body and pads) or listed ("N=Name[:full]": a bag of the party's size, empty or full of Bread, and
// that name), on every copy alike: its bag (g_bags, save6) and its row in the send list are what a linked player's would be.

// coop-sendtarget (Jep 11-18, design for three): the players in the session by number, 1 up. Unlinked and not apart, player 1 and the test
// seats (coop-onepath S4: was players 1 and 2 by the game's two ports: no copy plays two players unlinked since the split screen's panes). pt4-sendlist (Jep's playtest 4 #9): linked or apart, every
// player in the game wherever it plays (NetplayPlayerInGame: this lockstep, or apart in a group of its own), the same list on every copy,
// and every test seat. It was players 1 and 2 by number and 3-6 only in this copy's lockstep: player 1 apart from the joiners' group listed
// player 2 alone ("Send to P2."), the joiners all three. DC_COOP_MUTATE=session_lockstep_only (twin): as before.
int SessionPlayers(int out[kMaxPlayers]) {
    int        count = 0;
    const bool game = (NetplayLinkUp() || CoopWorldsPairApart()) && !Mutated("session_lockstep_only");

    for (const coop::PlayerNum who : coop::Players()) {
        // coop-six: every test seat in the session; coop-six5 (M5): and every joiner with a copy of its own in the lockstep.
        const bool              before = who == coop::kHost || NetplaySeatInSession(who) || NetplayCopyPlays(who);
        const bool              joined = NetplayPlayerListed(who);

        if (game ? joined || NetplaySeatInSession(who) : before) {
            out[count++] = coop::PlayerToWire(who);
        }
    }
    // (said as it changes, the rows' numbers: every copy's list of the players in the game)
    COOP_LOCAL_FN(log) static std::string said;
    std::string        line;

    COOP_TEST_TRACE_RESET(said, std::string());
    for (int i = 0; i < count; i++) {
        line += " " + std::to_string(out[i]);
    }
    if (line != said) {
        said = line;
        std::fprintf(stderr, "coop-inv: the players in the game on this copy:%s\n", line.c_str());
    }
    return count;
}

// The name a player's profile shows (the lobby's, as the join notices name it), "P<n>" when it has none: draw only.
std::string ShownName(int player) {
    std::string name = NetplayPlayerName(coop::PlayerFromWire(player)); // (coop-samerules: the one name rule, test seats too)

    return name.empty() ? "P" + std::to_string(player) : name;
}

CUserStatus *SendStatus() {
    // (coop-stage4: in a town the party status is the save's dungeon status, UserStatus a floor's)
    return UserStatus != nullptr ? UserStatus : mode == 2 && SaveData != nullptr ? reinterpret_cast<CUserStatus *>(SaveData->GetDngStatus()) : nullptr;
}

void SayFull(int receiver, int cursor) {
    g_full_to = receiver;
    g_full_cursor = cursor;
}

} // namespace

namespace {

// The item a bag screen send may take from the slot (logged when none), -1 none.
int SendableAt(const ITEM_PACK *pack, int slot) {
    int item = slot >= 0 && slot < pack->num && slot < 103 ? pack->item[slot] : -1;

    if (item < ITEM_DUNGEON_START) {
        std::printf("coop-inv: bag screen send refused: slot %d is empty\n", slot);
        return -1;
    }

    if (!BagItem(item) || StoryItem(item)) {
        std::printf("coop-inv: bag screen send item %d refused: a story item\n", item);
        return -1;
    }
    return item;
}

// The pack a send to the receiver lands in, as every copy holds it outside the menu's view (PlayerPack); the receiver's own bag record
// when there is no party status.
ITEM_PACK *ReceiverPack(int receiver) {
    CUserStatus *status = SendStatus();
    ITEM_PACK   *pack = status != nullptr ? PlayerPack(status, receiver) : nullptr;

    return pack != nullptr ? pack : &BagOf(receiver).pack;
}

// The send itself, to the receiver chosen (the other player with two; the list's pick with more).
bool SendTo(ITEM_PACK *pack, int slot, int item, int receiver) {
    ITEM_PACK *other = ReceiverPack(receiver);
    const bool local = (FullMenuRunsLocalFor(coop::LinkPlayer()) || CoopTownMenuRunsLocalHere(coop::LinkPlayer()));
    const bool elsewhere = Elsewhere(receiver); // (pt4-sendlist: its own world decides its room, kWhatGive)

    // A full bag refuses before anything leaves the sender, as retail's pickup does (CDngStatusData::CheckItemGet: the bag's
    // count against its room, whatever it already holds of the item). Said in the menu's own help box (coop-sendguard: the
    // caption under the other bar drew over the game's menu; DC_COOP_MUTATE=sendguard_caption, twin: the caption, as before).
    if (!elsewhere && !HasRoom(*other)) {
        if (Mutated("sendguard_caption")) {
            Notice("The other bag is full");
        } else {
            SayFull(receiver, slot);
        }
        std::printf("coop-inv: bag screen send item %d refused: player %d's bag is full (%d/%d)\n", item, receiver, Carried(*other), other->num);
        std::fflush(stdout);
        return false;
    }

    if (local && slot == g_give_slot) {
        std::printf("coop-inv: bag screen send item %d refused: slot %d's send is on its way\n", item, slot);
        return false;
    }

    int volume = pack->item_vol[slot];

    // coop-bagsendlocal (Jep's 11-04 pack 8 playtest: P2 sent a Repair Powder to P1 and the copies went out of sync): a local
    // menu runs on its owner's copy alone, and only its writes to the party status reach every copy. The other bag lies outside
    // the status (a bag record; his, under her view), so the send is a command (kCmdGive) every copy applies on one tick.
    // coop-sendguard: the whole send is that command: the room looked at, the slot emptied and the item put on its tick
    // (InventoryApplyGive), one decision on every copy. The menu's own clearing of the slot was a poke of its own, applied after
    // the give whatever it found, so a bag filled between the press and the tick sent the item back to a full sender: lost.
    // DC_COOP_MUTATE=sendguard_poke (twin): the slot cleared here, as a poke, and the give only puts, as before.
    // (coop-stage4: a town menu run local too)
    if (local) {
        NetCommand command;
        const bool poke = Mutated("sendguard_poke");

        command.kind = kCmdGive;
        command.a = (std::uint8_t) (poke ? 0 : receiver);
        command.b = (std::uint16_t) item;
        command.c = (std::uint32_t) (std::uint16_t) volume | (poke ? 0u : (std::uint32_t) (slot + 1) << 16);
        NetplayQueueCommand(command);
        if (poke) {
            pack->item[slot] = -1;
            pack->item_vol[slot] = 0;
        } else {
            g_give_slot = slot;
        }
        std::printf("coop-inv: bag screen send item %d (uses %d) from slot %d at tick %d: on its way to player %d\n", item, volume, slot, g_ticks, receiver);
    } else if (elsewhere) {
        if (!CoopWorldsGiveSend(receiver, item, volume, StatusPackPlayer(), false)) {
            std::printf("coop-inv: bag screen send item %d refused: player %d's world cannot be reached now\n", item, receiver);
            return false;
        }
        pack->item[slot] = -1;
        pack->item_vol[slot] = 0;
        std::printf("coop-inv: bag screen send item %d (uses %d) from slot %d at tick %d: on its way to player %d in another world\n", item, volume, slot,
                    g_ticks, receiver);
    } else {
        Put(*other, item, volume);
        pack->item[slot] = -1;
        pack->item_vol[slot] = 0;
        std::printf("coop-inv: bag screen send item %d (uses %d) from slot %d at tick %d: sent; shown bag has %d, other bag has %d\n", item, volume,
                    slot, g_ticks, Held(*pack, item), Held(*other, item));
    }
    g_full_to = 0;
    std::fflush(stdout); // a test stops the copies soon after (the log's stdout part)
    return true;
}

// coop-sendtarget (Jep 11-18: with 2 players Select sends at once; with 3+ Select opens a small target list of the other
// players by profile name, a full bag greyed, Cancel backs out): the list, in the Items page's own help box (the game's window:
// BagScreenHelp lays it out, a row per other player, retail's hand at the cursor's row), on the menu's copy alone (draw and
// menu state, outside the state set: the send it ends in is the command every copy applies). Open while the board's cursor
// stays on the item it was opened for.
struct SendList {
    bool        open = false;
    int         slot = -1;
    int         item = -1;
    int         cursor = 0;
    int         count = 0;
    int         players[kMaxPlayers] = {};
    std::string names[kMaxPlayers];
};

SendList g_list;
COOP_LOCAL(g_list, "the send list on the menu's copy alone (draw and menu state; the send is a command)");

bool RowFull(int player) {
    return !Elsewhere(player) && !HasRoom(*ReceiverPack(player)); // (pt4-sendlist: a player in another world: its world says, kWhatGive)
}

void ListClose(const char *why) {
    if (g_list.open) {
        g_list.open = false;
        std::fprintf(stderr, "coop-inv: send list closed: %s (copy of player %d)\n", why, coop::OwnPlayer().n());
        std::fflush(stderr);
    }
}

} // namespace

bool BagScreenSend(ITEM_PACK *pack, int slot) {
    if (!OwnBags() || pack == nullptr || InBagRecord(pack) || Mutated("bagsend")) { // (a pack shown from a bag record, outside the status: none to send)
        return false;
    }

    const int item = SendableAt(pack, slot);

    if (item < 0) {
        return false;
    }

    // The bag shown is its owner's (the game's pack under the menu's view), the other bag the receiver's.
    const int sender = StatusPackPlayer(); // (coop-six5 M5: players 3-6 from their own menu)
    int       players[kMaxPlayers];
    const int count = SessionPlayers(players);

    if (count <= 2) {
        return SendTo(pack, slot, item, SendReceiver(sender));
    }

    // Three players or more: the list of the others, its cursor on the first with room. DC_COOP_MUTATE=sendtarget_first (twin):
    // sent at once to the first other player, as before the list.
    g_list = SendList{};
    for (int i = 0; i < count; i++) {
        if (players[i] != sender) {
            g_list.players[g_list.count] = players[i];
            g_list.names[g_list.count] = ShownName(players[i]);
            g_list.count++;
        }
    }
    if (Mutated("sendtarget_first")) {
        return SendTo(pack, slot, item, g_list.players[0]);
    }
    while (g_list.cursor + 1 < g_list.count && RowFull(g_list.players[g_list.cursor])) {
        g_list.cursor++;
    }
    if (RowFull(g_list.players[g_list.cursor])) {
        g_list.cursor = 0;
    }
    g_list.open = true;
    g_list.slot = slot;
    g_list.item = item;

    std::string rows;

    for (int i = 0; i < g_list.count; i++) {
        rows += (i != 0 ? ", " : "") + std::string("player ") + std::to_string(g_list.players[i]) + " '" + g_list.names[i] + "'" +
                (RowFull(g_list.players[i]) ? " (full)" : "");
    }
    std::fprintf(stderr, "coop-inv: send list opened for item %d from slot %d by player %d: %s; cursor on player %d (copy of player %d)\n", item, slot,
                 sender, rows.c_str(), g_list.players[g_list.cursor], coop::OwnPlayer().n());
    std::fflush(stderr);
    return true;
}

int BagScreenTargetsStep(int pressed, int *sound) {
    *sound = -1;
    if (!g_list.open) {
        return 0;
    }
    if (MenuItemPackPt == nullptr || ItemMenuMode.mode != ITEM_MENU_BOARD || ItemMenuMode.board.page != BOARD_PAGE_ITEM ||
        ItemMenuMode.board.cursor != g_list.slot || MenuItemPackPt->item[g_list.slot] != g_list.item) {
        ListClose("the cursor's item changed");
        return 0;
    }

    if ((pressed & (kTargetsUp | kTargetsDown)) != 0) {
        g_list.cursor = (g_list.cursor + ((pressed & kTargetsUp) != 0 ? g_list.count - 1 : 1)) % g_list.count;
        *sound = MENU_SOUND_CURSOR;
        std::fprintf(stderr, "coop-inv: send list cursor on player %d (copy of player %d)\n", g_list.players[g_list.cursor], coop::OwnPlayer().n());
        return 1;
    }
    if ((pressed & kTargetsCancel) != 0) {
        *sound = MENU_SOUND_REFUSE; // (retail's Circle out of the menu's own question, ITEM_MENU_STATE_POWERUP_CONFIRM)
        ListClose("Circle");
        return 1;
    }
    if ((pressed & kTargetsPick) != 0) {
        const int receiver = g_list.players[g_list.cursor];

        if (RowFull(receiver)) {
            *sound = MENU_SOUND_REFUSE;
            std::fprintf(stderr, "coop-inv: send list: player %d's bag is full, its row greyed: refused (copy of player %d)\n", receiver, coop::OwnPlayer().n());
            return 1;
        }
        ListClose("Cross");

        const bool sent = SendTo(MenuItemPackPt, g_list.slot, g_list.item, receiver);

        *sound = sent ? MENU_SOUND_CONFIRM : MENU_SOUND_REFUSE;
        return sent ? 2 : 1;
    }
    return 1;
}

bool InventoryTestGive(int receiver, int item, bool send, bool linked) {
    CUserStatus *status = SendStatus();
    ITEM_PACK   *pack = status != nullptr ? PlayerPack(status, coop::OwnPlayer().or_host().slot() + 1) : nullptr;

    if (pack == nullptr || !send) {
        return pack != nullptr && Put(*pack, item, ItemDataToHaveCopy(item));
    }
    const auto end = std::begin(pack->item) + std::clamp((int) pack->num, 0, 103);
    const auto at = std::find(std::begin(pack->item), end, (s16) item);

    if (linked && at != end) { // (as a menu that runs local sends: the command every copy of the group applies on one tick, InventoryApplyGive)
        const int  slot = (int) (at - std::begin(pack->item));
        NetCommand command;

        command.kind = kCmdGive;
        command.a = (std::uint8_t) receiver;
        command.b = (std::uint16_t) item;
        command.c = (std::uint32_t) (std::uint16_t) pack->item_vol[slot] | (std::uint32_t) (slot + 1) << 16;
        NetplayQueueCommand(command);
        return true;
    }
    return at != end && SendTo(pack, (int) (at - std::begin(pack->item)), item, receiver);
}

const char *InventoryGiveHeard(int receiver, int item, int uses, int sender, bool back, std::uint32_t gift) {
    CUserStatus *status = SendStatus();
    ITEM_PACK   *to = status != nullptr && OwnBags() && receiver >= 1 && receiver <= kMaxPlayers ? PlayerPack(status, receiver) : nullptr;
    const bool   here = to != nullptr && !Elsewhere(receiver);
    const Gift   put = here ? ItemsGift(receiver, gift, item, [&] { return Put(*to, item, uses); }) : Gift::Full;
    // coop-waitingsave: no room. Its giver in this world too: into their bag on this tick (a word back went to players elsewhere alone, so to nobody);
    // no room there either, or it is back already: it waits for its giver's bag, as any other thing without room, also over a save (ItemsWaiting).
    // DC_COOP_MUTATE=gift_full_lost (twin): lost, as before.
    const bool   no_room = here && put == Gift::Full, full = no_room && !Mutated("gift_full_lost");
    ITEM_PACK   *from = full && !back && sender >= 1 && sender <= kMaxPlayers && sender != receiver && !Elsewhere(sender) ? PlayerPack(status, sender) : nullptr;
    const bool   returned = from != nullptr && ItemsGift(sender, gift, item, [&] { return Put(*from, item, uses); }) != Gift::Full;
    const bool   sent = no_room && !returned && !back && from == nullptr && CoopWorldsGiveSend(sender, item, uses, receiver, true);
    // (a word back that cannot be sent now: it waits for its giver here, known to this copy, and they hear of it as of any other thing)
    const bool   waits = full && !returned && !sent && ItemsGiftWaits(back ? receiver : sender, gift, item, uses);
    const char  *how = to == nullptr        ? "no bag for it here"
                       : !here              ? "not this world's player: its own world puts it"
                       : put == Gift::Had   ? "already given: nothing put"
                       : put == Gift::Put   ? (back ? "back in the sender's bag" : "put in its bag")
                       : returned             ? "its bag is full: back in the sender's bag"
                       : sent                 ? "its bag is full: sent back"
                       : waits                ? (back || from != nullptr ? "no room in either bag: it waits for the sender's" : "its bag is full and the sender's world cannot be reached: it waits for the sender's")
                       : back                 ? "lost: the sender's bag is full too"
                                              : "lost: its bag is full and the sender's world cannot be reached";

    std::printf("coop-inv: player %d's item %d (uses %d) from another world for player %d on this copy: %s; P%d holds %d\n", sender, item, uses, receiver,
                how, receiver, to != nullptr ? Held(*to, item) : -1);
    std::fflush(stdout);
    if (back && item == ITEM_REVIVAL_POWDER && OwnPlayer().or_host().slot() + 1 == receiver && put == Gift::Put) {
        DeathMenuPowderCameBack(sender); // coop-staleperson
    }
    return how;
}

// coop-staleperson: a powder is spent only on somebody who is down as it reaches them. The one who uses it goes by a call for help heard up to a minute
// ago (coop_deathmenu's RevivePowderReach); the caller may be up again, or gone and another person in the seat, with the same member. Only the world
// that player plays in knows, so it sends the powder back, as a full bag sends a gift back. DC_COOP_MUTATE=powder_spent_on_the_up (twin): lost, as before.
void InventoryPowderBack(int downed, int reviver, std::uint32_t gift) {
    if (downed < 1 || downed > kMaxPlayers || reviver < 1 || reviver > kMaxPlayers || Elsewhere(downed) || Mutated("powder_spent_on_the_up")) {
        return;
    }
    const int uses = ItemDataToHaveCopy(ITEM_REVIVAL_POWDER);

    // (in this world by the set that steps this tick, NetplayCopySteps, never by this copy's own player: player 1 replaying a group he comes back to has
    // himself alone in his own set, and would send back what the group puts in the bag)
    bool here = !NetplayLinkUp() && !Elsewhere(reviver);

    for (const PlayerNum p : Players()) {
        here = here || (NetplayLinkUp() && p.slot() + 1 == reviver && NetplayCopySteps(p));
    }
    if (here) { // (come here since: every copy puts it on this tick)
        InventoryGiveHeard(reviver, ITEM_REVIVAL_POWDER, uses, downed, true, gift);
        return;
    }
    const bool sent = CoopWorldsGiveSend(reviver, ITEM_REVIVAL_POWDER, uses, downed, true, gift);

    std::printf("coop-inv: player %d's Revival Powder for player %d, who is not down: %s (gift %u)\n", reviver, downed, sent ? "sent back" : "lost: their world cannot be reached",
                gift);
}

bool BagScreenTargetsOpen() {
    return g_list.open;
}

#include "coop/coop_inventory_screen.ipp" // (the bag screen, the HUD slots, the inventory step)
#include "coop/coop_inventory_profilebags.ipp" // (profile bags)
#include "coop/coop_inventory_fishpools.ipp" // (each player's own fishing points)

} // namespace

} // namespace coop
