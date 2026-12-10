# v3 Adım 2 — Doğrulama, kayıt, şablonlar, yalıtım, eklenti

> Durum: 2. adım KODLANDI (2a–2e, farklar §12–§16) (Carbon: READY-WITH-FIXES, 14 bulgu işlendi — §11). Rehber: `module-guide.md`;
> 1. adım: `step1-engine-core.md` (kodu `v3/`).
> Kanıt: `evidence/neon-step2-supervisor.md` (Neon), `evidence/hydrogen-step2-validation-registry.md`,
> `evidence/hydrogen-step2-templates-gstgpsconf.md` (Hydrogen), `evidence/carbon-step2-review.md` (Carbon).

## 0. Sınır ve kabul testleri

1. adımda olduğu gibi her CLI v2'nin sözleşmesini aynen korur ve **v2'nin kendi testi değişmeden v3'e karşı geçer**:

| Alt adım | Ortaya çıkan | Kabul testi (v2, değişmeden) |
|---|---|---|
| 2a Doğrulama | `gps-update` | `tests/cli/cli_update_test.py` |
| 2b Kayıt sorguları | `gps-inspect` | `tests/cli/cli_inspect_test.py` |
| 2c Şablonlar | şablonlu `.conf`'u çalıştıran `gps-run`/`gps-update` | v2'de testsizdi → yeni `cli_template_test.py` |
| 2d Yalıtım | `engine.supervisor` + `gps-engine-worker` | motor sözleşme testi iki motorda da geçer + yalıtım testleri |
| 2e Eklenti | `libgstgpsconf.so` | `tests/plugin/plugin_test.py` |

Her alt adım tek başına kullanılabilir bir alt kümedir (Parnas 1979) ve **yalnız kendinden öncekilerle derlenir**:
hiçbir alt adım sonrakinin bir modülünü, tipini ya da yöntemini anmaz.

**Ad kararı:** rehberdeki `gps-validate` yerine v2 adı `gps-update` korunur: GUI, betikler ve v2 testi bu adı çağırır.

## 1. Arayüz: `Engine` iki yüze ayrılır (ISP), yüzler sırayla gelir

Kullanıcılar ikiye ayrılıyor: kataloğu soran (`doc.library`, kapılar, Forge) ve pipeline çalıştıran (`doc.session`, MCP).

```cpp
// 2a: engine.api -> model.plan, model.caps
struct ValidateOptions { long timeoutMs = 0; LogFn log; };   // 0: engine.policy's default; log: "PLAYING", "temporary end ..." (stderr in gps-update)
class CancelToken { public: void cancel(); bool cancelled() const; };     // atomic, shared by caller and engine
class Runner {
public:
    virtual ~Runner() = default;
    virtual Report    validate(const model::Plan&, const ValidateOptions&, const CancelToken&) = 0;
    virtual RunHandle run(const model::Plan&, const model::ParamValues&, const RunOptions&, std::shared_ptr<RunObserver>) = 0;
};
class Engine : public Runner {};                       // 2a

// 2b: + model.catalog
class Catalog {
public:
    virtual ~Catalog() = default;
    virtual EngineInfo  version() = 0;                 // GStreamer version, plugin, element and nvidia counts
    virtual FactoryList factories() = 0;
    virtual std::variant<FactoryInfo, std::string> factory(const std::string& name) = 0;          // string: why not
    virtual std::variant<std::vector<std::string>, std::string> compatible(const std::string& caps) = 0;
    virtual CapsResult  caps(const std::string& text) = 0;                                       // parse + normalize + structures
    virtual std::variant<FactoryList, std::string> pluginFile(const std::string& path) = 0;      // isolated registry
};
class Engine : public Catalog, public Runner {};       // 2b onward; both engines implement both
```

- `compatible` metin caps alır (v2 gibi); `CapsChoice` (C41) düzenleme biçimidir, motorun girdisi değildir.
- `refresh()` 4. adıma (Forge ilk eklentiyi kurduğunda) kalır; tasarımı §10'da.
- `import` 3. adımda `Runner`'a eklenir.

## 2. Yeni ve büyüyen modüller

Kullanımlar **doğrudan** yazılır (`check_uses.py` geçişli kullanımı saymaz).

