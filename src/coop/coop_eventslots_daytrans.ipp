// coop_eventslots.cpp's part: the world slot's hooks (the time of day's scene). Included by coop_eventslots.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- coop-daytrans: the world slot's hooks (global scope) ----

bool CoopDayTransOn() {
    return g_world.on;
}

// coop-daycrash (the developer's rc4 playtest 11-18, both copies crashed in EditInInit's LoadTexture -> EnterIMGFile): this copy leaves the town (a
// building's door, a map or a script's way out; CoopWorldsTakeInterior / TakeExit / TakeScriptExit said it goes) while the time of day's event
// runs in its world slot. Its last step loads the new period's villagers into the town's villager buffer (WorldStep: TownVillagerBuffer() =
// the slot's), and the town's villager buffer is the arena a building's files are read into as its door opens (EdMapJump: the room's .pak/.img
// at EdNPCBuffer.base, 0x40 below EdVillagerBuffer.base in the dumps): a story door's yes taken during the scene read the room's textures there,
// the scene's end loaded 200548 quads of villagers over them, and the room's load read villager data as its texture pack. Retail's event mode
// runs no door. The slot ends here with the town, as a zone load ends it (CoopEventSlotsSessionReset): nothing of it is live (WorldIn swaps
// it in and back each step), the clock already stands in the new period, and the town's next load takes that period's villagers.
// DC_COOP_MUTATE=daytrans_runs_on_leave (twin): it runs on, as before.
void CoopDayTransTownLeft(const char *by) {
    if (!g_world.on || Mutated("daytrans_runs_on_leave")) {
        return;
    }
    g_world.on = false;
    for (int i = 0; i < 10; i++) {
        g_world.late[i] = false;
    }
    std::fprintf(stderr, "coop-daytrans: this copy leaves the town (%s) at link tick %lld: the time of day's event in its world slot ends with it (%lld ticks in, %d steps)\n",
                 by, (long long) NetplayLinkTick(), (long long) (NetplayLinkTick() - g_world.tick), g_world.steps);
    std::printf("coop: time of day event ends (clock %.3f, world slot, the town left)\n", NowTime);
    std::fflush(stderr);
}

// (coop-daytrans2: apart a copy is one player, the link down: retail's change, which no talk holds there, CoopTownDayChangeHeld)
bool CoopDayTransTakes() {
    return Together() && EdInteriorFlag == 0 && !Mutated("daytrans_off");
}

bool CoopDayTransStepping() {
    return g_world_in;
}

// (index: this copy's index of the player, as CoopTownPlayerBody's; apart 0 is its own: coop-joinload, by the player's number)
bool CoopDayTransHolds(int index) {
    return Watches(NoOfIndex(index));
}

// coop-joinload (design for three): player number player (1 up) watches the scene (its walk, Cross, menus held).
bool CoopDayTransHoldsPlayer(int player) {
    return Watches(player);
}

// EdInitVilager / EdInitVilagerPosition: a villager this pass leaves as it is (one in a talk under the world slot's load; every other one
// while one villager is loaded or placed late).
bool CoopVillagerLeftAsIs(int index) {
    if (index < 0 || index >= 10) {
        return false;
    }
    if (g_late_index >= 0) {
        return index != g_late_index;
    }
    return g_world_in && g_world.kept[index];
}

// _LOAD_VILLAGER: where the load starts (0 as retail's; under the world slot with a villager kept, past that villager's data).
// A late load (EdVillagerLoadOne): past every other villager's data.
int CoopVillagerLoadFrom() {
    if (g_late_index >= 0) {
        bool all[10];

        for (int i = 0; i < 10; i++) {
            all[i] = i != g_late_index;
        }
        return PastSpans(TownVillagerBuffer(), all);
    }
    return g_world_in ? PastSpans(EdVillagerBuffer, g_world.kept) : 0;
}

// EdLoadVillager: villager index's data lies in arena from quad from to its used now.
void CoopVillagerLoaded(int index, const CDataAlloc2<1> *arena, int from) {
    if (index < 0 || index >= 10 || arena == nullptr || arena->base == nullptr) {
        return;
    }
    g_world_loaded = g_world_loaded || g_world_in;
    g_span_from[index] = arena->base + static_cast<std::ptrdiff_t>(from) * 16;
    g_span_to[index] = arena->base + static_cast<std::ptrdiff_t>(arena->used) * 16;
}

