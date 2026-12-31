// coop_fullmenu.cpp's part: the bag's melt timer and the menu's world writes. Included by coop_fullmenu.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- coop-guard: the bag's melt timer (ItemVolumeStep), the world's on every copy -----------------------------------------------
// Retail's world stands still under its menu, so the menu ticks the timer (battlemenu.cpp BattleMenuCursor: LoopStep, then
// CheckItemVolume melts the bag by what it counted) and resets it as it closes (ExitBattleMenu: Initialize). Beside a local menu the
// world runs on: the floor's step ticks it on every copy (motiondrive.cpp) and the town melts the bag from it on every copy
// (editloop.cpp). The write guard's rows found the menu's ticks and its close on its owner's copy alone: the timer, then the melt,
// parted. So any player's local menu runs on the world's timer with its ticking off (the world ticks it beside the menu), sees its
// own sent and unapplied changes laid over, and what it did to it goes to every copy on one tick as its bag writes do: the counts it
// melted and its frame's reset as a melt command, its other fields as pokes. DC_COOP_MUTATE=melttimer_menu (twin): as before.
constexpr std::size_t kTimerWords = sizeof(CMenuItemStep) / 4;
static_assert(sizeof(CMenuItemStep) % 4 == 0);
constexpr std::size_t   kTimerBase = kStatusWords + kExtraWords; // a poke of a timer field (set, as the status's)
constexpr std::size_t   kMeltWord = kTimerBase + kTimerWords;    // the melt command: c = counts melted | kMeltReset if the menu reset its frame
static_assert(kMeltWord < 0x10000);
constexpr std::size_t   kFrameWord = offsetof(CMenuItemStep, frame) / 4;
constexpr std::size_t   kPendingWord = offsetof(CMenuItemStep, pending_volume) / 4;
constexpr std::uint32_t kMeltReset = 0x80000000u;

struct Melt {
    int           player;
    std::uint32_t value;
};
std::vector<Melt> g_melts; // this copy's own menus' melts, sent and not yet applied
COOP_LOCAL(g_melts, "this copy's own menus' melts, sent and not yet applied");

bool MeltTimerLocal() {
    return !Mutated("melttimer_menu");
}

std::uint32_t *TimerWords() {
    return reinterpret_cast<std::uint32_t *>(&ItemVolumeStep);
}

// Every copy, the command's tick: what the menu melted comes off the world's count, and its reset resets the world's frame.
void ApplyMelt(std::uint32_t value) {
    const int counts = (int) (value & ~kMeltReset);

    ItemVolumeStep.pending_volume = ItemVolumeStep.pending_volume > counts ? ItemVolumeStep.pending_volume - counts : 0;
    if ((value & kMeltReset) != 0) {
        ItemVolumeStep.frame = 0;
    }
}

// Around a local menu's engine (inside LocalWrites): the world's timer kept, the menu's view of it laid out, its changes collected.
class MeltTimer {
  public:
    MeltTimer(bool collect, int owner) : collect_(collect), owner_(owner) {
        if (!MeltTimerLocal()) {
            return;
        }
        on_ = true;
        std::copy(TimerWords(), TimerWords() + kTimerWords, live_);
        for (const Poke &poke : g_pokes) {
            if (poke.word >= kTimerBase && poke.word < kTimerBase + kTimerWords) {
                TimerWords()[poke.word - kTimerBase] = poke.value;
            }
        }
        for (const Melt &melt : g_melts) {
            ApplyMelt(melt.value);
        }
        std::copy(TimerWords(), TimerWords() + kTimerWords, before_);
        enabled_ = ItemVolumeStep.enabled;
        ItemVolumeStep.enabled = 0; // (the world ticks it beside the menu: the menu's LoopStep counts nothing)
    }

    // The menu's changes as commands (queued after the put-back, as LocalWrites' pokes); the world's timer back.
    void Collect(std::vector<NetCommand> &commands, std::vector<Poke> &pokes) {
        if (!on_) {
            return;
        }
        // retail's ExitBattleMenu (Initialize) is the menu's only write of enabled: on, as it left it; else as it was
        if (ItemVolumeStep.enabled == 0) {
            ItemVolumeStep.enabled = enabled_;
        }
        std::uint32_t now[kTimerWords];

        std::copy(TimerWords(), TimerWords() + kTimerWords, now);
        std::copy(live_, live_ + kTimerWords, TimerWords());
        on_ = false;
        if (!collect_) {
            return;
        }
        const int  was_pending = (int) before_[kPendingWord];
        const int  now_pending = (int) now[kPendingWord];
        const int  melted = was_pending > now_pending ? was_pending - now_pending : 0;
        const bool reset = now[kFrameWord] != before_[kFrameWord];

        if (melted > 0 || reset) {
            NetCommand command;

            command.kind = kCmdPoke;
            command.b = (std::uint16_t) kMeltWord;
            command.c = (std::uint32_t) melted | (reset ? kMeltReset : 0u);
            commands.push_back(command);
            g_melts.push_back(Melt{owner_, command.c});
        }
        for (std::size_t i = 0; i < kTimerWords; i++) {
            if (i == kFrameWord || i == kPendingWord || now[i] == before_[i]) {
                continue;
            }
            NetCommand command;

            command.kind = kCmdPoke;
            command.b = (std::uint16_t) (kTimerBase + i);
            command.c = now[i];
            commands.push_back(command);
            pokes.push_back(Poke{(std::uint32_t) (kTimerBase + i), now[i]});
        }
    }

    ~MeltTimer() {
        if (on_) {
            std::copy(live_, live_ + kTimerWords, TimerWords());
        }
    }

    MeltTimer(const MeltTimer &) = delete;
    MeltTimer &operator=(const MeltTimer &) = delete;

  private:
    bool          collect_;
    int           owner_;
    bool          on_ = false;
    s16           enabled_ = 0;
    std::uint32_t live_[kTimerWords] = {};
    std::uint32_t before_[kTimerWords] = {};
};

