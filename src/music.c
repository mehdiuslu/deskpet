// music.c — müzik servisleri (bkz. music.h).
//
//  Arama:  Spotify bağlıysa Spotify Web API; Apple Music için iTunes Search API;
//          diğerleri için Deezer'ın açık API'si (anahtar gerekmez, kapak görselleri dahil).
//  Çalma:  Spotify (bağlı)  -> Web API ile doğrudan çalar (Premium gerekir)
//          YT Music         -> şarkının videosu bulunur, music.youtube.com/watch?v=... açılır (hemen çalar)
//          Deezer           -> şarkının sayfası autoplay ile açılır
//          SoundCloud       -> şarkının sayfası bulunur ve açılır
//          Apple Music      -> şarkının sayfası açılır
//          Spotify (bağlı değil) -> uygulamada aranır
//  Spotify bağlama: OAuth 2.0 + PKCE. Gizli anahtar yok; yalnızca kullanıcının kendi Client ID'si.
//          Yenileme anahtarı %APPDATA%\DeskPet\spotify.dat içinde DPAPI ile şifreli saklanır.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "platform.h"
#include "json.h"
#include "music.h"

static void *qLock, *tokLock;
static MEvent *qHead, *qTail;
static char tokPath[1100];
static char clientId[100];
static char refreshTok[800], accessTok[800];
static double accessExp;
static volatile int connected, authBusy, authCancel, nowBusy, latestGen;
static char lastNowArt[400];

// ---------------------------------------------------------------- yardımcılar
static void post(MEvent *e) {
    plat_lock(qLock);
    if (qTail) qTail->next = e; else qHead = e;
    qTail = e;
    plat_unlock(qLock);
}
MEvent *music_next_event(void) {
    plat_lock(qLock);
    MEvent *e = qHead;
    if (e) { qHead = e->next; if (!qHead) qTail = NULL; e->next = NULL; }
    plat_unlock(qLock);
    return e;
}
void music_free_event(MEvent *e) { if (e) { free(e->rgba); free(e); } }
static MEvent *ev(MEvType t) { MEvent *e = calloc(1, sizeof *e); e->type = t; return e; }
static void cpy(char *d, int cap, const char *s) { snprintf(d, cap, "%s", s ? s : ""); }

static void urlenc(const char *s, char *out, int cap) {
    static const char *hex = "0123456789ABCDEF";
    int k = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && k < cap - 4; p++) {
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '~')
            out[k++] = (char)*p;
        else { out[k++] = '%'; out[k++] = hex[*p >> 4]; out[k++] = hex[*p & 15]; }
    }
    out[k] = 0;
}
static void urldec(const char *s, int len, char *out, int cap) {
    int k = 0;
    for (int i = 0; i < len && k < cap - 1; i++) {
        if (s[i] == '%' && i + 2 < len) {
            unsigned v; char h[3] = { s[i + 1], s[i + 2], 0 };
            if (sscanf(h, "%2x", &v) == 1) { out[k++] = (char)v; i += 2; continue; }
        }
        out[k++] = s[i] == '+' ? ' ' : s[i];
    }
    out[k] = 0;
}
// "GET /callback?a=1&b=2 HTTP/1.1" içinden parametre
static int query_param(const char *line, const char *key, char *out, int cap) {
    const char *q = strchr(line, '?');
    out[0] = 0;
    if (!q) return 0;
    size_t kl = strlen(key);
    for (const char *p = q + 1; *p && *p != ' ';) {
        const char *end = p; while (*end && *end != '&' && *end != ' ') end++;
        if ((size_t)(end - p) > kl && !strncmp(p, key, kl) && p[kl] == '=') { urldec(p + kl + 1, (int)(end - p - kl - 1), out, cap); return 1; }
        p = *end == '&' ? end + 1 : end;
    }
    return 0;
}
static void b64url(const unsigned char *in, int n, char *out) {
    static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    int k = 0;
    for (int i = 0; i < n; i += 3) {
        unsigned v = in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[k++] = T[v >> 18 & 63]; out[k++] = T[v >> 12 & 63];
        if (i + 1 < n) out[k++] = T[v >> 6 & 63];
        if (i + 2 < n) out[k++] = T[v & 63];
    }
    out[k] = 0;
}
static char *req(const char *m, const char *url, const char *hdr, const char *body, int *st) {
    int n; return (char *)plat_http(m, url, hdr, body, body ? (int)strlen(body) : 0, &n, st);
}
static unsigned char *fetch_image(const char *url, int *w, int *h) {
    int n, st; *w = *h = 0;
    unsigned char *b = url && url[0] ? plat_http("GET", url, NULL, NULL, 0, &n, &st) : NULL;
    unsigned char *px = b && st == 200 ? plat_decode_image(b, n, w, h) : NULL;
    free(b);
    return px;
}

