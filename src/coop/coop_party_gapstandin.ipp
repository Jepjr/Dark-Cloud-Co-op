// coop_party.cpp's part: the gap stand-in, walls and walk-ins. Included by coop_party.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

namespace coop {

// coop-six wave 2c: the body in scope's (CurSlot) model and weapon blocks: the partner body's (slot 1) 0x34 and 0x35 as before,
// every other slot's two of 150 to 159 (texture.hpp kTextureBlockCount), so bodies on one floor never empty each other's pictures.
constexpr int kBodyBlocks = 150; // (after main's 140-149: the ponds' fish and the in-game lobby's models)

int BodyBlockPair() {
    const int slot = CurSlot();

    return kBodyBlocks + 2 * (slot == 0 ? 0 : slot - 1);
}

int PartnerTextureBlock() {
    static const int block = Mutated("oldblock") ? 0x40 : 0x34;
    return CurSlot() == 1 ? block : BodyBlockPair(); // (each slot its own blocks: slot 1's the game's fixed 0x34/0x35, a resource by slot)
}

int PartnerWeaponBlock() {
    static const int block = Mutated("oldblock") ? 0x41 : 0x35;
    return CurSlot() == 1 ? block : BodyBlockPair() + 1; // (as above)
}

bool Mutated(const char *feature) {
    COOP_TEST_MUTATED("DC_COOP_MUTATE", feature, kMutateListPlus);
}

} // namespace coop

namespace coop {

// Session reset (CoopResetForSession, at a resync): the partner as at the start of a session, so both
// copies, which restart from the host's save, pick and load it alike on the next tick. Its buffers
// are kept; everything it was doing is forgotten: no member loaded (the next CoopStep loads it again,
// beside the player), no pick (choice -1), nobody lying down or getting up, each stand-in's life full,
// no swing, shot, chest opening or swap button held. The wheel closes with WheelResetForSession.
void PartyResetForSession(int slot_alone) {
    // coop-r3-resets (Jep 11-28, same rules): every body player's record, players 2-6, as a session starts (it reset player 2's alone: a
    // player 3 down as a session ended kept its down, its members' downs and its own record into the next, where its body's load took
    // them back up). Each keeps its own heap objects. DC_COOP_MUTATE=reset_two_only (twin): player 2's alone, as before.
    // (wr-rawarena, same rules: player 1's record too, players 1-6: on a copy where player 1 is a body (another's game: he plays there
    // as players 2-6 do here) its record went through a resync as it was, OUT OF SYNC at every compare. DC_COOP_MUTATE=sum_blocks_kept
    // (twin): from player 2, as before.)
    for (int player = Mutated("sum_blocks_kept") ? 2 : 1; player <= kMaxPlayers; player++) {
        if (player >= 3 && Mutated("reset_two_only")) {
            break;
        }
        if (slot_alone >= 0 && PlayerSlot(player) != slot_alone) {
            continue; // (coop-rejoin: one gone player's alone, PlayerForget)
        }
        // coop-p2rot90: the game's player of this copy (a player 2-6 apart, or a group's leader) has no body record in play: its body is in
        // the globals, and a read of its record in its own scope is the scope lint's "resident's body" (an assertion in the rows; Jep's
        // playtest 4's log, 9 lines at P2's reset apart). Its record was never reset here (the read went to the lint's zeroed stand-in):
        // its own record (the pick kept) still is, by number. Same result, no read. DC_COOP_MUTATE=reset_reads_resident (twin): read, as before.
        if (player == ResidentPlayer() && !Mutated("reset_reads_resident")) {
            const int choice = g_own[PlayerSlot(player)].choice;

            // (wr-rawarena: its record made fresh too, as every other player's, its heap objects kept: a copy whose game player had a
            // record from before (the host's player 1) kept it through a resync while the others made theirs fresh: OUT OF SYNC at
            // every compare. By the array, not its scope's read. DC_COOP_MUTATE=sum_blocks_kept (twin): kept, as before.)
            if (!Mutated("sum_blocks_kept")) {
                Partner &record = g_bodies[PlayerSlot(player)];
                Partner  fresh;

                fresh.chara = record.chara, fresh.tex_anime = record.tex_anime, fresh.pack = record.pack, fresh.model = record.model;
                fresh.weapon = record.weapon, fresh.hand = record.hand, fresh.ex_pack = record.ex_pack, fresh.ex_model = record.ex_model;
                record = fresh;
            }

            g_own[PlayerSlot(player)] = PlayerOwn{};
            g_own[PlayerSlot(player)].choice = choice;
            continue;
        }
        BodyScope body(PlayerSlot(player));
        Partner   fresh;

        fresh.chara = CurBody().chara;
        fresh.tex_anime = CurBody().tex_anime;
        fresh.pack = CurBody().pack;
        fresh.model = CurBody().model;
        fresh.weapon = CurBody().weapon;
        fresh.hand = CurBody().hand; // coop-p2eyehand (loaded again with the body)
        fresh.ex_pack = CurBody().ex_pack;
        fresh.ex_model = CurBody().ex_model;
        CurBody() = fresh;

        PlayerOwn &own = CurOwn(); // (R3 S1: the pick is kept, the rest of the player's own record as a session starts)
        const int  choice = own.choice;

        own = PlayerOwn{};
        own.choice = choice;
    }
    if (slot_alone >= 0) {
        return;
    }
    SetPick(1, -1, MemberWhy::kNet); // coop-memberowner: no pick, through the members' writer (the host's follows with its state)
    std::printf("coop: party reset for the session\n");
}

} // namespace coop

