// coop_lobby.cpp's part: the Connection panel and the scripted test presses. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// The entry: Up/Down change the last letter, Right adds one, Left deletes one, Cross takes the code, Circle cancels (the
// code entry's keys, Join > Code).
// ---- coop-connpanel (Jep 11-21, mockup B with his changes): one Connection panel in the header for everything network, the same
// pre-game and in play: the NAT code at the top (hyphenated), cells IP and STEAM (Cross acts on each; coop-friendrow: the friend's code
// in a window of its own, opened by Select, no cell), and the router's two lines. Triangle opens it (Up too where the d-pad drives nothing), Circle leaves it.
// DC_LOBBY_MUTATE=connection_header_old (the twin): the header, hints and in-game rows as before.
bool ConnOld() {
    return Mutated("connection_header_old");
}

// The host's own panel: never a guest's (its header says its link), never a local-only lobby (nothing network).
bool ConnPanel() {
    return !ConnOld() && !g.guest && !g.local_only && !coop::LinkPlayer().joiner();
}

enum class Conn { Ip, Steam, Friend };
struct ConnCell {
    Conn        what;
    int         col, row;
    const char *label;
};
constexpr ConnCell kConnCells[] = {{Conn::Ip, 0, 0, "IP"}, {Conn::Steam, 1, 0, "STEAM"}, {Conn::Friend, 0, 1, "FRIEND'S CODE"}};
// coop-friendrow (Jep 11-22, "drop the friend code row, open it from the hint"): the panel's cells are IP and STEAM, one row; the
// friend's code window opens from Select ({select} in the hints), wherever the panel is offered. DC_LOBBY_MUTATE=friend_row (twin):
// the FRIEND'S CODE row as before (Cross on it opens the window), Select nothing.
bool FriendRow() {
    return Mutated("friend_row");
}
int ConnCellCount() {
    return FriendRow() ? 3 : 2;
}
int ConnRows() {
    return FriendRow() ? 2 : 1;
}
// (Up / Triangle land on the cell nearest the cards: FRIEND'S CODE in the twin, else IP)
int ConnEnter() {
    return FriendRow() ? 2 : 0;
}
// The panel's place: the title row, the cells' rows, the router's row (closed up by the row gone, its foot where it was).
int PanelY() {
    return FriendRow() ? 6 : 21;
}
int PanelH() {
    return FriendRow() ? 74 : 59;
}

std::string CodeClean(const std::string &text); // (below)

// A NAT code for reading: 8 letters 4-4, 10 letters 5-5 (as typed: up to 8 grouped by 4, past 8 by 5). DC_LOBBY_MUTATE=code_plain (twin): plain.
// Its letters first (CodeClean): netplay's own code comes hyphenated already (NatCode, 5-5), and the lobby's hyphen went in beside
// it: "44NVX--G95PC" on Jep's 11-23 playtest. DC_LOBBY_MUTATE=code_as_given (twin): grouped as given, as before.
std::string CodeShow(const std::string &given) {
    if (Mutated("code_plain") || ConnOld()) {
        return given;
    }
    const std::string code = Mutated("code_as_given") ? given : CodeClean(given);
    const std::size_t cut = code.size() > 8 ? 5 : 4;
    return code.size() > cut ? code.substr(0, cut) + "-" + code.substr(cut) : code;
}

// A shown code's shape for the log, its letters as #: "#####-#####".
std::string CodeShape(const std::string &shown) {
    std::string shape = shown;

    for (char &c : shape) {
        c = c == '-' ? '-' : '#';
    }
    return shape;
}

// A code as pasted or typed, cleaned: letters upper case, the look-alikes the code never uses read as the digits they mean (O 0,
// I and L 1, S 5, Z 2, B 8), spaces, hyphens, line ends and anything else dropped; ten at most.
std::string CodeClean(const std::string &text) {
    std::string out;
    for (const char raw : text) {
        char c = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 'a' + 'A') : raw;
        c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c == 'S' ? '5' : c == 'Z' ? '2' : c == 'B' ? '8' : c;
        if (c != '\0' && std::strchr(kCodeLetters, c) != nullptr && out.size() < 10) {
            out += c;
        }
    }
    return out;
}

// The friend's code entry opens: the code taken this session, else the one taken last time (game.lobby_friend_code: Jep 11-21, "no
// re-typing"). DC_LOBBY_MUTATE=friend_code_unsaved (twin): empty, as before.
void OpenCodeEntry() {
    SoundPick();
    g.code_open = true;
    g.code_text = g.friend_code;
    const char *from = "this game's";
    if (g.code_text.empty() && !Mutated("friend_code_unsaved")) {
        g.code_text = CodeClean(dc::platform::ConfigGet().lobby_friend_code);
        from = "the last one taken";
    }
    g.code_letter = 0;
    std::fprintf(stderr, "lobby: %sfriend's code entry opened (%s)\n", PlayingShown() ? "in-game: " : "",
                 g.code_text.empty() ? "empty" : (std::string("prefilled ") + g.code_text + " from " + from).c_str());
}

