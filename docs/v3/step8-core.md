# Adım 8 — arayüzden önce çekirdek: envanter ve kapsam (2026-12-19)

## 1. Karar

Kullanıcının kararı (2026-12-19): arayüzle ilgisi olmayan her şey önce tamamlanır, arayüz en son yapılır. Yeni arayüz ayrı
yapılacak (artifact ile planlanıyor).

- Arayüz olmasa da her yetenek komut satırından kullanılabilir.
- Her modül ayrı derlenir.
- Arayüz yalnız bu modülleri kullanır; kendi kuralı olmaz.

Bu belge 7g'den sonraki durumu sayar (76 modül, `72521db`), bulduklarını yazar ve Adım 8'in kapsamını önerir. Kod değişmedi.

## 2. Kurallar

Adım 8'den sonra bunlar denetlenir.

- **K1. Ayrı derleme.** Her modül tek bir CMake hedefidir ve tek başına derlenip test edilir. Bu zaten böyle:
  `cmake --build build --target gps_<modül>` (örnek: `gps_doc_session`).
- **K2. Komut satırı.** Arayüz dışı her modülün yeteneği en az bir programdan (`gates/`) kullanılabilir. Aşağıdaki tablonun
  "Komut satırından" sütununda arayüz dışı bir modül için **yok** kalmaz. `gps-mcp` bir yapay zekâ istemcisi içindir, insan
  için komut satırı sayılmaz.
- **K3. Arayüz kural taşımaz.** `ui.*` ve `qtui` yalnız gösterir, sorar ve işi GUI iş parçacığının dışına taşır. Bir sayı, bir
  sıra ya da bir karar (ne zaman, ne kadar, hangisi) aşağıda, Qt'siz bir modüldedir. Böylece yeni arayüz onu yeniden yazmaz.
- **K4. Yeni arayüz yalnız kullanır.** Artifact arayüzü motorla yerel bir program üzerinden konuşur (§6). O program da K1–K3'e
  uyan bir kapıdır.

K2 ve K3 bugün `check_uses.py` ile denetlenmiyor. Adım 8'in sonunda bir denetim eklenir: arayüz dışı her modül, Qt'siz bir
programdan erişilebilir olmalı.

## 3. Envanter

Tablodaki sütunlar:

- **Sv.:** seviye (`check_uses.py --levels`).
- **İşi:** modülün başlık dosyasının ilk cümlesi, olduğu gibi.
- **Satır:** testler hariç kaynak satırı.
- **Test:** modülün test sayısı. "CLI", programın komut satırı testleri demek; "—", testi yok demek. `engine.api`,
  `model.caps`, `model.catalog` ve `model.meter` yalnız tür tanımı olduğu için testleri yok; onları kullananların testleri
  sınıyor.
- **Komut satırından:** modülü bağlayan programlar. `gstpipestudio` sayılmadı.

### İşletim sistemi

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `os.cli` | L0 | a command-line tool's process plumbing: its one JSON line on the real stdout, and its stop signals | 112 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +6 |
| `os.clock` | L0 | how long it is since a moment, in milliseconds | 38 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +6 |
| `os.files` | L0 | reading and writing files whole, the names and paths files are found by, and temporary folders | 430 | 1 | `gps-element`, `gps-import`, `gps-mcp` +5 |
| `os.process` | L0 | one child process: found, started, waited for, ended | 272 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |
| `os.places` | L1 | where the programs' own files and the user's are | 99 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |
| `os.toolchain` | L1 | building a CMake project | 318 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |

### Biçimler

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `cppliteral` | L0 | a text as it is written in C++ code | 44 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |
| `json` | L0 | writes and reads JSON text; no dependency, the output is always valid UTF-8 | 513 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +6 |
| `wire` | L3 | the engine's answers as JSON lines, the form other programs read, and the engine worker's protocol | 1053 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +6 |

### Değerler (model)

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `model.caps` | L0 | a caps structure as plain values: what a pad can carry, readable without GStreamer | 56 | — | `gps-element`, `gps-engine-worker`, `gps-import` +7 |
| `model.meter` | L0 | the raw counts of what flowed through one plan element between two readings | 29 | — | `gps-engine-worker`, `gps-import`, `gps-inspect` +4 |
| `model.padkey` | L0 | the name of a pad inside a plan | 190 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +7 |
| `model.catalog` | L1 | what the registry tells about element factories, as plain values | 84 | — | `gps-element`, `gps-engine-worker`, `gps-import` +7 |
| `model.graph` | L1 | a pipeline document as it is held in memory | 171 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +7 |
| `model.plan` | L1 | what the engine runs: elements, links and run-time parameters, as plain values | 209 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +7 |
| `model.history` | L2 | the undo history of a document | 83 | 1 | yalnız `gps-mcp` |

### GStreamer

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `gst.base` | L0 | how v3 talks to the GStreamer and GLib C API, for gst.* modules only | 120 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +6 |
| `nvidia.badge` | L0 | whether a factory gets the NVIDIA badge in listings | 41 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |
| `gst.value` | L2 | writes a property from text, but only a text that really is a value of that property; reads caps as values | 625 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +6 |
| `gst.parse` | L3 | a pipeline description (gst-launch) as a plan | 313 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |
| `gst.pipeline` | L3 | a live GStreamer pipeline built from a Plan; no GStreamer header, so engine code stays GStreamer-free | 1994 | 3 | `gps-engine-worker`, `gps-import`, `gps-inspect` +4 |
| `gst.registry` | L3 | what the GStreamer registry of this process knows about element factories; no GStreamer header | 275 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |

