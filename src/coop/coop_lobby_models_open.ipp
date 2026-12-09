// coop_lobby_models.cpp's part: opening and drawing a well. Included by coop_lobby_models.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

float Det3(const sceVu0FMATRIX m) {
    return m[0][0] * (m[1][1] * m[2][2] - m[2][1] * m[1][2]) - m[1][0] * (m[0][1] * m[2][2] - m[2][1] * m[0][2]) +
           m[2][0] * (m[0][1] * m[1][2] - m[1][1] * m[0][2]);
}

// World to eye, the game's way round (eye x right, y down the screen, z into it; column-major [column][row]), from eye
// looking at target. side: the handedness of the view the title draws from, so faces cull as they do there.
void LookAt(sceVu0FMATRIX view, const float *eye, const float *target, float side, float roll) {
    float f[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    float length = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);

    for (float &v : f) {
        v /= length;
    }

    // Down the screen: world down, less its part along f.
    float d[3] = {0.0f, -1.0f, 0.0f};
    float along = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];

    for (int i = 0; i < 3; i++) {
        d[i] -= along * f[i];
    }
    length = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (float &v : d) {
        v /= length;
    }

    float       r[3] = {side * (d[1] * f[2] - d[2] * f[1]), side * (d[2] * f[0] - d[0] * f[2]), side * (d[0] * f[1] - d[1] * f[0])};
    const float c = std::cos(roll);
    const float n = std::sin(roll);

    // The tilt: right and down turned about the line of sight.
    for (int i = 0; i < 3; i++) {
        const float right = r[i];
        const float down = d[i];

        r[i] = c * right + n * down;
        d[i] = c * down - n * right;
    }
    const float *axes[3] = {r, d, f};

    std::memset(view, 0, sizeof(sceVu0FMATRIX));
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            view[col][row] = axes[row][col];
        }
        view[3][row] = -(axes[row][0] * eye[0] + axes[row][1] * eye[1] + axes[row][2] * eye[2]);
    }
    view[3][3] = 1.0f;
}

} // namespace

namespace {

// The hero shot's orb (Ruby's box art): the title's own soft particle ("p01"), added onto the frame between the hands, a
// little brighter in its middle, faded with the lock as the pose is.
void DrawOrb(const Well &well, const HeroShot &hero, const sceVu0FMATRIX view, const float *eye, const gfx::LogicalRect &rect, float scale, int alpha) {
    static const char *texture_name = TestEnvOr("DC_LOBBY_MODELS_ORB_TEXTURE", "p01");
    const float        weight = 1.0f - well.eased;
    CFrame            *right = hero.orb > 0.0f ? well.body->frame->SearchFrame((char *) "r_hand") : nullptr;
    CFrame            *left = hero.orb > 0.0f ? well.body->frame->SearchFrame((char *) "l_hand") : nullptr;
    CTexture          *texture = TexManager.GetTexture((char *) texture_name, -1);

    if (right == nullptr || left == nullptr || texture == nullptr || weight <= 0.0f) {
        return;
    }

    sceVu0FMATRIX a, b;

    right->GetLWMatrix(a);
    left->GetLWMatrix(b);
    // (the hand frames sit at the wrists: the ball is a little on toward the fingers, ahead of her)
    const float at[3] = {0.5f * (a[3][0] + b[3][0]), 0.5f * (a[3][1] + b[3][1]), 0.5f * (a[3][2] + b[3][2]) + 0.4f};
    float       seen[3];

    for (int r = 0; r < 3; r++) {
        seen[r] = view[0][r] * at[0] + view[1][r] * at[1] + view[2][r] * at[2] + view[3][r];
    }
    if (seen[2] <= 1.0f) {
        return;
    }
    (void) eye;
    const float x = rect.x + rect.w * 0.5f + scale * seen[0] / seen[2];
    const float y = rect.y + rect.h * 0.5f + scale * seen[1] / seen[2];
    const float r = scale * hero.orb / seen[2];
    sceGsAlpha  add = {};

    add.A = 0; // source colour
    add.B = 2; // less nothing
    add.C = 0; // by the source's alpha
    add.D = 1; // onto what is there
    MGSetGsALPHA(&add);
    const CRect_i_ texel(0, 0, texture->width, texture->height);
    const int      a8 = (int) (std::clamp(alpha, 0, 0x80) * weight);

    for (int ring = 0; ring < 2; ring++) {
        const float k = ring == 0 ? 1.6f : 0.8f;

        set2DSprite(Vif1Packet, texture, CRect_i_((int) (x - r * k), (int) (y - r * k), (int) (2.0f * r * k), (int) (2.0f * r * k)), texel, 255, 248, 236,
                    (unsigned char) a8);
    }
}

} // namespace

