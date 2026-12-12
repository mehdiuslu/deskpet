# DeskPet v0.5 — 3D

2. ekranda duran 3D bir oyun odası: içinde animasyonlu bir robot, kulaklık standı, oyun masası, duvar dolabı, renk paleti, disko topu, bitki, zıplayan top ve envanter çubuğu var. C + raylib 5.5 ile yazıldı.

## Kontroller

| Hareket | Sonuç |
|---|---|
| Kulaklığı standdan robotun kafasına sürükle | Kamera PC'ye yaklaşır, monitörde **müzik uygulaması** açılır, robot "evet" der |
| Monitördeki müzik uygulaması | Servis seç (Spotify, YT Music, Apple Music, SoundCloud, Deezer), yaz + Enter: sonuçlar kapaklarıyla monitörde listelenir. **Sonuca tıkla: şarkı çalar.** Tekerlekle kaydır. Önceki / oynat-duraklat / sonraki, "Uygulamayı aç" |
| Monitörde "Spotify'ı bağla" | Bir kerelik kurulum; sonra şarkılar Spotify uygulamasında doğrudan çalar, kapak ve ilerleme çubuğu görünür |
| `Esc` | Sonuçları kapatır; bir daha basınca odaya döner |
| Sağ tık ya da monitörün dışına tıkla | Odaya geri dön |
| Kulaklık takılıyken monitöre tıkla | Müzik uygulamasını yeniden aç |
| Takılı kulaklığa tıkla | Müzik başlar/durur. Robot Spotify'ın **gerçek** durumuna göre dans eder |
| Kulaklığı kafadan çekip uzağa bırak | Çalıyorsa müzik durur, robot "hayır" der |
| Duvardaki ressam paletine tıkla | Renk paleti: **duvar**, **robot**, **neon ışık** ve **lamba** rengi. Hazır renkler, sürüklenebilir renk şeridi, "Varsayılan" |
| Soldaki duvar dolabına tıkla | Kapakları açılır, raflarda ikonlar görünür, **uygulama dolabı** paneli çıkar: tıkla aç, sağ tık kaldır |
| Lambadere tıkla | Lamba açılır / kapanır (rengi paletten) |
| Raftaki küreye tıkla | **Disko modu**: dönen disko topu, duvarda gezen renkli ışıklar, robot dans eder |
| Masadaki bitkiye tıkla | Sulanır; sulandıkça büyür, 5. ve 10. sulamada çiçek açar |
| Bilgisayar kasasına tıkla | Kasa ve klavye ışığı: Gökkuşağı → Neon → Kapalı |
| Yerdeki topu sürükleyip bırak / tıkla | Fırlatılır / zıplar; zeminden, masadan, duvardan seker, robota çarparsa robot "hayır" der. Robot topu gözüyle izler |
| Dosyayı dolabın üstüne bırak (ya da dolap açıkken) | Uygulama dolaba eklenir (en fazla 12) |
| Dosyayı başka bir yere bırak (`.exe` / `.lnk` / Steam `.url`) | Oyun gerçek ikonuyla envantere eklenir, robot başparmak kaldırır |
| Envanterdeki oyunu monitöre sürükle ya da `1`…`0` tuşu | Oyun açılır, robot zıplar, oturur, uyur |
| Oyun modunda DeskPet'e tıkla ya da bir tuşa bas | Robot elle uyandırılır |
| Robota tıkla | El sallar |
| Fareyi robotun kafasında sağa-sola gezdir | Robot sevilir, kalpler çıkar |
| Envanterde sağ tık | Oyunu kaldırır |
| Sağ üstteki dişli | Ayarlar: tema, kalite, monitör, Windows ile başlat |

Arama kutusunda `Ctrl+V` yapıştırır, `Ctrl+Backspace` hepsini siler. Arama kutusu açıkken `1`…`0` tuşları oyun başlatmaz.

### Müzik servisleri

