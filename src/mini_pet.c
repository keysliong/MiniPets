/*
 *  mini_pet.c  —  MiniPets: твоё фото прыгает по панели задач и болтает.
 *
 *  Чистый C (Win32 API + WIC для декодирования картинок). Без сторонних библиотек.
 *  Сборка: см. build.bat   (gcc из MinGW-w64)
 *
 *  Интерфейс в стиле Material You (Material 3): палитра строится из цвета
 *  фото питомца (или акцента Windows), слайдеры/переключатели/кнопки/меню —
 *  по гайдлайнам M3, с state-слоями и ripple.
 *
 *  Управление:
 *    ЛКМ по питомцу          — подбросить
 *    зажать ЛКМ и кинуть      — бросок (скорость и закрутка от движения мыши)
 *    ПКМ                      — меню
 *    перетащить файл картинки на питомца — загрузить фото
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <winreg.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <objbase.h>
#include <propidl.h>
#include <mmdeviceapi.h>        /* реакции: громкость системы */
#include <endpointvolume.h>

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <math.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/*  Константы                                                          */
/* ------------------------------------------------------------------ */

#define APP_TITLE      L"MiniPets"
#define TIMER_TICK     1
#define TIMER_UI       2
#define TIMER_MENU     3
#define TICK_MS        15

#define IDM_PHOTO      101
#define IDM_SETTINGS   102
#define IDM_WORDS      103
#define IDM_SAY        104
#define IDM_PAUSE      105
#define IDM_EXIT       106
#define IDM_NEWPET     107
#define IDM_REMOVE     108
#define IDM_MYPETS     109
#define IDM_FEED       110
#define IDM_FEED1      111
#define IDM_FEED2      112
#define IDM_FEED3      113
#define IDM_FEED4      114
#define IDM_FEED5      115
#define IDM_FEED6      116
#define IDM_REMIND     117
#define IDM_BALL       118

#define WM_APP_CMD     (WM_APP + 1)

#define PI  3.14159265358979323846
#define TAU (2.0 * PI)

#include "lang.h"

static int g_lang = LANG_RU;
#define T(id) (kLang[g_lang].s[id])

/* ------------------------------------------------------------------ */
/*  Типы                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    int w, h;
    uint32_t *px;          /* 0xAARRGGBB */
} Bitmap32;

#ifdef MP_RUST
/* графическое ядро на Rust (rust/src/lib.rs) */
extern void mp_blit_pm(uint32_t *dst, int dw, int dh, const Bitmap32 *s,
                       double spx, double spy, double dpx, double dpy,
                       double ang, double sx, double sy, uint32_t alpha);
extern void mp_premultiply(uint32_t *px, size_t n);
extern void mp_resize_area(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh, float *tmp);
#endif

typedef struct {
    int size;
    int speed;
    int jump;
    int gravity;
    int bounce;
    int phraseEvery;
    int phraseFor;
    int bubble;          /* размер облачка, % */
    int opacity;
    int frame;
    int turn;
    int topmost;
    int dyncolor;          /* цвета интерфейса из фото (Material You) */
    int persona;           /* характер: 0 весельчак, 1 ворчун, 2 соня, 3 непоседа */
    wchar_t name[32];      /* имя; пусто — имя по умолчанию для языка */
    wchar_t image[MAX_PATH];
} Config;

enum { MODE_IDLE = 0, MODE_WALK = 1 };

typedef struct {
    double x, y;           /* центр спрайта (экранные px) */
    double vx, vy;
    double ang, angVel;
    double sq, sqVel;      /* squash-пружина */
    int onGround;
    int dragging;
    int paused;
    int mode;
    double modeTimer;
    int dir;
    double phase;
    double bob;
    int facing;
    double face;
    double crouch;
    double stun;
    int talk, talkFace;    /* болтает с другим питомцем */
} Pet;

typedef struct { RECT mon, work; } MonInfo;

typedef struct { HDC dc; HBITMAP bmp; HGDIOBJ old; uint32_t *bits; int w, h; } LayerSurf;

typedef struct { double r, g, b; } Col;

/* ------------------------------------------------------------------ */
/*  Глобальные переменные                                              */
/* ------------------------------------------------------------------ */

static HINSTANCE g_inst;
static HWND      g_host;           /* скрытое окно-хозяин: общий таймер и системные сообщения */
static int       g_autostart = 0;
static int       g_talkOn = 1;     /* питомцы болтают друг с другом */
static int       g_hats = 1;       /* праздничные шапки */
static int       g_sleepOn = 1;    /* ночью питомцы спят */
static int       g_fsHide = 1;     /* прятаться, когда окно на весь экран (F11, игры) */
static int       g_noSave = 0;     /* тестовый режим: ничего не пишем в ini */

static wchar_t g_exeDir[MAX_PATH];
static wchar_t g_iniPath[MAX_PATH];
static wchar_t g_wordsPath[MAX_PATH];
static wchar_t g_dlgPath[MAX_PATH];

/* фразы (общие для всех) */
static wchar_t  *g_words[512];
static int       g_wordCount = 0;
static FILETIME  g_wordsTime;
static int       g_wordsTimeValid = 0;

#define BMAXCH 512
#define BMAXLN 24

/* время */
static double    g_now = 0.0;
static LARGE_INTEGER g_qpcFreq;
static LARGE_INTEGER g_lastTick;

/* мониторы */
static MonInfo   g_mons[16];
static int       g_monN = 0;
static double    g_monAt = -100.0;
static RECT      g_virt;

/* drag */
typedef struct { double x, y, t; } DragSample;
static int        g_dragActive = 0, g_dragMoved = 0;
static POINT      g_dragPt;
static double     g_dragDX, g_dragDY;
static DragSample g_ds[32];
static int        g_dsN = 0, g_dsI = 0;
static double     g_dragVX = 0.0;

/* окна интерфейса */
static HWND  g_settings;
static HWND  g_menu;
static int   g_uiDpi = 96;
static HDC   g_textDC;

static wchar_t g_fontName[LF_FACESIZE] = L"Segoe UI";   /* шрифт фраз и интерфейса */
static int     g_fontVer = 1;
static wchar_t g_faceIcon[LF_FACESIZE] = L"Segoe MDL2 Assets";
#define g_faceText g_fontName
#define g_faceDisp g_fontName

static int g_seed = 1;

/* ------------------------------------------------------------------ */
/*  Мелкие утилиты                                                     */
/* ------------------------------------------------------------------ */

static double frand(void)
{
    g_seed = (int)((unsigned)g_seed * 1103515245u + 12345u);
    return (double)((unsigned)(g_seed >> 8) & 0xFFFFu) / 65536.0;
}

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int imax(int a, int b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }
static double lerp(double a, double b, double t) { return a + (b - a) * t; }

static double now_sec(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)g_qpcFreq.QuadPart;
}

static double ease_out_cubic(double t)
{
    t = clampd(t, 0.0, 1.0);
    double u = 1.0 - t;
    return 1.0 - u * u * u;
}

/* M3 «emphasized decelerate» (приближение) */
static double ease_emph(double t)
{
    t = clampd(t, 0.0, 1.0);
    return 1.0 - pow(1.0 - t, 4.0);
}

static double ease_in_cubic(double t)
{
    t = clampd(t, 0.0, 1.0);
    return t * t * t;
}

/* недодемпфированная пружина 0 -> 1 (M3 Expressive spatial spring) */
static double spring01(double t, double w, double z)
{
    if (t <= 0.0) return 0.0;
    double wd = w * sqrt(1.0 - z * z);
    return 1.0 - exp(-z * w * t) * (cos(wd * t) + (z * w / wd) * sin(wd * t));
}

static int approach(double *v, double target, double rate, double dt)
{
    double old = *v;
    *v += (target - *v) * clampd(dt * rate, 0.0, 1.0);
    if (fabs(*v - target) < 0.002) *v = target;
    return fabs(*v - old) > 0.0005;
}

static int S(double v) { return (int)floor(v * g_uiDpi / 96.0 + 0.5); }

/* ------------------------------------------------------------------ */
/*  Пиксели                                                            */
/* ------------------------------------------------------------------ */

static void bmp_alloc(Bitmap32 *b, int w, int h)
{
    if (b->px && b->w == w && b->h == h) {
        memset(b->px, 0, (size_t)w * h * 4);
        return;
    }
    free(b->px);
    b->px = (uint32_t *)calloc((size_t)w * h, 4);
    b->w = b->px ? w : 0;
    b->h = b->px ? h : 0;
}

static void bmp_free(Bitmap32 *b)
{
    free(b->px);
    b->px = NULL;
    b->w = b->h = 0;
}

/* наложение цвета (straight alpha) — для интерфейса */
static void px_over(Bitmap32 *b, int x, int y, double r, double g, double bb, double a)
{
    if (!b->px || x < 0 || y < 0 || x >= b->w || y >= b->h) return;
    if (a <= 0.0) return;
    if (a > 1.0) a = 1.0;

    uint32_t *p = &b->px[(size_t)y * b->w + x];
    uint32_t v = *p;
    uint32_t dA = v >> 24;
    if (dA == 0 || a >= 0.999) {
        uint32_t A = dA == 0 ? (uint32_t)(a * 255.0 + 0.5) : 255;
        if (dA != 0) A = (uint32_t)clampd((a + dA / 255.0 * (1.0 - a)) * 255.0 + 0.5, 0, 255);
        *p = (A << 24) | ((uint32_t)clampd(r + 0.5, 0, 255) << 16) |
             ((uint32_t)clampd(g + 0.5, 0, 255) << 8) | (uint32_t)clampd(bb + 0.5, 0, 255);
        return;
    }
    double da = dA / 255.0;
    double oa = a + da * (1.0 - a);
    double k = da * (1.0 - a);
    double orr = (r * a + ((v >> 16) & 255) * k) / oa;
    double og  = (g * a + ((v >> 8) & 255) * k) / oa;
    double ob  = (bb * a + (v & 255) * k) / oa;
    *p = ((uint32_t)clampd(oa * 255.0 + 0.5, 0, 255) << 24) |
         ((uint32_t)clampd(orr + 0.5, 0, 255) << 16) |
         ((uint32_t)clampd(og + 0.5, 0, 255) << 8) |
         (uint32_t)clampd(ob + 0.5, 0, 255);
}

#define C3(c) (c).r, (c).g, (c).b

/* премультиплицированные операции (быстрый путь питомца) */
static inline uint32_t pm_scale(uint32_t p, uint32_t k /* 0..256 */)
{
    uint32_t rb = (((p & 0xFF00FFu) * k) >> 8) & 0xFF00FFu;
    uint32_t ag = (((p >> 8) & 0xFF00FFu) * k) & 0xFF00FF00u;
    return rb | ag;
}

static inline uint32_t pm_lerp(uint32_t a, uint32_t b, uint32_t f /* 0..256 */)
{
    uint32_t rb = ((((a & 0xFF00FFu) * (256 - f)) + ((b & 0xFF00FFu) * f)) >> 8) & 0xFF00FFu;
    uint32_t ag = ((((a >> 8) & 0xFF00FFu) * (256 - f)) + (((b >> 8) & 0xFF00FFu) * f)) & 0xFF00FF00u;
    return rb | ag;
}

static inline void pm_over(uint32_t *d, uint32_t s)
{
    uint32_t sa = s >> 24;
    if (sa == 0) return;
    if (sa == 255) { *d = s; return; }
    *d = s + pm_scale(*d, 256 - sa);
}

static void bmp_premultiply(Bitmap32 *b)
{
    size_t n = (size_t)b->w * b->h;
#ifdef MP_RUST
    mp_premultiply(b->px, n);
    return;
#endif
    for (size_t i = 0; i < n; i++) {
        uint32_t p = b->px[i];
        uint32_t a = p >> 24;
        if (a == 255) continue;
        if (a == 0) { b->px[i] = 0; continue; }
        b->px[i] = (a << 24)
                 | (((((p >> 16) & 255) * a + 127) / 255) << 16)
                 | (((((p >> 8) & 255) * a + 127) / 255) << 8)
                 | (((p & 255) * a + 127) / 255);
    }
}

/*
 *  Быстрый вывод премультиплицированной картинки с поворотом/масштабом
 *  (билинейно, в фиксированной точке). (spx, spy) — пивот в исходнике,
 *  (dpx, dpy) — куда он попадает в приёмнике. alpha: 0..256.
 */
static void blit_pm(uint32_t *dst, int dw, int dh, const Bitmap32 *s,
                    double spx, double spy, double dpx, double dpy,
                    double ang, double sx, double sy, uint32_t alpha)
{
#ifdef MP_RUST
    mp_blit_pm(dst, dw, dh, s, spx, spy, dpx, dpy, ang, sx, sy, alpha);
    return;
#endif
    if (!s->px || s->w < 1 || s->h < 1 || alpha == 0) return;
    if (fabs(sx) < 0.01) sx = sx < 0 ? -0.01 : 0.01;
    if (fabs(sy) < 0.01) sy = 0.01;

    /* быстрый путь: без поворота и масштаба */
    if (ang == 0.0 && sx == 1.0 && sy == 1.0) {
        int ox = (int)floor(dpx - spx + 0.5), oy = (int)floor(dpy - spy + 0.5);
        int y0 = imax(0, oy), y1 = imin(dh, oy + s->h);
        int x0 = imax(0, ox), x1 = imin(dw, ox + s->w);
        for (int y = y0; y < y1; y++) {
            const uint32_t *sr = s->px + (size_t)(y - oy) * s->w + (x0 - ox);
            uint32_t *dr = dst + (size_t)y * dw + x0;
            if (alpha >= 256) for (int x = 0; x < x1 - x0; x++) pm_over(&dr[x], sr[x]);
            else for (int x = 0; x < x1 - x0; x++) pm_over(&dr[x], pm_scale(sr[x], alpha));
        }
        return;
    }

    double ca = cos(ang), sa = sin(ang);
    double xs[4] = { -spx, s->w - spx, s->w - spx, -spx };
    double ys[4] = { -spy, -spy, s->h - spy, s->h - spy };
    double minx = 1e18, maxx = -1e18, miny = 1e18, maxy = -1e18;
    for (int i = 0; i < 4; i++) {
        double x = xs[i] * sx, y = ys[i] * sy;
        double X = x * ca - y * sa, Y = x * sa + y * ca;
        if (X < minx) minx = X;
        if (X > maxx) maxx = X;
        if (Y < miny) miny = Y;
        if (Y > maxy) maxy = Y;
    }
    int X0 = imax(0, (int)floor(dpx + minx) - 1), X1 = imin(dw, (int)ceil(dpx + maxx) + 1);
    int Y0 = imax(0, (int)floor(dpy + miny) - 1), Y1 = imin(dh, (int)ceil(dpy + maxy) + 1);
    if (X1 <= X0 || Y1 <= Y0) return;

    double dux = ca / sx, dvx = -sa / sy;
    double duy = sa / sx, dvy = ca / sy;
    int32_t dU = (int32_t)(dux * 65536.0), dV = (int32_t)(dvx * 65536.0);
    int sw = s->w, sh = s->h;

    for (int y = Y0; y < Y1; y++) {
        double ox = X0 + 0.5 - dpx, oy = y + 0.5 - dpy;
        double u = ox * dux + oy * duy + spx - 0.5;
        double v = ox * dvx + oy * dvy + spy - 0.5;
        int32_t U = (int32_t)floor(u * 65536.0), V = (int32_t)floor(v * 65536.0);
        uint32_t *dr = dst + (size_t)y * dw;
        for (int x = X0; x < X1; x++, U += dU, V += dV) {
            int iu = U >> 16, iv = V >> 16;
            if (iu < -1 || iv < -1 || iu >= sw || iv >= sh) continue;
            uint32_t fx = ((uint32_t)U >> 8) & 255, fy = ((uint32_t)V >> 8) & 255;
            uint32_t p00 = 0, p10 = 0, p01 = 0, p11 = 0;
            int in0 = iv >= 0, in1 = iv + 1 < sh, ix0 = iu >= 0, ix1 = iu + 1 < sw;
            const uint32_t *r0 = s->px + (size_t)iv * sw;
            if (in0) { if (ix0) p00 = r0[iu]; if (ix1) p10 = r0[iu + 1]; }
            if (in1) { const uint32_t *r1 = r0 + sw; if (ix0) p01 = r1[iu]; if (ix1) p11 = r1[iu + 1]; }
            if ((p00 | p10 | p01 | p11) == 0) continue;
            uint32_t c = pm_lerp(pm_lerp(p00, p10, fx), pm_lerp(p01, p11, fx), fy);
            if (alpha < 256) c = pm_scale(c, alpha);
            pm_over(&dr[x], c);
        }
    }
}

/* покрытие пикселя эллипсом (суперсэмплинг) — для нарисованного питомца */
static double cov_ellipse(double cx, double cy, double rx, double ry, int x, int y)
{
    if (rx <= 0 || ry <= 0) return 0.0;
    int hit = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            double dx = (x + (i + 0.5) / 4.0 - cx) / rx;
            double dy = (y + (j + 0.5) / 4.0 - cy) / ry;
            if (dx * dx + dy * dy <= 1.0) hit++;
        }
    return hit / 16.0;
}

/* ------------------------------------------------------------------ */
/*  SDF-фигуры                                                         */
/* ------------------------------------------------------------------ */

static double sd_rrect(double px, double py, double x0, double y0, double x1, double y1, double r)
{
    double cx = (x0 + x1) * 0.5, cy = (y0 + y1) * 0.5;
    double hx = (x1 - x0) * 0.5, hy = (y1 - y0) * 0.5;
    if (r > hx) r = hx;
    if (r > hy) r = hy;
    if (r < 0) r = 0;
    double qx = fabs(px - cx) - (hx - r);
    double qy = fabs(py - cy) - (hy - r);
    double mx = qx > 0 ? qx : 0, my = qy > 0 ? qy : 0;
    double in = qx > qy ? qx : qy;
    if (in > 0) in = 0;
    return sqrt(mx * mx + my * my) + in - r;
}

/* равнобедренный треугольник остриём вниз: остриё (tx,ty), полуширина hw, высота h */
static double sd_tri_down(double px, double py, double tx, double ty, double hw, double h)
{
    double x = fabs(px - tx), y = ty - py;
    double qx = hw, qy = h;
    double t = clampd((x * qx + y * qy) / (qx * qx + qy * qy), 0.0, 1.0);
    double ax = x - qx * t, ay = y - qy * t;
    double t2 = clampd(x / qx, 0.0, 1.0);
    double bx = x - qx * t2, by = y - qy;
    double d1 = ax * ax + ay * ay, s1 = -(x * qy - y * qx);
    double d2 = bx * bx + by * by, s2 = -(y - qy);
    double d = d1 < d2 ? d1 : d2;
    double sg = s1 < s2 ? s1 : s2;
    return -sqrt(d) * (sg > 0 ? 1.0 : (sg < 0 ? -1.0 : 0.0));
}

static double smin(double a, double b, double k)
{
    if (k <= 0.0) return a < b ? a : b;
    double h = clampd(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return b * (1.0 - h) + a * h - k * h * (1.0 - h);
}

typedef struct { int tri; double x0, y0, x1, y1, r, k; } SdEl;
typedef struct { int n; SdEl e[4]; } Shape;

static void shape_rrect(Shape *s, double x0, double y0, double x1, double y1, double r)
{
    memset(s, 0, sizeof(*s));
    s->n = 1;
    s->e[0].x0 = x0; s->e[0].y0 = y0; s->e[0].x1 = x1; s->e[0].y1 = y1; s->e[0].r = r;
}

/* треугольник: (x0,y0) — остриё, x1 — полуширина, y1 — высота */
static void shape_add_tri(Shape *s, double tx, double ty, double hw, double h, double k)
{
    if (s->n >= 4) return;
    SdEl *e = &s->e[s->n++];
    e->tri = 1; e->x0 = tx; e->y0 = ty; e->x1 = hw; e->y1 = h; e->r = 0; e->k = k;
}

static double shape_sd(const Shape *s, double x, double y)
{
    double d = 1e9;
    for (int i = 0; i < s->n; i++) {
        const SdEl *e = &s->e[i];
        double di = e->tri ? sd_tri_down(x, y, e->x0, e->y0, e->x1, e->y1)
                           : sd_rrect(x, y, e->x0, e->y0, e->x1, e->y1, e->r);
        d = i ? smin(d, di, e->k) : di;
    }
    return d;
}

static void shape_bbox(const Shape *s, double *x0, double *y0, double *x1, double *y1)
{
    *x0 = *y0 = 1e9;
    *x1 = *y1 = -1e9;
    for (int i = 0; i < s->n; i++) {
        const SdEl *e = &s->e[i];
        double a0, b0, a1, b1;
        if (e->tri) { a0 = e->x0 - e->x1; a1 = e->x0 + e->x1; b0 = e->y0 - e->y1; b1 = e->y0; }
        else { a0 = e->x0; a1 = e->x1; b0 = e->y0; b1 = e->y1; }
        if (a0 < *x0) *x0 = a0;
        if (b0 < *y0) *y0 = b0;
        if (a1 > *x1) *x1 = a1;
        if (b1 > *y1) *y1 = b1;
    }
}

static void fill_shape(Bitmap32 *b, const Shape *s, double cr, double cg, double cb, double ca)
{
    if (ca <= 0.0) return;
    double x0, y0, x1, y1;
    shape_bbox(s, &x0, &y0, &x1, &y1);
    int X0 = imax(0, (int)floor(x0) - 1), Y0 = imax(0, (int)floor(y0) - 1);
    int X1 = imin(b->w, (int)ceil(x1) + 1), Y1 = imin(b->h, (int)ceil(y1) + 1);
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            double c = clampd(0.5 - shape_sd(s, x + 0.5, y + 0.5), 0.0, 1.0);
            if (c > 0.0) px_over(b, x, y, cr, cg, cb, ca * c);
        }
}

static void fill_rr(Bitmap32 *b, double x0, double y0, double x1, double y1, double r,
                    double cr, double cg, double cb, double ca)
{
    Shape s;
    shape_rrect(&s, x0, y0, x1, y1, r);
    fill_shape(b, &s, cr, cg, cb, ca);
}

static void stroke_rr(Bitmap32 *b, double x0, double y0, double x1, double y1, double r, double w,
                      double cr, double cg, double cb, double ca)
{
    int X0 = imax(0, (int)floor(x0) - 1), Y0 = imax(0, (int)floor(y0) - 1);
    int X1 = imin(b->w, (int)ceil(x1) + 1), Y1 = imin(b->h, (int)ceil(y1) + 1);
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            double d = sd_rrect(x + 0.5, y + 0.5, x0, y0, x1, y1, r);
            double c = clampd(0.5 - (fabs(d + w * 0.5) - w * 0.5), 0.0, 1.0);
            if (c > 0.0) px_over(b, x, y, cr, cg, cb, ca * c);
        }
}

/* мягкая тень (M3 elevation = key + ambient) */
static void shadow_shape(Bitmap32 *b, const Shape *s, double offY, double rad, double a)
{
    if (a <= 0.0 || rad <= 0.0) return;
    double x0, y0, x1, y1;
    shape_bbox(s, &x0, &y0, &x1, &y1);
    int X0 = imax(0, (int)floor(x0 - rad) - 1), Y0 = imax(0, (int)floor(y0 - rad + offY) - 1);
    int X1 = imin(b->w, (int)ceil(x1 + rad) + 1), Y1 = imin(b->h, (int)ceil(y1 + rad + offY) + 1);
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            double d = shape_sd(s, x + 0.5, y + 0.5 - offY);
            if (d >= rad) continue;
            double t = d < -rad ? 1.0 : 1.0 - (d + rad) / (2.0 * rad);
            t = clampd(t, 0.0, 1.0);
            px_over(b, x, y, 0, 0, 0, a * t * t * (3 - 2 * t));
        }
}

static void elevation(Bitmap32 *b, const Shape *s, int level, double k)
{
    if (level <= 0) return;
    shadow_shape(b, s, S(level * 1.0), S(level * 2.0 + 2), 0.10 * k);    /* ambient */
    shadow_shape(b, s, S(level * 2.0), S(level * 3.0 + 4), 0.16 * k);    /* key */
}

static void fill_circle(Bitmap32 *b, double cx, double cy, double r,
                        double cr, double cg, double cb, double ca)
{
    fill_rr(b, cx - r, cy - r, cx + r, cy + r, r, cr, cg, cb, ca);
}

/* ripple: круг из точки нажатия, обрезанный формой контрола */
static void fill_ripple(Bitmap32 *b, double x0, double y0, double x1, double y1, double rr,
                        double cx, double cy, double rad, double cr, double cg, double cb, double a)
{
    if (a <= 0.003 || rad <= 0.5) return;
    int X0 = imax(0, (int)floor(x0)), Y0 = imax(0, (int)floor(y0));
    int X1 = imin(b->w, (int)ceil(x1)), Y1 = imin(b->h, (int)ceil(y1));
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            double cs = clampd(0.5 - sd_rrect(x + 0.5, y + 0.5, x0, y0, x1, y1, rr), 0.0, 1.0);
            if (cs <= 0) continue;
            double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
            double cc = clampd(0.5 - (sqrt(dx * dx + dy * dy) - rad), 0.0, 1.0);
            if (cc > 0) px_over(b, x, y, cr, cg, cb, a * cs * cc);
        }
}

/* ------------------------------------------------------------------ */
/*  Слоистые поверхности                                               */
/* ------------------------------------------------------------------ */

static void lsurf_free(LayerSurf *s)
{
    if (s->dc) {
        if (s->old) SelectObject(s->dc, s->old);
        DeleteDC(s->dc);
    }
    if (s->bmp) DeleteObject(s->bmp);
    memset(s, 0, sizeof(*s));
}

static int lsurf_reserve(LayerSurf *s, int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (s->dc && s->w == w && s->h == h && s->bits) {
        memset(s->bits, 0, (size_t)w * h * 4);
        return 1;
    }
    lsurf_free(s);
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits) { DeleteDC(dc); return 0; }
    s->old = SelectObject(dc, bmp);
    s->dc = dc;
    s->bmp = bmp;
    s->bits = (uint32_t *)bits;
    s->w = w;
    s->h = h;
    memset(s->bits, 0, (size_t)w * h * 4);
    return 1;
}

static Bitmap32 lsurf_bitmap(LayerSurf *s)
{
    Bitmap32 b;
    b.w = s->w;
    b.h = s->h;
    b.px = s->bits;
    return b;
}

/* вывод уже премультиплицированной поверхности */
static void lsurf_present(LayerSurf *s, HWND hwnd, int x, int y, int alpha255)
{
    if (!s->dc || !hwnd) return;
    POINT src = {0, 0};
    POINT dst;
    dst.x = x;
    dst.y = y;
    SIZE sz;
    sz.cx = s->w;
    sz.cy = s->h;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)clampi(alpha255, 0, 255);
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, NULL, &dst, &sz, s->dc, &src, 0, &bf, ULW_ALPHA);
}

/* для интерфейса: рисуется в straight alpha, перед выводом премультиплицируем */
static void lsurf_upload(LayerSurf *s, HWND hwnd, int x, int y, int alpha255)
{
    if (!s->bits) return;
    Bitmap32 b = lsurf_bitmap(s);
    bmp_premultiply(&b);
    lsurf_present(s, hwnd, x, y, alpha255);
}

/* ------------------------------------------------------------------ */
/*  Material You: цвета                                                */
/* ------------------------------------------------------------------ */

static double srgb_to_lin(double c)
{
    c /= 255.0;
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double lin_to_srgb(double c)
{
    c = c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    return c * 255.0;
}

static double lab_f(double t) { return t > 0.008856 ? cbrt(t) : 7.787 * t + 16.0 / 116.0; }
static double lab_finv(double t) { double t3 = t * t * t; return t3 > 0.008856 ? t3 : (t - 16.0 / 116.0) / 7.787; }

static void rgb_to_lab(double r, double g, double b, double *L, double *A, double *B)
{
    double R = srgb_to_lin(r), G = srgb_to_lin(g), Bl = srgb_to_lin(b);
    double X = (0.4124 * R + 0.3576 * G + 0.1805 * Bl) / 0.95047;
    double Y = 0.2126 * R + 0.7152 * G + 0.0722 * Bl;
    double Z = (0.0193 * R + 0.1192 * G + 0.9505 * Bl) / 1.08883;
    double fx = lab_f(X), fy = lab_f(Y), fz = lab_f(Z);
    *L = 116.0 * fy - 16.0;
    *A = 500.0 * (fx - fy);
    *B = 200.0 * (fy - fz);
}

static int lab_to_rgb(double L, double A, double B, Col *out)
{
    double fy = (L + 16.0) / 116.0, fx = fy + A / 500.0, fz = fy - B / 200.0;
    double X = lab_finv(fx) * 0.95047, Y = lab_finv(fy), Z = lab_finv(fz) * 1.08883;
    double R = 3.2406 * X - 1.5372 * Y - 0.4986 * Z;
    double G = -0.9689 * X + 1.8758 * Y + 0.0415 * Z;
    double Bl = 0.0557 * X - 0.2040 * Y + 1.0570 * Z;
    int ok = R >= -0.001 && R <= 1.001 && G >= -0.001 && G <= 1.001 && Bl >= -0.001 && Bl <= 1.001;
    out->r = lin_to_srgb(clampd(R, 0, 1));
    out->g = lin_to_srgb(clampd(G, 0, 1));
    out->b = lin_to_srgb(clampd(Bl, 0, 1));
    return ok;
}

/* тон палитры: яркость t (0..100, как в M3), оттенок h, хрома c — с подгонкой в sRGB */
static Col tone(double h, double c, double t)
{
    Col o;
    if (lab_to_rgb(t, c * cos(h), c * sin(h), &o)) return o;
    double lo = 0, hi = c;
    for (int i = 0; i < 14; i++) {
        double m = (lo + hi) * 0.5;
        if (lab_to_rgb(t, m * cos(h), m * sin(h), &o)) lo = m; else hi = m;
    }
    lab_to_rgb(t, lo * cos(h), lo * sin(h), &o);
    return o;
}

typedef struct {
    int dark;
    Col primary, onPrimary, primaryC, onPrimaryC;
    Col secondaryC, onSecondaryC;
    Col tertiaryC, onTertiaryC;
    Col surface, surfLow, surfC, surfHigh, surfHighest;
    Col onSurface, onSurfaceVar, outline, outlineVar;
    Col invSurface, invOnSurface;
    Col error;
    Col bubble, onBubble;
} Scheme;

static int g_schemeVer = 0;

/* ------------------------------------------------------------------ */
/*  Всё, что у каждого питомца своё                                    */
/* ------------------------------------------------------------------ */

typedef struct PetInst {
    int index;                    /* номер секции в pet.ini */
    HWND hwnd;
    Config cfg;
    Pet pet;
    Scheme m3;                    /* своя палитра Material You — из своего фото */
    int seedValid;
    double seedH, seedC;
    Bitmap32 src, scaled, spritePM;
    int scaledH, scaledFrame, srcIsBlob, srcHasAlpha, imageVer;
    LayerSurf surf;
    int winX, winY, appliedTopmost;
    wchar_t bubbleText[512];
    int bubbleOn;
    double bubbleEnd, bubbleShownAt, bubbleHideAt, nextPhrase;
    int fsHidden;        /* спрятан из-за полноэкранного окна */
    double hunger;       /* 0 — сыт, 1 — очень голоден */
    double curX, curY, scareAt; /* курсор в прошлом кадре, когда пугался */
    int patting;         /* гладят: питомец жмурится и мурлычет */
    int sleeping;        /* спит (ночь) */
    double wakeUntil;    /* разбудили кликом — не засыпает до этого времени */
    double patStart, patEnd, patAt, heartsAt, eatUntil;
    HFONT bFont;
    int bFontPx, bFontVer;
    int bLines, bLineStart[BMAXLN], bLineLen[BMAXLN], bCharX1[BMAXCH];
    int bLineH, bTextW, bTextH;
    uint8_t *bMask;
    int bMaskW, bMaskH;
    int16_t *bCell;
    int bubDirty;
    Bitmap32 bubPM;
    double bubPivX, bubPivY;
    int bubTextX, bubTextY, bubTailOff, bubScheme;
    double lastAng, lastSx, lastSy;
    int lastBub, forceDraw, petCX, petCY;
    int lastFx;          /* сердечки в прошлом нарисованном кадре */
} PetInst;

#define MAX_PETS 8
static PetInst *g_pets[MAX_PETS];
static int      g_petN = 0;
static PetInst *P;                /* «текущий» питомец, с которым работает код ниже */

#define g_hwnd          (P->hwnd)
#define g_cfg           (P->cfg)
#define g_pet           (P->pet)
#define g_m3            (P->m3)
#define g_seedValid     (P->seedValid)
#define g_seedH         (P->seedH)
#define g_seedC         (P->seedC)
#define g_src           (P->src)
#define g_scaled        (P->scaled)
#define g_spritePM      (P->spritePM)
#define g_scaledH       (P->scaledH)
#define g_scaledFrame   (P->scaledFrame)
#define g_srcIsBlob     (P->srcIsBlob)
#define g_srcHasAlpha   (P->srcHasAlpha)
#define g_imageVer      (P->imageVer)
#define g_petSurf       (P->surf)
#define g_winX          (P->winX)
#define g_winY          (P->winY)
#define g_appliedTopmost (P->appliedTopmost)
#define g_bubbleText    (P->bubbleText)
#define g_bubbleOn      (P->bubbleOn)
#define g_bubbleEnd     (P->bubbleEnd)
#define g_bubbleShownAt (P->bubbleShownAt)
#define g_bubbleHideAt  (P->bubbleHideAt)
#define g_nextPhrase    (P->nextPhrase)
#define g_bFont         (P->bFont)
#define g_bFontPx       (P->bFontPx)
#define g_bLines        (P->bLines)
#define g_bLineStart    (P->bLineStart)
#define g_bLineLen      (P->bLineLen)
#define g_bCharX1       (P->bCharX1)
#define g_bLineH        (P->bLineH)
#define g_bTextW        (P->bTextW)
#define g_bTextH        (P->bTextH)
#define g_bMask         (P->bMask)
#define g_bMaskW        (P->bMaskW)
#define g_bMaskH        (P->bMaskH)
#define g_bCell         (P->bCell)
#define g_bubDirty      (P->bubDirty)
#define g_bubPM         (P->bubPM)
#define g_bubPivX       (P->bubPivX)
#define g_bubPivY       (P->bubPivY)
#define g_bubTextX      (P->bubTextX)
#define g_bubTextY      (P->bubTextY)
#define g_bubTailOff    (P->bubTailOff)
#define g_bubScheme     (P->bubScheme)
#define g_lastAng       (P->lastAng)
#define g_lastSx        (P->lastSx)
#define g_lastSy        (P->lastSy)
#define g_lastBub       (P->lastBub)
#define g_forceDraw     (P->forceDraw)
#define g_petCX         (P->petCX)
#define g_petCY         (P->petCY)

static PetInst *pet_alloc(int index)
{
    PetInst *p = (PetInst *)calloc(1, sizeof(PetInst));
    if (!p) return NULL;
    p->index = index;
    p->scaledH = -1;
    p->scaledFrame = -1;
    p->srcIsBlob = 1;
    p->winX = p->winY = INT32_MIN;
    p->appliedTopmost = -1;
    p->bubbleHideAt = -1.0;
    p->nextPhrase = 1.0;
    p->bubDirty = 1;
    p->bubTailOff = 1 << 30;
    p->bubScheme = -1;
    p->lastAng = p->lastSx = p->lastSy = 1e9;
    p->lastBub = -1;
    p->forceDraw = 1;
    p->patStart = -1.0;
    p->patEnd = -1.0;
    p->patAt = -1e9;
    p->heartsAt = -1e9;
    p->eatUntil = -1.0;
    return p;
}

static void pet_free(PetInst *p)
{
    if (!p) return;
    lsurf_free(&p->surf);
    bmp_free(&p->src);
    bmp_free(&p->scaled);
    bmp_free(&p->spritePM);
    bmp_free(&p->bubPM);
    free(p->bMask);
    free(p->bCell);
    if (p->bFont) DeleteObject(p->bFont);
    free(p);
}

static int pet_valid(const PetInst *p)
{
    if (!p) return 0;
    for (int i = 0; i < g_petN; i++)
        if (g_pets[i] == p) return 1;
    return 0;
}

/* вернуть «текущего» после вложенной обработки; если его удалили — взять первого */
static void P_restore(PetInst *sv)
{
    P = pet_valid(sv) ? sv : (g_petN ? g_pets[0] : sv);
}

static int system_is_dark(void)
{
    HKEY k;
    DWORD v = 1, sz = sizeof(v);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_QUERY_VALUE, &k) == ERROR_SUCCESS) {
        RegQueryValueExW(k, L"AppsUseLightTheme", NULL, NULL, (BYTE *)&v, &sz);
        RegCloseKey(k);
    }
    return v == 0;
}

