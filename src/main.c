// DeskPet v0.5 — 3D oyun odası + animasyonlu robot
// C + raylib 5.5. Win32 kısmı platform_win.c'de, shader'lar shaders.h'de.
//
//   Kulaklığı standdan alıp robotun kafasına sürükle -> kamera PC'ye yaklaşır, monitörde müzik uygulaması açılır
//   Monitördeki müzik uygulaması                     -> servis seç (Spotify, YT Music...), ara, sonuca tıkla: şarkı çalar
//   Spotify'ı bağla (bir kerelik)                    -> şarkılar Spotify uygulamasında doğrudan çalar (Premium)
//   Esc / sağ tık / monitör dışına tıkla             -> odaya geri dön
//   Takılı kulaklığa tıkla                           -> Oynat / Duraklat
//   Kulaklığı kafadan çek                            -> müzik durur
//   Duvardaki palet                                  -> duvar, robot, neon ve lamba rengi
//   Soldaki duvar dolabı                             -> uygulama dolabı: dosya bırak, tıkla aç
//   Lambader / disko topu / bitki / kasa / top       -> aç-kapa / disko modu / sula / RGB modu / fırlat
//   Pencereye .exe / .lnk / Steam .url bırak         -> envanter çubuğuna oyun eklenir (dolabın üstüne bırakırsan dolaba)
//   Envanterdeki oyunu monitöre sürükle (ya da 1-0)  -> oyun açılır, robot uyur, render durur
//   Oyun modunda DeskPet'e tıkla / tuşa bas          -> robot elle uyanır
//   Robota tıkla / kafasında fareyi gezdir           -> el sallar / sevilir
//   Sağ üstteki dişli                                -> ayarlar (tema, kalite, monitör, açılışta başlat)

#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "platform.h"
#include "music.h"
#include "shaders.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <locale.h>

#define MAX_GAMES   10
#define MAX_APPS    12
#define SHADOW_SLOT 12
#define MAX_NOTES   24
#define PANEL_ROWS  4
#define RT_W        640                    // monitör ekranının mantıksal boyutu
#define RT_H        360

typedef enum { ST_IDLE, ST_LISTENING, ST_MUSIC, ST_LAUNCHING, ST_SLEEP, ST_NAP } PetState;
typedef enum { PANEL_NONE, PANEL_SETTINGS, PANEL_PALETTE, PANEL_CABINET } PanelKind;

typedef struct { char path[1024], name[96]; Texture2D icon; bool hasIcon; int steamId; } Game;
typedef struct { Vector3 p; float life, drift; int kind; } Note;     // kind 0: nota, 1: kalp

// ---------------------------------------------------------------- sahne yerleşimi
static const float   WALL_Z      = -3.2f;
static const Vector3 ROBOT_POS   = { -1.3f, 0.0f, 0.6f };
static const Vector3 STAND_POS   = { -4.9f, 0.0f, 0.9f };      // ekran kenarından taşmasın diye içeride
static const float   STAND_H     = 3.7f;
static const Vector3 DESK_POS    = {  5.0f, 0.0f, -0.6f };
static const Vector3 MON_CENTER  = {  5.0f, 4.0f, -1.15f };
static const Vector3 MON_SIZE    = {  3.4f, 2.0f, 0.14f };
static const Vector3 LAMP_POS    = { -7.6f, 0.0f, -2.2f };
static const Vector3 PALETTE_POS = {  2.95f, 5.0f, -3.13f };   // duvarda, posterle raf arasında
static const Vector3 CAB_POS     = { -5.75f, 4.15f, -2.85f };  // duvar dolabının alt merkezi
static const Vector3 CAB_SIZE    = {  1.9f, 1.95f, 0.7f };
static const Vector3 DISCO_POS   = {  5.9f, 6.45f, -2.95f };   // raftaki küre: disko topu
static const Vector3 PLANT_POS   = {  2.9f, 2.38f, -1.25f };
static const float   BALL_R      = 0.32f;

// kulaklığın kafa kemiğine göre yeri (robotun kendi koordinatlarında)
static Vector3 HEAD_OFS   = { 0.0f, 0.60f, 0.0f };   // kafa merkezi (kemik 3.04, kafa 2.88..4.54)
static float   BAND_R     = 1.47f;                    // yatay yarıçap (kafa yarı genişliği 1.32)
static float   BAND_RY    = 1.00f;                    // dikey yarıçap

// ---------------------------------------------------------------- temalar + ayarlar
typedef struct { const char *id, *name; Color wall, neon, neon2; Vector3 sky, ground, rim; } Theme;
static const Theme THEMES[] = {
    { "gece",      "Gece",       {  64, 58, 96, 255 }, { 255, 70, 160, 255 }, {  90, 230, 255, 255 }, { 0.16f, 0.17f, 0.30f }, { 0.10f, 0.07f, 0.09f }, { 0.25f, 0.22f, 0.45f } },
    { "gunbatimi", "Gün batımı", { 112, 64, 74, 255 }, { 255, 140, 60, 255 }, { 255, 210, 120, 255 }, { 0.30f, 0.19f, 0.17f }, { 0.12f, 0.07f, 0.06f }, { 0.45f, 0.26f, 0.18f } },
    { "okyanus",   "Okyanus",    {  42, 76, 98, 255 }, {  60, 220, 200, 255 }, { 130, 160, 255, 255 }, { 0.12f, 0.21f, 0.28f }, { 0.05f, 0.08f, 0.10f }, { 0.15f, 0.34f, 0.45f } },
};
#define THEME_COUNT ((int)(sizeof THEMES / sizeof THEMES[0]))
#define TH THEMES[cfg.theme]
static const char *QUALITY_ID[]   = { "yuksek", "orta", "dusuk" };
static const char *QUALITY_NAME[] = { "Yüksek", "Orta", "Düşük" };
static const int   QUALITY_SHADOW[] = { 2048, 1024, 1024 };
static const int   QUALITY_PCF[]    = { 2, 1, 0 };          // 5x5, 3x3, tek örnek

// müzik servisleri: arama adresi = search + url-kodlu sorgu
typedef struct { const char *id, *name, *open, *search; Color col; } Service;
static const Service SERVICES[] = {
    { "spotify",    "Spotify",     "spotify:",                   "spotify:search:",                         {  30, 215,  96, 255 } },
    { "ytmusic",    "YT Music",    "https://music.youtube.com/", "https://music.youtube.com/search?q=",     { 255,  40,  70, 255 } },
    { "apple",      "Apple Music", "https://music.apple.com/",   "https://music.apple.com/search?term=",    { 250,  60, 100, 255 } },
    { "soundcloud", "SoundCloud",  "https://soundcloud.com/",    "https://soundcloud.com/search?q=",        { 255, 110,  20, 255 } },
    { "deezer",     "Deezer",      "https://www.deezer.com/",    "https://www.deezer.com/search/",          { 170,  80, 255, 255 } },
};
#define SERVICE_COUNT ((int)(sizeof SERVICES / sizeof SERVICES[0]))

// palet: satır 0 duvar, 1 robot, 2 neon
#define PAL_ROWS 4
static const char *PAL_LABEL[PAL_ROWS] = { "Duvar", "Robot", "Neon ışık", "Lamba" };
static const int PAL_SW[PAL_ROWS][10] = {
    { 0x40385F, 0x70404A, 0x2A4C62, 0x2E2E36, 0x4E5E46, 0x8A7058, 0x6A3C6E, 0x24484A, 0x9A5A40, 0xB8B8C4 },
    { 0xBC5C0C, 0xD8283A, 0x2A8CDC, 0x3CB45A, 0xF0C828, 0xA050DC, 0xF0F0F0, 0x2C2C34, 0xFF78B4, 0x3CC8C8 },
    { 0xFF46A0, 0xFF8C3C, 0x3CDCC8, 0x78A0FF, 0xFF3C3C, 0x50FF78, 0xFFE650, 0xC85AFF, 0xFFFFFF, 0x46B4FF },
    { 0xFFA050, 0xFFD27A, 0xFFF0D2, 0xFF7840, 0xFF5078, 0xB478FF, 0x64B4FF, 0x78FFC8, 0xFFE650, 0xFFFFFF },
};
static const float PAL_SV[PAL_ROWS][2] = { { 0.45f, 0.40f }, { 0.88f, 0.76f }, { 0.75f, 1.0f }, { 0.6f, 1.0f } };
#define LAMP_DEFAULT 0xFFA050   // renk şeridi doygunluk/parlaklık

typedef struct {
    int monitor, quality, theme, music, wall, robot, neon, lamp;   // renkler 0xRRGGBB, -1 = varsayılan
    int lampOff, rgb, plant;                                        // lamba kapalı mı, kasa RGB modu, bitki sulama sayısı
    char spotifyId[100];                                            // kullanıcının Spotify uygulamasının Client ID'si
} Settings;
static Settings cfg = { -1, 0, 0, 0, -1, -1, -1, -1, 0, 0, 0, "" };
static const char *RGB_ID[]   = { "gokkusagi", "neon", "kapali" };
static const char *RGB_NAME[] = { "Gökkuşağı", "Neon", "Kapalı" };
static char dataDir[1024], cfgPath[1100], savePath[1100], appsPath[1100];
static bool windowed = false, autoStart = false;
static PanelKind panel = PANEL_NONE;
static int curMonitor = 0;

// ---------------------------------------------------------------- durum
static Font font, fontB;
static Game games[MAX_GAMES]; static int gameCount = 0;
static Game apps[MAX_APPS];   static int appCount = 0;
static PetState state = ST_IDLE, wakeState = ST_IDLE;
static double stateT0 = 0;
static Note notes[MAX_NOTES]; static double nextNote = 0;
static char toast[300]; static double toastUntil = 0;
static void *runProc = NULL; static double launchTime = -1000; static char runName[96];
static int runSteam = 0; static bool steamSeen = false, sleepFocused = false;
static float ui = 1;                       // HUD ölçeği (ekran yüksekliği / 1080)

// Spotify
static int spState = -1;                   // -1 kapalı, 0 duraklatılmış, 1 çalıyor
static char spTitle[256], lastSong[256];
static double spIgnoreUntil = 0;           // tıklamadan hemen sonra eski durumu okumamak için
static double nextSpotify = 0;             // bir sonraki sorgu zamanı

// monitör (müzik uygulaması) + yakınlaşma
typedef enum { IN_NONE, IN_SEARCH, IN_CLIENT } InputFocus;
static bool zoomed = false;
static InputFocus inFocus = IN_NONE;
static float zoomT = 0;                    // 0: oda, 1: monitöre yakın
static char searchBuf[200], clientBuf[100];
static bool monSetup = false;              // monitörde "Spotify'ı bağla" kurulum sayfası
// arama sonuçları
typedef enum { RES_NONE, RES_LOADING, RES_SHOWN, RES_EMPTY, RES_ERROR } ResState;
static ResState resState = RES_NONE;
static MTrack res[MUSIC_MAX]; static int resCount = 0, resGen = 0, resScroll = 0, resPlaying = -1;
static Texture2D resTex[MUSIC_MAX]; static Image resImg[MUSIC_MAX]; static bool resHas[MUSIC_MAX];
static char resMsg[240], resQuery[200];
static double resT0 = 0;
// çalan şarkı: Spotify API'den (bağlıysa) ya da kullanıcının seçtiği sonuçtan
static MTrack picked; static Texture2D pickedTex; static bool pickedHas = false; static int pickedSvc = -1;
static MTrack spNow; static Texture2D spNowTex; static bool spNowHas = false, spNowPlaying = false;
static double spNowAt = -100; static int spNowProg = 0;
static double nextNowPoll = 0, disconnectArm = -10;
static Vector2 monMouse; static bool monMouseValid = false;
static float doorA = 0;                    // dolap kapıları 0..1
// etkileşimli nesneler
static bool disco = false;
static Vector3 ballPos, ballVel; static Quaternion ballRot; static bool ballDrag = false; static Vector3 ballGrab;
static double plantCool = 0, ballHitT = 0;
static Texture2D texBall;

static Camera3D cam;
static Vector3 camBasePos = { 0.3f, 5.0f, 14.5f }, camBaseTarget = { 0.3f, 3.2f, 0.0f };

// kulaklık
static Vector3 hpPos, hpVel; static Quaternion hpRot;
static bool hpOn = false, hpDrag = false; static Vector3 hpGrab; static Vector2 pressAt;
static double hpEquipT = 0;
static int dragGame = -1; static Vector2 dragMouse;

// robot + animasyon
static Model robot; static ModelAnimation *anims; static int animCount;
static int A_IDLE, A_DANCE, A_WAVE, A_JUMP, A_SIT, A_STAND, A_YES, A_NO, A_THUMBS;
static int curAnim = 0; static bool curLoop = true; static float animTime = 0;
static int queue[4]; static bool queueLoop[4]; static int qn = 0;
static Transform *pose, *fromPose; static float blendT = 1;   // kemik sayısı kadar ayrılır
static int headBone = -1;
static float robotYaw = 12, lookYaw = 0, lookPitch = 0;
static Matrix headM;                       // kafa kemiğinin dünya matrisi
static Vector3 headCenter;                 // kafanın dünya konumu (tıklama / takma için)
static int robotMat = -1; static Color robotOrig;   // boyanabilen ana (turuncu) malzeme

// render
static Shader lit, depthSh; static Material mat;
static int locView, locSunDir, locSunCol, locSky, locGround, locRim, locPP, locPC, locLVP, locShadow, locShadowRes, locPcf, locUnlit, locUV, locExp;
static float curUnlit = -1; static Vector2 curUV = { -1, -1 };
static Mesh mCube, mCyl, mSphere, mPlane, mCone, mBand;
static Texture2D texWhite, texFloor, texSky, texPoster, texWall, texDisco;
static RenderTexture2D screenRT, shadowRT;
static Vector3 sunDir;
static float exposure = 1.15f;

// ================================================================ yardımcılar
static float ClampF(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static void FitText(Font f, const char *s, float size, float maxW, char *out, int cap);
static void Toast(const char *s) { FitText(fontB, s, 26 * ui, GetScreenWidth() * 0.7f, toast, sizeof toast); toastUntil = GetTime() + 2.8; }
static void SetState(PetState s) { state = s; stateT0 = GetTime(); }

static Color HexColor(int v) { return (Color){ (unsigned char)((v >> 16) & 255), (unsigned char)((v >> 8) & 255), (unsigned char)(v & 255), 255 }; }
static int   ColorHex(Color c) { return (c.r << 16) | (c.g << 8) | c.b; }
static Color WallCol(void)  { return cfg.wall  >= 0 ? HexColor(cfg.wall)  : TH.wall; }
static Color NeonCol(void)  { return cfg.neon  >= 0 ? HexColor(cfg.neon)  : TH.neon; }
static Color RobotCol(void) { return cfg.robot >= 0 ? HexColor(cfg.robot) : robotOrig; }
static Color LampCol(void)  { return HexColor(cfg.lamp >= 0 ? cfg.lamp : LAMP_DEFAULT); }
static int *PalTarget(int row) { return row == 0 ? &cfg.wall : row == 1 ? &cfg.robot : row == 2 ? &cfg.neon : &cfg.lamp; }
static Color PalDefault(int row) { return row == 0 ? TH.wall : row == 1 ? robotOrig : row == 2 ? TH.neon : HexColor(LAMP_DEFAULT); }
static Color DiscoCol(double t, float k) { return ColorFromHSV(fmodf((float)t * 120 + k, 360), 0.85f, 1); }

static Matrix TRS(Vector3 p, Vector3 rDeg, Vector3 s) {
    Matrix m = MatrixMultiply(MatrixScale(s.x, s.y, s.z), MatrixRotateXYZ(Vector3Scale(rDeg, DEG2RAD)));
    return MatrixMultiply(m, MatrixTranslate(p.x, p.y, p.z));
}

static void SetUnlit(float u) { if (u != curUnlit) { curUnlit = u; SetShaderValue(lit, locUnlit, &u, SHADER_UNIFORM_FLOAT); } }
static void SetUV(Vector2 uv) { if (uv.x != curUV.x || uv.y != curUV.y) { curUV = uv; SetShaderValue(lit, locUV, &uv, SHADER_UNIFORM_VEC2); } }

static void Part(Mesh mesh, Matrix m, Color c, Texture2D tex, float unlit, Vector2 uv) {
    SetUnlit(unlit); SetUV(uv);
    mat.maps[MATERIAL_MAP_DIFFUSE].color = c;
    mat.maps[MATERIAL_MAP_DIFFUSE].texture = tex;
    DrawMesh(mesh, mat, m);
}
static void Box(Vector3 c, Vector3 s, Color col)                  { Part(mCube, TRS(c, (Vector3){0}, s), col, texWhite, 0, (Vector2){1,1}); }
static void Glow(Vector3 c, Vector3 s, Color col)                 { Part(mCube, TRS(c, (Vector3){0}, s), col, texWhite, 1, (Vector2){1,1}); }
static void Cyl(Vector3 base, float r, float h, Color col)        { Part(mCyl, TRS(base, (Vector3){0}, (Vector3){r, h, r}), col, texWhite, 0, (Vector2){1,1}); }
static void Ball(Vector3 c, float r, Color col)                   { Part(mSphere, TRS(c, (Vector3){0}, (Vector3){r, r, r}), col, texWhite, 0, (Vector2){1,1}); }

static Color Hue(float h, float s, float v) { return ColorFromHSV(fmodf(h, 360.0f), s, v); }

// Metni genişliğe sığdır: sığmıyorsa UTF-8 karakter sınırından kesip "…" ekle
static void FitText(Font f, const char *s, float size, float maxW, char *out, int cap) {
    snprintf(out, cap, "%s", s);
    if (MeasureTextEx(f, out, size, 0).x <= maxW) return;
    int n = (int)strlen(out);
    while (n > 0) {
        do n--; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80);
        if (n + 4 > cap) continue;
        memcpy(out + n, "…", 4);                  // 3 bayt + NUL
        if (MeasureTextEx(f, out, size, 0).x <= maxW) return;
    }
}

// Ekran koordinatlarında üçgen (raylib'in beklediği köşe sırasına çevirir)
static void Tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
    float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cr > 0) { Vector2 tmp = b; b = c; c = tmp; }
    DrawTriangle(a, b, c, col);
}

// Yarım simit (kulaklık bandı): +x'ten -x'e, üstten geçen yay
static Mesh GenHalfTorus(float R, float r, int su, int sv) {
    Mesh m = { 0 };
    m.vertexCount = (su + 1) * (sv + 1);
    m.triangleCount = su * sv * 2;
    m.vertices  = MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.normals   = MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.texcoords = MemAlloc(m.vertexCount * 2 * sizeof(float));
    m.indices   = MemAlloc(m.triangleCount * 3 * sizeof(unsigned short));
    int k = 0;
    for (int i = 0; i <= su; i++) {
        float a = PI * i / su;
        Vector3 dir = { cosf(a), sinf(a), 0 };
        for (int j = 0; j <= sv; j++, k++) {
            float b = 2 * PI * j / sv;
            Vector3 n = Vector3Add(Vector3Scale(dir, cosf(b)), (Vector3){0, 0, sinf(b)});
            Vector3 p = Vector3Add(Vector3Scale(dir, R), Vector3Scale(n, r));
            m.vertices[k*3] = p.x; m.vertices[k*3+1] = p.y; m.vertices[k*3+2] = p.z;
            m.normals[k*3]  = n.x; m.normals[k*3+1]  = n.y; m.normals[k*3+2]  = n.z;
            m.texcoords[k*2] = (float)i / su; m.texcoords[k*2+1] = (float)j / sv;
        }
    }
    int t = 0;
    for (int i = 0; i < su; i++) for (int j = 0; j < sv; j++) {
        unsigned short a = i*(sv+1)+j, b = (i+1)*(sv+1)+j, c = a+1, d = b+1;
        // saat yönünün tersi = dış yüzey önde (normallerle uyumlu)
        m.indices[t++] = a; m.indices[t++] = b; m.indices[t++] = c;
        m.indices[t++] = b; m.indices[t++] = d; m.indices[t++] = c;
    }
    UploadMesh(&m, false);
    return m;
}

// ================================================================ prosedürel dokular
static float Hash(int x, int y) { unsigned h = x * 374761393u + y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return (h & 0xffff) / 65535.0f; }

static Texture2D MakeFloor(void) {   // ahşap parke
    Image img = GenImageColor(512, 512, BLANK);
    Color *px = img.data;
    for (int y = 0; y < 512; y++) {
        int row = y / 64;
        int off = (row % 2) * 128;
        for (int x = 0; x < 512; x++) {
            int plank = ((x + off) / 256);
            float base = 0.85f + 0.15f * Hash(plank, row);
            float grain = 0.93f + 0.07f * sinf((x + off) * 0.08f + sinf(y * 0.05f + plank) * 3.0f + row);
            float k = base * grain;
            bool seam = (y % 64) < 2 || ((x + off) % 256) < 2;
            if (seam) k *= 0.55f;
            px[y*512 + x] = (Color){ (unsigned char)(150*k), (unsigned char)(98*k), (unsigned char)(66*k), 255 };
        }
    }
    Texture2D t = LoadTextureFromImage(img); UnloadImage(img);
    GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    return t;
}

static Texture2D MakeWall(void) {    // hafif dokulu duvar (gri; rengi temadan / paletten gelir)
    Image img = GenImageColor(256, 256, BLANK);
    Color *px = img.data;
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        unsigned char k = (unsigned char)(255 * (0.94f + 0.06f * Hash(x / 2, y / 2)));
        px[y*256 + x] = (Color){ k, k, k, 255 };
    }
    Texture2D t = LoadTextureFromImage(img); UnloadImage(img);
    GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    return t;
}

