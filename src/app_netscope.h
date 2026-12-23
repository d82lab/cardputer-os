// D82 Air - NetScope: hálózatfelderítő (radar, eszközök, portok, ping, WiFi-csatornák, sebességmérés, WoL)
// Csak a SAJÁT hálózatodon használd!
// (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"
#include "net.h"
#include <ESPmDNS.h>
#include <WiFiUdp.h>
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "lwip/etharp.h"
#include "lwip/tcpip.h"
#include "lwip/sockets.h"
#include "ping/ping_sock.h"

namespace ns {

// ---------------------------------------------------------------- portok
struct PortDef { uint16_t p; const char* name; };
static const PortDef PORTS[] = {
  {21, "FTP"}, {22, "SSH"}, {23, "Telnet"}, {25, "SMTP"}, {53, "DNS"}, {80, "HTTP"}, {110, "POP3"},
  {139, "NetBIOS"}, {143, "IMAP"}, {443, "HTTPS"}, {445, "Windows megosztás"}, {515, "Nyomtató (LPD)"},
  {548, "Mac megosztás"}, {554, "RTSP kamera"}, {631, "Nyomtató (IPP)"}, {1883, "MQTT (okoseszköz)"},
  {1900, "UPnP"}, {2049, "NFS"}, {3000, "Web app"}, {3306, "MySQL"}, {3389, "Távoli asztal"},
  {5000, "NAS / UPnP"}, {5001, "NAS (HTTPS)"}, {5353, "mDNS"}, {5900, "VNC"}, {6668, "Tuya okoseszköz"},
  {7000, "AirPlay"}, {8008, "Chromecast"}, {8009, "Chromecast"}, {8080, "HTTP alt"}, {8123, "Home Assistant"},
  {8443, "HTTPS alt"}, {8883, "MQTT TLS"}, {9000, "Web/NAS"}, {9100, "Nyomtató (RAW)"}, {32400, "Plex"},
  {49152, "UPnP"}, {62078, "Apple eszköz"}, {10000, "Webmin"}, {8888, "Web"},
};
static const int N_PORTS = sizeof(PORTS) / sizeof(PORTS[0]);
static const uint16_t QUICK[] = {80, 443, 22, 445, 139, 548, 631, 9100, 62078, 8009, 1883, 3389, 5000, 554, 8123, 7000};
static const int N_QUICK = sizeof(QUICK) / sizeof(QUICK[0]);

static const char* portName(uint16_t p) {
  for (auto& d : PORTS) if (d.p == p) return d.name;
  return "?";
}

// Nem blokkoló, párhuzamos TCP-kapcsolódás: melyik port nyitott (ms-ban mért idővel)
static int probePorts(uint32_t ip, const uint16_t* ports, int n, uint16_t* open, int maxOpen, int timeoutMs) {
  int fds[16]; int cnt = 0, found = 0;
  for (int i = 0; i < n && i < 16; i++) {
    int s = lwip_socket(AF_INET, SOCK_STREAM, 0);
    fds[i] = s;
    if (s < 0) continue;
    int fl = lwip_fcntl(s, F_GETFL, 0); lwip_fcntl(s, F_SETFL, fl | O_NONBLOCK);
    sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons(ports[i]); a.sin_addr.s_addr = ip;
    lwip_connect(s, (sockaddr*)&a, sizeof(a));
    cnt = i + 1;
  }
  uint32_t t0 = millis();
  bool done[16] = {false};
  while ((int)(millis() - t0) < timeoutMs) {
    fd_set wf; FD_ZERO(&wf); int mx = -1;
    for (int i = 0; i < cnt; i++) if (fds[i] >= 0 && !done[i]) { FD_SET(fds[i], &wf); mx = std::max(mx, fds[i]); }
    if (mx < 0) break;
    timeval tv = {0, 40000};
    if (lwip_select(mx + 1, nullptr, &wf, nullptr, &tv) <= 0) continue;
    for (int i = 0; i < cnt; i++) {
      if (fds[i] < 0 || done[i] || !FD_ISSET(fds[i], &wf)) continue;
      done[i] = true;
      int err = 0; socklen_t l = sizeof(err);
      lwip_getsockopt(fds[i], SOL_SOCKET, SO_ERROR, &err, &l);
      if (!err && found < maxOpen) open[found++] = ports[i];
    }
  }
  for (int i = 0; i < cnt; i++) if (fds[i] >= 0) lwip_close(fds[i]);
  return found;
}

// ---------------------------------------------------------------- eszközök
enum DevType { DT_UNKNOWN, DT_ROUTER, DT_SELF, DT_APPLE, DT_WINDOWS, DT_PRINTER, DT_MEDIA, DT_NAS, DT_SMART, DT_WEB, DT_PHONE, DT_CAMERA };
static const char* TYPE_TXT[] = {"Ismeretlen", "Router", "Ez a Cardputer", "Apple eszköz", "Windows gép", "Nyomtató",
                                 "Média / TV", "NAS / szerver", "Okoseszköz", "Webes eszköz", "Telefon / zárt eszköz", "IP kamera"};
static const uint16_t TYPE_COL[] = {0x8C71, 0xFD20, 0x07FF, 0xE71C, 0x2D7F, 0xFB2C, 0xF81F, 0x9E7F, 0x07E8, 0x5EFF, 0xAD55, 0xFBE0};

struct Dev {
  uint32_t ip = 0;
  uint8_t mac[6] = {0};
  bool hasMac = false;
  String name;          // mDNS név
  String services;      // mDNS szolgáltatások
  uint16_t quick[12]; uint8_t nQuick = 0;
  uint16_t full[24];  uint8_t nFull = 0;
  bool fullDone = false;
  String banner;
  DevType type = DT_UNKNOWN;
  float ang = 0, rad = 0;   // radar pozíció
  uint32_t seenMs = 0;
};
static Dev devs[64];
static volatile int nDevs = 0;
static SemaphoreHandle_t mtx = nullptr;
static volatile bool sweeping = false, stopReq = false;
static volatile int sweepPos = 0, sweepTotal = 0;
static volatile int phase = 0;   // 0 arp, 1 mdns, 2 portok
static uint32_t myIp = 0, gwIp = 0, maskV = 0;

static void lock() { if (mtx) xSemaphoreTake(mtx, portMAX_DELAY); }
static void unlock() { if (mtx) xSemaphoreGive(mtx); }

static String ipStr(uint32_t ip) { return IPAddress(ip).toString(); }
static String macStr(const uint8_t* m) {
  char b[20]; snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]); return b;
}
static int findDev(uint32_t ip) { for (int i = 0; i < nDevs; i++) if (devs[i].ip == ip) return i; return -1; }
static int addDev(uint32_t ip) {
  int i = findDev(ip);
  if (i >= 0) return i;
  if (nDevs >= 64) return -1;
  lock();
  Dev& d = devs[nDevs];
  d = Dev(); d.ip = ip; d.seenMs = millis();
  uint8_t last = (ntohl(ip) & 0xFF);
  d.ang = (last * 137.5f) * PI / 180.0f;   // aranymetszés-szerinti szórás
  d.rad = 0.35f + 0.6f * ((last * 61) % 100) / 100.0f;
  nDevs = nDevs + 1;
  unlock();
  return nDevs - 1;
}

