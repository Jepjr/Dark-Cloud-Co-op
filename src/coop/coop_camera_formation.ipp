// coop_camera.cpp's part: the seat formation and the Moon seats. Included by coop_camera.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

bool SeatFormationSpot(int walker, const float *lead, float yaw, float *place, int *nudges) {
    if (walker < kFirstSeatRank || walker > kMaxPlayers) {
        return false;
    }
    static const float kRight[4] = {-9.0f, 9.0f, -27.0f, 27.0f}; // (his right hand +: walkers 3 to 6)
    float              taken[kMaxPlayers + 1][2] = {};
    int                count = 0;
    const Partner     &partner = OpeningPartner(); // (a floor's entrance: second in line (retail's partner spot), the others spread from it; coop-onepath S5: was player 2 by number)
    const bool         raw = CoopMutate("seat_formation_raw");

    taken[count][0] = lead[0];
    taken[count][1] = lead[2];
    count++;
    if (BodyLoaded(RecordSlot(partner))) { // (coop-ownobjsweep: shared state)
        taken[count][0] = partner.pos[0];
        taken[count][1] = partner.pos[2];
        count++;
    }
    for (int w = 3; w <= walker; w++) {
        const float right = kRight[w - 3];
        const float base_angle = atan2f(right, -kSeatFormationBack); // (in his frame: right his right hand, along his facing)
        const float base_reach = std::hypot(right, kSeatFormationBack);
        bool        found = false;

        *nudges = -1;
        for (int i = 0; i < (raw ? 1 : 39) && !found; i++) {
            static const float kScale[3] = {1.0f, 0.7f, 1.4f};
            const int          step = i % 13;
            const int          turn = (step + 1) / 2 * (step % 2 == 1 ? 1 : -1); // (0, +1, -1 .. +6, -6)
            const float        angle = base_angle + (float) turn * (PI / 6.0f);
            const float        reach = base_reach * kScale[i / 13];
            const float        r = reach * sinf(angle);
            const float        a = reach * cosf(angle);
            float              at[4] = {lead[0] + r * cosf(yaw) + a * sinf(yaw), lead[1], lead[2] - r * sinf(yaw) + a * cosf(yaw), 1.0f};
            float              ground = lead[1];
            bool               apart = true;

            for (int k = 0; k < count; k++) {
                apart = apart && std::hypot(at[0] - taken[k][0], at[2] - taken[k][1]) >= kSeatFormationApart;
            }
            if (raw || (apart && FormationGround(at[0], at[1], at[2], &ground) && PathClear(lead, at))) {
                at[1] = ground;
                sceVu0CopyVector(place, at);
                *nudges = i;
                found = true;
            }
        }
        if (!found) {
            place[0] = lead[0] + right * cosf(yaw) - kSeatFormationBack * sinf(yaw);
            place[1] = lead[1];
            place[2] = lead[2] - right * sinf(yaw) - kSeatFormationBack * cosf(yaw);
            place[3] = 1.0f;
        }
        taken[count][0] = place[0];
        taken[count][1] = place[2];
        count++;
    }
    return true;
}

// R3 S2b slice A (Jep 11-28, same rules for everyone): a floor's opening line. Second in line (retail's partner spot) is the joiner beside the
// game's player (BesidePlayer: the lowest joiner who plays); the others follow by number from rank 3 (a player numbered below it one rank
// further back than its number: with player 2 not playing and player 3 second, player 4 walks at rank 4). Before R3, the line was player 2's
// body and the ranks the numbers. (coop-onepath S2: second in line was the pair partner, NetplayPairPartner: with player 3 linked first and
// player 2 seated after, player 3 kept the partner spot and player 2 walked at rank 3; now the lowest who plays, one rule for every joiner.)
// DC_COOP_MUTATE=seat_line_by_number (twin): by number on slot 1's body, as before R3.
int OpeningRank(coop::MaybePlayer player) {
    const coop::PlayerNum second = coop::BesidePlayer();

    if (player.none()) {
        return 0;
    }
    const coop::PlayerNum who = player.get();
    const int             by_number = who.slot() + 1; // (a rank in line counts from the numbers)

    if (CoopMutate("seat_line_by_number") || who.host()) {
        return by_number;
    }
    return who == second ? 2 : who.slot() < second.slot() ? by_number + 1 : by_number;
}

// The body the opening's line is drawn on: the one second in line's (BesidePlayer), or the twin's slot 1.
const Partner &OpeningPartner() {
    return g_bodies[CoopMutate("seat_line_by_number") ? 1 : coop::BesidePlayer().slot()];
}

namespace {

void FormationLog(coop::PlayerNum player, int walker, const float *place, const float *lead, int nudges) {
    const Partner &partner = OpeningPartner(); // (R3 S2b slice A: the pair partner is second in line)
    const bool     has = partner.chara != nullptr && partner.loaded_chara >= 0;
    float          ground = 0.0f;
    // (for a test: the spot as the walk sees it, whatever chose it: ground under its feet, and the lead's way to it clear of walls)
    const bool     on_ground = FormationGround(place[0], place[1], place[2], &ground) && std::fabs(ground - place[1]) < 2.0f;
    const bool     reached = PathClear(lead, place);

    std::fprintf(stderr, "seats: player %d stands at its formation spot behind the lead on map %d at (%.0f %.0f %.0f), lead at (%.0f %.0f %.0f), partner at "
                         "(%.0f %.0f), nudged %d, on ground %d, reached %d (walker %d)\n",
                 player.n(), selectMapNo, place[0], place[1], place[2], lead[0], lead[1], lead[2], has ? partner.pos[0] : lead[0], has ? partner.pos[2] : lead[2], nudges,
                 (int) on_ground, (int) reached, walker);
}

} // namespace

static int MoonSeatBeamTick(); // (below)

bool EntranceSeatPose(coop::MaybePlayer who, bool end, float *place, float *yaw, int *motion, bool *shown, bool *stays) {
    const int walker = OpeningRank(who); // (R3 S2b slice A; 0 nobody)

    *stays = false;
    if (CoopMutate("seat_opening_off") || walker < 3 || (!end && (!FloorIntro() || !EntranceTogether()))) {
        return false;
    }
    const coop::PlayerNum player = who.get(); // (rank 3 up: a player)
    const Partner &partner = OpeningPartner(); // (R3 S2b slice A: the pair partner is second in line)
    const int      row = (walker - 2) / 2;
    const bool     mirrored = walker % 2 == 1;
    float          lead[4];
    float          axis_x[2], axis_z[2];

    PlayerDrawnPlace(lead, axis_x, axis_z);
    const float lead_yaw = atan2f(axis_z[0], axis_z[1]);

    // v0.3 follow-up (Jep 11-30, same rules for everyone): Moon Sea's pad has no walk-in, only each character's beam at its own spot round
    // the pad (MoonSpot: six spots, one a member): a seat stands at its member's spot and is shown as its beam reveals it, at the partner's
    // beam timing, and its beam is drawn as the partner's (EntranceBeamsDraw, MoonShownTick), as the lead and the partner are. Wave 6's
    // "keep it simple" formation (Jep 11-23) stays for the openings with a walk-in (the cave's stairs, the forest's niche, the temple's door).
    // DC_COOP_MUTATE=moon_seats_formation (twin): the formation at the end, hidden through the beams, as before.
    if (float moon_yaw = 0.0f; SpecialOpening() && MoonEntrance() && !CoopMutate("moon_seats_formation") && CurBody().loaded_chara >= 0 &&
                               MoonSpot(CurBody().loaded_chara, place, &moon_yaw)) {
        const int tick = MoonSeatBeamTick();

        *stays = false;
        *yaw = moon_yaw;
        *motion = 0;
        *shown = end || !BeamHides(tick);
        return true;
    }
    if (SpecialOpening()) {
        *stays = !end;
        *yaw = lead_yaw;
        *motion = 0;
        *shown = end;
        if (end) {
            int nudges = 0;

            SeatFormationSpot(walker, lead, lead_yaw, place, &nudges);
            FormationLog(player, walker, place, lead, nudges);
        }
        return true;
    }
    if (end || BodyObject(RecordSlot(partner)) == nullptr || partner.chara->frame == nullptr) {
        float turn = 0.0f;

        EntranceSpotPlace(lead, lead_yaw, mirrored ? 3 : 2, place, &turn, true);
        place[0] -= row * kSeatRowBack * axis_z[0];
        place[2] -= row * kSeatRowBack * axis_z[1];
        *yaw = lead_yaw + turn;
        *motion = 0;
        *shown = end; // (waiting: not drawn till the opening's end)
        return true;
    }
    // (its lane on the partner's own frame, not the lead's: the partner trails the lead's way, and seen from the lead's facing on a turn its
    // side went to nothing and a mirrored seat stood on it, 3.6 apart on the cave's stairs. The gap is the table's between walkers 2 and 3
    // along the way (the cave's 14: 7 either side of his way), to the partner's other side; a row back along the partner's facing.)
    sceVu0FVECTOR rotation;

    partner.chara->frame->GetRotation(rotation);
    const EntranceSpot *two = EntranceSpotFor(selectMapNo, 2);
    const EntranceSpot *three = EntranceSpotFor(selectMapNo, 3);
    const float         side2 = two != nullptr ? (two->own ? two->way_right : two->right) : kEntranceSide;
    const float         side3 = three != nullptr ? (three->own ? three->way_right : three->right) : -kEntranceSide;
    const float         gap = mirrored ? side2 - side3 : 0.0f; // (+: to the partner's left)
    const float         p_axis_x[2] = {cosf(rotation[1]), -sinf(rotation[1])};
    const float         p_axis_z[2] = {sinf(rotation[1]), cosf(rotation[1])};

    place[0] = partner.pos[0] + gap * p_axis_x[0] - row * kSeatRowBack * p_axis_z[0];
    place[1] = partner.pos[1];
    place[2] = partner.pos[2] + gap * p_axis_x[1] - row * kSeatRowBack * p_axis_z[1];
    place[3] = 1.0f;
    *yaw = rotation[1];
    *motion = partner.motion;
    *shown = !EntrancePartnerHidden(); // (its visible flag is the draw's, cleared before the seats step: the opening's own word)
    return true;
}

