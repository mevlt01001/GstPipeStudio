# v3 Adım 1 — Motor çekirdeği (ilk aslan)

> Durum: **KODLANDI** (`v3/`, 2026-12-07): 14 modül, 13 test, hepsi geçiyor; v2'nin `tests/cli/cli_run_test.py`'si v3 `gps-run`'a
> karşı değişmeden geçiyor. Carbon denetimi (READY-WITH-FIXES) uygulandı, §13. Kodla aradaki farklar §14'te.
> Bu adımın sonunda `gps-run pipeline.conf x=y` v2 ile aynı sözleşmeyle çalışır.
> Rehber: `docs/v3/module-guide.md` (C numaraları oradan). İş bölümü: `gst.pipeline` → Neon
> (`step1-gst-pipeline.md`) · v2 test envanteri → Hydrogen (`evidence/hydrogen-step1-test-inventory.md`) ·
> diğer modüller ve birleştirme → Claude · tutarlılık denetimi → Carbon (`evidence/carbon-step1-review.md`).

## 0. Bu adımın sınırı

**Var:** `.conf` okumak ve yazmak, Plan'a çevirmek, GStreamer'da kurmak, çalışma anı parametreleri, çalıştırmak,
durdurmak, hatayı elemana bağlamak, sonucu tek JSON satırı olarak vermek.
**Yok (sonraki adımlar):** doğrulama ve geçici uçlar (2), kayıt sorguları (2), alt süreç yalıtımı (2), şablon açma (2),
izleme ve problar (3), içe alma (3), `BinHost`/`gstgpsconf` (2).

**Uyumluluk kararı:** v3, v2'nin `.conf` biçimini (`version=1`) ve `gps-run` sözleşmesini olduğu gibi korur:
konumsal `ad=değer`, beş sonuç, çıkış kodları, stdout'ta tek JSON satırı. `tests/cli/cli_run_test.py` v3'e karşı
değişmeden geçmelidir. Biçimdeki her değişiklik yalnız `doc.conffile`'a, sözleşmedeki her değişiklik yalnız `wire`'a
ve kapıya dokunur.

## 1. Modüller, sırlar ve bu adımdaki seviyeler

Seviye = 1 + kullandıklarının en büyüğü; **bu adımdaki** kullanımlarla hesaplanmıştır. Rehberin §6 tablosu
v3'ün tamamı içindir; sonraki adımlarda bir modül yeni bir şey kullandıkça seviyesi o tabloya doğru yükselir.

| Seviye | Modül | Sır | Kullanır |
|---|---|---|---|
| L0 | `json` | C43 JSON yazımı/okuması | — |
| L0 | `model.padkey` | C40 pad isimlendirme şeması | — |
| L0 | `model.caps` | C41 caps seçimi (`CapsChoice`) | — |
| L0 | `gst.base` | C1 GStreamer/GLib sürüm farkları, `gst_init`, `GError` | — |
| L1 | `model.plan` | C39 çalıştırılabilir plan ve yapı kuralları | padkey, caps |
| L1 | `model.graph` (okunan kısım) | C38 belgenin bellekteki hâli | padkey, caps |
| L1 | `gst.value` | C2 metin ↔ tipli değer | gst.base |
| L2 | `engine.api` (bu adımda yalnız `run`) | sözleşme modülü, sır yok | plan |
| L2 | `gst.pipeline` (`LivePipeline`, `FreePadMode::None`) | C3 canlı pipeline | gst.base, gst.value, padkey, plan |
| L2 | `doc.conffile` | C20 `.conf` sözdizimi | graph |
| L2 | `doc.planning` (şablonsuz) | C23 belgenin hangi kısmının çalıştığı | graph, plan |
| L3 | `wire` (yalnız `RunResult`, `ErrorReply`) | C7 motor mesajlarının JSON kodlaması | json, engine.api |
| L3 | `engine.policy` | C18 süreler ve red kuralları | padkey, plan, engine.api |
| L4 | `engine.local` (yalnız `run`) | **C45** süreç içi çalıştırma döngüsü | engine.api, engine.policy, gst.pipeline |
| L5 | `gps-run` kapısı | — (kapı kural taşımaz) | doc.conffile, doc.planning, engine.local, engine.policy, wire, gst.base |

