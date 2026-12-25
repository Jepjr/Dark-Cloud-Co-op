// coop_eventslots.cpp's part: the ponds. Included by coop_eventslots.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// A fisher's caught fish loading into the read buffer (BATTLE: LoadFileBG till its ReadBGSync), which LoadFish's LoadFile would
// write over: a slot's refill waits for it.
bool AnyFightLoading() {
    if (chara_fishing == ED_FISHING_BATTLE) { // (apart or alone: retail's own fishing, its set live)
        return true;
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (g_fishing[k].on && g_fish_state_now[k] == ED_FISHING_BATTLE) {
            return true;
        }
    }
    return false;
}

// At hook m (0 up): the fish goes for m's hook, or m's hook is right at it (BiteHook's reach). Test hook DC_COOP_TEST_POND_ONE_HOOK:
// every fisher's hook at every bite (two Crosses on one bite, without placing two hooks by hand).
bool AtHook(const Pond &p, int i, int m) {
    static const bool one = TestEnvOn("DC_COOP_TEST_POND_ONE_HOOK");

    if (p.recorded[m] < 0) {
        return false;
    }
    if (p.target[i] == m + 1 || one) {
        return true;
    }
    sceVu0FVECTOR at;

    const_cast<CFish &>(p.fish[i]).GetPosition(at);
    return std::hypot(p.hook[m][0] - at[0], p.hook[m][1] - at[1], p.hook[m][2] - at[2]) <= 1.0f;
}

void PondTrace(int j);

// Pond j's step, once a town tick, every copy alike: an empty slot's refill, then retail's FishingStepFish for each fish in the water,
// its food the nearest baited hook of the fishers who stepped this tick (no bait: the nearest hook, nothing found).
void PondStep(int j) {
    Pond      &p = g_ponds[j];
    const auto tick = g_pond_clock;

    if (p.stepped == tick) {
        return;
    }
    p.stepped = tick;
    for (int i = 0; i < p.num; i++) {
        CFish &fish = p.fish[i];

        if (fish.fish_kind >= 0) {
            continue;
        }
        if (Mutated("pond_refill_off")) { // (twin: a caught fish's slot stays empty, as retail's till the next read)
            continue;
        }
        if (p.refill[i] == 0) {
            p.refill[i] = kPondRefillTicks;
        } else if (--p.refill[i] == 0) {
            if (AnyFightLoading()) {
                p.refill[i] = 1;
                continue;
            }
            SlotLoad(j, i, FishingRollKind(p.spot), true);
            std::fprintf(stderr, "coop-pondfish: the pond %d's slot %d rolls a fresh fish (kind %d), %d ticks after it was caught, at link tick %lld\n", j, i, fish.fish_kind,
                         kPondRefillTicks, (long long) NetplayLinkTick());
        }
    }
    for (int i = 0; i < p.num; i++) {
        CFish &fish = p.fish[i];

        if (fish.fish_kind < 0 || fish.use_angle_model != 0) { // (a catch held up: its fisher's step steps it, as retail's)
            continue;
        }
        sceVu0FVECTOR at;

        fish.GetPosition(at);
        int by = 0;

        for (int pass = 0; by == 0 && pass < 2; pass++) {
            float best = 0.0f;

            for (int k = 0; k < coop::kMaxPlayers; k++) {
                if (p.recorded[k] != tick || (pass == 0 && p.food[k] < 0)) {
                    continue;
                }
                const float d = std::hypot(p.hook[k][0] - at[0], p.hook[k][1] - at[1], p.hook[k][2] - at[2]);

                if (by == 0 || d < best) {
                    by = k + 1;
                    best = d;
                }
            }
        }
        if (by == 0) {
            fish.SetFoodPos(-1, at, 0.0f);
        } else {
            fish.SetFoodPos(p.food[by - 1], p.hook[by - 1], p.food[by - 1] < 0 ? 0.0f : p.reach[by - 1]);
        }
        fish.Step();
        p.target[i] = by;
        if (p.line[i] != 0 && fish.action != FISH_ACTION_BATTLE && fish.action != FISH_ACTION_ANGLE && fish.use_angle_model == 0) {
            p.line[i] = 0; // (off the line: gone)
        }
    }
    PondTrace(j);
}

// Test hook (DC_COOP_TEST_POND_TRACE=1): every 30 link ticks each pond (each fish's kind, place, action, the hook it goes for and the
// line it is on), and this copy's frames that drew the ponds since the last line.
void PondTrace(int j) {
    static const bool on = TestEnvOn("DC_COOP_TEST_POND_TRACE");

    if (!on || NetplayLinkTick() % 30 != 0) {
        return;
    }
    const Pond &p = g_ponds[j];
    std::string fish;
    char        one[96];

    for (int i = 0; i < p.num; i++) {
        sceVu0FVECTOR at;

        const_cast<CFish &>(p.fish[i]).GetPosition(at);
        std::snprintf(one, sizeof one, "%s%d:%d@%.2f,%.2f/%d/%d/%d", i > 0 ? " " : "", i, p.fish[i].fish_kind, at[0], at[2], (int) p.fish[i].action, p.target[i],
                      p.line[i]);
        fish += one;
    }
    std::fprintf(stderr, "coop-pondfish: test: the pond %d (spot %d) at link tick %lld: %d fish [%s]\n", j, p.spot, (long long) NetplayLinkTick(), p.num, fish.c_str());
    if (j == 0) {
        std::fprintf(stderr, "coop-pondfish: test: the ponds drawn on player %d's copy by link tick %lld: %d frames in sight\n", coop::LinkPlayer().n(),
                     (long long) NetplayLinkTick(), g_pond_drawn_shown);
        g_pond_drawn_shown = 0;
    }
}

// Each fisher's catch drawn on this copy, said as it is put away (test hook DC_COOP_TEST_POND_TRACE).
void CatchDrawnSay(int k) {
    static const bool on = TestEnvOn("DC_COOP_TEST_POND_TRACE");

    if (g_catch_shown[k] + g_catch_hidden[k] > 0 && on) {
        std::fprintf(stderr, "coop-pondfish: test: player %d's catch (kind %d) drawn on player %d's copy: %d frames in sight, %d out of sight, by link tick %lld\n", k + 1,
                     g_catch_kind[k], coop::LinkPlayer().n(), g_catch_shown[k], g_catch_hidden[k], (long long) NetplayLinkTick());
    }
    g_catch_shown[k] = 0;
    g_catch_hidden[k] = 0;
    g_catch_kind[k] = -1;
}

// Every pond of the town on every screen (but each catch held up: its fisher's FishingDrawFish).
void PondsDraw() {
    if (!PondsHere()) {
        return;
    }
    for (int j = 0; j < kMostPonds; j++) {
        Pond &p = g_ponds[j];

        if (!p.on || p.map != MapNo) {
            continue;
        }
        TexManager.ReloadTexture(GetVif1Packet(), kPondBlock + j);
        for (int i = 0; i < p.num; i++) {
            if (p.fish[i].use_angle_model == 0) {
                p.fish[i].Draw();
            }
        }
        g_pond_drawn_shown++;
    }
}
} // namespace

// Each town tick (CoopEventSlotsAfterLive, CoopTownFishingModeStep), every copy alike: the town's ponds made as it loads (a load
// clears their texture blocks: made again), then stepped.
void CoopPondTick() {
    if (!PondsHere()) {
        return;
    }
    g_pond_clock++;
    int j = 0;

    for (int d = 0; d < static_cast<int>(std::size(kPondDefs)) && j < kMostPonds; d++) {
        if (kPondDefs[d].map != MapNo) {
            continue;
        }
        Pond &p = g_ponds[j];

        if (!(p.on && p.def == d && p.map == MapNo && BlockHolds(kPondBlock + j))) {
            if (p.on) {
                std::fprintf(stderr, "coop-pondfish: the pond %d (spot %d, map %d) goes with the town's load at link tick %lld\n", j, p.spot, p.map, (long long) NetplayLinkTick());
            }
            PondMake(j, d);
        }
        if (p.on) {
            PondStep(j);
        }
        j++;
    }
    for (; j < kMostPonds; j++) {
        g_ponds[j] = Pond{};
    }
}

