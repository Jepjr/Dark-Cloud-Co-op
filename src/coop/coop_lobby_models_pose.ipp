// coop_lobby_models.cpp's part: poses, blends and loading. Included by coop_lobby_models.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// The body's own locals as it loads, before any hand-over (BlendStart): a body locked in as it loads is first handed over at its unlock.
void KeepOwnLocals(Well &well) {
    static const bool matching_left = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "matching_left");
    static const bool assumed = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_skeleton_assumed");

    if (!well.scene || !well.posed || assumed || (matching_left && well.scene_matches)) {
        return;
    }
    std::vector<std::pair<CFrame *, std::array<float, 16>>> own;

    CollectLocals(well.body->frame->child, own);
    for (auto &entry : own) {
        well.blend_own.push_back(entry.second);
    }
}

// coop-lobbycards5's test hook (DC_LOBBY_MODELS_LIMBS=1): the body's meshes a hand-over moved or turned on their bones, a line each time.
void MeshesForTest(const Well &well, const std::vector<std::pair<CFrame *, std::array<float, 16>>> &before) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_LIMBS");

    if (!on) {
        return;
    }
    int         meshes = 0, off = 0;
    const char *first = "-";

    for (const auto &[frame, was] : before) {
        if (!CarriesMesh(frame)) {
            continue;
        }
        float turn = 0.0f;

        for (int k = 0; k < 12; k++) {
            turn = std::max(turn, std::fabs(frame->local[k / 4][k % 4] - was[k]));
        }
        const float place = std::hypot(frame->local[3][0] - was[12], frame->local[3][1] - was[13], frame->local[3][2] - was[14]);

        meshes++;
        if (turn > 0.1f || place > 0.02f * well.height) {
            first = off++ == 0 ? frame->name : first;
        }
    }
    std::fprintf(stderr, "lobby-models: member %d card %c handed over: %d of %d meshes off their bones (%s)\n", Chara(well),
                 g_card[Chara(well)] != 0 ? g_card[Chara(well)] : '-', off, meshes, first);
}

// A lock or unlock: the pose on screen kept as the blend's start (the scene model's turns put on the body first when it
// was the one on screen), and the body on screen from now until the blend's end.
void BlendStart(Well &well) {
    if (LockCut(well)) {
        return;
    }
    if (!well.ever_posed) {
        well.scene = well.scene && !well.locked; // (nothing on screen yet: the motion as it comes)
        return;
    }
    // coop-lobbycards4 (the README clips, 12-03: Osmond's card C locked in: his body high in the card, his bag, gloves and goggles left
    // below it): the hand-over puts every frame in the scene's pose, and the body's motion writes back only the parts it keys. On card C
    // four parts stayed, on Ruby's E one (her skin's frame); only a scene model with another tree than the body's (Ruby's A and D,
    // Ungaga's, Osmond's F) had its body's own parts given back. Class: any body handed a scene model's pose. Now each is, at every lock: its own locals kept
    // from its load (KeepOwnLocals: a later hand-over finds the scene's in them).
    // DC_LOBBY_MODELS_MUTATE=matching_left (twin): not for a scene model with the body's own tree, as before.
    well.blend_last.clear();
    if (well.scene && well.posed) {
        std::vector<std::pair<CFrame *, std::array<float, 16>>> before;

        CollectLocals(well.body->frame->child, before);
        TakeScenePose(well, 1.0f);
        MeshesForTest(well, before);
        SettleCloth(well, well.body, false);
    }
    well.scene = false;
    well.blend_from.clear();
    CollectLocals(well.body->frame->child, well.blend_from);
    if (well.locked && !well.blend_own.empty()) {
        for (auto &entry : well.blend_from) {
            well.blend_last.push_back(entry.second); // (the hand-over's pose: a frame still holding it after a step is not keyed)
        }
    }
    well.blend_tick = 0;
    std::fprintf(stderr, "lobby-models: member %d blends from the pose on screen (%zu bones, %d ticks)\n", Chara(well), well.blend_from.size(), kBlendTicks);
}

