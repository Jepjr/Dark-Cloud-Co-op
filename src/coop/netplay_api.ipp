// netplay.cpp's part: notices, pads and the link's questions. Included by netplay.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-worlds: a notice at the top left (the other player's news while apart, as a join's or leave's).
void NetplayShowNotice(const char *text) {
    SetNotice(text);
}

// coop-downrevive: a notice about one player, shown in that player's party row (row's words in place of its name), text the log's.
void NetplayShowPlayerNotice(coop::MaybePlayer player, const char *text, const char *row) {
    SetPlayerNotice(player.n(), text, row);
}

// coop-saveload: player 1's load from his menu (both copies step it; the host's own save is the one that counts): the
// host takes both copies to its state now, as DC_NETPLAY_LOAD_AT does, the resync marked as the load's.
// DC_COOP_MUTATE=saveload_noresync (twin): no resync, each copy keeps what its own load gave it.
void NetplayTiming(const char *what) {
    if (CoopDebug()) {
        std::fprintf(stderr, "netplay: timing: %s [t %lld]\n", what, LogMs());
    }
}

// coop-loadgap: the save is read some 17 ticks before the menu is done with it (NetplayMenuLoadResync), and with it player 1's copy alone has the loaded
// bags, key ring, fishing records and item ids: a check in between (they come every 60 ticks) read OUT OF SYNC, and the friend beside him was put out to
// catch up. The load's resync is set from the read on, so no check before it counts (CompareChecksum), and the menu's end draws it near. (Should the
// menu not end by then: they take his state all the same, and again at its end.) DC_NETPLAY_MUTATE=load_read_compared (twin): as before.
void NetplayMenuLoadRead() {
    if (!g_link.up || !Leads() || coop::Mutated("saveload_noresync")) {
        return;
    }
    std::fprintf(stderr, "netplay: player 1's save is read at tick %lld, linked\n", (long long) g_link.tick);
    if (g_link.resync_tick < 0 && !NetplayMutated("load_read_compared")) {
        ResyncCause("player 1 loaded a save from his menu", "NetplayMenuLoadRead");
        g_link.resync_tick = g_link.tick + g_link.delay + 120;
    }
}

void NetplayMenuLoadResync() {
    if (!g_link.up || !Leads() || coop::Mutated("saveload_noresync")) {
        return;
    }

    g_link.menu_load = true;
    ResyncCause("player 1 loaded a save from his menu", "NetplayMenuLoadResync");
    if (g_link.resync_tick < 0 || g_link.resync_tick > g_link.tick + g_link.delay + 30) {
        g_link.resync_tick = g_link.tick + g_link.delay + 30;
    }
    std::fprintf(stderr, "netplay: player 1 loaded a save at tick %lld; both take his state at tick %lld\n", (long long) g_link.tick,
                 (long long) g_link.resync_tick);
}

// coop-loadpull: player 1 loaded a save from his menu while apart (CoopWorldsLoaded, as the load's data is in and before the
// town's reload): what this copy recorded before it is not a catch-up's start (her replay would load her own save 0); the
// reload's mode end takes the next checkpoint (NetplayModeEnded), else the merge's link takes a place checkpoint.
void NetplayLoadPull() {
    if (RootCatch().so.on || !RootCatch().so.checkpoint.empty()) {
        std::fprintf(stderr, "catchup: player 1 loaded a save apart: this copy drops its %scheckpoint from before the load\n", RootCatch().so.place ? "place " : "");
    }
    RootCatch().so = Solo{};
}

// coop-savelocal (Jep 11-19, option C: the save and load screens run on their opener's copy alone, and list that player's own
// PC's saves): a save or load screen opening (InitMenuSave: the ring's Save or Load, the Georama's Save page). Linked, every
// menu is its opener's local engine, so no other copy steps it. A copy that records for a catch-up (alone, or apart) steps its
// screens in retail's mode, and a catch-up replays that recording on the joining copy: it would step this player's screen over
// the joiner's own saves (another list, another cursor, another confirm) and part. The recording ends here, as a load's did
// (NetplayLoadPull): a join or merge from here takes the next checkpoint (a mode's end) or the link's place checkpoint.
// DC_NETPLAY_MUTATE=savescreen_recorded (twin): the recording goes on through the screen, as before.
void NetplaySaveScreenOpens(int mode) {
    std::printf("coop-savelocal: a save screen opens on this copy (mode %d, player %d, link tick %lld)\n", mode, coop::LinkPlayer().n(),
                (long long) g_link.tick);
    // (the saves it lists, and where: the tests read whose saves each copy's screen shows)
    std::printf("coop-savelocal: its list: %s, in '%s'\n", NetplaySlotsList().c_str(), dc::save::SaveSlotsRoot().string().c_str());
    std::fflush(stdout);
    if (RootCatch().so.replay) {
        std::fprintf(stderr, "coop-savelocal: a save screen opens in a catch-up's replay (mode %d)\n", mode);
        return;
    }
    // (a place checkpoint too: with the snapshot off, a join replays from it)
    if ((!RootCatch().so.on && RootCatch().so.checkpoint.empty()) || NetplayMutated("savescreen_recorded")) {
        return;
    }
    if (RootCatch().c.active) { // (a catch-up under way sends from its snapshot; a menu open at its take goes on as a local engine)
        std::fprintf(stderr, "catchup: a save screen opens on this copy (mode %d) during a catch-up: its recording stays\n", mode);
        return;
    }
    std::fprintf(stderr, "catchup: a save screen opens on this copy (mode %d): it drops its checkpoint and recording (no replay steps it)\n", mode);
    RootCatch().so = Solo{};
}

namespace {
bool LanePad(int k, InputPadState &out); // (coop-onepath S3: below, NetplayJoinerPad's)
} // namespace

// coop-onepath S3: the game's pad (port 0). A joiner's lane is NetplayJoinerPad's (port k > 0 here is player k + 1's lane, the same read:
// the old callers of "port 1", player 2's pad by number, until their slices move them to NetplayJoinerPad).
bool NetplayPad(int port, InputPadState &out) {
    if (port < 0 || port >= coop::kMaxPlayers) {
        return false;
    }
    if (port > 0) {
        return LanePad(port, out);
    }
    PadsMergeTick(); // coop-padpick

    // coop-pt1106-batch (Jep's 2026-11-06 playtest, item 6: "Multiscreen now starts at the main menu instead of in game, so P2
    // can press things she shouldn't"): the lobby's handed window boots to its title and joins from there (coop-p2toan: never a
    // blank town of its own), so until its first link its title and front end take no presses, its controller's or anyone's:
    // the host's state brings it into the game. A friend's own copy (no handed controller) is as before, and so is this
    // window once it has linked (apart later, it plays on alone). DC_NETPLAY_MUTATE=handed_title_presses (twin): its presses
    // reach its title, as before.
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0;

    if (handed && !g_link.up && g_links_up == 0 && g_sessions_over == 0 && !NetplayMutated("handed_title_presses")) {
        const InputPadState held = InputGetPad(port);
        COOP_LOCAL_FN(log) static std::uint16_t said = 0;

        if (held.buttons != 0 && (held.buttons & ~said) != 0) {
            said = (std::uint16_t) (said | held.buttons);
            std::fprintf(stderr, "netplay: local: the handed window's title takes no presses before its link (controller %d held %04x)\n", port + 1,
                         (unsigned) held.buttons);
        }
        out = Neutral();
        return true;
    }

    // Player 2 with the menu's Join plays alone, until it links, with its own controller and no second
    // pad: two copies on one PC would otherwise both read controller 1 at their menus.
    if (!g_link.up && JoinMenu()) {
        out = OwnInput(RootCatch(), 2);
        out.connected = true;
        return true;
    }

    // coop-menustays: his town menu running on alone (the link went down under it, coop_townmenu GoesOnAlone: any player's menu or pause
    // since G9) takes his controller (NetplayAgreedPad): the world's pad is at rest under it, as linked (Route), so a press there never walks him.
    // DC_NETPLAY_MUTATE=alone_menu_walks (twin): his controller's, as before.
    if (!g_link.up && !RootCatch().so.on && CoopTownOwnMenuAlone() && !NetplayMutated("alone_menu_walks")) {
        out = Neutral();
        return true;
    }

    // One client hosting alone (not linked, no catch-up recording): its own controller, the one last pressed
    // (ActivePad), as at the title. Retail's read took the first pad, which on Jep's PC is not his (2026-10-21: the
    // controller worked on the menu and not in the game).
    if (!g_link.up && !RootCatch().so.on && Settings().one_client && g_link.player.host()) {
        out = OwnInput(RootCatch(), 1);
        out.connected = true;
        return true;
    }

    if (!g_link.up && !RootCatch().so.on) {
        return false;
    }

    // coop-pt1106-lockup: waiting to land where it stands, this copy still plays alone (CatchJoinTick).
    if (g_link.up && RootCatch().c.active && RootCatch().c.walk_wait) {
        out = OwnInput(RootCatch(), g_link.player.n());
        out.connected = true;
        return true;
    }

    out = g_link.routed[0];
    return true;
}

// coop: cameras
// coop-party: which player holds the game's menus (1 or 2) while the link is up, else 1.
bool NetplayPlayerPressed(coop::MaybePlayer player, std::uint16_t buttons) {
    return g_link.up && player.has() && (g_player_pressed[player.get().slot()] & buttons) != 0;
}

// coop-stage4 4c: a local town menu's pad: the player's agreed pad, and its own controller through a merge's own ticks (the menu it
// carries, while the lockstep's pads are not up yet): the menu moves on this copy alone, so nothing need agree.
// coop-scriptmenus: the player whose agreed pad is the game's (port 0) this tick, as the routing above set it (every copy alike): what an
// event's script reads, so whose its menus are.
int NetplayGamePadPlayer() {
    return g_link.up ? g_game_pad_player : NetplayHasPlayer() ? coop::LinkPlayer().n() : 1;
}

