#ifndef BUS_H
#define BUS_H
/* Bus des C64: jeder Zugriff ist genau ein Takt fuer alle Bausteine */
#include "cpu.h"
static inline void tick(void) {
    m.clk++;
    m.irqh <<= 1;
    vic_cycle();
    cia_step(&m.cia1);
    cia_step(&m.cia2);
    m.irqh |= m.irq_line;
}
/* Der VIC haelt den Prozessor nur bei Lesezugriffen an */
static inline void T(void) { do tick(); while (UNLIKELY(m.vic.ba)); }
static inline u8 peek(u16 a) {
    u8 *p = map_read[a >> 12];
    if (UNLIKELY(!p || a < 2)) return io_read(a);
    return p[a & 0xFFF];
}
static inline void TA(u16 a) { m.at = a; T(); }
static inline u8 RD(u16 a) {
    TA(a);
    if (UNLIKELY(touched != 0) && map_read[a >> 12] && !map_rom[a >> 12]) touched[a] |= touched[a] ? 0 : 1;     /* nur Werte von vorher zaehlen */
    return peek(a);
}
void code_written(u16 a);
static inline void poke(u16 a, u8 v) {
    if (UNLIKELY((!map_read[a >> 12] && a >= 0xD000) || a < 2)) { io_write(a, v); return; }
    m.ram[a] = v;
    if (UNLIKELY(touched != 0)) touched[a] |= 2;
    if (UNLIKELY(codemap[a])) code_written(a);
}
static inline void WR(u16 a, u8 v) { tick(); poke(a, v); }
#define PUSH(x) do { u8 p_ = (x); WR(0x100 | c->s, p_); c->s--; } while (0)
static inline u8 pull_(Cpu *c) { c->s++; return RD(0x100 | c->s); }
#define PULL() pull_(c)
#define HOLD() (m.held = 1, m.hold = c->i, m.brk = 1)
void do_brk(Cpu *c, u16 ret);
static inline void jam(Cpu *c) { c->jammed = 1; m.brk = 1; }
#endif