// coop-six6 (C3, N8 on a floor): where walker `walker` (3 up) stands as this floor's entrance ends: its table spot beside where the lead's
// walk-in ended (the record's end and facing), a row back past walker 3, as the together opening's seats end (EntranceSeatPose); on a map
// with its own opening rules (SpecialOpening), its formation spot behind that end (SeatFormationSpot). A player who arrived apart and is
// taken back into its group stood at that same end on its own copy, on top of the lead: it stands here instead. False: no walk-in of this
// floor recorded.
bool EntranceArrivalSpot(coop::MaybePlayer who, float *place, float *yaw) {
    const ArrivalTrail &t = g_arrival_trail;
    const int           walker = OpeningRank(who); // (R3 S2b slice A; 0 nobody)

    if (walker < kFirstSeatRank || t.key != FloorKey() || t.count <= 0) {
        return false;
    }
    const coop::PlayerNum player = who.get(); // (rank 3 up: a player)
    const float at[4] = {t.end[0], t.end[1], t.end[2], 1.0f};

    // v0.3 follow-up (same rules): on Moon Sea's pad a player taken back stands at its own member's spot round the pad, where its own copy's
    // beam put it (its own entrance there: the lead's spot is its member's, MoonEntranceTick), as the lead and the partner stand at theirs.
    // It was the formation spot behind the lead (the walk-in openings' rule), a jump from where its own copy had it. Twin moon_seats_formation.
    if (const int member = g_bodies[player.slot()].loaded_chara; MoonEntrance() && !CoopMutate("moon_seats_formation") && member >= 0 &&
                                                                     MoonSpot(member, place, yaw)) {
        std::fprintf(stderr, "seats: player %d stands at its own spot on Moon Sea's pad (%.0f %.0f %.0f), member %d (%s)\n", player.n(), place[0], place[1], place[2], member,
                     EntranceCharaName(member));
        return true;
    }
    if (SpecialOpening() && !CoopMutate("seat_opening_off")) {
        int nudges = 0;

        SeatFormationSpot(walker, at, t.end_yaw, place, &nudges);
        *yaw = t.end_yaw;
        FormationLog(player, walker, place, at, nudges);
        return true;
    }
    const int row = (walker - 2) / 2;
    float     turn = 0.0f;

    EntranceSpotPlace(at, t.end_yaw, walker % 2 == 1 ? 3 : 2, place, &turn, true);
    place[0] -= row * kSeatRowBack * sinf(t.end_yaw);
    place[2] -= row * kSeatRowBack * cosf(t.end_yaw);
    *yaw = t.end_yaw + turn;
    return true;
}

// v0.3 playtest 1 follow-up (Jep 11-30, the S11 assert in test_six6's Moon Sea row): the body beside the lead on the pad, the pair's other
// player: the pair step's (PairStepPlayer), or player 1's while that is the game's player (her floor's opening scene before his walk-in is a
// walker: ResidentPlayer() 2, the pair partner 2), as ViewSlot. The beams and the shown line read "the partner" in their caller's scope, the
// pair's, which was the game's player's own slot there: a record no step keeps (the runtime lint's "resident's body", rva of
// EntranceBeamsDraw and MoonShownTick). DC_COOP_MUTATE=resident_body_read (twin): the caller's scope, as before.
static int MoonPartnerSlot() {
    const int pair = StepBesideSlot();

    return pair == ResidentPlayer() - 1 && !CoopMutate("resident_body_read") ? PlayerSlot(1) : pair;
}

// v0.3 follow-up: a seat's beam on Moon Sea's pad plays at the partner's (the pair's other body's) beam clock; -1 none.
static int MoonSeatBeamTick() {
    BodyScope partner(MoonPartnerSlot());

    return PartnerBeamTick();
}

// The seats (players 2-6 neither the game's player nor the pair's: rank 3 up in the opening's line) whose beams Moon Sea's pad plays.
// coop-a3-moonseat (same rules, found by A3's typing): it took players 3-6 by number, so a player 2 seated behind a pair partner 3 (the
// lobby gave the first joiner seat 3, player 2 came after) stood in the opening's line at rank 3 but never beamed onto the pad: its body
// just appeared at its spot. The line's rank (OpeningRank) is the rule, whatever the number. DC_COOP_MUTATE=moon_seats_by_number (twin):
// players 3-6 by number, as before.
static bool MoonSeat(coop::PlayerNum player) {
    const bool seat = player.joiner() && (!CoopMutate("moon_seats_by_number") || player != coop::PlayerNum{2});

    return seat && NetplayJoinerPlays(player) && player != coop::PlayerFromWire(ResidentPlayer()) && player.slot() != StepBesideSlot() &&
           OpeningRank(player) >= 3 && !CoopMutate("moon_seats_formation");

}

// Every tick (ArrivalTrailTick): each character's showing on the pad, on stderr (x-entrance's moon cases read it): who, as the
// lead or the partner, at which beam clock, from which spot.
void MoonShownTick() {
    COOP_LOCAL_FN(log) static int  key = -1000;
    COOP_LOCAL_FN(log) static bool shown[2] = {false, false};

    if (!MoonEntrance() || MoonEntranceClock() < 0 || g_moon.reveal < 0) {
        return;
    }
    if (key != g_moon.key) {
        key = g_moon.key;
        shown[0] = shown[1] = false;
    }
    const int   lead_chara = EntranceLeadChara();
    const bool  lead_hidden = EntranceLeadHidden();
    BodyScope   partner(MoonPartnerSlot()); // (the pair's other body: MoonPartnerSlot)
    const int   chara[2] = {lead_chara, CurBody().loaded_chara};
    const bool  hidden[2] = {lead_hidden, EntrancePartnerHidden()};
    const char *role[2] = {"lead", "partner"};

    for (int i = 0; i < 2; i++) {
        sceVu0FVECTOR spot;
        float         yaw = 0.0f;

        if (!shown[i] && !hidden[i] && (i == 0 || CurBody().chara != nullptr) && MoonSpot(chara[i], spot, &yaw)) {
            shown[i] = true;
            std::fprintf(stderr, "coop: moon entrance: %s %s shown at beam clock %d (the script's reveal %d), its spot (%.1f %.1f %.1f)\n", role[i],
                         EntranceCharaName(chara[i]), MoonEntranceClock(), g_moon.reveal, spot[0], spot[1], spot[2]);
        }
    }
    // (v0.3 follow-up: each seat on the pad too, as its beam reveals it, at the partner's beam clock)
    COOP_LOCAL_FN(log) static int  seat_key = -1000;
    COOP_LOCAL_FN(log) static bool seat_shown[kMaxPlayers] = {};

    if (seat_key != g_moon.key) {
        seat_key = g_moon.key;
        std::fill(std::begin(seat_shown), std::end(seat_shown), false);
    }
    const int tick = MoonSeatBeamTick();

    for (coop::PlayerNum player : coop::Joiners()) { // (MoonSeat: the seats, rank 3 up)
        if (seat_shown[player.slot()] || !MoonSeat(player) || BeamHides(tick)) {
            continue;
        }
        BodyScope     seat(player.slot());
        sceVu0FVECTOR spot;
        float         yaw = 0.0f;

        if (CurBody().chara != nullptr && CurBody().loaded_chara >= 0 && MoonSpot(CurBody().loaded_chara, spot, &yaw)) {
            seat_shown[player.slot()] = true;
            std::fprintf(stderr, "coop: moon entrance: player %d %s shown at beam clock %d (the script's reveal %d), its spot (%.1f %.1f %.1f), stands at (%.1f %.1f %.1f)\n",
                         player.n(), EntranceCharaName(CurBody().loaded_chara), MoonEntranceClock(), g_moon.reveal, spot[0], spot[1], spot[2], CurBody().pos[0],
                         CurBody().pos[1], CurBody().pos[2]);
        }
    }
}

