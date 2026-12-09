// coop_interact.cpp's part: the door scripts' ext table and messages. Included by coop_interact.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-keydoor (Jep's 2026-10-27 run, the Bone Key door on Divine Beast Cave B1: her key on it blacked Toan's screen with
// "Xiao is choosing..." and gave her his pad while the door opened; his own picker, open at the same door, stayed open after
// it): a key door is not a gate's lock but an event slot (ndoorkey) whose script (program 250 or 251, alike in all seven
// dungeons' event.stb) asks the Use Item window for its key and, given it, slides or swings the door's parts open over some
// 70 ticks (sound 233), swaps the closed mesh for the open one and switches its slot off. StartWithAnswer ran it as the
// game's one script task: both copies stopped, her prompt over his screen.
// Now a slot whose script does, after its item window and before its first call, only such world-object steps (DoorScript:
// _GET_OBJHDL, _SET_OBJHDL_POS/ROT/DRAW_FLAG, _PLAY_SE, _SET_EVENT_SW) runs beside the game: an interpreter of the user's own
// (g_doors) steps the slot's program a wait at a time from each play tick (KeyDoorTick), on both copies on the same tick,
// with object handles of its own and the hold button's action mode and the item window's answer (the pick) put in around
// each step. The pick is taken from the pack it came from when the window lists it, as KeyPickAnswer does. The task stays
// play: neither player is stopped and no prompt shows. The interpreter, its stacks and handles are in the snapshot's state
// set (qa\netplay\snapshot-allow.txt), so a join while a door opens carries it. Any other ext reached ends it (logged); a
// pick the window does not list: "Nothing happens.", nothing taken. Scripts that do more (story items, scenes) run as before.
// DC_COOP_MUTATE=keydoorwide (twin): every slot's script runs as the game's task with her prompt, as before.
constexpr int kDoorStack = 128;
constexpr int kDoorCalls = 32;
constexpr int kDoorExts = 1500; // the event interpreter's table (editloop3.cpp's ext_func__2)

constexpr int kExtActionMode = 1020; // _GET_ACTION_MODE
constexpr int kExtItemWindow = 1021; // _ITEM_USE_WINDOW
constexpr int kExtEventSwitch = 1055; // _SET_EVENT_SW
constexpr int kExtGameFlagSet = 700;   // _SSET_GAME_FLAG
constexpr int kExtGameFlagGet = 701;   // _SGET_GAME_FLAG
constexpr int kExtEventFlagCheck = 1023; // _CHECK_EVENT_FLG
constexpr int kExtEventFlagSet = 1024;   // _SET_EVENT_FLG
constexpr int kExtSysMesInit = 207;      // _INIT_SYS_MES
constexpr int kExtHoldItemEvent = 1090;  // _HOLD_ITEM_EVENT (script): its slots want no item now (front and back halves)
// coop-choosing (Moon Sea's plank, d05 program 200 "ita"): a door's message and the scene set-up before its item window.
constexpr int kExtMesMake = 192;         // _MES_MAKE (window, message): ScriptMessagePrompt for the user
constexpr int kExtMesAutoSet = 195;      // _SET_MES_AUTOSET
constexpr int kExtMesTail = 196;         // _SET_MES_SHIPPO
constexpr int kExtMesPos = 197;          // _SET_MES_POS
constexpr int kExtMesSpeed = 198;        // _SET_MES_DRAWSPEED
constexpr int kExtWorldCoord = 7;        // _SET_WORLD_COORD
constexpr int kExtInitialize = 8;        // _INITIALIZE
constexpr int kExtClearVillagers = 38;   // _CLEAR_VILLAGER_BUFF
constexpr int kExtEventPos = 1040;       // _GET_EVENT_POS
constexpr int kExtEventRot = 1041;       // _GET_EVENT_ROT
// coop-choosing: the retail message helper every door's script calls (event.stb's function at 1804 in each dungeon) waits on the
// pad and the window: a Cross pressed, then the window's state (closed, shown in full, waiting for its next page), then its close.
constexpr int kExtPadDown = 1;           // _GET_PADDOWN
constexpr int kExtMesClose = 193;        // _MES_CLOSE
constexpr int kExtMesNextPage = 194;     // _MES_NEXTPAGE
constexpr int kExtMesComplete = 200;     // _CHECK_MES_COMPLETE
constexpr int kExtMesWait = 201;         // _CHECK_MES_WAIT
constexpr int kExtMesClosed = 202;       // _CHECK_MES
constexpr int kExtMesCursor = 199;       // _SET_MES_CURSOR (window, row): retail's choice helper
constexpr int kExtPadOn = 0;             // _GET_PADON
constexpr int kExtApad = 903;            // _GET_APAD

// coop-choosing: a door's message (its window's set-up and _MES_MAKE) and a scene's set-up before the window (the event's place,
// read; the world's coordinates, the event state and the villagers' buffer, which a door's steps never use) are a door's too:
// beside the game the message goes to its user's screen alone (DoorExtMessage) and the set-up is stepped as nothing, since the
// game's own event state belongs to the running game. A script that waits on its message (_CHECK_MES*) is not a door's.
bool DoorQuietExt(int id) {
    switch (id) {
        case kExtMesAutoSet:
        case kExtMesTail:
        case kExtMesPos:
        case kExtMesSpeed:
        case kExtMesClose:
        case kExtMesNextPage:
        case kExtWorldCoord:
        case kExtInitialize:
        case kExtClearVillagers:
            return true;
        default:
            return false;
    }
}

// coop-skeldoor (Jep's 2026-10-28 online run: "when either player tries confirming the use of an item on a skeleton door that
// isn't correct, nothing happens, no animation or sounds play for either player"): retail's door script answers a wrong item
// by calling the floor script's refusal (given motion 31): the user turns to the camera over 100 ticks with motion 31 (the
// head shake), sound 21 at its 60th, then motion 0 and back over 60 ticks. The door's interpreter now runs that too, beside
// the game: these exts, with the user's body as the script's main character and the user's camera (the game's for player 1,
// hers for player 2; both stepped on both copies) as its camera, the user held still while it plays (DoorRefusing) and its
// sound the user's (SoundOwner). DC_COOP_MUTATE=refusenone (twin): a wrong item stops the door, nothing played, as before.
bool RefusalExt(int id) {
    switch (id) {
        case 66:  // _TURN_CHARA
        case 131: // _GET_NPC_POS
        case 133: // _SET_NPC_MOTION
        case 139: // _GET_NPC_ROT
        case 423: // _GET_CAMERA_POS
        case 425: // _GET_CAMERA_REF
            return true;
        default:
            return false;
    }
}

bool DoorExt(int id) {
    if (DoorQuietExt(id)) {
        return true;
    }
    switch (id) {
        case kExtActionMode:
        case kExtItemWindow:
        case 1030: // _GET_OBJHDL
        case 1031: // _SET_OBJHDL_POS
        case 1032: // _SET_OBJHDL_ROT
        case 1033: // _SET_OBJHDL_DRAW_FLAG
        case kExtEventSwitch:
        case 807: // _PLAY_SE
            return true;
        // coop-choosing (Jep 11-12: "P1 is NOT paused by P2 opening a door"): a door that keeps its state in the game's flags too,
        // as Divine Beast Cave's boss-key door (d01 program 400: flag 24 read before its window and set once open) and the event
        // flags of the others: both copies step them on the same tick, so they change alike. _INIT_SYS_MES (the item window's
        // system message, which the pick answers here) is stepped as nothing (DoorExtQuiet).
        case kExtGameFlagSet:
        case kExtGameFlagGet:
        case kExtEventFlagCheck:
        case kExtEventFlagSet:
        case kExtSysMesInit:
        case kExtHoldItemEvent: // (coop-choosing: a back-half door's unlock ends by its slot wanting no item more, d01-d07's program 200)
            return true;
        case kExtMesMake:
        case kExtEventPos:
        case kExtEventRot:
        case kExtPadDown:
        case kExtMesComplete:
        case kExtMesWait:
        case kExtMesClosed:
        case kExtMesCursor:
        case kExtPadOn:
        case kExtApad:
            return true;
        default:
            return false;
    }
}

// coop-v03-doorfix (Jep 11-28, test_xiaogap's his jump OUT OF SYNC at 180, red on the v0.3 pin): retail's CRunScript() leaves end, result,
// frame, prog and code unset, and a run is made as DoorRun{} (a temporary on the stack): its result, summed in the shared g_doors
// (DoorSum) until the script returns, was each copy's stack garbage (0 on his copy, 0x479a60 on hers). Made known here, every copy alike.
CRunScript FreshRunScript() {
    CRunScript vm;

    vm.end = 0;
    vm.result = 0;
    vm.frame = nullptr;
    vm.prog = nullptr;
    vm.code = nullptr;
    return vm;
}

struct DoorRun {
    bool           on = false;
    bool           started = false; // its first step ran (run); later ones resume
    bool           held = false;    // its slot switched off while it runs (EndDoor gives it back unless it ended)
    bool           refusing = false; // coop-skeldoor: its pick was not the key: the script plays its refusal on the user
    float          refusal_eye[4] = {};  // #311: the refusal's camera, made from the user's body as it began (every copy alike)
    float          refusal_ref[4] = {};
    bool           shown = false;    // coop-gateflow: a gate opened before, its doors put open at once (no key taken, no sound)
    int            slot = -1;
    CDungeonEvent *event = nullptr;
    int            item = -1;
    bool           shared = false;
    int            ticks = 0;
    CRunScript     vm = FreshRunScript();
    RS_STACKDATA   stack[kDoorStack] = {};
    RS_CALLDATA    call[kDoorCalls] = {};
    BT_OBJ_HANDLE  handles[32] = {};
    // coop-choosing (ura, the back half of a floor): a back-half door's run. action: the hold button's action mode it runs in (2
    // an item's use, 1 a Cross); asking: its question is up as the user's prompt; down_sent: a No's cursor move given; choice: the
    // answer (-1 none, 0 yes, 1 no); committed: past a Yes, the first step of its scene reached (the run stops there, nothing of
    // the scene run: its user's copy plays the scene alone, CoopWorldsUraEnter).
    bool ura = false;
    int  action = 2;
    bool asking = false;
    bool down_sent = false;
    int  choice = -1;
    bool committed = false;
    // coop-xiaogap: a character spot's run (CharaSpotStart): member, the user's party member its _GET_NOW_USER_ID answers; help,
    // its _CHECK_CHR_HELP (a Cross, not a hit); jumping, past its _SET_WORLD_COORD (the user held till it ends); its world frame
    // (retail's _SET_WORLD_COORD's, kept in the run: the game's own frame belongs to the running game); landed, its
    // _SET_NPC_POS(-1) placed the user.
    bool          spot = false;
    int           member = -1;
    bool          help = false;
    bool          jumping = false;
    bool          landed = false;
    int           wl = 0;
    sceVu0FVECTOR world_pos = {};
    sceVu0FVECTOR world_rot = {};
    sceVu0FMATRIX world_local = {};
    // the jump's look (kSpotJumpLook): her body on an arc from where she stood to the landing over the cutscene's frames
    bool          arc = false;
    int           arc_tick = 0;
    sceVu0FVECTOR arc_from = {};
    sceVu0FVECTOR arc_to = {};
    // coop-xiaogap2 (Jep 11-18, option B2): the gap's cutscene as its own program sets it up, read from its steps on every copy
    // (SpotExtScene's world half). scene_file: _SET_CURRENT_DIR + _LOAD_CHR_FILE, the cutscene's pack (gedit/s87/chara/c04bjump.chr);
    // body_cfg: _LOAD_CHARA(-1, ...), the jump's motions put on the user's body; rig_cfg: _LOAD_SCENE(0, ...), the camera rig;
    // motion: _ASQ_MOTION_STOP's motion (300); moving: past _ASQ_MOTION_TRG, till the landing; motion_tick: ticks since the
    // trigger, every copy alike: her pose's frame (SpotJumpPose) and the rig's (SpotJumpCamera) are read from it alone, so a join
    // or a resync mid-jump goes on from the state set's; cam: between _SYNC_SCENE_CAMERA and _RELEASE_SCENE_CAMERA; body_pos/rot:
    // _ASQ_SET_POS/_ASQ_SET_ROT in the run's frame; scene_pos/rot: _SET_SCENE_POS/_SET_SCENE_ROT (where the rig stands).
    char          scene_file[64] = {};
    char          body_cfg[24] = {};
    char          rig_cfg[24] = {};
    int           motion = -1;
    bool          moving = false;
    bool          cam = false;
    int           motion_tick = 0;
    sceVu0FVECTOR body_pos = {};
    float         body_rot = 0.0f;
    sceVu0FVECTOR scene_pos = {};
    float         scene_rot = 0.0f;
    // coop-v03pt2-g16 (#16, Jep 12-01): Xiao's gap jumped by a player who is not Xiao (game.coop_member_spots_any, Xiao joined): the run
    // answers as Xiao (member 1), user_member the user's own; the user's body hidden on every copy and moved across unseen while a Xiao
    // stand-in (each copy's own model, posed from this run alone: SpotStandInPose) plays the jump, shown again where Xiao lands.
    bool          stand_in = false;
    int           user_member = -1;
    // coop-pt3xiao: _RESET_CAMERA_ANGLE's ask (retail's EdEventInfo.reset_camera_angle/yaw), done at the run's end (SpotCameraReset)
    bool          cam_reset = false;
    float         cam_yaw = 0.0f;
};

// coop-xiaogap: how a spot's jump looks beside the game, while the cutscene (the game's one scene engine) is not played (Jep's call,
// asked 11-13: one line). kJumpArc: the user's body jumps in the world, from where it stood to retail's landing on an arc over the
// cutscene's frames (every copy alike: the other players see it); kJumpAtOnce: it stands through them and is put across at the end.
enum SpotJumpLook { kJumpAtOnce, kJumpArc };
constexpr SpotJumpLook kSpotJumpLook = kJumpArc;
constexpr int          kSpotJumpTicks = 186; // retail's cutscene for the gaps (d0N programs 350/351, B8's 301/302): 15+60+75+15+21 frames
constexpr float        kSpotJumpHeight = 20.0f;