// coop-lobbyruby test hook (DC_LOBBY_MODELS_LIMBS=1): how far a member's body has come apart. A motion only turns its bones, so each
// frame stays at its own distance from its parent; a frame given a matrix meant for another parent does not. At a member's first pose
// each frame's distance from its parent is kept; every 30th pose while it is locked, the largest change of one, as a share of its
// height: "lobby-models: member N limbs off by X of its height (locked)".
void LimbDistances(CFrame *frame, std::vector<float> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        if (frame->parent != nullptr) {
            sceVu0FMATRIX mine, theirs;

            frame->GetLWMatrix(mine);
            frame->parent->GetLWMatrix(theirs);
            out.push_back(std::hypot(mine[3][0] - theirs[3][0], mine[3][1] - theirs[3][1], mine[3][2] - theirs[3][2]));
        }
        LimbDistances(frame->child, out);
    }
}

// coop-lobbycards4, the same hook: "lobby-models: member N card C locked: P parts left in the scene's pose": the turns and
// places standing still while locked that are not as they stood before its first lock (a member shown as its scene model: its body idles behind it then, as it does locked).
void LeftForTest(Well &well, int chara) {
    std::vector<std::pair<CFrame *, std::array<float, 16>>> &before = well.left_before, &last = well.left_last, now;

    CollectLocals(well.body->frame->child, now);
    if (!well.locked) {
        if (well.scene && well.left_poses == 0) {
            before = now;
        }
        last.clear();
        return;
    }
    if (++well.left_poses % 30 != 0) {
        return;
    }
    int         left = 0;
    const char *first = "-";

    for (std::size_t i = 0; i < now.size() && well.posed && g_hero[chara].show && before.size() == now.size() && last.size() == now.size(); i++) {
        const auto &a = now[i].second, &b = before[i].second, &c = last[i].second;
        float       turn = 0.0f;

        for (int k = 0; k < 12; k++) {
            turn = std::max(turn, std::fabs(a[k] - b[k]));
        }
        const float place = std::hypot(a[12] - b[12], a[13] - b[13], a[14] - b[14]) / std::max(1.0f, well.height);
        const bool  turned = turn > 0.2f && std::memcmp(a.data(), c.data(), sizeof(float) * 12) == 0;
        const bool  moved = place > 0.02f && std::memcmp(a.data() + 12, c.data() + 12, sizeof(float) * 3) == 0;

        if (turned || moved) {
            first = left == 0 ? now[i].first->name : first;
            left += (turned ? 1 : 0) + (moved ? 1 : 0);
        }
    }
    if (!last.empty()) {
        std::fprintf(stderr, "lobby-models: member %d card %c locked: %d parts left in the scene's pose (%s)\n", chara,
                     g_card[chara] != 0 ? g_card[chara] : '-', left, first);
    }
    last = std::move(now);
}

void LimbsForTest(Well &well, int chara) {
    static const bool on = TestEnvOn("DC_LOBBY_MODELS_LIMBS");
    COOP_LOCAL_FN(test) static std::vector<float> rest[kMembers];
    COOP_LOCAL_FN(test) static int poses[kMembers] = {};

    if (!on || chara < 0 || chara >= kMembers || well.body == nullptr || well.body->frame == nullptr) {
        return;
    }
    LeftForTest(well, chara);
    std::vector<float> now;

    LimbDistances(well.body->frame->child, now);
    if (rest[chara].empty()) {
        rest[chara] = now;
        return;
    }
    if (!well.locked || ++poses[chara] % 30 != 0 || now.size() != rest[chara].size()) {
        return;
    }
    float off = 0.0f;

    for (std::size_t i = 0; i < now.size(); i++) {
        off = std::max(off, std::fabs(now[i] - rest[chara][i]));
    }
    std::fprintf(stderr, "lobby-models: member %d limbs off by %.3f of its height (locked)\n", chara, off / std::max(1.0f, well.height));
}

