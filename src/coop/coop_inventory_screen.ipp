// coop_inventory.cpp's part: the bag screen, the HUD slots, the inventory step. Included by coop_inventory.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

void BagScreenTargetsClose(const char *why) {
    ListClose(why);
}

// kCmdGive, every copy on its tick (outside any menu's view): a send from a local menu, decided here alike on every copy. The
// item leaves the sender's slot for the receiver's bag when that slot still holds it and the receiver has room; else nothing
// moves and the sender is told (the refuse sound, the help box's line) on their own copy. An old command (receiver 0, no slot:
// the sendguard_poke twin) only puts: a bag filled meanwhile gives it back to the sender's, both full it is lost.
void InventoryApplyGive(int player, const NetCommand &command, std::int64_t tick) {
    // (coop-stage4: in a town the party status is the save's dungeon status, UserStatus a floor's: a town menu's send too)
    CUserStatus *status = UserStatus != nullptr ? UserStatus : mode == 2 && SaveData != nullptr ? reinterpret_cast<CUserStatus *>(SaveData->GetDngStatus()) : nullptr;

    if (status == nullptr || !OwnBags()) {
        return;
    }

    if (const std::int16_t sent = (std::int16_t) command.b; !ItemRecordFits(RecordKind::Item, &sent, sizeof sent, "a sent item")) { // coop-netleft
        return;
    }
    const int  item = command.b;
    const int  volume = (s16) (command.c & 0xFFFF);
    const int  slot = (int) (command.c >> 16) - 1;
    const int  receiver = command.a != 0 ? command.a : SendReceiver(player);
    ITEM_PACK *from = PlayerPack(status, player);
    ITEM_PACK *to = PlayerPack(status, receiver);
    ITEM_PACK &p1 = *PlayerPack(status, 1);
    ITEM_PACK &p2 = *PlayerPack(status, 2);

    if (coop::PlayerFromWire(player) == coop::OwnPlayer()) {
        g_give_slot = -1;
    }
    if (from == nullptr || to == nullptr || from == to) {
        return;
    }

    if (slot < 0) {
        const char *how = Put(*to, item, volume) ? "given" : Put(*from, item, volume) ? "back to the sender (the bag filled)" : "lost (both bags full)";

        std::printf("coop-inv: player %d's send of item %d (uses %d) at link tick %lld: %s; P1 has %d (%d/%d), P2 has %d (%d/%d)\n", player, item, volume,
                    (long long) tick, how, Held(p1, item), Carried(p1), p1.num, Held(p2, item), Carried(p2), p2.num);
        std::fflush(stdout);
        return;
    }

    // pt4-sendlist: a receiver in another world: the item leaves the slot for its world (kWhatGive), which puts it or sends it back
    const bool elsewhere = Elsewhere(receiver);
    const char *why = slot >= from->num || slot >= 103 || from->item[slot] != item ? "the slot no longer holds it"
                      : elsewhere                                                  ? (CoopWorldsGiveSend(receiver, item, from->item_vol[slot], player, false) ? nullptr : "its world cannot be reached now")
                      : !HasRoom(*to)                                              ? "the bag is full"
                                                                                   : nullptr;

    if (why == nullptr && elsewhere) {
        from->item[slot] = -1;
        from->item_vol[slot] = 0;
    } else if (why == nullptr) {
        const int uses = from->item_vol[slot];

        from->item[slot] = -1;
        from->item_vol[slot] = 0;
        Put(*to, item, uses);
    } else if (coop::PlayerFromWire(player) == coop::OwnPlayer()) {
        SoundOwner sound(player);

        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        if (!elsewhere && HasRoom(*to) == false) {
            SayFull(receiver, slot);
        }
    }
    std::printf("coop-inv: player %d's send of item %d from slot %d to player %d at link tick %lld: %s%s; P1 has %d (%d/%d), P2 has %d (%d/%d)\n", player,
                item, slot, receiver, (long long) tick, why != nullptr ? "refused: " : "sent", why != nullptr ? why : "", Held(p1, item), Carried(p1), p1.num,
                Held(p2, item), Carried(p2), p2.num);
    if (to != &p1 && to != &p2) { // coop-sendtarget: a bag the line above does not show
        std::printf("coop-inv: player %d has %d of item %d (%d/%d)\n", receiver, Held(*to, item), item, Carried(*to), to->num);
    }
    std::fflush(stdout);
}

// Retail's Select symbol has a wider cell than the face buttons' (PS2's SELECT art), so the Send line's word would
// start right of the others. Its word moves to where the first line's starts and its symbol to the middle of the face
// button's cell above it, unless the symbol needs the room (a keyboard key, which may be wide).
static void AlignSendLine(ClsMes &mes, bool key) {
    int square = -1, select = -1;

    for (int i = 0; i < mes.win_line_num; i++) {
        square = square < 0 && mes.win_line[i].code == -0x2F7 ? i : square;
        select = mes.win_line[i].code == -0x300 ? i : select;
    }

    if (key || square < 0 || select < 0 || square + 1 >= mes.win_line_num || select + 1 >= mes.win_line_num ||
        mes.win_line[square + 1].y != mes.win_line[square].y || mes.win_line[select + 1].y != mes.win_line[select].y) {
        return;
    }

    const int shift = mes.win_line[square + 1].x - mes.win_line[select + 1].x;

    if (shift >= 0) {
        return;
    }

    mes.win_line[select].x = (s16) (mes.win_line[select].x + shift / 2);

    for (int i = select + 1; i < mes.win_line_num && mes.win_line[i].y == mes.win_line[select].y; i++) {
        mes.win_line[i].x = (s16) (mes.win_line[i].x + shift);
    }
    std::printf("coop-inv: bag screen help: the Send line moved %d left to line up with retail's\n", -shift);
}

namespace {

// coop-keytab (Jep, 2026-10-31: "make sure that the send to P2 option doesn't show up when you hover over a key"): the Items
// page's cursor on a shared key or story item, which never leaves the party's pack, so the help keeps retail's two lines.
// DC_COOP_MUTATE=keysendline (twin): the Send line over a key too.
bool CursorOnSharedItem() {
    const PERSONAL_BOARD &board = ItemMenuMode.board;

    if (MenuItemPackPt == nullptr || ItemMenuMode.mode != ITEM_MENU_BOARD || board.page != BOARD_PAGE_ITEM ||
        board.cursor_area != PERSONAL_BOARD_AREA_CELLS || board.cursor < 0 || board.cursor >= 103 || Mutated("keysendline")) {
        return false;
    }

    const int item = MenuItemPackPt->item[board.cursor];

    return item >= ITEM_DUNGEON_START && (SharedItem(item) || FloorKeyItem(item));
}

} // namespace

