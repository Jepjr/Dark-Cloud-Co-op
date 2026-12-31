// netplay_stateset.cpp: the state set's glue: the carried parts, a resync's take, the snapshot's extras and its apply.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/coop_roles.hpp"
#include "coop/coop_steps.hpp" // coop-v04-steps
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"
#include "coop/snapshot.hpp"
#include "data/data_read.hpp" // coop-splitoverlay: DataReadPackRecordsTake / Put
#include "render/gs_state.hpp" // coop-v03pt2-chests2: MGPortCutInterpolation
#include "nowload.hpp"         // coop-resyncspread: the held frame's card

namespace netplay_internal {

// A tick the host's state may be taken on: on a floor under control, no script under way (so the script VM's heap holds
// nothing the snapshot would need), no menu over the floor. coop-snapjoin: or in a town or a building, walking (no scene,
// no menu, no door under way).
// menu_ok (coop-snapjoin: the host held a menu open and never took it, opening resync log 2026-10-25): a menu open is
// allowed, a scene still is not (the menu's state is the game's globals, in the set; a scene's script is on the heap).
// DC_NETPLAY_TEST_SNAP_MENU=1 (tests): every tick counts as a menu open (the strict test never passes).
bool SnapshotQuietTick(const CatchRef &cx, PeerIx px, bool menu_ok) {

    // coop-pt1111e (Jep's 11-11 playtest item 6: OUT OF SYNC in the mayor's house, P2 following P1 in as his talk went on): a talk
    // with a villager a quest adds choices to (the mayor's "Do you have any supplies?") opens Chronicle's dialog framework, whose
    // session was the process's heap alone: a set taken in it gave the taker the talk with no session (her talk ended on her first
    // replayed tick, or her copy crashed in its window). The sessions now ride with the set as data (kExtraDialog, each choice bound
    // again by its id: dialog::ReadSessions), so the take goes mid-conversation, no wait. Only a choice nothing can bind again (a
    // quest's Scene::Choice not declared by Builder::Choice; its quest says so as it is made, "quests: LINT") holds the take, said
    // loudly: with today's quests none (x-talk-follow -Unbound proves the guard).
    if (SendsState(cx) && cx.s.take_due) {
        std::string missing;

        if (!dc::dialog::SessionsRebindable(missing)) {
            COOP_LOCAL_FN(log) static std::string said;

            if (said != missing) {
                said = missing;
                std::fprintf(stderr, "catchup: LINT: the take waits: dialog choice '%s' binds to nothing on another copy (declare it: Builder::Choice or a resolver)\n",
                             missing.c_str());
            }
            return false;
        }
    }

    // coop-parkedjoin: not while a player has a room event of their own open (the mayor's closet): it cannot go to another copy. The one who joins
    // waits till it is read. DC_NETPLAY_MUTATE=take_own_room_event (twin): taken with it open, as before.
    const bool own_event = CoopTownOwnRoomEventOpen() && !NetplayMutated("take_own_room_event");

    if (SendsState(cx)) {
        NetplayTestEventHold(own_event && cx.s.take_due); // (a test hook)
    }
    if (own_event) {
        return false;
    }

    if (mode == GAME_MODE_EDIT) {
        // coop-scenejoin: or a room's scene under way (its script's state is in the set: the VM's pinned arena), so her
        // merge goes into his scene (CoopWorldsSceneTakeOk). A talk still waits. coop-exitscene: a town's event outdoors too
        // (CoopWorldsTownSceneTakeOk: his scene as he came back from the dungeon).
        // (coop-stage4 4e part 1: his talk too, indoors and out: CoopWorldsTalkTakeOk)
        // coop-soakfix3: or his pause (Start in his walk: the town's ED_MODE_RETURN_MENU_WALK, a room's ED_IN_MODE_PAUSE, 5), which
        // he may sit in for as long as he likes: its state is the town's globals (the mode, the pause's dim), no script, no menu
        // pack, and linked both copies step his retail pause as they would after the take.
        const bool paused = (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_RETURN_MENU_WALK : CoopTownIndoorMode() == 5);
        // coop-soakfix3: or his fishing (ED_MODE_FISHING, from the fishing board's script, Norune's event 11), which he may sit in for
        // good: a place checkpoint's join (no fallback) waited till he quit. Its state is the decomp's (the line, the fish, the
        // bobber: editloop3's and fish.cpp's globals, in the set); his pad steps it on every copy as it would linked.
        const bool fishes = EdInteriorFlag == 0 && ::GameMode == ED_MODE_FISHING;
        const bool walks = paused || fishes ||
                           (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_WALK || (::GameMode == ED_MODE_EVENT && CoopWorldsTownSceneTakeOk()) ||
                                                     (::GameMode == ED_MODE_TALK && CoopWorldsTalkTakeOk())
                                               : CoopTownIndoorWalks() || (CoopTownIndoorMode() == 4 && CoopWorldsSceneTakeOk()) ||
                                                     (CoopTownIndoorMode() == 3 && CoopWorldsTalkTakeOk()));
        // (coop-stage4 4d: his Georama too: its editor is the game's globals, in the set, and both copies step it once linked)
        const bool menu = EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU_INIT || ::GameMode == ED_MODE_MENU || CoopGeoramaCarries() : CoopTownIndoorP1Menu();

        // coop-houseblack (Jep's 2026-11-04 pack 8 playtest: he came out of a house to her in town and his screen stayed black
        // 4+ minutes, her copy's "the place checkpoint's join waits for a quiet frame (mode 2, task 401)" every 10 s): gameTask
        // is the dungeon's; no town code sets or reads it, so in a town it is whatever the dungeon left. She had gone back to
        // town by Circle at the floor menu (coop-gateflow), mid the gate's script: GAME_TASK_SCRIPT_RUN for good, never quiet,
        // and a place checkpoint's take has no fallback. A town goes by its own mode alone.

        return walks || (menu_ok && (walks || menu));
    }
    // coop-localfix: after the menu's wait, a knocked-out host's change screen too (its state is the game's globals, as a
    // menu's): the replay from tick 0 it fell back to parted the copies (P1 knocked out alone as she arrived, 2026-10-26).
    if (menu_ok && mode == GAME_MODE_DUNGEON && (gameTask == GAME_TASK_DEAD || gameTask == GAME_TASK_DEAD_CHANGE_CHARA || gameTask == GAME_TASK_CHARA_SELECT_LOOP) && BtEventMode == 0) {
        return true;
    }
    // coop-b1lesson: or the floor's opening scene she joins (CoopWorldsSceneJoining: its script's state is in the set, the
    // VM's arena, since coop-scenejoin), so her copy takes it mid-scene and plays the rest with this one.
    if (mode == GAME_MODE_DUNGEON && BtEventMode != 0 && (CoopPlainPlay() || gameTask == GAME_TASK_SCRIPT_RUN) && CoopWorldsSceneJoining() == 1) {
        return true;
    }
    // coop-joinfix (LAN playtest 2026-10-30, item 37a: she joined his B4 during its skeleton scene and stayed black through all
    // of it, the take waiting for its end): after the menu's wait, any scene under way on a floor (a system script, not the
    // floor's arrival walk-in) too, for a join from the title as for the opening scene's join above: her copy takes it mid-scene
    // and plays the rest with his (Jep's rule: a player joining the other's scene sees it with them). DC_NETPLAY_MUTATE=
    // scene_holds_join (twin): the take waits for the scene's end, as before.
    // coop-soakfix3: or the event's item choice (SCRIPT_ITEM_SELECT: "use an item" at a door or an altar), which he may sit in: the
    // script's own state, as the scene's. DC_NETPLAY_MUTATE=message_holds_join (twin): it waits, as before.
    const bool scene_task = CoopPlainPlay() || gameTask == GAME_TASK_SCRIPT_RUN ||
                            (gameTask == GAME_TASK_SCRIPT_ITEM_SELECT && !NetplayMutated("message_holds_join"));

    if (menu_ok && mode == GAME_MODE_DUNGEON && BtEventMode != 0 && scene_task &&
        (BtEventInfo.running_script_no != 100 || CoopWorldsArrivalPlaysScene())) {
        return true;
    }
    // coop-soakfix3 (soak seed 26111134: the host's R2 took him into the first-person view, task 10, and he stood in it with no
    // input left; the take waited past 60 s for a quiet frame, the joiner black throughout, against Jep's rule that a join never
    // waits): the first-person view is play under his control, its state the dungeon's globals (viewMode__2, viewAngleH__2 and
    // the camera, all in the set), no script on the heap, so it is as quiet as GAME_TASK_PLAY. DC_NETPLAY_MUTATE=eye_holds_join
    // (twin): only GAME_TASK_PLAY, as before.
    // So too retail's pause (GAME_TASK_PAUSE, Start; coop_pause's own per-player pause, when on, leaves the task at play): its
    // holds (driveStepHold, CMonUnitHold, CEffectHold) are the dungeon's globals.
    // And the floor's message waits he may sit in until his Cross: a system message (SYSMES_WAIT), his gate key's or attachment's
    // pickup (GATE_KEY_LOOP, ATTACH_LOOP: retail's world tasks, opt7 not yet local), Atla refused (ATRA_REFUSE_WAIT), the
    // revival's (REVIVE_WAIT, REVIVE_DONE). Linked play runs each of them on every copy in lockstep, so a set taken in one gives
    // the joiner what a pair already linked steps; their state is the dungeon's globals and the game's arenas. (Party defeated,
    // DEAD_GAMEOVER, ends the floor: not here.) DC_NETPLAY_MUTATE=message_holds_join (twin): they wait, as before (3 minutes).
    const bool message = (gameTask == GAME_TASK_SYSMES_WAIT || gameTask == GAME_TASK_GATE_KEY_LOOP || gameTask == GAME_TASK_ATTACH_LOOP ||
                          gameTask == GAME_TASK_ATRA_REFUSE_WAIT || gameTask == GAME_TASK_REVIVE_WAIT || gameTask == GAME_TASK_REVIVE_DONE) &&
                         !NetplayMutated("message_holds_join");
    const bool plays = CoopPlainPlay() || (CoopEyePlay() && !NetplayMutated("eye_holds_join")) ||
                       (gameTask == GAME_TASK_PAUSE) || message;

    return mode == GAME_MODE_DUNGEON && plays && BtEventMode == 0 &&
           ((BtGameModeFlag == BT_GAME_MODE_PLAY) || menu_ok);
}

// coop-snapjoin (Jep, 2026-10-25: "just request a snapshot be sent when the second player changes zones"): a join or a
// merge in a town or a building goes by the host's state set too, as on a floor, not by a replay from the checkpoint.
// coop-bldgsnap: inside a building too. The joiner's fault after an apply in the mayor's house (EditInLoop's talk step,
// CObject::GetDistance on a null talker, o-opening-resync -Step house-after) was the port's interior loop's own statics
// (port/src/edit_in.cpp: its phase, character and camera pointers, the room's parts) left out of the state set: in it now
// (snapshot-allow.txt).
// coop-joinload (Jep 11-11): a first join no longer comes here: it loads in town apart (JoinLoad). This is the merges' way and
// the one join exception's (a rejoin onto the floor that player dropped from, beside player 1).
bool SnapshotJoinHere() {
    return mode == GAME_MODE_DUNGEON ||
           (mode == GAME_MODE_EDIT);
}

// coop-joinfix test hook (DC_COOP_TEST_SCENE_AT_JOIN=N, n-debug-start -Kind floorscene; item 37a): the host on a floor, as a join
// from the title begins (the catch-up's start), runs the floor's system script N by the game's own debug-event way
// (GAME_TASK_DEBUG_RUN_EVENT), so the join's state set comes while a scene is under way. Logs the scene's start and end.
int g_test_scene_state = 0; // TestSceneAtJoin's: 0 waiting, 1 asked, 2 running, 3 done
COOP_LOCAL(g_test_scene_state, "a test's hook or line (this copy's)");
} // namespace netplay_internal
namespace {

void TakeCamera(CameraState &out, CCameraFollow &camera) {
    camera.GetPos(out.pos);
    camera.GetRef(out.ref);
    std::memcpy(out.follow, camera.follow, sizeof out.follow);
    out.distance = camera.distance;
    out.height = camera.height;
    out.next_angle = camera.next_angle;
    out.angle = camera.angle;
    out.follow_on = camera.follow_on;
}

void PutCamera(CameraState in, CCameraFollow &camera) {
    camera.SetPos(in.pos);
    camera.SetRef(in.ref);
    std::memcpy(camera.follow, in.follow, sizeof camera.follow);
    camera.distance = in.distance;
    camera.height = in.height;
    camera.next_angle = in.next_angle;
    camera.angle = in.angle;
    camera.follow_on = in.follow_on;
}

// The host's state for a resync: the random generator, where it is, pad 2's member and its SaveData,
// which holds the party status, the inventory, the towns and the story.
// coop-carried (root-cause analysis 2026-10-30, cause 6; Jep approved): state the lockstep's checksum reads that the save does
// not hold, declared once. Each part has its hash (what the checksum adds), its take (its bytes, appended to a resync's state
// by the host) and its put (what each copy does with the host's bytes after the resync's load). Items 2 (a setting changed
// mid-link looped resyncs: settings checked, never resent) and 38 (a resync inside a building reloaded the town's gate: the
// place not carried) were each one part missing; a part added here is checked and carried together.
// R2 (Jep 11-26): the parts are the co-op state registry's blocks with a carried part (coop_state.hpp), registered below with
// the state set's extras; their order numbers keep the wire's and the checksum's order the list had.
// The settings both copies must share (config.hpp): the joiner takes the host's into its config.json, as at a join.
std::uint32_t SettingsPartHash() {
    return NetplaySettingsHash();
}
void SettingsPartTake(std::vector<unsigned char> &out) {
    NetplayHello hello{};

    NetplayHelloSettings(hello);
    const auto *bytes = reinterpret_cast<const unsigned char *>(&hello);
    out.insert(out.end(), bytes, bytes + sizeof hello);
}
void SettingsPartPut(const unsigned char *data, std::size_t size) {
    NetplayHello host{}, mine{};

    if (g_link.player.host() || (g_link.player != coop::PlayerNum{2} && NetplayMutated("resync_player_2_alone")) || size != sizeof host) { // sixlint: the twin's old pair (coop-starfirstlink: every joiner)
        return;
    }
    std::memcpy(&host, data, sizeof host);
    NetplayHelloSettings(mine);
    if (NetplayHelloSettingsDiffer(mine, host)) {
        NetplayHelloAdopt(host);
        std::fprintf(stderr, "netplay: carried: the host's settings taken (settings hash %08x now)\n", NetplaySettingsHash());
    }
}

// coop-settings: every player's own options (g_player_options), as every copy runs them.
std::uint32_t OwnOptionsPartHash() {
    std::uint32_t hash = 2166136261u;

    for (const std::uint8_t row : g_player_options) {
        hash = (hash ^ row) * 16777619u;
    }
    return hash;
}
void OwnOptionsPartTake(std::vector<unsigned char> &out) {
    out.insert(out.end(), g_player_options, g_player_options + coop::kMaxPlayers);
}
void OwnOptionsPartPut(const unsigned char *data, std::size_t size) {
    if (size == sizeof g_player_options) {
        std::memcpy(g_player_options, data, size);
    }
}

// coop-p3join (test_p3join's rejoin: OUT OF SYNC at tick 60, the registry's one difference netplay.cpp:g_player_names[0]): every player's
// profile name (g_player_names, kCmdProfileName), as every copy shows them. Each copy sends its own name only while the table's differs from
// it, so a fresh copy joining by a resync (a pair's rejoin after a quit or a drop) never heard the host's: the host's own row was set by an
// earlier link. A resync carries the save and these parts, never the state set's raw blocks: carried now, as the own options are.
// DC_NETPLAY_MUTATE=names_not_carried (twin): not carried, as before.
std::uint32_t ProfileNamesPartHash() {
    std::uint32_t hash = 2166136261u;

    if (NetplayMutated("names_not_carried")) {
        return hash;
    }
    for (const auto &row : g_player_names) {
        for (const char c : row) {
            hash = (hash ^ (unsigned char) c) * 16777619u;
        }
    }
    return hash;
}
void ProfileNamesPartTake(std::vector<unsigned char> &out) {
    if (NetplayMutated("names_not_carried")) {
        return;
    }
    const auto *bytes = reinterpret_cast<const unsigned char *>(g_player_names);

    out.insert(out.end(), bytes, bytes + sizeof g_player_names);
}
void ProfileNamesPartPut(const unsigned char *data, std::size_t size) {
    if (size != sizeof g_player_names) {
        return;
    }
    std::memcpy(g_player_names, data, size);
    for (int p = 0; p < coop::kMaxPlayers; p++) {
        g_player_names[p][16] = '\0';
        if (g_player_names[p][0] != '\0' && !NetplayMutated("names_from_hello")) {
            g_known_names[p] = g_player_names[p]; // (kept for while apart, as ApplyProfileName keeps them)
        }
    }
}

// The place inside a town: the building both stand in (the save's load is the town's), gone back into on the first walk.
std::uint32_t PlacePartHash() {
    return mode == GAME_MODE_EDIT && EdInteriorFlag != 0 ? (std::uint32_t) CoopWorldsInteriorId(EdInteriorName) : 0u;
}
void PlacePartTake(std::vector<unsigned char> &out) {
    char               name[32] = {};
    const std::int32_t id = (std::int32_t) PlacePartHash();

    if (id != 0) {
        std::snprintf(name, sizeof name, "%s", EdInteriorName);
    }
    const auto *bytes = reinterpret_cast<const unsigned char *>(&id);
    out.insert(out.end(), bytes, bytes + sizeof id);
    out.insert(out.end(), name, name + sizeof name);
}
void PlacePartPut(const unsigned char *data, std::size_t size) {
    std::int32_t id = 0;
    char         name[32] = {};

    if (size != sizeof id + sizeof name) {
        return;
    }
    std::memcpy(&id, data, sizeof id);
    std::memcpy(name, data + sizeof id, sizeof name);
    name[sizeof name - 1] = '\0';
    if (id > 0) {
        CoopWorldsResyncReenter(id, name);
    }
}

// coop-soakfix2 (the soak's apart seed 26111101, red 4 of 6: OUT OF SYNC at tick 60 after her house-exit merge, parts view and
// stages): Toan's last step (MainChara.move_info: landed, the ground under him) outlives a town's load, and EdMoveChara's next
// step reads it (a landed step's speed is scaled by that ground's normal). The merge's resync reloads the town on both copies,
// so each kept its own: her copy's Toan had last stood on the mayor's doorstep (normal y 0.868), his copy's on flat ground
// (1.0); Toan's first walk step after the load (link tick 39, his stick held) went 1.15 times as far on his copy. The stand
// warp then put Toan on one spot on both, but the town camera had already followed the two steps (its follow -771.40 against
// -772.54 at tick 40) and stayed apart. Whether a replay goes red is whether her copy's Toan last stood on the slope. The
// host's MainChara (static, never reloaded) is carried whole; the hash reads what the step reads, in a town.
// DC_NETPLAY_MUTATE=toan_step_own (twin): each copy keeps its own, as before.
std::uint32_t ToanStepPartHash() {
    if (mode != GAME_MODE_EDIT) {
        return 0u;
    }
    const MoveCheckInfo &mi = MainChara.move_info;
    std::uint32_t        hash = 2166136261u;
    const std::int32_t   landed = mi.landed;
    const float         *normal = mi.ground_poly.normal;

    for (const auto *p = reinterpret_cast<const unsigned char *>(&landed); p != reinterpret_cast<const unsigned char *>(&landed + 1); p++) {
        hash = (hash ^ *p) * 16777619u;
    }
    for (const auto *p = reinterpret_cast<const unsigned char *>(normal); p != reinterpret_cast<const unsigned char *>(normal + 3); p++) {
        hash = (hash ^ *p) * 16777619u;
    }
    return hash;
}
void ToanStepPartTake(std::vector<unsigned char> &out) {
    const auto *bytes = reinterpret_cast<const unsigned char *>(&MainChara.move_info);
    out.insert(out.end(), bytes, bytes + sizeof(MoveCheckInfo));
}
void ToanStepPartPut(const unsigned char *data, std::size_t size) {
    MoveCheckInfo host;

    if (size != sizeof host) {
        return;
    }
    std::memcpy(&host, data, sizeof host);
    const MoveCheckInfo &mine = MainChara.move_info;
    const bool           own = NetplayMutated("toan_step_own");

    if (mine.landed != host.landed || std::memcmp(mine.ground_poly.normal, host.ground_poly.normal, 3 * sizeof(float)) != 0) {
        std::fprintf(stderr, "netplay: carried: Toan's last step differs here (landed %d, ground normal y %.5f; the host's landed %d, %.5f): %s\n",
                     (int) mine.landed, mine.ground_poly.normal[1], (int) host.landed, host.ground_poly.normal[1],
                     own ? "kept its own (toan_step_own)" : "the host's taken");
    }
    if (!own) {
        std::memcpy(&MainChara.move_info, &host, sizeof host);
    }
}

// coop-repinfix1 (the soak's apart 1341 and leave 1047, PC-02 job 17 and PC-01: OUT OF SYNC at tick 60 after the merge's or
// the rejoin's resync, view then stages): the town's camera (MainCamera) outlives a town's load as each copy left it, and
// apart (or on a dropped player's new copy, fresh) the copies' cameras are not alike. EditInit only re-aims it (SetFollow
// 0 0 0, a step, SetAngleSoon), so it keeps each copy's own angle round the map's origin (eye 43.4 5 54.9 on his copy,
// 32.7 5 -61.9 on hers, both looking at 0 0 0), and the load's town event (128) copies it into EventCamera, which is the
// view until the event's _RESET_CAMERA puts the camera behind Toan alike on both. That is the event's first tick, so the
// view was apart only for ticks no checksum read, unless the event outlives a checksum tick: in the seeds, his random Start
// (a --jump start's DebugMode: EdEventMode's debug pause) held the event from link tick 33 to 66, over tick 60. The host's
// MainCamera is carried and put before the load (as the dungeon's MainCamera__4 in the header), so the load starts from
// one camera on every copy; the hash reads its eye and look-at in a town (what the view reads).
// DC_NETPLAY_MUTATE=town_camera_own (twin): each copy keeps its own, as before.
// coop-wave3: out of the sum (each player's camera is its own; the tick reads no view): carried still, so a load starts from the
// host's (DC_NETPLAY_MUTATE=cameras_summed: summed as before).
std::uint32_t TownCameraPartHash() {
    if (mode != GAME_MODE_EDIT || !NetplayMutated("cameras_summed")) {
        return 0u;
    }
    sceVu0FVECTOR eye_ref[2];
    std::uint32_t hash = 2166136261u;

    MainCamera.GetPos(eye_ref[0]);
    MainCamera.GetRef(eye_ref[1]);
    for (int v = 0; v < 2; v++) {
        for (const auto *p = reinterpret_cast<const unsigned char *>(eye_ref[v]); p != reinterpret_cast<const unsigned char *>(eye_ref[v] + 3); p++) {
            hash = (hash ^ *p) * 16777619u;
        }
    }
    return hash;
}
void TownCameraPartTake(std::vector<unsigned char> &out) {
    CameraState state{};

    TakeCamera(state, MainCamera);
    const auto *bytes = reinterpret_cast<const unsigned char *>(&state);
    out.insert(out.end(), bytes, bytes + sizeof state);
}
void TownCameraPartPut(const unsigned char *data, std::size_t size) {
    CameraState host;
    CameraState mine{};

    if (size != sizeof host) {
        return;
    }
    std::memcpy(&host, data, sizeof host);
    TakeCamera(mine, MainCamera);
    const bool own = NetplayMutated("town_camera_own");

    if (std::memcmp(&mine, &host, sizeof host) != 0) {
        std::fprintf(stderr, "netplay: carried: the town camera differs here (angle %.4f eye %.2f %.2f %.2f; the host's angle %.4f eye %.2f %.2f %.2f): %s\n",
                     mine.angle, mine.pos[0], mine.pos[1], mine.pos[2], host.angle, host.pos[0], host.pos[1], host.pos[2],
                     own ? "kept its own (town_camera_own)" : "the host's taken");
    }
    if (!own) {
        PutCamera(host, MainCamera);
    }
}
// The quests' progress as text, the quests registered first: the host registers them at a game's start or load or a copy's first
// talk, and a copy without them wrote its saved progress alone (no quest at its fresh stage), so two copies holding the same
// progress would read apart.
std::string QuestsText() {
    dc::quest::QuestHostSetup();
    return dc::quest::SaveJson();
}

// coop-pt1111e (coordinator, 11-11, after Jep's playtest item 6): the quests' progress (quest/framework.cpp: each quest's stage and
// variables, saved beside the save as its own JSON) is in no state set and was read by no checksum: a quest moved on one copy alone
// (a talk's choice that ran on one copy, a resync) parted the copies with no OUT OF SYNC to say so. Its text (SaveJson) is the part:
// hashed into the checksum, carried with a resync (LoadJson on every copy) and, with the state set, by its extra (SnapExtras).
std::uint32_t QuestsPartHash() {
    // (the moved progress alone: a quest at its first stage with no variables is as no progress, whether the copy registered it or not)
    std::string text = CoopWorldsQuestsMoved();

    // (the twin reads the progress as it first was, blind to every later move: a state file's saved checksum still matches)
    std::uint32_t     hash = 2166136261u;

    for (unsigned char c : text) {
        hash = (hash ^ c) * 16777619u;
    }
    return hash;
}
} // namespace
namespace netplay_internal {
void QuestsPartTake(std::vector<unsigned char> &out) {
    const std::string text = QuestsText();
    out.insert(out.end(), text.begin(), text.end());
}
void QuestsPartPut(const unsigned char *data, std::size_t size) {
    const std::string host(reinterpret_cast<const char *>(data), size);

    if (host != QuestsText()) {
        std::fprintf(stderr, "netplay: carried: the quests' progress differs here: the host's taken\n");
    }
    if (!dc::quest::LoadJson(host)) {
        std::fprintf(stderr, "netplay: carried: the host's quests' progress does not read (%zu bytes)\n", size);
    }
}
} // namespace netplay_internal
namespace {

// coop-rc2 (swapcombo (A) x a town merge's resync): each player's kept member (coop::g_member_of) and the floor's restore armed
// (g_member_restore_due), which the checksum reads. The snapshot's state set carries them (build\snapshot-allow.txt); a
// resync carries the save and these parts only, so a copy that kept a member apart (player 2's 1, on her floor) kept it
// across every resync while the host's said none: OUT OF SYNC 60 ticks after each one, 1312 resyncs in town
// (w-world-merge-town, -seen). Carried here, the host's on every copy.
std::uint32_t MembersPartHash() {
    std::uint32_t hash = 2166136261u;
    const auto   *bytes = reinterpret_cast<const unsigned char *>(coop::g_member_of);

    for (std::size_t i = 0; i < sizeof coop::g_member_of; i++) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    return (hash ^ (coop::g_member_restore_due ? 1u : 0u)) * 16777619u;
}
void MembersPartTake(std::vector<unsigned char> &out) {
    const auto *bytes = reinterpret_cast<const unsigned char *>(coop::g_member_of);

    out.insert(out.end(), bytes, bytes + sizeof coop::g_member_of);
    out.push_back(coop::g_member_restore_due ? 1 : 0);
}
void MembersPartPut(const unsigned char *data, std::size_t size) {
    if (size != sizeof coop::g_member_of + 1) {
        return;
    }
    if (std::memcmp(coop::g_member_of, data, sizeof coop::g_member_of) != 0) {
        std::fprintf(stderr, "netplay: carried: the players' kept members differ here: the host's taken\n");
    }
    // coop-memberowner: through the members' one writer (why net: the host's word, also none), one line for each that changes.
    for (int player = 0; player < coop::kMaxPlayers; player++) {
        int member = -1;

        std::memcpy(&member, data + player * sizeof member, sizeof member);
        coop::SetMember(player, coop::WireReader("the players' members", data, size).within(member, -1, 5, "member"), coop::MemberWhy::kNet);
    }
    coop::g_member_restore_due = data[sizeof coop::g_member_of] != 0;
}
// coop-meltdesync (x-dungeon-suite-gate-p1-menu's second round): the bag's melt timer (ItemVolumeStep), which the checksum reads
// (stage 2's parts). The snapshot's state set carries it (a global); a resync carries the save and these parts only. Apart, each
// copy's floor menu steps its own timer for as long as that copy sits in it (menu_dungeon.cpp DunEnterMenuLoop: LoopStep(60)
// each tick, retail's), so two players who meet again at a dungeon's entrance reach the merge's resync with two timers (6/15 here,
// 1/36 hers: 1255 ticks apart), and the first checksum after it (tick 60) said OUT OF SYNC. The whole timer is carried (its
// per-character slots feed CheckItemVolume), the host's on every copy. DC_NETPLAY_MUTATE=melt_uncarried (twin): not carried.
// (its hash: the three fields the checksum's stage 2 reads already, no more: the part adds no new compare)
std::uint32_t MeltPartHash() {
    std::uint32_t hash = 2166136261u;

    for (const std::uint32_t word : {(std::uint32_t) ItemVolumeStep.frame, (std::uint32_t) ItemVolumeStep.pending_volume, (std::uint32_t) ItemVolumeStep.enabled}) {
        hash = (hash ^ word) * 16777619u;
    }
    return hash;
}
void MeltPartTake(std::vector<unsigned char> &out) {
    const auto *bytes = reinterpret_cast<const unsigned char *>(&ItemVolumeStep);

    out.insert(out.end(), bytes, bytes + sizeof ItemVolumeStep);
}
void MeltPartPut(const unsigned char *data, std::size_t size) {
    if (NetplayMutated("melt_uncarried") || size != sizeof ItemVolumeStep) {
        return;
    }
    std::remove_cv_t<decltype(ItemVolumeStep)> host;

    std::memcpy(&host, data, sizeof host);
    std::fprintf(stderr, "netplay: carried: the melt timer here %d %d %d, the host's %d %d %d (frame, pending, on): %s\n", (int) ItemVolumeStep.frame,
                 (int) ItemVolumeStep.pending_volume, (int) ItemVolumeStep.enabled, (int) host.frame, (int) host.pending_volume, (int) host.enabled,
                 std::memcmp(&host, &ItemVolumeStep, sizeof host) != 0 ? "differs, the host's taken" : "alike");
    std::memcpy(&ItemVolumeStep, &host, sizeof host);
}
// The carried parts, in their order (the registry's blocks with a carried part).
const std::vector<const coop::state::Block *> &Carried() {
    COOP_LOCAL_FN(cache) static std::vector<const coop::state::Block *> carried;

    carried.clear();
    for (const coop::state::Block *b : coop::state::Blocks()) {
        if (b->carried_take != nullptr) {
            carried.push_back(b);
        }
    }
    return carried;
}
} // namespace
namespace netplay_internal {

constexpr std::size_t kCarriedMax = sizeof(Parts::carried) / sizeof(std::uint32_t);

// coop-replayseats: the carried parts' count and names, for the replay's compare (ReplaySumCompare)
int CarriedCount() {
    return (int) Carried().size();
}

const char *CarriedName(int i) {
    return i >= 0 && i < CarriedCount() ? Carried()[(std::size_t) i]->name : "?";
}

// coop-choosing (x-back-half -Away's desync, stage 0 apart with its camera, view and task alike): each carried part's hash.
void CarriedSay(const CatchRef &cx, long long frame, const std::uint32_t *each) {
    std::string line;
    char        one[48];
    float       partner_camera[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    if (CoopPartnerCamera(&partner_camera[3], partner_camera)) {
        std::fprintf(stderr, "netplay: this copy's partner camera at tick %lld: (%a %a %a) %a, rand %08x\n", frame, partner_camera[0], partner_camera[1],
                     partner_camera[2], partner_camera[3], (unsigned) PortRandState());
    }

    const auto &carried = Carried();

    for (std::size_t i = 0; i < carried.size() && i < kCarriedMax; i++) { // (as the checksum read them: Parts::carried)
        std::snprintf(one, sizeof one, "%s%s %08x", line.empty() ? "" : ", ", carried[i]->name, each[i]);
        line += one;
    }
    std::fprintf(stderr, "netplay: this copy's carried parts at tick %lld: %s\n", frame, line.c_str());
}

std::uint32_t CarriedHash(std::uint32_t *each) {
    const auto   &carried = Carried();
    std::uint32_t hash = 2166136261u;

    if (carried.size() > kCarriedMax) { // (Parts::carried's room: a part past it is summed, not said)
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "coop-state: LINT: %zu carried parts, room for %zu in the checksum's parts\n", carried.size(), kCarriedMax);
        }
    }
    for (std::size_t i = 0; i < carried.size(); i++) {
        const std::uint32_t one = carried[i]->carried_hash();

        if (each != nullptr && i < kCarriedMax) {
            each[i] = one;
        }
        hash = (hash ^ one) * 16777619u;
    }
    return hash;
}