static Texture2D MakeSky(void) {     // pencereden gece şehir manzarası
    int W = 512, H = 360;
    Image img = GenImageGradientLinear(W, H, 0, (Color){ 74, 52, 120, 255 }, (Color){ 14, 18, 44, 255 });
    ImageDrawCircle(&img, 380, 90, 38, (Color){ 255, 236, 200, 255 });             // ay
    ImageDrawCircle(&img, 392, 82, 34, (Color){ 220, 200, 190, 255 });
    for (int i = 0; i < 90; i++) {
        int x = (int)(Hash(i, 1) * W), y = (int)(Hash(i, 2) * H * 0.55f);
        ImageDrawPixel(&img, x, y, Fade(WHITE, 0.5f + 0.5f * Hash(i, 3)));
    }
    int x = 0, b = 0;
    while (x < W) {                                                                  // binalar
        int w = 30 + (int)(Hash(b, 7) * 50), h = 90 + (int)(Hash(b, 8) * 170);
        Color bc = (Color){ 18 + b % 3 * 6, 16 + b % 2 * 6, 36, 255 };
        ImageDrawRectangle(&img, x, H - h, w, h, bc);
        for (int wy = H - h + 10; wy < H - 8; wy += 14)
            for (int wx = x + 6; wx < x + w - 6; wx += 10)
                if (Hash(wx, wy) > 0.62f)
                    ImageDrawRectangle(&img, wx, wy, 5, 7, Hash(wx, wy + 1) > 0.5f ? (Color){255, 200, 120, 255} : (Color){120, 220, 255, 255});
        x += w + 2; b++;
    }
    Texture2D t = LoadTextureFromImage(img); UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

static Texture2D MakeBall(void) {    // plaj topu: dilimler (küre UV'sinde u = boylam)
    Image img = GenImageColor(256, 128, WHITE);
    Color c[6] = { { 235, 60, 70, 255 }, { 245, 245, 245, 255 }, { 50, 130, 230, 255 }, { 245, 245, 245, 255 }, { 250, 200, 40, 255 }, { 245, 245, 245, 255 } };
    for (int x = 0; x < 256; x++) ImageDrawRectangle(&img, x, 10, 1, 108, c[x * 6 / 256]);
    Texture2D t = LoadTextureFromImage(img); UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

static Texture2D MakeDisco(void) {   // ayna kareli disko topu
    Image img = GenImageColor(256, 128, (Color){ 40, 40, 48, 255 });
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) {
        unsigned char k = (unsigned char)(120 + 135 * Hash(x, y + 40));
        ImageDrawRectangle(&img, x * 8 + 1, y * 8 + 1, 6, 6, (Color){ k, k, (unsigned char)(k < 245 ? k + 10 : 255), 255 });
    }
    Texture2D t = LoadTextureFromImage(img); UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

static Texture2D MakePoster(void) {  // retro oyun posteri
    int W = 256, H = 352;
    Image img = GenImageGradientLinear(W, H, 0, (Color){ 255, 120, 160, 255 }, (Color){ 40, 20, 80, 255 });
    ImageDrawCircle(&img, W/2, 140, 70, (Color){ 255, 220, 120, 255 });
    for (int i = 0; i < 7; i++) ImageDrawRectangle(&img, 0, 150 + i * 14, W, 5, (Color){ 40, 20, 80, 255 });
    for (int i = 0; i < 10; i++) ImageDrawLine(&img, W/2, 240, i * W / 9, H, (Color){ 120, 240, 255, 255 });
    for (int i = 0; i < 5; i++) ImageDrawLine(&img, 0, 250 + i * i * 5, W, 250 + i * i * 5, (Color){ 120, 240, 255, 255 });
    ImageDrawRectangleLines(&img, (Rectangle){ 8, 8, W - 16, H - 16 }, 3, WHITE);
    Texture2D t = LoadTextureFromImage(img); UnloadImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

static RenderTexture2D LoadShadowRT(int w, int h) {
    RenderTexture2D t = { 0 };
    t.id = rlLoadFramebuffer();
    t.texture.width = w; t.texture.height = h;
    if (t.id > 0) {
        rlEnableFramebuffer(t.id);
        t.depth.id = rlLoadTextureDepth(w, h, false);
        t.depth.width = w; t.depth.height = h; t.depth.format = 19; t.depth.mipmaps = 1;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        rlFramebufferComplete(t.id);
        rlDisableFramebuffer();
    }
    return t;
}

// Gölge haritasını kaliteye göre (yeniden) kur
static void SetupShadow(void) {
    if (shadowRT.id) rlUnloadFramebuffer(shadowRT.id);       // bağlı derinlik dokusunu da siler
    int res = QUALITY_SHADOW[cfg.quality], pcf = QUALITY_PCF[cfg.quality];
    shadowRT = LoadShadowRT(res, res);
    SetShaderValue(lit, locShadowRes, &res, SHADER_UNIFORM_INT);
    SetShaderValue(lit, locPcf, &pcf, SHADER_UNIFORM_INT);
}

// ================================================================ ayarlar dosyası
static void WriteColor(FILE *f, const char *key, int v, const char *def) {
    if (v < 0) fprintf(f, "%s=%s\n", key, def); else fprintf(f, "%s=#%06X\n", key, v);
}
static int ParseColor(const char *val) { return val[0] == '#' ? (int)strtol(val + 1, NULL, 16) : -1; }

static void SaveSettings(void) {
    FILE *f = fopen(cfgPath, "wb"); if (!f) return;
    fprintf(f, "# DeskPet ayarları. Uygulamadaki dişli, palet ve monitörden de değiştirilebilir.\n");
    fprintf(f, "# monitor: -1 = otomatik (2. monitör varsa orası), 0 = 1. monitör, 1 = 2. monitör...\n");
    fprintf(f, "monitor=%d\n", cfg.monitor);
    fprintf(f, "# kalite: yuksek | orta | dusuk   (dusuk: kenar yumuşatma kapalı, yeniden başlatınca)\n");
    fprintf(f, "kalite=%s\n", QUALITY_ID[cfg.quality]);
    fprintf(f, "# tema: gece | gunbatimi | okyanus\n");
    fprintf(f, "tema=%s\n", THEMES[cfg.theme].id);
    fprintf(f, "# muzik: spotify | ytmusic | apple | soundcloud | deezer\n");
    fprintf(f, "muzik=%s\n", SERVICES[cfg.music].id);
    fprintf(f, "# renkler: #RRGGBB ya da tema / orijinal\n");
    WriteColor(f, "duvar", cfg.wall, "tema");
    WriteColor(f, "robot", cfg.robot, "orijinal");
    WriteColor(f, "neon", cfg.neon, "tema");
    WriteColor(f, "lamba", cfg.lamp, "varsayilan");
    fprintf(f, "lamba_acik=%d\n", !cfg.lampOff);
    fprintf(f, "# kasa: gokkusagi | neon | kapali\n");
    fprintf(f, "kasa=%s\n", RGB_ID[cfg.rgb]);
    fprintf(f, "bitki=%d\n", cfg.plant);
    fprintf(f, "# Spotify'ı bağlamak için kendi Spotify uygulamanın Client ID'si (gizli değildir)\n");
    fprintf(f, "spotify_id=%s\n", cfg.spotifyId);
    fclose(f);
}
static void LoadSettings(void) {
    FILE *f = fopen(cfgPath, "rb"); if (!f) return;
    char line[256], key[64], val[128];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || sscanf(line, " %63[^= ] = %127s", key, val) != 2) continue;
        if (!strcmp(key, "monitor")) cfg.monitor = atoi(val);
        else if (!strcmp(key, "kalite")) { for (int i = 0; i < 3; i++) if (!strcmp(val, QUALITY_ID[i])) cfg.quality = i; }
        else if (!strcmp(key, "tema"))   { for (int i = 0; i < THEME_COUNT; i++) if (!strcmp(val, THEMES[i].id)) cfg.theme = i; }
        else if (!strcmp(key, "muzik"))  { for (int i = 0; i < SERVICE_COUNT; i++) if (!strcmp(val, SERVICES[i].id)) cfg.music = i; }
        else if (!strcmp(key, "duvar"))  cfg.wall = ParseColor(val);
        else if (!strcmp(key, "robot"))  cfg.robot = ParseColor(val);
        else if (!strcmp(key, "neon"))   cfg.neon = ParseColor(val);
        else if (!strcmp(key, "lamba"))  cfg.lamp = ParseColor(val);
        else if (!strcmp(key, "lamba_acik")) cfg.lampOff = !atoi(val);
        else if (!strcmp(key, "kasa"))   { for (int i = 0; i < 3; i++) if (!strcmp(val, RGB_ID[i])) cfg.rgb = i; }
        else if (!strcmp(key, "bitki"))  cfg.plant = atoi(val) < 0 ? 0 : atoi(val);
        else if (!strcmp(key, "spotify_id")) snprintf(cfg.spotifyId, sizeof cfg.spotifyId, "%.99s", val);
    }
    fclose(f);
}

static void PlaceOnMonitor(int m) {
    int n = GetMonitorCount();
    if (m < 0) m = n > 1 ? 1 : 0;
    if (m >= n) m = 0;
    curMonitor = m;
    Vector2 mp = GetMonitorPosition(m);
    SetWindowPosition((int)mp.x, (int)mp.y);
    SetWindowSize(GetMonitorWidth(m), GetMonitorHeight(m));
}

// ================================================================ animasyon
static int FindAnim(const char *name) {
    for (int i = 0; i < animCount; i++) if (strstr(anims[i].name, name)) return i;
    return 0;
}
static int BaseAnim(void) { return state == ST_MUSIC ? A_DANCE : A_IDLE; }

static void PlayAnim(int a, bool loop) {
    memcpy(fromPose, pose, robot.boneCount * sizeof *pose);    // mevcut pozdan yumuşak geçiş
    blendT = 0; curAnim = a; curLoop = loop; animTime = 0; qn = 0;
}
static void QueueAnim(int a, bool loop) { if (qn < 4) { queue[qn] = a; queueLoop[qn] = loop; qn++; } }

// raylib 5.5'in CPU skinning'i normalleri kemik matrisinin tamamıyla (öteleme dahil)
// dönüştürüyor; poz dinlenme pozundan uzaklaştıkça normaller bozuluyor ve robot soluk
// görünüyordu. Normalleri yalnızca kemiklerin dönme kısmıyla yeniden hesapla.
static void FixSkinnedNormals(Model m) {
    for (int k = 0; k < m.meshCount; k++) {
        Mesh *me = &m.meshes[k];
        if (!me->boneWeights || !me->boneIds || !me->normals || !me->animNormals || !me->boneMatrices) continue;
        for (int v = 0; v < me->vertexCount; v++) {
            Vector3 n0 = { me->normals[v*3], me->normals[v*3+1], me->normals[v*3+2] }, acc = { 0 };
            for (int j = 0; j < 4; j++) {
                float w = me->boneWeights[v*4 + j];
                int b = me->boneIds[v*4 + j];
                if (w == 0.0f || b >= me->boneCount) continue;
                Matrix r = me->boneMatrices[b]; r.m12 = r.m13 = r.m14 = 0;     // yalnızca dönme
                acc = Vector3Add(acc, Vector3Scale(Vector3Transform(n0, r), w));
            }
            acc = Vector3Normalize(acc);
            me->animNormals[v*3] = acc.x; me->animNormals[v*3+1] = acc.y; me->animNormals[v*3+2] = acc.z;
        }
        rlUpdateVertexBuffer(me->vboId[2], me->animNormals, me->vertexCount * 3 * sizeof(float), 0);   // 2: normal tamponu
    }
}

// look: kafanın bakacağı dünya noktası (NULL: düz bak)
static void UpdateRobot(float dt, const Vector3 *look) {
    ModelAnimation *A = &anims[curAnim];
    animTime += dt;
    float fp = animTime * 60.0f;               // kesirli kare: kareler arası yumuşatılır
    if (curLoop) {
        if (fp >= A->frameCount) { animTime = fmodf(animTime, A->frameCount / 60.0f); fp = animTime * 60.0f; }
    } else if (fp >= A->frameCount - 1) {
        if (qn > 0) {
            int a = queue[0]; bool l = queueLoop[0];
            int savedQ[4]; bool savedL[4]; int n = qn - 1;
            memcpy(savedQ, queue + 1, n * sizeof(int)); memcpy(savedL, queueLoop + 1, n * sizeof(bool));
            PlayAnim(a, l);
            memcpy(queue, savedQ, n * sizeof(int)); memcpy(queueLoop, savedL, n * sizeof(bool)); qn = n;
            A = &anims[curAnim]; fp = 0;
        } else fp = (float)(A->frameCount - 1);    // son karede kal
    }
    int f0 = (int)fp; if (f0 > A->frameCount - 1) f0 = A->frameCount - 1;
    int f1 = f0 + 1 < A->frameCount ? f0 + 1 : (curLoop ? 0 : f0);
    float fr = ClampF(fp - (float)f0, 0, 1);

    // iki animasyon arasında 0.25 sn karışım (slerp)
    blendT = fminf(blendT + dt / 0.25f, 1.0f);
    float w = blendT * blendT * (3 - 2 * blendT);
    Transform *P0 = A->framePoses[f0], *P1 = A->framePoses[f1];
    for (int b = 0; b < robot.boneCount; b++) {
        Vector3 tr = Vector3Lerp(P0[b].translation, P1[b].translation, fr);
        Quaternion rq = QuaternionSlerp(P0[b].rotation, P1[b].rotation, fr);
        Vector3 sc = Vector3Lerp(P0[b].scale, P1[b].scale, fr);
        pose[b].translation = Vector3Lerp(fromPose[b].translation, tr, w);
        pose[b].rotation    = QuaternionSlerp(fromPose[b].rotation, rq, w);
        pose[b].scale       = Vector3Lerp(fromPose[b].scale, sc, w);
    }

    // gövde yönü
    float yawTarget = state == ST_LAUNCHING || state == ST_SLEEP ? 48.0f : 12.0f;
    robotYaw += (yawTarget - robotYaw) * (1 - expf(-4 * dt));
    robot.transform = MatrixMultiply(MatrixRotateY(robotYaw * DEG2RAD), MatrixTranslate(ROBOT_POS.x, ROBOT_POS.y, ROBOT_POS.z));

    // kafa hedefe baksın
    if (headBone >= 0) {
        Vector3 hw = Vector3Transform(pose[headBone].translation, robot.transform);
        float ty = 0, tp = 0;
        if (look) {
            Vector3 d = Vector3Subtract(*look, hw);
            ty = ClampF(atan2f(d.x, d.z) - robotYaw * DEG2RAD, -0.6f, 0.6f);
            tp = ClampF(-atan2f(d.y, sqrtf(d.x*d.x + d.z*d.z)), -0.3f, 0.35f);
        }
        float k = 1 - expf(-6 * dt);
        lookYaw += (ty - lookYaw) * k; lookPitch += (tp - lookPitch) * k;
        Quaternion lq = QuaternionFromEuler(lookPitch, lookYaw, 0);
        pose[headBone].rotation = QuaternionMultiply(lq, pose[headBone].rotation);

        // kafa kemiği dünya matrisi (kulaklık soketi)
        Quaternion delta = QuaternionMultiply(pose[headBone].rotation, QuaternionInvert(robot.bindPose[headBone].rotation));
        headM = MatrixMultiply(QuaternionToMatrix(delta), MatrixTranslate(pose[headBone].translation.x, pose[headBone].translation.y, pose[headBone].translation.z));
        headM = MatrixMultiply(headM, robot.transform);
        headCenter = Vector3Transform(HEAD_OFS, headM);
    }

    static Transform *pp; pp = pose;
    ModelAnimation tmp = *A; tmp.frameCount = 1; tmp.framePoses = &pp;
    UpdateModelAnimation(robot, tmp, 0);
    FixSkinnedNormals(robot);
}

// ================================================================ oyun listesi + uygulama dolabı
static void SaveList(const Game *arr, int n, const char *file) {
    FILE *f = fopen(file, "wb"); if (!f) return;
    for (int i = 0; i < n; i++) fprintf(f, "%s\n", arr[i].path);
    fclose(f);
}
static bool AddEntry(Game *arr, int *n, int max, const char *file, const char *path, bool save, const char *fullMsg) {
    if (*n >= max) { Toast(fullMsg); return false; }
    for (int i = 0; i < *n; i++) if (!strcmp(arr[i].path, path)) { Toast("Bu zaten ekli"); return false; }
    Game *g = &arr[*n];
    memset(g, 0, sizeof *g);
    snprintf(g->path, sizeof g->path, "%s", path);
    snprintf(g->name, sizeof g->name, "%s", GetFileNameWithoutExt(path));
    g->steamId = plat_steam_appid_of(path);
    int w, h; unsigned char *px = plat_icon_rgba(path, &w, &h);
    if (px) {
        Image img = { px, w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        g->icon = LoadTextureFromImage(img); SetTextureFilter(g->icon, TEXTURE_FILTER_BILINEAR);
        g->hasIcon = true; free(px);
    }
    (*n)++;
    if (save) SaveList(arr, *n, file);
    return true;
}
static void RemoveEntry(Game *arr, int *n, int i, const char *file) {
    if (arr[i].hasIcon) UnloadTexture(arr[i].icon);
    for (int j = i; j < *n - 1; j++) arr[j] = arr[j + 1];
    (*n)--; SaveList(arr, *n, file);
}
static void LoadListFrom(Game *arr, int *n, int max, const char *file, const char *from) {
    FILE *f = fopen(from, "rb"); if (!f) return;
    char line[1100];
    while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; if (line[0]) AddEntry(arr, n, max, file, line, false, ""); }
    fclose(f);
}
static bool AddGame(const char *p, bool save) { return AddEntry(games, &gameCount, MAX_GAMES, savePath, p, save, "Envanter dolu (en fazla 10 oyun)"); }
static bool AddApp(const char *p, bool save)  { return AddEntry(apps, &appCount, MAX_APPS, appsPath, p, save, "Dolap dolu (en fazla 12 uygulama)"); }

// ================================================================ uyku / başlatma
static void EnterSleep(void) {
    if (state != ST_SLEEP && state != ST_LAUNCHING) wakeState = hpOn ? (state == ST_MUSIC ? ST_MUSIC : ST_LISTENING) : ST_IDLE;
    if (state != ST_LAUNCHING) { PlayAnim(A_SIT, false); }
    SetState(ST_SLEEP);
    for (int i = 0; i < MAX_NOTES; i++) notes[i].life = 0;
    sleepFocused = IsWindowFocused();
    panel = PANEL_NONE; zoomed = false; zoomT = 0; inFocus = IN_NONE;
    plat_power_save(1);
}
static void Wake(void) {
    plat_power_save(0);
    if (runProc) { plat_proc_close(runProc); runProc = NULL; }
    runSteam = 0;
    SetState(wakeState);
    PlayAnim(A_STAND, false); QueueAnim(A_WAVE, false); QueueAnim(BaseAnim(), true);
    Toast("Tekrar hoş geldin!");
}
static void LaunchGame(int i) {
    void *proc = NULL;
    if (!plat_launch(games[i].path, &proc)) { Toast("Oyun açılamadı — dosya yerinde mi?"); PlayAnim(A_NO, false); QueueAnim(BaseAnim(), true); return; }
    if (runProc) plat_proc_close(runProc);
    runProc = proc; launchTime = GetTime();
    runSteam = games[i].steamId; steamSeen = false;
    snprintf(runName, sizeof runName, "%s", games[i].name);
    wakeState = hpOn ? (state == ST_MUSIC ? ST_MUSIC : ST_LISTENING) : ST_IDLE;
    zoomed = false; inFocus = IN_NONE; panel = PANEL_NONE;
    SetState(ST_LAUNCHING);
    PlayAnim(A_JUMP, false); QueueAnim(A_SIT, false);
    char b[160]; snprintf(b, sizeof b, "%s açılıyor — iyi oyunlar!", games[i].name); Toast(b);
}
static void LaunchApp(int i) {
    void *proc = NULL;
    if (!plat_launch(apps[i].path, &proc)) { Toast("Uygulama açılamadı — dosya yerinde mi?"); return; }
    if (proc) plat_proc_close(proc);
    char b[160]; snprintf(b, sizeof b, "%s açılıyor", apps[i].name); Toast(b);
    if (state == ST_IDLE || state == ST_LISTENING) { PlayAnim(A_THUMBS, false); QueueAnim(BaseAnim(), true); }
}

// ================================================================ müzik işlemleri
static bool SpotifyApi(void) { return cfg.music == SV_SPOTIFY && music_spotify_connected(); }

static void MusicPlayPause(double t) {
    if (SpotifyApi()) music_spotify_cmd(0, state == ST_MUSIC);
    else {
        if (cfg.music == SV_SPOTIFY && spState < 0) { plat_open_uri("spotify:"); Toast("Spotify açılıyor — açılınca Oynat'a tekrar bas"); nextSpotify = t + 2; return; }
        plat_media_key(0);
    }
    spIgnoreUntil = t + 1.5; nextSpotify = spIgnoreUntil;     // Spotify başlığı güncellenene kadar bekle
    nextNowPoll = t + 0.8;
    if (state == ST_MUSIC) { SetState(ST_LISTENING); PlayAnim(BaseAnim(), true); }
    else if (hpOn) { SetState(ST_MUSIC); PlayAnim(A_DANCE, true); }
}
static void MusicSkip(int which, double t) {
    if (SpotifyApi()) music_spotify_cmd(which, 0);
    else if (cfg.music == SV_SPOTIFY && spState < 0) { MusicPlayPause(t); return; }
    else plat_media_key(which);
    nextSpotify = t + 0.8; nextNowPoll = t + 0.9;
}

static void ClearResults(void) {
    for (int i = 0; i < MUSIC_MAX; i++) if (resHas[i]) { UnloadTexture(resTex[i]); UnloadImage(resImg[i]); resHas[i] = false; }
    resCount = 0; resScroll = 0; resPlaying = -1;
}
static int resSvc = 0;
static void MusicSearchFor(const char *q) {
    ClearResults();
    resGen++; resState = RES_LOADING; resT0 = GetTime(); resSvc = cfg.music;
    snprintf(resQuery, sizeof resQuery, "%s", q);
    music_search(cfg.music, q, resGen);
}
static void MusicSearch(void) {
    if (!searchBuf[0]) { plat_open_uri(SERVICES[cfg.music].open); return; }
    MusicSearchFor(searchBuf);
}
static void PickResult(int i) {
    if (i < 0 || i >= resCount) return;
    resPlaying = i;
    picked = res[i]; pickedSvc = resSvc;
    if (pickedHas) UnloadTexture(pickedTex);
    pickedHas = false;
    if (resHas[i]) { pickedTex = LoadTextureFromImage(resImg[i]); SetTextureFilter(pickedTex, TEXTURE_FILTER_BILINEAR); pickedHas = true; }
    music_play(resSvc, &res[i]);
    char b[200]; snprintf(b, sizeof b, "%s açılıyor…", res[i].title); Toast(b);
}
static Texture2D TexFromRGBA(unsigned char *px, int w, int h, Image *keep) {
    Image img = { px, w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    Texture2D t = LoadTextureFromImage(img);
    GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    if (keep) *keep = ImageCopy(img);
    return t;
}
static void StartSpotifyConnect(void) {
    char id[100]; int k = 0;
    for (const char *p = clientBuf; *p && k < 99; p++) if (*p != ' ' && *p != '\t') id[k++] = *p;
    id[k] = 0;
    if (strlen(id) < 20) { Toast("Önce Client ID'yi yapıştır (Ctrl+V)"); return; }
    snprintf(cfg.spotifyId, sizeof cfg.spotifyId, "%s", id);
    SaveSettings();
    music_set_client_id(cfg.spotifyId);
    music_spotify_connect();
    Toast("Tarayıcıda Spotify iznini onayla");
}

// arka plandaki müzik işlerinin sonuçları
static void PollMusic(double t) {
    MEvent *e;
    while ((e = music_next_event())) {
        switch (e->type) {
        case MEV_RESULTS:
            if (e->gen == resGen) {
                ClearResults();
                resCount = e->count;
                memcpy(res, e->tracks, sizeof(MTrack) * e->count);
                resState = e->count ? RES_SHOWN : RES_EMPTY;
            }
            break;
        case MEV_ART: {
            int i = e->index;
            if (e->gen == resGen && i < resCount && !resHas[i] && e->rgba) {
                resTex[i] = TexFromRGBA(e->rgba, e->w, e->h, &resImg[i]);
                resHas[i] = true;
                if (resPlaying == i && !pickedHas && pickedSvc == resSvc) {
                    pickedTex = LoadTextureFromImage(resImg[i]); SetTextureFilter(pickedTex, TEXTURE_FILTER_BILINEAR); pickedHas = true;
                }
            }
        } break;
        case MEV_ERROR:
            if (e->gen == resGen) { resState = RES_ERROR; snprintf(resMsg, sizeof resMsg, "%s", e->msg); }
            break;
        case MEV_PLAYED:
            Toast(e->msg);
            if (e->ok == 1 && hpOn && state != ST_LAUNCHING && state != ST_SLEEP) {
                if (state != ST_MUSIC) { SetState(ST_MUSIC); PlayAnim(A_DANCE, true); }
                spIgnoreUntil = t + 4;
                nextNowPoll = t + 1.2;
            }
            break;
        case MEV_AUTH:
            Toast(e->msg);
            if (e->ok) {
                monSetup = false; inFocus = IN_SEARCH; nextNowPoll = 0;
                if (cfg.music == SV_SPOTIFY && resQuery[0] && resState != RES_NONE) MusicSearchFor(resQuery);   // artık Spotify sonuçları
            }
            break;
        case MEV_NOW:
            if (e->ok) {
                spNowAt = t; spNowPlaying = e->playing; spNow = e->now; spNowProg = e->progressMs;
                if (e->rgba) {
                    if (spNowHas) UnloadTexture(spNowTex);
                    spNowTex = TexFromRGBA(e->rgba, e->w, e->h, NULL); spNowHas = true;
                }
            }
            break;
        }
        music_free_event(e);
    }
}

// ================================================================ çizim: sahne
static void DrawHeadphones(bool shadowPass) {
    Matrix H = MatrixMultiply(QuaternionToMatrix(hpRot), MatrixTranslate(hpPos.x, hpPos.y, hpPos.z));
    float R = BAND_R;
    Color body = (Color){ 34, 34, 42, 255 }, pad = (Color){ 70, 70, 84, 255 };
    Part(mBand, MatrixMultiply(MatrixScale(R, BAND_RY, 2.2f), H), body, texWhite, 0, (Vector2){1,1});
    float t = (float)GetTime();
    Color led = state == ST_MUSIC && hpOn ? Hue(t * 90, 0.8f, 1) : NeonCol();
    for (int s = -1; s <= 1; s += 2) {
        // kulak kabı: x ekseni boyunca silindir
        Matrix cup = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.5f, 0), MatrixScale(0.4f, 0.34f, 0.4f)), MatrixRotateZ(PI/2)), MatrixTranslate(s * (R + 0.05f), -0.05f, 0));
        Part(mCyl, MatrixMultiply(cup, H), body, texWhite, 0, (Vector2){1,1});
        Matrix padM = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.5f, 0), MatrixScale(0.34f, 0.12f, 0.34f)), MatrixRotateZ(PI/2)), MatrixTranslate(s * (R - 0.17f), -0.05f, 0));
        Part(mCyl, MatrixMultiply(padM, H), pad, texWhite, 0, (Vector2){1,1});
        if (!shadowPass) {
            Matrix ledM = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.5f, 0), MatrixScale(0.26f, 0.03f, 0.26f)), MatrixRotateZ(PI/2)), MatrixTranslate(s * (R + 0.23f), -0.05f, 0));
            Part(mCyl, MatrixMultiply(ledM, H), led, texWhite, 1, (Vector2){1,1});
        }
    }
}