// _LOAD_FISHING_DATA's fish (the fisher's set live): the board's pond, joined (its fish and count, its 8 slots; the fisher's own
// texture block kept for their catch: fish_texb + 1). False: retail's own roll (single-player, or no pond here).
bool CoopPondLoadFish(int spot, int slot) {
    if (!PondsOn() || !NetplayConfigured()) {
        return false;
    }
    const int k = PondFisher();

    for (int j = 0; j < kMostPonds; j++) {
        Pond &p = g_ponds[j];

        if (!p.on || p.map != MapNo || p.spot != spot) {
            continue;
        }
        Fish = p.fish;
        FishNum = p.num;
        FishSlots = kPondSlots;
        draw_under_water = 1;
        fish_texb = slot;
        p.recorded[k] = -1;
        g_pond_joined[k] = true;
        std::fprintf(stderr, "coop-pondfish: player %d's board joins the pond %d (spot %d): %d fish [%s] at link tick %lld\n", k + 1, j, spot, p.num, PondKinds(p).c_str(),
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
        return true;
    }
    return false;
}

bool CoopPondKeepsFish() {
    const int k = PondFisher();
    const bool joined = g_pond_joined[k];

    g_pond_joined[k] = false;
    return PondsOn() && (joined || PondOfFish(Fish) >= 0);
}

// The running fisher's fishing ends: the pond's fish stay; one on their line goes free.
bool CoopPondExit() {
    const int j = PondsOn() ? PondOfFish(Fish) : -1;

    if (j < 0) {
        return false;
    }
    Pond     &p = g_ponds[j];
    const int k = PondFisher();

    for (int i = 0; i < kPondSlots; i++) {
        if (p.line[i] == k + 1) {
            p.line[i] = 0;
            p.fish[i].action = FISH_ACTION_NONE;
            p.fish[i].move_mode = FISH_MOVE_UNSET;
            p.fish[i].use_angle_model = false;
        }
    }
    p.recorded[k] = -1;
    return true;
}

// This fish's nibble or bite is at the running fisher's hook (or it is on their line): retail's status, hook and catch see it.
bool CoopPondFishMine(int fish_no) {
    const int j = PondsOn() ? PondOfFish(Fish) : -1;

    if (j < 0 || fish_no < 0 || fish_no >= kPondSlots) {
        return true;
    }
    const Pond  &p = g_ponds[j];
    const CFish &f = p.fish[fish_no];
    const int    k = PondFisher();

    if (p.line[fish_no] != 0) {
        return p.line[fish_no] == k + 1;
    }
    if (f.action != FISH_ACTION_EAT_FOOD && f.action != FISH_ACTION_BITE_HOOK) {
        return false;
    }
    if (!AtHook(p, fish_no, k)) {
        return false;
    }
    for (int m = k + 1; Mutated("pond_tie_upper") && m < coop::kMaxPlayers; m++) {
        if (AtHook(p, fish_no, m)) {
            return false; // (the twin: the higher player's)
        }
    }
    return true;
}

bool CoopPondFishReset(int fish_no) {
    const int j = PondsOn() ? PondOfFish(Fish) : -1;

    if (j < 0 || fish_no < 0 || fish_no >= kPondSlots) {
        return true;
    }
    Pond &p = g_ponds[j];

    if (p.line[fish_no] != PondFisher() + 1) {
        return false;
    }
    p.line[fish_no] = 0;
    return true;
}

void CoopPondOnLine(int fish_no) {
    const int j = PondsOn() ? PondOfFish(Fish) : -1;

    if (j < 0 || fish_no < 0 || fish_no >= kPondSlots) {
        return;
    }
    const int k = PondFisher();

    g_ponds[j].line[fish_no] = k + 1;
    std::fprintf(stderr, "coop-pondfish: player %d hooks fish %d (kind %d) of the pond %d at link tick %lld\n", k + 1, fish_no, g_ponds[j].fish[fish_no].fish_kind, j,
                 (long long) NetplayLinkTick());
}

void CoopPondRecord(float *hook, int food, float radius) {
    const int j = PondsOn() ? PondOfFish(Fish) : -1;

    if (j < 0) {
        return;
    }
    Pond     &p = g_ponds[j];
    const int k = PondFisher();

    std::memcpy(p.hook[k], hook, sizeof p.hook[k]);
    p.food[k] = food;
    p.reach[k] = radius;
    p.recorded[k] = g_pond_clock + 1; // (this tick's: its CoopPondTick comes after the fishers' steps)
}

bool CoopPondSteps() {
    return PondsOn() && PondOfFish(Fish) >= 0;
}

bool CoopPondDrawsFish() {
    return PondsOn() && PondOfFish(Fish) >= 0;
}

// coop-fishline (fishing.cpp FishLineDraw draws a line only once it is stepped since FishLineInit: LineStepped): before player k's
// line's draws, their set swapped in. DC_COOP_MUTATE=fishline_draw_unstepped (twin): drawn before its first step, as before. Test
// line (DC_COOP_TEST_FISHBODY): a line not drawn, and for player 1 how far it stands from the fishing model's own tip as drawn now
// (Toan's drawn rod, retail's).
static void FishLineBeforeDraw(int k) {
    if (LineStepped != 0) {
        return;
    }
    if (Mutated("fishline_draw_unstepped")) {
        LineStepped = 1;
        return;
    }
    if (TestEnvOn("DC_COOP_TEST_FISHBODY")) { // (read each time: only on a frame a line is not drawn)
        float far = -1.0f;

        if (CFrame *sao = k == 0 && Chara != nullptr && Chara->frame != nullptr ? Chara->frame->SearchFrame((char *) "sao") : nullptr; sao != nullptr) {
            sceVu0FVECTOR origin = {0.0f, 0.0f, 0.0f, 1.0f}, at;

            sao->GetWorldPosition(at, origin);
            far = std::hypot(rod_top[0] - at[0], rod_top[1] - at[1], rod_top[2] - at[2]);
        }
        std::fprintf(stderr, "coop-fishline: test: p%d player %d's line not drawn: not stepped since it was set (%.4f from the fishing model's tip) at link tick %lld\n",
                     coop::LinkPlayer().n(), k + 1, far, (long long) NetplayLinkTick());
    }
}

// The sync check's read (netplay.cpp Checksum, in the town): each pond's slots (kind, action, place but a held catch's, the hook it
// goes for, its line, its refill).
std::uint32_t CoopPondHash() {
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (Pond &p : g_ponds) {
        if (!p.on) {
            continue;
        }
        const int head[3] = {p.def, p.map, p.num};

        h = Hash(reinterpret_cast<const unsigned char *>(head), sizeof head, h);
        h = Hash(reinterpret_cast<const unsigned char *>(p.line), sizeof p.line, h);
        h = Hash(reinterpret_cast<const unsigned char *>(p.target), sizeof p.target, h);
        h = Hash(reinterpret_cast<const unsigned char *>(p.refill), sizeof p.refill, h);
        for (int i = 0; i < p.num; i++) {
            CFish        &f = p.fish[i];
            const int     what[3] = {f.fish_kind, (int) f.action, (int) f.move_mode};
            sceVu0FVECTOR at = {};

            h = Hash(reinterpret_cast<const unsigned char *>(what), sizeof what, h);
            if (f.fish_kind >= 0 && f.use_angle_model == 0) {
                f.GetPosition(at);
                h = Hash(reinterpret_cast<const unsigned char *>(at), sizeof(float) * 3, h);
            }
        }
    }
    return static_cast<std::uint32_t>(h ^ (h >> 32));
}

// coop-fishhold (tests, DC_COOP_TEST_FISHBODY): where player k's catch held up stands for this frame's draw (its model's own place,
// as FishingDrawFish hangs it on the hook's frame), for the body's draw to hold to the drawn left hand.
static void CatchDrawnForTest(int k) {
    static const bool test = TestEnvOn("DC_COOP_TEST_FISHBODY");

    if (!test || AngleFish == nullptr || AngleFish->angle_model.frame == nullptr || HookFrame == nullptr) {
        return;
    }
    sceVu0FMATRIX hook;

    HookFrame->GetLWMatrix(hook); // (the fish's frame hangs at the hook's origin: its own place, 0)
    CoopFishCatchDrawnAt(k, hook[3]);
}

// The town's draw: each pond's fish on every screen (coop-pondfish); each fisher's catch held up (every screen), line and float
// (every screen), and with the pond_own twin their own fish (their own screen alone: drawn out of sight elsewhere, as they step as
// they draw). pass 0 under the water's surface, 1 over it, as retail's two draws. DC_COOP_MUTATE=fish_shown (twin, without a pond):
// the fish on every screen.
void CoopFishingDraw(int pass) {
    if (pass == 0) {
        PondsDraw();
    }
    if (!Together()) {
        return;
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (!g_fishing[k].on) {
            continue;
        }
        const int player_was = g_event_player;

        g_event_player = k + 1;
        FishSwap(k, false);
        FishLineBeforeDraw(k); // coop-fishline
        const int pond = PondOfFish(Fish); // coop-pondfish: their fish the pond's (PondsDraw, every screen)

        if (pass == 0 && pond >= 0) {
            CatchDrawnForTest(k);
            // Their catch held up, on every screen (the fisher's own pose and line with it). DC_COOP_MUTATE=catch_hidden (twin): theirs alone.
            if (AngleFish != nullptr) {
                const bool hidden = coop::LinkPlayer().n() != k + 1 && Mutated("catch_hidden") && HideBegin(k);

                FishingDrawFish();
                HideEnd(hidden);
                (hidden ? g_catch_hidden[k] : g_catch_shown[k])++;
                g_catch_kind[k] = AngleFish->fish_kind >= 0 ? AngleFish->fish_kind : g_catch_kind[k]; // (its kind goes as it is put away)
            } else {
                CatchDrawnSay(k);
            }
            g_fishing[k].frames_shown++; // (their fish, the pond's, in sight on this copy: the fishing trace's count)
            FishLineDraw(0);
        } else if (pass == 0) {
            CatchDrawnForTest(k);
            const bool hidden = coop::LinkPlayer().n() != k + 1 && !Mutated("fish_shown") && HideBegin(k);

            FishingDrawFish();
            HideEnd(hidden);
            (hidden ? g_fishing[k].frames_hidden : g_fishing[k].frames_shown)++;
            if (AngleFish != nullptr) {
                (hidden ? g_catch_hidden[k] : g_catch_shown[k])++;
                g_catch_kind[k] = AngleFish->fish_kind >= 0 ? AngleFish->fish_kind : g_catch_kind[k];
            } else {
                CatchDrawnSay(k);
            }
            FishLineDraw(0);
        } else {
            FishLineDraw(1);
            // Test hook (DC_COOP_TEST_FISH_TRACE): this copy draws player k's line and float this frame (coop-fishgone's row).
            COOP_TEST_SWITCH(bool, drawn_said, TestEnvOn("DC_COOP_TEST_FISH_TRACE"));

            if (drawn_said) {
                std::fprintf(stderr, "coop-eventslots: test: draws player %d's line and float at link tick %lld\n", k + 1, (long long) NetplayLinkTick());
            }
        }
        FishSwap(k, false);
        g_event_player = player_was;
    }
}

// coop-fishgone (Jep 12-08, the steps audit's S13 B): a player gone from the game (PlayerForget, on the lockstep's one tick on every copy
// that stays) while they fished or ran an own event in their parked slot. Nothing ended either: their fishing stayed on with no body to
// step, so their line and float hung over the water on every screen for good, a fish on their line stayed on it (nobody else's to
// catch), their hook was the pond's food still, and the time of day's scene counted them busy. Now their fishing and parked event end
// here as a session reset ends them, and the pond lets their fish go as their own quit does (CoopPondExit).
// DC_COOP_MUTATE=fisher_gone_kept (twin): left on, as before.
namespace {
extern bool g_sys_made[coop::kMaxPlayers]; // role: by_number (the message slots', below)
}
void CoopEventSlotsForget(int k) {
    if (k < 0 || k >= coop::kMaxPlayers || Mutated("fisher_gone_kept")) {
        return;
    }
    if (g_fishing[k].on || g_parked[k].on) {
        std::fprintf(stderr, "coop-eventslots: player %d is gone: their %s ends at link tick %lld\n", k + 1, g_fishing[k].on ? "fishing" : "parked event",
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    for (int j = 0; j < kMostPonds; j++) {
        Pond &p = g_ponds[j];

        for (int i = 0; i < kPondSlots; i++) {
            if (p.line[i] == k + 1) {
                p.line[i] = 0;
                p.fish[i].action = FISH_ACTION_NONE;
                p.fish[i].move_mode = FISH_MOVE_UNSET;
                p.fish[i].use_angle_model = false;
            }
            if (p.target[i] == k + 1) {
                p.target[i] = 0;
            }
        }
        p.recorded[k] = -1;
    }
    g_pond_joined[k] = false;
    g_parked[k].on = false;
    g_parked[k].queued = 0;
    g_fishing[k].on = false;
    g_fishing[k].holds = false; // (its set and window stay made, as after its own quit: a session reset makes them anew)
    g_buffers[k].valid = false;
    g_fish_state_now[k] = -1;
    // coop-staleperson: and their own message slot (a got-item message waiting for their Cross, the fishing's help bar): the next person in the seat
    // had it on their screen, held by it till a Cross. Made anew, cleared, at its next use. DC_COOP_MUTATE=gone_message_kept (twin): kept, as before.
    if (g_sys_made[k] && !Mutated("gone_message_kept")) {
        std::fprintf(stderr, "coop-eventslots: player %d is gone: their message slot goes at link tick %lld\n", k + 1, (long long) NetplayLinkTick());
        g_sys_made[k] = false;
    }
}

// coop-fishline (tests): where player k's fishing line is tied on (rod_top: FishLineStep puts its first point there before each of
// its 16 passes, the rod's tip it was given) and where its first point ends (each pass pulls it toward the next point, as retail's),
// whether it is drawn (FishLineDraw: stepped since it was set),
// their set swapped in and back out as CoopFishingDraw does. False when their line is not drawn (not together, not fishing).
bool CoopFishLineStartForTest(int k, float *tied, float *first, bool *drawn) {
    if (!Together() || k < 0 || k >= coop::kMaxPlayers || !g_fishing[k].on) {
        return false;
    }
    FishSwap(k, false);
    std::memcpy(tied, rod_top, 3 * sizeof(float));
    std::memcpy(first, point[0], 3 * sizeof(float));
    *drawn = LineStepped != 0 || Mutated("fishline_draw_unstepped"); // (as FishLineDraw decides, FishLineBeforeDraw's twin with it)
    FishSwap(k, false);
    return true;
}

// coop-roompickup (Jep's 12-09 playtest: player 2 could not talk to the mayor while player 1 went out of his house; coop-exittalk let a
// talk start and step beside player 1's door, coop-exittalk2 the room's item box): a room's scripted pickup (the mayor's closet, event 12), a
// talk's own event (its choice's, CoopTownHerTalkEnd) and a villager's talk that runs a script waited ~100 ticks for the room's next free step
// while a door out opened together, because the room has one script engine and starting one there (RunEvent: the room's event mode)
// ends the door's own mode. Now each starts in its player's parked slot (coop-eventslots, extended to rooms): the live engine and the
// door's mode go on, the slot's state is swapped in for its start and each step on every copy alike, its windows and camera on its
// player's copy alone. At the split the copy that leaves drops it; the copy that stays runs it on to its end, its player's body the
// game's player there (their skin) and its pad the game's (the link is down apart). DC_COOP_MUTATE=roompickup_held (twin): it waits, as before.
void DrawParked(int k); // (below)

namespace {
void RoomSlotDrop(int k, const char *why) {
    std::fprintf(stderr, "coop-eventslots: player %d's parked room event %d dropped on this copy (%s) at link tick %lld\n", k + 1, g_parked[k].event, why,
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
    g_parked[k].on = false;
    g_parked[k].room = false;
    g_parked[k].own_body = false;
}

// Apart on its player's copy: the slot's main character becomes the game's player (their skin stands in Toan's place there), as the
// room's own events have it.
void RoomSlotOwnBody(int k) {
    CCharacter    *main = Chara;
    CTexAnimeData *anime = EdEventInfo.main_texture_animation;
    const int      count = EdEventInfo.main_texture_animation_count;

    Swap(k);
    CCharacter *const was = EdEventInfo.main_character;

    EdEventInfo.main_character = main;
    EdEventInfo.main_texture_animation = anime;
    EdEventInfo.main_texture_animation_count = count;
    Swap(k);
    // (the game's player takes the body's place and pose: where the event put it, and its motion as far as it has played, which the
    // script's waits read)
    if (was != nullptr && main != nullptr && was != main && was->frame != nullptr && main->frame != nullptr) {
        sceVu0FVECTOR at;
        sceVu0FVECTOR turned;
        int           index = -1;

        was->GetPosition(at);
        was->GetRotation(turned);
        main->SetPosition(at);
        main->frame->SetPosition(at);
        main->SetRotation(turned[0], turned[1], turned[2]);
        main->frame->SetRotation(turned[0], turned[1], turned[2]);
        main->motion_no = was->motion_no;
        main->motion_speed = was->motion_speed;
        tagMOTION_TYPE *const from = was->GetMotionParam(was->motion_no, &index, nullptr, nullptr, nullptr);
        tagMOTION_TYPE *const to = main->GetMotionParam(was->motion_no, &index, nullptr, nullptr, nullptr);

        if (from != nullptr && to != nullptr) {
            to->state = from->state;
        }
    }
    g_parked[k].own_body = true;
    std::fprintf(stderr, "coop-eventslots: player %d's parked room event %d goes on on their own copy (the pair split) at link tick %lld\n", k + 1,
                 g_parked[k].event, (long long) NetplayLinkTick());
    std::fflush(stderr);
}
} // namespace

// The room's Cross or talk end of player k (0 up) beside the room's door mode, every copy on one tick: event starts in their parked slot.
// villager: a villager's talk script (its talk set up first, as the room's talk start). 1: it runs; 0: it ran to its end at its start;
// -1: not started (a talk script that went straight to its talk: retail's talk takes it).
int CoopEventSlotsRoomStart(int k, int event, int villager) {
    if (k < 0 || k >= coop::kMaxPlayers || g_parked[k].on || g_fishing[k].on || EdInteriorFlag == 0) {
        return -1;
    }
    int answer = 0;

    if (Start(k, event, false, villager, &answer)) {
        return 1;
    }
    g_parked[k].room = false;
    return villager >= 0 && answer == ED_EVENT_RETURN_TALK ? -1 : 0;
}

bool CoopEventSlotsRoomParked(int k) {
    return k >= 0 && k < coop::kMaxPlayers && g_parked[k].on && g_parked[k].room;
}

// The room's script runs a room slot's event now (its _INITIALIZE keeps the room's people: the live room's, CoopTownRoomKeepsPeople).
bool CoopEventSlotsRoomStepping() {
    return g_stepping > 0 && g_parked[g_stepping - 1].room;
}

// Each room step (CoopTownInteriorStep), every copy: the room's slots step, together on every copy; apart on their player's copy alone.
void CoopEventSlotsRoomStep() {
    if (EdInteriorFlag == 0) {
        return;
    }
    const bool together = Together();
    const int  own = coop::OwnPlayer().slot_or(-1);

    for (const coop::PlayerNum p : coop::Players()) {
        const int k = p.slot();
        Parked   &slot = g_parked[k];

        if (!slot.on || !slot.room) {
            continue;
        }
        // coop-parkedjoin: its player's copy out of the lockstep to catch up (a drop or a quit ends it by CoopEventSlotsForget): nobody's pad reaches
        // it here any more, and their own copy goes on with it.
        if (together && !NetplayInCopySet(p)) {
            RoomSlotDrop(k, "its player's copy is out of the lockstep");
            continue;
        }
        if (together) {
            Step(k);
            continue;
        }
        if (k != own) {
            RoomSlotDrop(k, "the pair split, its player's copy runs it");
            continue;
        }
        if (!slot.own_body) {
            RoomSlotOwnBody(k);
        }
        slot.pad = GamePad; // (apart the game's pad is this copy's own player's)
        Step(k, true);
    }
}

// The room's draw (every copy): each room slot's sprites, windows and fade, shown on its player's copy alone.
void CoopEventSlotsRoomDraw() {
    if (EdInteriorFlag == 0) {
        return;
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (g_parked[k].on && g_parked[k].room) {
            DrawParked(k);
        }
    }
}

// editloop's event mode (after the live event's step) and the town's walk, every copy alike: the live own event's end (the town's
// buffers back), parked starts and steps.
void CoopEventSlotsAfterLive() {
    CoopPondTick(); // coop-pondfish: the town's ponds, every copy (after every fisher's step this tick)
    for (int k = 0; k < coop::kMaxPlayers; k++) { // coop-roompickup: a room's slot is the room's (its script and people): none outside it
        if (g_parked[k].on && g_parked[k].room) {
            RoomSlotDrop(k, "out of the room");
        }
    }
    if (g_live_own != 0 && CoopTownOwnTownEvent() != g_live_own) { // (the live own event ended: before anything else this tick)
        const int k = g_live_own - 1;

        OwnEventEnds(k, true);
        g_live_own = 0;
        // Test hook (DC_COOP_TEST_FISH_TRACE): a fisher's fish against the town's villager buffer as their board ends (the villagers
        // load there again at the period's change: inside, they are written over, the crash x-eventslots fishclock guards).
        if (static const bool on = TestEnvOn("DC_COOP_TEST_FISH_TRACE"); on && g_fishing[k].on) {
            FishSwap(k, false);
            const auto *fish = reinterpret_cast<const unsigned char *>(Fish);
            const auto *from = EdVillagerBuffer.base;
            const bool  inside = fish != nullptr && from != nullptr && fish >= from && fish < from + static_cast<std::ptrdiff_t>(EdVillagerBuffer.limit) * 16;

            FishSwap(k, false);
            std::fprintf(stderr, "coop-eventslots: test: player %d's fish lie %s the town's villager buffer at link tick %lld\n", k + 1, inside ? "INSIDE" : "outside",
                         (long long) NetplayLinkTick());
        }
    }
    if (!Together() || EdInteriorFlag != 0 || Mutated("eventslots_off")) {
        for (Parked &slot : g_parked) {
            slot.cross_was = false;
        }
        ClipsOver(Together() && EdInteriorFlag == 0); // coop-dayhouses
        return;
    }
    const int live = CoopTownOwnTownEvent(); // (the live engine's own event's player, 1 up; 0 none or a shared one)

    // Test hook (DC_COOP_TEST_FISH_TRACE): the fishing points as each player has them, on each change (their own, or the party's pool).
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_FISH_TRACE"); trace) {
        COOP_LOCAL_FN(log) static int said[2] = {-1, -1};
        const int  now[2] = {coop::FishPointsOf(0), coop::FishPointsOf(1)};

        if (now[0] != said[0] || now[1] != said[1]) {
            said[0] = now[0];
            said[1] = now[1];
            std::fprintf(stderr, "coop-eventslots: test: fishing points: player 1 %d, player 2 %d (%s) at link tick %lld\n", now[0], now[1],
                         coop::FishingPerPlayer() ? "each player's" : "the party's", (long long) NetplayLinkTick());
        }
    }

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (g_parked[k].on) {
            Step(k);
            continue;
        }
        if (g_parked[k].queued > 0) {
            const int event = g_parked[k].queued;

            g_parked[k].queued = 0;
            Start(k, event);
            continue;
        }
        // A Cross on a tick with nothing live, when the other's Cross took the board that tick (their walk asked first, x-town-sign
        // bothpress): theirs starts at this step, as it would have beside a running one.
        const bool pressed = CrossPressed(k);
        const bool tie = !pressed && g_parked[k].pressed == NetplayLinkTick() - 1;

        if (pressed && live == 0) {
            g_parked[k].pressed = NetplayLinkTick();
        }
        if (!(pressed || tie) || live == 0 || live == k + 1 || g_fishing[k].on || coop::PlayerInMenu(k + 1) || CoopDayTransHoldsPlayer(k + 1)) { // (coop-daytrans: nor while they watch the time of day's scene)
            continue;
        }
        if (const int event = CoopTownPlayerEventAt(k); event > 0) {
            Start(k, event, tie && !pressed);
        }
    }
    ClipsOver(true); // coop-dayhouses: a clip point whose scenes are over goes
}

// Player k's parked event's sprites, windows and fade from its slot, shown on its player's copy alone.
void DrawParked(int k) {
    const bool hidden = HideBegin(k, g_parked[k].room);

    (hidden ? g_parked[k].frames_hidden : g_parked[k].frames_shown)++;
    {
        SlotIn in(k, false);

        EdEventSpriteDraw();
        TexManager.ReloadTexture(Vif1Packet, EditMes1.tex_block);
        EditMes1.DrawMesWin();
        EditEventMes1.DrawMesWin();
        EdFadeInOut();
    }
    HideEnd(hidden);
}

// The town's draw (every copy): each parked event's sprites, windows and fade from its slot, and each fisher's catch window,
// shown on its player's copy alone. DC_COOP_MUTATE=parked_shown (twin): on every copy.
void CoopEventSlotsDraw() {
    CoopDayTransDraw(); // coop-daytrans: the time of day's scene from its world slot
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (g_fishing[k].on && Together()) {
            const bool hidden = HideBegin(k);

            FishSwap(k, true);
            TexManager.ReloadTexture(Vif1Packet, EditMes1.tex_block);
            EditMes1.DrawMesWin();
            FishSwap(k, true);
            HideEnd(hidden);
        }
        if (g_parked[k].on && !g_parked[k].room) {
            DrawParked(k);
        }
    }
}

// This copy's player's parked event: the frame drawn from its camera.
bool CoopEventSlotsView(float (*view)[4], float *eye) {
    // (coop-roompickup: in a room, its own slot's alone; apart, the link down, this copy's own player kept through it)
    const int k = EdInteriorFlag != 0 ? coop::OwnPlayer().slot_or(-1) : coop::LinkPlayer().slot_or(-1);

    if (k < 0 || k >= coop::kMaxPlayers || !g_parked[k].on || g_parked[k].room != (EdInteriorFlag != 0)) {
        return false;
    }
    SlotCamera(k)->GetCameraMatrix(view);
    SlotCamera(k)->GetPos(eye);
    CoopSceneCamera(SlotCamera(k)); // coop-closetcam
    // coop-owed1112 (x-eventslots-both reads it; twin parked_view_walk): once a parked event, its first frame from its camera.
    if (static int said_event = -1; said_event != g_parked[k].event) {
        said_event = g_parked[k].event;
        std::fprintf(stderr, "coop-eventslots: player %d's copy draws their parked event %d from its own camera (link tick %lld)\n", k + 1, g_parked[k].event,
                     (long long) NetplayLinkTick());
    }
    return true;
}

// coop-signcircle (Jep's v0.2 rc4 playtest: "you should be able to close the fishing sign menu with Circle"): the sign's choice window (the
// town's map event 11: Fish, Exchange, Records, Cancel) is the event script's own loop (_SET_MES_CURSOR with the row, _GET_APAD, _GET_PADDOWN each
// tick) and tests Cross, Up and Down only; Circle did nothing there (retail's script is the same: its exchange and record pages take Circle,
// the choice never did). A Circle pressed while the window is up now does what the player means by it: the script is fed Down presses to its
// last row (Cancel) and then a Cross, so it closes its window and ends its event as its own Cancel does (the same Circle is taken out of the
// pad, so nothing else answers it). The pad is the running event's own (the game's, or the player's the event carries), so it is every
// player's alike, alone or linked, and each player's progress is a slot of its own.
// DC_COOP_MUTATE=sign_circle_off (twin): Circle ignored, as before.
namespace {
constexpr int kSignEvent = 11;
constexpr int kSignCancelRow = 3;
constexpr int kExtPadDownId = 1;     // _GET_PADDOWN
constexpr int kExtMesCursorId = 199; // _SET_MES_CURSOR (window, row)

struct SignCircle {
    long long seen = -1000; // the link tick of the choice's last cursor call
    int       row = 0;
    bool      closing = false;
};
SignCircle g_sign_circle[coop::kMaxPlayers];
COOP_SHARED(g_sign_circle);

void SignCircleExt(int index, const RS_STACKDATA *args, int count) {
    if (EdEventInfo.event_no != kSignEvent || MapNo != 0 || !CoopTownPlayerEventIsMap(kSignEvent)) {
        return;
    }
    const int player = CoopTownEventPadPlayer();

    if (player < 1 || player > coop::kMaxPlayers) {
        return;
    }
    SignCircle     &mine = g_sign_circle[player - 1];
    const long long now = NetplayLinkTick();

    if (index == kExtMesCursorId && count >= 2) {
        mine.seen = now;
        mine.row = args[1].i;
        return;
    }
    if (index != kExtPadDownId || now - mine.seen > 1 || Mutated("sign_circle_off")) {
        if (index == kExtPadDownId) {
            mine.closing = false;
        }
        return;
    }
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&GamePad); // pad[0], pad[1], previous_pad[0], previous_pad[1]
    int      &down = data[0].input.status.button;
    int      &was = data[2].input.status.button;

    if ((down & ~was & PAD_CIRCLE) != 0 && !mine.closing) {
        mine.closing = true;
        std::fprintf(stderr, "coop-signcircle: player %d's Circle closes the fishing sign's menu from row %d at link tick %lld\n", player, mine.row, (long long) now);
    }
    if (!mine.closing) {
        return;
    }
    down &= ~PAD_CIRCLE;
    if (mine.row != kSignCancelRow) {
        down |= PAD_DOWN;
        was &= ~PAD_DOWN;
    } else {
        down |= PAD_CROSS;
        was &= ~PAD_CROSS;
        mine.closing = false;
    }
}
} // namespace