DoorRun g_doors[kMaxPlayers]; // coop-six: by player number - 1
// coop-mainreds (Jep 11-28): a door run's sum, field by field. Summed as raw bytes it read its script stack's padding (RS_STACKDATA's
// four bytes between type and value, written by the VM's by-value pushes from each copy's own C stack) and its pointers (the event,
// the VM's prog/code/stack/call pointers, the call frames, the object handles' frames and characters): test_six6's gap jump (player 3's
// spot run) parted the copies at its first checksum (OUT OF SYNC at 360 on g_doors[2]). Now its values alone: the live stack and call
// entries (below sp and call_sp) by type, pointers as offsets into the run's own program and stack, a handle by its type and whether
// it is set. DC_COOP_MUTATE=doors_raw_sum (twin): its raw bytes, as before.
std::uint32_t DoorSum(int k) {
    const DoorRun   &d = g_doors[k];
    const CRunScript &vm = d.vm;
    state::Fnv        sum;
    const auto        off = [](const void *p, const void *base) -> long long {
        return p == nullptr || base == nullptr ? -1 : (long long) ((const char *) p - (const char *) base);
    };

    sum.Add(d.on), sum.Add(d.started), sum.Add(d.held), sum.Add(d.refusing), sum.Add(d.shown), sum.Add(d.slot), sum.Add(d.item);
    sum.Add(d.shared), sum.Add(d.ticks), sum.Add(d.on && d.event != nullptr ? d.event->script_no : -1); // (a run off keeps a stale event)
    if (d.on) {
        sum.Add(off(vm.sp, d.stack)), sum.Add(off(vm.call_sp, d.call)), sum.Add(off(vm.frame, d.stack)), sum.Add(off(vm.pc, vm.code));
        sum.Add(vm.end), sum.Add(vm.skip_wait), sum.Add(vm.result);
        for (const RS_STACKDATA *e = d.stack; vm.sp != nullptr && e < vm.sp && e < d.stack + kDoorStack; e++) {
            sum.Add(e->type);
            if (e->type == RS_INT || e->type == RS_FLOAT) {
                sum.Add(e->i);
            } else {
                sum.Add(off(e->type == RS_STR ? (const void *) e->s : (const void *) e->p, e->type == RS_STR ? (const void *) vm.prog : (const void *) d.stack));
            }
        }
        for (const RS_CALLDATA *c = d.call; vm.call_sp != nullptr && c < vm.call_sp && c < d.call + kDoorCalls; c++) {
            sum.Add(off(c->ret, vm.code)), sum.Add(off(c->frame, d.stack));
        }
    }
    for (const BT_OBJ_HANDLE &h : d.handles) {
        sum.Add(h.type), sum.Add(h.frame != nullptr), sum.Add(h.character != nullptr);
    }
    sum.Add(d.ura), sum.Add(d.action), sum.Add(d.asking), sum.Add(d.down_sent), sum.Add(d.choice), sum.Add(d.committed);
    sum.Add(d.spot), sum.Add(d.member), sum.Add(d.help), sum.Add(d.jumping), sum.Add(d.landed), sum.Add(d.wl), sum.Add(d.world_pos);
    sum.Add(d.world_rot), sum.Add(d.world_local), sum.Add(d.arc), sum.Add(d.arc_tick), sum.Add(d.arc_from), sum.Add(d.arc_to);
    sum.Add(d.scene_file), sum.Add(d.body_cfg), sum.Add(d.rig_cfg), sum.Add(d.motion), sum.Add(d.moving), sum.Add(d.cam), sum.Add(d.motion_tick);
    sum.Add(d.body_pos), sum.Add(d.body_rot), sum.Add(d.scene_pos), sum.Add(d.scene_rot);
    sum.Add(d.stand_in), sum.Add(d.user_member); // coop-v03pt2-g16
    sum.Add(d.cam_reset), sum.Add(d.cam_yaw);     // coop-pt3xiao
    if (Mutated("doors_raw_sum")) {
        state::Fnv raw;

        raw.Bytes(&d, sizeof d);
        return raw.value;
    }
    return sum.value;
}
// (v04-carrylint: a session reset turns a run off and leaves its other summed fields, and a character spot run goes on through it: a run that
// differed on one copy parted every compare after a resync. Addresses in the image and the set's arenas alone, as its exts': a resync
// carries them. DC_COOP_MUTATE=not_carried=g_doors (twin): each copy's own, as before.)
COOP_SHARED_SUM(g_doors, DoorSum, COOP_IMAGE_ONLY, carried);
void SpotJumpPlace(int player, const DoorRun &door); // coop-xiaogap2 (below)
void SpotCameraReset(int player, DoorRun &door, bool at_ask); // coop-pt3xiao (below)
void SpotJumpPoseEnd(int player);
int (*g_door_exts[kDoorExts])(RS_STACKDATA *, int) = {}; // (summed by DoorExtsSum, below kDoorWraps)
bool g_door_refused = false;
COOP_LOCAL(g_door_refused, "a call's: a door step's refusal, false again at each StepDoor");

// coop-choosing: every door step goes through a wrapper (DoorWrap<N>) that does nothing once a back-half door's run has reached its
// scene (g_door_mute), so none of the scene's steps run beside the game before the run stops at its next wait.
int (*g_door_real[kDoorExts])(RS_STACKDATA *, int) = {};
COOP_LOCAL(g_door_real, "this copy's code addresses (made at a run's start or its first step here; pointers are never summed)");
bool g_door_mute = false;
COOP_LOCAL(g_door_mute, "a call's: within one StepDoor, false after it");

int g_door_ext_now = -1; // coop-xiaogap: the ext a step is in (the refusal's line names it)
COOP_LOCAL(g_door_ext_now, "a call's: the ext a door step is in");

template <int N>
int DoorWrap(RS_STACKDATA *stack, int count) {
    g_door_ext_now = N;
    return g_door_mute ? 1 : g_door_real[N](stack, count);
}

template <int... N>
constexpr std::array<int (*)(RS_STACKDATA *, int), sizeof...(N)> DoorWraps(std::integer_sequence<int, N...>) {
    return {&DoorWrap<N>...};
}

const auto kDoorWraps = DoorWraps(std::make_integer_sequence<int, kDoorExts>{});
// (R2 5d, Jep 11-28: an address is no meaning the copies share): each slot by whether it holds its own wrapper (DoorTables), not the code address (a build's own).
std::uint32_t DoorExtsSum(int k) {
    state::Fnv sum;

    sum.Add(g_door_exts[k] == nullptr ? 0 : g_door_exts[k] == kDoorWraps[k] ? 1 : 2);
    return sum.value;
}
COOP_SHARED_SUM(g_door_exts, DoorExtsSum, COOP_IMAGE_ONLY, carried); // (wr-rawarena: addresses in the image: a resync carries them; a copy that ran no door yet holds none)

void DoorTable(int i, int (*fn)(RS_STACKDATA *, int)) {
    g_door_real[i] = fn;
    g_door_exts[i] = kDoorWraps[i];
}

int DoorExtRefused(RS_STACKDATA *, int) {
    // coop-choosing: a back-half door past its question's Yes reaches its scene: that is its commit (CoopWorldsUraEnter), not a
    // refusal; from here nothing more steps (g_door_mute). DC_COOP_MUTATE=ura_task (twin): no back-half run at all (UraDoorStart).
    if (g_who >= 1 && g_who <= kMaxPlayers && g_doors[g_who - 1].ura && g_doors[g_who - 1].choice == 0) {
        g_doors[g_who - 1].committed = true;
        g_door_mute = true;
        return 1;
    }
    g_door_refused = true;
    std::fprintf(stderr, "coop: player %d's door run refuses ext %d (not a door's step)\n", g_who, g_door_ext_now);
    return 1;
}

const RS_PROG_HEADER *DoorProg() {
    const auto *prog = reinterpret_cast<const RS_PROG_HEADER *>(BtSystemScriptFileBuffer.base);

    return prog != nullptr && std::memcmp(prog, "STB", 3) == 0 ? prog : nullptr;
}

// Whether script_no is a key door: past its item window, up to its first call or return, only door steps, one of them
// switching a slot. Read from the bytecode, keeping the operand stack's depth to find each ext's number (its first operand).
// coop-gateflow: follow_calls (a gate's lock, program 161 in every dungeon): a call past the window is read too, its body only
// door steps or a refusal's (the lock calls its door's opening, then its refusal for a wrong item), and the scan goes on after it.
bool DoorCodeFrom(const char *code, const vmcode_t *pc, bool body, bool follow_calls, int depth, bool *window, bool *switched) {
    std::vector<int> pushed;
    auto             pop = [&](int n) { pushed.resize(std::max(0, (int) pushed.size() - n)); };
    auto             indexed = [](int mode) { return mode == RS_ADDR_LOCAL_INDEX || mode == RS_ADDR_POINTER_INDEX ||
                                                     mode == RS_ADDR_LOCAL_INDEX_FLOAT || mode == RS_ADDR_POINTER_INDEX_FLOAT; };

    for (int n = 0; pc != nullptr && n < 1000; n++, pc++) {
        switch (pc->op) {
            case RS_OP_PUSH_CONST:
                pushed.push_back(pc->arg1 == 1 ? pc->arg2 : -1);
                break;
            case RS_OP_LOAD:
            case RS_OP_LOAD_ADDR:
                pop(indexed(pc->arg2) ? 1 : 0);
                pushed.push_back(-1);
                break;
            case RS_OP_POP:
            case RS_OP_JMP_FALSE:
            case RS_OP_JMP_TRUE:
                pop(1);
                break;
            case RS_OP_STORE:
            case RS_OP_ADD:
            case RS_OP_SUB:
            case RS_OP_MUL:
            case RS_OP_DIV:
            case RS_OP_MOD:
            case RS_OP_CMP:
            case RS_OP_AND:
            case RS_OP_OR:
                pop(2);
                pushed.push_back(-1);
                break;
            case RS_OP_PRINT:
                pop(pc->arg1);
                break;
            case RS_OP_EXT: {
                const int at = (int) pushed.size() - pc->arg1;
                const int id = at >= 0 && pc->arg1 > 0 ? pushed[at] : -1;

                pop(pc->arg1);
                if (body) {
                    if (!DoorExt(id) && !RefusalExt(id)) {
                        return false;
                    }
                    *switched = *switched || id == kExtEventSwitch;
                } else if (!*window) {
                    *window = id == kExtItemWindow;
                } else if (!DoorExt(id)) {
                    return false;
                } else {
                    *switched = *switched || id == kExtEventSwitch;
                }
                break;
            }
            case RS_OP_CALL:
                if (*window && follow_calls && depth < 4) {
                    int addr = 0;

                    std::memcpy(&addr, code + pc->arg2, sizeof addr);
                    if (!DoorCodeFrom(code, reinterpret_cast<const vmcode_t *>(code + addr), true, true, depth + 1, window, switched)) {
                        return false;
                    }
                } else if (*window) {
                    return !body && *switched;
                }
                pushed.clear(); // its result, which the next instruction drops
                pushed.push_back(-1);
                break;
            case RS_OP_RET:
            case RS_OP_END:
                if (body) {
                    return true;
                }
                if (*window) {
                    return *switched;
                }
                break;
            default: // NEG, ITOF, FTOI, NOT, SIN, COS keep the depth; WAIT, JMP and the labels touch nothing
                break;
        }
    }

    return false;
}

// The first instruction of program script_no's function (a program that is a stub calling its function: that function's), and
// the code it addresses from; null when the floor's script has no such program.
const vmcode_t *ScriptStart(int script_no, const char **code_out) {
    const RS_PROG_HEADER *prog = DoorProg();

    if (prog == nullptr || script_no < 0) {
        return nullptr;
    }

    const char        *base = reinterpret_cast<const char *>(prog);
    const char        *code = base + prog->code;
    const RS_PROGDATA *entry = reinterpret_cast<const RS_PROGDATA *>(base + prog->prog);
    const vmcode_t    *pc = nullptr;
    int                addr = 0;

    for (int i = 0; i < prog->prog_num && i < 256; i++) {
        if (entry[i].no == script_no) {
            std::memcpy(&addr, base + entry[i].func, sizeof addr);
            pc = reinterpret_cast<const vmcode_t *>(code + addr);
        }
    }

    // A program is a stub that calls its function.
    if (pc != nullptr && pc->op == RS_OP_CALL) {
        std::memcpy(&addr, code + pc->arg2, sizeof addr);
        pc = reinterpret_cast<const vmcode_t *>(code + addr);
    }

    *code_out = code;
    return pc;
}

// coop-xiaogap: the place a spot's program puts its user at, read from its own function: the first _SET_NPC_POS (137) of the main
// character (-1) with three constants (the gaps': (0, 0, 120) in the landing object's frame). False when there is none such.
bool SpotLanding(int script_no, float *out) {
    const char     *code = nullptr;
    const vmcode_t *pc = ScriptStart(script_no, &code);
    struct Known {
        bool  known;
        float value;
    };
    std::vector<Known> pushed;

    for (int n = 0; pc != nullptr && n < 2000; n++, pc++) {
        switch (pc->op) {
            case RS_OP_PUSH_CONST: {
                float f = 0.0f;

                std::memcpy(&f, &pc->arg2, sizeof f);
                pushed.push_back(pc->arg1 == 1 ? Known{true, (float) pc->arg2} : pc->arg1 == 2 ? Known{true, f} : Known{false, 0.0f});
                break;
            }
            case RS_OP_NEG:
                if (!pushed.empty()) {
                    pushed.back().value = -pushed.back().value;
                }
                break;
            case RS_OP_EXT: {
                const int at = (int) pushed.size() - pc->arg1;

                if (at >= 0 && pc->arg1 == 5 && pushed[at].known && (int) pushed[at].value == 137 && pushed[at + 1].known && (int) pushed[at + 1].value == -1 &&
                    pushed[at + 2].known && pushed[at + 3].known && pushed[at + 4].known) {
                    out[0] = pushed[at + 2].value;
                    out[1] = pushed[at + 3].value;
                    out[2] = pushed[at + 4].value;
                    return true;
                }
                pushed.resize(std::max(0, at));
                pushed.push_back(Known{false, 0.0f});
                break;
            }
            case RS_OP_END:
                return false;
            default:
                if (pc->op < RS_OP_LOAD || pc->op > RS_OP_COS) {
                    return false;
                }
                // (anything else: what it pops is not read here; a stale entry is harmless, the match needs its own pushes)
                break;
        }
    }
    return false;
}

