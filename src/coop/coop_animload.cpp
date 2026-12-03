// anim-next (Jep 12-03): new motions in the game, a dev switch, off by default. See coop_animload.hpp.
#include "coop/coop_animload.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "character.hpp"
#include "editloop.hpp" // Chara: the town's player body
#include "frame.hpp"
#include "framevu1.hpp"
#include "gameutil.hpp"

#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_core.hpp"  // Mutated
#include "coop/coop_state.hpp" // COOP_LOCAL

using namespace coop;

namespace coop::animload {
namespace {

// The file as debug\tools\anim\motionfile.py writes it: a 48-byte header, then the game's .mot channels (Mot_File_List + Mot_Key each).
struct Header {
    char     magic[4]; // "DCMT"
    uint32_t version;  // 1
    uint32_t model_frames;
    uint32_t length; // frames: the motion runs 0 .. length
    float    speed;
    uint32_t channels;
    char     model[24];
};
static_assert(sizeof(Header) == 48);

// One loaded file: its channels as the game's own lists, its one-motion table (with retail's -1 terminator).
struct Loaded {
    std::string                         path;
    bool                                tried = false;
    bool                                ok = false;
    uint32_t                            length = 0;
    float                               speed = 0.0f;
    std::vector<Mot_List>               lists;
    std::vector<std::unique_ptr<Mot_Key[]>> keys;
    MOTION_INFO                         info[2]{};
    int                                 slot = -1; // the body's motion set holding it
    int                                 number = -1;
    bool                                matched = false;
};
Loaded g_loaded;
COOP_LOCAL(g_loaded, "this copy's own dev motion file (DC_COOP_ANIM_LOAD), off in every player's game");

int MaxFrame(const Mot_List *list) {
    int most = -1;
    for (; list != nullptr; list = list->next) {
        most = std::max(most, (int) list->frame);
    }
    return most;
}

bool Read(Loaded &l, const char *path) {
    std::FILE *f = std::fopen(path, "rb");
    if (f == nullptr) {
        std::fprintf(stderr, "coop-animload: no file %s\n", path);
        return false;
    }
    std::vector<unsigned char> data;
    unsigned char              buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) {
        data.insert(data.end(), buf, buf + n);
    }
    std::fclose(f);
    Header h{};
    if (data.size() < sizeof(Header)) {
        return false;
    }
    std::memcpy(&h, data.data(), sizeof(h));
    if (std::memcmp(h.magic, "DCMT", 4) != 0 || h.version != 1 || h.channels == 0 || h.length == 0) {
        std::fprintf(stderr, "coop-animload: %s is not a version 1 motion file\n", path);
        return false;
    }
    const bool shift = Mutated("animload_shift");
    size_t     at = sizeof(Header);
    l.lists.assign(h.channels, Mot_List{});
    for (uint32_t c = 0; c < h.channels; c++) {
        Mot_File_List rec{};
        if (at + sizeof(rec) > data.size()) {
            return false;
        }
        std::memcpy(&rec, data.data() + at, sizeof(rec));
        at += sizeof(rec);
        if (rec.key_count == 0 || at + rec.key_count * sizeof(Mot_Key) > data.size()) {
            return false;
        }
        auto keys = std::make_unique<Mot_Key[]>(rec.key_count);
        std::memcpy(keys.get(), data.data() + at, rec.key_count * sizeof(Mot_Key));
        at += rec.key_count * sizeof(Mot_Key);
        if (shift) { // (twin) every key one frame late: the first frame's value held a frame longer
            for (uint32_t k = rec.key_count; k-- > 1;) {
                keys[k].value[0] = keys[k - 1].value[0], keys[k].value[1] = keys[k - 1].value[1];
                keys[k].value[2] = keys[k - 1].value[2], keys[k].value[3] = keys[k - 1].value[3];
            }
        }
        Mot_List &list = l.lists[c];
        list.frame = rec.frame;
        list.target = rec.target;
        list.type = rec.type;
        list.key_count = rec.key_count;
        list.keys = keys.get();
        list.next = c + 1 < h.channels ? &l.lists[c + 1] : nullptr;
        l.keys.push_back(std::move(keys));
    }
    l.length = h.length;
    l.speed = h.speed;
    l.info[0] = MOTION_INFO{0, (s32) h.length, h.speed, 0};
    l.info[1] = MOTION_INFO{-1, -1, -1.0f, 0};
    std::fprintf(stderr, "coop-animload: %s: %u channels, %u frames, speed %.3f, model %.24s (%u frames)\n", path, h.channels, h.length,
                 h.speed, h.model, h.model_frames);
    return true;
}

// Puts the loaded motion in a free set of the body (or finds it there still); its number, or -1.
int Install(CCharacter &body, Loaded &l) {
    tagMOTION_TYPE *base = body.motion[0];
    if (base == nullptr || base->motion_info == nullptr || base->proc_list == nullptr) {
        return -1; // (a body between loads: tried again next tick)
    }
    for (int i = 1; i < CHARA_MOTION_MAX; i++) {
        if (body.motion[i] != nullptr && body.motion[i]->proc_list == l.lists.data()) {
            return body.motion_start[i];
        }
    }
    if (MaxFrame(l.lists.data()) > MaxFrame(base->proc_list)) {
        std::fprintf(stderr, "coop-animload: the file drives frame %d, the body's model has %d: not this body's\n", MaxFrame(l.lists.data()),
                     MaxFrame(base->proc_list) + 1);
        return -1;
    }
    int last = 0;
    int slot = -1;
    for (int i = 0; i < CHARA_MOTION_MAX; i++) {
        if (body.motion[i] != nullptr) {
            last = std::max(last, (int) body.motion_end[i]);
        } else if (slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) {
        std::fprintf(stderr, "coop-animload: the body has no free motion set\n");
        return -1;
    }
    // The set lives in the body's own storage, as retail's sets past the first do (a body swap rebases it with them).
    auto *set = reinterpret_cast<tagMOTION_TYPE *>(body.motion_storage[slot].storage);
    std::memset(set, 0, sizeof(*set));
    set->base_matrices = base->base_matrices;
    set->proc_list = l.lists.data();
    set->proc_list2 = base->proc_list2;
    set->frame_info = base->frame_info;
    set->motion_info = l.info;
    set->state.time = 0.0f;
    set->state.blend_step = 0.1f;
    body.motion[slot] = set;
    body.shadow_motion[slot] = nullptr; // (the shadow keeps its pose: its own channels are not in the file)
    body.motion_start[slot] = last + 100;
    body.motion_end[slot] = last + 101;
    l.slot = slot;
    std::fprintf(stderr, "coop-animload: motion %d (set %d) on the body\n", last + 100, slot);
    return last + 100;
}

// Every driven frame's local matrix after the channels are run at one whole frame.
void Pose(CCharacter &body, Mot_List *lists, float time, int frames, std::vector<float> &out) {
    MOTION_STATE state{};
    state.time = time;
    state.frame = (unsigned) time;
    state.next_frame = state.frame + 1;
    state.blend = 0.0f;
    for (Mot_List *list = lists; list != nullptr;) {
        list = MotionProc(body.frame, &state, list);
    }
    out.assign((size_t) frames * 16, 0.0f);
    auto *f = static_cast<CFrameVu1 *>(body.frame);
    for (int i = 0; i < frames; i++) {
        std::memcpy(&out[(size_t) i * 16], f[i].local, sizeof(float) * 16);
    }
}

// The loaded motion against retail motion n, every whole frame but the end (which a playing motion never poses: it wraps).
void Match(CCharacter &body, Loaded &l, int n) {
    tagMOTION_TYPE *base = body.motion[0];
    int             index = 0;
    tagMOTION_TYPE *owner = body.GetMotionParam(n, &index, nullptr, nullptr, nullptr);
    if (owner != base || base->motion_info == nullptr) {
        std::fprintf(stderr, "coop-animload: test: motion %d is not in the body's first set\n", n);
        return;
    }
    const MOTION_INFO &info = base->motion_info[index];
    const int          frames = MaxFrame(base->proc_list) + 1;
    std::vector<float> want, got;
    float              worst_pos = 0.0f, worst_rot = 0.0f;
    int                at = -1;
    for (int f = 0; f < (int) l.length; f++) {
        Pose(body, base->proc_list, (float) (info.start + f), frames, want);
        Pose(body, l.lists.data(), (float) f, frames, got);
        float pos = 0.0f, rot = 0.0f;
        for (int i = 0; i < frames; i++) {
            const float *a = &want[(size_t) i * 16], *b = &got[(size_t) i * 16];
            for (int k = 0; k < 12; k++) {
                if (k % 4 != 3) {
                    rot = std::max(rot, std::fabs(a[k] - b[k]));
                }
            }
            pos = std::max(pos, std::sqrt((a[12] - b[12]) * (a[12] - b[12]) + (a[13] - b[13]) * (a[13] - b[13]) + (a[14] - b[14]) * (a[14] - b[14])));
        }
        std::fprintf(stderr, "coop-animload: test: frame %d of %d: retail motion %d frame %d, worst place %.5f, worst axis %.5f\n", f,
                     (int) l.length, n, info.start + f, pos, rot);
        if (pos > worst_pos || rot > worst_rot) {
            at = f;
        }
        worst_pos = std::max(worst_pos, pos);
        worst_rot = std::max(worst_rot, rot);
    }
    std::fprintf(stderr, "coop-animload: test: match: %d frames against retail motion %d (length %d), %d frames of the model, worst place %.5f, "
                         "worst axis %.5f at frame %d\n",
                 (int) l.length, n, info.end - info.start, frames, worst_pos, worst_rot, at);
}

} // namespace

int MotionNo() {
    return g_loaded.ok ? g_loaded.number : -1;
}

void Step() {
    COOP_TEST_SWITCH(const char *, path, TestEnv("DC_COOP_ANIM_LOAD"));
    if (path == nullptr) {
        return;
    }
    Loaded &l = g_loaded;
    if (l.path != path) {
        l = Loaded{};
        l.path = path;
    }
    if (!l.tried) {
        l.tried = true;
        l.ok = Read(l, path);
    }
    // The own player's body in town (the hook runs in the town's step): the game's Chara, Toan's body, this copy's own player's apart.
    if (!l.ok || Chara == nullptr || Chara->frame == nullptr) {
        return;
    }
    CCharacter &body = *Chara;
    l.number = Install(body, l);
    COOP_TEST_SWITCH(int, match, TestEnvInt("DC_COOP_TEST_ANIM_LOAD_MATCH", -1));
    if (match >= 0 && !l.matched) {
        l.matched = true;
        Match(body, l, match);
    }
    COOP_TEST_SWITCH(bool, play, TestEnvOn("DC_COOP_TEST_ANIM_LOAD_PLAY"));
    if (play) {
        // The town's walk picks the body's motion and steps it before this hook (MainMode); here the game's own step plays the loaded
        // motion after it, so the body is drawn in it, and the town's motion number is put back for its next pick.
        const int       town_no = body.motion_no;
        int             index = 0;
        tagMOTION_TYPE *set = body.GetMotionParam(l.number, &index, nullptr, nullptr, nullptr);
        body.motion_no = l.number;
        body.Step();
        body.motion_no = town_no;
        std::fprintf(stderr, "coop-animload: test: playing motion %d: set %d, time %.3f of %u\n", l.number,
                     set != nullptr && set == body.motion[l.slot] ? l.slot : -1, set != nullptr ? set->state.time : -1.0f, l.length);
    }
}

} // namespace coop::animload
