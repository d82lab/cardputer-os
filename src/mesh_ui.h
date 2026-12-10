// D82 Air - Mesh: Meshtastic üzenetküldő a C6L node-hoz (Bluetooth)
// A .D82 Ghostline felülete, D82 Air appként. (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"
#include "mesh.h"

namespace gl {
static constexpr uint32_t C_BG     = 0x0A0E13;
static constexpr uint32_t C_PANEL  = 0x141C26;
static constexpr uint32_t C_SEL    = 0x1E3442;
static constexpr uint32_t C_LINE   = 0x26323F;
static constexpr uint32_t C_TEXT   = 0xE6EDF3;
static constexpr uint32_t C_DIM    = 0x7D8A97;
static constexpr uint32_t C_ACCENT = 0x00E5FF;  // .D82 ciánkék
static constexpr uint32_t C_ACC2   = 0xFF8A00;  // .D82 narancs
static constexpr uint32_t C_OK     = 0x3DDC84;
static constexpr uint32_t C_WARN   = 0xFFC400;
static constexpr uint32_t C_ERR    = 0xFF4D5E;
static constexpr uint32_t C_MINE   = 0x0F2A33;

#define F_BODY  (&fonts::efontJA_12)
#define F_BOLD  (&fonts::efontJA_12_b)
#define F_SMALL (&fonts::efontJA_10)
#define F_BIG   (&fonts::FreeSansBold18pt7b)  // csak a PIN szamjegyeihez (helytakarekos)
#define F_MID   (&fonts::efontJA_12_b)        // helytakarekos: a 16-os japan font ~0,5 MB
#define F_HUNT  (&fonts::FreeSansBold12pt7b)  // Jelvadász: nagy SNR-szám

static const int W = 240, H = 135, HDR = 16, FTR = 12;

typedef lgfx::textdatum_t TD;
typedef lgfx::textdatum_t TD;
static bool wantExit = false;

enum Screen { SC_SPLASH, SC_LINK, SC_SCAN, SC_PIN, SC_HOME, SC_NODES, SC_CHAT, SC_MENU, SC_SETTINGS, SC_ABOUT, SC_HUNT };
static Screen   huntBack = SC_MENU;
static Screen   scr = SC_SPLASH;
static bool     dirty = true;
static uint32_t lastChange = 0;
static uint32_t lastDraw = 0;

static int      sel = 0, top = 0;   // listaválasztás
static int      chatScroll = 0;     // sorok alulról
static String   input;              // üzenet szerkesztés
static String   pinBuf;
static bool     chatIsChannel = true;
static uint32_t chatKey = 0;
static int      confirmForget = 0;
static uint32_t splashUntil = 0;

static uint32_t lastKeyMs = 0;
static bool     screenOff = false;

static void go(Screen s) { scr = s; sel = 0; top = 0; dirty = true; }

// ---------------------------------------------------------------- UTF-8 segédek
static void popUtf8(String& s) {
    int n = s.length();
    if (!n) return;
    int i = n - 1;
    while (i > 0 && (((uint8_t)s[i]) & 0xC0) == 0x80) i--;
    s.remove(i);
}
static String lastUtf8(const String& s) {
    int n = s.length();
    if (!n) return "";
    int i = n - 1;
    while (i > 0 && (((uint8_t)s[i]) & 0xC0) == 0x80) i--;
    return s.substring(i);
}
// Ékezet: Opt + magánhangzó → ékezetes; Opt magában → az utolsó betű ékezetét lépteti
static const char* const ACC[][5] = {
    {"a", "á", nullptr}, {"e", "é", nullptr}, {"i", "í", nullptr},
    {"o", "ó", "ö", "ő", nullptr}, {"u", "ú", "ü", "ű", nullptr},
    {"A", "Á", nullptr}, {"E", "É", nullptr}, {"I", "Í", nullptr},
    {"O", "Ó", "Ö", "Ő", nullptr}, {"U", "Ú", "Ü", "Ű", nullptr},
};
static bool cycleAccent(String& s) {
    String last = lastUtf8(s);
    for (auto& row : ACC) {
        for (int i = 0; row[i]; i++) {
            if (last == row[i]) {
                const char* nx = row[i + 1] ? row[i + 1] : row[0];
                popUtf8(s);
                s += nx;
                return true;
            }
        }
    }
    return false;
}
static const char* accentOf(char c) {
    for (auto& row : ACC) if (row[0][0] == c && row[0][1] == 0) return row[1];
    return nullptr;
}

// ---------------------------------------------------------------- idő (Budapest)
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}
static uint32_t toLocal(uint32_t utc) {
    time_t t = utc;
    struct tm g;
    gmtime_r(&t, &g);
    int y = g.tm_year + 1900;
    int64_t mar = daysFromCivil(y, 3, 31);  mar -= (mar + 4) % 7;   // márc. utolsó vasárnap
    int64_t oct = daysFromCivil(y, 10, 31); oct -= (oct + 4) % 7;   // okt. utolsó vasárnap
    int64_t start = mar * 86400 + 3600, end = oct * 86400 + 3600;
    bool cest = (int64_t)utc >= start && (int64_t)utc < end;
    return utc + (cest ? 7200 : 3600);
}
static String fmtAgo(uint32_t sec) {
    if (sec < 60) return "most";
    if (sec < 3600) return String(sec / 60) + "p";
    if (sec < 86400) return String(sec / 3600) + "ó";
    return String(sec / 86400) + "n";
}
static String fmtMsgTime(const mesh::Msg& m) {
    if (m.epoch) {
        time_t t = toLocal(m.epoch);
        struct tm g;
        gmtime_r(&t, &g);
        char b[8];
        snprintf(b, sizeof(b), "%02d:%02d", g.tm_hour, g.tm_min);
        return b;
    }
    return fmtAgo((millis() - m.ms) / 1000);
}
static String nodeAge(const mesh::Node& n) {
    uint32_t now = mesh::nowEpoch();
    if (n.heardMs) return fmtAgo((millis() - n.heardMs) / 1000);
    if (now && n.lastHeard && now >= n.lastHeard) return fmtAgo(now - n.lastHeard);
    return "-";
}