// The town's walk asks for the time of day's event (MainMode: change_time_event; CoopDayTransTakes, together outdoors): it starts here in
// its world slot, every copy alike: true, the ask answered. False while another still runs (or the state set is not listed yet): asked again.
bool CoopDayTransStart() {
    if (g_world.on || !Ranges()) {
        return false;
    }
    if (EdEventData == nullptr) {
        return true;
    }
    // Test hook (DC_COOP_TEST_DAYTRANS_OWN_CAMERA=1, coop-mainreds): on player 2's copy alone, its walk camera stands 25 aside as the slot
    // starts (a copy's own camera elsewhere, as soak3 seed 1000's copy back in with its Georama open): the slot copies it as it begins.
    // (coop-onepath S2: the copy of the joiner beside the game's player, copy B in its 2-copy row; it was player 2's by number)
    if (TestEnvOn("DC_COOP_TEST_DAYTRANS_OWN_CAMERA") && coop::LinkPlayer() == coop::BesidePlayer()) {
        sceVu0FVECTOR pos;

        MainCamera.GetPos(pos);
        pos[0] += 25.0f;
        MainCamera.SetPos(pos);
        std::fprintf(stderr, "coop-daytrans: test: this copy's walk camera stands 25 aside at link tick %lld\n", (long long) NetplayLinkTick());
    }
    // Its watchers: the players here free on this tick.
    char said[256] = {};
    int  at = 0;

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        g_world.viewer[k] = false;
        g_world.had_body[k] = false;
        g_world.decided[k] = false;
        if (!CoopTownPlayerPresent(k)) {
            continue;
        }
        const char *busy = CoopTownPlayerSkipsScene(k); // (boxclock: a ring of theirs too)

        g_world.decided[k] = true;
        g_world.viewer[k] = busy == nullptr;
        if (at < (int) sizeof said - 64) {
            at += std::snprintf(said + at, sizeof said - at, "%splayer %d %s%s%s", at > 0 ? ", " : "", IndexPlayer(k), busy == nullptr ? "watches" : "skips it (",
                                busy == nullptr ? "" : busy, busy == nullptr ? "" : ")");
        }
        if (CCamera *own = CoopTownPlayerCamera(k); own != nullptr) {
            own->GetPos(g_world.own_pos[k]);
            own->GetRef(g_world.own_ref[k]);
            g_world.own_pos[k][3] = g_world.own_ref[k][3] = 1.0f; // (R2 step 4: their points alone; a camera's w lane is each copy's own)
        }
        CCharacter *body = CoopTownPlayerBody(k, nullptr, nullptr);

        g_world.had_body[k] = body != nullptr;
        if (body != nullptr) {
            body->GetPosition(g_world.body_from[k]);
            g_world.body_from[k][3] = 1.0f; // (its point alone, as the cameras' below)
        }
    }
    // The slot begins as a copy of the live engine, then retail's EdEventInit makes it event 0x84 on the town's work buffer (as retail's
    // RunEvent and EventMode do), from the game's walk camera.
    for (int i = 0; i < g_range_count; i++) {
        std::memcpy(g_world_bytes + g_ranges[i].offset, g_ranges[i].at, g_ranges[i].bytes);
    }
    if (!g_world.camera_made) {
        new (g_world_camera) CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
        g_world.camera_made = true;
    }
    MainCamera.GetPos(g_world.from_pos);
    MainCamera.GetRef(g_world.from_ref);
    g_world.from_pos[3] = g_world.from_ref[3] = 1.0f; // (R2 step 4: the points alone; a camera's w lane is each copy's own)
    WorldCamera()->FollowOff();
    WorldCamera()->SetPos(g_world.from_pos);
    WorldCamera()->SetRef(g_world.from_ref);
    WorldCamera()->SetRoll(0.0f);
    WorldCamera()->Step(-1);

    int started = 0;

    {
        WorldIn in(true);
        CTexAnimeData *anime = nullptr;
        int            anime_count = 0;

        EdEventInfo.main_character = CoopTownPlayerBody(0, &anime, &anime_count);
        started = EdEventInit(0x84, &EdWorkBuffer, EdEventData);
        if (started != 0) {
            EdInitMesParam();
        }
    }
    std::fprintf(stderr, "coop-daytrans: the time of day's event starts in its world slot at link tick %lld, clock %.3f, period %d: %s%s\n",
                 (long long) NetplayLinkTick(), NowTime, EdGetTime(NowTime), said, started != 0 ? "" : " (nothing to run)");
    std::fflush(stderr);
    if (started == 0) {
        return true;
    }
    std::printf("coop: time of day event starts (clock %.3f, world slot)\n", NowTime);
    g_world.on = true;
    g_world.map = MapNo;
    g_world.tick = NetplayLinkTick();
    g_world.steps = 0;
    g_world.held = 0;
    g_world.clock_from = NowTime;
    g_dt_frames_shown = 0;
    g_dt_frames_hidden = 0;
    return true;
}

