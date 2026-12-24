// coop-small2 (Jep 11-09, storage option C): the house's storage (the check-in counter's board, CStockItem: 60 items, 30 weapons, 30
// attachments) is the party's one board, and any number of players may use it at once, together or apart.
//
// Retail's counter (shop.cpp ChargeShopKey / ChargeSelectKey / ShopIconMove) changes the storage at five presses: Cross on a storage
// cell (lift; drop; or swap the held record with the cell's), Triangle-take (the cell's record straight into the bag), Triangle-put
// (a bag record into the first free cell, landing as its icon arrives), Circle (a lifted record back to its cell) and Square (sort).
// With C every one of them is a real step of the party's board, never the cursor's working writes:
//   - a PICK-UP (a lift, a take, the cell's half of a swap) claims the cell at the press: it lands, the cell's record leaves the board on
//     every copy and reaches the presser's hand (or bag), or, the cell no longer holding what the presser saw (another's claim landed
//     first), it is refused: the refuse sound, nothing in the hand. Nothing ever shows in a hand and is taken back.
//   - a PUT-DOWN goes at once as one finished move: the record into the cell asked for, or (taken by then) the page's first free cell.
//   - a sort is one move too (retail's Seiton on the board as it then is).
// Together (linked, local menus) the claim and the move are lockstep commands, kCmdStorageClaim and kCmdStorageMove (a weapon's or an
// attachment's record goes first as staged words, then its commit), applied on every copy on one tick: the first to act is the same
// everywhere. Apart the link is down, so the host owns the board: its own presses apply at once (its live slot records carry them),
// another player's go to the host as an ask and land when the host's answer comes back (a pick-up waits that round trip; a put-down
// leaves the hand at once). Nobody else waits on anyone (merge-no-wait). Players by number, any count (the host is player 1).
// DC_COOP_MUTATE=storage_retail (twin): retail's exchanges on the presser's copy, as before (a lift lands at once wherever it was seen).

#include "coop/coop_storage.hpp"
#include "coop/coop_logq.hpp" // coop-loghitch: the log's own writer

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <random>
#include <vector>

#include "itemdata.hpp"
#include "savedata.hpp"
#include "stockitem.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_core.hpp"
#include "coop/coop_fullmenu.hpp"
#include "coop/coop_items.hpp" // coop-netleft: ItemRecordFits
#include "coop/coop_townmenu.hpp"
#include "coop/coop_worlds.hpp" // (CoopWorldsBagDump: the tests' storage lines)
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"
#include "coop/netplay_socket.hpp"
#include "coop/coop_state.hpp"

using namespace coop;

void CoopWorldsSlotRebase(int region, int index); // coop_worlds.cpp: this copy's live-sync baseline of a slot set to what it holds now

