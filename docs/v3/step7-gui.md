# v3 Adım 7 — GUI (`gstpipestudio`)

> Durum: 7a tanım, Google adlarıyla yeniden yazıldı ve Carbon incelemesi işlendi (S9, 2026-12-16; §9, §10). 7a'dan sonrası, 7a bitince yeniden kararlaştırılır (§8).
> Rehber: `module-guide.md` §1 (5. aslan), §2 (C13, C17, C26, C27, C34, C36, C37, C42), §6, §9'daki 7. adım satırı.
> Stil: `style-google.md` (Google C++ stili, araçla denetlenir). Önceki adım: `step6-studio-mcp.md`. v2 kaynakları: `gui/`, `studio/documents/`, `docs/architecture/DOCUMENTS.md`, `gstpipestudio.cpp`.

## 0. Karar ve sınır

v2'nin GUI'si 23 bin satırlık bir IDE: sekmeler, Explorer ve projeler, şablon kopyalarını yerinde düzenleme, ELK yerleşimi, sıcak çıkış,
sürüm geçmişi, dosya izleyici, eklenti sihirbazı ve editörü, dışa aktarma penceresi, ölçüm paneli, MCP köprüsü.
**Kullanıcının kararı (2026-12-12): önce sade çekirdek.** 7a tek pencerede tek belgedir; ötekilerin hangisinin, hangi sırayla geleceği 7a
bittikten sonra yeniden sorulur, varsayılmaz.

7a'nın sonunda kullanıcı şunu yapabilir:

1. Pencere açılır; GStreamer kullanılamıyorsa nedenini ve **Retry**'ı gösterir.
2. **File:** New, Open…, Save, Save As…, Save as Template…, Import gst-launch…, Quit. Başlık dosya adını ve değişiklik varsa `●` gösterir.
   Kaydedilmemiş değişiklik varken New, Open, Import, Quit: *Save / Don't Save / Cancel*. Import gst-launch… yeni bir belge açar
   (v2'nin *New from gst-launch…*'ı); çok satırlı, `\` ile süren komut yapıştırılabilir.
3. **Elements** (solda): arama kutusu, kurulu elemanlar ve kütüphanedeki şablonlar. Çift tık ya da Enter belgeye ekler.
4. **Canvas** (ortada): her eleman bir kutu, sink pad'leri solda, src pad'leri sağda, Request şablonları `+ sink_%u` gibi. Şablon başvurusu tek
   kutudur, açık pad'leriyle. Yerleşim kendiliğinden, soldan sağa. Bir src pad'inden bir kutuya ya da pad'e sürüklemek bağlar. Seçim
   (eleman, başvuru ya da bağ); Delete seçileni siler; yakınlaştırma ve kaydırma.
5. **Properties** (solda, seçime göre): elemanın özellikleri türlerine göre (açma kutusu, liste, sayı, metin), varsayılana dönme; başvurunun
   parametreleri; bağın caps'i ve sink pad'inin özellikleri (`compositor`'ın `xpos`'u gibi).
6. **Edit:** Undo, Redo, Delete. Geri almak kaydedilmiş hâle dönünce `●` kalkar.
7. **Doğrulama** her düzenlemeden kısa bir süre sonra kendiliğinden, açınca ve içe alınca hemen; **Pipeline > Validate** elle. Durum çubuğunda "Validating…" ve Cancel.
   **Validation** paneli (altta): durum, ileti, hatalar, açık pad'ler, `left` elemanlar; bir satıra tıklamak o elemanı seçer.
8. **Pipeline > Run / Stop**: doğrulamanın çaldığı kısmı çalıştırır (dosyaya yazmadan). v2'deki gibi Run, son doğrulama tamam ve eksiksizse
   açıktır. **Log** paneli satırları, sonunda sonucu gösterir. Çalışırken ve bir arka plan işi sürerken belge düzenlenemez.

Arayüz dili İngilizce (v2 kararı). Pencere ve belge arasındaki iş kuralları Qt'siz modüllerdedir; ekranlar yalnız gösterir ve bildirir.

## 1. v2'den korunanlar ve değişenler

| Ne | 7a'da |
|---|---|
| `.conf` biçimi, konum tutmaması | Aynı (`doc.conffile`). Yerleşim her açılışta hesaplanır |
| "Save always writes"; doğrulanmamış kayıt `complete=0` | Aynı (`doc.session`) |
| Değişiklik kuralı: geri alma sırası kaydedildiği yerde değilse değişmiştir | Aynı (§3.1) |
| Run geçici kopyayı çalıştırır, dosyayı yalnız Save yazar; yalnız kaynağın ulaştığı kısmı (`trackedSubplan`); doğrulanmamış ya da eksik belgede kapalı | Aynı: `Session::PlayedPlan()` çalıştırılır (doğrulamanın da çaldığı); `commands`'ın `run_ready` kuralı |
| Doğrulama beklemesi 35 ms (`studio/documenttiming/documenttiming.h:6`) | Aynı |
| Geri alma: en çok 64 adım (`pipeline/pipeline/pipeline.cpp:186`); geri almak eleman adlarını yeniden kullanmaz | Aynı |
| En düşük GStreamer 1.16 (`startupcheck.h:16`) | 1.20: v3'ün derleme tabanı (`v3/CMakeLists.txt:29`) |
| Koyu tema ve renkleri | v2'nin `Theme` renk değerleri alınır (yalnız renkler; açık tema sonra) |
| Sol çekmece (picker, özellikler) | Sabit sol panel, iki bölüm |
| ELK yerleşimi, kutuları elle taşımak | Basit katmanlı yerleşim (§3.4); taşıma yok |
| Sekmeler, Explorer, proje dosyası, sıcak çıkış, sürüm geçmişi, dosya izleyici | Yok (§8) |
| Şablon kopyasını yerinde açıp düzenlemek | Yok: başvuru tek kutu; şablon ayrıca açılıp kaydedilir |

## 2. Modüller

AGENTS.md'nin dört sorusu her yeni modül için: **kapsam** (ürünün hangi işi), **iş** (tek cümle), **ev** (neyin parçası), **kullandıkları**.
Hepsinin kapsamı "pipeline tasarlamak ve gözlemek"tir (ürün kapısı).

| Modül | İş (başlığın ilk satırı) | Sır | Ev | Kullandıkları | Sv |
|---|---|---|---|---|---|
| `model.history` | the undo history of a document | C42: geri almanın gösterimi (bütün belgenin kopyaları; sınır) | `model/` | model.graph | L2 |
| `doc.session` (büyür) | undo, redo, new; değişiklik = geri alma sırası ≠ kaydedildiği yer; doğrulama iki yarıda (§3.1) | — | — | + model.history | L5 |
| `doc.validationschedule` | when a document is validated again | C26: bekleme süresi, yeni düzenlemenin eskisini iptal etmesi | `doc/` | os.clock | L1 |
| `doc.library` | the factory catalog, asked once | C27: neyin önbellekte durduğu, ne zaman tazelendiği | `doc/` | engine.api, model.catalog, model.caps | L3 |
| `doc.environment` | whether the engine can be used, and why not | C36: neyin sorulduğu, en düşük GStreamer sürümü | `doc/` | engine.api, model.catalog | L3 |
| `commands` | the studio's commands: names, keys, and why one is off | C34: komut kümesi ve etkinlik kuralları | kök | — | L0 |
| `layoutengine` | where each box of a graph is drawn | C13: yerleşim algoritması (7a: katmanlı; sonra ELK, aynı arayüzle) | kök | — | L0 |
| `qtui` | what every screen shares in Qt | C17: tema, ortak sorular (Prompt), işi GUI iş parçacığı dışında yapıp sonucu ona getirmek | kök | Qt (iptal `CancelToken`'la çağıranın işi) | L0 |
| `ui.canvas` | the document drawn and edited by hand | C37 (kanvas): kutular, pad'ler, bağlar, seçim, sürükleyerek bağlama | `ui/` | qtui, layoutengine, model.graph, model.catalog, model.padkey, Qt | L4 |
| `ui.drawer` | the element list and the properties of what is selected | C37 (çekmece): arama, özellik editörleri | `ui/` | qtui, model.catalog, model.caps, model.graph, model.padkey, Qt | L4 |
| `ui.panes` | validation and log | C37 (paneller) | `ui/` | qtui, doc.session (`Validation`), engine.api, model.padkey, Qt | L6 |
| `ui.window` | the main window: menus, panels, one document at work | C37 (pencere) ve pencerenin akışı: düzenleme → doğrulama, çalıştırma, kaydetme soruları | `ui/` | ui.canvas, ui.drawer, ui.panes, qtui, commands, doc.session, doc.editrules, doc.importing, doc.templates, doc.validationschedule, doc.library, doc.environment, engine.api, model.graph, model.plan, model.catalog, model.padkey, os.clock, Qt | L7 |
| `gates.gstpipestudio` | Kapı | — | `gates/` | ui.window, qtui, engine.supervisor, os.places, os.files, forge.store, gst.base, Qt | L8 |

**`gates.gstpipestudio` yapıldı (2026-12-18):** `gstpipestudio [<pipeline.conf>]`. Önce `gst::Init` (`--gst-*` seçeneklerini alır),
sonra `QApplication`; tema; `os::places()`'tan şablon kütüphaneleri, işçi ve eklentilerle `SupervisorEngine`; `check` = `gst::Init`
başarısızsa yeniden dener, sonra `doc::Check(hata, engine.Version())`; `Window`, `Start`, verilen dosya için `Open`. `doc.environment`
de kullanılır (tablodakine ek).

- `commands` rehberde L6'ydı ("komutlar oturumu kullanır"); 7a'da komutu **çalıştıran** pencere, `commands` yalnız adı, kısayolu ve kapalılık
  kuralını bilir. Durumu bir `State` yapısıyla alır, kimseyi kullanmaz (L0). Rehber bu commit'te düzeltilir.
- `ai.bridge`, `doc.projectfile`, `doc.savepolicy` 7a'da açılmaz: kullanıcıları yok.
- Kullandıkları doğrudan kullanılanlardır (`misc-include-cleaner` ve modül haritası bunu ister); "Qt" `LIBS`'tedir. Seviyeler bunlarla
  değişmez.
- Ad alanları: `gps::model`, `gps::doc`, `gps::commands`, `gps::layoutengine`, `gps::qtui`, `gps::ui`.
- Carbon `model.history`'nin `doc/session/`'a katılmasını ya da `doc.environment`'ın ertelenmesini önerdi (§10, 13). İkisi de kalır:
  geri almanın gösterimi (C42) ve en düşük sürüm kuralı (C36) ayrı değişebilen kararlardır; arayüzleri §3'te.
- **Qt kuralı:** yalnız `qtui`, `ui.*` ve `gates.gstpipestudio` Qt kullanır. `check_uses.py` bunu denetler (yeni kural). Qt yalnız Docker
  geliştirme imajında var (`/opt/Qt/6.8.3`); ana makinede `find_package(Qt6)` bulamazsa bu modüller atlanır, motor ve MCP yine derlenir.
  `GPS_REQUIRE_QT=ON` (Docker, CI) atlamak yerine hata verir.

## 3. Arayüzler (taslak)

### 3.1 `model.history`, `doc.session`

```cpp
// history.h – the undo history of a document.
// Secret (C42): a step is the whole document as it was (documents are small: a copy is cheap and never wrong).
class History {
 public:
  static constexpr int kMaxUndos = 64;  // v2: pipeline/pipeline/pipeline.cpp:186 (65 states)

