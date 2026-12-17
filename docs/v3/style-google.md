# v3 — Google C++ stili ve kuralların araçla denetlenmesi

> Durum: plan, ikinci sürüm (2026-12-15); S0–S8 bitti, S9'un tanım ve inceleme yarısı bitti (2026-12-16, §2.5–§2.13). Kullanıcının kararı: v3'te Google C++ Style Guide tamamen uygulanır; kurallar elle değil
> araçla denetlenir; araçlar ancak işimizi kolaylaştırıyorsa alınır. 7. adımdan önce gelir; 7. adımın tanımı yeni adlarla yeniden yazılır.
> Kaynaklar §9'da.

## 0. Kısa sonuç

| Araç | Ne kazandırır | Ölçülen |
|---|---|---|
| **clang-format** (Google) | Biçimi kimse elle yapmaz: kaydederken, commit öncesi, CI'da | v3'ün tamamı 1,6 sn; ilk geçiş 181 dosya, +19 524 / −13 757 satır |
| **clang-tidy** (Google'ın Cloud C++ yapılandırması temel) | Adlar, include-what-you-use, `long`, `explicit`, `override`... yazarken görünür, çoğu kendiliğinden düzelir | v3'ün tamamı `-j4` 31 sn; 682 fonksiyon adı, 9 266 düzeltme, 0 çakışma |
| **Clang modül haritası** (`-fmodules-decluse`) | **DEPS kuralını derleyici denetler**; `check_uses.py`'nin include taraması gereksizleşir | bütün v3 23 sn, 0 hata; bilerek silinen bir `use` ve üç eski delik yakalandı (§2.3) |
| **clang-uml** | Modül, include ve sınıf diyagramları koddan üretilir; belgeler kodla birlikte değişir | 3 diyagram 23 sn; kullanılmayan DEPS'i bulmaya yaramıyor (§2.5) |
| cpplint | — | gerekmiyor: yalnız onun bildiği kurallar az, `check_uses.py`'ye geçer |

`check_uses.py` kalır ama küçülür (S1): DEPS'i okuyup seviye ve döngü hesaplar, klasör = ad ve GStreamer yüzü kurallarını denetler.
Hangi başlığın içerilebileceğini derleyici (DEPS ve LIBS'ten üretilen harita), gizli kullanımı ve yasak standart başlıkları clang-tidy denetler.

## 1. Araştırma: araçlar ve kim nasıl kullanıyor

### 1.1 clang-tidy

- **Ad kuralı** (`readability-identifier-naming`): her tür için ayrı seçenek: `ClassCase`, `StructCase`, `FunctionCase`, `MethodCase`,
  `PrivateMemberSuffix`, `EnumConstantPrefix`, `GlobalConstantPrefix`... Her birinin `...IgnoredRegexp`'i var. Düzeltmeyi kendisi yazar.
- **Google'ın yapılandırması** ([google-cloud-cpp/.clang-tidy](https://github.com/googleapis/google-cloud-cpp/blob/main/.clang-tidy)):
  `google-*, bugprone-*, misc-*, modernize-*, performance-*, portability-*, readability-*` açık, ~30'u gerekçesiyle kapalı,
  `WarningsAsErrors: "*"`. Ad seçenekleri Google kılavuzunun aynısı, **bir farkla:** `FunctionCase: aNy_CasE`. Yani Google kendi projesinde
  fonksiyon adını hiç denetlemiyor; `Foo()` ile erişimci `foo()` ikisi de geçiyor. `misc-include-cleaner`'ı da kapatmışlar.
- **Ad çakışması fonksiyon/tür karışıklığı değil, C++'ın kuralı:** araç fonksiyonu ve türü ayırıyor. Ama `class Writer` içinde `Value()`
  adlı bir yöntem olunca sınıfın içinde `Value` artık o yöntemdir; `json::Value` türü gölgelenir ve derleyici "`Value` does not name a type"
  der. Google bu yüzden erişimcilere `value()` / `set_value()` biçimini tanır.
- **Bizim seçimimiz Google'ınkinden sıkı:** fonksiyon ve yöntem ya `PascalCase` ya tamamen küçük harf (`snake_case`, erişimci biçimi)
  olur; **camelCase olmaz.** Bu, `FunctionCase: CamelCase` + `FunctionIgnoredRegexp: '^[a-z][a-z0-9_]*$'` ile yazılır ve denendi (§2.2).
- **`misc-include-cleaner`**: dosyanın kullandığı her sembolün başlığını doğrudan içermesini ister; gereksiz include'u bulur, eksiği ekler.
- **`portability-restrict-system-includes`**: `<...>` başlıkları için izin/yasak listesi; klasördeki `.clang-tidy` (`InheritParentConfig`) ile
  modül başına değişir.
- **Çalıştırma yolları:** `run-clang-tidy -p build -j4` (bütün ağaç), `clang-tidy-diff.py` (yalnız değişen satırların uyarıları; dosyayı
  yine bütün çözümler), CMake'in `CXX_CLANG_TIDY` hedef özelliği (derleme sırasında, hedef başına; uyarıyı gösterir, hata için
  `--warnings-as-errors`; `SKIP_LINTING` dosya başına kapatır).

### 1.2 clang-format

- `BasedOnStyle: Google`; Google Cloud C++ üstüne yalnız `PointerAlignment: Left`, `QualifierAlignment`, include grupları ekliyor
  ([google-cloud-cpp/.clang-format](https://github.com/googleapis/google-cloud-cpp/blob/main/.clang-format)).
- `git clang-format` yalnız değişen satırları biçimler (commit öncesi); `clang-format --dry-run --Werror` CI'da denetler;
  `.clang-format-ignore` dosya hariç tutar.
- Sürüm sabitlenir: biçim sürümden sürüme değişir. Editör, Docker ve CI aynı ana sürüm (23).

### 1.3 Clang modül haritası ile katman denetimi

Clang'ın modül haritası dilinde bir modül hangi başlıklara sahip olduğunu ve hangi modülleri kullandığını (`use`) söyler.
`-fmodules-decluse -fmodule-name=<modül> -fmodule-map-file=<harita>` ile derlenen bir dosya, `use` etmediği bir modülün başlığını içerirse
derleyici hata verir: *"module doc.conffile does not directly depend on a module exporting 'doc/session/session.h'"*. C++20 modülleri
gerekmez; Bazel'in `layering_check`'i aynı mekanizmayı kullanır. Proje GCC'yle derlense de clang-tidy bu bayraklarla çalışır.

### 1.4 clang-uml

[clang-uml](https://github.com/bkryza/clang-uml) (Apache-2.0, son sürüm 0.7.0, 3 Aralık 2026, LLVM 23 desteği) `compile_commands.json`
üzerinden koddan diyagram üretir:

| Diyagram | Bize ne verir |
|---|---|
| `package` (`package_type: directory`) | Klasörler = modüller; okları **kullanılan sembollere** göre: gerçek uses yapısı |
| `include` | Dosyadan dosyaya include okları, klasöre göre gruplu |
| `class` | Bir modülün yüzü: sınıflar, kalıtım, bileşim (ör. `engine.api`'nin `Engine`/`RunControl`'ü) |
| `sequence` | Bir çağrı zinciri (ör. "Validate" GUI'den worker'a) |

Çıktılar PlantUML, Mermaid (package ve include hariç), GraphML ve **JSON** (betiklerin okuyabileceği model). Filtreler (`paths`,
`namespaces`, `context`, `dependants`/`dependencies`) bir alt ağacı ayırır. `generate_links` her kutuyu kaynağına bağlar. Kurulum:
`ppa:bkryza/clang-uml` (jammy destekli). Örnek kullanımlar: godot, curl, drogon, yaml-cpp, FreeCAD, chromium diyagramları
([clang-uml-examples](https://github.com/bkryza/clang-uml-examples)); amaç belgelerdeki diyagramların kodla güncel kalması.
Yavaş olabilir; diyagram başına `glob` dar tutulur.

**Mimari denetimi için değil:** S0'da denendi. Paket okları yalnız türler arası ilişkilerden (üye, kalıtım, parametre türü) çıkıyor;
v3 çoğunlukla serbest fonksiyon çağırıyor (`os.files`, `gst.base`), bu yüzden 231 DEPS'in 120'si "kullanılmıyor" göründü: yanlış.
Kullanılmayan DEPS'i include satırları daha doğru buluyor (§2.5); clang-uml yalnız belge diyagramları içindir.

### 1.5 Editör, commit öncesi, CI

| Yer | Araç | Kazanç |
|---|---|---|
| Editör | Kullanıcının VS Code'undaki **cpptools** clang-tidy ve clang-format 23.1.1'i getiriyor (ana makinede kurulum yok); alternatif **clangd** eklentisi (`.clangd`: `ClangTidy`, `MissingIncludes: Strict`) cpptools'la birlikte kullanılmaz | Kural yazarken görünür, kaydedince biçim, tek tıkla düzeltme |
| Derleme | CMake `CXX_CLANG_TIDY` (bizim `GPS_LINT=ON` seçeneğimizle, yalnız v3 hedefleri) | Her derlenen dosya denetlenir; katman hatası derleme hatası olur |
| Commit öncesi | `git clang-format`, `clang-tidy-diff.py` (yalnız değişenler); istenirse `pre-commit` | Saniyeler |
| CI | Bütün ağaç: `clang-format --dry-run --Werror`, `run-clang-tidy`, katman denetimi, clang-uml diyagramları (artifact); hazır seçenek `cpp-linter/cpp-linter-action` (PR'a not düşer; kendisi başarısız olmaz, ayrı adım gerekir) | Kimse unutamaz |

## 2. Ölçümler (v3'ün kopyası, VS Code'daki clang-tidy/clang-format 23.1.1)

### 2.1 Tarama

Eklentinin clang'ı GCC 12 dizinini seçiyor, makinede yalnız GCC 11 başlıkları var; iki ek argüman gerekiyor:
`--extra-arg=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/11 --extra-arg=-isystem/usr/lib/gcc/x86_64-linux-gnu/11/include`.

| Ne | Sonuç |
|---|---|
| Bütün v3 (120 çeviri birimi, `-j4`) | 31 sn; tek dosya 0,5 sn |
| Bulunan | 7 065 ad, 1 698 include, 344 `long`, 188 süslü parantez, 48 `using namespace`; ayrıştırma hatası 0 |
| Gizli kullanım | yakalandı: `doc/session/session.cpp` `model::Graph`, `CancelToken`, `Plan`'ı başka başlıklardan alıyor |

### 2.2 Adlar

- Otomatik düzeltme: 682 fonksiyon/yöntem adı, 9 266 değişiklik, 0 çakışma, dosyalar arasında tutarlı (`--export-fixes` + birleştirici).
- Derleme 7 dosyada kırıldı: yöntem adı bir tür adını gölgeledi (`Writer::Value` / `json::Value`, `PadOrigin()` / `struct PadOrigin`) ve bir C
  sembolü yeniden adlandırıldı. 63 yeni ad bir tür adına eşit (üst sınır).
- Çözüm denendi: §1.1'deki kural `addItem`, `padOrigin`, `Stop` (enum) adlarını yakaladı; `Write`, `value`, `set_value`,
  `gps_symbol_nobody_has`, `kDaysInAWeek`, `kRun`'ı geçirdi. Göç betiği, PascalCase hâli bir türle çakışan adı `snake_case` yapar
  (`padOrigin` → `pad_origin`); bu Google'ın erişimci biçimidir ve kurala uyar. Kalanlar elle.

### 2.3 Katman denetimi

DEPS'ten üretilen harita (54 modül + her modülün `tests` modülü + `testing`) ve dosya başına `-fmodule-name`:

| Deneme | Sonuç |
|---|---|
| Bütün v3 | 23 sn, 0 hata (`check_uses.py` ile aynı sonuç) |
| Haritadan `doc.session`'ın `use "model.graph"` satırı silindi | hata: `session.h:14` |
| (a) DEPS'te olmayan modül | hata |
| (c) başka modülün `tests/` başlığı | hata |
| (f) göreli yol (`../../engine/api/api.h`) | hata (derleyici dosyanın kendisine bakıyor, yazılışına değil) |
| (d, e) `<glib.h>`, `<QWidget>` | geçti: sistem başlıkları modülde değil → `portability-restrict-system-includes` |

### 2.4 Biçim

Google biçimi (Google Cloud C++'ın ayarlarıyla) bütün v3'e 1,6 sn'de uygulandı: 181 dosya, +19 524 / −13 757 satır. Davranış değişmez,
tek commit; `.git-blame-ignore-revs`'e girer.

### 2.5 S0 ölçümleri (2026-12-15)

Kurulum: Docker geliştirme imajına `scripts/check_lint_tools.sh` ile apt.llvm.org'dan clang-tidy/clang-format **23.1.8** (`jammy-23` dalı
kararlı sürüm; 24 geliştirme dalı) ve PPA'dan **clang-uml 0.7.0** (jammy paketi LLVM 15 ile derlenmiş). İmaj +2,1 GB. Dockerfile'da Qt'den
sonra ayrı katman: araç değişince Qt yeniden derlenmez. (Var olan imaj eski `gstpipestudio/scripts/` yolundan kurulduğu için önbellek
tutmadı; katman var olan imajın üstüne eklendi, eskisi `gstpipestudio-dev-deepstream:pre-lint` adıyla duruyor.) İmajda yalnız GCC 11
var, GCC ek argümanı orada gerekmiyor.

`v3/scripts/lint.sh --all`, bugünkü `v3/.clang-tidy` ile (her bulgu bir kez sayılır; başlık birçok kaynaktan görülse de):

| | Ana makine (VS Code 23.1.1) | Docker (23.1.8) |
|---|---|---|
| Süre | 29 sn | 28 sn |
| clang-format (bugünkü kök `.clang-format`'a göre) | 4 031 yer | 4 031 yer |
| clang-tidy | 2 993 bulgu, 0 hata | aynı |
| ayrıntı | 1 698 include, 909 ad, 182 süslü parantez, 101 `long`, 48 `using namespace`, 32 özel üye, 23 sistem başlığı | aynı |

Tek dosya (`lint.sh v3/doc/session/session.h`): 1,1 sn; yalnız o dosyadaki bulgular sayılır.

`CMAKE_CXX_CLANG_TIDY` (derleme sırasında, `-j4`, Make):

| | Düz | clang-tidy ile |
|---|---|---|
| Temiz derleme | 36 sn | 69 sn |
| Bir `.cpp` değişti | 2,9 sn | 3,9 sn |
| Çok kullanılan `model/graph/graph.h` değişti | 21,7 sn | 37,5 sn |

Sonuç: `GPS_LINT` varsayılan kapalı; geliştirici `lint.sh` (değişenler, ~1 sn), CI `GPS_LINT=ON` ya da `lint.sh --all`. `sdk/` v3 klasörü
dışında olduğu için yukarıda bir `.clang-tidy` görmüyor ("no checks enabled"); S1'de `GPS_LINT` yalnız `gps_module` hedeflerine verilir.

clang-uml (Docker, `-t 4`): `v3_modules` (package), `doc_include` (include) 23 sn'de üretildi. `engine_api` (class) üretilemedi: `engine/api`
yalnız başlık, `glob` bir `.cpp` ister; sınıf diyagramı modülün testinden ya da bir kullanıcısından alınır. Paket okları kullanılmayan
DEPS için güvenilmez (§1.4). Include satırlarıyla basit sayım: 17 DEPS'i modülün kendi (test dışı) dosyaları hiç içermiyor; bir kısmı
yalnız testler için, bir kısmı başka başlık üzerinden kullanım (`misc-include-cleaner` S6'da düzeltir). `check_uses.py`'ye S1'de girer.

cpptools (1.36.0) ayarları `package.json`'dan okundu, kullanıcının editöründe denenmedi. `.vscode/` git'e girmiyor (kişisel); önerilen:

```json
"C_Cpp.default.compileCommands": "${workspaceFolder}/build-v3/compile_commands.json",
"C_Cpp.codeAnalysis.clangTidy.enabled": true,
"C_Cpp.codeAnalysis.clangTidy.args": ["--extra-arg=--gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/11"]
```

`C_Cpp.clang_format_style` zaten `file`. Bugünkü `.vscode/settings.json`'daki `cmake.sourceDirectory` artık var olmayan
`gstpipestudio/`'yu gösteriyor.

### 2.6 S1 ölçümleri (2026-12-15)

Harita 894 satır (54 modül, 54 test modülü, `testing`, 2 kütüphane). `lint.sh --all` katman denetimiyle 28 sn, 0 hata; `GPS_LINT=ON`
temiz derleme (Docker, Ninja, `-j4`) 64 sn, 0 hata. Bilerek bozulan dosyalar (`lint.sh <dosya>`):

| Deneme | Sonuç |
|---|---|
| (a) `doc.conffile` DEPS'te olmayan `doc/session/session.h` | hata |
| (c) `gst.parse` testi `engine/api/tests/fake.h` (engine.api DEPS'te değil) | hata |
| (d) `doc.planning` `<glib.h>` | hata |
| (e) LIBS'siz test `<glib.h>` | hata (`file not found`: yolu da yok) |
| (f) göreli yol `../../engine/api/api.h` | hata |
| (g) `gst.registry` `<gst/gst.h>` (LIBS'inde GStreamer yok) | hata |
| `gst.pipeline` `<gst/gst.h>` (LIBS'inde var); `engine.local` testi `engine/api/tests/fake.h`; LIBS'li test `<glib.h>` | geçti, doğru |
| `GPS_LINT=ON` derlemede (a) | derleme durdu: `FAILED: .../conffile.cpp.o` |

`check_uses.py`'nin eski delikleri (c, d, e, f, dolaylı kullanım) böylece kapandı; (i) GStreamer'ın yüz olmayan başlıkta görünmesi
`check_uses.py`'de kaldı. `check_uses.py`'nin 8 testi `architecture.uses_test` olarak ctest'te.

`check_uses.py --unused` 17 DEPS'i hiçbir dosyanın içermediğini söylüyor; `misc-include-cleaner` hepsinde kullanımın başka bir başlık
üzerinden olduğunu gösteriyor (ör. `gates.gps-run` `model::Plan`'ı `model/plan/plan.h`'yi içermeden kullanıyor). Yani DEPS doğru,
eksik olan doğrudan include: S6'daki `misc-include-cleaner --fix`'ten sonra `--unused` kural olur.

S6 için not: include-cleaner, `gst.registry`'nin GStreamer sembollerini yüz başlık (`gst/base/gst.h`) üzerinden değil doğrudan
`<gst/gst.h>`'den almasını istiyor. Yüz başlıklar `// IWYU pragma: export` ile işaretlenirse include-cleaner yüzü kabul eder.

### 2.7 S3: biçim (2026-12-15)

`v3/.clang-format` (§4.2) bütün v3'e uygulandı: 181 dosya, +19 332 / −13 579 satır; derleme ve 62 test geçti. Yolda çıkanlar:

- **Ham dizgiler:** Google biçimi `R"cpp(...)cpp"` içini de C++ diye biçimliyor. `forge.codegen`'in şablonları kullanıcının özel
  elemanının kaynağıdır; biçimlenince ürünün çıktısı değişti ve `gates.gps-mcp.cli_mcp_build` testi kırıldı. `RawStringFormats: []`
  işe yaramıyor: clang-format Google'ın listesini **öğe öğe** eziyor (`--dump-config` gösterdi). Çözüm: `Cpp` girdisinin yedi
  ayracının yedisi de v3'ün kullanmadığı `gps_off`. Doğrulama: biçimden önce ve sonra bütün ham dizgilerin metni aynı.
- **Sürüm farkı:** 23.1.8, kapanan `}`'den sonraki yorumu 23.1.1'den farklı hizalıyor (3 yer). 23.1.8'in çıktısını 23.1.1 de kabul
  ediyor; ağaç Docker'ın 23.1.8'iyle biçimlendi, iki sürüm de 0 yer diyor. Başvuru sürümü Docker/CI'ınki.
- **Süslü parantez bulguları 182 → 609:** tek satırlık `if/else` ve `for`'lar satırlara bölündü; Google, tek satıra sığmayan gövdeye
  süslü parantez ister. Gerçek bulgu; S6'da `--fix`.
- Bir hata yaptım: biçim için `lint.sh --all --fix` çalıştırdım, o clang-tidy düzeltmelerini de uyguluyor. Ağaç `git checkout -- v3`
  ile geri alındı (v3'te commit edilmemiş başka değişiklik yoktu), v3 dışında hiçbir şey değişmemişti. Yalnız biçim için:
  `git ls-files 'v3/*.cc' 'v3/*.h' | xargs clang-format -i`.

### 2.8 S4: koruyucular ve lisans satırı (2026-12-15)

Planda lisans satırı ilk satırdı; ama AGENTS.md, `docs/architecture/modules.md` ve component-tree becerisi iş cümlesini başlığın
**ilk satırı** sayıyor. Anayasayı değiştirmemek için iş satırı ilk satırda kaldı; lisans satırı baştaki yorumun son satırı oldu
(SPDX satırı dosyanın herhangi bir yerinde geçerli). Başlıklarda `#pragma once` yerine hemen ardından Google koruyucusu:

```cpp
// session.h – one document at work: opened, changed, validated, saved.
// Secret: ...
// SPDX-License-Identifier: MIT
#ifndef GPS_V3_DOC_SESSION_SESSION_H_
#define GPS_V3_DOC_SESSION_SESSION_H_
...
#endif  // GPS_V3_DOC_SESSION_SESSION_H_
```

`check_uses.py` kural 4: v3'ün bütün C++ dosyalarında (modül dışındaki `testing/` dahil) iş satırı, lisans satırı ve yola uyan koruyucu;
10 testi var. clang-tidy'nin ad kuralı koruyucunun sondaki `_`'ını kabul etmiyordu (62 bulgu); `.clang-tidy`'ye yalnız
`^GPS_[A-Z0-9_]+_H_$` için istisna. Derleme ve 62 test geçti, biçim 0 yer, clang-tidy 3 404 bulgu (S3'le aynı).

### 2.9 S5: adlar (2026-12-15)

Docker'da (clang-tidy 23.1.8): yalnız `readability-identifier-naming` ile her kaynağın düzeltmeleri `--export-fixes` ile alındı
(22 sn); bir betik, PascalCase hâli bir tür adına eşit olan fonksiyonları `snake_case`'e çevirdi (yalnız 3: `buildError`,
`frameFn`, `padOrigin`; tek kelimelik küçük harfli adlar zaten `snake_case` sayıldığı için `value()` gibi erişimciler hiç
değişmedi); `clang-apply-replacements` uyguladı: 0 çakışma, 176 dosya. Ad bulguları 909 → 0.

- **Yapılandırmaya eklenen istisnalar** (ilk deneme bunları da değiştirdi; ağaç geri alınıp yeniden yapıldı): GStreamer'ın C struct
  etiketleri (`_GstElement`... önden bildirimler) ve GStreamer'ın adıyla okuduğu makrolar (`PACKAGE`, `GST_CAT_DEFAULT`).
  Test makroları `CHECK` → `GPS_CHECK` oldu (Google: makrolar proje önekli).
- **clang-tidy'nin erişemediği yerler, elle:** `auto` parametreli lambdaların içi (bağımlı adlar: `tableIn`, `templateName`,
  `nameOf`, `ageCount`, `qosDropped`), makro gövdeleri (`module.h`'nin `GPS_PACKAGED_PIPELINE`'ı, `bin_host.h`'nin `GPS_GST_PLUGIN`'i,
  `wire.cc`'nin açık şablon örneklemesi), sınıf dışında tanımlanan iki yöntem (`PluginFile`), aşırı yüklenmiş bir şablon fonksiyon
  (`UnknownOption`), anahtar sözcükle çakışan bir değişken (`inline_` → `inline_group`) ve yeniden adlandırmanın yarattığı bir
  gölgeleme (`frames.cc`: yerel `caps_` → `caps`, üyeyi gölgeledi; yerel ad `parsed` oldu).
- **Yorumlar:** eski adı geçen 54 yorumun 43'ü yeni adlara çevrildi. Kalanlar bilerek eski: v2'nin fonksiyon adları ve
  `wire.h`'deki JSON anahtarları/işlem adları (dış sözleşme). Ham dizgilerin içi (kılavuz, şablonlar) atlandı.
- **Dış sözleşmeler:** değişen 176 dosyanın hiçbirinde dizgi metni değişmedi (HEAD ile karşılaştırıldı); JSON anahtarları, CLI
  metinleri, MCP adları, üretilen kod aynı. `sdk/` ve dışa açık C sembolleri (`gps_*`) değişmedi.

Derleme ve 62 test geçti; biçim iki sürümde 0 yer; clang-tidy 2 501 bulgu (include 1 698, süslü parantez 615, `long` 101,
`using namespace` 48, özel üyeler 32, `<filesystem>` 7): S6'nın işi.

### 2.10 S6: Google'ın geri kalanı (2026-12-16)

`lint.sh --all`: 2 501 bulgu → **0**; `.clang-tidy`'de `WarningsAsErrors: '*'` açıldı. Docker'da `GPS_LINT=ON` derlemesi 79 sn, 0 bulgu.

- **Include'lar:** `misc-include-cleaner --fix` dosya dosya (birlikte uygulanınca aynı yere iki ekleme çakışıyordu). GStreamer ve
  GLib yalnız şemsiye başlıklarıyla (`<gst/gst.h>`) içerilir, glibc'nin `bits/` başlıkları da özeldir: `IgnoreHeaders` ile denetim dışı.
  `bin_host.cc` yüz başlığı (`gst/base/gst.h`) yalnız GStreamer için içerir: `// IWYU pragma: keep`. Doğrudan içerme 6 eksik DEPS'i
  ortaya çıkardı (`ai.tools`, `engine.supervisor`, `gates.gstgpsconf`, üç test); `gps_test()` bunun için `DEPS` aldı. `--unused`
  artık kural: kullanılmayan DEPS bir sorun (tek bulgu, `gates.gstgpsconf`'un `model.graph`'ı, silindi).
- **Süslü parantez:** `--fix`.
- **`using namespace` (48):** `using namespace gps;` → kullandığı her alt ad alanına bir takma ad (`namespace doc = gps::doc;`, Google
  `.cc`'de izin verir); iç ad alanını açan 12 dosyada derleyicinin önerdiği adlar `using gps::model::Graph;` olarak yazıldı.
  `forge.codegen`'in kullanıcıya yazdığı `<id>.cpp` şablonundaki satır kaldı (dış sözleşme).
- **`long` (101):** yalnız clang-tidy'nin gösterdiği yerlerde `std::int64_t`/`std::uint64_t` (yorum ve dizgilerdeki "long" değişmedi).
  Linux x86-64'te `int64_t` zaten `long`: davranış aynı.
- **`<filesystem>` (7 dosya):** `os.files` POSIX'e geçti (`realpath`, `mkdir`, `opendir`, sözcüksel `AbsolutePath`); öncesinde
  `AbsolutePath`'in `.`, `..`, `//` davranışı eski kodla teste bağlandı. `os.files` `SizeOf` aldı (`ai.tools` medya dosyası için);
  testler `TempFolder`, `MakeFolder`, `CopyFile`, `remove` kullanır. `engine/api/tests/contract.h` başka modüllerin testlerinin
  başlığı: `gps_module()` bunun için `TEST_DEPS` aldı (`check_uses.py` bilir ve denetler).
- **`<ratio>`:** yalnız `std::milli` getiriyordu; `std::chrono::milliseconds::period` aynı tür. Beş modülün her biri kendi "t'den
  beri ms" yardımcısını yazıyor: DRY sorunu, ayrı iş.
- **Özel üyeler (16 sınıf):** kaynak sahipleri ve arayüzler kopyalanamaz (`= delete`); Google'ın "ne kopyalanır ne taşınır" biçimi
  yalnız kopyayı siler, denetimin `AllowMissingMoveFunctionsWhenCopyIsDeleted` seçeneği bunu kabul eder.
- **C++20:** `CMAKE_CXX_STANDARD 20` (SDK kendi C++17'sinde kalır). Tek kırılma: silinmiş kurucusu olan yapı artık küme değil
  (`audit.cc`'nin `File`'ı kurucu aldı). clang, C++20'de modül haritasındaki başlıkları modül olarak almaya kalkıyor:
  katman denetimine `-fno-cxx-modules` eklendi (Google da C++20 modüllerini yasaklar).
- **İstisnasızlık:** `gps_cxx()` her `gps_*` hedefine ve `testing/` eklentilerine `-fno-exceptions` verir; SDK ve kullanıcının ya da
  ana programın yerine geçen kod (`ship/module`'ün `gpspkg*`, `module_test`) derleyicinin varsayılanında kalır. İki `catch` kalktı:
  `ai.transport` bir işleyicinin istisnasını "internal error" yanıtına çeviriyordu (testiyle birlikte kalktı), `ship.module`'ün C
  ABI'si istisnayı dışarı sızdırmıyordu. Artık beklenmeyen bir istisna (libstdc++'nın `bad_alloc`'u) programı bitirir. İki `std::stoi`
  zaten en çok 8 rakamla korunuyor.

Derleme ve 62 test geçti; biçim iki sürümde 0; değişen dizgi metinleri yalnız testlerde ve `os.files`'ın yeni kodunda.

### 2.11 S7: belgeler (2026-12-16)

- `docs/development/coding-style.md`: "v3: the Google C++ style" bölümü (kural → sahibi tablosu, adlar, dış sözleşmeler, `lint.sh`);
  belgenin C++17, biçim ve ad kuralları artık açıkça v2'nin.
- `AGENTS.md` §3: v3'ün doğrulama komutu (Docker'da derleme, bütün testler, `lint.sh --all`).
- `.git-blame-ignore-revs`: S2a (taşıma), S3 (biçim), S4 (koruyucular), S5 (adlar). GitHub dosyayı kendiliğinden okur; yerelde
  `git config blame.ignoreRevsFile .git-blame-ignore-revs`.

### 2.12 S8: diyagramlar ve CI (2026-12-16)

- `v3/.clang-uml`: `v3_modules` (package), `doc_include` (include), `engine_api` ve `doc_session` (class; yalnız `gps`
  türleri). `engine.api` yalnız başlık: sınıfları `engine/local/local.cc` üzerinden okunur. Testler ve `testing/` dışarıda.
- `v3/scripts/diagrams.sh [--check]`: Docker'da 4 iş parçacığıyla ~32 sn. Çıktı kararlı (iki çalıştırma aynı), mutlak yol ya da
  tarih yok; bu yüzden CI eskimiş diyagramı yakalayabilir.
- Yalnız PlantUML metni: SVG için PlantUML (Java) gerekir, imajda yok (`dot` var). GitHub `.puml` dosyasını çizmez; görmek için
  VS Code'un PlantUML eklentisi ya da sonradan imaja PlantUML (kurulum izni ister).
- `.github/workflows/v3-check.yaml`: `ubuntu:22.04` kabında `check_gst.sh`, `check_build_tools.sh`, `check_lint_tools.sh`;
  sonra derleme, `ctest`, `lint.sh --all`, `diagrams.sh --check`; diyagramlar ve bulgular artifact. GitHub'da henüz
  çalışmadı (push yok).
- Docker'da (DeepStream imajı) iki test düşüyor, ana makinede geçiyor: `os.toolchain.toolchain_test` (derleyici çağrısı
  5 sn'yi aşıyor, 2 yerine 4 sonuç) ve `gst.pipeline.meter_test` ("oynarken gelen pad'ler"). S7'den önce de vardı; ayrı iş.

### 2.13 S9: 7. adımın tanımı (2026-12-16)

- `docs/v3/step7-gui.md` Google adlarıyla yeniden yazıldı (§9): `PascalCase` yöntemler, `snake_case` erişimciler ve üyeler, `kName`,
  `std::int64_t`, süreler `std::chrono`, an `os::Moment`. `doc.validationschedule` `os.clock`'u kullanır (L1).
- Carbon (`gemini-4-carbon-medium`) READY-WITH-FIXES, 13 bulgu; hepsi işlendi (tanımın §10'u, `evidence/carbon-step7-review.md`).
  En büyükleri: doğrulama GUI'de iki yarıda (Session tek iş parçacıklı), Qt'nin araç zinciriyle buluşması (§9.3: `gps_program` `LIBS`,
  moc ayrı hedefte, harita Qt'nin geçişli bağımlılıklarını izler, `GPS_REQUIRE_QT`), v2'nin 35 ms beklemesi ve Run kapısı.
- Tanımın §9.2'sindeki soru (tek kelimelik küçük yöntemler) §2.14'te çözüldü.

### 2.14 S5b: tek kelimelik adlar (2026-12-16)

S5'in `FunctionIgnoredRegexp`/`MethodIgnoredRegexp`'i (`'^[a-z][a-z0-9_]*$'`) her tek kelimelik küçük adı `snake_case` sayıyordu; erişimci
olmayan 140 yöntem ve 226 serbest fonksiyon küçük kalmıştı. Kullanıcının kararıyla (2026-12-16) çevrildi:

- **Kural:** clang-tidy erişimciyi tanıyamaz (`ConstMethodCase` diye bir seçenek yok), bu yüzden izinler adıyla yazıldı. Yöntemde küçük
  harf yalnız `set_*`, erişimciler (`all`, `cancelled`, `count`, `current`, `elements`, `exact`, `exposed`, `folder`, `graph`, `header`,
  `kind`, `links`, `modified`, `next`, `path`, `pipeline`, `readiness`, `snapshot`, `str`, `templates`, `text`, `validation`, `why`) ve
  PascalCase'i bir türü gizleyecek adlar (`answer`, `entry`, `link`, `outcome`, `pads`, `param`, `source`, `value`); serbest fonksiyonda
  yalnız C giriş noktaları (`gps_`, `gst_`) ve tür gizleyecek adlar (`package`, `spec`, `port`, `property`, `range`, `settled`...).
  Yeni bir erişimci `v3/.clang-tidy`'ye eklenir.
- **Yöntem:** Docker'da yalnız ad denetimiyle `--export-fixes`; erişimci ve tür çakışmaları süzüldü; `clang-apply-replacements`.
  Tuzak: PyYAML 1.1 `No` adını `false` okuyup yazdı; düzeltmeler `BaseLoader` ile (her değer dizgi) yeniden yazıldı.
- **Elle:** clang-tidy'nin bıraktıkları: sanal yöntemlerin `.cc`'deki tanımları (`LocalEngine`, `SupervisorEngine`), şablon
  özelleştirmeleri ve aşırı yükleme kümeleri (`spec.cc`'nin `Names<>`/`Fields`/`Get`'i, `wire.cc`'nin `Fields`/`Get`/`Read<>`'i),
  `auto` parametreli lambdaların içi, `GPS_CHECK` makrosunun gövdesi, 16 yorum. `ship::package` tür çakışması yüzünden küçük kaldı.
- Sonuç: 280 ad, 155 dosya; dizgi metinleri değişmedi (HEAD ile karşılaştırıldı); ana makinede 63 test geçti; `lint.sh --all` 0 bulgu,
  0 biçim; diyagramlar yeniden üretildi.

### 2.15 7a'nın ilk commit'i: Qt araç zincirinde (2026-12-16)

- **CMake:** `find_package(Qt6 6.5 COMPONENTS Widgets Test)`; bulunmazsa `qtui` ve sonraki pencere modülleri atlanır, `GPS_REQUIRE_QT=ON`
  (Docker, CI, AGENTS'ın v3 komutu) atlamak yerine durur. `gps_program` `LIBS` alır.
- **Modül haritası:** `gps_map_uses` kütüphanenin kullandıklarını da izler (`Qt6::Widgets` → `Gui`, `Core`, `Platform`...; `*Private`
  ve üreteç ifadeleri dışarıda). Başka bir kütüphanenin klasörünü içeren üst klasör (Qt'nin `include/`'u) kimsenin değildir; yoksa her
  Qt modülü (kullanılmayanlar da) açılırdı. GStreamer'ın haritası değişmedi.
- **`misc-include-cleaner`:** `IgnoreHeaders`'a Qt'nin küçük harfli iç başlıkları (`QtWidgets/qwidget.h`); `<QWidget>` yazılır.
- **`check_uses.py` kural 3:** `Qt6::*` yalnız `qtui`, `ui.*`, `gates.gstpipestudio` ve testlerinde (`gps_test`'in `LIBS`'i de okunur); testi var.
- **CI:** `v3-check.yaml` Qt'yi `check_qt.sh` ve `pr-check.yaml`'daki önbellekle kurar, `-DGPS_REQUIRE_QT=ON` ile derler.
- **`qtui`:** `Theme` (v2'nin koyu renkleri, Fusion, DejaVu Sans) ve `Background` (iş bir iş parçacığında, `done` GUI'de; nesne giderken işi
  bekler ve `done`'u çağırmaz). `-fno-exceptions` ile derlendi; iki testi geçti; lint 0 bulgu. `running` erişimci listesine eklendi.
- **moc (2026-12-17, `ui.canvas`'la):** `gps_module(... MOC <Q_OBJECT başlıkları>)`; `qt6_wrap_cpp`'nin çıktısı `<hedef>_moc` OBJECT
  kütüphanesinde, clang-tidy'siz derlenip modüle katılır. Ana makinede Qt yok, Qt'li her şey Docker'da denenir.

## 3. Kuralların sahipleri

| Kural | Sahibi | Nereden okur |
|---|---|---|
| Biçim | clang-format | `v3/.clang-format` |
| Adlar, IWYU, Google kod kuralları | clang-tidy | `v3/.clang-tidy` |
| Modül yalnız DEPS'indekileri içerir (testler `testing`'i ve kendi modülünü de) | derleyici (modül haritası) | CMake `DEPS` → harita |
| Qt / GLib / GStreamer başlığı yalnız LIBS'inde o kütüphane olan modülde | derleyici (modül haritası: kütüphane de bir modül) | CMake `LIBS` → harita |
| GStreamer yalnız `gst.*` modüllerinin LIBS'inde; başlıklardan yalnız yüzler (`GST_FACES`) gösterir | `check_uses.py` | CMake `LIBS`, başlıklar |
| DEPS'te döngü yok; seviyeler; klasör = ad | `check_uses.py` | CMake `DEPS` |
| `<filesystem>`/`<ratio>`/`<cfenv>` | clang-tidy `portability-restrict-system-includes` | `v3/.clang-tidy` |
| Dosya adı (`.cc`, küçük harf), koruyucu, lisans satırı | `check_uses.py` | dosyalar (S2, S4) |
| DEPS'te yazılı ama kullanılmayan bağımlılık | `check_uses.py` (S6'dan beri kural) | include satırları |
| Yargı isteyenler (fonksiyon uzunluğu, `auto`, yorumlar, çıktı parametreleri) | inceleme (Carbon listesi) | — |

**Tek sahip: CMake.** Harita elle yazılmaz; `gps_module()`, `gps_test()`, `gps_program()`, `gps_plugin()` yapılandırma sırasında
`<build>/modules.map`'e yazar (DEPS ve LIBS zaten orada). Kaynak ağacında üretilmiş dosya olmaz, modül başına `.clang-tidy` da gerekmez.

## 4. Yapılandırmalar (taslak)

### 4.1 `v3/.clang-tidy`

Google Cloud C++'ınki temel alınır, farklar yorumla:

```yaml
Checks: >
  -*, google-*, -google-objc-*, -google-upgrade-googletest-case, -google-readability-avoid-underscore-in-googletest-name,
  readability-identifier-naming, misc-include-cleaner, portability-restrict-system-includes,
  modernize-use-override, modernize-use-nullptr, modernize-use-using, cppcoreguidelines-special-member-functions
WarningsAsErrors: '*'
HeaderFilterRegex: '/v3/.*'
CheckOptions:
  readability-identifier-naming.NamespaceCase: lower_case
  readability-identifier-naming.ClassCase: CamelCase
  readability-identifier-naming.StructCase: CamelCase
  readability-identifier-naming.EnumCase: CamelCase
  readability-identifier-naming.TypeAliasCase: CamelCase
  readability-identifier-naming.TemplateParameterCase: CamelCase
  # Google Cloud: aNy_CasE. Biz: PascalCase ya da erişimci biçimi snake_case; camelCase değil. C giriş noktaları (gps_, gst_) dışarıda.
  readability-identifier-naming.FunctionCase: CamelCase
  readability-identifier-naming.FunctionIgnoredRegexp: '^([a-z][a-z0-9_]*|(gps|gst)_[a-z0-9_]+)$'
  readability-identifier-naming.MethodCase: CamelCase
  readability-identifier-naming.MethodIgnoredRegexp: '^[a-z][a-z0-9_]*$'
  readability-identifier-naming.VariableCase: lower_case
  readability-identifier-naming.ParameterCase: lower_case
  readability-identifier-naming.ClassMemberCase: lower_case
  readability-identifier-naming.ClassMemberSuffix: _
  readability-identifier-naming.PrivateMemberSuffix: _
  readability-identifier-naming.ProtectedMemberSuffix: _
  readability-identifier-naming.PublicMemberCase: lower_case
  readability-identifier-naming.EnumConstantCase: CamelCase
  readability-identifier-naming.EnumConstantPrefix: k
  readability-identifier-naming.ScopedEnumConstantCase: CamelCase
  readability-identifier-naming.ScopedEnumConstantPrefix: k
  readability-identifier-naming.ConstexprVariableCase: CamelCase
  readability-identifier-naming.ConstexprVariablePrefix: k
  readability-identifier-naming.GlobalConstantCase: CamelCase
  readability-identifier-naming.GlobalConstantPrefix: k
  readability-identifier-naming.MemberConstantCase: CamelCase
  readability-identifier-naming.MemberConstantPrefix: k
  readability-identifier-naming.StaticConstantCase: CamelCase
  readability-identifier-naming.StaticConstantPrefix: k
  readability-identifier-naming.MacroDefinitionCase: UPPER_CASE
  readability-identifier-naming.MacroDefinitionPrefix: GPS_
  portability-restrict-system-includes.Includes: '*,-Q*,-glib*,-gio/*,-gst/*,-filesystem,-ratio,-cfenv'
```

Google'ın açtığı `bugprone-*`, `performance-*`, `misc-*`, `modernize-*`, `readability-*` grupları Google stilinin değil hata bulmanın
parçası; göçten sonra ayrıca açılır (§8 soru 3).

### 4.2 `v3/.clang-format` (S3'te yazıldı; geçerli olan dosyanın kendisi, ek olarak `RawStringFormats`, §2.7)

```yaml
BasedOnStyle: Google
DerivePointerAlignment: false
PointerAlignment: Left
IncludeBlocks: Regroup
IncludeCategories:            # ilgili başlık, C sistem, C++ standart, diğer kütüphaneler (gst, Qt), proje
  - { Regex: '^<[a-z_]+\.h>$', Priority: 1 }
  - { Regex: '^<[a-z_]+>$',    Priority: 2 }
  - { Regex: '^<',             Priority: 3 }
  - { Regex: '^"',             Priority: 4 }
```

### 4.3 CMake (S1'de yazıldı, `v3/cmake/module.cmake`)

- `CMAKE_EXPORT_COMPILE_COMMANDS ON` (S0).
- `<build>/modules.map`:
  - `module "<ad>" { header <klasörün .h'leri>  use <DEPS>  use "lib.<LIBS hedefi>" }`
  - `module "<ad>.tests" { header <tests/*.h>  use <ad>, onun kullandıkları, gps_test LIBS'i, "testing", "<DEPS>.tests" }`;
    testler kullandıkları modüllerin test yardımcılarını (ör. `engine/api/tests/fake.h`) kullanabilir.
  - `module "lib.PkgConfig.GST" { module dir0 { umbrella "/usr/include/gstreamer-1.0" } ... }`: kütüphanenin include klasörleri,
    derleyicinin kendi klasörleri (`/usr/include/x86_64-linux-gnu` gibi; C/C++ standart başlıkları) hariç.
  - `module "testing"`: `check.h`; testlerin GStreamer eklentileri de bu klasörde olduğu için GStreamer'ı kullanır.
- `gps_test(... LIBS ...)`: testin kendi kütüphanesi (eskiden ayrı `target_link_libraries` satırıydı).
- `option(GPS_LINT OFF)`: açıkken her `gps_*` hedefine `CXX_CLANG_TIDY` = `clang-tidy;--quiet;--extra-arg=--gcc-install-dir=<GCC>;
  --extra-arg=-fmodules-decluse;--extra-arg=-fmodule-name=<ad>;--extra-arg=-fmodule-map-file=<harita>`. Katman hatası derlemeyi durdurur;
  stil bulguları göçe kadar uyarıdır. `sdk/` hedefleri denetlenmez.

### 4.4 `v3/scripts/lint.sh` (S0'da yazıldı)

```sh
lint.sh              # değişen C++ dosyaları (HEAD'e göre, izlenmeyenler dahil): clang-format, clang-tidy, check_uses.py
lint.sh --all        # v3'ün bütün C++ dosyaları
lint.sh --fix        # biçim ve clang-tidy düzeltmeleri uygulanır (tek süreç: iki süreç aynı başlığı iki kez yazmasın)
lint.sh f.cpp g.h    # verilen dosyalar; başlık, klasörünün kaynakları üzerinden denetlenir
```

Her dosyayı klasörünün modülü olarak (`tests/` altındakini `<modül>.tests`) `<build>/modules.map` ile denetler; katman hataları
değişen dosyada olmasa da sayılır (ör. değişen `.cpp`'nin içerdiği başlıkta). Araçları sırayla arar: `GPS_CLANG_TIDY`/`GPS_CLANG_FORMAT` → `PATH` → VS Code eklentisinin klasörü (çalıştırma izni olmadan geldiği için
`~/.cache/gps-lint/`'e kopyalanır). GCC dizinini `g++`'dan alır. `compile_commands.json`'u `GPS_BUILD`'den (varsayılan `build-v3`) okur;
bulgular `$GPS_BUILD/lint-findings.txt`'e yazılır. Çıkış kodu 0 = bulgu yok.

### 4.5 clang-uml (`v3/.clang-uml`)

| Diyagram | Tür | Kapsam |
|---|---|---|
| `v3_modules` | `package`, `package_type: directory` | bütün v3: modüller ve gerçek kullanımları |
| `<modül>_include` | `include` | istenen modül (ör. `doc`) |
| `engine_api`, `doc_session` | `class` | sözleşme modüllerinin yüzü |

Çıktı `docs/v3/diagrams/` (PlantUML); `v3/scripts/diagrams.sh` üretir, CI `--check` ile eskimişse başarısız olur. Diyagram
değişikliği PR'da görünür. Ayrı betik: `lint.sh` denetler, `diagrams.sh` üretir (bir betik, bir iş).

## 5. Google kuralları ve v3'ün bugünkü hâli

| Kural | v3 bugün | Ne yapılır | Kim denetler |
|---|---|---|---|
| C++20 | S6 ✓ | `CMAKE_CXX_STANDARD 20` (GCC 11, Qt 6.8 yeterli) | derleyici |
| `.cc` / `.h`, küçük harf | `.cpp`, 120 dosya | `git mv` (ayrı commit) | check_uses.py |
| `#define` koruyucu `GPS_V3_<YOL>_<DOSYA>_H_` | S4 ✓ (62 başlık) | betikle | check_uses.py |
| 2 boşluk, 80 sütun | 4 boşluk, 140 sütun | `clang-format -i` (§2.4) | clang-format |
| Adlar (§4.1) | camelCase; 7 065 uyarı | `clang-tidy --fix` + çakışmada `snake_case` (§2.2) | clang-tidy |
| İstisna yok | S6 ✓ (2 `catch` kalktı) | hata dönüşüne; `-fno-exceptions` (`gps_cxx()`) | derleyici |
| `<filesystem>` yasak | S6 ✓ (`os.files` POSIX'e geçti; diğerleri `os.files`'ı kullanır) | POSIX'e; sahibi zaten `os.files` | clang-tidy |
| `using namespace` yok | S6 ✓ | ad takma adları ve `using` bildirimleri | clang-tidy |
| `long` yok, `int64_t` | S6 ✓ | `std::int64_t` | clang-tidy |
| Kullandığını doğrudan içer | S6 ✓ | `--fix` | clang-tidy |
| `override`/`final`, `explicit` | S6 ✓ (bulgu yoktu) | `--fix` | clang-tidy |
| Lisans satırı | S4 ✓ (182 dosya) | AGENTS'ın iş satırı ilk satırda kalır; `// SPDX-License-Identifier: MIT` dosyanın baştaki yorumunu kapatır | check_uses.py |
| `unsigned` yalnız bit deseni; statik ömürlü nesneler önemsiz yıkılabilir | 30 `unsigned`; diğeri bilinmiyor | elle | inceleme |

## 6. Sıra (her biri ayrı commit; her birinden sonra derleme ve tam test)

| Adım | İş | Projede değişen |
|---|---|---|
| S0 ✓ | Araçlar: Docker imajına LLVM 23 (clang-tidy, clang-format) ve clang-uml; `lint.sh`; cpptools ayarları; `CXX_CLANG_TIDY` süresi ölçülür | Dockerfile, `v3/scripts/lint.sh`, `.vscode/` |
| S1 ✓ | Kural sahipleri: `gps_module()` haritayı ve izinleri üretir; `GPS_LINT`; `check_uses.py` küçülür, kullanılmayan DEPS'i bulur ve testlenir (bu belgedeki bozuk kopya denemeleri test olur) | `v3/cmake/`, `v3/scripts/` |
| S2 ✓ | `git mv *.cpp → *.cc` (yalnız taşıma ve CMake'teki dosya adları; S2a); yorumlardaki adlar ve `check_uses.py`'de dosya adı kuralı (S2b). Kullanıcıya verilen dosyalar (`<id>.cpp`, `example_host.cpp`, `src/pipeline.cpp`) ve v2'ye atıflar adını korur | dosya adları |
| S3 ✓ | `.clang-format` Google; `clang-format -i` | yalnız biçim |
| S4 ✓ | Koruyucular, lisans satırı | betikle |
| S5 ✓ | Adlar: `--fix` + çakışma kuralı + kalanlar elle | en büyük commit |
| S6 ✓ | C++20, `int64_t`, istisnasızlık, `<filesystem>`, `using namespace`, IWYU, `explicit`/`override` | modül modül |
| S7 ✓ | `coding-style.md` v3 bölümü; AGENTS doğrulama komutlarına `lint.sh --all`; `.git-blame-ignore-revs` | belgeler |
| S8 ✓ | clang-uml diyagramları (`v3/.clang-uml`); CI işi | `docs/v3/diagrams/`, `.github/` |
| S9 ½ | 7. adımın tanımı yeni adlarla ✓; Carbon incelemesi ✓; sonra 7a (§9.2'nin cevabından sonra) | `docs/v3/step7-gui.md` |

S2–S6 bittikten sonra `lint.sh --all` sıfır uyarı verir ve `WarningsAsErrors` açılır; ondan önce uyarı sayısı her adımda düşer.

## 7. Kurulum (izin gerektirir)

| Nerede | Ne | Kaynak |
|---|---|---|
| Ana makine | Yok: VS Code eklentisinin 23.1.1'i kullanılır | — |
| Docker geliştirme imajı | `clang-tidy-23`, `clang-format-23`, `clang-tools-23`, `clang-uml` — **kuruldu (S0)**, `scripts/check_lint_tools.sh` | apt.llvm.org (`llvm-toolchain-jammy-23`), `ppa:bkryza/clang-uml` |
| CI (GitHub Actions) | aynı betik (S8) | aynı |

## 8. Açık sorular

1. **`sdk/element` ve `sdk/runtime`'ın C++ yüzü** kullanıcıların eklenti ve gömme kodunun derlendiği API; adları değişirse kullanıcının kodu
   kırılır. Öneri: bu iki yüz eski adlarıyla kalır, içleri Google'a geçer.
2. **Python** (v3'te 1 555 satır): Google Python stili şimdi değil.
3. **Google dışı denetimler** (`bugprone-*`, `performance-*`): S6'dan sonra ayrıca.
4. **İstisnalar:** `-fno-exceptions` ile istisna atan standart çağrılar (`std::stoi`, `at`) programı sonlandırır; atmayan karşılıkları
   kullanılır (`std::from_chars`), clang-tidy bulur.
5. **Editör:** cpptools mi, clangd mi? clangd'nin `MissingIncludes` ve hızlı clang-tidy desteği daha iyi, ama cpptools'la birlikte
   kurulmaz. Öneri: cpptools'la başla (ayarlar §2.5).

## 9. Kaynaklar

[Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html) ·
[google-cloud-cpp .clang-tidy](https://github.com/googleapis/google-cloud-cpp/blob/main/.clang-tidy) ·
[google-cloud-cpp .clang-format](https://github.com/googleapis/google-cloud-cpp/blob/main/.clang-format) ·
[clang-tidy](https://clang.llvm.org/extra/clang-tidy/) ·
[identifier-naming](https://clang.llvm.org/extra/clang-tidy/checks/readability/identifier-naming.html) ·
[include-cleaner](https://clang.llvm.org/extra/clang-tidy/checks/misc/include-cleaner.html) ·
[restrict-system-includes](https://clang.llvm.org/extra/clang-tidy/checks/portability/restrict-system-includes.html) ·
[ClangFormat](https://clang.llvm.org/docs/ClangFormat.html) ·
[Clang Modules: module map, use](https://clang.llvm.org/docs/Modules.html) ·
[CMake CXX_CLANG_TIDY](https://cmake.org/cmake/help/latest/prop_tgt/LANG_CLANG_TIDY.html) ·
[clangd config](https://clangd.llvm.org/config) ·
[clang-uml](https://github.com/bkryza/clang-uml) ·
[clang-uml-examples](https://github.com/bkryza/clang-uml-examples) ·
[cpp-linter-action](https://github.com/cpp-linter/cpp-linter-action) ·
[mirrors-clang-format](https://github.com/pre-commit/mirrors-clang-format) ·
[apt.llvm.org](https://apt.llvm.org/)
