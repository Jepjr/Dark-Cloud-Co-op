// coop_interact.cpp's part: the key picker, the gates and their tests. Included by coop_interact.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-skeldoor (Jep: no player's interaction pauses the other): his Cross at a slot whose Cross only shows a message (a
// key door's "locked" line, a gate's lock) ran its script as the game's one task, which held her. The message shows on his
// screen instead (CrossMessagePrompt(1), drawn on his copy), as hers does since coop-p2prompt. DC_COOP_MUTATE=hiscrosspause
// (twin): the script, as before.
// coop-samevote: whose Cross started the game's script now (1 up: player 1's own Cross, else the body's player whose Cross it was).
int ScriptStarter() {
    return g_script_starter;
}

bool HisCrossBeside(int script_no) {
    const bool hers = g_her_script_start;

    g_her_script_start = false;

    if (hers || gameTask != GAME_TASK_SCRIPT_START || BtEventInfo.action_mode != 1 || BtEventInfo.chara_help || Mutated("hiscrosspause") ||
        NowEventMan == nullptr) {
        return false;
    }

    gameTask = GAME_TASK_PLAY; // (what CrossMessagePrompt asks)

    if (!CrossMessagePrompt(1, script_no)) {
        gameTask = GAME_TASK_SCRIPT_START;
        return false;
    }

    return true;
}

bool DoorRefusing(int player) {
    const DoorRun &door = g_doors[player - 1];

    return door.on && (door.refusing || door.jumping); // (coop-xiaogap: a character spot's jump holds its user too)
}

bool OpenKeyPick() {
    return OpenKeyPickFor(2, nullptr);
}

// A pick in a dungeon at its slot (Cur()), routed as its slot wants: a lock's key, a key door, any other slot's script with the
// pick as its window's answer. pt1111c (Jep, 2026-11-11): first, the item an item scene's script wants (a story scene that needs
// every player, CoopWorldsItemSceneAsk) is held and every other player asked, whatever the slot (Wise Owl Forest floor 9's
// switch is an event slot, Shipwreck floor 17's music box lock a gatekey one); the yes starts it by StartPickedItemScene.
void RouteDungeonPick(const PickEntry &entry) {
    SoundOwner sound(Mutated("picksound") ? 0 : g_who); // coop-picksound: the picker's (also from the item scene's test hook)

    if (static const bool trace = TestEnv("DC_COOP_TEST_ITEM_SCENE") != nullptr; trace) { // (x-item-scene: the route's own guards)
        std::fprintf(stderr, "coop: test: item scene route: go %d event %d wanted %d held %d\n", g_item_scene_go ? 1 : 0, Cur().event != nullptr ? 1 : 0,
                     Cur().event != nullptr ? ScriptWantedItem(Cur().event->script_no) : -1, Holds(PickPack(entry.shared), entry.item) ? 1 : 0);
    }

    if (!g_item_scene_go && Cur().event != nullptr && ScriptWantedItem(Cur().event->script_no) == entry.item &&
        Holds(PickPack(entry.shared), entry.item) && CoopWorldsItemSceneAsk(g_who, Cur().slot, entry.item, entry.shared)) {
        std::printf("coop: %s key picker: item %d at event %s waits for every player's yes\n", PickerName(g_who), entry.item,
                    Cur().event->name);
        return;
    }
    if (OtherFloorsOnly(PickPack(entry.shared), entry.item)) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
    } else if (!Cur().gate) {
        // coop-choosing: a back-half door's item (its unlock) beside the game too, as a door's (its script's item path is a door's).
        const bool ura = std::strncmp(Cur().event->name, "ura", 3) == 0 && !Mutated("ura_task");

        if (!(DoorScript(Cur().event->script_no) || ura ? StartDoorBeside(entry) : StartWithAnswer(entry))) { // coop-keydoor
            SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        }
    } else if (GateDoorScript(Cur().event->script_no) && !Mutated("gatekeyno")) {
        // coop-gateflow: the lock's own script, its doors opening beside the game. coop-gatekeyno: whatever the pick, as
        // retail's window answers its script: the script takes its key and plays its refusal on the user for anything else.
        if (!StartDoorBeside(entry)) {
            SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        }
    } else if (entry.item != LockKey(Cur().event)) { // coop-gatekeyno: the lock's own key
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        PickNote("Nothing happens.");
    } else if (GateDoorScript(Cur().event->script_no)) {
        if (!StartDoorBeside(entry)) {
            SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        }
    } else if (!UseGateKey(entry)) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
    }
}

bool OpenKeyPickFor(int player, CDungeonEventData *state) {
    // coop-picksound (Jep's 2026-10-28 run: P1 heard her picker close at the cart): the picker's sounds are its player's,
    // heard on that player's copy only. DC_COOP_MUTATE=picksound (twin): nobody's, heard on both, as before.
    SoundOwner sound(Mutated("picksound") ? 0 : player);
    BodyScope  user(PlayerSlot(player)); // (R3 lane D, Jep 11-28: the player's own body; every read below is a body's, player >= 2)

    if (Mutated("keypause") || Mutated("keydoor") || !CoopPlainPlay() || HisActionHolds(player) || NowEventMan == nullptr || NowDngMap == nullptr || UserStatus == nullptr) {
        return false;
    }

    // Player 1's steps in MenuTick, so only with the co-op menus on (else his Square runs the window as retail's).
    if (player == 1 && (!MenusOn() || Mutated("keypausep1"))) {
        return false;
    }

    if (player >= 2) { // (coop-six6: any body's, in its BodyScope: players 3-6's own Square)
        state = NowEventMan->SearchDataSlotPos2(CurBody().pos);
    }

    if (state == nullptr || state->event->script_no == -1 || state->hold == 0 || state->event->fade != 0 ||
        (player >= 2 && state->event->chara_no != -1 && state->chara_done == CurBody().loaded_chara)) {
        return false; // nothing that wants an item: her Square uses her item
    }

    g_who = player;

    // coop-keydoor: a key door already opening beside the game (the other player's key) wants nothing more.
    if (DoorOpening((int) (state - NowEventMan->event))) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        PickNote("It is opening.");
        return true;
    }

    COOP_TEST_SWITCH(const char *, door, TestEnv("DC_COOP_KEYDOOR")); // (coop-warmconvert WS7 round 4: a job switch)
    ITEM_PACK &party = PickPack(true); // coop-keyring: the ring
    ITEM_PACK         &own = PartnerPack(player);

    Cur().count = 0;
    Cur().cursor = 0;
    Cur().answer = -1;
    Cur().gate = std::strncmp(state->event->name, "gatekey", 7) == 0 && !(door != nullptr && std::string(door) == "script");

    for (int i = 0; i < party.num && i < 103; i++) {
        int item = party.item[i];

        if (Mutated("keyshared") ? item >= ITEM_DUNGEON_START : SharedItem(item)) {
            AddPick(item, true);
        }
    }

    for (int i = 0; i < own.num && i < 103 && !Mutated("keyshared"); i++) {
        int item = own.item[i];

        if (item >= ITEM_DUNGEON_START && item < ITEM_WEAPON_START && !SharedItem(item)) {
            AddPick(item, &own == &party && player >= 2);
        }
    }

    const int key = Cur().gate ? LockKey(state->event) : (int) NowDngMap->gate_key_no; // coop-gatekeyno

    for (int k = 0; k < Cur().count; k++) {
        if (Cur().items[k].item == key) {
            Cur().cursor = k;
        }
    }

    if (Cur().count == 0) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        PickNote("No item to use here.");
        return true;
    }

    Cur().open = true;
    Cur().slot = (int) (state - NowEventMan->event);
    Cur().event = state->event;
    Cur().held = kInputSquare;
    SndSePlay(MENU_SOUND_CURSOR, -1, 0);

    std::string list;

    for (int k = 0; k < Cur().count; k++) {
        list += (k ? " " : "") + std::to_string(Cur().items[k].item) + (Cur().items[k].shared ? "s" : "");
    }

    std::printf("coop: %s key picker opens at event %s (%d items: %s), the game plays on (task %d)\n",
                PickerName(player), state->event->name, Cur().count, list.c_str(), (int) gameTask);
    // coop-gatekeyno: the lock's key and the floor's gate key, which disagreed in Jep's pack 8 session (the cause still open).
    if (Cur().gate) {
        std::fprintf(stderr, "coop: %s key picker at lock %s: its script wants item %d, the floor's gate key is %d (map %d floor %d, map type %d)\n",
                     PickerName(player), state->event->name, ScriptWantedItem(state->event->script_no),
                     (int) NowDngMap->gate_key_no, selectMapNo, UserStatus != nullptr ? (int) UserStatus->cur_floor : -1, (int) NowDngMap->map_type);
    }
    return true;
}

bool KeyPickOpenFor(coop::MaybePlayer player) {
    return player.has() && g_picks[player.get().slot()].open;
}

// coop-doorfix (Jep's 2026-10-30 Local playtest: P2 apart, P1 in the mayor's house, could not open the keyring at the cave
// door): apart, this copy's player is the game's walker, with their own bag in the game's pack and the party's ring beside
// it (her copy: CoopWorldsBagsSwapped), so the ring is SharedRing's wherever it is and the user's own items the game's pack
// (apart, or player 1) or her bag beside it (together).
ITEM_PACK &TownRing(CDngStatusData *status) {
    if (RingOn()) {
        return SharedRing(); // coop-worldkeys: the world's ring, in no bag
    }
    // (player 1's pack, in the swapped-in joiner's own bag record while swapped: coop-onepath S4, WorldsAsidePack)
    return WorldsAsidePack(status->item_pack);
}