static int windows_accent(Col *out)
{
    HKEY k;
    DWORD v = 0, sz = sizeof(v);
    int ok = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", 0, KEY_QUERY_VALUE, &k) == ERROR_SUCCESS) {
        if (RegQueryValueExW(k, L"AccentColor", NULL, NULL, (BYTE *)&v, &sz) == ERROR_SUCCESS) {
            out->r = v & 255;
            out->g = (v >> 8) & 255;
            out->b = (v >> 16) & 255;
            ok = 1;
        }
        RegCloseKey(k);
    }
    return ok;
}

/* исходный цвет из фото: самый «весомый» по насыщенности оттенок */
static void seed_from_image(void)
{
    g_seedValid = 0;
    if (!g_src.px) return;
    double W[36] = {0}, SA[36] = {0}, SB[36] = {0}, SC[36] = {0};
    int step = imax(1, imax(g_src.w, g_src.h) / 96);
    for (int y = 0; y < g_src.h; y += step)
        for (int x = 0; x < g_src.w; x += step) {
            uint32_t p = g_src.px[(size_t)y * g_src.w + x];
            if ((p >> 24) < 128) continue;
            double L, A, B;
            rgb_to_lab((p >> 16) & 255, (p >> 8) & 255, p & 255, &L, &A, &B);
            double C = sqrt(A * A + B * B);
            if (C < 14 || L < 18 || L > 94) continue;
            double hdeg = atan2(B, A) * 180.0 / PI;
            if (hdeg < 0) hdeg += 360.0;
            int bin = ((int)(hdeg / 10.0)) % 36;
            double w = C;
            W[bin] += w; SA[bin] += A * w; SB[bin] += B * w; SC[bin] += C * w;
        }
    int best = -1;
    double bw = 0;
    for (int i = 0; i < 36; i++) {
        double s = W[(i + 35) % 36] + W[i] + W[(i + 1) % 36];
        if (s > bw) { bw = s; best = i; }
    }
    if (best < 0 || bw < 200) return;
    double a = 0, b = 0, c = 0, w = 0;
    for (int k = -1; k <= 1; k++) {
        int i = (best + k + 36) % 36;
        a += SA[i]; b += SB[i]; c += SC[i]; w += W[i];
    }
    g_seedH = atan2(b, a);
    g_seedC = c / w;
    g_seedValid = 1;
}

static void theme_refresh(void)
{
    Scheme *m = &g_m3;
    m->dark = system_is_dark();
    double h, c;
    if (g_cfg.dyncolor && g_seedValid) {
        h = g_seedH;
        c = g_seedC;
    } else {
        Col ac;
        if (!windows_accent(&ac)) { ac.r = 0x67; ac.g = 0x50; ac.b = 0xA4; }   /* M3 baseline */
        double L, A, B;
        rgb_to_lab(ac.r, ac.g, ac.b, &L, &A, &B);
        h = atan2(B, A);
        c = sqrt(A * A + B * B);
    }
    double pc = clampd(c, 38.0, 66.0);
    double th = h + PI / 3.0;
    double eh = 30.0 * PI / 180.0;
#define P(t)  tone(h, pc, t)
#define SE(t) tone(h, 16, t)
#define TE(t) tone(th, 26, t)
#define N(t)  tone(h, 3, t)
#define NV(t) tone(h, 8, t)
    if (m->dark) {
        m->primary = P(80);  m->onPrimary = P(20);
        m->primaryC = P(30); m->onPrimaryC = P(90);
        m->secondaryC = SE(30); m->onSecondaryC = SE(90);
        m->tertiaryC = TE(30);  m->onTertiaryC = TE(90);
        m->surface = N(6); m->surfLow = N(10); m->surfC = N(12); m->surfHigh = N(17); m->surfHighest = N(22);
        m->onSurface = N(90); m->onSurfaceVar = NV(80);
        m->outline = NV(60); m->outlineVar = NV(30);
        m->invSurface = N(90); m->invOnSurface = N(20);
        m->error = tone(eh, 60, 80);
    } else {
        m->primary = P(40);  m->onPrimary = P(100);
        m->primaryC = P(90); m->onPrimaryC = P(10);
        m->secondaryC = SE(90); m->onSecondaryC = SE(10);
        m->tertiaryC = TE(90);  m->onTertiaryC = TE(10);
        m->surface = N(98); m->surfLow = N(96); m->surfC = N(94); m->surfHigh = N(92); m->surfHighest = N(90);
        m->onSurface = N(10); m->onSurfaceVar = NV(30);
        m->outline = NV(50); m->outlineVar = NV(80);
        m->invSurface = N(20); m->invOnSurface = N(95);
        m->error = tone(eh, 60, 40);
    }
    /* облачко всегда светлое пастельное — читается и на тёмной панели задач */
    m->bubble = tone(h, pc * 0.55, m->dark ? 86 : 92);
    m->onBubble = tone(h, pc, 12);
#undef P
#undef SE
#undef TE
#undef N
#undef NV
    g_schemeVer++;
}

/* ------------------------------------------------------------------ */
/*  Текст                                                              */
/* ------------------------------------------------------------------ */

static HFONT mkfont(int px, int weight, const wchar_t *face)
{
    return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

static int CALLBACK font_enum_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp)
{
    (void)lf; (void)tm; (void)type;
    *(int *)lp = 1;
    return 0;
}

static int font_exists(const wchar_t *face)
{
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    int found = 0;
    HDC dc = GetDC(NULL);
    EnumFontFamiliesExW(dc, &lf, (FONTENUMPROCW)font_enum_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, dc);
    return found;
}

/* шрифты на выбор (с кириллицей); первый найденный — по умолчанию */
static const wchar_t *kFontCand[] = {
    L"Nunito", L"Rubik", L"Comfortaa", L"Montserrat", L"Google Sans", L"Manrope", L"Onest",
    L"Roboto", L"Bahnschrift", L"Candara", L"Segoe UI Variable Display", L"Comic Sans MS",
    L"Segoe Print", L"Ink Free", L"Corbel", L"Trebuchet MS", L"Georgia", L"Verdana",
    L"Cascadia Code", L"Tahoma",
};
static const wchar_t *g_fontList[32];
static int g_fontListN = 0;

static int font_has_cyr(const wchar_t *face)
{
    HFONT f = mkfont(20, FW_NORMAL, face);
    HGDIOBJ o = SelectObject(g_textDC, f);
    WORD gi[2] = { 0xFFFF, 0xFFFF };
    DWORD r = GetGlyphIndicesW(g_textDC, L"Жы", 2, gi, GGI_MARK_NONEXISTING_GLYPHS);
    SelectObject(g_textDC, o);
    DeleteObject(f);
    return r == 2 && gi[0] != 0xFFFF && gi[1] != 0xFFFF;
}

static void fonts_pick(const wchar_t *want)
{
    g_fontListN = 0;
    for (int i = 0; i < (int)(sizeof(kFontCand) / sizeof(kFontCand[0])) && g_fontListN < 32; i++)
        if (font_exists(kFontCand[i]) && font_has_cyr(kFontCand[i])) g_fontList[g_fontListN++] = kFontCand[i];
    if (!g_fontListN) g_fontList[g_fontListN++] = L"Segoe UI";
    const wchar_t *pick = g_fontList[0];
    if (want && *want)
        for (int i = 0; i < g_fontListN; i++)
            if (!_wcsicmp(g_fontList[i], want)) pick = g_fontList[i];
    wcsncpy(g_fontName, pick, LF_FACESIZE - 1);
    g_fontName[LF_FACESIZE - 1] = 0;
    if (font_exists(L"Segoe Fluent Icons")) wcscpy(g_faceIcon, L"Segoe Fluent Icons");
}

static const wchar_t *font_display_name(const wchar_t *f)
{
    if (!wcsncmp(f, L"Segoe UI Variable", 17)) return L"Segoe UI";
    return f;
}

static int text_width(HFONT font, const wchar_t *s)
{
    HGDIOBJ old = SelectObject(g_textDC, font);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(g_textDC, s, (int)wcslen(s), &sz);
    SelectObject(g_textDC, old);
    return sz.cx;
}

static void draw_text(Bitmap32 *c, HFONT font, const wchar_t *s,
                      int x, int y, int w, int h,
                      double cr, double cg, double cb, double ca, UINT flags)
{
    if (!s || !*s || w < 1 || h < 1 || !g_textDC || ca <= 0.0) return;
    BITMAPINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    mi.bmiHeader.biWidth = w;
    mi.bmiHeader.biHeight = -h;
    mi.bmiHeader.biPlanes = 1;
    mi.bmiHeader.biBitCount = 32;
    mi.bmiHeader.biCompression = BI_RGB;
    void *mbits = NULL;
    HBITMAP mbmp = CreateDIBSection(g_textDC, &mi, DIB_RGB_COLORS, &mbits, NULL, 0);
    if (!mbmp || !mbits) return;
    HGDIOBJ oldb = SelectObject(g_textDC, mbmp);
    HGDIOBJ oldf = SelectObject(g_textDC, font);
    memset(mbits, 0, (size_t)w * h * 4);
    SetBkMode(g_textDC, TRANSPARENT);
    SetTextColor(g_textDC, RGB(255, 255, 255));
    RECT tr;
    tr.left = 0; tr.top = 0; tr.right = w; tr.bottom = h;
    DrawTextW(g_textDC, s, -1, &tr, flags | DT_NOPREFIX);
    GdiFlush();
    uint32_t *mp = (uint32_t *)mbits;
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++) {
            uint32_t p = mp[(size_t)yy * w + xx];
            if (!(p & 0xFFFFFF)) continue;
            double cov = (((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255)) / 765.0;
            if (cov > 0.01) px_over(c, x + xx, y + yy, cr, cg, cb, ca * pow(cov, 0.85));
        }
    SelectObject(g_textDC, oldf);
    SelectObject(g_textDC, oldb);
    DeleteObject(mbmp);
}

/* ------------------------------------------------------------------ */
/*  Ресайз с усреднением по площади                                    */
/* ------------------------------------------------------------------ */

static void resize_area(const Bitmap32 *s, int dw, int dh, Bitmap32 *d)
{
    if (!s->px || s->w < 1 || s->h < 1 || dw < 1 || dh < 1) return;
    int sw = s->w, sh = s->h;
    float *tmp = (float *)malloc(sizeof(float) * 4 * (size_t)dw * sh);
    if (!tmp) return;
#ifdef MP_RUST
    bmp_alloc(d, dw, dh);
    if (d->px) mp_resize_area(s->px, sw, sh, d->px, dw, dh, tmp);
    free(tmp);
    return;
#endif

    double sx = (double)sw / (double)dw;
    for (int y = 0; y < sh; y++) {
        const uint32_t *row = s->px + (size_t)y * sw;
        for (int x = 0; x < dw; x++) {
            double a0 = x * sx, a1 = a0 + sx;
            int i0 = (int)floor(a0), i1 = (int)ceil(a1) - 1;
            if (i0 < 0) i0 = 0;
            if (i1 >= sw) i1 = sw - 1;
            double r = 0, g = 0, b = 0, a = 0, wsum = 0;
            for (int i = i0; i <= i1; i++) {
                double l = (i > a0) ? (double)i : a0;
                double rr = (i + 1 < a1) ? (double)(i + 1) : a1;
                double w = rr - l;
                if (w <= 0) continue;
                uint32_t p = row[i];
                double pa = ((p >> 24) & 255) / 255.0;
                r += ((p >> 16) & 255) * pa * w;
                g += ((p >> 8) & 255) * pa * w;
                b += (p & 255) * pa * w;
                a += pa * w;
                wsum += w;
            }
            float *o = tmp + ((size_t)y * dw + x) * 4;
            if (wsum <= 0) { o[0] = o[1] = o[2] = o[3] = 0; }
            else {
                o[0] = (float)(r / wsum); o[1] = (float)(g / wsum);
                o[2] = (float)(b / wsum); o[3] = (float)(a / wsum);
            }
        }
    }

    bmp_alloc(d, dw, dh);
    if (!d->px) { free(tmp); return; }

    double sy = (double)sh / (double)dh;
    for (int y = 0; y < dh; y++) {
        double b0 = y * sy, b1 = b0 + sy;
        int j0 = (int)floor(b0), j1 = (int)ceil(b1) - 1;
        if (j0 < 0) j0 = 0;
        if (j1 >= sh) j1 = sh - 1;
        for (int x = 0; x < dw; x++) {
            double r = 0, g = 0, b = 0, a = 0, wsum = 0;
            for (int j = j0; j <= j1; j++) {
                double u = (j > b0) ? (double)j : b0;
                double v = (j + 1 < b1) ? (double)(j + 1) : b1;
                double w = v - u;
                if (w <= 0) continue;
                const float *p = tmp + ((size_t)j * dw + x) * 4;
                r += p[0] * w; g += p[1] * w; b += p[2] * w; a += p[3] * w;
                wsum += w;
            }
            size_t idx = (size_t)y * dw + x;
            if (wsum <= 0 || a <= 0) { d->px[idx] = 0; continue; }
            double ia = a / wsum;
            d->px[idx] = ((uint32_t)clampd(ia * 255.0 + 0.5, 0, 255) << 24)
                       | ((uint32_t)clampd((r / wsum) / ia + 0.5, 0, 255) << 16)
                       | ((uint32_t)clampd((g / wsum) / ia + 0.5, 0, 255) << 8)
                       | (uint32_t)clampd((b / wsum) / ia + 0.5, 0, 255);
        }
    }
    free(tmp);
}

/* ------------------------------------------------------------------ */
/*  Загрузка картинки через WIC                                        */
/* ------------------------------------------------------------------ */

static void flip_h(Bitmap32 *b)
{
    for (int y = 0; y < b->h; y++) {
        uint32_t *row = b->px + (size_t)y * b->w;
        for (int x = 0; x < b->w / 2; x++) {
            uint32_t t = row[x];
            row[x] = row[b->w - 1 - x];
            row[b->w - 1 - x] = t;
        }
    }
}

static void flip_v(Bitmap32 *b)
{
    for (int y = 0; y < b->h / 2; y++) {
        uint32_t *a = b->px + (size_t)y * b->w;
        uint32_t *c = b->px + (size_t)(b->h - 1 - y) * b->w;
        for (int x = 0; x < b->w; x++) {
            uint32_t t = a[x];
            a[x] = c[x];
            c[x] = t;
        }
    }
}

static void rot90(Bitmap32 *b, int clockwise)
{
    int w = b->w, h = b->h;
    uint32_t *out = (uint32_t *)malloc((size_t)w * h * 4);
    if (!out) return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = b->px[(size_t)y * w + x];
            int nx, ny;
            if (clockwise) { nx = h - 1 - y; ny = x; }
            else           { nx = y; ny = w - 1 - x; }
            out[(size_t)ny * h + nx] = p;
        }
    free(b->px);
    b->px = out;
    b->w = h;
    b->h = w;
}

static void apply_exif_orientation(Bitmap32 *b, int o)
{
    switch (o) {
    case 2: flip_h(b); break;
    case 3: flip_h(b); flip_v(b); break;
    case 4: flip_v(b); break;
    case 5: rot90(b, 1); flip_h(b); break;
    case 6: rot90(b, 1); break;
    case 7: rot90(b, 1); flip_v(b); break;
    case 8: rot90(b, 0); break;
    default: break;
    }
}

static int image_from_decoder(IWICImagingFactory *fac, IWICBitmapDecoder *dec, Bitmap32 *out)
{
    HRESULT hr;
    Bitmap32 img = {0, 0, NULL};
    IWICBitmapFrameDecode *frm  = NULL;
    IWICFormatConverter   *conv = NULL;
    UINT w = 0, h = 0;
    int ok = 0;

    hr = dec->lpVtbl->GetFrame(dec, 0, &frm);
    if (FAILED(hr)) goto done;
    hr = fac->lpVtbl->CreateFormatConverter(fac, &conv);
    if (FAILED(hr)) goto done;
    hr = conv->lpVtbl->Initialize(conv, (IWICBitmapSource *)frm, &GUID_WICPixelFormat32bppBGRA,
                                  WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) goto done;
    hr = conv->lpVtbl->GetSize(conv, &w, &h);
    if (FAILED(hr) || w == 0 || h == 0 || w > 16000 || h > 16000) goto done;
    img.px = (uint32_t *)malloc((size_t)w * h * 4);
    if (!img.px) goto done;
    img.w = (int)w;
    img.h = (int)h;
    hr = conv->lpVtbl->CopyPixels(conv, NULL, w * 4, w * h * 4, (BYTE *)img.px);
    if (FAILED(hr)) goto done;
    {
        int orient = 1;
        IWICMetadataQueryReader *qr = NULL;
        if (SUCCEEDED(frm->lpVtbl->GetMetadataQueryReader(frm, &qr)) && qr) {
            PROPVARIANT pv;
            ZeroMemory(&pv, sizeof(pv));
            if (SUCCEEDED(qr->lpVtbl->GetMetadataByName(qr, L"/app1/ifd/{ushort=274}", &pv))) {
                if (pv.vt == VT_UI2) orient = (int)pv.uiVal;
                else if (pv.vt == VT_UI4) orient = (int)pv.ulVal;
            }
            qr->lpVtbl->Release(qr);
        }
        if (orient >= 2 && orient <= 8) apply_exif_orientation(&img, orient);
    }
    *out = img;
    ok = 1;
done:
    if (!ok) free(img.px);
    if (conv) conv->lpVtbl->Release(conv);
    if (frm)  frm->lpVtbl->Release(frm);
    return ok;
}

static int image_load_file(const wchar_t *path, Bitmap32 *out)
{
    IWICImagingFactory *fac = NULL;
    IWICBitmapDecoder  *dec = NULL;
    int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory, (void **)&fac)) || !fac) return 0;
    if (SUCCEEDED(fac->lpVtbl->CreateDecoderFromFilename(fac, path, NULL, GENERIC_READ,
                                                         WICDecodeMetadataCacheOnDemand, &dec)))
        ok = image_from_decoder(fac, dec, out);
    if (dec) dec->lpVtbl->Release(dec);
    fac->lpVtbl->Release(fac);
    return ok;
}

/* картинка, вшитая в exe (котозаяц по умолчанию) */
static int image_load_resource(const wchar_t *name, Bitmap32 *out)
{
    HRSRC rs = FindResourceW(NULL, name, (LPCWSTR)RT_RCDATA);
    if (!rs) return 0;
    HGLOBAL hg = LoadResource(NULL, rs);
    DWORD sz = SizeofResource(NULL, rs);
    void *data = hg ? LockResource(hg) : NULL;
    if (!data || !sz) return 0;
    IWICImagingFactory *fac = NULL;
    IWICStream         *st  = NULL;
    IWICBitmapDecoder  *dec = NULL;
    int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory, (void **)&fac)) || !fac) return 0;
    if (SUCCEEDED(fac->lpVtbl->CreateStream(fac, &st)) &&
        SUCCEEDED(st->lpVtbl->InitializeFromMemory(st, (BYTE *)data, sz)) &&
        SUCCEEDED(fac->lpVtbl->CreateDecoderFromStream(fac, (IStream *)st, NULL,
                                                       WICDecodeMetadataCacheOnDemand, &dec)))
        ok = image_from_decoder(fac, dec, out);
    if (dec) dec->lpVtbl->Release(dec);
    if (st) st->lpVtbl->Release(st);
    fac->lpVtbl->Release(fac);
    return ok;
}

/* ------------------------------------------------------------------ */
/*  Резервный питомец                                                  */
/* ------------------------------------------------------------------ */

static void make_blob(Bitmap32 *b, int size)
{
    int W = size, H = size;
    bmp_alloc(b, W, H);
    if (!b->px) return;
    double cx = W * 0.5, cy = H * 0.56;
    double rx = W * 0.40, ry = H * 0.39;

    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c1 = cov_ellipse(cx - rx * 0.62, cy - ry * 0.92, rx * 0.24, ry * 0.30, x, y);
            double c2 = cov_ellipse(cx + rx * 0.62, cy - ry * 0.92, rx * 0.24, ry * 0.30, x, y);
            double c = c1 > c2 ? c1 : c2;
            if (c > 0) px_over(b, x, y, 255, 150, 120, c);
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c = cov_ellipse(cx, cy, rx, ry, x, y);
            if (c <= 0) continue;
            double t = clampd((y - (cy - ry)) / (2.0 * ry), 0.0, 1.0);
            px_over(b, x, y, 255, 255 - 80 * t, 90 + 70 * t, c);
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c = cov_ellipse(cx - rx * 0.25, cy - ry * 0.42, rx * 0.42, ry * 0.28, x, y);
            if (c > 0) px_over(b, x, y, 255, 255, 255, c * 0.22);
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c = cov_ellipse(cx, cy + ry * 0.36, rx * 0.52, ry * 0.42, x, y);
            if (c > 0) px_over(b, x, y, 255, 245, 235, c * 0.55);
        }
    double ex = rx * 0.34, ey = cy - ry * 0.08, er = imax(2, (int)(rx * 0.10));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c1 = cov_ellipse(cx - ex, ey, er, er * 1.15, x, y);
            double c2 = cov_ellipse(cx + ex, ey, er, er * 1.15, x, y);
            double c = c1 > c2 ? c1 : c2;
            if (c > 0) px_over(b, x, y, 44, 36, 52, c);
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c1 = cov_ellipse(cx - ex - er * 0.3, ey - er * 0.35, er * 0.38, er * 0.38, x, y);
            double c2 = cov_ellipse(cx + ex - er * 0.3, ey - er * 0.35, er * 0.38, er * 0.38, x, y);
            double c = c1 > c2 ? c1 : c2;
            if (c > 0) px_over(b, x, y, 255, 255, 255, c * 0.95);
        }
    {
        double x0 = cx - rx * 0.26, x1 = cx, x2 = cx + rx * 0.26;
        double y0 = cy + ry * 0.26, y1 = cy + ry * 0.52, y2 = cy + ry * 0.26;
        double rr = rx * 0.045 > 1.2 ? rx * 0.045 : 1.2;
        for (int i = 0; i <= 90; i++) {
            double t = i / 90.0, u = 1 - t;
            double px = u * u * x0 + 2 * u * t * x1 + t * t * x2;
            double py = u * u * y0 + 2 * u * t * y1 + t * t * y2;
            for (int y = (int)(py - rr - 1); y <= (int)(py + rr + 1); y++)
                for (int x = (int)(px - rr - 1); x <= (int)(px + rr + 1); x++) {
                    double c = cov_ellipse(px, py, rr, rr, x, y);
                    if (c > 0) px_over(b, x, y, 58, 40, 48, c * 0.85);
                }
        }
    }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            double c1 = cov_ellipse(cx - rx * 0.58, cy + ry * 0.18, rx * 0.16, ry * 0.11, x, y);
            double c2 = cov_ellipse(cx + rx * 0.58, cy + ry * 0.18, rx * 0.16, ry * 0.11, x, y);
            double c = c1 > c2 ? c1 : c2;
            if (c > 0) px_over(b, x, y, 255, 90, 120, c * 0.35);
        }
}

/* ------------------------------------------------------------------ */
/*  Настройки: пути, ini, автозапуск                                   */
/* ------------------------------------------------------------------ */

static void paths_init(void)
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wcscpy(g_exeDir, exe);
    wchar_t *slash = wcsrchr(g_exeDir, L'\\');
    if (slash) *slash = 0;
    swprintf(g_iniPath, MAX_PATH, L"%s\\pet.ini", g_exeDir);
    swprintf(g_wordsPath, MAX_PATH, L"%s\\words.txt", g_exeDir);
    swprintf(g_dlgPath, MAX_PATH, L"%s\\dialogs.txt", g_exeDir);
}

/* pet.ini храним в UTF-16: иначе Windows пишет ini в ANSI и русские имена превращаются в «???» */
static void ini_ensure_unicode(void)
{
    HANDLE h = CreateFileW(g_iniPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        h = CreateFileW(g_iniPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD wr;
            WriteFile(h, "\xFF\xFE", 2, &wr, NULL);
            CloseHandle(h);
        }
        return;
    }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 1024 * 1024) { CloseHandle(h); return; }
    DWORD n = (DWORD)sz.QuadPart, got = 0;
    unsigned char *raw = (unsigned char *)malloc((size_t)n + 1);
    if (!raw) { CloseHandle(h); return; }
    ReadFile(h, raw, n, &got, NULL);
    CloseHandle(h);
    if (got >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) { free(raw); return; }
    raw[got] = 0;
    const char *src = (const char *)raw;
    UINT cp = CP_ACP;
    if (got >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) { src += 3; cp = CP_UTF8; }
    int wn = MultiByteToWideChar(cp, 0, src, -1, NULL, 0);
    wchar_t *w = wn > 0 ? (wchar_t *)malloc((size_t)wn * sizeof(wchar_t)) : NULL;
    if (w) {
        MultiByteToWideChar(cp, 0, src, -1, w, wn);
        h = CreateFileW(g_iniPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD wr;
            WriteFile(h, "\xFF\xFE", 2, &wr, NULL);
            WriteFile(h, w, (DWORD)((wn - 1) * sizeof(wchar_t)), &wr, NULL);
            CloseHandle(h);
        }
        free(w);
    }
    free(raw);
}

static void lang_paths(void)
{
    swprintf(g_wordsPath, MAX_PATH, L"%ls\\%ls", g_exeDir, kLang[g_lang].wordsFile);
    swprintf(g_dlgPath, MAX_PATH, L"%ls\\%ls", g_exeDir, kLang[g_lang].dialogsFile);
}

static int is_abs_path(const wchar_t *p)
{
    return (p[0] && p[1] == L':') || (p[0] == L'\\' && p[1] == L'\\');
}

static void join_path(wchar_t *out, size_t cap, const wchar_t *dir, const wchar_t *name)
{
    if (is_abs_path(name)) { wcsncpy(out, name, cap - 1); out[cap - 1] = 0; return; }
    _snwprintf(out, cap, L"%s\\%s", dir, name);
    out[cap - 1] = 0;
}

static void config_defaults(void)
{
    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.size = 128;
    g_cfg.speed = 90;
    g_cfg.jump = 220;
    g_cfg.gravity = 1800;
    g_cfg.bounce = 45;
    g_cfg.phraseEvery = 12;
    g_cfg.phraseFor = 4;
    g_cfg.bubble = 100;
    g_cfg.opacity = 100;
    g_cfg.frame = 1;
    g_cfg.turn = 1;
    g_cfg.topmost = 1;
    g_cfg.dyncolor = 1;
    g_cfg.persona = P->index % NPERSONA;
    g_cfg.name[0] = 0;
    g_cfg.image[0] = 0;               /* пусто — котозаяц, вшитый в программу */
}

static void config_clamp(void)
{
    g_cfg.size        = clampi(g_cfg.size, 24, 512);
    g_cfg.speed       = clampi(g_cfg.speed, 0, 500);
    g_cfg.jump        = clampi(g_cfg.jump, 20, 600);
    g_cfg.gravity     = clampi(g_cfg.gravity, 200, 4000);
    g_cfg.bounce      = clampi(g_cfg.bounce, 0, 90);
    g_cfg.phraseEvery = clampi(g_cfg.phraseEvery, 2, 120);
    g_cfg.phraseFor   = clampi(g_cfg.phraseFor, 1, 20);
    g_cfg.bubble      = clampi(g_cfg.bubble, 50, 250);
    g_cfg.opacity     = clampi(g_cfg.opacity, 20, 100);
    g_cfg.frame       = g_cfg.frame ? 1 : 0;
    g_cfg.turn        = g_cfg.turn ? 1 : 0;
    g_cfg.topmost     = g_cfg.topmost ? 1 : 0;
    g_cfg.dyncolor    = g_cfg.dyncolor ? 1 : 0;
    g_cfg.persona     = clampi(g_cfg.persona, 0, NPERSONA - 1);
}

static void pet_section(wchar_t *buf, int idx)
{
    if (idx == 0) wcscpy(buf, L"pet");
    else swprintf(buf, 16, L"pet%d", idx + 1);
}

static void config_load(void)
{
    wchar_t buf[MAX_PATH], sec[16];
    pet_section(sec, P->index);
    config_defaults();
#define RD(k) g_cfg.k = GetPrivateProfileIntW(sec, L## #k, g_cfg.k, g_iniPath)
    RD(size); RD(speed); RD(jump); RD(gravity); RD(bounce); RD(phraseEvery);
    RD(phraseFor); RD(bubble); RD(opacity); RD(frame); RD(turn); RD(topmost); RD(dyncolor); RD(persona);
#undef RD
    g_cfg.name[0] = 0;
    GetPrivateProfileStringW(sec, L"name", L"", g_cfg.name, 32, g_iniPath);
    buf[0] = 0;
    GetPrivateProfileStringW(sec, L"image", L"", buf, MAX_PATH, g_iniPath);
    wcsncpy(g_cfg.image, buf, MAX_PATH - 1);
    g_cfg.image[MAX_PATH - 1] = 0;
    config_clamp();
}

static void ini_set_int(const wchar_t *sec, const wchar_t *key, int v)
{
    wchar_t b[32];
    swprintf(b, 32, L"%d", v);
    WritePrivateProfileStringW(sec, key, b, g_iniPath);
}

static void config_save(void)
{
    if (g_noSave) return;
    wchar_t sec[16];
    pet_section(sec, P->index);
#define WR(k) ini_set_int(sec, L## #k, g_cfg.k)
    WR(size); WR(speed); WR(jump); WR(gravity); WR(bounce); WR(phraseEvery);
    WR(phraseFor); WR(bubble); WR(opacity); WR(frame); WR(turn); WR(topmost); WR(dyncolor); WR(persona);
#undef WR
    WritePrivateProfileStringW(sec, L"name", g_cfg.name, g_iniPath);
    WritePrivateProfileStringW(sec, L"image", g_cfg.image, g_iniPath);
}

/* общие настройки: сколько питомцев, шрифт, разговоры */
static wchar_t g_fontWant[LF_FACESIZE];

static int app_load(void)
{
    int n = GetPrivateProfileIntW(L"app", L"pets", 1, g_iniPath);
    g_talkOn = GetPrivateProfileIntW(L"app", L"talk", 1, g_iniPath) ? 1 : 0;
    g_fsHide = GetPrivateProfileIntW(L"app", L"hideFullscreen", 1, g_iniPath) ? 1 : 0;
    g_hats = GetPrivateProfileIntW(L"app", L"hats", 1, g_iniPath) ? 1 : 0;
    g_sleepOn = GetPrivateProfileIntW(L"app", L"sleep", 1, g_iniPath) ? 1 : 0;
    g_fontWant[0] = 0;
    GetPrivateProfileStringW(L"app", L"font", L"", g_fontWant, LF_FACESIZE, g_iniPath);
    wchar_t lc[8] = L"";
    GetPrivateProfileStringW(L"app", L"lang", L"ru", lc, 8, g_iniPath);
    g_lang = LANG_RU;
    for (int i = 0; i < LANG_N; i++)
        if (!_wcsicmp(lc, kLang[i].code)) g_lang = i;
    return clampi(n, 1, MAX_PETS);
}

static void app_save(void)
{
    if (g_noSave) return;
    ini_set_int(L"app", L"pets", g_petN);
    ini_set_int(L"app", L"talk", g_talkOn);
    ini_set_int(L"app", L"hideFullscreen", g_fsHide);
    ini_set_int(L"app", L"hats", g_hats);
    ini_set_int(L"app", L"sleep", g_sleepOn);
    WritePrivateProfileStringW(L"app", L"font", g_fontName, g_iniPath);
    WritePrivateProfileStringW(L"app", L"lang", kLang[g_lang].code, g_iniPath);
}