bool BagScreenHelp(ClsMes &mes, int retail_id) {
    // An id no message file of the game's uses, so the window remakes retail's text when another page shows.
    constexpr int       kHelpId = 0x7EB5;
    COOP_LOCAL_FN(own) static dc::text::GameTextFile file;
    COOP_LOCAL_FN(own) static std::string  made;
    COOP_LOCAL_FN(own) static bool         made_key = false;
    COOP_LOCAL_FN(own) static int          made_full = 0;
    COOP_LOCAL_FN(own) static int          full_frames = 0;
    constexpr int       kFullFrames = 180; // (3 s at most: a menu shut and opened again on that cell does not say it again)
    COOP_LOCAL_FN(own) static int          made_to = 0;
    // (coop-warmconvert, WS7: said again at each job on a warm pair, as a fresh copy says it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(made, std::string());

    if (!OwnBags()) {
        return false;
    }


    // coop-sendtarget: the send list in this window: "Send <item> to:" and a row per other player by profile name, a full bag's
    // row greyed (the game's grey), retail's hand at the cursor's row (ClsMes cursor_row; the draw marks the rows under the first
    // as its choices, so the head line stays lit). The rows indented as retail's choice rows sit clear of the hand.
    COOP_LOCAL_FN(own) static bool made_list = false;

    COOP_TEST_TRACE_RESET(made_list, false);
    if (g_list.open) {
        std::string text = dc::localize::LocalizeFormat(dc::localize::LocalizeText("coop.bag.send_pick", "Send %1 to:"), {Name(g_list.item)});
        std::string greyed;

        for (int i = 0; i < g_list.count; i++) {
            const bool full = RowFull(g_list.players[i]);

            text += "\n  " + std::string(full ? "{grey}" : "") + g_list.names[i] + (full ? "{/color}" : "");
            greyed += full ? "player " + std::to_string(g_list.players[i]) + " " : ""; // (coop-seat3r2: "player N", read alike at any --seat)
        }
        if (mes.mes_made != kHelpId || text != made) {
            if (file.Set(kHelpId, text) < 0) {
                return false;
            }
            made = text;

            short *buff = mes.buff;
            char  *body = mes.text;

            mes.SetBuff(file.Data());
            mes.mes_made = -1;
            mes.MakeMesWin(kHelpId);
            mes.buff = buff;
            mes.text = body;
            std::string said = text; // (one log line: its line breaks as " / ")

            for (std::size_t at = said.find('\n'); at != std::string::npos; at = said.find('\n', at)) {
                said.replace(at, 1, " / ");
            }
            std::fprintf(stderr, "coop-inv: send list in the help box: \"%s\", %d rows, greyed: %s(copy of player %d)\n", said.c_str(), g_list.count,
                         greyed.empty() ? "none " : greyed.c_str(), coop::OwnPlayer().n());
        }
        mes.cursor_row = 1 + g_list.cursor;
        if (!made_list) {
            made_list = true;
            // Where retail's hand stands (ClsMes::DrawMesWin: two characters and 12 pixels left of the text) against the help box's
            // left edge (MenuHelpWinDraw at 0x36) and the text's (0x4A), in screen pixels: the tests' numbers.
            std::fprintf(stderr, "coop-inv: send list hand at x %d, the help box from x %d, rows from x %d (char width %d)\n",
                         BagScreenHelpTextX(0x4A) - 0xC - mes.char_width * 2, 0x36, BagScreenHelpTextX(0x4A), (int) mes.char_width);
        }
        made_to = 0; // (the help's lines made again when the list shuts)
        return true;
    }
    if (made_list) {
        made_list = false;
        mes.cursor_row = -1;
        made_to = 0;
    }

    COOP_LOCAL_FN(log) static bool on_key = false;

    COOP_TEST_TRACE_RESET(on_key, false);
    if (CursorOnSharedItem() != on_key) {
        on_key = !on_key;
        std::fprintf(stderr, "coop-inv: bag screen help: %s (cursor %d, copy of player %d)\n", on_key ? "no Send line over a shared key" : "Send line back",
                     ItemMenuMode.board.cursor, coop::OwnPlayer().n());
    }

    if (on_key) {
        return false;
    }

    // The symbol's style follows the device last used (input.glyph_device): made again when it turns into a key or back.
    glyphs::Image image;
    const bool    key = glyphs::Find(glyphs::Button::Select, image) && image.key;
    // Who it goes to (Jep, 2026-10-24: "more descriptive like send to P2/P1"): the bag shown is the menu's owner's, the
    // game's pack, which holds player 2's while her menu or her copy apart has swapped it in (each swap flips it).
    const int to = SendReceiver(StatusPackPlayer()); // (pt4-sendlist: the other player in the game, not player 2 by number)
    // coop-sendguard: a send refused for a full bag says so on the Send line, in this window, until the cursor moves (as the
    // help follows the cursor); counted per frame drawn, on stderr as it starts and ends (the tests' numbers).
    if (g_full_to != 0 && (ItemMenuMode.board.cursor != g_full_cursor || full_frames >= kFullFrames)) {
        g_full_to = 0;
    }
    const int full = g_full_to;

    if (full != 0) {
        full_frames++;
        if (full_frames == 1) {
            std::fprintf(stderr, "coop-inv: bag screen help says player %d's bag is full (cursor %d, copy of player %d)\n", full, g_full_cursor, coop::OwnPlayer().n());
        }
    } else if (full_frames > 0) {
        std::fprintf(stderr, "coop-inv: bag screen help: the Send line back after %d frames of the full line (copy of player %d)\n", full_frames, coop::OwnPlayer().n());
        full_frames = 0;
    }
    if (mes.mes_made == kHelpId && key == made_key && to == made_to && full == made_full) {
        return true;
    }

    short *retail = mes.buff != nullptr ? mes.GetTextLineDataTop(retail_id) : nullptr;

    if (retail == nullptr) {
        COOP_LOCAL_FN(log) static bool logged = false;
        COOP_TEST_TRACE_RESET(logged, false);
        if (!logged) {
            logged = true;
            std::printf("coop-inv: bag screen help: no message %d in the window's file (%s)\n", retail_id, mes.buff != nullptr ? "has one" : "none");
        }
        return false;
    }

    // The new line spaced as retail's are: its glyph, then the gap retail puts after each glyph ("{gap 8}").
    std::string       text = dc::text::GameTextDecode(retail);
    const std::size_t gap = text.find("}{gap ");
    const std::size_t gap_end = gap != std::string::npos ? text.find('}', gap + 1) : std::string::npos;
    const std::string spacing = gap_end != std::string::npos ? text.substr(gap + 1, gap_end - gap) : " ";

    // coop-sendtarget: with three players or more Select opens the send list, so its line names nobody ("Send."), and a refusal
    // names the player by profile, as the list does.
    int        players[kMaxPlayers];
    const bool many = SessionPlayers(players) > 2;

    text += "\n{select}" + spacing +
            (full != 0 && many ? dc::localize::LocalizeFormat(dc::localize::LocalizeText("coop.bag.send_full_name", "%1's bag is full."), {ShownName(full)})
             : full != 0       ? dc::localize::LocalizeFormat(dc::localize::LocalizeText("coop.bag.send_full", "P%1's bag is full."), {std::to_string(full)})
             : many            ? std::string(dc::localize::LocalizeText("coop.bag.send_pick_line", "Send."))
                               : dc::localize::LocalizeFormat(dc::localize::LocalizeText("coop.bag.send_to", "Send to P%1."), {std::to_string(to)}));

    if (text != made) {
        if (file.Set(kHelpId, text) < 0) {
            return false;
        }
        made = text;
        std::printf("coop-inv: bag screen help: \"%s\"\n", text.c_str());
    }

    short *buff = mes.buff;
    char  *body = mes.text;

    mes.SetBuff(file.Data());
    mes.mes_made = -1;
    mes.MakeMesWin(kHelpId);
    mes.buff = buff;
    mes.text = body;
    made_key = key;
    made_to = to;
    made_full = full;
    AlignSendLine(mes, key);
    return true;
}

