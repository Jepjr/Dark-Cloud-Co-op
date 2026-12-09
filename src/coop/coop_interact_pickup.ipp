// coop_interact.cpp's part: pickups, Interact and the pickers. Included by coop_interact.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-stealback: per player (index = player number - 1) and floor item, retail's pickup_blocked for that player: 3 once its
// "can't carry" is said, 0 again 8.5 away (CRandomItem::CheckPosition keeps player 1's in the item; the others' are here).
// A global, so the snapshot's state set carries it to a joiner.
int g_full_said[kMaxPlayers][32] = {};
COOP_LOCAL(g_full_said, "this copy's log lines");

// Gold and items on the floor come to the partner as they come to the player
// (CRandomItem::CheckPosition, which only measures from the player): within 5 units, gold is taken
// into the shared purse, an item raises its pickup event, which the player's next tick shows as it
// shows its own. An item she has no room for stays where it is, with retail's "can't carry" on her screen once
// (coop-stealback; before, none: retail's checkErr is player 1's alone). Reads only the floor and party, so linked copies agree.
void PickUp() {
    if (Mutated("pickup")) {
        return;
    }

    CRandomItem *items = RandomItem;
    int          gold = 0;

    if (items == nullptr) {
        return;
    }

    const coop::PlayerNum picker = coop::BodyPlayerNo(); // coop-six (G1): the body in scope's player (ActorNumber(1), 2, for the partner body)
    const int me = picker.slot();

    // Test hook (DC_COOP_DROP=<player>): once, 50 gold and a peridot fall at that player's feet, out of
    // player 1's reach, so only that player can take them. It waits for that player's own body step: since the one body
    // step, the first body to run PickUp is player 2's, whoever the row is about. (Twin: DC_COOP_MUTATE=drop_first_body.)
    static const int drop = TestEnvInt("DC_COOP_DROP", 0);
    COOP_LOCAL_FN(test) static bool      dropped = false;

    // (coop-six: not before a state file is put back, which takes the floor's items back to its own)
    if (drop != 0 && !dropped && (coop::PlayerFromWire(drop) == picker || Mutated("drop_first_body")) && !NetplayStateLoadPending()) {
        sceVu0FVECTOR at;

        dropped = true;
        sceVu0CopyVector(at, CurBody().pos);
        items->Set(at, 100, 50, -1);
        at[2] += 2.0f;
        items->Set(at, 101, -1, ITEM_ATTACH_PERIDOT);
        std::printf("coop-debug: dropped 50 gold and item %d at player %d's feet, player 1 %.0f away\n", ITEM_ATTACH_PERIDOT, picker.n(),
                    DistVector(CurBody().pos, CharaMain.pos));
    }


    for (int i = 0; i < 32; i++) {
        if (items->id[i] == -1 || items->state[i] != RandomItemState::WAITING) {
            g_full_said[me][i] = 0;
            continue;
        }

        const float dist = DistVector(items->position[i], CurBody().pos);

        // coop-stealback: her own refusal state for the item, as retail's CheckPosition keeps the player's (pickup_blocked):
        // cleared once she is 8.5 away, and while set the item is not hers to take. The twin keeps the old gate (his).
        if (g_full_said[me][i] > 0 && dist >= 8.5f) {
            g_full_said[me][i] = 0;
        }
        if (g_full_said[me][i] != 0 || dist > 5.0f) {
            continue;
        }

        if (items->amount[i] == -1 && items->item_no[i] != -1) {
            // coop-stealback: no room for it (her bag, or the party's pack for what is not hers to keep): retail's refusal
            // for the picker (CheckPosition's pickup_blocked, then DunMoveChara's checkErr: "can't carry" 0x48 for 0x78 ticks),
            // once, on her screen, until she walks off.
            if (const int refused = PartnerCheckItemGet(picker, items->item_no[i]); refused != 0) {
                // (one slot: another player's message up for a key keeps it; hers comes once that is gone)
                if (const int held = SystemMesFor(); SystemMesInputKey != 0 && held != 0 && coop::PlayerFromWire(held) != picker) {
                    continue;
                }
                g_full_said[me][i] = 3;
                {
                    MessageBy by(picker);
                    ClearSystemMes();
                    SetSystemMes(0x48, 0x78, MES_POS_BOTTOM, 0, nullptr, nullptr);
                }
                DngMessMan.hide_timer = 0x78;
                std::printf("coop-pickup: player %d has no room for item %d (refusal %d): its message on tick %lld\n", picker.n(),
                            items->item_no[i], refused, (long long) NetplayLinkTick());
                continue;
            }

            // coop-inventory: a bag item goes straight into P2's own bag, with its message; a full bag
            // leaves it lying. Story items and attachments still go to the party as below.
            if (PartnerKeeps(picker, items->item_no[i])) {
                if (PartnerGetItem(picker, items->item_no[i], -1, true)) {
                    items->id[i] = -1;
                    std::printf("coop: player %d picks up item %d into their own bag\n", picker.n(), items->item_no[i]);
                }

                continue;
            }

            if (((CDngStatusData *) UserStatus)->CheckItemGet(items->item_no[i]) == 0) {
                items->id[i] = -1;
                std::printf("coop: partner picks up item %d\n", items->item_no[i]);

                // coop-p2keys: a gate key she picks up goes into the party's pack with its message and sound,
                // not by the player's tick, which plays Toan's "got the key" presentation and holds both players
                // until player 1's Cross (BtGetGateKey_Loop): her pickup must not stop him.
                // DC_COOP_MUTATE=keyscene (x-dungeon-p2 keydoor's twin) raises the pickup event as before.
                if (GateKey(items->item_no[i]) && !Mutated("keyscene")) {
                    MessageBy by(picker);
                    ((CDngStatusData *) UserStatus)->GetItem(items->item_no[i], 0);

                    // coop-p2hurt: with her own presentation, its message comes as she holds the key up.
                    if (!StartKeyPresentation(items->item_no[i])) {
                        ItemGetMes(items->item_no[i], -1, 0x96, 0);
                        DngMessMan.hide_timer = 0x96;
                    }

                    SndSePlay(SE_GATE_KEY_GET, -1, 0);
                    std::printf("coop: partner's gate key %d into the party's pack, no presentation\n", items->item_no[i]);
                } else if (!PickerGetsDrop(picker, items->item_no[i])) {
                    items->pickup_event[i] = items->item_no[i];
                    PartnerPickupRaised(items->item_no[i], picker); // coop-itemprompt: its message, shown by his tick, is its picker's
                }
            }

            continue;
        }

        items->state[i] = RandomItemState::TAKEN;

        if (items->item_no[i] == -1) {
            SndSePlay(SE_ITEM_GET, -1, 0);
        }

        gold += items->amount[i];
        items->position[i][1] += 5.0f;
        HitValueEntry(NowHitValue, items->position[i], items->amount[i], HIT_VALUE_GOLD, NULL);
        items->position[i][1] -= 5.0f;
        std::printf("coop: player %d picks up %d gold\n", picker.n(), items->amount[i]);
    }

    if (gold > 0) {
        PartnerGold(picker, gold); // coop-inventory: the picker's own purse, or the party's
    }
}