// ---------------------------------------------------------------- rajz segédek
static void text(int x, int y, const String& s, uint32_t col, const lgfx::IFont* f = F_BODY,
                 TD d = TD::top_left) {
    cv.setFont(f);
    cv.setTextColor(col);
    cv.setTextDatum(d);
    cv.drawString(s, x, y);
}
// levágás pixelszélességre (UTF-8 biztos)
static String fit(const String& s, int maxW, const lgfx::IFont* f = F_BODY) {
    cv.setFont(f);
    if (cv.textWidth(s) <= maxW) return s;
    String t = s;
    while (t.length() && cv.textWidth(t + "…") > maxW) popUtf8(t);
    return t + "…";
}
static std::vector<String> wrap(const String& s, int maxW, const lgfx::IFont* f = F_BODY) {
    std::vector<String> out;
    cv.setFont(f);
    String line, word;
    auto flushWord = [&]() {
        if (!word.length()) return;
        String cand = line.length() ? line + " " + word : word;
        if (cv.textWidth(cand) <= maxW) { line = cand; word = ""; return; }
        if (line.length()) { out.push_back(line); line = ""; }
        // túl hosszú szó → betűnként tördelés
        while (cv.textWidth(word) > maxW) {
            String part;
            int i = 0;
            while (i < (int)word.length()) {
                int j = i + 1;
                while (j < (int)word.length() && (((uint8_t)word[j]) & 0xC0) == 0x80) j++;
                String nx = part + word.substring(i, j);
                if (cv.textWidth(nx) > maxW && part.length()) break;
                part = nx; i = j;
            }
            out.push_back(part);
            word = word.substring(i);
        }
        line = word; word = "";
    };
    for (int i = 0; i < (int)s.length(); i++) {
        char c = s[i];
        if (c == '\n') { flushWord(); out.push_back(line); line = ""; }
        else if (c == ' ') flushWord();
        else word += c;
    }
    flushWord();
    if (line.length() || out.empty()) out.push_back(line);
    return out;
}

static void drawBattery(int x, int y) {
    int lvl = M5.Power.getBatteryLevel();
    if (lvl < 0) return;
    uint32_t col = lvl > 40 ? C_OK : (lvl > 15 ? C_WARN : C_ERR);
    cv.drawRect(x, y, 18, 9, C_DIM);
    cv.fillRect(x + 18, y + 3, 2, 3, C_DIM);
    cv.fillRect(x + 2, y + 2, (14 * lvl) / 100, 5, col);
}

static void drawHeader(const String& title) {
    cv.fillRect(0, 0, W, HDR, C_PANEL);
    cv.drawFastHLine(0, HDR - 1, W, C_ACCENT);
    text(4, 2, ".D82", C_ACC2, F_BOLD);
    text(34, 2, fit(title, 120, F_BOLD), C_TEXT, F_BOLD);

    // kapcsolat jelző
    mesh::LinkState st = mesh::state();
    uint32_t col = st == mesh::L_READY ? C_OK
                 : (st == mesh::L_IDLE ? C_ERR : C_WARN);
    int x = W - 26;
    drawBattery(x, 3);
    x -= 10;
    cv.fillCircle(x, 7, 3, col);
    uint16_t un = mesh::totalUnread();
    if (un && scr != SC_HOME) {
        String b = String(un > 99 ? 99 : un);
        cv.setFont(F_SMALL);
        int bw = cv.textWidth(b) + 6;
        x -= 6 + bw;
        cv.fillRoundRect(x, 2, bw, 11, 5, C_ACC2);
        text(x + bw / 2, 3, b, C_BG, F_SMALL, TD::top_center);
    }
}

static void drawFooter(const String& hint) {
    cv.fillRect(0, H - FTR, W, FTR, C_PANEL);
    text(4, H - FTR + 1, fit(hint, W - 8, F_SMALL), C_DIM, F_SMALL);
}

static void listScroll(int count, int visible) {
    if (count <= 0) { sel = 0; top = 0; return; }
    if (sel < 0) sel = count - 1;
    if (sel >= count) sel = 0;
    if (sel < top) top = sel;
    if (sel >= top + visible) top = sel - visible + 1;
    if (top < 0) top = 0;
}

