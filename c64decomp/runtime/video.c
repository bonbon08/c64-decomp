/* Bildausgabe: Vergroessern, Kanten glaetten, Farbverlaeufe, Bildschirmzeilen. Neu gerechnet werden nur geaenderte Zeilen. */
#include <stdlib.h>
#include "video.h"
int hd = 1, smooth, crt, blend;
enum { FINE = 32, CACHE = 1 << 14 };

/* Scale2x auf Farbnummern: rundet Treppen, ohne neue Farben zu erfinden */
static void twice(const u8 *in, int n, u8 *out) {
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const u8 *p = in + y * n + x;
        u8 e = *p, b = y ? p[-n] : e, g = y < n - 1 ? p[n] : e, d = x ? p[-1] : e, f = x < n - 1 ? p[1] : e;
        u8 *o = out + (y * 2 * n + x) * 2;
        int on = b != g && d != f;
        o[0] = on && d == b ? d : e; o[1] = on && b == f ? f : e;
        o[n * 2] = on && d == g ? d : e; o[n * 2 + 1] = on && g == f ? f : e;
    }
}
/* Ein Bildpunkt samt Umgebung (5 x 5) in 32-facher Feinheit, daraus je Ausgabepunkt `smooth` Proben gemittelt */
static void soften(const u8 *near, u32 *out) {
    static u8 a[40 * 40], b[80 * 80];
    int n = 5;
    memcpy(a, near, 25);
    for (int c = 1; c < FINE; c *= 2) {
        twice(a, n, b);
        int w = n * 2, keep = c * 2 + 4;         /* Mitte und zwei Punkte Rand behalten */
        for (int y = 0; y < keep; y++) memcpy(a + y * keep, b + (y + (w - keep) / 2) * w + (w - keep) / 2, keep);
        n = keep;
    }
    for (int oy = 0; oy < hd; oy++) for (int ox = 0; ox < hd; ox++) {
        int s[3] = {0, 0, 0};
        for (int i = 0; i < smooth; i++) {
            int rev = 0;
            for (int k = 1, r = smooth / 2; r; k <<= 1, r >>= 1) if (i & k) rev += r;
            int x = (ox * 2 * smooth + 2 * i + 1) * FINE / (2 * smooth * hd), y = (oy * 2 * smooth + 2 * rev + 1) * FINE / (2 * smooth * hd);
            u32 c = palette[a[(y + 2) * n + x + 2] & 15];
            s[0] += c >> 16; s[1] += c >> 8 & 255; s[2] += c & 255;
        }
        out[oy * hd + ox] = (s[0] / smooth) << 16 | (s[1] / smooth) << 8 | s[2] / smooth;
    }
}
static struct { u64 k[2]; } *keys;
static u32 *blocks, *buf;
static int W, H;

