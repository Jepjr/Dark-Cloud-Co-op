// coop_lobby.cpp's part: local seats and the live parts. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// A guest copy's own controller this frame (NetplayLobbyOwnPad: the one its join reads), read every frame of its lobby so
// a press is new once. (kInput* and PAD_* are the same bits; a controller pulled out reads released.)
// ---- coop-sixseats step 4: local seats on a joining PC (DC_NETPLAY_TEST_PLAYERS; the third seat stays shut for players until wave 7)

// This copy is a guest that may seat its own other controllers: not a seat's copy a PC started (handed: its one controller is its
// seat's). DC_LOBBY_MUTATE=guest_locals_off (twin): never, as before (a joining PC had no local seats).
bool GuestLocalsOn() {
    // (coop-v03pt2-g13d: a Multiwindow pick's window, DC_LOBBY_WINDOW_PC, is a PC of its own: its controllers' Starts take its seats)
    static const bool handed = std::getenv("DC_LOBBY_WINDOW_PC") == nullptr &&
                               (std::getenv("DC_NETPLAY_LOCAL_PAD") != nullptr || std::getenv("DC_NETPLAY_PLAYER_ID") != nullptr);
    return g.guest && !handed && !Mutated("guest_locals_off");
}

int GuestLocalOfSeat(int s) {
    for (int k = 0; k < kSeats; k++) {
        if (g.locals[k].pad >= 0 && g.locals[k].seat == s) {
            return k;
        }
    }
    return -1;
}

Wire          Make(Kind kind);
void          CopyName(char out[16], const std::string &name);
std::uint16_t TestPadPress(int pad);

// coop-pt6c-lobbyseat (Jep's playtest 6c, 12-02: "P2 can press start to join, but then cant move up or down or press x to select splitscreen or
// cancel, you can hear them press start again"): a lone player's pad 0 reads every controller at once (InputSetPadsMerged), so a seat step
// reading pad 0 as "controller 1" saw each other controller's press on it too. His own controller was controller 4, so pad 0 was not his to
// skip: controller 2's Start took seat 2 for "controller 1" (its card then read controller 1, nobody's) and the same Start on controller 2
// itself found seat 2 held; every later Start of it was refused, its Up/Down/Cross/Circle read by no card. Every seat step (in play, the
// host's and a joining PC's; before the start, a joining PC's, whose pads nothing pins) reads each controller as itself. The test's presses
// (tests[pad]) are made as the device makes them: a merged pad 0 shows every other one's too.
// DC_LOBBY_MUTATE=seat_pads_merged (twin): read as the game reads them, merged, as before.
InputPadState PadAlone(int pad, const std::uint16_t (&tests)[kInputPadCount]) {
    const bool merged = InputPadsMerged();
    const bool alone = !Mutated("seat_pads_merged");
    if (alone) {
        InputSetPadsMerged(false);
    }
    InputPadState state = InputGetPad(pad); // (a copy: the merge is put back before the next read)
    InputSetPadsMerged(merged);
    state.buttons |= tests[pad];
    for (int other = 1; other < kInputPadCount && pad == 0 && merged && !alone; other++) {
        state.buttons |= tests[other];
    }
    return state;
}
constexpr std::uint16_t kNoTests[kInputPadCount] = {};

// A local seat's message to the host: its own identity, its card's answers (its profile is "Player N", its seat's number).
void SendLocal(Kind kind, int k) {
    const auto &l = g.locals[k];
    Wire        wire = Make(kind);
    wire.identity = l.identity;
    wire.asker = Identity(); // (coop-seataddress: this copy asks; the seat's own is not there yet)
    wire.your_seat = kNone;
    wire.hover = l.hover >= 0 ? (std::uint8_t) l.hover : kNone;
    wire.want = l.want >= 0 ? (std::uint8_t) l.want : kNone;
    wire.active = 1;
    wire.named = l.seat >= 0 && !l.screen_ask ? 1 : 0;
    CopyName(wire.name, l.seat >= 0 ? "Player " + std::to_string(l.seat + 1) : std::string());
    wire.split_view = !l.screen_ask && !l.screen_multi ? 1 : 0;
    NetSocketSend(&wire, sizeof wire);
}

void SeatCopyStarts(State::GuestLocal &l) {
    l.handed = std::chrono::steady_clock::now();
}

