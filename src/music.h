// music.h — müzik servisleri: arama, şarkıyı doğrudan çalma, Spotify hesabı bağlama.
// Tüm ağ işleri arka plan iş parçacıklarında yapılır; sonuçlar olay (MEvent) olarak gelir.
// raylib / OpenGL'e dokunmaz: kapak görselleri RGBA olarak verilir, dokuya ana iş parçacığı çevirir.
#ifndef MUSIC_H
#define MUSIC_H

enum { SV_SPOTIFY, SV_YTMUSIC, SV_APPLE, SV_SOUNDCLOUD, SV_DEEZER };
#define MUSIC_MAX 8
#define SPOTIFY_PORT 43821
#define SPOTIFY_REDIRECT "http://127.0.0.1:43821/callback"

typedef struct { char title[160], artist[160], id[200], link[400], art[400]; int durationMs; } MTrack;

typedef enum { MEV_RESULTS, MEV_ART, MEV_PLAYED, MEV_ERROR, MEV_AUTH, MEV_NOW } MEvType;
typedef struct MEvent {
    MEvType type;
    int gen, index, ok;
    MTrack tracks[MUSIC_MAX]; int count;      // RESULTS
    unsigned char *rgba; int w, h;            // ART, NOW (kapak, NULL olabilir)
    char msg[240];                            // PLAYED, ERROR, AUTH
    MTrack now; int playing, progressMs;      // NOW (Spotify'da şu an çalan)
    struct MEvent *next;
} MEvent;

void music_init(const char *dataDir);
void music_set_client_id(const char *id);
int  music_spotify_connected(void);
int  music_auth_busy(void);
void music_spotify_connect(void);                 // tarayıcıda izin sayfasını açar, dönüşü bekler
void music_spotify_cancel(void);
void music_spotify_disconnect(void);
void music_spotify_poll_now(void);                // MEV_NOW üretir (zaten sorgu varsa bir şey yapmaz)
void music_spotify_cmd(int which, int playing);   // 0 oynat/duraklat, 1 sonraki, 2 önceki

void music_search(int service, const char *query, int gen);   // MEV_RESULTS + kapaklar için MEV_ART
void music_play(int service, const MTrack *t);                 // MEV_PLAYED

MEvent *music_next_event(void);                   // ana döngüde boşalana kadar çağır
void music_free_event(MEvent *e);

#endif
