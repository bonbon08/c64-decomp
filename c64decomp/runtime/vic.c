/* VIC-II 6569 (PAL), Takt fuer Takt nach Christian Bauers Beschreibung des Bausteins */
#include "layers.h"

u8 framebuffer[FB_H][FB_W];
int layers_on;
u8 layer[FB_H][FB_W], under[FB_H][FB_W], cover[FB_H][FB_W];
RowInfo rows_info[FB_H];
#define V m.vic
#define R m.vic.r
/* Farbwerte aus gemessenen Helligkeiten und Farbwinkeln (Pepto, Colodore), eigene Rundung */
const u32 palettes[][16] = {
    {0x000000, 0xFFFFFF, 0x813338, 0x75CEC8, 0x8E3C97, 0x56AC4D, 0x2E2C9B, 0xEDF171, 0x8E5029, 0x553800, 0xC46C71, 0x4A4A4A, 0x7B7B7B, 0xA9FF9F, 0x706DEB, 0xB2B2B2},
    {0x000000, 0xFFFFFF, 0x68372B, 0x70A4B2, 0x6F3D86, 0x588D43, 0x352879, 0xB8C76F, 0x6F4F25, 0x433900, 0x9A6759, 0x444444, 0x6C6C6C, 0x9AD284, 0x6C5EB5, 0x959595},
    {0x000000, 0xFFFFFF, 0xAF2A29, 0x62D8CC, 0xB03FB6, 0x4AC64A, 0x3739C4, 0xE4ED4E, 0xB6591C, 0x683808, 0xEA746C, 0x4D4D4D, 0x848484, 0xA6FA9E, 0x707CE6, 0xB6B6B5},
};
const char *const palette_names[] = {"Colodore", "Pepto", "Kraeftig"};
int n_palettes = 3;
const u32 *palette = palettes[0];

static u8 sprite_ba[64];                 /* je Takt: Sprites, die den Bus anfordern */
static u8 first_fetch[64], second_fetch[64];   /* Sprite + 1 */

void vic_reset(void) {
    memset(&V, 0, sizeof V);
    V.cyc = LINE_CYCLES;
    V.line = LINES - 1;
    V.vborder = V.mborder = 1;
    for (int i = 0; i < 16; i++) V.lut[i] = i;
    for (int n = 0; n < 8; n++) V.mc[n] = V.mcbase[n] = 63, V.xflop[n] = 1;
    memset(sprite_ba, 0, sizeof sprite_ba);
    for (int n = 0; n < 8; n++) {
        int p = 58 + 2 * n;
        for (int k = p - 3; k <= p + 1; k++) sprite_ba[(k - 1) % LINE_CYCLES + 1] |= 1 << n;
        first_fetch[(p - 1) % LINE_CYCLES + 1] = n + 1;
        second_fetch[p % LINE_CYCLES + 1] = n + 1;
    }
}
static u8 fetch(u16 a) {
    int bank = ~(m.cia2.pra | ~m.cia2.ddra) & 3;
    a &= 0x3FFF;
    if ((a & 0x3000) == 0x1000 && !(bank & 1)) return V.bus = rom_char[a & 0xFFF];
    return V.bus = m.ram[bank << 14 | a];
}
static void irq_set(u8 bit) {
    V.irq |= bit;
    lines_update();
}
static void raster_check(void) {
    int cmp = R[0x12] | (R[0x11] & 0x80) << 1;
    if (V.line == cmp) {
        if (!V.line_irq_done) { V.line_irq_done = 1; irq_set(1); }
    } else V.line_irq_done = 0;
}
static inline int bad_line(void) { return V.den_seen && V.line >= 0x30 && V.line <= 0xF7 && (V.line & 7) == (R[0x11] & 7); }