// coop-seatkept: a seat this joining PC asked for has no copy that speaks for it while its card is up and while its copy starts. Asked for once and
// named, nothing more was said of it, and the host's game gives a seat silent for kSilence to the next joiner: a second controller here that
// pressed Start later got the first one's seat, both copies started as one player. In the host's running game this copy says the seat is still wanted
// (kRequest, which there only keeps it: PlayingReceive), each quarter second: with no end while its card is up, then for as long as the host waits for a
// window of its own PC (3 kSilence). DC_LOBBY_MUTATE=seat_asked_once (twin): said no more once named, as before.
void KeepAskedSeats() {
    const auto now = std::chrono::steady_clock::now();

    if (!GuestLocalsOn() || now < g.keep_due || Mutated("seat_asked_once")) {
        return;
    }
    g.keep_due = now + kSendEvery;
    for (int k = 0; k < kSeats; k++) {
        const auto &l = g.locals[k];

        if (l.pad >= 0 && l.seat >= 0 && (l.screen_ask || now - l.handed < 3 * kSilence)) {
            SendLocal(kRequest, k);
        }
    }
}

void StepGuestPad();

// The guest's other controllers (as the host's StepLocalPads): Start asks the host for a seat; its card asks Split Screen or
// Multiwindow (Up/Down/Left/Right, Cross picks, Circle gives it back); then Left/Right its member, Cross locks it.
void StepGuestLocalPads() {
    if (!GuestLocalsOn()) {
        return;
    }
    static const int own = std::max(0, NetplayActivePad());
    ClaimOwnPad(own); // (coop-v03pt2-g13d: this window's own player's controller)
    std::uint16_t tests[kInputPadCount] = {};
    for (int pad = 0; pad < kInputPadCount; pad++) {
        tests[pad] = TestPadPress(pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        InputPadState       state = PadAlone(pad, tests);
        const std::uint16_t test = tests[pad];
        state.connected = state.connected || test != 0;
        const std::uint16_t down = static_cast<std::uint16_t>(state.buttons & ~g.pad_last[pad]);
        g.pad_last[pad] = state.buttons;
        if (pad == own || !state.connected || down == 0) {
            continue;
        }
        int k = -1;
        for (int i = 0; i < kSeats; i++) {
            k = g.locals[i].pad == pad ? i : k;
        }
        if (k < 0) {
            if ((down & kInputStart) == 0 || !StartTakesSeatHere(pad)) {
                continue;
            }
            for (int i = 0; i < kSeats && k < 0; i++) {
                k = g.locals[i].pad < 0 ? i : -1;
            }
            auto &l = g.locals[k];
            l = State::GuestLocal{};
            l.pad = pad;
            l.screen_multi = CardMultiFirst();
            l.identity = (Identity() ^ (0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>(pad + 11))) | 1;
            SoundPick();
            std::fprintf(stderr, "lobby: controller %d on this joining PC asks the host for a seat\n", pad + 1);
            SendLocal(kHello, k);
            continue;
        }
        auto &l = g.locals[k];
        if (l.seat < 0) {
            continue; // (the host's table names its seat)
        }
        if (l.screen_ask) {
            SplitRoomCheck(l.seat, l.screen_multi);
            if (down & (kInputLeft | kInputRight | kInputUp | kInputDown)) {
                l.screen_multi = !l.screen_multi;
                SoundMove();
                SplitRoomCheck(l.seat, l.screen_multi);
            } else if (down & kInputCircle) {
                SoundMove();
                std::fprintf(stderr, "lobby: controller %d gave seat %d back\n", pad + 1, l.seat + 1); SplitPadRelease(pad); // (coop-v03pt2-g13d: free for any window again)
                SendLocal(kBye, k);
                l = State::GuestLocal{};
            } else if (down & kInputCross) {
                // coop-v03pt2-g13e (same rules on every PC): a joining PC's Multiwindow pick opens its window now, as the host's PC's
                // does (PickScreen): its own lobby joining the host, this seat given back for it to take. DC_LOBBY_MUTATE=window_at_start (twin).
                if (l.screen_multi && !PlayingShown() && !Mutated("window_at_start")) {
                    char                why[128] = "";
                    const unsigned long pid = NetplayLobbyGuestOpenWindowPc(pad, l.identity, why, sizeof why);
                    if (pid == 0) {
                        SoundRefuse();
                        Note(std::string("No window: ") + why);
                        std::fprintf(stderr, "lobby: seat %d (this joining PC)'s Multiwindow: its window did not start: %s\n", l.seat + 1, why);
                        continue;
                    }
                    SoundPick();
                    std::fprintf(stderr, "lobby: seat %d (this joining PC)'s Multiwindow opens its window now (controller %d, pid %lu): a PC of its "
                                         "own joins the host's lobby; the seat is given back\n", l.seat + 1, pad + 1, pid);
                    SplitPadHand(pad, pid); // (coop-pt3-multiwin: its window's from now)
                    SendLocal(kBye, k);
                    l = State::GuestLocal{};
                    continue;
                }
                SoundPick();
                l.screen_ask = false;
                l.hover = NextFree(l.seat, 0, 1);
                std::fprintf(stderr, "lobby: seat %d on this joining PC (controller %d): %s\n", l.seat + 1, pad + 1, l.screen_multi ? "Multiwindow" : "Split Screen");
                SendLocal(kRequest, k);
            }
            continue;
        }
        if (g.seats[l.seat].pick >= 0) {
            continue; // (locked: the host's table says so)
        }
        if (down & (kInputLeft | kInputRight)) {
            l.hover = NextFree(l.seat, l.hover, down & kInputLeft ? -1 : 1);
            SoundMove();
            SendLocal(kRequest, k);
        } else if (down & kInputCross) {
            l.want = l.hover;
            SoundPick();
            std::fprintf(stderr, "lobby: seat %d on this joining PC asks to lock %s\n", l.seat + 1, IsUsable(l.want) ? kMembers[l.want] : "?");
            SendLocal(kRequest, k);
        }
    }
}

// The start on a joining PC: its local seats' copies, a pane of this window each (Split Screen) or a window (Multiwindow), each joining
// the host as its seat's player (its identity, its controller), as the host's own HandOffLocalSeats does on the host's PC.
void HandOffGuestLocals() {
    if (!GuestLocalsOn()) {
        return;
    }
    int split = 0;
    for (const auto &l : g.locals) {
        split += l.pad >= 0 && l.seat >= 0 && !l.screen_ask && !l.screen_multi ? 1 : 0;
    }
    bool split_on = false;
    if (split > 0) {
        char why[96] = "";
        split_on = SplitStartSession(std::min(1 + split, kSplitMaxViews), why, sizeof why);
        std::fprintf(stderr, "lobby: split screen on this joining PC for %d seat(s): %s\n", split, split_on ? "this window is split" : why);
    }
    int  view = 1;
    bool any = false;
    for (auto &l : g.locals) {
        if (l.pad < 0 || l.seat < 0 || l.screen_ask) {
            continue;
        }
        any = true;
        SeatCopyStarts(l);
        if (!l.screen_multi && split_on && view < kSplitMaxViews) {
            NetplayLobbyHandOffSplit(l.seat, NetplayActivePad(), l.pad, l.identity, SplitSessionName(), view);
            std::fprintf(stderr, "lobby: seat %d (this joining PC) hands controller %d to its pane (view %d)\n", l.seat + 1, l.pad + 1, view);
            view++;
        } else {
            NetplayLobbyHandOff(l.seat, NetplayActivePad(), l.pad, l.identity);
            std::fprintf(stderr, "lobby: seat %d (this joining PC) hands controller %d to its own window\n", l.seat + 1, l.pad + 1);
        }
    }
    char why[128] = "";
    if (any && !NetplayLobbyGuestHandOffsNow(why, sizeof why)) {
        std::fprintf(stderr, "lobby: this joining PC's seats' copies not started: %s\n", why);
    }
}

void StepGuestPad() {
    g.guest_pad = NetplayLobbyOwnPad();
    const std::uint16_t buttons = g.guest_pad.connected ? g.guest_pad.buttons : 0;

    g.guest_down = (std::uint16_t) (buttons & ~g.guest_last);
    g.guest_on = buttons;
    g.guest_last = buttons;
    g.test_down = 0; // (coop-pt4joinflow: a guest's scripted pad-* presses came in through its controller's read above, OwnInput)
}

// The keyboard's typing for a name or a code (Jep: the keyboard should work for both): letters and digits as typed (only
// those in allowed), Backspace deletes, Enter is done. True when a key was typed or is still held this frame (its pad presses
// then go unread: the keyboard's letters are the pad's buttons too). Read every frame of a typing seat (StepLocalPads), so a
// key's last state is never stale.
// Test hook (DC_LOBBY_TEST_KEYS="keys@from-to,..."): the keyboard as if each item's keys (A-Z, 0-9; '<' Backspace, '>'
// Enter) were held from..to seconds after the lobby showed, beside the real keyboard (an input script's keys never reach
// SDL's keyboard state, which the lobby reads). A row's typist on the lobby's own clock (l-lobby -Case typist).
bool TestKeyHeld(SDL_Scancode code) {
    static const char *const spec = TestEnv("DC_LOBBY_TEST_KEYS");

    if (spec == nullptr || g.phase != Phase::Run) {
        return false;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - g.shown_at).count();

    for (const char *at = spec; at != nullptr && *at != '\0';) {
        const char *sign = std::strchr(at, '@');
        double      from = 0.0, to = -1.0;

        if (sign == nullptr || std::sscanf(sign + 1, "%lf-%lf", &from, &to) != 2) {
            return false;
        }
        for (const char *c = at; c < sign && now >= from && now <= to; c++) {
            const SDL_Scancode key = *c >= 'A' && *c <= 'Z' ? (SDL_Scancode) (SDL_SCANCODE_A + (*c - 'A'))
                                     : *c == '0'            ? SDL_SCANCODE_0
                                     : *c >= '1' && *c <= '9' ? (SDL_Scancode) (SDL_SCANCODE_1 + (*c - '1'))
                                     : *c == '<'            ? SDL_SCANCODE_BACKSPACE
                                     : *c == '>'            ? SDL_SCANCODE_RETURN
                                                            : SDL_SCANCODE_UNKNOWN;
            if (key == code) {
                return true;
            }
        }
        at = std::strchr(sign, ',');
        at = at != nullptr ? at + 1 : nullptr;
    }
    return false;
}

// Whether any key is held for the test (DC_LOBBY_TEST_KEYS).
bool TestAnyKeyHeld() {
    for (int code = SDL_SCANCODE_A; code <= SDL_SCANCODE_0; code++) {
        if (TestKeyHeld((SDL_Scancode) code)) {
            return true;
        }
    }
    return TestKeyHeld(SDL_SCANCODE_RETURN) || TestKeyHeld(SDL_SCANCODE_BACKSPACE);
}

bool KeyboardTyping(std::string &text, const char *allowed, std::size_t most, bool *enter) {
    const bool *state = SDL_GetKeyboardState(nullptr);
    bool        typed = false;

    *enter = false;
    if (state == nullptr) {
        return false;
    }
    for (int i = 0; i < 38; i++) {
        const bool      letter = i < 26;
        const char      c = letter ? (char) ('A' + i) : i < 36 ? (char) ('0' + (i - 26)) : 0;
        const SDL_Scancode code = letter ? (SDL_Scancode) (SDL_SCANCODE_A + i)
                                  : i < 36 ? (SDL_Scancode) (i == 26 ? SDL_SCANCODE_0 : SDL_SCANCODE_1 + (i - 27))
                                  : i == 36 ? SDL_SCANCODE_BACKSPACE : SDL_SCANCODE_RETURN;
        // (coop-forwardtype: on a split screen the keys held in the owner's window come forwarded; DC_LOBBY_MUTATE=forwarded_keys_unread: not read)
        const bool      held = state[code] || TestKeyHeld(code) || (SplitForwardedKeyHeld(code) && !Mutated("forwarded_keys_unread"));

        if (held && !g.keys[i]) {
            typed = true;
            if (i == 36) {
                if (!text.empty()) {
                    text.pop_back();
                }
            } else if (i == 37) {
                *enter = true;
            } else if (std::strchr(allowed, c) != nullptr && text.size() < most) {
                text += c;
            }
        }
        g.keys[i] = held;
        // (a key still held keeps the pad's read off too: the keyboard's keys are the first controller's buttons and stick)
        typed = typed || held;
    }
    return typed;
}

// The profile ask on this copy's own card: Left/Right through the free profiles and "New", Cross picks; "New" opens the
// name entry: the keyboard types it, or the pad (Up/Down a letter, Right add, Left delete); Cross or Enter done, Circle back.
// A seat's locking Cross let go: this copy's own seat's, or another local player's on the host's copy (each its own).
bool &Armed(int s) {
    return !g.guest && s != 0 && g.seats[s].local ? g.seats[s].armed : g.attack_armed;
}

// Another seat on this copy types its profile's name (the keyboard has one typist at a time: Jep's playtest).
bool OtherTyping(int s) {
    for (int other = 0; other < kSeats; other++) {
        if (other != s && g.seats[other].present && g.seats[other].typing) {
            return true;
        }
    }
    return false;
}

// The seat on this copy the keyboard belongs to now: the one typing its profile's name, or the host's while its friend's
// NAT code entry is open; -1 none.
int KeyboardTypist() {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].naming && g.seats[s].typing) {
            return s;
        }
    }
    return g.code_open ? 0 : -1;
}

