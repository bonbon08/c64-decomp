/* Klang-Export: SID-Zugriffe mit Aufrufkette mitschreiben, Abspielroutinen einzeln laufen lassen, Mitschnitte zu WAV machen */
#include <stdlib.h>
#include "bus.h"
#include "recomp.h"
typedef struct { u64 clk; u16 target; u8 s, a, x, y, irq; } Frame;
static Frame stack[64];
static int depth;
static FILE *out;
/* die letzten Aufrufe: darunter ist die Routine, die ein Lied startet */
typedef struct { u64 clk; u16 target; u8 a, x, y; } Past;
enum { PAST = 1 << 15 };
static Past past[PAST];
static u32 n_past;
int calls_on;
u8 *touched;

int sound_log(const char *path) {
    if (!(out = fopen(path, "wb"))) return 0;
    setvbuf(out, 0, _IOFBF, 1 << 20);
    calls_on = 1;
    use_translated = 0;
    return 1;
}
int sound_done(void) { return !out || !fclose(out); }
static void push(u16 target, int irq) {
    Cpu *c = &m.cpu;
    if (!irq) past[n_past++ % PAST] = (Past){m.clk, target, c->a, c->x, c->y};
    if (depth < 64) stack[depth++] = (Frame){m.clk, target, c->s, c->a, c->x, c->y, irq};
}
/* Nach jedem Befehl: beendete Aufrufe vergessen, neue merken */
void call_note(u8 op) {
    while (depth && m.cpu.s > stack[depth - 1].s) depth--;
    if (op == 0x20) push(m.cpu.pc, 0);
}
/* irq 1: Vektor zeigt direkt auf die Routine, 2: Umweg ueber das KERNAL und $0314 */
void call_interrupt(void) {
    while (depth && m.cpu.s > stack[depth - 1].s) depth--;
    if (m.cpu.pc == 0xFF48 && map_rom[15]) push(m.ram[0x314] | m.ram[0x315] << 8, 2);
    else push(m.cpu.pc, 1);
}
void sound_write(u8 r, u8 v) {
    if (!out) return;
    u8 b[12 + 12 * 10], *p = b + 12;
    int n = 0;
    for (int i = depth; i-- && n < 12; n++, p += 10) {
        const Frame *f = &stack[i];
        u32 ago = m.clk - f->clk > 0xFFFFFFFF ? 0xFFFFFFFF : m.clk - f->clk;
        memcpy(p, &ago, 4); memcpy(p + 4, &f->target, 2);
        p[6] = f->a; p[7] = f->x; p[8] = f->y; p[9] = f->irq;
        if (f->irq) { n++; p += 10; break; }
    }
    memcpy(b, &m.clk, 8); b[8] = r; b[9] = v; b[10] = n; b[11] = 0;
    fwrite(b, p - b, 1, out);
}

/* --- Speicherabbilder an genau bestimmten Takten --- */
typedef struct { u64 clk; unsigned pc; char path[1000]; } Snap;
static Snap *snaps;
int snaps_left;
int snaps_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    Snap s;
    unsigned long long clk;
    while (fscanf(f, "%llu %x %999[^\n]", &clk, &s.pc, s.path) == 3) {
        s.clk = clk;
        snaps = realloc(snaps, (snaps_left + 1) * sizeof s);
        snaps[snaps_left++] = s;
    }
    fclose(f);
    use_translated = 0;
    calls_on = 1;
    return 1;
}
static void snap_write(const char *path) {
    FILE *f = fopen(path, "wb");
    const Cpu *c = &m.cpu;
    u8 e[33] = {c->a, c->x, c->y, m.ddr, m.port};
    e[32] = !!c->n << 7 | !!c->v << 6 | 0x24 | !!c->d << 3 | !!c->z << 1 | !!c->c;
    sid_run();
    memcpy(e + 7, m.sid.r, 25);
    if (!f || fwrite(m.ram, 65536, 1, f) != 1 || fwrite(e, sizeof e, 1, f) != 1) perror(path);
    for (u32 k = 0; f && k < PAST && k < n_past; k++) {
        const Past *p = &past[(n_past - 1 - k) % PAST];
        u32 ago = m.clk - p->clk;
        if (ago > 3 * CLOCK) break;
        u8 b[10] = {ago, ago >> 8, ago >> 16, ago >> 24, p->target, p->target >> 8, p->a, p->x, p->y};
        fwrite(b, 10, 1, f);
    }
    if (f) fclose(f);
}
void snap_check(void) {
    /* Liste ist nach Takten geordnet. Routinen ueber $0314 beginnen erst, wenn das KERNAL die Register gerettet hat. */
    enum { LATE = 200 };
    for (int i = 0; i < snaps_left && snaps[i].clk <= m.clk; i++)
        if (snaps[i].pc == m.cpu.pc && m.clk <= snaps[i].clk + LATE) {
            snap_write(snaps[i].path);
            snaps[i].pc = 0x10000;                  /* erledigt */
        }
    while (snaps_left && (snaps->pc > 0xFFFF || snaps->clk + LATE < m.clk)) { snaps++; snaps_left--; }
}

