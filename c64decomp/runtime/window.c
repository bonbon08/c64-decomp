/* Fenster, Ton, Tastatur, Controller und F12-Menue ueber SDL 2 */
#include <SDL.h>
#include <stdlib.h>
#include "c64.h"
extern int hd, smooth, crt;
int video_scale(u32 **out, int *w, int *h);
int auto_warp = 1;
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static SDL_AudioDeviceID audio;
static int port = 1, turbo, menu, row, slot = 1, pick, full, tex_w, tex_h, volume = 10, quit;
static char note[80];
static u32 note_until;
static SDL_GameController *pads[4];

static void tell(const char *text) { snprintf(note, sizeof note, "%s", text); note_until = SDL_GetTicks() + 2500; }

/* Tasten nach ihrer Lage auf der Tastatur, wie auf dem Original beschriftet (US-Anordnung) */
static const struct { SDL_Scancode sc; const char *key; } keymap[] = {
    {SDL_SCANCODE_BACKSPACE, "del"}, {SDL_SCANCODE_RETURN, "return"}, {SDL_SCANCODE_F1, "f1"}, {SDL_SCANCODE_F3, "f3"}, {SDL_SCANCODE_F5, "f5"}, {SDL_SCANCODE_F7, "f7"},
    {SDL_SCANCODE_LSHIFT, "lshift"}, {SDL_SCANCODE_RSHIFT, "rshift"}, {SDL_SCANCODE_SPACE, "space"}, {SDL_SCANCODE_ESCAPE, "stop"}, {SDL_SCANCODE_LCTRL, "ctrl"},
    {SDL_SCANCODE_LALT, "cbm"}, {SDL_SCANCODE_HOME, "home"}, {SDL_SCANCODE_PAGEUP, "restore"}, {SDL_SCANCODE_GRAVE, "arrowleft"}, {SDL_SCANCODE_MINUS, "plus"},
    {SDL_SCANCODE_EQUALS, "minus"}, {SDL_SCANCODE_LEFTBRACKET, "at"}, {SDL_SCANCODE_RIGHTBRACKET, "star"}, {SDL_SCANCODE_SEMICOLON, "colon"},
    {SDL_SCANCODE_APOSTROPHE, "semicolon"}, {SDL_SCANCODE_BACKSLASH, "equal"}, {SDL_SCANCODE_COMMA, "comma"}, {SDL_SCANCODE_PERIOD, "period"},
    {SDL_SCANCODE_SLASH, "slash"}, {SDL_SCANCODE_DELETE, "arrowup"}, {SDL_SCANCODE_INSERT, "pound"}, {SDL_SCANCODE_KP_2, "crsrdown"}, {SDL_SCANCODE_KP_6, "crsrright"},
};
static int c64_key(SDL_Scancode sc) {
    for (size_t i = 0; i < sizeof keymap / sizeof *keymap; i++) if (keymap[i].sc == sc) return key_code(keymap[i].key);
    char k[2] = {0, 0};
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) k[0] = '1' + sc - SDL_SCANCODE_1;
    else if (sc == SDL_SCANCODE_0) k[0] = '0';
    else if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
        SDL_Keycode c = SDL_GetKeyFromScancode(sc);        /* Buchstaben nach Beschriftung, damit Y und Z stimmen */
        k[0] = c >= 'a' && c <= 'z' ? c : 'a' + sc - SDL_SCANCODE_A;
    } else return -1;
    return key_code(k);
}
static void press(int k, int on) {
    if (k == 64) { m.restore = on; lines_update(); }
    else if (k >= 0) { if (on) m.keys[k >> 3] |= 1 << (k & 7); else m.keys[k >> 3] &= ~(1 << (k & 7)); }
}
static u8 pad_state(SDL_GameController *p) {
    u8 v = 0;
#define B(b) SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_##b)
    int x = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
    if (B(DPAD_UP) || y < -14000 || B(B)) v |= 1;           /* zweiter Knopf springt: auf dem C64 ist das "hoch" */
    if (B(DPAD_DOWN) || y > 14000) v |= 2;
    if (B(DPAD_LEFT) || x < -14000) v |= 4;
    if (B(DPAD_RIGHT) || x > 14000) v |= 8;
    if (B(A) || B(X)) v |= 16;
    return v;
}
static void sticks(void) {
    const u8 *k = SDL_GetKeyboardState(0);
    u8 v[2] = {0, 0};
    v[port] = k[SDL_SCANCODE_UP] | k[SDL_SCANCODE_DOWN] << 1 | k[SDL_SCANCODE_LEFT] << 2 | k[SDL_SCANCODE_RIGHT] << 3 | (k[SDL_SCANCODE_RCTRL] | k[SDL_SCANCODE_RALT] | k[SDL_SCANCODE_KP_0]) << 4;
    int n = 0;
    for (int i = 0; i < 4; i++) if (pads[i]) { v[port ^ (n & 1)] |= pad_state(pads[i]); n++; }
    m.joy[0] = v[0]; m.joy[1] = v[1];
}
static void open_pads(void) {
    for (int i = 0; i < 4; i++) if (pads[i] && !SDL_GameControllerGetAttached(pads[i])) { SDL_GameControllerClose(pads[i]); pads[i] = 0; }
    for (int j = 0; j < SDL_NumJoysticks(); j++) if (SDL_IsGameController(j)) {
        int have = 0, spot = -1;
        for (int i = 0; i < 4; i++) {
            if (!pads[i]) { if (spot < 0) spot = i; }
            else if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == SDL_JoystickGetDeviceInstanceID(j)) have = 1;
        }
        if (!have && spot >= 0) pads[spot] = SDL_GameControllerOpen(j);
    }
}

