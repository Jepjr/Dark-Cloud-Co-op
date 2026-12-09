// coop_lobby.cpp's part: the IP way's checks, players on this PC, the host's Friend's code. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- the IP way's checks (plan 4.3) ----

// a.b.c.d's four numbers, false for anything else.
bool Quad(const char *text, int out[4]) {
    return text != nullptr && std::sscanf(text, "%d.%d.%d.%d", &out[0], &out[1], &out[2], &out[3]) == 4;
}

// Inside a home or carrier network: never an outside sender's address.
bool PrivateAddress(const char *text) {
    int q[4];

    if (!Quad(text, q)) {
        return true;
    }
    return q[0] == 10 || q[0] == 127 || (q[0] == 192 && q[1] == 168) || (q[0] == 172 && q[1] >= 16 && q[1] < 32) || (q[0] == 169 && q[1] == 254) ||
           (q[0] == 100 && q[1] >= 64 && q[1] < 128);
}

bool CarrierAddress(const char *text) {
    int q[4];

    return Quad(text, q) && q[0] == 100 && q[1] >= 64 && q[1] < 128;
}

double Seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g.opened).count();
}

// Port forward: open / closed / unknown, claimed only as far as what was seen bears it out (the nat-punch audit: a
// changed STUN port alone is not "closed", Consistent NAT changes it too).
// (DC_LOBBY_TEST_WAN=a.b.c.d:port: STUN's answer as if it came, for the port check and its lines: the harness has no STUN server)
const char *TestWan(int &port) {
    static const char *const fake = TestEnv("DC_LOBBY_TEST_WAN");
    COOP_LOCAL_FN(test) static std::string       address;
    if (fake == nullptr) {
        return nullptr;
    }
    const char *colon = std::strrchr(fake, ':');
    address = colon != nullptr ? std::string(fake, colon) : fake;
    port = colon != nullptr ? std::atoi(colon + 1) : 0;
    return address.c_str();
}

Check PortCheck() {
    const int   port = NetplayLobbyPort();
    int         wan_port = 0;
    const char *wan = TestWan(wan_port) != nullptr ? TestWan(wan_port) : NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp_outside = NetUpnpOutside(upnp_port);
    const int   upnp = NetUpnpState();
    long long   sent = 0, heard = 0;
    const char *last_from = "";
    char        buf[200];

    NetSocketUdpCounts(sent, heard, last_from);

    // coop-pt1108s (Jep's 11-08 playtest: proven by any datagram): only a datagram from an address this socket had not sent to
    // proves the way in (a reply to our own punch or Hello comes through the hole we opened). DC_LOBBY_TEST_PUBLIC_OK=1: the
    // loopback addresses of one PC count as outside (the row's two copies).
    long long   fresh = 0;
    const char *fresh_from = "";

    NetSocketUdpFresh(fresh, fresh_from);
    if (fresh > 0 && fresh_from != nullptr && fresh_from[0] != '\0' && !PrivateAddress(fresh_from)) {
        return {"open", "Your port is open. Friends can join by your address", "open (proven)", std::string("a datagram from ") + fresh_from};
    }
    if (CarrierAddress(wan) || (upnp_outside[0] != '\0' && !NetUpnpPublic())) {
        return {"closed", "Your router is behind another one (carrier NAT).\nJoining by address will not work here; use CODE or STEAM", "closed (carrier NAT)",
                CarrierAddress(wan) ? std::string("STUN address ") + wan : std::string("UPnP outside address ") + upnp_outside};
    }
    if ((upnp == kUpnpMapped || upnp == kUpnpForwarded) && NetUpnpPublic()) {
        return {"open", "Your port looks open.\nIt is proven once a friend's first packet arrives", "open (likely)", upnp == kUpnpMapped ? "UPnP mapped" : "UPnP: forwarded by hand"};
    }
    if (wan[0] != '\0' && wan_port == port && !PrivateAddress(wan)) {
        return {"open", "Your port looks open.\nIt is proven once a friend's first packet arrives", "open (likely)", "STUN kept the port"};
    }
    if (wan[0] != '\0' && wan_port != port && upnp == kUpnpFailed) {
        std::snprintf(buf, sizeof buf, "Your port is closed. Forward UDP %d to this PC,\nor enable UPnP on your router to make this work", port);
        return {"closed", buf, "closed", "STUN changed the port and UPnP failed"};
    }
    if (wan[0] != '\0' && wan_port != port) {
        return {"unknown", "Your router changed the port; it may still work.\nIt is proven once a friend's first packet arrives", "unknown (port changed)",
                "STUN changed the port, UPnP " + std::string(upnp == kUpnpTrying ? "asking" : "off")};
    }
    if (Seconds() > 10.0) {
        return {"unknown", "Could not check your port:\nno answer from the STUN server", "unknown (no STUN answer)", "10 s without STUN"};
    }
    return {"checking", "Still checking your port...", "unknown (checking)", "STUN asked"};
}

