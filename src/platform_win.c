// platform_win.c — Windows'a dokunan her şey burada.
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00   // Windows 10+ API'leri (SetProcessInformation)
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "platform.h"

// MinGW başlıklarında yoksa elle tanımla (EcoQoS)
#ifndef PROCESS_POWER_THROTTLING_CURRENT_VERSION
#define PROCESS_POWER_THROTTLING_CURRENT_VERSION 1
#define PROCESS_POWER_THROTTLING_EXECUTION_SPEED 0x1
typedef struct _PROCESS_POWER_THROTTLING_STATE {
    ULONG Version, ControlMask, StateMask;
} PROCESS_POWER_THROTTLING_STATE;
#endif

// raylib yolları UTF-8 verir; Windows "geniş" (UTF-16) ister. Türkçe karakterli yollar için şart.
static int to_wide(const char *s, wchar_t *out, int cap) {
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}
static void to_utf8(const wchar_t *w, char *out, int cap) {
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL) && cap > 0) out[0] = 0;
}
static int ends_with(const wchar_t *s, const wchar_t *ext) {
    size_t n = wcslen(s), m = wcslen(ext);
    return n >= m && _wcsicmp(s + n - m, ext) == 0;
}
static int com_ready(void) {
    static int state = 0;              // 0: denenmedi, 1: hazır, -1: başarısız
    if (!state) {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        state = (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) ? 1 : -1;
    }
    return state == 1;
}

void plat_open_uri(const char *utf8) {
    wchar_t w[2048];
    if (!to_wide(utf8, w, 2048)) return;
    ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
}

int plat_launch(const char *utf8path, void **proc) {
    wchar_t w[2048], dir[2048];
    *proc = NULL;
    if (!to_wide(utf8path, w, 2048)) return 0;

    SHELLEXECUTEINFOW sei = {0}; sei.cbSize = sizeof sei;
    sei.fMask  = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = w;
    sei.nShow  = SW_SHOWNORMAL;

    // .exe ise çalışma klasörünü exe'nin klasörü yap (birçok oyun bunu ister).
    // .lnk/.url kendi ayarını kullanır.
    size_t n = wcslen(w);
    if (n > 4 && _wcsicmp(w + n - 4, L".exe") == 0) {
        wcscpy(dir, w);
        wchar_t *slash = wcsrchr(dir, L'\\');
        if (!slash) slash = wcsrchr(dir, L'/');
        if (slash) { *slash = 0; sei.lpDirectory = dir; }
    }
    if (!ShellExecuteExW(&sei)) return 0;
    *proc = sei.hProcess;
    return 1;
}

int plat_proc_alive(void *proc) {
    if (!proc) return 0;
    return WaitForSingleObject((HANDLE)proc, 0) == WAIT_TIMEOUT;
}

void plat_proc_close(void *proc) {
    if (proc) CloseHandle((HANDLE)proc);
}

void plat_media_play_pause(void) { plat_media_key(0); }

void plat_media_key(int which) {
    INPUT in[2] = {0};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = which == 1 ? VK_MEDIA_NEXT_TRACK : which == 2 ? VK_MEDIA_PREV_TRACK : VK_MEDIA_PLAY_PAUSE;
    in[1] = in[0];
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

int plat_other_fullscreen(void *ourHwnd) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == (HWND)ourHwnd) return 0;

    // 1) Windows'un kendi "rahatsız etme" tespiti (D3D tam ekran, sunum modu)
    QUERY_USER_NOTIFICATION_STATE s;
    if (SHQueryUserNotificationState(&s) == S_OK &&
        (s == QUNS_RUNNING_D3D_FULL_SCREEN || s == QUNS_BUSY || s == QUNS_PRESENTATION_MODE))
        return 1;

    // 2) Borderless (kenarlıksız tam ekran) oyunlar: pencere tüm monitörü kaplıyor mu?
    wchar_t cls[64];
    GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd"))
        return 0;                       // masaüstü / görev çubuğu
    if (IsZoomed(fg)) return 0;         // sadece büyütülmüş normal pencere

    RECT r; MONITORINFO mi = {0}; mi.cbSize = sizeof mi;
    if (!GetWindowRect(fg, &r)) return 0;
    if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return 0;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
           r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
}

void plat_power_save(int on) {
    HANDLE me = GetCurrentProcess();
    // Arka plan modu: CPU, disk ve bellek önceliği düşer.
    SetPriorityClass(me, on ? PROCESS_MODE_BACKGROUND_BEGIN : PROCESS_MODE_BACKGROUND_END);

    // EcoQoS: Windows 11 süreci verimli çekirdeklere / düşük frekansa iter.
    PROCESS_POWER_THROTTLING_STATE st = {0};
    st.Version     = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    st.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    st.StateMask   = on ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0;
    SetProcessInformation(me, (PROCESS_INFORMATION_CLASS)4 /* ProcessPowerThrottling */, &st, sizeof st);
}