static void classify(Dev& d) {
  auto has = [&](uint16_t p) { for (int i = 0; i < d.nQuick; i++) if (d.quick[i] == p) return true; for (int i = 0; i < d.nFull; i++) if (d.full[i] == p) return true; return false; };
  String sv = d.services; sv.toLowerCase();
  if (d.ip == myIp) d.type = DT_SELF;
  else if (d.ip == gwIp) d.type = DT_ROUTER;
  else if (has(62078) || has(548) || has(7000) || sv.indexOf("airplay") >= 0 || sv.indexOf("companion") >= 0) d.type = DT_APPLE;
  else if (has(631) || has(9100) || has(515) || sv.indexOf("ipp") >= 0 || sv.indexOf("printer") >= 0) d.type = DT_PRINTER;
  else if (has(8009) || has(8008) || sv.indexOf("googlecast") >= 0 || has(32400)) d.type = DT_MEDIA;
  else if (has(554)) d.type = DT_CAMERA;
  else if (has(445) || has(139) || has(3389)) d.type = (has(5000) || has(5001) || has(2049)) ? DT_NAS : DT_WINDOWS;
  else if (has(5000) || has(5001) || has(2049) || has(8123)) d.type = DT_NAS;
  else if (has(1883) || has(6668) || sv.indexOf("hap") >= 0) d.type = DT_SMART;
  else if (has(80) || has(443) || has(8080)) d.type = DT_WEB;
  else if (d.hasMac && (d.mac[0] & 0x02)) d.type = DT_PHONE;   // véletlen (privát) MAC
  else d.type = DT_PHONE;
}

// ---- ARP (lwIP szálon futtatva)
static struct netif* staNetif() {
  esp_netif_t* en = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  return en ? (struct netif*)esp_netif_get_netif_impl(en) : nullptr;
}
struct ArpReq { uint32_t ips[8]; int n; volatile bool done; };
static void arpReqCb(void* a) {
  ArpReq* r = (ArpReq*)a;
  struct netif* nf = staNetif();
  if (nf) for (int i = 0; i < r->n; i++) { ip4_addr_t ip; ip.addr = r->ips[i]; etharp_request(nf, &ip); }
  r->done = true;
}
struct ArpRead { uint32_t ip[ARP_TABLE_SIZE]; uint8_t mac[ARP_TABLE_SIZE][6]; int n; volatile bool done; };
static void arpReadCb(void* a) {
  ArpRead* r = (ArpRead*)a;
  r->n = 0;
  for (size_t i = 0; i < ARP_TABLE_SIZE; i++) {
    ip4_addr_t* ip; struct netif* nf; struct eth_addr* eth;
    if (etharp_get_entry(i, &ip, &nf, &eth) && ip && eth) {
      r->ip[r->n] = ip->addr; memcpy(r->mac[r->n], eth->addr, 6); r->n++;
    }
  }
  r->done = true;
}
static void collectArp() {
  static ArpRead rd; rd.done = false;
  if (tcpip_callback(arpReadCb, &rd) != ERR_OK) return;
  for (int w = 0; w < 50 && !rd.done; w++) vTaskDelay(pdMS_TO_TICKS(5));
  for (int i = 0; i < rd.n; i++) {
    if ((rd.ip[i] & maskV) != (myIp & maskV)) continue;
    int k = addDev(rd.ip[i]);
    if (k >= 0 && !devs[k].hasMac) { lock(); memcpy(devs[k].mac, rd.mac[i], 6); devs[k].hasMac = true; unlock(); }
  }
}