// coop-soakfix2 (the soak's rooms seed 26111233: OUT OF SYNC at tick 900, part "p2 bag"): the party's key ring (coop-worldkeys,
// RingOn) is the world's too, outside the status and the save's stock, so a local menu's write to it stayed on the menu's
// copy: her debug item list (a --jump's DebugMode, Select on the Items page) took the Moustache Key with her Cross, GetItem
// put it in the ring on her copy alone and no poke went. Its words come after the melt timer's (coop-guard) in a poke's number;
// the ring is 0x1AA bytes (s8 and s16 fields), so its words are 2 bytes each, the value in a poke's low half.
// DC_COOP_MUTATE=localmenu_ring_here (twin): the ring's writes stay on the menu's copy, as before.
static_assert(sizeof(ITEM_PACK) % 2 == 0);
constexpr std::size_t kRingWords = sizeof(ITEM_PACK) / 2;
constexpr std::size_t kRingFirst = kMeltWord + 1;
// cand57: the poke regions in order and apart (status, the save's words, the melt timer and its command, the ring): a branch that
// numbers a new region from an old one's start fails here, not as two copies applying each other's pokes.
static_assert(kStatusWords + kExtraWords <= kTimerBase && kTimerBase + kTimerWords <= kMeltWord && kMeltWord < kRingFirst, "poke regions overlap"); // (train 56: after coop-guard's timer words and melt command, which took kStatusWords + kExtraWords on)
static_assert(kRingFirst + kRingWords < 0x10000);

std::uint16_t *RingWords() {
    return RingOn() && !Mutated("localmenu_ring_here") ? reinterpret_cast<std::uint16_t *>(&SharedRing()) : nullptr;
}

std::size_t CharaWord() {
    return (std::size_t) (reinterpret_cast<unsigned char *>(&UserStatus->cur_chara) - reinterpret_cast<unsigned char *>(UserStatus)) / 4;
}

class LocalWrites {
  public:
    explicit LocalWrites(bool collect) : collect_(collect) {
        if (UserStatus == nullptr || Mutated("localmenu_writes_here")) {
            return;
        }
        on_ = true;
        timer_.emplace(collect_, g_local.live ? g_local.owner : coop::PlayerToWire(coop::LinkPlayer())); // (the timer records the number) // coop-guard
        std::uint32_t *words = StatusWords();

        live_.assign(words, words + kStatusWords);
        extra_ = ExtraWritesOn();
        if (extra_) {
            ExtraRead(extra_live_);
        }
        ring_ = RingWords();
        if (ring_ != nullptr) {
            ring_live_.assign(ring_, ring_ + kRingWords);
        }
        for (const Poke &poke : g_pokes) {
            if (poke.word < kStatusWords) {
                words[poke.word] = poke.value;
            } else if (poke.word >= kRingFirst) {
                if (ring_ != nullptr) {
                    ring_[poke.word - kRingFirst] = (std::uint16_t) poke.value;
                }
            } else if (extra_ && poke.word < kStatusWords + kExtraWords) { // (the melt timer's words are MeltTimer's)
                if (std::uint32_t *w = ExtraWord(poke.word - kStatusWords)) {
                    *w = poke.value;
                }
            }
        }
        if (collect_) {
            before_.assign(words, words + kStatusWords);
            if (extra_) {
                ExtraRead(extra_before_);
            }
            if (ring_ != nullptr) {
                ring_before_.assign(ring_, ring_ + kRingWords);
            }
        }
    }

    ~LocalWrites() {
        if (!on_) {
            return;
        }

        std::uint32_t *words = StatusWords();
        const std::size_t chara = CharaWord();
        std::vector<NetCommand> commands;

        for (std::size_t i = 0; collect_ && i < kStatusWords; i++) {
            std::uint32_t now = words[i];

            if (i == chara) {
                // the member's byte as it was: only the other bytes of its word are the menu's to send
                const std::size_t at = (std::size_t) (reinterpret_cast<unsigned char *>(&UserStatus->cur_chara) - reinterpret_cast<unsigned char *>(UserStatus)) % 4;
                reinterpret_cast<unsigned char *>(&now)[at] = reinterpret_cast<const unsigned char *>(&before_[i])[at];
            }
            if (now == before_[i]) {
                continue;
            }

            NetCommand command;

            command.kind = kCmdPoke;
            command.b = (std::uint16_t) i;
            command.c = now;
            // coop-pt1106-lockup: a command can apply at once (a catch-up's sender records it, NetplayQueueCommand), so it goes
            // out only after the live status is back and its overlay word is listed: applied before, the put-back undid it
            // and the overlay kept it for good, a menu's write lost on every copy.
            commands.push_back(command);
            g_pokes.push_back(Poke{(std::uint32_t) i, now});
        }
        for (std::size_t i = 0; collect_ && extra_ && i < kExtraWords; i++) {
            const std::uint32_t *word = ExtraWord(i);
            const std::uint32_t  now = word != nullptr ? *word : extra_before_[i];

            if (now != extra_before_[i]) {
                NetCommand command;

                command.kind = kCmdPoke;
                command.b = (std::uint16_t) (kStatusWords + i);
                command.c = now;
                if (i == kFishPointWord && now <= 0xFFFFu && extra_before_[i] <= 0xFFFFu && !Mutated("fishpoke_absolute")) { // coop-fishpools
                    command.a = kPokeDelta;
                    command.c = extra_before_[i] << 16 | now;
                }
                commands.push_back(command);
                g_pokes.push_back(Poke{(std::uint32_t) (kStatusWords + i), now});
            }
        }
        for (std::size_t i = 0; collect_ && ring_ != nullptr && i < kRingWords; i++) {
            if (ring_[i] != ring_before_[i]) {
                NetCommand command;

                command.kind = kCmdPoke;
                command.b = (std::uint16_t) (kRingFirst + i);
                command.c = ring_[i];
                commands.push_back(command);
                g_pokes.push_back(Poke{(std::uint32_t) (kRingFirst + i), ring_[i]});
            }
        }
        std::copy(live_.begin(), live_.end(), words);
        if (extra_) {
            ExtraWrite(extra_live_);
        }
        if (timer_) { // coop-guard: the melt timer back to the world's, the menu's changes to it as commands too
            std::vector<Poke> timer_pokes;

            timer_->Collect(commands, timer_pokes);
            g_pokes.insert(g_pokes.end(), timer_pokes.begin(), timer_pokes.end());
        }
        if (ring_ != nullptr) {
            std::copy(ring_live_.begin(), ring_live_.end(), ring_);
        }
        for (const NetCommand &command : commands) {
            NetplayQueueCommand(command);
            // coop-pt1109a test hook (DC_COOP_TEST_POKE_AT_ONCE=1, t-triangle-menu -PokeAtOnce): as a catch-up's sender does, the poke applied
            // here inside the menu's view too (it lands again on its tick, on both copies).
            COOP_TEST_SWITCH(bool, at_once, TestEnvOn("DC_COOP_TEST_POKE_AT_ONCE"));
            if (at_once) {
                ApplyPoke(g_local.owner, command, NetplayLinkTick());
            }
        }
    }

