/* Eingabe: frei belegbare Tastatur und Controller, Einstellungsdatei (aus amiga-decomp uebernommen) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "ui.h"
#include "platform.h"
#include "profile.h"
#include "net.h"

const char *action_name[A_N] = {"Hoch", "Runter", "Links", "Rechts", "Feuer", "Springen (hoch)", "C64: Leertaste", "C64: Run/Stop", "C64: Return",
                                "C64: F1", "C64: F3", "C64: F5", "C64: F7", "Dauerfeuer (halten)", "Stand speichern", "Stand laden", "Vorspulen (halten)",
                                "Port wechseln", "Dieses Menü", "Eingabe umschalten"};
static const char *action_id[A_N] = {"hoch", "runter", "links", "rechts", "feuer", "springen", "leer", "stop", "return", "f1", "f3", "f5", "f7",
                                     "dauerfeuer", "sichern", "laden", "vorspulen", "port", "menue", "umschalten"};
Settings set;
Pad pads[PADS];
int n_pads, input_warp;
static PadMap maps[32];
static int n_maps, last_pad, swallow;
static u8 down[SDL_NUM_SCANCODES];           /* gedrueckte Tasten des Rechners */
static u8 key_down[128], act_down[A_N];
static u64 latched2;                         /* dasselbe fuer die zweite Tastaturbelegung */
static u64 latched;                          /* Aktionen, die seit dem letzten Bild kurz gedrueckt wurden */