ITEM_PACK &TownOwnPack(CDngStatusData *status, int player) {
    return player == 1 || CoopWorldsPairApart() ? status->item_pack : PartnerPack(player); // (player 1's bag is the status's own)
}

bool OpenTownDoorPickFor(int player) {
    SoundOwner sound(Mutated("picksound") ? 0 : player); // coop-picksound

    CDngStatusData *status = SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;

    if (status == nullptr || g_picks[player - 1].open) {
        return false;
    }

    g_who = player;

    // The party's story items and keys (the ring), then the user's own bag's items (separate bags).
    ITEM_PACK &party = TownRing(status);
    ITEM_PACK &own = TownOwnPack(status, player);

    Cur() = KeyPick{};
    Cur().town = true;
    Cur().apart = CoopWorldsSteppedApart();

    for (int i = 0; i < party.num && i < 103; i++) {
        if (SharedItem(party.item[i])) {
            AddPick(party.item[i], true);
        }
    }

    for (int i = 0; i < own.num && i < 103; i++) {
        const int item = own.item[i];

        if (item >= ITEM_DUNGEON_START && item < ITEM_WEAPON_START && !SharedItem(item)) {
            AddPick(item, &own == &party && player >= 2);
        }
    }

    for (int k = 0; k < Cur().count; k++) {
        if (Cur().items[k].item == ITEM_CAVE_KEY) {
            Cur().cursor = k;
        }
    }

    if (Cur().count == 0) {
        Cur().town = false;
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        PickNote("No item to use here.");
        return true;
    }

    Cur().open = true;
    Cur().held = kInputSquare;
    SndSePlay(MENU_SOUND_CURSOR, -1, 0);

    std::string list;

    for (int k = 0; k < Cur().count; k++) {
        list += (k ? " " : "") + std::to_string(Cur().items[k].item) + (Cur().items[k].shared ? "s" : "");
    }

    // (coop-doorfix: on stderr, which a test reads before it stops the copy)
    std::fprintf(stderr, "coop: %s key picker opens at the cave door (%d items: %s), the game plays on\n", PickerName(player),
                 Cur().count, list.c_str());
    return true;
}

bool TownDoorPickOpenFor(int player) {
    return g_picks[player - 1].open && g_picks[player - 1].town;
}

bool TownDoorPickOpenFor(coop::MaybePlayer player) {
    return player.has() && g_picks[player.get().slot()].open && g_picks[player.get().slot()].town;
}

bool TownDoorPickHeldFor(int player) {
    return TownDoorPickOpenFor(player) || g_picks[player - 1].town_closed;
}

int TownCaveKeyUsed() {
    const int user = g_cave_key_user;

    g_cave_key_user = 0;
    return user;
}

bool StepKeyPick(const InputPadState &pad) {
    return StepKeyPickFor(2, pad);
}

// coop-p2actions (Jep's rc3 playtest, 11-13: "pressing X to accept using a key on a door also counts as an attack"): the press that
// closes a picker is the picker's alone. The game's pad reads nothing while a picker is open (MenuFilterPort), so the Cross that
// picked the key, still down on the closing tick (MenuTick steps the picker before the game's pad is read), was a new press to the
// game: GamePad.Down(PadInput_OK) in DunMoveChara, a swing. Her Circle or Triangle that closed hers was a new press to her combat
// input one tick later (its own last buttons were from before the picker): a lock-on, her panel. What the user held as the picker
// closed now stays off their game input until let go, as a chest's prompt already did (coop-hischest, UsePromptHeldAfter); retail
// needs no such thing, its Use Item window being a task of the one game pad, whose press is spent in the window's own frame.
std::uint16_t KeyPickHeldAfter(int player) {
    return player >= 1 && player <= kMaxPlayers ? g_picks[player - 1].held_after : 0;
}

bool StepKeyPickBody(int player, const InputPadState &pad);

bool StepKeyPickFor(int player, const InputPadState &pad) {
    BodyScope  user(PlayerSlot(player)); // (R3 lane D, Jep 11-28: the player's own body; every read below is a body's, player >= 2)
    KeyPick   &pick = g_picks[player - 1];
    const bool was_open = pick.open;

    pick.held_after &= pad.buttons;

    const bool held = StepKeyPickBody(player, pad);

    // (x-skel-door's key cases, DC_COOP_BONEDOOR: what the user's game input did in the 30 ticks after the close)
    static const bool traced = TestEnvInt("DC_COOP_BONEDOOR", -1) >= 0;
    COOP_LOCAL_FN(log) static int        watch[kMaxPlayers] = {};
    COOP_LOCAL_FN(log) static int        acted[kMaxPlayers] = {};
    COOP_LOCAL_FN(log) static int        presses = 0; // (her combat input's new presses at the close)

    if (was_open && !pick.open) {
        pick.held_after = pad.buttons;
        watch[player - 1] = traced ? 30 : 0;
        acted[player - 1] = 0;
        presses = player >= 2 ? CombatPressCount() : presses;
        if (traced) {
            std::fprintf(stderr, "coop-debug: bonedoor: player %d's picker closed holding buttons 0x%04x: kept from their game input 0x%04x\n", player,
                         (unsigned) pad.buttons, (unsigned) KeyPickHeldAfter(player));
        }
    } else if (watch[player - 1] > 0) {
        // Player 1: a swing (action_on 1), a script or a prompt of his; player 2: her swing, her panel, her lock-on.
        // (her lock-on needs a monster in reach, so the press itself counts: a new Circle, Triangle or Square to her combat input)
        const bool act = player == 1 ? BtActStatus.action_on == 1 || !CoopPlainPlay() || UsePromptOpen(coop::kHost)
                                     : CurBody().attacking || CurCombat().panel || CurLock() >= 0 || CombatPressCount() != presses;

        acted[player - 1] += act ? 1 : 0;
        if (--watch[player - 1] == 0) {
            std::fprintf(stderr, "coop-debug: bonedoor: player %d's 30 ticks after the picker closed: %d with an action of the closing press\n", player,
                         acted[player - 1]);
        }
    }
    return held;
}