// coop-stealback (Jep's rc1 playtest, owed from coop-pickup): an item she steals off a monster (her hit with a steal weapon:
// StealSet, aux_state 2) flies home to her, but retail takes an arrived steal only in player 1's play step while he is up
// (DunMoveChara: CheckLife, then StealItem.checkEvent and BtGetAttach_Init), so her item and its "acquired" waited for his
// knock-down, chest or script to end. Hers is taken here, on her own step while she is up (the partner's step calls this
// beside PickUp, as retail's play step does for him): a bag item into her bag with its message (PartnerGetItem), anything
// else (an attachment, a story item, her bag full) as her pickup gets it (PickerGetsDrop: retail's BtGetAttach_Init for her).
// Every copy alike (the steal slots are in the checksum). PickerGetsDrop refusing (another player's message waits for a key)
// hands the slot to player 1's tick as before (aux_state 3, CStealItem::checkEvent).
void PartnerStealArrives() {
    // coop-six6: the body in scope's own steal codes (coop-sixlintdown: one encoding for every body, the partner's too)
    const int slot = CurSlot();
    const coop::PlayerNum who = coop::BodyPlayerNo();

    for (int i = 0; i < STEAL_ITEM_MAX; i++) {
        if (StealItem.state[i] != StealItemState::Arrived || StealItem.aux_state[i] != StealCodeFlying(slot)) {
            continue;
        }

        const int item = StealItem.item[i];

        if (PartnerGetItem(who, item, -1, true)) {
            std::printf("coop-steal: player %d's stolen item %d into her bag on her own tick %lld (player %d's bag)\n", who.n(), item, (long long) NetplayLinkTick(),
                        BodyBagOwner());
        } else if (!PickerGetsDrop(who, item)) {
            StealItem.aux_state[i] = StealCodeHanded(slot);
            std::printf("coop-steal: player %d's stolen item %d handed to player 1's tick\n", who.n(), item);
            continue;
        }

        StealItem.state[i] = StealItemState::None;
        StealItem.aux_state[i] = -1;
    }
}

