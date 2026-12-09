// coop_eventslots.cpp's part: the event clips and fishing's models. Included by coop_eventslots.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// coop-dayhouses (the developer 11-18: "when P1 was fishing, P2 saw the time of day change cinematic, and then all houses became invisible to them").
// Cause: an event's script clips the town's ground to a sphere (_SET_CLIP_POINT: CEditGround::clip_plane; CEditGround::Draw skips every
// placed part outside it). Retail's one player only meets it inside the event's own scene, and retail's event end (editloop's return to
// the walk) takes it off. The pond's board (event 11) sets one around the pond and answers "fish": retail keeps it through its fishing
// (its one screen looks at the pond) and the quit's event (133) ends in the walk, which takes it off. Together the board runs on the
// live engine for its player alone and its fishing is theirs (coop-eventslots C): the clip landed on the town's one ground, which every
// player's screen draws, and stayed there (the fishing's quit runs in its player's parked slot, no retail end): every house further than
// its radius from the pond was gone from every other player's screen from the board on, and from the fisher's own after their fishing.
// the playtest's P2 stood by the board, so her houses went as P1's fishing began; the time of day's scene (its camera high over the town) was the
// first view far from the pond. Now together outdoors a clip point an own event, an own fishing or the world slot's scene sets is that
// scene's own: kept for its player (by player, one each, design for six) or for the world slot's watchers, and put on the ground only
// for that player's own screen's frame (CoopEventClipDrawBegin/End: the town's ground is never left changed); a player's clip goes
// as their own events and fishing are all over, the world slot's as its scene ends. DC_COOP_MUTATE=event_clip_shared (twin): retail's,
// on the town's one ground.
namespace {
struct ClipPoint {
    bool  on = false;
    float at[4] = {};
};
ClipPoint g_clip[coop::kMaxPlayers]; // each player's own events' and fishing's clip point, by player (1 up) less one
COOP_SHARED(g_clip);
ClipPoint g_world_clip;              // the world slot's scene's (its watchers')
COOP_SHARED(g_world_clip);
float     g_clip_kept[4] = {};       // the town's ground's own while a screen's frame draws with a player's
COOP_LOCAL(g_clip_kept, "the ground's clip point kept while this copy's screen draws with a player's");
bool      g_clip_in = false;
COOP_LOCAL(g_clip_in, "the ground's clip point kept while this copy's screen draws with a player's");

void ClipSay(const char *whose, int player, const ClipPoint &c, const char *what) {
    std::fprintf(stderr, "coop-dayhouses: %s%s%.0d's clip point %s (%.1f %.1f %.1f) radius %.1f at link tick %lld\n", whose, player > 0 ? " " : "", player, what,
                 c.at[0], c.at[1], c.at[2], c.at[3], (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// Test hook (DC_COOP_TEST_DAYHOUSES=1): every 60 town ticks, as this copy's screen's frame draws the ground, its placed parts that
// CEditGround::Draw's own tests take (their area shown, inside the clip point) and the clip point it draws with.
void PartsSay() {
    static const bool on = TestEnvOn("DC_COOP_TEST_DAYHOUSES");
    COOP_LOCAL_FN(log) static long long  said = -1;

    if (!on || pEditGround == nullptr || (NetplayLinkTick() % 60) != 0 || said == NetplayLinkTick()) {
        return;
    }
    said = NetplayLinkTick();
    CEditGround &g = *pEditGround;
    int          placed = 0;
    int          area_hidden = 0;
    int          clip_hidden = 0;

    for (CMapParts &part : g.parts) {
        if (part.handle < 0) {
            continue;
        }
        placed++;
        if (part.area >= 0 && (part.area >= 4 || g.area_visible[part.area] == 0)) {
            area_hidden++;
            continue;
        }
        sceVu0FVECTOR at;

        part.GetPosition(at);
        if (!(g.clip_plane[3] <= 0.0f) && !(DistVector(at, g.clip_plane) <= g.clip_plane[3]) && !part.ChangeDigData()) {
            clip_hidden++;
        }
    }
    std::fprintf(stderr, "coop-dayhouses: test: player %d's screen draws the town's parts %d of %d (area hidden %d, clip hidden %d; clip point (%.1f %.1f %.1f) radius %.1f) at link tick %lld\n",
                 coop::LinkPlayer().n(), placed - area_hidden - clip_hidden, placed, area_hidden, clip_hidden, g.clip_plane[0], g.clip_plane[1], g.clip_plane[2],
                 g.clip_plane[3], (long long) NetplayLinkTick());
}
} // namespace

// _SET_CLIP_POINT: true when the clip point is the running scene's own (kept for it, the town's ground left as it is).
bool CoopEventClipPoint(const float *point, float radius) {
    if (!Together() || EdInteriorFlag != 0 || Mutated("event_clip_shared")) {
        return false;
    }
    ClipPoint *c = g_event_player >= 1 && g_event_player <= coop::kMaxPlayers ? &g_clip[g_event_player - 1] : g_world_in ? &g_world_clip : nullptr;

    if (c == nullptr) {
        return false;
    }
    c->on = true;
    std::memcpy(c->at, point, sizeof(float) * 3);
    c->at[3] = radius;
    ClipSay(c == &g_world_clip ? "the time of day's scene" : "player", c == &g_world_clip ? 0 : g_event_player, *c, "set, its own");
    return true;
}

// Each copy's screen's town frame: the ground with this copy's player's own clip point (their event's or fishing's; else the world
// slot's scene's while they watch it), the town's own put back after the frame.
void CoopEventClipDrawBegin() {
    g_clip_in = false;
    if (pEditGround != nullptr && Together() && EdInteriorFlag == 0) {
        const coop::MaybePlayer n = coop::LinkPlayer();
        const ClipPoint        *c = n.has() && g_clip[n.get().slot()].on ? &g_clip[n.get().slot()] : g_world_clip.on && CoopDayTransHoldsPlayer(coop::PlayerToWire(n)) ? &g_world_clip : nullptr;

        if (c != nullptr) {
            std::memcpy(g_clip_kept, pEditGround->clip_plane, sizeof g_clip_kept);
            std::memcpy(pEditGround->clip_plane, c->at, sizeof c->at);
            g_clip_in = true;
        }
    }
    PartsSay();
}

void CoopEventClipDrawEnd() {
    if (g_clip_in && pEditGround != nullptr) {
        std::memcpy(pEditGround->clip_plane, g_clip_kept, sizeof g_clip_kept);
    }
    g_clip_in = false;
}

// A player's clip point goes as their own events and fishing are all over (every copy alike, after the event steps); apart, retail's.
static void ClipsOver(bool together) {
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (g_clip[k].on && (!together || (!g_parked[k].on && !g_fishing[k].on && g_live_own != k + 1))) {
            g_clip[k].on = false;
            ClipSay("player", k + 1, g_clip[k], "off: their own scenes are over");
        }
    }
    if (g_world_clip.on && (!together || !g_world.on)) {
        g_world_clip.on = false;
        ClipSay("the time of day's scene", 0, g_world_clip, "off: its scene is over");
    }
}

bool CoopFishingHere() {
    return CoopFishingOn(coop::LinkPlayer().slot_or(-1));
}

// The town's texture block for one an event or its fishing names, while player p's own event or fishing runs together: p's own
// (eight a player from 80: the fish, the fish caught, the bait, the event's 45 to 49 in a parked slot; the fishing body's: p's
// own body's). Retail's own number otherwise. DC_COOP_MUTATE=event_blocks_shared (twin): retail's numbers always.
int CoopEventTexBlock(int block) {
    const int p = g_event_player;

    if (p <= 0 || !Together() || Mutated("event_blocks_shared")) {
        return block;
    }
    const int base = 80 + 8 * (p - 1);
    int       own = block;

    switch (block) {
        case 8:
            own = CoopTownPlayerTextureBlock(p - 1);
            break;
        case 54:
            own = base;
            break;
        case 55:
            own = base + 1;
            break;
        case 40:
            own = base + 2;
            break;
        case 45:
        case 46:
        case 47:
        case 48:
        case 49:
            own = g_stepping == p ? base + 3 + (block - 45) : block;
            break;
        default:
            break;
    }
    // coop-owed1112 (x-eventslots-bothfish reads it; twin event_blocks_shared): each player's first use of each own block, once.
    if (static std::uint64_t said[coop::kMaxPlayers] = {}; own != block && p <= coop::kMaxPlayers && block < 64 && (said[p - 1] & (1ull << block)) == 0) {
        said[p - 1] |= 1ull << block;
        std::fprintf(stderr, "coop-eventslots: player %d's event texture block %d is their own %d (link tick %lld)\n", p, block, own, (long long) NetplayLinkTick());
    }
    return own;
}

// An own event together never displaced the town's villagers (its own arena and blocks): it keeps them, loads none again.
// DC_COOP_MUTATE=own_event_villagers (twin): retail's wipe and load again, as before.
bool CoopEventKeepsVillagers() {
    if (g_event_player <= 0 || !Together() || EdInteriorFlag != 0 || Mutated("own_event_villagers")) {
        return false;
    }
    if (COOP_LOCAL_FN(log) static long long said = -1; said != NetplayLinkTick()) {
        said = NetplayLinkTick();
        std::fprintf(stderr, "coop-eventslots: player %d's own event keeps the town's villagers (link tick %lld)\n", g_event_player, (long long) NetplayLinkTick());
    }
    return true;
}

// The fishing model, read into pack, into player k's body where it stands: its frames and motions in arena, its textures in the body's block.
static void FishingModelInto(int k, CCharacter *body, CTexAnimeData *anime, int anime_count, unsigned int *pack, char *info, CDataAlloc2<1> *arena) {
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;
    const int     block = CoopTownPlayerTextureBlock(k);

    body->GetPosition(pos);
    body->GetRotation(rot);
    TexManager.DeleteTextureBlock(block);
    TexManager.CleanUpBuffer();
    body->Initialize();
    if (anime != nullptr) {
        for (int i = 0; i < anime_count; i++) {
            anime[i].Initialize();
        }
        body->InitializeTexAnime(anime, anime_count);
    }
    body->LoadPackData2(pack, info, arena, block, arena, 0);
    if (body->frame != nullptr) {
        CFrameAttr attr;

        attr.clip_enable = false;
        attr.fog_enable = true;
        body->frame->SetAttr(attr, 1, 4);
    }
    body->SetPosition(pos);
    body->SetRotation(rot);
}

// _LOAD_MAIN_CHARA in an own event whose main character is another player's body: retail loads into the game's player's
// (MainChara); this loads into that body (its own block and the event's arena), or that player's own body again for the town's.
bool CoopEventLoadMainChara(char *model, char *info, CDataAlloc2<1> *arena) {
    if (g_event_player <= 0 || !Together() || EdEventInfo.main_character == nullptr || EdEventInfo.main_character == Chara) {
        return false;
    }
    const int      k = g_event_player - 1;
    CTexAnimeData *anime = nullptr;
    int            anime_count = 0;
    CCharacter    *body = CoopTownPlayerBody(k, &anime, &anime_count);

    if (body == nullptr || body != EdEventInfo.main_character) {
        return false;
    }
    Fishing &f = g_fishing[k];

    f.holds = f.posed = false;
    if (model == nullptr || std::strstr(model, "_turi") == nullptr) {
        return CoopTownPlayerBodyAgain(k);
    }
    LoadFile(model, read_buffer, nullptr);
    FishingModelInto(k, body, anime, anime_count, read_buffer, info, arena != nullptr ? arena : &g_parked_alloc[k]);
    f.holds = true;
    std::snprintf(f.info, sizeof f.info, "%s", info != nullptr ? info : "");
    std::fprintf(stderr, "coop-eventslots: player %d's own event loads %s into their own body (block %d) at link tick %lld\n", k + 1, model, CoopTownPlayerTextureBlock(k),
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
    return true;
}

// coop-statics: player k's body was loaded new (TownLoad: a joiner's copy, a resync) while they fish: the rod in its hand again, its motion where
// it stood. One who joined saw them fish with no rod, and the line hung from elsewhere on that copy: OUT OF SYNC. The model goes into memory of
// this copy's own: the shared arena holds the one their event loaded. DC_COOP_MUTATE=fisher_rod_lost (twin): the plain body, as before.
void CoopEventFishingBodyAgain(int k, CCharacter *body, CTexAnimeData *anime, int anime_count) {
    COOP_LOCAL_FN(cache) static unsigned char *memory[coop::kMaxPlayers] = {};
    COOP_LOCAL_FN(cache) static unsigned char *pack = nullptr;

    if (k < 1 || k >= coop::kMaxPlayers || !g_fishing[k].holds || !(g_fishing[k].on || g_parked[k].on || g_live_own == k + 1) || EdInteriorFlag != 0 ||
        !Together() || Mutated("fisher_rod_lost")) {
        return;
    }
    Fishing &f = g_fishing[k];
    char     model[] = "chara/c01d_turi.chr";

    if (pack == nullptr) {
        pack = new (std::align_val_t{64}) unsigned char[kArenaBytes];
    }
    if (memory[k] == nullptr) {
        memory[k] = new (std::align_val_t{64}) unsigned char[kArenaBytes];
    }
    CDataAlloc2<1> arena(-1);

    arena.base = memory[k];
    arena.limit = static_cast<int>(kArenaBytes / 16);
    arena.used = 0;
    if (LoadFile(model, pack, nullptr) == 0) {
        return;
    }
    FishingModelInto(k, body, anime, anime_count, reinterpret_cast<unsigned int *>(pack), f.info, &arena);
    if (f.posed) {
        int index = -1;

        body->motion_no = f.motion_no;
        body->motion_speed = f.motion_speed;
        if (tagMOTION_TYPE *const motion = body->GetMotionParam(f.motion_no, &index, nullptr, nullptr, nullptr); motion != nullptr) {
            MOTION_STATE &state = motion->state;

            state.time = f.times[0], state.blend = f.times[1], state.blend_step = f.times[2];
            state.frame = f.frames[0], state.next_frame = f.frames[1], state.motion_no = f.frames[2], state.playing_no = f.frames[3], state.blending = f.frames[4];
        }
    }
    std::fprintf(stderr, "coop-eventslots: player %d fishes: the rod is in their newly loaded body's hand again at link tick %lld\n", k + 1, (long long) NetplayLinkTick());
}

// The live engine starts an own event of player (1 up) together: its arena theirs (the town's buffers kept aside), their fishing
// set live. Returns the arena EdEventInit takes.
void *CoopEventSlotsLiveInitIn(void *work, int player, int event_no) {
    if (!Together() || EdInteriorFlag != 0 || player < 1 || player > coop::kMaxPlayers ||
        !(event_no > 0 && CoopWorldsPartnerRoomEvent(EdEventData, event_no) && CoopTownPlayerEventIsMap(event_no))) {
        return work;
    }
    const int k = player - 1;

    if (g_parked[k].on) {
        return work;
    }
    g_live_own = player;
    g_event_player = player;
    g_fishing[k].holds = false;
    FishSwap(k, false);
    g_town_arena = true;
    BuffersTake(g_town_buffers);
    if (g_buffers[k].valid) {
        BuffersPut(g_buffers[k]);
    }
    ArenaFresh(k);
    return &g_parked_alloc[k];
}

void CoopEventSlotsLiveInitOut(bool started) {
    if (g_live_own == 0 || g_event_player != g_live_own) {
        return;
    }
    const int k = g_live_own - 1;

    FishSwap(k, false);
    g_event_player = 0;
    if (!started) {
        OwnEventEnds(k, true);
        g_live_own = 0;
    }
}

// Around the live engine's step of that own event.
void CoopEventSlotsLiveIn() {
    if (g_live_own == 0 || CoopTownOwnTownEvent() != g_live_own) {
        return;
    }
    g_live_in = g_live_own;
    g_event_player = g_live_own;
    FishSwap(g_live_own - 1, false);
}

void CoopEventSlotsLiveOut() {
    if (g_live_in == 0) {
        return;
    }
    FishSwap(g_live_in - 1, false);
    g_event_player = 0;
    g_live_in = 0;
}

// Retail's event mode, the live event answering "fish": together, its player's own fishing (true: the town walks on).
bool CoopEventFishingStarts() {
    if (g_live_in == 0) {
        return false;
    }
    FishingStarts(g_live_in - 1, "the live event's answer");
    return true;
}

// The game's player's walk step: his own fishing set live around it while he fishes together; his fishing's Circle or Square
// starts his own event in his parked slot (retail's walk would have run it as the town's).
static bool                        g_walk_fishing = false;
COOP_SHARED(g_walk_fishing);
static std::optional<FishBuffersIn> g_walk_buffers;
COOP_LOCAL(g_walk_buffers, "the walk step's scope (CoopFishingWalkIn to WalkOut): engaged only inside one tick's step, never at a take or an apply");

static int g_merge_fisher = 0; // #311: the player whose fishing retail's mode is, by the merge's catch-up (1 up; 0 none known: the game's player's)
COOP_SHARED(g_merge_fisher);

void CoopFishingWalkIn() {
    // #311 (Jep, 12-07, the reporter's merge by her state while she fished apart: on both copies "player 1 fishes on their own
    // (carried from apart by the merge)", Toan fishing at the house door he came out of, her line his): retail's fishing apart is the
    // fishing of the player whose game that copy played, and a merge by a stayer's state brings it in as the state's, its player
    // 2-6's, not the game's player's (player 1's from the merge on, JoinerPlaysOwnGame). The merge's catch-up steps that state on both
    // copies alike (NetplayAlikeSource: the player whose state they step), so its fisher is known alike there and kept for the merge's
    // first walk step. DC_COOP_MUTATE=merge_fisher_player_one (twin): the game's player's (slot 0) whoever fished, as before.
    if (::GameMode != ED_MODE_FISHING) {
        g_merge_fisher = 0;
    } else if (const int source = NetplayAlikeSource(); source != 0 && !Together() && !Mutated("merge_fisher_player_one")) {
        if (g_merge_fisher != source) {
            std::fprintf(stderr, "coop-eventslots: retail's fishing is player %d's in the merge's catch-up (link tick %lld)\n", source, (long long) NetplayLinkTick());
        }
        g_merge_fisher = source;
    }
    // A merge into retail's fishing (begun apart, where the copy was its player's alone, the world the merge took his): together the town
    // never stays in that one mode; it is its fisher's own fishing from this step (the game's player's, or the merge state's player's
    // above), its set and buffers as retail left them, and the town walks (the arriver walks on beside it).
    const int fisher = g_merge_fisher > 0 ? g_merge_fisher - 1 : 0;

    if (::GameMode == ED_MODE_FISHING && !g_fishing[fisher].on && Together()) {
        BuffersTake(g_buffers[fisher]);
        g_buffers[fisher].valid = true;
        FishingStarts(fisher, "carried from apart by the merge");
        // coop-dayhouses: the board's clip point retail put on the town's ground apart is its fishing's own from here
        if (pEditGround != nullptr && !(pEditGround->clip_plane[3] <= 0.0f) && !Mutated("event_clip_shared")) {
            g_clip[fisher].on = true;
            std::memcpy(g_clip[fisher].at, pEditGround->clip_plane, sizeof g_clip[fisher].at);
            pEditGround->clip_plane[3] = -1.0f;
            ClipSay("player", fisher + 1, g_clip[fisher], "carried from apart, their own");
        }
        ::GameMode = ED_MODE_WALK;
        g_merge_fisher = 0;
    }
    g_walk_fishing = g_fishing[0].on && Together();
    if (!g_walk_fishing) {
        if (::GameMode == ED_MODE_FISHING && CoopWorldsPairApart()) {
            CatchPressForTest(GamePad); // (coop-fishing3: apart, retail's own fishing of this copy's player: the test's presses too)
        }
        return;
    }
    FeedPad(0, g_fishing[0].pad);
    g_event_player = 1;
    FishSwap(0, true);
    g_walk_buffers.emplace(0);
    CatchPressForTest(GamePad);
    // (DC_COOP_TEST_FISH_TRACE: his Cross as his fishing step will read it)
    if (static const bool on = TestEnvOn("DC_COOP_TEST_FISH_TRACE"); on && GamePad.On(0x40) != 0) {
        std::fprintf(stderr, "coop-eventslots: test: player 1's Cross while fishing (state %d): down %d, as the walk reads it %d, key lock %d, system message %d at link tick %lld\n",
                     chara_fishing, GamePad.Down(0x40), EdPadDown(0x40, 0xFFFF), (int) EdMoveCharaInfo.key_lock, EdSystemMesCheck(), (long long) NetplayLinkTick());
    }
}

void CoopFishingWalkOut() {
    if (!g_walk_fishing) {
        if (::GameMode == ED_MODE_FISHING && CoopWorldsPairApart()) {
            // (coop-fishing3: apart, this copy's player's fishing, traced. #311: in a merge's catch-up, which both copies step alike, the
            // state's fisher (g_merge_fisher), not each copy's own player: g_fish_state_now[0] on his copy, [1] on hers, OUT OF SYNC at 120)
            FishTrace(g_merge_fisher > 0 ? g_merge_fisher - 1 : coop::OwnPlayer().slot_or(0));
        }
        return;
    }
    FishTrace(0);
    // Test hook (DC_COOP_TEST_FISH_TICKS=<from>-<to>; coop-desync): player 1's fishing step at each link tick of the range, every copy, so a
    // rejoined copy's lines and the host's name the first tick and field their fishing parts on.
    // (numbers, not the variable's text: a test switch rides in the state set, and a pointer into the host's environment is not this copy's)
    const auto bound = [](int which) {
        long long from = 0, to = -1;

        return -1LL;
    };
    COOP_TEST_SWITCH(long long, fish_from, bound(0));
    COOP_TEST_SWITCH(long long, fish_to, bound(1));
    {
        if (fish_to >= 0 && NetplayLinkTick() >= fish_from && NetplayLinkTick() <= fish_to) {
            sceVu0FVECTOR at = {}, turn = {};

            if (Chara != nullptr) {
                Chara->GetPosition(at);
                Chara->GetRotation(turn);
            }
            std::fprintf(stderr, "coop-eventslots: test: fish tick %lld: state %d rod_top %a %a %a point0 %a %a %a point5 %a %a %a ukip0 %a %a %a hookp0 %a %a %a "
                                 "toan %a %a %a turn %a motion %d frame %a\n",
                         (long long) NetplayLinkTick(), chara_fishing, rod_top[0], rod_top[1], rod_top[2], point[0][0], point[0][1], point[0][2], point[5][0],
                         point[5][1], point[5][2], ukip[0][0], ukip[0][1], ukip[0][2], hookp[0][0], hookp[0][1], hookp[0][2], at[0], at[1], at[2], turn[1],
                         Chara != nullptr ? Chara->motion_no : -1, Chara != nullptr ? (double) Chara->motion_state : 0.0);
            std::fprintf(stderr, "coop-eventslots: test: fish window tick %lld: made %d len %d at %a no %d from %d page %d waiting %d wait %d rate %a lines %d blink %d "
                                 "fade %a in %d\n",
                         (long long) NetplayLinkTick(), EditMes1.mes_made, EditMes1.text_len, EditMes1.text_at, EditMes1.text_no, EditMes1.text_from,
                         EditMes1.page_from, EditMes1.waiting, EditMes1.wait, EditMes1.text_rate, EditMes1.win_line_num, EditMes1.blink, EditMes1.fade,
                         EditMes1.fade_in);
        }
    }
    g_walk_buffers.reset();
    FishSwap(0, true);
    g_event_player = 0;
    g_fishing[0].steps++;
    const int event = EdMoveCharaInfo.event_no;

    if (event == kFishQuit || event == kFishBait) {
        g_parked[0].queued = event;
        EdMoveCharaInfo.event_no = -1;
        EdMoveCharaInfo.system_event_no = -1;
        EdMoveCharaInfo.acted = false;
    }
    g_walk_fishing = false;
}

// The other players' fishing steps (CoopTownStep, where their walk would run).
void CoopFishingStepOthers() {
    // (coop-six5 N7: once a tick, whichever path asks first: her own event's or the walkers')
    static long long stepped = -1;

    if (!Together() || stepped == NetplayLinkTick()) {
        return;
    }
    stepped = NetplayLinkTick();
    for (const coop::PlayerNum joiner : coop::Joiners()) {
        const int k = joiner.slot();

        if (g_fishing[k].on && !g_parked[k].on) {
            FishStep(k);
        }
    }
}

// coop-pondfish (the developer, 11-19: "make it so the fish in the pond are synced"; the developer's rules of 11-19, for v0.2). Retail rolls a board's 4 or 5
// fish (rand) at each read of it (_LOAD_FISHING_DATA: FishingLoadFish), places them (_INIT_FISH), steps all six every frame against
// its one hook (FishingStepFish: CFish::Step's approach, nibble, bite, leave on rand) and draws them while its player fishes; the
// Cross hooks the one biting; a catch takes it out (FishingDeleteAngleFish: its kind -1) till the next read rolls fresh fish. Cause
// (coop-eventslots C): each fisher's own fishing set rolled fish of their own into their own arena, drawn on their own screen alone,
// so the others saw no fish in the water, nor the fish caught in the fisher's hand (the rc5b playtest 11-19: "p2 also cant actually
// see the fish p1 caught"), and two fishers at one board fished two different ponds. Now, in a co-op game (NetplayConfigured: the
// host alone too; a single-player START or CONTINUE stays retail), each pond retail's boards fish (kPondDefs: from the boards' own
// scripts, e01's program 11, e02's 13 and 14, e04's 12: their _LOAD_FISHING_DATA and _INIT_FISH, about the pond's Georama part
// where there is one) is one shared pond, always in the water: retail's roll of its fish and two more (6 or 7), made as the town
// loads, stepped every town tick on every copy (CoopPondTick) and drawn on every screen. A board read joins it (no roll). Every
// fisher fishes every fish: a fish goes for the nearest baited hook, as retail's to its one; its nibble and bite are at that hook
// and at any other hook right at it (BiteHook's reach, 1), where the first Cross takes it (the fishers step in player order: on one
// tick the lower player's); hooked it is on that fisher's line till landed or gone. A catch empties its slot: kPondRefillTicks later
// the slot rolls a fresh fish (retail's kinds and odds for that pond). Each one's rod, line, help bar and catch window stay their
// own; every screen draws each catch held up. DC_COOP_MUTATE=pond_own (twin): each fisher's own fish on their screen alone, as
// before; catch_hidden: a catch on its fisher's screen alone; pond_tie_upper: a bite at two hooks goes to the higher player;
// pond_refill_off: a caught fish's slot stays empty.
namespace {
constexpr int         kPondSlots = 8;   // a pond's fish slots (retail's 6: its 4 or 5 and two more need 7)
constexpr int         kPondExtra = 2;   // the developer, 11-19: retail's roll and two
constexpr int         kMostPonds = 2;   // a town's ponds (Matataki's two)
constexpr int         kPondBlock = 140; // pond j's fish texture block 140 + j (the town's bodies are 128 to 139)
// A slot refills 600 ticks (10 s) after its catch empties it: about one retail catch from the hook to the next float in the water
// (measured, her catch in tests/test_pondfish.py: hooked at link tick 929, standing again with the rod at 1369 (the fight's 120 and
// more, the catch held up, its window closed at once, FINISH's 120 and its motion: 440), the next cast to the float in the water
// 151; 591 in all, a human's reading of the window more). One fisher catching without a pause then keeps all but one fish of 6
// or 7; two keep 4 or 5: nobody waits on an empty pond.
constexpr int         kPondRefillTicks = 600;
constexpr std::size_t kPondFishBytes = (sizeof(CFish) * kPondSlots + 63) & ~static_cast<std::size_t>(63);
constexpr int         kPondMostWalls = 1024; // (_LOAD_FISHING_DATA's own limit)
constexpr std::size_t kPondWallBytes = sizeof(CCPoly) * kPondMostWalls;
constexpr std::size_t kPondModelBytes = 192 * 1024; // a slot's fish model (LoadFish: 143 KB measured)
constexpr std::size_t kPondBytes = kPondFishBytes + kPondWallBytes + kPondModelBytes * kPondSlots;

struct PondDef {
    int   map;      // the town (MapNo)
    int   spot;     // retail's fishing spot (its fish set, _LOAD_FISHING_DATA's first)
    int   part;     // the Georama part the board's script measures from (_GET_EDIT_PARTS_POS), -1: the numbers are the town's own
    float area[4];  // the board's fishing area: x0 z0 x1 z1 (about the part's place)
    float start[4]; // _INIT_FISH's box (its centre, at the water less 12, is where the fish start)
    float water;    // _LOAD_FISHING_DATA's water level
};
constexpr PondDef kPondDefs[] = {
    {0, 0, 12, {-100.0f, -100.0f, 100.0f, 100.0f}, {-50.0f, -50.0f, 50.0f, 50.0f}, -13.0f},        // Norune (e01 program 11)
    {1, 1, -1, {-1340.0f, -140.0f, -750.0f, 200.0f}, {-1181.0f, -10.0f, -964.0f, 50.0f}, -13.0f},  // Matataki (e02 13/14, its first)
    {1, 2, -1, {550.0f, 1000.0f, 1200.0f, 1200.0f}, {650.0f, 1120.0f, 1050.0f, 1209.0f}, -13.0f},  // Matataki (its second)
    {3, 4, 11, {-160.0f, -160.0f, 160.0f, 160.0f}, {-50.0f, -50.0f, 50.0f, 50.0f}, -5.0f},         // Muska Lacka (e04 program 12)
};

struct Pond {
    bool      on = false;
    int       def = -1;
    int       map = -1;
    int       spot = -1;
    CFish    *fish = nullptr;           // its slots, in its own arena
    int       num = 0;                  // the slots in use (6 or 7)
    CCPoly   *walls = nullptr;          // the fish's walls (the area's ground polygons), in its arena
    int       wall_count = 0;
    float     start[4] = {};            // where a fish starts (a fresh one too)
    int       line[kPondSlots] = {};    // the player (1 up) whose line holds the fish (hooked, fought, held up), 0 none
    int       target[kPondSlots] = {};  // the player (1 up) whose hook it goes for, 0 none
    int       refill[kPondSlots] = {};  // ticks left till an empty slot's fresh fish, 0 none
    float     hook[coop::kMaxPlayers][4] = {}; // each fisher's hook, bait and the bait's reach, as their last fishing step left them
    int       food[coop::kMaxPlayers] = {};
    float     reach[coop::kMaxPlayers] = {};
    long long recorded[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    long long made = -1;
    long long stepped = -1;
};
Pond g_ponds[kMostPonds];
alignas(64) unsigned char g_pond_arena[kMostPonds][kPondBytes];
COOP_SHARED(g_pond_arena);
// (R2 5d, Jep 11-28: an address is no meaning the copies share): its fish and walls by where they stand in its own arena.
std::uint32_t PondSum(int k) {
    coop::state::Fnv sum;
    Pond             p = g_ponds[k];
    const auto       at = [k](const void *q) { return q == nullptr ? -1LL : (long long) ((const unsigned char *) q - g_pond_arena[k]); };

    sum.Add(at(p.fish)), sum.Add(at(p.walls));
    p.fish = nullptr;
    p.walls = nullptr;
    __builtin_clear_padding(&p); // (v04-carrylint: padding is no value: a copy's own stack bytes there parted nothing a resync could mend)
    sum.Bytes(&p, sizeof p);
    return sum.value;
}
COOP_SHARED_SUM(g_ponds, PondSum, COOP_IMAGE_ONLY, "CoopEventSlotsSessionReset makes every pond Pond{}, on or not");
CCPoly g_pond_polys[kPondMostWalls + 64]; // (scratch: the area's polygons as the ground gives them, before the copy)
COOP_LOCAL(g_pond_polys, "scratch the pond's walls are read into before their copy in its arena");
bool   g_pond_joined[coop::kMaxPlayers] = {}; // the board read just joined a pond: _INIT_FISH leaves its fish where they swim
COOP_SHARED(g_pond_joined);
// The ponds' own clock: one a town tick (CoopPondTick), every copy alike (the link tick stands still apart). A fisher's hook is the
// pond's food on the tick it was given (their step comes before the tick's CoopPondTick).
long long g_pond_clock = 0;
COOP_SHARED(g_pond_clock);

// This copy's frames that drew the ponds (presentation only, for the test's trace), and each fisher's catch drawn here.
int g_pond_drawn_shown = 0;
COOP_LOCAL(g_pond_drawn_shown, "this copy's frames that drew the ponds (a test's trace)");
int g_catch_shown[coop::kMaxPlayers] = {};
COOP_LOCAL(g_catch_shown, "each catch drawn on this copy (a test's trace)");
int g_catch_hidden[coop::kMaxPlayers] = {};
COOP_LOCAL(g_catch_hidden, "each catch drawn on this copy (a test's trace)");
int g_catch_kind[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_catch_kind, "each catch drawn on this copy (a test's trace)");

bool PondsOn() {
    return !Mutated("pond_own");
}

// The town outdoors in a co-op game, where the ponds are.
bool PondsHere() {
    return PondsOn() && NetplayConfigured() && dc::game::mode == 2 && EdInteriorFlag == 0 && pEditGround != nullptr;
}

// The fisher (0 up) whose fishing runs now: the running own event's or fishing's player together; apart or alone, the game's player,
// whose retail fishing a merge carries as player 1's own (CoopFishingWalkIn), also in a catch-up's replay of another copy's world.
int PondFisher() {
    return Together() ? std::clamp(g_event_player - 1, 0, coop::kMaxPlayers - 1) : 0;
}

int PondOfFish(const CFish *fish) {
    for (int j = 0; fish != nullptr && j < kMostPonds; j++) {
        if (g_ponds[j].on && g_ponds[j].fish == fish) {
            return j;
        }
    }
    return -1;
}

bool BlockHolds(int block) {
    for (const CTexture &texture : TexManager.textures) {
        if (texture.block == block) {
            return true;
        }
    }
    return false;
}

std::string PondKinds(const Pond &p) {
    std::string out;

    for (int i = 0; i < p.num; i++) {
        out += (i > 0 ? " " : "") + std::to_string(p.fish[i].fish_kind);
    }
    return out;
}

// Slot i's fish: retail's LoadFish (its model in the slot's own part of the arena, the pond's block), at the start, in its walls.
void SlotLoad(int j, int i, int kind, bool textures_loaded) {
    Pond          &p = g_ponds[j];
    CDataAlloc2<1> slot(-1);

    slot.base = g_pond_arena[j] + kPondFishBytes + kPondWallBytes + kPondModelBytes * i;
    slot.limit = static_cast<int>(kPondModelBytes / 16);
    slot.used = 0;
    LoadFish(&p.fish[i], kind, kPondBlock + j, &slot, textures_loaded);
    sceVu0FVECTOR at = {0.5f * (p.start[0] + p.start[2]), kPondDefs[p.def].water - 12.0f, 0.5f * (p.start[1] + p.start[3]), 1.0f};

    p.fish[i].SetPosition(at);
    p.fish[i].SetCPoly(p.walls, p.wall_count);
    p.line[i] = 0;
    p.target[i] = 0;
    p.refill[i] = 0;
}

void PondMake(int j, int d) {
    const PondDef &def = kPondDefs[d];
    Pond          &p = g_ponds[j];
    float          x = 0.0f, z = 0.0f;

    if (def.part >= 0) {
        CMapParts *part = pEditGround->GetPartsObject(def.part);

        if (part == nullptr) { // (no pond built here: no board either)
            p = Pond{};
            return;
        }
        sceVu0FVECTOR at;

        part->GetPosition(at);
        x = at[0];
        z = at[2];
    }
    p = Pond{};
    p.on = true;
    p.def = d;
    p.map = def.map;
    p.spot = def.spot;
    p.made = NetplayLinkTick();
    p.start[0] = x + def.start[0];
    p.start[1] = z + def.start[1];
    p.start[2] = x + def.start[2];
    p.start[3] = z + def.start[3];
    p.fish = reinterpret_cast<CFish *>(g_pond_arena[j]);
    p.walls = reinterpret_cast<CCPoly *>(g_pond_arena[j] + kPondFishBytes);
    for (int i = 0; i < kPondSlots; i++) {
        new (&p.fish[i]) CFish();
    }
    CBoxVu0 area;

    area.min[0] = x + def.area[0];
    area.min[1] = -1000.0f;
    area.min[2] = z + def.area[1];
    area.max[0] = x + def.area[2];
    area.max[1] = 1000.0f;
    area.max[2] = z + def.area[3];
    p.wall_count = std::clamp(pEditGround->PickUpPoly(g_pond_polys, area, 0), 0, kPondMostWalls);
    std::memcpy(static_cast<void *>(p.walls), g_pond_polys, sizeof(CCPoly) * static_cast<std::size_t>(p.wall_count));
    TexManager.DeleteTextureBlock(kPondBlock + j);
    TexManager.CleanUpBuffer();
    p.num = (def.spot == 0 || def.spot == 4 ? 4 : 5) + kPondExtra; // (retail's FishNum, and two)
    for (int i = 0; i < p.num; i++) {
        SlotLoad(j, i, FishingRollKind(def.spot), i > 0);
    }
    std::fprintf(stderr, "coop-pondfish: the pond %d (spot %d, map %d) is made with %d fish [%s], %d walls, at (%.0f %.0f) at link tick %lld\n", j, p.spot, p.map, p.num,
                 PondKinds(p).c_str(), p.wall_count, 0.5f * (p.start[0] + p.start[2]), 0.5f * (p.start[1] + p.start[3]), (long long) NetplayLinkTick());
    std::fflush(stderr);
}