namespace {

constexpr int kPageItem = 0, kPageWeapon = 1, kPageAttach = 2; // BOARD_PAGE_* (menu_draw.hpp); also the live sync's storage regions
constexpr int kMaxRecord = sizeof(WEAPON_HAVE);
static_assert(sizeof(WEAPON_HAVE) % 4 == 0 && sizeof(ATTACH_LIST) % 4 == 0);

// The commands' a: the page in bits 0-1; kCmdStorageMove: what in bits 2-3 (0 a put's commit, 1 a staged word, 2 a sort), bit 4 the
// commit takes the staged words (else c is an item's {item, uses}); kCmdStorageClaim: bit 2 the take into the bag, bit 3 a swap (the
// staged words go into the cell). b: the cell (a staged word: its number). c: the value, or the item the claimer saw in the cell.
constexpr int kMoveCommit = 0, kMoveWord = 1, kMoveSort = 2;
// coop-v04-flagbits: each word's bits and fields, one block with its check (coop_bits.hpp).
constexpr int kMoveWhatShift = 2, kClaimPurposeShift = 2;
enum : std::uint8_t { kStoragePage = 3, kMoveWhat = 3 << kMoveWhatShift, kMoveStaged = 0x10 };
COOP_BITS_APART("kCmdStorageMove's a", kStoragePage, kMoveWhat, kMoveStaged);
enum : std::uint8_t { kClaimPurpose = 1 << kClaimPurposeShift, kClaimSwap = 8 };
COOP_BITS_APART("kCmdStorageClaim's a", kStoragePage, kClaimPurpose, kClaimSwap);
// kCmdStorageAsk's b (netplay_cmd.hpp): page | op << 2 | swap << 4 | purpose << 5 | (slot + 1) << 6
enum : std::uint16_t { kAskPage = 3, kAskOp = 3 << 2, kAskSwap = 1 << 4, kAskPurpose = 1 << 5, kAskSlot = 0x7F << 6 };
COOP_BITS_APART("kCmdStorageAsk's b", kAskPage, kAskOp, kAskSwap, kAskPurpose, kAskSlot);

int PageCount(int page) {
    return page == kPageItem ? 60 : 30;
}

int RecordSize(int page) {
    return page == kPageItem ? 4 : page == kPageWeapon ? (int) sizeof(WEAPON_HAVE) : (int) sizeof(ATTACH_LIST);
}

// coop-netleft: a record from another copy is of an item the game has, of its page's kind.
bool RecordFits(int page, const void *data) {
    return ItemRecordFits(page == kPageItem ? RecordKind::Item : page == kPageWeapon ? RecordKind::Weapon : RecordKind::Attachment, data, (std::size_t) RecordSize(page),
                          "a storage record");
}

const char *PageName(int page) {
    return page == kPageItem ? "item" : page == kPageWeapon ? "weapon" : "attachment";
}

CStockItem *Board() {
    return SaveData != nullptr ? SaveData->GetStockItem() : nullptr;
}

int CellItem(const CStockItem *board, int page, int slot) {
    return page == kPageItem ? board->dungeon_items[slot] : page == kPageWeapon ? board->weapons[slot].item_no : board->attachments[slot].item_no;
}

bool Empty(int item) {
    return item < ITEM_ATTACH_START;
}

void ReadCell(const CStockItem *board, int page, int slot, void *out) {
    if (page == kPageItem) {
        const std::int16_t pair[2] = {board->dungeon_items[slot], board->dungeon_item_vols[slot]};
        std::memcpy(out, pair, 4);
    } else if (page == kPageWeapon) {
        std::memcpy(out, &board->weapons[slot], sizeof(WEAPON_HAVE));
    } else {
        std::memcpy(out, &board->attachments[slot], sizeof(ATTACH_LIST));
    }
}

void WriteCell(CStockItem *board, int page, int slot, const void *in) {
    if (page == kPageItem) {
        std::int16_t pair[2];
        std::memcpy(pair, in, 4);
        board->dungeon_items[slot] = pair[0];
        board->dungeon_item_vols[slot] = pair[1];
    } else if (page == kPageWeapon) {
        std::memcpy(&board->weapons[slot], in, sizeof(WEAPON_HAVE));
    } else {
        std::memcpy(&board->attachments[slot], in, sizeof(ATTACH_LIST));
    }
}

void ClearCell(CStockItem *board, int page, int slot) {
    std::uint8_t none[kMaxRecord] = {};

    WriteCell(board, page, slot, none); // (retail's take leaves 0 there too)
}

int RecordItem(int page, const void *data) {
    std::int16_t item;

    std::memcpy(&item, data, 2); // (every record starts with its item_no)
    return item;
}

// What lands for this copy's own player: the counter's next step takes it.
struct Event {
    bool         granted = false;
    int          page = 0, slot = 0, purpose = 0;
    std::uint8_t data[kMaxRecord] = {};
};
std::deque<Event> g_events;
COOP_LOCAL(g_events, "what lands for this copy's own player (its counter's next step takes it)");
int               g_waiting = 0; // this copy's player's claims out, not landed
COOP_LOCAL(g_waiting, "this copy's player's claims out, not landed");

// Each player's staged words (together, every copy alike), fixed records so the state set carries them and the checksum compares
// them (R2 5c, Jep 11-27: vectors before, in neither). size: the words staged (the highest word staged, plus one).
struct Stage {
    std::uint32_t words[kMaxRecord / 4] = {};
    int           size = 0;

