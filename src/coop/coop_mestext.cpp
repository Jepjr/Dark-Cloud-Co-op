#include "coop/game_ns.hpp"
#include "coop/coop_mestext.hpp"
#include "coop/coop_state.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "clsmes.hpp"
#include "mainselect.hpp" // LanguageCode
#include "data/data_read.hpp"
#include "localize/localize.hpp"
#include "platform/config.hpp"
#include "platform/input.hpp"

#include "coop/coop.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_dialogue.hpp"
#include "coop/coop_message.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"
#include "coop/player_no.hpp"

namespace coop {
namespace {

// ---- part 1: the language, each copy's own ------------------------------------------------------------------------------------

int g_language_kept = 0; // LanguageCode across an apply
COOP_LOCAL(g_language_kept, "this copy's own language across a state set's apply (coop-pal)");

// ---- part 2: the text regions -------------------------------------------------------------------------------------------------

// A language's message file as it was loaded: where (the same address on every copy: the arenas stand alike, see MesTextLoaded), the
// bytes it was given (the largest of its languages'), its path with the language's digit as '#', and an FNV of the bytes as they were
// put there (whoever's language they are in: a region still holding them is still that file's, one written over since is not).
struct Region {
    std::uintptr_t at = 0;
    std::int32_t   size = 0;
    std::uint32_t  bytes_sum = 0; // (each copy's own language's bytes: not in the checksum, RegionsSum)
    char           path[112] = {};
};
constexpr int kRegions = 48;
Region        g_regions[kRegions];
std::int32_t  g_region_next = 0; // the oldest entry, taken by the next load when every entry is in use

std::uint32_t RegionsSum(int element) {
    const Region &r = g_regions[element];
    state::Fnv    sum;

    sum.Add(r.at), sum.Add(r.size);
    sum.Bytes(r.path, sizeof r.path);
    return sum.value;
}
COOP_SHARED_SUM(g_regions, RegionsSum, COOP_IMAGE_ONLY, carried); // (plain values, no addresses: v04-addrcheck keeper)
COOP_SHARED(g_region_next);

std::map<std::string, int> g_largest; // a path (with '#') -> the largest of its languages' files, read once
COOP_LOCAL(g_largest, "a cache of the disc's file sizes (coop-pal)");

std::uint32_t BytesSum(const void *at, int size) {
    state::Fnv sum;

    sum.Bytes(at, static_cast<std::size_t>(std::max(size, 0)));
    return sum.value;
}

// The '#' path of a language's message file ("gedit/e01/e01talk_3.mes" -> "gedit/e01/e01talk_#.mes"), or "" for any other file.
std::string LanguagePath(const char *path) {
    std::string p = path;

    if (p.size() < 7 || p.compare(p.size() - 4, 4, ".mes") != 0) {
        return {};
    }
    const std::size_t digit = p.size() - 5;

    if (p[digit - 1] != '_' || p[digit] < '0' || p[digit] > '9') {
        return {};
    }
    p[digit] = '#';
    return p;
}

std::string WithLanguage(const std::string &path, int language) {
    std::string p = path;

    p[p.find('#')] = static_cast<char>('0' + language);
    return p;
}

int Largest(const std::string &path) {
    if (const auto found = g_largest.find(path); found != g_largest.end()) {
        return found->second;
    }
    int largest = 0;

    for (const s32 language : dc::data::DataLanguages()) {
        std::vector<std::uint8_t> bytes;

        if (language >= 0 && language <= 9 && dc::data::DataReadReadFile(WithLanguage(path, language), bytes)) {
            largest = std::max(largest, static_cast<int>(bytes.size()));
        }
    }
    g_largest[path] = largest;
    return largest;
}

void Note(const std::string &path, void *buffer, int size) {
    const auto at = reinterpret_cast<std::uintptr_t>(buffer);
    int        slot = -1;

    for (int i = 0; i < kRegions; i++) {
        Region &r = g_regions[i];

        if (r.size > 0 && at < r.at + static_cast<std::uintptr_t>(r.size) && r.at < at + static_cast<std::uintptr_t>(size)) {
            r = Region{}; // (written over by this load)
        }
        if (slot < 0 && r.size == 0) {
            slot = i;
        }
    }
    if (slot < 0) {
        slot = g_region_next;
        g_region_next = (g_region_next + 1) % kRegions;
    }
    Region &r = g_regions[slot];

    r.at = at;
    r.size = size;
    r.bytes_sum = BytesSum(buffer, size);
    std::snprintf(r.path, sizeof r.path, "%s", path.c_str());
}

// This copy's language's text read into every region still holding the file it was loaded with (after an apply: the sender's; after a
// language change: this copy's old one). Never past a region's bytes (another file's data may follow it now).
int ReadRegionsAgain() {
    int read = 0;

    for (Region &r : g_regions) {
        auto *at = reinterpret_cast<unsigned char *>(r.at);

        if (r.size <= 0 || BytesSum(at, r.size) != r.bytes_sum) {
            continue;
        }
        std::vector<std::uint8_t> bytes;
        const std::string         path = WithLanguage(r.path, LanguageCode);

        if (!dc::data::DataReadReadFile(path, bytes) || bytes.size() > static_cast<std::size_t>(r.size)) {
            continue;
        }
        std::memset(at, 0, static_cast<std::size_t>(r.size));
        std::memcpy(at, bytes.data(), bytes.size());
        int size = static_cast<int>(bytes.size());

        dc::localize::LocalizeFile(path, at, static_cast<std::size_t>(r.size), &size);
        r.bytes_sum = BytesSum(at, r.size);
        read++;
    }
    return read;
}

// ---- part 3: the script windows ----------------------------------------------------------------------------------------------

// A window a script made while linked together on several languages: its serial in ClsMes::unk_02C (retail's, never read: the
// constructor and the battle menu put 0x10 and 0x100 there), tagged so neither reads as one.
constexpr std::int32_t kTag = 0x5A000000;
constexpr std::int32_t kTagMask = static_cast<std::int32_t>(0xFF000000u);

struct Made {
    std::int32_t serial = 0;
    std::int32_t player = 0; // the player it is said to (1-6): the one whose copy says where its own window stands
    std::int32_t state = 0;  // as that copy said (applied on every copy on one tick): 0 revealing, 1 at a page's end, 2 read to its end
};
constexpr int kMade = 32;
Made          g_made[kMade];
std::int32_t  g_serial = 0;
COOP_SHARED(g_made);
COOP_SHARED(g_serial);

// This copy's own: which serial each of its windows was laid out for in which language, the serials it said were read (kept to the
// next apply), and its player's Cross this tick.
struct Laid {
    std::int32_t serial = 0;
    std::int32_t language = -1;
};
Laid         g_laid[kMade];
std::int32_t g_said[kMade];      // the serial this copy last said a state of, and what (its state | its page's start << 2)
std::int32_t g_said_what[kMade];
COOP_LOCAL(g_laid, "this copy's own windows' layouts (coop-pal: each copy's language)");
COOP_LOCAL(g_said, "the windows this copy said were read (coop-pal)");
COOP_LOCAL(g_said_what, "the windows this copy said were read (coop-pal)");
std::int64_t g_cross_tick = -1;
bool         g_cross_held = false;
bool         g_cross_new = false;
COOP_LOCAL(g_cross_tick, "this copy's player's Cross, for its own window's pages (coop-pal)");
COOP_LOCAL(g_cross_held, "this copy's player's Cross, for its own window's pages (coop-pal)");
COOP_LOCAL(g_cross_new, "this copy's player's Cross, for its own window's pages (coop-pal)");

bool Neutral() {
    return MesLanguagesMany() && CoopWorldsLinkedTogether() && !Mutated("mes_window_shared");
}

std::int32_t SerialOf(const ClsMes *mes) {
    return (mes->unk_02C & kTagMask) == kTag ? mes->unk_02C & ~kTagMask : 0;
}

Made *Find(std::int32_t serial) {
    Made &m = g_made[serial % kMade];

    return serial != 0 && m.serial == serial ? &m : nullptr;
}

bool OwnCrossNew() {
    if (const std::int64_t tick = NetplayLinkTick(); tick != g_cross_tick) {
        InputPadState pad{};
        const bool    now = NetplayAgreedPad(LinkPlayer(), pad) && (pad.buttons & kInputCross) != 0;

        g_cross_tick = tick;
        g_cross_new = now && !g_cross_held;
        g_cross_held = now;
    }
    return g_cross_new;
}

// The copy that says a window was read: its player's, or (that player's body not in play here) the host's.
bool SaysFor(const Made &m) {
    const MaybePlayer own = LinkPlayer();

    if (!own.has()) {
        return false;
    }
    if (m.player >= 1 && m.player <= kMaxPlayers && PlayerBodyPlays(m.player)) {
        return own.get().slot() == PlayerSlot(m.player);
    }
    return own == kHost;
}

// This copy's window laid out in this copy's language (its own note, for its own drawing).
void NoteLaid(std::int32_t serial) {
    g_laid[serial % kMade] = Laid{serial, LanguageCode};
}

// mes laid out again from its message in this copy's language, its fade kept (MakeMesWin would turn a page or roll the bubble's
// wobble: MakeMesTexture alone, as MakeMesWin's new message does).
void LayOutAgain(ClsMes *mes) {
    const float fade = mes->fade;
    const s32   fade_in = mes->fade_in;
    const s32   made = mes->mes_made;

    mes->text_no = 0;
    mes->text_from = 0;
    mes->page_from = 0;
    mes->text_at = 0.0f;
    mes->MakeMesTexture(made);
    mes->fade = fade;
    mes->fade_in = fade_in;
}

// Its player's copy says where its own window stands (a = 1 at a page's end, 2 read to its end; b its page's start): the state the script
// reads on every copy from this tick, so the script turns pages and closes as retail's does in that player's language.
void ApplyShown(int player, const NetCommand &command, std::int64_t tick) {
    Made *m = Find(static_cast<std::int32_t>(command.c));

    if (command.a == 2) {
        std::fprintf(stderr, "coop-mestext: window %u read to its end on player %d's copy: shown at link tick %lld%s\n", command.c, player,
                     (long long) tick, m == nullptr ? " (gone)" : "");
    } else if (CoopDebug()) {
        std::fprintf(stderr, "coop-mestext: window %u at a page's end (from %u) on player %d's copy at link tick %lld\n", command.c,
                     (unsigned) command.b, player, (long long) tick);
    }
    if (m != nullptr && m->state != 2) {
        m->state = command.a;
    }
}

bool g_handler_set = false; // (the process's registrations, once each)
bool g_options_hooked = false;
COOP_LOCAL(g_handler_set, "this process's command handler, set once (coop-pal)");
COOP_LOCAL(g_options_hooked, "this process's Options hook, set once (coop-pal)");

void HandlerOnce() {
    if (!g_handler_set && NetplayHasPlayer()) {
        g_handler_set = true;
        NetplaySetCommandHandler(kCmdMesShown, ApplyShown);
    }
}

void ApplyBefore() {
    g_language_kept = LanguageCode;
}

void ApplyAfter() {
    if (!MesLanguagesMany()) {
        return;
    }
    const int sender = LanguageCode;

    // (DC_COOP_MUTATE=mes_lang_shared (twin): the state set's language kept as the sender's, as before; DC_COOP_MUTATE=mes_size_raw (twin): no file padded to its largest language)
    if (!Mutated("mes_lang_shared")) {
        LanguageCode = g_language_kept;
    }
    const int read = Mutated("mes_size_raw") ? 0 : ReadRegionsAgain();

    for (Laid &l : g_laid) {
        l = Laid{};
    }
    std::fill(std::begin(g_said), std::end(g_said), 0);
    std::fill(std::begin(g_said_what), std::end(g_said_what), 0);
    CoopDialogueForget();
    std::fprintf(stderr, "coop-mestext: after the state set: language %d (the set's %d), %d text regions read again in it\n", LanguageCode,
                 sender, read);
}
COOP_STATE("own language", .order = 345, .cls = state::Class::Local, .why = "each copy's own language and its text (coop-pal)",
           .before_apply = ApplyBefore, .keep_after = ApplyAfter);

} // namespace

bool MesLanguagesMany() {
    static const bool many = dc::data::DataLanguages().size() > 1;

    return many;
}

// A language chosen on the Options screen (the port's config hook, after its own LocalizeConfigChanged made it pending): linked, taken
// now on this copy alone, its text regions read again and its windows laid out again (MesWindow Revealed), so the port's own taking of
// it (the area loaded again in a town or the title, or at the next area's load) finds nothing pending: a load on one copy parts the copies.
static void LanguageChanged(const dc::platform::Config &before, const dc::platform::Config &after) {
    dc::localize::LocalizeConfigChanged(before, after); // (the port's own hook, whichever of the two runs first: pending once)
    if (!MesLanguagesMany() || !NetplayHasPlayer() || !dc::localize::LocalizeLanguagePending() || Mutated("mes_lang_shared")) {
        return;
    }
    const int was = LanguageCode;

    dc::localize::LocalizeApplyPendingLanguage();
    const int read = ReadRegionsAgain();

    for (Laid &l : g_laid) {
        l = Laid{};
    }
    CoopDialogueForget();
    std::fprintf(stderr, "coop-mestext: language %d -> %d on this copy alone (linked: no load), %d text regions read again\n", was,
                 LanguageCode, read);
}

void MesTextLoaded(const char *path, void *buffer, int *size) {
    if (!g_options_hooked) {
        g_options_hooked = true;
        dc::platform::ConfigAddChangeHook(LanguageChanged);
    }
    if (!MesLanguagesMany() || buffer == nullptr || size == nullptr || Mutated("mes_size_raw")) {
        return;
    }
    const std::string language_path = LanguagePath(path);

    if (language_path.empty()) {
        return;
    }
    const int largest = Largest(language_path);

    if (largest > *size) {
        std::memset(static_cast<unsigned char *>(buffer) + *size, 0, static_cast<std::size_t>(largest - *size));
        *size = largest;
    }
    Note(language_path, buffer, *size);
}

static void MesWindowMade(ClsMes *mes) {
    HandlerOnce();
    if (!Neutral()) {
        if (SerialOf(mes) != 0) {
            mes->unk_02C = 0x10; // (the constructor's)
        }
        return;
    }
    const std::int32_t serial = g_serial = g_serial % 0xFFFFFF + 1;
    Made              &m = g_made[serial % kMade];

    m = Made{serial, MessageOwnerNext(), 0}; // (the player it is said to: a fishing catch's its fisher (MessageBy), else CoopWorldsSpokenTo)
    mes->unk_02C = kTag | serial;
    NoteLaid(serial);
    if (CoopDebug()) {
        std::fprintf(stderr, "coop-mestext: window %d made (message %d, said to player %d, language %d)\n", serial, mes->mes_made, m.player,
                     LanguageCode);
    }
}

static int MesWindowState(ClsMes *mes) {
    const std::int32_t serial = SerialOf(mes);

    if (serial == 0 || !CoopWorldsLinkedTogether()) {
        return mes->State();
    }
    if (mes->fade <= 0.0f) {
        return CLSMES_CLOSED;
    }
    if (mes->fade < 1.0f) {
        return mes->fade_in != 0 ? CLSMES_FADE_IN : CLSMES_FADE_OUT;
    }
    const Made *m = Find(serial);

    return m == nullptr || m->state == 2 ? CLSMES_SHOWN : m->state == 1 ? CLSMES_PAGE_WAIT : CLSMES_REVEALING;
}

// (the script's page turn: its player's copy turns its own window's page by its Cross; the step's state goes on revealing, as retail's)
static bool MesWindowPagesOwn(ClsMes *mes) {
    if (SerialOf(mes) == 0 || !CoopWorldsLinkedTogether()) {
        return false;
    }
    if (Made *m = Find(SerialOf(mes)); m != nullptr && m->state == 1) {
        m->state = 0;
        if (SaysFor(*m)) {
            mes->GoNextPage(); // (its player's own window turns with the script, as retail's: its own copy alone, the window being each copy's)
        }
    }
    return true;
}

static void MesWindowRevealed(ClsMes *mes) {
    const std::int32_t serial = SerialOf(mes);

    if (serial == 0 || !CoopWorldsLinkedTogether() || mes->mes_made < 0) {
        return;
    }
    Laid &laid = g_laid[serial % kMade];

    if (laid.serial != serial || laid.language != LanguageCode) {
        LayOutAgain(mes);
        laid = Laid{serial, LanguageCode};
        std::fprintf(stderr, "coop-mestext: window %d laid out again in language %d (message %d)\n", serial, LanguageCode, mes->mes_made);
    }
    Made      *m = Find(serial);
    const bool sayer = m != nullptr && SaysFor(*m);

    // (a watcher's own page, by its own player's Cross; its player's copy turns its pages as the script does, MesWindowPagesOwn)
    if (!sayer && mes->waiting != 0 && OwnCrossNew()) {
        mes->GoNextPage();
    }
    const int          local = mes->State();
    const std::int32_t state = local == CLSMES_SHOWN ? 2 : local == CLSMES_PAGE_WAIT ? 1 : 0;
    const std::int32_t what = state | mes->page_from << 2;

    if (!sayer || m->state == 2 || state == 0 || (g_said[serial % kMade] == serial && g_said_what[serial % kMade] == what)) {
        return;
    }
    g_said[serial % kMade] = serial;
    g_said_what[serial % kMade] = what;
    NetCommand command;

    command.kind = kCmdMesShown;
    command.a = static_cast<std::uint8_t>(state);
    command.b = static_cast<std::uint16_t>(mes->page_from);
    command.c = static_cast<std::uint32_t>(serial);
    NetplayQueueCommand(command);
    if (state == 2) {
        std::fprintf(stderr, "coop-mestext: window %d (message %d) read to its end on this copy (language %d) at link tick %lld: said\n", serial,
                     mes->mes_made, LanguageCode, (long long) NetplayLinkTick());
    }
}

std::uint32_t MesWindowNeutralSum(const void *window) {
    const auto *mes = static_cast<const ClsMes *>(window);
    state::Fnv  sum;

    sum.Add(mes->mes_made), sum.Add(mes->fade), sum.Add(mes->fade_in), sum.Add(mes->unk_02C), sum.Add(mes->mes_no), sum.Add(mes->values);
    sum.Add(mes->value);
    return sum.value;
}

int MesWindow(ClsMes *mes, MesStep step) {
    if (mes == nullptr) {
        return 0;
    }
    switch (step) {
        case MesStep::Made:
            MesWindowMade(mes);
            return 0;
        case MesStep::State:
            return MesWindowState(mes);
        case MesStep::PagesOwn:
            return MesWindowPagesOwn(mes) ? 1 : 0;
        case MesStep::Revealed:
            MesWindowRevealed(mes);
            return 0;
    }
    return 0;
}

} // namespace coop