// Cross where the player's Cross would act does what the player's does (DunMoveChara's GAME_TASK_PLAY
// branch), from where the partner stands: an event slot's script (doors, gates, a member's door), else
// the map event in reach: a chest opens (small, large or trapped, into the shared inventory), a mimic
// wakes, an Atla is taken (by any member, TakeAtla). The task starts on the next tick, as the player's
// does; the sequences that follow are retail's and show the player. False when nothing was in reach.
// coop-six (G1): whose Cross Interact answers: the body in scope's player (player 2 for the partner body, as its literal 2 was).
// DC_COOP_MUTATE=interact_p2 (test_six's twin): player 2's whatever body presses, as before.
static int InteractPlayer() {
    return Mutated("interact_p2") ? 2 : coop::BodyPlayerNo().n();
}

bool Interact() {
    // coop-opt7 step 3: nothing new while her own presentation runs (the walk holds her; a test's direct call too)
    if (PresentKindOf(InteractPlayer()) != kPresentNone) {
        return false;
    }
    if (CoopDebug()) {
        float nearest = 1.0e9f;

        for (int i = 0; i < 48; i++) {
            if (NowDngMap->events[i].kind != DNG_EVENT_NONE) {
                nearest = std::min(nearest, DistVector(NowDngMap->events[i].pos, CurBody().pos));
            }
        }

        std::printf("coop-debug: partner Cross at (%.0f %.0f %.0f): task %d can_act %d locked %d, nearest event %.1f\n",
                    CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], gameTask, BtActStatus.can_act,
                    BtActStatus.movement_locked, nearest);
    }

    // coop-chestbeside (Jep's 2026-10-28 playtest: "Xiao can't open a chest while toan is grabbing an atla"): his chest, Atla,
    // gate key and attachment presentations are his alone (she walks through them, PartnerPlaysThrough), so beside them her
    // Cross does what needs no game task: a plain chest (OpenBox) or an Atla (TakeAtla), each her own presentation. A script,
    // a prompt or anything that would start a task still waits for play. His can_act and movement lock are his presentation's,
    // not hers. DC_COOP_MUTATE=chestbeside (twin): nothing until play, as before.
    const bool beside = gameTask != GAME_TASK_PLAY && PartnerPlaysThrough(gameTask) && !Mutated("chestbeside");

    if (!beside && (gameTask != GAME_TASK_PLAY || HisActionHolds(2))) { // coop-revivecross: his down is his body's
        return false;
    }

    // coop-revivecross: a player lying down nearer than this target is what her Cross acts on (coop_combat's Cross order asks
    // ReviveOffered first; a test's direct call lands here)
    if (ReviveOfferedAny(2) != 0) {
        return false;
    }

    CDungeonEventData *state = beside ? nullptr : NowEventMan->SearchDataSlotPos2(CurBody().pos);

    // coop-party: an ally spot (event chr<N>_..., e.g. chr1_3 is Xiao's) for the partner's own member.
    // Its script reads the player's member (_GET_NOW_USER_ID) and quietly does nothing for anyone else,
    // so the partner's Cross asks the player to swap instead: yes, and the player is that member and can
    // use the spot.
    // coop-xiaogap (Jep's rc1 playtest, 11-13): a character spot (Xiao's gap, a member's switch, Osmond's spot) runs its own script
    // beside the game as her (CharaSpotStart): retail's check, its message or its jump, all hers. (Before: the two rules below asked
    // the player to swap whenever she was the spot's member, and anyone else ran its script as the game's task, read as player 1.)
    // DC_COOP_MUTATE=spot_old (twin): the old routing.
    if (state != nullptr && CharaSpotStart(InteractPlayer(), state, CurBody().loaded_chara)) {
        return true;
    }

    if (state != nullptr && state->event->name[0] == 'c' && state->event->name[1] == 'h' && state->event->name[2] == 'r' &&
        state->event->name[3] >= '0' && state->event->name[3] <= '5' && state->event->name[4] == '_') {
        int member = state->event->name[3] - '0';

        if (member == CurBody().loaded_chara && member != UserStatus->cur_chara && MemberAvailable(UserStatus, member)) {
            AskSwap(1, UserStatus->cur_chara, member);
            std::printf("coop: partner found %d's spot %s; asking the player to swap\n", member, state->event->name);
            return true;
        }
    }

    // coop-party: a member's event (chara_no set: the help only that member gives, its script run with
    // the player as the actor) for the partner's own member: as at an ally spot, the player is asked to
    // swap instead, and uses it as that member.
    if (state != nullptr && state->event->chara_no >= 0 && state->event->chara_no < 6) {
        int member = state->event->chara_no;

        if (member == CurBody().loaded_chara && member != UserStatus->cur_chara && MemberAvailable(UserStatus, member)) {
            AskSwap(1, UserStatus->cur_chara, member);
            std::printf("coop: partner at %d's event %s; asking the player to swap\n", member, state->event->name);
            return true;
        }
    }

    if (state != nullptr && state->event->script_no != -1 && state->event->fade == 0 &&
        !(state->event->chara_no != -1 && state->chara_done == CurBody().loaded_chara)) {
        // coop-p2prompt: the exit gate asks her on her own screen first, and a slot whose Cross only shows a message (the
        // gate's lock: "It's locked") shows it on her screen; neither starts the game-wide script (coop_useprompt.cpp).
        if (CoopWorldsFloorGate(state->event->name, state->event->script_no) && OpenGatePrompt(InteractPlayer(), state)) { // coop-bossexit
            return true;
        }

        if (state->event->chara_no == -1 && CrossMessagePrompt(InteractPlayer(), state->event->script_no)) {
            return true;
        }

        // coop-choosing: a floor's back-half door: its question beside the game, on her screen only (UraDoorStart).
        if (UraDoorStart(InteractPlayer(), state)) {
            return true;
        }

        BtEventInfo.script_no = state->event->script_no;
        BtEventInfo.ext_memory = state->event->ext_mem;
        BtEventInfo.event_marker = true;
        sceVu0CopyVector(BtEventInfo.position, state->pos);
        sceVu0CopyVector(BtEventInfo.direction, state->dir);

        if (state->event->chara_no != -1) {
            if (CurBody().loaded_chara == state->event->chara_no) {
                state->chara_done = CurBody().loaded_chara;
            }

            BtEventInfo.chara_help = true;
            BtEventInfo.action_mode = 0;
        } else {
            BtEventInfo.action_mode = 1;
        }

        gameTask = GAME_TASK_SCRIPT_START;
        g_her_script_start = true; // coop-skeldoor: hers, not his (HisCrossBeside)
        g_script_starter = InteractPlayer(); // coop-samevote (ScriptStarter)
        std::printf("coop: partner starts event script %d\n", (int) BtEventInfo.script_no);
        return true;
    }

    int active = NowDngMap->GetActiveIvent((CFrameVu1 *) CurBody().chara->frame);

    if (active == -1) {
        return false;
    }

    int entry_no = NowDngMap->events[active].index;

    switch (NowDngMap->events[active].kind) {
        case DNG_EVENT_TREASURE_BOX:
            // coop-party: the partner opens a chest itself (OpenBox); only a trapped one still runs its
            // script, as the player's does.
            if (!Mutated("chest") && (NowDngMap->boxes[entry_no].kind != TREASURE_BOX_LARGE || NowDngMap->boxes[entry_no].trap_no == 0)) {
                // coop-opt7 step 3: linked, her presentation is her copy's engine, the world half every copy's (else her old path)
                if (!PresentStartFor(InteractPlayer(), active)) {
                    OpenBox(active, entry_no, NowDngMap->boxes[entry_no].kind == TREASURE_BOX_LARGE);
                    std::printf("coop: box %d opened by player %d\n", entry_no, InteractPlayer()); // coop-six G1: whose Cross it was
                }
                return true;
            }

            if (beside) {
                return false; // coop-chestbeside: a trapped or locked one waits for play
            }

            // coop-p2prompt: a locked or trapped large chest (and the clown's) asks her in her own prompt, beside the game.
            if (!Mutated("chest") && OpenChestPrompt(InteractPlayer(), active, entry_no)) {
                return true;
            }

            iventActive = active;
            BtActStatus.motion_no = 0;

            if (NowDngMap->boxes[entry_no].kind == TREASURE_BOX_LARGE) {
                if (NowDngMap->boxes[entry_no].trap_no == 0) {
                    gameTask = GAME_TASK_BOX_BIG_INIT;
                    SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
                } else {
                    sceVu0FVECTOR box_dir = {0.0f, 0.0f, 0.0f, 1.0f};

                    sceVu0CopyVector(BtEventInfo.position, NowDngMap->events[active].pos);
                    sceVu0CopyVector(BtEventInfo.direction, box_dir);
                    BtEventInfo.ext_memory = false;
                    BtEventInfo.treasure_box = entry_no;
                    BtEventInfo.action_mode = 1;

                    if (NowDngMap->boxes[entry_no].trap_no == 5) {
                        NowDngMap->events[active].kind = DNG_EVENT_NONE;
                        BtEventInfo.script_no = 0x10;
                    } else {
                        BtEventInfo.script_no = 0xF;
                    }

                    coop::TrapOpenedByPartner(); // coop: combat (the trap goes off at P2)
                    gameTask = GAME_TASK_SCRIPT_START;
                    ResetMovePower();
                }
            } else {
                gameTask = GAME_TASK_BOX_SMALL_INIT;
                SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
            }

            std::printf("coop: partner opens box %d\n", entry_no);
            return true;
        case DNG_EVENT_ATRA:
            if (NowDngMap->atra[entry_no].used == 0) {
                return false;
            }

            // coop-p2atla: the partner takes an Atla itself, as any member (Jep 2026-10-25: "P2 can't open the
            // atla"; world state is shared). Retail's presentation poses the player and moves the camera to
            // it: with the partner as Toan after a swap it loaded Toan's Atla motions onto the player's other
            // member and crashed. DC_COOP_MUTATE=p2atla (Toan only, as before) and p2atlaswap (the partner as
            // Toan starts retail's presentation) are the twins.
            if (!(Mutated("p2atla") && CurBody().loaded_chara != CHARA_TOAN)) {
                if (!PresentStartFor(InteractPlayer(), active)) { // coop-opt7 step 3
                    TakeAtla(active, entry_no);
                }
                return true;
            }

            if (beside) {
                return false; // coop-chestbeside
            }

            iventActive = active;
            BtActStatus.motion_no = 0;

            if (CurBody().loaded_chara == CHARA_TOAN) {
                gameTask = GAME_TASK_ATRA_GET_INIT;
                SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
            } else {
                MessageBy by(InteractPlayer());
                NotGetAtraMes(CurBody().loaded_chara, 0x5A);
                DngMessMan.hide_timer = 0x5A;
            }

            return true;
        case DNG_EVENT_MIMIC: {
            int item_no = NowDngMap->boxes[entry_no].item_no;

            if (item_no >= 0 && item_no < 0x11) {
                NowMonstorUnit->monster[item_no].revealed = 1;
            }

            NowDngMap->boxes[entry_no].used = 0;
            NowDngMap->events[active].kind = DNG_EVENT_NONE;
            return true;
        }
        default:
            return false;
    }
}

