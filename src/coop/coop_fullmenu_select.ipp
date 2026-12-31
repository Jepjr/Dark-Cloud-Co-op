// coop_fullmenu.cpp's part: the item select beside the menu. Included by coop_fullmenu.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- the item select beside the menu (Jep's note 34, 2026-10-25: "If P1 opens the use item while P2 has the menu
// open, it locks the use item menu over P2s menu") ---------------------------------------------------------------------
// A script's item window (a door's "use an item", BtMiniItemSelect) asked for by the player not in the menu. Retail's
// opening (BtMiniItemSelect_Loop's step 2) takes texture block 0x18 and read_buffer, both the open menu's, and its
// game mode (BT_GAME_MODE_ITEM_SELECT) ends the menu. Here it opens on a texture block, work buffer and game pad of its
// own, its owner's pad steps it, and it draws on its owner's copy only (the other's into the hidden target) while the
// menu steps and draws as before. Its window shows the live world behind it (the frame is captured each tick). The
// script waits on step 4 (BtMiniItemSelect_Loop does nothing there) and finishes with step 3 as retail's does. When
// the menu closes first, the window goes on as retail's (BtGameModeFlag ITEM_SELECT, its pad's modes on GamePad).
struct ItemSelect {
    bool          live = false;
    int           owner = 0;
    int           ticks = 0;
    CGamePad      pad;
    InputPadState before{};
};

ItemSelect g_select;

constexpr int         kSelectBlock = kSecondBlocks[0]; // free: no second menu while it is open
constexpr std::size_t kSelectBufferBytes = 4u << 20;   // eventmnu2.pak is far smaller

void TrySelectOpen() {
    if (g_select.live || gameTask != GAME_TASK_SCRIPT_ITEM_SELECT || BtMiniItemSelect_Sled != 2 || g_second.live) {
        return;
    }

    static const char kSelectArena = 0;
    u_int            *read = read_buffer;

    g_select = ItemSelect{.live = true, .owner = g_full.owner == 1 ? 2 : 1};
    g_select.pad = GamePad;
    g_select.pad.AutoRepeatOff();
    g_select.pad.MenuModeOff();
    NetplayPlayerPad(coop::PlayerFromWire(g_select.owner), g_select.before);
    SoundOwner sound(g_select.owner); // coop-menuse: the item window's sounds are its player's

    // Retail's step 2, on the select's own block, buffer and pad.
    frameCaputer = 0;
    driveStepHold = 0;
    miniItemSelNo = -1;
    std::swap(GamePad, g_select.pad);
    read_buffer = reinterpret_cast<u_int *>(ArenaBlock(&kSelectArena, kSelectBufferBytes));
    InitEventItemSelect(kSelectBlock, BtEventInfo.item_select_list, &UserStatus->item_pack, 0xB4, 0xD2, BtEventInfo.item_select_filtered, 0);
    read_buffer = read;
    std::swap(GamePad, g_select.pad);
    BtMiniItemSelect_Sled = 4;
    std::printf("coop-fullmenu: player %d's item select opens beside player %d's menu\n", g_select.owner, g_full.owner);
}

// Its tick, after the menus' draw: its step and draw (the draw on its owner's copy), the world behind it captured.
void StepSelect() {
    if (!g_select.live) {
        return;
    }

    const coop::MaybePlayer local = coop::LinkPlayer();
    const bool shown = local.none() || local == coop::PlayerFromWire(g_select.owner);
    gfx::TextureHandle previous = gfx::CurrentRenderTarget();

    if (!shown) {
        if (g_hidden == gfx::kNullTexture) {
            g_hidden = gfx::CreateRenderTarget(640, 480, true);
        }
        gfx::SetRenderTarget(g_hidden);
    }

    PlayerPadIn(g_select.pad, g_select.owner, g_select.before);
    std::swap(GamePad, g_select.pad);
    int done;
    {
        SoundOwner sound(g_select.owner); // coop-menuse
        done = EventItemSelectLoop(&miniItemSelNo);
    }
    std::swap(GamePad, g_select.pad);

    if (!shown) {
        gfx::SetRenderTarget(previous);
    }

    if (g_select.ticks++ % 60 == 0) {
        std::printf("coop-fullmenu: player %d's item select open %d ticks, drawn %s\n", g_select.owner, g_select.ticks - 1, shown ? "here" : "hidden");
    }

    frameCaputer = done == 0 ? 1 : 0;
    if (done != 0) {
        g_select.live = false;
        BtMiniItemSelect_Sled = 3;
        std::printf("coop-fullmenu: player %d's item select closes after %d ticks (item %d)\n", g_select.owner, g_select.ticks, miniItemSelNo);
    }
}

// The menu closes (or ends) with the select open: the select goes on as retail's.
void SelectToRetail() {
    if (!g_select.live) {
        return;
    }

    g_select.live = false;
    GamePad = g_select.pad;
    frameCaputer = 0;
    BtMiniItemSelect_Sled = 3;
    BtGameModeFlag = BT_GAME_MODE_ITEM_SELECT;
    std::printf("coop-fullmenu: the menu closed with player %d's item select open: it goes on alone\n", g_select.owner);
}

} // namespace

// coop-menudepth (Jep's pack 8 playtest, 11-04: Toan drawn on his Weapons page where the weapon spins, seen from behind):
// retail's menu frames draw the menu alone, over a depth buffer the frame start cleared. A menu beside the world draws over
// the world's frame, its depth still there, so the page's 3D (the weapon models, ~60 out from the menu camera) was tested
// against the world's: with the game's camera close behind Toan his body hid them, and the dimmed still showed him in their
// place. Before such a menu draws the depth is cleared, on the copy that shows it.
// DC_COOP_TEST_MENU_DEPTH=1: on the Weapons page, its models ready, the depth at (320, 400) after the frame (a spot no page
// model reaches, the world's floor or Toan under it) is read back each draw (mglib's slot 15) and logged.
void MenuOverWorldDepth(int owner) {
    COOP_TEST_SWITCH(bool, probe, TestEnvInt("DC_COOP_TEST_MENU_DEPTH", 0) != 0);
    COOP_LOCAL_FN(log) static int logged = 0;
    COOP_LOCAL_FN(log) static int ready = 0;
    COOP_LOCAL_FN(log) static int counted = -1; // (a warm pair's next job logs its own three)

    if (counted != TestJobGeneration()) {
        counted = TestJobGeneration();
        logged = 0;
        ready = 0;
    }

    MGClearZBuffer(0);
    if (!probe) {
        return;
    }
    const bool page = BattleMenuFlag == BTLMENU_STATE_WEAPON && MenuExTextureReadFlag == MENU_EX_TEX_READY;

    ready = page ? ready + 1 : 0;
    // (the read is queued for this frame's end and comes back with a later one: the first few readings are the page's opening)
    if (ready > 10 && mgPickZBuff[15].enable != 0 && logged < 3) {
        logged++;
        std::printf("coop-menudepth: test: player %d's Weapons page: world depth under it %d (%s) at link tick %lld\n", owner,
                    (int) mgPickZBuff[15].z, mgPickZBuff[15].z > 0 ? "kept" : "cleared", (long long) NetplayLinkTick());
    }
    mgPickZBuff[15].enable = page ? 1 : 0;
    mgPickZBuff[15].x = 320;
    mgPickZBuff[15].y = 400;
}

void MenuCameraSwap(MenuCameraOwn &own) {
    if (Mutated("localmenu_camera_here")) {
        return;
    }

    CCamera &world = MenuCamera;

    if (!own.set) {
        own.set = true;
        std::memcpy(own.pos, world.pos, sizeof own.pos);
        std::memcpy(own.ref, world.ref, sizeof own.ref);
        std::memcpy(own.next_pos, world.next_pos, sizeof own.next_pos);
        std::memcpy(own.next_ref, world.next_ref, sizeof own.next_ref);
        own.roll = world.roll;
        own.limit_move = world.limit_move;
        own.speed = world.speed;
        own.angle_h = world.angle_h;
        own.angle_v = world.angle_v;
        own.snap_range = world.snap_range;
    }
    std::swap(own.pos, world.pos);
    std::swap(own.ref, world.ref);
    std::swap(own.next_pos, world.next_pos);
    std::swap(own.next_ref, world.next_ref);
    std::swap(own.roll, world.roll);
    std::swap(own.limit_move, world.limit_move);
    std::swap(own.speed, world.speed);
    std::swap(own.angle_h, world.angle_h);
    std::swap(own.angle_v, world.angle_v);
    std::swap(own.snap_range, world.snap_range);
}

