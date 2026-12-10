# v3 Adım 4 — Eleman atölyesi

> Durum: 4a, 4b ve 4c KODLANDI (2026-12-10, notlar §11). Carbon: READY-WITH-FIXES; 11 bulgunun hepsi işlendi (§10).
> Rehber: `module-guide.md` §1, §5, §6 ve §9'daki 4. adım satırı. Önceki adımlar: `step1-engine-core.md`,
> `step2-isolation-validation.md` (§10 #13: `refresh()` tasarımı), `step3-metrics-import.md`.
> Kanıt: `evidence/carbon-step4-review.md`.
> v2 kaynakları: `studio/pluginspec/`, `studio/pluginstore/`, `studio/pluginpaths/`, `studio/plugins/` (`pluginlibrary`,
> `scaffold/`, `toolchain/`), `studio/agents/tools/plugins/`, `sdk/element/`.

## 0. Sınır ve kabul testleri

Atölye, bir eleman **tanımından** (`plugin.json`) C++ kodu üretir, derler, yalıtılmış bir süreçte yükleyip doğrular ve
GStreamer'ın bulacağı yere kurar. v2'de bu işi yalnız GUI ve MCP yapıyordu; **v2'de `gps-element` adında bir CLI yok**.
Bu yüzden önceki adımlardaki "v2'nin CLI testi değişmeden geçer" ölçütü burada kullanılamaz. Yerine şunlar geçer:

| Alt adım | Ortaya çıkan | Kabul testleri |
|---|---|---|
| 4a Motor hazırlığı | `os.process`, `Catalog::refresh()`, `SupervisorOptions::pluginDirs` | 2. adımdan kalan üç zararlı `.so` testi; motor sözleşmesine eklenen `refreshCases`; var olan 34 test değişmeden |
| 4b Tanım ve kod | `gps-element new`, `update`, `list` | v2 `application_test.cpp` (`pluginSpecValidationAndJsonRoundTrip`, `pluginScaffolderPreservesUserCode…`) ve `real_tools_test.cpp` (`pluginDiagnosticsAndProtectedRegions`) durumları; kalıcı `spec_test`, `codegen_test`, `store_test` (§4.5); üretilen kod v2'ninkiyle bayt bayt karşılaştırılır (§4.2) |
| 4c Derleme ve kurulum | `gps-element build`, `install`, `import` | v2 `real_tools_test.cpp` durumları: `buildsReloadsAndRunsGeneratedCustomPlugins` (GUI'siz kısmı), `replacesModulesWithoutWritingToAnOpenFile`, `importsAllFactoriesFromOneModule` |

**Sıra.** 4a atölyeyi bilmez. 4b derleme yapmaz. 4c ikisini kullanır.

**Kapsam dışı** (kullanıcıları sonraki adımlarda):

| v2'de var | Ne zaman | Neden |
|---|---|---|
| Silme (masaüstü çöp kutusuna) | 7 | Tek kullanıcısı GUI; kullanıcının kaynak kodunu sildiği için çöp kutusu gerekir |
| Dışa aktarma | 7 | Tek kullanıcısı GUI; bugün klasörü kopyalamak yeter |
| "AI istemini kopyala" | 7 | GUI düğmesi |
| `update_custom_plugin_code` (MCP) | 6 | Bir dosya yazmaktan ibaret |
| Eklentilerin varsayılan klasörü | 6 | `os.places`'in (C8) sırrı; 4. adımda klasörü `--plugins` verir |
| `docs/CUSTOM_ELEMENT_PLAN.md` (gruptan eleman yapmak) | — | Ayrı bir istek, kullanıcı onaylamadı |

## 1. v2 sözleşmeleri

### 1.1 Tanım: `plugin.json` (değişmeden)

```json
{"schema":1, "id":"my_thresh", "longName":"My Threshold", "klass":"", "description":"", "author":"GstPipeStudio",
 "version":"0.1.0", "license":"LGPL", "archetype":"Auto", "live":false, "clockSync":false, "uriProtocol":"",
 "coordination":"Independent", "toleranceMs":20,
 "ports":[{"name","direction","presence","capsPreset","capsDetail","inputMode","mailboxDefault","queueCapacity","overflowPolicy"}],
 "properties":[{"name","nick","blurb","type","default","min","max","mutability","controllable"}],
 "extraPkgConfig":[], "extraFindPackages":[]}
```

Kullanıcının v2'de yazdığı eklentiler v3'te açılır. Alanların adları, seçenekleri, varsayılanları ve kuralları v2
`pluginspec.cpp` ile aynıdır; hata iletileri de onundur.

| Alan | Seçenekler (ilki varsayılan) |
|---|---|
| `archetype` | Auto, VideoFilter, AudioFilter, Transform, Source, Sink, GeneralElement |
| `direction` | Sink, Src |
| `presence` | Always, Request, Sometimes |
| `capsPreset` | VideoRaw, VideoNvmm, AudioRaw, ByteStream, CustomMime, Any |
| `inputMode` | Direct, Mailbox, BoundedQueue |
| `overflowPolicy` | Block, DropOldest, DropNewest |
| `coordination` | Independent, AllReady, PtsWindow |
| `type` | Int (varsayılan), Bool, UInt, Int64, UInt64, Float, Double, String |
| `mutability` | Playing (varsayılan), Null, Ready, Paused |

**Kurallar** (tamamı; `pluginspec.cpp:159-223`)
- `id`: `[a-z][a-z0-9_]*`. Aynı zamanda fabrika adı, klasör adı ve `.so` adıdır.
- `longName`, `author`, `version`, `license` boş (ya da yalnız boşluk) olamaz.
- **Portlar:** en az bir tane.
  - Ad `[a-zA-Z][a-zA-Z0-9_]*`; Request'te sonuna `%u` ya da `%d` gelebilir. Ad tekrar etmez. Caps metni boş olamaz.
  - Sometimes yalnız çıkışta olur. Request giriş yalnız Direct olur.
  - BoundedQueue'da `queueCapacity ≥ 1`. Caps'i `application/x-float` olan Mailbox'ın varsayılanı sonlu bir sayıdır.
- **Tür:** Auto şöyle çözülür: adı, varlığı ya da giriş kipi standart olmayan bir port varsa GeneralElement; tek port varsa
  Source ya da Sink; ikisi de ham video ise VideoFilter, ham ses ise AudioFilter; kalanı Transform.
  - GeneralElement dışındakiler tam olarak standart portlarını ister: Source'ta giriş, Sink'te çıkış yoktur; kalanında bir
    `sink` ve bir `src` vardır. Hepsi Always ve Direct'tir.
  - VideoFilter yalnız VideoRaw, AudioFilter yalnız AudioRaw kabul eder.
- **`coordination`** Independent değilse: çözülmüş tür GeneralElement'tir, en az iki Always + BoundedQueue giriş vardır ve
  `toleranceMs ≥ 0`'dır.
- **`uriProtocol`** doluysa: çözülmüş tür Source'tur ve değer `[a-z][a-z0-9+.-]*` biçimindedir.
- **Özellikler:** ad `[a-zA-Z][a-zA-Z0-9_-]*`; `_` ile `-` aynı sayılır, tekrar etmez; `name` ve `parent` yasaktır.
  `min ≤ default ≤ max` olur ve hepsi türün sınırına sığar. Bool'un değeri `true`, `false`, `1`, `0` ya da boştur.
- **`extraPkgConfig`, `extraFindPackages`:** `[a-zA-Z0-9_][a-zA-Z0-9_.+-]*`. Bu kural önemlidir: adlar olduğu gibi
  `CMakeLists.txt`'ye yazılır, serbest metin oraya komut sokabilirdi.

**v3'ün üç sıkılaştırması.** Nedeni: v2'nin kendi `custom-element-sdk/SKILL.md` örneği v2'de açılmıyor. `schema`
alanı yok (v2 reddediyor); özellikte de `default` yerine `defaultValue` yazıyor (v2 sessizce yok sayıyor, kullanıcının
değeri 0 oluyor).
1. Bilinmeyen bir anahtar (kökte, portta ya da özellikte) hatadır: `unknown key in the element definition: defaultValue`.
   `binaryOnly` ve `module` tanımın değil deponun anahtarlarıdır (§1.2). Onları `forge.store` ayırır; `new`'e verilen bir
   tanımda görülürse hatadır.
2. Yanlış türde bir değer hatadır: `"default" in the element definition must be a string.` (v2 `"default": 5` yazılınca da
   sessizce 0 alıyordu.)
3. `schema` hiç yoksa 1 sayılır. Varsa ve 1 değilse v2'deki gibi hatadır.

### 1.2 Depo düzeni (değişmeden)

```text
<plugins>/
  <id>/plugin.json            tanım; içe alınan ikilide ayrıca "binaryOnly":true ve "module":"libgst….so"
  <id>/<id>.cpp               kullanıcının kodu + işaretli bölgeler
  <id>/CMakeLists.txt
  <id>/build/                 CMake ağacı; parmak izine girmez
  <id>/.build-status.json     son derlemenin kaydı
  .bin/libgst<id>.so          kurulu modüller; GST_PLUGIN_PATH'e giren klasör
```

- Klasör adı `id` ile aynı değilse, `plugin.json` okunamıyorsa ya da modül adı `libgst[a-zA-Z0-9_]+\.so` değilse o klasör
  listeye girmez. Nokta ile başlayan klasörlere ve sembolik bağlara bakılmaz. Liste `id`'ye göre sıralıdır.
- Yeni eklenti `<plugins>/.new-XXXXXX` içinde hazırlanır, sonra yerine `rename` edilir; yarım klasör görünmez.
- **Parmak izi:** klasördeki dosyaların, yola göre sıralı, göreli yol + boyut + içerik özeti. `build/`, sembolik bağlar, gizli
  dosyalar ve gizli klasörler (`.git` gibi) sayılmaz. Bir dosya okunamazsa ya da hiç dosya yoksa `""` olur. v2 SHA-256 kullanıyor; v3 FNV-1a 64 kullanır (Qt'siz, birkaç satır; burada saldırgana karşı değil, değişikliğe
  karşı korunuyoruz). Sonucu: v2'de derlenmiş bir eklenti v3'te bir kez "outdated" görünür; kurulu modülü çalışmayı
  sürdürür.

### 1.3 Üretilen kod (değişmeden)

Üç işaretli bölge vardır; tanım değişince yalnız bunların içi yenilenir, kullanıcının kodu dokunulmadan kalır:
- `<id>.cpp`: `// BEGIN GPS_PLUGIN_SPEC` … `// END GPS_PLUGIN_SPEC` ve `// BEGIN GPS_PLUGIN_PROPERTIES` … `// END …`
- `CMakeLists.txt`: `# BEGIN GPS_PLUGIN_DEPENDENCIES` … `# END …`

Bölge yoksa ya da tam bir sıralı çift değilse güncelleme hatadır ve dosyalar değişmez:
`Restore the <MARKER> markers before editing the specification.` / `Use exactly one ordered pair of <MARKER> markers.`
`\r\n` satır sonları korunur. `id` ve çözülmüş tür (C++ taban sınıfı) oluşturulduktan sonra değişmez.

### 1.4 Derleme ve doğrulama

0. `cmake`, `pkg-config` ve `c++` PATH'te mi? Biri yoksa kurulum önerisiyle hata.
1. `pkg-config --exists` beş GStreamer paketi için.
2. `cmake -S <id> -B <id>/build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DGpsElementSdk_DIR=<sdk>/cmake`; `CMakeCache.txt` yoksa
   ayrıca `-G Ninja` (ninja varsa) ya da `-G "Unix Makefiles"`.
3. `cmake --build <id>/build`. v2 `--parallel` (sınırsız) veriyordu; v3 `--parallel 4` verir (sınırsız derleme bu
   makinede belleği bitirmişti).
4. Yalıtılmış yükleme (`pluginFile`): modül `<id>` fabrikasını kaydetmeli. Yoksa:
   `The module did not register the expected factory <id>.`

- Derleyici çıktısı satır satır akar; `LC_ALL=C` ile. Tanı satırı:
  `<dosya>:<satır>[:<sütun>]: fatal error|error|warning|note: <ileti>`.
- Derleme sürerken kaynak değişirse: `Plugin files changed during the build. Build again to install the latest source.`
- SDK klasörü: `GPS_ELEMENT_SDK_DIR` doluysa yalnız odur; geçersizse hatadır, başka yere bakılmaz (v2 de böyle). Boşsa
  `<programın klasörü>/../sdk`. Derleme ağacı bu düzeni taşır (ölçüldü: `add_subdirectory(sdk/element sdk)` →
  `build-v3/sdk/cmake/GpsElementSdkConfig.cmake`). v3'ün kurulum (`install`) kuralları henüz yok; geldiklerinde SDK'yı v2'deki
  gibi programların klasörünün yanına koyarlar.

### 1.5 Kurulum

- Modül atomik yazılır (geçici dosya + `rename`); onu o anda kullanan bir süreç eski dosyayla devam eder.
- GStreamer'ın kayıt önbelleği bir dosyayı **tam saniye** mtime + boyut ile tanır. Yeni dosyanın saniyesi eskininkinden
  büyük değilse eskisi + 1 saniye yapılır; yoksa GStreamer değişikliği görmez.
- Ölçüldü: çalışan bir süreçte `gst_update_registry()` yeni bırakılan `.so`'yu görür. Ama **yüklenmiş** bir eklentinin
  yeni hali aynı süreçte yüklenemez; bu yüzden `engine.supervisor` işçilerini emekliye ayırır (§3.2).

## 2. Yeni ve büyüyen modüller

| Modül | Sır / değişiklik | Seviye | Doğrudan kullandıkları | Alt adım |
|---|---|---|---|---|
| `os.process` (yeni, **C50**) | Bir alt süreç nasıl bulunur, başlatılır, beklenir ve bitirilir. Bugün `engine/supervisor/worker.cpp` içinde | L0 | — | 4a |
| `os.cli` (büyür) | Çocuklara sızmayan stdout (4a); `programFolder()` (4b) | L0 | — | 4a, 4b |
| `engine.api` (büyür) | `Catalog::refresh()` | L2 | değişmez | 4a |
| `gst.registry` (büyür) | `refresh()` | L3 | değişmez | 4a |
| `engine.local`, `engine.supervisor` (büyür) | `refresh()`; `SupervisorOptions::pluginDirs` | L4 | supervisor: + os.process | 4a |
| `forge.spec` (yeni, C28 + C29) | Eleman tanımı: `plugin.json` biçimi, eleman türleri ve bütün kurallar | L1 | json | 4b |
| `forge.codegen` (yeni, C30) | Üretilen C++ ve CMake metni: türlerin kodu, işaretli bölgeler | L2 | forge.spec | 4b |
| `forge.store` (yeni, C31) | Eklentiler diskte nasıl durur: klasörler, parmak izi, derleme kaydı, kurulum ve mtime kuralı | L2 | forge.spec, json, os.files | 4b, 4c |
| `os.toolchain` (yeni, C11) | CMake, Ninja, pkg-config ve derleyici çıktısı | L1 | os.process | 4c |
| `forge.workshop` (yeni) | Akış: oluştur → derle → doğrula → kur | L3 | engine.api, forge.codegen, forge.spec, forge.store, model.catalog, os.toolchain | 4b, 4c |
| `wire` (büyür) | `gps-element` yanıtları (§5.2) | L3 | değişmez | 4b, 4c |
| `gates/gps-element` (yeni) | Kapı | L5 | engine.api, engine.supervisor, forge.spec, forge.store, forge.workshop, os.cli, os.files, os.toolchain, wire | 4b, 4c |

`os.toolchain` `forge.workshop`'a ve kapıya 4c'de eklenir. `forge.*` modüllerinin hepsi `gps::forge`, `os.*` `gps::os` ad
alanındadır.

**Rehberden ayrılan noktalar**
- **`forge.archetypes` ayrı modül değil.** İlk taslakta türlerin kuralları `forge.spec`'ten ayrıydı ve C++ metni iki modüle
  dağılıyordu; bu da metin yazmak için üçüncü bir modül (`forge.cpptext`) gerektiriyordu. Oysa `coordination` ve
  `uriProtocol` kuralları çözülmüş türe bağlı, yani tanımın kuralları türsüz denetlenemez. Şimdi: hangi türler var ve ne
  isterler → `forge.spec`; her türün kodu → `forge.codegen`. Bir tanımın geçerliliğini tek işlev söyler.
- **`nvidia.*` altında yeni modül yok.** DeepStream'in kurulum yerini ve NVMM yardımcılarını yalnız `sdk/element` bilir
  (kendi `CMakeLists.txt`'i ve `deepstream.h`'si) ve o v2'deki haliyle kalır. Sürücü denetiminin tek kullanıcısı
  `doc.environment`'tır (6. adım). Kullanıcısı olmayan modül açılmaz.
- **`sdk.element` yerinde kalır** (`sdk/element/`). v3 onu `add_subdirectory` ile derler; kopyalamaz, taşımaz. `v3/`
  dışında olduğu için `check_uses` onu görmez; v3 modüllerinin hiçbiri ona bağlanmaz, yalnız **üretilen** kod bağlanır.
- **`forge.store` L4 değil L2.** Dosyaları kendisi üretmez; `forge.workshop` ona üretilmiş metni verir. Böylece depo düzeni
  ile kodun şekli birbirini tanımaz.
- `forge.*` ve `gps-element` **GStreamer'a bağlanmaz**: motoru yalnız `engine.supervisor` üzerinden, ayrı süreçte kullanır.

## 3. 4a — Motor hazırlığı

### 3.1 `os.process` (C50)

`worker.cpp`'deki `fork`/`execve` kodu ince ayarlıdır: ortam çataldan **önce** kurulur, çocukta yalnız async-signal-safe
çağrılar yapılır, `execve` hatası bir boruyla geri gelir. `os.toolchain` da aynısını ister. Kopyalamak yerine taşınır.

```cpp
// os/process/process.h – one child process: found, started, waited for, ended.
using Env = std::vector<std::pair<std::string, std::string>>;   // set over the inherited environment
struct Launch {
    std::vector<std::string> argv;      // argv[0]: a path
    Env env;
    int in = -1, out = -1, err = -1;    // what the child gets as fd 0, 1, 2; -1 = /dev/null; stay the caller's to close
    bool ownGroup = false;              // a process group of its own: signal() and the destructor reach its children too
};
class Process {
public:
    static std::variant<std::unique_ptr<Process>, std::string> start(const Launch& launch);  // why not: strerror
    ~Process();                          // SIGKILL and reap if it still runs
    bool waitExit(long ms);              // true: it ended; -1 waits forever
    void signal(int number);             // nothing once it has ended
    std::string exitText() const;        // "crashed (signal 11)" | "exited unexpectedly (code 1)"
    int exitCode() const;                // -1 when a signal ended it
};
std::string findProgram(const std::string& name);   // its path in PATH, "" when there is none
// Whole lines from a non-blocking fd.
class Lines {
public:
    bool read(int fd);                        // false at the end of input
    std::optional<std::string> next();        // a whole line
    std::string rest();                       // what had no newline
};
```

- `engine.supervisor::Worker` bunu kullanır; SIGTERM → SIGKILL kademesi, çerçeveleme ve iletiler (`the engine worker
  crashed (signal N)`) onda kalır (C6). Davranış değişmez; kanıtı var olan `supervisor_test`.
- `ownGroup`: `cmake` → `make` → `g++` zincirini birlikte durdurmak için (`setpgid` + `kill(-pid)`).
- **fd kuralı:** `start`, çataldan önce kullanacağı bütün fd'leri `F_DUPFD_CLOEXEC` ile 3'ün üstüne taşır. Aksi halde iki
  hata çıkar: kaynak ile hedef aynıysa `dup2` bir şey yapmaz ve `CLOEXEC` kalır (çocuğun stdio'su kapanır); 0–2'den biri
  kapalı bir üst süreçte hata borusu oraya düşüp ezilir.
- **`os.cli` düzeltmesi:** `JsonOut` gerçek stdout'u `dup(1)` ile saklıyor; bu kopya bütün alt süreçlere sızar ve onlardan
  biri yaşadıkça stdout'u okuyan program bekler. `fcntl(1, F_DUPFD_CLOEXEC, 3)` olur. Bugüne kadar sorun çıkmadı, çünkü
  supervisor kullanan bir kapı yoktu.

### 3.2 `Catalog::refresh()`

```cpp
virtual void refresh() = 0;   // plugins changed on disk: the answers from now on know them
```

- **`LocalEngine`:** `gst.registry`'ye eklenen `refresh()` → `gst_update_registry()`. Bu süreçte yüklenmiş bir eklentinin
  yeni halini göremez (başlıkta yazılır).
- **`SupervisorEngine`:** kayıt işçisini **ve** boştaki doğrulama işçisini emekliye ayırır; sonraki soru yeni bir işçi açar.
  - İşçiler kilit altında dışarı alınır, kilit bırakıldıktan sonra yok edilir (bitmeleri 2,5 sn sürebilir).
  - **Yarış:** `refresh()` sırasında süren bir doğrulama, biterken eski işçisini "boşta" diye geri koyardı. Bunun için bir
    kuşak sayacı tutulur: işçi yalnız kuşak, doğrulama başladığındakiyle aynıysa saklanır.
  - `run`, `import` ve `pluginFile` zaten her seferinde yeni işçi açar.

### 3.3 `SupervisorOptions::pluginDirs`

```cpp
std::vector<std::string> pluginDirs;   // searched for plugins before the inherited GST_PLUGIN_PATH
```

`pluginFile` dışındaki bütün işçiler `GST_PLUGIN_PATH_1_0 = pluginDirs + devralınan` ile açılır. Devralınan:
`GST_PLUGIN_PATH_1_0`, o **tanımlı değilse** `GST_PLUGIN_PATH`. (Ölçüldü: sürümlü olan boş metin olsa bile GStreamer ötekine
bakmaz.) Boş parçalar atılır. `pluginDirs` boşsa ortam değişmez. `SupervisedRun` bugün işçiyi boş ortamla açıyor; ortam ona da
verilir.

### 3.4 Testler (4a)

Bir test eklentisi kaynağı (`v3/testing/plugin.cpp`, çıplak GStreamer; fabrikası geçirgen bir `GstBaseTransform`), derleme tanımıyla üç
modül olur: sağlam, çözülmemiş sembollü, `plugin_init`'te çöken. İki motor testi de kullandığı için `v3/testing/`'de durur ve
`v3/CMakeLists.txt`'de onlardan önce eklenir.

| Durum | Beklenen |
|---|---|
| Sağlam `.so`, `pluginFile` | Fabrikası döner; sonraki `factories()`'de **yoktur** (sızmaz) |
| Çözülmemiş sembol | `pluginFile` hata metni döner (`LD_BIND_NOW`) |
| Çöken `.so` | `pluginFile` hata döner; kayıt işçisi yaşar. Kanıtı: önce `factories()` çağrılır, işçi programı her açılışını sayan bir betiktir; çökmeden sonraki `factories()` sayıyı artırmaz |
| `refreshCases` (iki motorda) | Arama yolundaki klasöre `.so` bırakılır; `refresh()`'ten sonra `factories()` ve `validate()` onu görür |
| `pluginDirs` | `validate` ve `run`, yalnız o klasörde olan bir elemanı kullanabilir |
| Süren doğrulama + `refresh()` | Sonraki `validate()` yeni eklentiyi görür (kuşak sayacı) |

İki motor testi de geçici klasörünü, `GST_REGISTRY_1_0`'ı ve `GST_PLUGIN_PATH_1_0`'ı **`gst_init`'ten önce** kurar (bugün sonra
kuruyorlar); kullanıcının kayıt önbelleğine dokunmazlar.

## 4. 4b — Tanım ve kod

### 4.1 `forge.spec` (C28, C29)

```cpp
enum class Archetype { Auto, VideoFilter, AudioFilter, Transform, Source, Sink, GeneralElement };
enum class Direction { Sink, Src };        // … and Presence, Caps, Input, Overflow, Coordination, PropertyType, Mutability (§1.1)

struct Port {
    std::string name;
    Direction direction = Direction::Sink;
    Presence presence = Presence::Always;
    Caps caps = Caps::VideoRaw;
    std::string capsDetail;
    Input input = Input::Direct;
    std::string mailboxDefault;
    int queueCapacity = 8;
    Overflow overflow = Overflow::Block;
};
struct Property {
    std::string name, nick, blurb;
    PropertyType type = PropertyType::Int;
    std::string defaultValue, min, max;
    Mutability mutability = Mutability::Playing;
    bool controllable = false;
};
struct Spec {
    std::string id, longName, description, klass, uriProtocol;
    std::string author = "GstPipeStudio", version = "0.1.0", license = "LGPL";
    Archetype archetype = Archetype::Auto;
    std::vector<Port> ports;
    std::vector<Property> properties;
    std::vector<std::string> extraPkgConfig, extraFindPackages;
    Coordination coordination = Coordination::Independent;
    int toleranceMs = 20;
    bool live = false, clockSync = false;
};

std::variant<Spec, std::string> specOf(const std::string& text);    // reads and checks; the string says why not
std::variant<Spec, std::string> specOf(const json::Value& object);  // the same, already parsed
void write(json::Writer& out, const Spec& spec);                    // the members of plugin.json, inside an open object
std::optional<std::string> problem(const Spec& spec);               // every rule of §1.1: the whole verdict
std::optional<std::string> idProblem(const std::string& id);

Archetype resolved(const Spec& spec);                               // Auto decided by the ports
std::string capsText(const Port& port);
std::string category(const Spec& spec);                             // klass, or Source | Sink | Filter by the ports
struct Range { std::variant<std::int64_t, std::uint64_t, double> value, min, max; };
std::optional<Range> rangeOf(const Property& property);             // a number's default and limits, empty ones filled in
std::optional<bool> boolOf(const std::string& text);
std::optional<double> floatOf(const std::string& text);
bool has(const Spec& spec, Direction direction);
template <class E> const std::vector<std::string>& names();         // an enumeration's options as plugin.json writes them; nameOf(e)
std::string sourceFile(const std::string& id);     // "<id>.cpp"
std::string moduleName(const std::string& id);     // "gst<id>"
std::string moduleFile(const std::string& id);     // "libgst<id>.so"
```

- Kuralların sırası v2'deki gibidir; iletiler de aynıdır.
- v2'de `pluginspec` C++ değişmez metinlerini de üretiyordu (`cppArguments`). v3'te tanım yalnız sayıyı verir (`rangeOf`);
  metnini `forge.codegen` yazar.
- `rangeOf` boş sınırları **özelliğin kendi türünün** sınırıyla doldurur ve Float değerleri `float`'tan geçirir. `double`
  sınırları `float`'a sığmaz ve üretilen metin v2'ninkinden ayrılırdı (`0.1` → `0.100000001`).
- Sayılar yerelden bağımsız okunur.

### 4.2 `forge.codegen` (C30)

```cpp
struct Files { std::string source, cmake; };
Files generate(const Spec& spec);
std::variant<Files, std::string> regenerate(const Spec& spec, const Files& now);  // only the marked regions change
constexpr const char* kCMakeFile = "CMakeLists.txt";
…  // 4c: what its CMake file needs (the SDK package, the pkg-config packages)
```

- Her eleman türünün kodu bir dosyadır (`videofilter.cpp`, `audiofilter.cpp`, `transform.cpp`, `source.cpp`, `sink.cpp`,
  `general.cpp`): C++ taban sınıfı, tanımın belirlediği kısım (işaretli bölgede) ve yazara bırakılan başlangıç kodu.
- C++ dizgi ve sayı değişmezlerini yazan işlevler modülün içindedir, yüzünde görünmez. Bir `int32_t`'nin en küçük değeri
  v2'deki gibi `std::numeric_limits<int32_t>::min()` diye yazılır.

**Eşdeğerlik ölçümü** (3. adımdaki `gps-import` karşılaştırması gibi, bir kerelik): aynı tanımlar v2 `PluginScaffolder`
(Docker'da) ve v3 ile üretilir; metinler bayt bayt aynı olmalı. v2'nin yedi test tanımında hiç özellik, bağımlılık ya da
Request/Sometimes port yok; bu yüzden ölçüme bunları içeren tanımlar da katılır. Sonuç §11'e yazılır, altın dosya saklanmaz.

### 4.3 `forge.store` (C31), ilk yarısı

```cpp
enum class State { NeedsBuild, Built, Outdated, Failed };
enum class Installed { No, Old, Current };
struct Entry {
    Spec spec;
    std::string folder, source, module;       // source "" when binaryOnly; module: the file name in .bin
    bool binaryOnly = false;
    // 4c:
    State state = State::NeedsBuild;
    Installed installed = Installed::No;
    std::string error;                        // of the last build
};
std::string binaries(const std::string& root);      // <root>/.bin: the folder a GStreamer plugin path needs

using FileTexts = std::vector<std::pair<std::string, std::string>>;   // name, text
class Store {
public:
    explicit Store(std::string root);
    std::vector<Entry> list() const;                                  // read from the disk each time
    std::optional<Entry> find(const std::string& id) const;
    std::optional<std::string> add(const Spec& spec, const FileTexts& files);                          // why not
    std::optional<std::string> text(const std::string& id, const std::string& file) const;             // of one of its files
    std::optional<std::string> replace(const Spec& spec, const FileTexts& files);
    …  // 4c: §6.2
};
```

- **Önbellek yok:** `list()` her seferinde diski okur. v2'nin `entries_` haritası, `reload()`'u ve "kökü değişti mi"
  denetimleri böylece gereksiz kalır.
- Kuralları sağlamayan bir `plugin.json` (`problem`) listeye girmez; v2 de girmiyordu.
- `add`: `.new-XXXXXX` içinde hazırla, yerine `rename` et. Klasör ya da modül adı doluysa hata.
- `replace`: dosyaları verilen sırayla, `plugin.json`'ı en son yazar; biri yazılamazsa öncekileri geri yazar.

### 4.4 `forge.workshop`, ilk yarısı

```cpp
struct WorkshopOptions { std::string root, sdk; };   // 4c; absolute paths, the gate finds them
class Workshop {
public:
    Workshop(engine::Catalog& catalog, const std::string& root);      // 4c: WorkshopOptions
    std::vector<Entry> list() const;
    std::variant<Entry, std::string> create(const Spec& spec);
    std::variant<Entry, std::string> update(const std::string& id, const Spec& spec);
    …  // 4c: §6.3
};
```

- `create`: `problem(spec)` → kimlik boş mu (depoda yok, klasör yok, `catalog.factories()`'de yok; değilse v2'nin iletisi
  `The factory ID <id> is already in use.`) → `generate` → `add`. `factories()` boş dönerse kimlik denetlenemez; hata:
  `GStreamer's elements could not be listed.`
- `update`: ikili eklenti → `This plugin has no editable specification.`; `id` ya da çözülmüş tür değiştiyse → `The factory ID
  and resolved C++ base class are fixed after creation.`; sonra `regenerate` → `replace`.

### 4.5 Testler (4b)

- **`spec_test`:** v2'nin gidiş-dönüş durumu; §1.1'in her kuralı için bir bozuk tanım (tablo); `schema`'sız tanım; kökte, portta
  ve özellikte bilinmeyen anahtar; Auto'nun çözülmesi; `rangeOf` (her türün sınırı, boş sınırlar).
- **`codegen_test`:** kullanıcının kodu `regenerate`'ten sonra durur; bozuk ya da çift işaret hata verir; `\r\n` korunur; her
  özellik türünün değişmezleri (`INT32_MIN`, `UINT64_MAX`, `float`), ASCII dışı metin, bağımlılık satırları.
- **`store_test`:** `add`/`find`/`list` (sıra; bozuk, gizli ve sembolik bağlı klasörler), `replace`'in geri alması.
- **`cli_element_test.py`:** `new`, `list`, `update`; çıkış 0, 1 ve 2.

## 5. Kapı: `gps-element`

### 5.1 Kullanım

```
gps-element --plugins <folder> new <definition.json> | update <id> <definition.json> | list
                             | build <id> | install <id> | import <folder or .so>
```

- `--plugins` zorunludur (varsayılan yer 6. adımda `os.places` ile gelir). Göreli verilirse kapı mutlak yola çevirir; göreli bir
  yol `GST_PLUGIN_PATH`'e girerse kayıt önbelleğini kirletir, CMake de onu başka yere göre çözer. `GPS_ELEMENT_SDK_DIR` de öyle.
- stdout'a tek JSON satırı; derleyici çıktısı ve günlük stderr'e.
- Çıkış: 0 başarı · 1 iş yapılamadı · 2 kullanım hatası (`ErrorReply`).
- SIGINT/SIGTERM derlemeyi durdurur (4c). Zorla bitiş süresi 5 sn'dir: `policy::kStopForceKillMs` (2 sn) derleyiciyi ya da bir
  işçiyi bitirmeye yetmez, süreç JSON satırını yazamadan ölürdü.
- `gps-engine-worker` `os::programFolder()`'da, SDK §1.4'teki yerde aranır. Bulmak kapının işidir; modüller aramaz.
- `std::string os::programFolder()`: `/proc/self/exe`'nin klasörü. `argv[0]` kullanılmaz: PATH'ten ya da `/usr/bin` altındaki
  sembolik bağdan çağrılınca yanlış yeri gösterir.

### 5.2 Yanıtlar (`wire`)

- **Çıkış 2:** `{"error":…}` (`ErrorReply`), öteki kapılardaki gibi.
- **`list`:** `{"plugins":[{"id","longName","state":"needs-build|built|outdated|failed","installed":"no|old|current","binaryOnly":bool,"folder","source","error"}]}`
- **Öteki bütün komutlar:** aynı tek satır. Komutu ilgilendirmeyen alan boştur.

```
{"status":"ok|error","message","id","folder","source","module","factories":[…],
 "diagnostics":[{"file","line","column","severity","message"}]}
```

| Komut | Doldurduğu alanlar |
|---|---|
| `new`, `update` | `id`, `folder`, `source` |
| `build` | `id`, `module`, `diagnostics` |
| `install` | `id`, `module`, `factories` |
| `import <klasör>` | `id`, `folder`, `source` |
| `import <.so>` | `module`, `factories` |

`wire` forge'u kullanmaz (kullansaydı `engine.supervisor` da atölyenin üstüne çıkardı): `ImportReply` gibi düz yapılar
taşır, kapı onları doldurur. `plugin.json` ve `.build-status.json` ise **dosya biçimidir**, ileti değil; anahtarları kendi
sahiplerindedir (`forge.spec`, `forge.store`), `.conf`'un `doc.conffile`'da olması gibi.

## 6. 4c — Derleme ve kurulum

### 6.1 `os.toolchain` (C11)

```cpp
struct Diagnostic { std::string file, severity, message; int line = 0, column = 0; };
struct CMakeBuild {
    std::string source, build;
    std::vector<std::pair<std::string, std::string>> variables;   // -D
    std::vector<std::string> packages;                            // pkg-config must know them
};
struct BuildResult {
    enum class End { Ok, MissingTool, MissingPackages, ConfigureFailed, CompileFailed, Stopped } end;
    std::string output;
    std::vector<Diagnostic> diagnostics;
};
// Blocks. line hears each output line; stop is asked every 20 ms, true ends the build and its children.
BuildResult build(const CMakeBuild&, const std::function<void(const std::string&)>& line, const std::function<bool()>& stop);
std::vector<Diagnostic> diagnosticsOf(const std::string& output);
```

- Durdurma: sürecin grubuna SIGTERM, 2 sn sonra SIGKILL.

- GStreamer'ı ve SDK'yı bilmez; 5. adımda `ship.package` da bunu kullanır.
- `diagnosticsOf` satırları elle ayrıştırır: libstdc++'ın `std::regex`'i uzun derleyici satırlarında yığını taşırabilir.
- Bloklayan bir işlevdir (`validate` gibi); GUI 7. adımda onu bir iş parçacığına koyar.
- `cmake`, `pkg-config` ve `c++` baştan aranır (`os::findProgram`). Araç yoksa: `cmake was not found`. Kurulum önerisini (`sudo apt install …`) `forge.workshop` ekler; paket adları
  GStreamer'a özgüdür.

### 6.2 `forge.store`, ikinci yarısı

```cpp
struct Build {                                  // .build-status.json
    std::string fingerprint;                    // of the sources that were verified; "" when none
    std::string module;                         // the hash of the module that was verified
    std::string error, output;
};
std::string fingerprint(const std::string& id) const;                      // "" when it cannot be read
std::string buildFolder(const std::string& id) const;
std::optional<std::string> record(const std::string& id, const Build& build);          // why not
std::string builtModule(const std::string& id) const;                                  // the file a build makes
std::string moduleHash(const std::string& id) const;                                   // of that file
std::optional<std::string> publish(const std::string& id);                             // -> .bin, only the recorded module
std::variant<Spec, std::string> definitionIn(const std::string& folder) const;         // of a folder of sources
std::optional<std::string> addFolder(const Spec& spec, const std::string& folder);     // copied in
std::optional<std::string> moduleProblem(const std::string& file) const;               // why it can be no module here
std::optional<std::string> addModule(const std::vector<Spec>& specs, const std::string& file);  // all of them or none
```

**Derleme kaydı iki özet tutar.** Parmak izi yalnız kaynağı söyler; `build/` ona girmez. Tek başına yetmez: birisi `build/`'de
elle derleyip sonra kaynağı geri alırsa parmak izi yine tutar, ama oradaki `.so` hiç doğrulanmamıştır. Bu yüzden doğrulanan
modülün özeti de yazılır ve `publish` yalnız özeti tutan dosyayı kurar (özetini aldığı baytları yazar).

| Durum | Koşul (ilk tutan) |
|---|---|
| `Failed` | son derlemenin hatası var |
| `Built` | ikili eklenti: `.bin`'de modülü var. Öteki: `fingerprint` şimdikine, `build/`'deki modül de kayıttaki özete eşit |
| `Outdated` | `fingerprint` dolu ama yukarıdaki tutmuyor |
| `NeedsBuild` | kalanı |

| `installed` | Koşul |
|---|---|
| `No` | `.bin`'de modül yok |
| `Current` | `.bin`'deki modülün özeti kayıttakine eşit (ikili eklentide her zaman) |
| `Old` | kalanı: kurulu modül, son doğrulanan derleme değil |

v2'nin anahtarları (`fingerprint`, `error`, `output`) diskte korunur; `module` yenidir, v2 onu görmezden gelir.

**mtime kuralı (§1.5)** `rename`'den sonra uygulanır; `os.files`'a yeni bir seçenek eklenmez. Arada kalan bir okuyucu dosyayı
"değişmemiş" sanabilir, ama bu kendiliğinden düzelir: saniye ilerleyince sonraki tarama farkı görür, `refresh()` de bundan
sonra çağrılır.

### 6.3 `forge.workshop`, ikinci yarısı

```cpp
struct BuildReport { bool ok = false; std::string message, module; std::vector<os::Diagnostic> diagnostics; };
struct Installation { std::vector<std::string> factories; std::string module; };
BuildReport build(const std::string& id, const std::function<void(const std::string&)>& line, const std::function<bool()>& stop);
std::variant<Installation, std::string> install(const std::string& id);
std::variant<Entry, std::string> importFolder(const std::string& folder);
std::variant<Installation, std::string> importModule(const std::string& file);
```

**`build`**
1. İkili eklenti → `This plugin has no buildable source.`; SDK yok → v2'nin iletisi.
2. Parmak izini al. **Kayda "derlenmedi" yaz** (boş `Build`); yazılamazsa hata ver ve dur. Böylece yarıda kesilen bir
   derlemenin bıraktığı modül hiçbir zaman kurulamaz.
3. `os.toolchain::build` → modülün özeti → `catalog.pluginFile(modül)` → `<id>` listede mi?
4. Parmak izini yeniden al; değişmişse v2'nin iletisiyle hata.
5. Kaydı yaz: başarıda iki özet; başarısızlıkta `error` + çıktının son 256 KB'ı. Durdurma (`Stopped`) hata olarak
   kaydedilmez.

**`install`**
1. İkili eklenti → `This plugin has no buildable source.`; durum `Built` değilse → `Build <id> before installing it.`
2. `store.publish` → `catalog.refresh()` → `catalog.factory(id)` görünmeli. Görünmezse v2'nin iletisi: `The factory was
   verified but could not be refreshed in the active GStreamer registry.`
3. Motorun modülü bulması için kapı `SupervisorOptions::pluginDirs = {forge::binaries(root)}` verir; o klasörün nerede
   olduğunu yalnız depo bilir.

**`importFolder`** — `plugin.json` + `<id>.cpp` + `CMakeLists.txt` ister; `binaryOnly` bir tanımı ve sembolik bağı reddeder;
kimlik `create`'teki gibi boş olmalı. `build/` ve gizli dosyalar kopyalanmaz. Sonuç derlenmemiş bir eklentidir.

**`importModule`** — dosya adı `libgst<ad>.so` olmalı.
1. `catalog.pluginFile` ile yalıtılmış yükle. Bulunan **her** fabrika için bir tanım: `id` = fabrika adı, `longName` (boşsa
   `id`), `klass`, GeneralElement; `!isSource` ise bir `sink`, `!isSink` ise bir `src` portu (Any caps). Yalnız Always
   pad'lere bakılmaz: yalnız Request pad'i olan bir eleman portsuz kalır ve geçersiz sayılırdı.
2. Her kimlik boş olmalı, modülde aynı fabrika iki kez olmamalı; `.bin`'de o adda modül ya da onu kullanan bir eklenti
   olmamalı (bir kez, döngüden önce bakılır: aynı modülü paylaşan fabrikalar birbirini engellememeli).
3. `store.addModule` hepsini yazar ve modülü kurar; biri olmazsa hepsini geri alır.
4. `catalog.refresh()`; her fabrika `catalog.factory` ile görünmeli.

### 6.4 Testler (4c)

- **`toolchain_test`:** v2'nin tanı satırları; sahte `cmake`/`pkg-config` betikleriyle her `End`; durdurma torun süreci de bitirir.
- **`store_test`:** parmak izi (gizli dosya, `.git` ve `build/` sayılmaz); iki durum tablosu; `build/`'deki modülü değiştirince
  `publish`'in reddetmesi; v2'nin "açık dosyaya yazmadan değiştirir" ve "saniyesi ileri olan dosyayı bir saniye geçer" durumları.
- **`workshop_test`:** sahte bir `Catalog` ile akışın dalları (kaynak derleme sırasında değişti, fabrika kaydolmadı, derlenmeden
  kurma, iki fabrikalı modül).
- **`cli_element_test.py`** (gerçek araçlarla; bir eklenti bu makinede ≈ 2 sn'de derleniyor): yedi tanım oluşturulur, derlenir,
  kurulur ve **`gps-run` ile çalıştırılır**; özellik ekleyen bir `update`'ten sonra kullanıcının kodu durur ve yeni özellik
  görünür; `#error` ile bozulan bir derleme tanı verir ve kurulu modül çalışmayı sürdürür; bir kaynak klasörü ve iki fabrikalı
  bir `.so` içe alınır; derleme sırasında SIGINT → derleyici biter, durum `needs-build` kalır.

## 7. Süreç tablosuna eklenen

| İş | Süreç | Neden |
|---|---|---|
| Derleme (`cmake`, `pkg-config`) | Her komut için yeni bir süreç grubu; `os.toolchain` | Durdurulunca `make` ve `g++` de bitmeli |

`gps-element` süreci GStreamer'ı hiç yüklemez: bozuk bir eklenti onu çökertemez.

## 8. Derleme ve rehber değişiklikleri

- `v3/CMakeLists.txt`: `set(GPS_ELEM_BUILD_TESTS OFF)`, `add_subdirectory(${GPS_REPO_ROOT}/sdk/element sdk)`; yeni yapraklar:
  `os/process`, `os/toolchain`, `forge/{spec,codegen,store,workshop}`, `gates/gps-element`; test eklentileri `testing/`.
- SDK'ya dokunulmuyor; kendi testleri ayrı koşar (`cmake -S sdk/element`; 2026-12-10'da 19/19 geçti).
- `module-guide.md`: C50 (`os.process`); C12 (SDK kısmı `sdk.element`'te) ve C29 (`forge.spec`) satırları; §4 yaprak listesi; §5
  `Workshop` yöntemleri; §6 seviyeleri; §7 derleme satırı; §9'un 4. satırı.

## 9. Karar kaydı

| # | Karar | Gerekçe |
|---|---|---|
| 1 | `build` ve `install` ayrı | Rehber böyle istiyor; derlenemeyen ya da doğrulanamayan kod kurulu modüle dokunmaz. v2 ikisini birlikte yapıyordu; GUI 7. adımda art arda çağırabilir |
| 2 | `install` derlemez, ister | Açık adım; bir kurma komutunun dakikalarca derlemesi ya da derleme hatası vermesi şaşırtıcı |
| 3 | `fork/exec` kodu `os.process`'e | DRY: aynı ince kodun ikinci kopyası olmasın |
| 4 | Üretilen metin v2 ile aynı | SDK ve kullanıcıların elindeki eklentiler o biçimi bekliyor |
| 5 | `forge.workshop` `engine::Catalog&` alır, `Engine&` değil | Çalıştırma ve doğrulama ona gerekmez (ISP); testte sahtesi kolay |
| 6 | Bilinmeyen anahtar hata | v2'nin kendi örnek tanımı sessizce yanlış okunuyordu (§1.1) |
| 7 | Diskten okuyan, önbelleksiz depo | Durum tutmaz; CLI, GUI ve MCP aynı klasörü güvenle görür |
| 8 | `forge.spec` + `forge.codegen`, `archetypes` ve `cpptext` yok | Kurallar türe bağlı; C++ metni tek yerde; iki modül eksik (§2) |
| 9 | Derleme kaydı doğrulanan modülün özetini de tutar | Doğrulanmamış bir `.so` kurulamaz; `installed` eskiyi yeniden ayırır (§6.2) |
| 10 | Bütün komutlara tek yanıt biçimi | DRY; okuyan taraf hangi alanların geleceğini bilir (§5.2) |

## 10. Carbon incelemesinin işlenişi

| Carbon | İşlenişi |
|---|---|
| #1 `adopt` derlenmiyor; çok fabrikalı `.so` ve portları | **Kabul.** `addFolder`/`addModule`, `importModule`'ün dört adımı (§6.2, §6.3) |
| #2 Doğrulanmamış ya da eski modül; `Entry::error` yok | **Kabul.** İki özet, `installed: no/old/current`, `error`, kayıt yazılamazsa durma (§4.3, §6.2, §6.3) |
| #3 Eksik `DEPS`, `gst.registry` | **Kabul.** §2. Kapı `json`'a bağlanmaz: `forge.spec` metni kendisi okur |
| #4 Sırlar dağınık, `cpptext` gereksiz | **Kabul, bir adım ileri.** Carbon `archetypes`'ı saf kural olarak bırakmayı önerdi; o halde `forge.spec`'ten ayrı bir sırrı kalmıyordu, birleştirildi (§2, karar 8) |
| #5 v2'den ayrılan değişmezler, ilk değeri olmayan alanlar | **Kabul.** §4.1, §4.2 |
| #6 stdout sızıntısı, `dup2`, süreç grubu, `chdir`, PATH | **Kabul.** §3.1. `Launch::folder` kaldırıldı (kullanıcısı yoktu), böylece `chdir` sorunu kalmadı |
| #7 Eksik v2 kuralları | **Kabul.** §1.1, §1.2, §1.4, §6.3 |
| #8 Kurulu ağaç iddiası, `programFolder`, göreli yollar | **Kabul.** §1.4, §5.1 |
| #9 `pluginDirs`, mtime, test kurulumu | **Kabul**, biri dışında: `writeFileAtomic`'e mtime seçeneği eklenmedi; aradaki pencere kendiliğinden düzelir (§6.2) |
| #10 SIGALRM, yanıt biçimi, yazma sırası, ad alanı, rehber | **Kabul.** §2, §4.3, §5, §8. Süre 0 değil 5 sn: takılan bir işçide Ctrl-C yine bir sonuca varmalı |
| #11 4b'de kalıcı test yok, "aynı işçi" kanıtlanmıyor | **Kabul.** §3.4, §4.2, §4.5, §6.4 |

## 11. Kodlama notları

### 4a (2026-12-10)

- 35/35 test geçti (yeni: `process_test`). Testlerin hata yakaladığı, kod bilerek bozularak sınandı: eski doğrulama işçisini
  saklamak, kayıt işçisini emekliye ayırmamak, `run`'a `pluginDirs` vermemek, stdout'u sızdırmak, grubu öldürmemek yakalandı.
- `Launch` fd'leri zaten çoğalttığı için fd 3 sınırı (§3.1) bugün tek başına bir hatayı önlemiyor; emniyet olarak kaldı.
- `supervisor_test` 13 sn'den 21 sn'ye çıktı: testler artık kendi boş kayıt önbelleğiyle başlıyor ve iki `refresh()` yeni işçi
  açıyor.
- Bozuk (sembolü eksik) test eklentisi eksik işlevi yalnız eleman oluşturulurken çağırır; böylece hatanın **yükleme** anında
  yakalandığı ölçülür.

### 4b (2026-12-10)

- 39/39 test geçti (yeni: `spec_test`, `codegen_test`, `store_test`, `cli_element`). Kod 16 yerde bilerek bozuldu; 16'sı da
  yakalandı.
- **v2 ile eşdeğerlik (bir kerelik ölçüm):** 26 geçerli tanım (altı tür, kuyruklar, iki koordinasyon, mailbox, Request ve
  Sometimes portlar, sekiz özellik türünün sınırları, bağımlılıklar) ve bozularak yazılmış 36 tanım (biri geçerli çıktı) v2 `PluginScaffolder` (Docker, Qt
  6.8.3) ile v3'e verildi. 35'inde hata iletisi aynı, kalanlarda `.cpp` ve `CMakeLists.txt` bayt bayt aynı. Tek fark: `-0`
  yazılan bir `float` varsayılanı v2'de `0`, v3'te `-0` üretiyor; değer aynı.
- Makinedeki iki gerçek v2 eklentisi (`gpscudafaceswap`, `gpsflowfaceswap`) v3'te açılıyor.
- `<id>.cpp` ve `libgst<id>.so` adları `forge.codegen`'de değil `forge.spec`'te: depo da onları bilmek zorunda ve üreteci
  tanımıyor.
- `plugin.json` girintili yazılır (`json::indented`); kullanıcı onu elle de düzenliyor.
- `os.files` büyüdü: `foldersIn`, `exists`, `absolutePath`, `TempFolder`'ın yeri ve `keepAs`'i.
- `list` yanıtının `state`, `installed`, `error` alanları ve öteki yanıtların `module`, `factories`, `diagnostics` alanları 4c'de
  gelir: bugün doğru söylenemezlerdi.
- Okunamayan ya da geçersiz bir tanım dosyası çıkış 1'dir (iş yapılamadı); 2 yalnız yanlış komut satırıdır.

### 4c (2026-12-10)

- 41/41 test geçti (yeni: `toolchain_test`, `workshop_test`); `cli_element` yedi türü gerçekten derleyip kurup çalıştırdığı
  için ≈ 55 sn sürüyor. Kod 25 yerde bilerek bozuldu; 25'i de yakalandı.
- **Bir derleme başlayınca kurulu modül `old` olur**, derleme başarısız olsa ya da durdurulsa bile: kayıt baştan boşaltılır,
  dolayısıyla kurulu dosyanın doğrulanan son modül olduğu artık söylenemez. Modül çalışmayı sürdürür.
- v2'nin kaydında modül özeti yoktur: v2'de derlenmiş bir eklenti v3'te `outdated` (kaydı yoksa `needs-build`) ve kuruluysa
  `old` görünür. Makinedeki iki gerçek eklentide görüldü; bir kez yeniden derlemek yeter.
- `os.toolchain` `os.files`'ı da kullanır (`exists`); `BuildResult::message` yok: hangi aracın eksik olduğu çıktının satırında,
  iletiyi `forge.workshop` yazar.
- `pkg-config`'e `--print-errors` eklendi: eksik paketin adı günlükte görünür (v2 söylemiyordu).
- Durdurma, çıktının kapanmasını bekler (en çok 2 sn), sonra gruba SIGKILL: böylece SIGTERM'i yok sayan bir torun da biter.
  Normal bitişte beklenmez; arkada bırakılan bir süreç derlemeyi asılı tutmaz.
- `publish` ve `addFolder` depoda kalan bilgiyle çalışır: dosya yolunu atölye vermez. `definitionIn` ayrıdır, çünkü kimliğin
  GStreamer'da boş olduğuna kopyalamadan önce bakılır.
- `os.files` büyüdü: `isFolder`, `copyFile`, `remove`, `writtenAt`/`setWrittenAt`, `treeOf`. `treeOf` bir alt klasörü
  okuyamazsa boş döner; yarım bir klasör sessizce içe alınmaz.
- SDK'nın CMake adı ve istediği paketler `forge.codegen`'de (`kSdkPackage`, `pkgConfigPackages`): üretilen `CMakeLists.txt` ile
  aynı gizi paylaşıyorlar.

## 12. Bilinen sınırlar

- Aynı eklentiyi iki süreç aynı anda derlerse (GUI + CLI) `build/` karışabilir; kilit yok. v2 de yalnız kendi sürecini
  koruyordu.
- İçe alınan bir kaynak klasörünü derlemek, onun `CMakeLists.txt`'ini çalıştırmaktır; v2'deki gibi kullanıcının kendi
  kararıdır.
- `VideoNvmm` yalnız caps metnini seçer; DeepStream yüzey yardımcıları SDK kurulumda DeepStream'siz derlendiği için üretilen
  eklentide yoktur (v2'deki gibi).
- v2'nin `custom-element-sdk/SKILL.md`'sindeki örnek tanım hatalı (§1.1); düzeltmesi 6. adımda MCP ile.