// coop-sendtarget: the help text's left edge (retail's 0x4A), moved right while the send list shows by the room retail's hand
// takes (ClsMes::DrawMesWin draws it two characters and 12 pixels left of the text): at retail's edge it stood left of the help
// box (x 40 against the box's 54).
int BagScreenHelpTextX(int retail_x) {
    return g_list.open && OwnBags() ? retail_x + kTargetsTextShift : retail_x;
}

int BagScreenHelpExtraLines() {
    if (g_list.open && OwnBags()) {
        return std::max(0, 1 + g_list.count - 2); // coop-sendtarget: the list's head and rows against retail's two lines
    }
    return OwnBags() && !CursorOnSharedItem() ? 1 : 0;
}

// coop-sharedkeys (Jep's 2026-10-27 playtest: "is anything drawn in the empty bottom-right of the inventory screen?" Nothing
// was: the Items page draws its active items, character, board, trash, money and help box only): the party's shared keys
// and story items (SharedItem), each once, named in a help box there, on either player's menu while it has any. The ring is
// the pack beside the one shown while her bag is shown (as BagScreenHelp's "to"), else the one shown. On stderr each time
// it changes: "coop-inv: shared box shows \"...\" (copy of player P)".
// coop-uinotice (Jep, 2026-10-30: "the spot ... actually belongs to a textbox that gives item descriptions, so at the very
// least, the shared items text should be removed from it and the item descriptions restored"): the box is no longer drawn
// there, so retail's item description has its place again; what the shared key ring looks like is still to be decided.
// Said once a menu: "coop-inv: shared box off: the corner is the item description's". DC_COOP_MUTATE=sharedbox_drawn (twin):
// drawn there, as before.
const ITEM_PACK &ShownRing() {
    if (RingOn()) {
        return SharedRing(); // coop-worldkeys
    }
    return OwnBags() && StatusPackPlayer() != 1 ? AsideBag().pack : *MenuItemPackPt;
}

void BagScreenSharedDraw() {
    COOP_LOCAL_FN(log) static std::string last = "-";

    COOP_TEST_TRACE_RESET(last, std::string("-")); // (said again on a warm pair's next job: warm-repeat p1bagback after p1attach)
    if (!Enabled() || MenuItemPackPt == nullptr) {
        return;
    }

    if (!Mutated("sharedbox_drawn")) {
        if (last != "off") {
            last = "off";
            std::fprintf(stderr, "coop-inv: shared box off: the corner is the item description's (copy of player %d)\n", coop::OwnPlayer().n());
        }
        return;
    }

    const bool       hers = OwnBags() && MenuP2BagInPack() != CoopWorldsBagsSwapped();
    const ITEM_PACK &ring = ShownRing();
    std::string      names;
    int              seen[16];
    int              count = 0;

    for (int i = 0; i < ring.num && i < 103 && count < 16; i++) {
        const int item = ring.item[i];

        if (SharedItem(item) && std::find(seen, seen + count, item) == seen + count) {
            seen[count++] = item;
            names += (names.empty() ? "" : ", ") + dc::battlemenu::detail::DecodeItemNamePort(item, "?");
        }
    }

    if (names != last) {
        last = names;
        std::fprintf(stderr, "coop-inv: shared box shows \"%s\" (copy of player %d, her bag shown %d)\n", names.c_str(), coop::OwnPlayer().n(), (int) hers);
    }

    if (names.empty()) {
        return;
    }

    // Right of the help box (0x36, about 230 wide), under the money bar and the trash, its bottom on the help box's.
    dc::ui::HelpBox::DrawTitled(0x12C, 0x1B6, 0x140, 0, dc::localize::LocalizeText("coop.bag.shared_title", "Shared key items"), names, 0x80, 22);
}

void InventoryTestSend(ITEM_PACK &pack, int item) {
    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] < ITEM_DUNGEON_START) {
            pack.item[i] = (s16) item;
            pack.item_vol[i] = (s16) ItemDataToHaveCopy(item);
            BagScreenSend(&pack, i);
            return;
        }
    }
}

// coop-six test hook (DC_COOP_TEST_SEAT_SLOT=<seat>): that played seat's own bag gets a Bread in its quick-use slot 1, its D-pad's
// pick, for its Square; once, as its body first loads (StepSeatBody), on every copy alike.
// (coop-foldbags: a list, <player>[:<item>],...; player 2's own bag too, once after the fixture's load: InventoryStep)
void InventoryTestSeatSlot(int player) {
    const char *spec = TestEnv("DC_COOP_TEST_SEAT_SLOT");
    int         item = -1;

    for (const char *at = spec; at != nullptr && item < 0; at = std::strchr(at, ','), at = at != nullptr ? at + 1 : nullptr) {
        if (std::atoi(at) == player) {
            // coop-six6: DC_COOP_TEST_SEAT_SLOT=<player>:<item> another item than a Bread (a bomb for the throw test)
            const char *colon = std::strchr(at, ':');
            const char *comma = std::strchr(at, ',');

            item = colon != nullptr && (comma == nullptr || colon < comma) ? std::atoi(colon + 1) : (int) ITEM_BREAD;
        }
    }
    if (item < 0 || (player >= 2 && !NetplayJoinerPlays(coop::PlayerFromWire(player))) || OwnBagOf(player) == nullptr) { // (coop-stayer36c)
        return;
    }
    P2Bag &bag = *OwnBagOf(player);

    bag.pack.quick_item_slot[0] = (s16) item;
    bag.pack.quick_item_qty[0] = 1;
    bag.active_item_vol[0] = ItemDataToHaveCopy(item);
    bag.selected = 1;
    if (item == ITEM_BREAD) {
        std::fprintf(stderr, "coop-inv: test seat: player %d's quick-use slot 1 holds a Bread\n", player);
    } else {
        std::fprintf(stderr, "coop-inv: test seat: player %d's quick-use slot 1 holds item %d\n", player, item);
    }
}

