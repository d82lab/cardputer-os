// D82 Air - hálózati adatok a háttérben (időjárás, árfolyam, nyilvános IP)
// Külön FreeRTOS-feladat tölti le az adatokat, így a felület sosem akad meg.
// (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// ---------------------------------------------------------------- adatok
struct WeatherData {
  bool ok = false;
  uint32_t at = 0;           // millis() a letöltéskor
  String city;
  float temp = 0, feels = 0, wind = 0;
  int hum = 0, code = 0;
  float hT[48];              // következő 48 óra hőmérséklete
  uint8_t hP[48];            // csapadék esélye %
  int hStart = 0;            // az első óra (0..23)
  int dCode[5]; float dMax[5], dMin[5]; int dWday[5];
  String sunrise, sunset;
};
struct FxData {
  bool ok = false;
  uint32_t at = 0;
  float eur = 0, usd = 0, gbp = 0, chf = 0;   // 1 egység = ? Ft
  float hist[45]; int histN = 0;              // EUR/HUF, napi, kb. 6 hét
  String date;
};
struct IpData { bool ok = false; String ip, isp, city, country; };

static WeatherData wxBuf[2]; static volatile int wxIdx = 0;
static FxData fxBuf[2];      static volatile int fxIdx = 0;
static IpData ipBuf[2];      static volatile int ipIdx = 0;
static volatile bool wxWant = true, fxWant = true, ipWant = false;
static volatile bool netBusy = false;
static const WeatherData& WX() { return wxBuf[wxIdx]; }
static const FxData& FX() { return fxBuf[fxIdx]; }
static const IpData& PIP() { return ipBuf[ipIdx]; }

static String netErr;                 // utolsó hiba (kijelzésre)
static void netLog(const String& m) {
  netErr = m;
  if (!sdOk) return;
  File f = SD.open("/D82/air_log.txt", FILE_APPEND);
  if (!f) return;
  char ts[24]; struct tm t;
  if (nowTm(t)) snprintf(ts, sizeof(ts), "%02d:%02d:%02d ", t.tm_hour, t.tm_min, t.tm_sec); else snprintf(ts, sizeof(ts), "%lu ", (unsigned long)(millis() / 1000));
  f.print(ts); f.println(m);
  f.close();
}
static bool httpGetC(HTTPClient& h, WiFiClient& c, const String& url, String& out, uint32_t timeout) {
  if (!h.begin(c, url)) { netLog("begin hiba: " + url.substring(0, 60)); return false; }
  h.setTimeout(timeout);
  h.setConnectTimeout(timeout);
  h.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  h.setUserAgent("D82Air-Cardputer");
  h.addHeader("Accept-Encoding", "identity");
  int code = h.GET();
  if (code != 200) {
    netLog("HTTP " + String(code) + " (" + HTTPClient::errorToString(code) + ") " + url.substring(0, 50));
    h.end();
    return false;
  }
  out = h.getString();
  h.end();
  if (!out.length()) netLog("üres válasz " + url.substring(0, 50));
  return out.length() > 0;
}
static bool httpGet(const String& url, String& out, uint32_t timeout = 10000) {
  HTTPClient h;
  if (url.startsWith("https")) {
    WiFiClientSecure* sec = new WiFiClientSecure();
    sec->setInsecure();
    bool ok = httpGetC(h, *sec, url, out, timeout);
    delete sec;
    return ok;
  }
  WiFiClient plain;
  return httpGetC(h, plain, url, out, timeout);
}

static String urlEncode(const String& s) {
  String o; char b[4];
  for (unsigned i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c;
    else { snprintf(b, sizeof(b), "%%%02X", c); o += b; }
  }
  return o;
}

