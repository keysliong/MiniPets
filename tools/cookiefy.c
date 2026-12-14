/*
 *  cookiefy.c — удаляет светлый (белый) фон у картинки и обрезает по объекту.
 *
 *  Заливка от границ: BFS ото всех пограничных пикселей, «близких к белому» —
 *  снимается только фон, связанный с краем, а белая глазурь внутри объекта
 *  остаётся. Краевые пиксели становятся полупрозрачными (убирает белую кайму JPEG).
 *
 *  Использование:  cookiefy.exe <in.jpg/png> <out.png> [tolerance=40]
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#include <objidl.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>

static int load_file(const wchar_t *path, uint32_t **out, int *ow, int *oh)
{
    IWICImagingFactory *fac = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frm = NULL;
    IWICFormatConverter *conv = NULL;
    uint32_t *px = NULL;
    UINT w = 0, h = 0;
    int ok = 0;

    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory, (void **)&fac)) || !fac) return 0;
    if (SUCCEEDED(fac->lpVtbl->CreateDecoderFromFilename(fac, path, NULL, GENERIC_READ,
                                                         WICDecodeMetadataCacheOnDemand, &dec))) {
        if (SUCCEEDED(dec->lpVtbl->GetFrame(dec, 0, &frm))) {
            if (SUCCEEDED(fac->lpVtbl->CreateFormatConverter(fac, &conv))) {
                if (SUCCEEDED(conv->lpVtbl->Initialize(conv, (IWICBitmapSource *)frm, &GUID_WICPixelFormat32bppBGRA,
                                                       WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom)) &&
                    SUCCEEDED(conv->lpVtbl->GetSize(conv, &w, &h)) && w && h && w <= 8000 && h <= 8000) {
                    px = (uint32_t *)malloc((size_t)w * h * 4);
                    if (px) {
                        if (SUCCEEDED(conv->lpVtbl->CopyPixels(conv, NULL, w * 4, w * h * 4, (BYTE *)px))) {
                            *out = px;
                            *ow = (int)w;
                            *oh = (int)h;
                            ok = 1;
                        } else free(px);
                    }
                }
                conv->lpVtbl->Release(conv);
            }
            frm->lpVtbl->Release(frm);
        }
        dec->lpVtbl->Release(dec);
    }
    fac->lpVtbl->Release(fac);
    return ok;
}

static int save_png(const wchar_t *path, const uint32_t *px, int w, int h)
{
    IWICImagingFactory *fac = NULL;
    IWICStream *st = NULL;
    IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *frm = NULL;
    GUID fmt = GUID_WICPixelFormat32bppBGRA;
    int ok = 0;

    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory, (void **)&fac)) || !fac) return 0;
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
    return ok;
}

#define WHITE_DIST2(r, g, b) (int)(255 - (r)) * (255 - (r)) + (int)(255 - (g)) * (255 - (g)) + (int)(255 - (b)) * (255 - (b))

int wmain(int argc, wchar_t **argv)
{
    if (argc < 3) { wprintf(L"usage: cookiefy <in> <out.png> [tol]\n"); return 2; }
    int tol = argc > 3 ? _wtoi(argv[3]) : 40;
    if (tol < 4) tol = 4;
    int tol2 = tol * tol * 3;

    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;

    uint32_t *px = NULL;
    int w = 0, h = 0;
    if (!load_file(argv[1], &px, &w, &h)) { wprintf(L"cannot load %ls\n", argv[1]); CoUninitialize(); return 1; }
    size_t n = (size_t)w * h;

    unsigned char *mask = (unsigned char *)calloc(n, 1);      /* 1 = фон */
    int *queue = (int *)malloc(sizeof(int) * n);
    unsigned char *alpha = (unsigned char *)malloc(n);        /* итоговое альфа */
    if (!mask || !queue || !alpha) { wprintf(L"out of memory\n"); return 1; }

    /* семена: пограничные пиксели, близкие к белому */
    int head = 0, tail = 0;
    for (int x = 0; x < w; x++) {
        int top = x;
        int bot = (int)((size_t)(h - 1) * w + x);
        uint32_t p = px[top], q = px[bot];
        if (!mask[top] && WHITE_DIST2((p >> 16) & 255, (p >> 8) & 255, p & 255) <= tol2) { mask[top] = 1; queue[tail++] = top; }
        if (!mask[bot] && WHITE_DIST2((q >> 16) & 255, (q >> 8) & 255, q & 255) <= tol2) { mask[bot] = 1; queue[tail++] = bot; }
    }
    for (int y = 0; y < h; y++) {
        int lf = (int)((size_t)y * w);
        int rt = (int)((size_t)y * w + w - 1);
        uint32_t p = px[lf], q = px[rt];
        if (!mask[lf] && WHITE_DIST2((p >> 16) & 255, (p >> 8) & 255, p & 255) <= tol2) { mask[lf] = 1; queue[tail++] = lf; }
        if (!mask[rt] && WHITE_DIST2((q >> 16) & 255, (q >> 8) & 255, q & 255) <= tol2) { mask[rt] = 1; queue[tail++] = rt; }
    }

    /* BFS: белое, связанное с границей, — фон; внутренняя глазурь остаётся */
    while (head < tail) {
        int idx = queue[head++];
        int x = idx % w, y = idx / w;
        const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
        for (int k = 0; k < 4; k++) {
            int nx = x + dx[k], ny = y + dy[k];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            int ni = ny * w + nx;
            if (mask[ni]) continue;
            uint32_t p = px[ni];
            if (WHITE_DIST2((p >> 16) & 255, (p >> 8) & 255, p & 255) <= tol2) { mask[ni] = 1; queue[tail++] = ni; }
        }
    }

    /* альфа: фон = 0, у краёв — плавный переход по «белизне» пикселя */
    for (size_t i = 0; i < n; i++) alpha[i] = mask[i] ? 0 : 255;
    static const double kKeep[6] = { 1.0, 0.74, 0.52, 0.34, 0.2, 0.1 };
    for (int ring = 1; ring <= 5; ring++) {
        unsigned char *snap = (unsigned char *)malloc(n);
        if (!snap) break;
        memcpy(snap, alpha, n);
        double keep = kKeep[ring - 1];
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                size_t i = (size_t)y * w + x;
                if (mask[i] || snap[i] != 255) continue;
                int nearLower = 0;
                if (x > 0 && snap[i - 1] < (ring == 1 ? 8 : 255)) nearLower = 1;
                if (x + 1 < w && snap[i + 1] < (ring == 1 ? 8 : 255)) nearLower = 1;
                if (y > 0 && snap[i - (size_t)w] < (ring == 1 ? 8 : 255)) nearLower = 1;
                if (y + 1 < h && snap[i + (size_t)w] < (ring == 1 ? 8 : 255)) nearLower = 1;
                if (!nearLower) continue;
                uint32_t p = px[i];
                double wh = ((double)(255 - ((p >> 16) & 255)) + (255 - ((p >> 8) & 255)) + (255 - (p & 255))) / 765.0;
                alpha[i] = (unsigned char)floor(255.0 * (1.0 - wh * keep) + 0.5);
            }
        free(snap);
    }

    /* обрезка по объекту с полем 2 px */
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (alpha[(size_t)y * w + x] > 6) {
                if (x < x0) x0 = x;
                if (y < y0) y0 = y;
                if (x > x1) x1 = x;
                if (y > y1) y1 = y;
            }
    if (x1 < 0) { wprintf(L"nothing left: background everywhere\n"); return 1; }
    x0 = x0 > 2 ? x0 - 2 : 0;
    y0 = y0 > 2 ? y0 - 2 : 0;
    x1 = x1 < w - 3 ? x1 + 2 : w - 1;
    y1 = y1 < h - 3 ? y1 + 2 : h - 1;
    int nw = x1 - x0 + 1, nh = y1 - y0 + 1;

    uint32_t *out = (uint32_t *)malloc((size_t)nw * nh * 4);
    if (!out) return 1;
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++) {
            size_t src = (size_t)(y + y0) * w + (x + x0);
            size_t dst = (size_t)y * nw + x;
            uint32_t p = px[src] & 0x00FFFFFF;
            out[dst] = p | ((uint32_t)alpha[src] << 24);
        }

    if (save_png(argv[2], out, nw, nh))
        wprintf(L"ok: %dx%d -> %dx%d, alpha cut %lu px (tol %d)\n", w, h, nw, nh,
                (unsigned long)(n / 8) * 0, tol);
    else
        wprintf(L"cannot save %ls\n", argv[2]);

    free(out);
    free(alpha);
    free(queue);
    free(mask);
    free(px);
    CoUninitialize();
    return 0;
}
