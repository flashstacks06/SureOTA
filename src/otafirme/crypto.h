// SHA-256 y firma ECDSA P-256. En ESP8266 usa BearSSL; en lo demás, mbedtls. Las dos vienen con Arduino.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <string>

#if defined(ESP8266)
#include <bearssl/bearssl_hash.h>
#else
#include <mbedtls/md.h>
#endif

namespace otafirme {

class Sha256 {
 public:
  Sha256();
  ~Sha256();
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;
  void reset();
  void add(const void* data, size_t len);
  void finish(uint8_t out[32]);
  std::string hex();

 private:
#if defined(ESP8266)
  br_sha256_context c_;
#else
  mbedtls_md_context_t c_;
#endif
};

bool base64Decode(const char* in, size_t len, std::string& out);

// Lo firmado es este prefijo seguido de los bytes exactos de los datos. El prefijo evita que una firma hecha con la
// misma llave para otra cosa sirva aquí. tools/otafirme.py usa el mismo.
static const char SIGNATURE_PREFIX[] = "otafirme-v1\n";

bool signatureOk(const char* publicKeyPem, const std::string& payload, const std::string& derSignature);
bool publicKeyOk(const char* pem);  // PEM de una llave EC P-256

}  // namespace otafirme
