#ifndef UI_H
#define UI_H
#include <SDL.h>
#include "c64.h"
#define FONT_W 14                             /* wie in font.h */
#define FONT_H 28

/* Aktionen, die sich auf Tasten und Controllerknoepfe legen lassen */
enum { A_UP, A_DOWN, A_LEFT, A_RIGHT, A_FIRE, A_JUMP, A_SPACE, A_STOP, A_RETURN, A_F1, A_F3, A_F5, A_F7, A_AUTO, A_SAVE, A_LOAD, A_WARP, A_PORT, A_MENU, A_KBD, A_N };
#define A_STICK 6                             /* so viele Aktionen gehoeren zum Joystick (bis A_JUMP) */
extern const char *action_name[A_N];

/* Belegung: Taste, Knopf, Achse (Nummer * 2 + negativ) oder Steuerkreuz (Nummer * 4 + Richtung) */
enum { B_NONE, B_KEY, B_BUTTON, B_AXIS, B_HAT };
typedef struct { int kind, id; } Bind;

enum { ASPECT_PAL, ASPECT_SQUARE, ASPECT_4_3, ASPECT_16_9, ASPECT_FILL, ASPECT_N };
/* SRC_RAW: alle Tasten gehen unveraendert an den C64, kein Joystick angeschlossen */
enum { SRC_ALL, SRC_KEYBOARD, SRC_PAD, SRC_RAW };
#define SLOTS 9
#define PADS 8
#define DEVICES (2 + PADS)                   /* Tastatur, zweite Tastaturbelegung, Controller */
enum { WHO_AUTO, WHO_OFF = 5 };              /* dazwischen Spieler 1 bis 4 */
typedef struct {
    int fullscreen, vsync, aspect, integer, volume, autofire, slot, learn, start, warp;
    int scale, smooth, crt, blend, palette;  /* -1: wie auf der Befehlszeile */
    int perf, record;                        /* Leistungsanzeige, jedes Spiel aufzeichnen; -1: wie auf der Befehlszeile */
    char address[64];                        /* zuletzt beigetretenes Netzwerkspiel */
    char guid[40], pad_name[80], audio[128];
    Bind key[A_N][2], key2[A_STICK];
    /* je Spiel gemerkt; players 0: automatisch, sid -1: wie auf der Befehlszeile */
    int source, port, players, mouse, sid, who[DEVICES];
} Settings;
extern Settings set;

/* Belegungen gelten je Controllermodell (GUID) */
typedef struct { char guid[40]; int raw; Bind b[A_N][2]; } PadMap;
typedef struct { SDL_GameController *gc; SDL_Joystick *j; SDL_JoystickID id; char name[80]; PadMap *map; i16 rest[16]; } Pad;
extern Pad pads[PADS];
extern int n_pads;

void settings_load(void);
void settings_save(void);
void keys_default(void);
void keys2_default(void);
int players_now(void);                        /* 1 bis 4 */
int device_player(int dev);                   /* 0 bis 3, -1: steuert niemanden */
const char *source_name(int source);
void pad_default(PadMap *m);
void bind_name(const Bind *b, const Pad *p, char *out, int max);
void bind_set(Bind table[A_N][2], int action, int slot, Bind b);

void pads_start(void);
void pads_event(const SDL_Event *e);          /* An- und Abstecken */
Pad *pad_current(void);                       /* Controller, dessen Belegung bearbeitet wird */
int pad_capture(Pad *p, Bind *out);           /* gerade betaetigter Knopf */
int pad_nav(void);                            /* Menuebedienung: Bits wie joy, 16 = ok, 32 = zurueck, 64 = Menue */
extern const int fire_rates[4];               /* Schuesse je Sekunde je Menuestufe */
extern int fire_rate;                         /* --autofire */
int input_poll(void);                         /* setzt Joysticks und Tasten des C64; liefert DO_... */
void input_key(const SDL_KeyboardEvent *k);
void input_release(void);                     /* alles loslassen, Gehaltenes bis zum Loslassen ignorieren */
void input_tap(const char *key);               /* C64-Taste kurz druecken, fuer Geraete ohne Tastatur */
extern int input_warp;                        /* Vorspultaste gedrueckt */

/* Menue */
enum { DO_NOTHING, DO_CLOSE, DO_RESTART, DO_QUIT, DO_STEP, DO_AUDIO, DO_TONE, DO_WINDOW, DO_MENU, DO_SAVE, DO_LOAD, DO_SOURCE, DO_PLAY, DO_TITLE, DO_NET, DO_RELOAD, DO_CONTINUE, DO_PORT, DO_REPLAY };
extern int menu_open;
extern int starting;                          /* Startmenue: dahinter spielt sich das Spiel selbst */
void menu_start(void);
void menu_note(const char *s);
const char *menu_replay(void);                /* gewaehlte Aufzeichnung */
const char *menu_variant(void);               /* gewaehltes Programm oder 0 */
extern int audio_ok;
void ui_init(SDL_Renderer *r);
void ui_text(SDL_Renderer *r, float x, float y, float scale, u32 color, const char *s);
int ui_columns(const char *s);
void ui_banner(SDL_Renderer *r, const char *s);
void menu_show(void);
int menu_event(const SDL_Event *e);           /* liefert DO_... */
int menu_tick(void);
int menu_drop(const char *path);              /* Datei ins Fenster gezogen; nur im Startmenue */
void menu_draw(SDL_Renderer *r);
/* window.c */
void state_path(int slot, char *out, size_t n);       /* 0: Weitermachen */
int state_exists(int slot);
void state_label(int slot, char *out, size_t n);
#if !SDL_VERSION_ATLEAST(2, 0, 18)
#define SDL_GetTicks64 SDL_GetTicks
#endif
#ifdef HANDHELD                               /* oldsdl.c */
SDL_AudioCallback old_callback(void);
int old_QueueAudio(SDL_AudioDeviceID dev, const void *data, u32 n);
u32 old_GetQueuedAudioSize(SDL_AudioDeviceID dev);
void old_ClearQueuedAudio(SDL_AudioDeviceID dev);
u32 old_GetGlobalMouseState(int *x, int *y);
SDL_JoystickID old_JoystickGetDeviceInstanceID(int i);
int old_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *from, const SDL_FRect *to);
int old_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *f);
int old_RenderSetVSync(SDL_Renderer *r, int on);
#ifndef NO_OLDSDL
#define SDL_QueueAudio old_QueueAudio
#define SDL_GetQueuedAudioSize old_GetQueuedAudioSize
#define SDL_ClearQueuedAudio old_ClearQueuedAudio
#define SDL_GetGlobalMouseState old_GetGlobalMouseState
#define SDL_JoystickGetDeviceInstanceID old_JoystickGetDeviceInstanceID
#define SDL_RenderCopyF old_RenderCopyF
#define SDL_RenderFillRectF old_RenderFillRectF
#define SDL_RenderSetVSync old_RenderSetVSync
#endif
#define MENU_KEY "Start"
#elif defined(__SWITCH__)
#define MENU_KEY "+"
#else
#define MENU_KEY "F12"
#endif
#endif