// Whether a key is held for a typist other than seat s (its keys are not s's buttons).
bool KeyboardHeldByOther(int s) {
    const int typist = KeyboardTypist();

    if (typist < 0 || typist == s) {
        return false;
    }
    int         count = 0;
    const bool *state = SDL_GetKeyboardState(&count);

    for (int i = 0; state != nullptr && i < count; i++) {
        if (state[i]) {
            return true;
        }
    }
    return TestAnyKeyHeld();
}

void StepNaming(int s, const Pad &pad) {
    Seat                          &seat = g.seats[s];
    const std::vector<std::string> names = g.guest ? g.guest_profiles : FreeProfiles(s);
    const int                      count = (int) names.size() + 1; // the last is "New"

    if (seat.typing) {
        static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        constexpr int         kLetterCount = 36;
        bool                  enter = false;

        if (KeyboardTyping(seat.entry, kLetters, 10, &enter) && !enter) {
            return;
        }
        if (enter && !seat.entry.empty()) {
            seat.typing = false;
            if (g.guest) {
                g.asked_name = seat.entry;
                Send(kRequest);
            } else if (!Name(s, seat.entry)) {
                SoundRefuse();
                Note(seat.entry + " is in use");
                return;
            }
            SoundPick();
            return;
        }
        if (pad.Down(PAD_UP) || pad.Down(PAD_DOWN)) {
            if (seat.entry.empty()) {
                seat.entry = "A";
            }
            seat.letter = (seat.letter + (pad.Down(PAD_UP) ? kLetterCount - 1 : 1)) % kLetterCount;
            seat.entry.back() = kLetters[seat.letter];
            SoundMove();
        } else if (pad.Down(PAD_RIGHT) && seat.entry.size() < 10) {
            seat.entry += kLetters[seat.letter];
            SoundMove();
        } else if (pad.Down(PAD_LEFT) && !seat.entry.empty()) {
            seat.entry.pop_back();
            SoundMove();
        } else if (pad.Down(PAD_CROSS) && !seat.entry.empty()) {
            seat.typing = false;
            if (g.guest) {
                g.asked_name = seat.entry;
                Send(kRequest);
            } else if (!Name(s, seat.entry)) {
                SoundRefuse();
                Note(seat.entry + " is in use");
                return;
            }
            SoundPick();
        } else if (pad.Down(PAD_CIRCLE)) {
            seat.typing = false;
            SoundMove();
        }
        return;
    }
    if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT)) {
        seat.profile = (seat.profile + (pad.Down(PAD_LEFT) ? count - 1 : 1)) % count;
        SoundMove();
    } else if (pad.Down(PAD_CROSS)) {
        if (seat.profile >= (int) names.size()) {
            // One typist at a time on this copy: not while the friend's NAT code or another local player's name is typed.
            if (g.code_open || OtherTyping(s)) {
                SoundRefuse();
                return;
            }
            seat.typing = true;
            seat.entry.clear();
            seat.letter = 0;
            SoundPick();
            return;
        }
        SoundPick();
        if (g.guest) {
            g.asked_name = names[seat.profile];
            Send(kRequest);
        } else if (!Name(s, names[seat.profile])) {
            SoundRefuse();
        }
    }
}

