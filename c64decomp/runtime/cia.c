/* CIA 6526; die Zaehler folgen Wolfgang Lorenz' Softwaremodell mit Verzoegerungskette */
#include "c64.h"
enum {
    CountA0 = 1, CountA1 = 2, CountA2 = 4, CountA3 = 8, CountB0 = 0x10, CountB1 = 0x20, CountB2 = 0x40, CountB3 = 0x80,
    LoadA0 = 0x100, LoadA1 = 0x200, LoadB0 = 0x400, LoadB1 = 0x800, Int0 = 0x1000, Int1 = 0x2000, OneA0 = 0x4000, OneB0 = 0x8000,
    /* das unterste Glied jeder Kette bekommt nichts vom Nachbarn */
    MASK = ~(CountA0 | CountB0 | LoadA0 | LoadB0 | Int0 | OneA0 | OneB0),
};
void lines_update(void) {
    m.irq_line = m.cia1.irq || (m.vic.irq & m.vic.r[0x1A] & 15);
    u8 nmi = m.cia2.irq || m.restore;
    if (nmi && !m.nmi_line && !m.nmi_wait) { m.nmi_wait = 1; m.nmi_clk = m.clk; }
    m.nmi_line = nmi;
}
void cia_reset(Cia *c) {
    memset(c, 0, sizeof *c);
    c->ta = c->tb = c->la = c->lb = 0xFFFF;
    c->tod[3] = 1; c->tod_run = 0;
    c->tod_count = CLOCK / 10;
}
static void raise_irq(Cia *c, u8 bit) {
    c->icr |= bit;
    if (c->imr & bit) c->delay |= Int0;
}
static inline u8 bcd(u8 v, u8 limit) { v++; if ((v & 15) == 10) v += 6; return v == limit ? 0 : v; }
static void tod_step(Cia *c) {
    c->tod_count = CLOCK / 10;
    if (!c->tod_run) return;
    if (++c->tod[0] == 10) {
        c->tod[0] = 0;
        if (!(c->tod[1] = bcd(c->tod[1], 0x60)) && !(c->tod[2] = bcd(c->tod[2], 0x60))) {
            u8 h = c->tod[3] & 0x1F, pm = c->tod[3] & 0x80;
            h = h == 0x12 ? 1 : h == 9 ? 0x10 : h + 1;
            if (h == 0x12) pm ^= 0x80;
            c->tod[3] = h | pm;
        }
    }
    if (!memcmp(c->tod, c->alarm, 4)) raise_irq(c, 4);
}
void cia_step(Cia *c) {
    u32 d = c->delay;
    if (UNLIKELY(!--c->tod_count)) { tod_step(c); d = c->delay; }
    if (LIKELY(!d && !c->feed)) return;
    if (d & CountA3) c->ta--;
    if (!c->ta && d & CountA2) {
        c->pb67 ^= 0x40;
        c->icr |= 1;
        if (c->imr & 1) d |= Int0;
        if ((d | c->feed) & OneA0) { c->cra &= ~1; d &= ~(CountA2 | CountA1 | CountA0); c->feed &= ~CountA0; }
        if (c->crb & 0x40 && c->crb & 1) d |= CountB1;
        d |= LoadA1;
    }
    if (d & LoadA1) { c->ta = c->la; d &= ~CountA2; }
    if (d & CountB3) c->tb--;
    if (!c->tb && d & CountB2) {
        c->pb67 ^= 0x80;
        c->icr |= 2;
        if (c->imr & 2) d |= Int0;
        if ((d | c->feed) & OneB0) { c->crb &= ~1; d &= ~(CountB2 | CountB1 | CountB0); c->feed &= ~CountB0; }
        d |= LoadB1;
    }
    if (d & LoadB1) { c->tb = c->lb; d &= ~CountB2; }
    if (d & Int1) { c->irq = 1; lines_update(); }
    c->delay = (d << 1 & MASK) | c->feed;
}
void cia_flag(Cia *c) { raise_irq(c, 16); }