    LocalWrites(const LocalWrites &) = delete;
    LocalWrites &operator=(const LocalWrites &) = delete;

  private:
    bool                       collect_;
    bool                       on_ = false;
    std::vector<std::uint32_t> live_;
    std::vector<std::uint32_t> before_;
    bool                       extra_ = false; // coop-stage4 r6
    std::vector<std::uint32_t> extra_live_;
    std::vector<std::uint32_t> extra_before_;
    std::optional<MeltTimer>   timer_; // coop-guard
    std::uint16_t             *ring_ = nullptr; // coop-soakfix2
    std::vector<std::uint16_t> ring_live_;
    std::vector<std::uint16_t> ring_before_;
};

// coop-pt1108: the chip boards and the parts' records, outside LocalWrites (coop_georama_own.cpp).
struct PartsWritesScope {
    explicit PartsWritesScope(bool collect) { CoopPartsWritesBegin(collect); }
    ~PartsWritesScope() { CoopPartsWritesEnd(); }
    PartsWritesScope(const PartsWritesScope &) = delete;
    PartsWritesScope &operator=(const PartsWritesScope &) = delete;
};

// coop-stage4: in a town the party status is the save's dungeon status (UserStatus is a floor's): a town menu's writes and their
// pokes go there, with UserStatus pointed at it meanwhile (as coop_worlds' Atla layout does).
class TownStatus {
  public:
    TownStatus() {
        if (UserStatus == nullptr && mode == 2 && SaveData != nullptr) {
            UserStatus = reinterpret_cast<CUserStatus *>(SaveData->GetDngStatus());
            set_ = true;
        }
    }
    ~TownStatus() {
        if (set_) {
            UserStatus = nullptr;
        }
    }
    TownStatus(const TownStatus &) = delete;
    TownStatus &operator=(const TownStatus &) = delete;

  private:
    bool set_ = false;
};

