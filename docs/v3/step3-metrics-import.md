# v3 Adım 3 — İzleme ve içe alma

> Durum: KODLANDI (farklar: 3a §10, 3b §11). Carbon: READY-WITH-FIXES; 13 bulgunun hepsi işlendi (§9).
> Rehber: `module-guide.md` §1, §6 ve §9'daki 3. adım satırı. Önceki adımlar: `step1-engine-core.md`,
> `step2-isolation-validation.md` (kodları `v3/` altında). Kanıt: `evidence/carbon-step3-review.md`.
> v2 kaynakları: `gps-monitor.cpp`, `gstreamer/telemetry/`, `gstreamer/session.cpp` (çalıştırma döngüsü), `gps-import.cpp`,
> `gstreamer/import/importer.cpp`, `pipeline/launchtext/`, `pipeline/wire/wire.cpp`.

## 0. Sınır ve kabul testleri

Önceki adımlarda olduğu gibi her CLI v2'nin sözleşmesini aynen korur.

| Alt adım | Ortaya çıkan | Kabul testleri |
|---|---|---|
| 3a İzleme | `gps-monitor`, `RunObserver::sample` | v2 `tests/cli/cli_monitor_test.py` (değişmeden, katı sarmalayıcıyla), yeni `gates/gps-monitor/tests/cli_monitor_extra_test.py`, motor sözleşmesine eklenen ölçüm durumları |
| 3b İçe alma | `gps-import`, `Runner::import` | v2 `tests/cli/cli_import_test.py` (değişmeden, katı sarmalayıcıyla), yeni `gates/gps-import/tests/cli_import_extra_test.py`, v2 `gstreamer/tests/import_test.cpp`'nin durumları |

