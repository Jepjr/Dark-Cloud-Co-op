// coop_interact.cpp's part: the back half (ura), character spots, the bone door. Included by coop_interact.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// From RingLostGateKey, on every copy alike (a floor's start or a leave for town): says, the copy of its group that says which floor
// keys go. DC_COOP_MUTATE=ura_session (twin): every unlock kept for the session, as before.
void UraVisitEnds(bool says) {
    const int  dungeon = selectMapNo;
    const int  floor = mode == 3 /* GAME_MODE_DUNGEON */ && UserStatus != nullptr ? (int) UserStatus->cur_floor : -1;
    const bool here = UraSlotIn(dungeon, floor) && g_ura_open.script[dungeon][floor] != 0;

    g_ura_open.word_due = here && !NetplayNoLockstep() ? 1 : 0;
    for (int d = 0; says && d < 8; d++) {
        for (int f = 0; f < 128; f++) {
            if (g_ura_open.script[d][f] == 0) {
                continue;
            }
            const bool on_it = d == dungeon && f == floor;
            const bool kept = CoopWorldsOthersOnFloor(d, f) || Mutated("ura_session");

            if (kept && !on_it) {
                continue;
            }
            NetCommand word;

            word.kind = kCmdUraGone;
            word.a = kept ? 1 : 0;
            word.b = (std::uint16_t) (d << 8 | f);
            word.c = (std::uint32_t) (std::uint16_t) g_ura_open.script[d][f];
            std::fprintf(stderr, "coop: back half: this copy says dungeon %d floor %d's unlock %s\n", d, f,
                         kept ? "stays: a player is on it" : "goes: nobody is on it any more");
            NetplayQueueCommand(word);
        }
    }
}

// coop-xiaogap: a slot named chr<N>_ (a party member's spot: see SpotRun's note).
bool CharaSpotSlot(const CDungeonEventData *state) {
    const char *name = state != nullptr && state->event != nullptr ? state->event->name : nullptr;

    return name != nullptr && name[0] == 'c' && name[1] == 'h' && name[2] == 'r' && name[3] >= '0' && name[3] <= '5' && name[4] == '_' &&
           state->event->script_no >= 0;
}

// coop-xiaogap (Jep 11-13, the gap gate): nobody jumps a Xiao gap before Xiao has truly joined the story: game flag 18, which the cat
// in Toan's house sets when given its fish (i01h01 event 11; its scene then adds Xiao to the party, _SSET_PARTY_NUM 2). The party's
// size is no test: co-op gives player 2 Xiao whatever the save (coop-p2skin). Before it, a player who is Xiao gets a plain note on
// their own screen at the gap and stays (retail could never be Xiao here; this also stops anyone going on past B8's gaps without
// going back to town). True when it refused. DC_COOP_MUTATE=gap_ungated (twin): no gate.
constexpr int kXiaoJoinedFlag = 18;

bool XiaoGapGated(const CDungeonEventData *state, int member, int player) {
    if (state == nullptr || state->event == nullptr || std::strncmp(state->event->name, "chr1_", 5) != 0 || member != 1 || SaveData == nullptr ||
        SaveData->GetGameFlag(kXiaoJoinedFlag) != 0 || Mutated("gap_ungated")) {
        return false;
    }
    CoopWorldsPlayerNote(player, "Xiao can't jump here until she has joined the party");
    std::fprintf(stderr, "coop: player %d's Cross at Xiao's gap %s refused: Xiao has not joined (game flag %d unset)\n", player, state->event->name, kXiaoJoinedFlag);
    std::fflush(stderr);
    return true;
}

// coop-v03pt2-g16 (#16, Jep 12-01 'start #16'; design G11-estimate16.md B): with the host's game.coop_member_spots_any on, a player who is
// not Xiao jumps Xiao's gap once Xiao has joined the story (game flag 18): the gap's own program runs as Xiao's (its _GET_NOW_USER_ID
// answers 1), Xiao's own jump plays on a Xiao stand-in in the user's place, the user's body hidden through it (every copy, from shared
// state: the option is the host's, the flag the game's). Before Xiao joins, or with the option off: retail's refusal, as before.
// DC_COOP_MUTATE=gap_standin_off (twin): never, retail's refusal.
static bool GapStandInApplies(const CDungeonEventData *state, int member) {
    return state != nullptr && state->event != nullptr && std::strncmp(state->event->name, "chr1_", 5) == 0 && member >= 0 && member != 1 &&
           MemberSpotsAny(1) && SaveData != nullptr && SaveData->GetGameFlag(kXiaoJoinedFlag) != 0 && !Mutated("gap_standin_off");
}

