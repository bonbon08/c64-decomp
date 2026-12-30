/* Verteiler: waehlt je Adresse uebersetzten Code oder den Interpreter */
#include <stdlib.h>
#include "bus.h"
#include "recomp.h"
#include "mods.h"
enum { UNKNOWN, VALID, STALE };
int use_translated = 1, hw_touched;
u64 n_interp, n_native;
static u8 *state;
static Chunk *all;                      /* eingebaute und dazugeladene Stuecke */
static Entry *enter;
static int n_all, n_enter;
int trace_count;
static i32 first[SPACE], *next;         /* Einsprung + 1; mehrere Fassungen je Adresse sind verkettet */
static i32 page_first[256];
static struct { i32 chunk, next; } *page_list;

static void index_all(void) {
    int refs = 0, n = 0;
    free(state); free(next); free(page_list);
    memset(first, 0, sizeof first); memset(page_first, 0, sizeof page_first); memset(codemap, 0, sizeof codemap);
    state = calloc(n_all + 1, 1);
    next = calloc(n_enter + 1, sizeof *next);
    for (int i = n_enter - 1; i >= 0; i--) { next[i] = first[enter[i].addr]; first[enter[i].addr] = i + 1; }
    for (int i = 0; i < n_all; i++) if (all[i].end <= 0x10000) refs += (all[i].end >> 8) - (all[i].start >> 8) + 1;
    page_list = calloc(refs + 1, sizeof *page_list);
    for (int i = 0; i < n_all; i++) {
        const Chunk *k = &all[i];
        const u16 *v = k->var;
        if (k->end > 0x10000) continue;
        for (u32 a = k->start; a < k->end; a++) if (a - k->start == *v) v++; else codemap[a] = 1;
        for (u32 p = k->start >> 8; p <= (k->end - 1) >> 8; p++) {
            page_list[++n].chunk = i; page_list[n].next = page_first[p]; page_first[p] = n;
        }
    }
}
int recomp_add(const Chunk *c, int nc, const Entry *e, int ne) {
    for (int i = 0; i < ne; i++) if (e[i].addr >= SPACE || (int)e[i].chunk >= nc) return 0;
    all = realloc(all, (n_all + nc + 1) * sizeof *all);
    enter = realloc(enter, (n_enter + ne + 1) * sizeof *enter);
    memcpy(all + n_all, c, nc * sizeof *c);
    for (int i = 0; i < ne; i++) enter[n_enter + i] = (Entry){e[i].addr, e[i].chunk + n_all};
    n_all += nc; n_enter += ne;
    return 1;
}
void recomp_init(void) {
    if (!all) recomp_add(chunks, n_chunks, entries, n_entries);
    index_all();
}
/* Was das Programm schon enthaelt, fuer nachbau.py */
int recomp_describe(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fwrite(&n_chunks, 4, 1, f);
    for (int i = 0; i < n_chunks; i++) {
        const Chunk *k = &chunks[i];
        u32 n = 0;
        while (k->var[n] != 0xFFFF) n++;
        u32 h[3] = {k->start, k->end - k->start, n};
        fwrite(h, 4, 3, f); fwrite(k->bytes, 1, h[1], f); fwrite(k->var, 2, n, f);
    }
    fwrite(entries, sizeof *entries, n_entries, f);
    return !fclose(f);
}
void recomp_flush(void) { if (state) memset(state, UNKNOWN, n_all); }
void code_written(u16 a) {
    for (i32 n = page_first[a >> 8]; n; n = page_list[n].next) {
        const Chunk *k = &all[page_list[n].chunk];
        if (a >= k->start && a < k->end) state[page_list[n].chunk] = UNKNOWN;
    }
    m.brk = 1;
}
static const u8 *space(u32 a) {
    if (a < 0x10000) return m.ram + a;
    a &= 0xFFFF;
    return a >= 0xE000 ? rom_kernal + a - 0xE000 : a >= 0xD000 ? rom_char + a - 0xD000 : rom_basic + (a - 0xA000 & 0x1FFF);
}
static int check(int i) {
    const Chunk *k = &all[i];
    const u8 *p = space(k->start);
    const u16 *v = k->var;
    u32 pos = 0, len = k->end - k->start;
    int ok = 1;
    while (ok && pos < len) {           /* veraenderliche Bytes auslassen */
        u32 stop = *v < len ? *v : len;
        ok = !memcmp(p + pos, k->bytes + pos, stop - pos);
        pos = stop + 1;
        if (*v != 0xFFFF) v++;
    }
    return state[i] = ok ? VALID : STALE;
}

