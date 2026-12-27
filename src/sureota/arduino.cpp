// Lo común a todas las plataformas: descargas por HTTP(S) y la clase SureOTA.
#include "arduino.h"
#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266) || defined(SUREOTA_PICO))

#include <time.h>

#include "util.h"

namespace sureota {

// ---- HTTP(S) -------------------------------------------------------------------------------------------------------

// Prepara el cliente para `url`, sin mandar nada todavía.
Error HttpSource::connect(const std::string& url) {
  close();
  bool https = isHttps(url);
  if ((!https || !caCert) && !allowInsecure) return Error::Insecure;
  if (https) {
#if defined(SUREOTA_BEARSSL)
    auto* c = new BearSSL::WiFiClientSecure();
    client_.reset(c);
    if (caCert) {
      if (time(nullptr) < 1700000000) return Error::ClockNotSet;  // BearSSL siempre revisa las fechas del certificado
      ca_.reset(new BearSSL::X509List(caCert));
      c->setTrustAnchors(ca_.get());
    } else {
      c->setInsecure();
    }
    c->setBufferSizes(tlsRxBuffer, 512);
#else
    auto* c = new NetClientSecure();
    client_.reset(c);
    if (caCert) c->setCACert(caCert);
    else c->setInsecure();
    c->setHandshakeTimeout((timeoutMs + 999) / 1000);
#endif
  } else {
    client_.reset(new NetClient());
  }
  http_.reset(new HTTPClient());
  http_->setReuse(false);
  http_->useHTTP10(true);  // sin respuestas por trozos (chunked): así los bytes llegan tal cual
#if defined(ESP32)
  http_->setConnectTimeout((int32_t)timeoutMs);
#endif
  http_->setTimeout((uint16_t)(timeoutMs > 60000 ? 60000 : timeoutMs));
  // Las redirecciones se siguen aquí para no mandar las cabeceras (tokens) a otro servidor ni bajar de https a http.
  http_->setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http_->begin(*client_, url.c_str())) {
    close();
    return Error::Connection;
  }
  return Error::Ok;
}

Error HttpSource::open(const std::string& first, uint32_t offset, Opened& out) {
  std::string url = first;
  for (int hop = 0; hop < 6; hop++) {
    Error e = connect(url);
    if (e != Error::Ok) return e;
    if (urlOrigin(url) == headersOrigin)
      for (auto& h : headers) http_->addHeader(h.first.c_str(), h.second.c_str());
    if (offset) http_->addHeader("Range", ("bytes=" + std::to_string(offset) + "-").c_str());
    const char* wanted[] = {"Content-Range", "Transfer-Encoding", "Location"};
    http_->collectHeaders(wanted, 3);

    int code = http_->GET();
    out.status = code > 0 ? code : 0;
    if (code <= 0) return code == HTTPC_ERROR_READ_TIMEOUT ? Error::Timeout : Error::Connection;
    if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
      url = resolveUrl(url, http_->header("Location").c_str());
      if (url.empty()) return Error::Http;
      continue;
    }
    if (http_->header("Transfer-Encoding").equalsIgnoreCase("chunked")) return Error::Http;
    int size = http_->getSize();
    if (code == 200) {
      out.offset = 0;
      out.total = size > 0 ? (uint32_t)size : 0;
      return Error::Ok;
    }
    if (code == 206 && offset && parseContentRange(http_->header("Content-Range").c_str(), out.offset, out.total)) return Error::Ok;
    return Error::Http;
  }
  return Error::Http;  // demasiadas redirecciones
}

int HttpSource::post(const std::string& url, const std::string& body, const std::vector<std::pair<std::string, std::string>>& extra) {
  if (connect(url) != Error::Ok) {
    close();
    return 0;
  }
  http_->addHeader("Content-Type", "application/json");
  for (auto& h : extra) http_->addHeader(h.first.c_str(), h.second.c_str());
  int code = http_->POST((uint8_t*)body.data(), body.size());
  close();
  return code > 0 ? code : 0;
}

int HttpSource::read(uint8_t* buf, size_t max) {
  NetClient* c = http_ ? http_->getStreamPtr() : nullptr;
  if (!c) return -1;
  int n = c->available();
  if (n > 0) {
    n = c->read(buf, (size_t)n < max ? (size_t)n : max);
    return n < 0 ? -1 : n;
  }
  return c->connected() ? 0 : -1;
}

void HttpSource::close() {
  if (http_) http_->end();
  http_.reset();  // antes que el cliente: todavía lo usa
  client_.reset();
#if defined(SUREOTA_BEARSSL)
  ca_.reset();
#endif
}

}  // namespace sureota

sureota::Error SureOTA::begin(const SureOTAConfig& c) {
  sureota::Error e = sureota::Engine::begin(c);
  if (e == sureota::Error::Busy || e == sureota::Error::RebootPending || e == sureota::Error::OnTrial) return e;
  source.caCert = c.caCert;
  source.allowInsecure = c.allowInsecure;
  source.timeoutMs = c.httpTimeoutMs;
  source.tlsRxBuffer = c.tlsRxBuffer;
  source.headers = c.headers;
  source.headersOrigin = sureota::urlOrigin(c.manifestUrl);
  // Se pregunta al arranque y no al motor: una versión nueva mal configurada también se tiene que regresar.
  uint32_t trial = c.trialMs ? c.trialMs : 600000;
  if (platform.pendingVerify()) platform.armDeadline(trial > 0x7fffffff ? 0xffffffff : trial * 2);
  return e;
}
#endif