bool StepKeyPickBody(int player, const InputPadState &pad) {
    SoundOwner sound(Mutated("picksound") ? 0 : player); // coop-picksound

    g_who = player;
    Cur().town_closed = false;

    std::uint16_t pressed = pad.buttons & ~Cur().held;

    Cur().held = pad.buttons;

    if (Cur().note_ticks > 0) {
        Cur().note_ticks--;
    }

    if (!Cur().open) {
        return false;
    }

    // coop-doorprompt: the town door's picker closes when the town is left or the pair goes apart. coop-doorfix: or comes
    // together (one opened apart is the walker's own on this copy alone).
    const bool apart_changed = (CoopWorldsSteppedApart() != Cur().apart);

    if (Cur().town && (mode != 2 /* GAME_MODE_EDIT */ || apart_changed)) {
        ClosePick();
        return false;
    }

    // Knocked down, or the floor changed under it: the picker closes.
    if (!Cur().town && ((player >= 2 && CurBody().down > 0) || NowEventMan == nullptr || Cur().slot < 0 || NowEventMan->event[Cur().slot].event != Cur().event)) {
        ClosePick();
        return false;
    }

    // coop-keydoor (Jep's 2026-10-27 run: his picker stayed open at the Bone Key door after her key opened it): the other
    // player used the slot (its script switched it off or let go of its hold, or its key door is opening beside the game):
    // the picker closes, as a picker does once used.
    if (!Cur().town) {
        const CDungeonEventData &data = NowEventMan->event[Cur().slot];

        if (!data.enabled || data.switch_on == 0 || data.hold == 0 || DoorOpening(Cur().slot)) {
            std::printf("coop: %s key picker closes: event %s was used (switch %d, hold %d, opening %d)\n", PickerName(player),
                        data.event->name, (int) data.switch_on, (int) data.hold, (int) DoorOpening(Cur().slot));
            PickNote("Someone used it first.");
            ClosePick();
            return false;
        }
    }

    if (Mutated("keylook")) { // (the twin: a list that wraps, as before)
        if ((pressed & (kInputDown | kInputRight)) != 0) {
            Cur().cursor = (Cur().cursor + 1) % Cur().count;
            SndSePlay(MENU_SOUND_CURSOR, -1, 0);
        } else if ((pressed & (kInputUp | kInputLeft)) != 0) {
            Cur().cursor = (Cur().cursor + Cur().count - 1) % Cur().count;
            SndSePlay(MENU_SOUND_CURSOR, -1, 0);
        }
    } else {
        // coop-keylook: the game's window is a grid of five, stepped as EventItemSelectKey steps it (Up and Down a row, Left and Right
        // a cell, no wrap), over the items it lists.
        const int old = Cur().cursor;
        const int slots = Cur().count;

        if ((pressed & kInputUp) != 0 && Cur().cursor > 4) {
            Cur().cursor -= 5;
        }
        if ((pressed & kInputDown) != 0 && Cur().cursor < slots - 5) {
            Cur().cursor += 5;
        }
        if ((pressed & kInputLeft) != 0 && Cur().cursor > 0) {
            Cur().cursor--;
        }
        if ((pressed & kInputRight) != 0 && Cur().cursor < slots - 1) {
            Cur().cursor++;
        }
        if (Cur().cursor != old) {
            SndSePlay(MENU_SOUND_CURSOR, -1, 0);
        }
    }

    // coop-dungeonsuite (x-dungeon-suite lock -Other both): the other player's Cross at the same lock ran its script (a game-wide
    // task) just as this picker's Cross came, and UseGateKey refused with "The lock is already open." while the lock stayed shut and
    // the picker closed. While another task runs the pick waits: the picker stays open for the next Cross.
    // DC_COOP_MUTATE=pickbusy: the pick goes ahead and is refused, as before (the twin).
    if ((pressed & kInputCross) != 0 && Cur().gate && !CoopPlainPlay() && !Mutated("pickbusy")) {
        std::printf("coop: %s key picker waits: task %d runs\n", PickerName(player), (int) gameTask);
        PickNote("Not now.");
        return true;
    }

    if ((pressed & kInputCross) != 0) {
        PickEntry entry = Cur().items[Cur().cursor];

        std::printf("coop: %s key picker picks item %d (%s)\n", PickerName(player), entry.item,
                    entry.shared ? "shared" : "her own");

        // coop-doorprompt: the door takes the cave key alone; the town opens the door and sends its player in
        // (TownCaveKeyUsed). coop-sharedkeys (Jep's 2026-10-27 playtest: the key stayed in the bag after the door opened): the
        // key is spent, as the game's own Use Item window at that door spends it (edit.cpp's ED_MENU_USE_ITEM opens it with
        // vanish 1; event 130 itself deletes no item). Both copies on the same tick. DC_COOP_MUTATE=cavekeykeep: kept (twin).
        if (Cur().town) {
            CDngStatusData *status = SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;

            if (entry.item == ITEM_CAVE_KEY) {
                // coop-doorfix: out of the pack it was picked from (the ring apart is beside the game's pack).
                ITEM_PACK *from = status == nullptr ? nullptr : entry.shared ? &TownRing(status) : &TownOwnPack(status, player);
                const bool spent = from != nullptr && !Mutated("cavekeykeep") && TakeOne(*from, ITEM_CAVE_KEY);

                g_cave_key_user = player;
                SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
                std::fprintf(stderr, "coop: %s uses the cave key at the cave door (%s), the game plays on\n", PickerWho(player),
                            spent ? "spent" : "kept");
            } else if (Mutated("cavenote")) {
                SndSePlay(MENU_SOUND_REFUSE, -1, 0);
                PickNote("Nothing happens.");
            } else {
                // coop-doorfix (Jep's 2026-10-30 Local playtest: a wrong item gave "a window cancelled sound" and a "Nothing
                // happens." of ours): as retail's window, a pick it does not want is confirmed and nothing taken, and the door's
                // event plays its refusal on the user (coop_town's CoopTownCaveRefusal, both copies), no message.
                SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
                std::fprintf(stderr, "coop: %s key picker: item %d is not the cave key: confirmed, nothing taken, the door refuses it\n",
                             PickerName(player), entry.item);
                ClosePick();
                CoopTownCaveRefusal(player);
                return true;
            }
        } else {
            RouteDungeonPick(entry); // pt1111c: (out of here, shared with the item scene's test hook)
        }

        ClosePick();
        return true;
    }

    if ((pressed & (kInputCircle | kInputTriangle)) != 0) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        std::printf("coop: %s key picker closed\n", PickerName(player));
        ClosePick();
    }

    return true;
}

// coop-gatekeyno (coop_interact.hpp): at each floor's start, the floor's gate key against the key its lock's script asks for, when
// they differ (Jep's pack 8 session had them differ on every build of the cave's floor 4; the next log names when).
void LogFloorGateKey() {
    if (NowEventMan == nullptr || NowDngMap == nullptr) {
        return;
    }

    for (const CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, "gatekey", 7) == 0) {
            const int wanted = ScriptWantedItem(data.event->script_no);

            if (wanted > 0 && wanted != NowDngMap->gate_key_no) {
                std::fprintf(stderr, "coop: floor's gate key %d is not its lock's (%s, script %d, wants %d): map %d floor %d, map type %d, %s map\n",
                             (int) NowDngMap->gate_key_no, data.event->name, data.event->script_no, wanted, selectMapNo,
                             UserStatus != nullptr ? (int) UserStatus->cur_floor : -1, (int) NowDngMap->map_type,
                             NowDngMap == &UraDungeonMap ? "the back" : "the main");
                std::fflush(stderr);
            }
            return;
        }
    }
}

// pt1111c test hook (DC_COOP_TEST_ITEM_SCENE=<who>[:<script>], x-item-scene, both copies): the pick of an item scene's item, made
// as the key picker makes one (RouteDungeonPick, its Cross), so the vote (or, as before, the script) follows from the game's own
// path. <script>: the slot's program (300, Wise Owl Forest floor 9's switch, the default; 400, Shipwreck floor 17's music box
// lock). <who> 1 or 2: once the row's fixture is loaded and the floor plays (the same link tick on every copy), that player
// picks; apart: once this copy stays on its floor apart as its own member (its player the game's), this copy's player picks.
// The item the script wants goes into the world key ring first (a story item: outside both bags, as coop-worldkeys keeps it),
// and the user is put on the slot. Says whether the user still holds it, each 60 ticks after (the rows that keep it).
// coop-016 (x-item-scene -Case menu): <who>:<script>:menu<P>: the pick once player P's menu is open (the agreed menu state), so
// the question finds P in it.
void ItemSceneTest() {
    static const char *const spec = TestEnv("DC_COOP_TEST_ITEM_SCENE");
    COOP_LOCAL_FN(test) static int               done = 0;
    COOP_LOCAL_FN(test) static int               user = 0;
    COOP_LOCAL_FN(test) static int               wanted = -1;
    COOP_LOCAL_FN(test) static int               ticks = 0;
    COOP_LOCAL_FN(test) static bool              shared = false;

    if (spec == nullptr || mode != GAME_MODE_DUNGEON || UserStatus == nullptr || NowEventMan == nullptr) {
        return;
    }
    if (done == 1 && wanted > 0 && ++ticks % 60 == 0) {
        std::fprintf(stderr, "coop: test: item scene: player %d holds item %d: %d\n", user, wanted,
                     Holds(shared ? SharedRing() : PartnerPack(user), wanted) ? 1 : 0);
        std::fflush(stderr);
    }
    if (done != 0 || !CoopPlainPlay()) {
        return;
    }

    const bool apart = std::strncmp(spec, "apart", 5) == 0;
    // coop-owed1112: apartnow: the pick at the first tick this copy stays apart as its own member, heard or not (the first second)
    const bool now = std::strncmp(spec, "apartnow", 8) == 0;
    const char *colon = std::strchr(spec, ':');
    const int   script = colon != nullptr ? std::atoi(colon + 1) : 300;

    // cand1111b: apart, the pick once the other copy is heard (CoopWorldsItemSceneAsk calls only a copy it has heard; one tick after
    // the split it had not, and the scene was the user's alone: x-item-scene-apart)
    if (now ? !(CoopWorldsApart() && (UserStatus->cur_chara != CHARA_TOAN || coop::LinkedAs().host()))
            : apart ? !(CoopWorldsApart() && CoopWorldsPeerHeard() && UserStatus->cur_chara != CHARA_TOAN) : !NetplayStateFileLoaded()) {
        return;
    }
    if (const char *menu = std::strstr(spec, ":menu"); menu != nullptr && !FullMenuOpenFor(TestSeatOf(std::atoi(menu + 5)))) { // (menu<P>: at this run's seats)
        return;
    }
    // class1fix: <who>:<script>:at<T>: the pick at link tick T or later (the same tick on every copy: after another player's quit)
    if (const char *at = std::strstr(spec, ":at"); at != nullptr && NetplayLinkTick() < std::atoll(at + 3)) {
        return;
    }
    done = 1;
    user = apart ? 1 : TestSeatOf(std::atoi(spec)); // (apart: the game's player is this copy's own, the picker's player 1; <who> at this run's seats)
    // coop-p12sweep3: any player 1-6 (it was players 1 and 2: a test hook's pair); a player 2-6's own body, in its own scope, on the slot
    if (user < 1 || user > kMaxPlayers) {
        return;
    }
    std::optional<BodyScope> body;

    if (user >= 2) {
        body.emplace(PlayerSlot(user));
    }

    for (int slot = 0; slot < 96; slot++) {
        CDungeonEventData &data = NowEventMan->event[slot];

        if (data.event == nullptr || !data.enabled || data.event->script_no != script || (wanted = ScriptWantedItem(script)) <= 0) {
            continue;
        }

        shared = SharedItem(wanted);
        ITEM_PACK &pack = shared ? SharedRing() : PartnerPack(user);

        for (int i = 0; i < pack.num && i < 103; i++) {
            if (pack.item[i] <= 0) {
                pack.item[i] = (s16) wanted;
                pack.item_vol[i] = 0;
                break;
            }
        }

        sceVu0FVECTOR at = {data.pos[0], user == 1 ? CharaMain.pos[1] : CurBody().pos[1], data.pos[2], 1.0f};

        if (user == 1) {
            CharaMain.SetPosition(at);
            sceVu0CopyVector(CharaMain.pos, at);
        } else if (CurBody().chara != nullptr) {
            sceVu0CopyVector(CurBody().pos, at);
            CurBody().chara->frame->SetPosition(at);
            CurBody().chara->SetPosition(at);
        }
        g_who = user;
        Cur().slot = slot;
        Cur().event = data.event;
        Cur().gate = std::strncmp(data.event->name, "gatekey", 7) == 0; // (as OpenKeyPickFor sets it for the slot)
        std::fprintf(stderr, "coop: test: item scene: player %d picks item %d at %s (script %d) at link tick %lld (%s)\n", user, wanted, data.event->name,
                     script, (long long) NetplayLinkTick(), apart ? "apart" : "together");
        std::fflush(stderr);
        RouteDungeonPick(PickEntry{(std::int16_t) wanted, shared});
        return;
    }
    std::fprintf(stderr, "coop: test: item scene: no slot with script %d on this floor\n", script);
    std::fflush(stderr);
}