static const wchar_t *kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

static int autostart_get(void)
{
    HKEY k;
    int on = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &k) == ERROR_SUCCESS) {
        on = RegQueryValueExW(k, L"MiniPets", NULL, NULL, NULL, NULL) == ERROR_SUCCESS;
        RegCloseKey(k);
    }
    return on;
}

static void autostart_set(int on)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS)
        return;
    if (on) {
        wchar_t exe[MAX_PATH], val[MAX_PATH + 4];
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        swprintf(val, MAX_PATH + 4, L"\"%s\"", exe);
        RegSetValueExW(k, L"MiniPets", 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, L"MiniPets");
    }
    RegCloseKey(k);
}

/* ------------------------------------------------------------------ */
/*  Фразы                                                              */
/* ------------------------------------------------------------------ */

static void words_free(void)
{
    for (int i = 0; i < g_wordCount; i++) free(g_words[i]);
    g_wordCount = 0;
}

static void words_write_defaults(void)
{
    FILE *f = NULL;
    if (_wfopen_s(&f, g_wordsPath, L"wb") != 0 || !f) return;
    fwrite("\xEF\xBB\xBF", 1, 3, f);
    const LangPack *L = &kLang[g_lang];
    for (int i = 0; i < L->nWords; i++) {
        char utf8[512];
        int n = WideCharToMultiByte(CP_UTF8, 0, L->words[i], -1, utf8, sizeof(utf8), NULL, NULL);
        if (n > 1) { fwrite(utf8, 1, (size_t)(n - 1), f); fwrite("\r\n", 1, 2, f); }
    }
    fclose(f);
}

static void words_load(void)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(g_wordsPath, GetFileExInfoStandard, &fad)) {
        words_write_defaults();
        if (!GetFileAttributesExW(g_wordsPath, GetFileExInfoStandard, &fad)) return;
    }
    g_wordsTime = fad.ftLastWriteTime;
    g_wordsTimeValid = 1;
    words_free();

    HANDLE h = CreateFileW(g_wordsPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(h);
        return;
    }
    int bytes = (int)sz.QuadPart;
    unsigned char *raw = (unsigned char *)malloc((size_t)bytes + 2);
    if (!raw) { CloseHandle(h); return; }
    DWORD got = 0;
    ReadFile(h, raw, (DWORD)bytes, &got, NULL);
    CloseHandle(h);
    raw[got] = 0;
    raw[got + 1] = 0;

    wchar_t *text = NULL;
    if (got >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
        int n = (int)(got - 2) / 2;
        text = (wchar_t *)malloc((size_t)(n + 1) * sizeof(wchar_t));
        if (text) { memcpy(text, raw + 2, (size_t)n * 2); text[n] = 0; }
    } else {
        const char *src = (const char *)raw;
        if (got >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) src += 3;
        int n = MultiByteToWideChar(CP_UTF8, 0, src, -1, NULL, 0);
        if (n > 0) {
            text = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
            if (text) MultiByteToWideChar(CP_UTF8, 0, src, -1, text, n);
        }
    }
    free(raw);
    if (!text) return;

    wchar_t *p = text;
    while (*p && g_wordCount < (int)(sizeof(g_words) / sizeof(g_words[0]))) {
        wchar_t *nl = wcschr(p, L'\n');
        if (nl) *nl = 0;
        wchar_t *line = p;
        while (*line == L' ' || *line == L'\t' || *line == L'\r') line++;
        wchar_t *end = line + wcslen(line);
        while (end > line && (end[-1] == L'\r' || end[-1] == L' ' || end[-1] == L'\t')) *--end = 0;
        if (*line && *line != L'#') {
            size_t len = wcslen(line);
            if (len > 300) { line[300] = 0; len = 300; }
            wchar_t *copy = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
            if (copy) { wcscpy(copy, line); g_words[g_wordCount++] = copy; }
        }
        if (!nl) break;
        p = nl + 1;
    }
    free(text);
}

static void words_reload_if_changed(void)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(g_wordsPath, GetFileExInfoStandard, &fad)) return;
    if (!g_wordsTimeValid || CompareFileTime(&fad.ftLastWriteTime, &g_wordsTime) != 0)
        words_load();
}

static const wchar_t *words_pick(void)
{
    const LangPack *L = &kLang[g_lang];
    if (g_wordCount == 0) return L->words[(int)(frand() * L->nWords) % L->nWords];
    return g_words[(int)(frand() * g_wordCount) % g_wordCount];
}

/* ------------------------------------------------------------------ */
/*  Диалоги между питомцами (dialogs.txt)                              */
/* ------------------------------------------------------------------ */

#define MAX_DLG    200
#define MAX_DLG_LN 16

typedef struct { int n; wchar_t *ln[MAX_DLG_LN]; } Dialog;

static Dialog   g_dlg[MAX_DLG];
static int      g_dlgN = 0;
static FILETIME g_dlgTime;
static int      g_dlgTimeValid = 0;

static void dialogs_free(void)
{
    for (int i = 0; i < g_dlgN; i++)
        for (int j = 0; j < g_dlg[i].n; j++) free(g_dlg[i].ln[j]);
    g_dlgN = 0;
}

static void dialog_commit(Dialog *cur)
{
    if (cur->n >= 2 && g_dlgN < MAX_DLG) g_dlg[g_dlgN++] = *cur;
    else for (int j = 0; j < cur->n; j++) free(cur->ln[j]);
    cur->n = 0;
}

static void dialogs_parse(wchar_t *text)
{
    Dialog cur;
    cur.n = 0;
    wchar_t *p = text;
    for (;;) {
        wchar_t *nl = wcschr(p, L'\n');
        if (nl) *nl = 0;
        wchar_t *line = p;
        while (*line == L' ' || *line == L'\t' || *line == L'\r' || *line == 0xFEFF) line++;
        wchar_t *end = line + wcslen(line);
        while (end > line && (end[-1] == L'\r' || end[-1] == L' ' || end[-1] == L'\t')) *--end = 0;
        if (!*line) dialog_commit(&cur);
        else if (*line != L'#' && cur.n < MAX_DLG_LN) {
            size_t len = wcslen(line);
            if (len > 200) { line[200] = 0; len = 200; }
            wchar_t *copy = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
            if (copy) { wcscpy(copy, line); cur.ln[cur.n++] = copy; }
        }
        if (!nl) break;
        p = nl + 1;
    }
    dialog_commit(&cur);
}

static wchar_t *read_text_file(const wchar_t *path)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 4 * 1024 * 1024) { CloseHandle(h); return NULL; }
    DWORD bytes = (DWORD)sz.QuadPart, got = 0;
    unsigned char *raw = (unsigned char *)malloc((size_t)bytes + 2);
    if (!raw) { CloseHandle(h); return NULL; }
    ReadFile(h, raw, bytes, &got, NULL);
    CloseHandle(h);
    raw[got] = 0;
    raw[got + 1] = 0;
    wchar_t *text = NULL;
    if (got >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
        int n = (int)(got - 2) / 2;
        text = (wchar_t *)malloc((size_t)(n + 1) * sizeof(wchar_t));
        if (text) { memcpy(text, raw + 2, (size_t)n * 2); text[n] = 0; }
    } else {
        const char *src = (const char *)raw;
        if (got >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) src += 3;
        int n = MultiByteToWideChar(CP_UTF8, 0, src, -1, NULL, 0);
        if (n > 0) {
            text = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
            if (text) MultiByteToWideChar(CP_UTF8, 0, src, -1, text, n);
        }
    }
    free(raw);
    return text;
}

static void dialogs_write_defaults(void)
{
    const wchar_t *kDefaultDialogs = lang_dialogs(g_lang);
    size_t n = wcslen(kDefaultDialogs);
    wchar_t *w = (wchar_t *)malloc((n * 2 + 1) * sizeof(wchar_t));
    if (!w) return;
    size_t j = 0;
    for (size_t i = 0; i < n; i++) {
        if (kDefaultDialogs[i] == L'\n') w[j++] = L'\r';
        w[j++] = kDefaultDialogs[i];
    }
    w[j] = 0;
    int u = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s8 = u > 0 ? (char *)malloc((size_t)u) : NULL;
    if (s8) {
        WideCharToMultiByte(CP_UTF8, 0, w, -1, s8, u, NULL, NULL);
        FILE *f = NULL;
        if (_wfopen_s(&f, g_dlgPath, L"wb") == 0 && f) {
            fwrite("\xEF\xBB\xBF", 1, 3, f);
            fwrite(s8, 1, (size_t)(u - 1), f);
            fclose(f);
        }
        free(s8);
    }
    free(w);
}

static void dialogs_load(void)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(g_dlgPath, GetFileExInfoStandard, &fad)) dialogs_write_defaults();
    if (GetFileAttributesExW(g_dlgPath, GetFileExInfoStandard, &fad)) {
        g_dlgTime = fad.ftLastWriteTime;
        g_dlgTimeValid = 1;
    }
    dialogs_free();
    wchar_t *text = read_text_file(g_dlgPath);
    if (text) { dialogs_parse(text); free(text); }
    if (!g_dlgN) {
        wchar_t *d = _wcsdup(lang_dialogs(g_lang));
        if (d) { dialogs_parse(d); free(d); }
    }
}

static void dialogs_reload_if_changed(void)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(g_dlgPath, GetFileExInfoStandard, &fad)) return;
    if (!g_dlgTimeValid || CompareFileTime(&fad.ftLastWriteTime, &g_dlgTime) != 0) dialogs_load();
}

static void open_dialogs(void)
{
    if (GetFileAttributesW(g_dlgPath) == INVALID_FILE_ATTRIBUTES) dialogs_write_defaults();
    ShellExecuteW(NULL, L"open", L"notepad.exe", g_dlgPath, g_exeDir, SW_SHOWNORMAL);
}

/* ------------------------------------------------------------------ */
/*  Облачко: раскладка текста по символам                              */
/* ------------------------------------------------------------------ */

static uint32_t g_bCharA[BMAXCH];
static int      g_bCharDY[BMAXCH];

/* кегль текста облачка: от размера питомца и ползунка «Размер облачка» */
static int bubble_fpx(void)
{
    int base = clampi((int)(g_cfg.size / 6.5), 13, 24);
    return clampi((int)lround(base * g_cfg.bubble / 100.0), 8, 60);
}

static void bubble_prepare(void)
{
    int fpx = bubble_fpx();
    if (!g_bFont || fpx != g_bFontPx || P->bFontVer != g_fontVer) {
        if (g_bFont) DeleteObject(g_bFont);
        g_bFont = mkfont(fpx, FW_SEMIBOLD, g_faceText);
        g_bFontPx = fpx;
        P->bFontVer = g_fontVer;
    }
    HGDIOBJ oldf = SelectObject(g_textDC, g_bFont);
    TEXTMETRICW tm;
    GetTextMetricsW(g_textDC, &tm);
    g_bLineH = tm.tmHeight;

    const wchar_t *t = g_bubbleText;
    int n = (int)wcslen(t);
    if (n > BMAXCH - 1) n = BMAXCH - 1;
    int maxW = (int)(clampi((int)(g_cfg.size * 2.2), 170, 380) * g_cfg.bubble / 100.0);
    static int ext[BMAXCH];

    g_bLines = 0;
    g_bTextW = 0;
    int i = 0;
    while (i < n && g_bLines < BMAXLN) {
        while (i < n && t[i] == L' ') i++;
        if (i >= n) break;
        int fit = 0;
        SIZE sz;
        GetTextExtentExPointW(g_textDC, t + i, n - i, maxW, &fit, ext, &sz);
        int len;
        if (fit >= n - i) len = n - i;
        else {
            int k = fit;
            while (k > 0 && t[i + k] != L' ') k--;
            len = k > 0 ? k : (fit > 0 ? fit : 1);
        }
        while (len > 1 && t[i + len - 1] == L' ') len--;
        GetTextExtentExPointW(g_textDC, t + i, len, 0, NULL, ext, &sz);
        g_bLineStart[g_bLines] = i;
        g_bLineLen[g_bLines] = len;
        for (int j = 0; j < len; j++) g_bCharX1[i + j] = ext[j];
        if (sz.cx > g_bTextW) g_bTextW = sz.cx;
        i += len;
        g_bLines++;
    }
    if (g_bLines == 0) { g_bLines = 1; g_bLineStart[0] = 0; g_bLineLen[0] = 0; }
    g_bTextH = g_bLines * g_bLineH;
    if (g_bTextW < 1) g_bTextW = 1;

    int mw = g_bTextW + 2 + fpx / 2, mh = g_bTextH + 2;
    BITMAPINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    mi.bmiHeader.biWidth = mw;
    mi.bmiHeader.biHeight = -mh;
    mi.bmiHeader.biPlanes = 1;
    mi.bmiHeader.biBitCount = 32;
    mi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(g_textDC, &mi, DIB_RGB_COLORS, &bits, NULL, 0);
    free(g_bMask);
    free(g_bCell);
    g_bMask = (uint8_t *)calloc((size_t)mw * mh, 1);
    g_bCell = (int16_t *)malloc(sizeof(int16_t) * (size_t)mw * g_bLines);
    g_bMaskW = mw;
    g_bMaskH = mh;
    if (bmp && bits && g_bMask) {
        HGDIOBJ oldb = SelectObject(g_textDC, bmp);
        memset(bits, 0, (size_t)mw * mh * 4);
        SetBkMode(g_textDC, TRANSPARENT);
        SetTextColor(g_textDC, RGB(255, 255, 255));
        for (int l = 0; l < g_bLines; l++)
            TextOutW(g_textDC, 0, l * g_bLineH, t + g_bLineStart[l], g_bLineLen[l]);
        GdiFlush();
        uint32_t *mp = (uint32_t *)bits;
        for (size_t k = 0; k < (size_t)mw * mh; k++) {
            uint32_t p = mp[k];
            double c = ((((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255)) / 765.0);
            g_bMask[k] = (uint8_t)(pow(c, 0.85) * 255.0 + 0.5);
        }
        SelectObject(g_textDC, oldb);
    }
    if (bmp) DeleteObject(bmp);
    if (g_bCell) {
        for (int l = 0; l < g_bLines; l++) {
            int s0 = g_bLineStart[l], len = g_bLineLen[l];
            int j = 0;
            for (int x = 0; x < mw; x++) {
                while (j < len - 1 && x >= g_bCharX1[s0 + j]) j++;
                g_bCell[(size_t)l * mw + x] = (int16_t)(len > 0 ? s0 + j : -1);
            }
        }
    }
    SelectObject(g_textDC, oldf);
    g_bubDirty = 1;
    g_forceDraw = 1;
}

static const wchar_t *pet_name(const PetInst *p)
{
    if (p->cfg.name[0]) return p->cfg.name;
    return kLang[g_lang].names[p->index & 7];
}

static const PetInst *g_phraseYou;     /* собеседник для {you} */

/* {me} — имя говорящего, {you} — собеседника, {persona} — характер */
static void text_expand(wchar_t *out, size_t cap, const wchar_t *src)
{
    size_t o = 0;
    while (*src && o + 1 < cap) {
        const wchar_t *rep = NULL;
        wchar_t pers[40];
        size_t skip = 0;
        if (!wcsncmp(src, L"{me}", 4)) { rep = pet_name(P); skip = 4; }
        else if (!wcsncmp(src, L"{you}", 5)) {
            const PetInst *y = g_phraseYou;
            if (!y) {
                double bd = 1e18;
                for (int i = 0; i < g_petN; i++) {
                    if (g_pets[i] == P) continue;
                    double d = fabs(g_pets[i]->pet.x - g_pet.x);
                    if (d < bd) { bd = d; y = g_pets[i]; }
                }
            }
            rep = y ? pet_name(y) : pet_name(P);
            skip = 5;
        } else if (!wcsncmp(src, L"{persona}", 9)) {
            wcsncpy(pers, T(S_PERSONA_0 + clampi(g_cfg.persona, 0, NPERSONA - 1)), 39);
            pers[39] = 0;
            if (g_lang != LANG_EN) CharLowerBuffW(pers, 1);
            rep = pers;
            skip = 9;
        }
        if (rep) {
            while (*rep && o + 1 < cap) out[o++] = *rep++;
            src += skip;
        } else {
            out[o++] = *src++;
        }
    }
    out[o] = 0;
}

static void phrase_show(const wchar_t *text)
{
    if (!text || !*text) return;
    text_expand(g_bubbleText, 512, text);
    bubble_prepare();
    g_bubbleOn = 1;
    g_bubbleShownAt = g_now;
    g_bubbleHideAt = -1.0;
    int n = (int)wcslen(g_bubbleText);
    double reveal = 0.2 + fmin(0.85, n * 0.03);
    g_bubbleEnd = g_now + fmax((double)g_cfg.phraseFor, reveal + 1.2);
}

/* характеры: скорость, прыгучесть, сколько гуляет, сколько стоит, как часто болтает */
static const double kPersSpeed[NPERSONA] = { 1.00, 0.75, 0.55, 1.45 };
static const double kPersJump[NPERSONA]  = { 0.16, 0.10, 0.05, 0.30 };
static const double kPersWalk[NPERSONA]  = { 0.68, 0.50, 0.34, 0.86 };
static const double kPersIdle[NPERSONA]  = { 1.00, 1.40, 2.40, 0.50 };
static const double kPersTalk[NPERSONA]  = { 0.85, 1.00, 1.50, 0.75 };

static int persona(void) { return clampi(g_cfg.persona, 0, NPERSONA - 1); }

static void phrase_show_you(const wchar_t *text, const PetInst *you)
{
    g_phraseYou = you;
    phrase_show(text);
    g_phraseYou = NULL;
}

static void phrase_next_timer(void)
{
    g_nextPhrase = g_cfg.phraseEvery * kPersTalk[persona()] * (0.7 + 0.6 * frand());
    if (g_nextPhrase < 2.0) g_nextPhrase = 2.0;
}

/* 1 — новогодняя шапка (декабрь — 14 января), 2 — шляпа ведьмы (Хэллоуин), 0 — нет */
static int hat_kind(void)
{
    if (!g_hats) return 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    if (st.wMonth == 12 || (st.wMonth == 1 && st.wDay <= 14)) return 1;
    if ((st.wMonth == 10 && st.wDay >= 25) || (st.wMonth == 11 && st.wDay <= 2)) return 2;
    return 0;
}

/* 0 — день, 1 — поздний вечер (зевает), 2 — ночь (спит) */
static int night_state(void)
{
    if (!g_sleepOn) return 0;
    SYSTEMTIME st;
    GetLocalTime(&st);
    if (st.wHour >= 23 || st.wHour < 7) return 2;
    return st.wHour == 22 ? 1 : 0;
}

static void phrase_random(void)
{
    if (P->sleeping) { phrase_show(T(S_PH_ZZZ)); phrase_next_timer(); return; }
    if (night_state() == 1 && frand() < 0.3) { phrase_show(T(S_PH_YAWN)); phrase_next_timer(); return; }
    words_reload_if_changed();
    const LangPack *L = &kLang[g_lang];
    int pi = persona();
    int hk = hat_kind();
    if (P->hunger > 0.6 && frand() < 0.45)
        phrase_show(T(frand() < 0.5 ? S_PH_HUNGRY : S_PH_HUNGRY2));
    else if (hk && frand() < 0.2)
        phrase_show(T(hk == 1 ? S_PH_XMAS : S_PH_HALLOWEEN));
    else if (frand() < 0.35 && L->nPersona[pi] > 0)
        phrase_show(L->persona[pi][(int)(frand() * L->nPersona[pi]) % L->nPersona[pi]]);
    else
        phrase_show(words_pick());
    phrase_next_timer();
}

static void phrase_from(const wchar_t **list, int n)
{
    phrase_show(list[(int)(frand() * n) % n]);
    phrase_next_timer();
}

/* ------------------------------------------------------------------ */
/*  Масштабированный спрайт                                            */
/* ------------------------------------------------------------------ */

static int sprite_width_for(int hgt)
{
    if (!g_src.px || g_src.h <= 0) return hgt;
    double ar = (double)g_src.w / (double)g_src.h;
    return clampi((int)(hgt * ar + 0.5), imax(16, hgt / 3), hgt * 3);
}

/* треугольник со сглаживанием (для шапок) */
static void fill_tri(Bitmap32 *b, double ax, double ay, double bx, double by, double cx, double cy,
                     double r, double g, double bl)
{
    double s = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (fabs(s) < 1e-6) return;
    double P_[3][2] = { { ax, ay }, { bx, by }, { cx, cy } };
    int x0 = (int)floor(fmin(ax, fmin(bx, cx))), x1 = (int)ceil(fmax(ax, fmax(bx, cx)));
    int y0 = (int)floor(fmin(ay, fmin(by, cy))), y1 = (int)ceil(fmax(ay, fmax(by, cy)));
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            double px = x + 0.5, py = y + 0.5, dmin = 1e9;
            for (int e = 0; e < 3; e++) {
                double *p0 = P_[e], *p1 = P_[(e + 1) % 3];
                double ex = p1[0] - p0[0], ey = p1[1] - p0[1], len = hypot(ex, ey);
                double d = ((px - p0[0]) * ey - (py - p0[1]) * ex) / len * (s > 0 ? -1 : 1);
                if (d < dmin) dmin = d;
            }
            double c = clampd(dmin + 0.5, 0.0, 1.0);
            if (c > 0.002) px_over(b, x, y, r, g, bl, c);
        }
}

/* Надевает шапку: сверху добавляется место, шапка садится на макушку. */
static void sprite_add_hat(Bitmap32 *s, int kind)
{
    int w = s->w, h = s->h, m = (int)(h * 0.36);
    /* макушка: первая непрозрачная строка и её середина */
    int ty = 0;
    for (; ty < h; ty++) {
        int hit = 0;
        for (int x = 0; x < w && !hit; x++) hit = (s->px[(size_t)ty * w + x] >> 24) > 140;
        if (hit) break;
    }
    if (ty >= h) return;
    double sx = 0, n = 0;
    int band = imax(2, h / 10);
    for (int y = ty; y < imin(h, ty + band); y++)
        for (int x = 0; x < w; x++)
            if ((s->px[(size_t)y * w + x] >> 24) > 140) { sx += x; n++; }
    double hx = n > 0 ? sx / n : w / 2.0;
    Bitmap32 d = { 0, 0, NULL };
    bmp_alloc(&d, w, h + m);
    if (!d.px) return;
    memset(d.px, 0, (size_t)w * (h + m) * 4);
    memcpy(d.px + (size_t)m * w, s->px, (size_t)w * h * 4);
    double hh = h * 0.34, hw = fmin(w * 0.50, h * 0.46);
    double by = m + ty + hh * 0.22;             /* низ шапки чуть ниже макушки */
    if (kind == 1) {                            /* Дед Мороз */
        double axp = hx + hw * 0.42, ayp = by - hh;
        fill_tri(&d, hx - hw / 2, by, hx + hw / 2, by, axp, ayp, 205, 32, 44);
        fill_tri(&d, hx + hw * 0.05, by - hh * 0.45, hx + hw / 2, by, axp, ayp, 165, 20, 34);
        fill_rr(&d, hx - hw * 0.6, by - hh * 0.17, hx + hw * 0.6, by + hh * 0.13, hh * 0.15, 250, 250, 250, 1.0);
        fill_circle(&d, axp, ayp, hh * 0.13, 255, 255, 255, 1.0);
    } else {                                    /* ведьма */
        double axp = hx + hw * 0.18, ayp = by - hh * 1.15;
        fill_rr(&d, hx - hw * 0.85, by - hh * 0.1, hx + hw * 0.85, by + hh * 0.08, hh * 0.09, 45, 30, 70, 1.0);
        fill_tri(&d, hx - hw * 0.38, by, hx + hw * 0.38, by, axp, ayp, 60, 40, 95);
        fill_rr(&d, hx - hw * 0.37, by - hh * 0.26, hx + hw * 0.37, by - hh * 0.1, 0, 255, 140, 30, 1.0);
    }
    bmp_free(s);
    *s = d;
}

static void ensure_scaled(void)
{
    int h = g_cfg.size;
    int useFrame = g_cfg.frame && !g_srcHasAlpha && !g_srcIsBlob;
    int hat = hat_kind();
    int key = useFrame | (hat << 1);
    if (g_scaled.px && g_scaledH == h && g_scaledFrame == key) return;

    int w = sprite_width_for(h);
    resize_area(&g_src, w, h, &g_scaled);

    if (useFrame && g_scaled.px) {
        double r = h * 0.14;
        double bw = clampd(h * 0.025, 1.5, 4.0);
        for (int y = 0; y < g_scaled.h; y++)
            for (int x = 0; x < g_scaled.w; x++) {
                double d = sd_rrect(x + 0.5, y + 0.5, 0, 0, g_scaled.w, g_scaled.h, r);
                double c = clampd(0.5 - d, 0.0, 1.0);
                uint32_t *pp = &g_scaled.px[(size_t)y * g_scaled.w + x];
                uint32_t a = (uint32_t)(((*pp >> 24) & 255) * c);
                *pp = (a << 24) | (*pp & 0x00FFFFFF);
                double cb = clampd(0.5 - (fabs(d + bw * 0.5) - bw * 0.5), 0.0, 1.0) * c;
                if (cb > 0.01) px_over(&g_scaled, x, y, 255, 255, 255, cb * 0.95);
            }
    }
    if (hat && g_scaled.px) sprite_add_hat(&g_scaled, hat);
    /* премультиплицированная копия для blit_pm */
    bmp_alloc(&g_spritePM, g_scaled.w, g_scaled.h);
    if (g_spritePM.px) {
        memcpy(g_spritePM.px, g_scaled.px, (size_t)g_scaled.w * g_scaled.h * 4);
        bmp_premultiply(&g_spritePM);
    }
    g_scaledH = h;
    g_scaledFrame = key;
    g_bubDirty = 1;
}

/* ------------------------------------------------------------------ */
/*  Мониторы                                                           */
/* ------------------------------------------------------------------ */

static BOOL CALLBACK mons_cb(HMONITOR hm, HDC dc, LPRECT rc, LPARAM lp)
{
    (void)dc; (void)rc; (void)lp;
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (g_monN < 16 && GetMonitorInfoW(hm, &mi)) {
        g_mons[g_monN].mon = mi.rcMonitor;
        g_mons[g_monN].work = mi.rcWork;
        g_monN++;
    }
    return TRUE;
}

/* перечитываем мониторы по WM_DISPLAYCHANGE/WM_SETTINGCHANGE и раз в 5 с на всякий случай */
static void mons_refresh(int force)
{
    if (!force && g_monN > 0 && g_now - g_monAt < 5.0) return;
    g_monN = 0;
    EnumDisplayMonitors(NULL, NULL, mons_cb, 0);
    if (!g_monN) {
        RECT wa;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        g_mons[0].work = wa;
        g_mons[0].mon.left = 0;
        g_mons[0].mon.top = 0;
        g_mons[0].mon.right = GetSystemMetrics(SM_CXSCREEN);
        g_mons[0].mon.bottom = GetSystemMetrics(SM_CYSCREEN);
        g_monN = 1;
    }
    g_virt = g_mons[0].mon;
    for (int i = 1; i < g_monN; i++) UnionRect(&g_virt, &g_virt, &g_mons[i].mon);
    g_monAt = g_now;
}

static int on_screen(double x, double y)
{
    for (int i = 0; i < g_monN; i++) {
        const RECT *r = &g_mons[i].mon;
        if (x >= r->left && x < r->right && y >= r->top && y < r->bottom) return 1;
    }
    return 0;
}