  explicit History(model::Graph first);

  const model::Graph& now() const;  // the state shown now
  std::int64_t at() const;          // a number for that state; never reused

  void Add(model::Graph next);  // forgets what could be redone; keeps at most kMaxUndos undos
  bool CanUndo() const;
  bool CanRedo() const;
  void Undo();
  void Redo();
};
```

`Session` geçmişi tutar (`history_`, `saved_at_`): `Edit` bir adım ekler, `Undo()`/`Redo()` geri alır, `CanUndo()`/`CanRedo()`
sorar; `modified()` = `history_.at() != saved_at_`. `Open` ve `New()` geçmişi sıfırlar; `New()` yolu, doğrulamayı ve geçmişi siler
(Don't Save'den sonra New, Open ve Import onu çağırır). Bir geri alma da doğrulamayı unutturur (`validation_` gider), tıpkı düzenleme gibi.

- **`complete`'in sahibi `Session`:** kaydederken `validation_ && validation_->report.complete` yazılır (açılan dosyanın değeri, hiç
  değişmediyse). Doğrulama belgeye (`Header`) yazmaz; böylece geçmişteki kopyalar eski bir `complete` taşımaz ve geri almak doğrulanmamış
  belgeye `complete=1` yazdırmaz.
- **Adlar geri dönmez:** `Undo()`/`Redo()`'dan sonra `Header::next`, görülen en büyük değere çekilir; geri alıp eklemek eski adı vermez
  (v2'deki gibi).
- **Doğrulama iki yarıda, ikisi de GUI iş parçacığında** (Carbon 1): `Session` tek iş parçacıklıdır.

```cpp
struct ValidationJob {
  std::int64_t at = 0;              // the history state it is of
  model::Plan played;               // what a source leads to; also what Run plays
  std::vector<std::string> left;    // the elements it leaves out
};
std::variant<ValidationJob, std::string> StartValidation() const;  // the string: there is no plan
// Keeps the report if the document is still at job.at; otherwise forgets it. Returns what it kept.
std::optional<Validation> FinishValidation(const ValidationJob& job, engine::Report report);
std::variant<model::Plan, std::string> PlayedPlan() const;  // Run's plan; one owner with StartValidation
```
Arka planda yalnız `doc::Play(engine, job, *token)` çalışır (`std::shared_ptr<engine::CancelToken>`, iş bitene dek yaşar): `job.played`'i
`engine.Validate`'e verir; çalınacak bir şey yoksa motoru çağırmadan söyler, `left` boş değilse `complete` yanlıştır (yalnız motoru ve işi
kullanır, her iş parçacığından çağrılabilir). Bugünkü `Validate(cancel)` (MCP) bu üçüyle yazılır: `StartValidation` → `Play` →
`FinishValidation`; kural tek yerde. **Yapıldı (2026-12-16):** `model.history` (+ `Reset`: Open ve New numarayı sürdürür; eski bir işin
`at`'ı yeni belgeye uymaz) ve `doc.session`'ın büyümesi.

### 3.2 `doc.validationschedule`

```cpp
// validationschedule.h – when a document is validated again.
// Secret (C26): the wait after an edit, and that an edit cancels the validation that runs.
class ValidationSchedule {
 public:
  static constexpr std::chrono::milliseconds kWait{35};  // v2: studio/documenttiming/documenttiming.h:6