/* --- Protokoll ausgefuehrter, noch nicht uebersetzter Befehle --- */
typedef struct { u8 n, (*b)[3]; } Seen;
static Seen *seen;
static FILE *snap;                      /* Speicherabbilder, damit explore.py auch nie gelaufene Zweige findet */
static u8 snap_was[65536], snap_have[256];
static int snap_new;
void trace_start(void) { seen = calloc(SPACE, sizeof *seen); snap = tmpfile(); }
static void trace(u32 a) {
    Seen *s = &seen[a];
    const u8 *p = space(a);
    u8 b[3] = {p[0], p[1], p[2]};
    for (int i = 0; i < s->n; i++) if (!memcmp(s->b[i], b, 3)) return;
    if (s->n == 64) return;
    if (!s->n) snap_new = 1;
    if (!(s->n & s->n - 1)) s->b = realloc(s->b, (s->n ? s->n * 2 : 1) * 3);
    memcpy(s->b[s->n++], b, 3);
    trace_count++;
}
void trace_snapshot(void) {
    if (!snap_new || !snap || ftell(snap) > 32 << 20) return;
    snap_new = 0;
    for (u32 p = 0; p < 256; p++) if (!snap_have[p] || memcmp(snap_was + (p << 8), m.ram + (p << 8), 256)) {
        snap_have[p] = 1;
        memcpy(snap_was + (p << 8), m.ram + (p << 8), 256);
        fwrite(&p, 4, 1, snap); fwrite(m.ram + (p << 8), 256, 1, snap);
    }
    fwrite(&(u32){0xFFFFFFFF}, 4, 1, snap);
}
int trace_save(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    for (u32 a = 0; a < SPACE; a++) for (int i = 0; i < seen[a].n; i++) fprintf(f, "%x %02x%02x%02x\n", a, seen[a].b[i][0], seen[a].b[i][1], seen[a].b[i][2]);
    snap_new = 1;
    trace_snapshot();
    char name[1200];
    snprintf(name, sizeof name, "%s", path);
    char *dot = strrchr(name, '.');
    if (snap && dot && !strcmp(dot, ".txt")) {
        strcpy(dot, ".ram");
        FILE *o = fopen(name, "wb");
        static u8 buf[1 << 16];
        size_t n;
        rewind(snap);
        while (o && (n = fread(buf, 1, sizeof buf, snap))) fwrite(buf, 1, n, o);
        if (o) fclose(o);
        fseek(snap, 0, SEEK_END);
    }
    return !fclose(f);
}

/* --- Bus fuer uebersetzten Code --- */
void bus_tick(void) { T(); }
void bus_tick_at(u16 a) { TA(a); }
u8 bus_read(u16 a) { return RD(a); }
void bus_write(u16 a, u8 v) { WR(a, v); }
u8 bus_pull(Cpu *c) { return pull_(c); }

