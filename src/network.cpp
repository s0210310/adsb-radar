#include "network.h"
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

namespace network {
const char* const SETUP_SSID = "adsb-radar";
namespace {
constexpr uint32_t CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t RETRY_MS = 60000;

Settings current;
State now = State::Connecting;
WebServer server(80);
DNSServer dns;
String networks;  // HTML buttons for the networks found
char apPassword[9] = "";
char reason[48] = "";
uint32_t since = 0;
uint32_t restartAt = 0;

const char PAGE_HEAD[] = R"(<!DOCTYPE html><html lang=en><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>ADS-B radar</title><style>
body{font:17px system-ui,sans-serif;background:#0b120b;color:#e4efe4;max-width:26em;margin:0 auto;padding:1em}
h1{font-size:1.3em;color:#5fe05f}label{display:block;margin:1.1em 0 .3em;font-weight:600}
input,select{box-sizing:border-box;width:100%;font:inherit;padding:.6em;border:1px solid #4a6a4a;border-radius:6px;background:#152015;color:inherit}
small{color:#a5b8a5;font-weight:400}a{color:#5fe05f}
button{font:inherit;padding:.5em .8em;margin:.2em .2em 0 0;border:1px solid #4a6a4a;border-radius:6px;background:#1c2c1c;color:inherit}
button.go{width:100%;margin-top:1.4em;padding:.8em;background:#5fe05f;color:#041004;font-weight:700}
.err{background:#4a1616;padding:.7em;border-radius:6px}details{margin-top:1.2em}</style><h1>ADS-B radar</h1>)";

// Network names come from strangers' routers, so they must never reach the page raw.
String escape(const String& s) {
  String out;
  for (char c : s) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else if (c == '\'') out += "&#39;";
    else out += c;
  }
  return out;
}

void load() {
  Preferences p;
  p.begin("radar", true);
  p.getString("ssid", current.ssid, sizeof(current.ssid));
  p.getString("pass", current.password, sizeof(current.password));
  p.getString("feed", current.feedUrl, sizeof(current.feedUrl));
  current.hasLocation = p.isKey("lat") && p.isKey("lon");
  current.metric = p.getBool("metric", false);
  current.phosphor = p.getBool("phosphor", true);
  current.outlines = p.getBool("outlines", true);
  current.lat = p.getFloat("lat", 0);
  current.lon = p.getFloat("lon", 0);
  p.end();
}

void store(const Settings& s) {
  Preferences p;
  p.begin("radar", false);
  p.putString("ssid", s.ssid);
  p.putString("pass", s.password);
  p.putString("feed", s.feedUrl);
  p.putBool("metric", s.metric);
  p.putBool("phosphor", s.phosphor);
  p.putBool("outlines", s.outlines);
  p.putFloat("lat", s.lat);
  p.putFloat("lon", s.lon);
  p.end();
}

void sendForm(int code, const String& error, const String& ssid, const String& location,
              bool metric, bool phosphor, bool outlines, const String& feedUrl) {
  String page = PAGE_HEAD;
  if (error.length()) page += "<p class=err>" + escape(error) + "</p>";
  page += "<form method=post action=/save><label for=s>WiFi network</label>";
  page += networks;
  page += "<input id=s name=ssid maxlength=32 required autocapitalize=off autocorrect=off value=\"" +
          escape(ssid) + "\">";
  page += "<label for=p>WiFi password</label><input id=p name=pass type=password maxlength=63";
  if (current.password[0]) page += " placeholder=\"unchanged\"";
  page += "><label for=l>Your location <small>latitude, longitude</small></label>"
          "<input id=l name=loc required placeholder=\"50.9014, 4.4844\" value=\"" +
          escape(location) + "\">"
          "<small>In a maps app, press and hold on your home and copy the two numbers.</small>"
          "<label for=u>Units</label><select id=u name=units>"
          "<option value=nm>Aviation: nm, knots, feet</option>"
          "<option value=km" + String(metric ? " selected" : "") +
          ">Metric: km, km/h, metres</option></select>"
          "<label for=b>Sweep effect</label><select id=b name=sweep>"
          "<option value=on>On: aircraft fade after the beam passes</option>"
          "<option value=off" + String(phosphor ? "" : " selected") +
          ">Off: aircraft always bright</option></select>"
          "<label for=o>Country outlines</label><select id=o name=outlines>"
          "<option value=on>On</option>"
          "<option value=off" + String(outlines ? "" : " selected") +
          ">Off</option></select>"
          "<details><summary>Advanced</summary><label for=f>Own data source</label>"
          "<input id=f name=feed maxlength=160 autocapitalize=off value=\"" + escape(feedUrl) + "\">"
          "<small>Leave empty for adsb.fi. {lat}, {lon} and {dist} are filled in.</small></details>"
          "<button class=go>Save</button></form>"
          "<p><small>Aircraft data: <a href=\"https://adsb.fi\">adsb.fi</a>, "
          "backup <a href=\"https://adsb.lol\">adsb.lol</a></small></p>"
          "<script>document.querySelectorAll('.n').forEach(b=>b.onclick=()=>{"
          "s.value=b.textContent;p.focus()})</script>";
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "text/html; charset=utf-8", page);
}

void handleRoot() {
  String location;
  if (current.hasLocation) location = String(current.lat, 5) + ", " + String(current.lon, 5);
  sendForm(200, reason, current.ssid, location, current.metric, current.phosphor,
           current.outlines, current.feedUrl);
}

void handleSave() {
  // Stop other websites from submitting this form through a visitor's browser.
  String origin = server.header("Origin");
  if (origin.length() && origin != "null" && origin != "http://" + server.hostHeader()) {
    server.send(403, "text/plain", "Wrong origin");
    return;
  }
  String ssid = server.arg("ssid"), pass = server.arg("pass"), loc = server.arg("loc"),
         feedUrl = server.arg("feed");
  feedUrl.trim();
  Settings s;
  s.metric = server.arg("units") == "km";
  s.phosphor = server.arg("sweep") != "off";
  s.outlines = server.arg("outlines") != "off";
  String error;
  bool keepPassword = pass.isEmpty() && ssid == current.ssid;
  if (ssid.isEmpty() || ssid.length() > 32) error = "Choose a WiFi network.";
  else if (!pass.isEmpty() && (pass.length() < 8 || pass.length() > 63))
    error = "A WiFi password has 8 to 63 characters.";
  else if (!parseLocation(loc.c_str(), s.lat, s.lon))
    error = "Enter the location as two numbers, for example 50.9014, 4.4844.";
  else if (feedUrl.length() > 160 || (feedUrl.length() && !validFeedUrl(feedUrl.c_str())))
    error = "The data source must be a web address starting with http:// or https://.";
  if (error.length()) {
    sendForm(400, error, ssid, loc, s.metric, s.phosphor, s.outlines, feedUrl);
    return;
  }
  strlcpy(s.ssid, ssid.c_str(), sizeof(s.ssid));
  strlcpy(s.password, keepPassword ? current.password : pass.c_str(), sizeof(s.password));
  strlcpy(s.feedUrl, feedUrl.c_str(), sizeof(s.feedUrl));
  store(s);
  server.send(200, "text/html; charset=utf-8",
              String(PAGE_HEAD) + "<p>Saved. The radar is restarting and will connect to <b>" +
                  escape(ssid) + "</b>.</p><p>If that fails, it shows the setup code again.</p>");
  restartAt = millis() + 1500;
}

void startServer() {
  static bool started = false;
  if (started) return;
  started = true;
  static const char* headers[] = {"Origin"};
  server.collectHeaders(headers, 1);
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound([] {
    if (now == State::Setup) {  // phones probe a known address, then open this page
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
      server.send(302, "text/plain", "");
    } else {
      server.send(404, "text/plain", "Not found");
    }
  });
  server.begin();
}

void scan() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  int n = WiFi.scanNetworks();
  Serial.printf("scan: %d networks\n", n);
  networks = "";
  String seen = "\n";
  for (int i = 0; i < n && i < 15; i++) {  // strongest first
    String name = WiFi.SSID(i);
    if (name.isEmpty() || seen.indexOf("\n" + name + "\n") >= 0) continue;
    seen += name + "\n";
    networks += "<button type=button class=n>" + escape(name) + "</button>";
  }
  WiFi.scanDelete();
}

void startSetup(const char* why) {
  strlcpy(reason, why, sizeof(reason));
  scan();
  WiFi.mode(WIFI_AP_STA);
  snprintf(apPassword, sizeof(apPassword), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  WiFi.softAP(SETUP_SSID, apPassword);
  dns.start(53, "*", WiFi.softAPIP());
  now = State::Setup;
  since = millis();
  startServer();
  Serial.printf("setup: join WiFi \"%s\" and open http://%s/\n", SETUP_SSID,
                WiFi.softAPIP().toString().c_str());
}

void goOnline() {
  if (now == State::Setup) {
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
  }
  now = State::Online;
  reason[0] = 0;
  networks = "";
  WiFi.setSleep(false);  // steadier downloads; the radar runs from USB anyway
  startServer();
  if (MDNS.begin("adsb-radar")) MDNS.addService("http", "tcp", 80);
  Serial.printf("online: settings at http://%s/\n", WiFi.localIP().toString().c_str());
}
}  // namespace

void begin() {
  load();
  WiFi.persistent(false);
  WiFi.setHostname("adsb-radar");
  WiFi.setAutoReconnect(true);
  if (!current.ssid[0] || !current.hasLocation) {
    startSetup("");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(current.ssid, current.password);
  since = millis();
}

void loop() {
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) ESP.restart();
  bool connected = WiFi.status() == WL_CONNECTED;
  switch (now) {
    case State::Connecting:
      if (connected) goOnline();
      else if (millis() - since > CONNECT_TIMEOUT_MS) startSetup("Could not connect to your WiFi.");
      break;
    case State::Setup:
      dns.processNextRequest();
      if (connected && !restartAt) {
        goOnline();
      } else if (current.ssid[0] && current.hasLocation && !phoneJoined() &&
                 millis() - since > RETRY_MS) {
        // The router may only have been rebooting. Not while a phone is using the form.
        since = millis();
        WiFi.begin(current.ssid, current.password);
      }
      break;
    case State::Online:
      break;  // the WiFi library reconnects by itself
  }
  if (now != State::Connecting) server.handleClient();
}

State state() { return now; }
const Settings& settings() { return current; }
void setDisplay(bool metric, bool phosphor, bool outlines) {
  current.metric = metric;
  current.phosphor = phosphor;
  current.outlines = outlines;
  Preferences p;
  p.begin("radar", false);
  p.putBool("metric", metric);
  p.putBool("phosphor", phosphor);
  p.putBool("outlines", outlines);
  p.end();
}
bool phoneJoined() { return now == State::Setup && WiFi.softAPgetStationNum() > 0; }
const char* setupPassword() { return apPassword; }
const char* setupReason() { return reason; }
}  // namespace network
