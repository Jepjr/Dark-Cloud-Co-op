// coop_lobby_models.cpp's part: the carousel and the dev hook. Included by coop_lobby_models.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- coop-lobbycarousel (Jep's idea 2026-11-02, built 11-21) -----------------------------------------------------------
// Every slot's well draws the same six models, so they stand in one ring: member m at m x 60 degrees round its centre
// (Toan at 0; each next one to the right of the one before, the ring seen from outside), each turned so its own hero shot
// looks in at the ring's centre: the eye outside the ring, the member's pose shot exactly as before, the members across
// the ring faintly behind it. A slot's Left / Right (its member changes) pans its camera round the ring to the next
// member's exact pose shot: eye and target each moved in rings about the centre (angle round, distance out, height) with
// the lens and roll, eased over PanTicks; a press mid-pan pans on from where the camera is to the newest member.
// Each model is stepped, posed, framed and lit in its own space exactly as on its own, and drawn with the view turned by
// its place on the ring: nothing of the models changes, nothing more loads. Drawn: the slot's member, and each other one
// whose centre stands behind the slot's target point and inside the well (a cull on centres), far first, faint (its
// lights and fade scaled, DC_LOBBY_CAROUSEL_FAINT), full again as the camera comes round to it.
// DC_LOBBY_MODELS_MUTATE=carousel_off (the twin): each slot its member alone, as before. Log lines "lobby-carousel:".
constexpr float kRingStep = 6.2831853f / kMembers;
constexpr int   kRingSlots = 8;
constexpr int   kPlacings = 60;

struct Polar {
    float eye_angle = 0.0f, eye_out = 0.0f, eye_y = 0.0f;
    float target_angle = 0.0f, target_out = 0.0f, target_y = 0.0f;
    float scale = 0.0f, roll = 0.0f;
};

struct Pan {
    int   to = -1;   // the member the slot's camera is on, or pans to (-1: not drawn yet)
    int   from = -1; // the member it set out from
    int   tick = 0;  // ticks into the pan
    bool  active = false;
    Polar start, now; // where it set out from; where it is this frame
    // The lock-in's flourish (Jep 11-21: the camera flourishes a bit as a member is picked, over the bones' blend): ticks
    // into it (-1 none), and whether the slot's member was locked the frame before (a lock while on it starts one).
    int   flourish = -1;
    bool  was_locked = false;
};

struct Ring {
    int      placings[kMembers] = {}; // steps placed so far (kPlacings, then fixed)
    float    turn[kMembers] = {};     // the member's own space turned by this about y onto the ring
    float    shift[kMembers][2] = {}; // then moved by this (x, z)
    unsigned stepped = 0;             // members stepped this frame
    unsigned weapons = 0;             // members whose weapon followed its hand this frame
    unsigned shown_now = 0, shown_last = 0; // members some slot is on, this frame and the last (their sounds play)
    int      last_slot = 1 << 30;     // the slot drawn last: a slot not after it starts a new frame
    long     frame = 0;
    // draw time (DC_LOBBY_CAROUSEL_TIME=1): this frame's, and the window's
    double   frame_us = 0.0, sum_us = 0.0, max_us = 0.0;
    std::chrono::steady_clock::time_point frame_at{}; // the frame's start, for the frames' interval (the frame rate)
    double   sum_gap_us = 0.0, max_gap_us = 0.0;
    int      frame_models = 0, sum_models = 0, frames = 0, frame_slots = 0, sum_slots = 0;
    Pan      pans[kRingSlots];
    // coop-pt6roulette: each view this frame's draws set, in order (slot x 8 + member), the last frame's, and whether this
    // frame's came in another order (ViewSet's trace)
    std::vector<int> views_now, views_last;
    bool             views_cut = false;
} g_ring;
COOP_LOCAL(g_ring, "this copy's lobby models (presentation)");

void RingReset() {
    g_ring = Ring{};
}

bool CarouselOff() {
    static const bool off = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "carousel_off");
    return off;
}

float RingRadius() {
    static const float radius = [] {
        const char *v = TestEnv("DC_LOBBY_CAROUSEL_RADIUS");
        return v != nullptr ? static_cast<float>(std::atof(v)) : 10.5f;
    }();
    return radius;
}

// The flourish (default h4b, Jep 11-22, 52 ticks; DC_LOBBY_CAROUSEL_FLOURISH=arc|push|rise|helix|circle|none, its length DC_LOBBY_CAROUSEL_FLOURISH_TICKS):
// over its ticks the eye swung round the target (arc), in toward it (push) or up over it (rise) and back, by a bump that
// leaves and lands at rest (0.5 - 0.5 cos 2 pi t: no jolt at either end); or (Jep 11-21's prototypes) a whole turn round
// the target, eased in and out (smootherstep), rising and settling as it goes (helix) or on a plane tilted 25 degrees,
// low in front and high behind (circle). On top of the lock's own camera move; it lands on the shot exactly (a turn of
// 2 pi, the bump at 0). Members it passes between and its target are culled (Draw: only those behind the target show).
int FlourishKind() {
    static const int kind = [] {
        const char *v = TestEnv("DC_LOBBY_CAROUSEL_FLOURISH");
        return v == nullptr                    ? 8
               : std::strcmp(v, "push") == 0   ? 1
               : std::strcmp(v, "rise") == 0   ? 2
               : std::strcmp(v, "helix") == 0  ? 3
               : std::strcmp(v, "circle") == 0 ? 4
               : std::strcmp(v, "h2") == 0     ? 5
               : std::strcmp(v, "h3") == 0     ? 6
               : std::strcmp(v, "h4") == 0     ? 7
               : std::strcmp(v, "h4b") == 0    ? 8
               : std::strcmp(v, "arc") == 0    ? 0
               : std::strcmp(v, "none") == 0   ? -1
                                               : 0;
    }();
    return kind;
}

int FlourishTicks() {
    static const int ticks = std::max(2, TestEnvInt("DC_LOBBY_CAROUSEL_FLOURISH_TICKS", FlourishKind() == 8 ? 52 : FlourishKind() >= 3 ? 54 : 36));
    return ticks;
}