// coop-settings: one of the per-player options (Element Quick Select, Swap Keeps Lock-On, QTE Always Win) as the step reads it: the
// game pad's player's (whose pad DunMoveChara and a duel read) while linked together, every copy alike; this copy's own config alone.
// coop-fishjoin: while a world is stepped apart on two copies (a catch-up's ticks from its take to the merge) both read the row of the player
// whose world it is, which the set carries (NetplayOwnOptionsApart). Each read its own config, so a window opened there had player 1's Message
// Speed on his copy and the joiner's (or none) on the other. DC_WORLDS_MUTATE=stepped_apart_own (twin): each its own, as before.
static int OptionRowApart() {
    if (!g_link.up || !CoopWorldsSteppedApart() || CoopWorldsMutated("stepped_apart_own")) {
        return 0;
    }
    if (const int source = NetplayAlikeSource(); source != 0) {
        return source;
    }
    return NetplayJoiningAtMerge() ? g_game_pad_player : 0;
}
static bool PlayerOption(std::uint8_t bit) {
    const int row = OptionRowApart();

    if (row == 0 && (!g_link.up || CoopWorldsPairApart())) {
        return (OwnOptionBits() & bit) != 0;
    }
    const int player = row != 0 ? row : g_game_pad_player;

    return player >= 1 && player <= coop::kMaxPlayers && (g_player_options[player - 1] & bit) != 0;
}
bool CoopQuickSelectOn() {
    return PlayerOption(kOptQuickSelect);
}
bool CoopSwapKeepsLockOn() {
    return PlayerOption(kOptKeepsLock);
}
bool CoopQteAlwaysWin() {
    return PlayerOption(kOptQteWin);
}
// coop-p2controls: one player's own option, every copy alike while linked together (their row of the table), else this copy's
// own config: what that player's own ring reads (coop_wheel.cpp), whoever holds the game's pad.
// coop-seed324: the table while the link is up, apart too (a merge's lockstep ticks: the rings step there on every copy, and each
// copy's own config is its own player's alone); DC_COOP_MUTATE=slotown (twin): this copy's own config there, as before.
static bool PlayerOptionOf(int player, std::uint8_t bit) {
    if (!g_link.up || (CoopWorldsPairApart() && coop::Mutated("slotown"))) {
        return (OwnOptionBits() & bit) != 0;
    }
    return player >= 1 && player <= coop::kMaxPlayers && (g_player_options[player - 1] & bit) != 0;
}
bool CoopQuickSelectOnFor(coop::MaybePlayer player) {
    return PlayerOptionOf(player.n(), kOptQuickSelect);
}
// coop-dpadwheel: game.chara_quick_select, the stepped player's (DunMoveChara's own ring) and one player's own (their co-op ring).
bool CoopCharaQuickSelectOn() {
    return PlayerOption(kOptCharaQuick);
}
bool CoopCharaQuickSelectOnFor(coop::MaybePlayer player) {
    return PlayerOptionOf(player.n(), kOptCharaQuick);
}
bool CoopSwapKeepsLockOnFor(coop::MaybePlayer player) {
    return PlayerOptionOf(player.n(), kOptKeepsLock);
}
// coop-wave2: the message speed of player's own talks: their row, every copy alike while linked together; this copy's own config else.
// DC_NETPLAY_MUTATE=message_speed_shared (twin): player 1's for every talk, as when Message Speed was a shared key.
bool CoopMessagesFastFor(coop::MaybePlayer player) {
    if (NetplayMutated("message_speed_shared") && g_link.up && !CoopWorldsPairApart()) {
        player = coop::kHost;
    }
    return PlayerOptionOf(player.n(), kOptFastMessages);
}
// coop-wave2: the message speed of the windows every player shares (retail's EdInitMesParam and the floor events' init read it): player
// 1's row while linked together, every copy alike; own (this copy's own config) apart or alone.
bool CoopSharedMessagesFast(bool own) {
    if (const int row = OptionRowApart(); row >= 1 && row <= coop::kMaxPlayers) {
        return (g_player_options[row - 1] & kOptFastMessages) != 0;
    }
    if (!g_link.up || CoopWorldsPairApart()) {
        return own;
    }
    return (g_player_options[0] & kOptFastMessages) != 0;
}
int CoopOptionPlayer() {
    return g_link.up && !CoopWorldsPairApart() ? g_game_pad_player : NetplayHasPlayer() ? coop::LinkPlayer().n() : 1;
}

// coop-wave3 part 2: the camera pad. A camera whose player plays on this copy turns by that player's controller as read now (the
// right stick, R1, L1 and L2: the freshest read, the one the steer row goes out with), not by the agreed pad that comes the input
// delay later: turning answers at once. Everything else is the agreed pad (the left stick the camera leans with, Circle's swing).
// A port's pad the routing held (another's menu claim, a ring) or a menu of the player's own on this copy holds the camera still.
// Another copy's player's camera here is never drawn and the step reads none (the steer row): it keeps the agreed pad (false).
// DC_NETPLAY_MUTATE=camera_agreed_pad (twin): every camera turns by the agreed pad, as before.
// (whose camera port's is: port 0 the game pad's player, port 1 the body's this copy presents beside it)
// coop-foldlink (v0.3 same rules): port 1 is this copy's own player's camera on every copy whose player is not the game pad's
// (players 2-6 alike: SteerOwnAngle's port 1 is the copy's own body, OwnSlot). It was "the other of the two", player 2 on every
// copy, so a player 3-6's camera never took its own fresh pad and turned by the agreed one, the input delay later.
// DC_NETPLAY_MUTATE=camera_port_two (twin): the other of the two, as before.
int CameraPortPlayer(int port) {
    if (port == 0) {
        return g_game_pad_player;
    }
    if (g_link.player.has() && g_link.player.n() != g_game_pad_player && !NetplayMutated("camera_port_two")) {
        return g_link.player.n();
    }
    return coop::OtherOf(g_game_pad_player); // sixlint: the game pad's player's own copy: port 1 its partner body's, players 1 and 2 swapped or not
}

int NetplayCameraPortPlayer(int port) {
    return CameraPortPlayer(port);
}

// (the camera of port's player is held this tick: a routing hold, its own menu or ring)
// coop-camfix (the six5 Georama cursor red on main): the pad the routing gave the camera's own player. Ports 0 and 1 route players 1 and
// 2's pads (g_link.routed); players 3-6 have no routing of their own, so theirs is their agreed pad (their menus and rings hold their
// camera below). coop-fold-link made port 1 a player 3-6's own camera on its copy and read routed[1], player 2's pad, against player 3's
// agreed one: the two differed whenever player 3's stick came agreed, so its camera stood held (it turned only within the input delay).
// DC_NETPLAY_MUTATE=camera_routed_port (twin): the port's routed pad whoever's camera it is, as before.
// (R3 S7b: player's routed pad, 1-6, one rule for its camera and its doors: NetplayRoutedPadOf)
// coop-onepath S3: player p's routed pad is routed[p - 1] for every player (player 1's the game's pad, port 0; a joiner's its lane, Route).
const InputPadState &CameraRouted(int port, int player) {
    if (player >= 1 && player <= coop::kMaxPlayers && !NetplayMutated("camera_routed_port")) {
        return g_link.routed[player - 1];
    }
    return g_link.routed[port];
}

// R3 S7b (Jep): player's routed pad (player 1: the game's pad; 2-6: their lanes, as CameraRouted), for a walker's doors and
// the game's pad while a town event it started runs; false while not linked.
bool NetplayRoutedPadOf(coop::MaybePlayer player, InputPadState &out) {
    if (!g_link.up || player.none()) {
        return false;
    }
    out = g_link.routed[player.get().slot()];
    return true;
}

bool CameraHeld(int port, int player) {
    constexpr std::uint16_t kCamera = kInputR1 | kInputL1 | kInputL2;
    const InputPadState    &routed = CameraRouted(port, player);
    const InputPadState    &agreed = g_link.synced[player - 1];

    return routed.right_x != agreed.right_x || routed.right_y != agreed.right_y || (routed.buttons & kCamera) != (agreed.buttons & kCamera) ||
           coop::FullMenuOpenFor(player) || coop::ElementRingOpen(coop::PlayerFromWire(player)) || coop::PlayerInMenu(player);
}

bool NetplayCameraPad(int port, InputPadState &out) {
    if (!g_link.up || port < 0 || port > 1 || NetplayMutated("camera_agreed_pad")) {
        return false;
    }
    const int player = CameraPortPlayer(port);

    if (player != g_link.player.n()) {
        return false;
    }
    constexpr std::uint16_t kCamera = kInputR1 | kInputL1 | kInputL2;
    const InputPadState    &routed = CameraRouted(port, player);
    const bool              held = CameraHeld(port, player);

    out = routed;
    if (held) {
        out.right_x = out.right_y = kInputAxisCentre;
        out.buttons = (std::uint16_t) (out.buttons & ~kCamera);
    } else {
        out.right_x = g_link.last_input.right_x;
        out.right_y = g_link.last_input.right_y;
        out.buttons = (std::uint16_t) ((out.buttons & ~kCamera) | (g_link.last_input.buttons & kCamera));
    }
    return true;
}

// coop-mousecam: each link tick, the mouse's motion gathered by the filter becomes this tick's turn (radians, at Kazarov's own
// sensitivity and invert), at most the dungeon camera's full-stick turn a tick (0.04): the rest is carried to the next ticks (up to
// a second's worth), so a quick flick turns the camera all the way, a little later, and no camera reader sees more than a stick.
constexpr float kMouseCamTickRadians = 0.04f;

void MouseCamTick() {
    if (g_mouse_cam.tick == g_link.tick) {
        return;
    }
    g_mouse_cam.tick = g_link.tick;
    const InputMouseSettings &settings = InputGetMouseSettings();
    const float               per = settings.sensitivity * 3.14159265f / 180.0f;
    float                     yaw = g_mouse_cam.carry_yaw + g_mouse_cam.dx * per;
    float                     pitch = g_mouse_cam.carry_pitch + (settings.invert_y ? g_mouse_cam.dy : -g_mouse_cam.dy) * per;

    g_mouse_cam.dx = g_mouse_cam.dy = 0.0f;
    g_mouse_cam.yaw = std::clamp(yaw, -kMouseCamTickRadians, kMouseCamTickRadians);
    g_mouse_cam.pitch = std::clamp(pitch, -kMouseCamTickRadians, kMouseCamTickRadians);
    g_mouse_cam.carry_yaw = std::clamp(yaw - g_mouse_cam.yaw, -60.0f * kMouseCamTickRadians, 60.0f * kMouseCamTickRadians);
    g_mouse_cam.carry_pitch = std::clamp(pitch - g_mouse_cam.pitch, -60.0f * kMouseCamTickRadians, 60.0f * kMouseCamTickRadians);
}