// Player's Cross at a character spot: its program beside the game, as its user (member); nobody else held or moved. True when it
// took the Cross (started, or the user's run already on).
// coop-six6: players 3-6 too (any body's, in its BodyScope: Interact's), as player 2's. DC_COOP_MUTATE=spot_p2_only (twin): players 1 and 2 alone.
bool CharaSpotStart(int player, CDungeonEventData *state, int member) {
    if (!CharaSpotSlot(state) || Mutated("spot_old") || !CoopPlainPlay() || NowEventMan == nullptr || DoorProg() == nullptr ||
        player < 1 || player > (Mutated("spot_p2_only") ? 2 : kMaxPlayers) || (state->event->chara_no != -1 && state->chara_done == member)) {
        return false;
    }
    if (g_doors[player - 1].on || UsePromptOpen(coop::PlayerFromWire(player))) {
        return true;
    }
    if (XiaoGapGated(state, member, player)) {
        return true;
    }

    DoorRun              &door = g_doors[player - 1];
    const RS_PROG_HEADER *prog = DoorProg();
    const bool            stand_in = GapStandInApplies(state, member); // coop-v03pt2-g16

    // A switch's Cross (a hit marker's help): retail marks it done for its own member (Cross again then does nothing for that member).
    if (state->event->chara_no != -1 && member == state->event->chara_no) {
        state->chara_done = member;
    }

    g_who = player;
    BodyScope user(PlayerSlot(player)); // (R3 lane D, Jep 11-28: the user's body through its run's first step, as the door's tick scopes it)
    DoorTables(std::min(EdEventScript.ext_func_num, kDoorExts));
    door = DoorRun{};
    if (Mutated("door_result_unset")) { // (twin: each copy's own value in the unset result, as the stack's garbage was)
        door.vm.result = coop::PlayerToWire(coop::LinkPlayer()) * 0x10001; // (the script reads its number)
    }
    door.on = true;
    door.spot = true;
    door.member = stand_in ? 1 : member; // (coop-v03pt2-g16: the gap's program asks for Xiao)
    door.stand_in = stand_in;
    door.user_member = member;
    door.help = true; // (a Cross: retail's chara_help)
    door.action = 1;
    door.slot = (int) (state - NowEventMan->event);
    door.event = state->event;
    door.item = -1;
    door.vm.ext_func(g_door_exts, kDoorExts);
    door.vm.stack = door.stack;
    door.vm.stack_num = kDoorStack;
    door.vm.stack_end = door.stack + kDoorStack;
    door.vm.call = door.call;
    door.vm.call_num = kDoorCalls;
    door.vm.call_end = door.call + kDoorCalls;
    door.vm.prog = const_cast<RS_PROG_HEADER *>(prog);
    door.vm.code = reinterpret_cast<char *>(door.vm.prog) + prog->code;
    std::fprintf(stderr, "coop: player %d's Cross at character spot %s (script %d) as member %d: its script beside the game (task %d)\n", player,
                 state->event->name, state->event->script_no, door.member, (int) gameTask);
    if (stand_in) {
        std::fprintf(stderr, "coop: player %d (member %d) jumps Xiao's gap %s as Xiao: a Xiao stand-in plays the jump, their body hidden till the landing\n",
                     player, member, state->event->name);
    }
    std::fflush(stderr);

    const char *why = nullptr;

    if (!StepDoor(door, &why)) {
        EndDoor(door, why);
    }
    return true;
}

// Player 1's Cross at a character spot (the game's script start, CoopWorldsGateVote's hook): the gap gate for him (XiaoGapGated), and
// (coop-xiaogap round 2, measured 11-13: retail's script task held player 2 still for all 180 ticks of his jump, then put her beside
// him) linked and together his spot's program runs beside the game as hers does (CharaSpotStart): his arc in the world on the shared
// tick, his refusal on his screen only, nobody held but him. DC_COOP_MUTATE=p1_jump_task (twin): his spot runs as retail's script
// task, as before.
bool CharaSpotHis(int script_no) {
    if (g_her_script_start || gameTask != GAME_TASK_SCRIPT_START || BtEventInfo.action_mode != 1 || NowEventMan == nullptr || UserStatus == nullptr) {
        return false;
    }

    CDungeonEventData *best = nullptr;
    float              best_d = 1e30f;

    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && data.event->script_no == script_no && data.event->chara_no == -1 && CharaSpotSlot(&data)) {
            const float dx = data.pos[0] - BtEventInfo.position[0];
            const float dz = data.pos[2] - BtEventInfo.position[2];

            if (dx * dx + dz * dz < best_d) {
                best_d = dx * dx + dz * dz;
                best = &data;
            }
        }
    }
    if (best == nullptr) {
        return false;
    }
    if (XiaoGapGated(best, UserStatus->cur_chara, 1)) {
        gameTask = GAME_TASK_PLAY;
        return true;
    }
    // coop-v03pt2-g16: a stand-in jump is never retail's script task (it would play Xiao's jump on his own member's body): beside the game
    // alone or apart too.
    if ((Mutated("p1_jump_task") || !CoopWorldsTogether() || !NetplayHasPlayer()) && !GapStandInApplies(best, UserStatus->cur_chara)) {
        return false; // (alone, or apart: retail's own script task holds nobody else)
    }
    gameTask = GAME_TASK_PLAY;
    if (!CharaSpotStart(1, best, UserStatus->cur_chara)) {
        gameTask = GAME_TASK_SCRIPT_START;
        return false;
    }
    return true;
}