// d turned by angle about the unit axis k (Rodrigues).
void TurnAbout(float *d, const float *k, float angle) {
    const float c = std::cos(angle), n = std::sin(angle);
    const float along = k[0] * d[0] + k[1] * d[1] + k[2] * d[2];
    const float cross[3] = {k[1] * d[2] - k[2] * d[1], k[2] * d[0] - k[0] * d[2], k[0] * d[1] - k[1] * d[0]};

    for (int i = 0; i < 3; i++) {
        d[i] = d[i] * c + cross[i] * n + k[i] * along * (1.0f - c);
    }
}

// Jep 11-21's second round of full turns (helix "a bit flat", circle "stops halfway and goes back down"): the eye on a sphere
// about the target, its turn round her (smootherstep, a whole turn) and its climb toward overhead set apart, so the climb has
// a shape of its own. h2: up to 65% of the way from its height to overhead, climbing on past the half turn (smoothstep to
// three quarters of the time) and settling only in the last quarter. h3: a follow-through spiral, one climb over three
// quarters (fast first, easing to the top), a push in of 15% at the top, then one sweep down onto the shot. h4: h2 banking
// into the turn (up to 7 degrees of roll at the middle), level as it lands. Each lands on the shot (a whole turn, the climb,
// push and roll back to 0 with no pace left).
void FlourishSphere(float t, float *d, float &roll) {
    const int   kind = FlourishKind();
    const float out = std::hypot(d[0], d[1], d[2]);
    float       azimuth = std::atan2(d[0], d[2]);
    float       elevation = std::asin(std::clamp(d[1] / std::max(out, 1.0e-3f), -1.0f, 1.0f));
    const float turn = 6.2831853f * t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    float       climb, push = 0.0f;

    if (kind == 6) {
        climb = t < 0.75f ? std::sin(1.5707963f * t / 0.75f) : 0.5f + 0.5f * std::cos(3.1415927f * (t - 0.75f) / 0.25f);
        push = 0.15f * climb;
    } else if (kind == 8) {
        // h4b (Jep 11-21: no dip at the start, a settle rather than a drop): the climb leaves at once (a sine's rise, under
        // the lock's own camera move lowering the shot) to its top at 60% of the time, then down over the last 40%, smoothstep
        climb = t < 0.6f ? std::sin(1.5707963f * t / 0.6f) : Smooth((1.0f - t) / 0.4f);
    } else {
        climb = t < 0.75f ? Smooth(t / 0.75f) : Smooth((1.0f - t) / 0.25f);
    }
    elevation += (1.48f - elevation) * 0.65f * climb; // (1.48: just short of overhead, so the view never flips)
    azimuth += turn;
    const float r = out * (1.0f - push);

    d[0] = r * std::cos(elevation) * std::sin(azimuth);
    d[1] = r * std::sin(elevation);
    d[2] = r * std::cos(elevation) * std::cos(azimuth);
    if (kind == 7 || kind == 8) {
        roll += 0.122f * std::sin(3.1415927f * t) * std::sin(3.1415927f * t);
    }
}

void Flourish(float t, float *eye, const float *target, float &roll) {
    const float bump = 0.5f - 0.5f * std::cos(6.2831853f * t);
    float       d[3] = {eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};

    if (FlourishKind() >= 5) {
        FlourishSphere(t, d, roll);
    } else if (FlourishKind() >= 3 && FlourishKind() <= 4) {
        const float turn = 6.2831853f * t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); // (smootherstep: still at both ends)
        const float out = std::hypot(d[0], d[1], d[2]);
        const float flat = std::max(1.0e-3f, std::hypot(d[0], d[2]));

        if (FlourishKind() == 3) {
            const float up[3] = {0.0f, 1.0f, 0.0f};

            TurnAbout(d, up, turn);
            d[1] += 0.35f * bump * out; // (up a third of the way over her at the half turn, back down to land)
            const float now = std::hypot(d[0], d[1], d[2]);

            for (float &v : d) {
                v *= out / now;
            }
        } else {
            // (the axis leans 25 degrees from upright toward the eye: the far side of the circle rides higher)
            const float lean = 0.436f;
            const float k[3] = {std::sin(lean) * d[0] / flat, std::cos(lean), std::sin(lean) * d[2] / flat};

            TurnAbout(d, k, turn);
        }
    } else if (FlourishKind() == 0) {
        const float a = 0.45f * bump, c = std::cos(a), n = std::sin(a); // (about 26 degrees round at its height)

        const float x = c * d[0] + n * d[2];
        d[2] = -n * d[0] + c * d[2];
        d[0] = x;
        for (float &v : d) {
            v *= 1.0f - 0.08f * bump;
        }
    } else if (FlourishKind() == 1) {
        for (float &v : d) {
            v *= 1.0f - 0.22f * bump; // (a push in to about four fifths of the way)
        }
    } else {
        const float out = std::hypot(d[0], d[1], d[2]);
        const float a = 0.2f * bump, c = std::cos(a), n = std::sin(a); // (a little round as it rises)
        const float x = c * d[0] + n * d[2];

        d[2] = -n * d[0] + c * d[2];
        d[0] = x;
        d[1] += 0.25f * bump * out;
        const float now = std::hypot(d[0], d[1], d[2]);

        for (float &v : d) {
            v *= out / now;
        }
    }
    for (int i = 0; i < 3; i++) {
        eye[i] = target[i] + d[i];
    }
}

int PanTicks() {
    static const int ticks = std::max(1, TestEnvInt("DC_LOBBY_CAROUSEL_PAN_TICKS", 14));
    return ticks;
}

// The members behind: their lights' brightness and their fade, as shares of the slot's, and a silhouette's fade on top
// (one not yet in the story: all black, so it reads as a dark mass behind; 0 leaves it out)
// (DC_LOBBY_CAROUSEL_FAINT=<shade>,<fade>[,<silhouette fade>]).
void Faint(float &shade, float &fade, float &dark) {
    COOP_LOCAL_FN(test) static float s = 0.6f, f = 0.7f, d = 0.3f;
    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        if (const char *v = TestEnv("DC_LOBBY_CAROUSEL_FAINT"); v != nullptr) {
            std::sscanf(v, "%f,%f,%f", &s, &f, &d);
        }
    }
    shade = s;
    fade = f;
    dark = d;
}

// A point of member m's own space on the ring, and back.
void ToRing(int m, const float *p, float *out) {
    const float c = std::cos(g_ring.turn[m]), n = std::sin(g_ring.turn[m]);
    const float x = c * p[0] + n * p[2] + g_ring.shift[m][0];
    const float z = -n * p[0] + c * p[2] + g_ring.shift[m][1];

    out[0] = x;
    out[1] = p[1];
    out[2] = z;
}