// The mouse's share of the camera of port this tick, in a reader's stick units (rate: the radians its full stick turns a tick):
// x turns (as the right stick's x), y tilts (as its y: mouse up looks up). False and none unless the camera is this copy's own
// player's and not held (NetplayCameraPad's rule); an unread share is spent, never stored up behind a menu.
bool NetplayCameraMouse(int port, float rate, float &x, float &y, bool take_x, bool take_y) {
    x = y = 0.0f;
    if (!g_link.up || port < 0 || port > 1 || !MouseCamOn() || NetplayMutated("camera_agreed_pad")) {
        return false;
    }
    MouseCamTick();
    const int player = CameraPortPlayer(port);

    if (player != g_link.player.n() || CameraHeld(port, player)) {
        g_mouse_cam.carry_yaw = g_mouse_cam.carry_pitch = 0.0f;
        return false;
    }
    x = g_mouse_cam.yaw / rate;
    y = -g_mouse_cam.pitch / kMouseCamTickRadians;
    if ((take_x && g_mouse_cam.yaw != 0.0f) || (take_y && g_mouse_cam.pitch != 0.0f)) {
        g_mouse_cam.said_yaw += take_x ? g_mouse_cam.yaw : 0.0f;
        if (g_mouse_cam.said_tick < 0) {
            g_mouse_cam.said_tick = g_link.tick;
            g_mouse_cam.said_from = coop::SteerOwnAngle(port); // (the angle as this second's turn begins, before this tick's share)
        }
        if (g_link.tick - g_mouse_cam.said_tick >= 60) {
            std::fprintf(stderr, "coop-mousecam: player %d's camera (port %d) turned by the mouse %.3f radians from link tick %lld to %lld, its angle %.3f then, now %.3f\n",
                         player, port, g_mouse_cam.said_yaw, (long long) g_mouse_cam.said_tick, (long long) g_link.tick, g_mouse_cam.said_from,
                         coop::SteerOwnAngle(port));
            g_mouse_cam.said_yaw = 0.0f;
            g_mouse_cam.said_tick = -1;
        }
        // (one reader a tick takes each axis it reads: a second reader of the same camera sees none of it)
        g_mouse_cam.yaw = take_x ? 0.0f : g_mouse_cam.yaw;
        g_mouse_cam.pitch = take_y ? 0.0f : g_mouse_cam.pitch;
    }
    return true;
}

// coop-six5 F0b: player p's steer row as the copies agreed on it this tick (kInputNoSteer: none).
bool NetplayPlayerHasPort(coop::MaybePlayer player) {
    constexpr int kGamePorts = 2; // (the PS2's pads, R2: players 3-6 never read a game port)

    return player.has() && player.n() <= kGamePorts; // (a port index)
}

bool NetplayCopyPlays(coop::MaybePlayer player) {
    return g_link.up && player.has() && (CopiesAt(g_link.tick) & CopyBit(player.get())) != 0;
}

bool NetplayOwnPadsCount() {
    return NetplayCopyPlays(g_link.player) && g_link.tick >= g_link.live_from[g_link.player.get().slot()];
}

// pt4-sendlist (Jep's playtest 4 #9: player 1 apart from the joiners' group could send to player 2 alone, the joiners to everyone): player is
// in this game wherever it plays, on every copy alike: its copy in this lockstep, or a player of this link (its own options' row, every copy's by
// kCmdOwnOptions and the state set: it was its profile name, which a player without a profile never sends, so one apart had no party row and no
// place in the send list: DC_NETPLAY_MUTATE=in_game_by_name (twin), as before; the host, player 1; this copy's own and its link's other end; the host's joiners apart, and the host-less group it relays) not gone (MembersGone: a quit, a leave or
// a drop, on its tick on every copy). A player apart, in a group of its own, is in it. Was read as "in this copy's lockstep" (NetplayCopyPlays).
bool NetplayPlayerInGame(coop::MaybePlayer player) {
    if (player.none()) {
        return false;
    }
    if (NetplayCopyPlays(player)) {
        return true;
    }
    return (MembersGone() & CopyBit(player.get())) == 0 && (player == coop::kHost || player == g_link.player || player == g_link.peers[0].player ||
                                                       ((NetplayApartFromHost() | g_link.hostless) & CopyBit(player.get())) != 0 ||
                                                       (NetplayMutated("in_game_by_name") ? g_player_names[player.get().slot()][0] != '\0'
                                                                                           : (g_player_options[player.get().slot()] & kOptInGame) != 0));
}

// (NetplayPlayerInGame counts a pair's partner whose link dropped: no command said it gone. The lobby's seat is its player's till they leave or drop.)
bool NetplaySeatPlayed(coop::PlayerNum player) {
    return player.host() || NetplayCopyPlays(player) || (NetplayApartFromHost() & CopyBit(player)) != 0 || RosterHostless().has(player) ||
           coop::lobby::SeatHeld(player.slot() + 1);
}

bool NetplayTestNamed(const std::string &name) {
    return std::any_of(std::begin(g_player_names), std::end(g_player_names), [&](const char *row) { return name == row; });
}

std::int32_t NetplayPlayerSteer(int player) {
    if (!g_link.up || player < 1 || player > coop::kMaxPlayers) {
        return kInputNoSteer;
    }
    return g_link.synced[player - 1].steer;
}

// coop-wave3: the steer row of the pad the step reads on a port this tick (kInputNoSteer: none, the game reads its camera).
// (coop-onepath S3: port k > 0 is player k + 1's lane, as NetplayPad)
std::int32_t NetplaySteer(int port) {
    if (port < 0 || port >= coop::kMaxPlayers || (!g_link.up && !RootCatch().so.on)) {
        return kInputNoSteer;
    }
    // coop-joinbuilds: waiting to land where it stands, this copy plays alone on its own pad (NetplayPad's): its stick by its own camera. The resting
    // pads' row turned it along the map. DC_NETPLAY_MUTATE=wait_steer_rests (twin): that row, as before.
    if (g_link.up && RootCatch().c.active && RootCatch().c.walk_wait && !NetplayMutated("wait_steer_rests")) {
        return kInputNoSteer;
    }
    return g_link.routed[port].steer;
}

bool NetplayMenuPad(coop::MaybePlayer player, InputPadState &out) {
    if (!g_link.up || player.none()) {
        return false;
    }
    // (coop-replayseats: not in a star joiner's replay of the group's ticks, where its own player is not in the group till J: the recorded
    // lane there, as the group had it. DC_NETPLAY_MUTATE=replay_menu_own (twin): its live controller, as before)
    // (R1 step 6: by the schedule: its own controller while no lockstep (a catch-up's S..J, a star joiner's before its state set), the agreed
    // lane in a lockstep, a star join's replay of the group's too)
    const bool own = player == g_link.player && (NetplayNoLockstep() || (NetplayMutated("replay_menu_own") && NetplayTwinReplayTicks()));

    out = own ? OwnInput(RootCatch(), player.n()) : g_link.synced[player.get().slot()];
    return true;
}

bool NetplaySeatInSession(coop::MaybePlayer player) {
    SeatsOn();
    return player.joiner() && g_seats.listed[player.n()]; // (the test seats: 3-6, and 2 under the seat swap: SeatsRead)
}

const char *NetplaySeatName(coop::MaybePlayer player) {
    return NetplaySeatInSession(player) ? g_seats.name[player.n()] : "";
}

bool NetplaySeatFull(coop::MaybePlayer player) {
    return NetplaySeatInSession(player) && g_seats.full[player.n()];
}

// coop-stayer36b (step 3, v0.3 same rules: the pair partner is a player, not player 2): the player whose body the pair layer steps as its
// partner (PartnerStep, "her" walk), alike on every copy: linked, player 2 when it is in the lockstep's copies, else the lowest player in them
// past the host (a lone host linked player 3 first: coop-stayer36b1/2); apart, the host's peer 0's player, a joiner's own. Player 2's body
// was the partner whoever the link's other end was: a phantom player 2 walked where player 3 stood (test_stayerany).
// DC_NETPLAY_MUTATE=pair_partner_slot_two (twin): player 2 always, as before.
int NetplayPairPartner() {
    if (NetplayMutated("pair_partner_slot_two")) {
        return 2; // pair: the twin's old pair
    }
    if (!g_link.up) {
        const int own = g_link.player.host() ? g_link.peers[0].player.n() : g_link.player.n();

        return own >= 2 && own <= coop::kMaxPlayers ? own : 2; // pair: no link's other end known: player 2's, as before
    }
    // (for the link's life, not by the lockstep's copies: a partner that changed as another player came in, player 2 star-joining a pair
    // of the host and player 3, left player 3's copy with no pair state of player 2's: OUT OF SYNC at its first checksum)
    return g_link.pair_partner.n(); // (netplay.hpp's int)
}

// B seat runs, G2 (Jep 12-01): whether this copy is a star joiner: a joiner whose link's pair partner is another player (the host's group runs
// on with it, and its way back is the host's star take-back). The pair partner itself, any player 2-6 (the lobby seated the joiner at 3, or
// player 2 left first), comes back by the pair's own link, as player 2 does. Apart (the link down) the last link's word stands. It was read
// by number (player 3 or more): a pair partner at 3 held its ready word through its whole entrance on a floor ("not ready mid-arrival", the
// star take-back's rule), and the entrance window closed before the merge (test_entrance's follower row at seat 3).
// DC_NETPLAY_MUTATE=star_joiner_by_number (twin): player 3 or more, as before.
bool NetplayStarJoiner() {
    if (NetplayMutated("star_joiner_by_number")) {
        return PastFirstSeat(g_link.player); // (the twin: past player 2 by number, as before)
    }
    return g_link.player.joiner() && g_link.player != g_link.pair_partner;
}

// coop-starleave (Jep 12-01; G17's 3-copy town row: player 2 quit with player 3 in the star, the host heard it, "player 2 is gone (it left)",
// and player 2's town body stood shown and drawn on the host's and player 3's copies to the end): the pair partner stays the pair partner
// for the link's life (above), and the bodies' rules (TownBodyPlays, BodySlotPlays, PlayerBodyPlays) played it for that reason alone, while
// a seat's body (players 3-6) plays only while its copy is in the lockstep's set. With a star the link outlives the pair partner's leave or
// drop, so its body played on. Now: its body plays unless it is gone (MembersGone: out by a members command, a leave, a drop or a quit, on
// its tick on every copy alike; a split out of the group is not gone: its trade and member go on, its body by
// OutOfLinkedGroup below). A plain pair's end (the link down) is as before. DC_NETPLAY_MUTATE=pair_partner_out_plays (twin): it plays on, as before.
bool NetplayPairPartnerIn() {
    return (MembersGone() & CopyBit(coop::PlayerFromWire(NetplayPairPartner()))) == 0 || NetplayMutated("pair_partner_out_plays");
}

std::uint8_t NetplayGone() {
    return MembersGone();
}

void NetplayGoneTake(std::uint8_t gone) {
    MembersGoneTake(gone);
}

// A star joiner taking the host's state set: the pair partner the host's town sync was taken with.
void NetplayPairPartnerTake(coop::MaybePlayer player) {
    if (const coop::MaybePlayer said = player; said.joiner() && !g_link.player.host() && said != g_link.pair_partner) {
        std::fprintf(stderr, "netplay: the pair partner is player %d, the host's word with its state set (was %d)\n", player.n(), g_link.pair_partner.n());
        g_link.pair_partner = said.get();
    }
}

// coop-six6reds: netplay.hpp
bool NetplayCopyMakesPad(coop::MaybePlayer player) {
    return player == coop::LinkPlayer() || (SeatsOn() && player.joiner() && g_seats.owner[player.n()] == g_link.player.n());
}

static std::uint8_t GroupCopiesNow(); // (below)