// Pad 2's pick beside the save slot (saves/<N>/coop-party.dat): written with the save, read as it
// loads, removed with it. The pick comes back only if that member has joined and is not the player's;
// a slot without the file starts with no pick (Xiao, or the next member, as on a new game).
// save6 (Jep 11-12: a save made now holds 6 players, so it never has to change shape later): the file is the 8 bytes it
// always was (magic CPP1, pad 2's pick: v0.1.0/v0.1.1 read only those 8, FilesRead stopping at their buffer) and, after
// them, a section: magic CPPN, the layout version (3), a count, then one byte per player from 3 on (their pick, 0xFF none).
// Players 3 to 6 have no pick of their own yet (nobody plays them): the bytes are kept as read and written back, so a
// later release that fills them loses nothing through this one. A file of 8 bytes is an older release's.
namespace {

constexpr std::uint32_t kPartyMagic = 0x31505043; // "CPP1"
constexpr std::uint32_t kPartyMoreMagic = 0x4E505043; // "CPPN" (save6)
constexpr std::uint32_t kPartyLayout = 3;            // save6: coop-p2.dat's layout version, the same number
const char *const       kPartyFile = "coop-party.dat";
int                     g_more_picks[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // players 3 up (index p: player p+1); -1 none
COOP_LOCAL(g_more_picks, "this copy's slot file's picks for players 3-6 (coop-party.dat), put into the members at its load");

} // namespace

bool CoopPartyFileWrite(const std::filesystem::path &save_directory) {
    unsigned char bytes[8 + 12 + coop::kMaxPlayers] = {};
    std::size_t   size = 0;
    const auto    put = [&](std::uint32_t v) {
        std::memcpy(bytes + size, &v, sizeof v);
        size += sizeof v;
    };

    put(kPartyMagic);
    const int two = coop::g_own[coop::PlayerSlot(2)].choice; // (R3 lane D, Jep 11-28: player 2's pick first, players 3-6's below)

    put((std::uint32_t) (two >= 0 ? two : 0xFF));
    put(kPartyMoreMagic);
    put(kPartyLayout);
    put((std::uint32_t) (coop::kMaxPlayers - 2));
    for (const coop::PlayerNum player : coop::PlayersAfter(coop::FirstJoinerSeat())) { // (players 3-6: the file's picks after player 2's)
        const int p = player.slot();

        bytes[size++] = (unsigned char) (g_more_picks[p] >= 0 ? g_more_picks[p] : 0xFF);
    }
    if (FilesWrite(save_directory / kPartyFile, bytes, size, true) != FilesResult::kWritten) {
        std::fprintf(stderr, "coop: could not write %s\n", PathsDisplay(save_directory / kPartyFile).c_str());
        return false;
    }
    return true;
}

int CoopPartyFileRead(const std::filesystem::path &save_directory, int picks[coop::kMaxPlayers]) {
    unsigned char bytes[256] = {};
    std::size_t   size = FilesRead(save_directory / kPartyFile, bytes, sizeof bytes);
    std::uint32_t word[5] = {};

    for (int p = 0; p < coop::kMaxPlayers; p++) {
        picks[p] = -1;
    }
    if (size < 8) {
        return size == 0 ? -1 : 0;
    }
    std::memcpy(word, bytes, std::min<std::size_t>(size, sizeof word));
    if (word[0] != kPartyMagic) {
        return 0;
    }
    picks[1] = word[1] <= 5 ? (int) word[1] : -1;
    if (size < 20 || word[2] != kPartyMoreMagic || word[3] < 3) {
        return 2; // (an older release's file: pad 2's pick alone)
    }
    for (std::uint32_t i = 0; i < word[4] && 20 + i < size && 2 + i < (std::uint32_t) coop::kMaxPlayers; i++) {
        picks[2 + i] = bytes[20 + i] <= 5 ? bytes[20 + i] : -1;
    }
    return (int) word[3];
}

bool CoopPartySave(const std::filesystem::path &save_directory) {
    // The host writes it; a joiner's copy (players 2-6, coop-six5 F0b: was player 2's alone) writes none of its own.
    // DC_COOP_MUTATE=save_p2_only (twin): player 2's copy alone writes none, as before coop-six5.
    const bool joiner = coop::Mutated("save_p2_only") ? coop::LinkPlayer() == coop::PlayerNum{2} : coop::ThisCopyJoins();

    if (!coop::Enabled() || joiner) {
        return true;
    }
    coop::CoopSlotKeepOldLayout(save_directory); // save6: an older release's files kept once before the first write

    if (!CoopPartyFileWrite(save_directory)) {
        return false;
    }

    std::printf("coop: pad 2's pick %d saved beside the slot\n", coop::g_own[coop::PlayerSlot(2)].choice);
    return true;
}

void CoopPartyLoad(const std::filesystem::path &save_directory) {
    int picks[coop::kMaxPlayers];
    const int layout = CoopPartyFileRead(save_directory, picks);

    coop::SetPick(1, -1, coop::MemberWhy::kLoad);
    if (SaveData != nullptr) {
        coop::DebugLoansReset("slot load", SaveData->GetDngStatus()->cur_chara, SaveData->GetDngStatus()); // coop-debugunlock
        coop::MemberSeed(SaveData->GetDngStatus()->cur_chara); // (the save's player, until the lobby's pick)
    }
    for (const coop::PlayerNum player : coop::PlayersAfter(coop::FirstJoinerSeat())) { // (players 3-6, as written)
        g_more_picks[player.slot()] = picks[player.slot()];
    }

    if (layout <= 0 || picks[1] < 0) {
        return;
    }

    CDngStatusData *status = SaveData->GetDngStatus();
    int             pick = picks[1];

    if (status == nullptr || !coop::MemberAvailable(status, pick) || pick == status->cur_chara) { // (coop-debugunlock: a loan while debug mode is on)
        std::printf("coop: pad 2's saved pick %d skipped (not joined, or the player's)\n", pick);
        return;
    }

    coop::SetPick(1, pick, coop::MemberWhy::kLoad);
    std::printf("coop: pad 2's pick %d restored from the slot\n", pick);
}

int CoopPartyMorePick(int p) {
    return p >= 2 && p < coop::kMaxPlayers ? g_more_picks[p] : -1;
}

void CoopPartyMorePickSet(int p, int pick) {
    if (p >= 2 && p < coop::kMaxPlayers) {
        g_more_picks[p] = pick;
    }
}

void CoopPartyDelete(const std::filesystem::path &save_directory) {
    std::error_code error;

    std::filesystem::remove(save_directory / kPartyFile, error);
    std::filesystem::remove(save_directory / (std::string(kPartyFile) + coop::kSlotBackupSuffix), error); // (save6: its backup with it)
}

namespace {
// coop-lobby: the lobby's picks for a new game, applied once the new game's party is made (CoopPartyNewGame); -1 none.
int g_lobby_picks[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // role: by_number
COOP_LOCAL(g_lobby_picks, "this copy's lobby's picks, applied once its new game's party is made");
} // namespace

void CoopPartyNewGame() {
    coop::SetPick(1, -1, coop::MemberWhy::kLoad);
    if (SaveData != nullptr) {
        coop::MemberSeed(SaveData->GetDngStatus()->cur_chara); // (a new game's player, Toan, until the lobby's pick below)
    }
    if (std::any_of(std::begin(g_lobby_picks), std::end(g_lobby_picks), [](int pick) { return pick >= 0; })) {
        int picks[coop::kMaxPlayers];

        std::copy(std::begin(g_lobby_picks), std::end(g_lobby_picks), picks);
        std::fill(std::begin(g_lobby_picks), std::end(g_lobby_picks), -1);
        CoopPartyLobbyPicks(picks, false);
    }
}

// coop-lobby (plan 4.4): the lobby's locked members become the game's at its start, on the host (the joiner takes them with the
// host's state): player 2's member is pad 2's pick (as if chosen, so no swap question at the start), player 1's the save's
// player member when it has joined the party (a stand-in member is pad 2's only). A new game's wait for its party.
// coop-panepick: and players 3-6's as player 2's (picks[p]: player p+1's, -1 none). They are in the members before the first tick, so
// a copy that starts with this one has them with its state, and one that joins later finds its own kept for it.
void CoopPartyLobbyPicks(const int (&picks)[6], bool new_game) {
    const int host = picks[0], guest = picks[1];

    if (new_game) {
        std::copy(std::begin(picks), std::end(picks), g_lobby_picks);
        std::fprintf(stderr, "lobby: picks held for the new game (player 1 %d, player 2 %d, 3-6 %d %d %d %d)\n", host, guest, picks[2], picks[3], picks[4], picks[5]);
        return;
    }
    CDngStatusData *status = SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;

    if (status != nullptr && coop::MemberAvailable(status, host) && host != status->cur_chara) { // (coop-debugunlock: a loan too)
        status->cur_chara = (s8) host;
    }
    // coop-memberowner (Jep's rule 11-14: the lobby's pick is the member each player starts as, his first recorded one): player 1's
    // member is the one he starts as, so retail's Toan at the dungeon's load is undone at the floor's first tick of play.
    if (status != nullptr) {
        coop::MemberSeed(status->cur_chara);
    }
    for (const coop::PlayerNum player : coop::Joiners()) {
        const int pick = picks[player.slot()];

        if (pick < 0 || pick >= 6 || (status != nullptr && pick == status->cur_chara)) {
            continue;
        }
        for (const coop::PlayerNum other : coop::Joiners()) { // (an empty seat's old pick, the save's for player 2, never holds a character somebody locked)
            if (picks[other.slot()] < 0 && coop::Member(other.slot()) == pick) {
                coop::SetPick(other.slot(), -1, coop::MemberWhy::kLoad);
            }
        }
        coop::SetPick(player.slot(), pick, coop::MemberWhy::kLoad);
    }
    std::fprintf(stderr, "lobby: picks applied: player 1 plays %d (asked %d), player 2's pick %d (asked %d)\n", status != nullptr ? status->cur_chara : -1, host,
                 coop::g_own[coop::PlayerSlot(2)].choice, guest);
}

namespace coop {

// Whether a player 2 is there to play the partner: on a link (any copy with game.netplay set), only
// while it is up (the guest has connected; not while an online host waits, and not after the link goes
// down, which netplay decides on its own timeout); otherwise while pad 2 has a controller (a scripted
// pad counts). A plain solo game has no
// partner. Read from the link's shared state or the local pads, never from anything one linked copy
// alone sees.
//
// Latched: player 2 joins at once but leaves only after kAbsentTicks without a controller (or link) in a
// row, so a pad that drops out for a moment (a wireless pad's hiccup, a device re-enumerating) or a link
// flag that blinks for a tick changes nothing: the partner stays loaded where it stands. Nothing here
// moves the partner, even after a real absence; it comes back where it was left. Counted in calls (one a
// tick of play), so linked copies count alike.
//
// DC_COOP_MUTATE=presence shows the partner always (twin of the gate). DC_NETPLAY_MUTATE=quit_mark_kept puts
// one who quit and is back beside the player again on the copy that remembers it (twin, coop-rejointwin).
// DC_COOP_BLIP=start,ticks (test hook): pad 2 or the link reads as absent for that many calls from the
// start'th. Logs each join and leave.
namespace {

constexpr int kAbsentTicks = 300; // 5 s

// coop-onepath S2 (Jep 12-02, one path for every joiner 2-6): the latch per player (slot by player - 1; slot 0 unused), each joiner's own.
// It was player 2's alone (the pair partner's step): a seat had no latch, no rejoin, no join or leave line.
int g_presence_was[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};   // -1 never decided, else whether that player counted as there
COOP_LOCAL(g_presence_was, "this copy's controllers and link (IO)");
int g_presence_absent[kMaxPlayers] = {}; // calls in a row without a controller or link
COOP_LOCAL(g_presence_absent, "this copy's controllers and link (IO)");
int g_presence_calls[kMaxPlayers] = {};
COOP_LOCAL(g_presence_calls, "this copy's controllers and link (IO)");

} // namespace

// coop-pt1111k: whether player counts as there now (StepPresence's last answer), loaded or not yet (a floor's start).
bool PresenceCounted(coop::MaybePlayer player) {
    return player.joiner() && g_presence_was[player.get().slot()] == 1;
}

// (coop-onepath S2: the town's and the zone's callers still ask for the one beside the game's player; S6 moves them to PresenceCounted)
bool PartnerCounted() {
    return PresenceCounted(coop::BesidePlayer());
}

// coop-onepath-putaway (12-03, starback[3]'s OUT OF SYNC ~20 ticks after a long star-join catch-up's J): the latch is this copy's own (its
// pads, its link's blinks; COOP_LOCAL). The host and player 2 counted player 3 out kAbsentTicks into its catch-up and put its town body away,
// to load it afresh at J; player 3's own copy, replaying, never did, and the copies parted. Summed state reads membership instead, the
// lockstep's on every copy alike; a lone copy (no link: one copy, its own pads) keeps its latch. DC_COOP_MUTATE=putaway_by_presence
// (twin): the latch, as before.
bool PresencePlays(coop::MaybePlayer player) {
    if (!NetplayConfigured() || Mutated("putaway_by_presence")) {
        return PresenceCounted(player);
    }
    return NetplayJoinerPlays(player);
}

bool StepPresence(coop::MaybePlayer who, bool *rejoined) {
    bool present;

    if (rejoined != nullptr) {
        *rejoined = false;
    }
    if (!who.joiner()) {
        return false;
    }
    const int slot = who.get().slot();

    if (Mutated("presence")) {
        present = true;
    } else if (NetplayConfigured()) {
        // coop-p2absent: Online and Linked copies have a player 2 only while the link is up, on the
        // same tick on both (the session's own state). A host waiting for its guest, or after the guest
        // left, has none, whatever pads this PC has (it read its own pad 2 then: Xiao stood in the town
        // before anyone joined).
        // coop-xiaoback: nor while a catch-up host records its solo play (NetplayLocalPlayer reads 1 then, e25c5592:
        // Xiao stood beside the lone host again). DC_COOP_MUTATE=presence_catchup is that reading, for the twin.
        // (coop-onepath S2: and the player plays here, NetplayJoinerPlays: every joiner by one rule)
        present = (Mutated("presence_catchup") ? coop::LinkPlayer().has() : NetplayPartnerLinked() || NetplayStayerMerge()) && NetplayJoinerPlays(who); // coop-localfix2
    } else if (NetplayOwnsPads()) {
        InputPadState state;

        present = NetplayJoinerPad(who, state); // (its own pad, coop-onepath S3)
    } else {
        present = InputGetPad(slot).connected;
    }

    COOP_LOCAL_FN(test) static int blip_start = -1;
    COOP_LOCAL_FN(test) static int blip_ticks = 0;

    if (blip_start == -1) {
        blip_start = -2;
    }

    int &calls = g_presence_calls[slot];

    calls++;

    if (blip_start >= 0 && calls >= blip_start && calls < blip_start + blip_ticks) {
        if (calls == blip_start) {
            std::printf("coop: test: player %d drops out for %d ticks at %d\n", slot + 1, blip_ticks, calls);
        }

        present = false;
    }

    // coop-quitgone (Jep's v0.3 playtest 1, report 12: "P2 sticks around for 5 seconds after they quit"): the latch is for a pad or a link
    // flag that blinks, never for a player who quit (their Quit Game, applied on every copy on one tick): gone at once. Before, the host's
    // session reset unloaded her body as the link went down, the latch still counted her for kAbsentTicks, and the next step loaded her
    // again beside him (by her pick, the floor checkpoint's) for 5 s. Her Leave (a closed game) and a drop the same: a link down is no blink.
    // DC_NETPLAY_MUTATE=gone_latched (twin): latched, as before.
    bool latch = !(NetplayConfigured() && NetplayLinkGone(who));

    int &was = g_presence_was[slot];
    int &absent = g_presence_absent[slot];

    absent = present ? 0 : absent + 1;

    bool counted = present || (latch && was == 1 && absent < kAbsentTicks);

    if ((int) counted != was) {
        if (was != -1 || counted) {
            std::printf("coop: player %d %s\n", slot + 1, counted ? "joins" : "leaves");
            std::fflush(stdout); // coop-p2absent: the tests stop an online host by its PID
        }

        // The twin's alone (coop-rejointwin): the latch is this copy's own, so no body is placed by it: the others would not place theirs.
        if (counted && was == 0 && !latch && rejoined != nullptr && NetplayMutated("quit_mark_kept")) {
            *rejoined = true;
        }

        was = counted;
    }

    return counted;
}

// (coop-onepath S2: the town's caller still steps the one beside the game's player; S6 calls it per joiner)
bool StepPresence(bool *rejoined) {
    return StepPresence(coop::BesidePlayer(), rejoined);
}

// coop-xiaoback: "link" is the player this copy plays in lockstep, 0 while a catch-up host records alone.
void PresenceTrace(const char *where, bool drawn) {
    static const bool on = TestEnvOn("DC_COOP_PRESENCE_TRACE");
    COOP_LOCAL_FN(log) static int        calls = 0;

    if (!on || calls++ % 60 != 0) {
        return;
    }

    std::printf("coop-presence: %s call %d link %d counted %d drawn %d\n", where, calls, NetplayPartnerLinked() ? coop::LinkPlayer().n() : 0, g_presence_was[coop::BesidePlayer().slot()], (int) drawn);
    std::fflush(stdout); // the tests stop an online host by its PID
}

// (coop-onepath S2: the town sync carries one latch, the one beside the game's player's; per player with the state set, S6/S8)
void PresenceGet(int *was, int *absent) {
    *was = g_presence_was[coop::BesidePlayer().slot()];
    *absent = g_presence_absent[coop::BesidePlayer().slot()];
}

void PresenceSet(int was, int absent) {
    g_presence_was[coop::BesidePlayer().slot()] = was;
    g_presence_absent[coop::BesidePlayer().slot()] = absent;
}

void PresenceResetForSession() {
    std::fill(std::begin(g_presence_was), std::end(g_presence_was), -1);
    std::fill(std::begin(g_presence_absent), std::end(g_presence_absent), 0);
}

// coop-warmreset (WS7): the DC_COOP_BLIP drop-out counts its ticks from the job's start, as from a fresh copy's.
void PartyResetForJob() {
    std::fill(std::begin(g_presence_calls), std::end(g_presence_calls), 0);
}

int PartyJobPresenceCalls() {
    int calls = 0;

    for (const int n : g_presence_calls) {
        calls += n;
    }
    return calls;
}

} // namespace coop

// coop-farcull (Jep's rc1 playtest: player 1 saw player 2's damage numbers from all the way across the floor): a damage number
// (CHitValue::Draw, a 2D sprite with no depth, so it showed through every wall) is drawn only where this copy's floor draws the
// world (coop::BeyondFloorDraw), as the other player's body is. Retail's own are always by its one player, whose cells are drawn.
// Linked copies on a floor only. DC_COOP_MUTATE=farcull_numbers (twin): every number drawn, as before.
bool CoopHitValueCulled(const void *slot, const float *world) {
    COOP_LOCAL_FN(log) static const void *seen[32] = {};
    COOP_LOCAL_FN(log) static signed char said[32] = {};
    COOP_LOCAL_FN(log) static float       at[32][3] = {};

    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer()) {
        return false;
    }

