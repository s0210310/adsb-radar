#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool parseLocation(const char* text, float& lat, float& lon) {
  while (*text == ' ' || *text == '(') text++;
  char* end;
  float a = strtof(text, &end);
  if (end == text) return false;
  const char* p = end;
  while (*p == ' ') p++;
  if (*p == ',') p++;
  else if (p == end) return false;
  float b = strtof(p, &end);
  if (end == p) return false;
  while (*end == ' ' || *end == ')') end++;
  if (*end) return false;
  if (!isfinite(a) || !isfinite(b) || fabsf(a) > 90 || fabsf(b) > 180) return false;
  lat = a;
  lon = b;
  return true;
}

bool buildFeedUrl(char* out, size_t size, const char* pattern, float lat, float lon, int dist) {
  size_t n = 0;
  while (*pattern) {
    char value[16] = {*pattern, 0};
    size_t skip = 1;
    // Two decimals is about 1 km: enough for a radar, without giving away an address.
    if (!strncmp(pattern, "{lat}", 5)) snprintf(value, sizeof(value), "%.2f", lat), skip = 5;
    else if (!strncmp(pattern, "{lon}", 5)) snprintf(value, sizeof(value), "%.2f", lon), skip = 5;
    else if (!strncmp(pattern, "{dist}", 6)) snprintf(value, sizeof(value), "%d", dist), skip = 6;
    size_t len = strlen(value);
    if (n + len >= size) return false;
    memcpy(out + n, value, len);
    n += len;
    pattern += skip;
  }
  out[n] = 0;
  return true;
}

bool validFeedUrl(const char* url) {
  if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) return false;
  for (; *url; url++)
    if (*url <= ' ' || *url > '~') return false;
  return true;
}
