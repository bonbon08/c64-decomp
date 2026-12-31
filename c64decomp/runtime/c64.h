#ifndef C64_H
#define C64_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t i8; typedef int16_t i16; typedef int32_t i32; typedef int64_t i64;
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

enum { FB_W = 384, FB_H = 272, CLOCK = 985248, LINES = 312, LINE_CYCLES = 63, FRAME_CYCLES = LINES * LINE_CYCLES, RATE = 48000 };

typedef struct { u8 a, x, y, s, n, v, z, c, i, d, jammed; u16 pc; } Cpu;

typedef struct {
    u8 r[64];
    u16 line, vc, vcbase;
    u8 cyc, rc, vmli, display, den_seen, irq, vborder, mborder, ba_run, ba, bus, line_irq_done;
    u8 chars[40], cols[40];
    /* Grafikfolge */
    u8 g, g_next, gc, gc_next, gcol, gcol_next, mcflop, mcbits, pend_g, pend_c, pend_col, xs, m11, m16, m16late;
    /* Sprites */
    u8 dma, disp, expand, shift_on, xflop[8], mflop[8], mbits[8], mc[8], mcbase[8], ptr[8], left[8];
    u32 data[8], sreg[8];
    u8 coll_ss, coll_sb;
    u8 lut[48];                     /* Farbquelle -> Farbe: 0-15 fest, ab 0x20 Register */
} Vic;

typedef struct {
    u8 pra, prb, ddra, ddrb, icr, imr, cra, crb, sdr, irq;
    u16 ta, tb, la, lb;
    u32 delay, feed;
    u8 tod[4], alarm[4], latch[4], tod_latched, tod_run, pb67;
    u32 tod_count;
} Cia;

typedef struct { u32 acc, noise; u16 rate; u8 env, expo, expo_period, state, hold; } Voice;
typedef struct { u8 r[32]; Voice v[3]; u64 clk; i32 low, band; i32 box, box_n; u32 phase; u8 last; u64 last_clk; } Sid;

typedef struct { u8 pa, pb, ddra, ddrb, acr, pcr, ifr, ier, t1ll, t1lh, t1on, t2ll, t2on, ca1; u16 t1, t2; u8 t1load; } Via;
typedef struct {
    Cpu c;
    u8 ram[2048];
    Via v1, v2;
    u64 clk, limit;             /* in Laufwerkstakten */
    u8 irqh, in_latch, soe, bitcnt, sync, writing, wshift, late, hold, held;
    u16 shift;
    u32 pos;                    /* Bitstelle auf der Spur */
    int acc, half, density, motor, led, attached, wprot;
    u8 atn, clkl, data;         /* Leitungen, wie sie der C64 zieht: 1 = niedrig */
} Drive;

typedef struct {
    Cpu cpu;
    u64 clk;
    u8 ram[65536], color[1024];
    u8 port, ddr, irqh, irq_line, nmi_line, nmi_wait, brk, late, hold, held, restore, frame_done;
    u64 nmi_clk;
    u16 at;                         /* Adresse, die der Prozessor gerade lesen will */
    u32 frame;
    Vic vic;
    Cia cia1, cia2;
    Sid sid;
    Drive drv;
    u8 keys[8], joy[2], paddle[4];
    int autostart, auto_wait;
} Machine;
extern Machine m;

/* Bestandteile, die nicht in den Speicherstand gehoeren */
extern u8 rom_basic[8192], rom_kernal[8192], rom_char[4096], rom_drive[16384];
extern u8 framebuffer[FB_H][FB_W];      /* Farbnummern */
extern u8 codemap[65536 + 4];           /* 1: Byte gehoert zu uebersetztem Code */
extern int sid_8580;
/* Eingaben der letzten Meile: werden je Bild gesetzt und stehen deshalb nicht im Speicherstand */
extern u8 joy_more[2], joy_adapter;     /* Spieler 3 und 4 am Vier-Spieler-Adapter (Userport) */
extern u8 mouse_on, mouse_x, mouse_y;   /* 1351 an Port 1, Zaehlerstaende */