// Each town tick's start outdoors (CoopGeoramaTownStep(false)), every copy: the world slot's step, its watchers stood, kept villagers' late load.
// coop-joinload (daytrans2's owed item, design for three): who watches follows who is here, by player number, each tick the slot runs
// (every copy alike: presence is the town's table's). A player gone (a split, a dropped link, a door) watches no more, so no hold stays
// on a player no longer here; a player come since the start (a merge into the scene) watches it unless busy, as the scene's own watchers
// did at its start (Jep 11-10's arriver rule: the joiner watches the scene, its model hidden). Its own camera as it came is its start.
// A copy that left the town the slot runs in (apart, another map) ends its slot.
void WorldPlayersNow() {
    if (MapNo != g_world.map) {
        std::fprintf(stderr, "coop-daytrans: this copy left the town its world slot runs in (map %d, now %d): the slot ends here\n", g_world.map, (int) MapNo);
        WorldOver(-1);
        return;
    }
    for (const coop::PlayerNum player_n : coop::Players()) {
        const int n = coop::PlayerToWire(player_n); // (the slots' and the town's int entries: by number)

        const int  k = IndexOf(n);
        const bool here = k >= 0 && CoopTownPlayerPresent(k);

        if (!here && g_world.viewer[n - 1]) {
            g_world.viewer[n - 1] = false;
            std::fprintf(stderr, "coop-daytrans: player %d is no longer here: it watches the scene no more (link tick %lld)\n", n, (long long) NetplayLinkTick());
        } else if (here && !g_world.decided[n - 1]) {
            const char *busy = CoopTownPlayerSkipsScene(k); // (boxclock: a ring of theirs too)

            g_world.decided[n - 1] = true;
            g_world.viewer[n - 1] = busy == nullptr;
            if (CCamera *own = CoopTownPlayerCamera(k); own != nullptr) {
                own->GetPos(g_world.own_pos[n - 1]);
                own->GetRef(g_world.own_ref[n - 1]);
                g_world.own_pos[n - 1][3] = g_world.own_ref[n - 1][3] = 1.0f; // (their points alone, as above)
            }
            std::fprintf(stderr, "coop-daytrans: player %d came into the scene (link tick %lld): %s%s%s\n", n, (long long) NetplayLinkTick(),
                         busy == nullptr ? "watches it" : "skips it (", busy == nullptr ? "" : busy, busy == nullptr ? "" : ")");
        }
    }
}