void Pose(Well &well) {
    sceVu0FVECTOR place = {0.0f, 0.0f, 0.0f, 1.0f};

    well.body->frame->SetPosition(place);
    well.body->frame->SetRotation(0.0f, well.yaw, 0.0f);
    well.body->SetPosition(place);
    well.body->SetRotation(0.0f, well.yaw, 0.0f);
    well.body->Step();
    PoseFromScene(well);
    PoseFromFile(well);
    TurnBones(well);
    AimBones(well);
    BlendIn(well);
    Reskin(well);
    if (well.weapon_loaded) {
        HideSceneWeapon(well);
    }
    well.body->ClothStep(0); // Goro's cape hangs from his body, as the partner's does

    Measure(well);
    LimbsForTest(well, Chara(well)); // coop-lobbyruby (a test hook)
    well.ever_posed = true;
}

// A story scene's file names its configuration info.cfg (Ruby's e228c05a) or after itself (Osmond's e402c18a.chr:
// e402c18a.cfg, Ungaga's e323_2c10a.cfg): the one the loaded pack holds.
const char *SceneConfig(const char *path) {
    COOP_LOCAL_FN(own) static char name[80];
    const char *base = std::strrchr(path, '/');

    base = base != nullptr ? base + 1 : path;
    std::snprintf(name, sizeof name, "%.*s.cfg", static_cast<int>(std::strcspn(base, ".")), base);
    return GetPackFile(g_lobby_models.pack, (char *) "info.cfg", nullptr) != nullptr ? "info.cfg" : name;
}