// ---------------------------------------------------------------- Spotify anahtarları
static void save_refresh(void) {
    if (!refreshTok[0]) { remove(tokPath); return; }
    int n; unsigned char *p = plat_protect(refreshTok, (int)strlen(refreshTok), &n, 0);
    if (!p) return;
    FILE *f = fopen(tokPath, "wb");
    if (f) { fwrite(p, 1, n, f); fclose(f); }
    free(p);
}
static void load_refresh(void) {
    FILE *f = fopen(tokPath, "rb");
    if (!f) return;
    unsigned char buf[4096]; int n = (int)fread(buf, 1, sizeof buf, f); fclose(f);
    int m; unsigned char *p = n > 0 ? plat_protect(buf, n, &m, 1) : NULL;
    if (p) { cpy(refreshTok, sizeof refreshTok, (char *)p); free(p); }
    connected = refreshTok[0] != 0;
}

static int sp_token(char *out, int cap) {
    plat_lock(tokLock);
    int ok = 0;
    if (accessTok[0] && time(NULL) < accessExp - 60) ok = 1;
    else if (refreshTok[0] && clientId[0]) {
        char rt[1200], body[1600];
        urlenc(refreshTok, rt, sizeof rt);
        snprintf(body, sizeof body, "grant_type=refresh_token&refresh_token=%s&client_id=%s", rt, clientId);
        int st; char *r = req("POST", "https://accounts.spotify.com/api/token", "Content-Type: application/x-www-form-urlencoded", body, &st);
        JVal *j = json_parse(r);
        if (st == 200 && jstr(jget(j, "access_token"))[0]) {
            cpy(accessTok, sizeof accessTok, jstr(jget(j, "access_token")));
            accessExp = (double)time(NULL) + jnum(jget(j, "expires_in"));
            if (jstr(jget(j, "refresh_token"))[0]) { cpy(refreshTok, sizeof refreshTok, jstr(jget(j, "refresh_token"))); save_refresh(); }
            ok = 1;
        } else if (st == 400 || st == 401) {           // izin geri alınmış: bağlantıyı unut
            refreshTok[0] = accessTok[0] = 0; save_refresh(); connected = 0;
        }
        json_free(j); free(r);
    }
    if (ok) cpy(out, cap, accessTok);
    plat_unlock(tokLock);
    return ok;
}
static char *sp_api(const char *m, const char *url, const char *body, int *st) {
    char tok[800];
    if (!sp_token(tok, sizeof tok)) { *st = 401; return NULL; }
    char hdr[1000];
    snprintf(hdr, sizeof hdr, "Authorization: Bearer %s%s", tok, body && body[0] ? "\r\nContent-Type: application/json" : "");
    return req(m, url, hdr, body, st);
}

void music_init(const char *dataDir) {
    qLock = plat_mutex_new(); tokLock = plat_mutex_new();
    snprintf(tokPath, sizeof tokPath, "%sspotify.dat", dataDir);
    load_refresh();
}
void music_set_client_id(const char *id) {
    char c[100]; int k = 0;
    for (const char *p = id; *p && k < 99; p++) if ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) c[k++] = *p;
    c[k] = 0;
    plat_lock(tokLock); cpy(clientId, sizeof clientId, c); plat_unlock(tokLock);
}
int  music_spotify_connected(void) { return connected; }
int  music_auth_busy(void) { return authBusy; }
void music_spotify_cancel(void) { authCancel = 1; }
void music_spotify_disconnect(void) {
    plat_lock(tokLock);
    refreshTok[0] = accessTok[0] = 0; save_refresh(); connected = 0;
    plat_unlock(tokLock);
}

// ---------------------------------------------------------------- Spotify bağlama (OAuth PKCE)
static const char *AUTH_HTML =
    "<!doctype html><html><head><meta charset=utf-8><title>DeskPet</title></head>"
    "<body style=\"font-family:Segoe UI,sans-serif;background:#16131f;color:#fff;text-align:center;padding-top:18vh\">"
    "<h1 style=\"color:#1ed760\">DeskPet</h1><p style=\"font-size:20px\">Spotify yan&#305;t&#305; al&#305;nd&#305;. Bu sekmeyi kapatabilirsin.</p></body></html>";