// ---------------------------------------------------------------- adatnézetek
struct HomeItem { bool channel; uint32_t key; };
static std::vector<HomeItem> homeItems() {
    std::vector<HomeItem> v;
    auto& cs = mesh::convs();
    std::vector<const mesh::Conv*> ch, dm;
    for (auto& c : cs) (c.channel ? ch : dm).push_back(&c);
    std::sort(ch.begin(), ch.end(), [](auto a, auto b) { return a->key < b->key; });
    std::sort(dm.begin(), dm.end(), [](auto a, auto b) { return a->seq > b->seq; });
    for (auto c : ch) v.push_back({true, c->key});
    for (auto c : dm) v.push_back({false, c->key});
    return v;
}
static std::vector<uint32_t> nodeOrder() {
    std::vector<uint32_t> v;
    std::vector<mesh::Node*> ns;
    for (auto& n : mesh::nodes()) if (n.num != mesh::myNum()) ns.push_back(&n);
    uint32_t now = mesh::nowEpoch();
    auto age = [&](mesh::Node* n) -> uint32_t {
        if (n->heardMs) return (millis() - n->heardMs) / 1000;
        if (now && n->lastHeard && now >= n->lastHeard) return now - n->lastHeard;
        return 0xFFFFFFFF;
    };
    std::sort(ns.begin(), ns.end(), [&](mesh::Node* a, mesh::Node* b) {
        if (a->favorite != b->favorite) return a->favorite;
        return age(a) < age(b);
    });
    for (auto n : ns) v.push_back(n->num);
    return v;
}

static void drawLink() {
    cv.fillScreen(C_BG);
    drawHeader("Kapcsolat");
    mesh::LinkState st = mesh::state();
    String name = mesh::savedName();
    text(W / 2, 28, fit(name.length() ? name : String("Meshtastic node"), W - 16, F_BOLD), C_TEXT, F_BOLD, TD::top_center);
    text(W / 2, 52, mesh::stateText(), C_ACCENT, F_MID, TD::top_center);
    if (st == mesh::L_CONFIG) {
        text(W / 2, 76, String("Node-ok: ") + mesh::configProgress(), C_DIM, F_BODY, TD::top_center);
    }
    // futó csík
    int t = (millis() / 12) % (W + 60);
    cv.fillRect(0, 96, W, 3, C_PANEL);
    cv.fillRect(t - 60, 96, 60, 3, C_ACCENT);
    if (mesh::lastError()[0]) {
        auto lines = wrap(mesh::lastError(), W - 16, F_SMALL);
        for (size_t i = 0; i < lines.size() && i < 2; i++)
            text(W / 2, 102 + i * 11, lines[i], C_ERR, F_SMALL, TD::top_center);
    }
    drawFooter("Esc: mégse");
}

static void drawScan() {
    cv.fillScreen(C_BG);
    drawHeader("Node keresése");
    auto f = mesh::found();
    const int rowH = 20, y0 = HDR + 2, vis = 5;
    listScroll((int)f.size(), vis);
    if (f.empty()) {
        bool scanning = mesh::state() == mesh::L_SCANNING;
        text(W / 2, 40, scanning ? "Keresés..." : "Nem találtam node-ot", C_TEXT, F_BOLD, TD::top_center);
        auto lines = wrap("Kapcsold be a C6L-t, és zárd be a telefonos Meshtastic appot (egyszerre csak egy eszköz kapcsolódhat).", W - 20, F_SMALL);
        for (size_t i = 0; i < lines.size() && i < 4; i++) text(W / 2, 62 + i * 12, lines[i], C_DIM, F_SMALL, TD::top_center);
    }
    for (int i = top; i < (int)f.size() && i < top + vis; i++) {
        int y = y0 + (i - top) * rowH;
        if (i == sel) cv.fillRoundRect(2, y, W - 4, rowH - 2, 4, C_SEL);
        text(8, y + 3, fit(f[i].name.c_str(), 160), C_TEXT);
        uint32_t col = f[i].rssi > -70 ? C_OK : (f[i].rssi > -85 ? C_WARN : C_ERR);
        text(W - 8, y + 4, String(f[i].rssi) + " dBm", col, F_SMALL, TD::top_right);
    }
    if (mesh::lastError()[0] && !f.empty()) text(4, H - FTR - 12, fit(mesh::lastError(), W - 8, F_SMALL), C_ERR, F_SMALL);
    drawFooter(mesh::state() == mesh::L_SCANNING ? "Enter: csatlakozás · Esc: menü" : "Enter: csatlakozás · R: újra · Esc: menü");
}

static void drawPin() {
    cv.fillScreen(C_BG);
    drawHeader("Párosítás");
    auto lines = wrap("Írd be a node kijelzőjén látható 6 jegyű PIN-kódot:", W - 16, F_BODY);
    for (size_t i = 0; i < lines.size() && i < 2; i++) text(W / 2, 22 + i * 14, lines[i], C_TEXT, F_BODY, TD::top_center);
    const int bw = 28, gap = 6, x0 = (W - (6 * bw + 5 * gap)) / 2, y = 60;
    for (int i = 0; i < 6; i++) {
        int x = x0 + i * (bw + gap);
        bool cur = i == (int)pinBuf.length();
        cv.drawRoundRect(x, y, bw, 34, 5, cur ? C_ACCENT : C_LINE);
        if (i < (int)pinBuf.length()) text(x + bw / 2, y + 5, String(pinBuf[i]), C_ACC2, F_BIG, TD::top_center);
    }
    drawFooter("Enter: párosítás · Backspace: törlés · Esc: mégse");
}

