// coop_camera.cpp's part: the Moon and Forest entrances, standing beside at an arrival. Included by coop_camera.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

int MoonEntranceReveal() {
    return g_moon.reveal;
}


bool EntranceWindowSeen(); // (below)

// coop-entrance9 (Jep 11-12, clip e57; checked by numbers): through the forest's opening (from its stairs motions) and 90 ticks after it, the drawn
// lead's cloths on him each tick (his poncho: none may drop) and, each draw after control returns, the camera's eye (no back and
// forth: the frame-to-frame step's sign changes on x and z). Said once the 150 are up (x-entrance-forest reads it).
struct ForestAfter {
    int   since = -1;       // ticks since the opening ended, -1 not in one
    bool  tracking = false; // from the lead's walk-on
    int   cloths_first = -1;
    int   cloths_least = 99;
    int   cloth_tick = -1;
    int   walk_ticks = 0;
    int   all = 0;
    int   draws = 0;
    float eye_last[3] = {0.0f, 0.0f, 0.0f};
    float step_last[3] = {0.0f, 0.0f, 0.0f};
    int   reversals[3] = {0, 0, 0};
    float step_most = 0.0f;
} g_forest_after;
COOP_LOCAL(g_forest_after, "the forest's draw tracker (a test's line)");

void ForestAfterTick(bool opening) {
    ForestAfter &f = g_forest_after;

    if (!f.tracking) {
        return;
    }
    if (!opening && f.since < 0) {
        f.since = 0;
    } else if (f.since >= 0) {
        f.since++;
    }
    int       all = 0;
    const int on = DrawnLeadClothsOn(&all);

    // (counted from the lead's walk-on, the stand-in drawn in his place from its third tick, drawn and stepped; else from the end)
    if (f.since < 0 && (!g_swap_stand_in.on || ++f.walk_ticks < 3)) {
        return;
    }

    f.all = std::max(f.all, all);
    if (f.cloths_first < 0) {
        f.cloths_first = on;
    }
    if (on < f.cloths_least) {
        f.cloths_least = on;
        f.cloth_tick = f.since;
    }
    if (f.since == 90) {
        std::fprintf(stderr, "coop: opening: map 1 the lead's cloths on him from the walk-on to 90 after: %d at first, %d at the least (%d after the end; "
                             "he has %d)\n",
                     f.cloths_first, f.cloths_least, f.cloth_tick, f.all);
        std::fprintf(stderr, "coop: opening: map 1 the camera after control returned: %d draws, its eye's step reversed %d/%d/%d times (x/y/z), "
                             "its largest step %.1f\n",
                     f.draws, f.reversals[0], f.reversals[1], f.reversals[2], f.step_most);
        f.tracking = false;
    }
}

void ForestAfterDraw(CCameraFollow *camera) {
    ForestAfter &f = g_forest_after;

    if (!f.tracking || f.since < 0 || camera == nullptr) {
        return;
    }
    sceVu0FVECTOR eye;

    camera->GetPos(eye);
    for (int i = 0; i < 3 && f.draws > 0; i++) {
        const float step = eye[i] - f.eye_last[i];

        if (f.draws > 1 && std::fabs(step) > 0.05f && std::fabs(f.step_last[i]) > 0.05f && (step > 0.0f) != (f.step_last[i] > 0.0f)) {
            f.reversals[i]++;
        }
        f.step_last[i] = step;
    }
    if (f.draws > 0) {
        f.step_most = std::max(f.step_most, std::hypot(eye[0] - f.eye_last[0], eye[2] - f.eye_last[2]));
    }
    for (int i = 0; i < 3; i++) {
        f.eye_last[i] = eye[i];
    }
    f.draws++;
}