// Appended to a resync's state: per part its name (16 bytes), its size (4) and its bytes; the header says where they begin.
void CarriedTake(std::vector<unsigned char> &state) {
    if (state.size() < sizeof(ResyncHeader)) {
        return;
    }
    const std::uint32_t at = (std::uint32_t) state.size();
    std::string         said;

    for (const coop::state::Block *part : Carried()) {
        std::vector<unsigned char> bytes;
        char                       name[16] = {};

        part->carried_take(bytes);
        std::snprintf(name, sizeof name, "%s", part->name);
        state.insert(state.end(), name, name + sizeof name);
        for (int i = 0; i < 4; i++) {
            state.push_back((unsigned char) (bytes.size() >> (8 * i)));
        }
        state.insert(state.end(), bytes.begin(), bytes.end());
        said += std::string(said.empty() ? "" : ", ") + part->name + " " + std::to_string(bytes.size());
    }
    std::memcpy(state.data() + offsetof(ResyncHeader, carried_at), &at, sizeof at);
    std::fprintf(stderr, "netplay: carried with the resync: %s bytes\n", said.c_str());
}

// Each part of a resync's state put back by its name, on both copies.
void CarriedPut(const std::vector<unsigned char> &state) {
    ResyncHeader header;

    if (state.size() < sizeof header) {
        return;
    }
    std::memcpy(&header, state.data(), sizeof header);

    std::size_t at = header.carried_at;

    while (at != 0 && at + 20 <= state.size()) {
        char          name[17] = {};
        std::uint32_t size = 0;

        std::memcpy(name, state.data() + at, 16);
        for (int i = 0; i < 4; i++) {
            size |= (std::uint32_t) state[at + 16 + i] << (8 * i);
        }
        at += 20;
        if (at + size > state.size()) {
            break;
        }
        for (const coop::state::Block *part : Carried()) {
            if (std::strcmp(part->name, name) == 0) {
                part->carried_put(state.data() + at, size);
            }
        }
        at += size;
    }
}

std::vector<unsigned char> TakeState(bool keep_stands) {
    ResyncHeader header{};

    header.rand = PortRandState();
    header.mode = mode;
    header.map_no = MapNo;
    header.local_map_no = LocalMapNo;
    header.select_map_no = selectMapNo;
    header.partner_choice = coop::g_own[coop::PlayerSlot(2)].choice; // (R3 S10: player 2's pick, as the apply's SetPick(1, ..) puts it)
    header.debug_mode = DebugMode;
    std::snprintf(header.cause, sizeof header.cause, "%s", keep_stands ? g_link.resync_cause : "checkpoint"); // coop-stable1
    // coop-stable1: the town's clock in every state, not the building checkpoint's alone: a town resync (a join with no
    // checkpoint, a desync's) left each copy its own NowTime, the town's next frame wrote it into the save's now_time, and the
    // pair parted on the save and on rand 27 ticks after the resync (w-town-apart p2cave: OUT OF SYNC at tick 60, a second
    // RESET at 187, 2026-10-25). DC_NETPLAY_MUTATE=own_town_clock (twin): each copy keeps its own, as before.
    header.building_time = NowTime;

    // R3 S7b item 3 (Jep 11-28): players 2-6's stands by one rule, one array (player 2's had fields and a rule of its own): the stand the group
    // set (a merge's, a seat's word back into its group), then, in a resync of a town outdoors, where the host shows the body now over it
    // (player 2's rule: the merge's word holds while the host is apart and shows nobody). DC_COOP_MUTATE=resync_stand_two_only (twin): players
    // 3-6's shown spot only with no stand set (their rule before; coop-samerules' seat_stands_not_carried twin kept: none of it).
    for (const coop::PlayerNum p : coop::Joiners()) { // coop-six6 (4h, S3)
        if (const coop::SpawnStand &stand = coop::SpawnStandFor(p); stand.set && !(PastFirstSeat(p) && coop::Mutated("seat_stand_own"))) {
            header.stands[p.slot()] = ResyncStand{1, stand.map, stand.arriver, {stand.pos[0], stand.pos[1], stand.pos[2]}, stand.yaw};
        }
    }

    // coop-mergestand: a resync in a town outdoors carries where everyone stands on the host now, so the town's reload puts them all
    // back: Toan always; players 2-6 where the host shows them (a desync's resync, a join while a stand-in walks with him), over any
    // stand. A checkpoint (keep_stands false) carries no spots: the host plays on from it, so a joiner's replay brings everyone where they
    // are.
    if (keep_stands) {
        float toan[3], toan_yaw;

        if (mode == GAME_MODE_EDIT && CoopTownToanStandForResync(toan, &toan_yaw)) {
            header.p1_set = 1;
            std::memcpy(header.p1_pos, toan, sizeof header.p1_pos);
            header.p1_yaw = toan_yaw;
            // coop-fx51c (w-world-split -Case merge-town on dun1-f1: her copy came into Matataki as his still played his arrival
            // from Wise Owl Forest, town mode 14; "the merge goes into it, both play the rest of it", the event's rest ended on
            // both in 5 ticks, then this stand put Toan back on the gate where the arrival had him mid-way, its ground event
            // fired, "town event 1 goes into a dungeon", and he left for the forest 10 ticks after the merge): a take inside a
            // town event carries no stand for Toan, so the event's own end places him on both copies, as the game's arrival
            // does. The others' go as before.
            if (::GameMode == ED_MODE_EVENT) {
                header.p1_set = 0;
                std::fprintf(stderr, "spawn: the state set is taken in a town event: no stand for Toan (the event's end places him)\n");
            }
            for (const coop::PlayerNum p : coop::Joiners()) {
                ResyncStand &one = header.stands[p.slot()];
                float        at[3], yaw = 0.0f;

                if ((PastFirstSeat(p) && one.set != 0 && coop::Mutated("resync_stand_two_only")) || (PastFirstSeat(p) && coop::Mutated("seat_stands_not_carried")) ||
                    !CoopTownStandForResync(p.n(), at, &yaw)) {
                    continue;
                }
                one = ResyncStand{1, MapNo, p.n(), {at[0], at[1], at[2]}, yaw}; // (arriver: the player itself, as player 2's was 2)
            }
            // A join with player 2 nowhere and no stand yet (the host's town was still loading at the link's start): spot 2 of Toan's as he
            // stands now, on every copy. coop-townstand: the town's pick (CoopTownSecondSpot: her ground, short of walls, off any town event's
            // ground: Queens' and Matataki's dungeon entries lay 100 from Toan at a debug start, and her first step there took her copy into the
            // dungeon alone). (sixlint: player 2's alone yet: its in-event wait and spot 2 at the load are PlaceAfterLoad's `hers`, S2b's)
            if (ResyncStand &hers = header.stands[1]; hers.set == 0 && !CoopWorldsPairApart()) {
                hers = ResyncStand{1, MapNo, 2, {0.0f, 0.0f, 0.0f}, toan_yaw};
                CoopTownSecondSpot(toan, toan_yaw, toan, hers.pos);
                // coop-soakfix3 (a join as he walked out of Wise Owl Forest into Matataki, his arrival a town event: her spot 2 was of his
                // place mid-way, on the forest gate's ground, wider there than her spot's tries; she stood on it through the event and
                // her first landing after it started town event 1, her copy off to the forest alone at link tick 40): inside a town event
                // her stand waits, as his does, for the event's end: spot 2 of Toan's then, on every copy (CoopTownStandAfterEvent).
                // DC_NETPLAY_MUTATE=her_stand_in_event (twin): spot 2 of his place mid-event, as before.
                // (DC_COOP_TEST_GATE_SPOT=1, test_join_in_arrival: the search from Toan's place mid-way, on the gate: where it lands)
                if (::GameMode == ED_MODE_EVENT && !NetplayMutated("her_stand_in_event")) {
                    hers.arriver = coop::kSpawnAfterEvent;
                    std::fprintf(stderr, "spawn: a join in a town event: player 2's stand waits for its end (spot 2 of Toan's then)\n");
                }
                std::fprintf(stderr, "spawn: a join with no stand: player 2 is to stand at spot 2 of Toan's (%.0f %.0f %.0f)\n", hers.pos[0], hers.pos[1],
                             hers.pos[2]);
            }
        }
    }
    header.game_clear = GameClearFlag;
    TakeCamera(header.cameras[0], MainCamera__4);
    std::memcpy(&header.event, &BtEventInfo, sizeof header.event);
    TakeCamera(header.cameras[1], SubCamera);
    header.sub_camera = NowCamera__3 == &SubCamera;
    header.menu_no = main_select_menu_no;
    std::snprintf(header.town, sizeof header.town, "%s", main_select_param);
    std::memcpy(header.render, (const void *) &mgRenderInfo, sizeof header.render);
    header.has_render = !NetplayMutated("own_view");
    header.stops[0] = all_stop;
    header.stops[1] = CCharacter::MotionStopFlag;
    header.stops[2] = CTextureAnime::stop_anime;
    header.stops[3] = CCamera::StopCamera;
    header.has_stops = !NetplayMutated("own_stops");
    header.loaded_tick = -1;
    header.menu_load = g_link.menu_load ? 1 : 0;
    g_link.menu_load = false;
    header.floor = -1; // coop-snapshot: Checkpoint(floor) sets a floor-start checkpoint's
    header.building = 0; // coop-housemerge: Checkpoint(-1, true) sets a building-start checkpoint's

    if (g_link.loaded_tick >= 0) {
        if (SaveSlotReadNumbered(0)) {
            header.loaded_tick = (std::int32_t) g_link.loaded_tick;
        } else {
            std::fprintf(stderr, "netplay: could not load slot 0 for tick %lld\n", (long long) g_link.loaded_tick);
        }

        g_link.loaded_tick = -1;
    }

    CoopWorldsBagsBack(); // coop-dungeonp2: each bag in its own place before the state is taken
    std::vector<unsigned char> state(sizeof header + sizeof(CSaveData));

    std::memcpy(state.data(), &header, sizeof header);
    std::memcpy(state.data() + sizeof header, (const void *) SaveData, sizeof(CSaveData));
    // Then pad 2's own bag, which the session reset keeps. coop-savelocal (Jep 11-19, option C: the save and load screens run on
    // their opener's copy alone): no save file of this copy's goes with its state. Each player lists, loads and writes the saves of
    // their own PC; a load is the host's and reaches the others as this state (NetplayMenuLoadResync).
    const std::size_t save_end = state.size();

    coop::InventoryWrite(state);
    if (CoopDebug()) {
        std::fprintf(stderr, "netplay: state taken: %zu bytes (save image %zu, save files 0, bags %zu)\n", state.size(), sizeof(CSaveData),
                     state.size() - save_end);
    }
    // coop-joinstuck's tests (DCO-257), once the host's save files padded his state: DC_NETPLAY_TEST_STATE_PAD_KB=N adds N KB that
    // pack to nothing (xorshift bytes, the same each time) after the bags, so a checkpoint or resync passes one blob's 2 MB. The bag's
    // reader stops at its own end (InventoryRead), so the pad is never read.
    if (const int pad_kb = TestEnvInt("DC_NETPLAY_TEST_STATE_PAD_KB", 0); pad_kb > 0) {
        std::uint32_t x = 0x2545F491u;

        for (std::size_t i = 0; i < (std::size_t) pad_kb * 1024; i++) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            state.push_back((unsigned char) (x >> 24));
        }
        std::fprintf(stderr, "netplay: test: the state padded by %d KB (DC_NETPLAY_TEST_STATE_PAD_KB), %zu bytes\n", pad_kb, state.size());
    }
    return state;
}