static u8 scan[LINE_CYCLES * 8];          /* eine ganze Rasterzeile; sichtbar ist der Teil ab Punkt 92 */
static u8 scan_under[LINE_CYCLES * 8], scan_layer[LINE_CYCLES * 8], scan_cover[LINE_CYCLES * 8];     /* nur mit layers_on */
static __attribute__((noinline)) void split(int from) {      /* in `scan` steht noch, woher die Farbe kommt */
    for (int i = from; i < from + 8; i++) {
        u8 s = scan[i];
        scan_layer[i] = s == 0x20 ? L_BORDER : s == 0x21 ? L_BACK : s >= 0x25 ? L_SPRITE : 0;
        scan_under[i] = V.lut[scan_under[i]];
    }
}
static __attribute__((noinline)) void line_sprites(void) {    /* alle Daten dieser Zeile sind geholt */
    RowInfo *o = &rows_info[V.line - 16];
    o->rc = V.rc; o->xs = R[0x16] & 7; o->display = V.display;
    for (int n = 0; n < 8; n++) {
        SpriteRow *s = &o->s[n];
        s->on = V.disp >> n & 1;
        if (!s->on) continue;
        s->data = V.data[n]; s->x = R[n * 2] | (R[0x10] >> n & 1) << 8; s->row = V.mc[n] / 3 - 1;
        s->mode = (R[0x1C] >> n & 1) | (R[0x1D] >> n & 1) << 1 | (R[0x17] >> n & 1) << 2 | (R[0x1B] >> n & 1) << 3;
        s->c[0] = V.lut[0x25]; s->c[1] = V.lut[0x27 + n]; s->c[2] = V.lut[0x26];
    }
}
static __attribute__((noinline)) void line_done(void) {
    int y = V.line - 16;
    memcpy(layer[y], scan_layer + 92, FB_W); memcpy(under[y], scan_under + 92, FB_W); memcpy(cover[y], scan_cover + 92, FB_W);
}
/* Acht Bildpunkte; x ist die Sprite-Koordinate des ersten */
static void draw(int pos) {
    int x = pos + 404;
    if (x >= 504) x -= 504;
    int row = V.line - 16;
    int visible = row >= 0 && row < FB_H && pos >= 88 && pos < 92 + FB_W;
    u8 *out = visible ? scan + pos : 0;
    if (!visible && !V.disp) {               /* nur Schieberegister und Rahmen nachfuehren */
        V.g_next = V.gc_next = V.gcol_next = 0;
        V.g = 0;
        V.pend_g = 0;
        V.shift_on = 0;
        return;
    }
    int csel = R[0x16] & 8, left = csel ? 24 : 31, right = csel ? 344 : 335, xs = V.xs;
    int m11 = R[0x11] >> 4 & 6, m16 = R[0x16] >> 4 & 1;     /* ECM BMM, MCM */
    enum { bg = 0x21 };                      /* Farben sind hier noch Quellen: Nummer oder Registeradresse */
    if (!V.disp && x != 20 && x != 28 && V.mborder) {      /* nur Rahmen */
        V.g_next = V.pend_g = V.g = 0;
        V.xs = R[0x16] & 7; V.m11 = m11; V.m16 = V.m16late = m16;
        if (out) memset(out, 0x20, 8);
        if (UNLIKELY(layers_on) && out) memset(scan_under + pos, 0x21, 8), memset(scan_cover + pos, 0, 8);
        return;
    }
    if (!V.disp && x != 20 && x != 28 && x != 332 && x != 340 && !V.vborder && m11 < 4 && !(m11 && m16) && V.m11 == m11 && V.m16 == m16 && V.m16late == m16) {
        for (int i = 0; i < 8; i++) {         /* haeufigster Fall: Bild ohne Sprites und Moduswechsel */
            if (i == 4) { V.pend_g = V.g_next; V.pend_c = V.gc_next; V.pend_col = V.gcol_next; V.g_next = 0; xs = R[0x16] & 7; }
            if ((x + i & 7) == xs) { V.g = V.pend_g; V.gc = V.pend_c; V.gcol = V.pend_col; V.mcflop = 0; V.pend_g = 0; }
            u8 color, fg = V.g >> 7;
            if (m16 && V.gcol & 8) {
                if (!V.mcflop) V.mcbits = V.g >> 6;
                fg = V.mcbits >> 1;
                color = V.mcbits == 3 ? V.gcol & 7 : 0x21 + V.mcbits;
            } else if (m11) color = V.g & 0x80 ? V.gc >> 4 : V.gc & 15;
            else color = V.g & 0x80 ? V.gcol : bg;
            V.mcflop ^= 1;
            V.g <<= 1;
            if (UNLIKELY(layers_on) && out) scan_under[pos + i] = color, scan_cover[pos + i] = fg << 4;
            if (out) out[i] = color;
        }
        V.xs = xs;
        return;
    }
    for (int i = 0; i < 8; i++) {
        int px = x + i;
        if (px >= 504) px -= 504;
        if (px == right) V.mborder = 1;
        else if (px == left) {
            int top = R[0x11] & 8 ? 51 : 55, bottom = R[0x11] & 8 ? 251 : 247;
            if (V.line == bottom) V.vborder = 1;
            else if (V.line == top && R[0x11] & 0x10) V.vborder = 0;
            if (!V.vborder) V.mborder = 0;
        }
        /* Moduswechsel laufen gestaffelt durch: ECM/BMM gehen sofort an, aber erst zwei Punkte spaeter aus */
        if (i == 0) { V.m16 = m16; V.m11 |= m11; }
        else if (i == 2) V.m11 = m11;
        else if (i == 3) V.m16late = V.m16;
        else if (i == 4) { V.pend_g = V.vborder ? 0 : V.g_next; V.pend_c = V.gc_next; V.pend_col = V.gcol_next; V.g_next = 0; xs = R[0x16] & 7; }
        if ((px & 7) == xs) {
            V.g = V.pend_g; V.gc = V.pend_c; V.gcol = V.pend_col; V.mcflop = 0;
            V.pend_g = 0;
        }
        if (V.m16late) {
            if (V.m11 & 2 || V.gcol & 8) { if (!V.mcflop) V.mcbits = V.g >> 6; }
            else V.mcbits = V.g & 0x80 ? 3 : 0;
        } else V.mcbits = V.g & 0x80 ? V.m16 ? 2 : 3 : 0;
        V.g <<= 1; V.mcflop ^= 1;
        u8 bits = V.mcbits, fg = bits >> 1, color;
        switch (V.m11 | V.m16) {
        case 0: color = fg ? V.gcol : bg; break;
        case 1: color = bits == 3 ? V.gcol & 7 : 0x21 + bits; break;
        case 2: color = fg ? V.gc >> 4 : V.gc & 15; break;
        case 3: color = bits == 0 ? bg : bits == 1 ? V.gc >> 4 : bits == 2 ? V.gc & 15 : V.gcol; break;
        case 4: color = fg ? V.gcol : 0x21 + (V.gc >> 6); break;
        default: color = 0;
        }
        if (UNLIKELY(layers_on) && out) scan_under[pos + i] = color, scan_cover[pos + i] = fg << 4;
        if (V.disp) {
            u8 hit = 0, top = 0, topc = 0;
            for (int n = 0; n < 8; n++) {
                u8 b = 1 << n;
                if (!(V.disp & b)) continue;
                if (!(V.shift_on & b)) {
                    if (px != (R[n * 2] | (R[0x10] >> n & 1) << 8) || !V.left[n]) continue;
                    V.shift_on |= b; V.sreg[n] = V.data[n]; V.xflop[n] = 1; V.mflop[n] = 1; V.left[n] = 0;
                }
                int step;
                if (R[0x1D] & b) { V.xflop[n] ^= 1; step = V.xflop[n]; } else { V.xflop[n] = 1; step = 1; }
                /* xflop: erst nach dem zweiten Punkt weiterschieben */
                u8 pix;
                if (R[0x1C] & b) {
                    if (V.mflop[n]) V.mbits[n] = V.sreg[n] >> 22 & 3;
                    pix = V.mbits[n];
                } else pix = V.sreg[n] >> 23 & 1 ? 2 : 0;
                if (step) {
                    V.sreg[n] = V.sreg[n] << 1 & 0xFFFFFF;
                    V.mflop[n] ^= 1;
                    if (!V.sreg[n] && (V.mflop[n] || !(R[0x1C] & b))) V.shift_on &= ~b;
                }
                if (!pix) continue;
                hit |= b;
                if (!top) { top = b; topc = pix == 2 ? 0x27 + n : pix == 1 ? 0x25 : 0x26; }
            }
            if (hit) {
                if (UNLIKELY(layers_on) && out) scan_cover[pos + i] |= __builtin_ctz(hit) + 1;
                if (hit & hit - 1) { if (!V.coll_ss) irq_set(4); V.coll_ss |= hit; }
                if (fg) { if (!V.coll_sb) irq_set(2); V.coll_sb |= hit; }
                if (!(fg && R[0x1B] & top)) color = topc;
            }
        }
        if (out) out[i] = V.mborder ? 0x20 : color;
    }
    V.xs = xs;
}