void InventoryTestSeed() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_BAGSEED")); // (coop-warmconvert WS7 round 4: read again at each job)
    // In a town the party's status is the save's (UserStatus is the floor's).
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    // coop-sendtarget: the test seat's bag (DC_COOP_TEST_SEATS), every copy alike: the party's size, empty or full of Bread.
    // (coop-seat3r2: player 2 too, a test seat under the seat swap (DC_COOP_TEST_SEATS=3=Kim at --seat 3), its bag its own record (OwnBagOf))
    for (const coop::PlayerNum p : coop::Joiners()) { // coop-six: every test seat's
        if (status == nullptr) {
            break;
        }
        if (!NetplaySeatInSession(p)) {
            continue;
        }
        const bool full = NetplaySeatFull(p);
        P2Bag     &bag = g_bags[p.slot()];

        bag = P2Bag{};
        bag.pack.num = status->item_pack.num;
        for (int i = 0; i < 103; i++) {
            bag.pack.item[i] = (s16) (full && i < bag.pack.num ? ITEM_BREAD : -1);
            bag.pack.item_vol[i] = (s16) (full && i < bag.pack.num ? ItemDataToHaveCopy(ITEM_BREAD) : 0);
        }
        for (int k = 0; k < 3; k++) {
            bag.pack.quick_item_slot[k] = -1;
        }

        bag.seeded = true;
        std::fprintf(stderr, "coop-inv: test seat: player %d '%s' sits in, its bag %d/%d\n", p.n(), NetplaySeatName(p), Carried(bag.pack), bag.pack.num);
    }

    // coop-rodring test hook DC_COOP_TEST_GIVE=ITEM: the story gives the party ITEM here, once, as an event's give does
    // (EdGetItem: GetItem on the save's status), on every copy alike; then where the keys are.
    if (static const int give = TestEnvInt("DC_COOP_TEST_GIVE", 0); give > 0 && SaveData != nullptr) {
        COOP_LOCAL_FN(test) static bool given = false;

        if (!given) {
            given = true;
            const int slot = ((CDngStatusData *) SaveData->GetDngStatus())->GetItem(give, 0);

            std::fprintf(stderr, "coop-inv: test: the story gives item %d (slot %d)\n", give, slot);
            RingSay("after the story's gift");
        }
    }

    if (spec == nullptr || status == nullptr) {
        return;
    }

    // "items/items": player 1's bag's items, then the joiner's (comma-separated ids), each with its own uses (seat3words: the joiner
    // at its seat, --seat N's player N, player 2's bag without a seat swap).
    ITEM_PACK *packs[2] = {&status->item_pack, &BagOf(TestJoinerPlayer()).pack};
    int        player = 0;

    for (const char *at = spec; *at != '\0' && player < 2;) {
        int item = std::atoi(at);

        if (item >= ITEM_DUNGEON_START && RingOn() && RingItem(item)) {
            // coop-rodring: a ring item (the fishing rod) is the world's, in no bag: on the ring, once, as the game gives it
            if (RingCount(item) == 0) {
                Put(SharedRing(), item, ItemDataToHaveCopy(item));
            }
        } else if (item >= ITEM_DUNGEON_START) {
            Put(*packs[player], item, ItemDataToHaveCopy(item));
        }
        at += std::strcspn(at, ",/");
        player += *at == '/' ? 1 : 0;
        at += *at != '\0' ? 1 : 0;
    }
    std::printf("coop-inv: test seed: player 1 carries %d, player %d carries %d\n", Carried(status->item_pack), TestJoinerPlayer(), Carried(*packs[1]));
}

// Test hook (coop-p2controls, DC_COOP_TEST_QUICK=item:count,item:count,item:count): the party pack's three quick-use slots (an item
// of -1 leaves one empty), at the press clock's start, on every copy alike.
void InventoryTestQuick() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_QUICK"));
    CUserStatus *status = UserStatus;

    if (spec == nullptr || status == nullptr) {
        return;
    }
    const char *at = spec;

    for (int k = 0; k < 3 && *at != '\0'; k++) {
        int item = std::atoi(at);
        int count = std::strchr(at, ':') != nullptr ? std::atoi(std::strchr(at, ':') + 1) : 0;

        status->item_pack.quick_item_slot[k] = (s16) (item >= ITEM_DUNGEON_START && count > 0 ? item : -1);
        status->item_pack.quick_item_qty[k] = (s16) (item >= ITEM_DUNGEON_START && count > 0 ? count : 0);
        status->active_item_vol[k] = item >= ITEM_DUNGEON_START && count > 0 ? ItemDataToHaveCopy(item) : 0; // (coop-p2feather2: a feather's uses)
        at += std::strcspn(at, ",");
        at += *at != '\0' ? 1 : 0;
    }
    std::fprintf(stderr, "coop-inv: test: the party's quick-use slots %d x%d, %d x%d, %d x%d\n", status->item_pack.quick_item_slot[0],
                 status->item_pack.quick_item_qty[0], status->item_pack.quick_item_slot[1], status->item_pack.quick_item_qty[1],
                 status->item_pack.quick_item_slot[2], status->item_pack.quick_item_qty[2]);
}

// The quick-use slots her D-pad Left and Right pick between: her own bag's, her pick bag.selected.
static ITEM_PACK &SlotPack() {
    return BodyBag().pack; // coop-six (G1)
}

int PartnerSlotItem() {
    P2Bag     &bag = BodyBag();
    ITEM_PACK &pack = SlotPack();

    bag.selected = std::clamp((int) bag.selected, 1, 3);

    int item = pack.quick_item_slot[bag.selected - 1];
    return item >= ITEM_DUNGEON_START && pack.quick_item_qty[bag.selected - 1] > 0 ? item : -1;
}

bool SpendFromSlot(int item) {
    // The invuse twin spends from the party's pack instead (PartnerPack gives it).
    if (!OwnBags()) {
        return false;
    }

    P2Bag &bag = BodyBag();
    int    k = bag.selected - 1;

    if (k < 0 || k > 2 || bag.pack.quick_item_slot[k] != item || bag.pack.quick_item_qty[k] <= 0) {
        return false;
    }

    if (--bag.pack.quick_item_qty[k] <= 0) {
        bag.pack.quick_item_slot[k] = -1;
        bag.pack.quick_item_qty[k] = 0;
        bag.active_item_vol[k] = 0;
    } else {
        bag.active_item_vol[k] = ItemDataToHaveCopy(item);
    }

    return true;
}

// coop-revive
// (coop-six6: players 3-6 from their own bags, in their own BodyScope; player 2 the partner slot's as before)
int RevivePowders(int player) {
    return Held(PartnerPack(player), ITEM_REVIVAL_POWDER); // (R3 S4: by player, no scope)
}

bool SpendRevivePowder(int player) {
    ITEM_PACK &pack = PartnerPack(player);
    bool       party = &pack == &UserStatus->item_pack;
    int        left = Take(pack, party ? UserStatus->active_item_vol : BagOf(player).active_item_vol, ITEM_REVIVAL_POWDER, party);

    const std::string from = party ? std::string("the party's pack") : "P" + std::to_string(player) + "'s bag"; // (any player's own bag alike)

    std::printf("coop-inv: P%d spends a Revive Powder from %s: %s, %d left\n", player, from.c_str(), left >= 0 ? "spent" : "none", Held(pack, ITEM_REVIVAL_POWDER));
    return left >= 0;
}

