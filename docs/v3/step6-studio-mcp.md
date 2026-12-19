# v3 Adım 6 — Stüdyo çekirdeği ve MCP

> Durum: 6a, 6b ve 6c bitti (§3–§5 yazılan koda göredir; 6c'ye şablon araçları eklendi, §5.3). Carbon incelemesi işlendi (§11).
> Rehber: `module-guide.md` §1 (4. ve 5. aslan), §2 (C8, C14, C15, C24, C35), §6, §9'daki 6. adım satırı.
> Önceki adım: `step5-packager.md`. v2 kaynakları: `studio/agents/`, `studio/mcptool/`, `gps-mcp.cpp`, `processenv.h`,
> `studio/apppaths/`, `pipeline/graph/`, `agent_plugin/gstpipestudio/`, `tests/cli/cli_mcp_test.py`.

## 0. Sınır ve kabul testleri

Bir yapay zekâ istemcisi (Claude, Codex, Antigravity) `gps-mcp`'yi başlatır; bellekteki bir pipeline belgesini kurar, doğrular,
ölçer, `.conf` olarak kaydeder, gerekirse özel eleman yazar ve paketler. Pencere yoktur, Qt yoktur.

| Alt adım | Ortaya çıkan | Kabul testleri |
|---|---|---|
| 6a Belge | `doc.editrules`, `doc.session`: bir belge açılır, düzenlenir, doğrulanır, kaydedilir | `editrules_test`, `session_test` |
| 6b MCP | `gps-mcp`: pipeline araçları | v2'nin `cli_mcp_test.py`'si (1–7. bölümler; tek fark §1.1), `cli_mcp_pipeline_test.py` (§6) |
| 6c Atölye, paket, kayıt | Kalan araçlar; `--install-client` ve ötekiler | v2 testinin 8. bölümü, `clients_test`, `cli_mcp_build_test.py` |

Sonunda 16 araç olur: v2'nin 13'ü ile `open_pipeline`, `save_pipeline`, `get_custom_plugin_code`.

**Kapsam dışı.** Ölçüt önceki adımlardaki gibi: kullanıcısı olmayan modül açılmaz. Rehberin 6. adım satırı "`doc.*`" der, ama
aşağıdakilerin tek kullanıcısı GUI'dir:

| Ne | Ne zaman | Neden |
|---|---|---|
| `model.history` (geri alma) | 7 | Geri alan kullanıcıdır; MCP'de geri alma aracı yok (v2'de de yok) |
| `commands` (C34) | 7 | GUI komutları menü, kısayol ve etkinlik durumudur; metin argümanlı MCP araçlarıyla paylaşacakları şey `doc.session`, `doc.editrules`, `forge.workshop`, `ship.package`'ın kendisidir |
| `doc.validationschedule` | 7 | Yazarken kendiliğinden doğrulama; MCP doğrulamayı kendisi ister |
| `doc.savepolicy`, `doc.projectfile`, `doc.library`, `doc.environment` | 7 | Sıcak yedek, sürüm geçmişi, proje, kütüphane ekranı, başlangıç kontrolü, destek raporu |
| Kuyruk ekleme, araya sokma, değiştirme, kopyala/yapıştır | 7 | `doc.editrules`'a GUI'yle eklenir |
| Şablon **yazma** (referans biçimi, parmak izi, eşitleme) | 7 | MCP şablon üretmez; açtığı `.conf`'taki referansları olduğu gibi taşır |
| `ai.bridge` (açık pencereye bağlanma) | 7 | Bağlanacak pencere yok. `--headless` bayrağı kabul edilir, bugün etkisizdir |

## 1. v2 sözleşmeleri

### 1.1 Korunanlar