static void drawHome() {
    cv.fillScreen(C_BG);
    drawHeader(mesh::state() == mesh::L_READY ? mesh::myName() : String(mesh::stateText()));
    auto items = homeItems();
    const int rowH = 22, y0 = HDR + 1, vis = 5;
    listScroll((int)items.size(), vis);
    if (items.empty()) {
        text(W / 2, 50, "Még nincs beszélgetés", C_DIM, F_BODY, TD::top_center);
    }
    for (int i = top; i < (int)items.size() && i < top + vis; i++) {
        mesh::Conv* c = mesh::convFor(items[i].channel, items[i].key, false);
        if (!c) continue;
        int y = y0 + (i - top) * rowH;
        if (i == sel) cv.fillRoundRect(2, y, W - 4, rowH - 1, 4, C_SEL);
        uint32_t tc = c->channel ? C_ACCENT : C_TEXT;
        String title = mesh::convTitle(*c);
        if (!c->channel) { mesh::Node* n = mesh::node(c->key); if (n && n->favorite) title = String("★ ") + title; }
        text(8, y + 1, fit(title, 150, F_BOLD), tc, F_BOLD);
        if (!c->msgs.empty()) {
            const mesh::Msg& m = c->msgs.back();
            String pv;
            if (m.mine) pv = "Te: ";
            else if (c->channel) { pv = mesh::nodeLabel(m.from, true); pv += ": "; }
            pv += m.text;
            pv.replace("\n", " ");
            text(8, y + 12, fit(pv, 180, F_SMALL), C_DIM, F_SMALL);
            text(W - 8, y + 2, fmtMsgTime(m), C_DIM, F_SMALL, TD::top_right);
        }
        if (c->unread) {
            String b = String(c->unread > 99 ? 99 : c->unread);
            cv.setFont(F_SMALL);
            int bw = cv.textWidth(b) + 8;
            cv.fillRoundRect(W - 8 - bw, y + 11, bw, 10, 5, C_ACC2);
            text(W - 8 - bw / 2, y + 11, b, C_BG, F_SMALL, TD::top_center);
        }
    }
    drawFooter("Enter: megnyitás · Tab: node-ok · Esc: menü");
}

static void drawNodes() {
    cv.fillScreen(C_BG);
    auto order = nodeOrder();
    drawHeader(String("Node-ok (") + order.size() + ")");
    const int rowH = 22, y0 = HDR + 1, vis = 5;
    listScroll((int)order.size(), vis);
    if (order.empty()) text(W / 2, 50, "Még nem látok más node-ot", C_DIM, F_BODY, TD::top_center);
    for (int i = top; i < (int)order.size() && i < top + vis; i++) {
        mesh::Node* n = mesh::node(order[i]);
        if (!n) continue;
        int y = y0 + (i - top) * rowH;
        if (i == sel) cv.fillRoundRect(2, y, W - 4, rowH - 1, 4, C_SEL);
        String sn = n->shortName.length() ? n->shortName : String("?");
        cv.fillRoundRect(6, y + 3, 34, 15, 4, n->favorite ? C_ACC2 : C_LINE);
        text(23, y + 4, fit(sn, 32, F_SMALL), n->favorite ? C_BG : C_TEXT, F_SMALL, TD::top_center);
        text(46, y + 1, fit(mesh::nodeLabel(n->num), 120, F_BODY), C_TEXT, F_BODY);
        String info;
        if (n->hops == 0) info = "közvetlen";
        else if (n->hops > 0) info = String((int)n->hops) + " ugrás";
        if (n->snr != 0) { if (info.length()) info += " · "; info += "SNR "; info += String(n->snr, 1); }
        text(46, y + 12, fit(info, 140, F_SMALL), C_DIM, F_SMALL);
        text(W - 8, y + 4, nodeAge(*n), C_DIM, F_SMALL, TD::top_right);
    }
    drawFooter("Enter: üzenet · F: kedvenc · J: jelvadász · Esc");
}

struct ChatLine { String s; uint32_t col; bool right; const lgfx::IFont* f; bool meta; };
static void drawChat() {
    cv.fillScreen(C_BG);
    mesh::Conv* c = mesh::convFor(chatIsChannel, chatKey, true);
    if (!c) { go(SC_HOME); return; }
    String title = mesh::convTitle(*c);
    if (!c->channel) {
        mesh::Node* n = mesh::node(c->key);
        if (n && n->hops == 0) title += " · közv.";
        else if (n && n->hops > 0) { title += " · "; title += String((int)n->hops); title += " ugr."; }
    }
    drawHeader(title);

    // sorok összeállítása
    const int inputH = 16;
    const int areaTop = HDR + 1, areaBot = H - inputH - 1;
    const int maxW = W - 16;
    std::vector<ChatLine> lines;
    for (auto& m : c->msgs) {
        String meta = fmtMsgTime(m);
        if (!m.mine) meta = mesh::nodeLabel(m.from) + " · " + meta;
        else {
            if (m.status == mesh::MS_OK) meta += " ✓";
            else if (m.status == mesh::MS_FAIL) meta += String(" ! ") + mesh::errText(m.err);
            else meta += " …";
        }
        uint32_t mc = m.mine ? (m.status == mesh::MS_FAIL ? C_ERR : C_DIM) : C_ACCENT;
        lines.push_back({meta, mc, m.mine, F_SMALL, true});
        for (auto& l : wrap(m.text, maxW - 10, F_BODY)) lines.push_back({l, C_TEXT, m.mine, F_BODY, false});
    }
    // magasságok alulról felfelé
    const int lhBody = 13, lhMeta = 11;
    int total = 0;
    for (auto& l : lines) total += l.meta ? lhMeta + 2 : lhBody;
    int areaH = areaBot - areaTop;
    int maxScroll = total > areaH ? total - areaH : 0;
    if (chatScroll > maxScroll) chatScroll = maxScroll;
    if (chatScroll < 0) chatScroll = 0;

    cv.setClipRect(0, areaTop, W, areaH);
    int y = areaBot + chatScroll;
    for (int i = (int)lines.size() - 1; i >= 0 && y > areaTop - 20; i--) {
        auto& l = lines[i];
        int lh = l.meta ? lhMeta + 2 : lhBody;
        y -= lh;
        if (y > areaBot) continue;
        int yy = l.meta ? y + 2 : y;
        if (l.right) {
            if (!l.meta) {
                cv.setFont(l.f);
                int tw = cv.textWidth(l.s);
                cv.fillRect(W - 10 - tw - 4, y, tw + 8, lh, C_MINE);
            }
            text(W - 6, yy, l.s, l.col, l.f, TD::top_right);
        } else {
            if (!l.meta) cv.drawFastVLine(5, y, lh, C_LINE);
            text(9, yy, l.s, l.col, l.f);
        }
    }
    cv.clearClipRect();
    if (c->msgs.empty())
        text(W / 2, 55, c->channel ? "Írj a csatornára!" : "Írj privát üzenetet!", C_DIM, F_BODY, TD::top_center);
    if (chatScroll > 0) text(W - 4, areaTop + 1, "▼", C_ACC2, F_SMALL, TD::top_right);

    // beviteli sor
    int iy = H - inputH;
    cv.fillRect(0, iy, W, inputH, C_PANEL);
    cv.drawFastHLine(0, iy, W, mesh::state() == mesh::L_READY ? C_ACCENT : C_LINE);
    cv.setFont(F_BODY);
    String shown = input;
    while (shown.length() && cv.textWidth(shown) > W - 46) shown.remove(0, 1);
    while (shown.length() && (((uint8_t)shown[0]) & 0xC0) == 0x80) shown.remove(0, 1);
    if (input.length() == 0) text(5, iy + 2, mesh::state() == mesh::L_READY ? "Üzenet..." : mesh::stateText(), C_DIM);
    else text(5, iy + 2, shown, C_TEXT);
    if ((millis() / 500) % 2) {
        int cx = 5 + (input.length() ? cv.textWidth(shown) : 0) + 1;
        cv.fillRect(cx, iy + 3, 2, 11, C_ACCENT);
    }
    text(W - 4, iy + 3, String(200 - (int)input.length()), input.length() > 180 ? C_WARN : C_DIM, F_SMALL, TD::top_right);
}