// The map a resync sends both copies to from where the host is (NextMapNo's numbering): its dungeon's
// entrance, or its town; -1 while it is anywhere else (the title, the opening, a loading screen).
int RestartTarget(int at_mode, int map_no, int select_map_no) {
    if (at_mode == GAME_MODE_DUNGEON && select_map_no >= 0 && select_map_no <= 6) {
        return select_map_no + 200;
    }

    if (at_mode == GAME_MODE_EDIT && map_no >= 0 && map_no < 200) {
        return map_no;
    }

    return -1;
}

// coop-stable1: the unified zone-load log. Jep (2026-10-25): a stable build, no new features, and from the first scene to
// both players on floor 1 "the zone must never reset"; invisible catch-ups on a zone change are fine, zone RESETS are not.
// Every load either copy is made to take (a resync's, a catch-up's, a replay's) and every mode end is one "zone:" line on
// stderr (the tests slice on stderr), with the cause and the code that asked for it:
//   zone: RESET at tick T player P: mode M map X (local L, floor F, interior I) loads again as map Y: cause "...", by <site>
//   zone: load at tick T player P: mode M map X (...) leaves for map Y: cause "...", by <site>
//   zone: no load at tick T player P: ... (a snapshot join that lands where it stands)
//   zone: mode M map X (...) ended -> next map Y, event E: <forced by netplay: cause, by site | the game's own change
//         [, the SAME zone again]>
// A RESET is a forced load whose target is the zone the copy is in already (RestartTarget alike); the game's own change to
// the same map (a language change, a save loaded from the battle menu) is marked too. The host's cause rides in its state
// (ResyncHeader::cause), so the joiner names the same one.
int PlaceNow(char *out, std::size_t size) {
    const int floor = mode == GAME_MODE_DUNGEON && UserStatus != nullptr ? (int) UserStatus->cur_floor : -1;
    const int interior = mode == GAME_MODE_EDIT && EdInteriorFlag != 0 ? CoopWorldsInteriorId(EdInteriorName) : 0;

    std::snprintf(out, size, "mode %d map %d (local %d, floor %d, interior %d)", (int) mode, (int) MapNo, (int) LocalMapNo, floor, interior);
    return RestartTarget(mode, MapNo, selectMapNo);
}

// The host: why it is about to set (or has set) resync_tick, for its state's header and the zone line. The first cause
// of a pending resync stays; a later one (a postponement) is appended.
void ResyncCause(const char *cause, const char *site) {
    if (g_link.resync_tick >= 0 && g_link.resync_cause[0] != '\0') {
        std::size_t len = std::strlen(g_link.resync_cause);

        std::snprintf(g_link.resync_cause + len, sizeof g_link.resync_cause - len, "; %s (%s)", cause, site);
        return;
    }
    std::snprintf(g_link.resync_cause, sizeof g_link.resync_cause, "%s (%s)", cause, site);
}

// A forced load (or a snapshot landing with none): the zone line, and the mode end's words.
void ZoneLeaveLog(int target, const char *cause, const char *site, bool no_load) {
    char      place[128];
    const int here = PlaceNow(place, sizeof place);
    const bool reset = !no_load && here >= 0 && here == target;

    std::snprintf(g_link.leave_cause, sizeof g_link.leave_cause, "%s", cause);
    std::snprintf(g_link.leave_site, sizeof g_link.leave_site, "%s", site);
    g_link.leave_reset = reset;

    if (no_load) {
        std::fprintf(stderr, "zone: no load at tick %lld player %d: %s stays (the checkpoint's map %d lands here): cause \"%s\", by %s\n",
                     (long long) g_link.tick, g_link.player.n(), place, target, cause, site);
        g_link.leave_cause[0] = '\0'; // no mode end follows it
    } else if (reset) {
        std::fprintf(stderr, "zone: RESET at tick %lld player %d: %s loads again as map %d: cause \"%s\", by %s\n", (long long) g_link.tick,
                     g_link.player.n(), place, target, cause, site);
    } else {
        std::fprintf(stderr, "zone: load at tick %lld player %d: %s leaves for map %d: cause \"%s\", by %s\n", (long long) g_link.tick,
                     g_link.player.n(), place, target, cause, site);
    }
    std::fflush(stderr);
}

// Every mode end (NetplayModeEnded), before the main loop follows NextMapNo: whose change it was.
void ZoneModeEnded() {
    char      place[128];
    const int here = PlaceNow(place, sizeof place);
    const int next = (int) NextMapNo;

    if (g_link.leave_cause[0] != '\0') {
        std::fprintf(stderr, "zone: %s ended -> next map %d, event %d: forced by netplay%s: %s, by %s\n", place, next, (int) StartEventNo,
                     g_link.leave_reset ? " (RESET)" : "", g_link.leave_cause, g_link.leave_site);
        g_link.leave_cause[0] = '\0';
        g_link.leave_site[0] = '\0';
        g_link.leave_reset = false;
    } else {
        const bool same = here >= 0 && next == here;

        std::fprintf(stderr, "zone: %s ended -> next map %d, event %d: the game's own change%s\n", place, next, (int) StartEventNo,
                     same ? ", the SAME zone again (RESET: a language change or a save loaded from the menu)" : "");
    }
    std::fflush(stderr);
}

// Both copies, once the mode the resync left has ended: the host's state, every co-op module as a
// fresh session has it, pad 2's pick as the host has it. Taken here, not on the resync tick, because a
// dungeon left through its own exit plays one more frame of its floor first, which differs between
// the copies (one may be at a floor's entrance, the other fighting on it).
// coop-floorscene: own is a checkpoint's self-take (Checkpoint): this copy's own state again, not the other's.
// wr-resync: the host's raw blocks, on every copy (the host's too: its own may have moved on since it took them), before the session
// reset and the reload make theirs again. mainred-4: and before the mode's end (NetplayModeEnded), as the host took them mid-mode: put
// after it, they undid its resets (g_floor_build_key back to the floor left, so both copies took the entrance for that floor built and
// her pick there joined his opening scene mid-scene instead of holding at the floor's start). Whether any were put.
bool PutResyncRaw(const std::vector<unsigned char> &state) {
    coop::state::TestPokeRaw(-3); // (tests: DC_COOP_TEST_REGISTRY_POKE=<name>@resync, wr-resync)
    if (ResyncHeader raw{}; state.size() >= sizeof raw) {
        std::memcpy(&raw, state.data(), sizeof raw);
        if (raw.raw_at != 0 && raw.raw_at < state.size()) {
            const std::size_t end = raw.carried_at > raw.raw_at ? raw.carried_at : state.size();

            coop::state::RawPut(state.data() + raw.raw_at, end - raw.raw_at);
            return true;
        }
    }
    return false;
}

// coop-badpackets: a state another copy sent, before any of it is taken: its header and its save are there, its parts begin inside it, in
// their order, and its texts end. (What the save and the parts hold is the sender's own memory, taken as it is: the design.)
bool StateReads(const std::vector<unsigned char> &state) {
    coop::WireReader   read("a received state", state.data(), state.size());
    const ResyncHeader header = read.take<ResyncHeader>("header");

    read.bytes(sizeof(CSaveData), "save");
    const std::int64_t begin = (std::int64_t) read.at(), end = (std::int64_t) state.size();

    read.fits(header.raw_at == 0 || (header.raw_at >= begin && header.raw_at <= end), "raw parts", header.raw_at);
    read.fits(header.carried_at == 0 || (header.carried_at >= std::max<std::int64_t>(begin, header.raw_at) && header.carried_at <= end), "carried parts", header.carried_at);
    read.fits(std::memchr(header.town, 0, sizeof header.town) != nullptr, "town's name", 0);
    read.fits(std::memchr(header.building_name, 0, sizeof header.building_name) != nullptr, "building's name", 0);
    return read.ok();
}

// coop-v04-steps: a take's reset steps (coop_steps.hpp). The save is in (TakePart::Saved): this copy's own options written into it again.
// The state is taken (TakePart::Taken): a checkpoint's take starts every co-op module as a fresh session (a self-take keeps its own local
// menu, coop-menushut); a state set's says its members (tests).
bool g_take_menu_load = false; // (the checkpoint taken is player 1's load from his menu: said around TakeState's transition)
COOP_LOCAL(g_take_menu_load, "the link's machinery: a take's context for its reset step (this copy's own, set and read on one call)");

static void TakeOwnOptions(const coop::Transition &t) {
    const auto why = (coop::TakeWhy) t.why;

    if (t.part != coop::TakePart::Saved) {
        return;
    }
    coop::StepDid();
    KeepOwnOptions(why == coop::TakeWhy::JoinLoad ? "join load" : why == coop::TakeWhy::StateSet || why == coop::TakeWhy::StateFile ? "state set" : "resync");
}
COOP_STEP(TakeState, Reset, TakeOwnOptions);

static void TakeSessionReset(const coop::Transition &t) {
    const auto why = (coop::TakeWhy) t.why;
    const bool own = why == coop::TakeWhy::OwnCheckpoint;

    if (t.part != coop::TakePart::Taken) {
        return;
    }
    coop::StepDid();
    if (why == coop::TakeWhy::StateSet || why == coop::TakeWhy::StateFile) {
        coop::MembersStateSetApplied(); // coop-memberowner (tests: the members are the set's from here)
        return;
    }
    if (!NetplayMutated("no_session_reset")) {
        CoopResetForSession(own && !NetplayMutated("leave_checkpoint_shuts_menu")); // coop-menushut: a self-take keeps its own local menu
    }
    if (!own) {
        coop::ActorMenusResetForResync();
    }
    if (g_take_menu_load) {
        CoopTownAfterLoad(); // coop-saveload: what she is left in after his load's resync
    }
}
COOP_STEP(TakeState, Reset, TakeSessionReset);

void TakeState(const std::vector<unsigned char> &state, bool own, bool raw_put, coop::TakeWhy as) {
    ResyncHeader          header;
    const coop::TakeWhy   why = own ? coop::TakeWhy::OwnCheckpoint : as;

    NetplayTestResyncLeftovers();
    std::memcpy(&header, state.data(), sizeof header);
    if ((why == coop::TakeWhy::CatchUp || why == coop::TakeWhy::Resync) && header.menu_load == 0) {
        CoopMenuHandsKeep(why == coop::TakeWhy::Resync); // coop-forcedclose: before the state's bags are put
    }
    if (!own && !raw_put) {
        PutResyncRaw(state);
    }
    coop::TransitionTakeState(why, coop::TakePart::Puts, "TakeState"); // coop-dungeonp2: each bag home before the save is put

    poison_counter = 0; // as a fresh session (Begin): both copies bite on one clock

    // The own_load twin (on the joiner): a load the host made leaves this copy's SaveData as it was.
    std::memcpy((void *) SaveData, state.data() + sizeof header, sizeof(CSaveData));
    coop::TransitionTakeState(why, coop::TakePart::Saved, "TakeState"); // (coop-settings: its own options kept)

    if (header.loaded_tick >= 0) {
        std::fprintf(stderr, "netplay: loaded slot 0 at tick %d (checksum %08x)\n", (int) header.loaded_tick, SaveSum());
    }

    // coop-saveload: player 1's load from his menu; her menu (open on both copies) closes with a notice on hers.
    if (header.menu_load != 0) {
        std::fprintf(stderr, "netplay: resynced to player 1's loaded save (checksum %08x)\n", SaveSum());
        CoopTownMenuClosedByLoad();
    }

    // coop-savelocal: the state holds no save files; this copy's save screens list its own PC's saves, whoever is the host.
    std::fprintf(stderr, "netplay: save slots now: %s (this copy's own)\n", NetplaySlotsList().c_str());

    const std::size_t bag = sizeof header + sizeof(CSaveData);

    if (state.size() > bag) {
        coop::InventoryRead(state.data() + bag, (header.carried_at > bag ? header.carried_at : state.size()) - bag); // coop-carried
    }
    // coop-stalestart (Jep 11-28, test_apart her_slot_change: OUT OF SYNC at 60 after a merge into Matataki): a mode end's checkpoint is
    // taken before the host's load of the next place, and the load rolls the random state (a town's EditInit shuffles its villagers with
    // it, EdCreateVillagerTable); its rand is the recording's tick 0's, put in after the load (SoloTick). A copy loading the place to
    // replay those ticks loaded it from that later state: other villagers in Matataki's six places on her copy, the state's arena spans
    // apart, until the next resync's reload. Its load now starts from the state the host's did (floor_rand; tick 0's comes at the
    // replay's tick 0, CatchJoinTick). DC_NETPLAY_MUTATE=leave_load_tick0_rand (twin): tick 0's for the load too, as before.
    PortRandSetState(header.has_next != 0 && header.floor < 0 && header.floor_rand != 0 && !NetplayMutated("leave_load_tick0_rand") ? header.floor_rand
                                                                                                                              : header.rand);
    selectMapNo = header.select_map_no;
    DebugMode = header.debug_mode;
    GameClearFlag = header.game_clear;

    PutCamera(header.cameras[0], MainCamera__4);

    // The event state but for its pointers into this copy's script stack, which stay this copy's.
    RS_STACKDATA *entrance = BtEventInfo.entrance_result;
    RS_STACKDATA *escape = BtEventInfo.escape_result;
    s32           item_select = BtEventInfo.item_select_result;

    std::memcpy(&BtEventInfo, &header.event, sizeof BtEventInfo);
    BtEventInfo.entrance_result = entrance;
    BtEventInfo.escape_result = escape;
    BtEventInfo.item_select_result = item_select;
    PutCamera(header.cameras[1], SubCamera);
    NowCamera__3 = header.sub_camera ? &SubCamera : &MainCamera__4;

    // The map numbers and town name as the host has them; the jump that follows makes MapNo the old
    // map, as it was on the host.
    MapNo = header.map_no;
    LocalMapNo = header.local_map_no;
    main_select_menu_no = header.menu_no;
    std::snprintf(main_select_param, sizeof main_select_param, "%s", header.town);

    if (header.has_render) {
        std::memcpy((void *) &mgRenderInfo, header.render, sizeof header.render);
    }

    // coop-stable1: the host's town clock (see TakeState()); the building checkpoint's take (NetplayCatchupEnterBuilding) sets
    // it again after its own TakeState, as before.
    // As the town's own load reads it back (editloop.cpp EditLoad: 0.01 * ((int) (100 * now_time) % 1200)), in the save as
    // well: a copy whose load reads it (the joiner's) and one whose does not (the host's reload) then hold the same value;
    // the host's live NowTime restored as it was differed from her read-back by its hundredths (OUT OF SYNC at tick 60 on
    // now_time 0.0422466 against 0.04169, 2026-10-26, once the loads no longer ran the ticks).
    if (!NetplayMutated("own_town_clock")) {
        const float town_clock = 0.01f * (float) ((int) (100.0f * header.building_time) % 1200);

        NowTime = town_clock;
        if (SaveData != nullptr) {
            SaveData->SetNowTime(town_clock);
        }
    }

    // A town's own draw-time state (port/src/editloop3.cpp) as a copy new to the town has it.
    if (!NetplayMutated("own_town_draw")) {
        PortEditLoop3ResetForResync();
    }

    // The floor builder's stray reads land in guards a resync clears on both copies (port/src/dungeonmap.cpp).
    if (!NetplayMutated("keep_map_guard")) {
        PortBuildMapGuardsClear();
    }

    // The towns' effect clock (effectmacro.cpp's effect_count, stepped each town frame), whose phase picks the frames
    // a waterfall's spray or a chimney's smoke rolls rand on: a copy that has been in a town a while has it elsewhere
    // than one that has not. Both copies start it over.
    if (!NetplayMutated("keep_effect_count")) {
        effect_count = 0;
    }

    // coop-soakfix5 (the soak's leave seeds 1031 and 1247): the town walk's swing of the camera behind Toan (EdMoveChara's
    // rot_count, retail's function static, ebattle.cpp), which a rejoin's ticks before its resync had started on one copy alone
    // (his pad on hers): that copy went on swinging the reloaded town's camera, view apart from tick 40. Both copies start with
    // none. DC_NETPLAY_MUTATE=keep_town_swing (twin): each copy keeps its own, as before.
    if (EdMoveCharaRotCount != 0) {
        std::fprintf(stderr, "netplay: the town walk's camera swing behind Toan (%d ticks left) %s at the resync\n", EdMoveCharaRotCount,
                     NetplayMutated("keep_town_swing") ? "kept (keep_town_swing)" : "starts over");
    }
    if (!NetplayMutated("keep_town_swing")) {
        EdMoveCharaRotCount = 0;
    }

    // The slot the next elemental hit lights in CWeaponElFx (a function static in CheckDmg), which a copy that has
    // fought a while has elsewhere than one that has not: two sparks at once then step in another order and roll
    // rand apart. The dungeon's start puts the slots themselves out; this starts the rotation over on both copies.
    PortWeaponFxSlotReset();

    // The town's message windows: a window one copy made before the join (a Georama part's name) and the other never
    // did is made again on both, alike (Norune, Jep 2026-10-20).
    PortMessageCachesReset();

    if (header.has_stops) {
        all_stop = header.stops[0];
        CCharacter::MotionStopFlag = header.stops[1];
        CTextureAnime::stop_anime = header.stops[2];
        CCamera::StopCamera = header.stops[3];
    }

    // Every co-op module back to a fresh session's state (coop.hpp), then pad 2's pick as the host has it. A resync loads the
    // town again on every copy (not the sender's own checkpoint take): a menu carried through a merge parks first (coop-soakfix5,
    // seed 1269), and the in-menu bits go with the closed engines (seed 1167).
    if (!own) {
        CoopTownMenuParkCarriedForResync();
    }
    // coop-v04-steps: the take's reset (TakeSessionReset above), then coop-worlds' part (TakeRoles: this copy's player is the state's from
    // here; a floor change held for the merge ends, on both copies alike: the host's state takes them off the floor).
    g_take_menu_load = header.menu_load != 0;
    coop::TransitionTakeState(why, coop::TakePart::Taken, "TakeState");
    g_take_menu_load = false;

    // coop-p2absent: the healing weapon's counter from the same tick on both (the twin keeps each copy's).
    if (!NetplayMutated("heal_counter")) {
        MotionDriveHealCounter = 0;
    }

    // coop-p2absent: the live hits (attacks, shots, bombs) go too. No state carries them, so a hit the
    // host had going from its solo play stayed in its table alone, the next hits took other slots there
    // than on the joiner, and one blow hurt Toan on one copy only (life 41 against 43, 2026-10-20). The
    // twin (DC_NETPLAY_MUTATE=keep_hits) leaves each copy's table as it was.
    if (NowColData != nullptr && !NetplayMutated("keep_hits")) {
        std::memset((void *) NowColData, 0, sizeof *NowColData);
    }

    coop::SetPick(1, header.partner_choice, coop::MemberWhy::kNet);

    // coop-spawn: the host's stand for player 2 after the merge, or none (both copies alike).
    for (const coop::PlayerNum p : coop::Joiners()) { // coop-six6 (4h, S3), R3 S7b item 3: players 2-6's stands, or none (every copy alike)
        if (const ResyncStand &one = header.stands[p.slot()]; one.set != 0) {
            coop::SpawnStand stand;

            stand.set = true;
            stand.map = one.map;
            stand.arriver = one.arriver;
            std::memcpy(stand.pos, one.pos, sizeof stand.pos);
            stand.yaw = one.yaw;
            coop::SpawnSetStandFor(p, stand, "the host's state");
        } else {
            coop::SpawnClearStandFor(p);
        }
    }

    // coop-mergestand: and Toan's spot, or none (both copies alike).
    if (header.p1_set) {
        coop::SpawnToan toan;

        toan.set = true;
        toan.map = header.map_no;
        std::memcpy(toan.pos, header.p1_pos, sizeof toan.pos);
        toan.yaw = header.p1_yaw;
        coop::SpawnSetToan(toan, "the host's state");
    } else {
        coop::SpawnClearToan();
    }

    if (header.has_next) {
        NextMapNo = header.next_map_no;
        StartEventNo = header.start_event_no;
        mode = header.next_mode;
        OldMapNo = header.old_map_no;
    }
}