// coop-menuleakfix (train 49, t-menuleak-select: with Local menus 3a her menu is her own copy's, so his script item window
// ("use an item" at a door: the world's GAME_TASK_SCRIPT_ITEM_SELECT, BT_GAME_MODE_ITEM_SELECT) drew on every copy, under her
// open menu on hers, and that tick drew nothing else there, so her menu kept a black still): the window's loop (its step reads
// port 1, the agreed pad, on every copy alike) draws on the copy of the player it is for, player 1 (port 1's: coop-wave2), and into
// a target nobody sees on the others, which draw the world instead (DunMainDraw, its draw-only randoms aside, as a menu's
// copy draws the world behind it).
int ItemSelectLoop() {
    const coop::MaybePlayer local = coop::LinkPlayer();
    const int owner = 1; // (coop-wave2: port 1 is player 1's, menu_owner retired)

    if (local.none() || local == coop::PlayerFromWire(owner)) {
        return EventItemSelectLoop(&miniItemSelNo);
    }

    COOP_LOCAL_FN(log) static int hidden_ticks = 0;
    gfx::TextureHandle previous = gfx::CurrentRenderTarget();

    if (g_hidden == gfx::kNullTexture) {
        g_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    gfx::SetRenderTarget(g_hidden);
    const int done = EventItemSelectLoop(&miniItemSelNo);
    gfx::SetRenderTarget(previous);
    {
        // (the view the world's draw leaves is summed and read by the next tick's clip tests: his copy's tick drew only the
        // window, so this draw's view goes back, as a local menu's own copy keeps it, LocalPad)
        const RenderInfo view = mgRenderInfo;
        DrawRng          rng;
        DunMainDraw();
        mgRenderInfo = view;
    }
    if (hidden_ticks++ % 60 == 0) {
        std::printf("coop-fullmenu: player %d's script item window drawn hidden on player %d's copy, the world in its place\n", owner, local.n());
    }
    if (done != 0) {
        hidden_ticks = 0;
    }
    return done;
}

// coop-pt1109d (Jep's 11-09 playtest: OUT OF SYNC at tick 4500 on a floor, the save's byte 0x1d2, now_time 4.15 on his copy, 5.15 on hers). The ring's save-or-load and
// quit choosers are the port's, and BattleMenuInit, which starts everything else a menu has, left them as they were. A menu carried through a merge with its chooser up
// (FullMenuRetailToLocal, CoopTownMenuRetailToLocal) goes on from a copy of the globals, so the flag stayed set in them; the next menu to start from them, of any kind on
// any ring, opened with that chooser up and its first Cross took Save: InitMenuSave, whose EditSave writes the town's NowTime over the save's clock on that copy alone.
// Every menu's start now shuts them. DC_COOP_MUTATE=ring_chooser_stays (twin): as before.
void FullMenuStartsClean() {
    BagScreenTargetsClose("a menu starts"); // coop-sendtarget: a list left open by a menu that closed under it
    if (!Mutated("ring_chooser_stays")) {
        BattleMenuRingChoosersOff();
    }
}

bool FullMenuLive() {
    return g_full.live;
}

// coop-dungeonsuite (x-dungeon-suite small -Who 1 -Other menu: both copies hung for good): a menu beside the world reads its pack
// (dunmenu5.pak) into the background read list's first file and takes its textures from there once the read is done
// (BattleMenuAppear). Player 1's chest or Atla presentation starting meanwhile restarts that list with its own files
// (StartReadBG), so the menu then walked the item's model as a pack and never came back (GetPackFile on a non-pack). The
// presentation waits the few ticks until the menu's read is in. DC_COOP_MUTATE=menuload starts it at once (the twin).
bool FullMenuLoading() {
    static int waited = 0;

    if (!g_full.live || BtlMenuReadEndFlag != 0 || Mutated("menuload")) {
        waited = 0;
        return false;
    }

    // At most two seconds: a read that never ends must not hold player 1 for good.
    if (++waited > 120) {
        return false;
    }

    if (waited == 1) {
        std::printf("coop-fullmenu: a presentation waits for player %d's menu to finish reading\n", g_full.owner);
    }

    return true;
}

// coop-chestmenu (Jep's 2026-10-28 Steam run: "P2 was in a menu when P1 opened a chest", then the chest's animation broke and
// both crashed in DrawDungeon's MGDraw(itemBoxModel)): retail's dungeon menu works in read_buffer (BtlMenuBufferSet) and
// so do the chest, gate key and escape presentations (BtCashBuffer), which retail never runs together. Beside her menu his
// chest's files went over her menu's pack, and her pages' reads over his item model. The presentations take a block of
// their own (the same size, pinned, in the state set), and keep the open menu's read list (their StartReadBG cleared it:
// the menu finds its files by slot 0). DC_COOP_MUTATE=chestbuffer: read_buffer and the cleared list, as before (twin).
// coop-menubuffers (the follow-up to coop-crashmenuchar, DCO-155; found by its audit: her floor menu on its Items page while his story
// walk-in on Seda's floor began, her copy's crash in MenuCharaPolyDraw -> CCharacter::Step -> SetMotionEX): retail's floor menu works in
// read_buffer (BtlMenuBufferSet: its pak, message work, the Items page's character pack and the model built after it). Retail stands the
// floor while its menu is open; together a player's local menu runs beside the world, and the world's own reads go to read_buffer too:
// a floor's story script (ext memory: its sound bank and characters, read_buffer + 0 on) wrote over the menu's character, and its next
// step read a wild pointer. The menu works in a block of its own now, the size the second menu's proved (kSecondBufferQuads), pinned and
// in the state set. Every menu that opens on a floor starts there (the second's opening too, which copies what it put there to its own).
// DC_COOP_MUTATE=dunmenu_readbuffer (twin): read_buffer, as retail.
u_long128 *DungeonMenuWorkBuffer(u_long128 *retail) {
    static const char kDungeonMenuArena = 0;

    if (Mutated("dunmenu_readbuffer")) {
        return retail;
    }
    return reinterpret_cast<u_long128 *>(ArenaBlock(&kDungeonMenuArena, kSecondBufferQuads * 16));
}

// coop-menubuffers (the same audit): retail's Use Item window (InitEventItemSelect: a talk's or a door's Use Item, the fishing bait's)
// reads eventmnu2.pak into read_buffer and keeps reading it while it is open: its pictures a few ticks on, its message set (eventuse.bin,
// InitMenuMesSet) on every draw. Retail stands the town under it; together the town runs on beside the event that opened it, and the
// period's villager load (EdLoadVillager -> LoadFile2(read_buffer)) wrote over the pak: the bait window's texts read other bytes from
// then on. The window reads into a block of its own now (4 MB, as the item select beside a floor menu has; the pak is far smaller),
// pinned and in the state set. DC_COOP_MUTATE=itemselect_readbuffer (twin): read_buffer, as retail.
u_long128 *EventItemSelectBuffer(u_long128 *retail) {
    static const char kEventSelectArena = 0;

    if (Mutated("itemselect_readbuffer")) {
        return retail;
    }
    return reinterpret_cast<u_long128 *>(ArenaBlock(&kEventSelectArena, std::size_t{4} << 20));
}

// coop-menubuffers (the same audit, the same class as the Use Item window above): the other menus a town script opens through EdInitMenu
// and keeps open beside the running town read into read_buffer too: the world map (InitMenuMove: its pak and the map model built after it,
// MenuCharaFrame) and the name entry (InitNameRegist's default). Each reads into this block of its own instead (the second menu's size: the
// world map builds a model, as the menus' Items page does), pinned and in the state set; one script menu is open on a copy at a time.
// DC_COOP_MUTATE=scriptmenu_readbuffer (twin): read_buffer, as retail.
u_long128 *ScriptMenuReadBuffer(u_long128 *retail) {
    static const char kScriptMenuArena = 0;

    if (Mutated("scriptmenu_readbuffer")) {
        return retail;
    }
    return reinterpret_cast<u_long128 *>(ArenaBlock(&kScriptMenuArena, kSecondBufferQuads * 16));
}

u_char *PresentationBuffer(u_char *retail) {
    constexpr std::size_t kBytes = 0x445C0u * 16; // BtCashBuffer.limit's quads
    static const char     kPresentationArena = 0;
    COOP_LOCAL_FN(cache) static u_char        *block = nullptr;

    if (Mutated("chestbuffer")) {
        return retail;
    }

    if (block == nullptr) {
        block = ArenaBlock(&kPresentationArena, kBytes);
    }

    return block;
}

namespace {

std::vector<unsigned char> g_kept_reads;
COOP_LOCAL(g_kept_reads, "a presentation's: the read regions kept aside, put back after it");
bool                       g_reads_kept = false;
COOP_LOCAL(g_reads_kept, "a presentation's: whether g_kept_reads holds them");

} // namespace

// coop-servecrash: the menu beside a presentation, a local one (g_local) too: its player, 0 for none.
static int PresentationMenuOwner() {
    return FullMenuOwner() != 0 ? FullMenuOwner() : g_local.live ? g_local.owner : 0;
}

void PresentationReadsBegin() {
    // coop-servecrash: a local menu (g_local, on its owner's copy alone) keeps its reads too; since localmenu3d her menu
    // beside his chest or Atla lost its pack (serve run: her copy hung at his chest, crashed at his Atla).
    g_reads_kept = (FirstOpen() || g_second.live || g_local.live) && !Mutated("chestbuffer");

    if (g_reads_kept) {
        g_kept_reads.clear();
        ReadBGRegions([](void *at, std::size_t size) {
            const unsigned char *bytes = static_cast<const unsigned char *>(at);
            g_kept_reads.insert(g_kept_reads.end(), bytes, bytes + size);
        });
    }
}

void PresentationReadsEnd() {
    if (!g_reads_kept) {
        return;
    }

    g_reads_kept = false;
    ReadBGRegions([](void *at, std::size_t size) { std::memcpy(at, g_kept_reads.data(), std::min(size, g_kept_reads.size())); });
    std::printf("coop-fullmenu: a presentation beside player %d's menu read into its own block and kept the menu's reads\n", PresentationMenuOwner());
}

// coop-chestmenu: its test hook is gone; btitem.cpp's recipe still makes these two calls.
void PresentationFilesTrace(const void *, std::size_t) {}

void PresentationFilesCheck(bool) {}

int FullMenuOwner() {
    return FirstOpen() ? g_full.owner : g_second.live ? g_second.owner : 0;
}

int FullMenuViewPlayerChara() {
    return FullMenuRunsFor(2) && g_full.player_chara >= 0 ? g_full.player_chara : -1;
}

bool FullMenuRunsFor(int player) {
    return (FirstOpen() && g_full.owner == player) || (g_full.live && g_second.live && g_second.owner == player) ||
           FullMenuRunsLocalFor(player);
}

bool FullMenuRunsFor(coop::MaybePlayer player) {
    return FullMenuRunsFor(coop::PlayerToWire(player)); // (the menus' owners are numbers)
}

bool FullMenuRunsLocalFor(int player) {
    return g_local.live && g_local.owner == player;
}

bool FullMenuRunsLocalFor(coop::MaybePlayer player) {
    return g_local.live && coop::PlayerFromWire(g_local.owner) == player;
}

bool FullMenuLocalPick(coop::PlayerNum player, int wanted) {
    return LocalPick(coop::PlayerToWire(player), wanted); // (the picks are by number)
}

// coop-pt1111k test hook: a local menu's pick of wanted taken on this tick, as its kCmdPick is on every copy (ApplyPick).
void FullMenuApplyPickForTest(int player, int wanted) {
    NetCommand command;

    command.kind = kCmdPick;
    command.a = (std::uint8_t) wanted;
    ApplyPick(player, command, NetplayLinkTick());
}

// DC_COOP_MUTATE=second_escape_lost (the escape rows' twin; with local menus): the close command carries no map jump.
int FullMenuCloseJump(int player) {
    return g_local.owner == player && !Mutated("second_escape_lost") ? g_local.jump : 0;
}

bool FullMenuLocalOn() {
    return LocalMenusOn();
}

// coop-small2: local menus as a merge carries one (no linked partner yet: LocalMenusOn's conditions but that one, as CoopTownMenuCarries)
bool FullMenuCarryOn() {
    return Enabled() && MenusOn() && !Mutated("fullmenu_lockstep") && !Mutated("fullmenufreeze");
}

// coop-soakfix4: local menus on but for the partner being linked (a catch-up under way counts: the link is up). The same rule as
// coop-small2's FullMenuCarryOn (merged in train 56: both branches added it under their own names).
bool FullMenuLocalOnLinkUp() {
    return FullMenuCarryOn();
}

namespace {
std::optional<TownStatus>  g_town_status; // coop-stage4: a town menu's step or draw in progress
COOP_LOCAL(g_town_status, "a call's: a town menu's step or draw in progress");
std::optional<LocalWrites> g_town_writes;
COOP_LOCAL(g_town_writes, "a call's: a town menu's writes in progress");
} // namespace

void FullMenuWritesBegin(bool collect) {
    CoopPartsWritesBegin(collect); // coop-pt1108
    g_town_status.emplace();
    g_town_writes.emplace(collect);
}

void FullMenuWritesEnd() {
    g_town_writes.reset();
    g_town_status.reset();
    CoopPartsWritesEnd(); // coop-pt1108
}

// Every copy, on the tick the opening Triangle is agreed: the bit everywhere, the engine on the owner's copy.
// A local menu's commands, 3c on (kCmdPoke), coop-bagsendlocal (kCmdGive). coop-pt1106-lockup: a copy that joined beside a menu already
// open never ran its opening, so these are set once on every copy (ActorMenuSync): set at the opening alone, its writes were dropped there.
void FullMenuCommandHandlers() {
    NetplaySetCommandHandler(kCmdPoke, ApplyPoke);
    NetplaySetCommandHandler(kCmdPick, ApplyPick);
    NetplaySetCommandHandler(kCmdGive, InventoryApplyGive);
    CoopP2GeoramaCommandHandler(); // coop-stage4: her Georama parts menu's close (kCmdGeoMenu)
    CoopScriptMenuCommandHandler(); // coop-scriptmenus: a script's menu's end (kCmdScriptMenuEnd)
    CoopStorageCommandHandlers();   // coop-small2: the party's storage, its claims and moves (kCmdStorageClaim, kCmdStorageMove)
    FishBuyCommandHandler();        // coop-fishpools2: a buy at the fishing exchange (kCmdFishBuy)
}

static void OpenLocalFor(int owner) {
    const bool here = coop::LinkPlayer() == coop::PlayerFromWire(owner);

    // (coop-menuresident: the game's player's menu, whoever it is: its press came through port one; it was player 1's alone)
    if (!OwnerHasView(owner)) {
        ReleasePortOne(GamePad); // the press is the menu's: none of the tick's later checks (the pause, a standing Triangle) see it
        oldUnitNow = nowUnitNow; // retail's menu start keeps it for its close's member check
    }
    ActorMenuOpenHere(owner, kActorMenuFull | kActorMenuLocal);
    FullMenuCommandHandlers();
    std::printf("coop-localmenu: player %d's menu opens at link tick %lld, %s\n", owner, (long long) NetplayLinkTick(),
                here ? "its engine on this copy" : "on their own copy");
    if (!here) {
        return;
    }

    WriteGuardMenu guard("local menu open"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    SoundOwner     sound(owner);
    DrawRng        rng;
#ifdef PAL
    s32 menu[6] = {0x17, 0x18, 0x19, 0x28, 0x29};
#else
    s32 menu[5] = {0x17, 0x18, 0x19, 0x28, 0x29};
#endif

    SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
    g_local = LocalMenu{};
    g_local.live = true;
    g_local.owner = owner;
    g_local.down_only = PlayerDown(owner) && !Mutated("downmenu_pages"); // coop-downmenu
    if (PlayerDown(owner)) {
        std::printf("coop-downmenu: player %d's menu opens lying down (%s)\n", owner, g_local.down_only ? "the Move page alone" : "every page");
    }
    g_local.pad = GamePad;
    NetplayPlayerPad(coop::PlayerFromWire(owner), g_local.before);
    {
        LocalPad  pad;
        BodyScope own(MenuSlot(owner)); // (coop-six5 M5)
        OwnerViewBegin(owner);
        {
            PartsWritesScope parts_writes(true); // coop-pt1108
            LocalWrites writes(true); // the menu's start writes too (a debug start's party grant): commands, as its step's are
            BattleMenuInit(menu, BATTLE_MENU_MODE_DUNGEON);
        }
        // coop-bagoverflow: retail's opening on the throw-away page (CheckItemThrow found something past its owner's room)
        if (BattleMenuFlag == BTLMENU_STATE_ITEM_TRUSH) {
            const ITEM_PACK &pack = UserStatus->item_pack; // (her bag while her view is in)
            int              weapon = -1;

            for (int c = 0; c < 6 && weapon < 0; c++) {
                weapon = UserStatus->chara_weapons[c][10].item_no >= ITEM_WEAPON_START ? UserStatus->chara_weapons[c][10].item_no : -1;
            }
            std::printf("coop-localmenu: player %d's menu opens on its throw-away page: past the room %d %d %d (bag of %d), weapon %d\n", owner,
                        (int) pack.item[pack.num], (int) pack.item[pack.num + 1], (int) pack.item[pack.num + 2], (int) pack.num, weapon);
        }
        OwnerViewEnd();
    }
}

// coop-pt1106-lockup (Jep, 2026-11-06: a player joining is not made to wait; x-fixture-join-hostmenu-floor: the state set "waits for
// a quiet frame" with task 0x22 for as long as the menu stays open, her screen black, and a place checkpoint has no fallback): the
// sending copy's retail menu on a floor, opened alone, is the world's task and stops the world, so no state set can be taken
// under it. As the take comes due it carries on as this copy's local menu: its pack, globals and pad are the ones in place, the
// world's task goes back to play and the in-menu bit goes in the set. Its close is a local menu's: the close command runs
// retail's close on every copy. Only a menu on the world's own view (OwnerHasView), or a stayer's at its floor merge (stayer, the player its copy is, the link not up yet: her copy's roles swap
// as it links, CoopWorldsFloorBecomePartner, and the swap's character change takes the task from under the menu, so it goes on as a local one first,
// her member and bag from then on OwnerViewBegin's). DC_COOP_MUTATE=retail_menu_holds_join (twin): the take waits, as before.
bool FullMenuRetailToLocal(int stayer) {
    const int owner = stayer != 0 ? stayer : coop::PlayerToWire(coop::LinkPlayer()); // (the owner record, by number)

    if ((OwnerHasView(owner) && stayer == 0) || BtGameModeFlag != BT_GAME_MODE_BATTLE_MENU || gameTask != GAME_TASK_MENU_CLOSE || g_full.live ||
        g_local.live || BtlMenuReadEndFlag == 0 || MenuMapJumpMode != 0 || Mutated("retail_menu_holds_join")) {
        return false;
    }

    g_local = LocalMenu{};
    g_local.live = true;
    g_local.owner = owner;
    g_local.pad = GamePad;
    NetplayPlayerPad(coop::PlayerFromWire(owner), g_local.before);
    GamePad.MenuModeOff();
    GamePad.AutoRepeatOff();
    ActorMenuOpenHere(owner, kActorMenuFull | kActorMenuLocal);
    FullMenuCommandHandlers();
    infoMap = infoMapOld; // (retail's opening hid it on the world; the joiner's map is not this menu's)
    BtGameModeFlag = BT_GAME_MODE_PLAY;
    gameTask = GAME_TASK_PLAY;
    std::printf("coop-localmenu: player %d's menu opened alone goes on as a local menu at link tick %lld (a join's state set is due, page state %d)\n", owner, (long long) NetplayLinkTick(), (int) BattleMenuFlag);
    return true;
}

// coop-soakfix4 (soak seeds 1079, 1191, 1271, 1303: OUT OF SYNC on "view" some 40 ticks into a join's lockstep): his menu
// opened during a catch-up, the link not yet its players' (LocalMenusOn false), is the menu beside the running world (g_full),
// on both copies alike: the host's own, the joiner's in her replay. Linked play has no such menu, only local ones, and it
// went on into the lockstep: her Triangle opened her local menu on both copies and, on his alone (her copy's tick runs her
// local menu's engine instead), a second menu of his g_full; his copy's g_full drew his menu last (its view the menu's,
// summed by the checksum and read by the next tick's clip tests), hers drew the world. As the lockstep starts, on every
// copy at its first tick, his menu goes on as a local menu (as a retail menu opened alone does as a take comes due,
// FullMenuRetailToLocal): its globals and pad in place on his copy, the world's task and mode back to play everywhere.
namespace {
void FullToLocal(int owner, const char *when);
}

bool FullMenuFullToLocal() {
    // coop-soakfix4 (soak seed 1006: OUT OF SYNC at 1620, B's world held for good): or retail's own menu, opened during the
    // catch-up while her body was on no copy yet (FullMenuBegin wants it, so no menu beside the world: the world stopped, on
    // both copies, his and hers in the replay). In the lockstep local menus are on, so Route moves no port for it: each copy's
    // retail menu read its own player's pad, his Circle closed it on his copy alone and hers stayed in it (task 0x22, the
    // world held). As the lockstep starts it goes on as his local menu on every copy, as at a take (FullMenuRetailToLocal).
    const bool retail = !g_full.live && !g_local.live && mode == 3 /* GAME_MODE_DUNGEON */ && BtGameModeFlag == BT_GAME_MODE_BATTLE_MENU &&
                        gameTask == GAME_TASK_MENU_CLOSE && BtlMenuReadEndFlag != 0 && MenuMapJumpMode == 0;

    if (!g_full.live && !retail) {
        return false;
    }
    const int owner = g_full.live ? g_full.owner : 1;

    if (retail) {
        if (!Enabled() || !MenusOn() || OwnerHasView(owner) || Mutated("fullmenu_lockstep") || Mutated("fullmenufreeze")) {
            std::printf("coop-localmenu: player %d's retail menu stays so into the lockstep\n", owner);
            return false;
        }
        const bool here = coop::LinkPlayer() == coop::PlayerFromWire(owner);

        if (here) {
            g_local = LocalMenu{};
            g_local.live = true;
            g_local.owner = owner;
            g_local.pad = GamePad;
            NetplayPlayerPad(coop::PlayerFromWire(owner), g_local.before);
        }
        GamePad.MenuModeOff();
        GamePad.AutoRepeatOff();
        ActorMenuOpenHere(owner, kActorMenuFull | kActorMenuLocal);
        FullMenuCommandHandlers();
        infoMap = infoMapOld; // (retail's opening hid it on the world)
        BtGameModeFlag = BT_GAME_MODE_PLAY;
        gameTask = GAME_TASK_PLAY;
        std::printf("coop-localmenu: player %d's retail menu goes on as a local menu at link tick %lld (the lockstep starts, %s, page state %d)\n", owner,
                    (long long) NetplayLinkTick(), here ? "its engine on this copy" : "on their own copy", (int) BattleMenuFlag);
        return true;
    }

    if (!Enabled() || !MenusOn() || OwnerHasView(owner) || g_second.live || g_select.live || Mutated("fullmenu_lockstep") ||
        Mutated("fullmenufreeze")) {
        std::printf("coop-localmenu: player %d's menu beside the world stays so into the lockstep (second %d, item select %d)\n", owner,
                    g_second.live ? 1 : 0, g_select.live ? 1 : 0);
        return false;
    }
    FullToLocal(owner, "the lockstep starts");
    return true;
}

// coop-repinfix2 (soak seed leave 2239 on the re-pin, PC-02 job 17: B2 0xC0000005 in CUserStatus::Step under BattleMenuCursor,
// GameLoop, WorldStep, right after it put back the host's state set): her dropped copy's new copy rejoined at link tick 6; her
// body still on his copy, his Triangle at tick 10 opened the menu beside the running world (g_full), not retail's, and the take
// waited out kSnapMenuWaitMs for a frame without it, then went with it open ("the state set is taken with the menu open").
// FullMenuFullToLocal is for a g_full opened after the take (the joiner opens it too, in her replay); this one was opened before
// it, so the set gave B2 the world's mode BT_GAME_MODE_BATTLE_MENU and no menu (its globals are not in the set, and her own
// BtlMenuStatusPt was null): her first GameLoop stepped a menu that was not there. (Train 56's build passed the seed by timing:
// there the rejoin linked at tick 40, after his menu had opened alone as retail's, which a take carries on as a local menu.)
// Now, as a take comes due on a floor, his menu beside the world goes on as a local menu as retail's does
// (FullMenuRetailToLocal): its globals and pad in place on its owner's copy, the world's mode and task back to play, the
// in-menu bit in the set. DC_COOP_MUTATE=full_menu_at_take (twin): it stays the menu beside the world, as before.
bool FullMenuFullAtTake() {
    if (!g_full.live || g_full.opening || BtlMenuReadEndFlag == 0 || MenuMapJumpMode != 0 || Mutated("full_menu_at_take")) {
        return false;
    }
    const int owner = g_full.owner;

    if (!Enabled() || !MenusOn() || OwnerHasView(owner) || g_second.live || g_select.live || Mutated("fullmenu_lockstep") ||
        Mutated("fullmenufreeze")) {
        if (COOP_LOCAL_FN(log) static bool said = false; !said) {
            said = true;
            std::printf("coop-localmenu: player %d's menu beside the world stays so as the take comes (second %d, item select %d)\n", owner,
                        g_second.live ? 1 : 0, g_select.live ? 1 : 0);
        }
        return false;
    }
    FullToLocal(owner, "a join's state set is due");
    return true;
}

namespace {

// The menu beside the world (g_full) on as owner's local menu (FullMenuFullToLocal, FullMenuFullAtTake).
void FullToLocal(int owner, const char *when) {
    const bool here = coop::LinkPlayer() == coop::PlayerFromWire(owner);

    g_full.live = false;
    g_full.opening = false;
    if (here) {
        g_local = LocalMenu{};
        g_local.live = true;
        g_local.owner = owner;
        g_local.pad = GamePad;
        NetplayPlayerPad(coop::PlayerFromWire(owner), g_local.before);
    }
    GamePad.MenuModeOff();
    GamePad.AutoRepeatOff();
    ActorMenuOpenHere(owner, kActorMenuFull | kActorMenuLocal);
    FullMenuCommandHandlers();
    BtGameModeFlag = BT_GAME_MODE_PLAY;
    if (gameTask == GAME_TASK_MENU_CLOSE) {
        gameTask = GAME_TASK_PLAY;
    }
    std::printf("coop-localmenu: player %d's menu beside the world goes on as a local menu at link tick %lld (%s, %s, page state %d)\n",
                owner, (long long) NetplayLinkTick(), when, here ? "its engine on this copy" : "on their own copy", (int) BattleMenuFlag);
}

} // namespace

bool FullMenuDownOpens(int player) {
    // (coop-downrevive: the death menu takes its place, its Leave the way out; DC_COOP_MUTATE=deathmenu_off, the twin: this menu as before)
    return LocalMenusOn() && PlayerDown(player) && !Mutated("downmenu_shut") && !DeathMenuOn();
}

bool FullMenuDownOnly() {
    return g_local.live && g_local.down_only && g_stepping == g_local.owner;
}

// The game's player's own menu, from retail's opening on port 1 (port 1 is the game's player's pad: NetplayRoute), local whenever another
// player's body plays beside it here.
// coop-p12sweep (the class coop-menuresident listed: "the game's player is player 1 / the other is player 2's slot"): it opened for player 1
// and only with player 2's body shown. A host linked to player 3 alone (player 2 never came) opened retail's menu beside the running world on
// every copy (the coop-menuaudit desync family); a group without player 1 on a floor (R3 S9b: its leader the game's player, its slot the hidden
// one) opened retail's pausing menu, which stopped the world for everyone in it. Now: the game's player (ResidentPlayer), any other player
// whose body plays here. (Its twin menu_open_slot_two, player 1's by player 2's body, went with coop-onepath S5.)
bool FullMenuOpenLocal() {
    if (!LocalMenusOn()) {
        return false;
    }
    const int resident = ResidentPlayer() < 1 ? 1 : ResidentPlayer();
    bool      beside = false;

    for (const coop::PlayerNum player : coop::Players()) {
        if (beside) {
            break;
        }
        beside = player != coop::PlayerFromWire(resident) && PlayerBodyPlays(player) && g_bodies[PlayerSlot(player)].visible && g_bodies[PlayerSlot(player)].loaded_chara >= 0;
    }
    if (!beside) {
        return false;
    }

    OpenLocalFor(resident);
    return true;
}

void FullMenuDropPortOne(int mask) {
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&GamePad); // pad[0], pad[1], previous_pad[0], previous_pad[1] (ReleasePortOne)

    for (PAD_DATA *port : {&data[0], &data[2]}) {
        port->input.status.button = (decltype(port->input.status.button)) (port->input.status.button & ~mask);
    }
}

// coop-menulocal: the button that opens a player's local menu: Triangle (coopoptions: the old overlay, which moved it to Start,
// is retired with game.coop_menu_panel).
std::uint16_t FullMenuLocalButton() {
    return kInputTriangle;
}

// coop-localmenu 3b: player 2's opening, from her agreed Triangle in the world's free play (the same test on every copy).
// Players past 2 take the same path once they have a body on the floor.
// coop-atlamenu (Jep's 2026-11-04 pack 8 playtest: "while P1 is collecting an Atla, P2 can't open their own menu"): his chest,
// Atla or gate key presentation is the world's task, not play, but the world runs on for her (coop-chestworld), so her menu
// opens then too; its reads stay off his files (coop-chestmenu's own block) and its close leaves his task alone (coop-bigchest).
// DC_COOP_MUTATE=atlamenu_play_only (the twin): in play only, as before.
// coop-soakfix1 (the soak's reds, seeds 26111202 floor and 26111220 menus, OUT OF SYNC at ticks 600 and 120, view and stages
// apart, random too): his Triangle in the first-person view (GAME_TASK_EYE_CAMERA) opens retail's menu, which every copy steps
// in the lockstep (FullMenuBegin, g_full), not a local one. Her Triangle then opened a local menu on her copy alone: its
// BattleMenuInit ran over his menu's globals there and her copy went to LocalGameLoop, so it stopped stepping his menu while
// his copy stepped it. Beside a lockstep menu hers is its second menu (TrySecondOpen), on every copy, as his own Triangle
// waits for no menu to be live (MenuOpensGameMenu). DC_COOP_MUTATE=local_beside_lockstep (twin): hers opens local, as before.
// coop-eyemenu (seen beside the soak's seed 1625): his first-person view (R2, GAME_TASK_EYE_CAMERA) is the world's task too, and
// the world runs on in it for her (CoopStep), but only play and a presentation passed here, so her Triangle opened nothing while
// he looked through his eyes. Her menu opens there as it does while he stands. DC_COOP_MUTATE=eyemenu_play_only (twin): as before.
static void OpenOneLocal(int player);

// coop-six5 (M5): each player but the world's first whose own copy plays (2; 3-6 with a copy of their own, a star copy: a test seat's
// menu has no copy to run on), in their own body's scope.
// R3 S11 (Jep 11-29): one rule for players 2-6: each in play with a copy of its own (the pair partner or a seat), in its own body's scope,
// none for the game's player (its Triangle the game's own). Player 2's ran in the scope it was called in, the pair partner's (player 3's body
// when player 3 came first: its down kept player 2's menu shut), and players 3-6 were asked as seats alone, so a pair partner 3-6 had no
// menu. (Its twins menu_scope_pair and menu_partner_slot, the old two paths, went with coop-onepath S5.)
static bool OpensOwnMenu(int player) {
    return NetplayJoinerPlays(coop::PlayerFromWire(player)) && NetplayCopySteps(coop::PlayerFromWire(player)); // (coop-onepath S1)
}

static void OpenOthersLocal() {
    for (const coop::PlayerNum who : coop::Joiners()) {
        const int player = coop::PlayerToWire(who); // (the local menus' owners are numbers)

        if (OpensOwnMenu(player)) {
            BodyScope scope(PlayerSlot(player));

            if (!ScopeIsResident()) {
                OpenOneLocal(player);
            }
        }
    }
}

static void OpenOneLocal(int player) {
    const bool world_task_ok = CoopPlainPlay() || (PresentationTask() && !Mutated("atlamenu_play_only")) ||
                               (CoopEyePlay() && !Mutated("eyemenu_play_only"));

    if (g_full.live && !Mutated("local_beside_lockstep")) {
        return;
    }

    // (R3 S11, lane D, Jep 11-29: the game's player's own slot is no body (its menu the game's): CoopStep hides it each tick; not read)
    if (!LocalMenusOn() || !world_task_ok || BtEventMode != 0 || ScopeIsResident() || !CurBody().visible || CurBody().loaded_chara < 0 ||
        (CurBody().down > 0 && !FullMenuDownOpens(player)) || PausePlayer(player) || PlayerInMenu(player)) {
        return;
    }

    // coop-bagoverflow: her bag past its room (a clown's pick into its overflow slots) opens her menu as his overflow_flag opens
    // his (movechara: no button, the flag taken), and the menu's opening finds the overflow (CheckItemThrow) and asks the
    // throw-away. Any opening takes the flag, as his Triangle's does. The same test on every copy (the flag is in her bag, in the
    // state set and the checksum).
    const bool overflow = PartnerOverflowPending(player) && CurBody().down == 0; // (coop-downmenu: no throw-away down)

    if (!overflow && !NetplayPlayerPressed(coop::PlayerFromWire(player), FullMenuLocalButton())) {
        return;
    }
    PartnerOverflowTake(player);
    if (overflow) {
        std::printf("coop-localmenu: player %d's bag is past its room: her menu opens for the throw-away at link tick %lld\n", player,
                    (long long) NetplayLinkTick());
    }

    OpenLocalFor(player);
}

void FullMenuClosedByCommand(int player, int jump) {
    if (FullMenuRunsLocalFor(player)) {
        return; // its engine still runs: an old close (a state load's resend)
    }
    CoopWorldsStayMenuClosed(player); // coop-016 (option A): her stay, waiting for this close, runs now (after the lines below)

    // coop-guard: the bag's melt timer as the close runs, every copy (t-triangle-menu's local rows: alike on all of them)
    std::printf("coop-localmenu: melt timer as player %d's close runs at link tick %lld: frame %d, counts %d, on %d\n", player, (long long) NetplayLinkTick(),
                (int) ItemVolumeStep.frame, (int) ItemVolumeStep.pending_volume, (int) ItemVolumeStep.enabled);
    if (player != 1 && jump == 0) {
        std::printf("coop-localmenu: player %d's menu close runs at link tick %lld (no close task: the world's is player 1's)\n", player,
                    (long long) NetplayLinkTick());
        return;
    }

    MenuMapJumpMode = jump;
    // coop-soakmenu: his local menu opened from the first-person view closes through retail's close too (back to the view, or
    // out of it on a member change). DC_COOP_MUTATE=eye_menu_lockstep (twin): no such menu opens.
    if (CoopPlainPlay() || (CoopEyePlay() && player == 1)) {
        gameTask = GAME_TASK_MENU_CLOSE;
    }
    if (jump != 0) {
        DownPlayerLeaves(player); // coop-downmenu: a downed leaver stands as the fade begins
        CoopWorldsExitBy(player);
    }
    std::printf("coop-localmenu: player %d's menu close runs at link tick %lld (map jump %d, task %#x)\n", player,
                (long long) NetplayLinkTick(), jump, gameTask);
}

bool FullMenuOpenFor(int player) {
    return PlayerInMenu(player, kActorMenuFull);
}

bool FullMenuOpenFor(coop::MaybePlayer player) {
    return PlayerInMenu(player, kActorMenuFull);
}

void FullMenuStepping(int player) {
    g_stepping = player;
}

int FullMenuSteppingPlayer() {
    return g_stepping;
}

bool FullMenuQuitHere() {
    const coop::MaybePlayer local = coop::LinkPlayer();
    const int owner = g_stepping != 0 ? g_stepping : 1;

    if (local.none()) {
        return true;
    }
    if (coop::PlayerFromWire(owner) != local) {
        std::printf("coop-quit: player %d quits on their own copy; this copy (player %d) plays on\n", owner, local.n());
        std::fflush(stdout);
        return false;
    }
    std::printf("coop-quit: player %d quits this copy (player %d's menu)\n", local.n(), owner);
    std::fflush(stdout);
    return true;
}

bool FullMenuQuitSent() {
    if (!NetplaySessionOpen()) {
        return false;
    }

    NetCommand command;

    command.kind = kCmdQuit;
    std::printf("coop-quit: player %d's Quit Game goes to every copy as a command at link tick %lld\n", coop::LinkedAs().has() ? coop::LinkedAs().n() : 1,
                (long long) NetplayLinkTick());
    std::fflush(stdout);
    NetplayQueueCommand(command);
    return true;
}

bool FullMenuFirstClosed() {
    return g_full.live && g_second.first_closed;
}

bool FullMenuHoldsPartner() {
    return FullMenuOpenFor(2);
}

// coop-menuflash (Jep's 2026-10-27 playtest: "when either player opens the Triangle menu, the other player loses their
// minimap"): retail's opening hides the map (SetMIniMapStatus(0)) until its close (GAME_TASK_MENU_CLOSE), and the switch
// is the world's, so both copies lost it. A linked copy whose own player has no menu open draws the map as it was before
// the opening (infoMapOld: a hide since then, an event's, still hides it), from the opening's first tick to the close.
bool FullMenuMapKept() {
    const coop::MaybePlayer local = coop::LinkPlayer();

    if (local.none() || !Enabled() || infoMap != 0 || infoMapOld == 0) {
        return false;
    }

    const bool opening = gameTask >= GAME_TASK_MENU_OPEN && gameTask <= GAME_TASK_MENU_INIT && !local.host();

    if (!opening && !(g_full.live && !FullMenuRunsFor(local))) {
        return false;
    }

    COOP_LOCAL_FN(log) static int kept = 0;

    if (CoopDebug() && kept++ % 60 == 0) {
        std::printf("coop-fullmenu: the map stays on player %d's copy beside the other's menu (%d frames)\n", local.n(), kept);
    }
    return true;
}

// coop-hudblink (Jep's 2026-10-27 playtest: "when either player opens the menu in the dungeon, both players' entire HUDs
// disappear for a frame or two, except the map"): retail's opening (GAME_TASK_MENU_OPEN) slides the HUD away (rogoY3
// -0x60) for its wait ticks and puts it back at GAME_TASK_MENU_INIT, and rogoY3 is the world's, so the other copy lost
// its HUD too, and the opener's came back for the menu's first tick (FullMenuBegin's world draw). A linked copy's HUD is
// hidden by its own player's menu only: beside the other's opening it draws where it was before (oldRogoY3), and the
// opener's stays away from the opening until the menu's own draw (Draw) takes over. DC_COOP_MUTATE=hudblink (twin):
// rogoY3 as it is on both.
static int FullMenuHudYOwn(int y);

// coop-xiaogap2: and hidden on the jumper's screen through the Xiao gap's cutscene, as retail's scene has it (SpotJumpHudY).
int FullMenuHudY(int y) {
    return SpotJumpHudY(FullMenuHudYOwn(y), infoMap != 0 || FullMenuMapKept());
}

static int FullMenuHudYOwn(int y) {
    const coop::MaybePlayer local = coop::LinkPlayer();

    if (local.none() || !Enabled() || Mutated("hudblink")) {
        return y;
    }

    // The draw comes after the tick's step, so the opening's own tick already shows the next task.
    const bool opening = gameTask > GAME_TASK_MENU_OPEN && gameTask <= GAME_TASK_MENU_INIT;

    if (opening && !local.host()) {
        return oldRogoY3;
    }
    if (!opening && FullMenuRunsFor(local)) { // coop-localmenu: a local menu's too
        return -0x60;
    }
    return y;
}

// coop-swapmenulook (Jep: a duplicated menu must look like the original): the menus beside the world dimmed the live scene with a
// fill of their own (black 0x50 on a floor: the scene at 48/128, where retail's still is at 64/128; town's 0x40; neither faded as the
// menu opens or closes). Now retail's own brightness, fade and all, from PortDrawBattleMenu (the still each page draws pieces of is
// the scene as just drawn: KeepWorldStill, KeepLiveStill, and MenuStillFromScreen for a menu beside the world).
// DC_COOP_MUTATE=menulook (twin): the old fills. DC_MENU_BACKDROP_TRACE=1 logs each frame's backdrop.
void MenuBackdrop(int bright, bool live) {
    static const bool trace = TestEnvOn("DC_MENU_BACKDROP_TRACE");

    const bool fill = live && !Mutated("menulook");

    if (fill) {
        AllFadeForMenu(0x80 - bright);
    }
    if (trace) {
        std::fprintf(stderr, "menu backdrop: brightness %d over the %s, black fill %d\n", bright, live ? "live scene" : "still", fill ? 0x80 - bright : -1);
    }
}

// The old fills' line (the twin's), for a test that reads what was drawn.
void MenuOldFillTrace(int black) {
    static const bool trace = TestEnvOn("DC_MENU_BACKDROP_TRACE");

    if (trace) {
        std::fprintf(stderr, "menu backdrop: co-op fill black %d\n", black);
    }
}

void MenuStillFromScreen() {
    static const bool trace = TestEnvOn("DC_MENU_BACKDROP_TRACE");

    if (CTexture *still = TexManager.GetTexture(const_cast<char *>("frame_image"), -1)) {
        MGMoveFrameBuffImage(reinterpret_cast<sceGsTex0 *>(&still->tex0), 0, 0, 0);
        if (trace) {
            std::fprintf(stderr, "menu backdrop: the still made from the screen\n");
        }
    }
}

bool FullMenuLiveScene() {
    // coop-town: player 2's own menu over the live town; coop-menuanim: and player 1's.
    return g_full.live || g_local.live || CoopP2TownMenuDrawing() || CoopTownP1MenuDrawing(); // coop-localmenu: a local one
}

void FullMenuBegin() {
    // R3 S6 (r3-design.md 8, Jep 11-27): retail's menu path is the pair's (one copy's second pad; linked play has local menus only): its body
    // reads are the pair partner's, in its scope; it ran in none (slot 1, player 2's, whoever the pair partner was).
    BodyScope pair(coop::BesidePlayer().slot()); // (coop-onepath S5: BesidePlayer's, was the pair partner's)
    g_full.live = false;

    const int owner = 1; // (coop-wave2: retail's menu is port 1's, player 1's; menu_owner retired)

    // coop-menuaudit (diagnostic): linked play has local menus only; a retail menu reaching here while linked is the soak's
    // desync family (DCO-136, DCO-141). Said on every copy alike (the world's task is the lockstep's).
    if (NetplayPartnerLinked()) {
        std::printf("coop-menuaudit: retail's dungeon menu opens while linked at link tick %lld (owner %d, local menus %d, partner shown %d, in menu %d/%d, hp %d, locked %d)\n",
                    (long long) NetplayLinkTick(), owner, LocalMenusOn() ? 1 : 0, !ScopeIsResident() && CurBody().visible ? 1 : 0, PlayerInMenu(1) ? 1 : 0, PlayerInMenu(2) ? 1 : 0,
                    UserStatus != nullptr ? (int) UserStatus->hp[UserStatus->cur_chara] : -1, (int) BtActStatus.movement_locked);
    }

    // Player 2's needs the link (her own copy shows it); on one screen her Start still opens the pausing one. (R3 S11, Jep 11-29: a pair
    // partner who is the game's player (a joiner's copy apart) is no body beside it: the pausing one, as for a partner not shown; it read
    // that player's own slot.)
    if (!Enabled() || !MenusOn() || ScopeIsResident() || !CurBody().visible || Mutated("fullmenufreeze")) {
        return;
    }

    g_full.live = true;
    g_full.owner = owner;
    NetplayPlayerPad(coop::kHost, g_full.p1_before);
    g_full.ticks = 0;
    g_full_task_logged = -1;
    std::printf("coop-fullmenu: player %d's menu opens beside the running world\n", g_full.owner);

    // Jep's note 12 (2026-10-25: "If P1 opens the menu, P2s screen flashes blue"): this tick's GameLoop would draw
    // only the menu (BattleMenuDraw, without its still frame, as the world is live), which has nothing on screen yet,
    // so both copies showed one bare frame of the clear colour. It draws the world (MainDraw) instead; the menu's
    // mode comes back after it (FullMenuGameLoop). DC_COOP_MUTATE=menuflash: the bare frame (twin).
    if (!Mutated("menuflash")) {
        g_full.opening = true;
        BtGameModeFlag = BT_GAME_MODE_PLAY;
    }
}

// Diagnostic (DC_COOP_MENU_TRACE=1): the 40 ticks after the menu closes, the player's motion and the camera, a line each.
void CloseTrace(bool closed_now, bool closing = false) {
    static const bool on = TestEnvOn("DC_COOP_MENU_TRACE");
    COOP_LOCAL_FN(log) static int        left = 0;

    if (!on) {
        return;
    }

    if (closed_now) {
        left = 40;
    }

    if ((left <= 0 && !closing) || UserStatus == nullptr || NowCamera__3 == nullptr) {
        return;
    }

    sceVu0FVECTOR eye;
    sceVu0FVECTOR ref;

    NowCamera__3->GetPos(eye);
    NowCamera__3->GetRef(ref);
    std::printf("coop-fullmenu: %s %d: task %#x motion %d/%d time %.2f action %d eye (%.1f %.1f %.1f) ref (%.1f %.1f %.1f)\n",
                closing ? "closing" : "after close", closing ? g_full.ticks : 40 - left, gameTask, (int) BtActStatus.motion_no, (int) CharaMain.motion_no,
                CharaMain.motion_type.state.time, (int) BtActStatus.action_on, eye[0], eye[1], eye[2], ref[0], ref[1], ref[2]);
    if (!closing) {
        left--;
    }
}

// coop-keycrash (train 49: herweapons' twin crashed both copies at his swing, and a crash scores red even in a twin): the
// test looks at the world's weapon itself. Each change in whether it has the "dcol1" frame (ToanKey_Play's hit point, which
// Xiao's slingshot lacks) is a line, so a wrong build shows before his swing and the twin stops on it (its stop: tag).
void WeaponFrameTrace() {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_COOP_TEST_SWING_LOG"));
    COOP_LOCAL_FN(log) static int        last = -1;
    COOP_LOCAL_FN(log) static int        generation = -1;

    // (coop-fx51a: said again at each job on a running pair, DC_QA_SERVE: its slice reads the frame the job starts with)
    if (generation != TestJobGeneration()) {
        generation = TestJobGeneration();
        last = -1;
    }

    if (!on || UserStatus == nullptr || NowWeapon == nullptr || NowWeapon->frame == nullptr) {
        return;
    }

    const int has = NowWeapon->frame->SearchFrame((char *) "dcol1") != nullptr ? 1 : 0;

    if (has != last) {
        std::fprintf(stderr, "coop-test: player 1's weapon (member %d) %s\n", (int) UserStatus->cur_chara,
                     has ? "has its dcol1 frame" : "has no dcol1 frame: his swing would read a null frame");
        last = has;
    }
    // coop-triflake (Jep, 11-15): the twin herweapons~world (DC_COOP_MUTATE=herweapon_world) leaves this null frame on purpose; the
    // test's stop file, written once its poll read the line above, came 90-350 link ticks later on an unpaced pair and lost 2 of 10
    // runs to P1's Cross at link tick 651 (both copies 0xC0000005 in the swing's null-frame read: CRASH, never a twin's FAIL). Under
    // the mutation the copy stops on this line itself, on the same link tick on every copy (the build is in the lockstep), as
    // coop_scriptmenu's and coop_wheel's twins do. Nothing without the switch.
    if (!has && Mutated("herweapon_world")) {
        COOP_LOCAL_FN(log) static bool stopped = false;

        if (!stopped) {
            stopped = true;
            std::fprintf(stderr, "coop-test: player 1's weapon has no dcol1 frame under herweapon_world at link tick %lld: this copy stops before his swing\n",
                         (long long) NetplayLinkTick());
            std::fflush(stderr);
            dc::app::GameRequestStop();
        }
    }
}

int FullMenuGameLoop() {
    BodyScope pair(coop::BesidePlayer().slot()); // (R3 S6: as FullMenuBegin's; a local menu opens its owner's scope inside)
    WeaponFrameTrace();

    // coop-localmenu: the tests' shelter (DC_COOP_TEST_MENU_SHELTER, below) for a player in a local menu, from the bit, so on
    // every copy alike.
    const bool local_shelter = TestEnvOn("DC_COOP_TEST_MENU_SHELTER") || Mutated("menuguard");

    // (coop-menuresident: each player in a local menu, the game's player by the game's own status, the others by their own bodies; it was
    // player 1 by the status and the pair partner by the body in scope, which is the game's player's own slot once player 2 leads a group
    // without player 1. Twin menu_view_player_one: as before.)
    if (local_shelter && Mutated("menu_view_player_one")) {
        if (PlayerInMenu(1, kActorMenuLocal)) {
            BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
        }
        if (PlayerInMenu(coop::BodyPlayerNo(), kActorMenuLocal)) { // (the body in scope's player)
            BodyHoldUnhurt(2);
        }
    } else if (local_shelter) {
        for (const coop::PlayerNum p : coop::Players()) {
            if (!PlayerInMenu(p, kActorMenuLocal)) {
                continue;
            }
            if (p == coop::Resident()) {
                BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
            } else if (PlaysAsBody(p)) {
                BodyScope its(PlayerSlot(p));
                BodyHoldUnhurt(2);
            }
        }
    }

    OpenOthersLocal(); // coop-localmenu 3b

    // coop-menuleakfix (train 49, t-menuleak-select: OUT OF SYNC at tick 180, then a zone reset): the item-select test hook ran
    // below the local branch, so the copy whose own player had a local menu open returned before it and only the other copy
    // started the window. It starts the world's task, so it runs on every copy alike, before the branch.

    if (g_local.live) {
        return LocalGameLoop(); // coop-localmenu: this copy's own player's menu, the world as every copy steps it
    }

    // coop-menuse: the game's port 1 is the menu owner's pad (the link's routing), so the menu sounds the dungeon's own
    // step plays (its Triangle and Start, its lock-on) are that player's; the menus' steps below say theirs.
    SoundOwner port_one(1, true);


    if (!g_full.live) {
        COOP_TEST_SWITCH(bool, swing_log, TestEnvOn("DC_COOP_TEST_SWING_LOG")); // coop-herweapon's test: the player's swings
        const int         action_before = BtActStatus.action_on;
        int               result = WorldStep(); // coop-localmenu: held beside local menus as the lockstep menu's was

        if (swing_log && action_before == 0 && BtActStatus.action_on != 0 && UserStatus != nullptr) {
            std::fprintf(stderr, "coop-test: player 1 swings (member %d, action %d)\n", (int) UserStatus->cur_chara, (int) BtActStatus.action_no);
        }

        if (g_full.opening) {
            g_full.opening = false;
            BtGameModeFlag = BT_GAME_MODE_BATTLE_MENU;
            std::printf("coop-fullmenu: the opening tick drew the world\n");
        }
        CloseTrace(false);
        return result;
    }

    if (BtGameModeFlag != BT_GAME_MODE_BATTLE_MENU) {
        g_full.live = false;
        SelectToRetail();
        return GameLoop();
    }

    // DC_COOP_MUTATE=fullmenulocal (the soak's twin): only the menu's own copy steps it, so the copies part.
    int open = 1;

    if (FirstOpen()) {
        SoundOwner sound(g_full.owner); // coop-menuse: its cursor's sounds are its player's

        OwnerViewBegin(g_full.owner);
        g_stepping = g_full.owner;
        TestMenuEscape(g_full.owner, g_full.ticks);
        open = !ShownHere() && Mutated("fullmenulocal") ? 1 : BattleMenuCursor();
        g_stepping = 0;
        OwnerViewEnd();
    }

    // coop-localfix (Jep's 2026-10-26 Local playtest: "P2 tried to escape and I think P1 being in the menu prevented it"):
    // the first menu shut on "escape this dungeon" while the second is open: the Escape is the world's, so the second
    // menu ends here (its player goes on in the floor that stays, or leaves with the pair) and the close below starts it,
    // instead of waiting for the second to close. DC_COOP_MUTATE=second_escape_lost (twin): it waits, as before.
    if (open == 0 && g_second.live && MenuMapJumpMode != 0 && !Mutated("second_escape_lost")) {
        SecondHandHome();
        SecondIn();
        ExitBattleMenu(1);
        SecondOut();
        g_second.live = false;
        DeleteSecondBlocks();
        std::printf("coop-fullmenu: player %d's second menu ends: player %d escapes\n", g_second.owner, g_full.owner);
    }

    if (open == 0 && g_second.live) {
        // The first shuts while the second stays: the menu scene goes on for the second (its owner walks again).
        g_second.first_closed = true;
        std::printf("coop-fullmenu: player %d's menu closes after %d ticks; player %d's stays open\n", g_full.owner, g_full.ticks,
                    g_second.owner);
    }

    if (FirstOpen()) {
        TrySecondOpen();
    }
    StepSecond();

    // coop-localfix: the second menu shut on "escape this dungeon": its player escapes now. The first menu (still open,
    // or shut already) ends and retail's close starts the Escape with the second's choice, as the first's own would.
    if (g_second.escape != 0) {
        const int who = g_second.owner;

        MenuMapJumpMode = g_second.escape;
        if (!g_second.first_closed && open != 0) {
            FirstHandHome();
            ExitBattleMenu(1);
            std::printf("coop-fullmenu: player %d's menu ends: player %d escapes from the second menu\n", g_full.owner, who);
        }
        g_full.live = false;
        g_second = SecondMenu{};
        BtGameModeFlag = BT_GAME_MODE_PLAY;
        gameTask = GAME_TASK_MENU_CLOSE;
        CoopWorldsExitBy(who);
        std::printf("coop-fullmenu: player %d's second menu closed on the dungeon's escape\n", who);
        int result = GameLoop();

        CloseTrace(true);
        return result;
    }

    if ((open == 0 && !g_second.first_closed) || (g_second.first_closed && !g_second.live)) {
        // Closed: retail's close (GAME_TASK_MENU_CLOSE) runs in this tick's MoveChara.
        g_full.live = false;
        g_second = SecondMenu{};
        BtGameModeFlag = BT_GAME_MODE_PLAY;
        if (g_select.live) {
            SelectToRetail(); // the script's task stays (its item window goes on)
        } else {
            gameTask = GAME_TASK_MENU_CLOSE;
        }

        // coop-dungeonp2: her menu's "escape this dungeon" (the close then starts the Escape): she is the one who leaves.
        if (MenuMapJumpMode != 0) {
            CoopWorldsExitBy(g_full.owner);
        }
        std::printf("coop-fullmenu: player %d's menu closes after %d ticks at page %d\n", g_full.owner, g_full.ticks, MenuSelect[1]);
        int result = GameLoop();

        CloseTrace(true);
        return result;
    }

    g_full.ticks++;

    // The world's step, with each player in a menu holding still and unhurt.
    CGamePad menu_pad = GamePad;

    InputPadState p1_now{};
    const bool    p1_in_menu = (FirstOpen() && g_full.owner == 1) || (g_second.live && g_second.owner == 1);

    if (!p1_in_menu && NetplayPlayerPad(coop::kHost, p1_now)) {
        p1_now.buttons &= ~PlayerWheelMask(); // coop-wheelcrash: his ring's buttons are the ring's
        SetPortOne(GamePad, p1_now, g_full.p1_before);
        g_full.p1_before = p1_now;
    } else {
        ReleasePortOne(GamePad);
    }
    BtGameModeFlag = BT_GAME_MODE_PLAY;
    if (gameTask == GAME_TASK_MENU_CLOSE) {
        gameTask = GAME_TASK_PLAY;
    }
    // The owner stands (player 2: the link gives her pad 2 nothing) and the world can still hit them (Jep's
    // 2026-10-20: a shelter in the menu would let players cheese fights). DC_COOP_MUTATE=menuguard (t-pause's
    // twin): unhurt, as before. Every player of the zone in a pause or a menu (coop_pause): the world holds.
    const bool guard = Mutated("menuguard") || TestEnvOn("DC_COOP_TEST_MENU_SHELTER");
    // DC_COOP_TEST_MENU_SHELTER=1 (t-triangle-menu -Case p2, coop-menuflake): the same shelter as the twin, but only for a test that
    // checks the menu itself, so a floor monster reaching her (3 of 20 runs killed Xiao in her menu) cannot close it.
    // coop-menudown: the shelter is each player standing in a menu now, the first's or the second's, not g_full.owner: with
    // her menu shut and his second still open, a monster downed Toan in his menu while she, walking again, kept the shelter
    // (t-triangle-menu -Case both2).
    const bool shelter_p1 = guard && p1_in_menu;
    // (coop-sixlintdown: players 2-6 each by its own body, player 2's alone before)
    const auto shelter_of = [&](int p) {
        return guard && ((FirstOpen() && g_full.owner == p) || (g_second.live && g_second.owner == p));
    };

    if (shelter_p1) {
        BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
    }
    for (const coop::PlayerNum player : coop::Joiners()) {
        if (const int p = coop::PlayerToWire(player); shelter_of(p)) { // (the menus' owners are numbers)
            BodyScope body(BodySlotOf(p));

            BodyHoldUnhurt(2);
        }
    }
    // coop-menudown: player 1's life lost in the world's step while he stands in a menu (the partner's hits log already).
    const int p1_life = UserStatus != nullptr ? UserStatus->hp[UserStatus->cur_chara] : 0;
    COOP_LOCAL_FN(log) static bool held_logged = false;

    TrySelectOpen();
    if (!PauseZoneHeld()) {
        SoundOwner world(1, true); // coop-menuse: the world's step reads his pad (SetPortOne)

        DunMoveChara();
    }
    if (PauseZoneHeld() != held_logged) {
        held_logged = PauseZoneHeld();
        std::printf("coop-fullmenu: the world %s\n", held_logged ? "holds (everyone paused or in a menu)" : "runs");
    }
    if (shelter_p1) {
        BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
    }
    if (p1_in_menu && UserStatus != nullptr && UserStatus->hp[UserStatus->cur_chara] < p1_life) {
        std::printf("coop-fullmenu: player 1 hurt in his menu: life %d -> %d%s\n", p1_life, UserStatus->hp[UserStatus->cur_chara],
                    shelter_p1 ? " (sheltered)" : "");
    }
    GamePad = menu_pad;

    // The world's step split the pair and ended the menu here (FullMenuEndForSplit): the menu's pad, put back
    // just now, was still in its stick mode, so it leaves it again, and the tick goes on as play.
    if (!g_full.live) {
        GamePad.MenuModeOff();
        GamePad.AutoRepeatOff();
        DunMainDraw();
        BtGameModeFlag = 0;
        int result = GameLoop();
        if (BtGameModeFlag == 0) {
            BtGameModeFlag = BT_GAME_MODE_PLAY;
        }
        SelectToRetail();
        return result;
    }

    // The owner went down: the menu closes (the game's own downing goes on). DC_COOP_MUTATE=menudown: it stays.
    auto is_down = [](int player) {
        return DownOf(coop::PlayerFromWire(player)); // (G2 round 3: coop_player's one rule, the resident's down or its body's)
    };

    if (g_second.live && is_down(g_second.owner) && !Mutated("menudown")) {
        SecondHandHome();
        g_second.live = false;
        DeleteSecondBlocks();
        std::printf("coop-fullmenu: player %d's second menu closes: down\n", g_second.owner);
    }

    bool down = (FirstOpen() && is_down(g_full.owner)) || (g_second.first_closed && !g_second.live);

    if (down && !Mutated("menudown")) {
        // coop-deadstick (Jep's 2026-10-27 run: after P1 died in his menu, his stick moved his quick-use slots): the
        // first menu still open ends the game's own way, as its close and the escape's do. Without ExitBattleMenu the
        // pad stayed in the menu's stick mode (MenuModeOn 0x78), so his stick pressed the d-pad and D-pad Left/Right
        // moved the slots. DC_COOP_MUTATE=deadstick (twin): no exit, as before.
        if (FirstOpen() && !Mutated("deadstick")) {
            FirstHandHome();
            OwnerViewBegin(g_full.owner);
            ExitBattleMenu(1);
            OwnerViewEnd();
        }
        if (g_second.live) {
            SecondHandHome();
            g_second.live = false;
            DeleteSecondBlocks();
        }
        g_second = SecondMenu{};
        g_full.live = false;
        if (CoopPlainPlay()) {
            gameTask = GAME_TASK_MENU_CLOSE;
        }
        std::printf("coop-fullmenu: player %d's menu closes: down (task %#x)\n", g_full.owner, gameTask);
        DunMainDraw();
        BtGameModeFlag = 0;
        int result = GameLoop();
        if (BtGameModeFlag == 0) {
            BtGameModeFlag = BT_GAME_MODE_PLAY;
        }
        SelectToRetail();
        return result;
    }

    if (!CoopPlainPlay() && gameTask != g_full_task_logged) {
        g_full_task_logged = gameTask;
        std::printf("coop-fullmenu: the world went to task %#x with the menu open\n", gameTask);
    }

    if (BattleMenuFlag == BTLMENU_STATE_EXIT) {
        CloseTrace(false, true);
    }
    BtGameModeFlag = BT_GAME_MODE_BATTLE_MENU;
    Draw();
    StepSelect();

    if (g_full.ticks % 60 == 1) {
        std::printf("coop-fullmenu: open %d ticks, task %#x, drawn %s\n", g_full.ticks, gameTask, ShownHere() ? "here" : "hidden");
        std::fflush(stdout); // coop-menuflake: a test stops a copy by its PID, and the log's stdout part must hold the menu's lines by then
    }

    // GameLoop's tail (a floor left, the fade), with neither of its mode switches taking the tick.
    BtGameModeFlag = 0;
    int result = GameLoop();
    if (BtGameModeFlag == 0) {
        BtGameModeFlag = BT_GAME_MODE_BATTLE_MENU;
    }
    return result;
}

void MenuStateSave(std::vector<unsigned char> &to) {
    SaveMenu(to);
}

void MenuStateLoad(const std::vector<unsigned char> &from) {
    LoadMenu(from);
}

std::size_t MenuStateBytes() {
    return MenuStateSize();
}

const int *MenuSecondBlocks(int *count) {
    *count = kSecondBlockCount;
    return SecondBlocks();
}

u_long128 *MenuSecondBuffer() {
    // One arena block for whichever second menu is open (a floor's or a town's: never both), zeroed at each opening.
    static const char kSecondArena = 0;
    u_long128        *buffer = reinterpret_cast<u_long128 *>(ArenaBlock(&kSecondArena, kSecondBufferQuads * 16));

    std::memset(buffer, 0, kSecondBufferQuads * 16);
    g_second_arena = buffer;
    return buffer;
}

bool MenuBuildsWorldWeapon(int chara) {
    // coop-localmenu 3c: a local menu's equip builds the world's weapon when its poke applies, on every copy on one tick
    // (ApplyPoke), never here alone: the weapon's frames are the swing's hit points. DC_COOP_MUTATE=localmenu_weapon_here
    // (twin): built here at once, as the lockstep menu did on both.
    if (g_local.live && !Mutated("localmenu_weapon_here")) {
        std::fprintf(stderr, "coop-localmenu: player %d's weapons page builds no weapon here: the equip's command does\n", g_local.owner);
        return false;
    }
    if (g_full.player_chara < 0 || chara == g_full.player_chara || Mutated("herweapon_world")) {
        return true;
    }
    std::fprintf(stderr, "coop-fullmenu: player 2's weapons page leaves the world's weapon (member %d) alone: member %d is hers\n",
                 g_full.player_chara, chara);
    return false;
}

void MenuWeaponBuildTrace(const void *file) {
    // stderr: a crash right after it loses stdout's buffered lines (lesson: harness traps).
    COOP_TEST_SWITCH(bool, debug, TestEnv("DC_COOP_MENUDEBUG") != nullptr);

    if (!debug) {
        return;
    }

    const auto *at = static_cast<const u_long128 *>(file);
    const bool  second = g_second_arena != nullptr && at >= g_second_arena && at < g_second_arena + kSecondBufferQuads;

    std::fprintf(stderr, "coop-fullmenu: player %d's weapons page rebuilds the weapon from the %s menu's files (second menu %s)\n", g_stepping,
                second ? "second" : "first", g_second.live ? (g_second.owner == 1 ? "player 1's" : "player 2's") : "closed");
}

void FullMenuResetForSession(bool keep_own_local) {
    // coop-menushut (coop-menutpose's reverse: player 1's menu open as player 2 took the floor's gate, shut on the next tick):
    // the one left on a floor takes a checkpoint there as the link goes down (netplay's Close: her way back by catch-up) and takes
    // its own state again (TakeState(own)), whose session reset ended his local menu's engine; its close command followed
    // (ActorMenuSync), against DCO-116 (the one left alone keeps their menu open, the world waiting under it, till they close it).
    // A local menu's engine is this copy's own (it runs on its owner's copy alone; its bits, the agreed state, go in the
    // checkpoint and its close comes by command, recorded): a self-take is this copy's own state again, so the engine goes on.
    // DC_NETPLAY_MUTATE=leave_checkpoint_shuts_menu (twin, netplay's TakeState): ended, as before.
    const LocalMenu kept = keep_own_local && g_local.live ? g_local : LocalMenu{};

    g_full = FullMenu{};
    g_full_task_logged = -1, g_full_view_logged = false;
    g_second = SecondMenu{};
    g_select = ItemSelect{};
    g_local = kept;
    if (kept.live) {
        std::printf("coop-localmenu: player %d's menu goes on through this copy's own checkpoint (open %d ticks)\n", kept.owner, kept.ticks);
    }
}

// (coop-forcedclose: a menu every copy steps: what it holds is kept by its player's copy alone)
static bool SteppedHandKeep(int player) {
    const bool first = FirstOpen() && g_full.owner == player, second = g_second.live && g_second.owner == player;

    if (!first && !second) {
        return false;
    }
    BodyScope own(MenuSlot(player));

    if (second) {
        SecondIn();
    }
    OwnerViewBegin(player);
    CoopMenuHandKeep(player, ED_MENU_BATTLE);
    OwnerViewEnd();
    if (second) {
        SecondOut();
    }
    return true;
}

// coop-forcedclose: this copy's own floor menu's held thing kept as a state is taken over it (CoopMenuHandsKeep). False: none open.
bool FullMenuHandKeep(int player) {
    if (!g_local.live) {
        return SteppedHandKeep(player);
    }
    BodyScope own(MenuSlot(g_local.owner));

    OwnerViewBegin(g_local.owner);
    {
        LocalWrites writes(false); // (its own edits not applied yet over the bag, as its draw reads it)
        CoopMenuHandKeep(g_local.owner, ED_MENU_BATTLE);
    }
    OwnerViewEnd();
    return true;
}

// ... and act on a floor in that player's view, its writes to every copy, as a menu's step (CoopMenuHandsBack). Not where its body is not placed yet.
void FullMenuInOwnView(int player, void (*act)()) {
    if (mode != 3 /* GAME_MODE_DUNGEON */ || UserStatus == nullptr) {
        return;
    }
    BodyScope  own(MenuSlot(player));
    const bool view = OwnerHasView(player);

    if (view && CurBody().loaded_chara < 0) {
        return;
    }
    OwnerViewBegin(player);
    if (!view || !OwnBags() || g_full.bag_swapped || StatusBagPlayer() == player) {
        LocalWrites writes(true);

        act();
    }
    OwnerViewEnd();
}

// ... and whether writes of this copy's menus are on no tick yet.
bool FullMenuWritesOut() {
    return !g_pokes.empty();
}

void FullMenuEndForJob() {
    if (g_full.live || g_local.live || g_second.live) {
        std::printf("coop-fullmenu: a job starts with a menu open (full %d, local %d, second %d): it ends first\n", g_full.live ? 1 : 0,
                    g_local.live ? 1 : 0, g_second.live ? 1 : 0);
    }
    FullMenuEndForSplit();
    FullMenuResetForSession();
    CoopMenuHandsForJob();
}

void FullMenuEndForSplit(bool keep_local) {
    if (g_second.live) {
        SecondHandHome(); // coop-forcedclose
    }
    if (g_full.live) {
        g_full.live = false;
        // (coop-ghostfeather: in its owner's view, as its down close's is: its tidy and count its owner's bag, not player 1's.
        // DC_COOP_MUTATE=downclose_world_view (twin): outside it, as before)
        const bool view = !Mutated("downclose_world_view");
        BodyScope  own(MenuSlot(g_full.owner));

        if (view) {
            OwnerViewBegin(g_full.owner);
        }
        CoopMenuHandHome(g_full.owner); // coop-forcedclose
        ExitBattleMenu(1);
        if (view) {
            OwnerViewEnd();
        }
        BtGameModeFlag = BT_GAME_MODE_PLAY;
        std::printf("coop-fullmenu: player %d's menu ends at the split after %d ticks\n", g_full.owner, g_full.ticks);
    }
    // coop-localmenu: this copy's own local menu too; its close command follows (ActorMenuSync). coop-016 (option A): not a stayer's
    // own, kept open across her split (CoopWorldsStayOnFloor): it and its pad's stick mode go on.
    if (keep_local && g_local.live) {
        std::printf("coop-localmenu: player %d's menu stays open across the split after %d ticks\n", g_local.owner, g_local.ticks);
        return;
    }
    if (g_local.live) {
        // coop-basereds (x-dungeon-descent-menu-p1, OUT OF SYNC at tick 180, part melt): the gate question closes the asked player's local
        // menu here (CoopWorldsGateVote), on the menu's copy alone; its way out's writes go to every copy (LocalMenuExit).
        // DC_COOP_MUTATE=splitmenu_writes_here (twin): outside them, as before.
        LocalMenuExit("splitmenu_writes_here", true);
        g_local.live = false;
        g_local.jump = 0;
        std::printf("coop-localmenu: player %d's menu ends at the split after %d ticks\n", g_local.owner, g_local.ticks);
    }

    if (PadMenuThreshold() != 0) {
        std::printf("coop-fullmenu: the pad leaves the menu's stick mode (%d) at the split\n", PadMenuThreshold());
        GamePad.MenuModeOff();
        GamePad.AutoRepeatOff();
    }
}

} // namespace coop