static void mdnsPass() {
  static const char* SV[] = {"http", "workstation", "smb", "airplay", "googlecast", "ipp", "printer", "ssh", "hap", "raop", "companion-link", "spotify-connect", "device-info", "homekit"};
  for (auto s : SV) {
    if (stopReq) return;
    int n = MDNS.queryService(s, "tcp");
    for (int i = 0; i < n; i++) {
      uint32_t ip = (uint32_t)MDNS.address(i);
      if (!ip) continue;
      int k = addDev(ip);
      if (k < 0) continue;
      lock();
      if (!devs[k].name.length()) devs[k].name = MDNS.hostname(i);
      if (devs[k].services.indexOf(s) < 0) { if (devs[k].services.length()) devs[k].services += ", "; devs[k].services += s; }
      unlock();
    }
  }
}

static void sweepTask(void*) {
  sweeping = true; stopReq = false;
  myIp = (uint32_t)WiFi.localIP(); gwIp = (uint32_t)WiFi.gatewayIP(); maskV = (uint32_t)WiFi.subnetMask();
  addDev(myIp); addDev(gwIp);
  uint32_t net = ntohl(myIp & maskV);
  uint32_t hosts = ~ntohl(maskV);
  if (hosts > 254) hosts = 254;      // nagy hálózatban csak az első /24
  sweepTotal = hosts;
  phase = 0;
  static ArpReq rq;
  for (uint32_t h = 1; h <= hosts && !stopReq; h += 8) {
    rq.n = 0; rq.done = false;
    for (uint32_t j = h; j < h + 8 && j <= hosts; j++) rq.ips[rq.n++] = htonl(net + j);
    tcpip_callback(arpReqCb, &rq);
    vTaskDelay(pdMS_TO_TICKS(260));
    collectArp();
    sweepPos = std::min(h + 7, hosts);
  }
  if (!stopReq) { vTaskDelay(pdMS_TO_TICKS(400)); collectArp(); }
  phase = 1;
  if (!stopReq) { MDNS.begin("d82air"); mdnsPass(); }
  phase = 2;
  for (int i = 0; i < nDevs && !stopReq; i++) {
    sweepPos = i; sweepTotal = nDevs;
    uint16_t open[12];
    int n = probePorts(devs[i].ip, QUICK, N_QUICK, open, 12, 450);
    lock();
    memcpy(devs[i].quick, open, n * 2); devs[i].nQuick = n;
    classify(devs[i]);
    unlock();
  }
  sweeping = false;
  vTaskDelete(nullptr);
}
static void startSweep() {
  if (sweeping || WiFi.status() != WL_CONNECTED) return;
  if (!mtx) mtx = xSemaphoreCreateMutex();
  lock(); nDevs = 0; unlock();
  sweepPos = 0;
  xTaskCreatePinnedToCore(sweepTask, "nsweep", 8192, nullptr, 1, nullptr, 0);
}

// ---- részletes portvizsgálat + banner
static volatile bool scanBusy = false;
static volatile int scanDev = -1;
static String grabBanner(uint32_t ip, uint16_t port) {
  WiFiClient c;
  if (!c.connect(IPAddress(ip), port, 800)) return "";
  String out;
  if (port == 80 || port == 8080 || port == 8123 || port == 3000 || port == 9000 || port == 8888 || port == 5000) {
    c.print(String("GET / HTTP/1.0\r\nHost: ") + ipStr(ip) + "\r\n\r\n");
    uint32_t t0 = millis(); String r;
    while (millis() - t0 < 900 && r.length() < 3000) { while (c.available()) r += (char)c.read(); delay(5); }
    int si = r.indexOf("Server:"); if (si < 0) si = r.indexOf("server:");
    if (si >= 0) out = r.substring(si + 7, r.indexOf('\r', si));
    int ti = r.indexOf("<title>"); if (ti < 0) ti = r.indexOf("<TITLE>");
    if (ti >= 0) { int te = r.indexOf('<', ti + 7); String tt = r.substring(ti + 7, te); tt.trim(); if (tt.length()) out = tt + (out.length() ? " · " + out : ""); }
  } else {
    uint32_t t0 = millis();
    while (millis() - t0 < 700 && out.length() < 60) { while (c.available()) { char ch = c.read(); if (ch == '\r' || ch == '\n') { t0 = 0; break; } out += ch; } delay(5); }
  }
  c.stop();
  out.trim();
  if (out.length() > 60) out = out.substring(0, 60);
  return out;
}
static void portTask(void* a) {
  int i = (int)(intptr_t)a;
  uint32_t ip = devs[i].ip;
  uint16_t open[24]; int nOpen = 0;
  uint16_t list[16];
  for (int s = 0; s < N_PORTS && !stopReq; s += 16) {
    int n = 0;
    for (int j = s; j < s + 16 && j < N_PORTS; j++) list[n++] = PORTS[j].p;
    nOpen += probePorts(ip, list, n, open + nOpen, 24 - nOpen, 600);
  }
  String ban;
  for (int j = 0; j < nOpen && !ban.length(); j++)
    if (open[j] == 80 || open[j] == 22 || open[j] == 8080 || open[j] == 21 || open[j] == 8123) ban = grabBanner(ip, open[j]);
  lock();
  memcpy(devs[i].full, open, nOpen * 2); devs[i].nFull = nOpen; devs[i].fullDone = true; devs[i].banner = ban;
  classify(devs[i]);
  unlock();
  scanBusy = false;
  vTaskDelete(nullptr);
}
static void startPortScan(int i) {
  if (scanBusy || i < 0 || i >= nDevs) return;
  scanBusy = true; scanDev = i;
  xTaskCreatePinnedToCore(portTask, "nport", 8192, (void*)(intptr_t)i, 1, nullptr, 0);
}