void CoopDayTransTick() {
    if (EdInteriorFlag != 0) {
        return;
    }
    // Test hook (DC_COOP_TEST_DAYTRANS_TALKER=1, v03pt2 item 6): every 20 link ticks, each talk's villager (every copy alike): where it stands,
    // whether it draws, and its villager row (the period's: placed, its motion, its place).
    if (static const bool talker = TestEnvOn("DC_COOP_TEST_DAYTRANS_TALKER"); talker && NetplayLinkTick() % 20 == 0) {
        for (int k = 0; k < coop::kMaxPlayers; k++) {
            if (const int v = CoopTalkVillager(k); v >= 0) {
                CNPCharacter        &npc = EdVillager[v];
                const VILLAGER_INFO &row = EdVillagerInfo[v];
                float                at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

                npc.GetPosition(at); // (its body's place: pos is not kept up; drawn = placed with its model, as a headless copy draws nothing)

                std::fprintf(stderr, "coop-daytrans: test: talk %d's villager %d (%s) at link tick %lld: at (%.1f %.1f %.1f), drawn %d, enabled %d, "
                             "late %d; its row %s placed %d motion %d part %d at (%.1f %.1f %.1f)\n", k + 1, v, npc.resource_name, (long long) NetplayLinkTick(),
                             at[0], at[1], at[2], npc.initialized != 0 && npc.villager_id >= 0 ? 1 : 0, npc.draw_enabled, g_world.late[v] ? 1 : 0,
                             row.name, row.placed ? 1 : 0, (int) row.initial_motion, (int) row.character_no, row.position[0], row.position[1], row.position[2]);
            }
        }
    }
    // Test hook (DC_COOP_TEST_DAYTRANS_ON_MENU=<player>, x-town-daytrans menu): on the tick that player's menu is open (their bit, every copy
    // alike), the clock to dusk (coop-daytrans2: the period itself, not just short of it: a world that runs crossed it again under the scene and
    // asked a second one) and the change asked for (as DC_COOP_TEST_DUSK_AT, anchored on the menu, not a tick).
    if (static const int on_menu = TestEnvInt("DC_COOP_TEST_DAYTRANS_ON_MENU", 0); on_menu > 0) {
        COOP_LOCAL_FN(test) static bool asked = false;

        if (!asked && SaveData != nullptr && coop::PlayerInMenu(on_menu)) {
            asked = true;
            NowTime = 2.5f;
            SaveData->SetNowTime(NowTime);
            change_time_event = 1;
            std::fprintf(stderr, "coop-daytrans: test: player %d's menu open: the clock to 2.5, the change asked for at link tick %lld\n", on_menu,
                         (long long) NetplayLinkTick());
        }
    }
    // Test hook (DC_COOP_TEST_DAYTRANS_ASK=busy:<n> | apart:<n> | apartbox:<n> | question:<n> | clock:<n> | menus | free | free@<tick>; coop-daytrans2, x-town-daytrans): once the state file is back, on the first tick player n
    // (1 up) is busy with anything (CoopTownPlayerBusy: a talk, a shop, a chest's message ...), or every present player is free with two or more here,
    // the clock to just before dusk and the change asked for, every copy alike (anchored on that state, not a tick).
    if (static const char *const ask = TestEnv("DC_COOP_TEST_DAYTRANS_ASK"); ask != nullptr && *ask != '\0' && SaveData != nullptr &&
        (TestEnv("DC_STATE_LOAD_AT") == nullptr || NetplayStateFileLoaded())) {
        COOP_LOCAL_FN(test) static bool asked = false; // (every copy alike)
        const bool  apartq = std::strncmp(ask, "apartq:", 7) == 0; // (swapfix: apartq:<n>: as apart:<n>, busy in a question alone)
        const bool  inq = std::strncmp(ask, "inq:", 4) == 0;       // (swapfix: inq:<n>: player n in a question, together or apart, the clock alone)
        const bool  apartbox = std::strncmp(ask, "apartbox:", 9) == 0; // (boxclock: apartbox:<n>: as apart:<n>, in a ring of theirs alone)
        const bool  apart = apartq || apartbox || std::strncmp(ask, "apart:", 6) == 0; // (apart:<n>: busy, and apart: the clock alone, below)
        // (coop-daycrash: question:<n>: player n's story start question up; clock:<n>: the same, the clock just short of the period alone, its own step
        // to cross it or not, and the clock said every 60 ticks while the story start's box is open)
        // (menus: every present player in a menu, the clock just short of the period alone, and the clock and the villagers' walk said every 60
        // ticks while they all are)
        const bool  clock = std::strncmp(ask, "clock:", 6) == 0;
        const bool  menus = std::strcmp(ask, "menus") == 0;
        const bool  question = clock || std::strncmp(ask, "question:", 9) == 0;
        const bool  short_of = apart || clock || menus || inq;
        const int   n = std::strncmp(ask, "busy:", 5) == 0 ? std::atoi(ask + 5) : apartq ? std::atoi(ask + 7) : apartbox ? std::atoi(ask + 9) : inq ? std::atoi(ask + 4) : apart || clock ? std::atoi(ask + 6) : question ? std::atoi(ask + 9) : 0;
        const char *why = nullptr;

        if (!asked && question) {
            why = coop::ready::Asking(n) ? "is asked a story start's question" : nullptr;
        } else if (!asked && n > 0 && (!apart || CoopWorldsPairApart())) {
            const int k = IndexOf(n);

            why = k >= 0 && CoopTownPlayerPresent(k) ? (apartbox ? CoopTownPlayerSkipsScene(k) : CoopTownPlayerBusy(k)) : nullptr;
            if ((apartq || inq) && why != nullptr && std::strcmp(why, "in a question") != 0) {
                why = nullptr;
            }
            if (apartbox && why != nullptr && std::strcmp(why, "in a ring") != 0) {
                why = nullptr;
            }
        } else if (!asked && menus) {
            int here = 0;
            int in = 0;

            for (int k = 0; k < coop::kMaxPlayers; k++) {
                if (CoopTownPlayerPresent(k)) {
                    here++;
                    in += coop::PlayerInMenu(IndexPlayer(k)) ? 1 : 0;
                }
            }
            why = here >= 2 && in == here ? "every player in a menu" : nullptr;
        } else if (!asked && std::strncmp(ask, "free", 4) == 0 && (ask[4] == '\0' || (ask[4] == '@' && NetplayStateFileLoaded() && NetplayLinkTick() >= std::atoll(ask + 5)))) {
            // (free@<tick>: not before that link tick, a state file back (not in its making): coop-mainreds, a copy's own cameras turned first)
            int here = 0;
            int idle = 0;

            for (int k = 0; k < coop::kMaxPlayers; k++) {
                if (CoopTownPlayerPresent(k)) {
                    here++;
                    idle += CoopTownPlayerBusy(k) == nullptr ? 1 : 0;
                }
            }
            why = here >= 2 && idle == here ? "every player free" : nullptr;
        }
        if (why != nullptr) {
            asked = true;
            NowTime = short_of ? 2.4999f : 2.5f; // (asked: the period itself, as the clock crossing it asks; apart, clock: just short of it)
            SaveData->SetNowTime(NowTime);
            change_time_event = short_of ? change_time_event : 1; // (apart, clock: the clock to just before the period; its own step crosses it, or not)
            char who[96];

            if (n > 0) {
                std::snprintf(who, sizeof who, "player %d %s", n, why);
            } else {
                std::snprintf(who, sizeof who, "%s", why);
            }
            std::fprintf(stderr, "coop-daytrans: test: %s: the clock to %s%s at link tick %lld\n", who, short_of ? "2.4999" : "2.5", short_of ? " (not asked)" : ", the change asked for",
                         (long long) NetplayLinkTick());
        }
        // (the villagers' walk: how far the drawn villagers moved since the last line, every copy alike)
        // (from the state's load, every 60 ticks: the free ticks before are the test's baseline; each line names the state it was read in)
        COOP_LOCAL_FN(test) static float last[10][3] = {};
        COOP_LOCAL_FN(test) static float walked = 0.0f;
        int          drawn = 0;

        for (int i = 0; i < 10 && (clock || menus); i++) {
            sceVu0FVECTOR at;

            EdVillager[i].GetPosition(at);
            if (EdVillager[i].initialized != 0 && EdVillager[i].villager_id >= 0) { // (placed: a headless copy draws nothing)
                walked += std::hypot(at[0] - last[i][0], at[2] - last[i][2]);
                drawn++;
            }
            last[i][0] = at[0];
            last[i][1] = at[1];
            last[i][2] = at[2];
        }
        // (coop-townpause: each tick, a fingerprint of the villagers (their places and motion times, all ten) and one of the map's object
        // animations: the first tick each changes after standing 30 or more, and how many ticks each changed on in each 60-tick reading)
        struct Still {
            double    was = 0.0;
            long long from = -1;
            int       changed = 0;
        };
        COOP_LOCAL_FN(test) static Still villagers;
        COOP_LOCAL_FN(test) static Still anims;
        auto look = [](Still &st, double now, const char *what) {
            if (now != st.was || st.from < 0) {
                if (st.from >= 0 && NetplayLinkTick() - st.from >= 30) {
                    std::fprintf(stderr, "coop-daytrans: test: the %s move again at link tick %lld, after standing %lld ticks (town held %lld ticks)\n", what,
                                 (long long) NetplayLinkTick(), NetplayLinkTick() - st.from, CoopTownWorldStillTicks());
                }
                st.changed += st.from >= 0 ? 1 : 0;
                st.was = now;
                st.from = NetplayLinkTick();
            }
        };
        if (menus) {
            double vil = 0.0;
            double anim = 0.0;

            for (int i = 0; i < 10; i++) {
                vil += (i + 1) * (double) last[i][0] + (i + 11) * (double) last[i][2] + (i + 21) * (double) EdVillager[i].motion_type.state.time;
            }
            for (int i = 0; EditMapInfo != nullptr && i < EditMapInfo->obj_anime_count; i++) {
                const OBJ_ANIME_SEQ *seq = &EditMapInfo->work.obj_anime[i];

                anim += (i + 1) * ((double) seq->current[0] + 3.0 * seq->current[1] + 7.0 * seq->current[2]);
            }
            look(villagers, vil, "villagers");
            look(anims, anim, "map animations");
        }
        bool all_menus = menus;

        for (int k = 0; all_menus && k < coop::kMaxPlayers; k++) {
            all_menus = !CoopTownPlayerPresent(k) || coop::PlayerInMenu(IndexPlayer(k));
        }
        const bool box = clock && coop::ready::IsOpen();

        if (COOP_LOCAL_FN(test) static long long said = -1; (clock || menus) && NetplayLinkTick() >= said + 60) {
            COOP_LOCAL_FN(test) static bool was = false; // (the state the 60 ticks were read in: the same at both ends, else "changing")
            const bool  now = box || all_menus;

            COOP_LOCAL_FN(test) static long long asks_was = 0;
            COOP_LOCAL_FN(test) static long long let_was = 0;
            long long        asks = 0;
            long long        let = 0;

            CoopTownVillagerWalkCounts(&asks, &let); // (the walk's mover asks once a tick it would run: CoopTownVillagersHeld)
            if (said >= 0 && menus) {
                std::fprintf(stderr, "coop-daytrans: test: %s: the villagers changed on %d ticks, the map animations on %d, at link tick %lld\n",
                             now != was ? "changing" : !now ? "free" : "every player in a menu", villagers.changed, anims.changed, (long long) NetplayLinkTick());
            }
            villagers.changed = 0;
            anims.changed = 0;
            if (said >= 0) {
                std::fprintf(stderr, "coop-daytrans: test: %s: clock %.4f, villagers walked %.1f (%d placed), their walk let run %lld of %lld asks at link tick %lld\n",
                             now != was ? "changing" : !now ? "free" : box ? "the story start's box open" : "every player in a menu", SaveData->GetNowTime(), walked, drawn,
                             let - let_was, asks - asks_was, NetplayLinkTick());
            }
            asks_was = asks;
            let_was = let;
            said = NetplayLinkTick();
            walked = 0.0f;
            was = now;
        }
    }
    if (g_world.on) {
        WorldPlayersNow();
    }
    // coop-joinload (daytrans2's owed item): not together (a split, a dropped link, or every other copy gone by its Leave under the scene)
    // each copy steps its slot on for its own player, as retail's event plays for one: before, its slot stood for good (stepped together
    // only) and held its watcher's walk. A Leave is neither together nor apart (DropApart leaves a Leave alone: the session is over, no
    // merge comes), which is how x-town-daytrans-drop found it (proven 11-12: together 0, apart 0, the slot never stepped).
    if (g_world.on) {
        // coop-daytrans2: the world held on this step (every present player in a pause state, watching it among them: CoopTalkWorldHeld)
        g_world.held += CoopTalkWorldHeld() ? 1 : 0;
        WorldStep();
        if (g_world.on) {
            WatchersStand();
        }
    }
    LateVillagers();
}

