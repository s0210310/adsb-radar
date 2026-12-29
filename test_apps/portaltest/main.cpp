// Opens the setup WiFi and sends requests to its own settings page.
// Only sends forms that must be rejected, so saved settings are never changed.
#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include "network.h"

static int failures = 0;

static void expect(const char* name, bool post, const char* path, const char* body,
                   const char* origin, int wantCode, const char* wantText) {
  HTTPClient http;
  static const char* keep[] = {"Location"};
  // Loopback: the setup WiFi address is unreachable until a phone joins.
  http.setConnectTimeout(2000);
  http.begin(String("http://127.0.0.1") + path);
  http.collectHeaders(keep, 1);
  if (origin) http.addHeader("Origin", origin);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int code = post ? http.POST(body) : http.GET();
  String text = code > 0 ? http.getString() + http.header("Location") : "";
  bool ok = code == wantCode && text.indexOf(wantText) >= 0;
  if (!ok) failures++;
  Serial.printf("%s %s: http %d, %u bytes\n", ok ? "ok  " : "FAIL", name, code, text.length());
  if (!ok) Serial.println(text.substring(0, 300));
  http.end();
}

static void tests(void*) {
  delay(1000);
  const char* save = "/save";
  expect("form", false, "/", "", nullptr, 200, "Your location");
  expect("phone probe redirects", false, "/generate_204", "", nullptr, 302, "http://192.168.4.1/");
  expect("no network", true, save, "ssid=&pass=&loc=1,2", nullptr, 400, "Choose a WiFi");
  expect("short password", true, save, "ssid=x&pass=123&loc=1,2", nullptr, 400, "8 to 63");
  expect("bad location", true, save, "ssid=x&pass=12345678&loc=home", nullptr, 400, "two numbers");
  expect("bad feed", true, save, "ssid=x&pass=12345678&loc=1,2&feed=ftp://a", nullptr, 400, "web address");
  expect("other website", true, save, "ssid=x&pass=12345678&loc=1,2", "http://evil.example", 403, "origin");
  expect("html is escaped", true, save, "ssid=%22%3E%3Cb%3E%26&pass=&loc=", nullptr, 400,
         "value=\"&quot;&gt;&lt;b&gt;&amp;\"");
  expect("units are kept", true, save, "ssid=x&pass=1&loc=1,2&units=km", nullptr, 400,
         "value=km selected");
  expect("sweep is kept", true, save, "ssid=x&pass=1&loc=1,2&sweep=off", nullptr, 400,
         "value=off selected");
  expect("outlines are kept", true, save, "ssid=x&pass=1&loc=1,2&outlines=off", nullptr, 400,
         "<option value=on>On</option><option value=off selected");
  Serial.printf("portal test done, %d failed, lowest heap %lu\n", failures,
                (unsigned long)ESP.getMinFreeHeap());
  vTaskDelete(nullptr);
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nportal test");
  network::begin();
  if (network::state() != network::State::Setup) {
    Serial.println("settings already saved; test needs a radar that is not set up");
    return;
  }
  xTaskCreate(tests, "tests", 8192, nullptr, 1, nullptr);
}

void loop() {
  network::loop();
  delay(2);
}