static void fetchWeather() {
  char url[420];
  snprintf(url, sizeof(url),
    "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m"
    "&hourly=temperature_2m,precipitation_probability&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset&timezone=Europe%%2FBudapest&forecast_days=5",
    S.lat, S.lon);
  String body;
  if (!httpGet(url, body)) return;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, body);
  if (e) { netLog(String("időjárás JSON: ") + e.c_str() + " len=" + body.length()); return; }
  int ni = wxIdx ^ 1;
  WeatherData& w = wxBuf[ni];
  w.city = S.city;
  w.temp = d["current"]["temperature_2m"] | 0.0f;
  w.feels = d["current"]["apparent_temperature"] | 0.0f;
  w.wind = d["current"]["wind_speed_10m"] | 0.0f;
  w.hum = d["current"]["relative_humidity_2m"] | 0;
  w.code = d["current"]["weather_code"] | 0;
  // az aktuális órától kezdve
  String cur = d["current"]["time"] | "";
  int curH = cur.length() >= 13 ? cur.substring(11, 13).toInt() : 0;
  JsonArray ht = d["hourly"]["temperature_2m"], hp = d["hourly"]["precipitation_probability"];
  for (int i = 0; i < 48; i++) {
    w.hT[i] = ht[curH + i] | 0.0f;
    w.hP[i] = hp[curH + i] | 0;
  }
  w.hStart = curH;
  JsonArray dc = d["daily"]["weather_code"], dx = d["daily"]["temperature_2m_max"], dn = d["daily"]["temperature_2m_min"], dt = d["daily"]["time"];
  for (int i = 0; i < 5; i++) {
    w.dCode[i] = dc[i] | 0; w.dMax[i] = dx[i] | 0.0f; w.dMin[i] = dn[i] | 0.0f;
    String ds = dt[i] | "";
    struct tm t = {}; t.tm_year = ds.substring(0, 4).toInt() - 1900; t.tm_mon = ds.substring(5, 7).toInt() - 1; t.tm_mday = ds.substring(8, 10).toInt(); t.tm_hour = 12;
    mktime(&t); w.dWday[i] = t.tm_wday;
  }
  String sr = d["daily"]["sunrise"][0] | "", ss = d["daily"]["sunset"][0] | "";
  w.sunrise = sr.length() > 11 ? sr.substring(11) : "";
  w.sunset = ss.length() > 11 ? ss.substring(11) : "";
  w.at = millis(); w.ok = true;
  netLog("időjárás OK " + String(w.temp, 1) + " C");
  wxIdx = ni;
}

static void fetchFx() {
  String body;
  if (!httpGet("https://api.frankfurter.dev/v1/latest?base=EUR&symbols=HUF,USD,GBP,CHF", body)) return;
  JsonDocument d;
  DeserializationError e = deserializeJson(d, body);
  if (e) { netLog(String("árfolyam JSON: ") + e.c_str()); return; }
  int ni = fxIdx ^ 1;
  FxData& f = fxBuf[ni];
  float huf = d["rates"]["HUF"] | 0.0f;
  if (huf <= 0) { netLog("árfolyam: nincs HUF"); return; }
  f.eur = huf;
  float u = d["rates"]["USD"] | 0.0f, g = d["rates"]["GBP"] | 0.0f, c = d["rates"]["CHF"] | 0.0f;
  f.usd = u > 0 ? huf / u : 0; f.gbp = g > 0 ? huf / g : 0; f.chf = c > 0 ? huf / c : 0;
  f.date = d["date"] | "";
  // 6 hetes EUR/HUF előzmény
  time_t now = time(nullptr) - 42L * 86400;
  struct tm t; localtime_r(&now, &t);
  char url[120];
  snprintf(url, sizeof(url), "https://api.frankfurter.dev/v1/%04d-%02d-%02d..?base=EUR&symbols=HUF", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  f.histN = 0;
  if (timeValid() && httpGet(url, body)) {
    JsonDocument h;
    if (!deserializeJson(h, body)) {
      for (JsonPair kv : h["rates"].as<JsonObject>()) {
        if (f.histN >= 45) break;
        f.hist[f.histN++] = kv.value()["HUF"] | 0.0f;
      }
    }
  }
  f.at = millis(); f.ok = true;
  netLog("árfolyam OK EUR=" + String(f.eur, 2) + " hist=" + String(f.histN));
  fxIdx = ni;
}

static void fetchIp() {
  String body;
  if (!httpGet("http://ip-api.com/json/?fields=status,query,isp,city,country", body)) {
    if (httpGet("https://api.ipify.org", body)) { int ni = ipIdx ^ 1; ipBuf[ni] = IpData(); ipBuf[ni].ok = true; ipBuf[ni].ip = body; ipIdx = ni; }
    return;
  }
  JsonDocument d;
  if (deserializeJson(d, body)) return;
  int ni = ipIdx ^ 1;
  IpData& p = ipBuf[ni];
  p.ip = d["query"] | ""; p.isp = d["isp"] | ""; p.city = d["city"] | ""; p.country = d["country"] | "";
  p.ok = p.ip.length() > 0;
  ipIdx = ni;
}

static void netTask(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) continue;
    static bool logged = false;
    if (!logged) { logged = true; netLog("hálózat OK, IP " + WiFi.localIP().toString() + ", szabad RAM " + String(ESP.getFreeHeap())); }
    uint32_t now = millis();
    if (wxWant || (WX().ok && now - WX().at > 15UL * 60000) || (!WX().ok && now - WX().at > 20000)) {
      netBusy = true; wxWant = false; if (!WX().ok) wxBuf[wxIdx].at = now; fetchWeather(); netBusy = false;
    }
    if (fxWant || (FX().ok && now - FX().at > 30UL * 60000) || (!FX().ok && now - FX().at > 20000)) {
      netBusy = true; fxWant = false; if (!FX().ok) fxBuf[fxIdx].at = now; fetchFx(); netBusy = false;
    }
    if (ipWant) { netBusy = true; ipWant = false; fetchIp(); netBusy = false; }
  }
}
static void netStart() {
  static bool started = false;
  if (started) return;
  started = true;
  if (xTaskCreatePinnedToCore(netTask, "d82net", 20480, nullptr, 1, nullptr, 1) != pdPASS) netLog("netTask nem indult");
}

