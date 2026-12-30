/* SID 6581/8580: Schwingungen und Huellkurven im Systemtakt, Filter mit einem Viertel davon */
#include <math.h>
#include "c64.h"
#define S m.sid
int sid_8580, audio_on = 1, voice_mask = 7;
static i16 ring[1 << 16];
static u32 head, tail;
static const u16 rates[16] = {9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251};
enum { ATTACK, DECAY, RELEASE };

void sid_reset(void) {
    memset(&S, 0, sizeof S);
    for (int i = 0; i < 3; i++) { S.v[i].noise = 0x7FFFFF; S.v[i].state = RELEASE; S.v[i].expo_period = 1; S.v[i].hold = 1; }
    S.clk = m.clk;
}
static inline void envelope(Voice *v, const u8 *r) {
    u16 period = v->state == ATTACK ? rates[r[5] >> 4] : v->state == DECAY ? rates[r[5] & 15] : rates[r[6] & 15];
    if (++v->rate & 0x8000) v->rate = 1;
    if (v->rate != period) return;
    v->rate = 0;
    if (v->state != ATTACK && ++v->expo != v->expo_period) return;
    v->expo = 0;
    if (v->hold) return;
    if (v->state == ATTACK) { if (v->env != 0xFF) v->env++; if (v->env == 0xFF) v->state = DECAY; }
    else if (v->state == DECAY) { if (v->env != (r[6] >> 4) * 17) v->env--; }
    else v->env--;
    switch (v->env) {
    case 0xFF: v->expo_period = 1; break;
    case 0x5D: v->expo_period = 2; break;
    case 0x36: v->expo_period = 4; break;
    case 0x1A: v->expo_period = 8; break;
    case 0x0E: v->expo_period = 16; break;
    case 0x06: v->expo_period = 30; break;
    case 0x00: v->expo_period = 1; v->hold = 1; break;
    }
}
static inline u32 wave(int i) {                 /* 12 Bit */
    const u8 *r = S.r + i * 7;
    const Voice *v = &S.v[i], *mod = &S.v[(i + 2) % 3];
    u32 out = 0xFFF;
    int w = r[4] >> 4;
    if (!w) return 0;
    if (w & 1) {
        u32 a = v->acc;
        if ((r[4] & 4 ? a ^ mod->acc : a) & 0x800000) a = ~a;
        out &= a >> 11 & 0xFFF;
    }
    if (w & 2) out &= v->acc >> 12;
    if (w & 4) out &= r[4] & 8 || (v->acc >> 12) >= (u32)(r[2] | (r[3] & 15) << 8) ? 0xFFF : 0;
    if (w & 8) {
        u32 n = v->noise;
        out &= (n >> 11 & 0x800) | (n >> 10 & 0x400) | (n >> 7 & 0x200) | (n >> 5 & 0x100) | (n >> 4 & 0x80) | (n >> 1 & 0x40) | (n << 1 & 0x20) | (n << 2 & 0x10);
    }
    return out;
}
static inline void clock_voices(void) {
    u32 old[3];
    for (int i = 0; i < 3; i++) {
        const u8 *r = S.r + i * 7;
        Voice *v = &S.v[i];
        old[i] = v->acc;
        if (r[4] & 8) v->acc = 0;
        else {
            v->acc = v->acc + (r[0] | r[1] << 8) & 0xFFFFFF;
            if (~old[i] & v->acc & 0x080000) v->noise = (v->noise << 1 | ((v->noise >> 22 ^ v->noise >> 17) & 1)) & 0x7FFFFF;
        }
        envelope(v, r);
    }
    for (int i = 0; i < 3; i++) {
        int s = (i + 2) % 3;
        if (S.r[i * 7 + 4] & 2 && ~old[s] & S.v[s].acc & 0x800000) S.v[i].acc = 0;
    }
}
static i32 cutoff(void) {                       /* 2*sin(pi*f/fs), 16 Bit Bruchteil */
    static i32 table[2][2048];
    if (!table[0][1]) for (int k = 0; k < 2; k++) for (int i = 0; i < 2048; i++) {
        double f = k ? 30 + i * 6.0 : 220 + 11800 / (1 + exp(-(i - 1180) / 170.0));     /* 6581: S-foermige Kennlinie */
        table[k][i] = 2 * sin(3.14159265 * f / (CLOCK / 4.0)) * 65536;
    }
    return table[sid_8580][(S.r[0x15] & 7) | S.r[0x16] << 3];
}
/* Ohne Ton in grossen Schritten zum selben Zustand: nur Huellkurven, Zaehler und Rauschen */
static void skip(u32 n) {
    for (int i = 0; i < 3; i++) {
        const u8 *r = S.r + i * 7;
        Voice *v = &S.v[i];
        u32 f = r[0] | r[1] << 8;
        if (r[4] & 8) v->acc = 0;
        else if (f) {
            u64 end = v->acc + (u64)f * n;
            for (u64 k = (end + 0x80000 >> 20) - (v->acc + 0x80000 >> 20); k; k--) v->noise = (v->noise << 1 | ((v->noise >> 22 ^ v->noise >> 17) & 1)) & 0x7FFFFF;
            v->acc = end & 0xFFFFFF;
        }
        for (u32 left = n; left; ) {
            u16 period = v->state == ATTACK ? rates[r[5] >> 4] : v->state == DECAY ? rates[r[5] & 15] : rates[r[6] & 15];
            u32 go = v->rate < period ? period - v->rate - 1 : 0x7FFF - v->rate;      /* bis kurz vor Treffer oder Ueberlauf */
            if (go >= left) { v->rate += left; break; }
            v->rate += go; left -= go + 1;
            envelope(v, r);
        }
    }
    S.clk += n;
}
void sid_run(void) {
    if (!audio_on && !((S.r[4] | S.r[11] | S.r[18]) & 2)) { if (S.clk < m.clk) skip(m.clk - S.clk); return; }
    i32 fc = cutoff();
    i32 q = 92400 - (S.r[0x17] >> 4) * 3600;               /* 1/Q von 1,41 bis 0,59 */
    int vol = S.r[0x18] & 15, route = S.r[0x17], mode = S.r[0x18];
    while (S.clk < m.clk) {
        clock_voices();
        S.clk++;
        if (S.clk & 3) continue;
        i32 direct = 0, in = 0;
        for (int i = 0; i < 3; i++) {
            if (!(voice_mask >> i & 1)) continue;
            i32 o = ((i32)wave(i) - (sid_8580 ? 0x800 : 0x380)) * S.v[i].env >> 6;
            if (route >> i & 1) in += o;
            else if (i != 2 || !(mode & 0x80)) direct += o;
        }
        S.low += (i64)fc * S.band >> 16;
        i32 high = in - S.low - (i32)((i64)q * S.band >> 16);
        S.band += (i64)fc * high >> 16;
        i32 o = direct + (mode & 0x10 ? S.low : 0) + (mode & 0x20 ? S.band : 0) + (mode & 0x40 ? high : 0);
        o = (o + (sid_8580 ? 600 : 9000)) * vol / 15;         /* Gleichanteil: so entstehen Klaenge ueber die Lautstaerke */
        S.box += o; S.box_n++;
        S.phase += RATE * 4;
        if (S.phase >= CLOCK) {
            S.phase -= CLOCK;
            i32 x = S.box / S.box_n;
            S.box = S.box_n = 0;
            if (!audio_on) continue;
            static double hp, dc;                          /* Gleichanteil entfernen wie der Ausgangskondensator */
            dc += (x - dc) * 0.0008;
            hp = (x - dc) * 0.42;
            if (hp > 32767) hp = 32767; else if (hp < -32768) hp = -32768;
            if (head - tail < sizeof ring / 2) ring[head++ & 0xFFFF] = hp;
        }
    }
}
int audio_take(i16 *out, int max) {
    int n = 0;
    while (n < max && tail != head) out[n++] = ring[tail++ & 0xFFFF];
    return n;
}
int sid_silent(void) {
    if (!(S.r[0x18] & 15)) return 1;
    for (int i = 0; i < 3; i++) if (S.v[i].env && S.r[i * 7 + 4] >> 4 && (S.r[i * 7] | S.r[i * 7 + 1])) return 0;
    return 1;
}
u8 sid_read(u8 r) {
    r &= 31;
    sid_run();
    if (r == 0x19 || r == 0x1A) {               /* PA6 schaltet die Drehregler von Port 1 durch */
        if (!mouse_on || (m.cia1.pra & m.cia1.ddra & 0xC0) != 0x40) return 0xFF;
        return 0x40 + ((r == 0x19 ? mouse_x : mouse_y) & 0x7F);
    }
    if (r == 0x1B) return wave(2) >> 4;
    if (r == 0x1C) return S.v[2].env;
    return m.clk - S.last_clk < 7000 ? S.last : 0;
}
void sid_write(u8 r, u8 v) {
    r &= 31;
    sid_run();
    S.last = v; S.last_clk = m.clk;
    if (UNLIKELY(calls_on)) sound_write(r, v);
    if (r > 0x18) return;
    if (r < 21 && r % 7 == 4) {
        Voice *o = &S.v[r / 7];
        if (v & 1 && !(S.r[r] & 1)) { o->state = ATTACK; o->hold = 0; }
        else if (!(v & 1) && S.r[r] & 1) o->state = RELEASE;
        if (S.r[r] & 8 && !(v & 8)) o->noise = 0x7FFFFF;
    }
    S.r[r] = v;
}