static void auth_thread(void *arg) {
    (void)arg;
    unsigned char rnd[64], sr[12], h[32];
    char verifier[100], challenge[60], state[24], redir[200], scope[300], url[2000];
    plat_random(rnd, sizeof rnd); b64url(rnd, sizeof rnd, verifier);          // 86 karakter
    plat_sha256(verifier, (int)strlen(verifier), h); b64url(h, 32, challenge);
    plat_random(sr, sizeof sr); b64url(sr, sizeof sr, state);
    urlenc(SPOTIFY_REDIRECT, redir, sizeof redir);
    urlenc("user-read-playback-state user-modify-playback-state user-read-currently-playing", scope, sizeof scope);
    snprintf(url, sizeof url, "https://accounts.spotify.com/authorize?client_id=%s&response_type=code&redirect_uri=%s"
             "&code_challenge_method=S256&code_challenge=%s&scope=%s&state=%s", clientId, redir, challenge, scope, state);
    plat_open_uri(url);

    MEvent *e = ev(MEV_AUTH);
    char line[2048] = "", code[1024], gotState[64], err[128];
    if (!plat_loopback_once(SPOTIFY_PORT, "/callback", 300, &authCancel, line, sizeof line, AUTH_HTML)) {
        cpy(e->msg, sizeof e->msg, authCancel ? "Spotify bağlama iptal edildi" : "Spotify'dan yanıt gelmedi (süre doldu ya da 43821 portu meşgul)");
    } else if (query_param(line, "error", err, sizeof err)) {
        snprintf(e->msg, sizeof e->msg, "Spotify izni verilmedi (%s)", err);
    } else if (!query_param(line, "code", code, sizeof code) || !query_param(line, "state", gotState, sizeof gotState) || strcmp(gotState, state)) {
        cpy(e->msg, sizeof e->msg, "Spotify yanıtı doğrulanamadı, tekrar dene");
    } else {
        char ec[1200], body[2400];
        urlenc(code, ec, sizeof ec);
        snprintf(body, sizeof body, "grant_type=authorization_code&code=%s&redirect_uri=%s&client_id=%s&code_verifier=%s", ec, redir, clientId, verifier);
        int st; char *r = req("POST", "https://accounts.spotify.com/api/token", "Content-Type: application/x-www-form-urlencoded", body, &st);
        JVal *j = json_parse(r);
        if (st == 200 && jstr(jget(j, "refresh_token"))[0]) {
            plat_lock(tokLock);
            cpy(accessTok, sizeof accessTok, jstr(jget(j, "access_token")));
            accessExp = (double)time(NULL) + jnum(jget(j, "expires_in"));
            cpy(refreshTok, sizeof refreshTok, jstr(jget(j, "refresh_token")));
            save_refresh(); connected = 1;
            plat_unlock(tokLock);
            e->ok = 1;
            cpy(e->msg, sizeof e->msg, "Spotify bağlandı! Artık şarkılar doğrudan çalar");
        } else {
            const char *d = jstr(jget(j, "error_description"));
            snprintf(e->msg, sizeof e->msg, "Spotify bağlanamadı: %s", d[0] ? d : st ? "Client ID / Redirect URI'yi kontrol et" : "internet yok");
        }
        json_free(j); free(r);
    }
    post(e);
    authBusy = 0;
}
void music_spotify_connect(void) {
    if (authBusy || !clientId[0]) return;
    authBusy = 1; authCancel = 0;
    if (!plat_thread(auth_thread, NULL)) authBusy = 0;
}

// ---------------------------------------------------------------- arama
typedef struct { int service, gen; char q[300]; } SearchJob;