// HICON -> 32 bit DIB'e çiz -> BGRA'yı RGBA'ya çevir
static unsigned char *icon_to_rgba(HICON ic, int S) {
    HDC sdc = GetDC(NULL);
    HDC dc  = CreateCompatibleDC(sdc);
    BITMAPINFO bi = {0};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = S;
    bi.bmiHeader.biHeight = -S;          // yukarıdan aşağı
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    unsigned char *out = NULL;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(dc, bmp);
        memset(bits, 0, (size_t)S * S * 4);
        DrawIconEx(dc, 0, 0, ic, S, S, 0, NULL, DI_NORMAL);
        GdiFlush();
        out = malloc((size_t)S * S * 4);
        unsigned char *src = bits;
        int anyAlpha = 0;
        for (int i = 0; i < S * S; i++) if (src[i*4+3]) { anyAlpha = 1; break; }
        for (int i = 0; i < S * S; i++) {
            unsigned char b = src[i*4], g = src[i*4+1], r = src[i*4+2], a = src[i*4+3];
            if (!anyAlpha) a = (r|g|b) ? 255 : 0;   // eski tip ikonlarda alfa kanalı yok
            out[i*4] = r; out[i*4+1] = g; out[i*4+2] = b; out[i*4+3] = a;
        }
        SelectObject(dc, old);
        DeleteObject(bmp);
    }
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
    return out;
}

// Bir ikon dosyasından (.exe/.dll/.ico) S×S ikon çeker. Ortam değişkenli yolları açar.
static HICON extract_icon(const wchar_t *file, int index, int S) {
    wchar_t ex[2048]; HICON ic = NULL;
    if (!file[0] || !ExpandEnvironmentStringsW(file, ex, 2048)) return NULL;
    UINT got = PrivateExtractIconsW(ex, index, S, S, &ic, NULL, 1, 0);
    if (got == 0 || got == 0xFFFFFFFF) return NULL;
    return ic;
}

// .lnk: önce kısayolun kendi ikon konumu, yoksa hedef exe
static HICON lnk_icon(const wchar_t *lnk, int S) {
    if (!com_ready()) return NULL;
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL; HICON ic = NULL;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return NULL;
    if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf)) &&
        SUCCEEDED(pf->lpVtbl->Load(pf, lnk, STGM_READ))) {
        wchar_t path[2048] = {0}; int idx = 0;
        if (SUCCEEDED(sl->lpVtbl->GetIconLocation(sl, path, 2048, &idx)) && path[0]) ic = extract_icon(path, idx, S);
        if (!ic && SUCCEEDED(sl->lpVtbl->GetPath(sl, path, 2048, NULL, 0)) && path[0]) ic = extract_icon(path, 0, S);
    }
    if (pf) pf->lpVtbl->Release(pf);
    sl->lpVtbl->Release(sl);
    return ic;
}

unsigned char *plat_icon_rgba(const char *utf8path, int *w, int *h) {
    wchar_t p[2048];
    if (!to_wide(utf8path, p, 2048)) return NULL;
    for (wchar_t *c = p; *c; c++) if (*c == L'/') *c = L'\\';   // kabuk API'leri '/' sevmez
    HICON ic = NULL;
    int S = 64;
    if (ends_with(p, L".exe")) ic = extract_icon(p, 0, S);            // exe: 64x64 doğrudan
    else if (ends_with(p, L".url")) {                                 // Steam vb.: IconFile satırı
        wchar_t icf[2048];
        GetPrivateProfileStringW(L"InternetShortcut", L"IconFile", L"", icf, 2048, p);
        ic = extract_icon(icf, (int)GetPrivateProfileIntW(L"InternetShortcut", L"IconIndex", 0, p), S);
    } else if (ends_with(p, L".lnk")) ic = lnk_icon(p, S);
    // olmadıysa kabuğun verdiği 32x32 ikon
    if (!ic) {
        SHFILEINFOW sfi = {0};
        if (SHGetFileInfoW(p, 0, &sfi, sizeof sfi, SHGFI_ICON | SHGFI_LARGEICON)) ic = sfi.hIcon;
        S = 32;
    }
    if (!ic) return NULL;
    unsigned char *px = icon_to_rgba(ic, S);
    DestroyIcon(ic);
    if (px) { *w = S; *h = S; }
    return px;
}

