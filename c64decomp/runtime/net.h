#ifndef NET_H
#define NET_H
#include "c64.h"
/* Mehrspieler im Netzwerk: alle Rechner rechnen dasselbe Spiel im Gleichschritt, uebertragen werden nur Eingaben.
   Der Gastgeber sammelt sie je Bild ein und verteilt sie. Eingaben wirken `delay` Bilder spaeter, damit sie rechtzeitig da sind. */
#define NET_PORT 46465
#define NET_MAX 4                            /* Spieler einschliesslich Gastgeber */
#define NET_KEYS 6
enum { NET_OFF, NET_HOSTING, NET_JOINING, NET_WAITING, NET_PLAYING };
typedef struct { u8 stick, buttons; signed char dx, dy; u8 n_keys, keys[NET_KEYS]; } NetInput;   /* buttons: 1 linke, 2 rechte Maustaste */
typedef struct { u8 mouse, port, warp, players; } NetRules;  /* gibt der Gastgeber vor */
typedef struct { char address[64]; int fits, players; } NetGame;

extern int net_state, net_seat, net_port;    /* Platz 0 ist der Gastgeber */
int net_host(void);                          /* 0: ging nicht, Grund in net_message */
int net_join(const char *address);           /* "rechner", "rechner:port", "[v6]:port" */
void net_leave(void);
int net_players(void);
int net_start(NetRules rules);               /* nur Gastgeber: aktuellen Zustand an alle, dann geht es los */
void net_poll(void);                         /* oft aufrufen: Verbindungen bedienen */
int net_advance(void);                       /* ein Bild weiter; 0: Eingaben der anderen fehlen noch */
int net_behind(void);                        /* so viele Bilder liegen schon bereit */
u32 net_frame(void);
int net_lag(void);                           /* wartet seit so vielen Millisekunden */
int net_delay(void);
extern int net_resyncs;
const char *net_message(void);               /* einmalige Meldung oder 0 */

/* eigene Eingaben */
void net_stick(u8 stick, u8 buttons);
void net_mouse(int dx, int dy);
void net_key(int code, int down);
/* setzt die Eingaben aller Spieler um (input.c) */
void input_net(const NetInput in[NET_MAX], int n, const NetRules *rules);
void input_net_reset(void);

/* Spiele im eigenen Netz suchen */
int net_search(NetGame *out, int max);       /* laufend aufrufen; liefert die bisher gefundenen */
void net_search_end(void);
void net_addresses(char *out, int max);      /* eigene Adressen zum Weitersagen */
u64 net_id(void);                            /* gleich nur bei gleichem Programm und gleichen Disketten */
#endif