bool StartPickedItemScene(int player, int slot, int item, bool shared) {
    // (coop-six6: players 3-6's picks too)
    if (player < 1 || player > kMaxPlayers || NowEventMan == nullptr || slot < 0 || slot >= 96 || NowEventMan->event[slot].event == nullptr) {
        return false;
    }

    BodyScope user(PlayerSlot(player)); // (coop-six6: a player 3-6's own items in its own bag; out of any scope here)

    g_who = player;
    Cur().slot = slot;
    Cur().event = NowEventMan->event[slot].event;
    g_item_scene_go = true;
    const bool started = StartWithAnswer(PickEntry{(std::int16_t) item, shared});
    g_item_scene_go = false;
    return started;
}

bool KeyPickAnswer() {
    // (coop-six6: any player's pick, the lowest first; its own items in its own body's bag: the script asks out of any BodyScope)
    g_who = 2;
    for (const coop::PlayerNum p : coop::Players()) {
        if (g_picks[p.slot()].answer >= 0) {
            g_who = coop::PlayerToWire(p); // (g_who is by number)
            break;
        }
    }

    if (Cur().answer < 0) {
        return false;
    }
    BodyScope picker(PlayerSlot(g_who));

    int  item = Cur().answer;
    bool accepted = false;

    Cur().answer = -1;

    // As the window's Cross: an item in the script's list is taken (when the script asks it to vanish); any other
    // is still the answer (the script's own "nothing happens").
    for (int i = 0; i < 13 && BtEventInfo.item_select_list[i] >= ITEM_DUNGEON_START; i++) {
        accepted = accepted || BtEventInfo.item_select_list[i] == item;
    }

    if (accepted && BtEventInfo.item_select_filtered) {
        TakeOne(PickPack(Cur().answer_shared), item);
    }

    if (BtEventInfo.item_select_result != 0) {
        PortItemSelectResult->i = item;
    }

    BtEventInfo.item_select_result = 0;
    std::printf("coop: %s pick %d answers the window (%s, %s), no window opens\n", PickerName(g_who), item,
                accepted ? "accepted" : "not wanted", Cur().answer_shared || g_who == 1 ? "the party's pack" : "her own items");
    return true;
}

// coop-xiaogap2: the session over (this copy back to its title): nothing of it goes on, player 1's run either.
void KeyPickEndRunsForQuit() {
    for (int i = 0; i < kMaxPlayers; i++) { // (coop-six6: every player's)
        BodyScope user(PlayerSlot(i + 1));

        if (g_doors[i].on && g_doors[i].moving) {
            SpotJumpPoseEnd(i + 1);
        }
        g_doors[i].on = false;
        g_doors[i].moving = false;
        g_doors[i].cam = false;
    }
}

// coop-forestback: this copy's player (2-6) becomes the game's player (BesideRunsEnd): every player's run and picker ends, a door stopped so is
// usable again. Its own jump across a gap stopped midway: back where it last stood, not in the air over the gap.
void KeyPickEndRunsForStay(int slot_alone) {
    const int who = g_who;

    for (g_who = 1; g_who <= kMaxPlayers; g_who++) {
        if (slot_alone >= 0 && PlayerSlot(g_who) != slot_alone) {
            continue;
        }
        DoorRun  &door = g_doors[g_who - 1];
        BodyScope user(PlayerSlot(g_who));

        if (door.on && door.spot && door.moving && (slot_alone >= 0 || coop::LinkedAs() == coop::BodyPlayerNo()) && CurBody().ground[3] > 0.0f) { // (a group's: on each of its copies)
            sceVu0CopyVector(CurBody().pos, CurBody().ground);
        }
        if (door.on) {
            if (door.asking) {
                UsePromptEndForLeaver(g_who); // (its question, answered by nobody now)
            }
            EndDoor(door, "its user's group ended here");
        }
        g_picks[g_who - 1] = KeyPick{};
    }
    g_who = who;
}

void KeyPickResetForSession(int slot_alone) {
    for (KeyPick &pick : g_picks) {
        if (slot_alone < 0 || &pick == &g_picks[slot_alone]) {
            pick = KeyPick{};
        }
    }
    if (slot_alone < 0) {
        g_cave_key_user = 0;
    }
    // coop-stalestart (Jep 11-28): whose Cross started the game's script is written on a floor's tick only (KeyDoorTick: the resident, a
    // joiner's own player apart since S9c) and neither a resync nor a merge's checkpoint carries a raw block: her copy, back from the
    // floor apart, kept 2 into the town while his said 1 (OUT OF SYNC at 60 after the merge, again after every resync). A fresh
    // session's: player 1's. DC_COOP_MUTATE=floor_marks_kept (twin): each copy's own, as before.
    if (slot_alone < 0 && !Mutated("floor_marks_kept")) {
        g_script_starter = 1;
    }
    // (wr-rawarena, same rules: every player's run, players 1-6; it was players 1 and 2's alone, so a run of player 3-6's from before a
    // resync went on into the reloaded place on one copy: OUT OF SYNC at every compare. DC_COOP_MUTATE=sum_blocks_kept (twin): as before.)
    const int door_players = Mutated("sum_blocks_kept") ? 2 : kMaxPlayers;

    for (int i = 0; i < door_players; i++) {
        DoorRun &door = g_doors[i];

        if (slot_alone >= 0 && i != slot_alone) {
            continue; // (coop-rejoin: one gone player's alone, PlayerForget)
        }
        // coop-xiaogap2 (Jep 11-18, merge-no-wait: joining never affects the player already there): a session reset comes at a
        // player's drop, at a join's catch-up and at a resync's state (CoopResetForSession), and it turned every run off: his jump
        // across a Xiao gap stopped the moment player 2's copy dropped, and he stood back at the takeoff. A character spot run is
        // the world's (every copy steps it in lockstep, the state set carries it in g_doors, and a joiner's checkpoint is taken
        // after this reset): it goes on, whoever's it is (an absent player's jump lands on the copies still playing, and her rejoin
        // takes it from there). Only the session's end takes it off (KeyPickEndRunsForQuit). DC_COOP_MUTATE=gap_join_ends (twin):
        // every run off, as before.
        if (door.on && door.spot && !Mutated("gap_join_ends")) {
            std::fprintf(stderr, "coop-gapjump: player %d's character spot run goes on through the session reset (step %d, jump tick %d)\n", i + 1,
                         door.ticks, door.motion_tick);
            continue;
        }
        if (door.on && door.moving) {
            SpotJumpPoseEnd(i + 1);
        }
        door.on = false; // coop-keydoor
        door.moving = false;
        door.cam = false;
    }
}

// coop-gateopen (Jep, 2026-10-27): a gate either player opens with its key stays open for both. The key is spent; the
// other player walks up to the open gate and gets the way out's own "go down?" and no key prompt. Together the copies
// open it on one tick (lockstep); the gap was a floor the other copy builds anew: he opens floor 2's gate and goes on,
// she reaches floor 2 later and found it locked, its key spent and its key monster's drop to win again. So each dungeon
// floor whose gate's way out is on goes in a table (dungeon, floor), the same on both copies: lockstep sets it alike
// together, an apart copy tells the other (CoopWorldsGateOpened, kWhatGate progress) and takes the other's
// (GateOpenFromPeer), and a merge's snapshot carries it (OpenGatesBytes). Any floor in the table has its gate opened as
// soon as it is built (its lock off, its way out on, as UseGateKey and the lock's own script leave them). The table
// lasts the session (a floor built again keeps its gate open: the retail game would want a new key). Linked pairs only.
// DC_COOP_MUTATE=gateopen (twin): no table, as before.
namespace {

struct OpenGates {
    std::uint32_t bits[8][4]; // [dungeon][floor / 32], floors 0-127
};

OpenGates g_gates{};
COOP_CARRIED(g_gates, "open gates", "whole: the floors whose gate is open");

bool GateSlot(int dungeon, int floor) {
    return dungeon >= 0 && dungeon < 8 && floor >= 0 && floor < 128;
}

bool GateOpenIn(int dungeon, int floor) {
    return GateSlot(dungeon, floor) && (g_gates.bits[dungeon][floor >> 5] & (1u << (floor & 31))) != 0;
}

// True when it was not in the table yet.
bool MarkGateOpen(int dungeon, int floor) {
    if (!GateSlot(dungeon, floor) || GateOpenIn(dungeon, floor)) {
        return false;
    }

    g_gates.bits[dungeon][floor >> 5] |= 1u << (floor & 31);
    return true;
}

} // namespace