// Every copy, the poke's tick: the word in its player's view (player 2's member and bag swapped in, as her menu saw them).
void ApplyPoke(int player, const NetCommand &command, std::int64_t tick) {
    TownStatus town;

    if (command.b >= kTimerBase && command.b <= kMeltWord) { // coop-guard: the melt timer, the world's: no view of a player's
        const bool own = player == g_local.owner || coop::PlayerFromWire(player) == coop::OwnPlayer();

        if (command.b == kMeltWord) {
            ApplyMelt(command.c);
            auto it = std::find_if(g_melts.begin(), g_melts.end(), [&](const Melt &m) { return m.player == player && m.value == command.c; });

            if (own && it != g_melts.end()) {
                g_melts.erase(it);
            }
        } else {
            TimerWords()[command.b - kTimerBase] = command.c;
            auto it = std::find_if(g_pokes.begin(), g_pokes.end(), [&](const Poke &p) { return p.word == command.b && p.value == command.c; });

            if (own && it != g_pokes.end()) {
                g_pokes.erase(it);
            }
        }
        std::fprintf(stderr, "coop-localmenu: player %d's menu write: melt timer %s %08x at link tick %lld (frame %d, counts %d)\n", player,
                     command.b == kMeltWord ? "melt" : "word", (unsigned) command.c, (long long) tick, (int) ItemVolumeStep.frame,
                     (int) ItemVolumeStep.pending_volume);
        return;
    }
    if (UserStatus == nullptr || command.b >= kRingFirst + kRingWords || (command.b >= kStatusWords + kExtraWords && command.b < kRingFirst)) {
        return;
    }
    if (command.b >= kStatusWords) { // coop-stage4 r6: the stock and the flags (coop-soakfix2: and the ring): no view of a player's
        const bool ring = command.b >= kRingFirst;

        if (ring) {
            if (RingOn()) { // (the twin's copy writes it too: only the sender keeps it from the lockstep)
                reinterpret_cast<std::uint16_t *>(&SharedRing())[command.b - kRingFirst] = (std::uint16_t) command.c;
            }
        } else if (std::uint32_t *word = ExtraWord(command.b - kStatusWords)) {
            // coop-eventslots: a save word of a player's menu (their fishing exchange) lands in their fishing record's view (coop-fishpools:
            // every player's, player 1's too: their own record, or the party's total with what it took off every player alike).
            const bool own_record = player >= 1 && FishPoolsOn();

            if (own_record) {
                FishRecordSwap(player - 1);
            }
            if (command.a == kPokeDelta) { // coop-fishpools: the change, onto the points as they are now
                const int before = (int) (command.c >> 16), after = (int) (command.c & 0xFFFFu);

                *word = (std::uint32_t) std::clamp((int) *word + after - before, 0, 9999);
            } else {
                *word = command.c;
            }
            if (own_record) {
                FishRecordSwap(player - 1);
            }
        }
        if (player == g_local.owner || coop::PlayerFromWire(player) == coop::OwnPlayer()) {
            const std::uint32_t value = command.a == kPokeDelta ? (command.c & 0xFFFFu) : command.c; // (coop-fishpools: the overlay's word is the after)
            auto it = std::find_if(g_pokes.begin(), g_pokes.end(), [&](const Poke &p) { return p.word == command.b && p.value == value; });

            if (it != g_pokes.end()) {
                g_pokes.erase(it);
            }
        }
        std::fprintf(stderr, "coop-localmenu: player %d's menu write: %s word %d = %08x at link tick %lld\n", player, ring ? "ring" : "save",
                     (int) (command.b - (ring ? kRingFirst : kStatusWords)), (unsigned) command.c, (long long) tick);
        return;
    }

    // coop-six6 (B4: item use): on a floor a player 3-6's menu write lands in that player's own view too (its member the party's
    // current one, its bag in the pack: MenuSlot's body), as hers does. It was laid on the live status as it was: the word holding
    // the current member's byte carried the menu's member (its view's), so player 3's menu made its member every copy's game player
    // (and a use's life, an equip, went to the wrong member's view). DC_COOP_MUTATE=poke_view_p2_only (twin): player 2's alone, as before.
    // coop-samerules (wave 6's note, Jep 11-23 "same rules for every player"): in a town too, as hers there (her town member, below): a player
    // 3-6's menu write in town went to player 1's member's view (an equip landed on his member's weapon slot). DC_COOP_MUTATE=
    // town_view_p2_only (twin): on a floor alone, as before.
    // (coop-sixlintdown: player 2's view by the same rule, her own body's slot; the twins keep players 3-6 out)
    // coop-scopecrash2 (v0.4 soak 12-10, seed 20261210401: the scope LINT here, on player 3's copy, its own write as player 1 left): a
    // player 2-6's write lands in its body's view only where its slot holds a body (PlayerBodyScope). The game's player's own write (since
    // coop-walkinred a copy whose player 1 closes plays on as its own player, the game's) is the game's status as it is, as player 1's is:
    // its slot is no body, and its member was read there. DC_COOP_MUTATE=sender_resident_body (twin): its slot read, as before.
    PlayerBodyScope writer(player >= 2 && !(player >= 3 && ((mode == 2 && Mutated("town_view_p2_only")) || Mutated("poke_view_p2_only"))) ? player : 0);
    const bool      other_view = (bool) writer;
    // (R3 S11, Jep 11-28: otherwise player 2's record by number, slot 1, the one it read outside any scope: player 1's own pokes and the
    // twins' players 3-6 use no view, view_swapped below)
    std::optional<BodyScope> beside;

    if (!other_view) {
        beside.emplace(coop::BesidePlayer().slot()); // (coop-onepath S5: BesidePlayer's, was player 2's by number; no read of it here)
    }

    // coop-p1parts: in a town her member is the town's, not the floor's partner (no floor partner there: what her town menu or shop bought landed in his bag).
    int view_member = other_view ? CurBody().loaded_chara : -1;

    if (mode == 2) {
        view_member = -1;
        // (v0.3 playtest 2 item 7's one rule: the member the writing player plays, the members' word every copy holds alike; it was the
        // pair partner's town body as this copy shows it, player 2's for a player 3-6's write. DC_COOP_MUTATE=shown_member_game (twin): as before.)
        if (Mutated("shown_member_game")) {
            TownPartnerShown(nullptr, &view_member);
        } else {
            view_member = ShownMember(player);
        }
    }
    const bool view_swapped = other_view && view_member >= 0;
    const s8   chara = UserStatus->cur_chara;
    bool       bag = false;

    if (view_swapped) {
        UserStatus->cur_chara = (s8) view_member;
        // coop-pt1109a (Jep's 11-09 playtest: her Organize as he came back to town, OUT OF SYNC at tick 120, her copy's save holding her sorted bag
        // in his pack): a catch-up's sender applies a poke at once (NetplayQueueCommand), inside her menu's step, her bag already in the
        // pack; swapping again put his there and wrote her word over it, on her copy alone (his replay applied it outside any view).
        // DC_COOP_MUTATE=poke_view_swaps_again (twin): swapped whatever is in the pack, as before.
        bag = MenuSwapBag(player, Mutated("poke_view_swaps_again"));
    } else if (player >= 2 && player == CoopWorldsGroupResident()) {
        // coop-leaderbag: the leader of a group without player 1 is the game's player (no view): its menu wrote the status with its own bag
        // in it, and this tick runs with every bag home: its bag in for the write.
        bag = MenuSwapBag(player);
    }

    // The view's member's equipped weapon before and after: an equip reloads that member's hand on every copy, now.
    const int member = UserStatus->cur_chara;

    // coop-samerules test line (DC_COOP_TEST_VIEW_MEMBER=1): the member whose view a player's menu write lands in, by the game's mode.
    if (static const bool said = TestEnvOn("DC_COOP_TEST_VIEW_MEMBER"); said) {
        std::fprintf(stderr, "coop-localmenu: test: player %d's menu write in %s lands in member %d's view at link tick %lld\n", player, mode == 2 ? "town" : "a floor",
                     member, (long long) tick);
    }
    const auto equipped = [&]() { return (int) UserStatus->chara_weapons[member][UserStatus->equipped_weapon_slot[member]].item_no; };
    const int was = equipped();

    StatusWords()[command.b] = command.c;

    const int now = equipped();

    if (bag) {
        MenuSwapBagBack();
    }
    if (view_swapped) {
        UserStatus->cur_chara = chara;
    }
    // (an equip's pokes come one a frame: the slot can point at a weapon whose own word has not landed yet; its own poke
    // reloads then)
    if (now != was && now > 0 && mode != 2 && !Mutated("localmenu_weapon_here")) { // (coop-stage4: a town's hands are the town's own)
        if (view_swapped) {
            LoadWeapon(member); // her hand (the partner's body)
        } else {
            MenuReloadPlayerWeapon(member);
        }
        std::fprintf(stderr, "coop-localmenu: player %d's equip: member %d's weapon %d -> %d reloaded at link tick %lld\n", player, member,
                     was, now, (long long) tick);
    }

    if (player == g_local.owner || coop::PlayerFromWire(player) == coop::OwnPlayer()) { // this copy's own (its engine ran that player's menu; coop-stage4: or its town menu)
        auto it = std::find_if(g_pokes.begin(), g_pokes.end(), [&](const Poke &p) { return p.word == command.b && p.value == command.c; });

        if (it != g_pokes.end()) {
            g_pokes.erase(it);
        }
    }
    g_test_write_tick = (std::int64_t) tick;
    std::fprintf(stderr, "coop-localmenu: player %d's menu write: status word %d = %08x at link tick %lld\n", player, (int) command.b,
                 (unsigned) command.c, (long long) tick);
}

