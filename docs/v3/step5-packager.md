# v3 Adım 5 — Paketleyici

> Durum: bitti (5a §12, 5b §13, 5c §14). Carbon incelemesi işlendi (§11).
> Rehber: `module-guide.md` §1 (3. aslan), §2 (C32, C33), §6, §9'daki 5. adım satırı. Önceki adım: `step4-element-workshop.md`.
> v2 kaynakları: `studio/export/`, `studio/pipelineexport/`, `sdk/runtime/`, `studio/agents/tools/export/`,
> `studio/tests/application_test.cpp` (152–218, 418–432).

## 0. Sınır ve kabul testleri

Paketleyici, bir `.conf`'u başka programların yükleyebileceği **tek bir `.so`'ya** çevirir. Aynı dosyanın iki yüzü vardır:

1. **C modülü:** ev sahibi program `sdk/runtime` ile açar (`gps::runtime::Pipeline::open`), başlatır, parametre değiştirir, kare verir ve alır.
2. **GStreamer elemanı:** `gst-launch-1.0 demo`; boş pad'leri elemanın pad'leri, parametreleri özellikleridir.

v2'de bunu yalnız GUI ve MCP yapıyordu; CLI'sı yoktu.

| Alt adım | Ortaya çıkan | Kabul testleri |
|---|---|---|
| 5a Motor hazırlığı | Canlı pipeline'a kare verme/alma, parametre, duraklatma; `BinHost`'ta giriş pad'leri; `engine.verdict` | `pipeline_test` ve yeni `frames_test`; v2'nin `plugin_test.py`'si değişmeden |
| 5b Paketin içi | `ship.manifest`, `ship.module` | `manifest_test`; elle yazılmış bir paketi `sdk/runtime` ile açan `module_test` |
| 5c Paketleme | `ship.package`, paket kiti, `gps-ship` | v2 `pipelineCompilerProducesDualPersonalitySharedLibrary` ve `sharedLibPipelineExporterInterface` durumları; `cli_ship_test.py` (§6.3) |

**Kapsam dışı**

| v2'de var | Ne zaman | Neden |
|---|---|---|
| `export_pipeline_so`, `generate_host_integration_prompt` (MCP) | 6 | Yüz |
| Dışa aktarma penceresi; addan modül adı önerme (`ModuleName::sanitize`) | 7 | Yüz |
| `install` kuralları ve `.deb` | son adım | v3'ün hiçbir programının henüz kurulum kuralı yok; kit (§2.2) bir klasör olduğu için kopyalamak yetecek |

## 1. v2 sözleşmeleri

### 1.1 Korunanlar

- **Ad:** `[a-z][a-z0-9_]*`. İletiler: `Module name cannot be empty.` / `Module name must start with a lowercase letter and
  contain only lowercase letters, digits, and underscores.`
- **Boş pipeline, boş klasör:** `Cannot export an empty pipeline.` / `Output directory cannot be empty.`
- **Çıktı klasörü:** `lib<ad>.so`, `INTEGRATION.md`, `example_host.cpp`, `include/gps_runtime/{abi.h,pipeline.hpp}`,
  `src/pipeline.cpp`, `plugins/` (pipeline'ın kullandığı özel eleman modülleri).
- **Sürüm** varsayılanı `0.1.0`; açıklama varsayılanı `Compiled GstPipeStudio pipeline: <ad>` (GStreamer açıklamasız elemanı kabul etmez).
- **ABI v1** (`sdk/runtime/include/gps_runtime/abi.h`): tek harfi değişmez. `sdk/runtime`'a dokunulmaz.
- **Portlar:** bağlanmamış Always sink pad'i → giriş (`push_frame`); bağlanmamış Always src pad'i → çıkış (kare geri çağrısı).
  Adı `<eleman>_<pad>`.
- **Giriş** `appsrc` (`gps_appsrc_<port>`; `format=time`, `is-live=false`), **çıkış** `fakesink` (`gps_fakesink_<port>`;
  `signal-handoffs=true`, `sync=false`). `gst_bin_get_by_name` ile arayan bir ev sahibi olabilir; adlar korunur.
- **Gömülü eklentiler:** `.so`'nun yanındaki `plugins/` klasörü `dladdr` ile bulunup taranır; iki yüz de tarar.

### 1.2 v2'nin kusurları ve v3'te ne olduğu

| # | v2 | v3 |
|---|---|---|
| 1 | Kurma algoritması (pad isteme, `pad-added`, caps filtresi) üretilen C++'ta **yeniden yazılmıştı** ve motordan ayrışmıştı: Sometimes pad'lerini adının başına göre seçer, özellik değerini denetlemeden yazar (`gst_util_set_object_arg`) | Paket `gst.pipeline`'ı statik bağlar; kurma sırrının tek sahibi kalır (rehber §8) |
| 2 | `metrics()` yalnız geçen süreyi söyler; eleman sayıları hep `-1`/`0` | Gerçek sayılar: `engine.metrics`, `gps-monitor` ile aynı |
| 3 | Veri yolunu (bus) kimse okumuyorsa iletiler birikir; `waitForEos` çağırmayan bir GUI hatayı hiç duymaz | Paketin kendi iş parçacığı okur; hata `set_log_callback`'e gider |
| 4 | Bir `appsrc` **ve** başka bir kaynak varsa `send_eos` yalnız `appsrc`'ye gider; EOS hiç gelmez (ölçüldü: 3 sn'de yok) | `appsrc`'lere `end-of-stream`, pipeline'a EOS olayı; ikisi birlikte (ölçüldü: EOS gelir, 20/20 kare) |
| 5 | `gst` ile başlayan bir ad GStreamer'da bulunamaz: yükleyici dosya adının başından `libgst`'yi atar (ölçüldü) | Ad reddedilir: `Module name must not start with "gst".` |
| 6 | Portlar belgenin `pads` alanından gelirdi; bu alan arka planda dolduğu için hazır değilse port eksik kalırdı, **şablon içindeki** elemanların portu ise hiç bulunmazdı (`boundaryports.cpp:12,27`) | Elemanların pad şablonlarından bulunur; doğrulama gerekmez (§2.3) |
| 7 | `dlclose` modülü bellekten atar; GStreamer'ın elindeki statik adlar boşa düşer | `-z nodelete`: modül bellekte kalır (ölçüldü) |
| 8 | Çıktı klasöründe `build/` ve `<ad>_module.cpp` kalır; `GST_PLUGIN_PATH=.` alt klasörleri de taradığı için (ölçüldü) aynı eklenti **iki kez** görülür | Geçici klasörde derlenir; çıktıda yalnız §1.1'dekiler |
| 9 | Eski `.so` silinir, sonra yenisi kopyalanır; arada açan yarım dosya görür | Yeni dosya + `rename` |
| 10 | Parametre türü hep `STRING` | Gerçek tür: `BOOL`, `INT64`, `DOUBLE`, ötekiler `STRING`. Değer yine metin olarak gider |
| 11 | GstBin sınıfının port caps'i doğrulamada görülen tam caps'ti (ör. `width=320`) | Pad şablonunun caps'i: elemanın gerçekten kabul ettiği |
| 12 | Aynı adı alan iki porta `_1`, `_2` eklenir; hangisinin hangisi olduğu belli olmaz | Hata (§5.1) |
| 13 | `copyRuntimeHeaders=false` başlıkları yazmazdı; onu kapatan yoktu | Başlıklar her zaman yazılır |