// coop-downrevive: how many of an item player's own bag holds (the party's pack for player 1, or while the bags are shared), and one
// spent from it (the death menu's Stand-in Powder), said in one line; false when there was none.
int BagHeld(coop::PlayerNum player, int item) {
    return Held(PartnerPack(player), item);
}

bool SpendBagItem(coop::PlayerNum player, int item) {
    ITEM_PACK &pack = PartnerPack(player);
    const bool party = &pack == &UserStatus->item_pack;
    const int  left = Take(pack, party ? UserStatus->active_item_vol : BagOf(player).active_item_vol, item, party);

    std::printf("coop-inv: P%d spends item %d from %s: %s, %d left\n", player.n(), item, party ? "the party's pack" : "its own bag", left >= 0 ? "spent" : "none",
                Held(pack, item));
    return left >= 0;
}

void PartnerSlotAssign(int item) {
    P2Bag    &bag = BodyBag(); // (the panel's body's own: coop-onepath S4, was player 2's)
    const int who = BodyBagOwner();
    int       k = bag.selected - 1;

    if (!BagItem(item) || bag.pack.quick_item_slot[k] == item) {
        return;
    }

    // In another slot already: the two slots change places.
    for (int j = 0; j < 3; j++) {
        if (j != k && bag.pack.quick_item_slot[j] == item) {
            std::swap(bag.pack.quick_item_slot[j], bag.pack.quick_item_slot[k]);
            std::swap(bag.pack.quick_item_qty[j], bag.pack.quick_item_qty[k]);
            std::swap(bag.active_item_vol[j], bag.active_item_vol[k]);
            std::printf("coop-inv: P%d slots %d and %d change places\n", who, j + 1, k + 1);
            return;
        }
    }

    // What the slot held goes back into the bag (there is room: the slot's copies are counted as
    // carried already), then every copy of the item in the bag moves into the slot.
    if (bag.pack.quick_item_slot[k] != -1) {
        int old = bag.pack.quick_item_slot[k];

        for (int q = 0; q < bag.pack.quick_item_qty[k]; q++) {
            Put(bag.pack, old, q == 0 && bag.active_item_vol[k] > 0 ? bag.active_item_vol[k] : ItemDataToHaveCopy(old));
        }
    }

    int count = 0;
    int volume = 0;

    for (int i = 0; i < bag.pack.num && i < 103; i++) {
        if (bag.pack.item[i] == item) {
            volume = count == 0 ? bag.pack.item_vol[i] : volume;
            bag.pack.item[i] = -1;
            bag.pack.item_vol[i] = 0;
            count++;
        }
    }

    bag.pack.quick_item_slot[k] = (s16) (count > 0 ? item : -1);
    bag.pack.quick_item_qty[k] = (s16) count;
    bag.active_item_vol[k] = count > 0 ? volume : 0;
    SndSePlay(count > 0 ? MENU_SOUND_CONFIRM : MENU_SOUND_REFUSE, -1, 0);
    std::printf("coop-inv: P%d slot %d holds item %d x%d\n", who, k + 1, item, count);
}

std::string SlotsLine() {
    P2Bag      &bag = BodyBag();
    std::string line;

    for (int k = 0; k < 3; k++) {
        int         item = bag.pack.quick_item_slot[k];
        std::string cell = item >= ITEM_DUNGEON_START ? Name(item) + " x" + std::to_string(bag.pack.quick_item_qty[k]) : std::string("-");

        if (k + 1 == bag.selected) {
            cell = "[" + cell + "]";
        }

        line += (k == 0 ? "" : "  ") + cell;
    }

    return line;
}

namespace {

// What the top of the screen last drew, for the test, and the items whose icons are in the HUD's
// cells on player 2's copy (-2 when none have been put there).
struct Drawn {
    bool valid = false;
    int  items[3] = {-1, -1, -1};
    int  counts[3] = {};
    int  selected = 0;
};

Drawn g_drawn;
COOP_LOCAL(g_drawn, "this copy's HUD draw record (draw only)");
int   g_icons[3] = {-2, -2, -2};
COOP_LOCAL(g_icons, "this copy's HUD's cells (draw only)");
bool  g_icons_again = false; // coop-keydoor: the HUD's cells to be filled again once the icon sheet is back (CoopHudIconsAgain)
COOP_LOCAL(g_icons_again, "this copy's HUD's cells (draw only)");

// Player 2's own window: its linked copy, with separate bags. The invslotsdraw twin draws player 1's.
bool PlayerTwoView() {
    // coop-dungeonp2: apart, her copy plays from the game's own pack, which holds her bag there (CoopWorldsBagsBack).
    // coop-six5 (M5 tail): a copy whose own player is 3-6 shows its own bag's quick slots too (OwnBagOf), not player 1's.
    // DC_COOP_MUTATE=quickslots_p2_only (twin): player 2's copy alone, as before.
    const coop::MaybePlayer local = coop::LinkPlayer();
    const bool own = local.joiner() && !(coop::PastFirstSeat(local) && (Mutated("quickslots_p2_only") || OwnBagOf(local) == nullptr));

    return OwnBags() && own && !CoopWorldsPairApart();
}

// The bag this copy's HUD cells show while PlayerTwoView: its own player's (every joiner alike).
P2Bag &ViewBag() {
    return BagOf(coop::LinkPlayer());
}

// coop-crash2 (Jep's 2026-10-27 run, P1's copy): the cell copy BtItemListCashFlag starts at the next draw (DngActiveItemTextureCopy,
// CoopQuickSlotTextureCopy, DngActiveWeaponTextureCopy) looks up "itemicon", "wepicon" and "itempack" by name, and the port's
// setItemToReserved faults on any one missing. On the copy whose player is P1 no icon sheet is loaded on a floor (coop_hud's 0x43 is
// P2's copy's): the first are a menu's. P2's menu beside the world loads "itemicon" a tick before "wepicon" (it had just dropped the
// floor's blocks), and the copy, set on "itemicon" alone, faulted on "wepicon". The twin (DC_COOP_MUTATE=cellsheets): that old gate.
bool CellCopySheetsLoaded() {
    char item[] = "itemicon";
    char weapon[] = "wepicon";
    char page[] = "itempack";

    if (Mutated("cellsheets")) {
        return TexManager.GetTexture(item, -1) != nullptr;
    }

    return TexManager.GetTexture(item, -1) != nullptr && TexManager.GetTexture(weapon, -1) != nullptr &&
           TexManager.GetTexture(page, -1) != nullptr;
}

// coop-weaponpic (the own HUD's weapon picture blank on player 1's floor after a state load, seen in coop-six5's party-row frames, Jep
// 11-23): the refill above waited
// for "itemicon", which only itemlst.img holds, and nothing loads it again after a state set where the copy's player is 1 (the state set
// enters it again only in player 2's own icon block, 0x43; retail loads it at each floor's start, LoadActiveItemIcon, into the temporary
// block 0x28, and a state set carries no such load). So the weapon picture by the gauge (DngActiveWeaponTextureCopy) and the item cells
// stayed blank until something loaded an "itemicon" for its own ends: a menu (or, on coop-six5, the party rows' NEAR-DEATH sheet:
// dunmenu5.pak's btlmenu.img holds one too, so its HUD hung on whether a player was down). Now the refill loads itemlst.img itself into 0x28, as a floor's
// start does (texture state only, at most once a second while it will not load). DC_COOP_MUTATE=cellsheets_wait (twin): it waits, as before.
void ItemSheetsBack() {
    COOP_LOCAL_FN(own) static std::vector<u_long128> file;
    COOP_LOCAL_FN(own) static int                    wait = 0;

    if (wait > 0) {
        wait--;
        return;
    }
    wait = 60;
    file.assign((512 * 1024 + 64) / sizeof(u_long128), u_long128{});
    u_char   *data = reinterpret_cast<u_char *>(file.data()) + (64 - reinterpret_cast<std::uintptr_t>(file.data()) % 64) % 64;
    char      name[] = "itemlst.img";
    const int size = LoadFileMenuData(name, reinterpret_cast<unsigned int *>(data));

    if (size <= 0 || size > 512 * 1024) {
        std::fprintf(stderr, "coop: cannot load itemlst.img for the HUD's cells (%d bytes)\n", size);
        return;
    }
    SetTempTexture(0x28, reinterpret_cast<char *>(data));
    std::fprintf(stderr, "coop: the HUD's icon sheets (itemlst.img) loaded for its cells after the state set (block 0x28, as a floor's start): itemicon %s, wepicon %s\n",
                 TexManager.GetTexture((char *) "itemicon", -1) != nullptr ? "there" : "missing",
                 TexManager.GetTexture((char *) "wepicon", -1) != nullptr ? "there" : "missing");
}

} // namespace