static void search_thread(void *p) {
    SearchJob *j = p;
    MEvent *e = ev(MEV_RESULTS); e->gen = j->gen;
    char enc[1000], url[1400];
    urlenc(j->q, enc, sizeof enc);
    int st = 0; char *r = NULL; JVal *v = NULL;
    if (j->service == SV_SPOTIFY && connected) {
        snprintf(url, sizeof url, "https://api.spotify.com/v1/search?q=%s&type=track&limit=%d", enc, MUSIC_MAX);
        r = sp_api("GET", url, NULL, &st); v = json_parse(r);
        JVal *items = jget(jget(v, "tracks"), "items");
        for (int i = 0; i < jlen(items) && e->count < MUSIC_MAX; i++) {
            JVal *it = jidx(items, i); MTrack *t = &e->tracks[e->count];
            cpy(t->title, sizeof t->title, jstr(jget(it, "name")));
            cpy(t->artist, sizeof t->artist, jstr(jget(jidx(jget(it, "artists"), 0), "name")));
            cpy(t->id, sizeof t->id, jstr(jget(it, "uri")));
            cpy(t->link, sizeof t->link, jstr(jget(jget(it, "external_urls"), "spotify")));
            JVal *imgs = jget(jget(it, "album"), "images"); int ni = jlen(imgs);
            cpy(t->art, sizeof t->art, jstr(jget(jidx(imgs, ni > 1 ? ni - 2 : 0), "url")));   // ~300 px
            t->durationMs = (int)jnum(jget(it, "duration_ms"));
            if (t->title[0]) e->count++;
        }
    } else if (j->service == SV_APPLE) {
        snprintf(url, sizeof url, "https://itunes.apple.com/search?term=%s&media=music&entity=song&limit=%d&country=TR", enc, MUSIC_MAX);
        r = req("GET", url, NULL, NULL, &st); v = json_parse(r);
        JVal *items = jget(v, "results");
        for (int i = 0; i < jlen(items) && e->count < MUSIC_MAX; i++) {
            JVal *it = jidx(items, i); MTrack *t = &e->tracks[e->count];
            cpy(t->title, sizeof t->title, jstr(jget(it, "trackName")));
            cpy(t->artist, sizeof t->artist, jstr(jget(it, "artistName")));
            snprintf(t->id, sizeof t->id, "%.0f", jnum(jget(it, "trackId")));
            cpy(t->link, sizeof t->link, jstr(jget(it, "trackViewUrl")));
            cpy(t->art, sizeof t->art, jstr(jget(it, "artworkUrl100")));
            char *sz = strstr(t->art, "100x100"); if (sz) memcpy(sz, "300x300", 7);
            t->durationMs = (int)jnum(jget(it, "trackTimeMillis"));
            if (t->title[0]) e->count++;
        }
    } else {
        snprintf(url, sizeof url, "https://api.deezer.com/search?q=%s&limit=%d", enc, MUSIC_MAX);
        r = req("GET", url, NULL, NULL, &st); v = json_parse(r);
        JVal *items = jget(v, "data");
        for (int i = 0; i < jlen(items) && e->count < MUSIC_MAX; i++) {
            JVal *it = jidx(items, i); MTrack *t = &e->tracks[e->count];
            cpy(t->title, sizeof t->title, jstr(jget(it, "title")));
            cpy(t->artist, sizeof t->artist, jstr(jget(jget(it, "artist"), "name")));
            snprintf(t->id, sizeof t->id, "%.0f", jnum(jget(it, "id")));
            cpy(t->link, sizeof t->link, jstr(jget(it, "link")));
            cpy(t->art, sizeof t->art, jstr(jget(jget(it, "album"), "cover_medium")));
            t->durationMs = (int)jnum(jget(it, "duration")) * 1000;
            if (t->title[0]) e->count++;
        }
    }
    if (!r || st != 200) {
        e->type = MEV_ERROR;
        if (!r || st == 0) cpy(e->msg, sizeof e->msg, "İnternete bağlanılamadı");
        else if (st == 401) cpy(e->msg, sizeof e->msg, "Spotify oturumu düştü — yeniden bağla");
        else snprintf(e->msg, sizeof e->msg, "Arama başarısız (hata %d)", st);
    }
    char arts[MUSIC_MAX][400]; int n = e->type == MEV_RESULTS ? e->count : 0;
    for (int i = 0; i < n; i++) cpy(arts[i], 400, e->tracks[i].art);
    post(e);                                    // e artık ana iş parçacığının
    json_free(v); free(r);
    for (int i = 0; i < n && j->gen == latestGen; i++) {
        int w, h; unsigned char *px = fetch_image(arts[i], &w, &h);
        if (!px) continue;
        MEvent *a = ev(MEV_ART); a->gen = j->gen; a->index = i; a->rgba = px; a->w = w; a->h = h;
        post(a);
    }
    free(j);
}
void music_search(int service, const char *query, int gen) {
    SearchJob *j = calloc(1, sizeof *j);
    j->service = service; j->gen = gen; cpy(j->q, sizeof j->q, query);
    latestGen = gen;
    if (!plat_thread(search_thread, j)) free(j);
}