// ---- the live parts (coop-lobbyleave, Jep's pack 8 playtest, 2026-11-04: "it didn't sync that P2 was selecting their profile
// until they had already picked it. Neither player can see each other moving in the lobby"): a seat's naming card and its
// locked model's stick and swing go to the other copies as they change, not only its hand and its lock.

std::string NameOf(const char in[16]);

// Whether this copy plays seat s (the host: its own seat and its local controllers'; a guest: its own).
bool PlayedHere(int s) {
    // coop-sixseats: a guest plays its own seat and its PC's local seats (a joining PC's split screen). DC_LOBBY_MUTATE=guest_locals_off: its own alone.
    return g.guest ? s == g.me || (GuestLocalsOn() && GuestLocalOfSeat(s) >= 0) : g.seats[s].local;
}

// coop-seatkind: the seat's PC and pane. A seat played here is on this PC (this copy's own seat: a pane if this copy is one; a
// lobby seat of this PC not yet handed: a pane if its player chose Split screen); another's as its copy said (or the table).
std::uint64_t SeatPc(int s) {
    const Seat &seat = g.seats[s];
    return seat.pc != 0 ? seat.pc : PlayedHere(s) ? ThisPcId() : 0;
}

bool SeatSplit(int s) {
    const Seat &seat = g.seats[s];
    if (seat.pc != 0) {
        return seat.split;
    }
    if (s == g.me || (!g.guest && s == 0)) {
        return SplitView();
    }
    return PlayedHere(s) && !seat.screen_ask && !seat.screen_multi;
}