`os.files`, `os.places`, `gst.registry`, `engine.supervisor` bu adımda yok: `.conf` okumak için düz dosya okuma
yeter; atomik yazma, yerler ve alt süreçler 2. adımda gelir.

---

## 2. `model.padkey` (C40)

**İş:** bir pad'in plan içindeki adı ve metin biçimi. **Sır:** isimlendirme şeması; başka hiçbir modül `%u`, `#`, `.`
ayrıştırmaz ya da birleştirmez.

- Src: `SrcPadKey{element, templateName, ordinal}` — Always pad için `ordinal = -1`, `templateName` pad'in adıdır;
  Request/Sometimes pad için şablon + geliş sırası (`src_%u#0`). Sebep: Request pad'lerin çoğu istenen numarayı yok
  sayar, Sometimes pad'lerin adı çalıştırmadan çalıştırmaya değişebilir (`gstreamer-measured-facts`).
- Sink: `SinkPadKey{element, name}` — Always pad adı ya da Request şablonu (`sink_%u`); `%`'siz Request şablonu
  (`flvmux.audio`) tekil sayılır.
- Şablon yuvası: `expandSlot("sink_%u", 3) == "sink_3"` (`%u`, `%d`, `%s`); `nvstreammux` gibi çıplak şablonu reddeden
  elemanlar için `gst.pipeline`'ın `0..63` numaralı denemesi bunu kullanır.
- Görüntü: `"<element>.<pad>"` biçimi (`dm.audio_%u#0`) yalnız buradan üretilir.

```cpp
struct SrcPadKey  { std::string element, templateName; int ordinal = -1; };
struct SinkPadKey { std::string element, name; bool isRequestTemplate() const; };
std::string padText(const SrcPadKey&);                  // "src" or "src_%u#0"
std::optional<SrcPadKey> srcFromText(const std::string& element, const std::string& text);
std::string displayName(const SrcPadKey&);              // "dm.audio_%u#0"
std::string displayName(const SinkPadKey&);             // "mix.sink_%u"
bool isTemplateName(const std::string& padName);        // contains a % slot
std::string expandSlot(const std::string& templateName, unsigned number);
```

Testler: Always ↔ metin; `src_%u#3` ↔ metin; `%`'siz Request sink tekil; `expandSlot` üç yuva türü; geçersiz metin
reddedilir (v2 `plan_test.cpp:33 identities`, `pipeline_test.cpp:149 padRefs`).

## 3. `model.caps` (C41)

v2 `CapsChoice` aynen: medya + alan seçimi, `toText`/`fromText`, `memory:NVMM` özelliği korunur
(v2 `plan_test.cpp:403 capsText`, `tests/deepstream/caps_test.cpp`). Bu adımda bağlantı caps'i yalnız metin olarak
taşınır; `CapsChoice` `engine.api`'nin 2. adım yöntemleri ve `doc.conffile`'ın caps alanı için şimdiden vardır.

## 3a. `gst.base` (C1) ve `gst.value` (C2)

İkisi de `gst.*` içindedir; GStreamer tipleri yüzlerinde serbesttir, ama yalnız `gst.*` modülleri kullanır.

```cpp
// gst/base/log.h – where engine text goes (no GStreamer header).
using LogFn = std::function<void(const std::string&)>;
// gst/base/gst.h – GStreamer/GLib version rules (secret C1).
bool init(int* argc, char*** argv, std::string* error);       // gst_init_check; --gst-* options are GStreamer's
std::string takeError(GError*);                                 // message, frees the GError
GstPad* requestPad(GstElement*, const std::string& nameOrTemplate);  // 1.16/1.20 API difference
// gst/value/value.h – text <-> typed value (secret C2).
std::optional<std::string> setProperty(GObject*, const std::string& property, const std::string& text,
                                       const std::string& label);  // error "<label>: '<text>' is not valid, ..."
```

