// .D82 Ghostline – Meshtastic BLE kliens réteg
// © 2026 Dudik László · .D82lab
#pragma once
#include <Arduino.h>
#include <vector>
#include <string>

namespace mesh {

enum LinkState : uint8_t {
    L_IDLE,        // nincs kapcsolat
    L_SCANNING,    // node-ok keresése
    L_CONNECTING,  // csatlakozás
    L_SECURING,    // titkosítás / párosítás
    L_NEED_PIN,    // a node kijelzőjén lévő PIN-re várunk
    L_CONFIG,      // node adatainak letöltése
    L_READY,       // kész, lehet üzenni
    L_WAIT_RETRY   // kapcsolat megszakadt, újrapróbálás
};

enum MsgStatus : uint8_t { MS_NONE = 0, MS_SENDING, MS_OK, MS_FAIL };

struct Found {
    std::string addr;
    uint8_t     type;
    std::string name;
    int         rssi;
};

struct Node {
    uint32_t num        = 0;
    String   shortName;
    String   longName;
    float    snr        = 0;
    int      rssi       = 0;
    uint32_t lastHeard  = 0;  // epoch (node szerint)
    uint32_t heardMs    = 0;  // millis() mikor hallottuk ebben a menetben
    int8_t   hops       = -1;
    bool     favorite   = false;
};

struct Msg {
    uint32_t id     = 0;
    uint32_t from   = 0;
    uint32_t epoch  = 0;
    uint32_t ms     = 0;
    String   text;
    bool     mine   = false;
    uint8_t  status = MS_NONE;
    uint8_t  err    = 0;      // hibakód (Meshtastic Routing.Error, 253/254: helyi)
};

// rövid, magyar hibaszöveg egy elküldött üzenet állapotához
const char* errText(uint8_t err);

struct Conv {
    bool             channel = true;  // true: csatorna, false: privát (DM)
    uint32_t         key     = 0;     // csatorna index vagy node szám
    std::vector<Msg> msgs;
    uint16_t         unread  = 0;
    uint32_t         seq     = 0;     // utolsó aktivitás sorrendhez
};

void begin();
void loop();

LinkState   state();
const char* stateText();
const char* lastError();
uint8_t     configProgress();  // letöltött node-ok száma szinkron közben

// keresés / csatlakozás
void              startScan();
void              stopScan();
std::vector<Found> found();
void              connectTo(const Found& f);
bool              connectSaved();
void              submitPin(uint32_t pin);
void              cancelPin();
void              disconnect();
void              forgetNode();   // mentett node + bond törlése
bool              hasSaved();
String            savedName();
int               linkRssi();

// adatok
uint32_t           myNum();
String             myName();
std::vector<Node>& nodes();
Node*              node(uint32_t num);
std::vector<Conv>& convs();
Conv*              convFor(bool channel, uint32_t key, bool create);
String             convTitle(const Conv& c);
String             nodeLabel(uint32_t num, bool shortOnly = false);
String             channelName(uint8_t idx);
bool               sendText(Conv& c, const String& text);
void               markRead(Conv& c);
void               toggleFavorite(uint32_t num);
uint16_t           totalUnread();

// --- Jelvadász (jelerősség-mérés) ---
struct RxSample {            // minden rádión vett csomag jele
    uint32_t from  = 0;
    float    snr   = 0;
    int      rssi  = 0;
    int8_t   hops  = -1;      // -1: ismeretlen
    uint32_t ms    = 0;
};
struct HuntResult {          // traceroute-válasz (vagy hiba)
    uint32_t reqId      = 0;
    bool     ok         = false;
    float    snrBack    = 0;  // mi így halljuk a célt (dB)
    int      rssiBack   = 0;
    bool     hasTowards = false;
    float    snrTowards = 0;  // a cél így hall minket (dB)
    int8_t   hops       = -1;
    uint32_t ms         = 0;
};
bool sendTraceroute(uint32_t to, uint32_t& reqId);
bool takeRx(RxSample& s);
bool takeHunt(HuntResult& r);

uint32_t nowEpoch();      // 0, ha nincs ismert idő
uint32_t changeCounter(); // nő, ha bármi változott (UI újrarajzoláshoz)
bool     takeNewMsgFlag();// új bejövő üzenet jött (hangjelzéshez)

}  // namespace mesh