### Motor

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `engine.api` | L2 | what every engine offers, wherever it runs (in this process or in a child process) | 236 | — | `gps-element`, `gps-engine-worker`, `gps-import` +6 |
| `engine.metrics` | L3 | what a run's samples say, and how often they come | 67 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |
| `engine.policy` | L3 | how long things may take, when a validation has seen enough, and what a run that met a problem ends as | 204 | 1 | `gps-element`, `gps-engine-worker`, `gps-import` +6 |
| `engine.supervisor` | L4 | the engine in child processes: what the engine does, where a crash or a hang cannot reach the caller | 621 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |
| `engine.verdict` | L4 | what a live pipeline's state means as a run's result | 103 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |
| `engine.local` | L5 | the engine in this process: answers the registry's questions, validates, runs and imports pipelines | 470 | 2 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |

### Belge

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `doc.launchtext` | L0 | a gst-launch command as a person pastes it: recognised, and cleaned into a pipeline description | 215 | 1 | `gps-engine-worker`, `gps-import`, `gps-inspect` +3 |
| `doc.backups` | L1 | hot exit's backups: the documents not saved, kept in a folder, so that quitting asks nothing and a crash loses little | 91 | 1 | **yok** |
| `doc.validationschedule` | L1 | when a document is validated again | 97 | 1 | **yok** |
| `doc.conffile` | L2 | turns .conf text into a Graph and a Graph into .conf text | 288 | 1 | `gps-import`, `gps-mcp`, `gps-monitor` +4 |
| `doc.environment` | L2 | whether the engine can be used, and why not | 68 | 1 | **yok** |
| `doc.importing` | L2 | an imported pipeline as a new document | 93 | 1 | `gps-import`, `gps-mcp` |
| `doc.library` | L3 | the factory catalog, asked once | 197 | 1 | **yok** |
| `doc.templates` | L3 | the templates: found, kept, and the references to them in a document opened | 382 | 1 | `gps-mcp`, `gps-monitor`, `gps-run` +3 |
| `doc.trend` | L3 | a run's samples, kept for the window to show | 206 | 1 | **yok** |
| `doc.editrules` | L4 | edits a document | 777 | 1 | yalnız `gps-mcp` |
| `doc.planning` | L4 | the Plan to run, taken out of a document | 150 | 1 | `gps-mcp`, `gps-monitor`, `gps-run` +3 |
| `doc.session` | L5 | one document at work: opened, changed, undone, validated, saved | 364 | 1 | yalnız `gps-mcp` |

### Özel eleman (Extend)

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `forge.spec` | L1 | a custom element's definition: what plugin.json says, what kinds of element there are, and when it is right | 770 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |
| `forge.codegen` | L2 | the C++ and CMake text of a custom element, made from its definition | 861 | 1 | `gps-element`, `gps-mcp` |
| `forge.store` | L2 | the custom elements on the disk: one folder each | 574 | 1 | `gps-element`, `gps-mcp`, `gps-ship` |
| `forge.workshop` | L4 | custom elements from a definition to an installed module: the steps and their order. The modules it wires: forge.spec says what is right, forge.codegen writes the code, forge.store keeps it, os.toolchain compiles it, the engine knows which names are taken and loads a module where it cannot harm | 443 | 1 | `gps-element`, `gps-mcp` |

### Paket (Ship)

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `ship.manifest` | L1 | what a packaged pipeline says about itself: its name, its parameters, its open ports | 149 | 1 | `gps-mcp`, `gps-ship` |
| `ship.package` | L4 | a pipeline made into a package: a shared library that other programs load | 667 | 1 | `gps-mcp`, `gps-ship` |
| `ship.module` | L5 | a packaged pipeline: one shared library that is both a C module and a GStreamer plugin | 715 | — | paketin içinde (`gps-ship` derler) |

### Yapay zekâ (MCP)

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `ai.audit` | L1 | the record of what AI clients asked and what they were told | 176 | 1 | yalnız `gps-mcp` |
| `ai.clients` | L1 | the studio's MCP server registered with the AI clients of this machine | 423 | 1 | yalnız `gps-mcp` |
| `ai.transport` | L1 | carries requests from an AI client and the answers back: MCP's stdio transport | 241 | 1 | yalnız `gps-mcp` |
| `ai.tools` | L6 | what an AI client can ask the studio, and the answers | 2163 | 1 | yalnız `gps-mcp` |

### Arayüze yakın, Qt'siz

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `commands` | L0 | the studio's commands: names, keys, and why one is off | 211 | 1 | **yok** |
| `layoutengine` | L0 | where each box of a graph is drawn | 157 | 1 | **yok** |