// ---------------------------------------------------------------- Jelvadász
// Analóg SNR-műszer + Geiger-kattogás: minél jobb a jel, annál sűrűbben kattog.
// Célpont módban traceroute-tal pingeli a kiválasztott node-ot (mindkét irányt méri),
// passzív módban (nincs cél) bármelyik vett csomag jelét mutatja.
static const float    G_MIN = -20.f, G_MAX = 12.f;
static const uint16_t HUNT_IV[] = {10, 20, 30, 60};
struct Hunt {
    uint32_t target = 0;
    uint8_t  ivIdx = 1;
    bool     sound = true;
    float    needle = G_MIN - 2, value = G_MIN;
    bool     alive = false;
    uint32_t lastGoodMs = 0;
    float    back = NAN, to = NAN;
    uint32_t toMs = 0;
    int      rssi = 0;
    int8_t   hops = -1;
    uint32_t from = 0;
    float    peak = NAN;
    uint16_t sent = 0, got = 0;
    uint32_t pendingId = 0, pendingAt = 0, nextPingAt = 0;
    float    hist[40];
    uint8_t  histN = 0;
    uint32_t nextClick = 0, lastFrame = 0;
} HN;

static void huntHist(float v) {
    if (HN.histN < 40) HN.hist[HN.histN++] = v;
    else { memmove(HN.hist, HN.hist + 1, 39 * sizeof(float)); HN.hist[39] = v; }
}
static void huntReset() {
    HN.peak = NAN; HN.sent = HN.got = 0; HN.histN = 0; HN.alive = false;
    HN.back = HN.to = NAN; HN.rssi = 0; HN.hops = -1; HN.from = 0; HN.pendingId = 0;
    HN.nextPingAt = millis() + 300;
}
static void huntEnter(uint32_t target, Screen back) {
    if (target != HN.target) { HN.target = target; huntReset(); }
    HN.nextPingAt = millis() + 300;
    huntBack = back;
    mesh::RxSample x; while (mesh::takeRx(x)) {}
    mesh::HuntResult h; while (mesh::takeHunt(h)) {}
    go(SC_HUNT);
}
static void huntRecord() {
    float v = HN.back;
    if (!isnan(HN.to) && millis() - HN.toMs < (uint32_t)HUNT_IV[HN.ivIdx] * 2500) v = isnan(v) ? HN.to : fminf(v, HN.to);
    if (isnan(v)) return;
    HN.value = v;
    HN.alive = true;
    HN.lastGoodMs = millis();
    if (isnan(HN.peak) || v > HN.peak) HN.peak = v;
    huntHist(v);
}
static void huntTone(uint16_t f, uint32_t ms) { if (HN.sound) beep(f, ms); }