| Servis | Arama | Kontroller |
|---|---|---|
| Spotify (bağlı) | Spotify Web API | Şarkı Spotify uygulamasında **doğrudan çalar** (Premium gerekir). Kontroller API'den; kapak, ilerleme çubuğu |
| Spotify (bağlı değil) | Deezer kataloğu | Spotify uygulamasında aranır (doğrudan çalmaz) |
| YT Music | Deezer kataloğu | Şarkının videosu bulunur, `music.youtube.com/watch?v=…` açılır ve **hemen çalar** |
| Deezer | Deezer API | Şarkının sayfası autoplay ile açılır |
| SoundCloud | Deezer kataloğu | Şarkının SoundCloud sayfası bulunup açılır |
| Apple Music | iTunes Search API | Şarkının Apple Music sayfası açılır |

Arama sonuçları için API anahtarı gerekmez. Diğer servislerde kontroller medya tuşlarıyla çalışır; seçtiğin şarkı ve kapağı monitörde "Çalıyor" olarak görünür.

### Spotify'ı bağlama (bir kerelik)

Spotify, başka bir uygulamanın şarkı çalmasına yalnızca kendi Web API'si üzerinden izin veriyor. Bunun için kendi "uygulama kimliğin" gerekir:

1. Monitörde Spotify sekmesindeyken **Spotify'ı bağla**'ya tıkla.
2. **Paneli aç** → developer.spotify.com'da **Create app**.
3. Redirect URI olarak `http://127.0.0.1:43821/callback` ekle (**Kopyala** düğmesi var), **Web API**'yi işaretle, kaydet.
4. Uygulamanın Settings sayfasındaki **Client ID**'yi kopyala, monitördeki kutuya `Ctrl+V` ile yapıştır, **Bağlan**.
5. Tarayıcıda açılan Spotify sayfasında izin ver.

Gizli anahtar (client secret) gerekmez; PKCE kullanılır. Yenileme anahtarı `%APPDATA%\DeskPet\spotify.dat` içinde Windows DPAPI ile şifreli saklanır. Bağlantıyı kesmek için monitördeki "Spotify bağlı" düğmesine iki kez tıkla.

Seçilen servis `ayarlar.ini` içinde saklanır.

## Robotun kendi davranışları

- **Şimdi çalıyor:** Spotify bir şey çalarken monitörde şarkı adı, sanatçı ve bir ekolayzer görünür. Kulaklık takılı olmasa da gösterilir.
- **Uyuklama:** 3 dakika hiçbir etkinlik olmazsa robot oturup uyuklar (gece 00:00–06:00 arası 1 dakika). Fare oynayınca kalkar.
- **Etrafı süzme:** fare başka ekrandayken robot monitöre, pencereye, palete, dolaba ya da sana bakar. Sen müzik seçerken o da monitöre bakar.
- **Ara sıra hareket:** boştayken 1–2,5 dakikada bir el sallar, başparmak kaldırır ya da başını sallar.
- **Selam:** açılışta günün saatine göre selam verir; gece 01:00–05:00 arası bir kez dinlenmeni hatırlatır.

## Çalıştırma

`DeskPet.exe`'nin yanında `glfw3.dll` ve `resources/robot.glb` bulunmalı.

- `DeskPet.exe` → ayarlardaki monitöre (varsayılan: 2. monitör varsa orası) tam ekran yerleşir
- `DeskPet.exe --monitor 0` → ayarı geçersiz kılıp istediğin monitörü seçer
- `DeskPet.exe --windowed` → normal pencere (geliştirirken)

## Ayarlar ve veriler

Her şey `%APPDATA%\DeskPet\` altında durur:

- `ayarlar.ini`
  - `monitor`
  - `kalite`: `yuksek` / `orta` / `dusuk`
  - `tema`: `gece` / `gunbatimi` / `okyanus`
  - `muzik`: `spotify` / `ytmusic` / `apple` / `soundcloud` / `deezer`
  - `duvar`, `robot`, `neon`, `lamba`: `#RRGGBB` ya da `tema` / `orijinal` / `varsayilan`
  - `lamba_acik`: `1` / `0`
  - `kasa`: `gokkusagi` / `neon` / `kapali`
  - `bitki`: sulama sayısı
  - `spotify_id`: Spotify uygulamanın Client ID'si (gizli değildir)

  Uygulamanın içinden (dişli, palet, monitör) değiştirilir; elle de düzenlenebilir. Tema değiştirmek paletteki duvar ve neon seçimini sıfırlar; robot rengi kalır.