namespace {
// Open's first part: the old models closed, the dev looks read, the members queued (LoadNext loads them, one a call).
void OpenBegin(const int members[], int count, const int weapon_items[]) {
    const auto opened = std::chrono::steady_clock::now();
    Close();
    coop::FacesPrepare(); // (the face sheets read with the models' loads, once: a draw never waits on the disc)
    g_in_play = g_in_play_next; // (in play: the blocks of its own; the title's lobby: the title's)
    g_in_play_next = false;
    // coop-lobbycards2: each member's card, picked anew each open (none once the dev looks set theirs: those stay as they set them).
    if (!g_cards_picked || !DevLooks()) {
        g_cards_picked = true;
        PickCards();
    }

    // DC_LOBBY_MODELS_HERO=<member>:<stage>,<at>,<azimuth deg>,<rise>,<roll deg>[;...] (dev looks): another hero shot.
    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        for (const char *at = TestEnv("DC_LOBBY_MODELS_HERO"); at != nullptr && *at != 0;) {
            int   member = -1, stage = 0;
            float frac = 0.0f, azimuth = 0.0f, rise = 0.0f, roll = 0.0f;

            int motion = -1; // (an optional seventh: a motion by number)

            if (std::sscanf(at, "%d:%d,%f,%f,%f,%f,%d", &member, &stage, &frac, &azimuth, &rise, &roll, &motion) >= 6 && member >= 0 && member < kMembers) {
                g_hero[member] = {stage, frac, azimuth * 0.0174533f, rise, roll * 0.0174533f, motion};
                std::fprintf(stderr, "lobby-models: member %d hero shot: stage %d at %.2f, camera %.0f round, rise %.2f, roll %.0f\n", member, stage, frac,
                             azimuth, rise, roll);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_LOOP=<member>:<enter>,<loop>[;...] (dev looks): the moving shot, loop after enter (-1 none).
        for (const char *at = TestEnv("DC_LOBBY_MODELS_LOOP"); at != nullptr && *at != 0;) {
            int member = -1, enter = -1, loop = -1;

            if (std::sscanf(at, "%d:%d,%d", &member, &enter, &loop) == 3 && member >= 0 && member < kMembers && loop >= 0) {
                g_hero[member].loop = true;
                g_hero[member].enter = enter;
                g_hero[member].motion = loop;
                std::fprintf(stderr, "lobby-models: member %d moving shot: motion %d after %d\n", member, loop, enter);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_LENS=<member>:<scale>[;...] (dev looks): the hero shot's own lens (HeroShot::lens).
        for (const char *at = TestEnv("DC_LOBBY_MODELS_LENS"); at != nullptr && *at != 0;) {
            int   member = -1;
            float lens = 0.0f;

            if (std::sscanf(at, "%d:%f", &member, &lens) == 2 && member >= 0 && member < kMembers) {
                g_hero[member].lens = lens;
                std::fprintf(stderr, "lobby-models: member %d lens %.0f\n", member, lens);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_EYE=<member>:<frame>,<dx>,<dy>,<dz>,<lx>,<ly>,<lz>[;...] (dev looks): the camera placed outright
        // (HeroShot::eye_frame, eye_off, eye_look).
        COOP_LOCAL_FN(test) static char eye_frames[kMembers][32];

        for (const char *at = TestEnv("DC_LOBBY_MODELS_EYE"); at != nullptr && *at != 0;) {
            int   member = -1;
            char  frame[32];
            float v[6];

            if (std::sscanf(at, "%d:%31[^,],%f,%f,%f,%f,%f,%f", &member, frame, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 8 && member >= 0 &&
                member < kMembers) {
                std::strcpy(eye_frames[member], frame);
                g_hero[member].eye_frame = eye_frames[member];
                std::copy(v, v + 3, g_hero[member].eye_off);
                std::copy(v + 3, v + 6, g_hero[member].eye_look);
                std::fprintf(stderr, "lobby-models: member %d eye at %s + (%.2f %.2f %.2f) looking (%.3f %.3f %.3f)\n", member, frame, v[0], v[1], v[2], v[3],
                             v[4], v[5]);
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
        // DC_LOBBY_MODELS_MOVES=<member>=<file>,<configuration>[;...] (dev looks): a story scene's motions on the body.
        COOP_LOCAL_FN(test) static char moves[kMembers][128], moves_cfg[kMembers][64];

        for (const char *at = TestEnv("DC_LOBBY_MODELS_MOVES"); at != nullptr && *at != 0;) {
            int  member = -1;
            char file[128], cfg[64];

            if (std::sscanf(at, "%d=%127[^,;],%63[^;]", &member, file, cfg) == 3 && member >= 0 && member < kMembers) {
                std::strcpy(moves[member], file);
                std::strcpy(moves_cfg[member], cfg);
                g_hero[member].moves = moves[member];
                g_hero[member].moves_cfg = moves_cfg[member];
            }
            at = std::strchr(at, ';');
            at = at != nullptr ? at + 1 : nullptr;
        }
    }
    // (the cards as they open: the coop-lobbycards2 test reads each member's against Jep's picks)
    for (int m = 0; m < kMembers; m++) {
        const HeroShot &hero = g_hero[m];
        std::fprintf(stderr, "lobby-models: member %d card %c: motion %d at %.2f from %s (%s), show block %d\n", m, g_card[m] != 0 ? g_card[m] : '-', hero.motion,
                     hero.at, hero.pack != nullptr ? hero.pack : "its body", hero.show ? "shown whole" : "the body", ShowBlock(m));
    }

    if (g_lobby_models.pack == nullptr) {
        g_lobby_models.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
    }

    g_load_clock = LoadClock{};
    g_queue = Queue{};
    g_queue.opened = opened;
    g_queue.asked = count;
    for (int i = 0; i < count && i < kMembers; i++) {
        g_queue.members[g_queue.count] = members[i];
        g_queue.weapons[g_queue.count] = weapon_items != nullptr ? weapon_items[i] : -1;
        g_queue.weapon_asked[g_queue.count] = weapon_items != nullptr;
        g_queue.count++;
    }
}

void ShownPicturesSaid() {
    for (int m = 0; m < kMembers; m++) {
        const Well &well = g_lobby_models.wells[m];
        if (!well.loaded || !g_hero[m].show || !well.posed) {
            continue;
        }
        int there = 0;
        for (const auto &[slot, name] : g_shown_pictures[m]) {
            const CTexture &texture = TexManager.textures[slot];
            there += texture.block == g_shown_block[m] && name == texture.name ? 1 : 0;
        }
        std::fprintf(stderr, "lobby-models: member %d shown from block %d: %d of its %zu pictures there\n", m, g_shown_block[m], there, g_shown_pictures[m].size());
    }
}

// The queue's last load done: the textures counted and the open said (in play, the room it took).
void OpenSaid() {
    int used = 0;

    for (const CTexture &texture : TexManager.textures) {
        used += texture.name[0] != 0 ? 1 : 0;
        // (dev looks: the textures there are to draw with, by name and block)
        if (static const bool list_textures = TestEnvOn("DC_LOBBY_MODELS_TEXTURES"); list_textures && texture.name[0] != 0) {
            std::fprintf(stderr, "lobby-models: texture %s block %d\n", texture.name, texture.block);
        }
    }
    std::fprintf(stderr, "lobby-models: open %d of %d members (%s), texture slots %d of %d, staging %d of %d quadwords\n", g_lobby_models.open,
                 g_queue.asked, g_queue.list, used, kTextureCount, TexManager.buffer_used, TexManager.buffer_size);
    std::fprintf(stderr, "lobby-models: open took %.1f ms over %d frames (disc reads %.1f, packs %.1f; the longest frame's load %.1f)\n", MsSince(g_queue.opened),
                 g_queue.at_once ? 1 : g_queue.frames, g_load_clock.disk, g_load_clock.packs, g_queue.longest);
    ShownPicturesSaid(); // coop-lobbycards2
    if (g_in_play) {
        std::fprintf(stderr, "lobby-models: in play: %d models in blocks %s; texture slots free %d -> %d, staging free %d -> %d quadwords\n",
                     g_lobby_models.open, "142-147+166-171", g_queue.free_slots, FreeSlots(), g_queue.free_staging, TexManager.buffer_size - TexManager.buffer_used);
    }
}
} // namespace

int LoadNext() {
    if (g_queue.next >= g_queue.count) {
        return -1;
    }
    const auto t = std::chrono::steady_clock::now();
    const int  i = g_queue.next++;
    const int  chara = g_queue.members[i];
    int        shown = -1;

    if (chara < 0 || chara >= kMembers || g_lobby_models.wells[chara].loaded) {
        std::fprintf(stderr, "lobby-models: member %d left out (out of range or twice)\n", chara);
    } else if (Load(chara, g_queue.weapon_asked[i] ? &g_queue.weapons[i] : nullptr)) {
        g_lobby_models.open++;
        std::snprintf(g_queue.list + std::strlen(g_queue.list), sizeof g_queue.list - std::strlen(g_queue.list), "%s%d", g_lobby_models.open > 1 ? " " : "", chara);
        shown = chara;
    }
    g_queue.frames++;
    g_queue.longest = std::max(g_queue.longest, MsSince(t));
    if (g_queue.next == g_queue.count) {
        OpenSaid();
    }
    return shown;
}

bool Loading() {
    return g_queue.next < g_queue.count;
}

bool Open(const int members[], int count, const int weapon_items[]) {
    OpenBegin(members, count, weapon_items);
    g_queue.at_once = true;
    while (Loading()) {
        LoadNext();
    }
    return g_lobby_models.open > 0;
}

void Close() {
    int closed = 0;

    for (int chara = 0; chara < kMembers; chara++) {
        Well &well = g_lobby_models.wells[chara];

        if (!well.loaded) {
            continue;
        }
        // (DC_LOBBY_MUTATE=play_models_kept, a twin: in play the blocks left full at the close: their slots never come back)
        if (!(g_in_play && TestEnvIs("DC_LOBBY_MUTATE", "play_models_kept"))) {
            EmptyBlock(Block(chara));
        }
        if (g_hero[chara].show && well.posed) {
            EmptyBlock(ShowBlock(chara));
            std::memset(well.pose_model, 0, static_cast<size_t>(well.pose_arena.used) * 16);
        }
        // The renderer keeps a built model's record until its block loses its tag: zeroed, the records go at the next
        // frame's sweep; freed, the sweep would read released pages.
        std::memset(well.model, 0, static_cast<size_t>(well.arena.used) * 16);
        well = Well{well.body, well.weapon, well.tex_anime, well.model, well.arena, well.pose, well.pose_model, well.pose_anime, well.pose_arena};
        closed++;
    }

    // coop-foldaudio: the lobby's set lets go (each set has its own bank and port now: the partner's was never swapped out).
    if (g_lobby_models.voice_set >= 0) {
        SoundCoopReleaseVoice(g_lobby_models.voice_set);
    }
    g_lobby_models.voice_set = -1;

    if (closed > 0 || g_lobby_models.open > 0) {
        std::fprintf(stderr, "lobby-models: closed %d models\n", closed);
    }
    g_lobby_models.open = 0;
    g_queue = Queue{}; // (a queue still loading: dropped with the models)
    g_in_play = false;
    RingReset();
}

namespace {
int FreeSlots() {
    int used = 0;
    for (const CTexture &texture : TexManager.textures) {
        used += texture.name[0] != 0 ? 1 : 0;
    }
    return kTextureCount - used;
}

bool PlayBlock(int block) {
    return (block >= kPlayBlocks[0] && block <= kPlayBlocks[kMembers - 1]) || block == kPlayShowBlocks[0] || block == kPlayShowBlocks[1] ||
           (block >= kShowBlocks[0] && block <= kShowBlocks[kMembers - 1]); // (coop-lobbycards2: the members' own show blocks)
}
} // namespace

// What six models take, with a margin: measured in play 11-20, the six with their weapons and hero shots took 37 table slots in
// Norune (three bodies loaded) and 42 on Rockanoff's floor; their pixels stay in their own model memory (each load's own arena:
// the staging buffer is untouched, 0 of 0 free in that town before and after). And the slots the game keeps free for its own
// loads beside them (as a town's other bodies do: kTownBodySlotsKept).
// coop-lobbycarousel: and each model's face sheet beside it in its block (coop-faces: one picture a member, six bodies and the two
// scene models shown whole), 8 more.
constexpr int kPlaySlotsWanted = 56;
constexpr int kPlaySlotsKept = 24;

bool OpenInPlay(const int members[], int count, std::string &why) {
    const int  free_slots = FreeSlots();
    const int  free_staging = TexManager.buffer_size - TexManager.buffer_used;
    // (DC_LOBBY_TEST_PLAY_ROOM=0: as if there were no room, the fallback's test)
    const bool room = TestEnvInt("DC_LOBBY_TEST_PLAY_ROOM", 1) != 0;
    const bool forced = TestEnvIs("DC_LOBBY_TEST_PLAY_ROOM", "force"); // (a measurement's: no room check)
    if (!forced && (!room || free_slots < kPlaySlotsWanted + kPlaySlotsKept)) {
        char line[160];
        std::snprintf(line, sizeof line, "%d texture slots free (%d wanted)%s", free_slots, kPlaySlotsWanted + kPlaySlotsKept,
                      room ? "" : " (the test's: no room)");
        why = line;
        std::fprintf(stderr, "lobby-models: in play: no models here: %s\n", line);
        return false;
    }
    // (a state another copy sent can hold its in-game lobby's textures: none of this copy's)
    for (int block = kPlayBlocks[0]; block <= kShowBlocks[kMembers - 1]; block++) {
        if (!PlayBlock(block)) {
            continue; // (150-165: the floors' bodies' and items')
        }
        if (BlockTextures(block) > 0) {
            EmptyBlock(block);
        }
    }
    g_in_play_next = !TestEnvIs("DC_LOBBY_MUTATE", "play_models_title_blocks");
    // coop-lobbystall (Jep's v0.3 playtest 11-30, report 13: the lobby "stalls for a split second before opening"): the six models are
    // queued and loaded one a game frame from the lobby's step (LoadNext), the screen up at the press, each well its member's portrait
    // till its model is in. Loaded all in the press's frame, that frame held ~175 ms on his PC (each member 3-45 ms: its packs, their
    // textures made, and its disc reads), every time he opened it. DC_LOBBY_MUTATE=play_models_at_once (the twin): all in the press's
    // frame, as before.
    OpenBegin(members, count, nullptr);
    g_queue.free_slots = free_slots;
    g_queue.free_staging = free_staging;
    if (TestEnvIs("DC_LOBBY_MUTATE", "play_models_at_once") || !g_in_play) {
        g_queue.at_once = true;
        while (Loading()) {
            LoadNext();
        }
        if (!g_in_play) { // (the twin's title blocks: said as before)
            std::fprintf(stderr, "lobby-models: in play: %d models in blocks %s; texture slots free %d -> %d, staging free %d -> %d quadwords\n",
                         g_lobby_models.open, "0x3A-0x3F (the twin's: the title's)", free_slots, FreeSlots(), free_staging,
                         TexManager.buffer_size - TexManager.buffer_used);
        }
        if (g_lobby_models.open == 0) {
            why = "no model loaded";
            Close();
            return false;
        }
    }
    return true;
}

bool InPlay() {
    return g_lobby_models.open > 0 || Loading();
}

void DropStateGhosts() {
    if ((g_lobby_models.open > 0 || Loading()) && g_in_play) {
        return;
    }
    int        dropped = 0;
    const bool title_open = g_lobby_models.open > 0 || Loading(); // (the title's lobby: its own show blocks are its cards')
    for (int block = kPlayBlocks[0]; block <= kShowBlocks[kMembers - 1]; block++) {
        if (!PlayBlock(block) || (title_open && block >= kShowBlocks[0])) {
            continue; // (150-165: the floors' bodies' and items')
        }
        if (const int n = BlockTextures(block); n > 0) {
            dropped += n;
            EmptyBlock(block);
        }
    }
    if (dropped > 0) {
        std::fprintf(stderr, "lobby-models: %d textures of another copy's in-game lobby dropped after a state\n", dropped);
    }
}

void GameTexturesSaid(const char *when) {
    static const bool on = TestEnvOn("DC_LOBBY_TEST_GAME_TEXTURES");
    if (!on) {
        return;
    }
    // FNV-1a over each texture's name, registers, pixels and palette: every texture outside the in-game lobby's blocks, the item
    // model cache's (0x38-0x3D) and the Atla's (0x3E) apart
    const auto mix = [](std::uint64_t &h, const void *data, std::size_t size) {
        const auto *p = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; i++) {
            h = (h ^ p[i]) * 0x100000001b3ull;
        }
    };
    std::uint64_t all = 0xcbf29ce484222325ull, cache = all, atla = all;
    int           count = 0, blocks_seen = 0;
    bool          seen[kTextureBlockCount] = {};
    for (const CTexture &texture : TexManager.textures) {
        // (coop-lobbytex: "itempack" left out: the HUD's item cells, a page the game itself fills again with the quick slots' icons as a
        // menu closes (BtItemListCashFlag); G13's Norune row moved with it, with the lobby closed as well as open)
        if (texture.name[0] == 0 || PlayBlock(texture.block) || std::strcmp(texture.name, "itempack") == 0) {
            continue;
        }
        std::uint64_t h = 0xcbf29ce484222325ull;
        mix(h, texture.name, sizeof texture.name);
        mix(h, &texture.tex0, sizeof texture.tex0);
        mix(h, &texture.tex1, sizeof texture.tex1);
        const std::size_t pixels = static_cast<std::size_t>(texture.width) * texture.height * static_cast<std::size_t>(texture.bpp > 0 ? texture.bpp : 0) / 8;
        if (texture.image[0] != nullptr && pixels > 0 && pixels < (64u << 20)) {
            mix(h, texture.image[0], pixels);
        }
        // (all: without the palettes: a floor's own palettes cycle as it plays (Seda's floor, 11-21: its hash moved with no lobby open);
        // the item cache's and the Atla's with them: nothing there cycles)
        mix(all, &h, sizeof h);
        // (coop-lobbytex: the one that moved since the last read, by name: a test's red says which texture, not a hash alone)
        COOP_LOCAL_FN(log) static std::map<std::string, std::uint64_t> last;
        const std::string key = std::string(texture.name, strnlen(texture.name, sizeof texture.name)) + "@" + std::to_string(texture.block);
        if (const auto it = last.find(key); it != last.end() && it->second != h) {
            std::fprintf(stderr, "lobby-models: the game's texture %s (block %d, %dx%d) changed since the last read (%s)\n", texture.name, texture.block,
                         texture.width, texture.height, when);
        }
        last[key] = h;
        const std::size_t clut = texture.bpp == 4 ? 16 * 4 : texture.bpp == 8 ? 256 * 4 : 0;
        if (texture.clut != nullptr && clut > 0) {
            mix(h, texture.clut, clut);
        }
        if (texture.block >= 0x38 && texture.block <= 0x3D) {
            mix(cache, &h, sizeof h);
        }
        if (texture.block == 0x3E) {
            mix(atla, &h, sizeof h);
        }
        count++;
        if (texture.block >= 0 && texture.block < kTextureBlockCount && !seen[texture.block]) {
            seen[texture.block] = true;
            blocks_seen++;
        }
    }
    std::fprintf(stderr, "lobby-models: the game's textures %s: %d in %d blocks, hash %016llx; item cache %016llx, Atla %016llx; slots free %d, staging free %d\n",
                 when, count, blocks_seen, (unsigned long long) all, (unsigned long long) cache, (unsigned long long) atla, FreeSlots(),
                 TexManager.buffer_size - TexManager.buffer_used);
}

bool Loaded(int member) {
    return Find(member) != nullptr;
}

void SetLocked(int member, bool locked) {
    Well *well = Find(member);

    if (well == nullptr || well->locked == locked) {
        return;
    }

    well->locked = locked;
    BlendStart(*well); // (from the pose on screen: no cut, no fade)
    // (the camera's move from where it stands at the pace it moves: as far as it has to go at the lock's pace, a third of
    // a second at least when it must turn round)
    well->eased_from = well->eased;
    well->eased_pace = well->eased - well->eased_last;
    well->eased_at = 0;
    well->eased_len = std::max(well->eased_pace != 0.0f ? 20.0f : 1.0f, kEaseTicks * std::fabs((locked ? 1.0f : 0.0f) - well->eased));
    well->stick_x = well->stick_y = 0.0f;
    well->attack = well->attack_was = false;
    well->zoom_ticks = 0;
    if (!well->ever_posed) { // (never on screen: its shot from its first frame, no move to it)
        well->zoom = well->eased = well->eased_last = locked ? 1.0f : 0.0f;
        well->eased_len = 0.0f;
        well->zoom_ticks = -1;
    }
    if (locked) {
        well->ease_tick = -1;
    } else {
        well->attacking = false;
        well->ease_from = well->yaw;
        well->ease_tick = 0;
        well->ease_step = 0.0f;
    }
    std::fprintf(stderr, "lobby-models: member %d %s (heading %.2f)\n", member, locked ? "locked: whole body, driven" : "unlocked: easing back to idle", well->yaw);
}

void SetSilhouette(int member, bool silhouette) {
    Well *well = Find(member);

    if (well == nullptr || well->silhouette == silhouette) {
        return;
    }
    well->silhouette = silhouette;
    std::fprintf(stderr, "lobby-models: member %d %s\n", member, silhouette ? "a silhouette (not yet in the story)" : "shown in colour");
}

void SetShade(int member, float shade) {
    Well *well = Find(member);

    shade = std::clamp(shade, 0.0f, 1.0f);
    if (well == nullptr || well->shade == shade) {
        return;
    }
    well->shade = shade;
}

void Drive(int member, float stick_x, float stick_y, bool attack) {
    Well *well = Find(member);

    if (well == nullptr || !well->locked) {
        return;
    }
    well->stick_x = std::clamp(stick_x, -1.0f, 1.0f);
    well->stick_y = std::clamp(stick_y, -1.0f, 1.0f);
    well->attack = attack;
}

namespace {

// One member's own camera this frame, in its own space (it stands at the origin, its face +z): the upper-body hero shot
// and the locked whole-body shot, eased by the lock (well.zoom). rest: the hero shot itself (s = 0), nothing of the well
// changed (the carousel places the member on its ring by it).
struct Shot {
    float eye[3] = {};
    float target[3] = {};
    float scale = 0.0f; // the projection (the hero's lens eased to the title's)
    float roll = 0.0f;
    float distance = 0.0f;
};

Shot ShotOf(Well &well, int member, float w, float h, float title_scale, bool step, bool rest = false) {
    // The two shots, eased: the upper body (head and chest fill the well; Jep, 2026-10-31: not dead on but about 45 degrees round,
    // the eye a little below looking up) and the whole body from the front with room for a swing, the eye a little above. The
    // distance that fits each in the well's height and width.
    const float s = rest ? 0.0f : well.eased;
    const float tall = well.height;
    const float lens = g_hero[member].lens;
    const float scale = lens > 0.0f ? lens + (title_scale - lens) * s : title_scale;
    // The hero shot frames the pose as it is held (a swing leans, lunges and reaches): its frames' extent, crown down to
    // about the knees, centred on it. The locked shot: crown to feet about the model's place, room for a swing.
    // (the card is tall and narrow: the pose fills its height, and a reaching arm or weapon may run off its sides)
    // DC_LOBBY_MODELS_BUST=1 (Jep, 2026-11-01, a step at a time: a zoomed bust shot): head and shoulders fill the card.
    static const bool bust = TestEnvOn("DC_LOBBY_MODELS_BUST");
    float hero_half = bust ? 0.17f * tall : std::max(1.15f * well.reach_up + 0.04f * tall, well.top - well.centre[1] + 0.06f * tall);
    float hero_wide = bust ? 0.0f : 0.80f * well.reach_side + 0.04f * tall;
    float hero_y = bust ? well.top + 0.07f * tall - hero_half : well.centre[1]; // (hair stands above the highest frame)
    float centre_x = well.centre[0], centre_z = well.centre[2];
    // The hero's own shot (HeroShot::shot_frame): centred on that frame of the model the hero shot shows.
    if (const HeroShot &shot = g_hero[member]; shot.shot_frame != nullptr) {
        CCharacter *shown = shot.show && well.posed ? well.pose : well.body;

        if (CFrame *frame = shown->frame->SearchFrame(const_cast<char *>(shot.shot_frame)); frame != nullptr) {
            sceVu0FMATRIX world;

            frame->GetLWMatrix(world);
            hero_half = shot.shot_half * tall;
            hero_wide = 0.0f;
            hero_y = world[3][1] + shot.shot_up * tall;
            // (across the ground eased over to the body's own place as the lock's camera moves out: the shown model stands
            // still, the body runs)
            centre_x = world[3][0] + (well.centre[0] - world[3][0]) * s;
            centre_z = world[3][2] + (well.centre[2] - world[3][2]) * s;
        }
    }
    // DC_LOBBY_MODELS_SHOT=<member>:<frame>,<half>,<up>[;...] (dev looks, Jep 2026-11-01's two card pictures: waist up, whole
    // body): the shot centred on that frame, <up> x the height above it, <half> x the height from the centre to the card's top.
    // (a scene model's helper frames pull the frames' mean off the body)
    for (const char *at = TestEnv("DC_LOBBY_MODELS_SHOT"); at != nullptr && *at != 0;) {
        int   shot_member = -1;
        char  name[32] = "";
        float shot_half = 0.0f, up = 0.0f;

        if (std::sscanf(at, "%d:%31[^,],%f,%f", &shot_member, name, &shot_half, &up) == 4 && shot_member == member) {
            if (CFrame *frame = well.body->frame->SearchFrame(name); frame != nullptr) {
                sceVu0FMATRIX world;

                frame->GetLWMatrix(world);
                hero_half = shot_half * tall;
                hero_wide = 0.0f;
                hero_y = world[3][1] + up * tall;
                centre_x = world[3][0];
                centre_z = world[3][2];
            }
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
    const float half = hero_half + (0.56f * tall - hero_half) * s; // (locked: crown to feet, room for a swing)
    const float wide = hero_wide + (0.30f * tall - hero_wide) * s;
    const float distance = std::max(scale * half / (0.5f * h), scale * wide / (0.5f * w));
    // Across the ground the camera follows the pose, eased (a swing's lunge carries the body forward, idle or locked).
    if (!well.followed) {
        well.followed = true;
        well.follow[0] = centre_x;
        well.follow[1] = centre_z;
    }
    // coop-lobbycards4 (the README lobby clips: Toan's last combo hit leapt out of the top of his card): locked, the camera goes up with a
    // body that leaves the ground (its centre over where it stands; Toan's leaps 0.65 of his height, Goro's hits as high) and never lags
    // far behind it across the ground, so the body stays in its card. DC_LOBBY_MODELS_MUTATE=leap_unfollowed (twin): as before.
    static const bool unfollowed = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "leap_unfollowed");
    const float       lift = unfollowed ? 0.0f : std::max(0.0f, well.centre[1] - well.stand - 0.03f * tall) * s;
    if (step && !rest) {
        well.follow[0] += (centre_x - well.follow[0]) * 0.15f;
        well.follow[1] += (centre_z - well.follow[1]) * 0.15f;
        if (!unfollowed) {
            const float lag = (0.08f + (1.0f - s)) * tall;

            well.follow[0] = std::clamp(well.follow[0], centre_x - lag, centre_x + lag);
            well.follow[1] = std::clamp(well.follow[1], centre_z - lag, centre_z + lag);
        }
    }
    Shot            out;
    float          *target = out.target;
    float          *eye = out.eye;
    const HeroShot &hero = g_hero[member];
    const float     azimuth = hero.azimuth * (1.0f - s);
    const float     rise = hero.rise * (1.0f - s) + 0.06f * s;

    target[0] = well.follow[0];
    target[1] = hero_y + (0.52f * tall - hero_y) * s + lift;
    target[2] = well.follow[1];
    eye[0] = target[0] + distance * std::sin(azimuth);
    eye[1] = target[1] + rise * distance;
    eye[2] = target[2] + distance * std::cos(azimuth);

    // The camera placed outright (HeroShot::eye_frame), eased over to the one above with the lock. Logged once a member.
    // DC_LOBBY_MODELS_MUTATE=eye_unplaced (l-lobby -Case slots' twin): the camera from azimuth and rise, as before.
    static const bool eye_unplaced = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "eye_unplaced");
    // (on the model the hero shot shows: a scene model shown whole stands where its hip meets the body's)
    CCharacter *framed = hero.show && well.posed ? well.pose : well.body;
    if (CFrame *frame = hero.eye_frame != nullptr && !eye_unplaced ? framed->frame->SearchFrame(const_cast<char *>(hero.eye_frame)) : nullptr; frame != nullptr) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        if (COOP_LOCAL_FN(log) static unsigned placed_said = 0; (placed_said & (1u << member)) == 0) {
            placed_said |= 1u << member;
            std::fprintf(stderr, "lobby-models: member %d eye placed from %s (%.2f %.2f %.2f), looking (%.2f %.2f %.2f)\n", member, hero.eye_frame, hero.eye_off[0],
                         hero.eye_off[1], hero.eye_off[2], hero.eye_look[0], hero.eye_look[1], hero.eye_look[2]);
        }
        for (int i = 0; i < 3; i++) {
            const float placed = world[3][i] + hero.eye_off[i];

            eye[i] = placed + (eye[i] - placed) * s;
            target[i] = placed + hero.eye_look[i] * 10.0f + (target[i] - placed - hero.eye_look[i] * 10.0f) * s;
        }
    }

    if (!rest) {
        well.azimuth = azimuth;
        if (static const bool trace = TestEnvOn("DC_LOBBY_MODELS_TRACE"); trace && member == 3 && s > 0.0f && s < 1.0f) {
            std::fprintf(stderr, "lobby-models: trace s %.2f target (%.1f %.1f %.1f) eye (%.1f %.1f %.1f) dist %.1f half %.1f centre (%.1f %.1f %.1f)\n", s,
                         target[0], target[1], target[2], eye[0], eye[1], eye[2], distance, half, well.centre[0], well.centre[1], well.centre[2]);
        }
    }
    out.scale = scale;
    out.roll = hero.roll * (1.0f - s);
    out.distance = distance;
    return out;
}

// The well's own viewport, scissor, depth (cleared) and projection, for the rect; the caller puts the renderer's settings
// back (saved_info, saved_registers).
void OpenWell(const gfx::LogicalRect &rect, float scale) {
    dc::render::MGPortRestoreRegisters(); // depth tested and written: the title's 2D turned the test off
    dc::render::MGPortCurrent().window = rect;
    const uint8_t black[4] = {0, 0, 0, 0};
    gfx::Clear(false, black, true, 0.0f, &rect); // the backdrop's depth out of the well
    mgRenderInfo.offset[0] = 2048.0f - dc::render::kScreenWidth * 0.5f + rect.x + rect.w * 0.5f;
    mgRenderInfo.offset[1] = 2048.0f - dc::render::kScreenHeight * 0.5f + rect.y + rect.h * 0.5f;
    mgRenderInfo.projection = mgRenderInfo.scale[0] = mgRenderInfo.scale[1] = scale; // (the hero's lens; back with saved_info)
}

// The model's face (coop-faces, Jep 11-21: the lobby's models blink too): its own member's face kit stepped, built in the model's
// own block (the lobby's, title or in play: a game body of the same member keeps its own), once a frame (first: the frame's
// first draw of it; a member in three wells blinks at its pace, not three times it). A silhouette is all black: none.
// DC_LOBBY_MODELS_MUTATE=faces_off (the twin): still faces, as before.
// coop-lobbycards2: a card whose shown scene model holds the member's weapon (Card::scene_weapon: Osmond's C and F, his gun as their
// stills drew it), the weapon on that model's "weapon" frame while it is on screen, then back on the body's hand.
void DrawModel(Well &well, int part, CCharacter *model, int member);
void DrawSceneWeapon(Well &well, int member, bool step) {
    CFrame *hand = g_scene_weapon[member] && well.weapon_loaded ? well.pose->frame->SearchFrame((char *) "weapon") : nullptr;
    if (hand == nullptr) {
        return;
    }
    well.weapon->frame->SetReference(hand);
    if (step) {
        well.weapon->Step();
    }
    TexManager.ReloadTexture(Vif1Packet, Block(member)); // (the weapon's pictures are in the body's block)
    DrawModel(well, 2, well.weapon, member);
    well.weapon->frame->SetReference(well.body->frame->SearchFrame((char *) "weapon"));
}

void LobbyFace(const Well &well, CCharacter *model, int block, bool first) {
    static const bool off = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "faces_off");

    if (first && !off && !well.silhouette) {
        const auto t = std::chrono::steady_clock::now();
        coop::FacesDraw(model, block, -1, block == ShowBlock(Chara(well)) ? "a lobby scene model" : "a lobby model");
        if (const double ms = MsSince(t); ms > 5.0) {
            std::fprintf(stderr, "lobby-models: member %d's face drawn in %.1f ms\n", Chara(well), ms);
        }
    }
}

// coop-v03pt2-lobby (Jep's v0.3 playtest 2, 11-30, report 1: "rubys body is invisible for P2"): a skinned frame's mesh is bent in its
// model's step, which flags the frame remake_pending; CFrameVu1::DrawVu1 then draws it whatever its bound says (its bound is the
// rest pose's, not the bent mesh's) and clears the flag. A model drawn again before its next step (the same member on a second
// card, or standing behind another card's member on the ring) had its skinned frames culled by that rest bound: Ruby's card is
// her story scene's model (e228c05a), whose skinned body's rest bound lies off the shot, so on every card after the first her body
// was culled and only her rigid parts (head piece, sleeves, bangles) drew, the ring behind showing through. Class: a model stepped
// once and drawn more than once a frame. Each model's draw now takes its frames' flags as its last step left them.
// DC_LOBBY_MODELS_MUTATE=redraw_culled (twin): a later draw as the game leaves it, as before.
// DC_LOBBY_MODELS_SKIN_TRACE=1 (tests): each slot's draw of its member, its skinned frames drawn ("lobby-models: slot S member M
// <model> skinned frames drawn D of K").
void CollectRemake(CFrame *frame, std::vector<std::pair<CFrame *, int>> &out) {
    if (frame == nullptr) {
        return;
    }
    if (frame->attr.remake_pending != 0) {
        out.emplace_back(frame, frame->attr.remake_pending);
    }
    for (CFrame *child = frame->child; child != nullptr; child = child->brother) {
        CollectRemake(child, out);
    }
}

int g_skin_slot = -1; // (the slot whose card Draw is drawing, for the trace; -1 none)
COOP_LOCAL(g_skin_slot, "this copy's lobby models (presentation)");

void DrawModel(Well &well, int which, CCharacter *model, int member) {
    static const bool kept_culled = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "redraw_culled");
    static const bool trace = TestEnvOn("DC_LOBBY_MODELS_SKIN_TRACE");
    std::vector<std::pair<CFrame *, int>> now;
    auto &last = well.remake[which];

    CollectRemake(model->frame, now);
    if (!now.empty()) {
        last = now; // (stepped since its last draw: these are this step's)
    } else if (!kept_culled) {
        for (auto &[frame, pending] : last) {
            frame->attr.remake_pending = pending;
        }
    }
    std::vector<char> forced;
    if (trace) {
        for (auto &entry : last) {
            forced.push_back(entry.first->attr.remake_pending != 0 ? 1 : 0); // (flagged: drawn whatever its bound says)
        }
    }
    model->Draw();
    if (trace && g_skin_slot >= 0 && !last.empty()) {
        // A frame not flagged is drawn only where its bound passes DrawVu1's cull: that test again here, by its world matrix as the
        // draw left it (its corners through the view, over the depth, against the target's half extent).
        const dc::render::Draw3DExtent extent = dc::render::Draw3DVisibleExtent();
        const float                    inv_scale = 1.0f / mgRenderInfo.scale[0];
        int                            drawn = 0;

        for (size_t i = 0; i < last.size(); i++) {
            const CFrame *frame = last[i].first;
            float         hi[3] = {-1e30f, -1e30f, -1e30f}, lo[3] = {1e30f, 1e30f, 1e30f};

            for (int c = 0; c < 8; c++) {
                float w[4], s[4];
                for (int j = 0; j < 4; j++) {
                    w[j] = frame->corner[c][0] * frame->world[0][j] + frame->corner[c][1] * frame->world[1][j] + frame->corner[c][2] * frame->world[2][j] +
                           frame->world[3][j];
                }
                for (int j = 0; j < 4; j++) {
                    s[j] = w[0] * mgRenderInfo.view_scaled[0][j] + w[1] * mgRenderInfo.view_scaled[1][j] + w[2] * mgRenderInfo.view_scaled[2][j] +
                           mgRenderInfo.view_scaled[3][j];
                }
                const float inv_depth = 1.0f / std::max(1e-6f, std::fabs(s[2]));
                const float p[3] = {s[0] * inv_depth, s[1] * inv_depth, s[2]};
                for (int j = 0; j < 3; j++) {
                    hi[j] = std::max(hi[j], p[j]);
                    lo[j] = std::min(lo[j], p[j]);
                }
            }
            const float half_w = extent.half_width * inv_scale, half_h = extent.half_height * inv_scale;
            const bool  in_view = lo[0] <= half_w && hi[0] >= -half_w && lo[1] <= half_h && hi[1] >= -half_h && hi[2] >= mgRenderInfo.near[2];

            drawn += forced[i] != 0 || in_view ? 1 : 0;
        }
        std::fprintf(stderr, "lobby-models: slot %d member %d %s skinned frames drawn %d of %zu\n", g_skin_slot + 1, member,
                     which == 0 ? "body" : which == 1 ? "scene model" : "weapon", drawn, last.size());
    }
}

// One member's model (the shown scene model, the body, its weapon, its orb) with the view already set: its lights at
// shade (0 black .. 1 full; a silhouette black), faded by alpha (0 .. 0x80). step_weapon: the weapon follows the hand the
// body's Step posed this frame.
void DrawBody(Well &well, int member, const sceVu0FMATRIX view, const float *eye, const gfx::LogicalRect &rect, float scale, int alpha, float shade,
              bool step_weapon, bool orb) {
    const float   s = well.eased;
    sceVu0FVECTOR light0 = {2.4578f, 9.9294f, -2.8074f, 0.0f}; // the title's own directions
    sceVu0FVECTOR light1 = {4.6086f, -10.4028f, -0.8286f, 0.0f};
    sceVu0FVECTOR light2 = {0.0f, 0.0f, -10.0f, 0.0f};
    sceVu0FMATRIX light;
    sceVu0FMATRIX colour = {
        {120.0f, 116.0f, 108.0f, 0.0f},
        {40.0f,  44.0f,  56.0f,  0.0f},
        {48.0f,  48.0f,  48.0f,  0.0f},
        {0.0f,   0.0f,   0.0f,   0.0f},
    };
    sceVu0FVECTOR ambient = {48.0f, 48.0f, 48.0f, (float) std::clamp(alpha, 0, 0x80)};

    // A silhouette: no light at all, so the body and its weapon draw black at the well's fade.
    if (well.silhouette) {
        std::memset(colour, 0, sizeof colour);
        ambient[0] = ambient[1] = ambient[2] = 0.0f;
    }
    // Darkened (an unselected card): every light scaled down, the fade (ambient's alpha) kept.
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            colour[c][r] *= shade;
        }
        ambient[c] *= shade;
    }

    sceVu0Normalize(light0, light0);
    sceVu0Normalize(light1, light1);
    sceVu0Normalize(light2, light2);
    sceVu0NormalLightMatrix(light, light0, light1, light2);
    MGSetPLight(light, colour);
    MGSetAmbient(ambient);

    // Shown whole (HeroShot::show): the scene model and the body crossed over the lock's camera move and back over the
    // unlock's, each whole across the middle of it (two half-faded models read as an empty well).
    const HeroShot &hero = g_hero[member];
    const bool      shows = hero.show && well.posed;
    const float     fade = ambient[3];

    // One model on screen (coop-lobbycarousel's lock-in): the scene model while it holds the card, else the body, whole.
    if (!LockCut(well)) {
        if (well.scene) {
            TexManager.ReloadTexture(Vif1Packet, ShowBlock(member));
            well.pose->TextureAnime(ShowBlock(member));
            LobbyFace(well, well.pose, ShowBlock(member), step_weapon);
            DrawModel(well, 1, well.pose, member);
            DrawSceneWeapon(well, member, step_weapon);
        } else {
            TexManager.ReloadTexture(Vif1Packet, Block(member));
            well.body->TextureAnime(Block(member));
            LobbyFace(well, well.body, Block(member), step_weapon);
            if (well.posed && hero.face >= 0 && s < 0.5f && !shows) {
                well.pose->TextureAnime(Block(member)); // the scene's face (a wink) while the hero shot shows
            }
            DrawModel(well, 0, well.body, member);
            if (well.weapon_loaded) {
                if (step_weapon) {
                    well.weapon->Step(); // follows the hand the body's Step posed
                }
                DrawModel(well, 2, well.weapon, member);
            }
        }
        if (orb) {
            DrawOrb(well, hero, view, eye, rect, scale, alpha);
        }
        return;
    }
    // coop-rubywink: the crossed-over models' faces too (their own animation, else their blink kit), as the one model's above. The
    // cross-over was the lock_cut twin's alone until coop-lobbyfix gave it every member whose scene model is not its body's skeleton
    // (Ruby's): her card drew with no face step, her scene's held wink and her body's blink gone. DC_LOBBY_MODELS_MUTATE=cut_faceless
    // (twin): no face step here, as before.
    static const bool faceless = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "cut_faceless");

    if (shows && s < 1.0f) {
        ambient[3] = fade * std::min(1.0f, 2.0f * (1.0f - s));
        MGSetAmbient(ambient);
        TexManager.ReloadTexture(Vif1Packet, ShowBlock(member));
        well.pose->TextureAnime(ShowBlock(member));
        if (!faceless) {
            LobbyFace(well, well.pose, ShowBlock(member), step_weapon);
        }
        DrawModel(well, 1, well.pose, member);
        DrawSceneWeapon(well, member, step_weapon);
    }
    if (!shows || s > 0.0f) {
        ambient[3] = shows ? fade * std::min(1.0f, 2.0f * s) : fade;
        MGSetAmbient(ambient);
        TexManager.ReloadTexture(Vif1Packet, Block(member));
        well.body->TextureAnime(Block(member));
        if (!faceless) {
            LobbyFace(well, well.body, Block(member), step_weapon);
        }
        if (well.posed && hero.face >= 0 && s < 0.5f && !shows) {
            well.pose->TextureAnime(Block(member)); // the scene's face (a wink) while the hero shot shows
        }
        DrawModel(well, 0, well.body, member);
        if (well.weapon_loaded) {
            if (step_weapon) {
                well.weapon->Step(); // follows the hand the body's Step posed
            }
            DrawModel(well, 2, well.weapon, member);
        }
    }
    if (orb) {
        DrawOrb(well, hero, view, eye, rect, scale, alpha);
    }
}

// The first draw of each model: the shot it is framed in, for a look at the log.
// DC_LOBBY_MODELS_BONE_TRACE=1 (tests, coop-lobbycarousel's lock-in): each frame a slot draws its member, the most any
// named frame of the model on screen moved since the frame before (model space, as a share of its height; a frame of
// another model by the same name counts as the same frame: a model swapped shows as a jump), which model that is (the
// scene model shown whole, or the body) and its fade (1 opaque; the less faded one when both are drawn).
struct BoneSeen {
    char  name[32];
    float at[3];
};

// A skinned mesh's own frame (its step flags it remake_pending: the frames DrawModel keeps): its mesh is bent by the bones, and each model
// hangs it its own way (Ruby's scene model e228c05a and her body put "skin" 2.8 of her height apart), so its place is no point of the body.
bool SkinHolder(const Well &well, const CFrame *frame) {
    for (const auto &list : well.remake) {
        for (const auto &entry : list) {
            if (entry.first == frame) {
                return true;
            }
        }
    }
    return false;
}

void CollectBones(const Well &well, CFrame *frame, std::vector<BoneSeen> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        // (the effect points, "eff..": a spell's or a hit's place, no part of the body drawn, and placed by each model its own way;
        // a skinned mesh's holder, SkinHolder; a rigid mesh's, whose place is its own model's way of hanging it: coop-lobbycards5)
        if (frame->name[0] != 0 && std::strncmp(frame->name, "eff", 3) != 0 && !SkinHolder(well, frame) && !CarriesMesh(frame)) {
            sceVu0FMATRIX world;
            BoneSeen      seen = {};

            frame->GetLWMatrix(world);
            std::memcpy(seen.name, frame->name, sizeof seen.name - 1);
            seen.at[0] = world[3][0];
            seen.at[1] = world[3][1];
            seen.at[2] = world[3][2];
            out.push_back(seen);
        }
        CollectBones(well, frame->child, out);
    }
}

void BoneTrace(Well &well, int member, long frame) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_BONE_TRACE");

