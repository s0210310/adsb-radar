#include "trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lgfx/utility/lgfx_miniz.h>

// Unpacks a raw deflate stream; true if it produced exactly outSize bytes.
static bool inflateRaw(const uint8_t* in, size_t inSize, uint8_t* out, size_t outSize) {
  auto* d = (lgfx_tinfl_decompressor*)malloc(sizeof(lgfx_tinfl_decompressor));  // 11 KB, not for a stack
  if (!d) return false;
  lgfx_tinfl_init(d);
  size_t got = outSize;
  lgfx_tinfl_status s = lgfx_tinfl_decompress(d, in, &inSize, out, out, &got,
                                    TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  free(d);
  return s == TINFL_STATUS_DONE && got == outSize;
}

char* gunzip(const uint8_t* d, size_t n, size_t maxSize) {
  if (n < 18 || d[0] != 0x1f || d[1] != 0x8b || d[2] != 8) return nullptr;
  uint8_t flags = d[3];
  size_t p = 10;
  if (flags & 4) p += 2 + d[p] + (d[p + 1] << 8);  // extra field
  for (int bit = 8; bit <= 16; bit += 8)           // file name, comment
    if (flags & bit) {
      while (p < n && d[p]) p++;
      p++;
    }
  if (flags & 2) p += 2;
  if (p + 8 >= n) return nullptr;
  size_t size = d[n - 4] | d[n - 3] << 8 | d[n - 2] << 16 | (size_t)d[n - 1] << 24;
  if (!size || size > maxSize) return nullptr;
  char* out = (char*)malloc(size + 1);
  if (!out) return nullptr;
  if (!inflateRaw(d + p, n - 8 - p, (uint8_t*)out, size)) {
    free(out);
    return nullptr;
  }
  out[size] = 0;
  return out;
}

// Each point is [seconds, lat, lon, altitude, speed, track, flags, ...]. Flag 2 starts
// a new flight, so whatever came before is dropped.
bool parseTrace(const char* json, double until, float homeLat, float homeLon, History& out) {
  out.count = 0;
  const char* stamp = strstr(json, "\"timestamp\"");
  const char* p = strstr(json, "\"trace\"");
  if (!stamp || !p || !(stamp = strchr(stamp, ':')) || !(p = strchr(p, '['))) return false;
  double base = strtod(stamp + 1, nullptr);
  int depth = 1;
  Cone cone;
  bool inString = false;
  for (p++; *p && depth; p++) {
    if (inString) {
      if (*p == '\\' && p[1]) p++;
      else if (*p == '"') inString = false;
    } else if (*p == '"') {
      inString = true;
    } else if (*p == ']' || *p == '}') {
      depth--;
    } else if (*p == '[' || *p == '{') {
      depth++;
      if (depth != 2 || *p != '[') continue;
      double seconds;
      float lat, lon;
      if (sscanf(p, "[%lf ,%f ,%f", &seconds, &lat, &lon) != 3) continue;
      const char* f = p;
      for (int commas = 0; *f && *f != ']' && commas < 6; f++) commas += *f == ',';
      if (atoi(f) & 2) out.count = 0;
      if (base + seconds >= until) continue;
      Aircraft a{};
      a.lat = lat;
      a.lon = lon;
      Relative r = relativeTo(a, homeLat, homeLon, 0);
      appendPoint(out.points, out.count, sizeof(out.points) / sizeof(out.points[0]), cone,
                  toTrackPoint(r.eastNm, r.northNm));
    }
  }
  return depth == 0;
}

double parseHttpDate(const char* text) {
  int day, year, h, m, s;
  char month[4];
  if (sscanf(text, "%*3s, %d %3s %d %d:%d:%d", &day, month, &year, &h, &m, &s) != 6) return 0;
  const char* names = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char* found = strstr(names, month);
  if (!found || (found - names) % 3) return 0;
  int mon = (found - names) / 3 + 1;
  // Days since 1970, counting years from March so that leap days come last.
  int y = year - (mon <= 2), era = y / 400, yoe = y - era * 400;
  int doy = (153 * (mon + (mon > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  long days = era * 146097L + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return days * 86400.0 + h * 3600 + m * 60 + s;
}