void FromRing(int m, const float *p, float *out) {
    const float c = std::cos(g_ring.turn[m]), n = std::sin(g_ring.turn[m]);
    const float x = p[0] - g_ring.shift[m][0], z = p[2] - g_ring.shift[m][1];

    out[0] = c * x - n * z;
    out[1] = p[1];
    out[2] = n * x + c * z;
}

// Member m's own space to the ring's, as a matrix (column-major, [column][row]).
void RingMatrix(int m, sceVu0FMATRIX out) {
    const float c = std::cos(g_ring.turn[m]), n = std::sin(g_ring.turn[m]);

    std::memset(out, 0, sizeof(sceVu0FMATRIX));
    out[0][0] = c;
    out[0][2] = -n;
    out[1][1] = 1.0f;
    out[2][0] = n;
    out[2][2] = c;
    out[3][0] = g_ring.shift[m][0];
    out[3][2] = g_ring.shift[m][1];
    out[3][3] = 1.0f;
}

// Placed once an Open, by its hero shot (the pose shot, unlocked): its line of sight across the ground pointing in at the
// centre, and the point of that line nearest the member's feet (its own origin) on the ring at m x 60 degrees: the member
// stands on the ring, its shot looks through it at the ring's centre.
void Place(int m, const Shot &rest, bool say) {
    float       look_x = rest.target[0] - rest.eye[0], look_z = rest.target[2] - rest.eye[2];
    const float length = std::hypot(look_x, look_z);

    if (length > 1.0e-3f) {
        look_x /= length;
        look_z /= length;
    } else {
        look_x = 0.0f;
        look_z = -1.0f;
    }
    const float look = std::atan2(look_x, look_z);
    const float along = -(rest.eye[0] * look_x + rest.eye[2] * look_z); // (the line's point nearest the origin)
    const float anchor[2] = {rest.eye[0] + along * look_x, rest.eye[2] + along * look_z};
    const float angle = static_cast<float>(m) * kRingStep;
    const float turn = angle + 3.14159265f - look;
    const float c = std::cos(turn), n = std::sin(turn);
    const float r = RingRadius();

    g_ring.turn[m] = turn;
    g_ring.shift[m][0] = r * std::sin(angle) - (c * anchor[0] + n * anchor[1]);
    g_ring.shift[m][1] = r * std::cos(angle) - (-n * anchor[0] + c * anchor[1]);
    if (!say) {
        return;
    }
    std::fprintf(stderr, "lobby-carousel: member %d placed at %.0f degrees on a ring of %.1f, turned %.1f degrees (its shot looks in at the centre)\n", m,
                 angle * 57.29578f, r, Wrap(turn) * 57.29578f);
}

Polar PolarOf(const float *eye, const float *target, float scale, float roll) {
    Polar p;

    p.eye_angle = std::atan2(eye[0], eye[2]);
    p.eye_out = std::hypot(eye[0], eye[2]);
    p.eye_y = eye[1];
    p.target_angle = std::atan2(target[0], target[2]);
    p.target_out = std::hypot(target[0], target[2]);
    p.target_y = target[1];
    p.scale = scale;
    p.roll = roll;
    return p;
}

void FromPolar(const Polar &p, float *eye, float *target) {
    eye[0] = p.eye_out * std::sin(p.eye_angle);
    eye[1] = p.eye_y;
    eye[2] = p.eye_out * std::cos(p.eye_angle);
    target[0] = p.target_out * std::sin(p.target_angle);
    target[1] = p.target_y;
    target[2] = p.target_out * std::cos(p.target_angle);
}

Polar Between(const Polar &a, const Polar &b, float t) {
    Polar p;

    p.eye_angle = a.eye_angle + Wrap(b.eye_angle - a.eye_angle) * t;
    p.eye_out = a.eye_out + (b.eye_out - a.eye_out) * t;
    p.eye_y = a.eye_y + (b.eye_y - a.eye_y) * t;
    p.target_angle = a.target_angle + Wrap(b.target_angle - a.target_angle) * t;
    p.target_out = a.target_out + (b.target_out - a.target_out) * t;
    p.target_y = a.target_y + (b.target_y - a.target_y) * t;
    p.scale = a.scale + (b.scale - a.scale) * t;
    p.roll = a.roll + (b.roll - a.roll) * t;
    return p;
}

// A slot's draw begins: a slot not after the last one drawn starts a new frame (the lobby draws its slots in order).
void RingFrame(int slot) {
    if (slot > g_ring.last_slot) {
        g_ring.last_slot = slot;
        return;
    }
    g_ring.last_slot = slot;
    g_ring.stepped = g_ring.weapons = 0;
    g_ring.shown_last = g_ring.shown_now;
    g_ring.shown_now = 0;
    g_ring.frame++;
    g_ring.views_last = std::move(g_ring.views_now);
    g_ring.views_now.clear();
    g_ring.views_cut = false;
    const auto   now = std::chrono::steady_clock::now();
    const double gap = g_ring.frame_at.time_since_epoch().count() != 0 ? std::chrono::duration<double, std::micro>(now - g_ring.frame_at).count() : 0.0;

    g_ring.frame_at = now;
    if (g_ring.frame_slots > 0) {
        g_ring.sum_gap_us += gap;
        g_ring.max_gap_us = std::max(g_ring.max_gap_us, gap);
        g_ring.sum_us += g_ring.frame_us;
        g_ring.max_us = std::max(g_ring.max_us, g_ring.frame_us);
        g_ring.sum_models += g_ring.frame_models;
        g_ring.sum_slots += g_ring.frame_slots;
        g_ring.frames++;
    }
    g_ring.frame_us = 0.0;
    g_ring.frame_models = g_ring.frame_slots = 0;
    // DC_LOBBY_CAROUSEL_TIME=1: the models' time a frame (stepping, framing and drawing every slot's well), every 120 frames.
    if (static const bool timed = TestEnvOn("DC_LOBBY_CAROUSEL_TIME"); timed && g_ring.frames >= 120) {
        std::fprintf(stderr, "lobby-carousel: draw time %.3f ms a frame (max %.3f) over %d frames: %.1f slots, %.1f models a frame (%s); frames %.2f ms apart (max %.2f)\n",
                     g_ring.sum_us / 1000.0 / g_ring.frames, g_ring.max_us / 1000.0, g_ring.frames, (double) g_ring.sum_slots / g_ring.frames,
                     (double) g_ring.sum_models / g_ring.frames, CarouselOff() ? "each slot its member alone" : "the ring", g_ring.sum_gap_us / 1000.0 / g_ring.frames,
                     g_ring.max_gap_us / 1000.0);
        g_ring.sum_us = g_ring.max_us = g_ring.sum_gap_us = g_ring.max_gap_us = 0.0;
        g_ring.sum_models = g_ring.sum_slots = g_ring.frames = 0;
    }
}