// The seat as this copy sees it (the developer 11-20: "same PC split -> split screen, same PC own window -> multiwindow, other PC -> online").
// DC_LOBBY_MUTATE=seat_kind_local (twin): Seat::local read as "this PC", as before.
std::string SeatWhere(int s) {
    if (Mutated("seat_kind_local")) {
        return g.seats[s].local ? "this PC" : "online";
    }
    const std::uint64_t pc = SeatPc(s);
    if (pc == 0) {
        return "joining";
    }
    if (pc != ThisPcId()) {
        return "online";
    }
    return SeatSplit(s) ? "split screen" : "multiwindow";
}

// A seat played here: its naming card's text as this copy shows it (the name typed, else the profile under its hand).
std::string CardText(int s) {
    const Seat &seat = g.seats[s];

    if (!seat.naming) {
        return "";
    }
    if (seat.typing) {
        return seat.entry;
    }
    const std::vector<std::string> names = g.guest ? g.guest_profiles : FreeProfiles(s);

    return seat.profile < (int) names.size() ? names[seat.profile] : "New";
}

std::int8_t StickByte(float v) {
    return (std::int8_t) std::lround(std::clamp(v, -1.0f, 1.0f) * 127.0f);
}

// The live parts of the seats this copy plays, as one number (a change sends them at once).
std::uint64_t LiveSign() {
    std::uint64_t sign = 1469598103934665603ull;

    for (int s = 0; s < kSeats; s++) {
        const Seat &seat = g.seats[s];

        if (!seat.present || !PlayedHere(s)) {
            continue;
        }
        const std::string text = CardText(s) + (seat.typing ? "_" : "");
        const int         parts[] = {s, StickByte(seat.drive_x) / 16, StickByte(seat.drive_y) / 16, seat.drive_attack ? 1 : 0};

        for (int part : parts) {
            sign = (sign ^ (std::uint64_t) (part + 1000)) * 1099511628211ull;
        }
        for (char c : text) {
            sign = (sign ^ (std::uint8_t) c) * 1099511628211ull;
        }
    }
    return sign;
}