  void Edited(os::Moment now);  // the document changed: one is due after kWait
  void DueNow();                // open, import, Validate: one is due at once
  // When to start one, if one is to start and none runs; 0: now.
  std::optional<std::chrono::milliseconds> DueIn(os::Moment now) const;
  int Started();                // the id of the run
  void Finished(int id);        // a late Finished of a cancelled run changes nothing
  void Cancel();                // the status bar's Cancel: none is due
  bool cancel_wanted() const;   // Edited() came while one ran
};
```
Saati çağıran verir (`os::Now()`); test kendi `os::Moment` değerleriyle sürer, beklemez. Saatin tek sahibi `os.clock`.
**Yapıldı (2026-12-16):** v2'deki gibi `Edited`, `DueNow` ve `Cancel` çalışanı iptal ettirir (`cancel_wanted`, `Finished`'e dek);
pencere işin `CancelToken`'ını buna göre keser. Pencerenin `State.validating`'i için `running()` eklendi.

### 3.3 `commands`

```cpp
// commands.h – the studio's commands: names, keys, and why one is off.
// Secret (C34): the set of commands and the rules that turn them off.
enum class Command {
  kNew, kOpen, kSave, kSaveAs, kSaveTemplate, kImport, kQuit,
  kUndo, kRedo, kDelete, kValidate, kRun, kStop,
};
struct State {
  bool engine_ready = false;
  bool empty = true;
  bool modified = false;
  bool has_path = false;
  bool can_undo = false;
  bool can_redo = false;
  bool has_selection = false;
  bool validating = false;
  bool running = false;
  bool busy = false;       // open, import or a catalog question runs in the background
  bool run_ready = false;  // the last validation is there, ok and complete
};
struct CommandText {
  std::string_view text;  // "&Save"
  std::string_view keys;  // "Ctrl+S"; "": none
};
CommandText TextOf(Command command);
std::string WhyOff(Command command, const State& state);  // "": on; otherwise why not, the tooltip says it
```
Kurallar: `kRun` boş belgede, motor yokken, çalışırken, doğrularken, `busy` iken ve `run_ready` değilken kapalı (v2'nin
`runBlockedReason` metinleriyle, `controller.cpp:111-120`); çalışırken ve `busy` iken düzenleme komutları kapalı ("Stop the run to edit").
Kanvas, eleman listesi ve özellik formu da aynı kuralla kapanır: pencere `WhyOff(kDelete, state)`'i onlara da uygular. `kSave` her
zaman açık (değişiklik yoksa da yazar).

**Yapıldı (2026-12-16), tanımdan farkı:** `run_ready` yerine `Verdict verdict` (`kNone`, `kProblem`, `kIncomplete`, `kReady`): Run'ın
kapalılığı v2'nin dört metnini ayırır. `modified` ve `has_path` çıktı (kullanan kural yok). Save, Save as, New, Open ve geri alma
düzenleme kuralına uyar (v2: "Save is off for the same reasons"); Import ve oynatma komutları ayrıca motoru ister. Tuşlar `"; "` ile
ayrılır (`"Ctrl+R; F5"`); Stop `Shift+F5`. `All()` komutları sırayla verir.

### 3.4 `layoutengine`

```cpp
// layoutengine.h – where each box of a graph is drawn.
// Secret (C13): the layout algorithm (7a: layers; ELK later, behind the same face).
struct Box {
  std::string id;
  double width = 0;
  double height = 0;
};
struct Edge {
  std::string from;
  std::string to;
};
struct Placed {
  double x = 0;
  double y = 0;
};
std::map<std::string, Placed> LayOut(const std::vector<Box>& boxes, const std::vector<Edge>& edges);
```
Katman = kaynaktan en uzun yol; katman içinde sıra, bağlı olduklarının ortalamasına göre (bir tur barycenter); döngü yok sayılır (belge
döngüye izin vermez). Aynı girdi aynı yeri verir. Kutu ölçüsünü çağıran verir: yazının genişliğini yalnız Qt bilir (`ui.canvas` ölçer).
`geometry` (C44) 7a'da açılmaz.
**Yapıldı (2026-12-17):** katmanlar soldan sağa, aralıklar v2'nin ELK ayarı (katmanlar arası 70, kutular arası 40); `Placed` sol üst
köşedir; katmanlar birbirine göre ortalanır; bilinmeyen bir kutunun ya da döngüyü kapatan bir bağın kenarı yok sayılır.

### 3.5 `qtui`

- `Theme`: v2'nin koyu renkleri ve yazı tipleri; `Apply(QApplication&)`.
- `Prompt` (soyut; testte senaryolu bir eşi verilir, kalıcı diyalog beklenmez): `AskSave(name) → SaveAnswer::kSave | kDontSave | kCancel`,
  `ShowError(text)`, `AskLines(title, label)` (çok satır: gst-launch), `AskOpenPath()`, `AskSavePath()`.
- `Background`: `Run(work, done)` işi bir iş parçacığında yapar, `done`'u GUI iş parçacığında çağırır; `engine::CancelToken` ile iptal.
  Motor çağrıları (doğrulama, katalog, içe alma, çalıştırmanın beklenmesi ve `RunHandle`'ın yok edilmesi) hep buradan geçer; GUI hiç
  beklemez. `RunObserver`'ın `log`/`finished` çağrıları motorun iş parçacığından gelir; GUI'ye `QMetaObject::invokeMethod` ile taşınır. `QThread` ve
  `QMetaObject::invokeMethod` ile; `QtConcurrent` değil (istisnaları taşımak için yapılmış, v3'te istisna yok).

### 3.6 Ekranlar

- `ui.canvas`: `CanvasView` (`QGraphicsView`): `Show(graph, pads)` (`pads`: her kutunun pad'leri, `doc::OpenPads`'in verdiği
  `model::PadTemplateInfo`'lar); `using Selection = std::variant<std::monostate, std::string, model::SrcPadKey>` (hiçbiri, eleman ya da
  başvuru, bağ); sinyaller `Selected(Selection)`, `LinkWanted(src, src_pad, sink, sink_pad)`, `DeleteWanted(Selection)`. Ne çizeceğini bilir, neyin geçerli olduğunu bilmez: bağı `doc::Editor` kabul ya da ret eder, ret durum çubuğunda yazılır.
  **Yapıldı (2026-12-17):** `Pads = std::map<kutu, std::vector<PadTemplateInfo>>`; bir bağın andığı ama listede olmayan pad de çizilir.
  `LinkWanted`'in `sink_pad`'i `""`: pad'e değil kutuya bırakıldı. `Select(selection)` gösterir, sinyal vermez; `Show` sonrası seçilen
  gittiyse `Selected(hiçbiri)`. Pencerenin ipuçları ve testler için `PadPoint(kutu, pad)` ve `Where(selection)`. Ctrl+tekerlek yakınlaştırır,
  boş yerde sürüklemek kaydırır. Seviye L2 (tanımda L4: `qtui` L0 oldu).
- `ui.drawer`: `ElementList` (arama; sinyaller `FactoryAdded(name)`, `TemplateAdded(name)`), `PropertyForm`:
  `ShowElement(name, FactoryInfo, values)`, `ShowTemplate(name, exposed, values)`, `ShowLink(src_pad, caps, sink_pad_info, values)`;
  sinyaller `Changed(property, value | nullopt)`, `CapsChanged(caps)`, `SinkPadChanged(property, value | nullopt)`. Pencere bunları
  `Editor::SetProperties`, `SetCaps`, `SetSinkPadProperties`'e verir.
  **Yapıldı (2026-12-18):** `ElementList::Show(factories, templates)` (önce şablonlar; arama fabrika adını, uzun adını ve sınıfını
  okur; Enter gösterilen ilkini ekler), `PropertyForm::ShowNothing`, `ShowTemplate(name, template_name, parameters, values)`,
  `ShowLink(title, caps, sink_pad, values)`; `Values = std::map<ad, değer>`, olmayan varsayılandır. Düzenleyici türe göre: `boolean`
  onay kutusu, `enum` liste, gerisi satır (`object`/`boxed`/`pointer` gösterilmez); her satırda varsayılana dönme düğmesi, ayarlı olanın
  adı kalın. Eski satırlar `deleteLater` ile gider: pencere formu bir düzenleyicinin kendi sinyalinin içinde yeniden kurabilir.
  `model.graph`'ı kullanmaz; seviye L2.
- `ui.panes`: `ValidationPane` (`Show(Validation)`, sinyal `ElementClicked(name)`), `LogPane` (`Append(line)`, `Finished(RunResult)`).
  **Yapıldı (2026-12-18):** `ValidationPane::Show` üstte durum, eksiksizlik, süre ve iletiyi, altta satır satır tanıları, reddedilen
  bağları, hiç gelmeyen pad'leri, boş pad'leri ve `left` elemanları gösterir; `ShowText` (ör. "Not validated yet"). `LogPane::Clear`,
  `Append`, `Finished` ("— Stopped after 2.5 s · sink: no display"); en çok 5000 satır. Durum ve son metinleri panelindir (`wire`'ın
  sözcükleri protokolündür). Seviye L6.
- `ui.window`: menüler `commands`'tan (`TextOf`, `WhyOff`), her olay döngüsü turunda bir kez tazelenir; akış:
  düzenleme → `session_.Edit` → kanvas ve özellikler yeniden → `schedule_.Edited(os::Now())` → zamanı gelince
  `session_.StartValidation()` → `Background` ile `engine.Validate` → GUI'de `session_.FinishValidation` → `schedule_.Finished(id)`.
  **Yapıldı (2026-12-18):** `Window(engine, template_libraries, check, prompt = nullptr)`: `doc::Library`'yi kendisi kurar; `check` (kapının
  `gst::init` + `Check`'i) `Start`'ta ve Retry'da arka planda sorulur, hazır değilse kanvasın yerinde neden ve Retry. Menüler her olay
  döngüsü turunda bir kez `commands`'tan tazelenir; kanvas, eleman listesi ve özellik formu düzenleme kuralına uyar. Açarken, içe alırken
  ve eklemeden önce eksik fabrikalar `Background`'da önbelleğe alınır (`WithFactories`); motorun beklenmesi gereken her çağrı (katalog,
  doğrulama, içe alma, çalıştırmanın bırakılması) oradan geçer. Run `PlayedPlan`'ı çalıştırır; `RunObserver`'ın satırları kuyruklu
  çağrıyla GUI'ye gelir. Kaydedilmemiş değişiklik varken New, Open, Import ve kapatmak sorar. İçe alma yoklaması 1000 ms (MCP'nin
  `add_gst_launch`'ı gibi). `qtui::Prompt` soyut; `DialogPrompt` Qt'nin diyaloglarıyla, `AskName` şablon adı için eklendi.
- `doc.library` (`Library : engine::Catalog`): fabrika bilgisinin önbelleği, bir kilitle; GUI iş parçacığında yalnız önbellekten cevap
  verir. `Prefetch(factories)` eksikleri `Background`'da sorar: açarken, içe alırken ve önbellekte olmayan bir eleman eklenmeden önce
  (v2'nin `fetchMissing`'i, `controller.cpp:265-271`). `Refresh()` unutturur. `doc::Editor` bunu `Catalog` olarak alır.
  **Yapıldı (2026-12-17), tanımdan farkı:** `Library : engine::Engine` (yalnız `Catalog` değil): katalog cevaplarını (eklenti dosyası
  dışında hepsini, bulunamayanlar dahil) tutar, `Validate`/`Run`/`Import`'u motora geçirir; böylece `Session` de (doğrulamayı başlatırken
  sorduğu fabrikalar) aynı önbelleği kullanır. Önbellekte olmayan bir soru motora gider: GUI iş parçacığı beklemesin diye pencere önce
  `Missing`'e bakar, eksikleri `Background`'da `Prefetch` eder. Kilit motor sorulurken tutulmaz.
- `doc.environment`: `Readiness Check(std::string_view init_error, const model::VersionInfo& version)`; `struct Readiness { bool ready;
  std::string why; }` (`kMinGst = {1, 20}`); metin durum çubuğuna ve Retry ekranına. Kapı `gst::init` başarısız olsa da pencereyi açar; Retry `gst::init`
  ve `engine.Refresh()`'i yeniden dener.
  **Yapıldı (2026-12-17):** `Readiness { bool ready; std::string text; }`: `text` hazırken durum çubuğunun satırı (v2: "GStreamer 1.20.3 ·
  NVIDIA elements: 57"), değilken nedeni (başlayamadı / sürümünü söylemedi / eski). Yalnız `model.catalog`'u kullanır.
- Sinyal ve yuvalar da yöntemdir: Google adları (`Selected`, `LinkWanted`). Qt'nin sanal yöntemlerini ezenler (`paintEvent`,
  `mousePressEvent`) Qt'nin adını taşır; clang-tidy'nin ad denetimi ezen yöntemlere bakmaz.

## 4. Testler

| Test | Neyi |
|---|---|
| `history_test` | ekle, geri al, yinele, 64 geri alma sınırı, `at` |
| `session_test` (büyür) | geri almanın değişiklik kuralı; kayıttan sonra geri alıp yinelemek; `New()`; geri alınca `complete=0` ve adın yeniden kullanılmaması; eski bir `FinishValidation`'ın unutulması |
| `validationschedule_test` | bekleme, art arda düzenleme, çalışırken düzenleme → iptal, geç gelen `Finished(eski id)`, `Cancel`, `DueNow` |
| `library_test` | bir fabrika bir kez sorulur; `Prefetch` eksikleri getirir; `Refresh` unutturur |
| `environment_test` | `gst::init` hatası / eski sürüm / hazır |
| `commands_test` | her komutun kapalılık kuralı (`run_ready`, `busy` dahil) ve kısayolların çakışmaması |
| `layout_test` | zincir, dallanma, birleşme, bağsız kutu, aynı girdi aynı çıktı |
| `window_test` (`testing/check.h` + Qt Test'in olay yardımcıları, `offscreen`, sahte motor) | aç → kutular; ekle (fabrika, şablon başvurusu ve açık pad'leri); sürükleyerek bağla; bağı seç, caps'ini değiştir, sil; özellik ve parametre değiştir; geri al; kaydet ve şablon olarak kaydet; içe al; doğrulama paneli ve satıra tıklamak; durum çubuğunda Cancel; Run → Log → Stop; motor yok → Retry; kapatırken soru (senaryolu `Prompt`). Her durumun ekran görüntüsü derleme klasörüne |
| `gui_smoke` (Docker, gerçek motor, `QT_QPA_PLATFORM=offscreen`) | `examples/` altından bir `.conf` açılır, doğrulanır, çalıştırılır; log gelince Stop (`kInterrupted`; örnekler canlı ve sonsuz); ekran görüntüleri |
| | **Yapıldı (2026-12-18):** `ui.window`'un testi (`gps_test` bir modüle bağlanır; kapı modül değildir): `SupervisorEngine` + derlenmiş `gps-engine-worker`, `examples/monitoring/01-live-baseline.conf`. Kapının kablolaması küçük olduğundan testte yeniden kurulur. |
| `check_uses_test.py` (büyür) | Qt'nin izinsiz bir modülün, kapının ya da testin `LIBS`'inde olması |

Ekran görüntülerine ben bakarım (v2'deki gibi). Kullanıcının denemesi §8'deki soruya bağlıdır.

## 5. Süreç tablosu

| İş | Süreç |
|---|---|
| Katalog, doğrulama, içe alma, çalıştırma | `engine.supervisor` (MCP'deki gibi); GUI iş parçacığı hiç beklemez |
| Kaydetme, açma | GUI iş parçacığı (küçük dosyalar) |

## 6. Rehber değişiklikleri (bu adımın commit'lerinde)

- §6 seviyeler: `commands` L0 (§2), `layoutengine` L0, `doc.validationschedule` L1, `doc.library` L3, `doc.environment` L3, `qtui` L3,
  `ui.canvas`/`ui.drawer` L4, `ui.panes` L6, `ui.window` L7, kapı L8.
- §9'un 7. adım satırı: "7a sade çekirdek; gerisi 7a'dan sonra kararlaştırılır".
- Qt kuralı `check_uses.py`'ye.

## 7. Bilinen sınırlar (7a)

- Kutular elle taşınamaz; yerleşim her değişiklikte baştan hesaplanır.
- Tek belge; ikinci bir dosya açmak ilkini kapatır.
- Şablonun içi kanvasta açılmaz.
- Ölçüm (`processingMs` vb.) gösterilmez; Run yalnız log ve sonuç verir.
- Kapı `libgstreamer-1.0`'a yükleme anında bağlıdır (v2'nin `gui/`'si değildi); GStreamer hiç kurulu değilse pencere açılmaz, paket
  bağımlılığı bunu önler. `gst::init`'in hatası ise pencerede gösterilir (§0, 1).

## 8. 7a'dan sonra sorulacaklar

**Deneme yolu (2026-12-18, kullanıcının seçimi): `.deb`.** `v3/scripts/make_deb.sh` (Docker'da, Qt'nin olduğu yerde) `v3/packaging/`'in
`studio` bileşenini kurar ve `build-deb-v3/GstPipeStudio-v3-<sürüm>~<adım>-<ubuntu>-<mimari>.deb` yapar: paket `gstpipestudio-v3`, v2'nin
`gstpipestudio` paketinin yanına kurulur (`/usr/lib/gstpipestudio-v3`, komut `gstpipestudio-v3`, menüde "GstPipeStudio 3 (preview)").
İçinde pencere, `gps-engine-worker` ve derlendiği Qt (RPATH + `qt.conf`; `sqldrivers` ve `egldeviceintegrations` dışarıda) var; sistem
bağımlılıkları `dpkg-shlibdeps`'ten. SDK'lar, `gps-mcp` ve öteki araçlar bu pakette yok. Kullanıcı klasörleri v2'ninkilerle aynıdır
(şablon kütüphanesi paylaşılır).

Kullanıcıya, 7a'yı denedikten sonra hangilerinin, hangi sırayla geleceği sorulur: sekmeler · Explorer ve projeler · sıcak çıkış ve sürüm geçmişi ·
dosya izleyici · şablonu yerinde düzenlemek · ELK ve elle taşıma · ölçüm paneli · özel eleman sihirbazı ve editörü · dışa aktarma penceresi ·
MCP köprüsü (açık pencereyi yapay zekâyla sürmek) · açık tema · ilk açılış rehberi.

**Kullanıcı 7a'yı nasıl dener?** Qt ana makinede yok. İki yol: (a) v3 için ilk `.deb` (Qt'yi içine alır, v2'deki gibi; paketleme işi öne
alınır), (b) GUI'yi Docker'da çalıştırıp pencereyi ana makinenin ekranına vermek. 7a bitmeden kullanıcıya sorulur.

## 9. Google stili ve araçlar (S9, 2026-12-16)

### 9.1 Bu sürümde değişenler

- Adlar `style-google.md` §4.1'e göre: türler ve fonksiyonlar `PascalCase`, erişimciler `snake_case` (`now()`, `at()`,
  `cancel_wanted()`), üyeler `snake_case_`, sabitler ve sayımlayıcılar `kName`. `long` yerine `std::int64_t`; süreler
  `std::chrono::milliseconds`, an `os::Moment` (`os.clock`, adım 7'den önce açıldı).
- `doc.validationschedule` `os.clock`'u kullanır: L0 → L1. Diğer seviyeler bugünkü `check_uses.py --levels` ile tutuyor
  (`doc.session` L5, `engine.supervisor` L4, `os.places` L1, `forge.store` L2).
- `commands::Info info(Command)` → `CommandText TextOf(Command)`: fonksiyon adı bir tür adıyla aynı olamaz (S5'in çakışma kuralı).

### 9.2 Tek kelimelik yöntemler (çözüldü, 2026-12-16)

S5'in ad kuralı (`'^[a-z][a-z0-9_]*$'`) tek kelimelik küçük adları `snake_case` sayıp bırakmıştı: `Session::edit/open/save`,
`Editor::add/remove`, `CancelToken::cancel`... Kullanıcının kararıyla 7a'dan önce ayrı bir commit'te çevrildi (`Edit`, `Open`, `Save`,
`Plan`, `Validate`, `Add`, `Remove`, `Connect`, `Cancel`...; 280 ad, 155 dosya). `v3/.clang-tidy` artık küçük harfi yalnız adıyla
sayılan erişimcilere (`graph`, `path`, `elements`...), `set_*`'e ve PascalCase'i bir türü gizleyecek adlara (`package`, `spec`, `entry`...)
tanıyor; yeni bir erişimci oraya eklenir. Ayrıntı `style-google.md` §2.14.

### 9.3 Qt'nin araçlarla buluşması (7a'nın ilk commit'i, `qtui`'yle birlikte)

Carbon'un 2., 10. ve 12. bulguları; çözüm `style-google.md`'ye de yazılır. **Yapıldı (2026-12-16):** 1, 3, 4, 5, 7, 8 — `qtui`
(`Theme`, `Background`) zinciri kanıtladı. **İlk `Q_OBJECT`'le (`ui.canvas`, 2026-12-17):** 2 ve 6 yapıldı (`gps_module(... MOC <başlık>)`). **`ui.window`'la (2026-12-18):** 9 yapıldı (`ui_window` sınıf diyagramı); `Prompt` geldi.

1. **CMake:** `gps_program` `LIBS` alır ve `gps_map_uses`'ı çağırır (bugün yalnız `SOURCES;DEPS`, `v3/cmake/module.cmake:182-194`).
   `find_package(Qt6 COMPONENTS Widgets Test)`; `GPS_REQUIRE_QT` seçeneği.
2. **moc:** `AUTOMOC` yok; `Q_OBJECT` başlıkları `qt6_wrap_cpp` ile açıkça sayılır, çıktısı `CXX_CLANG_TIDY`'siz ayrı bir OBJECT kütüphanesinde
   derlenir. Böylece `GPS_LINT=ON`'da moc çıktısı clang-tidy'ye girmez (CMake 3.22'de `SKIP_LINTING` yok; `v3/` dışındaki autogen dosyası
   "no checks enabled" hatası verir, §2.5'teki `sdk/` gibi).
3. **Modül haritası:** `gps_map_uses` `INTERFACE_LINK_LIBRARIES`'i izler (Qt6::Widgets → Gui → Core), üreteç ifadelerini atar;
   `<prefix>/include/QtX` klasörleri varken üst `<prefix>/include`'ı şemsiye yapmaz (yoksa bütün Qt modülleri açılır).
4. **`misc-include-cleaner`:** `IgnoreHeaders`'a `Qt[A-Za-z0-9]+/.*` (Qt'nin `<QWidget>` → `qwidget.h` yönlendirmesi).
5. **`check_uses.py`:** `Qt6::*` yalnız `qtui`, `ui.*`, `gates.gstpipestudio` ve onların testlerinde; `gps_test`'in `LIBS`'i de denetlenir.
6. **Qt sınıfları ve clang-tidy:** yıkıcı bildiren `QObject` alt sınıfı kopyalamayı açıkça siler (`cppcoreguidelines-special-member-functions`);
   tek argümanlı kurucular `explicit`. Qt'nin sanal yöntemlerini ezenler Qt'nin adını taşır (ad denetimi ezen yöntemlere bakmaz).
7. **İstisnasızlık:** Qt 6 `-fno-exceptions` ile çalışır; `QtConcurrent` kullanılmaz (§3.5).
8. **CI:** `v3-check.yaml`'a `scripts/check_qt.sh` (`pr-check.yaml`'daki önbellekle), `-DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3 -DGPS_REQUIRE_QT=ON`;
   `paths`'e `scripts/check_qt.sh` ve `examples/**`; ekran görüntüleri artifact. Her GUI testi `QT_QPA_PLATFORM=offscreen`.
9. **Diyagram:** `v3/.clang-uml`'e `ui_window` (class) eklenir; Qt sınıfları `include: namespaces: [gps]` ile dışarıda kalır.

## 10. Carbon incelemesi (2026-12-16)

`gemini-4-carbon-medium`, salt okunur kopyada; tam metin `evidence/carbon-step7-review.md`. Karar: **READY-WITH-FIXES**, 13 bulgu.
Önemlileri kaynakta doğrulandı (35 ms, `session.cc:137-139`, `module.cmake:182-194`, `startupcheck.h:16`, `controller.cpp:111-120`).

| # | Bulgu | İşlenişi |
|---|---|---|
| 1 | `Session::validate` arka planda: yarış, eski `complete`, geri alınan ad | Doğrulama iki yarıda, GUI'de (§3.1); `complete`'in sahibi `Session`; `Header::next` geri dönmez; 64 geri alma = 65 durum; `RunObserver` ve `RunHandle` §3.5 |
| 2 | Qt araç zinciriyle derlenmez | §9.3 (1–5) |
| 3 | Eksik doğrudan DEPS; rehberde üç seviye | §2 tablosu, §6 |
| 4 | Bağ seçilemez ve silinemez; başvuru parametresi ve bağ caps'i düzenlenemez | §0 (4–5), §3.6 (`Selection`, `PropertyForm`) |
| 5 | `New` yok; Don't Save'den sonra açılamaz; Import belirsiz, tek satır | `Session::New()`; Import yeni belge, `AskLines` (§0, §3.1, §3.5) |
| 6 | `doc.library` arayüzü yok; GUI katalog için bekler | §3.6: önbellek + `Prefetch` |
| 7 | `doc.environment` arayüzü yok; nedeni bilemez; 1.16/1.20 | §3.6: `Check(init_error, version)`, 1.20; Retry; §7 |
| 8 | 600 ms v2 değil (35 ms); geç `Finished` | §3.2: 35 ms, `Started()` id verir, `Cancel`, `DueNow` |
| 9 | Run'ın v2 kapısı ve `trackedSubplan` düştü; çalışırken düzenleme | §0 (8), §1, §3.3 (`run_ready`, `busy`), `PlayedPlan()` |
| 10 | CI GUI'yi sessizce atlar; `offscreen` yok | §2 (`GPS_REQUIRE_QT`), §9.3 (8), §4 |
| 11 | `gui_smoke` sonsuz örnekte takılır; testler eksik | §4: Stop, senaryolu `Prompt`, eksik akışlar, `check_uses_test` |
| 12 | `QObject` alt sınıfları ve clang-tidy; ad alanları; §9.2 | §9.3 (6), §2 ad alanları; §9.2 kullanıcının kararıyla çözüldü |
| 13 | `model.history` ve `doc.environment` ince | Kalır (§2): ikisinin de ayrı değişen kararı var, arayüzleri yazıldı |

## 11. Adım 7b — ölçüm (Observe), 2026-12-18

Kullanıcı sırayı bana bıraktı ("devam edelim"). Ürünün üç ayağından tasarlamak 7a'da var; gözlemek (Observe) yalnız Log'du. 7b, v2'nin
"Live metrics" panelini (`gui/document/panes/metrics/telemetrypanel.cpp`) ve kutuların altındaki ölçüm satırlarını
(`elementitem.cpp`'nin `mergeTelemetry`'si) getirir. Motor tarafı hazır: `RunOptions::measure`, `RunObserver::Sample`, 250 ms'de bir
örnek (`engine.metrics`).

**Kararlar.**
1. Run her zaman ölçer (v2'nin ayrı "Start monitoring" düğmesi yok): bir Run, bir gözlem.
2. Şablon başvurusunun elemanları plana yeni adlarla girer (`doc.templates`'in `Place`'i). Hangi plan elemanının hangi kutuda çizildiğini
   `doc.templates` bilir; `Expand` bunu isteyene söyler. Başvurunun kutusu, elemanlarının en kötüsünü gösterir (v2: "Max").
3. Örneklerin tutulması, hızlar (arabellek/s) ve kutu başına en kötü değer Qt'siz bir modülün sırrıdır; panel ve kanvas yalnız gösterir.
4. Ölçüm satırları bir sonraki Run'a ya da düzenlemeye kadar kalır.

| Modül | Değişiklik | Sır / iş |
|---|---|---|
| `doc.templates` | `Expand(doc, source, owners = nullptr)` | yerleştirilen her elemanın başvurusu (`owners[eleman] = başvuru`) |
| `doc.session` | `Owners()` | `Plan()`'ın her elemanının çizildiği kutu: kendisi ya da geldiği başvuru |
| `doc.trend` (yeni, L3) | `Trend`: `Clear`, `Add(MetricsSample)`, `elements()`, `Row Last(element)`, `Series(element, Metric)`, `Notes(owners)`; `Text(value, Metric)` | bir Run'ın örnekleri: eleman başına son 120, hızlar, kutu başına en kötü; sayıların yazılışı |
| `ui.canvas` | `ShowNotes(map<kutu, vector<string>>)` | kutunun altındaki satırlar (neyin yazıldığını bilmez) |
| `ui.panes` | `MetricsPane`: `Show(const Trend&)`, `Clear()` | tablo, eleman ve ölçü seçimi, eğri |
| `ui.window` | Run `measure=true`; `Sample` kuyrukla gelir; Metrics sekmesi; doğrulama satırına tıklamak başvuruyu seçer | akış |

**Yapıldı (2026-12-18), tanımdan farkı:** `doc.trend` `Row`/`Point` ve `Number`/`NameOf`/`AllMetrics` verir; satırlar "Processing  1.2
ms", başvuruda "Max processing …". Kanvas notlarla birlikte grafiği yeniden yerleştirir (notlar kutunun altına yer açar); bunun için
çizdiği belgeyi ve pad'leri tutar. Grafiğin çizgi renkleri `qtui::SeriesColor` (v2'nin altı rengi). Doğrulama satırına tıklamak da
`Owners()`'la başvurunun kutusunu seçer. `gui_smoke` gerçek motorla ilk örneği bekler (`smoke-metrics.png`).

Testler: `templates_test` (sahipler), `session_test` (`Owners`), `trend_test` (hız, 120 sınırı, bilinmeyen = −1, kutu başına en kötü,
yazılış), `panes_test` (tablo satırları), `canvas_test` (satırlar ve ekran görüntüsü), `window_test` (sahte motorun örnekleri → tablo ve
kutu satırları), `gui_smoke` (gerçek motorla en az bir örnek).

## 12. Pencerenin bölünmesi (2026-12-18)

v3 ile v2'nin karşılaştırmasında `ui/window/window.cc` 809 satıra varmıştı (v2'nin `gui/mainwindow.cpp`'si 821): birbirinden ayrı
değişen dört iş tek dosyadaydı. Kullanıcının kararıyla ("önce pencereyi böl") 7c'den önce sırlarına göre bölündü; davranış değişmedi.

| Modül | Seviye | Sır |
|---|---|---|
| `ui.docview` | L6 | belgeden kanvasa ve forma ne verildiği: kutunun pad'leri, seçimin özellikleri, belgenin istediği fabrikalar (`PadsOf`, `ShowSelected`, `FactoriesOf`) |
| `ui.fileflow` | L6 | dosya komutları ve belgeden çıkmadan önceki soru; içe alma yoklaması (`FileFlow`, kancalarla pencereye söyler) |
| `ui.runflow` | L7 | düzenlemeden sonra doğrulama, doğrulamanın ve çalıştırmanın arka plana gidip gelmesi, cevapların gösterildiği yerler (`RunFlow`, `Changed`/`RunEnded` sinyalleri) |
| `ui.window` | L8 (kapı L9) | yerleşim, hangi komutun açık olduğu, bir düzenlemenin, seçimin ve tıklamanın neye dönüştüğü |

`window.cc` 473 satır. Akışlar pencerenin testleriyle (`window_test`, `gui_smoke`) sınanır; ayrı testleri yok (davranış aynı). Ayrıca
`ui.fileflow`'da Save de şablon listesini yeniler (önce yalnız Save As yeniliyordu).

Açık kalan: bölmeden sonraki ilk paralel koşuda `window_test` bir kez 0,32 sn'de segfault verdi; ardından GUI testlerinin 25 tekrarında,
gdb altında 100'ü aşkın koşuda ve tüm paketin üç tam koşusunda yeniden görülmedi. Nedeni bilinmiyor (bölmeden önce de var mıydı,
bilinmiyor).

Sonra (2026-12-18): `window_test` AddressSanitizer ve UBSan ile derlenip yük altında 320 kez (sekizer paralel) koşturuldu; ne çökme ne
bulgu. ThreadSanitizer Docker'da çalışmıyor (ASLR'yi kapatmak için `personality` izni yok). Çökme yeniden görülürse yığını için ASan
derlemesi (`build-docker-v3-asan`) kullanılır. Docker'da yıllardır düşen `meter_test` ise ortamdan: DeepStream'in `nvjpegdec`'i
`jpegdec`'ten yüksek sıralı, `decodebin` onu seçiyor ve NVMM bellek `compositor`'a bağlanmıyor. Test artık `parsebin` ve `funnel`
kullanıyor (kod çözmeyen, her caps'i alan; dinamik src ve istek sink pad'leri yine var): Docker'da da geçiyor.

## 13. Adım 7c — dışa aktarma (Ship), 2026-12-18

Üçüncü ayak: açık belgeyi pencereden paylaşılan kütüphane (`lib<ad>.so` + `INTEGRATION.md`) olarak dışa aktarmak. v2'nin
`gui/dialogs/export/exportdialog.cpp`'si (modül adı, çıktı klasörü, önizleme) karşılığıdır. Paketleme v3'te hazır (`ship.package`,
`gps-ship`); adı, planı ve kiti o denetler ve nedenini söyler. Pencere sorar, arka planda yürütür, sonucu gösterir.

**Kararlar.**
1. Komut `File > Export Shared Library…` (`commands::kExport`); Run'ın kuralıyla açık: motor hazır, çalışmıyor, meşgul değil, boş değil,
   son doğrulama tamam ve eksiksiz.
2. Diyalog `qtui::Prompt::AskPackage`: ad, sürüm, açıklama, klasör (Browse) ve çıktının yolu. Önerilen ad dosyanın adından,
   `ship::NameFor` ile (adın kuralı `ship.package`'ın sırrıdır; ikinci bir kopya yazılmaz). Klasör: belgenin klasörü.
3. Paketleme `Background`'da; derleyicinin satırları Log'a akar; durum çubuğunda "Exporting…" ve Cancel (doğrulamanınkiyle aynı düğme).
   Bitince Log'da kütüphanenin ve kılavuzun yolu; olmazsa nedeni hata olarak sorulur.
4. Paketlenen plan `Session::Plan()` (bütünü, kaydedildiği gibi); özel elemanlar kullanıcının eklenti klasöründen (`forge::Store`).
5. `.deb` kiti taşır (`/usr/lib/gstpipestudio-v3/kit`); derleme araçları `Recommends` (`os::kInstallTools`'un paketleri).

| Modül | Değişiklik |
|---|---|
| `commands` | `kExport` ve kuralı |
| `ship.package` | `NameFor(text)`: bir metinden `package()`'ın kabul ettiği ad |
| `qtui` | `Prompt::AskPackage`, `DialogPrompt`'ta küçük bir diyalog |
| `ui.exportflow` (yeni) | `ExportFlow`: sor, arka planda paketle, satırları ve sonucu göster, Cancel |
| `ui.window` | `Window::Folders{template_libraries, package_kit, plugins}`; komut ve durum |
| `gates.gstpipestudio` | kit ve eklenti klasörünü verir |

Testler: `commands_test` (kural), `package_test` (`NameFor`), `window_test` (kit yokken: neden gösterilir, iz bırakmaz), `gui_smoke` (gerçek
motor ve kitle örnek dışa aktarılır, `lib<ad>.so` var).

**Durum (2026-12-18).** Yapıldı. `ui.exportflow` L7'de; pencere L8, kapı L9. Dışa aktarma çalışırken `busy` sayılır: düzenleme,
Run ve öteki komutlar kapalı, durum çubuğunda "Exporting…" ve Cancel. Pencere kapanırken ya da yok olurken paketleme durdurulur
(klasör olduğu gibi kalır). `gui_smoke` örneği gerçekten derler (`libpipeline_01_live_baseline.so`, `INTEGRATION.md`).

## 14. Adım 7d — sekmeler, 2026-12-19

Birden fazla belge aynı anda açık; her biri bir sekme. v2'nin belge sekmelerinin karşılığı (Explorer ve projeler değil).

**Kararlar.**
1. Bir sekme bir `ui.document`'tır (L8): belge (`doc::Session`), kanvası, Validation/Log/Metrics panelleri, akışları
   (`FileFlow`, `RunFlow`, `ExportFlow`) ve kendi `qtui::Background`'ı. Bir sekmeyi kapatmak ötekilerin işini beklemez.
2. Pencere (`ui.window`, L9) sekmeleri, ortak sol paneli (eleman listesi, özellik formu: güncel sekmenin seçimi), menüleri ve
   durum çubuğunu tutar; belge komutlarını (Save'den Stop'a) güncel sekmeye verir (`Document::Do`, `Document::Fill`).
3. New yeni sekme açar. Open: dosya açıksa sekmesine geçer; değilse güncel sekme dokunulmamışsa (dosyasız, değişmemiş, boş)
   onda, yoksa yeni sekmede açar. Import da öyle; vazgeçilirse onun için açılan sekme kapanır. Bunlar artık "kaydedilmemiş
   değişiklik" sormaz ve bir çalıştırma sürerken de açıktır (başka sekmeye giderler).
4. Close Tab (Ctrl+W, sekmedeki ×): değişiklik varsa sorar; çalışırken kapalı. Son sekme kapanırsa boş bir sekme gelir.
   Pencere kapanırken her değişmiş sekme sırayla sorulur; Cancel kalır.
5. Her sekme kendi pipeline'ını çalıştırabilir (her çalıştırma kendi worker sürecinde). Pencerenin kendi arka plan işi (katalog
   listesi) belge komutlarını kapatmaz.

Testler: `commands_test` (yeni kurallar), `window_test` (içe alma yeni sekmede; açık dosyanın sekmesine geçiş; dokunulmamış
sekmenin alınması; Close Tab; kapanışta her sekmenin sorulması).

## 15. Adım 7e — şablon kendi sekmesinde; `window_test` çökmesinin kökü, 2026-12-19

**Şablonu açmak.** Kanvasta bir şablon başvurusunun kutusuna çift tıklamak (`CanvasView::OpenWanted`) şablonun dosyasını
(`ui::TemplatePathOf`: başvurunun `template` adı, `Session::TemplateFiles()`'ta) kendi sekmesinde açar; açıksa sekmesine geçer
(v2'nin yerinde düzenlemesinin karşılığı, sekmeyle). Şablonlar önbelleksiz diskten okunur: bir belge kaydedilince
(`Document::TemplatesChanged`) şablon başvurusu olan her sekme yeniden çizilir ve doğrulanır (`Document::ReadTemplates`;
çalışırken değil). Bir dosya açılınca yalnız eleman listesi yenilenir (`Document::FileChanged`: yanındaki şablonlar).

**Çökmenin kökü (§12'deki).** Bellek bozulması değildi. Art arda iki eleman eklenince ikisinin katalog bilgisi arka planda
ayrı ayrı getiriliyordu; hangisi önce biterse o önce ekleniyordu. Ters sırada `videotestsrc_0` yoktu, test `*PadPoint(...)` ile boş
bir `optional`'ı açıp çöp noktaya sürükledi, link olmadı, sonraki form alanı `nullptr` oldu: segfault. Ekran görüntüsü açıkken
zamanlama değiştiği için orada sık (~%25), başka yerde seyrekti. Kullanıcı için de kusurdu (hızlı iki ekleme ters sırada).
Düzeltme: `Document::WithFactories` istekleri sırayla bekletir (`RunReady`), cevaplar hangi sırayla gelirse gelsin. Test bunu
belirlenimci olarak sınar: getirilmesi gereken `queue`'dan hemen sonra bilgisi hazır `cam` eklenir, adlar `queue_2`, `cam_3`'tür.
Ayrıca durum çubuğundaki Cancel gizliyken de yerini korur (doğrulama başlayınca kanvas kaymaz) ve testin `Settled`'ı bekleyen
olayları da işler.

## 16. Adım 7f — özel elemanlar pencereden (Extend), 2026-12-19

Ürünün dördüncü ayağı. v2'nin eklenti sihirbazı ve editörünün (718 satır) yerine küçük bir çekirdek: motor tarafı (`forge.*`) v3'te
hazırdı.

**Kararlar.**
1. `Elements > New Custom Element…` (`kNewElement`): kimlik, ad ve başlangıç türü sorulur (`qtui::Prompt::AskElement`: video
   filtresi, ses filtresi, dönüştürücü, kaynak, hedef, genel). Tanım `forge::Starter(id, ad, archetype)`'tan gelir (türün
   portları `forge.spec`'in kuralı; MCP de kullanabilir). `Workshop::Create`, kaynak dosyası masaüstünün editöründe açılır
   (`Prompt::ShowFile`), eleman hemen derlenip kurulur.
2. `Elements > Build Custom Element…` (Ctrl+B, `kBuildElement`): hangisi sorulur (`Prompt::AskChoice`), derlenip kurulur.
   Kaynağı düzenleyen kullanıcı bununla yeniden yapar.
3. Derleme `ui.elementflow` (L7) ile arka planda; satırlar güncel sekmenin Log'una (sekme kapanırsa satırlar düşer:
   `QPointer`), durum çubuğunda "Building the custom element…" ve Cancel. Kurulunca katalog yenilenir: eleman listesi ve her
   sekme yeniden çizilip doğrulanır (`Document::ReadCatalog`; çalışırken değil). Kurallar: motor hazır, aynı anda tek derleme;
   belge komutları açık kalır.
4. Uygulama (gate) eleman klasörünü (`os::places().plugins`, motor da oradan yükler) ve SDK'yı (`element_sdk`) verir. `.deb`
   SDK'yı `/usr/lib/gstpipestudio-v3/sdk` altına koyar (`GPS_ELEM_INSTALL_DIR`, SDK'nın kendi kurulum kuralları).

Testler: `spec_test` (her türün başlangıç tanımı kurallara uyar, türü odur), `commands_test`, `window_test` (SDK yokken: eleman
yapılır, kaynağı gösterilir, derleme hatası söylenir; Build hangisini sorar), `gui_smoke` (gerçek SDK ile `smoke_filter` derlenir,
kurulur, motorun kataloğundadır). `.deb`'in SDK'sı ana makinede `gps-element` ile bir eleman derledi.

## 17. Adım 7g — sıcak çıkış (hot exit), 2026-12-19

v2'nin `BackupService` + `DocumentBackup` + `documenttiming`'inin (C25'in sıcak çıkış yarısı) sade karşılığı.

**Kararlar.**
1. Kaydedilmemiş bir sekmenin işi, son değişiklikten 1 s sonra yedeklenir (`ui::HotExit`, her sekmede bir tane). Belge dosyasının
   tuttuğuna dönünce (kaydedildi) yedeği gider.
2. Pencereyi kapatmak bir şey sormaz: bekleyen yedekler o an yazılır. Sonraki açılış sekmeleri sırasıyla, değişiklikleriyle geri
   getirir (`Session::Restore`: kaydedilene dek "değişmiş"; geri alma geçmişi yoktur). Sekmeyi kapatmak eskisi gibi sorar; kaydedilmeden
   kapanan sekmenin yedeği gider.
3. Yedeğin dosyaları `doc.backups`'ın sırrı (L1, Qt'siz): `<id>.conf` belgenin metni (önce yazılır), `<id>.path` hangi dosyanın
   olduğu ("" hiçbiri; en son yazılır, o yoksa yedek sayılmaz). Kimlikler yapıldıkları sırayla dizilir.
4. Klasör `os::places().backups` (`$XDG_STATE_HOME/GstPipeStudio/gstpipestudio/backups`, `GPS_USER_DIR` ile `<user>/state/backups`);
   uygulama (gate) pencereye verir. Klasör verilmezse (testler) sıcak çıkış kapalıdır: kapatmak eskisi gibi her değişmiş sekmeyi sorar.
5. Açılmayan bir yedek (bozuk metin) silinmez: durum çubuğu nedenini ve kimliğini söyler, metin klasörde kalır.

**Bilinen sınırlar.** v2 aynı anda çalışan iki uygulamayı bir kilitle ayırıyordu; v3'te ikisi aynı yedekleri görür (ikincisi
birincinin yedeklerini de açar). Sürüm geçmişi ve dosya izleyici gelmedi.

Testler: `backups_test` (yazılır, sırayla listelenir, yarım olan sayılmaz, silinir), `session_test` (Restore: bozuk metin, değişmiş
kalır, değişiklik üstüne açılmaz, kaydedince temiz), `places_test`, `window_test` (iki değişmiş sekme: kapatmak sormaz, iki yedek;
yeni pencere ikisini geri açar; kaydedilmeden kapanan sekmenin yedeği gider; kaydedilenle kapatınca klasör boşalır).
