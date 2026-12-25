// coop_lobby.cpp's part: profiles. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- profiles (plan 4.10: Smash-style, kept by the host in its save folder, netplay-profiles.json) ----
struct Profile {
    std::string                name;
    int                        last = -1; // the member last played
    std::vector<std::uint64_t> ids;       // the identities that used it (a returning player is matched by itself)
};
std::vector<Profile> g_profiles;
COOP_LOCAL(g_profiles, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool                 g_profiles_read = false;
COOP_LOCAL(g_profiles_read, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool                 g_profiles_held = false; // coop-wholefiles: the list is there and could not be opened, so it is not written over
COOP_LOCAL(g_profiles_held, "this copy's lobby screen and its join picks (before the link: each copy's own)");

std::filesystem::path ProfilesPath() {
    return PathsSaveRoot() / "netplay-profiles.json";
}

void ReadProfiles() {
    if (g_profiles_read) {
        return;
    }
    g_profiles_read = true;
    std::ifstream in(ProfilesPath());

    if (std::error_code error; !in) {
        g_profiles_held = std::filesystem::exists(ProfilesPath(), error) || error;
        return;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(in);

        for (const auto &item : root.value("profiles", nlohmann::json::array())) {
            Profile profile;

            profile.name = item.value("name", std::string());
            profile.last = item.value("last", -1);
            for (const auto &id : item.value("ids", nlohmann::json::array())) {
                profile.ids.push_back(std::strtoull(id.get<std::string>().c_str(), nullptr, 16));
            }
            if (!profile.name.empty()) {
                g_profiles.push_back(profile);
            }
        }
    } catch (const std::exception &e) {
        // (what it holds stays beside it: the next write puts the names read so far in its place)
        std::error_code error;
        in.close();
        std::filesystem::copy_file(ProfilesPath(), PathsSaveRoot() / "netplay-profiles.bad.json", std::filesystem::copy_options::overwrite_existing, error);
        std::fprintf(stderr, "lobby: profiles not read (%s), %s\n", e.what(), error ? "no copy kept" : "kept as netplay-profiles.bad.json");
    }
    std::fprintf(stderr, "lobby: %zu profiles\n", g_profiles.size());
}

bool Mutated(const char *what);

void WriteProfiles() {
    if (g_profiles_held) {
        std::fprintf(stderr, "lobby: the profiles could not be read, so they are not written over\n");
        return;
    }
    nlohmann::json root;

    root["profiles"] = nlohmann::json::array();
    for (const Profile &profile : g_profiles) {
        nlohmann::json item;
        char           id[17];

        item["name"] = profile.name;
        item["last"] = profile.last;
        item["ids"] = nlohmann::json::array();
        for (std::uint64_t value : profile.ids) {
            std::snprintf(id, sizeof id, "%016llx", (unsigned long long) value);
            item["ids"].push_back(id);
        }
        root["profiles"].push_back(item);
    }
    const std::string text = root.dump(2) + "\n";

    // coop-wholefiles: written beside it and moved over it, so a crash or a full disk leaves the list as it was: straight over it, it left
    // the list cut short, read as none at the next start. DC_LOBBY_MUTATE=profiles_direct (twin): as before.
    if (Mutated("profiles_direct")) {
        std::ofstream(ProfilesPath(), std::ios::trunc) << text;
    } else if (FilesWrite(ProfilesPath(), text.data(), text.size(), true) != FilesResult::kWritten) {
        std::fprintf(stderr, "lobby: could not write %s\n", PathsDisplay(ProfilesPath()).c_str());
    }
}

// Profile names match whatever their letters' case (the lobby types capitals: JEP is Jep's profile, never a second one).
bool SameName(const std::string &a, const std::string &b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::toupper((unsigned char) x) == std::toupper((unsigned char) y); });
}

Profile *ProfileNamed(const std::string &name) {
    for (Profile &profile : g_profiles) {
        if (SameName(profile.name, name)) {
            return &profile;
        }
    }
    return nullptr;
}