ITEM_PACK *CoopTopSlots(ITEM_PACK *players, int *selected) {
    ITEM_PACK *pack = players;

    // coop-keydoor: after a join's apply the cells (itempack, a blank page there) are filled again, either player's view, as
    // soon as the sheets the copy reads are all loaded (CellCopySheetsLoaded; the game's copy faults on a missing one).
    // (Not while the replay runs: its frames are not drawn, and the copy, a draw, would be lost with them.)
    if (g_icons_again && !NetplayCatchUnderWay() && !CellCopySheetsLoaded() && TexManager.GetTexture((char *) "itempack", -1) != nullptr &&
        !Mutated("cellsheets_wait")) {
        ItemSheetsBack(); // (coop-weaponpic: the sheets a floor's start loads, when the state set left them out)
    }
    if (g_icons_again && !NetplayCatchUnderWay() && CellCopySheetsLoaded()) {
        g_icons_again = false;
        g_icons[0] = g_icons[1] = g_icons[2] = -2;
        BtItemListCashFlag = 1;
        std::fprintf(stderr, "coop: the HUD's item cells filled again after the state set\n");
    }

    if (PlayerTwoView()) {
        pack = &ViewBag().pack;
        *selected = ViewBag().selected;

        static const bool trace = TestEnv("DC_COOP_INVTRACE") != nullptr;
        if (trace) {
            std::fprintf(stderr, "coop-inv: top slots P%d %d %d %d sel %d\n", coop::LinkPlayer().n(), pack->quick_item_slot[0], pack->quick_item_slot[1],
                         pack->quick_item_slot[2], *selected);
        }

        // A menu copies player 1's icons into the cells as it closes: off the floor, ours are gone.
        if (!CoopPlainPlay()) {
            g_icons[0] = g_icons[1] = g_icons[2] = -2;
        }

        // New items in player 2's slots: their icons go into the HUD's cells at the next draw's start
        // (DunMainDraw reloads the icon sheet, block 0x28, and copies them while this is set), but
        // only once the game has loaded that sheet: reloading a block never loaded faults. Drawing only.
        bool changed = false;

        for (int k = 0; k < 3; k++) {
            changed = changed || (g_icons[k] != pack->quick_item_slot[k] && pack->quick_item_slot[k] >= ITEM_DUNGEON_START);
        }

        if (changed && CellCopySheetsLoaded()) {
            BtItemListCashFlag = 1;
        }
    }

    g_drawn.valid = true;
    g_drawn.selected = *selected;

    for (int k = 0; k < 3; k++) {
        g_drawn.items[k] = pack->quick_item_slot[k];
        g_drawn.counts[k] = pack->quick_item_qty[k];
    }

    return pack;
}

void CoopHudIconsAgain() {
    g_icons_again = true;
}

void CoopQuickSlotTextureCopy() {
    if (!PlayerTwoView()) {
        return;
    }

    char source[] = "itemicon";
    char target[] = "itempack";

    for (int k = 0; k < 3; k++) {
        int item = ViewBag().pack.quick_item_slot[k];

        g_icons[k] = item;

        if (item < ITEM_DUNGEON_START) {
            continue;
        }

        COM_ITEM_INFO *info = GetCommonItemInfo(item);
        static const bool trace = TestEnv("DC_COOP_INVTRACE") != nullptr;

        if (trace) {
            std::fprintf(stderr, "coop-inv: icon slot %d item %d info %p icon %d sheet %p cells %p\n", k + 1, item, (void *) info,
                         info != nullptr ? info->icon_index : -1, (void *) TexManager.GetTexture(source, -1),
                         (void *) TexManager.GetTexture(target, -1));
        }

        if (info != nullptr && TexManager.GetTexture(source, -1) != nullptr && TexManager.GetTexture(target, -1) != nullptr) {
            int icon = info->icon_index;

            if (icon >= 0 && icon <= 256) {
                setItemToReserved(source, (icon % 8) * 32, (icon >> 3) * 32, target, k * 32 + 32, 0);
            }
        }
    }
}

bool DrawnSlots(int items[3], int counts[3], int *selected) {
    for (int k = 0; k < 3; k++) {
        items[k] = g_drawn.items[k];
        counts[k] = g_drawn.counts[k];
    }

    *selected = g_drawn.selected;
    return g_drawn.valid;
}

// coop-dranscheat (coop_inventory.hpp)
static int g_cheat_own_debug = -1; // this copy's own file value of game.debug_mode, noted before a joiner takes the host's (the twin's read)
COOP_LOCAL(g_cheat_own_debug, "this copy's own file value of game.debug_mode, noted before a joiner takes the host's (the twin's read)");

void DransCheatNoteOwnDebug(bool on) {
    if (g_cheat_own_debug < 0) {
        g_cheat_own_debug = on ? 1 : 0;
    }
}