void TestMenuEscape(int owner, int ticks); // (below)

// The world's tick beside local menus, on every copy alike: every player of the zone in a pause or a menu (the bits) holds it
// (coop_pause's rule, which the lockstep menu's own step applied), so it only draws; otherwise the game's own tick.
int WorldStep() {
    const bool  local = PlayerInMenu(1, kActorMenuLocal) || PlayerInMenu(2, kActorMenuLocal);
    // coop-opt7: with a player in a presentation of their own among the paused, the world steps under coop_pause's hold
    // (monsters and effects held, as retail's presentation holds them) so the opener's pose and engine go on.
    // coop-016 (option A): her copy apart with her stay waiting for her menu's close: she is its only player, in her menu: it holds.
    const bool  held = (local && PauseZoneHeld() && !AnyPresenting()) || CoopWorldsStayDeferred();
    COOP_LOCAL_FN(log) static bool logged = false;

    COOP_TEST_TRACE_RESET(logged, false);
    if (local && held != logged) {
        logged = held;
        std::printf("coop-fullmenu: the world %s\n", held ? "holds (everyone paused or in a menu)" : "runs");
    }
    ActorActiveItemsAgree(); // coop-feathersync: a local menu's Items page set them on its own copy alone

    if (!held) {
        return GameLoop();
    }

    PauseHeldWorldStep(); // coop-pausemotion: the monsters' paused step, as retail's pause tick gives it (their draw then holds their motions)
    DunMainDraw();
    BtGameModeFlag = 0; // GameLoop's tail (a floor left, the fade) alone
    const int result = GameLoop();

    CoopWorldsVoteHeldStep(); // coop-016: the asker's box (its CANCEL, START NOW, LEAVE NOW) while the world holds

    if (BtGameModeFlag == 0) {
        BtGameModeFlag = BT_GAME_MODE_PLAY;
    }
    return result;
}

// coop-menucursor (Jep's 11-01 LAN pack 7: "when I hit back from the inventory as P1, the background flashed to an image of
// toan in the town"): the menu's pages draw the still "frame_image" (the Items page's Back, the Weapons page's bands), which
// retail fills from the frame before the menu (GAME_TASK_MENU_WAIT_FRAME's frameCaputer). A local menu never enters those
// tasks, so the still was whatever was kept last, a town menu's. Here the world drawn behind it is kept each tick, before the
// dim and the menu, on the menu's own copy (drawing only, no lockstep state). DC_COOP_MUTATE=localmenu_still_none: none (twin).
void KeepWorldStill() {
    CTexture *still = TexManager.GetTexture(const_cast<char *>("frame_image"), -1);

    if (still == nullptr || Mutated("localmenu_still_none")) {
        return;
    }
    MGMoveFrameBuffImage(reinterpret_cast<sceGsTex0 *>(&still->tex0), 0, 0, 0);
    if (g_local.stills++ == 0) {
        std::printf("coop-localmenu: player %d's menu keeps the world behind it as its still (link tick %lld)\n", g_local.owner,
                    (long long) NetplayLinkTick());
    }
}

// coop-menubuffers: every 60 of a local menu's draws on its owner's copy, how many had its Items page's character built (the model
// MenuCharaPolyDraw steps and draws) and where its work area lies: inside the world's read_buffer (retail's, which the floor's own reads
// fill while the world runs on beside the menu) or outside it.
void LocalModelTally() {
    COOP_LOCAL_FN(log) static int draws = 0;
    COOP_LOCAL_FN(log) static int built = 0;

    draws++;
    built += MenuExTextureReadFlag == MENU_EX_TEX_READY && MenuExCashBuffer.base != nullptr ? 1 : 0;
    if (draws < 60) {
        return;
    }
    const auto          *read = reinterpret_cast<const unsigned char *>(read_buffer);
    const std::ptrdiff_t past = MenuExCashBuffer.base - read;
    const bool           inside = MenuExCashBuffer.base != nullptr && past >= 0 && past < std::ptrdiff_t{kSecondBufferQuads} * 16;

    std::fprintf(stderr, "coop-localmenu: player %d's menu character model built in %d of %d draws, chara %d, its work area %s the world's read buffer\n",
                 g_local.owner, built, draws, ItemMenuMode.chara, MenuExCashBuffer.base == nullptr ? "not set, so outside" : inside ? "inside" : "outside");
    draws = 0;
    built = 0;
}

// The local menu's way out the game's own way (ExitBattleMenu: the pad off the menu's stick mode, the bag's melt timer reset, the bag
// tidied and counted), when it ends from outside its step (its owner down, a split): inside the menu's writes, as its step's close is
// (coop-famA, coop-basereds: else on its copy alone, OUT OF SYNC), and in its owner's view, as its step is.
// coop-ghostfeather (Jep's v0.3 playtest 12-05: player 2's quick slot 1 showed a Dran's Feather she could not use): outside the view the
// tidy and count were the world's bag's (player 1's), and its changed word (the bag's size, count and quick slot 1's item) went out as the
// owner's write, applied in the owner's view: player 1's feather in her slot with none of it. DC_COOP_MUTATE=downclose_world_view (twin):
// outside the view, as before. unwritten: the old twin's name for writes outside the menu's.
void LocalMenuExit(const char *unwritten, bool exit) {
    LocalPad   pad;
    BodyScope  own(MenuSlot(g_local.owner)); // (coop-six5 M5)
    const bool view = !Mutated("downclose_world_view");

    if (view) {
        OwnerViewBegin(g_local.owner);
    }
    {
        std::optional<LocalWrites> writes;

        if (!Mutated(unwritten)) {
            writes.emplace(true);
        }
        if (exit) {
            CoopMenuHandHome(g_local.owner); // coop-forcedclose: before the way out counts the bag
            ExitBattleMenu(1);
        }
    }
    if (view) {
        OwnerViewEnd();
    }
}

