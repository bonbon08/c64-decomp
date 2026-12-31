/* Diskettenlaufwerk 1541: eigener 6502, zwei VIAs, GCR-Spuren. Laeuft immer bis zum aktuellen C64-Takt nach. */
#include <stdlib.h>
#include <sys/stat.h>
#include "cpu.h"
#include "platform.h"
#include "mos_cycles.h"
#define D m.drv
enum { TRACKS = 84, TRACK_MAX = 7928 };
typedef struct { char name[256], save[1200]; u8 *image, *orig, *plain; size_t size; int is_g64, sectors; u64 id; } Disk;
static Disk disks[16];
static int n_disks, current = -1;
static u8 track[TRACKS][TRACK_MAX];
static int track_len[TRACKS];
static u8 dirty[TRACKS];
static int borrowed;                        /* Vorfuehrung und Netzwerkspiel: nichts auf die Platte schreiben */

static const u8 per_track[43] = {0, 21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21, 19,19,19,19,19,19,19, 18,18,18,18,18,18, 17,17,17,17,17, 17,17,17,17,17,17,17};
static const u8 gcr[16] = {10, 11, 18, 19, 14, 15, 22, 23, 9, 25, 26, 27, 13, 29, 30, 21};
static int zone(int t) { return t < 18 ? 3 : t < 25 ? 2 : t < 31 ? 1 : 0; }
static int offset(int t, int s) { int n = 0; for (int i = 1; i < t; i++) n += per_track[i]; return (n + s) * 256; }