// Member m stepped once a frame, whichever slot draws first, its listener its own shot's eye (as before); its sounds only
// when some slot is on it (a member standing behind is silent). Placed on the ring at its first step.
void StepOnce(Well &well, int m, float w, float h, float title_scale) {
    if ((g_ring.stepped & (1u << m)) != 0) {
        return;
    }
    g_ring.stepped |= 1u << m;
    const Shot shot = ShotOf(well, m, w, h, title_scale, true);
    const bool heard = ((g_ring.shown_now | g_ring.shown_last) & (1u << m)) != 0;

    Step(well, shot.eye, heard);
    // (placed again each of its first steps while its pose and the camera's follow settle, then fixed: a member running
    // locked keeps its place on the ring)
    if (g_ring.placings[m] < kPlacings) {
        g_ring.placings[m]++;
        Place(m, ShotOf(well, m, w, h, title_scale, false, true), g_ring.placings[m] == kPlacings);
    }
}

// coop-pt6roulette (Jep's playtest 6, 12-02: "when rotating from ungaga to ruby ... xiaos model flashing over the closer models
// during the rotation, this happens on every rotation very very briefly"; and player 1's card flickering black hovering Ruby): a
// window between ticks shows each tick's list interpolated from the last one's, and the renderer paired a tick's cameras (its distinct
// views, in the order first drawn with) with the last tick's BY INDEX. Every member a card draws has a view of its own (the card's
// camera turned by the member's ring place), drawn far first, so when the order changed (members passing in depth in a pan or an
// idle sway, a member eased in or out, a second card's) a member's camera was paired with another member's: the frames between those
// ticks drew it through a view half way to another place on the ring, huge and near (Xiao over the nearer members; a member's back
// filling Ruby's card dark). Headless runs present each tick as it is, so only an interpolating window showed it. Class: views
// whose order is not the same tick to tick (the lobby's alone: the game's own cameras draw in a fixed order). Each view a card sets
// now carries its own key (the card and the member: gfx::SetCameraKey, Kazarov recipes K011/K014/K015/K019), and the renderer pairs a
// keyed camera with the last tick's camera of its key: every frame between ticks sees each member through its own camera half way,
// whatever the order (no cut: the pan as smooth as any other camera). The keys end with the card's draw (Draw). The trace notes each
// frame whose views came in another order than the last one's. DC_LOBBY_MODELS_MUTATE=camera_reorder (twin): no keys, the cameras
// paired by their order, as before.
constexpr gfx::InterpKey kLobbyCameraKey = 0x4C4F424200000000ull; // ("LOBB": the lobby's cards; + slot x 8 + member + 1)

void ViewSet(sceVu0FMATRIX view, float *eye, int slot, int member) {
    static const bool reorder = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "camera_reorder");

    if (slot >= 0) {
        const std::size_t i = g_ring.views_now.size();
        const int         id = slot * 8 + member;

        g_ring.views_now.push_back(id);
        if (!g_ring.views_cut && (i >= g_ring.views_last.size() || g_ring.views_last[i] != id)) {
            g_ring.views_cut = true;
            if (static const bool trace = TestEnvOn("DC_LOBBY_CAROUSEL_TRACE"); trace) {
                std::fprintf(stderr, "lobby-carousel: frame %ld's views reordered at %zu (slot %d member %d)%s\n", g_ring.frame, i, slot + 1, member,
                             reorder ? " (camera_reorder: paired by their order)" : ": paired by their keys");
            }
        }
    }
    gfx::SetCameraKey(slot >= 0 && !reorder ? kLobbyCameraKey + static_cast<gfx::InterpKey>(slot * 8 + member + 1) : 0);
    MGPortSetViewMatrixNoCut(view, eye);
}

// coop-pt4carousel: how much a member seen at o (its half reach on the card ho) hides one seen at s (hs, height tall): the share of the
// smaller one's box the two cover together on the card, across times up, eased, times how far it stands nearer than that one's centre
// (eased over that one's reach, 0.35 of its height). 0 beside it or behind it, 1 well in front and over it; smooth in both.
float Hides(const float *o, const float *ho, const float *s, const float *hs, float height, float scale) {
    const float at_s = scale / s[2], at_o = scale / o[2];
    const float across = std::clamp((hs[0] + ho[0] - std::fabs(o[0] * at_o - s[0] * at_s)) / (2.0f * std::min(hs[0], ho[0])), 0.0f, 1.0f);
    const float up = std::clamp((hs[1] + ho[1] - std::fabs(o[1] * at_o - s[1] * at_s)) / (2.0f * std::min(hs[1], ho[1])), 0.0f, 1.0f);
    return Smooth(across * up) * Smooth((s[2] - o[2]) / (0.35f * height));
}

} // namespace

