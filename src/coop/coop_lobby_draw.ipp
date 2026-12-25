// coop_lobby.cpp's part: drawing. Included by coop_lobby.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- drawing ----

void Fill(int x, int y, int w, int h, Rgb c, int alpha) {
    spRGBA rgba = {c.r, c.g, c.b, (unsigned char) std::clamp(alpha, 0, 128)};

    set2DSpriteC4(GetVif1Packet(), CRect_i_(x, y, w, h), &rgba, &rgba, &rgba, &rgba);
}

void Frame(int x, int y, int w, int h, int thick, Rgb c, int alpha) {
    Fill(x, y, w, thick, c, alpha);
    Fill(x, y + h - thick, w, thick, c, alpha);
    Fill(x, y, thick, h, c, alpha);
    Fill(x + w - thick, y, thick, h, c, alpha);
}

void Text(const std::string &text, int x, int y, int alpha, float scale = 1.0f, dc::ui::Alignment align = dc::ui::Alignment::Left) {
    dc::ui::Label label(text, dc::ui::ColorWhite, align, true, scale);

    label.Draw(x, y, alpha);
}

void TextRgb(const std::string &text, int x, int y, Rgb c, int alpha, float scale = 1.0f, dc::ui::Alignment align = dc::ui::Alignment::Left) {
    dc::ui::Label label(text, dc::ui::ColorWhite, align, true, scale);

    label.SetCustomRgb(c.r, c.g, c.b);
    label.Draw(x, y, alpha);
}

void TextColour(const std::string &text, int x, int y, u32 colour, int alpha, float scale = 1.0f, dc::ui::Alignment align = dc::ui::Alignment::Left) {
    dc::ui::Label label(text, colour, align, true, scale);

    label.Draw(x, y, alpha);
}

constexpr Rgb kDim = {120, 124, 132};
constexpr Rgb kBlack = {0, 0, 0};

// The type sizes: names on boards and the header's words, the body, the small print (one grid: Jep's "unpolished", 10-31).
constexpr float kTitleSize = 0.9f;
constexpr float kBodySize = 0.62f;
constexpr float kSmallSize = 0.52f;

// The Items menu's stone board ("status": its character panel, 248 x 133 at 0, 80), drawn as a nine-slice so it takes any
// size: 16-texel corners, edges and middle taken from plain stretches of it (no icons). Chronicle's BlueStone plate until
// the pack is read, or if it is missing.
bool PlayingShown(); // (the in-game screen: its plates are Chronicle's own window, below)
std::string LayoutName(SplitLayout layout, const int players[kSplitMaxViews]);
bool        LayoutOffered();
void        LayoutPart(const std::string &part, int x, int y, int w, int h);
float       Fitting(const std::string &text, int x, int room, float from);

void Plate(int x, int y, int w, int h, int alpha) {
    // coop-ingamelobby part 2: in play the lobby's texture blocks hold the game's own textures (the boards' 0x39, option.pac's 2): the
    // in-game screen draws Chronicle's stone window, never the pre-game lobby's boards. DC_LOBBY_MUTATE=ingame_boards (twin): its boards.
    if (g.board_tex == nullptr || w < 32 || h < 32 || (PlayingShown() && !Mutated("ingame_boards"))) {
        dc::ui::Window::Draw(x, y, w, h, alpha, dc::ui::WindowPreset::BlueStone);
        return;
    }
    MenuTextureReload(kBoardBlock);
    setbilinear(1);
    constexpr int c = 16;                       // corner
    const int     sx[3] = {0, 120, 232};        // source columns: left corner, middle, right corner
    const int     sw[3] = {c, 100, c};
    const int     sy[3] = {80, 100, 197};       // source rows: top corner, middle, bottom corner
    const int     sh[3] = {c, 90, c};
    const int     dx[3] = {x, x + c, x + w - c};
    const int     dw[3] = {c, w - 2 * c, c};
    const int     dy[3] = {y, y + c, y + h - c};
    const int     dh[3] = {c, h - 2 * c, c};

    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            // (edges: the side strips from a plain stretch, x 0..16 at y 100..138 holds no icon)
            CRect_i_ src(sx[col], sy[row], sw[col], sh[row]);

            if (col == 0 && row == 1) {
                src = CRect_i_(0, 100, c, 38);
            }
            DrawMenu2DSprite(g.board_tex, CRect_i_(dx[col], dy[row], dw[col], dh[row]), src, alpha);
        }
    }
}

// A seat's badge: its number on a chip of its colour (the mock's round marks, square-cornered in the game's flat sprites).
void Badge(int s, int x, int y, int alpha) {
    const Rgb c = kSeatColour[s];

    Fill(x - 1, y - 1, 20, 20, {16, 20, 32}, alpha);
    Fill(x, y, 18, 18, c, alpha);
    TextRgb(std::to_string(s + 1), x + 9, y + 1, {20, 24, 36}, alpha, kBodySize, dc::ui::Alignment::Center);
}

// The dark message window (the game's help window, as the Options screen's).
void MessageWindow(int x, int y, int w, int h, int alpha) {
    if (PlayingShown() && !Mutated("ingame_boards")) {
        dc::ui::Window::Draw(x, y, w, h, alpha, dc::ui::WindowPreset::BlueStone); // (in play: see Plate)
        return;
    }
    if (!g.tex_ready) {
        return;
    }
    MenuTextureReload(kBlock);
    MenuHelpWinDraw(x, y, std::max(0.0f, (w - 48) / 16.0f), std::max(0.0f, (h - 44) / 16.0f), alpha);
}

// version-scheme (Jep 11-14: one numbering): the version, small and dim at the header's top right, on every lobby (host, guest,
// local), inside the lobby's own plate; said in the log once.
// The host's NAT code, or why there is none: STUN (an outside server) tells this PC its outside address and the code is made from it;
// with no answer in 10 s there will be none (no internet, or the STUN server blocked). Before: "..." for good, as if still coming.
std::string CodeWord() {
    const char *code = NetplayLobbyCode();

    if (code[0] != '\0') {
        return code;
    }
    return Mutated("status_old") || Seconds() <= 10.0 ? "..." : "unavailable";
}

void DrawVersion(int alpha) {
    COOP_LOCAL_FN(log) static bool said = false;

    if (!said) {
        said = true;
        std::fprintf(stderr, "lobby: version shown %s\n", NetplayHelloRelease());
    }
    TextRgb(NetplayHelloRelease(), kLeft + kSeats * kPitch - 18, ConnOld() ? kHeaderY + 6 : PanelY() + 6, kDim, alpha, kSmallSize, dc::ui::Alignment::Right);
}

void DrawPanel(int alpha);