### 1.3 Ölçülenler (2026-12-10, GStreamer 1.20.3)

- Motorun statik kütüphaneleri + tek kaynak → `.so`: ≈ 1 sn'de derleniyor, sembolleri ayıklanmış 0,7 MB. Aynı süreçte iki
  paket açıldı, `dlclose` edildi, yeniden açıldı: sorunsuz.
- `-fvisibility=hidden` + `--exclude-libs` **yetmiyor**: `gps::model::…` şablon örnekleri dışarı sızıyor. Sürüm betiği
  (`local: *`) ile yalnız iki sembol kalıyor: `gst_plugin_<ad>_get_desc`, `gps_pipeline_get_module_v1`. Gerekli: farklı v3
  sürümleriyle yapılmış iki paket aynı süreçte birbirinin kodunu kullanmamalı.
- Girişi boş bir pipeline'ın doğrulaması hep zaman aşımına uğruyor (10 sn): veri gelmiyor.
- `GST_PLUGIN_PATH=<klasör>` `<klasör>/plugins/` içindekileri de bulur. Yine de eleman yüzü de tarar: `.so` tek başına
  yüklenebilir (`--gst-plugin-load`, paketin yoklanması).
- CMake 3.22: bir hedefin kullandığı statik kütüphaneler gezilip nesne dosyaları **tek arşivde** toplanabiliyor
  (`$<TARGET_OBJECTS:…>`).

## 2. Modüller

