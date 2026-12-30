#ifndef PROFILE_H
#define PROFILE_H
/* Angaben zum Spiel aus c64decomp/profiles, -1 oder leer: unbekannt */
typedef struct {
    char name[80], info[240];
    int port, players, mouse, input, sid;
    struct { char name[40], file[17]; } variant[4];
    int n_variants;
} Game;
extern Game game;
int profile_load(const char *path);
void profile_frame(void);               /* Regeln anwenden: druecken, Diskette wechseln, Hinweis */
void profile_reset(void);
enum { PROFILE_COUNTERS = 34 };
void profile_counters(int *v, int set); /* Stand der Regeln, fuers Netzwerkspiel */
const char *profile_hint(void);
extern unsigned char auto_joy[2];
#endif