    coop::FloorCull cull;
    // (the twin's numbers are said too, drawn, so its row ends on them and fails on its own check)
    const bool      hidden = coop::BeyondFloorDraw(world, &cull) && !coop::Mutated("farcull_numbers");
    int             k = 0;

    while (k < 32 && seen[k] != nullptr && seen[k] != slot) {
        k++;
    }
    if (k < 32) {
        // (one line a number as it first draws or hides, and again when that changes; a number newly put in the slot, at
        // another place, says itself anew)
        const auto *value = static_cast<const CHitValue *>(slot);
        const bool  fresh = seen[k] == nullptr || value->pos[0] != at[k][0] || value->pos[1] != at[k][1] || value->pos[2] != at[k][2];
        const int   state = hidden ? 1 : 2;

        seen[k] = slot;
        if (fresh || said[k] != state) {
            std::fprintf(stderr, "coop-farcull: damage number %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws within %.0f), link tick %lld\n",
                         hidden ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist, cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach,
                         (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
        said[k] = (signed char) state;
        at[k][0] = value->pos[0];
        at[k][1] = value->pos[1];
        at[k][2] = value->pos[2];
    }
    return hidden;
}

// coop-farcull2 (Jep's rc1 notes, left by coop-farcull: a monster the other player woke, and its hit sparks, drawn floating in the dark
// across the floor): a monster only another player woke (this copy's own player past its wake distance, clip_distance, so retail would
// not have it awake for him) is drawn only where this copy's floor draws the cell under it (coop::BeyondFloorDraw), as her body and her
// damage numbers are. One this copy's own player woke is drawn as retail draws it. Linked copies on a floor only.
// What CMonstorUnit::DrawMonstor writes that the tick reads (its motion step, the frame's place, its effects' and events' points, the
// events' timers) runs for a hidden monster too, as before; only the drawing is left out (monstorunit.cpp, the recipe).
// 0 drawn; 1 hidden (posed, not drawn); 2 skipped whole, writes and all (DC_COOP_MUTATE=farcull_monster_skip, the twin: the naive cull,
// which parts the copies). DC_COOP_MUTATE=farcull_monster_drawn (twin): every monster drawn, as before, and said.
namespace {
// coop-drawwrite: this copy's own player, as this copy draws the floor round it (her body on her copy).
// B seat runs, G8 (Jep 12-01): a joiner's copy, any player 2-6 linked, measures from its own player's body; the host's copy and a copy apart
// from the game's player, as before. It was player 2's copy by number (ActorLocalIndex() == 1), so players 3-6 measured from player 1's place:
// a monster he woke across the floor was drawn floating in the dark on their screens (test_farcull's mirror row at seat 3).
// DC_COOP_MUTATE=farcull_own_two (twin): player 2's copy by number, as before.
void OwnPlayerAt(float *own) {
    const coop::MaybePlayer me = coop::LinkPlayer();

    if (coop::Mutated("farcull_own_two") ? coop::ActorLocalIndex() == 1 : me.joiner()) {
        const int slot = coop::Mutated("farcull_own_two") ? coop::PlayerSlot(2) : me.get().slot(); // pair: the twin's old body

        sceVu0CopyVector(own, coop::g_bodies[slot].pos);
    } else {
        coop::PlayerDrawnAt(own);
    }
    own[3] = 1.0f;
}

// coop-drawwrite: the centre this copy's floor draw goes round (DrawDungeon's CoopViewFrame: her body on her copy while it shows
// her view), the "player" a detail distance is measured from.
void ViewCentreAt(float *own) {
    CFrameVu1 *centre = CoopViewFrame();

    if (centre != nullptr) {
        sceVu0CopyVector(own, centre->position);
    } else {
        sceVu0CopyVector(own, CharaMain.pos);
    }
    own[3] = 1.0f;
}

bool g_dormant_hidden[16] = {}; // (this copy's own: which sleeping monsters this draw poses but does not draw)
COOP_LOCAL(g_dormant_hidden, "(this copy's own: which sleeping monsters this draw poses but does not draw)");
} // namespace

// coop-drawwrite (localaudit 3.8 / Jep's 5.3: detail distance is each player's own): whether this copy draws sleeping monster i,
// that is, whether it is within this copy's own video.detail_distance of this copy's own player. Only the drawing goes by it: the
// motion of every sleeping monster on the floor is stepped on every copy alike (DrawMonstorDetail, recipe 0036), so what one
// player's setting leaves out of their screen never stops what another's shows, and the copies never part over it.
bool CoopDormantDrawn(int i) {
    if (NowMonstorUnit == nullptr || i < 0 || i >= 16) {
        return false;
    }
    sceVu0FVECTOR at;
    sceVu0FVECTOR own;

    NowMonstorUnit->chara[i][0].GetPosition(at);
    at[3] = 1.0f;
    ViewCentreAt(own);
    return DistVector(own, at) < dc::platform::ConfigDetailDistance();
}

void CoopDormantHide(int i, bool hide) {
    if (i >= 0 && i < 16) {
        g_dormant_hidden[i] = hide;
    }
}

// coop-herscreen: where this copy's floor draw measures "near" from: its draw centre (her body on her copy while it shows her view),
// player 1 unlinked as retail. DC_COOP_MUTATE=herscreen_p1 (twin): player 1 on every copy, as before.
void CoopDrawCentreAt(float *out) {
    if (coop::LinkPlayer().has() && !coop::Mutated("herscreen_p1")) {
        ViewCentreAt(out);
    } else {
        sceVu0CopyVector(out, CharaMain.pos);
        out[3] = 1.0f;
    }
}

// coop-herscreen: DC_COOP_TEST_TRAP_TRACE=1, each draw of a revealed trap circle (CDungeonMap::DrawTrapCircle): "coop-trapdraw: circle N
// drawn|not drawn on this copy, D from this copy's centre (the floor draws within R), state S, link tick T".
void CoopTrapCircleTrace(int i, bool drawn, float from, float reach, int state) {
    static const bool on = TestEnvOn("DC_COOP_TEST_TRAP_TRACE");

    if (on) {
        std::fprintf(stderr, "coop-trapdraw: circle %d %s on this copy, %.0f from this copy's centre (the floor draws within %.0f), state %d, link tick %lld\n", i,
                     drawn ? "drawn" : "not drawn", from, reach, state, (long long) NetplayLinkTick());
    }
}

// coop-drawwrite: DC_COOP_DETAIL_TRACE=1, each draw of a sleeping monster: whether this copy drew it, its distance from this copy's
// player, this copy's setting and its motion's frame, "coop-detail: monster ..." (what a test compares frame by frame).
void CoopDormantTrace(int i, bool drawn) {
    static const bool on = TestEnvOn("DC_COOP_DETAIL_TRACE");

    if (!on || NowMonstorUnit == nullptr || i < 0 || i >= 16) {
        return;
    }
    CCharacter   &chara = NowMonstorUnit->chara[i][0];
    sceVu0FVECTOR at;
    sceVu0FVECTOR own;
    int           index = -1;
    int           set = 0;

    chara.GetPosition(at);
    at[3] = 1.0f;
    ViewCentreAt(own);
    tagMOTION_TYPE *motion = chara.motion_no >= 0 ? chara.GetMotionParam(chara.motion_no, &index, nullptr, nullptr, &set) : nullptr;
    const float     detail = dc::platform::ConfigDetailDistance();
    COOP_LOCAL_FN(log) static int      draws = 0;

    std::fprintf(stderr,
                 "coop-detail: monster %d asleep, %s on this copy, %.0f from this copy's player (detail %s%.0f), %.0f from player 1 and %.0f from player 2, motion %d "
                 "time %.3f, draw %d, link tick %lld\n",
                 i, drawn ? "drawn" : "hidden", DistVector(own, at), std::isinf(detail) ? "all, " : "", std::isinf(detail) ? 0.0f : detail, DistVector(CharaMain.pos, at),
                 coop::g_bodies[coop::PlayerSlot(2)].visible ? DistVector(coop::g_bodies[coop::PlayerSlot(2)].pos, at) : -1.0f, chara.motion_no, motion != nullptr ? motion->state.time : -1.0f, ++draws,
                 (long long) NetplayLinkTick());
}

int CoopMonsterCulled(int i) {
    COOP_LOCAL_FN(log) static signed char said[16] = {};
    COOP_LOCAL_FN(log) static const void *unit_seen = nullptr;

    if (i >= 0 && i < 16 && g_dormant_hidden[i]) { // coop-drawwrite: asleep past this copy's own detail distance: posed and stepped, not drawn
        return 1;
    }
    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer() || NowMonstorUnit == nullptr || i < 0 || i >= 16) {
        return 0;
    }
    if (unit_seen != NowMonstorUnit) { // (a new floor's unit: every monster says itself anew)
        unit_seen = NowMonstorUnit;
        std::memset(said, 0, sizeof said);
    }
    sceVu0FVECTOR at;
    sceVu0FVECTOR own;

    NowMonstorUnit->chara[i][0].GetPosition(at);
    OwnPlayerAt(own);
    at[3] = 1.0f;
    const float     from_own = DistVector(own, at);
    const float     wake = NowMonstorUnit->monster[i].clip_distance;
    coop::FloorCull cull;
    const bool      dark = coop::BeyondFloorDraw(at, &cull);
    const bool      hidden = from_own >= wake && dark && !coop::Mutated("farcull_monster_drawn");
    const int       state = hidden ? 1 : 2;

    if (said[i] != state) {
        said[i] = (signed char) state;
        std::fprintf(stderr, "coop-farcull: monster %d %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws within %.0f), %.0f from this copy's player (wakes within %.0f), link tick %lld\n",
                     i, hidden ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist, cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach,
                     from_own, wake, (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    if (!hidden) {
        return 0;
    }
    return coop::Mutated("farcull_monster_skip") ? 2 : 1;
}

// coop-farcull2: a hit spark, a hit's point mark or a weapon's element burst (gameloop.cpp's MainDraw; each one's Draw only draws, its
// Step is the tick's) is drawn only where this copy's floor draws the cell it is in, as a damage number is. Linked copies on a floor only.
// kind: 0 spark (CHitMark), 1 point mark (CHitPointMark), 2 element (CWeaponElement). DC_COOP_MUTATE=farcull_sparks (twin): every one
// drawn, as before, and said.
bool CoopSparkCulled(int kind, int slot, const float *world) {
    COOP_LOCAL_FN(log) static float said_at[3][32][3] = {};
    COOP_LOCAL_FN(log) static signed char said[3][32] = {};

    if (mode != GAME_MODE_DUNGEON || !NetplayHasPlayer() || world == nullptr || kind < 0 || kind > 2) {
        return false;
    }
    coop::FloorCull cull;
    const bool      hidden = coop::BeyondFloorDraw(world, &cull) && !coop::Mutated("farcull_sparks");

    if (slot >= 0 && slot < 32) {
        const int  state = hidden ? 1 : 2;
        float     *was = said_at[kind][slot];
        const bool fresh = was[0] != world[0] || was[1] != world[1] || was[2] != world[2];

        if (fresh || said[kind][slot] != state) {
            static const char *const names[3] = {"hit spark", "hit mark", "element burst"};

            std::fprintf(stderr, "coop-farcull: %s %d %s at %.0f from this copy's camera (cell %d at %.0f, %s; the floor draws within %.0f), link tick %lld\n",
                         names[kind], slot, hidden ? "hidden" : "drawn", cull.from_camera, cull.cell, cull.cell_dist,
                         cull.cell_drawn ? "drawn" : cull.has_part ? "not drawn" : "no part", cull.reach, (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
        said[kind][slot] = (signed char) state;
        was[0] = world[0];
        was[1] = world[1];
        was[2] = world[2];
    }
    return hidden;
