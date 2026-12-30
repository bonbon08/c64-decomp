#ifndef LAYERS_H
#define LAYERS_H
#include "video.h"
/* Zutaten des Bilds fuer Grafikpakete, nur mit layers_on gefuellt */
typedef struct { u32 data; u16 x; u8 on, row, mode, c[3]; } SpriteRow;      /* mode: 1 mehrfarbig, 2 doppelt breit, 4 doppelt hoch, 8 hinter der Grafik */
typedef struct { u8 rc, xs, display; SpriteRow s[8]; } RowInfo;
extern RowInfo rows_info[FB_H];
extern u8 under[FB_H][FB_W];            /* Bild ohne Sprites */
extern u8 cover[FB_H][FB_W];            /* 0x10 Vordergrund, dazu oberster Sprite + 1 */
#endif