// Both copies, at the resync tick: leave for the host's dungeon (at its entrance) or town, where both
// start alike once TakeState has run.
// coop-stable1: cause and site name the code path in the zone line (ZoneLeaveLog); a null cause takes the host's from the state.
void LeaveForState(const CatchRef &cx, const std::vector<unsigned char> &state, const char *cause, const char *site, coop::TakeWhy why) {
    ResyncHeader header;

    // coop-v04-tellpending, a step now (coop-v04-steps): what this copy changed goes before the state it leaves for replaces it
    coop::TransitionTakeState(why, coop::TakePart::Leaves, site);
    g_link.state_why = (std::uint8_t) why; // (its take, as the mode ends: NetplayModeEnded)

    std::memcpy(&header, state.data(), sizeof header);
    g_link.state_due = true;
    int target = header.has_next ? header.leave_map : RestartTarget(header.mode, header.map_no, header.select_map_no);

    header.cause[sizeof header.cause - 1] = '\0';
    // coop-jointick: a copy resynced for a desync it never saw itself (the host's compare came first: its resync reached this copy before
    // the host's sum of that tick, so this copy's own compare never ran) says the desync too, from the host's word, as every copy that
    // saw it does: each resynced copy's log has its OUT OF SYNC before its RESET, whichever compare ran first.
    if (const char *oos = std::strstr(header.cause, "desync: OUT OF SYNC at tick "); cause == nullptr && oos != nullptr && g_link.desync_tick < 0) {
        std::fprintf(stderr, "netplay: OUT OF SYNC at tick %lld (the host's word: %s)\n", std::atoll(oos + std::strlen("desync: OUT OF SYNC at tick ")),
                     oos + std::strlen("desync: "));
    }
    if (const char *oos = std::strstr(header.cause, "desync: OUT OF SYNC at tick "); cause == nullptr && oos != nullptr) {
        SayOwnPartsAt(cx, std::atoll(oos + std::strlen("desync: OUT OF SYNC at tick ")), "the host's word"); // coop-sixdesync: every copy's parts of the tick
    }
    ZoneLeaveLog(target, cause != nullptr ? cause : header.cause[0] != '\0' ? header.cause : "(the host gave no cause)", site, false);

    // Both copies leave their mode on this tick, mid-frame, as the developer menu leaves it
    // (NetplayTakeRestart), wherever each is: a dungeon's own exit would play one more frame of its
    // floor first, and a copy in a town none, which would part them by a frame.
    g_link.resync_target = target;
    g_link.restart_map = target;
    g_link.restart_own = false;
}
} // namespace netplay_internal
namespace {

// The resync tick, before its inputs: the host sends its state until the joiner holds all of it, the
// joiner waits for it; both then take it alike. False when the other copy stops answering.
// coop-joinstuck: the host: part `part` of its resync state (g_link.resync_state) as the pieces in flight, a new window's pieces
// (the last part's window kept) with its part word; none held yet.
void ResyncPartOut(PeerIx px, PieceSender &pieces, std::uint32_t part) {
    const std::size_t from = std::min(g_link.resync_state.size(), (std::size_t) part * kResyncPartBytes);
    const std::size_t to = g_link.resync_out_parts == 1 ? g_link.resync_state.size() : std::min(g_link.resync_state.size(), from + kResyncPartBytes);
    const int         window = pieces.window;

    g_link.resync_out_part = part;
    g_link.resync_part.assign(g_link.resync_state.begin() + (std::ptrdiff_t) from, g_link.resync_state.begin() + (std::ptrdiff_t) to);
    std::memset(LinkPeer(px).resync_held, 0, sizeof LinkPeer(px).resync_held);
    std::memset(g_link.hostless_held, 0, sizeof g_link.hostless_held); // (H2)
    pieces = PieceSender{};
    pieces.window = window;
    pieces.part = (std::uint16_t) (part | (part + 1 >= g_link.resync_out_parts ? kResyncPartLast : 0u));
    if (g_link.resync_out_parts > 1) {
        std::fprintf(stderr, "netplay: resync state part %u of %u: %zu bytes (the state %zu bytes, past one blob's %d)\n", part + 1, g_link.resync_out_parts,
                     g_link.resync_part.size(), g_link.resync_state.size(), kChunks * kChunkBytes);
    }
}

// coop-six wave 3 (T5, the star): the host calls fn(k) in the scope of each peer k whose copy plays in the lockstep (peer 0, the
// one peer of a two-player link, always; a star's other joiners while their bit is in the set).
template <class F> void ForCopyPeers(F fn) {
    for (int k = 0; k < kNetSocketPeers; k++) {
        const int player = g_link.peers[k].player.n();

        if (k == 0 || (player != 0 && (MembersNow() & CopyBit(coop::PlayerFromWire(player))) != 0)) {
            [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

            fn(px); // (coop-peerargs: the peer is its argument)
        }
    }
}
} // namespace
namespace netplay_internal {

} // namespace netplay_internal
namespace {
// coop-resyncspread (no hitches; memory resync-menus: a seamless resync): a resync's transfer, once a frame. It ran in one frame, a
// loop sleeping on the game thread until every copy held the host's state: a frozen frame of a round trip and more (215 ms on a link
// of 100 ms each way, seconds on the lag profile). Now ResyncBegin takes and sends, ResyncPoll does one pass of the old loop a frame,
// and while it waits the lockstep's tick waits and the game's mode does not step (NetplayResyncHoldsFrame): the frame is the area card on
// black (NetplayResyncHeldFrameEnd), which the resync's load then keeps up. DC_NETPLAY_MUTATE=resync_one_frame (twin): the loop in one
// frame, as before.
struct ResyncGoing {
    bool                                  on = false;
    bool                                  sends = false;
    std::chrono::steady_clock::time_point start{}, sent{};
    std::vector<unsigned char>            own_state; // resync-pack: the sender's state as taken, while its packed bytes go
    int                                   held_frames = 0; // the frames the game's mode held for it (its card's fade in)
    bool                                  card_shown = false; // a held frame drew the card: the resync's load keeps it up (nowload.cpp)
    bool                                  frame_held = false; // this frame runs no mode loop (asked at its start)
    bool                                  card_frame = false; // this frame's end drew the card (shown)
    bool                                  keep_next = false;  // the state taken after a card: the next frame keeps it on the window
    std::int64_t                          tick = -1;           // its tick and link (a link that closed mid-way leaves none going)
    std::uint32_t                         session = 0;
};
ResyncGoing g_resync_go;
COOP_LOCAL(g_resync_go, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
PieceSender g_resync_pieces[kNetSocketPeers]; // (16 KB each: not on the stack) coop-six wave 3: a sender per joiner
COOP_LOCAL(g_resync_pieces, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
} // namespace
namespace netplay_internal {

namespace {
void ResyncBegin() {
    std::int64_t tick = g_link.resync_tick;
    std::vector<unsigned char> &own_state = g_resync_go.own_state;

    own_state.clear();
    g_resync_go.on = true;
    g_resync_go.tick = tick;
    g_resync_go.session = g_link.session;
    g_resync_go.start = std::chrono::steady_clock::now();
    g_resync_go.sent = g_resync_go.start - std::chrono::seconds(1);
    g_resync_go.held_frames = 0;
    g_resync_go.card_shown = false;
    for (PieceSender &each : g_resync_pieces) {
        each = PieceSender{};
    }

    // coop-six wave 4 (the host-less group, H2): the group's leader sends its state (4c: the lockstep's decisions are its group's leader's),
    // its pieces through the host's relay. DC_NETPLAY_MUTATE=hostless_resync_by_host (twin): player 1's alone, as before.
    const bool sends = NetplayMutated("hostless_resync_by_host") ? g_link.player.host() : Leads();

    g_resync_go.sends = sends;

    if (sends) {
        g_link.resync_state = TakeState();
        // wr-resync: the raw blocks the checksum sums, after the bags (InventoryRead stops at its own end), before the carried parts
        // (DC_NETPLAY_MUTATE=resync_raw_off: none, as before)
        if (!NetplayMutated("resync_raw_off") && g_link.resync_state.size() >= sizeof(ResyncHeader)) {
            const std::uint32_t raw_at = (std::uint32_t) g_link.resync_state.size();

            coop::state::RawTake(g_link.resync_state);
            std::memcpy(g_link.resync_state.data() + offsetof(ResyncHeader, raw_at), &raw_at, sizeof raw_at);
        }
        ForCopyPeers([](PeerIx px) { std::memset(LinkPeer(px).resync_held, 0, sizeof LinkPeer(px).resync_held); });

        CarriedTake(g_link.resync_state); // coop-carried: every checked part the save does not hold
        // resync-pack (12-02: a desync's resync took 4.9 s in town, 9.4 s on a floor on the lag profile: the ~91 KB save went as it
        // was, the raw blocks alone packed): the whole state goes packed (SnapshotPack, the state set's LZ), every copy unpacks it
        // as it is held; the host keeps its own. DC_NETPLAY_MUTATE=resync_unpacked (twin): as it is, as before.
        if (!NetplayMutated("resync_unpacked")) {
            std::vector<unsigned char> packed;

            SnapshotPack(g_link.resync_state, packed);
            std::fprintf(stderr, "netplay: the resync state packed: %zu bytes, %zu on the wire\n", g_link.resync_state.size(), packed.size());
            own_state.swap(g_link.resync_state);
            g_link.resync_state.swap(packed);
        }
        // coop-joinstuck: in parts past one blob's pieces (the joiner puts them together); DC_NETPLAY_MUTATE=resync_one_part (twin):
        // one whole, as before (SendPieces refuses it past kChunks pieces: the resync does not complete)
        g_link.resync_out_parts =
            NetplayMutated("resync_one_part") ? 1u : (std::uint32_t) std::max<std::size_t>(1, (g_link.resync_state.size() + kResyncPartBytes - 1) / kResyncPartBytes);
        ForCopyPeers([](PeerIx px) { ResyncPartOut(px, g_resync_pieces[px.k()], 0); });
    }

    std::fprintf(stderr, "netplay: resyncing at tick %lld (host in mode %d, map %d, local map %d, town %s)\n", (long long) tick, (int) mode,
                 (int) MapNo, (int) LocalMapNo, main_select_param);
}

// One pass of the transfer (the old loop's, a frame): 1 every copy holds the whole state, 0 not yet, -1 the link closed.
int ResyncPoll(PeerIx px) {
    const std::int64_t tick = g_link.resync_tick;
    const bool         sends = g_resync_go.sends;

    for (;;) {
        Receive(RootCatch(), px);

        // coop-joinstuck: the part in flight (the host's) or arriving (the joiner's); the whole is held with its last part
        const std::size_t   part_bytes = Leads() ? g_link.resync_part.size()
                                                            : g_link.resync_state.size() - std::min(g_link.resync_state.size(), (std::size_t) g_link.resync_in_part * kResyncPartBytes);
        std::uint32_t       count = (std::uint32_t) ((part_bytes + kChunkBytes - 1) / kChunkBytes);
        const bool          last = Leads() ? g_link.resync_out_part + 1 >= g_link.resync_out_parts : g_link.resync_in_last;

        bool held = !g_link.resync_state.empty() && part_bytes > 0;

        if (held && sends) {
            ForCopyPeers([&](PeerIx px) { held = held && AllHeld(px, count); }); // (every joiner's: a star's too)
        } else if (held) {
            held = AllHeld(px, count);
        }
        if (held) {
            if (last) {
                return 1;
            }
            if (sends) {
                const std::uint32_t next = g_link.resync_out_part + 1;

                ForCopyPeers([next](PeerIx px) { ResyncPartOut(px, g_resync_pieces[px.k()], next); });
                continue;
            }
        }

        auto now = std::chrono::steady_clock::now();

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - g_resync_go.start).count() > kResyncWaitMs) {
            g_resync_go.on = false;
            Close(RootCatch(), px, "the resync did not complete");
            return -1;
        }
        if (QaStopInWait()) { // coop-stophang
            g_resync_go.on = false;
            Close(RootCatch(), px, "this copy is stopping (the test's stop file)");
            return -1;
        }

        // The host sends the pieces the joiner lacks, paced (SendPieces); both keep the link's inputs going every
        // 30 ms meanwhile.
        if (sends) {
            ForCopyPeers([tick](PeerIx px) { SendPieces(px, g_resync_pieces[px.k()], g_link.resync_part, LinkPeer(px).resync_held, (std::uint32_t) tick); });
        }

        if (now - g_resync_go.sent > std::chrono::milliseconds(30)) {
            g_resync_go.sent = now;
            Send(RootCatch(), px);
        }
        return 0;
    }
}

// Every copy holds the state: each takes it alike and leaves for the host's place. False when the link closed.
bool ResyncEnd(PeerIx px) {
    const std::int64_t          tick = g_link.resync_tick;
    const bool                  sends = g_resync_go.sends;
    PieceSender                &pieces = g_resync_pieces[0];
    std::vector<unsigned char> &own_state = g_resync_go.own_state;

    g_resync_go.on = false;
    if (g_resync_go.card_shown && !NetplayMutated("resync_one_frame")) {
        g_resync_go.keep_next = true;
        dc::game::now_loading_keep_resync_card();
    }
    if (g_resync_go.held_frames > 0) {
        std::fprintf(stderr, "netplay: the resync's transfer held this copy's mode %d frames, its card up (%s)\n", g_resync_go.held_frames,
                     g_resync_go.card_shown ? "drawn" : "none");
    }

    // coop-mergetime: how long the state took to go over, and how (net-resync-time reads it).
    long long took = (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_resync_go.start).count();
    std::uint32_t pieces_count = (std::uint32_t) ((g_link.resync_state.size() + kChunkBytes - 1) / kChunkBytes);

    g_link.resynced_clock = std::chrono::steady_clock::now();

    // resync-pack: the held state unpacked (bytes not packed are taken as they are: the twin's); the sender's own as it took it
    if (!own_state.empty()) {
        g_link.resync_state.swap(own_state);
    } else if (SnapshotIsPacked(g_link.resync_state)) {
        std::vector<unsigned char> unpacked;

        if (!SnapshotUnpack(g_link.resync_state, unpacked)) {
            Close(RootCatch(), px, "the resync state did not unpack");
            return false;
        }
        g_link.resync_state.swap(unpacked);
    }
    if (own_state.empty() && !Leads() && !StateReads(g_link.resync_state)) {
        Close(RootCatch(), px, "the resync state does not read");
        return false;
    }

    if (sends) {
        std::fprintf(stderr, "netplay: resync transfer: %u pieces in %lld ms, %u sent (%u again), round trip %.0f ms, again after %d ms, window %d\n",
                     pieces_count, took, pieces.sends, pieces.again, LinkPeer(px).rtt_avg_ms, PieceOverdueMs(px), pieces.window);
    } else {
        std::fprintf(stderr, "netplay: resync transfer: %u pieces held in %lld ms\n", pieces_count, took);
    }

    if (!NetplayMutated("no_resync")) {
        LeaveForState(RootCatch(), g_link.resync_state, Leads() ? g_link.resync_cause : nullptr, "Resync", coop::TakeWhy::Resync);
        g_link.load_hold = true; // coop-stable1 (twin no_load_hold: the ticks run on through the loads, as before)

        CarriedPut(g_link.resync_state); // coop-carried
    }
    g_link.resync_cause[0] = '\0'; // coop-stable1: the cause went into the state (the joiner reads it there)

    // coop-resyncblack (Jep's rc1 playtest, 2026-11-13: P2 came back onto his floor, the copies were not alike, the link
    // resynced instead of catching up, and her screen stayed black 95 s, until his split, while she played): an arrival's black
    // (NetplayArrivalHold: floor_arrival, arriving, a stayer merge's source) ended only at a catch-up's lockstep (EnterLockstep);
    // a resync that replaces the catch-up never got there. The resync's state is the host's, on every copy alike: the arrival
    // is over and the host's again, as at that lockstep. Its replayed walk is a catch-up's (the resync's state already stands
    // the arriver where the host put it).
    if (g_link.floor_arrival || g_link.arriving || g_link.source != coop::kHost) {
        std::fprintf(stderr, "netplay: the resync ends this copy's arrival (floor arrival %d, arriving %d, source %d): the host's state, the lockstep goes on from it\n",
                     (int) g_link.floor_arrival, (int) g_link.arriving, g_link.source.n());
        g_link.floor_arrival = false;
        g_link.arriving = false;
        g_link.stayer_merge = false;
        g_link.source = coop::kHost;
        g_link.arrival_walk = coop::MaybePlayer{};
        g_link.arrival_cut = false;
        g_link.entrance_walk = coop::MaybePlayer{};
    }

    for (std::int64_t &frame : g_link.sums_frame) {
        frame = -1;
    }

    g_link.last_checksum_frame = -1;
    g_link.desync_tick = -1;
    g_link.awaiting_sync = false;
    g_link.resynced_at = tick;
    JoinStateTaken(tick); // coop-p2skin
    g_link.resync_tick = -1;
    g_link.resyncs++;
    g_link.resynced_status_until = tick + 600;
    CoopWorldsGeoramaAfterStateSet(); // coop-staleaudit: the board's Georama copy takes the host's save (the town's loads again from it)
    std::snprintf(g_link.status, sizeof g_link.status, "Resynced at tick %lld", (long long) tick);
    std::fprintf(stderr, "netplay: resynced at tick %lld (%zu bytes of the host's state), leaving for map %lld\n", (long long) tick,
                 g_link.resync_state.size(), (long long) g_link.resync_target);
    return true;
}
} // namespace

// The resync tick, before its inputs (NetplayTick), once a frame till every copy holds the host's state: 1 taken (both leave for the
// host's place at this frame's end), 0 not yet (this copy's mode holds: NetplayResyncHoldsFrame), -1 the link closed.
int Resync(PeerIx px) {
    if (!g_resync_go.on || g_resync_go.tick != g_link.resync_tick || g_resync_go.session != g_link.session) {
        ResyncBegin();
    }
    int went = ResyncPoll(px);

    while (went == 0 && NetplayMutated("resync_one_frame")) { // (the twin: the wait in this frame, on the game thread, as before)
        std::this_thread::sleep_for(std::chrono::microseconds(500));
        went = ResyncPoll(px);
    }
    if (went <= 0) {
        return went;
    }
    return ResyncEnd(px) ? 1 : -1;
}

// Test hook (DC_COOP_MENUPRESS=P:BUTTON:T,..., the menu-triangle tests): player P's agreed pad (1 to 6) holds
// BUTTON (triangle, start, circle, cross, square, up, down, left, right, select) for 4 ticks from T ticks after the pair's first tick of free play (or a town's walk) on a
// floor (counted again after a resync), and player 1's Cross (the script's taps for the floor select) is taken off.
// On the agreed pads, so both copies see the same presses.
// The menu presses' clock: both copies alike from a resync's state taken at the mode's end, or a catch-up's
// lockstep start. g_test_epoch counts those starts; g_test_epoch_resyncs is the resync count at the last one.
int g_test_epoch = 0;
COOP_LOCAL(g_test_epoch, "a test's hook or line (this copy's)");
int g_test_epoch_resyncs = -1;
COOP_LOCAL(g_test_epoch_resyncs, "a test's hook or line (this copy's)");

std::int64_t g_test_press_since = -1; // the clock's ticks so far (-1 before it starts), for coop_pause's test hit
COOP_LOCAL(g_test_press_since, "a test's hook or line (this copy's)");
// coop-presshook: the clock's start tick on this copy (-1 before it starts: CatchBlob sends the host's to a star joiner), and a star
// joiner's adopted start (the host's, from its join's last blob; -1 none), taken as the clock's start once its lockstep counts.
std::int64_t g_test_press_start = -1;
COOP_LOCAL(g_test_press_start, "a test's hook or line (this copy's)");
std::int64_t g_test_press_adopt = -1;
COOP_LOCAL(g_test_press_adopt, "a test's hook or line (this copy's)");
long        g_test_series_frame = 0;   // coop-herexit2: this copy's frames so far (DC_COOP_TEST_SHOT_SERIES)
COOP_LOCAL(g_test_series_frame, "a test's hook or line (this copy's)");
long        g_test_series_mark = -1;   // and the frame NetplayTestSeriesMark noted
COOP_LOCAL(g_test_series_mark, "a test's hook or line (this copy's)");
long        g_test_series_count = 0;   // the series' own frame count and its first frame (-1: its spec not read yet)
COOP_LOCAL(g_test_series_count, "a test's hook or line (this copy's)");
long        g_test_series_from = -1;
COOP_LOCAL(g_test_series_from, "a test's hook or line (this copy's)");
// coop-floorjoin2 (tests): DC_COOP_SHOT_AFTER_JOIN=N with DC_COOP_SHOT_PATH=<png>: the tick, N after the lockstep began from a
// catch-up (EnterLockstep), whose frame goes to the path (NetplayFrameStart hands it to g_test_shot); -1 for none.
std::int64_t g_shot_due = -1;
COOP_LOCAL(g_shot_due, "this copy's state set machinery (its shots, pads and file applies)");
int          g_shot_walk_after = -1; // coop-joinlate: DC_COOP_SHOT_AFTER_WALK: the shot's N, due once the arrival walk has played out
COOP_LOCAL(g_shot_walk_after, "this copy's state set machinery (its shots, pads and file applies)");
std::int64_t g_test_lockstep_from = -1; // coop-keydoor (tests): the tick the last catch-up's lockstep began on, -1 before one
COOP_LOCAL(g_test_lockstep_from, "a test's hook or line (this copy's)");
// coop-jointick (tests): DC_COOP_MENUPRESS_FROM_LOCKSTEP's lockstep start. The presses are the group's agreed input, so every copy
// must count them from one start, again after every resync, by one rule on one input: a pair's catch-up starts both copies' lockstep
// at its J alike (their own g_test_lockstep_from), but a star joiner's J is its own, the host's lockstep began elsewhere (or by no
// catch-up at all, -1). So a star joiner takes the host's (CatchBlob), and its own J stays the other hooks' (NetplayTestLockstepFrom).
std::int64_t g_test_press_lockstep = kPressLockstepOwn;
COOP_LOCAL(g_test_press_lockstep, "tests: the press clock's lockstep start, the host's for a star joiner (CatchBlob); a state set must not put the host's 'own' on it");

std::int64_t TestPressLockstepFrom() {
    return g_test_press_lockstep == kPressLockstepOwn ? g_test_lockstep_from : g_test_press_lockstep;
}
} // namespace netplay_internal

// coop-splashmove (Jep's 2026-10-26 case: Xiao walking about Norune while his copy showed its splash): the pads the link
// routed on the tick before the state set's. Her town step reads the routed pads at the frame's start, before this tick's
// are routed, so the first tick after the set steps her by the sender's last pad; the taker had them at rest and put her
// a step short, on his copy only, for good (the checksum does not see her place). DC_NETPLAY_MUTATE=snap_pads_rest (twin):
// at rest, as before.
struct SnapPads {
    InputPadState synced[coop::kMaxPlayers]; // coop-six wave 2: as the link's
    InputPadState previous[coop::kMaxPlayers];
    InputPadState routed[coop::kMaxPlayers];
} g_snap_pads;
COOP_CARRIED(g_snap_pads, "link pads", "the link's pads as the set was taken (SnapPads)");

// coop-pt1111e: the quests' progress with the state set (a merge's take, a state file): its text, its length in the first 4 bytes.
// Filled from this copy's own each time the list is made, so a set without it (an older state file) puts back what this copy had.
// DC_NETPLAY_MUTATE=snap_quests_lost (twin, x-quest-apart -AtTake): not read back after the apply (the taker keeps its own).
unsigned char g_snap_quests[16384];
COOP_CARRIED(g_snap_quests, "quests", "the quests' progress as the set is taken (SnapQuestsFill), put back by SnapQuestsApply");

void SnapQuestsFill() {
    std::vector<unsigned char> text;
    QuestsPartTake(text);
    std::uint32_t size = text.size() + 4 <= sizeof g_snap_quests ? (std::uint32_t) text.size() : 0u;

    if (size == 0 && !text.empty()) {
        std::fprintf(stderr, "catchup: the quests' progress (%zu bytes) is more than the set's room for it (%zu): not carried\n", text.size(),
                     sizeof g_snap_quests - 4);
    }
    std::memset(g_snap_quests, 0, sizeof g_snap_quests);
    std::memcpy(g_snap_quests, &size, 4);
    std::memcpy(g_snap_quests + 4, text.data(), size);
}

void SnapQuestsApply() {
    std::uint32_t size = 0;

    std::memcpy(&size, g_snap_quests, 4);
    if (size == 0 || size + 4 > sizeof g_snap_quests || NetplayMutated("snap_quests_lost")) {
        return;
    }
    QuestsPartPut(g_snap_quests + 4, size);
    std::fprintf(stderr, "catchup: the state set carries the quests' progress (%u bytes)\n", size);
}

// coop-splitoverlay (Jep's 12-09 split playtest: joining his B1 lesson mid-scene, her pane showed its text over the cave with no
// backdrop and no Gate Key picture): the port reads a pack's members (GetPackFile) only where its own records say a pack was loaded
// (data_read.cpp's loaded_capacities, DataReadPackCapacity), and those records are each process's, outside the state set. The
// lesson's script read e29img.pak into the read buffer (_LOAD_CHR_FILE) before she joined; the set brought the pack's bytes and the
// script's pointers to it, but her copy had no record of a pack there, so each later _LOAD_TEXTURE found none of the lesson's
// pictures and each _DRAW_SPRITE failed ("illegal function call ext 504"). The sender's records of the packs in the set's memory
// (SnapshotStateHolds) now go with it, in place of this copy's records of that memory. Filled from this copy's own each time the
// list is made, as the quests'; its size first. DC_NETPLAY_MUTATE=pack_records_not_carried (twin): not put back, as before.
unsigned char g_snap_pack_records[512 * 1024];
COOP_CARRIED(g_snap_pack_records, "pack records", "the pack records of the packs in the set as it is taken (SnapPackRecordsFill), put back by SnapPackRecordsApply");

void SnapPackRecordsFill() {
    std::vector<unsigned char> records;
    dc::data::DataReadPackRecordsTake(SnapshotStateHolds, records);
    std::uint64_t size = records.size() + 8 <= sizeof g_snap_pack_records ? (std::uint64_t) records.size() : 0u;

    if (size == 0) {
        std::fprintf(stderr, "catchup: the pack records (%zu bytes) are more than the set's room for them (%zu): not carried\n", records.size(),
                     sizeof g_snap_pack_records - 8);
    }
    std::memcpy(g_snap_pack_records, &size, 8);
    std::memcpy(g_snap_pack_records + 8, records.data(), (std::size_t) size);
    std::memset(g_snap_pack_records + 8 + size, 0, sizeof g_snap_pack_records - 8 - (std::size_t) size);
}

void SnapPackRecordsApply() {
    std::uint64_t size = 0;

    std::memcpy(&size, g_snap_pack_records, 8);
    if (size == 0 || size + 8 > sizeof g_snap_pack_records) {
        return;
    }
    if (NetplayMutated("pack_records_not_carried")) {
        std::fprintf(stderr, "catchup: test: the state set's pack records not put back (pack_records_not_carried)\n");
        return;
    }
    const int taken = dc::data::DataReadPackRecordsPut(g_snap_pack_records + 8, (std::size_t) size, SnapshotStateHolds);

    std::fprintf(stderr, "catchup: the state set carries %d pack records (%llu bytes)\n", taken, (unsigned long long) size);
}

// coop-splitoverlay: the folder each event script reads its files from (editloop3's and edit_in's CurrentDir, set by the script's
// _SET_CURRENT_DIR as it starts) is a std::string, which the set's bytes leave out. Joined into the B1 lesson mid-scene, her copy's was
// empty, so the lesson's later _LOAD_CHR_FILE read "e29img2.pak" where his read "gedit/s99/chara/e29img2.pak": no pack, and its pages
// (e29_7 on) failed as above. Each folder now goes with the set: its length (4 bytes) then its text. DC_NETPLAY_MUTATE=script_dirs_not_carried
// (twin): not put back, as before.
namespace dc::game {
std::string &EdEventCurrentDir(); // port/src/game/editloop3.cpp (recipe)
std::string &EdInCurrentDir();    // port/src/game/edit_in.cpp (recipe)
} // namespace dc::game

unsigned char g_snap_script_dirs[1024];
COOP_CARRIED(g_snap_script_dirs, "script folders", "the event scripts' folders as the set is taken (SnapScriptDirsFill), put back by SnapScriptDirsApply");

std::string *ScriptDir(int which) {
    return which == 0 ? &dc::game::EdEventCurrentDir() : &dc::game::EdInCurrentDir();
}

void SnapScriptDirsFill() {
    std::memset(g_snap_script_dirs, 0, sizeof g_snap_script_dirs);
    for (int which = 0, at = 0; which < 2; which++) {
        const std::string &dir = *ScriptDir(which);
        const std::uint32_t size = dir.size() + 4 <= sizeof g_snap_script_dirs / 2 ? (std::uint32_t) dir.size() : 0u;

        std::memcpy(g_snap_script_dirs + at, &size, 4);
        std::memcpy(g_snap_script_dirs + at + 4, dir.data(), size);
        at += (int) sizeof g_snap_script_dirs / 2;
    }
}

void SnapScriptDirsApply() {
    if (NetplayMutated("script_dirs_not_carried")) {
        std::fprintf(stderr, "catchup: test: the state set's script folders not put back (script_dirs_not_carried)\n");
        return;
    }
    for (int which = 0, at = 0; which < 2; which++) {
        std::uint32_t size = 0;

        std::memcpy(&size, g_snap_script_dirs + at, 4);
        if (size + 4 <= sizeof g_snap_script_dirs / 2) {
            ScriptDir(which)->assign(reinterpret_cast<const char *>(g_snap_script_dirs + at + 4), size);
        }
        at += (int) sizeof g_snap_script_dirs / 2;
    }
    std::fprintf(stderr, "catchup: the state set carries the event scripts' folders: \"%s\" \"%s\"\n", ScriptDir(0)->c_str(), ScriptDir(1)->c_str());
}

// coop-pt1111e: the dialog framework's sessions (the open one and each talker's slot) and their windows with the state set, as data
// (dialog::WriteSessions, DialogNpcWriteWindows): the sessions' size and bytes, then the windows' size and bytes. Filled from this
// copy's own each time the list is made, as the quests'. DC_NETPLAY_MUTATE=dialog_session_not_carried (twin): not read back after
// the apply (the taker keeps its own, as before: her talk's dialog open with no session).
unsigned char g_snap_dialog[65536];
COOP_CARRIED(g_snap_dialog, "dialog", "the dialog sessions, windows and quest shop as the set is taken (SnapDialogFill), put back by SnapDialogApply");

void SnapDialogFill() {
    std::vector<uint8_t> sessions;
    std::string          windows;
    std::string          shop; // (coop-pt1111e: a quest's shop open, custom_shop's g_open, mid-visit)

    dc::dialog::WriteSessions(sessions);
    dc::dialog::DialogNpcWriteWindows(windows);
    dc::quest::CustomShopWrite(shop);
    std::memset(g_snap_dialog, 0, sizeof g_snap_dialog);
    if (12 + sessions.size() + windows.size() + shop.size() > sizeof g_snap_dialog) {
        std::fprintf(stderr, "catchup: the dialog sessions (%zu + %zu + %zu bytes) are more than the set's room for them: not carried\n", sessions.size(),
                     windows.size(), shop.size());
        return;
    }
    std::size_t at = 0;
    for (const std::string_view part : {std::string_view(reinterpret_cast<const char *>(sessions.data()), sessions.size()), std::string_view(windows),
                                        std::string_view(shop)}) {
        const std::uint32_t size = (std::uint32_t) part.size();

        std::memcpy(g_snap_dialog + at, &size, 4);
        std::memcpy(g_snap_dialog + at + 4, part.data(), part.size());
        at += 4 + part.size();
    }
}

void SnapDialogApply() {
    std::string_view parts[3];
    std::size_t      at = 0;

    for (std::string_view &part : parts) {
        std::uint32_t size = 0;

        if (at + 4 > sizeof g_snap_dialog) {
            return;
        }
        std::memcpy(&size, g_snap_dialog + at, 4);
        if (at + 4 + (std::size_t) size > sizeof g_snap_dialog) {
            return;
        }
        part = std::string_view(reinterpret_cast<const char *>(g_snap_dialog + at + 4), size);
        at += 4 + size;
    }
    if (parts[0].empty() || NetplayMutated("dialog_session_not_carried")) {
        return;
    }
    std::string why;

    if (!dc::dialog::ReadSessions(reinterpret_cast<const uint8_t *>(parts[0].data()), parts[0].size(), why)) {
        std::fprintf(stderr, "catchup: LINT: the state set's dialog sessions do not read here (%s): closed\n", why.c_str());
        return;
    }
    if (!dc::dialog::DialogNpcReadWindows(parts[1].data(), parts[1].size())) {
        std::fprintf(stderr, "catchup: the state set's dialog windows do not read here\n");
        return;
    }
    if (dc::dialog::IsSessionActive()) {
        std::fprintf(stderr, "catchup: the state set carries the open dialog session (%zu bytes, its choices bound again here)\n", parts[0].size());
    }
    // coop-pt1111e: a quest's shop open as the set was taken (its goods, keeper, lines and the prices it laid over), so its close
    // puts retail's prices back here too. DC_NETPLAY_MUTATE=quest_shop_not_carried (twin): not read back (the taker has none).
    if (!NetplayMutated("quest_shop_not_carried")) {
        if (!dc::quest::CustomShopRead(parts[2])) {
            std::fprintf(stderr, "catchup: the state set's quest shop does not read here\n");
        } else if (!parts[2].empty()) {
            std::fprintf(stderr, "catchup: the state set carries the open quest shop (%zu bytes)\n", parts[2].size());
        }
    }
}

// R2 (Jep 11-26): the co-op state registry's blocks that a resync, the state set or its apply read here (coop_state.hpp). The
// order numbers are the hand lists' order: the carried parts (settings to ready, 10-100) and the extras (quests, then dialog to
// ura open, 110-210) keep their wire order; the keep-own blocks (300-) only have hooks. The checksum's module parts are
// registered in netplay_checksum.cpp.
namespace {
using coop::state::TakeFor;

bool TakesTownPart(TakeFor kind) { // (a state file takes the town's parts in a town alone, as StateFileTakeParts did)
    return kind == TakeFor::Join || mode == GAME_MODE_EDIT;
}

COOP_STATE("settings", .order = 10, .carried_hash = SettingsPartHash, .carried_take = SettingsPartTake, .carried_put = SettingsPartPut);
COOP_STATE("place", .order = 20, .carried_hash = PlacePartHash, .carried_take = PlacePartTake, .carried_put = PlacePartPut);
COOP_STATE("toan step", .order = 30, .carried_hash = ToanStepPartHash, .carried_take = ToanStepPartTake, .carried_put = ToanStepPartPut);
COOP_STATE("town camera", .order = 40, .carried_hash = TownCameraPartHash, .carried_take = TownCameraPartTake, .carried_put = TownCameraPartPut);
// coop-pt1111e: the quests' progress, carried by a resync and (its text, its length first) by the state set.
COOP_STATE("quests", .order = 50, .carried_hash = QuestsPartHash, .carried_take = QuestsPartTake, .carried_put = QuestsPartPut, .extra_id = kExtraQuests,
           .extra = [](std::size_t *size) -> unsigned char * {
               SnapQuestsFill();
               *size = sizeof g_snap_quests;
               return g_snap_quests;
           },
           .put_after = [](bool applied) {
               if (applied) {
                   SnapQuestsApply();
               }
           });
COOP_STATE("members", .order = 60, .carried_hash = MembersPartHash, .carried_take = MembersPartTake, .carried_put = MembersPartPut); // coop-rc2 (swapcombo (A))
COOP_STATE("melt timer", .order = 70, .carried_hash = MeltPartHash, .carried_take = MeltPartTake, .carried_put = MeltPartPut);       // coop-meltdesync
// coop-fishpools: each player's own fishing record (a resync carries the save, not the state set); summed at kSlotBag too.
COOP_STATE("fish pools", .order = 80, .carried_hash = coop::FishPoolsHash, .carried_take = coop::FishPoolsTake, .carried_put = coop::FishPoolsPut,
           .slot = coop::state::kSlotBag, .sum_when = coop::OwnBags, .sum = coop::FishPoolsHash, .part = &g_parts.fish_pools);
COOP_STATE("own options", .order = 90, .carried_hash = OwnOptionsPartHash, .carried_take = OwnOptionsPartTake, .carried_put = OwnOptionsPartPut); // coop-settings
COOP_STATE("profile names", .order = 95, .carried_hash = ProfileNamesPartHash, .carried_take = ProfileNamesPartTake, .carried_put = ProfileNamesPartPut); // coop-p3join
COOP_STATE("carried blocks", .order = 105, .carried_hash = coop::state::CarriedBlocksHash, .carried_take = coop::state::CarriedBlocksTake,
           .carried_put = coop::state::CarriedBlocksPut); // pt0305: g_held, g_own, g_door_exts (coop_state.cpp)
// coop-hookpads: an open story start's ready check; coop-storyresync: with the state set too (an extra), as a catch-up goes by the set.
COOP_STATE("ready", .order = 100, .carried_hash = CoopWorldsReadyCarryHash, .carried_take = CoopWorldsReadyCarryTake, .carried_put = CoopWorldsReadyCarryPut,
           .extra_id = kExtraReady, .extra = CoopWorldsReadyExtra, .put_after = CoopWorldsReadyExtraPut);
// coop-pt1111e: the dialog framework's sessions, windows and quest shop (SnapDialogFill).
COOP_STATE("dialog", .order = 110, .extra_id = kExtraDialog,
           .extra = [](std::size_t *size) -> unsigned char * {
               SnapDialogFill();
               *size = sizeof g_snap_dialog;
               return g_snap_dialog;
           },
           .put_after = [](bool applied) {
               if (applied) {
                   SnapDialogApply();
               }
           });
// The current player's camera object's bytes, into this copy's own object (R2 step 5: the cameras and the draw's view pointers are
// each copy's (COOP_LOCAL), so the apply leaves this copy's pointers as they were: no keep-own pair).
COOP_STATE("partner camera", .order = 120, .extra_id = kExtraPartnerCamera,
           .extra = [](std::size_t *size) -> unsigned char * {
               coop::BodyScope two(coop::PlayerSlot(2)); // (R3 S11, Jep 11-28: player 2's camera by number, slot 1, the one it read in no scope)
               CCameraFollow  *camera = coop::CoopCameraObject();
               *size = sizeof *camera;
               return reinterpret_cast<unsigned char *>(camera);
           });
// coop-localfix: her town place, the host's. coop-fx51c: a state file's town place, camera and pause for her too (before, no file
// took them: she was put away and placed beside Toan).
COOP_STATE("town place", .order = 130, .extra_id = kExtraTownPlace, .extra = CoopTownSyncBytes,
           .take = [](TakeFor kind) {
               if (TakesTownPart(kind)) {
                   CoopTownSyncTake();
               }
           },
           .put_after = [](bool) {
               CoopTownSyncApply();
           });
// coop-splashmove: the link's pads as the set was taken (SnapPads).
COOP_STATE("link pads", .order = 140, .extra_id = kExtraLinkPads, .extra = [](std::size_t *size) -> unsigned char * {
    *size = sizeof g_snap_pads;
    return reinterpret_cast<unsigned char *>(&g_snap_pads);
});
// coop-mergecam: her town pause, the sender's.
COOP_STATE("town pause", .order = 150, .extra_id = kExtraTownPause, .extra = CoopP2TownPauseBytes,
           .take = [](TakeFor kind) {
               if (TakesTownPart(kind)) {
                   CoopP2TownPauseTake();
               }
           },
           .put_after = [](bool) { CoopP2TownPauseApply(); });
// coop-stage4 r4: each player's own Georama, the sender's (a set without it leaves this copy's as it is: cleared before the apply).
COOP_STATE("her georama", .order = 160, .extra_id = kExtraHerGeorama, .extra = CoopGeoramaSyncBytes,
           .take = [](TakeFor kind) {
               if (TakesTownPart(kind)) {
                   CoopGeoramaSyncTake();
               }
           },
           .before_apply = CoopGeoramaSyncClear, .put_after = [](bool) { CoopGeoramaSyncApply(); });
// coop-stage4 4e part 2: her event's due swap.
COOP_STATE("swap defer", .order = 170, .extra_id = kExtraSwapDefer, .extra = CoopTownSwapDeferBytes);
// opt8: every player's talk slot (a state set taken mid-talk: a merge's, a state file's). DC_NETPLAY_MUTATE=snap_talks_lost (twin): the
// slots emptied once the set is put back, as a set without them: the talk under way is lost there.
COOP_STATE("talks", .order = 180, .extra_id = kExtraTalks, .extra = CoopTownTalksBytes,
           .put_after = [](bool applied) {
               if (applied && NetplayMutated("snap_talks_lost")) {
                   std::size_t talks_size = 0;
                   std::memset(CoopTownTalksBytes(&talks_size), 0, talks_size);
               }
               if (applied) { // (x-town-talk-saved's line)
                   for (int k = 0; k < coop::kMaxPlayers; k++) {
                       if (CoopTalkOn(k)) {
                           std::fprintf(stderr, "coop-talk: the state set carries player %d's talk\n", k + 1);
                       }
                   }
               }
           });
// coop-small2: a script's menu open, carried local: the sender's, this copy waits for its end (a set without one leaves this copy's).
COOP_STATE("script menu", .order = 190, .extra_id = kExtraScriptMenu, .extra = CoopScriptMenuSyncBytes, .take = [](TakeFor) { CoopScriptMenuSyncTake(); },
           .before_apply = CoopScriptMenuSyncClear, .put_after = [](bool) { CoopScriptMenuSyncApply(); });
// coop-gateopen: the floors whose gate is open.
COOP_STATE("open gates", .order = 200, .extra_id = kExtraOpenGates, .extra = [](std::size_t *size) -> unsigned char * {
    return coop::OpenGatesBytes(size);
});
// coop-choosing: the back halves unlocked, as the open gates.
COOP_STATE("ura open", .order = 210, .extra_id = kExtraUraOpen, .extra = coop::UraOpenBytes);
// coop-gaprejoin: the party test hooks' progress (coop_party.cpp g_party_hooks): a catch-up joiner takes the host's; a state file keeps its own.
COOP_STATE("party hooks", .order = 212, .extra_id = kExtraPartyHooks, .extra = coop::PartyHooksBytes,
           .before_apply = [] { coop::PartyHooksKeep(true, g_state_file_applying); }, .keep_after = [] { coop::PartyHooksKeep(false, g_state_file_applying); });
// boxclock: the lone town clock's recording word as the set was taken (a join by the set replays from its tick: its first tick holds by it).
// coop-peerargs: whether the recording of the catch-up the set is taken for is ticking: a join's take names its catch-up's (a star join's own,
// SnapFrameStart sets it around the take); a state file's, the own. It read the swapped-in catch-up's (g_solo) as the take ran.
static int g_take_ticks = -1; // -1: no join's take running
COOP_LOCAL(g_take_ticks, "this copy's state set machinery (its shots, pads and file applies)");
COOP_STATE("clock word", .order = 215, .extra_id = kExtraClockWord, .extra = CoopTownClockWordBytes,
           .take = [](TakeFor) { CoopTownClockWordTake(g_take_ticks >= 0 ? g_take_ticks != 0 : RootCatch().so.on); },
           .put_after = [](bool applied) { CoopTownClockWordApply(applied); });

// coop-splitoverlay: the event scripts' folders (SnapScriptDirsFill).
COOP_STATE("script folders", .order = 217, .extra_id = kExtraScriptDirs,
           .extra = [](std::size_t *size) -> unsigned char * {
               SnapScriptDirsFill();
               *size = sizeof g_snap_script_dirs;
               return g_snap_script_dirs;
           },
           .put_after = [](bool applied) {
               if (applied) {
                   SnapScriptDirsApply();
               }
           });
// coop-splitoverlay: the pack records of the packs in the set (SnapPackRecordsFill).
COOP_STATE("pack records", .order = 216, .extra_id = kExtraPackRecords,
           .extra = [](std::size_t *size) -> unsigned char * {
               SnapPackRecordsFill();
               *size = sizeof g_snap_pack_records;
               return g_snap_pack_records;
           },
           .put_after = [](bool applied) {
               if (applied) {
                   SnapPackRecordsApply();
               }
           });
// coop-joinnpc: a scene's pack reads (each _LOAD_CHR_FILE slot's file, the scene's packs), read again where the set left their bytes out,
// after the pack records and the folders are put back.
COOP_STATE("scene reads", .order = 218, .extra_id = kExtraSceneReads, .extra = CoopWorldsSceneReadsBytes, .put_after = CoopWorldsSceneReadsApply);
// Each copy's own across an apply (the set carries their globals; these put this copy's back).
COOP_STATE("use prompt", .order = 300, .cls = coop::state::Class::Local, .why = "this copy's own prompt (coop-clownchest)",
           .before_apply = coop::UsePromptApplyBefore, .keep_after = coop::UsePromptApplyAfter);
COOP_STATE("question", .order = 310, .cls = coop::state::Class::Local, .why = "this copy's own question window (coop-soak3desync)",
           .before_apply = coop::QuestionApplyBefore, .keep_after = coop::QuestionApplyAfter);
COOP_STATE("own sound", .order = 320, .cls = coop::state::Class::Local, .why = "the special sound set, each copy's own (coop-soundset)",
           .before_apply = coop::OwnSoundApplyBefore, .keep_after = coop::OwnSoundApplyAfter);
COOP_STATE("own look", .order = 330, .cls = coop::state::Class::Local, .why = "the message look, each copy's own (coop-wave4)",
           .before_apply = coop::OwnLookApplyBefore, .keep_after = coop::OwnLookApplyAfter);
COOP_STATE("talk window", .order = 340, .cls = coop::state::Class::Local, .why = "this copy's own talk window (coop-wave2)",
           .before_apply = CoopTownTalkKeepBefore, .keep_after = CoopTownTalkKeepAfter);
COOP_STATE("wheel", .order = 350, .cls = coop::state::Class::Local, .why = "this copy's own wheel (coop-seed324)", .before_apply = coop::WheelApplyBefore,
           .keep_after = coop::WheelApplyAfter);
// coop-p1follows: on a floor the partner body's motion clock goes with the state set (coop-twinfix: a state file's too
// ).
COOP_STATE("partner motion", .order = 360, .take = [](TakeFor kind) {
    if (mode == GAME_MODE_DUNGEON) {
        coop::PartnerMotionTake();
    }
});
} // namespace

std::vector<SnapshotExtra> SnapExtras() {
    std::vector<SnapshotExtra> extras;

    coop::state::CheckRaw(SnapshotStateHolds); // R2 step 2: the source scan's regions and the registry agree (once)
    for (const coop::state::Block *b : coop::state::Blocks()) {
        if (b->extra == nullptr) {
            continue;
        }
        std::size_t    size = 0;
        unsigned char *start = b->extra(&size);

        if (start != nullptr) {
            extras.push_back({b->extra_id, start, size});
        }
    }
    return extras;
}

// coop-snapshot stage 4: the state set put back over this copy (the catch-up's apply; coop-stateload's file load too).
// The co-op partner (its g_bodies slot, in the state set for its fields) owns objects on this copy's C heap (its character
// and weapon are new'd, its packs and models loaded here): those pointers stay this copy's. The host had no partner loaded
// while it recorded alone, so the objects' contents carry nothing (the lockstep's start loads her anew).
bool g_state_file_applying = false; // coop-fx51c: a state file (a fixture) is being put back (StateFileApply)
COOP_LOCAL(g_state_file_applying, "this copy's state set machinery (its shots, pads and file applies)");

// A body's buffers as this copy made them: g_bodies is in the state set (its places, motions and members), but its pointers hold in this
// copy alone (heap made here: the sender's would point into another process).
struct BodyBuffers {
    CCharacter    *chara, *weapon, *hand;
    CTexAnimeData *tex_anime;
    u_int         *pack, *ex_pack;
    u_char        *model, *ex_model;
    u_char        *arena_base, *arena_buffer; // (its model arena: a weapon's reload allocates there without a body's)
    // coop-exchara: its chest motions (whose its CCharacter has, ex_chara) and their arena on ex_model, this copy's own heap
    u_char        *ex_arena_base, *ex_arena_buffer;
    int            ex_chara;
    int            weapon_mark;
    bool           weapon_loaded; // (with its pointer: round 3's rejoin crash drew a loaded weapon that was null here)
};
BodyBuffers BodyBuffersOf(const coop::Partner &body) {
    return {body.chara, body.weapon, body.hand, body.tex_anime, body.pack, body.ex_pack, body.model, body.ex_model, body.arena.base, body.arena.buffer, body.ex_arena.base,
            body.ex_arena.buffer, body.ex_chara, body.weapon_mark, body.weapon_loaded};
}
void BodyBuffersPut(coop::Partner &body, const BodyBuffers &own) {
    body.chara = own.chara;
    body.weapon = own.weapon;
    body.hand = own.hand; // coop-p2eyehand
    body.tex_anime = own.tex_anime;
    body.pack = own.pack;
    body.ex_pack = own.ex_pack;
    body.model = own.model;
    body.ex_model = own.ex_model;
    body.arena.base = own.arena_base;
    body.arena.buffer = own.arena_buffer;
    if (!coop::Mutated("ex_chara_shared")) { // (coop-exchara's twin: the sender's, as before)
        body.ex_arena.base = own.ex_arena_base;
        body.ex_arena.buffer = own.ex_arena_buffer;
        body.ex_chara = own.ex_chara;
    }
    body.weapon_mark = own.weapon_mark;
    body.weapon_loaded = own.weapon_loaded && own.weapon != nullptr;
}

// coop-six5 (wave 4's 3+3: the host's pane copies crashed in a seat body's town reload, CommandIMG writing into the sender's model
// buffer): every body's own buffers across the apply, players 3-6's too, not the partner's alone. DC_NETPLAY_MUTATE=
// state_set_partner_only (twin): the partner body's alone, as before. v04-addrcheck: a registry block, g_bodies' keeper
// (COOP_KEPT_BY("body buffers"), coop_core.cpp), its keep-own hook before every put.
BodyBuffers g_body_buffers_own[coop::kMaxPlayers] = {};
COOP_LOCAL(g_body_buffers_own, "this copy's own body buffers across a state set's apply (heap made here)");

void BodyBuffersKeep() {
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        g_body_buffers_own[k] = BodyBuffersOf(coop::g_bodies[k]);
    }
}