// coop-p2keys: Square where the player's Square would use an item (DunMoveChara: an event slot whose hold is
// set, such as the gate's lock that wants the floor's key) does what the player's does, from where the partner
// stands: the slot's script starts in its item mode (action_mode 2). Its window offers the party's pack, where
// the keys and story items are for both players (PartnerKeeps never takes them), and her pad answers it
// (MenuNotePrompt). Jep: "P2 should be able to use keys too". False when no such slot is in reach.
// DC_COOP_MUTATE=keydoor (x-dungeon-p2 keydoor's twin): her Square ignores the slot, as before.
bool InteractItem() {
    if (gameTask != GAME_TASK_PLAY || HisActionHolds(2) || Mutated("keydoor")) { // coop-revivecross
        return false;
    }

    CDungeonEventData *state = NowEventMan->SearchDataSlotPos2(CurBody().pos);

    if (state == nullptr || state->event->script_no == -1 || state->hold == 0 || state->event->fade != 0 ||
        (state->event->chara_no != -1 && state->chara_done == CurBody().loaded_chara)) {
        return false;
    }

    BtEventInfo.script_no = state->event->script_no;
    BtEventInfo.ext_memory = state->event->ext_mem;
    BtEventInfo.event_marker = true;
    BtEventInfo.action_mode = 2;
    sceVu0CopyVector(BtEventInfo.position, state->pos);
    sceVu0CopyVector(BtEventInfo.direction, state->dir);
    gameTask = GAME_TASK_SCRIPT_START;
    std::printf("coop: partner uses an item at event %s (script %d)\n", state->event->name, (int) BtEventInfo.script_no);
    return true;
}

