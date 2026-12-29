/* Umgebung des uebersetzten Codes. Die Buszugriffe sind Aufrufe statt eingebetteter Code: das baut zehnmal schneller. */
#include "cpu.h"
void bus_tick(void), bus_tick_at(u16 a), bus_write(u16 a, u8 v), do_brk(Cpu *c, u16 ret), jam(Cpu *c);
u8 bus_read(u16 a), bus_pull(Cpu *c);
#define T bus_tick
#define TA bus_tick_at
#define RD bus_read
#define WR bus_write
#define PUSH(x) do { u8 p_ = (x); WR(0x100 | c->s, p_); c->s--; } while (0)
#define PULL() bus_pull(c)
#define V(a) (TA(a), m.ram[a])
/* Unterbrechungen fragt der 6510 im vorletzten Takt ab */
#define ATTENTION ((m.irqh & 2) | m.brk | m.nmi_wait)
#define HOLD() (m.held = 1, m.hold = c->i, m.brk = 1)
#define LATE(t) if (UNLIKELY(ATTENTION)) { m.late = 1; c->pc = t; return; }
#define NEXT(t) if (UNLIKELY(ATTENTION)) { c->pc = t; return; }
#define GOTO(t, label) do { if (UNLIKELY(ATTENTION)) { c->pc = t; return; } goto label; } while (0)