- **Taşıma:** her satırda bir JSON-RPC 2.0 iletisi; stdin/stdout. Yöntemler: `notifications/initialized`, `initialize`, `ping`, `tools/list|call`,
  `resources/list|read`, `prompts/list|get`. Bildirime (`id`'siz yöntem) yanıt yoktur.
  Bilinmeyen yöntem `-32601`, bozuk JSON `-32700`, bilinmeyen kaynak ya da istem `-32602`.
- **Araç adları ve argümanları** (13 araç), `edit_pipeline`'ın on işlemi, takma ad (`id` ya da `alias`), `null` = varsayılana dön.
- **Araç yanıtı:** `{"content":[{"type":"text","text":…}],"isError":…}`; `text` JSON ya da düz yazıdır.
- **Kaynaklar** (`gps://guide/…` üç, `gps://workspace/…` iki) ve **istemler** (üç).
- **Denetim kaydı:** `mcp_audit.jsonl`, aynı anahtarlar (`seq`, `timestamp`, `pid`, `clientName`, `clientVersion`, `mode`, `method`,
  `toolOrResource`, `requestJson`, `responseJson`, `durationMs`, `ok`, `errorSummary`); `initialize`, `tools/call`, `resources/read`, `prompts/get` yazılır.
- **Seçenekler:** `--headless`, `--audit-dir`, `--client-status`, `--install-client`, `--uninstall-client`, `--home`,
  `--command`, `--help`/`-h`; `--seçenek değer` ve `--seçenek=değer`. Yanıtları: `{"clients":[{id,displayName,configPath,detected,
  installed}]}`, `{"ok":true,"installed":[…],"skipped":[…]}`, `{"ok":true,"removed":[…]}`; `all` yalnız bulunan istemcileri kaydeder.
  Kaydedilen komut, verilmemişse çalışan `gps-mcp`'nin tam yoludur. `--home` verilince `PATH`'e bakılmaz.
- **Yerler:** `GPS_USER_DIR` (altında `plugins`, `data/templates`, `state/mcp`), `GPS_MCP_AUDIT_DIR`, `GPS_ELEMENT_SDK_DIR`, `GPS_PACKAGE_KIT_DIR`, `GPS_TEMPLATE_PATH`,
  `GPS_AGENT_PLUGIN_DIR`; yoksa `$XDG_DATA_HOME/GstPipeStudio/gstpipestudio/{plugins,templates}` ve
  `$XDG_STATE_HOME/GstPipeStudio/gstpipestudio/mcp` (değişkenler boşsa `~/.local/share`, `~/.local/state`).

**Bilerek değişen üç şey:**

1. **Konum yok.** `graph` içinde `x`, `y` ve `pads` bulunmaz; `add_element`'in `x`/`y`'si ile `auto_align` kabul edilir,
   etkisizdir. Konum v2'de de kaydedilmiyordu, v3'te görünümün işidir (C37). v2 testindeki "kutular üst üste binmez"
   denetimi bu yüzden çıkar. `pads` çıktığı için yanıt kısalır: v2 her elemanın her pad'inin bütün caps metnini yollar
   (yalnız `videotestsrc` için 1,3 KB).
2. **Motor yanıtları CLI'larla aynı JSON'dur.** v2 onları elle yeniden yazıyordu (rehber §8); artık `wire` yazar.
   `validate_pipeline` ↔ `gps-update`, `inspect_element` ↔ `gps-inspect element`, atölye araçları ↔ `gps-element`,
   `export_pipeline_so` ↔ `gps-ship`. Yanıtları okuyan bir dil modelidir; anahtarlar kılavuzda yazar.
3. **Daha çok şey reddedilir** (§1.2 #1–3). v2'nin sessizce yuttuğu yanlışlar artık anında ve nedeniyle döner.

### 1.2 v2'nin kusurları ve v3'te ne olduğu

"(ö)" ile işaretlenenler v2'nin derlenmiş `gps-mcp`'siyle ölçüldü (2026-12-10).

| # | v2 | v3 |
|---|---|---|
| 1 | Olmayan fabrika, olmayan özellik, olmayan pad adı, olmayan elemana `expose_param`: hepsi **`ok: true`** (ö) | İşlem reddedilir; ileti neyin olmadığını söyler |
| 2 | **`tee` kullanılamıyor:** Request src pad'i istemenin yolu yok. `src_%u` ve `src_0` doğrulamada "never created it", ikinci dal "connect failed", `src_%u#0` "not-linked" (ö) | `connect` pad'i kendisi ister (§3.2) |
| 3 | Tanınmayan argüman yok sayılır; `value`'su unutulmuş `set_property` özelliği **sıfırlar** (ö) | İkisi de reddedilir; sıfırlamak için açıkça `null` |
| 4 | `add_gst_launch` işlem grubunun dışında, en sonda çalışır. Başarısız olsa da `ok: true`; o sırada doğrulama sürüyorsa 15 sn bekler, hiçbir şey eklemez, yine `ok: true` (ö) | Sırası gelince, grubun içinde çalışır; başarısızsa grup geri alınır |
| 5 | Düzenlemeden sonra `get_pipeline_state` eski doğrulamayı gösterebilir | Her düzenleme doğrulamayı geçersiz kılar: `validation: null` |
| 6 | Çalışan bir araç durdurulamaz; o sırada hiçbir ileti okunmaz | `notifications/cancelled` durdurur; `ping` hemen yanıtlanır |
| 7 | stdin kapanınca süren isteğin yanıtı **kaybolur** (ö) | Alınmış istekler bitirilir, sonra çıkılır; hemen bitirmek için `SIGTERM` |
| 8 | Sonuç pencere olmadan diske inemez: belge yalnız bellektedir, tek çıkış `.so`'dur | Yeni araçlar `open_pipeline`, `save_pipeline` |
| 9 | Dosya okuyamayan bir istemci (Claude Desktop) üretilen C++'ı göremez, yalnız yolunu görür | Yeni araç `get_custom_plugin_code` |
| 10 | `search_elements`'in `caps` süzgeci, bilgisi önbellekte olmayan elemanı **eler**ken onu eşleşmiş sayar: `memory:NVMM` → 713 sonuç, ilki `3gppmux` (ö) | Öteki süzgeçleri geçen her adayın pad şablonlarına bakılır. Ölçüldü: 1395 elemanın tamamı ilk seferde 2,3 sn, sonra 0,9 sn |
| 11 | Arama sonucu ada göre sıralı: `videotestsrc` arayınca ilk sonuç `nvvideotestsrc` (ö) | Adı tam tutan, sonra adı onunla başlayan, sonra adında geçen, sonra ötekiler |
| 12 | `generate_host_integration_prompt`'un ve `runtime-so-handoff` becerisinin örnek kodu derlenmez: `Pipeline pipe; pipe.open(…)`; gerçek işlev statiktir | Metin `ship.package`'ın `INTEGRATION.md`'sinden gelir; tek sahip |
| 13 | `custom-element-sdk` becerisindeki örnek tanım açılmıyor (`step4` §1.1); `gps://guide/element-sdk` aynı yanlış anahtarları (`defaultValue`, `minValue`), `gps://guide/runtime-sdk` #12'deki yanlış çağrıyı öğretir | Dördü de düzeltilir; bir test örneği `forge.spec`'e okutur |
| 14 | İşlemlerin listesi üç yerde: kod, araç şeması, kılavuz; şema alanları söylemez | Tek çizelge (`ai.tools`); şema ve kılavuz ondan üretilir |
| 15 | Codex kaydı bölümün **tamamını** yeniden yazar: kullanıcının eklediği `env`, `args` silinir | Yalnız `command` satırı değişir |
| 16 | JSON kayıt dosyası ayrıştırılıp baştan yazılır: anahtarlar alfabetik sıraya girer, büyük sayılar yuvarlanır | Sıra ve sayılar yazıldığı gibi kalır (v3'ün `json`'u ikisini de saklar) |
| 17 | Denetim kaydı herkesçe okunabilir (0644); içinde `rtsp://kullanıcı:parola@…` olabilir | 0600 |
| 18 | Aynı kayıt iki dosyaya yazılır (`.jsonl`, `.log`); `.log`'u okuyan yok | Yalnız `.jsonl` |
| 19 | 8 KB'lık kılavuz her oturumda `instructions` içinde yollanır, sonra `get_studio_manual` ile bir daha | `instructions`: ilk üç bölüm (belge, kurallar, döngü) ve gerisinin yeri |

## 2. Modüller

| Modül | Sır | Seviye | Doğrudan kullandıkları | Alt adım |
|---|---|---|---|---|
| `model.padkey` (büyür) | C40; bir pad adının bir şablona uyup uymadığı (`fitsTemplate`) | L0 | — | 6a |
| `model.graph` (büyür) | C38; yerinde değiştirme, hangi şablon kaydının referans olduğu | L1 | değişmez | 6a |
| `doc.editrules` (yeni) | C24: bir belgenin nasıl düzenlendiği; hangi pad'in seçildiği; bir eleman gidince neyin gittiği | L3 | engine.api, model.catalog, model.graph, model.padkey | 6a |
| `doc.templates` (büyür) | C22; klasörü olmayan (kaydedilmemiş) bir belgede `/templates`'e bakmaz | L3 | değişmez | 6a |
| `doc.planning` (büyür) | C23; `planOfDocument`, `reached` | L4 | değişmez | 6a |
| `doc.session` (yeni) | Bir belgenin ömrü: dosyası, kaydedilmemiş değişikliği, son doğrulaması | L5 | doc.conffile, doc.planning, engine.api, model.catalog, model.graph, model.plan, os.files | 6a |
| `wire` (büyür) | C7; `Graph`, arama sonucu | L3 | + model.graph | 6a, 6b |
| `json` (büyür) | C43; bir `Value`'yu ve hazır bir JSON metnini yazma | L0 | — | 6b |
| `os.files` (büyür) | C9; `makeFolder` | L0 | — | 6b |
| `os.places` (yeni) | C8 | L1 | os.cli, os.files | 6b |
| `ai.transport` (yeni) | C14: ileti çerçevesi, iş parçacıkları, iptal, kapanış | L1 | json | 6b |
| `ai.audit` (yeni) | C35 | L1 | json, os.files | 6b |
| `ai.tools` (yeni) | **C56**: yapay zekâya ne sunulduğu: araçlar ve argümanları, kaynaklar, istemler, kılavuz, MCP sürümleri | L6 | 6b: ai.audit, ai.transport, doc.editrules, doc.importing, doc.session, engine.api, engine.policy, json, model.catalog, model.graph, model.plan, wire; 6c: + forge.spec, forge.workshop, os.files, ship.package | 6b, 6c |
| `gates.gps-mcp` (yeni) | Kapı | L7 | 6b: ai.audit, ai.tools, ai.transport, doc.session, engine.supervisor, forge.store, gst.base, os.cli, os.places; 6c: + ai.clients, forge.workshop, json, ship.package | 6b, 6c |
| `gates.gps-element`, `gates.gps-ship` | Yolları `os.places`'ten alır (6b); yanıt metinleri aşağıdakilerden gelir (6c) | L5 | + os.places | 6b, 6c |
| `forge.workshop` (büyür) | `source`, `setSource`; yanıtları `gps-element`'in JSON'u olarak (bugün kapının içinde); derleme iletisi (§5) | **L4** | + wire | 6c |
| `ship.package` (büyür) | C32; `guideOf`; yanıtı `gps-ship`'in JSON'u olarak (bugün kapının içinde) | L4 | değişmez | 6c |
| `ai.clients` (yeni) | C15 | L1 | json, os.files, os.process | 6c |

Yeni modüllerin ad alanları: `gps::doc`, `gps::ai`, `gps::os`.

### 2.1 Neden böyle

- **`commands` yok:** ilk tanımda vardı; ama GUI bir fare tıklamasını JSON'a çevirip JSON yanıtı geri okumaz, tipli modülleri çağırır.
  Geriye kalan tek kullanıcı MCP olurdu. Araç çizelgesi `ai.tools`'un içindedir; bir araç ayrı bir sınıf değil, çizelgede bir satır ve bir işlevdir.
- **Atölyenin JSON yanıtı `forge.workshop`'ta:** onu artık iki yer üretir (`gps-element`, MCP). Ayrı bir modülün saklayacak sırrı olmazdı;
  `wire`'a konsaydı motorun biçimi atölyeyi tanırdı. `ship.package` zaten `wire`'ı kullanıyor.
- **`doc.editrules` kataloğu arayüzden sorar** (`engine::Catalog`). Önbellek yok: bir fabrika sorusu 1,6 ms (ölçüldü).
- **`os.places` ortam değişkenlerini okur**; anayasanın "durumsuz paylaşılan modül" kuralı gereği onu **yalnız kapılar** çağırır, aşağıdakilere
  hazır yollar gider.

## 3. 6a — Belge

### 3.1 `model.graph`

```cpp
std::vector<Element>& elements();  …  std::vector<Template>& templates();   // to change in place
Element* find(const std::string& name);
bool holds(const std::string& copy) const;
bool isReference(const Template& copy) const;   // was written twice, in doc.templates and doc.planning
```

Ne silinince ardından neyin gideceği `doc.editrules`'undur; `model.graph` kural bilmez.

### 3.2 `doc.editrules`

```cpp
namespace gps::doc {

using Why = std::optional<std::string>;                  // why not; the graph is then as it was
using Values = std::map<std::string, std::string>;
struct Ends { std::string src, srcPad, sink, sinkPad; };  // a pad "": chosen

class Editor {  // edits one graph; what a factory has, the catalog tells
public:
    Editor(model::Graph& graph, engine::Catalog& catalog);

    struct Added { std::vector<std::string> names; };
    std::variant<Added, std::string> add(const std::string& factory, const Values& properties);
    Added append(const model::Graph& other);              // an imported document: its elements under new names, its links
    Why remove(const std::string& element, bool heal);
    Why setProperties(const std::string& element, const std::map<std::string, std::optional<std::string>>& values);  // nullopt: its default
    Why connect(const Ends& ends, const std::string& caps);
    Why disconnect(const std::string& element, const std::string& pad);
    Why setCaps(const std::string& element, const std::string& pad, const std::string& caps);
    Why expose(const std::string& name, const std::string& element, const std::string& property);
};

}
```

**Hangi pad (C24), `connect`:**

| Verilen | src | sink |
|---|---|---|
| `""` (argüman yok) | Tek Always pad; o yoksa tek şablon, aşağıdaki kurallarla. Birden çoksa karşı ucun caps'ine uyan tek şablon (`h264parse → mp4mux`: `video_%u`); öyle biri yoksa hata: `demux has several src pads, name one: audio_%u, video_%u` | Aynı; yalnız boş olanlar sayılır |
| Always pad'in adı | o; doluysa hata | o; doluysa hata |
| Sometimes ya da Request şablonunun adı (`src_%u`, `wavparse`'ın `src`'si) | bağlantısı olmayan ilk sıra: `src_%u#k`. Request ise `requestSrc` en az `k+1` olur | `%`'li şablon: kendisi (her bağlantı kendi pad'ini ister). `%`'siz (`flvmux`'un `video`'su): o; doluysa hata |
| `src_%u#k` | tam o sıra. Request'te `k` istenmiş pad sayısını geçemez: arada boş pad kalırdı | hata |
| Bir şablona uyan somut ad (`src_0`, `sink_1`) | hata: `tee has no pad src_0; its pads are made from src_%u` | aynı |
| Başka bir ad | hata: `fakesink has no src pad` / `tee has no pad zzz; it has src_%u` | aynı |

- `disconnect` ve `setCaps` **bağlı** pad arar: verilen ad ya da şablon tek bir bağlantıyı gösteriyorsa o, birden çoksa hata; `""` elemanın tek
  bağlantılı src pad'idir.
- `"src"` yazmak ile yazmamak aynı **değildir**. v2 yazılmayanı `src` sayardı; `decodebin` gibi bir elemanda bu hiç tutmazdı.
- Fabrika kayıtta yoksa ya da **hiçbir yönde** pad şablonu yoksa (kullanıcının `gstgpsconf` elemanları pad'lerini kurulmadan bilmez) ad yazıldığı gibi
  kabul edilir; `""` hatadır.
- Açılmamış bir şablon referansı da (`cam#1`) uç olabilir: `graph.templates()`'te aranır, pad'i `"<üye>.<pad>"` biçiminde olmalıdır
  (`model::splitMember`), içeriğine bakılmaz. `expose`'da özellik de öyledir. `remove` referansı bağlantıları ve parametreleriyle siler.
- **Bir Request src bağlantısı kalkınca** (`disconnect`, `remove`) pad'i de kalkar ve sonrakiler bir aşağı kayar (v2 `setRequestSrc`). Kaymasaydı arada bağlantısız
  bir pad kalırdı ve pipeline **hiç çalışmazdı** (ölçüldü: `refused`); plan pad'lerin sayısını tutar, hangilerinin istendiğini değil.
  Sonucu: `nvstreamdemux`'ta ilk dal kaldırılınca ikinci dal birinci akışı alır; kılavuz bunu söyler.

**Ötekiler:**

- `add`: fabrika kayıtta olmalı. Ad `model::ElementNames`'ten.
- Özellik: fabrikada olmalı ve yazılabilir olmalı. Değerin uyup uymadığına bakılmaz, onu doğrulama söyler (`gst.value`).
- `connect`: kendine ve döngüye bağlanmaz; ileti v2'nindir (`Ouroboros!: …`).
- `remove`: bağlantıları ve dışa açılan parametreleri de gider. `heal`: tam bir giren ve bir çıkan bağlantısı varsa komşular bağlanır; caps
  girenin, o boşsa çıkanındır. Belgeye **gömülü** bir şablon kopyasının üyesi gidince onu anan `local.`/`param.` satırları, son üyesi gidince kopyanın
  kaydı da (dışındaki boşalanlarla birlikte) silinir: yoksa kayıt "referans" sayılır ve planlama şablonu baştan açardı.
- `expose`: eleman ve özellik var olmalı; aynı ad varsa yerinde hedefi değişir.
- `append`: istenen pad sayıları, bağlantı caps'leri ve sink pad özellikleri de gelir.

### 3.3 `doc.session`

```cpp
struct Validation {
    engine::Report report;
    std::vector<std::string> left;   // elements no source leads to: they were not run
};

class Session {
public:
    Session(engine::Engine& engine, std::vector<std::string> templateLibraries);

    const model::Graph& graph() const;
    const std::string& path() const;                          // "": never opened or saved
    bool modified() const;                                    // since it was opened or saved
    const std::optional<Validation>& validation() const;      // the last one; empty after any change

    Why edit(const std::function<Why(model::Graph&)>& change);  // on a copy: all of it or nothing
    Why open(const std::string& path);                        // refused over unsaved work
    Why save(const std::string& path, bool overwrite);        // "": where it was
    std::variant<model::Plan, std::string> plan() const;      // all of it
    std::variant<Validation, std::string> validate(const engine::CancelToken& cancel);  // the string: no plan
};
```

- **Yalnız kaynaktan ulaşılabilen elemanlar doğrulanır** (v2'nin kuralı; 1. adım onu 2. adıma bırakmış, orada unutulmuş). Yoksa daha bağlanmamış tek bir
  `fakesink` doğrulamayı **10 sn zaman aşımına** düşürür (ölçüldü). Kural C23'tür: `model::Plan doc::reached(plan, isSource)`; kaynak olup
  olmadığını `Session` katalogdan öğrenir, kayıtta olmayan fabrika kaynak sayılır (hatası görünsün). Dışarıda kalan varsa `complete` yanlıştır. Çalıştırma, kaydetme
  ve paketleme bütün belgeyi alır.
- `edit` değişikliği bir kopyada yapar; gerçekten değişen belge doğrulamayı geçersiz kılar. `cancel` ile yarım kalan doğrulama saklanmaz.
- Hiçbir eleman kaynak değilse motora sorulmaz (boş planda 10 sn bekler, ölçüldü): durum `ok`, tam değil, iletisi nedenini söyler.
- `open`: göreli yol reddedilir; kaydedilmemiş **ve boş olmayan** bir belgenin üstüne açmaz. Okunamayan dosya eski belgeyi bozmaz.
- `save`: göreli yol reddedilir (sunucunun çalışma klasörünü istemci seçer, kullanıcı bilmez). Bu oturumun açmadığı ya da kaydetmediği var olan bir dosyanın
  üstüne yalnız `overwrite` ile yazar. Başlıktaki `complete`, son doğrulama hâlâ geçerli ve tamsa 1 olur (v2'nin kuralı).
- `plan()`: yeni `doc::planOfDocument(graph, folder, libraries)`; `planOfConf` da onu kullanır. Klasör `path()`'inki; kaydedilmemişse yalnız kütüphaneler.

## 4. 6b — MCP

### 4.1 `ai.tools`

```cpp
namespace gps::ai {
struct Studio {               // what the tools work with; the gate makes it
    doc::Session& session;
    engine::Engine& engine;   // 6c: the workshop, the package kit
};
class Server {
public:
    Server(Studio studio, AuditLog& log, std::string version);
    Reply answer(const Request& request, const std::function<bool()>& stop);
};
}
```

İçi: `table.h` (iç yüz), `tools.cpp` (çizelge, argüman denetimi), `pipeline.cpp`, `catalog.cpp`, 6c'de `workshop.cpp`, `package.cpp`; `manual.cpp` (kılavuz, kaynaklar,
istemler); `server.cpp` (yöntemler). İç yüzü, çizelgenin satırıdır:

```cpp
struct Argument {
    enum class Type { Text, Number, Flag, Object, Operations };
    std::string name;
    Type type;
    std::string help;                    // "": accepted, but nobody is told about it (x, y, alias)
    bool required = false, nullable = false;
    std::vector<std::string> oneOf;      // Text: the only values
};
struct Tool { std::string name, help; std::vector<Argument> arguments; bool changes; /* the document or files */ … };
```

Çizelge iki tanedir: araçlar ve `edit_pipeline`'ın işlemleri. Her çağrı önce çizelgeye bakar: bilinmeyen, eksik ya da türü yanlış argüman hatadır
(`edit_pipeline: op[2] connect: unknown field "source"; it takes src, sink, srcPad, sinkPad, caps`). Metin beklenen yerde sayı ve `true`/`false` de kabul
edilir (özellik değerleri). `null`, ona anlam veren `value` ve `properties` dışında, argüman hiç verilmemiş sayılır. Gönderilmemiş `arguments` boş nesnedir.

| Araç | Yanıt |
|---|---|
| `get_studio_manual` | kılavuz |
| `get_pipeline_state` | `{"graph", "path", "modified", "validation"}` |
| `edit_pipeline` | `{"ok":true,"created":[…],"graph":…}`, içe almanın söyleyeceği varsa `"warnings"` da. `created` yalnız grup bittiğinde hâlâ duran elemanlardır. `clear` adı ve numarayı da sıfırlar (v2, ölçüldü), dosya yolunu bırakır |
| `validate_pipeline` | `Report`, artı `"left":[…]`; `pads` kısadır: çalışan bir bağın yalnız src pad'i ve akan caps'i, açık bir pad'in her şeyi, 600 karakteri aşan metin kesik (84 KB → 6 KB, §12). Boş belge: v2'nin `{"status":"empty",…}`'i |
| `probe_pipeline_metrics` | `{"status","message","ms","elements"}`; `elements`'in süreleri son **tam** örnekten (çeyrek saniye): en sonuncusu ondan artan dilimdir, çoğu kez boştur (ölçüldü); sayıları (tampon, QoS) baştan beri toplamdır. En çok 60 sn. v2'nin bütün örnekleri tutan `samples`'ı gider: 15 sn'de 60 kat metin |
| `open_pipeline` `path` · `save_pipeline` `path`?, `overwrite`? | `{"path","modified","graph"}` · `{"path"}` |
| `inspect_media` `path` | `{"path","bytes","status","message","ms","streams":[{"caps","buffers"}]}`: `filesrc ! parsebin` doğrulanır, çıkan akışlar 10 sn'ye kadar okunup sayılır |
| `search_elements` | `{"elements":[FactoryEntry],"total"}`; `limit` 1–200. Harf ve rakam dışındakiler aramada sayılmaz (`h264`, "H.264"ü bulur) |
| `inspect_element` | `FactoryInfo` |

`graph` (`wire::toJson(Graph)`): `name`; `elements:[{name,factory,group,props,requestSrc}]`; `links:[{srcElement,srcPad,sinkElement,sinkPad,caps,sinkPadProps}]`;
`exposed:[{name,element,property}]`; `templates:[{id,template}]`.

- `add_gst_launch`: `engine.import(text, 1000)` (v2'nin yoklama süresi) → `doc::graphOf` → `Editor::append`. İçe alma kesilemez; `stop` işlemlerin arasında sorulur.
- `probe_pipeline_metrics`: `engine.run` ile `measure`; süre dolunca `stop()`. Boş belge hatadır.
- `validate_pipeline` başarısız bir pipeline'da da `isError: false` döner: araç işini yapmıştır, hükmü `status` söyler (v2'deki gibi). Plan
  çıkarılamıyorsa (`template cam: not found`) `isError: true`.
- **`tools/list`:** `edit_pipeline`'ın şeması bütün alanları açıklamalarıyla, isteğe bağlı olarak sayar; işlem başına ayrı şema (`oneOf`) yazılmaz, çünkü her
  istemci onu anlamaz. `changes` olmayan araç `annotations.readOnlyHint: true` alır. `validate_pipeline` ve `probe_pipeline_metrics` almaz: pipeline'ı oynatırlar, `filesink` dosyasına yazar; istemci onları sormadan çalıştırmamalıdır.
- **Yalnız var olan duyurulur:** 6b'de iki kaynak (`driver-manual`, `active-pipeline`) ve bir istem (`architect_pipeline`) vardır; ötekiler ve kılavuzdaki yerleri, anlattıkları araçlarla 6c'de gelir.
- **Sürümler:** `2024-11-05`, `2025-03-26`, `2025-06-18`; tanınmayan istenirse sonuncusu. **Bilinmeyen araç:** v2'deki gibi `isError: true`.
- **Kılavuz:** v2'nin metni, v3'e göre düzeltilmiş. §4'teki araç ve işlem çizelgeleri çizelgelerden üretilir. v2 testinin aradığı iki cümle durur.
- `gps://workspace/active-pipeline` `get_pipeline_state` ile, `gps://workspace/custom-plugins` `list_custom_plugins` ile aynı metindir.

### 4.2 `ai.transport`

```cpp
namespace gps::ai {
struct Request { std::string method; json::Value params; std::string line; };
struct Reply { std::string result; int code = 0; std::string why; };  // code != 0: an error
using Handler = std::function<Reply(const Request&, const std::function<bool()>& stop)>;
// Returns when the input ended and everything asked was answered, or soon after stop() turned true.
void serve(int in, const std::function<void(const std::string&)>& out, const Handler& handler, const std::function<bool()>& stop);
}
```

İki iş parçacığı: çağıran okur, öteki istekleri **sırayla** yanıtlar (belge tektir, kilit gerekmez).

- Okuyan; `ping`'i ve bozuk iletileri kendisi yanıtlar, bekleyen isteklere takılmaz. Girdiyi `poll` ile 50 ms'lik dilimlerde bekler ki `stop` görülsün;
  stdin'e `O_NONBLOCK` konmaz, çünkü o dosya başka süreçlerle ortaktır.
- `notifications/cancelled`, **`params.requestId`'si tutan** isteği iptal eder: sıradaysa atar, çalışıyorsa onun kendi `stop`'unu doğru yapar.
  Yanıtı gönderilmez. `initialize` iptal edilmez. Tutmayan iptal yok sayılır.
- Girdi bitince sıradakiler yanıtlanır; `stop()` doğru olunca sıradakiler atılır, çalışan durdurulur.
- `out` iki iş parçacığından çağrılır, kilit buradadır. `id` geldiği gibi geri yazılır (metin ya da sayı).
- Nesne olmayan JSON, metin olmayan ya da hiç olmayan `method`, metin/sayı olmayan `id`: `-32600`, `id: null`. Yöntemi olup `id`'si olmayan
  ileti bildirimdir. Nesne olmayan `params`: `-32602`. Yanıtlayanın attığı bir istisna: `-32603`.

### 4.3 `ai.audit`

```cpp
struct Entry { std::string clientName, clientVersion, mode, method, target, request, response, error; double ms; bool ok; };  // seq, timestamp and pid: the log's own
class AuditLog {
public:
    explicit AuditLog(std::string folder);
    std::optional<std::string> record(const Entry& entry);  // why not; the request goes on
};
```

Klasör yoksa açılır (`os::makeFolder`); dosya 0600'dür, v2'den kalan 0644 de daraltılır. Yazılamazsa stderr'e bir kez söylenir, istek sürer. Satır tek `write` ile eklenir; dosya `flock` ile kilitlenir (birkaç istemci, birkaç `gps-mcp`). `seq` dosyanın son satırındakinden bir
fazladır. `responseJson` yanıtın içeriğidir (`id` zarfı olmadan).

### 4.4 `os.places`

```cpp
struct Places {                          // absolute
    std::string worker, elementSdk, packageKit;  // of this program; 6c: agentPlugin
    std::string plugins, templates, mcpAudit;    // the user's; 6c: home
    std::vector<std::string> templatePath;       // GPS_TEMPLATE_PATH
};
Places places();  // only a gate calls it
```

Hiçbir klasörü yaratmaz. `gps-element` ve `gps-ship` de ona geçer (bugün aynı kuralı ikisi ayrı ayrı yazıyor) ve `gps-element`'in `--plugins`'i isteğe bağlı olur
(4. adımın sözü). Kullanıcının kendi şablon klasörüne yalnız stüdyo bakar; `.conf` çalıştıran programlar v2'deki gibi yalnız belgenin yanına ve `GPS_TEMPLATE_PATH`'e bakar:
bir `.conf`'un her makinede aynı çalışması buna bağlıdır.

### 4.5 Kapı

Sunucu: `gst::init` (şablon açan `doc.templates` caps metnini GStreamer'a okutur), `os::JsonOut`, `os::catchStopSignals(10 sn)`; `SupervisorEngine`, `Session`,
`AuditLog`, `Server`; `ai::serve(0, …)`. 10 sn, çünkü bir durdurma en çok 8 sn sürer: derleyici 2 sn, motor işçisi 2,5 sn, kapanırken öteki işçiler 2,7 sn. Daha kısası alt
süreçleri yetim bırakırdı. Kayıt seçenekleri (`--client-status` …) sunucuyu kurmadan, düz stdout'a yazar. Çıkış kodu 0; yapılamayan kayıt 1, yanlış seçenek 2.

## 5. 6c — Atölye, paket, kayıt

| Araç | Yaptığı |
|---|---|
| `list_custom_plugins` | `Workshop::list` → `ElementList` |
| `scaffold_custom_plugin` `spec` (nesne ya da metin) | `forge::specOf` → `Workshop::create`; o kimlikte bir eleman varsa `update` (kod kalır) → `ElementReply` |
| `get_custom_plugin_code` `id` (yeni) | `{"id","path","code"}` |
| `update_custom_plugin_code` `id`, `source` | `Workshop::setSource`: kaynağı olmayan elemanı reddeder (`This plugin has no editable source.`), atomik yazar → `ElementReply` |
| `get_custom_plugin_parts` `id` (11g) | `Workshop::PartsOf`: dosyanın parçaları, donuk mu boşluk mu, ne işe yaradığı; elle değişmiş donuk parçalar `changed` → `ElementParts` |
| `set_custom_plugin_hole` `id`, `hole`, `text` (11g) | `Workshop::SetHole`: yalnız bir boşluğu yazar (`includes`, `work`, `helpers`); donuk parça reddedilir → `ElementReply` |
| `get_custom_plugin_script` / `set_custom_plugin_script` (11g) | `Workshop::Script` / `SetScript`: işin eleman dilindeki betiği; yazılmadan önce denetlenir, hatada `problems` satır ve sütunla → `ElementScript` |
| `get_custom_plugin_blocks` / `set_custom_plugin_blocks` (11g) | `Workshop::Blocks` / `SetBlocks`: iş bloklar olarak ve türün `palette`'i; bloklar betik olarak yazılır → `ElementBlocks` |
| `analyze_custom_plugin` `id` (11g) | `Workshop::Analyze`: derleyici C++'ı derlemeden denetler; her tanı `part` ve `scriptLine` ile → `ElementReply` |
| `build_custom_plugin` `id` | `Workshop::build`, iyiyse ve durdurulmadıysa `install`. Yanıt: derlemenin `diagnostics`'i ile kurulumun `module` ve `factories`'i, tek `ElementReply`. Süre sınırı yok, iptal edilebilir (v2: 60 sn'de vazgeçer, derleme arkada sürerdi) |
| `export_pipeline_so` `moduleName`, `outputDir`, `version`?, `description`? | `Session::plan` → `ship::package`; göreli klasör reddedilir |
| `generate_host_integration_prompt` `moduleName`, `targetAudience`?, `extraNotes`? | başlık + `ship::guideOf(catalog, order)` + notlar. Paketlemez |

`get_studio_manual`'ın `topic`'i (`element-sdk`, `runtime-sdk`) `gps://guide/...` kaynaklarının metnini verir; eleman kılavuzunun anahtar ve seçenek listesi `forge::names<E>()`'den üretilir, örneğini `tools_test` ve `cli_mcp_build_test.py` gerçekten derler. 5 kaynak, 3 istem.

`ship::guideOf`: `package`'ın denetimlerini yapar (kit ve klasör hariç), `INTEGRATION.md` metnini ya da nedenini verir.

**Derleme neden olmadı:** CMake'in ve bağlayıcının hataları `diagnostics`'e düşmez (orada yalnız `dosya:satır: error:` vardır). v2'nin yanıtında ham çıktı vardı; stderr'i
ise dil modeli görmez. Bu yüzden `diagnostics` boşken ileti, çıktının son 20 satırını da taşır. Kural `forge.workshop` ve `ship.package`'ın `BuildReport`/`Outcome` iletisindedir;
`gps-element` ve `gps-ship` de kazanır.

### 5.1 `ai.clients`

```cpp
struct Client { std::string id, displayName, configPath; bool detected, installed; };
struct ClientPlaces { std::string home, agentPlugin; bool searchPath; };  // searchPath: a program on PATH counts as detected
std::vector<Client> clients(const ClientPlaces& places);
std::optional<std::string> install(const std::string& id, const ClientPlaces& places, const std::string& command);
std::optional<std::string> uninstall(const std::string& id, const ClientPlaces& places);
```

Dört istemci, v2'deki yollarıyla; kayıt adı `gstpipestudio`. JSON: yalnız `mcpServers.gstpipestudio.command`. TOML: yalnız
`[mcp_servers.gstpipestudio]` bölümünün `command` satırı; bölüm yoksa sona eklenir; kaldırınca bölüm gider. Okunamayan bir JSON dosyasına
**dokunulmaz**, hata söylenir. Claude Code ve Codex'e beceriler kopyalanır (`gstpipestudio-<ad>/`). Antigravity'nin eski kayıt yeri temizlenir.

Hiçbir derleme hedefi istemci kaydı yapmaz; kayıt yalnız kullanıcının komutuyla olur.

### 5.2 Beceriler

`agent_plugin/gstpipestudio/` yerinde kalır ve düzeltilir: §1.2 #12 ve #13, araç adları, yanıt anahtarları. v3 derlemesi onu programların yanına
kopyalar (`<programlar>/../agent_plugin/gstpipestudio`). Kopyası çıkarılmaz; v2'nin kurulumu da aynı klasörü kullanır, düzeltmeler orada da doğrudur
(tanım biçimi ve `Pipeline::open` v2'de de böyledir).

### 5.3 Şablonlar ve pad özellikleri (denemeden sonra eklendi)

| Araç / işlem | Yaptığı |
|---|---|
| `list_templates` | belgenin klasöründeki `templates/`, sonra kütüphaneler (`doc::templateFiles`): ad, yol, elemanlar, parametreler; açılamayanın `error`'ı |
| `inspect_template` `template` | açık pad'leri (`<üye>.<pad>`, `doc::openPads`), parametreleri, grafiği |
| `save_template` `name`, `overwrite`? | belgeyi, başvuruları açılmış hâlde, kullanıcının kütüphanesine (son kütüphane) yazar; belge değişmez |
| `add_template` (işlem) `template`, `id`, `props` | **başvuru** koyar (`[template:<ad>_<n>]`); parametre adları denetlenir. `set_property` başvurunun parametresini, `expose_param` parametresini ya da `<üye>.<özellik>`'i alır |
| `connect` `sinkPadProps`, `set_sink_pad_props` (işlem) | sink pad'in özellikleri (`compositor`'ın `xpos`'u); şablonun padProperties'ine göre denetlenir. `sink_1::xpos` biçimi yol gösteren bir iletiyle reddedilir |

- `doc.editrules`: `Editor` bir `TemplateSource` alır; başvurunun pad'leri onun açık pad'leridir, `connect` pad'i adsız da seçer. Request src pad'i açık sayılmaz (içerideki eleman isterdi).
- `doc.session::save` önce başvurulan her şablonu, açılmış hâlde, dosyanın klasöründeki `templates/`'e yazar (orada yoksa): klasör tek başına `gps-run` ile çalışır (v2'deki gibi).
- `model::ElementNames` başvuru kimliklerini de dolu sayar.

## 6. Testler

| Test | Ne |
|---|---|
| `editrules_test` | §3.2'nin pad çizelgesi satır satır (sahte katalogla: `tee`, `decodebin`, `wavparse`, `flvmux`, `compositor`, `fakesink`, şablonsuz bir eleman); `heal`; son üye; pad'lerin kayması; referans uçları; reddedilen işlem belgeyi değiştirmez |
| `session_test` | aç–düzenle–kaydet–aç: aynı belge; referanslı bir `.conf` açılıp kaydedilince referans durur; eski doğrulama görünmez; üstüne yazmama; ulaşılamayan eleman |
| `transport_test` | sıra, iptal (sıradaki, çalışan, tutmayan), `ping` iş sürerken, `id` türleri, §4.2'nin hata kodları, girdinin sonu, açık girdide `stop` |
| `audit_test` | iki süreç aynı anda yazar: `seq` tekrarsız; klasör yokken; dosya 0600 |
| `tools_test` | her araç ve işlem: bilinmeyen, eksik, yanlış türde argüman; grubun ortasında hata; kaynaklar, istemler (6c sonunda 5 ve 3); kılavuz her aracı ve işlemi anar; kılavuzdaki örnekler gerçekten çalışır |
| `places_test` | `GPS_USER_DIR`, XDG değişkenleri, ikisi de yok |
| `clients_test` | v2 durumları; `all`; başka anahtarlar ve sayılar bit bit durur; bozuk JSON'a dokunulmaz; TOML'da `env` kalır |
| `cli_mcp_test.py` | v2'ninin 1–7. bölümleri, v3'ün sözleşmesiyle (v2'nin dosyası konum da aradığı için olduğu gibi çalıştırılamaz): `gates/gps-mcp/tests`; denetim kaydının yerleri ve programın seçenekleri. 8. bölüm ve `export_pipeline_so` 6c'de |
| `cli_mcp_pipeline_test.py` | `tee` ile iki dal kurup doğrulama **tam**, bir dalı söküp yine **tam**; `add_gst_launch` grup içinde ve başarısızken; §1.2 #1, #3, #5; kaydet → `gps-run` çalıştırır (kod 0); iptal edilen yoklama; girdinin sonu ve `SIGTERM`, geride süreç kalmadan |
| `cli_mcp_build_test.py` | iskelet → kodu oku → kod → derle (önce bozuk: ileti nedenini söyler) → `add_element` → doğrula; paketle; `generate_host_integration_prompt`; iptal edilen derleme |

Testler gerçek kullanıcı klasörüne dokunmaz: `GPS_USER_DIR` ve `--home` geçici klasördür.

## 7. Süreç tablosuna eklenen

| İş | Süreç | Neden |
|---|---|---|
| `gps-mcp` | Her yapay zekâ istemcisi için bir tane, istemci başlatır | MCP'nin stdio taşıması böyledir; her birinin kendi belgesi olur |
| Motorun işleri | `engine.supervisor`'ın bilinen işçileri | Çöken bir eleman sunucuyu düşürmez |

## 8. Rehber değişiklikleri

- §2: C8 `os.places` "yalnız kapılar çağırır"; yeni satır **C56** (`ai.tools`).
- §4 ve §6: yeni modüller ve seviyeler (`os.places` L1, `doc.session` L5, `ai.tools` L6, kapı L7; `forge.workshop` L4); `commands`, `model.history` ve GUI'nin `doc.*`'ları 7. adıma.
- §9: 6. ve 7. satırlar.

## 9. Karar kaydı

| # | Karar | Neden |
|---|---|---|
| 1 | GUI'siz kullanıcısı olmayan `doc.*` modülleri ve `commands` 7. adıma | Kullanıcısız modül açılmaz; arayüzleri GUI'nin ihtiyacı belirler |
| 2 | Konum yok | v2'de de kaydedilmiyor; ekransız bir belgede anlamı yok |
| 3 | `open_pipeline`, `save_pipeline` | Yoksa ekransız oturumun ürünü kaybolur |
| 4 | Değer doğrulaması düzenlemede yapılmaz | `gst.value`'nun kuralını ikinci kez yazmak olurdu; doğrulama zaten eleman ve özellik adıyla söylüyor |
| 5 | Araç yanıtları CLI'ların JSON'u | Kodlama yalnız `wire`'da |
| 6 | Tek iş parçacığı yürütür | Bir belge; kilitsiz ve kolay anlaşılır |

## 10. Bilinen sınırlar

- `2025-03-26` sürümünün toplu ileti dizileri (`[{…},{…}]`) desteklenmez (v2'deki gibi); bilinen istemciler yollamaz.
- `inspect_element` uzundur (`videotestsrc` 15 KB, `x264enc` 19 KB): hepsi özellik açıklamasıdır (v2'deki gibi).
- Doğrulama ve ölçüm, şablonun içindeki elemanları kendi (açılmış) adlarıyla anar, başvurunun adıyla değil.
- Kaydetmek `.conf`'taki açıklama satırlarını siler (v2'deki gibi).
- Claude Code açıkken `~/.claude.json`'u o da yazar; iki yazma çakışırsa biri kaybolabilir (v2'deki gibi).
- Denetim kaydı kendiliğinden küçülmez (v2'deki gibi).
- `nvstreamdemux`'un ortadaki bir dalı kaldırılırsa sonraki dallar bir önceki akışa kayar (§3.2).

## 11. Carbon incelemesi (2026-12-10)

Tam metin: `evidence/carbon-step6-review.md`. Karar: READY-WITH-FIXES, 14 bulgu.

| # | Bulgu | İşlenişi |
|---|---|---|
| 1 | Arada boş kalan Request pad'i pipeline'ı çalıştırılamaz yapar | Kabul, ölçüldü: pad'ler kayar (§3.2) |
| 2 | Pad çizelgesi `fakesink`, `wavparse`, `flvmux`'ta ve referanslarda yanlış | Kabul (§3.2) |
| 3 | Derlenmeyen imzalar, eksik türler | Kabul. `clear`'ın numarayı koruması **hayır**: v2'nin MCP'si de sıfırlıyor (ölçüldü) |
| 4 | İptal eşleşmesi, uyanmayan okuyucu, yetim derleyici | Kabul (§4.2, §4.5). Zorla bitirme sayacının kaldırılması **hayır**: takılan bir sunucu hiç bitmezdi; süre 10 sn. `import`'a iptal **hayır**: yoklaması 1 sn |
| 5 | Eksik DEPS; `/templates` | Kabul (§2) |
| 6 | `get_studio_manual` unutulmuş | Kabul (§4.1) |
| 7 | Yeni makinede denetim kaydı hiç yazılmaz; CLI'lar kullanıcının şablonlarına bakmamalı | Kabul (§4.3, §4.4) |
| 8 | Bağlayıcı hatasını dil modeli göremez | Kabul (§5) |
| 9 | "Yalnız ilk seferde" yanlış | Kabul: sonrakiler 0,9 sn (ölçüldü). Önbellek **hayır**: seyrek bir soru için bayatlama derdi |
| 10 | JSON-RPC hata kodları | Kabul (§4.2) |
| 11 | İki kaynak metni de yanlış | Kabul (§1.2 #13) |
| 12 | Adı anılmayan v2 sözleşmeleri; ulaşılamayan eleman doğrulamayı zaman aşımına düşürür | Kabul, ikincisi ölçüldü (§1.1, §3.3, §4.1) |
| 13 | Eksik testler | Kabul (§6) |
| 14 | `commands`, `forge.replies`, `ship.replies` gereksiz | Kabul: üç modül eksildi (§2.1) |

## 12. Gerçek modellerle deneme (2026-12-11)

Hiçbir şey bilmeyen bir model yalnız `gps-mcp` ile doğru pipeline kurabiliyor mu? Claude Haiku 5.5 ve Sonnet 5.5, altı gerçekçi iş
(test videosu; kayıt + RTP yayını; WebM'e çevirme; 2×2 mozaik; bozuk `.conf`'u onarma; DeepStream'de beş kamerada yüz takibi).
Kaydedilen her `.conf` ayrıca `gps-run` ile çalıştırıldı, çıkan dosyaya bakıldı. 12'de 12 çalıştı; 11'i tam doğru. Bulunanlar:

| Bulgu | Düzeltme |
|---|---|
| Sometimes pad'lerin bağlandığı Request sink pad'lerinin numarası her çalıştırmada değişiyordu (`nvstreammux`: kameraların yeri) | `gst.pipeline` bu pad'leri baştan, bağların sırasıyla ister |
| `validate_pipeline` 62–84 KB; istemci modele vermiyor, model "doğrulayamadım" diyor | Kısa `pads` (§4.1) |
| Ölçümün tampon sayıları son çeyrek saniyeninki; model "video çok kısa" sanıyor | Toplam sayılır (§4.1) |
| Ağır pipeline durdurulurken "stopped answering" | `kStopForceKillMs` 2000 → 6000 |
| `mp4mux`'a bağlarken "has several sink pads" | Karşı uca uyan seçilir (§3.2) |
| Model çıkan dosyaya bakamıyor | `inspect_media`; yoklama 60 sn'ye kadar |
| İçe alınan `nvv4l2h264enc` motoru çökertiyor (boş `constqp` geri yazılıyor) | `gst.value::changedProperties`; `step3-metrics-import.md` §12 |

Düzeltmelerden sonra etkilenen işler yinelendi: hepsi doğru, modeller sonucu kendileri doğruladı. **Açık:** içinde DeepStream olan bir
`add_gst_launch` yoklaması takılırsa 31 sn sonra "stopped answering" ile reddedilir; model o zaman elemanları tek tek ekliyor.

### 12.1 6c denemesi (2026-12-12)

Yeni iki iş: (7) bir `kamera` şablonu yapıp dört kez kullanarak 2×2 mozaik; (8) yalnız bir dikdörtgeni mozaikleyen özel eleman `bolgegizle`.

| İş | Haiku | Sonnet |
|---|---|---|
| 7 şablon + mozaik | doğru, `gps-run` ile de ($0.04) | doğru ($0.18) |
| 8 özel eleman | ilk derlemede doğru; çıktı yalnız istenen bölgede mozaikli ($0.013) | eleman derlendi, pipeline doğrulandı; kullanım sınırına takılıp bitmedi |

Bulgular: `compositor`'ın pad konumu araçla yazılamıyordu (Haiku `videobox` ile dolandı) → `sinkPadProps` (§5.3). Kılavuzdaki "others" satırı anahtar sanıldı → satır düzeltildi.