void GateOpenTick() {
    // coop-gateflow (DC_COOP_DEBUG): once a floor build, what this tick sees, for x-gate-flow.
    if (COOP_LOCAL_FN(log) static int said = -1; CoopDebug() && mode == 3 /* GAME_MODE_DUNGEON */ && said != NetplayFloorBuilds() && UserStatus != nullptr) {
        said = NetplayFloorBuilds();
        std::fprintf(stderr, "coop-debug: gate open: watching build %d, here floor %d, role %d, dungeon %d floor %d\n", said, CoopWorldsHereFloor(),
                     coop::OwnPlayer().n(), selectMapNo, (int) UserStatus->cur_floor);
    }

    if (Mutated("gateopen") || mode != 3 /* GAME_MODE_DUNGEON */ || UserStatus == nullptr || selectMapNo < 0) {
        return;
    }

    CDungeonEventData *lock = nullptr;
    CDungeonEventData *way_out = nullptr;

    for (CDungeonEventData &data : DngEventMan.event) {
        if (lock == nullptr && data.event != nullptr && data.enabled && std::strncmp(data.event->name, "gatekey", 7) == 0) {
            lock = &data;
        }
    }

    const char *suffix = lock != nullptr ? std::strchr(lock->event->name, '_') : nullptr;

    for (CDungeonEventData &data : DngEventMan.event) {
        const char *own = data.event != nullptr ? std::strchr(data.event->name, '_') : nullptr;

        if (way_out == nullptr && suffix != nullptr && data.event != nullptr && data.enabled && std::strncmp(data.event->name, "out", 3) == 0 &&
            own != nullptr && std::strcmp(own, suffix) == 0) {
            way_out = &data;
        }
    }

    if (lock == nullptr || way_out == nullptr) {
        return; // a floor with no gate (a boss's)
    }

    // coop-gateflow: a gate open on a floor this copy built after it was opened (the table, below, or a late join's state set;
    // on any copy, its place in the worlds aside) has its doors put open too, once a build (the floor's own opening leaves
    // them so already; again is the same). Not while a lock's script opens them. DC_COOP_MUTATE=gateshut (twin): the doors
    // stay as built, shut.
    COOP_LOCAL_FN(cache) static int shown_build = -1;
    // coop-warmreset (WS7): again at a warm pair's job (its fixture on the same build left the doors as the state set has them)
    COOP_TEST_JOB_RESET(shown_build, -1, "job_gate_kept");
    const int  lock_slot = (int) (lock - DngEventMan.event);

    if (NowEventMan == &DngEventMan && lock->switch_on == 0 && way_out->switch_on != 0 && shown_build != NetplayFloorBuilds() &&
        !DoorOpening(lock_slot) && !Mutated("gateshut")) {
        shown_build = NetplayFloorBuilds();
        ShowGateOpen(lock_slot);
    }

    if (!NetplayConfigured() || CoopWorldsHereFloor() < 0) {
        return;
    }

    const int dungeon = selectMapNo;
    const int floor = UserStatus->cur_floor;

    // The floor whose lock this copy saw locked: only its opening counts, not the old floor's slots still there for a
    // moment after the way out moved cur_floor on (they would mark the next floor).
    COOP_LOCAL_FN(cache) static int armed = -1;

    if (lock->switch_on != 0) {
        armed = dungeon * 256 + floor;
    }

    if (lock->switch_on == 0 && way_out->switch_on != 0) {
        if (armed == dungeon * 256 + floor && MarkGateOpen(dungeon, floor)) {
            std::fprintf(stderr, "coop: gate open: dungeon %d floor %d opened on this copy (player %d), %s\n", dungeon, floor, coop::OwnPlayer().n(),
                         CoopWorldsApart() ? "apart: told to the other copy" : "together");
            std::fflush(stderr);
            CoopWorldsGateOpened(dungeon, floor);
        }
    } else if (GateOpenIn(dungeon, floor) && lock->switch_on != 0) {
        lock->Stop();
        way_out->Start();
        std::fprintf(stderr, "coop: gate open: dungeon %d floor %d was opened before, its gate opens here (event %s, way out %s)\n", dungeon,
                     floor, lock->event->name, way_out->event->name);
        std::fflush(stderr);
    }
}

void GateOpenFromPeer(int dungeon, int floor) {
    if (!Mutated("gateopen") && MarkGateOpen(dungeon, floor)) {
        std::fprintf(stderr, "coop: gate open: dungeon %d floor %d opened on the other copy\n", dungeon, floor);
        std::fflush(stderr);
    }
}

bool GateOpenKnown(int dungeon, int floor) {
    return GateOpenIn(dungeon, floor);
}

unsigned char *OpenGatesBytes(std::size_t *size) {
    *size = sizeof g_gates;
    return reinterpret_cast<unsigned char *>(&g_gates);
}

void SeatStealTest() {
    static const int seat = TestEnvInt("DC_COOP_TEST_SEAT_STEAL", 0);
    COOP_LOCAL_FN(test) static bool      done = false;

    if (coop::PlayerFromWire(seat) != coop::BodyPlayerNo() || done || CurBody().chara == nullptr || !CurBody().visible || NetplayStateLoadPending() || !NetplayStateFileLoaded() ||
        !CoopPlainPlay() || NetplayLinkTick() < 120) {
        return;
    }
    done = true;

    sceVu0FVECTOR at;

    sceVu0CopyVector(at, CurBody().pos);
    at[0] += 30.0f;
    at[1] += 10.0f;
    std::fprintf(stderr, "coop-debug: test: player %d's member %d steals item %d off a monster 30 ahead at link tick %lld\n", seat, CurBody().loaded_chara,
                 (int) ITEM_BREAD, (long long) NetplayLinkTick());
    StealSet(at, ITEM_BREAD, CurBody().loaded_chara); // (the steal hit's own call, its member the hitter)
}

void SeatGateKeyTest() {
    static const int seat = TestEnvInt("DC_COOP_TEST_SEAT_GATEKEY", 0);
    COOP_LOCAL_FN(test) static bool      done = false;

    if (coop::PlayerFromWire(seat) != coop::BodyPlayerNo() || done || NowDngMap == nullptr || NowEventMan == nullptr || RandomItem == nullptr || CurBody().chara == nullptr ||
        NetplayStateLoadPending() || !NetplayStateFileLoaded() || !CoopPlainPlay()) {
        return;
    }
    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, "gatekey", 7) == 0) {
            done = true;
            for (int axis : {0, 1, 2}) {
                CurBody().pos[axis] = data.pos[axis];
            }
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);

            sceVu0FVECTOR at;

            sceVu0CopyVector(at, CurBody().pos);
            RandomItem->Set(at, 101, -1, NowDngMap->gate_key_no);
            std::fprintf(stderr, "coop-debug: test: player %d's body put on event %s at link tick %lld, gate key %d dropped at its feet\n", seat,
                         data.event->name, (long long) NetplayLinkTick(), (int) NowDngMap->gate_key_no);
            return;
        }
    }
}