// ---------------------------------------------------------------- çalma
static int sp_play_uri(const char *uri, char *msg, int cap) {
    char body[300], url[400];
    snprintf(body, sizeof body, "{\"uris\":[\"%s\"]}", uri);
    int st; char *r = sp_api("PUT", "https://api.spotify.com/v1/me/player/play", body, &st);
    free(r);
    if (st == 404) {                                   // etkin cihaz yok: Spotify'ı bul ya da aç
        char dev[128] = "";
        for (int k = 0; k < 7 && !dev[0]; k++) {
            if (k == 1) plat_open_uri("spotify:");
            if (k >= 1) plat_sleep_ms(1800);
            r = sp_api("GET", "https://api.spotify.com/v1/me/player/devices", NULL, &st);
            JVal *v = json_parse(r), *d = jget(v, "devices");
            for (int i = 0; i < jlen(d) && !dev[0]; i++) {
                JVal *x = jidx(d, i);
                if (jnum(jget(x, "is_restricted"))) continue;
                cpy(dev, sizeof dev, jstr(jget(x, "id")));
            }
            json_free(v); free(r);
        }
        if (!dev[0]) { cpy(msg, cap, "Spotify cihazı bulunamadı — Spotify uygulamasını açıp tekrar dene"); return 0; }
        snprintf(url, sizeof url, "https://api.spotify.com/v1/me/player/play?device_id=%s", dev);
        r = sp_api("PUT", url, body, &st); free(r);
    }
    if (st >= 200 && st < 300) return 1;
    if (st == 403) cpy(msg, cap, "Doğrudan çalma için Spotify Premium gerekiyor");
    else if (st == 401) cpy(msg, cap, "Spotify oturumu düştü — yeniden bağla");
    else if (st == 0) cpy(msg, cap, "İnternete bağlanılamadı");
    else snprintf(msg, cap, "Spotify çalamadı (hata %d)", st);
    return 0;
}

// sayfada  key + ...  biçimindeki ilk değeri al (bitiş karakterine kadar)
static int scrape(const char *page, const char *key, char stop, char *out, int cap) {
    const char *p = page ? strstr(page, key) : NULL;
    out[0] = 0;
    if (!p) return 0;
    p += strlen(key);
    int k = 0;
    while (*p && *p != stop && k < cap - 1) out[k++] = *p++;
    out[k] = 0;
    return k > 0;
}

typedef struct { int service; MTrack t; } PlayJob;
static void play_thread(void *p) {
    PlayJob *j = p;
    MEvent *e = ev(MEV_PLAYED); e->now = j->t;
    char q[400], enc[1200], url[1600], buf[400];
    snprintf(q, sizeof q, "%s %s", j->t.artist, j->t.title);
    urlenc(q, enc, sizeof enc);
    int st; char *r;
    switch (j->service) {
    case SV_SPOTIFY:
        if (connected && !strncmp(j->t.id, "spotify:track:", 14)) {
            e->ok = sp_play_uri(j->t.id, e->msg, sizeof e->msg);
            if (e->ok) snprintf(e->msg, sizeof e->msg, "Spotify'da çalıyor: %s", j->t.title);
        } else {
            snprintf(url, sizeof url, "spotify:search:%s", enc);
            plat_open_uri(url);
            e->ok = 2;
            cpy(e->msg, sizeof e->msg, "Spotify'da arandı — doğrudan çalması için Spotify'ı bağla");
        }
        break;
    case SV_YTMUSIC:
        snprintf(url, sizeof url, "https://www.youtube.com/results?search_query=%s", enc);
        r = req("GET", url, "Accept-Language: tr-TR,tr;q=0.9,en;q=0.8\r\nCookie: SOCS=CAI; CONSENT=YES+1", NULL, &st);
        if (scrape(r, "\"videoId\":\"", '"', buf, sizeof buf) && strlen(buf) == 11) {
            snprintf(url, sizeof url, "https://music.youtube.com/watch?v=%s", buf);
            e->ok = 1;
            snprintf(e->msg, sizeof e->msg, "YT Music'te çalıyor: %s", j->t.title);
        } else {
            snprintf(url, sizeof url, "https://music.youtube.com/search?q=%s", enc);
            e->ok = 2; cpy(e->msg, sizeof e->msg, "Şarkı bulunamadı, YT Music'te arandı");
        }
        free(r);
        plat_open_uri(url);
        break;
    case SV_SOUNDCLOUD:
        snprintf(url, sizeof url, "https://soundcloud.com/search/sounds?q=%s", enc);
        r = req("GET", url, NULL, NULL, &st);
        if (scrape(r, "<li><h2><a href=\"/", '"', buf, sizeof buf)) {
            snprintf(url, sizeof url, "https://soundcloud.com/%s", buf);
            e->ok = 1; snprintf(e->msg, sizeof e->msg, "SoundCloud'da açıldı: %s", j->t.title);
        } else { e->ok = 2; cpy(e->msg, sizeof e->msg, "SoundCloud'da arandı"); }
        free(r);
        plat_open_uri(url);
        break;
    case SV_DEEZER:
        snprintf(url, sizeof url, "https://www.deezer.com/track/%s?autoplay=true", j->t.id);
        plat_open_uri(url);
        e->ok = 1; snprintf(e->msg, sizeof e->msg, "Deezer'da çalıyor: %s", j->t.title);
        break;
    default:   // Apple Music
        if (j->t.link[0]) plat_open_uri(j->t.link);
        else { snprintf(url, sizeof url, "https://music.apple.com/search?term=%s", enc); plat_open_uri(url); }
        e->ok = 1; snprintf(e->msg, sizeof e->msg, "Apple Music'te açıldı: %s", j->t.title);
        break;
    }
    post(e);
    free(j);
}
void music_play(int service, const MTrack *t) {
    PlayJob *j = calloc(1, sizeof *j);
    j->service = service; j->t = *t;
    if (!plat_thread(play_thread, j)) free(j);
}