// Duvardaki ressam paleti: boyalar o anki duvar / robot / neon rengini gösterir
static void DrawPalette(bool shadowPass) {
    Vector3 c = PALETTE_POS;
    Matrix disc = MatrixMultiply(MatrixMultiply(MatrixScale(0.62f, 0.05f, 0.46f), MatrixRotateX(PI/2)), MatrixTranslate(c.x, c.y, c.z));
    Part(mCyl, disc, (Color){ 214, 170, 118, 255 }, texWhite, 0, (Vector2){1,1});
    if (shadowPass) return;
    // başparmak deliği
    Matrix hole = MatrixMultiply(MatrixMultiply(MatrixScale(0.09f, 0.06f, 0.09f), MatrixRotateX(PI/2)), MatrixTranslate(c.x - 0.36f, c.y - 0.12f, c.z + 0.001f));
    Part(mCyl, hole, (Color){ 40, 30, 26, 255 }, texWhite, 0, (Vector2){1,1});
    Color paint[6] = { WallCol(), RobotCol(), NeonCol(), { 245, 245, 240, 255 }, { 70, 130, 230, 255 }, { 250, 210, 60, 255 } };
    for (int i = 0; i < 6; i++) {
        float a = -0.35f + i * 0.5f;
        Vector3 p = { c.x + 0.1f + cosf(a) * 0.36f, c.y + sinf(a) * 0.27f, c.z + 0.06f };
        Part(mSphere, TRS(p, (Vector3){0}, (Vector3){ 0.085f, 0.085f, 0.04f }), paint[i], texWhite, i == 2 ? 0.6f : 0, (Vector2){1,1});
    }
    // fırça
    Box((Vector3){ c.x - 0.05f, c.y - 0.05f, c.z + 0.12f }, (Vector3){ 0.035f, 0.75f, 0.035f }, (Color){ 120, 80, 50, 255 });
    Box((Vector3){ c.x - 0.05f, c.y + 0.36f, c.z + 0.12f }, (Vector3){ 0.05f, 0.1f, 0.05f }, RobotCol());
}

// Uygulama duvar dolabı: duvara asılı, iki kapaklı; açıkken raflarda uygulama ikonları
static void DrawCabinet(bool shadowPass) {
    Color wood = { 96, 66, 52, 255 }, woodL = { 128, 92, 70, 255 }, inside = { 58, 42, 36, 255 }, iron = { 50, 50, 60, 255 };
    float w = CAB_SIZE.x, h = CAB_SIZE.y, d = CAB_SIZE.z, x = CAB_POS.x, y0 = CAB_POS.y, z = CAB_POS.z;
    float zf = z + d / 2, inner = h - 0.16f, shelfY = y0 + 0.08f + inner / 2;
    Box((Vector3){ x, y0 + h / 2, z - d / 2 + 0.04f }, (Vector3){ w, h, 0.08f }, inside);              // arka
    Box((Vector3){ x - w / 2 + 0.04f, y0 + h / 2, z }, (Vector3){ 0.08f, h, d }, wood);                // yanlar
    Box((Vector3){ x + w / 2 - 0.04f, y0 + h / 2, z }, (Vector3){ 0.08f, h, d }, wood);
    Box((Vector3){ x, y0 + h - 0.04f, z }, (Vector3){ w, 0.08f, d }, wood);                            // üst
    Box((Vector3){ x, y0 + 0.04f, z }, (Vector3){ w, 0.08f, d }, wood);                                // alt
    Box((Vector3){ x, y0 + h + 0.05f, z + 0.02f }, (Vector3){ w + 0.12f, 0.1f, d + 0.08f }, woodL);    // taç
    Box((Vector3){ x, y0 - 0.03f, z + 0.02f }, (Vector3){ w + 0.08f, 0.06f, d + 0.06f }, woodL);       // alt pervaz
    Box((Vector3){ x, shelfY, z }, (Vector3){ w - 0.16f, 0.05f, d - 0.1f }, woodL);                    // raf
    for (int s = -1; s <= 1; s += 2) {                                                                // duvar konsolları
        Box((Vector3){ x + s * (w / 2 - 0.3f), y0 - 0.3f, WALL_Z + 0.04f }, (Vector3){ 0.07f, 0.55f, 0.06f }, iron);
        Box((Vector3){ x + s * (w / 2 - 0.3f), y0 - 0.07f, z - 0.02f }, (Vector3){ 0.07f, 0.06f, d - 0.12f }, iron);
    }
    if (!shadowPass && doorA > 0.03f) {
        // iç ışık + raflardaki uygulamalar (5'erli iki sıra)
        Glow((Vector3){ x, y0 + h - 0.11f, z + 0.15f }, (Vector3){ w - 0.3f, 0.03f, 0.05f }, (Color){ 255, 220, 160, 255 });
        for (int i = 0; i < appCount && i < 10; i++) {
            int row = i / 5, col = i % 5;
            float base = row == 0 ? shelfY + 0.03f : y0 + 0.08f;
            Vector3 c = { x - w / 2 + 0.27f + col * 0.34f, base + 0.34f, z + 0.05f };
            if (apps[i].hasIcon) Part(mPlane, TRS(c, (Vector3){ 90, 0, 0 }, (Vector3){ 0.28f, 1, 0.28f }), WHITE, apps[i].icon, 0.5f, (Vector2){1,1});
            else Box(c, (Vector3){ 0.22f, 0.28f, 0.18f }, Hue(i * 53.0f, 0.5f, 0.9f));
        }
    }
    // kapaklar: dış kenarlardaki menteşelerden kameraya doğru açılır
    float ang = doorA * 105.0f * DEG2RAD, dw = w / 2 - 0.02f, dh = h - 0.08f, yc = y0 + h / 2;
    for (int sd = -1; sd <= 1; sd += 2) {
        Matrix hinge = MatrixMultiply(MatrixRotateY(sd * ang), MatrixTranslate(x + sd * w / 2, yc, zf + 0.03f));
        Matrix door = MatrixMultiply(MatrixMultiply(MatrixScale(dw, dh, 0.06f), MatrixTranslate(-sd * dw / 2, 0, 0)), hinge);
        Part(mCube, door, wood, texWhite, 0, (Vector2){1,1});
        if (!shadowPass) {
            Matrix inset = MatrixMultiply(MatrixMultiply(MatrixScale(dw - 0.2f, dh - 0.24f, 0.02f), MatrixTranslate(-sd * dw / 2, 0, 0.04f)), hinge);
            Part(mCube, inset, woodL, texWhite, 0, (Vector2){1,1});
            Ball(Vector3Transform((Vector3){ -sd * (dw - 0.14f), -0.55f, 0.07f }, hinge), 0.055f, (Color){ 220, 180, 90, 255 });
        }
    }
}

// Raftaki küre: normalde süs, tıklayınca dönen disko topu
static void DrawDisco(bool shadowPass, double t) {
    if (!disco || shadowPass) { Ball(DISCO_POS, 0.28f, (Color){ 225, 228, 236, 255 }); return; }
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(0.3f, 0.3f, 0.3f), MatrixRotateY((float)t * 1.6f)), MatrixTranslate(DISCO_POS.x, DISCO_POS.y, DISCO_POS.z));
    Part(mSphere, m, ColorLerp(WHITE, DiscoCol(t, 0), 0.35f), texDisco, 0.45f, (Vector2){1,1});
}

// Bitki: sulandıkça büyür, 5. ve 10. sulamada çiçek açar
static void DrawPlant(void) {
    float g = 1 + 0.035f * (cfg.plant < 14 ? cfg.plant : 14), top = PLANT_POS.y + 0.42f;
    Cyl(PLANT_POS, 0.24f, 0.42f, (Color){ 196, 104, 72, 255 });
    Vector3 P = { PLANT_POS.x, top, PLANT_POS.z };
    Ball(Vector3Add(P, (Vector3){ 0, 0.15f * g, 0 }), 0.3f * g, (Color){ 80, 170, 90, 255 });
    Ball(Vector3Add(P, (Vector3){ -0.18f * g, 0.4f * g, 0.05f }), 0.22f * g, (Color){ 96, 190, 100, 255 });
    Ball(Vector3Add(P, (Vector3){ 0.18f * g, 0.38f * g, -0.05f }), 0.2f * g, (Color){ 70, 150, 80, 255 });
    if (cfg.plant >= 8) Ball(Vector3Add(P, (Vector3){ 0.02f, 0.6f * g, -0.08f }), 0.17f * g, (Color){ 88, 178, 96, 255 });
    if (cfg.plant >= 5) {
        Vector3 f = Vector3Add(P, (Vector3){ 0.08f * g, 0.7f * g, 0.14f });
        Ball(f, 0.1f, (Color){ 255, 120, 170, 255 }); Ball(Vector3Add(f, (Vector3){ 0, 0, 0.07f }), 0.045f, (Color){ 255, 220, 80, 255 });
    }
    if (cfg.plant >= 10) {
        Vector3 f = Vector3Add(P, (Vector3){ -0.24f * g, 0.58f * g, 0.16f });
        Ball(f, 0.09f, (Color){ 170, 120, 255, 255 }); Ball(Vector3Add(f, (Vector3){ 0, 0, 0.06f }), 0.04f, (Color){ 255, 220, 80, 255 });
    }
}

static Color RgbCol(double t, float k) { return cfg.rgb == 1 ? NeonCol() : disco ? DiscoCol(t, k) : Hue((float)t * 50 + k, 0.8f, 1); }

static void DrawRoom(bool shadowPass, double t) {
    Color wood = { 120, 82, 58, 255 }, woodD = { 84, 58, 44, 255 }, metal = { 52, 54, 68, 255 };
    if (!shadowPass) {
        Part(mPlane, TRS((Vector3){0, 0, 2}, (Vector3){0}, (Vector3){34, 1, 14}), WHITE, texFloor, 0, (Vector2){8, 3.3f});
        Part(mPlane, TRS((Vector3){0, 7, WALL_Z}, (Vector3){90, 0, 0}, (Vector3){34, 1, 14}), WallCol(), texWall, 0, (Vector2){8, 3.3f});
        Box((Vector3){0, 0.12f, WALL_Z + 0.04f}, (Vector3){34, 0.24f, 0.08f}, ColorBrightness(WallCol(), -0.4f));   // süpürgelik
        // halı
        Part(mCyl, TRS((Vector3){ROBOT_POS.x, 0, ROBOT_POS.z}, (Vector3){0}, (Vector3){2.9f, 0.02f, 2.9f}), (Color){ 52, 120, 130, 255 }, texWhite, 0, (Vector2){1,1});
        Part(mCyl, TRS((Vector3){ROBOT_POS.x, 0, ROBOT_POS.z}, (Vector3){0}, (Vector3){2.4f, 0.025f, 2.4f}), (Color){ 72, 160, 160, 255 }, texWhite, 0, (Vector2){1,1});
        // pencere
        Box((Vector3){-2.4f, 5.4f, WALL_Z + 0.06f}, (Vector3){3.8f, 2.8f, 0.12f}, (Color){ 30, 26, 44, 255 });
        Part(mPlane, TRS((Vector3){-2.4f, 5.4f, WALL_Z + 0.13f}, (Vector3){90, 0, 0}, (Vector3){3.5f, 1, 2.5f}), WHITE, texSky, 1, (Vector2){1,1});
        Box((Vector3){-2.4f, 5.4f, WALL_Z + 0.16f}, (Vector3){0.08f, 2.5f, 0.06f}, (Color){ 30, 26, 44, 255 });
        Box((Vector3){-2.4f, 5.4f, WALL_Z + 0.16f}, (Vector3){3.5f, 0.08f, 0.06f}, (Color){ 30, 26, 44, 255 });
        Box((Vector3){-2.4f, 3.95f, WALL_Z + 0.2f}, (Vector3){4.0f, 0.12f, 0.35f}, woodD);   // pervaz
        // poster
        Part(mPlane, TRS((Vector3){1.3f, 5.3f, WALL_Z + 0.03f}, (Vector3){90, 0, 0}, (Vector3){1.5f, 1, 2.05f}), WHITE, texPoster, 0, (Vector2){1,1});
        // neon şeritler
        float pulse = 0.85f + 0.15f * sinf((float)t * 1.3f);
        Glow((Vector3){0, 8.3f, WALL_Z + 0.06f}, (Vector3){34, 0.07f, 0.07f}, ColorBrightness(NeonCol(), pulse - 1));
        Glow((Vector3){4.9f, 6.02f, WALL_Z + 0.3f}, (Vector3){3.0f, 0.03f, 0.04f}, TH.neon2);
    }
    DrawPalette(shadowPass);
    DrawCabinet(shadowPass);
    // duvar rafı + kitaplar
    Box((Vector3){4.9f, 6.1f, WALL_Z + 0.25f}, (Vector3){3.3f, 0.12f, 0.5f}, wood);
    Color bk[] = { {200, 80, 90, 255}, {80, 140, 210, 255}, {230, 190, 90, 255}, {120, 200, 140, 255}, {170, 110, 210, 255} };
    float bx = 3.6f;
    for (int i = 0; i < 7; i++) {
        float h = 0.55f + 0.2f * Hash(i, 5), w = 0.16f + 0.06f * Hash(i, 6);
        Box((Vector3){bx, 6.16f + h/2, WALL_Z + 0.25f}, (Vector3){w, h, 0.4f}, bk[i % 5]);
        bx += w + 0.03f;
    }
    DrawDisco(shadowPass, t);

    // masa
    Box((Vector3){DESK_POS.x, 2.3f, DESK_POS.z}, (Vector3){5.0f, 0.16f, 2.2f}, wood);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        Box((Vector3){DESK_POS.x + sx * 2.3f, 1.11f, DESK_POS.z + sz * 0.95f}, (Vector3){0.14f, 2.22f, 0.14f}, woodD);
    // monitör
    Box((Vector3){MON_CENTER.x, 2.41f, MON_CENTER.z}, (Vector3){1.0f, 0.06f, 0.6f}, metal);
    Cyl((Vector3){MON_CENTER.x, 2.4f, MON_CENTER.z - 0.05f}, 0.09f, 0.8f, metal);
    Box(MON_CENTER, MON_SIZE, (Color){ 30, 32, 42, 255 });
    if (!shadowPass)
        Part(mPlane, TRS((Vector3){MON_CENTER.x, MON_CENTER.y, MON_CENTER.z + MON_SIZE.z/2 + 0.005f}, (Vector3){90, 0, 0}, (Vector3){MON_SIZE.x - 0.16f, 1, MON_SIZE.y - 0.16f}), WHITE, screenRT.texture, 1, (Vector2){1,-1});   // RT dikeyde ters saklanır
    // klavye (RGB alt ışık) + fare
    Box((Vector3){DESK_POS.x - 0.1f, 2.42f, 0.05f}, (Vector3){2.1f, 0.07f, 0.65f}, (Color){ 26, 26, 32, 255 });
    if (!shadowPass && cfg.rgb != 2)
        for (int i = 0; i < 8; i++)
            Glow((Vector3){DESK_POS.x - 1.1f + 0.26f * i + 0.13f, 2.385f, 0.39f}, (Vector3){0.26f, 0.02f, 0.02f}, RgbCol(t * 1.2, i * 40.0f));
    Box((Vector3){DESK_POS.x + 1.5f, 2.41f, 0.1f}, (Vector3){0.25f, 0.06f, 0.4f}, (Color){ 26, 26, 32, 255 });
    // bitki
    DrawPlant();
    // kasa (ön yüzde RGB fanlar)
    Box((Vector3){7.0f, 1.0f, -0.9f}, (Vector3){0.95f, 2.0f, 1.9f}, (Color){ 22, 22, 30, 255 });
    if (!shadowPass) {
        Box((Vector3){7.0f, 1.0f, 0.06f}, (Vector3){0.85f, 1.9f, 0.02f}, (Color){ 40, 44, 60, 255 });
        for (int i = 0; i < 3; i++) {
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(0.25f, 0.02f, 0.25f), MatrixRotateX(PI/2)), MatrixTranslate(7.0f, 0.45f + i * 0.55f, 0.08f));
            if (cfg.rgb == 2) Part(mCyl, m, (Color){ 46, 48, 60, 255 }, texWhite, 0, (Vector2){1,1});
            else Part(mCyl, m, RgbCol(t, i * 70.0f), texWhite, 1, (Vector2){1,1});
            Matrix in = MatrixMultiply(MatrixMultiply(MatrixScale(0.2f, 0.02f, 0.2f), MatrixRotateX(PI/2)), MatrixTranslate(7.0f, 0.45f + i * 0.55f, 0.1f));
            Part(mCyl, in, (Color){ 20, 20, 26, 255 }, texWhite, 0, (Vector2){1,1});
        }
    }
    // kulaklık standı
    Cyl(STAND_POS, 0.5f, 0.08f, metal);
    Cyl(STAND_POS, 0.06f, STAND_H, metal);
    Box((Vector3){STAND_POS.x, STAND_POS.y + STAND_H, STAND_POS.z}, (Vector3){0.5f, 0.08f, 0.22f}, metal);
    // lambader
    Cyl(LAMP_POS, 0.45f, 0.06f, metal);
    Cyl(LAMP_POS, 0.05f, 5.2f, metal);
    if (!shadowPass) {
        Matrix shade = TRS((Vector3){LAMP_POS.x, 5.0f, LAMP_POS.z}, (Vector3){0}, (Vector3){0.7f, 0.8f, 0.7f});
        if (cfg.lampOff) Part(mCone, shade, (Color){ 120, 112, 100, 255 }, texWhite, 0, (Vector2){1,1});
        else Part(mCone, shade, ColorLerp(LampCol(), WHITE, 0.08f), texWhite, 0.9f, (Vector2){1,1});
    }
}