// Test hook (DC_COOP_TEST_EXT_TRACE=1): every ext call of the town's event script, with its id and first arguments (an int as
// itself, a float as f<value>, a string quoted), on stderr: which retail state a running event touches.
void CoopScriptExtTrace(const void *script, int index, const RS_STACKDATA *args, int count) {
    static const bool on = TestEnvOn("DC_COOP_TEST_EXT_TRACE");

    if (script == &EdEventScript) {
        SignCircleExt(index, args, count);
    }
    if (!on || script != &EdEventScript) {
        return;
    }
    char text[256];
    int  at = 0;

    for (int i = 0; i < count && i < 5 && at < (int) sizeof text - 48; i++) {
        const RS_STACKDATA &arg = args[i];

        if (arg.type == 2 && arg.s != nullptr) { // (RS_STR)
            at += std::snprintf(text + at, sizeof text - at, " '%.24s'", arg.s);
        } else if (arg.type == 1) { // (RS_FLOAT)
            at += std::snprintf(text + at, sizeof text - at, " f%.2f", arg.f);
        } else {
            at += std::snprintf(text + at, sizeof text - at, " %d", arg.i);
        }
    }
    text[at] = '\0';
    std::fprintf(stderr, "coop-eventslots: test: ext %d (%d args)%s at link tick %lld\n", index, count, text, (long long) NetplayLinkTick());
}