// Another copy's seat, as its message carried it: its model's stick and swing, its card's text (logged as it changes).
void TakeLive(int s, std::int8_t x, std::int8_t y, std::uint8_t attack, std::uint8_t typing, const char shown[16]) {
    Seat             &seat = g.seats[s];
    const std::string text = NameOf(shown);

    seat.drive_x = x / 127.0f;
    seat.drive_y = y / 127.0f;
    seat.drive_attack = attack != 0;
    if (text != seat.shown || (typing != 0) != seat.shown_typing) {
        seat.shown = text;
        seat.shown_typing = typing != 0;
        if (!text.empty() || seat.shown_typing) {
            std::fprintf(stderr, "lobby: seat %d's card shows %s%s%s (its copy's)\n", s + 1, seat.shown_typing ? "Name: " : "< ", text.c_str(),
                         seat.shown_typing ? "_" : " >");
        }
    }
    if ((x != 0 || y != 0 || attack != 0) && !g.live_said[s]) {
        g.live_said[s] = true;
        std::fprintf(stderr, "lobby: seat %d's model driven by its copy (stick %d %d, swing %d)\n", s + 1, x, y, attack);
    }
}

// Each frame: the locked models of the seats played on other copies, driven as those copies sent them.
void DriveOthers() {
#if DC_LOBBY_MODELS
    for (int s = 0; s < kSeats; s++) {
        const Seat &seat = g.seats[s];

        if (seat.present && seat.pick >= 0 && !PlayedHere(s)) {
            lobbymodels::Drive(seat.pick, seat.drive_x, seat.drive_y, seat.drive_attack);
        }
    }
#endif
}