- `games.txt` → envanterdeki oyunlar. Eski sürümde exe'nin yanında olan liste ilk açılışta buraya taşınır.
- `apps.txt` → dolaptaki uygulamalar.
- `spotify.dat` → Spotify bağlantı anahtarı (DPAPI ile şifreli).

"Windows ile başlat" seçeneği Başlangıç klasörüne (`shell:startup`) bir `DeskPet.lnk` koyar ya da onu siler.

## Derleme

`build.bat` çalıştır. İki kurulumdan birini kendisi bulur:

1. **MSYS2 UCRT64** (önerilen): `pacman -S mingw-w64-ucrt-x86_64-raylib`. raylib exe'ye gömülür. Paket GLFW'yi DLL olarak beklediği için `glfw3.dll` exe'nin yanına kopyalanır; bu DLL yalnızca Windows'un kendi DLL'lerine bağlıdır.
2. **raylib resmi kurulumu** (`C:\raylib`, w64devkit ile).

Otomatik ekran görüntüsü alan bir test derlemesi için `-DPREVIEW` ve `-DPREVIEW_HOOK=...` kullanılabilir (`main.c` döngüsünün sonundaki kanca). Daha uzun senaryolar için `PREVIEW_HOOK`'u kendi fonksiyonuna yönlendiren bir dosyada `#include "main.c"` yapılabilir.

## Motor

- **Işık:** `shaders.h` içinde tek bir GLSL 330 shader var.
  - Ana ışık gölgeli. Gölge haritası ve yumuşatma kaliteye göre değişir: Yüksek 2048² + 5×5 PCF, Orta 1024² + 3×3, Düşük 1024² + tek örnek.
  - Yanında yarım küre ortam ışığı, 3 renkli nokta ışık (monitör, neon, lambader), kenar (rim) ışığı ve kendi ışığını yayan yüzeyler var.
  - Son olarak ACES ton eşleme uygulanıyor.
- **Gölge geçişi:** ayrı bir derinlik shader'ı kullanır; ışık hesabı yapılmaz.
- **Bloom:** sahte bloom kullanılıyor. Parlak yüzeylerin ekrandaki konumuna eklemeli (additive) yumuşak hale çiziliyor, yani ekstra render geçişi yok.
- **Ağ:** tüm istekler (WinHTTP) arka plan iş parçacıklarında yapılır, sonuçlar ana döngüye olay olarak gelir; arama sırasında animasyon takılmaz. Kapak görselleri WIC ile çözülür. JSON için küçük bir ayrıştırıcı var (`json.h`).
- **Monitör ekranı:** 1280×720'lik bir render texture. Arayüz 640×360 mantıksal koordinatlarda çizilir. Kamera yaklaşınca farenin ışını ekran düzlemiyle kesiştirilip bu koordinatlara çevrilir, böylece monitördeki düğmeler gerçekten tıklanır.
- **Animasyon:** robotun 14 animasyonu var.
  - Kareler arası yumuşatma yapılıyor: iki komşu kare kesirli zamanla slerp edilir, yani FPS animasyonun 60 karesine bağlı değil.
  - Animasyon geçişleri 0,25 sn'lik slerp karışımıyla yapılıyor (raylib bunu kendisi yapmıyor, `UpdateRobot` içinde).
  - Kafa kemiği fareyi ya da seçtiği bir noktayı takip ediyor.
  - Kulaklık kafa kemiğine soket olarak bağlı.
  - Poz dizileri modelin kemik sayısına göre ayrılır; farklı bir model de güvenle yüklenebilir.
