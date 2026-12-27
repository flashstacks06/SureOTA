#include "crypto.h"

#if defined(SUREOTA_BEARSSL)
#include <Arduino.h>
#include <BearSSLHelpers.h>
#include <StackThunk.h>
#include <bearssl/bearssl_ec.h>
#else
#include <mbedtls/pk.h>
#include <mbedtls/version.h>
#endif

namespace sureota {

std::string Sha256::hex() {
  uint8_t h[32];
  finish(h);
  std::string s;
  for (uint8_t b : h) {
    s += "0123456789abcdef"[b >> 4];
    s += "0123456789abcdef"[b & 15];
  }
  return s;
}

// Base64 estándar con relleno, sin espacios.
bool base64Decode(const char* in, size_t len, std::string& out) {
  out.clear();
  if (!len || len % 4) return false;
  size_t pad = in[len - 1] == '=' ? (in[len - 2] == '=' ? 2 : 1) : 0;
  out.reserve(len / 4 * 3);
  uint32_t acc = 0;
  for (size_t i = 0; i < len; i++) {
    char c = in[i];
    uint32_t v;
    if (c >= 'A' && c <= 'Z') v = (uint32_t)(c - 'A');
    else if (c >= 'a' && c <= 'z') v = (uint32_t)(c - 'a' + 26);
    else if (c >= '0' && c <= '9') v = (uint32_t)(c - '0' + 52);
    else if (c == '+') v = 62;
    else if (c == '/') v = 63;
    else if (c == '=' && i >= len - pad) v = 0;
    else return false;
    acc = (acc << 6) | v;
    if (i % 4 == 3) {
      out += (char)(acc >> 16);
      out += (char)(acc >> 8);
      out += (char)acc;
      acc = 0;
    }
  }
  out.resize(out.size() - pad);
  return true;
}

static void hashMessage(const std::string& payload, uint8_t hash[32]) {
  Sha256 sha;
  sha.add(SIGNATURE_PREFIX, sizeof SIGNATURE_PREFIX - 1);
  sha.add(payload.data(), payload.size());
  sha.finish(hash);
}

#if defined(SUREOTA_BEARSSL)

Sha256::Sha256() { reset(); }
Sha256::~Sha256() {}
void Sha256::reset() { br_sha256_init(&c_); }
void Sha256::add(const void* data, size_t len) { br_sha256_update(&c_, data, len); }
void Sha256::finish(uint8_t out[32]) { br_sha256_out(&c_, out); }

// La pila normal del ESP8266 (4 KB) no alcanza para comprobar una firma: se usa la segunda pila de BearSSL.
extern "C" uint32_t sureota_vrfy(const void* hash, const br_ec_public_key* key, const void* sig, size_t len) {
  return br_ecdsa_vrfy_asn1_get_default()(br_ec_get_default(), hash, 32, key, sig, len);
}
#if defined(ESP8266)
make_stack_thunk(sureota_vrfy);
extern "C" uint32_t thunk_sureota_vrfy(const void* hash, const br_ec_public_key* key, const void* sig, size_t len);
#else
// En el Pico la macro se llama distinto y devuelve bool.
make_stack_thunk_bool(sureota_vrfy, (const void* hash, const br_ec_public_key* key, const void* sig, size_t len), (hash, key, sig, len));
extern "C" bool thunk_sureota_vrfy(const void* hash, const br_ec_public_key* key, const void* sig, size_t len);
#endif

static bool isP256(const BearSSL::PublicKey& k) { return k.isEC() && k.getEC()->curve == BR_EC_secp256r1; }

bool publicKeyOk(const char* pem) {
  BearSSL::PublicKey k;
  return pem && k.parse(pem) && isP256(k);
}

bool signatureOk(const char* pem, const std::string& payload, const std::string& sig) {
  BearSSL::PublicKey k;
  if (!pem || sig.empty() || !k.parse(pem) || !isP256(k)) return false;
  uint8_t hash[32];
  hashMessage(payload, hash);
  stack_thunk_add_ref();
  bool ok = stack_thunk_ptr && thunk_sureota_vrfy(hash, k.getEC(), sig.data(), sig.size()) == 1;
  stack_thunk_del_ref();
  yield();
  return ok;
}

#else

// Por la interfaz genérica (md), que es igual en mbedtls 2, 3 y 4.
Sha256::Sha256() {
  mbedtls_md_init(&c_);
  mbedtls_md_setup(&c_, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0);
  reset();
}
Sha256::~Sha256() { mbedtls_md_free(&c_); }
void Sha256::reset() { mbedtls_md_starts(&c_); }
void Sha256::add(const void* data, size_t len) { mbedtls_md_update(&c_, (const unsigned char*)data, len); }
void Sha256::finish(uint8_t out[32]) {
  // Si el cifrado fallara, la huella queda en ceros y no coincide con ninguna.
  memset(out, 0, 32);
  mbedtls_md_finish(&c_, out);
}

namespace {
struct Key {
  mbedtls_pk_context pk;
  bool ok;
  explicit Key(const char* pem) {
    mbedtls_pk_init(&pk);
    ok = pem && pem[0] && mbedtls_pk_parse_public_key(&pk, (const unsigned char*)pem, strlen(pem) + 1) == 0 &&
         mbedtls_pk_get_bitlen(&pk) == 256;
#if MBEDTLS_VERSION_MAJOR < 4
    ok = ok && mbedtls_pk_can_do(&pk, MBEDTLS_PK_ECDSA);
#endif
  }
  ~Key() { mbedtls_pk_free(&pk); }
};
}  // namespace

bool publicKeyOk(const char* pem) { return Key(pem).ok; }

bool signatureOk(const char* pem, const std::string& payload, const std::string& sig) {
  Key k(pem);
  if (!k.ok || sig.empty()) return false;
  uint8_t hash[32];
  hashMessage(payload, hash);
  return mbedtls_pk_verify(&k.pk, MBEDTLS_MD_SHA256, hash, sizeof hash, (const unsigned char*)sig.data(), sig.size()) == 0;
}

#endif

}  // namespace sureota
