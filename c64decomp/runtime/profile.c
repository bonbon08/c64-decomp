/* Spielprofil: Name, Bedienung und Dinge, die von selbst geschehen. Regeln gelten, solange an der Adresse die genannten Bytes stehen. */
#include "c64.h"
#include "profile.h"
enum { R_HINT, R_PRESS, R_INSERT, RULES = 16 };
static struct { int kind, at, n, joy, bit, key, disk, wait, count, hold; u8 bytes[16]; char text[200]; } rule[RULES];
static int n_rules, hint = -1;
Game game = {.port = -1, .players = -1, .mouse = -1, .input = -1, .sid = -1};
u8 auto_joy[2];

static void copy(char *to, size_t max, const char *from) { snprintf(to, max, "%s", from); }
static int line_ok(char *s) {
    char hex[40], what[20];
    int a, used = 0;
    if (!strncmp(s, "name ", 5)) copy(game.name, sizeof game.name, s + 5);
    else if (!strncmp(s, "info ", 5)) copy(game.info, sizeof game.info, s + 5);
    else if (!strncmp(s, "id ", 3)) ;                            /* Kennung: wertet nur port.py aus */
    else if (sscanf(s, "port %d", &a) == 1 && (a == 1 || a == 2)) game.port = a;
    else if (sscanf(s, "players %d", &a) == 1 && a >= 1 && a <= 4) game.players = a;
    else if (sscanf(s, "sid %d", &a) == 1 && (a == 6581 || a == 8580)) game.sid = a == 8580;
    else if (sscanf(s, "input %19s", what) == 1) {
        if (!strcmp(what, "joystick")) game.input = 0, game.mouse = 0;
        else if (!strcmp(what, "mouse")) game.input = 0, game.mouse = 1;
        else if (!strcmp(what, "keys")) game.input = 3, game.mouse = 0;
        else return 0;
    } else if (!strncmp(s, "variant ", 8)) {                     /* variant PROGRAMM|Beschriftung */
        char *bar = strchr(s, '|');
        if (!bar || game.n_variants == 4) return 0;
        *bar = 0;
        copy(game.variant[game.n_variants].file, 17, s + 8);
        copy(game.variant[game.n_variants++].name, 40, bar + 1);
    } else {
        static const struct { const char *name; int joy, bit; } way[] = {{"fire1", 0, 16}, {"fire2", 1, 16}};
        char kind[12];
        unsigned at;
        if (n_rules == RULES || sscanf(s, "%11s %x %39s %n", kind, &at, hex, &used) != 3 || !used || at > 0xFFF0) return 0;
        int i = n_rules;
        rule[i].at = at;
        for (unsigned b; rule[i].n < 16 && sscanf(hex + rule[i].n * 2, "%2x", &b) == 1; ) rule[i].bytes[rule[i].n++] = b;
        rule[i].key = -1;
        if (!strcmp(kind, "hint")) { rule[i].kind = R_HINT; copy(rule[i].text, sizeof rule[i].text, s + used); }
        else if (!strcmp(kind, "press") && sscanf(s + used, "%19s %d", what, &rule[i].wait) == 2) {
            rule[i].kind = R_PRESS;
            for (int k = 0; k < 2; k++) if (!strcmp(what, way[k].name)) rule[i].joy = way[k].joy, rule[i].bit = way[k].bit;
            if (!rule[i].bit && (rule[i].key = key_code(what)) < 0) return 0;
        } else if (!strcmp(kind, "insert") && sscanf(s + used, "%d %d", &rule[i].disk, &rule[i].wait) == 2) rule[i].kind = R_INSERT;
        else return 0;
        n_rules++;
    }
    return 1;
}
int profile_load(const char *path) {
    FILE *f = res_open(path, "r");
    if (!f) return 0;
    char s[400];
    int ok = 1;
    while (fgets(s, sizeof s, f)) {
        s[strcspn(s, "\r\n")] = 0;
        if (!*s || *s == '#') continue;
        char was[400];
        copy(was, sizeof was, s);
        if (!line_ok(s)) { fprintf(stderr, "%s: unverstaendliche Zeile: %s\n", path, was); ok = 0; }
    }
    fclose(f);
    return ok;
}
void profile_reset(void) {
    for (int i = 0; i < n_rules; i++) rule[i].count = rule[i].hold = 0;
    hint = -1; auto_joy[0] = auto_joy[1] = 0;
}
void profile_counters(int *v, int set) {
    for (int i = 0; i < RULES; i++) if (set) rule[i].count = v[i * 2], rule[i].hold = v[i * 2 + 1]; else v[i * 2] = rule[i].count, v[i * 2 + 1] = rule[i].hold;
    if (set) auto_joy[0] = v[32], auto_joy[1] = v[33]; else v[32] = auto_joy[0], v[33] = auto_joy[1];
}
void profile_frame(void) {
    auto_joy[0] = auto_joy[1] = 0;
    hint = -1;
    for (int i = 0; i < n_rules; i++) {
        int there = !memcmp(m.ram + rule[i].at, rule[i].bytes, rule[i].n);
        if (rule[i].kind == R_HINT) { if (there) hint = i; continue; }
        if (rule[i].hold) {
            if (rule[i].bit) auto_joy[rule[i].joy] |= rule[i].bit;
            if (!--rule[i].hold && rule[i].key >= 0) key_set(rule[i].key, 0);
            continue;
        }
        if (!there) { rule[i].count = 0; continue; }
        if (++rule[i].count < rule[i].wait) continue;
        rule[i].count = 0;
        if (rule[i].kind == R_INSERT) { if (disk_current() != rule[i].disk - 1) disk_insert(rule[i].disk - 1); }
        else { rule[i].hold = 6; if (rule[i].key >= 0) key_set(rule[i].key, 1); }
    }
}
const char *profile_hint(void) { return hint >= 0 ? rule[hint].text : 0; }