// coop-zg-door: who plays is read from the group's set (GroupCopiesNow), as its resident is. The host replaying the ticks of a group that was there
// first (H5) read its own lone set, where none of the group plays: player 3's body was put away in the replay, loaded anew at J and stood at the
// room's door on that copy alone (OUT OF SYNC at 120). DC_NETPLAY_MUTATE=seat_own_set (twin): this copy's own set, as before.
static std::uint8_t SeatCopies() {
    return NetplayMutated("seat_own_set") ? CopiesAt(g_link.tick) : GroupCopiesNow();
}

bool NetplaySeatPlays(coop::MaybePlayer player) {
    // (coop-stayer36b step 3: every player but the pair partner; player 2 too when another is the partner)
    const bool seat = player.joiner() && player != coop::PlayerFromWire(NetplayPairPartner());
    if (!g_link.up || !seat) {
        return false;
    }
    // coop-six5 (wave 5, F0a): a star copy whose own player is 3-6, in the lockstep's copies, plays that player's body on every copy as a
    // test seat's does (its agreed pads, g_link.synced). DC_NETPLAY_MUTATE=star_no_body (twin): pads only, no body, as before.
    // coop-six6 (C3, the floor rejoin): a star joiner still catching up replays the group's ticks before its J, which its own player is not
    // in (the group plays without it till J: the host's copy set gains it at J). Its link's set (itself and the host, from the link's start)
    // played its own body from the snapshot's first replayed tick, a body the group's copies had not stepped: the replay parted from the
    // group (its seat's load, the model buffers, every checksum stage at its first compared tick), as its J fell. DC_NETPLAY_MUTATE=
    // star_joiner_plays_early (twin, MembersTakeRecorded): played from the replay's start, as before.
    // (by the tick, as the group's copy set gains it at J: CopiesAt(g_link.tick) there, J its own tick on; "catch-up under way" was a tick
    // late, the group's copies loading its body on the step their tick read J, the joiner's on the next)
    // R1 step 6 (Jep 11-26): the schedule alone says it: the replay's set is the group's (MembersTakeRecorded: this copy's player out till
    // its join's command at J - 1; before its state set its sender's alone, CatchReceiveChunk), no "a star joiner catching up" read.
    if ((SeatCopies() & CopyBit(player.get())) != 0 && !NetplayMutated("star_no_body")) {
        return true;
    }
    return SeatsOn() && player.has() && g_seats.owner[player.n()] != 0;
}

// coop-onepath S1 (Jep 12-02, one path for every joiner 2-6: debug\scratch\onepath\design.md): netplay.hpp. Each rule read "the pair partner,
// or a seat" its own way, some with the pair partner's leave (NetplayPairPartnerIn, coop-starleave) and most without: a pair partner gone
// from a star kept its voice, minimap mark, revive and bag sends where its body had gone. One rule now. The pair partner's own clause (it
// plays apart and unlinked, by the link's presence: StepPresence) is the one place left; coop-onepath S7 takes it out with the worlds'
// apart model.
// coop-gateghost: nor while the player is apart from a linked lockstep of two players or more (it left by a split, the rest stay linked): the pair
// partner's body stood on at the floor's gate it had taken, drawn and fought by monsters, as no other player's apart does.
// DC_NETPLAY_MUTATE=pair_partner_split_plays (twin): it plays on, as before.
static bool OutOfLinkedGroup(coop::MaybePlayer player) {
    std::uint8_t copies = g_link.up ? SeatCopies() : 0;

    // (coop-zonegroups: two brought together by player 1, their lockstep not begun: the two. Its set is empty till then, and player 2, outside with
    // player 1, stood in the room of players 3 and 4 as they met)
    if (copies == 0 && g_link.up) {
        copies = g_link.meet_copies;
    }
    // (coop-zg-door: a group without player 1 too, also of one: player 2, outside, was drawn in the room of player 3 alone there for the second
    // player 1 took to come in)
    // (coop-zonegroups: and player 1's alone as a joiner replays it: player 2, apart from him, was shown in his room in that copy's replay)
    const bool group = copies != 0 && (copies != CopyBit(coop::kHost) || !NetplayMutated("lone_host_partner_in"));

    return group && (copies & CopyBit(player)) == 0 && !NetplayMutated("pair_partner_split_plays");
}

bool NetplayJoinerPlays(coop::MaybePlayer player) {
    return player.joiner() &&
           (NetplaySeatPlays(player) || (player == coop::PlayerFromWire(NetplayPairPartner()) && NetplayPairPartnerIn() && !OutOfLinkedGroup(player)));
}

// coop-onepath S1: netplay.hpp (coop_town's TalkerPad rule, moved here as the one entry). coop-onepath S3: one read for every joiner 2-6, its
// lane (routed[p - 1], Route: its agreed pad, at rest under its own menu, presentation or scene, its taken answer's buttons kept back). Player 2
// read the routing's second port and players 3-6 their bare agreed pads (unheld). With no lockstep routing (no link, no recording) a joiner's
// lane is at rest where the game's pad has a rule of its own (NetplayPad: the handed title, the menu's Join, a menu going on alone, a host
// alone), else none (NetplayCouchPad); waiting to land (a catch-up's walk wait) at rest too.
bool NetplayJoinerPad(coop::MaybePlayer player, InputPadState &out) {
    return player.joiner() && LanePad(player.get().slot(), out);
}

namespace {
// (NetplayJoinerPad's read by lane index k, 1-5: routed[k], player k + 1's)
bool LanePad(int k, InputPadState &out) {
    static const bool handed = TestEnvInt("DC_NETPLAY_LOCAL_PAD", -1) >= 0;

    if (!g_link.up && !RootCatch().so.on) {
        const bool rests = (handed && g_links_up == 0 && g_sessions_over == 0 && !NetplayMutated("handed_title_presses")) || JoinMenu() ||
                           (CoopTownOwnMenuAlone() && !NetplayMutated("alone_menu_walks")) ||
                           (Settings().one_client && g_link.player.host());
        if (!rests) {
            return false;
        }
        out = Neutral();
        out.connected = false;
        return true;
    }
    if (g_link.up && RootCatch().c.active && RootCatch().c.walk_wait) {
        out = Neutral();
        out.connected = false;
        return true;
    }
    out = g_link.routed[k];
    return true;
}
} // namespace

// coop-onepath S3: the input edge of one copy with no link (the couch): player p's own controller is the PC's controller p - 1. A joiner's
// step reads it only where NetplayJoinerPad has no lane; it was "port 1 = the partner" (InputGetPad(1)) in each reader.
InputPadState NetplayCouchPad(coop::MaybePlayer player) {
    return player.has() ? InputGetPad(player.get().slot()) : InputPadState{};
}

// coop-pairdesync: player's copy comes into the lockstep's copies at this tick (it was not in them at the tick before), by the schedule: every
// copy alike, a joiner's replay too (its set is the group's: MembersTakeRecorded).
bool NetplaySeatEnters(coop::MaybePlayer player) {
    if (!g_link.up || !player.joiner()) {
        return false;
    }
    return (CopiesAt(g_link.tick) & CopyBit(player.get())) != 0 && (CopiesAt(g_link.tick - 1) & CopyBit(player.get())) == 0;
}

namespace {
bool OwnControllerOf(coop::MaybePlayer player, InputPadState &out) {
    if (player.none() || player != g_link.player) {
        return false;
    }
    out = OwnInput(RootCatch(), player.n());
    return true;
}
} // namespace

// coop-menushut: netplay.hpp. Its controller as read now (OwnInput), not the recording's routed pad: a catch-up recording alone
// (the leave checkpoint's) records the world's ticks, and under a held world's menu its routed pad is not this tick's.
bool NetplayAloneMenuPad(coop::MaybePlayer player, InputPadState &out) {
    return !g_link.up && OwnControllerOf(player, out);
}

bool NetplayAloneEventPad(coop::MaybePlayer player, InputPadState &out) {
    const bool waits = g_link.up && RootCatch().c.active && RootCatch().c.walk_wait;

    return (g_link.up ? waits : !RootCatch().so.on) && OwnControllerOf(player, out);
}

void NetplayTakeAnswerPress(coop::MaybePlayer player, std::uint16_t buttons) {
    if (player.none() || buttons == 0) {
        return;
    }
    g_answer_taken[player.get().slot()] |= buttons;
    StripAnswerTaken();
}

bool NetplayPlayerPad(coop::MaybePlayer player, InputPadState &out) {
    if (!g_link.up || player.none()) {
        return false;
    }
    out = g_link.synced[player.get().slot()];
    out.buttons &= (std::uint16_t) ~g_answer_taken[player.get().slot()]; // coop-hookpads
    return true;
}

// coop-i269 (GitHub #269, v0.2.3: hosting a lobby with no one joined, a chest's or an Atla's item message never closed): a host alone
// recording for a catch-up (game.netplay_catchup) plays each tick as the link would (SoloTick: its own pad as player 1's agreed pad,
// then Route), so a player in a presentation or a menu of their own has the world's pad at rest and their engine reads the agreed
// pad, as linked; but NetplayPlayerPad gives none with no link up, so the engine read the world's pad at rest and never saw a press.
// Here the agreed pad is the solo tick's too (as NetplaySteer reads its routed pads), so a group of one plays as a linked group does.
// coop-rumblepad (class B, "who am I while unlinked", the round 1 review 11-30): and a copy whose link is down and that is not recording
// (apart, playing on alone: players 2-6's copies, which never record) has its own player's pad as that player's agreed pad: its own
// controller as this copy reads it (OwnInput), nobody else to agree with. Every other player has none there. (It was false: the
// caller fell back to the game's routed port, emptied while that player's own menu or ring holds it, and froze it: report 5.)
// DC_NETPLAY_MUTATE=agreed_pad_apart_none (twin): none, as before.
bool NetplayAgreedPad(coop::MaybePlayer player, InputPadState &out) {
    if (g_link.up) {
        return NetplayPlayerPad(player, out);
    }
    if (player.none()) {
        return false;
    }
    if (!RootCatch().so.on) {
        if (player != coop::OwnPlayer() || NetplayMutated("agreed_pad_apart_none")) {
            return false;
        }
        out = OwnInput(RootCatch(), player.n());
        return true;
    }
    out = g_link.synced[player.get().slot()];
    return true;
}

std::int64_t NetplayLinkTick() {
    return g_link.tick;
}

// R3 S9b (Jep): this copy joined its group's lockstep by catch-up at J and is at J or J + 1 (apart until its worlds merge at J + 1, its
// state already the group's)
bool NetplayJoiningAtMerge() {
    return g_link.up && g_link.joined_at >= 0 && g_link.tick >= g_link.joined_at && g_link.tick <= g_link.joined_at + 1;
}

int NetplayLocalPlayer() {
    // A host recording for a catch-up plays as linked player 1 does (independent cameras and the rest), so a joiner
    // replaying it linked, as player 2, steps alike.
    return g_link.up ? g_link.player.n() : RootCatch().so.on ? 1 : 0;
}