static void sprite_dma_check(void) {
    for (int n = 0; n < 8; n++) {
        u8 b = 1 << n;
        if (R[0x15] & b && R[n * 2 + 1] == (V.line & 0xFF) && !(V.dma & b)) {
            V.dma |= b;
            V.mcbase[n] = 0;
            if (R[0x17] & b) V.expand &= ~b; else V.expand |= b;
        }
    }
}

void vic_cycle(void) {
    /* Bild des vorigen Takts: Schreibzugriffe des Prozessors aus diesem Takt gelten dabei schon */
    int pos = (V.cyc - 1) * 8;
    draw(pos);
    /* Farbregister greifen erst am Ausgang, elf Punkte frueher als der naechste Takt */
    if (UNLIKELY(layers_on) && pos >= 88 && pos < 496) split(pos - 3);
    if (pos >= 88 && pos < 496) for (int i = pos - 3; i < pos + 5; i++) scan[i] = V.lut[scan[i]];
    if (V.cyc == LINE_CYCLES && V.line >= 16 && V.line < 16 + FB_H) { memcpy(framebuffer[V.line - 16], scan + 92, FB_W); if (UNLIKELY(layers_on)) line_done(); }
    if (UNLIKELY(++V.cyc > LINE_CYCLES)) {
        V.cyc = 1;
        if (++V.line == LINES) { V.line = 0; V.vcbase = 0; m.frame_done = 1; m.brk = 1; m.frame++; }
        else raster_check();
        if (V.line == 0x30) V.den_seen = 0;
    }
    int cyc = V.cyc;
    if (UNLIKELY(cyc == 2 && V.line == 0)) raster_check();
    if (UNLIKELY(V.line == 0x30 && R[0x11] & 0x10)) V.den_seen = 1;
    int bad = bad_line();
    if (UNLIKELY(layers_on) && cyc == 20 && V.line >= 16 && V.line < 16 + FB_H) line_sprites();

    switch (cyc) {
    case 14:
        V.vc = V.vcbase; V.vmli = 0;
        if (bad) V.rc = 0;
        break;
    case 15:
        for (int k = 0; k < 8; k++) if (V.expand >> k & 1) V.mcbase[k] = V.mcbase[k] + 2 & 63;
        break;
    case 16:
        for (int k = 0; k < 8; k++) if (V.expand >> k & 1) {
            V.mcbase[k] = V.mcbase[k] + 1 & 63;
            if (V.mcbase[k] == 63) { V.dma &= ~(1 << k); }
        }
        break;
    case 55:
        V.expand ^= R[0x17];
        V.expand |= ~R[0x17];
        /* fallthrough */
    case 56:
        sprite_dma_check();
        break;
    case 58:
        for (int k = 0; k < 8; k++) {
            u8 b = 1 << k;
            V.mc[k] = V.mcbase[k];
            if (V.dma & b) { if (R[0x15] & b && R[k * 2 + 1] == (V.line & 0xFF)) V.disp |= b; }
            else V.disp &= ~b;
        }
        if (V.rc == 7) { V.vcbase = V.vc; if (!bad) V.display = 0; }
        if (V.display) V.rc = V.rc + 1 & 7;
        break;
    case 63: {
        int top = R[0x11] & 8 ? 51 : 55, bottom = R[0x11] & 8 ? 251 : 247;
        if (V.line == bottom) V.vborder = 1;
        else if (V.line == top && R[0x11] & 0x10) V.vborder = 0;
        break;
    }
    }

    /* Bus: drei Takte Vorlauf, dann gehoert er dem VIC */
    V.ba = (bad && cyc >= 12 && cyc <= 54) || (V.dma & sprite_ba[cyc]);
    if (bad && cyc >= 12 && cyc <= 54) { if (V.ba_run < 3) V.ba_run++; else V.ba_run = 4; } else V.ba_run = 0;

    int n = first_fetch[cyc];
    if (n) {
        n--;
        u16 vm = (R[0x18] & 0xF0) << 6;
        V.ptr[n] = fetch(vm | 0x3F8 | n);
        if (V.dma >> n & 1) { V.data[n] = fetch(V.ptr[n] << 6 | V.mc[n]) << 16; V.mc[n] = V.mc[n] + 1 & 63; }
    } else if ((n = second_fetch[cyc])) {
        n--;
        if (V.dma >> n & 1) {
            V.data[n] |= fetch(V.ptr[n] << 6 | V.mc[n]) << 8; V.mc[n] = V.mc[n] + 1 & 63;
            V.data[n] |= fetch(V.ptr[n] << 6 | V.mc[n]); V.mc[n] = V.mc[n] + 1 & 63;
            V.left[n] = 1;
            V.shift_on &= ~(1 << n);
        }
    }
    if (cyc >= 15 && cyc <= 55) {
        if (cyc >= 16) {                       /* Grafikzugriff in der ersten Takthaelfte */
            u8 ecm = R[0x11] & 0x40;
            if (V.display) {
                u16 a;
                u8 ch = V.chars[V.vmli];
                if (R[0x11] & 0x20) a = (R[0x18] & 8) << 10 | V.vc << 3 | V.rc;
                else a = (R[0x18] & 0x0E) << 10 | ch << 3 | V.rc;
                if (ecm) a &= 0x39FF;
                V.g_next = fetch(a); V.gc_next = ch; V.gcol_next = V.cols[V.vmli];
                V.vmli = V.vmli + 1 & 63; if (V.vmli > 39) V.vmli = 39;
                V.vc = V.vc + 1 & 1023;
            } else { V.g_next = fetch(ecm ? 0x39FF : 0x3FFF); V.gc_next = V.gcol_next = 0; }
        }
        if (bad) V.display = 1;                /* wirkt erst nach dem Grafikzugriff dieses Takts */
        if (bad && cyc <= 54) {                /* Zeichenzeiger und Farbe in der zweiten */
            if (V.ba_run >= 4) {
                V.chars[V.vmli] = fetch((R[0x18] & 0xF0) << 6 | V.vc);
                V.cols[V.vmli] = m.color[V.vc] & 15;
            } else { V.chars[V.vmli] = 0xFF; V.cols[V.vmli] = m.ram[m.at] & 15; }
        }
    } else { V.g_next = 0; if (bad) V.display = 1; }
}