/* --- Schrift aus dem Zeichensatz-ROM --- */
static void text(u32 *px, int w, int h, int x, int y, int s, const char *t, u32 color) {
    for (; *t; t++, x += 8 * s) {
        u8 c = *t;
        int code = c >= 'a' && c <= 'z' ? c - 96 : c >= 'A' && c <= 'Z' ? c : c == '_' ? 100 : c < 64 ? c : 32;
        for (int j = 0; j < 8 * s; j++) for (int i = 0; i < 8 * s; i++) {
            int X = x + i, Y = y + j;
            if (X >= 0 && Y >= 0 && X < w && Y < h && rom_char[0x800 + code * 8 + j / s] >> (7 - i / s) & 1) px[Y * w + X] = color;
        }
    }
}
static void state_path(char *to, size_t n) { snprintf(to, n, "%s/%016llx.%d.state", data_dir() ? data_dir() : ".", (unsigned long long)disk_id(), slot); }
static void save_state(void) { char p[1200]; state_path(p, sizeof p); tell(state_save(p) ? "Gespeichert" : "Speichern fehlgeschlagen"); }
static void load_state(void) { char p[1200]; state_path(p, sizeof p); tell(state_load(p) ? "Geladen" : "Kein passender Speicherstand"); }
static void set_full(int on) { full = on; SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); }