bool DransCheatOn() {
    static const bool env = [] {
        const bool set = TestEnvOn("DC_QA_CHEATS");
        if (set) {
            std::printf("coop-inv: test cheats on (DC_QA_CHEATS)\n");
        }
        return set;
    }();
    if (env) {
        return true;
    }

    // coop-debuggate: also on with debug mode, as the session agrees it: game.debug_mode is one of the settings a link shares (a joiner
    // plays by the host's, NetplayHelloAdopt), so every copy reads the same value, as the cheat's give on the agreed pads needs
    // (a feather on one copy only is a desync). Never the copy's own file. DC_COOP_MUTATE=dranscheat_own (twin): the own file's.
    const bool agreed = dc::platform::ConfigGet().debug_mode;
    const bool on = Mutated("dranscheat_own") && g_cheat_own_debug >= 0 ? g_cheat_own_debug != 0 : agreed;
    COOP_LOCAL_FN(log) static bool said = false;

    if (on && !said) {
        said = true;
        std::printf("coop-inv: test cheats on (game.debug_mode%s)\n", Mutated("dranscheat_own") ? ", this copy's own: twin" : ", the session's");
    }
    return on;
}

void DransCheatGive(int index) {
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    if (status == nullptr || index < 0 || index > 1) {
        return;
    }

    // Entry index's bag on this copy now: the game's pack unless the bags are separate and the other player's is swapped in
    // there (her copy apart, CoopWorldsBagsSwapped; her menu, MenuP2BagInPack), as the bag screen's send reads it.
    const bool partner_in_game = OwnBags() && MenuP2BagInPack() != CoopWorldsBagsSwapped();
    auto       in_game = [&](int k) { return !OwnBags() || (k == 1) == partner_in_game; };
    // (out of the game's pack: player 1's in the swapped-in player's record (AsideBag), the cheat's player 2 (the run's joiner) in its own)
    auto       record = [&](int k) -> P2Bag & { return k == 0 ? AsideBag() : BagOf(TestJoinerPlayer()); };
    ITEM_PACK &pack = in_game(index) ? status->item_pack : record(index).pack;
    std::int32_t *vol = in_game(index) ? status->active_item_vol : record(index).active_item_vol;
    const long long tick = (long long) NetplayLinkTick();
    // coop-p2throw: DC_QA_CHEAT_ITEM=<item> gives that item instead of the feather (a test hook: a thrown item for her Square).
    static const int give = TestEnvInt("DC_QA_CHEAT_ITEM", ITEM_DRAN_S_FEATHER);

    if (Mutated("dranscheat")) {
        std::printf("coop-inv: dranscheat P%d at link tick %lld: twin, nothing given\n", index + 1, tick);
        return;
    }

    if (pack.quick_item_slot[0] == give && pack.quick_item_qty[0] > 0) {
        pack.quick_item_qty[0]++;
    } else {
        // What the slot held goes back into the bag first, as PartnerSlotAssign does; refused when the bag has no room for it.
        const int old = pack.quick_item_slot[0] >= ITEM_DUNGEON_START ? pack.quick_item_slot[0] : -1;
        const int old_qty = old >= 0 ? pack.quick_item_qty[0] : 0;
        int       free = 0;

        for (int i = 0; i < pack.num && i < 103; i++) {
            free += pack.item[i] < ITEM_DUNGEON_START ? 1 : 0;
        }

        if (free < old_qty) {
            std::printf("coop-inv: dranscheat P%d at link tick %lld refused: no bag slot for slot 1's item %d x%d\n", index + 1, tick, old,
                        old_qty);
            return;
        }

        for (int q = 0; q < old_qty; q++) {
            Put(pack, old, q == 0 && vol[0] > 0 ? vol[0] : ItemDataToHaveCopy(old));
        }

        pack.quick_item_slot[0] = give;
        pack.quick_item_qty[0] = 1;
        vol[0] = ItemDataToHaveCopy(give);
    }

    g_icons_again = true; // the HUD's cells take the new icon once the sheet is loaded (drawing only)

    const ITEM_PACK &one = in_game(0) ? status->item_pack : record(0).pack;
    const ITEM_PACK &two = in_game(1) ? status->item_pack : record(1).pack;
    std::printf("coop-inv: dranscheat P%d at link tick %lld: P1 slot 1 item %d x%d, P2 slot 1 item %d x%d\n", index + 1, tick,
                one.quick_item_slot[0], one.quick_item_qty[0], two.quick_item_slot[0], two.quick_item_qty[0]);
}

void BagSizeTestTick(); // coop-bags (below)
void OverflowTestTick(); // coop-bagoverflow (below)

// coop-bags test hook (w-town-apart -Case bagup): the sizes, labelled, on this copy.
void BagSizesSay(const char *label) {
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    if (status != nullptr) {
        std::fprintf(stderr, "coop-inv: bag sizes %s (player %d's copy): the game's pack %d, the other bag %d\n", label, coop::LinkPlayer().n(),
                     (int) status->item_pack.num, (int) BagOf(TestJoinerPlayer()).pack.num);
    }
}

// coop-bags: the test hooks, every tick in the dungeon (InventoryStep), the town (CoopTownStep) and a room (CoopTownInteriorStep).
void BagSizeStep() {
    BagSizeTestTick();
}

void InventoryStep(bool playing) {
    g_ticks++;
    if (COOP_LOCAL_FN(test) static bool slotted = false; !slotted && NetplayStateFileLoaded() && !NetplayStateLoadPending() && UserStatus != nullptr) {
        slotted = true;
        InventoryTestSeatSlot(2); // (coop-foldbags test hook: player 2's own quick slot, DC_COOP_TEST_SEAT_SLOT=2)
    }

    if (g_notice_ticks > 0 && --g_notice_ticks == 0) { // (R3 S2b: said, for the rows: a notice ends on every floor tick's count)
        std::fprintf(stderr, "coop-inv: the notice '%s' ended on player %d's copy at link tick %lld\n", g_notice.c_str(), coop::LinkPlayer().n(),
                     (long long) NetplayLinkTick());
    }

    BagSizeTestTick(); // (no size copy here: the writers set it, see BagSizeTo's comment)
    OverflowTestTick();
    InventoryTestTick();
    StepPlayerOne(playing);
}

int PanelPages() {
    return OwnBags() ? 3 : 2;
}

const char *InventoryNotice() {
    return g_notice_ticks > 0 ? g_notice.c_str() : "";
}

void InventoryBytes(std::vector<unsigned char> &out) {
    // (the version-2 bytes: coop-p2.dat's prefix and the state set's bag hold player 2's bag record, by the file's layout; players 3-6 are
    // the DCPN records and the registry's g_bags)
    const P2Bag &bag = JoinerBagAt(1);
    const auto  *pack = reinterpret_cast<const unsigned char *>(&bag.pack);
    const auto  *vol = reinterpret_cast<const unsigned char *>(bag.active_item_vol);

    out.insert(out.end(), pack, pack + sizeof bag.pack);
    out.insert(out.end(), vol, vol + sizeof bag.active_item_vol);
    out.push_back((unsigned char) (bag.gilda & 0xFF));
    out.push_back((unsigned char) (bag.gilda >> 8));
    // (coop-bagoverflow: the bag's overflow flag in the selection byte's top bit, which a selection of 1 to 3 never uses (an older
    // file has it clear): a resync and the slot's file carry it and the checksum reads it with the rest of the bag.
    out.push_back((unsigned char) (bag.selected | (bag.overflow != 0 ? 0x80 : 0)));

    // coop-worldkeys: the party's key ring after the bag (the save's file, the link's state, the checksum); an older file
    // ends before it.
    if (RingOn()) {
        const auto *ring = reinterpret_cast<const unsigned char *>(&SharedRing());

        out.insert(out.end(), ring, ring + sizeof(ITEM_PACK));
    }
}