void Lock(int s) {
    Seat &seat = g.seats[s];

    if (seat.naming) {
        return;
    }
    if (!Free(seat.hover, s)) {
        SoundRefuse();
        const int by = LockedBy(seat.hover);
        std::fprintf(stderr, "lobby: seat %d refused %s (%s)\n", s + 1, seat.hover >= 0 ? kMembers[seat.hover] : "?",
                     by >= 0 ? ("taken by seat " + std::to_string(by + 1)).c_str() : "not yet in the story");
        // (refused, the hand stays: Jep's playtest, 2026-11-03, the slot already says why.
        return;
    }
    SoundPick();
    if (g.guest) {
        // A guest asks; the host's table says whether it got it (one owner: two locks on one face cannot both win).
        g.want = seat.hover;
        std::fprintf(stderr, "lobby: seat %d asks to lock %s\n", s + 1, kMembers[g.want]);
        Send(kRequest);
        return;
    }
    Armed(s) = false; // (the Cross that locked is not also a swing: Jep's playtest)
    seat.pick = seat.hover;
    std::fprintf(stderr, "lobby: seat %d locked %s\n", s + 1, kMembers[seat.pick]);
#if DC_LOBBY_MODELS
    lobbymodels::SetLocked(seat.pick, true);
#endif
    Note(!EveryoneLocked() ? "" : Mutated("status_old") ? "Everyone is locked in: Start when ready" : "All locked in: press Start");
}

void Unlock(int s) {
    Seat &seat = g.seats[s];

    SoundMove();
    std::fprintf(stderr, "lobby: seat %d unlocked %s\n", s + 1, kMembers[seat.pick]);
#if DC_LOBBY_MODELS
    lobbymodels::SetLocked(seat.pick, false);
#endif
    seat.hover = seat.pick;
    seat.pick = -1;
    if (g.guest) {
        g.want = -1;
        Send(kRequest);
    }
}

void Leave(int s) {
    std::fprintf(stderr, "lobby: seat %d left\n", s + 1);
    if (g.guest && s == g.me) {
        // A guest leaves: its Bye (three, in case one is lost), then its join is given up, back to JOIN's level.
        for (int i = 0; i < 3; i++) {
            Send(kBye);
        }
        NetplayLobbyLeaveJoin(nullptr);
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
        // coop-pt4joinflow (Jep's playtest 4, report 4: "if P3 joins and hits multiscreen, they can't leave afterwards"): a copy this PC
        // started for a seat (its pane or its window, handed its controller) joins by its start's join-at-once, which a join given up
        // starts again: its Leave was a new Hello, the seat taken again at once (his log 12-02 02:20: "seat 3 said bye / left / a guest
        // takes seat 3" three times). It has no title of its own to go back to: it closes, as its player's Quit closes it (a pane leaves
        // its window). Players 2-6 alike. DC_LOBBY_MUTATE=handed_leave_rejoins (twin): back to its title, joining again, as before.
        static const bool handed = std::getenv("DC_NETPLAY_LOCAL_PAD") != nullptr || std::getenv("DC_NETPLAY_PLAYER_ID") != nullptr;
        if (handed && !Mutated("handed_leave_rejoins")) {
            std::fprintf(stderr, "lobby: seat %d's copy was started for its seat: it closes (%s)\n", s + 1, SplitView() ? "its pane leaves" : "its window");
            if (SplitView()) {
                SplitViewQuits();
            } else {
                SDL_Event quit{};
                quit.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit);
            }
        }
        return;
    }
    if (s == 0) {
        // The host's Leave closes the lobby (plan 4.1): back to MULTIPLAYER > HOST's Start / Continue.
        std::fprintf(stderr, "lobby: closed by the host\n");
        g.leaving = Result::Closed;
        g.phase = Phase::FadeOut;
        return;
    }
    Note(SeatName(s) + " left");
    g.seats[s] = Seat{};
    g_remote[s] = Remote{};
}