enum { GO, PORT, DISK, SLOT, SAVE, LOAD, SCALE, SMOOTH, SCAN, COLORS, CHIP, VOLUME, WARP, FULL, RESET, QUIT, ROWS };
static void menu_line(int i, char *t, size_t n) {
    static const char *const name[ROWS] = {"Weiter", "Joystick an Port", "Diskette", "Speicherplatz", "Speichern", "Laden", "Aufloesung", "Glaetten",
        "Bildschirmzeilen", "Farben", "SID", "Lautstaerke", "Ladezeit vorspulen", "Vollbild", "Neustart", "Beenden"};
    char v[40] = "";
    int pal = 0;
    while (pal < n_palettes - 1 && palette != palettes[pal]) pal++;
    switch (i) {
    case PORT: snprintf(v, sizeof v, "%d", port + 1); break;
    case DISK: snprintf(v, sizeof v, "%d %.14s", disk_current() + 1, disk_name(disk_current())); break;
    case SLOT: snprintf(v, sizeof v, "%d", slot); break;
    case SCALE: snprintf(v, sizeof v, "%dx", hd); break;
    case SMOOTH: snprintf(v, sizeof v, "%s", smooth ? "an" : "aus"); break;
    case SCAN: snprintf(v, sizeof v, "%s", crt ? "an" : "aus"); break;
    case COLORS: snprintf(v, sizeof v, "%s", palette_names[pal]); break;
    case CHIP: snprintf(v, sizeof v, "%s", sid_8580 ? "8580" : "6581"); break;
    case VOLUME: snprintf(v, sizeof v, "%d", volume); break;
    case WARP: snprintf(v, sizeof v, "%s", auto_warp ? "an" : "aus"); break;
    case FULL: snprintf(v, sizeof v, "%s", full ? "an" : "aus"); break;
    }
    snprintf(t, n, "%c %-19s%s", i == row ? '>' : ' ', name[i], v);
}
static void menu_use(int dir) {
    int pal = 0;
    while (pal < n_palettes - 1 && palette != palettes[pal]) pal++;
    switch (row) {
    case GO: if (!dir) menu = 0; break;
    case PORT: port ^= 1; break;
    case DISK: if (disk_count()) { pick = (disk_current() + (dir ? dir : 1) + disk_count()) % disk_count(); disk_insert(pick); } break;
    case SLOT: slot = (slot - 1 + (dir ? dir : 1) + 9) % 9 + 1; break;
    case SAVE: if (!dir) { save_state(); menu = 0; } break;
    case LOAD: if (!dir) { load_state(); menu = 0; } break;
    case SCALE: hd = (hd - 1 + (dir ? dir : 1) + 8) % 8 + 1; break;
    case SMOOTH: smooth ^= 1; if (smooth && hd < 2) hd = 4; break;
    case SCAN: crt ^= 1; if (crt && hd < 2) hd = 4; break;
    case COLORS: palette = palettes[(pal + (dir ? dir : 1) + n_palettes) % n_palettes]; break;
    case CHIP: sid_8580 ^= 1; break;
    case VOLUME: volume += dir ? dir : 1; volume = volume < 0 ? 0 : volume > 10 ? 10 : volume; break;
    case WARP: auto_warp ^= 1; break;
    case FULL: set_full(!full); break;
    case RESET: if (!dir) { int was = disk_current(); disk_flush(); machine_reset(); m.autostart = was >= 0 || tape_present(); menu = 0; } break;
    case QUIT: if (!dir) quit = 1; break;
    }
}
static void show(void) {
    u32 *px; int w, h;
    video_scale(&px, &w, &h);
    if (w != tex_w || h != tex_h) {
        if (tex) SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        SDL_SetTextureScaleMode(tex, hd > 1 ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        tex_w = w; tex_h = h;
    }
    if (menu) {
        for (int i = 0; i < w * h; i++) px[i] = px[i] >> 2 & 0x3F3F3F;
        text(px, w, h, 24 * hd, 20 * hd, hd, "Einstellungen", 0xFFFFFF);
        for (int i = 0; i < ROWS; i++) { char t[80]; menu_line(i, t, sizeof t); text(px, w, h, 24 * hd, (40 + 12 * i) * hd, hd, t, i == row ? 0xEDF171 : 0xB2B2B2); }
        text(px, w, h, 24 * hd, 250 * hd, hd, "F9 Tempo  F10 Port  F11 Vollbild", 0x7B7B7B);
    } else if (SDL_GetTicks() < note_until) text(px, w, h, 8 * hd, 8 * hd, hd, note, 0xFFFFFF);
    SDL_UpdateTexture(tex, 0, px, w * 4);
    int ow, oh;
    SDL_GetRendererOutputSize(ren, &ow, &oh);
    /* PAL-Bildpunkte sind etwas schmaler als hoch */
    double a = FB_W * 0.9365 / FB_H;
    SDL_Rect r = {0, 0, ow, oh};
    if (ow > oh * a) r.w = oh * a; else r.h = ow / a;
    r.x = (ow - r.w) / 2; r.y = (oh - r.h) / 2;
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, 0, &r);
    SDL_RenderPresent(ren);
}
static void events(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit = 1;
        else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED) open_pads();
        else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) memset(m.keys, 0, sizeof m.keys);
        else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
            int b = e.cbutton.button;
            if (b == SDL_CONTROLLER_BUTTON_START) menu ^= 1;
            else if (menu) {
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) row = (row + ROWS - 1) % ROWS;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) row = (row + 1) % ROWS;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) menu_use(-1);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) menu_use(1);
                if (b == SDL_CONTROLLER_BUTTON_A) menu_use(0);
            } else if (b == SDL_CONTROLLER_BUTTON_Y) press(key_code("space"), 1);
            else if (b == SDL_CONTROLLER_BUTTON_BACK) press(key_code("f1"), 1);
        } else if (e.type == SDL_CONTROLLERBUTTONUP) {
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_Y) press(key_code("space"), 0);
            if (e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) press(key_code("f1"), 0);
        } else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
            int on = e.type == SDL_KEYDOWN;
            SDL_Scancode s = e.key.keysym.scancode;
            if (on && !e.key.repeat && s == SDL_SCANCODE_F12) { menu ^= 1; memset(m.keys, 0, sizeof m.keys); continue; }
            if (on && menu) {
                if (s == SDL_SCANCODE_UP) row = (row + ROWS - 1) % ROWS;
                if (s == SDL_SCANCODE_DOWN) row = (row + 1) % ROWS;
                if (s == SDL_SCANCODE_LEFT) menu_use(-1);
                if (s == SDL_SCANCODE_RIGHT) menu_use(1);
                if (s == SDL_SCANCODE_RETURN && !e.key.repeat) menu_use(0);
                if (s == SDL_SCANCODE_ESCAPE) menu = 0;
                continue;
            }
            if (e.key.repeat) continue;
            if (s == SDL_SCANCODE_F9) { turbo = on; continue; }
            if (on && s == SDL_SCANCODE_F10) { port ^= 1; tell(port ? "Joystick an Port 2" : "Joystick an Port 1"); continue; }
            if (on && s == SDL_SCANCODE_F11) { set_full(!full); continue; }
            press(c64_key(s), on);
        }
    }
}
/* Vorspulen, wenn nichts zu hoeren ist und das Laufwerk dreht oder das Bild leer ist (Entpacken); eine Eingabe beendet es */
static int loading(void) {
    static int quiet;
    const u8 *p = framebuffer[0];
    int empty = !m.vic.den_seen || !memcmp(p, p + 1, sizeof framebuffer - 1);
    int idle = !(m.joy[0] | m.joy[1]) && sid_silent() && (empty || (m.drv.attached && m.drv.motor));
    quiet = idle ? quiet + 1 : 0;
    return auto_warp && (m.autostart || quiet > 25);
}
int window_main(const char *title) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1080, 816, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    ren = win ? SDL_CreateRenderer(win, -1, 0) : 0;
    if (!ren) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_AudioSpec want = {.freq = RATE, .format = AUDIO_S16SYS, .channels = 1, .samples = 512};
    audio = SDL_OpenAudioDevice(0, 0, &want, 0, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);
    open_pads();
    tell("F12: Einstellungen");
    u64 freq = SDL_GetPerformanceFrequency(), due = SDL_GetPerformanceCounter(), drawn = 0;
    while (!quit) {
        events();
        if (menu) { show(); SDL_Delay(16); due = SDL_GetPerformanceCounter(); continue; }
        sticks();
        script_step(m.frame);
        script_note(m.frame);
        run_frame();
        static i16 buf[4096];
        int n = audio_take(buf, 4096), fast = turbo || loading();
        u64 now = SDL_GetPerformanceCounter();
        if (fast) {
            due = now;
            if (now - drawn > freq / 30) { show(); drawn = now; }
            continue;
        }
        for (int i = 0; i < n; i++) buf[i] = buf[i] * volume / 10;
        if (audio && SDL_GetQueuedAudioSize(audio) < RATE / 5 * 2) SDL_QueueAudio(audio, buf, n * 2);
        due += freq * FRAME_CYCLES / CLOCK;
        if (now > due + freq / 5) due = now;                 /* zu weit zurueck: nicht nachholen */
        while ((now = SDL_GetPerformanceCounter()) < due) SDL_Delay((due - now) * 1000 / freq > 1 ? (due - now) * 1000 / freq - 1 : 0);
        show();
    }
    SDL_Quit();
    return 0;
}