// Zıplayan plaj topu
static void DrawBall(void) {
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(BALL_R, BALL_R, BALL_R), QuaternionToMatrix(ballRot)), MatrixTranslate(ballPos.x, ballPos.y, ballPos.z));
    Part(mSphere, m, WHITE, texBall, 0, (Vector2){1,1});
}

static void DrawScene(bool shadowPass, double t) {
    DrawRoom(shadowPass, t);
    SetUnlit(0); SetUV((Vector2){1, 1});
    DrawModel(robot, (Vector3){0}, 1.0f, WHITE);
    DrawHeadphones(shadowPass);
    DrawBall();
}

// ================================================================ metin yardımcıları
static void HText(Font f, const char *s, float x, float y, float size, Color c) { DrawTextEx(f, s, (Vector2){x, y}, size, 0, c); }
static void HTextC(Font f, const char *s, float cx, float y, float size, Color c) {
    Vector2 m = MeasureTextEx(f, s, size, 0); DrawTextEx(f, s, (Vector2){cx - m.x/2, y}, size, 0, c);
}

// "Sanatçı - Şarkı" -> şarkı + sanatçı
static void SplitSong(const char *title, char *song, char *artist, int cap) {
    const char *d = strstr(title, " - ");
    if (d) { snprintf(artist, cap, "%.*s", (int)(d - title), title); snprintf(song, cap, "%s", d + 3); }
    else   { snprintf(song, cap, "%s", title); artist[0] = 0; }
}

// ================================================================ monitördeki müzik uygulaması
// Koordinatlar monitörün mantıksal ekranında (640x360).
static Rectangle SvcRect(int i) {
    float w = 116, g = 6, x0 = (RT_W - (SERVICE_COUNT * w + (SERVICE_COUNT - 1) * g)) / 2;
    return (Rectangle){ x0 + i * (w + g), 12, w, 30 };
}
static const Rectangle SEARCH_R  = { 24, 54, 592, 46 };
static const Rectangle OPEN_R    = { 508, 296, 110, 34 };
static const Rectangle BACK_R    = {  22, 296, 110, 34 };
static const Rectangle RCLEAR_R  = { 540, 108, 76, 22 };
static const Rectangle S_DASH_R  = { 500, 52, 116, 28 }, S_COPY_R = { 500, 88, 116, 28 }, S_INPUT_R = { 24, 196, 592, 42 };
static const Rectangle S_GO_R    = { 446, 296, 172, 34 }, S_BACK_R = { 22, 296, 110, 34 };
static const Vector2 BTN_PREV = { 250, 313 }, BTN_PLAY = { 320, 313 }, BTN_NEXT = { 390, 313 };
#define RES_ROWS 5
static const Color INK = { 12, 12, 16, 255 };

enum { MH_NONE = -1, MH_SEARCH = 10, MH_PREV = 20, MH_PLAY, MH_NEXT, MH_OPEN = 30, MH_BACK, MH_CONNECT = 40, MH_RCLEAR,
       MH_RES0 = 50, MH_S_DASH = 70, MH_S_COPY, MH_S_INPUT, MH_S_GO, MH_S_BACK };

static Rectangle ResRow(int k) { return (Rectangle){ 24, 134 + k * 30.0f, 592, 28 }; }
static bool ConnectVisible(void) {
    return cfg.music == SV_SPOTIFY && (resState == RES_NONE || (resState == RES_SHOWN && !music_spotify_connected()));
}
static Rectangle ConnectRect(void) { return resState == RES_SHOWN ? (Rectangle){ 380, 108, 152, 22 } : (Rectangle){ 466, 110, 150, 24 }; }

static int MonHit(Vector2 p) {
    if (monSetup) {
        if (CheckCollisionPointRec(p, S_DASH_R))  return MH_S_DASH;
        if (CheckCollisionPointRec(p, S_COPY_R))  return MH_S_COPY;
        if (CheckCollisionPointRec(p, S_INPUT_R)) return MH_S_INPUT;
        if (CheckCollisionPointRec(p, S_GO_R))    return MH_S_GO;
        if (CheckCollisionPointRec(p, S_BACK_R))  return MH_S_BACK;
        return MH_NONE;
    }
    for (int i = 0; i < SERVICE_COUNT; i++) if (CheckCollisionPointRec(p, SvcRect(i))) return i;
    if (CheckCollisionPointRec(p, SEARCH_R)) return MH_SEARCH;
    if (ConnectVisible() && CheckCollisionPointRec(p, ConnectRect())) return MH_CONNECT;
    if (resState != RES_NONE && CheckCollisionPointRec(p, RCLEAR_R)) return MH_RCLEAR;
    if (resState == RES_SHOWN)
        for (int k = 0; k < RES_ROWS && resScroll + k < resCount; k++) if (CheckCollisionPointRec(p, ResRow(k))) return MH_RES0 + k;
    if (CheckCollisionPointCircle(p, BTN_PREV, 22)) return MH_PREV;
    if (CheckCollisionPointCircle(p, BTN_PLAY, 28)) return MH_PLAY;
    if (CheckCollisionPointCircle(p, BTN_NEXT, 22)) return MH_NEXT;
    if (CheckCollisionPointRec(p, OPEN_R)) return MH_OPEN;
    if (CheckCollisionPointRec(p, BACK_R)) return MH_BACK;
    return MH_NONE;
}

// Fare ışını monitör ekranına değiyorsa mantıksal koordinatları döndür
static bool MonitorUV(Ray r, Vector2 *out) {
    float zf = MON_CENTER.z + MON_SIZE.z / 2 + 0.005f;
    if (fabsf(r.direction.z) < 1e-5f) return false;
    float t = (zf - r.position.z) / r.direction.z;
    if (t <= 0) return false;
    Vector3 p = Vector3Add(r.position, Vector3Scale(r.direction, t));
    float w = MON_SIZE.x - 0.16f, h = MON_SIZE.y - 0.16f;
    float u = (p.x - (MON_CENTER.x - w / 2)) / w, v = ((MON_CENTER.y + h / 2) - p.y) / h;
    if (u < 0 || u > 1 || v < 0 || v > 1) return false;
    *out = (Vector2){ u * RT_W, v * RT_H };
    return true;
}

static void MonPill(Rectangle r, const char *s, Color fill, Color txt, float size) {
    DrawRectangleRounded(r, 1, 8, fill);
    HTextC(fontB, s, r.x + r.width / 2, r.y + (r.height - size) / 2 - 1, size, txt);
}
static void DrawCover(Rectangle r, const Texture2D *tx, bool has, Color col) {
    if (has && tx) { DrawTexturePro(*tx, (Rectangle){ 0, 0, (float)tx->width, (float)tx->height }, r, (Vector2){0}, 0, WHITE); return; }
    DrawRectangleRec(r, Fade(col, 0.28f));
    DrawEllipse((int)(r.x + r.width * 0.42f), (int)(r.y + r.height * 0.7f), r.width * 0.13f, r.height * 0.1f, Fade(WHITE, 0.75f));
    DrawRectangle((int)(r.x + r.width * 0.5f), (int)(r.y + r.height * 0.25f), (int)fmaxf(2, r.width * 0.05f), (int)(r.height * 0.45f), Fade(WHITE, 0.75f));
}
static void FmtTime(int ms, char *out, int cap) { int s = ms / 1000; snprintf(out, cap, "%d:%02d", s / 60, s % 60); }

static void DrawMediaIcon(int kind, Vector2 c, Color col) {
    if (kind == MH_PLAY) {
        if (state == ST_MUSIC) { DrawRectangle((int)c.x - 9, (int)c.y - 11, 6, 22, col); DrawRectangle((int)c.x + 3, (int)c.y - 11, 6, 22, col); }
        else Tri((Vector2){ c.x - 7, c.y - 12 }, (Vector2){ c.x - 7, c.y + 12 }, (Vector2){ c.x + 13, c.y }, col);
        return;
    }
    float s = kind == MH_NEXT ? 1 : -1;
    Tri((Vector2){ c.x - 11 * s, c.y - 9 }, (Vector2){ c.x - 11 * s, c.y + 9 }, (Vector2){ c.x - 1 * s, c.y }, col);
    Tri((Vector2){ c.x - 1 * s, c.y - 9 }, (Vector2){ c.x - 1 * s, c.y + 9 }, (Vector2){ c.x + 9 * s, c.y }, col);
    DrawRectangle((int)(c.x + (s > 0 ? 9 : -12)), (int)c.y - 9, 3, 18, col);
}

static void DrawTextBox(Rectangle r, const char *buf, const char *ph, bool focus, Color accent, double t) {
    DrawRectangleRounded(r, 0.5f, 10, Fade(WHITE, focus ? 0.96f : 0.82f));
    if (focus) DrawRectangleRoundedLinesEx(r, 0.5f, 10, 2.5f, accent);
    float tx = r.x + 16, maxW = r.width - 32 - (buf[0] ? 60 : 0), ty = r.y + (r.height - 24) / 2;
    if (buf[0]) {
        const char *s = buf;                               // uzun metinde sonu görünsün
        while (*s && MeasureTextEx(font, s, 24, 0).x > maxW) { s++; while ((*s & 0xC0) == 0x80) s++; }
        HText(font, s, tx, ty, 24, (Color){ 20, 20, 28, 255 });
        tx += MeasureTextEx(font, s, 24, 0).x;
        if (focus) HText(font, "Enter", r.x + r.width - 62, ty + 5, 16, Fade((Color){ 20, 20, 28, 255 }, 0.5f));
    } else {
        char fit[160]; FitText(font, ph, 22, maxW, fit, sizeof fit);
        HText(font, fit, tx, ty + 1, 22, Fade((Color){ 20, 20, 28, 255 }, 0.45f));
    }
    if (focus && fmod(t, 1.0) < 0.55) DrawRectangle((int)tx + 2, (int)ty - 1, 2, 28, (Color){ 20, 20, 28, 255 });
}

static void Spinner(Vector2 c, float r, Color col, double t) {
    float a = (float)fmod(t * 360.0, 360.0);
    DrawRing(c, r - 3, r, a, a + 260, 24, col);
}

// "Spotify'ı bağla" kurulum sayfası
static void DrawSetupPage(double t, int hot) {
    Color sp = SERVICES[SV_SPOTIFY].col;
    bool busy = music_auth_busy();
    HText(fontB, "Spotify'ı bağla", 24, 12, 28, WHITE);
    HText(font, "bir kerelik kurulum", 24 + MeasureTextEx(fontB, "Spotify'ı bağla", 28, 0).x + 14, 22, 16, Fade(WHITE, 0.5f));
    HText(font, "1. Geliştirici panelinde bir uygulama oluştur (Create app)", 24, 57, 17, WHITE);
    MonPill(S_DASH_R, "Paneli aç", hot == MH_S_DASH ? ColorBrightness(sp, 0.25f) : sp, INK, 16);
    const char *s2 = "2. Redirect URI olarak ekle:";
    HText(font, s2, 24, 93, 17, WHITE);
    HText(fontB, SPOTIFY_REDIRECT, 24 + MeasureTextEx(font, s2, 17, 0).x + 8, 93, 16, sp);
    MonPill(S_COPY_R, "Kopyala", Fade(WHITE, hot == MH_S_COPY ? 0.3f : 0.15f), WHITE, 16);
    HText(font, "3. \"Web API\"yi işaretle, kaydet; Settings'ten Client ID'yi kopyala", 24, 129, 17, WHITE);
    HText(font, "4. Client ID'yi buraya yapıştır (Ctrl+V), Bağlan'a bas, tarayıcıda izin ver", 24, 161, 17, WHITE);
    DrawTextBox(S_INPUT_R, clientBuf, "Client ID (32 karakter)", inFocus == IN_CLIENT, sp, t);
    char fit[200];
    const char *st = busy ? "Tarayıcıda Spotify iznini onayla — DeskPet bekliyor…"
                   : music_spotify_connected() ? "Spotify bağlı."
                   : "Doğrudan çalma Spotify Premium ister. Giriş anahtarı bu bilgisayarda şifreli saklanır.";
    FitText(font, st, 15, RT_W - 60, fit, sizeof fit);
    HTextC(font, fit, RT_W / 2.0f, 254, 15, Fade(WHITE, busy ? 0.9f : 0.6f));
    if (busy) Spinner((Vector2){ 320, 282 }, 9, sp, t);
    MonPill(S_BACK_R, "← Geri", Fade(WHITE, hot == MH_S_BACK ? 0.25f : 0.12f), WHITE, 16);
    if (busy) MonPill(S_GO_R, "İptal", Fade(WHITE, hot == MH_S_GO ? 0.3f : 0.18f), WHITE, 18);
    else MonPill(S_GO_R, "Bağlan", hot == MH_S_GO ? ColorBrightness(sp, 0.25f) : sp, INK, 18);
}

// Şu an çalan (ya da son seçilen) şarkı
static void DrawNowPlaying(double t, const Service *sv, int hot) {
    const char *label, *msg = NULL;
    char song[256] = "", artist[256] = "", fit[300];
    const Texture2D *cover = NULL; bool hasCover = false, bright = state == ST_MUSIC;
    float prog = -1; int posMs = 0, durMs = 0;
    bool api = SpotifyApi() && t - spNowAt < 8 && spNow.title[0];
    if (api) {
        snprintf(song, sizeof song, "%s", spNow.title); snprintf(artist, sizeof artist, "%s", spNow.artist);
        label = spNowPlaying ? "ŞİMDİ ÇALIYOR" : "DURAKLATILDI"; bright = spNowPlaying;
        cover = &spNowTex; hasCover = spNowHas;
        if (spNow.durationMs > 0) {
            durMs = spNow.durationMs;
            posMs = spNowProg + (spNowPlaying ? (int)((t - spNowAt) * 1000) : 0);
            if (posMs > durMs) posMs = durMs;
            prog = (float)posMs / durMs;
        }
    } else if (cfg.music == SV_SPOTIFY && spState == 1 && spTitle[0]) {
        SplitSong(spTitle, song, artist, sizeof song); label = "ŞİMDİ ÇALIYOR"; bright = true;
        if (pickedSvc == SV_SPOTIFY && strstr(spTitle, picked.title)) { cover = &pickedTex; hasCover = pickedHas; }
    } else if (pickedSvc == cfg.music && picked.title[0]) {
        snprintf(song, sizeof song, "%s", picked.title); snprintf(artist, sizeof artist, "%s", picked.artist);
        label = state == ST_MUSIC ? "ÇALIYOR" : "SON SEÇİLEN";
        cover = &pickedTex; hasCover = pickedHas;
    } else if (cfg.music == SV_SPOTIFY && spState == 0 && lastSong[0]) { SplitSong(lastSong, song, artist, sizeof song); label = "DURAKLATILDI"; }
    else if (cfg.music == SV_SPOTIFY && spState == 0) { label = "DURAKLATILDI"; msg = "Bir şarkı ara ya da Oynat'a bas"; }
    else if (cfg.music == SV_SPOTIFY) { label = "SPOTIFY KAPALI"; msg = "Bir şarkı ara ya da Oynat ile Spotify'ı başlat"; }
    else { label = state == ST_MUSIC ? "ÇALIYOR" : "HAZIR"; msg = "Yukarıdan bir şarkı ara, sonuca tıkla: hemen çalsın"; }

    if (song[0]) {
        DrawCover((Rectangle){ 34, 112, 124, 124 }, cover, hasCover, sv->col);
        float x = 176, w = RT_W - x - 24;
        HText(fontB, label, x, 116, 16, sv->col);
        FitText(fontB, song, 32, w, fit, sizeof fit);
        HText(fontB, fit, x, 138, 32, Fade(WHITE, bright ? 1 : 0.7f));
        if (artist[0]) { FitText(font, artist, 21, w, fit, sizeof fit); HText(font, fit, x, 178, 21, Fade(WHITE, 0.7f)); }
        if (prog >= 0) {
            DrawRectangleRounded((Rectangle){ x, 214, w, 5 }, 1, 4, Fade(WHITE, 0.15f));
            DrawRectangleRounded((Rectangle){ x, 214, w * prog, 5 }, 1, 4, sv->col);
            char a[16], b[16]; FmtTime(posMs, a, sizeof a); FmtTime(durMs, b, sizeof b);
            HText(font, a, x, 222, 13, Fade(WHITE, 0.55f));
            HText(font, b, x + w - MeasureTextEx(font, b, 13, 0).x, 222, 13, Fade(WHITE, 0.55f));
        }
    } else {
        HTextC(fontB, label, RT_W / 2.0f, 128, 18, sv->col);
        FitText(font, msg, 21, RT_W - 60, fit, sizeof fit);
        HTextC(font, fit, RT_W / 2.0f, 160, 21, Fade(WHITE, 0.7f));
    }
    if (ConnectVisible()) {
        Rectangle cr = ConnectRect();
        if (music_spotify_connected())
            MonPill(cr, t < disconnectArm ? "Kesmek için tıkla" : "• Spotify bağlı", Fade(WHITE, hot == MH_CONNECT ? 0.22f : 0.1f), Fade(WHITE, 0.85f), 15);
        else MonPill(cr, music_auth_busy() ? "Bağlanıyor…" : "Spotify'ı bağla", hot == MH_CONNECT ? ColorBrightness(sv->col, 0.25f) : sv->col, INK, 15);
    }
    // ekolayzer
    int n = 32; float bw = (RT_W - 160) / (float)n;
    for (int i = 0; i < n; i++) {
        float a = 0.5f + 0.5f * sinf((float)t * (3.1f + (i % 5) * 0.7f) + i * 1.7f);
        float b = 0.5f + 0.5f * sinf((float)t * 1.3f + i * 0.4f);
        float bh = state == ST_MUSIC ? 3 + 28 * a * (0.45f + 0.55f * b) : 3;
        DrawRectangleRounded((Rectangle){ 80 + i * bw + 1.5f, 282 - bh, bw - 3, bh }, 0.4f, 4, Fade(Hue(i * 9 + (float)t * 40, 0.55f, 1), state == ST_MUSIC ? 1 : 0.35f));
    }
}

static void DrawResults(double t, const Service *sv, int hot) {
    char hd[260], fit[300];
    snprintf(hd, sizeof hd, "Sonuçlar — %s", resQuery);
    FitText(fontB, hd, 16, ConnectVisible() ? 340 : 500, fit, sizeof fit);
    HText(fontB, fit, 26, 110, 16, sv->col);
    if (ConnectVisible()) MonPill(ConnectRect(), music_auth_busy() ? "Bağlanıyor…" : "Spotify'ı bağla", hot == MH_CONNECT ? ColorBrightness(sv->col, 0.25f) : sv->col, INK, 14);
    MonPill(RCLEAR_R, "Kapat ×", Fade(WHITE, hot == MH_RCLEAR ? 0.28f : 0.12f), WHITE, 14);
    for (int k = 0; k < RES_ROWS; k++) {
        int i = resScroll + k;
        if (i >= resCount) break;
        Rectangle r = ResRow(k);
        bool hv = hot == MH_RES0 + k, pl = i == resPlaying;
        DrawRectangleRounded(r, 0.3f, 6, pl ? Fade(sv->col, 0.32f) : Fade(WHITE, hv ? 0.15f : 0.05f));
        DrawCover((Rectangle){ r.x + 2, r.y + 1, 26, 26 }, &resTex[i], resHas[i], sv->col);
        float x = r.x + 38, right = r.x + r.width - 52;
        FitText(fontB, res[i].title, 16, (right - x) * 0.62f, fit, sizeof fit);
        HText(fontB, fit, x, r.y + 5, 16, WHITE);
        x += MeasureTextEx(fontB, fit, 16, 0).x + 10;
        FitText(font, res[i].artist, 15, right - x, fit, sizeof fit);
        HText(font, fit, x, r.y + 6, 15, Fade(WHITE, 0.6f));
        if (hv || pl) {
            Vector2 c = { r.x + r.width - 22, r.y + r.height / 2 };
            DrawCircleV(c, 11, hv ? sv->col : Fade(sv->col, 0.6f));
            Tri((Vector2){ c.x - 3, c.y - 6 }, (Vector2){ c.x - 3, c.y + 6 }, (Vector2){ c.x + 6, c.y }, INK);
        } else if (res[i].durationMs > 0) {
            char d[16]; FmtTime(res[i].durationMs, d, sizeof d);
            HText(font, d, r.x + r.width - 10 - MeasureTextEx(font, d, 14, 0).x, r.y + 7, 14, Fade(WHITE, 0.45f));
        }
    }
    if (resCount > RES_ROWS) {                         // kaydırma çubuğu
        float h = 148, bh = h * RES_ROWS / resCount, by = 134 + (h - bh) * resScroll / (resCount - RES_ROWS);
        DrawRectangleRounded((Rectangle){ 620, by, 4, bh }, 1, 4, Fade(WHITE, 0.4f));
    }
    (void)t;
}