// coop-whoami (A2, Jep 12-01): the typed answers (player_no.hpp); the int entries above stay for the recipes.
coop::MaybePlayer coop::LinkPlayer() {
    return MaybePlayer{NetplayLocalPlayer()};
}

coop::MaybePlayer coop::OwnPlayer() {
    return MaybePlayer{NetplayOwnPlayer()};
}

coop::MaybePlayer coop::LinkedAs() {
    return MaybePlayer{NetplayLinkPlayer()};
}

bool NetplayHasPlayer() {
    return coop::LinkPlayer().has();
}

bool NetplayAwaitsState() {
    return g_link.up && g_link.awaiting_sync;
}

// The same on both copies: the host stops recording and the joiner stops replaying at the join tick (EnterLockstep).
bool NetplayNoLockstep() {
    return g_link.up && CopiesAt(g_link.tick) == 0;
}

bool NetplayPartnerLinked() {
    // coop-floorsnap: nor while a catch-up is under way on either copy: a joiner taking a floor-start checkpoint spends the
    // entrance and the floor's build with the link up but no tick yet, and loaded a partner of its own there (snapjoin run
    // 4: her presence latch then held into the host's state, and she loaded again at the apply while the host loaded her
    // at J). Both load her at J, the lockstep's start.
    // coop-six wave 4 (4f): but a star join's catch-up (a joiner past player 2 joining a running group): player 2 plays in the host's
    // game all through it, so she is there in the replay too (her presence left on the joiner alone: OUT OF SYNC at J's first compare,
    // her body gone from the replay's tick 985).
    // R1 step 6 (Jep 11-26): by the schedule: a lockstep at this tick (a set not empty). A catch-up's S..J is no lockstep on either copy (its
    // set empty, step 7); a star join's replay is the group's lockstep (its recorded schedule); a host whose group went apart plays a lockstep
    // of one, linked. (Its twin star_join_absent went (Jep 11-27): with no star-join case here it only put one back, and that misread parted
    // nothing (player 2's presence latch holds through the replay, her body goes by the schedule, NetplaySeatPlays); the third-copy row is
    // proved on star_joiner_plays_early, the schedule's own read.)
    return g_link.up && CopiesAt(g_link.tick) != 0;
}

// coop-sendtarget: the profile name a player's lobby shows, by player number (the bag screen's send list), "" for none. Draw only.
// coop-samerules (Jep 11-23: "same rules for every player"; his six-player playtest: the HUD rows, notices and questions named player 1
// alone, the others "Player 4"): the one name for player n wherever it is shown, by one rule for every player (the HUD's own reader,
// coop-six5's NetplayProfileName beside this one, is gone). In order: the lockstep's table (kCmdProfileName: every copy hears every
// player's, a star copy its fellow joiners' too); this copy's own profile, or its link peer's Hello (a joiner's link is the host alone);
// a test seat's; the name last heard (apart: no link, no table). DC_NETPLAY_MUTATE=names_from_hello (twin): own name or the one link
// peer's, then the last Hello's, as before.
std::string NetplayPlayerName(coop::MaybePlayer player) {
    if (player.none()) {
        return std::string();
    }
    const bool  before = NetplayMutated("names_from_hello");
    std::string name = before ? std::string() : std::string(g_player_names[player.get().slot()]);

    if (name.empty() && player == g_link.player.or_host()) { // (no link: this copy is the game's player 1)
        name = coop::lobby::OwnName();
    } else if (name.empty()) {
        // coop-peerargs: the peer whose Hello names that player (peer 0 first, the one peer a joiner's link has); it read the peer a
        // PeerScope named, so a star host's star join found its joiner's name and a call outside any scope peer 0's alone
        for (int k = 0; k < kNetSocketPeers; k++) {
            const Peer         &peer = LinkPeer(PeerIx::Of(k));
            const NetplayHello &hello = peer.peer_hello;

            if (peer.peer_hello_got && coop::PlayerFromWire((int) hello.player) == player) {
                name = coop::lobby::NameFor(hello.player_id);
                if (name.empty()) {
                    name.assign(hello.profile, strnlen(hello.profile, sizeof hello.profile));
                }
                break;
            }
        }
    }
    if (name.empty() && !before) {
        name = NetplaySeatName(player);
    }
    if (name.empty()) {
        name = g_known_names[player.get().slot()];
    }
    return name;
}

std::string NetplayShownName(coop::MaybePlayer player) {
    const std::string name = NetplayMutated("names_by_number") ? std::string() : NetplayPlayerName(player);

    return name.empty() ? "Player " + std::to_string(player.n()) : name;
}

int NetplayLinkPlayer() {
    return g_link.player.n();
}

bool NetplayLinkUp() {
    return g_link.up;
}

bool NetplayCatchUpApartTake() {
    return MembersCatchUpApartDue(true) && g_link.up;
}

// coop-catchupone: this copy goes apart to catch up: its way back is the host's next link under the same session (the host serves it beside its
// lockstep), so that session's pieces are taken, as after a catch-up given up (CatchLost). Kept as the session left, every piece of the host's
// serve was dropped unread (a pair's first run: player 2 apart for good).
void NetplayCatchUpApart(const char *why) {
    g_catch_back = true;
    NetplayGoApart(why, 0, true); // (the session forgotten as its link ends: the close's Session step)
}

// coop-zonegroups: the copies a split comes out of: the schedule's at this tick, without those whose own split took them out on this same tick
// (three players going along at once: each leaver was counted in, or put back, by the next one's split). Under the switch alone as yet.
static std::uint8_t SplitCopies() {
    std::uint8_t copies = CopiesAt(g_link.tick);

    for (const coop::PlayerNum p : coop::Joiners()) {
        if (NetplayPairStar() && g_link.leaver_rest[p.slot()] > 0 && g_link.leaver_rest[p.slot()] == g_link.tick) {
            copies &= (std::uint8_t) ~CopyBit(p);
        }
    }
    return copies;
}

bool NetplayStarLeaverOut(coop::MaybePlayer leaver) {
    // (R1 step 4, Jep 11-26: the set the split comes out of is the schedule's at this tick, on every copy and in a joiner's replay alike: no
    // host's word of the split comes to any copy any more (step 3), so none has it before its own split runs; the old reads of the set
    // before that word went)
    const std::uint8_t copies = SplitCopies();
    const std::uint8_t left = (std::uint8_t) (copies & ~CopyBit(leaver.get()));
    int                stay = 0;

    for (const coop::PlayerNum p : coop::Players()) {
        stay += (left & CopyBit(p)) != 0 ? 1 : 0;
    }
    // (coop-six wave 4, the host-less group H1: player 1 leaving, two joiners or more stay one group, their own lockstep the host relays.
    // DC_NETPLAY_MUTATE=hostless_all_apart (twin): everyone apart, as before.)
    const bool hostless = leaver == coop::kHost && !NetplayMutated("hostless_all_apart");
    // (H4: a member leaving the host-less group by a split, two or more staying: the rest stay one group, as 4e's)
    const bool in_hostless = !hostless && g_link.hostless != 0 && (g_link.hostless & CopyBit(leaver.get())) != 0 && (g_link.hostless & CopyBit(g_link.player)) != 0;

    // (R1 step 4: a joiner's replay makes the split as the group did, on its tick: no catch-up term, and no "this copy is in the set left"
    // either: the leaver is never this copy (its own way out is its own), and a joiner is in no change of the schedule before its J's
    // command, its replay's last. DC_NETPLAY_MUTATE=split_skipped_in_replay (twin): no split in a replay, as before; its set then comes
    // only from the recording's realized set, MembersRecorded.)
    if (!g_link.up || SplitSkippedInReplay() || leaver.none() || leaver == g_link.player ||
        (copies & CopyBit(leaver.get())) == 0 || stay < 2 || ((left & CopyBit(coop::kHost)) == 0 && !hostless && !in_hostless) || NetplayMutated("star_split_all")) {
        return false;
    }
    if (hostless || in_hostless) {
        std::uint8_t made[coop::kMaxPlayers];

        g_link.hostless = left;
        MembersChange(left, g_link.tick);
        GroupsMake(left, made);
        made[0] = 1;
        GroupsSet(made, "player 1 left: the host-less group");
        std::fprintf(stderr, "netplay: star: player 1 left the group (a split): the copies %02x play on as a group of their own from tick %lld, "
                             "the host relaying; this copy (player %d) %s [link tick %lld]\n",
                     (unsigned) left, (long long) g_link.tick, g_link.player.n(), Leads() ? "leads it" : "is led by its lowest player", (long long) g_link.tick);
        return true;
    }
    // coop-gatedesync (test_six6's gate-alone red, 1 run in 47, OUT OF SYNC at tick 300: one byte, the floor menu's floors reached): a split
    // runs in a game step, whose link tick already reads the next tick (the step's own tick + 1), so its leaver was out of the lockstep from
    // that next tick. The host sends that word at once; a joiner a tick behind (the slowest copy of the group, under load) had it before its
    // own step of the same tick, whose reads of the next tick's set (NetplaySeatPlays) then had the leaver out already: its body and Cross
    // played on the host and on its own copy, not on that joiner, and the split itself (the gate's Cross) never ran there. Now the leaver is
    // out from the tick after the next: every copy's step of the split's tick reads the set as it was, whenever the word comes; the next tick
    // its pad is at rest on every copy (its copy has left; nobody waits for it). DC_NETPLAY_MUTATE=split_next_tick (twin): out from the
    // next tick, as before.
    const bool         next_tick = NetplayMutated("split_next_tick");
    const std::int64_t out_from = next_tick ? g_link.tick : g_link.tick + 1;

    if (CopiesAt(out_from) != left) {
        MembersChange(left, out_from);
    }
    if (!next_tick) {
        g_link.leaver_rest[leaver.get().slot()] = g_link.tick;
    }
    g_test_split_tick = g_link.tick; // (tests: DC_NETPLAY_TEST_JOIN_AFTER_SPLIT, StarJoinTick)
    if (g_link.player.host()) {
        g_link.star_left |= CopyBit(leaver.get()); // (4g: its progress apart comes to the host, the group's goes to it)
    }
    std::fprintf(stderr, "netplay: star: player %d left the group (a split): out of the lockstep from tick %lld, the copies %02x; this copy (player %d) "
                         "plays on linked [link tick %lld]\n",
                 leaver.n(), (long long) out_from, (unsigned) left, g_link.player.n(), (long long) g_link.tick);
    return true;
}

// onepath S7d: DC_NETPLAY_PAIR_STAR (default on, 0 off): how a group of two or more without player 1 and player 1 come together. A player alone plays
// on as a copy apart, its link closed, players 1 to 6 alike, with the switch on or off.
bool NetplayPairStar() {
    static const bool on = [] {
        const char *v = std::getenv("DC_NETPLAY_PAIR_STAR");

        return v == nullptr || v[0] != '0';
    }();

    return on;
}