Check UpnpCheck() {
    if (!NetplayLobbyUpnpWanted()) {
        return {"disabled", "UPnP is turned off in your settings", "off", "game.netplay_upnp"};
    }
    switch (NetUpnpState()) {
        case kUpnpMapped:
            return {"on", "Your router forwarded the port for you", "on", "mapped"};
        case kUpnpForwarded:
            return {"already forwarded", "Your port was already forwarded by hand.\nNothing to do", "already forwarded", "forwarded"};
        case kUpnpFailed: {
            std::string why = NetUpnpWhy();
            const bool  none = why.find("no UPnP") != std::string::npos;

            return {none ? "not detected" : "failed", "Enable UPnP on your router to make this work.\n(Reason: " + why + ".)", none ? "no router" : "failed", why};
        }
        default:
            return {"asking", "Asking your router...", "asking", "trying"};
    }
}

// coop-lobbystatus (Jep 11-21: "I'm never sure what UPnP is trying to tell me"): the rows' words, short and plain. The port is whether
// a friend can reach this PC by its address (or NAT code) without help; UPnP is whether the router opened it when asked.
std::string PortWord(const Check &port) {
    const std::string &st = port.state;
    if (st == "open (proven)") return "open, proven";      // a friend's first packet came in unasked
    if (st == "open (likely)") return "likely open";      // UPnP opened it, or STUN saw the port kept
    if (st == "closed (carrier NAT)") return port.from.rfind("STUN", 0) == 0 ? "ISP blocks" : "2nd router"; // the ISP's NAT, or a router in front of this one
    if (st == "closed") return "closed";
    if (st == "unknown (port changed)") return "may work";
    if (st == "unknown (no STUN answer)") return "can't check";
    return "checking...";
}

std::string UpnpWord(const Check &upnp) {
    const std::string &st = upnp.row;
    if (st == "disabled") return "off";
    if (st == "on") return NetUpnpPublic() ? "opened it" : "partial"; // (a router behind another: its opening reaches only the inner one)
    if (st == "already forwarded") return "by hand";
    if (st == "not detected") return "no reply";
    if (st == "failed") return "refused";
    return "asking...";
}

// coop-lobbystatus layout A (Jep 11-21): the note window's two connection lines, in place of the Port and UPnP words: what the router
// did, then what friends can do. "Closed" only where it was detected closed (the router changed the port and nothing opened it, the
// ISP's NAT, a router in front), and then that it can be forwarded by hand; unknown is never called closed.
std::pair<std::string, std::string> ConnectionLines(const Check &port, const Check &upnp) {
    const std::string &st = port.state;
    const std::string  forward = "Forward it, or friends join by NAT code or Steam";
    const std::string  either = "Friends can join by address or NAT code";
    const std::string  closed_why = upnp.state == "off" ? "UPnP is off" : upnp.state == "failed" ? "router refused UPnP" : "router didn't open it";

    if (st == "open (proven)") return {"Port open: a friend got in directly", either};
    if (st == "open (likely)") {
        if (port.from == "UPnP mapped") return {"Port opened by your router (UPnP)", either};
        if (port.from.rfind("UPnP", 0) == 0) return {"Port forwarded by hand", either};
        return {"Port may be open (not proven yet)", "Friends can try your address or NAT code"};
    }
    if (st == "closed (carrier NAT)") {
        if (port.from.rfind("STUN", 0) == 0) return {"Port closed (your ISP blocks it)", "Friends join by NAT code or Steam"};
        return {"Port closed (another router in front)", forward};
    }
    if (st == "closed") return {"Port closed (" + closed_why + ")", forward};
    if (st == "unknown (port changed)") {
        if (upnp.state == "off") return {"Port closed (UPnP is off)", forward}; // (the port changed and nothing asked the router to open it)
        return {"Checking your router...", ""};
    }
    if (st == "unknown (no STUN answer)") return {"Can't check the port (no internet answer)", "Friends can try Steam"};
    return {"Checking your port...", ""};
}