// As coop_party's Load: the member's pack into its own arena and texture block, then its weapon.
bool Load(int chara, const int *weapon_item) {
    Well &well = g_lobby_models.wells[chara];
    const auto      started = std::chrono::steady_clock::now();
    const LoadClock before = g_load_clock;

    if (well.body == nullptr) {
        well.body = new CCharacter();
        well.weapon = new CCharacter();
        well.tex_anime = new CTexAnimeData[64];
        well.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }

    int size = 0;

    // DC_LOBBY_MODELS_PACK=<member>=<file>[;...] (dev looks): that member from another file, a story scene's copy of it.
    static const char *asked = TestEnv("DC_LOBBY_MODELS_PACK");
    COOP_LOCAL_FN(own) static char        file[kMembers][128];
    // DC_LOBBY_MODELS_MUTATE=scene_body (l-lobby-models~scenebody): Xiao's body from her shown scene file, as 2026-11-03's card.
    const bool         scene_body = chara == 1 && g_hero[chara].pack != nullptr && TestEnvIs("DC_LOBBY_MODELS_MUTATE", "scene_body");
    const char        *path = scene_body ? g_hero[chara].pack : charaNameTbl[chara];

    for (const char *at = asked; at != nullptr && *at != 0;) {
        int  member = -1;
        char named[128];

        // (into a scratch name first: another member's entry later in the list no longer takes this one's place)
        if (std::sscanf(at, "%d=%127[^;]", &member, named) == 2 && member == chara) {
            std::strcpy(file[chara], named);
            path = file[chara];
        }
        at = std::strchr(at, ';');
        at = at != nullptr ? at + 1 : nullptr;
    }
    if (TimedLoadFile(path, g_lobby_models.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "lobby-models: cannot load %s\n", path);
        return false;
    }
    std::fprintf(stderr, "lobby-models: member %d from %s\n", chara, path);

    const int block = Block(chara);

    if (int left = BlockTextures(block); left > 0) {
        std::fprintf(stderr, "lobby-models: block %#x held %d textures before member %d: emptied\n", block, left, chara);
    }
    EmptyBlock(block);

    well.arena.base = well.model;
    well.arena.buffer = well.model;
    well.arena.used = 0;
    well.arena.limit = kModelQuads;

    CCharacter *body = well.body;

    body->Initialize();
    for (int i = 0; i < 64; i++) {
        well.tex_anime[i].Initialize();
    }
    body->InitializeTexAnime(well.tex_anime, 64);
    // The dungeon packs name their configuration base.cfg, a story scene's copy as SceneConfig finds (gedit/<scene>/chara).
    {
        PackTimer timed;
        body->LoadPackData2(g_lobby_models.pack, (char *) (path == charaNameTbl[chara] ? "base.cfg" : SceneConfig(path)), &well.arena, block, &well.arena, 0);
    }

    if (body->frame == nullptr) {
        std::fprintf(stderr, "lobby-models: %s has no model\n", path);
        EmptyBlock(block);
        return false;
    }

    CFrameAttr attr;

    attr.fog_enable = false; // the void: no fog of the title's
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    // The motions' events are played by Sounds (footsteps on kFootKind, effects); Step's own would play them as the
    // character in control's.
    body->FootSoundEnable(1);
    body->SetFootSoundID(kFootKind);
    body->EventEnable(0);

    // The hero's story scene motions (HeroShot::moves), onto the body as the scene's _LOAD_CHARA puts them on its player:
    // the file's IMG textures into the body's block, its motions numbered on from 100 by their set.
    if (const HeroShot &hero = g_hero[chara]; hero.moves != nullptr && hero.moves_cfg != nullptr) {
        size = 0;
        if (TimedLoadFile(hero.moves, g_lobby_models.pack, &size) != 0 && size > 0 && size <= kPackBytes) {
            {
            PackTimer timed;
            body->LoadPackData2(g_lobby_models.pack, (char *) hero.moves_cfg, &well.arena, block, &well.arena, 0);
        }
        }
        const MOTION_INFO *info = hero.motion >= 0 ? body->GetMotionInfo(hero.motion) : nullptr;

        std::fprintf(stderr, "lobby-models: member %d moves from %s (%s): motion %d %s, arena %d of %d quadwords\n", chara, hero.moves,
                     hero.moves_cfg, hero.motion, info != nullptr ? "there" : "missing", well.arena.used, kModelQuads);
    }

    well = Well{well.body, well.weapon, well.tex_anime, well.model, well.arena, well.pose, well.pose_model, well.pose_anime, well.pose_arena};
    well.loaded = true;
    LoadWeapon(well, chara, weapon_item);

    // The hero shot's pose model, from its story scene's file (configuration info.cfg), motions only: its textures stay
    // out of the body's block.
    if (const char *pose_path = scene_body ? nullptr : g_hero[chara].pack; pose_path != nullptr) {
        if (well.pose == nullptr) {
            well.pose = new CCharacter();
            well.pose_model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
            well.pose_anime = new CTexAnimeData[64];
        }
        well.pose_arena.base = well.pose_model;
        well.pose_arena.buffer = well.pose_model;
        well.pose_arena.used = 0;
        well.pose_arena.limit = kModelQuads;
        size = 0;
        if (TimedLoadFile(pose_path, g_lobby_models.pack, &size) != 0 && size > 0 && size <= kPackBytes) {
            // Into the body's own block: the scene model's face sheet (its eyes' and mouth's frames) joins the body's textures,
            // and its face animations write into the face texture both share by name. Its other textures go unused.
            well.pose->Initialize();
            for (int i = 0; i < 64; i++) {
                well.pose_anime[i].Initialize();
            }
            well.pose->InitializeTexAnime(well.pose_anime, 64);
            // (with no face animation wanted, through a scratch block emptied at once (the member's own show block, unused by
            // it), so the scene's own face texture never takes the body's place)
            // (shown whole: its own block, kept)
            const bool show = g_hero[chara].show;
            const int  pose_block = show ? ShowBlock(chara) : g_hero[chara].face >= 0 || TestEnv("DC_LOBBY_MODELS_FACE") != nullptr ? block : ShowBlock(SharedShowBlocks() ? -1 : chara);

            if (show) {
                EmptyBlock(ShowBlock(chara));
            }
            {
                PackTimer timed;
                well.pose->LoadPackData2(g_lobby_models.pack, (char *) SceneConfig(pose_path), &well.pose_arena, pose_block, &well.pose_arena, 0);
            }
            if (pose_block != block && !show) {
                EmptyBlock(pose_block);
            }
            if (show) {
                ShownPicturesTaken(chara, pose_block);
            }
            // DC_LOBBY_MODELS_FACE=<n> (dev looks): another of the scene model's face animations.
            if (const int face = TestEnvInt("DC_LOBBY_MODELS_FACE", g_hero[chara].face); face >= 0) {
                for (int i = 0; i < 8; i++) {
                    well.pose->TexAnimeOff(i);
                }
                well.pose->TexAnimeOn(face);
                // The wink held: the animation's first record kept on the hero's eye strip.
                if (CTexAnimeData *record = well.pose->tex_anime.first[face]; record != nullptr && g_hero[chara].eyes_x >= 0) {
                    record->duration = -1;
                    record->next = nullptr;
                    record->source_x = g_hero[chara].eyes_x;
                    record->source_y = g_hero[chara].eyes_y;
                    well.pose->tex_anime.current[face] = record;
                }
            }
            if (show && well.pose->frame != nullptr) {
                CFrameAttr shown;

                shown.fog_enable = false; // the void, as the body's
                shown.clip_enable = false;
                shown.program_option = 0;
                well.pose->frame->SetAttr(shown, 1, 4);
            }
            well.pose->EventEnable(0);
            well.pose->FootSoundEnable(0);
            well.posed = well.pose->frame != nullptr;
            well.scene = well.posed && g_hero[chara].show; // (the card shows the scene model whole)
            well.scene_matches = SceneSkeletonMatches(well, chara); // coop-lobbyruby
        }
        std::fprintf(stderr, "lobby-models: member %d posed from %s: %s\n", chara, pose_path, well.posed ? "loaded" : "not loaded");
    }

    // A body from a story scene's file with no pose model (Jep, 2026-11-01: Ruby's wink as her e228 model): its own face
    // animations, the face sheet they were made for.
    if (const int face = TestEnvInt("DC_LOBBY_MODELS_FACE", g_hero[chara].face); face >= 0 && !well.posed && path != charaNameTbl[chara]) {
        for (int i = 0; i < 8; i++) {
            body->TexAnimeOff(i);
        }
        body->TexAnimeOn(face);
        std::fprintf(stderr, "lobby-models: member %d shows its own face animation %d\n", chara, face);
        // DC_LOBBY_MODELS_FACE_HOLD=<n> (dev looks): the animation stops on its record n (a wink held, not blinked).
        // (each group's records logged: which copies which part of the face sheet where)
        const int hold = TestEnvInt("DC_LOBBY_MODELS_FACE_HOLD", -1);

        for (int group = 0; group < 24; group++) {
            int n = 0;

            for (CTexAnimeData *record = body->tex_anime.first[group]; record != nullptr && n < 32; record = record->next, n++) {
                std::fprintf(stderr, "lobby-models: face %d record %d: kind %d, %d frames, from (%d %d %dx%d) to (%d %d)\n", group, n, record->kind,
                             record->duration, record->source_x, record->source_y, record->source_width, record->source_height, record->dest_x, record->dest_y);
                if (group == face && n == hold) {
                    record->duration = -1;
                }
                if (record == body->tex_anime.last[group]) {
                    break;
                }
            }
        }
    }

    PlayMotion(well, 0, 0);
    Pose(well);
    well.stand = well.centre[1];
    KeepOwnLocals(well);
    // coop-lobbycards5 (the README clips, 12-03: for half a second as the in-game lobby opens, its locked-in cards moved their cameras out,
    // their bodies blended and their neighbours stood faintly behind): this pose, taken at the load for its measures, counted as one on
    // screen, so a member locked in as it loads went through a lock's whole move from a pose nobody saw. Class: every lock before a
    // member's first frame (the in-game lobby's seats, a joiner's seats as its lobby opens). It is on screen from its first step.
    // DC_LOBBY_MODELS_MUTATE=load_seen (twin): counted as seen, as before.
    well.ever_posed = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "load_seen");
    if (float top = TopOf(body->frame, 0.0f); top > 4.0f && top < 60.0f) {
        well.height = top * 1.02f; // the highest frame of the body (a hat or a headdress counts): the crown, near enough
    }

    std::fprintf(stderr, "lobby-models: member %d (%s) loaded: block %#x, %d textures, arena %d of %d quadwords, height %.1f\n", chara,
                 path, block, BlockTextures(block), well.arena.used, kModelQuads, well.height); // (the body's own file: its runs' and swings' motions)
    std::fprintf(stderr, "lobby-models: member %d took %.1f ms (disc reads %.1f, packs %.1f)\n", chara, MsSince(started),
                 g_load_clock.disk - before.disk, g_load_clock.packs - before.packs);
    return true;
}