// coop-keypick (Jep, 2026-10-25: Toan's game must not pause and say "Xiao is choosing..." while she picks a key, and
// "the prompt should show both the keypicker and the regular items"): her Square at an event slot that wants an item
// (a gate's lock, or any slot whose hold is set) opens a picker of her own instead of the slot's Use Item window,
// which ran inside the slot's script as a game-wide task and stopped both linked copies while she chose. The picker
// lists, as one list, the party's shared keys and story items (from the party's pack, SharedItem, marked "shared")
// and then her own bag's items (PartnerPack: her bag with separate bags, else the party's pack). It steps on pad 2
// alone on both copies (so they agree, as the wheel does) and is drawn on her copy only; the task stays play and
// player 1 walks on.
// At a gate's lock her Cross on the floor's gate key does what the lock's script does (read from the retail runs:
// the window takes the key away, the lock's slot switches off, the gate's way out on), on both copies on one tick,
// with no script; any other item: "Nothing happens.", nothing taken. At any other slot her pick starts the slot's
// script in its item mode with her answer ready (KeyPickAnswer, where the script asks for the window): the window
// never opens, and an item the script takes comes out of the pack she picked it from (her bag for her own items).
// The script's lines after that still run as a game-wide task with her prompt (MenuNotePrompt), as her Cross on a
// door does. First to act wins: a lock no longer on (player 1's Square used the key first) or an item gone refuses
// her pick with a line.
// DC_COOP_MUTATE=keypause: her Square runs the slot's script and its window, as on coop-p2keys (twin).
// DC_COOP_MUTATE=keyshared: the picker lists only the party's pack, as the window did (twin: her bag's items missing).
// DC_COOP_KEYDOOR=script (test hook): a gate's lock is treated as any other slot (her pick answers its script).
namespace {

// coop-six6: whose picker or door run a line names, every player by number (coop-seat3r2: player 2's too, read alike at any --seat);
// players 3-6's pickers and key doors run as hers.
const char *PickerName(int player) {
    static const char *const kNames[] = {"player 1's", "player 2's", "player 3's", "player 4's", "player 5's", "player 6's"};
    return player >= 1 && player <= kMaxPlayers ? kNames[player - 1] : "a player's";
}

const char *PickerWho(int player) {
    static const char *const kNames[] = {"player 1", "player 2", "player 3", "player 4", "player 5", "player 6"};
    return player >= 1 && player <= kMaxPlayers ? kNames[player - 1] : "a player"; // (coop-seat3r2: player 2 by number too)
}

struct PickEntry {
    std::int16_t item;
    bool         shared; // from the party's pack (a key or story item), else from her own items
};

struct KeyPick {
    bool           open = false;
    int            slot = -1;       // the slot's event slot
    CDungeonEvent *event = nullptr; // its event, so a new floor closes the picker
    bool           gate = false;    // a gate's lock: the key opens it here, no script
    PickEntry      items[24] = {};
    int            count = 0;
    int            cursor = 0;
    std::uint16_t  held = 0;
    char           note[64] = {};   // the last line, on her copy
    int            note_ticks = 0;
    int            answer = -1;     // her pick, waiting for the slot's script to ask (KeyPickAnswer)
    bool           answer_shared = false;
    bool           town = false;    // coop-doorprompt: at Norune's cave door, no event slot
    bool           town_closed = false; // coop-doorprompt: and closed this tick (its Cross is the picker's, not a door's)
    std::uint16_t  held_after = 0;  // coop-p2actions: what its user held as it closed, kept from the game until let go
    bool           apart = false;       // coop-doorfix: opened apart (a split or a merge since closes it)
};

int g_cave_key_user = 0; // coop-doorprompt: the player whose pick of the cave key the town has not taken yet
COOP_SHARED(g_cave_key_user);

// One picker for each player (coop-keypick, Jep: "just like Xiao's game shouldn't pause when p1 is interacting with an
// item"): player 1's opens from DunMoveChara's Square at a slot that wants an item, steps on pad 1 in MenuTick, and
// while open MenuFilterPort keeps his pad from the game (Toan stands). g_who names the one a call is about.
KeyPick g_picks[kMaxPlayers]; // coop-six: by player number - 1
// (R2 5d, Jep 11-28: an address is no meaning the copies share): its event by its script, as DoorSum's.
std::uint32_t PickSum(int k) {
    state::Fnv sum;
    KeyPick    p = g_picks[k];

    sum.Add(p.event != nullptr ? p.event->script_no : -1);
    p.event = nullptr;
    __builtin_clear_padding(&p); // (v04-carrylint: padding is no value)
    sum.Bytes(&p, sizeof p);
    return sum.value;
}
COOP_SHARED_SUM(g_picks, PickSum, COOP_IMAGE_ONLY, "KeyPickResetForSession makes every player's KeyPick{}");
int     g_who = 2;
// R2 5d (Jep 11-28): the door and picker helpers' user (a call's selector: each run, pick and answer sets it before its steps, as
// coop_useprompt's g_who; its value between calls history, set on one copy alone apart). Carried, summed as nothing.
COOP_SHARED_UNSUMMED(g_who, COOP_IMAGE_ONLY, "a call's selector the step reads: each run, pick and answer sets it before its steps; between calls it is history");

KeyPick &Cur() {
    return g_picks[g_who - 1];
}

void PickNote(const char *text) {
    std::snprintf(Cur().note, sizeof Cur().note, "%s", text);
    Cur().note_ticks = 150;
    std::printf("coop: %s key picker: %s\n", PickerName(g_who), text);
}

std::string PickItemName(int item) {
    return item > 0 ? dc::battlemenu::detail::DecodeItemNamePort(item, "?") : std::string("-");
}

void ClosePick() {
    Cur().open = false;
    Cur().town_closed = Cur().town;
    Cur().town = false;
    Cur().slot = -1;
    Cur().event = nullptr;
}

void AddPick(int item, bool shared) {
    for (int k = 0; k < Cur().count; k++) {
        if (Cur().items[k].item == item && Cur().items[k].shared == shared) {
            return;
        }
    }

    if (Cur().count < 24) {
        Cur().items[Cur().count++] = PickEntry{(std::int16_t) item, shared};
    }
}

// Player 1's items are the party's pack; hers are her own bag, the shared ones the party's. coop-keyring: the shared ones
// come from the party's ring wherever this copy keeps it (her copy apart plays her as the game's player 1, with her bag
// in the game's pack and the ring beside it). DC_COOP_MUTATE=ringpick (twin): the game's pack, as before.
ITEM_PACK &PickPack(bool shared) {
    if (shared && !Mutated("ringpick")) {
        return SharedRing();
    }

    return shared ? UserStatus->item_pack : PartnerPack(g_who); // (R3 S4: the user's own, player 1's the party's)
}

// One of item out of pack, as the window's vanish takes it (the slot set to 0). False when none is left. coop-keyfloor:
// a floor key only from a slot tagged for this floor (KeyFitsHere).
bool TakeOne(ITEM_PACK &pack, int item) {
    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] == item && KeyFitsHere(pack, i)) {
            pack.item[i] = 0;
            return true;
        }
    }

    return false;
}