| Modül | Sır | Kullanır (DEPS) | Alt adım |
|---|---|---|---|
| `model.caps` (yeni) | C41 caps yapısının soyut değer gösterimi: `CapsStructure{media, features, fields[{name, type, values}]}`, `CapsChoice`. GType adı ve caps sözdizimi **yok**; `type` opak metin | — | 2a |
| `model.catalog` (yeni, **C46**) | fabrika bilgisinin değer gösterimi: `FactoryEntry`, `FactoryInfo`, `PadTemplateInfo`, `PropertyInfo` | model.caps | 2b |
| `json` | + okuyucu (`parse`) — işçi protokolü için | — | 2d |
| `gst.value` | + `structures(GstCaps*)`, GStreamer'sız `parseCaps(text) → CapsResult`-çekirdeği, `CapsChoice ↔ caps metni` (`capsToText`, `capsFromText`, `setCapsField`), `describe(GParamSpec*) → PropertyInfo` (2b), `cloneSpec` (2e) | gst.base, model.caps, + model.catalog (2b) | 2a–2e |
| `gst.pipeline` | + `FreePadMode::TemporaryEnd`, `GhostFreeSrc` (2e), `readiness()`, `pads() → vector<gst::PadState>`, `BinHost` (2e) | gst.base, gst.value, model.plan, model.padkey, model.caps | 2a, 2e |
| `nvidia.badge` (yeni, L0, saf) | C12'nin yalnız rozet kuralı: "eklenti ya da fabrika `nv`/`deepstream` ile başlar" | — | 2b |
| `gst.registry` (yeni) | C4 kayıt sorgusu: liste, rol, pad şablonları, özellikler, uyumluluk, eklenti dosyası yükleme, sürüm | gst.base, gst.value, model.caps, model.catalog, nvidia.badge | 2b |
| `engine.api` | `Runner`, `Report`, `PadReport`, `ValidateOptions`, `CancelToken` (2a); `Catalog`, `EngineInfo`, `CapsResult` (2b) | model.plan, model.caps, + model.catalog (2b) | 2a–2b |
| `engine.policy` | + doğrulama sayıları, saf yerleşme kararı, `complete`, kuyruksuz çoklu çıkış kuralı | engine.api, model.plan | 2a |
| `engine.local` | + `validate` (C45 döngüsü), `PadState → PadReport` eşlemesi; `Catalog` → `gst.registry`, `caps` → `gst.value::parseCaps` | + gst.value, + gst.registry (2b) | 2a–2b |
| `wire` | + `Report`, `FactoryList`, `FactoryInfo`, `EngineInfo`, `CapsResult`, `CompatibleFactories`, `Plan` (yaz + oku), işçi çerçeveleri | json, engine.api, model.plan, model.padkey, model.caps, + model.catalog (2b) | 2a–2d |
| `os.files` (yeni) | C9 dosya okuma, atomik yazma, geçici klasör, **`safeName`** (`[A-Za-z0-9_.-]` dışı `_`) | — | 2c |
| `doc.templates` (yeni) | C22 referansı yerleştirme (yerel adlar, sınır bağlantıları), özellik ve caps-alanı parametreleri, arama sırası | model.graph, model.padkey, model.caps, doc.conffile, os.files, gst.value | 2c |
| `doc.planning` | + referansları açar (özyinelemeli), `TemplateSource` geri çağırımıyla | + doc.conffile, doc.templates | 2c |
| `engine.supervisor` (yeni) | C6 işçi süreç ömürleri, yalıtılmış kayıt ortamı, çerçeveleme, öldürme kademesi | engine.api, engine.policy, wire, os.files | 2d |