static bool wakeOnLan(const uint8_t* mac) {
  uint8_t pkt[102];
  memset(pkt, 0xFF, 6);
  for (int i = 1; i <= 16; i++) memcpy(pkt + i * 6, mac, 6);
  WiFiUDP u;
  IPAddress bc = WiFi.localIP(); IPAddress m = WiFi.subnetMask();
  for (int i = 0; i < 4; i++) bc[i] = bc[i] | ~m[i];
  bool ok = u.beginPacket(bc, 9) && u.write(pkt, 102) == 102 && u.endPacket();
  return ok;
}

// ---------------------------------------------------------------- ping (ICMP)
static esp_ping_handle_t pingH = nullptr;
static volatile int pSent = 0, pRecv = 0, pMin = 0, pMax = 0, pLast = -1; static volatile uint32_t pSum = 0;
static int pHist[60]; static volatile int pHistN = 0;
static void pingOk(esp_ping_handle_t h, void*) {
  uint32_t t; esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &t, sizeof(t));
  pRecv = pRecv + 1; pSent = pSent + 1; pLast = t; pSum = pSum + t;
  if (pRecv == 1 || (int)t < pMin) pMin = t;
  if ((int)t > pMax) pMax = t;
  if (pHistN < 60) pHist[pHistN] = t, pHistN = pHistN + 1; else { memmove(pHist, pHist + 1, 59 * sizeof(int)); pHist[59] = t; }
}
static void pingTo(esp_ping_handle_t, void*) {
  pSent = pSent + 1; pLast = -1;
  if (pHistN < 60) pHist[pHistN] = -1, pHistN = pHistN + 1; else { memmove(pHist, pHist + 1, 59 * sizeof(int)); pHist[59] = -1; }
}
static void pingStop() {
  if (pingH) { esp_ping_stop(pingH); esp_ping_delete_session(pingH); pingH = nullptr; }
}
static bool pingStart(IPAddress ip) {
  pingStop();
  pSent = pRecv = pMin = pMax = 0; pSum = 0; pLast = -1; pHistN = 0;
  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  cfg.count = ESP_PING_COUNT_INFINITE;
  cfg.interval_ms = 500;
  cfg.timeout_ms = 1000;
  IP_ADDR4(&cfg.target_addr, ip[0], ip[1], ip[2], ip[3]);
  esp_ping_callbacks_t cb = {}; cb.on_ping_success = pingOk; cb.on_ping_timeout = pingTo;
  if (esp_ping_new_session(&cfg, &cb, &pingH) != ESP_OK) { pingH = nullptr; return false; }
  esp_ping_start(pingH);
  return true;
}

// ---------------------------------------------------------------- sebességmérés
static volatile bool spdBusy = false;
static volatile float spdMbps = 0, spdPeak = 0;
static volatile uint32_t spdBytes = 0;
static volatile int spdState = 0;   // 0 nincs, 1 fut, 2 kész, 3 hiba
static void speedTask(void*) {
  spdBusy = true; spdState = 1; spdMbps = spdPeak = 0; spdBytes = 0;
  WiFiClientSecure c; c.setInsecure();
  HTTPClient h;
  bool ok = false;
  if (h.begin(c, "https://speed.cloudflare.com/__down?bytes=30000000")) {
    h.setTimeout(8000);
    if (h.GET() == 200) {
      WiFiClient* s = h.getStreamPtr();
      static uint8_t buf[4096];
      uint32_t t0 = millis(), tw = t0, bw = 0;
      while (millis() - t0 < 10000 && (h.connected() || s->available()) && !stopReq) {
        int n = s->read(buf, sizeof(buf));
        if (n > 0) { spdBytes = spdBytes + n; bw += n; }
        else delay(2);
        uint32_t now = millis();
        if (now - tw >= 400) {
          float inst = bw * 8.0f / ((now - tw) * 1000.0f);
          spdMbps = spdMbps * 0.6f + inst * 0.4f;
          if (spdMbps > spdPeak) spdPeak = spdMbps;
          tw = now; bw = 0;
        }
        if (spdBytes >= 30000000UL) break;
      }
      float tot = (millis() - t0) / 1000.0f;
      if (tot > 0.5f) spdMbps = spdBytes * 8.0f / tot / 1e6f;
      ok = spdBytes > 100000;
    }
    h.end();
  }
  spdState = ok ? 2 : 3;
  spdBusy = false;
  vTaskDelete(nullptr);
}

// ---------------------------------------------------------------- WiFi-csatornák
struct Ap { String ssid; int rssi, ch; uint8_t enc; };
static std::vector<Ap> aps;
static volatile bool apScan = false;

}  // namespace ns