    if (!on) {
        return;
    }
    COOP_LOCAL_FN(log) static std::vector<BoneSeen> last[kMembers];
    COOP_LOCAL_FN(log) static long                  traced_frame[kMembers] = {-9, -9, -9, -9, -9, -9};
    std::vector<BoneSeen>        now;
    const float                  s = well.eased;
    const bool                   shows = g_hero[member].show && well.posed;
    // (as DrawBody draws them: the scene model faded out over the first half of the camera's move, the body in over it)
    const bool  cut = LockCut(well);
    const float scene_fade = !cut ? (well.scene ? 1.0f : 0.0f) : shows && s < 1.0f ? std::min(1.0f, 2.0f * (1.0f - s)) : 0.0f;
    const float body_fade = !cut ? (well.scene ? 0.0f : 1.0f) : !shows ? 1.0f : s > 0.0f ? std::min(1.0f, 2.0f * s) : 0.0f;
    const bool  scene = scene_fade > body_fade;
    const int   models = (scene_fade > 0.0f ? 1 : 0) + (body_fade > 0.0f ? 1 : 0);

    if (frame < 0) {
        frame = traced_frame[member] + 1; // (the demo: each member drawn once a frame)
    } else if (traced_frame[member] == frame) {
        return; // (a second slot showing it this frame)
    }
    CollectBones(well, (scene ? well.pose : well.body)->frame, now);
    float       moved = 0.0f;
    const char *most = "-";

