#define _GNU_SOURCE
/* Speicher, ROMs, Selbststart, Band- und Programmdateien, Speicherstaende */
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "bus.h"
#include "platform.h"
#include "recomp.h"

Machine m;
u8 rom_basic[8192], rom_kernal[8192], rom_char[4096], rom_drive[16384];
u8 codemap[65536 + 4];
u8 *map_read[16], map_rom[16];
u8 joy_more[2], joy_adapter, mouse_on, mouse_x, mouse_y;
int auto_warp = 1;

u64 fnv(const void *p, size_t n, u64 h) {
    for (const u8 *b = p; n--; b++) h = (h ^ *b) * 1099511628211ull;
    return h;
}
u8 *res_read(const char *path, size_t *n) {
    FILE *f = res_open(path, "rb");
    if (!f) return 0;
    size_t cap = 1 << 18, len = 0, got;
    u8 *b = malloc(cap);
    while ((got = fread(b + len, 1, cap - len, f))) if ((len += got) == cap) { if (cap > 1 << 25) break; b = realloc(b, cap *= 2); }
    fclose(f);
    *n = len;
    return b;
}

/* --- ROMs --- */
static int rom_file(const char *dir, const char *const *names, u8 *to, size_t size) {
    for (; *names; names++) {
        char path[1200];
        snprintf(path, sizeof path, "%s/%s", dir, *names);
        size_t n;
        u8 *d = res_read(path, &n);
        if (d && n == size) { memcpy(to, d, size); free(d); return 1; }
        free(d);
    }
    return 0;
}
int roms_load(const char *dir) {
    static const char *const basic[] = {"basic.rom", "C64/basic-901226-01.bin", "C64/basic", "c-64-basic.rom", 0};
    static const char *const kernal[] = {"kernal.rom", "C64/kernal-901227-03.bin", "C64/kernal", "c-64-kernal.rom", 0};
    static const char *const chars[] = {"char.rom", "C64/chargen-901225-01.bin", "C64/chargen", "c-64-chargen.rom", 0};
    static const char *const drive[] = {"drive.rom", "DRIVES/dos1541-325302-01+901229-05.bin", "DRIVES/dos1541", "c-1541.rom", 0};
    int ok = rom_file(dir, basic, rom_basic, 8192) && rom_file(dir, kernal, rom_kernal, 8192) && rom_file(dir, chars, rom_char, 4096);
    if (ok) m.drv.attached = rom_file(dir, drive, rom_drive, 16384);
    return ok;
}

/* --- Speicheraufteilung --- */
void map_update(void) {
    u8 p = (m.port | ~m.ddr) & 7;
    for (int i = 0; i < 16; i++) { map_read[i] = m.ram + (i << 12); map_rom[i] = 0; }
    if ((p & 3) == 3) for (int i = 0; i < 2; i++) { map_read[10 + i] = rom_basic + (i << 12); map_rom[10 + i] = 1; }
    if (p & 2) for (int i = 0; i < 2; i++) { map_read[14 + i] = rom_kernal + (i << 12); map_rom[14 + i] = 1; }
    if (p & 3) { map_read[13] = p & 4 ? 0 : rom_char; map_rom[13] = p & 4 ? 0 : 1; }
}
static u8 port_read(void) {
    u8 in = 0x17;                                   /* Taste am Bandgeraet nicht gedrueckt */
    return (m.port & m.ddr) | (in & ~m.ddr);
}
u8 io_read(u16 a) {
    if (a == 0) return m.ddr;
    if (a == 1) return port_read();
    if (a < 0xD000) return m.ram[a];
    hw_touched = 1;
    switch (a >> 8 & 15) {
    case 0: case 1: case 2: case 3: return vic_read(a & 63);
    case 4: case 5: case 6: case 7: return sid_read(a);
    case 8: case 9: case 10: case 11: return (m.color[a & 0x3FF] & 15) | (m.vic.bus & 0xF0);
    case 12: return cia_read(&m.cia1, 1, a & 15);
    case 13: return cia_read(&m.cia2, 2, a & 15);
    }
    return m.vic.bus;
}
void io_write(u16 a, u8 v) {
    if (a < 2) {
        if (a) m.port = v; else m.ddr = v;
        m.ram[a] = m.vic.bus;
        map_update();
        m.brk = 1;                                  /* der uebersetzte Code prueft die Aufteilung nur am Eingang */
        return;
    }
    switch (a >> 8 & 15) {
    case 0: case 1: case 2: case 3: vic_write(a & 63, v); break;
    case 4: case 5: case 6: case 7: sid_write(a, v); break;
    case 8: case 9: case 10: case 11: m.color[a & 0x3FF] = v & 15; break;
    case 12: cia_write(&m.cia1, 1, a & 15, v); break;
    case 13: cia_write(&m.cia2, 2, a & 15, v); break;
    }
}
void machine_reset(void) {
    int att = m.drv.attached;
    memset(&m, 0, sizeof m);
    m.drv.attached = att;
    /* Einschaltmuster des RAM: 64 Byte Nullen, 64 Byte Einsen */
    for (int i = 0; i < 65536; i++) m.ram[i] = i & 64 ? 0xFF : 0;
    m.port = 0x37; m.ddr = 0x2F;
    vic_reset(); cia_reset(&m.cia1); cia_reset(&m.cia2); sid_reset(); drive_reset();
    m.paddle[0] = m.paddle[1] = m.paddle[2] = m.paddle[3] = 0xFF;
    map_update();
    m.cpu.pc = rom_kernal[0x1FFC] | rom_kernal[0x1FFD] << 8;
    m.cpu.s = 0xFF; m.cpu.i = 1;
    recomp_flush();
}