// What a Cross on a cell does, in the hints' words.
std::string ConnAct(Conn what) {
    switch (what) {
        case Conn::Ip: return g.ip_shown ? "Hide my IP" : "Show my IP";
        case Conn::Steam: return SteamInvites() == Invites::Off ? "Turn Steam on" : "Turn Steam off";
        case Conn::Friend: return "Enter a code";
    }
    return "";
}

void ConnSay(const char *why) {
    if (g.conn >= 0) {
        std::fprintf(stderr, "lobby: connection: on %s (%s)\n", kConnCells[g.conn].label, why);
    } else {
        std::fprintf(stderr, "lobby: connection: left (%s)\n", why);
    }
}

void StepCodeEntry(const Pad &pad);
bool LayoutOffered();
void LayoutStep(int step);

// The host's panel and the in-game LAYOUT, before the seat card: true when the press was theirs. `drive` is whether the d-pad drives
// a locked member's model here (pre-game, locked in): then only Triangle opens the panel.
bool StepConnection(const Pad &pad, bool drive) {
    if (g.code_open) {
        StepCodeEntry(pad);
        return true;
    }
    if (ConnPanel() && !FriendRow() && pad.Down(PAD_SELECT)) {
        // coop-friendrow: Select opens the friend's code window from the cards, the panel or the layout alike (the panel's cursor
        // stays where it was for after)
        OpenCodeEntry();
        return true;
    }
    if (g.conn >= 0) {
        const ConnCell &cell = kConnCells[g.conn];
        int             next = g.conn;
        if (pad.Down(PAD_CIRCLE) || pad.Down(PAD_TRIANGLE)) {
            SoundMove();
            g.conn = -1;
            ConnSay("Circle");
            return true;
        }
        if (pad.Down(PAD_CROSS)) {
            if (cell.what == Conn::Ip) {
                ToggleIp();
            } else if (cell.what == Conn::Steam) {
                SteamSelect();
            } else {
                OpenCodeEntry();
            }
            return true;
        }
        const int dr = pad.Down(PAD_UP) ? -1 : pad.Down(PAD_DOWN) ? 1 : 0;
        const int dc = pad.Down(PAD_LEFT) ? -1 : pad.Down(PAD_RIGHT) ? 1 : 0;
        if (dr == 0 && dc == 0) {
            return true; // (the cards' presses stay off while the panel has the cursor)
        }
        if (dr > 0 && cell.row == ConnRows() - 1) {
            SoundMove();
            g.conn = -1; // (Down off the bottom row: back to the cards)
            ConnSay("Down");
            return true;
        }
        // the cell that way: its row and column, else the other row's in that column (a column one cell short)
        for (int i = 0; i < ConnCellCount(); i++) {
            const ConnCell &c = kConnCells[i];
            if (dr != 0 && c.col == cell.col && c.row == cell.row + dr) {
                next = i;
            }
            if (dc != 0 && c.col == cell.col + dc && (c.row == cell.row || next == g.conn)) {
                next = i;
            }
        }
        if (next != g.conn) {
            SoundMove();
            g.conn = next;
            ConnSay("moved");
        }
        return true;
    }
    if (g.on_layout) {
        if (pad.Down(PAD_CIRCLE) || pad.Down(PAD_UP)) {
            SoundMove();
            g.on_layout = false;
            std::fprintf(stderr, "lobby: in-game: layout left\n");
        } else if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT) || pad.Down(PAD_CROSS)) {
            LayoutStep(pad.Down(PAD_LEFT) ? -1 : 1);
        }
        return true;
    }
    if (ConnPanel() && (pad.Down(PAD_TRIANGLE) || (pad.Down(PAD_UP) && !drive))) {
        SoundMove();
        g.conn = ConnEnter();
        ConnSay(pad.Down(PAD_TRIANGLE) ? "Triangle" : "Up from the cards");
        return true;
    }
    if (PlayingShown() && LayoutOffered() && pad.Down(PAD_DOWN)) {
        SoundMove();
        g.on_layout = true;
        std::fprintf(stderr, "lobby: in-game: on the layout\n");
        return true;
    }
    return false;
}