// coop-mainred4c (player 3's copy crashed as player 1 came back to town last): each body's own buffers back before the puts: the town
// place's put loads the partner's town body (CoopTownSyncApply), and it loaded it into the sender's buffers, another process's memory.
// DC_NETPLAY_MUTATE=body_buffers_after_puts (twin): after them, as before (StateSetApplyCore).
void BodyBuffersBack() {
    const bool every = !NetplayMutated("state_set_partner_only");
    const int  partner_slot = coop::PlayerSlot(2); // pair: the twin's old body (R3 S10: by its number; it was slot 1 outside any scope)

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        const BodyBuffers &own = g_body_buffers_own[k];

        if (every || k == partner_slot) {
            BodyBuffersPut(coop::g_bodies[k], own);
        }
        if (k >= 2 && NetplaySeatPlays(coop::PlayerFromWire(k + 1))) { // (the 3+3 test reads it: each seat's buffers this copy's own after the set)
            const bool kept = coop::g_bodies[k].pack == own.pack && coop::g_bodies[k].model == own.model && coop::g_bodies[k].chara == own.chara;

            std::fprintf(stderr, "netplay: state set at tick %lld: player %d's body buffers %s\n", (long long) g_link.tick, k + 1,
                         kept ? "this copy's own" : "the sender's");
        }
    }
}
COOP_STATE("body buffers", .order = 370, .cls = coop::state::Class::Local, .why = "each body's buffers, this copy's own heap (coop-six5, coop-mainred4c)",
           .before_apply = BodyBuffersKeep, .keep_after = [] {
               if (!NetplayMutated("body_buffers_after_puts")) {
                   BodyBuffersBack();
               }
           });