static u8 *put_gcr(u8 *o, const u8 *d, int n) {
    for (; n > 0; n -= 4, d += 4) {
        u64 v = 0;
        for (int i = 0; i < 4; i++) v = v << 10 | gcr[d[i] >> 4] << 5 | gcr[d[i] & 15];
        for (int i = 4; i >= 0; i--) *o++ = v >> i * 8;
    }
    return o;
}
static void encode_d64(const Disk *k) {
    static const int length[4] = {6250, 6666, 7142, 7692};
    int tracks = k->sectors >= 768 ? 40 : 35;
    const u8 *bam = k->image + offset(18, 0);
    u8 id1 = bam[0xA2], id2 = bam[0xA3];
    for (int t = 1; t <= 42; t++) {
        int h = (t - 1) * 2, len = length[zone(t)], n = per_track[t];
        u8 *o = track[h], *base = o;
        memset(o, 0x55, TRACK_MAX);
        track_len[h] = len;
        track_len[h + 1] = 0;
        if (t > tracks) continue;
        int gap = (len - n * 354) / n;
        for (int s = 0; s < n; s++) {
            const u8 *d = k->image + offset(t, s);
            u8 head[8] = {8, s ^ t ^ id1 ^ id2, s, t, id2, id1, 15, 15}, data[260] = {7};
            memset(o, 0xFF, 5); o += 5;
            o = put_gcr(o, head, 8);
            o += 9;
            memset(o, 0xFF, 5); o += 5;
            memcpy(data + 1, d, 256);
            data[257] = 0;
            for (int i = 0; i < 256; i++) data[257] ^= d[i];
            data[258] = data[259] = 0;
            o = put_gcr(o, data, 260);
            o += gap;
            if (o - base > len) break;
        }
    }
}
static int load_g64(const Disk *k) {
    const u8 *p = k->image;
    int n = p[9] < TRACKS ? p[9] : TRACKS;
    for (int i = 0; i < n; i++) {
        u32 at = p[12 + i * 4] | p[13 + i * 4] << 8 | p[14 + i * 4] << 16 | (u32)p[15 + i * 4] << 24;
        track_len[i] = 0;
        if (!at || at + 2 > k->size) continue;
        int len = p[at] | p[at + 1] << 8;
        if (len > TRACK_MAX || at + 2 + len > k->size) continue;
        memcpy(track[i], p + at + 2, len);
        track_len[i] = len;
    }
    return 1;
}
/* --- zurueck von GCR zu Sektoren, fuer Spielstaende --- */
static int bit_at(int h, int pos) { pos %= track_len[h] * 8; return track[h][pos >> 3] >> (7 - (pos & 7)) & 1; }
static int get_bytes(int h, int pos, u8 *out, int n) {
    static i8 back[32];
    if (!back[10]) { memset(back, -1, 32); for (int i = 0; i < 16; i++) back[gcr[i]] = i; }
    for (int i = 0; i < n; i++) {
        int v[2];
        for (int k = 0; k < 2; k++) {
            int b = 0;
            for (int j = 0; j < 5; j++) b = b << 1 | bit_at(h, pos++);
            if ((v[k] = back[b]) < 0) return 0;
        }
        out[i] = v[0] << 4 | v[1];
    }
    return 1;
}
static int decode_track(Disk *k, int h) {
    int t = h / 2 + 1, total = track_len[h] * 8, ones = 0, sector = -1, changed = 0;
    if (h & 1 || !total || offset(t + 1, 0) > k->sectors * 256) return 0;
    for (int pos = 0; pos < total + 4000; pos++) {
        if (bit_at(h, pos)) { ones++; continue; }
        if (ones >= 10) {                       /* der letzte Einser gehoert zum Sync, 0 ist das erste Datenbit */
            u8 b[260];
            if (get_bytes(h, pos, b, 8) && b[0] == 8 && b[3] == t && b[2] < per_track[t]) sector = b[2];
            else if (sector >= 0 && get_bytes(h, pos, b, 258) && b[0] == 7) {
                u8 *d = k->image + offset(t, sector);
                if (memcmp(d, b + 1, 256)) { memcpy(d, b + 1, 256); changed = 1; }
                sector = -1;
            }
        }
        ones = 0;
    }
    return changed;
}
/* Ein Mod hat die Diskette geaendert: in der Kopie auf der Platte steht nur, was das Spiel selbst geschrieben hat */
static void swap_base(u8 *d, const u8 *from, const u8 *to, size_t n) {
    for (size_t at = 0; at < n; at += 256) { size_t len = n - at < 256 ? n - at : 256; if (!memcmp(d + at, from + at, len)) memcpy(d + at, to + at, len); }
}
void disk_flush(void) {
    if (current < 0) return;
    Disk *k = &disks[current];
    int changed = 0;
    for (int h = 0; h < TRACKS; h++) if (dirty[h]) { dirty[h] = 0; if (!k->is_g64) changed |= decode_track(k, h); }
    if (!changed || !k->save[0] || borrowed) return;
    char tmp[1210];
    snprintf(tmp, sizeof tmp, "%s.neu", k->save);
    FILE *f = fopen(tmp, "wb");
    if (!f) { perror(tmp); return; }
    u8 *out = malloc(k->size);
    memcpy(out, k->image, k->size);
    if (k->plain) swap_base(out, k->orig, k->plain, k->size);
    int ok = fwrite(out, 1, k->size, f) == k->size;
    free(out);
    if (fclose(f) || !ok || file_replace(tmp, k->save)) perror(k->save);
}
u8 *disk_to_patch(u64 id, size_t *n) {
    for (int i = 0; i < n_disks; i++) if (disks[i].id == id) {
        Disk *k = &disks[i];
        if (!k->plain) { k->plain = malloc(k->size); memcpy(k->plain, k->orig, k->size); }
        *n = k->size;
        return k->orig;                          /* boot() legt daraus das Abbild an */
    }
    return 0;
}
static void own_copy(Disk *k) {
    size_t n;
    u8 *own = k->save[0] ? res_read(k->save, &n) : 0;
    if (own && n == k->size) { memcpy(k->image, own, n); if (k->plain) swap_base(k->image, k->plain, k->orig, n); }
    free(own);
}
int disk_add(const char *path) {
    if (n_disks == 16) return 0;
    Disk *k = &disks[n_disks];
    if (!(k->image = res_read(path, &k->size))) return 0;
    k->is_g64 = k->size > 684 && !memcmp(k->image, "GCR-1541", 8);
    if (!k->is_g64) {
        if (k->size != 174848 && k->size != 175531 && k->size != 196608 && k->size != 197376) { free(k->image); return 0; }
        k->sectors = k->size >= 196608 ? 768 : 683;
    }
    k->id = fnv(k->image, k->size, FNV);
    k->orig = malloc(k->size);
    memcpy(k->orig, k->image, k->size);
    const char *base = strrchr(path, '/');
    snprintf(k->name, sizeof k->name, "%s", base ? base + 1 : path);
    if (data_dir() && !k->is_g64) {
        snprintf(k->save, sizeof k->save, "%s/%016llx.d64", data_dir(), (unsigned long long)k->id);
        own_copy(k);
    }
    return ++n_disks;
}
void disks_fresh(int original) {
    disk_flush();
    borrowed = original;
    for (int i = 0; i < n_disks; i++) {
        memcpy(disks[i].image, disks[i].orig, disks[i].size);
        if (!original) own_copy(&disks[i]);
    }
    memset(dirty, 0, sizeof dirty);
    current = -1;                               /* disk_insert liest die Spuren neu */
}
/* Folge von: Nummer der Diskette, Block (2 Bytes), 256 Bytes */
u8 *disks_changes(size_t *n) {
    u8 *out = 0;
    size_t room = 0;
    *n = 0;
    for (int i = 0; i < n_disks; i++) for (size_t at = 0; at < disks[i].size; at += 256) {
        size_t len = disks[i].size - at < 256 ? disks[i].size - at : 256;
        if (!memcmp(disks[i].image + at, disks[i].orig + at, len)) continue;
        if (*n + 259 > room) { u8 *more = realloc(out, room = room * 2 + 25900); if (!more) return out; out = more; }
        u8 *o = out + *n;
        o[0] = i; o[1] = at >> 8; o[2] = at >> 16;
        memset(o + 3, 0, 256); memcpy(o + 3, disks[i].image + at, len);
        *n += 259;
    }
    return out;
}
void disks_change(const u8 *d, size_t n) {
    for (; n >= 259; d += 259, n -= 259) {
        size_t at = (size_t)(d[1] | d[2] << 8) << 8;
        if (d[0] >= n_disks || at >= disks[d[0]].size) continue;
        size_t len = disks[d[0]].size - at < 256 ? disks[d[0]].size - at : 256;
        memcpy(disks[d[0]].image + at, d + 3, len);
    }
}
void disk_adopt(void) { if (current >= 0 && !disks[current].is_g64) for (int h = 0; h < TRACKS; h++) decode_track(&disks[current], h); }
int disk_insert(int i) {
    if (i < 0 || i >= n_disks) return 0;
    disk_flush();
    current = i;
    memset(track_len, 0, sizeof track_len);
    memset(dirty, 0, sizeof dirty);
    if (disks[i].is_g64) load_g64(&disks[i]); else encode_d64(&disks[i]);
    D.wprot = m.clk ? 600000 : 0;               /* Wechsel: die Lichtschranke ist fuer eine Weile verdeckt */
    return 1;
}
int disk_count(void) { return n_disks; }
int disk_current(void) { return current; }
const char *disk_name(int i) { return i >= 0 && i < n_disks ? disks[i].name : ""; }
u64 disk_id_of(int i) { return disks[i].id; }
u64 disk_id(void) { return n_disks ? disks[0].id : tape_id(); }
u64 media_id(void) {
    u64 h = fnv(&(u64){tape_id()}, 8, FNV);
    for (int i = 0; i < n_disks; i++) h = fnv(&disks[i].id, 8, h);
    return h;
}
void tracks_state(FILE *f, int save) {
    int now = current;
    if (save) { fwrite(&current, sizeof current, 1, f); fwrite(track, sizeof track, 1, f); fwrite(track_len, sizeof track_len, 1, f); return; }
    disk_flush();
    if (fread(&now, sizeof now, 1, f) != 1) return;
    if (now < n_disks) current = now;
    if (fread(track, sizeof track, 1, f) != 1 || fread(track_len, sizeof track_len, 1, f) != 1) return;
    memset(dirty, 0, sizeof dirty);
}