`setProperty` başarısızken nesneye dokunmaz; `label` hatada görünecek tam addır (`src.num-buffers`, pad özelliği için
`mix.sink_%u::xpos`) ve `gst.pipeline` onu `model.padkey::displayName` ile kurar; v2'nin 16 red
ve 8 kabul durumu (`gstreamer/tests/property_test.cpp:46,63`) sözleşme testi olarak aynen taşınır.

## 4. `model.plan` (C39)

Rehberdeki `Plan` yapısı; ek olarak:

```cpp
using ParamValues = std::map<std::string, std::string>;     // exposed param name -> text; lives here (L1)
struct PlanError { std::string message; };
std::optional<PlanError> check(const Plan&);                // structure only, no GStreamer
std::optional<PlanError> checkValues(const Plan&, const ParamValues&);  // unknown names only
```

`check` (v2 `conf.cpp:131-195`, `graph.cpp` kurallarının hepsi):
- eleman adları benzersiz, `[A-Za-z0-9_]`, fabrika boş değil;
- bağlantı uçları var olan elemanlar, pad adları boş değil;
- bir src pad'in en fazla bir bağlantısı; bir **Always** sink pad'in en fazla bir bağlantısı (Request şablonu çok alır);
- bağlantılarda döngü yok;
- parametre adları benzersiz, hedef eleman var.

`checkValues` yalnız bilinmeyen parametre **adını** bulur. Değerin geçerliliği `gst.pipeline`'da `gst.value` ile
denetlenir (tek sahip). Plan **değer tipidir**: kopyalanır, karşılaştırılır; içinde işaretçi ya da GStreamer tipi yoktur.

## 5. `model.graph` (C38) — bu adımdaki kısım

Belgenin bellekteki hâli: elemanlar (`group` ile), bağlantılar, açığa çıkarılmış parametreler, şablon kayıtları
(satır içi örnek bilgisi ya da dış referans; ham hâlde, açılmaz), başlık (`name`, `complete`, `next`, `revision`).
Konum **tutulmaz** (v2 kararı: "güzel hizalama yerleştirir", `plan_test.cpp:313`). Bu adımda yalnız `doc.conffile`'ın
doldurduğu ve `doc.planning`'in okuduğu alanlar tanımlanır; düzenleme 6. adımda `doc.editrules` ile gelir.

## 6. `doc.conffile` (C20)

**İş:** `.conf` metni ↔ `model.graph`. **Sır:** metin sözdizimi.

- Zorunlu başlık: `[gstpipestudio]` + `version=1`; yoksa ya da başka sürümse hata.
- Bölümler (v2 ile aynı): `[gstpipestudio]` (`version`, `name`, `complete`, `next`, `revision`) · `[element:<ad>]`
  (`factory`, `group`, `prop.<ad>`, `request.<şablon>`, `requestsink.<şablon>`) · `[link:<n>]` (`src`, `srcpad`, `sink`,
  `sinkpad`, `caps`, `padprop.<ad>`) · `[expose:<ad>]` (`element`, `property`) · `[template:<id>]`.
- Kaçış `\\`, `\n`, `\r`; CRLF kabul. Bilinmeyen bölüm ve anahtarlar (eski dosyalardaki `x`, `y` dahil) yok sayılır.
- Hata: `ConfError{line, message}`; metin düzeyindeki hatalar (yinelenen bölüm, yinelenen `expose` adı, başlıksız
  anahtar) satır numarasıyla burada verilir.

```cpp
struct ConfError { int line; std::string message; };
std::variant<Graph, ConfError> readConf(std::string_view text);
std::string writeConf(const Graph&);
```