int LocalGameLoop() {
    int open = 1;

    {
        WriteGuardMenu guard("LocalGameLoop step"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
        SoundOwner     sound(g_local.owner);
        DrawRng        rng;

        PlayerPadIn(g_local.pad, g_local.owner, g_local.before);
        LocalPad  pad;
        BodyScope own(MenuSlot(g_local.owner)); // (coop-six5 M5)
        g_stepping = g_local.owner;
        OwnerViewBegin(g_local.owner);
        ApartReviveViewBegin(g_local.owner); // coop-downrevive: the members played apart, as the Items page's Revival Powder may reach them
        {
            PartsWritesScope parts_writes(true); // coop-pt1108
            LocalWrites writes(true);
            TestMenuEscape(g_local.owner, g_local.ticks); // coop-localmenu 3d: the escape rows' hook, on the menu's own copy
            COOP_TEST_SWITCH(int, holder, TestEnvPlayer("DC_COOP_TEST_MENU_HOLD", 0)); // coop-forcedclose (at this run's seats)
            COOP_TEST_SWITCH(int, flier, TestEnvPlayer("DC_COOP_TEST_MENU_FLY", 0)); // (the same)
            if (holder == g_local.owner || flier == g_local.owner) {
                CoopTownMenuTestHoldHere(g_local.owner, flier == g_local.owner);
            }
            // coop-localmenu 3c test hook (DC_COOP_TEST_MENU_WRITE=<player>): at that player's menu's 30th tick its step adds 7
            // gilda, as a commit in the menu would write the party status.
            COOP_TEST_SWITCH(int, writer, TestEnvPlayer("DC_COOP_TEST_MENU_WRITE", 0)); // (at this run's seats)
            // coop-pt1106-lockup: DC_COOP_TEST_MENU_WRITE_LOCKSTEP=N: N ticks after the lockstep, not its 30th tick.
            COOP_TEST_SWITCH(int, write_after, TestEnvInt("DC_COOP_TEST_MENU_WRITE_LOCKSTEP", -1));
            const bool write_due = write_after >= 0 ? NetplayTestLockstepFrom() >= 0 && NetplayLinkTick() == NetplayTestLockstepFrom() + write_after : g_local.ticks == 30;

            // DC_COOP_TEST_MENU_EQUIP=<player>: at its 30th tick that player's menu equips the member's next weapon slot (a
            // Baselard put there first when the slot is empty), as the Weapons page's equip writes it.
            COOP_TEST_SWITCH(int, equipper, TestEnvPlayer("DC_COOP_TEST_MENU_EQUIP", 0)); // (at this run's seats)

            if (equipper == g_local.owner && g_local.ticks == 30 && UserStatus != nullptr) {
                const int member = UserStatus->cur_chara;
                const int next = (UserStatus->equipped_weapon_slot[member] + 1) % 2;

                if (UserStatus->chara_weapons[member][next].item_no <= 0) {
                    UserStatus->chara_weapons[member][next] = UserStatus->chara_weapons[member][UserStatus->equipped_weapon_slot[member]];
                    UserStatus->chara_weapons[member][next].item_no = (s16) (member == 0 ? ITEM_WEAPON_BASELARD : UserStatus->chara_weapons[member][next].item_no);
                }
                std::printf("coop-localmenu: test: player %d's menu equips slot %d (weapon %d)\n", g_local.owner, next,
                            (int) UserStatus->chara_weapons[member][next].item_no);
                UserStatus->equipped_weapon_slot[member] = (decltype(UserStatus->equipped_weapon_slot[member])) next;
            }
            // coop-six6 test hook (DC_COOP_TEST_MENU_USE=<player>:<item>[:<member>]): at its 30th tick that player's menu uses the item from the bag
            // in its view on the member it shows, as the Items page's drop on the portrait does (retail's ItemUseFunc, ITEM_USE_ON_CHARA,
            // then the bag's one taken), so its writes go out as the menu's own.
            if (static const char *use = TestEnv("DC_COOP_TEST_MENU_USE"); use != nullptr && std::atoi(use) == g_local.owner && g_local.ticks == 30 &&
                                                                          UserStatus != nullptr && std::strchr(use, ':') != nullptr) {
                const char *item_at = std::strchr(use, ':') + 1;
                const int   item = std::atoi(item_at);
                // (coop-downrevive: <player>:<item>:<member> uses it on that member instead, as the page's portrait does once turned to it)
                const char *member_at = std::strchr(item_at, ':');
                const int   member = member_at != nullptr ? std::atoi(member_at + 1) : (int) UserStatus->cur_chara;
                int       slot = -1;

                for (int i = 0; i < UserStatus->item_pack.num && i < 103 && slot < 0; i++) {
                    slot = UserStatus->item_pack.item[i] == item ? i : -1;
                }
                const int before = UserStatus->hp[member];
                const int result = slot >= 0 ? ItemUseFunc(UserStatus, item, member, ITEM_USE_ON_CHARA, nullptr) : -1;

                if (result > 0 && result < 4) {
                    UserStatus->item_pack.item[slot] = -1;
                    UserStatus->item_pack.item_vol[slot] = 0;
                }
                std::printf("coop-localmenu: test: player %d's menu uses item %d (bag slot %d) on member %d: result %d, life %d -> %d\n", g_local.owner, item,
                            slot, member, result, before, (int) UserStatus->hp[member]);
            }
            if (writer == g_local.owner && write_due && UserStatus != nullptr) {
                std::printf("coop-localmenu: test: player %d's menu adds 7 gilda (%d)\n", g_local.owner, (int) UserStatus->money);
                UserStatus->money = (u16) (UserStatus->money + 7);
            }
            {
                CoopPerfTimedPart part("the floor menu's step"); // coop-firstopen
                open = BattleMenuCursor();
            }
            // coop-six5 M5 test hook (DC_COOP_TEST_MENU_PICK=<player>:<member>): at its 30th tick that player's menu picks the member,
            // through the Members page's own hook (MenuCharaChange), as its Cross on a member does.
            // (coop-foldmenus: P:M,P:M,... each player's own pick)
            static const char *pick = TestEnv("DC_COOP_TEST_MENU_PICK");
            for (const char *at = pick; at != nullptr && g_local.ticks == 30 && UserStatus != nullptr; at = std::strchr(at, ','), at = at != nullptr ? at + 1 : nullptr) {
                int who = 0, wanted = -1;

                if (std::sscanf(at, "%d:%d", &who, &wanted) == 2 && TestSeatOf(who) == g_local.owner) { // (its player 2: the joiner, at its seat)
                    std::printf("coop-localmenu: test: player %d's menu picks member %d\n", g_local.owner, wanted);
                    MenuCharaChange(wanted);
                    break;
                }
            }
            // coop-downmenu: the ring of a downed player's menu comes up with its hand on the Move icon (the fifth: Items, Weapons,
            // Members, Atla, Move), the one page open to it, where retail's opening (BattleMenuAppear) puts it on Items.
            if (open != 0 && g_local.down_only && !g_local.down_cursor && BattleMenuFlag == BTLMENU_STATE_MAIN) {
                g_local.down_cursor = true;
                MenuSelect[1] = 4;
            }
            ApartReviveViewCheck(g_local.owner); // coop-downrevive: a powder used on one goes to its world; no write of its life here
        }
        ApartReviveViewEnd();
        OwnerViewEnd();
        g_stepping = 0;
    }
    g_local.ticks++;

    if (open == 0) {
        g_local.live = false;
        g_local.jump = MenuMapJumpMode;
        MenuMapJumpMode = 0; // every copy takes it from the close command
        std::printf("coop-localmenu: player %d's menu closes on their copy after %d ticks at page %d (map jump %d, still kept %d ticks)\n",
                    g_local.owner, g_local.ticks, MenuSelect[1], g_local.jump, g_local.stills);
        // coop-stabfix2: the camera its pages left (its own; under the twin the world's) beside the world's menu camera.
        const float *eye = g_local.camera.set ? g_local.camera.pos : MenuCamera.pos;

        std::printf("coop-localmenu: player %d's menu camera eye (%.0f %.0f %.0f), the world's (%.0f %.0f %.0f)\n", g_local.owner, eye[0], eye[1],
                    eye[2], MenuCamera.pos[0], MenuCamera.pos[1], MenuCamera.pos[2]);
        // coop-bigchest: a close inside the world's own task (his chest's presentation) leaves that task to run out its way.
        if (!CoopPlainPlay()) {
            std::printf("coop-localmenu: player %d's menu closed beside the world's task %#x\n", g_local.owner, (unsigned) gameTask);
        }
    }

    // The world, as every copy steps it (BtGameModeFlag stays play).
    const int result = WorldStep();

    // The owner went down in the world's step: the menu ends the game's own way (coop-deadstick: ExitBattleMenu, so the pad
    // leaves the menu's stick mode); its close command follows. DC_COOP_MUTATE=menudown: it stays (the lockstep menu's twin too).
    // (coop-menuresident: the owner's own down, whoever the game's player is: DownOf; it read the game's player's life for player 1 and
    // CurBody(), outside any scope, for the others. The twin menu_view_player_one: as before.)
    const bool down = !Mutated("menu_view_player_one") ? DownOf(coop::PlayerFromWire(g_local.owner)) : g_local.owner == 1 ? UserStatus != nullptr && UserStatus->hp[UserStatus->cur_chara] <= 0 : CurBody().down > 0;

    if (g_local.live && down && !g_local.down_only && !Mutated("menudown")) { // (coop-downmenu: a downed player's own menu stays)
        LocalMenuExit("menudown_writes_here", !Mutated("deadstick")); // (coop-famA's twin name: its writes outside, as before)
        g_local.live = false;
        g_local.jump = 0;
        std::printf("coop-fullmenu: player %d's menu closes: down (local, after %d ticks)\n", g_local.owner, g_local.ticks);
    }

    if (g_local.live) {
        WriteGuardMenu guard("LocalGameLoop draw"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
        SoundOwner     sound(g_local.owner);
        DrawRng        rng;
        LocalPad       pad;

        static const spRGBA kDim = {0x00, 0x00, 0x00, 0x50};

        KeepWorldStill();
        if (Mutated("menulook")) { // coop-swapmenulook: retail's dim (fade and all) comes with the menu's draw (MenuBackdrop)
            set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 512), (spRGBA *) &kDim, (spRGBA *) &kDim, (spRGBA *) &kDim, (spRGBA *) &kDim);
            MenuOldFillTrace(kDim.a);
        }
        BodyScope own(MenuSlot(g_local.owner)); // (coop-six5 M5)
        OwnerViewBegin(g_local.owner);
        MenuOverWorldDepth(g_local.owner);
        {
            PartsWritesScope parts_writes(false); // coop-pt1108
            LocalWrites writes(false); // the draw shows the menu's own edits too
            CoopPerfTimedPart part("the floor menu's draw"); // coop-firstopen
            BattleMenuDraw();
            LocalModelTally();
        }
        OwnerViewEnd();
    }
    if (g_local.ticks % 60 == 1) {
        std::printf("coop-localmenu: player %d's menu open %d ticks on their copy\n", g_local.owner, g_local.ticks);
        std::fflush(stdout);
    }
    return result;
}