/* -- Belegungen -------------------------------------------------------- */
void keys_default(void) {
#ifdef HANDHELD                                 /* RG350M: Knoepfe melden sich als Tasten. A Strg, B Alt, X Leer, Y Umschalt, L1 Tab, R1 Rueck, L2/R2 Bild auf/ab */
    static const int d[A_N][2] = {[A_UP] = {SDL_SCANCODE_UP}, [A_DOWN] = {SDL_SCANCODE_DOWN}, [A_LEFT] = {SDL_SCANCODE_LEFT}, [A_RIGHT] = {SDL_SCANCODE_RIGHT},
        [A_FIRE] = {SDL_SCANCODE_LCTRL}, [A_JUMP] = {SDL_SCANCODE_LALT}, [A_SPACE] = {SDL_SCANCODE_SPACE}, [A_F1] = {SDL_SCANCODE_LSHIFT}, [A_STOP] = {SDL_SCANCODE_ESCAPE},
        [A_WARP] = {SDL_SCANCODE_TAB}, [A_AUTO] = {SDL_SCANCODE_BACKSPACE}, [A_SAVE] = {SDL_SCANCODE_PAGEUP}, [A_LOAD] = {SDL_SCANCODE_PAGEDOWN},
        [A_MENU] = {SDL_SCANCODE_RETURN, SDL_SCANCODE_HOME}};
#else
    static const int d[A_N][2] = {{SDL_SCANCODE_UP}, {SDL_SCANCODE_DOWN}, {SDL_SCANCODE_LEFT}, {SDL_SCANCODE_RIGHT},
        {SDL_SCANCODE_RCTRL, SDL_SCANCODE_RALT}, {SDL_SCANCODE_KP_0}, {SDL_SCANCODE_SPACE}, {SDL_SCANCODE_ESCAPE}, {SDL_SCANCODE_RETURN},
        {SDL_SCANCODE_F1}, {SDL_SCANCODE_F3}, {SDL_SCANCODE_F5}, {SDL_SCANCODE_F7}, {SDL_SCANCODE_END}, {SDL_SCANCODE_F6}, {SDL_SCANCODE_F8},
        {SDL_SCANCODE_F9}, {SDL_SCANCODE_F10}, {0}, {SDL_SCANCODE_SCROLLLOCK}};
#endif
    for (int a = 0; a < A_N; a++) for (int s = 0; s < 2; s++) set.key[a][s] = (Bind){d[a][s] ? B_KEY : B_NONE, d[a][s]};
}
void keys2_default(void) {
#ifdef HANDHELD
    memset(set.key2, 0, sizeof set.key2);
    return;
#endif
    static const int d[A_STICK] = {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_TAB, SDL_SCANCODE_Q};
    for (int a = 0; a < A_STICK; a++) set.key2[a] = (Bind){B_KEY, d[a]};
}
void pad_default(PadMap *m) {
    memset(m->b, 0, sizeof m->b);
#define P(a, s, k, i) m->b[a][s] = (Bind){k, i}
#ifdef HANDHELD                                 /* nur der Analogknueppel, alle Knoepfe sind Tasten */
    if (m->raw) { for (int i = 0; i < 4; i++) P(i, 0, B_AXIS, 3 - i); return; }
#endif
    for (int i = 0; i < 4; i++) {
        static const int axis[4] = {3, 2, 1, 0};           /* hoch runter links rechts */
        P(i, 0, m->raw ? B_HAT : B_BUTTON, m->raw ? i : SDL_CONTROLLER_BUTTON_DPAD_UP + i);
        P(i, 1, B_AXIS, axis[i]);
    }
    if (m->raw) { P(A_FIRE, 0, B_BUTTON, 0); P(A_JUMP, 0, B_BUTTON, 1); P(A_SPACE, 0, B_BUTTON, 2); P(A_MENU, 0, B_BUTTON, 9); P(A_AUTO, 0, B_BUTTON, 5); return; }
    P(A_FIRE, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_A); P(A_FIRE, 1, B_BUTTON, SDL_CONTROLLER_BUTTON_X);
    P(A_JUMP, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_B); P(A_SPACE, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_Y);
    P(A_F1, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_BACK); P(A_MENU, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_START);
    P(A_MENU, 1, B_BUTTON, SDL_CONTROLLER_BUTTON_GUIDE); P(A_AUTO, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    P(A_WARP, 0, B_BUTTON, SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
}
void bind_set(Bind t[A_N][2], int action, int slot, Bind b) {
    if (b.kind) for (int a = 0; a < A_N; a++) for (int s = 0; s < 2; s++)     /* nichts doppelt belegen */
        if (t[a][s].kind == b.kind && t[a][s].id == b.id) t[a][s] = (Bind){0};
    t[action][slot] = b;
}
void bind_name(const Bind *b, const Pad *p, char *out, int max) {
    static const char *dir[4] = {"hoch", "runter", "links", "rechts"};
    static const char *btn[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "Stick L", "Stick R", "LB", "RB", "Kreuz hoch", "Kreuz runter", "Kreuz links", "Kreuz rechts"};
    static const char *axis[] = {"Stick rechts", "Stick links", "Stick runter", "Stick hoch", "R-Stick rechts", "R-Stick links", "R-Stick runter", "R-Stick hoch", "LT", "LT-", "RT", "RT-"};
    int raw = p && p->map && p->map->raw;
    switch (b->kind) {
    case B_KEY: {
        const char *n = SDL_GetKeyName(SDL_GetKeyFromScancode(b->id));
        static const struct { int s; const char *n; } de[] = {{SDL_SCANCODE_UP, "Pfeil hoch"}, {SDL_SCANCODE_DOWN, "Pfeil runter"}, {SDL_SCANCODE_LEFT, "Pfeil links"},
            {SDL_SCANCODE_RIGHT, "Pfeil rechts"}, {SDL_SCANCODE_LCTRL, "Strg links"}, {SDL_SCANCODE_RCTRL, "Strg rechts"}, {SDL_SCANCODE_LSHIFT, "Umschalt links"},
            {SDL_SCANCODE_RSHIFT, "Umschalt re."}, {SDL_SCANCODE_LALT, "Alt"}, {SDL_SCANCODE_RALT, "AltGr"}, {SDL_SCANCODE_SPACE, "Leertaste"}, {SDL_SCANCODE_RETURN, "Enter"},
            {SDL_SCANCODE_KP_ENTER, "Enter (Ziffern)"}, {SDL_SCANCODE_ESCAPE, "Esc"}, {SDL_SCANCODE_BACKSPACE, "Rücktaste"}, {SDL_SCANCODE_DELETE, "Entf"}, {SDL_SCANCODE_SCROLLLOCK, "Rollen"}, {SDL_SCANCODE_TAB, "Tab"}};
        for (unsigned i = 0; i < sizeof de / sizeof *de; i++) if (de[i].s == b->id) n = de[i].n;
        if (n && *n) snprintf(out, max, "%s", n); else snprintf(out, max, "Taste %d", b->id);
        break; }
    case B_BUTTON: if (!raw && b->id < 15) snprintf(out, max, "%s", btn[b->id]); else snprintf(out, max, "Knopf %d", b->id + 1); break;
    case B_AXIS: if (!raw && b->id < 12) snprintf(out, max, "%s", axis[b->id]); else snprintf(out, max, "Achse %d%c", b->id / 2 + 1, b->id & 1 ? '-' : '+'); break;
    case B_HAT: snprintf(out, max, "Kreuz %s", dir[b->id & 3]); break;
    default: snprintf(out, max, "–");
    }
}
static PadMap *map_for(const char *guid, int raw) {
    for (int i = 0; i < n_maps; i++) if (!strcmp(maps[i].guid, guid) && maps[i].raw == raw) return &maps[i];
    PadMap *m = &maps[n_maps < 32 ? n_maps++ : 31];
    snprintf(m->guid, sizeof m->guid, "%s", guid);
    m->raw = raw;
    pad_default(m);
    return m;
}


/* -- Einstellungsdatei ------------------------------------------------- */
static void config_path(char *out, int max) {
    const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");
    char dir[400];
    if (x && *x) snprintf(dir, sizeof dir, "%s", x); else snprintf(dir, sizeof dir, "%s/.config", h ? h : ".");
    mkdir(dir, 0755);
    snprintf(out, max, "%s/c64decomp", dir);
    mkdir(out, 0755);
    snprintf(out, max, "%s/c64decomp/einstellungen.txt", dir);
}
static struct { const char *name; int *v, lo, hi; } numbers[] = {
    {"vollbild", &set.fullscreen, 0, 1}, {"vsync", &set.vsync, 0, 1}, {"seitenverhaeltnis", &set.aspect, 0, ASPECT_N - 1}, {"ganzzahlig", &set.integer, 0, 1},
    {"lautstaerke", &set.volume, 0, 100}, {"hd", &set.scale, -1, 8}, {"glaetten", &set.smooth, -1, 16}, {"verlauf", &set.blend, -1, 1}, {"zeilen", &set.crt, -1, 1},
    {"palette", &set.palette, -1, 15}, {"vorspulen", &set.warp, 0, 1}, {"dauerfeuer", &set.autofire, 0, 3}, {"platz", &set.slot, 1, SLOTS},
    {"startmenue", &set.start, 0, 1}, {"leistungsanzeige", &set.perf, -1, 2}, {"aufzeichnen", &set.record, -1, 1}, {"weiterlernen", &set.learn, 0, 1}};
/* Steuerung je Spiel: "spiel <Kennung> eingabe port spieler maus sid geraete..."; Zeilen anderer Spiele bleiben stehen */
static char others[400][120];
static int n_others;
static int game_line(const char *line) {
    unsigned long long id;
    int v[5], w[DEVICES], used = 0;
    if (sscanf(line, "spiel %llx %d %d %d %d %d%n", &id, v, v + 1, v + 2, v + 3, v + 4, &used) != 6) return 0;
    if (id != disk_id()) { if (n_others < 400) snprintf(others[n_others++], sizeof *others, "%s", line); return 0; }
    for (int i = 0; i < DEVICES; i++) { int n = 0; if (sscanf(line + used, "%d%n", &w[i], &n) != 1 || w[i] < 0 || w[i] > WHO_OFF) return 0; used += n; }
    if (v[0] < 0 || v[0] > SRC_RAW || v[1] < 1 || v[1] > 2 || v[2] < 0 || v[2] > 4 || v[3] & ~1 || v[4] < -1 || v[4] > 1) return 0;
    set.source = v[0]; set.port = v[1]; set.players = v[2]; set.mouse = v[3]; set.sid = v[4];
    memcpy(set.who, w, sizeof set.who);
    return 1;
}
#define N_NUMBERS (int)(sizeof numbers / sizeof *numbers)
static void game_defaults(void) {
    set.source = game.input > 0 ? game.input : SRC_ALL;
    set.port = game.port > 0 ? game.port : 2;
    set.mouse = game.mouse > 0;
    set.sid = -1;
}
void settings_load(void) {
    char path[512], line[300], a[40], guid[40];
    set = (Settings){.volume = 100, .vsync = 1, .slot = 1, .start = 1, .perf = -1, .record = -1, .learn = 1, .warp = auto_warp, .scale = -1, .smooth = -1, .crt = -1, .blend = -1, .palette = -1};
    keys_default();
    keys2_default();
    n_others = 0;
    game_defaults();
    config_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int v, s, k, i, raw;
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "spiel ", 6)) { game_line(line); continue; }
        if (sscanf(line, "taste2 %39s %d %d", a, &k, &i) == 3) {
            for (int n = 0; n < A_STICK; n++) if (!strcmp(a, action_id[n]) && i >= 0 && i < SDL_NUM_SCANCODES) set.key2[n] = (Bind){k == B_KEY ? B_KEY : B_NONE, i};
            continue;
        }
        if (!strncmp(line, "audio ", 6)) { snprintf(set.audio, sizeof set.audio, "%.127s", line + 6); continue; }
        if (!strncmp(line, "netz ", 5)) { snprintf(set.address, sizeof set.address, "%.63s", line + 5); continue; }
        if (!strncmp(line, "controller ", 11)) { snprintf(set.guid, sizeof set.guid, "%.39s", line + 11); continue; }
        if (!strncmp(line, "controllername ", 15)) { snprintf(set.pad_name, sizeof set.pad_name, "%.79s", line + 15); continue; }
        if (sscanf(line, "taste %39s %d %d %d", a, &s, &k, &i) == 4 && (s & ~1) == 0) {
            for (int n = 0; n < A_N; n++) if (!strcmp(a, action_id[n]) && i >= 0 && i < SDL_NUM_SCANCODES) set.key[n][s] = (Bind){k == B_KEY ? B_KEY : B_NONE, i};
        } else if (sscanf(line, "pad %39s %d %39s %d %d %d", guid, &raw, a, &s, &k, &i) == 6 && (s & ~1) == 0) {
            PadMap *m = map_for(guid, !!raw);
            for (int n = 0; n < A_N; n++) if (!strcmp(a, action_id[n]) && k >= 0 && k != B_KEY && k <= B_HAT && i >= 0 && i < 256) m->b[n][s] = (Bind){k, i};
        } else if (sscanf(line, "%39s %d", a, &v) == 2)
            for (int n = 0; n < N_NUMBERS; n++) if (!strcmp(a, numbers[n].name) && v >= numbers[n].lo && v <= numbers[n].hi) *numbers[n].v = v;
    }
    fclose(f);
    if (set.smooth > 0 && set.smooth & (set.smooth - 1)) set.smooth = 4;
}
void settings_save(void) {
    char path[512], tmp[520];
    config_path(path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.neu", path);
    FILE *f = fopen(tmp, "w");
    if (!f) { perror(tmp); return; }
    fprintf(f, "spiel %016llx %d %d %d %d %d", (unsigned long long)disk_id(), set.source, set.port, set.players, set.mouse, set.sid);
    fprintf(f, "\n");
    for (int i = 0; i < n_others; i++) fprintf(f, "%s\n", others[i]);
    for (int n = 0; n < N_NUMBERS; n++)
        fprintf(f, "%s %d\n", numbers[n].name, *numbers[n].v);
    for (int a = 0; a < A_STICK; a++) fprintf(f, "taste2 %s %d %d\n", action_id[a], set.key2[a].kind, set.key2[a].id);
    if (*set.audio) fprintf(f, "audio %s\n", set.audio);
    if (*set.address) fprintf(f, "netz %s\n", set.address);
    if (*set.guid) fprintf(f, "controller %s\ncontrollername %s\n", set.guid, set.pad_name);
    for (int a = 0; a < A_N; a++) for (int s = 0; s < 2; s++) fprintf(f, "taste %s %d %d %d\n", action_id[a], s, set.key[a][s].kind, set.key[a][s].id);
    for (int m = 0; m < n_maps; m++) for (int a = 0; a < A_N; a++) for (int s = 0; s < 2; s++)
        fprintf(f, "pad %s %d %s %d %d %d\n", maps[m].guid, maps[m].raw, action_id[a], s, maps[m].b[a][s].kind, maps[m].b[a][s].id);
    if (fclose(f) || file_replace(tmp, path)) perror(path);
}

/* -- Controller -------------------------------------------------------- */
static void pad_rest(Pad *p) {
    SDL_JoystickUpdate();
    for (int i = 0; i < 16; i++) p->rest[i] = p->gc ? (i < SDL_CONTROLLER_AXIS_MAX ? SDL_GameControllerGetAxis(p->gc, i) : 0) : i < SDL_JoystickNumAxes(p->j) ? SDL_JoystickGetAxis(p->j, i) : 0;
}
/* SDL meldet auf der Switch keinen Controller als angesteckt: alle acht Plaetze stehen von Anfang an bereit und werden hier geoeffnet */
void pads_start(void) {
#ifdef __SWITCH__
    for (int i = 0; i < SDL_NumJoysticks(); i++) { SDL_Event e = {0}; e.type = SDL_JOYDEVICEADDED; e.jdevice.which = i; pads_event(&e); }
    fprintf(stderr, "Controller: %d Plaetze\n", n_pads);
#endif
}
void pads_event(const SDL_Event *e) {
    if (e->type == SDL_JOYDEVICEADDED && n_pads < PADS) {
        Pad p = {0};
        int i = e->jdevice.which;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        for (int k = 0; k < n_pads; k++) if (id >= 0 && pads[k].id == id) return;
        if (SDL_IsGameController(i) && (p.gc = SDL_GameControllerOpen(i))) p.j = SDL_GameControllerGetJoystick(p.gc);
        else p.j = SDL_JoystickOpen(i);
        if (!p.j) return;
#ifndef HANDHELD
        if (!p.gc && SDL_JoystickNumButtons(p.j) < 1) { SDL_JoystickClose(p.j); return; }
#endif
        char guid[40];
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(p.j), guid, sizeof guid);
        const char *n = p.gc ? SDL_GameControllerName(p.gc) : SDL_JoystickName(p.j);
        snprintf(p.name, sizeof p.name, "%s", n ? n : "Controller");
        p.id = SDL_JoystickInstanceID(p.j);
        p.map = map_for(guid, !p.gc);
        pads[n_pads] = p;
        pad_rest(&pads[n_pads++]);
    } else if (e->type == SDL_JOYDEVICEREMOVED) {
        for (int k = 0; k < n_pads; k++) if (pads[k].id == e->jdevice.which) {
            if (pads[k].gc) SDL_GameControllerClose(pads[k].gc); else SDL_JoystickClose(pads[k].j);
            memmove(pads + k, pads + k + 1, (--n_pads - k) * sizeof *pads);
            last_pad = 0;
            return;
        }
    }
}
static int bound(const Pad *p, Bind b) {
    if (b.kind == B_BUTTON) return p->gc ? b.id < SDL_CONTROLLER_BUTTON_MAX && SDL_GameControllerGetButton(p->gc, b.id) : SDL_JoystickGetButton(p->j, b.id);
    if (b.kind == B_HAT) { static const int m[4] = {SDL_HAT_UP, SDL_HAT_DOWN, SDL_HAT_LEFT, SDL_HAT_RIGHT}; return b.id / 4 < SDL_JoystickNumHats(p->j) && SDL_JoystickGetHat(p->j, b.id / 4) & m[b.id & 3]; }
    if (b.kind != B_AXIS) return 0;
    int n = b.id / 2, v = p->gc ? (n < SDL_CONTROLLER_AXIS_MAX ? SDL_GameControllerGetAxis(p->gc, n) : 0) : SDL_JoystickGetAxis(p->j, n);
    return b.id & 1 ? v < -13000 : v > 13000;
}
static int used(const Pad *p) { return set.source == SRC_ALL || (set.source == SRC_PAD && !strcmp(p->map->guid, set.guid)); }
Pad *pad_current(void) {
    if (set.source == SRC_PAD) for (int k = 0; k < n_pads; k++) if (used(&pads[k])) return &pads[k];
    return n_pads ? &pads[last_pad < n_pads ? last_pad : 0] : 0;
}
int pad_capture(Pad *p, Bind *out) {
    int nb = p->gc ? SDL_CONTROLLER_BUTTON_MAX : SDL_JoystickNumButtons(p->j), na = p->gc ? SDL_CONTROLLER_AXIS_MAX : SDL_JoystickNumAxes(p->j);
    for (int i = 0; i < nb; i++) if (bound(p, (Bind){B_BUTTON, i})) { *out = (Bind){B_BUTTON, i}; return 1; }
    if (!p->gc) for (int i = 0; i < SDL_JoystickNumHats(p->j) * 4; i++) if (bound(p, (Bind){B_HAT, i})) { *out = (Bind){B_HAT, i}; return 1; }
    for (int i = 0; i < na && i < 16; i++) {
        int v = p->gc ? SDL_GameControllerGetAxis(p->gc, i) : SDL_JoystickGetAxis(p->j, i);
        if (abs(v - p->rest[i]) > 18000 && abs(v) > 13000) { *out = (Bind){B_AXIS, i * 2 + (v < 0)}; return 1; }
    }
    return 0;
}
int pad_nav(void) {
    int v = 0;
    for (int k = 0; k < n_pads; k++) {          /* feste Bedienung, damit eine kaputte Belegung reparierbar bleibt */
        PadMap d = {.raw = !pads[k].gc};
        pad_default(&d);
        for (int i = 0; i < 4; i++) if (bound(&pads[k], d.b[i][0]) || bound(&pads[k], d.b[i][1])) v |= 1 << i;
#ifdef __SWITCH__                               /* SDL nennt den unteren Knopf A, auf der Switch steht dort B: im Menue gilt die Aufschrift */
        enum { YES = SDL_CONTROLLER_BUTTON_B, NO = SDL_CONTROLLER_BUTTON_A };
#else
        enum { YES = SDL_CONTROLLER_BUTTON_A, NO = SDL_CONTROLLER_BUTTON_B };
#endif
        if (bound(&pads[k], (Bind){B_BUTTON, YES})) v |= 16;
        if (bound(&pads[k], (Bind){B_BUTTON, NO})) v |= 32;
        if (bound(&pads[k], d.b[A_MENU][0]) || bound(&pads[k], d.b[A_MENU][1])) v |= 64;
        if (v) last_pad = k;
    }
    return v;
}

