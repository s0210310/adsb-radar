#include "feed.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <atomic>
#include <new>
#include "config.h"
#include "feed_parser.h"
#include "photo.h"
#include "trace.h"

namespace feed {
namespace {
// Same response format. adsb.fi is for personal, non-commercial use, at most one request
// per second. adsb.lol is the backup.
const char* const SOURCES[] = {
    "https://opendata.adsb.fi/api/v3/lat/{lat}/lon/{lon}/dist/{dist}",
    "https://api.adsb.lol/v2/point/{lat}/{lon}/{dist}",
};
const char* const HISTORY_URL = "https://api.adsb.lol/1/trace/recent/%s";
const char* const PHOTO_URL = "https://airport-data.com/api/ac_thumb.json?%s=%s&n=1";
constexpr int MAX_PACKED = 16 * 1024, MAX_UNPACKED = 48 * 1024;
constexpr uint32_t MIN_GAP_MS = 2000;
constexpr uint32_t MAX_BACKOFF_MS = 60000;
constexpr int FAILURES_BEFORE_SWITCH = 3;
constexpr uint32_t RETRY_PRIMARY_MS = 10 * 60 * 1000;
constexpr uint32_t STALE_MS = 15000;  // on top of the normal wait between requests

Settings settings;
TaskHandle_t task = nullptr;
SemaphoreHandle_t lock = nullptr;
// Filled by the task while fresh is false, read by the display once it is true.
// Two lists instead of three saves 7 KB.
AircraftList incoming;
std::atomic<bool> fresh{false};
char wantedHex[8] = "";      // these also need the lock
uint32_t wantedBeforeMs = 0;
char wantedPhoto[8] = "", wantedRegistration[11] = "";
Photo* photo = nullptr;
History* history = nullptr;  // only allocated while on its way to the display
FeedParser parser;
std::atomic<int> range{25};
std::atomic<uint32_t> lastGoodMs{0};
std::atomic<int> lastStatus{0};
std::atomic<uint32_t> intervalMs{FEED_INTERVAL_MS};

esp_err_t onEvent(esp_http_client_event_t* e) {
  if (e->event_id == HTTP_EVENT_ON_DATA && esp_http_client_get_status_code(e->client) == 200)
    parser.write((const char*)e->data, e->data_len);
  return ESP_OK;
}

esp_http_client_handle_t openClient(const char* url) {
  esp_http_client_config_t c = {};
  c.url = url;
  c.event_handler = onEvent;
  c.timeout_ms = 8000;
  c.buffer_size = 2048;
  c.user_agent = "adsb-radar/1.0";
  c.crt_bundle_attach = esp_crt_bundle_attach;  // verifies the server's certificate
  c.keep_alive_enable = true;
  return esp_http_client_init(&c);
}

struct Download {
  uint8_t* data = nullptr;
  int size = 0, capacity = 0;
  double serverTime = 0;
};

esp_err_t onHistoryEvent(esp_http_client_event_t* e) {
  auto* d = (Download*)e->user_data;
  if (e->event_id == HTTP_EVENT_ON_HEADER && !strcasecmp(e->header_key, "date"))
    d->serverTime = parseHttpDate(e->header_value);
  if (e->event_id == HTTP_EVENT_ON_DATA) {
    // Allocated only now: setting up the secure connection needs that memory first.
    // It grows in small steps, as unpacking needs another 30 KB right after.
    constexpr int STEP = 2048;
    if (d->size + e->data_len > MAX_PACKED) return ESP_FAIL;
    if (d->size + e->data_len > d->capacity) {
      int wanted = (d->size + e->data_len + STEP - 1) / STEP * STEP;
      auto* grown = (uint8_t*)realloc(d->data, wanted);
      if (!grown) return ESP_FAIL;
      d->data = grown;
      d->capacity = wanted;
    }
    memcpy(d->data + d->size, e->data, e->data_len);
    d->size += e->data_len;
  }
  return ESP_OK;
}

// The caller has closed the aircraft connection: there is no memory for two.
void fetchHistory(const char* hex, uint32_t beforeMs) {
  uint32_t started = millis();
  int status = 0;
  char url[80];
  snprintf(url, sizeof(url), HISTORY_URL, hex);
  Download d;
  esp_http_client_config_t c = {};
  c.url = url;
  c.event_handler = onHistoryEvent;
  c.user_data = &d;
  c.timeout_ms = 8000;
  c.buffer_size = 2048;
  c.user_agent = "adsb-radar/1.0";
  c.crt_bundle_attach = esp_crt_bundle_attach;
  if (esp_http_client_handle_t client = esp_http_client_init(&c)) {
    if (esp_http_client_perform(client) == ESP_OK) status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
  }
  History* h = nullptr;
  if (status == 200 && d.data && d.serverTime > 0) {
    char* text = gunzip(d.data, d.size, MAX_UNPACKED);
    free(d.data);
    d.data = nullptr;
    h = new (std::nothrow) History;
    // Only what is older than the radar's own recording.
    double until = d.serverTime - (int32_t)(millis() - beforeMs) / 1000.0;
    if (text && h && parseTrace(text, until, settings.lat, settings.lon, *h)) {
      strlcpy(h->hex, hex, sizeof(h->hex));
    } else {
      delete h;
      h = nullptr;
    }
    free(text);
  }
  free(d.data);
  Serial.printf("history %s: %s, http %d, %d bytes, %d points, %lu ms\n", hex, h ? "ok" : "none",
                status, d.size, h ? h->count : 0, (unsigned long)(millis() - started));
  if (!h) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  delete history;
  history = h;
  xSemaphoreGive(lock);
}

// Receives either the search result or the picture.
struct PhotoDownload {
  char reply[768];
  size_t replySize = 0;
  JpegCollector* picture = nullptr;
};

esp_err_t onPhotoEvent(esp_http_client_event_t* e) {
  auto* d = (PhotoDownload*)e->user_data;
  if (e->event_id != HTTP_EVENT_ON_DATA || esp_http_client_get_status_code(e->client) != 200)
    return ESP_OK;
  if (d->picture) return d->picture->write((const uint8_t*)e->data, e->data_len) ? ESP_OK : ESP_FAIL;
  if (d->replySize + e->data_len >= sizeof(d->reply)) return ESP_FAIL;
  memcpy(d->reply + d->replySize, e->data, e->data_len);
  d->replySize += e->data_len;
  return ESP_OK;
}

// As with the history, the aircraft connection must be closed. Search and picture come
// from the same server and share one connection.
void fetchPhoto(const char* hex, const char* registration) {
  uint32_t started = millis();
  auto* p = new (std::nothrow) Photo;
  auto* d = new (std::nothrow) PhotoDownload;
  if (!p || !d) {
    delete p;
    delete d;
    return;
  }
  strlcpy(p->hex, hex, sizeof(p->hex));
  char url[160];
  esp_http_client_config_t c = {};
  c.url = "https://airport-data.com/";
  c.event_handler = onPhotoEvent;
  c.user_data = d;
  c.timeout_ms = 8000;
  c.buffer_size = 1024;
  c.user_agent = "adsb-radar/1.0";
  c.crt_bundle_attach = esp_crt_bundle_attach;
  c.keep_alive_enable = true;
  esp_http_client_handle_t client = esp_http_client_init(&c);

  // The registration finds more photos than the hex code, so that goes first.
  int status = 0;
  bool found = false;
  for (int attempt = 0; client && attempt < 2 && !found; attempt++) {
    if (attempt == 0 && !validRegistration(registration)) continue;
    if (attempt == 1 && !validRegistration(hex)) break;  // "~": not a real address
    snprintf(url, sizeof(url), PHOTO_URL, attempt ? "m" : "r", attempt ? hex : registration);
    esp_http_client_set_url(client, url);
    d->replySize = 0;
    status = esp_http_client_perform(client) == ESP_OK ? esp_http_client_get_status_code(client) : 0;
    if (status != 200 && status != 404) break;
    d->reply[d->replySize] = 0;
    found = status == 200 && parsePhotoReply(d->reply, url, sizeof(url), p->credit, sizeof(p->credit));
    p->status = Photo::Status::None;
  }
  if (found) {
    p->status = Photo::Status::Failed;
    JpegCollector picture;
    d->picture = &picture;
    esp_http_client_set_url(client, url);
    status = esp_http_client_perform(client) == ESP_OK ? esp_http_client_get_status_code(client) : 0;
    d->picture = nullptr;
    if (status == 200 && picture.complete()) {
      p->status = Photo::Status::Ok;
      p->width = picture.width();
      p->height = picture.height();
      p->size = picture.size();
      p->jpeg = picture.release();
    }
  }
  if (client) esp_http_client_cleanup(client);
  delete d;
  Serial.printf("photo %s: %s, http %d, %dx%d, %d bytes, %lu ms\n", hex,
                p->status == Photo::Status::Ok ? "ok" : p->status == Photo::Status::None ? "none" : "failed",
                status, p->width, p->height, p->size, (unsigned long)(millis() - started));
  xSemaphoreTake(lock, portMAX_DELAY);
  delete photo;
  photo = p;
  xSemaphoreGive(lock);
}

void run(void*) {
  esp_http_client_handle_t client = nullptr;
  int source = 0, failures = 0;
  uint32_t switchedAt = 0;
  bool custom = settings.feedUrl[0];

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      if (client) esp_http_client_cleanup(client), client = nullptr;
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    if (source && millis() - switchedAt > RETRY_PRIMARY_MS) {
      source = 0;
      if (client) esp_http_client_cleanup(client), client = nullptr;
    }

    while (fresh) vTaskDelay(pdMS_TO_TICKS(10));  // the display still has to take the last one
    uint32_t started = millis();
    int fetchedRange = range;
    char url[256];
    bool ok = buildFeedUrl(url, sizeof(url), custom ? settings.feedUrl : SOURCES[source],
                           settings.lat, settings.lon, max(10, fetchedRange + 2));
    if (ok) {
      if (!client) client = openClient(url);
      else esp_http_client_set_url(client, url);
      parser.begin(&incoming, settings.lat, settings.lon, millis());
      esp_err_t err = client ? esp_http_client_perform(client) : ESP_FAIL;
      int status = err == ESP_OK ? esp_http_client_get_status_code(client) : 0;
      lastStatus = status;
      ok = status == 200 && parser.complete();
      Serial.printf("feed %s: %s, http %d, %d aircraft, %lu ms\n",
                    custom ? "custom" : source ? "adsb.lol" : "adsb.fi",
                    ok ? "ok" : err != ESP_OK ? esp_err_to_name(err) : "bad response", status,
                    incoming.count, (unsigned long)(millis() - started));
    }

    uint32_t wait = source ? BACKUP_INTERVAL_MS : FEED_INTERVAL_MS;
    if (ok) {
      intervalMs = wait;
      failures = 0;
      lastGoodMs = millis();
      fresh = true;
    } else {
      // Slow down on errors: adsb.fi blocks clients that keep sending bad requests.
      failures++;
      wait = min<uint32_t>(MAX_BACKOFF_MS, wait << min(failures, 4));
      if (client) esp_http_client_cleanup(client), client = nullptr;
      if (!custom && failures % FAILURES_BEFORE_SWITCH == 0) {
        source = !source;
        switchedAt = millis();
        wait = FEED_INTERVAL_MS;
      }
    }

    // Sleep, but wake early if the user zoomed out beyond what was fetched.
    // The gap counts from the end of a request: the first one takes seconds to connect,
    // so the server only sees it near the end.
    uint32_t finished = millis();
    for (;;) {
      bool wider = ok && range > max(8, fetchedRange);
      bool due = wider || millis() - started >= wait;
      if (due && millis() - finished >= MIN_GAP_MS) break;
      char hex[8], photoHex[8], registration[11];
      xSemaphoreTake(lock, portMAX_DELAY);
      strlcpy(hex, wantedHex, sizeof(hex));
      uint32_t before = wantedBeforeMs;
      wantedHex[0] = 0;
      strlcpy(photoHex, wantedPhoto, sizeof(photoHex));
      strlcpy(registration, wantedRegistration, sizeof(registration));
      wantedPhoto[0] = 0;
      xSemaphoreGive(lock);
      if (hex[0]) {
        if (client) esp_http_client_cleanup(client), client = nullptr;
        fetchHistory(hex, before);
      }
      if (photoHex[0]) {
        if (client) esp_http_client_cleanup(client), client = nullptr;
        fetchPhoto(photoHex, registration);
      }
      vTaskDelay(pdMS_TO_TICKS(50));
    }
  }
}
}  // namespace