// The checks' log lines, once per change (plan 4.8).
void SayChecks() {
    if (g.local_only) {
        return;
    }
    const Check port = PortCheck();
    const Check upnp = UpnpCheck();
    const std::string code = NetplayLobbyCode();

    if (port.state != g.port_said) {
        g.port_said = port.state;
        std::fprintf(stderr, "lobby: port forward %s (%s)\n", port.state.c_str(), port.from.c_str());
    }
    if (upnp.state != g.upnp_said) {
        g.upnp_said = upnp.state;
        std::fprintf(stderr, "lobby: upnp %s (%s)\n", upnp.state.c_str(), upnp.from.c_str());
    }
    if (code != g.code_said) {
        g.code_said = code;
        std::fprintf(stderr, "lobby: code %s\n", code.empty() ? "(none yet)" : code.c_str());
    }
}

// ---- players on this PC (plan 4.6, Jep 21:22Z) ----

// coop-splitscreen (the developer 11-20): the seat card's Cross on Split screen or Multi screen. Split is built: the seat's pane opens in this
// window at the start. DC_LOBBY_MUTATE=split_refused (the twin): "coming later", the question stays up, as before.
void PickScreen(int s) {
    Seat &seat = g.seats[s];

    SplitRoomCheck(s, seat.screen_multi);
    if (!seat.screen_multi && Mutated("split_refused")) {
        SoundRefuse();
        Note("Split screen is coming later");
        std::fprintf(stderr, "lobby: seat %d split screen: coming later\n", s + 1);
        return;
    }
    // coop-v03pt2-g13d (Jep 11-30: "given a player chooses multiwindow, all players that press start on that window get a splitscreen on that
    // window"): in the lobby before the start, Multiwindow opens that player's window now: a copy that is a PC of its own on this one,
    // joining this lobby over loopback with its own lobby view, its own seat taken by its own Start (this seat given back), and its own
    // window's seats after it (its controllers' Starts while it is in front, their Split Screen its own panes). DC_LOBBY_MUTATE=window_at_start
    // (twin): the window opens at the start, the seat this lobby's, as before.
    if (seat.screen_multi && !PlayingShown() && !g.guest && !Mutated("window_at_start")) {
        char                why[128] = "";
        const int           pad = seat.pad;
        const unsigned long pid = NetplayLocalSpawnWindowPc(g.host_pad, pad, seat.identity, why, sizeof why);
        if (pid == 0) {
            SoundRefuse();
            Note(std::string("No window: ") + why);
            std::fprintf(stderr, "lobby: seat %d's Multiwindow: its window did not start: %s\n", s + 1, why);
            return;
        }
        SoundPick();
        std::fprintf(stderr, "lobby: seat %d's Multiwindow opens its window now (controller %d, pid %lu): a PC of its own joins this lobby; the seat "
                             "is given back\n", s + 1, pad + 1, pid);
        SplitPadHand(pad, pid); // (its window's from now: never free between, coop-pt3-multiwin)
        g.seats[s] = Seat{};
        return;
    }
    SoundPick();
    seat.screen_ask = false;
    if (seat.screen_multi) {
        std::fprintf(stderr, "lobby: seat %d multi screen: its window opens at the start\n", s + 1);
    } else {
        std::fprintf(stderr, "lobby: seat %d split screen: its pane opens in this window at the start\n", s + 1);
    }
}