void DrawHeader(int alpha) {
    if (!ConnOld()) {
        DrawPanel(alpha);
        return;
    }
    Plate(kLeft, kHeaderY, kSeats * kPitch - 4, kHeaderH, alpha);
    DrawVersion(alpha);
    if (g.guest) {
        // A guest's header: whose game, linked and its round trip; never how it got in (Jep).
        TextColour(SeatName(0) + "'s game", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
        const char *linked = Mutated("status_old") ? "linked" : "connected";
        Text(g.rtt_ms >= 0 ? linked + std::string(", ") + std::to_string(g.rtt_ms) + " ms" : linked, kLeft + 280, kHeaderY + 11, alpha, kBodySize);
        RowSaid("guest-link", g.rtt_ms >= 0 ? linked + std::string(", N ms") : linked, kLeft + 280, kBodySize, kLeft + kSeats * kPitch - 4 - 10);
        Text(g.starting ? "The host is starting the game..." : "Waiting for the host to start", kLeft + 18, kHeaderY + 34, alpha, kBodySize);
        return;
    }
    if (g.local_only) {
        TextColour("Local game", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
        Text("Everyone plays on this PC", kLeft + 18, kHeaderY + 34, alpha, kBodySize);
        return;
    }
    // The outside address and the code (plan 4.2: "IP", never the LAN address unless Square shows it for a LAN party).
    int         wan_port = 0;
    const char *wan = NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp = NetUpnpOutside(upnp_port);
    const bool  by_upnp = upnp[0] != '\0' && NetUpnpPublic();
    const char *code = NetplayLobbyCode();
    std::string address;
    // coop-consent (Jep, 2026-11-02): the outside IP only once its player shows it (R1, ToggleIp); the NAT code stays
    // (Jep: "leave that one"). DC_CONSENT_MUTATE=ip_shown (the twin): shown from the start, as before.
    const bool  ip_shown = g.ip_shown || TestEnvIs("DC_CONSENT_MUTATE", "ip_shown");
    const char *kind = "address";

    if (g.lan_shown) {
        address = std::string(NetSocketLocalAddress()) + " : " + std::to_string(NetplayLobbyPort());
    } else if (!ip_shown) {
        address = "hidden";
        kind = "hidden";
    } else if (by_upnp) {
        address = std::string(upnp) + " : " + std::to_string(upnp_port);
    } else if (wan[0] != '\0') {
        address = std::string(wan) + " : " + std::to_string(wan_port);
    } else {
        address = Seconds() > 10.0 ? "unknown" : "checking...";
        kind = Seconds() > 10.0 ? "unknown" : "checking";
    }
    // (what the header draws, never the address itself: a log may go to the partner, partner-log.txt)
    COOP_LOCAL_FN(log) static std::string said;

    if (said != kind) {
        said = kind;
        std::fprintf(stderr, "lobby: header IP: %s\n", kind);
    }
    // One baseline: the word, then each label small and its value in gold.
    TextColour("Hosting", kLeft + 18, kHeaderY + 8, dc::ui::ColorGold, alpha, kTitleSize);
    Text(g.lan_shown ? "LAN" : "IP", kLeft + 150, kHeaderY + 12, alpha, kSmallSize);
    if (std::strcmp(kind, "hidden") == 0) {
        Text(address, kLeft + 176, kHeaderY + 10, alpha, kBodySize);
    } else {
        TextColour(address, kLeft + 176, kHeaderY + 10, dc::ui::ColorGold, alpha, kBodySize);
    }
    // "NAT code", the same words Join's way uses (Jep, 2026-10-31).
    Text("NAT code", kLeft + 340, kHeaderY + 12, alpha, kSmallSize);
    TextColour(CodeWord(), kLeft + 396, kHeaderY + 10, dc::ui::ColorGold, alpha, kBodySize);
    RowSaid("code", code[0] != '\0' ? "(a code)" : CodeWord(), kLeft + 396, kBodySize, kLeft + kSeats * kPitch - 4 - 10);
    RowSaid("ip", std::string(g.lan_shown ? "LAN " : "IP ") + kind, kLeft + 150, kSmallSize, kLeft + 340);
    if (NetSteamListening() && Mutated("status_old")) {
        TextColour("Steam: listening", kLeft + 396, kHeaderY + 34, dc::ui::ColorYellow, alpha, kSmallSize);
    }
    // coop-steamsetup (Jep, 2026-11-03): what Steam joins need, checked only (steam_check.hpp); the Friend's NAT code entry
    // takes this line while open.
    if (!g.code_open) {
        const steamcheck::State &steam = steamcheck::Get();

        const std::string line = Mutated("status_old") ? steamcheck::Line() : SteamHeaderLine();
        const Invites     invites = SteamInvites();
        const bool        good = Mutated("status_old") ? steam.Ready() : invites == Invites::On || invites == Invites::Paused || (invites == Invites::Off && steam.Ready());

        TextColour(line, kLeft + 18, kHeaderY + 35, good ? dc::ui::ColorGold : dc::ui::ColorYellow, alpha, kSmallSize);
        RowSaid("steam", line, kLeft + 18, kSmallSize, kLeft + kSeats * kPitch - 4 - 10);
    }
    // The friend's NAT code (plan 4.3a) only while its entry is open (Jep, 2026-10-31: visible only when selected).
    if (g.code_open) {
        Text("Friend's NAT code", kLeft + 18, kHeaderY + 35, alpha, kSmallSize);
        TextColour(FriendLine(), kLeft + 130, kHeaderY + 33, dc::ui::ColorYellow, alpha, kBodySize);
    }
}

// ---- coop-connpanel: the Connection panel (DrawPanel), its words

// The router's two lines (Jep 11-21): what was found about the port, then what friends can do. "Not reachable" only where it was
// detected closed (the router changed the port and nothing opened it, the ISP's NAT, a router in front); unknown never.
std::pair<std::string, std::string> RouterLines(const Check &port, const Check &upnp) {
    const std::string &st = port.state;
    const std::string  forward = "Port forward, use NAT code, or use Steam";
    const std::string  either = "Friends can join by address or NAT code";
    const std::string  why = upnp.state == "off" ? "UPnP off" : "UPnP failed";

    if (st == "open (proven)") return {"Port reachable (a friend got in)", either};
    if (st == "open (likely)") {
        if (port.from == "UPnP mapped") return {"Port reachable (UPnP opened it)", either};
        if (port.from.rfind("UPnP", 0) == 0) return {"Port reachable (forwarded)", either};
        return {"Port may be reachable (not proven yet)", "Try address or NAT code, or use Steam"};
    }
    if (st == "closed (carrier NAT)") {
        if (port.from.rfind("STUN", 0) == 0) return {"Port not reachable (your ISP's NAT)", "Use NAT code, or use Steam"};
        return {"Port not reachable (a router in front)", forward};
    }
    if (st == "closed") return {"Port not reachable (" + why + ")", forward};
    if (st == "unknown (port changed)") {
        if (upnp.state == "off") return {"Port not reachable (UPnP off)", forward}; // (the port changed and nothing asked to open it)
        return {"Checking your router...", ""};
    }
    if (st == "unknown (no STUN answer)") return {"Port unknown (no internet answer)", "Use Steam"};
    return {"Checking your port...", ""};
}

// The STEAM cell's value: what Steam is doing for invites, or (off) whether it could.
std::string SteamValue() {
    if (Mutated("status_old")) {
        return g.steam_asked ? "on" : g.steam_waiting ? "starting..." : "off"; // (the twin: the lobby's own flags, as before)
    }
    switch (SteamInvites()) {
        case Invites::On: return "on - friends can join";
        case Invites::Opening: return "opening...";
        case Invites::Paused: return "paused - game full";
        case Invites::Full: return "off - game full";
        case Invites::Setup: return "can't start (run Set up Steam.bat)";
        case Invites::OpenSteam: return "waiting - open Steam";
        case Invites::Waiting: return "waiting for Steam";
        case Invites::Off: break;
    }
    const steamcheck::State &steam = steamcheck::Get();
    return steam.Ready() ? "off" : !steam.lib ? "off (run Set up Steam.bat)" : "off (Steam not running)";
}

// The FRIEND'S CODE cell's value: the code taken and how its join goes; nothing until one is taken (its window takes the typing).
std::string FriendValue() {
    if (g.friend_code.empty()) {
        return "";
    }
    for (int s = 1; s < kSeats; s++) {
        if (g.seats[s].present && !g.seats[s].local) {
            return CodeShow(g.friend_code) + "  joined";
        }
    }
    long long   sent = 0, heard = 0;
    const char *last_from = "";
    std::string friend_ip = NetplayLobbyFriend();
    NetSocketUdpCounts(sent, heard, last_from);
    friend_ip = friend_ip.substr(0, friend_ip.rfind(':'));
    if (last_from != nullptr && !friend_ip.empty() && std::string(last_from).rfind(friend_ip, 0) == 0) {
        return CodeShow(g.friend_code) + "  answered";
    }
    const long long secs = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - g.friend_at).count();
    return CodeShow(g.friend_code) + "  connecting... " + std::to_string(secs) + " s";
}

// The largest of the small sizes at which text fits between x and room.
float Fitting(const std::string &text, int x, int room, float from) {
    float size = from;
    for (const float tried : {from, 0.48f, 0.44f, 0.40f}) {
        size = tried;
        if (x + WordWidth(text, tried) <= room) {
            break;
        }
    }
    return size;
}

// The screen's parts as drawn (coop-connpanel's in-game = pre-game check): "lobby: layout <screen>: <part> x,y wxh; ..." once a change.
std::string g_layout_parts;
COOP_LOCAL(g_layout_parts, "this copy's lobby screen and its join picks (before the link: each copy's own)");
void LayoutPart(const std::string &part, int x, int y, int w, int h) {
    g_layout_parts += part + " " + std::to_string(x) + "," + std::to_string(y) + " " + std::to_string(w) + "x" + std::to_string(h) + "; ";
}
void LayoutSaid(const char *screen) {
    COOP_LOCAL_FN(log) static std::string said[2];
    std::string &last = said[std::strcmp(screen, "in-game") == 0 ? 1 : 0];
    if (last != g_layout_parts) {
        last = g_layout_parts;
        std::fprintf(stderr, "lobby: layout %s: %s\n", screen, g_layout_parts.c_str());
    }
    g_layout_parts.clear();
}

int WordWidth(const std::string &text, float scale);

// coop-v03pt2-lobby: a header's text rows against its plate, by numbers (DC_LOBBY_TEST_ROWS=1): "lobby: rows <screen>: <row> Y0..Y1; ...
// (box T..B[, PAST IT])", once a change. A row's letters span the label's cap line (ui text.cpp Label::Draw: y + 3 + (14.5 - cap) / 2)
// to its descenders (a third of the cap height below it).
struct RowAt {
    const char *name;
    int         y;
    float       scale;
};
void RowsSaid(const char *screen, std::initializer_list<RowAt> rows, int top, int bottom) {
    static const bool                         on = TestEnvOn("DC_LOBBY_TEST_ROWS");
    COOP_LOCAL_FN(log) static std::map<std::string, std::string> said;
    if (!on) {
        return;
    }
    std::string line;
    bool        past = false;
    char        part[96];
    for (const RowAt &row : rows) {
        const float cap = 14.5f * row.scale;
        const int   y0 = static_cast<int>(std::floor(row.y + 3.0f + (14.5f - cap) * 0.5f));
        const int   y1 = static_cast<int>(std::ceil(y0 + cap * 4.0f / 3.0f));
        past = past || y0 < top || y1 > bottom;
        std::snprintf(part, sizeof part, "%s %d..%d; ", row.name, y0, y1);
        line += part;
    }
    std::snprintf(part, sizeof part, "(box %d..%d%s)", top, bottom, past ? ", PAST IT" : "");
    line += part;
    if (said[screen] != line) {
        said[screen] = line;
        std::fprintf(stderr, "lobby: rows %s: %s\n", screen, line.c_str());
    }
}

void DrawPanel(int alpha) {
    const int kTop = PanelY();
    const int right = kLeft + kSeats * kPitch - 4 - 10;
    Plate(kLeft, kTop, kSeats * kPitch - 4, PanelH(), alpha);
    LayoutPart("panel", kLeft, kTop, kSeats * kPitch - 4, PanelH());
    DrawVersion(alpha);
    if (g.guest) {
        // A guest's: whose game; its link and round trip; what it waits on. Never how it got in (Jep).
        // coop-v03pt2-lobby (Jep's v0.3 playtest 2, 11-30, report 18: the guest's third line, "Waiting for the host to start", ran
        // under the panel's foot over the seat cards): its rows as the host's (the title, the cells' row, the router's row), each
        // inside the panel. DC_LOBBY_MUTATE=guest_rows_old (twin): the rows as before (LINK at +34, the wait line at +52).
        const bool        old_rows = Mutated("guest_rows_old");
        const int         link_y = old_rows ? kTop + 33 : kTop + 22, wait_y = old_rows ? kTop + 52 : kTop + 38;
        // coop-lobbycards4 (the README clips, 12-03: "The host is starting the game..." in play): g.starting, set as the host starts (or his
        // game takes this card), stays set for the game it led to, so in play it says nothing. DC_LOBBY_MUTATE=starting_in_play (twin): first.
        const bool        playing = PlayingShown() && !(g.starting && Mutated("starting_in_play"));
        const std::string wait = playing ? "Playing" : g.starting ? "The host is starting the game..." : "Waiting for the host to start";
        TextColour(SeatName(0) + "'s game", kLeft + 18, kTop + 4, dc::ui::ColorGold, alpha, kTitleSize);
        Text("LINK", kLeft + 18, link_y + 1, alpha, kSmallSize);
        const std::string link = g.rtt_ms >= 0 ? "connected, " + std::to_string(g.rtt_ms) + " ms" : "connected";
        Text(link, kLeft + 110, link_y, alpha, kBodySize);
        RowSaid("guest-link", g.rtt_ms >= 0 ? "connected, N ms" : link, kLeft + 110, kBodySize, right);
        Text(wait, kLeft + 18, wait_y, alpha, kBodySize);
        RowSaid("guest-wait", wait, kLeft + 18, kBodySize, right);
        RowsSaid("guest", {{"title", kTop + 4, kTitleSize}, {"link", link_y, kBodySize}, {"wait", wait_y, kBodySize}}, kTop, kTop + PanelH());
        LayoutPart("link", kLeft + 18, link_y + 1, 0, 0);
        return;
    }
    if (g.local_only || coop::LinkPlayer().joiner()) {
        const std::string line = g.local_only ? "Everyone plays on this PC" : "The host's network settings are on the host's screen";
        TextColour(g.local_only ? "Local game" : "MULTIPLAYER", kLeft + 18, kTop + 4, dc::ui::ColorGold, alpha, kTitleSize);
        Text(line, kLeft + 18, kTop + 40, alpha, kBodySize);
        RowSaid(g.local_only ? "local-line" : "seat-line", line, kLeft + 18, kBodySize, right);
        RowsSaid(g.local_only ? "local" : "seat", {{"title", kTop + 4, kTitleSize}, {"line", kTop + 40, kBodySize}}, kTop, kTop + PanelH());
        return;
    }
    // the title row: Hosting, the NAT code (hyphenated), the version (DrawVersion)
    TextColour("Hosting", kLeft + 18, kTop + 4, dc::ui::ColorGold, alpha, kTitleSize);
    Text("NAT code", kLeft + 130, kTop + 9, alpha, kSmallSize);
    const char       *code = NetplayLobbyCode();
    const std::string code_shown = code[0] != '\0' ? CodeShow(code) : CodeWord();
    TextColour(code_shown, kLeft + 182, kTop + 7, dc::ui::ColorGold, alpha, kBodySize);
    // (the row as drawn, its letters hidden: one hyphen between two groups of letters, or the code as it came)
    RowSaid("code", code[0] != '\0' ? CodeShape(code_shown) : code_shown, kLeft + 182, kBodySize, right);
    LayoutPart("code", kLeft + 182, kTop + 7, 0, 0);

    // the cells
    int         wan_port = 0;
    const char *wan = NetSocketWan(wan_port);
    int         upnp_port = 0;
    const char *upnp = NetUpnpOutside(upnp_port);
    const bool  ip_shown = g.ip_shown || TestEnvIs("DC_CONSENT_MUTATE", "ip_shown");
    std::string address;
    const char *kind = "address";
    if (g.lan_shown) {
        address = std::string(NetSocketLocalAddress()) + " : " + std::to_string(NetplayLobbyPort());
    } else if (!ip_shown) {
        address = "hidden";
        kind = "hidden";
    } else if (upnp[0] != '\0' && NetUpnpPublic()) {
        address = std::string(upnp) + " : " + std::to_string(upnp_port);
    } else if (wan[0] != '\0') {
        address = std::string(wan) + " : " + std::to_string(wan_port);
    } else {
        address = Seconds() > 10.0 ? "unknown" : "checking...";
        kind = Seconds() > 10.0 ? "unknown" : "checking";
    }
    COOP_LOCAL_FN(log) static std::string said;
    if (said != kind) {
        said = kind;
        std::fprintf(stderr, "lobby: header IP: %s\n", kind);
    }
    for (int i = 0; i < ConnCellCount(); i++) {
        const ConnCell &cell = kConnCells[i];
        const int       x = kLeft + 18 + cell.col * 252;
        const int       y = kTop + 25 + cell.row * 15;
        const bool      on = g.conn == i;
        const int       value_x = x + (cell.what == Conn::Friend ? 92 : 50);
        std::string     value = cell.what == Conn::Ip ? address : cell.what == Conn::Steam ? SteamValue() : FriendValue();
        if (on) {
            Fill(x - 6, y - 1, 246, 15, kDim, 0x30);
        }
        TextColour(cell.what == Conn::Ip && g.lan_shown ? "LAN" : cell.label, x, y + 1, on ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, kSmallSize);
        const float size = Fitting(value, value_x, x + 240, kSmallSize);
        if (cell.what == Conn::Steam) {
            const Invites now = SteamInvites();
            TextColour(value, value_x, y + 1, now == Invites::On || now == Invites::Paused ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, size);
        } else if (cell.what == Conn::Ip && std::strcmp(kind, "hidden") != 0) {
            TextColour(value, value_x, y + 1, dc::ui::ColorGold, alpha, size);
        } else {
            Text(value, value_x, y + 1, alpha, size);
        }
        RowSaid((std::string("panel ") + cell.label).c_str(), cell.what == Conn::Ip ? std::string("IP ") + kind : value, value_x, size, x + 240);
        LayoutPart(cell.label, x, y, 246, 15);
    }
    // the router's two lines, read only
    const Check port = PortCheck();
    const Check upnp_check = UpnpCheck();
    const auto  lines = RouterLines(port, upnp_check);
    const int   y = kTop + 25 + ConnRows() * 15;
    Text("ROUTER", kLeft + 18, y + 1, alpha, kSmallSize);
    const int   x1 = kLeft + 70;
    const float s1 = Fitting(lines.first, x1, x1 + 210, kSmallSize);
    Text(lines.first, x1, y + 1, alpha, s1);
    const int   x2 = x1 + WordWidth(lines.first, s1) + 14;
    const float s2 = Fitting(lines.second, x2, right, kSmallSize);
    TextRgb(lines.second, x2, y + 1, kDim, alpha, s2);
    RowsSaid("host", {{"title", kTop + 4, kTitleSize}, {"cells", kTop + 26, kSmallSize}, {"router", y + 1, std::min(s1, s2)}}, kTop, kTop + PanelH());
    RowSaid("router", lines.first, x1, s1, x1 + 210);
    RowSaid("friends", lines.second, x2, s2, right);
    LayoutPart("router", kLeft + 18, y, 0, 0);
}

// The friend's code window (Jep 11-21: no permanent row; a window of its own, opened from the panel): the code as typed or pasted,
// hyphenated for reading.
void DrawCodePopup(int alpha) {
    if (!g.code_open || ConnOld()) {
        return;
    }
    constexpr int kX = 170, kY = 150, kW = 300, kH = 96;
    Fill(-64, 0, 768, 480, kBlack, 0x30);
    MessageWindow(kX, kY, kW, kH, alpha);
    MenuTextureReload(0x1A);
    TextColour("FRIEND'S CODE", kX + 18, kY + 12, dc::ui::ColorGold, alpha, kBodySize);
    const std::string shown = CodeShow(g.code_text) + "_";
    TextColour(shown, kX + 18, kY + 34, dc::ui::ColorYellow, alpha, kTitleSize);
    Text("Type or paste (Ctrl+V) the code your friend sees", kX + 18, kY + 66, alpha, Fitting("Type or paste (Ctrl+V) the code your friend sees", kX + 18, kX + kW - 12, kSmallSize));
    RowSaid("popup", shown, kX + 18, kTitleSize, kX + kW - 12);
}

// coop-seatcard: a word's width as drawn (its letters' own: a Label never narrows them).
int WordWidth(const std::string &text, float scale) {
    dc::ui::Label label(text, dc::ui::ColorWhite, dc::ui::Alignment::Left, true, scale);
    return label.GetWidth();
}

struct CardWord {
    std::string text;
    int         x;
    float       scale;
};

// (DC_LOBBY_TEST_CARD_WORDS=1: each seat card's words as drawn, once a change: "lobby: seat card S: 'W' at X..X2 (size Z); ... card X..X2")
void CardWordsSaid(int s, const std::vector<CardWord> &words, int x) {
    static const bool on = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1");
    COOP_LOCAL_FN(log) static std::string said[kSeats];
    if (!on) {
        return;
    }
    std::string line;
    for (const CardWord &word : words) {
        char part[128];
        std::snprintf(part, sizeof part, "'%s' at %d..%d (size %.2f); ", word.text.c_str(), word.x, word.x + WordWidth(word.text, word.scale), word.scale);
        line += part;
    }
    line += "card " + std::to_string(x) + ".." + std::to_string(x + kColumn);
    if (said[s] != line) {
        said[s] = line;
        std::fprintf(stderr, "lobby: seat card %d: %s\n", s + 1, line.c_str());
    }
}

// coop-ingamelobby part 2: the lobby's screen shown in play (PlayingDraw); a seat's line as the in-game screen says it ("P2  A  (split
// screen)"), and the test hook's line for it (DC_LOBBY_TEST_SEAT_KINDS=1, once a change).
std::string SeatWhere(int s);

std::string SeatLine(int s) {
    const Seat &seat = g.seats[s];
    return "P" + std::to_string(s + 1) + "  " + (seat.name.empty() ? std::string("Player ") + std::to_string(s + 1) : seat.name) + "  (" + SeatWhere(s) + ")";
}

void SeatKindSaid(int s) {
    static const bool  on = TestEnvIs("DC_LOBBY_TEST_SEAT_KINDS", "1");
    COOP_LOCAL_FN(log) static std::string shown[kSeats];
    const std::string  line = SeatLine(s);
    if (on && shown[s] != line) {
        shown[s] = line;
        std::fprintf(stderr, "lobby: in-game: seat %d drawn as '%s' (player %d's copy)\n", s + 1, line.c_str(), coop::OwnPlayer().or_host().n());
    }
}

void SeatCardSaid(int s, const std::string &what); // (coop-cardframes, below)

constexpr int kSeatRim = 6; // (a seat box's bevelled edge: its words end before it)

void DrawSeat(int s, int alpha) {
    const Seat &seat = g.seats[s];
    const int   x = kLeft + s * kPitch;
    const int   a = alpha;

    Plate(x, kSeatY, kColumn, kSeatH, a);
    Badge(s, x + 8, kSeatY + 15, a);
    // Open, then Connected / press Start to join, then the player's profile (Jep's playtest, 2026-10-31). Every seat can be
    // joined (no "later": the link's capacity is the host's to grow, never the player's to see).
    if (!seat.present) {
        Text("Open", x + 32, kSeatY + 18, alpha * 3 / 4, kBodySize);
        return;
    }
    if (!seat.active && !PlayingShown()) { // (in play a present seat is a player in the game: its name and connection, below)
        Text("Connected", x + 32, kSeatY + 9, alpha, kBodySize);
        TextColour("press Start", x + 30, kSeatY + 28, dc::ui::ColorYellow, alpha, 0.46f);
        return;
    }
    if (seat.screen_ask) {
        // A player on this PC: which screen (on this PC only; its controller answers).
        // coop-seatcard (the developer 11-20): "Split Screen" and "Multiwindow", the pick in yellow, each at its letters' own width inside the
        // card (the largest of the card's sizes both fit at); no controller number (the developer: the P# badge and the seat's colour say who
        // is who; the controller's own mapping is unchanged). DC_LOBBY_MUTATE=seat_card_old (twin): "Controller N" over "Split" /
        // "Multi screen", as before (the controller's words ran past the card).
        if (Mutated("seat_card_old")) {
            Text("Controller " + std::to_string(seat.pad + 1), x + 28, kSeatY + 4, alpha, 0.56f);
            TextColour("Split", x + 28, kSeatY + 18, seat.screen_multi ? dc::ui::ColorWhite : dc::ui::ColorYellow, alpha, 0.56f);
            TextColour("Multi", x + 28, kSeatY + 32, seat.screen_multi ? dc::ui::ColorYellow : dc::ui::ColorWhite, alpha, 0.56f);
            Text("screen", x + 58, kSeatY + 25, alpha * 2 / 3, 0.56f);
            CardWordsSaid(s, {{"Controller " + std::to_string(seat.pad + 1), x + 28, 0.56f}, {"Split", x + 28, 0.56f}, {"Multi", x + 28, 0.56f}, {"screen", x + 58, 0.56f}}, x);
            return;
        }
        constexpr int kWordX = 28;
        float         size = 0.56f;
        for (const float tried : {0.56f, 0.52f, 0.48f}) {
            size = tried;
            if (WordWidth("Split Screen", tried) <= kColumn - kWordX - 3 && WordWidth("Multiwindow", tried) <= kColumn - kWordX - 3) {
                break;
            }
        }
        if (!Mutated("seat_words_edge")) { // (inside the plate's bevel, as the in-game words below)
            const int room = x + kColumn - kSeatRim;
            size = std::min(Fitting("Split Screen", x + kWordX, room, size), Fitting("Multiwindow", x + kWordX, room, size));
        }
        // (coop-v03pt2-g13: no pane left on this PC's window: Split Screen dim, as the lobby's closed seats)
        const bool split_room = SplitRoomFor(s);
        TextColour("Split Screen", x + kWordX, kSeatY + 9, seat.screen_multi ? dc::ui::ColorWhite : dc::ui::ColorYellow, split_room ? alpha : alpha / 3, size);
        TextColour("Multiwindow", x + kWordX, kSeatY + 27, seat.screen_multi ? dc::ui::ColorYellow : dc::ui::ColorWhite, alpha, size);
        CardWordsSaid(s, {{"Split Screen", x + kWordX, size}, {"Multiwindow", x + kWordX, size}}, x);
        return;
    }
    if (seat.awaiting_copy) {
        Text(SeatName(s), x + 28, kSeatY + 7, alpha, 0.56f);
        Text("window...", x + 28, kSeatY + 25, alpha, 0.56f);
        return;
    }
    if (seat.naming && !seat.leaving) {
        // The profile ask, on that player's own copy only (the host's copy for every player on this PC); others see
        // "naming..." (plan 4.10).
        if (s != g.me && !(seat.local && !g.guest)) {
            // Another copy's card as that copy shows it (coop-lobbyleave); "naming..." until its first message says.
            if (seat.shown.empty() && !seat.shown_typing) {
                Text("naming...", x + 28, kSeatY + 16, alpha, 0.56f);
            } else if (seat.shown_typing) {
                Text("Name:", x + 28, kSeatY + 7, alpha, 0.56f);
                TextColour(seat.shown + "_", x + 28, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
            } else {
                Text("Profile:", x + 28, kSeatY + 7, alpha, 0.56f);
                TextColour("< " + seat.shown + " >", x + 24, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
            }
            return;
        }
        if (seat.typing) {
            Text("Name:", x + 28, kSeatY + 7, alpha, 0.56f);
            TextColour(seat.entry + "_", x + 28, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
            return;
        }
        const std::vector<std::string> names = g.guest ? g.guest_profiles : FreeProfiles(s);
        const std::string              shown = seat.profile < (int) names.size() ? names[seat.profile] : "New";

        Text("Profile:", x + 28, kSeatY + 7, alpha, 0.56f);
        TextColour("< " + shown + " >", x + 24, kSeatY + 25, dc::ui::ColorYellow, alpha, 0.56f);
        return;
    }
    if (seat.leaving) {
        // The leave question takes the whole card (Jep, 21:19Z).
        Text("Leave?", x + 28, kSeatY + 7, alpha, 0.56f);
        TextColour("Yes", x + 28, kSeatY + 25, seat.leave_yes ? dc::ui::ColorYellow : dc::ui::ColorWhite, seat.leave_yes ? alpha : alpha * 2 / 3, 0.56f);
        TextColour("No", x + 58, kSeatY + 25, seat.leave_yes ? dc::ui::ColorWhite : dc::ui::ColorYellow, seat.leave_yes ? alpha * 2 / 3 : alpha, 0.56f);
        return;
    }
    if (PlayingShown()) {
        SeatKindSaid(s);
        Text(SeatName(s), x + 28, kSeatY + 7, alpha, kBodySize);
        const std::string where = SeatWhere(s);
        // coop-lobbycards5 (the README clips, 12-03: "split screen" ran onto the box's edge): inside the plate's bevel, kSeatRim.
        // DC_LOBBY_MUTATE=seat_words_edge (twin): up to its edge, as before.
        float size = kSmallSize;
        if (!Mutated("seat_words_edge")) {
            size = Fitting(where, x + 28, x + kColumn - kSeatRim, kSmallSize);
        } else {
            for (const float tried : {kSmallSize, 0.48f, 0.44f}) {
                size = tried;
                if (WordWidth(where, tried) <= kColumn - 28 - 3) {
                    break;
                }
            }
        }
        TextRgb(where, x + 28, kSeatY + 27, kSeatColour[s], alpha, size);
        CardWordsSaid(s, {{SeatName(s), x + 28, kBodySize}, {where, x + 28, size}}, x);
        return;
    }
    Text(SeatName(s), x + 32, kSeatY + 9, alpha, kBodySize);
    if (seat.pick >= 0) {
        // coop-cardframes: the card below says "Locked in"; the seat card says it no more (twin card_frames_old: both, as before)
        if (Mutated("card_frames_old")) {
            TextRgb("LOCKED IN", x + 32, kSeatY + 27, kSeatColour[s], alpha, kSmallSize);
            SeatCardSaid(s, "'LOCKED IN'");
        } else {
            SeatCardSaid(s, "");
        }
    } else {
        Text("choosing", x + 32, kSeatY + 27, alpha * 3 / 4, kSmallSize);
    }
}

// The slots (Jep, 2026-11-01 17:16Z): board s is seat s's own, showing the member its player has on it (Left / Right change
// who), never all six at once. A slot's state: the member not yet in the story a silhouette, a member another seat has
// locked darkened, else bright in full colour; locked, the same brightness with the model run by its player (plan 4.9).
// The card is drawn in game every frame, so a change of state eases (CardShade) instead of snapping. A seat not present
// or not lit has an empty slot.
enum class Card { Selected, Darkened, Silhouette };

const char *CardName(Card card) {
    return card == Card::Selected ? "bright" : card == Card::Darkened ? "darkened" : "a silhouette";
}

// The member slot s shows, -1 none (an empty seat, or one not lit yet).
int SlotMember(int s) {
    const Seat &seat = g.seats[s];

    if (!seat.present || !seat.active) {
        return -1;
    }
    return seat.pick >= 0 ? seat.pick : seat.hover;
}

Card CardOf(int s) {
    const int member = SlotMember(s);
    const int by = LockedBy(member);

    if (!IsUsable(member)) {
        return Card::Silhouette;
    }
    return by >= 0 && by != s ? Card::Darkened : Card::Selected;
}

// The coop-lobbymodels SetShade switch (defined with it in coop_lobby_models.hpp).
#ifndef DC_LOBBY_MODELS_SHADE
#define DC_LOBBY_MODELS_SHADE 0
#endif

// This frame's brightness of slot s's card (kCardDark .. 1), eased a fifth of the way to its state's each frame (about a
// quarter second).Logged once per
// change of member or state ("lobby: slot N <member> <state>"), and once more when the ease settles.
constexpr float kCardDark = 0.45f;

float CardShade(int s) {
    const int   member = SlotMember(s);
    const Card  card = CardOf(s);
    const float target = card == Card::Selected ? 1.0f : kCardDark;
    float      &shade = g.card_shade[s];
    const bool  locked = g.seats[s].pick == member;
    const int   key = (member * 4 + (int) card) * 2 + (locked ? 1 : 0); // (a lock is a new state too: its line says so)

    if (g.card_state[s] != key) {
        g.card_state[s] = key;
        g.card_since[s] = g.frames;
        g.card_settled[s] = false;
        std::fprintf(stderr, "lobby: slot %d %s %s%s\n", s + 1, kMembers[member], CardName(card), locked ? " (locked in)" : "");
    }
    shade += (target - shade) * 0.2f;
    if (std::abs(target - shade) < 0.01f) {
        shade = target;
        if (!g.card_settled[s]) {
            g.card_settled[s] = true;
            std::fprintf(stderr, "lobby: slot %d settled at %.2f after %d frames\n", s + 1, shade, g.frames - g.card_since[s]);
        }
    }
    return shade;
}

void DrawSlotFace(int s, int member, int alpha, bool step);

// One slot's board: its face, then its state's darkness over the whole card (plate, well, model and words alike). step: the
// first slot this frame to show its member (a second draws the model as it stands).
void DrawSlot(int s, int alpha, bool step) {
    const int member = SlotMember(s);
    const int x = kLeft + s * kPitch;

    if (member < 0) {
        // An empty seat: the board dimmed, its well empty.
        const dc::ui::Rect well(x + kWellInset, kBoardY + kWellTop, kColumn - 2 * kWellInset, kWellH);

        if (g.card_state[s] != -2) {
            g.card_state[s] = -2;
            g.card_shade[s] = kCardDark;
            std::fprintf(stderr, "lobby: slot %d empty\n", s + 1);
        }
        Plate(x, kBoardY, kColumn, kBoardH, alpha / 2);
        dc::ui::TrackerWindow::DrawIndentation(well, true, alpha / 2);
        Text(g.seats[s].present ? (PlayingShown() ? "playing" : "press Start") : "Open", x + kColumn / 2, kBoardY + kWellTop + kWellH + 12, alpha / 2, kBodySize,
             dc::ui::Alignment::Center);
        return;
    }
    const float shade = CardShade(s);

#if DC_LOBBY_MODELS && DC_LOBBY_MODELS_SHADE
    // The model takes the card's brightness itself (its lights scaled, set before each draw: two slots may show one member
    // at two brightnesses), so the wash below leaves its well alone: the plate, its frames and words only.
    lobbymodels::SetShade(member, shade);
    constexpr bool kWashWell = false;
#else
    constexpr bool kWashWell = true;
#endif
    DrawSlotFace(s, member, alpha, step);
    if (shade < 1.0f) {
        const int a = (int) ((1.0f - shade) * (float) alpha);

        if (kWashWell) {
            Fill(x - 1, kBoardY - 1, kColumn + 2, kBoardH + 2, {0, 0, 0}, a);
        } else {
            // Round the well: above it, below it, and its two sides.
            const int wx = x + kWellInset;
            const int ww = kColumn - 2 * kWellInset;
            const int wy = kBoardY + kWellTop;

            Fill(x - 1, kBoardY - 1, kColumn + 2, kWellTop + 1, {0, 0, 0}, a);
            Fill(x - 1, wy + kWellH, kColumn + 2, kBoardH - kWellTop - kWellH + 1, {0, 0, 0}, a);
            Fill(x - 1, wy, wx - x + 1, kWellH, {0, 0, 0}, a);
            Fill(wx + ww, wy, x + kColumn + 1 - (wx + ww), kWellH, {0, 0, 0}, a);
        }
    }
}

extern int g_play_opens; // (below)

// (DC_LOBBY_TEST_CARD_WORDS=1: a locked card's frame and words, and its seat card's second line, once a change on one lobby screen: an
// in-game lobby says them again, as a split window's opens on view 0's copy, whose pre-game lobby said the same words: coop-pt4lobbyshape)
bool CardWordsChanged(std::string (&said)[kSeats], int &said_open, int s, const std::string &what) {
    if (said_open != g_play_opens) {
        said_open = g_play_opens;
        for (std::string &words : said) {
            words.clear();
        }
    }
    if (said[s] == what) {
        return false;
    }
    said[s] = what;
    return true;
}

void SlotSaid(int s, int member, const std::string &what) {
    static const bool  on = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1");
    COOP_LOCAL_FN(log) static std::string said[kSeats];
    COOP_LOCAL_FN(log) static int         said_open = 0;
    if (on && CardWordsChanged(said, said_open, s, what)) {
        std::fprintf(stderr, "lobby: slot card %d (%s, locked): %s\n", s + 1, kMembers[member], what.c_str());
    }
}

void SeatCardSaid(int s, const std::string &what) {
    static const bool  on = TestEnvIs("DC_LOBBY_TEST_CARD_WORDS", "1");
    COOP_LOCAL_FN(log) static std::string said[kSeats];
    COOP_LOCAL_FN(log) static int         said_open = 0;
    if (on && CardWordsChanged(said, said_open, s, "locked:" + what)) {
        std::fprintf(stderr, "lobby: seat card %d locked line: [%s]\n", s + 1, what.c_str());
    }
}

void DrawSlotFace(int s, int member, int alpha, bool step) {
    const Seat &seat = g.seats[s];
    const int   x = kLeft + s * kPitch;
    const bool  usable = IsUsable(member);
    const int   by = LockedBy(member);
    const int   a = usable ? alpha : alpha / 2;
    const int   cx = x + kColumn / 2;
    const bool  choosing = seat.pick < 0 && !seat.naming && !seat.leaving;
    const dc::ui::Rect well(x + kWellInset, kBoardY + kWellTop, kColumn - 2 * kWellInset, kWellH);

    Plate(x, kBoardY, kColumn, kBoardH, a);
    TextColour(kMembers[member], cx, kBoardY + 7, usable ? dc::ui::ColorGold : dc::ui::ColorWhite, a, kTitleSize, dc::ui::Alignment::Center);
    // The well: recessed into the board, then a soft light from above over its floor (no black hole). The indentation's own
    // dark floor (three near-black fills) goes under the light, not over it.
    dc::ui::TrackerWindow::DrawIndentation(well, true, a);
    if (usable) {
        // (the card's darkness on the well's light too, when the model takes it itself and the wash leaves the well)
        const float  k = DC_LOBBY_MODELS && DC_LOBBY_MODELS_SHADE ? g.card_shade[s] : 1.0f;
        const auto   c = [k](int v) { return (unsigned char) std::clamp((int) ((float) v * k), 0, 255); };
        spRGBA       top = {c(58), c(70), c(96), (unsigned char) std::clamp(alpha, 0, 128)};
        spRGBA       bottom = {c(14), c(17), c(28), (unsigned char) std::clamp(alpha, 0, 128)};

        set2DSpriteC4(GetVif1Packet(), CRect_i_(well.x + 2, well.y + 2, well.w - 4, well.h - 4), &top, &top, &bottom, &bottom);
    }

#if DC_LOBBY_MODELS
    // coop-ingamelobby stage 2: in play where the models could not open (no room: said why), the member's portrait in the well
    // (DC_LOBBY_MUTATE=play_portraits_off, the fallback's twin: an empty well, as before)
    if (PlayingShown() && !lobbymodels::Loaded(member) && !Mutated("play_portraits_off")) {
        const int size = std::min(well.w - 8, 56);
        CoopDrawHudFaceFaded(member, well.x + (well.w - size) / 2, well.y + (well.h - size) / 2, size, a);
        if (COOP_LOCAL_FN(log) static bool said[kSeats] = {}; !said[s]) {
            said[s] = true;
            std::fprintf(stderr, "lobby: in-game: slot %d shows %s's portrait (no model)\n", s + 1, kMembers[member]);
        }
    }
    // (its rect in the title's 640 x 448 menu space; drawn over the board and its well, in the void; a member not yet in the
    // story drawn as its silhouette, set by the member, the same in every slot)
    // (coop-lobbycarousel: every member stands in each slot's ring, so each one's silhouette is set, not the slot's alone)
    for (int m = 0; m < kSeats; m++) {
        lobbymodels::SetSilhouette(m, !IsUsable(m));
    }
    if (s == 0) {
        g_ghost.well = {static_cast<float>(well.x), static_cast<float>(well.y), static_cast<float>(well.w), static_cast<float>(well.h)};
    }
    g_between.well[s] = {static_cast<float>(well.x), static_cast<float>(well.y), static_cast<float>(well.w), static_cast<float>(well.h)};
    g_between.drawn[s] = true; // (coop-pt6roulette test hook DC_LOBBY_TEST_BETWEEN)
    if (!GhostHides()) { // (coop-pt3models test hook DC_LOBBY_TEST_GHOST: none drawn from its frame)
        lobbymodels::Draw(member, (float) well.x, (float) (well.y - (SCREEN_HEIGHT - 448) / 2), (float) well.w, (float) well.h, alpha, step, s);
    }
#else
    (void) step;
#endif
    // coop-cardframes (the developer, 11-20): no player-colour frame round the card (a player can't change slots any more, so it said
    // nothing; the seat card above has the badge). DC_LOBBY_MUTATE=card_frames_old (twin): the seat's colour round its slot, as before.
    // (nor the 1 px dark outline the coloured frame stood in: an open card never had it)
    const bool old_card = Mutated("card_frames_old");
    if (old_card) {
        Frame(x - 1, kBoardY - 1, kColumn + 2, kBoardH + 2, 1, {16, 20, 32}, alpha);
        Frame(x, kBoardY, kColumn, kBoardH, seat.pick >= 0 ? 4 : 2, kSeatColour[s], seat.pick >= 0 ? alpha : alpha * 3 / 4);
    }
    // Left / Right change who is in the slot: the game's own arrows, either side of the name while choosing.
    if (choosing && seat.active) {
        Text("<", x + 7, kBoardY + 9, alpha * 3 / 4, kBodySize);
        Text(">", x + kColumn - 13, kBoardY + 9, alpha * 3 / 4, kBodySize);
    }

    const int text_y = kBoardY + kWellTop + kWellH + 7;

    if (!usable) {
        // Not yet in the story: "Locked" on the card (Jep, 2026-10-31), under its silhouette.
        Text("Locked", cx, text_y + 5, alpha * 2 / 3, kBodySize, dc::ui::Alignment::Center);
        return;
    }
    if (seat.pick == member) {
        // coop-cardframes: "Locked in", once (the developer: no "P1 runs it"; the seat card above no longer says it too)
        if (old_card) {
            TextRgb("LOCKED IN", cx, text_y - 3, kSeatColour[s], alpha, kSmallSize, dc::ui::Alignment::Center);
            Text("P" + std::to_string(s + 1) + " runs it", cx, text_y + 14, alpha * 3 / 4, kSmallSize, dc::ui::Alignment::Center);
            SlotSaid(s, member, "frame outline and seat colour; 'LOCKED IN'; 'P" + std::to_string(s + 1) + " runs it'");
        } else {
            TextColour("Locked in", cx, text_y + 5, dc::ui::ColorGold, alpha, kBodySize, dc::ui::Alignment::Center);
            SlotSaid(s, member, "frame none; 'Locked in'");
        }
        return;
    }
    if (by >= 0) {
        // Another seat's: whose, in its colour.
        TextRgb("P" + std::to_string(by + 1) + " has it", cx, text_y + 5, kSeatColour[by], alpha, kBodySize, dc::ui::Alignment::Center);
        return;
    }
    Text(seat.naming ? "naming..." : "free", cx, text_y + 5, alpha * 3 / 4, kBodySize, dc::ui::Alignment::Center);
}

// The game's hand (the title's icon01), beside this PC's choosing player's own slot.
void DrawHand(int alpha) {
    const Seat &seat = g.seats[g.me];

    if (!seat.present || !seat.active || seat.naming || seat.pick >= 0 || seat.leaving || seat.hover < 0 || g.focus != Focus::Boards || g.conn >= 0 || g.code_open ||
        g.want >= 0) {
        return;
    }
    RECT rect = {0, 0, 32, 32};

    setbilinear(0);
    DrawObjectVibe(kLeft + g.me * kPitch - 22, kBoardY + kWellTop + kWellH / 2 - 16, TexManager.GetTexture("icon01", -1), rect, 128, alpha);
    setbilinear(1);
}

// coop-lobbyglyphs (Jep 11-29, Jep's lobby.webm: "SELECT"/"START" far too big, over the line's words and out of the box): the hint
// box's button pictures. A token drawn as text takes its art's own width, and without Chronicle's pad art (input.glyphs "original",
// or no glyphs\ folder) that is retail's font art: Select and Start there (GaijiDataTbl -0x300/-0x2FF, gameutil.cpp) are a bar AND
// the word, 110 x 22 (8 cells), five times a round button's 22 x 22, so centred in the 30-wide cell they covered the words and left
// the box. Every picture now goes in one round button's square (kGlyphSlot, the 22 x 22 the font gives Circle): the player's pad art
// when Chronicle has it (input.glyphs "new", the pad in use or the one forced: glyphs::Find), drawn and sized as the game's text
// draws it (GlyphDrawSlot); without it, Select and Start take the PS3 pad's plain bar and arrow (Chronicle's glyphs\ps3: the PS2
// art's shapes without the word, sized like the round ones), the rest retail's own (22 x 22, as before). The words start after the
// picture. DC_LOBBY_MUTATE=glyph_cell (twin): the token drawn as text, centred in the cell, as before.
constexpr int kGlyph = 30;     // the picture's cell: every word starts at the same x (a wider key's after it)
constexpr int kGlyphSlot = 22; // a round button's square in the message font

struct HintBox {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

bool HintButton(const std::string &name, glyphs::Button &out) {
    COOP_LOCAL_FN(cache) static const std::pair<const char *, glyphs::Button> kButtons[] = {
        {"select",      glyphs::Button::Select    },
        {"start",       glyphs::Button::Start     },
        {"circle",      glyphs::Button::Circle    },
        {"cross",       glyphs::Button::Cross     },
        {"triangle",    glyphs::Button::Triangle  },
        {"square",      glyphs::Button::Square    },
        {"dpad",        glyphs::Button::Dpad      },
        {"dpad-updown", glyphs::Button::DpadUpDown},
        {"dpad-sides",  glyphs::Button::DpadSides },
        {"L1",          glyphs::Button::L1        },
        {"R1",          glyphs::Button::R1        },
        {"L2",          glyphs::Button::L2        },
        {"R2",          glyphs::Button::R2        },
    };
    for (const auto &[token, button] : kButtons) {
        if (name == token) {
            out = button;
            return true;
        }
    }
    return false;
}

// Where GlyphDrawSlot (text/glyph_draw.cpp, grow 0: a symbol in text) puts an image in a slot: a round button 0.84 of the slot's
// height by kReference (a key 0.92 by its own height), no wider than 0.96 of the slot (a key 1.7), centred.
HintBox SymbolBox(const glyphs::Image &image, const HintBox &slot) {
    const float scale = static_cast<float>(slot.h) * (image.key ? 0.92f : 0.84f) / (image.key ? image.height : glyphs::kReference);
    const float reach = static_cast<float>(slot.w) * (image.key ? 1.7f : 0.96f);
    float       w = image.width * scale;
    float       h = image.height * scale;
    if (w > reach) {
        h *= reach / w;
        w = reach;
    }
    return {slot.x + static_cast<int>(std::lround((static_cast<float>(slot.w) - w) / 2)),
            slot.y + static_cast<int>(std::lround((static_cast<float>(slot.h) - h) / 2)), static_cast<int>(std::lround(w)),
            static_cast<int>(std::lround(h))};
}

// An image of a named style (not the setting's) in its box, as GlyphDrawSlot draws one (no shadow: the font's art beside it has none).
void DrawSymbol(const glyphs::Image &image, const HintBox &box, int alpha) {
    const auto                       a = static_cast<u_char>(std::min(alpha, 0x80));
    const float                      x0 = static_cast<float>(box.x);
    const float                      y0 = static_cast<float>(box.y);
    const float                      x1 = x0 + static_cast<float>(box.w);
    const float                      y1 = y0 + static_cast<float>(box.h);
    const std::vector<gfx::Vertex2D> quad = {
        dc::render::draw2d::Vertex(x0, y0, 0.0f, image.u0, image.v0, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(x1, y0, 0.0f, image.u1, image.v0, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(x1, y1, 0.0f, image.u1, image.v1, 0x80, 0x80, 0x80, a),
        dc::render::draw2d::Vertex(x0, y1, 0.0f, image.u0, image.v1, 0x80, 0x80, 0x80, a),
    };
    dc::text::textwipe::Draw2D(gfx::Primitive::Quads, quad, image.binding, dc::render::draw2d::SpriteState());
    dc::render::draw2d::RestoreTestZbuf();
}

// Draws a hint's "{name}" in its cell (cell_x, on the row's middle); its drawn box.
HintBox HintGlyph(const std::string &token, int cell_x, int mid, int alpha) {
    const std::string name = token.size() > 2 ? token.substr(1, token.size() - 2) : std::string();
    const HintBox     slot{cell_x + (kGlyph - kGlyphSlot) / 2, mid - kGlyphSlot / 2, kGlyphSlot, kGlyphSlot};
    glyphs::Button    button{};
    glyphs::Image     image;

    if (!Mutated("glyph_cell") && HintButton(name, button)) {
        if (glyphs::Find(button, image)) {
            dc::text::GlyphDrawSlot(button, CRect_i_(slot.x, slot.y, slot.w, slot.h), alpha);
            return SymbolBox(image, slot);
        }
        if ((button == glyphs::Button::Select || button == glyphs::Button::Start) && glyphs::FindNamed("ps3", name.c_str(), image)) {
            const HintBox box = SymbolBox(image, slot);
            DrawSymbol(image, box, alpha);
            return box;
        }
    }
    // Retail's font art at its own size (a round one 22 x 22), centred in the cell on the row's middle; one wider than the cell (no
    // glyphs\ at all: a broken install) from the cell's left, so it stays in the box and the words follow it.
    dc::ui::Label label(token, dc::ui::ColorWhite, dc::ui::Alignment::Center, true, 1.0f);
    const int     w = label.GetWidth();
    const int     left = Mutated("glyph_cell") || w <= kGlyph ? cell_x + kGlyph / 2 - w / 2 : cell_x;

    label.Draw(left + w / 2, mid - 11, alpha);
    return {left, mid - kGlyphSlot / 2, w, kGlyphSlot};
}

void DrawHints(int alpha) {
    // Test hook DC_LOBBY_TEST_GLYPHS=original: Button Symbols "Original" (input.glyphs) from the lobby's first frame, as a player sets it in
    // Options (the row's case where the token draws retail's font art).
    if (COOP_LOCAL_FN(own) static bool set = false; !set) {
        set = true;
        if (TestEnvIs("DC_LOBBY_TEST_GLYPHS", "original")) {
            dc::platform::Config config = dc::platform::ConfigGet();
            config.glyphs_new = false;
            ConfigChange(config);
        }
    }
    MessageWindow(kHintX, kHintY, kHintW, kHintH, alpha);
    MenuTextureReload(0x1A);

    // One button a line, two columns of up to four rows on a fixed grid inside the window (Jep, 2026-10-31: the bottom row
    // was off its line and the words ran out of the box). No LAN address hint (Square still shows it).
    std::string lines[8];
    int         n = 0;

    if (g.code_open) {
        lines[n++] = "{dpad-updown} Letter";
        lines[n++] = "{dpad-sides} Add / delete";
        lines[n++] = Mutated("status_old") ? "{cross} Punch" : "{cross} Connect";
        lines[n++] = "{circle} Cancel";
    } else if (!g.seats[g.me].active) {
        lines[n++] = "{start} Take your seat";
    } else if (g.seats[g.me].naming && g.seats[g.me].typing) {
        lines[n++] = "{cross} Done (or Enter)";
        lines[n++] = "{circle} Back";
        lines[n++] = "{dpad-updown} Letter (or type)";
        lines[n++] = "{dpad-sides} Add / delete";
    } else if (g.seats[g.me].naming) {
        lines[n++] = "{dpad-sides} Pick a profile";
        lines[n++] = "{cross} Use it (New: make one)";
        lines[n++] = "{circle} Leave";
    } else if (g.seats[g.me].pick >= 0) {
        // Locked in: unlock, move and attack only (Jep, 2026-10-31); the host's Start begins.
        lines[n++] = "{circle} Unlock";
        lines[n++] = "{dpad} Move";
        lines[n++] = "{cross} Attack";
        if (!g.guest) {
            lines[n++] = "{start} Start the game";
        }
        if (!g.guest && !g.local_only) {
            lines[n++] = g.ip_shown ? "{R1} Hide my IP" : "{R1} Show my IP"; // coop-consent
        }
    } else {
        lines[n++] = "{cross} Lock in";
        lines[n++] = "{circle} Unlock / leave";
        lines[n++] = "{dpad-sides} Choose";
        lines[n++] = "{square} Profile";
        if (Local() == LocalShape::Combined || g.local_only) {
            lines[n++] = "{start} New player";
        }
        // The host's own: the friend's NAT code, Steam (coop-lobbysteam).
        if (!g.local_only && !g.guest) {
            lines[n++] = "{triangle} Friend's NAT code";
            lines[n++] = Mutated("status_old") ? (NetSteamListening() ? "{select} Steam off" : "{select} Listen on Steam")
                         : SteamInvites() == Invites::Off ? "{select} Steam invites on" : "{select} Steam invites off";
            RowSaid("hint-select", lines[n - 1].substr(lines[n - 1].find('}') + 2), 0, kBodySize, 1 << 20);
            lines[n++] = g.ip_shown ? "{R1} Hide my IP" : "{R1} Show my IP"; // coop-consent
        }
    }
    if (!ConnOld()) {
        // coop-connpanel: the panel has the network (Triangle); its cursor, the code window and in play their own lines
        std::string kept[8];
        int         k = 0;
        if (g.code_open) {
            kept[k++] = "{dpad-updown} Letter";
            kept[k++] = "{dpad-sides} Add / delete";
            kept[k++] = "{cross} Connect";
            kept[k++] = "{circle} Cancel";
        } else if (g.conn >= 0) {
            kept[k++] = "{dpad} Move";
            kept[k++] = "{cross} " + ConnAct(kConnCells[g.conn].what);
            kept[k++] = "{circle} Back";
            if (!FriendRow()) {
                kept[k++] = "{select} Friend's code";
            }
        } else if (g.on_layout) {
            kept[k++] = "{dpad-sides} Layout";
            kept[k++] = "{circle} Back";
        } else if (PlayingShown()) {
            // in play: the host plays his member (no lock or profile to change here); a free controller's Start takes a seat
            if (!g.guest && !NetplayLinkUp() && !coop::LinkPlayer().joiner() && !SplitView() && !g.seats[1].present) {
                kept[k++] = "{start} New player";
            }
            if (ConnPanel()) {
                kept[k++] = "{triangle} Connection";
                if (!FriendRow()) {
                    kept[k++] = "{select} Friend's code";
                }
            }
            if (LayoutOffered()) {
                kept[k++] = "{dpad-updown} Layout";
            }
            kept[k++] = "{circle} Close";
        } else {
            for (int i = 0; i < n; i++) {
                if (lines[i].rfind("{triangle}", 0) != 0 && lines[i].rfind("{select}", 0) != 0 && lines[i].rfind("{R1}", 0) != 0) {
                    kept[k++] = lines[i];
                }
            }
            if (ConnPanel() && k < 8) {
                kept[k++] = "{triangle} Connection";
            }
            if (ConnPanel() && !FriendRow() && k < 8) {
                kept[k++] = "{select} Friend's code";
            }
        }
        for (int i = 0; i < 8; i++) {
            lines[i] = i < k ? kept[i] : std::string();
        }
        n = k;
        std::string all;
        for (int i = 0; i < n; i++) {
            all += lines[i] + "; ";
        }
        RowSaid(PlayingShown() ? "hints in-game" : "hints", all, 0, kBodySize, 1 << 20);
    }
    LayoutPart("hints", kHintX, kHintY, kHintW, kHintH);
    constexpr int kRow = 22;
    const int     column = (kHintW - 36) / 2;
    std::string   said;

    for (int i = 0; i < n; i++) {
        // The button's picture in its cell on the row's middle (HintGlyph), then its words in the scaled lettering on the same
        // middle, after the picture.
        const std::size_t close = lines[i].find('}');
        const int         x = kHintX + 18 + (i / 4) * column;
        const int         mid = kHintY + 22 + (i % 4) * kRow;
        const std::string token = lines[i].substr(0, close + 1);
        HintBox art;
        {
            CoopPerfTimedPart part("a lobby hint's picture"); // coop-firstopen
            art = HintGlyph(token, x, mid, alpha);
        }
        const int words = std::max(x + kGlyph, art.x + art.w + 2);
        {
            CoopPerfTimedPart part("a lobby hint's words"); // coop-firstopen
            Text(lines[i].substr(close + 2), words, mid - 8, alpha, kBodySize);
        }
        said += token + " " + std::to_string(art.x) + "," + std::to_string(art.y) + " " + std::to_string(art.w) + "x" + std::to_string(art.h) +
                " words " + std::to_string(words) + " row " + std::to_string(mid - kRow / 2) + "+" + std::to_string(kRow) + "; ";
    }
    // The pictures' drawn boxes, once a change (the row's numbers: test_lobbyglyphs).
    COOP_LOCAL_FN(log) static std::string last;
    if (said != last) {
        last = said;
        std::fprintf(stderr, "lobby: hint glyphs (box %d,%d %dx%d, style '%s'): %s\n", kHintX, kHintY, kHintW, kHintH,
                     glyphs::CurrentStyle().c_str(), said.c_str());
    }
}

void DrawNote(int alpha) {
    MessageWindow(kNoteX, kNoteY, kNoteW, kNoteH, alpha);
    MenuTextureReload(0x1A);

    // A guest's own line: its seat and pick.
    if (g.guest) {
        const Seat &me = g.seats[g.me];

        const std::string line = "Your seat: " + std::to_string(g.me + 1) + "   " + (me.pick >= 0 ? std::string(kMembers[me.pick]) + ", locked" : g.want >= 0 ? "locking..." : "choosing");

        Text(line, kNoteX + 20, kNoteY + 12, alpha, 0.62f);
        RowSaid("your-seat", line, kNoteX + 20, 0.62f, kNoteX + kNoteW - 8);
    }
    LayoutPart("note", kNoteX, kNoteY, kNoteW, kNoteH);
    // The host's two checks (plan 4.3), with the hand when the host is on them (Up from the boards; Cross explains).
    if (!g.local_only && !g.guest && ConnOld()) {
        const Check port = PortCheck();
        const Check upnp = UpnpCheck();
        const int   port_x = kNoteX + 20;
        const int   upnp_x = kNoteX + 142;

        // (shown, not chosen: Jep, 2026-10-31)
        // coop-lobbystatus: each word short enough for its room (the UPnP row's "already forwarded" ran past the window), plain
        // (PortWord, UpnpWord); the twin status_old: the log's words, as before.
        if (Mutated("status_old") || Mutated("connection_rows")) {
            // (the twins: the two short rows, the log's words or this branch's first words)
            const std::string port_row = "Port: " + (Mutated("status_old") ? port.row : PortWord(port));
            const std::string upnp_row = "UPnP: " + (Mutated("status_old") ? upnp.row : UpnpWord(upnp));
            Text(port_row, port_x, kNoteY + 12, alpha, 0.62f);
            Text(upnp_row, upnp_x, kNoteY + 12, alpha, 0.62f);
            RowSaid("port", port_row, port_x, 0.62f, upnp_x - 6);
            RowSaid("upnp", upnp_row, upnp_x, 0.62f, kNoteX + kNoteW - 8);
        } else {
            // layout A: two lines, each at the largest small size that fits the window; the news line stays third
            const auto lines = ConnectionLines(port, upnp);
            const int  room = kNoteX + kNoteW - 8;
            const auto fit = [&](const std::string &text) {
                float size = kSmallSize;
                for (const float tried : {kSmallSize, 0.48f, 0.44f}) {
                    size = tried;
                    if (port_x + WordWidth(text, tried) <= room) {
                        break;
                    }
                }
                return size;
            };
            const float s1 = fit(lines.first), s2 = fit(lines.second);
            Text(lines.first, port_x, kNoteY + 6, alpha, s1);
            TextRgb(lines.second, port_x, kNoteY + 21, kDim, alpha, s2);
            RowSaid("router", lines.first, port_x, s1, room);
            RowSaid("friends", lines.second, port_x, s2, room);
        }
    }

    // coop-friendrow: the friend's code taken and how its join goes (the dropped row's words), above the news, once one is taken
    if (ConnPanel() && !FriendRow()) {
        const std::string value = FriendValue();
        if (!value.empty()) {
            const std::string line = "Friend's code  " + value;
            const float       size = Fitting(line, kNoteX + 20, kNoteX + kNoteW - 8, kSmallSize);
            Text(line, kNoteX + 20, kNoteY + 12, alpha, size);
            RowSaid("friend", line, kNoteX + 20, size, kNoteX + kNoteW - 8);
        }
    }
    // Only news here (who joined, left, was refused): each seat card already says choosing or locked (Jep, 2026-10-31).
    const bool lines_a = !g.local_only && !g.guest && !Mutated("status_old") && !Mutated("connection_rows") && ConnOld();
    // coop-pt6c-lobbyseat: the news in its box's room, as the friend's row (Jep's 6c frame: a refusal's words ran 54 past the box's edge).
    // DC_LOBBY_MUTATE=note_unfitted (twin): one size and the refusal's old words, past the box, as before.
    const float note_size = lines_a ? kSmallSize : 0.62f;
    const float note_fit = Mutated("note_unfitted") ? note_size : Fitting(g.note, kNoteX + 20, kNoteX + kNoteW - 8, note_size);
    TextColour(g.note, kNoteX + 20, kNoteY + (lines_a ? 38 : ConnOld() ? 34 : 34), dc::ui::ColorYellow, alpha, note_fit);
    RowSaid("note", g.note, kNoteX + 20, note_fit, kNoteX + kNoteW - 8);

    // coop-lobbycards5 (the README clips, 12-03: a joined PC's split screen offered Layout and never showed which one): the layout is its
    // window's own, so a guest's lobby shows it as the host's does. DC_LOBBY_MUTATE=guest_layout_hidden (twin): the host's alone, as before.
    if (g.guest && (!PlayingShown() || Mutated("guest_layout_hidden"))) {
        return; // (START is the host's)
    }
    if (PlayingShown()) {
        // coop-connpanel: in play the game is running: where START stands, CLOSE (Circle), and a split screen's layout beside it
        if (!g.guest) {
            dc::ui::BevelButton::Draw(dc::ui::Rect(kNoteX, kPillY, 120, 28), "CLOSE", dc::ui::ButtonStyle::Thick(dc::ui::ButtonPreset::StoneGreen, 0x38), alpha * 2 / 3);
            LayoutPart("pill", kNoteX, kPillY, 120, 28);
        }
        if (LayoutOffered()) {
            int players[kSplitMaxViews] = {};
            SplitPanePlayers(players);
            const std::string layout = "Layout < " + LayoutName(SplitLayoutNow(), players) + " >";
            if (g.on_layout) {
                Fill(kNoteX + 126, kPillY + 4, 110, 18, kDim, 0x30);
            }
            TextColour(layout, kNoteX + 132, kPillY + 8, g.on_layout ? dc::ui::ColorGold : dc::ui::ColorWhite, alpha, Fitting(layout, kNoteX + 132, 640 - 8, kSmallSize));
            RowSaid("layout", layout, kNoteX + 132, kSmallSize, 640 - 8);
        }
        return;
    }
    LayoutPart("pill", kNoteX, kPillY, 120, 28);
    // START, lit only when every seat present is locked (plan 4.4); Start on the pad presses it.
    const bool lit = EveryoneLocked();

    // Lit: the game's gold button, breathing a little; unlit: the same button greyed down.
    const int pulse = lit ? (int) (10.0f * (1.0f + std::sin(g.frames * 0.08f))) : 0;

    dc::ui::BevelButton::Draw(dc::ui::Rect(kNoteX, kPillY, 120, 28), "START",
                          dc::ui::ButtonStyle::Thick(lit ? dc::ui::ButtonPreset::AmberGold : dc::ui::ButtonPreset::StoneGreen, lit ? 0x70 + pulse : 0x38),
                          lit ? alpha : alpha * 2 / 3);
    Text(lit ? "Everyone is locked in" : "All must lock in", kNoteX + 132, kPillY + 8, lit ? alpha : alpha * 2 / 3, kSmallSize);
    RowSaid("start", lit ? "Everyone is locked in" : "All must lock in", kNoteX + 132, kSmallSize, 640 - 8);
}

} // namespace

LocalShape Local() {
    COOP_LOCAL_FN(log) static int        said = -1;
    const char       *env = std::getenv("DC_LOBBY_LOCAL");
    const std::string set = env != nullptr ? env : dc::platform::ConfigGet().lobby_local;
    const LocalShape  shape = set == "separate" ? LocalShape::Separate : LocalShape::Combined;

    if (said != (int) shape) {
        said = (int) shape;
        std::fprintf(stderr, "lobby: local players %s (%s)\n", LocalName(shape), env != nullptr ? "DC_LOBBY_LOCAL" : "game.lobby_local");
    }
    return shape;
}

const char *LocalName(LocalShape shape) {
    return shape == LocalShape::Separate ? "separate" : "combined";
}

void Pend(bool pend, bool local_only) {
    if (g.pending != pend || g.local_only != local_only) {
        std::fprintf(stderr, "lobby: %s%s\n", pend ? "pending after the save's pick" : "not pending", pend && local_only ? " (local only)" : "");
    }
    g.pending = pend;
    g.local_only = pend && local_only;
}

bool Pending() {
    return g.pending;
}

void Open(bool new_game) {
    const bool local_only = g.local_only;
    const bool pending = g.pending;

    coop::ProfileBagsSeatsClear(); // (a new lobby: its players are named at its start)
    g = State{};
    g.pending = pending;
    g.local_only = local_only;
    g.new_game = new_game;
    g.party = new_game || UserStatus == nullptr ? 1 : std::clamp<int>(UserStatus->party_size, 1, kSeats);
    coop::DebugLoansReset("lobby", new_game || UserStatus == nullptr ? 0 : UserStatus->cur_chara, new_game ? nullptr : UserStatus); // coop-debugunlock: a start's loans are its own
    // Test hook (DC_LOBBY_TEST_PARTY=N, a look's only): the party as if N members had joined (Ruby's card is the 4th).
    if (const int party = TestEnvInt("DC_LOBBY_TEST_PARTY", 0); party > 0) {
        g.party = std::clamp(party, 1, kSeats);
        std::fprintf(stderr, "lobby: test party %d\n", g.party);
    }
    g.phase = Phase::FadeIn;
    CFade.value = 0;

    // The message windows' parts, read in the background (LoadTextures takes them once read).
    u_long128 *data = MenuCalcBufAlignment((u_long128 *) read_buffer);
    StartReadBG();
    g.tex_loading = LoadFileBGMenuData(const_cast<char *>("option.pac"), data) > 0;
    if (!g.tex_loading) {
        std::fprintf(stderr, "lobby: option.pac not read: no message windows\n");
    }

    std::fprintf(stderr, "lobby: open (%s, party %d, usable %d%s, local players %s%s)\n", new_game ? "new game" : "slot loaded", g.party, Usable(),
                 CoopDebugLoans() ? " (debug mode lends every member)" : "", LocalName(Local()), local_only ? ", local only" : "");
    g.opened = std::chrono::steady_clock::now();
    // coop-consent: the outside IP as its player left it (hidden until shown once). DC_CONSENT_MUTATE=ip_forget: never kept.
    g.ip_shown = !TestEnvIs("DC_CONSENT_MUTATE", "ip_forget") && dc::platform::ConfigGet().lobby_show_ip;
    if (!local_only) {
        std::fprintf(stderr, "lobby: outside IP %s (game.lobby_show_ip)\n", g.ip_shown ? "shown" : "hidden");
    }
    g.host_pad = NetplayActivePad();
    std::fprintf(stderr, "lobby: the host's seat plays controller %d\n", g.host_pad + 1);
    if (!g.guest) {
        NetplayLobbyPinPad(g.host_pad);
    }
    for (int pad = 0; pad < kInputPadCount; pad++) {
        g.pad_last[pad] = InputGetPad(pad).buttons; // (the press that opened the lobby is not a Start to join)
    }
    // The host always listens (plan 4.6): the port and UPnP rows, and a friend may join later; a local-only lobby for its own
    // windows' copies alone (no outside address, no router asked).
    NetplayLobbyListen(!local_only);
    // Test hook (DC_LOBBY_TEST_FRIEND_CODE=code): the host's friend's NAT code taken as if typed in its entry.
    // coop-reds1109 (mp-natwait-port-answer red): taken as the socket opens, not at the fade-in's end. The socket reads from
    // the moment it listens, so a friend's datagram that came in the ~1 s fade-in was from an address this copy had not yet
    // sent to and proved the port open (rightly: nothing had punched yet); the row's "A punches before it hears of B" rested
    // on which copy booted first. Now the first punch (NetplayLobbyFriendCode) goes out before the socket's first read.
    if (const char *code = TestEnv("DC_LOBBY_TEST_FRIEND_CODE");
        code != nullptr && !local_only && !g.guest && NetplayLobbyFriendCode(code)) {
        g.friend_code = code;
        g.friend_at = std::chrono::steady_clock::now();
        std::fprintf(stderr, "lobby: friend's code %s taken: punching (test)\n", code);
    }
    TakeSeat(0, true, Identity());
    OpenModels();
}

bool Active() {
    return g.phase != Phase::Closed;
}

Result Step() {
    if (!Active()) {
        return Result::Closed;
    }
    g.frames++;
    LoadTextures();
    if (g.note_frames > 0 && --g.note_frames == 0) {
        g.note.clear();
    }

    switch (g.phase) {
        case Phase::FadeIn:
            if (CFade.In()) {
                g.phase = Phase::Run;
                g.shown_at = std::chrono::steady_clock::now();
                g.press_at = g.pad_press_at = g.shown_at;
                g.press_frame = g.pad_press_frame = g.frames;
                if (const char *code = TestEnv("DC_LOBBY_TEST_FRIEND_CODE");
                    false) {
                    g.friend_code = code;
                    g.friend_at = g.shown_at;
                    std::fprintf(stderr, "lobby: friend's code %s taken: punching (test)\n", code);
                }
                std::fprintf(stderr, "lobby: shown (frame %d)\n", g.frames);
                NetplayTestInputMark("lobby"); // (a test's held --input script goes on: DC_TEST_INPUT_HOLD)
            }
            break;
        case Phase::Run:
            // (a face another seat locks under this seat's slot stays shown there, darkened, until its player moves on:
            // the slot says it is taken, CardOf; before the slots the hand moved off by itself)
            // Test hook (DC_LOBBY_TEST_AUTOSTART=1, for rows that host through the title and test what comes after the
            // lobby): the host's seat takes the profile "Host", locks the face under its hand and starts at once, alone
            // (no guest is seated). Logged "lobby: test autostart".
            // (after the scripted presses, DC_LOBBY_TEST_PRESS, so a row can press Select or the like first)
            // DC_LOBBY_TEST_LOCAL_SEAT=N with it: controller N's Start first (seat 2 on this PC, Multi screen, profile
            // "Player 2", locked on the next free member), so its window opens at the start with controller N handed over.
            TestPresses();
            // coop-seatcard test hook (DC_LOBBY_TEST_SEAT_ASK=N): controller N takes seat 2 and its card asks Split Screen / Multiwindow,
            // left open (DC_LOBBY_TEST_SEAT_ASK_MULTI=1: its hand on Multiwindow).
            if (static const int ask_pad = TestEnvInt("DC_LOBBY_TEST_SEAT_ASK", 0) - 1;
                ask_pad >= 0 && !g.guest && g.phase == Phase::Run && g.presses_done && !g.seats[1].present && ask_pad != g.host_pad) {
                TakeLocalSeat(1, ask_pad);
                g.seats[1].screen_multi = false;
                std::fprintf(stderr, "lobby: test: controller %d took seat 2, its card asks which screen\n", ask_pad + 1);
            }
            if (static const bool autostart = TestEnvIs("DC_LOBBY_TEST_AUTOSTART", "1"); autostart && !g.guest && g.phase == Phase::Run && g.presses_done) {
                Seat     &host = g.seats[0];
                const int local_pad = TestEnvInt("DC_LOBBY_TEST_LOCAL_SEAT", 0) - 1;

                if (local_pad >= 0 && local_pad != g.host_pad && !g.seats[1].present) {
                    TakeLocalSeat(1, local_pad);
                    Name(1, "Player 2");
                    // coop-splitscreen: DC_LOBBY_TEST_LOCAL_SPLIT=1: the seat picks Split screen, as its Cross on the card does
                    if (TestEnvIs("DC_LOBBY_TEST_LOCAL_SPLIT", "1")) {
                        g.seats[1].screen_multi = false;
                        PickScreen(1);
                    } else {
                        g.seats[1].screen_ask = false;
                    }
                    std::fprintf(stderr, "lobby: test autostart: controller %d took seat 2 (%s screen)\n", local_pad + 1,
                                 g.seats[1].screen_multi ? "multi" : "split");
                }
                if (host.naming) {
                    Name(0, "Host");
                }
                if (host.pick < 0) {
                    std::fprintf(stderr, "lobby: test autostart\n");
                    Lock(0);
                }
                if (host.pick >= 0 && g.seats[1].present && g.seats[1].local && g.seats[1].pick < 0) {
                    Lock(1);
                }
                if (EveryoneLocked()) {
                    TryStart();
                }
            }
            if (g.phase != Phase::Run) {
                break;
            }
            SayChecks();
            if (!g.guest) {
                StepLocalPads(); // (the other controllers; the host's own walks the screen below)
            } else {
                StepGuestPad();
                StepGuestLocalPads(); // (coop-sixseats: this joining PC's other controllers)
            }
            DriveOthers();
            if (g_dialog.IsOpen()) {
                g_dialog.HandleInput();
                if (!g_dialog.IsOpen()) {
                    std::fprintf(stderr, "lobby: dialog closed\n");
                }
            } else if (g.guest) {
                const Pad pad = OwnPad();

                if (pad.Down(PAD_SELECT)) {
                    std::fprintf(stderr, "lobby: select ignored on a guest\n");
                }
                if (!g.seats[g.me].active) {
                    // Not lit until its player presses Start on their controller (which also gives this copy that pad).
                    if (pad.Down(PAD_START)) {
                        SoundPick();
                        g.seats[g.me].active = true;
                        std::fprintf(stderr, "lobby: seat %d pressed Start: lit\n", g.me + 1);
                        Send(kRequest);
                    }
                } else if (g.want < 0 || g.seats[g.me].pick >= 0) {
                    StepSeat(g.me, pad);
                }
            } else {
                // The host's own seat: its own controller (and the keyboard), never another local player's presses.
                const Pad   pad = OwnPad();
                const Seat &host = g.seats[0];

                if (!ConnOld() && !host.typing && !host.naming && !host.leaving && !OtherTyping(0) && StepConnection(pad, host.pick >= 0)) {
                    // (coop-connpanel: the Connection panel, its friend's code window)
                } else if (!ConnOld() && g.code_open) {
                    StepCodeEntry(pad);
                } else if (!ConnOld()) {
                    if (pad.Down(PAD_START) && !host.leaving && !host.naming) {
                        TryStart();
                    } else {
                        StepSeat(0, pad);
                    }
                } else if (g.code_open) {
                    StepCodeEntry(pad);
                } else if (!g.local_only && pad.Down(PAD_R1) && !host.typing) {
                    ToggleIp(); // coop-consent
                } else if (!g.local_only && pad.Down(PAD_SELECT) && host.pick < 0) {
                    // (locked in, only Circle, the stick and Cross do anything, and the host's Start: Jep, 2026-10-31)
                    SteamSelect();
                } else if (!g.local_only && pad.Down(PAD_TRIANGLE) && !host.leaving && !host.typing && !OtherTyping(0) && host.pick < 0) {
                    // (one typist at a time: not while this seat types its profile's name)
                    SoundPick();
                    g.code_open = true;
                    g.code_text = g.friend_code;
                    g.code_letter = 0;
                    std::fprintf(stderr, "lobby: friend's code entry opened\n");
                } else if (pad.Down(PAD_START) && !host.leaving && !host.naming) {
                    TryStart();
                } else {
                    StepSeat(0, pad);
                }
            }
            break;
        case Phase::FadeOut:
            if (CFade.Out()) {
                const Result result = g.leaving;

#if DC_LOBBY_MODELS
                lobbymodels::Close();
#endif
                g.phase = Phase::Closed;
                g.pending = result == Result::Start ? false : g.pending;
                if (result == Result::Start && !g.guest) {
                    // Each profile remembers the member it played (a returning player's hand starts there).
                    for (const Seat &seat : g.seats) {
                        if (Profile *profile = seat.present ? ProfileNamed(seat.name) : nullptr) {
                            profile->last = seat.pick;
                        }
                    }
                    WriteProfiles();
                    // coop-panepick: every seat's pick, by its seat. Player 2's alone was given: a split pane or a window of player 3-6
                    // links with the game's own first tick, with no late join to bring its pick, and got the first free character.
                    // DC_LOBBY_MUTATE=start_picks_two (twin): the first other seat's, as player 2's, as before.
                    int       picks[kSeats];
                    const int two = Mutated("start_picks_two") ? 1 : kSeats;

                    for (int s = 0; s < kSeats; s++) {
                        picks[s] = g.seats[s].present && s < two ? g.seats[s].pick : -1;
                    }
                    for (int s = two; s < kSeats && picks[1] < 0; s++) {
                        picks[1] = g.seats[s].present ? g.seats[s].pick : -1;
                    }
                    CoopPartyLobbyPicks(picks, g.new_game);
                    // Each player's bag is their profile's (Jep, 2026-11-01 23:57Z).
                    // coop-panebags: every seat's name, by its seat. Two were given: a split player 3-6 had whatever bag lay in the seat, and it
                    // was nobody's. DC_LOBBY_MUTATE=start_bags_two (twin): player 1's and the first other seat's, as before.
                    std::vector<std::string> names(kSeats);

                    for (int s = 0; s < kSeats; s++) {
                        names[s] = g.seats[s].present ? SeatName(s) : std::string();
                    }
                    if (Mutated("start_bags_two")) {
                        const auto first = std::find_if(names.begin() + 1, names.end(), [](const std::string &n) { return !n.empty(); });

                        names = {names[0], first != names.end() ? *first : std::string()};
                    }
                    coop::ProfileBagsStart(names, g.new_game);
                    // Test hook (DC_LOBBY_TEST_RELOAD_SLOT=N): slot N read again right after the start, as a load made then (Jep's
                    // pack 7 session, 2026-11-03: his load after the start put the slot's old bags back).
                    if (const int reload = TestEnvInt("DC_LOBBY_TEST_RELOAD_SLOT", -1); reload >= 0 && !g.new_game) {
                        // coop-worldkeys (DC_LOBBY_TEST_SAVE_FIRST=1): the slot written first, as the save screen does, so the
                        // reload reads back what this start saved (the ring in coop-p2.dat).
                        std::fprintf(stderr, "lobby: test reload of slot %d after the start: %s\n", reload, SaveSlotReadNumbered(reload) ? "read" : "not read");
                        coop::ProfileBagsSay("after the test reload");
                    }
                    HandOffLocalSeats();
                }
                // coop-padpick (Jep, 2026-11-12): a start where no other seat is a player on this PC hands no controller to
                // anyone, so the host is a lone player again and plays every controller (netplay.cpp PadsLone); with
                // one, each keeps its own.
                bool local_seat = false;

                for (int s = 1; s < kSeats; s++) {
                    local_seat = local_seat || (g.seats[s].present && g.seats[s].local);
                }
                if (result == Result::Start && !g.guest && !local_seat) {
                    std::fprintf(stderr, "lobby: no other seat on this PC: the host plays every controller\n");
                    NetplayLobbyPinPad(-1);
                } else if (result != Result::Start && !g.guest) {
                    NetplayLobbyPinPad(-1);
                }
                std::fprintf(stderr, "lobby: %s\n", result == Result::Start ? "faded out: the game starts" : "faded out: back to the menu");
                // Test hook (DC_LOBBY_TEST_START_FILE=<file>): the start's go file once its fade is over, for a mock that
                // waits on it (DC_MOCK_STEAM_LOBBY_GO): Steam's lobby opens only after the whole start.
                if (const char *file = result == Result::Start ? TestEnv("DC_LOBBY_TEST_START_FILE") : nullptr) {
                    std::ofstream(file) << "start\n";
                }
                return result;
            }
            break;
        case Phase::Closed:
            break;
    }
    return Result::Running;
}

static void SetScreenshotAlpha(const char *alpha) {
#ifdef _WIN32
    _putenv_s("DC_SCREENSHOT_ALPHA", alpha);
#else
    if (*alpha != '\0') {
        setenv("DC_SCREENSHOT_ALPHA", alpha, 1);
    } else {
        unsetenv("DC_SCREENSHOT_ALPHA");
    }
#endif
}

static void TestBetweenAfterFrame() {
    BetweenTest &t = g_between;
    if (t.from < 0) {
        const char *spec = TestEnv("DC_LOBBY_TEST_BETWEEN");
        if (spec == nullptr || std::sscanf(spec, "%d:%d", &t.from, &t.to) != 2) {
            t.from = t.to = 1 << 30;
        }
    }
    const int k = g_ghost.frame;
    if (k < t.from - 1 || k > t.to) {
        t.last.clear();
        return;
    }
    std::vector<uint8_t> now, mid;
    uint32_t             w = 0, h = 0, mw = 0, mh = 0;
    if (!gfx::ReadbackFrame(now, w, h)) {
        t.last.clear();
        return;
    }
    if (t.last.size() == now.size() && k >= t.from) {
        SetScreenshotAlpha("0.5");
        const bool between = dc::app::GameScreenshot(mid, mw, mh);
        SetScreenshotAlpha("");
        if (between && mw == w && mh == h && mid.size() == now.size()) {
            const gfx::LogicalRect vis = gfx::VisibleLogicalRect(gfx::kMainTarget);
            const auto px = [&](float x) { return std::clamp(static_cast<int>((x - vis.x) / vis.w * static_cast<float>(w)), 0, static_cast<int>(w)); };
            const auto py = [&](float y) { return std::clamp(static_cast<int>((y - vis.y) / vis.h * static_cast<float>(h)), 0, static_cast<int>(h)); };
            for (int s = 0; s < kSeats; s++) {
                if (!t.drawn[s]) {
                    continue;
                }
                const gfx::LogicalRect &r = t.well[s];
                const int               x0 = px(r.x), x1 = px(r.x + r.w), y0 = py(r.y), y1 = py(r.y + r.h);
                const int               reach = std::max(1, static_cast<int>(6.0f * static_cast<float>(w) / vis.w)); // (6 of 640 across)
                const int               step = std::max(1, reach / 4);
                long                    off = 0;
                for (int y = y0; y < y1; y++) {
                    for (int x = x0; x < x1; x++) {
                        const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 4;
                        bool              near = false; // (a pixel of either tick about it, the same colour: a model moved, not one come from nowhere)
                        for (int dy = -reach; dy <= reach && !near; dy += step) {
                            for (int dx = -reach; dx <= reach && !near; dx += step) {
                                const int yy = std::clamp(y + dy, y0, y1 - 1), xx = std::clamp(x + dx, x0, x1 - 1);
                                const std::size_t j = (static_cast<std::size_t>(yy) * w + xx) * 4;
                                for (const std::vector<uint8_t> *tick : {&t.last, &now}) {
                                    int d = 0;
                                    for (int c = 0; c < 3; c++) {
                                        d = std::max(d, std::abs(mid[i + c] - (*tick)[j + c]));
                                    }
                                    near = near || d <= 48;
                                }
                            }
                        }
                        off += near ? 0 : 1;
                    }
                }
                std::fprintf(stderr, "lobby: test: between frame %d seat %d: %ld pixels off both ticks\n", k, s + 1, off);
            }
        }
    }
    t.last = std::move(now);
}

void TestGhostAfterFrame() {
    TestBetweenAfterFrame(); // (coop-pt6roulette's hook, after each frame too)
    GhostTest &t = g_ghost;
    const int  k = t.frame - GhostAt(); // (-1: the last frame drawn with them, 0: the first without, 20: settled)
    if (GhostAt() < 0 || (k != -1 && k != 0 && k != 20)) {
        return;
    }
    std::vector<uint8_t> rgba;
    uint32_t             w = 0, h = 0;
    if (!gfx::ReadbackFrame(rgba, w, h)) {
        return;
    }
    if (k == -1) {
        t.shown = std::move(rgba);
        return;
    }
    if (k == 0) {
        t.gone = std::move(rgba);
        return;
    }
    const gfx::LogicalRect vis = gfx::VisibleLogicalRect(gfx::kMainTarget);
    const auto px = [&](float x) { return std::clamp(static_cast<int>((x - vis.x) / vis.w * static_cast<float>(w)), 0, static_cast<int>(w)); };
    const auto py = [&](float y) { return std::clamp(static_cast<int>((y - vis.y) / vis.h * static_cast<float>(h)), 0, static_cast<int>(h)); };
    double     moved = 0.0, left = 0.0;
    long       pixels = 0;
    if (t.shown.size() == rgba.size() && t.gone.size() == rgba.size()) {
        for (int y = py(t.well.y); y < py(t.well.y + t.well.h); y++) {
            for (int x = px(t.well.x); x < px(t.well.x + t.well.w); x++) {
                const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 4;
                int               change = 0, still = 0;
                for (int c = 0; c < 3; c++) {
                    change += std::abs(t.shown[i + c] - rgba[i + c]);
                    still += std::abs(t.gone[i + c] - rgba[i + c]);
                }
                if (std::max({std::abs(t.shown[i] - rgba[i]), std::abs(t.shown[i + 1] - rgba[i + 1]), std::abs(t.shown[i + 2] - rgba[i + 2])}) > 48) {
                    moved += change;
                    left += still;
                    pixels++;
                }
            }
        }
    }
    std::fprintf(stderr, "lobby: test: ghost %.3f of the models a frame after they went (%ld pixels)\n", moved > 0.0 ? left / moved : -1.0, pixels);
}