// ---------------------------------------------------------------- Spotify: şu an çalan + kontroller
static void now_thread(void *p) {
    (void)p;
    int st; char *r = sp_api("GET", "https://api.spotify.com/v1/me/player/currently-playing", NULL, &st);
    MEvent *e = ev(MEV_NOW);
    if (st == 200 && r) {
        JVal *v = json_parse(r), *it = jget(v, "item");
        e->ok = 1;
        e->playing = (int)jnum(jget(v, "is_playing"));
        e->progressMs = (int)jnum(jget(v, "progress_ms"));
        cpy(e->now.title, sizeof e->now.title, jstr(jget(it, "name")));
        cpy(e->now.artist, sizeof e->now.artist, jstr(jget(jidx(jget(it, "artists"), 0), "name")));
        cpy(e->now.id, sizeof e->now.id, jstr(jget(it, "uri")));
        e->now.durationMs = (int)jnum(jget(it, "duration_ms"));
        JVal *imgs = jget(jget(it, "album"), "images"); int ni = jlen(imgs);
        cpy(e->now.art, sizeof e->now.art, jstr(jget(jidx(imgs, ni > 1 ? ni - 2 : 0), "url")));
        if (e->now.art[0] && strcmp(e->now.art, lastNowArt)) {
            cpy(lastNowArt, sizeof lastNowArt, e->now.art);
            e->rgba = fetch_image(e->now.art, &e->w, &e->h);
        }
        json_free(v);
    } else if (st == 204) e->ok = 1;                  // hiçbir şey çalmıyor
    free(r);
    post(e);
    nowBusy = 0;
}
void music_spotify_poll_now(void) {
    if (!connected || nowBusy) return;
    nowBusy = 1;
    if (!plat_thread(now_thread, NULL)) nowBusy = 0;
}

typedef struct { int which, playing; } CmdJob;
static void cmd_thread(void *p) {
    CmdJob *c = p; int st = 0; char *r;
    if (c->which == 1)      r = sp_api("POST", "https://api.spotify.com/v1/me/player/next", NULL, &st);
    else if (c->which == 2) r = sp_api("POST", "https://api.spotify.com/v1/me/player/previous", NULL, &st);
    else r = sp_api("PUT", c->playing ? "https://api.spotify.com/v1/me/player/pause" : "https://api.spotify.com/v1/me/player/play", NULL, &st);
    free(r);
    if (st < 200 || st >= 300) plat_media_key(c->which);   // API olmadıysa medya tuşu
    free(c);
}
void music_spotify_cmd(int which, int playing) {
    CmdJob *c = malloc(sizeof *c); c->which = which; c->playing = playing;
    if (!plat_thread(cmd_thread, c)) { free(c); plat_media_key(which); }
}