float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float Wrap(float angle) {
    while (angle > 3.14159265f) {
        angle -= 6.2831853f;
    }
    while (angle < -3.14159265f) {
        angle += 6.2831853f;
    }
    return angle;
}

void Voice(int chara, int se_no) {
    if (se_no < 400 || se_no >= 500 || voice_info[chara] == nullptr) {
        return;
    }
    if (g_lobby_models.voice_set != chara) {
        if (g_lobby_models.voice_set >= 0) {
            SoundCoopReleaseVoice(g_lobby_models.voice_set); // coop-foldaudio: the card's last set lets go
        }
        g_lobby_models.voice_set = SoundCoopLoadVoice(chara) ? chara : -1;
        if (g_lobby_models.voice_set < 0) {
            std::fprintf(stderr, "lobby-models: member %d has no voice set to load\n", chara);
            return;
        }
    }
    const SND_SE_INFO &info = voice_info[chara][se_no - 400];
    if (info.bank >= 0) {
        SoundCoopVoice(chara, info.bank, info.prog, 64, 110);
    }
    std::fprintf(stderr, "lobby-models: member %d voice %d\n", chara, se_no);
}

// A member whose swings strike with retail's own combo cues (kComboCues). DC_LOBBY_MODELS_MUTATE=onecue
// (l-lobby-models~onecue): none, every hit kStrikeCue's one pair, as before.
bool HasComboCues(int chara) {
    static const bool one_cue = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "onecue");

    return !one_cue && std::any_of(std::begin(kComboCues), std::end(kComboCues), [chara](const ComboCue &cue) { return cue.chara == chara; });
}