// Ctrl+V in the code entry: the clipboard's text, cleaned (CodeClean), in place of what was typed. DC_LOBBY_TEST_PASTE=text@s: as if
// that text were pasted that many seconds after the lobby showed (its line ends as \n). DC_LOBBY_MUTATE=paste_off (twin): no paste.
bool PasteCode() {
    COOP_LOCAL_FN(own) static bool       held = false;
    COOP_LOCAL_FN(test) static std::size_t test_done = 0;
    std::string       text;
    bool              pasted = false;
    const bool       *keys = SDL_GetKeyboardState(nullptr);
    const bool        ctrl = keys != nullptr && (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
    const bool        v = keys != nullptr && keys[SDL_SCANCODE_V];

    if (ctrl && v && !held) {
        if (char *clip = SDL_GetClipboardText()) {
            text = clip;
            SDL_free(clip);
            pasted = true;
        }
    }
    held = ctrl && v;
    if (const char *test = TestEnv("DC_LOBBY_TEST_PASTE"); test != nullptr && test_done == 0) {
        const std::string spec = test;
        const std::size_t at = spec.rfind('@');
        const double      when = at != std::string::npos ? std::atof(spec.c_str() + at + 1) : 0.0;
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - g.shown_at).count() >= when) {
            test_done = 1;
            text = spec.substr(0, at);
            for (std::size_t i; (i = text.find("\\n")) != std::string::npos;) {
                text.replace(i, 2, "\n");
            }
            pasted = true;
        }
    }
    if (!pasted || Mutated("paste_off")) {
        return ctrl; // (Ctrl held: its V is no letter)
    }
    g.code_text = CodeClean(text);
    g.code_letter = 0;
    SoundMove();
    std::fprintf(stderr, "lobby: friend's code pasted: %zu characters in, '%s' taken\n", text.size(), g.code_text.c_str());
    return true;
}

// The code entry's Enter / Cross: taken (and kept for next time), or refused.
void TakeFriendCode() {
    if (NetplayLobbyFriendCode(g.code_text.c_str())) {
        SoundPick();
        g.friend_code = g.code_text;
        g.friend_at = std::chrono::steady_clock::now();
        g.code_open = false;
        std::fprintf(stderr, "lobby: friend's code %s taken: punching\n", g.friend_code.c_str());
        if (!Mutated("friend_code_unsaved")) {
            dc::platform::Config config = dc::platform::ConfigGet();
            config.lobby_friend_code = g.friend_code;
            ConfigChange(config);
            std::fprintf(stderr, "lobby: friend's code kept for next time\n");
        }
    } else {
        SoundRefuse();
        Note("A code is 8 or 10 letters and digits");
    }
}

void StepCodeEntry(const Pad &pad) {
    bool enter = false;

    if (!ConnOld() && PasteCode()) {
        std::string none;
        KeyboardTyping(none, "", 0, &enter); // (the keys' state kept: Ctrl+V's V typed nothing)
        return;
    }
    if (KeyboardTyping(g.code_text, kCodeLetters, 10, &enter) && !enter) {
        return;
    }
    if (enter) {
        TakeFriendCode();
        return;
    }
    if ((pad.Down(PAD_UP) || pad.Down(PAD_DOWN)) && !g.code_text.empty()) {
        g.code_letter = (g.code_letter + (pad.Down(PAD_UP) ? 1 : kCodeLetterCount - 1)) % kCodeLetterCount;
        g.code_text.back() = kCodeLetters[g.code_letter];
        SoundMove();
    } else if (pad.Down(PAD_RIGHT)) {
        // (the same keys as Join > Code's entry: Right adds a 0, Up / Down count it on)
        if (g.code_text.size() < 10) {
            g.code_text += '0';
            g.code_letter = 0;
            SoundMove();
        }
    } else if (pad.Down(PAD_LEFT)) {
        if (!g.code_text.empty()) {
            g.code_text.pop_back();
            SoundMove();
        }
    } else if (pad.Down(PAD_CROSS)) {
        TakeFriendCode();
    } else if (pad.Down(PAD_CIRCLE) || pad.Down(PAD_TRIANGLE)) {
        SoundMove();
        g.code_open = false;
        std::fprintf(stderr, "lobby: friend's code entry closed\n");
    }
}

// What the Friend's code row says: the code and its punch ("punching... 4 s", "heard"); empty once a guest has a seat.
std::string FriendLine() {
    if (g.code_open) {
        return g.code_text + "_";
    }
    if (g.friend_code.empty()) {
        return "_ _ _ _ _ - _ _ _ _ _";
    }
    for (int s = 1; s < kSeats; s++) {
        if (g.seats[s].present && !g.seats[s].local) {
            return g.friend_code + (Mutated("status_old") ? "   linked" : "   joined");
        }
    }
    long long   sent = 0, heard = 0;
    const char *last_from = "";
    std::string friend_ip = NetplayLobbyFriend();

    NetSocketUdpCounts(sent, heard, last_from);
    friend_ip = friend_ip.substr(0, friend_ip.rfind(':'));
    if (last_from != nullptr && !friend_ip.empty() && std::string(last_from).rfind(friend_ip, 0) == 0) {
        return g.friend_code + (Mutated("status_old") ? "   heard" : "   answered");
    }
    const long long s = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g.friend_at).count();

    return g.friend_code + (Mutated("status_old") ? "   punching... " : "   connecting... ") + std::to_string(s) + " s";
}