static void base_row(int y) {
    const u8 *row = framebuffer[y];
    u32 *o = buf + (size_t)y * hd * W;
    if (!smooth || hd < 2) {
        for (int x = 0; x < FB_W; x++) { u32 c = palette[row[x] & 15]; for (int i = 0; i < hd; i++) *o++ = c; }
        for (int j = 1; j < hd; j++) memcpy(o + (size_t)(j - 1) * W, o - W, W * 4);
        return;
    }
    const u8 *r[5];
    for (int k = 0; k < 5; k++) { int t = y + k - 2; r[k] = framebuffer[t < 0 ? 0 : t >= FB_H ? FB_H - 1 : t]; }
    for (int x = 0; x < FB_W; x++, o += hd) {
        int l = x ? x - 1 : 0, q = x < FB_W - 1 ? x + 1 : x;
        u8 e = row[x];
        if (r[1][l] == e && r[1][x] == e && r[1][q] == e && row[l] == e && row[q] == e && r[3][l] == e && r[3][x] == e && r[3][q] == e) {
            u32 c = palette[e & 15];
            for (int j = 0; j < hd; j++) for (int i = 0; i < hd; i++) o[(size_t)j * W + i] = c;
            continue;
        }
        u8 near[25];
        u64 key[2] = {0, 1};
        for (int j = 0, n = 0; j < 5; j++) for (int i = -2; i <= 2; i++, n++) {
            int t = x + i;
            near[n] = r[j][t < 0 ? 0 : t >= FB_W ? FB_W - 1 : t] & 15;
            key[n >= 15] = key[n >= 15] << 4 | near[n];
        }
        u32 at = (key[0] * 0x9E3779B97F4A7C15ull ^ key[1] * 0xC2B2AE3D27D4EB4Full) >> 40 & (CACHE - 1);
        u32 *px = blocks + (size_t)at * hd * hd;
        if (keys[at].k[0] != key[0] || keys[at].k[1] != key[1]) { soften(near, px); keys[at].k[0] = key[0]; keys[at].k[1] = key[1]; }
        for (int j = 0; j < hd; j++) memcpy(o + (size_t)j * W, px + j * hd, hd * 4);
    }
}
static u32 mix(u32 a, u32 b, int t) {           /* t: 0 bis 256 */
    u32 rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8 & 0xFF00FF, g = ((a & 0xFF00) * (256 - t) + (b & 0xFF00) * t) >> 8 & 0xFF00;
    return rb | g;
}
/* Rasterbalken: wechselt die Hintergrund- oder Rahmenfarbe alle paar Zeilen, wird daraus ein stufenloser Verlauf */
static void blend_rows(const u8 *todo) {
    enum { THIN = 8 };
    static u8 col[FB_W][FB_H];
    static struct { u32 c; u8 on; } ramp[FB_H * 8];
    for (int y = 0; y < FB_H; y++) for (int x = 0; x < FB_W; x++) { u8 l = layer[y][x] & (L_BACK | L_BORDER); col[x][y] = l ? l << 4 | (framebuffer[y][x] & 15) : 0; }
    int any = 0;
    for (int x = 0; x < FB_W; x++) {
        if (!x || memcmp(col[x], col[x - 1], FB_H)) {
            any = 0;
            memset(ramp, 0, sizeof ramp);
            for (int y = 0, end; y < FB_H; y = end) {
                for (end = y + 1; end < FB_H && col[x][end] == col[x][y]; end++) {}
                if (end == FB_H || !col[x][y] || !col[x][end] || col[x][y] >> 4 != col[x][end] >> 4) continue;
                int next = end + 1;
                while (next < FB_H && col[x][next] == col[x][end]) next++;
                int thin = end - y < next - end ? end - y : next - end, zone = thin * hd;     /* je zur Haelfte beiderseits der Kante */
                if (thin > THIN) continue;
                u32 a = palette[col[x][y] & 15], b = palette[col[x][end] & 15];
                for (int s = 0; s < zone; s++) {
                    int Y = end * hd - zone / 2 + s;
                    ramp[Y].c = mix(a, b, (2 * s + 1) * 128 / zone); ramp[Y].on = 1;
                }
                any = 1;
            }
        }
        if (!any) continue;
        int l = x ? x - 1 : 0, r = x < FB_W - 1 ? x + 1 : x;
        for (int y = 0; y < FB_H; y++) if (todo[y] && col[x][y] && (!smooth || (col[l][y] == col[x][y] && col[r][y] == col[x][y])))
            for (int j = 0; j < hd; j++) if (ramp[y * hd + j].on) { u32 *o = buf + (size_t)(y * hd + j) * W + x * hd, c = ramp[y * hd + j].c; for (int i = 0; i < hd; i++) o[i] = c; }
    }
}
static int from_, to_;
int video_changed(int *from, int *to) { *from = from_; *to = to_; from_ = H; to_ = 0; return *to > *from; }
int palette_number(void) { int n = 0; while (n < n_palettes - 1 && palette != palettes[n]) n++; return n; }
void palette_choose(int n) { if (n >= 0 && n < n_palettes) palette = palettes[n]; }
int video_scale(u32 **out, int *w, int *h) {
    static u8 was[FB_H][FB_W], was_layer[FB_H][FB_W];
    static int mode[6];
    static const u32 *colors;
    if (pack_scale) hd = pack_scale;
    int now[6] = {hd, smooth, crt, blend, pack_scale, layers_on}, all = colors != palette || memcmp(mode, now, sizeof now);
    layers_on = blend || pack_scale || layers_on == 2;
    W = FB_W * hd; H = FB_H * hd;
    if (all) {
        memcpy(mode, now, sizeof now); colors = palette;
        free(buf); buf = malloc((size_t)W * H * 4);
        free(blocks); blocks = smooth ? malloc((size_t)CACHE * hd * hd * 4) : 0;
        free(keys); keys = smooth ? calloc(CACHE, sizeof *keys) : 0;
    }
    if (pack_scale) all = 1;
    u8 fresh[FB_H], todo[FB_H] = {0};
    int reach = blend ? 17 : smooth ? 2 : 0;
    for (int y = 0; y < FB_H; y++) {
        fresh[y] = all || memcmp(was[y], framebuffer[y], FB_W) || (blend && memcmp(was_layer[y], layer[y], FB_W));
        if (fresh[y]) for (int k = y - reach < 0 ? 0 : y - reach; k <= y + reach && k < FB_H; k++) todo[k] = 1;
    }
    memcpy(was, framebuffer, sizeof was);
    if (blend) memcpy(was_layer, layer, sizeof was_layer);
    for (int y = 0; y < FB_H; y++) if (todo[y]) {
        base_row(y);
        if (y * hd < from_) from_ = y * hd;
        if ((y + 1) * hd > to_) to_ = (y + 1) * hd;
    }
    if (blend && hd > 1) blend_rows(todo);
    if (pack_scale) pack_draw(buf, W, H, todo);
    if (crt && hd > 1) for (int y = 0; y < H; y++) if (todo[y / hd] && y % hd >= hd - (hd + 2) / 4) {
        u32 *o = buf + (size_t)y * W;
        for (int x = 0; x < W; x++) o[x] = (o[x] >> 1 & 0x7F7F7F) + (o[x] >> 3 & 0x1F1F1F);
    }
    *out = buf; *w = W; *h = H;
    return 1;
}