void StandBesideArrival() {
    bool          was = g_opening;
    sceVu0FVECTOR rotation;

    g_opening = FloorIntro();
    bool opening = g_opening;

    if (opening && !was && selectMapNo == 1) { // (coop-entrance9: every forest opening tracked from its start)
        g_forest_spot_n = -1; // (coop-entrance10: chosen again this opening)
        // (pt6-resync: the last opening's ends go with it: a resync's reload carries no raw block, and a copy that never chose them
        // held other ends than one that had, summed till this opening chose again)
        std::fill(std::begin(g_forest_spots), std::end(g_forest_spots), ForestSpot{});
        g_forest_lead_spot = 0;
        g_forest_after = ForestAfter{};
        g_forest_after.tracking = true;
    }
    ForestAfterTick(opening); // (coop-entrance9)

    if (g_forest_tail.on && CurBodyObject() != nullptr) { // (the forest's end, option A: her motion to its end, curving to her spot)
        ForestTail &ft = g_forest_tail;
        const float u = ForestCurve(CurBody().chara);

        if (u > 1.5f || opening) {
            // its end: she stands where her body is (her spot beside his end: the record's end and his facing there)
            const float y = ArrivalRecordEndYaw();
            const float *end = ArrivalRecordEnd();

            CurBody().pos[0] = end[0] + ft.side[0];
            CurBody().pos[1] = end[1];
            CurBody().pos[2] = end[2] + ft.side[1];
            CurBody().pos[3] = 1.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->frame->SetRotation(0.0f, y, 0.0f);
            PlayMotion(0, 0);
            ft.on = false;
            std::fprintf(stderr, "coop: opening: the forest's end: her walk-in ended beside him at (%.0f %.0f %.0f), curved (no hop)\n", CurBody().pos[0],
                         CurBody().pos[1], CurBody().pos[2]);
        } else {
            CurBody().pos[0] = ft.niche[0] + u * ft.side[0];
            CurBody().pos[1] = ft.niche[1];
            CurBody().pos[2] = ft.niche[2] + u * ft.side[1];
            CurBody().pos[3] = 1.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
        }
        return;
    }

    if (!opening && !was) {
        return;
    }
    // coop-entrwin: a walker's own entrance in the floor's entrance window places the walkers (ArrivalWalkPartner, ArrivalWalkPlayerOne;
    // player 1's by the partner while her walk-in is hers, EntranceWalkByPartner) and leaves the lead where its walk-in leaves it
    // (her, the partner after the handover: this pass at the opening's end put her back beside his spot, sr0).
    if (EntranceWalkOn()) {
        return;
    }
    // coop-entrance2, rule 1: an opening that begins with the partner here began for both on one tick (together): delays apply.
    // One whose floor saw an entrance window's join on this copy (the other's state taken mid-walk-in, before the lockstep starts
    // the window's walk on both copies) is no together start: nothing here till it ends (x-entrwin-p2first went OUT OF SYNC at
    // tick 60 when one copy alone began a trail and held her motion at that merge).
    static bool joined_mid = false;

    if (opening && !was) {
        // coop-stairsarrive (#310, a v0.3 playtest report: "P1 enters the dungeon while P2 is already there: P1's and P2's character walk
        // down the stairs"): this copy's own arrival, alone, cut by a merge with a player already on the floor (a pick join,
        // CoopWorldsArrivalCut): the opening begins here only as the link brings that player's body in, mid-way through his arrival, and
        // was called a together start: her body walked his trail down the stairs (players 3-6 too: EntranceTogether) till her state set put
        // her back where she stood. She was there first: no together start. DC_COOP_MUTATE=pick_join_together (twin): together, as before.
        const bool window = EntranceWindowSeen();

        joined_mid = window || (CoopWorldsArrivalCut() && !CoopMutate("pick_join_together"));
        std::fprintf(stderr, "coop: opening: map %d floor key %d begins on this copy: %s\n", selectMapNo, UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1,
                     window       ? "joined mid-way in an entrance window (no together start)"
                     : joined_mid ? "its own arrival, merged with a player already on the floor (no together start)"
                                  : "together start");
        if (!joined_mid) {
            g_together = UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1000; // (FloorKey)
        }
    }
    if (joined_mid) {
        joined_mid = opening;
        return;
    }
    // coop-entrance2, rule 2: Moon Sea's pad: the partner at its character's spot round it, standing, not drawn before its beam
    // (EntrancePartnerHidden); the lead is put at its own by MoonEntranceTick.
    if (MoonEntrance() && CurBodyObject() != nullptr) {
        float yaw = 0.0f;

        if (MoonSpot(CurBody().loaded_chara, CurBody().pos, &yaw)) {
            CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
            CurBody().chara->frame->SetPosition(CurBody().pos);
            CurBody().chara->frame->SetRotation(0.0f, yaw, 0.0f);
            if (opening && CurBody().motion != 0) {
                PlayMotion(0, 0);
            }
            if (opening && !was) {
                std::fprintf(stderr, "coop: opening: map %d partner %s at its pad spot (%.1f %.1f %.1f), together: delay %d, lead %s delay %d\n", selectMapNo,
                             EntranceCharaName(CurBody().loaded_chara), CurBody().pos[0], CurBody().pos[1], CurBody().pos[2],
                             EntranceTogetherOffset(CurBody().loaded_chara), EntranceCharaName(EntranceLeadChara()), EntranceTogetherOffset(EntranceLeadChara()));
            }
            return;
        }
    }

    // Where the player is drawn and which way it faces. An opening that carries the player on a scene's
    // node (Divine Beast Cave's in01: its frame references the node, CharaMain.pos is (0 0 0) under it
    // until the script lets go) draws it far from CharaMain.pos; the partner walks in beside the
    // drawn player. The twin reads CharaMain.pos and its own rotation, as before (beside the map's
    // corner through the cave's opening).
    sceVu0FVECTOR player;
    float         axis_x[2];
    float         axis_z[2];

    CharaMain.GetRotation(rotation);
    PlayerDrawnPlace(player, axis_x, axis_z);

    // At the player's right hand, else its left, behind it or before it: the first the player could
    // walk to, so the partner and its camera do not start in a rock or a tree. Picked when the opening
    // starts and again when a scene's node takes the player (the cut to where it carries him), then
    // held to the end: picked again each tick, the side flipped as the player walked in and she
    // jumped round him.
    // A cut while the opening runs (Wise Owl Forest's script puts the player at the stairs a few ticks
    // in; she kept the side picked where he stood before, in a rock there) picks again; the twin
    // (opening_cut) does not. The cut at its end, to where his arrival left him, keeps the side.
    static const float kSides[4] = {0.0f, PI, HALF_PI, -HALF_PI};
    static const char *const kSideNames[4] = {"right", "left", "front", "behind"};
    static int         held = 0;
    static bool        was_carried = false;
    static float       last[2] = {0.0f, 0.0f};
    bool               carried = CharaMain.frame != nullptr && CharaMain.frame->reference != 0;
    bool               cut = std::hypot(player[0] - last[0], player[2] - last[1]) > 8.0f;
    bool               pick = (opening && (!was || cut)) || (carried && !was_carried);

    last[0] = player[0];
    last[1] = player[2];

    // A carried player walks a way the scene laid down (the cave's stairs, too narrow for her at his
    // side: she walked in the stair wall). From the first tick a node carries him to the opening's end,
    // she follows his own way kTrailTicks behind him, kTrailSide to his right, playing what he played
    // then; before he has gone that far, she is that far back along the way he first faced. The twin
    // (opening_trail) keeps her at his side.
    // coop-entrance2, rule 1: together, she follows his way her character's delay from his (Toan 0, Xiao 24: the 20 ticks the cave
    // had); on an entrance of the lead's own (EntranceSpot::own: Wise Owl Forest, the Temple) at his very place, playing what he
    // played that long before (her own stairs motion), and at its end she stands at the table's spot beside him.
    // (her own stairs motion loaded first: the check below reads it on the opening's first tick)
    if (opening && !was && !CoopMutate("no_arrival")) {
        LoadArrival();
    }
    const EntranceSpot *own_spot = EntranceSpotFor(selectMapNo, 2);
    int                 own_motion = -1;
    const bool          own = own_spot != nullptr && own_spot->own && CurBodyObject() != nullptr &&
                     (selectMapNo != 1 || CurBody().chara->GetMotionParam(100, &own_motion, nullptr, nullptr, nullptr) != nullptr);
    const int           lag = selectMapNo == 0 ? 20 // (the cave: v0.1.1's trail, round 6)
                                                               : std::max(1, std::abs(EntranceTogetherOffset(CurBody().loaded_chara) - EntranceTogetherOffset(EntranceLeadChara())));
    const int           kTrailTicks = lag;
    constexpr int       kTrailSize = 160;
    const float         kTrailSide = own ? own_spot->way_right : 7.0f;
    // (option C: a way the script walks him along, her first in the order: she on his live way, he drawn behind her. DC_COOP_MUTATE=
    // entrance_lead_plays (twin): he plays it whoever comes first, she trails him, as round 2 had it.)
    const bool          swap = own && selectMapNo != 1 && EntranceTogetherOffset(CurBody().loaded_chara) < EntranceTogetherOffset(EntranceLeadChara());
    constexpr float kTrailStep = 0.67f; // the cave's node, units a tick
    struct TrailSample {
        float place[3];
        float axis_x[2];
        float axis_z[2];
        int   motion;
        int   flags;
        float door; // (round 7: the stairwell door's height then, in_door; 0 none)
    };
    static TrailSample trail[kTrailSize];
    static int         trail_n = 0;
    static bool        trailing = false;
    static float       own_start[2] = {0.0f, 0.0f}; // (where he stood as the opening began: an own entrance's way moves him or not)
    // coop-entrance2 (Jep 11-12, cave clip: "Xiao and Toan 100% on top of each other"): on his way down the stairs she is 18 behind
    // (her 24 ticks), but at the stairs' foot he stops and she came on, then eased to the table's spot 7 to his side: the hips 5.3
    // apart (tick 211), 7.0 standing, 4.2 as he moves on (tick 256). Now she waits on his way while her next step would bring her
    // within kHoldBack of him (her delay grows by the ticks she waits: hold_lag) and goes on when he does; no ease to his side,
    // and the table's spot once the walk-in ends (the end only: the camera's cut from the stairs' fixed camera to the follow one).
    constexpr float    kHoldBack = 10.0f;
    static int         hold_lag = 0;

    if (opening && !was) {
        trailing = own; // (the cave's starts when the node takes him)
        trail_n = 0;
        hold_lag = 0;
        g_walked_in = false;
        if (swap) {
            std::fprintf(stderr, "coop: opening: map %d together: %s plays the walk-in at 0 (first in the order), %s %d ticks after, drawn in the "
                                 "game's player's place\n",
                         selectMapNo, EntranceCharaName(CurBody().loaded_chara), EntranceCharaName(EntranceLeadChara()), lag);
        } else if (selectMapNo == 0 && !own) {
            std::fprintf(stderr, "coop: opening: map 0 together: v0.1.1's trail: partner %s %d ticks behind %s, %.0f to his right\n",
                         EntranceCharaName(CurBody().loaded_chara), lag, EntranceCharaName(EntranceLeadChara()), kTrailSide);
        } else if (own) {
            std::fprintf(stderr, "coop: opening: map %d partner %s together at the lead's own entrance, %d ticks after %s (delays %d and %d)\n", selectMapNo,
                         EntranceCharaName(CurBody().loaded_chara), lag, EntranceCharaName(EntranceLeadChara()), EntranceTogetherOffset(CurBody().loaded_chara),
                         EntranceTogetherOffset(EntranceLeadChara()));
        }
    }

    if (carried && !was_carried && !CoopMutate("opening_trail")) {
        trailing = true;
    }

    was_carried = carried;

    const TrailSample *follow = nullptr;
    float              back = 0.0f;
    bool               trail_wait = false; // (an own entrance's follower still at his way's first sample, its delay to come: not drawn)
    int                follow_tick = 0;    // (round 7: the trail tick the follower stands at)

    // (an own entrance's early cut, the script standing him at the map's corner first: his way starts again from where it puts him)
    static float own_ease = 0.0f; // (0 on his way, 1 at the table's spot beside him: eased once he stops)
    static float forest_lead_from[3] = {0.0f, 0.0f, 0.0f}; // (coop-entrance10: where the lead's walk-on began)
    static bool  forest_partner_done = false; // (the forest: the partner's stairs motion played out while the lead's walk-in runs)
    static float forest_walked = 0.0f;        // (round 7: how far the one played out first has walked on, and whether it still walks)
    static bool  forest_walking = false;
    static bool  forest_lead_on = false;      // (round 7: the lead, played out first, walks on as his stand-in while held)
    static float forest_lead_walked = 0.0f;
    const ForestSpot *forest_partner_spot = nullptr; // (coop-entrance10: the partner's walk-on end this tick, when it walks on)
    bool              forest_partner_stops = false;  // (and whether it reaches it this tick)

    g_walked_in = g_walked_in || (opening && was && cut);
    if (own && ((cut && trail_n < 30) || (opening && !was))) {
        trail_n = 0;
        hold_lag = 0;
        own_start[0] = player[0];
        own_start[1] = player[2];
        own_ease = 0.0f;
    }
    const bool hold_back = own && selectMapNo == 3; // (the temple; the cave is v0.1.1's, round 6)

    if (trailing && !(own && !opening)) { // (an own entrance's end: beside him, the table's spot)
        TrailSample &now = trail[trail_n % kTrailSize];

        for (int i = 0; i < 3; i++) {
            now.place[i] = player[i];
        }

        for (int i = 0; i < 2; i++) {
            now.axis_x[i] = axis_x[i];
            now.axis_z[i] = axis_z[i];
        }

        now.motion = CharaMain.motion_no;
        {
            CFrame *pieces[2] = {nullptr, nullptr};
            int     axis = 1;

            if (EntranceDoors(pieces, &axis) > 0 && pieces[0]->position[axis] != g_door_written) {
                g_door_script = pieces[0]->position[axis];
            }
            now.door = g_door_script;
        }
        now.flags = CharaMain.motion_flags;
        trail_n++;

        if (trail_n > kTrailTicks + hold_lag) {
            // (the cave: she waits where her next step would bring her within kHoldBack of him)
            // (never past the record's first sample: a negative index read outside the ring, x-entrance-temple's crash)
            // (round 6, the temple: her start itself 7 beside him while he stands in the door: 7.0 at tick 30; she waits there, not
            // drawn, till her first step clears kHoldBack)
            if (hold_back && kTrailTicks + hold_lag < kTrailSize - 2) {
                const TrailSample &next = trail[(trail_n - 1 - kTrailTicks - hold_lag) % kTrailSize];
                const float        nx = next.place[0] - kTrailSide * next.axis_x[0];
                const float        nz = next.place[2] - kTrailSide * next.axis_x[1];

                hold_lag += std::hypot(nx - player[0], nz - player[2]) < kHoldBack ? 1 : 0;
            }
            const int index = trail_n - 1 - kTrailTicks - hold_lag;

            follow = &trail[std::max(index, 0) % kTrailSize];
            follow_tick = std::max(index, 0);
            trail_wait = own && opening && index < 0; // (held at his start: not drawn)
        } else {
            follow = &trail[0];
            back = own ? 0.0f : kTrailStep * (kTrailTicks - (trail_n - 1));
            // (coop-entrance2: an own entrance's follower waits its delay at his start, where he sets out from: not drawn till it
            // sets out, as the forest's one waiting; cave-p1: the stand-in stood on her start, 0.2 apart)
            trail_wait = own && opening;
        }
        // coop-entrance2 round 7 (Jep 11-12, temple clip: "the door closes too soon: after the lead walks through, before the later
        // walker is through"): the script slides the stairwell's door (in_door) as the lead's walk-in goes, so it shut on the one
        // behind him. While a follower is behind, the door stands where it was at the follower's moment of his way whenever that
        // is more open than now (further from where it stood as the trail began): it shuts behind the last walker. On both copies
        // alike (the trail is game state).
        {
            static float door_start = 0.0f;
            static float door_most = 0.0f;  // (the live door's furthest from its start so far)
            static int   lead_closing = -1; // (the trail tick the live door began to close: the lead's closing point)
            static int   live_closed = -1;  // (the tick it begins closing as drawn)
            static int   through = -1;      // (the tick the follower reached the lead's closing point)
            static bool  logged = false;
            static float curve[256];        // (coop-entrance8: the script's close, recorded from its first frame, one a tick)
            static int   curve_n = 0;
            static bool  replayed = false;
            CFrame      *pieces[2] = {nullptr, nullptr};
            int          axis = 1;
            const int    door_n = EntranceDoors(pieces, &axis);
            CFrame      *door = door_n > 0 ? pieces[0] : nullptr;

            if (trail_n == 1) {
                door_start = door_most = now.door;
                lead_closing = live_closed = through = -1;
                logged = replayed = false;
                curve_n = 0;
                g_door_written = 1e9f;
                g_door_draw = 1e9f;
                g_door_drawn = DoorDrawn{};
            }
            if (door != nullptr && opening) {
                const float live = g_door_script; // (the script's own: the lead's door)

                if (std::fabs(live - door_start) >= std::fabs(door_most - door_start)) {
                    door_most = live;
                } else if (lead_closing < 0 && std::fabs(door_most - door_start) > 1.0f) {
                    lead_closing = trail_n - 1;
                    curve[curve_n++] = door_most; // (its first frame: fully open)
                }
                if (lead_closing >= 0 && curve_n < 256 && (curve_n == 0 || live != curve[curve_n - 1] || std::fabs(live - door_start) > 0.01f)) {
                    curve[curve_n++] = live;
                }
                if (through < 0 && lead_closing >= 0 && follow_tick >= lead_closing) {
                    through = trail_n - 1;
                }
                // (drawn: as the game has it till the script begins its close; then fully open till the follower is through; then the
                // recorded close from its first frame, one a tick; as the game has it once played)
                const int   k = through >= 0 ? trail_n - 1 - through : -1;
                const bool  delay = lead_closing >= 0 && follow != nullptr && k < curve_n;
                const float held = !delay ? live : k < 0 ? door_most : curve[std::min(k, curve_n - 1)];

                g_door_draw = delay ? held : 1e9f;
                if (k == 0) {
                    replayed = true;
                }
                // (as it has played: the close's frames in order, one a tick, from its first after the follower was through; x-entrance
                // reads it. The game's own close had ended by then: the script's value back where it began)
                if (replayed && k == curve_n && std::fabs(live - door_start) < 0.01f) {
                    std::fprintf(stderr, "coop: opening: map %d door: retail's close played in order, %d frames from %.1f to %.1f, from trail tick %d; "
                                         "the follower through at %d, the lead's close began at %d\n",
                                 selectMapNo, curve_n, curve[0], curve[curve_n - 1], through, through, lead_closing);
                    std::fprintf(stderr, "coop: opening: map %d door drawn: %d draws, the halves' largest step %.2f/%.2f, side changes %d/%d, opened again %d/%d\n",
                                 selectMapNo, g_door_drawn.draws, g_door_drawn.most_step[0], g_door_drawn.most_step[1], g_door_drawn.side_changes[0],
                                 g_door_drawn.side_changes[1], g_door_drawn.reopened[0], g_door_drawn.reopened[1]);
                }
                if (live_closed < 0 && lead_closing >= 0 && std::fabs(held - door_start) < std::fabs(door_most - door_start) - 0.5f) {
                    live_closed = trail_n - 1;
                }
                if (!logged && live_closed >= 0) {
                    logged = true;
                    std::fprintf(stderr, "coop: opening: map %d door: the lead's closing at trail tick %d, the follower through at %d, it closes as drawn at %d\n",
                                 selectMapNo, lead_closing, through, live_closed);
                }
            }
        }
        // (option C: she on his live way; the lagged sample is his stand-in's, at the follower's side of the way)
        g_swap_stand_in.on = swap && opening;
        if (g_swap_stand_in.on) {
            g_swap_stand_in.chara = EntranceLeadChara();
            g_swap_stand_in.place[0] = follow->place[0] - kTrailSide * follow->axis_x[0];
            g_swap_stand_in.place[1] = follow->place[1];
            g_swap_stand_in.place[2] = follow->place[2] - kTrailSide * follow->axis_x[1];
            g_swap_stand_in.yaw = atan2f(follow->axis_z[0], follow->axis_z[1]);
            g_swap_stand_in.motion = follow->motion;
            g_swap_stand_in.flags = trail_n <= kTrailTicks ? (follow->flags | 1) : follow->flags; // (still till his offset has passed)
            g_swap_stand_in.waiting = trail_wait;
            follow = &now;
        }
    } else {
        g_swap_stand_in.on = false;
    }

    if (follow != nullptr) {
        const float side_now = g_swap_stand_in.on ? 0.0f : kTrailSide; // (option C: she first, on his very way)

        CurBody().pos[0] = follow->place[0] - side_now * follow->axis_x[0] - back * follow->axis_z[0];
        CurBody().pos[1] = follow->place[1];
        CurBody().pos[2] = follow->place[2] - side_now * follow->axis_x[1] - back * follow->axis_z[1];
        // coop-entrance2: an own entrance whose way moves him (the Temple's door and steps; the forest's niche does not: his motion
        // carries his body there) has her come up to his side as she closes on him (inside two spawn distances), so where he stops
        // first she stands beside him at the table's spot, not in him (probe e1: she reached his very place and stood inside him).
        // (he stops: his place 10 ticks ago within 1; the ease moves 1/20 a tick, so she walks over rather than jumps)
        const TrailSample &ago = trail[(trail_n - 1 - std::min(trail_n - 1, 10) + kTrailSize) % kTrailSize];
        const bool         stopped = trail_n > 10 && std::hypot(player[0] - ago.place[0], player[2] - ago.place[2]) < 1.0f;

        if (own && !hold_back && std::hypot(player[0] - own_start[0], player[2] - own_start[1]) > 1.0f) {
            const float gap = std::hypot(CurBody().pos[0] - player[0], CurBody().pos[2] - player[2]);
            const float want = stopped ? std::clamp(2.0f - gap / kSpawnDistance, 0.0f, 1.0f) : 0.0f;

            own_ease = want > own_ease ? std::min(want, own_ease + 0.05f) : want;
            const float s = own_ease;
            const float side[2] = {-own_spot->right * axis_x[0] + own_spot->along * axis_z[0], -own_spot->right * axis_x[1] + own_spot->along * axis_z[1]};

            CurBody().pos[0] = CurBody().pos[0] + s * (player[0] + side[0] - CurBody().pos[0]);
            CurBody().pos[2] = CurBody().pos[2] + s * (player[2] + side[1] - CurBody().pos[2]);
        }
        // coop-entrance2 (the forest's step, kForestOrderStep; x-entrance-forest-p1: P1 Xiao leads, P2 Toan first): the lead held
        // 220 ticks holds its script, so the partner's motion ends first, at the niche's one end, where the lead's own then comes (0.0
        // apart at tick 558). Played out, the partner walks over to the table's spot beside him (eased, 1/20 a tick) while the
        // lead's walk-in still runs.
        // Round 7: it walks on to the first forward spot (ForestChooseSpots: the first end), its own walk, not eased.
        if (own && selectMapNo == 1 && opening && EntranceTogetherOffset(CurBody().loaded_chara) < EntranceTogetherOffset(EntranceLeadChara())) {
            forest_walked = forest_partner_done ? forest_walked + kForwardStep : 0.0f;
            // (coop-entrance10: the ends chosen on the floor from the niche's end, the lead's game place while his walk-in is drawn;
            // the first to finish of two takes the second end, the lead, last, the first; not on the opening's first tick, where
            // forest_partner_done is still the last opening's till it is cleared below and the lead still at his arrival's old place)
            if (g_forest_spot_n < 0 && forest_partner_done && was) {
                ForestChooseSpots(player, atan2f(axis_z[0], axis_z[1]));
            }
            if (g_forest_spot_n > 0) {
                const ForestSpot &spot0 = g_forest_spots[std::min(1, g_forest_spot_n - 1)];
                const float       s = std::min(forest_walked, spot0.dist) / spot0.dist;

                CurBody().pos[0] = spot0.end[0] - (1.0f - s) * spot0.dist * sinf(spot0.dir);
                CurBody().pos[2] = spot0.end[2] - (1.0f - s) * spot0.dist * cosf(spot0.dir);
                forest_walking = forest_walked < spot0.dist;
                forest_partner_spot = &spot0;
                forest_partner_stops = forest_walked >= spot0.dist && forest_walked - kForwardStep < spot0.dist;
            }
        }
    } else if (own && selectMapNo == 1 && !opening && was) {
        // (round 7: the forest's opening ends with every walker where its walk left it, on their forward spots)
        held = -1;
        // coop-knownissues (issue 270): the partner last out of the niche was left at its end, between the boulders, where no camera behind
        // it is clear (16 back): its camera went round to the front, low. Retail's script puts its one player in the open as the opening
        // ends, under the camera's cut: so the partner, on a free forward spot, its own lane beside the lead's where there is one.
        // DC_COOP_MUTATE=last_left_in_niche (twin): left at the niche's end, its camera's angle the player's first, as before.
        if (g_forest_spot_n > 1 && !CoopMutate("last_left_in_niche") &&
            EntranceTogetherOffset(CurBody().loaded_chara) > EntranceTogetherOffset(EntranceLeadChara())) {
            int mine = g_forest_lead_spot == 0 ? 1 : 0;

            for (int k = 0; k < g_forest_spot_n; k++) {
                if (g_forest_spots[k].deg != g_forest_spots[g_forest_lead_spot].deg) {
                    mine = k;
                    break;
                }
            }
            forest_partner_spot = &g_forest_spots[mine];
            for (int i = 0; i < 3; i++) {
                CurBody().pos[i] = forest_partner_spot->end[i];
            }
            for (int i = 0; CurBody().chara->cloth != nullptr && i < 8 && CurBody().chara->cloth[i] != nullptr; i++) {
                CurBody().chara->cloth[i]->Clear();
            }
            std::fprintf(stderr, "coop: opening: map 1 the last walker ends in the open at (%.0f %.0f), %+d degrees\n", CurBody().pos[0], CurBody().pos[2],
                         forest_partner_spot->deg);
        }
    } else if (const EntranceSpot *spot = EntranceSpotFor(selectMapNo, 2); spot != nullptr) {
        // coop-entrance: the entrance's own spot for this walker, in the lead's frame (no walk check: the walk-in is the
        // arrival motion's, which carries the body out of the stairs' niche whatever stands round the spot).
        CurBody().pos[0] = player[0] - spot->right * axis_x[0] + spot->along * axis_z[0];
        CurBody().pos[1] = player[1];
        CurBody().pos[2] = player[2] - spot->right * axis_x[1] + spot->along * axis_z[1];
        held = -1;
    } else {
        for (int i = pick ? 0 : held < 0 ? 0 : held; i < 4; i++) {
            float side_x = -kSpawnDistance * cosf(kSides[i]);
            float side_z = kSpawnDistance * sinf(kSides[i]);

            CurBody().pos[0] = player[0] + side_x * axis_x[0] + side_z * axis_z[0];
            CurBody().pos[1] = player[1];
            CurBody().pos[2] = player[2] + side_x * axis_x[1] + side_z * axis_z[1];

            held = i;

            if (!pick || PathClear(player, CurBody().pos)) {
                break;
            }
        }
    }

    // coop-entrance: each pick (the opening's start, a cut), where the walker starts in the lead's frame (right of him, along
    // his way: + before him) and from what (the entrance's table, the side table, his trail), with which sides his walk
    // reaches; on stderr, beside the opening's other lines (x-entrance reads it).
    if (pick) {
        const float rx = CurBody().pos[0] - player[0];
        const float rz = CurBody().pos[2] - player[2];
        char        clear[4];

        for (int i = 0; i < 4; i++) {
            const float sx = -kSpawnDistance * cosf(kSides[i]);
            const float sz = kSpawnDistance * sinf(kSides[i]);
            const float at[4] = {player[0] + sx * axis_x[0] + sz * axis_z[0], player[1], player[2] + sx * axis_x[1] + sz * axis_z[1], 1.0f};

            clear[i] = PathClear(player, at) ? 'y' : 'n';
        }
        std::fprintf(stderr, "coop: opening: map %d walker 2 starts %.0f right, %.0f along of the player (%s) at (%.0f %.0f %.0f); player at (%.0f %.0f %.0f) "
                             "motion %d; sides clear right %c left %c front %c behind %c\n",
                     selectMapNo, -(rx * axis_x[0] + rz * axis_x[1]), rx * axis_z[0] + rz * axis_z[1],
                     follow != nullptr ? "trail" : held < 0 ? "entrance table" : kSideNames[held], CurBody().pos[0], CurBody().pos[1], CurBody().pos[2],
                     player[0], player[1], player[2], CharaMain.motion_no, clear[0], clear[1], clear[2], clear[3]);
    }

    const float *facing = follow != nullptr ? follow->axis_z : axis_z;

    CurBody().pos[3] = 1.0f;
    CurBody().velocity[0] = CurBody().velocity[1] = CurBody().velocity[2] = 0.0f;
    CurBody().chara->frame->SetPosition(CurBody().pos);
    const EntranceSpot *turned = follow == nullptr && held < 0 ? EntranceSpotFor(selectMapNo, 2) : nullptr;

    // coop-entrance10 (forest-p1: Toan, the partner, played out first, walked on to his end at -30 degrees still facing the lead's
    // way, 30 off his walk): the partner walking on faces the way it walks, as the lead does.
    const float partner_yaw = forest_partner_spot != nullptr
                                  ? forest_partner_spot->dir
                                  : atan2f(facing[0], facing[1]) + (turned != nullptr ? turned->turn : 0.0f);

    CurBody().chara->frame->SetRotation(0.0f, partner_yaw, 0.0f);
    // (as it stops: its body's clearance there and on the way from 10, by the game's MoveCheck, and its facing against its walk; a log
    // for x-entrance-forest-p1)
    if (forest_partner_stops) {
        const ForestSpot &s = *forest_partner_spot;
        float             way_least = 12.0f;

        for (float along = 10.0f; along < s.dist; along += 4.0f) {
            const float at[4] = {s.end[0] - (s.dist - along) * sinf(s.dir), s.end[1], s.end[2] - (s.dist - along) * cosf(s.dir), 1.0f};

            way_least = std::min(way_least, ForestClearance(at));
        }
        float turn = std::fabs(std::remainder(partner_yaw - s.dir, 2.0f * PI));

        std::fprintf(stderr, "coop: opening: map 1 the partner's walk-on ended %.0f on at %+d degrees: body clearance %.0f at the end, %.0f at the least on "
                             "the way from 10; facing %.0f degrees from the way it walked\n",
                     s.dist, s.deg, ForestClearance(s.end), way_least, turn * 180.0f / PI);
    }

    // The partner arrives as the player does: the motions the opening plays on the player (100, its
    // arrival, held on its last frame), from their first frame, where the partner's model has them.
    if (opening && !was && !CoopMutate("no_arrival")) {
        LoadArrival();
    }

    // Following his way, what he played when he was where she is.
    int index = -1;
    int motion = follow != nullptr ? follow->motion : CharaMain.motion_no;
    int flags = follow != nullptr ? follow->flags : CharaMain.motion_flags;

    // coop-entrance2: on an own entrance, before her delay has passed (his way's first sample stands in for hers), she holds
    // what he began with on its first frame (the forest's stairs motion: her body still in the niche), and starts it when it has
    // (probe e3: the cut at the opening's fourth tick put his stairs motion in that first sample, and she set out with him).
    static bool own_held = false;
    bool        hold = own && opening && follow != nullptr && trail_n <= kTrailTicks && !g_swap_stand_in.on;

    // coop-entrance2, rule 1 for the lead too (Jep 11-12: "the lead waits its own delay too": P1 Xiao and P2 Toan together, Toan
    // at 0 and Xiao 24 after): where the stairs motion carries the body from a still place (Wise Owl Forest), each one's motion
    // starts its character's delay after his began (the shared start), his held on its first frame for his own delay, hers
    // held till her own: no trail of his, so she may go first.
    // (A way the script walks him along, the temple's, the cave's: she still
    // trails him, her delay after his: holding his walk would hold the scene.)
    static int  own_tick = 0;
    static int  shared_start = -1; // (own_tick his stairs motion began, -1 not yet)
    static int  started[2] = {-1, -1}; // (own_tick his and her motion started)
    static float lead_played = 0.0f;   // (ticks of his stairs motion played as his hold ends: ~0 when it held)
    const bool  motion_way = own && selectMapNo == 1;

    g_wait_hidden[0] = false;
    g_wait_hidden[1] = trail_wait && !g_swap_stand_in.on; // (the follower waiting at his start: above)

    if (opening && !was) {
        own_tick = 0;
        forest_partner_done = false;
        forest_walked = 0.0f;
        forest_walking = false;
        forest_lead_on = false;
        forest_lead_walked = 0.0f;
        shared_start = -1;
        started[0] = started[1] = -1;
    }
    own_tick += opening ? 1 : 0;
    if (motion_way && opening) {
        if (shared_start < 0 && CharaMain.motion_no == 100) {
            shared_start = own_tick;
        }
        if (shared_start >= 0) {
            const int lead_wait = EntranceTogetherOffset(EntranceLeadChara());
            int       partner_wait = EntranceTogetherOffset(CurBody().loaded_chara);

            int             lead_index = -1;
            tagMOTION_TYPE *lead_motion = CharaMain.GetMotionParam(100, &lead_index, nullptr, nullptr, nullptr);

            if (own_tick < shared_start + lead_wait) {
                // (held: its time put back to its first frame each tick, whoever steps it: the event's player is stepped by the game
                // with its own flags each tick, so a hold flag of ours was lost, probe: 25 ticks played in a 24-tick hold)
                if (lead_motion != nullptr && lead_motion->motion_info != nullptr && lead_index >= 0) {
                    lead_motion->state.time = static_cast<float>(lead_motion->motion_info[lead_index].start);
                }
            } else if (started[0] < 0) {
                started[0] = own_tick - shared_start;
                lead_played = lead_motion != nullptr && lead_motion->motion_info != nullptr && lead_index >= 0
                                  ? (CharaMain.GetNowTime() - lead_motion->motion_info[lead_index].start) /
                                        std::max(lead_motion->motion_info[lead_index].speed, 0.01f)
                                  : -1.0f;
            }
            motion = 100;
            flags = CharaMain.motion_flags & ~1;
            hold = own_tick < shared_start + partner_wait;
            // (each one waiting for its start is not drawn: EntranceWaitHidden)
            g_wait_hidden[0] = own_tick < shared_start + lead_wait;
            g_wait_hidden[1] = hold;
            // (the partner's own stairs motion played to its end: walks over to the table's spot, above)
            int             partner_index = -1;
            tagMOTION_TYPE *partner_motion = CurBody().chara->GetMotionParam(100, &partner_index, nullptr, nullptr, nullptr);

            // (sticky for the opening: once played out it stays so, whatever she plays next)
            forest_partner_done = forest_partner_done ||
                                  (!hold && partner_motion != nullptr && partner_motion->motion_info != nullptr && partner_index >= 0 && CurBody().chara->motion_no == 100 &&
                                   CurBody().chara->GetNowTime() >= partner_motion->motion_info[partner_index].end - 1.0f);
            // coop-entrance2 round 6 (Jep 11-12: "the opening should end after the LAST walker's animation ends"): the game's script
            // ends the opening when the lead's stairs motion has ended (forest-p1: his held 220 ticks, its opening 563), so a lead
            // that walks in first is held on its last frame till the partner's has played out.
            if (partner_wait > lead_wait && started[0] >= 0 && !forest_partner_done && lead_motion != nullptr &&
                lead_motion->motion_info != nullptr && lead_index >= 0 && CharaMain.motion_no == 100 &&
                lead_motion->state.time >= lead_motion->motion_info[lead_index].end - 2.0f) {
                lead_motion->state.time = static_cast<float>(lead_motion->motion_info[lead_index].end) - 2.0f;
                // (round 7: meanwhile he walks on to the first forward spot, drawn as his stand-in walking (his walk motion, then
                // standing); the game's player is put there as the opening ends.
                if (!forest_lead_on) {
                    forest_lead_on = true;
                    forest_lead_from[0] = player[0];
                    forest_lead_from[1] = player[1];
                    forest_lead_from[2] = player[2];
                    g_forest_after.walk_ticks = 0; // (the stand-in's first ticks: drawn and stepped from its third)
                    std::fprintf(stderr, "coop: opening: map 1 the lead's walk-in played out at tick %d: he walks on to the first forward spot\n", own_tick);
                }
            }
            if (forest_lead_on) {
                forest_lead_walked += kForwardStep;
                if (g_forest_spot_n < 0) { // (coop-entrance10: the end chosen on the floor, his facing as his walk-in left him)
                    ForestChooseSpots(player, atan2f(axis_z[0], axis_z[1]));
                }
                const ForestSpot &mine = g_forest_spots[g_forest_lead_spot];
                const float       way[2] = {mine.end[0] - player[0], mine.end[2] - player[2]};
                const float       far = std::hypot(way[0], way[1]);
                const float       yaw0 = std::hypot(way[0], way[1]) > 0.0f ? atan2f(way[0], way[1]) : mine.dir;
                const float       to[2] = {far * sinf(yaw0), far * cosf(yaw0)};
                const float s = far > 0.0f ? std::min(forest_lead_walked, far) / far : 0.0f;

                g_swap_stand_in.on = true;
                g_swap_stand_in.chara = EntranceLeadChara();
                g_swap_stand_in.place[0] = player[0] + s * to[0];
                g_swap_stand_in.place[1] = player[1];
                g_swap_stand_in.place[2] = player[2] + s * to[1];
                g_swap_stand_in.place[3] = 1.0f;
                g_swap_stand_in.yaw = atan2f(to[0], to[1]);
                g_swap_stand_in.motion = forest_lead_walked < far ? 1 : 0;
                g_swap_stand_in.flags = 0;
                g_swap_stand_in.waiting = false;
                // (as he stops: whether this copy's opening camera still draws any of him, feet, waist or head; a log, draw only, for
                // x-entrance-forest's "out of view" check)
                if (forest_lead_walked >= far && forest_lead_walked - kForwardStep < far) {
                    int in_view = 0;

                    for (const float up : {0.0f, 8.0f, 18.0f}) {
                        float point[4] = {g_swap_stand_in.place[0], g_swap_stand_in.place[1] + up, g_swap_stand_in.place[2], 1.0f};
                        int   screen[4] = {0, 0, 0, 0};
                        const int on = MGRotTransPers(screen, point, 0);
                        const int x = (screen[0] - 0x6C00) >> 4;
                        const int y = ((screen[1] - GS_Y_OFFSET) >> 4) * 2;

                        in_view += on != 0 && x >= -20 && x <= 660 && y >= -40 && y <= 488 ? 1 : 0;
                    }
                    std::fprintf(stderr, "coop: opening: map 1 the lead stops %.0f on at tick %d, %s the opening's view on this copy (%d of feet, waist, head in it)\n",
                                 far, own_tick, in_view == 0 ? "out of" : "still in", in_view);
                }
                // (the probe's view check: where this copy's opening camera draws him; draw only, a log)
            }
            if (!hold && started[1] < 0) {
                started[1] = own_tick - shared_start;
            }
            if (started[0] >= 0 && started[1] >= 0 && (started[0] == own_tick - shared_start || started[1] == own_tick - shared_start)) {
                std::fprintf(stderr, "coop: opening: together on map %d: the stairs motions start %s %d, %s %d ticks after the shared start (the lead's played "
                                     "%.0f ticks at its start)\n",
                             selectMapNo, EntranceCharaName(EntranceLeadChara()), started[0], EntranceCharaName(CurBody().loaded_chara), started[1], lead_played);
            }
        }
    }
    if (motion_way && forest_partner_done && EntranceTogetherOffset(CurBody().loaded_chara) < EntranceTogetherOffset(EntranceLeadChara())) { // (round 7: the partner first, walking on, then standing)
        motion = forest_walking ? 1 : 0;
        flags = 0;
    }
    const bool has = CurBody().chara->GetMotionParam(motion, &index, nullptr, nullptr, nullptr) != nullptr && index >= 0;

    if (opening && has && (motion != CurBody().motion || hold != own_held)) {
        PlayMotion(motion, hold ? (flags | 4 | 1) : (flags | 4));
        if (own && hold != own_held) {
            std::fprintf(stderr, "coop: opening: partner's motion %d %s at trail %d (his at time %.1f)\n", motion, hold ? "held on its first frame" : "starts",
                         trail_n, CharaMain.GetNowTime());
        }
    }
    own_held = hold;


    // (the forest's end, option A: the curve while the opening runs, and her motion carried past its end)
    // (round 7: the earlier walker walks on instead: Jep, "Xiao pushes Toan aside"; the curve below is round 6's, kept for reading
    // only: cand1112c: its switch removed, no row turned it on)
    if (constexpr bool kForestCurve = false; kForestCurve && motion_way && shared_start >= 0 && CurBodyObject() != nullptr) {
        const float side[2] = {-own_spot->right * axis_x[0] + own_spot->along * axis_z[0], -own_spot->right * axis_x[1] + own_spot->along * axis_z[1]};
        // (round 6: inside the opening, by her own ticks into her stairs motion (kForestWalkTicks long): over its last
        // ForestCurveTicks, smooth; ForestCurve's motion time came only on its last ticks, probe curve80: 0.0 apart at tick 556)
        constexpr float kForestWalkTicks = 343.0f;
        const float     partner_ticks = started[1] >= 0 ? static_cast<float>(own_tick - shared_start - started[1]) : -1.0f;
        const float     v = std::clamp((partner_ticks - (kForestWalkTicks - ForestCurveTicks())) / ForestCurveTicks(), 0.0f, 1.0f);
        const float     u = partner_ticks < 0.0f ? ForestCurve(CurBody().chara) : v * v * (3.0f - 2.0f * v);


        if (opening && !hold && u > 0.0f && u <= 1.0f) {
            CurBody().pos[0] = player[0] + u * side[0];
            CurBody().pos[2] = player[2] + u * side[1];
            CurBody().chara->frame->SetPosition(CurBody().pos);
        }
        if (!opening && was && u <= 1.0f) {
            g_forest_tail.on = true;
            g_forest_tail.niche[0] = trail[0].place[0];
            g_forest_tail.niche[1] = trail[0].place[1];
            g_forest_tail.niche[2] = trail[0].place[2];
            g_forest_tail.side[0] = side[0];
            g_forest_tail.side[1] = side[1];
            // (her place back in the niche, her motion where it was: the hop's placement above undone)
            CurBody().pos[0] = g_forest_tail.niche[0] + std::max(u, 0.0f) * side[0];
            CurBody().pos[1] = g_forest_tail.niche[1];
            CurBody().pos[2] = g_forest_tail.niche[2] + std::max(u, 0.0f) * side[1];
            CurBody().chara->frame->SetPosition(CurBody().pos);
            std::fprintf(stderr, "coop: opening: the forest's end: her walk-in plays on past his (%.2f of its curve), no hop\n", std::max(u, 0.0f));
        }
    }

    // (after every placement this tick: the curve's too, round 6)
    // coop-entrance2 (Jep 11-12, forest clipping: "around f240 they start clipping into each other"): both bodies through a together
    // opening: their frames' first child (the hips, where the stairs motions carry them), the nearest they come and the first tick
    // closer than kBodyApart while both are drawn past the script's cut (before it both stand at the map's corner; one waiting for
    // its start is not drawn; option C: his stand-in's place), said at its end (stderr: x-entrance reads it); every tick with
    // DC_COOP_TEST_ENTRANCE_BODIES=1.
    constexpr float kBodyApart = 8.0f;
    static float    near_min = 1e9f;
    static int      near_tick = -1;
    static int      overlap_tick = -1;

    if (opening && !was) {
        near_min = 1e9f;
        near_tick = overlap_tick = -1;
    }
    if (opening && CurBodyObject() != nullptr && CurBody().chara->frame != nullptr && CharaMain.frame != nullptr &&
        CharaMain.frame->child != nullptr && CurBody().chara->frame->child != nullptr) {
        sceVu0FMATRIX his;
        sceVu0FMATRIX hers;

        CharaMain.frame->child->GetLWMatrix(his);
        CurBody().chara->frame->child->GetLWMatrix(hers);
        if (g_swap_stand_in.on) { // (option C: the game's player is drawn as the stand-in on his lagged way, the partner on the live one)
            his[3][0] = g_swap_stand_in.place[0];
            his[3][2] = g_swap_stand_in.place[2];
        }
        const float apart = std::hypot(his[3][0] - hers[3][0], his[3][2] - hers[3][2]);

        const bool both_seen = g_walked_in && !EntranceLeadHidden() && !EntrancePartnerHidden() && !EntranceSwapStandInWaiting();

        if (both_seen && apart < near_min) {
            near_min = apart;
            near_tick = own_tick;
        }
        if (both_seen && apart < kBodyApart && overlap_tick < 0) {
            overlap_tick = own_tick;
        }
    }
    if (!opening && was && forest_lead_on) { // (round 7: the game's player where his stand-in walked on to)
        // coop-entrance9 (Jep 11-12, clip e57: "when control returns, Toan's camera twitches rapidly"; by numbers: 150 draws, the eye's
        // step reversed 47/46 times on y/z, a 38 step): the script's end set the follow camera behind him where he stood (facing out
        // of the niche, the camera inside it, BtSystemScriptAfter); placed 30 on, still facing on, the camera sought a spot behind him
        // inside the niche's wall and was pushed out each few draws. He now turns back to face the niche (waiting for the next one
        // out) and the follow camera is set behind him at his spot, as the script's end sets it: in the open. Both copies alike
        // (MainCamera__4 is game state).
        // coop-entrance10 (Jep 11-12, clip e59: "then he turns around at the end, which looks odd"): he keeps facing the way he
        // walked (the end's camera line is clear: ForestChooseSpots) and the follow camera is set behind him at its clear length
        // (below). Left as the script set it, the camera now follows him out calmly too (e74: largest step 7.4, 2 reversals; set:
        // 0.8, none), so the old twin forest_camera_unreset is retired.
        const float yaw = g_swap_stand_in.yaw;
        {
            float turn = std::fabs(yaw - g_swap_stand_in.yaw);

            turn = turn > PI ? 2.0f * PI - turn : turn;
            const ForestSpot &s = g_forest_spots[g_forest_lead_spot];
            const float      *end = g_swap_stand_in.place;
            const float       way[2] = {end[0] - forest_lead_from[0], end[2] - forest_lead_from[2]};
            const float       walked = std::hypot(way[0], way[1]);
            float             way_least = 12.0f;

            for (float along = 10.0f; along < walked; along += 4.0f) {
                const float at[4] = {forest_lead_from[0] + way[0] * along / walked, end[1], forest_lead_from[2] + way[1] * along / walked, 1.0f};

                way_least = std::min(way_least, ForestClearance(at));
            }
            const float head[4] = {end[0], end[1] + 13.0f, end[2], 1.0f};
            const float back = ForestCameraBack(head, yaw + PI, MainCamera__4.GetHeight(), MainCamera__4.GetDistance());

            std::fprintf(stderr, "coop: opening: map 1 the lead's walk-on ended %.0f on at %+d degrees: body clearance %.0f at the end, %.0f at the least on "
                                 "the way from 10; camera line behind him clear to %.0f back; facing %.0f degrees from the way he walked\n",
                         walked, s.deg, ForestClearance(end), way_least, back, turn * 180.0f / PI);
        }

        CharaMain.SetPosition(g_swap_stand_in.place);
        if (CharaFrame != nullptr) {
            CharaFrame->SetPosition(g_swap_stand_in.place);
            CharaFrame->SetRotation(0.0f, yaw, 0.0f);
        }
        CharaMain.SetRotation(0.0f, yaw, 0.0f);
        // (his own poncho, a cloth, put on him at rest where he now stands, not swung 30 across from the niche: coop-entrance9)
        for (int i = 0; CharaMain.cloth != nullptr && i < 8 && CharaMain.cloth[i] != nullptr; i++) {
            CharaMain.cloth[i]->Clear();
        }
        {
            float angle = yaw + PI_SHORT;

            if (!(angle <= PI_SHORT)) {
                angle -= TWO_PI;
            }
            MainCamera__4.SetAngleSoon(angle);
            MainCamera__4.SetFollow(g_swap_stand_in.place[0], g_swap_stand_in.place[1] + 16.0f - 3.0f, g_swap_stand_in.place[2]);
            // coop-entrance10 (x-entrance-forest e68: the eye put 80 back, its distance, through the trees behind him, and pulled in
            // to 51 the next draw, a 29 jump): the eye set no farther than the camera's line from him is clear (the floor's camera
            // collision, CameraLineClear, as the game's own pull-in sees it), so nothing pulls it on the next draw; the game's
            // CameraAutoMove eases it on from there.
            {
                const float follow[4] = {g_swap_stand_in.place[0], g_swap_stand_in.place[1] + 13.0f, g_swap_stand_in.place[2], 1.0f};
                const float up = MainCamera__4.GetHeight();
                const float back = ForestCameraBack(follow, angle, up, MainCamera__4.GetDistance());

                std::fprintf(stderr, "coop: opening: map 1 the follow camera set %.0f back (of %.0f), %.0f up, its line to him clear\n", back,
                             MainCamera__4.GetDistance(), up);
                MainCamera__4.SetDistance(back);
            }
            MainCamera__4.Step(-1);
        }
        g_swap_stand_in.on = false;
        forest_lead_on = false;
        std::fprintf(stderr, "coop: opening: map 1 the lead walked on to (%.0f %.0f %.0f) as the opening ended\n", g_swap_stand_in.place[0],
                     g_swap_stand_in.place[1], g_swap_stand_in.place[2]);
    }
    if (!opening && was && selectMapNo == 1 && own) { // (round 6: the opening lasts till the last walker's walk-in has played out)
        std::fprintf(stderr, "coop: opening: map 1 ended at tick %d with the partner's walk-in %s\n", own_tick, forest_partner_done ? "played out" : "still playing");
    }
    if (!opening && was && near_tick >= 0) {
        std::fprintf(stderr, "coop: opening: together on map %d: the bodies came %.1f apart at their nearest (tick %d), first closer than %.0f at %d\n",
                     selectMapNo, near_min, near_tick, kBodyApart, overlap_tick);
    }
    // coop-six6 (C3): the opening's length, link tick to link tick (its entrance with 2 or 3 walkers measured alike: the seats' ends ride it)
    static long long opened_at = -1;

    if (opening && !was) {
        opened_at = NetplayLinkTick();
    } else if (!opening && was && opened_at >= 0) {
        std::fprintf(stderr, "coop: opening: map %d's opening ends at link tick %lld, %lld ticks after it began (%s)\n", selectMapNo, (long long) NetplayLinkTick(),
                     (long long) (NetplayLinkTick() - opened_at), EntranceTogether() ? "together" : "alone");
        opened_at = -1;
    }

    // DC_COOP_DEBUG: the opening tick by tick, where the player is drawn (its frame's world place,
    // which a scene's reference moves) beside where the game keeps it, and where the partner stands.
    static int opening_tick = 0;

    opening_tick = opening && !was ? 0 : opening_tick + 1;

    if (CoopDebug() && (opening_tick < 8 || opening_tick % 10 == 0 || !opening)) {
        std::printf("coop-debug: opening %d%s: player pos (%.1f %.1f %.1f) drawn (%.1f %.1f %.1f) yaw %.2f drawn yaw %.2f ref %d motion %d; "
                    "partner (%.1f %.1f %.1f) %s %d motion %d/%d\n",
                    opening_tick, opening ? "" : " (ended)", CharaMain.pos[0], CharaMain.pos[1], CharaMain.pos[2], player[0], player[1], player[2],
                    rotation[1], atan2f(axis_z[0], axis_z[1]), CharaMain.frame->reference, CharaMain.motion_no, CurBody().pos[0],
                    CurBody().pos[1], CurBody().pos[2], follow != nullptr ? "trail" : "side", follow != nullptr ? trail_n : held,
                    CurBody().motion, CurBody().chara->motion_no);
    }
}