static void DrawMusicApp(double t) {
    int hot = monMouseValid ? MonHit(monMouse) : MH_NONE;
    if (monSetup) { DrawSetupPage(t, hot); return; }
    const Service *sv = &SERVICES[cfg.music];
    // servis sekmeleri
    for (int i = 0; i < SERVICE_COUNT; i++) {
        Rectangle r = SvcRect(i); bool sel = i == cfg.music;
        DrawRectangleRounded(r, 1, 8, sel ? SERVICES[i].col : Fade(WHITE, hot == i ? 0.2f : 0.08f));
        HTextC(fontB, SERVICES[i].name, r.x + r.width / 2, r.y + 5, 18, sel ? INK : Fade(WHITE, 0.85f));
    }
    // arama kutusu (büyüteç simgesiyle)
    char ph[96]; snprintf(ph, sizeof ph, "%s'da ara: şarkı, sanatçı, albüm", sv->name);
    Rectangle sr = SEARCH_R; sr.x += 0;
    DrawTextBox((Rectangle){ sr.x, sr.y, sr.width, sr.height }, searchBuf, ph, inFocus == IN_SEARCH, sv->col, t);
    // içerik
    if (resState == RES_LOADING) {
        HTextC(fontB, "Aranıyor…", RT_W / 2.0f, 150, 24, WHITE);
        Spinner((Vector2){ RT_W / 2.0f, 214 }, 16, sv->col, t);
        MonPill(RCLEAR_R, "Vazgeç", Fade(WHITE, hot == MH_RCLEAR ? 0.28f : 0.12f), WHITE, 14);
    } else if (resState == RES_SHOWN) DrawResults(t, sv, hot);
    else if (resState == RES_EMPTY || resState == RES_ERROR) {
        HTextC(fontB, resState == RES_EMPTY ? "Sonuç bulunamadı" : "Arama yapılamadı", RT_W / 2.0f, 150, 24, WHITE);
        HTextC(font, resState == RES_EMPTY ? "Başka bir şey dene" : resMsg, RT_W / 2.0f, 186, 18, Fade(WHITE, 0.65f));
        MonPill(RCLEAR_R, "Kapat ×", Fade(WHITE, hot == MH_RCLEAR ? 0.28f : 0.12f), WHITE, 14);
    } else DrawNowPlaying(t, sv, hot);
    // kontroller
    Vector2 bc[3] = { BTN_PREV, BTN_PLAY, BTN_NEXT }; int bk[3] = { MH_PREV, MH_PLAY, MH_NEXT };
    for (int i = 0; i < 3; i++) {
        float r = bk[i] == MH_PLAY ? 28 : 22;
        DrawCircleV(bc[i], r, bk[i] == MH_PLAY ? (hot == MH_PLAY ? ColorBrightness(sv->col, 0.2f) : sv->col) : Fade(WHITE, hot == bk[i] ? 0.25f : 0.12f));
        DrawMediaIcon(bk[i], bc[i], bk[i] == MH_PLAY ? INK : WHITE);
    }
    MonPill(OPEN_R, "Uygulamayı aç", Fade(WHITE, hot == MH_OPEN ? 0.25f : 0.12f), WHITE, 16);
    MonPill(BACK_R, "← Odaya dön", Fade(WHITE, hot == MH_BACK ? 0.25f : 0.12f), WHITE, 16);
}

static void MonitorClick(int hit, double t) {
    if (monSetup) {
        if (hit == MH_S_INPUT) inFocus = IN_CLIENT;
        else if (hit == MH_S_DASH) plat_open_uri("https://developer.spotify.com/dashboard");
        else if (hit == MH_S_COPY) { SetClipboardText(SPOTIFY_REDIRECT); Toast("Kopyalandı: " SPOTIFY_REDIRECT); }
        else if (hit == MH_S_GO) { if (music_auth_busy()) music_spotify_cancel(); else StartSpotifyConnect(); }
        else if (hit == MH_S_BACK) { if (music_auth_busy()) music_spotify_cancel(); monSetup = false; inFocus = IN_SEARCH; }
        return;
    }
    inFocus = IN_SEARCH;
    if (hit >= 0 && hit < SERVICE_COUNT) {
        if (cfg.music != hit) {
            cfg.music = hit; SaveSettings();
            if (resState != RES_NONE && (searchBuf[0] || resQuery[0])) MusicSearchFor(searchBuf[0] ? searchBuf : resQuery);
        }
    }
    else if (hit == MH_PLAY) MusicPlayPause(t);
    else if (hit == MH_NEXT) MusicSkip(1, t);
    else if (hit == MH_PREV) MusicSkip(2, t);
    else if (hit == MH_OPEN) plat_open_uri(SERVICES[cfg.music].open);
    else if (hit == MH_BACK) { zoomed = false; inFocus = IN_NONE; }
    else if (hit == MH_RCLEAR) { ClearResults(); resState = RES_NONE; resGen++; }
    else if (hit >= MH_RES0 && hit < MH_RES0 + RES_ROWS) PickResult(resScroll + hit - MH_RES0);
    else if (hit == MH_CONNECT) {
        if (music_spotify_connected()) {
            if (t < disconnectArm) { music_spotify_disconnect(); Toast("Spotify bağlantısı kesildi"); disconnectArm = -10; }
            else { disconnectArm = t + 3; Toast("Bağlantıyı kesmek için 3 sn içinde tekrar tıkla"); }
        } else if (!music_auth_busy()) { monSetup = true; inFocus = IN_CLIENT; snprintf(clientBuf, sizeof clientBuf, "%s", cfg.spotifyId); }
    }
}

// ================================================================ monitör ekranı (render texture)
static void DrawMonitorScreen(double t, bool hover) {
    BeginTextureMode(screenRT);
    BeginMode2D((Camera2D){ .zoom = (float)screenRT.texture.width / RT_W });   // yüksek çözünürlük, mantıksal 640x360
    int W = RT_W, H = RT_H;
    bool app = hpOn && dragGame < 0 && state != ST_LAUNCHING && state != ST_SLEEP;
    Color top = { 18, 22, 44, 255 }, bot = { 40, 20, 70, 255 };
    if (hover) { top = (Color){ 10, 50, 40, 255 }; bot = (Color){ 20, 90, 70, 255 }; }
    if (app) { top = (Color){ 16, 16, 24, 255 }; bot = ColorBrightness(ColorAlphaBlend((Color){ 22, 20, 34, 255 }, Fade(SERVICES[cfg.music].col, 0.18f), WHITE), -0.1f); }
    DrawRectangleGradientV(0, 0, W, H, top, bot);
    if (!app) {
        for (int x = 0; x < W; x += 32) DrawLine(x, 0, x, H, Fade(WHITE, 0.04f));
        for (int y = 0; y < H; y += 32) DrawLine(0, y, W, y, Fade(WHITE, 0.04f));
    }

    bool playing = spState == 1 && spTitle[0] && !hover && dragGame < 0 && state != ST_LAUNCHING && state != ST_SLEEP;
    if (app) DrawMusicApp(t);
    else if (playing) {
        // Şimdi çalıyor: şarkı, sanatçı ve süs ekolayzer
        char song[256], artist[256], fit[300];
        SplitSong(spTitle, song, artist, sizeof song);
        HTextC(fontB, "ŞİMDİ ÇALIYOR", W / 2.0f, 52, 24, NeonCol());
        FitText(fontB, song, 50, W - 70, fit, sizeof fit);
        HTextC(fontB, fit, W / 2.0f, 92, 50, WHITE);
        if (artist[0]) {
            FitText(font, artist, 30, W - 90, fit, sizeof fit);
            HTextC(font, fit, W / 2.0f, 152, 30, Fade(WHITE, 0.75f));
        }
        int n = 28; float bw = (W - 120) / (float)n;
        for (int i = 0; i < n; i++) {
            float a = 0.5f + 0.5f * sinf((float)t * (3.1f + (i % 5) * 0.7f) + i * 1.7f);
            float b = 0.5f + 0.5f * sinf((float)t * 1.3f + i * 0.4f);
            float bh = 10 + 70 * a * (0.45f + 0.55f * b);
            DrawRectangleRounded((Rectangle){ 60 + i * bw + 2, 312 - bh, bw - 4, bh }, 0.4f, 4, Hue(i * 9 + (float)t * 40, 0.55f, 1));
        }
    } else {
        const char *big; const char *small = "", *hint = NULL;
        Color bc = WHITE;
        if (state == ST_LAUNCHING || state == ST_SLEEP) {
            big = state == ST_SLEEP ? "OYUNDA" : "YÜKLENİYOR";
            small = runName;
            if (state == ST_SLEEP) hint = "uyandırmak için buraya tıkla";
            float p = state == ST_SLEEP ? 1.0f : ClampF((float)(t - stateT0) / 1.4f, 0, 1);
            DrawRectangleRounded((Rectangle){ 120, 250, 400, 18 }, 1, 8, Fade(WHITE, 0.15f));
            DrawRectangleRounded((Rectangle){ 120, 250, 400 * p, 18 }, 1, 8, (Color){ 120, 255, 190, 255 });
        } else if (hover) { big = "BIRAK!"; small = "oyun başlatılacak"; bc = (Color){ 140, 255, 200, 255 }; }
        else if (dragGame >= 0) { big = "BURAYA"; small = "oyunu monitöre bırak"; }
        else { big = "OYNAMAYA HAZIR"; small = "envanterden bir oyun sürükle"; hint = "kulaklığı tak: müzik uygulaması burada açılır"; }
        Vector2 m = MeasureTextEx(fontB, big, 64, 0);
        float a = (!hover && state == ST_IDLE && fmod(t, 1.2) > 0.9) ? 0.6f : 1.0f;
        DrawTextEx(fontB, big, (Vector2){ (W - m.x) / 2, 120 }, 64, 0, Fade(bc, a));
        char fit[128]; FitText(font, small, 30, W - 60, fit, sizeof fit);
        HTextC(font, fit, W / 2.0f, 196, 30, Fade(WHITE, 0.75f));
        if (hint) HTextC(font, hint, W / 2.0f, 290, 22, Fade(WHITE, 0.5f));
    }
    // tarama çizgileri (CRT hissi)
    for (int y = 0; y < H; y += 3) DrawLine(0, y, W, y, Fade(BLACK, app ? 0.05f : 0.12f));
    EndMode2D();
    EndTextureMode();
}

// ================================================================ HUD
static Rectangle SlotRect(int i) {
    float S = 78 * ui, G = 10 * ui, total = MAX_GAMES * S + (MAX_GAMES - 1) * G;
    return (Rectangle){ GetScreenWidth()/2.0f - total/2 + i * (S + G), GetScreenHeight() - S - 26 * ui, S, S };
}
static Rectangle CloseRect(void) { return (Rectangle){ GetScreenWidth() - 72 * ui, 30 * ui, 44 * ui, 44 * ui }; }
static Rectangle GearRect(void)  { return (Rectangle){ GetScreenWidth() - 124 * ui, 30 * ui, 44 * ui, 44 * ui }; }

// ayarlar paneli
static Rectangle PanelRect(void) {
    float w = 440 * ui;
    return (Rectangle){ GetScreenWidth() - 28 * ui - w, 86 * ui, w, (60 + PANEL_ROWS * 54 + 40) * ui };
}
static Rectangle PanelRow(int i) {
    Rectangle p = PanelRect();
    return (Rectangle){ p.x + 14 * ui, p.y + 58 * ui + i * 54 * ui, p.width - 28 * ui, 46 * ui };
}
// palet paneli
static Rectangle PalRect(void) { float w = 1000 * ui, h = 410 * ui; return (Rectangle){ GetScreenWidth() / 2.0f - w / 2, 120 * ui, w, h }; }
static Rectangle PalSwatch(int row, int i) { Rectangle p = PalRect(); return (Rectangle){ p.x + 170 * ui + i * 50 * ui, p.y + 78 * ui + row * 76 * ui, 40 * ui, 40 * ui }; }
static Rectangle PalHue(int row) { Rectangle s = PalSwatch(row, 9); return (Rectangle){ s.x + s.width + 22 * ui, s.y, 170 * ui, 40 * ui }; }
static Rectangle PalReset(int row) { Rectangle h = PalHue(row); return (Rectangle){ h.x + h.width + 16 * ui, h.y + 4 * ui, 104 * ui, 32 * ui }; }
// dolap paneli
static Rectangle CabRect(void) {    // 3D dolabın sağında açılsın ki kapakları ve rafları görünsün
    float x = GetWorldToScreen((Vector3){ CAB_POS.x + CAB_SIZE.x / 2, CAB_POS.y + CAB_SIZE.y, CAB_POS.z + CAB_SIZE.z / 2 }, cam).x + 28 * ui;
    return (Rectangle){ fmaxf(x, 40 * ui), 130 * ui, (24 + 4 * 118 + 14) * ui, (70 + 3 * 128 + 46) * ui };
}
static Rectangle CabSlot(int i) { Rectangle r = CabRect(); return (Rectangle){ r.x + 24 * ui + (i % 4) * 118 * ui, r.y + 70 * ui + (i / 4) * 128 * ui, 108 * ui, 118 * ui }; }

static Rectangle PanelBounds(void) {
    switch (panel) {
    case PANEL_SETTINGS: return PanelRect();
    case PANEL_PALETTE:  return PalRect();
    case PANEL_CABINET:  return CabRect();
    default:             return (Rectangle){ 0 };
    }
}

static void PanelValue(int i, char *out, int cap) {
    switch (i) {
    case 0: snprintf(out, cap, "%s", TH.name); break;
    case 1: snprintf(out, cap, "%s", QUALITY_NAME[cfg.quality]); break;
    case 2: if (windowed) snprintf(out, cap, "Pencere modu");
            else if (cfg.monitor < 0) snprintf(out, cap, "Otomatik (%d)", curMonitor + 1);
            else snprintf(out, cap, "%d / %d", curMonitor + 1, GetMonitorCount());
            break;
    default: snprintf(out, cap, "%s", autoStart ? "Açık" : "Kapalı"); break;
    }
}
static void PanelClick(int i) {
    if (i == 0) { cfg.theme = (cfg.theme + 1) % THEME_COUNT; cfg.wall = cfg.neon = -1; SaveSettings(); }   // tema paletteki duvar/neon seçimini sıfırlar
    else if (i == 1) {
        bool msaaBefore = cfg.quality < 2;
        cfg.quality = (cfg.quality + 1) % 3;
        SetupShadow(); SaveSettings();
        if ((cfg.quality < 2) != msaaBefore) Toast("Kenar yumuşatma değişikliği yeniden başlatınca uygulanır");
    } else if (i == 2) {
        if (windowed) { Toast("Pencere modunda monitör seçilmez"); return; }
        int n = GetMonitorCount();
        if (n < 2) { Toast("Tek monitör bulundu"); cfg.monitor = 0; SaveSettings(); return; }
        cfg.monitor = (curMonitor + 1) % n;
        PlaceOnMonitor(cfg.monitor); SaveSettings();
    } else {
        if (plat_autostart_set(!autoStart)) {
            autoStart = !autoStart;
            Toast(autoStart ? "DeskPet Windows açılışında başlayacak" : "Açılışta başlatma kapatıldı");
        } else Toast("Başlangıç kısayolu ayarlanamadı");
    }
}
// palet: tıklama (save=true) ya da renk şeridinde sürükleme (save=false)
static bool PaletteInput(Vector2 m, bool click) {
    for (int row = 0; row < PAL_ROWS; row++) {
        int *tg = PalTarget(row);
        Rectangle hb = PalHue(row);
        if (CheckCollisionPointRec(m, hb)) {
            float h = ClampF((m.x - hb.x) / hb.width, 0, 0.999f) * 360.0f;
            *tg = ColorHex(ColorFromHSV(h, PAL_SV[row][0], PAL_SV[row][1]));
            if (row == 3) cfg.lampOff = 0;
            return true;
        }
        if (!click) continue;
        for (int i = 0; i < 10; i++) if (CheckCollisionPointRec(m, PalSwatch(row, i))) { *tg = PAL_SW[row][i]; if (row == 3) cfg.lampOff = 0; return true; }
        if (CheckCollisionPointRec(m, PalReset(row))) { *tg = -1; return true; }
    }
    return false;
}

static void DrawIconIn(Game *g, Rectangle r, float alpha) {
    if (g->hasIcon) DrawTexturePro(g->icon, (Rectangle){0, 0, (float)g->icon.width, (float)g->icon.height},
                                   (Rectangle){ r.x + r.width*0.18f, r.y + r.height*0.18f, r.width*0.64f, r.height*0.64f }, (Vector2){0}, 0, Fade(WHITE, alpha));
    else {
        char first[8] = {0}; int n = 0; GetCodepoint(g->name, &n); memcpy(first, g->name, n < 7 ? n : 7);
        HTextC(fontB, first, r.x + r.width/2, r.y + r.height*0.2f, r.height*0.55f, Fade(WHITE, alpha));
    }
}
static void GlowAt(Vector3 p, float worldR, Color c) {
    Vector2 s = GetWorldToScreen(p, cam);
    Vector2 e = GetWorldToScreen(Vector3Add(p, (Vector3){ worldR, 0, 0 }), cam);
    float r = Vector2Distance(s, e);
    DrawCircleGradient((int)s.x, (int)s.y, r, c, Fade(c, 0));
}
static void DrawNoteShape(Vector2 p, float s, Color c) {
    DrawEllipse((int)p.x, (int)p.y, 11*s, 8*s, c);
    DrawRectangle((int)(p.x + 8*s), (int)(p.y - 34*s), (int)(4*s), (int)(34*s), c);
    DrawTriangle((Vector2){p.x + 12*s, p.y - 34*s}, (Vector2){p.x + 12*s, p.y - 20*s}, (Vector2){p.x + 26*s, p.y - 24*s}, c);
}
static void DrawHeart(Vector2 p, float s, Color c) {
    DrawCircleV((Vector2){ p.x - 7*s, p.y }, 8*s, c);
    DrawCircleV((Vector2){ p.x + 7*s, p.y }, 8*s, c);
    DrawTriangle((Vector2){ p.x - 14.6f*s, p.y + 3*s }, (Vector2){ p.x, p.y + 20*s }, (Vector2){ p.x + 14.6f*s, p.y + 3*s }, c);
}
static void DrawGear(Vector2 c, float r, Color col, float rot) {
    for (int i = 0; i < 8; i++)
        DrawRectanglePro((Rectangle){ c.x, c.y, r * 0.5f, r * 0.55f }, (Vector2){ r * 0.25f, r * 1.15f }, rot + i * 45.0f, col);
    DrawRing(c, r * 0.36f, r * 0.85f, 0, 360, 32, col);
}

static void DrawPanelFrame(Rectangle p, const char *title) {
    DrawRectangleRounded(p, 0.06f, 10, Fade((Color){12, 12, 24, 255}, 0.93f));
    DrawRectangleRoundedLinesEx(p, 0.06f, 10, 1.5f * ui, Fade(WHITE, 0.15f));
    HText(fontB, title, p.x + 22 * ui, p.y + 14 * ui, 30 * ui, WHITE);
}

static void DrawSettingsPanel(Vector2 mouse) {
    Rectangle p = PanelRect();
    DrawPanelFrame(p, "Ayarlar");
    static const char *lab[PANEL_ROWS] = { "Tema", "Kalite", "Monitör", "Windows ile başlat" };
    for (int i = 0; i < PANEL_ROWS; i++) {
        Rectangle r = PanelRow(i);
        bool h = CheckCollisionPointRec(mouse, r);
        DrawRectangleRounded(r, 0.3f, 8, Fade(WHITE, h ? 0.12f : 0.05f));
        HText(font, lab[i], r.x + 14 * ui, r.y + 10 * ui, 22 * ui, WHITE);
        char v[64]; PanelValue(i, v, sizeof v);
        Vector2 vm = MeasureTextEx(fontB, v, 21 * ui, 0);
        Rectangle pill = { r.x + r.width - vm.x - 36 * ui, r.y + 7 * ui, vm.x + 26 * ui, 32 * ui };
        DrawRectangleRounded(pill, 1, 10, Fade(NeonCol(), h ? 0.5f : 0.3f));
        HText(fontB, v, pill.x + 13 * ui, pill.y + 4 * ui, 21 * ui, WHITE);
    }
    HText(font, "Değiştirmek için satıra tıkla  •  dosya: %APPDATA%\\DeskPet\\ayarlar.ini",
          p.x + 22 * ui, p.y + p.height - 32 * ui, 16 * ui, Fade(WHITE, 0.5f));
}