**Katı sarmalayıcı.** İki v2 testi, kontrolleri başarısız olsa bile 0 ile çıkıyor (Carbon #4):
- `clitest.check` hata fırlatmıyor, yalnız sayıyor;
- iki test de `sys.exit(finish(...))` çağırmıyor.

v2'nin öteki testleri (`cli_run`, `cli_update`, `cli_inspect`, `plugin`) bu çağrıyı yapıyor. Düzeltmek için
`v3/testing/strict_clitest.py <test.py> <args…>` eklenir: testin `main()`'ini çalıştırır, sonra
`sys.exit(clitest.finish(<ad>))` ile çıkar. Böylece v2 testi kelimesi kelimesine aynı kalır, ama başarısızlığı
görünür olur. Ek testler (`*_extra_test.py`), v2 testlerinin denemediği sözleşme maddelerini dener (§3.7, §4.6).

**Sıra.** 3a, 3b'den hiçbir şey anmaz. 3b de yalnız 3a'dan önceki modülleri kullanır.

**v2 kullanıcıları.** Bunlar 7. adımda v3'e geçecek; JSON anahtarları onlar için korunur.
- `studio/documents/document/run/runsession.cpp:48-60` ve `studio/agents/tools/pipeline/pipeline_tools.cpp:353-375`
  (MCP aracı) şunlara dayanıyor:
  - `gps-monitor`'ı SIGTERM ile durdurmak;
  - akan `type:"sample"` satırları: 11 anahtarın hepsi, bilinmeyen değerler `null`;
  - son satırda `status:"interrupted"` ve çıkış 0.
- `gui/document/panes/metrics/telemetrypanel.cpp:113-114` negatif bir değeri "—" gösteriyor; bir `NaN` "nan %" çıkar.
  Bu yüzden §1.1'deki oran kuralı önemli.
- `studio/documents/document/import/launchimport.cpp`, `gps-import`'u `--probe-ms 1000` ile çağırıyor ve uyarıları
  loga yazıyor.
- `gui/tests/real_tools_test.cpp`, altı kaynağı `compositor.sink_0..5`'e bağlayan bir mikseri içe alıyor; bağ sırası
  korunmalı.
- `gui/mainwindow.cpp:729` ve `gui/document/document.cpp:137`, `looksLikeLaunchText`'i kullanıyor.

## 1. v2 sözleşmeleri (değişmeden)

### 1.1 `gps-monitor`

```
gps-monitor <pipeline.conf> [--timeout-ms N] [--gst-*]
```

**Argümanlar ve hatalar**
- `name=value` almaz. Fazla bir argüman kullanım hatasıdır; kullanım metni şudur:
  `gps-monitor <pipeline.conf> [--timeout-ms N]`.
- GStreamer başlamazsa: çıkış 2, stderr'e bir satır, stdout boş.
- Kullanım hatası, okunamayan dosya ya da hatalı `.conf`:
  - çıkış 2 ve stdout'a `ErrorReply` yazılır;
  - ileti, dosyayı okuyan modülün kendi cümlesidir ve başında yol öneki yoktur (`cannot read <path>`, `line N: …`).
    `gps-run` ise iletinin başına `<path>: ` ekler.

**Çıktı ve çıkış kodları**
- stdout'a örnek satırları yazılır. Her satırın biçimi:
  `{"type":"sample","elapsedMs":…,"elements":[{"element","ageMs","queueMs","processingMs","pendingMs","processingCycles","dropRatePercent","qosProcessed","qosDropped","inputBuffers","outputBuffers"}]}`.
  Negatif değerler `null` yazılır.
- Son satır, `gps-run`'ınkiyle aynı `RunResult` satırıdır.
- Loglar stderr'e gider.
- Çıkış kodu:
  - `eos`, `interrupted` ya da `timeout` → **0**;
  - `error` ya da `refused` → **1**. (`gps-run`'da `refused` 3 döner.)

**Örneklerin zamanı** (v2 `session.cpp:188-284`)
- `begin`, kurulumdan **önce** alınır ve `lastSample = begin` olur.
- Döngünün her turunda `now − lastSample ≥ 250` ise bir örnek alınır ve `lastSample = now` olur. Değer 250'şer
  artırılmaz.
- Kurulum ve `play()` 250 ms'den kısa sürerse t=0'da örnek alınmaz.
- **Son örnek:** `play()`'e girmiş her çalışmada, döngüden sonra bir kez alınır. Çalışma sırasında çıkan bir `error` ya
  da `refused` olsa da alınır.
- Kurulumda düşen ya da kurulumda `refused` olan bir çalışmada hiç örnek alınmaz.

**Durdurma ve şablonlar**
- SIGINT veya SIGTERM gelince EOS gönderilir ve sonuç `interrupted` olur.
- `GPS_TEMPLATE_PATH`, `gps-run`'daki gibi kullanılır.

**Ölçümlerin anlamı** (v2 `runtime.h:59-75`, `telemetry.cpp`). Değerler aralık başına hesaplanır: her örnek, bir önceki
örnekten bu yana olanı söyler.

| Alan | Anlamı |
|---|---|
| `inputBuffers` / `outputBuffers` | Elemanın sink pad'lerinden ve src pad'lerinden geçen buffer sayısı |
| `processingMs`, `processingCycles` | Bir sink'e ilk girişten bir src'den ilk çıkışa kadar geçen süre bir çevrimdir. `processingMs`, aralıkta tamamlanan çevrimlerin ortalamasıdır; çevrim yoksa −1 |
| `pendingMs` | Hâlâ çıkış bekleyen ilk girişin yaşı. Elemanın src pad'i yoksa ya da bekleyen giriş yoksa −1 |
| `ageMs` | Yalnız canlı pipeline'da. Çıkan buffer'ın PTS'si, src pad'deki son TIME segmentiyle çalışma zamanına çevrilir; saatin çalışma zamanından farkı alınır ve bu farkların ortalaması verilir. Değilse −1 |
| `queueMs` | Elemanın `current-level-time` özelliği varsa değeri (ms); yoksa −1 |
| `qosProcessed`, `qosDropped` | QoS iletilerinden çıkan fark (aşağıdaki kurallar) |
| `dropRatePercent` | **`processed + dropped > 0` ise** `100 × dropped / (processed + dropped)`, değilse −1. "İleti geldi ama fark 0" durumu da −1 verir; sonuç asla `NaN` olmaz |

**QoS kuralları** (v2 `telemetry.cpp:121-145`)
- İleti `gst_message_parse_qos_stats` ile okunur. Biçim `GST_FORMAT_BUFFERS` değilse ya da sayılardan biri
  `G_MAXUINT64` ise ileti yok sayılır.
- İletiyi gönderen nesne, üst zincirdeki ilk plan elemanına yazılır.
- Her gönderen `GstObject*` için birikmiş sayının bir önceki değeri tutulur ve yalnız fark eklenir. Sayı geriye gittiyse
  yeni değerin kendisi eklenir.

**Canlılık ve sıra**
- Pipeline, canlı bir `GstBaseSrc` içeriyorsa ya da PLAYING'e geçerken `NO_PREROLL` dönerse canlıdır. Bu bilgi yalnız
  yanlıştan doğruya değişir.
- Elemanlar plan sırasıyla verilir. Yalnız plan elemanları listelenir; geçici uçlar listelenmez.

### 1.2 `gps-import`

```
gps-import --output <pipeline.conf> [--probe-ms N] <pipeline description>
```

**Argümanlar ve hatalar**
- `--probe-ms` 0–10000 olmalı, varsayılanı 0. Sayı değilse ya da aralık dışındaysa ileti:
  `--probe-ms must be 0–10000`.
- Şunlar kullanım metnini basar:
  - değeri olmayan bir `--probe-ms`;
  - ikinci bir açıklama metni;
  - `--` ile başlayan bilinmeyen bir argüman;
  - eksik `--output` ya da eksik açıklama.
- Kullanım metni: `gps-import --output <pipeline.conf> [--probe-ms N] <pipeline description>`.
- GStreamer başlamazsa: çıkış 2, stdout boş.
- Kullanım hatası: çıkış 2 ve `ErrorReply`.

**Çıktı ve çıkış kodları**
- Öteki her durumda stdout'a tek satır yazılır:
  `{"status":"ok"|"error","message":…,"nativeName":…,"elements":N,"links":N,"warnings":[…]}`.
- Hata durumunda sayılar 0, `nativeName` `""`, `warnings` `[]` olur.
- Çıkış kodu: başarıda 0; içe alma ya da yazma hatasında 1.

**İçe alma kuralları** (v2 `importer.cpp`)
1. **Temizleme** (`launchtext.cpp`):
   - `\` ile biten satır, sonraki satırla bir boşlukla birleştirilir.
   - Baştaki `VAR=value` atamaları atılır; ama yalnız ardından `gst-launch-1.0` / `gst-launch` geliyorsa ya da metin
     ` ! ` içeriyorsa.
   - Komuttan sonra gelen bilinen bayraklar atılır: `-v -e -q -m -t -f` (uzun adlarıyla) ve `--no-position`.
   - Sonuç boşsa ileti: `pipeline description is empty`.
   - `looksLikeLaunchText` şu metinlere "hayır" der: `[` ya da `#` ile başlayan, ya da bir `element ` veya `format=`
     satırı içeren metin (bir `.conf`).
2. **Ayrıştırma:** `gst_parse_launch` kullanılır.
   - Kurtarılabilir hata da başarısızlıktır: dönen nesne var ama `GError` da doluysa sonuç hatadır. İleti GStreamer'ındır.
   - Tek elemanlı bir açıklama (ör. `videotestsrc`) bin döndürmez; o tek eleman alınır.
   - Bin'in yalnız ilk düzeydeki elemanları dolaşılır.
3. **Özellikler:** yalnız şunları sağlayanlar alınır: hem okunabilir hem yazılabilir, `CONSTRUCT_ONLY` değil, sahibi
   `GstObject` değil ve varsayılandan farklı.
   - Metne çevirme:
     - string için `g_value_get_string`. Kaçış yapılmaz; `""` geçerli bir değerdir.
     - caps için `gst_caps_to_string`.
     - kalanlar için `gst_value_serialize`.
   - String olmayan bir değer boş metne çevrilirse uyarı eklenir: `<id>.<prop> could not be serialized`.
4. **Yoklama:** yalnız `probeMs > 0` ise ve elemanlardan birinin fabrikasında Sometimes şablonu varsa yapılır.
   - Pipeline PLAYING'e alınır. Bu başarısız olursa uyarı eklenir:
     `the short probe could not start; dynamic links may be missing`. Bus yine dinlenir.
   - Süre bitene kadar ilk ERROR ya da EOS beklenir; biri gelirse yoklama erken biter.
   - ERROR geldiyse uyarı: `probe stopped: <GError.message>` (GError yoksa `unknown GStreamer error`). Debug eki
     eklenmez.
   - Yoklamadan önce var olan elemanların özellikleri yoklamadan **önce**, yoklamada doğan elemanlarınki yoklamadan
     **sonra** okunur.
5. **Sıra ve adlar:**
   - Elemanlar topolojik sıraya konur. Aynı anda hazır olanlar GStreamer adına göre sıralanır; döngüde kalanlar sona
     eklenir.
   - Adlar bu sırayla verilir: `<fabrika>_<n>`. Fabrika adındaki harf ve rakam dışı karakterler `_` olur; `n` 0'dan
     başlar.
   - `capsfilter`'lar da katlanmadan **önce** numara alır. Örnek: `videotestsrc ! caps ! fakesink` →
     `videotestsrc_0`, `fakesink_2`, `next=3`.
   - Belgenin adı, pipeline'ın GStreamer adıdır (`nativeName`, ör. `pipeline0`).
6. **Pad'ler ve bağlar:**
   - src pad'leri ad sırasıyla dolaşılır ve şablon + sıra numarasıyla adlanır (C40).
   - Request src pad'leri sayılır. `%` içeren Request sink şablonları elemanın sink pad'lerinden sayılır (bağlardan
     değil); böylece bağsız Request pad'leri de sayıya girer.
   - Bir sink pad Request ise şablonuyla, değilse kendi adıyla adlanır.
   - İçe alınan grafiğin dışına giden bir bağ için uyarı: `<id>.<pad> links outside the imported graph`. Buradaki
     `<id>` yeni addır (5. kural).
   - Fabrikası olmayan açık bir bin hatadır: `pipeline contains an explicit bin without an element factory`.
7. **caps filtresini bağa katlama:** bir `capsfilter` şu koşulların hepsini sağlarsa katlanır:
   - tek özelliği boş olmayan `caps`'tir;
   - Request pad'i yoktur;
   - tam bir giriş bağı ve bir çıkış bağı vardır;
   - giriş bağında ne caps ne sink pad değeri vardır.

   Katlanınca filtre silinir, caps'i giriş bağına geçer ve giriş bağı çıkış bağının sink'ine bağlanır. Bu, katlanacak
   filtre kalmayana kadar tekrarlanır.
8. **Yapı kontrolü:** v2, kaydetmeden önce belgeyi `.conf` olarak bir tur yazıp okuyordu (`importer.cpp:294-295`).
   Bu tur `Graph::validate`'i çalıştırıyor ve döngülü bir açıklamayı reddediyordu: `queue name=q ! identity ! q.` →
   `status:"error"`, çıkış 1. v3 aynı reddi `model::check` ile yapar (§4.4); ileti metni v3'ündür.

## 2. Yeni ve büyüyen modüller

Seviyeler, `check_uses.py`'nin bugünkü `DEPS` bilgisinden hesaplandı. `check_uses.py` geçişli değildir: bir modül
doğrudan kullandığı her modülü kendisi yazar.

| Modül | Sır / değişiklik | Seviye | Doğrudan kullandıkları | Alt adım |
|---|---|---|---|---|
| `model.meter` (yeni) | Bir aralığın ham sayaçları (`MeterReading`), değer tipi; GStreamer'sız | L0 | — | 3a |
| `engine.api` (büyür) | Sözleşme. Eklenenler: `RunOptions::measure`, `ElementMetrics`, `MetricsSample`, `RunObserver::sample`, `RunControl::waitFor`, `RunHandle::waitUntil` (3a); `Runner::import`, `ImportOptions`, `Imported` (3b) | L2 | değişmez | 3a, 3b |
| `engine.policy` (büyür) | Eklenenler: `kStopPollMs = 20` (3a); `kMaxProbeMs = 10000`, `probeFromText`, `checkProbe` (3b) | L3 | değişmez | 3a, 3b |
| `engine.metrics` (yeni, **C19**) | Neyin ölçüldüğü: ölçülerin tanımı (ortalama, −1, oran) ve örnekleme aralığı | L3 | engine.api, model.meter | 3a |
| `gst.pipeline` (büyür, C3) | Sondalar, modülün içindeki `meter.cpp`'ye girer: pad sondaları, segment ve saat, QoS, `current-level-time` | L3 | + model.meter | 3a |
| `doc.planning` (büyür) | `planOfFile` (§3.6) | L4 | + os.files | 3a |
| `wire` (büyür) | 3a: `MetricsSample` (`type:"sample"`), `uint64`, `null` olabilen sayı, işçinin `sample` çerçevesi, `Run.measure`. 3b: `Op::Import`, `Imported`, `ImportReply` | L3 | değişmez | 3a, 3b |
| `engine.local` (büyür) | Örnekler (3a); `import` (3b) | L4 | + engine.metrics, + model.meter (3a); + gst.parse (3b) | 3a, 3b |
| `engine.supervisor` (büyür) | Örnek çerçevelerini taşır; içe alma için yeni işçi açar | L4 | değişmez | 3a, 3b |
| `gates/gps-engine-worker` (büyür) | `measure`, örnek çerçeveleri, `Op::Import`; `waitUntil` | L5 | değişmez | 3a, 3b |
| `gates/gps-monitor` (yeni) | Kapı | L5 | doc.planning, engine.api, engine.local, engine.policy, gst.base, model.plan, os.cli, os.files, wire | 3a |
| `doc.launchtext` (yeni, **C5a**) | gst-launch **komut satırının** kabuğu: satır birleştirme, ortam atamaları, komut adı, bayraklar, "bu bir launch metni mi?". GStreamer'sız; `gst.*` dışında olduğu için `check_uses`, `<gst/…>` kullanmasına izin vermez | L0 | — | 3b |
| `model.padkey` (büyür) | `sinkKeyOf(element, pad, template, presence)` eklenir: "Request ise şablonu, değilse adı". Bugün `pipeline.cpp:397`'de | L0 | — | 3b |
| `model.graph` (büyür) | `ElementNames` (bugün `templates.cpp:33-50`) ve `suffixOf` (`<ad>_<sayı>` okumak, bugün `conffile.cpp:46`) buraya taşınır; ikisi aynı kuralın iki yönü | L1 | değişmez | 3b |
| `gst.value` (büyür, C2) | `textOf(const GValue*)`, `changedProperties(GstElement*, const std::string& id, std::vector<std::string>& warnings)`, `padOrigin(GstPad*)` (şablon adı + varlık türü). `padOrigin` bugün `pipeline.cpp`'de iki kopya: src 205-211, sink 390-396 | L2 | değişmez | 3b |
| `gst.parse` (yeni, **C5b**) | GStreamer'ın ayrıştırıcısının bir açıklamayı nasıl kurduğu ve kurulanın nasıl geri okunduğu | L3 | doc.launchtext, gst.base, gst.value, model.graph, model.padkey, model.plan | 3b |
| `doc.importing` (yeni, **C48**) | İçe alınan pipeline'ın belgeye çevrilmesi: caps filtresi katlama, Request sayıları, belge başlığı | L2 | model.graph, model.padkey, model.plan | 3b |
| `os.files` (büyür) | `writeFileAtomic` (§4.5) | L0 | — | 3b |
| `gates/gps-import` (yeni) | Kapı | L5 | doc.conffile, doc.importing, engine.api, engine.local, engine.policy, gst.base, os.cli, os.files, wire | 3b |

**Rehberden ayrılan noktalar** (bkz. karar kaydı):
- C5 ikiye bölünür. Kabuk metni `doc.launchtext`'e gider; GUI onu GStreamer'a bağlanmadan kullanır.
- `gst.parse` `gst.pipeline`'ı kullanmaz: yoklamada, ayrıştırıcının kurduğu pipeline'ın kendisi oynatılır.
- `MeterReading`, `model.meter`'de durur. Böylece saf hesap olan `engine.metrics` GStreamer'a bağlanmaz ve L3'te kalır
  (Carbon #8).

## 3. 3a — İzleme (`gps-monitor`)

### 3.1 `engine.api`

```cpp
struct RunOptions {
    long timeoutMs = 0;
    bool measure = false;   // true: the observer hears MetricsSample; false: no probe is installed (no cost)
};
struct ElementMetrics {     // one plan element over one interval; negative = unknown
    std::string element;
    double ageMs = -1, queueMs = -1, processingMs = -1, pendingMs = -1, dropRatePercent = -1;
    std::uint64_t processingCycles = 0, qosProcessed = 0, qosDropped = 0, inputBuffers = 0, outputBuffers = 0;
};
struct MetricsSample { double elapsedMs = 0; std::vector<ElementMetrics> elements; };

class RunObserver { …
    virtual void sample(const MetricsSample&) {}     // default: not interested
};
class RunControl { …
    virtual bool waitFor(long ms) = 0;               // true when the run has ended within ms
};
class RunHandle { …
    // Waits for the end, calling stop() once, the first time shouldStop() is true; looks every pollMs.
    RunResult waitUntil(const std::function<bool()>& shouldStop, long pollMs);
};
```
- **`sample`'ın boş varsayılanı:** örnek istemeyen gözlemciler (`gps-run`, testler) değişmez.
- **`waitUntil`** (Carbon #1):
  - `while (!control_->waitFor(pollMs))` döngüsüyle bekler.
  - `pollMs`'i çağıran verir (`policy::kStopPollMs`); böylece `engine.api`'de zaman sabiti olmaz.
  - Döngüden sonra `control_->wait()` çağrılır. Bu, iş parçacığının `join`'inin `waitUntil` dönmeden yapıldığını
    garanti eder.
- **`waitFor`'un uygulamaları:** `LocalRun::waitFor`, `finished_` bayrağına bir koşul değişkeniyle bakar;
  `SupervisorRun::waitFor` de aynısını yapar.
- **Tek sahibe inen döngü:** `gps-run`, `gps-monitor` ve `gps-engine-worker` (bugün `gps-run/main.cpp:95-101` ve
  `gps-engine-worker/main.cpp:56-62`) bu yöntemi kullanır.

### 3.2 `gst.pipeline`: sondalar (`meter.cpp`)

```cpp
// model/meter/meter.h – raw counters of one plan element since the last read
struct MeterReading {
    std::string element;
    std::uint64_t in = 0, out = 0, ageCount = 0, cycles = 0, qosProcessed = 0, qosDropped = 0;
    std::int64_t ageTotalUs = 0, processingTotalUs = 0;
    double pendingMs = -1, queueMs = -1;
};
```

**Sondaları takmak**
- `Options::meter = true` ise `create()`, her plan elemanının o an var olan **bütün** pad'lerine (src ve sink) sonda
  takar. `pad-added` ile sonradan gelen src **ve sink** pad'lerine de takar.
- Sondalar buffer'ları ve aşağı akan olayları dinler. Aynı `GstPad*`'e ikinci bir sonda takılmaz.
- Bugün `onPadAdded` yalnız src pad'leri işliyor (`pipeline.cpp:199-200`). Ölçüm için sink pad'leri de yakalanır
  (Carbon #3).

**QoS iletileri**
- Ölçüm açıkken `pollBus` QoS iletilerini de alır ve sondaya verir.
- Bir QoS iletisinden sonra beklemeden hemen `nullopt` döner. Çocuğun `ASYNC_DONE`'ında da böyle yapıyor
  (`pipeline.cpp:579`).
- Böylece yoğun bir düşme sırasında 250 ms'lik örnek ve durdurma aksamaz.
- İletinin hangi plan elemanına ait olduğu, mevcut `planElementOf` ile bulunur.

**Canlılık**
- `Impl::live`, `std::atomic<bool>` olur.
- Değeri yalnız iki durumda yanlıştan doğruya döner: `create()` canlı bir `GstBaseSrc` bulursa ya da `play()`
  `NO_PREROLL` alırsa.
- Atomik olması gerekir: `play()` dönmeden akış iş parçacıkları başlar ve sondalar bayrağı okur.

**Okuma**
- `std::vector<model::MeterReading> LivePipeline::readMeter()` sayaçları okur ve sıfırlar. Plan sırasıyla döner; ölçüm
  kapalıysa boştur.
- Her iş parçacığından çağrılabilir.

**İş parçacığı güvenliği**
- Sayaçlar atomiktir.
- Bir gönderenin QoS geçmişi ve sonda listesi ayrı kilitlerle korunur (v2'deki gibi).

**Kapatma sırası** (Carbon #3)
1. `stop()` önce `NULL`'a geçer; bu, akış iş parçacıkları bitene kadar bekler.
2. Sonra `pad-added` bağlantısı kesilir.
3. Sondaların sökülmesi ve verilerinin bırakılması `~Impl()`'de olur.

Bu sıranın nedeni şu: `gst_pad_remove_probe`, o anda çalışmakta olan bir geri çağrının bitmesini beklemez.

### 3.3 `engine.metrics` (C19)

```cpp
constexpr long kSampleEveryMs = 250;   // v2 session.cpp:217
engine::MetricsSample sampleOf(const std::vector<model::MeterReading>&, double elapsedMs);
```
Bu fonksiyon saf bir hesaptır:
- `processingMs = processingTotalUs / cycles / 1000`; `cycles` 0 ise −1.
- `ageMs` aynı yolla hesaplanır.
- `dropRatePercent` §1.1'deki kurala göre hesaplanır.
- `pendingMs` ve `queueMs` olduğu gibi geçer.

### 3.4 `engine.local::run`

- `begin` kurulumdan önce alınır (bugün de öyle) ve `lastSample = begin` olur.
- `options.measure` açıksa pipeline `Options::meter = true` ile kurulur.
- Her turda `since(lastSample) ≥ kSampleEveryMs` ise şu çağrılır:
  `observer->sample(sampleOf(pipe.readMeter(), since(begin)))`. Ardından `lastSample = now` olur.
- **Son örnek:** `play()`'e girmiş bir çalışmada döngüden sonra gönderilir. Sıra şudur: son kontroller (`checkMissing`)
  ve `pipe.stop()` bundan sonra gelir. Sonuç `error` ya da `refused` olsa da son örnek gönderilir.
- Örnekler, logları da duyuran çalıştırma iş parçacığında gelir. Her örnekten önce birikmiş loglar boşaltılır. Bütün
  örnekler `finished`'ten önce gelir.

### 3.5 Yalıtım: `wire`, işçi, `engine.supervisor`

**`wire`** (Carbon #9)
- `std::uint64_t` okuma ve yazma eklenir.
- `optional(key, double)` eklenir: negatif değer `null` yazılır, `null` −1 okunur.
- `constant(key, value)` eklenir: değer yazılır ama saklanmaz. Okurken eşleşmezse satır "başka bir ileti" sayılır.
- `toJson(MetricsSample)`, `{"type":"sample",…}` biçimini üretir; `gps-monitor` bunu basar.
- `sampleLine(MetricsSample)`, işçinin `{"sample":<aynı nesne>}` çerçevesini yazar.
- `Frame` üç şey kazanır:
  - `Kind::Sample`;
  - `Frame::read<T>`, `Result`'tan başka `Sample` çerçevesinden de okuyabilir;
  - `static Frame log(std::string)`: ham stderr ve JSON olmayan satırlar için.
- `Request` (Run) isteğine `measure` alanı eklenir.

**İşçi**
- `measure` açıksa gözlemcisi her örnek için bir `sampleLine` yazar.
- Bekleme döngüsü `waitUntil(ended, kStopPollMs)` olur.

**`engine.supervisor`**
- `Worker::ask`'taki `log(const std::string&)` parametresi `progress(const Frame&)` olur.
- Ham stderr satırları (`worker.cpp:183`, `194-195`) `Frame::log` ile aynı yoldan geçer.
- `validate`, log çerçevelerini `ValidateOptions::log`'a çevirir.
- `SupervisorRun` log çerçevelerini `observer->log`'a, örnek çerçevelerini `observer->sample`'a çevirir.
- Örnekler seyreltilmez. İşçi çökerse o ana kadar gelen örnekler gözlemcide kalır.

### 3.6 `gps-monitor` kapısı ve `planOfFile`

```cpp
// doc.planning: reads the file, then planOfConf with the file's folder; errors without a path prefix
std::variant<model::Plan, std::string> planOfFile(const std::string& path, const std::vector<std::string>& libraries);
```

**`planOfFile`'ın davranışı**
- Okuma hatasında ileti `cannot read <path>` olur; öteki hatalarda `planOfConf`'un iletisi aynen döner.
- `libraries` kapıdan gelir. `GPS_TEMPLATE_PATH`'i kapı okur; `doc.planning` ortam değişkeni okumaz (anayasa kural 8).
- `gps-run` ve `gps-update` iletinin başına `<path>: ` ekler; bugünkü metinleri değişmez. `gps-monitor` ön ek koymaz.

**`gps-monitor`'ın akışı**
1. GStreamer'ı başlatır.
2. Argümanları §1.1'e göre okur; süreyi `policy::timeoutFromText` ile alır.
3. `planOfFile` ile planı alır; hata olursa 2 ile çıkar.
4. `LocalEngine` ile `measure = true` bir çalıştırma başlatır. Gözlemci örnekleri stdout'a, logları stderr'e yazar.
5. `waitUntil(os::stopRequested, kStopPollMs)` ile bekler.
6. Sonucu yazar ve §1.1'e göre çıkar.

### 3.7 Testler (3a)

| Test | Ne |
|---|---|
| `gst/pipeline/tests/meter_test` | (1) `videotestsrc num-buffers=10 ! identity ! fakesink`: src çıkışı 10, identity'nin girişi ve çıkışı 10, fakesink girişi 10, identity'de en az bir çevrim. (2) Bir `queue`'da `queueMs ≥ 0`. (3) `is-live=true` iken bir okumada `ageCount > 0`. (4) **Gerçek QoS:** `examples/monitoring/03-qos-drops.conf`'daki zincir (`videotestsrc is-live=true ! queue ! identity sleep-time=80000 ! fakesink sync=true qos=true max-lateness=1000000`); 2 s içinde bir elemanda `qosProcessed + qosDropped > 0`. (5) `meter = false` iken `readMeter()` boş |
| `engine/metrics/tests/metrics_test` | Ortalamalar; −1 değerleri; oran: 8 işlenen + 2 düşen → %20; 0 + 0 → −1 (NaN değil) |
| motor sözleşmesi `metricsCases` | İki motorda da: (1) `measure=true` → en az bir örnek, örneklerin toplam src çıkışı 10, hepsi `finished`'ten önce. (2) `measure=false` → hiç örnek yok. (3) Çalışırken `refused` olan bir plan yine son örneği verir |
| `supervisor_test` | Bir işçi bir örnek çerçevesi yazıp çöker: gözlemci örneği almıştır ve sonuç "crashed" olur (mevcut `crash.sh` tarzı bir betikle) |
| `cli_monitor_test.py` (v2, katı) | Değişmeden geçer |
| `cli_monitor_extra_test.py` | Örnek satırında 11 anahtar ve `null` değerler; SIGTERM → son satır `interrupted`, çıkış 0; `refused` → 1; bozuk `.conf` → 2 + `ErrorReply`, ileti ön eksiz; şablonlu bir `.conf`; `fakesink dump=true` stdout'u kirletmez (her satır JSON) |

## 4. 3b — İçe alma (`gps-import`)

### 4.1 `doc.launchtext` (C5a, L0)

```cpp
std::string normalizeLaunch(const std::string& text);   // v2 normalizeLaunchText (§1.2/1)
bool looksLikeLaunch(const std::string& text);          // v2 looksLikeLaunchText (GUI paste, step 7)
```
v2 `launchtext.cpp` aynen taşınır. Testleri v2 `pipeline_test.cpp`'nin launchtext bölümünden gelir.

### 4.2 `gst.parse` (C5b)

```cpp
using RequestCounts = std::map<std::string, std::map<std::string, int>>;  // element -> Request sink template -> count
struct Parsed {
    std::string nativeName;
    model::Plan plan;          // document names (§1.2/5), topological order
    RequestCounts requestSink;
    int next = 0;              // the number new names continue from
    std::vector<std::string> warnings;
};
std::variant<Parsed, std::string> parseLaunch(const std::string& text, int probeMs);
```

**Akış**
1. `doc::normalizeLaunch` metni temizler.
2. `gst_parse_launch` pipeline'ı kurar (§1.2/2).
3. Gerekirse yoklama yapılır (§1.2/4).
4. Elemanlar sıralanır ve `model::ElementNames` ile **belge adları** verilir (§1.2/5).
5. Özellikler ve pad'ler okunur (§1.2/3 ve 6).
6. Her durumda pipeline `NULL`'a alınır ve bırakılır.

**Neden belge adları** (Carbon #2)
- GStreamer adları (`my-tee`, `cam.0`) `model::check`'in ad kuralına (`[A-Za-z0-9_]`) uymaz.
- Noktalı bir ad, `wire`'ın pad anahtarını yanlış böler (`wire.cpp:166-170`, ilk noktadan böler).
- v2'nin "links outside" uyarısı yeni adı yazar. Adlar okumadan önce verilirse uyarı metni de v2'deki gibi çıkar.
- Ad kuralının sahibi `model.graph`'tır; `gst.parse` yalnız onu kullanır.

**Pad'lerin adlanması**
- src pad'leri `gst::padOrigin` ve `model::srcKeyOf` ile, sink pad'leri `model::sinkKeyOf` ile adlanır.
- `gst.pipeline` de aynı iki işlevi kullanmaya geçer; kendi iki kopyası silinir.

### 4.3 `doc.importing` (C48)

```cpp
model::Graph graphOf(const model::Plan& plan, const RequestCounts& requestSink, const std::string& nativeName, int next);
```
(`RequestCounts` buradaki tip adıdır; `engine.api`'deki `Imported` de aynı şekli taşır.)
- Elemanları, bağları, `requestSrc` ve `requestSink` sayılarını belgeye kopyalar.
- caps filtresini bağa katlar (§1.2/7).
- Başlığa adı (`nativeName`) ve `next` değerini yazar.
- GStreamer'ı bilmez. Ad da vermez: adlar zaten belge adıdır.

### 4.4 Motor: `Runner::import`

```cpp
struct ImportOptions { int probeMs = 0; };
struct Imported {
    std::string nativeName;
    model::Plan plan;
    std::map<std::string, std::map<std::string, int>> requestSink;
    int next = 0;
    std::vector<std::string> warnings;
};
virtual std::variant<Imported, std::string> import(const std::string& launchText, const ImportOptions&) = 0;
```
- **Süre denetimi:** iki motor da önce `policy::checkProbe(probeMs)` çağırır. Aralık dışındaki bir değer, işçi açılmadan
  hata olarak döner (v2 `importer.cpp:233`). Negatif bir değer gözcüyü kapatamaz.
- **`engine.local`:**
  1. `gst::parseLaunch`'ı çağırır.
  2. Ardından `model::check(plan)` uygular. Döngü ya da başka bir yapı hatası, `import`'un hata metni olarak döner
    (§1.2/8). Böylece motorun döndürdüğü her `Plan` geçerli bir plandır.
- **`engine.supervisor`:** her içe alma için **yeni bir işçi** açar ve yanıttan sonra bitirir.
  - Çalıştırmada olduğu gibi, bir içe alma ne başka bir içe almaya ne de doğrulamaya dokunur.
  - Gözcü süresi `probeMs + kQueryTimeoutMs`'tir.
- **`wire`:** `Op::Import` eklenir; açıklama `text`'te, `probeMs` `timeoutMs`'te taşınır. Yanıt `Imported` olarak gelir;
  plan, 2d'deki `Plan` okuyucu ve yazıcısıyla taşınır.

### 4.5 `gps-import` kapısı ve `writeFileAtomic`

```cpp
// os.files: writes text to path as one step; nullopt on success, otherwise why
std::optional<std::string> writeFileAtomic(const std::string& path, const std::string& text);
```

**`writeFileAtomic`'in güvenceleri** (v2 `pipeline/files/files.cpp`'deki gibi)
- Gerekiyorsa üst klasörleri oluşturur (`real_tools_test` buna dayanır).
- Geçici dosyayı **hedefin kendi klasöründe** açar (farklı bir dosya sisteminde `EXDEV` hatası olmasın).
- Önce dosyayı, sonra klasörü `fsync` eder ve `rename` ile yerine koyar.
- Hedef bir sembolik bağsa bağın gösterdiği dosyayı değiştirir.
- Var olan dosyanın izinlerini korur.

**Kapının akışı**
1. Argümanları §1.2'ye göre okur; süreyi `policy::probeFromText` ile alır.
2. `LocalEngine::import` çağırır.
3. `doc::graphOf` ile belgeyi kurar.
4. `doc::writeConf` ve `os::writeFileAtomic` ile dosyaya yazar.
5. `wire::toJson(ImportReply)` ile yanıt satırını yazar. `elements` ve `links` sayıları, katlamadan **sonraki**
   belgeye göredir.

Yazma hatasında yanıt `status:"error"` olur, ileti `writeFileAtomic`'inkidir ve çıkış 1'dir.

### 4.6 Testler (3b)

| Test | Ne |
|---|---|
| `doc/launchtext/tests` | v2 `pipeline_test.cpp`'deki launchtext durumları; `.conf` ve yorum satırının reddi |
| `gst/parse/tests/parse_test` | v2 `import_test.cpp`'deki altı durum: özellikler, tee'nin iki Request pad'i, `decodebin`'in yoklamada gelen pad'i, ayrıştırıcı hatası, çok satırlı metin, `flvmux.audio`. Yeniler: tek elemanlı açıklama; boşluk içeren bir string (`location`) kaçışsız kalır; `name=my-tee` olsa da adlar belge adıdır; bağsız bir Request sink sayılır |
| `doc/importing/tests` | caps filtresi katlama (zincirde iki filtre dahil), `requestSink`, başlık, `next` |
| `os/files/tests` | `writeFileAtomic`: üst klasör oluşturma, üzerine yazma, sembolik bağ, hata metni |
| motor sözleşmesi `importCases` | İki motorda da: başarılı içe alma; içe alınan plan `validate` ile `Ok` ve tam (v2'deki "update ok" kontrolleri); hata metni; döngülü açıklama → hata; `probeMs = -1` → hata; altı kaynaklı mikserde `compositor.sink_%u` bağları sırayla |
| `supervisor_test` | Çöken bir içe alma işçisi bir sonraki doğrulamayı etkilemez |
| `cli_import_test.py` (v2, katı) | Değişmeden geçer |
| `cli_import_extra_test.py` | Uyarılar `warnings`'e geçer; kullanım hataları (çıkış 2) ve metinleri; yazılamayan çıktı yolu → `error`, çıkış 1; yazılan dosyayı `gps-run` çalıştırabilir |

## 5. Süreç tablosuna eklenenler (rehber §7)

| İş | Süreç | Neden |
|---|---|---|
| İçe alma (`import`) | Her seferinde yeni bir işçi; yanıttan sonra biter | Yabancı bir açıklamanın yüklediği eklenti çökebilir ya da kilitlenebilir; içe almalar seyrek |
| İzleme | Çalıştırmanın kendi işçisi; örnekler çerçeve olarak akar | Yeni bir süreç ömrü değil |

## 6. Derleme ve rehberin güncellenmesi

- `v3/CMakeLists.txt` yeni klasörleri ekler:
  - 3a: `model/meter`, `engine/metrics`, `gates/gps-monitor`;
  - 3b: `doc/launchtext`, `gst/parse`, `doc/importing`, `gates/gps-import`.
- 3a sonunda modül sayısı 29 olur ve `check_uses` 0 sorun verir. `cli_run`, `cli_update`, `cli_inspect` ve `plugin`
  testleri yeşil kalır.
- 3b sonunda modül sayısı 33 olur.
- `module-guide.md` her alt adımın sonunda güncellenir:
  - §2 sır tablosu: C5 → C5a ve C5b, yeni C48 ve C19'un yeri;
  - §6 uses listesi: `gst.parse` artık `gst.pipeline`'ı kullanmıyor;
  - §7 süreç tablosu: bu belgenin §5'i;
  - `Runner::import`'un imzası.
- Kod bittikten sonra bu belgeye "farklar" bölümü eklenir (2. adımdaki §12–§16 gibi).

## 7. Karar kaydı (3. adım)

| # | Karar | Neden |
|---|---|---|
| 1 | `gps-monitor` ve `gps-import` v2 sözleşmesini aynen korur; çıkış kodları ve ileti önekleri `gps-run`'dan farklı olsa da | GUI, MCP ve betikler buna dayanıyor |
| 2 | İki zayıf v2 testi katı bir sarmalayıcıyla koşar; ek testler eksik maddeleri dener | Test değişmeden kalır, başarısızlığı görünür olur (Carbon #4) |
| 3 | Sondalar `gst.pipeline`'da, ham sayaçlar `model.meter`'de, ölçünün tanımı `engine.metrics`'te | Duymak ile raporlamak ayrı sırlar; hesap GStreamer'sız ve L3'te kalır |
| 4 | `RunObserver::sample` boş varsayılanlıdır | Örnek istemeyen gözlemciler değişmez |
| 5 | `measure=false` iken sonda takılmaz | `gps-run`'ın maliyeti değişmez |
| 6 | `RunControl::waitFor` ve `RunHandle::waitUntil(stop, pollMs)` eklenir; aralık `engine.policy`'den gelir | Üç kapıdaki aynı döngü tek sahibe iner; sözleşmede zaman sabiti olmaz (Carbon #1) |
| 7 | Sonda verisi `NULL`'dan sonra, `~Impl`'de bırakılır; `live` atomiktir; sink pad'leri de yakalanır | Bırakılmış belleğe erişim, veri yarışı ve eksik sayım önlenir (Carbon #3) |
| 8 | C5 bölünür: `doc.launchtext` + `gst.parse` | Farklı değişme nedenleri; GUI GStreamer'sız kullanır; `gst.*` istisnası `doc.launchtext`'e uzanmaz |
| 9 | `gst.parse` belge adlarını `model::ElementNames` ile kendisi verir; `Imported` `requestSink` ve `next` taşır | Ad kuralı, `wire` ve v2 uyarı metni (Carbon #2); bağsız Request pad'leri |
| 10 | `engine.local::import`, sonucu döndürmeden önce `model::check` uygular | v2 döngüyü reddediyordu; motor geçersiz bir plan döndürmez |
| 11 | Her içe alma için yeni bir işçi; `probeMs` iki motorda da önceden denetlenir | Yalıtım; gözcü kapatılamaz |
| 12 | `ElementNames` ve `suffixOf` `model.graph`'ta, `padOrigin` `gst.value`'da, `sinkKeyOf` `model.padkey`'de toplanır | Her kuralın tek sahibi olur (DRY) |
| 13 | `planOfFile`'ın iletisi ön eksizdir; ön eki kapı ekler | v2'deki `gps-monitor` / `gps-run` farkı korunur |
| 14 | `gps-monitor` `name=value` almaz | v2 sözleşmesi; ileride eklemek bir şeyi bozmaz |
| 15 | `pollBus` bir QoS iletisinden sonra hemen döner | Yoğun QoS akışı örneklemeyi ve durdurmayı aksatmaz |

## 8. Bilinen boşluklar

1. **Bekleme süresi (`pendingMs`):** son örnek, EOS'tan sonra bekleyen eski bir girişi gösterebilir. v2 de aynı
   durumu taşıyor; olduğu gibi bırakıldı.
2. **Yaş ölçümünün (`ageMs`) maliyeti:** her buffer'da saat bir kez alınıp bırakılıyor (ref/unref). Bu v2'nin
   maliyeti; değiştirmek ölçümü de değiştirir.
3. **Döngülü açıklamanın ileti metni:** v2'den farklı; v3'te metin `model::check`'ten geliyor. Hiçbir v2 kullanıcısı bu
   metni ayrıştırmıyor, yalnız gösteriyor.
4. **QoS testi:** `meter_test` (4) gerçek bir zamanlamaya dayanıyor. Bu yüzden eşiği gevşek: 2 s içinde en az bir QoS
   sayısı görülmesi yeterli.
5. **İçe almada kalanlar:** src pad'lerine ve bağsız sink pad'lerine yazılan değerler alınmaz; plan ve belge bunları
   taşımıyor. Elemanın kendi ürettiği değerler de belgeye girer (`audiotestsrc blocksize`,
   `mp4mux faststart-file=/tmp/qtmux-…`): kimin yazdığı GStreamer'dan öğrenilemez, fazladan yazmak kaybetmekten iyidir.

## 9. Carbon incelemesinin işlenişi

| Carbon | Önem | İşlenişi |
|---|---|---|
| #1 `waitUntil` `RunControl` ile yapılamıyor; zaman sabiti sözleşmeye giriyor | BLOCKER | `RunControl::waitFor` eklendi; `pollMs`'i çağıran veriyor; üçüncü kopya (işçi) de kapsandı (§3.1, karar 6) |
| #2 GStreamer adlı `Plan`: ad kuralı, `wire`, döngü, uyarı metni, `requestSink` | BLOCKER | Belge adları `gst.parse`'ta veriliyor; `model::check` uygulanıyor; `requestSink` ve `next` taşınıyor (§4.2, §4.4, kararlar 9–10) |
| #3 Sonda kapatma sırası, `live` yarışı, sink pad'leri | BLOCKER | §3.2, karar 7 |
| #4 İki v2 testi başarısızlıkta 0 ile çıkıyor | BLOCKER | Katı sarmalayıcı ve ek testler (§0, §3.7, §4.6) |
| #5 `NaN` oranı, QoS kuralları | FIX | §1.1'de oran ve QoS kuralları; `metrics_test`'te 0+0 durumu |
| #6 String özelliği, `changedProperties`'in imzası | FIX | §1.2/3, §2 |
| #7 İleti ön eki, `gst_init`, örnek zamanı, ayrıştırıcının uç durumları | FIX | §1.1, §1.2/2-5, §3.4, §3.6 |
| #8 Seviyeler, `DEPS`, `gst.launchtext` istisnası | FIX | `model.meter`, `doc.launchtext` ve düzeltilmiş `DEPS` (§2) |
| #9 `ImportReply`, `wire` eksikleri, `Frame::log`, `probeMs`, QoS'un bus'ı tıkaması | FIX | §3.5, §4.4, §4.5, karar 15 |
| #10 QoS test edilebilir; kullanıcı davranışları testsiz | FIX | `meter_test` (4), `cli_*_extra_test`, `supervisor_test`, mikser durumu |
| #11 `writeFileAtomic`, `planOfFile`, rehber, CMake | FIX | §3.6, §4.5, §6 |
| #12 DRY artıkları (`padOrigin` iki kopya, işçi döngüsü, `suffixOf`) | NIT | §2, karar 12 |
| #13 Kullanım metinleri, `looksLike` kuralları | NIT | §1.1, §1.2 |

## 10. 3a kodu ile tanım arasındaki farklar

1. **Sonda verisi ve `live` (§3.2):** ikisi de yeni `Meter` sınıfında (`gst/pipeline/meter.{h,cpp}`, modülün iç parçası).
   `Impl::live` değişmedi. Onu doğrulama da kullanıyor (`isLive()`); canlı kaynak taramasını oraya eklemek
   doğrulamanın bitiş kararını değiştirirdi.
2. **`waitFor` (§3.1):** koşul değişkeni yerine iki motor da `std::async` + `std::shared_future` kullanır. İş parçacığı,
   `join` kilidi ve sonuç alanı tek üyeye indi.
3. **`Worker::ask` (§3.5):** `progress(const Frame&)` yerine mevcut `log`'un yanına isteğe bağlı bir `sample` geri çağrısı
   geldi. Öteki çağıranlar değişmedi; `Frame::log` gerekmedi.
4. **`wire` `constant` (§3.5):** yalnız yazılır. `type:"sample"` satırını v3'te geri okuyan yok; işçi `{"sample":…}` yazar.
5. **`model.meter`'in sırrı C49** oldu (C48, `doc.importing`'in).
6. **Sözleşmede dördüncü durum:** canlı bir çalışma 900 ms'de en az üç örnek verir, zamanları artar, en az birinde
   `ageMs` bilinir.
7. **Sayım sınırı (v2 ile aynı):** sondalar buffer **listelerini** saymaz; listeyle iten bir elemanın (ör. bazı RTP
   paketleyiciler) `outputBuffers`'ı düşük görünebilir.

**Doğrulama:** 28/28 test; `check_uses` 29 modül, 0 sorun; ölçüm testleri 10 kez art arda geçti; `meter_test`, `local_test` ve
`gps-monitor` AddressSanitizer altında temiz. Kurulu v2 `gps-monitor` ile yan yana (`examples/monitoring/01`, `03`): aynı
örnek sayısı, aynı buffer ve QoS sayıları, yaş ve işlem süreleri 1 ms içinde.

## 11. 3b kodu ile tanım arasındaki farklar

1. **Tek değer tipi (§4.2–§4.4):** `gst.parse`'ın `Parsed`'ı, motorun `Imported`'ı ve `graphOf`'un dört argümanı aynı beş
   alandı. Hepsi `model::Imported` oldu (`model.plan`); kopyalama kalmadı.
2. **`ImportOptions` yok:** tek alanı vardı; `import(text, probeMs)` yeter.
3. **`changedProperties` `id` almaz (§2):** özellikler yoklamadan önce, yani belge adları verilmeden önce okunur. Uyarı,
   v2'deki gibi GStreamer adını yazar.
4. **`gst::textOf` yok:** `gst.value`'nun içindeki `valueText` caps'i de tanıdı; dışarıdan isteyen yok.
5. **`supervisor` `askFresh`:** `pluginFile` ve `import` aynı "tek soruluk işçi" işlevini kullanır.
6. **Parantezli bin (`a ! ( b ) ! c`) artık hatadır.** v2'nin hata cümlesi hiç çalışmıyordu (bu bin'in bir fabrikası
   vardır: `bin`); içindekiler sessizce kayboluyor, yerine boş bir `bin` elemanı yazılıyordu. Bütün açıklamayı saran
   parantez (`( a ! b )`) ise v2'deki gibi içeriğiyle alınır.
7. **Kendisi bir bin olan tek eleman** (`decodebin`, `playbin`) kendisi olarak alınır. v2 onun iç elemanlarını alıyordu.
8. **`--probe-ms ""`** bir sayı değildir, reddedilir (v2 0 sayıyordu).

**Doğrulama:** 34/34 test; `check_uses` 33 modül, 0 sorun; içe alma testleri 8 kez art arda geçti; `parse_test`, `local_test` ve
`files_test` AddressSanitizer altında temiz. Kurulu v2 `gps-import` ile 21 açıklama karşılaştırıldı (çıkış kodu, yanıt satırı,
yazılan dosya): 19'u bayt bayt aynı. İki fark: `mp4mux`'un rastgele geçici dosya yolu (§8/5) ve döngü iletisi (§8/3). (§12'den sonra 18'i.)

## 12. İçe almanın sessiz kayıpları (3b'den sonra düzeltildi)

v2'de üç değer kullanıcıya hiçbir şey söylenmeden kayboluyordu; v3 artık üçünü de belgeye yazar:

| Açıklama | v2'de | Neden | v3'te |
|---|---|---|---|
| `fakesink sync=true` | Kaybolur, pipeline senkronsuz çalışır | Bildirilen varsayılan `true`, elemanın gerçek başlangıcı `false` | `prop.sync=true` |
| `compositor sink_0::xpos=100` | Kaybolur, mikser yerleşimi bozulur | Pad değerleri okunmuyordu | `padprop.xpos=100` |
| `… ! mix.sink_1 … ! mix.sink_0` | Katman sırası ters döner | `zorder`, pad'lerin istenme sırasından gelir | `padprop.zorder` |

- **Kural (`gst.value::changedProperties`):** bir değer, aynı yoldan yeni yaratılmış bir elemanınkinden ya da pad'inkinden
  farklıysa yazılır. Eleman için bildirilen varsayılandan farklı olması da yeter (v2'nin kuralı); böylece
  `fakesink sync=false` de belgede açıkça durur. Yeni elemanda da boş olan bir metin ise yazılmaz (6b'den sonra):
  `nvv4l2h264enc`'in boş `constqp`'sini geri yazmak motoru çökertiyordu.
- **Karşılaştırma örneği (`gst.parse`'taki `Fresh`):** yeni pad'ler, planın bağlarının isteyeceği sırayla istenir. Bu
  yüzden sıradan bir mikserin `zorder`'ları belgeye girmez, yalnız yeniden kurulunca değişecek olanlar girer.
- Nesne tipli değerlerin metni yoktur. v2 bunları geri okunamayan bir metin olarak yazıyordu; v3 uyarı verir.

**Doğrulama:** 34/34 test. §11'deki 21 açıklamanın 18'i v2 ile bayt bayt aynı; yeni fark, beklenen `padprop.xpos=100`.