bool DoorScriptCode(int script_no, bool follow_calls = false) {
    const char     *code = nullptr;
    const vmcode_t *pc = ScriptStart(script_no, &code);
    bool            window = false;
    bool            switched = false;

    return pc != nullptr && DoorCodeFrom(code, pc, false, follow_calls, 0, &window, &switched);
}

// coop-gatekeyno (Jep's 2026-11-04 pack 8 playtest: the Dran's Crest at Divine Beast Cave floor 4's lock gave "Nothing happens."
// on both screens, for either player): the item a script's item window asks for first (_ITEM_USE_WINDOW's operands: the
// answer's address, then the items it wants, constants), read from its function's code; -1 when it asks for none. A gate's
// lock (program 161 in all seven dungeons) names its key there itself, as retail's window takes it: the picker and the doors
// put open go by that, not by the floor's gate_key_no, which in that session no longer matched the lock (each build of the
// floor, both copies; the picker's open line logs both now).
// coop-gatekey52 (x-dungeon-p2-gateopen red on main 34157ca7: "its script wants item 196, the floor's gate key is 198"): the
// key is what the script compares the window's answer with, not the window's first item. Wise Owl Forest's lock (d02's 161)
// lists all three of the keys its floor build picks from (196, 198, 205), reads the floor's own with _GET_GATEKEY_NO and
// compares the answer with that; the other dungeons' locks list their one key and compare with it as a constant. So: the
// constant at the window's first compare, else the floor's gate key when the script reads it there (what _GET_GATEKEY_NO
// gives retail's script: NowDngMap->gate_key_no), else the window's first item.
constexpr int kExtGateKeyNo = 1064; // _GET_GATEKEY_NO

int ScriptWantedItem(int script_no) {
    const char     *code = nullptr;
    const vmcode_t *pc = ScriptStart(script_no, &code);
    auto            is_code = [](const vmcode_t *at) { return at->op > 0 && at->op <= RS_OP_COS; };
    auto            item_const = [](const vmcode_t *at) { return at->op == RS_OP_PUSH_CONST && at->arg1 == 1 && at->arg2 >= ITEM_DUNGEON_START; };

    // (Its function's code runs on past a return to the branches after it: read until the code stops being instructions.)
    for (int n = 0; pc != nullptr && n < 1000 && is_code(pc); n++, pc++) {
        if (pc->op != RS_OP_PUSH_CONST || pc->arg1 != 1 || pc->arg2 != kExtItemWindow) {
            continue;
        }

        int first = -1;

        for (const vmcode_t *arg = pc + 1; arg < pc + 4 && arg->op != RS_OP_EXT; arg++) {
            if (item_const(arg)) {
                first = arg->arg2;
                break;
            }
        }

        bool reads_gate_key = false;

        for (const vmcode_t *at = pc + 1; n < 1000 && is_code(at); n++, at++) {
            if (at->op == RS_OP_PUSH_CONST && at->arg1 == 1 && at->arg2 == kExtGateKeyNo) {
                reads_gate_key = true;
            } else if (at->op == RS_OP_CMP) {
                if (item_const(at - 1)) {
                    return (at - 1)->arg2;
                }
                if (reads_gate_key && NowDngMap != nullptr) {
                    return (int) NowDngMap->gate_key_no;
                }
                break;
            }
        }

        return first;
    }

    return -1;
}

// The key a gate's lock takes: the one its script's window asks for, else (a script that names none) the floor's gate key.
// DC_COOP_MUTATE=gatekeyno (twin): the floor's gate key always, as before.
int LockKey(const CDungeonEvent *event) {
    const int wanted = event != nullptr && !Mutated("gatekeyno") ? ScriptWantedItem(event->script_no) : -1;

    return wanted > 0 ? wanted : (int) NowDngMap->gate_key_no;
}

// coop-choosing: any slot's script that is a door's (its calls past the window read too, as a gate's lock is: a door's opening
// and its refusal are calls) runs beside the game; what is left for the game's task are the scenes (a camera, people, a fade),
// which every copy then plays as one shared scene with no cover.
bool DoorScript(int script_no) {
    return !Mutated("keydoorwide") && DoorScriptCode(script_no, true);
}

// coop-gateflow (Jep's 2026-11-02 playtest: "If a player uses a key on a door, that should be the end of the prompt. the animation
// of it opening should play and it should remain open for the remainder of the level. The door to join the floor should at least
// reopen when someone joins late too"): the key picker at a gate's lock did the lock's result alone (UseGateKey: the lock off and
// the way out on at once). The gate's doors never moved, and the picker's own Cross, the same tick, was the game's Cross on the
// way out it had just switched on: the exit gate's question came up as the key went in. The lock's program (161 in all seven
// dungeons) is a key door's: its item window, then a call to its doors' opening (two halves slid 15 apart over 60 ticks, sound
// 233), then the lock off and the way out on. It now runs beside the game as a key door does (StartDoorBeside), so the doors
// open, the way out comes on only once they have, and no Cross is shared. DC_COOP_MUTATE=gateinstant (twin): UseGateKey, as
// before.
bool GateDoorScript(int script_no) {
    return !Mutated("gateinstant") && DoorScriptCode(script_no, true);
}

bool DoorOpening(int slot) {
    for (const DoorRun &door : g_doors) {
        if (door.on && door.slot == slot && NowEventMan != nullptr && NowEventMan->event[slot].event == door.event) {
            return true;
        }
    }

    return false;
}

// One step of the door g_who opens: to its next wait, with its handles, the hold button's action mode and its item window
// answered with the pick; the game's own handles and event state put back after. False when it is over: "ended", or why not.
void DoorTables(int exts); // (below)

bool StepDoor(DoorRun &door, const char **why) {
    // coop-xiaogap2 (her rejoin mid-way through his jump at a Xiao gap: her copy crashed at its first step of his run, a call to 0):
    // a door's interpreter calls its steps through the wrappers in g_door_exts (in the state set) and they call the handlers in
    // g_door_real, which a run's start makes on the copy that starts it (DoorTables). A run this copy never started (a joiner's,
    // carried by the state set) found them never made. Made now, as a start makes them: code addresses, alike on every copy.
    // DC_COOP_MUTATE=door_real_unmade (twin): not made.
    if (g_door_real[0] == nullptr && !Mutated("door_real_unmade")) {
        DoorTables(std::min(EdEventScript.ext_func_num, kDoorExts));
        std::fprintf(stderr, "coop: player %d's door run came with the state set: its step handlers made on this copy\n", g_who);
    }
    BT_OBJ_HANDLE       game_handles[32];
    const BT_EVENT_INFO game_info = BtEventInfo;
    RS_STACKDATA *const game_result = PortItemSelectResult;

    CCharacter    *const game_main = EdEventInfo.main_character;
    CCameraFollow *const game_camera = EdEventInfo.camera;
    SoundOwner           sound(door.refusing || door.spot ? g_who : 0); // coop-skeldoor: the refusal's sound is the user's (coop-xiaogap: a spot's too)

    std::memcpy(game_handles, BtObjHdl.data(), sizeof game_handles);
    std::memcpy(BtObjHdl.data(), door.handles, sizeof door.handles);
    // coop-skeldoor: the refusal turns and shakes the user, toward the user's camera.
    EdEventInfo.main_character = g_who >= 2 ? (CCharacter *) CurBody().chara : &CharaMain; // (coop-six6: any body's, in its scope)
    EdEventInfo.camera = g_who >= 2 && CoopCameraObject() != nullptr ? CoopCameraObject() : NowCamera__3;
    // #311 (Jep, 12-07, the reporter's g_doors[1] OUT OF SYNC as her wrong key's refusal played): the refusal turns the user toward the
    // camera it is given, and a player's camera is each copy's own (her view on her copy, a stand-in stepped apart on the others; his
    // as well), so the turn and the script's stack parted (her yaw -2.67 on one copy, -2.75 on the other). From the refusal's start the
    // script gets one camera made from the user's body as it began, behind it as it faced (the town follow's distance and height, as
    // a town event slot's), on every copy alike; every user the same. DC_COOP_MUTATE=refusal_own_camera (twin): the user's own, as before.
    COOP_LOCAL_FN(cache) static std::optional<CCameraFollow> refusal_camera; // (set from the run each step)

    if (door.refusing && !Mutated("refusal_own_camera")) {
        if (!refusal_camera) {
            refusal_camera.emplace(60.0f, 20.0f, 0.0f, 4.0f);
        }
        refusal_camera->FollowOff();
        refusal_camera->SetPos(door.refusal_eye);
        refusal_camera->SetRef(door.refusal_ref);
        refusal_camera->Step(-1);
        EdEventInfo.camera = &*refusal_camera;
    }
    BtEventInfo.action_mode = door.action;
    BtEventInfo.request = 0;
    g_door_refused = false;
    g_door_mute = false;

    if (!door.started) {
        door.started = true;
        door.vm.run(door.event->script_no);
    } else {
        door.vm.resume();
    }

    bool going = door.vm.IsEnd() == 0 && !g_door_refused && !door.committed;

    *why = door.committed ? "committed" : g_door_refused ? "an ext beyond a door's steps" : door.vm.IsEnd() != 0 ? "ended" : nullptr;
    g_door_mute = false;

    if (BtEventInfo.request == BT_REQUEST_ITEM_WINDOW) {
        bool listed = false;

        for (int i = 0; i < 13 && BtEventInfo.item_select_list[i] >= ITEM_DUNGEON_START; i++) {
            listed = listed || BtEventInfo.item_select_list[i] == door.item;
        }

        if (BtEventInfo.item_select_filtered && !listed && (door.shown || Mutated("refusenone") || PortItemSelectResult == nullptr)) {
            going = false;
            *why = "not wanted";
        } else if (BtEventInfo.item_select_filtered && !listed) {
            // coop-skeldoor: the window answers with the pick, nothing taken, and the script goes on to its refusal.
            PortItemSelectResult->i = door.item;
            door.refusing = true;
            if (EdEventInfo.main_character != nullptr) { // (#311: the refusal's camera, above, from here)
                constexpr float kBehind = 70.0f;
                sceVu0FVECTOR   at;
                sceVu0FVECTOR   rotation;

                EdEventInfo.main_character->GetPosition(at);
                EdEventInfo.main_character->GetRotation(rotation);
                door.refusal_ref[0] = at[0], door.refusal_ref[1] = at[1] + 14.0f, door.refusal_ref[2] = at[2], door.refusal_ref[3] = 1.0f;
                door.refusal_eye[0] = at[0] - kBehind * sinf(rotation[1]), door.refusal_eye[1] = at[1] + 19.0f;
                door.refusal_eye[2] = at[2] - kBehind * cosf(rotation[1]), door.refusal_eye[3] = 1.0f;
            }
            std::fprintf(stderr, "coop: %s key door at event %s: item %d is not its key: the refusal plays on the user\n",
                        PickerName(g_who), door.event->name, door.item);
        } else {
            if (BtEventInfo.item_select_filtered && !door.shown) {
                TakeOne(PickPack(door.shared), door.item);
            }

            if (BtEventInfo.item_select_result != 0 && PortItemSelectResult != nullptr) {
                PortItemSelectResult->i = door.item;
            }
        }
    }

    std::memcpy(door.handles, BtObjHdl.data(), sizeof door.handles);
    std::memcpy(BtObjHdl.data(), game_handles, sizeof game_handles);
    EdEventInfo.main_character = game_main;
    EdEventInfo.camera = game_camera;
    BtEventInfo = game_info;
    PortItemSelectResult = game_result;

    // coop-xiaogap (kJumpArc): a spot's jump, its body one step further on its arc each step (every copy alike), till the program
    // puts it at the landing itself (_SET_NPC_POS, SpotExtNpcPos).
    if (door.spot && door.arc && door.jumping && !door.landed) {
        const float   t = std::min(1.0f, (float) ++door.arc_tick / (float) kSpotJumpTicks);
        sceVu0FVECTOR at;

        for (int axis = 0; axis < 3; axis++) {
            at[axis] = door.arc_from[axis] + (door.arc_to[axis] - door.arc_from[axis]) * t;
        }
        at[1] += kSpotJumpHeight * 4.0f * t * (1.0f - t);
        at[3] = 1.0f;
        if (g_who >= 2) { // (coop-six6: any body's, in its scope)
            sceVu0CopyVector(CurBody().pos, at);
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            if (CurBody().chara != nullptr && CurBody().chara->frame != nullptr) { // coop-xiaogap2: her run goes on with her copy gone (her body unloaded)
                CurBody().chara->frame->SetPosition(CurBody().pos);
                CurBody().chara->SetPosition(CurBody().pos);
            }
        } else {
            CharaMain.SetPosition(at);
            sceVu0CopyVector(CharaMain.pos, at);
        }
    }
    // coop-xiaogap2: her real jump, every copy alike: the body kept where the sequence put it, the pose's tick one on (SpotJumpPose
    // reads it before the body's next step).
    if (door.spot && door.moving && !door.landed) {
        SpotJumpPlace(g_who, door);
        door.motion_tick++;
    }
    door.ticks++;
    return going;
}