void begin(const Settings& s, int rangeNm) {
  if (task) return;
  settings = s;
  range = rangeNm;
  lastGoodMs = millis();
  lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(run, "feed", 8192, nullptr, 1, &task, 0);
}

void setRange(int nm) { range = nm; }

bool take(AircraftList& out) {
  if (!fresh) return false;
  out = incoming;
  fresh = false;
  return true;
}

void requestHistory(const char* hex, uint32_t beforeMs) {
  // "~" marks addresses that are not real ICAO ones; those have no history. Someone with
  // their own data source may not want requests going elsewhere.
  if (!lock || strlen(hex) != 6 || hex[0] == '~' || settings.feedUrl[0]) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  strlcpy(wantedHex, hex, sizeof(wantedHex));
  wantedBeforeMs = beforeMs;
  xSemaphoreGive(lock);
}

bool takeHistory(History& out) {
  if (!lock) return false;
  xSemaphoreTake(lock, portMAX_DELAY);
  History* h = history;
  history = nullptr;
  xSemaphoreGive(lock);
  if (!h) return false;
  out = *h;
  delete h;
  return true;
}

Photo::~Photo() { free(jpeg); }

void requestPhoto(const char* hex, const char* registration) {
  if (!lock) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  strlcpy(wantedPhoto, hex, sizeof(wantedPhoto));
  strlcpy(wantedRegistration, registration, sizeof(wantedRegistration));
  xSemaphoreGive(lock);
}

Photo* takePhoto() {
  if (!lock) return nullptr;
  xSemaphoreTake(lock, portMAX_DELAY);
  Photo* p = photo;
  photo = nullptr;
  xSemaphoreGive(lock);
  return p;
}

const char* problem(uint32_t now) {
  if (WiFi.status() != WL_CONNECTED) return "WiFi lost";
  int32_t age = now - lastGoodMs;
  if (age < (int32_t)(intervalMs + STALE_MS)) return "";
  return lastStatus == 429 ? "Feed busy" : "No data";
}
}  // namespace feed
