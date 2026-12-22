# Bir GStreamer elemanının içi: mikroskopla bakış

Bu sayfa hiç eleman yazmamış biri için. Bir elemanı açıp içine bakıyoruz: içinden hangi parçalar çıkıyor, hangisi
her elemanda aynı (desen, donuk), hangisi sizin işiniz (boşluk). Örnek baştan sona komut satırıyla yapılıyor;
pencere de ileride aynı modülleri kullanacak.

## 1. Eleman nedir?

Bir pipeline elemanlardan oluşur: `videotestsrc ! videoconvert ! autovideosink`. Her elemanın üç şeyi vardır:

- **Pad'ler**: girişleri (sink) ve çıkışları (src). Elemanlar pad'leri üzerinden birbirine bağlanır.
- **Caps**: bir pad'in kabul ettiği veri türü, örneğin `video/x-raw,format=RGBA`. İki pad ancak caps'leri
  uyuşursa bağlanır.
- **Buffer'lar**: akan veri. Bir video karesi, bir parça ses, bir paket. Bir eleman buffer'ı alır, bir şey yapar,
  (varsa) bir sonrakine iter.

Buffer'ların yanında **olaylar** da akar: akış başladı (STREAM_START), caps belli oldu (CAPS), zaman aralığı
(SEGMENT), akış bitti (EOS). Bir eleman bunları doğru iletmezse pipeline takılır ya da bozulur.

## 2. Saf C ile bir eleman ne ister?

GStreamer C ile ve GObject ile yazılmıştır. Saf C ile en basit süzgeç bile şunları ister:

1. Bir **GObject tipi**: `G_DEFINE_TYPE`, bir sınıf yapısı ve bir örnek yapısı.
2. **class_init**: elemanın adı, sınıfı, açıklaması, yazarı (`gst_element_class_set_static_metadata`); pad
   şablonları (`GstStaticPadTemplate`); özellikler (`g_object_class_install_property`, `set_property` ve
   `get_property` fonksiyonları).
3. **init**: pad'leri yaratmak, chain ve event fonksiyonlarını bağlamak.
4. **Olay işleme**: caps'i okumak, STREAM_START, SEGMENT ve EOS'u doğru yere iletmek.
5. **Chain fonksiyonu**: her buffer geldiğinde çalışan asıl iş.
6. **plugin_init** ve `GST_PLUGIN_DEFINE`: GStreamer'ın eklentiyi bulması.

Bunların beşi her elemanda neredeyse aynıdır. Değişen tek şey 5. maddedir: buffer'a ne yapıldığı. Bu **desendir**.

## 3. Desen: on dört parça

GstPipeStudio'nun SDK'sı (`gps_elem`) GObject'in ve olayların ağır kısmını üstlenir. Kalan dosya her türde aynı
on dört parçaya bölünür. Her parça kendi satırında işaretlidir:

```
// gps:frozen pads        ← donuk: stüdyo yazar, siz değiştiremezsiniz
...
// gps:end pads
// gps:hole work          ← boşluk: sizin
...
// gps:end work
```

| Parça | Tür | Ne yapar | Saf C'deki karşılığı |
|---|---|---|---|
| `head` | donuk | SDK'nın başlık dosyaları | `#include <gst/gst.h>` … |
| `includes` | **boşluk** | sizin `#include` satırlarınız (`<algorithm>`, OpenCV, …) | — |
| `class` | donuk | elemanın hangi türden türediği, nasıl yaratıldığı | `G_DEFINE_TYPE`, `init` |
| `identity` | donuk | ad, sınıf, açıklama, sürüm, lisans, yazar | `set_static_metadata` |
| `pads` | donuk | pad'ler ve caps'leri | `GstStaticPadTemplate` |
| `properties` | donuk | özellikler: tür, aralık, varsayılan | `install_property`, `set/get_property` |
| `setup` | donuk | canlı mı, saat eşlemesi, hangi giriş önde | `init` içindeki ayarlar |
| `machinery` | donuk | caps anlaşması, olaylar, iş parçacıkları | event fonksiyonu |
| `work.begin` | donuk | işin ilk satırı: GStreamer'ın size verdiği | chain fonksiyonunun imzası |
| `work` | **boşluk** | **asıl iş: her buffer'a ne olacağı** | chain fonksiyonunun gövdesi |
| `work.end` | donuk | işin sonu | `}` |
| `helpers` | **boşluk** | sizin alanlarınız ve fonksiyonlarınız | örnek yapısındaki alanlar |
| `values` | donuk | özelliklerin o anki değerleri, adlarıyla | örnek yapısındaki alanlar |
| `register` | donuk | GStreamer'ın elemanı bulması | `plugin_init`, `GST_PLUGIN_DEFINE` |