// The town's draw (every copy): the scene's windows and fade, shown where this copy's player watches it.
void CoopDayTransDraw() {
    if (!g_world.on) {
        return;
    }
    const bool hidden = WorldHideBegin();

    (hidden ? g_dt_frames_hidden : g_dt_frames_shown)++;
    {
        WorldIn in(false);

        EdEventSpriteDraw();
        TexManager.ReloadTexture(Vif1Packet, EditMes1.tex_block);
        EditMes1.DrawMesWin();
        EditEventMes1.DrawMesWin();
        EdFadeInOut();
    }
    WorldHideEnd(hidden);
}

// The day's title (DrawDay): out of sight on a copy whose player skips the scene, while it runs.
bool CoopDayTransHideBegin() {
    return g_world.on && WorldHideBegin();
}

void CoopDayTransHideEnd(bool hidden) {
    WorldHideEnd(hidden);
}

// This copy's frame while its player watches: the world camera's climb, from this player's own camera as the scene began. The world
// camera's place and look are taken in the frame of its start (from its look point, turned by its heading) and put in the watcher's.
bool CoopDayTransView(float (*view)[4], float *eye) {
    const int k = LocalIndex();

    if (!g_world.on || k < 0 || k >= coop::kMaxPlayers || !g_world.viewer[k]) {
        return false;
    }
    sceVu0FVECTOR pos;
    sceVu0FVECTOR ref;

    WorldCamera()->GetPos(pos);
    WorldCamera()->GetRef(ref);
    const float yaw0 = std::atan2(g_world.from_ref[0] - g_world.from_pos[0], g_world.from_ref[2] - g_world.from_pos[2]);
    const float yawk = std::atan2(g_world.own_ref[k][0] - g_world.own_pos[k][0], g_world.own_ref[k][2] - g_world.own_pos[k][2]);
    auto        put = [&](const float *point, float *out) {
        const float x = point[0] - g_world.from_ref[0];
        const float z = point[2] - g_world.from_ref[2];
        const float lx = x * std::cos(yaw0) - z * std::sin(yaw0); // (into the start's frame: turned back by its heading)
        const float lz = x * std::sin(yaw0) + z * std::cos(yaw0);

        out[0] = g_world.own_ref[k][0] + lx * std::cos(yawk) + lz * std::sin(yawk); // (out into the watcher's, turned by theirs)
        out[1] = g_world.own_ref[k][1] + (point[1] - g_world.from_ref[1]);
        out[2] = g_world.own_ref[k][2] - lx * std::sin(yawk) + lz * std::cos(yawk);
        out[3] = 1.0f;
    };
    sceVu0FVECTOR own_pos;
    sceVu0FVECTOR own_ref;

    put(pos, own_pos);
    put(ref, own_ref);
    if (!g_view_camera_made) {
        new (g_view_camera) CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
        g_view_camera_made = true;
    }
    auto *camera = std::launder(reinterpret_cast<CCameraFollow *>(g_view_camera));

    camera->FollowOff();
    camera->SetPos(own_pos);
    camera->SetRef(own_ref);
    camera->SetRoll(0.0f);
    camera->Step(-1);
    camera->GetCameraMatrix(view);
    camera->GetPos(eye);
    g_dt_frames_view++;
    DayTransViewSay(eye, view);
    return true;
}

int CoopEventSlotsStepPlayer() {
    return g_stepping;
}

bool CoopEventSlotsAnyParked() {
    for (const Parked &slot : g_parked) {
        if (slot.on) {
            return true;
        }
    }
    return false;
}

bool CoopEventSlotParked(int index) {
    return index >= 0 && index < coop::kMaxPlayers && g_parked[index].on;
}

bool CoopFishingOn(int index) {
    return index >= 0 && index < coop::kMaxPlayers && g_fishing[index].on;
}

int CoopFishingStateOf(int index) {
    if (index < 0 || index >= coop::kMaxPlayers) {
        return -1;
    }
    if (g_fishing[index].on) {
        return g_fish_state_now[index];
    }
    // (player 1 fishing by retail's own path: alone, or apart; the live set is his)
    return index == 0 && ::GameMode == ED_MODE_FISHING ? chara_fishing : -1;
}