| Modül | Sır / değişiklik | Seviye | Doğrudan kullandıkları | Alt adım |
|---|---|---|---|---|
| `model.padkey` (büyür) | Açık bir pad'in dış adı: `<eleman>_<pad>` | L0 | — | 5a |
| `gst.base` (büyür) | `scanPlugins`: bir eklenti klasörünü bu sürece tanıtır | L0 | — | 5a |
| `gst.value` (büyür) | `propertyText`: bir özelliğin o anki değeri metin olarak (bugün modülün içinde) | L2 | değişmez | 5a |
| `gst.pipeline` (büyür) | Ev sahibi programla **kare alışverişi** (**C51**: `appsrc`, `fakesink`, tampon eşleme); duraklatma, canlı parametre; `BinHost`'ta giriş pad'leri ve pad şablonları | L3 | değişmez | 5a |
| `engine.verdict` (yeni, **C54**) | Canlı bir pipeline'ın durumu çalıştırma için ne demek: eksik pad, reddedilen bağlantı, boş pad, hata iletisi. Bugün `engine.local` içinde | L4 | engine.api, engine.policy, gst.pipeline, model.padkey | 5a |
| `engine.local` | Hükmü `engine.verdict`'ten alır | **L5** | + engine.verdict | 5a |
| `gates/gstgpsconf` | `BinDefinition`'ın yeni alanları | L5 | değişmez | 5a |
| `wire` (büyür) | Tek başına `Plan` (5b); `gps-ship` yanıtı (5c) | L3 | değişmez | 5b, 5c |
| `ship.manifest` (yeni, **C52**) | Paketin kendini anlattığı gömülü metin | L1 | json | 5b |
| `ship.module` (yeni, **C53**) | Paketin çalışan içi: ABI çağrıları ↔ canlı pipeline; iki yüz | L5 | engine.api, engine.metrics, engine.verdict, gst.base, gst.pipeline, model.plan, ship.manifest | 5b |
| `ship.package` (yeni, C32) | Paketleme: neler denetlenir, ne derlenir, çıktı klasöründe ne durur | L4 | cppliteral, engine.api, model.catalog, model.padkey, model.plan, os.files, os.toolchain, ship.manifest, wire | 5c |
| `cppliteral` (yeni, **C55**) | Bir metnin C++ kodunda nasıl yazıldığı (bugün `forge.codegen`'in içinde) | L0 | — | 5c |
| `os.files` (büyür) | `copyFile` atomik olur | L0 | — | 5c |
| `gates/gps-ship` (yeni) | Kapı | L6 | doc.planning, engine.supervisor, forge.spec, forge.store, gst.base, model.plan, os.cli, os.files, os.toolchain, ship.manifest, ship.package, wire | 5c |

Ad alanı `gps::ship`. `sdk.runtime` (C33) yerinde kalır; v3 onu `add_subdirectory` ile, testleri kapalı derler.

### 2.1 Neden üç modül

Rehber `ship.package`'ı tek modül sayıyordu. Ama **paketleyen** ile **paketlenen** iki ayrı süreçte yaşar: `ship.package`
kullanıcının makinesinde derler, `ship.module` ev sahibinin sürecinde çalışır. Tek modül olsalardı `gps-ship` motorun
tamamına, her paket de derleme koduna bağlanırdı. İkisinin ortak bilgisi yalnız gömülü metindir: yazanı `ship.package`, okuyanı
`ship.module`; biçimi ikisinin de değil `ship.manifest`'in sırrıdır.

`engine.verdict` neden ayrı: paket, çalışan bir pipeline'a `gps-run` ile **aynı** hükmü vermeli. Kural `engine.local`'da
kalsaydı her paket onunla birlikte `gst-launch` çözümleyicisini ve kayıt sorgularını da taşırdı. `engine.policy`'ye de
konamaz: GStreamer bilmez, çünkü `gps-element` onu GStreamer'sız kullanır.

### 2.2 Üretilen kod

```cpp
#include "module.h"
GPS_PACKAGED_PIPELINE(demo, "{\"name\":\"demo\", … }")
```
```cmake
cmake_minimum_required(VERSION 3.16)
project(demo LANGUAGES CXX)
include(${GPS_PACKAGE_KIT}/package.cmake)
gps_packaged_pipeline(demo demo.cpp)
```

Hepsi bu. JSON bir C dizgesi olarak yazılır. C++17, `-z nodelete`, sürüm betiği ve GStreamer'ın bulunması
`gps_packaged_pipeline`'ın, yani kitin içindedir.

**Paket kiti**, paketi derlemek için gereken her şeyin durduğu tek klasördür. Derleme ağacında `bin/`'in yanındadır:

```
<programlar>/../kit/package.cmake, exports.map, module.h, libgpspackage.a
<programlar>/../kit/runtime/include/gps_runtime/{abi.h,pipeline.hpp}, runtime/src/pipeline.cpp
```

`GPS_PACKAGE_KIT_DIR` doluysa yalnız odur (SDK'daki kural; göreli yol kapıda mutlaklaştırılır). `libgpspackage.a`,
`ship.module`'ün ve kullandığı modüllerin nesne dosyalarıdır; hangileri olduğunu CMake `ship.module`'den başlayıp gezerek
bulur, elle liste tutulmaz. Tek arşiv olduğu için CMake hedefi dışa aktarmaya (`export`, `find_package`) gerek yoktur.
Kiti derleyen hedef `gps-ship`'in bağımlılığıdır.

### 2.3 Rehberden ayrılan noktalar

- **`ship.package` `gst.registry`'yi değil `engine::Catalog`'u kullanır:** eleman soruları yalıtılmış süreçte yanıtlanır.
  Kapı yine de `gst::init` çağırır, çünkü şablon açan `doc.templates` caps metnini GStreamer'a okutur; ama hiçbir eklenti
  yüklemez.
- **Planlama kapıdadır:** kapı `doc::planOfFile` ile planı çıkarır, `ship.package`'a `model::Plan` verir. Paketleyici belge
  biçimini bilmez; GUI ve MCP bellekteki belgeden aynı işlevi çağırır.
- **Paketleme doğrulama çalıştırmaz.** Girişi boş bir pipeline hiç oturmaz (§1.3); kamerası o an bağlı olmayan bir pipeline
  da paketlenebilmeli. Doğrulama ayrı programdır (`gps-update`). Paketleyici bunun yerine katalogdan denetler: her eleman var
  mı, her parametre yazılabilir bir özellik mi; sonra da derlenen modülü yalıtılmış süreçte yükler.

## 3. 5a — Motor hazırlığı

### 3.1 `gst.pipeline`

```cpp
struct HostPort {                                   // a free pad the host program uses itself
    std::string name, element, pad;
    bool isSrc = false;
    std::string caps;                               // a sink port's, used when they are one exact format
};
struct Options { …; std::vector<HostPort> hostPorts; };

struct Frame {                                      // valid during the call only
    const std::uint8_t* data; std::size_t size;
    std::uint64_t ptsNs, durationNs;                // durationNs 0: not known
    std::string caps;
};
using FrameFn = std::function<void(const Frame&)>;

class LivePipeline {
    bool pause();                                                                         // false: GStreamer refused at once
    std::optional<std::string> setParam(const std::string& name, const std::string& text);  // why not
    std::optional<std::string> param(const std::string& name) const;                       // its value now; nullopt: unknown, unreadable
    std::optional<std::string> push(const std::string& sinkPort, const Frame& frame);      // why not
    void onFrame(const std::string& srcPort, FrameFn fn);                                  // on a GStreamer thread; empty: nobody
};
void scanPlugins(const std::string& folder);        // this process knows its plugins from now on (gst/base/init.h)
```

- **Uçlar plana eklenir, ayrıca kurulmaz:** `create`, her `hostPort` için plana bir `appsrc` ya da `fakesink` elemanı ve bir
  bağlantı ekler; sonrası bilinen yoldur. Böylece bağlama kodu bir tanedir. Bu elemanlar ölçülmez ve `readMeter`'da görünmez.
- Kod `frames.cpp`'dedir (`meter.cpp` gibi iç dosya). `appsrc`, sinyalleri ve özellikleriyle sürülür; `gstreamer-app`
  kütüphanesi gerekmez (v2'deki gibi).
- `appsrc`'ye baştan caps yalnız **kesin** ise yazılır. Bir aralık ya da `ANY` yazılsaydı GStreamer kendi seçerdi
  (ör. 1×1 görüntü); o durumda biçimi ilk kare söyler.
- `sendEos()`: `appsrc`'lere `end-of-stream` her durumda; pipeline'a EOS olayı bugünkü koşulla (başlamışsa). Henüz
  başlamamışsa yine `false` döner; yeniden denemek kullananın işidir (§4.2) ve zararsızdır.
- `push`: caps yalnız değiştiğinde yazılır ve kesin olmalıdır; `ptsNs` olduğu gibi gider. Aynı porta iki iş parçacığından
  verilebilir.
- `setParam`, `create`'teki parametre yazımıyla aynı işlevi kullanır (`gst.value::setProperty`); ileti de aynıdır.

### 3.2 `BinHost`

- `FreePadMode::GhostFreeSrc` → `GhostFree`: bağlanmamış **Always sink** pad'leri de ghost olur (`<eleman>_<pad>`). Bu
  `gstgpsconf` için de geçerlidir: girişi boş bir `.conf` artık süzgeç olarak kullanılabilir. Plan bir Sometimes pad'ini o
  sink'e bağlayacaksa pad boş sayılmaz: planda o sink'e giden **herhangi** bir bağlantı varsa ghost yapılmaz.
- Dış ad iki yerde gerekir (ghost pad, port); kuralın tek sahibi `model.padkey` olur: `std::string openName(element, pad)`.
- `BinDefinition`: GType adı yeni `type` alanından gelir (`gstgpsconf`: `GstGpsConf_<ad>`, paket: v2'deki `GpsBin_<ad>`). Ortak bir
  önek olsaydı aynı süreçteki `demo.conf` ile `libdemo.so` çakışırdı.
- `BinDefinition`: `source` yerine `description` (metnin tamamı); yeni `std::vector<PadTemplate> pads` (ad, yön, caps) →
  sınıfın pad şablonları; aynı adlı ghost pad o şablondan yapılır. `gstgpsconf` boş bırakır: dosyayı kurmadan bilemez.

### 3.3 `engine.verdict`

```cpp
std::optional<RunResult> problemOf(const gst::Snapshot&, bool started);     // a failure, a missing pad, a free pad
std::optional<RunResult> endOf(const gst::BusEvent&, const gst::Snapshot&); // EOS, an error; nullopt: it goes on
```

İkisi de `engine.local`'dan taşınır; davranış değişmez.

### 3.4 Testler

- **`frames_test`** (yeni): `identity`'nin iki ucu açıkken 20 kare gir, 20 kare çık, baytlar ve pts aynı; bilinmeyen port;
  karışık EOS (§1.2 #4); ilk kareden hemen sonra EOS; caps'i `ANY` olan port; `pause` → `play`; çalışırken `setParam`/`param`; ölçümde uç elemanı görünmez; kare geri çağrısı
  sürerken yıkma.
- **`pipeline_test` ve `gstgpsconf`'un yeni küçük testi** (v2'nin `plugin_test.py`'sine dokunulmaz): girişi boş bir `.conf` `gst-launch`'ta ortada çalışır; Sometimes bağlantısı bekleyen
  sink ghost olmaz. Pad şablonları 5b'de, gerçek bir pakette denenir.

## 4. 5b — Paketin içi

### 4.1 `ship.manifest`

```cpp
struct Param { std::string name, element, property, defaultValue; enum class Type { String, Bool, Int64, Double } type; };
struct Port  { std::string name, element, pad; bool isSrc = false; std::string caps; };
struct Manifest {
    std::string name, version, description;
    model::Plan plan;
    std::vector<Param> params;
    std::vector<Port> ports;
};
std::string toJson(const Manifest&);
std::optional<Manifest> manifestOf(const std::string& json);
```

### 4.2 `ship.module`

Yüzü tek makrodan ibarettir; v3 başlığı içermez (üretilen kodun derlenmesi için gereken tek dosya):

```cpp
#define GPS_PACKAGED_PIPELINE(name, json)  // defines gps_pipeline_get_module_v1 and gst_plugin_<name>_get_desc
```

Plan `wire`'ın biçimiyle gömülür: `std::string toJson(const model::Plan&)`, `std::optional<model::Plan> planOf(const std::string&)`.

`abi.cpp` (C modülü yüzü) ve `plugin.cpp` (eleman yüzü) iç dosyalardır; ikisi de aynı `Manifest`'i okur.

İki yüz de başlarken `<.so klasörü>/plugins`'i bir kez `scanPlugins` ile tanıtır. Manifest tablosu süreç boyunca yaşar.

**Bir tutamacın içi.** `Live` = bir `LivePipeline`, onun dinleyici iş parçacığı ve vardığı son. `Live` kurulduğu an
dinlemeye başlar. `stop`, `Live`'ı **yenisiyle değiştirir**; bu yüzden "ikinci kez başlatma" diye ayrı bir durum yoktur.

| ABI çağrısı | Karşılığı |
|---|---|
| `create` | `gst::init` · `LivePipeline::create` (hostPorts, meter) · `problemOf` varsa hata. Yani bulunamayan eleman ve reddedilen bağlantı **açarken** söylenir |
| `start` | `play()`. Bir sona varılmışsa: `The pipeline has ended; stop it before starting it again.` |
| `pause` | `pause()` |
| `stop` | Eski `Live` biter, yenisi kurulur: o ana kadar **kabul edilmiş** parametreler ve kare geri çağrıları yeniden uygulanır. Kurulamazsa 0 döner, nedenini sonraki `start` söyler |
| `send_eos` | `sendEos()`; pipeline henüz başlamamışsa dinleyici başlayana dek yeniden dener |
| `wait_for_eos` | `Live`'ın sonunu bekler: EOS → 1; hata → 0 + ileti; süre → `Timed out waiting for EOS`; `stop` → 0 + `The pipeline was stopped.` Başlatılmadan çağrılırsa bekler (v2'deki gibi) |
| `set_param`, `get_param` | `setParam`, `param`. Manifest'te olmayan: `Unknown parameter: <ad>` |
| `push_frame` | `push`. Manifest'te olmayan: `Unknown sink port: <ad>` |
| `set_frame_callback` | `onFrame` |
| `set_log_callback` | Hata → 3, uyarı → 2 |
| `get_metrics` | Son çağrıdan bu yana: `engine::metrics::sampleOf(readMeter(), elapsedMs)`. `elapsed_ms` başlamadan önce 0. Dönen dizi **aynı iş parçacığının** sonraki çağrısına kadar geçerlidir |

- **Dinleyici:** veri yolunu okur, `snapshot()`'a bakar, ikisini de `engine.verdict`'e sorar; ilk sonu saklar.
- **İki kilit.** *Denetim kilidi* `start`/`pause`/`stop`/`destroy`'u sıraya dizer. *Durum kilidi* yalnız `shared_ptr<Live>`'ı
  kopyalamak için, GStreamer'a hiç dokunmadan tutulur. `stop`: durum kilidiyle eskiyi ayırır ve bekleyenleri uyandırır →
  kilitsiz `LivePipeline::stop()` → dinleyiciyi bekler → yenisini kurar.
  - Geri çağrının içindeki `set_param` yalnız durum kilidini ister; `stop` onu tutarak beklemez → kilitlenme yok.
  - `push_frame` sürerken `stop` gelirse `shared_ptr` yaşatır; GStreamer kareyi reddeder → boşa düşen işaretçi yok.
- **`stop` ve `destroy` geri çağrının içinden çağrılamaz** (GStreamer kendi iş parçacığını bekler); `INTEGRATION.md` söyler.
- **İstisna sınırı:** C ABI'sinden C++ istisnası çıkmaz; her çağrı yakalar ve hata iletisine çevirir.

### 4.3 Testler

**`manifest_test`:** gidiş-dönüş; bozuk metin; tırnak ve satır sonu içeren değerler.

**`module_test`:** test ağacında, kitle değil doğrudan `ship.module`'e bağlanan elle yazılmış iki paket; `sdk/runtime` ile açılır:
v2 sözleşmesi (manifest, `frames` parametresi, EOS); kare gir-çık; `stop` → `start` sonrası parametre ve geri çağrı durur;
olmayan eleman `open`'da ileti verir; çalışırken oluşan hata hem `waitForEos`'ta hem günlük geri çağrısında; ölçümler gerçek;
iki paket aynı süreçte; `waitForEos` beklerken başka iş parçacığından `stop`; **geri çağrı `set_param` yaparken ve başka iş
parçacığı kare verirken `stop`**; EOS'tan sonra `stop`'suz `start`; 10 kez aç-kapa. Eleman yüzü: `gst-inspect` (parametre
türü ve aralığı, pad şablonları), `gst-launch`, `--gst-plugin-load`.

## 5. 5c — Paketleme

### 5.1 `ship.package`

```cpp
struct Order {
    std::string name, version = "0.1.0", description;
    model::Plan plan;
    std::map<std::string, std::string> modules;   // factory -> the module file of a custom element
};
struct Package { std::string library, guide, example; Manifest manifest; };
struct Outcome { std::optional<Package> package; std::string message; std::vector<os::Diagnostic> diagnostics; };
Outcome package(engine::Catalog&, const Order&, const std::string& kit, const std::string& folder,
                const std::function<void(const std::string&)>& line, const std::function<bool()>& stop);
```

1. **Süreç başlatmadan:** ad (§1.1, §1.2 #5), çıktı klasörü, boş plan, `model::check`, kit dosyaları. Kit yoksa:
   `The package kit was not found. Reinstall GstPipeStudio or set GPS_PACKAGE_KIT_DIR to the kit directory.`
2. **Ad çakışması:** `catalog.factory(<ad>)` bulunursa `The name <ad> is already a GStreamer element.` Tek istisna kendi eski
   paketi: `plugin == ad`, `klass == "Generic/Bin"`, `author == "GstPipeStudio"`. Planın bir elemanı `<ad>` ise istisna da
   yoktur: paket kendi kendini içerirdi.
3. **Katalog:** her elemanın `factory(...)` yanıtı → Always pad'leri ve özellikleri. Bulunamayan eleman hatadır. `plugin ==
   "gpsconf"` de: `<eleman> is another pipeline file used as an element; use it as a template instead.` (o dosya pakete giremez).
   Parametre yazılabilir olmalı ve yalnız kurulurken yazılan (`constructOnly`) olmamalı: `Parameter <ad>: <eleman>.<özellik>
   is not a property that can be set.` Türü: `boolean` → Bool; `int|uint|int64` → Int64; `float|double` → Double; ötekiler
   (`uint64` dahil: `int64_t`'ye sığmaz) → String. Varsayılanı: planda yazan değer, yoksa özelliğin kendi varsayılanı.
4. **Portlar:** planda bağlantısı olmayan Always pad'leri, eleman sırasıyla. Aynı ad iki kez çıkarsa hata:
   `Two open pads would both be called <ad>.`
5. **Geçici klasörde:** iki dosya (§2.2) → `os::build` (`GPS_PACKAGE_KIT` değişkeni; paketler `gstreamer-1.0`,
   `gstreamer-base-1.0`) → `lib<ad>.so` ve `plugins/` yan yana → `catalog.pluginFile(lib<ad>.so)` `<ad>`'ı listelemeli; yoksa
   `The module did not register the element <ad>.`
6. **Yayın:** `stop` son kez sorulur; dosyalar tek tek çıktı klasörüne (atomik kopya), **`lib<ad>.so` en son**. Klasördeki
   başka dosyalara dokunulmaz. Önceki adımlardan biri olmazsa çıktı klasörü hiç değişmez.

**Derleme hatası iletileri:** `Packaging needs CMake, a C++ compiler and pkg-config.` · eksik paketlerin adı · `CMake configuration failed.` ·
`Module compilation failed.` · `The packaging was stopped.` `sudo apt install …` satırı bugün `forge.workshop`'ta; iki
kullanıcısı olunca `os.toolchain`'e taşınır (`kInstallTools`): hangi programların gerektiği zaten onun sırrı.

### 5.2 Kapı ve yanıt

```
gps-ship <pipeline.conf> <name> <folder> [--version <text>] [--description <text>] [--plugins <folder>]
```

- Şablonlar `gps-run`'daki gibi: `.conf`'un `templates/`'i, sonra `GPS_TEMPLATE_PATH`.
- `--plugins`: özel elemanların deposu. Motor `.bin`'i görür; kurulu modüllerden planda adı geçenler `Order::modules`'e girer.
- Çıkış 0 / 1 / 2 (kullanım hatası: `wire::ErrorReply`); SIGINT derlemeyi durdurur (`gps-element build` gibi).

```
{"status":"ok|error","message","name","library","guide","example",
 "params":[{"name","element","property","type":"string|bool|int64|double","default"}],
 "ports":[{"name","direction":"sink|src","element","pad","caps"}],
 "diagnostics":[{"file","line","column","severity","message"}]}
```

`diagnostics` satırı `ElementReply`'nınkiyle aynı yapıdır; iç içe `ElementReply::Diagnostic` dışarı çıkar ve
`wire::BuildDiagnostic` olur.

### 5.3 Belgeler

`INTEGRATION.md`: v2'nin bölümleri aynı sırayla; parametre tablosuna tür ve varsayılan, sona "Threads" bölümü (§4.2)
eklenir. `example_host.cpp` v2 ile bayt bayt aynı.

## 6. Testler (5c)

1. **`package_test`:** sahte `Catalog` ve sahte `cmake` ile: ad kuralları, port bulma (Request, Sometimes, bağlı pad'ler
   sayılmaz), parametre türleri (`constructOnly`, `uint64`), eksik eleman, ad çakışması
   (`videotestsrc`, kendi eski paketi, planın kendi elemanı), yayın sırası, hata olunca çıktı klasörünün değişmemesi.
2. **`files_test`:** atomik `copyFile`: açık dosya eskiyi okumayı sürdürür; kip **kaynağınkidir** (yeni `.so` 0755).
3. **`cli_ship_test.py`** (gerçek araçlarla):
   - v2'nin kabul durumu: `videotestsrc num-buffers=3 ! fakesink`, `frames` parametresi; çıktı dosyaları; belgede yazan `g++`
     komutuyla derlenen `example_host` çalışır; `gst-inspect-1.0` `frames`'i gösterir; `.so` yalnız iki sembol verir.
   - Girişi ve çıkışı açık bir süzgeç: `gst-launch`'ta ortada; C++ ev sahibinde kare gir-çık.
   - `gps-element` ile kurulan bir eleman: `GST_PLUGIN_PATH` boşken ev sahibinde açılır (`plugins/` tarandı); dışa
     açılan parametresi `gst-inspect`'te gerçek türüyle görünür.
   - Şablonlu bir `.conf`.
   - Çalışan bir ev sahibi varken, `GST_PLUGIN_PATH` çıktı klasörünü gösterirken yeniden paketlenir; ev sahibi sürer.
   - Kullanım ve ad hataları; bozuk kit; SIGINT.

## 7. Süreç tablosuna eklenen

| İş | Süreç |
|---|---|
| Paket derleme | `gps-element build` ile aynı: kendi süreç grubu (`os.toolchain`) |
| Paketi yoklama | `engine.supervisor`'ın `pluginFile` işçisi |
| Paketin çalışması | Ev sahibinin kendi süreci; yalıtım yok (ev sahibi bunu bilerek seçer) |

## 8. Rehber değişiklikleri

C51 (`gst.pipeline`), C52 (`ship.manifest`), C53 (`ship.module`), C54 (`engine.verdict`); C32'nin açıklaması daralır; §4 yaprakları; §5'e `package()`;
§6 seviyeleri (`engine.local` L5 olur, kapıları bir üste kayar) ve `ship.package` satırı; §7'ye paket satırları.

## 9. Karar kaydı

| # | Karar | Gerekçe |
|---|---|---|
| 1 | Motor pakete **statik** bağlanır | Tek `.so` taşınır; ev sahibinde GstPipeStudio gerekmez. Farklı sürümler çakışmaz (sürüm betiği) |
| 2 | Paket **derlenir**; hazır bir `.so`'ya veri eklenmez | Derleyicisiz paketleme mümkün görünüyor, ama GStreamer'ın belgelenmemiş bir yedek sembolüne ve ELF'in sonuna veri eklemeye dayanırdı. Derleme ≈ 1 sn |
| 3 | Plan JSON olarak gömülür, `.conf` olarak değil | Şablonlar paketlenirken açılmıştır; paketin belge okuma koduna ihtiyacı kalmaz. `wire` planı zaten yazıyor |
| 4 | Doğrulama çalıştırılmaz | §2.3 |
| 5 | Uçlar plana eklenir | Bağlama kodunun tek sahibi kalır |
| 6 | Ayrı dinleyici iş parçacığı | GUI'li bir ev sahibi `waitForEos` ile bloklanamaz; hatayı yine de duymalı |
| 7 | Çıktıda kaynak yok | Üretilen iki dosya kitsiz derlenemez; `GST_PLUGIN_PATH`'te çift eklenti doğururdu |

## 10. Bilinen sınırlar

- Paket, yapıldığı makinenin glibc ve GStreamer'ına göredir; başka bir dağıtımda (Jetson dahil) orada yeniden paketlenir.
- Bağlanmamış **Sometimes** src pad'i port olmaz (v2'de görünür ama hiç bağlanmazdı): C modülü yüzünde `gps-run` gibi
  çalıştırma reddedilir, eleman yüzünde pad gelince ghost olur.
- `push_frame` beklemez: ev sahibi pipeline'dan hızlı kare verirse `appsrc`'nin kuyruğu büyür (v2'deki gibi).
- `plugins/`'te kalan eski modüller silinmez: klasör kullanıcınındır, orada kendi eklentisi de olabilir.

## 11. Carbon incelemesi (2026-12-10)

Tam metin: `evidence/carbon-step5-review.md`. Karar: READY-WITH-FIXES, 12 bulgu.

| # | Bulgu | İşlenişi |
|---|---|---|
| 1 | Kitin CMake dışa aktarımı çalışmaz; eksik paket ipucu kaybolur | Kabul, daha basit çözüldü: dışa aktarım yok, tek arşiv + `package.cmake` (§2.2). Sürüm betiği `gst_plugin_*_get_desc` deseniyle tek dosyadır (ölçüldü) |
| 2 | ABI'de kilitlenme ve boşa düşen işaretçi | Kabul: `Live` + iki kilit (§4.2). `wait_for_eos` başlatılmadan çağrılınca v2 gibi bekler; hata vermez |
| 3 | Boş açıklama kaydı bozar; yoklama `plugins/`'i görmez; GType çakışması; şablonsuz ghost | Kabul (§1.1, §4.2, §3.2) |
| 4 | Kesin olmayan `appsrc` caps'i; başlamadan EOS; Sometimes hedefi olan sink | Kabul (§3.1, §3.2). `hostPorts`'un ayrıca doğrulanması **hayır**: tek kullanıcısı manifest, yanlışsa `problemOf` söyler |
| 5 | `plugin == ad` istisnası `videotestsrc`'yi de kabul eder | Kabul (§5.1) |
| 6 | `engine.local` ve `wire` pakete fazlalık taşır | `engine.local` için kabul: `engine.verdict`. `wire` için **hayır**: planın JSON'unu ikinci kez yazmak tek sahip kuralını bozardı |
| 7 | Derlenmeyen arayüzler | Kabul |
| 8 | Tür eşlemesi, varsayılan, `constructOnly`, sıra, dosya kipi | Kabul (§5.1, §6) |
| 9 | v2 hakkında iki yanlış bilgi, üç bildirilmemiş fark | Kabul (§1.2 #6, #9, #12, #13) |
| 10 | Eski `plugins/*.so` kalır; `gpsconf` elemanı taşınmaz | İkincisi kabul (§5.1). Birincisi **hayır**: kullanıcının klasöründe dosya silmeyiz (§10) |
| 11 | Belge içi çelişkiler | Kabul |
| 12 | Eksik testler | Kabul; kit 5b'den 5c'ye, onu ilk kullanan adıma alındı |

## 12. 5a'da tanımdan farklı olanlar

| Ne | Neden |
|---|---|
| `engine.verdict`'in yüzünde `missingText` de var | Doğrulama aynı cümleyi kullanıyor; cümlenin sahibi tek kalsın |
| `video/x-raw` gibi alansız bir caps "kesin" sayılır | GStreamer'ın tanımı bu (`gst_caps_is_fixed`). Zararı yok: eksik bilgi ilk karede hata olarak söylenir |
| `scanPlugins`'in kendi testi var (`scan_test`) | Paketten önce tek başına denenebiliyor |

Sınama: 45/45 test. Kod 26 yerden kasten bozuldu, 25'i yakalandı; kalan biri davranışı değiştirmiyor (aynı caps'i her karede
yeniden yazmak).

## 13. 5b'de tanımdan farklı olanlar

| Ne | Neden |
|---|---|
| Plan manifest'te değil, yanında ikinci bir gömülü metin: `GPS_PACKAGED_PIPELINE(name, manifest, plan)`, `moduleFace(manifest, plan)` | Planın biçimi zaten `wire`'ın. Manifest onu taşımayınca `ship.manifest` yalnız `json`'u kullanır (L4 → L1) |
| Eleman yüzü `plugins/`'i yüklenirken değil, **ilk eleman kurulurken** tanıtır (`BinDefinition::prepare`) | Yüklenirken denenince GStreamer **sonsuza dek kilitlendi**: yükleyicinin kilidi tutulurken ikinci bir eklenti yüklenemez. `gst-inspect` ve `gst-launch` ile ölçüldü |
| `BinHost`, yüklenirken hedefi henüz yüklenmemiş bir parametreyi **düz metin** gösterir | Aynı kilit. Yalnız `--gst-plugin-load=<dosya>` ile görülür; klasörden (`GST_PLUGIN_PATH`) yüklenince tür ve aralık tamdır. Değer iki durumda da aynı yere yazılır |
| `start`/`pause` reddedilince ileti için en çok 1 sn beklenir | Nedeni veri yolundan dinleyici okur; hemen dönülseydi yalnız `Failed to transition pipeline to PLAYING` görünürdü |

Sınama: 48/48 test. Kod 43 yerden kasten bozuldu; ilk turda 38'i yakalandı, kalan beşi için test yazıldı ve hepsi yakalanır oldu.
Bellek denetleyicisi (ASan) bellek hatası bulmadı; iş parçacığı denetleyicisinin (TSan) kalan kayıtları GLib ve glibc'nin içindendir.

## 14. 5c'de tanımdan farklı olanlar

| Ne | Neden |
|---|---|
| Kit `ship.module`'ün klasöründe (`ship/module/kit/`) tanımlanır | Kit, `ship.module`'ün derlenmiş hâlidir; nasıl bağlanacağını o bilir. `ship.package` yalnız `package.cmake`'i ve `runtime/`'ı tanır |
| CMake değişkeni `GPS_PACKAGE_KIT_DIR` (tanımda `GPS_PACKAGE_KIT`) | Ortam değişkeniyle aynı ad; `GPS_PACKAGE_KIT` kitin kendi içinde kullandığı addır |
| Yeni küçük modül: `cppliteral` (C55) | Bir metni C++ dizgesi yapma kuralı `forge.codegen`'in içindeydi; ikinci kullanıcısı çıkınca tek sahibi oldu |
| `ship.package` `wire`'ı da kullanır, L5 değil L4 | Planın gömülü biçimi `wire`'ın (§13) |
| `package(catalog, order, places, …)`: kit ve çıktı klasörü tek `Places` içinde | İki yan yana metin parametresi karıştırılabilirdi |
| `os.files` `readFile` bir klasörü artık okumaz | Başlığı öyle diyordu ama boş dosya sayıyordu; `copyFile` üstüne kurulunca ortaya çıktı |

Sınama: 51/51 test (`cli_ship_test` gerçek derleyiciyle ≈ 26 sn). Kod 60 yerden kasten bozuldu: ilk turda 51'i yakalandı; yedisi
için test yazıldı, biri gereksiz koddu ve silindi, biri yanlış yazılmış bir bozmaydı. Hepsi yakalanır oldu.

Denenmeyen: DeepStream elemanları olan bir pipeline (`nvv4l2decoder` …). Bu makinede o eklentiler yok; paketleyici hangi
elemanın eksik olduğunu söyleyip durur.
