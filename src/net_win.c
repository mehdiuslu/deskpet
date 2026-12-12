// net_win.c — ağ ve yardımcı sistem işleri (Windows):
// HTTPS (WinHTTP), iş parçacığı + kilit, rastgele sayı, SHA-256 (CNG), DPAPI şifreleme,
// görsel çözme (WIC: JPEG/PNG -> RGBA) ve OAuth dönüşü için tek seferlik loopback sunucusu.
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define COBJMACROS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <wincodec.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "platform.h"

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#define WINHTTP_DECOMPRESSION_FLAG_ALL 3
#endif

// ---------------------------------------------------------------- HTTP
unsigned char *plat_http(const char *method, const char *url, const char *headers,
                         const void *body, int bodyLen, int *outLen, int *status) {
    *outLen = 0; *status = 0;
    int ulen = MultiByteToWideChar(CP_UTF8, 0, url, -1, NULL, 0);
    if (ulen <= 0 || ulen > 8192) return NULL;
    wchar_t *wurl = malloc(ulen * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, ulen);

    wchar_t host[256], path[8192], wm[16];
    URL_COMPONENTS uc = { 0 }; uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;  uc.dwUrlPathLength = 8192;          // yol + sorgu birlikte gelir
    unsigned char *out = NULL;
    HINTERNET s = NULL, c = NULL, r = NULL;
    wchar_t *wh = NULL;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) goto done;
    MultiByteToWideChar(CP_UTF8, 0, method, -1, wm, 16);

    s = WinHttpOpen(L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36",
                    WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"Mozilla/5.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) goto done;
    WinHttpSetTimeouts(s, 6000, 6000, 10000, 15000);
    DWORD dec = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &dec, sizeof dec);
    c = WinHttpConnect(s, host, uc.nPort, 0);
    if (!c) goto done;
    r = WinHttpOpenRequest(c, wm, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r) goto done;

    // gövdesiz PUT/POST: Spotify gibi sunucular Content-Length ister
    char hb[4096]; hb[0] = 0;
    if (headers) snprintf(hb, sizeof hb, "%s", headers);
    if (bodyLen == 0 && strcmp(method, "GET") != 0) {
        size_t L = strlen(hb);
        snprintf(hb + L, sizeof hb - L, "%sContent-Length: 0", L ? "\r\n" : "");
    }
    if (hb[0]) {
        int hl = MultiByteToWideChar(CP_UTF8, 0, hb, -1, NULL, 0);
        wh = malloc(hl * sizeof(wchar_t));
        MultiByteToWideChar(CP_UTF8, 0, hb, -1, wh, hl);
    }
    if (!WinHttpSendRequest(r, wh ? wh : WINHTTP_NO_ADDITIONAL_HEADERS, wh ? (DWORD)-1L : 0,
                            bodyLen ? (LPVOID)body : WINHTTP_NO_REQUEST_DATA, bodyLen, bodyLen, 0)) goto done;
    if (!WinHttpReceiveResponse(r, NULL)) goto done;
    DWORD code = 0, sz = sizeof code;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
    *status = (int)code;

    size_t cap = 65536, n = 0;
    out = malloc(cap + 1);
    for (;;) {
        DWORD avail = 0, got = 0;
        if (!WinHttpQueryDataAvailable(r, &avail) || avail == 0) break;
        if (n + avail > 16u << 20) break;                       // 16 MB üst sınır
        if (n + avail > cap) { while (n + avail > cap) cap *= 2; out = realloc(out, cap + 1); }
        if (!WinHttpReadData(r, out + n, avail, &got) || got == 0) break;
        n += got;
    }
    out[n] = 0; *outLen = (int)n;
done:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    free(wh); free(wurl);
    return out;
}

// ---------------------------------------------------------------- iş parçacığı + kilit
typedef struct { void (*fn)(void *); void *arg; } ThreadStart;
static DWORD WINAPI thread_main(LPVOID p) {
    ThreadStart ts = *(ThreadStart *)p; free(p);
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);     // ShellExecute ve WIC için
    ts.fn(ts.arg);
    if (SUCCEEDED(hr)) CoUninitialize();
    return 0;
}
int plat_thread(void (*fn)(void *), void *arg) {
    ThreadStart *ts = malloc(sizeof *ts); ts->fn = fn; ts->arg = arg;
    HANDLE h = CreateThread(NULL, 0, thread_main, ts, 0, NULL);
    if (!h) { free(ts); return 0; }
    CloseHandle(h);
    return 1;
}
void *plat_mutex_new(void) { CRITICAL_SECTION *cs = malloc(sizeof *cs); InitializeCriticalSection(cs); return cs; }
void plat_lock(void *m)   { EnterCriticalSection((CRITICAL_SECTION *)m); }
void plat_unlock(void *m) { LeaveCriticalSection((CRITICAL_SECTION *)m); }
void plat_sleep_ms(int ms) { Sleep(ms); }