namespace {
// x made again as a static of its type is at boot: its bytes zeroed, then its constructor (a shared block is trivially copyable, so
// trivially destroyed: nothing to end first).
template <class T> void AsBooted(T &x) {
    static_assert(std::is_trivially_copyable_v<T>);
    std::memset(static_cast<void *>(&x), 0, sizeof x);
    ::new (static_cast<void *>(&x)) T();
}
extern bool g_sys_made[coop::kMaxPlayers]; // role: by_number (the message slots', below)
void        EntriesReset();                   // (the event entries', below)
} // namespace

// A session reset (a resync: the host's state taken, the zone loaded again): as every talk and her room event (TownResetForSession),
// every parked event and every player's fishing end; the zone's load makes the bodies, windows and pictures they pointed at anew.
void CoopEventSlotsSessionReset() {
    bool any = g_live_own != 0;

    // R2 (Jep 11-27, test_join's a_dropped_player_comes_back under the registry's sum): a resync carries the save, not these
    // blocks, and each copy came to it by its own history (the host's first session, the joiner fresh), so whatever the reset leaves
    // stays apart: a parked slot's pad (the GamePad its last step swapped out), each player's message slot made (g_sys_made: made
    // again from the live one, cleared, at its next use) and the ponds' clock (every pond ends here; a new one counts from 0).
    // The session starts from the same values on every copy. DC_COOP_MUTATE=session_reset_partial (twin): left, as before.
    const bool whole = !Mutated("session_reset_partial");

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        any = any || g_parked[k].on || g_fishing[k].on;
        if (whole) {
            const int hidden = g_parked[k].frames_hidden, shown = g_parked[k].frames_shown; // (this copy's draw counts: its test lines')

            g_parked[k] = Parked{};
            g_parked[k].frames_hidden = hidden, g_parked[k].frames_shown = shown;
            g_sys_made[k] = false;
            // R3 lane C (Jep, 11-28, test_pondfish's rejoin: his copy's fishing record against her fresh copy's, OUT OF SYNC at 60 and
            // again after the resync it asked): each player's fishing and own-event records made fresh too, not their flags alone: the
            // fishing's set, step count and pad, the event buffers, the clip point, the sign's choice and the fishing step face.
            // Each made as a static is at boot, in zeroed bytes (AsBooted): a temporary's copy carries its stack's bytes (an event
            // buffer's CDataAlloc2(-1) leaves its pointers unset; padding), each copy's own (test_sixsplit's seat-3 join, g_buffers).
            const int fish_hidden = g_fishing[k].frames_hidden, fish_shown = g_fishing[k].frames_shown; // (this copy's draw counts)

            AsBooted(g_fishing[k]);
            g_fishing[k].frames_hidden = fish_hidden, g_fishing[k].frames_shown = fish_shown;
            AsBooted(g_buffers[k]);
            // (wr-rawarena: the parked slot's own allocator and camera with it, as at boot: Parked{} above makes its camera anew at its
            // next event (camera_made), and nothing reset them: a slot's leftovers went through a resync as each copy had them, OUT OF
            // SYNC at every compare. DC_COOP_MUTATE=sum_blocks_kept (twin): kept, as before.)
            if (!Mutated("sum_blocks_kept")) {
                std::memset(static_cast<void *>(&g_parked_alloc[k]), 0, sizeof g_parked_alloc[k]);
                ::new (static_cast<void *>(&g_parked_alloc[k])) CDataAlloc2<1>(-1);
                std::memset(g_parked_camera[k], 0, sizeof g_parked_camera[k]);
            }
            AsBooted(g_clip[k]);
            AsBooted(g_sign_circle[k]);
            g_fish_state_now[k] = -1;
        }
        g_parked[k].on = false;
        g_parked[k].queued = 0;
        g_fishing[k].on = false;
        g_fishing[k].set_made = false;
        g_fishing[k].window_made = false;
        g_buffers[k].valid = false;
    }
    g_live_own = 0;
    g_live_in = 0;
    g_event_player = 0;
    g_stepping = 0;
    if (whole && !Mutated("sum_blocks_kept")) { // (wr-rawarena: the town's buffers a live own event saved, as at boot: no own event runs now)
        AsBooted(g_town_buffers);
    }
    for (int j = 0; j < kMostPonds; j++) { // coop-pondfish: the zone loads again, its texture blocks with it
        if (g_ponds[j].on) {
            std::fprintf(stderr, "coop-pondfish: the session reset ends the pond %d at link tick %lld\n", j, (long long) NetplayLinkTick());
        }
        g_ponds[j] = Pond{}; // (v04-carrylint: one not on too: nothing of a pond stays through a resync)
    }
    if (whole) {
        g_pond_clock = 0;
        EntriesReset(); // (every fishing ends here: a new one's event keeps its start anew)
    }
    if (g_world.on) { // coop-daytrans: the zone loads again (its villagers with it)
        std::fprintf(stderr, "coop-daytrans: the session reset ends the time of day's event in its world slot at link tick %lld\n", (long long) NetplayLinkTick());
    }
    // (v04-carrylint: the whole slot as at boot, not on and late alone: its sum reads its ticks, steps, watchers, map and clock while it is
    // off too, and what a copy's last time of day left went through a resync as each copy had it. Its camera is made anew at its next
    // event (camera_made), as a parked slot's. DC_COOP_MUTATE=sum_blocks_kept (twin): on and late alone, as before.)
    if (whole && !Mutated("sum_blocks_kept")) {
        AsBooted(g_world);
    }
    g_world.on = false;
    for (int i = 0; i < 10; i++) {
        g_world.late[i] = false;
    }
    if (any) {
        std::fprintf(stderr, "coop-eventslots: the session reset ends every parked event and every player's fishing (the zone loads again) at link tick %lld\n",
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
}

// A state set put back (a merge's or a file's): each parked event's main character is its player's body here (another copy's heap
// address otherwise: the second walker's body is this copy's own allocation).
void CoopEventSlotsApplied() {
    if (!Ranges()) {
        return;
    }
    if (g_world.on) { // coop-daytrans: the world slot's main character (the game's player, as retail's 0x84 has it) is this copy's
        for (int i = 0; i < g_range_count; i++) {
            if (g_ranges[i].at == static_cast<void *>(&EdEventInfo)) {
                reinterpret_cast<ED_EVENT_INFO *>(g_world_bytes + g_ranges[i].offset)->main_character = CoopTownPlayerBody(0, nullptr, nullptr);
            }
        }
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (!g_parked[k].on) {
            continue;
        }
        CTexAnimeData *anime = nullptr;
        int            anime_count = 0;
        CCharacter    *body = CoopTownPlayerBody(k, &anime, &anime_count);

        for (int i = 0; i < g_range_count; i++) {
            if (g_ranges[i].at != static_cast<void *>(&EdEventInfo)) {
                continue;
            }
            auto *info = reinterpret_cast<ED_EVENT_INFO *>(g_slot_bytes[k] + g_ranges[i].offset);

            info->main_character = body;
            if (anime != nullptr) {
                info->main_texture_animation = anime;
                info->main_texture_animation_count = anime_count;
            }
        }
        std::fprintf(stderr, "coop-eventslots: the state set brings player %d's parked event %d: its main character their body here\n", k + 1, g_parked[k].event);
    }
}

// coop-eventslots (11-11, from pt1111d: the town's system messages were one global slot, so two players' box and gate messages
// overwrote each other, and any player's message stood the game's walker, whose key lock reads the one message): each player's own
// system message and help bar in a slot of their own (sysmes.cpp SysMesStateRanges, edit.cpp EdSysMesStateRanges, the owner's
// tag). The game's player's are the live ones; another player's are exchanged in around what makes them (SetSystemMes for them,
// their own event's or fishing's steps), their step and their draw (shown on their copy alone). Each player's key lock reads their
// own message. Linked and together only; apart or alone, retail's one message.
namespace {
constexpr std::size_t kSysBytes = 128 * 1024;
Range                 g_sys_ranges[32] = {};
COOP_LOCAL(g_sys_ranges, "the message set's ranges: a cache of this copy's addresses, made at its first use (SysRanges)");
int                   g_sys_range_count = 0;
COOP_LOCAL(g_sys_range_count, "the message set's ranges' count (a cache, SysRanges)");
std::size_t           g_sys_range_bytes = 0;
COOP_LOCAL(g_sys_range_bytes, "the message set's ranges' bytes (a cache, SysRanges)");
alignas(16) unsigned char g_sys_slot[coop::kMaxPlayers][kSysBytes];
COOP_SHARED(g_sys_slot);
bool g_sys_made[coop::kMaxPlayers] = {};
COOP_SHARED(g_sys_made);
int  g_sys_live = 1;        // whose slot is live now (1 up; the game's player's at rest)
COOP_SHARED(g_sys_live);
bool g_sys_others = false;  // stepping or drawing another player's slot (the hooks in EdSystemMesStep/Draw then do nothing)
COOP_SHARED(g_sys_others);
int  g_sys_hidden_frames[coop::kMaxPlayers] = {};
COOP_LOCAL(g_sys_hidden_frames, "this copy's draw counts (a test's line)");
int  g_sys_shown_frames[coop::kMaxPlayers] = {};
COOP_LOCAL(g_sys_shown_frames, "this copy's draw counts (a test's line)");

void AddSysRange(void *at, std::size_t bytes, const char *name, void *) {
    if (g_sys_range_count >= 32 || g_sys_range_bytes + bytes > kSysBytes) {
        std::fprintf(stderr, "coop-eventslots: the message set does not fit (%d ranges, %zu + %zu bytes, at %s)\n", g_sys_range_count, g_sys_range_bytes, bytes, name);
        std::fflush(stderr);
        std::abort();
    }
    g_sys_ranges[g_sys_range_count++] = {at, bytes, name, g_sys_range_bytes};
    g_sys_range_bytes += (bytes + 15) & ~static_cast<std::size_t>(15);
}

void SysRanges() {
    if (g_sys_range_count > 0) {
        return;
    }
    SysMesStateRanges(AddSysRange, nullptr);
    EdSysMesStateRanges(AddSysRange, nullptr);
    coop::MessageTagRanges(AddSysRange, nullptr);
    std::fprintf(stderr, "coop-eventslots: the message set: %d ranges, %zu bytes a player\n", g_sys_range_count, g_sys_range_bytes);
}

// Player p's (2 up) slot exchanged with the live one; a slot never used starts as the live one cleared (no message up).
void SysSwap(int p) {
    SysRanges();
    unsigned char *slot = g_sys_slot[p - 1];

    if (!g_sys_made[p - 1]) {
        for (int i = 0; i < g_sys_range_count; i++) {
            std::memcpy(slot + g_sys_ranges[i].offset, g_sys_ranges[i].at, g_sys_ranges[i].bytes);
        }
        g_sys_made[p - 1] = true;
        for (int i = 0; i < g_sys_range_count; i++) {
            SwapBytes(g_sys_ranges[i].at, slot + g_sys_ranges[i].offset, g_sys_ranges[i].bytes);
        }
        EdClearSystemMes();
        coop::MessageTagClear();
        for (int i = 0; i < g_sys_range_count; i++) {
            SwapBytes(g_sys_ranges[i].at, slot + g_sys_ranges[i].offset, g_sys_ranges[i].bytes);
        }
    }
    for (int i = 0; i < g_sys_range_count; i++) {
        SwapBytes(g_sys_ranges[i].at, slot + g_sys_ranges[i].offset, g_sys_ranges[i].bytes);
    }
}

// Player's (1 up) slot live; returns a token for SysOut (0: nothing changed).
int SysIn(int player) {
    // (the town and its rooms alone: a floor steps and draws the one message, its own rule for whose it is: coop_message)
    if (player <= 1 || player > coop::kMaxPlayers || player == g_sys_live || mode != 2 || !Together()) {
        return 0;
    }
    const int was = g_sys_live;

    if (was != 1) {
        SysSwap(was);
    }
    SysSwap(player);
    g_sys_live = player;
    return was;
}

void SysOut(int token) {
    if (token == 0) {
        return;
    }
    SysSwap(g_sys_live);
    g_sys_live = 1;
    if (token != 1) {
        SysSwap(token);
        g_sys_live = token;
    }
}

// Test hook (DC_COOP_TEST_SYSMES=<tick>): on that link tick a got-item message that waits for its owner's Cross for each of the
// first two players, on every copy; then each change of a player's message (up, gone) and of the game's walker's key lock, with
// the frames this copy drew each player's own message out of sight and shown, and where the game's player stands.
void SysMesForTest() {
    static const char *spec = TestEnv("DC_COOP_TEST_SYSMES");
    COOP_LOCAL_FN(test) static int         up_said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    COOP_LOCAL_FN(test) static int         lock_said = -1;

    if (spec == nullptr || !Together() || EdInteriorFlag != 0) {
        return;
    }
    if (NetplayLinkTick() == std::atoll(spec)) {
        for (const coop::PlayerNum player_p : coop::Players()) { // (coop-sixlintdown: every player in the game, players 1 and 2 alone before)
            const int p = coop::PlayerToWire(player_p); // (the slots' and the town's int entries: by number)

            if (p >= 2 && !coop::BodySlotPlays(coop::BodySlotOf(p))) {
                continue;
            }
            coop::MessageBy by(p);
            ItemGetMes(ITEM_PRICKLY, -1, 2, 1);
        }
        std::fprintf(stderr, "coop-eventslots: test: a got-item message waiting for a Cross set for every player at link tick %lld\n", (long long) NetplayLinkTick());
    }
    sceVu0FVECTOR toan = {};
    sceVu0FVECTOR her = {};
    CCharacter   *partner_body = CoopTownPlayerBody(1, nullptr, nullptr);

    if (Chara != nullptr) {
        Chara->GetPosition(toan);
    }
    if (partner_body != nullptr) {
        partner_body->GetPosition(her);
    }
    for (const coop::PlayerNum player_p : coop::Players()) { // (coop-sixlintdown: every player's, as above)
        const int p = coop::PlayerToWire(player_p); // (the slots' and the town's int entries: by number)

        if (p >= 2 && !coop::BodySlotPlays(coop::BodySlotOf(p))) {
            continue;
        }
        const int token = SysIn(p);
        const int up = SystemMesCheck() != 0 ? 1 : 0;

        SysOut(token);
        if (up != up_said[p - 1]) {
            up_said[p - 1] = up;
            std::fprintf(stderr, "coop-eventslots: test: player %d's system message %s at link tick %lld (out of sight %d frames, shown %d here; Toan at %.1f %.1f, player 2 at %.1f %.1f)\n", p,
                         up != 0 ? "up" : "gone", (long long) NetplayLinkTick(), g_sys_hidden_frames[p - 1], g_sys_shown_frames[p - 1], toan[0], toan[2], her[0], her[2]);
        }
    }
    const int lock = EdSystemMesCheck() != 0 ? 1 : 0;

    if (lock != lock_said) {
        lock_said = lock;
        std::fprintf(stderr, "coop-eventslots: test: the game's walker %s by a message at link tick %lld\n", lock != 0 ? "held" : "free", (long long) NetplayLinkTick());
    }
}
} // namespace

// coop-fishhud (the developer 11-18: "When P1 has the fishing rod out, P2 can see the control menu on their screen"): the fisher's help bar
// ("Cross: cast", the bait and reel lines: EdFishingWalkHelpMes through EdSetHelpMes) lives in a message slot. A player other than the
// game's has theirs in their own slot, drawn from there on their copy alone (CoopSysMesOthersDraw); the game's player's is the live
// slot, which the town drew on every copy (the live draw gated only for the Georama's bar, CoopTownHidesBuildHelp). A help bar sets
// SystemMesNo back to -1, so the message tag (coop_message's owner) never reaches it either. The fix is at the draw: while the game's
// player fishes together, the live slot's help bar is theirs and is left out on every other player's copy. Draw only: the slots and
// steps are as they were. DC_COOP_MUTATE=fishhud_shown (twin): drawn on every copy, as before.
namespace {
bool LiveHelpUp() {
    // mainred-4: the ranges are a cache made at first use (SysRanges); read before any other player's message slot was used (one fisher
    // alone, no message of player 2's yet) it was empty and the bar never read as up. DC_COOP_MUTATE=fishhud_ranges_lazy (twin): as before.
    if (!Mutated("fishhud_ranges_lazy")) {
        SysRanges();
    }
    for (int i = 0; i < g_sys_range_count; i++) {
        if (std::strcmp(g_sys_ranges[i].name, "HelpMesNo") == 0) {
            return *static_cast<const int *>(g_sys_ranges[i].at) > 0;
        }
    }
    return false;
}

// Test hook (DC_COOP_TEST_FISH_TRACE): each fisher's help bar, as it goes down: the frames it was up, drawn on this copy and left out.
struct HelpFrames {
    int  shown = 0;
    int  hidden = 0;
    bool was = false;
} g_help_frames[coop::kMaxPlayers];
COOP_LOCAL(g_help_frames, "each fisher's help bar frames on this copy (a test's trace)");

void HelpFrame(int player, bool up, bool shown) {
    static const bool on = TestEnvOn("DC_COOP_TEST_FISH_TRACE");
    HelpFrames       &h = g_help_frames[player - 1];

    if (up) {
        (shown ? h.shown : h.hidden)++;
        h.was = true;
    } else if (h.was) {
        h.was = false;
        if (on) {
            std::fprintf(stderr, "coop-fishhud: test: player %d's fishing help bar went down: %d frames drawn on player %d's copy, %d left out, at link tick %lld\n", player,
                         h.shown, coop::LinkPlayer().n(), h.hidden, (long long) NetplayLinkTick());
        }
        h = HelpFrames{};
    }
}
} // namespace

// The town's draw, every frame: whether the live slot's help bar is left out on this copy (coop_town's CoopTownHidesBuildHelp).
bool CoopFishingHidesLiveHelp() {
    const coop::MaybePlayer local = coop::LinkPlayer();
    const bool              fishes = Together() && g_fishing[0].on && local.has();

    if (!fishes || CoopP2Building()) {
        HelpFrame(1, false, false);
        return false;
    }
    const bool hide = !local.host() && !Mutated("fishhud_shown");

    HelpFrame(1, LiveHelpUp(), !hide);
    return hide;
}

int CoopSysMesSetIn() {
    return g_sys_others ? 0 : SysIn(coop::MessageOwnerNext());
}

void CoopSysMesSetOut(int token) {
    SysOut(token);
}

// EdSystemMesStep (every copy, each tick, before the live one): every other player's own messages stepped from their slot.
void CoopSysMesOthersStep() {
    if (g_sys_others || !Together()) {
        return;
    }
    SysMesForTest();
    for (const coop::PlayerNum player_p : coop::Joiners()) {
        const int p = coop::PlayerToWire(player_p); // (the slots' and the town's int entries: by number)

        if (!g_sys_made[p - 1]) {
            continue;
        }
        const int token = SysIn(p);

        if (token == 0) {
            continue;
        }
        g_sys_others = true;
        EdSystemMesStep();
        g_sys_others = false;
        SysOut(token);
    }
}

// EdSystemMesDraw (every copy): every other player's own messages drawn from their slot, shown on their copy alone (out of sight
// elsewhere: they step as they draw); the live one's own rule (coop_message: whose it is) decides for the game's player's.
void CoopSysMesOthersDraw() {
    if (g_sys_others || !Together()) {
        return;
    }
    for (const coop::PlayerNum player_p : coop::Joiners()) {
        const int p = coop::PlayerToWire(player_p); // (the slots' and the town's int entries: by number)

        if (!g_sys_made[p - 1]) {
            continue;
        }
        const int token = SysIn(p);

        if (token == 0) {
            continue;
        }
        const bool up = SystemMesCheck() != 0;
        const bool hidden = HideBegin(p - 1);

        HelpFrame(p, LiveHelpUp() && g_fishing[p - 1].on, !hidden);
        if (up) {
            (hidden ? g_sys_hidden_frames[p - 1] : g_sys_shown_frames[p - 1])++;
        }
        g_sys_others = true;
        EdSystemMesDraw();
        g_sys_others = false;
        HideEnd(hidden);
        SysOut(token);
    }
}

// coop-georamabar (a test's: coop_town GeoramaBarForTest): player's (1 up) help bar number in its own slot (player 1's: the live one), -1 none.
int CoopSysMesHelpNo(int player) {
    SysRanges();
    if (player < 1 || player > coop::kMaxPlayers || (player >= 2 && !g_sys_made[player - 1])) {
        return -1;
    }
    const int token = player >= 2 ? SysIn(player) : 0;
    int       no = -1;

    if (player == 1 || token != 0) {
        for (int i = 0; i < g_sys_range_count; i++) {
            if (std::strcmp(g_sys_ranges[i].name, "HelpMesNo") == 0) {
                no = *static_cast<const int *>(g_sys_ranges[i].at);
            }
        }
    }
    SysOut(token);
    return no;
}

// Player's (1 up) own message waits for their Cross (their walk stands, as retail's walker by his own).
bool CoopSysMesHolds(int player) {
    if (player <= 1) {
        return EdSystemMesCheck() != 0;
    }
    // mainred-arrivals (Jep 12-02, test_arrivals her_first_return_to_norune_with_an_atla: OUT OF SYNC at 2040, g_sys_made[1] apart):
    // a slot never made holds no message (SysSwap makes it as the live one cleared), so this read answers no without making it. It made
    // it: a read that wrote the shared state, and one of its readers is a screen's own draw (coop_town LockIsOthers: OwnMesHolds of
    // the copy's own player, players 2-6's copies alone), so player 2's copy made her slot and stepped it every tick after, player
    // 1's never. DC_COOP_MUTATE=sysmes_hold_makes (twin): the read makes the slot, as before.
    if (player > coop::kMaxPlayers || (!g_sys_made[player - 1] && !Mutated("sysmes_hold_makes"))) {
        return false;
    }
    const int  token = SysIn(player);
    const bool held = token != 0 && SystemMesCheck() != 0;

    SysOut(token);
    return held;
}

// Her own room or town event's step (coop_town.cpp CoopTownLiveEventStepIn/Out): her messages her own slot's.
int CoopSysMesPlayerIn(int player) {
    return SysIn(player);
}

void CoopSysMesPlayerOut(int token) {
    SysOut(token);
}

// The self-test's other half (DC_COOP_TEST_EVENTSLOT_TRIP, idle): each player's (all six) fishing set and window, and each other player's
// message slot, swapped in and out at once with nothing run: the live sets as they were.
namespace {
std::uint64_t RangesHash(const Range *ranges, int count) {
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (int i = 0; i < count; i++) {
        h = Hash(static_cast<const unsigned char *>(ranges[i].at), ranges[i].bytes, h);
    }
    return h;
}

void FishSetsTripForTest() {
    FishRanges();
    SysRanges();
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        const std::uint64_t before = RangesHash(g_fish_ranges, g_fish_range_count) ^ Hash(reinterpret_cast<const unsigned char *>(&EditMes1), sizeof EditMes1, 7);

        FishSwap(k, true);
        FishSwap(k, true);
        const std::uint64_t after = RangesHash(g_fish_ranges, g_fish_range_count) ^ Hash(reinterpret_cast<const unsigned char *>(&EditMes1), sizeof EditMes1, 7);

        std::fprintf(stderr, "coop-eventslots: test: fishing set trip, player %d: %s\n", k + 1, before == after ? "as they were" : "CHANGED");
    }
    for (const coop::PlayerNum player_p : coop::Joiners()) {
        const int p = coop::PlayerToWire(player_p); // (the slots' and the town's int entries: by number)

        const std::uint64_t before = RangesHash(g_sys_ranges, g_sys_range_count);
        const int           token = SysIn(p);

        SysOut(token);
        const std::uint64_t after = RangesHash(g_sys_ranges, g_sys_range_count);

        std::fprintf(stderr, "coop-eventslots: test: message set trip, player %d: %s (its own %s)\n", p, before == after ? "as they were" : "CHANGED",
                     token != 0 ? "swapped in" : "NOT SWAPPED");
    }
}
} // namespace