static int mon_at(double x, double y)
{
    int best = 0;
    double bd = 1e18;
    for (int i = 0; i < g_monN; i++) {
        const RECT *r = &g_mons[i].mon;
        double dx = x < r->left ? r->left - x : (x >= r->right ? x - r->right + 1 : 0);
        double dy = y < r->top ? r->top - y : (y >= r->bottom ? y - r->bottom + 1 : 0);
        double d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static double floor_below(double x, double feet)
{
    double best = 1e9;
    for (int i = 0; i < g_monN; i++) {
        const MonInfo *m = &g_mons[i];
        if (x < m->mon.left || x >= m->mon.right) continue;
        double b = m->work.bottom;
        if (b >= feet - 8 && b < best) best = b;
    }
    return best;
}

/* ------------------------------------------------------------------ */
/*  Физика                                                             */
/* ------------------------------------------------------------------ */

static void pet_half(double *hw, double *hh)
{
    double w = g_scaled.px ? g_scaled.w : g_cfg.size;
    double h = g_scaled.px ? g_scaled.h : g_cfg.size;
    double sq = clampd(g_pet.sq, 0.55, 1.45);
    *hw = w * 0.5 * (1.0 + (1.0 - sq) * 0.55);
    *hh = h * 0.5 * sq;
}

static void pet_extents(double *ex, double *ey)
{
    double hw, hh;
    pet_half(&hw, &hh);
    double c = fabs(cos(g_pet.ang)), s = fabs(sin(g_pet.ang));
    *ex = hw * c + hh * s;
    *ey = hw * s + hh * c;
}

static double wrap_pi(double a)
{
    a = fmod(a + PI, TAU);
    if (a < 0) a += TAU;
    return a - PI;
}

static void pet_launch(void)
{
    double v0 = sqrt(2.0 * (double)g_cfg.gravity * (double)g_cfg.jump);
    g_pet.vy = -v0;
    if (g_pet.mode == MODE_WALK) g_pet.vx = g_pet.dir * fmax((double)g_cfg.speed * kPersSpeed[persona()], 40.0);
    g_pet.onGround = 0;
    g_pet.sqVel += 5.0;
    g_pet.bob = 0;
}

static void pet_jump(void)
{
    if (P->sleeping) {
        P->sleeping = 0;
        P->wakeUntil = g_now + 300;          /* разбудили — 5 минут не спит */
        phrase_show(T(S_PH_WOKE));
        phrase_next_timer();
    }
    if (!g_pet.onGround) return;
    g_pet.crouch = 0.11;
}

static void pet_choose_behavior(void)
{
    double r = frand();
    int pi = persona();
    double cfgV = (double)g_cfg.speed * kPersSpeed[pi];
    if (r < kPersJump[pi] && g_cfg.jump > 0) {
        pet_jump();
        g_pet.modeTimer = 0.6;
        return;
    }
    if (cfgV > 0 && r < kPersWalk[pi]) {
        if (g_pet.mode != MODE_WALK || (g_cfg.turn && frand() < 0.35))
            g_pet.dir = (g_cfg.turn && frand() < 0.5) ? -g_pet.dir : g_pet.dir;
        if (g_pet.dir == 0) g_pet.dir = 1;
        g_pet.mode = MODE_WALK;
        g_pet.modeTimer = 1.6 + frand() * 4.0;
    } else {
        g_pet.mode = MODE_IDLE;
        g_pet.modeTimer = (0.8 + frand() * 2.4) * kPersIdle[pi];
    }
}

static void spring_sq(double target, double dt)
{
    g_pet.sqVel += (-(g_pet.sq - target) * 260.0 - g_pet.sqVel * 11.0) * dt;
    g_pet.sq += g_pet.sqVel * dt;
    if (g_pet.sq < 0.55) { g_pet.sq = 0.55; g_pet.sqVel = 0; }
    if (g_pet.sq > 1.45) { g_pet.sq = 1.45; g_pet.sqVel = 0; }
}

static void spring_ang(double target, double k, double c, double dt)
{
    g_pet.angVel += (-(g_pet.ang - target) * k - g_pet.angVel * c) * dt;
    g_pet.ang += g_pet.angVel * dt;
}

static void ground_step(double dt)
{
    double cfgV = (double)g_cfg.speed * kPersSpeed[persona()] * (P->hunger > 0.6 ? 0.7 : 1.0);
    double ex, ey;
    pet_extents(&ex, &ey);
    double feet = g_pet.y + ey + g_pet.bob;

    if (g_pet.stun > 0) g_pet.stun -= dt;

    if (g_pet.crouch > 0) {
        g_pet.crouch -= dt;
        g_pet.vx *= exp(-10.0 * dt);
        spring_sq(0.78, dt);
        if (g_pet.crouch <= 0) {
            g_pet.crouch = 0;
            pet_launch();
            return;
        }
    } else {
        g_pet.modeTimer -= dt;
        if (g_pet.modeTimer <= 0 && g_pet.stun <= 0 && !g_pet.talk && !P->patting && P->eatUntil <= g_now && !P->sleeping)
            pet_choose_behavior();
    }

    double target = (g_pet.mode == MODE_WALK && g_pet.crouch <= 0 && g_pet.stun <= 0 && !g_pet.talk &&
                     !P->patting && P->eatUntil <= g_now && !P->sleeping) ? g_pet.dir * cfgV : 0.0;
    double acc = fabs(g_pet.vx) > cfgV + 5 ? 1400.0 : (target != 0 ? 420.0 : 700.0);
    double dv = target - g_pet.vx;
    double maxd = acc * dt;
    if (fabs(dv) > maxd) dv = dv > 0 ? maxd : -maxd;
    g_pet.vx += dv;
    double accel = dv / fmax(dt, 1e-4);

    double nx = g_pet.x + g_pet.vx * dt;
    double edge = nx + (g_pet.vx >= 0 ? ex : -ex);
    int blocked = !on_screen(edge, g_pet.y);
    double nf = floor_below(nx, feet);
    if (!blocked && nf > 1e8) blocked = 1;
    if (blocked) {
        g_pet.vx = 0;
        g_pet.dir = -g_pet.dir;
        if (g_pet.dir == 0) g_pet.dir = 1;
    } else {
        g_pet.x = nx;
        if (nf > feet + 3) {
            g_pet.onGround = 0;
            g_pet.vy = 0;
            g_pet.bob = 0;
            return;
        }
        feet = nf;
    }

    double speed = fabs(g_pet.vx);
    double sf = clampd(speed / 70.0, 0.0, 1.0);

    if (g_pet.vx > 3) g_pet.facing = 1;
    else if (g_pet.vx < -3) g_pet.facing = -1;
    else if (g_pet.mode == MODE_IDLE && g_cfg.turn && g_pet.stun <= 0 && !g_pet.talk && frand() < dt * 0.25)
        g_pet.facing = -g_pet.facing;
    if (g_pet.talk && speed < 3) g_pet.facing = g_pet.talkFace;

    double h = g_scaled.px ? g_scaled.h : g_cfg.size;
    double stride = clampd(h * 0.42, 26.0, 150.0);
    double oldPhase = g_pet.phase;
    if (speed > 2) g_pet.phase += speed / stride * PI * dt;
    else {
        double nearP = floor(g_pet.phase / PI + 0.5) * PI;
        g_pet.phase += (nearP - g_pet.phase) * clampd(dt * 10, 0, 1);
    }
    if (floor(g_pet.phase / PI) != floor(oldPhase / PI) && speed > 10)
        g_pet.sqVel -= 0.9 * sf;

    double bobT = fabs(sin(g_pet.phase)) * h * 0.06 * sf;
    g_pet.bob += (bobT - g_pet.bob) * clampd(dt * 30.0, 0, 1);

    double waddle = sin(g_pet.phase) * 0.06 * sf;
    double lean = (g_pet.vx / fmax(cfgV, 60.0)) * 0.05 + clampd(accel * 0.00008, -0.12, 0.12);
    double nearest = floor(g_pet.ang / TAU + 0.5) * TAU;
    spring_ang(nearest + waddle + lean, 170.0, 15.0, dt);

    double sqT = 1.0;
    if (g_pet.mode == MODE_IDLE && speed < 5) sqT = 1.0 + 0.015 * sin(g_now * 2.6);
    if (P->sleeping) sqT = 0.90 + 0.03 * sin(g_now * 1.7);           /* спит: медленно дышит */
    if (P->patting) sqT = 0.93 + 0.025 * sin(g_now * 11.0);          /* жмурится от удовольствия */
    if (P->eatUntil > g_now) sqT = 0.86 + 0.05 * sin(g_now * 17.0);  /* хрустит печенькой */
    if (g_pet.crouch <= 0) spring_sq(sqT, dt);

    pet_extents(&ex, &ey);
    g_pet.y = feet - ey - g_pet.bob;
    g_pet.vy = 0;
}

static void air_step(double dt)
{
    double g = (double)g_cfg.gravity;
    double e = g_cfg.bounce / 100.0;
    double ex, ey;
    pet_extents(&ex, &ey);
    double prevFeet = g_pet.y + ey;
    int m = mon_at(g_pet.x, g_pet.y);

    g_pet.vy += g * dt;
    double sp = hypot(g_pet.vx, g_pet.vy);
    double f = 1.0 / (1.0 + 0.00020 * sp * dt);
    g_pet.vx *= f;
    g_pet.vy *= f;

    g_pet.x += g_pet.vx * dt;
    g_pet.y += g_pet.vy * dt;
    g_pet.ang += g_pet.angVel * dt;
    g_pet.angVel *= exp(-0.12 * dt);

    spring_sq(1.0 + clampd(fabs(g_pet.vy) / 7000.0, 0.0, 0.12), dt);

    if (g_pet.vx > 40) g_pet.facing = 1;
    else if (g_pet.vx < -40) g_pet.facing = -1;

    pet_extents(&ex, &ey);
    const RECT *mr = &g_mons[m].mon;

    if (g_pet.x - ex < mr->left && !on_screen(mr->left - 1, g_pet.y)) {
        g_pet.x = mr->left + ex;
        if (g_pet.vx < 0) {
            double imp = -g_pet.vx;
            g_pet.vx = imp * fmax(e, 0.15);
            g_pet.angVel = -g_pet.angVel * 0.5 + g_pet.vy * 0.004;
            g_pet.sqVel += imp * 0.0012;
        }
    }
    if (g_pet.x + ex > mr->right && !on_screen(mr->right, g_pet.y)) {
        g_pet.x = mr->right - ex;
        if (g_pet.vx > 0) {
            double imp = g_pet.vx;
            g_pet.vx = -imp * fmax(e, 0.15);
            g_pet.angVel = -g_pet.angVel * 0.5 - g_pet.vy * 0.004;
            g_pet.sqVel += imp * 0.0012;
        }
    }
    if (g_pet.y - ey < mr->top && !on_screen(g_pet.x, mr->top - 1)) {
        g_pet.y = mr->top + ey;
        if (g_pet.vy < 0) {
            g_pet.vy = -g_pet.vy * fmax(e, 0.15);
            g_pet.angVel += g_pet.vx * 0.003;
            g_pet.sqVel -= 1.5;
        }
    }

    double fl = floor_below(g_pet.x, prevFeet);
    if (fl < 1e8 && g_pet.y + ey >= fl) {
        double impact = g_pet.vy;
        g_pet.y = fl - ey;
        if (impact > 280.0 && e > 0.01) {
            g_pet.vy = -impact * e;
            double hw, hh;
            pet_half(&hw, &hh);
            double rr = fmax(hh, 10.0);
            double slip = g_pet.vx - g_pet.angVel * rr;
            g_pet.vx -= slip * 0.25;
            g_pet.angVel += slip * 0.25 / rr;
            g_pet.vx *= 0.88;
            g_pet.sqVel -= impact * 0.0016;
        } else {
            g_pet.onGround = 1;
            g_pet.vy = 0;
            g_pet.sqVel -= clampd(impact, 0, 2500) * 0.0018;
            g_pet.ang = wrap_pi(g_pet.ang);
            g_pet.angVel = clampd(g_pet.angVel, -8, 8);
            g_pet.mode = MODE_IDLE;
            g_pet.modeTimer = 0.35 + frand() * 0.8;
            g_pet.bob = 0;
            g_pet.phase = 0;
        }
    }

    if (g_pet.y > g_virt.bottom + 600 || g_pet.x < g_virt.left - 600 || g_pet.x > g_virt.right + 600) {
        int pm = mon_at(0, 0);
        g_pet.x = (g_mons[pm].work.left + g_mons[pm].work.right) / 2.0;
        g_pet.y = g_mons[pm].work.top + 50;
        g_pet.vx = g_pet.vy = 0;
    }
}

static void drag_step(double dt)
{
    double target = clampd(g_dragVX * 0.00045, -0.75, 0.75);
    double nearest = floor(g_pet.ang / TAU + 0.5) * TAU;
    spring_ang(nearest + target, 70.0, 5.5, dt);
    spring_sq(1.05, dt);
    g_dragVX *= exp(-6.0 * dt);
    if (fabs(g_dragVX) > 60) g_pet.facing = g_dragVX > 0 ? 1 : -1;
}

static void pets_react(PetInst *who);

static void physics_step(double dt)
{
    if (g_pet.dragging) {
        drag_step(dt);
    } else if (g_pet.onGround) {
        ground_step(dt);
    } else {
        double vyBefore = g_pet.vy;
        air_step(dt);
        if (g_pet.onGround && vyBefore > 1500 && frand() < 0.5) {
            g_pet.stun = 0.9;
            phrase_from(kLang[g_lang].landed, kLang[g_lang].nLanded);
        }
        if (g_pet.onGround && vyBefore > 1100) pets_react(P);
    }
    double ft = (double)g_pet.facing;
    double step = dt * 7.0;
    if (g_pet.face < ft) g_pet.face = fmin(ft, g_pet.face + step);
    else if (g_pet.face > ft) g_pet.face = fmax(ft, g_pet.face - step);
}

/* ------------------------------------------------------------------ */
/*  Облачко (M3): готовая картинка, перерисовывается редко             */
/* ------------------------------------------------------------------ */

static void bubble_build(int tailOff)
{
    double fp = g_bFontPx;
    double padX = fp * 1.0, padY = fp * 0.62;
    double bw = g_bTextW + padX * 2, bh = g_bTextH + padY * 2;
    double rad = fmin(bh * 0.5, fp * 1.25);
    double tailH = fp * 0.62, tailW = fp * 0.95;
    double m = S(12);
    int W = (int)ceil(bw + m * 2), H = (int)ceil(bh + tailH + m * 2 + S(4));
    Bitmap32 b = {0, 0, NULL};
    bmp_alloc(&b, W, H);
    if (!b.px) return;

    double tipX = m + bw / 2 + tailOff, tipY = m + bh + tailH;
    Shape s;
    shape_rrect(&s, m, m, m + bw, m + bh, rad);
    shape_add_tri(&s, tipX, tipY, tailW / 2, tailH + rad * 0.6, fp * 0.25);
    elevation(&b, &s, 1, 1.0);
    fill_shape(&b, &s, C3(g_m3.bubble), 1.0);
    bmp_premultiply(&b);

    bmp_free(&g_bubPM);
    g_bubPM = b;
    g_bubPivX = tipX;
    g_bubPivY = tipY;
    g_bubTextX = (int)floor(m + padX + 0.5);
    g_bubTextY = (int)floor(m + padY + 0.5);
    g_bubTailOff = tailOff;
    g_bubScheme = g_schemeVer;
    g_bubDirty = 0;
}

static void bubble_progress(double *pBody, double *pText)
{
    double t = g_now - g_bubbleShownAt;
    double p = spring01(t, 17.0, 0.62);
    double ta = clampd((t - 0.16) / 0.12, 0.0, 1.0);
    if (g_bubbleHideAt >= 0) {
        double h = (g_now - g_bubbleHideAt) / 0.2;
        p *= 1.0 - ease_in_cubic(h);
        ta *= 1.0 - clampd((g_now - g_bubbleHideAt) / 0.08, 0.0, 1.0);
    }
    *pBody = p;
    *pText = ta;
}

/* текст поверх облачка: каждая буква всплывает и проявляется по очереди */
static int bubble_draw_text(uint32_t *dst, int dw, int dh, int tx, int ty, double pText)
{
    if (!g_bMask || !g_bCell || pText <= 0.0) return 0;
    int n = (int)wcslen(g_bubbleText);
    if (n > BMAXCH - 1) n = BMAXCH - 1;
    double delay = fmin(0.03, 0.85 / fmax(n, 1));
    double tr = g_now - g_bubbleShownAt - 0.18;
    double rise = g_bFontPx * 0.45;
    int animating = 0;
    for (int k = 0; k < n; k++) {
        double a = clampd((tr - k * delay) / 0.18, 0.0, 1.0);
        if (a < 1.0) animating = 1;
        double ea = ease_out_cubic(a);
        g_bCharA[k] = (uint32_t)(ea * pText * 256.0);
        g_bCharDY[k] = (int)((1.0 - ea) * rise + 0.5);
    }
    uint32_t cr = (uint32_t)g_m3.onBubble.r, cg = (uint32_t)g_m3.onBubble.g, cb = (uint32_t)g_m3.onBubble.b;
    for (int l = 0; l < g_bLines; l++) {
        int ly0 = l * g_bLineH;
        for (int yy = 0; yy < g_bLineH; yy++) {
            int dy = ty + ly0 + yy;
            if (dy < 0 || dy >= dh) continue;
            uint32_t *dr = dst + (size_t)dy * dw;
            for (int xx = 0; xx < g_bMaskW; xx++) {
                int dx = tx + xx;
                if (dx < 0 || dx >= dw) continue;
                int ci = g_bCell[(size_t)l * g_bMaskW + xx];
                if (ci < 0 || ci >= n || g_bCharA[ci] == 0) continue;
                int sy = ly0 + yy - g_bCharDY[ci];
                if (sy < ly0) continue;
                uint32_t cv = g_bMask[(size_t)sy * g_bMaskW + xx];
                if (cv < 3) continue;
                uint32_t a = (cv * g_bCharA[ci]) >> 8;
                if (!a) continue;
                uint32_t px = (a << 24) | (((cr * a) / 255) << 16) | (((cg * a) / 255) << 8) | ((cb * a) / 255);
                pm_over(&dr[dx], px);
            }
        }
    }
    return animating;
}

/* ------------------------------------------------------------------ */
/*  Сердечки (гладенье, угощение)                                      */
/* ------------------------------------------------------------------ */

/* доля пикселя внутри сердечка: (x²+y²−1)³ − x²y³ ≤ 0 (y вверх), суперсэмпл 3×3 */
static double cov_heart(double cx, double cy, double s, int x, int y)
{
    int hit = 0;
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            double fx = (x + (i + 0.5) / 3.0 - cx) / s;
            double fy = (cy - (y + (j + 0.5) / 3.0)) / s;
            double q = fx * fx + fy * fy - 1.0;
            if (q * q * q - fx * fx * fy * fy * fy <= 0.0) hit++;
        }
    return hit / 9.0;
}

/* пиксель в премультиплицированную поверхность питомца */
static void pm_put(Bitmap32 *b, int x, int y, double r, double g, double bl, double a)
{
    if (x < 0 || y < 0 || x >= b->w || y >= b->h || a <= 0.0) return;
    if (a > 1.0) a = 1.0;
    uint32_t A = (uint32_t)(a * 255.0 + 0.5);
    uint32_t rr = (uint32_t)clampd(r, 0, 255), gg = (uint32_t)clampd(g, 0, 255),
             bb = (uint32_t)clampd(bl, 0, 255);
    uint32_t p = (A << 24) | (A * rr / 255 << 16) | (A * gg / 255 << 8) | (A * bb / 255);
    pm_over(&b->px[(size_t)y * b->w + x], p);
}

/* сердечки всплывают над головой: гладят / поел / съел печеньку */
static void draw_hearts(Bitmap32 *b, double cx, double cy, double ey)
{
    double t = g_now - P->heartsAt;
    if (t < 0.0 || t > 1.9) return;
    double h = g_scaled.px ? g_scaled.h : g_cfg.size;
    for (int i = 0; i < 3; i++) {
        double p = clampd((t - i * 0.17) / 1.4, 0.0, 1.0);
        if (p <= 0.004 || p >= 0.996) continue;
        double a = sin(p * PI) * 0.85;
        double s = h * (0.085 - 0.008 * i);
        double hx = cx + (i - 1) * h * 0.17 + sin(p * 7.0 + i * 2.1) * h * 0.05;
        double hy = cy - ey - h * 0.12 - ease_out_cubic(p) * h * 0.38;
        int X0 = imax(0, (int)floor(hx - s * 1.25)), X1 = imin(b->w, (int)ceil(hx + s * 1.25));
        int Y0 = imax(0, (int)floor(hy - s * 1.25)), Y1 = imin(b->h, (int)ceil(hy + s * 1.40));
        for (int y = Y0; y < Y1; y++)
            for (int x = X0; x < X1; x++) {
                double c = cov_heart(hx, hy, s, x, y);
                if (c > 0.001) pm_put(b, x, y, 255, 96, 132, a * c);
            }
    }
}

/* ------------------------------------------------------------------ */
/*  Печеньки: виды, ресурсы и то, как питомец на них реагирует         */
/* ------------------------------------------------------------------ */

#define NCOOKIES 6

static const struct {
    const wchar_t *res;      /* имя RCDATA ресурса в pet.rc */
    double dur;              /* множитель времени полёта */
    double spin;             /* множитель закрутки в полёте */
    double bounce;           /* 0 — не прыгает, больше 1 — бодрит после еды */
    double scale;            /* множитель размера печеньки */
} kCookies[NCOOKIES] = {
    { L"CK1", 0.90, 0.55, 1.00, 0.92 },   /* пиксельная */
    { L"CK2", 0.95, 1.60, 1.30, 1.05 },   /* звёздная */
    { L"CK3", 1.00, 1.00, 1.00, 1.00 },   /* шоколадная */
    { L"CK4", 1.40, 0.70, 0.60, 0.85 },   /* орео — вальяжно */
    { L"CK5", 0.80, 1.35, 1.60, 1.00 },   /* красный бархат — бодрит */
    { L"CK6", 0.75, 1.10, 0.00, 0.90 },   /* пряничный человечек — он живой! */
};

/* ------------------------------------------------------------------ */
/*  Печенька: летит к питомцу по дуге и съедается                      */
/* ------------------------------------------------------------------ */

static struct {
    int active, type;
    PetInst *pet;
    double t0, dur, x0, y0, x1, y1, rot, spin;
    int pad;
    HWND hwnd;
    LayerSurf surf;
    Bitmap32 src, pm;          /* картинка и её премультиплицированная копия под нужный размер */
    int pmH, srcType;
    int reg;
} g_cookie;

static void cookie_cancel(void)
{
    if (g_cookie.hwnd) { DestroyWindow(g_cookie.hwnd); g_cookie.hwnd = NULL; }
    lsurf_free(&g_cookie.surf);
    g_cookie.active = 0;
    g_cookie.pet = NULL;
}

/* подгоняем выбранную печеньку под размер питомца */
static int cookie_prepare(int hgt, int type)
{
    type = clampi(type, 0, NCOOKIES - 1);
    if (g_cookie.pm.px && g_cookie.pmH == hgt && g_cookie.type == type && g_cookie.pm.w > 0) return 1;
    if (g_cookie.srcType != type || !g_cookie.src.px) {
        g_cookie.srcType = type;
        bmp_free(&g_cookie.src);
        bmp_free(&g_cookie.pm);
        g_cookie.pmH = -1;
        if (!image_load_resource(kCookies[type].res, &g_cookie.src)) make_blob(&g_cookie.src, 96);
    }
    if (!g_cookie.src.px || !g_cookie.src.h) return 0;
    double ar = (double)g_cookie.src.w / (double)g_cookie.src.h;
    int w = clampi((int)(hgt * ar + 0.5), 6, hgt * 4);
    bmp_alloc(&g_cookie.pm, w, hgt);
    if (!g_cookie.pm.px) return 0;
    resize_area(&g_cookie.src, w, hgt, &g_cookie.pm);
    bmp_premultiply(&g_cookie.pm);
    g_cookie.pmH = hgt;
    g_cookie.type = type;
    return 1;
}

static LRESULT CALLBACK cookie_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)hwnd; (void)wp; (void)lp;
    if (msg == WM_PAINT) { ValidateRect(hwnd, NULL); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* запустить выбранную печеньку из точки (обычно у курсора) к питомцу */
static int cookie_launch(PetInst *p, POINT from, int type)
{
    if (!pet_valid(p) || g_cookie.active) return 0;
    type = clampi(type, 0, NCOOKIES - 1);
    cookie_cancel();
    int hgt = clampi((int)(p->cfg.size * 42 * kCookies[type].scale / 100), 26, 190);
    if (!cookie_prepare(hgt, type)) return 0;
    int pad = (int)ceil(hypot((double)g_cookie.pm.w, (double)g_cookie.pm.h) * 1.45);
    if (!g_cookie.reg) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.lpfnWndProc = cookie_proc;
        wc.hInstance = g_inst;
        wc.lpszClassName = L"MiniPetsCookie";
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        if (!RegisterClassW(&wc)) return 0;
        g_cookie.reg = 1;
    }
    g_cookie.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                                    WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
                                    L"MiniPetsCookie", L"MiniPets", WS_POPUP,
                                    from.x - pad / 2, from.y - pad / 2, pad, pad,
                                    NULL, NULL, g_inst, NULL);
    if (!g_cookie.hwnd) return 0;
    if (!lsurf_reserve(&g_cookie.surf, pad, pad)) { cookie_cancel(); return 0; }
    g_cookie.pet = p;
    g_cookie.x0 = from.x;
    g_cookie.y0 = from.y;
    g_cookie.x1 = p->pet.x + p->pet.facing * hgt * 0.2;
    g_cookie.y1 = p->pet.y;
    double dist = hypot(g_cookie.x1 - g_cookie.x0, g_cookie.y1 - g_cookie.y0);
    g_cookie.dur = clampd(dist / 1300.0, 0.45, 1.5) * kCookies[type].dur;
    g_cookie.t0 = g_now;
    g_cookie.rot = (frand() - 0.5) * 1.2;
    g_cookie.spin = (frand() - 0.5) * 6.0 * kCookies[type].spin;
    g_cookie.pad = pad;
    g_cookie.active = 1;
    ShowWindow(g_cookie.hwnd, SW_SHOWNOACTIVATE);
    return 1;
}

/* каждый тик: полёт по дуге, в конце — питомец ест */
static void cookie_tick(void)
{
    if (!g_cookie.active) return;
    if (!g_cookie.hwnd) { g_cookie.active = 0; return; }
    PetInst *p = g_cookie.pet;
    if (!pet_valid(p) || !p->hwnd || p->fsHidden) { cookie_cancel(); return; }

    double hh = (p->scaled.px ? p->scaled.h : p->cfg.size) * 0.5;
    g_cookie.x1 = p->pet.x + p->pet.facing * hh * 0.22;   /* «рот» — чуть выше морды */
    g_cookie.y1 = p->pet.y;

    double t = (g_now - g_cookie.t0) / g_cookie.dur;
    if (t < 0) t = 0;
    if (t >= 1.0) {
        int type = g_cookie.type;
        int petAlive = pet_valid(p);
        cookie_cancel();
        if (!petAlive) return;
        /* реакции: у каждой печеньки своя — фраза и сила бодрости на приземлении */
        PetInst *sv = P;
        P = p;
        p->hunger = 0;                       /* наелся */
        p->eatUntil = g_now + 1.0;           /* хрустит */
        p->heartsAt = g_now + 0.45;          /* потом сердечки */
        if (kCookies[type].bounce < 0.01) {
            /* пряничный человечек живой: питомец на секунду ошалевает */
            p->pet.stun = 0.5;
            p->pet.dir = p->pet.facing;
            p->pet.vx = p->pet.facing * 120.0;
        } else {
            if (p->pet.onGround && !p->pet.dragging && p->pet.crouch <= 0)
                p->pet.crouch = 0.12;        /* радостный прыжок */
            p->pet.sqVel += (kCookies[type].bounce - 1.0) * 1.6;
        }
        if (!p->bubbleOn) {
            phrase_show(T(frand() < 0.25 ? S_PH_EAT2 : S_CK_PHRASE_0 + type));
            phrase_next_timer();
        }
        P_restore(sv);
        return;
    }
    double pr = ease_emph(t);
    double u = 1.0 - pr;
    double arc = clampd(fabs(g_cookie.x1 - g_cookie.x0) * 0.22, 24.0, 260.0);
    double ctlx = (g_cookie.x0 + g_cookie.x1) * 0.5;
    double ctly = fmin(g_cookie.y0, g_cookie.y1) - arc;
    double x = u * u * g_cookie.x0 + 2 * u * pr * ctlx + pr * pr * g_cookie.x1;
    double y = u * u * g_cookie.y0 + 2 * u * pr * ctly + pr * pr * g_cookie.y1;
    double rot = g_cookie.rot + g_cookie.spin * pr;
    double pulse = 1.0 + 0.10 * sin(t * PI);     /* чуть раздается в полёте */

    if (!lsurf_reserve(&g_cookie.surf, g_cookie.pad, g_cookie.pad)) return;
    Bitmap32 b = lsurf_bitmap(&g_cookie.surf);
    blit_pm(b.px, b.w, b.h, &g_cookie.pm, g_cookie.pm.w * 0.5, g_cookie.pm.h * 0.5,
            b.w * 0.5, b.h * 0.5, rot, pulse, pulse, 256);
    lsurf_present(&g_cookie.surf, g_cookie.hwnd,
                  (int)(x - g_cookie.pad / 2), (int)(y - g_cookie.pad / 2), 255);
}

/* ------------------------------------------------------------------ */
/*  Выбор печеньки (Material 3): сетка плиток с картинками              */
/* ------------------------------------------------------------------ */

static Bitmap32 g_ckThumb[NCOOKIES];
static int      g_ckThumbDone = 0;

/* миниатюры для плиток (не премультиплицированные: рисуются через px_over) */
static void cookies_thumbs(void)
{
    if (g_ckThumbDone) return;
    g_ckThumbDone = 1;
    for (int i = 0; i < NCOOKIES; i++) {
        Bitmap32 big = {0, 0, NULL};
        if (!image_load_resource(kCookies[i].res, &big)) make_blob(&big, 72);
        if (big.px && big.h && big.w) {
            double k = fmin((double)S(64) / big.w, (double)S(42) / big.h);
            if (k > 1.0) k = 1.0;
            int tw = clampi((int)(big.w * k + 0.5), 4, S(64));
            int th = clampi((int)(big.h * k + 0.5), 4, S(42));
            resize_area(&big, tw, th, &g_ckThumb[i]);
        } else {
            resize_area(&big, 10, 10, &g_ckThumb[i]);
        }
        bmp_free(&big);
    }
}

static struct {
    HWND hwnd;
    LayerSurf surf;
    PetInst *pet;               /* кого кормим */
    int X, Y, W, H, SH;
    double openT, closeT, lastT;
    int pending;                /* выбранная печенька после закрытия, -1 — просто закрыть */
    int hover, pressOn;
    double hov[NCOOKIES];
    int timerOn, idle, reg;
    HFONT font;
    RECT tile[NCOOKIES];
} ckpk;

static void ckpk_kick(void)
{
    if (!ckpk.hwnd) return;
    ckpk.idle = 0;
    if (!ckpk.timerOn) {
        ckpk.lastT = now_sec();
        SetTimer(ckpk.hwnd, TIMER_MENU, 15, NULL);
        ckpk.timerOn = 1;
    }
}

static void ckpk_close(int type)
{
    if (!ckpk.hwnd || ckpk.closeT >= 0) return;
    ckpk.pending = type;
    ckpk.closeT = now_sec();
    ckpk_kick();
}

static void ckpk_render(void)
{
    if (!lsurf_reserve(&ckpk.surf, ckpk.W, ckpk.H)) return;
    Bitmap32 b = lsurf_bitmap(&ckpk.surf);
    Scheme *m = &g_m3;
    Shape s;
    shape_rrect(&s, ckpk.SH, ckpk.SH, ckpk.W - ckpk.SH, ckpk.H - ckpk.SH, S(20));
    elevation(&b, &s, 2, 1.2);
    /* светлая пастель, как у облачка: меню читается на любых обоях */
    fill_shape(&b, &s, C3(m->bubble), 1.0);

    for (int i = 0; i < NCOOKIES; i++) {
        RECT *r = &ckpk.tile[i];
        double rr = S(14);
        double a = 0.09 * ckpk.hov[i] + (ckpk.pressOn == i && ckpk.hover == i ? 0.06 : 0);
        if (a > 0.003) fill_rr(&b, r->left, r->top, r->right, r->bottom, rr, C3(m->onBubble), a);
        Bitmap32 *t = &g_ckThumb[i];
        if (t->px) {
            int tx = r->left + ((r->right - r->left) - t->w) / 2;
            int ty = r->top + S(5) + (S(42) - t->h) / 2;
            for (int yy = 0; yy < t->h; yy++)
                for (int xx = 0; xx < t->w; xx++) {
                    uint32_t p = t->px[(size_t)yy * t->w + xx];
                    double al = (p >> 24) / 255.0;
                    if (al > 0.002) px_over(&b, tx + xx, ty + yy, (p >> 16) & 255, (p >> 8) & 255, p & 255, al);
                }
        }
        draw_text(&b, ckpk.font, T(S_CK_NAME_0 + i), r->left, r->bottom - S(25),
                  r->right - r->left, S(20), C3(m->onBubble), 1.0,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

static void ckpk_present(void)
{
    double t = now_sec();
    double a = clampd((t - ckpk.openT) / 0.1, 0.0, 1.0);
    if (ckpk.closeT >= 0) a *= 1.0 - clampd((t - ckpk.closeT) / 0.12, 0.0, 1.0);
    lsurf_upload(&ckpk.surf, ckpk.hwnd, ckpk.X, ckpk.Y, (int)(a * 255));
}

static void ckpk_frame(void)
{
    double t = now_sec();
    double dt = clampd(t - ckpk.lastT, 0.0, 0.05);
    ckpk.lastT = t;
    if (ckpk.closeT >= 0 && t - ckpk.closeT > 0.13) {
        HWND h = ckpk.hwnd;
        int type = ckpk.pending;       /* -1 — просто закрыть */
        ckpk.hwnd = NULL;
        DestroyWindow(h);              /* WM_DESTROY сам почистит */
        if (type >= 0 && pet_valid(ckpk.pet))
            PostMessageW(g_host, WM_APP_CMD, (WPARAM)(IDM_FEED1 + type), (LPARAM)ckpk.pet);
        return;
    }
    int changed = (t - ckpk.openT < 0.32) || ckpk.closeT >= 0;
    for (int i = 0; i < NCOOKIES; i++)
        changed |= approach(&ckpk.hov[i], i == ckpk.hover ? 1.0 : 0.0, 18.0, dt);
    if (changed) {
        ckpk_render();
        ckpk_present();
        ckpk.idle = 0;
    } else if (++ckpk.idle > 10) {
        KillTimer(ckpk.hwnd, TIMER_MENU);
        ckpk.timerOn = 0;
    }
}

static int ckpk_hit(int mx, int my)
{
    for (int i = 0; i < NCOOKIES; i++)
        if (mx >= ckpk.tile[i].left && mx < ckpk.tile[i].right &&
            my >= ckpk.tile[i].top && my < ckpk.tile[i].bottom) return i;
    return -1;
}

static LRESULT ckpk_proc_inner(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_MENU) ckpk_frame();
        return 0;
    case WM_MOUSEMOVE: {
        int h = ckpk_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (h != ckpk.hover) { ckpk.hover = h; ckpk_kick(); }
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        ckpk.hover = -1;
        ckpk_kick();
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        ckpk.pressOn = ckpk_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        ckpk_kick();
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int h = ckpk_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (h >= 0) ckpk_close(h);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { ckpk_close(-1); return 0; }
        if (wp == VK_UP || wp == VK_DOWN || wp == VK_LEFT || wp == VK_RIGHT) {
            int cur = ckpk.hover;
            if (cur < 0) cur = wp == VK_UP ? 4 : 0;
            else if (wp == VK_UP)   cur = cur < 2 ? cur : cur - 2;
            else if (wp == VK_DOWN) cur = cur > 3 ? cur : cur + 2;
            else if (wp == VK_LEFT) cur = cur & 1 ? cur - 1 : cur + 1;
            else cur = cur & 1 ? cur + 1 : cur - 1;
            ckpk.hover = clampi(cur, 0, NCOOKIES - 1);
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && ckpk.hover >= 0) {
            ckpk_close(ckpk.hover);
        }
        ckpk_kick();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) ckpk_close(-1);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_MENU);
        ckpk.timerOn = 0;
        ckpk.hwnd = NULL;
        lsurf_free(&ckpk.surf);
        if (ckpk.font) { DeleteObject(ckpk.font); ckpk.font = NULL; }
        ckpk.pressOn = -1;
        ckpk.hover = -1;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ckpk_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    PetInst *sv = P;
    if (pet_valid(ckpk.pet)) P = ckpk.pet;
    LRESULT r = ckpk_proc_inner(hwnd, msg, wp, lp);
    P_restore(sv);
    return r;
}

/* окно выбора печеньки для питомца P. 0 — не открылось */
static int ckpk_open(void)
{
    if (ckpk.hwnd) { ckpk_close(-1); return 1; }
    if (!pet_valid(P)) return 0;
    cookies_thumbs();

    if (!ckpk.reg) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.lpfnWndProc = ckpk_proc;
        wc.hInstance = g_inst;
        wc.lpszClassName = L"MiniPetsCookiePick";
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        if (!RegisterClassW(&wc)) return 0;
        ckpk.reg = 1;
    }
    ckpk.pet = P;
    if (!ckpk.font) ckpk.font = mkfont(S(11), FW_SEMIBOLD, g_faceText);

    int SH = S(16), pad = S(10), tw = S(94), th = S(74), gap = S(6);
    ckpk.SH = SH;
    ckpk.W = SH * 2 + pad * 2 + tw * 2 + gap;
    ckpk.H = SH * 2 + pad * 2 + th * 3 + gap * 2;
    for (int i = 0; i < NCOOKIES; i++) {
        RECT *r = &ckpk.tile[i];
        r->left = SH + pad + (i % 2) * (tw + gap);
        r->top = SH + pad + (i / 2) * (th + gap);
        r->right = r->left + tw;
        r->bottom = r->top + th;
    }

    mons_refresh(1);
    POINT c;
    GetCursorPos(&c);
    int m = mon_at(c.x, c.y);
    RECT wa = g_mons[m].work;
    int up = c.y + ckpk.H > wa.bottom;
    ckpk.X = c.x - SH;
    ckpk.Y = up ? c.y - ckpk.H + SH : c.y - SH;
    if (ckpk.X + ckpk.W > wa.right) ckpk.X = wa.right - ckpk.W + S(4);
    if (ckpk.X < wa.left - SH) ckpk.X = wa.left - SH + S(4);
    if (ckpk.Y + SH < wa.top) ckpk.Y = wa.top - SH + S(4);

    ckpk.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                                L"MiniPetsCookiePick", L"MiniPets", WS_POPUP,
                                ckpk.X, ckpk.Y, ckpk.W, ckpk.H, NULL, NULL, g_inst, NULL);
    if (!ckpk.hwnd) return 0;
    ckpk.hover = -1;
    ckpk.pressOn = -1;
    ckpk.pending = -1;
    ckpk.closeT = -1;
    ckpk.openT = now_sec();
    ckpk.lastT = ckpk.openT;
    ckpk.timerOn = 0;
    ckpk_render();
    ckpk_present();
    ShowWindow(ckpk.hwnd, SW_SHOW);
    SetForegroundWindow(ckpk.hwnd);
    ckpk_kick();
    return 1;
}

static void ckpk_cancel(void)
{
    if (ckpk.hwnd) DestroyWindow(ckpk.hwnd);
}

/* ------------------------------------------------------------------ */
/*  Отрисовка питомца (быстрый путь + пропуск одинаковых кадров)       */
/* ------------------------------------------------------------------ */