bool StateSetApplyCore(const std::vector<unsigned char> &unpacked, std::string &why, std::size_t *regions, std::size_t *bytes, coop::TakeWhy take) {
    // coop-v04-tellpending, a step now (coop-v04-steps): what this copy changed goes before the set replaces it
    coop::TransitionTakeState(take, coop::TakePart::Puts, "a state set's apply");
    coop::AudioSnapshotBefore(); // coop-pt1109c: the sound driver's track, before the set's words land
    PortTextureRebuildBefore(); // coop-floorjoin2
    std::size_t   menu_held = 0, menu_total = 0; // coop-offthread: this copy's own menu across the apply
    std::uint32_t menu_before = 0, menu_after = 0;

    coop::MenuWorkCensus(&menu_held, &menu_total, &menu_before);
    coop::state::AddrBefore(); // v04-addrcheck (dev builds): each COOP_SHARED_SUM block as this copy had it
    coop::state::BeforeApply(); // R2: each block's keep-own and clear (coop_state.hpp)
    const bool applied = SnapshotApplyBytes(unpacked.data(), unpacked.size(), why, regions, bytes, SnapExtras());
    coop::state::KeepAfter(); // (the bodies' own buffers among them: "body buffers")
    coop::MenuWorkCensus(&menu_held, &menu_total, &menu_after);
    // (x-town-stayermenu reads it: his menu open as she takes his set, her menu's globals stay hers)
    std::fprintf(stderr, "catchup: the state set holds %zu of the menu's %zu working globals; this copy's others across the apply: %08x before, %08x after\n",
                 menu_held, menu_total, menu_before, menu_after);
    coop::state::AddrCheck("a state set's apply"); // v04-addrcheck (dev builds): no other copy's address left in, before any put reads one
    const bool late = NetplayMutated("body_buffers_after_puts");

    coop::state::PutAfter(applied); // R2: each block's own put (the quests, dialog, cameras, town place, pause, Georama, script menu, talks)
    if (TestEnv("DC_NETPLAY_TEST_TICK_LINE") != nullptr) { // coop-houseexit (tests): as the take's line, on the copy that took it
        std::fprintf(stderr, "tickline: the state set's apply at tick %lld\n", (long long) g_link.tick);
        CoopTownCamTestLine(-2);
    }

    if (late) {
        BodyBuffersBack();
    }
    return applied;
}

// After a state set's apply: this copy's own textures, draw blocks and partner body made again over it.
// coop-floorjoin2 (Jep's 2026-10-25 playtest, note 36: "after that just had a black screen"): the game's texture table came
// with the state set, naming the sender's TBP0 and CBP keys, while the port's registry (not in the set) still held this
// copy's own: every draw missed. The registry is made again from the table and the staged pixels
// (PortTextureRebuildAfterApply). DC_NETPLAY_MUTATE=stale_texture_keys (x-floor-join -Case late's second twin): the
// registry as it was. coop-localfix (Jep's 2026-10-26: "Xiao is still invisible on P2s screen but visible on P1s"): the
// sender's partner textures out of the table before the registry is made again, and her town model loaded again after it.
// coop-applyspread (no hitches: the apply's tick was 70-85 ms on the copy taking a set, 13-24 ms of it the unpack): the whole set, its parts all
// in, unpacked on a thread of its own (a pure function of the bytes: every copy's apply alike) while the frames before the apply run; the apply
// waits for it (SnapUnpackPending), a frame or two, and takes its bytes. DC_NETPLAY_MUTATE=unpack_on_tick (twin): unpacked in the apply's tick.
void netplay_internal::SnapUnpackStart(const CatchRef &cx) {
    if (NetplayMutated("unpack_on_tick") || NetplayMutated("apply_one_tick")) { // (apply_one_tick: the whole apply in its tick, as before: this unpack and every texture made again)
        return;
    }
    auto job = std::make_shared<SnapJob>();

    job->kind = 3;
    job->began = std::chrono::steady_clock::now();
    job->bytes.swap(cx.s.in); // (the packed set: the job's alone now; a new set's first part clears cx.s.in again)
    cx.s.unpack = job;
    g_snap_threads++; // coop-cand58: NetplayStopThreads waits for it
    std::thread([job] {
        std::vector<unsigned char> out;

        job->diff_ok = SnapshotUnpack(job->bytes, out);
        job->bytes.swap(out);
        job->work_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - job->began).count();
        job->done.store(true);
        g_snap_threads--;
    }).detach();
}

bool netplay_internal::SnapUnpackPending(const CatchRef &cx) {
    return cx.s.unpack && !cx.s.unpack->done.load();
}