void Draw(int member, float x, float y, float w, float h, int alpha, bool step, int slot) {
    Well *found = Find(member);

    if (found == nullptr || w < 4.0f || h < 4.0f) {
        return;
    }

    Well &well = *found;

    // The rect in the renderer's logical frame (the title's 448 rows are centred in it, as its MENU_Y lowers them).
    const gfx::LogicalRect            rect = {x, y + (SCREEN_HEIGHT - 448) / 2.0f, w, h};
    const RenderInfo                  saved_info = mgRenderInfo;
    const dc::render::MGPortRegisters saved_registers = dc::render::MGPortCurrent();
    const float                       side = Det3(saved_info.view) < 0.0f ? -1.0f : 1.0f;
    const float                       title_scale = saved_info.scale[0] > 1.0f ? saved_info.scale[0] : 512.0f;
    const auto                        began = std::chrono::steady_clock::now();
    const bool                        ring = slot >= 0 && slot < kRingSlots && !CarouselOff();

    if (slot >= 0) {
        RingFrame(slot);
        g_ring.frame_slots++;
    }
    g_skin_slot = slot;
    struct SkinSlotEnd {
        ~SkinSlotEnd() { g_skin_slot = -1; }
    } skin_slot_end;

    if (!ring) {
        // Each slot its member alone, in its own space (the demo, the sheet, the twin).
        const Shot shot = ShotOf(well, member, w, h, title_scale, step);

        // (a second draw of the member this frame, in another player's slot: drawn as it stands, not stepped again)
        if (step) {
            Step(well, shot.eye, true);
        }
        SayFirstDraw(member, rect, shot, well.height, saved_info.near[2]);

        sceVu0FMATRIX view;

        LookAt(view, shot.eye, shot.target, side, shot.roll);
        OpenWell(rect, shot.scale);
        ViewSet(view, const_cast<float *>(shot.eye), slot, member);
        DrawBody(well, member, view, shot.eye, rect, shot.scale, alpha, well.shade, step, true);
        BoneTrace(well, member, slot >= 0 ? g_ring.frame : -1);
        g_ring.frame_models++;
    } else {
        g_ring.shown_now |= 1u << member;
        // Every loaded member stepped and placed while the ring settles (its first kPlacings frames); then the slot's own
        // member, and each other one as a well first draws it this frame (a member no well shows is not stepped).
        for (int m = 0; m < kMembers; m++) {
            if (Well *other = Find(m); other != nullptr && g_ring.placings[m] < kPlacings) {
                StepOnce(*other, m, w, h, title_scale);
            }
        }
        StepOnce(well, member, w, h, title_scale);
        // The slot's member's own shot this frame, on the ring.
        const Shot live = ShotOf(well, member, w, h, title_scale, false);
        float      eye[4] = {0.0f, 0.0f, 0.0f, 1.0f}, target[3];

        ToRing(member, live.eye, eye);
        ToRing(member, live.target, target);
        SayFirstDraw(member, rect, live, well.height, saved_info.near[2]);

        // The pan: a new member for the slot sets out from where its camera is (mid-pan too) to the new one's live shot.
        // DC_LOBBY_MODELS_MUTATE=pan_snap (the pan's twin): the camera jumps to the new member.
        static const bool snap = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "pan_snap");
        Pan              &pan = g_ring.pans[slot];
        const Polar       at = PolarOf(eye, target, live.scale, live.roll);

        if (pan.to != member) {
            const bool mid = pan.active;

            if (pan.to >= 0 && !snap) {
                pan.start = pan.now;
                pan.active = true;
                pan.tick = 0;
                std::fprintf(stderr, "lobby-carousel: slot %d pans from member %d to %d (%.1f degrees round%s)\n", slot + 1, pan.to, member,
                             Wrap(at.target_angle - pan.start.target_angle) * 57.29578f, mid ? ", pressed mid-pan: on from where the camera is" : "");
            } else {
                pan.active = false;
            }
            pan.from = pan.to;
            pan.to = member;
            pan.was_locked = well.locked; // (a slot come round to a member already locked: no flourish)
        }
        if (well.locked && !pan.was_locked && FlourishKind() >= 0 && pan.flourish < 0) {
            pan.flourish = 0;
            std::fprintf(stderr, "lobby-carousel: slot %d flourishes on member %d's lock-in (%d ticks)\n", slot + 1, member, FlourishTicks());
        }
        pan.was_locked = well.locked;
        Polar cam = at;

        if (pan.active) {
            pan.tick++;
            if (pan.tick >= PanTicks()) {
                pan.active = false;
                // (the eye and target in the member's own space against its own shot's: the pose shot exactly, off by rounding only)
                float own_eye[3], own_target[3], off = 0.0f;

                FromRing(member, eye, own_eye);
                FromRing(member, target, own_target);
                for (int i = 0; i < 3; i++) {
                    off = std::max({off, std::fabs(own_eye[i] - live.eye[i]), std::fabs(own_target[i] - live.target[i])});
                }
                std::fprintf(stderr, "lobby-carousel: slot %d on member %d after %d ticks: its pose shot, eye (%.3f %.3f %.3f) target (%.3f %.3f %.3f) lens %.1f, off its own by %.5f\n",
                             slot + 1, member, pan.tick, own_eye[0], own_eye[1], own_eye[2], own_target[0], own_target[1], own_target[2], cam.scale, off);
            } else {
                cam = Between(pan.start, at, Smooth(static_cast<float>(pan.tick) / static_cast<float>(PanTicks())));
                FromPolar(cam, eye, target);
            }
        }
        pan.now = cam;

        if (pan.flourish >= 0) {
            pan.flourish++;
            if (pan.flourish >= FlourishTicks()) {
                pan.flourish = -1;
            } else {
                Flourish(static_cast<float>(pan.flourish) / static_cast<float>(FlourishTicks()), eye, target, cam.roll);
            }
        }

        sceVu0FMATRIX view;

        LookAt(view, eye, target, side, cam.roll);
        OpenWell(rect, cam.scale);

        // The members to draw: the slot's own, and each other one at its strength on the card (below); far ones first. Each one's
        // weight: 1 where the camera's target is on it, 0 a place round (60 degrees) on.
        // coop-pt4carousel (Jep's playtest 4, 12-02: "they still flicker when you're moving between characters"; "when Ungaga is
        // hovered, you can't see the other characters behind him"): a member's strength, 1 whole .. 0 left out, follows the camera
        // and the poses smoothly, never cut on one frame. The well's scissor clips each member to the card exactly (one off it draws
        // nothing), so being outside the well takes no test of its own; and a member fades out only where it would hide the slot's
        // member: as it stands nearer than his centre (by up to his own reach) and covers him on the card. Before, a member was cut
        // outright when a reach guessed from its height put it outside the well (arms, a weapon or a big body still in the card), or
        // when its centre stood nearer than the camera's target point by any amount: a target and a centre lie off the member's ring
        // place (Ungaga's shot looks at a point 7 behind him), so his neighbours level beside him were cut, and a member crossing
        // either line in a pan, an idle sway or the pan's last frame (the member left lost its pass then) blinked out and back.
        // DC_LOBBY_MODELS_MUTATE=cut_cull (the twin): the cuts as before.
        static const bool cut = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "cut_cull");
        struct Drawn {
            int   m;
            float depth;
            float weight;
            float strength;
        } drawn[kMembers];
        int         count = 0;
        const float target_depth = view[0][2] * target[0] + view[1][2] * target[1] + view[2][2] * target[2] + view[3][2];
        float       seen[kMembers][3] = {}, half[kMembers][2] = {}; // (each one's centre seen, its half reach across and up on the card)
        bool        inside[kMembers] = {};                              // (its reach into the card: the trace's)

        for (int m = 0; m < kMembers; m++) {
            if (Well *other = Find(m); other != nullptr) {
                float centre[3];

                ToRing(m, other->centre, centre);
                for (int r = 0; r < 3; r++) {
                    seen[m][r] = view[0][r] * centre[0] + view[1][r] * centre[1] + view[2][r] * centre[2] + view[3][r];
                }
                // (a member's reach about its centre: half its height up and down, a third across for arms and a weapon)
                const float at = cam.scale / std::max(seen[m][2], 1.0f);
                half[m][0] = 0.35f * other->height * at;
                half[m][1] = 0.6f * other->height * at;
                inside[m] = seen[m][2] > 1.0f && std::fabs(seen[m][0]) * at - half[m][0] < 0.5f * w && std::fabs(seen[m][1]) * at - half[m][1] < 0.5f * h;
            }
        }
        float looked[kMembers] = {}, looked_sum = 0.0f; // (each member's share of the camera's look: its weight, below)

        for (int m = 0; m < kMembers; m++) {
            if (Find(m) != nullptr) {
                looked[m] = Smooth(1.0f - std::fabs(Wrap(static_cast<float>(m) * kRingStep - cam.target_angle)) / kRingStep);
                looked_sum += looked[m];
            }
        }
        looked_sum = std::max(looked_sum, 1.0e-6f);
        for (int m = 0; m < kMembers; m++) {
            Well *other = Find(m);

            if (other == nullptr) {
                continue;
            }
            const float weight = Smooth(1.0f - std::fabs(Wrap(static_cast<float>(m) * kRingStep - cam.target_angle)) / kRingStep);
            float       strength = 1.0f;

            if (cut && m != member && !(pan.active && m == pan.from)) {
                const float reach_x = 0.35f * other->height, reach_y = 0.6f * other->height;

                if (seen[m][2] <= target_depth || seen[m][2] <= 1.0f) {
                    continue; // (in front of the slot's member, or behind the eye)
                }
                if ((std::fabs(seen[m][0]) - reach_x) * cam.scale / seen[m][2] > 0.5f * w || (std::fabs(seen[m][1]) - reach_y) * cam.scale / seen[m][2] > 0.5f * h) {
                    continue; // (outside the well)
                }
            } else if (!cut) {
                if (seen[m][2] <= 1.0f) {
                    continue; // (behind the eye: the camera stands outside the ring, so none is)
                }
                // (how much it hides each member the camera looks at, by that one's share of the look: on the slot's member at rest;
                // the one left and the one come to, eased over, through a pan: no one judged anew on a press's frame)
                // coop-lobbycards4 (the README lobby clip, 12-03: Toan, locked in, see-through through his combo's last hits): a hit carries
                // him off his place on the ring, the camera after him, so it looked partly at his neighbours' places and he faded for
                // hiding them, though a lock takes everyone else off its card. One counts only by how much of it this card shows (as
                // `dark` below). DC_LOBBY_MODELS_MUTATE=hides_unshown (twin): whole, as before.
                static const bool unshown = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "hides_unshown");
                for (int j = 0; j < kMembers; j++) {
                    if (j != m && looked[j] > 0.0f && seen[j][2] > 1.0f) {
                        const float shown = unshown || j == member ? 1.0f : (1.0f - well.eased) * (1.0f - Find(j)->eased);

                        strength -= shown * looked[j] / looked_sum * Hides(seen[m], half[m], seen[j], half[j], Find(j)->height, cam.scale);
                    }
                }
                strength = std::max(strength, 0.0f);
            }
            drawn[count++] = {m, seen[m][2], m == member && !pan.active ? 1.0f : weight, strength};
        }
        std::sort(drawn, drawn + count, [](const Drawn &a, const Drawn &b) { return a.depth > b.depth; });

        float faint_shade, faint_fade, faint_dark;

        Faint(faint_shade, faint_fade, faint_dark);
        char  list[64] = "";
        int   used = 0;
        float strengths[kMembers] = {}; // (each one's share of the slot's alpha as drawn: the trace's)

        for (int i = 0; i < count; i++) {
            const int     m = drawn[i].m;
            Well         &body = *Find(m);
            const float   k = drawn[i].weight;
            sceVu0FMATRIX place, seen_from;
            float         own_eye[3];
            StepOnce(body, m, w, h, title_scale);
            const bool    weapon = (g_ring.weapons & (1u << m)) == 0;

            g_ring.weapons |= 1u << m;
            RingMatrix(m, place);
            Mul(seen_from, view, place);
            FromRing(m, eye, own_eye);
            ViewSet(seen_from, own_eye, slot, m);
            // (Jep 11-21: nobody behind a locked-in card, silhouettes or not: each other member eased out with the lock's camera
            // move, back in with the unlock's. DC_LOBBY_MODELS_MUTATE=locked_others, the twin: they stay)
            static const bool kept = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "locked_others");
            // coop-lobbytaken (Jep, the v0.3 lobby clip 11-28: player 1 locked Toan in, and Toan, run and swung by him, still stood in
            // player 2's card behind Ungaga): a member locked in is its player's, out of every other card's ring, eased out with its own
            // lock's camera move (its well.eased), back in with its unlock; on its own card as before. DC_LOBBY_MODELS_MUTATE=taken_others
            // (the twin): it stays.
            static const bool taken_kept = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "taken_others");
            const float   dark = (body.silhouette ? faint_dark + (1.0f - faint_dark) * k : 1.0f) * (kept || m == member ? 1.0f : 1.0f - well.eased) *
                               (taken_kept || m == member ? 1.0f : 1.0f - body.eased);

            const float strong = (faint_fade + (1.0f - faint_fade) * k) * dark * drawn[i].strength;

            if (strong <= 0.0f) {
                continue; // (a silhouette behind, or one covering the slot's member, left out)
            }
            strengths[m] = strong;
            DrawBody(body, m, seen_from, own_eye, rect, cam.scale, (int) ((float) alpha * strong),
                     well.shade * (faint_shade + (1.0f - faint_shade) * k), weapon, m == member);
            if (m == member) {
                BoneTrace(body, m, g_ring.frame);
            }
            used += std::snprintf(list + used, sizeof list - used, "%s%d", used > 0 ? "," : "", m);
            g_ring.frame_models++;
        }

        // DC_LOBBY_CAROUSEL_TRACE=1 (tests): the slot's camera each frame: its member, the ring angle its target stands at
        // (a member's place: m x 60), the eye's angle, distance out and height, the lens, the members drawn far to near.
        // (strengths: each member's share as drawn, 0 left out, and '+' where its reach comes into the card)
        if (static const bool trace = TestEnvOn("DC_LOBBY_CAROUSEL_TRACE"); trace) {
            char shown[96] = "";
            // (its highest frame over its centre, on the card: 1 its edge up, +-1 its sides)
            const float crown[3] = {well.centre[0], well.top, well.centre[2]};
            float       on_ring[3], at_eye[3];

            ToRing(member, crown, on_ring);
            for (int r = 0; r < 3; r++) {
                at_eye[r] = view[0][r] * on_ring[0] + view[1][r] * on_ring[1] + view[2][r] * on_ring[2] + view[3][r];
            }
            const float to_card = cam.scale / std::max(at_eye[2], 1.0f);
            for (int m = 0, at = 0; m < kMembers; m++) {
                at += std::snprintf(shown + at, sizeof shown - at, "%s%.2f%s", m > 0 ? "," : "", strengths[m], inside[m] ? "+" : "");
            }
            std::fprintf(stderr, "lobby-carousel: slot %d frame %ld member %d pan %d/%d target at %.2f eye at %.2f out %.2f y %.2f lens %.1f drawn %s flourish %d eye (%.3f %.3f %.3f) target (%.3f %.3f %.3f) roll %.3f strengths %s top %.2f side %.2f\n", slot + 1,
                         g_ring.frame, member, pan.active ? pan.tick : 0, PanTicks(), Wrap(cam.target_angle) * 57.29578f, Wrap(cam.eye_angle) * 57.29578f,
                         cam.eye_out, cam.eye_y, cam.scale, list, pan.flourish, eye[0], eye[1], eye[2], target[0], target[1], target[2], cam.roll, shown,
                         -at_eye[1] * to_card / (0.5f * h), at_eye[0] * to_card / (0.5f * w));
        }
    }

    gfx::SetCameraKey(0); // (coop-pt6roulette: the card's camera keys end with its draw)
    MGPortSetViewMatrixNoCut(const_cast<RenderInfo &>(saved_info).view, const_cast<RenderInfo &>(saved_info).view_position);
    mgRenderInfo = saved_info;
    dc::render::MGPortCurrent() = saved_registers;
    if (slot >= 0) {
        g_ring.frame_us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count();
    }
}