static void huntLoop(bool active) {
    uint32_t now = millis();
    mesh::RxSample x;
    while (mesh::takeRx(x)) {
        if (!active) continue;
        if (HN.target && x.from != HN.target) continue;
        HN.back = x.snr; HN.rssi = x.rssi; HN.hops = x.hops; HN.from = x.from;
        huntRecord();
    }
    mesh::HuntResult h;
    while (mesh::takeHunt(h)) {
        if (!active || h.reqId != HN.pendingId) continue;
        HN.pendingId = 0;
        if (h.ok) {
            HN.got++;
            HN.back = h.snrBack; HN.rssi = h.rssiBack; HN.hops = h.hops; HN.from = HN.target;
            if (h.hasTowards) { HN.to = h.snrTowards; HN.toMs = now; }
            huntRecord();
            huntTone(2400, 35);
        } else { huntHist(NAN); huntTone(320, 140); }
    }
    if (!active) return;
    uint32_t iv = (uint32_t)HUNT_IV[HN.ivIdx] * 1000;
    if (HN.target && mesh::state() == mesh::L_READY && (int32_t)(now - HN.nextPingAt) >= 0) {
        if (HN.pendingId) { huntHist(NAN); huntTone(320, 140); HN.pendingId = 0; }   // elveszett
        uint32_t id = 0;
        if (mesh::sendTraceroute(HN.target, id)) { HN.pendingId = id; HN.pendingAt = now; HN.sent++; }
        HN.nextPingAt = now + iv;
    }
    uint32_t holdMs = HN.target ? std::max<uint32_t>(iv * 5 / 2, 25000) : 60000;
    HN.alive = HN.lastGoodMs && now - HN.lastGoodMs < holdMs;

    // Geiger-kattogás (Poisson-eloszlású időközök)
    if (HN.alive && (int32_t)(now - HN.nextClick) >= 0) {
        float q = constrain((HN.value - G_MIN) / 30.f, 0.f, 1.f);
        float rate = 0.8f + 28.f * q * q;
        float u = (esp_random() % 10000 + 1) / 10001.f;
        HN.nextClick = now + std::max<uint32_t>(15, (uint32_t)(-logf(u) / rate * 1000.f));
        huntTone(3800 + esp_random() % 1600, 3);
    }
    // mutató animáció ~30 fps
    if (now - HN.lastFrame >= 33) {
        HN.lastFrame = now;
        float t = HN.alive ? HN.value : G_MIN - 2;
        HN.needle += (t - HN.needle) * 0.14f;
        if (HN.alive) HN.needle += ((int)(esp_random() % 100) - 50) / 160.f;
        dirty = true;
    }
}

static uint32_t qualColor(float v) {
    if (v > 0) return C_OK;
    if (v > -7) return 0x9BE15D;
    if (v > -12) return C_WARN;
    if (v > -16) return C_ACC2;
    return C_ERR;
}
static const char* qualText(float v) {
    if (v > 0) return "KIVÁLÓ";
    if (v > -7) return "JÓ";
    if (v > -12) return "KÖZEPES";
    if (v > -16) return "GYENGE";
    return "HATÁRON";
}
static float gAngle(float v) { v = constrain(v, G_MIN - 2, G_MAX + 1); return 180.f + (v - G_MIN) / (G_MAX - G_MIN) * 180.f; }
static void polar(int cx, int cy, float r, float deg, int& x, int& y) {
    float a = deg * (float)M_PI / 180.f; x = cx + (int)lroundf(cosf(a) * r); y = cy + (int)lroundf(sinf(a) * r);
}