void EndDoor(DoorRun &door, const char *why) {
    const bool ended = std::strcmp(why, "ended") == 0 && !door.refusing;
    // coop-choosing: a back-half door is never used up (its slot stays on: its unlock, a No, its Yes all leave it usable).
    const bool opened = ended && !door.ura;

    // coop-choosing: the back half's unlock: its door's item use, or Moon Sea's plank (which switches its back way's door on).
    if (ended && door.action == 2 && door.event != nullptr && (door.ura || std::strncmp(door.event->name, "ita", 3) == 0) && !door.shown) {
        UraUnlocked(door.event->script_no, door.item);
    }

    if (door.spot) {
        // coop-xiaogap: a character spot's run: its user's result, nothing of the slot's to give back (it was never taken).
        std::fprintf(stderr, "coop: player %d's character spot %s (script %d) as member %d ended (%s) after %d steps: %s at (%.0f %.0f %.0f)\n", g_who,
                     door.event != nullptr ? door.event->name : "?", door.event != nullptr ? door.event->script_no : -1, door.member, why, door.ticks,
                     door.landed ? "landed" : "stayed", g_who >= 2 ? CurBody().pos[0] : CharaMain.pos[0], g_who >= 2 ? CurBody().pos[1] : CharaMain.pos[1],
                     g_who >= 2 ? CurBody().pos[2] : CharaMain.pos[2]);
        std::fflush(stderr);
        if (door.moving) { // coop-xiaogap2: stopped mid-jump: the body's own motion again
            SpotJumpPoseEnd(g_who);
        }
        if (ended) {
            SpotCameraReset(g_who, door, false); // coop-pt3xiao
        }
        door.cam_reset = false;
        door.on = false;
        door.spot = false;
        door.jumping = false;
        door.moving = false;
        door.cam = false;
        return;
    }

    std::fprintf(stderr, "coop: %s key door at event %s %s after %d steps\n", PickerName(g_who),
                door.event != nullptr ? door.event->name : "?", opened ? "opened" : door.refusing ? "refused (its refusal played)" : why,
                door.ticks);
    door.on = false;

    // A door stopped before its script's end (a new floor ends it anyway), or one that refused its pick, is usable again.
    if (door.held && !opened && NowEventMan != nullptr && NowEventMan->event[door.slot].event == door.event) {
        NowEventMan->event[door.slot].Start();
    }
    door.held = false;
    door.refusing = false;

    // coop-choosing: a back-half door's Yes reached its scene: every linked copy splits on this tick (the user goes in alone).
    if (std::strcmp(why, "committed") == 0 && door.event != nullptr) {
        door.committed = false;
        CoopWorldsUraEnter(g_who, door.event->script_no, door.slot);
    }
}

int DoorExtQuiet(RS_STACKDATA *, int);

// coop-choosing: _MES_MAKE (window, message) beside the game: the message on its user's screen alone (ScriptMessagePrompt).
int DoorExtMessage(RS_STACKDATA *stack, int count) {
    auto      value = [](const RS_STACKDATA *at) { return at->type == RS_FLOAT ? (int) at->f : at->i; };
    const int mes = count >= 2 ? value(stack + 1) : -1;
    const bool shown = ScriptMessagePrompt(g_who, mes);

    std::fprintf(stderr, "coop: %s door's script shows message %d (window %d) beside the game: %s\n",
                 PickerName(g_who), mes, count >= 1 ? value(stack) : -1, shown ? "on the user's screen only" : "not shown (a prompt is up)");
    std::fflush(stderr);
    return 1;
}

// coop-choosing: the message helper's waits beside the game, read from the user's own message prompt (ScriptMessagePrompt), not
// the game's pad and window (the running game's): the Cross comes once the user has closed it (or none opened: at once), and the
// window then reads as shown in full on its last page, so the helper closes it and the door's steps go on.
void DoorSetInt(RS_STACKDATA *at, int value) {
    if (at->type == RS_PTR) {
        at->p->i = value;
    } else {
        at->i = value;
    }
}

int DoorExtPadDown(RS_STACKDATA *stack, int count) {
    DoorRun &door = g_doors[g_who - 1];
    int      value = 0x20; // (Cross as exch_ok_cancel gives the script its confirm)

    if (UsePromptOpen(coop::PlayerFromWire(g_who))) {
        value = 0;
    } else if (door.asking) {
        // coop-choosing: the question answered: its row as retail's helper takes it (row 0, its default, Cross alone; row 1 a Down
        // first, then Cross). Closed unanswered (the floor changed under it, the user went down): No.
        const int choice = ScriptPromptChoice(g_who) < 0 ? 1 : ScriptPromptChoice(g_who);

        if (choice == 1 && !door.down_sent) {
            door.down_sent = true;
            value = 0x4000; // (Down)
        } else {
            door.asking = false;
            door.choice = choice;
            std::fprintf(stderr, "coop: %s back-half door's question answered %s on the user's screen, beside the game" "\n",
                         PickerName(g_who), choice == 0 ? "yes" : "no");
            std::fflush(stderr);
        }
    }
    if (count > 0) {
        DoorSetInt(stack, value);
    }
    return 1;
}

// coop-choosing: _SET_MES_CURSOR (window, row): a row set on the user's message is its question (ScriptChoicePrompt), once.
int DoorExtMesCursor(RS_STACKDATA *stack, int count) {
    auto     value = [](const RS_STACKDATA *at) { return at->type == RS_FLOAT ? (int) at->f : at->i; };
    DoorRun &door = g_doors[g_who - 1];

    if (count >= 2 && value(stack + 1) >= 0 && !door.asking && door.choice < 0 && ScriptChoicePrompt(g_who)) {
        door.asking = true;
        door.down_sent = false;
    }
    return 1;
}

// coop-choosing: _GET_APAD and _GET_PADON beside the game: the stick and the held buttons at rest (the user's own prompt reads them).
int DoorExtRest(RS_STACKDATA *stack, int count) {
    for (int i = 0; i < count; i++) {
        if (stack[i].type == RS_PTR) {
            stack[i].p->i = 0;
            stack[i].p->f = 0.0f;
        }
    }
    return 1;
}

int DoorExtMesState(RS_STACKDATA *stack, int count, int value) {
    if (count >= 2) {
        DoorSetInt(stack + 1, value);
    }
    return 1;
}
int DoorExtMesComplete(RS_STACKDATA *stack, int count) { return DoorExtMesState(stack, count, 1); }
int DoorExtMesWait(RS_STACKDATA *stack, int count) { return DoorExtMesState(stack, count, 0); }
int DoorExtMesClosed(RS_STACKDATA *stack, int count) { return DoorExtMesState(stack, count, 0); }

// coop-xiaogap (Jep's rc1 playtest, 11-13: P2 as Xiao at a gap was told Xiao is needed and asked to swap): a character spot (a slot
// named chr<N>_..., e.g. Xiao's gap chr1_0, programs 350/351 in every dungeon, 301/302 on Divine Beast Cave B8; Osmond's chr5_, 375;
// the Cross help of Goro's, Ruby's and Ungaga's switches, chr2_/chr3_/chr4_, 360-370) asks retail's _GET_NOW_USER_ID, which reads
// UserStatus->cur_chara: the game's player, never the one who pressed. Its run beside the game answers with its user's member, and
// keeps the rest of the script on the user: the jump's _SET_WORLD_COORD in the run's own frame, its _SET_NPC_POS(-1) on the user's
// body (retail's GetWorldPos math), its camera reset on the user's camera; the jump's cutscene (one scene engine, the game's) is
// stepped as nothing, its waits and sounds kept. These handlers refuse in any run that is not a spot's.
bool SpotRun() {
    return g_who >= 1 && g_who <= kMaxPlayers && g_doors[g_who - 1].spot;
}

float SpotFloat(const RS_STACKDATA *at) {
    return at->type == RS_FLOAT ? at->f : (float) at->i;
}

int SpotExtUserId(RS_STACKDATA *stack, int count) {
    if (!SpotRun()) {
        return DoorExtRefused(stack, count);
    }
    if (count > 0) {
        // G15: a member's switch or spot answers as that member for anyone by game.coop_member_spots_any (coop_combat.cpp MemberSpotUser).
        const DoorRun &door = g_doors[g_who - 1];

        DoorSetInt(stack, MemberSpotUser(door.event != nullptr ? door.event->script_no : -1, door.member));
    }
    return 1;
}

int SpotExtHelp(RS_STACKDATA *stack, int count) {
    if (!SpotRun()) {
        return DoorExtRefused(stack, count);
    }
    if (count > 0) {
        DoorSetInt(stack, g_doors[g_who - 1].help ? 1 : 0);
    }
    return 1;
}

// _SET_WORLD_COORD (x, y, z, rx, ry, rz): retail's SetWorldCoord, into the run's frame; anything else as a door's (stepped as nothing).
int SpotExtWorldCoord(RS_STACKDATA *stack, int count) {
    if (!SpotRun()) {
        return DoorExtQuiet(stack, count);
    }
    BodyScope user(PlayerSlot(g_who)); // (R3 lane D, Jep 11-28: a door run's handler, inside StepDoor: its user's body)
    DoorRun &door = g_doors[g_who - 1];

    if (count == 6) {
        door.world_pos[0] = SpotFloat(stack);
        door.world_pos[1] = SpotFloat(stack + 1);
        door.world_pos[2] = SpotFloat(stack + 2);
        door.world_pos[3] = 1.0f;
        door.world_rot[0] = SpotFloat(stack + 3);
        door.world_rot[1] = SpotFloat(stack + 4);
        door.world_rot[2] = SpotFloat(stack + 5);
        door.world_rot[3] = 0.0f;
        sceVu0UnitMatrix(door.world_local);
        sceVu0RotMatrixY(door.world_local, door.world_local, door.world_rot[1]);
        sceVu0CopyVector(door.world_local[3], door.world_pos);
        door.wl = 1;
        door.jumping = true; // (from here the user is the script's: held till the run ends)

        // the jump's look: her arc to where the program will put her (SpotLanding, in this frame)
        if (float land[3]; kSpotJumpLook == kJumpArc && SpotLanding(door.event->script_no, land)) {
            sceVu0FVECTOR to = {land[0], land[1], land[2], 1.0f};

            sceVu0ApplyMatrix(door.arc_to, door.world_local, to);
            if (g_who >= 2) {
                sceVu0CopyVector(door.arc_from, CurBody().pos);
            } else {
                sceVu0CopyVector(door.arc_from, CharaMain.pos);
            }
            door.arc_from[3] = door.arc_to[3] = 1.0f;
            door.arc = true;
            door.arc_tick = 0;
            std::fprintf(stderr, "coop: player %d's character spot jumps from (%.0f %.0f %.0f) to (%.0f %.0f %.0f) over %d ticks beside the game\n", g_who,
                         door.arc_from[0], door.arc_from[1], door.arc_from[2], door.arc_to[0], door.arc_to[1], door.arc_to[2], kSpotJumpTicks);
            std::fflush(stderr);
        }
    } else {
        door.wl = 0;
    }
    return 1;
}

// _SET_NPC_POS (-1, x, y, z): the user's body put at the point in the run's frame (retail's GetPosition + SetPosition).
int SpotExtNpcPos(RS_STACKDATA *stack, int count) {
    if (!SpotRun() || count < 4 || (stack->type == RS_FLOAT ? (int) stack->f : stack->i) != -1) {
        return DoorExtRefused(stack, count);
    }
    BodyScope user(PlayerSlot(g_who)); // (R3 lane D, Jep 11-28: a door run's handler, inside StepDoor: its user's body)
    DoorRun      &door = g_doors[g_who - 1];
    sceVu0FVECTOR at = {SpotFloat(stack + 1), SpotFloat(stack + 2), SpotFloat(stack + 3), 1.0f};

    if (door.wl != 0) {
        sceVu0ApplyMatrix(at, door.world_local, at);
    }
    if (g_who >= 2) {
        sceVu0CopyVector(CurBody().pos, at);
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        if (CurBody().chara != nullptr && CurBody().chara->frame != nullptr) { // coop-xiaogap2: her run goes on with her copy gone (her body unloaded)
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->SetPosition(CurBody().pos);
        }
    } else {
        CharaMain.SetPosition(at);
        sceVu0CopyVector(CharaMain.pos, at);
    }
    if (door.moving) { // coop-xiaogap2: the jump over, the body's own motion again
        door.moving = false;
        door.cam = false;
        SpotJumpPoseEnd(g_who);
    }
    door.landed = true;
    std::fprintf(stderr, "coop: player %d's character spot puts its user at (%.0f %.0f %.0f) beside the game\n", g_who, at[0], at[1], at[2]);
    std::fflush(stderr);
    return 1;
}

// _RESET_CAMERA_ANGLE (yaw): retail's end-of-script camera reset (btsysscript's), on the user's camera: asked here, done at the run's end.
int SpotExtCamera(RS_STACKDATA *stack, int count) {
    if (!SpotRun()) {
        return DoorExtRefused(stack, count);
    }
    if (count >= 1) {
        DoorRun &door = g_doors[g_who - 1];

        door.cam_reset = true;
        door.cam_yaw = SpotFloat(stack);
        SpotCameraReset(g_who, door, true); // (the twin's: at the ask)
    }
    return 1;
}

