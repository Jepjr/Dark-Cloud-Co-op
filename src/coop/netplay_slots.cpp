#include "coop/game_ns.hpp"
#include "coop/coop_state.hpp"
#include "coop/netplay_slots.hpp"

#include <cstdio>
#include <string>

#include "coop/coop.hpp"
#include "coop/coop_lobby.hpp"
#include "coop/netplay_test.hpp"
#include "platform/paths.hpp"
#include "save/save_slots.hpp"

namespace fs = std::filesystem;

std::string NetplaySlotsList() {
    std::string out;

    for (int file_no : dc::save::SaveSlotFiles()) {
        out += (out.empty() ? "" : " ") + std::to_string(file_no + 1);
    }

    return out.empty() ? "none" : out;
}

namespace {

// A profile name as a folder's name: letters, digits, space, '-' and '_' as they are, any other byte as %XX (so two names
// never share a folder and none climbs out of it).
std::string FolderName(const std::string &name) {
    std::string out;

    for (const unsigned char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_') {
            out += (char) c;
        } else {
            char hex[4];
            std::snprintf(hex, sizeof hex, "%%%02X", c);
            out += hex;
        }
    }
    return out;
}

} // namespace

bool NetplaySeatWindow() {
    static const bool seat = TestEnvInt("DC_NETPLAY_LOCAL_CLAIM", -1) >= 0 || TestEnvInt("DC_COOP_TEST_SEAT_WINDOW", 0) == 1;

    return seat;
}

fs::path NetplayOwnSlotsRoot() {
    COOP_LOCAL_FN(log) static std::string said;

    if (!NetplaySeatWindow() || NetplayMutated("seat_saves_shared")) {
        return {};
    }
    const std::string name = coop::lobby::OwnName();

    if (name.empty()) {
        return {};
    }
    // coop-panefolders: each seat's copy has a folder of its own now (local-pN), but a profile's saves stay in the seats' one shared
    // folder, local-p2 (where every seat kept them before), so a profile finds its saves whichever seat it takes.
    const fs::path here = PathsSaveRoot();
    const std::string folder = here.filename().string();
    const bool        seat_folder = folder.size() > 7 && folder.compare(0, 7, "local-p") == 0;
    const fs::path    root = (seat_folder ? here.parent_path() / "local-p2" : here) / "profiles" / FolderName(name) / "saves";

    if (said != name) {
        said = name;
        std::error_code error;
        fs::create_directories(root, error);
        std::fprintf(stderr, "coop-savelocal: this copy is a seat window on the host's PC: its saves are profile '%s''s own, in '%s'\n", name.c_str(),
                     root.string().c_str());
        std::fflush(stderr);
    }
    return root;
}