static void drawHunt() {
    cv.fillScreen(C_BG);
    drawHeader("Jelvadász");
    const int cx = 74, cy = 118, R = 58;
    // színes skála
    struct Band { float a, b; uint32_t c; } bands[] = {
        {G_MIN, -16, C_ERR}, {-16, -12, C_ACC2}, {-12, -7, C_WARN}, {-7, 0, 0x9BE15D}, {0, G_MAX, C_OK}};
    for (auto& b : bands) cv.fillArc(cx, cy, R - 6, R, gAngle(b.a), gAngle(b.b), b.c);
    cv.drawArc(cx, cy, R + 1, R + 1, 180, 360, C_LINE);
    for (int v = (int)G_MIN; v <= (int)G_MAX; v += 2) {
        int x0, y0, x1, y1;
        bool big = v % 10 == 0;
        polar(cx, cy, R - 7, gAngle(v), x0, y0);
        polar(cx, cy, R - (big ? 13 : 10), gAngle(v), x1, y1);
        cv.drawLine(x0, y0, x1, y1, big ? C_TEXT : C_DIM);
        if (big) {
            int lx, ly; polar(cx, cy, R - 21, gAngle(v), lx, ly);
            text(lx, ly - 4, v > 0 ? String("+") + v : String(v), C_DIM, F_SMALL, TD::top_center);
        }
    }
    text(cx, cy - 26, "dB SNR", C_DIM, F_SMALL, TD::top_center);
    // csúcs-jelölő
    if (!isnan(HN.peak)) {
        int x0, y0, x1, y1;
        polar(cx, cy, R + 3, gAngle(HN.peak), x0, y0);
        polar(cx, cy, R - 8, gAngle(HN.peak), x1, y1);
        cv.drawWideLine(x0, y0, x1, y1, 1.2f, C_ACCENT);
    }
    // mutató
    int tx, ty; polar(cx, cy, R - 3, gAngle(HN.needle), tx, ty);
    cv.drawWideLine(cx + 1, cy + 1, tx + 1, ty + 1, 1.6f, 0x000000);
    cv.drawWideLine(cx, cy, tx, ty, 1.6f, HN.alive ? C_TEXT : C_DIM);
    cv.fillCircle(cx, cy, 5, C_ACC2);
    cv.drawFastHLine(cx - R - 2, cy, 2 * R + 4, C_LINE);

    // fent bal: cél + minősítés
    String tgt = HN.target ? mesh::nodeLabel(HN.target) : String("bárki (passzív)");
    text(4, HDR + 2, fit(String("Cél: ") + tgt, 142, F_SMALL), C_DIM, F_SMALL);
    if (HN.alive) text(cx, HDR + 14, qualText(HN.value), qualColor(HN.value), F_MID, TD::top_center);
    else text(cx, HDR + 16, HN.target ? (HN.sent ? "NINCS VÁLASZ" : "INDUL...") : "FÜLELEK...", C_DIM, F_BOLD, TD::top_center);
    if (!isnan(HN.peak)) text(cx, HDR + 32, String("csúcs ") + String(HN.peak, 1) + " dB", C_ACCENT, F_SMALL, TD::top_center);

    // jobb panel
    const int px = 150;
    cv.drawFastVLine(px - 5, HDR + 2, H - HDR - FTR - 4, C_LINE);
    text(px, HDR + 2, "SNR", C_DIM, F_SMALL);
    if (HN.target) {
        String st;
        if (mesh::state() != mesh::L_READY) st = "nincs node";
        else if (HN.pendingId) st = ((millis() / 300) % 2) ? "ping ●" : "ping ○";
        else st = String("ping ") + std::max<int32_t>(0, (int32_t)(HN.nextPingAt - millis()) / 1000) + "mp";
        text(W - 4, HDR + 2, st, HN.pendingId ? C_ACC2 : C_DIM, F_SMALL, TD::top_right);
    }
    text(px, HDR + 11, HN.alive ? String(HN.value, 1) : String("--"), HN.alive ? qualColor(HN.value) : C_DIM, F_HUNT);
    text(px, HDR + 37, HN.rssi ? String("RSSI ") + HN.rssi + " dBm" : String("RSSI --"), C_TEXT, F_SMALL);
    if (HN.target) {
        String od = isnan(HN.to) ? String("?") : String(HN.to, 1);
        String vi = isnan(HN.back) ? String("?") : String(HN.back, 1);
        text(px, HDR + 48, String("oda ") + od + " · vissza " + vi, C_TEXT, F_SMALL);
    } else if (HN.from) text(px, HDR + 48, fit(String("tőle: ") + mesh::nodeLabel(HN.from), W - px - 4, F_SMALL), C_TEXT, F_SMALL);
    if (HN.hops == 0) text(px, HDR + 59, "közvetlen", C_OK, F_SMALL);
    else if (HN.hops > 0) text(px, HDR + 59, String((int)HN.hops) + " ugrás – átjátszón!", C_WARN, F_SMALL);
    if (HN.target && HN.sent) text(px, HDR + 70, String("válasz ") + HN.got + "/" + HN.sent + " (" + (100 * HN.got / HN.sent) + "%)", C_DIM, F_SMALL);
    // előzmény-grafikon
    const int gx = px, gy = H - FTR - 22, gw = W - px - 4, gh = 19;
    cv.fillRect(gx, gy, gw, gh, C_PANEL);
    int zy = gy + gh - 1 - (int)((0 - G_MIN) / (G_MAX - G_MIN) * (gh - 1));
    for (int x = gx; x < gx + gw; x += 4) cv.drawPixel(x, zy, C_DIM);
    for (int i = 0; i < HN.histN; i++) {
        int x = gx + gw - (HN.histN - i) * 2;
        if (x < gx) continue;
        float v = HN.hist[i];
        if (isnan(v)) { cv.fillRect(x, gy + gh - 2, 2, 2, C_ERR); continue; }
        int hgt = 1 + (int)(constrain((v - G_MIN) / (G_MAX - G_MIN), 0.f, 1.f) * (gh - 2));
        cv.fillRect(x, gy + gh - hgt, 2, hgt, qualColor(v));
    }
    drawFooter(HN.target ? String("Enter ping · R nulláz · ,/ időköz ") + HUNT_IV[HN.ivIdx] + "mp · H hang"
                         : String("Node-listában J = cél · R nulláz · H hang · Esc"));
}

static const char* menuItems[] = {"Beszélgetések", "Node-ok", "Jelvadász", "Node keresése / párosítás", "Újracsatlakozás", "Kapcsolat bontása", "Mentett node elfelejtése", "Vissza az asztalra"};
static const int menuCount = 8;
static void drawMenu() {
    cv.fillScreen(C_BG);
    drawHeader("Menü");
    const int rowH = 15, y0 = HDR + 2, vis = 7;
    listScroll(menuCount, vis);
    for (int i = top; i < menuCount && i < top + vis; i++) {
        int y = y0 + (i - top) * rowH;
        if (i == sel) cv.fillRoundRect(2, y, W - 4, rowH - 1, 3, C_SEL);
        text(10, y + 1, (i == 6 && confirmForget) ? String("Enter újra = törlés") : String(menuItems[i]), (i == 6 && confirmForget) ? C_ERR : (i == sel ? C_ACCENT : C_TEXT));
    }
    drawFooter("Enter: választ · Esc: vissza");
}

struct Keys {
    bool esc, enter, back, tab, up, down, left, right, opt, optAlone, fn;
    std::vector<char> chars;
};

static void openChat(bool channel, uint32_t key) {
    chatIsChannel = channel; chatKey = key; chatScroll = 0;
    mesh::Conv* c = mesh::convFor(channel, key, true);
    if (c) mesh::markRead(*c);
    go(SC_CHAT);
}

static void startScanScreen() {
    mesh::disconnect();
    mesh::startScan();
    go(SC_SCAN);
}