### Arayüz (Qt)

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `qtui` (Qt) | L0 | work done off the GUI thread, its end told back on it | 516 | 2 | **yok** |
| `ui.canvas` (Qt) | L2 | the document drawn and edited by hand | 593 | 1 | **yok** |
| `ui.drawer` (Qt) | L2 | the installed elements and the library's templates, to add | 423 | 1 | **yok** |
| `ui.docview` (Qt) | L6 | what the canvas and the property form are given of a document | 197 | — | **yok** |
| `ui.fileflow` | L6 | the file commands, and the question before a document is left | 179 | — | **yok** |
| `ui.hotexit` (Qt) | L6 | one document's part in hot exit: when its unsaved work is written to the backups and when its backup goes | 96 | — | **yok** |
| `ui.panes` (Qt) | L6 | what a run says, line by line, and how it ended | 525 | 1 | **yok** |
| `ui.elementflow` (Qt) | L7 | custom elements made, built and installed from the window | 219 | — | **yok** |
| `ui.exportflow` (Qt) | L7 | the open document made into a shared library, from the window | 184 | — | **yok** |
| `ui.runflow` (Qt) | L7 | the document validated and run, off the GUI thread, and shown | 306 | — | **yok** |
| `ui.document` (Qt) | L8 | one open document of the window: a tab | 535 | — | **yok** |
| `ui.window` (Qt) | L9 | the main window: menus, the drawer, the open documents' tabs | 565 | 2 | **yok** |

### Programlar

| Modül | Sv. | İşi (başlığının ilk cümlesi) | Satır | Test | Komut satırından |
|---|---|---|---|---|---|
| `gates.gps-element` | L5 | gps-element: makes and changes custom GStreamer elements | 133 | CLI | kendisi |
| `gates.gps-ship` | L5 | gps-ship: makes a .conf into a shared library for other programs | 118 | CLI | kendisi |
| `gates.gstgpsconf` | L5 | libgstgpsconf.so: every *.conf in GPS_PIPELINE_PATH is a GStreamer element named after its file | 71 | CLI | kendisi |
| `gates.gps-engine-worker` | L6 | gps-engine-worker: the engine in a child process of engine.supervisor | 117 | CLI | kendisi |
| `gates.gps-import` | L6 | gps-import: writes a gst-launch description as a .conf, with v2's contract | 96 | CLI | kendisi |
| `gates.gps-inspect` | L6 | gps-inspect: the registry's answers with v2's contract | 127 | CLI | kendisi |
| `gates.gps-monitor` | L6 | gps-monitor: runs a .conf and tells what flows through it, with v2's contract | 104 | CLI | kendisi |
| `gates.gps-run` | L6 | gps-run: runs a .conf for real, with v2's contract | 119 | CLI | kendisi |
| `gates.gps-update` | L6 | gps-update: validates a .conf with v2's contract | 102 | CLI | kendisi |
| `gates.gps-mcp` | L7 | gps-mcp: the studio for an AI client, over the Model Context Protocol | 229 | CLI | kendisi |
| `gates.gstpipestudio` (Qt) | L10 | gstpipestudio: the studio's window, one pipeline at work | 83 | CLI | kendisi |

### Programlar ve açtıkları