u8 vic_read(u8 r) {
    u8 v;
    switch (r) {
    case 0x11: return (R[0x11] & 0x7F) | V.line >> 8 << 7;
    case 0x12: return V.line;
    case 0x13: case 0x14: return 0;
    case 0x16: return R[r] | 0xC0;
    case 0x18: return R[r] | 1;
    case 0x19: return V.irq | 0x70 | (V.irq & R[0x1A] & 15 ? 0x80 : 0);
    case 0x1A: return R[r] | 0xF0;
    case 0x1E: v = V.coll_ss; V.coll_ss = 0; return v;
    case 0x1F: v = V.coll_sb; V.coll_sb = 0; return v;
    }
    if (r >= 0x2F) return 0xFF;
    return r >= 0x20 ? R[r] | 0xF0 : R[r];
}
void vic_write(u8 r, u8 v) {
    if (r >= 0x2F || r == 0x1E || r == 0x1F) return;
    if (r == 0x19) { V.irq &= ~v; lines_update(); return; }
    R[r] = v;
    if (r >= 0x20) V.lut[r] = v & 15;
    switch (r) {
    case 0x11: case 0x12: raster_check(); break;
    case 0x17:
        V.expand |= ~v;
        break;
    case 0x1A: lines_update(); break;
    }
}