    void clear() { *this = Stage{}; }
};
Stage g_stage[kMaxPlayers + 1];
COOP_SHARED(g_stage);

void Said(const char *line) {
    CoopLogWrite(stderr, line, std::strlen(line));
}

int Me();

void Landed(int player, bool granted, int page, int slot, int purpose, const void *data, bool claim = true) {
    if (player != Me()) {
        return;
    }
    Event event;

    event.granted = granted;
    event.page = page;
    event.slot = slot;
    event.purpose = purpose;
    if (data != nullptr) {
        std::memcpy(event.data, data, RecordSize(page));
    }
    g_events.push_back(event);
    if (claim && g_waiting > 0) {
        g_waiting--;
    }
}

// The put: into the cell asked for, or the page's first free one. -1: the board's page is full (the record stays the putter's: back in
// the hand, said).
int ApplyPut(int player, int page, int slot, const void *data, const char *how) {
    CStockItem *board = Board();

    if (board == nullptr || page < 0 || page > 2 || !RecordFits(page, data)) {
        return -1;
    }
    // (a cell taken by the time the put lands: the page's first free one, nobody told.
    int at = slot >= 0 && slot < PageCount(page) && Empty(CellItem(board, page, slot)) ? slot : -1;

    for (int i = 0; at < 0 && i < PageCount(page); i++) {
        if (Empty(CellItem(board, page, i))) {
            at = i;
        }
    }
    char line[256];

    if (at < 0) {
        std::snprintf(line, sizeof line, "coop-storage: player %d's put of %s %d finds the storage's %s page full (%s): it stays theirs, back in the hand\n", player,
                      PageName(page), RecordItem(page, data), PageName(page), how);
        Said(line);
        Landed(player, true, page, slot, 0, data, false);
        return -1;
    }
    WriteCell(board, page, at, data);
    CoopWorldsBagDump("storage move"); // (DC_WORLDS_TEST_BAGDUMP; x-town-storage)
    std::snprintf(line, sizeof line, "coop-storage: player %d puts %s %d into the storage's %s slot %d (asked %d) at link tick %lld (%s)\n", player, PageName(page),
                  RecordItem(page, data), PageName(page), at, slot, (long long) NetplayLinkTick(), how);
    Said(line);
    return at;
}

// The claim: granted when the cell holds what the claimer saw; its record leaves the board (a swap's staged record takes its place).
bool ApplyClaim(int player, int page, int slot, int expected, int purpose, const void *swap, std::uint8_t *out, const char *how) {
    CStockItem *board = Board();
    char        line[256];

    if (board == nullptr || page < 0 || page > 2 || slot < 0 || slot >= PageCount(page) || (swap != nullptr && !RecordFits(page, swap))) {
        return false;
    }
    const int now = CellItem(board, page, slot);

    if (Empty(now) || now != expected) {
        std::snprintf(line, sizeof line, "coop-storage: player %d's claim of the storage's %s slot %d (%d seen) is refused at link tick %lld: it holds %d now (%s)\n", player,
                      PageName(page), slot, expected, (long long) NetplayLinkTick(), now, how);
        Said(line);
        return false;
    }
    ReadCell(board, page, slot, out);
    if (swap != nullptr) {
        WriteCell(board, page, slot, swap);
    } else {
        ClearCell(board, page, slot);
    }
    CoopWorldsBagDump("storage move"); // (DC_WORLDS_TEST_BAGDUMP; x-town-storage)
    std::snprintf(line, sizeof line, "coop-storage: player %d claims %s %d from the storage's %s slot %d at link tick %lld%s (%s)\n", player, PageName(page), now, PageName(page),
                  slot, (long long) NetplayLinkTick(), swap != nullptr ? ", their held record in its place" : purpose == 1 ? ", into their bag" : "", how);
    Said(line);
    return true;
}

void ApplySort(int player, int page, const char *how) {
    CStockItem *board = Board();

    if (board == nullptr) {
        return;
    }
    if (page == kPageItem) {
        board->SeitonItem();
    } else if (page == kPageAttach) {
        board->SeitonAttach();
    }
    char line[160];

    std::snprintf(line, sizeof line, "coop-storage: player %d sorts the storage's %s page at link tick %lld (%s)\n", player, PageName(page), (long long) NetplayLinkTick(), how);
    Said(line);
}

// ---- together: the lockstep commands (every copy, one tick) ----

// coop-cmdqueue: this copy's own put, claim or sort, made as its link closed: apart, the host's word, as any made apart.
enum : std::uint32_t { kOpPut = 1, kOpClaim = 2, kOpSort = 3 };
void Ask(std::uint32_t op, int page, int slot, int expected, int purpose, const void *data, int size, bool swap);

bool AsksApart(int player) {
    return CoopWorldsApart() && player == Me() && player != 1;
}

void ApplyMoveCommand(int player, const NetCommand &command, std::int64_t) {
    if (player < 1 || player > kMaxPlayers) {
        return;
    }
    const int page = command.a & kStoragePage, what = (command.a & kMoveWhat) >> kMoveWhatShift;
    auto     &stage = g_stage[player];

    if (what == kMoveWord) {
        if (command.b < kMaxRecord / 4) {
            stage.size = std::max(stage.size, (int) command.b + 1);
            stage.words[command.b] = command.c;
        }
        return;
    }
    if (what == kMoveSort && AsksApart(player)) {
        Ask(kOpSort, page, -1, -1, 0, nullptr, 0, false);
        return;
    }
    if (what == kMoveSort) {
        ApplySort(player, page, "its lockstep command");
        return;
    }
    std::uint8_t data[kMaxRecord] = {};

    if ((command.a & kMoveStaged) != 0) {
        std::memcpy(data, stage.words, std::min<std::size_t>((std::size_t) stage.size * 4, (std::size_t) RecordSize(page)));
    } else {
        std::memcpy(data, &command.c, 4);
    }
    stage.clear();
    if (AsksApart(player)) {
        Ask(kOpPut, page, command.b, -1, 0, data, RecordSize(page), false);
        return;
    }
    ApplyPut(player, page, command.b, data, "its lockstep command");
}

void ApplyClaimCommand(int player, const NetCommand &command, std::int64_t) {
    if (player < 1 || player > kMaxPlayers) {
        return;
    }
    const int    page = command.a & kStoragePage, purpose = (command.a & kClaimPurpose) >> kClaimPurposeShift;
    const bool   swap = (command.a & kClaimSwap) != 0;
    std::uint8_t staged[kMaxRecord] = {};
    std::uint8_t out[kMaxRecord] = {};

    if (swap) {
        std::memcpy(staged, g_stage[player].words, std::min<std::size_t>((std::size_t) g_stage[player].size * 4, (std::size_t) RecordSize(page)));
    }
    g_stage[player].clear();
    if (AsksApart(player)) {
        Ask(kOpClaim, page, command.b, (std::int16_t) (command.c & 0xFFFF), purpose, swap ? staged : nullptr, swap ? RecordSize(page) : 0, swap);
        return;
    }
    const bool granted = ApplyClaim(player, page, command.b, (std::int16_t) (command.c & 0xFFFF), purpose, swap ? staged : nullptr, out, "its lockstep command");

    Landed(player, granted, page, command.b, purpose, granted ? out : nullptr);
}

void QueueStaged(int page, const void *data, int size) {
    for (int i = 0; i * 4 < size; i++) {
        NetCommand command;

        command.kind = kCmdStorageMove;
        command.a = (std::uint8_t) (page | kMoveWord << kMoveWhatShift);
        command.b = (std::uint16_t) i;
        std::memcpy(&command.c, static_cast<const std::uint8_t *>(data) + i * 4, 4);
        NetplayQueueCommand(command);
    }
}

// ---- apart: the host's word ----

constexpr std::uint32_t kStorageMagic = 0x44435757; // the worlds' messages (coop_worlds.cpp kMagic), told apart by the tag and size
constexpr std::uint32_t kStorageTag = 0x524F5453;   // "STOR"
enum : std::uint32_t { kAsk = 1, kAnswer = 2 };
enum : std::uint32_t { kRefused = 0, kGranted = 1, kPlaced = 2, kKept = 3 };

#pragma pack(push, 1)
struct StorageMsg {
    std::uint32_t magic;
    std::uint32_t from; // the sender (netplay reads the second word as the sending player)
    std::uint32_t tag;
    std::uint32_t kind;
    std::uint32_t to;
    std::uint32_t id;       // the asker's count
    std::uint32_t op;
    std::int32_t  page, slot, expected, purpose, swap;
    std::uint32_t result;
    std::int32_t  placed;
    std::int32_t  len;
    std::uint8_t  bytes[kMaxRecord];
    std::uint32_t run;      // coop-itemloss: the asker's game as it was started (a restarted one counts its asks from 1 again)
    std::uint8_t  spare[8]; // (a size no other worlds message has)
};
#pragma pack(pop)

struct Asked {
    StorageMsg                            msg;
    std::chrono::steady_clock::time_point sent; // (coop-v04-answered: when it goes on the control channel, once; a test's hold puts it later)
    bool                                  on = false;
};
std::map<std::uint32_t, Asked>                                         g_asks;    // the asker: its asks not answered
COOP_LOCAL(g_asks, "the asker's asks on the link, not answered");
std::uint32_t                                                          g_next_ask = 0;
COOP_LOCAL(g_next_ask, "the asker's next ask id on the link");

std::uint32_t g_run = std::random_device{}();
COOP_LOCAL(g_run, "the asker's: this copy's game as it was started");

constexpr int kHostPlayer = 1;

bool Apart() {
    return CoopWorldsApart();
}

// This copy's player: linked, the link's; apart (the link down), its role (the host 1, a joiner its number).
int Me() {
    return coop::PlayerToWire(Apart() ? coop::OwnPlayer() : coop::LinkPlayer()); // (the number the storage messages carry: from, to)
}

// (the host linked, coop-six wave 4 4g: an answer to the asker's own copy, apart from its group; the socket's first peer is not it)
bool StarHost() {
    return !Apart() && Me() == kHostPlayer && NetplayLinkUp() && !Mutated("star_storage_alone");
}

// coop-v04-answered: an ask and its answer each go once on the control channel, which says them again till answered (before: the ask said
// again every 500 ms till its answer came, and the host kept every answer to send again for a repeat).
void SendMsg(const StorageMsg &msg) {
    const bool star = msg.kind == kAnswer && StarHost();

    NetplayCtlSendToPlayer(coop::PlayerFromWire((int) msg.to), !star, &msg, sizeof msg, false);
}

void Ask(std::uint32_t op, int page, int slot, int expected, int purpose, const void *data, int size, bool swap) {
    StorageMsg msg{};

    msg.magic = kStorageMagic;
    msg.tag = kStorageTag;
    msg.kind = kAsk;
    msg.from = (std::uint32_t) Me();
    msg.to = kHostPlayer;
    msg.id = ++g_next_ask;
    msg.run = g_run;
    msg.op = op;
    msg.page = page;
    msg.slot = slot;
    msg.expected = expected;
    msg.purpose = purpose;
    msg.swap = swap ? 1 : 0;
    msg.len = size;
    if (data != nullptr && size > 0) {
        std::memcpy(msg.bytes, data, size);
    }
    g_asks[msg.id] = Asked{msg, std::chrono::steady_clock::now()};
    // Test hook (DC_COOP_TEST_STORAGE_ASK_HOLD=ms, coop-wave1a): the asker's first ask reaches the host that much later, as over a slow
    // link (its first send and its resends held): the pair may be ready to merge meanwhile.
    if (static const int hold = TestEnvInt("DC_COOP_TEST_STORAGE_ASK_HOLD", 0); hold > 0 && msg.id == 1) {
        g_asks[msg.id].sent = std::chrono::steady_clock::now() + std::chrono::milliseconds(hold);
        std::fprintf(stderr, "coop-storage: test: ask %u held %d ms (a slow link)\n", msg.id, hold);
    } else {
        SendMsg(msg);
        g_asks[msg.id].on = true;
    }
    std::fprintf(stderr, "coop-storage: player %u asks the host: %s of the storage's %s slot %d (ask %u)\n", msg.from,
                 op == kOpPut ? "a put" : op == kOpClaim ? "a claim" : "a sort", PageName(page), slot, msg.id);
    std::fflush(stderr);
}

// coop-six wave 4 (4g, W4 step 2): the host linked with its group and a player apart from it (4e) asks: applied on the host's copy alone it
// parted the group (the board is game state on every copy of it). Now the ask goes into the group's lockstep as the host's commands
// (kCmdStorageAsk: the record's non-zero words, then the ask itself), every copy of the group applies it for the asker on one tick, and the
// host answers then (ApplyStarAsk). DC_COOP_MUTATE=star_storage_alone (twin): applied on the host's copy alone, as before.
std::array<std::uint32_t, kMaxRecord / 4> g_stage_ask[kMaxPlayers + 1] = {}; // every copy: an ask's record words in flight, by asker (state set)
COOP_SHARED(g_stage_ask);
std::map<std::pair<std::uint32_t, std::uint32_t>, StorageMsg> g_star_pending; // the host: asks in its lockstep, not applied yet
COOP_LOCAL(g_star_pending, "the host's asks in its lockstep, not applied yet (its link's)");

void StarAskQueue(const StorageMsg &ask) {
    const auto key = std::make_pair(ask.from, ask.id);

    if (const auto at = g_star_pending.find(key); at != g_star_pending.end() && at->second.run != ask.run) {
        g_star_pending.erase(at);
    }
    if (!g_star_pending.emplace(key, ask).second) {
        return; // (a repeat: on its way)
    }
    NetCommand command;
    const int  asker = (int) ask.from;
    const int  words = ask.len > 0 ? std::min(ask.len, kMaxRecord) / 4 : 0;

    command.kind = kCmdStorageAsk;
    for (int w = 0; w < words; w++) {
        std::uint32_t word = 0;

        std::memcpy(&word, ask.bytes + w * 4, 4);
        if (word != 0 || w == 0) { // (the first one always: it clears what an ask cut short by its link left, ApplyStarAsk)
            command.a = (std::uint8_t) (0 | asker << 4);
            command.b = (std::uint16_t) w;
            command.c = word;
            NetplayQueueCommand(command);
        }
    }
    command.a = (std::uint8_t) (1 | asker << 4);
    command.b = (std::uint16_t) ((ask.page & 3) | (ask.op & 3) << 2 | (ask.swap != 0 ? 1 : 0) << 4 | (ask.purpose & 1) << 5 | ((ask.slot + 1) & 0x7F) << 6);
    command.c = (std::uint32_t) (std::uint16_t) ask.expected | (ask.id & 0xFFFFu) << 16;
    NetplayQueueCommand(command);
    std::fprintf(stderr, "coop-storage: player %d's ask %u (apart) goes to the host's group by its lockstep [link tick %lld]\n", asker, ask.id,
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
}

StorageMsg Answer(const StorageMsg &ask, const char *how);

// Every copy of the host's group: an ask of a player apart, on its command's tick (the record's words before it, by the asker).
void ApplyStarAsk(int player, const NetCommand &command, std::int64_t tick) {
    const int asker = command.a >> 4;

    if (player != kHostPlayer || asker < 1 || asker > kMaxPlayers) {
        return;
    }
    auto &stage = g_stage_ask[asker];

    if ((command.a & 15) == 0) {
        if (command.b == 0) {
            stage.fill(0);
        }
        if (command.b < kMaxRecord / 4) {
            stage[command.b] = command.c;
        }
        return;
    }
    StorageMsg ask{};

    ask.magic = kStorageMagic;
    ask.tag = kStorageTag;
    ask.kind = kAsk;
    ask.from = (std::uint32_t) asker;
    ask.to = kHostPlayer;
    ask.page = command.b & kAskPage;
    ask.op = (command.b & kAskOp) >> 2;
    ask.swap = (command.b & kAskSwap) != 0 ? 1 : 0;
    ask.purpose = (command.b & kAskPurpose) != 0 ? 1 : 0;
    ask.slot = ((command.b & kAskSlot) >> 6) - 1;
    ask.expected = (std::int16_t) (command.c & 0xFFFF);
    ask.len = ask.op == kOpSort ? 0 : RecordSize(ask.page);
    std::memcpy(ask.bytes, stage.data(), std::min<std::size_t>(sizeof ask.bytes, stage.size() * 4));
    stage.fill(0);

    const std::uint32_t id16 = command.c >> 16;
    char                how[64];

    std::snprintf(how, sizeof how, "for player %d apart, its lockstep command", asker);
    std::fprintf(stderr, "coop-storage: player %d's ask (apart) applied on this copy (player %d) [link tick %lld]\n", asker, coop::LinkPlayer().n(), (long long) tick);
    if (Me() != kHostPlayer) {
        (void) Answer(ask, how);
        return;
    }
    // the host: its answer, to the ask it took (by the asker and the id's low half)
    for (auto it = g_star_pending.begin(); it != g_star_pending.end(); ++it) {
        if (it->first.first == (std::uint32_t) asker && (it->first.second & 0xFFFFu) == id16) {
            ask.id = it->first.second;
            ask.run = it->second.run;
            StorageMsg answer = Answer(ask, how);

            g_star_pending.erase(it);
            SendMsg(answer);
            return;
        }
    }
    (void) Answer(ask, how);
}

// The host: an ask applied as its own press would be, and answered.
void HostTakes(const StorageMsg &ask) {
    const auto key = std::make_pair(ask.from, ask.id);

    // (coop-v04-answered: each ask comes once, by the control channel: no repeat to answer again, so no answers kept for one. coop-itemloss's
    // case, a restarted player's ask answered from before its restart, has no cache to come from: its channel is new, its ask answered anew.)
    if (StarHost() || g_star_pending.contains(key)) { // (coop-cmdqueue: or on its way as his link closed: done and answered this tick)
        StarAskQueue(ask);
        return;
    }
    SendMsg(Answer(ask, "the host's word apart"));
}

// An ask applied for its asker as its own press would be; the answer to it.
StorageMsg Answer(const StorageMsg &ask, const char *how) {
    StorageMsg answer = ask;

    answer.kind = kAnswer;
    answer.from = kHostPlayer;
    answer.to = ask.from;
    answer.len = 0;
    const int player = (int) ask.from;

    if (ask.op == kOpPut) {
        const int at = ApplyPut(player, ask.page, ask.slot, ask.bytes, how);

        answer.result = at >= 0 ? kPlaced : kKept;
        answer.placed = at;
        if (at < 0) {
            answer.len = RecordSize(ask.page);
            std::memcpy(answer.bytes, ask.bytes, answer.len);
        }
    } else if (ask.op == kOpClaim) {
        std::uint8_t out[kMaxRecord] = {};
        const bool   granted = ApplyClaim(player, ask.page, ask.slot, ask.expected, ask.purpose, ask.swap != 0 ? ask.bytes : nullptr, out, how);

        answer.result = granted ? kGranted : kRefused;
        if (granted) {
            answer.len = RecordSize(ask.page);
            std::memcpy(answer.bytes, out, answer.len);
        }
    } else if (ask.op == kOpSort) {
        ApplySort(player, ask.page, how);
        answer.result = kPlaced;
    }
    return answer;
}

// The asker: the host's answer lands.
void AnswerLands(StorageMsg answer) {
    auto it = g_asks.find(answer.id);

    if (it == g_asks.end() || (it->second.msg.run != answer.run && !Mutated("storage_old_answers"))) {
        return; // (a repeat)
    }
    const StorageMsg ask = it->second.msg;

    if (answer.len > 0 && !RecordFits(ask.page, answer.bytes)) { // (coop-netleft: what the host hands back goes into a hand or a bag here)
        answer.result = kRefused;
    }
    g_asks.erase(it);
    const int player = (int) answer.to;

    std::fprintf(stderr, "coop-storage: the host answers player %d's ask %u: %s\n", player, answer.id,
                 answer.result == kGranted ? "granted" : answer.result == kRefused ? "refused" : answer.result == kKept ? "the page full, back in the hand" : "placed");
    std::fflush(stderr);
    if (ask.op == kOpClaim) {
        if (answer.result == kGranted) {
            // (this copy's board as the host's now is, at once: the host's record of the cell comes after, alike)
            if (CStockItem *board = Board(); board != nullptr) {
                if (ask.swap != 0) {
                    WriteCell(board, ask.page, ask.slot, ask.bytes);
                } else {
                    ClearCell(board, ask.page, ask.slot);
                }
                CoopWorldsSlotRebase(ask.page, ask.slot);
                CoopWorldsBagDump("storage move"); // (DC_WORLDS_TEST_BAGDUMP; x-town-storage)
            }
            Landed(player, true, ask.page, ask.slot, ask.purpose, answer.bytes);
        } else {
            Landed(player, false, ask.page, ask.slot, ask.purpose, nullptr);
        }
    } else if (ask.op == kOpPut && answer.result == kKept) {
        Landed(player, true, ask.page, ask.slot, 0, answer.bytes, false);
    }
}

} // namespace

bool CoopStorageOn() {
    if (Mutated("storage_retail") || Me() == 0) {
        return false;
    }
    if (Apart()) {
        return true;
    }
    return CoopWorldsLinkedTogether() && FullMenuLocalOn() && CoopTownMenuRunsLocalHere(coop::LinkPlayer());
}

void CoopStoragePut(int page, int slot, const void *data, int size) {
    if (Apart()) {
        if (Me() == kHostPlayer) {
            ApplyPut(kHostPlayer, page, slot, data, "the host's own apart");
        } else {
            Ask(kOpPut, page, slot, -1, 0, data, size, false);
        }
        return;
    }
    NetCommand command;

    command.kind = kCmdStorageMove;
    command.b = (std::uint16_t) slot;
    if (page == kPageItem) {
        command.a = (std::uint8_t) (page | kMoveCommit << kMoveWhatShift);
        std::memcpy(&command.c, data, 4);
    } else {
        QueueStaged(page, data, size);
        command.a = (std::uint8_t) (page | kMoveCommit << kMoveWhatShift | kMoveStaged);
    }
    NetplayQueueCommand(command);
}

void CoopStorageClaim(int page, int slot, int expected, int purpose, const void *swap, int swap_size) {
    g_waiting++;
    if (Apart()) {
        if (Me() == kHostPlayer) {
            std::uint8_t out[kMaxRecord] = {};
            const bool   granted = ApplyClaim(kHostPlayer, page, slot, expected, purpose, swap, out, "the host's own apart");

            Landed(kHostPlayer, granted, page, slot, purpose, granted ? out : nullptr);
        } else {
            Ask(kOpClaim, page, slot, expected, purpose, swap, swap != nullptr ? swap_size : 0, swap != nullptr);
        }
        return;
    }
    if (swap != nullptr) {
        QueueStaged(page, swap, swap_size);
    }
    NetCommand command;

    command.kind = kCmdStorageClaim;
    command.a = (std::uint8_t) (page | (purpose & 1) << kClaimPurposeShift | (swap != nullptr ? kClaimSwap : 0));
    command.b = (std::uint16_t) slot;
    command.c = (std::uint32_t) (std::uint16_t) expected;
    NetplayQueueCommand(command);
}

void CoopStorageSort(int page) {
    if (Apart()) {
        if (Me() == kHostPlayer) {
            ApplySort(kHostPlayer, page, "the host's own apart");
        } else {
            Ask(kOpSort, page, -1, -1, 0, nullptr, 0, false);
        }
        return;
    }
    NetCommand command;

    command.kind = kCmdStorageMove;
    command.a = (std::uint8_t) (page | kMoveSort << kMoveWhatShift);
    NetplayQueueCommand(command);
}

// coop-wave1a (localaudit 3.3): every ask of this copy's answered. An ask is heard outside the lockstep: one the host takes after
// a merge's link has come up changes the board on the host's copy alone (HostTakes applies at once), so a merge waits for the
// asks as it waits for the slot records and the progress (MergeReady). DC_COOP_MUTATE=storage_ask_merges (twin): it does not.
bool CoopStorageIdle() {
    return g_asks.empty() || Mutated("storage_ask_merges");
}

bool CoopStorageWaiting() {
    return g_waiting > 0;
}

bool CoopStorageGranted(int *page, int *slot, int *purpose, void *data, int size) {
    if (g_events.empty() || !g_events.front().granted) {
        return false;
    }
    const Event event = g_events.front();

    g_events.pop_front();
    *page = event.page;
    *slot = event.slot;
    *purpose = event.purpose;
    std::memcpy(data, event.data, std::min(size, kMaxRecord));
    return true;
}

bool CoopStorageRefused() {
    if (g_events.empty() || g_events.front().granted) {
        return false;
    }
    g_events.pop_front();
    return true;
}

void CoopStorageTick() {
    const auto now = std::chrono::steady_clock::now();

    // Test hook (DC_COOP_TEST_STORAGE_PUT=K:SLOT:ITEM, coop-six 4g): K ms into being apart, this copy's player puts ITEM (one use) into the
    // storage's item slot SLOT, as the counter's put does (CoopStoragePut: apart, an ask to the host).
    static const char *const put = TestEnv("DC_COOP_TEST_STORAGE_PUT");
    COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point apart_since{};
    COOP_LOCAL_FN(test) static bool put_done = false;
    int         after = 0, slot = 0, item = 0;

    if (put != nullptr && !put_done && std::sscanf(put, "%d:%d:%d", &after, &slot, &item) == 3) {
        if (!Apart()) {
            apart_since = {};
        } else if (apart_since == std::chrono::steady_clock::time_point{}) {
            apart_since = now;
        } else if (now - apart_since >= std::chrono::milliseconds(after)) {
            const std::int16_t record[2] = {(std::int16_t) item, 1};

            put_done = true;
            std::fprintf(stderr, "coop-storage: test: player %d puts item %d into the storage's item slot %d (apart)\n", Me(), item, slot);
            CoopStoragePut(kPageItem, slot, record, sizeof record);
        }
    }
    // (coop-itemloss: DC_COOP_TEST_STORAGE_PUT_AGAIN=SLOT:ITEM: that one answered, this copy asks as a game started anew does)
    static const char *again = TestEnv("DC_COOP_TEST_STORAGE_PUT_AGAIN");

    if (again != nullptr && put_done && g_asks.empty() && Apart() && std::sscanf(again, "%d:%d", &slot, &item) == 2) {
        const std::int16_t record[2] = {(std::int16_t) item, 1};

        again = nullptr;
        g_next_ask = 0;
        g_run++;
        std::fprintf(stderr, "coop-storage: test: player %d, its game started anew, puts item %d into the storage's item slot %d (apart)\n", Me(), item, slot);
        CoopStoragePut(kPageItem, slot, record, sizeof record);
    }

    for (auto &[id, asked] : g_asks) { // (coop-v04-answered: an ask a test held goes once it is due; the channel says it again, not this)
        if (!asked.on && now >= asked.sent) {
            asked.on = true;
            SendMsg(asked.msg);
        }
    }
}

// coop-cmdqueue: the session over: its asks with it (a next game's players count theirs from 1 again)
void CoopStorageSessionEnded() {
    g_star_pending.clear();
}

void CoopStorageCommandHandlers() {
    NetplaySetCommandHandler(kCmdStorageClaim, ApplyClaimCommand);
    NetplaySetCommandHandler(kCmdStorageAsk, ApplyStarAsk); // coop-six wave 4 (4g)
    NetplaySetCommandHandler(kCmdStorageMove, ApplyMoveCommand);
}

bool CoopStorageReceive(const void *data, int size) {
    if (size != (int) sizeof(StorageMsg)) {
        return false;
    }
    StorageMsg msg;

    std::memcpy(&msg, data, sizeof msg);
    if (msg.magic != kStorageMagic || msg.tag != kStorageTag) {
        return false;
    }
    if (msg.to != (std::uint32_t) Me() && !(msg.kind == kAsk && Me() == kHostPlayer)) {
        return true; // (another player's)
    }
    if (msg.kind == kAsk && Me() == kHostPlayer) {
        HostTakes(msg);
    } else if (msg.kind == kAnswer) {
        AnswerLands(msg);
    }
    return true;
}

void CoopStorageReset() {
    g_events.clear();
    g_waiting = 0;
    for (auto &stage : g_stage) {
        stage.clear();
    }
}