void Draw() {
    const coop::MaybePlayer local = coop::LinkPlayer();
    bool first_here = FirstOpen() && ShownHere();
    bool second_here = g_second.live && local == coop::PlayerFromWire(g_second.owner);

    if (first_here || second_here) {
        // The menu's player sees the world without the HUD (slid away, as retail's menu opening does) and
        // dimmed under the menu. Only the drawing reads rogoY3 here; the step that moves it ran already.
        int hud = rogoY3;

        rogoY3 = -0x60;
        DunMainDraw();
        rogoY3 = hud;

        static const spRGBA kDim = {0x00, 0x00, 0x00, 0x50};

        if (Mutated("menulook")) {
            set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 512), (spRGBA *) &kDim, (spRGBA *) &kDim, (spRGBA *) &kDim, (spRGBA *) &kDim);
            MenuOldFillTrace(kDim.a);
        } else {
            MenuStillFromScreen(); // coop-swapmenulook: retail's dim comes with the menu's draw (MenuBackdrop)
        }
    } else {
        DunMainDraw();
    }

    // The same order on both copies, the first then the second (a menu's draw steps its state and the game's random
    // numbers, so an order that followed whose copy it is parted the copies; 2026-10-24). The hidden one goes to a
    // target nobody sees, so the order does not change what the screen shows.
    if (FirstOpen()) {
        DrawOne(g_full.owner, first_here);
    }
    if (g_second.live) {
        SecondIn();
        DrawOne(g_second.owner, second_here);
        SecondOut();
    }
}