Testler: `writeConf` sabit noktadır (`writeConf(readConf(writeConf(g))) == writeConf(g)`) ve
`examples/monitoring/*.conf` hatasız okunur; kaçış; CRLF; başlık/sürüm/yinelenen ad hataları satır numarasıyla;
bilinmeyen anahtar yok sayılır (v2 `plan_test.cpp:291 confRoundTrip`, `:369 confErrors`).

## 7. `doc.planning` (C23) — şablonsuz

**İş:** belgeden çalıştırılacak `Plan`'ı çıkarır. **Sır:** belgenin hangi kısmının çalıştığı.

- `group`, `name`, `complete`, `next`, `revision` gibi sunum alanlarını atar; `[expose:*]`'ı `Plan::Param`'a çevirir.
- Satır içi `[template:<id>]` örnek bilgisi yok sayılır (elemanlar zaten belgede). Üyesiz **dış** şablon referansı
  bu adımda açık bir hatayla reddedilir: `"template references arrive in step 2"`.
- Parametre **değerlerine** dokunmaz. Paylaşım: **şablon** parametrelerini 2. adımda bu modül açar; **çalışma anı**
  (açığa çıkarılmış) parametre değerlerini `gst.pipeline` uygular.
- Kaynaktan ulaşılabilen alt grafik kuralı 2. adımda (doğrulama) gelir; bu adımda bütün grafik çalışır.

```cpp
std::variant<Plan, PlanError> planOf(const Graph&);
```

## 8. `engine.api` — bu adımdaki kısım

Rehberdeki `Engine` arayüzü kağıt üzerinde tamdır; kodda **bu adımda yalnız `run` ve onun tipleri** vardır. Diğer
yöntemler 2. adımda kendi tipleriyle (`FactoryList`, `Report`, `CancelToken`, …) birlikte eklenir: bir modül, tipini
tanımlayamadığı bir yöntemi taşımaz.

```cpp
struct RunOptions { long timeoutMs = 0; };          // 0 = none; range is engine.policy's
struct RunResult {
    enum class End { Eos, Interrupted, Timeout, Error, Refused };  // v2's five outcomes
    End end = End::Error;          // Refused: a free src pad or a refused link (planned pad missing = Error)
    std::string message;           // text as produced by its owner, e.g. "src.num-buffers: 'abc' is not valid, ..."
    std::string element;           // plan element the first problem belongs to, "" when none
    long ms = 0;                   // run time
};
class RunObserver {                // called on the engine's own thread through a bounded queue; must not block or throw
public:
    virtual ~RunObserver() = default;
    virtual void log(const std::string& line) = 0;
    virtual void finished(const RunResult&) = 0;
};
class RunHandle {                  // move-only; destroying it stops the run
public:
    void stop();                   // ends as Interrupted
    RunResult wait();
};
class Engine {
public:
    virtual ~Engine() = default;
    virtual RunHandle run(const Plan&, const ParamValues&, const RunOptions&, std::shared_ptr<RunObserver>) = 0;
    // factories, factory, compatible, pluginFile, validate, import: step 2-3 (module-guide §5)
};
```

## 9. `engine.policy` (C18) — bu adımdaki kısım

Saf kurallar ve sayılar; GStreamer bilmez, `gst.pipeline` tiplerini görmez.

```cpp
constexpr long kEosWaitMs = 1500;                         // v2 session.cpp:10
constexpr long kStopForceKillMs = 2000;                   // > kEosWaitMs; v2 common.h:54 alarm(2)
constexpr long kMaxTimeoutMs = 86'400'000;                // v2 runtime.h:8
bool timeoutInRange(long ms);                             // 1..kMaxTimeoutMs
std::optional<RunResult::End> verdict(const std::vector<SrcPadKey>& freeSrc,
                                      const std::vector<std::string>& refusedLinks,
                                      const std::vector<std::string>& missingPads,
                                      bool busError);    // missing pads win over a bus error (v2 session.cpp:275)
```