static void DrawPalettePanel(Vector2 mouse) {
    Rectangle p = PalRect();
    DrawPanelFrame(p, "Renk paleti");
    for (int row = 0; row < PAL_ROWS; row++) {
        int cur = *PalTarget(row);
        Rectangle s0 = PalSwatch(row, 0);
        HText(font, PAL_LABEL[row], p.x + 26 * ui, s0.y + 8 * ui, 24 * ui, WHITE);
        // şu anki renk
        DrawCircleV((Vector2){ p.x + 140 * ui, s0.y + 20 * ui }, 14 * ui, cur >= 0 ? HexColor(cur) : PalDefault(row));
        DrawCircleLinesV((Vector2){ p.x + 140 * ui, s0.y + 20 * ui }, 14 * ui, Fade(WHITE, 0.6f));
        bool inSw = false;
        for (int i = 0; i < 10; i++) {
            Rectangle r = PalSwatch(row, i);
            bool sel = cur == PAL_SW[row][i], hv = CheckCollisionPointRec(mouse, r);
            inSw |= sel;
            DrawRectangleRounded(r, 0.3f, 8, HexColor(PAL_SW[row][i]));
            if (sel || hv) DrawRectangleRoundedLinesEx(r, 0.3f, 8, (sel ? 3.0f : 1.5f) * ui, WHITE);
        }
        Rectangle hb = PalHue(row);
        for (int k = 0; k < 12; k++) {
            float sw = hb.width / 12;
            DrawRectangleGradientH((int)(hb.x + k * sw), (int)hb.y, (int)ceilf(sw) + 1, (int)hb.height,
                                   ColorFromHSV(k * 30.0f, PAL_SV[row][0], PAL_SV[row][1]), ColorFromHSV((k + 1) * 30.0f, PAL_SV[row][0], PAL_SV[row][1]));
        }
        DrawRectangleLinesEx(hb, (cur >= 0 && !inSw ? 3.0f : 1.0f) * ui, Fade(WHITE, cur >= 0 && !inSw ? 1 : 0.4f));
        Rectangle rb = PalReset(row);
        bool rh = CheckCollisionPointRec(mouse, rb);
        DrawRectangleRounded(rb, 1, 8, Fade(WHITE, cur < 0 ? 0.3f : rh ? 0.2f : 0.08f));
        HTextC(font, "Varsayılan", rb.x + rb.width / 2, rb.y + 6 * ui, 18 * ui, WHITE);
    }
    HText(font, "Bir renge ya da renk şeridine tıkla (şeritte sürükleyebilirsin)  •  seçim kaydedilir  •  kapatmak için dışarı tıkla ya da Esc",
          p.x + 26 * ui, p.y + p.height - 34 * ui, 16 * ui, Fade(WHITE, 0.5f));
}

static void DrawCabinetPanel(Vector2 mouse) {
    Rectangle p = CabRect();
    DrawPanelFrame(p, "Uygulama dolabı");
    for (int i = 0; i < MAX_APPS; i++) {
        Rectangle r = CabSlot(i);
        bool hv = CheckCollisionPointRec(mouse, r) && i < appCount;
        DrawRectangleRounded(r, 0.18f, 8, Fade(WHITE, hv ? 0.16f : i < appCount ? 0.07f : 0.03f));
        DrawRectangleRoundedLinesEx(r, 0.18f, 8, (hv ? 2.5f : 1.0f) * ui, hv ? NeonCol() : Fade(WHITE, 0.12f));
        if (i < appCount) {
            DrawIconIn(&apps[i], (Rectangle){ r.x + 14 * ui, r.y + 4 * ui, r.width - 28 * ui, r.width - 28 * ui }, 1);
            char fit[128]; FitText(font, apps[i].name, 17 * ui, r.width - 12 * ui, fit, sizeof fit);
            HTextC(font, fit, r.x + r.width / 2, r.y + r.height - 28 * ui, 17 * ui, WHITE);
        }
    }
    if (appCount == 0)
        HTextC(font, "Buraya .exe ya da kısayol sürükle", p.x + p.width / 2, CabSlot(4).y + 46 * ui, 22 * ui, Fade(WHITE, 0.75f));
    HText(font, "Sürükle: ekle  •  Tıkla: aç  •  Sağ tık: kaldır", p.x + 24 * ui, p.y + p.height - 34 * ui, 16 * ui, Fade(WHITE, 0.5f));
}

static void DrawHUD(double t, int hoverSlot, const char *prompt) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    Vector2 mouse = GetMousePosition();
    bool room = zoomT < 0.5f;              // monitöre yakınken oda arayüzünü gizle
    // vinyet
    DrawRectangleGradientV(0, 0, W, (int)(H * 0.22f), Fade(BLACK, 0.55f), Fade(BLACK, 0));
    DrawRectangleGradientV(0, (int)(H * 0.72f), W, (int)(H * 0.28f) + 1, Fade(BLACK, 0), Fade(BLACK, 0.6f));
    DrawRectangleGradientH(0, 0, (int)(W * 0.15f), H, Fade(BLACK, 0.45f), Fade(BLACK, 0));
    DrawRectangleGradientH((int)(W * 0.85f), 0, (int)(W * 0.15f) + 1, H, Fade(BLACK, 0), Fade(BLACK, 0.45f));

    // sol üst: başlık + durum çipi
    HText(fontB, "DESKPET", 36 * ui, 28 * ui, 40 * ui, WHITE);
    const char *st[] = { "Boşta", "Kulaklık takılı", "Müzik çalıyor", "Oyun açılıyor", "Oyun modu — uyuyor", "Uyukluyor" };
    Color dc[] = { {150, 150, 170, 255}, {90, 200, 255, 255}, {255, 90, 160, 255}, {255, 210, 90, 255}, {120, 255, 180, 255}, {170, 150, 255, 255} };
    Vector2 m = MeasureTextEx(font, st[state], 22 * ui, 0);
    Rectangle chip = { 36 * ui, 78 * ui, m.x + 44 * ui, 36 * ui };
    DrawRectangleRounded(chip, 1, 12, Fade(BLACK, 0.45f));
    DrawRectangleRoundedLinesEx(chip, 1, 12, 1.5f * ui, Fade(dc[state], 0.6f));
    float pulse = 0.6f + 0.4f * sinf((float)t * 4);
    DrawCircle((int)(chip.x + 18 * ui), (int)(chip.y + chip.height/2), 6 * ui, Fade(dc[state], state == ST_IDLE ? 1 : pulse));
    HText(font, st[state], chip.x + 32 * ui, chip.y + 6 * ui, 22 * ui, WHITE);

    // sağ üst: saat + tarih + ayarlar + kapat
    time_t now = time(NULL); struct tm *lt = localtime(&now);
    static const char *gun[] = { "Pazar", "Pazartesi", "Salı", "Çarşamba", "Perşembe", "Cuma", "Cumartesi" };
    static const char *ay[] = { "Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran", "Temmuz", "Ağustos", "Eylül", "Ekim", "Kasım", "Aralık" };
    char clk[16], dt[64];
    snprintf(clk, sizeof clk, "%02d:%02d", lt->tm_hour, lt->tm_min);
    snprintf(dt, sizeof dt, "%d %s, %s", lt->tm_mday, ay[lt->tm_mon], gun[lt->tm_wday]);
    Vector2 cm = MeasureTextEx(fontB, clk, 64 * ui, 0);
    HText(fontB, clk, W - cm.x - 150 * ui, 18 * ui, 64 * ui, WHITE);
    Vector2 dm = MeasureTextEx(font, dt, 22 * ui, 0);
    HText(font, dt, W - dm.x - 150 * ui, 86 * ui, 22 * ui, Fade(WHITE, 0.7f));
    Rectangle gb = GearRect();
    bool gh = CheckCollisionPointRec(mouse, gb);
    DrawRectangleRounded(gb, 0.35f, 8, gh || panel == PANEL_SETTINGS ? Fade(WHITE, 0.2f) : Fade(BLACK, 0.45f));
    DrawGear((Vector2){ gb.x + gb.width/2, gb.y + gb.height/2 }, 13 * ui, WHITE, panel == PANEL_SETTINGS ? 22.5f : 0);
    Rectangle xb = CloseRect();
    bool xh = CheckCollisionPointRec(mouse, xb);
    DrawRectangleRounded(xb, 0.35f, 8, xh ? (Color){200, 60, 90, 220} : Fade(BLACK, 0.45f));
    HTextC(fontB, "×", xb.x + xb.width/2, xb.y - 4 * ui, 44 * ui, WHITE);

    if (room) {
        // notalar, kalpler + Zzz
        for (int i = 0; i < MAX_NOTES; i++) if (notes[i].life > 0) {
            Vector2 p = GetWorldToScreen(notes[i].p, cam);
            if (notes[i].kind == 2) { Color wc = Fade((Color){ 110, 190, 255, 255 }, fminf(notes[i].life * 3, 1)); DrawCircleV(p, 5 * ui, wc); Tri((Vector2){ p.x - 4.6f * ui, p.y - 1.5f * ui }, (Vector2){ p.x + 4.6f * ui, p.y - 1.5f * ui }, (Vector2){ p.x, p.y - 11 * ui }, wc); }
            else if (notes[i].kind == 1) DrawHeart(p, ui * 1.2f, Fade((Color){ 255, 90, 140, 255 }, fminf(notes[i].life * 1.5f, 1)));
            else DrawNoteShape(p, ui * 1.1f, Fade(Hue(i * 47 + (float)t * 40, 0.6f, 1), fminf(notes[i].life, 1)));
        }
        if (state == ST_SLEEP) {
            Vector2 p = GetWorldToScreen(Vector3Add(headCenter, (Vector3){0.9f, 0.8f, 0}), cam);
            for (int i = 0; i < 3; i++)
                HText(fontB, i == 0 ? "Z" : "z", p.x + i * 34 * ui, p.y - i * 40 * ui, (52 - i * 12) * ui, Fade((Color){180, 200, 255, 255}, 0.9f - i * 0.2f));
        } else if (state == ST_NAP) {
            Vector2 p = GetWorldToScreen(Vector3Add(headCenter, (Vector3){0.8f, 0.9f, 0}), cam);
            for (int i = 0; i < 3; i++) {
                float ph = fmodf((float)t * 0.45f + i / 3.0f, 1.0f);       // 0..1: yüksel ve sön
                HText(fontB, "z", p.x + ph * 46 * ui, p.y - ph * 100 * ui, (22 + ph * 20) * ui, Fade((Color){190, 200, 255, 255}, sinf(ph * PI)));
            }
        }

        // envanter çubuğu
        Rectangle first = SlotRect(0), last = SlotRect(MAX_GAMES - 1);
        Rectangle bar = { first.x - 14 * ui, first.y - 14 * ui, last.x + last.width - first.x + 28 * ui, first.height + 28 * ui };
        DrawRectangleRounded(bar, 0.3f, 10, Fade((Color){10, 10, 20, 255}, 0.72f));
        DrawRectangleRoundedLinesEx(bar, 0.3f, 10, 1.5f * ui, Fade(WHITE, 0.12f));
        for (int i = 0; i < MAX_GAMES; i++) {
            Rectangle r = SlotRect(i);
            bool hv = i == hoverSlot && dragGame < 0;
            DrawRectangleRounded(r, 0.22f, 8, hv ? Fade(WHITE, 0.16f) : Fade(WHITE, 0.06f));
            DrawRectangleRoundedLinesEx(r, 0.22f, 8, (hv ? 2.5f : 1.2f) * ui, hv ? (Color){255, 120, 180, 255} : Fade(WHITE, 0.18f));
            char num[4]; snprintf(num, sizeof num, "%d", (i + 1) % 10);
            HText(font, num, r.x + 7 * ui, r.y + 3 * ui, 16 * ui, Fade(WHITE, 0.45f));
            if (i < gameCount && i != dragGame) DrawIconIn(&games[i], r, 1);
        }
        if (gameCount == 0)
            HTextC(font, "Oyun eklemek için .exe / kısayol / Steam .url dosyasını pencereye sürükle", W/2.0f, bar.y - 40 * ui, 22 * ui, Fade(WHITE, 0.8f));
        if (hoverSlot >= 0 && hoverSlot < gameCount && dragGame < 0) {
            Rectangle r = SlotRect(hoverSlot);
            Vector2 nm = MeasureTextEx(fontB, games[hoverSlot].name, 22 * ui, 0);
            Rectangle tip = { r.x + r.width/2 - nm.x/2 - 14 * ui, bar.y - 50 * ui, nm.x + 28 * ui, 38 * ui };
            DrawRectangleRounded(tip, 0.4f, 8, Fade(BLACK, 0.8f));
            HText(fontB, games[hoverSlot].name, tip.x + 14 * ui, tip.y + 7 * ui, 22 * ui, WHITE);
        }
        // sürüklenen oyun
        if (dragGame >= 0) {
            float S = 92 * ui;
            Rectangle r = { dragMouse.x - S/2, dragMouse.y - S/2, S, S };
            DrawRectangleRounded((Rectangle){ r.x + 6*ui, r.y + 10*ui, S, S }, 0.22f, 8, Fade(BLACK, 0.4f));
            DrawRectangleRounded(r, 0.22f, 8, Fade((Color){40, 40, 60, 255}, 0.95f));
            DrawRectangleRoundedLinesEx(r, 0.22f, 8, 2.5f * ui, (Color){255, 120, 180, 255});
            DrawIconIn(&games[dragGame], r, 1);
        }
    } else {
        HTextC(font, "Esc, sağ tık ya da ekranın dışına tıkla: odaya dön", W / 2.0f, H - 52 * ui, 22 * ui, Fade(WHITE, 0.75f * (zoomT * 2 - 1)));
    }

    // etkileşim ipucu (fare yanında)
    if (prompt && prompt[0] && room) {
        Vector2 pm = MeasureTextEx(font, prompt, 20 * ui, 0);
        Rectangle r = { mouse.x + 22 * ui, mouse.y + 18 * ui, pm.x + 24 * ui, 34 * ui };
        if (r.x + r.width > W) r.x = mouse.x - r.width - 10 * ui;
        DrawRectangleRounded(r, 0.4f, 8, Fade(BLACK, 0.7f));
        DrawRectangleRoundedLinesEx(r, 0.4f, 8, 1.2f * ui, Fade(WHITE, 0.25f));
        HText(font, prompt, r.x + 12 * ui, r.y + 6 * ui, 20 * ui, WHITE);
    }

    // paneller
    if (panel == PANEL_SETTINGS) DrawSettingsPanel(mouse);
    else if (panel == PANEL_PALETTE) DrawPalettePanel(mouse);
    else if (panel == PANEL_CABINET) DrawCabinetPanel(mouse);

    // bildirim
    if (GetTime() < toastUntil) {
        float a = ClampF((float)(toastUntil - GetTime()) * 3, 0, 1);
        Vector2 tm = MeasureTextEx(fontB, toast, 26 * ui, 0);
        Rectangle tr = { W/2.0f - tm.x/2 - 28 * ui, 40 * ui, tm.x + 56 * ui, 54 * ui };
        DrawRectangleRounded(tr, 0.5f, 10, Fade(BLACK, 0.7f * a));
        DrawRectangleRoundedLinesEx(tr, 0.5f, 10, 1.5f * ui, Fade((Color){255, 120, 180, 255}, 0.7f * a));
        HText(fontB, toast, tr.x + 28 * ui, tr.y + 12 * ui, 26 * ui, Fade(WHITE, a));
    }
}

// ================================================================ kare çizimi
static void RenderFrame(double t, bool monHover, int hoverSlot, const char *prompt) {
    DrawMonitorScreen(t, monHover);
    if (robotMat >= 0) robot.materials[robotMat].maps[MATERIAL_MAP_DIFFUSE].color = RobotCol();

    // ışıklar
    bool sleeping = state == ST_SLEEP;
    Vector3 sunCol = sleeping ? (Vector3){0.35f, 0.38f, 0.55f} : (Vector3){1.05f, 0.98f, 0.92f};
    Vector3 sky = TH.sky, ground = TH.ground, rim = TH.rim;
    float mk = monHover ? 2.2f : state == ST_LAUNCHING ? 2.5f : 1.0f;
    if (disco && !sleeping) { sky = Vector3Scale(sky, 0.7f); }
    Vector3 pp[3] = { { MON_CENTER.x, MON_CENTER.y, 0.8f }, { -1.0f, 7.6f, -2.2f }, { LAMP_POS.x + 0.3f, 4.6f, LAMP_POS.z + 0.6f } };
    Color nc = disco ? DiscoCol(t, 0) : NeonCol(), lc0 = LampCol();
    float neon = (disco ? 3.2f : (0.85f + 0.15f * sinf((float)t * 1.3f)) * 2.2f) / 255.0f, lampK = cfg.lampOff ? 0 : 2.6f / 255.0f;
    if (disco) pp[1] = (Vector3){ DISCO_POS.x - 3 + 4 * sinf((float)t * 0.8f), 6.0f, 0.5f };   // dönen renkli ışık
    Vector3 pc[3] = { { 0.35f * mk, 0.75f * mk, 1.0f * mk }, { nc.r * neon, nc.g * neon, nc.b * neon }, { lc0.r * lampK, lc0.g * lampK, lc0.b * lampK } };
    if (monHover) pc[0] = (Vector3){ 0.4f * mk, 1.4f * mk, 0.9f * mk };
    if (disco && !sleeping) sunCol = Vector3Scale(sunCol, 0.55f);
    float exp = sleeping ? 0.75f : state == ST_NAP ? 0.95f : exposure;
    SetShaderValue(lit, locSunDir, &sunDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, &sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSky, &sky, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locGround, &ground, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locRim, &rim, SHADER_UNIFORM_VEC3);
    SetShaderValueV(lit, locPP, pp, SHADER_UNIFORM_VEC3, 3);
    SetShaderValueV(lit, locPC, pc, SHADER_UNIFORM_VEC3, 3);
    SetShaderValue(lit, locExp, &exp, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locView, &cam.position, SHADER_UNIFORM_VEC3);

    // 1) gölge haritası: sahneyi güneşin gözünden yalnızca derinlik olarak çiz
    Camera3D lc = { 0 };
    lc.target = (Vector3){ 0, 2.5f, -0.5f };
    lc.position = Vector3Subtract(lc.target, Vector3Scale(sunDir, 25));
    lc.up = (Vector3){ 0, 1, 0 }; lc.fovy = 24; lc.projection = CAMERA_ORTHOGRAPHIC;
    rlActiveTextureSlot(SHADOW_SLOT); rlDisableTexture(); rlActiveTextureSlot(0);
    mat.shader = depthSh;
    for (int i = 0; i < robot.materialCount; i++) robot.materials[i].shader = depthSh;
    Matrix lv, lp;
    BeginTextureMode(shadowRT);
    ClearBackground(WHITE);
    rlSetClipPlanes(1.0, 60.0);
    BeginMode3D(lc);
        lv = rlGetMatrixModelview(); lp = rlGetMatrixProjection();
        DrawScene(true, t);
    EndMode3D();
    EndTextureMode();
    mat.shader = lit;
    for (int i = 0; i < robot.materialCount; i++) robot.materials[i].shader = lit;
    Matrix lvp = MatrixMultiply(lv, lp);

    // 2) asıl sahne
    BeginDrawing();
    ClearBackground((Color){ 12, 10, 20, 255 });
    SetShaderValueMatrix(lit, locLVP, lvp);
    rlEnableShader(lit.id);
    int slot = SHADOW_SLOT;
    rlActiveTextureSlot(SHADOW_SLOT); rlEnableTexture(shadowRT.depth.id);
    rlSetUniform(locShadow, &slot, SHADER_UNIFORM_INT, 1);
    rlActiveTextureSlot(0);
    rlSetClipPlanes(0.1, 120.0);
    BeginMode3D(cam);
        DrawScene(false, t);
    EndMode3D();

    // sahte bloom: parlak yüzeylere eklemeli yumuşak hale (monitöre yakınken söner)
    float ga = 1 - zoomT;
    BeginBlendMode(BLEND_ADDITIVE);
    GlowAt((Vector3){ MON_CENTER.x, MON_CENTER.y, MON_CENTER.z + 0.3f }, 3.2f, Fade(monHover ? (Color){80, 255, 180, 255} : (Color){90, 140, 255, 255}, (sleeping ? 0.25f : 0.18f) * ga));
    if (!cfg.lampOff) GlowAt((Vector3){ LAMP_POS.x, 5.0f, LAMP_POS.z }, 1.8f, Fade(lc0, 0.35f * ga));
    if (disco) {                                       // duvarda ve yerde gezen renkli ışık benekleri
        GlowAt(DISCO_POS, 0.9f, Fade(DiscoCol(t, 0), 0.4f * ga));
        for (int i = 0; i < 12; i++) {
            float a = (float)t * (0.35f + 0.05f * (i % 4)) + i * 1.9f;
            Vector3 p = i < 8 ? (Vector3){ sinf(a) * 7.5f, 4.6f + 2.6f * sinf(a * 1.7f + i), WALL_Z + 0.05f }
                              : (Vector3){ sinf(a) * 6.0f, 0.03f, -1.0f + 1.6f * cosf(a * 1.3f) };
            GlowAt(p, 0.5f, Fade(DiscoCol(t, i * 33.0f), 0.32f * ga));
        }
    }
    GlowAt((Vector3){ 0, 8.3f, WALL_Z }, 4.0f, Fade(nc, 0.10f * ga));
    GlowAt((Vector3){ -2.4f, 5.4f, WALL_Z }, 2.6f, Fade((Color){120, 100, 220, 255}, 0.12f * ga));
    if (doorA > 0.05f) GlowAt((Vector3){ CAB_POS.x, CAB_POS.y + CAB_SIZE.y - 0.3f, CAB_POS.z + 0.3f }, 1.3f, Fade((Color){255, 210, 150, 255}, 0.2f * doorA * ga));
    if (hpOn && state == ST_MUSIC) GlowAt(headCenter, 1.6f, Fade(Hue((float)t * 90, 0.8f, 1), 0.18f * ga));
    EndBlendMode();

    DrawHUD(t, hoverSlot, prompt);
    EndDrawing();
}

// ================================================================ küçük davranışlar
static void SpawnHearts(int n) {
    for (int k = 0; k < n; k++) for (int i = 0; i < MAX_NOTES; i++) if (notes[i].life <= 0) {
        Vector3 p = Vector3Add(headCenter, (Vector3){ GetRandomValue(-80, 80) / 100.0f, 0.9f + GetRandomValue(0, 50) / 100.0f, 0.4f });
        notes[i] = (Note){ p, 1.3f + k * 0.12f, GetRandomValue(-25, 25) / 100.0f, 1 };
        break;
    }
}

// Model yoksa anlaşılır bir hata ekranı göster
static void MissingModelScreen(const char *path) {
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground((Color){ 18, 14, 30, 255 });
        HTextC(fontB, "Robot modeli bulunamadı", GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f - 60, 40, WHITE);
        HTextC(font, path, GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f, 22, Fade(WHITE, 0.7f));
        HTextC(font, "DeskPet.exe'nin yanında resources/robot.glb olmalı. Kapatmak için tıkla.", GetScreenWidth() / 2.0f, GetScreenHeight() / 2.0f + 40, 22, Fade(WHITE, 0.7f));
        EndDrawing();
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || GetKeyPressed()) break;
    }
}