// ---- The dev hook ------------------------------------------------------------------------------------------------------

namespace {

// The demo's wells: the lobby's own (coop-lobby: 84-wide columns, 68 x 150 wells), six across.
constexpr int kDemoW = 68, kDemoH = 150, kDemoPitch = 96, kDemoLeft = 46;

struct Demo {
    bool opened = false;
    int  tick = 0;
} g_lobby_models_demo;
COOP_LOCAL(g_lobby_models_demo, "this copy's lobby models (presentation)");

} // namespace

// DC_LOBBY_MODELS_SHEET=<member>:<dir> (dev looks: finding a pose, Jep 2026-10-31): one member's every motion, a page each,
// the same model drawn in six wells at 0, 20 ... 100% of it, 24 ticks a page in the log's order (<dir> is only logged).
bool SheetDraw(int fade) {
    static const char *spec = TestEnv("DC_LOBBY_MODELS_SHEET");
    COOP_LOCAL_FN(test) static int         member = -1, motion = -1, tick = 0;
    COOP_LOCAL_FN(test) static char        dir[400];

    if (spec == nullptr) {
        return false;
    }
    if (member < 0) {
        if (std::sscanf(spec, "%d:%399[^\n]", &member, dir) != 2 || member < 0 || member >= kMembers) {
            spec = nullptr;
            return false;
        }
        Open(&member, 1);
        std::fprintf(stderr, "lobby-models: sheet of member %d to %s\n", member, dir);
    }

    Well *well = Find(member);

    if (well == nullptr) {
        return true;
    }
    // A page: 24 ticks (the motion blended in), its frame taken on the 22nd (the frame before is whole).
    if (motion < 0 || ++tick >= 24) {
        tick = 0;
        do {
            motion++;
        } while (motion < 96 && !HasMotion(*well, motion));
        if (motion >= 96) {
            std::fprintf(stderr, "lobby-models: sheet done\n");
            spec = nullptr;
            return true;
        }
        const MOTION_INFO &info = well->body->motion_type.motion_info[motion];
        std::fprintf(stderr, "lobby-models: sheet motion %d: frames %d to %d\n", motion, info.start, info.end);
        // The frames: netplay's series (DC_COOP_TEST_SHOT_SERIES=<dir>:22:<to>:24, _MARK=1) counted from here, one a page on
        // its 22nd tick (a frame cannot be read back from inside the draw).
        if (COOP_LOCAL_FN(test) static bool marked = false; !marked) {
            marked = true;
            NetplayTestSeriesMark();
        }
    }
    for (int cell = 0; cell < 6; cell++) {
        g_hero[member].motion = motion;
        g_hero[member].at = (float) cell / 5.0f;
        g_hero[member].aims = nullptr; // (the motions as they are)
        g_hero[member].orb = 0.0f;
        well->followed = false; // each cell framed on its own pose at once
        Draw(member, (float) (kDemoLeft + kDemoPitch * cell), 40.0f, (float) kDemoW, (float) kDemoH, fade);
    }
    return true;
}