int SeatOfPad(int pad) {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].local && g.seats[s].pad == pad) {
            return s;
        }
    }
    return -1;
}

// coop-sixticks (Jep 11-25: no wall-clock presses in tests; the six-player 3+3 ran quiet because its lobby presses were timed in
// seconds): DC_LOBBY_TEST_PRESS's and DC_LOBBY_TEST_PAD_PRESS's items take two more forms. "what@Nf": N lobby frames (a loaded PC
// runs fewer frames a second, but each frame does the same: the lobby's own steps keep their order), "what@N" seconds as before.
// "@event REGEX": an anchor (input_anchors.hpp CoopLogEventAdd: a line of this copy's own log, ">>" steps; no comma in it): the
// items after it wait until it happens and count their times from that frame: another copy's steps (a seat the host's table locked,
// a seat it gave) on an event, never on a guess at its time.
bool PressDue(const std::string &item, std::chrono::steady_clock::time_point at, int frame) {
    const std::size_t sign = item.find('@');

    if (sign == std::string::npos) {
        return true;
    }
    char        *end = nullptr;
    const double when = std::strtod(item.c_str() + sign + 1, &end);

    if (end != nullptr && *end == 'f') {
        return g.frames - frame >= when;
    }
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - at).count() >= when;
}

// An "@event" item: false while it has not happened (or not an anchor: kind -1); true once, its clock moved to this frame.
int PressAnchor(const std::string &item, std::chrono::steady_clock::time_point &at, int &frame) {
    COOP_LOCAL_FN(test) static std::map<std::string, int> ids;

    if (item.rfind("@event ", 0) != 0) {
        return -1;
    }
    const std::string pattern = item.substr(7);
    auto              found = ids.find(pattern);

    if (found == ids.end()) {
        found = ids.emplace(pattern, CoopLogEventAdd(pattern)).first;
    }
    if (!CoopLogEventSeen(found->second)) {
        return 0;
    }
    at = std::chrono::steady_clock::now();
    frame = g.frames;
    std::fprintf(stderr, "lobby: test press anchor happened (frame %d)\n", g.frames); // (not the pattern: the line would match it)
    return 1;
}

// The host's copy: Start on a controller nobody holds takes the next open seat for a player on this PC; that seat's card
// asks "Split screen / Multi screen" with that controller (Left/Right, Cross; Circle gives the seat back), then the seat is
// that controller's in this window like any other: its profile, its hand, its lock, its Leave? (Jep, 2026-11-01: no second
// window until the lobby is settled and calls for it). At the start each Multi screen seat's window opens, its controller
// handed over to it (HandOffLocalSeats); split screen is not built: "coming later", the question stays up. The separate
// shape (game.lobby_local): HOST's lobby refuses, MULTIPLAYER > LOCAL's takes.
// Test hook (DC_LOBBY_TEST_PAD_PRESS="N:what@seconds,..."): controller N's presses (start, left, right, up, down, cross,
// circle), each at its time after the lobby showed, as if made on that controller: a row's other local player on the
// lobby's own clock (not a script's tick count that races the lobby's show on a busy PC: Jep's root-cause rule). One press
// a frame at most, three frames apart, so a stall delays the presses and never merges them. Logged "lobby: test pad press".
std::uint16_t TestPadPress(int pad) {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_PAD_PRESS");
    std::size_t             &done = g.pad_pressed;
    int                     &last_frame = g.pad_pressed_frame;

    if (spec == nullptr || g.phase != Phase::Run || g.frames - last_frame < 3) {
        return 0;
    }
    // (a list may open on an "@event" anchor, coop-sixticks: its items each name their controller, and the anchor's colons are its own)
    const bool  anchored = spec[0] == '@';
    const char *list = anchored ? spec : std::strchr(spec, ':');
    const int   first = std::atoi(spec) - 1;

    if (list == nullptr) {
        return 0;
    }
    const std::string all = anchored ? list : list + 1;
    std::size_t       at = 0;
    std::size_t       index = 0;

    while (at < all.size()) {
        const std::size_t end = all.find(',', at);
        const std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);

        at = end == std::string::npos ? all.size() : end + 1;
        if (index++ < done) {
            continue;
        }
        if (const int anchor = PressAnchor(item, g.pad_press_at, g.pad_press_frame); anchor >= 0) {
            if (anchor == 0) {
                return 0;
            }
            done++;
            continue;
        }
        // (an item may name its own controller, "N:what@seconds"; else the spec's first; the presses keep their order)
        const std::size_t colon = item.find(':');
        const int         item_pad = colon != std::string::npos ? std::atoi(item.c_str()) - 1 : first;
        const std::size_t from = colon != std::string::npos ? colon + 1 : 0;
        const std::size_t sign = item.find('@');
        const std::string what = item.substr(from, sign == std::string::npos ? std::string::npos : sign - from);

        if (item_pad != pad) {
            return 0;
        }
        if (!PressDue(item, g.pad_press_at, g.pad_press_frame)) {
            return 0;
        }
        done++;
        last_frame = g.frames;
        std::fprintf(stderr, "lobby: test pad press %s on controller %d\n", what.c_str(), pad + 1);
        return what == "start"   ? kInputStart
               : what == "left"  ? kInputLeft
               : what == "right" ? kInputRight
               : what == "up"    ? kInputUp
               : what == "down"  ? kInputDown
               : what == "cross" ? kInputCross
               : what == "circle" ? kInputCircle
                                  : 0;
    }
    return 0;
}