// ---- DC_LOBBY_TEST_PRESS (a later test's scripted player, plan 5): "what@seconds,..." from the lobby's first shown frame,
// what one of left, right, lock, unlock, leave, yes, no, start, up, down, cross, circle, square, triangle, select, r1
// (coop-consent); done on this copy's own seat as its pad would. Logged "lobby: test press <what>".
void TestPresses() {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_PRESS");

    if (spec == nullptr) {
        g.presses_done = true;
        return;
    }
    std::string all = spec;
    std::size_t at = 0;
    std::size_t index = 0;

    while (at < all.size()) {
        std::size_t       end = all.find(',', at);
        const std::string item = all.substr(at, end == std::string::npos ? std::string::npos : end - at);

        at = end == std::string::npos ? all.size() : end + 1;
        if (index++ < g.pressed) {
            g.presses_done = at >= all.size();
            continue;
        }
        if (const int anchor = PressAnchor(item, g.press_at, g.press_frame); anchor >= 0) {
            if (anchor == 0) {
                return;
            }
            g.pressed++;
            g.presses_done = at >= all.size();
            continue;
        }
        const std::size_t sign = item.find('@');
        const std::string what = item.substr(0, sign);

        if (!PressDue(item, g.press_at, g.press_frame)) {
            return;
        }
        // "startall": Start, held until every seat in the link's capacity is present and locked (a test's host that waits
        // for its guest, whatever the guest's timing). (coop-wave7: "startallN", until N seats are: the link takes six now.)
        const bool start_all = what.rfind("startall", 0) == 0;

        if (start_all) {
            const int need = what.size() > 8 ? std::clamp(std::atoi(what.c_str() + 8), 1, kSeats) : LinkSeats();
            bool      ready = Present() >= need && EveryoneLocked();

            for (int s = 0; s < kSeats; s++) {
                ready = ready && !(g.seats[s].present && g.seats[s].naming);
            }
            if (!ready) {
                return;
            }
        }
        g.pressed++;
        std::fprintf(stderr, "lobby: test press %s\n", what.c_str());

        Seat &seat = g.seats[g.me];

        if (what == "left" || what == "right") {
            const int step = what == "left" ? -1 : 1;

            seat.hover = NextShown(g.me, seat.hover, step);
            std::fprintf(stderr, "lobby: seat %d on %s\n", g.me + 1, kMembers[seat.hover]);
            if (g.guest) {
                Send(kRequest);
            }
        } else if (what == "lock" && seat.pick < 0) {
            Lock(g.me);
        } else if (what == "unlock" && seat.pick >= 0) {
            Unlock(g.me);
        } else if (what == "leave") {
            seat.leaving = true;
            seat.leave_yes = false;
        } else if (what == "yes" || what == "no") {
            seat.leaving = false;
            std::fprintf(stderr, "lobby: seat %d leave? %s\n", g.me + 1, what.c_str());
            if (what == "yes") {
                Leave(g.me);
            }
        } else if (what == "start" && g.guest && !seat.active) {
            seat.active = true;
            std::fprintf(stderr, "lobby: seat %d pressed Start: lit\n", g.me + 1);
            Send(kRequest);
        } else if ((what == "start" || start_all) && !g.guest) {
            TryStart();
        } else if (what.rfind("want", 0) == 0 && g.guest) {
            // A guest's lock request for a member whatever its own screen shows (a request crossing another's lock).
            g.want = std::atoi(what.c_str() + 4);
            std::fprintf(stderr, "lobby: seat %d asks to lock %s\n", g.me + 1, IsUsable(g.want) ? kMembers[g.want] : "?");
            Send(kRequest);
        } else if (what == "select") {
            if (g.guest) {
                std::fprintf(stderr, "lobby: select ignored on a guest\n");
            } else {
                SteamSelect();
            }
        } else if (what.rfind("pad-", 0) == 0) {
            // coop-connpanel: a button on this copy's own controller this frame, as its pad would (the Connection panel's tests)
            const std::string b = what.substr(4);
            g.test_down |= b == "up" ? PAD_UP : b == "down" ? PAD_DOWN : b == "left" ? PAD_LEFT : b == "right" ? PAD_RIGHT : b == "cross" ? PAD_CROSS
                         : b == "circle" ? PAD_CIRCLE : b == "triangle" ? PAD_TRIANGLE : b == "square" ? PAD_SQUARE : b == "start" ? PAD_START : b == "select" ? PAD_SELECT : 0;
        } else if (what == "r1" && !g.guest && !g.local_only) {
            ToggleIp(); // coop-consent
        }
    }
}