// coop-lobbycards3 (Jep 12-03, after the card sheets: "You can still see the multiplayer menu over Goro's portrait"): the title's
// Multi-player submenu drew its rows after the demo's wells (TitleMpDraw drew the demo first), so HOST and JOIN lay over the third
// well, Goro's, in every still and sheet; the real lobby (host, guest, in game) covers the menu with its own screen. Now a demo that
// drew says so and the submenu draws no rows under it, nor the title its hand (TitleMpCovered), as under the lobby.
// DC_LOBBY_MODELS_MUTATE=demo_under_rows (twin): the rows and the hand drawn over the wells, as before.
bool DemoDraw(int fade) {
    static const char *mode = TestEnv("DC_LOBBY_MODELS_DEMO");
    static const bool  under_rows = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "demo_under_rows");

    if (SheetDraw(fade)) {
        return !under_rows;
    }
    if (mode == nullptr || mode[0] == '0') {
        return false;
    }

    Demo &demo = g_lobby_models_demo;

    if (!demo.opened) {
        static const int members[kMembers] = {0, 1, 2, 3, 4, 5};

        demo.opened = true;
        demo.tick = 0;
        Open(members, kMembers);
        // =well: as the lobby on a fresh save, Goro on not yet reached (silhouettes).
        for (int member = 2; member < kMembers && std::strcmp(mode, "well") == 0; member++) {
            SetSilhouette(member, true);
        }
        // DC_LOBBY_MODELS_DIM=<shade> (dev looks): every member but Ruby (3) drawn at that brightness, as unselected cards.
        if (const char *shade = TestEnv("DC_LOBBY_MODELS_DIM"); shade != nullptr) {
            for (int member = 0; member < kMembers; member++) {
                SetShade(member, member == 3 ? 1.0f : static_cast<float>(std::atof(shade)));
            }
        }
        std::fprintf(stderr, "lobby-models: demo (%s) on the title menu\n", mode);
        NetplayTestSeriesMark(); // (dev looks: DC_COOP_TEST_SHOT_SERIES with _MARK=1 counts the demo's ticks from here)
    }

    // Each well in turn, six seconds each: locked, run round a circle with three swings, unlocked at 4.5 s.
    if (std::strcmp(mode, "idle") != 0 && std::strcmp(mode, "lobby") != 0) { // (lobby: idle too)
        const int member = (demo.tick / 360) % kMembers;
        const int t = demo.tick % 360;

        if (t == 0) {
            SetLocked(member, true);
        } else if (t == 270) {
            SetLocked(member, false);
        } else if (t > 30 && t < 270) {
            const float angle = (float) (t - 30) * 0.03f;
            // a string of four presses 12 ticks apart (the combo), then single swings
            const bool  swing = (t >= 120 && t < 168 && (t - 120) % 12 < 4) || (t >= 190 && t < 194) || (t >= 236 && t < 240);
            const bool  still = t >= 200 && t < 230; // a moment at rest: the run blends back to idle

            Drive(member, still || swing ? 0.0f : std::sin(angle), still || swing ? 0.0f : -std::cos(angle), swing);
        }
    }
    demo.tick++;

    // DC_LOBBY_MODELS_FACE_SCAN=<member> (dev looks: finding a wink on a face sheet): its face animation's first record held
    // and moved over the sheet's eye strips, 128x50 each (4 across from x 0, 7 down from y 34), one a page of 24 ticks.
    // DC_LOBBY_MODELS_FACE_EYES=<member>:<x>,<y>: held on that one strip (e228c05a's wink: 128,34).
    COOP_LOCAL_FN(test) static int eyes_member = -1, eyes_x = 0, eyes_y = 0;

    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        if (const char *eyes = TestEnv("DC_LOBBY_MODELS_FACE_EYES"); eyes != nullptr && std::sscanf(eyes, "%d:%d,%d", &eyes_member, &eyes_x, &eyes_y) != 3) {
            eyes_member = -1;
        }
    }
    if (static const int scan = TestEnvInt("DC_LOBBY_MODELS_FACE_SCAN", eyes_member); scan >= 0) {
        const int face = TestEnvInt("DC_LOBBY_MODELS_FACE", g_hero[scan].face);

        if (Well *well = Find(scan); well != nullptr && face >= 0) {
            if (CTexAnimeData *record = well->body->tex_anime.first[face]; record != nullptr) {
                const int page = std::min(demo.tick / 24, 27);

                record->duration = -1;
                record->next = nullptr;
                record->source_x = (short) (eyes_member >= 0 ? eyes_x : 128 * (page % 4));
                record->source_y = (short) (eyes_member >= 0 ? eyes_y : 34 + 50 * (page / 4));
                well->body->tex_anime.current[face] = record;
                if (demo.tick % 24 == 0) {
                    std::fprintf(stderr, "lobby-models: face scan page %d: eyes from (%d %d)\n", page, record->source_x, record->source_y);
                }
            }
        }
    }

    // DC_LOBBY_MODELS_DEMO=lobby: the wells exactly where coop-lobby's cards put them (columns 88 apart from 60, each
    // well 8 in and 30 down a board at 136 in the 480-row frame), lit as the lobby lights them, for a look inside its frame.
    static const bool lobby = std::strcmp(mode, "lobby") == 0;
    const int         left = lobby ? 68 : kDemoLeft, pitch = lobby ? 88 : kDemoPitch, top = lobby ? 150 : 40;

    if (lobby) {
        coop::lobby::DemoWellsDrawn(); // (coop-lobbycards3 test hook DC_LOBBY_TEST_WELLS: the rows drawn after them, against them)
    }

    for (int member = 0; member < kMembers; member++) {
        // DC_LOBBY_MODELS_DEMO=well (and lobby): the lobby's lit well behind each (coop-lobby's gradient), drawn first.
        if (static const bool well = std::strcmp(mode, "well") == 0 || lobby; well) {
            spRGBA top_colour = {58, 70, 96, (unsigned char) std::clamp(fade, 0, 128)};
            spRGBA bottom_colour = {14, 17, 28, (unsigned char) std::clamp(fade, 0, 128)};

            set2DSpriteC4(Vif1Packet, CRect_i_(left + pitch * member, top + (SCREEN_HEIGHT - 448) / 2, kDemoW, kDemoH), &top_colour, &top_colour,
                          &bottom_colour, &bottom_colour);
        }
        Draw(member, (float) (left + pitch * member), (float) top, (float) kDemoW, (float) kDemoH, fade);
    }
    return !under_rows;
}

void DemoClose() {
    if (g_lobby_models_demo.opened) {
        g_lobby_models_demo.opened = false;
        Close();