static void pet_refresh(void)
{
    ensure_scaled();
    if (!g_spritePM.px || !g_hwnd) return;

    double sxs = g_pet.face;
    if (fabs(sxs) < 0.06) sxs = sxs < 0 ? -0.06 : 0.06;
    double sq = clampd(g_pet.sq, 0.55, 1.45);
    double sx = sxs * (1.0 + (1.0 - sq) * 0.55);
    double ang = g_pet.ang;

    int showBubble = g_bubbleOn && g_bubbleText[0];
    int showHearts = P->patting || (P->eatUntil > g_now) ||
                     (g_now >= P->heartsAt && g_now - P->heartsAt < 1.9);
    double pBody = 0, pText = 0;
    int tailOff = 0;
    if (showBubble) {
        if (P->bFontVer != g_fontVer) bubble_prepare();
        bubble_progress(&pBody, &pText);
        /* облачко сдвигается, чтобы не вылезать за монитор; хвостик смотрит на голову */
        double fp = g_bFontPx;
        double bw = g_bTextW + fp * 2.0;
        double rad = fmin((g_bTextH + fp * 1.24) * 0.5, fp * 1.25);
        int m = mon_at(g_pet.x, g_pet.y);
        double cx = clampd(g_pet.x, g_mons[m].mon.left + bw / 2 + 6, g_mons[m].mon.right - bw / 2 - 6);
        double lim = fmax(0.0, bw / 2 - rad - fp * 0.6);
        tailOff = (int)floor(clampd(g_pet.x - cx, -lim, lim) + 0.5);
        if (g_bubDirty || g_bubScheme != g_schemeVer || tailOff != g_bubTailOff) bubble_build(tailOff);
    }

    /* размер окна постоянный, пока не меняется облачко/размер — не пересоздаём DIB */
    double diag = hypot(g_spritePM.w, g_spritePM.h) * 1.32 + 6;
    int SWd = (int)ceil(diag);
    int bw = showBubble ? g_bubPM.w : 0;
    int halfB = showBubble ? (int)ceil(fmax(g_bubPivX, bw - g_bubPivX)) : 0;
    int W = imax(SWd, halfB * 2 + 4);
    int gap = S(4);
    int H = SWd + (showBubble ? (int)ceil(g_bubPivY) + gap : 0);
    int cx0 = W / 2, cy0 = H - SWd / 2;

    int surfChanged = (g_petSurf.w != W || g_petSurf.h != H);
    int bubAnim = showBubble && (g_now - g_bubbleShownAt < 2.2 || g_bubbleHideAt >= 0);
    int heartsAnim = showHearts || (showHearts != P->lastFx);   /* кадр с сердечками — перерисовать */
    int same = !surfChanged && !g_forceDraw && !bubAnim && !heartsAnim && g_lastBub == showBubble &&
               fabs(ang - g_lastAng) < 0.0015 && fabs(sx - g_lastSx) < 0.002 && fabs(sq - g_lastSy) < 0.002;

    int wx = (int)floor(g_pet.x + 0.5) - cx0;
    int wy = (int)floor(g_pet.y + 0.5) - cy0;

    if (same) {
        /* картинка та же — только двигаем окно */
        if (wx != g_winX || wy != g_winY) {
            SetWindowPos(g_hwnd, NULL, wx, wy, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOREDRAW);
            g_winX = wx;
            g_winY = wy;
        }
        return;
    }

    if (!lsurf_reserve(&g_petSurf, W, H)) return;
    uint32_t *dst = g_petSurf.bits;

    if (showBubble && pBody > 0.005) {
        double ex, ey;
        pet_extents(&ex, &ey);
        double tipX = cx0, tipY = cy0 - ey - gap;
        uint32_t al = (uint32_t)(clampd(pBody * 3.0, 0.0, 1.0) * 256.0);
        double s = 0.55 + 0.45 * pBody;
        if (fabs(s - 1.0) < 0.002) s = 1.0;
        blit_pm(dst, W, H, &g_bubPM, g_bubPivX, g_bubPivY, tipX, tipY, 0.0, s, s, al);
        if (pText > 0.0) {
            int tx = (int)floor(tipX - g_bubPivX + g_bubTextX + 0.5);
            int ty = (int)floor(tipY - g_bubPivY + g_bubTextY + 0.5);
            bubble_draw_text(dst, W, H, tx, ty, pText);
        }
    }

    blit_pm(dst, W, H, &g_spritePM, g_spritePM.w * 0.5, g_spritePM.h * 0.5, cx0, cy0,
            ang, sx, sq, 256);

    if (showHearts) {
        double hex, hey;
        pet_extents(&hex, &hey);
        Bitmap32 fb = { W, H, dst };
        draw_hearts(&fb, cx0, cy0, hey);
    }
    P->lastFx = showHearts;

    lsurf_present(&g_petSurf, g_hwnd, wx, wy, g_cfg.opacity * 255 / 100);
    g_winX = wx;
    g_winY = wy;
    g_petCX = cx0;
    g_petCY = cy0;
    g_lastAng = ang;
    g_lastSx = sx;
    g_lastSy = sq;
    g_lastBub = showBubble;
    g_forceDraw = 0;
}

/* ------------------------------------------------------------------ */
/*  Загрузка картинки в питомца                                        */
/* ------------------------------------------------------------------ */

static void image_check_alpha(void)
{
    g_srcHasAlpha = 0;
    size_t n = (size_t)g_src.w * g_src.h;
    for (size_t i = 0; i < n; i++)
        if ((g_src.px[i] >> 24) < 250) { g_srcHasAlpha = 1; break; }
}

static void image_apply_current(int *okOut)
{
    Bitmap32 img = {0, 0, NULL};
    wchar_t full[MAX_PATH];
    int ok = 0;
    if (g_cfg.image[0]) {
        join_path(full, MAX_PATH, g_exeDir, g_cfg.image);
        ok = image_load_file(full, &img);
    }
    if (ok) {
        bmp_free(&g_src);
        g_src = img;
        g_srcIsBlob = 0;
        image_check_alpha();
    } else {
        /* своего фото нет — котозаяц, вшитый в exe; если и его нет — нарисованный колобок */
        bmp_free(&g_src);
        if (image_load_resource(L"BUNNY", &img)) g_src = img;
        else make_blob(&g_src, 256);
        g_srcIsBlob = 1;
        g_srcHasAlpha = 1;
    }
    g_scaledH = -1;
    g_scaledFrame = -1;
    g_imageVer++;
    g_forceDraw = 1;
    seed_from_image();
    theme_refresh();
    if (okOut) *okOut = ok;
}

static void ui_kick(void);

static void image_load_dialog(void)
{
    wchar_t file[MAX_PATH];
    file[0] = 0;
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_settings ? g_settings : g_hwnd;
    ofn.lpstrFilter = T(S_OFN_FILTER);
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    ofn.lpstrTitle = T(S_OFN_TITLE);
    if (!GetOpenFileNameW(&ofn)) return;

    wcsncpy(g_cfg.image, file, MAX_PATH - 1);
    g_cfg.image[MAX_PATH - 1] = 0;
    int ok = 0;
    image_apply_current(&ok);
    config_save();
    if (ok) phrase_show(T(S_PH_PHOTO_OK));
    g_nextPhrase = g_cfg.phraseEvery;
    ui_kick();
}

static void image_apply_path(const wchar_t *path)
{
    wchar_t old[MAX_PATH];
    wcscpy(old, g_cfg.image);
    wcsncpy(g_cfg.image, path, MAX_PATH - 1);
    g_cfg.image[MAX_PATH - 1] = 0;
    int ok = 0;
    image_apply_current(&ok);
    if (ok) {
        config_save();
        phrase_show(T(S_PH_HELLO_ME));
        g_nextPhrase = g_cfg.phraseEvery;
    } else {
        wcscpy(g_cfg.image, old);
        phrase_show(T(S_PH_NOT_IMAGE));
    }
    ui_kick();
}

static void open_words(void)
{
    if (GetFileAttributesW(g_wordsPath) == INVALID_FILE_ATTRIBUTES) words_write_defaults();
    ShellExecuteW(NULL, L"open", L"notepad.exe", g_wordsPath, g_exeDir, SW_SHOWNORMAL);
}