/* -- Dauerfeuer --------------------------------------------------------- */
const int fire_rates[4] = {0, 5, 8, 12};
int fire_rate;
static u8 pulse(int who, u8 stick, int rate) {
    static int held[4];
    if (!(stick & 16) || rate <= 0) { held[who] = 0; return stick; }
    int period = 50 / rate < 2 ? 2 : 50 / rate;
    return held[who]++ % period < (period + 1) / 2 ? stick : stick & ~16;    /* erster Schuss sofort */
}

/* -- Wer steuert wen? --------------------------------------------------- */
const char *source_name(int source) {
    static const char *n[] = {"Tastatur + Controller", "Nur Tastatur (Joystick)", "Nur Controller", "C64-Tastatur, kein Joystick"};
    return n[source & 3];
}
static int keyboard_used(void) {              /* fehlt der gewaehlte Controller, springt die Tastatur ein */
    if (set.source == SRC_RAW) return 0;
    if (set.source != SRC_PAD) return 1;
    for (int k = 0; k < n_pads; k++) if (used(&pads[k])) return 0;
    return 1;
}
/* Automatisch: mehrere Spieler erst, wenn das Spiel sie kennt und mindestens zwei Controller da sind; sonst steuern alle Geraete Spieler 1 */
int players_now(void) {
    if (net_state == NET_PLAYING) return 1;      /* alle Geraete hier sind ein Mitspieler */
    if (set.players) return set.players;
    int most = game.players > 0 ? game.players : 2;
    if (set.source != SRC_ALL || n_pads < 2) return 1;
    return n_pads < most ? n_pads : most;
}
/* Geraet 0 Tastatur, 1 zweite Belegung, ab 2 Controller. Ohne feste Zuordnung bekommen die Controller der Reihe nach
   einen Spieler; reichen sie nicht fuer alle, uebernimmt die Tastatur die uebrigen Plaetze */
