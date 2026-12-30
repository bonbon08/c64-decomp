#ifndef RECOMP_H
#define RECOMP_H
#include "c64.h"
/* Adressraum der Stuecke: 0-FFFF RAM, 1A000-1FFFF ROM */
enum { SPACE = 0x20000 };
typedef struct { u32 start, end; void (*fn)(Cpu *); const u8 *bytes; const u16 *var; } Chunk;
typedef struct { u32 addr, chunk; } Entry;
extern const Chunk chunks[];
extern const int n_chunks;
extern const Entry entries[];
extern const int n_entries;
extern int use_translated, hw_touched;
extern u64 n_interp, n_native;          /* Befehle im Interpreter, Aufrufe uebersetzter Stuecke */
void recomp_init(void);                 /* auch nach recomp_add */
int recomp_add(const Chunk *c, int nc, const Entry *e, int ne);
int recomp_describe(const char *path);
extern const Embedded tools[];          /* Uebersetzer als Python-Quelltext und die C-Koepfe, fuer learn.c */
extern const unsigned long long build_id;
extern int trace_count;
void recomp_flush(void);                /* RAM wurde am Bus vorbei geaendert */
void trace_start(void);
void trace_snapshot(void);
int trace_save(const char *path);
#endif