- **Robot rengi:** modelin en canlı renkli malzemesi (gövde) palet rengiyle boyanır; gri parçalar ve gözler değişmez.
- **Normal düzeltmesi:** raylib 5.5'in CPU skinning'i normalleri kemik matrisinin ötelemesiyle birlikte dönüştürüyor. Bu yüzden robot oturunca ya da el sallayınca normaller bozuluyor, kenar ışığı tam güçte vuruyor ve robot soluk pembe görünüyordu (v0.2'deki "cam gibi kollar" da buydu). `FixSkinnedNormals` her karede normalleri yalnızca kemiklerin dönme kısmıyla yeniden hesaplıyor.
- **Fizik:** kulaklık bırakılınca sönümlü yay ($\ddot{x} = -k(x-h) - c\dot{x}$) ile yerine dönüyor.
- **Dokular:** parke, duvar, gece şehri manzarası ve poster kodla üretiliyor. Harici doku dosyası yok. Duvar gri üretilip temanın ya da paletin rengiyle boyanıyor.
- **Yazı tipi:** Segoe UI. ASCII, Latin-1 ve Latin Genişletilmiş-A karakterleri yüklenir, yani Türkçe ve çoğu Avrupa dilindeki şarkı adları ve aramalar düzgün görünür. Diğer alfabeler `?` olur.

## Platform (Windows)

- **Spotify durumu:** Spotify ana penceresinin başlığından okunur: çalarken "Sanatçı - Şarkı", duraklatılmışken "Spotify Premium/Free" olur. Tepside gizliyken de çalışır, ek izin ya da API anahtarı gerekmez.
- **Medya kontrolleri:** oynat/duraklat, sonraki ve önceki parça Windows medya tuşlarıyla gönderilir. Bu yüzden medya tuşlarını dinleyen her oynatıcıda çalışır.
- **Steam oyunları:** `.url` içindeki `steam://rungameid/<id>` okunur. Oyun açıkken robot, Steam'in `HKCU\Software\Valve\Steam\RunningAppID` kaydına bakarak uykuda kalır. Oyun pencere modunda olsa bile erken uyanmaz. Steam'in oyunu başlatması 90 sn'ye kadar beklenir.
- **İkonlar:**
  - `.exe` → 64×64 ikon
  - `.url` → `IconFile` satırı
  - `.lnk` → kısayolun ikon konumu ya da hedef exe
  - Hiçbiri olmazsa kabuğun 32×32 ikonu kullanılır.
- **DPI:** GLFW 3.4 süreci monitör başına DPI uyumlu yapıyor; pencere fiziksel piksellerle yerleşir ve arayüz ekran yüksekliğine göre ölçeklenir.

## Performans

| Durum | Hedef FPS |
|---|---|
| Bir şey hareket ederken (sürükleme, top, kamera, kapaklar, animasyon geçişi) | 60 |
| Normal | 50 |
| Fare başka ekrandayken | 30 |
| Uyuklarken | 20 |

- Ölçüm (1600×900, Yüksek kalite): boşta ortalama 52 FPS, dans ederken 51 FPS.
- Pencere simge durumundayken hiç çizilmez.
- **Oyun modu:**
  - Render durur; 2 sn'de bir tek kare çizilir.
  - Döngü `WaitTime(0.25)` ile bekler.
  - Süreç arka plan moduna ve EcoQoS'a geçer.
- Oyun kapanınca robot ayağa kalkar ve el sallar.

## Sıradaki işler

- [x] Gerçek çalma durumu ve şarkı adı (Spotify pencere başlığından)
- [x] Monitörde müzik uygulaması, alternatif servisler, arama
- [x] Renk paleti (duvar, robot, neon)
- [x] Uygulama dolabı (duvar dolabı)
- [x] Sonuca tıklayınca şarkının doğrudan çalması (YT Music, Spotify bağlantısı)
- [x] Etkileşimli nesneler: lamba, disko topu, bitki, kasa ışığı, top
- [ ] Spotify dışındaki oynatıcıların o an çalan şarkısını okumak (GSMTC, C++/WinRT gerektirir)
- [ ] Kendi karakterini koyma (Blender → glTF, aynı animasyon isimleriyle)
- [x] Ayarlar dosyası (monitör, renk teması, kalite)
- [x] Windows açılışında başlatma (`shell:startup` klasörüne kısayol)
- [x] Oturan ya da el sallayan robotun soluk pembe görünmesi (bozuk skinning normalleri) ve kulaklık bandının ters üçgen sırası

Robot modeli: Quaternius, CC0 (`resources/LICENSE_robot.txt`).