/* Datei wie die 1541 suchen: "*" beendet den Vergleich, "?" passt immer; ein leeres Muster "*" ist die erste Datei */
u8 *disk_file(const u8 *name, int n, size_t *len) {
    if (current < 0 || !D.attached || disks[current].is_g64) return 0;
    disk_flush();
    const Disk *k = &disks[current];
    if (n && name[0] == '$') return 0;
    for (int i = 0; i < n; i++) if (name[i] == ':') { name += i + 1; n -= i + 1; break; }
    for (int i = 0; i < n; i++) if (name[i] == ',') n = i;
    int t = 18, s = 1, tracks = k->sectors >= 768 ? 40 : 35;
    for (int guard = 0; n && guard < 40 && t >= 1 && t <= tracks && s < per_track[t]; guard++) {
        const u8 *b = k->image + offset(t, s);
        for (int e = 0; e < 8; e++) {
            const u8 *d = b + e * 32;
            if ((d[2] & 0x87) != 0x82) continue;
            int i = 0, ok = 1;
            for (; i < 16; i++) {
                if (i < n && name[i] == '*') break;
                u8 c = d[5 + i];
                if (i >= n) { ok = c == 0xA0; break; }
                if (name[i] == '?' ? c == 0xA0 : name[i] != c) { ok = 0; break; }
            }
            if (!ok) continue;
            u8 *out = malloc(65536 + 512);
            size_t at = 0;
            t = d[3]; s = d[4];
            while (t && at < 65536) {
                if (t > tracks || s >= per_track[t]) { free(out); return 0; }     /* den Fehler soll das echte Laufwerk melden */
                b = k->image + offset(t, s);
                int size = b[0] ? 254 : b[1] > 1 ? b[1] - 1 : 0;
                memcpy(out + at, b + 2, size);
                at += size; t = b[0]; s = b[1];
            }
            *len = at;
            return out;
        }
        t = b[0]; s = b[1];
    }
    return 0;
}