| Program | Ne yapar | Biçim |
|---|---|---|
| `gps-inspect` | Kayıt sorguları: `version`, `list`, `element`, `plugin-file`, `compatible [--caps]`, `caps` | tek JSON satırı (v2 sözleşmesi) |
| `gps-update` | Bir `.conf`'u doğrular | tek JSON satırı |
| `gps-run` | Bir `.conf`'u çalıştırır; `name=value` çalışma parametreleri | tek JSON satırı |
| `gps-monitor` | Çalıştırır ve ölçer | JSON satırları |
| `gps-import` | gst-launch açıklamasını `.conf` olarak yazar (`--probe-ms`) | tek JSON satırı |
| `gps-element` | Özel eleman: `new`, `update`, `list`, `build`, `install`, `import` | JSON |
| `gps-ship` | `.conf`'u paylaşılan kütüphaneye çevirir | JSON |
| `gps-mcp` | Yapay zekâ istemcisi için stüdyo (MCP araçları: düzenleme, şablon, doğrulama, ölçüm, eleman, dışa aktarma) | MCP stdio |
| `gps-engine-worker` | Motorun alt süreci (`engine.supervisor`'un) | wire satırları |
| `gstgpsconf` | `GPS_PIPELINE_PATH`'teki her `.conf` bir GStreamer elemanı | GStreamer eklentisi |
| `gstpipestudio` | Pencere | Qt |

## 4. Bulgular

### 4.1 Komut satırından erişilemeyen arayüz dışı modüller (K2)

| Modül | Bugün kim kullanıyor | Eksik olan |
|---|---|---|
| `doc.session`, `doc.editrules`, `model.history` | `gps-mcp`, pencere | Bir `.conf`'u komut satırından adım adım düzenlemek: eleman ekle/sil, bağla/çöz, özellik, caps, şablon, kaydet |
| `doc.backups` | pencere | Yedekleri listelemek, geri açmak, silmek |
| `doc.library` | pencere | Katalog önbelleği; `gps-inspect` aynı bilgiyi önbelleksiz veriyor. Komut satırında gerekmiyor olabilir (§5'te karar) |
| `doc.environment` | pencere | "GStreamer kullanılabilir mi, neden değil": `gps-inspect version` yarısını veriyor, karar metni vermiyor |
| `doc.trend` | pencere | Örneklerden hız ve en kötü değer; `gps-monitor` ham sayıları veriyor, bunları vermiyor |
| `doc.validationschedule` | pencere | Yalnız etkileşimli düzenlemede anlamlı ("ne zaman yeniden doğrulanır"); komut satırına gerek yok, Qt'siz kalması yeter |
| `layoutengine` | pencere (kanvas) | Kutuların yeri; komut satırından istenemiyor. Yeni arayüz de kendi yerleşimini isteyecek |
| `commands` | pencere | Hangi komutun neden kapalı olduğu; yeni arayüz de aynı kuralları isteyecek |

### 4.2 `ui.*` içinde kalan arayüz dışı kurallar (K3)

| Nerede | Kural | Nereye inmeli |
|---|---|---|
| `ui.docview` | Bir belgenin hangi fabrikaları istediği (`FactoriesOf`), bir kutunun pad'leri (`PadsOf`), seçimin neyi gösterdiği (elemanın özellikleri, başvurunun parametreleri, bağın caps'i ve sink pad özellikleri), bir başvurunun hangi dosyayı açtığı (`TemplatePathOf`) | Yeni Qt'siz bir modül (`doc.view`); `ui.docview` yalnız forma ve kanvasa verir |
| `ui.hotexit` | Değişiklikten 1 s sonra yazmak, temizlenince silmek, çıkarken hemen yazmak | Qt'siz `doc.hotexit` (`doc.validationschedule` gibi, `os.clock` ile "ne zaman" sorusu); `ui.hotexit` yalnız zamanlayıcıyı kurar |
| `ui.fileflow` | İçe almada 1000 ms çalıştırıp geç gelen pad'leri beklemek (`kImportProbeMs`) | `engine.policy`. Aynı sayı `ai.tools`'ta ikinci kez yazılmış; `gps-import`'un varsayılanı ise 0. Tek sahip ve tek varsayılan olmalı |
| `ui.exportflow` | Önerilen paket adı ve klasörü (dosya adından, belgenin klasörü) | `ship.package` (adın kuralı zaten orada: `NameFor`); `gps-ship` de adı verilmeyince aynısını önerebilir |
| `ui.runflow` | Doğrulamanın ne zaman yapılacağı `doc.validationschedule`'da; runflow yalnız uyguluyor. Meşgulken yeniden bakma aralığı (`kAfterBusyMs`) Qt'ye ait | Kalır |
| `ui.window`, `ui.document` | Hangi sekmenin kullanılacağı, menüler, kancalar | Kalır (arayüzün işi) |

### 4.3 Planlanıp yapılmayan modüller (`module-guide.md`)

| Sır | Modül | Durum |
|---|---|---|
| C10 | `os.settings` (kullanıcı tercihlerinin saklanması) | Yok |
| C13 | `layoutengine` (ELK) | Basit katmanlı yerleşim var; ELK yok |
| C16 | `ai.bridge` (açık stüdyo ile `gps-mcp` arasındaki canlı köprü) | Yok |
| C21 | `doc.projectfile` (proje dosyası) | Yok |
| C25 | Sürüm geçmişi (sıcak çıkışın kalanı) | Yok |
| C36 | Destek raporu (`doc.environment`'ın yarısı) | Yok |
| C44 | `geometry` (yeni kutunun yeri, eklenen kuyruğun yeri) | Yok (konumlar saklanmıyor, v2 kararı) |
| C12 | `nvidia.*` (rozetten başka: DeepStream yeri, sürücü kontrolü) | Yalnız `nvidia.badge` var |

### 4.4 v2'de olup v3'te karşılığı olmayan arayüz dışı işler

- **Şablon ve özel eleman kütüphanesi yönetimi:** Yeniden adlandırmak, silmek, dışa vermek (v2 `IComponentLibrary`). v3'te
  `doc.templates` ve `forge.store` bunları sunmuyor.
- **Dosya izleyici:** Açık belgenin dosyası dışarıda değişince fark etmek.
- **Tanı logu** (`diagnosticlog`) ve **yapı bilgisi** (`buildinfo`: sürüm, revizyon, kanal).

## 5. Kapsam önerisi: Adım 8

Her alt adımın kendi testi, komut satırı testi ve belgesi olur. Her biri ayrı commit edilir. Arayüze yeni iş eklenmez; yalnız
kuralı aşağı inen yerlerde `ui.*` incelir.

| Alt adım | İş | Programdan |
|---|---|---|
| 8a | Kuralları aşağı indirmek (§4.2): `doc.view`, `doc.hotexit`, `engine.policy`'de içe alma süresi, `ship.package`'da öneri. Davranış değişmez | `gps-import`, `gps-ship` varsayılanları |
| 8b | Belgeyi komut satırından düzenlemek: yeni `gps-doc` programı. Her çağrı dosyayı açar, bir düzenleme yapar, kaydeder; durum dosyadadır. MCP'nin düzenleme araçlarının hepsi burada da olur; aynı modülleri kullanır | `gps-doc new/add/remove/connect/disconnect/set/caps/template/expose/show` |
| 8c | Yedekler ve sürüm geçmişi (C25'in kalanı) | `gps-doc backups list/restore/drop`, `gps-doc history` |
| 8d | Kütüphane yönetimi: şablon ve özel eleman için yeniden adlandırma, silme, dışa verme (§4.4) | `gps-doc template ...`, `gps-element rename/remove` |
| 8e | Ortam ve destek: `doc.environment`'ın karar metni, destek raporu, yapı bilgisi | `gps-doctor` |
| 8f | Yerleşim: `layoutengine` ve `geometry`'yi komut satırına açmak; ELK kararı | `gps-doc layout` (JSON: kutuların yeri) |
| 8g | Ayarlar ve proje (`os.settings`, `doc.projectfile`) | `gps-project` |
| 8h | Yeni arayüzün konuşacağı yerel sunucu (§6) | `gps-studio-server` (ad önerisi) |
| 8i | K2/K3 denetimi `check_uses.py`'ye | lint |

Sonra Adım 9: arayüz, yalnız bunları kullanarak.

**Önerilen sıra:** 8a, 8b, 8c, 8d, 8e, 8f, 8g, 8h, 8i. 8a önce gelir, çünkü sonrakiler indirilen kuralları kullanır. 8h
§6'daki karara bağlıdır.

## 6. Açık soru: artifact arayüzü motora nasıl ulaşır

Artifact bir web sayfasıdır, tarayıcıda çalışır; bilgisayardaki GStreamer'a doğrudan ulaşamaz. Arada yerel bir program gerekir.

- **(a) Yerel HTTP/WebSocket sunucusu:** Sayfa `localhost`'a JSON gönderir. Komutlar `gps-doc` ile aynı, çalıştırma ve ölçümler
  akış olarak gelir.
- **(b) MCP (`gps-mcp`):** Sayfayı Claude yönetir; insan arayüzü için dolaylı bir yol.

Artifact asıl arayüz mü, yoksa tasarım ve prototip için mi? Bu, 8h'nin kapsamını belirler; 8a–8g bu karardan bağımsızdır.

**Karar (2026-12-19, kullanıcı):** artifact yalnız tasarım içindir; arayüz Qt ile, elimizdeki pencereyle gerçeklenir. 8h (yerel
sunucu) yapılmaz. Bkz. §15.

## 7. 8a yapıldı — kurallar `ui.*`'dan aşağı (2026-12-19)

Davranış değişmedi; `ui.*` inceldi. §4.2'nin her satırı:

| Kural | Önce | Şimdi |
|---|---|---|
| Bir belgenin pad'leri, seçimin neyi gösterdiği, istediği fabrikalar, başvurunun dosyası | `ui.docview` (Qt) | `doc.view` (L6, Qt'siz): `PadsOf`, `BoxShows`, `LinkShows` (`ElementView` / `ReferenceView` / `LinkView`), `FactoriesOf`, `TemplatePathOf`. `ui.docview` kalktı; sekme cevabı forma çizer (`ShowIn`) |
| Sıcak çıkışın zamanlaması (1 s bekleme, temizse silme, yeniden açılan yedeğe devam) | `ui.hotexit` (`QTimer`) | `doc.hotexit` (L6, Qt'siz, `doc.validationschedule` gibi: `Changed(now)`, `DueIn(now)`, `Write`, `Drop`, `ContinueFrom`). `ui.hotexit` kalktı; sekmenin zamanlayıcısı `DueIn`'i bekler |
| Stüdyonun içe alma süresi (1000 ms) | `ui.fileflow` ve `ai.tools`'ta ayrı ayrı | `engine::policy::kStudioProbeMs`, tek sahip. `gps-import`'un varsayılanı 0 kaldı (v2 sözleşmesi) |
| Dışa aktarmada önerilen ad ve klasör | `ui.exportflow` | `ship::SuggestFor(conf_path)` |

Testler: `view_test` ve `hotexit_test` (yeni), `package_test` (`SuggestFor`). `window_test` ve `gui_smoke` aynı davranışı sınıyor.
Modül sayısı 76 kaldı: iki `ui.*` gitti, iki `doc.*` geldi.

`doc.view` ve `doc.hotexit` henüz bir komut satırı programından kullanılamıyor; ikisi de 8b ve 8c'de `gps-doc`'a açılacak.

## 8. 8b yapıldı — belge komut satırından: `gps-doc` (2026-12-19)

**Tek düzenleme dili.** MCP'nin `edit_pipeline` işlemleri (`add_element`, `connect`, `set_property`, …) `ai.tools`'un içindeydi.
`gps-doc` onları ikinci kez yazmasın diye iki modül aşağı indi:

- **`calls` (L1, yeni):** bir JSON çağrısının argümanları: türleri, denetimi, okunması (C59). `ai.tools`'un araçları da, düzenleme
  işlemleri de bununla okunur.
- **`doc.editops` (L5, yeni):** işlemlerin tablosu (adları, alanları, ne yaptıkları), bir işlem listesini bir belgeye uygulamak
  (`Apply`: sırayla; `id` ile bu çağrıda yapılana ad; ilk yapılamayan "op[2] connect: …" der), işlemlerin JSON tarifi
  (`OperationsJson`) ve cevabın `created`/`warnings` alanları (`Write`). MCP'nin `edit_pipeline`'ı ve `gps-doc` bunu kullanır;
  yeni arayüzün sunucusu (8h) da kullanacak.

**`gps-doc` (yeni program).** Her çağrı dosyayı açar, bir iş yapar, yazar; durum dosyadadır. Bir JSON satırı; çıkış 0 yapıldı, 1
yapılmadı (dosya olduğu gibi kalır), 2 kullanım ya da GStreamer başlamadı.

```
gps-doc new <pipeline.conf>
gps-doc show <pipeline.conf>
gps-doc edit <pipeline.conf> '<JSON işlem listesi>'   # ya da - ile stdin'den
gps-doc operations
```

Motoru stüdyonunki gibidir (`engine.supervisor`, özel elemanlarla); şablonlar belgenin klasöründe, sonra `GPS_TEMPLATE_PATH`'te,
sonra kullanıcının kütüphanesinde aranır. Bu sıranın tek sahibi artık `os::Places::TemplateLibraries()` (üç programda ayrı ayrı
yazılmıştı).

**Ayrıca.** Bir modülün testi, test için kullandığı modülün test yardımcılarını da kullanabilir (`cmake/module.cmake`: test DEPS'in
`.tests`'i). `hotexit_test` ve `view_test` sahte motoru böyle kullanır.

Testler: `calls_test`, `editops_test`, `cli_doc_test.py` (yeni); `tools_test` ve MCP'nin komut satırı testleri değişmeden geçer
(yalnız bir hata metni: "a list of objects").

**Kalan, 8b'nin dışında:** `doc.view`'ın cevaplarını (`pads`, seçimin gösterdiği) komut satırına açmak bir JSON biçimi ister;
8f (yerleşim) ve 8h (sunucu) ile birlikte yapılacak.

## 9. 8c yapıldı — yedekler ve sürüm geçmişi komut satırından (2026-12-19)

- **`doc.versions` (L1, yeni):** Bir kaydın üstüne yazdığı dosyanın eski hâli yanında saklanır:
  `<klasör>/.gpsstudio/history/<dosya adı>/<UTC zaman>-<sıra>.conf` (v2'nin yeri). En yeni 50 tanesi kalır. Dosya henüz yoksa ya da
  aynı metni tutuyorsa bir şey saklanmaz. v2 bunu projeler ve kütüphane şablonları için yapıyordu; v3'te de öyle:
  `doc::SaveTemplate` bir şablonun üstüne yazarken eskisini saklar. Projeler 8g'de gelince onlar da saklayacak. Sıradan bir
  `.conf` kaydı sürüm saklamaz (v2 de saklamıyordu). **13b'den beri her kayıt saklar** (D20; step12-ux.md §5).
- **`gps-doc`'a dört komut:**

```
gps-doc versions <pipeline.conf>                 # {"versions":[{"saved","path"}]}, en yeni önce
gps-doc backups                                  # sıcak çıkışın yedekleri: [{"id","path"}]
gps-doc recover <yedek id> <pipeline.conf>       # yedeği kendi dosyasına yazar (var olanın üstüne değil), yedek gider
gps-doc discard <yedek id>                       # yedek gider
```

Yedekler `os::places().backups` klasöründen okunur; pencere ile aynı yer.

Testler: `versions_test` (yeni), `templates_test` (üstüne yazınca bir sürüm; aynı metinde yok), `cli_doc_test.py` (versions, backups,
recover, discard).

**Bilinen sınır:** Bir sürümü geri yüklemek için ayrı bir komut yok; sürüm bir `.conf` dosyasıdır, `gps-doc show` ile okunur,
kopyalanarak geri alınır.

## 10. 8d yapıldı — kütüphaneler komut satırından (2026-12-19)

v2'nin şablon kütüphanesi yeniden adlandırma, silme, dışa ve içe verme biliyordu; özel elemanlar silinebiliyordu. v3'te bunlar
yoktu, şimdi komut satırından var. Silinen her şey kalıcı olarak gitmez, masaüstünün çöp kutusuna gider (v2 de öyleydi).

- **`os.files`:** `MoveToTrash(path, trash)`: freedesktop çöp kutusu (`files/` ve `info/<ad>.trashinfo`); dosya yöneticisi geri
  koyabilir. Aynı adda bir şey varsa `.2`, `.3` eklenir.
- **`os.places`:** `trash`: `$XDG_DATA_HOME/Trash`; `GPS_USER_DIR` verilmişse onun altında `trash` (testler gerçek çöp kutusuna
  dokunmaz).
- **`doc.templates`:** `RenameTemplate`, `RemoveTemplate`, `ExportTemplate`, `ImportTemplate`. Yalnız bir kütüphane klasörünün
  kendi şablonları; adın kuralı yine `SaveTemplate`'inki (dosya adı `SafeName`, var olanın üstüne yazılmaz). Yeniden adlandırma,
  eski adı kullanan belgeleri değiştirmez (v2 de değiştirmiyordu).
- **`forge.store` / `forge.workshop`:** `Remove(id, trash)`: kaynak klasörü çöp kutusuna, kurulu modül silinir; katalog yenilenir.
  Aynı modülden gelen başka bir eleman varsa modül kalır.

```
gps-doc templates                              # [{"name","path"}]: kullanıcının kütüphanesi ve GPS_TEMPLATE_PATH
gps-doc template-rename <ad> <yeni ad>         # yalnız kullanıcının kütüphanesinde
gps-doc template-remove <ad>                   # çöp kutusuna
gps-doc template-export <ad> <dosya.conf>      # var olan bir dosyanın üstüne değil
gps-doc template-import <dosya.conf> [<ad>]    # ad verilmezse dosyanın içindeki, o da yoksa dosyanın adı
gps-element remove <id>                        # çöp kutusuna; cevap: kalan elemanların listesi
```

Testler: `files_test` (çöp kutusu), `places_test`, `templates_test`, `store_test` (yeni bölümler), `cli_doc_test.py`,
`cli_element_test.py` (iki fabrikalı modülden biri silinince öteki çalışır).

## 11. 8e yapıldı — ortam ve destek: `gps-doctor` (2026-12-19)

- **`os.machine` (L1, yeni):** bilgisayarın ne olduğu: sistem (`/etc/os-release`), işlemci (`uname`), NVIDIA sürücüsü
  (`/proc/driver/nvidia/version`), kullanıcı ve ana makinenin adı. Yalnız programlar okur.
- **`doc.support` (L0, yeni):** destek raporu, v2'nin kuralları: ne yazdığı ve hangi sırayla; bilgisayardan hiç çıkmayanlar (ev
  klasörü `~` olur, başka bir `/home/<ad>` da; ana makinenin ve kullanıcının adı tam kelime olarak `<host>`, `<user>` olur; önce
  ana makine, çünkü adında çoğu zaman kullanıcının adı geçer); satır en çok 300 karakter; GitHub issue linki 6000 karaktere
  sığmazsa en eski log satırları çıkar. Log bir kez gizlenir ve ölçülür (ilk yazılışı her satır için baştan yapıyordu, 1000
  satırda dakikalar sürdü).
- **`gps-doctor` (yeni program):**

```
gps-doctor check        # {"ready","text","app","system","arch","driver","gstreamer","minimum","nvidia_elements"}; çıkış 0 hazır, 1 değil
gps-doctor report [--title <metin>] [--action <metin>] [--validation <metin>] [--log <dosya>]
                        # {"title","body","url"}; bir şey açmaz, linki açmak arayüzün işi
```

`check`'in kararı `doc.environment`'ın (`Check`, `kMinGst`); program yalnız sorup yazar.

**Lint'te bir açık kapandı.** `lint.sh --all` yalnız git'in izlediği dosyalara bakıyordu; commit edilmemiş yeni dosyalar
denetlenmiyordu (8c'nin `doc.versions`'ı commit'ten önce böyle kaçtı; şimdi denetlendi, temiz). Artık yeni dosyalar da
denetleniyor.

Testler: `machine_test`, `support_test`, `cli_doctor_test.py` (yeni).

**Kalan:** v2'nin tanı logu (`diagnosticlog`: kanallara ayrılmış uygulama logu) yok; raporun `--log`'u bir dosya alır. Logu kimin
yazacağı arayüzle (Adım 9) birlikte karar verilecek.

## 12. 8f yapıldı — yerleşim ve görünüm komut satırından (2026-12-19)

**Kanvastan inen kural.** Bir belgenin hangi kutuları olduğu (önce elemanlar, sonra şablon başvuruları), her kutunun pad
satırları (yalnız bir bağlantının adını verdiği pad de çizilir) ve hangi çizgilerin kutuları birleştirdiği `ui.canvas`'ın
içindeydi. Yeni arayüz aynı kuralı yeniden yazmasın diye aşağı indi:

- **`doc.diagram` (L2, yeni):** `BoxesOf(graph, pads)`, `Placement(graph, sizes)`; ölçülmemiş kutunun boyu `kUnmeasured`
  (180×72). Kutunun yerini `layoutengine` bulur; boyunu çağıran söyler, çünkü yazının genişliğini yalnız o bilir (Qt'nin yazı
  tipi, tarayıcının yazı tipi). `doc.view`'ın `Pads`'i de artık buradan.
- **`ui.canvas`:** kutuları ölçer ve çizer; hangi kutuların ve nerede olduğunu `doc.diagram`'a sorar.
- **`wire`:** `ToJson(PadTemplateInfo)`, `padTemplates`'teki biçimle.

```
gps-doc view <pipeline.conf>                       # {"boxes":[{"id","pads":[..]}]}
gps-doc box <pipeline.conf> <kutu>                 # eleman: {"kind":"element","name","factory":{..},"values"}
                                                   # başvuru: {"kind":"reference","id","template","parameters","values"}
gps-doc layout <pipeline.conf> [<boylar JSON | ->] # {"boxes":[{"id","x","y","width","height"}]}
                                                   # boylar: {"<kutu>":{"width":..,"height":..}}
```

**ELK kararı:** şimdilik yok. v3'ün katmanlı yerleşimi (v2'nin ELK aralıklarıyla) yetiyor; ELK gerekirse `layoutengine`'in aynı
yüzünün arkasına girer, kimse değişmez. Kutuların elle taşınıp saklanması (C44 `geometry`) v2 kararıyla yok.

**Kalan:** bir bağlantının gösterdiği (`LinkShows`: caps, sink pad'in özellikleri) komut satırında yok; bağlantıyı adlandırmanın
biçimi (`src.pad`) 8h'nin sunucusuyla birlikte seçilecek.

Testler: `diagram_test` (yeni), `cli_doc_test.py` (view, box, layout); `canvas_test` ve `window_test` değişmeden geçer.

## 13. 8g yapıldı — projeler komut satırından: `gps-project` (2026-12-19)

- **`doc.projectfile` (yeni):** v2'nin projesi: bir klasör, içindeki pipeline'lar ve hepsini bilen
  `<klasör>/<klasör adı>.gpsproj` (v2'nin INI biçimi, okunur ve yazılır: `[project]` adı ve biçimi, her pipeline için
  `[conf <dosya>]`, kullandığı şablonlar adları hex olarak ve kullandığı revizyonla). Ana pipeline `<klasör adı>.conf`.
  Kullanıcının proje listesi (`os::Places::projects`, satır başına bir yol; diskte olmayan düşer): bir şablonun değişikliğinin
  hangi projelere ulaştığını söyler (`ProjectsUsing`).
- **Bir projenin pipeline'ını kaydetmek** (v2'nin kuralı, tek sahibi `doc.projectfile`): önce dosyanın eski hâli saklanır
  (`BeforeSave` → `doc.versions`), sonra proje onu kaydeder ve liste projeyi hatırlar (`AfterSave`). `gps-doc` new, edit ve
  recover bunu kullanır. **13b'den beri** saklama projeye bağlı değil ve ikisini de `Session::Save` yapar (step12-ux.md §5).

```
gps-project new <klasör>                 # klasör, ana pipeline, .gpsproj; listeye girer
gps-project show <klasör | dosya.gpsproj>   # {"name","confs":[{"file","templates":{ad: revizyon}}],"templates"}
gps-project record <pipeline.conf>       # kaydedildi: projesi öğrenir
gps-project forget <pipeline.conf>       # projeden çıktı
gps-project list                         # kullanıcının projeleri
gps-project using <şablon>               # onu kullanan projeler
```

**Ayarlar (`os.settings`) Adım 9'a kaldı.** v2'nin ayarlarının hepsi arayüzün tercihleri: pencerenin yeri, tema, bağlantı çizimi,
son dosyalar, ilk açılış rehberi, son oturumun sekmeleri. Arayüz dışı bir ayar yok; projelerin klasörü `os.places`'ten gelir.
Yeni arayüz kendi tercihlerini nasıl saklayacağını kendi seçecek (tarayıcıda çalışıyorsa orada).

Testler: `projectfile_test` (yeni; v2'nin dosyası okunur), `cli_project_test.py` (yeni), `cli_doc_test.py` (projedeki bir
pipeline'ın kaydı bir sürüm saklar, projeye yazılır).

## 14. 8i yapıldı — K2 artık denetleniyor (2026-12-19)

`check_uses.py`'nin 5. kuralı: pencerenin kullandığı her modül (pencerenin kendi modülleri `qtui`, `ui.*` dışında) başka bir
program tarafından da kullanılır. Bu, K2'nin denetlenebilen yüzü: arayüzün yapabildiğini bir komut satırı programı da yapabilir.
`lint.sh` ve CI bunu her çalışmada denetler.

Bugün dört modüle yalnız pencere ulaşıyor; dördü de yaşayan bir süreç ister, bir komut satırı çağrısı değil. `WAITING`
listesinde, nedenleriyle:

| Modül | Neden yaşayan bir süreç |
|---|---|
| `commands` | Hangi komut şimdi verilebilir: çalışan bir pipeline, son doğrulama |
| `doc.hotexit` | Yedeğin ne zaman yazıldığı: son değişiklikten bir saniye sonra |
| `doc.trend` | Bir çalıştırmanın ölçümleri geldikçe: hızlar, her kutunun en kötüsü |
| `doc.validationschedule` | Bir düzenlemeden sonra doğrulamanın ne zaman başladığı |

Bunları 8h'nin sunucusu kullanacak; o zaman liste boşalır. Liste kendiliğinden eskimez: bir modül başka bir programca
kullanılmaya başlarsa denetim onu listeden çıkarmayı ister.

**K3 (`ui.*` kural taşımaz)** tam olarak denetlenemez: bir kuralın arayüzün içinde yazılı olduğunu bir araç bilemez. 8a ve 8f'de
gözle bulunanlar indirildi; yeni arayüzün kodu da aynı gözle okunacak.

## 15. Adım 8 bitti (2026-12-19)

**8h yapılmadı.** Kullanıcının kararı: artifact'le arayüz tasarlanır, Qt ile gerçeklenir. Tarayıcıya bir sunucu gerekmez.

**Yalnız pencerenin kullandığı modüller** (`commands`, `doc.hotexit`, `doc.trend`, `doc.validationschedule`; 11h'den beri `forge.draft`) böyle kalır.
Kuralları modüllerde ve testlidir; ama bir insanın zaman içinde çalıştığı bir program isterler (son düzenlemeden 35 ms sonra
doğrulama, bir saniye sonra yedek, çalışırken akan ölçümler, şu an hangi komutun verilebileceği). Bir komut satırı çağrısı bir
an yaşar. `check_uses.py`'de `INTERACTIVE` listesinde, nedenleriyle; başka bir modül yalnız pencereden kullanılırsa denetim
hata verir.

**`gps-doc link`:** bir bağlantının gösterdiği (caps, sink pad'in özellikleri ve verilen değerleri) de komut satırında:

```
gps-doc link <pipeline.conf> <eleman> <src pad>   # pad .conf'taki gibi: src, src_%u#0
```

**Adım 9'a kalan, arayüze ait olanlar:** ayarlar (`os.settings`: pencere, tema, son dosyalar), tanı logu, yapay zekânın açık
pencereyi sürmesi (`ai.bridge`), kutuları elle taşımak.