void StateSetAfterApply(const CatchRef &cx, PeerIx px, coop::TakeWhy take) {
    // coop-applyspread: the after step's parts, timed (the apply's one tick: which of its parts are the hitch)
    auto        part_at = std::chrono::steady_clock::now();
    std::string parts;
    const auto  part = [&](const char *name) {
        const auto now = std::chrono::steady_clock::now();
        char       one[64];

        std::snprintf(one, sizeof one, "%s%s %.1f", parts.empty() ? "" : ", ", name, std::chrono::duration<double, std::milli>(now - part_at).count());
        parts += one;
        part_at = now;
    };
    coop::StepsSeen(coop::StepKind::TakeState, "a state set applied"); // coop-v04-steps (the check's (b))
    // coop-v04-roles, a step now: the set names the game's player (its group resident, story and scene roles, apart); its members said (tests)
    coop::TransitionTakeState(take, coop::TakePart::Taken, "StateSetAfterApply");
    part("taken steps");
    // coop-v03pt2-chests2 (G3's item-13 probe, 11-30: a 633-unit, 146-degree camera sweep across every pane frame of the tick after the
    // fixture's apply): the apply puts the world, its camera and mglib's last tick view (g_tick_view, a state-set global) where the sender had
    // them, so the renderer's distance test (CheckCameraCut) compares the new camera with itself, and the next tick's list was blended from the
    // last one drawn before the apply. A join's, a resync's or a load's apply is a cut: the next tick's list is drawn whole, as Chronicle's own
    // loads cut theirs (MGPortCutInterpolation). DC_NETPLAY_MUTATE=apply_blends (twin): blended, as before.
    if (!NetplayMutated("apply_blends")) {
        dc::render::MGPortCutInterpolation();
    }
    if (mode == GAME_MODE_EDIT) {
        CoopTownSnapshotTexturesOut();
    } else if (mode == GAME_MODE_DUNGEON) {
        coop::PartnerSnapshotTexturesOut(); // coop-joinvisuals: the floor's, likewise
    }
    part("textures out");
    // repin (Chronicle 9418a550's Enhanced cloth): what this copy's cloths settled before is keyed by addresses the state set
    // has just filled with the sender's cloths; each settles again (draw-only: cloth feeds no tick, no checksum).
    ClothForgetSettled();
    part("cloth");

    if (!NetplayMutated("stale_texture_keys")) {
        // (coop-provenance: the rebuild decodes only pixels the state set carried, by its own rule: texture.cpp's carried;
        // DC_NETPLAY_MUTATE=carried_near, the class check's fix-off, puts its old 1 GB guess back, said here)
        const PortTextureRebuildReport r = PortTextureRebuildAfterApply();

        if (NetplayMutated("rebuild_every_slot")) { // (coop-applyspread's twin: texture.cpp makes every slot again, as before)
            std::fprintf(stderr, "catchup: test: every texture made again after the apply, none kept as drawn (rebuild_every_slot)\n");
        }
        if (NetplayMutated("carried_near")) {
            std::fprintf(stderr, "catchup: test: the texture rebuild took pixels within 1 GB of the manager as carried (carried_near)\n");
        }

        std::fprintf(stderr, "catchup: textures re-keyed after the apply: %d images (%d palettes), %d placeholders, %d moved, %d skipped, %d kept as drawn\n",
                     r.images, r.palettes, r.targets, r.moved, r.skipped, r.kept);
        coop::lobbymodels::DropStateGhosts(); // coop-ingamelobby: the sender's in-game lobby's textures are not this copy's
        // coop-joinatla (diagnostic, DC_COOP_TEXLOG=1): every texture slot the table holds now, and where its pixels are.
        if (TestEnv("DC_COOP_TEXLOG") != nullptr) {
            for (int i = 0; i < kTextureCount; i++) {
                const CTexture &tex = TexManager.textures[i];

                if (tex.name[0] == 0) {
                    continue;
                }
                const auto at = (std::uintptr_t) tex.image[0], base = (std::uintptr_t) read_buffer;

                std::fprintf(stderr, "texlog: slot %d \"%s\" block %d %dx%d bpp %d image %p clut %p arena %d read+%lld\n", i, tex.name,
                             (int) tex.block, (int) tex.width, (int) tex.height, (int) tex.bpp, (void *) tex.image[0], (void *) tex.clut,
                             ArenaContains(tex.image[0]) ? 1 : 0, at >= base ? (long long) (at - base) : -1LL);
            }
        }
    }
    part("texture rebuild");
    coop::SeatOpeningsStateSetApplied(); // coop-six6reds
    dc::render::Draw3DStateSetApplied(); // coop-pond: each draw record checked once against its model's bytes (a town's dug ground)
    coop::DrawBlocksSnapshotApplied(); // coop-keydoor: the mod's own draw blocks load again from this copy's files
    part("seats, draws, blocks");
    if (mode == GAME_MODE_EDIT) {
        CoopTownSnapshotApplied();
        // coop-loadbase (tests, DC_COOP_TEST_VILLAGER_SEED=<n>): the town's villager tables shuffled again from rand state n (the game's
        // own EdCreateVillagerTable; this copy's rand put back after), so states taken on other paths (the load rows' alone and
        // together states: house-solo, house-both) pick the same villagers when the town is built again: like for like, the first
        // decode of a villager's pictures paid in both or neither. Every copy alike at its apply: no copy differs from another.
        if (static const int seed = TestEnvInt("DC_COOP_TEST_VILLAGER_SEED", 0); seed != 0 && EditMapInfo != nullptr) {
            const unsigned int rand_was = PortRandState();

            PortRandSetState((unsigned int) seed);
            EdCreateVillagerTable(EditMapInfo);
            PortRandSetState(rand_was);
            std::fprintf(stderr, "coop: test: the town's villager tables shuffled from seed %d (this copy's rand kept)\n", seed);
        }
        // jointake: the texture slots after the apply and her model's load again (as the sender's at its take)
        std::fprintf(stderr, "catchup: the texture slots after the state set's apply %08x\n", CoopTownTextureSlotsHash());
    } else if (mode == GAME_MODE_DUNGEON) {
        coop::PartnerSnapshotApplied();
    }
    part("town or partner");
    coop::AudioSnapshotApplied(); // coop-pt1109c: the set's music on this copy's sound driver
    part("audio");
    CoopWorldsGeoramaAfterStateSet(mode == GAME_MODE_EDIT); // coop-staleaudit: the town's and the board's Georama copies take the save just given (the town stood in: the set's own, coop-joinparts)
    part("georama");
    coop::TransitionTakeState(take, coop::TakePart::Saved, "StateSetAfterApply"); // coop-settings: its own options kept
    part("saved steps");
    std::fprintf(stderr, "catchup: the after step's parts (ms): %s\n", parts.c_str());
}

