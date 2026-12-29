/* Bildausgabe: Vergroessern, Kanten glaetten, Bildschirmzeilen */
#include <stdlib.h>
#include "c64.h"
int hd = 1, smooth, crt;
/* Scale2x auf Farbnummern: rundet Treppen, ohne neue Farben zu erfinden */
static u8 *twice(const u8 *in, int w, int h) {
    u8 *out = malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const u8 *p = in + y * w + x;
        u8 e = *p, b = y ? p[-w] : e, g = y < h - 1 ? p[w] : e, d = x ? p[-1] : e, f = x < w - 1 ? p[1] : e;
        u8 *o = out + (y * 2 * w + x) * 2;
        int on = b != g && d != f;
        o[0] = on && d == b ? d : e; o[1] = on && b == f ? f : e;
        o[w * 2] = on && d == g ? d : e; o[w * 2 + 1] = on && g == f ? f : e;
    }
    return out;
}
int video_scale(u32 **out, int *w, int *h) {
    static u32 *buf;
    static int size;
    int W = FB_W * hd, H = FB_H * hd, k = 1;
    if (size != W * H) { free(buf); buf = malloc((size_t)W * H * 4); size = W * H; }
    const u8 *src = framebuffer[0];
    u8 *own = 0;
    if (smooth) while (k * 2 <= hd) { u8 *n = twice(src, FB_W * k, FB_H * k); free(own); src = own = n; k *= 2; }
    for (int y = 0; y < H; y++) {
        const u8 *row = src + (size_t)(y * k / hd) * FB_W * k;
        u32 *o = buf + (size_t)y * W;
        int dark = crt && hd > 1 && y % hd >= hd - (hd + 2) / 4;
        for (int x = 0; x < W; x++) { u32 c = palette[row[x * k / hd] & 15]; o[x] = dark ? (c >> 1 & 0x7F7F7F) + (c >> 3 & 0x1F1F1F) : c; }
    }
    free(own);
    *out = buf; *w = W; *h = H;
    return 1;
}