// A back-half door's Cross: its run beside the game for its user, its question on that user's screen (see above). Linked and
// together only (apart or alone the copy's own game asks it, as retail). True when it took the use.
bool UraDoorStart(int player, CDungeonEventData *state) {
    if (state == nullptr || state->event == nullptr || std::strncmp(state->event->name, "ura", 3) != 0 || Mutated("ura_task") ||
        !CoopWorldsTogether() || !CoopPlainPlay() || NowEventMan == nullptr || DoorProg() == nullptr || UsePromptOpen(coop::PlayerFromWire(player)) ||
        g_doors[player - 1].on) {
        return false;
    }

    const int slot = (int) (state - NowEventMan->event);

    if (DoorOpening(slot)) {
        return false;
    }

    DoorRun              &door = g_doors[player - 1];
    const RS_PROG_HEADER *prog = DoorProg();

    g_who = player;
    BodyScope user(PlayerSlot(player)); // (R3 lane D, Jep 11-28: the user's body through its run's first step, as the door's tick scopes it)
    DoorTables(std::min(EdEventScript.ext_func_num, kDoorExts));
    door = DoorRun{};
    door.on = true;
    door.ura = true;
    door.action = 1;
    door.slot = slot;
    door.event = state->event;
    door.item = -1;
    door.vm.ext_func(g_door_exts, kDoorExts);
    door.vm.stack = door.stack;
    door.vm.stack_num = kDoorStack;
    door.vm.stack_end = door.stack + kDoorStack;
    door.vm.call = door.call;
    door.vm.call_num = kDoorCalls;
    door.vm.call_end = door.call + kDoorCalls;
    door.vm.prog = const_cast<RS_PROG_HEADER *>(prog);
    door.vm.code = reinterpret_cast<char *>(door.vm.prog) + prog->code;
    std::printf("coop: %s back-half door at event %s (script %d): its question beside the game (task %d)\n", PickerName(player),
                state->event->name, state->event->script_no, (int) gameTask);
    std::fflush(stdout);

    const char *why = nullptr;

    if (StepDoor(door, &why)) {
        state->Stop();
        door.held = true;
        return true;
    }
    EndDoor(door, why);
    return true;
}

// His Cross (the game's script start, CoopWorldsGateVote's hook): a back-half door near him.
bool UraDoorStartHis(int script_no) {
    if (g_her_script_start || gameTask != GAME_TASK_SCRIPT_START || BtEventInfo.action_mode != 1 || NowEventMan == nullptr) {
        return false;
    }

    CDungeonEventData *best = nullptr;
    float              best_d = 1e30f;

    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && data.event->script_no == script_no && std::strncmp(data.event->name, "ura", 3) == 0) {
            const float dx = data.pos[0] - BtEventInfo.position[0];
            const float dz = data.pos[2] - BtEventInfo.position[2];

            if (dx * dx + dz * dz < best_d) {
                best_d = dx * dx + dz * dz;
                best = &data;
            }
        }
    }
    if (best == nullptr) {
        return false;
    }

    gameTask = GAME_TASK_PLAY;
    if (!UraDoorStart(1, best)) {
        gameTask = GAME_TASK_SCRIPT_START;
        return false;
    }
    return true;
}

// On this copy alone (its user's, or one come along, apart now): the back-half door's script as the game's task, its question
// answered yes at once and never shown (the game's table's message and pad steps replaced till the question's helper closes it).
bool UraEnterAgain(int script_no, int slot) {
    if (NowEventMan == nullptr || slot < 0 || slot >= 96 || NowEventMan->event[slot].event == nullptr || EdEventScript.ext_func_table == nullptr) {
        return false;
    }

    CDungeonEventData &state = NowEventMan->event[slot];

    BtEventInfo.script_no = script_no;
    BtEventInfo.ext_memory = state.event->ext_mem;
    BtEventInfo.event_marker = true;
    BtEventInfo.action_mode = 1;
    BtEventInfo.chara_help = false;
    sceVu0CopyVector(BtEventInfo.position, state.pos);
    sceVu0CopyVector(BtEventInfo.direction, state.dir);

    if (g_ura_table == nullptr) {
        g_ura_table = EdEventScript.ext_func_table;
        for (std::size_t i = 0; i < std::size(kUraFaked); i++) {
            const int id = kUraFaked[i];

            g_ura_saved[i] = g_ura_table[id];
            g_ura_table[id] = id == kExtMesClose     ? &UraAutoClose
                              : id == kExtMesComplete ? &UraAutoComplete
                              : id == kExtMesWait || id == kExtMesClosed || id == kExtPadOn || id == kExtApad ? &UraAutoZero
                              : id == kExtPadDown     ? &UraAutoConfirm
                                                      : &UraAutoQuiet;
        }
    }
    gameTask = GAME_TASK_SCRIPT_START;
    g_her_script_start = false;
    std::fprintf(stderr, "coop: back half: this copy (player %d) goes through its door (event %s, script %d), its question answered\n", coop::LinkPlayer().n(),
                 state.event->name, script_no);
    std::fflush(stderr);
    return true;
}