bool Holds(const ITEM_PACK &pack, int item) {
    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] == item && KeyFitsHere(pack, i)) {
            return true;
        }
    }

    return false;
}

// coop-keyfloor: pack holds item only as keys found on other floors: true, with the line (and the first one's floor).
bool OtherFloorsOnly(const ITEM_PACK &pack, int item) {
    int map = -1;
    int floor = -1;

    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] != item) {
            continue;
        }

        if (KeyFitsHere(pack, i)) {
            return false;
        }

        if (map < 0) {
            KeyFloorOf(pack, i, &map, &floor);
        }
    }

    if (map < 0) {
        return false;
    }

    std::printf("coop: %s key %d is from map %d floor %d, not this floor (map %d floor %d): refused\n", PickerName(g_who),
                item, map, floor, selectMapNo, UserStatus != nullptr ? (int) UserStatus->cur_floor : -1);
    PickNote("That key is from another floor.");
    return true;
}

// The lock's result, as its script gives it: the key out of the pack, the lock off, the way out with the lock's
// number on.
bool UseGateKey(const PickEntry &entry) {
    CDungeonEventData &lock = NowEventMan->event[Cur().slot];

    if (gameTask != GAME_TASK_PLAY || lock.event != Cur().event || !lock.enabled || lock.switch_on == 0) {
        PickNote("The lock is already open.");
        return false;
    }

    if (!TakeOne(PickPack(entry.shared), entry.item)) {
        PickNote("The key is gone.");
        return false;
    }

    const char *suffix = std::strchr(lock.event->name, '_');
    int         way_out = -1;

    for (int i = 0; suffix != nullptr && i < 96; i++) {
        CDungeonEventData &data = NowEventMan->event[i];
        const char        *own = data.event != nullptr ? std::strchr(data.event->name, '_') : nullptr;

        if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, "out", 3) == 0 && own != nullptr &&
            std::strcmp(own, suffix) == 0) {
            way_out = i;
            break;
        }
    }

    lock.Stop();

    if (way_out >= 0) {
        NowEventMan->event[way_out].Start();
    }

    SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
    std::printf("coop: %s uses key %d at event %s, way out %s, the game plays on (task %d)\n", PickerWho(g_who),
                entry.item, lock.event->name,
                way_out >= 0 ? NowEventMan->event[way_out].event->name : "none", (int) gameTask);
    PickNote("The gate opens.");
    return true;
}