Donuk parçalar `plugin.json`'dan, yani elemanın tanımından yazılır. Bir pad ya da özellik eklemek için tanımı
değiştirirsiniz, dosyayı değil; stüdyo donuk parçaları yeniden yazar, boşluklara dokunmaz. Donuk bir parçayı elle
değiştirirseniz dosya kabul edilmez; `gps-element check` hangisi olduğunu söyler, `gps-element restore` geri koyar.
`// gps:` satırlarından biri silinmiş ya da bozulmuşsa da `restore` dosyayı onarır: boşluklara yazdıklarınız kalır, dosyanın
bozuk hâli yanında `<id>.cpp.broken` olarak durur.

## 4. Altı tür

Pad'lere bakarak en basit tür seçilir. Tür, `work.begin`'i ve `machinery`'yi belirler:

| Tür | Pad'ler | `work`'te ne yazarsınız |
|---|---|---|
| Video filter | bir video giriş, bir çıkış | karenin piksellerini yerinde değiştirirsiniz. En kolayı |
| Audio filter | bir ses giriş, bir çıkış | ses örneklerini yerinde değiştirirsiniz |
| Transform | bir giriş, bir çıkış, her caps | gelen buffer'dan gidecek olanı yaparsınız |
| Source | giriş yok, bir çıkış | buffer üretirsiniz (kamera, dosya, desen) |
| Sink | bir giriş, çıkış yok | buffer'ı dışarı alırsınız (göster, yaz, gönder) |
| General | her türlü pad | kuyruklar, posta kutuları, istekle açılan pad'ler. En özgür, en çok bilgi isteyen |

## 5. Baştan sona bir örnek: `brighten`

Görüntüyü aydınlatan bir video süzgeci. Önce tanım, `brighten.json`:

```json
{"schema": 1, "id": "brighten", "longName": "Brighten", "klass": "Filter/Effect/Video",
 "description": "Makes video brighter", "author": "Me", "version": "0.1.0", "license": "LGPL",
 "ports": [{"name": "sink", "direction": "Sink", "capsPreset": "VideoRaw", "capsDetail": "RGBA"},
           {"name": "src",  "direction": "Src",  "capsPreset": "VideoRaw", "capsDetail": "RGBA"}],
 "properties": [{"name": "amount", "type": "Int", "default": "20", "min": "0", "max": "255",
                 "mutability": "Playing"}]}
```

Elemanı yaratın ve parçalarına bakın:

```bash
gps-element new brighten.json
```

```bash
gps-element parts brighten
```

`parts` her parçanın adını, donuk mu boşluk mu olduğunu, ne işe yaradığını ve metnini JSON olarak verir. `work`
boşluğu başta yalnız şunu içerir: kareye dokunmadan geçirmek.

```cpp
        (void)frame;  // Change the frame's pixels here.
        return GST_FLOW_OK;
```

Asıl işi bir dosyaya yazın, `work.txt`. Her satırdaki her pikselin kırmızı, yeşil ve mavisine `amount` eklenir;
dördüncü bayt (saydamlık) olduğu gibi kalır. `prop_amount_`, `amount` özelliğinin o anki değeridir (`values`
parçası onu yazar):

```cpp
        for (int y = 0; y < frame.height(); ++y) {
            uint8_t* row = frame.row(0, y);
            for (int x = 0; x < frame.width() * 4; ++x) {
                if (x % 4 != 3) row[x] = static_cast<uint8_t>(std::min(255, row[x] + prop_amount_));
            }
        }
        return GST_FLOW_OK;
```

`std::min` için `<algorithm>` gerekir; onu da `includes` boşluğuna koyun (`inc.txt`):

```bash
gps-element set-hole brighten work work.txt
```

```bash
gps-element set-hole brighten includes inc.txt
```

Derleyin ve deneyin:

```bash
gps-element build brighten && gps-element install brighten
```

```bash
gst-launch-1.0 videotestsrc ! video/x-raw,format=RGBA ! brighten amount=80 ! videoconvert ! autovideosink
```