bool FullMenuSaveHere() {
    const int owner = coop::g_stepping != 0 ? coop::g_stepping : 1;

    if (coop::Mutated("save_both")) {
        std::printf("coop-save: player %d's save written on this copy (player %d)\n", NetplayPartnerLinked() ? owner : coop::LinkPlayer().n(),
                    coop::LinkPlayer().n());
        std::fflush(stdout);
        return true;
    }
    if (NetplayJoins() && NetplayCatchUnderWay()) {
        std::printf("coop-save: the host's save in the catch-up's replay: not written on this copy\n");
        std::fflush(stdout);
        return false;
    }
    if (!NetplayPartnerLinked() || coop::PlayerFromWire(owner) == coop::LinkPlayer()) {
        // (coop-savelocal: into this PC's own save folder, whoever's game it is: the folder's name for the log)
        std::printf("coop-save: player %d's save written on this copy (player %d) in its folder '%s'\n", NetplayPartnerLinked() ? owner : coop::LinkPlayer().n(),
                    coop::LinkPlayer().n(), std::filesystem::relative(dc::save::SaveSlotsRoot(), PathsSaveRoot()).generic_string().c_str());
        std::fflush(stdout);
        return true;
    }
    std::printf("coop-save: player %d's save is written on their own copy; this copy (player %d) writes none\n", owner, coop::LinkPlayer().n());
    std::fflush(stdout);
    return false;