namespace {

// The beam's own model (the retail actor's pack and motion), one posed per character: draw only, loaded once a floor.
constexpr int kBeamBlock = 0x3F; // (on a floor, no other user: the lobby's sixth model's, in the title)

struct BeamModel {
    CCharacter    *body = nullptr;
    CTexAnimeData *tex_anime = nullptr;
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    int            floor = -1000;
} g_beam;
COOP_LOCAL(g_beam, "Moon Sea's beam model, draw only, on this copy's heap");

bool BeamReady() {
    const int floor = FloorKey();
    bool      block_there = false;

    for (const CTexture &texture : TexManager.textures) {
        block_there = block_there || (texture.name[0] != 0 && texture.block == kBeamBlock);
    }
    if (g_beam.floor == floor && block_there) {
        return true;
    }
    if (g_beam.body == nullptr) {
        g_beam.body = new CCharacter();
        g_beam.tex_anime = new CTexAnimeData[64];
        g_beam.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        g_beam.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }
    g_beam.floor = -1000;

    int  size = 0;
    char path[] = "dun/d05/effect/d05taiho.chr";

    if (LoadFile(path, g_beam.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        return false;
    }
    TexManager.DeleteTextureBlock(kBeamBlock);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    g_beam.arena.base = g_beam.model;
    g_beam.arena.buffer = g_beam.model;
    g_beam.arena.used = 0;
    g_beam.arena.limit = kModelQuads;

    CCharacter *body = g_beam.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        g_beam.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(g_beam.tex_anime, 64);
    body->LoadPackData2(g_beam.pack, (char *) "info.cfg", &g_beam.arena, kBeamBlock, &g_beam.arena, 0);
    if (body->frame == nullptr) {
        return false;
    }
    body->FootSoundEnable(0);
    body->EventEnable(0);
    g_beam.floor = floor;
    std::printf("coop: moon entrance: the beam's model loaded for the characters' own beams\n");
    return true;
}

// One beam, posed beam_tick ticks into the retail motion 2, at a character's spot.
void DrawBeam(int chara, int beam_tick) {
    sceVu0FVECTOR place;
    float         yaw = 0.0f;
    CCharacter   *body = g_beam.body;
    int           index = -1;

    body->motion_no = 2;
    tagMOTION_TYPE *motion = body->GetMotionParam(2, &index, nullptr, nullptr, nullptr);

    if (motion == nullptr || motion->motion_info == nullptr || index < 0 || !MoonSpot(chara, place, &yaw)) {
        return;
    }
    const MOTION_INFO &info = motion->motion_info[index];
    const float        speed = info.speed > 0.0f ? info.speed : 1.0f;

    motion->state.motion_no = index;
    motion->state.playing_no = index;
    motion->state.blending = 0;
    motion->state.time = std::min(info.start + beam_tick * speed, static_cast<float>(info.end) - 0.01f);
    place[1] += 1.0f; // (the beam at the pad's height: the script stands the player 1 below it)
    body->SetPosition(place);
    body->SetRotation(0.0f, yaw, 0.0f);
    body->fade[0] = 1.0f;
    SetMotionEX(body->frame, motion, motion->motion_info, &motion->state, motion->frame_info);
    body->Draw();
}

} // namespace

// Draw only (CoopDraw, every copy): the beam of each character on the floor whose beam plays now, at its own spot.
void EntranceBeamsDraw() {
    if (!MoonOpening() || g_moon.length <= 0) {
        return;
    }
    struct Beam {
        int chara;
        int tick;
    } beams[2 + kMaxPlayers];
    int n = 0;

    beams[n++] = {EntranceLeadChara(), EntranceWalkOn() && g_arrival_walk.player == coop::kHost && !EntranceWalkByPartner() ? MoonWalkClock() : LeadBeamTick()};
    if (BodyScope partner(MoonPartnerSlot()); CurBody().chara != nullptr && CurBody().loaded_chara >= 0) { // (the pair's other body: MoonPartnerSlot)
        beams[n++] = {CurBody().loaded_chara, PartnerBeamTick()};
    }
    // (v0.3 follow-up: each seat's own beam at its member's spot, at the partner's beam clock)
    if (const int seat_tick = MoonSeatBeamTick(); seat_tick >= 0) {
        for (coop::PlayerNum player : coop::Joiners()) { // (MoonSeat: the seats, rank 3 up)
            if (!MoonSeat(player)) {
                continue;
            }
            BodyScope seat(player.slot());

            if (CurBody().chara != nullptr && CurBody().loaded_chara >= 0) {
                beams[n++] = {CurBody().loaded_chara, seat_tick};
            }
        }
    }
    bool any = false;

    for (int i = 0; i < n; i++) {
        any = any || (beams[i].tick >= 0 && beams[i].tick < g_moon.length);
    }
    if (!any || !BeamReady()) {
        return;
    }
    TexManager.ReloadTexture(Vif1Packet, kBeamBlock);
    g_beam.body->TextureAnime(kBeamBlock);
    for (int i = 0; i < n; i++) {
        if (beams[i].tick >= 0 && beams[i].tick < g_moon.length) {
            DrawBeam(beams[i].chara, beams[i].tick);
        }
    }
}

} // namespace coop

// coop-camflash2 (the cave entry camflash measured: P2 following P1 in saw her own arrival's camera for a frame before his opening
// scene): what this tick's floor draw was drawn from: 1 the other's scene view, 0 another camera, -1 no floor draw this tick (a
// menu's). The arrival's black (ArrivalHoldNow) lifts for that view, and it asks after the draw, in the present (GameRenderTick,
// and the display frames up to the next tick), while the view's freshness (CoopWorldsSceneView: his latest view heard within
// 500 ms) can change in between: his first view landed after her draw had chosen her own arrival's camera, so that frame came
// out of the black. The hold now goes by the view the frame was drawn from. Set by the floor draw (CoopViewChoose), cleared as
// each tick starts (CoopViewTickStart, from NetplayFrameStart), so it is always the tick's own, up to the next one.
static int g_view_drawn_from = -1;
COOP_LOCAL(g_view_drawn_from, "what this copy's floor draw took this tick (its screen's hold; R2 step 4: it parted the 3-player seeds)");
static int g_view_his_black = -1; // (the black of the other's view this tick's draw took; -1 none)
COOP_LOCAL(g_view_his_black, "the other's view's black this copy's draw took (draw only)");
static int g_view_black = 0;      // (this tick's floor draw's screen black, the other's curtain included)
COOP_LOCAL(g_view_black, "this copy's floor draw's screen black (draw only)");

// coop-six5 F0b: the floor's view presents this copy's own body: player 2's the partner slot (as before), players 3-6 their own slot
// (ViewSlot), each its own camera. DC_COOP_MUTATE=view_partner_slot (twin): player 2's copy alone, the partner slot, as before.
// R3 S11 (Jep 11-29): and not while this copy's own player is the game's player (ResidentPlayer(): a joiner's copy apart, or in her floor's
// scene): its body is the globals, the floor's own view and frame retail's; its slot is a record no step keeps (read in the view's scope,
// CameraViewSlot: the runtime lint's "resident's body"). DC_COOP_MUTATE=resident_body_read (twin): its slot's, as before.
static bool ViewOwn() {
    return CoopMutate("view_partner_slot") ? coop::LinkPlayer() == coop::PlayerNum{2} : PresentsOwnBody() && !ScopeIsResident();
}
// coop-p2rot90: in play on a floor, this copy's screen shows its own body's camera (in the scope of the view's slot), not the game's.
bool OwnBodyCameraShown() {
    return ViewOwn() && CurCamera().ready && CurBody().visible && CurCamera().camera != nullptr && !CoopMutate("shared_cameras");
}
// (the camera's view slot: coop_core.hpp ViewSlot; the twin's slot 1, as before)
static int CameraViewSlot() {
    return CoopMutate("view_partner_slot") ? PlayerSlot(2) : ViewSlot(); // (the twin's: slot 1, as outside any scope, by number: R3 S11)
}

// R3 S11 (Jep 11-29): a copy presenting the game's player views the pair's other player beside it: the pair partner's body, or, when the
// pair partner is the game's player (a joiner's copy apart: its own player in the globals), player 1's record (not on this floor). It took
// the game's player's own slot there, a record no step keeps (twin resident_body_read: as before).
int coop::ViewSlot() {
    const int pair = coop::BesidePlayer().slot(); // (coop-onepath S5: was the pair partner's, PairBodySlot)

    return PresentsOwnBody()                                                         ? OwnSlot()
           : pair == ResidentPlayer() - 1 && !CoopMutate("resident_body_read") ? PlayerSlot(1)
                                                                                     : pair;
}

int CoopViewDrewScene() {
    return g_view_drawn_from;
}

void CoopViewTickStart() {
    g_view_drawn_from = -1;
    g_view_his_black = -1;
}

int CoopScreenBlack() {
    const CDispCtrl &curtain = DispFade__3;
    // (the curtain is drawn while it fades, in or out, even held at its end: CDispCtrl::FadeIn, FadeOut)
    const bool  fading = (curtain.mode == DispFadeMode::FadeIn || curtain.mode == DispFadeMode::FadeOut) &&
                        !(curtain.rate == 0.0f && curtain.speed == 0.0f);
    const float c = fading ? std::clamp(curtain.rate, 0.0f, 128.0f) / 128.0f : 0.0f;
    float       fade[4] = {};

    EdGetFadeColor(fade);
    const float e = std::clamp(fade[3], 0.0f, 128.0f) / 128.0f;

    return (int) std::lround(128.0f * (1.0f - (1.0f - c) * (1.0f - e)));
}

// coop-menutpose: the point the last floor draw's camera looked at (her screen's view behind her menu: x-descent's row).
static sceVu0FVECTOR g_view_drawn_ref = {};
COOP_LOCAL(g_view_drawn_ref, "what this copy's last floor draw looked at (a test's line)");

static int g_view_chosen = 0;
COOP_LOCAL(g_view_chosen, "why the floor draw chose its view (this copy's draw, R2 step 4: it parted the dungeon fixture)");

int CoopViewChosenWhy() {
    return g_view_chosen;
}

void CoopViewDrawnRef(float *ref) {
    sceVu0CopyVector(ref, g_view_drawn_ref);
}

int CoopViewBlack(int *his) {
    if (his != nullptr) {
        *his = g_view_his_black;
    }
    return g_view_black;
}