/* --- T64 und PRG --- */
typedef struct { char name[17]; u8 *data; u32 len; u16 start; } TapeFile;
static TapeFile tape[64];
static int n_tape, tape_at;
static u64 tape_hash;
int tape_present(void) { return n_tape; }
u64 tape_id(void) { return tape_hash; }
static struct { u8 *d; size_t n; u64 id; char name[256]; } raw_tape[16];
static int n_raw;
u8 *tape_to_patch(u64 id, size_t *n) {
    for (int i = 0; i < n_raw; i++) if (raw_tape[i].id == id) { *n = raw_tape[i].n; return raw_tape[i].d; }
    return 0;
}
const char *media_name(void) { return disk_count() ? disk_name(0) : n_raw ? raw_tape[0].name : "Spiel"; }
int tape_add(const char *path) {
    size_t n;
    u8 *d = res_read(path, &n);
    if (!d || n < 3) return 0;
    tape_hash = fnv(d, n, tape_hash ? tape_hash : FNV);
    if (n_raw < 16) {
        const char *base = strrchr(path, '/');
        raw_tape[n_raw].d = d; raw_tape[n_raw].n = n; raw_tape[n_raw].id = fnv(d, n, FNV);
        snprintf(raw_tape[n_raw++].name, 256, "%s", base ? base + 1 : path);
    }
    if (n > 64 && !memcmp(d, "C64", 3)) {
        int entries = d[34] | d[35] << 8;
        if (entries > 64 || !entries) entries = 64;
        for (int i = 0; i < entries && n_tape < 64 && 64u + 32 * i + 32 <= n; i++) {
            const u8 *e = d + 64 + 32 * i;
            if (e[0] != 1 && e[0] != 3) continue;
            u32 at = e[8] | e[9] << 8 | e[10] << 16 | (u32)e[11] << 24;
            u16 start = e[2] | e[3] << 8, end = e[4] | e[5] << 8;
            if (at < 64 || at >= n) continue;
            /* viele Archive nennen ein falsches Ende: es gilt der naechste Eintrag oder das Dateiende */
            u32 stop = n;
            for (int k = 0; k < entries && 64u + 32 * k + 32 <= n; k++) {
                const u8 *o = d + 64 + 32 * k;
                u32 other = o[8] | o[9] << 8 | o[10] << 16 | (u32)o[11] << 24;
                if (o[0] && other > at && other < stop) stop = other;
            }
            u32 len = (u16)(end - start);
            if (!len || len > stop - at || end == 0xC3C6) len = stop - at;
            if (start + len > 65536) len = 65536 - start;
            TapeFile *t = &tape[n_tape++];
            memcpy(t->name, e + 16, 16);
            for (int k = 15; k >= 0 && (t->name[k] == ' ' || !t->name[k]); k--) t->name[k] = 0;
            t->data = d + at; t->len = len; t->start = start;
        }
        return n_tape;
    }
    if (n > 65538) return 0;
    TapeFile *t = &tape[n_tape++];
    t->data = d + 2; t->len = n - 2; t->start = d[0] | d[1] << 8;
    if (t->start + t->len > 65536) t->len = 65536 - t->start;
    return n_tape;
}
int fast_load = 1;
static int tape_find(const u8 *name, int n) {
    for (int k = 0; k < n_tape; k++) {
        TapeFile *t = &tape[(tape_at + k) % n_tape];
        int same = 1;
        for (int i = 0; i < n && i < 16 && name[i] != '*'; i++) if ((u8)t->name[i] != name[i]) same = 0;
        if (same) return (tape_at + k) % n_tape;
    }
    return -1;
}
/* Ersetzt das Laden an der KERNAL-Stelle $F4A5; der Aufrufer sieht dieselben Register wie sonst.
 * Eigene Schnelllader der Spiele kommen hier nicht vorbei und benutzen das nachgebildete Laufwerk. */