/* --- VIA 6522 --- */
static void irq_check(void) {
    m.drv.irqh = (D.irqh & ~1) | (((D.v1.ifr & D.v1.ier) | (D.v2.ifr & D.v2.ier)) & 0x7F ? 1 : 0);
}
static inline void via_step(Via *v) {
    if (v->t1load) { v->t1load = 0; v->t1 = v->t1ll | v->t1lh << 8; }
    else if (!v->t1--) {
        if (v->t1on) { v->ifr |= 0x40; irq_check(); }
        if (v->acr & 0x40) v->t1load = 1; else v->t1on = 0;
    }
    if (!(v->acr & 0x20) && !v->t2-- && v->t2on) { v->t2on = 0; v->ifr |= 0x20; irq_check(); }
}
static u8 via_read(Via *v, u8 r, u8 in_a, u8 in_b) {
    u8 x;
    switch (r) {
    case 0: v->ifr &= ~0x18; irq_check();
        x = (v->pb & v->ddrb) | (in_b & ~v->ddrb);
        return x;
    case 1: v->ifr &= ~3; irq_check(); /* fallthrough */
    case 15: return (v->pa & v->ddra) | (in_a & ~v->ddra);
    case 2: return v->ddrb;
    case 3: return v->ddra;
    case 4: v->ifr &= ~0x40; irq_check(); return v->t1;
    case 5: return v->t1 >> 8;
    case 6: return v->t1ll;
    case 7: return v->t1lh;
    case 8: v->ifr &= ~0x20; irq_check(); return v->t2;
    case 9: return v->t2 >> 8;
    case 11: return v->acr;
    case 12: return v->pcr;
    case 13: return v->ifr | (v->ifr & v->ier & 0x7F ? 0x80 : 0);
    case 14: return v->ier | 0x80;
    }
    return 0;
}
static void via_write(Via *v, u8 r, u8 x) {
    switch (r) {
    case 0: v->pb = x; v->ifr &= ~0x18; break;
    case 1: v->ifr &= ~3; /* fallthrough */
    case 15: v->pa = x; break;
    case 2: v->ddrb = x; break;
    case 3: v->ddra = x; break;
    case 4: case 6: v->t1ll = x; break;
    case 5: v->t1lh = x; v->t1load = 1; v->t1on = 1; v->ifr &= ~0x40; break;
    case 7: v->t1lh = x; v->ifr &= ~0x40; break;
    case 8: v->t2ll = x; break;
    case 9: v->t2 = v->t2ll | x << 8; v->t2++; v->t2on = 1; v->ifr &= ~0x20; break;
    case 11: v->acr = x; break;
    case 12: v->pcr = x; break;
    case 13: v->ifr &= ~x; break;
    case 14: if (x & 0x80) v->ier |= x & 0x7F; else v->ier &= ~x; break;
    }
    irq_check();
}