Donuk bir parçaya yazmayı denerseniz (`gps-element set-hole brighten head …`) ret alırsınız: "the part head is
frozen: the studio writes it from the definition". Tanımı değiştirip (`gps-element update brighten
brighten.json`) bir özellik daha eklerseniz `pads`, `properties` ve `values` yeniden yazılır; `work`'e yazdığınız
kod aynen kalır.

## 6. Neden donuk?

Donuk parçalar, bir elemanın GStreamer'la doğru konuşması için gereken her şeydir: olayları iletmek, caps'i
anlaşmak, GStreamer'a kendini tanıtmak. Bunları elle değiştirmek, kodu derlense bile pipeline'ı sessizce bozabilir
(örneğin STREAM_START yutulursa akışın kimliği kaybolur). Donuk tutmak, sizi yalnız işin kendisiyle baş başa
bırakır; işin geri kalanını stüdyo doğru yazar.

## 7. Aynı iş, C++ yazmadan: stüdyonun dili

`work` boşluğu Python'a benzeyen küçük bir dille de yazılabilir. Aynı `brighten`, `brighten.gps`:

```text
on frame(f):
    for p in f.pixels():
        p.r = clamp(p.r + amount, 0, 255)
        p.g = clamp(p.g + amount, 0, 255)
        p.b = clamp(p.b + amount, 0, 255)
```

- `on frame(f):` bir video süzgecinin kancasıdır: her kare geldiğinde çalışır, kareye `f` adı verilir.
- `for p in f.pixels():` karenin her pikselini sırayla `p` yapar; `p.r`, `p.g`, `p.b` renkleri, `p.x` ve
  `p.y` yeri. Bir renge verilen değer kendiliğinden 0–255 arasında tutulur.
- `amount` özelliğin adıdır; okunur, değiştirilemez (dışarıdan, `gst-launch` ya da pencere verir).

Her türün kendi kancası var:

| Tür | Kanca | Ne verilir |
|---|---|---|
| Video süzgeci | `on frame(f):` | `f.width`, `f.height`, `f.format`; `for p in f.pixels():` |
| Ses süzgeci | `on samples(a):` | `a.channels`, `a.rate`, `a.count`; `for s in a.samples():` ile `s.value` (−1…1), `s.channel`, `s.index` |
| Dönüştürücü | `on buffer(b):` | `b.size`, `b.pts`, `b.duration`; `drop` buffer'ı atar |
| Hedef (sink) | `on buffer(b):` | aynı; buffer burada biter |
| Kaynak (source) | `on buffer(b):` | sıfırlarla dolu yeni bir buffer; `b.index` öncekilerin sayısı; `stop` akışı bitirir |

Örneğin ses kanallarından birini kısan bir süzgeç:

```text
on samples(a):
    for s in a.samples():
        if s.channel == 0:
            s.value = s.value * percent / 100
```

Ses yalnız S16LE ve F32LE (iç içe, interleaved) biçimlerde okunur; başka biçimdeki buffer'lar değişmeden geçer,
stüdyo bunu uyarıyla söyler. Birden çok pad'li genel elemanlar şimdilik C++ ile yazılır.

```bash
gps-element set-script brighten brighten.gps
```

Stüdyo betiği denetler ve `work` boşluğuna yazar: betik `//|` satırları olarak boşlukta kalır, altına ondan
üretilen C++ gelir; `clamp` için gereken `#include <algorithm>` `includes` boşluğuna eklenir. Dosyayı açınca
ikisini yan yana görürsünüz: her betik satırının C++'ta ne olduğunu. Betikte bir hata varsa hiçbir şey
yazılmaz ve neden söylenir, örneğin `amout` yazdıysanız: "there is no name `amout` (amount)".

```bash
gps-element script brighten
```

Betiği ve sorunlarını JSON olarak verir.

```bash
gps-element analyze brighten
```

Derleyici dosyayı derlemeden (`-fsyntax-only`) denetler. Her hata hangi parçada olduğunu ve, betikle yazılmış
bir boşluktaysa, betiğin hangi satırından geldiğini söyler (`part`, `scriptLine`). Betiğe `cpp:` bloğuyla C++
yazdıysanız oradaki yanlışlar da böyle betiğin satırında görünür. `gps-element build`'ün hataları da aynı
biçimde yerleştirilir.

## 8. Aynı betik, bloklarla

```bash
gps-element blocks brighten
```

Betiği Scratch gibi bloklar olarak verir (JSON): kanca bir "şapka" bloğudur ("when a frame comes"), her satır
bir bloktur, değerler blokların içindeki yuvalardır. Her bloğun ailesi (Frame, Control, Math, Properties …)
ve biçimi (hat, c, stack, cap, reporter, boolean) yazılıdır. Yanında `palette` var: bu tür elemanın
kullanabileceği bütün bloklar, her birinin ne yaptığı ve betikte nasıl yazıldığı.

```bash
gps-element set-blocks brighten bloklar.json
```

Blokları geri yazar. Bloklar yalnızca betiğin başka bir görünüşüdür: değiştirilen bir blok betiği, betik de
`work` boşluğundaki C++'ı değiştirir. Betikteki `#` notları da kaybolmaz: blokta not olur, C++'ta `// …`
satırı olur.