// ---------------------------------------------------------------- kripto
void plat_random(void *buf, int n) {
    if (BCryptGenRandom(NULL, buf, n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        unsigned char *b = buf;                                       // olmaz ama yine de
        for (int i = 0; i < n; i++) b[i] = (unsigned char)(rand() ^ (GetTickCount() >> (i % 8)));
    }
}
void plat_sha256(const void *data, int len, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL;
    memset(out, 0, 32);
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) return;
    if (BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
        BCryptHashData(h, (PUCHAR)data, len, 0);
        BCryptFinishHash(h, out, 32, 0);
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
}
// DPAPI: veriyi bu Windows kullanıcısına bağlı olarak şifreler / çözer. free() ile bırak.
unsigned char *plat_protect(const void *in, int n, int *outN, int unprotect) {
    DATA_BLOB a = { (DWORD)n, (BYTE *)in }, b = { 0 };
    BOOL ok = unprotect ? CryptUnprotectData(&a, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &b)
                        : CryptProtectData(&a, L"DeskPet", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &b);
    *outN = 0;
    if (!ok) return NULL;
    unsigned char *o = malloc(b.cbData + 1);
    memcpy(o, b.pbData, b.cbData); o[b.cbData] = 0; *outN = (int)b.cbData;
    LocalFree(b.pbData);
    return o;
}

// ---------------------------------------------------------------- görsel çözme (WIC)
unsigned char *plat_decode_image(const void *data, int len, int *w, int *h) {
    IWICImagingFactory *f = NULL; IWICStream *st = NULL; IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *fr = NULL; IWICBitmapSource *conv = NULL;
    unsigned char *px = NULL;
    *w = *h = 0;
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&f))) return NULL;
    if (FAILED(IWICImagingFactory_CreateStream(f, &st))) goto done;
    if (FAILED(IWICStream_InitializeFromMemory(st, (BYTE *)data, len))) goto done;
    if (FAILED(IWICImagingFactory_CreateDecoderFromStream(f, (IStream *)st, NULL, WICDecodeMetadataCacheOnDemand, &dec))) goto done;
    if (FAILED(IWICBitmapDecoder_GetFrame(dec, 0, &fr))) goto done;
    if (FAILED(WICConvertBitmapSource(&GUID_WICPixelFormat32bppRGBA, (IWICBitmapSource *)fr, &conv))) goto done;
    UINT W = 0, H = 0;
    IWICBitmapSource_GetSize(conv, &W, &H);
    if (W == 0 || H == 0 || W > 4096 || H > 4096) goto done;
    px = malloc((size_t)W * H * 4);
    if (FAILED(IWICBitmapSource_CopyPixels(conv, NULL, W * 4, W * H * 4, px))) { free(px); px = NULL; goto done; }
    *w = (int)W; *h = (int)H;
done:
    if (conv) IWICBitmapSource_Release(conv);
    if (fr) IWICBitmapFrameDecode_Release(fr);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (st) IWICStream_Release(st);
    if (f) IWICImagingFactory_Release(f);
    return px;
}

// ---------------------------------------------------------------- loopback (OAuth dönüşü)
// 127.0.0.1:port üzerinde "GET <prefix>..." isteğini bekler; istek satırını req'e yazar,
// tarayıcıya html'i döndürür. Zaman aşımı / iptal: 0.
int plat_loopback_once(int port, const char *prefix, int timeoutSec, volatile int *cancel,
                       char *req, int cap, const char *html) {
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return 0;
    int ok = 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { WSACleanup(); return 0; }
    BOOL excl = TRUE; setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&excl, sizeof excl);
    struct sockaddr_in a = { 0 };
    a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 4) != 0) goto done;
    DWORD deadline = GetTickCount() + (DWORD)timeoutSec * 1000;
    while ((int)(deadline - GetTickCount()) > 0 && !(cancel && *cancel)) {
        fd_set fs; FD_ZERO(&fs); FD_SET(s, &fs);
        struct timeval tv = { 0, 300000 };
        if (select(0, &fs, NULL, NULL, &tv) <= 0) continue;
        SOCKET cl = accept(s, NULL, NULL);
        if (cl == INVALID_SOCKET) continue;
        DWORD rt = 3000; setsockopt(cl, SOL_SOCKET, SO_RCVTIMEO, (const char *)&rt, sizeof rt);
        char buf[4096]; int n = 0;
        while (n < (int)sizeof buf - 1) {
            int k = recv(cl, buf + n, sizeof buf - 1 - n, 0);
            if (k <= 0) break;
            n += k; buf[n] = 0;
            if (strstr(buf, "\r\n\r\n")) break;
        }
        buf[n] = 0;
        char pre[128]; snprintf(pre, sizeof pre, "GET %s", prefix);
        int hit = strncmp(buf, pre, strlen(pre)) == 0;
        char resp[4096];
        if (hit) {
            int bl = (int)strlen(html);
            snprintf(resp, sizeof resp, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", bl, html);
            char *eol = strstr(buf, "\r\n"); if (eol) *eol = 0;
            snprintf(req, cap, "%s", buf);
        } else snprintf(resp, sizeof resp, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        send(cl, resp, (int)strlen(resp), 0);
        shutdown(cl, SD_SEND);
        closesocket(cl);
        if (hit) { ok = 1; break; }
    }
done:
    closesocket(s);
    WSACleanup();
    return ok;
}