// coop-pt3xiao (Jep 12-01: "the camera also takes a second to adjust after the cutscene which makes it kind of jump at the end"): retail's
// BtSystemScriptEnd does the reset as the script ends, where the body has landed: angle and follow point set, then Step(-1), the eye put
// at once behind the user. This did it at the ask (the body not yet put across for a gap) and without the Step(-1): the play camera eased
// for a second from the jump's start side after the cutscene's camera let go. Every player's own camera.
// DC_COOP_MUTATE=spot_cam_eased (twin): set at the ask, eased, as before.
void SpotCameraReset(int player, DoorRun &door, bool at_ask) {
    if (!door.cam_reset || at_ask != Mutated("spot_cam_eased")) {
        return;
    }
    door.cam_reset = false;
    BodyScope user(PlayerSlot(player));
    CCameraFollow *camera = player >= 2 ? CoopCameraObject() : &MainCamera__4;
    CCharacter    *body = player >= 2 ? (CCharacter *) CurBody().chara : &CharaMain;
    sceVu0FVECTOR  pos;
    sceVu0FVECTOR  ref;

    if (camera == nullptr || body == nullptr) {
        return;
    }
    body->GetPosition(pos);
    body->GetRotation(ref);
    float angle = ref[1] + door.cam_yaw;

    if (!(angle <= PI_SHORT)) {
        angle -= TWO_PI;
    }
    camera->SetAngleSoon(angle);
    camera->SetFollow(pos[0], pos[1] + 16.0f - 3.0f, pos[2]);
    if (!at_ask) {
        camera->Step(-1);
        // coop-xiaogapcam (Jep 12-03, 6c: "the 1 frame camera jump after xiao jumps across the gap"): players 2-6's body camera is
        // stepped by its own follow (StepPartnerCamera) later in the same tick, which keeps where the body last stood (the take-off):
        // with its follow point already put at the landing it saw no cut, took the whole gap as one tick's walk and looked 7 times
        // that far ahead (DunMoveChara's lead), so the frame drawn then showed the eye eased toward a point some 900 past her; its
        // cut came a tick later. Its next step is now a cut, as its return from any event is. Player 1's is the game's own camera.
        // DC_COOP_MUTATE=spot_cam_uncut (twin): no cut asked, as before.
        if (player >= 2 && !Mutated("spot_cam_uncut")) {
            PartnerCameraCutNext();
        }
    }
    std::fprintf(stderr, "coop: player %d's character spot resets the camera %s: angle %.3f, follow (%.0f %.0f %.0f)\n", player,
                 at_ask ? "at the ask (eased)" : "at the run's end", angle, pos[0], pos[1], pos[2]);
}

// _GET_OBJHDL_POS / _ROT (world, the run's handles): retail's own.
int SpotExtObjPos(RS_STACKDATA *stack, int count) {
    return SpotRun() ? EdEventScript.ext_func_table[1034](stack, count) : DoorExtRefused(stack, count);
}
int SpotExtObjRot(RS_STACKDATA *stack, int count) {
    return SpotRun() ? EdEventScript.ext_func_table[1035](stack, count) : DoorExtRefused(stack, count);
}

// The jump's cutscene set-up and its end, stepped as nothing (pointer answers 0: _LOAD_SYNC's loop ends at once).
int SpotExtScene(RS_STACKDATA *stack, int count) {
    return SpotRun() ? DoorExtRest(stack, count) : DoorExtRefused(stack, count);
}

// coop-xiaogap2 (Jep 11-18, option B2): the gap's cutscene beside the game. Read off the disc (d01-d07 programs 350/351, B8's
// 301/302), it is two things: her jump motion (c04bjump.cfg: motion 300, frames 21-77 at 0.3 a tick, 186 ticks) put on the user's
// body by _LOAD_CHARA(-1) and played by an action sequence from the run's frame origin, and a camera rig (c04bjcam.cfg: one bone and
// its camera keys, the same frames) whose motion flies the event's camera. World half, every copy in lockstep: the run's own steps
// record the set-up (below), the user's body plays the real jump (SpotJumpPose, in place of coop-xiaogap's arc), so every player
// sees her jump. Draw half, the jumper's copy alone: the rig stepped privately to the run's tick and its camera shown for that
// copy's draw only (SpotJumpCamera, coop_camera.cpp's CoopViewChoose; the view and projection put back after the draw).
// DC_COOP_MUTATE=gap_arc (twin): none of it, coop-xiaogap's arc as before.
bool GapScene() {
    return SpotRun() && !Mutated("gap_arc");
}

const char *SpotString(const RS_STACKDATA *at) {
    return at->type == RS_STR && at->s != nullptr ? at->s : "";
}

// The body a player's spot run moves (coop-six6: players 2-6 the body in scope's, the run steps in its user's BodyScope).
CCharacter *SpotBody(int player) {
    return player == 1 ? &CharaMain : player >= 2 && player <= kMaxPlayers ? (CCharacter *) CurBody().chara : nullptr;
}

// The jump's pack on each body. Player 1's body (CharaMain, game state) takes its motions in pinned arenas, one address on every
// copy, carried by the state set as the chest pose pack is (coop_opener.cpp LoadPosePack); the partner's body is each copy's own
// object (loaded again at a state set's apply), so its motions sit in heap memory of its own and are put on again whenever the
// body has lost them (SpotJumpPose). The jumper's camera rig has a heap pack of its own (draw only).
constexpr std::size_t kGapPackBytes = 384u * 1024;
constexpr int         kGapQuads = 0x10000;
const char            kGapPackArena = 0;
const char            kGapModelArena = 0;

struct GapPack {
    u_char        *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    char           file[64] = {};
};
GapPack g_gap_pack[kMaxPlayers + 1]; // [1] player 1's body (pinned), [2..6] players 2-6's bodies (heap; coop-six6), [0] the jumper's camera rig (heap)
COOP_LOCAL(g_gap_pack, "this copy's loaded jump packs (heap models, the camera rig's: presentation)");

bool GapPackRead(GapPack &p, const char *file, bool pinned) {
    if (p.pack == nullptr) {
        p.pack = pinned ? ArenaBlock(&kGapPackArena, kGapPackBytes) : new (std::align_val_t{64}) u_char[kGapPackBytes];
        p.model = pinned ? ArenaBlock(&kGapModelArena, static_cast<std::size_t>(kGapQuads) * 16)
                         : new (std::align_val_t{64}) u_char[static_cast<std::size_t>(kGapQuads) * 16];
    }
    p.arena.base = p.model;
    p.arena.buffer = p.model;
    p.arena.used = 0;
    p.arena.limit = kGapQuads;
    // (pinned: read again at each jump, every copy alike, as the run's _LOAD_CHARA step reads it; heap: once per file)
    if (!pinned && file[0] != '\0' && std::strncmp(p.file, file, sizeof p.file) == 0) {
        return true;
    }

    int size = 0;

    if (file[0] == '\0' || LoadFile((char *) file, reinterpret_cast<u_int *>(p.pack), &size) == 0 || size <= 0 || size > (int) kGapPackBytes) {
        std::fprintf(stderr, "coop-gapjump: cannot load %s\n", file);
        p.file[0] = '\0';
        return false;
    }
    std::snprintf(p.file, sizeof p.file, "%s", file);
    return true;
}

// Player 1's pinned jump arena if it is live on this copy (made here, or brought by a state set), never made by asking.
const u_char *GapPinnedModel() {
    const u_char *found = nullptr;

    ArenaForEach(
        [](const void *owner, unsigned char *start, std::size_t, void *context) {
            if (owner == &kGapModelArena) {
                *static_cast<const u_char **>(context) = start;
            }
        },
        &found);
    return found;
}

// The body's events read from the cfg (its two foot sounds) are added once more at each load: the copies a load repeats go.
void DropRepeatedEvents(CCharacter *body) {
    for (int i = 0; i < CHARA_EVENT_MAX; i++) {
        CHARA_EVENT &a = body->event[i];

        for (int j = 0; j < i && a.frame >= 0; j++) {
            const CHARA_EVENT &b = body->event[j];

            if (b.frame == a.frame && b.kind == a.kind && b.no == a.no && b.motion_no == a.motion_no) {
                a.no = -1;
                a.frame = -1;
                break;
            }
        }
    }
}

// _LOAD_CHARA(-1, cfg)'s world half: the jump's motions on the user's body (every copy, on the same tick).
bool LoadGapMotions(int player, const DoorRun &door) {
    CCharacter *body = SpotBody(player);

    if (body == nullptr || body->frame == nullptr || door.body_cfg[0] == '\0' || player < 1 || player > kMaxPlayers) {
        return false;
    }
    if (door.stand_in) { // coop-v03pt2-g16: Xiao's motions go on her stand-in (coop_party.cpp GapStandIn), never on another member's body
        return true;
    }

    GapPack &p = g_gap_pack[player];

    if (!GapPackRead(p, door.scene_file, player == 1)) {
        return false;
    }
    body->LoadPackData(reinterpret_cast<u_int *>(p.pack), const_cast<char *>(door.body_cfg), &p.arena, &p.arena);
    DropRepeatedEvents(body);
    // (a body's motion never moves a camera: the world half touches no view)
    for (tagMOTION_TYPE *set : body->motion) {
        if (set != nullptr && set != &body->motion_type) {
            set->state.camera = nullptr;
        }
    }
    std::fprintf(stderr, "coop-gapjump: player %d's body takes %s of %s (%d quadwords)\n", player, door.body_cfg, door.scene_file, p.arena.used);
    return true;
}

// The body's pose through the jump, read from the run's tick alone (before the body's Step: motionDrive for player 1, the partner's
// step for player 2): the jump's motion at frame start + speed * tick, held on its last frame.
void SpotJumpPose(int player, CCharacter *body) {
    if (player < 1 || player > kMaxPlayers || body == nullptr || body->frame == nullptr || Mutated("gap_arc")) {
        return;
    }

    const DoorRun &door = g_doors[player - 1];

    if (!door.on || !door.spot || !door.moving || door.motion < 0 || door.landed) {
        // A body left on the jump's motion with no jump running (a join's or a resync's session reset turns the run off,
        // KeyPickResetForSession, and the state set then brings the body as it stood mid-jump): its own motion again, every copy
        // alike (the motion is told by where its keys live: the jump pack's arena). DC_COOP_MUTATE=gap_pose_kept (twin): left on it.
        int             at = -1;
        tagMOTION_TYPE *on = body->motion_no >= 0 ? body->GetMotionParam(body->motion_no, &at, nullptr, nullptr, nullptr) : nullptr;
        const u_char   *model = on == nullptr || on == &body->motion_type ? nullptr : player == 1 ? GapPinnedModel() : g_gap_pack[player].model;
        const u_char   *keys = on != nullptr ? reinterpret_cast<const u_char *>(on->motion_info) : nullptr;

        if (keys != nullptr && model != nullptr && keys >= model && keys < model + static_cast<std::size_t>(kGapQuads) * 16 && !Mutated("gap_pose_kept")) {
            std::fprintf(stderr, "coop-gapjump: player %d's body was left on the jump's motion %d with no jump running: its own motion again\n", player,
                         body->motion_no);
            SpotJumpPoseEnd(player);
        }
        return;
    }

    if (door.stand_in) { // coop-v03pt2-g16: the user's own body keeps its own motion, hidden (the stand-in plays the jump)
        return;
    }

    int             index = -1;
    tagMOTION_TYPE *set = body->GetMotionParam(door.motion, &index, nullptr, nullptr, nullptr);

    if (set == nullptr || set->motion_info == nullptr || index < 0) {
        // (a state set's apply loaded the partner's body again without them: put on again, the pose from the run's tick)
        if (!LoadGapMotions(player, door)) {
            return;
        }
        set = body->GetMotionParam(door.motion, &index, nullptr, nullptr, nullptr);
        std::fprintf(stderr, "coop-gapjump: player %d's body had lost the jump's motions at tick %d: put on again\n", player, door.motion_tick);
        if (set == nullptr || set->motion_info == nullptr || index < 0) {
            return;
        }
    }

    const MOTION_INFO &info = set->motion_info[index];
    const float        time = std::min((float) info.start + info.speed * (float) door.motion_tick, (float) info.end - 0.01f);

    body->motion_no = door.motion;
    body->motion_flags = 2;
    body->motion_speed = -1.0f;
    set->state.motion_no = index;
    set->state.playing_no = index;
    set->state.blending = 0;
    set->state.blend = 0.0f;
    set->state.time = time;

    if (static const bool trace = TestEnvOn("DC_COOP_TEST_GAP_TRACE"); trace) {
        sceVu0FVECTOR at = {0.0f, 0.0f, 0.0f, 1.0f};
        sceVu0FVECTOR zero = {0.0f, 0.0f, 0.0f, 1.0f};

        // (the centre of all her bones, as the last step left them: it travels with the jump while the body stands)
        CFrame *stack[256];
        int     n = 0;
        int     bones = 0;

        stack[n++] = body->frame->child;
        while (n > 0) {
            CFrame *f = stack[--n];

            if (f == nullptr) {
                continue;
            }
            sceVu0FVECTOR w;

            f->GetWorldPosition(w, zero);
            for (int k = 0; k < 3; k++) {
                at[k] += w[k];
            }
            bones++;
            if (n < 254) {
                stack[n++] = f->brother;
                stack[n++] = f->child;
            }
        }
        for (int k = 0; k < 3 && bones > 0; k++) {
            at[k] /= (float) bones;
        }
        std::fprintf(stderr, "coop-gapjump: player %d tick %d motion %d time %.2f body (%.1f %.1f %.1f) turn %.3f bone (%.1f %.1f %.1f)\n", player,
                     door.motion_tick, door.motion, time, body->pos[0], body->pos[1], body->pos[2], door.body_rot, at[0], at[1], at[2]);
    }
}

// The jump over (landed, or its run stopped): the body's own motion again, as the game picks it.
void SpotJumpPoseEnd(int player) {
    BodyScope user(PlayerSlot(player)); // (R3 lane D, Jep 11-28: the player's own body; every read below is a body's, player >= 2)

    if (Mutated("gap_arc")) {
        return;
    }
    if (player == 1) {
        CharaMain.motion_no = BtActStatus.motion_no;
        CharaMain.motion_flags = 4;
        BtActStatus.main_motion = -1; // (motionDrive puts the game's motion on again)
    } else if (player >= 2 && CurBody().chara != nullptr) {
        PlayMotion(0, 4);
    }
}

// The user's body stood where _ASQ_SET_POS / _ASQ_SET_ROT put it (the run's frame origin, the frame's turn), every tick of the jump.
void SpotJumpPlace(int player, const DoorRun &door) {
    sceVu0FVECTOR at;

    std::memcpy(at, door.body_pos, sizeof at);
    at[3] = 1.0f;
    if (player >= 2) {
        if (CurBody().chara == nullptr || CurBody().chara->frame == nullptr) {
            sceVu0CopyVector(CurBody().pos, at); // (her copy gone: her body unloaded; her place still the run's)
            return;
        }
        sceVu0CopyVector(CurBody().pos, at);
        CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
        CurBody().chara->frame->SetPosition(CurBody().pos);
        CurBody().chara->frame->SetRotation(0.0f, door.body_rot, 0.0f);
        CurBody().chara->SetPosition(CurBody().pos);
        CurBody().chara->SetRotation(0.0f, door.body_rot, 0.0f);
    } else if (player == 1) {
        CharaMain.SetPosition(at);
        sceVu0CopyVector(CharaMain.pos, at);
        CharaMain.SetRotation(0.0f, door.body_rot, 0.0f);
    }
}