void MoreBagsHashBytes(std::vector<unsigned char> &bytes); // (below, with the profile bags)
void MoreBagBytes(coop::PlayerNum player, std::vector<unsigned char> &bytes);

std::uint32_t InventoryHash() {
    std::vector<unsigned char> bytes;
    std::uint32_t              hash = 2166136261u;

    InventoryBytes(bytes);

    MoreBagsHashBytes(bytes); // coop-six wave 4 (S2)

    // Items in flight from a steal, and who stole each: where they fly and whose bag they land in. Only on a
    // dungeon's floor: NowDngMap stays set once the game has been in a dungeon, so a host back in town from one
    // hashed its stale steal slots and a joiner fresh from town did not (a catch-up join went OUT OF SYNC every
    // checksum and no resync healed it: bagjoin.ps1). The stale_steal twin keeps the old test.
    if (NowDngMap != nullptr && (mode == GAME_MODE_DUNGEON)) {
        for (int i = 0; i < STEAL_ITEM_MAX; i++) {
            std::int32_t slot[3] = {static_cast<std::int32_t>(StealItem.state[i]), StealItem.state[i] == StealItemState::None ? -1 : StealItem.aux_state[i],
                                    StealItem.state[i] == StealItemState::None ? -1 : StealItem.item[i]};
            const auto *raw = reinterpret_cast<const unsigned char *>(slot);

            bytes.insert(bytes.end(), raw, raw + sizeof slot);
        }
    }

    for (unsigned char byte : bytes) {
        hash = (hash ^ byte) * 16777619u;
    }

    return hash;
}

// coop-six6 (B4: steals per player): a steal slot's aux_state names whose it is: -1 player 1's (retail's), 2 the partner body's
// (player 2's) and 3 hers handed back to player 1's tick, as before; players 3-6's body slot s (2-5) flying home 10 + s, handed
// back 20 + s. In the checksum and the state set as every slot's word is. StealBodySlot: the body slot a hit's steal goes to, -1
// player 1's. DC_COOP_MUTATE=steal_p2_only (twin): players 3-6's steals are player 1's, as before.
int StealBodySlot(int owner) {
    if (!OwnBags()) {
        return -1;
    }
    const int slot = HitBodySlot(owner);

    return slot >= 1 && slot < kMaxPlayers && !(slot >= 2 && Mutated("steal_p2_only")) ? slot : -1;
}

// (coop-sixlintdown: one encoding for every body slot 1-5, the partner's 11 and 21 now: it was 2 and 3, players 3-6's 12-15 and 22-25)
int StealCodeFlying(int slot) {
    return 10 + slot;
}

int StealCodeHanded(int slot) {
    return 20 + slot;
}

// The body slot of a slot's code (flying or handed back), -1 player 1's.
int StealCodeSlot(int code) {
    return code >= 11 && code < 10 + kMaxPlayers ? code - 10 : code >= 21 && code < 20 + kMaxPlayers ? code - 20 : -1;
}

int StealRoomCheck(int owner, int item) {
    const int slot = StealBodySlot(owner);

    if (slot < 0) {
        return ((CDngStatusData *) UserStatus)->CheckItemGet(item);
    }
    return PartnerCheckItemGet(slot + 1, item); // (its own bag)
}

void StealSet(float *position, int item, int owner) {
    int slot = -1;

    for (int i = 0; i < STEAL_ITEM_MAX && slot == -1; i++) {
        slot = StealItem.state[i] == StealItemState::None ? i : -1;
    }

    StealItem.Set(position, item);

    // The invsteal twin leaves every steal player 1's, as retail does.
    const int body = StealBodySlot(owner);

    if (slot != -1 && body >= 0 && !Mutated("invsteal")) {
        StealItem.aux_state[slot] = StealCodeFlying(body);
        std::printf("coop-inv: player %d steals item %d (slot %d)\n", body + 1, item, slot); // (coop-onepath S4: one line, was "P2" for player 2)
    }
}

void InventoryNewGame() {
    for (int p = 0; p < kMaxPlayers; p++) { // (every joiner's bag, and the DCPN records' tails)
        g_bags[p] = P2Bag{};
        g_more_tail[p].clear();
    }
    g_more_record = kRecordSize;
    RingClear();
    g_notice_ticks = 0;
}

void InventoryWrite(std::vector<unsigned char> &out) {
    const std::uint32_t header[2] = {kFileMagic, kFileVersion};
    const auto         *bytes = reinterpret_cast<const unsigned char *>(header);

    out.insert(out.end(), bytes, bytes + sizeof header);
    InventoryBytes(out);
}

bool InventoryRead(const unsigned char *data, std::size_t size) {
    std::uint32_t header[2];
    P2Bag         bag;
    std::size_t   need = sizeof header + sizeof bag.pack + sizeof bag.active_item_vol + 3;

    if (data == nullptr || size < need) {
        return false;
    }

    std::memcpy(header, data, sizeof header);

    if (header[0] != kFileMagic || header[1] != kFileVersion) {
        return false;
    }

    data += sizeof header;
    std::memcpy(&bag.pack, data, sizeof bag.pack);
    data += sizeof bag.pack;
    std::memcpy(bag.active_item_vol, data, sizeof bag.active_item_vol);
    data += sizeof bag.active_item_vol;
    bag.gilda = (std::uint16_t) (data[0] | (data[1] << 8));
    bag.selected = std::clamp((int) (data[2] & 0x7F), 1, 3);
    bag.overflow = (data[2] & 0x80) != 0 ? 1 : 0; // coop-bagoverflow

    if (bag.pack.num <= 0 || bag.pack.num > 100) {
        return false;
    }

    bag.seeded = true;
    g_bags[1] = bag; // (the version-2 bytes' bag: player 2's record, by the file's layout)

    // coop-worldkeys: the ring, when the bytes carry one (a file from before has none: the ring stays as it is, and the
    // keys the save holds in the bags are moved into it after the load).
    if (size >= need + sizeof(ITEM_PACK)) {
        ITEM_PACK ring;

        std::memcpy(&ring, data + 3, sizeof ring);
        if (ring.num == 103) {
            g_key_ring = ring;
        }
    }
    // coop-bags: the bag just read (a save's coop-p2.dat, a join's state) may be of another size than the game's pack (a save from
    // before the party's size; the joiner's pack comes with the state set): both take the larger, kept bags too.
    // DC_COOP_MUTATE=bagsize_read (twin): not done.
    if (!Mutated("bagsize_read")) {
        BagSizeNow();
    }
    return true;
}
