#ifndef CPU_H
#define CPU_H
/* Gemeinsames fuer Interpreter, uebersetzten Code und Laufwerk: Flags und Rechenwerk */
#include "c64.h"
#define NZ(x) (c->n = (x) & 0x80, c->z = !(x))
#define CP(r, x) do { int t_ = (r) - (x); c->c = t_ >= 0; NZ((u8)t_); } while (0)
static inline u8 get_p(Cpu *c) { return (c->n ? 0x80 : 0) | c->v << 6 | c->d << 3 | c->i << 2 | c->z << 1 | c->c; }
static inline void set_p(Cpu *c, u8 p) { c->n = p & 0x80; c->v = p >> 6 & 1; c->d = p >> 3 & 1; c->i = p >> 2 & 1; c->z = p >> 1 & 1; c->c = p & 1; }
static inline void adc(Cpu *c, u8 v) {
    unsigned t = c->a + v + c->c;
    if (c->d) {
        unsigned l = (c->a & 15) + (v & 15) + c->c;
        if (l > 9) l += 6;
        unsigned h = (c->a >> 4) + (v >> 4) + (l > 15);
        c->z = !(t & 0xFF);
        c->n = h << 4 & 0x80;
        c->v = (~(c->a ^ v) & (c->a ^ h << 4)) >> 7 & 1;
        if (h > 9) h += 6;
        c->c = h > 15;
        c->a = h << 4 | (l & 15);
    } else {
        c->v = (~(c->a ^ v) & (c->a ^ t)) >> 7 & 1;
        c->c = t > 255;
        c->a = t;
        NZ(c->a);
    }
}
static inline void sbc(Cpu *c, u8 v) {
    unsigned t = c->a - v - !c->c;
    u8 a = c->a, k = !c->c;
    c->v = ((a ^ v) & (a ^ t)) >> 7 & 1;
    c->c = t < 256;
    NZ((u8)t);
    if (c->d) {
        int l = (a & 15) - (v & 15) - k, h = (a >> 4) - (v >> 4);
        if (l & 16) { l -= 6; h--; }
        if (h & 16) h -= 6;
        c->a = h << 4 | (l & 15);
    } else c->a = t;
}
static inline void arr(Cpu *c, u8 v) {
    u8 t = c->a & v, k = c->c;
    c->a = t >> 1 | k << 7;
    NZ(c->a);
    if (c->d) {
        c->n = k ? 0x80 : 0;
        c->v = (t ^ c->a) >> 6 & 1;
        if ((t & 15) + (t & 1) > 5) c->a = (c->a & 0xF0) | (c->a + 6 & 15);
        c->c = (t >> 4) + (t >> 4 & 1) > 5;
        if (c->c) c->a += 0x60;
    } else {
        c->c = c->a >> 6 & 1;
        c->v = (c->a >> 6 ^ c->a >> 5) & 1;
    }
}
#endif