namespace {

// Test hook (DC_COOP_BONEDOOR=T, x-dungeon-p2 -Case bonedoor, x-floor-join -BoneDoor), each tick on a floor, both copies, on the
// press clock (DC_COOP_MENUPRESS's, alike on both linked copies, also after a join's apply; the test's presses use the doors).
// Once per floor, its key doors ("bonedoor: floor ..."). At clock T the floor's first key door (an ndoor* slot whose script
// DoorScript takes) gets its key (DC_COOP_BONEDOOR_KEY, default 216, the Bone Key) in the party's ring and player 1 is put on
// it; at T+50 the partner. Then on every change: "bonedoor: clock C task K pickers P1 P2 door D switch S hold H ring N" (the
// door's slot; N the ring's keys).
// DC_COOP_BONEDOOR_JOIN=DIR (x-floor-join -BoneDoor): the clock is the link's ticks since the last catch-up's lockstep began
// (together, not apart), since the press clock would take the joiner's floor pick Crosses; the presses are the hook's own (his
// Square's picker at T+10, hers at T+60, her Cross on the key at T+90, through the pickers' own calls), and this copy's frames
// go to DIR/p<player>-<clock>.png at T+5, T+40, T+80, T+120 and T+200.
void BoneDoorTest() {
    static const int         at = TestEnvInt("DC_COOP_BONEDOOR", -1);
    static const int         item = TestEnvInt("DC_COOP_BONEDOOR_KEY", 216);
    // coop-usebands: DC_COOP_BONEDOOR_LOCK=1: the floor's gate lock (gatekey_N) and its key instead of a key door; his picker alone.
    // coop-choosing (x-door-item): DC_COOP_BONEDOOR_EVENT=<name prefix>: the floor's first slot of that name (Moon Sea's plank,
    // "ita"), however its script is routed; DC_COOP_BONEDOOR_WHO=N: player N alone uses it: at T the item in the ring and N put on
    // the slot, at T+10 N's picker opens, at T+40 N's Cross picks the item; and each 20 ticks from T both players' places.
    static const char *const event_name = TestEnv("DC_COOP_BONEDOOR_EVENT");
    static const int         who = TestEnvPlayer("DC_COOP_BONEDOOR_WHO", 0);

    if (at < 0 || NowEventMan == nullptr || NowDngMap == nullptr || UserStatus == nullptr) {
        return;
    }

    COOP_LOCAL_FN(test) static int         floor_said = -1;
    // (coop-warmconvert, WS7: said again at each job on a warm pair, as a fresh copy says it; trace_once_kept twin: once)
    COOP_TEST_TRACE_RESET(floor_said, -1);
    const int          floor_now = selectMapNo * 256 + (int) UserStatus->cur_floor;
    CDungeonEventData *door = nullptr;
    std::string        doors;

    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && data.event->script_no >= 0) {
            const bool takes = event_name != nullptr ? std::strncmp(data.event->name, event_name, std::strlen(event_name)) == 0
                               : DoorScriptCode(data.event->script_no);

            door = door == nullptr && takes ? &data : door;
            doors += std::string(doors.empty() ? "" : ", ") + data.event->name + " script " + std::to_string(data.event->script_no) +
                     " hold " + std::to_string(data.hold) + " switch " + std::to_string(data.switch_on) + (takes ? " (a key door)" : "");
        }
    }

    const std::int64_t lockstep = NetplayTestLockstepFrom();
    std::int64_t clock = NetplayTestPressClock();

    // coop-choosing (x-back-half -Away): DC_COOP_BONEDOOR_AWAY=1: at press clock 20 the other player leaves for the floor menu (a
    // split, on both copies alike: CoopWorldsTestAway); from then on the user's copy, alone, counts its own clock from the split
    // (apart the presses' clock stands still), so the item's steps (from 40) and its door's own use (DC_COOP_BONEDOOR_SELF=N: the
    // game's start of the door as a Cross does, Cross on its pad after: retail's question, Yes) run apart; a message of the
    // door's is closed by the hook (its user's Cross: ScriptPromptTestAnswer).
    static const bool away = TestEnvOn("DC_COOP_BONEDOOR_AWAY");
    static const int  self_at = TestEnvInt("DC_COOP_BONEDOOR_SELF", -1);
    static const int  who_env = TestEnvPlayer("DC_COOP_BONEDOOR_WHO", 0);
    // (coop-p12sweep3: DC_COOP_BONEDOOR_AWAY_BY=P, the player who leaves, any 1-6; by default the pair's other one, as before)
    // (coop-seat3r2: by default the two-copy test's other player, 1 or the joiner at its seat: the pair's other named "player 0" at --seat 3)
    static const int  away_by = TestEnvPlayer("DC_COOP_BONEDOOR_AWAY_BY", who_env == 1 ? TestJoinerPlayer() : 1);
    COOP_LOCAL_FN(test) static long long  local = -1;
    COOP_LOCAL_FN(test) static bool       away_sent = false;

    if (away && !away_sent && clock == 20 && !CoopWorldsApart()) {
        away_sent = true;
        CoopWorldsTestAway(away_by);
    }
    if (away && away_sent && CoopWorldsApart() && coop::OwnPlayer() == coop::PlayerFromWire(who_env)) {
        clock = ++local;
        if (UsePromptOpen(coop::kHost) && local % 40 == 30) {
            ScriptPromptTestAnswer(1, 0); // (apart her copy's own player is the game's: the prompt is player 1's)
        }
        g_bonedoor_buttons = 0;
        // coop-keydoor1118 (tests/test_skeldoor.py): DC_COOP_BONEDOOR_CROSS=N: the user's Cross on the game's pad from their own clock
        // N for 4 ticks (apart the presses' clock and the input script stand still): the door's Cross as its player presses it.
        if (static const int cross_at = TestEnvInt("DC_COOP_BONEDOOR_CROSS", -1); cross_at >= 0 && local >= cross_at && local < cross_at + 4) {
            g_bonedoor_buttons = kInputCross;
        }
        if (self_at >= 0 && local == self_at && CoopPlainPlay()) {
            for (CDungeonEventData &data : NowEventMan->event) {
                if (data.event != nullptr && data.enabled && data.switch_on != 0 && std::strncmp(data.event->name, "ura", 3) == 0) {
                    CharaMain.SetPosition(data.pos);
                    sceVu0CopyVector(CharaMain.pos, data.pos);
                    BtEventInfo.script_no = data.event->script_no;
                    BtEventInfo.ext_memory = data.event->ext_mem;
                    BtEventInfo.event_marker = true;
                    BtEventInfo.action_mode = 1;
                    BtEventInfo.chara_help = false;
                    sceVu0CopyVector(BtEventInfo.position, data.pos);
                    sceVu0CopyVector(BtEventInfo.direction, data.dir);
                    gameTask = GAME_TASK_SCRIPT_START;
                    std::fprintf(stderr, "coop-debug: bonedoor: self: this copy (player %d) uses its back-half door %s itself\n", coop::OwnPlayer().n(), data.event->name);
                    break;
                }
            }
        } else if (self_at >= 0 && local > self_at && (local - self_at) % 40 >= 20 && (local - self_at) % 40 < 24 && BtUraDongeon == 0) {
            g_bonedoor_buttons = kInputCross;
        }
    }

    // (Once the floor plays: the slots are filled by then.)
    if (floor_now != floor_said && CoopPlainPlay() && clock >= 0) {
        floor_said = floor_now;
        std::fprintf(stderr, "coop-debug: bonedoor: floor map %d floor %d: %s\n", selectMapNo, (int) UserStatus->cur_floor,
                     doors.empty() ? "no scripted events" : doors.c_str());
    }

    const int          slot = door != nullptr ? (int) (door - NowEventMan->event) : -1;

    const int key = item;

    // (coop-choosing: -WHO's steps once a run: a merge or a floor come back to starts the press clock again)
    COOP_LOCAL_FN(test) static bool who_done = false;

    // (coop-choosing -Away: apart, the user's copy plays its own player as the game's: its body and its picker are player 1's)
    const bool own_game = away && CoopWorldsApart() && coop::OwnPlayer() == coop::PlayerFromWire(who_env);
    const int  pick_who = own_game ? 1 : who;

    // (coop-choosing -Away: the item into the ring at press clock 10, before the split at 20, on both linked copies alike. Put in on
    // the user's copy alone after the split, it bypassed the live slot sync (a ring changed apart is the sync's to tell): the
    // rings differed and the merge after parted the copies, "sync: key ring 0 changed here" on the OUT OF SYNC tick.)
    COOP_LOCAL_FN(test) static bool seeded = false;

    // coop-xiaogap2 (tests/test_gapscene.py, a rejoin mid-jump): DC_COOP_BONEDOOR_ONCE=1: the key goes into the ring only when the ring
    // does not hold it yet, read from the ring itself (the world's, alike on every copy) and not from this copy's latch: a joiner's
    // fresh copy restarts the press clock with the host's at its catch-up, and its latch, never set, seeded a second key on its copy
    // alone (the host's was spent): OUT OF SYNC.
    if (static const bool once = TestEnvOn("DC_COOP_BONEDOOR_ONCE"); once && !seeded && door != nullptr && clock == at) {
        const ITEM_PACK &ring = SharedRing();

        for (int i = 0; i < 103 && !seeded; i++) {
            seeded = ring.item[i] == key;
        }
        if (seeded) {
            std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: key %d already in the ring (the world's): not seeded again\n", (long long) clock, key);
        }
    }

    if (!seeded && door != nullptr && (away ? clock == 10 && !CoopWorldsApart() : clock == at) && !who_done) {
        seeded = true;
        ITEM_PACK &ring = SharedRing();

        for (int i = 0; i < 103; i++) {
            if (ring.item[i] <= 0) {
                ring.item[i] = (std::int16_t) key;
                ring.num = std::max<int>(ring.num, i + 1);
                break;
            }
        }
        std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: key %d in the ring\n", (long long) clock, key);
        // coop-backmerge (-Away): the user on the door too, before the split, on both linked copies alike (its member then stays
        // there as its copy's own player). Till now a stray step did it: DC_COOP_BONEDOOR_URA=-1 matched the clock's -1 and put
        // player 2 on the door every tick the clock stood (and on player 1's copy alone after the merge: OUT OF SYNC).
        if (away && who_env > 0) {
            if (who_env == 1) { // (together every copy steps player 1's body as the game's player, player 2's as the partner)
                CharaMain.SetPosition(door->pos);
                sceVu0CopyVector(CharaMain.pos, door->pos);
            } else {
                BodyScope body(BodySlotOf(who_env)); // (coop-seat3r2: its own body at its seat; the scope's before)

                sceVu0CopyVector(CurBody().pos, door->pos);
            }
            std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: player %d on event %s before the split\n", (long long) clock, who_env, door->event->name);
        }
    }
    // (coop-choosing -Away: the user's steps are its own copy's, apart; the press clock starting again after a merge brought this step
    // back on the other copy alone (its "done" never set there) and moved the user's body on that copy: OUT OF SYNC.)
    const bool steps_here = !away || own_game;

    if (clock == at && door != nullptr && !who_done && steps_here) {

        if (who >= 2 && !own_game) { // (coop-seat3r2: players 2-6 their own bodies; "== 2" put player 1 on the door at --seat 3)
            BodyScope body(BodySlotOf(who));

            sceVu0CopyVector(CurBody().pos, door->pos);
        } else {
            CharaMain.SetPosition(door->pos);
            sceVu0CopyVector(CharaMain.pos, door->pos);
        }
        // (coop-v03-bonedoorlog, Jep 11-28: DC_COOP_BONEDOOR_WHO unset, 0, is player 1; since 5c2e0ea84 the line said "player 0" and
        // test_skeldoor's placement check never matched. DC_COOP_MUTATE=bonedoor_who_raw (twin): the raw value, as then.)
        std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: key %d in the ring, player %d on event %s\n", (long long) clock, key,
                     who >= 1 || Mutated("bonedoor_who_raw") ? who : 1, door->event->name);
    } else if (clock == at + 50 && door != nullptr && who == 0) {
        BodyScope body(BodySlotOf(TestJoinerPlayer())); // (coop-seat3r2: the test's joiner at its seat)

        sceVu0CopyVector(CurBody().pos, door->pos);
        std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: partner on event %s\n", (long long) clock, door->event->name);
    }

    // coop-xiaogap (x-xiao-gap): DC_COOP_BONEDOOR_PUT_ONLY=1: the user put on the slot at T and nothing more (no picker): the test's
    // own presses use it (a character spot's Cross).
    static const bool put_only = TestEnvOn("DC_COOP_BONEDOOR_PUT_ONLY");
    // coop-xiaogap (x-xiao-gap, the gap gate): DC_COOP_BONEDOOR_FLAG=F:V: at T game flag F set to V on every copy (18: Xiao joined).
    if (static const char *const flag_spec = TestEnv("DC_COOP_BONEDOOR_FLAG"); flag_spec != nullptr && clock == at && SaveData != nullptr) {
        COOP_LOCAL_FN(test) static bool flag_done = false;

        if (!flag_done) {
            flag_done = true;
            const int flag = std::atoi(flag_spec);
            const char *colon = std::strchr(flag_spec, ':');
            const int value = colon != nullptr ? std::atoi(colon + 1) : 1;

            SaveData->SetGameFlag(flag, value);
            std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: game flag %d set to %d\n", (long long) clock, flag, value);
        }
    }

    if (who > 0) {
        if (put_only) {
            // (no picker)
        } else if (door != nullptr && clock == at + 10 && !who_done && steps_here) {
            OpenKeyPickFor(pick_who, pick_who == 1 ? door : nullptr);
        } else if (door != nullptr && clock == at + 40 && KeyPickOpenFor(coop::PlayerFromWire(pick_who)) && !who_done && steps_here) {
            who_done = true;
            KeyPick      &pick = g_picks[pick_who - 1];
            InputPadState pad{};

            for (int k = 0; k < pick.count; k++) {
                pick.cursor = pick.items[k].item == item ? k : pick.cursor;
            }
            pad.buttons = kInputCross;
            pick.held = 0;
            StepKeyPickFor(pick_who, pad);
        }
        // coop-choosing (x-door-item -Ura): DC_COOP_BONEDOOR_URA=N: at clock N the user put on the floor's back-half door (an "ura"
        // slot, switched on by the plank); the test's presses then use it.
        static const int ura_at = TestEnvInt("DC_COOP_BONEDOOR_URA", -1);
        // coop-choosing (x-back-half -Later): DC_COOP_BONEDOOR_LATER=N: on the other player's copy, apart and still in the floor's
        // front N ticks after it stayed (the go-along's no), its player put on the back-half door and the door started as a Cross
        // starts it (the game's own script start: this copy plays alone, so retail's question), and Cross on the game's pad every 40
        // ticks after (its question's Yes) till it is in the back half.
        static const int later = TestEnvInt("DC_COOP_BONEDOOR_LATER", -1);
        COOP_LOCAL_FN(test) static int       later_ticks = -1;

        // coop-choosing (x-back-half -Joiner): DC_COOP_BONEDOOR_REJOIN=N: on the other player's copy, N ticks after its no, it leaves
        // for the dungeon's floor menu (its pick, DC_WORLDS_TEST_PICKER_FLOOR, brings it onto the floor again: a fresh build, as a
        // player joining the floor while another is in its back half). Its -Later use counts on from there.
        // coop-choosing (x-back-half -Leave): DC_COOP_BONEDOOR_LEAVE=N: linked again in the back half, N ticks on (every copy alike),
        // the user put on the back half's own door and using it as its Cross does (UraDoorStart: the question beside the game), its
        // question answered yes 40 ticks later: the user goes out of the back half alone.
        COOP_LOCAL_FN(test) static int       leave_ticks = -1;

        if (coop::OwnPlayer() != coop::PlayerFromWire(who)) {
            g_bonedoor_buttons = 0; // (the user's own presses, -Away's, are its copy's: left alone)
        }
        if (later >= 0 && coop::OwnPlayer() != coop::PlayerFromWire(who) && CoopWorldsApart() && UserStatus != nullptr) {
            later_ticks = BtUraDongeon != 0 ? -2 : later_ticks == -2 ? -2 : later_ticks + 1;
            COOP_LOCAL_FN(test) static bool later_done = false;

            if (later_ticks >= later && !later_done && CoopPlainPlay() && BtEventMode == 0) {
                later_done = true;
                bool on = false;

                for (CDungeonEventData &data : NowEventMan->event) {
                    on = on || (data.event != nullptr && data.enabled && data.switch_on != 0 && std::strncmp(data.event->name, "ura", 3) == 0);
                }
                if (!on) {
                    std::fprintf(stderr, "coop-debug: bonedoor: later: no back-half door on here (this copy, player %d)\n", coop::OwnPlayer().n());
                }
                for (CDungeonEventData &data : NowEventMan->event) {
                    if (data.event != nullptr && data.enabled && data.switch_on != 0 && std::strncmp(data.event->name, "ura", 3) == 0) {
                        CharaMain.SetPosition(data.pos);
                        sceVu0CopyVector(CharaMain.pos, data.pos);
                        BtEventInfo.script_no = data.event->script_no;
                        BtEventInfo.ext_memory = data.event->ext_mem;
                        BtEventInfo.event_marker = true;
                        BtEventInfo.action_mode = 1;
                        BtEventInfo.chara_help = false;
                        sceVu0CopyVector(BtEventInfo.position, data.pos);
                        sceVu0CopyVector(BtEventInfo.direction, data.dir);
                        gameTask = GAME_TASK_SCRIPT_START;
                        std::fprintf(stderr, "coop-debug: bonedoor: later: this copy (player %d) uses the back-half door %s itself\n", coop::OwnPlayer().n(), data.event->name);
                        break;
                    }
                }
            } else if (later_done && later_ticks > later && (later_ticks - later) % 40 >= 20 && (later_ticks - later) % 40 < 24) {
                g_bonedoor_buttons = kInputCross;
            }
            // (its use did not take it in: still in the front 1500 ticks on, said once: a twin's end)
            COOP_LOCAL_FN(test) static bool still_said = false;

            if (later_done && !still_said && later_ticks == later + 1500 && BtUraDongeon == 0) {
                still_said = true;
                std::fprintf(stderr, "coop-debug: bonedoor: later: this copy (player %d) still in the front 1500 ticks after its use\n", coop::OwnPlayer().n());
            }
        }

        // coop-tram (x-back-half -Back): DC_COOP_BONEDOOR_BACK=N: on the user's copy, apart in the floor's back half, N ticks after its
        // door's scene is over (it plays there), its player put on the back half's own door and the door started as a Cross starts it
        // (the game's own script start: this copy plays alone, so retail's question and ride), and Cross on the game's pad every 40
        // ticks after (its question's Yes) till it is in the front again, where the other plays: the tram back.
        static const int back = TestEnvInt("DC_COOP_BONEDOOR_BACK", -1);

        if (back >= 0 && coop::OwnPlayer() == coop::PlayerFromWire(who) && CoopWorldsApart() && UserStatus != nullptr) {
            COOP_LOCAL_FN(test) static int  back_ticks = -1;
            COOP_LOCAL_FN(test) static bool back_done = false;
            const bool  plays_back = BtUraDongeon != 0 && CoopPlainPlay() && BtEventMode == 0;

            back_ticks = back_ticks >= 0 || plays_back ? back_ticks + 1 : -1;
            // (coop-joinmap: its presses only from its back half's play on: before, -Self's own Crosses (its ride in) were cleared too)
            if (back_ticks >= 0) {
                g_bonedoor_buttons = 0;
            }
            if (!back_done && back_ticks >= back && plays_back) {
                for (CDungeonEventData &data : NowEventMan->event) {
                    if (data.event != nullptr && data.enabled && data.switch_on != 0 && std::strncmp(data.event->name, "ura", 3) == 0) {
                        back_done = true;
                        CharaMain.SetPosition(data.pos);
                        sceVu0CopyVector(CharaMain.pos, data.pos);
                        BtEventInfo.script_no = data.event->script_no;
                        BtEventInfo.ext_memory = data.event->ext_mem;
                        BtEventInfo.event_marker = true;
                        BtEventInfo.action_mode = 1;
                        BtEventInfo.chara_help = false;
                        sceVu0CopyVector(BtEventInfo.position, data.pos);
                        sceVu0CopyVector(BtEventInfo.direction, data.dir);
                        gameTask = GAME_TASK_SCRIPT_START;
                        std::fprintf(stderr, "coop-debug: bonedoor: back: this copy (player %d) rides back out by the back half's door %s (script %d)\n", coop::OwnPlayer().n(),
                                     data.event->name, data.event->script_no);
                        break;
                    }
                }
            } else if (back_done && BtUraDongeon != 0 && (back_ticks - back) % 40 >= 20 && (back_ticks - back) % 40 < 24) {
                g_bonedoor_buttons = kInputCross;
            }
        }

        // coop-backmerge: -1 is off. The clock stands at -1 on a copy apart (and on the other copy after a merge until its lockstep
        // clock), so "clock == -1" put player 2's body on the door every tick on player 1's copy alone (x-back-half -Away: her body
        // at the door's 1920 there, 1900 on hers, her camera after it, OUT OF SYNC 43 ticks into the back half's merge).
        // coop-foldprompt: DC_COOP_BONEDOOR_URA_BY=P: player P put on the back-half door instead of the user (players 2-6 their own
        // bodies); its own presses then use it (a player 3's door question, tests/test_backhalf.py).
        static const int ura_by = TestEnvPlayer("DC_COOP_BONEDOOR_URA_BY", 0);
        const int        on_door = ura_by >= 1 && ura_by <= kMaxPlayers ? ura_by : who;

        if (ura_at >= 0 && clock == ura_at) {
            for (CDungeonEventData &data : NowEventMan->event) {
                if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, "ura", 3) == 0) {
                    if (on_door >= 2) {
                        BodyScope body(BodySlotOf(on_door));

                        sceVu0CopyVector(CurBody().pos, data.pos);
                    } else {
                        CharaMain.SetPosition(data.pos);
                        sceVu0CopyVector(CharaMain.pos, data.pos);
                    }
                    std::fprintf(stderr, "coop-debug: bonedoor: clock %lld: player %d on the back-half door %s (switch %d hold %d)\n", (long long) clock, on_door,
                                 data.event->name, (int) data.switch_on, (int) data.hold);
                    break;
                }
            }
        }
        if (clock >= at && (clock - at) % 20 == 0) {
            // (R3 S11, Jep 11-29: "p2" is player 2's place, in its own scope; player 2 the game's player (her copy apart), the globals'. It
            // read the scope it ran in: her own slot apart, a record no step keeps.)
            BodyScope    two(PlayerSlot(TestJoinerPlayer())); // (coop-onepath S6: the test's joiner at its seat; player 2 by number before)
            const float *p2 = ScopeIsResident() ? CharaMain.pos : CurBody().pos;

            std::fprintf(stderr, "coop-debug: bonedoor: clock %lld places: task %d p1 (%.0f %.0f) p%d (%.0f %.0f) half %d\n", (long long) clock, (int) gameTask,
                         CharaMain.pos[0], CharaMain.pos[2], TestJoinerPlayer(), p2[0], p2[2], (int) BtUraDongeon);
        }
    }

    if (clock < at) {
        return;
    }

    int held = 0;

    for (int i = 0; i < 103; i++) {
        held += SharedRing().item[i] == key ? 1 : 0;
    }

    COOP_LOCAL_FN(test) static std::string last;
    // (coop-warmconvert, WS7: said again at each job on a warm pair, as a fresh copy says it; trace_once_kept twin: kept)
    COOP_TEST_TRACE_RESET(last, std::string());
    char               line[200];
    const int          tracked = slot >= 0 ? slot : g_doors[1].slot;
    const CDungeonEventData *data = tracked >= 0 ? &NowEventMan->event[tracked] : nullptr;

    std::snprintf(line, sizeof line, "task %d pickers %d %d door %d switch %d hold %d ring %d", (int) gameTask, (int) KeyPickOpenFor(coop::kHost),
                  (int) KeyPickOpenFor(coop::PlayerFromWire(TestJoinerPlayer())), (int) (g_doors[0].on || g_doors[1].on), data != nullptr ? (int) data->switch_on : -1, // (the test's two pickers: the host's, its joiner's)
                  data != nullptr ? (int) data->hold : -1, held);

    if (last != line) {
        std::fprintf(stderr, "coop-debug: bonedoor: clock %lld %s\n", (long long) clock, line);
        last = line;
    }
}

} // namespace