void SpotFramePoint(const DoorRun &door, const RS_STACKDATA *at, float *out) {
    sceVu0FVECTOR p = {SpotFloat(at), SpotFloat(at + 1), SpotFloat(at + 2), 1.0f};
    sceVu0FMATRIX m;

    if (door.wl != 0) {
        std::memcpy(m, door.world_local, sizeof m);
        sceVu0ApplyMatrix(p, m, p);
    }
    sceVu0CopyVector(out, p);
    out[3] = 1.0f;
}

float SpotFrameTurn(const DoorRun &door, float y) {
    y += door.wl != 0 ? door.world_rot[1] : 0.0f;
    if (y > PI_SHORT) {
        y -= TWO_PI_SHORT;
    }
    if (y < -PI_SHORT) {
        y += TWO_PI_SHORT;
    }
    return y;
}

// The set-up's steps (each refuses in any other run, as SpotExtScene): recorded in the run, then stepped as nothing.
int SpotExtSceneStep(RS_STACKDATA *stack, int count) {
    if (!SpotRun()) {
        return DoorExtRefused(stack, count);
    }
    BodyScope user(PlayerSlot(g_who)); // (R3 lane D, Jep 11-28: a door run's handler, inside StepDoor: its user's body)
    if (!GapScene()) {
        return DoorExtRest(stack, count);
    }

    DoorRun &door = g_doors[g_who - 1];

    switch (g_door_ext_now) {
        case 32: // _SET_CURRENT_DIR (dir)
            if (count >= 1) {
                std::snprintf(door.scene_file, sizeof door.scene_file, "%s", SpotString(stack));
            }
            break;
        case 33: // _LOAD_CHR_FILE (file)
            if (count >= 1) {
                const std::size_t n = std::strlen(door.scene_file);

                std::snprintf(door.scene_file + n, sizeof door.scene_file - n, "%s", SpotString(stack));
            }
            break;
        case 35: // _LOAD_CHARA (-1, cfg): the user's body
            if (count >= 2 && (int) SpotFloat(stack) == -1) {
                std::snprintf(door.body_cfg, sizeof door.body_cfg, "%s", SpotString(stack + 1));
                LoadGapMotions(g_who, door);
            }
            break;
        case 41: // _LOAD_SCENE (0, cfg): the camera rig (loaded on the jumper's copy as it is drawn)
            if (count >= 2) {
                std::snprintf(door.rig_cfg, sizeof door.rig_cfg, "%s", SpotString(stack + 1));
            }
            break;
        case 43: // _SYNC_SCENE_CAMERA
            door.cam = true;
            break;
        case 46: // _RELEASE_SCENE_CAMERA
            door.cam = false;
            break;
        case 73: // _SET_SCENE_POS (0, x, y, z)
            if (count >= 4) {
                SpotFramePoint(door, stack + 1, door.scene_pos);
            }
            break;
        case 75: // _SET_SCENE_ROT (0, rx, ry, rz)
            if (count >= 4) {
                door.scene_rot = SpotFrameTurn(door, SpotFloat(stack + 2));
            }
            break;
        case 602: // _ASQ_SET_POS (0, x, y, z)
            if (count >= 4) {
                SpotFramePoint(door, stack + 1, door.body_pos);
            }
            break;
        case 609: // _ASQ_SET_ROT (0, ry)
            if (count == 2) {
                door.body_rot = SpotFrameTurn(door, SpotFloat(stack + 1));
            }
            break;
        case 614: // _ASQ_MOTION_STOP (0, motion, speed, flags)
            if (count >= 2) {
                door.motion = (int) SpotFloat(stack + 1);
            }
            break;
        case 612: // _ASQ_MOTION_TRG (0): the sequence plays: the body to its place, the jump from its first frame
            if (door.motion >= 0 && door.body_cfg[0] != '\0') {
                door.moving = true;
                door.motion_tick = 0;
                door.arc = false; // (her real jump, not the arc)
                SpotJumpPlace(g_who, door);
                std::fprintf(stderr, "coop-gapjump: player %d's jump plays motion %d of %s at (%.0f %.0f %.0f) turned %.3f, camera rig %s %s\n", g_who,
                             door.motion, door.body_cfg, door.body_pos[0], door.body_pos[1], door.body_pos[2], door.body_rot, door.rig_cfg,
                             door.cam ? "synced" : "off");
                std::fflush(stderr);
            }
            break;
        default:
            break;
    }
    return DoorExtRest(stack, count);
}

bool SpotSceneStepExt(int id) {
    switch (id) {
        case 32:
        case 33:
        case 35:
        case 41:
        case 43:
        case 46:
        case 73:
        case 75:
        case 602:
        case 609:
        case 612:
        case 614:
            return true;
        default:
            return false;
    }
}

// (every ext the gaps' programs 350/351/352/301/302 reach in the seven dungeons, read from the disc 11-13, is handled here or above)
bool SpotSceneExt(int id) {
    switch (id) {
        case 3:   // _SET_RETURN_CODE
        case 14:  // _FINISH
        case 32:  // _SET_CURRENT_DIR
        case 33:  // _LOAD_CHR_FILE
        case 34:  // _LOAD_SYNC
        case 35:  // _LOAD_CHARA
        case 39:  // _CLEAR_EVENT_BUFF
        case 41:  // _LOAD_SCENE
        case 43:  // _SYNC_SCENE_CAMERA
        case 44:  // _ACTIVE_FILE_BUFFER
        case 46:  // _RELEASE_SCENE_CAMERA
        case 73:  // _SET_SCENE_POS
        case 75:  // _SET_SCENE_ROT
        case 426: // _SET_CAMERA_SPEED
        case 600: // _ASQ_INIT
        case 601: // _ASQ_SYNC_CHARA
        case 602: // _ASQ_SET_POS
        case 609: // _ASQ_SET_ROT
        case 612: // _ASQ_MOTION_TRG
        case 614: // _ASQ_MOTION_STOP
            return true;
        default:
            return false;
    }
}

// The door interpreter's table (shared by both players' runs): a door's steps, its message and the waits on it, the set-up stepped
// as nothing, a refusal's steps; anything else refused (or, a back-half door past its Yes, its commit: DoorExtRefused).
void DoorTables(int exts) {
    CoopTownCamReadForTest(); // coop-issuesweep (test hook, class (f)): a door run's camera reads logged too (a floor's door copies these)
    for (int i = 0; i < kDoorExts; i++) {
        DoorTable(i, (i == kExtSysMesInit && DoorExt(i)) || DoorQuietExt(i)                 ? &DoorExtQuiet
                     : i == kExtMesMake && DoorExt(i)                                          ? &DoorExtMessage
                     : i == kExtPadDown && DoorExt(i)                                          ? &DoorExtPadDown
                     : i == kExtMesComplete && DoorExt(i)                                      ? &DoorExtMesComplete
                     : i == kExtMesWait && DoorExt(i)                                          ? &DoorExtMesWait
                     : i == kExtMesClosed && DoorExt(i)                                        ? &DoorExtMesClosed
                     : i == kExtMesCursor && DoorExt(i)                                        ? &DoorExtMesCursor
                     : (i == kExtPadOn || i == kExtApad) && DoorExt(i)                         ? &DoorExtRest
                     : i < exts && (DoorExt(i) || (RefusalExt(i) && !Mutated("refusenone"))) ? EdEventScript.ext_func_table[i]
                                                                                             : &DoorExtRefused);
    }
    // coop-xiaogap: a character spot's steps (each refuses, or for the world frame stays quiet, in any other run).
    // DC_COOP_MUTATE=spot_old (twin): none of them; a spot is not run beside the game (Interact's old routing).
    if (Mutated("spot_old")) {
        return;
    }
    DoorTable(1060, &SpotExtUserId); // _GET_NOW_USER_ID
    DoorTable(1089, &SpotExtHelp);   // _CHECK_CHR_HELP
    DoorTable(kExtWorldCoord, &SpotExtWorldCoord);
    DoorTable(137, &SpotExtNpcPos);  // _SET_NPC_POS
    DoorTable(436, &SpotExtCamera);  // _RESET_CAMERA_ANGLE
    DoorTable(1034, &SpotExtObjPos); // _GET_OBJHDL_POS
    DoorTable(1035, &SpotExtObjRot); // _GET_OBJHDL_ROT
    for (int i = 0; i < kDoorExts; i++) {
        if (SpotSceneExt(i)) {
            DoorTable(i, SpotSceneStepExt(i) ? &SpotExtSceneStep : &SpotExtScene); // (coop-xiaogap2: the set-up recorded)
        }
    }
}

// A key door's script, beside the game, with the pick as its answer (see above).
bool StartDoorBeside(const PickEntry &entry) {
    CDungeonEventData &state = NowEventMan->event[Cur().slot];
    BodyScope          user(PlayerSlot(g_who)); // (R3 lane D, Jep 11-28: the picker's body, g_who, as KeyPickAnswer's scope names it)

    if (gameTask != GAME_TASK_PLAY || state.event != Cur().event || !state.enabled || state.hold == 0 || DoorOpening(Cur().slot)) {
        PickNote("Nothing to use it on now.");
        return false;
    }

    if (!Holds(PickPack(entry.shared), entry.item)) {
        PickNote("The item is gone.");
        return false;
    }

    DoorRun              &door = g_doors[g_who - 1];
    const RS_PROG_HEADER *prog = DoorProg();
    const int             exts = std::min(EdEventScript.ext_func_num, kDoorExts);

    DoorTables(exts);

    door.on = true;
    door.started = false;
    door.held = false;
    door.refusing = false;
    door.ura = std::strncmp(state.event->name, "ura", 3) == 0; // coop-choosing: a back-half door's item use (its unlock)
    door.action = 2;
    door.asking = false;
    door.down_sent = false;
    door.choice = -1;
    door.committed = false;
    door.slot = Cur().slot;
    door.event = state.event;
    door.item = entry.item;
    door.shared = entry.shared;
    door.ticks = 0;
    std::memset(door.handles, 0, sizeof door.handles);
    door.vm.ext_func(g_door_exts, kDoorExts);
    door.vm.stack = door.stack;
    door.vm.stack_num = kDoorStack;
    door.vm.stack_end = door.stack + kDoorStack;
    door.vm.call = door.call;
    door.vm.call_num = kDoorCalls;
    door.vm.call_end = door.call + kDoorCalls;
    door.vm.prog = const_cast<RS_PROG_HEADER *>(prog);
    door.vm.code = reinterpret_cast<char *>(door.vm.prog) + prog->code;

    std::printf("coop: %s key picker opens the key door at event %s (script %d) with item %d from %s, beside the game (task %d)\n",
                PickerName(g_who), state.event->name, state.event->script_no, entry.item,
                entry.shared ? "the party's pack" : "her own items", (int) gameTask);

    const char *why = nullptr;

    // Taken: while it opens its slot is off, as retail's script task held every other use of it (both players' Cross on it
    // would start its "locked" message as the game's task, and a picker there is spent). Its script switches it off at its end.
    if (StepDoor(door, &why)) {
        state.Stop();
        door.held = true;
        return true;
    }

    EndDoor(door, why);

    if (std::strcmp(why, "not wanted") == 0) {
        PickNote("Nothing happens.");
        return false;
    }

    return std::strcmp(why, "ended") == 0;
}

// coop-gateflow: a gate opened before this floor was built (the open-gate table, below) or before this copy came onto it (a late
// join: the lock off and the way out on came in the merge's state set, the doors as the floor was built, shut): its lock's script,
// at once, all its steps in this tick, so its doors stand open as the key left them: answered with the floor's key, which is not
// taken, and with no sound (its slide's 233 only quietened). Both copies alike where both build the floor. False when the lock's
// script is not a key door's or does not end.
int DoorExtQuiet(RS_STACKDATA *, int) {
    return 1;
}

// coop-choosing: a door's item use again at once and quietly (no sound, message or wait, nothing taken), all its steps in this tick:
// the back half's unlock on a floor built again (UraOpenTick). False when its script does not end.
bool ShowDoorUsed(int slot, int item) {
    COOP_LOCAL_FN(cache) static DoorRun quiet;
    COOP_LOCAL_FN(cache) static int (*exts_used[kDoorExts])(RS_STACKDATA *, int) = {};
    const RS_PROG_HEADER *prog = DoorProg();
    const int             exts = std::min(EdEventScript.ext_func_num, kDoorExts);

    if (prog == nullptr || NowEventMan == nullptr || NowEventMan->event[slot].event == nullptr) {
        return false;
    }
    for (int i = 0; i < kDoorExts; i++) {
        exts_used[i] = i == 807 || i == kExtSysMesInit || i == kExtMesMake || i == kExtMesCursor || DoorQuietExt(i) || RefusalExt(i) ? &DoorExtQuiet
                       : (i == kExtPadOn || i == kExtApad) && DoorExt(i)                                                        ? &DoorExtRest
                       : i == kExtPadDown && DoorExt(i)                                                                         ? &DoorExtPadDown
                       : i == kExtMesComplete && DoorExt(i)                                                                     ? &DoorExtMesComplete
                       : (i == kExtMesWait || i == kExtMesClosed) && DoorExt(i)                                                 ? &DoorExtMesWait
                       : i < exts && DoorExt(i)                                                                                 ? EdEventScript.ext_func_table[i]
                                                                                                                                : &DoorExtRefused;
    }
    quiet = DoorRun{};
    quiet.on = true;
    quiet.shown = true;
    quiet.slot = slot;
    quiet.event = NowEventMan->event[slot].event;
    quiet.item = item;
    quiet.shared = true;
    quiet.vm.ext_func(exts_used, kDoorExts);
    quiet.vm.stack = quiet.stack;
    quiet.vm.stack_num = kDoorStack;
    quiet.vm.stack_end = quiet.stack + kDoorStack;
    quiet.vm.call = quiet.call;
    quiet.vm.call_num = kDoorCalls;
    quiet.vm.call_end = quiet.call + kDoorCalls;
    quiet.vm.prog = const_cast<RS_PROG_HEADER *>(prog);
    quiet.vm.code = reinterpret_cast<char *>(quiet.vm.prog) + prog->code;

    const int   who = g_who;
    const char *why = nullptr;

    g_who = 1;
    while (StepDoor(quiet, &why) && quiet.ticks < 600) {
    }
    g_who = who;
    quiet.on = false;
    return why != nullptr && std::strcmp(why, "ended") == 0;
}