Kurallar: boş src pad ya da reddedilen bağlantı → `Refused` (çalıştırmada geçici uç yoktur); planlanmış ama gelmeyen
pad → `Error`, bus'taki `not-linked` hatasının önüne geçer.

## 10. `engine.local` (C45) — bu adımdaki kısım

**Sır (yeni, C45):** süreç içi çalıştırma döngüsü: iş parçacığı, bus yoklama aralığı, gözlemci kuyruğunun boyu.

`run(plan, values, options, observer)`:
1. `check(plan)` → `Error`. (`checkValues` kapıda önceden çağrılır; burada yine çağrılır, çünkü diğer kullanıcılar da var.)
2. `LivePipeline::create(plan, {freePads = None, paramOverrides = values})`; `BuildError` → `Error`.
3. Kendi iş parçacığında `setState(Playing)`; `pollBus` döngüsü; **her turda** ve bitişte `checkMissing()` +
   `snapshot()` → `engine.policy::verdict` (v2 `session.cpp:221-235, 285-294`). Olaylar gözlemciye sınırlı kuyrukla gider.
4. `stop()` → `sendEos()`; `false` dönerse (henüz `Async`) doğrudan `NULL`; EOS `kEosWaitMs` içinde gelmezse `NULL`.
   Sonuç `Interrupted`.
5. Zaman aşımı → aynı durdurma, sonuç `Timeout`. Bitiş → `RunResult`, `finished()`.

## 11. `wire` (C7) ve `gps-run` kapısı

`wire` bu adımda yalnız `toJson(RunResult)` ve `toJson(ErrorReply)` verir; alan adları ve değerler v2 ile aynıdır
(`status`: `eos|error|timeout|interrupted|refused`, `message`, `ms`).

```text
gps-run <pipeline.conf> [<name>=<value>]... [--timeout-ms <n>] [--gst-*]   (any order, as in v2)
```