// Test hook (DC_COOP_KEYDOOR=1, with DC_COOP_PLACE=gatekey): once on the floor, the floor's gate key falls at the
// partner's feet, so only she picks it up; then each change of the gate lock's hold and of the party's count of
// the key is logged, for x-dungeon-p2 keydoor. Both copies do the same on the same tick (lockstep).
// coop-warmconvert (WS7 round 4, x-dungeon-p2's keydoor rows as warm jobs): the switch is a job's own and its counts and said
// states start again at each job (from the job's fixture, as a fresh copy's from its load). DC_COOP_MUTATE=keydoor_job_kept
// (warm-repeat-selftest -Group convert -CoopTwin keydoor_job_kept -Only keydoor): kept from the job before, as before.
void KeyDoorTest() {
    COOP_TEST_SWITCH(bool, on, TestEnv("DC_COOP_KEYDOOR") != nullptr);
    COOP_LOCAL_FN(test) static int ticks = 0;
    COOP_LOCAL_FN(test) static int hold = -2;
    COOP_LOCAL_FN(test) static int held = -2;
    COOP_LOCAL_FN(test) static bool p1_put = false;
    COOP_LOCAL_FN(test) static int  seen[96][2];
    COOP_LOCAL_FN(test) static int  bread = -1;
    COOP_LOCAL_FN(test) static int  open_for = 0;
    COOP_LOCAL_FN(test) static int  job = TestJobGeneration();

    if (job != TestJobGeneration()) {
        job = TestJobGeneration();
        if (!TestJobResetKept("keydoor_job_kept")) {
            ticks = 0;
            hold = held = -2;
            p1_put = false;
            std::memset(seen, 0, sizeof seen);
            bread = -1;
            open_for = 0;
        }
    }

    if (!on || NowDngMap == nullptr || NowEventMan == nullptr || UserStatus == nullptr || RandomItem == nullptr) {
        return;
    }

    int key = NowDngMap->gate_key_no;

    if (++ticks == 2) {
        InventoryTestSeed(); // coop-keypick: DC_COOP_BAGSEED (her own Bread)
    }

    // coop-keyring: DC_COOP_KEYDOOR=p1pick: at Toan's feet instead, so player 1 picks it up (his game's own pickup and its
    // presentation) and her Square and Cross at the lock use it (x-dungeon-p2 keydoorp1).
    COOP_TEST_SWITCH(bool, p1pick, std::string(TestEnvOr("DC_COOP_KEYDOOR", "")) == "p1pick");

    if (ticks == 30) {
        sceVu0FVECTOR at;

        sceVu0CopyVector(at, p1pick ? CharaMain.pos : CurBody().pos);
        RandomItem->Set(at, 101, -1, key);
        std::printf("coop-debug: keydoor: gate key %d dropped at the %s's feet, player %.0f away\n", key, p1pick ? "player" : "partner",
                    DistVector(CurBody().pos, CharaMain.pos));
    }

    int now_held = 0;

    for (int i = 0; i < 103; i++) { // GetItem fills the first free of all 103 slots
        if (SharedRing().item[i] == key) { // coop-keyring: the ring wherever this copy keeps it
            now_held++;
        }
    }

    int now_hold = -1;

    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, "gatekey", 7) == 0) {
            now_hold = data.hold;

            // DC_COOP_KEYDOOR=p1: once her pickup is in the party's pack and its presentation is over (tick 450), Toan stands on the lock
            // too, so player 1's own Square uses the key she picked up (the ring is either player's).
            if (!p1_put && now_held > 0 && ticks >= 450 && CoopPlainPlay() && std::string(TestEnvOr("DC_COOP_KEYDOOR", "")) == "p1") {
                p1_put = true;
                CharaMain.SetPosition(data.pos);
                sceVu0CopyVector(CharaMain.pos, data.pos);
                std::printf("coop-debug: keydoor: tick %d player 1 put on event %s\n", ticks, data.event->name);
            }

            break;
        }
    }

    // Every event's hold and switch, so the test sees which one the key's script releases.

    for (int i = 0; i < 96; i++) {
        CDungeonEventData &data = NowEventMan->event[i];
        int                hold_now = data.event != nullptr && data.enabled ? data.hold : -1;
        int                switch_now = data.event != nullptr && data.enabled ? data.switch_on : -1;

        if (ticks > 1 && (seen[i][0] != hold_now || seen[i][1] != switch_now)) {
            std::printf("coop-debug: keydoor: tick %d event %d %s hold %d -> %d, switch %d -> %d\n", ticks, i,
                        data.event != nullptr ? data.event->name : "-", seen[i][0], hold_now, seen[i][1], switch_now);
        }

        seen[i][0] = hold_now;
        seen[i][1] = switch_now;
    }

    if (now_hold != hold || now_held != held) {
        std::printf("coop-debug: keydoor: tick %d gate lock hold %d, party holds key %d x%d, task %d\n", ticks, now_hold, key,
                    now_held, (int) gameTask);
        hold = now_hold;
        held = now_held;
    }

    // coop-keypick: while her picker is open, the game's task and where Toan stands, every 20 ticks (x-dungeon-p2
    // keydoor: the task stays play and player 1's stick moves him).
    // Her own Bread (DC_COOP_BAGSEED=/148), so keydooritem sees it stay in her bag.
    int        bread_now = 0;
    ITEM_PACK &own = PartnerPack();

    for (int i = 0; i < own.num && i < 103; i++) {
        bread_now += own.item[i] == ITEM_BREAD ? 1 : 0;
    }

    if (bread_now != bread) {
        std::printf("coop-debug: keydoor: tick %d her bag carries %d of item %d\n", ticks, bread_now, (int) ITEM_BREAD);
        bread = bread_now;
    }

    int owner = KeyPickOpenFor(coop::kHost) ? 1 : KeyPickOpenFor(coop::PlayerFromWire(TestJoinerPlayer())) ? TestJoinerPlayer() : 0; // (the key door test's two players: the host, its joiner)

    open_for = owner != 0 ? open_for + 1 : 0;

    if (open_for % 20 == 1) {
        std::printf("coop-debug: keydoor: tick %d picker open, task %d, player at (%.1f %.1f), partner at (%.1f %.1f), owner %d\n", ticks,
                    (int) gameTask, CharaMain.pos[0], CharaMain.pos[2], CurBody().pos[0], CurBody().pos[2], owner);
    }
}

// Test hook (DC_COOP_KEYRING), each dungeon tick (apart too, where KeyDoorTest does not run): while this copy is apart, its
// own player uses the floor's gate key from the party's ring at the gate's lock, as player 1's Square and Cross do (his own
// picker, OpenKeyPickFor(1)):
//   stay: after 300 ticks of apart play (her copy, left on the floor with the key she picked up while together).
//   host: the floor's gate key falls at the player's feet after 300 ticks of apart play (the pickup and its presentation are
//         the game's), and he uses it 300 ticks later.
//   watch: the lines below only.
//   drop: (coop-keyfloor, her copy left on the floor) the floor's gate key falls at the player's feet after 300 ticks of
//         apart play; she uses it at the lock after 1500, or (DC_COOP_KEYRING_GO=<file>) once that file is there: the test
//         makes it when the other copy has logged its own try ("after the try"), so her use never comes first, whatever the
//         load (coop-keyhide: on the dun1-f1 fixture the two met at 1500).
//   try:  (coop-keyfloor, his copy on the next floor) after 900 ticks of apart play, the ring's key (found on her floor) at
//         this floor's lock.
// DC_COOP_GATEKEY=N: every floor's gate wants item N, as in the six dungeons with one gate key (the test's Wise Owl
// Forest picks one of three per floor).
// lines_only: from the link's tick (CoopWorldsTick), which runs on a floor where the co-op step may not (after a join).
// Every 300 calls and at each change, on stderr: "keyring: tick T lock switch S, way out switch W, ring holds key K xN,
// apart A".
void KeyRingTest(bool lines_only) {
    static const char *how = TestEnv("DC_COOP_KEYRING");
    COOP_LOCAL_FN(test) static int         ticks = 0;
    COOP_LOCAL_FN(test) static int         play = 0;
    COOP_LOCAL_FN(test) static int         step = 0; // 0 waiting, 1 picker open, 2 picked
    COOP_LOCAL_FN(test) static bool        dropped = false;
    COOP_LOCAL_FN(test) static std::string last;

    if (how == nullptr || NowDngMap == nullptr || NowEventMan == nullptr || UserStatus == nullptr || RandomItem == nullptr) {
        return;
    }

    static const int gate_key = TestEnvInt("DC_COOP_GATEKEY", -1);

    if (gate_key > 0 && NowDngMap->gate_key_no != gate_key) {
        std::fprintf(stderr, "coop-debug: keyring: floor's gate key %d made %d (DC_COOP_GATEKEY)\n", NowDngMap->gate_key_no, gate_key);
        NowDngMap->gate_key_no = gate_key;
    }

    const std::string  kind = how;
    const bool         host = kind == "host" || kind == "drop";
    const int          key = NowDngMap->gate_key_no;
    CDungeonEventData *lock = nullptr;
    CDungeonEventData *way_out = nullptr;

    for (CDungeonEventData &data : NowEventMan->event) {
        if (lock == nullptr && data.event != nullptr && data.enabled && std::strncmp(data.event->name, "gatekey", 7) == 0) {
            lock = &data;
        }
    }

    const char *suffix = lock != nullptr ? std::strchr(lock->event->name, '_') : nullptr;

    for (CDungeonEventData &data : NowEventMan->event) {
        const char *own = data.event != nullptr ? std::strchr(data.event->name, '_') : nullptr;

        if (way_out == nullptr && suffix != nullptr && data.event != nullptr && std::strncmp(data.event->name, "out", 3) == 0 && own != nullptr &&
            std::strcmp(own, suffix) == 0) {
            way_out = &data;
        }
    }

    int held = 0;

    for (int i = 0; i < 103; i++) {
        held += SharedRing().item[i] == key ? 1 : 0;
    }

    char line[160];

    std::snprintf(line, sizeof line, "lock switch %d, way out switch %d, ring holds key %d x%d, apart %d", lock != nullptr ? (int) lock->switch_on : -1,
                  way_out != nullptr ? (int) way_out->switch_on : -1, key, held, (int) CoopWorldsApart());

    if (ticks++ % 300 == 0 || last != line) {
        std::fprintf(stderr, "coop-debug: keyring: tick %d %s\n", ticks, line);
        last = line;
    }

    // watch: the lines alone (the copy that joins, x-floor-join late -KeyDoor).
    if (lines_only || !(host || kind == "stay" || kind == "try") || !CoopWorldsApart() || !CoopPlainPlay() || BtEventMode != 0) {
        return;
    }

    play++;

    COOP_LOCAL_FN(test) static int drop_slot = -1;
    COOP_LOCAL_FN(test) static int drop_play = 0;

    if (host && !dropped && play >= 300) {
        dropped = true;
        drop_slot = RandomItem->CheckID();
        drop_play = play;
        RandomItem->Set(CharaMain.pos, 101, -1, key);
        std::fprintf(stderr, "coop-debug: keyring: gate key %d dropped at the player's feet\n", key);
    }

    // Where the player and the dropped key are for a while after the drop (the pickup takes the key only once it has risen,
    // with the player within 5 of it).
    if (dropped && drop_slot >= 0 && play - drop_play <= 150 && (play - drop_play) % 10 == 0) {
        const int i = drop_slot;
        const float to_lock = lock != nullptr ? std::hypot(lock->pos[0] - CharaMain.pos[0], lock->pos[2] - CharaMain.pos[2]) : -1.0f;

        std::fprintf(stderr, "coop-debug: keyring: drop +%d: player at (%.0f %.0f), key id %d state %d distance %.1f blocked %d, motion %d, lock %.0f away, event mode %d task %d\n",
                     play - drop_play, CharaMain.pos[0], CharaMain.pos[2], RandomItem->id[i], RandomItem->state[i], RandomItem->distance[i],
                     RandomItem->pickup_blocked[i], (int) CharaMain.motion_no, to_lock, (int) BtEventMode, (int) gameTask);
    }

    // Where the player stood before the lock: he goes back there after his pick, so the test's later Crosses (a joiner's
    // floor questions) do not take him through the opened gate.
    COOP_LOCAL_FN(test) static sceVu0FVECTOR stood;

    const int use_at = kind == "drop" ? 1500 : kind == "try" ? 900 : host ? 600 : 300;
    // drop with DC_COOP_KEYRING_GO: the test's go file (made once the other copy has tried the key) stands in for the 1500,
    // looked for every 30 ticks.
    COOP_LOCAL_FN(test) static bool        gone = false;

    const bool due = (play >= use_at);

    if (step == 0 && due && held > 0 && lock != nullptr && lock->switch_on != 0) {
        sceVu0CopyVector(stood, CharaMain.pos);
        CharaMain.SetPosition(lock->pos);
        sceVu0CopyVector(CharaMain.pos, lock->pos);
        step = OpenKeyPickFor(1, lock) && KeyPickOpenFor(coop::kHost) ? 1 : 0;
        std::fprintf(stderr, "coop-debug: keyring: player (player %d's copy) put on event %s, picker %s\n", coop::OwnPlayer().n(), lock->event->name,
                     step == 1 ? "open" : "not open");
    } else if (step == 1) {
        InputPadState pad{};

        pad.buttons = kInputCross;
        StepKeyPickFor(1, pad);
        step = 2;

        // The lock and the ring at the try itself (coop-keyhide: on a state fixture the other copy's own use of the key could
        // land before this copy's next keyring line, which then showed the ring without it). keyfloor's test makes her go file
        // on this line.
        int after = 0;

        for (int i = 0; i < 103; i++) {
            after += SharedRing().item[i] == key ? 1 : 0;
        }

        std::fprintf(stderr, "coop-debug: keyring: after the try: lock switch %d, ring holds key %d x%d\n", lock != nullptr ? (int) lock->switch_on : -1, key,
                     after);
    } else if (step == 2) {
        CharaMain.SetPosition(stood);
        sceVu0CopyVector(CharaMain.pos, stood);
        step = 3;
    }
}