// ---------------------------------------------------------------- időjárás-ikonok (WMO kód)
static const char* wxText(int c) {
  if (c == 0) return "Derült";
  if (c <= 2) return "Részben felhős";
  if (c == 3) return "Borult";
  if (c == 45 || c == 48) return "Köd";
  if (c >= 51 && c <= 57) return "Szitálás";
  if (c >= 61 && c <= 67) return "Eső";
  if (c >= 71 && c <= 77) return "Havazás";
  if (c >= 80 && c <= 82) return "Zápor";
  if (c >= 85 && c <= 86) return "Hózápor";
  if (c >= 95) return "Zivatar";
  return "Változó";
}
static void drawCloud(int x, int y, int s, uint16_t c) {
  cv.fillCircle(x - s, y, s, c);
  cv.fillCircle(x + s, y, s, c);
  cv.fillCircle(x, y - s * 2 / 3, s * 5 / 4, c);
  cv.fillRoundRect(x - 2 * s, y, 4 * s, s, s / 2, c);
}
// s = méret (kb. sugár)
static void drawWxIcon(int code, int x, int y, int s) {
  uint32_t t = millis();
  bool night = false;
  struct tm tt; if (nowTm(tt)) night = tt.tm_hour < 6 || tt.tm_hour >= 18;
  uint16_t sun = rgb(255, 200, 40), cloud = rgb(220, 228, 240), dark = rgb(120, 132, 150);
  if (code == 0 || code <= 2) {
    if (night) {
      cv.fillCircle(x, y, s, rgb(230, 230, 210));
      cv.fillCircle(x + s / 2, y - s / 3, s, C::BG0);
    } else {
      float a0 = t / 900.0f;
      for (int i = 0; i < 8; i++) {
        float a = a0 + i * PI / 4;
        cv.drawWideLine(x + cosf(a) * s * 1.25f, y + sinf(a) * s * 1.25f, x + cosf(a) * s * 1.7f, y + sinf(a) * s * 1.7f, 1.2f, sun);
      }
      cv.fillCircle(x, y, s, sun);
    }
    if (code >= 1) drawCloud(x + s / 2, y + s / 2, s / 2 + 1, cloud);
    return;
  }
  if (code == 3 || code == 45 || code == 48) {
    drawCloud(x - s / 3, y - s / 4, s / 2, dark);
    drawCloud(x + s / 4, y + s / 6, s * 2 / 3, cloud);
    if (code != 3) for (int i = 0; i < 3; i++) cv.drawFastHLine(x - s, y + s + i * 3, 2 * s, dark);
    return;
  }
  drawCloud(x, y - s / 4, s * 2 / 3, code >= 95 ? dark : cloud);
  bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  for (int i = 0; i < 4; i++) {
    int dx = x - s + i * s * 2 / 3 + 2;
    int ph = (t / 90 + i * 7) % (s + 2);
    if (snow) cv.fillCircle(dx, y + s / 2 + ph, 1, C::TEXT);
    else cv.drawLine(dx, y + s / 2 + ph, dx - 2, y + s / 2 + ph + 4, rgb(90, 170, 255));
  }
  if (code >= 95 && (t / 400) % 3 == 0) {
    cv.fillTriangle(x, y, x - 4, y + s, x + 2, y + s / 2, sun);
    cv.fillTriangle(x + 2, y + s / 2, x - 2, y + s / 2, x + 1, y + s * 3 / 2, sun);
  }
}