// One local seat's pad this frame (OwnPad: the host's own seat, or a guest copy's).
void StepSeat(int s, const Pad &pad) {
    Seat &seat = g.seats[s];

    if (seat.pick < 0) {
        seat.drive_x = seat.drive_y = 0.0f; // (its model stands, for the other copies too)
        seat.drive_attack = false;
    }

    if (seat.naming && !seat.leaving) {
        // The profile ask first (plan 4.10); Circle there still asks Leave? (not while typing a name).
        if (pad.Down(PAD_CIRCLE) && !seat.typing) {
            SoundMove();
            seat.leaving = true;
            seat.leave_yes = false;
            return;
        }
        StepNaming(s, pad);
        return;
    }
    if (seat.leaving) {
        // "Leave?  Yes / No", No first; Left/Right choose, Cross answers, Circle is No (plan 4.4).
        if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT)) {
            SoundMove();
            seat.leave_yes = !seat.leave_yes;
        } else if (pad.Down(PAD_CROSS)) {
            seat.leaving = false;
            std::fprintf(stderr, "lobby: seat %d leave? %s\n", s + 1, seat.leave_yes ? "yes" : "no");
            if (seat.leave_yes) {
                SoundPick();
                Leave(s);
            } else {
                SoundMove();
            }
        } else if (pad.Down(PAD_CIRCLE)) {
            SoundMove();
            seat.leaving = false;
            std::fprintf(stderr, "lobby: seat %d leave? no (circle)\n", s + 1);
        }
        return;
    }

    if (seat.pick >= 0) {
        // Locked: Circle unlocks; the stick and Cross run the model (plan 4.9), nothing else.
        if (pad.Down(PAD_CIRCLE)) {
            Unlock(s);
            return;
        }
#if DC_LOBBY_MODELS
        // The stick (this copy's own controller), else the d-pad. Cross swings only once the Cross that locked was let go.
        // (another local player's seat: its own controller's stick)
        const InputPadState own = g.guest ? g.guest_pad : InputGetPad(s != 0 && seat.local ? seat.pad : g.host_pad);
        float               x = std::abs((int) own.left_x - 128) > 24 ? ((int) own.left_x - 128) / 127.0f : 0.0f;
        float               y = std::abs((int) own.left_y - 128) > 24 ? ((int) own.left_y - 128) / 127.0f : 0.0f;

        if (x == 0.0f && y == 0.0f) {
            x = pad.On(PAD_LEFT) ? -1.0f : pad.On(PAD_RIGHT) ? 1.0f : 0.0f;
            y = pad.On(PAD_UP) ? -1.0f : pad.On(PAD_DOWN) ? 1.0f : 0.0f;
        }
        if (!pad.On(PAD_CROSS)) {
            Armed(s) = true;
        }
        seat.drive_x = std::clamp(x, -1.0f, 1.0f);
        seat.drive_y = std::clamp(y, -1.0f, 1.0f);
        seat.drive_attack = Armed(s) && pad.On(PAD_CROSS);
        lobbymodels::Drive(seat.pick, seat.drive_x, seat.drive_y, seat.drive_attack);
#endif
        return;
    }

    if (pad.Down(PAD_LEFT) || pad.Down(PAD_RIGHT)) {
        const int step = pad.Down(PAD_LEFT) ? -1 : 1;
        const int was = seat.hover;

        seat.hover = NextShown(s, seat.hover, step);
        if (seat.hover != was) {
            SoundMove();
            std::fprintf(stderr, "lobby: seat %d on %s\n", s + 1, kMembers[seat.hover]);
            if (g.guest) {
                Send(kRequest);
            }
        }
    } else if (pad.Down(PAD_CROSS)) {
        Lock(s);
    } else if (pad.Down(PAD_SQUARE) && !g.code_open) {
        // The profile again (Jep: after picking one, there was no way back to it).
        SoundPick();
        seat.naming = true;
        seat.typing = false;
        seat.profile = 0;
        g.renaming = g.guest;
        std::fprintf(stderr, "lobby: seat %d changes its profile\n", s + 1);
    } else if (pad.Down(PAD_CIRCLE)) {
        SoundMove();
        seat.leaving = true;
        seat.leave_yes = false;
        std::fprintf(stderr, "lobby: seat %d asked leave?\n", s + 1);
    }
}