// ---------------------------------------------------------------- Spotify
// Spotify ana penceresinin başlığı çalarken "Sanatçı - Şarkı", duraklatılmışken
// "Spotify", "Spotify Premium" ya da "Spotify Free" olur. Tepside gizliyken de güncellenir.
static int is_spotify_window(HWND h) {
    wchar_t cls[64];
    if (GetWindowTextLengthW(h) == 0) return 0;
    if (!GetClassNameW(h, cls, 64) || wcsncmp(cls, L"Chrome_WidgetWin", 16)) return 0;
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    HANDLE pr = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!pr) return 0;
    wchar_t path[MAX_PATH]; DWORD n = MAX_PATH; int ok = 0;
    if (QueryFullProcessImageNameW(pr, 0, path, &n)) {
        wchar_t *b = wcsrchr(path, L'\\');
        ok = b && !_wcsicmp(b + 1, L"Spotify.exe");
    }
    CloseHandle(pr);
    return ok;
}
static BOOL CALLBACK spotify_enum(HWND h, LPARAM lp) {
    if (!is_spotify_window(h)) return TRUE;
    *(HWND *)lp = h;
    return FALSE;
}

int plat_spotify_state(char *title, int cap) {
    static HWND sp = NULL; static DWORD lastScan = 0;
    if (cap > 0) title[0] = 0;
    if (!sp || !IsWindow(sp) || GetWindowTextLengthW(sp) == 0) {
        sp = NULL;
        DWORD now = GetTickCount();
        if (lastScan && now - lastScan < 3000) return -1;     // taramayı 3 sn'de bir yap
        lastScan = now;
        EnumWindows(spotify_enum, (LPARAM)&sp);
        if (!sp) return -1;
    }
    wchar_t w[512];
    if (!GetWindowTextW(sp, w, 512)) return -1;
    if (!wcscmp(w, L"Spotify") || !wcsncmp(w, L"Spotify ", 8)) return 0;   // "Spotify Premium/Free"
    to_utf8(w, title, cap);
    return 1;
}

// ---------------------------------------------------------------- Steam
int plat_steam_running_app(void) {
    DWORD v = 0, sz = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"RunningAppID", RRF_RT_REG_DWORD, NULL, &v, &sz) != ERROR_SUCCESS)
        return -1;
    return (int)v;
}

int plat_steam_appid_of(const char *utf8path) {
    wchar_t p[2048], url[1024];
    if (!to_wide(utf8path, p, 2048) || !ends_with(p, L".url")) return 0;
    GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", url, 1024, p);
    const wchar_t *k = L"steam://rungameid/";
    size_t kn = wcslen(k);
    if (_wcsnicmp(url, k, kn)) return 0;
    return _wtoi(url + kn);
}

// ---------------------------------------------------------------- veri klasörü + açılışta başlat
void plat_data_dir(char *out, int cap) {
    wchar_t dir[MAX_PATH + 16];
    if (cap > 0) out[0] = 0;
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, dir))) return;
    wcscat(dir, L"\\DeskPet");
    CreateDirectoryW(dir, NULL);
    wcscat(dir, L"\\");
    to_utf8(dir, out, cap);
}

static int startup_link(wchar_t *out) {
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_STARTUP, NULL, 0, out))) return 0;
    wcscat(out, L"\\DeskPet.lnk");
    return 1;
}

int plat_autostart_get(void) {
    wchar_t l[MAX_PATH + 16];
    return startup_link(l) && GetFileAttributesW(l) != INVALID_FILE_ATTRIBUTES;
}

// Bu exe'ye işaret eden bir kısayol (.lnk) yazar
static int create_self_shortcut(const wchar_t *l) {
    if (!com_ready()) return 0;
    wchar_t exe[2048], dir[2048];
    GetModuleFileNameW(NULL, exe, 2048);
    wcscpy(dir, exe);
    wchar_t *s = wcsrchr(dir, L'\\'); if (s) *s = 0;
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL; int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return 0;
    sl->lpVtbl->SetPath(sl, exe);
    sl->lpVtbl->SetWorkingDirectory(sl, dir);
    sl->lpVtbl->SetDescription(sl, L"DeskPet");
    if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
        ok = SUCCEEDED(pf->lpVtbl->Save(pf, l, TRUE));
        pf->lpVtbl->Release(pf);
    }
    sl->lpVtbl->Release(sl);
    return ok;
}

int plat_autostart_set(int on) {
    wchar_t l[MAX_PATH + 16];
    if (!startup_link(l)) return 0;
    if (!on) return DeleteFileW(l) || GetLastError() == ERROR_FILE_NOT_FOUND;
    return create_self_shortcut(l);
}