// coop-six wave 4 (the host-less group, H1): the host leaving its group of two joiners or more: it plays on alone (its lockstep's copies
// its own from the split's tick), its link up, relaying the joiners' group (RelayTick by the table), sending it none of its own ticks.
// False (the copies apart as before) under the twin DC_NETPLAY_MUTATE=hostless_all_apart, or with fewer than two joiners staying.
bool NetplayStarHostLeaves() {
    const std::uint8_t copies = SplitCopies();
    const std::uint8_t left = (std::uint8_t) (copies & ~CopyBit(coop::kHost));
    int                stay = 0;

    for (const coop::PlayerNum p : coop::Joiners()) {
        stay += (left & CopyBit(p)) != 0 ? 1 : 0;
    }
    if (!g_link.player.host() || !g_link.up || NetplayNoLockstep() || stay < 2 || NetplayMutated("hostless_all_apart")) { // (R1 step 6: the schedule's)
        return false;
    }
    HostLeftKeep(RootPeer(), left);
    HostlessGroupAdd(left);
    CommandsEnd(false);
    g_link.hostless_back_at = -1; // (coop-groupsres)
    MembersChange(CopyBit(coop::kHost), g_link.tick);
    g_test_split_tick = g_link.tick; // (tests, coop-joinreroute: the host's own leave is a split for DC_NETPLAY_TEST_JOIN_AFTER_SPLIT too)
    StarJoinsRestartForHostLeave(); // coop-joinreroute: a join still catching up starts again, from his lone lockstep
    std::fprintf(stderr, "netplay: star: this copy (player 1) left its group (a split): it plays on alone from tick %lld, linked, relaying the copies "
                         "%02x as a group of their own [link tick %lld]\n",
                 (long long) g_link.tick, (unsigned) left, (long long) g_link.tick);
    return true;
}

// coop-six4 (b2): the host-less group's players (bit player - 1), 0 none.
std::uint8_t NetplayHostlessCopies() {
    return g_link.player.host() ? HostlessPairGroup() : g_link.hostless;
}

// coop-groupsres (Jep 12-03; test_groups' player 1 back, red on main about 1 run in 3): the copy set the game's step reads of who is in this
// copy's group at this tick. The schedule's (CopiesAt), but on the host that took its host-less group's state (H5, NetplayHostTakesGroupState:
// its game the group's from that state on; it keeps its own lone set through its catch-up, MembersRecorded) the group's (g_link.hostless,
// till its J, where EnterLockstep ends the group and sets the set). Since coop-pt4-replayapart its worlds merge at the set's apply, so its
// replay is not apart: the group's reads took its lone set (player 1 in it) from the first replayed tick, and the host made player 1 the
// game's player again inside its replay (tick 532) where the group's copies did on J + 1 (556). From J (the group's command taking it back
// in names it, on its tick J - 1, the host's replay too) the group with it, as on the group's copies: its lockstep's hand-over at J (a load
// among it) can come after its step of J. DC_NETPLAY_MUTATE=group_host_own_set (twin): the host's own set, as before.
static std::uint8_t GroupCopiesNow() {
    if (NetplayHostTakesGroupState() && !NetplayMutated("group_host_own_set")) {
        const bool         back = g_link.hostless_back_at >= 0 && g_link.tick >= g_link.hostless_back_at;
        const std::uint8_t group = HostlessGroupOf(g_link.source); // (coop-zonegroups: the one whose state he takes)

        return back ? (std::uint8_t) (group | CopyBit(coop::kHost)) : group;
    }
    return CopiesAt(g_link.tick);
}

// netplay.hpp
bool NetplayGroupPlays(coop::MaybePlayer player) {
    return g_link.up && player.has() && (GroupCopiesNow() & CopyBit(player.get())) != 0;
}

// coop-replaymenu (the wide soak's house seed 78, OUT OF SYNC at tick 1260, random apart by 24 draws): player 1 came back out to players 2 and 3
// and replayed their ticks 1210-1232; player 3's Triangle at 1230 opened its menu on both of theirs and not on his. The town menus' tick asked
// NetplayCopyPlays, his own set, in which none of the group plays till J: player 3's menu, pause and pad edge were not stepped in his replay.
// Every such question of the step reads the group's set, from the state's apply, where the worlds merge; till then he plays apart, alone.
// DC_NETPLAY_MUTATE=step_own_set (twin): this copy's own set, as before.
bool NetplayCopySteps(coop::MaybePlayer player) {
    return CoopWorldsPairApart() || NetplayMutated("step_own_set") ? NetplayCopyPlays(player) : NetplayGroupPlays(player);
}

// coop-six wave 4 (the host-less group): its leader (its lowest player), 0 none.
// R3 S9b (Jep): the player the game's globals of this copy's group play while player 1 is not in it: the group's lowest player, by the schedule
// at this tick (the same on every copy of the group, a joiner's replay of the group's ticks too); 0 while player 1 is in it, unlinked.
int NetplayGroupResident() {
    if (!g_link.up) {
        return 0;
    }
    const std::uint8_t copies = GroupCopiesNow();

    if ((copies & CopyBit(coop::kHost)) != 0) {
        return 0;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((copies & CopyBit(p)) != 0) {
            return p.n(); // (0 none)
        }
    }
    return 0;
}

// coop-zonegroups: the host relays several groups: the one his worlds layer merges with (NetplayPairLead: the one in his place), else the lowest.
// coop-v04-roster: typed (a player, nobody for none); the int below is the old callers' till item 10 types them.
coop::MaybePlayer NetplayHostlessLead() {
    if (const std::uint8_t group = g_link.player.host() ? HostlessPairGroup() : 0; group != 0) {
        const std::uint8_t playing = (std::uint8_t) (group & NetplayGroupsPlaying());

        return LowestOf(playing != 0 ? playing : group);
    }
    return HostlessFirst();
}

int NetplayHostlessLeader() {
    return NetplayHostlessLead().n(); // (netplay.hpp's int, 0 none)
}

void NetplayPairLead(coop::PlayerNum member) {
    if (g_link.player.host() && g_link.pair_lead != member) {
        g_link.pair_lead = member;
        std::fprintf(stderr, "netplay: star: player 1 apart merges with the group %02x next [link tick %lld]\n", (unsigned) HostlessGroupOf(member),
                     (long long) g_link.tick);
    }
}

// coop-six wave 4 (the host-less group, H1): the host left its group and plays alone, its link up only to relay the joiners' group.
bool NetplayHostRelaysOnly() {
    return g_link.up && g_link.player.host() && g_link.hostless != 0 && (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost)) == 0;
}

// coop-pt4-replayapart: the host taking its host-less group's state (H5: the group's leader serves its join), a running group's state set
// it joins as any joiner does (NetplayJoinsRunningSet's, though it keeps its own copy set through it).
bool NetplayHostTakesGroupState() {
    return g_link.up && g_link.player.host() && g_link.hostless != 0 && g_link.source.joiner() &&
           HostlessLeads(g_link.source);
}

// R1 step 5 (Jep 11-26): the group table at this tick, made from the schedule's set at it (GroupsMake), what the step reads (door and
// host calls, the cross asks): the link's table (the relays) is made from the set due next, ahead of its tick, and a joiner took it
// from the host's packets as they came (the set due next differs from the set at the tick for one tick, a command's own).
int NetplayGroupLeader(coop::MaybePlayer player) {
    if (!g_link.up || player.none()) {
        return 0;
    }
    std::uint8_t made[coop::kMaxPlayers];

    GroupsMake(GroupCopiesNow(), made); // (coop-groupsres: the group's on the host's replay of it)
    return (int) made[player.get().slot()];
}

bool NetplayLeadsGroup() {
    return !g_link.up || Leads();
}

// coop-cavedoorfix: a state file (DC_STATE_LOAD_AT) still to be put back on this copy: the tests' link-tick hooks wait for it.
bool NetplayStateLoadPending() {
    return StateFileLoadPending();
}