// Each player's picker, on that player's copy only (the other linked copy steps it and never draws it; couch draws
// both, his on the left), and its last line for a while after.
// coop-p2keygui (Jep's 2026-10-27 playtest: "The shared keyring shouldn't lose the built in GUI for using items"): the picker
// is drawn as the game's own Use Item window (InitEventItemSelect's board, from commenu's eventmnu2.pak, the item icons, the
// cursor frame and hand of the stay-frame sheet), with the picker's list (the shared keys first, then her bag) in its cells,
// five to a row, two rows in view, scrolled with the cursor. Draw-only, on the picker owner's copy: its pictures load there
// at its first draw into a block of its own (kKeyWindowBlock; the game's window takes 0x18 or 16). False while they are not
// there (the text list then). DC_COOP_MUTATE=keypicktext (twin): the text list, as before.
constexpr int kKeyWindowBlock = 0x45;
short        *g_key_window_messages = nullptr; // coop-usebands2: eventmnu2.pak's eventuse.bin, the box's item messages
COOP_LOCAL(g_key_window_messages, "this copy's key window's message file (presentation)");

short *KeyWindowMessages() {
    return g_key_window_messages;
}

CTexture *KeyWindowTexture(const char *name) {
    char copy[32];

    std::snprintf(copy, sizeof copy, "%s", name);
    return TexManager.GetTexture(copy, kKeyWindowBlock);
}

bool LoadKeyWindow() {
    COOP_LOCAL_FN(own) static std::vector<u_long128> board;
    COOP_LOCAL_FN(own) static std::vector<u_long128> icons;
    COOP_LOCAL_FN(own) static int                    tries = 0; // failed loads (coop-keydoor: a join's apply drops the block, which loads again)

    if (KeyWindowTexture("eventmnu") != nullptr && KeyWindowTexture("itemicon") != nullptr) {
        return true;
    }

    if (tries >= 3) {
        return false;
    }

    board.assign(512 * 1024 / sizeof(u_long128), u_long128{});
    icons.assign(384 * 1024 / sizeof(u_long128), u_long128{});

    char   board_name[] = "eventmnu2.pak";
    char   icons_name[] = "itemlst.img";
    char   board_tex[] = "eventmnu.img";
    int    board_size = LoadFileMenuData(board_name, reinterpret_cast<unsigned int *>(board.data()));
    int    icons_size = LoadFileMenuData(icons_name, reinterpret_cast<unsigned int *>(icons.data()));
    u_int *sheet = board_size > 0 ? GetPackFile(reinterpret_cast<u_int *>(board.data()), board_tex, nullptr) : nullptr;

    if (sheet == nullptr || icons_size <= 0 || board_size > (int) (board.size() * sizeof(u_long128)) ||
        icons_size > (int) (icons.size() * sizeof(u_long128))) {
        tries++;
        std::fprintf(stderr, "coop: key picker window: cannot load its pictures (board %d, icons %d bytes)\n", board_size, icons_size);
        return false;
    }

    LOADTEXTURE_INFO2 table[3] = {
        {(char *) sheet,        kKeyWindowBlock, 0},
        {(char *) icons.data(), kKeyWindowBlock, 0},
        {nullptr,               0,               0},
    };

    char messages_name[] = "eventuse.bin";

    g_key_window_messages = reinterpret_cast<short *>(GetPackFile(reinterpret_cast<u_int *>(board.data()), messages_name, nullptr));
    TexManager.DeleteTextureBlock(kKeyWindowBlock);
    TexManager.CleanUpTextureList();
    TexManager.LoadTextureBlockEX(kKeyWindowBlock, table);
    std::fprintf(stderr, "coop: key picker window: pictures loaded (board %d, icons %d bytes)\n", board_size, icons_size);
    return KeyWindowTexture("eventmnu") != nullptr && KeyWindowTexture("itemicon") != nullptr;
}

// One column of the board: its top part, a middle stretched by the language's extra height, its foot (the sheet's own rows).
void KeyWindowColumn(CTexture *board, int x, int y, int width, int u, int u_width, int extra, int alpha) {
    DrawMenu2DSprite(board, CRect_i_(x, y, width, 0x94), CRect_i_(u, 0, u_width, 0x94), alpha);
    DrawMenu2DSprite(board, CRect_i_(x, y + 0x94, width, extra + 0x32), CRect_i_(u, 0x94, u_width, 0x14), alpha);
    DrawMenu2DSprite(board, CRect_i_(x, y + 0x94 + extra + 0x32, width, 0x1E), CRect_i_(u, 0xC6, u_width, 0x1E), alpha);
}

// coop-keylook: each player's window starts again (the game's fade in) when it next opens.
bool g_key_window_fresh[kMaxPlayers] = {true, true, true, true, true, true};
COOP_LOCAL(g_key_window_fresh, "this copy's drawing: the key pick window's draw start (presentation)");