// coop-snapshot stage 4, at the main loop's frame start (no game frame on the stack): the host takes its state set on a
// quiet tick; the joiner, landed (tick 0 reached), puts the whole set back and goes on from the host's tick S.
void SnapFrameStart(const CatchRef &cx, PeerIx px) {
    CostScope cost{g_costs.take_ms}; // (the take's frame start: all of it, the take with the town and Atla takes)
    SnapJobPoll(cx); // coop-offthread: a pack done off the game thread
    // jointake (the coordinator's option B, 11-12): a host with no partner in town loads her model on the frame between the state
    // set's checkpoint and its take (the take waits for two drawn frames after it), in a model set of its own, unused till the
    // take's TownLoad swaps it in (CoopTownPreloadForTake); one no take took up is let go (CoopTownPreloadDrop).
    if (SendsState(cx) && cx.s.on && cx.s.take_due) {
        if (mode == GAME_MODE_EDIT && g_frames_drawn >= cx.s.due_drawn + 1 && g_frames_drawn < cx.s.due_drawn + 2 && CoopTownPreloadForTake()) {
            CoopPerfSayTick("her model loaded ahead of the state set's take");
        }
    } else {
        CoopTownPreloadDrop("no state set's take due");
    }
    coop::DunTestAloneFrame(); // coop-soakfix3: DC_COOP_DUNTEST_ALONE (a host alone, before a join)
    // coop-soakfix3 test line (DC_NETPLAY_TEST_PLACE_LINE=1, tests/test_fixture_join.py::test_host_sits): this copy's place each time
    // it changes (game mode, the dungeon's task, the town's mode, the room's mode), so a row sees him go into a state a player
    // can sit in, and out of it on both copies.
    // coop-houseblack test hook (DC_NETPLAY_TEST_TOWN_TASK=V[:R]): player 2's copy (player R's), the first frame it is apart in a town, takes
    // gameTask V (0x191, GAME_TASK_SCRIPT_RUN: what Circle at the floor menu back to town leaves, coop-gateflow), for the
    // house-out merge it then sends its state set from (l-local-play -HouseOutCross).
    // coop-snapjoin: a menu held open past kSnapMenuWaitMs does not hold the join off (the take waited for good once, opening
    // resync log 2026-10-25).
    if (SendsState(cx) && cx.s.on && cx.s.take_due && mode == GAME_MODE_DUNGEON) {
        coop::FullMenuRetailToLocal();
        coop::FullMenuFullAtTake(); // coop-repinfix2: his menu beside the world, opened before the take (soak leave 2239)
    }
    if (SendsState(cx) && cx.s.on && cx.s.take_due) {
        CoopScriptMenuRetailToLocal(); // coop-small2: a script's menu opened apart goes on local on its opener's copy
    }
    if (SendsState(cx) && cx.s.on && cx.s.take_due && mode == GAME_MODE_EDIT) {
        CoopTownMenuRetailToLocal(g_link.player.n()); // coop-stage4 4c: one opened since the link started
        if (!g_link.player.host()) {
            CoopGeoramaHerToOwn(); // coop-stage4 r4: so too her Georama
        }
    }
    // coop-pt1106-lockup (Jep, 2026-11-06: a player joining a zone is not made to wait): in a town the wait only kept the joiner
    // black 3 s beside a menu that may stay open for minutes. Once the menu is up and its pack read (nothing of its own still
    // arriving) the set goes at once.
    const bool menu_settled = mode == GAME_MODE_EDIT && ((BtlMenuReadEndFlag != 0 && (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU : CoopTownIndoorP1Menu())) ||
                                                         (CoopGeoramaCarries() && ::GameMode != ED_MODE_GEORAMA_MENU_INIT));
    const int  menu_waited_ms = (int) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - cx.s.due_at).count();
    // coop-soakfix3 (Jep: a join never waits): a scene on a floor or his knock-out screens need no menu's wait (3 s of the joiner's
    // black): SnapshotQuietTick takes them under menu_ok, so menu_ok at once there.
    const bool floor_scene = mode == GAME_MODE_DUNGEON && (BtEventMode != 0 || gameTask == GAME_TASK_DEAD || gameTask == GAME_TASK_DEAD_CHANGE_CHARA ||
                                                           gameTask == GAME_TASK_CHARA_SELECT_LOOP);
    const bool menu_ok = cx.s.take_due && (menu_settled || floor_scene || menu_waited_ms > kSnapMenuWaitMs);

    // coop-snapjoin: a scene under way past kSnapSceneWaitMs (the mayor's, with player 2 following him in: the take waited
    // until the joiner gave up, w-town-apart -Case samebuilding -Snapshot, 2026-10-25): the catch-up's replay from the
    // checkpoint instead, as before snapshots, which plays the scene on her copy too.
    // coop-bldgsnap: not from a place checkpoint (PlaceCheckpoint): this copy never took that state itself, so its pads from
    // tick 0 would replay unlike its play (w-town-apart -Case outback: OUT OF SYNC, then a resync's reload). The take waits
    // for the scene (a talk, the room's event) to end, a Busy each second keeping the joiner from giving up; she plays on
    // where she stands meanwhile.
    // coop-stable1: the Busy and the wait for every checkpoint, not the place checkpoint's alone: a building-start checkpoint
    // (she follows him into the mayor's house during his scene) fell back to the pads after 8 s, and the pads made her copy
    // reload the town to go in by his door again (o-opening-resync house-during: "zone: RESET ... by CatchJoinTick"). Now the
    // take waits out the scene (kSnapSceneWaitMs, 3 minutes) while she plays on in his building. DC_NETPLAY_MUTATE=
    // snap_scene_short (twin): the 8 s fallback, as before.
    const int scene_wait_ms = NetplayMutated("snap_scene_short") ? 8000 : kSnapSceneWaitMs;

    if (SendsState(cx) && cx.s.on && cx.s.take_due && !SnapshotQuietTick(cx, px, menu_ok)) {
        COOP_LOCAL_FN(own) static auto busy_at = std::chrono::steady_clock::now();

        if (std::chrono::steady_clock::now() - busy_at > std::chrono::seconds(1)) {
            Busy busy{kBusyMagic, (std::uint32_t) g_link.player.n(), g_link.session, 0};

            LinkSend(px, &busy, sizeof busy);
            busy_at = std::chrono::steady_clock::now();
        }
        if (COOP_LOCAL_FN(log) static auto said_at = std::chrono::steady_clock::now(); std::chrono::steady_clock::now() - said_at > std::chrono::seconds(10)) {
            said_at = std::chrono::steady_clock::now();
            std::fprintf(stderr, "catchup: the %s join waits for a quiet frame (mode %d, task %d, room mode %d, town mode %d)\n",
                         cx.so.place ? "place checkpoint's" : "checkpoint's", (int) mode, (int) gameTask, CoopTownIndoorMode(), (int) ::GameMode);
        }
    }
    if (SendsState(cx) && cx.s.on && cx.s.take_due && !cx.so.place && !SnapshotQuietTick(cx, px, menu_ok) && std::chrono::steady_clock::now() - cx.s.due_at > std::chrono::milliseconds(scene_wait_ms)) {
        cx.s.take_due = false;
        cx.s.refused = true;
        if (!cx.so.replay && !cx.c.star_join) {
            MembersAlikeFrom(g_link.tick, g_link.source, "no quiet frame: the pads from tick 0");
        }
        std::fprintf(stderr, "catchup: no quiet frame for %d ms (a scene under way: mode %d, task %d): the pads from tick 0 instead\n", scene_wait_ms,
                     (int) mode, (int) gameTask);
    }

    // coop-ws5left (t-p2-houseout-view's waits, 182-238 ms unloaded, 289-353 beside a CPU hog): the stayer's merge, its place
    // checkpoint and link and then the state set's take (pack and parts, 80-100 ms), all ran between two of her drawn frames:
    // a 0.2 s freeze on the screen of the player who was there (Jep's rule: a join never makes her wait). The take now waits
    // for a frame drawn after the checkpoint, so the two halves fall in two frames.
    // (tests, DC_NETPLAY_TEST_TAKE_DRAWN=N: N drawn frames instead of 2, as a loaded PC's preparation holds it: coop-takestand's row, the merge's
    // stand command applied before the take)
    static const int take_drawn = TestEnvInt("DC_NETPLAY_TEST_TAKE_DRAWN", 2);
    const bool       drawn_since = g_frames_drawn >= cx.s.due_drawn + take_drawn;
    // coop-takeprep (the stayer's take held her game thread 13-16 ms at x-gate-flow-picker-p1-returns3's merges, Jep's rc1 run his
    // 53 ms): the take came two drawn frames after its checkpoint whether its preparation (SnapshotTakePrepare: the arenas' watch
    // and zero test, the set's room, 11-15 ms on threads of its own) was done or not; when not ("not prepared ahead": fast frames,
    // a loaded PC) the game thread tested every page (287 MB) and laid out fresh room itself. The take now waits for it as for the
    // drawn frames (the stayer plays on; only the joiner's black is the longer), kTakePrepWaitMs at most (then unprepared, said).
    // DC_NETPLAY_MUTATE=take_unprepared_ok (twin): no wait, as before.
    constexpr int kTakePrepWaitMs = 500;
    const bool    prep_waited = std::chrono::steady_clock::now() - cx.s.due_at > std::chrono::milliseconds(kTakePrepWaitMs);
    const bool    prep_ready = SnapshotTakePrepDone() || prep_waited || NetplayMutated("take_unprepared_ok");

    if (SendsState(cx) && cx.s.on && cx.s.take_due && drawn_since && SnapshotQuietTick(cx, px, menu_ok) && !prep_ready) {
        if (COOP_LOCAL_FN(log) static std::int64_t said_due = -1; said_due != cx.s.due_drawn) {
            said_due = cx.s.due_drawn;
            std::fprintf(stderr, "catchup: the state set's take waits for its preparation (%lld drawn frames after its checkpoint)\n",
                         (long long) (g_frames_drawn - cx.s.due_drawn));
        }
    }
    if (COOP_LOCAL_FN(log) static std::int64_t late_said = -1; SendsState(cx) && cx.s.on && cx.s.take_due && drawn_since && prep_ready && !SnapshotTakePrepDone() &&
                                           !NetplayMutated("take_unprepared_ok") && late_said != cx.s.due_drawn) {
        late_said = cx.s.due_drawn;
        std::fprintf(stderr, "catchup: the state set's preparation not done after %d ms: the take goes on unprepared\n", kTakePrepWaitMs);
    }

    // (a third player's join served by a copy that arrives itself, the other one's state on its way: its set is of the world after this copy's J. Taken before,
    // it was the world this copy came from, OUT OF SYNC from its first compare. DC_NETPLAY_MUTATE=serves_while_arriving (twin))
    const bool arriving = cx.star && g_link.player != g_link.source && (g_link.awaiting_sync || g_link.tick <= g_link.joined_at) && !NetplayMutated("serves_while_arriving");

    if (SendsState(cx) && cx.s.on && cx.s.take_due && drawn_since && prep_ready && SnapshotQuietTick(cx, px, menu_ok)&& (LateJoinTestTick() == 0 || g_link.tick >= LateJoinTestTick()) && !LoneRestTestHolds(cx) &&
        g_link.tick >= TakeHeldTestTick() && !g_test_take_held && !arriving) {
        std::string why;
        auto        start = std::chrono::steady_clock::now();

        if (!SnapshotQuietTick(cx, px)) {
            std::fprintf(stderr, "catchup: no frame without a menu for %d ms: the state set is taken with the menu open (%s)\n", menu_waited_ms,
                         menu_settled ? "at once, the menu has settled" : "after the wait");
        }
        // (coop-stage4 4e part 1: said when the set is taken mid-talk, his talk going on through the merge; x-town-stayermenu -Talk)
        if (mode == GAME_MODE_EDIT && (EdInteriorFlag != 0 ? CoopTownIndoorMode() == 3 : ::GameMode == ED_MODE_TALK)) {
            std::fprintf(stderr, "catchup: the state set is taken mid-talk (%s, room mode %d, town mode %d): the talk goes on through the merge\n",
                         EdInteriorFlag != 0 ? "a room" : "the town", CoopTownIndoorMode(), (int) ::GameMode);
        }
        cx.s.take_due = false;
        // R2: each block's take (her town place, pause and Georama, a script's menu, the partner body's motion clock: coop_state.hpp)
        g_take_ticks = cx.so.on ? 1 : 0; // (the clock word's take reads the recording of the catch-up this set is for)
        coop::state::BeforeTake(coop::state::TakeFor::Join);
        g_take_ticks = -1;
        CoopWorldsTestQuestAtTake(); // coop-pt1111e (a test hook)
        if (TestEnv("DC_NETPLAY_TEST_TICK_LINE") != nullptr) { // coop-houseexit (tests)
            std::fprintf(stderr, "tickline: the state set's take at tick %lld\n", (long long) g_link.tick);
            CoopTownCamTestLine(-1);
        }
        std::memcpy(g_snap_pads.synced, g_link.synced, sizeof g_snap_pads.synced);
        std::memcpy(g_snap_pads.previous, g_link.previous, sizeof g_snap_pads.previous);
        std::memcpy(g_snap_pads.routed, g_link.routed, sizeof g_snap_pads.routed);
        // coop-soakfix3: where the set was taken (a row's check that the join did not wait for him to leave a state he sits in)
        std::fprintf(stderr, "catchup: the state set's take: mode %d task %d town mode %d room mode %d at tick %lld\n", (int) mode,
                     mode == GAME_MODE_DUNGEON ? (int) gameTask : -1, mode == GAME_MODE_EDIT ? (int) ::GameMode : -1,
                     mode == GAME_MODE_EDIT ? CoopTownIndoorMode() : -1, (long long) g_link.tick);
        NetplayTestAtTake(cx, px, g_link.tick); // coop-question418 (a test hook)
        if (mode == GAME_MODE_DUNGEON && BtEventMode != 0) { // coop-joinfix: the join goes into his scene (37a)
            std::fprintf(stderr, "catchup: the state set is taken mid-scene (script %d, task %d, tick %lld)\n", (int) BtEventInfo.running_script_no,
                         (int) gameTask, (long long) g_link.tick);
        }
        // jointake: each step's share of the game thread said (the hooks above, the extras, the copy, after it)
        const auto                       hooked = std::chrono::steady_clock::now();
        const std::vector<SnapshotExtra> extras = SnapExtras();
        const auto                       extras_at = std::chrono::steady_clock::now();
        bool                             took = false;

        // coop-leaderbag (Jep): every bag home for the copy, as a link's tick has them: this runs at the frame's start, where a group leader's bag
        // is lent into the game's pack, and a set copied so had the taker lend it a second time (OUT OF SYNC).
        CoopWorldsInOwnBag(1, [&] { took = SnapshotTakeBytes(cx.s.bytes, why, extras); });
        const auto                       took_at = std::chrono::steady_clock::now();

        if (took) {
            cx.s.tick = g_link.tick;
            if (!cx.so.replay && !cx.c.star_join) { // (R1 11-27: from the take's own tick, the taker's replay's first)
                MembersAlikeFrom(cx.s.tick, g_link.source, "the state set's take");
                // coop-taketick: the step that follows is of the pads recorded before the take, and both copies step it: this one now, the taker as its first
                // after the apply. Its word (NetplayRecordedApart) was written while this player still counted as alone, so this copy stepped it alone and
                // the taker, who gets no word of it, apart. It is said again as the take has made it. DC_NETPLAY_MUTATE=take_tick_alone (twin): not.
                if (!cx.so.apart.empty() && (std::int64_t) cx.so.apart.size() == cx.s.tick && (cx.so.apart.back() != 0) != CoopWorldsStandsApart()) {
                    std::fprintf(stderr, "catchup: the state set's take changes how its tick is stepped: apart %d, it was said as %d\n", CoopWorldsStandsApart() ? 1 : 0, (int) cx.so.apart.back());
                    if (!NetplayMutated("take_tick_alone")) {
                        cx.so.apart.back() = CoopWorldsStandsApart() ? 1 : 0;
                    }
                }
            }
            cx.s.deltas = (std::uint32_t) cx.so.deltas.size(); // coop-soakapart2: the recorded changes the set holds
            CoopPerfSayTick("the state set's take", SnapshotLastTake().check_ms); // jointake: the take's whole tick (the take, sim, draw)
            if (mode == GAME_MODE_EDIT) { // jointake: the texture slots as taken (the taker says its own after the apply)
                std::fprintf(stderr, "catchup: the texture slots at the state set's take %08x\n", CoopTownTextureSlotsHash());
            }
            // coop-offthread: the copy alone on the game thread; the pack and the page list on a SnapJob's (taken up by SnapJobPoll)
            // (coop-reds2's fresh set, a fallback's, comes through here too: off the game thread like the first)
            auto job = std::make_shared<SnapJob>();

            if (cx.c.restarts > 0) {
                cx.c.restart_tick = cx.s.tick;
            }

            job->kind = 1;
            job->began = start;
            const SnapshotTakeStats taken = SnapshotLastTake();
            // (a test's write watch check is left out: it is said apart)
            job->tick_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() - taken.check_ms;
            {
                auto ms = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
                    return std::chrono::duration<double, std::milli>(b - a).count();
                };

                std::fprintf(stderr, "catchup: the state set's copy: %zu regions, %zu MB scanned, %zu MB kept; listing %.0f ms, copying %.0f ms (its zero test %.1f ms on %u threads)\n",
                             taken.regions, taken.scanned >> 20, taken.kept >> 20, taken.list_ms, taken.copy_ms, taken.scan_ms, taken.scan_threads);
                std::fprintf(stderr, "catchup: the take's steps on the game thread: hooks %.2f ms, extras %.2f ms, list %.2f ms, write watch %.2f ms (%zu MB of arenas watched), "
                             "zero test %.2f ms (%zu MB tested), layout %.2f ms, copy out %.2f ms, the take's end %.2f ms, after %.2f ms; %s\n",
                             ms(start, hooked), ms(hooked, extras_at), taken.list_ms, taken.watch_ms, taken.watched >> 20, taken.scan_ms,
                             taken.tested >> 20, taken.layout_ms, taken.emit_ms - taken.layout_ms,
                             ms(extras_at, took_at) - taken.list_ms - taken.copy_ms - taken.check_ms, ms(took_at, std::chrono::steady_clock::now()),
                             taken.prepared ? ("prepared ahead in " + std::to_string((int) (taken.prep_ms + 0.5)) + " ms on threads of its own").c_str()
                                            : "not prepared ahead");
                if (taken.check_missed >= 0) {
                    std::fprintf(stderr, "catchup: write watch check: %lld untested pages not zero (%.1f ms, not counted)\n", taken.check_missed, taken.check_ms);
                }
            }
            job->by_pages = cx.c.restarts == 0 && PageDiffLink(px); // coop-pagediff (coop-reds2: a fresh set goes whole)
            job->raw_send = false;
            job->bytes.swap(cx.s.bytes);
            std::fprintf(stderr, "pagediff: the state set goes %s (peer %s)\n", job->by_pages ? "by pages" : "whole",
                         NetSocketLearnsPeer() ? NetSocketPeerTextOf(px.k()) : Settings().peer.c_str());
            std::fprintf(stderr, "catchup: the state set's take came %lld drawn frames after its checkpoint\n", g_frames_drawn - cx.s.due_drawn);
            SnapJobStart(cx, job);
        } else {
            cx.s.refused = true;
            if (!cx.so.replay && !cx.c.star_join) {
                MembersAlikeFrom(g_link.tick, g_link.source, "no snapshot: the pads from tick 0");
            }
            std::fprintf(stderr, "catchup: no snapshot (%s): the pads from tick 0 instead\n", why.c_str());
        }
    }

    // coop-pagediff, the taker landed (tick 0 reached) with the sender's list in: its own state set, and the pages it needs.
    if (TakesState(cx) && cx.s.list_in && !cx.s.need_sent && !cx.s.asked_whole && cx.so.on && cx.c.active) {
        const auto  start = std::chrono::steady_clock::now();
        std::string why;
        std::size_t needed = 0;

        if (!SnapshotTakeBytes(cx.s.own, why, SnapExtras())) {
            cx.s.own.clear(); // every page needed
        }
        if (SnapshotPageNeed(cx.s.list, cx.s.own, cx.s.in_need, &cx.s.list_pages, &needed)) {
            cx.s.need_sent = true;
            std::fprintf(stderr, "pagediff: this copy needs %zu of the list's %zu pages (%lld ms) [t %lld]\n", needed, cx.s.list_pages,
                         (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(), LogMs());
        } else {
            cx.s.asked_whole = true;
            std::fprintf(stderr, "pagediff: the page list did not parse: asking for the whole state set\n");
        }
    }
    if (TakesState(cx) && cx.s.need_sent && !cx.s.answered && !cx.s.asked_whole &&
        std::chrono::steady_clock::now() - cx.s.said_at > std::chrono::milliseconds(kPageAgainMs)) {
        PageNeed need{};

        need.magic = kPageNeedMagic;
        need.player = (std::uint32_t) g_link.player.n();
        need.session = g_link.session;
        need.pages = (std::uint32_t) cx.s.list_pages;
        for (std::uint32_t first = 0; first < cx.s.in_need.size(); first += kPageNeedWords) {
            need.first = first;
            std::memset(need.words, 0, sizeof need.words);
            std::memcpy(need.words, cx.s.in_need.data() + first, std::min<std::size_t>(kPageNeedWords, cx.s.in_need.size() - first) * 4);
            LinkSend(px, &need, sizeof need);
        }
        cx.s.said_at = std::chrono::steady_clock::now();
    }
    if (TakesState(cx) && cx.s.diff_due && !cx.s.asked_whole) {
        const auto                 start = std::chrono::steady_clock::now();
        std::vector<unsigned char> diff, rebuilt;
        std::string                why = "the pages did not unpack";

        cx.s.diff_due = false;
        if (SnapshotUnpack(cx.s.in, diff) && SnapshotPageRebuild(cx.s.list, cx.s.own, cx.s.in_need, diff, rebuilt, why)) {
            std::fprintf(stderr, "pagediff: state set rebuilt from %zu bytes of pages sent (%zu came packed) and this copy's own: %zu bytes, the whole hash matches (%lld ms)\n",
                         diff.size(), cx.s.in.size(), rebuilt.size(),
                         (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
            cx.s.in.swap(rebuilt); // unpacked: SnapshotUnpack below takes it as it is
            cx.s.apply_due = true;
        } else {
            cx.s.asked_whole = true;
            cx.s.answered = false;
            cx.s.in.clear();
            std::fprintf(stderr, "pagediff: the rebuild failed (%s): asking for the whole state set\n", why.c_str());
        }
        cx.s.own.clear();
        cx.s.own.shrink_to_fit();
    }
    if (TakesState(cx) && cx.s.asked_whole && !cx.s.answered && std::chrono::steady_clock::now() - cx.s.said_at > std::chrono::milliseconds(kPageAgainMs)) {
        Busy whole{};

        whole.magic = kPageWholeMagic;
        whole.player = (std::uint32_t) g_link.player.n();
        whole.session = g_link.session;
        LinkSend(px, &whole, sizeof whole);
        cx.s.said_at = std::chrono::steady_clock::now();
    }

    if (TakesState(cx) && cx.s.apply_due && cx.so.on && cx.c.active && !StarApplyWaits(cx) && !SnapUnpackPending(cx)) {
        std::string why;
        std::size_t regions = 0, bytes = 0;
        auto        start = std::chrono::steady_clock::now();

        cx.s.apply_due = false;
        // coop-floorjoin2 (tests): what this copy was in when the state set landed: a floor-start checkpoint's scene flag
        // (the cave's floor 1: 103) set means the landing skipped the floor's opening scene.
        std::fprintf(stderr, "catchup: before the apply: task %d, event mode %d, script %d, scene flags 103 %d 100 %d\n", (int) gameTask,
                     (int) BtEventMode, (int) BtEventInfo.running_script_no, SaveData != nullptr ? (int) SaveData->GetGameFlag(103) : -1,
                     SaveData != nullptr ? (int) SaveData->GetGameFlag(100) : -1);
        // coop-b4arrive: a join over this copy's own arrival (the host's cut word names it): how far its screen showed it, the
        // state set about to land over it (said to the host with each word of the replay: SayCaught)
        if (g_link.cut_word.has() && g_link.cut_word == g_link.player) {
            cx.c.entrance_shown = g_own_black_key == OwnFloorKey() ? 0 : coop::ArrivalOwnShown(); // (none shown: from its start)
            std::fprintf(stderr, "catchup: this copy's own arrival showed %d record ticks before the state set landed\n", cx.c.entrance_shown);
        }
        // coop-localfix2: the state set came packed (SnapshotPack); unpacked here, or refused as broken. coop-applyspread: unpacked off
        // the game thread already (SnapUnpackStart) when its parts came whole; here only a set rebuilt from pages (or the twin's).
        std::vector<unsigned char> unpacked;
        bool                       whole = false;

        if (const std::shared_ptr<SnapJob> job = std::move(cx.s.unpack); job) {
            cx.s.unpack.reset();
            whole = job->diff_ok;
            unpacked.swap(job->bytes);
            std::fprintf(stderr, "catchup: the state set was unpacked off the game thread (%.1f ms there, done %.0f ms before the apply)\n", job->work_ms,
                         std::chrono::duration<double, std::milli>(start - job->began).count() - job->work_ms);
        } else {
            whole = SnapshotUnpack(cx.s.in, unpacked);
        }
        const auto                 unpacked_at = std::chrono::steady_clock::now(); // (coop-p2tick: the apply's steps, said below)

        if (!whole) {
            why = "the packed state set did not unpack";
        }
        CoopTownOwnCameraBefore(whole && cx.c.land_here); // coop-housecam2: the arriver's own town camera, its own screen's
        const bool applied = whole && StateSetApplyCore(unpacked, why, &regions, &bytes, coop::TakeWhy::StateSet);
        const auto core_at = std::chrono::steady_clock::now();

        if (applied) {
            cx.s.applied = true;
            g_link.tick = cx.s.in_tick;
            LeaverRestForget(); // (player 1 back to a group over a link that stays up: its count from here)
            if (!cx.c.star_join) { // (R1 11-27: its replay steps the sender's ticks from the set's: alike on both)
                MembersAlikeFrom(cx.s.in_tick, g_link.source, "the state set's apply");
            }
            // coop-fx51b: DC_NETPLAY_MUTATE=snap_own_rand (twin of the catch-up joins from a fixture): the taker's generator one
            // draw on from the host's after the apply, as a joiner that kept part of its own state: the first checksum parts them.
            if (NetplayMutated("snap_own_rand")) {
                rand();
                std::fprintf(stderr, "catchup: test: one draw of this copy's own after the apply (snap_own_rand)\n");
            }
            if (NetplayMutated("snap_pads_rest")) {
                LinkPadsRest(false);
            } else {
                std::memcpy(g_link.synced, g_snap_pads.synced, sizeof g_link.synced);
                std::memcpy(g_link.previous, g_snap_pads.previous, sizeof g_link.previous);
                std::memcpy(g_link.routed, g_snap_pads.routed, sizeof g_link.routed);
            }
            if (cx.so.pads.size() < (std::size_t) cx.s.in_tick * 2) {
                cx.so.pads.resize((std::size_t) cx.s.in_tick * 2, Neutral());
            }
            cx.c.have_to = std::max<std::int64_t>(cx.c.have_to, cx.s.in_tick);
            cx.c.lag_at_from = -1; // coop-reds2: the lag window starts again from here
            SnapDeltasSkip(cx, "held at the apply"); // coop-worlds: progress the host applied before its take is in the state set already
            CoopWorldsFloorLayoutAgain(); // the tests' layout line: the host's floor is here now
            CoopWorldsMergeStateIn();     // coop-localfix: from here this copy's player is player 1's

            // coop-floorjoin2 (Jep's 2026-10-25 playtest, note 36: "after that just had a black screen"): the game's texture
            // table came with the state set, naming the host's TBP0 and CBP keys, while the port's registry (not in the set)
            // still held this copy's own: every draw missed. The registry is made again from the table and the staged
            // pixels (PortTextureRebuildAfterApply). DC_NETPLAY_MUTATE=stale_texture_keys (x-floor-join -Case late's second
            // twin): the registry as it was.
            // coop-localfix (Jep's 2026-10-26: "Xiao is still invisible on P2s screen but visible on P1s"): the host's partner
            // textures out of the table before the registry is made again (they named this copy's pixels at the host's addresses:
            // only her shadow drew), and her town model loaded again after it.
            StateSetAfterApply(cx, px, coop::TakeWhy::StateSet);
            CoopTownOwnCameraAfter();
            {
                const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };

                const SnapshotApplyStats stats = SnapshotLastApply(); // coop-firsttick

                std::fprintf(stderr, "catchup: the apply's steps: unpack %.1f ms, the regions %.1f ms, after them %.1f ms; %zu MB of zero pages left as they were (%s)\n",
                             ms(start, unpacked_at), ms(unpacked_at, core_at), ms(core_at, std::chrono::steady_clock::now()), stats.left_zero >> 20,
                             stats.prepared ? "its arenas prepared" : "not prepared");
            }
            g_arrival.apply_to = NowMs(); // coop-offthread
            g_arrival.apply_from = g_arrival.apply_to - (std::int64_t) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            std::fprintf(stderr, "catchup: snapshot of tick %lld applied: %zu regions, %zu bytes (%lld ms); replaying from tick %lld [t %lld]\n",
                         (long long) cx.s.in_tick, regions, bytes,
                         (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(),
                         (long long) cx.s.in_tick, LogMs());
            // coop-fringefix: both clocks as the set leaves them (NowTime, the save's now_time), for the clock desync after a merge
            std::fprintf(stderr, "catchup: clock after the state set: NowTime %.3f, the save's %.3f\n", NowTime,
                         SaveData != nullptr ? SaveData->GetNowTime() : -1.0f);
            // coop-reversestart (tests): the floor-start scene flags as the state set leaves them. A copy that lands where it
            // stands (coop-snapjoin's land_here: no landing marks) holds only its own floor's flags before the apply, which its
            // own arrival sets some ten ticks in, so its "before the apply" line is a race with the set's arrival (x-floor-join
            // -StartJoin, coop-choosing 4 of 6 red): the scene counts as seen by the flags the set brings. DC_NETPLAY_MUTATE=
            // snap_scene_flags_lost (twin): the cave's floor 1 scene flag (103) cleared on this copy after the apply, as a set
            // that did not bring it.
            std::fprintf(stderr, "catchup: after the apply: task %d, event mode %d, script %d, scene flags 103 %d 100 %d\n", (int) gameTask, (int) BtEventMode,
                         (int) BtEventInfo.running_script_no, SaveData != nullptr ? (int) SaveData->GetGameFlag(103) : -1,
                         SaveData != nullptr ? (int) SaveData->GetGameFlag(100) : -1);
            CoopWorldsJoinedGroupApplied(g_link.tick); // R1: a running group's set: its worlds merge here (none for a pair's: its J's)
        } else {
            std::fprintf(stderr, "catchup: the snapshot could not be applied (%s): asking for the pads from tick 0\n", why.c_str());
            cx.s.said_refused = true;
            if (!cx.c.star_join) {
                MembersAlikeFrom(0, g_link.source, "the state set refused: the pads from tick 0");
            }
        }
        cx.s.in.clear();
        cx.s.in.shrink_to_fit();
    }

    // (coop-v04-answered: said once, on the channel, answered; before, every 200 ms while it waited for the pads from tick 0)
    if (TakesState(cx) && cx.s.said_refused && !cx.s.refused_told && cx.c.active && cx.c.have_to <= 0) {
        Busy refused{};

        refused.magic = kSnapRefusedMagic;
        refused.player = (std::uint32_t) g_link.player.n();
        refused.session = g_link.session;
        CtlSend(px, &refused, sizeof refused);
        cx.s.refused_told = true;
    }
}

// coop-resyncspread: while a resync's state goes over (Resync waits, NetplayTick returns with no tick), this copy's mode does not step.
// The game loop asks at each frame's start (NetplayFrameStart's answer, port/src/app/gameloop.cpp): a held frame runs no mode loop and
// its end (SplitFrameEnd) draws the area card instead (NetplayResyncHeldFrameEnd).
bool NetplayResyncHoldsFrame() {
    g_resync_go.frame_held = g_resync_go.on && g_link.up && g_link.resync_tick >= 0 && g_resync_go.tick == g_link.resync_tick &&
                             g_resync_go.session == g_link.session;
    return g_resync_go.frame_held;
}

// A held frame's end: the area card this copy's last load showed, on black, fading in as the resync's load's card does (64 a tick).
// Once the state is taken, the mode's end frame keeps it on the window (NetplayResyncKeepsFrame) and the resync's load's card starts
// at full (now_loading_keep_resync_card): one card from the held frames to the load's end, never black between nor a fade in again.
void NetplayResyncHeldFrameEnd() {
    if (!g_resync_go.frame_held) {
        return;
    }
    g_resync_go.frame_held = false;
    g_resync_go.card_frame = true;
    g_resync_go.card_shown = dc::game::now_loading_draw_resync_card(std::min(128, 64 * (g_resync_go.held_frames + 1))) || g_resync_go.card_shown;
    g_resync_go.held_frames++;
}

// The presentation's ask (NetplayHoldsJoinFrame): true for the frame after the last held one (the mode's end frame, nothing drawn), so
// the card stays up; the held frames themselves are shown.
bool NetplayResyncKeepsFrame() {
    if (g_resync_go.card_frame) {
        g_resync_go.card_frame = false;
        return false;
    }
    if (g_resync_go.keep_next) {
        g_resync_go.keep_next = false;
        return true;
    }
    return false;
}

// The resync's load is done (its first frame in the place): nothing kept any longer.
void NetplayResyncLoadDone() {
    g_resync_go.keep_next = false;
    g_resync_go.card_frame = false;
}
