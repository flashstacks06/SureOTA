// Pruebas del motor en la computadora, con una flash, un reloj y un servidor simulados.
#include <stdio.h>

#include <fstream>
#include <map>
#include <sstream>

#include "../src/sureota/engine.h"
#include "../src/sureota/portal_page.h"
#include "../src/sureota/reporter.h"
#include "../src/sureota/util.h"

using namespace sureota;

static int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FALLA %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
#define SAME(e, want) do { checks++; Error g_ = (e); if (g_ != (want)) { fails++; printf("FALLA %s:%d  %s dio %s\n", __FILE__, __LINE__, #e, errorText(g_)); } } while (0)

static std::string dir;
static std::string slurp(const std::string& name) {
  std::ifstream f(dir + "/" + name, std::ios::binary);
  if (!f) { printf("falta %s\n", name.c_str()); exit(2); }
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

struct FakeFlash : Flash {
  size_t cap = 1 << 20;
  std::string data;
  int begins = 0, activated = 0, aborted = 0;
  bool failFinish = false, failWrite = false, failBegin = false;
  Image image = Image::Firmware;
  size_t capacity(Image) override { return cap; }
  bool begin(Image i, size_t) override { begins++; image = i; data.clear(); return !failBegin; }
  bool write(const uint8_t* d, size_t n) override { if (failWrite) return false; data.append((const char*)d, n); return true; }
  bool finish() override { if (failFinish) return false; activated++; return true; }
  void abort() override { aborted++; }
};

struct FakePlatform : Platform {
  uint32_t now = 0xffffff00u;  // cerca de que millis() dé la vuelta
  std::string saved;
  bool pending = false, failSave = false, rollback = true;
  int valid = 0, invalid = 0, restarts = 0;
  uint32_t millis() override { return now; }
  void sleep(uint32_t ms) override { now += ms; }
  uint32_t random() override { return 7; }
  std::string deviceId() override { return "aabbccddeeff"; }
  bool load(State& s) override { return saved.empty() || decodeState(saved, s); }
  bool save(const State& s) override { if (failSave) return false; saved = encodeState(s); return true; }
  bool pendingVerify() override { return pending; }
  bool canRollback() override { return rollback; }
  bool markValid() override { valid++; pending = false; return true; }
  void markInvalidAndRestart() override { invalid++; }
  void restart() override { restarts++; }
};

struct FakeSource : Source {
  std::map<std::string, std::string> files;
  bool ranges = true, down = false, stall = false, sayTotal = true;
  uint32_t wrongOffset = 0;
  std::vector<size_t> cuts;  // corta la conexión después de tantos bytes
  std::vector<uint32_t> asked;
  int status = 0;
  std::string body;
  size_t pos = 0, limit = 0;
  Error open(const std::string& url, uint32_t off, Opened& o) override {
    if (down) return Error::Connection;
    if (status) { o.status = status; return Error::Http; }
    auto it = files.find(url);
    if (it == files.end()) { o.status = 404; return Error::Http; }
    bool bin = url.find(".bin") != std::string::npos;
    if (bin) asked.push_back(off);
    o.offset = ranges ? off + (off ? wrongOffset : 0) : 0;
    o.status = o.offset ? 206 : 200;
    o.total = sayTotal ? (uint32_t)it->second.size() : 0;
    body = it->second.substr(o.offset);
    pos = 0;
    limit = body.size();
    if (bin && !cuts.empty()) { limit = std::min(limit, cuts.front()); cuts.erase(cuts.begin()); }
    return Error::Ok;
  }
  int read(uint8_t* b, size_t max) override {
    if (stall) return 0;
    if (pos >= limit) return -1;
    size_t n = std::min(max, limit - pos);
    memcpy(b, body.data() + pos, n);
    pos += n;
    return (int)n;
  }
  void close() override {}
};

static std::string k1, k2, k3, good, bin, binUrl;
static const std::string URL = "https://x.test/ota/manifest.json";

struct Rig {
  FakePlatform p;
  FakeFlash f;
  FakeSource s;
  Engine e{p, f, s};
  Config c;
  std::vector<Event> events;
  std::vector<Error> errors;  // el de cada aviso
  Rig() {
    c.identity = SUREOTA_ID("prod", "hw1", "1.0.0");
    c.keys = {k1.c_str()};
    c.manifestUrl = URL;
    c.jitterPercent = 0;
    c.onEvent = [this](Event ev, Error err) { events.push_back(ev); errors.push_back(err); };
    s.files[URL] = good;
    s.files[binUrl] = bin;
  }
  Error begin() { return e.begin(c); }
  void run(uint32_t ms, uint32_t step = 1000) { for (uint32_t t = 0; t < ms; t += step) { p.now += step; e.handle(); } }
  bool saw(Event x) { return count(x) > 0; }
  int count(Event x) { int n = 0; for (Event v : events) n += v == x; return n; }
  // Un Installing y exactamente un resultado: Installed (Ok) o Failed con ese error.
  bool attempt(Error e) {
    bool ok = e == Error::Ok;
    return count(Event::Installing) == 1 && count(Event::Installed) == ok && count(Event::Failed) == !ok && errors.back() == e;
  }
  bool silent() { return !saw(Event::Installing) && !saw(Event::Installed) && !saw(Event::Failed); }
};

static void testUtil() {
  uint32_t v[3];
  CHECK(parseVersion("1.2.3", v) && v[2] == 3);
  for (const char* bad : {"", "1.2", "1.2.3.4", "1.2.3 ", "v1.2.3", "1..3", "1.2.-3", "123456.0.0", "1.2.3-beta"}) CHECK(!parseVersion(bad, v));
  CHECK(compareVersions("1.10.0", "1.9.9") > 0 && compareVersions("1.0.0", "1.0.0") == 0 && compareVersions("0.9.0", "1.0.0") < 0);
  CHECK(urlOrigin("HTTPS://A.com/x") == "https://a.com:443" && urlOrigin("http://a.com:80") == urlOrigin("http://a.com/y"));
  CHECK(urlOrigin("https://a.com@malo.com/") == "https://malo.com:443" && urlOrigin("ftp://a").empty() && urlOrigin("x").empty());
  CHECK(resolveUrl("https://a.com/ota/m.json?x=/1", "b.bin") == "https://a.com/ota/b.bin");
  CHECK(resolveUrl("https://a.com", "b.bin") == "https://a.com/b.bin");
  CHECK(resolveUrl("https://a.com/ota/m.json", "/b.bin") == "https://a.com/b.bin");
  CHECK(resolveUrl("https://a.com/m", "//b.com/c") == "https://b.com/c");
  CHECK(resolveUrl("https://a.com/m", "http://b.com/c") == "http://b.com/c");
  CHECK(resolveUrl("", "b.bin").empty() && resolveUrl("https://a.com/", "a\r\nX: y").empty() && resolveUrl("https://a.com/", "ftp://b/c").empty());
  uint32_t a, t;
  CHECK(parseContentRange("bytes 100-199/200", a, t) && a == 100 && t == 200);
  CHECK(parseContentRange("bytes 5-9/*", a, t) && a == 5 && t == 0);
  for (const char* bad : {"", "bytes", "bytes */200", "bytes 5-4/200", "bytes 5-200/200", "bytes -5/9", "items 1-2/3", "bytes 1-2/3x"}) CHECK(!parseContentRange(bad, a, t));
  std::string o;
  CHECK(base64Decode("YWI=", 4, o) && o == "ab" && base64Decode("YQ==", 4, o) && o == "a" && base64Decode("YWJj", 4, o) && o == "abc");
  for (const char* bad : {"", "YWI", "Y=I=", "YW\nj", "====", "Y==="}) CHECK(!base64Decode(bad, strlen(bad), o));
  State s, r;
  s.hash = std::string(64, 'a'); s.attempts = 2; s.trial = true; s.version = "1.2.3"; s.fsVersion = "4.5.6";
  CHECK(decodeState(encodeState(s), r) && r.hash == s.hash && r.attempts == 2 && r.trial && r.version == "1.2.3" && r.fsVersion == "4.5.6");
  CHECK(!decodeState("a|b", r));
}

// Cada línea de casos.txt: nombre|error esperado|versión instalada|canal|llaves|firmas mínimas|permite bajar|permite archivos|versión elegida
static void testCases() {
  std::istringstream list(slurp("casos.txt"));
  std::string line;
  int n = 0;
  while (std::getline(list, line)) {
    std::vector<std::string> p;
    std::istringstream l(line);
    for (std::string x; std::getline(l, x, '|');) p.push_back(x);
    p.resize(9);
    Rig r;
    std::string id = "SUREOTA1|prod|hw1|" + p[2] + "|";
    r.c.identity = id.c_str();
    r.c.channel = p[3];
    r.c.keys.clear();
    for (char k : p[4]) r.c.keys.push_back(k == '1' ? k1.c_str() : k == '2' ? k2.c_str() : k3.c_str());
    r.c.minSignatures = (uint8_t)atoi(p[5].c_str());
    r.c.allowDowngrade = p[6] == "1";
    r.c.allowFilesystem = p[7] == "1";
    SAME(r.begin(), Error::Ok);
    std::string m = slurp("caso_" + p[0] + ".json");
    Error e = r.e.offer(m.data(), m.size(), URL);
    checks++;
    n++;
    if (p[1] != errorText(e) || (e == Error::Ok && r.e.package().version != p[8])) {
      fails++;
      printf("FALLA caso %s: dio %s (%s), se esperaba %s\n", p[0].c_str(), errorText(e), r.e.package().version.c_str(), p[1].c_str());
    }
    if (e != Error::Ok) {
      SAME(r.e.install(), Error::NotReady);
      SAME(r.e.beginWrite(), Error::NotReady);
      CHECK(!r.f.begins);
    }
  }
  printf("%d manifiestos\n", n);
  CHECK(n > 30);
}

static void testConfig() {
  auto bad = [](std::function<void(Config&)> f) { Rig r; f(r.c); SAME(r.begin(), Error::BadConfig); SAME(r.e.check(), Error::NotReady); r.run(60000); CHECK(!r.f.begins); };
  bad([](Config& c) { c.identity = nullptr; });
  bad([](Config& c) { c.identity = "SUREOTA1|a|b|1.0|"; });
  bad([](Config& c) { c.identity = "SUREOTA1|a|b|1.0.0|x"; });
  bad([](Config& c) { c.keys.clear(); });
  bad([](Config& c) { c.keys = {"no es una llave"}; });
  bad([](Config& c) { c.keys = {k1.c_str(), k1.c_str()}; });
  bad([](Config& c) { c.minSignatures = 2; });
  bad([](Config& c) { c.minSignatures = 0; });
  bad([](Config& c) { c.manifestUrl = "x"; });
  bad([](Config& c) { c.allowUnsigned = true; });  // con llaves parecería protegido sin estarlo
}

static void testUnsigned() {
  auto unsignedRig = [](Rig& r, const std::string& caso) {
    r.c.keys.clear();
    r.c.allowUnsigned = true;
    r.s.files[URL] = slurp("caso_" + caso + ".json");
    SAME(r.begin(), Error::Ok);
  };
  // Un manifiesto sin firma se instala; el equipo con llaves lo sigue rechazando (casos sin_firma).
  { Rig r; unsignedRig(r, "sin_firma"); SAME(r.e.check(), Error::Ok); SAME(r.e.install(), Error::Ok); CHECK(r.f.begins == 1); }
  // La huella y los campos se comprueban igual.
  { Rig r; unsignedRig(r, "sin_firma"); r.s.files[binUrl] = std::string(bin.size(), 'x'); SAME(r.e.check(), Error::Ok); SAME(r.e.install(), Error::HashMismatch); }
  { Rig r; unsignedRig(r, "ajeno_product"); SAME(r.e.check(), Error::NoMatch); }
  { Rig r; unsignedRig(r, "nulo_en_version"); SAME(r.e.check(), Error::BadManifest); }
  // Paso a firmado: el equipo sin llaves acepta una versión firmada.
  { Rig r; unsignedRig(r, "bueno"); SAME(r.e.check(), Error::Ok); }
}

static void testUpload() {
  auto send = [](Rig& r, const std::string& b, size_t step) {
    Error e = r.e.beginUpload((uint32_t)b.size());
    for (size_t i = 0; e == Error::Ok && i < b.size(); i += step)
      e = r.e.write((const uint8_t*)b.data() + i, std::min(step, b.size() - i));
    return e == Error::Ok ? r.e.endWrite() : e;
  };
  auto open = [](Rig& r) { r.c.keys.clear(); r.c.allowUnsigned = true; SAME(r.begin(), Error::Ok); };
  for (size_t step : {(size_t)1, (size_t)7, (size_t)1460, bin.size()}) {
    Rig r; open(r);
    SAME(send(r, bin, step), Error::Ok);
    CHECK(r.e.rebootPending() && r.f.activated == 1 && r.f.data == bin && r.e.failedVersion() == "1.1.0");
  }
  // La identidad al final del archivo también se encuentra.
  { Rig r; open(r); SAME(send(r, std::string(3000, 'x') + "SUREOTA1|prod|hw1|2.0.0|", 1000), Error::Ok); }
  for (const std::string& bad : {std::string(3000, 'x'), "SUREOTA1|otro|hw1|2.0.0|" + std::string(500, 'x'),
                                 "SUREOTA1|prod|hw2|2.0.0|" + std::string(500, 'x'), bin + "SUREOTA1|prod|hw1|9.0.0|"}) {
    Rig r; open(r);
    SAME(send(r, bad, 512), Error::NoMatch);
    CHECK(!r.f.activated && r.f.aborted && !r.e.writing() && !r.e.rebootPending());
    SAME(r.e.beginWrite(), Error::NotReady);
  }
  { Rig r; SAME(r.begin(), Error::Ok); SAME(r.e.beginUpload(100), Error::BadConfig); CHECK(!r.f.begins); }  // con llaves no
  { Rig r; open(r); SAME(r.e.beginUpload(0), Error::SizeMismatch); SAME(r.e.beginUpload((1 << 20) + 1), Error::NoSpace); CHECK(!r.f.begins); }
}

static void testRecovery() {
  State state;
  CHECK(decodeState("|0|0||", state));
  CHECK(decodeState("|0|0|1.2.3|2.0.0", state));
  for (const char* bad : {"|256|0||", "|-1|0||", "|x|0||", "|0|2||", "|0|1||", "ab|1|0|1.0.0|",
                          "|0|0|bad|", "|0|0||bad", "|0|0|||"})
    CHECK(!decodeState(bad, state));
  {
    Rig r;
    r.p.saved = "invalid";
    SAME(r.begin(), Error::Storage);
    SAME(r.e.check(), Error::NotReady);
    SAME(r.e.offer(good.data(), good.size(), URL), Error::NotReady);
    SAME(r.e.install(), Error::NotReady);
    SAME(r.e.beginWrite(), Error::NotReady);
    r.run(60000);
    CHECK(!r.f.begins && r.p.saved == "invalid");
    r.p.saved.clear();
    SAME(r.begin(), Error::Ok);
    SAME(r.e.check(), Error::Ok);
    SAME(r.e.beginWrite(), Error::Ok);
    SAME(r.begin(), Error::Busy);
    CHECK(r.e.writing() && r.e.hasPackage());
    r.e.abortWrite();
    SAME(r.e.install(), Error::Ok);
    SAME(r.begin(), Error::RebootPending);
  }
  {
    Rig r;
    r.p.saved = "invalid";
    r.p.pending = true;
    SAME(r.begin(), Error::Storage);
    SAME(r.e.confirm(), Error::Storage);
    r.run(r.c.trialMs);
    CHECK(r.p.invalid && !r.p.valid && r.p.saved == "invalid");
  }
  {
    Rig r;
    r.p.rollback = false;
    r.p.saved = "invalid";
    SAME(r.begin(), Error::Ok);
    SAME(r.e.check(), Error::Ok);
    SAME(r.e.install(), Error::Ok);
  }
  {
    Rig r;
    r.c.maxAttempts = 1;
    r.f.failFinish = true;
    r.begin();
    SAME(r.e.check(), Error::Ok);
    SAME(r.e.install(), Error::Activate);
    CHECK(!r.e.hasPackage());
    SAME(r.e.install(), Error::NotReady);
    SAME(r.e.beginWrite(), Error::NotReady);
    CHECK(r.f.begins == 1);
    Rig b;
    b.c.maxAttempts = 1;
    b.p.saved = r.p.saved;
    b.begin();
    SAME(b.e.check(), Error::Blocked);
    b.p.failSave = true;
    SAME(b.e.forgetFailures(), Error::Storage);
    SAME(b.e.check(), Error::Blocked);
    b.p.failSave = false;
    SAME(b.e.forgetFailures(), Error::Ok);
    SAME(b.e.check(), Error::Ok);
  }
}

static void testDeadline() {
  {
    Rig r;
    r.p.pending = true;
    r.c.manifestUrl.clear();
    r.c.trialMs = 5000;
    r.c.stableMs = 3000;
    r.c.healthy = [] { return true; };
    SAME(r.begin(), Error::Ok);
    r.run(4000);
    CHECK(r.p.valid == 1 && !r.p.invalid);
  }
  {
    Rig r;
    r.p.pending = true;
    r.c.manifestUrl.clear();
    r.c.trialMs = 5000;
    r.c.stableMs = 0;
    r.c.healthy = [&] { r.p.now += 5000; return true; };
    SAME(r.begin(), Error::Ok);
    r.e.handle();
    r.e.handle();
    CHECK(!r.p.valid && r.p.invalid);
  }
  for (uint32_t stable : {5000u, 7000u}) {
    Rig r;
    r.c.trialMs = 5000;
    r.c.stableMs = stable;
    SAME(r.begin(), Error::BadConfig);
  }
  for (uint32_t elapsed : {4999u, 5000u, 5001u}) {
    Rig r;
    r.p.pending = true;
    r.c.manualConfirm = true;
    r.c.trialMs = 5000;
    SAME(r.begin(), Error::Ok);
    r.p.now += elapsed;
    SAME(r.begin(), Error::OnTrial);  // no reiniciar el plazo al desbordarse millis()
    SAME(r.e.confirm(), elapsed < 5000 ? Error::Ok : Error::Timeout);
    CHECK(r.p.valid == (elapsed < 5000));
  }
  {
    Rig r;
    bool busy = true;
    r.p.pending = true;
    r.c.manifestUrl.clear();
    r.c.trialMs = 5000;
    r.c.stableMs = 2000;
    r.c.healthy = [] { return true; };
    r.c.canInstall = [&] { return !busy; };
    SAME(r.begin(), Error::Ok);
    r.p.now += 3000;
    r.e.handle();
    r.run(3000);
    CHECK(!r.p.valid && !r.p.invalid);
    SAME(r.e.confirm(), Error::Timeout);
    r.p.now -= 6000;  // simular otra vuelta completa del reloj
    SAME(r.e.confirm(), Error::Timeout);
    busy = false;
    r.e.handle();
    CHECK(!r.p.valid && r.p.invalid);
  }
}

static void testDownload() {
  { Rig r; r.begin(); SAME(r.e.check(), Error::Ok); CHECK(!r.f.begins); SAME(r.e.install(), Error::Ok);
    CHECK(r.f.data == bin && r.f.activated == 1 && r.e.rebootPending());
    SAME(r.e.check(), Error::RebootPending); SAME(r.e.install(), Error::RebootPending); }
  { Rig r; r.s.sayTotal = false; r.begin(); SAME(r.e.check(), Error::Ok); SAME(r.e.install(), Error::Ok); CHECK(r.f.data == bin); }
  { Rig r; r.s.cuts = {5000, 7000}; r.begin(); r.e.check(); SAME(r.e.install(), Error::Ok);  // reanuda
    CHECK(r.f.data == bin && r.f.begins == 1); CHECK((r.s.asked == std::vector<uint32_t>{0, 5000, 12000})); }
  { Rig r; r.s.cuts = {5000}; r.s.ranges = false; r.begin(); r.e.check(); SAME(r.e.install(), Error::Ok);  // el servidor ignora el rango
    CHECK(r.f.data == bin && r.f.begins == 1); }
  { Rig r; r.s.cuts = {5000}; r.s.wrongOffset = 1; r.begin(); r.e.check(); SAME(r.e.install(), Error::Http); CHECK(!r.f.activated && r.f.aborted); }
  { Rig r; r.s.cuts = std::vector<size_t>(50, 0); r.begin(); r.e.check(); SAME(r.e.install(), Error::Connection); CHECK(r.s.asked.size() == 6 && !r.f.activated); }
  { Rig r; std::string x = bin; x[9000] ^= 1; r.s.files[binUrl] = x; r.begin(); r.e.check(); SAME(r.e.install(), Error::HashMismatch); CHECK(!r.f.activated && r.f.aborted && r.p.saved.empty()); }
  { Rig r; r.s.files[binUrl] = bin + "x"; r.begin(); r.e.check(); SAME(r.e.install(), Error::SizeMismatch); CHECK(!r.f.begins); }
  { Rig r; r.s.files[binUrl] = bin.substr(1); r.begin(); r.e.check(); SAME(r.e.install(), Error::SizeMismatch); CHECK(!r.f.begins); }
  { Rig r; r.s.sayTotal = false; r.s.files[binUrl] = bin.substr(0, 100); r.begin(); r.e.check(); CHECK(r.e.install() != Error::Ok); CHECK(!r.f.activated); }
  { Rig r; r.s.files.erase(binUrl); r.begin(); r.e.check(); SAME(r.e.install(), Error::Http); CHECK(r.e.httpStatus() == 404 && !r.f.begins); }
  { Rig r; r.f.failWrite = true; r.begin(); r.e.check(); SAME(r.e.install(), Error::Flash); CHECK(!r.f.activated); }
  { Rig r; bool stop = false; r.c.cancelled = [&] { return stop; }; r.c.onProgress = [&](uint32_t d, uint32_t) { stop = d > 3000; };
    r.begin(); r.e.check(); SAME(r.e.install(), Error::Cancelled); CHECK(!r.f.activated && r.f.aborted); }
  { Rig r; r.begin(); r.e.check(); r.s.stall = true; uint32_t t = r.p.now; SAME(r.e.install(), Error::Timeout); CHECK(r.p.now - t < 300000); }
  { Rig r; r.c.canInstall = [] { return false; }; r.begin(); r.e.check(); SAME(r.e.install(), Error::Busy); CHECK(!r.f.begins && r.s.asked.empty()); }
  { Rig r; r.p.failSave = true; r.begin(); r.e.check(); SAME(r.e.install(), Error::Storage); CHECK(!r.f.activated); }
  { Rig r; r.p.failSave = true; r.p.rollback = false; r.begin(); r.e.check(); SAME(r.e.install(), Error::Ok); CHECK(r.f.activated); }
  { Rig r; r.s.files[URL] = std::string(20000, ' '); r.begin(); SAME(r.e.check(), Error::ManifestTooBig); r.s.sayTotal = false; SAME(r.e.check(), Error::ManifestTooBig); }
  { Rig r; r.f.cap = 100; r.begin(); SAME(r.e.check(), Error::NoSpace); }
}

static void testPush() {
  auto feed = [](Rig& r, const std::string& d) { Error e = Error::Ok; for (size_t i = 0; i < d.size() && e == Error::Ok; i += 700) e = r.e.write((const uint8_t*)d.data() + i, std::min<size_t>(700, d.size() - i)); return e; };
  { Rig r; r.c.manifestUrl = ""; r.begin(); SAME(r.e.beginWrite(), Error::NotReady); SAME(r.e.offer(good.data(), good.size()), Error::Ok);
    SAME(r.e.install(), Error::BadManifest);  // sin dirección base no hay de dónde bajarla
    SAME(r.e.beginWrite(), Error::Ok); SAME(r.e.offer(good.data(), good.size()), Error::Busy); SAME(feed(r, bin), Error::Ok); SAME(r.e.endWrite(), Error::Ok);
    CHECK(r.f.data == bin && r.f.activated == 1); r.e.handle(); CHECK(r.p.restarts == 1); }
  { Rig r; r.begin(); r.e.offer(good.data(), good.size()); r.e.beginWrite(); SAME(feed(r, bin + "x"), Error::SizeMismatch); SAME(r.e.endWrite(), Error::NotReady); CHECK(!r.f.activated); }
  { Rig r; r.begin(); r.e.offer(good.data(), good.size()); r.e.beginWrite(); feed(r, bin.substr(0, 50)); SAME(r.e.endWrite(), Error::SizeMismatch); CHECK(!r.f.activated); }
  { Rig r; std::string x = bin; x[0] ^= 1; r.begin(); r.e.offer(good.data(), good.size()); r.e.beginWrite(); feed(r, x); SAME(r.e.endWrite(), Error::HashMismatch); CHECK(!r.f.activated); }
}

// Un equipo completo: instala, reinicia con otro motor y se confirma o se regresa.
static void testTrial() {
  auto boot = [](Rig& from, Rig& to, bool newImage) { to.p.saved = from.p.saved; to.p.pending = newImage; to.c.identity = newImage ? "SUREOTA1|prod|hw1|1.1.0|" : "SUREOTA1|prod|hw1|1.0.0|"; to.begin(); };
  Rig a;
  a.begin();
  a.run(60000);
  CHECK(a.saw(Event::Available) && a.saw(Event::Installing) && a.saw(Event::Installed) && a.p.restarts);
  { Rig b; boot(a, b, true); CHECK(b.e.onTrial()); SAME(b.e.offer(good.data(), good.size(), URL), Error::UpToDate);
    b.run(120000); CHECK(b.p.valid == 1 && !b.p.invalid && b.saw(Event::Confirmed)); CHECK(!b.e.onTrial());
    Rig c; boot(b, c, false); c.c.identity = "SUREOTA1|prod|hw1|1.1.0|"; c.run(1000); CHECK(!c.saw(Event::Reverted)); }
  { Rig b; b.s.down = true; boot(a, b, true); b.run(9 * 60000); CHECK(!b.p.valid && !b.p.invalid); b.run(2 * 60000); CHECK(b.p.invalid && !b.p.valid); }  // sin servidor
  { Rig b; b.c.healthy = [] { return false; }; boot(a, b, true); b.run(11 * 60000); CHECK(b.p.invalid && !b.p.valid); }
  { Rig b; b.s.files[URL] = slurp("caso_llave_ajena.json"); boot(a, b, true); b.run(11 * 60000); CHECK(b.p.invalid && !b.p.valid); }  // leer algo sin firma no la confirma
  { Rig b; b.c.manualConfirm = true; boot(a, b, true); b.run(5 * 60000); CHECK(!b.p.valid); SAME(b.e.confirm(), Error::Ok); CHECK(b.p.valid == 1); }
  { Rig b; b.c.checkEveryMs = 0; boot(a, b, true); b.run(120000); CHECK(b.p.valid == 1); }
  { Rig b; b.c.manifestUrl = ""; boot(a, b, true); b.run(5 * 60000); CHECK(!b.p.valid); }
  { Rig b; bool busy = true; b.s.down = true; b.c.canInstall = [&] { return !busy; }; boot(a, b, true); b.run(12 * 60000); CHECK(!b.p.invalid); busy = false; b.run(2000); CHECK(b.p.invalid); }
  { Rig b; boot(a, b, true); std::string m = slurp("caso_dos_versiones.json"); SAME(b.e.offer(m.data(), m.size(), URL), Error::OnTrial); SAME(b.e.beginWrite(), Error::NotReady); }

  // Se regresa: avisa y reintenta, pero solo 3 veces.
  std::string saved = a.p.saved;
  for (int i = 1; i <= 3; i++) {
    Rig b;
    b.p.saved = saved;
    b.begin();
    b.e.handle();
    CHECK(b.saw(Event::Reverted));
    Error e = b.e.check();
    if (i < 3) { SAME(e, Error::Ok); SAME(b.e.install(), Error::Ok); saved = b.p.saved; }
    else { SAME(e, Error::Blocked); b.run(7 * 3600 * 1000, 60000); CHECK(!b.f.begins); SAME(b.e.forgetFailures(), Error::Ok); SAME(b.e.check(), Error::Ok); }
  }
  // Con dos versiones malas publicadas no puede ir y venir entre ellas.
  {
    std::string st;
    int installs = 0;
    Error e = Error::Ok;
    for (int i = 0; i < 20; i++) {
      Rig b;
      b.p.saved = st;
      std::string m = slurp("caso_dos_versiones.json");
      b.begin();
      e = b.e.offer(m.data(), m.size(), URL);
      if (e != Error::Ok) break;
      b.s.files["https://x.test/ota/prod-hw1-stable-firmware-1.2.0.bin"] = slurp("d/prod-hw1-stable-firmware-1.2.0.bin");
      SAME(b.e.install(), Error::Ok);
      installs++;
      st = b.p.saved;
    }
    SAME(e, Error::Blocked);
    CHECK(installs == 3);
    Rig b;
    b.p.saved = st;
    b.begin();
    std::string m = slurp("caso_arreglo.json");
    SAME(b.e.offer(m.data(), m.size(), URL), Error::Ok);  // una versión mayor sí se acepta
    CHECK(b.e.package().version == "1.3.0");
  }
  { Rig b; b.f.failFinish = true; b.begin(); for (int i = 0; i < 3; i++) { SAME(b.e.check(), Error::Ok); SAME(b.e.install(), Error::Activate); } SAME(b.e.check(), Error::Blocked); CHECK(!b.p.restarts); }
  // Sin regreso automático (ESP8266): al arrancar la nueva solo avisa.
  { Rig b; b.p.saved = a.p.saved; b.p.rollback = false; b.c.identity = "SUREOTA1|prod|hw1|1.1.0|"; b.begin(); b.e.handle(); CHECK(b.saw(Event::Confirmed) && !b.e.onTrial()); }
}

static void testFilesystemAndSchedule() {
  { Rig r; std::string m = slurp("caso_archivos.json"); r.s.files[URL] = m; r.s.files["https://x.test/ota/prod-hw1-stable-filesystem-2.0.0.bin"] = slurp("fs.bin");
    r.c.allowFilesystem = true; r.begin(); SAME(r.e.check(), Error::Ok); CHECK(r.e.package().image == Image::Filesystem); SAME(r.e.install(), Error::Ok);
    CHECK(!r.e.rebootPending()); SAME(r.e.check(), Error::UpToDate); Rig b; b.p.saved = r.p.saved; b.s.files[URL] = m; b.c.allowFilesystem = true; b.begin(); SAME(b.e.check(), Error::UpToDate); }
  { Rig r; r.s.files[URL] = slurp("caso_archivos.json"); r.c.allowFilesystem = true; r.p.failSave = true; r.p.rollback = false; r.begin(); r.e.check(); SAME(r.e.beginWrite(), Error::Storage); CHECK(!r.f.begins); }
  { Rig r; r.c.autoInstall = false; r.begin(); r.run(60000); CHECK(r.saw(Event::Available) && !r.f.begins); SAME(r.e.install(), Error::Ok); }
  { Rig r; r.c.autoReboot = false; r.begin(); r.run(60000); CHECK(r.e.rebootPending() && !r.p.restarts); }
  { Rig r; r.c.checkEveryMs = 0; r.begin(); r.run(24 * 3600 * 1000u, 60000); CHECK(r.events.empty()); }
  { Rig r; r.s.down = true; r.begin(); r.run(24 * 3600 * 1000u, 60000); CHECK(r.events.size() >= 3 && r.events.size() <= 5); }  // cada 6 h
  { int in = 0; std::string h(64, 'a'); for (int i = 0; i < 2000; i++) in += rolloutBucket("equipo" + std::to_string(i), h) < 25; CHECK(in > 420 && in < 580); }
}

static Error feedAll(Engine& e, const std::string& d) {
  Error r = Error::Ok;
  for (size_t i = 0; i < d.size() && r == Error::Ok; i += 700) r = e.write((const uint8_t*)d.data() + i, std::min<size_t>(700, d.size() - i));
  return r;
}

static void unsignedSetup(Rig& r) {
  r.c.keys.clear();
  r.c.allowUnsigned = true;
  r.c.manifestUrl.clear();
}

static void testEvents() {
  auto push = [](Rig& r) { r.begin(); SAME(r.e.offer(good.data(), good.size(), URL), Error::Ok); return r.e.beginWrite(); };
  { Rig r; SAME(push(r), Error::Ok); feedAll(r.e, bin); SAME(r.e.endWrite(), Error::Ok); CHECK(r.attempt(Error::Ok));
    SAME(r.e.endWrite(), Error::NotReady); r.e.abortWrite(); r.e.handle(); CHECK(r.attempt(Error::Ok)); }
  { Rig r; push(r); SAME(feedAll(r.e, bin + "x"), Error::SizeMismatch); r.e.endWrite(); r.e.abortWrite(); CHECK(r.attempt(Error::SizeMismatch)); }
  { Rig r; push(r); SAME(r.e.endWrite(), Error::SizeMismatch); CHECK(r.attempt(Error::SizeMismatch)); }
  { Rig r; push(r); std::string x = bin; x[0] ^= 1; feedAll(r.e, x); SAME(r.e.endWrite(), Error::HashMismatch); CHECK(r.attempt(Error::HashMismatch)); }
  { Rig r; r.f.failWrite = true; push(r); SAME(feedAll(r.e, bin), Error::Flash); CHECK(r.attempt(Error::Flash)); }
  { Rig r; r.f.failBegin = true; SAME(push(r), Error::Flash); CHECK(r.attempt(Error::Flash) && !r.e.writing()); }
  { Rig r; r.f.failFinish = true; push(r); feedAll(r.e, bin); SAME(r.e.endWrite(), Error::Activate); CHECK(r.attempt(Error::Activate)); }
  { Rig r; r.p.failSave = true; push(r); feedAll(r.e, bin); SAME(r.e.endWrite(), Error::Storage); CHECK(r.attempt(Error::Storage)); }
  { Rig r; push(r); feedAll(r.e, bin.substr(0, 50)); r.e.abortWrite(); r.e.abortWrite(); CHECK(r.attempt(Error::Cancelled)); }
  { Rig r; r.begin(); r.e.abortWrite(); CHECK(r.silent()); }
  // install() llamado por el usuario
  { Rig r; r.begin(); r.e.check(); SAME(r.e.install(), Error::Ok); CHECK(r.attempt(Error::Ok)); }
  { Rig r; std::string x = bin; x[9000] ^= 1; r.s.files[binUrl] = x; r.begin(); r.e.check(); SAME(r.e.install(), Error::HashMismatch); CHECK(r.attempt(Error::HashMismatch)); }
  { Rig r; r.s.files.erase(binUrl); r.begin(); r.e.check(); SAME(r.e.install(), Error::Http); CHECK(r.silent()); }
  // Instalación automática: no se duplica, y lo que falla antes de Installing también se avisa.
  { Rig r; r.begin(); r.run(30000); CHECK(r.attempt(Error::Ok)); }
  { Rig r; std::string x = bin; x[9000] ^= 1; r.s.files[binUrl] = x; r.begin(); r.run(30000); CHECK(r.attempt(Error::HashMismatch)); }
  { Rig r; r.s.files.erase(binUrl); r.begin(); r.run(30000); CHECK(!r.saw(Event::Installing) && r.count(Event::Failed) == 1 && r.errors.back() == Error::Http); }
  // abortWrite() desde un aviso en plena descarga: no se vuelve a empezar, haya o no un corte después.
  for (int cut : {0, 1}) {
    Rig r;
    if (cut) r.s.cuts = {5000};
    r.c.onProgress = [&](uint32_t d, uint32_t) { if (d > 3000) r.e.abortWrite(); };
    r.begin();
    r.e.check();
    SAME(r.e.install(), Error::Cancelled);
    CHECK(r.attempt(Error::Cancelled) && r.f.begins == 1 && !r.f.activated);
  }
  { Rig r; r.c.onProgress = [&](uint32_t d, uint32_t total) { if (d == total) r.e.abortWrite(); }; r.begin(); r.e.check();
    SAME(r.e.install(), Error::Cancelled); CHECK(r.attempt(Error::Cancelled) && !r.f.activated); }
}

static void testFilesystemUpload() {
  const std::string fs(5000, 'f');
  auto open = [](Rig& r) { unsignedSetup(r); r.c.allowFilesystem = true; r.p.saved = "|0|0||2.0.0"; SAME(r.begin(), Error::Ok); };
  { Rig r; unsignedSetup(r); r.begin(); SAME(r.e.beginUpload(100, Image::Filesystem), Error::BadConfig); CHECK(!r.f.begins && r.silent()); }
  { Rig r; r.c.allowFilesystem = true; r.begin(); SAME(r.e.beginUpload(100, Image::Filesystem), Error::BadConfig); CHECK(!r.f.begins); }
  { Rig r; open(r); SAME(r.e.beginUpload((uint32_t)fs.size(), Image::Filesystem), Error::Ok); SAME(feedAll(r.e, fs), Error::Ok); SAME(r.e.endWrite(), Error::Ok);
    CHECK(r.f.image == Image::Filesystem && r.f.data == fs && r.f.activated == 1 && !r.e.rebootPending() && r.p.saved == "|0|0||" && r.attempt(Error::Ok)); }
  // Cortada: los archivos ya se borraron, así que no queda anotada la versión anterior.
  { Rig r; open(r); r.e.beginUpload(100, Image::Filesystem); r.e.abortWrite(); CHECK(r.p.saved == "|0|0||" && r.attempt(Error::Cancelled)); }
  { Rig r; open(r); r.p.failSave = true; SAME(r.e.beginUpload(100, Image::Filesystem), Error::Storage); CHECK(!r.f.begins && r.p.saved == "|0|0||2.0.0" && r.silent()); }
  { Rig r; open(r); SAME(r.e.beginUpload((1 << 20) + 1, Image::Filesystem), Error::NoSpace); CHECK(!r.f.begins); }
}

static void testInstallFrom() {
  const std::string url = "http://otro.test/x.bin";
  auto open = [&](Rig& r) { unsignedSetup(r); r.s.files[url] = bin; SAME(r.begin(), Error::Ok); };
  { Rig r; r.s.files[url] = bin; r.c.allowFilesystem = true; r.begin(); SAME(r.e.installFrom(url), Error::BadConfig); SAME(r.e.queueInstall(url), Error::BadConfig);
    CHECK(!r.f.begins && r.s.asked.empty() && r.e.jobState() == JobState::Idle); }
  { Rig r; open(r); for (const char* bad : {"", "x.bin", "ftp://a/x.bin", "http://a b/x.bin", "http://a/x\r\n.bin"}) { SAME(r.e.installFrom(bad), Error::BadConfig); SAME(r.e.queueInstall(bad), Error::BadConfig); }
    CHECK(r.s.asked.empty()); }
  { Rig r; open(r); SAME(r.e.installFrom(url), Error::Ok);
    CHECK(r.f.data == bin && r.f.activated == 1 && r.e.rebootPending() && r.e.failedVersion() == "1.1.0" && r.attempt(Error::Ok) && !r.e.hasPackage());
    SAME(r.e.installFrom(url), Error::RebootPending); }
  { Rig r; open(r); r.s.cuts = {5000, 7000}; SAME(r.e.installFrom(url), Error::Ok); CHECK(r.f.data == bin && r.f.begins == 1 && r.attempt(Error::Ok));
    CHECK((r.s.asked == std::vector<uint32_t>{0, 5000, 12000})); }
  { Rig r; open(r); r.s.cuts = {5000}; r.s.ranges = false; SAME(r.e.installFrom(url), Error::Ok); CHECK(r.f.data == bin && r.f.begins == 1); }
  { Rig r; open(r); r.s.sayTotal = false; SAME(r.e.installFrom(url), Error::SizeMismatch); CHECK(!r.f.begins && r.silent()); }
  // El archivo cambia, o el servidor deja de decir el tamaño, entre un intento y otro.
  for (bool changed : {true, false}) {
    Rig r;
    r.c.onProgress = [&](uint32_t, uint32_t) { if (changed) r.s.files[url] = bin + "x"; else r.s.sayTotal = false; };
    r.s.cuts = {5000};
    open(r);
    SAME(r.e.installFrom(url), Error::SizeMismatch);
    CHECK(r.attempt(Error::SizeMismatch) && !r.f.activated && r.f.aborted && !r.e.writing());
  }
  for (const char* other : {"SUREOTA1|otro|hw1|2.0.0|", "SUREOTA1|prod|hw2|2.0.0|", "sin identidad"}) {
    Rig r; open(r); r.s.files[url] = other + std::string(3000, 'x'); SAME(r.e.installFrom(url), Error::NoMatch);
    CHECK(r.attempt(Error::NoMatch) && !r.f.activated && !r.e.rebootPending()); SAME(r.e.install(), Error::NotReady); }
  { Rig r; open(r); r.f.cap = 100; SAME(r.e.installFrom(url), Error::NoSpace); CHECK(!r.f.begins && r.silent()); }
  { Rig r; open(r); r.s.files.erase(url); SAME(r.e.installFrom(url), Error::Http); CHECK(r.e.httpStatus() == 404 && !r.f.begins && r.silent()); }
  { Rig r; open(r); SAME(r.e.installFrom(url, Image::Filesystem), Error::BadConfig); }
  { Rig r; r.c.allowFilesystem = true; open(r); r.s.files[url] = std::string(4000, 'f'); SAME(r.e.installFrom(url, Image::Filesystem), Error::Ok);
    CHECK(r.f.image == Image::Filesystem && r.f.activated == 1 && !r.e.rebootPending() && r.attempt(Error::Ok)); }
}

static void testQueue() {
  const std::string url = "http://otro.test/x.bin";
  auto open = [&](Rig& r) { unsignedSetup(r); r.s.files[url] = bin; SAME(r.begin(), Error::Ok); };
  {
    Rig r; open(r);
    SAME(r.e.queueInstall(url), Error::Ok);
    CHECK(r.e.jobState() == JobState::Queued && r.s.asked.empty() && !r.f.begins && r.silent() && !r.e.total());
    SAME(r.e.queueInstall(url), Error::Busy);
    SAME(r.e.beginUpload(100), Error::Busy);
    r.e.handle();
    CHECK(r.e.jobState() == JobState::Done && r.e.jobError() == Error::Ok && r.attempt(Error::Ok));
    CHECK(r.e.written() == bin.size() && r.e.total() == bin.size());
    r.run(4000);
    CHECK(!r.p.restarts);  // deja tiempo para preguntar cómo quedó
    r.run(2000);
    CHECK(r.p.restarts && r.attempt(Error::Ok));
    SAME(r.e.queueInstall(url), Error::RebootPending);
  }
  { Rig r; open(r); r.s.files.erase(url); SAME(r.e.queueInstall(url), Error::Ok); r.run(5000);
    CHECK(r.e.jobState() == JobState::Failed && r.e.jobError() == Error::Http && !r.saw(Event::Installing) && r.count(Event::Failed) == 1); }
  { Rig r; open(r); r.s.files[url] = std::string(3000, 'x'); r.e.queueInstall(url); r.run(5000);
    CHECK(r.e.jobState() == JobState::Failed && r.e.jobError() == Error::NoMatch && r.attempt(Error::NoMatch));
    SAME(r.e.queueInstall(url), Error::Ok); }  // tras fallar se puede pedir otra
  // El avance del intento anterior no se muestra como del nuevo.
  { Rig r; open(r); r.s.files[url] = std::string(3000, 'x'); r.e.queueInstall(url); r.run(5000); CHECK(r.e.written() == 3000);
    r.e.queueInstall(url); CHECK(portalStatus(r.e) == "{\"state\":\"queued\",\"error\":\"ok\",\"written\":0,\"total\":0}"); }
  { Rig r; open(r); SAME(r.e.beginUpload(100), Error::Ok); SAME(r.e.queueInstall(url), Error::Busy); r.e.abortWrite(); SAME(r.e.queueInstall(url), Error::Ok); }
  { Rig r; r.p.pending = true; open(r); SAME(r.e.queueInstall(url), Error::OnTrial); CHECK(r.e.jobState() == JobState::Idle); }
  // Mientras canInstall diga que no, espera.
  { Rig r; bool busy = true; r.c.canInstall = [&] { return !busy; }; open(r); SAME(r.e.queueInstall(url), Error::Ok); r.run(60000);
    CHECK(r.e.jobState() == JobState::Queued && r.silent() && r.s.asked.empty()); busy = false; r.e.handle(); CHECK(r.e.jobState() == JobState::Done); }
  { Rig r; bool seen = false; r.c.onProgress = [&](uint32_t d, uint32_t) { seen = r.e.jobState() == JobState::Installing && r.e.queueInstall(url) == Error::Busy && d == r.e.written(); };
    open(r); r.e.queueInstall(url); r.e.handle(); CHECK(seen && r.e.jobState() == JobState::Done); }
  { Rig r; open(r); r.e.queueInstall(url); SAME(r.begin(), Error::Ok); r.run(5000); CHECK(r.e.jobState() == JobState::Idle && r.s.asked.empty()); }
}

// Los JSON que pide la página.
static void testPortal() {
  Rig r;
  unsignedSetup(r);
  r.begin();
  PortalOptions o;
  o.title = "a\"b\\c</script>\n";
  std::string j = portalInfo(r.e, o);
  CHECK(j.find("\"title\":\"a\\\"b\\\\c</script>\\n\"") != std::string::npos);
  CHECK(j.find("\"url\":false") != std::string::npos && j.find("\"filesystem\":false") != std::string::npos);
  o.urlMode = o.filesystem = true;
  j = portalInfo(r.e, o);
  CHECK(j.find("\"url\":true") != std::string::npos && j.find("\"filesystem\":false") != std::string::npos);  // falta allowFilesystem
  CHECK(portalStatus(r.e) == "{\"state\":\"idle\",\"error\":\"ok\",\"written\":0,\"total\":0}");
  Image image;
  CHECK(portalTarget("", image) && image == Image::Firmware && portalTarget("filesystem", image) && image == Image::Filesystem && !portalTarget("fs", image));
}

struct FakeLink : Link {
  FakePlatform& p;
  std::string stored;
  bool failLoad = false;
  int answer = 200;
  std::vector<std::string> bodies, secrets;
  std::string url, code;
  explicit FakeLink(FakePlatform& p) : p(p) {}
  uint32_t millis() override { return p.now; }
  uint32_t random() override { return 0xabcd1234u; }
  bool loadSecret(std::string& s) override { s = stored; return !failLoad; }
  bool saveSecret(const std::string& s) override { stored = s; return true; }
  int post(const std::string& u, const std::string& b, const std::string& s, const std::string& c) override { url = u; code = c; bodies.push_back(b); secrets.push_back(s); return answer; }
};

static bool has(const std::string& s, const char* x) { return s.find(x) != std::string::npos; }

static void testReporter() {
  auto cfg = [] { ReportConfig c; c.url = "https://panel.test"; c.code = "abc"; return c; };
  auto run = [](Rig& r, Reporter& rep, uint32_t ms) { for (uint32_t t = 0; t < ms; t += 1000) { r.p.now += 1000; r.e.handle(); rep.handle(); } };
  { Rig r; FakeLink l(r.p); Reporter rep(r.e, l); SAME(rep.begin(cfg()), Error::BadConfig); r.begin(); ReportConfig c = cfg(); c.url = "panel"; SAME(rep.begin(c), Error::BadConfig); c = cfg(); c.code = ""; SAME(rep.begin(c), Error::BadConfig); l.failLoad = true; SAME(rep.begin(cfg()), Error::Storage); }
  // Instala: avisa antes de reiniciar, y onEvent del usuario sigue funcionando.
  { Rig r; FakeLink l(r.p); Reporter rep(r.e, l); r.c.firstCheckMs = 60000; r.begin(); SAME(rep.begin(cfg()), Error::Ok); run(r, rep, 30000);
    CHECK(l.bodies.size() == 1 && l.url == "https://panel.test/api/avisos" && l.code == "abc" && l.secrets[0].size() == 64 && l.stored == l.secrets[0]);
    CHECK(has(l.bodies[0], "\"version\":\"1.0.0\"") && has(l.bodies[0], "\"events\":[]"));
    for (int i = 0; i < 60 && !r.p.restarts; i++) { r.p.now += 1000; r.e.handle(); if (!r.p.restarts) rep.handle(); }
    CHECK(r.p.restarts && r.saw(Event::Installed) && has(l.bodies.back(), "\"event\":\"installed\"") && has(l.bodies.back(), "1.1.0"));
    Reporter again(r.e, l); again.begin(cfg()); CHECK(l.stored == l.secrets[0]); }
  // Regresó y el panel no contesta: el aviso no se pierde y las actualizaciones siguen.
  { Rig a; a.begin(); a.e.check(); a.e.install(); Rig r; r.p.saved = a.p.saved; r.c.autoInstall = false; r.c.checkEveryMs = 0; FakeLink l(r.p); l.answer = 0; Reporter rep(r.e, l); r.begin(); rep.begin(cfg()); run(r, rep, 600000);
    size_t tries = l.bodies.size(); CHECK(tries >= 3 && tries <= 8); SAME(r.e.check(), Error::Ok); l.answer = 200; run(r, rep, 400000);
    CHECK(has(l.bodies.back(), "\"event\":\"reverted\"") && has(l.bodies.back(), "\"version\":\"1.1.0\"")); size_t n = l.bodies.size(); run(r, rep, 400000); CHECK(l.bodies.size() > n && !has(l.bodies.back(), "reverted")); }
  // Un panel caído no evita que la versión nueva se confirme.
  { Rig a; a.begin(); a.e.check(); a.e.install(); Rig r; r.p.saved = a.p.saved; r.p.pending = true; r.c.identity = "SUREOTA1|prod|hw1|1.1.0|"; FakeLink l(r.p); l.answer = 0; Reporter rep(r.e, l); r.begin(); rep.begin(cfg()); run(r, rep, 120000); CHECK(r.p.valid == 1); }
  // El mismo error repetido no llena la cola.
  { Rig r; r.s.down = true; r.c.checkEveryMs = 60000; FakeLink l(r.p); l.answer = 500; Reporter rep(r.e, l); r.begin(); rep.begin(cfg()); run(r, rep, 3600000); const std::string& b = l.bodies.back(); CHECK(has(b, "\"error\":\"connection\"") && b.find("connection") == b.rfind("connection")); }
}

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  dir = argv[1];
  k1 = slurp("uno.pub.pem"); k2 = slurp("dos.pub.pem"); k3 = slurp("tres.pub.pem");
  good = slurp("caso_bueno.json"); bin = slurp("nuevo.bin");
  binUrl = "https://x.test/ota/prod-hw1-stable-firmware-1.1.0.bin";
  testUtil(); testConfig(); testUnsigned(); testUpload(); testRecovery(); testDeadline(); testCases(); testDownload(); testPush(); testTrial(); testFilesystemAndSchedule(); testEvents(); testFilesystemUpload(); testInstallFrom(); testQueue(); testPortal(); testReporter();
  printf("%d comprobaciones, %d fallas\n", checks, fails);
  return fails ? 1 : 0;
}