bool DrawKeyWindow(const KeyPick &pick, int player, int local) {
    if (Mutated("keypicktext") || pick.count <= 0 || !LoadKeyWindow()) {
        return false;
    }

    CTexture     *board = KeyWindowTexture("eventmnu");
    CTexture     *icons = KeyWindowTexture("itemicon");

    // coop-usebands (Jep's 2026-10-28 Steam run: the window drew with see-through bands and another item's picture in a gap,
    // not reproduced by a test): each picture's key in the port's registry should still be its own image; when it is not
    // (another image took the key, or none is there), a line says so, once per change, for the next playtest's log.
    for (CTexture *texture : {board, icons}) {
        COOP_LOCAL_FN(log) static unsigned said[2] = {};
        const int       which = texture == board ? 0 : 1;
        const unsigned  tbp = reinterpret_cast<const sceGsTex0 *>(&texture->tex0)->TBP0;
        const dc::render::PortTextureRef ref = dc::render::PortTextureFromCTexture(texture);
        const bool      own = ref.valid && ref.width == (unsigned) texture->width && ref.height == (unsigned) texture->height;
        const unsigned  state = own ? 0u : (tbp | 0x80000000u);

        if (state != said[which]) {
            said[which] = state;
            std::fprintf(stderr, "coop: key picker window: picture %s at key %#x %s (registry %ux%u valid %d, picture %dx%d)\n", texture->name,
                         tbp, own ? "is its own again" : "is NOT its own image", ref.width, ref.height, (int) ref.valid, (int) texture->width,
                         (int) texture->height);
        }
    }

    char          stay_name[] = "stayframe";
    CTexture     *stay = TexManager.GetTexture(stay_name, -1);
    const int     lang = GetMenuLangFlag();
    const int     extra_height = lang > 0 ? 16 : 0;
    const int     extra_width = lang > 0 ? 10 : 0;
    const int     edge = extra_width + 6;
    constexpr int alpha = 0x80;
    // The game's place (180, 210); side by side when one copy shows both pickers (couch).
    const int left = local == 0 ? (player == 1 ? 20 : 340) : 180;
    // coop-usebands2 (Jep, 2026-11-01: ours sat higher than the game's own window): InitEventItemSelect puts the PAL board 20
    // lower (the port is the PAL release). DC_COOP_MUTATE=keywinpal (twin): 210, as before.
#ifdef PAL
    const int pal_y = Mutated("keywinpal") ? 0 : 20;
#else
    const int pal_y = 0;
#endif
    const int top = 210 + (lang > 0 ? -16 : 0) + pal_y;
    const int cells_top = top + 56;
    const int cells_bottom = top + 136;
    const int first_row = std::max(0, pick.cursor / 5 - 1);
    // coop-keylook (Jep: a duplicated menu must look like the original, drawn by the game's own code): the window was drawn here by
    // hand (no fade in, the hand jumping to the cell without its wobble, the rows jumping, no scroll bar, nothing dimmed behind). Now
    // the game's EventItemSelectDraw draws it with this player's own window state (EventItemDrawAs, menu_save.cpp). The pictures and
    // the item's message window stay this player's own. DC_COOP_MUTATE=keylook (twin): the hand-made window, as before.
    const bool retail_draw = !Mutated("keylook") && !Mutated("keywintext");

    if (!retail_draw) {
    setbilinear(0);

    // The cells, two rows in view.
    for (int row = 0; row < 2; row++) {
        for (int col = 0; col < 5; col++) {
            DrawMenu2DSprite(board, CRect_i_(left + 28 + col * 0x2A, cells_top + row * 0x28 + 1, 0x28, 0x28), CRect_i_(0x116, 0, 0x28, 0x28),
                             alpha);
        }
    }

    // Their items, with the game's drop shadow.
    for (int i = first_row * 5; i < pick.count && i < (first_row + 2) * 5; i++) {
        COM_ITEM_INFO *info = GetCommonItemInfo(pick.items[i].item);

        if (info == nullptr || info->icon_index < 0) {
            continue;
        }

        const int      x = left + 32 + (i % 5) * 0x2A;
        const int      y = cells_top + (i / 5 - first_row) * 0x28 + 4;
        const CRect_i_ source((info->icon_index % 8) * 32, (info->icon_index / 8) * 32, 32, 32);

        set2DSprite(GetVif1Packet(), icons, CRect_i_(x + 2, y + 1, 32, 32), source, 0, 0, 0, alpha * 0x50 >> 7);
        DrawMenu2DSprite(icons, CRect_i_(x, y, 32, 32), source, alpha);
    }

    // The board round them.
    KeyWindowColumn(board, left + 0x1C, top, 0xD2, 0x1C, 0xD2, extra_height, alpha);
    KeyWindowColumn(board, left + 0x1C - edge, top, edge, 0x14, 6, extra_height, alpha);
    KeyWindowColumn(board, left + 8 - edge, top, 0x14, 0, 0x14, extra_height, alpha);
    KeyWindowColumn(board, left + 0xEE, top, edge, 0xEC, 6, extra_height, alpha);
    KeyWindowColumn(board, left + 0xEE + edge, top, 0x20, 0xF4, 0x20, extra_height, alpha);

    // The cursor's frame and the hand.
    const int cx = left + 6 + (pick.cursor % 5) * 0x2A;
    const int cy = top + 60 + (pick.cursor / 5 - first_row) * 0x28;

    if (stay != nullptr) {
        DrawMenuWaku((float) (cx + 0x10), (float) (cy - 9), 0x24, 0x24, 0, stay, alpha);
        DrawMenuObjectVibe(cx, cy, 1, 0x40);
    }
    } // (the hand-made window)

    const PickEntry &current = pick.items[std::max(0, std::min(pick.cursor, pick.count - 1))];

    if (Mutated("keywintext")) { // coop-usebands2's twin: our caption lines in the box, as before
        dc::text::caption::LineStyle style;

        style.status_font = true;
        style.edge_width = 1.5f;

        const float centre = left + 0x1C + 0xD2 / 2.0f;

        dc::text::caption::DrawLine("Use which item?", centre, (float) (cells_bottom + 14), 8.0f, 1.0f, 200.0f, style, 1.0f, 1.0f, nullptr);
        dc::text::caption::DrawLine(PickItemName(current.item) + (current.shared ? "  (shared)" : ""), centre, (float) (cells_bottom + 28), 8.0f, 1.0f,
                          200.0f, style, 1.0f, 1.0f, nullptr);
    } else {
        // coop-usebands2 (Jep, 2026-11-01: "return the item description box to the way the decomp shows it"): the item under the
        // cursor's own message (500 + its number, in eventmnu2.pak's eventuse.bin) in the box, as EventItemSelectDraw draws it.
        // Draw state on the picker owner's copy: a window of its own, set up as InitMenuMesSet(MENU_MES_SET_EVENT_ITEM) sets the
        // game's CommonMenuMes2 for its window (the game's own windows are left as they are); laid out when the item changes.
        struct Box {
            ClsMes                    mes;
            int                       made = -1;
            alignas(64) unsigned char tex[0x100] = {};
        };
        COOP_LOCAL_FN(own) static Box  boxes[kMaxPlayers];
        Box        &box = boxes[player - 1];
        const int   message = current.item > 0 ? current.item + 500 : 0;
        short      *messages = KeyWindowMessages();
        DrawRng     rng; // coop-drawrng: the draw stream

        if (messages != nullptr && box.made != message) {
            ClsMes &mes = box.mes;

            mes = ClsMes();
            mes.tex_buff = box.tex;
            // (ResetMenuMes)
            mes.text_columns = MES_WIN_COLUMNS;
            mes.text_rows = 10;
            mes.fade = 0.0f;
            mes.fade_in = true;
            mes.text_rate = mes.text_rate_set;
            mes.InitMesWinTbl();
            mes.clut_now = mes.clut_default;
            mes.edge_alpha = 0x80;
            for (int i = 0; i < 10; i++) {
                mes.mes_no[i] = -1;
                mes.line_pos[i].x = -1;
                mes.line_pos[i].y = -1;
            }
            mes.value_show = true;
            mes.space_width = -1;
            mes.space_area = -1;
            mes.cursor_row = -1;
            // (InitMenuMesSet)
            mes.tex_block = 0x1A;
            mes.SetBuff(messages);
            mes.SetBuff_system(SystemMes);
            if (lang == LANG_JAPANESE) {
                mes.columns = 15;
                mes.rows = 3;
                mes.char_width = 0x10;
                mes.char_height = 0x16;
            } else {
                mes.rows = 4;
                mes.char_width = 11;
                mes.char_height = 0x14;
                mes.narrow_gaiji_set = 2;
            }
            mes.stay_frame = false;
            mes.auto_pos = MES_POS_NONE;
            mes.style = MES_EDGE_NONE;
            // (its MENU_MES_SET_EVENT_ITEM case)
            mes.Preset(MES_PRESET_SYSTEM);
            mes.centre_rows = true;
            mes.columns = 0x19;
            mes.rows = 4;
            mes.mes_made = -1;
            mes.MakeMesWin(message);
            box.made = message;
        }

#ifdef PAL
        static const signed char kMessageX[7] = {0, -4, -4, -9, -4, -7, -6};
#else
        static const signed char kMessageX[7] = {0, -4, -4, -4, -4, -4, -4};
#endif
        if (retail_draw) {
            // The items it lists, in the picker's order, a pack of whole rows of five (two at least, the board's view).
            // (coop-six6: per player 1-6: [2] here was written past by player 3's picker, on its own copy alone: a desync)
            COOP_LOCAL_FN(own) static dc::game::EventItemDraw draws[kMaxPlayers];
            COOP_LOCAL_FN(own) static ITEM_PACK               packs[kMaxPlayers];
            ITEM_PACK                     &pack = packs[player - 1];
            dc::game::EventItemDraw       &draw = draws[player - 1];

            pack = ITEM_PACK{};
            pack.num = (s8) std::max(10, (pick.count + 4) / 5 * 5);
            for (int i = 0; i < 103; i++) {
                pack.item[i] = i < pick.count ? pick.items[i].item : -1;
            }
            if (g_key_window_fresh[player - 1]) {
                g_key_window_fresh[player - 1] = false;
                dc::game::EventItemDrawStart(draw, (float) left, (float) top, &pack, pick.count, pick.cursor);
            }
            draw.pack = &pack;
            draw.board = board;
            draw.icons = icons;
            draw.block = kKeyWindowBlock;
            draw.mes = &box.mes;
            dc::game::EventItemDrawAs(draw, pick.cursor);
        } else if (box.made >= 0) {
            box.mes.edge_alpha = alpha;
            DrawMenuClsMes(&box.mes, 20 + left + kMessageX[std::clamp(lang, 0, 6)], 146 + top);
        }
    }
    setbilinear(1);

    // With DC_COOP_DEBUG, once a second while open: where it is (640x480), for the test's frame check.
    COOP_LOCAL_FN(log) static std::array<int, 2> ticks{};
    // (coop-warmreset, WS7: put back at each warm-pair job as a fresh copy has it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(ticks, (std::array<int, 2>{}));

    if (CoopDebug() && ++ticks[player - 1] % 60 == 1) {
        std::fprintf(stderr, "coop: player %d's key picker window drawn on this copy: board at (%d %d) 278x%d, %d items, cursor %d\n", player, left, top,
                     0x94 + extra_height + 0x32 + 0x1E, pick.count, pick.cursor);
    }

    return true;
}