int device_player(int dev) {
    int pad = dev - 2, w = set.who[dev], players = players_now();
    if (pad >= n_pads || (pad >= 0 && !used(&pads[pad])) || (pad < 0 && !keyboard_used()) || w == WHO_OFF) return -1;
    if (w) return w - 1;
    if (players < 2) return dev == 1 ? -1 : 0;
    int n = set.source == SRC_ALL ? n_pads : set.source == SRC_PAD ? 1 : 0;
    if (set.source == SRC_PAD) return 0;
    if (n >= players) return pad >= 0 ? pad % players : dev ? -1 : 0;
    return pad >= 0 ? pad + 1 : !dev ? 0 : n + 1 < players ? n + 1 : -1;
}

/* -- Spiel ------------------------------------------------------------- */
enum { K_LEFT = 65, K_UP };                  /* Cursor links und hoch gibt es am C64 nur mit Umschalttaste */
/* Tasten nach ihrer Lage auf der Tastatur, wie auf dem Original beschriftet (US-Anordnung) */
static int c64_key(const SDL_Keysym *k) {
    static const struct { SDL_Scancode sc; const char *key; } map[] = {
        {SDL_SCANCODE_BACKSPACE, "del"}, {SDL_SCANCODE_RETURN, "return"}, {SDL_SCANCODE_KP_ENTER, "return"}, {SDL_SCANCODE_F1, "f1"}, {SDL_SCANCODE_F3, "f3"},
        {SDL_SCANCODE_F5, "f5"}, {SDL_SCANCODE_F7, "f7"}, {SDL_SCANCODE_LSHIFT, "lshift"}, {SDL_SCANCODE_RSHIFT, "rshift"}, {SDL_SCANCODE_SPACE, "space"},
        {SDL_SCANCODE_ESCAPE, "stop"}, {SDL_SCANCODE_LCTRL, "ctrl"}, {SDL_SCANCODE_RCTRL, "ctrl"}, {SDL_SCANCODE_LALT, "cbm"}, {SDL_SCANCODE_HOME, "home"},
        {SDL_SCANCODE_PAGEUP, "restore"}, {SDL_SCANCODE_GRAVE, "arrowleft"}, {SDL_SCANCODE_MINUS, "plus"}, {SDL_SCANCODE_EQUALS, "minus"},
        {SDL_SCANCODE_LEFTBRACKET, "at"}, {SDL_SCANCODE_RIGHTBRACKET, "star"}, {SDL_SCANCODE_SEMICOLON, "colon"}, {SDL_SCANCODE_APOSTROPHE, "semicolon"},
        {SDL_SCANCODE_BACKSLASH, "equal"}, {SDL_SCANCODE_COMMA, "comma"}, {SDL_SCANCODE_PERIOD, "period"}, {SDL_SCANCODE_SLASH, "slash"},
        {SDL_SCANCODE_DELETE, "arrowup"}, {SDL_SCANCODE_INSERT, "pound"}, {SDL_SCANCODE_KP_2, "crsrdown"}, {SDL_SCANCODE_KP_6, "crsrright"},
        {SDL_SCANCODE_DOWN, "crsrdown"}, {SDL_SCANCODE_RIGHT, "crsrright"}};
    SDL_Scancode sc = k->scancode;
    if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_KP_4) return K_LEFT;
    if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_KP_8) return K_UP;
    for (size_t i = 0; i < sizeof map / sizeof *map; i++) if (map[i].sc == sc) return key_code(map[i].key);
    char t[2] = {0, 0};
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) t[0] = '1' + sc - SDL_SCANCODE_1;
    else if (sc == SDL_SCANCODE_0) t[0] = '0';
    else if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) t[0] = k->sym >= 'a' && k->sym <= 'z' ? k->sym : 'a' + sc - SDL_SCANCODE_A;   /* nach Beschriftung, damit Y und Z stimmen */
    else return -1;
    return key_code(t);
}
static void one_key(int code, int on) { if (net_state == NET_PLAYING) net_key(code, on); else key_set(code, on); }
static void send_key(int code, int on) {
    if (key_down[code] == on) return;
    key_down[code] = on;
    if (code == K_LEFT || code == K_UP) {
        int other = key_down[K_LEFT] || key_down[K_UP] || key_down[key_code("rshift")];
        if (on || !other) one_key(key_code("rshift"), on);
        one_key(key_code(code == K_LEFT ? "crsrright" : "crsrdown"), on);
    } else one_key(code, on);
}
static int is_key(int action, int scancode) { return (set.key[action][0].kind && set.key[action][0].id == scancode) || (set.key[action][1].kind && set.key[action][1].id == scancode); }
void input_key(const SDL_KeyboardEvent *k) {
    if (k->repeat) return;
    int on = k->type == SDL_KEYDOWN, code = c64_key(&k->keysym), s = k->keysym.scancode;
    down[s] = on;
    if (device_player(1) >= 0) for (int a = 0; a < A_STICK; a++) if (set.key2[a].kind && set.key2[a].id == s) {
        if (on) latched2 |= 1 << a;
        if (k->keysym.sym >= SDLK_a && k->keysym.sym <= SDLK_z && code >= 0) send_key(code, on);     /* Woerter und Namen lassen sich weiter tippen */
        return;
    }
    for (int a = 0; a < A_N; a++) {
        int always = a == A_KBD || a == A_MENU || a == A_SAVE || a == A_LOAD || a == A_WARP;
        if (a < A_STICK ? device_player(0) < 0 : !always && !keyboard_used()) continue;
        if (is_key(a, s)) { if (on) latched |= 1 << a; return; }
    }
    if (code >= 0) send_key(code, on);       /* alles Unbelegte geht als C64-Taste ans Spiel */
}
static const char *tap_key;
static int tap_left;
void input_tap(const char *key) { tap_key = key; tap_left = 12; }        /* erst eine kurze Pause, dann sechs Bilder gedrueckt */
static void sticks_clear(void) {
    if (net_state == NET_PLAYING) net_stick(0, 0); else m.joy[0] = m.joy[1] = joy_more[0] = joy_more[1] = 0;
    for (int p = 0; p < 4; p++) pulse(p, 0, 0);
}
void input_release(void) {
    for (int c = 0; c < 128; c++) if (key_down[c]) send_key(c, 0);
    if (net_state != NET_PLAYING) { memset(m.keys, 0, sizeof m.keys); if (m.restore) key_set(64, 0); }     /* auch aus einem geladenen Stand */
    memset(act_down, 0, sizeof act_down);
    memset(down, 0, sizeof down);
    sticks_clear();
    latched = latched2 = 0;
    input_warp = 0;
    swallow = 1;
}
/* Richtungen bewegen den Mauszeiger, erst langsam, gehalten schneller */
static int held;
static void steer(u8 stick) {
    if (!(stick & 15)) { held = 0; return; }
    int v = 1 + held++ / 5;
    if (v > 7) v = 7;
    mouse_x += (stick & 8 ? v : 0) - (stick & 4 ? v : 0);
    mouse_y -= (stick & 2 ? v : 0) - (stick & 1 ? v : 0);       /* die 1351 zaehlt nach oben aufwaerts */
}
/* Spieler 1 sitzt am eingestellten Port, Spieler 2 am anderen, 3 und 4 am Vier-Spieler-Adapter; die Maus haengt an Port 1 */
static void to_ports(const u8 stick[4], int players, int mouse, int port) {
    int first = mouse ? 0 : port - 1;
    u8 a = stick[0];
    if (mouse) { steer(a); a &= 16; }
    for (int i = 0; i < 4; i++) {            /* hoch und runter zugleich kann ein Joystick nicht */
        u8 j = i ? stick[i] : a;
        if (j & 32) j = (j & ~34) | 1;
        if ((j & 3) == 3) j &= ~2;
        if ((j & 12) == 12) j &= ~12;
        if (i < 2) m.joy[first ^ i] = j & 31; else joy_more[i - 2] = j & 31;
    }
    mouse_on = mouse;
    joy_adapter = players > 2;
    m.joy[0] |= auto_joy[0]; m.joy[1] |= auto_joy[1];
}
void input_net_reset(void) { held = 0; }
void input_net(const NetInput in[NET_MAX], int n, const NetRules *r) {
    int seats = game.players > 0 ? game.players : 2;     /* kennt das Spiel nur einen, steuern alle gemeinsam */
    u8 stick[4] = {0}, right = 0;
    for (int k = 0; k < NET_MAX; k++) {
        int p = k % seats;
        stick[p] |= in[k].stick;
        for (int i = 0; i < in[k].n_keys; i++) key_set(in[k].keys[i] & 127, !(in[k].keys[i] & 128));
        if (r->mouse) {
            mouse_x += in[k].dx; mouse_y -= in[k].dy;
            if (in[k].buttons & 1) stick[0] |= 16;
            right |= in[k].buttons & 2;
        }
    }
    to_ports(stick, n < seats ? n : seats, r->mouse, r->port);
    if (right) m.joy[0] |= 1;
}
int input_poll(void) {
    if (tap_left) { tap_left--; if (tap_left == 6) send_key(key_code(tap_key), 1); if (!tap_left) send_key(key_code(tap_key), 0); }
    static const char *const code[A_N] = {[A_SPACE] = "space", [A_STOP] = "stop", [A_RETURN] = "return", [A_F1] = "f1", [A_F3] = "f3", [A_F5] = "f5", [A_F7] = "f7"};
    u8 now_down[A_N] = {0}, stick[4] = {0}, turbo[4] = {0};
    int any = 0, todo = DO_NOTHING, kb = keyboard_used(), p1 = device_player(0), p2 = device_player(1);
    for (int a = 0; a < A_N; a++) for (int s = 0; s < 2; s++) {
        if (!set.key[a][s].kind || !down[set.key[a][s].id]) continue;
        int taken = 0;                       /* die zweite Belegung geht vor */
        for (int i = 0; p2 >= 0 && i < A_STICK; i++) taken |= set.key2[i].kind && set.key2[i].id == set.key[a][s].id;
        if (taken) continue;
        if (a < A_STICK) { if (p1 >= 0) stick[p1] |= 1 << a, any = 1; }
        else if (a == A_AUTO) { if (p1 >= 0) turbo[p1] = 1, any = 1; }
        else if (kb || a == A_KBD || a == A_MENU || a == A_SAVE || a == A_LOAD || a == A_WARP) now_down[a] = 1;
    }
    if (p2 >= 0) for (int a = 0; a < A_STICK; a++) if (set.key2[a].kind && down[set.key2[a].id]) stick[p2] |= 1 << a, any = 1;
    for (int p = 0; p < n_pads; p++) {
        int who = device_player(2 + p), off = set.source == SRC_KEYBOARD || set.source == SRC_RAW;     /* dann zaehlt auch die Menuetaste nicht */
        if (!off) for (int a = 0; a < A_N; a++) for (int s = 0; s < 2; s++) if ((who >= 0 || a == A_MENU) && bound(&pads[p], pads[p].map->b[a][s])) {
            last_pad = p;
            if (a < A_STICK) stick[who] |= 1 << a, any = 1;
            else if (a == A_AUTO) turbo[who] = 1, any = 1;
            else now_down[a] = 1;
        }
    }
    int buttons = set.mouse ? SDL_GetMouseState(0, 0) : 0;
    for (int a = 0; a < A_N; a++) any |= now_down[a];
    if (swallow) { if (any || buttons & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) return 0; swallow = 0; }
    for (int a = 0; a < A_N; a++) if (latched >> a & 1) {      /* zwischen zwei Bildern nur kurz gedrueckt */
        if (a < A_STICK) { if (p1 >= 0) stick[p1] |= 1 << a; } else if (a == A_AUTO) { if (p1 >= 0) turbo[p1] = 1; } else now_down[a] = 1;
    }
    if (p2 >= 0) stick[p2] |= latched2;
    latched = latched2 = 0;
#define PRESSED(a) (now_down[a] && !act_down[a])
    if (PRESSED(A_PORT)) todo = DO_PORT;
    if (PRESSED(A_KBD)) todo = DO_SOURCE;
    if (PRESSED(A_LOAD)) todo = DO_LOAD;
    if (PRESSED(A_SAVE)) todo = DO_SAVE;
    if (PRESSED(A_MENU)) todo = DO_MENU;
    input_warp = now_down[A_WARP];
    for (int a = 0; a < A_N; a++) if (code[a] && now_down[a] != act_down[a]) send_key(key_code(code[a]), now_down[a]);
    memcpy(act_down, now_down, sizeof act_down);
    for (int p = 0; p < 4; p++) {
        int rate = set.autofire ? fire_rates[set.autofire] : fire_rate;
        if (turbo[p]) stick[p] |= 16, rate = rate ? rate : fire_rates[2];
        stick[p] = pulse(p, stick[p], rate);
    }
    if (net_state == NET_PLAYING) {
        net_stick(stick[0], (buttons & SDL_BUTTON_LMASK ? 1 : 0) | (buttons & SDL_BUTTON_RMASK ? 2 : 0));
        return todo;
    }
    if (buttons & SDL_BUTTON_LMASK) stick[0] |= 16;
    to_ports(stick, players_now(), set.mouse, set.port);
    if (buttons & SDL_BUTTON_RMASK) m.joy[0] |= 1;
    return todo;
}