// coop-fishing3 (Jep 11-18: "entering fishing mode should not move the player"): choosing Fish at a board enters fishing mode where the
// player stands, facing where they face; they walk with the rod (retail's own walk with it, held in by the pond's fishing polygons)
// and cast from wherever they choose. Retail's boards (Norune's program 11, e02's 13 and 14, e04's 12) put their fisher on one
// spot under the fade (_SET_NPC_POS / _SET_NPC_ROT on index -1, the main character: Norune (40, 0, 96) facing 3.14 in the pond
// part's frame, 4.8 behind the board's face) before _GOTO_FISHING. Each event's start keeps where its main character stands
// and faces (CoopEventStartsAt, from EdEventInit: every event, live or in a player's parked slot, alone too); _GOTO_FISHING puts
// that character back there (a bait's event, 134, moves nobody: the same place). The cast, the float's water test (the pond's
// rect, FishingCheckUkiHook), the fish (the pond's, going for bait near the hook), the line and the camera follow the fisher
// wherever they stand. Two fishers are two bodies that walk apart themselves; each one's line, float and fish are their own
// (their fishing sets). Replaces coop-fishspot's own spot per fisher. DC_COOP_MUTATE=fishing_entry_moved (twin): retail's move and turn.
// The fishing area takes in where they stand (below); DC_COOP_MUTATE=fishing_area_as_retail (twin): retail's area as it is.
namespace {
// (Jep, coop-pal: a state registration is named by its line (COOP_STATE_CAT, __LINE__), and this file is included into coop_eventslots.cpp: the next registrations
// here must not fall on a line number that file's own registrations hold; one more line keeps them apart.)
// R3 lane C (Jep, 11-27): kept by the event's player, the slot the fishing step reads (CoopFishingSpot's: together the event's player,
// g_event_player, every copy alike; apart or alone this copy's own player, on this copy alone), and no pointer kept. Together an
// event starts on every copy alike (live or in a player's parked slot), so its start is the same step's state on each. Kept by body
// pointer in the first free or matching slot, as it was, the summed bytes differed on every copy (a walker's body is this copy's own
// heap object; only the game's player's, Chara's, stands at one address everywhere) and the slot a body took went by this copy's own
// history of event starts: test_hertalk's closets-prompt talk OUT OF SYNC at 120, test_sixtown's Norune at 720. No play parted (the
// reader matched the body it asked for). Kept by the body's player it parted too: a live event's main character is the game's
// player, each copy's own (test_hertalk at 60: his copy's slot 1, hers 2, for the load's town event 128). An apart start is this
// copy's alone (the other copies run their own world), so it is kept apart from the shared slots (g_entry_apart). The w lanes of
// where they stood and faced are each copy's own too (the step reads x, y, z: a fishing row's entry parted with the pointer gone).
// DC_COOP_MUTATE=entry_by_body (twin): the first free or matching slot, its body's pointer and the w lanes summed.
struct EntryAt {
    sceVu0FVECTOR at, turn;
    std::int32_t  kept = 0, twin_body[3] = {}; // (twin_body: the twin's pointer bits alone, else zero)
};
EntryAt g_entry_at[coop::kMaxPlayers];
COOP_SHARED(g_entry_at);
EntryAt g_entry_apart;
COOP_LOCAL(g_entry_apart, "an apart event's start: this copy's own player's retail event, which no other copy runs");
CCharacter *g_entry_twin[coop::kMaxPlayers] = {}; // (the twin's slot bodies)
COOP_LOCAL(g_entry_twin, "the entry_by_body twin's slot bodies, this copy's heap");

void EntriesReset() {
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        g_entry_at[k] = EntryAt{};
        g_entry_twin[k] = nullptr;
    }
    g_entry_apart = EntryAt{};
}