Profile *ProfileOf(std::uint64_t identity) {
    for (Profile &profile : g_profiles) {
        if (std::find(profile.ids.begin(), profile.ids.end(), identity) != profile.ids.end()) {
            return &profile;
        }
    }
    return nullptr;
}

// Per seat, the host's bookkeeping of a guest: when it was last heard, the member it wants, the last refusal.
struct Remote {
    std::chrono::steady_clock::time_point heard{};
    int                                   want = -1;
    int                                   refused = -1;
    int                                   refuse_seq = 0;
    std::uint16_t                         echo = 0;
    bool                                  name_refused = false;
};
Remote g_remote[kSeats];
COOP_LOCAL(g_remote, "this copy's lobby screen and its join picks (before the link: each copy's own)");

// coop-joinlobby: the joiner's link Hellos wait for its card (its pick accepted by the host's game, or the host's lobby
// started: JoinHoldsHello); and the host's pick for the joiner at its link (LateJoin), carried by the catch-up's last blob
// (JoinPickTake) and given on both copies at the lockstep.
bool        g_join_go = false;
COOP_LOCAL(g_join_go, "this copy's lobby screen and its join picks (before the link: each copy's own)");
std::string g_taken_seat_name;          // coop-playnames: this copy's seat's name in the host's table, the seat taken with no card (OwnName)
COOP_LOCAL(g_taken_seat_name, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool        g_join_carded = false;      // coop-reds1109: this join went on from its card (the host took its seat)
COOP_LOCAL(g_join_carded, "this copy's lobby screen and its join picks (before the link: each copy's own)");
bool        g_join_pick_set = false;
COOP_LOCAL(g_join_pick_set, "this copy's lobby screen and its join picks (before the link: each copy's own)");
int         g_join_pick_member = -1;
COOP_LOCAL(g_join_pick_member, "this copy's lobby screen and its join picks (before the link: each copy's own)");
std::string g_join_pick_name;
COOP_LOCAL(g_join_pick_name, "this copy's lobby screen and its join picks (before the link: each copy's own)");

constexpr std::chrono::milliseconds kSendEvery{250};
constexpr std::chrono::seconds      kSilence{10};

void Send(Kind kind);

bool Mutated(const char *what) {
    COOP_TEST_MUTATED("DC_LOBBY_MUTATE", what, kMutateWhole);
}

// coop-pt3models test hook (DC_LOBBY_TEST_GHOST=N): the models drawn until the lobby's Nth frame, none after; after the frames N-1 (the
// last with them), N (the first without) and N+20 (settled) the frame shown is read back and, over seat 1's well, what of the models'
// change (N-1 against N+20, on the pixels it moved by over 48 of 255) is still on screen a frame after they went: "lobby: test: ghost G of
// the models a frame after they went (P pixels)". The feedback over the lobby left 35/128 of them (0.27); under it, none.
struct GhostTest {
    int                  frame = 0; // (the lobby's frames drawn running)
    gfx::LogicalRect     well{};
    std::vector<uint8_t> shown, gone;
};
GhostTest g_ghost;
COOP_LOCAL(g_ghost, "a test hook's frames read back (presentation)");

// coop-pt6roulette test hook (DC_LOBBY_TEST_BETWEEN=A:B): the lobby's frames A to B as an interpolating window shows them between
// ticks. After each, the frame (the tick's own image) is read back, and the display frame half way from the tick before to it
// (DC_SCREENSHOT_ALPHA's); over each seat's well, the pixels of the half-way frame off both ticks' (no pixel of either tick within 6
// (of 640) of it within 48 in every channel: a pan moves a model a few pixels, it does not bring one) are counted: "lobby: test: between frame F seat S: P pixels off both ticks". A member through another's camera
// (the renderer's cameras paired by index across a reordered tick) lays a whole model where neither tick had one.
struct BetweenTest {
    int                  from = -1, to = -1;
    gfx::LogicalRect     well[kSeats]{};
    bool                 drawn[kSeats] = {};
    std::vector<uint8_t> last; // (the tick before's image)
};
BetweenTest g_between;
COOP_LOCAL(g_between, "a test hook's frames read back (presentation)");

// coop-lobbycards2 test hook (DC_LOBBY_TEST_WELLS=1; Jep 12-03: "the title menu rows showed over Goro's card" in the card sheets, drawn
// in the demo's wells on the title menu): each frame the lobby is up, the title menu's rows drawn that frame under it, each as its hit
// box (title_menu.cpp's: x 193, 256 wide, from 6 above its capitals to the next row's), against the six card wells, said once a change:
// "lobby: test: title rows under the lobby: N, over a card well: M (...)". The Multi-player submenu's rows as TitleMpDraw draws them
// (TitleRowDrawn); the title's own rows where its TitleDraw draws them (title::menu::Draw: a menu step, its submenu not open).
std::vector<int> g_title_rows;
COOP_LOCAL(g_title_rows, "a test hook's frames read back (presentation)");

bool g_demo_wells = false; // (the card sheets' wells drawn: coop-lobbycards3)
COOP_LOCAL(g_demo_wells, "a test hook's frames read back (presentation)");
std::vector<dc::ui::Rect> g_title_hand; // (the title's hand drawn this frame: coop-lobbycards3)
COOP_LOCAL(g_title_hand, "a test hook's frames read back (presentation)");

void WellsSaid(bool demo = false) {
    static const bool on = TestEnvOn("DC_LOBBY_TEST_WELLS");
    COOP_LOCAL_FN(log) static std::string said;
    if (!on) {
        g_title_rows.clear();
        g_title_hand.clear();
        return;
    }
    if (const int step = CProcess.no; !demo && (step == TITLE_STEP_RETURN_FADE_IN || step == TITLE_STEP_MENU || step == TITLE_STEP_MENU_BLINK ||
                                       step == TITLE_STEP_MENU_FADE_OUT) && !TitleMpOpen()) {
        for (int row = 0; row < dc::title::menu::RowCount(); row++) {
            g_title_rows.push_back(row);
        }
    }
    std::vector<dc::ui::Rect> rows;
    for (const int row : g_title_rows) {
        const int top = dc::title::menu::TextTop(row);
        rows.emplace_back(193, top - 6, 256, dc::title::menu::TextTop(row + 1) - top);
    }
    rows.insert(rows.end(), g_title_hand.begin(), g_title_hand.end()); // (coop-lobbycards3: the hand, a 32 square, among them)
    std::string wells, over;
    int         n_over = 0;
    char        part[96];
    for (int s = 0; s < kSeats; s++) {
        const dc::ui::Rect well(kLeft + s * kPitch + kWellInset, kBoardY + kWellTop, kColumn - 2 * kWellInset, kWellH);
        std::snprintf(part, sizeof part, "%s%d,%d %dx%d", s > 0 ? "; " : "", well.x, well.y, well.w, well.h);
        wells += part;
        for (const dc::ui::Rect &row : rows) {
            if (row.x < well.x + well.w && well.x < row.x + row.w && row.y < well.y + well.h && well.y < row.y + row.h) {
                std::snprintf(part, sizeof part, "%srow %d,%d %dx%d over well %d", n_over > 0 ? "; " : "", row.x, row.y, row.w, row.h, s + 1);
                over += part;
                n_over++;
            }
        }
    }
    const std::string line = std::string(demo ? "title rows over the card sheets' wells: " : "title rows under the lobby: ") + std::to_string(g_title_rows.size()) +
                             (demo ? ", hands " + std::to_string(g_title_hand.size()) : std::string()) + ", over a card well: " + std::to_string(n_over) +
                             (over.empty() ? "" : " (" + over + ")") + "; wells " + wells;
    if (line != said) {
        said = line;
        std::fprintf(stderr, "lobby: test: %s\n", line.c_str());
    }
    g_title_rows.clear();
    g_title_hand.clear();
}

int GhostAt() {
    static const int at = TestEnvInt("DC_LOBBY_TEST_GHOST", -1);
    return at;
}

bool GhostHides() {
    return GhostAt() >= 0 && g_ghost.frame >= GhostAt();
}

// coop-sixseats (step 3, Y1): the seats the link takes (coop-wave7: six; a test's DC_NETPLAY_TEST_PLAYERS fewer: NetplayLinkPlayers). DC_LOBBY_MUTATE=seats_two
// (twin): two, as before.
struct State;
bool GuestLocalsOn();
int  GuestLocalOfSeat(int s);

int LinkSeats() {
    return std::min(kSeats, Mutated("seats_two") ? kLinkPlayers : NetplayLinkPlayers());
}

// coop-sixseats: a guest's seat s is the star's peer s - 1 (its player s + 1, the joiners by player - 2): seat 2's is peer 0, the link's
// own. The host learns a guest's address as its seat's peer and sends its table there, so a third guest never takes over seat 2's peer.
// DC_LOBBY_MUTATE=seats_one_peer (twin): every guest at peer 0, as before.
// coop-sixregroup: that peer is where the link has the seat's player now (NetplaySeatPeer). DC_LOBBY_MUTATE=seat_peer_fixed (twin): seat s at
// peer s - 1 for good, as before.
int SeatPeer(int s) {
    if (s < 1 || Mutated("seats_one_peer")) {
        return 0;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (p.slot() == s && !Mutated("seat_peer_fixed")) {
            return NetplaySeatPeer(p);
        }
    }
    return s - 1;
}

void AimSeat(int s) {
    if (SeatPeer(s) == 0) {
        NetSocketAnswerHello();
    } else if (NetSocketSenderPeer() != SeatPeer(s)) {
        NetSocketTakeSenderAs(SeatPeer(s));
    }
}

int Present() {
    int n = 0;

    for (const Seat &seat : g.seats) {
        n += seat.present ? 1 : 0;
    }
    return n;
}

// Members on offer: the save's party, and the next members in story order until there are as many as players (Jep, 20:45Z:
// N players always have N members; a party of one still lends Xiao, as the game's stand-in rule does).
// coop-debugunlock: while the session's debug mode is on, all six (CoopPartyOpen: those not joined are lent, never saved).
int Usable() {
    if (CoopDebugLoans()) {
        return kSeats;
    }
    // coop-pickfix (main 850f1fc2's red test_starjoin pick test): a player in seat N means N players, so N members can play, whatever the
    // story's party (a third player in a Toan + Xiao story takes Goro); Present() alone missed a seat below it left open.
    int top = 0;

    for (int s = 0; s < kSeats; s++) {
        top = g.seats[s].present ? s + 1 : top;
    }
    return std::clamp(std::max({g.party, 2, Present(), top}), 1, kSeats);
}

bool IsUsable(int member) {
    return member >= 0 && member < Usable();
}

// Every member's model, those not yet in the story too (Jep, 2026-10-31: all six on screen, those as silhouettes; the
// cards set each one's silhouette as they first draw, CardShade).
void OpenModels() {
#if DC_LOBBY_MODELS
    int members[kSeats];
    for (int m = 0; m < kSeats; m++) {
        members[m] = m;
        g.card_state[m] = -1;
    }
    lobbymodels::Open(members, kSeats);
#endif
}

// The seat that locked member, -1 none.
int LockedBy(int member) {
    for (int s = 0; s < kSeats; s++) {
        if (g.seats[s].present && g.seats[s].pick == member) {
            return s;
        }
    }
    return -1;
}

bool Free(int member, int for_seat) {
    const int by = LockedBy(member);

    // DC_LOBBY_MUTATE=pick_shared (l-lobby-two-lock's twin): a face locked by one seat may be locked by another too.
    return IsUsable(member) && (by < 0 || by == for_seat || Mutated("pick_shared"));
}

bool EveryoneLocked() {
    if (Mutated("start_unlocked")) {
        return true;
    }
    for (const Seat &seat : g.seats) {
        if (seat.present && seat.pick < 0) {
            return false;
        }
    }
    return Present() > 0;
}

std::string SeatName(int s) {
    return g.seats[s].name.empty() ? "Player " + std::to_string(s + 1) : g.seats[s].name;
}

void Note(const std::string &text) {
    if (g.playing) {
        return; // (coop-joinlobby: the host's game draws no lobby: its player sees nothing of a joiner's card)
    }
    g.note = text;
    g.note_frames = 180;
}

void SoundMove() {
    TiPlayVolSE(MIDI_PORT_UNK_D, 122, 24, 1.0f);
}

void SoundPick() {
    TiPlayVolSE(MIDI_PORT_SE_DEFAULT, 38, 20, 1.0f);
}

void SoundRefuse() {
    TiPlayVolSE(MIDI_PORT_UNK_D, 122, 25, 1.0f);
}

// The first member at or after from (in step's direction) the seat may take; from itself if none.
int NextFree(int s, int from, int step) {
    const int usable = Usable();

    for (int i = 0; i < usable; i++) {
        const int member = ((from + step * i) % usable + usable) % usable;

        if (Free(member, s)) {
            return member;
        }
    }
    return from;
}

// The member Left / Right shows next in seat s's own slot (Jep, 2026-11-01: each player's own slot, Left/Right changes who
// is in it): every member in turn, those another seat has locked (darkened) and those not yet in the story (silhouettes)
// too, so the slot shows why one is not on offer; Cross refuses those (Lock).
int NextShown(int s, int from, int step) {
    return ((from + step) % kSeats + kSeats) % kSeats;
}

// A new seat's first member: the first free one no other seat's slot shows (two players never start on one face), else
// the first free one.
int FirstShown(int s) {
    for (int member = 0; member < Usable(); member++) {
        bool shown = false;

        for (int other = 0; other < kSeats; other++) {
            shown = shown || (other != s && g.seats[other].present && (g.seats[other].pick == member || g.seats[other].hover == member));
        }
        if (!shown && Free(member, s)) {
            return member;
        }
    }
    return NextFree(s, 0, 1);
}

bool NameInUse(const std::string &name, int except) {
    for (int s = 0; s < kSeats; s++) {
        if (s != except && g.seats[s].present && !g.seats[s].naming && SameName(g.seats[s].name, name)) {
            return true;
        }
    }
    return false;
}

// The host: seat s takes profile name (made if new), remembered for its identity.
bool Name(int s, const std::string &name) {
    Seat &seat = g.seats[s];

    if (name.empty() || NameInUse(name, s)) {
        std::fprintf(stderr, "lobby: seat %d profile %s refused (in use)\n", s + 1, name.c_str());
        return false;
    }
    Profile *profile = ProfileNamed(name);

    if (profile == nullptr) {
        g_profiles.push_back(Profile{name});
        profile = &g_profiles.back();
        std::fprintf(stderr, "lobby: profile %s made\n", name.c_str());
    }
    if (seat.identity != 0 && std::find(profile->ids.begin(), profile->ids.end(), seat.identity) == profile->ids.end()) {
        for (Profile &other : g_profiles) {
            other.ids.erase(std::remove(other.ids.begin(), other.ids.end(), seat.identity), other.ids.end());
        }
        profile->ids.push_back(seat.identity);
    }
    seat.name = profile->name; // (the profile's own spelling)
    seat.naming = false;
    WriteProfiles();
    std::fprintf(stderr, "lobby: seat %d is %s\n", s + 1, name.c_str());
    return true;
}

// The profiles a seat may pick: the host's, less those another present seat uses.
std::vector<std::string> FreeProfiles(int s) {
    std::vector<std::string> out;

    for (const Profile &profile : g_profiles) {
        if (!NameInUse(profile.name, s)) {
            out.push_back(profile.name);
        }
    }
    return out;
}

// coop-playseatfree (Jep's 11-23 playtest: seats 4-6 stayed "online - Locked in" after their copies were refused or stopped): the host's
// game frees the seat of a player its link calls gone, and keeps what the seat held under its owner's identity: while nobody else takes
// the seat, the owner's copy saying Hello again takes it back as it was (no card), as before (SeatGone, HostReceive).
Seat g_gone_seats[kSeats];
COOP_LOCAL(g_gone_seats, "this copy's lobby screen and its join picks (before the link: each copy's own)");

// coop-strangerseat: whose the character kept for each seat's player is (coop::Member, by player number, every copy's: a drop keeps it for their
// return). The seat may pass to somebody else meanwhile, who read it as their own: they locked Goro on their card and played the dropped
// player's Xiao. Noted at the lobby's Start and at each late join (the host's), by the copy's id or the profile's name: a friend on another PC is the same one, as for
// their bag. A stranger is `next` till their own character is given (SeatMemberGiven), so a join of theirs that fails leaves the note as it was.
struct SeatPerson {
    std::uint64_t identity = 0;
    std::string   name;
    bool          noted = false;
};
SeatPerson g_kept_for[kSeats];  // (nobody noted: the seat's own, as before)
SeatPerson g_kept_next[kSeats];
COOP_LOCAL(g_kept_for, "the host's lobby: whose character each seat's player's kept one is");
COOP_LOCAL(g_kept_next, "the host's lobby: a joiner in another's seat, their own character not given yet");

bool KeptFor(int s, std::uint64_t identity, const std::string &name) {
    const SeatPerson &kept = g_kept_for[s];

    return !kept.noted || (identity != 0 && kept.identity == identity) || (!name.empty() && kept.name == name);
}

// The character of this person in seat s as the members' own record has it: -1 none, or where it is still that of somebody who sat there before.
// DC_LOBBY_MUTATE=stranger_kept_member (twin): the seat's, whoever sits there, as before.
int KeptMemberOf(int s, std::uint64_t identity, const std::string &name) {
    return KeptFor(s, identity, name) || Mutated("stranger_kept_member") ? coop::Member(s) : -1;
}

void TakeSeat(int s, bool local, std::uint64_t identity = 0) {
    Seat &seat = g.seats[s];

    g_gone_seats[s] = Seat{}; // (coop-playseatfree: taken by another: no longer its old owner's to take back)
    seat = Seat{};
    seat.present = true;
    seat.local = local;
    seat.identity = identity;
    seat.hover = FirstShown(s);
    // The seat is lit by its player's Start (Jep, 2026-10-31); the host's own already pressed through the title.
    seat.active = local && s == 0;
    // A returning player is matched to its profile by itself; else its card asks (plan 4.10). DC_LOBBY_TEST_NAME=name: the
    // host's own seat takes that profile without the ask (a later test's).
    ReadProfiles();
    const Profile *known = identity != 0 ? ProfileOf(identity) : nullptr;
    const char    *test_name = s == 0 ? TestEnv("DC_LOBBY_TEST_NAME") : nullptr;

    seat.naming = true;
    if (known != nullptr && !NameInUse(known->name, s)) {
        Name(s, known->name);
        if (known->last >= 0 && Free(known->last, s)) {
            seat.hover = known->last;
        }
    } else if (test_name != nullptr) {
        Name(s, test_name);
    }
    std::fprintf(stderr, "lobby: seat %d taken (%s, on %s)\n", s + 1, seat.naming ? "asking its profile" : SeatName(s).c_str(), local ? "this PC" : "the link");
}

// A player on this PC takes seat s with its controller: lit at once (its Start took the seat), the screen question first,
// then its profile on its card. Its identity is this copy's and the seat's (one per seat on this PC, never 0): its window
// joins the game with it later, and its profile keeps it (a returning player on that seat picks its profile again).
// coop-splitfirst (Jep 11-23, the v0.3 playtest: his third controller's straight Cross took Multiwindow, its own window behind his
// fullscreen split): a local seat's card, the host's and a joining PC's, in the lobby and in play, opens with its hand on Split Screen
// (players on one PC share its one screen); Up/Down still change it. DC_LOBBY_MUTATE=card_multi_first (twin): on Multiwindow, as before.
bool CardMultiFirst() {
    return Mutated("card_multi_first");
}

// coop-v03pt2-g13 (Jep 11-30: "do not do a 6 player in one window screen, if they want to do 5 people on one device, they need to also use
// multiwindow"): one PC's split window holds at most kSplitMaxViews (4) panes: player 1's (or a joining PC's own player's) and three Split
// seats. A seat's card past that offers Multiwindow alone: its hand on it, Split Screen drawn dim and refused. Before, a fifth Split seat
// was taken and lost at the start (no pane, no window). Counted on this PC: the host's own seats, or a joining PC's own locals; in play
// the panes the window has already. DC_LOBBY_MUTATE=split_past_four (twin): Split Screen offered on every card, as before.
bool PlayingShown();

bool SplitRoomFor(int s) {
    if (Mutated("split_past_four")) {
        return true;
    }
    int panes = 1;
    if (g.guest) {
        if (std::none_of(std::begin(g.locals), std::end(g.locals), [s](const auto &l) { return l.seat == s; })) {
            return true; // (another PC's seat: its own window's count)
        }
        for (const auto &l : g.locals) {
            panes += l.pad >= 0 && l.seat >= 0 && l.seat != s && !l.screen_ask && !l.screen_multi ? 1 : 0;
        }
    } else {
        if (s < 0 || s >= kSeats || !g.seats[s].local) {
            return true;
        }
        for (int o = 1; o < kSeats; o++) {
            const Seat &seat = g.seats[o];
            panes += o != s && seat.present && seat.local && !seat.screen_ask && !seat.screen_multi && seat.pad >= 0 ? 1 : 0;
        }
    }
    if (PlayingShown()) {
        int players[kSplitMaxViews] = {};
        panes = std::max(panes, SplitPanePlayers(players)); // (view 0's among them)
    }
    return panes < kSplitMaxViews;
}

// The card's hand goes to Multiwindow when the window has no pane left (said once a card).
void SplitRoomCheck(int s, bool &multi) {
    if (!multi && !SplitRoomFor(s)) {
        multi = true;
        std::fprintf(stderr, "lobby: seat %d's card: the split window has %d panes: Multiwindow only\n", s + 1, kSplitMaxViews);
    }
}

// coop-v03pt2-g13 (Jep 11-30: "make sure a start button after a multi window doesnt open the controller for both windows. Maybe whichever
// window is active"): one copy on a PC takes its new controllers' seats (the host's own copy, or a joining PC's: a Multiwindow seat's copy
// never does, GuestLocalsOn), and only while its window has the focus: its own window, or its split screen's (the owner's, SplitWindowFocused).
// A Start pressed while another of the PC's game windows is in front (another seat's Multiwindow window) takes no seat; with another program in
// front, the PC's main window takes it (coop-pt3-focusstart). A headless test copy has no desktop: always. DC_LOBBY_TEST_FOCUS=other (tests):
// another game window in front (other_in_play: in play only); none: another program in front. DC_LOBBY_MUTATE=start_any_window (twin): any focus.
bool PlayingShown();

// coop-v03pt2-g13d: this copy's own player's controller is its window's (the host's, or a Multiwindow window's handed one): claimed once seen.
void ClaimOwnPad(int pad) {
    COOP_LOCAL_FN(own) static int claimed = -1;
    if (pad >= 0 && pad != claimed && SplitPadClaim(pad)) {
        claimed = pad;
    }
}

// coop-pt3-focusstart: no game window of this PC in front (another program is), and this copy's is the PC's main window: it takes the Start.
bool MainTakesStart(int pad) {
    if (Mutated("start_front_only") || !SplitMainTakesStart()) {
        return false;
    }
    std::fprintf(stderr, "lobby: controller %d's Start: no game window of this PC in front: the main window seats it\n", pad + 1);
    return true;
}

bool StartTakesSeatHere(int pad) {
    if (Mutated("start_any_window")) {
        return true;
    }
    bool focused = true;
    // (DC_LOBBY_TEST_FOCUS=pads:N,M (coop-v03pt2-g13d): this window is in front for those controllers' Starts alone, as a player turns to
    // the window they play on)
    if (const char *test = TestEnv("DC_LOBBY_TEST_FOCUS"); test != nullptr && std::strncmp(test, "pads:", 5) == 0) {
        focused = false;
        for (const char *at = test + 5; *at != '\0'; at = std::strchr(at, ',') != nullptr ? std::strchr(at, ',') + 1 : at + std::strlen(at)) {
            focused = focused || std::atoi(at) == pad + 1;
        }
    } else if (test != nullptr && std::strcmp(test, "none") == 0) {
        focused = MainTakesStart(pad); // (coop-pt3-focusstart: no game window of the PC in front)
    } else if (test != nullptr) {
        focused = std::strcmp(test, "other") != 0 && !(std::strcmp(test, "other_in_play") == 0 && PlayingShown());
    } else if (SplitCopyHeadless()) {
        focused = true;
    } else {
        // coop-pt3-focusstart (Jep's playtest 3 #7, 12-01: "the other 2 controllers beside P1 aren't being accepted", a console in front):
        // the rule is among the PC's own game windows: this one in front, or none of them in front (another program: controllers play in
        // the background) and this is the PC's main window (player 1's). DC_LOBBY_MUTATE=start_front_only (twin): this window in front only.
        focused = SplitWindowInFront() || MainTakesStart(pad);
    }
    if (!focused) {
        std::fprintf(stderr, "lobby: controller %d's Start: another window has the focus: no seat in this one\n", pad + 1);
        return false;
    }
    // coop-v03pt2-g13d: one controller, one seat, across the PC's windows (each a lobby of its own): a controller another window seated is
    // that window's (the PC's claims, SplitPadClaim)
    if (!SplitPadClaim(pad)) {
        std::fprintf(stderr, "lobby: controller %d's Start: another window of this PC has it: no seat in this one\n", pad + 1);
        return false;
    }
    return true;
}

void TakeLocalSeat(int s, int pad) {
    TakeSeat(s, true);

    Seat &seat = g.seats[s];

    seat.identity = (Identity() ^ (0x9E3779B97F4A7C15ull * (std::uint64_t) (s + 1))) | 1;
    seat.pad = pad;
    seat.active = true;
    seat.screen_ask = true;
    seat.screen_multi = CardMultiFirst();
    SplitRoomCheck(s, seat.screen_multi);
}

// One seat's controller this frame (Jep's playtest, 2026-10-31: P2's presses reached P1's hand and P1's Leave?): the host's
// own seat takes its own controller alone (LAN pack 7, 2026-11-01: the game's pad was P2's controller, so masking her
// presses out of it left P1 none); each other local controller drives its own seat; a guest copy's seat its own controller
// (StepGuestPad).
struct Pad {
    std::uint16_t down = 0;
    std::uint16_t on = 0;

    bool Down(int mask) const {
        return (down & mask) != 0;
    }
    bool On(int mask) const {
        return (on & mask) != 0;
    }
};

Pad OwnPad() {
    Pad pad;

    // The host's seat: its own controller as StepLocalPads read it this frame, never the game's pad (on the title that is the
    // first controller, or the one client's controller last pressed: P2's in Jep's LAN pack 7 playtest).
    if (!g.guest) {
        // (DC_LOBBY_TEST_OWN_PAD_OFF=1: a test's own controller presses only, DC_LOBBY_TEST_PRESS pad-*: the title's script's Crosses
        // keep coming into the lobby)
        static const bool own_off = TestEnvIs("DC_LOBBY_TEST_OWN_PAD_OFF", "1");
        pad.down = (own_off ? 0 : g.host_down) | g.test_down;
        pad.on = (own_off ? 0 : g.host_on) | g.test_down;
        g.test_down = 0;
        return pad;
    }
    // A guest's seat (coop-lobbyleave, LAN pack 8, 2026-11-04: the friend's Start never lit his seat): its own controller's
    // presses as StepGuestPad read them. The game's pad cannot give them: GamePad.Down and On answer 0 or 1, not the buttons,
    // and Down is 0 for any mask with L3 or R3 in it, so Down(0xFFFF) read nothing at all; the tests lit a guest's seat by
    // DC_LOBBY_TEST_PRESS, past the pad.
    if (g.guest) {
        pad.down = g.guest_down;
        pad.on = g.guest_on;
        return pad;
    }
    pad.down = (std::uint16_t) GamePad.Down(0xFFFF);
    pad.on = (std::uint16_t) GamePad.On(0xFFFF);
    return pad;
}