// Metin kutusuna klavye girişi (UTF-8). Enter'a basıldıysa true.
static bool TextInput(char *buf, int cap) {
    int ch;
    while ((ch = GetCharPressed()) > 0) {
        if (ch < 32) continue;
        int n = 0; const char *u = CodepointToUTF8(ch, &n);
        int L = (int)strlen(buf);
        if (L + n < cap) { memcpy(buf + L, u, n); buf[L + n] = 0; }
    }
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
        int L = (int)strlen(buf);
        if (ctrl) buf[0] = 0;
        else if (L > 0) { do L--; while (L > 0 && ((unsigned char)buf[L] & 0xC0) == 0x80); buf[L] = 0; }
    }
    if (ctrl && IsKeyPressed(KEY_V)) {
        const char *c = GetClipboardText();
        int L = (int)strlen(buf);
        for (; c && *c && L + 1 < cap; c++) if (*c != '\r' && *c != '\n' && *c != '\t') buf[L++] = *c;
        buf[L] = 0;
    }
    return IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
}

// ================================================================ etkileşimli nesneler
static void ToggleDisco(void) {
    disco = !disco;
    Toast(disco ? "Disko modu! Kapatmak için topa tekrar tıkla" : "Disko bitti");
    if (state == ST_NAP) SetState(ST_IDLE);
    if (state == ST_IDLE || state == ST_LISTENING) PlayAnim(BaseAnim(), true);
}
static void WaterPlant(double t) {
    if (t < plantCool) return;
    plantCool = t + 1.2;
    cfg.plant++; SaveSettings();
    for (int k = 0; k < 7; k++) for (int i = 0; i < MAX_NOTES; i++) if (notes[i].life <= 0) {
        Vector3 p = { PLANT_POS.x + GetRandomValue(-30, 30) / 100.0f, PLANT_POS.y + 1.7f + GetRandomValue(0, 40) / 100.0f, PLANT_POS.z + 0.2f };
        notes[i] = (Note){ p, 0.45f + k * 0.04f, 0, 2 };
        break;
    }
    char b[96];
    if (cfg.plant == 5) snprintf(b, sizeof b, "Bitki çiçek açtı!");
    else if (cfg.plant == 10) snprintf(b, sizeof b, "Bir çiçek daha!");
    else snprintf(b, sizeof b, "Bitki sulandı (%d)", cfg.plant);
    Toast(b);
    if (state == ST_IDLE && curLoop) { PlayAnim(A_THUMBS, false); QueueAnim(BaseAnim(), true); }
}
static void ToggleLamp(void) {
    cfg.lampOff = !cfg.lampOff; SaveSettings();
    Toast(cfg.lampOff ? "Lamba kapandı" : "Lamba açıldı — rengi paletten seçebilirsin");
}
static void CycleRgb(void) {
    cfg.rgb = (cfg.rgb + 1) % 3; SaveSettings();
    char b[96]; snprintf(b, sizeof b, "Kasa ışığı: %s", RGB_NAME[cfg.rgb]); Toast(b);
}

// Top fiziği: yerçekimi, zemin/masa/duvar sekmesi, robota çarpma, yuvarlanma
static void UpdateBall(float dt, double t) {
    if (ballDrag) return;
    float sdt = fminf(dt, 1.0f / 30.0f), prevY = ballPos.y;
    ballVel.y -= 22 * sdt;
    ballPos = Vector3Add(ballPos, Vector3Scale(ballVel, sdt));
    bool ground = false;
    // masa üstü
    if (ballPos.x > DESK_POS.x - 2.5f && ballPos.x < DESK_POS.x + 2.5f && ballPos.z > DESK_POS.z - 1.1f && ballPos.z < DESK_POS.z + 1.1f &&
        prevY >= 2.38f + BALL_R - 0.05f && ballPos.y < 2.38f + BALL_R) {
        ballPos.y = 2.38f + BALL_R; ground = true;
    }
    if (ballPos.y < BALL_R) { ballPos.y = BALL_R; ground = true; }
    if (ground) {
        ballVel.y = ballVel.y < -1.5f ? -ballVel.y * 0.62f : 0;
        float fr = expf(-1.8f * sdt); ballVel.x *= fr; ballVel.z *= fr;
        if (ballVel.y == 0 && fabsf(ballVel.x) < 0.05f && fabsf(ballVel.z) < 0.05f) ballVel.x = ballVel.z = 0;
    }
    if (ballPos.x < -8.2f) { ballPos.x = -8.2f; ballVel.x = fabsf(ballVel.x) * 0.7f; }
    if (ballPos.x > 6.3f)  { ballPos.x = 6.3f;  ballVel.x = -fabsf(ballVel.x) * 0.7f; }
    if (ballPos.z < WALL_Z + BALL_R) { ballPos.z = WALL_Z + BALL_R; ballVel.z = fabsf(ballVel.z) * 0.7f; }
    if (ballPos.z > 1.4f)  { ballPos.z = 1.4f;  ballVel.z = -fabsf(ballVel.z) * 0.7f; }
    if (ballPos.y > 9.0f)  { ballPos.y = 9.0f;  ballVel.y = -fabsf(ballVel.y) * 0.5f; }
    // robot (silindir)
    Vector2 d = { ballPos.x - ROBOT_POS.x, ballPos.z - ROBOT_POS.z };
    float dl = Vector2Length(d), rr = 1.0f + BALL_R;
    if (ballPos.y < 4.6f && dl < rr && dl > 1e-4f) {
        Vector2 n = Vector2Scale(d, 1 / dl);
        ballPos.x = ROBOT_POS.x + n.x * rr; ballPos.z = ROBOT_POS.z + n.y * rr;
        float vn = ballVel.x * n.x + ballVel.z * n.y;
        if (vn < 0) {
            ballVel.x -= 1.7f * vn * n.x; ballVel.z -= 1.7f * vn * n.y;
            if (-vn > 4 && t > ballHitT && curLoop && (state == ST_IDLE || state == ST_LISTENING || state == ST_MUSIC)) {
                ballHitT = t + 1.5;
                PlayAnim(A_NO, false); QueueAnim(BaseAnim(), true);
            }
        }
    }
    // yuvarlanma
    Vector3 hv = { ballVel.x, 0, ballVel.z };
    float sp = Vector3Length(hv);
    if (sp > 0.01f) {
        Vector3 axis = Vector3Normalize(Vector3CrossProduct((Vector3){ 0, 1, 0 }, hv));
        ballRot = QuaternionNormalize(QuaternionMultiply(QuaternionFromAxisAngle(axis, sp * sdt / BALL_R), ballRot));
    }
}