/* --- Interpreter --- */
void do_brk(Cpu *c, u16 ret) {
    PUSH(ret >> 8); PUSH(ret & 0xFF); PUSH(get_p(c) | 0x30);
    c->i = 1;
    u16 v = m.nmi_wait ? 0xFFFA : 0xFFFE;       /* ein NMI in diesem Augenblick uebernimmt den Vektor */
    if (m.nmi_wait) m.nmi_wait = 0;
    u8 lo = RD(v);
    c->pc = lo | RD(v + 1) << 8;
}
static void interrupt(Cpu *c, int nmi) {
    T(); T();
    PUSH(c->pc >> 8); PUSH(c->pc & 0xFF); PUSH(get_p(c) | 0x20);
    c->i = 1;
    if (m.nmi_wait) { nmi = 1; m.nmi_wait = 0; }
    u16 v = nmi ? 0xFFFA : 0xFFFE;
    u8 lo = RD(v);
    c->pc = lo | RD(v + 1) << 8;
    if (UNLIKELY(calls_on)) call_interrupt();
}
#define F() RD(c->pc++)
#define LATE(t) (m.late = 1)
u32 *interp_count;                      /* --stats: wo der Interpreter arbeitet */
static void interp_step(Cpu *c) {
    u16 ea, base; u8 lo, v;
    switch (F()) {
#include "mos_cases.h"
    }
}

void interp_one(void) { m.held = m.late = m.brk = 0; interp_step(&m.cpu); }

/* --verify N: jedes N-te uebersetzte Stueck noch einmal mit dem Interpreter rechnen und vergleichen */
int verify_every;
static u64 verified, wrong;
static void verify(int k) {
    static Machine before, after;
    before = m;
    all[k].fn(&m.cpu);
    after = m;
    m = before; map_update();
    while (m.clk < after.clk) { m.held = m.late = m.brk = 0; interp_step(&m.cpu); }
    verified++;
    if (m.clk != after.clk || memcmp(&m.cpu, &after.cpu, sizeof m.cpu) || memcmp(m.ram, after.ram, sizeof m.ram)) {
        if (wrong++ < 20) printf("Abweichung im Stueck %05x-%05x: Einsprung %04x, danach %04x statt %04x, Takte %d statt %d\n", all[k].start, all[k].end, before.cpu.pc, after.cpu.pc, m.cpu.pc,
                                 (int)(after.clk - before.clk), (int)(m.clk - before.clk));
    }
    m = after; map_update();
    for (int i = 0; i < n_all; i++) state[i] = UNKNOWN;
}
int verify_result(void) {
    if (verify_every) printf("Geprueft: %llu Stuecke, %llu Abweichungen\n", (unsigned long long)verified, (unsigned long long)wrong);
    return !wrong;
}

void run_frame(void) {
    mods_frame();
    Cpu *c = &m.cpu;
    m.frame_done = 0;
    while (!m.frame_done) {
        if (UNLIKELY(c->jammed)) { T(); continue; }
        u8 i = m.held ? m.hold : c->i, mask = m.late ? 4 : 2;
        m.held = m.late = m.brk = 0;
        if (UNLIKELY(m.nmi_wait) && m.clk > m.nmi_clk) { interrupt(c, 1); continue; }
        if (!i && m.irqh & mask) { interrupt(c, 0); continue; }
        u16 pc = c->pc;
        if (UNLIKELY(snaps_left)) snap_check();
        u32 a = pc | map_rom[pc >> 12] << 16;
        if (UNLIKELY(a == 0x1F4A5) && quick_load()) continue;
        if (LIKELY(map_read[pc >> 12] != 0) && pc < 0xFFFD) {
            if (use_translated) {
                i32 e = first[a];
                for (; e; e = next[e - 1]) {
                    int k = enter[e - 1].chunk;
                    if (state[k] == VALID || (state[k] == UNKNOWN && check(k) == VALID)) { n_native++; if (UNLIKELY(verify_every) && n_native % verify_every == 0) verify(k); else all[k].fn(c); break; }
                }
                if (e) continue;
            }
            if (seen) trace(a);
        }
        n_interp++;
        if (UNLIKELY(interp_count != 0)) interp_count[a]++;
        if (UNLIKELY(calls_on)) {
            u8 op = map_read[pc >> 12] ? map_read[pc >> 12][pc & 0xFFF] : 0;
            interp_step(c);
            call_note(op);
        } else interp_step(c);
    }
    if (seen) trace_snapshot();
    sid_run();
    drive_run();
    if (m.autostart) autostart();
}