void StepLocalPads() {
    ClaimOwnPad(g.host_pad); // (coop-v03pt2-g13d: the host's own controller)
    for (int pad = 0; pad < kInputPadCount; pad++) {
        InputPadState state = InputGetPad(pad);

        const std::uint16_t test = TestPadPress(pad);

        state.buttons |= test;
        state.connected = state.connected || test != 0;
        std::uint16_t down = (std::uint16_t) (state.buttons & ~g.pad_last[pad]);

        g.pad_last[pad] = state.buttons;
        // The keyboard is its typist's (Jep, 2026-11-01: whoever has the keyboard open uses it): it folds into the first
        // controller, so while another seat on this PC types a name (or the host its friend's NAT code) and a key is held,
        // the first controller's seat reads nothing this frame (its letters are that seat's buttons too). DC_LOBBY_MUTATE=
        // keys_shared (l-lobby -Case typist's twin): the keys reach it, as before.
        if (pad == 0 && KeyboardHeldByOther(pad == g.host_pad ? 0 : SeatOfPad(pad))) {
            if (down != 0) {
                std::fprintf(stderr, "lobby: controller 1's press held back (seat %d types)\n", KeyboardTypist() + 1);
            }
            down = 0;
            state.buttons = 0;
        }
        if (pad == g.host_pad) {
            g.host_down = state.connected ? down : 0;
            g.host_on = state.connected ? state.buttons : 0;
            continue;
        }
        const int s = SeatOfPad(pad);

        // A seated controller's seat steps every frame, as the host's own does, pressed or not (Jep's LAN pack 7 playtest,
        // 2026-11-01): stepped only on a frame with a new press, its locked model was driven on press frames alone (the
        // stick never read, a d-pad press ran on until the next press, a swing re-armed only by another press) and its
        // name's keyboard was read on those frames alone (letters with no button of their own never typed; Backspace's
        // key state went stale after one press).
        if (s >= 0 && !g.seats[s].screen_ask) {
            // (kInput* and PAD_* are the same bits; a controller pulled out reads released)
            StepSeat(s, state.connected ? Pad{down, state.buttons} : Pad{});
            continue;
        }
        if (!state.connected || down == 0) {
            continue;
        }

        if (s < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            if (Local() == LocalShape::Separate && !g.local_only) {
                SoundRefuse();
                Note("Local players: MULTIPLAYER > LOCAL");
                std::fprintf(stderr, "lobby: controller %d's Start refused (local players are MULTIPLAYER > LOCAL's)\n", pad + 1);
                continue;
            }
            int free = -1;

            for (int i = 1; i < LinkSeats() && free < 0; i++) {
                free = !g.seats[i].present ? i : -1;
            }
            if (free < 0) {
                SoundRefuse();
                Note("No open seat");
                std::fprintf(stderr, "lobby: controller %d's Start: no open seat\n", pad + 1);
                continue;
            }
            SoundPick();
            TakeLocalSeat(free, pad);
            std::fprintf(stderr, "lobby: controller %d took seat %d: split or multi screen?\n", pad + 1, free + 1);
            continue;
        }
        Seat &seat = g.seats[s];

        if (!seat.screen_ask) {
            continue; // (step_on_press's frame with no press)
        }
        // Split above Multi on the card: Up/Down choose (Jep's LAN pack 7 playtest: Left/Right alone moved between them);
        // Left/Right still do.
        const std::uint16_t choose = kInputLeft | kInputRight | kInputUp | kInputDown;

        if (down & choose) {
            seat.screen_multi = !seat.screen_multi;
            SoundMove();
            SplitRoomCheck(s, seat.screen_multi);
        } else if (down & kInputCircle) {
            SoundMove();
            std::fprintf(stderr, "lobby: controller %d gave seat %d back\n", pad + 1, s + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
            g.seats[s] = Seat{};
        } else if (down & kInputCross) {
            PickScreen(s);
        }
    }
}

// The start: each Multi screen seat on this PC gets its own window, its controller handed over to it (Jep, 2026-11-01: "if
// they have multiscreen selected, it hands that controller off to the multiscreen instance"). netplay starts the copies once
// this one hosts; each joins as that seat's identity (its profile and member, LateJoin) on that controller alone.
void HandOffLocalSeats() {
    // coop-splitscreen: the Split screen seats' panes. This copy's window goes to the split screen's window owner now, at the
    // start's black, and each split seat's copy comes in as a view of it (its pane, in seat order); a refused split (the render
    // thread off) falls back to that seat's own window.
    int split = 0;

    for (int s = 1; s < kSeats; s++) {
        split += g.seats[s].present && g.seats[s].local && !g.seats[s].screen_ask && !g.seats[s].screen_multi && g.seats[s].pad >= 0 ? 1 : 0;
    }
    bool split_on = false;

    if (split > 0) {
        char why[96] = "";

        split_on = SplitStartSession(std::min(1 + split, kSplitMaxViews), why, sizeof why);
        if (!split_on) {
            Note("Split screen: " + std::string(why) + " - its own window instead");
        }
        std::fprintf(stderr, "lobby: split screen for %d seat(s): %s\n", split, split_on ? "this window is split" : why);
    }
    int view = 1;

    for (int s = 1; s < kSeats; s++) {
        const Seat &seat = g.seats[s];

        if (seat.present && seat.local && !seat.screen_ask && !seat.screen_multi && seat.pad >= 0 && split_on && view < kSplitMaxViews) {
            NetplayLobbyHandOffSplit(s, g.host_pad, Mutated("handoff_unpaired") ? -1 : seat.pad, seat.identity, SplitSessionName(), view);
            std::fprintf(stderr, "lobby: seat %d hands controller %d to its pane (view %d, %s as %s)\n", s + 1, seat.pad + 1, view,
                         SeatName(s).c_str(), seat.pick >= 0 ? kMembers[seat.pick] : "?");
            view++;
            continue;
        }
        // coop-v03pt2-g13 (Jep): a Split Screen seat with no pane left (the window holds kSplitMaxViews) takes a window of its own,
        // as a refused split does: never no copy at all (it was lost at the start: neither branch took it).
        if (seat.present && seat.local && !seat.screen_ask && seat.pad >= 0) {
            // DC_LOBBY_MUTATE=handoff_unpaired (l-lobby -Case local's twin): the window gets no controller (it waits for a
            // press to claim one, as Local's plain window did).
            NetplayLobbyHandOff(s, g.host_pad, Mutated("handoff_unpaired") ? -1 : seat.pad, seat.identity);
            std::fprintf(stderr, "lobby: seat %d hands controller %d to its own window (%s as %s)\n", s + 1, seat.pad + 1,
                         SeatName(s).c_str(), seat.pick >= 0 ? kMembers[seat.pick] : "?");
        }
    }
}

// ---- the host's Friend's code (plan 4.3a) ----