**Kapılar** (`gps_program` / `gps_plugin`, DEPS'leri `check_uses.py` denetler):

| Kapı | DEPS |
|---|---|
| `gps-update` (2a) | doc.conffile, doc.planning, engine.api, engine.local, engine.policy, gst.base, wire |
| `gps-inspect` (2b) | engine.api, engine.local, gst.base, wire |
| `gps-engine-worker` (2d) | engine.api, engine.local, gst.base, json, wire |
| `gstgpsconf` (2e, eklenti) | doc.conffile, doc.planning, gst.pipeline, os.files |
| `gps-run` (1. adım + 2c) | 1. adımdakiler; `GPS_TEMPLATE_PATH`'i okuyup `doc.planning`'e verir |

**Beklenen seviyeler** (`check_uses.py --levels` doğrular; `model.catalog`'u kullanan `gst.value` L2'ye çıkar):

```text
L0  gst.base · json · model.padkey · model.caps · nvidia.badge · os.files
L1  model.plan · model.graph · model.catalog
L2  gst.value · engine.api · doc.conffile
L3  gst.pipeline · gst.registry · engine.policy · wire · doc.templates
L4  engine.local · engine.supervisor · doc.planning
L5  kapılar
```

## 3. 2a — Doğrulama

### 3.1 `gst.pipeline` eklentileri (C3)

- `Options::freePads`: `None` (1. adım) · `TemporaryEnd` · `GhostFreeSrc` (2e). `TemporaryEnd`, **boş src pad'e ve
  bağlantısı reddedilen src pad'e** (`Link::Refused`, v2 `builder.cpp`) `queue ! typefind ! fakesink` alt-bini takar.
  Geçici uçta eksik fabrika → sızıntısız geri alma ve `BuildError`.
- Bus olaylarına `AsyncDone` (yalnız pipeline'ın kendisinden) ve `UnknownData` (geçici ucun `typefind` hatası; ölümcül
  değil) eklenir.
- `start()`: önce `PAUSED`; `NO_PREROLL` ise canlı; sonra `PLAYING`. `isLive()`.
- `readiness()` → `{endsHaveCaps, allLinkedPadsHaveCaps, allPlannedLinksConnected}` (v2 `builder.cpp:367-457`).
- `pads()` → `vector<gst::PadState{element, pad, direction, caps (CapsStructure), allowed, linked}>`: `NULL`'dan **önce**
  okunur; boş pad'in caps'i ucunun `fakesink`'inden. `gst.pipeline` motor arayüzünü (`engine.api`) **kullanmaz**;
  `PadState → PadReport` eşlemesini `engine.local` yapar.
- Günlük satırları (`"PLAYING"`, `"temporary end on a.src"`) `LogFn` ile, v2 metinleriyle.

### 3.2 `engine.policy` (C18) — saf yerleşme kararı

```cpp
constexpr long kDefaultValidateTimeoutMs = 10'000;  // v2 session.h:16
constexpr long kUnknownGraceMs = 500, kLiveCapsGraceMs = 400, kLiveIdleGraceMs = 1500;  // v2 session.cpp:9,75-76
struct Settling { double elapsedMs; bool live; std::optional<double> unknownSinceMs;
                  bool endsHaveCaps, allLinkedPadsHaveCaps, allPlannedLinksConnected, refused, missing, fanout; };
enum class Settled { No, UnknownDataGrace, LiveCaps, LiveIdle };
Settled settled(const Settling&);                  // v2 session.cpp:101-115, testable without GStreamer
bool unqueuedMultiSinkFanout(const model::Plan&);  // v2 builder.cpp:459-487 (core plumbing name: queue)
bool complete(const Report&);                      // v2 runtime.cpp:3-9
```

### 3.3 `engine.local::validate` (C45)

v2 `session.cpp:47-184` döngüsü: oluştur (`TemporaryEnd`) → `start()` → yokla (`kBusPollMs`): zaman aşımı → `timeout`;
iptal → `error` ve v2'nin **tam** metni `"stopped before the pipeline settled, because the tool was asked to stop"`;
işleyici hatası → `error`; eksik pad → `pad-missing`; `policy::settled` ≠ `No` → tamam; `AsyncDone`/`Eos` → tamam;
`UnknownData` → zamanı not et; `Error` → `error` + eleman. Bitişte `checkMissing`, `pads()`, sonra `NULL`.
Mesaj ekleri v2 gibi (`"; refused link: …"`). `diagnostics` burada üretilir (hata elemanı + eksik + reddedilen).

### 3.4 `Report` ve `gps-update`

`Report` = v2 `UpdateResult`: `status` (`ok|error|timeout|pad-missing` — başka değer yok), `message`, `errorElement`,
`ms`, `pads`, `missing`, `refused`, `diagnostics`, `complete`. JSON alanları ve adları v2 ile aynı (`wire`).
`gps-update <plan.conf> [--timeout-ms N]`: sonuç her durumda stdout'ta, çıkış `0`; kullanım ve GStreamer başlatılamaz →
`2`; günlük stderr'e; `SIGINT`/`SIGTERM` → `CancelToken::cancel()`.

### 3.5 Derleme (2a'da)

- Tüm programlar tek klasöre: `CMAKE_RUNTIME_OUTPUT_DIRECTORY = build-v3/bin` (`cli_update_test.py:123` `gps-update`
  ve `gps-run`'ı aynı klasörden çağırır). 1. adımın `cli_run` testi bu klasörü alır.
- `CMAKE_POSITION_INDEPENDENT_CODE ON` (2e'nin paylaşılan kütüphanesi statik modülleri bağlayabilsin diye şimdiden).

## 4. 2b — Kayıt sorguları

- `model.catalog`, `gst.registry`, `Catalog` ve `nvidia.badge` **birlikte** bu alt adımda gelir.
- `gst.registry` (C4): v2 `inspector.cpp`'nin tamamı. Rol tek yerde: `isSource = !hasSink`, `isSink = hasSink && !hasSrc`.
  `FactoryEntry::nvidia` `nvidia.badge`'den; başka hiçbir yerde önek kuralı yok.
- `gst.value`: `describe` (tür, aralık, varsayılan, enum/flag değerleri, bayraklar) ve `structures` (v2 `nativeinfo.cpp`).
- `gps-inspect version | list | element <f> | plugin-file <so> | compatible [--caps <c>] | caps <c>`: v2 çıkış kodları
  (`0` her yanıt, `1` `version` başlatılamazsa, `2` kullanım). `plugin-file` CLI'da süreç içinde çalışır; GUI'de
  yalıtımı 2d'nin `pluginFile` işçisi sağlar.

## 5. 2c — Şablonlar (yalnız çalıştırmak için gereken kısım)

- Referans: üyesi ve çocuğu olmayan, `parent`'sız `[template:<id>]`. `doc.planning` onu `TemplateSource`
  (`(name) → conf metni | neden`) ile yükler, `doc.conffile` ile okur, `doc.templates::place` ile yerleştirir:
  `prop.<param>` değerleri, sınır bağlantıları ve `expose`'lar `<id>` / `<üye>.<pad>` biçiminden gerçek elemana
  çevrilir (pad anahtarları yalnız `model.padkey` ile). Şablon dosyası yine referans içerebilir (özyineleme; döngü → hata).
- Parametreler: özellik (`eleman.özellik`) ve caps alanı (`eleman.caps.<alan>`, `<srcpad>.caps.<alan>`); boş değer siler.
  Caps metnini okuyan ve yazan `gst.value`'dır (`setCapsField`); GType adları ve `(int)`/`\ ` kaçışları orada kalır.
- Arama sırası (C22): `<conf klasörü>/templates/`, sonra kütüphane klasörleri sırayla; dosya adı `os.files::safeName` +
  `.conf`. **Ortam değişkeni (`GPS_TEMPLATE_PATH`) yalnız kapıda okunur** ve liste olarak verilir.
- Parmak izi, `modified`, `sync`, referans biçiminde **yazma** 6. adıma (düzenleme) kalır.
- Hata metinleri v2 ile aynı (`evidence/hydrogen-step2-templates-gstgpsconf.md` A).

## 6. 2d — Yalıtım (`engine.supervisor`, C6)

Neon'un tanımı (`evidence/neon-step2-supervisor.md`) şu kararlarla benimsenir. **İmzalar Neon'unkiler değil, §1'dekiler**
(`compatible(string)`, `validate(plan, ValidateOptions, CancelToken)`, `variant<…, string>` dönüşleri, `version`, `caps`).

- **Protokol:** işçi başına stdin/stdout/stderr; her yön tek satır JSON (`wire`); istek kimliği; işlemler `version`,
  `factories`, `factory`, `compatible`, `caps`, `pluginFile`, `validate` (+ `timeoutMs`), `run`, `stop`, `cancel`,
  `shutdown`. Yanıt: `log` olayları (`ValidateOptions::log` / `RunObserver::log`'a iletilir), sonra tam bir `result` ya
  da `error`. İşçide stdout yönlendirmesi `gps-run` ile aynı desen.
- **Süreç ömürleri — rehber §7'ye dördüncü satır:** `pluginFile` → her seferinde yeni `exec`, boş geçici kayıt
  (`GST_REGISTRY_1_0=<geçici>/registry.bin`, `LD_BIND_NOW=1`, `GST_PLUGIN_PATH*` boş). `validate` → tek işçi; temiz
  bitişte yeniden kullanılır, iptal/zaman aşımı/çöküş/yeni istek gelince `SIGTERM` → `SIGKILL`. Kayıt sorguları →
  uzun ömürlü tek işçi. `run` → **her `RunHandle` için ayrı işçi** (bir çalıştırma diğerini çökertemez).
- **Sayılar:** pipeline davranışı (`kEosWaitMs`, `kStopForceKillMs`, doğrulama süreleri) `engine.policy`'de;
  süreç mekaniği (`kKillAfterTermMs = 2000`, `kWatchdogGraceMs = 2000`, `kQueryTimeoutMs = 30000`) C6'da.
- **Çöküş, takılma, iptal → yeni durum yok.** `Report::status` ve `RunResult::End` §3.4/1. adımdaki değerlerde kalır;
  ayırt edici olan mesajdır:
  - çöküş: `error`, `"the engine worker crashed (signal N)"`; önceki günlük satırları teslim edilir;
  - takılma (gözcü süresi doldu): `error`, `"the engine worker stopped answering and was ended"`;
  - iptal: `error`, v2'nin tam iptal metni (§3.3).
  Sorgu işçisi çökerse bir sonraki çağrıda yeniden başlar; hiçbir çağrı takılmaz, zombi kalmaz.
- `prctl(PR_SET_PDEATHSIG, SIGTERM)` + stdin EOF'ta kapanma: GUI öldürülürse işçiler kamerayı tutmaz.
- Tek `poll()` döngüsü stdin yazma / stdout / stderr okumayı birlikte sürer (büyük yanıtlarda kilitlenme yok).
- **Sözleşme testi:** `engine/local/tests/local_test.cpp` motor-bağımsız bir sözleşmeye (`engine_contract.h`) çevrilir;
  `LocalEngine` ve `SupervisorEngine` aynı testten geçer. Ek: takılan eleman öldürülür (`SIGTERM`'i yok sayan sahte
  işçi), işçi çöküşü (sahte `SIGSEGV`), eklenti dosyası yalıtımı, iptal gecikmesi < 500 ms, eski doğrulamanın yenisiyle
  değiştirilmesi, stdout'a yazan eklentinin çerçeveyi bozmaması.

## 7. 2e — `gstgpsconf`

Kapı ince kalır: ortamı okur, `.conf`'ları bulur, her biri için `BinHost`'a bir eleman tanımı verir. **GObject ve
GStreamer ile ilgili her şey `gst.pipeline::BinHost`'tadır** (kapı `<gst/...>` içermez; `check_uses.py` denetler).

- Kapı: `GPS_PIPELINE_PATH`'teki her `.conf` → `doc.conffile` + `doc.planning` (şablonlar dahil, kütüphane yolu
  `GPS_TEMPLATE_PATH`'ten) → `BinHost::define(plugin, name, longname = Header::name, Plan)`. Okunamayan `.conf` atlanır.
- `BinHost` (C3, `bin_host.h`; yalnız bu kapı ve testleri içindir — 1. adım karar 3):
  - `GstBin` alt sınıfını kaydeder: `GST_RANK_NONE`, sınıf `Generic/Bin`, uzun ad `Header::name` (`"demo: t"`);
  - `gst_plugin_add_dependency_simple(plugin, "GPS_PIPELINE_PATH", …, ".conf")`: dosya eklenip silinince önbellekli
    kayıt yeniden taranır;
  - çocukları ve ghost pad'leri **`instance_init`'te** (`NULL` durumunda) kurar (`GhostFreeSrc`: boş src pad'ler
    `<eleman>_<pad>`), böylece `gst-inspect-1.0` pad'leri görür; kurulum hatası `NULL→READY`'de bildirilir;
  - açığa çıkan parametreleri `gst.value::cloneSpec` ile eleman özelliği yapar (sayı, bool, string, enum, flags;
    diğerleri string) ve oluşturulduktan sonra da `set_property`/`get_property`'yi iç elemana iletir.
- Derleme: `gps_plugin(<ad> <kütüphane> SOURCES … DEPS …)` (`module.cmake`), `add_library(MODULE)`;
  `check_uses.py` `gps_plugin`'i de okur.

---

## 8. Sözleşme testleri (özet)

- **2a:** v2 `update_test.cpp`'nin 14 durumu motor sözleşmesine (`validate`): zincir, demux sometimes, tee requestSrc,
  compositor request sink + pad özelliği, ikinci boş Always sink, bilinmeyen veri (yalnız / sağlıklı kolun yanında),
  yanlış dosya, eksik pad, reddedilen bağlantı (geçici uçla), kuyruksuz tee zaman aşımı, bilinmeyen fabrika, ard arda iki
  doğrulama, canlı kaynak; `policy::settled` için saf tablo testi (v2'de testsiz `kLiveIdleGraceMs` dalı dahil);
  `cli_update_test.py`.
- **2b:** v2 `inspector_test.cpp` durumları `gst.registry` + `gst.value` testine; `nvidia.badge` tablo testi;
  `cli_inspect_test.py`; v2'de testsiz `plugin-file` (stok bir eklenti `.so`'su ile).
- **2c:** yerleştirme, iç içe referans, döngü, eksik şablon, caps-alanı parametresi (`gst.value::setCapsField`),
  `os.files::safeName`, `cli_template_test.py` (`gps-run` ve `gps-update` referans biçimli `.conf` ile).
- **2d:** §6.
- **2e:** `plugin_test.py`.

## 9. Sorular ve yanıtları

1. **`nvidia` alanı → korunur.** `cli_inspect_test.py:19,61-82` her fabrikada `nvidia` rozetini ve `version`'da sayısını
   istiyor. Kural tek sahibe gider: **`nvidia.badge` (L0, saf)**. Bu bir **görüntü rozeti**dir; motor ve doğrulama
   üreticiye göre dallanmaz. DeepStream SDK/NVMM/sürücü sırrı (C12'nin geri kalanı) 4. adımda `nvidia` altında ayrı
   modüldür; Qt'siz motor programları ona bağlanmaz. Rehber §3/§8'den sapma olarak kaydedilir (§10 #10).
2. **`CapsStructure::type` → opak metin.** `cli_inspect_test.py:123-151` `gint`, `gchararray` istiyor. `model.caps`
   alanı anlamını bilmeden taşır; adı üreten ve yorumlayan, caps metnini okuyan ve yazan yalnız `gst.value`'dır.
3. **`diagnostics` → `engine.local` üretir** (v2 `session.cpp:172-174`; `cli_update_test.py:18` alanı zorunlu tutuyor).
4. **`refresh()` → `Catalog`'a aittir, 4. adımda gelir.** Gerekçe ve tasarım §10 #13.

## 10. Karar kaydı (2. adım)

| # | Karar | Kaynak |
|---|---|---|
| 1 | Her alt adımın kabul testi v2'nin kendi testi, değişmeden | 1. adım kararı 1'in devamı |
| 2 | `gps-update` adı korunur (rehberde `gps-validate` → `gps-update`) | Claude |
| 3 | `Engine` = `Catalog` + `Runner` (ISP); 2a yalnız `Runner`, 2b `Catalog`'u ekler | Claude; Carbon #13 |
| 4 | `model.catalog` (C46): fabrika bilgisi değer tipleri; `gst.registry` üretir, `engine.api` taşır | Claude |
| 5 | Yerleşme kararı saf fonksiyon (`policy::settled`), döngü `engine.local`'de | Hydrogen envanteri A |
| 6 | `engine.supervisor` `os.places` kullanmaz; yollar `SupervisorOptions` ile kapıdan; `os.places` 2. adımdan çıkar | Neon #1; Carbon #9 |
| 7 | `run` başına ayrı işçi (rehber §7'ye dördüncü ömür); doğrulama işçisi temiz bitişte yeniden kullanılır | Neon #3, #4; Carbon #9 |
| 8 | Ortam değişkenleri (`GPS_TEMPLATE_PATH`, `GPS_PIPELINE_PATH`) yalnız kapılarda okunur | anayasa §1.8 |
| 9 | Şablon yazma/parmak izi 6. adıma | Claude (kullanılmayan kod taşınmaz) |
| 10 | `nvidia` rozeti korunur; kural `nvidia.badge`'de (L0); rehber §3/§8'in "önek kuralı yok" ilkesi rozet için gevşer, davranış için kalır | `cli_inspect_test.py`; Carbon #4, #9 |
| 11 | `model.caps` soyut; caps metni ↔ `CapsChoice`, GType adları ve `parseCaps` `gst.value`'da (C2) | Carbon #1, #3 |
| 12 | `gst.pipeline::pads()` `gst::PadState` döndürür; `engine.api`'yi kullanmaz | Carbon #5 |
| 13 | `refresh()` `Catalog`'a ait ama 4. adımda: `LocalEngine` `gst_update_registry()`; `SupervisorEngine` kayıt işçisini **ve** boştaki doğrulama işçisini emekliye ayırır; sözleşme testi yeni bir `.so` bırakıp `factories()` ve `validate()`'in onu gördüğünü doğrular | Carbon #14 |
| 14 | Çöküş/takılma/iptal yeni durum değil: `error` + ayırt edici mesaj | Carbon #8 |
| 15 | `gstgpsconf`'un GObject/GStreamer işleri `BinHost`'ta; kapı ince | Carbon #2, #12 |
| 16 | `safeName` `os.files`'ta | Carbon #4 |
| 17 | Tek program klasörü (`bin/`), PIC, `gps_plugin` | Carbon #10, #11 |

## 11. Carbon incelemesinin işlenişi

| # | Bulgu | İşleniş |
|---|---|---|
| 1 | `model.caps` C2'yi (caps sözdizimi, GType) sızdırıyor | **Kabul.** Dönüşüm `gst.value`'da; `doc.templates` → `gst.value` (§2, §5) |
| 2 | `gstgpsconf` kapısı GStreamer tipleri görüyor | **Kabul.** Hepsi `BinHost`'ta (§7) |
| 3 | `Catalog::caps`'in sahibi belirsiz | **Kabul.** `gst.value::parseCaps`; `engine.local` → `gst.value` (§2) |
| 4 | `safeName` ve `nvidia` iki sır karıştırıyor | **Kabul.** `os.files::safeName`; `nvidia.badge` ayrı modül (§2, §9.1) |
| 5 | `pads()` `engine.api` tipi döndürüyor | **Kabul.** `gst::PadState`, eşleme `engine.local`'de (§3.1) |
| 6 | `gst.value` seviyesi kayıyor | **Kabul (yeniden hesap).** Beklenen seviyeler §2'de; `engine.local` yine L4 |
| 7 | Eksik doğrudan DEPS, kapıların DEPS'i yok | **Kabul.** §2 tablosu ve kapı tablosu |
| 8 | Neon imzaları §1 ile çelişiyor; yeni durumlar | **Kabul.** §1 imzaları geçerli; işlemler sayıldı; durum yerine mesaj (§6) |
| 9 | Üç rehber sapması kayıtsız | **Kabul.** §10 #6, #7, #10; rehber aynı değişiklikte güncellendi |
| 10 | PIC yok, `gps_plugin` yok | **Kabul.** §3.5, §7 |
| 11 | `cli_update_test` uyumu (günlük, tek klasör, reddedilen pad, iptal metni) | **Kabul.** §1 `ValidateOptions::log`, §3.1, §3.3, §3.5 |
| 12 | `plugin_test` uyumu (bağımlılık, uzun ad, `instance_init`, canlı özellik) | **Kabul.** §7 |
| 13 | 2a 2b'nin tiplerine muhtaç | **Kabul.** 2a yalnız `Runner` (§1, §4) |
| 14 | `refresh()` | **Kabul, 4. adıma ertelendi**: kullanıcısı (Forge) orada, test edilebilir hali orada (§10 #13) |

## 12. 2a kodu ile tanım arasındaki farklar

2a `v3/`'te: `gps-update`, v2'nin `cli_update_test.py`'si değişmeden geçiyor; v2 `update_test.cpp`'nin 14 durumu
`engine/local/tests/validate_test.cpp`'de; 17/17 ctest; `check_uses.py` 18 modül, 0 sorun.

| Fark | Neden |
|---|---|
| **`os.cli` (yeni, L0, C47):** `JsonOut` (fd 1 → stderr, tek JSON satırı gerçek stdout'a) ve `catchStopSignals(forceEndMs)`/`stopRequested()` | `gps-run` ile `gps-update` aynı süreç tesisatını kopyalayacaktı (DRY). Zorla bitiş süresi `engine.policy`'den kapı üzerinden gelir; `os.cli` yukarıyı kullanmaz |
| `policy::timeoutFromText` | `--timeout-ms` metninin kuralı ve hata metni iki kapıda tekrarlanacaktı; kural politikaya, kapı yalnız çağırır |
| `os.files` 2c'den önce, yalnız `readFile` ile | iki kapının ortak dosya okuması; 2c atomik yazma, `safeName`, geçici klasörü ekler |
| `doc::planOfConf(text)` ve `doc.planning` → `doc.conffile` 2a'da | iki kapı aynı "oku + planla" adımlarını tekrarlıyordu; bu bağ 2c'de zaten geliyordu |
| `model.caps` 2a'da yalnız `CapsField` + `CapsStructure` | `CapsChoice`'ın kullanıcısı (GUI düzenleme) yok; kullanılmayan kod taşınmaz |
| `engine.local` 2a'da `gst.value`'yu kullanmaz | `parseCaps` 2b'nin `Catalog::caps`'iyle gelir |
| `CancelToken(also)`: isteğe bağlı bir yoklama işlevi | CLI'da iptal bir sinyal bayrağıdır; işlev `os::stopRequested`. GUI/denetçi `cancel()` çağırır |
| `gst::BusEvent::text` (öğesiz metin) | v2 `gps-update`'in `message`'ı eleman öneki taşımaz (`"not-linked"`), `gps-run`'ınki taşır |
| `gst::LinkRefusal::atSink` | v2 tanılaması sink pad'i alınamayan bağlantıyı sink'e, GStreamer'ın reddettiğini src'ye yazar |
| Seviyeler: `gst.value` L1, `gst.pipeline` L2 | `model.catalog` 2b'de gelince §2'deki beklenen seviyelere çıkarlar |
| `pipeline_test`'in canlı EOS durumu yarım saniye bekler | `pollBus` artık `AsyncDone` döndürüyor; ASYNC_DONE, PLAYING'e geçişten önce gelir |

## 13. 2b kodu ile tanım arasındaki farklar

2b `v3/`'te: `gps-inspect`, v2'nin `cli_inspect_test.py`'si değişmeden geçiyor; v2 `inspector_test.cpp` durumları ve
v2'de testsiz `plugin-file` (stok `coreelements` `.so`'su) `gst/registry/tests/registry_test.cpp`'de; 20/20 ctest;
`check_uses.py` 22 modül, 0 sorun; seviyeler §2'deki beklenen tabloyla aynı.

| Fark | Neden |
|---|---|
| `EngineInfo` yerine `model::VersionInfo` (`model.catalog`); `CapsResult` yerine `variant<model::ParsedCaps, string>` (`model.caps`) | ikisini de `gst.*` üretir ve `gst.*` `engine.api`'yi kullanamaz (§10 #12 ile aynı ilke); `caps()` da diğer `Catalog` yanıtları gibi "değer ya da neden" döner. v2'nin `{ok,error,text,structures}` biçimini `wire` yazar |
| **Tek `model::PadPresence` (`model.padkey`)**; 2a'nın `PadReport::Presence` ve `PadState::Presence` kopyaları kalktı; `GstPadPresence → PadPresence` tek yerde (`gst.value::presenceOf`) | aynı üç değer üç yerde olacaktı (`PadTemplateInfo` üçüncüsüydü). Varlık biçimi pad adlandırmasının parçası (C40: Always adıyla, diğerleri şablon + sıra) |
| `gst.value`'nun GStreamer'sız yüzü ayrı başlık: `gst/value/caps.h` (`parseCaps`) | `value.h` `<gst/gst.h>` içerir; `engine.local` yalnız `caps.h`'yi içerir |
| `wire::FactoryList`, `wire::CompatibleFactories` `wire`'da | yalnız JSON'un sarmalayıcıları (`{"elements":..}`, `{"factories":..}`); motor düz liste döner |
| `PadTemplateInfo::isSrc` (v2'de `direction` metni) | `PadReport::isSrc` ile aynı biçim; `"src"/"sink"` metnini `wire` yazar |
| `PropertyInfo::kind` metin olarak kaldı | v2'nin soyut tür kümesi (16 değer); bir enum'un kullanıcısı (GUI düzenleyici) 7. adımda |
| `pluginFile` sonucu ada göre sıralı | `factories()` ile aynı sıra; v2'de sırasızdı, test sıraya bakmıyor |

## 14. 2c kodu ile tanım arasındaki farklar

2c `v3/`'te: `gps-run` ve `gps-update` referanslı `.conf`'u açıyor; yeni `gates/gps-run/tests/cli_template_test.py`
(proje `templates/` klasörü, `GPS_TEMPLATE_PATH`, iç içe referans, özellik ve caps-alanı parametresi, üye üzerinden
çalışma parametresi, hatalar) ve `doc/templates/tests/templates_test.cpp`; v2'nin CLI testleri değişmeden geçiyor;
22/22 ctest; `check_uses.py` 23 modül, 0 sorun; `doc.templates` L3, `doc.planning` L4.

| Fark | Neden |
|---|---|
| `TemplateSource`: `(name) → açılmış model::Graph \| neden` (conf metni değil); `doc.templates::expand(doc, source)` + `fileSource(folder, libraries)`; `doc.planning` yalnız ikisini çağırır | şablon dosyasının kendi referansları **kendi klasöründen** aranır ve döngü açılış zincirinde yakalanır: ikisi de "dosya nerede" sırrıdır (C22), `doc.planning`'e sızmaz |
| `doc::planOfConf(text, folder, libraries)` | arama sırasının ilk klasörü conf'un klasörü; ortam değişkenini kapı okur (§5), `os::folderOf` + `os::pathList` ile verir |
| `os.files`: `safeName`, `folderOf`, `pathList`; **atomik yazma ve geçici klasör yok** | 2c'de kullanıcıları yok: yazma 6. adımın (düzenleme), geçici klasör 2d'nin (`pluginFile` işçisi). Kullanıcısız işlev eklenmez |
| `model.padkey::splitMember("üye.pad")` | bağlantı ve `expose` uçlarının "üye.pad" biçimi pad adlandırmasının parçası (C40); `doc.templates` tek kullanıcısı |
| `doc.templates` `model.caps`'i kullanmıyor | caps alanını yalnız `gst.value::setCapsField` yazar; düz yapı gerekmedi |
| `setCapsField` metni GStreamer'ın normalleştirdiği biçimde yazar; var olan alan türünü korur, yeni alan `string`; türe uymayan değer hata (`caps field width: 'wide' is not a gint`) | v2 `CapsChoice` metni kendi yazıyordu (kaçışlar ve tür adları ikinci kez kodlanmıştı); v2 yanlış değeri sessizce yazıp çalıştırmada patlıyordu. `doc.templates` bu yüzden `gst_init` ister (başlıkta yazılı) |
| Şablonda olmayan `prop.<param>` hata: `template cam: it has no parameter nope` | v2 sessizce yok sayıyordu; yazım hatası çalışan ama yanlış pipeline'a dönüşüyordu. v2 testleri bunu sınamıyor |
| Döngü hata: `template loop: it contains itself` | v2 sonsuz özyinelemeye giriyordu |
| Hata metinlerinde v2'nin `line 0: ` öneki yok; bağlantı hatası pad'leriyle: `link cam#1.zz.src -> k.sink names a member …` | `line 0` satır bilgisi taşımıyordu; pad, hangi ucun yanlış olduğunu söyler. v2 testleri bu metinleri sınamıyor |
| Yerleştirilen elemanlar belgenin `next` sayacından ad alır (kullanılmış adlar atlanır); iç içe referansın üyeleri, şablon açıldığında aldıkları adlarla anılır (`capsfilter_1.src`) | v2 ile aynı (`newName`, `placeReference` → `local`); `cli_template_test.py` bunu sınar |

## 15. 2d kodu ile tanım arasındaki farklar

2d `v3/`'te: `engine.supervisor` (L4; Qt'siz, GStreamer'sız) ve `gps-engine-worker`. Motor sözleşmesi
`engine/api/tests/contract.h`'de (1. adımın 15 çalıştırma durumu + katalog + doğrulama: geçici uç, hata, zaman aşımı,
iptal < 500 ms); `local_test` ve `supervisor_test` aynı dosyayı koşar. Yalıtım durumları: çöken işçi (doğrulama,
soru, ölmeden önceki günlük satırıyla çalıştırma), `SIGTERM`'i yok sayan işçi (1900–4500 ms'de öldürülür), yenisinin
eskisini durdurması, eklenti dosyasının ortamı ve geçici kaydın silinmesi, stok `coreelements` `.so`'su, işçi programı
yok, stdout'a basan eleman (`fakesink dump=true`). 23/23 ctest; v2 CLI testleri değişmeden geçiyor; `check_uses.py`
25 modül, 0 sorun; test sonrası artık süreç ve geçici klasör yok.

| Fark | Neden |
|---|---|
| İstek kimliği, `cancel`/`stop`/`shutdown` işlemleri **yok**: işçi aynı anda tek isteğe yanıt verir; durdurma ve iptal `SIGTERM` (işçi işini bitirip kapanır, bir daha kullanılmaz), kapanma stdin'in sonu | durdurulan işçi yeniden kullanılmadığı için geç gelen bir yanıt başka isteğe karışamaz; kimlik ve üç işlem korunacak bir şey korumuyordu. Doğrulama iptalinde v2'nin iptal metnini yine işçinin `LocalEngine`'i yazar |
| `prctl(PR_SET_PDEATHSIG)` **yok**; işçi meşgulken stdin'in kapandığını izler (`os::inputEnded`, çalıştırma ve doğrulama döngülerinde), boştayken `getline` biter | PDEATHSIG süreci değil **çatallayan iş parçacığını** izler: kısa ömürlü bir iş parçacığından (bir çalıştırmanın kendi iş parçacığı, bir MCP isteği) başlatılan işçi o iş parçacığı bitince öldürülürdü |
| `CancelToken` değişmedi (`onCancel` yok); denetçi onu her `kPollSliceMs` = 20 ms'de bir okur | aynı döngü saati ve işçinin çıktısını da okuyor; geri çağırım ikinci bir uyanma yolu olurdu |
| `SupervisorOptions` yalnız `workerPath` | `pluginDirs` (4. adım, Forge), `gstArgs`, `validateTimeoutMs` (çağrı başına `ValidateOptions`'ta), `workerLog`'un 2d'de kullanıcısı yok. İşçinin stderr'i çağrının günlüğüne gider (`ValidateOptions::log`, `RunObserver::log`); kayıt soruları onu atar |
| `kKillAfterTermMs = policy::kStopForceKillMs + 500` (2500; tanımda 2000; 6b'den sonra `kStopForceKillMs` 6000, çünkü ağır bir pipeline'ın kapanması 2 sn'yi aşıyordu) | işçi kendini `kStopForceKillMs`'de bitirir (`os.cli`); denetçinin `SIGKILL`'i ondan sonra gelir, olağan bir durdurma yarıda kesilmez |
| `version()` ve `factories()` hiçbir işçi yanıt veremezse boş döner | arayüz bu ikisinde "neden" taşımıyor; tek kullanıcıları `gps-inspect` `LocalEngine` kullanır. GUI 7. adımda bağlanınca arayüz `variant`'a geçebilir |
| Kayıt işçisi için "`EPIPE`'ta bir kez yeniden dene" yok; her sorudan önce işçinin yaşadığına bakılır, ölüyse yenisi başlar; soru sırasında çökme yanıtın kendisidir (hata), sonraki soru yeni işçiyle | aynı güvence, iki yol yerine tek yol |
| Çalıştırmada çökme `End::Error`; durdurulduktan sonra öldürülmesi gereken işçi `End::Interrupted` ("stopped answering") | durdurma istenmişti; sonuç "kesildi", nasıl kesildiğini mesaj söyler (§10 #14) |
| `wire` yeniden yazıldı: her tipin anahtarları **tek** `fields()` listesinde, yazıcı ve okuyucu aynı listeyi yürür (v2 tasarımı); çıktı bayt bayt aynı (`wire_test` tam JSON, v2 CLI testleri). İşçinin `RunResult`'u `element`'i de taşır (`RunEnd`); `gps-run`'ın JSON'u değişmedi | okuyucu gelince her anahtar iki yerde yazılacaktı |
| `json` okuyucusu (v2'den), `os.files::TempFolder`, `os.cli::inputEnded` | işçi protokolü, eklenti dosyasının geçici kaydı, işçinin sahibini kaybetmesi |
| Tanımdaki üç eklenti durumu (çözülmemiş sembollü `.so`, çöken `.so`'nun kayıt işçisine dokunmaması, denenen `.so`'nun sonraki `factories()`'e sızmaması) **4. adıma** | özel `.so` derlemek gerekiyor; o derlemenin sahibi Forge (4. adım). Sızmama 2d'de yapıyla güvencede: eklenti dosyası ayrı süreçte ve ayrı kayıtta yüklenir |

## 16. 2e kodu ile tanım arasındaki farklar

2e `v3/`'te: `build-v3/plugins/libgstgpsconf.so`; v2'nin `tests/plugin/plugin_test.py`'si değişmeden geçiyor (38 denetim);
v2'de testsiz "şablon referanslı `.conf` eleman olarak" `cli_template_test.py`'ye eklendi (parametre kare sayısını
belirliyor); `gst.value::cloneSpec` ve `os.files::filesIn` birim testli; 24/24 ctest; `check_uses.py` 26 modül, 0 sorun;
kapı `gates.gstgpsconf` L5, `<gst/...>` içermiyor.

| Fark | Neden |
|---|---|
| `gst/pipeline/inbin.h` (`InBin`): planı **başkasının sahip olduğu** bir bine kurar; `BinHost` onu kullanır. `LivePipeline`'ın kurucusu (`Impl`) ikisine de hizmet eder, bin kipinde durum, bus ve sökme binin kalır | kurma kuralları (pad'ler, istek pad'leri, `pad-added`, değerler) tek sahipte kalır; v2'de `Builder` `gps-run` ile eklentinin ortak parçasıydı |
| `GST_PLUGIN_DEFINE` yerine `bin_host.h`'de `GPS_GST_PLUGIN(ad, açıklama, sürüm, init)` makrosu ve `PluginLoad{dependOnFiles, define, warn}` | `GST_PLUGIN_DEFINE` `<gst/gst.h>` ister; kapı GStreamer görmez (§7). Yükleyicinin aradığı `gst_plugin_<ad>_get_desc` adı yalnız `gst.pipeline`'da |
| Bağımlılık değişkeni (`GPS_PIPELINE_PATH`, `.conf`) kapıdan `dependOnFiles` ile verilir | ortam değişkenlerini yalnız kapılar bilir (§10 #8) |
| Kapı uzun adı (`Header::name`) için `.conf`'u `doc::readConf` ile bir kez daha okur; DEPS'e `model.graph` eklendi | `planOfConf` yalnız `Plan` döner ve iki CLI'ın sözleşmesidir; ad bir belge bilgisidir, `Plan`'a girmez |
| Eklenti sürümü `"3.0"` | v2'nin `GPS_VERSION`'ı yok; sürümün sahibi paketleme adımı (5. adım) |
| Bin oynarken bir `Sometimes` pad'in bağlanamaması yalnız hata ayıklama günlüğünde (`GST_DEBUG=gpsconf:5`) | v2 ile aynı; hata bus'a GStreamer'ın kendi mesajıyla düşer |