static bool g_resync_at_menu = false; // coop-resyncmenu (NetplayResyncAtMenu)
COOP_LOCAL(g_resync_at_menu, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");
// coop-rc2 (resyncmenu x w-world-next-floor): a merge at a dungeon's entrance always goes by the resync (Begin: the host's floor play
// cannot be replayed), landing both at the floor menu they met at. resyncmenu split every player to their own menu there, apart in
// one place, so they merged again, by the resync again, endlessly (w-world-next-floor-refuse: 200 links). The split is for a
// resync that left a floor (a desync, Jep's B9), not for the merge's own: that one lands together, the floor menu shared, as before.
// Set alike on both copies at the link's Begin; taken (and cleared) where the resync lands.
static bool g_resync_entrance_merge = false;
COOP_LOCAL(g_resync_entrance_merge, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

void NetplayResyncEntranceMerge(bool merge) {
    g_resync_entrance_merge = merge;
}

bool NetplayResyncAtMenu() {
    return g_resync_at_menu && g_link.up;
}

void NetplayResyncAtMenuTaken() {
    g_resync_at_menu = false;
    std::fprintf(stderr, "netplay: the resync's floor menu: every player their own (player %d)\n", g_link.player.n());
}

// coop-harnessfix: a debug start (--jump, tests only) takes a dungeon's resync straight back onto the host's floor
// (DebugStartOnResync), never to the floor menu that takes the flag, so it stayed set through the whole floor: a fixture maker
// whose opening link went by a resync (the copies' Hellos unlike under load) kept it, the pair that loaded its file did not
// (x-fixture-fidelity-globals red: g_resync_at_menu), and its next floor menu would have split the players as a resync's.
void NetplayResyncLandedOnFloor() {
    if (!g_resync_at_menu) {
        return;
    }
    g_resync_at_menu = false;
    std::fprintf(stderr, "netplay: the resync landed on a floor, not its menu: the menu split is not owed (player %d)\n", g_link.player.n());
}

void NetplayModeEnded(PeerIx px) {
    // mainred-4: a resync's raw blocks first (the host's mid-mode), so this mode end's resets below stand over them on every copy, as
    // over the host's own. DC_NETPLAY_MUTATE=resync_raw_after_end (twin): put in TakeState after the resets, as before.
    const bool raw_put = g_link.state_due && !NetplayMutated("resync_raw_after_end") && PutResyncRaw(g_link.resync_state);

    g_resync_at_menu = false; // coop-resyncmenu: only the mode a resync leaves into
    g_mode_frames = 0; // coop-splitcard
    ZoneModeEnded(); // coop-stable1: the zone line, before NextMapNo is followed
    coop::PresentFloorEnded(); // coop-atlaleave: no presentation outlives its floor
    coop::FloorKeepModeEnded(); // coop-floorkeep2: nor what this copy heard of it (g_floor_keep, summed)
    g_floor_started = false; // coop-snapshot: whatever floor this mode had is left behind
    g_floor_build_key = -1; // coop-localfix: and its build (NetplayFloorBuilt)

    if (g_link.state_due) {
        g_link.state_due = false;
        coop::RingStateTake(true); // coop-ringguard
        TakeState(g_link.resync_state, false, raw_put, (coop::TakeWhy) g_link.state_why);
        coop::RingStateTake(false);
        coop::ArrivalWalkEndAtResync(); // coop-b9arrive: the resync left the floor (even the host's state set's walk)
        g_test_epoch++;
        g_test_epoch_resyncs = g_link.resyncs;
        std::fprintf(stderr, "netplay: took the host's state as the mode ended\n");

        // coop-snapshot: a floor-start checkpoint: from the entrance this copy goes straight onto its floor
        // (GameTakeJumpFloor). DC_NETPLAY_MUTATE=no_restart_floor (twin): the entrance's floor menu, as before.
        const int floor = CheckpointFloor(g_link.resync_state);

        if (floor >= 0 && !NetplayMutated("no_restart_floor")) {
            g_link.restart_floor = floor;
            std::fprintf(stderr, "catchup: the checkpoint is floor %d's start: this copy goes onto it from the entrance\n", floor + 1);
        }
        // coop-resyncmenu: no floor to go on to: a dungeon's resync lands at its floor menu (every player their own there).
        g_resync_at_menu = g_link.restart_floor < 0 && g_link.resync_target >= 200 && !g_resync_entrance_merge;
        if (g_resync_entrance_merge && g_resync_at_menu == false && g_link.restart_floor < 0 && g_link.resync_target >= 200) {
            std::fprintf(stderr, "netplay: the resync was the merge at the dungeon's entrance: the floor menu stays shared\n");
        }
        g_resync_entrance_merge = false;
    } else if (CatchupArmed(RootCatch())) {
        Checkpoint(RootCatch(), px);
    }
}
namespace {

// coop-pt1111h: the arrival's black as the last presented frame had it (NetplayArrivalHold), read only.
bool g_arrival_black = false;
COOP_LOCAL(g_arrival_black, "this copy's link: lockstep, join, transport and notices (netplay's machinery; the game state it moves is in the set)");

bool ArrivalHoldNow(PeerIx px) {
    if (NetplayMutated("arrival_shown")) {
        return false;
    }
    if (!g_seat_refused.empty()) { // coop-refusedpane: the reason on black, never a place it can't play in
        return true;
    }
    // coop-p2boot: a window that left its title by the host's checkpoint before the link: black there, its own place unshown,
    // till the link has landed the host's state over it and the lockstep is on (or 20 s: a link that never came shows it).
    if (PreloadBlack()) {
        return true;
    }
    // coop-onesender: the black it arrived behind goes on till its player's own pads count (behind the other, it plays the ticks between fast and at rest;
    // not over its own arrival's walk, which both copies play from J). DC_NETPLAY_MUTATE=lone_rest_shown (twin): to J, as before.
    if (LoneJoinRests(RootCatch()) && g_arrival_black && !(coop::ArrivalWalkPlayer().has() && coop::ArrivalWalkPlayer() == coop::LinkPlayer()) && !NetplayMutated("lone_rest_shown")) {
        return true;
    }
    // Taking her state for her merge, until the lockstep (EnterLockstep gives the source back to the host).
    // (coop-b4arrive: not over his own arrival as it plays, a pick join onto her floor, x-floor-join -Case reverse -Seamless: it
    // shows live as hers does, OwnArrivalPhase; held here it went black from its 8th tick to the lockstep, its walk going on from 24.)
    if (g_link.up && g_link.stayer_merge && SourceIsJoiner() && TakesState(RootCatch()) && OwnArrivalPhase() == 0) { // (not after: the source is the host again, she would "take")
        return true;
    }
    // coop-arrivalonce (Jep, 2026-11-01, on "it played the cinematic dungeon floor entrance then it played it a second time ... xiao
    // just walked down the stairs": "only the cinematic"): the arriver's own screen has had its arrival as the game's floor
    // entrance (the stairs down); the arrival walk replayed after the catch-up (coop::ArrivalWalkStart, on both copies) is for the
    // other screen, so the arriver's stays black through it. (coop-joinlate: no walk again since, Jep "i wanted it not to happen";
    // this holds only under the twin arrival_walk_twice, so its walk is not shown either; arrival_walk_shown's twin row is gone.)
    // (coop-entrwin: not the walker's own entrance in a floor's entrance window: its screen shows it, from its start.)
    // (coop-b4arrive: nor an arrival the merge landed over on the arriver's own copy: its screen goes on with it from where it was.
    if (g_link.up && coop::ArrivalWalkPlayer().has() && coop::ArrivalWalkPlayer() == coop::LinkPlayer() && !coop::EntranceWalkOn() &&
        !coop::ArrivalWalkCut()) {
        return true;
    }
    // coop-dungeonjoin (Jep, 2026-10-27: a floor join's catch-up hidden inside the arriving copy's floor loading): the copy
    // that set out for a floor the other already plays shows its stairs down (the game's loading animation), then black
    // from the floor's first frame to its lockstep: not its own floor's first frame held through the transfer and the
    // replay (some 11 s, x-floor-join -Case late -Seamless). Before the link, at most 20 s (a merge that never came shows
    // the floor). DC_NETPLAY_MUTATE=floor_shown_early (twin): shown, as before.
    const bool floor_on = !NetplayMutated("floor_shown_early");
    const bool floor_arriving = CoopWorldsArrivingOnFloor(20000); // (asked each frame: it notes when this copy sets out)

    // coop-cutscenejoin: a join from her own arrival (CoopWorldsPickJoining): the arrival shows until his state lands over
    // it, black from there to the lockstep. coop-arrivalfull (Jep, 2026-10-27): no more: its arrival plays after the
    // catch-up, from its start, on both copies (coop::ArrivalWalkStart), so the stairs down and then black hide the whole
    // catch-up. DC_NETPLAY_MUTATE=arrival_skipped (twin): shown, as before.
    // coop-b4arrive (Jep 11-13, on "P2 joined P1 on B4 and the floor entrance animation didn't play": "start playing the animation,
    // and sync while the animation is playing"): its screen shows its own arrival, the game's floor entrance, from the floor's first
    // frame until the state set lands, and its last frame from there to the lockstep (NetplayHoldsJoinFrame), where both copies go
    // on with it from that frame (OwnArrivalPhase).
    const bool own_arrival = (CoopWorldsPickJoining() && !(g_link.up && RootCatch().s.applied) && NetplayMutated("arrival_skipped")) || OwnArrivalPhase() != 0;

    if (floor_on && g_link.up && g_link.floor_arrival && !own_arrival) {
        return true;
    }
    // coop-cutscenejoin: its floor's start held while the other plays that floor's opening scene: the black after its
    // arrival (the floor's entrance animation) goes on until the scene is over and it has joined. coop-cutsceneview: but for
    // the other's view of that scene, while it comes in (CoopWorldsSceneView): this copy shows the scene, from its camera.
    // coop-camflash2: and never for a floor frame drawn from another camera (CoopViewDrewScene 0): his first view could land
    // between her draw and this ask, and her own arrival's frame came out of the black. (A tick that drew no floor, -1, goes by
    // the view as before.) DC_NETPLAY_MUTATE=scene_hold_now (proof): the view as fresh now, whatever the frame, as before.
    if (floor_on && CoopWorldsFloorStartHeld() &&
        !(CoopWorldsSceneView(nullptr, nullptr, nullptr) && (CoopViewDrewScene() != 0 || NetplayMutated("scene_hold_now")))) {
        return true;
    }
    // coop-houseexit: and her copy taking his where he stayed (she out of the mayor's house to him outside), until the
    // lockstep: her house's last frame drawn again was shown through her catch-up (l-local-play -HerHouseOut).
    // (A floor arrival is held here too; floor_shown_early leaves it out as well, or its twin, x-floor-join -Seamless, passed.)
    if (g_link.up && g_link.arriving && TakesState(RootCatch()) && (floor_on || !g_link.floor_arrival) && !own_arrival) {
        return true;
    }
    // Arrived in her town, the link not up yet: until it comes (at most 8 s, a merge that never came shows the town).
    const bool arrived = CoopWorldsArrivedWhereStayer(8000); // (asked each frame: it notes where this copy is drawing)
    // coop-b4arrive (Jep 11-14, the join after the lead's entrance window closed: "drop the window's black: she plays live the whole
    // time"): a walker waiting in the lead's entrance window (CoopWorldsWalkInRole 2) for the merge's link shows its own arrival live.
    // The window may close before the link (the lead's walk-in ends first, x-entrwin -Case closed): the join is then one over its own
    // arrival (OwnArrivalPhase), which goes on from the tick its screen reached; black in that wait (3 s of it there), none of it was
    // shown and it played from its start after the sync. No copy can tell before the link which way the window ends, so the wait
    // shows live either way: in a window join the black starts at the link (some 5 ticks later than before, x-entrwin -Case late).
    const bool window_wait = CoopWorldsWalkInRole() == 2;
    // (coop-zonegroups: player 1 coming to a group he relays keeps his link up: black till its leader takes him in as any arriver, then to the
    // lockstep by g_link.arriving. His screen showed the room, froze 109 ms as the group's state landed, and moved him. DC_NETPLAY_MUTATE=
    // relay_arrival_shown (twin))
    const bool relays = NetplayHostRelaysOnly() && !NetplayMutated("relay_arrival_shown");
    // coop-joinmap (Jep 12-05, the tram he took after her: 4.5 s black): a copy riding into the half where the other plays shows its
    // own ride's scene live, as one player alone does; black only from its end (the merge waits for it). DC_NETPLAY_MUTATE=half_ride_black
    // (twin): black from the swap, as before.
    const bool half_ride = CoopWorldsOwnHalfRide() && !NetplayMutated("half_ride_black");
    const bool hold = (relays && arrived) || (!g_link.up && (arrived || (floor_on && floor_arriving && !own_arrival && !window_wait && !half_ride))); // (her Hello may not have come yet: her presence says she stayed there)

    if (COOP_LOCAL_FN(log) static bool said = false; CoopDebug() && hold != said) {
        said = hold;
        NetplayTiming(hold ? "arrival hold on" : "arrival hold off");
        std::fprintf(stderr, "netplay: arrival hold %s (link %d, hello %d, her stayer %d, arrived %d, on a floor %d)\n", hold ? "on" : "off", (int) g_link.up,
                     (int) LinkPeer(px).peer_hello_got, (int) LinkPeer(px).peer_hello.stayer, (int) arrived, (int) floor_arriving);
    }
    return hold;
}
} // namespace

// coop-replayspeed: how long each arrival's black lasted, and how much of it came after the link was up (her state set, its
// apply, the replay): the time the catch-up adds to the arriving copy's transition.
// coop-b4arrive: what this copy's own screen showed of its own arrival in a join over it (OwnArrivalPhase), by the record's ticks:
// live before the state set (ArrivalOwnShown), its frame held to the lockstep, then the walk both copies play (ArrivalWalkRecordTick);
// said once at the walk's end (its rows read it: from the first tick, black never, the walk going on where the live one stopped).
// Counts are of the hold's asks (a drawn copy asks it more than once a tick).
static void OwnArrivalTrace(bool hold) {
    struct Trace {
        bool on = false;
        int  first = -1, live = -1, live_black = 0, held = 0, walk_first = -1, walk_last = -1, walk_black = 0;
    };
    COOP_LOCAL_FN(log) static Trace s;
    const int    phase = OwnArrivalPhase();
    const bool   walking = coop::ArrivalWalkCut() && coop::ArrivalWalkPlayer() == coop::LinkPlayer();

    const int    rec = coop::ArrivalOwnShown();

    // (any own arrival on a floor, merged over or not: its black before a join's phase marks it unshown, OwnArrivalPhase)
    if (rec > 0 && phase != 2 && !walking) {
        if (!s.on) {
            s = Trace{};
            s.on = true;
            g_own_black_key = -1000; // (a new arrival: a black of an earlier one on this floor is not its)
        }
        if (hold) {
            s.live_black++;
            // (any black of it before a join's phase, not only from its first tick: x-entrwin -Case closed showed record tick 1,
            // then 168 ticks black in the window's wait, and went on from 178, its start never seen)
            if (phase == 0) {
                g_own_black_key = OwnFloorKey();
            }
        } else {
            s.first = s.first < 0 ? rec : s.first;
            s.live = std::max(s.live, rec);
        }
    } else if (phase == 2 && s.on) {
        s.held++;
        s.live_black += hold ? 1 : 0;
    } else if (walking && s.on) {
        const int at = coop::ArrivalWalkRecordTick();

        if (hold) {
            s.walk_black++;
        } else {
            s.walk_first = s.walk_first < 0 ? at : s.walk_first;
            s.walk_last = std::max(s.walk_last, at);
        }
    } else if (s.on && (!g_link.up || !g_link.floor_arrival)) {
        std::fprintf(stderr, "netplay: own arrival on this copy's screen: record ticks %d to %d live before the state set (%d black), its frame held %d, "
                             "then the walk's %d to %d (%d black)\n",
                     s.first, s.live, s.live_black, s.held, s.walk_first, s.walk_last, s.walk_black);
        s = Trace{};
    }
}

bool NetplayArrivalHold(PeerIx px) {
    COOP_LOCAL_FN(log) static std::int64_t began = -1, linked = -1;
    COOP_LOCAL_FN(log) static double       log_ms_from = 0.0; // coop-small1b: the game thread's log writes at the black's start (QaLogTotals)
    COOP_LOCAL_FN(log) static long long    log_lines_from = 0;
    const bool          hold = ArrivalHoldNow(px);

    if (hold && began < 0) {
        began = NowMs();
        QaLogTotals(&log_ms_from, &log_lines_from);
    }
    // coop-pt1111l: not the link as these calls see it, as before fcda4155: a test copy that draws nothing (DC_QA_NO_DRAW) made
    // none of them in the black then, so the link went unseen ("catching up" 0 ms, no phases line).
    if (hold && linked < 0 && g_link.up) {
        linked = NowMs();
    }
    if (!hold && began >= 0) {
        const std::int64_t now = NowMs();
        // coop-offthread: the link as stamped where it came (a catch-up's frames call this no more)
        auto               in_black = [&](std::int64_t at) { return at >= began && at <= now ? at : (std::int64_t) -1; };
        const std::int64_t link = in_black(g_arrival.link);

        std::fprintf(stderr, "netplay: arrival black %lld ms (%lld ms before the link, %lld ms catching up) [t %lld]\n", (long long) (now - began),
                     (long long) ((link < 0 ? now : link) - began), (long long) (link < 0 ? 0 : now - link), LogMs());
        // coop-offthread: and its phases, each edge on this copy's clock (-1: none in this black): x-town-stayermenu -HerEvent and
        // w-town-cavereach -Case herevent hold each to its own limit.
        if (link >= 0) {
            const std::int64_t from = in_black(g_arrival.apply_from), to = in_black(g_arrival.apply_to), lock = in_black(g_arrival.lockstep);

            std::fprintf(stderr, "netplay: arrival phases: before the link %lld ms, the state set %lld ms, its apply %lld ms, the catch-up %lld ms, after the lockstep %lld ms\n",
                         (long long) (link - began), (long long) (from >= 0 ? from - link : -1), (long long) (from >= 0 && to >= 0 ? to - from : -1),
                         (long long) (to >= 0 && lock >= 0 ? lock - to : -1), (long long) (lock >= 0 ? now - lock : -1));
        }
        // coop-small1b: what this copy's game thread spent writing its log lines in the black (a test copy's: QaLogTotals)
        double    log_ms = 0.0;
        long long log_lines = 0;

        QaLogTotals(&log_ms, &log_lines);
        if (log_lines > log_lines_from) {
            std::fprintf(stderr, "netplay: arrival log writes: %lld lines, %.1f ms (%.2f ms a line) on the game thread\n", log_lines - log_lines_from,
                         log_ms - log_ms_from, (log_ms - log_ms_from) / (double) (log_lines - log_lines_from));
        }
        began = linked = -1;
    }
    OwnArrivalTrace(hold); // coop-b4arrive
    g_arrival_black = hold; // coop-pt1111h
    return hold;
}

bool NetplayArrivalBlack() {
    return g_arrival_black;
}

NetplayCostTotals NetplayCosts() {
    return g_costs;
}

// coop-small1b: the netplay tick's parts since the last call, the dearest first (those of 5 ms or more), and the game
// thread's log writes (QaLogCost: the lines' own write calls, wherever they were made), for the long-frame line.
std::string NetplayTickPartsSay() {
    auto parts = g_tick_parts.ms;

    g_tick_parts.ms.clear();
    std::sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.second > b.second; });

    std::string out;
    char        piece[128];

    for (const auto &part : parts) {
        if (part.second < 5.0) {
            break;
        }
        std::snprintf(piece, sizeof piece, "%s%s %.0f", out.empty() ? "" : ", ", part.first, part.second);
        out += piece;
    }
    long long    lines = 0;
    const double log_ms = QaLogCost(&lines);

    std::snprintf(piece, sizeof piece, "%slog writes %.0f ms in %lld lines", out.empty() ? "" : "; ", log_ms, lines);
    out += piece;
    return out;
}