// The entry of the event starting or running now: together its player's slot (the live shared event's, no player's, is player 1's,
// as its fishing is), apart this copy's own. The twin: the first slot free or the body's.
EntryAt *EntryOf(CCharacter *body, bool starts) {
    if (body == nullptr) {
        return nullptr;
    }
    if (Mutated("entry_by_body")) {
        int slot = -1;

        for (int k = 0; k < coop::kMaxPlayers; k++) {
            slot = slot < 0 && (g_entry_twin[k] == body || (starts && g_entry_twin[k] == nullptr)) ? k : slot;
        }
        for (int k = 0; k < coop::kMaxPlayers; k++) {
            slot = g_entry_twin[k] == body ? k : slot;
        }
        slot = slot < 0 && starts ? 0 : slot;
        if (slot >= 0 && starts) {
            g_entry_twin[slot] = body;
            std::memcpy(g_entry_at[slot].twin_body, &body, sizeof body);
        }
        return slot >= 0 ? &g_entry_at[slot] : nullptr;
    }
    if (!Together()) {
        return &g_entry_apart;
    }
    return &g_entry_at[std::clamp(g_event_player - 1, 0, coop::kMaxPlayers - 1)];
}
// How far from the fishing area's walls a fisher entering it is kept: the walk holds a body 5.0 from a wall (4.98 measured, Norune).
constexpr float kEntryClear = 6.0f;
} // namespace