/* machine.c */
int roms_load(const char *folder);
void machine_reset(void);
void run_frame(void);
u8 io_read(u16 a);
void io_write(u16 a, u8 v);
void map_update(void);
extern u8 *map_read[16];                /* 0: Ein-/Ausgabe */
extern u8 map_rom[16];                  /* 1: hier liegt ROM */
void autostart(void);
int program_inject(const u8 *d, size_t n);
int state_save(const char *path);
int state_load(const char *path);
int state_pack(u8 **out, size_t *n);
int state_unpack(const u8 *d, size_t n);
int state_fits(const u8 *d, size_t n);       /* Speicherstand dieses Spiels und dieser Fassung? */
u8 *disk_to_patch(u64 id, size_t *n);        /* Abbild zum Aendern vor dem Start, 0: nicht dabei */
u8 *tape_to_patch(u64 id, size_t *n);
u64 disk_id_of(int i);
const char *media_name(void);
void code_written(u16 a);
void boot(int original);                /* neu starten; original: Disketten wie ausgeliefert, nichts wird gesichert */
int loading(void);                      /* lohnt sich Vorspulen? einmal je Bild fragen */
void loading_reset(void);
extern int auto_warp;
u64 fnv(const void *p, size_t n, u64 h);
#define FNV 1469598103934665603ull

/* vic.c */
void vic_cycle(void);
u8 vic_read(u8 r);
void vic_write(u8 r, u8 v);
void vic_reset(void);
extern const u32 *palette;
extern const u32 palettes[][16];
extern const char *const palette_names[];
extern int n_palettes;

/* cia.c */
void cia_step(Cia *c);
u8 cia_read(Cia *c, int n, u8 r);
void cia_write(Cia *c, int n, u8 r, u8 v);
void cia_reset(Cia *c);
void cia_flag(Cia *c);
void lines_update(void);                /* IRQ/NMI neu bestimmen */

/* sid.c */
void sid_reset(void);
void sid_run(void);
u8 sid_read(u8 r);
void sid_write(u8 r, u8 v);
int audio_take(i16 *out, int max);
int sid_silent(void);
extern int audio_on, voice_mask;

/* sound.c */
int sound_log(const char *path);
int sound_done(void);
void sound_write(u8 r, u8 v);
void call_note(u8 op);
void call_interrupt(void);
int snaps_load(const char *path);
void snap_check(void);
int sound_call(char **v);
int sound_render(char **v, void (*head)(FILE *, u32));
extern int calls_on, snaps_left;
extern u8 *touched;                     /* 1: gelesen, 2: geschrieben */

/* drive.c */
void drive_reset(void);
void drive_run(void);                   /* bis zum jetzigen C64-Takt */
void drive_bus(u8 atn, u8 clk, u8 data);
u8 drive_lines(void);                   /* Bit 0: CLK niedrig, Bit 1: DATA niedrig */
int disk_insert(int index);
int disk_add(const char *path);
int disk_count(void), disk_current(void);
const char *disk_name(int i);
u8 *disk_file(const u8 *name, int n, size_t *len);
void disk_flush(void);                  /* Geschriebenes sichern */
void disks_fresh(int original);
u8 *disks_changes(size_t *n);            /* was seit dem Auslieferungszustand geschrieben wurde (malloc) */
void disks_change(const u8 *d, size_t n);
void disk_adopt(void);                  /* Sektoren aus den Spuren neu lesen */
u64 disk_id(void);                      /* Kennung des Spiels: erste Diskette, sonst das Band */
u64 media_id(void);                     /* alle Datentraeger im Auslieferungszustand */
void tracks_state(FILE *f, int save);

/* T64 und PRG */
int tape_add(const char *path);
int tape_present(void);
u64 tape_id(void);
int quick_load(void);
extern int fast_load;

/* main.c */
typedef struct { const char *name; const u8 *data, *end; } Embedded;
extern const Embedded embedded[];
extern const char *const embedded_args[];
extern const unsigned long long runtime_id;    /* gleich bei gleicher Laufzeit */
FILE *res_open(const char *path, const char *mode);
u8 *res_read(const char *path, size_t *n);
const char *data_dir(void);

/* script.c */
int script_load(const char *path);
void script_step(u32 frame);
extern int script_hit;
int recording(void);
int script_record(const char *path);     /* Eingaben im Fenster als Skript mitschreiben */
void script_note(u32 frame);
void script_record_end(u32 frame);
void key_set(int k, int on);
int key_code(const char *name);         /* Matrixplatz 0-63, 64 = Restore, -1 = unbekannt */
extern u32 script_last;
extern u32 script_from, script_to;      /* Vorfuehrung: Zeilen "start" und "end" */
#endif