// coop-apartfps (Jep's rc1 playtest: 20 ms of "netplay wait" a tick, alone in the mayor's house): the netplay tick's parts over
// a tick-stats window, per tick, the dearest first (those of 0.05 ms a tick or more), for the line after tick-stats' own.
void NetplayTickPart(const char *name) {
    TickPart(name);
}

std::string NetplayTickPartsWindow(long long ticks) {
    auto parts = g_tick_parts.window;

    g_tick_parts.window.clear();
    std::sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.second > b.second; });

    std::string out;
    char        piece[128];

    for (const auto &part : parts) {
        const double each = ticks > 0 ? part.second / (double) ticks : 0.0;

        if (each < 0.05) {
            break;
        }
        std::snprintf(piece, sizeof piece, "%s%s %.2f", out.empty() ? "" : ", ", part.first, each);
        out += piece;
    }
    return out.empty() ? "none of 0.05 ms or more" : out;
}

bool NetplayMergeInFloorScene() {
    return g_link.floor_scene && !NetplayHostTakesGroupState(); // (the host taking a host-less group's state: over a link kept, its word an earlier merge's)
}

bool NetplayStayerMerge() {
    return g_link.up && g_link.stayer_merge && (CoopWorldsPairApart() || NetplayNoLockstep()); // (a join from her waiting walk: its catch-up; R1 step 6)
}

// R1 (Jep 11-27): how the lockstep's set at this tick came, from the schedule (MembersHowAt: recorded, summed, alike on every copy), not
// from this copy's catch-up's history. By a catch-up: a pair's J, or a join's command that brought this copy's player in (a star join).
static std::uint8_t HowNow() {
    return g_link.up && CopiesAt(g_link.tick) != 0 ? MembersHowAt(g_link.tick) : 0; // (a lockstep's set; the empty set's is the window's below)
}
// coop-atlamenu, coop-mergeload: a pair's catch-up's ticks that both copies step alike, by the schedule (MembersAlikeFrom): the player whose
// state they step (the sender's), 0 outside such a window.
static coop::MaybePlayer AlikePlayer() {
    if (!g_link.up || CopiesAt(g_link.tick) != 0) {
        return {};
    }
    const std::uint8_t how = MembersHowAt(g_link.tick);

    for (const coop::PlayerNum p : coop::Players()) {
        if (!((how & kHowPair) != 0)) {
            break;
        }
        if ((how & CopyBit(p)) != 0) {
            return p;
        }
    }
    return {};
}
int NetplayAlikeSource() {
    return AlikePlayer().n(); // (0 none)
}
// coop-fishjoin2: the same player till the merge has placed: at J and J + 1 it is still the sender's world (a joiner's who stayed too: joined_source).
coop::MaybePlayer NetplayWorldPlayer() {
    const coop::MaybePlayer source = AlikePlayer();

    return source.has() ? source : NetplayJoiningAtMerge() ? coop::MaybePlayer(g_link.joined_source) : coop::MaybePlayer();
}
// The ticks both copies of a link step alike while their worlds are still apart: a pair's catch-up's window, then the lockstep from J
// (coop-soakapart: a catch-up that ends in a worlds merge goes into the lockstep at J still apart, the merge placing at J+1).
// DC_NETPLAY_MUTATE=merge_lockstep_apart (twin): the lockstep's part not, as before.
bool NetplayStepsAlike() {
    if (g_link.up && g_link.joined_at >= 0 && g_link.tick >= g_link.joined_at && !NetplayMutated("merge_lockstep_apart")) {
        return true;
    }
    return NetplayAlikeSource() != 0;
}
bool NetplayTookState() {
    return g_link.up && TakesState(RootCatch());
}
bool NetplaySetByCatchup() {
    const std::uint8_t how = HowNow();

    return (how & kHowPair) != 0 || (g_link.player.has() && (how & CopyBit(g_link.player.get())) != 0);
}
bool NetplaySetByMyJoin() {
    return g_link.player.has() && (HowNow() & CopyBit(g_link.player.get())) != 0;
}
// A running lockstep without this copy's player at this tick (its set not empty): the group's schedule this copy took with the group's
// state set (a star join, or a player back into its group), its own join's command still to come at J - 1.
bool NetplayJoinsRunningSet() {
    const std::uint8_t copies = g_link.up ? CopiesAt(g_link.tick) : 0;

    return copies != 0 && g_link.player.has() && (copies & CopyBit(g_link.player.get())) == 0;
}
bool NetplayLinkedBySnapshot() {
    const std::uint8_t how = HowNow();

    // (a star join always goes by the group's state set)
    return ((how & kHowPair) != 0 && (how & kHowSnap) != 0) || NetplaySetByMyJoin();
}