// =====================================================================  APP
struct NetScopeApp : App {
  enum { P_OVER, P_RADAR, P_PING, P_CHAN, P_SPEED, NP };
  int page = P_OVER;
  int sel = 0, dpage = 0;
  bool detail = false;
  int pingTarget = 0;   // 0 gateway, 1 1.1.1.1, 2 google.com, 3 kijelölt eszköz
  float sweepA = 0;
  uint32_t lastScan = 0;
  String wolMsg;
  const char* title() override { return "NetScope"; }
  bool keepAwake() override { return ns::sweeping || ns::pingH || ns::spdBusy; }
  void enter() override {
    netStart();
    if (WiFi.status() == WL_CONNECTED && !PIP().ok) ipWant = true;
  }
  void leave() override { ns::pingStop(); ns::stopReq = true; }

  IPAddress pingIp() {
    if (pingTarget == 0) return WiFi.gatewayIP();
    if (pingTarget == 1) return IPAddress(1, 1, 1, 1);
    if (pingTarget == 2) { IPAddress a; if (WiFi.hostByName("google.com", a)) return a; return IPAddress(8, 8, 8, 8); }
    if (sel < ns::nDevs) return IPAddress(ns::devs[sel].ip);
    return WiFi.gatewayIP();
  }
  void startApScan() {
    if (ns::apScan) return;
    ns::apScan = true;
    WiFi.scanNetworks(true, true);
  }
  void pollApScan() {
    if (!ns::apScan) return;
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    ns::aps.clear();
    for (int i = 0; i < n && i < 40; i++) ns::aps.push_back({WiFi.SSID(i), WiFi.RSSI(i), WiFi.channel(i), (uint8_t)WiFi.encryptionType(i)});
    std::sort(ns::aps.begin(), ns::aps.end(), [](const ns::Ap& a, const ns::Ap& b) { return a.rssi > b.rssi; });
    WiFi.scanDelete();
    ns::apScan = false;
    lastScan = millis();
  }
  void update() override {
    pollApScan();
    if (page == P_CHAN && !ns::apScan && millis() - lastScan > 8000) startApScan();
  }
  bool onKey(const Key& k) override {
    bool conn = WiFi.status() == WL_CONNECTED;
    if (detail) {
      if (k.esc) { detail = false; return true; }
      if (k.ch == 'p' || k.enter) ns::startPortScan(sel);
      if (k.ch == 'w' && ns::devs[sel].hasMac) wolMsg = ns::wakeOnLan(ns::devs[sel].mac) ? "WoL csomag elküldve" : "WoL hiba";
      if (k.ch == 'g') { pingTarget = 3; page = P_PING; detail = false; ns::pingStart(pingIp()); }
      if (k.left && sel > 0) { sel--; wolMsg = ""; }
      if (k.right && sel < ns::nDevs - 1) { sel++; wolMsg = ""; }
      return true;
    }
    if (k.esc) return false;
    if (k.tab) { page = (page + 1) % NP; onPage(); return true; }
    if (page == P_RADAR) {
      if (k.ch == 's') ns::startSweep();
      if (k.up && sel > 0) sel--;
      if (k.down && sel < ns::nDevs - 1) sel++;
      if (k.left) { dpage = std::max(0, dpage - 1); sel = dpage * 6; }
      if (k.right && (dpage + 1) * 6 < ns::nDevs) { dpage++; sel = dpage * 6; }
      if (k.enter) { if (!ns::nDevs) ns::startSweep(); else { detail = true; wolMsg = ""; } }
      dpage = sel / 6;
      return true;
    }
    if (k.left) { page = (page + NP - 1) % NP; onPage(); return true; }
    if (k.right) { page = (page + 1) % NP; onPage(); return true; }
    if (page == P_PING && conn) {
      if (k.enter) { if (ns::pingH) ns::pingStop(); else ns::pingStart(pingIp()); }
      if (k.ch == 't') { pingTarget = (pingTarget + 1) % (ns::nDevs ? 4 : 3); if (ns::pingH) ns::pingStart(pingIp()); }
    }
    if (page == P_CHAN && (k.enter || k.ch == 's')) startApScan();
    if (page == P_SPEED && k.enter && conn && !ns::spdBusy) { ns::stopReq = false; xTaskCreatePinnedToCore(ns::speedTask, "nspd", 10240, nullptr, 1, nullptr, 0); }
    if (page == P_OVER && k.ch == 'r') ipWant = true;
    return true;
  }
  void onPage() {
    if (page != P_PING) ns::pingStop();
    if (page == P_CHAN) startApScan();
    if (page == P_RADAR && !ns::nDevs && !ns::sweeping) ns::startSweep();
  }