// The motion's own sound events, as coop_audio's StepVoice plays the partner's: footsteps, and effects (a voice program
// from the member's own set).
void Sounds(Well &well, const float *listener, bool heard) {
    CCharacter     *body = well.body;
    int             index = -1;
    int             set_no = -1;
    tagMOTION_TYPE *motion = body->motion_no >= 0 ? body->GetMotionParam(body->motion_no, &index, nullptr, nullptr, &set_no) : nullptr;

    if (motion == nullptr) {
        well.sound_motion = -1;
        return;
    }

    const float now = motion->state.time;
    const float step = now - well.sound_time;

    if (heard && body->motion_no == well.sound_motion && step > 0.0f && step < 2.0f) { // (a member standing behind on the ring: silent)
        for (const CHARA_EVENT &event : body->event) {
            if (event.frame < 0 || event.motion_no != set_no || static_cast<float>(event.frame) < well.sound_time ||
                static_cast<float>(event.frame) >= now) {
                continue;
            }
            if (event.kind == static_cast<s32>(CharaEventKind::SoundEffect)) {
                if (event.no >= 400 && event.no < 500) {
                    Voice(Chara(well), event.no);
                } else {
                    SndSePlay(event.no, -1, 0); // present: this copy's own (the lobby's model, on the title: no world, no other player)
                }
            } else if (event.kind == static_cast<s32>(CharaEventKind::FootSound) && body->foot_sound_id >= 0) {
                SndPlayFootSound(body->foot_sound_id, event.no, const_cast<float *>(listener));
            }
        }
    }
    well.sound_motion = body->motion_no;
    well.sound_time = now;
}

void StartSwing(Well &well, int stage, int motion = -1) {
    const int chara = Chara(well);

    well.stage = stage;
    well.swing_motion = motion >= 0 ? motion : kSwing[chara][stage];
    well.swing_ticks = 0;
    well.struck = false;
    PlayMotion(well, well.swing_motion, 4);
    well.body->motion_type.state.time = (float) well.body->motion_type.motion_info[well.swing_motion].start;
    well.cue_time = well.body->motion_type.state.time - 1.0f; // (a cue on its first frame plays)
}