1. `gst.base::init(argc, argv)` (`gst_init_check`; `--gst-*` seçenekleri GStreamer'ındır); başarısız → çıkış 2.
2. stdout yalnız sonuç içindir: gerçek stdout saklanır, fd 1 stderr'e yönlendirilir; plugin yazıları JSON'u bozamaz
   (v2 `common.h:21-27`).
3. Argümanlar; `--timeout-ms` `engine.policy::timeoutInRange` ile denetlenir; hata → çıkış 2.
4. Dosya → `doc.conffile` → `doc.planning`; hata → `ErrorReply`, çıkış 1.
5. `checkValues` → bilinmeyen parametre adı → çıkış 2.
6. `engine.local.run`; kayıt stderr'e. `SIGINT`/`SIGTERM` → `RunHandle::stop()` ve `kStopForceKillMs` sonra kendini
   sonlandırma (EOS yarım kalmaz, takılırsa süreç yine biter).
7. Saklanan stdout'a tek JSON satırı. Çıkış: `0` EOS · `1` hata, zaman aşımı, kesildi, bozuk/eksik `.conf` · `2` kullanım
   hatası, bilinmeyen parametre, GStreamer başlatılamadı · `3` reddedildi.

Kapı iş kuralı içermez: her sayı `engine.policy`'den, her biçim `wire`'dan, her denetim sahibinden gelir.

---

## 12. Sözleşme testleri

`gst.pipeline` kendi listesi için: `step1-gst-pipeline.md` §5 (adım işaretleriyle). Motor ve kapı:

| Test | Doğrular |
|---|---|
| `run_eos` | `videotestsrc num-buffers=30 ! fakesink` → `Eos` |
| `run_stop` | Canlı kaynak + `stop()` → `Interrupted`, 2 sn içinde; `filesink` dosyası tam karelerle kapanır |
| `run_timeout` | `timeoutMs = 700` canlı kaynakla → `Timeout`, 700 ≤ ms < 4000 |
| `run_param` | `pattern=ball` → elemanın özelliği gerçekten o değeri alır |
| `run_bad_value` | `num-buffers=abc` → `Error`, mesaj `src.num-buffers: 'abc' is not valid, ...` |
| `run_unknown_factory` | Olmayan fabrika → `Error`, `element` dolu |
| `run_free_src` | Bağlanmamış src pad → `Refused` |
| `run_link_refused` | Uyumsuz caps → `Refused`, bağlantı adıyla |
| `run_missing_sometimes` | Hiç gelmeyen sometimes pad → `Error`, `dm.audio_%u#0` adıyla, `not-linked`'in önünde |
| `run_request_pads` | `tee` + iki kol (`requestSrc`) → `Eos` |
| `run_sometimes_pad` | `decodebin` zinciri → `Eos` |
| `run_sinkpad_props` | `compositor` `sink_%u` + `padprop.xpos` uygulanır; geçersiz değer `mix.sink_%u::xpos: ...` |
| `run_error_attribution` | İç içe bir binin hatası doğru plan elemanına bağlanır (`file: ...`) |
| `stop_during_async` | Durum geçişi sürerken `stop()` → EOS atlanır, `NULL` (v2'de testsizdi) |
| `stop_eos_never_returns` | EOS'u yutan zincir → `kEosWaitMs` sonra `NULL`, `Interrupted` (v2'de testsizdi) |
| `plan_check` | döngü, ikinci Always sink bağlantısı, boş fabrika, yinelenen parametre adı reddedilir |
| `conf_*` | §6 testleri |
| `cli_run` | v2 `tests/cli/cli_run_test.py` değişmeden geçer |
| `cli_timeout_range` | `--timeout-ms 0`, negatif, üst sınır üstü → çıkış 2 (v2'de testsizdi) |
| `cli_stdout_isolation` | stdout'a yazan bir eleman varken stdout'ta yalnız tek JSON satırı (v2'de testsizdi) |

2. adıma kalan testsiz v2 davranışı: şablonlu `.conf` (Hydrogen madde 1).

---

## 13. Karar kaydı (adım 1)

| # | Karar | Kaynak |
|---|---|---|
| 1 | v2'nin `.conf` biçimi ve `gps-run` sözleşmesi aynen korunur; `cli_run_test.py` v3'ün kabul testidir | Hydrogen envanteri, Carbon §4 |
| 2 | Çalışma anı parametre değerini yalnız `gst.pipeline` uygular ve doğrular; ad denetimi `model.plan::checkValues`; şablon parametresi 2. adımda `doc.planning` | Claude; Carbon §3 |
| 3 | `gst.pipeline` yüzü GStreamer başlığı içermez (PIMPL); `bin_host.h` yalnız `gstgpsconf`, üretilen eklenti kodu ve testler içindir — `ship.package` değil | Neon; Carbon §1 |
| 4 | `LogFn` GStreamer'sız `gst/base/log.h`'de | Carbon §3 |
| 5 | "Async ise EOS gönderme" `gst.pipeline::sendEos`'ta; bekleme ve zorla sonlandırma süreleri `engine.policy`'de, kapı onları okur | Neon; Carbon §1 |
| 6 | `engine.local`'a kendi sırrı C45 verildi; `engine.api` sözleşme modülüdür, sır kuralından muaf | Carbon §1 |
| 7 | Pad metni, şablon yuvası ve `eleman.pad` görüntüsü yalnız `model.padkey`'de; `gst.pipeline` yapılarında anahtar tipleri | Carbon §1 |
| 8 | `engine.api` kodda yalnız tanımlayabildiği yöntemleri taşır; diğerleri tipleriyle 2. adımda (Carbon "hepsini şimdi tanımla" önerdi; daha basit olan seçildi) | Claude |
| 9 | Gelmeyen planlanmış pad → `Error` (v2 gibi); `Refused` yalnız boş src pad ve reddedilen bağlantı | Carbon §3 |
| 10 | `Engine::run` `RunOptions` alır (zaman aşımı) | Carbon §3 |
| 11 | Konum `.conf`'a yazılmaz (v2 gibi); gidiş-dönüş testi sabit nokta biçiminde | Carbon §4, v2 `plan_test.cpp:313` doğrulandı |
| 12 | Yapı kuralları (döngü, Always sink tekliği, boş fabrika, parametre adı tekliği) `model.plan::check`'te; başlık/sürüm `doc.conffile`'da | Carbon §4 |
| 13 | Sometimes pad denetimi her bus turunda ve bitişte (yalnız `no-more-pads`'e güvenilmez) | Carbon §4 |
| 14 | Seviyeler adım adım hesaplanır; rehber §6 v3'ün tamamı için tavandır | Carbon §2 |
| 15 | `gst.pipeline` 1. adımda yalnız `FreePadMode::None` ile; geçici uç, prob, `BinHost` testleri 2.–3. adım diye işaretli | Carbon §3 (iki seçenekten küçük olan) |

---

## 14. Kodlama sırasında netleşenler (2026-12-07)

Kod bu belgeden şu noktalarda ayrıldı; kod doğrudur, belge bu bölümle düzeltilir.

| # | Konu | Kodda |
|---|---|---|
| 1 | `model.caps` | 1. adımda **yok**: hiçbir 1. adım modülü kullanmıyor (bağlantı caps'i metin). `engine.api`'nin 2. adım yöntemleriyle gelir. |
| 2 | `[expose:<ad>]` anahtarı | v2 gibi tek anahtar: `target=<eleman>.<özellik>` (§6'daki `element`/`property` yanlıştı). |
| 3 | `RunResult::ms` | `double` (v2 gibi; JSON'da `12.5`). |
| 4 | `engine.policy::verdict` | `verdict(bool padMissing, bool padFree)`; mesaj metinleri `engine.local`'in. `engine.policy` yalnız `engine.api`'yi kullanır (L3). |
| 5 | `gst.pipeline` yüzü | Neon'un taslağından küçük: `create`, `play`, `pollBus`, `sendEos`, `checkMissing`, `snapshot`, `stop`. `setState`/`queryState`/`setParam`/`getParam`/prob/`BinHost`/geçici uç, ihtiyaç duyan adımda eklenir (kullanılmayan yöntem taşınmaz). `Snapshot` pad'leri `SrcPadKey` olarak verir. |
| 6 | `gst.base` | Üç başlık: `log.h` ve `init.h` GStreamer'sız (kapı `init.h`'yi kullanır), `gst.h` yalnız `gst.*` içindir. |
| 7 | Reddedilen bağlantı mesajı | `link a.src -> k.sink was refused: <neden>` (v2 yalnız "src pad has no link" diyordu; neden artık görünür). |
| 8 | Kapı | `gps_program(gates.gps-run ...)`; uses denetimi kapıyı da kapsar. |
| 9 | Uses denetimi | `v3/scripts/check_uses.py` (ctest `architecture.uses`): include'lar yalnız DEPS'ten, döngü yok, `<gst/...>` yalnız `gst.*`'ta; `--levels` seviyeleri basar. Yerleştirilmiş üç ihlali yakaladığı denendi. |
| 10 | Testsiz kalan | `stop_eos_never_returns` (EOS'u yutan stok bir eleman bulunamadı); kural `engine.local`'de `kEosWaitMs` ile yazılı, testi 2. adımda sahte bir elemanla. |

Gerçek seviyeler (`python3 v3/scripts/check_uses.py v3 --levels`):
`L0` gst.base, json, model.padkey · `L1` gst.value, model.graph, model.plan · `L2` doc.conffile, doc.planning, engine.api,
gst.pipeline · `L3` engine.policy, wire · `L4` engine.local · `L5` gates.gps-run.