// ================================================================ ana döngü
int main(int argc, char **argv) {
    setlocale(LC_CTYPE, ".UTF8");          // fopen vb. UTF-8 (Türkçe karakterli) yolları kabul etsin

    int monitorArg = -2;                    // -2: komut satırında yok
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--monitor") && i + 1 < argc) monitorArg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--windowed")) windowed = true;
    }

    // veri klasörü + ayarlar (MSAA pencereden önce seçilmeli)
    plat_data_dir(dataDir, sizeof dataDir);
    if (!dataDir[0]) snprintf(dataDir, sizeof dataDir, "%s", GetApplicationDirectory());
    snprintf(cfgPath, sizeof cfgPath, "%sayarlar.ini", dataDir);
    snprintf(savePath, sizeof savePath, "%sgames.txt", dataDir);
    snprintf(appsPath, sizeof appsPath, "%sapps.txt", dataDir);
    bool firstRun = !FileExists(cfgPath);
    LoadSettings();

    SetConfigFlags((cfg.quality < 2 ? FLAG_MSAA_4X_HINT : 0) | FLAG_WINDOW_RESIZABLE | (windowed ? 0 : FLAG_WINDOW_UNDECORATED));
    InitWindow(1600, 900, "DeskPet");
    SetExitKey(KEY_NULL);
    if (!windowed) PlaceOnMonitor(monitorArg > -2 ? monitorArg : cfg.monitor);

    // fontlar: ASCII + Latin-1 + Latin Genişletilmiş-A (Türkçe ve çoğu Avrupa dili) + birkaç işaret
    static int cps[400]; int cpc = 0;
    for (int c = 32; c < 127; c++) cps[cpc++] = c;
    for (int c = 0xA0; c <= 0x17F; c++) cps[cpc++] = c;
    const int extra[] = { 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2190, 0x2192 };
    for (int i = 0; i < (int)(sizeof extra / sizeof extra[0]); i++) cps[cpc++] = extra[i];
    const char *fr = FileExists("C:/Windows/Fonts/segoeui.ttf")  ? "C:/Windows/Fonts/segoeui.ttf"  : "font.ttf";
    const char *fb = FileExists("C:/Windows/Fonts/segoeuib.ttf") ? "C:/Windows/Fonts/segoeuib.ttf" : "fontb.ttf";
    font  = FileExists(fr) ? LoadFontEx(fr, 64, cps, cpc) : GetFontDefault();
    fontB = FileExists(fb) ? LoadFontEx(fb, 72, cps, cpc) : font;
    SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(fontB.texture, TEXTURE_FILTER_BILINEAR);

    // shader'lar
    lit = LoadShaderFromMemory(LIT_VS, LIT_FS);
    depthSh = LoadShaderFromMemory(DEPTH_VS, DEPTH_FS);
    locView = GetShaderLocation(lit, "viewPos");   lit.locs[SHADER_LOC_VECTOR_VIEW] = locView;
    locSunDir = GetShaderLocation(lit, "sunDir");  locSunCol = GetShaderLocation(lit, "sunColor");
    locSky = GetShaderLocation(lit, "skyColor");   locGround = GetShaderLocation(lit, "groundColor");
    locRim = GetShaderLocation(lit, "rimColor");
    locPP = GetShaderLocation(lit, "pointPos");    locPC = GetShaderLocation(lit, "pointColor");
    locLVP = GetShaderLocation(lit, "lightVP");    locShadow = GetShaderLocation(lit, "shadowMap");
    locShadowRes = GetShaderLocation(lit, "shadowRes"); locPcf = GetShaderLocation(lit, "pcf");
    locUnlit = GetShaderLocation(lit, "unlit");    locUV = GetShaderLocation(lit, "uvScale");
    locExp = GetShaderLocation(lit, "exposure");
    sunDir = Vector3Normalize((Vector3){ -0.45f, -1.0f, -0.55f });
    mat = LoadMaterialDefault(); mat.shader = lit;
    texWhite = (Texture2D){ rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };

    // geometri + dokular
    mCube = GenMeshCube(1, 1, 1);
    mCyl = GenMeshCylinder(1, 1, 40);
    mSphere = GenMeshSphere(1, 20, 28);
    mPlane = GenMeshPlane(1, 1, 1, 1);
    mCone = GenMeshCone(1, 1, 40);
    mBand = GenHalfTorus(1.0f, 0.06f, 40, 14);
    texFloor = MakeFloor(); texWall = MakeWall(); texSky = MakeSky(); texPoster = MakePoster();
    texBall = MakeBall(); texDisco = MakeDisco();
    screenRT = LoadRenderTexture(RT_W * 2, RT_H * 2);          // yakından okunabilsin diye 2x
    SetTextureFilter(screenRT.texture, TEXTURE_FILTER_BILINEAR);
    SetupShadow();

    // robot
    char rp[1200]; snprintf(rp, sizeof rp, "%sresources/robot.glb", GetApplicationDirectory());
    if (!FileExists(rp)) snprintf(rp, sizeof rp, "resources/robot.glb");
    robot = LoadModel(rp);
    anims = LoadModelAnimations(rp, &animCount);
    if (animCount <= 0 || robot.boneCount <= 0) { MissingModelScreen(rp); CloseWindow(); return 1; }
    pose = MemAlloc(robot.boneCount * sizeof *pose);
    fromPose = MemAlloc(robot.boneCount * sizeof *fromPose);
    int bestSat = -1;
    for (int i = 0; i < robot.materialCount; i++) {
        robot.materials[i].shader = lit;
        Color c = robot.materials[i].maps[MATERIAL_MAP_DIFFUSE].color;      // en canlı renk = boyanacak gövde
        int hi = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b), lo = c.r < c.g ? (c.r < c.b ? c.r : c.b) : (c.g < c.b ? c.g : c.b);
        if (hi - lo > bestSat) { bestSat = hi - lo; robotMat = i; robotOrig = c; }
    }
    for (int i = 0; i < robot.boneCount; i++) if (!strcmp(robot.bones[i].name, "Head")) headBone = i;
    A_IDLE = FindAnim("Idle"); A_DANCE = FindAnim("Dance"); A_WAVE = FindAnim("Wave"); A_JUMP = FindAnim("_Jump");
    A_SIT = FindAnim("Sitting"); A_STAND = FindAnim("Standing"); A_YES = FindAnim("Yes"); A_NO = FindAnim("No");
    A_THUMBS = FindAnim("ThumbsUp");
    for (int b = 0; b < robot.boneCount; b++) pose[b] = anims[A_IDLE].framePoses[0][b];
    curAnim = A_WAVE; curLoop = false; QueueAnim(A_IDLE, true);     // açılışta el sallasın

    cam.position = camBasePos; cam.target = camBaseTarget; cam.up = (Vector3){0, 1, 0};
    cam.fovy = 36; cam.projection = CAMERA_PERSPECTIVE;

    // oyun listesi: %APPDATA%'da yoksa eski yerinden (exe'nin yanı) taşı; dolap
    if (FileExists(savePath)) LoadListFrom(games, &gameCount, MAX_GAMES, savePath, savePath);
    else {
        char old[1200]; snprintf(old, sizeof old, "%sgames.txt", GetApplicationDirectory());
        if (FileExists(old)) { LoadListFrom(games, &gameCount, MAX_GAMES, savePath, old); SaveList(games, gameCount, savePath); }
    }
    LoadListFrom(apps, &appCount, MAX_APPS, appsPath, appsPath);
    if (firstRun) SaveSettings();
    autoStart = plat_autostart_get();
    hpPos = (Vector3){ STAND_POS.x, STAND_POS.y + STAND_H - BAND_RY + 0.02f, STAND_POS.z };
    hpRot = QuaternionIdentity();
    ballPos = (Vector3){ 1.7f, BALL_R, 0.4f }; ballRot = QuaternionFromEuler(0.4f, 0.3f, 0);
    music_init(dataDir);
    music_set_client_id(cfg.spotifyId);

    // günün saatine göre selam
    time_t now0 = time(NULL); struct tm lt0 = *localtime(&now0);
    int lateDay = -1;
    if (lt0.tm_hour >= 5 && lt0.tm_hour < 12) Toast("Günaydın!");
    else if (lt0.tm_hour >= 12 && lt0.tm_hour < 18) Toast("İyi günler!");
    else if (lt0.tm_hour >= 18 && lt0.tm_hour < 23) Toast("İyi akşamlar!");
    else { Toast("İyi geceler! Geç oldu…"); lateDay = lt0.tm_yday; }

    void *hwnd = GetWindowHandle();
    double lastCheck = 0, lastSleepDraw = -10, lastActivity = GetTime(), nextLook = 0;
    double nextEmote = GetTime() + GetRandomValue(60, 150), petT = 0, petCooldown = 0;
    float petDir = 0; int petCount = 0;
    bool palDrag = false;
    Vector3 autoLook = cam.position;
    int quiet = 0, fps = 0;
    Vector2 camSway = { 0 };

    while (!WindowShouldClose()) {
        double t = GetTime();
        ui = GetScreenHeight() / 1080.0f;

        // ===== uyku (oyun modu): neredeyse hiçbir şey yapma =====
        if (state == ST_SLEEP) {
            // elle uyandırma: DeskPet'e tıklanıp odak geri gelince ya da bir tuşa basılınca
            bool foc = IsWindowFocused();
            bool manual = (foc && !sleepFocused) || GetKeyPressed() != 0 || IsMouseButtonDown(MOUSE_BUTTON_LEFT);
            sleepFocused = foc;
            if (manual && t - stateT0 > 1.5) { quiet = 0; lastActivity = t; Wake(); continue; }
            if (t - lastCheck > 1.0) {
                lastCheck = t;
                // Steam oyunları launcher üzerinden açılır; süreç yerine Steam'in kaydına bak
                int ra = plat_steam_running_app();
                bool steamAlive = ra > 0 && (runSteam == 0 || ra == runSteam);
                if (steamAlive) steamSeen = true;
                bool alive = plat_proc_alive(runProc) || steamAlive, fs = plat_other_fullscreen(hwnd);
                bool grace = t - launchTime < (runSteam && !steamSeen ? 90.0 : 25.0);
                quiet = (!alive && !fs && !grace) ? quiet + 1 : 0;
                if (quiet >= 3) { quiet = 0; lastActivity = t; Wake(); continue; }
            }
            if (t - lastSleepDraw > 2.0) {
                lastSleepDraw = t;
                cam.position = camBasePos; cam.target = camBaseTarget;
                UpdateRobot(1.0f, NULL);         // oturma animasyonunun son karesine otur
                RenderFrame(t, false, -1, NULL);
            } else PollInputEvents();
            WaitTime(0.25);
            continue;
        }
        // simge durumundaysa çizme
        if (IsWindowMinimized()) { PollInputEvents(); WaitTime(0.25); continue; }

        float dt = fminf(GetFrameTime(), 0.1f);
        Vector2 mouse = GetMousePosition();
        bool onScreen = IsCursorOnScreen();
        Vector2 md = GetMouseDelta();
        time_t nowT = time(NULL); struct tm lt = *localtime(&nowT);

        // ===== etkinlik + uyuklamadan uyanma =====
        bool active = (onScreen && (md.x != 0 || md.y != 0)) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) ||
                      IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || GetKeyPressed() != 0 || IsFileDropped();
        bool justWoke = false;
        if (active) {
            lastActivity = t;
            if (state == ST_NAP) { SetState(ST_IDLE); PlayAnim(A_STAND, false); QueueAnim(A_IDLE, true); justWoke = true; }
        }

        // ===== kamera: oda <-> monitör yakınlaşması + fareye göre hafif paralaks =====
        float zPrev = zoomT;
        zoomT += ((zoomed ? 1.0f : 0.0f) - zoomT) * (1 - expf(-5 * dt));
        if (fabsf(zoomT - (zoomed ? 1.0f : 0.0f)) < 0.002f) zoomT = zoomed ? 1.0f : 0.0f;
        float z = zoomT * zoomT * (3 - 2 * zoomT);
        Vector2 mn = onScreen ? (Vector2){ mouse.x / GetScreenWidth() - 0.5f, mouse.y / GetScreenHeight() - 0.5f } : (Vector2){ 0, 0 };
        camSway = Vector2Lerp(camSway, mn, 1 - expf(-3 * dt));
        Vector3 roomPos = Vector3Add(camBasePos, (Vector3){ camSway.x * 0.8f, -camSway.y * 0.4f, 0 });
        Vector3 focusPos = { MON_CENTER.x, MON_CENTER.y + 0.05f, MON_CENTER.z + 4.3f };
        cam.position = Vector3Lerp(roomPos, focusPos, z);
        cam.target = Vector3Lerp(camBaseTarget, MON_CENTER, z);
        Ray ray = GetScreenToWorldRay(mouse, cam);

        // dışarıdan açılan tam ekran oyun
        if (t - lastCheck > 2.0) {
            lastCheck = t;
            if (state != ST_LAUNCHING && plat_other_fullscreen(hwnd)) {
                launchTime = -1000; runSteam = 0; snprintf(runName, sizeof runName, "Tam ekran uygulama");
                EnterSleep(); continue;
            }
        }

        // ===== Spotify'ın gerçek durumu =====
        if (t > nextSpotify) {
            nextSpotify = t + (hpOn ? 0.5 : 1.5);
            spState = plat_spotify_state(spTitle, sizeof spTitle);
            if (spState == 1 && spTitle[0]) snprintf(lastSong, sizeof lastSong, "%s", spTitle);
            if (cfg.music == 0 && hpOn && spState >= 0 && t > spIgnoreUntil && curLoop && !hpDrag) {
                if (spState == 1 && state == ST_LISTENING) { SetState(ST_MUSIC); PlayAnim(A_DANCE, true); }
                else if (spState == 0 && state == ST_MUSIC) { SetState(ST_LISTENING); PlayAnim(BaseAnim(), true); }
            }
        }
        // arka plan müzik işleri + Spotify'da şu an çalan (bağlıysa)
        PollMusic(t);
        if (SpotifyApi() && hpOn && t > nextNowPoll) { music_spotify_poll_now(); nextNowPoll = t + 2.5; }

        // isabet testleri
        bool overPanel = panel != PANEL_NONE && CheckCollisionPointRec(mouse, PanelBounds());
        bool inRoom = !zoomed && !overPanel;
        int hoverSlot = -1;
        if (inRoom) for (int i = 0; i < MAX_GAMES; i++) if (CheckCollisionPointRec(mouse, SlotRect(i))) hoverSlot = i;
        BoundingBox monBox = { Vector3Subtract(MON_CENTER, Vector3Scale(MON_SIZE, 0.5f)), Vector3Add(MON_CENTER, Vector3Scale(MON_SIZE, 0.5f)) };
        bool rayMon = inRoom && GetRayCollisionBox(ray, monBox).hit;
        bool rayHp = inRoom && GetRayCollisionSphere(ray, hpOn ? headCenter : Vector3Add(hpPos, (Vector3){0, 0.3f, 0}), hpOn ? 1.6f : 1.4f).hit;
        BoundingBox robotBox = { Vector3Add(ROBOT_POS, (Vector3){-1.0f, 0, -0.8f}), Vector3Add(ROBOT_POS, (Vector3){1.0f, 3.0f, 0.8f}) };
        bool rayRobot = inRoom && GetRayCollisionBox(ray, robotBox).hit;
        bool rayHead = inRoom && GetRayCollisionSphere(ray, headCenter, 1.3f).hit;
        BoundingBox palBox = { Vector3Subtract(PALETTE_POS, (Vector3){ 0.7f, 0.55f, 0.1f }), Vector3Add(PALETTE_POS, (Vector3){ 0.7f, 0.55f, 0.3f }) };
        bool rayPal = inRoom && GetRayCollisionBox(ray, palBox).hit;
        BoundingBox cabBox = { { CAB_POS.x - CAB_SIZE.x / 2, CAB_POS.y - 0.1f, CAB_POS.z - CAB_SIZE.z / 2 }, { CAB_POS.x + CAB_SIZE.x / 2, CAB_POS.y + CAB_SIZE.y + 0.12f, CAB_POS.z + CAB_SIZE.z / 2 } };
        bool rayCab = inRoom && GetRayCollisionBox(ray, cabBox).hit;
        bool rayBall = inRoom && GetRayCollisionSphere(ray, ballPos, BALL_R * 1.5f).hit;
        bool rayDisco = inRoom && GetRayCollisionSphere(ray, DISCO_POS, 0.42f).hit;
        BoundingBox lampBox = { { LAMP_POS.x - 0.75f, 0, LAMP_POS.z - 0.75f }, { LAMP_POS.x + 0.75f, 5.9f, LAMP_POS.z + 0.75f } };
        bool rayLamp = inRoom && GetRayCollisionBox(ray, lampBox).hit;
        BoundingBox plantBox = { { PLANT_POS.x - 0.5f, PLANT_POS.y, PLANT_POS.z - 0.45f }, { PLANT_POS.x + 0.5f, PLANT_POS.y + 1.5f, PLANT_POS.z + 0.45f } };
        bool rayPlant = inRoom && GetRayCollisionBox(ray, plantBox).hit;
        BoundingBox caseBox = { { 6.5f, 0, -1.85f }, { 7.5f, 2.0f, 0.1f } };
        bool rayCase = inRoom && GetRayCollisionBox(ray, caseBox).hit;
        monMouseValid = zoomed && MonitorUV(ray, &monMouse);
        int monHot = monMouseValid ? MonHit(monMouse) : MH_NONE;
        Rectangle xb = CloseRect(), gb = GearRect();
        bool overButtons = CheckCollisionPointRec(mouse, xb) || CheckCollisionPointRec(mouse, gb);

        // dosya bırakma: dolabın üstüne ya da dolap açıkken -> dolap, yoksa oyun envanteri
        if (IsFileDropped()) {
            FilePathList fl = LoadDroppedFiles();
            bool toCab = panel == PANEL_CABINET || (!zoomed && GetRayCollisionBox(ray, cabBox).hit);
            int added = 0;
            for (unsigned i = 0; i < fl.count; i++) added += toCab ? AddApp(fl.paths[i], true) : AddGame(fl.paths[i], true);
            UnloadDroppedFiles(fl);
            if (added) {
                Toast(toCab ? "Dolaba eklendi! Dolaba tıklayıp aç" : "Envantere eklendi! Monitöre sürükleyip oyna");
                if (toCab) panel = PANEL_CABINET;
                PlayAnim(A_THUMBS, false); QueueAnim(BaseAnim(), true);
            }
        }

        // klavye: Esc, arama kutusu, 1..0
        if (IsKeyPressed(KEY_ESCAPE)) {
            if (zoomed && monSetup) { if (music_auth_busy()) music_spotify_cancel(); monSetup = false; inFocus = IN_SEARCH; }
            else if (zoomed && resState != RES_NONE) { ClearResults(); resState = RES_NONE; resGen++; }
            else if (panel != PANEL_NONE) panel = PANEL_NONE;
            else if (zoomed) { zoomed = false; inFocus = IN_NONE; }
        }
        if (zoomed && resState == RES_SHOWN && monMouseValid) {          // sonuç listesinde tekerlek
            float wh = GetMouseWheelMove();
            if (wh != 0) {
                resScroll -= wh > 0 ? 1 : -1;
                int mx = resCount > RES_ROWS ? resCount - RES_ROWS : 0;
                resScroll = resScroll < 0 ? 0 : resScroll > mx ? mx : resScroll;
            }
        }
        if (zoomed && monSetup && inFocus == IN_CLIENT) { if (TextInput(clientBuf, sizeof clientBuf) && !music_auth_busy()) StartSpotifyConnect(); }
        else if (zoomed && inFocus == IN_SEARCH) { if (TextInput(searchBuf, sizeof searchBuf)) MusicSearch(); }
        else {
            while (GetCharPressed() > 0) {}               // arama dışında basılan harfleri at
            for (int k = 0; k < 10; k++) {
                int key = k == 9 ? KEY_ZERO : KEY_ONE + k;
                if (IsKeyPressed(key) && k < gameCount && state != ST_LAUNCHING) LaunchGame(k);
            }
        }

        // --- bas ---
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            pressAt = mouse;
            if (CheckCollisionPointRec(mouse, xb)) break;
            if (CheckCollisionPointRec(mouse, gb)) panel = panel == PANEL_SETTINGS ? PANEL_NONE : PANEL_SETTINGS;
            else if (panel != PANEL_NONE) {
                if (!overPanel) panel = PANEL_NONE;               // dışarı tıklamak paneli kapatır
                else if (panel == PANEL_SETTINGS) { for (int i = 0; i < PANEL_ROWS; i++) if (CheckCollisionPointRec(mouse, PanelRow(i))) PanelClick(i); }
                else if (panel == PANEL_PALETTE) { if (PaletteInput(mouse, true)) { SaveSettings(); palDrag = true; } }
                else if (panel == PANEL_CABINET) { for (int i = 0; i < appCount; i++) if (CheckCollisionPointRec(mouse, CabSlot(i))) LaunchApp(i); }
            }
            else if (zoomed) {
                if (monMouseValid) MonitorClick(monHot, t);
                else { zoomed = false; inFocus = IN_NONE; }     // ekranın dışı: odaya dön
            }
            else if (hoverSlot >= 0 && hoverSlot < gameCount) { dragGame = hoverSlot; }
            else if (rayHp && state != ST_LAUNCHING) {
                hpDrag = true;
                Vector3 n = Vector3Normalize(Vector3Subtract(cam.position, cam.target));
                float den = Vector3DotProduct(ray.direction, n);
                float tt = Vector3DotProduct(Vector3Subtract(hpPos, ray.position), n) / den;
                hpGrab = Vector3Subtract(Vector3Add(ray.position, Vector3Scale(ray.direction, tt)), hpPos);
            }
            else if (rayBall) {
                ballDrag = true;
                Vector3 n = Vector3Normalize(Vector3Subtract(cam.position, cam.target));
                float den = Vector3DotProduct(ray.direction, n);
                float tt = Vector3DotProduct(Vector3Subtract(ballPos, ray.position), n) / den;
                ballGrab = Vector3Subtract(Vector3Add(ray.position, Vector3Scale(ray.direction, tt)), ballPos);
                ballVel = (Vector3){ 0 };
            }
            else if (rayPal) panel = PANEL_PALETTE;
            else if (rayCab) panel = PANEL_CABINET;
            else if (rayDisco) ToggleDisco();
            else if (rayLamp) ToggleLamp();
            else if (rayPlant) WaterPlant(t);
            else if (rayCase) CycleRgb();
            else if (rayMon && hpOn) { zoomed = true; inFocus = IN_SEARCH; }
            else if (rayMon) Toast("Kulaklığı robota tak: müzik uygulaması burada açılır");
            else if (rayRobot && state == ST_IDLE && !justWoke) { PlayAnim(A_WAVE, false); QueueAnim(A_IDLE, true); }
        }
        if (palDrag) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && panel == PANEL_PALETTE) PaletteInput(mouse, false);
            else { palDrag = false; SaveSettings(); }
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
            if (zoomed) { zoomed = false; inFocus = IN_NONE; }
            else if (panel == PANEL_CABINET && overPanel) {
                for (int i = 0; i < appCount; i++) if (CheckCollisionPointRec(mouse, CabSlot(i))) { Toast("Dolaptan kaldırıldı"); RemoveEntry(apps, &appCount, i, appsPath); break; }
            }
            else if (hoverSlot >= 0 && hoverSlot < gameCount && dragGame < 0) { Toast("Envanterden kaldırıldı"); RemoveEntry(games, &gameCount, hoverSlot, savePath); }
        }

        // --- sürükle ---
        if (dragGame >= 0) dragMouse = mouse;
        if (hpDrag) {
            Vector3 n = Vector3Normalize(Vector3Subtract(cam.position, cam.target));
            Vector3 p0 = { 0, 0, 1.6f };
            float den = Vector3DotProduct(ray.direction, n);
            if (fabsf(den) > 1e-4f) {
                float tt = Vector3DotProduct(Vector3Subtract(p0, ray.position), n) / den;
                Vector3 target = Vector3Subtract(Vector3Add(ray.position, Vector3Scale(ray.direction, tt)), hpGrab);
                hpVel = Vector3Scale(Vector3Subtract(target, hpPos), 1.0f / fmaxf(dt, 1e-3f));
                hpPos = target;
            }
            // sürüklerken hafif sallansın
            hpRot = QuaternionSlerp(hpRot, QuaternionFromEuler(0, 0, ClampF(-hpVel.x * 0.03f, -0.5f, 0.5f)), 1 - expf(-10 * dt));
        }
        if (ballDrag) {                                     // topu kameraya dik düzlemde taşı
            Vector3 n = Vector3Normalize(Vector3Subtract(cam.position, cam.target));
            float den = Vector3DotProduct(ray.direction, n);
            if (fabsf(den) > 1e-4f) {
                float tt = Vector3DotProduct(Vector3Subtract(ballPos, ray.position), n) / den;
                Vector3 target = Vector3Subtract(Vector3Add(ray.position, Vector3Scale(ray.direction, tt)), ballGrab);
                target.y = fmaxf(target.y, BALL_R);
                target.z = ClampF(target.z, WALL_Z + BALL_R, 1.4f);
                Vector3 v = Vector3Scale(Vector3Subtract(target, ballPos), 1.0f / fmaxf(dt, 1e-3f));
                ballVel = Vector3Lerp(ballVel, v, 0.5f);           // fırlatma hızı (yumuşatılmış)
                ballPos = target;
            }
        }

        // --- bırak ---
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            bool click = Vector2Distance(mouse, pressAt) < 6;
            if (ballDrag) {
                ballDrag = false;
                if (click) ballVel = (Vector3){ GetRandomValue(-30, 30) / 10.0f, 9.0f, GetRandomValue(-20, 10) / 10.0f };   // zıplat
                else if (Vector3Length(ballVel) > 20) ballVel = Vector3Scale(Vector3Normalize(ballVel), 20);
            }
            if (hpDrag) {
                hpDrag = false;
                Vector2 hs = GetWorldToScreen(hpPos, cam), hc = GetWorldToScreen(headCenter, cam);
                bool nearHead = Vector3Distance(hpPos, headCenter) < 1.9f || Vector2Distance(hs, hc) < 130 * ui;
                if (click && hpOn) MusicPlayPause(t);
                else if (nearHead) {
                    if (!hpOn) {
                        hpOn = true; hpEquipT = t;
                        SetState(ST_LISTENING);
                        PlayAnim(A_YES, false); QueueAnim(A_IDLE, true);
                        spIgnoreUntil = t + 1.7;          // "evet" animasyonu bitsin, sonra dansa geç
                        nextSpotify = 0;
                        zoomed = true; inFocus = IN_SEARCH; panel = PANEL_NONE;      // PC'ye yaklaş, müzik uygulaması açılsın
                        Toast("Müzik uygulaması monitörde — ara ya da Oynat'a bas");
                    }
                } else if (hpOn) {
                    hpOn = false;
                    bool playing = (cfg.music == 0 && spState >= 0 && t > spIgnoreUntil) ? spState == 1 : state == ST_MUSIC;
                    if (playing) { plat_media_key(0); spIgnoreUntil = t + 1.5; }
                    zoomed = false; inFocus = IN_NONE;
                    SetState(ST_IDLE);
                    PlayAnim(A_NO, false); QueueAnim(BaseAnim(), true);
                }
            }
            if (dragGame >= 0) {
                if (rayMon && state != ST_LAUNCHING) LaunchGame(dragGame);
                dragGame = -1;
            }
        }

        // --- sevme: fareyi kafanın üstünde sağa-sola gezdir ---
        if (rayHead && !hpDrag && dragGame < 0 && !IsMouseButtonDown(MOUSE_BUTTON_LEFT) && fabsf(md.x) > 2 * ui && state != ST_LAUNCHING) {
            float sg = md.x > 0 ? 1.0f : -1.0f;
            if (sg != petDir) { petCount = t - petT < 0.5 ? petCount + 1 : 1; petDir = sg; petT = t; }
            if (petCount >= 5 && t > petCooldown) {
                petCount = 0; petCooldown = t + 2.0;
                SpawnHearts(5);
                if (state == ST_IDLE || state == ST_LISTENING) { PlayAnim(A_YES, false); QueueAnim(BaseAnim(), true); }
            }
        }

        // --- boşta davranışlar ---
        bool calm = state == ST_IDLE && curLoop && qn == 0 && blendT >= 1 && !hpDrag && dragGame < 0 && panel == PANEL_NONE && !zoomed && !disco;
        double napAfter = lt.tm_hour < 6 ? 60 : 180;          // gece daha çabuk uyuklar
        if (calm && t - lastActivity > napAfter && t - stateT0 > napAfter) {
            SetState(ST_NAP); PlayAnim(A_SIT, false);
        } else if (calm && t > nextEmote) {
            int pick = GetRandomValue(0, 2);
            PlayAnim(pick == 0 ? A_WAVE : pick == 1 ? A_THUMBS : A_YES, false); QueueAnim(A_IDLE, true);
            nextEmote = t + GetRandomValue(60, 150);
        }
        if (lt.tm_hour >= 1 && lt.tm_hour < 5 && lateDay != lt.tm_yday && t - lastActivity < 5) {
            lateDay = lt.tm_yday; Toast("Saat geç oldu — biraz dinlenmeye ne dersin?");
        }

        // --- kafa nereye baksın ---
        Vector3 lookT = { 0 }; const Vector3 *look = NULL;
        if (state == ST_IDLE || state == ST_LISTENING) {
            if (zoomed) { lookT = MON_CENTER; look = &lookT; }  // sen müzik seçerken o da ekrana bakar
            else if (ballDrag || Vector3Length(ballVel) > 1.0f) { lookT = ballPos; look = &lookT; }   // topu gözüyle takip eder
            else if (!onScreen || t - lastActivity > 6) {      // fare yoksa etrafı süzsün
                if (t > nextLook) {
                    Vector3 spots[] = { MON_CENTER, { -2.4f, 5.4f, WALL_Z }, PALETTE_POS, cam.position, { CAB_POS.x, CAB_POS.y + 1, CAB_POS.z }, ballPos };
                    autoLook = spots[GetRandomValue(0, 5)];
                    nextLook = t + GetRandomValue(20, 50) / 10.0;
                }
                lookT = autoLook; look = &lookT;
            } else {                                            // fareyi takip et
                Vector3 n = Vector3Normalize(Vector3Subtract(cam.position, cam.target));
                float den = Vector3DotProduct(ray.direction, n);
                if (fabsf(den) > 1e-4f) {
                    float tt = Vector3DotProduct(Vector3Subtract((Vector3){ 0, 0, 3.0f }, ray.position), n) / den;
                    lookT = Vector3Add(ray.position, Vector3Scale(ray.direction, tt)); look = &lookT;
                }
            }
        }

        // --- kulaklık fiziği ---
        UpdateRobot(dt, look);
        if (!hpDrag) {
            Vector3 target; Quaternion trot;
            if (hpOn) {
                target = headCenter;
                Matrix hm = headM; hm.m12 = hm.m13 = hm.m14 = 0;
                trot = QuaternionFromMatrix(hm);
            } else {
                target = (Vector3){ STAND_POS.x, STAND_POS.y + STAND_H - BAND_RY + 0.02f, STAND_POS.z };
                trot = QuaternionIdentity();
            }
            if (hpOn && t - hpEquipT > 0.35) { hpPos = target; hpVel = (Vector3){0}; hpRot = trot; }
            else {
                const float k = 160, c = 2 * sqrtf(k) * 0.5f;       // sönümlü yay: x'' = -k(x-h) - c x'
                float sdt = fminf(dt, 1.0f / 30.0f);                // yay kararlı kalsın
                Vector3 a = Vector3Subtract(Vector3Scale(Vector3Subtract(target, hpPos), k), Vector3Scale(hpVel, c));
                hpVel = Vector3Add(hpVel, Vector3Scale(a, sdt));
                hpPos = Vector3Add(hpPos, Vector3Scale(hpVel, sdt));
                hpRot = QuaternionSlerp(hpRot, trot, 1 - expf(-12 * dt));
            }
        }

        UpdateBall(dt, t);

        // --- dolap kapakları ---
        float doorTarget = panel == PANEL_CABINET ? 1.0f : 0.0f, doorPrev = doorA;
        doorA += (doorTarget - doorA) * (1 - expf(-6 * dt));
        if (fabsf(doorA - doorTarget) < 0.002f) doorA = doorTarget;

        // --- notalar + kalpler ---
        if ((state == ST_MUSIC || (disco && state != ST_NAP)) && t > nextNote) {
            nextNote = t + 0.45;
            for (int i = 0; i < MAX_NOTES; i++) if (notes[i].life <= 0) {
                float side = GetRandomValue(0, 1) ? 1.3f : -1.3f;
                notes[i] = (Note){ Vector3Add(headCenter, (Vector3){ side, 0.2f, 0 }), 2.4f, side * 0.25f, 0 };
                break;
            }
        }
        for (int i = 0; i < MAX_NOTES; i++) if (notes[i].life > 0) {
            notes[i].life -= dt; notes[i].p.y += (notes[i].kind == 2 ? -2.6f : notes[i].kind ? 1.3f : 0.9f) * dt; notes[i].p.x += notes[i].drift * dt;
        }

        if (state == ST_LAUNCHING && t - stateT0 > 1.4) EnterSleep();

        // imleç + ipucu
        const char *prompt = NULL;
        bool monHover = dragGame >= 0 && rayMon;
        if (hpDrag) prompt = hpOn ? "Çıkarmak için uzağa bırak" : "Robotun kafasına bırak";
        else if (dragGame >= 0) prompt = rayMon ? "Bırak → oyunu başlat" : "Monitöre sürükle";
        else if (rayHp) prompt = hpOn ? (state == ST_MUSIC ? "Tıkla: duraklat  •  Sürükle: çıkar" : "Tıkla: müziği başlat") : "Sürükle: robota tak";
        else if (ballDrag) prompt = "Bırak: fırlat";
        else if (rayBall) prompt = "Sürükle ve fırlat  •  Tıkla: zıplat";
        else if (rayPal) prompt = "Tıkla: renk paleti (duvar, robot, neon, lamba)";
        else if (rayCab) prompt = "Tıkla: uygulama dolabı  •  Dosya bırak: dolaba ekle";
        else if (rayDisco) prompt = disco ? "Tıkla: diskoyu kapat" : "Tıkla: disko topu!";
        else if (rayLamp) prompt = cfg.lampOff ? "Tıkla: lambayı aç" : "Tıkla: lambayı kapat  •  Rengi: palet";
        else if (rayPlant) prompt = "Tıkla: bitkiyi sula";
        else if (rayCase) prompt = "Tıkla: kasa ışığı modu";
        else if (rayMon && hpOn) prompt = "Tıkla: müzik uygulaması";
        else if (rayRobot && state == ST_IDLE) prompt = "Tıkla: selam ver  •  Kafasında gezdir: sev";
        bool cabHover = false;
        if (panel == PANEL_CABINET && overPanel) for (int i = 0; i < appCount; i++) cabHover |= CheckCollisionPointRec(mouse, CabSlot(i));
        bool interactive = prompt != NULL || (hoverSlot >= 0 && hoverSlot < gameCount) || overButtons || cabHover ||
                           (panel == PANEL_SETTINGS && overPanel) || (panel == PANEL_PALETTE && overPanel) || (zoomed && monHot != MH_NONE);
        int cursor = hpDrag || dragGame >= 0 || ballDrag ? MOUSE_CURSOR_RESIZE_ALL : (zoomed && (monHot == MH_SEARCH || monHot == MH_S_INPUT)) ? MOUSE_CURSOR_IBEAM : interactive ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT;
        SetMouseCursor(cursor);

        // dinamik FPS: hareket/geçişte 60, normalde 50, fare başka ekrandayken 30, uyuklarken 20
        bool busy = hpDrag || dragGame >= 0 || Vector3Length(hpVel) > 0.05f || state == ST_LAUNCHING || blendT < 1 ||
                    zoomT != zPrev || doorA != doorPrev || palDrag || ballDrag || Vector3Length(ballVel) > 0.05f;
        int want = busy ? 60 : state == ST_NAP ? 20 : (!onScreen && t - lastActivity > 5) ? 30 : 50;
        if (want != fps) { fps = want; SetTargetFPS(fps); }

        RenderFrame(t, monHover, hoverSlot, prompt);
#ifdef PREVIEW
        PREVIEW_HOOK
#endif
    }

    plat_power_save(0);
    if (runProc) plat_proc_close(runProc);
    for (int i = 0; i < gameCount; i++) if (games[i].hasIcon) UnloadTexture(games[i].icon);
    for (int i = 0; i < appCount; i++) if (apps[i].hasIcon) UnloadTexture(apps[i].icon);
    UnloadModelAnimations(anims, animCount);
    UnloadModel(robot);
    MemFree(pose); MemFree(fromPose);
    UnloadShader(depthSh);
    UnloadShader(lit);
    CloseWindow();
    return 0;
}