void StepSwing(Well &well) {
    const int          chara = Chara(well);
    const MOTION_INFO &info = well.body->motion_type.motion_info[well.swing_motion];
    const float        time = well.body->motion_type.state.time;
    const int          next = well.stage + 1;
    const bool         last = next >= 2 || !HasMotion(well, kSwing[chara][next]);

    well.swing_ticks++;
    // Retail's own cues of this hit, as its motion passes their times (Toan's string: each hit its own swing and shout).
    if (HasComboCues(chara)) {
        for (const ComboCue &cue : kComboCues) {
            if (cue.chara == chara && cue.at >= (float) info.start && cue.at < (float) info.end && well.cue_time < cue.at && cue.at <= time) {
                Voice(chara, cue.se_no);
            }
        }
        well.cue_time = time;
    } else if (last && !well.struck && (time >= info.start + 0.4f * (float) (info.end - info.start) || well.swing_ticks >= 45)) {
        well.struck = true;
        for (int cue : kStrikeCue[chara]) {
            Voice(chara, cue);
        }
    }

    if (time >= info.end - 1.0f || well.swing_ticks >= 90) {
        if (!last) {
            StartSwing(well, next, kSwing[chara][next]);
            return;
        }
        // The string (Jep, 2026-10-31: the whole combo, not its first hit): a press during a swing queues the next, as
        // retail's ToanKey_On queues it in the swing's combo window. Melee members go on through their combo motions
        // (charakey.cpp: 0x24 to 0x28, one after another); a ranged member shoots again.
        if (well.queued) {
            const bool ranged = chara == 1 || chara == 3 || chara == 5;
            const int  following = well.swing_motion + 1;

            well.queued = false;
            if (ranged) {
                well.hits++;
                StartSwing(well, 0);
                std::fprintf(stderr, "lobby-models: member %d shoots again (hit %d)\n", chara, well.hits + 1);
                return;
            }
            if (following <= kComboLast && HasMotion(well, following)) {
                well.hits++;
                StartSwing(well, 0, following);
                std::fprintf(stderr, "lobby-models: member %d combo hit %d (motion %d)\n", chara, well.hits + 1, following);
                return;
            }
        }
        well.attacking = false;
        well.queued = false;
        PlayMotion(well, 0, 0);
    }
}