/* --- serieller Bus --- */
static inline u8 drv_out(void) { return D.v1.pb & D.v1.ddrb; }
static inline int data_low(void) { return D.data || drv_out() & 2 || (D.atn ^ (drv_out() >> 4 & 1)); }
static inline int clk_low(void) { return D.clkl || drv_out() & 8; }
u8 drive_lines(void) {
    if (!D.attached) return D.clkl | D.data << 1;
    drive_run();
    return clk_low() | data_low() << 1;
}
static void run_to(u64 clk);
/* Die CIA legt einen neuen Wert erst am Ende des Schreibtakts an, das Laufwerk sieht ihn einen Takt spaeter */
void drive_bus(u8 atn, u8 clk, u8 data) {
    run_to(m.clk + 1);
    if (atn != D.atn) {
        u8 rising = D.v1.pcr & 1;
        if (atn == rising) { D.v1.ifr |= 2; irq_check(); }
    }
    D.atn = atn; D.clkl = clk; D.data = data;
}

/* --- Mechanik --- */
static void head_moves(int step) {
    if (step == 1 && D.half < TRACKS - 1) D.half++;
    else if (step == 3 && D.half > 0) D.half--;
}
static inline void spin(void) {
    int len = track_len[D.half];
    D.acc += 4;
    if (D.acc < 16 - D.density) return;
    D.acc -= 16 - D.density;
    if (!len) len = TRACK_MAX;
    if (++D.pos >= (u32)len * 8) D.pos = 0;
    u8 *p = &track[D.half][D.pos >> 3], b = 0x80 >> (D.pos & 7);
    if (D.writing) {
        if (track_len[D.half] && !(D.wprot > 0)) {
            if (D.wshift & 0x80) *p |= b; else *p &= ~b;
            dirty[D.half] = 1;
        }
        D.wshift <<= 1;
        D.sync = 0;
    } else {
        D.shift = D.shift << 1 | (track_len[D.half] && *p & b ? 1 : 0);
        D.sync = (D.shift & 0x3FF) == 0x3FF;
        if (D.sync) { D.bitcnt = 0; return; }
    }
    if (++D.bitcnt == 8) {
        D.bitcnt = 0;
        D.in_latch = D.shift;
        D.wshift = D.v2.pa;
        if (D.soe) {
            D.c.v = 1;
            D.v2.ifr |= 2; irq_check();
        }
    }
}
static inline void dtick(void) {
    D.clk++;
    D.irqh = D.irqh << 1 | (D.irqh & 1);
    via_step(&D.v1);
    via_step(&D.v2);
    if (D.motor) spin();
    if (D.wprot > 0) D.wprot--;
}
static u8 dread(u16 a) {
    if (a & 0x8000) return rom_drive[a & 0x3FFF];
    switch (a & 0x1C00) {
    case 0x1800: {
        u8 in = data_low() | clk_low() << 2 | D.atn << 7;
        /* Geraet 8: beide Bruecken geschlossen */
        return via_read(&D.v1, a & 15, 0xFF, in);
    }
    case 0x1C00: return via_read(&D.v2, a & 15, D.in_latch, (D.sync ? 0 : 0x80) | (D.wprot > 0 && D.wprot < 400000 ? 0 : 0x10));
    }
    return (a & 0x1FFF) < 0x800 ? D.ram[a & 0x7FF] : a >> 8;
}
static void dwrite(u16 a, u8 v) {
    if (a & 0x8000) return;
    switch (a & 0x1C00) {
    case 0x1800: via_write(&D.v1, a & 15, v); return;
    case 0x1C00: {
        u8 r = a & 15, was = D.v2.pb & D.v2.ddrb;
        via_write(&D.v2, r, v);
        if (r == 0 || r == 2) {
            u8 pb = D.v2.pb & D.v2.ddrb;
            head_moves((pb - was) & 3);
            D.motor = pb >> 2 & 1; D.led = pb >> 3 & 1; D.density = pb >> 5 & 3;
        }
        if (r == 12) { D.soe = (v & 0x0E) != 0x0C; D.writing = (v & 0xE0) == 0xC0; }
        return;
    }
    }
    if ((a & 0x1FFF) < 0x800) D.ram[a & 0x7FF] = v;
}

