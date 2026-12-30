#ifndef VIDEO_H
#define VIDEO_H
#include "c64.h"
extern int hd, smooth, crt, blend;      /* Vergroesserung 1-8, Kantenglaettung 0/2/4/8/16, Bildschirmzeilen, Farbverlaeufe */
extern int pack_scale;                  /* Massstab des Grafikpakets, 0: keins geladen */
int video_scale(u32 **out, int *w, int *h);
int video_changed(int *from, int *to);  /* seit der letzten Frage geaenderte Zeilen der Ausgabe */
int palette_number(void);
void palette_choose(int n);
/* pack.c */
int pack_load(const char *path);
int pack_dump(const char *path);
int pack_dump_save(void);
void pack_collect(void);                /* nach jedem Bild */
void pack_draw(u32 *px, int w, int h, const u8 *rows);
/* vic.c: Herkunft jedes Bildpunkts, nur wenn verlangt */
enum { L_BACK = 1, L_BORDER = 2, L_SPRITE = 4 };
extern int layers_on;
extern u8 layer[FB_H][FB_W];            /* 0 Grafik, L_BACK Hintergrundfarbe, L_BORDER Rahmen, L_SPRITE | Nummer << 4 */
#endif