  // ------------------------------------------------------------ rajz
  void tabs() {
    static const char* T[] = {"Áttekintés", "Radar", "Ping", "Csatornák", "Sebesség"};
    cv.fillRect(0, BAR_H + 1, SCR_W, 13, C::BG0);
    int x = 2;
    for (int i = 0; i < NP; i++) {
      cv.setFont(&fonts::efontJA_10);
      int w = cv.textWidth(T[i]) + 8;
      if (i == page) cv.fillRoundRect(x, BAR_H + 2, w, 11, 3, C::ACC);
      txt(T[i], x + w / 2, BAR_H + 2, i == page ? C::BLACK : C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      x += w + 2;
    }
  }
  void kv(int y, const char* k, const String& v, uint16_t c = 0) {
    txt(k, 6, y, C::DIM, &fonts::efontJA_10);
    txt(v, 70, y, c ? c : C::TEXT, &fonts::efontJA_10);
  }
  void drawOver() {
    if (WiFi.status() != WL_CONNECTED) {
      txt("Csatlakozz a WiFi appban, vagy nézd", SCR_W / 2, 50, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      txt("a WiFi-csatornákat (jobbra lapozva).", SCR_W / 2, 66, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      return;
    }
    int rssi = WiFi.RSSI();
    int y = 31;
    kv(y, "Hálózat", WiFi.SSID() + "  (" + String(WiFi.channel()) + ". csat.)"); y += 11;
    kv(y, "BSSID", WiFi.BSSIDstr()); y += 11;
    kv(y, "IP-cím", WiFi.localIP().toString() + " /" + String(__builtin_popcount((uint32_t)WiFi.subnetMask())), C::ACC); y += 11;
    kv(y, "Átjáró", WiFi.gatewayIP().toString()); y += 11;
    kv(y, "DNS", WiFi.dnsIP(0).toString() + "  " + WiFi.dnsIP(1).toString()); y += 11;
    kv(y, "Saját MAC", WiFi.macAddress()); y += 11;
    const IpData& p = PIP();
    kv(y, "Nyilvános IP", p.ok ? p.ip : String(netBusy ? "lekérdezés..." : "(r: lekérdez)"), C::ACC2); y += 11;
    if (p.ok && p.isp.length()) kv(y, "Szolgáltató", p.isp + (p.city.length() ? ", " + p.city : ""));
    // jelerősség-műszer jobbra
    int cx = 205, cy = 62, r = 26;
    float q = constrain((rssi + 90) / 60.0f, 0.0f, 1.0f);
    cv.fillArc(cx, cy, r, r - 5, 150, 390, C::PANEL2);
    uint16_t col = q > 0.6f ? C::OK : (q > 0.35f ? C::ACC2 : C::BAD);
    cv.fillArc(cx, cy, r, r - 5, 150, 150 + 240 * q, col);
    char b[12]; snprintf(b, sizeof(b), "%d", rssi);
    txt(b, cx, cy - 4, C::TEXT, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::middle_center);
    txt("dBm", cx, cy + 9, C::DIM, &fonts::Font0, lgfx::textdatum_t::middle_center);
  }
  void drawRadar() {
    const int cx = 52, cy = 74, R = 44;
    for (int i = 1; i <= 3; i++) cv.drawCircle(cx, cy, R * i / 3, C::LINE);
    cv.drawFastHLine(cx - R, cy, 2 * R, C::LINE); cv.drawFastVLine(cx, cy - R, 2 * R, C::LINE);
    sweepA += ns::sweeping ? 0.09f : 0.035f;
    for (int t = 0; t < 14; t++) {   // söprés-csóva
      float a = sweepA - t * 0.045f;
      cv.drawLine(cx, cy, cx + cosf(a) * R, cy + sinf(a) * R, rgb(0, 120 - t * 8, 60 - t * 4));
    }
    cv.drawLine(cx, cy, cx + cosf(sweepA) * R, cy + sinf(sweepA) * R, C::OK);
    ns::lock();
    int n = ns::nDevs;
    for (int i = 0; i < n; i++) {
      ns::Dev& d = ns::devs[i];
      int x = cx + cosf(d.ang) * d.rad * R, y = cy + sinf(d.ang) * d.rad * R;
      if (d.type == ns::DT_ROUTER || d.type == ns::DT_SELF) { x = cx; y = cy; if (d.type == ns::DT_SELF) x += 6; }
      float diff = fmodf(sweepA - d.ang + 40 * PI, 2 * PI);
      int glow = diff < 0.8f ? (int)(4 - diff * 4) : 0;
      uint16_t c = ns::TYPE_COL[d.type];
      if (glow) cv.fillCircle(x, y, 2 + glow, rgb(20, 80, 50));
      cv.fillCircle(x, y, i == sel ? 3 : 2, c);
      if (i == sel) cv.drawCircle(x, y, 6, C::TEXT);
    }
    // lista (lapozva, 6 sor)
    int x0 = 104;
    char b[64];
    if (ns::sweeping) {
      const char* ph[] = {"ARP pásztázás", "mDNS nevek", "Portminták"};
      snprintf(b, sizeof(b), "%s %d/%d", ph[ns::phase], (int)ns::sweepPos, (int)ns::sweepTotal);
      txt(b, x0, 30, C::ACC2, &fonts::efontJA_10);
      int w = ns::sweepTotal ? 132 * ns::sweepPos / ns::sweepTotal : 0;
      cv.fillRect(x0, 42, 132, 2, C::PANEL2); cv.fillRect(x0, 42, w, 2, C::ACC2);
    } else {
      snprintf(b, sizeof(b), "%d eszköz", n);
      txt(b, x0, 30, C::ACC, &fonts::efontJA_10);
      if (n > 6) { snprintf(b, sizeof(b), "%d/%d", dpage + 1, (n + 5) / 6); txt(b, 236, 30, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_right); }
    }
    for (int r = 0; r < 6; r++) {
      int i = dpage * 6 + r;
      if (i >= n) break;
      ns::Dev& d = ns::devs[i];
      int y = 47 + r * 12;
      if (i == sel) cv.fillRoundRect(x0 - 2, y - 1, 136, 12, 3, C::PANEL2);
      cv.fillCircle(x0 + 3, y + 5, 2, ns::TYPE_COL[d.type]);
      String nm = d.name.length() ? d.name : String(ns::TYPE_TXT[d.type]);
      snprintf(b, sizeof(b), ".%d", (int)(ntohl(d.ip) & 0xFF));
      txt(b, x0 + 9, y, C::ACC, &fonts::efontJA_10);
      cv.setFont(&fonts::efontJA_10);
      while (nm.length() > 3 && cv.textWidth(nm.c_str()) > 92) nm.remove(nm.length() - 1);
      txt(nm, x0 + 36, y, i == sel ? C::TEXT : C::DIM, &fonts::efontJA_10);
    }
    ns::unlock();
    if (!n && !ns::sweeping) txt("enter: pásztázás indítása", x0, 60, C::DIM, &fonts::efontJA_10);
  }
  void drawDetail() {
    ns::lock();
    ns::Dev d = ns::devs[sel];
    ns::unlock();
    drawStatus(String("NetScope · ") + ns::ipStr(d.ip));
    cv.fillRoundRect(4, 18, 232, 30, 6, C::PANEL);
    cv.fillCircle(18, 33, 8, ns::TYPE_COL[d.type]);
    txt(d.name.length() ? d.name : String(ns::TYPE_TXT[d.type]), 32, 20, C::TEXT, &fonts::FreeSansBold9pt7b);
    txt(String(ns::TYPE_TXT[d.type]) + (d.hasMac ? "   " + ns::macStr(d.mac) : String("")), 32, 36, C::DIM, &fonts::efontJA_10);
    int y = 52;
    if (d.hasMac && (d.mac[0] & 0x02)) { txt("Privát (véletlen) MAC – valószínűleg telefon/tablet", 6, y, C::ACC2, &fonts::efontJA_10); y += 11; }
    if (d.services.length()) { txt("mDNS: " + d.services, 6, y, C::DIM, &fonts::efontJA_10); y += 11; }
    if (d.banner.length()) { txt("» " + d.banner, 6, y, C::OK, &fonts::efontJA_10); y += 11; }
    const uint16_t* ports = d.fullDone ? d.full : d.quick;
    int np = d.fullDone ? d.nFull : d.nQuick;
    if (ns::scanBusy && ns::scanDev == sel) {
      txt("Portok vizsgálata: " + String(ns::N_PORTS) + " port...", 6, y, C::ACC2, &fonts::efontJA_10);
    } else if (!np) {
      txt(d.fullDone ? "Nincs nyitott port a vizsgáltak közül." : "Gyorsminta: nincs nyitott port (p: teljes vizsgálat)", 6, y, C::DIM, &fonts::efontJA_10);
    } else {
      char b[40];
      for (int i = 0; i < np && i < 12; i++) {
        int cx = 6 + (i % 2) * 116, cy = y + (i / 2) * 11;
        if (cy > 108) break;
        snprintf(b, sizeof(b), "%u %s", ports[i], ns::portName(ports[i]));
        txt(b, cx, cy, C::TEXT, &fonts::efontJA_10);
      }
    }
    if (wolMsg.length()) txt(wolMsg, 234, 52, C::OK, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    drawHint("p portok  g ping  w ébreszt  , / előző-köv.  esc");
  }
  void drawPing() {
    const char* tn[] = {"Átjáró", "1.1.1.1", "google.com", "Kijelölt eszköz"};
    char b[64];
    snprintf(b, sizeof(b), "Cél: %s  (%s)", tn[pingTarget], pingIp().toString().c_str());
    txt(b, 6, 30, C::TEXT, &fonts::efontJA_10);
    const int x0 = 6, y0 = 44, gw = 228, gh = 50;
    cv.drawRect(x0, y0, gw, gh, C::LINE);
    int mx = 50;
    for (int i = 0; i < ns::pHistN; i++) mx = std::max(mx, ns::pHist[i]);
    for (int i = 0; i < ns::pHistN; i++) {
      int x = x0 + 1 + i * (gw - 2) / 60, w = std::max(1, (gw - 2) / 60 - 1);
      int v = ns::pHist[i];
      if (v < 0) { cv.fillRect(x, y0 + 1, w, gh - 2, rgb(90, 20, 30)); continue; }
      int h = std::max(2, v * (gh - 2) / mx);
      cv.fillRect(x, y0 + gh - 1 - h, w, h, v < 30 ? C::OK : (v < 100 ? C::ACC2 : C::BAD));
    }
    int loss = ns::pSent ? (ns::pSent - ns::pRecv) * 100 / ns::pSent : 0;
    int avg = ns::pRecv ? ns::pSum / ns::pRecv : 0;
    if (ns::pLast >= 0) snprintf(b, sizeof(b), "%d ms", (int)ns::pLast); else snprintf(b, sizeof(b), ns::pSent ? "időtúllépés" : "—");
    txt(b, 234, 28, ns::pLast >= 0 ? C::ACC : C::BAD, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_right);
    snprintf(b, sizeof(b), "min %d  átl %d  max %d ms   veszteség %d%%", (int)ns::pMin, avg, (int)ns::pMax, loss);
    txt(b, 6, 97, C::DIM, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "küldve: %d", (int)ns::pSent);
    txt(b, 6, 108, C::DIM, &fonts::efontJA_10);
  }
  void drawChan() {
    const int x0 = 8, y0 = 30, gw = 150, gh = 76;
    for (int c = 1; c <= 13; c++) {
      int x = x0 + (c - 1) * gw / 12;
      cv.drawFastVLine(x, y0, gh, C::PANEL2);
      if (c % 2) { char b[4]; snprintf(b, sizeof(b), "%d", c); txt(b, x, y0 + gh + 2, C::DIM, &fonts::Font0, lgfx::textdatum_t::top_center); }
    }
    cv.drawFastHLine(x0, y0 + gh, gw, C::LINE);
    static const uint16_t pal[8] = {0x07FF, 0xFD20, 0x07E0, 0xF81F, 0xFFE0, 0x5EFF, 0xFB2C, 0x9E7F};
    int count[14] = {0};
    for (size_t i = 0; i < ns::aps.size(); i++) {
      auto& a = ns::aps[i];
      if (a.ch < 1 || a.ch > 13) continue;
      count[a.ch]++;
      float cxp = x0 + (a.ch - 1) * gw / 12.0f, wdt = gw / 12.0f * 2.2f;
      float h = constrain((a.rssi + 95) / 65.0f, 0.05f, 1.0f) * (gh - 4);
      int px = -1, py = 0;
      for (int s = 0; s <= 20; s++) {
        float u = -1 + s / 10.0f;
        int x = cxp + u * wdt, y = y0 + gh - (int)(h * (1 - u * u));
        if (px >= 0) cv.drawLine(px, py, x, y, pal[i % 8]);
        px = x; py = y;
      }
    }
    char b[48];
    snprintf(b, sizeof(b), "%d hálózat", (int)ns::aps.size());
    txt(ns::apScan ? String("keresés...") : String(b), 164, 30, C::ACC, &fonts::efontJA_10);
    int best = 1, bestN = 99;
    for (int c : {1, 6, 11}) if (count[c] < bestN) { bestN = count[c]; best = c; }
    snprintf(b, sizeof(b), "Ajánlott: %d. csat.", best);
    txt(b, 164, 42, C::OK, &fonts::efontJA_10);
    for (size_t i = 0; i < ns::aps.size() && i < 5; i++) {
      auto& a = ns::aps[i];
      String s = a.ssid.length() ? a.ssid : String("(rejtett)");
      if (s.length() > 10) s = s.substring(0, 10);
      snprintf(b, sizeof(b), "%s %d", s.c_str(), a.rssi);
      txt(b, 164, 56 + i * 11, pal[i % 8], &fonts::efontJA_10);
      if (a.enc == WIFI_AUTH_OPEN) txt("!", 236, 56 + i * 11, C::BAD, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    }
  }
  void drawSpeed() {
    const int cx = 120, cy = 92, R = 56;
    float v = ns::spdMbps, maxv = 100;
    if (ns::spdPeak > 80) maxv = 300;
    cv.fillArc(cx, cy, R, R - 8, 180, 360, C::PANEL2);
    float q = constrain(v / maxv, 0.0f, 1.0f);
    for (int i = 0; i < (int)(q * 60); i++) {
      float a0 = 180 + i * 3;
      uint16_t c = i < 25 ? C::ACC : (i < 45 ? C::OK : C::ACC2);
      cv.fillArc(cx, cy, R, R - 8, a0, a0 + 2.4f, c);
    }
    for (int i = 0; i <= 4; i++) {
      float a = PI + PI * i / 4;
      char b[8]; snprintf(b, sizeof(b), "%d", (int)(maxv * i / 4));
      txt(b, cx + cosf(a) * (R + 9), cy + sinf(a) * (R + 9), C::DIM, &fonts::Font0, lgfx::textdatum_t::middle_center);
    }
    float a = PI + PI * q;
    cv.drawWideLine(cx, cy, cx + cosf(a) * (R - 12), cy + sinf(a) * (R - 12), 2.0f, C::TEXT);
    cv.fillCircle(cx, cy, 4, C::ACC2);
    char b[40];
    snprintf(b, sizeof(b), "%.1f", v);
    txt(b, cx, cy - 26, C::TEXT, &fonts::FreeSansBold18pt7b, lgfx::textdatum_t::middle_center);
    txt("Mbit/s letöltés", cx, cy - 8, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::middle_center);
    const char* st = ns::spdState == 1 ? "mérés..." : ns::spdState == 2 ? "kész" : ns::spdState == 3 ? "hiba (nincs internet?)" : "enter: mérés indítása";
    txt(st, 6, 30, ns::spdState == 3 ? C::BAD : C::ACC2, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "%.1f MB · csúcs %.1f", ns::spdBytes / 1e6f, (float)ns::spdPeak);
    txt(b, 234, 30, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
  }
  void draw() override {
    drawBg();
    if (detail) { drawDetail(); return; }
    drawStatus("NetScope");
    tabs();
    switch (page) {
      case P_OVER: drawOver(); drawHint("tab / , / lapoz   r nyilvános IP   esc"); break;
      case P_RADAR: drawRadar(); drawHint(ns::nDevs ? "; . választ  enter részletek  s újra  tab" : "enter: pásztázás   tab lapoz   esc"); break;
      case P_PING: drawPing(); drawHint(ns::pingH ? "enter állj   t cél   tab lapoz   esc" : "enter indít   t cél   tab lapoz   esc"); break;
      case P_CHAN: drawChan(); drawHint("s újrakeresés   tab / , / lapoz   esc"); break;
      case P_SPEED: drawSpeed(); drawHint("enter mérés   tab / , / lapoz   esc"); break;
    }
    if (WiFi.status() != WL_CONNECTED && page != P_OVER && page != P_CHAN)
      txt("Nincs WiFi-kapcsolat", SCR_W / 2, 60, C::BAD, F_UI, lgfx::textdatum_t::top_center);
  }
};