/* --- Prozessor: derselbe Befehlssatz wie im C64, anderer Bus --- */
static inline void T(void) { dtick(); }
static inline u8 RD(u16 a) { dtick(); return dread(a); }
static inline void WR(u16 a, u8 v) { dtick(); dwrite(a, v); }
#define F() RD(c->pc++)
#define PUSH(x) do { u8 p_ = (x); WR(0x100 | c->s, p_); c->s--; } while (0)
static inline u8 pull_(Cpu *c) { c->s++; return RD(0x100 | c->s); }
#define PULL() pull_(c)
#define LATE(t) (D.late = 1)
#define HOLD() (D.held = 1, D.hold = c->i)
static inline void jam(Cpu *c) { c->jammed = 1; }
static void do_brk(Cpu *c, u16 ret) {
    PUSH(ret >> 8); PUSH(ret & 0xFF); PUSH(get_p(c) | 0x30);
    c->i = 1;
    c->pc = RD(0xFFFE); c->pc |= RD(0xFFFF) << 8;
}
static void drive_step(void) {
    Cpu *c = &D.c;
    u8 i = D.held ? D.hold : c->i, mask = D.late ? 4 : 2;
    D.held = D.late = 0;
    if (!i && D.irqh & mask) {
        T(); T();
        PUSH(c->pc >> 8); PUSH(c->pc & 0xFF); PUSH(get_p(c) | 0x20);
        c->i = 1;
        c->pc = RD(0xFFFE); c->pc |= RD(0xFFFF) << 8;
        return;
    }
    u16 ea, base; u8 lo, v;
    switch (F()) {
#include "mos_cases.h"
    }
}
void drive_reset(void) {
    u8 a = D.atn, k = D.clkl, d = D.data;
    int att = D.attached, was = D.wprot;
    memset(&D, 0, sizeof D);
    D.atn = a; D.clkl = k; D.data = d; D.attached = att; D.wprot = was;
    D.half = 34;
    D.v1.t1 = D.v1.t2 = D.v2.t1 = D.v2.t2 = 0xFFFF;
    D.c.i = 1; D.c.s = 0xFF;
    D.c.pc = rom_drive[0x3FFC] | rom_drive[0x3FFD] << 8;
    D.clk = m.clk * 1000000 / CLOCK;
}
/* Ein Befehl laeuft erst, wenn sein letzter Takt vorbei ist: Zugriffe auf den Bus liegen dort und sind so taktgenau */
static void run_to(u64 clk) {
    if (!D.attached || D.c.jammed) return;
    u64 limit = clk * 1000000 / CLOCK;
    while (D.clk < limit) {
        u16 pc = D.c.pc;
        u8 op = pc & 0x8000 ? rom_drive[pc & 0x3FFF] : (pc & 0x1FFF) < 0x800 ? D.ram[pc & 0x7FF] : 0;
        if (D.clk + op_cycles[op] > limit) break;
        drive_step();
    }
}
void drive_run(void) { run_to(m.clk); }