void Step(Well &well, const float *listener, bool heard) {
    const int chara = Chara(well);

    // DC_LOBBY_MODELS_MUTATE=snap (the test's twin): the camera and the heading jump, as with no ease.
    static const bool snap = TestEnvIs("DC_LOBBY_MODELS_MUTATE", "snap");
    const float       to = well.locked ? 1.0f : 0.0f;

    well.zoom = snap ? to : std::clamp(well.zoom + (well.locked ? 1.0f : -1.0f) / kEaseTicks, 0.0f, 1.0f);
    // (DC_LOBBY_MODELS_MUTATE=lock_cut, the twin: as before)
    well.eased_last = well.eased;
    if (snap || LockCut(well) || well.eased_len <= 0.0f) {
        well.eased = Smooth(well.zoom);
    } else if (well.eased != to) {
        const float u = std::min(1.0f, static_cast<float>(++well.eased_at) / well.eased_len);
        const float h00 = 2.0f * u * u * u - 3.0f * u * u + 1.0f, h10 = u * u * u - 2.0f * u * u + u, h01 = 3.0f * u * u - 2.0f * u * u * u;

        well.eased = u >= 1.0f ? to : std::clamp(h00 * well.eased_from + h10 * well.eased_len * well.eased_pace + h01 * to, 0.0f, 1.0f);
    }
    if (well.zoom_ticks >= 0 && ++well.zoom_ticks > 0 && well.zoom == to) {
        std::fprintf(stderr, "lobby-models: member %d camera %s after %d ticks\n", chara, well.locked ? "out on the whole body" : "back on the upper body",
                     well.zoom_ticks);
        well.zoom_ticks = -1;
    }

    const bool pressed = well.locked && well.attack && !well.attack_was;

    well.attack_was = well.attack;
    if (well.locked) {
        well.loop_phase = 0; // the moving shot enters again at the unlock
    }

    if (!well.locked) {
        // Back to idle facing the camera: the heading eased from where the unlock found it, the motion blended to idle.
        if (well.ease_tick >= 0) {
            const float was = well.yaw;

            well.ease_tick = snap ? (int) kEaseTicks : well.ease_tick + 1;
            well.yaw = Wrap(well.ease_from + Wrap(0.0f - well.ease_from) * Smooth(well.ease_tick / kEaseTicks));
            well.ease_step = std::max(well.ease_step, std::fabs(Wrap(well.yaw - was)));
            if (well.ease_tick >= (int) kEaseTicks) {
                std::fprintf(stderr, "lobby-models: member %d facing the camera again after %d ticks, from heading %.2f, largest step %.3f\n", chara,
                             well.ease_tick, well.ease_from, well.ease_step);
                well.ease_tick = -1;
                well.yaw = 0.0f;
            }
        }
        // The hero pose: one frame of the swing, held (flag 1), blended into from whatever played before.
        const HeroShot &hero = g_hero[chara];
        const int       asked = hero.motion >= 0 ? hero.motion : kSwing[chara][hero.stage];
        // (posed from a scene's model: the body stands idle and the pose model holds the frame, PoseFromScene)
        const int       motion = !well.posed && HasMotion(well, asked) ? asked : 0;

        if (hero.loop && motion != 0) {
            StepLoop(well.body, hero, well.loop_phase);
        } else if (motion == 0) {
            if (well.body->motion_no != 0) {
                PlayMotion(well, 0, 0);
            }
        } else {
            // (by its set: a story scene's motion keeps its time in its own set's state)
            int             index = 0;
            tagMOTION_TYPE *set = well.body->GetMotionParam(motion, &index, nullptr, nullptr, nullptr);
            const MOTION_INFO &info = set->motion_info[index];

            if (well.body->motion_no != motion) {
                PlayMotion(well, motion, 1);
            }
            well.body->motion_flags = 1;
            set->state.time = (float) info.start + hero.at * (float) (info.end - 1 - info.start);
        }
    } else if (well.attacking) {
        // DC_LOBBY_MODELS_MUTATE=nocombo (the combo twin): a press during a swing is dropped, as before.
        if (pressed && !TestEnvIs("DC_LOBBY_MODELS_MUTATE", "nocombo")) {
            well.queued = true;
        }
        StepSwing(well);
    } else if (pressed) {
        well.attacking = true;
        well.struck = false;
        well.queued = false;
        well.hits = 0;
        if (kStartCue[chara] >= 0) {
            Voice(chara, kStartCue[chara]);
        }
        if (HasMotion(well, kSwing[chara][0])) {
            StartSwing(well, 0);
        } else {
            well.stage = 0;
            well.swing_motion = 1;
            well.swing_ticks = 0;
            PlayMotion(well, 1, 4);
        }
        const MOTION_INFO &swung = well.body->motion_type.motion_info[well.swing_motion];

        std::fprintf(stderr, "lobby-models: member %d swings (motion %d, frames %d to %d)\n", chara, well.swing_motion, (int) swung.start, (int) swung.end);
    } else {
        // The run in place: the stick's heading on screen (the camera looks down -z from +z, its right is +x), the
        // motion the stick's push gives (keyCtrl, as the partner's Walk).
        const float x = well.stick_x;
        const float y = well.stick_y;

        if (x * x + y * y > 0.04f) {
            const float to = std::atan2(x, y) + well.azimuth; // up (y < 0) runs away from the camera, whichever way it stands
            well.yaw = Wrap(well.yaw + Wrap(to - well.yaw) * 0.3f);
        }
        well.body->motion_type.motion_info->speed = 0.05f;
        if (int motion = keyCtrl(x, y, well.body->motion_type.motion_info); motion != well.body->motion_no) {
            PlayMotion(well, motion, 0);
        }
    }

    const bool first = !well.ever_posed;

    Pose(well);
    if (first) {
        SettleCloth(well, well.body, true);
        if (well.posed && g_hero[chara].show && !SceneClothStill()) {
            SettleCloth(well, well.pose, true);
        }
    }
    ClothForTest(well, first);
    Sounds(well, listener, heard);
}
