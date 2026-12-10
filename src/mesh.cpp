// .D82 Ghostline – Meshtastic BLE kliens réteg
// A node gyári Meshtastic firmware-en marad (pl. M5Stack Unit C6L); ez a Cardputer
// Bluetooth-kliensként csatlakozik hozzá, ugyanúgy, mint a telefonos Meshtastic app.
// © 2026 Dudik László · .D82lab
#include "mesh.h"
#include "pb.h"

#include <NimBLEDevice.h>
#include <Preferences.h>
#include <mutex>
#include <algorithm>

namespace mesh {

// --- Meshtastic BLE azonosítók (meshtastic.org/docs/development/device/client-api) ---
static const char* SVC_UUID      = "6ba1b218-15a8-461f-9fa8-5dcae273eafd";
static const char* TORADIO_UUID  = "f75c76d2-129e-4dad-a1dd-7866124401e7";
static const char* FROMRADIO_UUID= "2c55e69e-4993-11ed-b878-0242ac120002";
static const char* FROMNUM_UUID  = "ed9da18c-a800-4f66-a670-aa7547e34453";

static const uint32_t BROADCAST   = 0xFFFFFFFF;
static const size_t   MAX_MSGS    = 50;   // üzenet / beszélgetés
static const size_t   MAX_NODES   = 160;
static const size_t   MAX_CONVS   = 24;

// --- állapot ---
static LinkState   s_state = L_IDLE;
static String      s_error;
static uint32_t    s_change = 1;
static bool        s_newMsg = false;

static NimBLEClient*               s_client   = nullptr;
static NimBLERemoteCharacteristic* s_toRadio  = nullptr;
static NimBLERemoteCharacteristic* s_fromRadio= nullptr;
static NimBLERemoteCharacteristic* s_fromNum  = nullptr;

static std::string s_targetAddr;
static uint8_t     s_targetType = 0;
static std::string s_targetName;
static bool        s_connectPending = false;
static uint32_t    s_secureStart = 0;
static uint32_t    s_retryAt = 0;
// nem blokkoló (aszinkron) csatlakozás állapota
static volatile bool s_evConnected = false, s_evConnFail = false;
static bool        s_connWaiting = false;
static uint32_t    s_connStart = 0;
static bool        s_drain = false;   // van még olvasnivaló a node-on
static uint8_t     s_retries = 0;
static uint32_t    s_configNonce = 0;
static uint32_t    s_lastHeartbeat = 0;
static uint8_t     s_cfgNodes = 0;

// BLE-szálból jövő jelzések
static volatile bool s_evDisconnected = false;
static volatile bool s_evNeedPin      = false;
static volatile bool s_evAuthDone     = false;
static volatile bool s_evAuthOk       = false;
static volatile bool s_evFromNum      = false;

// keresés
static std::mutex          s_scanMx;
static std::vector<Found>  s_found;

// adatok
static uint32_t            s_myNum = 0;
static std::vector<Node>   s_nodes;
static std::vector<Conv>   s_convs;
static String              s_chName[8];
static uint8_t             s_chRole[8] = {0};
static uint32_t            s_seq = 1;
static uint32_t            s_epochAt = 0, s_epochMs = 0;

static Preferences         s_prefs;

// jelvadász pufferek (csak a fő szálból használva)
static RxSample            s_rxRing[16];
static uint8_t             s_rxHead = 0, s_rxTail = 0;
static HuntResult          s_huntRing[4];
static uint8_t             s_huntHead = 0, s_huntTail = 0;
static uint32_t            s_huntReq = 0;

static void pushRx(const RxSample& x) {
    s_rxRing[s_rxHead] = x;
    s_rxHead = (s_rxHead + 1) & 15;
    if (s_rxHead == s_rxTail) s_rxTail = (s_rxTail + 1) & 15;
}
static void pushHunt(const HuntResult& x) {
    s_huntRing[s_huntHead] = x;
    s_huntHead = (s_huntHead + 1) & 3;
    if (s_huntHead == s_huntTail) s_huntTail = (s_huntTail + 1) & 3;
}
bool takeRx(RxSample& x) {
    if (s_rxHead == s_rxTail) return false;
    x = s_rxRing[s_rxTail]; s_rxTail = (s_rxTail + 1) & 15; return true;
}
bool takeHunt(HuntResult& x) {
    if (s_huntHead == s_huntTail) return false;
    x = s_huntRing[s_huntTail]; s_huntTail = (s_huntTail + 1) & 3; return true;
}

static void touch() { s_change++; }
static void setState(LinkState st) { if (s_state != st) { s_state = st; touch(); } }
static void fail(const char* why) { s_error = why; touch(); }

// ---------------------------------------------------------------- callbacks
class ClientCB : public NimBLEClientCallbacks {
    void onConnect(NimBLEClient*) override { s_evConnected = true; }
    void onConnectFail(NimBLEClient*, int) override { s_evConnFail = true; }
    void onDisconnect(NimBLEClient*, int) override { s_evDisconnected = true; }
    void onPassKeyEntry(NimBLEConnInfo&) override { s_evNeedPin = true; }
    void onConfirmPasskey(NimBLEConnInfo& ci, uint32_t) override { NimBLEDevice::injectConfirmPasskey(ci, true); }
    void onAuthenticationComplete(NimBLEConnInfo& ci) override {
        s_evAuthOk   = ci.isEncrypted();
        s_evAuthDone = true;
    }
};
static ClientCB s_clientCB;

class ScanCB : public NimBLEScanCallbacks {
    void onResult(const NimBLEAdvertisedDevice* d) override {
        std::string name = d->getName();
        bool isMesh = d->isAdvertisingService(NimBLEUUID(SVC_UUID)) ||
                      name.rfind("Meshtastic", 0) == 0;
        if (!isMesh) return;
        std::lock_guard<std::mutex> lk(s_scanMx);
        std::string a = d->getAddress().toString();
        for (auto& f : s_found) {
            if (f.addr == a) {
                f.rssi = d->getRSSI();
                if (!name.empty()) f.name = name;
                return;
            }
        }
        s_found.push_back({a, d->getAddress().getType(), name.empty() ? std::string("(névtelen node)") : name, d->getRSSI()});
    }
    void onScanEnd(const NimBLEScanResults&, int) override {
        if (s_state == L_SCANNING) { s_state = L_IDLE; s_change++; }
    }
};
static ScanCB s_scanCB;

// ---------------------------------------------------------------- segédek
uint32_t nowEpoch() {
    if (!s_epochAt) return 0;
    return s_epochAt + (millis() - s_epochMs) / 1000;
}
static void noteEpoch(uint32_t e) {
    if (e > 1700000000UL) { s_epochAt = e; s_epochMs = millis(); }
}

Node* node(uint32_t num) {
    for (auto& n : s_nodes) if (n.num == num) return &n;
    return nullptr;
}
static Node& upsertNode(uint32_t num) {
    Node* n = node(num);
    if (n) return *n;
    if (s_nodes.size() >= MAX_NODES) {
        // a legrégebben hallott, nem kedvenc node kiesik
        auto it = std::min_element(s_nodes.begin(), s_nodes.end(), [](const Node& a, const Node& b) {
            if (a.favorite != b.favorite) return !a.favorite;
            return a.lastHeard < b.lastHeard;
        });
        s_nodes.erase(it);
    }
    Node nn; nn.num = num;
    s_nodes.push_back(nn);
    return s_nodes.back();
}

Conv* convFor(bool channel, uint32_t key, bool create) {
    for (auto& c : s_convs) if (c.channel == channel && c.key == key) return &c;
    if (!create) return nullptr;
    if (s_convs.size() >= MAX_CONVS) {
        // a legrégebbi privát beszélgetés kiesik
        auto it = s_convs.end();
        for (auto i = s_convs.begin(); i != s_convs.end(); ++i)
            if (!i->channel && (it == s_convs.end() || i->seq < it->seq)) it = i;
        if (it == s_convs.end()) return nullptr;
        s_convs.erase(it);
    }
    Conv c; c.channel = channel; c.key = key; c.seq = channel ? 0 : s_seq++;
    s_convs.push_back(c);
    return &s_convs.back();
}

String channelName(uint8_t idx) {
    if (idx < 8 && s_chName[idx].length()) return s_chName[idx];
    if (idx == 0) return "Elsődleges";
    return String("Csatorna ") + idx;
}

String nodeLabel(uint32_t num, bool shortOnly) {
    if (num == s_myNum && s_myNum) return "Én";
    Node* n = node(num);
    if (n) {
        if (shortOnly && n->shortName.length()) return n->shortName;
        if (n->longName.length()) return n->longName;
        if (n->shortName.length()) return n->shortName;
    }
    char b[12]; snprintf(b, sizeof(b), "!%08lx", (unsigned long)num);
    return String(b);
}

String convTitle(const Conv& c) {
    if (c.channel) return String("#") + channelName((uint8_t)c.key);
    return nodeLabel(c.key);
}

String myName() { return nodeLabel(s_myNum); }
uint32_t myNum() { return s_myNum; }
std::vector<Node>& nodes() { return s_nodes; }
std::vector<Conv>& convs() { return s_convs; }
LinkState state() { return s_state; }
const char* lastError() { return s_error.c_str(); }
uint32_t changeCounter() { return s_change; }
uint8_t configProgress() { return s_cfgNodes; }
bool takeNewMsgFlag() { bool f = s_newMsg; s_newMsg = false; return f; }

uint16_t totalUnread() {
    uint16_t t = 0;
    for (auto& c : s_convs) t += c.unread;
    return t;
}

void markRead(Conv& c) { if (c.unread) { c.unread = 0; touch(); } }

void toggleFavorite(uint32_t num) {
    Node* n = node(num);
    if (n) { n->favorite = !n->favorite; touch(); }
}

const char* stateText() {
    switch (s_state) {
        case L_IDLE:       return "Nincs kapcsolat";
        case L_SCANNING:   return "Keresés...";
        case L_CONNECTING: return "Csatlakozás...";
        case L_SECURING:   return "Párosítás...";
        case L_NEED_PIN:   return "PIN kell";
        case L_CONFIG:     return "Szinkron...";
        case L_READY:      return "Kapcsolódva";
        case L_WAIT_RETRY: return "Újracsatlakozás...";
    }
    return "";
}

int linkRssi() {
    if (s_client && s_client->isConnected()) return s_client->getRssi();
    return 0;
}

// ---------------------------------------------------------------- mentés
bool hasSaved() { return s_prefs.getString("addr", "").length() > 0; }
String savedName() { return s_prefs.getString("name", ""); }

static void saveTarget() {
    s_prefs.putString("addr", s_targetAddr.c_str());
    s_prefs.putUChar("type", s_targetType);
    s_prefs.putString("name", s_targetName.c_str());
}

// ---------------------------------------------------------------- küldés
static bool writeToRadio(const PbWriter& w) {
    if (!s_toRadio || !s_client || !s_client->isConnected()) return false;
    return s_toRadio->writeValue((const uint8_t*)w.b.data(), w.b.size(), true);
}

static void requestConfig() {
    s_configNonce = (esp_random() & 0x7fffffff) | 1;
    s_cfgNodes = 0;
    PbWriter w;
    w.u32(3, s_configNonce);  // ToRadio.want_config_id
    writeToRadio(w);
    setState(L_CONFIG);
}

// A GPS nélküli node (pl. C6L) nem tudja a pontos időt -> a kijelzőjén "0 online".
// Ha a Cardputer már tudja az időt (egy korábbi csomag rx_time-jából), átadjuk a node-nak.
static uint32_t s_timeSentMs = 0;
static void sendTimeToNode() {
    uint32_t e = nowEpoch();
    if (!e || !s_myNum) return;
    PbWriter adm;  adm.fixed32(43, e);               // AdminMessage.set_time_only
    PbWriter data; data.u32(1, 6);                   // portnum = ADMIN_APP
    data.msg(2, adm);
    PbWriter pkt;
    pkt.fixed32(2, s_myNum);                         // to = saját node
    pkt.msg(4, data);
    pkt.fixed32(6, (esp_random() & 0x7fffffff) | 1); // id
    PbWriter tr; tr.msg(1, pkt);
    if (writeToRadio(tr)) s_timeSentMs = millis();
}

bool sendText(Conv& c, const String& text) {
    if (s_state != L_READY || text.length() == 0) return false;
    String t = text;
    if (t.length() > 200) t = t.substring(0, 200);  // Meshtastic payload-korlát alatt

    uint32_t id = esp_random() & 0x7fffffff;
    if (!id) id = 1;

    PbWriter data;
    data.u32(1, 1);                                  // portnum = TEXT_MESSAGE_APP
    data.bytes(2, t.c_str(), t.length());            // payload

    PbWriter pkt;
    pkt.fixed32(2, c.channel ? BROADCAST : c.key);   // to
    if (c.channel && c.key) pkt.u32(3, c.key);       // channel index
    pkt.msg(4, data);                                // decoded
    pkt.fixed32(6, id);                              // id
    pkt.boolean(10, true);                           // want_ack

    PbWriter tr;
    tr.msg(1, pkt);                                  // ToRadio.packet

    Msg m;
    m.id = id; m.from = s_myNum; m.epoch = nowEpoch(); m.ms = millis();
    m.text = t; m.mine = true;
    m.status = writeToRadio(tr) ? MS_SENDING : MS_FAIL;
    if (m.status == MS_FAIL) {   // egyszeri újrapróbálás (BLE foglalt lehetett)
        delay(60);
        m.status = writeToRadio(tr) ? MS_SENDING : MS_FAIL;
        if (m.status == MS_FAIL) m.err = 254;
    }
    c.msgs.push_back(m);
    if (c.msgs.size() > MAX_MSGS) c.msgs.erase(c.msgs.begin());
    c.seq = s_seq++;
    touch();
    return m.status != MS_FAIL;
}

// Traceroute: a cél válaszol, a válaszban benne van, hogyan hallott minket (oda),
// a válaszcsomagon pedig a saját node-unk méri, hogyan halljuk őt (vissza).
bool sendTraceroute(uint32_t to, uint32_t& reqId) {
    if (s_state != L_READY || !to || to == s_myNum) return false;
    uint32_t id = (esp_random() & 0x7fffffff) | 1;
    PbWriter data;
    data.u32(1, 70);                                 // portnum = TRACEROUTE_APP
    data.bytes(2, "", 0);                            // üres RouteDiscovery
    data.boolean(3, true);                           // want_response
    PbWriter pkt;
    pkt.fixed32(2, to);
    pkt.msg(4, data);
    pkt.fixed32(6, id);
    PbWriter tr; tr.msg(1, pkt);
    if (!writeToRadio(tr)) return false;
    s_huntReq = id;
    reqId = id;
    return true;
}

// RouteDiscovery: 2 = snr_towards (int32, ×4), utolsó elem = a cél mérése
static void parseRoute(const uint8_t* p, size_t n, HuntResult& h) {
    PbReader r(p, n);
    uint32_t f; uint8_t wt;
    int last = -128;
    while (r.next(f, wt)) {
        if (f == 2 && wt == 2) {
            PbReader s = r.sub();
            while (s.ok && s.p < s.end) last = (int8_t)(int32_t)s.u32();
            continue;
        }
        if (f == 2 && wt == 0) { last = (int8_t)(int32_t)r.u32(); continue; }
        r.skip(wt);
    }
    if (last != -128) { h.hasTowards = true; h.snrTowards = last / 4.0f; }
}

// ---------------------------------------------------------------- fogadás
static void parseUser(PbReader r, Node& n) {
    uint32_t f; uint8_t wt;
    while (r.next(f, wt)) {
        if (f == 2 && wt == 2) n.longName = r.str().c_str();
        else if (f == 3 && wt == 2) n.shortName = r.str().c_str();
        else r.skip(wt);
    }
}

static void handleNodeInfo(PbReader r) {
    uint32_t f; uint8_t wt;
    uint32_t num = 0;
    // először a számot kell megtalálni → két menet
    PbReader r1 = r;
    while (r1.next(f, wt)) { if (f == 1 && wt == 0) num = r1.u32(); else r1.skip(wt); }
    if (!num) return;
    Node& n = upsertNode(num);
    while (r.next(f, wt)) {
        switch (f) {
            case 2: if (wt == 2) { parseUser(r.sub(), n); continue; } break;
            case 4: if (wt == 5) { n.snr = r.flt(); continue; } break;
            case 5: if (wt == 5) { n.lastHeard = r.f32(); continue; } break;
            case 9: if (wt == 0) { n.hops = (int8_t)r.u32(); continue; } break;
            case 10: if (wt == 0) { n.favorite = r.u32() != 0; continue; } break;
        }
        r.skip(wt);
    }
    if (s_state == L_CONFIG && s_cfgNodes < 255) s_cfgNodes++;
    touch();
}

static void handleChannel(PbReader r) {
    uint32_t f; uint8_t wt;
    int idx = -1; uint8_t role = 0; String name;
    while (r.next(f, wt)) {
        if (f == 1 && wt == 0) idx = (int)r.u32();
        else if (f == 3 && wt == 0) role = (uint8_t)r.u32();
        else if (f == 2 && wt == 2) {
            PbReader s = r.sub();
            uint32_t f2; uint8_t w2;
            while (s.next(f2, w2)) { if (f2 == 3 && w2 == 2) name = s.str().c_str(); else s.skip(w2); }
        } else r.skip(wt);
    }
    if (idx < 0 || idx > 7) return;
    s_chRole[idx] = role;
    s_chName[idx] = name;
    if (role != 0) convFor(true, (uint32_t)idx, true);  // 0 = DISABLED
    touch();
}

static void addIncoming(Conv* c, const Msg& m) {
    if (!c) return;
    for (auto& x : c->msgs) if (x.id == m.id && x.from == m.from && m.id) return;  // duplikátum
    c->msgs.push_back(m);
    if (c->msgs.size() > MAX_MSGS) c->msgs.erase(c->msgs.begin());
    c->unread++;
    c->seq = s_seq++;
    if (s_state == L_READY) s_newMsg = true;
    touch();
}

const char* errText(uint8_t e) {
    switch (e) {
        case 1:  return "nincs útvonal";
        case 2:  return "elutasítva";
        case 3:  return "időtúllépés";
        case 4:  return "nincs rádió";
        case 5:  return "nem jött nyugta";
        case 6:  return "nincs ilyen csatorna";
        case 7:  return "túl hosszú";
        case 8:  return "nincs válasz";
        case 9:  return "adási limit, várj";
        case 32: return "hibás kérés";
        case 33: return "nincs jogosultság";
        case 34: case 35: return "kulcshiba (nodeinfo kell)";
        case 38: return "túl sok üzenet, várj";
        case 253: return "node sora tele";
        case 254: return "BT írási hiba";
        default: return "nem ment ki";
    }
}

static void markStatus(uint32_t reqId, bool ok, uint8_t err = 0) {
    for (auto& c : s_convs)
        for (auto& m : c.msgs)
            if (m.mine && m.id == reqId) {
                if (m.status != MS_OK || ok) { m.status = ok ? MS_OK : MS_FAIL; m.err = ok ? 0 : err; }
                touch();
                return;
            }
}

static void handlePacket(PbReader r) {
    uint32_t f; uint8_t wt;
    uint32_t from = 0, to = 0, chan = 0, id = 0, rxTime = 0, hopStart = 0, hopLimit = 0;
    int rssi = 0; float snr = 0;
    uint32_t port = 0, reqId = 0;
    const uint8_t* payload = nullptr; size_t plen = 0;
    bool hasDecoded = false;

    while (r.next(f, wt)) {
        switch (f) {
            case 1: if (wt == 5) { from = r.f32(); continue; } break;
            case 2: if (wt == 5) { to = r.f32(); continue; } break;
            case 3: if (wt == 0) { chan = r.u32(); continue; } break;
            case 4: if (wt == 2) {
                hasDecoded = true;
                PbReader d = r.sub();
                uint32_t f2; uint8_t w2;
                while (d.next(f2, w2)) {
                    if (f2 == 1 && w2 == 0) port = d.u32();
                    else if (f2 == 2 && w2 == 2) d.bytes(payload, plen);
                    else if (f2 == 6 && w2 == 5) reqId = d.f32();
                    else d.skip(w2);
                }
                continue;
            } break;
            case 6: if (wt == 5) { id = r.f32(); continue; } break;
            case 7: if (wt == 5) { rxTime = r.f32(); continue; } break;
            case 8: if (wt == 5) { snr = r.flt(); continue; } break;
            case 9: if (wt == 0) { hopLimit = r.u32(); continue; } break;
            case 12: if (wt == 0) { rssi = (int32_t)r.u32(); continue; } break;
            case 15: if (wt == 0) { hopStart = r.u32(); continue; } break;
        }
        r.skip(wt);
    }
    int8_t pktHops = (hopStart && hopStart >= hopLimit) ? (int8_t)(hopStart - hopLimit) : -1;
    if (from && from != s_myNum && (snr != 0 || rssi != 0)) {   // rádión vett csomag
        RxSample x; x.from = from; x.snr = snr; x.rssi = rssi; x.hops = pktHops; x.ms = millis();
        pushRx(x);
    }
    if (!hasDecoded) return;  // nem tudtuk visszafejteni (más csatorna kulcsa)
    noteEpoch(rxTime);

    if (from && from != s_myNum) {
        Node& n = upsertNode(from);
        n.heardMs = millis();
        if (rxTime) n.lastHeard = rxTime;
        if (snr != 0) n.snr = snr;
        if (rssi) n.rssi = rssi;
        if (hopStart >= hopLimit && hopStart) n.hops = (int8_t)(hopStart - hopLimit);
    }

    if (port == 1 && payload) {             // TEXT_MESSAGE_APP
        if (from == s_myNum) return;
        Msg m;
        m.id = id; m.from = from; m.epoch = rxTime ? rxTime : nowEpoch(); m.ms = millis();
        m.text = String((const char*)payload, plen);
        Conv* c = nullptr;
        if (to == BROADCAST) c = convFor(true, chan, true);
        else if (to == s_myNum) c = convFor(false, from, true);
        addIncoming(c, m);
    } else if (port == 70 && to == s_myNum && from != s_myNum && reqId && reqId == s_huntReq) {  // traceroute válasz
        HuntResult h;
        h.reqId = reqId; h.ok = true; h.snrBack = snr; h.rssiBack = rssi; h.hops = pktHops; h.ms = millis();
        if (payload) parseRoute(payload, plen, h);
        pushHunt(h);
        s_huntReq = 0;
    } else if (port == 5 && reqId) {        // ROUTING_APP → kézbesítési visszaigazolás
        uint32_t err = 0;
        if (payload) {
            PbReader rr(payload, plen);
            uint32_t f2; uint8_t w2;
            while (rr.next(f2, w2)) { if (f2 == 3 && w2 == 0) err = rr.u32(); else rr.skip(w2); }
        }
        if (reqId == s_huntReq && err != 0) {
            HuntResult h; h.reqId = reqId; h.ok = false; h.ms = millis();
            pushHunt(h);
            s_huntReq = 0;
        }
        markStatus(reqId, err == 0, (uint8_t)(err > 255 ? 255 : err));
    } else if (port == 4 && payload && from) {  // NODEINFO_APP
        parseUser(PbReader(payload, plen), upsertNode(from));
        touch();
    }
}

static void handleFromRadio(const uint8_t* d, size_t n) {
    PbReader r(d, n);
    uint32_t f; uint8_t wt;
    while (r.next(f, wt)) {
        switch (f) {
            case 2: if (wt == 2) { handlePacket(r.sub()); continue; } break;
            case 3: if (wt == 2) {  // my_info
                PbReader m = r.sub(); uint32_t f2; uint8_t w2;
                while (m.next(f2, w2)) { if (f2 == 1 && w2 == 0) s_myNum = m.u32(); else m.skip(w2); }
                touch();
                continue;
            } break;
            case 4: if (wt == 2) { handleNodeInfo(r.sub()); continue; } break;
            case 7: if (wt == 0) {  // config_complete_id
                uint32_t v = r.u32();
                if (v == s_configNonce) {
                    if (!convFor(true, 0, false)) convFor(true, 0, true);
                    s_retries = 0;
                    s_error = "";
                    setState(L_READY);
                    sendTimeToNode();
                }
                continue;
            } break;
            case 8: if (wt == 0) { r.u32(); requestConfig(); continue; } break;  // node újraindult
            case 10: if (wt == 2) { handleChannel(r.sub()); continue; } break;
            case 11: if (wt == 2) {  // queueStatus
                PbReader q = r.sub(); uint32_t f2; uint8_t w2; int32_t res = 0; uint32_t pid = 0;
                while (q.next(f2, w2)) {
                    if (f2 == 1 && w2 == 0) res = (int32_t)q.u32();
                    else if (f2 == 4 && w2 == 0) pid = q.u32();
                    else q.skip(w2);
                }
                if (res != 0 && pid) markStatus(pid, false, 253);
                continue;
            } break;
        }
        r.skip(wt);
    }
}

// egy FromRadio olvasás; false, ha üres (utolértük)
static bool readOne() {
    if (!s_fromRadio || !s_client || !s_client->isConnected()) return false;
    NimBLEAttValue v = s_fromRadio->readValue();
    if (v.length() == 0) return false;
    handleFromRadio(v.data(), v.length());
    return true;
}

// ---------------------------------------------------------------- kapcsolat
static void dropClient() {
    s_toRadio = s_fromRadio = s_fromNum = nullptr;
    if (s_client) {
        if (s_client->isConnected()) s_client->disconnect();
    }
}

static bool setupGatt() {
    NimBLERemoteService* svc = s_client->getService(SVC_UUID);
    if (!svc) { fail("Nem Meshtastic node (nincs szolgáltatás)"); return false; }
    s_toRadio   = svc->getCharacteristic(TORADIO_UUID);
    s_fromRadio = svc->getCharacteristic(FROMRADIO_UUID);
    s_fromNum   = svc->getCharacteristic(FROMNUM_UUID);
    if (!s_toRadio || !s_fromRadio || !s_fromNum) { fail("Hiányzó Meshtastic jellemzők"); return false; }
    if (!s_fromNum->subscribe(true, [](NimBLERemoteCharacteristic*, uint8_t*, size_t, bool) { s_evFromNum = true; })) {
        fail("Értesítés feliratkozás sikertelen");
        return false;
    }
    requestConfig();
    return true;
}

static void connectFailed() {
    s_connWaiting = false;
    fail("Nem sikerült csatlakozni (be van kapcsolva a node? a telefon app bontva?)");
    if (hasSaved() && s_retries < 250) {
        s_retries++;
        // egyre ritkábban próbálkozik: 5 mp, majd max. 60 mp
        uint32_t wait = 5000UL * (s_retries < 12 ? s_retries : 12);
        s_retryAt = millis() + wait;
        setState(L_WAIT_RETRY);
    } else setState(L_IDLE);
}

// NEM blokkol: elindítja a csatlakozást, az eredmény visszahívásban jön
static void doConnect() {
    s_connectPending = false;
    s_evDisconnected = s_evNeedPin = s_evAuthDone = s_evAuthOk = false;
    s_evConnected = s_evConnFail = false;
    if (!s_client) {
        s_client = NimBLEDevice::createClient();
        s_client->setClientCallbacks(&s_clientCB, false);
        s_client->setConnectTimeout(8000);
    }
    NimBLEAddress addr(s_targetAddr, s_targetType);
    if (!s_client->connect(addr, true, true, true)) {   // asyncConnect = true
        connectFailed();
        return;
    }
    s_connWaiting = true;
    s_connStart = millis();
}

// a sikeres (aszinkron) csatlakozás után
static void onConnected() {
    s_connWaiting = false;
    // gyorsabb kapcsolati intervallum -> rövidebb olvasások, nincs akadás
    s_client->updateConnParams(6, 12, 0, 300);
    s_secureStart = millis();
    setState(L_SECURING);
    s_client->secureConnection(true);  // async: a PIN-t a felhasználó írja be
}

void connectTo(const Found& f) {
    stopScan();
    s_targetAddr = f.addr; s_targetType = f.type; s_targetName = f.name;
    s_retries = 0;
    s_error = "";
    s_connectPending = true;
    setState(L_CONNECTING);
}

bool connectSaved() {
    if (!hasSaved()) return false;
    s_targetAddr = s_prefs.getString("addr", "").c_str();
    s_targetType = s_prefs.getUChar("type", 0);
    s_targetName = s_prefs.getString("name", "").c_str();
    s_retries = 0;
    s_error = "";
    s_connectPending = true;
    setState(L_CONNECTING);
    return true;
}

void submitPin(uint32_t pin) {
    if (s_state != L_NEED_PIN || !s_client) return;
    NimBLEDevice::injectPassKey(s_client->getConnInfo(), pin);
    s_secureStart = millis();
    setState(L_SECURING);
}

void cancelPin() { disconnect(); }

void disconnect() {
    s_connectPending = false;
    if (s_connWaiting && s_client) s_client->cancelConnect();
    s_connWaiting = false;
    s_retries = 255;  // ne csatlakozzon újra magától
    dropClient();
    setState(L_IDLE);
}

void forgetNode() {
    if (hasSaved()) {
        NimBLEAddress a(std::string(s_prefs.getString("addr", "").c_str()), s_prefs.getUChar("type", 0));
        disconnect();
        NimBLEDevice::deleteBond(a);
    }
    s_prefs.remove("addr"); s_prefs.remove("type"); s_prefs.remove("name");
    s_nodes.clear(); s_convs.clear(); s_myNum = 0;
    for (int i = 0; i < 8; i++) { s_chName[i] = ""; s_chRole[i] = 0; }
    touch();
}

void startScan() {
    if (s_state != L_IDLE && s_state != L_SCANNING && s_state != L_WAIT_RETRY) return;
    {
        std::lock_guard<std::mutex> lk(s_scanMx);
        s_found.clear();
    }
    NimBLEScan* sc = NimBLEDevice::getScan();
    sc->setScanCallbacks(&s_scanCB, false);
    sc->setActiveScan(true);
    sc->setInterval(100);
    sc->setWindow(90);
    sc->start(10000, false, true);
    setState(L_SCANNING);
}

void stopScan() {
    NimBLEScan* sc = NimBLEDevice::getScan();
    if (sc->isScanning()) sc->stop();
    if (s_state == L_SCANNING) setState(L_IDLE);
}

std::vector<Found> found() {
    std::lock_guard<std::mutex> lk(s_scanMx);
    std::vector<Found> v = s_found;
    std::sort(v.begin(), v.end(), [](const Found& a, const Found& b) { return a.rssi > b.rssi; });
    return v;
}

void begin() {
    s_prefs.begin("d82ghost", false);
    NimBLEDevice::init("D82 Air");
    NimBLEDevice::setPower(9);
    NimBLEDevice::setMTU(512);
    // párosítás: bond + MITM + secure connections; a Cardputer "billentyűzet", a node mutatja a PIN-t
    NimBLEDevice::setSecurityAuth(true, true, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_KEYBOARD_ONLY);
}

void loop() {
    // óránként (vagy ha csak most tudtuk meg az időt) frissítjük a node óráját
    if (s_state == L_READY && nowEpoch() && (!s_timeSentMs || millis() - s_timeSentMs > 3600000UL)) sendTimeToNode();
    // kapcsolat megszakadt
    if (s_evDisconnected) {
        s_evDisconnected = false;
        s_toRadio = s_fromRadio = s_fromNum = nullptr;
        if (s_state == L_READY || s_state == L_CONFIG) {
            if (s_retries < 250) {
                fail("A kapcsolat megszakadt");
                s_retryAt = millis() + 3000;
                setState(L_WAIT_RETRY);
            } else setState(L_IDLE);
        } else if (s_state == L_SECURING || s_state == L_NEED_PIN) {
            fail("A node bontotta a kapcsolatot (rossz PIN?)");
            setState(L_IDLE);
        }
    }

    switch (s_state) {
        case L_CONNECTING:
            if (s_connectPending) { doConnect(); break; }
            if (s_connWaiting) {
                if (s_evConnected) { s_evConnected = false; onConnected(); }
                else if (s_evConnFail) { s_evConnFail = false; connectFailed(); }
                else if (millis() - s_connStart > 10000) {
                    if (s_client) s_client->cancelConnect();
                    connectFailed();
                }
            }
            break;

        case L_SECURING:
            if (s_evNeedPin) { s_evNeedPin = false; setState(L_NEED_PIN); break; }
            if (s_evAuthDone) {
                s_evAuthDone = false;
                if (s_evAuthOk) {
                    saveTarget();
                    if (!setupGatt()) { dropClient(); setState(L_IDLE); }
                } else {
                    // régi/elavult párosítás → töröljük, legközelebb új PIN
                    NimBLEDevice::deleteBond(NimBLEAddress(s_targetAddr, s_targetType));
                    fail("Párosítás sikertelen – próbáld újra, új PIN-nel");
                    dropClient();
                    setState(L_IDLE);
                }
                break;
            }
            if (millis() - s_secureStart > 45000) {
                fail("Párosítás időtúllépés");
                dropClient();
                setState(L_IDLE);
            }
            break;

        case L_NEED_PIN:
            if (s_evAuthDone) setState(L_SECURING);  // pl. a node lezárta
            break;

        case L_CONFIG: {
            // loop-onként csak 2 olvasás, hogy a kijelző folyamatosan frissüljön
            for (int i = 0; i < 2 && s_state == L_CONFIG; i++) {
                if (!readOne()) break;
            }
            break;
        }

        case L_READY: {
            if (s_evFromNum || s_drain) {
                s_evFromNum = false;
                // loop-onként max. 2 csomag; a maradékot a következő körökben olvassuk
                int n = 0;
                bool got = true;
                while (n < 2 && (got = readOne())) n++;
                s_drain = got && n == 2;
            }
            if (millis() - s_lastHeartbeat > 300000) {  // 5 percenként életjel
                s_lastHeartbeat = millis();
                PbWriter hb; hb.bytes(7, "", 0);         // ToRadio.heartbeat {}
                writeToRadio(hb);
            }
            break;
        }

        case L_WAIT_RETRY:
            if ((int32_t)(millis() - s_retryAt) >= 0) {
                s_connectPending = true;
                setState(L_CONNECTING);
            }
            break;

        default: break;
    }
}

}  // namespace mesh