int quick_load(void) {
    u8 dev = m.ram[0xBA], n = m.ram[0xB7], name[256], *own = 0;
    const u8 *data;
    size_t len;
    u16 start;
    if (m.cpu.a) return 0;                         /* VERIFY */
    for (int i = 0; i < n; i++) name[i] = m.ram[(u16)((m.ram[0xBB] | m.ram[0xBC] << 8) + i)];
    if (n_tape && (dev == 1 || !disk_count())) {
        int found = tape_find(name, n);
        if (found < 0) {                           /* FILE NOT FOUND; manche Spiele rechnen damit */
            m.ram[0x90] = 0x42;
            m.cpu.a = 4; m.cpu.c = 1;
            goto back;
        }
        tape_at = found;
        TapeFile *t = &tape[tape_at++];
        data = t->data; len = t->len; start = t->start;
    } else if (dev == 8 && fast_load && (own = disk_file(name, n, &len)) && len > 2) {
        data = own + 2; len -= 2; start = own[0] | own[1] << 8;
    } else { free(own); return 0; }
    u16 to = m.ram[0xB9] ? start : m.cpu.x | m.cpu.y << 8;
    for (size_t i = 0; i < len; i++) poke(to + i, data[i]);
    free(own);
    u16 end = to + len;
    m.ram[0xAE] = end; m.ram[0xAF] = end >> 8;
    m.ram[0x90] = 0x40; m.ram[0x93] = 0;
    m.cpu.x = end; m.cpu.y = end >> 8; m.cpu.c = 0; m.cpu.a = end >> 8;
back:
    m.cpu.pc = m.ram[0x100 | (u8)(m.cpu.s + 1)] + (m.ram[0x100 | (u8)(m.cpu.s + 2)] << 8) + 1;
    m.cpu.s += 2;
    m.cpu.i = 0;
    return 1;
}

/* --- Selbststart: tippt am BASIC-Bildschirm LOAD und RUN --- */
static void type_line(const char *s) {
    u16 line = m.ram[0xD1] | m.ram[0xD2] << 8;
    for (int i = 0; i < 40; i++) m.ram[(u16)(line + i)] = 32;
    for (int i = 0; s[i]; i++) m.ram[(u16)(line + i)] = s[i] >= 'A' && s[i] <= 'Z' ? s[i] - 64 : s[i];
    m.ram[0xD3] = 0;
    m.ram[0xD4] = 0;                               /* kein Anfuehrungszeichen-Modus */
    m.ram[0xCF] = 0;                               /* Cursor nicht mitten im Blinken */
    m.ram[0x277] = 13;
    m.ram[0xC6] = 1;
}
extern const char *auto_name;
const char *auto_name = "*";
/* In der Eingabeschleife des Bildschirmeditors ($E5CD) mit leerem Tastaturpuffer und Direktmodus wartet BASIC auf eine Zeile */
void autostart(void) {
    if (!m.autostart || m.cpu.pc < 0xE5CD || m.cpu.pc > 0xE5D4 || !map_rom[14] || m.ram[0xC6] || m.ram[0xCC] || m.ram[0x9D] != 0x80) { m.auto_wait = 0; return; }
    if (++m.auto_wait < 5) return;
    m.auto_wait = 0;
    char cmd[48];
    if (m.autostart == 1) {
        if (n_tape) {
            TapeFile *t = &tape[0];
            if (t->start != 0x0801) snprintf(cmd, sizeof cmd, "LOAD\"\",1,1");
            else snprintf(cmd, sizeof cmd, "LOAD\"\",1");
        } else snprintf(cmd, sizeof cmd, "LOAD\"%.16s\",8,1", auto_name);
        type_line(cmd);
        m.autostart = 2;
    } else {
        /* Liegt am BASIC-Anfang nichts, war es reiner Maschinencode ohne eigene Startzeile */
        if (n_tape && tape[0].start != 0x0801 && !m.ram[0x802]) { snprintf(cmd, sizeof cmd, "SYS%d", tape[0].start); type_line(cmd); }
        else type_line("RUN");
        m.autostart = 0;
    }
}