bool ShowGateOpen(int slot) {
    COOP_LOCAL_FN(cache) static DoorRun quiet;
    COOP_LOCAL_FN(cache) static int (*exts_quiet[kDoorExts])(RS_STACKDATA *, int) = {};
    CDungeonEventData    &lock = NowEventMan->event[slot];
    const RS_PROG_HEADER *prog = DoorProg();
    const int             exts = std::min(EdEventScript.ext_func_num, kDoorExts);

    if (prog == nullptr || lock.event == nullptr || !GateDoorScript(lock.event->script_no)) {
        return false;
    }

    for (int i = 0; i < kDoorExts; i++) {
        exts_quiet[i] = i == 807 || i == kExtSysMesInit || i == kExtMesMake || i == kExtMesCursor || DoorQuietExt(i) ? &DoorExtQuiet
                        : (i == kExtPadOn || i == kExtApad) && DoorExt(i)                  ? &DoorExtRest
                        : i == kExtPadDown && DoorExt(i)                                   ? &DoorExtPadDown
                        : i == kExtMesComplete && DoorExt(i)                               ? &DoorExtMesComplete
                        : (i == kExtMesWait || i == kExtMesClosed) && DoorExt(i)           ? &DoorExtMesWait
                        : i < exts && DoorExt(i)                                             ? EdEventScript.ext_func_table[i]
                                                                                             : &DoorExtRefused;
    }

    quiet = DoorRun{};
    quiet.on = true;
    quiet.shown = true;
    quiet.slot = slot;
    quiet.event = lock.event;
    quiet.item = LockKey(lock.event); // coop-gatekeyno
    quiet.shared = true;
    quiet.vm.ext_func(exts_quiet, kDoorExts);
    quiet.vm.stack = quiet.stack;
    quiet.vm.stack_num = kDoorStack;
    quiet.vm.stack_end = quiet.stack + kDoorStack;
    quiet.vm.call = quiet.call;
    quiet.vm.call_num = kDoorCalls;
    quiet.vm.call_end = quiet.call + kDoorCalls;
    quiet.vm.prog = const_cast<RS_PROG_HEADER *>(prog);
    quiet.vm.code = reinterpret_cast<char *>(quiet.vm.prog) + prog->code;

    const int   who = g_who;
    const char *why = nullptr;

    g_who = 1;
    while (StepDoor(quiet, &why) && quiet.ticks < 600) {
    }
    g_who = who;
    quiet.on = false;

    const bool ended = why != nullptr && std::strcmp(why, "ended") == 0;

    std::fprintf(stderr, "coop: gate open: its doors (event %s, script %d) put open at once on this copy (player %d): %s after %d steps\n",
                 lock.event->name, lock.event->script_no, coop::OwnPlayer().n(), ended ? "done" : why != nullptr ? why : "still going", quiet.ticks);
    std::fflush(stderr);
    return ended;
}

std::uint16_t g_bonedoor_buttons = 0; // coop-choosing: the bonedoor hook's presses on the game's pad (BoneDoorTestButtons)
COOP_LOCAL(g_bonedoor_buttons, "a test's hook (the bonedoor presses)");

// coop-choosing (Jep 11-12, ura: the back half of a floor). A floor's back half (UraDungeonMap, built with the floor) is reached by
// its door (an "ura" slot: program 200, or Moon Sea's 201): its item unlocks it (d01-d07's program 200: the window, a message,
// event flag 1; Moon Sea's plank, "ita", switches its door on), then a Cross on it asks retail's question and, on yes, plays the
// walk across and swaps the floor's map in place (_SET_URA_DUNGEON, GAME_TASK_URA_SWAP). In co-op:
// - the unlock is beside the game on the user's screen (StartDoorBeside, as any door) and lasts for every player: a table
//   (dungeon, floor) like the open gates', told to the other copy apart (CoopWorldsUraOpened), carried by a merge's snapshot
//   (UraOpenBytes) and put back on every build of that floor (UraOpenTick: the door's item use again, quietly, nothing taken);
// - the Cross: its question beside the game, on the user's screen only (UraDoorStart: the door's run, its message as the
//   user's prompt, the question its choice); No: nothing; Yes: at its scene's first step the run stops (committed) and every linked
//   copy splits on that tick (CoopWorldsUraEnter): the user's copy plays the scene alone, the script again as the game's task with
//   its question answered at once (UraEnterAgain), the others play on and are asked to come along.
// DC_COOP_MUTATE=ura_task (twin): a back-half door's script runs as the game's task for everyone, as before.
// coop-oilvisit (Jep 12-05, retail's rule shared within the visit): retail's unlock is an event flag every floor build clears, so it
// lasts one visit. Ours lasts while anyone is on its floor (an arriver there has it), and goes as nobody is on it any more: the floor
// keys' rule (RingLostGateKey: at a floor's start or a leave for town, one copy of a group says which go, every copy on that word's tick;
// UraVisitEnds), told to the copies apart. A floor built while its word is due waits for it before the unlock is put on (word_due).
namespace {

struct UraOpen {
    std::int16_t script[8][128]; // the unlocking door's script + 1 (0: locked)
    std::int16_t item[8][128];   // the item it took
    std::int16_t word_due;       // coop-oilvisit: 1 while the word on the unlock of the floor this copy starts is due (UraVisitEnds)
    std::int16_t unused;
};

UraOpen g_ura_open{};
COOP_CARRIED(g_ura_open, "ura open", "whole: the back halves unlocked");
int     g_ura_applied_build = -1; // the floor build the unlock was last put on (or made on: UraUnlocked)
COOP_LOCAL(g_ura_applied_build, "this copy's: the floor build it last put the unlock on (NetplayFloorBuilds counts this copy's builds)");

// coop-joinmap (Jep's v0.3 playtest 12-05, B14 of Dran's Cave: "When P1 joins P2 in B14, it loads the same floor, I think, but doesn't
// give P1 the explored map"). One floor, one state, whoever is on it. Retail keeps both halves of a floor in memory from its build
// (MainDungeonMap and UraDungeonMap, each with its mini map's cells and rooms found, its chests and its Atla balls). He came back
// onto B14 by the floor menu while she played its back half (she had walked its front and ridden the tram): his copy built the
// floor from her floor's random state (the same layout), but apart, in the other half, no merge came, so his build was fresh: no
// map of what she had walked, her opened chests closed again. And the other way: what he found apart in his half was undone when
// he later merged into hers (the merge goes by her state). Doors and keys used already go across (kWhatUra, kWhatGate), kills too
// (kWhatGain); the floor's own state did not. Now every copy on a floor tells the others apart on that floor (either half) what it
// has of it, both halves: a word at a time as it changes (kWhatFloorKeep), and all of it again when another player comes onto the
// floor. Each copy keeps what it heard of its floor (g_floor_keep, this build of it: its random state) and puts it on its build
// every tick (the union: a cell seen by anyone is seen, a chest opened by anyone is open, an Atla taken by anyone is gone).
// Monsters are each copy's (kills counted by kWhatGain). DC_COOP_MUTATE=floor_keep_off (twin): nothing told, as before.
struct FloorKeep {
    std::int32_t  dungeon = -1;
    std::int32_t  floor = -1;
    std::uint32_t build = 0; // the floor's build (the random state it was built from: NetplayFloorBuildRand)
    std::uint32_t bits[2][kFloorKeepWords] = {};
};
FloorKeep g_floor_keep{};
COOP_SHARED(g_floor_keep);
// What this copy has told of its floor (the sender's side: its own link's queue): a word's bits once, all again for a player new on it.
struct FloorTold {
    std::int32_t  key = -1;
    std::uint32_t build = 0;
    std::uint8_t  others = 0;
    std::uint32_t bits[2][kFloorKeepWords] = {};
};
FloorTold g_floor_told{};
COOP_LOCAL(g_floor_told, "this copy's link: what it has sent of its floor to the players apart on it");

CDungeonMap *KeepHalf(int half) {
    return half != 0 ? &UraDungeonMap : &MainDungeonMap;
}

// A half's state as words: 0-12 the mini map's 400 cells, 13 the rooms found, 14 the chests opened, 15 the Atla balls taken.
void KeepWords(const CDungeonMap &map, std::uint32_t out[kFloorKeepWords]) {
    for (int k = 0; k < kFloorKeepWords; k++) {
        out[k] = 0;
    }
    for (int i = 0; i < 400; i++) {
        out[i / 32] |= map.mask[i] != 0 ? 1u << (i % 32) : 0u;
    }
    for (int r = 0; r < 16; r++) {
        out[13] |= map.room_seen[r] != 0 ? 1u << r : 0u;
    }
    for (int b = 0; b < std::min<int>(map.box_num, 24); b++) {
        out[14] |= map.boxes[b].used != 0 && map.boxes[b].closed == 0 ? 1u << b : 0u;
    }
    for (int a = 0; a < std::min<int>(map.atra_num, 8); a++) {
        out[15] |= map.atra[a].used == 0 ? 1u << a : 0u;
    }
}

// The kept words on a half, as retail's own steps leave them (CheckMask; a chest's opening; an Atla's taking). How many things it put.
int KeepPut(CDungeonMap &map, const std::uint32_t bits[kFloorKeepWords]) {
    int put = 0;

    for (int i = 0; i < 400; i++) {
        if ((bits[i / 32] >> (i % 32) & 1u) != 0 && map.mask[i] == 0) {
            map.mask[i] = 1;
            put++;
        }
    }
    for (int r = 0; r < std::min<int>(map.room_num, 16); r++) {
        if ((bits[13] >> r & 1u) != 0 && map.room_seen[r] == 0) {
            map.room_seen[r] = 1;
            put++;
        }
    }
    for (int e = 0; e < 48; e++) {
        DUNGEON_EVENT &event = map.events[e];
        const int      i = event.index;

        if (event.kind == DNG_EVENT_TREASURE_BOX && i >= 0 && i < std::min<int>(map.box_num, 24) && (bits[14] >> i & 1u) != 0 && map.boxes[i].used != 0 &&
            map.boxes[i].closed != 0) {
            map.boxes[i].lid_angle = -30.0f; // (btitem's opening, _SET_IBOX_FINISH)
            map.boxes[i].closed = 0;
            event.kind = DNG_EVENT_NONE;
            put++;
        } else if (event.kind == DNG_EVENT_ATRA && i >= 0 && i < std::min<int>(map.atra_num, 8) && (bits[15] >> i & 1u) != 0 && map.atra[i].used != 0) {
            map.atra[i].used = 0; // (btitem's taking: the ball and its event gone; the Atla itself came by kWhatAtla)
            event.kind = DNG_EVENT_NONE;
            put++;
        }
    }
    return put;
}

void FloorKeepTick() {
    int dungeon = -1, floor = -1;
    if (mode != 3 /* GAME_MODE_DUNGEON */ || UserStatus == nullptr || !NetplayFloorBuilt(&dungeon, &floor)) {
        return;
    }
    const std::uint32_t build = NetplayFloorBuildRand();
    const FloorKeep    &keep = g_floor_keep;

    if (keep.dungeon == dungeon && keep.floor == floor && keep.build == build) {
        for (int half = 0; half < 2; half++) {
            if (const int put = KeepPut(*KeepHalf(half), keep.bits[half]); put > 0) {
                std::fprintf(stderr, "coop-floorkeep: dungeon %d floor %d's %s half: %d things the others found put on this copy's build\n", dungeon, floor,
                             half != 0 ? "back" : "front", put);
                std::fflush(stderr);
            }
        }
    }
}

// The sender's side, each tick on a floor after FloorKeepTick (its link's queue and its log alone: no game state): the players apart on
// this floor; one new to it hears all of it again; what it heard of the others is not told back.
void FloorKeepSend() {
    int dungeon = -1, floor = -1;

    if (mode != 3 /* GAME_MODE_DUNGEON */ || UserStatus == nullptr || !NetplayFloorBuilt(&dungeon, &floor)) {
        return;
    }
    const std::uint32_t build = NetplayFloorBuildRand();
    const FloorKeep    &keep = g_floor_keep;
    FloorTold          &told = g_floor_told;
    const int           key = dungeon * 256 + floor;

    if (told.key != key || told.build != build) {
        told = FloorTold{};
        told.key = key;
        told.build = build;
    }
    // (test hook DC_COOP_TEST_FLOOR_KEEP_QUIET=1: this copy tells nothing of its floor, the race's side where the other's word came first)
    static const bool  quiet = TestEnvOn("DC_COOP_TEST_FLOOR_KEEP_QUIET");
    const std::uint8_t others = Mutated("floor_keep_off") || quiet ? 0 : CoopWorldsOthersOnFloorBits(dungeon, floor);

    if ((others & ~told.others) != 0) {
        for (auto &half : told.bits) {
            for (std::uint32_t &word : half) {
                word = 0;
            }
        }
    }
    told.others = others;
    if (keep.dungeon == dungeon && keep.floor == floor && keep.build == build) {
        for (int half = 0; half < 2; half++) {
            for (int k = 0; k < kFloorKeepWords; k++) {
                told.bits[half][k] |= keep.bits[half][k]; // (heard: not told back)
            }
        }
    }

    std::uint32_t words[2][kFloorKeepWords];

    for (int half = 0; half < 2; half++) {
        KeepWords(*KeepHalf(half), words[half]);
    }
    // coop-mainreds1206 (test_six6's gate row, OUT OF SYNC at tick 60 in g_floor_keep, red since joinmap): a catch-up under way (its S..J, either
    // copy: the schedule's no-lockstep ticks; a joiner waiting to walk plays its own) plays one state, the source's, and the taker gets the
    // source's play by its replay. The taker took player 2's state at the floor-2 merge and, still counting her apart on its floor, told her
    // her own cell back as news; her copy kept it on arrival, outside the lockstep, in a table that holds only what was heard. What a copy
    // has in a catch-up is told to nobody (marked told), as the slots' Scan and the stats make no record then.
    // DC_COOP_MUTATE=floor_keep_catchup_told (twin): told, as before.
    const bool catching = NetplayNoLockstep() && !NetplayCatchWaitsToWalk() && !Mutated("floor_keep_catchup_told");

    for (int half = 0; catching && half < 2; half++) {
        for (int k = 0; k < kFloorKeepWords; k++) {
            told.bits[half][k] |= words[half][k];
        }
    }
    for (int half = 0; others != 0 && !catching && half < 2; half++) {
        for (int k = 0; k < kFloorKeepWords; k++) {
            if (const std::uint32_t fresh = words[half][k] & ~told.bits[half][k]; fresh != 0) {
                told.bits[half][k] |= fresh;
                CoopWorldsFloorKept(dungeon, floor, build, half, k, fresh);
            }
        }
    }

    // (DC_COOP_DEBUG: each half's state on this copy as it changes, the rows' measure: its cells seen as hex, words 0-12)
    if (CoopDebug()) {
        COOP_LOCAL_FN(log) static std::uint32_t said[2][kFloorKeepWords] = {};
        COOP_LOCAL_FN(log) static int           said_key = -1;

        for (int half = 0; half < 2; half++) {
            if (said_key == key && std::memcmp(said[half], words[half], sizeof said[half]) == 0) {
                continue;
            }
            std::memcpy(said[half], words[half], sizeof said[half]);
            char cells[13 * 8 + 1];
            int  seen = 0;

            for (int k = 0; k < 13; k++) {
                std::snprintf(cells + k * 8, 9, "%08x", (unsigned) words[half][k]);
                for (std::uint32_t w = words[half][k]; w != 0; w &= w - 1) {
                    seen++;
                }
            }
            std::fprintf(stderr, "coop-floorkeep: dungeon %d floor %d's %s half on this copy: %d cells seen %s, rooms %04x, chests opened %06x, Atla taken %02x\n",
                         dungeon, floor, half != 0 ? "back" : "front", seen, cells, (unsigned) words[half][13], (unsigned) words[half][14],
                         (unsigned) words[half][15]);
            std::fflush(stderr);
        }
        said_key = key;
    }
}

bool UraSlotIn(int dungeon, int floor) {
    return dungeon >= 0 && dungeon < 8 && floor >= 0 && floor < 128;
}

// The game's ext table entries the auto-answer replaces while its script asks (UraEnterAgain), and their own.
constexpr int kUraFaked[] = {kExtMesMake, kExtMesClose, kExtMesNextPage, kExtMesAutoSet, kExtMesTail, kExtMesPos, kExtMesSpeed,
                             kExtMesCursor, kExtMesComplete, kExtMesWait, kExtMesClosed, kExtPadDown, kExtPadOn, kExtApad};
int (*g_ura_saved[std::size(kUraFaked)])(RS_STACKDATA *, int) = {};
COOP_LOCAL(g_ura_saved, "this copy's code addresses (the ext table's own handlers kept aside)");
int (**g_ura_table)(RS_STACKDATA *, int) = nullptr;
COOP_LOCAL(g_ura_table, "a pointer to the ext table (this copy's address)");

void UraAutoOff() {
    if (g_ura_table == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < std::size(kUraFaked); i++) {
        g_ura_table[kUraFaked[i]] = g_ura_saved[i];
    }
    g_ura_table = nullptr;
    std::fprintf(stderr, "coop: back half: its question answered, the scene plays on this copy\n");
    std::fflush(stderr);
}

int UraAutoQuiet(RS_STACKDATA *, int) {
    return 1;
}
int UraAutoClose(RS_STACKDATA *, int) {
    UraAutoOff(); // (the question's helper closes its window last: its answer given, the table back)
    return 1;
}
int UraAutoComplete(RS_STACKDATA *stack, int count) {
    return DoorExtMesState(stack, count, 1);
}
int UraAutoZero(RS_STACKDATA *stack, int count) {
    return DoorExtMesState(stack, count, 0);
}
int UraAutoConfirm(RS_STACKDATA *stack, int count) {
    if (count > 0) {
        DoorSetInt(stack, 0x20); // (Cross at once: retail's default row, Yes)
    }
    return 1;
}

} // namespace