/* --- Einzelne Routinen aufrufen --- */
void interp_one(void);
static int sub(u16 pc, int kind, u8 a, u8 x, u8 y, u8 p, u32 limit) {
    Cpu *c = &m.cpu;
    u64 end = m.clk + limit;
    c->s = 0xF6;
    u8 s0 = c->s;
#define P(v) (m.ram[0x100 | c->s] = (v), c->s--)
    if (kind) { P(0); P(0); P(0x24); if (kind == 2) { P(0); P(0); P(0); } }
    else { P(0xFF); P(0xFF); }
#undef P
    c->a = a; c->x = x; c->y = y; c->i = 1; c->pc = pc;
    c->n = p >> 7; c->v = p >> 6 & 1; c->d = p >> 3 & 1; c->z = p >> 1 & 1; c->c = p & 1;
    while (c->pc || c->s != s0) {
        const u8 *code = map_read[c->pc >> 12];
        if (m.clk > end || c->jammed || !code || !code[c->pc & 0xFFF]) return 0;      /* haengt, unzulaessig, laeuft in Register oder BRK */
        interp_one();
    }
    return 1;
}
/* ABBILD INIT LIED PLAY ART ABSTAND AUFRUFE KARTE; INIT 0: Zustand des Abbilds weiterspielen */
int sound_call(char **v) {
    FILE *f = fopen(v[0], "rb");
    u8 e[33];
    u32 init = strtoul(v[1], 0, 16), song = atoi(v[2]), play = strtoul(v[3], 0, 16), kind = atoi(v[4]), delta = atoi(v[5]), calls = atoi(v[6]);
    int wait = kind != 0;                       /* 4: normale Routine, die trotzdem Raster oder Zeitgeber abfragt */
    kind &= 3;
    machine_reset();
    if (!f || fread(m.ram, 65536, 1, f) != 1 || fread(e, sizeof e, 1, f) != 1) { perror(v[0]); return 1; }
    fclose(f);
    recomp_flush();
    vic_write(0x11, 0x0B);
    cia_write(&m.cia1, 1, 13, 0x7F); cia_write(&m.cia2, 2, 13, 0x7F);
    if (!init) for (int r = 0; r < 25; r++) sid_write(r, e[7 + r]);
    io_write(0, e[3]); io_write(1, e[4]);
    touched = calloc(65536, 1);
    if (init && !sub(init, 0, song, e[5], e[6], 0, 5000000)) { printf("fehler init\n"); return 0; }
    u64 t0 = m.clk + delta;
    printf("start %llu\n", (unsigned long long)t0);
    static u64 seen[1 << 17]; static u32 when[1 << 17];
    u32 n;
    for (n = 0; n < calls; n++) {
        u64 due = t0 + (u64)n * delta;
        if (wait) while (m.clk < due) T();      /* Interrupt-Routinen fragen Raster und Zeitgeber ab */
        else if (m.clk < due) m.clk = due;      /* sonst steht der Rechner dazwischen still */
        if (!sub(play, kind, e[0], e[1], e[2], e[32], delta * 4 > 80000 ? delta * 4 : 80000)) { printf("fehler play %u\n", n); break; }
        u64 h = FNV, word;
        for (u32 i = 0; i < 65536; i += 8) { memcpy(&word, m.ram + i, 8); h = (h ^ word) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
        h |= 1;
        u32 k = h >> 40 & 0x1FFFF;
        while (seen[k] && seen[k] != h) k = k + 1 & 0x1FFFF;
        if (seen[k]) { printf("schleife %u %u\n", when[k], n); n++; break; }
        if (n < 1 << 16) { seen[k] = h; when[k] = n; }
    }
    printf("aufrufe %u\nende %llu\n", n, (unsigned long long)m.clk);
    if (!(f = fopen(v[7], "wb")) || fwrite(touched, 65536, 1, f) != 1 || fwrite(m.ram, 65536, 1, f) != 1) { perror(v[7]); return 1; }
    return fclose(f) || !sound_done();
}

/* MITSCHNITT WAV STIMMEN VON BIS: rechnet mitgeschriebene SID-Zugriffe neu, auch einzelne Stimmen */
int sound_render(char **v, void (*head)(FILE *, u32)) {
    FILE *f = fopen(v[0], "rb"), *w = fopen(v[1], "wb");
    u64 from = strtoull(v[3], 0, 10), to = strtoull(v[4], 0, 10);
    if (!f || !w) { perror(f ? v[1] : v[0]); return 1; }
    setvbuf(f, 0, _IOFBF, 1 << 20);
    voice_mask = atoi(v[2]);
    m.clk = 0;
    sid_reset();
    head(w, 0);
    u32 bytes = 0;
    static i16 buf[4096];
    for (int more = 1; more; ) {
        u8 b[12];
        u64 t = to;
        if (fread(b, 12, 1, f) == 1) { memcpy(&t, b, 8); fseek(f, b[10] * 10, SEEK_CUR); } else more = 0;
        if (t >= to) { t = to; more = 0; }
        while (m.clk < t) {
            audio_on = m.clk >= from;
            u64 stop = audio_on || t < from ? t : from;
            m.clk = stop - m.clk > 20000 ? m.clk + 20000 : stop;
            sid_run();
            for (int n; (n = audio_take(buf, 4096)); bytes += n * 2) fwrite(buf, 2, n, w);
        }
        if (more) sid_write(b[8], b[9]);
    }
    head(w, bytes);
    fclose(f);
    return fclose(w) != 0;
}