int  ScriptWantedItem(int script_no); // (below)
bool g_item_scene_go = false;        // pt1111c: StartPickedItemScene's own start (every player said yes)
COOP_LOCAL(g_item_scene_go, "a call's: true only inside StartPickedItemScene");

// Any other slot: its script in item mode, as InteractItem starts it, with her pick as the window's answer.
bool StartWithAnswer(const PickEntry &entry) {
    CDungeonEventData &state = NowEventMan->event[Cur().slot];

    if (gameTask != GAME_TASK_PLAY || state.event != Cur().event || !state.enabled || state.hold == 0) {
        PickNote("Nothing to use it on now.");
        return false;
    }

    if (!Holds(PickPack(entry.shared), entry.item)) {
        PickNote("The item is gone.");
        return false;
    }
    // coop-six6 (six-players.md D7, D8): the slot's script runs as the game's one task (every player in the zone held, its later questions
    // on player 1's pad: MenuNotePrompt's is player 2's alone; player 1 is the story owner). A player 3-6's pick is asked of every other
    // linked player first (the ready check: CoopWorldsPickScriptAsk), the item kept; every yes starts it (StartPickedItemScene).
    // DC_COOP_MUTATE=pickscript_refused (twin): refused, as before.
    if (g_who >= 3 && !g_item_scene_go) {
        if (Mutated("pickscript_refused")) {
            PickNote("Not now.");
            std::printf("coop: %s pick %d at event %s refused: its script would run as the game's task\n", PickerName(g_who), entry.item, state.event->name);
            return false;
        }
        if (CoopWorldsPickScriptAsk(g_who, Cur().slot, entry.item, entry.shared)) {
            std::printf("coop: %s pick %d at event %s waits for every player's yes\n", PickerName(g_who), entry.item, state.event->name);
            return true;
        }
    }

    Cur().answer = entry.item;
    Cur().answer_shared = entry.shared;
    BtEventInfo.script_no = state.event->script_no;
    BtEventInfo.ext_memory = state.event->ext_mem;
    BtEventInfo.event_marker = true;
    BtEventInfo.action_mode = 2;
    sceVu0CopyVector(BtEventInfo.position, state.pos);
    sceVu0CopyVector(BtEventInfo.direction, state.dir);
    gameTask = GAME_TASK_SCRIPT_START;
    MenuNotePrompt(g_who == 2);
    std::printf("coop: %s key picker answers event %s (script %d) with item %d from %s\n", PickerName(g_who),
                state.event->name, (int) BtEventInfo.script_no, entry.item, entry.shared ? "the party's pack" : "her own items");
    return true;
}