/* --- Speicherstaende --- */
static const char MAGIC[8] = "C64DEC1";
static void write_all(FILE *f) {
    u32 size = sizeof m;
    u64 id = disk_id();
    fwrite(MAGIC, 8, 1, f); fwrite(&size, 4, 1, f); fwrite(&id, 8, 1, f);
    fwrite(&m, sizeof m, 1, f);
    fwrite(&tape_at, sizeof tape_at, 1, f);
    tracks_state(f, 1);
}
static int read_all(FILE *f) {
    char magic[8]; u32 size; u64 id;
    static Machine got;
    int at, ok = fread(magic, 8, 1, f) == 1 && !memcmp(magic, MAGIC, 8) && fread(&size, 4, 1, f) == 1 && size == sizeof m &&
             fread(&id, 8, 1, f) == 1 && id == disk_id() && fread(&got, sizeof got, 1, f) == 1 && fread(&at, sizeof at, 1, f) == 1;
    if (ok) { m = got; tape_at = at; tracks_state(f, 0); map_update(); recomp_flush(); }
    return ok;
}
int state_fits(const u8 *d, size_t n) {
    u32 size; u64 id;
    if (n < 20 + sizeof m || memcmp(d, MAGIC, 8)) return 0;
    memcpy(&size, d + 8, 4); memcpy(&id, d + 12, 8);
    return size == sizeof m && id == disk_id();
}
int state_save(const char *path) {
    char tmp[1300];
    snprintf(tmp, sizeof tmp, "%s.neu", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    write_all(f);
    int ok = !ferror(f);
    if (fclose(f) || !ok) return 0;
    return !file_replace(tmp, path);
}
int state_load(const char *path) {
    FILE *f = res_open(path, "rb");
    if (!f) return 0;
    int ok = read_all(f);
    fclose(f);
    return ok;
}
int state_pack(u8 **out, size_t *n) {
    FILE *f = open_memstream((char **)out, n);
    if (!f) return 0;
    write_all(f);
    return !fclose(f);
}
int state_unpack(const u8 *d, size_t n) {
    FILE *f = fmemopen((void *)d, n, "rb");
    if (!f) return 0;
    int ok = read_all(f);
    fclose(f);
    return ok;
}

void boot(int original) {
    disks_fresh(original);
    machine_reset();
    tape_at = 0;
    if (disk_count()) disk_insert(0);
    m.autostart = disk_count() || n_tape;
    memset(framebuffer, 0, sizeof framebuffer);
    loading_reset();
}
/* Vorspulen, wenn nichts zu hoeren ist und das Laufwerk dreht oder das Bild leer ist (Entpacken); eine Eingabe beendet es */
static int quiet;
void loading_reset(void) { quiet = 0; }
int loading(void) {
    const u8 *p = framebuffer[0];
    int empty = !m.vic.den_seen || !memcmp(p, p + 1, sizeof framebuffer - 1);
    int idle = !(m.joy[0] | m.joy[1]) && sid_silent() && (empty || (m.drv.attached && m.drv.motor));
    quiet = idle ? quiet + 1 : 0;
    return auto_warp && (m.autostart || quiet > 25);
}
