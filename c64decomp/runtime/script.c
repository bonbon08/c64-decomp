/* Eingabeskript: "BILD joy2 left fire", "BILD joy2", "BILD key space", "BILD down f1", "BILD up f1", "BILD disk 2", "BILD type text" */
#include <stdlib.h>
#include <strings.h>
#include "c64.h"
void recomp_flush(void);
static const char *const names[65] = {
    "del", "return", "crsrright", "f7", "f1", "f3", "f5", "crsrdown", "3", "w", "a", "4", "z", "s", "e", "lshift",
    "5", "r", "d", "6", "c", "f", "t", "x", "7", "y", "g", "8", "b", "h", "u", "v", "9", "i", "j", "0", "m", "k", "o", "n",
    "plus", "p", "l", "minus", "period", "colon", "at", "comma", "pound", "star", "semicolon", "home", "rshift", "equal", "arrowup", "slash",
    "1", "arrowleft", "ctrl", "2", "space", "cbm", "q", "stop", "restore"};
typedef struct { u32 frame; char text[60]; } Line;
static Line *lines;
static int n_lines, at;
int script_hit;                         /* in diesem Schritt kam eine Joystickzeile */
u32 script_last, script_from, script_to;
int key_code(const char *name) {
    for (int i = 0; i < 65; i++) if (!strcasecmp(name, names[i])) return i;
    return -1;
}
void key_set(int k, int on) {
    if (k == 64) { m.restore = on; lines_update(); }
    else if (k >= 0) { if (on) m.keys[k >> 3] |= 1 << (k & 7); else m.keys[k >> 3] &= ~(1 << (k & 7)); }
}
static void add(u32 frame, const char *text) {
    if (!(n_lines & 255)) lines = realloc(lines, (n_lines + 256) * sizeof *lines);
    int i = n_lines++;
    while (i > 0 && lines[i - 1].frame > frame) { lines[i] = lines[i - 1]; i--; }
    lines[i].frame = frame;
    snprintf(lines[i].text, sizeof lines[i].text, "%s", text);
    if (frame > script_last) script_last = frame;
}
int script_load(const char *path) {
    FILE *f = res_open(path, "r");
    if (!f) return 0;
    char row[256], t[80];
    while (fgets(row, sizeof row, f)) {
        char *p;
        u32 n = strtoul(row, &p, 10);
        if (p == row) continue;
        while (*p == ' ') p++;
        p[strcspn(p, "#\r\n")] = 0;
        if (!strncmp(p, "start", 5)) script_from = n;
        else if (!strncmp(p, "end", 3)) script_to = n;
        else if (!strncmp(p, "key ", 4)) {
            snprintf(t, sizeof t, "down %.40s", p + 4); add(n, t);
            snprintf(t, sizeof t, "up %.40s", p + 4); add(n + 4, t);
        } else if (!strncmp(p, "type ", 5)) {
            for (char *c = p + 5; *c; c++, n += 6) {
                char k[2] = {*c, 0};
                const char *name = *c == ' ' ? "space" : *c == ',' ? "comma" : *c == '.' ? "period" : *c == '/' ? "return" : k;
                snprintf(t, sizeof t, "down %s", name); add(n, t);
                snprintf(t, sizeof t, "up %s", name); add(n + 3, t);
            }
        } else add(n, p);
    }
    fclose(f);
    return 1;
}
void script_step(u32 frame) {
    script_hit = 0;
    while (at > 0 && lines[at - 1].frame > frame) at--;
    for (; at < n_lines && lines[at].frame <= frame; at++) {
        char w[60];
        snprintf(w, sizeof w, "%s", lines[at].text);
        char *cmd = strtok(w, " "), *arg;
        if (!cmd) continue;
        if (!strncmp(cmd, "joy", 3) && cmd[3] >= '1' && cmd[3] <= '4') {
            script_hit = 1;
            u8 v = 0;
            while ((arg = strtok(0, " "))) v |= !strcmp(arg, "up") ? 1 : !strcmp(arg, "down") ? 2 : !strcmp(arg, "left") ? 4 : !strcmp(arg, "right") ? 8 : !strcmp(arg, "fire") ? 16 : 0;
            if (cmd[3] <= '2') m.joy[cmd[3] - '1'] = v; else { joy_more[cmd[3] - '3'] = v; joy_adapter = 1; }
        } else if (!strcmp(cmd, "down") || !strcmp(cmd, "up")) { if ((arg = strtok(0, " "))) key_set(key_code(arg), cmd[0] == 'd'); }
        else if (!strcmp(cmd, "mouse")) {
            int x = 0, y = 0;
            if ((arg = strtok(0, " "))) x = atoi(arg);
            if ((arg = strtok(0, " "))) y = atoi(arg);
            mouse_on = 1; mouse_x += x; mouse_y -= y;
        } else if (!strcmp(cmd, "poke")) {          /* nur zum Pruefen */
            u32 a = 0;
            if ((arg = strtok(0, " "))) a = strtoul(arg, 0, 0);
            if ((arg = strtok(0, " "))) { m.ram[a & 0xFFFF] = atoi(arg); recomp_flush(); }
        } else if (!strcmp(cmd, "disk")) { if ((arg = strtok(0, " "))) disk_insert(atoi(arg) - 1); }
    }
}

/* Mitschnitt: nur Aenderungen, dazu am Ende die Laenge als leere Eingabe */
static FILE *rec;
int recording(void) { return rec != 0; }
int script_record(const char *path) { return (rec = fopen(path, "w")) != 0; }
void script_note(u32 frame) {
    static u8 keys[8], joy[2], restore;
    static int disk, started;
    if (!rec) return;
    if (!started) { disk = disk_current(); started = 1; }
    for (int k = 0; k < 64; k++) {
        u8 now = m.keys[k >> 3] >> (k & 7) & 1;
        if (now != (keys[k >> 3] >> (k & 7) & 1)) fprintf(rec, "%u %s %s\n", frame, now ? "down" : "up", names[k]);
    }
    memcpy(keys, m.keys, 8);
    if (restore != m.restore) fprintf(rec, "%u %s restore\n", frame, m.restore ? "down" : "up");
    restore = m.restore;
    for (int j = 0; j < 2; j++) if (joy[j] != m.joy[j]) {
        static const char *const way[5] = {"up", "down", "left", "right", "fire"};
        fprintf(rec, "%u joy%d", frame, j + 1);
        for (int b = 0; b < 5; b++) if (m.joy[j] >> b & 1) fprintf(rec, " %s", way[b]);
        fputc('\n', rec);
        joy[j] = m.joy[j];
    }
    if (disk != disk_current()) fprintf(rec, "%u disk %d\n", frame, disk_current() + 1);
    disk = disk_current();
    fflush(rec);
}
void script_record_end(u32 frame) {
    if (rec) fprintf(rec, "%u joy2\n", frame);
}
