/* Grafikpakete: Zeichen (8 x 8) und Sprites (24 x 21) erkennen, mitschneiden und durch feinere Bilder ersetzen */
#include <stdlib.h>
#include "layers.h"
int pack_scale;
typedef struct { u64 key; int w, h; const u32 *px; } Image;       /* ARGB */
static Image *table;                    /* offen adressiert */
static u32 table_size, n_images;
static const char *dump_path;

static Image *find(u64 key) {
    if (!table_size) return 0;
    u32 i = key & (table_size - 1);
    while (table[i].key && table[i].key != key) i = (i + 1) & (table_size - 1);
    return &table[i];
}
static void add(u64 key, int w, int h, const u32 *px) {
    if ((n_images + 1) * 2 > table_size) {
        Image *old = table;
        u32 n = table_size;
        table_size = n ? n * 2 : 4096;
        table = calloc(table_size, sizeof *table);
        for (u32 i = 0; i < n; i++) if (old[i].key) *find(old[i].key) = old[i];
        free(old);
    }
    *find(key) = (Image){key, w, h, px};
    n_images++;
}
/* --- Erkennen --- */
static int cell_at(int y, int c, int *x, u64 *key) {     /* Zeile y ist die oberste des Zeichens in Spalte c */
    const RowInfo *r = &rows_info[y];
    if (y + 8 > FB_H || r->rc || !r->display) return 0;
    for (int j = 1; j < 8; j++) if (r[j].rc != j || !r[j].display || r[j].xs != r->xs) return 0;
    *x = 32 + r->xs + c * 8;
    const u8 *p = under[y] + *x;
    int same = 1;
    u64 h = FNV;
    for (int j = 0; j < 8; j++, p += FB_W) { h = fnv(p, 8, h); for (int i = 0; i < 8; i++) same &= p[i] == under[y][*x]; }
    *key = h | 1;
    return !same;
}
typedef struct { u8 n, tall, ok; int x, y; u8 mode, c[3]; u32 data[21]; u64 key; } Shape;
static Shape shapes[256];
static u8 owner[FB_H][8];               /* Sprite-Zeile -> Form + 1 */
static int n_shapes;
static void find_shapes(void) {
    n_shapes = 0;
    memset(owner, 0, sizeof owner);
    for (int n = 0; n < 8; n++) for (int y = 0; y < FB_H; y++) {
        const SpriteRow *s = &rows_info[y].s[n];
        if (!s->on || s->row || n_shapes == 255 || (y && rows_info[y - 1].s[n].on && !rows_info[y - 1].s[n].row)) continue;
        Shape *k = &shapes[n_shapes];
        *k = (Shape){.n = n, .tall = s->mode & 4 ? 2 : 1, .ok = 1, .x = s->x, .y = y, .mode = s->mode, .c = {s->c[0], s->c[1], s->c[2]}};
        for (int row = 0; row < 21 && k->ok; row++) for (int j = 0; j < k->tall; j++) {
            int Y = y + row * k->tall + j;
            const SpriteRow *t = Y < FB_H ? &rows_info[Y].s[n] : 0;
            if (!t || !t->on || t->row != row || t->x != s->x || t->mode != s->mode || t->c[1] != s->c[1] || (s->mode & 1 && (t->c[0] != s->c[0] || t->c[2] != s->c[2]))) { k->ok = 0; break; }
            k->data[row] = t->data;
        }
        if (!k->ok) continue;
        if (!(k->mode & 1)) k->c[0] = k->c[2] = 0;
        k->key = fnv(k->data, sizeof k->data, fnv(k->c, 3, FNV ^ (k->mode & 1))) | 1;
        n_shapes++;
        for (int Y = y; Y < y + 21 * k->tall; Y++) owner[Y][n] = n_shapes;
    }
}
static void shape_pixels(const Shape *k, u32 *o) {
    for (int y = 0; y < 21; y++) for (int x = 0; x < 24; x++) {
        int v = k->mode & 1 ? k->data[y] >> (22 - (x & ~1)) & 3 : (k->data[y] >> (23 - x) & 1) * 2;      /* 01: $D025, 10: eigene Farbe, 11: $D026 */
        o[y * 24 + x] = v ? 0xFF000000 | palette[k->c[v == 1 ? 0 : v == 2 ? 1 : 2]] : 0;
    }
}
/* --- Mitschneiden --- */
int pack_dump(const char *path) { dump_path = path; layers_on = 2; return 1; }
void pack_collect(void) {
    if (!dump_path) return;
    find_shapes();
    for (int i = 0; i < n_shapes; i++) {
        u32 *px;
        Image *e = find(shapes[i].key);
        if ((e && e->key) || !(px = malloc(24 * 21 * 4))) continue;
        shape_pixels(&shapes[i], px);
        add(shapes[i].key, 24, 21, px);
    }
    for (int y = 0; y < FB_H; y++) for (int c = 0; c < 40; c++) {
        int x; u64 key;
        if (!cell_at(y, c, &x, &key)) continue;
        Image *e = find(key);
        if (e && e->key) continue;
        u32 *px = malloc(64 * 4);
        for (int j = 0; j < 64; j++) px[j] = 0xFF000000 | palette[under[y + j / 8][x + j % 8] & 15];
        add(key, 8, 8, px);
    }
}
int pack_dump_save(void) {
    if (!dump_path) return 1;
    FILE *f = fopen(dump_path, "wb");
    if (!f) return 0;
    fwrite("C6DP", 4, 1, f); fwrite(&n_images, 4, 1, f);
    for (u32 i = 0; i < table_size; i++) if (table[i].key) {
        fwrite(&table[i].key, 8, 1, f); fwrite(&(u32){table[i].w}, 4, 1, f); fwrite(&(u32){table[i].h}, 4, 1, f);
        fwrite(table[i].px, 4, table[i].w * table[i].h, f);
    }
    return !fclose(f);
}
/* --- Ersetzen --- */
int pack_load(const char *path) {
    size_t n, at = 12;
    u8 *d = res_read(path, &n);
    u32 count, scale;
    if (!d || n < 12 || memcmp(d, "C6PK", 4)) { free(d); return 0; }
    memcpy(&scale, d + 4, 4); memcpy(&count, d + 8, 4);
    if (scale < 1 || scale > 8) { free(d); return 0; }
    if (pack_scale) { free(table); table = 0; table_size = n_images = 0; }      /* ein Mod ersetzt das eingebaute Paket */
    for (u32 i = 0; i < count; i++) {
        u64 key; u32 w, h;
        if (at + 16 > n) return 0;
        memcpy(&key, d + at, 8); memcpy(&w, d + at + 8, 4); memcpy(&h, d + at + 12, 4);
        size_t bytes = (size_t)w * h * scale * scale * 4;
        if (!key || !((w == 8 && h == 8) || (w == 24 && h == 21)) || at + 16 + bytes > n) return 0;
        u32 *px = malloc(bytes);
        memcpy(px, d + at + 16, bytes);
        if (!find(key) || !find(key)->key) add(key, w, h, px); else free(px);
        at += 16 + bytes;
    }
    free(d);
    pack_scale = scale;
    layers_on = 1;
    return 1;
}
static void lay(u32 *to, u32 c) {            /* deckend oder halb durchsichtig darueber */
    u32 a = c >> 24;
    if (a == 255) *to = c & 0xFFFFFF;
    else if (a) {
        u32 b = *to, g = ((c >> 8 & 255) * a + (b >> 8 & 255) * (255 - a)) / 255, r = ((c >> 16 & 255) * a + (b >> 16 & 255) * (255 - a)) / 255, bl = ((c & 255) * a + (b & 255) * (255 - a)) / 255;
        *to = r << 16 | g << 8 | bl;
    }
}
/* Setzt das Bild aus seinen Schichten neu zusammen: Grafik, Sprites 7 bis 0, Rahmen. Unveraendert bleibt, was zu keinem Bild des Pakets gehoert. */
void pack_draw(u32 *px, int w, int h, const u8 *rows) {
    int s = pack_scale;
    static u8 own[FB_H][FB_W];               /* Zeichenzelle mit eigenem Bild */
    static u8 mine[FB_H][8];
    (void)h; (void)rows;
    memset(own, 0, sizeof own); memset(mine, 0, sizeof mine);
    find_shapes();
    int any = 0;
    for (int y = 0; y < FB_H; y++) for (int n = 0; n < 8; n++) if (owner[y][n]) { Image *e = find(shapes[owner[y][n] - 1].key); if (e && e->key) mine[y][n] = 1, any = 1; }
#define AT(X, Y) px[(size_t)(Y) * w + (X)]
    /* 1: wo ein Sprite mit eigenem Bild steht oder stehen koennte, zuerst die Grafik darunter */
    if (any) for (int y = 0; y < FB_H; y++) for (int x = 0; x < FB_W; x++) {
        int top = cover[y][x] & 15;
        if (top && mine[y][top - 1] && !(layer[y][x] & L_BORDER)) { u32 c = palette[under[y][x] & 15]; for (int j = 0; j < s; j++) for (int i = 0; i < s; i++) AT(x * s + i, y * s + j) = c; }
    }
    /* 2: Zeichen */
    for (int y = 0; y < FB_H; y++) for (int c = 0; c < 40; c++) {
        int x; u64 key;
        if (!cell_at(y, c, &x, &key)) continue;
        Image *e = find(key);
        if (!e || !e->key || e->w != 8) continue;
        for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) {
            u8 l = layer[y + j][x + i], top = cover[y + j][x + i] & 15;
            if (l & L_BORDER || (l & L_SPRITE && !mine[y + j][top - 1])) continue;      /* fremder Sprite davor */
            for (int b = 0; b < s; b++) for (int a = 0; a < s; a++) lay(&AT((x + i) * s + a, (y + j) * s + b), e->px[((j * s + b) * 8 + i) * s + a]);
        }
    }
    /* 3: Sprites von hinten nach vorn */
    for (int n = 7; any && n >= 0; n--) for (int k = 0; k < n_shapes; k++) {
        const Shape *q = &shapes[k];
        Image *e = q->n == n ? find(q->key) : 0;
        if (!e || !e->key || e->w != 24) continue;
        int wide = q->mode & 2 ? 2 : 1, left = q->x + 8;             /* Sprite-Punkt 24 liegt in Spalte 32 */
        if (q->x >= 480) left -= 504;
        for (int y = 0; y < 21 * q->tall; y++) for (int x = 0; x < 24 * wide; x++) {
            int X = left + x, Y = q->y + y;
            if (X < 0 || X >= FB_W || Y >= FB_H || layer[Y][X] & L_BORDER || (q->mode & 8 && cover[Y][X] & 16)) continue;
            int top = cover[Y][X] & 15;
            if (top && top - 1 < n && !mine[Y][top - 1]) continue;
            for (int b = 0; b < s; b++) for (int a = 0; a < s; a++) lay(&AT(X * s + a, Y * s + b), e->px[(size_t)((y * s + b) / q->tall) * 24 * s + (x * s + a) / wide]);
        }
    }
}