static void handleKeys(const Keys& k) {
    // lista képernyőkön a sima ; . , / is nyíl
    bool listScr = scr != SC_CHAT && scr != SC_PIN;
    bool up = k.up, down = k.down, left = k.left, right = k.right;
    if (listScr && !k.fn) {
        for (char c : k.chars) {
            if (c == ';') up = true;
            if (c == '.') down = true;
            if (c == ',') left = true;
            if (c == '/') right = true;
        }
    }
    dirty = true;

    switch (scr) {
        case SC_LINK:
            if (k.esc) { mesh::disconnect(); go(SC_MENU); }
            break;

        case SC_SCAN: {
            auto f = mesh::found();
            if (up) sel--;
            if (down) sel++;
            if (k.esc) { mesh::stopScan(); go(mesh::state() == mesh::L_READY ? SC_HOME : SC_MENU); }
            else if (k.enter && sel >= 0 && sel < (int)f.size()) { mesh::connectTo(f[sel]); go(SC_LINK); }
            else for (char c : k.chars) if (c == 'r' || c == 'R') { mesh::startScan(); sel = 0; }
            break;
        }

        case SC_PIN:
            for (char c : k.chars) if (c >= '0' && c <= '9' && pinBuf.length() < 6) pinBuf += c;
            if (k.back && pinBuf.length()) pinBuf.remove(pinBuf.length() - 1);
            if (k.esc) { pinBuf = ""; mesh::cancelPin(); go(SC_SCAN); mesh::startScan(); }
            if (k.enter && pinBuf.length() == 6) {
                mesh::submitPin((uint32_t)pinBuf.toInt());
                pinBuf = "";
                go(SC_LINK);
            }
            break;

        case SC_HOME: {
            auto items = homeItems();
            if (up) sel--;
            if (down) sel++;
            if (k.tab) go(SC_NODES);
            else if (k.esc) go(SC_MENU);
            else if (k.enter && sel >= 0 && sel < (int)items.size()) openChat(items[sel].channel, items[sel].key);
            break;
        }

        case SC_NODES: {
            auto order = nodeOrder();
            if (up) sel--;
            if (down) sel++;
            if (k.tab || k.esc) go(SC_HOME);
            else if (k.enter && sel >= 0 && sel < (int)order.size()) openChat(false, order[sel]);
            else for (char c : k.chars) {
                if ((c == 'f' || c == 'F') && sel >= 0 && sel < (int)order.size()) mesh::toggleFavorite(order[sel]);
                if ((c == 'j' || c == 'J') && sel >= 0 && sel < (int)order.size()) { huntEnter(order[sel], SC_NODES); break; }
            }
            break;
        }

        case SC_CHAT: {
            mesh::Conv* c = mesh::convFor(chatIsChannel, chatKey, true);
            if (k.esc) { if (c) mesh::markRead(*c); input = ""; go(SC_HOME); break; }
            if (k.up) chatScroll += 26;
            if (k.down) chatScroll -= 26;
            if (k.back) popUtf8(input);
            if (k.optAlone) cycleAccent(input);
            for (char ch : k.chars) {
                if (input.length() >= 200) break;
                if (k.opt) { const char* a = accentOf(ch); if (a) { input += a; continue; } }
                if (ch >= 32 && ch < 127) input += ch;
            }
            while (input.length() > 200) popUtf8(input);
            if (k.enter && input.length() && c) {
                String t = input;
                t.trim();
                if (t.length() && mesh::sendText(*c, t)) { input = ""; chatScroll = 0; }
            }
            break;
        }

        case SC_HUNT:
            if (k.esc) { go(huntBack); break; }
            if (k.enter && HN.target) HN.nextPingAt = millis();
            if (right) HN.ivIdx = (HN.ivIdx + 1) % 4;
            if (left)  HN.ivIdx = (HN.ivIdx + 3) % 4;
            for (char c : k.chars) {
                if (c == 'r' || c == 'R') huntReset();
                if (c == 'h' || c == 'H') HN.sound = !HN.sound;
                if (c == 'p' || c == 'P') { HN.target = 0; huntReset(); }
            }
            break;

        case SC_MENU:
            if (up) { sel--; confirmForget = 0; }
            if (down) { sel++; confirmForget = 0; }
            if (k.esc) wantExit = true;
            else if (k.enter) {
                switch (sel) {
                    case 0: go(SC_HOME); break;
                    case 1: go(SC_NODES); break;
                    case 2: huntEnter(HN.target, SC_MENU); break;
                    case 3: startScanScreen(); break;
                    case 4: mesh::disconnect(); if (mesh::connectSaved()) go(SC_LINK); else startScanScreen(); break;
                    case 5: mesh::disconnect(); go(SC_HOME); break;
                    case 6:
                        if (!confirmForget) confirmForget = 1;
                        else { confirmForget = 0; mesh::forgetNode(); startScanScreen(); }
                        break;
                    case 7: wantExit = true; break;
                }
            }
            break;
    }
}

// állapotváltások (a Ghostline loop()-jából)
static void followLink() {
    static mesh::LinkState prev = mesh::L_IDLE;
    mesh::LinkState st = mesh::state();
    if (st != prev) {
        if (st == mesh::L_NEED_PIN) { pinBuf = ""; go(SC_PIN); }
        else if (st == mesh::L_READY && (scr == SC_LINK || scr == SC_PIN)) go(SC_HOME);
        else if (st == mesh::L_IDLE && (scr == SC_LINK || scr == SC_PIN)) { mesh::startScan(); go(SC_SCAN); }
        prev = st;
    }
}
static void drawScreen() {
    switch (scr) {
        case SC_LINK:  drawLink(); break;
        case SC_SCAN:  drawScan(); break;
        case SC_PIN:   drawPin(); break;
        case SC_HOME:  drawHome(); break;
        case SC_NODES: drawNodes(); break;
        case SC_CHAT:  drawChat(); break;
        case SC_HUNT:  drawHunt(); break;
        default:       drawMenu(); break;
    }
}
}  // namespace gl