static void config_apply(void)
{
    config_clamp();
    if (g_hwnd && g_appliedTopmost != g_cfg.topmost) {
        SetWindowPos(g_hwnd, g_cfg.topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_appliedTopmost = g_cfg.topmost;
    }
    if (g_bubbleOn && g_bFontPx != bubble_fpx()) bubble_prepare();
    g_forceDraw = 1;
}

/* ------------------------------------------------------------------ */
/*  Окно настроек (Material 3)                                         */
/* ------------------------------------------------------------------ */

/* Вкладки: «Питомцы» (все питомцы, добавить/убрать), «Питомец» (выбранный),
   «Приложение» (шрифт, язык, разговоры, автозапуск). Смена вкладок —
   анимация M3 shared axis X: старая страница уезжает и гаснет, новая выезжает. */

typedef struct {
    int name, unit;
    size_t off;
    int lo, hi;
} SliderSpec;

#define CF(f) offsetof(Config, f)

static const SliderSpec kSliders[] = {
    { S_SL_SIZE,    S_UNIT_PX,    CF(size),        24, 512 },
    { S_SL_SPEED,   S_UNIT_PXS,   CF(speed),        0, 500 },
    { S_SL_JUMP,    S_UNIT_PX,    CF(jump),        20, 600 },
    { S_SL_GRAVITY, S_UNIT_PXS2,  CF(gravity),    200, 4000 },
    { S_SL_BOUNCE,  -1,           CF(bounce),       0, 90 },
    { S_SL_EVERY,   S_UNIT_SEC,   CF(phraseEvery),  2, 120 },
    { S_SL_FOR,     S_UNIT_SEC,   CF(phraseFor),    1, 20 },
    { S_SL_OPACITY, -1,           CF(opacity),     20, 100 },
    { S_SL_BUBBLE,  -1,           CF(bubble),      50, 250 },
};

static int *slider_val(int i) { return (int *)((char *)&g_cfg + kSliders[i].off); }

typedef struct {
    int text, hint;                /* hint < 0 — без подсказки */
    int kind;                      /* 0 — поле питомца, 1 — автозапуск, 2 — разговоры */
    size_t off;
} CheckSpec;

static const CheckSpec kChecks[] = {
    { S_CK_FRAME,     S_CK_FRAME_H,    0, CF(frame) },
    { S_CK_TURN,      S_CK_TURN_H,     0, CF(turn) },
    { S_CK_TOPMOST,   -1,              0, CF(topmost) },
    { S_CK_AUTOSTART, -1,              1, 0 },
    { S_CK_DYNCOLOR,  S_CK_DYNCOLOR_H, 0, CF(dyncolor) },
    { S_CK_TALK,      S_CK_TALK_H,     2, 0 },
    { S_CK_FSHIDE,    S_CK_FSHIDE_H,   3, 0 },
    { S_CK_HATS,      S_CK_HATS_H,     4, 0 },
    { S_CK_SLEEP,     S_CK_SLEEP_H,    5, 0 },
};

static int *check_val(int i)
{
    if (kChecks[i].kind == 1) return &g_autostart;
    if (kChecks[i].kind == 2) return &g_talkOn;
    if (kChecks[i].kind == 3) return &g_fsHide;
    if (kChecks[i].kind == 4) return &g_hats;
    if (kChecks[i].kind == 5) return &g_sleepOn;
    return (int *)((char *)&g_cfg + kChecks[i].off);
}

static void talk_stop(void);
static PetInst *pet_add_new(void);
static void pet_remove(PetInst *p);
static PetInst *g_uiPet;          /* чей питомец сейчас настраивается */

enum { W_SLIDER, W_TOGGLE, W_BUTTON, W_CLOSE, W_ARROW, W_TAB, W_TEXT, W_PETTILE, W_ADDPET };
enum { BTN_PHOTO, BTN_WORDS, BTN_RESET, BTN_DONE, BTN_DIALOGS, BTN_REMOVE, BTN_SETUP, BTN_N };
enum { BST_FILLED, BST_TONAL, BST_OUTLINED, BST_TEXT };
enum { CH_FONT, CH_PERSONA, CH_LANG, CH_N };
enum { TAB_PETS, TAB_PET, TAB_APP, TAB_N };

typedef struct {
    int type, idx, style;
    RECT r;
    RECT hit;
    double hover, press, knob;
    double rpX, rpY, rpT, rpRel;    /* ripple */
} Widget;

typedef struct { RECT r; const wchar_t *title; } Card;

static Widget g_wd[48];
static int    g_wdN = 0;
static Card   g_cards[8];
static int    g_cardN = 0;
static RECT   g_uiPanel, g_uiThumbR, g_uiTabsR, g_uiContentR, g_uiHintR, g_uiAboutR;
static int    g_uiSH = 0;
static int    g_uiW, g_uiH;
static int    g_uiWinX, g_uiWinY;
static LayerSurf g_uiSurf;
static Bitmap32  g_uiBase;
static Bitmap32  g_uiPrev;                     /* кадр до смены вкладки */
static int    g_uiBaseDirty = 1;
static int    g_uiBaseVer = -1, g_uiBaseScheme = -1;
static int    g_uiDrag = -1;
static int    g_uiPressW = -1;
static int    g_uiDragWin = 0;
static POINT  g_uiWinDragPt;
static int    g_uiMX = -1000, g_uiMY = -1000;
static double g_uiOpenT = 0, g_uiCloseT = -1, g_uiLastT = 0;
static int    g_uiNeedFrame = 1;
static int    g_uiTimerOn = 0, g_uiIdle = 0;
static int    g_uiTab = TAB_PET, g_uiTabDir = 1;
static double g_uiTabT = -10.0;
static double g_uiIndX = -1, g_uiIndW = 0;     /* индикатор активной вкладки */
static RECT   g_uiChoiceRow[CH_N];
static int    g_uiChoicePrev[CH_N], g_uiChoiceNext[CH_N];
static int    g_uiEdit = 0, g_uiCaretOn = 1;   /* редактирование имени */
static wchar_t g_uiEditBuf[32];
static HFONT  g_fTitle, g_fSub, g_fLabel, g_fValue, g_fCap, g_fBtn, g_fIcon, g_fHint, g_fIconS, g_fIconL;

static void settings_close(void);
static void ui_layout(void);

static void ui_kick(void)
{
    if (!g_settings) return;
    g_uiNeedFrame = 1;
    g_uiIdle = 0;
    if (!g_uiTimerOn) {
        g_uiLastT = now_sec();
        SetTimer(g_settings, TIMER_UI, 15, NULL);
        g_uiTimerOn = 1;
    }
}

static Widget *ui_add(int type, int idx, int l, int t, int r, int b)
{
    Widget *w = &g_wd[g_wdN++];
    memset(w, 0, sizeof(*w));
    w->type = type;
    w->idx = idx;
    w->r.left = l; w->r.top = t; w->r.right = r; w->r.bottom = b;
    w->hit = w->r;
    w->rpT = -1;
    if (type == W_TOGGLE) w->knob = *check_val(idx) ? 1.0 : 0.0;
    return w;
}

static void ui_card(int x, int y, int w, int h, const wchar_t *title)
{
    Card *c = &g_cards[g_cardN++];
    c->r.left = x; c->r.top = y; c->r.right = x + w; c->r.bottom = y + h;
    c->title = title;
}

#define ROW_SLIDER 66
#define ROW_TOGGLE_H 60
#define ROW_TOGGLE 50
#define ROW_CHOICE 56

static int ui_slider_row(int x, int y, int w, int si)
{
    int rowH = S(ROW_SLIDER);
    Widget *wd = ui_add(W_SLIDER, si, x + S(20), y + S(30), x + w - S(20), y + S(30) + S(28));
    wd->hit.left = x + S(8);
    wd->hit.right = x + w - S(8);
    wd->hit.top = y + S(2);
    wd->hit.bottom = y + rowH;
    return y + rowH;
}

static int ui_toggle_row(int x, int y, int w, int ci)
{
    int rowH = kChecks[ci].hint >= 0 ? S(ROW_TOGGLE_H) : S(ROW_TOGGLE);
    int tw = S(52), th = S(32);
    int ty = y + (rowH - th) / 2;
    Widget *wd = ui_add(W_TOGGLE, ci, x + w - S(20) - tw, ty, x + w - S(20), ty + th);
    wd->hit.left = x + S(4);
    wd->hit.right = x + w - S(4);
    wd->hit.top = y + S(2);
    wd->hit.bottom = y + rowH - S(2);
    return y + rowH;
}

/* строка «Подпись   ‹ значение ›» */
static int ui_choice_row(int x, int y, int w, int ch)
{
    int rowH = S(ROW_CHOICE);
    int bs = S(36), nameW = S(160);
    int R = x + w - S(20);
    int cy = y + rowH / 2;
    ui_add(W_ARROW, ch * 2 + 1, R - bs, cy - bs / 2, R, cy + bs / 2);
    g_uiChoiceNext[ch] = g_wdN - 1;
    ui_add(W_ARROW, ch * 2, R - bs - nameW - bs, cy - bs / 2, R - bs - nameW, cy + bs / 2);
    g_uiChoicePrev[ch] = g_wdN - 1;
    g_uiChoiceRow[ch].left = x;
    g_uiChoiceRow[ch].top = y;
    g_uiChoiceRow[ch].right = x + w;
    g_uiChoiceRow[ch].bottom = y + rowH;
    return y + rowH;
}

/* раскладка одной вкладки; возвращает нижнюю границу содержимого */
static int ui_layout_tab(int tab, int lx, int rx, int colW, int top)
{
    int hdr = S(44), bpad = S(10), gap = S(12);
    int fullW = rx + colW - lx;

    if (tab == TAB_PETS) {
        int cols = 4, tg = S(12);
        int tw = (fullW - tg * (cols - 1)) / cols, th = S(188);
        int n = g_petN + (g_petN < MAX_PETS ? 1 : 0);
        for (int i = 0; i < n; i++) {
            int cx = lx + (i % cols) * (tw + tg), cy = top + (i / cols) * (th + tg);
            if (i < g_petN) ui_add(W_PETTILE, i, cx, cy, cx + tw, cy + th);
            else ui_add(W_ADDPET, 0, cx, cy, cx + tw, cy + th);
        }
        int y = top + 2 * th + tg + S(16);         /* всегда место под два ряда */
        int bh = S(40), R = lx + fullW;
        Widget *b = ui_add(W_BUTTON, BTN_SETUP, R - S(170), y, R, y + bh);
        b->style = BST_TONAL;
        int hintR = R - S(170) - S(16);
        if (g_petN > 1) {
            Widget *r = ui_add(W_BUTTON, BTN_REMOVE, R - S(170) - S(8) - S(150), y, R - S(170) - S(8), y + bh);
            r->style = BST_OUTLINED;
            hintR = r->r.left - S(16);
        }
        g_uiHintR.left = lx + S(4);
        g_uiHintR.top = y - S(4);
        g_uiHintR.right = hintR;
        g_uiHintR.bottom = y + bh + S(4);
        return y + bh;
    }

    if (tab == TAB_PET) {
        int y = top;
        int ts = S(104);
        int hA = hdr + ts + S(12) + S(40) + S(16);
        ui_card(lx, y, colW, hA, T(S_CARD_PET));
        {
            g_uiThumbR.left = lx + S(20);
            g_uiThumbR.top = y + hdr;
            g_uiThumbR.right = lx + S(20) + ts;
            g_uiThumbR.bottom = y + hdr + ts;
            int fx = g_uiThumbR.right + S(16), fr = lx + colW - S(20);
            ui_add(W_TEXT, 0, fx, y + hdr, fr, y + hdr + S(56));
            int py = y + hdr + S(66), bs = S(36);
            ui_add(W_ARROW, CH_PERSONA * 2, fx, py, fx + bs, py + bs);
            g_uiChoicePrev[CH_PERSONA] = g_wdN - 1;
            ui_add(W_ARROW, CH_PERSONA * 2 + 1, fr - bs, py, fr, py + bs);
            g_uiChoiceNext[CH_PERSONA] = g_wdN - 1;
            g_uiChoiceRow[CH_PERSONA].left = fx;
            g_uiChoiceRow[CH_PERSONA].top = py;
            g_uiChoiceRow[CH_PERSONA].right = fr;
            g_uiChoiceRow[CH_PERSONA].bottom = py + bs;
            int by = y + hdr + ts + S(12);
            Widget *b = ui_add(W_BUTTON, BTN_PHOTO, lx + S(20), by, lx + colW - S(20), by + S(40));
            b->style = BST_TONAL;
        }
        y += hA + gap;
        int hB = hdr + S(ROW_SLIDER) * 2 + S(ROW_TOGGLE_H) * 2 + S(ROW_TOGGLE) + bpad;
        ui_card(lx, y, colW, hB, T(S_CARD_LOOK));
        {
            int ry = y + hdr;
            ry = ui_slider_row(lx, ry, colW, 0);
            ry = ui_slider_row(lx, ry, colW, 7);
            ry = ui_toggle_row(lx, ry, colW, 0);
            ry = ui_toggle_row(lx, ry, colW, 4);
            ui_toggle_row(lx, ry, colW, 2);
        }
        int leftB = y + hB;

        y = top;
        int hD = hdr + S(ROW_SLIDER) * 4 + S(ROW_TOGGLE_H) + bpad;
        ui_card(rx, y, colW, hD, T(S_CARD_MOVE));
        {
            int ry = y + hdr;
            ry = ui_slider_row(rx, ry, colW, 1);
            ry = ui_slider_row(rx, ry, colW, 2);
            ry = ui_slider_row(rx, ry, colW, 3);
            ry = ui_slider_row(rx, ry, colW, 4);
            ui_toggle_row(rx, ry, colW, 1);
        }
        y += hD + gap;
        int hE = hdr + S(ROW_SLIDER) * 3 + bpad;
        ui_card(rx, y, colW, hE, T(S_CARD_PHRASES));
        {
            int ry = y + hdr;
            ry = ui_slider_row(rx, ry, colW, 5);
            ry = ui_slider_row(rx, ry, colW, 6);
            ui_slider_row(rx, ry, colW, 8);
        }
        return imax(leftB, y + hE);
    }

    /* TAB_APP */
    int y = top;
    int hS = hdr + S(ROW_CHOICE) * 2 + bpad;
    ui_card(lx, y, colW, hS, T(S_CARD_STYLE));
    {
        int ry = y + hdr;
        ry = ui_choice_row(lx, ry, colW, CH_FONT);
        ui_choice_row(lx, ry, colW, CH_LANG);
    }
    y += hS + gap;
    int hY = hdr + S(ROW_TOGGLE) + S(ROW_TOGGLE_H) * 3 + bpad;
    ui_card(lx, y, colW, hY, T(S_CARD_SYSTEM));
    {
        int ry = ui_toggle_row(lx, y + hdr, colW, 3);
        ry = ui_toggle_row(lx, ry, colW, 6);
        ry = ui_toggle_row(lx, ry, colW, 7);
        ui_toggle_row(lx, ry, colW, 8);
    }
    int leftB = y + hY;

    y = top;
    int hT = hdr + S(ROW_TOGGLE_H) + S(56) + bpad;
    ui_card(rx, y, colW, hT, T(S_CARD_TALK));
    {
        int ry = y + hdr;
        ry = ui_toggle_row(rx, ry, colW, 5);
        int bw2 = (colW - S(40) - S(8)) / 2;
        Widget *b1 = ui_add(W_BUTTON, BTN_WORDS, rx + S(20), ry + S(6), rx + S(20) + bw2, ry + S(46));
        b1->style = BST_OUTLINED;
        Widget *b2 = ui_add(W_BUTTON, BTN_DIALOGS, rx + S(28) + bw2, ry + S(6), rx + colW - S(20), ry + S(46));
        b2->style = BST_OUTLINED;
    }
    y += hT + gap;
    int hAb = hdr + S(46) + bpad;
    ui_card(rx, y, colW, hAb, T(S_CARD_ABOUT));
    g_uiAboutR.left = rx + S(20);
    g_uiAboutR.top = y + hdr - S(4);
    g_uiAboutR.right = rx + colW - S(20);
    g_uiAboutR.bottom = y + hdr + S(46);
    return imax(leftB, y + hAb);
}

static void ui_layout(void)
{
    int SH = S(28);
    int PW = S(760), pad = S(24), cgap = S(16);
    int colW = (PW - pad * 2 - cgap) / 2;
    int lx = SH + pad, rx = lx + colW + cgap;
    int tabTop = SH + S(80), tabH = S(48);
    int top = tabTop + tabH + S(16);

    /* высота окна — по самой высокой вкладке, чтобы окно не прыгало */
    int maxB = top;
    for (int t = 0; t < TAB_N; t++) {
        g_wdN = 0;
        g_cardN = 0;
        maxB = imax(maxB, ui_layout_tab(t, lx, rx, colW, top));
    }
    g_wdN = 0;
    g_cardN = 0;
    for (int i = 0; i < CH_N; i++) g_uiChoicePrev[i] = g_uiChoiceNext[i] = -1;

    int tw = PW / TAB_N;
    for (int t = 0; t < TAB_N; t++) ui_add(W_TAB, t, SH + t * tw, tabTop, SH + (t + 1) * tw, tabTop + tabH);
    g_uiTabsR.left = SH;
    g_uiTabsR.top = tabTop;
    g_uiTabsR.right = SH + PW;
    g_uiTabsR.bottom = tabTop + tabH;

    ui_layout_tab(g_uiTab, lx, rx, colW, top);
    g_uiContentR.left = SH + S(4);
    g_uiContentR.top = top - S(8);
    g_uiContentR.right = SH + PW - S(4);
    g_uiContentR.bottom = maxB + S(8);

    int fy = maxB + S(20);
    int bh = S(40);
    int right = SH + PW - pad;
    Widget *done = ui_add(W_BUTTON, BTN_DONE, right - S(140), fy, right, fy + bh);
    done->style = BST_FILLED;
    if (g_uiTab == TAB_PET) {
        Widget *rs = ui_add(W_BUTTON, BTN_RESET, right - S(140) - S(8) - S(170), fy, right - S(140) - S(8), fy + bh);
        rs->style = BST_TEXT;
    }

    int PH = (fy + bh + S(20)) - SH;
    g_uiPanel.left = SH;
    g_uiPanel.top = SH;
    g_uiPanel.right = SH + PW;
    g_uiPanel.bottom = SH + PH;
    g_uiSH = SH;

    int cr = S(20);
    int ccx = SH + PW - S(16) - cr, ccy = SH + S(16) + cr;
    ui_add(W_CLOSE, 0, ccx - cr, ccy - cr, ccx + cr, ccy + cr);

    g_uiW = PW + SH * 2;
    g_uiH = PH + SH * 2;
}

/* M3 Cookie 9 — та же форма, что у иконки программы */
static double cookie_cov(double x, double y, double cx, double cy, double R)
{
    double dx = x - cx, dy = y - cy;
    double d = sqrt(dx * dx + dy * dy);
    double th = atan2(dy, dx) + PI / 2;
    double r = R * (1.0 - 0.075) + R * 0.075 * cos(9.0 * th);
    return clampd(r - d + 0.5, 0.0, 1.0);
}

/* миниатюра питомца в форме печеньки */
static void draw_cookie_thumb(Bitmap32 *b, PetInst *pp, double cx, double cy, double R, Col bg)
{
    int x0 = (int)floor(cx - R - 1), x1 = (int)ceil(cx + R + 1);
    int y0 = (int)floor(cy - R - 1), y1 = (int)ceil(cy + R + 1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            double c = cookie_cov(x + 0.5, y + 0.5, cx, cy, R);
            if (c > 0.002) px_over(b, x, y, C3(bg), c);
        }
    if (!pp->src.px) return;
    double ar = (double)pp->src.w / pp->src.h;
    int iw, ih;
    double ox, oy;
    if (pp->srcHasAlpha || pp->srcIsBlob) {        /* вырезанная картинка — целиком внутри */
        double box = R * 2 * 0.80;
        iw = ar >= 1 ? (int)box : (int)(box * ar);
        ih = ar >= 1 ? (int)(box / ar) : (int)box;
        ox = cx - iw / 2.0;
        oy = cy - ih / 2.0 + R * 0.06;
    } else {                                       /* обычное фото — заполняет форму */
        double box = R * 2;
        iw = ar >= 1 ? (int)(box * ar) : (int)box;
        ih = ar >= 1 ? (int)box : (int)(box / ar);
        ox = cx - iw / 2.0;
        oy = cy - ih / 2.0;
    }
    iw = imax(iw, 2);
    ih = imax(ih, 2);
    Bitmap32 th = {0, 0, NULL};
    resize_area(&pp->src, iw, ih, &th);
    if (!th.px) return;
    int ix = (int)floor(ox), iy = (int)floor(oy);
    for (int y = 0; y < th.h; y++)
        for (int x = 0; x < th.w; x++) {
            uint32_t c = th.px[(size_t)y * th.w + x];
            double a = (c >> 24) / 255.0;
            if (a < 0.002) continue;
            double mc = cookie_cov(ix + x + 0.5, iy + y + 0.5, cx, cy, R);
            if (a * mc > 0.002) px_over(b, ix + x, iy + y, (c >> 16) & 255, (c >> 8) & 255, c & 255, a * mc);
        }
    bmp_free(&th);
}

static void ui_build_base(void)
{
    bmp_alloc(&g_uiBase, g_uiW, g_uiH);
    if (!g_uiBase.px) return;
    Bitmap32 *b = &g_uiBase;
    Scheme *m = &g_m3;

    Shape panel;
    shape_rrect(&panel, g_uiPanel.left, g_uiPanel.top, g_uiPanel.right, g_uiPanel.bottom, S(28));
    elevation(b, &panel, 3, 1.4);
    fill_shape(b, &panel, C3(m->surface), 1.0);

    /* шапка: аватар-печенька, название, подзаголовок */
    int px = g_uiPanel.left + S(24), py = g_uiPanel.top + S(18);
    int av = S(48);
    draw_cookie_thumb(b, P, px + av / 2.0, py + av / 2.0, av / 2.0, m->primaryC);
    draw_text(b, g_fTitle, L"MiniPets", px + av + S(14), py, S(400), S(30),
              C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    wchar_t sub[128];
    if (g_petN > 1) swprintf(sub, 128, T(S_SUB_MANY), pet_name(P), P->index + 1, g_petN);
    else swprintf(sub, 128, L"%ls · %ls", pet_name(P), T(S_SUB_ONE));
    draw_text(b, g_fSub, sub, px + av + S(14), py + S(28), S(460), S(20),
              C3(m->onSurfaceVar), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* линия под вкладками */
    fill_rr(b, g_uiTabsR.left, g_uiTabsR.bottom - 1, g_uiTabsR.right, g_uiTabsR.bottom, 0, C3(m->outlineVar), 1.0);

    /* карточки */
    for (int i = 0; i < g_cardN; i++) {
        RECT r = g_cards[i].r;
        fill_rr(b, r.left, r.top, r.right, r.bottom, S(24), C3(m->surfC), 1.0);
        draw_text(b, g_fCap, g_cards[i].title, r.left + S(20), r.top + S(16), r.right - r.left - S(40), S(20),
                  C3(m->primary), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    /* подписи */
    for (int i = 0; i < g_wdN; i++) {
        Widget *w = &g_wd[i];
        if (w->type == W_SLIDER) {
            draw_text(b, g_fLabel, T(kSliders[w->idx].name), w->r.left, w->hit.top + S(4),
                      (w->r.right - w->r.left) - S(110), S(22),
                      C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else if (w->type == W_TOGGLE) {
            int lx = w->hit.left + S(16);
            int lw = w->r.left - lx - S(12);
            const CheckSpec *c = &kChecks[w->idx];
            int hh = w->hit.bottom - w->hit.top;
            if (c->hint >= 0) {
                draw_text(b, g_fLabel, T(c->text), lx, w->hit.top + hh / 2 - S(20), lw, S(21),
                          C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                draw_text(b, g_fHint, T(c->hint), lx, w->hit.top + hh / 2 + S(1), lw, S(18),
                          C3(m->onSurfaceVar), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            } else {
                draw_text(b, g_fLabel, T(c->text), lx, w->hit.top, lw, hh,
                          C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        } else if (w->type == W_PETTILE) {
            /* плитка питомца: печенька в его собственных цветах, имя, характер */
            PetInst *pp = g_pets[w->idx];
            int sel = pp == g_uiPet;
            RECT r = w->r;
            fill_rr(b, r.left, r.top, r.right, r.bottom, S(24), C3(sel ? m->secondaryC : m->surfC), 1.0);
            if (sel) stroke_rr(b, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1, S(23), S(2), C3(m->primary), 1.0);
            double R = S(54);
            double cx = (r.left + r.right) / 2.0, cy = r.top + S(16) + R;
            draw_cookie_thumb(b, pp, cx, cy, R, pp->m3.primaryC);
            Col fg = sel ? m->onSecondaryC : m->onSurface;
            draw_text(b, g_fValue, pet_name(pp), r.left + S(8), (int)(cy + R + S(10)), r.right - r.left - S(16), S(22),
                      C3(fg), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            draw_text(b, g_fHint, T(S_PERSONA_0 + clampi(pp->cfg.persona, 0, NPERSONA - 1)),
                      r.left + S(8), (int)(cy + R + S(32)), r.right - r.left - S(16), S(18),
                      C3(m->onSurfaceVar), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else if (w->type == W_ADDPET) {
            RECT r = w->r;
            stroke_rr(b, r.left + 1, r.top + 1, r.right - 1, r.bottom - 1, S(23), S(1.5), C3(m->outlineVar), 1.0);
            double R = S(40);
            double cx = (r.left + r.right) / 2.0, cy = r.top + S(30) + R;
            for (int y = (int)(cy - R - 1); y < (int)(cy + R + 1); y++)
                for (int x = (int)(cx - R - 1); x < (int)(cx + R + 1); x++) {
                    double c = cookie_cov(x + 0.5, y + 0.5, cx, cy, R);
                    if (c > 0.002) px_over(b, x, y, C3(m->primaryC), c);
                }
            wchar_t is[2] = { 0xE710, 0 };
            draw_text(b, g_fIconL, is, (int)(cx - R), (int)(cy - R), (int)(R * 2), (int)(R * 2),
                      C3(m->onPrimaryC), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            draw_text(b, g_fValue, T(S_ADD_PET), r.left + S(8), (int)(cy + R + S(16)), r.right - r.left - S(16), S(22),
                      C3(m->primary), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }

    /* подписи у строк выбора */
    if (g_uiChoicePrev[CH_FONT] >= 0) {
        RECT r = g_uiChoiceRow[CH_FONT];
        draw_text(b, g_fLabel, T(S_FONT), r.left + S(20), r.top, S(110), r.bottom - r.top,
                  C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    if (g_uiChoicePrev[CH_LANG] >= 0) {
        RECT r = g_uiChoiceRow[CH_LANG];
        draw_text(b, g_fLabel, T(S_LANGUAGE), r.left + S(20), r.top, S(110), r.bottom - r.top,
                  C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    if (g_uiTab == TAB_PET) {
        RECT t = g_uiThumbR;
        draw_cookie_thumb(b, P, (t.left + t.right) / 2.0, (t.top + t.bottom) / 2.0, (t.right - t.left) / 2.0, m->secondaryC);
    }
    if (g_uiTab == TAB_PETS) {
        draw_text(b, g_fHint, g_petN >= MAX_PETS ? T(S_PETS_FULL) : T(S_PETS_HINT),
                  g_uiHintR.left, g_uiHintR.top, g_uiHintR.right - g_uiHintR.left, g_uiHintR.bottom - g_uiHintR.top,
                  C3(m->onSurfaceVar), 1.0, DT_LEFT | DT_VCENTER | DT_WORDBREAK);
    }
    if (g_uiTab == TAB_APP) {
        draw_text(b, g_fHint, T(S_ABOUT), g_uiAboutR.left, g_uiAboutR.top,
                  g_uiAboutR.right - g_uiAboutR.left, g_uiAboutR.bottom - g_uiAboutR.top,
                  C3(m->onSurfaceVar), 1.0, DT_LEFT | DT_WORDBREAK);
    }

    /* подсказка внизу */
    for (int i = 0; i < g_wdN; i++)
        if (g_wd[i].type == W_BUTTON && g_wd[i].idx == BTN_DONE) {
            int x = g_uiPanel.left + S(28);
            int right = g_wd[i].r.left - S(16);
            for (int k = 0; k < g_wdN; k++)
                if (g_wd[k].type == W_BUTTON && g_wd[k].idx == BTN_RESET) right = g_wd[k].r.left - S(16);
            wchar_t is[2] = { 0xE73E, 0 };
            draw_text(b, g_fIconS, is, x, g_wd[i].r.top, S(20), g_wd[i].r.bottom - g_wd[i].r.top,
                      C3(m->onSurfaceVar), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            draw_text(b, g_fHint, T(S_AUTOSAVE), x + S(22), g_wd[i].r.top,
                      right - x - S(22), g_wd[i].r.bottom - g_wd[i].r.top,
                      C3(m->onSurfaceVar), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
}

static void ui_state_layer(Bitmap32 *b, Widget *w, double x0, double y0, double x1, double y1, double rr, Col c)
{
    double a = 0.08 * w->hover + 0.04 * w->press;
    if (a > 0.003) fill_rr(b, x0, y0, x1, y1, rr, C3(c), a);
    if (w->rpT >= 0) {
        double t = now_sec();
        double maxR = hypot(x1 - x0, y1 - y0);
        double rad = maxR * ease_out_cubic((t - w->rpT) / 0.45);
        double ra = 0.14;
        if (w->rpRel >= 0) ra *= 1.0 - clampd((t - w->rpRel) / 0.3, 0.0, 1.0);
        fill_ripple(b, x0, y0, x1, y1, rr, w->rpX, w->rpY, rad, C3(c), ra);
    }
}

static const wchar_t *ui_choice_value(int ch)
{
    switch (ch) {
    case CH_FONT:    return font_display_name(g_fontName);
    case CH_PERSONA: return T(S_PERSONA_0 + persona());
    default:         return kLang[g_lang].title;
    }
}

static uint32_t col_pm(Col c)
{
    return 0xFF000000u | ((uint32_t)clampd(c.r, 0, 255) << 16) | ((uint32_t)clampd(c.g, 0, 255) << 8) |
           (uint32_t)clampd(c.b, 0, 255);
}

/* M3 shared axis X: старая страница уезжает и гаснет, новая выезжает навстречу */
static void ui_tab_transition(Bitmap32 *b)
{
    double p = (now_sec() - g_uiTabT) / 0.34;
    if (p >= 1.0 || p < 0 || !g_uiPrev.px || g_uiPrev.w != b->w || g_uiPrev.h != b->h) return;
    RECT c = g_uiContentR;
    c.left = imax(c.left, 0);
    c.top = imax(c.top, 0);
    c.right = imin(c.right, b->w);
    c.bottom = imin(c.bottom, b->h);
    int W = c.right - c.left;
    if (W <= 0) return;
    double e = ease_emph(p);
    int off = S(40);
    int offOld = (int)lround(-g_uiTabDir * off * e);
    int offNew = (int)lround(g_uiTabDir * off * (1.0 - e));
    uint32_t aOld = (uint32_t)(256 * (1.0 - clampd(p / 0.35, 0, 1)));
    uint32_t aNew = (uint32_t)(256 * clampd((p - 0.25) / 0.75, 0, 1));
    uint32_t bg = col_pm(g_m3.surface);
    uint32_t *row = (uint32_t *)malloc((size_t)W * 4);
    if (!row) return;
    for (int y = c.top; y < c.bottom; y++) {
        uint32_t *cur = b->px + (size_t)y * b->w;
        const uint32_t *old = g_uiPrev.px + (size_t)y * b->w;
        memcpy(row, cur + c.left, (size_t)W * 4);
        for (int x = c.left; x < c.right; x++) {
            int so = x - offOld, sn = x - offNew;
            uint32_t po = (so >= c.left && so < c.right) ? old[so] : bg;
            uint32_t pn = (sn >= c.left && sn < c.right) ? row[sn - c.left] : bg;
            uint32_t o = bg;
            if (aOld) o = pm_lerp(o, po, aOld > 256 ? 256 : aOld);
            if (aNew) o = pm_lerp(o, pn, aNew > 256 ? 256 : aNew);
            cur[x] = o;
        }
    }
    free(row);
}

static void ui_render(void)
{
    if (!g_uiBase.px) return;
    if (!lsurf_reserve(&g_uiSurf, g_uiW, g_uiH)) return;
    memcpy(g_uiSurf.bits, g_uiBase.px, (size_t)g_uiW * g_uiH * 4);
    Bitmap32 b = lsurf_bitmap(&g_uiSurf);
    Scheme *m = &g_m3;

    for (int i = 0; i < g_wdN; i++) {
        Widget *w = &g_wd[i];
        double x0 = w->r.left, y0 = w->r.top, x1 = w->r.right, y1 = w->r.bottom;
        if (w->type == W_SLIDER) {
            /* M3 slider: толстый трек, вертикальная ручка с зазором, точка-ограничитель */
            const SliderSpec *s = &kSliders[w->idx];
            wchar_t vb[48];
            swprintf(vb, 48, L"%d %ls", *slider_val(w->idx), s->unit >= 0 ? T(s->unit) : L"%");
            draw_text(&b, g_fValue, vb, (int)x1 - S(110), w->hit.top + S(4), S(110), S(22),
                      C3(m->onSurfaceVar), 1.0, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

            double cy = (y0 + y1) / 2;
            double th = S(16), tr = th / 2;
            double frac = (*slider_val(w->idx) - s->lo) / (double)(s->hi - s->lo);
            double hw = lerp(S(4), S(2), w->press);
            double hx = x0 + hw / 2 + frac * (x1 - x0 - hw);
            double g = S(6);
            if (hx - g - hw / 2 > x0 + 1)
                fill_rr(&b, x0, cy - th / 2, hx - g - hw / 2, cy + th / 2, fmin(tr, (hx - g - hw / 2 - x0) / 2),
                        C3(m->primary), 1.0);
            if (hx + g + hw / 2 < x1 - 1) {
                fill_rr(&b, hx + g + hw / 2, cy - th / 2, x1, cy + th / 2, fmin(tr, (x1 - hx - g - hw / 2) / 2),
                        C3(m->secondaryC), 1.0);
                if (x1 - (hx + g + hw / 2) > S(14))
                    fill_circle(&b, x1 - S(8), cy, S(2), C3(m->primary), 1.0);
            }
            double hh = S(40);
            if (w->hover > 0.01)
                fill_circle(&b, hx, cy, S(20), C3(m->primary), 0.08 * w->hover);
            fill_rr(&b, hx - hw / 2, cy - hh / 2, hx + hw / 2, cy + hh / 2, hw / 2, C3(m->primary), 1.0);

            if (w->press > 0.02) {
                int vw = imax(S(52), text_width(g_fValue, vb) + S(24));
                double vh = S(36), vy = cy - hh / 2 - S(6) - vh + (1 - w->press) * S(8);
                double vx = clampd(hx - vw / 2.0, g_uiPanel.left + S(8), g_uiPanel.right - S(8) - vw);
                fill_rr(&b, vx, vy, vx + vw, vy + vh, vh / 2, C3(m->invSurface), w->press);
                draw_text(&b, g_fValue, vb, (int)vx, (int)vy, vw, (int)vh, C3(m->invOnSurface), w->press,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        } else if (w->type == W_TOGGLE) {
            /* M3 switch */
            double k = w->knob;
            double hh = y1 - y0;
            Col tc = { lerp(m->surfHighest.r, m->primary.r, k), lerp(m->surfHighest.g, m->primary.g, k),
                       lerp(m->surfHighest.b, m->primary.b, k) };
            fill_rr(&b, x0, y0, x1, y1, hh / 2, C3(tc), 1.0);
            if (k < 0.99) stroke_rr(&b, x0, y0, x1, y1, hh / 2, S(2), C3(m->outline), 1.0 - k);
            double d = lerp(S(16), S(24), k);
            if (w->press > 0.01) d = lerp(d, S(28), w->press);
            double kx = lerp(x0 + hh / 2, x1 - hh / 2, k), ky = (y0 + y1) / 2;
            double sl = 0.08 * w->hover + 0.04 * w->press;
            if (sl > 0.003) fill_circle(&b, kx, ky, S(20), C3(k > 0.5 ? m->primary : m->onSurface), sl);
            Col kc = { lerp(m->outline.r, m->onPrimary.r, k), lerp(m->outline.g, m->onPrimary.g, k),
                       lerp(m->outline.b, m->onPrimary.b, k) };
            fill_circle(&b, kx, ky, d / 2, C3(kc), 1.0);
            if (k > 0.3) {
                wchar_t is[2] = { 0xE73E, 0 };
                draw_text(&b, g_fIconS, is, (int)(kx - S(10)), (int)(ky - S(10)), S(20), S(20),
                          C3(m->onPrimaryC), clampd((k - 0.3) / 0.7, 0, 1), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        } else if (w->type == W_BUTTON) {
            static const int lbl[BTN_N] = { S_BTN_PHOTO, S_BTN_WORDS, S_BTN_RESET, S_BTN_DONE, S_BTN_DIALOGS,
                                            S_BTN_REMOVE, S_BTN_SETUP };
            static const wchar_t ico[BTN_N] = { 0xE8B9, 0xE70F, 0xE72C, 0xE73E, 0xE8F2, 0xE74D, 0xE713 };
            double hh = y1 - y0, rr = hh / 2;
            Col fg;
            switch (w->style) {
            case BST_FILLED: {
                Shape bs;
                shape_rrect(&bs, x0, y0, x1, y1, rr);
                elevation(&b, &bs, (int)(w->hover + 0.5), 0.8);
                fill_rr(&b, x0, y0, x1, y1, rr, C3(m->primary), 1.0);
                fg = m->onPrimary;
                break;
            }
            case BST_TONAL:
                fill_rr(&b, x0, y0, x1, y1, rr, C3(m->secondaryC), 1.0);
                fg = m->onSecondaryC;
                break;
            case BST_OUTLINED:
                stroke_rr(&b, x0, y0, x1, y1, rr, 1.0, C3(m->outlineVar), 1.0);
                fg = w->idx == BTN_REMOVE ? m->error : m->primary;
                break;
            default:
                fg = m->primary;
                break;
            }
            ui_state_layer(&b, w, x0, y0, x1, y1, rr, fg);
            const wchar_t *text = T(lbl[w->idx]);
            int lw = text_width(g_fBtn, text);
            int iw = S(26);
            int sx = (int)((x0 + x1) / 2 - (lw + iw) / 2.0);
            wchar_t is[2] = { ico[w->idx], 0 };
            draw_text(&b, g_fIcon, is, sx, (int)y0, iw, (int)hh, C3(fg), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            draw_text(&b, g_fBtn, text, sx + iw, (int)y0, lw + S(4), (int)hh, C3(fg), 1.0,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else if (w->type == W_CLOSE) {
            double r = (x1 - x0) / 2;
            ui_state_layer(&b, w, x0, y0, x1, y1, r, m->onSurfaceVar);
            wchar_t is[2] = { 0xE711, 0 };
            draw_text(&b, g_fIcon, is, (int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0),
                      C3(m->onSurfaceVar), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (w->type == W_ARROW) {
            /* M3 tonal icon button */
            double r = (x1 - x0) / 2;
            fill_circle(&b, (x0 + x1) / 2, (y0 + y1) / 2, r, C3(m->secondaryC), 1.0);
            ui_state_layer(&b, w, x0, y0, x1, y1, r, m->onSecondaryC);
            wchar_t is[2] = { (w->idx & 1) ? 0xE76C : 0xE76B, 0 };
            draw_text(&b, g_fIconS, is, (int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0),
                      C3(m->onSecondaryC), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (w->type == W_TAB) {
            /* M3 primary tabs */
            int act = w->idx == g_uiTab;
            ui_state_layer(&b, w, x0 + S(4), y0 + S(2), x1 - S(4), y1 - S(4), S(12), act ? m->primary : m->onSurface);
            draw_text(&b, g_fBtn, T(S_TAB_PETS + w->idx), (int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0) - S(2),
                      C3(act ? m->primary : m->onSurfaceVar), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (w->type == W_TEXT) {
            /* M3 filled text field */
            fill_rr(&b, x0, y0, x1, y1, S(6), C3(m->surfHighest), 1.0);
            ui_state_layer(&b, w, x0, y0, x1, y1, S(6), m->onSurface);
            double lh = g_uiEdit ? S(2) : 1.0;
            fill_rr(&b, x0 + S(3), y1 - lh, x1 - S(3), y1, 0, C3(g_uiEdit ? m->primary : m->onSurfaceVar), 1.0);
            draw_text(&b, g_fHint, T(S_NAME), (int)x0 + S(14), (int)y0 + S(6), (int)(x1 - x0) - S(28), S(18),
                      C3(g_uiEdit ? m->primary : m->onSurfaceVar), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            const wchar_t *v = g_uiEdit ? g_uiEditBuf : pet_name(P);
            int tx = (int)x0 + S(14);
            draw_text(&b, g_fLabel, v, tx, (int)y0 + S(24), (int)(x1 - x0) - S(52), S(24),
                      C3(m->onSurface), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE | (g_uiEdit ? 0 : DT_END_ELLIPSIS));
            if (g_uiEdit && g_uiCaretOn) {
                double cx = tx + text_width(g_fLabel, v) + S(1);
                fill_rr(&b, cx, y0 + S(27), cx + S(2), y0 + S(46), 0, C3(m->primary), 1.0);
            }
            wchar_t is[2] = { 0xE70F, 0 };
            draw_text(&b, g_fIconS, is, (int)x1 - S(34), (int)y0, S(22), (int)(y1 - y0),
                      C3(m->onSurfaceVar), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (w->type == W_PETTILE || w->type == W_ADDPET) {
            ui_state_layer(&b, w, x0, y0, x1, y1, S(24), w->type == W_ADDPET ? m->primary : m->onSurface);
        }
    }

    /* индикатор активной вкладки (плавно переезжает) */
    for (int i = 0; i < g_wdN; i++)
        if (g_wd[i].type == W_TAB && g_wd[i].idx == g_uiTab) {
            double iw = text_width(g_fBtn, T(S_TAB_PETS + g_uiTab)) + S(16);
            double cx = (g_wd[i].r.left + g_wd[i].r.right) / 2.0;
            if (g_uiIndX < 0) { g_uiIndX = cx; g_uiIndW = iw; }
            double y1 = g_uiTabsR.bottom;
            fill_rr(&b, g_uiIndX - g_uiIndW / 2, y1 - S(3), g_uiIndX + g_uiIndW / 2, y1 + S(3), S(3), C3(m->primary), 1.0);
            /* нижняя половина «пилюли» спрятана под линией: перекрашиваем её фоном */
            fill_rr(&b, g_uiIndX - g_uiIndW / 2 - 1, y1, g_uiIndX + g_uiIndW / 2 + 1, y1 + S(3), 0, C3(m->surface), 1.0);
        }

    /* значения в строках выбора (шрифт — им же и написан) */
    for (int ch = 0; ch < CH_N; ch++) {
        if (g_uiChoicePrev[ch] < 0 || g_uiChoiceNext[ch] < 0) continue;
        RECT a = g_wd[g_uiChoicePrev[ch]].r, c = g_wd[g_uiChoiceNext[ch]].r;
        draw_text(&b, g_fValue, ui_choice_value(ch), a.right + S(4), a.top - S(4),
                  c.left - a.right - S(8), a.bottom - a.top + S(8), C3(m->onSurface), 1.0,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    ui_tab_transition(&b);
}

static double ui_open_e(void) { return ease_emph((now_sec() - g_uiOpenT) / 0.35); }

static void ui_present(void)
{
    double e = ui_open_e();
    double a = clampd((now_sec() - g_uiOpenT) / 0.15, 0.0, 1.0);
    if (g_uiCloseT >= 0) a *= 1.0 - clampd((now_sec() - g_uiCloseT) / 0.15, 0.0, 1.0);
    int dy = (int)((1.0 - e) * S(24));
    lsurf_upload(&g_uiSurf, g_settings, g_uiWinX, g_uiWinY + dy, (int)(a * 255));
}

static int ui_hit(int mx, int my)
{
    for (int i = 0; i < g_wdN; i++) {
        RECT *r = &g_wd[i].hit;
        if (mx >= r->left && mx < r->right && my >= r->top && my < r->bottom) return i;
    }
    return -1;
}

static void ui_apply_slider(Widget *w, int mx)
{
    const SliderSpec *s = &kSliders[w->idx];
    double t = clampd((mx - w->r.left) / (double)(w->r.right - w->r.left), 0.0, 1.0);
    int v = s->lo + (int)llround(t * (s->hi - s->lo));
    if (v != *slider_val(w->idx)) {
        *slider_val(w->idx) = v;
        config_apply();
        /* облачка не видно — пусть питомец что-нибудь скажет, чтобы был виден размер */
        if (s->name == S_SL_BUBBLE && !g_bubbleOn) phrase_show(T(S_PH_BUBBLE));
    }
}

static void ui_toggle(Widget *w)
{
    int *v = check_val(w->idx);
    *v = !*v;
    if (v == &g_autostart) autostart_set(g_autostart);
    else if (v == &g_fsHide || v == &g_sleepOn) app_save();
    else if (v == &g_hats) {
        app_save();
        for (int i = 0; i < g_petN; i++) g_pets[i]->scaledH = -1;
    }
    else if (v == &g_talkOn) {
        app_save();
        if (!g_talkOn) talk_stop();
    } else {
        config_apply();
        config_save();
    }
    if (v == &g_cfg.dyncolor) theme_refresh();
    g_scaledH = -1;
}

static void settings_reset(void)
{
    wchar_t img[MAX_PATH], name[32];
    int pers = g_cfg.persona;
    wcscpy(img, g_cfg.image);
    wcscpy(name, g_cfg.name);
    config_defaults();
    wcscpy(g_cfg.image, img);
    wcscpy(g_cfg.name, name);
    g_cfg.persona = pers;
    config_apply();
    config_save();
    theme_refresh();
    g_scaledH = -1;
    phrase_show(T(S_PH_RESET));
}

static void ui_fonts_make(void)
{
    g_fTitle = mkfont(S(22), FW_NORMAL, g_faceDisp);
    g_fSub   = mkfont(S(14), FW_NORMAL, g_faceText);
    g_fLabel = mkfont(S(15), FW_NORMAL, g_faceText);
    g_fValue = mkfont(S(14), FW_SEMIBOLD, g_faceText);
    g_fCap   = mkfont(S(14), FW_SEMIBOLD, g_faceText);
    g_fBtn   = mkfont(S(14), FW_SEMIBOLD, g_faceText);
    g_fIcon  = mkfont(S(16), FW_NORMAL, g_faceIcon);
    g_fIconS = mkfont(S(13), FW_NORMAL, g_faceIcon);
    g_fIconL = mkfont(S(28), FW_NORMAL, g_faceIcon);
    g_fHint  = mkfont(S(13), FW_NORMAL, g_faceText);
}

static void ui_fonts_free(void)
{
    HFONT *fs[] = { &g_fTitle, &g_fSub, &g_fLabel, &g_fValue, &g_fCap, &g_fBtn, &g_fIcon, &g_fHint, &g_fIconS, &g_fIconL };
    for (int i = 0; i < (int)(sizeof(fs) / sizeof(fs[0])); i++)
        if (*fs[i]) { DeleteObject(*fs[i]); *fs[i] = NULL; }
}

/* --- имя питомца: своё поле ввода (окно слоистое, обычный EDIT тут не нарисуешь) --- */

static void ui_edit_begin(void)
{
    g_uiEdit = 1;
    wcsncpy(g_uiEditBuf, pet_name(P), 31);
    g_uiEditBuf[31] = 0;
    g_uiCaretOn = 1;
    ui_kick();
}

static void ui_edit_commit(void)
{
    if (!g_uiEdit) return;
    g_uiEdit = 0;
    PetInst *sv = P;
    if (pet_valid(g_uiPet)) P = g_uiPet;
    wchar_t *a = g_uiEditBuf;
    while (*a == L' ') a++;
    size_t n = wcslen(a);
    while (n && a[n - 1] == L' ') a[--n] = 0;
    if (wcscmp(a, pet_name(P)) != 0) {
        if (!*a || !wcscmp(a, kLang[g_lang].names[P->index & 7])) g_cfg.name[0] = 0;
        else { wcsncpy(g_cfg.name, a, 31); g_cfg.name[31] = 0; }
        config_save();
        phrase_show(T(S_PH_NAME));
    }
    P_restore(sv);
    g_uiBaseDirty = 1;
    ui_kick();
}

/* --- выбор: шрифт / характер / язык --- */

static void ui_font_step(int dir)
{
    if (g_fontListN < 2) return;
    int cur = 0;
    for (int i = 0; i < g_fontListN; i++)
        if (!wcscmp(g_fontList[i], g_fontName)) cur = i;
    cur = (cur + dir + g_fontListN) % g_fontListN;
    wcsncpy(g_fontName, g_fontList[cur], LF_FACESIZE - 1);
    g_fontName[LF_FACESIZE - 1] = 0;
    g_fontVer++;
    app_save();
    ui_fonts_free();
    ui_fonts_make();
    g_uiBaseDirty = 1;
    phrase_show(T(S_PH_FONT));
}

static void dialogs_load(void);

static void ui_choice_step(int ch, int dir)
{
    if (ch == CH_FONT) { ui_font_step(dir); return; }
    if (ch == CH_PERSONA) {
        g_cfg.persona = (persona() + dir + NPERSONA) % NPERSONA;
        config_save();
        phrase_show(T(S_PH_PERSONA));
        g_uiBaseDirty = 1;
        return;
    }
    /* язык: тексты интерфейса, фразы, диалоги */
    g_lang = (g_lang + dir + LANG_N) % LANG_N;
    app_save();
    lang_paths();
    g_wordsTimeValid = 0;
    words_load();
    dialogs_load();
    ui_layout();
    g_uiBaseDirty = 1;
    phrase_show(T(S_PH_LANG));
}

static void ui_set_tab(int t)
{
    if (t == g_uiTab || t < 0 || t >= TAB_N) return;
    ui_edit_commit();
    if (g_uiSurf.bits && g_uiSurf.w == g_uiW && g_uiSurf.h == g_uiH) {
        bmp_alloc(&g_uiPrev, g_uiW, g_uiH);
        if (g_uiPrev.px) memcpy(g_uiPrev.px, g_uiSurf.bits, (size_t)g_uiW * g_uiH * 4);
    }
    g_uiTabDir = t > g_uiTab ? 1 : -1;
    g_uiTab = t;
    g_uiTabT = now_sec();
    g_uiDrag = -1;
    g_uiPressW = -1;
    ui_layout();
    g_uiBaseDirty = 1;
    ui_kick();
}

static void ui_select_pet(PetInst *pp)
{
    if (!pet_valid(pp)) return;
    ui_edit_commit();
    g_uiPet = pp;
    P = pp;
    phrase_show(T(S_PH_ITS_ME));
    ui_layout();
    g_uiBaseDirty = 1;
}

static void ui_do_button(int idx)
{
    switch (idx) {
    case BTN_PHOTO:   image_load_dialog(); g_uiBaseDirty = 1; break;
    case BTN_WORDS:   open_words(); break;
    case BTN_DIALOGS: open_dialogs(); break;
    case BTN_RESET:   settings_reset(); break;
    case BTN_DONE:    ui_edit_commit(); settings_close(); break;
    case BTN_SETUP:   ui_set_tab(TAB_PET); break;
    case BTN_REMOVE:
        if (g_petN > 1 && pet_valid(g_uiPet)) {
            ui_edit_commit();
            pet_remove(g_uiPet);           /* сам переключит окно на соседа */
            if (pet_valid(g_uiPet)) P = g_uiPet;
        }
        break;
    }
}

static int ui_base_sig(void)
{
    int sig = g_petN * 7919 + g_lang * 131 + g_uiTab * 17;
    for (int i = 0; i < g_petN; i++) sig = sig * 31 + g_pets[i]->imageVer + g_pets[i]->index * 3;
    return sig;
}

static void ui_frame(void)
{
    double t = now_sec();
    double dt = clampd(t - g_uiLastT, 0.0, 0.05);
    g_uiLastT = t;
    int changed = g_uiNeedFrame;
    g_uiNeedFrame = 0;

    if (g_uiCloseT >= 0) {
        if (t - g_uiCloseT > 0.16) { DestroyWindow(g_settings); return; }
        ui_present();
        return;
    }

    int hv = (g_uiDragWin || g_uiDrag >= 0) ? -1 : ui_hit(g_uiMX, g_uiMY);
    for (int i = 0; i < g_wdN; i++) {
        Widget *w = &g_wd[i];
        double ht = (i == hv || i == g_uiDrag) ? 1.0 : 0.0;
        double pt = (i == g_uiDrag || i == g_uiPressW) ? 1.0 : 0.0;
        changed |= approach(&w->hover, ht, 16.0, dt);
        changed |= approach(&w->press, pt, 18.0, dt);
        if (w->type == W_TOGGLE) {
            double kt = *check_val(w->idx) ? 1.0 : 0.0;
            changed |= approach(&w->knob, kt, 14.0, dt);
        }
        if (w->type == W_TAB && w->idx == g_uiTab) {
            double tx = (w->r.left + w->r.right) / 2.0;
            double tw = text_width(g_fBtn, T(S_TAB_PETS + g_uiTab)) + S(16);
            if (g_uiIndX < 0) { g_uiIndX = tx; g_uiIndW = tw; }
            double k = 1.0 - exp(-dt * 16.0);
            if (fabs(g_uiIndX - tx) > 0.3 || fabs(g_uiIndW - tw) > 0.3) {
                g_uiIndX += (tx - g_uiIndX) * k;
                g_uiIndW += (tw - g_uiIndW) * k;
                changed = 1;
            } else { g_uiIndX = tx; g_uiIndW = tw; }
        }
        if (w->rpT >= 0) {
            changed = 1;
            if (w->rpRel >= 0 && t - w->rpRel > 0.32) w->rpT = -1;
        }
    }
    if (g_uiEdit) {
        int on = fmod(t, 1.0) < 0.55;
        if (on != g_uiCaretOn) { g_uiCaretOn = on; changed = 1; }
        g_uiIdle = 0;
    }

    int sig = ui_base_sig();
    if (sig != g_uiBaseVer || g_schemeVer != g_uiBaseScheme) g_uiBaseDirty = 1;
    if (g_uiBaseDirty) {
        ui_build_base();
        g_uiBaseDirty = 0;
        g_uiBaseVer = sig;
        g_uiBaseScheme = g_schemeVer;
        changed = 1;
    }
    if (t - g_uiOpenT < 0.4 || t - g_uiTabT < 0.4) changed = 1;
    if (changed) {
        ui_render();
        ui_present();
        g_uiIdle = 0;
    } else if (++g_uiIdle > 20 && g_uiDrag < 0 && !g_uiDragWin && !g_uiEdit) {
        /* всё успокоилось — таймер не нужен, процессор отдыхает */
        KillTimer(g_settings, TIMER_UI);
        g_uiTimerOn = 0;
    }
}

static LRESULT settings_proc_inner(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_UI) ui_frame();
        return 0;

    case WM_MOUSEMOVE: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        int prevHit = ui_hit(g_uiMX, g_uiMY);
        g_uiMX = mx;
        g_uiMY = my;
        if (g_uiDrag >= 0) {
            ui_apply_slider(&g_wd[g_uiDrag], mx);
            ui_kick();
        } else if (g_uiDragWin) {
            POINT cur;
            GetCursorPos(&cur);
            g_uiWinX = cur.x - g_uiWinDragPt.x;
            g_uiWinY = cur.y - g_uiWinDragPt.y;
            SetWindowPos(hwnd, NULL, g_uiWinX, g_uiWinY, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
        } else if (ui_hit(mx, my) != prevHit) {
            ui_kick();
        }
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        SetCapture(hwnd);
        int h = ui_hit(mx, my);
        ui_kick();
        if (g_uiEdit && (h < 0 || g_wd[h].type != W_TEXT)) ui_edit_commit();
        if (h >= 0) {
            Widget *w = &g_wd[h];
            if (w->type == W_SLIDER) {
                g_uiDrag = h;
                ui_apply_slider(w, mx);
            } else {
                if (w->type == W_TOGGLE) ui_toggle(w);
                if (w->type == W_TEXT && !g_uiEdit) ui_edit_begin();
                g_uiPressW = h;
                if (w->type != W_TOGGLE && w->type != W_TEXT) {
                    w->rpX = mx;
                    w->rpY = my;
                    w->rpT = now_sec();
                    w->rpRel = -1;
                }
            }
            return 0;
        }
        if (my < g_uiTabsR.top && my >= g_uiPanel.top) {
            g_uiDragWin = 1;
            POINT cur;
            GetCursorPos(&cur);
            g_uiWinDragPt.x = cur.x - g_uiWinX;
            g_uiWinDragPt.y = cur.y - g_uiWinY;
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        ReleaseCapture();
        int pw = g_uiPressW;
        int dragged = g_uiDrag;
        g_uiPressW = -1;
        g_uiDrag = -1;
        g_uiDragWin = 0;
        if (dragged >= 0) config_save();
        ui_kick();
        if (pw >= 0 && pw < g_wdN) {
            Widget *w = &g_wd[pw];
            if (w->rpT >= 0) w->rpRel = now_sec();
            if (ui_hit(mx, my) == pw) {
                int type = w->type, idx = w->idx;
                if (type == W_BUTTON) ui_do_button(idx);
                else if (type == W_CLOSE) { ui_edit_commit(); settings_close(); }
                else if (type == W_ARROW) ui_choice_step(idx / 2, (idx & 1) ? 1 : -1);
                else if (type == W_TAB) ui_set_tab(idx);
                else if (type == W_PETTILE && idx < g_petN) {
                    if (g_pets[idx] == g_uiPet) ui_set_tab(TAB_PET);   /* второй клик — к настройкам */
                    else ui_select_pet(g_pets[idx]);
                } else if (type == W_ADDPET) {
                    ui_edit_commit();
                    PetInst *np = pet_add_new();
                    if (np) ui_select_pet(np);
                }
            }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_uiMX = g_uiMY = -1000;
        ui_kick();
        return 0;
    case WM_CHAR:
        if (g_uiEdit) {
            size_t n = wcslen(g_uiEditBuf);
            if (wp == 8) { if (n) g_uiEditBuf[n - 1] = 0; }
            else if (wp >= 32 && wp != 127 && n < 24) { g_uiEditBuf[n] = (wchar_t)wp; g_uiEditBuf[n + 1] = 0; }
            g_uiCaretOn = 1;
            ui_kick();
        }
        return 0;
    case WM_KEYDOWN:
        if (g_uiEdit) {
            if (wp == VK_RETURN) ui_edit_commit();
            else if (wp == VK_ESCAPE) { g_uiEdit = 0; ui_kick(); }
            return 0;
        }
        if (wp == VK_ESCAPE) settings_close();
        else if (wp == VK_TAB) ui_set_tab((g_uiTab + ((GetKeyState(VK_SHIFT) < 0) ? TAB_N - 1 : 1)) % TAB_N);
        return 0;
    case WM_SETTINGCHANGE:
        theme_refresh();
        ui_kick();
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_UI);
        g_uiTimerOn = 0;
        g_uiEdit = 0;
        g_settings = NULL;
        lsurf_free(&g_uiSurf);
        bmp_free(&g_uiBase);
        bmp_free(&g_uiPrev);
        ui_fonts_free();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK settings_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    PetInst *sv = P;
    if (pet_valid(g_uiPet)) P = g_uiPet;
    LRESULT r = settings_proc_inner(hwnd, msg, wp, lp);
    P_restore(sv);
    return r;
}

static void settings_close(void)
{
    if (g_settings && g_uiCloseT < 0) {
        g_uiCloseT = now_sec();
        ui_kick();
    }
}

static void settings_open(int tab)
{
    if (g_settings) {
        if (g_uiPet != P) {
            ui_edit_commit();
            g_uiPet = P;
            g_uiBaseDirty = 1;
        }
        if (tab >= 0 && tab != g_uiTab) ui_set_tab(tab);
        else ui_layout();
        g_uiCloseT = -1;
        SetForegroundWindow(g_settings);
        ui_kick();
        return;
    }
    static int registered = 0;
    if (!registered) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.lpfnWndProc = settings_proc;
        wc.hInstance = g_inst;
        wc.lpszClassName = L"MiniPetsSettings";
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(1));
        RegisterClassW(&wc);
        registered = 1;
    }

    g_uiPet = P;
    if (tab >= 0 && tab < TAB_N) g_uiTab = tab;
    g_uiTabT = -10.0;
    g_uiIndX = -1;
    g_uiEdit = 0;
    theme_refresh();
    g_autostart = autostart_get();

    ui_fonts_make();
    ui_layout();

    mons_refresh(1);
    int m = mon_at(g_pet.x, g_pet.y);
    RECT wa = g_mons[m].work;
    g_uiWinX = wa.left + ((wa.right - wa.left) - g_uiW) / 2;
    g_uiWinY = wa.top + ((wa.bottom - wa.top) - g_uiH) / 2;
    if (g_uiWinY < wa.top - g_uiSH) g_uiWinY = wa.top - g_uiSH;

    g_settings = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                                 L"MiniPetsSettings", T(S_SETTINGS_WINDOW), WS_POPUP,
                                 g_uiWinX, g_uiWinY, g_uiW, g_uiH, NULL, NULL, g_inst, NULL);
    if (!g_settings) return;

    g_uiDrag = -1;
    g_uiPressW = -1;
    g_uiDragWin = 0;
    g_uiCloseT = -1;
    g_uiOpenT = now_sec();
    g_uiLastT = g_uiOpenT;
    g_uiBaseDirty = 1;
    g_uiTimerOn = 0;
    ui_frame();
    ShowWindow(g_settings, SW_SHOW);
    SetForegroundWindow(g_settings);
    ui_kick();
}

/* ------------------------------------------------------------------ */
/*  Меню (Material 3)                                                  */
/* ------------------------------------------------------------------ */

typedef struct { int id; wchar_t icon; const wchar_t *text; int danger; int sep; RECT r; } MenuItem;

static MenuItem  g_mi[16];
static int       g_miN = 0;
static int       g_mHover = -1, g_mPress = -1;
static double    g_mHov[16];
static PetInst  *g_menuPet;
static double    g_mOpenT = 0, g_mCloseT = -1, g_mLastT = 0;
static int       g_mX, g_mY, g_mW, g_mH, g_mSH, g_mUp, g_mPW, g_mPH;
static LayerSurf g_mSurf;
static HFONT     g_mFont, g_mIcon;
static int       g_mPending = 0;
static int       g_mTimerOn = 0, g_mIdle = 0;

static void menu_kick(void)
{
    if (!g_menu) return;
    g_mIdle = 0;
    if (!g_mTimerOn) {
        g_mLastT = now_sec();
        SetTimer(g_menu, TIMER_MENU, 15, NULL);
        g_mTimerOn = 1;
    }
}

static void menu_close(int cmd)
{
    if (!g_menu || g_mCloseT >= 0) return;
    g_mPending = cmd;
    g_mCloseT = now_sec();
    menu_kick();
}

static void menu_render(void)
{
    if (!lsurf_reserve(&g_mSurf, g_mW, g_mH)) return;
    Bitmap32 b = lsurf_bitmap(&g_mSurf);
    Scheme *m = &g_m3;
    double t = now_sec();

    /* раскрытие по высоте (M3: emphasized decelerate) */
    double e = ease_emph((t - g_mOpenT) / 0.3);
    double h = lerp(S(40), g_mPH, e);
    double x0 = g_mSH, x1 = g_mSH + g_mPW;
    double y0 = g_mUp ? g_mSH + g_mPH - h : g_mSH, y1 = y0 + h;
    Shape s;
    shape_rrect(&s, x0, y0, x1, y1, S(16));
    elevation(&b, &s, 2, 1.2);
    fill_shape(&b, &s, C3(m->surfC), 1.0);

    for (int i = 0; i < g_miN; i++) {
        MenuItem *it = &g_mi[i];
        if (it->r.bottom < y0 || it->r.top > y1) continue;
        double a = g_mHov[i];
        Col fg = it->danger ? m->error : m->onSurface;
        if (a > 0.01 || i == g_mPress)
            fill_rr(&b, it->r.left, it->r.top, it->r.right, it->r.bottom, S(12),
                    C3(fg), 0.08 * a + (i == g_mPress ? 0.05 : 0));
        if (it->sep) {
            int sy = it->r.top - S(5);
            if (sy > y0 && sy < y1)
                fill_rr(&b, x0 + S(12), sy, x1 - S(12), sy + 1, 0, C3(m->outlineVar), 1.0);
        }
        int ih = it->r.bottom - it->r.top;
        wchar_t is[2] = { it->icon, 0 };
        draw_text(&b, g_mIcon, is, it->r.left + S(10), it->r.top, S(24), ih,
                  C3(it->danger ? m->error : m->onSurfaceVar), 1.0, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        draw_text(&b, g_mFont, it->text, it->r.left + S(46), it->r.top, it->r.right - it->r.left - S(52), ih,
                  C3(fg), 1.0, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    /* пока контейнер раскрывается — пункты за его пределами срезаем */
    if (e < 0.999) {
        for (int i = 0; i < g_miN; i++) {
            RECT r = g_mi[i].r;
            for (int y = imax(0, r.top); y < imin(b.h, r.bottom); y++) {
                if (y >= y0 && y < y1) continue;
                memset(b.px + (size_t)y * b.w + r.left, 0, (size_t)(r.right - r.left) * 4);
            }
        }
    }
}

static void menu_present(void)
{
    double t = now_sec();
    double a = clampd((t - g_mOpenT) / 0.1, 0.0, 1.0);
    if (g_mCloseT >= 0) a *= 1.0 - clampd((t - g_mCloseT) / 0.12, 0.0, 1.0);
    lsurf_upload(&g_mSurf, g_menu, g_mX, g_mY, (int)(a * 255));
}

static void menu_frame(void)
{
    double t = now_sec();
    double dt = clampd(t - g_mLastT, 0.0, 0.05);
    g_mLastT = t;
    if (g_mCloseT >= 0 && t - g_mCloseT > 0.13) {
        int cmd = g_mPending;
        DestroyWindow(g_menu);
        if (cmd) PostMessageW(g_host, WM_APP_CMD, (WPARAM)cmd, (LPARAM)g_menuPet);
        return;
    }
    int changed = (t - g_mOpenT < 0.32) || g_mCloseT >= 0;
    for (int i = 0; i < g_miN; i++) changed |= approach(&g_mHov[i], i == g_mHover ? 1.0 : 0.0, 18.0, dt);
    if (changed) {
        if (g_mCloseT < 0) menu_render();
        menu_present();
        g_mIdle = 0;
    } else if (++g_mIdle > 10) {
        KillTimer(g_menu, TIMER_MENU);
        g_mTimerOn = 0;
    }
}

static int menu_hit(int mx, int my)
{
    for (int i = 0; i < g_miN; i++)
        if (mx >= g_mi[i].r.left && mx < g_mi[i].r.right && my >= g_mi[i].r.top && my < g_mi[i].r.bottom)
            return i;
    return -1;
}

static LRESULT menu_proc_inner(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_MENU) menu_frame();
        return 0;
    case WM_MOUSEMOVE: {
        int h = menu_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (h != g_mHover) { g_mHover = h; menu_kick(); }
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        g_mHover = -1;
        menu_kick();
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        g_mPress = menu_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        menu_kick();
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        int h = menu_hit(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (h >= 0) menu_close(g_mi[h].id);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) menu_close(0);
        else if (wp == VK_DOWN) g_mHover = (g_mHover + 1) % g_miN;
        else if (wp == VK_UP) g_mHover = (g_mHover <= 0 ? g_miN : g_mHover) - 1;
        else if ((wp == VK_RETURN || wp == VK_SPACE) && g_mHover >= 0) menu_close(g_mi[g_mHover].id);
        menu_kick();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) menu_close(0);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_MENU);
        g_mTimerOn = 0;
        g_menu = NULL;
        lsurf_free(&g_mSurf);
        if (g_mFont) { DeleteObject(g_mFont); g_mFont = NULL; }
        if (g_mIcon) { DeleteObject(g_mIcon); g_mIcon = NULL; }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK menu_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    PetInst *sv = P;
    if (pet_valid(g_menuPet)) P = g_menuPet;
    LRESULT r = menu_proc_inner(hwnd, msg, wp, lp);
    P_restore(sv);
    return r;
}

static void menu_open(int cx, int cy)
{
    if (g_menu) { menu_close(0); return; }
    g_menuPet = P;
    static int registered = 0;
    if (!registered) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.lpfnWndProc = menu_proc;
        wc.hInstance = g_inst;
        wc.lpszClassName = L"MiniPetsMenu";
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        RegisterClassW(&wc);
        registered = 1;
    }

    g_miN = 0;
#define MI(ID, IC, TX, DG, SP) do { MenuItem *m_ = &g_mi[g_miN++]; m_->id = ID; m_->icon = IC; m_->text = TX; m_->danger = DG; m_->sep = SP; } while (0)
    MI(IDM_SAY,      0xE8BD, T(S_MI_SAY), 0, 0);
    MI(IDM_FEED,     0xEB51, T(S_MI_FEED), 0, 0);
    MI(IDM_BALL,     0xE7FC, T(S_MI_BALL), 0, 0);
    MI(IDM_NEWPET,   0xE710, T(S_MI_NEWPET), 0, 0);
    MI(IDM_MYPETS,   0xE716, T(S_MI_MYPETS), 0, 0);
    MI(IDM_PHOTO,    0xE8B9, T(S_MI_PHOTO), 0, 0);
    MI(IDM_WORDS,    0xE70F, T(S_MI_WORDS), 0, 0);
    MI(IDM_REMIND,   0xE823, T(S_MI_REMIND), 0, 0);
    MI(IDM_SETTINGS, 0xE713, T(S_MI_SETTINGS), 0, 0);
    MI(IDM_PAUSE,    g_pet.paused ? 0xE768 : 0xE769, g_pet.paused ? T(S_MI_RESUME) : T(S_MI_PAUSE), 0, 1);
    if (g_petN > 1) MI(IDM_REMOVE, 0xE74D, T(S_MI_REMOVE), 1, 1);
    MI(IDM_EXIT,     0xE7E8, g_petN > 1 ? T(S_MI_EXIT_ALL) : T(S_MI_EXIT), 1, g_petN > 1 ? 0 : 1);
#undef MI

    g_mFont = mkfont(S(14), FW_NORMAL, g_faceText);
    g_mIcon = mkfont(S(16), FW_NORMAL, g_faceIcon);

    int SH = S(20), pad = S(6), ih = S(44), sep = S(11);
    int tw = 0;
    for (int i = 0; i < g_miN; i++) tw = imax(tw, text_width(g_mFont, g_mi[i].text));
    int PW = imax(S(220), tw + S(46) + S(24) + pad * 2);
    int y = SH + pad;
    for (int i = 0; i < g_miN; i++) {
        if (g_mi[i].sep) y += sep;
        g_mi[i].r.left = SH + pad;
        g_mi[i].r.right = SH + PW - pad;
        g_mi[i].r.top = y;
        g_mi[i].r.bottom = y + ih;
        y += ih;
        g_mHov[i] = 0;
    }
    int PH = y + pad - SH;
    g_mSH = SH;
    g_mPW = PW;
    g_mPH = PH;
    g_mW = PW + SH * 2;
    g_mH = PH + SH * 2;

    mons_refresh(1);
    int m = mon_at(cx, cy);
    RECT wa = g_mons[m].work;
    g_mX = cx - SH;
    g_mUp = (cy + PH > wa.bottom);
    g_mY = g_mUp ? cy - PH - SH : cy - SH;
    if (g_mX + SH + PW > wa.right) g_mX = wa.right - SH - PW - S(4);
    if (g_mX + SH < wa.left) g_mX = wa.left - SH + S(4);
    if (g_mY + SH < wa.top) g_mY = wa.top - SH + S(4);

    g_menu = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                             L"MiniPetsMenu", L"MiniPets", WS_POPUP,
                             g_mX, g_mY, g_mW, g_mH, NULL, NULL, g_inst, NULL);
    if (!g_menu) return;
    g_mHover = -1;
    g_mPress = -1;
    g_mCloseT = -1;
    g_mPending = 0;
    g_mOpenT = now_sec();
    g_mTimerOn = 0;
    menu_render();
    menu_present();
    ShowWindow(g_menu, SW_SHOW);
    SetForegroundWindow(g_menu);
    menu_kick();
}

/* ------------------------------------------------------------------ */
/*  Команды                                                            */
/* ------------------------------------------------------------------ */

static LRESULT CALLBACK pet_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

static void pet_place(double x, double y, int onGround)
{
    memset(&g_pet, 0, sizeof(g_pet));
    g_pet.sq = 1.0;
    g_pet.face = 1.0;
    g_pet.facing = 1;
    g_pet.dir = frand() < 0.5 ? -1 : 1;
    g_pet.x = x;
    g_pet.y = y;
    g_pet.onGround = onGround;
    g_pet.mode = MODE_IDLE;
    g_pet.modeTimer = 0.8;
}

static void pet_create_window(PetInst *p)
{
    PetInst *sv = P;
    P = p;
    HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                             (g_cfg.topmost ? WS_EX_TOPMOST : 0),
                             L"MiniPetsPet", APP_TITLE, WS_POPUP,
                             0, 0, 10, 10, NULL, NULL, g_inst, p);
    p->hwnd = h;
    if (h) {
        g_appliedTopmost = g_cfg.topmost;
        DragAcceptFiles(h, TRUE);
        g_forceDraw = 1;
        pet_refresh();
        ShowWindow(h, SW_SHOWNOACTIVATE);
    }
    P_restore(sv);
}

/* --- разговоры между питомцами --- */

static struct {
    int active, approaching, d, line, lastD;
    PetInst *a, *b;
    double nextAt, startedAt;
} g_talk = { 0, 0, 0, 0, -1, NULL, NULL, 0.0, 0.0 };
static double g_talkNext = 10.0;

static int pet_busy(const PetInst *p)
{
    return p->sleeping || !p->pet.onGround || p->pet.dragging || p->pet.paused || p->pet.crouch > 0 || p->pet.stun > 0;
}

static void talk_stop(void)
{
    if (pet_valid(g_talk.a)) { g_talk.a->pet.talk = 0; g_talk.a->pet.modeTimer = 0.4 + frand(); }
    if (pet_valid(g_talk.b)) { g_talk.b->pet.talk = 0; g_talk.b->pet.modeTimer = 0.4 + frand(); }
    g_talk.active = 0;
    g_talk.approaching = 0;
    g_talk.a = g_talk.b = NULL;
    g_talkNext = g_now + 20.0 + frand() * 25.0;
}

/* кого-то сильно швырнули — сосед реагирует */
static void pets_react(PetInst *who)
{
    if (!g_talkOn || g_talk.active || g_petN < 2) return;
    PetInst *best = NULL;
    double bd = 650.0;
    for (int i = 0; i < g_petN; i++) {
        PetInst *o = g_pets[i];
        if (o == who || pet_busy(o) || o->bubbleOn) continue;
        double d = hypot(o->pet.x - who->pet.x, o->pet.y - who->pet.y);
        if (d < bd) { bd = d; best = o; }
    }
    if (!best || frand() > 0.75) return;
    PetInst *sv = P;
    P = best;
    g_phraseYou = who;
    phrase_from(kLang[g_lang].react, kLang[g_lang].nReact);
    g_phraseYou = NULL;
    g_pet.facing = who->pet.x >= g_pet.x ? 1 : -1;
    P_restore(sv);
}

static void talk_update(void)
{
    if (!g_talkOn || g_petN < 2 || !g_dlgN) {
        if (g_talk.active || g_talk.approaching) talk_stop();
        return;
    }
    if (g_talk.active) {
        PetInst *a = g_talk.a, *b = g_talk.b;
        if (!pet_valid(a) || !pet_valid(b) || a->pet.dragging || b->pet.dragging ||
            a->pet.paused || b->pet.paused || fabs(a->pet.x - b->pet.x) > 900) {
            talk_stop();
            return;
        }
        a->pet.talkFace = b->pet.x >= a->pet.x ? 1 : -1;
        b->pet.talkFace = -a->pet.talkFace;
        a->pet.talk = b->pet.talk = 1;
        if (g_now < g_talk.nextAt) return;
        Dialog *d = &g_dlg[g_talk.d % g_dlgN];
        if (g_talk.line >= d->n) { talk_stop(); return; }
        PetInst *sp = (g_talk.line & 1) ? b : a;
        PetInst *other = sp == a ? b : a;
        if (other->bubbleOn && other->bubbleHideAt < 0) other->bubbleHideAt = g_now;   /* реплики не наезжают */
        PetInst *sv = P;
        P = sp;
        phrase_show_you(d->ln[g_talk.line], other);
        double dur = clampd(1.5 + wcslen(g_bubbleText) * 0.065, 2.0, 5.0);
        g_bubbleEnd = g_now + dur;
        P_restore(sv);
        a->nextPhrase = fmax(a->nextPhrase, 8.0);
        b->nextPhrase = fmax(b->nextPhrase, 8.0);
        g_talk.nextAt = g_now + dur + 0.25;
        g_talk.line++;
        return;
    }
    if (g_now < g_talkNext) return;

    /* ищем пару на одном «полу» */
    int bi = -1, bj = -1;
    double bd = 1e18;
    for (int i = 0; i < g_petN; i++)
        for (int j = i + 1; j < g_petN; j++) {
            PetInst *a = g_pets[i], *b = g_pets[j];
            if (pet_busy(a) || pet_busy(b) || a->bubbleOn || b->bubbleOn) continue;
            if (mon_at(a->pet.x, a->pet.y) != mon_at(b->pet.x, b->pet.y)) continue;
            if (fabs(a->pet.y - b->pet.y) > 250) continue;
            double d = fabs(a->pet.x - b->pet.x);
            if (d < bd) { bd = d; bi = i; bj = j; }
        }
    if (bi < 0) { g_talkNext = g_now + 1.5; return; }
    PetInst *a = g_pets[bi], *b = g_pets[bj];
    double nearD = (a->scaled.w + b->scaled.w) * 0.5 + 150.0;
    if (bd <= nearD) {
        dialogs_reload_if_changed();
        if (!g_dlgN) return;
        if (frand() < 0.5) { PetInst *t = a; a = b; b = t; }
        int d = (int)(frand() * g_dlgN) % g_dlgN;
        if (d == g_talk.lastD && g_dlgN > 1) d = (d + 1) % g_dlgN;
        g_talk.active = 1;
        g_talk.approaching = 0;
        g_talk.a = a;
        g_talk.b = b;
        g_talk.d = d;
        g_talk.lastD = d;
        g_talk.line = 0;
        g_talk.nextAt = g_now + 0.3;
        a->pet.talk = b->pet.talk = 1;
        a->pet.mode = b->pet.mode = MODE_IDLE;
        return;
    }
    /* далеко — идут навстречу друг другу */
    if (!g_talk.approaching) { g_talk.approaching = 1; g_talk.startedAt = g_now; }
    if (g_now - g_talk.startedAt > 14.0) {
        g_talk.approaching = 0;
        g_talkNext = g_now + 20.0 + frand() * 20.0;
        return;
    }
    int dirAB = b->pet.x > a->pet.x ? 1 : -1;
    if (a->cfg.speed > 0) { a->pet.mode = MODE_WALK; a->pet.dir = dirAB; a->pet.modeTimer = 1.0; }
    if (b->cfg.speed > 0) { b->pet.mode = MODE_WALK; b->pet.dir = -dirAB; b->pet.modeTimer = 1.0; }
    g_talkNext = g_now + 0.4;
}

/* --- добавить / убрать питомца --- */

static PetInst *pet_add_new(void)
{
    if (g_petN >= MAX_PETS) { phrase_show(T(S_PH_TOO_MANY)); return NULL; }
    PetInst *from = P;
    PetInst *p = pet_alloc(g_petN);
    if (!p) return NULL;
    g_pets[g_petN++] = p;
    P = p;
    g_cfg = from->cfg;
    g_cfg.image[0] = 0;                          /* котозаяц, пока не выбрали фото */
    g_cfg.name[0] = 0;                           /* имя по умолчанию */
    g_cfg.persona = p->index % NPERSONA;         /* у каждого новенького свой характер */
    image_apply_current(NULL);
    ensure_scaled();
    int m = mon_at(from->pet.x, from->pet.y);
    RECT wa = g_mons[m].work;
    double side = from->pet.x > (wa.left + wa.right) / 2.0 ? -1.0 : 1.0;
    double x = clampd(from->pet.x + side * (from->scaled.w + 90), wa.left + g_scaled.w, wa.right - g_scaled.w);
    pet_place(x, wa.top + g_scaled.h, 0);          /* падает сверху */
    g_pet.angVel = (frand() - 0.5) * 8.0;
    g_nextPhrase = 6.0;
    config_save();
    app_save();
    pet_create_window(p);
    phrase_show(T(S_PH_NEWBIE));
    P = from;
    return p;
}

static void pet_remove(PetInst *p)
{
    if (g_petN <= 1 || !pet_valid(p)) return;
    if (g_talk.a == p || g_talk.b == p) talk_stop();
    int oldN = g_petN, k = 0, oldIdx = p->index;
    for (int i = 0; i < g_petN; i++)
        if (g_pets[i] != p) g_pets[k++] = g_pets[i];
    g_petN = k;
    if (p->hwnd) DestroyWindow(p->hwnd);
    PetInst *sv = P;
    for (int i = 0; i < g_petN; i++) {
        P = g_pets[i];
        P->index = i;
        config_save();
    }
    if (!g_noSave) {
        wchar_t sec[16];
        pet_section(sec, oldN - 1);
        WritePrivateProfileStringW(sec, NULL, NULL, g_iniPath);
    }
    app_save();
    pet_free(p);
    P_restore(sv);
    /* окно настроек показывало этого питомца — переключаем на соседа */
    if (g_settings) {
        if (!pet_valid(g_uiPet)) g_uiPet = g_pets[imin(oldIdx, g_petN - 1)];
        ui_layout();
        g_uiBaseDirty = 1;
        ui_kick();
    }
}

/* питомцы толкаются; брошенный питомец сбивает другого, как бильярдный шар */
static double g_bumpSayAt = 0, g_hitSayAt = 0;

static void pets_collide(double dt)
{
    (void)dt;
    for (int i = 0; i < g_petN; i++)
        for (int j = i + 1; j < g_petN; j++) {
            PetInst *a = g_pets[i], *b = g_pets[j];
            if (a->pet.dragging || b->pet.dragging || a->pet.paused || b->pet.paused) continue;
            double ra = (a->scaled.px ? a->scaled.w : a->cfg.size) * 0.36;
            double rb = (b->scaled.px ? b->scaled.w : b->cfg.size) * 0.36;
            double dx = b->pet.x - a->pet.x, dy = b->pet.y - a->pet.y;
            double d = hypot(dx, dy), md = ra + rb;
            if (d >= md || d < 0.001) continue;
            double nx = dx / d, ny = dy / d, ov = md - d;
            int ga = a->pet.onGround, gb = b->pet.onGround;
            if (ga && gb) {
                if (a->pet.talk && b->pet.talk) continue;
                double sx = dx >= 0 ? 1.0 : -1.0;
                a->pet.x -= sx * ov * 0.25;
                b->pet.x += sx * ov * 0.25;
                if (a->pet.mode == MODE_WALK && a->pet.dir == (int)sx) a->pet.dir = -(int)sx;
                if (b->pet.mode == MODE_WALK && b->pet.dir == -(int)sx) b->pet.dir = (int)sx;
                if (g_talkOn && g_now > g_bumpSayAt && !a->bubbleOn && !a->pet.talk && frand() < 0.3) {
                    PetInst *sv = P;
                    P = a;
                    phrase_show_you(T(S_PH_BUMP), b);
                    P_restore(sv);
                    g_bumpSayAt = g_now + 30.0;
                }
                continue;
            }
            /* раздвигаем: стоящий на земле сдвигается меньше */
            double wa = ga ? 0.2 : 1.0, wb = gb ? 0.2 : 1.0;
            double fa = wa / (wa + wb), fb = wb / (wa + wb);
            a->pet.x -= nx * ov * fa;
            b->pet.x += nx * ov * fb;
            if (!ga) a->pet.y -= ny * ov * fa;
            if (!gb) b->pet.y += ny * ov * fb;
            double vn = (b->pet.vx - a->pet.vx) * nx + (b->pet.vy - a->pet.vy) * ny;
            if (vn >= -60) continue;
            double jimp = -(1.0 + 0.55) * vn * 0.5;
            a->pet.vx -= jimp * nx;  a->pet.vy -= jimp * ny;
            b->pet.vx += jimp * nx;  b->pet.vy += jimp * ny;
            PetInst *pp[2] = { a, b };
            for (int k = 0; k < 2; k++) {
                Pet *q = &pp[k]->pet;
                if (q->onGround && jimp > 220) {
                    q->onGround = 0;
                    q->talk = 0;
                    if (q->vy > -280) q->vy = -280;
                }
                q->angVel += (frand() - 0.5) * 10.0;
            }
            if (fabs(vn) > 700 && g_now > g_hitSayAt) {
                PetInst *victim = ga ? a : (gb ? b : (frand() < 0.5 ? a : b));
                PetInst *sv = P;
                P = victim;
                phrase_show(T(S_PH_HIT));
                P_restore(sv);
                g_hitSayAt = g_now + 6.0;
            }
        }
}

/* ------------------------------------------------------------------ */
/*  Напоминания: reminders.txt рядом с exe                              */
/*    ЧЧ:ММ текст — каждый день,  *N текст — каждые N минут              */
/* ------------------------------------------------------------------ */

typedef struct { int daily, hh, mm, every, lastDay; double nextAt; wchar_t text[200]; } Reminder;
static Reminder g_rem[32];
static int      g_remN = 0;
static wchar_t  g_remPath[MAX_PATH];
static FILETIME g_remTime;
static int      g_remLoaded = 0;
static double   g_remCheckAt = 0;

static void remind_write_defaults(void)
{
    FILE *f = NULL;
    if (_wfopen_s(&f, g_remPath, L"wb") != 0 || !f) return;
    char utf8[2048];
    int n = WideCharToMultiByte(CP_UTF8, 0, T(S_REMIND_DEFAULT), -1, utf8, sizeof(utf8), NULL, NULL);
    fwrite("\xEF\xBB\xBF", 1, 3, f);
    if (n > 1) fwrite(utf8, 1, (size_t)(n - 1), f);
    fclose(f);
}

static void remind_load(void)
{
    g_remN = 0;
    wchar_t *txt = read_text_file(g_remPath);
    if (!txt) return;
    for (wchar_t *line = txt; line && *line && g_remN < 32;) {
        wchar_t *nl = wcschr(line, L'\n');
        if (nl) *nl = 0;
        size_t len = wcslen(line);
        while (len && (line[len - 1] == L'\r' || line[len - 1] == L' ')) line[--len] = 0;
        while (*line == L' ' || *line == L'\t') line++;
        Reminder r;
        memset(&r, 0, sizeof(r));
        wchar_t *rest = NULL;
        if (*line == L'*') {
            r.every = (int)wcstol(line + 1, &rest, 10);
        } else if (iswdigit(line[0])) {
            r.hh = (int)wcstol(line, &rest, 10);
            if (rest && *rest == L':') { r.mm = (int)wcstol(rest + 1, &rest, 10); r.daily = 1; }
        }
        if (rest && (r.daily ? (r.hh < 24 && r.mm < 60) : r.every > 0)) {
            while (*rest == L' ' || *rest == L'\t') rest++;
            if (*rest) {
                wcsncpy(r.text, rest, 199);
                r.lastDay = -1;
                r.nextAt = g_now + r.every * 60.0;
                g_rem[g_remN++] = r;
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    free(txt);
}

static void remind_open(void)
{
    if (GetFileAttributesW(g_remPath) == INVALID_FILE_ATTRIBUTES) remind_write_defaults();
    ShellExecuteW(NULL, L"open", L"notepad.exe", g_remPath, g_exeDir, SW_SHOWNORMAL);
}

/* сказать напоминание: питомец будит себя, подпрыгивает, облачко висит дольше */
static void remind_fire(const wchar_t *text)
{
    PetInst *p = NULL;
    for (int i = 0; i < g_petN && !p; i++)
        if (!g_pets[i]->fsHidden) p = g_pets[i];
    if (!p && g_petN) p = g_pets[0];
    if (!p) return;
    PetInst *sv = P;
    P = p;
    if (P->sleeping) { P->sleeping = 0; P->wakeUntil = g_now + 120; }
    phrase_show(text);
    g_bubbleEnd = fmax(g_bubbleEnd, g_now + fmax(10.0, g_cfg.phraseFor * 2.0));
    g_nextPhrase = fmax(g_nextPhrase, 20.0);
    pet_jump();
    P_restore(sv);
}

static void remind_update(void)
{
    if (g_now < g_remCheckAt) return;
    g_remCheckAt = g_now + 1.0;
    if (!g_remPath[0]) {
        swprintf(g_remPath, MAX_PATH, L"%ls\\reminders.txt", g_exeDir);
        if (GetFileAttributesW(g_remPath) == INVALID_FILE_ATTRIBUTES) remind_write_defaults();
    }
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(g_remPath, GetFileExInfoStandard, &fad) &&
        (!g_remLoaded || CompareFileTime(&fad.ftLastWriteTime, &g_remTime) != 0)) {
        g_remTime = fad.ftLastWriteTime;
        g_remLoaded = 1;
        remind_load();
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    for (int i = 0; i < g_remN; i++) {
        Reminder *r = &g_rem[i];
        if (r->daily) {
            if (st.wHour == r->hh && st.wMinute == r->mm && r->lastDay != st.wDay) {
                r->lastDay = st.wDay;
                remind_fire(r->text);
            }
        } else if (g_now >= r->nextAt) {
            r->nextAt = g_now + r->every * 60.0;
            if (night_state() != 2) remind_fire(r->text);   /* ночью «попей воды» не нужно */
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Мячик: прыгает по панели задач, питомцы гоняются и пинают его       */
/* ------------------------------------------------------------------ */

static struct {
    int active, reg;
    HWND hwnd;
    LayerSurf surf;
    double x, y, vx, vy, rot, r, t0, kickAt;
} g_ball;

static LRESULT CALLBACK ball_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) { ValidateRect(hwnd, NULL); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ball_free(void)
{
    if (g_ball.hwnd) { DestroyWindow(g_ball.hwnd); g_ball.hwnd = NULL; }
    lsurf_free(&g_ball.surf);
    g_ball.active = 0;
}

static void ball_throw(void)
{
    if (!g_ball.active) {
        if (!g_ball.reg) {
            WNDCLASSW wc;
            ZeroMemory(&wc, sizeof(wc));
            wc.lpfnWndProc = ball_proc;
            wc.hInstance = g_inst;
            wc.lpszClassName = L"MiniPetsBall";
            if (!RegisterClassW(&wc)) return;
            g_ball.reg = 1;
        }
        g_ball.r = clampd(g_cfg.size * 0.16, 11.0, 40.0);
        int pad = (int)(g_ball.r * 2 + 6);
        g_ball.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                                      WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
                                      L"MiniPetsBall", L"MiniPets", WS_POPUP, 0, 0, pad, pad,
                                      NULL, NULL, g_inst, NULL);
        if (!g_ball.hwnd) return;
        ShowWindow(g_ball.hwnd, SW_SHOWNOACTIVATE);
        g_ball.active = 1;
    }
    for (int i = 0; i < g_petN; i++)               /* мячик будит всех поиграть */
        if (g_pets[i]->sleeping) { g_pets[i]->sleeping = 0; g_pets[i]->wakeUntil = g_now + 300; }
    double s = g_cfg.size;
    g_ball.x = g_pet.x;
    g_ball.y = g_pet.y - s * 0.7;
    g_ball.vx = (g_pet.facing ? g_pet.facing : 1) * (380 + frand() * 320);
    g_ball.vy = -700 - frand() * 250;
    g_ball.t0 = g_now;
    g_ball.kickAt = g_now;
    if (!g_bubbleOn) { phrase_show(T(S_PH_BALL)); phrase_next_timer(); }
}

static void ball_tick(double dt)
{
    if (!g_ball.active) return;
    double life = g_now - g_ball.t0;
    if (life > 60.0) { ball_free(); return; }          /* наигрались */
    double r = g_ball.r;
    int m = mon_at(g_ball.x, g_ball.y);
    RECT wa = g_mons[m].work;
    double floorY = wa.bottom - r;
    g_ball.vy += 1600.0 * dt;
    g_ball.x += g_ball.vx * dt;
    g_ball.y += g_ball.vy * dt;
    if (g_ball.y >= floorY) {
        g_ball.y = floorY;
        if (g_ball.vy > 0) g_ball.vy = g_ball.vy > 90 ? -g_ball.vy * 0.58 : 0;
        g_ball.vx -= g_ball.vx * 1.1 * dt;              /* катится и тормозит */
    }
    if (g_ball.x < wa.left + r) { g_ball.x = wa.left + r; g_ball.vx = fabs(g_ball.vx) * 0.7; }
    if (g_ball.x > wa.right - r) { g_ball.x = wa.right - r; g_ball.vx = -fabs(g_ball.vx) * 0.7; }
    if (g_ball.y < wa.top + r) { g_ball.y = wa.top + r; g_ball.vy = fabs(g_ball.vy) * 0.5; }
    g_ball.rot += g_ball.vx * dt / r;

    /* питомцы бегут к мячику и пинают его */
    for (int i = 0; i < g_petN; i++) {
        PetInst *p = g_pets[i];
        if (p->sleeping || p->fsHidden || p->pet.dragging || p->pet.paused || p->pet.talk ||
            p->patting || p->eatUntil > g_now || !p->pet.onGround || p->pet.stun > 0) continue;
        double dx = g_ball.x - p->pet.x, sz = p->cfg.size;
        if (fabs(dx) > sz * 0.32) {
            p->pet.mode = MODE_WALK;
            p->pet.dir = dx > 0 ? 1 : -1;
            p->pet.modeTimer = 0.4;
        } else if (floorY - g_ball.y < sz * 0.6 && g_now - g_ball.kickAt > 0.35) {
            int d = fabs(dx) > 2 ? (dx > 0 ? 1 : -1) : (p->pet.facing ? p->pet.facing : 1);
            g_ball.vx = d * (420 + frand() * 380);
            g_ball.vy = -(300 + frand() * 500);
            g_ball.kickAt = g_now;
            p->pet.facing = d;
            p->pet.mode = MODE_IDLE;
            p->pet.modeTimer = 0.3;
            if (frand() < 0.25) p->pet.crouch = 0.1;
            if (!p->bubbleOn && frand() < 0.12) {
                PetInst *sv = P;
                P = p;
                phrase_show(T(S_PH_KICK));
                phrase_next_timer();
                P_restore(sv);
            }
        }
    }

    /* рисуем: красный мяч с белой полосой, которая крутится, и бликом */
    int pad = (int)(r * 2 + 6);
    if (!lsurf_reserve(&g_ball.surf, pad, pad)) return;
    Bitmap32 b = lsurf_bitmap(&g_ball.surf);
    double c = pad / 2.0;
    fill_circle(&b, c, c, r, 232, 72, 80, 1.0);
    double ux = cos(g_ball.rot), uy = sin(g_ball.rot);
    for (int k = -4; k <= 4; k++) {
        double off = k * r / 5.0;
        double px2 = c + ux * off, py2 = c + uy * off;
        if (hypot(px2 - c, py2 - c) < r - r * 0.16) fill_circle(&b, px2, py2, r * 0.16, 255, 255, 255, 1.0);
    }
    fill_circle(&b, c - r * 0.35, c - r * 0.38, r * 0.28, 255, 255, 255, 0.35);
    int alpha = life > 59.5 ? (int)(255 * (60.0 - life) / 0.5) : 255;
    lsurf_upload(&g_ball.surf, g_ball.hwnd, (int)(g_ball.x - c), (int)(g_ball.y - c), alpha);
}

static void handle_command(int id)
{
    switch (id) {
    case IDM_PHOTO:    image_load_dialog(); break;
    case IDM_SETTINGS: settings_open(TAB_PET); break;
    case IDM_MYPETS:   settings_open(TAB_PETS); break;
    case IDM_WORDS:    open_words(); break;
    case IDM_SAY:      phrase_random(); break;
    case IDM_REMIND:   remind_open(); break;
    case IDM_BALL:     ball_throw(); break;
    case IDM_FEED: {
        /* открывается окно выбора печеньки; если не открылось — запасная реакция */
        if (!ckpk_open()) {
            POINT pt;
            GetCursorPos(&pt);
            if (!cookie_launch(P, pt, 2)) {
                P->hunger = 0;
                phrase_show(T(S_PH_FED));
                phrase_next_timer();
                pet_jump();
            }
        }
        break;
    }
    case IDM_FEED1: case IDM_FEED2: case IDM_FEED3:
    case IDM_FEED4: case IDM_FEED5: case IDM_FEED6: {
        int type = (int)id - IDM_FEED1;
        POINT pt;
        GetCursorPos(&pt);
        if (!cookie_launch(P, pt, type)) {
            P->hunger = 0;
            phrase_show(T(S_PH_FED));
            phrase_next_timer();
            pet_jump();
        }
        break;
    }
    case IDM_PAUSE:    g_pet.paused = !g_pet.paused; break;
    case IDM_NEWPET: {
        /* новенький появляется, и сразу открываются его настройки: имя, характер, фото */
        PetInst *np = pet_add_new();
        if (np) { P = np; settings_open(TAB_PET); }
        break;
    }
    case IDM_REMOVE:   pet_remove(P); break;
    case IDM_EXIT:     DestroyWindow(g_host); break;
    }
}

/* ------------------------------------------------------------------ */
/*  Реакции на действия: громкость и долгое отсутствие за компьютером   */
/* ------------------------------------------------------------------ */

static const CLSID kCLSID_MMDeviceEnumerator =
    { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const IID kIID_IMMDeviceEnumerator =
    { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const IID kIID_IAudioEndpointVolume =
    { 0x5CDF2C82, 0x841E, 0x4546, { 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A } };

static IAudioEndpointVolume *g_endpointVol;

/* системная громкость, 0..100. 0 — узнать не удалось */
static int vol_current(int *out)
{
    if (!g_endpointVol) {
        IMMDeviceEnumerator *en = NULL;
        if (FAILED(CoCreateInstance(&kCLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER,
                                    &kIID_IMMDeviceEnumerator, (void **)&en)) || !en) return 0;
        IMMDevice *dev = NULL;
        if (SUCCEEDED(en->lpVtbl->GetDefaultAudioEndpoint(en, eRender, eConsole, &dev)) && dev) {
            dev->lpVtbl->Activate(dev, &kIID_IAudioEndpointVolume, CLSCTX_INPROC_SERVER, NULL,
                                  (void **)&g_endpointVol);
            dev->lpVtbl->Release(dev);
        }
        en->lpVtbl->Release(en);
    }
    if (!g_endpointVol) return 0;
    float v = 0;
    if (FAILED(g_endpointVol->lpVtbl->GetMasterVolumeLevelScalar(g_endpointVol, &v))) return 0;
    *out = (int)(clampd(v, 0.0, 1.0) * 100.0 + 0.5);
    return 1;
}

/* фразу скажет питомец, который ближе всех к курсору */
static void react_say(const wchar_t *text)
{
    POINT c;
    PetInst *best = NULL;
    double bd = 1e18;
    if (GetCursorPos(&c)) {
        for (int i = 0; i < g_petN; i++) {
            PetInst *p = g_pets[i];
            if (!p->hwnd || p->fsHidden || p->bubbleOn || pet_busy(p)) continue;
            double d = hypot(p->pet.x - c.x, p->pet.y - c.y);
            if (d < bd) { bd = d; best = p; }
        }
    }
    if (!best)
        for (int i = 0; i < g_petN; i++) {
            PetInst *p = g_pets[i];
            if (p->hwnd && !p->fsHidden && !p->bubbleOn && !pet_busy(p)) { best = p; break; }
        }
    if (!best) return;
    PetInst *sv = P;
    P = best;
    phrase_show(text);
    best->nextPhrase = fmax(best->nextPhrase, 9.0);
    P_restore(sv);
}

static double g_volCheckAt = 0, g_volSaidAt = -1e9, g_awaySaidAt = -1e9;
static int    g_vol = 0, g_volValid = 0, g_awayMode = 0;

static void react_update(void)
{
    /* громкость: скажет раз, потом молчит 9 с, чтобы не долбить при перетаскивании ползунка */
    if (g_now >= g_volCheckAt) {
        g_volCheckAt = g_now + 0.4;
        int v;
        if (vol_current(&v)) {
            if (g_volValid && v != g_vol && g_now - g_volSaidAt > 9) {
                react_say(T(v > g_vol ? S_PH_VOL_UP : S_PH_VOL_DOWN));
                g_volSaidAt = g_now;
            }
            g_vol = v;
            g_volValid = 1;
        }
    }
    /* отошёл от компьютера / вернулся */
    LASTINPUTINFO li;
    li.cbSize = sizeof(li);
    if (GetLastInputInfo(&li)) {
        int sec = (int)((GetTickCount() - li.dwTime) / 1000);
        if (!g_awayMode && sec > 120) {
            g_awayMode = 1;
            if (g_now - g_awaySaidAt > 30) { react_say(T(S_PH_AWAY)); g_awaySaidAt = g_now; }
        } else if (g_awayMode) {
            if (sec <= 30) {
                g_awayMode = 0;
                if (g_now - g_awaySaidAt > 4) { react_say(T(S_PH_BACK)); g_awaySaidAt = g_now; }
            } else if (g_now - g_awaySaidAt > 120) {
                react_say(T(S_PH_AWAY));
                g_awaySaidAt = g_now;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Тик                                                                */
/* ------------------------------------------------------------------ */

/* Курсор: стоящий питомец поворачивается к мышке, а если резко
   махнуть мышкой прямо у него перед носом — пугается и отпрыгивает. */
static void pet_cursor(double dt)
{
    POINT c;
    if (!GetCursorPos(&c) || dt <= 0) return;
    double vx = (c.x - P->curX) / dt, vy = (c.y - P->curY) / dt;
    int fresh = P->curX != 0 || P->curY != 0;
    P->curX = c.x;
    P->curY = c.y;
    if (!fresh || !g_pet.onGround || g_pet.dragging || g_pet.paused || g_pet.talk || g_pet.stun > 0 || P->sleeping) return;
    double dx = c.x - g_pet.x, dy = c.y - g_pet.y;
    double dist = hypot(dx, dy), sz = g_cfg.size;
    if (dist < sz * 0.9 && hypot(vx, vy) > 2600 && g_now - P->scareAt > 4.0) {
        P->scareAt = g_now;
        P->patStart = -1;
        P->patting = 0;
        int away = dx > 0 ? -1 : 1;
        g_pet.dir = away;
        g_pet.facing = away;
        g_pet.vy = -sqrt(2.0 * g_cfg.gravity * fmax(g_cfg.jump * 0.6, 40.0));
        g_pet.vx = away * fmax(g_cfg.speed * 2.0, 220.0);
        g_pet.onGround = 0;
        g_pet.sqVel += 5.0;
        if (!g_bubbleOn && frand() < 0.5) { phrase_show(T(S_PH_SCARED)); phrase_next_timer(); }
        return;
    }
    if (g_pet.mode == MODE_IDLE && fabs(dx) > sz * 0.25 && fabs(dx) < 420 && dy > -sz * 3 && dy < sz)
        g_pet.facing = dx > 0 ? 1 : -1;

    /* гладенье: курсор стоит на питомце больше секунды — он жмурится и мурлычет */
    {
        double hw2 = (g_scaled.px ? g_scaled.w : g_cfg.size) * 0.5;
        double hh2 = (g_scaled.px ? g_scaled.h : g_cfg.size) * 0.5;
        int over = fabs(dx) < hw2 && fabs(dy) < hh2;
        double cv = hypot(vx, vy);
        if (P->patting) {
            if (!over || cv > 2200) { P->patting = 0; P->patStart = -1; }   /* руку убрали */
            return;
        }
        if (over && cv < 700 && g_pet.stun <= 0) {
            if (P->patStart < 0) P->patStart = g_now;
            else if (g_now - P->patStart >= 1.1 && g_now - P->patAt > 4.0) {
                P->patting = 1;
                P->patEnd = g_now + 1.6;
                P->patAt = g_now;
                P->heartsAt = g_now + 0.1;
                g_pet.facing = dx > 0 ? 1 : -1;
                if (!g_bubbleOn && frand() < 0.8) {
                    phrase_show(T(frand() < 0.5 ? S_PH_PAT : S_PH_PAT2));
                    g_nextPhrase = fmax(g_nextPhrase, 8.0);
                }
            }
        } else {
            P->patStart = -1;
        }
    }
}

static void pet_sleep_update(void)
{
    int ns = night_state();
    int want = ns == 2 && g_now > P->wakeUntil && g_pet.onGround && !g_pet.dragging && !g_pet.talk;
    if (want == P->sleeping || (!want && ns == 2)) return;   /* ночью не будим сами — только клик */
    P->sleeping = want;
    if (want) {
        g_pet.mode = MODE_IDLE;
        phrase_show(T(S_PH_ZZZ));
    } else {
        phrase_show(T(S_PH_MORNING));
        pet_jump();
    }
    phrase_next_timer();
}

static void pet_update(double dt)
{
    pet_sleep_update();
    if (P->patting && g_now >= P->patEnd) P->patting = 0;
    if (g_bubbleOn) {
        if (g_bubbleHideAt < 0 && g_now >= g_bubbleEnd) g_bubbleHideAt = g_now;
        if (g_bubbleHideAt >= 0 && g_now - g_bubbleHideAt > 0.21) g_bubbleOn = 0;
    }
    if (!g_pet.paused || g_pet.dragging) {
        if (!g_pet.paused && !g_pet.talk) {
            g_nextPhrase -= dt;
            if (g_nextPhrase <= 0 && !g_pet.dragging) phrase_random();
        }
        int steps = (int)ceil(dt / 0.006);
        if (steps < 1) steps = 1;
        for (int i = 0; i < steps; i++) physics_step(dt / steps);
    }
    P->hunger = fmin(1.0, P->hunger + dt / 10800.0);   /* проголодается часа за три */
    pet_cursor(dt);
}

/* Монитор, который целиком занят окном на переднем плане (F11 в браузере,
   игра, видео на весь экран). NULL — такого нет. Рабочий стол и панель
   задач не считаются, наши окна тоже. */
static HMONITOR fullscreen_monitor(void)
{
    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) return NULL;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return NULL;
    wchar_t cls[64];
    GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") ||
        !wcscmp(cls, L"Shell_SecondaryTrayWnd") || !wcscmp(cls, L"Windows.UI.Core.CoreWindow"))
        return NULL;
    RECT r;
    if (!GetWindowRect(fg, &r)) return NULL;
    HMONITOR m = MonitorFromWindow(fg, MONITOR_DEFAULTTONULL);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!m || !GetMonitorInfoW(m, &mi)) return NULL;
    /* развёрнутое обычное окно не дотягивает до низа (там панель задач),
       а полноэкранное накрывает монитор целиком */
    if (r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
        r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom)
        return m;
    return NULL;
}

static HMONITOR g_fsMon = NULL;
static double   g_fsCheckAt = 0;

static void fullscreen_update(void)
{
    if (g_now >= g_fsCheckAt) {
        g_fsCheckAt = g_now + 0.4;
        g_fsMon = g_fsHide ? fullscreen_monitor() : NULL;
    }
    for (int i = 0; i < g_petN; i++) {
        PetInst *p = g_pets[i];
        if (!p->hwnd) continue;
        POINT pt = { (LONG)p->pet.x, (LONG)p->pet.y - 2 };
        int hide = g_fsMon && !p->pet.dragging && MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST) == g_fsMon;
        if (hide == p->fsHidden) continue;
        p->fsHidden = hide;
        if (hide) ShowWindow(p->hwnd, SW_HIDE);
        else {
            ShowWindow(p->hwnd, SW_SHOWNOACTIVATE);
            if (p->cfg.topmost)
                SetWindowPos(p->hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            p->forceDraw = 1;
        }
    }
}

static void tick(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    double dt = (double)(t.QuadPart - g_lastTick.QuadPart) / (double)g_qpcFreq.QuadPart;
    g_lastTick = t;
    if (dt < 0) dt = 0;
    if (dt > 0.05) dt = 0.05;
    g_now += dt;

    mons_refresh(0);
    PetInst *sv = P;
    for (int i = 0; i < g_petN; i++) {
        P = g_pets[i];
        pet_update(dt);
    }
    pets_collide(dt);
    cookie_tick();
    ball_tick(dt);
    remind_update();
    react_update();
    fullscreen_update();
    for (int i = 0; i < g_petN; i++) {
        P = g_pets[i];
        if (!P->fsHidden) pet_refresh();      /* спрятанных не рисуем — процессор отдыхает */
    }
    talk_update();
    P_restore(sv);
}

/* ------------------------------------------------------------------ */
/*  Окно питомца                                                       */
/* ------------------------------------------------------------------ */

static void drag_sample(void)
{
    POINT p;
    GetCursorPos(&p);
    DragSample *s = &g_ds[g_dsI];
    s->x = p.x;
    s->y = p.y;
    s->t = now_sec();
    g_dsI = (g_dsI + 1) % 32;
    if (g_dsN < 32) g_dsN++;
}

static void drag_velocity(double *vx, double *vy)
{
    *vx = *vy = 0;
    if (g_dsN < 2) return;
    double now = now_sec();
    int last = (g_dsI + 31) % 32;
    if (now - g_ds[last].t > 0.07) return;
    int oldest = last;
    for (int k = 1; k < g_dsN; k++) {
        int i = (last - k + 32) % 32;
        if (now - g_ds[i].t > 0.09) break;
        oldest = i;
    }
    double dtt = g_ds[last].t - g_ds[oldest].t;
    if (dtt < 0.008) return;
    *vx = (g_ds[last].x - g_ds[oldest].x) / dtt;
    *vy = (g_ds[last].y - g_ds[oldest].y) / dtt;
}

static LRESULT pet_proc_inner(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_LBUTTONDOWN:
        if (g_menu) menu_close(0);
        g_dragActive = 1;
        g_dragMoved = 0;
        g_dsN = 0;
        g_dsI = 0;
        g_dragVX = 0;
        GetCursorPos(&g_dragPt);
        g_dragDX = (double)g_dragPt.x - g_pet.x;
        g_dragDY = (double)g_dragPt.y - g_pet.y;
        drag_sample();
        SetCapture(hwnd);
        return 0;

    case WM_MOUSEMOVE:
        if (g_dragActive && GetCapture() == hwnd) {
            POINT p;
            GetCursorPos(&p);
            if (abs(p.x - g_dragPt.x) > 4 || abs(p.y - g_dragPt.y) > 4) g_dragMoved = 1;
            if (g_dragMoved) {
                drag_sample();
                double vx, vy;
                drag_velocity(&vx, &vy);
                g_dragVX += (vx - g_dragVX) * 0.5;
                g_pet.x = p.x - g_dragDX;
                g_pet.y = p.y - g_dragDY;
                g_pet.onGround = 0;
                g_pet.vx = g_pet.vy = 0;
                g_pet.crouch = 0;
                g_pet.bob = 0;
                g_pet.dragging = 1;
            }
        }
        return 0;

    case WM_LBUTTONUP:
        if (g_dragActive) {
            ReleaseCapture();
            g_dragActive = 0;
            if (!g_dragMoved) {
                g_pet.dragging = 0;
                if (g_pet.onGround) {
                    pet_jump();
                    g_pet.sqVel -= 2.0;
                } else {
                    g_pet.vy = fmax(g_pet.vy - 420.0, -2200.0);
                    g_pet.angVel += (frand() - 0.5) * 6.0;
                }
                if (frand() < 0.4) phrase_random();
            } else {
                drag_sample();
                double vx, vy;
                drag_velocity(&vx, &vy);
                g_pet.dragging = 0;
                g_pet.vx = clampd(vx, -4500.0, 4500.0);
                g_pet.vy = clampd(vy, -4500.0, 4500.0);
                g_pet.onGround = 0;
                double hw, hh;
                pet_half(&hw, &hh);
                double rx = g_dragDX, ry = g_dragDY;
                double inertia = (hw * hw + hh * hh) / 3.0 + rx * rx + ry * ry;
                double w = (rx * g_pet.vy - ry * g_pet.vx) / fmax(inertia, 100.0);
                g_pet.angVel = clampd(g_pet.angVel + w * 0.9, -28.0, 28.0);
                if (hypot(g_pet.vx, g_pet.vy) > 900.0 && frand() < 0.6)
                    phrase_from(kLang[g_lang].thrown, kLang[g_lang].nThrown);
            }
        }
        return 0;

    case WM_RBUTTONUP: {
        POINT pt;
        GetCursorPos(&pt);
        menu_open(pt.x, pt.y);
        return 0;
    }

    case WM_APP_CMD:
        handle_command((int)wp);
        return 0;

    case WM_DROPFILES: {
        HDROP hd = (HDROP)wp;
        wchar_t f[MAX_PATH];
        if (DragQueryFileW(hd, 0, f, MAX_PATH)) image_apply_path(f);
        DragFinish(hd);
        return 0;
    }

    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK pet_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
    }
    PetInst *t = (PetInst *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (!pet_valid(t)) return DefWindowProcW(hwnd, msg, wp, lp);
    PetInst *sv = P;
    P = t;
    LRESULT r = pet_proc_inner(hwnd, msg, wp, lp);
    P_restore(sv);
    return r;
}

/* скрытое окно-хозяин: один таймер на всех, системные сообщения, команды меню */
static LRESULT CALLBACK host_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_TICK) tick();
        return 0;

    case WM_APP_CMD: {
        PetInst *t = (PetInst *)lp;
        if (!pet_valid(t)) t = g_petN ? g_pets[0] : NULL;
        if (!t) return 0;
        PetInst *sv = P;
        P = t;
        handle_command((int)wp);
        P_restore(sv);
        return 0;
    }

    case WM_SETTINGCHANGE:
    case WM_DISPLAYCHANGE: {
        mons_refresh(1);
        PetInst *sv = P;
        for (int i = 0; i < g_petN; i++) {
            P = g_pets[i];
            theme_refresh();
            g_appliedTopmost = -1;
            config_apply();
        }
        P_restore(sv);
        ui_kick();
        return 0;
    }

    case WM_DESTROY:
        cookie_cancel();
        ckpk_cancel();
        if (g_settings) DestroyWindow(g_settings);
        if (g_menu) DestroyWindow(g_menu);
        for (int i = 0; i < g_petN; i++)
            if (g_pets[i]->hwnd) { DestroyWindow(g_pets[i]->hwnd); g_pets[i]->hwnd = NULL; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ */
/*  DPI                                                                */
/* ------------------------------------------------------------------ */

static void enable_dpi_awareness(void)
{
    HMODULE u = GetModuleHandleW(L"user32.dll");
    if (u) {
        typedef BOOL (WINAPI *SetCtxFn)(HANDLE);
        SetCtxFn f = (SetCtxFn)(void *)GetProcAddress(u, "SetProcessDpiAwarenessContext");
        if (f && f((HANDLE)(INT_PTR)-4)) return;
        typedef BOOL (WINAPI *SetAwareFn)(void);
        SetAwareFn g = (SetAwareFn)(void *)GetProcAddress(u, "SetProcessDPIAware");
        if (g) g();
    }
}

/* ------------------------------------------------------------------ */
/*  Отладка: сохранение премультиплицированной поверхности в BMP       */
/* ------------------------------------------------------------------ */

/* WIC-энкодер PNG: поверхность премультиплицирована — в PNG пишем прямой альфа */
static int save_bmp(const wchar_t *path, const uint32_t *px, int w, int h);
static int preview_save(const wchar_t *path, const uint32_t *px, int w, int h);
static int save_png(const wchar_t *path, const uint32_t *pm, int w, int h)
{
    IWICImagingFactory *fac = NULL;
    IWICStream *st = NULL;
    IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *frm = NULL;
    GUID fmt = GUID_WICPixelFormat32bppBGRA;
    uint32_t *px = (uint32_t *)malloc((size_t)w * h * 4);
    int ok = 0;
    if (!px) return 0;
    for (size_t i = 0; i < (size_t)w * h; i++) {
        uint32_t p = pm[i];
        uint32_t a = p >> 24;
        if (!a) { px[i] = 0; continue; }
        if (a == 255) { px[i] = p; continue; }
        uint32_t r = (((p >> 16) & 255) * 255 / a) + 0.5;
        uint32_t g = (((p >> 8) & 255) * 255 / a) + 0.5;
        uint32_t b = ((p & 255) * 255 / a) + 0.5;
        px[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory, (void **)&fac)) || !fac) { free(px); return 0; }
    if (SUCCEEDED(fac->lpVtbl->CreateStream(fac, &st)) && st &&
        SUCCEEDED(st->lpVtbl->InitializeFromFilename(st, path, GENERIC_WRITE)) &&
        SUCCEEDED(fac->lpVtbl->CreateEncoder(fac, &GUID_ContainerFormatPng, NULL, &enc)) &&
        SUCCEEDED(enc->lpVtbl->Initialize(enc, (IStream *)st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->lpVtbl->CreateNewFrame(enc, &frm, NULL)) &&
        SUCCEEDED(frm->lpVtbl->Initialize(frm, NULL)) &&
        SUCCEEDED(frm->lpVtbl->SetSize(frm, (UINT)w, (UINT)h)) &&
        SUCCEEDED(frm->lpVtbl->SetPixelFormat(frm, &fmt)) &&
        SUCCEEDED(frm->lpVtbl->WritePixels(frm, (UINT)h, (UINT)w * 4, (UINT)w * h * 4, (BYTE *)px)) &&
        SUCCEEDED(frm->lpVtbl->Commit(frm)) &&
        SUCCEEDED(enc->lpVtbl->Commit(enc)))
        ok = 1;
    if (frm) frm->lpVtbl->Release(frm);
    if (enc) enc->lpVtbl->Release(enc);
    if (st) st->lpVtbl->Release(st);
    if (fac) fac->lpVtbl->Release(fac);
    free(px);
    return ok;
}

/* .png — прозрачный PNG; иначе BMP с серой подложкой (старое поведение) */
static int preview_save(const wchar_t *path, const uint32_t *px, int w, int h)
{
    size_t n = wcslen(path);
    if (n > 4 && !_wcsicmp(path + n - 4, L".png")) return save_png(path, px, w, h);
    return save_bmp(path, px, w, h);
}

static int save_bmp(const wchar_t *path, const uint32_t *px, int w, int h)
{
    if (!px || w < 1 || h < 1) return 0;
    int rowBytes = w * 4;
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    ZeroMemory(&fh, sizeof(fh));
    ZeroMemory(&ih, sizeof(ih));
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize = fh.bfOffBits + (DWORD)rowBytes * h;
    ih.biSize = sizeof(ih);
    ih.biWidth = w;
    ih.biHeight = -h;
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    ih.biCompression = BI_RGB;
    ih.biSizeImage = (DWORD)rowBytes * h;
    FILE *f = NULL;
    if (_wfopen_s(&f, path, L"wb") != 0 || !f) return 0;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    unsigned char *row = (unsigned char *)malloc((size_t)rowBytes);
    if (!row) { fclose(f); return 0; }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t p = px[(size_t)y * w + x];
            uint32_t ia = 255 - (p >> 24);
            row[x * 4 + 0] = (unsigned char)clampi((int)(p & 255) + (int)(72 * ia / 255), 0, 255);
            row[x * 4 + 1] = (unsigned char)clampi((int)((p >> 8) & 255) + (int)(64 * ia / 255), 0, 255);
            row[x * 4 + 2] = (unsigned char)clampi((int)((p >> 16) & 255) + (int)(62 * ia / 255), 0, 255);
            row[x * 4 + 3] = 0xFF;
        }
        fwrite(row, 1, (size_t)rowBytes, f);
    }
    free(row);
    fclose(f);
    return 1;
}

/* ------------------------------------------------------------------ */
/*  Точка входа                                                        */
/* ------------------------------------------------------------------ */

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmdLine, int nShow)
{
    (void)hPrev; (void)cmdLine; (void)nShow;
    g_inst = hInst;

    int previewMode = 0, openSettings = 0, openMenu = 0, multi = 0, throwTest = 0, talkTest = 0, feedTest = 0;
    int openTab = TAB_PET, langOverride = -1;
    wchar_t previewPath[MAX_PATH];
    previewPath[0] = 0;
    {
        int argc = 0;
        LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv) {
            for (int i = 1; i < argc; i++) {
                if (!wcscmp(argv[i], L"--preview") && i + 1 < argc) {
                    previewMode = 1;
                    wcsncpy(previewPath, argv[i + 1], MAX_PATH - 1);
                    previewPath[MAX_PATH - 1] = 0;
                } else if (!wcscmp(argv[i], L"--settings")) openSettings = 1;
                else if (!wcscmp(argv[i], L"--menu")) openMenu = 1;
                else if (!wcscmp(argv[i], L"--multi")) multi = 1;
                else if (!wcscmp(argv[i], L"--throw")) throwTest = 1;
                else if (!wcscmp(argv[i], L"--talktest")) { talkTest = 1; multi = 1; g_noSave = 1; }
                else if (!wcscmp(argv[i], L"--feedtest")) { feedTest = 1; multi = 1; g_noSave = 1; }
                else if (!wcscmp(argv[i], L"--tab") && i + 1 < argc) { openTab = clampi(_wtoi(argv[++i]), 0, TAB_N - 1); openSettings = 1; }
                else if (!wcscmp(argv[i], L"--lang") && i + 1 < argc) {
                    i++;
                    for (int k = 0; k < LANG_N; k++) if (!_wcsicmp(argv[i], kLang[k].code)) langOverride = k;
                }
            }
            LocalFree(argv);
        }
    }

    HANDLE mutex = NULL;
    if (!previewMode && !multi) {
        mutex = CreateMutexW(NULL, TRUE, L"MiniPets_SingleInstance");
        if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND other = FindWindowW(L"MiniPetsHost", NULL);
            if (other) PostMessageW(other, WM_APP_CMD, IDM_SETTINGS, 0);
            CloseHandle(mutex);
            return 0;
        }
    }

    enable_dpi_awareness();
    QueryPerformanceFrequency(&g_qpcFreq);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    {
        HDC sdc = GetDC(NULL);
        g_uiDpi = GetDeviceCaps(sdc, LOGPIXELSX);
        ReleaseDC(NULL, sdc);
        if (g_uiDpi < 96) g_uiDpi = 96;
    }
    g_textDC = CreateCompatibleDC(NULL);

    g_seed = (int)(GetTickCount64() ^ (unsigned)time(NULL));
    if (!g_seed) g_seed = 12345;

    paths_init();
    ini_ensure_unicode();
    int wantPets = app_load();
    if (langOverride >= 0) g_lang = langOverride;
    lang_paths();
    fonts_pick(g_fontWant);
    words_load();
    dialogs_load();
    mons_refresh(1);

    int pm = mon_at(0, 0);
    for (int i = 0; i < g_monN; i++)
        if (g_mons[i].mon.left == 0 && g_mons[i].mon.top == 0) pm = i;
    RECT wa0 = g_mons[pm].work;

    for (int i = 0; i < wantPets; i++) {
        PetInst *p = pet_alloc(i);
        if (!p) break;
        g_pets[g_petN++] = p;
        P = p;
        config_load();
        image_apply_current(NULL);       /* заодно строит палитру из фото */
        ensure_scaled();
        double span = g_cfg.size + 90.0;
        double x = (wa0.left + wa0.right) / 2.0 + (i - (wantPets - 1) / 2.0) * span;
        x = clampd(x, wa0.left + g_scaled.w, wa0.right - g_scaled.w);
        pet_place(x, wa0.bottom - g_scaled.h / 2.0, 1);
        g_nextPhrase = 3.0 + frand() * 4.0 + i * 2.5;
    }
    if (!g_petN) { CoUninitialize(); return 1; }
    P = g_pets[0];

    if (previewMode) {
        /* рисуем в DIB без окна */
        text_expand(g_bubbleText, 512, T(S_PH_PREVIEW));
        bubble_prepare();
        g_bubbleOn = 1;
        g_now = 10.0;
        g_bubbleShownAt = 0.0;
        g_bubbleEnd = 100.0;
        bubble_build(0);
        double diag = hypot(g_spritePM.w, g_spritePM.h) * 1.32 + 6;
        int SWd = (int)ceil(diag);
        int W = imax(SWd, g_bubPM.w + 4), H = SWd + (int)ceil(g_bubPivY) + S(4);
        lsurf_reserve(&g_petSurf, W, H);
        double ex, ey;
        pet_extents(&ex, &ey);
        int cx0 = W / 2, cy0 = H - SWd / 2;
        double tipY = cy0 - ey - S(4);
        blit_pm(g_petSurf.bits, W, H, &g_bubPM, g_bubPivX, g_bubPivY, cx0, tipY, 0, 1, 1, 256);
        bubble_draw_text(g_petSurf.bits, W, H, (int)floor(cx0 - g_bubPivX + g_bubTextX + 0.5),
                         (int)floor(tipY - g_bubPivY + g_bubTextY + 0.5), 1.0);
        blit_pm(g_petSurf.bits, W, H, &g_spritePM, g_spritePM.w * 0.5, g_spritePM.h * 0.5, cx0, cy0, 0, 1, 1, 256);
        int ok = preview_save(previewPath, g_petSurf.bits, W, H);
        for (int i = 0; i < g_petN; i++) pet_free(g_pets[i]);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = pet_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"MiniPetsPet";
    wc.hCursor = LoadCursorW(NULL, IDC_HAND);
    RegisterClassW(&wc);
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = host_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"MiniPetsHost";
    RegisterClassW(&wc);

    g_host = CreateWindowExW(WS_EX_TOOLWINDOW, L"MiniPetsHost", APP_TITLE, WS_POPUP,
                             0, 0, 0, 0, NULL, NULL, hInst, NULL);
    if (!g_host) {
        MessageBoxW(NULL, T(S_ERR_WINDOW), APP_TITLE, MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    if (talkTest) {
        /* отладка: второй питомец рядом и разговор сразу */
        if (g_petN < 2) {
            PetInst *p = pet_alloc(g_petN);
            if (p) {
                g_pets[g_petN++] = p;
                P = p;
                g_cfg = g_pets[0]->cfg;
                image_apply_current(NULL);
                ensure_scaled();
                pet_place(g_pets[0]->pet.x + g_cfg.size + 160, wa0.bottom - g_scaled.h / 2.0, 1);
            }
        }
        for (int i = 0; i < g_petN; i++) g_pets[i]->nextPhrase = 100.0;
        g_talkNext = 0.3;
    }

    for (int i = 0; i < g_petN; i++) {
        P = g_pets[i];
        if (g_srcIsBlob && i == 0 && !talkTest) {
            phrase_show(T(S_PH_FIRST));
            g_bubbleEnd = g_now + 9.0;
        }
        pet_create_window(P);
    }
    P = g_pets[0];

    /* без timeBeginPeriod(1): обычные ~15.6 мс таймера хватает на 60 кадров
       и не заставляют всю систему тратить больше энергии */
    QueryPerformanceCounter(&g_lastTick);
    SetTimer(g_host, TIMER_TICK, TICK_MS, NULL);

    if (throwTest) {
        g_pet.onGround = 0;
        g_pet.y -= 400;
        g_pet.vx = 2600;
        g_pet.vy = -1500;
        g_pet.angVel = 14;
    }
    if (feedTest) {
        POINT pt;
        pt.x = (LONG)(g_pet.x + g_cfg.size * 2.2);
        pt.y = (LONG)(g_pet.y - g_cfg.size * 1.6);
        cookie_launch(P, pt, 2);           /* шоколадная для теста */
    }
    if (openSettings) settings_open(openTab);
    if (openMenu) {
        int m = mon_at(g_pet.x, g_pet.y);
        menu_open((g_mons[m].work.left + g_mons[m].work.right) / 2, g_mons[m].work.bottom - S(200));
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    for (int i = 0; i < g_petN; i++) pet_free(g_pets[i]);
    g_petN = 0;
    words_free();
    dialogs_free();
    if (g_textDC) DeleteDC(g_textDC);
    CoUninitialize();
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return 0;
}