    for (const BoneSeen &b : now) {
        for (const BoneSeen &a : last[member]) {
            if (std::strcmp(a.name, b.name) == 0) {
                if (const float d = std::hypot(b.at[0] - a.at[0], b.at[1] - a.at[1], b.at[2] - a.at[2]); d > moved) {
                    moved = d;
                    most = b.name;
                }
                break;
            }
        }
    }
    const bool fresh = traced_frame[member] == frame - 1; // (the member was on screen the frame before)

    traced_frame[member] = frame;
    last[member] = std::move(now);
    std::fprintf(stderr, "lobby-models: bones member %d moved %.4f model %s fade %.2f models %d zoom %.3f locked %d bone %s%s\n", member, fresh ? moved / well.height : 0.0f,
                 scene ? "scene" : "body", std::max(scene_fade, body_fade), models, well.zoom, well.locked ? 1 : 0, most, fresh ? "" : " (first)");
}

void SayFirstDraw(int member, const gfx::LogicalRect &rect, const Shot &shot, float tall, float near) {
    if (COOP_LOCAL_FN(log) static unsigned said = 0; (said & (1u << member)) == 0) {
        said |= 1u << member;
        std::fprintf(stderr, "lobby-models: member %d drawn in (%.0f %.0f %.0f %.0f): projection %.1f, height %.1f, eye %.1f at %.1f, near %.1f\n", member,
                     rect.x, rect.y, rect.w, rect.h, shot.scale, tall, shot.distance, shot.eye[1], near);
    }
}
