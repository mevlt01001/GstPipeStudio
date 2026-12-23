# GstPipeStudio v3 — Modül Rehberi (Parnas yöntemiyle)

> Durum: TASLAK, 2. tur. Henüz kod yok. Bu belge v3'ün sıfırdan nasıl kurulacağını anlatır.
> Yöntem: Parnas 1972 (sır saklama), 1979 (uses ilişkisi, alt kümeler), 1985 (A-7E modül rehberi),
> 1986 (rehberi "akılcı tasarlanmış gibi" güncel tutmak).
> Kanıt: `docs/v3/evidence/` (v2 envanteri, Neon incelemesi, Hydrogen doğrulaması). Karar kaydı: bölüm 11.

## 0. Tek ölçüt

Modülerliğin ölçüsü klasör derinliği ya da satır sayısı değildir. Ölçü şu sorudur:

> **"Bu karar değişirse kaç modüle dokunurum?"** Doğru cevap: **bir**.

Her modül, değişmesi muhtemel **bir tasarım kararını** (sırrını) saklar; arayüzü o sırrı ele vermez.
Modül bir **iş paketidir**, bir sınıf değil: küçük ama aynı nedenle değişen kararlar tek modülde durur
(Neon #11). Klasör yapısı bu rehberin ağacını kopyalar ve en son belirlenir.

---

## 1. Voltran: program ailesi

v3 tek bir program değil, birlikte de ayrı ayrı da çalışan bir program ailesidir (Parnas 1976).

| Aslan | Programlar | Ne yapar | Qt? |
|---|---|---|---|
| 1. Motor | `libgps-engine` + `gps-run`, `gps-update`, `gps-inspect`, `gps-monitor`, `gps-import`, `gps-engine-worker`, `gstgpsconf` | Parametreli bir pipeline'ı doğrular, çalıştırır, izler; kayıt bilgisini verir; `gst-launch` metnini içe alır; `.conf`'u derlemeden GStreamer elemanı olarak sunar | Hayır |
| 2. Eleman atölyesi | `libgps-forge` + `gps-element`, `sdk.element` | Özel eleman tanımından kod üretir, derler, yalıtılmış süreçte doğrular, kurar | Hayır |
| 3. Paketleyici | `libgps-ship` + `gps-ship`, `sdk.runtime` | Pipeline'ı başka programların yükleyebileceği `.so` / GstBin eklentisine çevirir | Hayır |
| 4. Stüdyo çekirdeği | `libgps-studio` | Belge, düzenleme kuralları, şablonlar, proje, geçmiş, komutlar (ekransız) | Hayır (zamanlayıcıyı yüz verir) |
| 5. Yüzler | `gstpipestudio` (GUI), `gps-mcp` (yapay zekâ) | Aynı komutları iki farklı yüzden sunar | GUI: Qt Widgets |

**Kullanışlı alt kümeler** (Parnas 1979): yalnız Motor (robotta `.conf` çalıştırmak) · Motor + Atölye (GUI'siz
eleman geliştirmek) · Motor + Paketleyici (CI'da paketlemek) · Motor + Stüdyo + MCP (ekransız yapay zekâ) · hepsi.

---

## 2. Değişmesi muhtemel kararlar (sırlar)

Her satırın **tek** sahibi var. "v2'de" sütunu bugün o kararı bilen yerleri gösterir (Hydrogen doğruladı).

### 2.1 Platform (dış dünya)
| # | Karar | v3 sahibi | v2'de |
|---|---|---|---|
| C1 | GStreamer/GLib C API kullanım kuralları: sürüm farkları (1.16/1.20/…), referans sayımı, `GError` | `gst.base` | `gstcompat.h`, `capstext`, `gstgpsconf`, `session`, `builder`, `modulebin` |
| C2 | Özellik ve caps metni ↔ tipli değer; GType adları; aralık kontrolü; `GParamSpec` kopyalama | `gst.value` | `nativeinfo`, `capstext`, GUI `propertyeditor` + `capsfieldeditor`, `pluginspec`, `gstgpsconf` + `moduleplugin` (`cloneSpec`) |
| C3 | Canlı bir GStreamer pipeline'ı: elemanları kurmak, request/sometimes pad'ler, `pad-added` ile akış sırasında bağlamak, caps filtresi, durum geçişleri, bus, EOS, kapatma, probe'lar, hatayı plan elemanına bağlamak, boş pad'lere geçici uç ya da ghost pad | `gst.pipeline` | `builder`, `session`, `telemetry`, `importer` (bus), `moduleabi` + `moduleplugin` + `modulebin` (üretilen kopya), `common.h` |
| C4 | Kayıt sorgusu; fabrika/pad şablonu/özellik bilgisi; kaynak/çıkış rolü; pad bellek özellikleri ve eklenti meta verisi (genel olarak) | `gst.registry` | `inspector`, `nativeinfo`, `nodes` (`role`), `pluginspec`, `pluginlibrary`, `gst_element_creator`, GUI `pickerpage` |
| C5a | Bir `gst-launch` komut satırının kabuğu: satır birleştirme, ortam atamaları, komut adı ve bayrakları | `doc.launchtext` | `launchtext` |
| C5b | GStreamer ayrıştırıcısının bir açıklamayı nasıl kurduğu ve kurulanın nasıl geri okunduğu | `gst.parse` | `importer` |
| C6 | Alt süreç yönetimi: hangi işin hangi süreçte çalıştığı, yalıtılmış kayıt (`GST_REGISTRY_1_0`, `LD_BIND_NOW`), iptal ve öldürme kademesi, çerçeveleme | `engine.supervisor` | `helperclient`, `common.h`, `executionbackend`, `plugintoolchain`, `gst_engine` |
| C7 | Motor mesajlarının kodlaması (JSON satırları) | `wire` | `wire` + MCP araçlarında elle yeniden serileştirme |
| C8 | Dosya ve klasör yerleri (kullanıcı verisi, eklentiler, SDK, yardımcı programlar); ortamı okur, bu yüzden yalnız kapılar çağırır | `os.places` | `processenv`, `apppaths`, `pluginpaths`, `helperclient` |
| C9 | Atomik yazma, çöp kutusu, geçici dosya | `os.files` | `pipeline/files` + dağınık `QSaveFile` / `moveToTrash` |
| C10 | Kullanıcı tercihlerinin saklanma biçimi | `os.settings` | `Settings`, `processenv` |
| C11 | Derleme sistemi ve derleyici (CMake, Ninja, hata satırı biçimi) | `os.toolchain` | `plugintoolchain`, `modulebuild`, `pipelinecompiler` |
| C12 | DeepStream kurulum yeri, kütüphaneleri, NVMM yüzey yardımcıları, sürücü kontrolü; ayrıca görüntü rozeti kuralı (`nv`/`deepstream` öneki) | `nvidia.*` (rozet: `nvidia.badge`, 2. adım; sürücü kontrolü: 6. adım); SDK kısmı `sdk.element`'te | SDK CMake, `deepstream.h`, `environmentservice`, `startupcheck` |
| C13 | Yerleşim motoru (elkjs/QuickJS) | `layoutengine` (algoritma), `doc.diagram` (belgenin hangi kutuları, pad satırları ve çizgileri çizilir) | `layout/elk` |
| C14 | MCP taşıması (stdio JSON-RPC) | `ai.transport` | `mcpservercore` |
| C15 | Yapay zekâ istemcilerinin kayıt dosyaları (Claude, Codex, Antigravity…) | `ai.clients` | `mcpclientinstaller` |
| C16 | Açık pencerenin öndeki belgesinin başka bir programla nasıl paylaşıldığı: yerel soket, kim bağlanabilir, gönderilen iletiler | `ai.bridge` | `mcpbridge`, `mcpservercore` |
| C17 | Qt Widgets'a dokunan her şey | `qtui` | `gui/*` |

### 2.2 Davranış (gereksinimler)
| # | Karar | v3 sahibi | v2'de |
|---|---|---|---|
| C18 | "Geçerli" ne demek ve ne kadar beklenir (geçici uç şekli, yerleşme ve canlı tolerans süreleri, çalıştırmada durdur → EOS süresi) | `engine.policy` | `session`, `builder`, `documenttiming`, MCP araçları |
| C19 | Ne ölçülür (gecikme, kayıp, yaş) ve örnekleme aralığı | `engine.metrics` | `telemetry`, `session` |
| C20 | `.conf` metin sözdizimi (şablon referanslarını ham kayıt olarak taşır, açmaz) | `doc.conffile` | yazıcı `graph`'ta, okuyucu `conf`'ta |
| C21 | Proje dosyası formatı; bir projenin nasıl kurulduğu, pipeline'ının nasıl eklenip çıkarıldığı | `doc.projectfile` | `projectfile`, `conf` |
| C22 | Şablon kuralları: parametreler (caps alanları dahil), revizyon, parmak izi, şablon dosyalarının yeri ve kütüphane | `doc.templates` | `templates`, `graph`, `templatelibrary`, `templateinstances`, kanvas (`isTemplate` dalları) |
| C23 | Belgeden çalıştırılacak `Plan`'ı çıkarma: şablonları açma, **şablon** parametrelerini uygulama (çalışma anı değerlerini `gst.pipeline` uygular), kaynaktan ulaşılabilen alt grafik, konumları atma | `doc.planning` | `pipeline::executed`, `executionKey`, `conf::read`, `trackedSubplan`, `pipelinecompiler` |
| C24 | Düzenleme kuralları (src-pad algoritması, zincirleme silme, kuyruk ekleme) | `doc.editrules` | `graph`, `pipeline`, `nodes` |
| C25 | Kaydetme, sıcak çıkış yedeği ve sürüm geçmişi politikası | `doc.backups` (yedeğin dosyaları), `doc.hotexit` (ne zaman yazılır, ne zaman gider), `doc.versions` (sürüm geçmişi) | `savetarget`, `backup`, `backupservice`, `versionhistory`, `documenttiming` |
| C26 | Doğrulamanın ne zaman isteneceği (bekleme, eskiyi iptal) | `doc.validationschedule` | `validationsession`, `executioncoordinator` |
| C27 | Şablon kütüphanesi ve fabrika kataloğu önbelleği (nerede, nasıl tazelenir) | `doc.library` | `templatelibrary`, `factorycatalog` |
| C28 | Özel eleman tanım formatı ve kuralları | `forge.spec` | `pluginspec`, sihirbaz, `agent_plugin` metni |
| C29 | Eleman türleri kümesi (filtre, kaynak, çıkış…) ve portlarından istedikleri | `forge.spec` (türlerin kodu: C30) | `archetypes.h`, `pluginspec`, iskelet, sihirbaz |
| C30 | Üretilen kodun şekli (işaretli bölgeler) | `forge.codegen` | `pluginscaffolder` |
| C31 | Eklenti deposu: klasör düzeni, derleme parmak izi, ikili `.so` içe alma, kayıt tazeleme (mtime) | `forge.store` | `pluginlibrary`, `plugintoolchain` |
| C32 | Bir pipeline'ın pakete çevrilmesi: neler denetlenir, ne derlenir, çıktı klasöründe ne durur (gömülü eklentiler, entegrasyon belgesi) | `ship.package` | `export/*` |
| C33 | Runtime ABI sürümü ve fonksiyon tablosu | `sdk.runtime` | `abi.h`, `sdk/runtime/src/pipeline.cpp`, üretilen kod |
| C34 | Stüdyo komutları ve argüman kuralları | `commands` | GUI `commandset` + `contextmenus`, MCP araçları |
| C35 | MCP denetim kaydının biçimi ve yeri | `ai.audit` | `mcpaudit` |
| C36 | Başlangıç ortam kontrolü ve destek raporu | `doc.environment`, `doc.support`, `os.machine` | `startupcheck`, `environmentservice`, `supportreport` |
| C37 | Ekranlar ve görünüm (kutu ölçüleri, yönlendirme tercihleri dahil) | `ui.*` | `gui/*`, `canvasmetrics`, `viewpreferences` |

### 2.3 Yazılım kararları
| # | Karar | v3 sahibi | v2'de |
|---|---|---|---|
| C38 | Grafiğin bellekteki gösterimi | `model.graph` | `graph` (alanların hepsi public) |
| C39 | Motorun girdisi `Plan`'ın gösterimi | `model.plan` | `ExecutionPlan`, `Graph` |
| C40 | Pad kimliği: src pad örneği (şablon + sıra) ve sink request şablonu ayrımı | `model.padkey` | `pads`, `graph`, `names`, `nativepad`, `importer` |
| C41 | Caps seçiminin soyut gösterimi (GType adı içermez) | `model.caps` | `capstext`, `templates`, `nativeinfo`, GUI |
| C42 | Geri alma (undo) gösterimi | `model.history` | `pipeline` |
| C43 | JSON okuma/yazma | `json` | `pipeline/wire/json` |
| C44 | Kutu yerleşimi geometrisi | `geometry` (yerleri belli kutuların arasında yeni bir kutunun yeri) | `boxplacement` |
| C45 | Süreç içi çalıştırma döngüsü: iş parçacığı, bus yoklama aralığı, gözlemci kuyruğunun boyu | `engine.local` | `gstreamer/session.cpp` döngüleri |
| C46 | Fabrika bilgisinin değer gösterimi (giriş, pad şablonu, özellik bilgisi) | `model.catalog` | `inspector` yapıları, GUI katalog modeli |
| C47 | Bir komut satırı aracının süreç tesisatı: tek JSON satırı gerçek stdout'a, `SIGINT`/`SIGTERM` durdurma isteği ve zorla bitiş | `os.cli` | `common.h` (`Output`, `installStopHandler`) |
| C48 | İçe alınan pipeline'ın belgeye çevrilmesi: caps filtresinin bağa katlanması, belge başlığı | `doc.importing` | `importer` |
| C49 | Bir elemandan geçenlerin ham sayaçlarının gösterimi | `model.meter` | `telemetry` |
| C50 | Bir alt süreç nasıl bulunur, başlatılır, beklenir ve bitirilir | `os.process` | `helperclient`, `plugintoolchain` (`QProcess`) |
| C51 | Ev sahibi programla kare alışverişi: uçların kurulması (`appsrc`, `fakesink`), tamponun doldurulması ve okunması | `gst.pipeline` (`frames`) | `export/`'un ürettiği kod (`moduleabi`) |
| C52 | Paketin kendini anlattığı gömülü metin: adı, parametreleri, portları | `ship.manifest` | üretilen C++ tabloları (`moduleabi`) |
| C53 | Paketin çalışan içi: runtime ABI çağrıları canlı bir pipeline'ı nasıl sürer (iş parçacıkları, kilitler, durdurup yeniden başlatma) ve aynı pipeline nasıl eleman olur | `ship.module` | `export/`'un ürettiği kod (`moduleabi`, `gstplugin`) |
| C54 | Canlı bir pipeline'ın durumunun çalıştırma için anlamı: neyin çalıştırmayı bitirdiği, ne olarak ve hangi sözlerle | `engine.verdict` | `gstreamer/session.cpp` `run()`, `export/` (`waitForEos`) |
| C55 | Bir metnin C++ kodunda nasıl yazıldığı | `cppliteral` | `cescape`, `pluginscaffolder` |
| C56 | Yapay zekâya ne sunulduğu: araçlar ve argümanları, kaynaklar, istemler, kılavuz, MCP sürümleri | `ai.tools` | `mcpservercore`, `studio/agents/tools/` |
| C57 | Bir andan bu yana geçen milisaniye: hangi saat (monoton) ve birim nasıl yazılır | `os.clock` | `engine.supervisor`, `engine.local`, `ai.tools` ve testlerdeki ayrı "geçen ms" yardımcıları |
| C58 | Bir çalıştırmanın örneklerinden pencerede ne tutulduğu: dizi, hız, bir kutunun en kötüsü, ölçülen sayının yazılışı | `doc.trend` | `telemetrypanel.cpp`, `elementitem.cpp`'nin `mergeTelemetry`'si |
| C59 | Bir JSON çağrısının argümanları: türleri, hangi değerleri aldığı, yanlış bir çağrıya ne denir | `calls` | `ai.tools`'un `Argument`'ı ve denetimi |
| C60 | Kataloğun bir arama ve üç seçimle süzülmesi: kaynak/süzgeç/hedef, pad türü, alan (sınıfın kelimeleri; DeepStream: NVIDIA'nın) ve seçimlerin komut satırı ile menüdeki adları | `model.factoryfilter` | `pickerpage.cpp`'nin rol, pad ve alan süzgeçleri |
| C61 | Özel elemanın C++ dosyasının parçaları: adları, sırası, hangisinin donuk (desen, tanımdan yazılır) hangisinin boşluk (yazarın) olduğu, her birinin ne işe yaradığı ve işaret satırları | `forge.parts` | `scaffold`'ın `BEGIN/END` bölgeleri |
| C62 | Stüdyonun eleman dili: Python'a benzeyen bir metnin dilbilgisi, her türün kancasında hangi adların ve türlerin bulunduğu, denetimler ve sözleri, her satırın C++ karşılığı, betiğin boşlukta `//|` satırları olarak saklanışı | `forge.script` | — (yeni) |
| C63 | Bir betiğin Scratch benzeri bloklar olarak gösterilişi: her parçanın hangi blok olduğu (türü, ailesi, biçimi, sözleri, tuttuğu yuvalar) ve blokların JSON'u, iki yönde; betik yine C++'ın altındaki gerçek kalır | `forge.blocks` | — (yeni) |
| C64 | Bir tamponun elemanın içinden geçerken uğradığı adımlar: hangi donuk parçalar ve hangi betik satırları birer adımdır, sözleri ve iç içeliği | `forge.way` | — (yeni) |
| C65 | Bir elemanda yazılanın dosyasına ne zaman girebileceği: dosyayı başka program değiştirdiyse ya da yazılamıyorsa metnin nedeniyle birlikte tutulması, yazarın seçmesi | `forge.draft` | — (yeni) |
| C66 | Bir elemanın neyle denendiği: hangi test görüntüsü, önceki ve sonraki karelerin aynı anda nasıl alındığı ve nasıl karşılaştırıldığı | `forge.trial` | — (yeni) |
| C67 | Elle verilen yerin ne kadar yaşadığı: belge açıkken durur, dosyaya yazılmaz (D21), belgenin adımlarıyla aynı sırada geri alınır | `doc.arrangement` | `Graph::Element::x, y`, `pipeline.cpp` (`samePositions`) |
| C68 | İki sürümün nasıl karşılaştırıldığı ve farkın hangi sözlerle söylendiği | `doc.timeline` | `versionhistory` |
| C69 | Bir yapay zekâ istemcisinin öndeki belgeye ne zaman ne yapabildiği: çalışırken, bir soru açıkken ya da görmediği bir hâl üzerinde hiçbir şey; her değişiklik geri alınabilen bir adımdır | `ui.aiguest` | `mcpbridge` |
| C70 | Kullanıcının neleri seçebildiği ve bir yapay zekâ istemcisinin bağlı, başka bir stüdyoya bağlı ya da bağsız oluşunun nasıl gösterildiği | `ui.settings` | `Settings`, `ViewPreferences` |
| C71 | Algılayıcı gibi davranan elemanın görüntüde neyi nerede var saydığı ve bunu tampona nasıl yazdığı (GStreamer'ın ilgi bölgesi meta verisi) | `gst.pretend` | — (yeni) |
| C72 | Bir insanın yazdığı sözlerden bir adın nasıl yapıldığı: küçük harf, rakam ve alt çizgi; "Kırmızı" `kirmizi` olur | `identifier` | — (yeni; önce `ship.package`'in içindeydi) |
| C73 | Caps'in bir bakışta hangi alanlarının önemli olduğu (boyut, format, hız, bellek) ve bunların nasıl yazıldığı | `model.capswords` | kanvastaki `capslabel` |
| C74 | Bir görüntü sink'inin penceresini nasıl istediği ve ona görünmeyen bir pencerenin nasıl verildiği (X11) | `gst.unseen` | — (yeni) |

## 3. Değişmeyeceğini varsaydığımız şeyler

Bunlardan biri değişirse rehberin kendisi değişir.
- Pipeline bir GStreamer grafiğidir: elemanlar fabrikadan yaratılır, özelliklerle ayarlanır, pad'lerden bağlanır.
- Çalışma anında değişen parametre = bir elemanın bir özelliği. Caps alanı parametreleri yalnız şablon açılırken uygulanır.
- Hedef platform Linux; dil C++20, istisnasız (Google C++ stili: [style-google.md](style-google.md)).
- **Kullanıcı ya da üretici elemanına göre dallanma yoktur.** Motor yalnız GStreamer'ın temel tesisat elemanlarını
  adıyla bilir (`queue`, `typefind`, `fakesink`, `capsfilter`, `appsrc`). NVIDIA gibi ayrımlar, kayıttaki genel
  bilgilerden (pad bellek özellikleri, eklenti adı/paketi/sınıfı) arayüzde süzülerek yapılır. Tek istisna v2'nin
  `gps-inspect` sözleşmesindeki görüntü rozetidir (`nvidia`): kuralı yalnız `nvidia.badge` bilir, hiçbir davranış ona dallanmaz.

---

## 4. Modül hiyerarşisi (A-7E)

**Kural:** yalnız yapraklarda kod vardır; ara düğümler gruplamadır. Bir yaprağın değişkenleri (her komut, her
eleman türü, her paket hedefi) aynı modülün içinde ayrı dosyalardır, ayrı modül değildir (Neon #11).

### 1. Platformu saklayanlar
- `gst.base` (C1) · `gst.value` (C2) · `gst.pipeline` (C3) · `gst.registry` (C4) · `gst.parse` (C5b) · `gst.pretend` (C71) · `gst.unseen` (C74)
- `engine.supervisor` (C6) · `wire` (C7)
- `os.places` (C8) · `os.files` (C9) · `os.settings` (C10) · `os.toolchain` (C11) · `os.cli` (C47) · `os.process` (C50) · `os.clock` (C57)
- `nvidia.*` (C12) · `layoutengine` (C13) · `ai.transport` (C14) · `ai.clients` (C15) · `ai.bridge` (C16) · `qtui` (C17)

### 2. Davranışı saklayanlar
- **Motor:** `engine.policy` (C18), `engine.metrics` (C19), `engine.api` (motorun sözleşmesi), `engine.verdict` (C54), `engine.local` (aynı süreçte uygulama)
- **Belge:** `doc.conffile` (C20), `doc.projectfile` (C21), `doc.templates` (C22), `doc.planning` (C23), `doc.launchtext` (C5a), `doc.importing` (C48), `doc.editrules` (C24), `doc.backups`, `doc.hotexit`, `doc.versions` (C25), `doc.timeline` (C68), `doc.editops` (düzenlemelerin JSON işlemleri: MCP, `gps-doc`, arayüz), `doc.view` (C37'nin ekransız kuralları), `doc.validationschedule` (C26), `doc.library` (C27), `doc.environment` (C36), `doc.trend` (C58), `doc.session` (bir belgenin parçalarını birleştiren sahip)
- **Atölye:** `forge.spec` (C28, C29), `forge.codegen` (C30), `forge.store` (C31), `forge.workshop` (oluştur → derle → doğrula → kur akışı)
- **Paketleyici:** `ship.package` (C32), `ship.manifest` (C52), `ship.module` (C53)
- **Komutlar ve yüzler:** `commands` (C34), `ai.audit` (C35), `ai.tools` (C56), `ui.*` (C37)

### 3. Yazılım kararlarını saklayanlar
- `model.graph` (C38) · `model.plan` (C39) · `model.padkey` (C40) · `model.caps` (C41) · `model.capswords` (C73) · `model.history` (C42) · `model.meter` (C49) · `json` (C43) · `geometry` (C44) · `cppliteral` (C55) · `identifier` (C72)

### 4. Dışarıya verilen kütüphaneler
- `sdk.element` — özel eleman yazarlarının bağlandığı kütüphane (v2'deki hâli iyi; korunur).
- `sdk.runtime` (C33) — paketlenmiş pipeline'ı yükleyen kütüphane.

---

## 5. Kilit arayüzler (taslak)

Hiçbirinde GStreamer, Qt ya da JSON tipi görünmez.

```cpp
// model.plan – a runnable pipeline. No positions, no template instances, no unresolved parameters.
struct Plan {
    struct Element { std::string name, factory; std::map<std::string, std::string> props;
                     std::map<std::string, int> requestSrc; };   // Request src pads to create before linking
    struct Link    { SrcPadKey src; SinkPadKey sink; std::string caps;
                     std::map<std::string, std::string> sinkPadProps; };
    struct Param   { std::string name, element, property; };     // run-time parameters: element properties only
    std::vector<Element> elements; std::vector<Link> links; std::vector<Param> params;
};

// engine.api – what the engine does, as two faces (ISP; step2-isolation-validation.md §1).
// engine.local implements it in this process; engine.supervisor in child processes.
class Catalog {                                       // registry questions
public:
    virtual ~Catalog() = default;
    virtual EngineInfo  version() = 0;
    virtual FactoryList factories() = 0;
    virtual std::variant<FactoryInfo, std::string> factory(const std::string& name) = 0;
    virtual std::variant<std::vector<std::string>, std::string> compatible(const std::string& caps) = 0;
    virtual CapsResult  caps(const std::string& text) = 0;
    virtual std::variant<FactoryList, std::string> pluginFile(const std::string& path) = 0;  // isolated registry
    virtual void        refresh() = 0;                // step 4: plugins changed on disk
};
class Runner {                                        // pipeline work
public:
    virtual ~Runner() = default;
    virtual Report       validate(const Plan&, const ValidateOptions&, const CancelToken&) = 0;
    virtual RunHandle    run(const Plan&, const ParamValues&, const RunOptions&, std::shared_ptr<RunObserver>) = 0;  // RunOptions::measure: RunObserver::sample
    virtual std::variant<Imported, std::string> import(const std::string& launchText, long probeMs) = 0;
};
class Engine : public Catalog, public Runner {};
// RunObserver is called from a bounded queue, never from GStreamer's threads; it must not block or throw.
```

`Catalog` ve `Runner`'ın iki gerçek uygulaması olduğu için soyut sınıflardır. **Yalıtım bir garantidir, sözleşmenin parçası
değildir:** `engine.local` aynı sonuçları verir ama takılan bir elemanı öldüremez; bu yüzden onu yalnız kendisi
zaten ayrı bir süreç olan CLI'lar ve testler kullanır. GUI, MCP ve atölye `engine.supervisor` kullanır.

`forge.workshop` tek uygulamalı bir **somut** sınıftır (sanal metot yok): `list()`, `create(spec)`, `update(id, spec)`,
`build(id, satır, dur)`, `install(id)`, `importFolder(klasör)`, `importModule(dosya)`. `build` bloklar ve bir modülü kurmaz;
`install` yalnız doğrulanmış modülü kurar.

`ship.package` tek bir **işlevdir**: `package(katalog, sipariş, yerler, satır, dur)`. Bloklar; her şey hazır olup kütüphane yalıtılmış bir
süreçte yüklenene kadar çıktı klasörüne dokunmaz.

---

## 6. Uses hiyerarşisi

"A, B'yi kullanır" = "A'nın doğruluğu B'nin doğru çalışmasına bağlıdır"; "çağırır" ile aynı şey değildir.
Seviye = 1 + kullandığı modüllerin en yüksek seviyesi (seviye 0, modüllerimizden hiçbirini kullanmaz).

```text
L0  json · cppliteral · identifier · model.padkey · model.caps · model.meter · gst.base · os.cli · os.clock · os.files · os.process · os.settings · nvidia.badge · doc.launchtext · qtui
L1  ai.bridge · model.plan · model.graph · model.catalog · os.places · os.toolchain · forge.spec · ship.manifest · ai.transport · ai.clients · ai.audit · sdk.runtime
L2  engine.api · gst.value · doc.conffile · doc.importing · model.history · forge.codegen · forge.store · layoutengine · geometry · sdk.element
L3  wire · gst.pipeline · gst.parse · gst.registry · engine.policy · engine.metrics · doc.templates · doc.timeline · forge.workshop
L4  doc.projectfile · engine.verdict · engine.supervisor · doc.planning · doc.editrules · doc.library · ship.package
L5  engine.local · doc.session · doc.validationschedule · doc.environment · ship.module
L6  ai.tools · commands
L7  ui.*
L8  kapılar: gps-run/update/inspect/monitor/import · gps-engine-worker · gstgpsconf · gps-element · gps-ship · gps-mcp · gstpipestudio
```

Önemli bağlar:
- `engine.supervisor` → `wire`, `engine.api`, `engine.policy`, `os.files`, `os.process` (yollar kapıdan gelir; alt süreçte `gps-engine-worker` çalıştırır; işçi `engine.local`'i kullanır).
- `doc.*` ve `forge.workshop` motoru yalnız **arayüzden** (`engine.api`, L2) kullanır; hangi uygulamanın verileceğine kapı karar verir.
- `doc.conffile` şablonları açmaz (ham kayıt); `doc.templates` parmak izi için `doc.conffile`'ı kullanır; `doc.planning` ikisini kullanır. v2'deki `conf ↔ templates` döngüsü böylece yok.
- `gst.pipeline` ham sayar (`model.meter`), `engine.metrics` (C19) onlardan rapor edilen sayıları çıkarır; ikisi birbirini kullanmaz.
- `gst.pipeline` politikayı kullanmaz: süreleri ve geçici uç kararını `engine.local` `engine.policy`'den okuyup ona seçenek olarak verir. Politika saf kuraldır (sayılar + `Report`'tan karar).
- `engine.verdict` hem `engine.local`'a hem `ship.module`'e hizmet eder: çalışan bir pipeline'a ikisi aynı hükmü verir. `engine.policy`'de değildir, çünkü o GStreamer'ı bilmez.
- `gst.parse` `gst.pipeline`'ı kullanmaz: yoklamada ayrıştırıcının kurduğu pipeline'ın kendisi oynatılır. İkisi pad'leri aynı iki kuralla adlandırır (`gst.value::padOrigin`, `model.padkey`).
- `ship.module` ev sahibinin sürecinde yaşar: motoru kullanır, `ship.package`'ı tanımaz. Paketin planı `wire`'ın biçimiyle gömülür.
- `ship.package` → `engine.api` (katalog soruları), `os.toolchain`, `ship.manifest`, `wire`; belge bilmez (planı kapı çıkarır), GStreamer bilmez. Paket motorun Qt'siz çekirdeğini **statik** bağlar, kurma kodu üretmez. `ship.module`'ü kod olarak değil, **kit** (derlenmiş arşiv + `package.cmake`) olarak kullanır.
- Motor CLI'ları `.conf` okumak için `doc.conffile` + `doc.templates` + `doc.planning` kullanır; bu yüzden `doc.*` Qt'sizdir.

Kurallar: döngü yok; yalnız aşağıyı kullan; kapılar kurulum yapar ama iş kuralı içermez.

---

## 7. Süreç yapısı (çalışırken orkestrasyon)

`engine.supervisor` beş süreç ömrünü bilir (derleme `os.toolchain`'indir); v2'de bu bilgi beş ayrı yere dağılmıştı:

| İş | Süreç | Neden |
|---|---|---|
| Yeni eklenti dosyasını yoklamak (`pluginFile`) | Her seferinde **yeni** `exec` edilen işçi, boş kayıtla (`GST_REGISTRY_1_0=<geçici>`, `LD_BIND_NOW=1`) | Kayıt süreç başına tektir; yüklenen eklenti geri alınamaz. `gst_init` sonrası `fork` güvenli değildir |
| Doğrulama | Bir seferde bir işçi; yenisi gelince eskisi `SIGTERM` → `SIGKILL` | Takılan bir akış iş parçacığı `NULL` durumunda kilitlenebilir; tek kesin çare süreci öldürmek |
| Kayıt sorguları | Uzun ömürlü bir işçi | Hız |
| İçe alma (`import`) | Her seferinde yeni bir işçi | Yabancı bir açıklamanın yüklediği eklenti çökebilir ya da kilitlenebilir; içe almalar seyrek |
| Paketi yoklamak | Yeni eklenti dosyası gibi (`pluginFile`) | Aynı neden |
| Paketin çalışması | Ev sahibi programın kendi süreci; yalıtım yok | Ev sahibi bunu bilerek seçer |
| Derleme (`cmake`, `pkg-config`) | Her komut için yeni bir süreç grubu (`os.toolchain`) | Durdurulunca `make` ve `g++` de bitmeli |
| Çalıştırma / izleme | Her `RunHandle` için ayrı işçi; örnekler akış halinde | Kullanıcı durdurana kadar sürer; bir çalıştırma diğerini çökertemez |

- MCP ayrı süreçtir; GUI açıksa `ai.bridge` ile öndeki belgeyi paylaşır (araçlar yine `gps-mcp`'de çalışır), değilse kendi ekransız oturumunu açar.
- Hepsini **program kapısı** kurar ve bağlar; hiçbir modül kardeşini kendisi bulmaz.

---

## 8. v2'den dersler (ölçülmüş durum → v3 karşılığı)

| v2 | v3 |
|---|---|
| Dışa aktarma, kurma algoritmasını üretilen C++ içinde yeniden yazıyor | Paket `gst.pipeline`'ı statik bağlar; kurma sırrının tek sahibi kalır. Paket yalnız sınır portlarını, pad şablonlarını ve ABI yapıştırıcısını üretir |
| GType adları ve özellik türleri GUI'de ayrıca kodlanmış | GType yalnız `gst.value`'da; GUI soyut tür görür |
| Kaynak/çıkış rolü dört yerde hesaplanıyor | `gst.registry` bir kez hesaplar |
| "nv" öneki hem motor hem GUI'de (üreticiye göre dallanma) | Davranışta önek kuralı yok. Tek istisna görüntü rozeti: kuralın tek sahibi `nvidia.badge` (L0, saf), `gst.registry` onu `FactoryEntry::nvidia`'ya yazar (v2 `gps-inspect` sözleşmesi) |
| MCP araçları motor JSON'unu elle yeniden serileştiriyor | MCP aracı `commands`'ın adaptörü; kodlama yalnız `wire`'da |
| Zaman aşımı sabitleri onlarca yerde | Süreler `engine.policy`, `doc.validationschedule`, `engine.supervisor`'da |
| Atölye ve paketleyici Qt Gui + Network istiyor | `forge` ve `ship` Qt'siz |
| `.conf` yazıcısı ve okuyucusu ayrı; `conf ↔ templates` döngüsü | `doc.conffile` tek modül, döngü yok |
| Kod tutan üst klasörler alt modülleri dışarı itti | Yalnız yapraklarda kod |
| Ürün belgesi diskte olmayan klasörleri anlatıyor | Rehber kodla aynı commit'te güncellenir ve denetlenir |

---

## 9. Kurulum sırası (her adım kullanılabilir bir alt küme)

Her adımda: **arayüz → sözleşme testi → uygulama.**

1. **Motor çekirdeği:** `json`, `model.padkey`, `model.caps`, `model.plan`, `model.graph`, `gst.base`, `gst.value`, `gst.pipeline`, `engine.policy`, `engine.api` (yalnız `run`), `engine.local`, `wire` (yalnız `RunResult`), `doc.conffile`, `doc.planning` (şablonsuz) → `gps-run pipeline.conf x=y`, v2 sözleşmesiyle. *İlk aslan.* Ayrıntı: `step1-engine-core.md`.
2. **Yalıtım, doğrulama, kayıt, şablonlar:** `model.catalog`, `nvidia.badge`, `os.files`, `gst.registry`, `wire` (tamamı), `engine.supervisor`, `gps-engine-worker`, `doc.templates` → `gps-update`, `gps-inspect`, `gstgpsconf`; CLI'lar şablonlu `.conf`'ları da çalıştırır. Alt adımlar 2a–2e; ayrıntı: `step2-isolation-validation.md`. (`os.places` 6. adıma kalır.)
3. **İzleme ve içe alma:** `engine.metrics`, `gst.parse`, `doc.launchtext`, `doc.importing` → `gps-monitor`, `gps-import`. Ayrıntı: `step3-metrics-import.md`.
4. **Eleman atölyesi:** `sdk.element`, `os.toolchain`, `forge.*` → `gps-element new|update|list|build|install|import`. Alt adımlar 4a–4c; ayrıntı: `step4-element-workshop.md`.
5. **Paketleyici:** `engine.verdict`, `ship.manifest`, `ship.module`, `ship.package`, `sdk.runtime` → `gps-ship`. Alt adımlar 5a–5c; ayrıntı: `step5-packager.md`.
6. **Stüdyo çekirdeği + MCP:** `doc.editrules`, `doc.session`, `os.places`, `ai.*` (köprü hariç) → ekransız `gps-mcp`. Alt adımlar 6a–6c; ayrıntı: `step6-studio-mcp.md`.
7. **GUI:** kalan `doc.*` (`projectfile`, `validationschedule`, `library`, `environment`), `model.history`, `commands`, `qtui`, `ui.*`, `layoutengine`, `ai.bridge` → `gstpipestudio`.

---

## 10. v3 çalışma kuralları

1. Her modül başlığında: iş cümlesi + **sakladığı sır** + bu rehberdeki C numarası. Sözleşme modülleri (`engine.api`) yalnız arayüz taşır ve bundan muaftır.
2. Arayüz koddan önce yazılır; her soyut arayüzün sözleşme testi vardır (`engine.local` ve `engine.supervisor` aynı testten geçer).
3. Bir sırrı bilen ikinci modül mekanik olarak yakalanır: GType adları yalnız `gst.value`'da, `GST_REGISTRY_1_0` yalnız `engine.supervisor`'da, zaman aşımı sabitleri yalnız sahiplerinde, JSON anahtarları yalnız `wire`'da.
4. Rehber ile kod aynı commit'te değişir.
5. Kapılar kurulum dışında iş kuralı içermez.

---

## 11. Karar kaydı (2. tur)

Neon (Parnas incelemesi) ve Hydrogen (v2 doğrulaması) bulgularının hangisinin nasıl işlendiği:

| Bulgu | Karar |
|---|---|
| Neon #1 süreç yalıtımı GStreamer gerçekleriyle çelişiyor | **Kabul.** `engine.supervisor` üç süreç ömrüyle; `gst.registry`'den çatallama çıkarıldı; yalıtım garanti olarak tanımlandı |
| Neon #2 `assemble/drive/probe` akış adımına göre bölme | **Kabul.** Aynı canlı veri yapısını (bin, pad tablosu, kilit, bus) paylaşıyorlar → tek `gst.pipeline` |
| Neon #3 `Plan`'de `requestSrc` yok; caps parametreleri sınırda yanlış | **Kabul.** `requestSrc` eklendi; parametre değerleri `doc.planning`'de uygulanır; çalışma anı parametresi yalnız eleman özelliği |
| Neon #4 paket için pad şablonları, sink ghost pad'leri, `appsrc`/`fakesink`, statik bağlama | **Kabul.** `ship.package` (C32) bunları sahiplenir; `gst.pipeline` hem sink hem src boş pad'leri ghost'lar |
| Neon #5 döngü ve seviye hataları | **Kabul.** `conffile` ham sözdizimi; seviyeler yeniden hesaplandı; SDK'lar ve köprü DAG'a eklendi |
| Neon #6 kurulum sırası | **Kabul.** Yalıtım ve şablonlar 2. adıma, `gstgpsconf` 2. adıma, `sdk.element` 4. adıma |
| Neon #7 çift sahipli sırlar | **Kabul.** Her sır tek satır; her yaprağa C numarası |
| Neon #8 eksik sırlar | **Kabul.** Köprü, sürüm geçmişi, eklenti deposu, katalog önbelleği, ortam kontrolü eklendi |
| Neon #9 arayüzlerde iptal, içe alma sonucu, gözlemci ömrü; `Workshop` sanal olmamalı | **Kabul.** |
| Neon #10 `memory:NVMM` tek başına yetmez; temel tesisat adları kaçınılmaz | **Kabul.** §3 daraltıldı; kayıt hem bellek özelliklerini hem eklenti meta verisini verir |
| Neon #11 her değişken ayrı modül olmasın; küçük modüller birleşsin | **Kabul.** Değişkenler modül içinde dosya; `policy.run` + `policy.validation` → `engine.policy`; entegrasyon belgesi `ship.package`'a |
| Neon #11 "doğrulama zamanlaması yalnız GUI'nin işi" | **Ret.** MCP de belgeyi düzenleyip doğrulama istiyor; iki yüz ortak kullandığı için `doc`'ta kalır |
| Neon #12 gözlemci çağrılarının koşulları | **Kabul.** Sınırlı kuyruk; engellemez, istisna atmaz |
| Hydrogen düzeltmeleri (C5/C8/C23/C27/C31, rol 4 yerde, ata kuralı ayrıntısı) ve eksik 10 yer | **Kabul.** "v2'de" sütunları güncellendi |

Adım 1 tanımından geri gelen değişiklikler (C45, `RunOptions`, C23 paylaşımı, sözleşme modülü muafiyeti, 1. adım listesi): `step1-engine-core.md` §13.

Adım 2 tanımından geri gelen değişiklikler (`Catalog`/`Runner`, C46, `nvidia.badge`, dördüncü süreç ömrü, `os.places`'in 6. adıma kalması, `gps-update` adı, seviye kayması): `step2-isolation-validation.md` §10–§11.
