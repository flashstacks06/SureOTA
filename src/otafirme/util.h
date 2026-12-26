// Versiones, direcciones y cabeceras. Sin Arduino.
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <string>

namespace otafirme {

// Exactamente tres números de hasta 5 dígitos ("1.2.3"). Para versiones beta se usa el canal.
inline bool parseVersion(const char* s, uint32_t out[3]) {
  for (int i = 0; i < 3; i++) {
    uint32_t n = 0;
    int digits = 0;
    for (; *s >= '0' && *s <= '9'; s++) {
      if (++digits > 5) return false;
      n = n * 10 + (uint32_t)(*s - '0');
    }
    if (!digits || *s != (i < 2 ? '.' : '\0')) return false;
    if (i < 2) s++;
    out[i] = n;
  }
  return true;
}

// -1, 0 o 1. Las dos versiones ya deben ser válidas.
inline int compareVersions(const char* a, const char* b) {
  uint32_t x[3] = {0, 0, 0}, y[3] = {0, 0, 0};
  parseVersion(a, x);
  parseVersion(b, y);
  for (int i = 0; i < 3; i++)
    if (x[i] != y[i]) return x[i] > y[i] ? 1 : -1;
  return 0;
}

// "https://servidor:puerto" de una dirección, en minúsculas y con el puerto siempre. Vacío si no es http(s).
inline std::string urlOrigin(const std::string& url) {
  size_t p = url.find("://");
  if (p == std::string::npos) return "";
  std::string scheme = url.substr(0, p);
  for (char& c : scheme) c = (char)tolower((unsigned char)c);
  if (scheme != "http" && scheme != "https") return "";
  size_t start = p + 3, end = url.find_first_of("/?#", start);
  std::string host = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
  size_t at = host.rfind('@');
  if (at != std::string::npos) host = host.substr(at + 1);
  if (host.empty()) return "";
  for (char& c : host) c = (char)tolower((unsigned char)c);
  size_t colon = host.rfind(':');
  if (colon == std::string::npos || host.find(']', colon) != std::string::npos) host += scheme == "https" ? ":443" : ":80";
  return scheme + "://" + host;
}

inline bool isHttps(const std::string& url) { return urlOrigin(url).compare(0, 8, "https://") == 0; }

// `ref` puede ser completa, "//servidor/x", "/ruta" o relativa a la carpeta de `base`. Vacío si no se puede.
inline std::string resolveUrl(const std::string& base, const std::string& ref) {
  if (ref.empty()) return "";
  for (char c : ref)
    if ((unsigned char)c <= ' ' || c == 0x7f) return "";
  size_t scheme = ref.find("://");
  if (scheme != std::string::npos && scheme < ref.find_first_of("/?#")) return urlOrigin(ref).empty() ? "" : ref;
  if (urlOrigin(base).empty()) return "";
  size_t hostStart = base.find("://") + 3;
  if (ref.compare(0, 2, "//") == 0) return base.substr(0, hostStart - 2) + ref;
  size_t path = base.find_first_of("/?#", hostStart);
  std::string root = base.substr(0, path);
  if (ref[0] == '/') return root + ref;
  std::string dir = path == std::string::npos ? "/" : base.substr(path, base.find_first_of("?#", path) - path);
  size_t slash = dir.rfind('/');
  return root + (slash == std::string::npos ? "/" : dir.substr(0, slash + 1)) + ref;
}

// "bytes 100-199/200" -> first=100, total=200 (0 si el servidor puso "*").
inline bool parseContentRange(const char* h, uint32_t& first, uint32_t& total) {
  if (strncasecmp(h, "bytes ", 6) != 0) return false;
  h += 6;
  char* end;
  if (!isdigit((unsigned char)*h)) return false;
  unsigned long a = strtoul(h, &end, 10);
  if (*end != '-' || !isdigit((unsigned char)end[1])) return false;
  unsigned long b = strtoul(end + 1, &end, 10);
  if (*end != '/' || b < a) return false;
  if (strcmp(end + 1, "*") == 0) {
    total = 0;
  } else {
    if (!isdigit((unsigned char)end[1])) return false;
    unsigned long t = strtoul(end + 1, &end, 10);
    if (*end || b >= t) return false;
    total = (uint32_t)t;
  }
  first = (uint32_t)a;
  return true;
}

}  // namespace otafirme
