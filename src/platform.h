// platform.h — raylib tarafının gördüğü temiz arayüz.
// windows.h burada YOK; sadece platform_win.c içinde include ediliyor.
#ifndef PLATFORM_H
#define PLATFORM_H

// "spotify:" gibi bir URI'yi ya da dosyayı varsayılan programla açar.
void plat_open_uri(const char *utf8);

// Oyunu başlatır. Başarılıysa 1 döner; *proc süreç handle'ı olur
// (Steam .url gibi launcher'larda NULL olabilir).
int  plat_launch(const char *utf8path, void **proc);
int  plat_proc_alive(void *proc);   // 1: hâlâ çalışıyor
void plat_proc_close(void *proc);

// Klavyedeki medya Oynat/Duraklat tuşunu simüle eder.
void plat_media_play_pause(void);
// Medya tuşu: 0 oynat/duraklat, 1 sonraki parça, 2 önceki parça.
void plat_media_key(int which);

// Bizim penceremiz dışında tam ekran bir uygulama (oyun) ön planda mı?
int  plat_other_fullscreen(void *ourHwnd);

// 1: arka plan modu (düşük öncelik + EcoQoS), 0: normale dön.
void plat_power_save(int on);

// Dosyanın (.exe/.lnk/.url) ikonunu RGBA piksel olarak döndürür. free() ile serbest bırak.
// .url (Steam) için IconFile, .lnk için kısayolun ikon konumu / hedef exe kullanılır.
unsigned char *plat_icon_rgba(const char *utf8path, int *w, int *h);

// Spotify durumu, pencere başlığından okunur:
//   -1: Spotify kapalı, 0: duraklatılmış, 1: çalıyor (title = "Sanatçı - Şarkı", UTF-8).
int  plat_spotify_state(char *title, int cap);

// Steam'in şu an çalıştırdığı oyunun AppID'si; oyun yoksa 0, Steam kurulu değilse -1.
int  plat_steam_running_app(void);
// .url dosyası steam://rungameid/<id> ise <id>, değilse 0.
int  plat_steam_appid_of(const char *utf8path);

// Kullanıcı veri klasörü: %APPDATA%\DeskPet\ (sonunda ayraçla, UTF-8). Yoksa oluşturur.
void plat_data_dir(char *out, int cap);

// Windows açılışında başlatma (Başlangıç klasöründe DeskPet.lnk).
int  plat_autostart_get(void);
int  plat_autostart_set(int on);     // başarılıysa 1

// ---- net_win.c ----
// HTTP(S) isteği. headers: "Ad: değer" satırları, \r\n ile ayrılmış (NULL olabilir).
// Gövdeyi NUL ile sonlandırılmış olarak döndürür (free ile bırak); bağlantı hatasında NULL, status 0.
unsigned char *plat_http(const char *method, const char *url, const char *headers,
                         const void *body, int bodyLen, int *outLen, int *status);
// Arka planda fn(arg) çalıştırır (COM hazır). Başarılıysa 1.
int   plat_thread(void (*fn)(void *), void *arg);
void *plat_mutex_new(void);
void  plat_lock(void *m);
void  plat_unlock(void *m);
void  plat_sleep_ms(int ms);
void  plat_random(void *buf, int n);
void  plat_sha256(const void *data, int len, unsigned char out[32]);
// DPAPI ile şifrele (unprotect=0) / çöz (1). free ile bırak.
unsigned char *plat_protect(const void *in, int n, int *outN, int unprotect);
// JPEG/PNG/... baytlarını RGBA'ya çözer (WIC). free ile bırak.
unsigned char *plat_decode_image(const void *data, int len, int *w, int *h);
// 127.0.0.1:port'ta "GET prefix..." isteğini bekler (OAuth dönüşü). İstek satırı req'e yazılır.
int plat_loopback_once(int port, const char *prefix, int timeoutSec, volatile int *cancel,
                       char *req, int cap, const char *html);

#endif