bool ShowDoorUsed(int slot, int item);

} // namespace

void UraUnlocked(int script, int item) {
    const int dungeon = selectMapNo;
    const int floor = UserStatus != nullptr ? (int) UserStatus->cur_floor : -1;

    if (!UraSlotIn(dungeon, floor) || g_ura_open.script[dungeon][floor] != 0) {
        return;
    }
    g_ura_open.script[dungeon][floor] = (std::int16_t) (script + 1);
    g_ura_open.item[dungeon][floor] = (std::int16_t) item;
    g_ura_applied_build = NetplayFloorBuilds(); // (this build has it already)
    std::fprintf(stderr, "coop: back half: dungeon %d floor %d unlocked by script %d (item %d) on this copy (player %d), %s\n", dungeon, floor, script,
                 item, coop::OwnPlayer().n(), CoopWorldsApart() ? "apart: told to the other copy" : "together");
    std::fflush(stderr);
    CoopWorldsUraOpened(dungeon, floor, script, item);
}

void UraOpenFromPeer(int dungeon, int floor, int script, int item) {
    // coop-oilvisit: script -1: its floor had nobody on it any more where the other heard (UraGone). Not while this copy is on that floor:
    // its visit's own (an unlock made since stays; its own leave or a floor's start says when it goes).
    if (script < 0 && UraSlotIn(dungeon, floor) && g_ura_open.script[dungeon][floor] != 0) {
        const bool here = mode == 3 /* GAME_MODE_DUNGEON */ && UserStatus != nullptr && selectMapNo == dungeon && UserStatus->cur_floor == floor;

        if (!here) {
            g_ura_open.script[dungeon][floor] = 0;
            g_ura_open.item[dungeon][floor] = 0;
        }
        std::fprintf(stderr, "coop: back half: dungeon %d floor %d: nobody on it on the other copy: %s\n", dungeon, floor,
                     here ? "kept (this copy is on it)" : "forgotten here too, its next visit needs the item again");
        std::fflush(stderr);
        return;
    }
    if (script < 0 || !UraSlotIn(dungeon, floor) || g_ura_open.script[dungeon][floor] != 0) {
        return;
    }
    g_ura_open.script[dungeon][floor] = (std::int16_t) (script + 1);
    g_ura_open.item[dungeon][floor] = (std::int16_t) item;
    std::fprintf(stderr, "coop: back half: dungeon %d floor %d unlocked on the other copy\n", dungeon, floor);
    std::fflush(stderr);
}

// coop-joinmap (tramrace): the half this copy rides to while its floor's half door runs as its own script (a back-half door, an "ura"
// event's script: the question, the ride, the swap, the fade in), from the half it set out from; -1 when none runs.
int HalfDoorRideTo() {
    COOP_LOCAL_FN(own) static int from = -1;
    bool                           runs = false;

    if (mode == 3 /* GAME_MODE_DUNGEON */ && UserStatus != nullptr && NowEventMan != nullptr && BtEventInfo.running_script_no >= 0) {
        for (const CDungeonEventData &data : NowEventMan->event) {
            if (data.event != nullptr && data.event->script_no == BtEventInfo.running_script_no && std::strncmp(data.event->name, "ura", 3) == 0) {
                runs = true;
                break;
            }
        }
    }
    if (!runs) {
        from = -1;
        return -1;
    }
    from = from < 0 ? (BtUraDongeon != 0 ? 1 : 0) : from;
    return 1 - from;
}

// coop-floorkeep2 (test_arrivals' his-arrival-before-her-hello row, OUT OF SYNC at tick 180 in g_floor_keep alone, ~1 run in 5 on main;
// 11-29, 12-05): the table holds only what this copy heard, and a teller keeps nothing of what it tells. Apart on B1, player 1 told
// player 2 its start cell; when that word reached her before she heard him on the floor (the race), she never told hers back: her table
// held the cell, his none, and both took it into Matataki, where his arrival merged them into one lockstep (a summed table, two values).
// A floor's table is of the floor this copy is on: every mode end (NetplayModeEnded: leaving a floor, a catch-up's or resync's load) drops
// it, on every copy alike, as the floor's build key; a player new on a floor hears all of it again (FloorKeepSend).
// DC_COOP_MUTATE=floor_keep_left_kept (twin): kept, as before.
void FloorKeepModeEnded() {
    FloorKeep &keep = g_floor_keep;

    if (keep.dungeon < 0 || Mutated("floor_keep_left_kept")) {
        return;
    }
    std::fprintf(stderr, "coop-floorkeep: dungeon %d floor %d (build %08x) left: what this copy heard of it dropped\n", keep.dungeon, keep.floor,
                 (unsigned) keep.build);
    keep = FloorKeep{};
}

const char *FloorKeepFromPeer(int dungeon, int floor, std::uint32_t build, int half, int word, std::uint32_t bits) {
    int        map = -1, on = -1;
    const bool built = NetplayFloorBuilt(&map, &on);

    // (this copy's floor alone, the build the other's is: a word of another floor, or of a build before this one, is old news)
    if (mode != 3 /* GAME_MODE_DUNGEON */ || UserStatus == nullptr || selectMapNo != dungeon || UserStatus->cur_floor != floor ||
        (built && NetplayFloorBuildRand() != build) || half < 0 || half > 1 || word < 0 || word >= kFloorKeepWords) {
        return "not this copy's floor (or its build): left";
    }
    FloorKeep &keep = g_floor_keep;

    if (keep.dungeon != dungeon || keep.floor != floor || keep.build != build) {
        keep = FloorKeep{};
        keep.dungeon = dungeon;
        keep.floor = floor;
        keep.build = build;
    }
    keep.bits[half][word] |= bits;
    return built ? "kept, put on this build" : "kept, put on the build as it lands";
}

unsigned char *UraOpenBytes(std::size_t *size) {
    *size = sizeof g_ura_open;
    return reinterpret_cast<unsigned char *>(&g_ura_open);
}

// Each tick on a floor: once a build of a floor in the table (a rebuild, a late joiner's own build, a floor come back to), its
// unlocking door's item use again, quietly (nothing taken, no sound or message): its flag and switches as the unlock left them.
void UraOpenTick() {
    if (mode != 3 /* GAME_MODE_DUNGEON */ || UserStatus == nullptr || NowEventMan != &DngEventMan) {
        return;
    }
    const int dungeon = selectMapNo;
    const int floor = UserStatus->cur_floor;
    int &applied_build = g_ura_applied_build;

    COOP_TEST_JOB_RESET(applied_build, -1, "job_gate_kept");
    if (!UraSlotIn(dungeon, floor) || g_ura_open.script[dungeon][floor] == 0 || applied_build == NetplayFloorBuilds() || !CoopPlainPlay() ||
        g_ura_open.word_due != 0) {
        return; // (coop-oilvisit: word_due: whether its visit goes on is said first, UraVisitEnds)
    }
    applied_build = NetplayFloorBuilds();

    const int script = g_ura_open.script[dungeon][floor] - 1;

    for (int i = 0; i < 96; i++) {
        CDungeonEventData &data = DngEventMan.event[i];

        if (data.event != nullptr && data.event->script_no == script) {
            const bool done = ShowDoorUsed(i, g_ura_open.item[dungeon][floor]);

            std::fprintf(stderr, "coop: back half: dungeon %d floor %d was unlocked before: its door (event %s, script %d) put unlocked on this build: %s (hold %d: %s)\n",
                         dungeon, floor, data.event->name, script, done ? "done" : "not done", (int) data.hold,
                         data.hold == 0 ? "no item wanted, its question only" : "an item wanted");
            std::fflush(stderr);
            return;
        }
    }
}

// coop-oilvisit: the word on one floor's unlock, on every copy on its tick: a = 1 kept (someone is on it: only the floor this copy starts
// is said so), 0 gone; b = dungeon << 8 | floor; c = the unlocking script + 1 it was said of.
namespace {

void ApplyUraGone(int player, const NetCommand &command, std::int64_t tick) {
    const int  dungeon = command.b >> 8, floor = command.b & 0xFF;
    const bool here = mode == 3 /* GAME_MODE_DUNGEON */ && UserStatus != nullptr && selectMapNo == dungeon && UserStatus->cur_floor == floor;

    g_ura_open.word_due = here ? 0 : g_ura_open.word_due;
    if (!UraSlotIn(dungeon, floor) || g_ura_open.script[dungeon][floor] != (std::int16_t) command.c) {
        return;
    }
    if (command.a == 1) {
        std::fprintf(stderr, "coop: back half: dungeon %d floor %d kept: a player is on it (player %d's word) [link tick %lld]\n", dungeon, floor, player, (long long) tick);
        std::fflush(stderr);
        return;
    }
    const int script = g_ura_open.script[dungeon][floor] - 1;

    g_ura_open.script[dungeon][floor] = 0;
    g_ura_open.item[dungeon][floor] = 0;
    std::fprintf(stderr, "coop: back half: dungeon %d floor %d forgotten: nobody is on it any more, its next visit needs the item again (player %d's word) [link tick %lld]\n",
                 dungeon, floor, player, (long long) tick);
    std::fflush(stderr);
    CoopWorldsUraOpened(dungeon, floor, -1, script); // (told to the copies apart, as its unlock was)
}
[[maybe_unused]] const bool g_ura_gone_handler = (NetplaySetCommandHandler(kCmdUraGone, ApplyUraGone), true);
COOP_CONST(g_ura_gone_handler, "a message handler's id, set once at the start");

} // namespace