// The other player's Triangle, half a second after the first menu opened (a tick count, the same on both copies;
// the first's pictures loading is not, 2026-10-24 desync): their own menu beside it. Linked
// play only (couch co-op has one screen); not while they are down, paused, away from the floor, or in the first menu's
// map jump (leaving the floor ends both). DC_COOP_MUTATE=menuboth_off: no second menu (the lock as before).
void TrySecondOpen() {
    int           other = g_full.owner == 1 ? 2 : 1;
    InputPadState pad{};

    if (!NetplayPlayerPad(coop::PlayerFromWire(other), pad)) {
        return;
    }

    std::uint16_t pressed = pad.buttons & ~g_second.prev_other;

    g_second.prev_other = pad.buttons;

    bool down = DownOf(coop::PlayerFromWire(other)); // (G2 round 3: coop_player's one rule, the resident's down or its body's)

    if (g_second.live || g_second.first_closed || (pressed & kInputTriangle) == 0 || coop::LinkPlayer().none() || Mutated("menuboth_off") ||
        down || PausePlayer(other) || (other != 1 && !CurBody().visible) || g_full.ticks < 30 || MenuMapJumpMode > 0) {
        return;
    }

    SoundOwner sound(other); // coop-menuse: the opening's sounds are hers (or his)

    g_second = SecondMenu{.prev_other = pad.buttons};
    g_second.owner = other;
    g_second.buffer = MenuSecondBuffer();
    g_second.pad = GamePad;
    g_second.pad.AutoRepeatOff();
    g_second.pad.MenuModeOff();
    g_second.before = pad;

    // Its globals start as the first's (the shared pictures' handles among them), then the game's own opening runs on
    // them with the second's blocks; its work buffer then takes the read_buffer part the opening put its pak in.
    if (!SecondShared()) {
        SaveMenu(g_second.first);
    }
    std::swap(GamePad, g_second.pad);
    OwnerViewBegin(other);

    s32 blocks[6] = {};

    std::copy(SecondBlocks(), SecondBlocks() + kSecondBlockCount, blocks);
    BattleMenuInit(blocks, BATTLE_MENU_MODE_DUNGEON);

    u_long128 *start = BtlMenuBufferSet(BATTLE_MENU_MODE_DUNGEON);
    u_long128 *base = MenuCalcBufAlignment(g_second.buffer);
    std::size_t used = (std::size_t) (BtlMenuReadBuf - start);

    std::memcpy(base, start, used * sizeof(u_long128));
    MenuMes.work_area = base + ((u_long128 *) MenuMes.work_area - start);
    BtlMenuReadBuf = base + used;
    OwnerViewEnd();
    std::swap(GamePad, g_second.pad);
    g_second.live = true;

    if (!SecondShared()) {
        SaveMenu(g_second.state);
        LoadMenu(g_second.first);
    }

    std::printf("coop-fullmenu: player %d's menu opens beside player %d's (%zu bytes of menu state each) at its tick %d\n", other, g_full.owner,
                MenuStateSize(), g_full.ticks);
}

// The second menu's tick: its step on its own pad and globals. Its close drops its blocks; the first's close (or the
// world's) waits for it.
// Test hook (coop-localfix, DC_COOP_TEST_MENU_ESCAPE=P): player P's menu, first or second, 60 ticks open, takes the map page's
// "escape this dungeon" (its paid way out: MenuMapJumpMode 1, as the page sets it); the test's Circle then closes it.
void TestMenuEscape(int owner, int ticks) {

    if (owner == 0 && ticks == 60) { // (the hook's unset value, 0: kept as it ran, an unowned menu meets it)
        MenuMapJumpMode = 1;
        std::printf("coop-fullmenu: test: player %d's menu takes the dungeon's escape\n", owner);
    }
}

void StepSecond() {
    if (!g_second.live) {
        return;
    }

    SoundOwner sound(g_second.owner); // coop-menuse

    SecondPadIn();
    SecondIn();
    TestMenuEscape(g_second.owner, g_second.ticks);
    OwnerViewBegin(g_second.owner);
    g_stepping = g_second.owner;
    int open = BattleMenuCursor();
    g_stepping = 0;
    OwnerViewEnd();
    int page = MenuSelect[1];
    const int jump = MenuMapJumpMode; // coop-localfix: its own "escape this dungeon", in its globals
    SecondOut();
    g_second.ticks++;

    if (open == 0) {
        g_second.live = false;
        g_second.escape = Mutated("second_escape_lost") ? 0 : jump;
        DeleteSecondBlocks();
        std::printf("coop-fullmenu: player %d's second menu closes after %d ticks at page %d\n", g_second.owner, g_second.ticks, page);
    }
}

// coop-scopecrash2 test hook (DC_COOP_TEST_POKE_AT_HANDOVER=<player>): as the roles hand this copy's game to that player while its menu is
// open (player 1's game closed: the drop's apart in place, before its menu's stay hands it back), a write of that menu's applies: status
// word 0 at the value it holds, so nothing changes but the poke's own reads. The v0.4 soak's seed 20261210401 met it as player 3's menu
// step sent a write in that window (its LINT in ApplyPoke); this sets the window's write at once, every run.
void TestPokeAtHandOver(const RoleChange &change) {
    COOP_TEST_SWITCH(int, player, TestEnvPlayer("DC_COOP_TEST_POKE_AT_HANDOVER", 0)); // (at this run's seats)

    if (player <= 0 || change.to != player || !g_local.live || g_local.owner != player || UserStatus == nullptr) {
        return;
    }
    NetCommand command;

    command.kind = kCmdPoke;
    command.b = 0;
    command.c = StatusWords()[0];
    std::fprintf(stderr, "coop-localmenu: test: player %d's menu write as the game passes to it (%s)\n", player, change.why);
    ApplyPoke(player, command, NetplayLinkTick());
}
COOP_ROLE_MOVER(test_handover_poke, TestPokeAtHandOver);
COOP_CONST(coop_role_mover_test_handover_poke, "the roles' mover's registration (code, not game state)");