// coop-keydoor: each tick on a floor, both copies: the key doors being opened beside the game go on a step. While another
// task runs (a scene, a chest's presentation) the world holds and the door with it; a new floor ends it.
void KeyDoorTick() {
    UraOpenTick(); // (coop-choosing: before anything uses the floor's slots on its first tick)
    FloorKeepTick(); // coop-joinmap
    FloorKeepSend();
    BoneDoorTest();
    if (CoopPlainPlay()) {
        UraAutoOff(); // (coop-choosing: a script that ended without its question's close gives the table back here)
    }

    // coop-pt1111b (item 20, DC_COOP_DEBUG): the town's mode (the town loop's own static) on each floor's first tick: the way in from
    // the town is its entrance event, and nothing on a floor sets it again (the rows' line; x-dungeon-message -TownMode puts it).
    if (static const bool debug = CoopDebug(); debug && UserStatus != nullptr) {
        COOP_LOCAL_FN(log) static int floor_was = -1000, map_was = -1000;

        if (UserStatus->cur_floor != floor_was || selectMapNo != map_was) {
            floor_was = UserStatus->cur_floor;
            map_was = selectMapNo;
            std::fprintf(stderr, "coop-debug: the town's mode on map %d floor %d: %d (game mode %d)\n", map_was, floor_was, (int) ::GameMode, (int) mode);
        }
    }

    if (CoopPlainPlay()) {
        g_her_script_start = false;
        // R3 S9c (Jep): the game's own Cross is the player whose member the game's globals hold (ResidentPlayer: player 1, or a group's leader
        // without him): it was player 1's always, so the host-less group's leader taking a gate sent player 1, not there, to the floor menu
        // on every copy of the group (each went apart, the group's link down). DC_COOP_MUTATE=starter_player_one (twin): player 1's, as before.
        const int resident = ResidentPlayer();

        g_script_starter = resident >= 1 && resident <= kMaxPlayers && !Mutated("starter_player_one") ? resident : 1; // coop-samevote
    }

    for (const coop::PlayerNum player : coop::Players()) {
        DoorRun &door = g_doors[player.slot()];

        if (!door.on) {
            continue;
        }

        g_who = coop::PlayerToWire(player); // (g_who is by number)
        // coop-six6: the user's body in scope through its run, each player's own slot (R3 S11, Jep 11-29: player 1's his own, slot 0, not slot 1)
        BodyScope user(PlayerSlot(player));

        if (NowEventMan == nullptr || door.slot < 0 || NowEventMan->event[door.slot].event != door.event) {
            EndDoor(door, "left behind (a new floor)");
            continue;
        }

        if (!CoopPlainPlay()) {
            continue;
        }

        const char *why = nullptr;
        const bool  going = StepDoor(door, &why);

        // Test lines (DC_COOP_BONEDOOR, x-skel-door): the refusal's pose on the user, every 10 steps.
        if (static const bool traced = TestEnvInt("DC_COOP_BONEDOOR", -1) >= 0; traced && door.refusing && door.ticks % 10 == 0) {
            CCharacter   *body = player.joiner() ? (CCharacter *) CurBody().chara : &CharaMain;
            sceVu0FVECTOR rotation;

            body->GetRotation(rotation);
            std::fprintf(stderr, "coop-debug: bonedoor: refusal of player %d step %d motion %d yaw %.2f task %d\n", player.n(), door.ticks,
                         (int) body->motion_no, rotation[1], (int) gameTask);
        }

        if (!going) {
            EndDoor(door, why);
        } else if (door.ticks > 1200) {
            EndDoor(door, "stopped: still going after 1200 steps");
        }
    }
}