// The other's view drawn as black as the other's screen showed it: a curtain over this frame's own black, last in the floor's
// draw as the game's own fades are (DrawDungeon ends with them).
static void SceneViewCurtain() {
    const int mine = CoopScreenBlack();

    g_view_black = mine;
    if (g_view_drawn_from != 1 || g_view_his_black <= mine || !CoopWorldsSceneBlackKept()) {
        return;
    }
    // (over a black already this dark: the rest of the way to the other's)
    const float open = (1.0f - g_view_his_black / 128.0f) / (1.0f - std::min(mine, 127) / 128.0f);
    const auto  alpha = (unsigned char) std::lround(128.0f * std::clamp(1.0f - open, 0.0f, 1.0f));

    for (int x = 0; x < 640; x += 64) {
        for (int y = 0; y < SCREEN_HALF_HEIGHT; y += 32) {
            CRect_i_ rect;

            rect.x = x * 16; // (12.4 fixed point, as DrawCurtain's)
            rect.y = y * 16;
            rect.width = 1024;
            rect.height = 512;
            MGFillBox(rect, 0, 0, 0, alpha);
        }
    }
    g_view_black = g_view_his_black;
}

static void CoopViewChoose() {
    LintSite site("camera view"); // (R3 S11: its reads named on the lint's lines)
    // coop-cutsceneview: this copy's floor start held for the other's opening scene of it: that scene's camera, as the
    // other copy draws it, on this copy's build of the same floor (its player stands in for the other's: ScenePoseTick).
    // Apart, the link down: not only with a camera each.
    sceVu0FVECTOR eye;
    sceVu0FVECTOR ref;
    float         roll = 0.0f;
    const bool    scene = CoopWorldsSceneView(eye, ref, &roll);

    g_view_drawn_from = scene ? 1 : 0; // coop-camflash2: what this tick's floor draw took (CoopViewDrewScene)
    g_view_his_black = scene ? CoopWorldsSceneViewBlack() : -1; // (and how black the other's screen showed it)

    sceVu0FVECTOR arrival_eye;
    sceVu0FVECTOR arrival_ref;
    const bool    arrival = !scene && ArrivalWalkView(arrival_eye, arrival_ref);
    // coop-xiaogap2: this copy's player jumping a Xiao gap: the cutscene's camera rig, posed at the jump's tick (draw only)
    CCameraFollow *const gap = scene || arrival ? nullptr : SpotJumpCamera();

    // coop-menutpose (the developer's rc4 playtest: "if P1 leaves while P2 has the menu open, they get warped to the floor exit"): her stay
    // waiting under her menu keeps her body where she stood (CoopWorldsStayKeepsBody); apart there are no cameras each (the link is
    // down), so the floor drew from the game's camera, which follows the one who left (his Toan at the gate he took). Her own camera,
    // as the link left it, till her close's stay makes it the game's (PlayerCameraFromPartner). Draw only.
    const bool kept_body = CoopWorldsStayKeepsBody() && CurCamera().camera != nullptr && CurCamera().ready;

    // coop-chestcam (Jep's rc4 playtest: "Xiao opened a chest after P1 left the dungeon and it didn't play the cinematic camera
    // change when the opening animation was playing"): this copy's own presentation engine frames its view whether or not the
    // cameras are independent. Apart (the link down) NetplayLocalPlayer() is 0, so IndependentCameras() is off; her engine ran
    // (coop-bigchestp2) and set its camera, but the draw never got past this line to take it: her play camera through the opening.
    // Any copy whose own player opens, any player, linked or apart. DC_COOP_MUTATE=chestcam_linked_only (twin): as before.
    const bool engine = PresentEngineView() != nullptr && !CoopMutate("chestcam_linked_only");

    g_view_active = IndependentCameras() || scene || arrival || gap != nullptr || kept_body || engine;
    g_view_swapped = false;
    // coop-splitscreen (the developer's playtest 2 crash, player 1's chest in the cave apart): whose frame the floor is drawn round is decided
    // each frame too: this copy's own player's, unless this copy is player 2's with her body loaded (her view round her). Before,
    // only a scene or an arrival set it and nothing put it back: player 1's own chest drew round the partner's frame (null apart:
    // the crash). DC_COOP_MUTATE=viewframe_stale (the twin): kept from the last frame that set it, as before.
    if (!CoopMutate("viewframe_stale")) {
        g_view_own_frame = !ViewOwn() || CurBody().chara == nullptr || CurBody().chara->frame == nullptr;
    }
    g_view_private = false;
    g_view_eye_on = false;

    if (!g_view_active) {
        return;
    }

    g_view_shown = NowCamera__3;

    if (scene) {
        if (g_view_scene == nullptr) {
            g_view_scene = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
        }

        CopyCamera(g_view_scene, NowCamera__3);
        g_view_scene->follow_on = 0;
        g_view_scene->roll = roll;
        sceVu0CopyVector(g_view_scene->pos, eye);
        sceVu0CopyVector(g_view_scene->next_pos, eye);
        sceVu0CopyVector(g_view_scene->ref, ref);
        sceVu0CopyVector(g_view_scene->next_ref, ref);
        NowCamera__3 = g_view_scene;
        g_view_swapped = true;
        g_view_own_frame = true;
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    if (kept_body) {
        NowCamera__3 = CurCamera().camera;
        g_view_swapped = true;
        return;
    }

    // coop-arrivalcam: the arriver's walk from the stairs, on its own copy: the arrival's own camera (draw only).
    if (arrival) {
        if (g_view_arrival == nullptr) {
            g_view_arrival = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
        }

        CopyCamera(g_view_arrival, NowCamera__3);
        g_view_arrival->follow_on = 0;
        g_view_arrival->roll = 0.0f;
        sceVu0CopyVector(g_view_arrival->pos, arrival_eye);
        sceVu0CopyVector(g_view_arrival->next_pos, arrival_eye);
        sceVu0CopyVector(g_view_arrival->ref, arrival_ref);
        sceVu0CopyVector(g_view_arrival->next_ref, arrival_ref);
        NowCamera__3 = g_view_arrival;
        g_view_swapped = true;
        // (the floor drawn round the arriver: her member on her copy, while it is loaded; his player on his)
        g_view_own_frame = !ViewOwn() || CurBody().chara == nullptr || CurBody().chara->frame == nullptr;
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    // coop-xiaogap2: the gap's cutscene camera on the jumper's copy (the view put back after the draw, ViewEnd).
    if (gap != nullptr) {
        NowCamera__3 = gap;
        g_view_swapped = true;
        g_view_private = true;
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    // coop-opt7: this copy's own presentation engine (its player's chest, run on this copy alone): its camera, draw only.
    if (CCameraFollow *own = PresentEngineView(); own != nullptr) { // (coop-atlaframe: or its held view)
        NowCamera__3 = own;
        g_view_swapped = true;
        g_view_private = true;
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    // coop-openercam: her chest opening, on her copy: its own camera, as his presentation has his (OpeningCamera).
    if (ViewOwn() && CurBody().visible && OpeningCamera() != nullptr) {
        NowCamera__3 = OpeningCamera();
        g_view_swapped = true;
        g_view_private = true;
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    if (!OwnBodyCameraShown()) { // coop-p2rot90: the one rule the steer row reads too (SteerOwnAngle)
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    // coop-p2atla: through the player's Atla presentation (its own camera, SubCamera, framing him) her copy
    // keeps her camera (Jep: "P2's camera still switches to Toan to watch the Toan Atla opening animation").
    // DC_COOP_MUTATE=atlacam shows his presentation, as before (the twin).
    const bool atla_task = gameTask == GAME_TASK_ATRA_GET_INIT || gameTask == GAME_TASK_ATRA_GET_LOOP;
    bool       atla = atla_task && !CoopMutate("atlacam");

    // coop-openercam: and through his chest, gate key and attachment presentations too (their camera is SubCamera, framing
    // him); his presentation's hidden monsters, effects and minimap and its fade stay off her screen. DC_COOP_MUTATE=openercam
    // shows his presentation on her screen, as before (the twin; atlacam still shows his Atla's).
    bool his = PresentationTask(gameTask) && !CoopMutate("openercam") && (!atla_task || atla);

    if (his) {
        OtherPresentationBegin();
    } else {
        OtherPresentationTail();
    }

    // coop-p2actions: her first-person view (her R2, retail's GAME_TASK_EYE_CAMERA for her): her own copy draws from her eye along
    // the view's angles, as EyeCamera puts retail's camera, and leaves her body out (CoopDraw). Draw only: the view's state is the
    // step's, the camera here a copy for this draw. The other copy keeps its own camera and sees her stand and turn.
    if (PartnerFirstPerson() && NowCamera__3 == &MainCamera__4) {
        sceVu0FVECTOR eye_at;
        sceVu0FVECTOR eye_ref;

        if (g_view_eye == nullptr) {
            g_view_eye = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
        }

        PartnerEyeView(eye_at, eye_ref);
        CopyCamera(g_view_eye, CurCamera().camera);
        g_view_eye->follow_on = 0;
        g_view_eye->roll = 0.0f;
        sceVu0CopyVector(g_view_eye->pos, eye_at);
        sceVu0CopyVector(g_view_eye->next_pos, eye_at);
        sceVu0CopyVector(g_view_eye->ref, eye_ref);
        sceVu0CopyVector(g_view_eye->next_ref, eye_ref);
        NowCamera__3 = g_view_eye;
        g_view_swapped = true;
        g_view_eye_on = true;
        g_view_eye_slot = CurSlot(); // (the own body's: ViewSlot's scope)

        // (x-p2-eye: this draw's view, once every 10 draws)
        if (static const bool traced = TestEnvOn("DC_COOP_TEST_P2_EYE"); traced) {
            COOP_LOCAL_FN(log) static int draws = 0;

            if (draws++ % 10 == 0) {
                std::fprintf(stderr, "coop: test: p%d eye: her copy draws from her eye (%.1f %.1f %.1f) to (%.1f %.1f %.1f), her at (%.1f %.1f %.1f), her body left out of %d draws, other bodies drawn %d (player %d's view)\n",
                             TestJoinerPlayer(), eye_at[0], eye_at[1], eye_at[2], eye_ref[0], eye_ref[1], eye_ref[2], CurBody().pos[0], CurBody().pos[1], CurBody().pos[2], g_view_eye_skips,
                             g_view_eye_others, coop::BodyPlayerNo().n());
            }
        }
        CamTestView(NowCamera__3, g_view_shown);
        return;
    }

    if (NowCamera__3 == &MainCamera__4 || atla || his) {
        NowCamera__3 = CurCamera().camera;
        g_view_swapped = true;
    } else if (FloorIntro()) {
        // The opening's own camera, moved by where the partner stands from the player.
        if (g_view_moved == nullptr) {
            g_view_moved = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
        }

        CopyCamera(g_view_moved, NowCamera__3);

        // From where the player is drawn: under the cave's scene node CharaMain.pos is (0 0 0).
        sceVu0FVECTOR player;
        float         axis_x[2];
        float         axis_z[2];

        PlayerDrawnPlace(player, axis_x, axis_z);

        for (int i = 0; i < 3; i++) {
            float shift = CurBody().pos[i] - player[i];

            g_view_moved->pos[i] += shift;
            g_view_moved->ref[i] += shift;
            g_view_moved->next_pos[i] += shift;
            g_view_moved->next_ref[i] += shift;
            g_view_moved->follow[i] += shift;
        }

        NowCamera__3 = g_view_moved;
        g_view_swapped = true;
    }

    CamTestView(NowCamera__3, g_view_shown);
}

// Test hook (DC_COOP_TEST_OPENER_VIEW=1, x-opener-view): each draw on a floor, what it drew from and what a presentation
// left on the screen, by the press clock. Read only.
static void LogOpenerView() {
    static const bool log = TestEnv("DC_COOP_TEST_OPENER_VIEW") != nullptr;

    if (!log || NowDngMap == nullptr) {
        return;
    }

    const char *camera = NowCamera__3 == &MainCamera__4 ? "own"
                         : NowCamera__3 == CurCamera().camera && CurCamera().camera != nullptr ? "own"
                         : NowCamera__3 == &SubCamera ? "presentation"
                         : NowCamera__3 == g_view_scene && g_view_scene != nullptr ? "scene"
                         : NowCamera__3 == g_view_moved && g_view_moved != nullptr ? "opening-moved"
                         : NowCamera__3 == OpeningCamera() && OpeningCamera() != nullptr ? "opening"
                                                                                       : "other";
    const CDispCtrl &fade = DispFade__3;

    // coop-atlaopen: and the projection drawn with (her Atla's zoom keys), the scale her chest's item was last drawn at,
    // whether she holds it up, and where her body stands and turns.
    float turn[4] = {};
    // coop-openpos: and where her frame stands and where its skeleton's root is drawn (her opening's motion carries the body
    // out from the frame on the box), and his frame and root, for retail's own presentation beside hers.
    float frame_at[2] = {};
    float body_at[2] = {};
    float his_at[2] = {CharaFrame->position[0], CharaFrame->position[2]};
    float his_body[2] = {his_at[0], his_at[1]};
    auto  root = [](CFrame *frame, float *at) {
        if (frame != nullptr && frame->child != nullptr) {
            sceVu0FMATRIX matrix;

            frame->child->GetLWMatrix(matrix);
            at[0] = matrix[3][0];
            at[1] = matrix[3][2];
        }
    };

    if (CurBody().chara != nullptr && CurBody().chara->frame != nullptr) {
        CurBody().chara->frame->GetRotation(turn);
        frame_at[0] = body_at[0] = CurBody().chara->frame->position[0];
        frame_at[1] = body_at[1] = CurBody().chara->frame->position[2];
        root(CurBody().chara->frame, body_at);
    }

    root(CharaFrame, his_body);

    std::fprintf(stderr, "coop-debug: opener view clock %lld p%d task 0x%x opening %d camera %s monsters %s fade %d proj %.1f item %.2f "
                 "hold %d her (%.1f %.1f) turn %.2f light %.0f frame (%.1f %.1f) body (%.1f %.1f) his (%.1f %.1f) his body (%.1f %.1f) "
                 "box %.1f curtain %.0f glow %.1f opener_pres %d\n",
                 (long long) NetplayTestPressClock(), coop::LinkPlayer().n(), (unsigned) gameTask, PartnerPresenting() ? 1 : 0,
                 camera, CMonUnitHyde == 0 && CEffectHyde == 0 ? "shown" : "hidden", fade.mode == DispFadeMode::FadeOut || fade.mode == DispFadeMode::FadeIn ? (int) fade.rate : 0,
                 MGGetProjection(), PartnerItemDrawn(), CurBody().open_hold ? 1 : 0, CurBody().pos[0], CurBody().pos[2], turn[1],
                 PartnerLightDrawn(), frame_at[0], frame_at[1], body_at[0], body_at[1], his_at[0], his_at[1], his_body[0], his_body[1], PartnerBoxDrawn(),
                 0.0f, // (coop-atlaswap's curtain on her copy, gone in opt7 step 4: retail's fade there is the fade field)
                 PartnerGlowDrawn(), PlayerPresenting(coop::kHost) ? 1 : 0); // (coop-opt7: his own presentation, the world's bit)

    // coop-atlacam: the drawn camera itself (eye, what it looks at), the game's player's frame, drawn body (its skeleton's root)
    // and turn, and the partner's drawn body, so a test reads a presentation's framing against its opener, start to end and
    // through the hand-back. Read only.
    if (NowCamera__3 != nullptr) {
        float his_turn[4] = {};

        CharaFrame->GetRotation(his_turn);
        std::fprintf(stderr, "coop-debug: opener camera clock %lld p%d task 0x%x camera %s eye (%.2f %.2f %.2f) at (%.2f %.2f %.2f) proj %.1f "
                     "his (%.2f %.2f %.2f) his body (%.2f %.2f) her body (%.2f %.2f) turn %.3f member %d engine %d\n",
                     (long long) NetplayTestPressClock(), coop::LinkPlayer().n(), (unsigned) gameTask, camera, NowCamera__3->pos[0],
                     NowCamera__3->pos[1], NowCamera__3->pos[2], NowCamera__3->ref[0], NowCamera__3->ref[1], NowCamera__3->ref[2], MGGetProjection(),
                     CharaFrame->position[0], CharaFrame->position[1], CharaFrame->position[2], his_body[0], his_body[1], body_at[0], body_at[1], his_turn[1],
                     UserStatus != nullptr ? (int) UserStatus->cur_chara : -1, PresentEngineCamera() != nullptr ? 1 : 0);
    }
}

// coop-camflash (Jep's 11-16 playtest: a chest's opening "plays a frame of a different camera angle or something before it starts
// the animation"). The renderer draws each display frame between the last tick's view and this one's, and takes a view as a cut
// only when it moved more than 200 or turned more than 45 degrees (mglib.cpp CheckCameraCut). A presentation that takes the view
// onto its own camera is a cut the game makes, often under both (P1's chest on dun1-f1: SubCamera 51 away and 7.7 degrees round
// from his play camera, x-camflash), so the display frames of its first tick drew cameras between the two. The game knows: a
// tick drawn from another camera than the last tick's is a cut, and says so (MGPortCutCameraInterpolation). A switch between two
// cameras that stand alike costs only that tick's in-between frames.
static void CameraSwitchCut(const CCameraFollow *drawn) {
    static const CCameraFollow *last = nullptr;

    if (last != nullptr && drawn != last) {
        MGPortCutCameraInterpolation();
    }
    last = drawn;
}

// coop-atlaframe (Jep's v0.4 playtest 12-09: "the 1 frame camera move still happens when P1 is opening an atla"): the view this copy's
// last floor draw took, and its tick. An opener's world half puts its body on the ball or the box at the press, on every copy, while
// its own engine frames nothing till retail's step has its files in (an Atla's, two ticks on): the opener's play camera followed the
// moved body through those ticks with no cut (2.74 and 2.40 along its view). Retail moves the body on the tick its camera cuts, so
// its view stands till then: the opener's copy holds this view till its engine's camera comes (PresentEngineView, coop_opener.cpp).
static CCameraFollow *g_view_last = nullptr;
COOP_LOCAL(g_view_last, "this copy's drawing: the view its last floor draw took, on its heap");
static std::int64_t g_view_last_tick = -1;
COOP_LOCAL(g_view_last_tick, "this copy's drawing: the tick of its last floor draw");

static void ViewLastKeep(CCameraFollow *drawn) {
    if (g_view_last == nullptr) {
        g_view_last = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
    }
    CopyCamera(g_view_last, drawn);
    g_view_last_tick = NetplayLinkTick();
}

bool CoopViewLast(CCameraFollow *to) {
    if (g_view_last == nullptr || g_view_last_tick < 0 || NetplayLinkTick() - g_view_last_tick > 2) {
        return false; // (no floor drawn lately: a headless copy's, or the last draw another floor's)
    }
    CopyCamera(to, g_view_last);
    return true;
}

// coop-closetcam (Jep's 12-03 playtest: the mayor's closet scene jumps the camera for one frame): a scene's script often sets its
// camera to the next shot at once (_SET_CAMERA_SPEED 0; the room's event camera keeps that speed into the next event), and in a
// room that shot is nearer than the 200 units or 45 degrees the renderer takes as a cut, so a display frame was drawn between the
// two. One rule for every scene, every player's (town, room, floor): a view that moves abruptly while its camera already stands
// where it is going is a cut; one still on its way there (a glide) is not. CoopSceneCamera names the drawn view's scene camera;
// CoopSceneViewCut is asked once a drawn frame. DC_COOP_MUTATE=scene_cut_blend (twin): left to the renderer's distance test.
// coop-townlook (Jep 12-05: "entering first person in town shows one frame of the back of the head up close", and the same frame at a
// talk's end): a switch of the view's source (source: the town's or room's mode, a player's first-person view, the floor's drawn camera)
// is a cut the game makes too. Retail's R2 in town draws its eye camera posed at the follow camera's spot on the press's tick and puts it
// at the head (70 nearer) the tick after; a talk's end puts the follow camera back. Both are under the renderer's 200 units, so it drew
// frames between (upstream's CheckCameraCut: single player too). One rule for every view: an abrupt move on the switch's draw or the
// two after (retail's eye camera lands there a draw or two after the press) is a cut. DC_COOP_MUTATE=view_switch_blend (twin): left to the renderer's distance test, as before.
static const CCamera *g_scene_camera = nullptr;
COOP_LOCAL(g_scene_camera, "this copy's drawing: the scene camera of the frame being drawn (presentation)");

void CoopSceneCamera(const CCamera *camera) {
    g_scene_camera = camera;
}

// The floor's scenes (their scripts move the game's camera).
static void FloorSceneCut(const CCameraFollow *drawn) {
    const float look[3] = {drawn->ref[0] - drawn->pos[0], drawn->ref[1] - drawn->pos[1], drawn->ref[2] - drawn->pos[2]};

    if (drawn == g_view_scene || (BtEventMode != 0 && drawn == EdEventInfo.camera)) { // (another copy's, watched; this copy's)
        CoopSceneCamera(drawn);
    }
    // (coop-townlook: the drawn camera and the first-person views, his and the body's in view)
    CoopSceneViewCut(drawn->pos, look, (unsigned) (reinterpret_cast<std::uintptr_t>(drawn) >> 4) ^ (CoopEyePlay() ? 0x40000000u : 0u) ^ (PartnerFirstPerson() ? 0x20000000u : 0u));
}

void CoopSceneViewCut(const float *eye, const float *dir, unsigned source) {
    constexpr float kMoved = 8.0f;   // units a tick
    constexpr float kTurned = 8.0f;  // degrees a tick
    constexpr float kAbrupt = 4.0f;  // times the tick before's
    static float    last_eye[3] = {}, last_dir[3] = {}, last_moved = 0.0f, last_turned = 0.0f;
    static bool     have = false, was_scene = false;
    static unsigned last_source = 0;
    static int      since_switch = 3; // (draws since the view's source last changed: its tick and the two after count, coop-townlook)
    const CCamera  *camera = std::exchange(g_scene_camera, nullptr);
    const auto      dist = [](const float *a, const float *b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); };
    const float     length = std::max(std::hypot(dir[0], dir[1], dir[2]), 1.0e-6f);
    const float     way[3] = {dir[0] / length, dir[1] / length, dir[2] / length};
    float           moved = have ? dist(eye, last_eye) : 0.0f;
    float           turned = have ? std::acos(std::clamp(way[0] * last_dir[0] + way[1] * last_dir[1] + way[2] * last_dir[2], -1.0f, 1.0f)) * 57.29578f : 0.0f;

    std::copy(eye, eye + 3, last_eye);
    std::copy(way, way + 3, last_dir);
    since_switch = have && source != last_source ? 0 : std::min(since_switch + 1, 3);
    last_source = source;
    have = true;
    const bool switched = since_switch <= 2 && !CoopMutate("view_switch_blend");
    if ((camera != nullptr || was_scene || switched) && ((moved > kMoved && moved > kAbrupt * last_moved) || (turned > kTurned && turned > kAbrupt * last_turned))) {
        const bool glide = camera != nullptr && (dist(camera->next_pos, camera->pos) > std::max(0.5f * moved, 1.0f) ||
                                                 dist(camera->next_ref, camera->ref) > std::max(0.5f * turned / 57.29578f * dist(camera->ref, camera->pos), 1.0f));

        if (!glide && !CoopMutate("scene_cut_blend")) {
            MGPortCutCameraInterpolation();
            moved = turned = 0.0f; // (the shot starts here: the next tick is measured from a standing view)
        }
    }
    last_moved = moved;
    last_turned = turned;
    was_scene = camera != nullptr;
}

// coop-tripwires3: the opener's engine's own screen state through this copy's floor draw (coop_opener.cpp PresentScreenIn).
static std::optional<PresentScreenIn> g_view_screen;
COOP_LOCAL(g_view_screen, "a draw's scope (CoopViewBegin to CoopViewEnd): engaged only inside one draw, never at a take or an apply");

void CoopViewBegin() {
    BodyScope own(CameraViewSlot()); // (coop-six5 F0b; R3 S5: the view slot)
    g_view_screen.emplace(); // coop-tripwires3
    DrawRngEnter(); // coop-drawrng: every copy's floor draw, linked or not, cameras or not
    // coop-entrance8: the walk-in's door drawn later than the game has it (g_door_draw), put back in CoopViewEnd: draw only
    g_door_kept_n = 0;
    if (g_door_draw < 1e8f && (FloorIntro() || EntranceWalkOn())) {
        CFrame *pieces[2] = {nullptr, nullptr};
        int     axis = 1;
        const int n = EntranceDoors(pieces, &axis);

        for (int i = 0; i < n; i++) {
            for (int j = 0; j < 3; j++) {
                g_door_kept[i][j] = pieces[i]->position[j];
            }
            float at[3] = {pieces[i]->position[0], pieces[i]->position[1], pieces[i]->position[2]};

            at[axis] = g_door_draw * g_door_side[i];
            pieces[i]->SetPosition(at[0], at[1], at[2]);
        }
        g_door_kept_n = n;
    }
    // (each draw of the temple's opening: the halves as drawn, for the warp check; DC_COOP_TEST_DOOR_DRAW=1 says each)
    if (mode == GAME_MODE_DUNGEON && selectMapNo == 3 && (FloorIntro() || EntranceWalkOn())) {
        CFrame *pieces[2] = {nullptr, nullptr};
        int     axis = 1;

        if (EntranceDoors(pieces, &axis) == 2) {
            DoorDrawn &d = g_door_drawn;

            for (int i = 0; i < 2; i++) {
                const float v = pieces[i]->position[axis];

                if (d.draws > 0) {
                    d.most_step[i] = std::max(d.most_step[i], std::fabs(v - d.last[i]));
                    d.side_changes[i] += (v > 0.01f && d.last[i] < -0.01f) || (v < -0.01f && d.last[i] > 0.01f) ? 1 : 0;
                    if (std::fabs(v) < std::fabs(d.last[i]) - 0.001f) {
                        d.closing[i] = true;
                    } else if (d.closing[i] && std::fabs(v) > std::fabs(d.last[i]) + 0.001f) {
                        d.reopened[i]++;
                    }
                }
                d.last[i] = v;
            }
            d.draws++;
        }
    }
    PartnerBoxDrawBegin(); // coop-chestfix
    OpenerViewHoldDraw(); // coop-atlaframe: before the choice, and before this draw's view is kept (ViewLastKeep)
    CoopViewChoose();
    sceVu0CopyVector(g_view_drawn_ref, NowCamera__3->ref); // coop-menutpose: what this draw looked at (CoopViewDrawnRef)
    // coop-p2rot90: the drawn look, for the steer check (a play view: its own camera, the game's or the body's)
    SteerViewDrawn(NowCamera__3->ref[0] - NowCamera__3->pos[0], NowCamera__3->ref[2] - NowCamera__3->pos[2], !g_view_swapped || NowCamera__3 == CurCamera().camera);
    g_view_chosen = (g_view_active ? 1 : 0) + (g_view_swapped ? 2 : 0) + (NowCamera__3 == CurCamera().camera ? 4 : 0);
    CameraSwitchCut(NowCamera__3); // coop-camflash: a tick drawn from another camera is a cut
    FloorSceneCut(NowCamera__3); // coop-closetcam
    ViewLastKeep(NowCamera__3); // coop-atlaframe: an opener's view held from it till its engine's camera comes
    ForestAfterDraw(NowCamera__3); // coop-entrance9: the camera after the forest's opening

    // coop-drawtwice (x-draw-twice): DC_COOP_TEST_DRAW_ROLL=1: the floor's draw rolls the generator once, as a draw-time
    // rand caller does (CWater's culling, the town's smoke), so the self-test has a roll to catch when the draw's state is
    // not put back (its twin, draw_rng_shared).
    if (static const bool roll = TestEnvOn("DC_COOP_TEST_DRAW_ROLL"); roll && g_view_active) {
        COOP_LOCAL_FN(log) static bool said = false;

        rand();
        if (!said) {
            said = true;
            std::fprintf(stderr, "coop-drawtwice: test: the floor's draw rolls the generator\n");
        }
    }
    if (g_view_active) {
        const bool two = ViewOwn();

        KeepPlayProjection(two ? g_other_pres.on : PartnerPresenting(),
                           (two ? OpeningCamera() != nullptr : PresentationTask(gameTask) || PresentEngineView() != nullptr) || SpotJumpCameraOn()); // (coop-opt7: his engine's; coop-xiaogap2: the gap's camera, its own projection put back in ViewEnd)
    }
    if (g_view_active || PresentationTask(gameTask)) {
        LogOpenerView();
    }
}

static void ViewEnd();
static void DrawTwiceCheck();

void CoopViewEnd() {
    BodyScope own(CameraViewSlot()); // (coop-six5 F0b; R3 S5: the view slot)
    // (coop-six5 test hook DC_COOP_TEST_VIEW_TRACE=1: each second the camera this copy drew from and its own player's body, the floor's)
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_VIEW_TRACE"); trace && mode == GAME_MODE_DUNGEON && NowCamera__3 != nullptr && NetplayLinkTick() % 60 == 0) {
        const float *body = OwnSlot() > 0 && g_bodies[OwnSlot()].visible ? g_bodies[OwnSlot()].pos : CharaMain.pos; // (its own, whatever the scope)
        std::fprintf(stderr, "coop-view: tick %lld: player %d's copy draws from eye (%.1f %.1f), its own body at (%.1f %.1f)\n", (long long) NetplayLinkTick(),
                     coop::LinkPlayer().n(), NowCamera__3->pos[0], NowCamera__3->pos[2], body[0], body[2]);
    }
    if (g_door_kept_n > 0) { // (coop-entrance8: the game's own door back)
        CFrame *pieces[2] = {nullptr, nullptr};
        int     axis = 1;

        if (EntranceDoors(pieces, &axis) == g_door_kept_n) {
            for (int i = 0; i < g_door_kept_n; i++) {
                pieces[i]->SetPosition(g_door_kept[i][0], g_door_kept[i][1], g_door_kept[i][2]);
            }
        }
        g_door_kept_n = 0;
    }
    PartnerBoxDrawEnd(); // coop-chestfix
    SceneViewCurtain();  // coop-camflash2: the other's view no lighter than his screen showed it
    ViewEnd();
    DrawRngLeave();
    g_view_screen.reset(); // coop-tripwires3
    DrawTwiceCheck();
    NetplayUnitTick(); // coop-pilot: DC_UNIT's cases, after a whole floor frame
}

static void ViewEnd() {
    if (!g_view_active) {
        return;
    }

    OtherPresentationEnd();
    PutPresentationProjection(); // coop-hischest
    SpotJumpViewEnd();           // coop-xiaogap2: the play projection back after the gap camera's draw

    if (g_view_swapped) {
        NowCamera__3 = g_view_shown;

        // The view and clip matrices the draw leaves are read by the next tick (MGClipBox: CWater's
        // and the town ground's culling, which draw rand): set the shown camera's, as the other copy
        // drew it, keeping this copy's view for the display frames' camera-cut test.
        sceVu0FMATRIX camera;
        sceVu0FMATRIX unit;
        sceVu0FMATRIX view;
        sceVu0FVECTOR eye;

        if (!CoopMutate("no_view_restore")) {
            MGPortHoldTickView();
            g_view_shown->GetPos(eye);
            g_view_shown->GetCameraMatrix(camera);
            sceVu0UnitMatrix(unit);
            sceVu0MulMatrix(view, unit, camera);
            MGPortSetViewMatrixNoCut(view, eye);
        }

        if (BtAllDrawFlag != 0 && NowDngMap != nullptr && NowDngMap->map_type == 1 && !CoopMutate("draw_leak")) {
            CellDistances(g_view_shown);
        }
    }

    g_view_active = false;
    g_view_swapped = false;
    g_view_own_frame = false;
    g_view_private = false;
}

// coop-gapmark: this floor draw is its copy's player's own scene: the Xiao gap's cutscene camera (SpotJumpCamera), its own
// presentation engine's (a chest or Atla it opens), or her gate key's (OpeningCamera). Set by CoopViewChoose, off at ViewEnd.
namespace coop {
bool ViewPrivateScene() {
    return g_view_active && g_view_private;
}
} // namespace coop

// coop-drawtwice (root fix 5's self-test, Jep 2026-10-30): drawing must never change what the step reads (the random
// generator, the view, a camera, a presentation's state), or two linked copies whose screens differ part (the LAN
// playtest's B3 desyncs: only the generator, only her camera). DC_COOP_TEST_DRAW_TWICE=N: on every Nth floor frame the
// floor's whole draw runs once more right after, and the lockstep checksum before and after that second draw must be
// equal; a change is logged with the checksum's parts (DC_SNAPSHOT_TRIP_PARTS) to name what the draw touched.
namespace dc::game {
void DunMainDraw();
} // namespace dc::game

static void DrawTwiceCheck() {
    static const int every = TestEnvInt("DC_COOP_TEST_DRAW_TWICE", 0);
    COOP_LOCAL_FN(test) static bool      inside = false;
    COOP_LOCAL_FN(test) static long      frames = 0;
    COOP_LOCAL_FN(test) static long      checked = 0;
    COOP_LOCAL_FN(test) static long      changed = 0;

    if (every <= 0 || inside || coop::LinkPlayer().none() || ++frames % every != 0) {
        return;
    }

    inside = true;
    const std::uint32_t before = NetplayTestChecksum();
    DunMainDraw();
    const std::uint32_t after = NetplayTestChecksum();
    inside = false;
    checked++;

    if (before != after) {
        changed++;
        std::fprintf(stderr, "coop-drawtwice: the floor's draw changed the checksum %08x -> %08x (frame %ld)\n", before, after, frames);
    }

    if (checked % 60 == 1) {
        std::fprintf(stderr, "coop-drawtwice: %ld floor draws checked twice, %ld changed the checksum\n", checked, changed);
    }
}

CFrameVu1 *CoopViewFrame() {
    BodyScope own(CameraViewSlot()); // (coop-six5 F0b; R3 S5: the view slot)
    const bool partner = g_view_swapped && !g_view_own_frame;
    // (each change logged: whose frame this copy's floor is drawn round now)
    static int said = -1;
    if (const int now = partner ? 2 : 1; now != said) {
        said = now;
        std::fprintf(stderr, "coop-view: player %d's copy draws the floor round %s frame (link tick %lld)\n", coop::LinkPlayer().n(),
                     partner ? "the partner's" : "its own player's", (long long) NetplayLinkTick());
    }
    return partner ? (CFrameVu1 *) CurBody().chara->frame : CharaFrame;
}

// coop-p2actions: this copy's draw is from her first-person view: her body is left out of it (retail's player_visible 0).
// coop-six6: the viewer's own body alone; the other bodies still draw (DC_COOP_MUTATE=eye_partner_only, twin: every body left out, as before).
bool CoopPartnerEyeDrawn() {
    const bool mine = g_view_eye_on && (CurSlot() == g_view_eye_slot || Mutated("eye_partner_only"));

    g_view_eye_skips += mine ? 1 : 0;
    g_view_eye_others += g_view_eye_on && !mine ? 1 : 0;
    return mine;
}

bool CoopPlayerShown() {
    // coop-entrance2: Moon Sea's pad: the lead is not drawn before its own beam (draw only).
    if (EntranceLeadHidden() || (g_swap_stand_in.on && FloorIntro())) { // (option C: his stand-in drawn in his place on his lagged way)
        return false;
    }
    if (SpotBodyHidden(1)) { // coop-v03pt2-g16: his Xiao stand-in jumps Xiao's gap in his place (body and shadow hidden, every copy)
        return false;
    }
    if (BtActStatus.player_visible != 0) {
        return true;
    }

    // coop-cutsceneview: the other's player in the other's scene, which this copy's stands in for.
    if (CoopWorldsSceneShowsOther()) {
        return true;
    }

    // His first-person look (InitEyeCamera hides him on both copies) on her copy, which shows her camera. (R3 S5: her body is the
    // view slot's, read in its scope: it read slot 1 outside any.)
    BodyScope view(CameraViewSlot());
    return CoopEyePlay() && IndependentCameras() && ViewOwn() && CurBody().visible && !CoopWorldsPairApart();
}

static int g_player_screen[2] = {-1, -1};
COOP_LOCAL(g_player_screen, "where this copy's draw put the player on its screen (a test's line)");

// coop-desync1116 (Jep's 0.1.6 playtest 11-16, OUT OF SYNC at tick 7560: the random generator alone apart, every other part alike):
// the player's draw (Draw_MainUnit: CCharacter::Draw's place on the frame, then MGDraw's CFrameVu1::DrawVu1) leaves every frame of
// his body and his weapon with its world matrix cached (GetLWMatrix), and the next tick reads those caches: Xiao's shot starts at
// her slingshot's "eff30" (BattleActionPlay_Jinn, GetWorldPosition), Toan's and the others' hits at their weapons' frames. Her copy
// left his whole draw out past the floor's draw distance (coop-pt1109b), so there his caches were never made: her copy read his
// slingshot where the tick put it (recomputed, this tick's pose) and his copy where his last draw had (measured: eff30 cached at
// (413 7 138) on his copy, (803.6 7.2 1001.7), his fixture's start, then none, on hers; 1148 of 1152 ticks apart). His shot left
// from two places, met the monster 4 ticks apart (his copy's hit 3 drawn from link tick 7511, hers from 7515), and the hit's rolls
// (CheckDmg, the element burst's sparks) came on different ticks among the monsters': the generator parted, nothing else.
// So a draw left out by distance still poses him: the draw's frame writes, nothing drawn, as coop-farcull2 keeps a hidden
// monster's (monstorunit.cpp).
namespace {

// CFrameVu1::DrawVu1's own walk, its matrix part alone: each frame's world matrix made and cached (GetLWMatrix), a frame that
// draws none of its own (draw_on 2 without 1) stops the walk, and a child marked 4 is passed over. A plain CFrame draws nothing
// (its DrawVu1 returns 0), so it makes none. A billboard's turn to the view is this copy's draw's own, not posed here.
void PoseFrame(CFrame *frame) {
    if (frame == nullptr || dynamic_cast<CFrameVu1 *>(frame) == nullptr) {
        return;
    }

    sceVu0FMATRIX matrix;

    frame->GetLWMatrix(matrix);
    if (!(frame->attr.draw_on & 1) && (frame->attr.draw_on & 2)) {
        return;
    }
    if (!(frame->attr.draw_on & 2)) {
        for (CFrame *child = frame->child; child != nullptr; child = child->brother) {
            if (child->attr.draw_on & 4) {
                continue;
            }
            PoseFrame(child);
        }
    }
}

// CCharacter::Draw's frame writes: its place, turn and scale on the frame, then the draw's matrices.
void PoseCharacter(CCharacter *character) {
    if (character == nullptr || character->frame == nullptr) {
        return;
    }
    character->frame->SetPosition(character->pos[0], character->pos[1], character->pos[2]);
    character->frame->SetRotation(character->rotation.x, character->rotation.y, character->rotation.z);
    character->frame->SetScale(character->scale[0], character->scale[1], character->scale[2]);
    PoseFrame(character->frame);
}

// Draw_MainUnit's frame writes, nothing drawn: his body, then his weapon while it shows (its own rules, as it draws them).
void PoseMainUnit() {
    if (BtActStatus.player_visible == 0 && EdEventInfo.player_draw != 0 && EdEventInfo.player_shadow_draw != 0) {
        return;
    }
    PoseCharacter(&CharaMain);
    if (NowWeapon != nullptr && NowWeapon->frame != nullptr && BtActStatus.weapon_visible != 0) {
        PoseCharacter(NowWeapon);
    }
}

} // namespace

void CoopDrawPlayer() {
    // coop-pt1109b: her copy draws him only inside the distance retail draws a monster at (OtherBeyondClip); coop-desync1116: past
    // it he is still posed (PoseMainUnit), as his draw would have.
    const bool far = coop::LinkPlayer() == coop::BesidePlayer() && coop::OtherBeyondClip(); // (G7: the beside player's copy, any seat; coop-onepath S5: was the pair partner's)

    // Draw-only: the shared flag is put back before anything else reads it.
    const auto visible = BtActStatus.player_visible;
    float      waist[4];
    int        screen[4];
    if (!far) { // (his screen spot: a drawn player's alone)
        {
            // (coop-entrance2, DCO-45: where he is drawn, not CharaMain.pos, (0 0 0) under a scene's node)
            float axis_x[2];
            float axis_z[2];

            PlayerDrawnPlace(waist, axis_x, axis_z);
            waist[1] += 6.0f;
            waist[3] = 1.0f;
        }

        g_player_screen[0] = g_player_screen[1] = -1;
        if (MGRotTransPers(screen, waist, 0) != 0) {
            g_player_screen[0] = (screen[0] - 0x6C00) >> 4;
            g_player_screen[1] = ((screen[1] - GS_Y_OFFSET) >> 4) * 2;
        }
    }

    // coop-soakfix1 (test_both_eye_menu: OUT OF SYNC at tick 360, his height apart in its last bits): CCharacter::Draw puts the
    // character's place, turn and scale on its frame (frame->SetPosition ...), and the next tick's MoveChara starts from the
    // frame's (pos = CharaFrame->position). In his first-person look only her copy draws him, so her copy alone wrote his frame:
    // harmless while the two agree, but after his lockstep menu beside hers his frame held a step of the world's gravity his
    // place did not, and her draw put it back on her copy alone as his look came back. The frame's transform is put back too.
    // DC_COOP_MUTATE=fp_draw_moves (twin): her draw of him writes his frame, as before.
    struct Transform {
        sceVu0FMATRIX world, inverse, local;
        sceVu0FVECTOR scale, position, rotation;
        int           world_valid, no_rotation, rot_type, srt;
    } kept{};
    CFrame *const frame = CoopMutate("fp_draw_moves") ? nullptr : CharaMain.frame;

    if (frame != nullptr) {
        std::memcpy(kept.world, frame->world, sizeof kept.world);
        std::memcpy(kept.inverse, frame->inverse, sizeof kept.inverse);
        std::memcpy(kept.local, frame->local, sizeof kept.local);
        sceVu0CopyVector(kept.scale, frame->scale);
        sceVu0CopyVector(kept.position, frame->position);
        sceVu0CopyVector(kept.rotation, frame->rotation);
        kept.world_valid = frame->world_valid;
        kept.no_rotation = frame->no_rotation;
        kept.rot_type = frame->rot_type;
        kept.srt = frame->srt;
    }

    BtActStatus.player_visible = 1;
    if (far) {
        PoseMainUnit(); // coop-desync1116: posed as drawn, nothing drawn
    } else {
        Draw_MainUnit();
    }
    BtActStatus.player_visible = visible;

    if (frame != nullptr) {
        std::memcpy(frame->world, kept.world, sizeof kept.world);
        std::memcpy(frame->inverse, kept.inverse, sizeof kept.inverse);
        std::memcpy(frame->local, kept.local, sizeof kept.local);
        sceVu0CopyVector(frame->scale, kept.scale);
        sceVu0CopyVector(frame->position, kept.position);
        sceVu0CopyVector(frame->rotation, kept.rotation);
        frame->world_valid = kept.world_valid;
        frame->no_rotation = kept.no_rotation;
        frame->rot_type = kept.rot_type;
        frame->srt = kept.srt;
    }
}

static int g_screen_spots[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_screen_spots, "where this copy's draw put the bodies on its screen (a test's line)");

void CoopScreenSpots(int out[8]) {
    std::memcpy(out, g_screen_spots, sizeof g_screen_spots);
}

void CoopPlayerDrawReport(bool drawn) {
    static int frames = 0;
    static int shown = 0;

    coop::DrawnMembersPlayer(drawn); // (DC_COOP_TEST_DRAWN_MEMBERS)

    if (!CoopDebug()) {
        return;
    }

    // coop-joinvisuals: this frame's view (the draw's) put the two where (CoopScreenSpots). The player where it is drawn (a
    // scene's node carries it in the cave's entrance, CharaMain.pos then (0 0 0)).
    float player_at[4];
    float axis_x[2];
    float axis_z[2];

    coop::PlayerDrawnPlace(player_at, axis_x, axis_z);

    // (R3 S5: the second is the pair partner's body, by its number: it read slot 1 outside any scope)
    const float *const at[2] = {player_at, g_bodies[StepBesideSlot()].pos}; // (R3 S11: the step's other body; coop-onepath S5: StepBesideSlot)

    for (int who = 0; who < 2; who++) {
        for (int part = 0; part < 2; part++) {
            float point[4] = {at[who][0], at[who][1] + (part == 0 ? 0.0f : 16.0f), at[who][2], 1.0f};
            int   screen[4];
            int  *spot = &g_screen_spots[who * 4 + part * 2];

            spot[0] = spot[1] = -1;
            if (MGRotTransPers(screen, point, 0) != 0) {
                spot[0] = (screen[0] - 0x6C00) >> 4;
                spot[1] = ((screen[1] - GS_Y_OFFSET) >> 4) * 2;
            }
        }
    }

    shown += drawn ? 1 : 0;
    if (++frames >= 60) {
        // Where on screen (640x480) this frame drew him, for the test's frame check.
        std::fprintf(stderr, "coop-debug: floor player drawn %d/60 frames, first person %d, copy of p%d, at (%d %d)\n", shown,
                     CoopEyePlay() ? 1 : 0, coop::LinkPlayer().n(), drawn ? g_player_screen[0] : -1,
                     drawn ? g_player_screen[1] : -1);
        frames = shown = 0;
    }
}

// coop-choosing (a desync's hunt, DC_NETPLAY_TICK_TRACE): the partner camera's state each traced tick.
void CoopPartnerCameraTrace(long long tick) {
    BodyScope pair(StepBesideSlot()); // (R3 S5: the other camera the step steps, alike on every copy: slot 1 outside any before; coop-onepath S5)
    if (CurCamera().camera == nullptr) {
        return;
    }
    float pos[4];

    CurCamera().camera->GetPos(pos);
    std::printf("netplay-tick %lld: camera2 ready %d intro %d idle %d last (%a %a) pos (%a %a %a) follow (%a %a) partner (%a %a)\n", tick, (int) CurCamera().ready,
                (int) CurCamera().intro, CurCamera().idle, CurCamera().last[0], CurCamera().last[2], pos[0], pos[1], pos[2], CurCamera().camera->follow[0],
                CurCamera().camera->follow[2], CurBody().pos[0], CurBody().pos[2]);
}

bool CoopPartnerCamera(float *angle, float *pos) {
    BodyScope own(CameraViewSlot()); // (coop-six5 F0b; R3 S5: the view slot)
    if (!IndependentCameras() || !CurCamera().ready) {
        return false;
    }

    *angle = CurCamera().camera->angle;
    CurCamera().camera->GetPos(pos);
    return true;