void CoopEventStartsAt(CCharacter *main) {
    EntryAt *e = EntryOf(main, true);

    if (e == nullptr) {
        return;
    }
    e->kept = 1;
    main->GetPosition(e->at);
    main->GetRotation(e->turn);
    if (!Mutated("entry_by_body")) {
        e->at[3] = e->turn[3] = 0.0f; // (their w lanes are each copy's own: the step reads x, y and z alone)
    }
}

void CoopFishingSpot(CCharacter *body) {
    // (whose: the event's player together; apart or alone, this copy's player)
    const int k = std::clamp(Together() ? g_event_player - 1 : coop::OwnPlayer().slot_or(-1), 0, coop::kMaxPlayers - 1);

    if (EntryAt *entry = EntryOf(body, false); entry != nullptr && entry->kept != 0) {
        EntryAt &e = *entry;
        sceVu0FVECTOR put, turned;
        float         fade[4];
        CBoxVu0      *area = nullptr; // (the board's fishing area, _LOAD_FISHING_DATA's: its box's faces are the fishing walk's walls)
        float         grown = 0.0f;

        body->GetPosition(put);
        body->GetRotation(turned);
        FishRanges();
        for (int i = 0; i < g_fish_range_count; i++) {
            area = std::strcmp(g_fish_ranges[i].name, "fishing_rect") == 0 ? static_cast<CBoxVu0 *>(g_fish_ranges[i].at) : area;
        }
        if (!Mutated("fishing_entry_moved")) {
            sceVu0FVECTOR at = {e.at[0], e.at[1], e.at[2], put[3]}; // (the body's own w, as it is)

            body->SetPosition(at);
            body->SetRotation(e.turn[0], e.turn[1], e.turn[2]);
            // The area's box (its faces are walls both ways: FishingPickUpPoly) takes in where they stand, a wall's clearance round
            // them, on this fisher's own fishing set (live now: their event's _LOAD_FISHING_DATA set it). Retail's spot is inside it;
            // a reader at Norune's board stands just outside it (z -98 against its -100.1): its face pushed them out on their first
            // step, a hop the others saw, and held them outside it, too far for a cast to reach the water (it landed on the bank).
            // The float's own test (FishingCheckUkiHook) also needs the water's height, so the bank strip taken in reels in as before.
            for (int i = 0; area != nullptr && !Mutated("fishing_area_as_retail") && i < 3; i += 2) {
                const float low = std::fmin(area->min[i], e.at[i] - kEntryClear), high = std::fmax(area->max[i], e.at[i] + kEntryClear);

                grown = std::fmax(grown, std::fmax(area->min[i] - low, high - area->max[i]));
                area->min[i] = low;
                area->max[i] = high;
            }
        }
        sceVu0FVECTOR now, facing; // (where the body is as fishing begins: the rows hold it to where they stood)

        body->GetPosition(now);
        body->GetRotation(facing);
        EdGetFadeColor(fade);
        std::fprintf(stderr, "coop-fishspot: player %d enters fishing at (%.1f %.1f %.1f) facing %.3f, where they stood (%.1f %.1f %.1f) facing %.3f (the board's "
                     "script put them %.1f away, facing %.3f), the fishing area x %.1f..%.1f z %.1f..%.1f (grown %.1f to take them in), the screen's fade %.0f "
                     "of 128, at link tick %lld\n",
                     k + 1, now[0], now[1], now[2], facing[1], e.at[0], e.at[1], e.at[2], e.turn[1], std::hypot(put[0] - e.at[0], put[2] - e.at[2]), turned[1],
                     area != nullptr ? area->min[0] : 0.0f,
                     area != nullptr ? area->max[0] : 0.0f, area != nullptr ? area->min[2] : 0.0f, area != nullptr ? area->max[2] : 0.0f, grown, fade[3],
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
        return;