static u8 port_b_timer(Cia *c, u8 v) {
    if (c->cra & 2) v = (v & ~0x40) | (c->cra & 4 ? c->pb67 & 0x40 : !c->ta ? 0x40 : 0);
    if (c->crb & 2) v = (v & ~0x80) | (c->crb & 4 ? c->pb67 & 0x80 : !c->tb ? 0x80 : 0);
    return v;
}
static u8 key_ports(int want_b) {
    u8 a = (m.cia1.pra | ~m.cia1.ddra) & ~m.joy[1], b = (m.cia1.prb | ~m.cia1.ddrb) & ~m.joy[0];
    u8 ra = a, rb = b;
    for (int i = 0; i < 8; i++) for (int k = 0; k < 8; k++) if (m.keys[i] >> k & 1) {
        if (!(a >> i & 1)) rb &= ~(1 << k);
        if (!(b >> k & 1)) ra &= ~(1 << i);
    }
    return want_b ? rb : ra;
}
static void iec_out(void) {
    u8 p = m.cia2.pra & m.cia2.ddra;
    drive_bus(p >> 3 & 1, p >> 4 & 1, p >> 5 & 1);
}
u8 cia_read(Cia *c, int n, u8 r) {
    u8 v;
    switch (r) {
    case 0:
        if (n == 1) return key_ports(0);
        v = (c->pra | ~c->ddra) & 0x3F;
        { u8 low = drive_lines(); return v | (low & 1 ? 0 : 0x40) | (low & 2 ? 0 : 0x80); }
    case 1:
        v = n == 1 ? key_ports(1) : c->prb | ~c->ddrb;
        if (n == 2 && joy_adapter) {              /* PB7 waehlt: Spieler 3 an PB0-4 oder Spieler 4 an PB0-3 und PB5 */
            u8 a = joy_more[0], b = joy_more[1];
            v &= ~(v & 0x80 ? (a & 31) | (b & 16) << 1 : (b & 15) | (a & 16) | (b & 16) << 1);
        }
        return port_b_timer(c, v);
    case 2: return c->ddra;
    case 3: return c->ddrb;
    case 4: return c->ta;
    case 5: return c->ta >> 8;
    case 6: return c->tb;
    case 7: return c->tb >> 8;
    case 8:
        v = c->tod_latched ? c->latch[0] : c->tod[0];
        c->tod_latched = 0;
        return v;
    case 9: case 10: return c->tod_latched ? c->latch[r - 8] : c->tod[r - 8];
    case 11:
        if (!c->tod_latched) { c->tod_latched = 1; memcpy(c->latch, c->tod, 4); }
        return c->latch[3];
    case 12: return c->sdr;
    case 13:
        v = c->icr | (c->irq ? 0x80 : 0);
        c->icr = 0; c->irq = 0;
        c->delay &= ~(Int0 | Int1);
        lines_update();
        return v;
    case 14: return c->cra & ~0x10;
    default: return c->crb & ~0x10;
    }
}
void cia_write(Cia *c, int n, u8 r, u8 v) {
    switch (r) {
    case 0: c->pra = v; if (n == 2) iec_out(); break;
    case 1: c->prb = v; break;
    case 2: c->ddra = v; if (n == 2) iec_out(); break;
    case 3: c->ddrb = v; break;
    case 4: c->la = (c->la & 0xFF00) | v; if (c->delay & LoadA1) c->ta = (c->ta & 0xFF00) | v; break;
    case 5:
        c->la = (c->la & 0xFF) | v << 8;
        if (c->delay & LoadA1) c->ta = (c->ta & 0xFF) | v << 8;
        if (!(c->cra & 1)) c->delay |= LoadA0;
        break;
    case 6: c->lb = (c->lb & 0xFF00) | v; if (c->delay & LoadB1) c->tb = (c->tb & 0xFF00) | v; break;
    case 7:
        c->lb = (c->lb & 0xFF) | v << 8;
        if (c->delay & LoadB1) c->tb = (c->tb & 0xFF) | v << 8;
        if (!(c->crb & 1)) c->delay |= LoadB0;
        break;
    case 8: case 9: case 10: case 11: {
        static const u8 keep[4] = {0x0F, 0x7F, 0x7F, 0x9F};
        v &= keep[r - 8];
        if (c->crb & 0x80) c->alarm[r - 8] = v;
        else {
            if (r == 11) { c->tod_run = 0; if ((v & 0x1F) == 0x12) v ^= 0x80; }
            if (r == 8) c->tod_run = 1;
            c->tod[r - 8] = v;
        }
        break;
    }
    case 12: c->sdr = v; if (c->cra & 0x40) raise_irq(c, 8); break;
    case 13:
        if (v & 0x80) c->imr |= v & 0x1F; else c->imr &= ~v;
        if (c->icr & c->imr & 0x1F && !c->irq) c->delay |= Int0;
        break;
    case 14:
        if (v & 1 && !(v & 0x20)) { c->delay |= CountA1 | CountA0; c->feed |= CountA0; }
        else { c->delay &= ~(CountA1 | CountA0); c->feed &= ~CountA0; }
        if (v & 8) c->feed |= OneA0; else c->feed &= ~OneA0;
        if (v & 16) c->delay |= LoadA0;
        if (v & 1 && !(c->cra & 1)) c->pb67 |= 0x40;
        c->cra = v & ~0x10;
        break;
    case 15:
        if (v & 1 && !(v & 0x60)) { c->delay |= CountB1 | CountB0; c->feed |= CountB0; }
        else { c->delay &= ~(CountB1 | CountB0); c->feed &= ~CountB0; }
        if (v & 8) c->feed |= OneB0; else c->feed &= ~OneB0;
        if (v & 16) c->delay |= LoadB0;
        if (v & 1 && !(c->crb & 1)) c->pb67 |= 0x80;
        c->crb = v & ~0x10;
        break;
    }
}
