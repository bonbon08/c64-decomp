#define _GNU_SOURCE
/* Startprogramm: mit Fenster oder ohne zum Messen und Pruefen */
#include <errno.h>
#include <stdlib.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include "bus.h"
#include "recomp.h"
#include "learn.h"
#include "mods.h"
#include "net.h"
#include "platform.h"
#include "profile.h"
#include "video.h"
#include "record.h"
int window_main(const char *title);
int start_menu, keep_learning;
const char *capture, *replay;           /* in diese Datei aufzeichnen, diese abspielen */
extern int perf;
char **self_args;                       /* fuer den Neustart mit anderen Mods */
const char *demo_state, *demo_input, *ui_script;
extern int fire_rate;
extern const char *auto_name;
extern u32 *interp_count;

FILE *res_open(const char *path, const char *mode) {
    if (strncmp(path, "@/", 2)) return fopen(path, mode);
    for (const Embedded *e = embedded; e->name; e++) if (!strcmp(e->name, path)) return fmemopen((void *)e->data, e->end - e->data, "rb");
    return 0;
}
const char *data_dir(void) {
    static char dir[1000];
    if (dir[0]) return dir;
    const char *x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
    if (x && *x) snprintf(dir, sizeof dir, "%s", x);
    else if (h) snprintf(dir, sizeof dir, "%s/.local/share", h);
    else return 0;
    strncat(dir, "/c64decomp", sizeof dir - strlen(dir) - 1);
    for (char *p = dir + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(dir, 0755); *p = '/'; }
    if (mkdir(dir, 0755) && errno != EEXIST) { dir[0] = 0; return 0; }
    return dir;
}
static void shot(const char *dir, u32 n) {
    char name[1200];
    snprintf(name, sizeof name, "%s/%06u.ppm", dir, n);
    FILE *f = fopen(name, "wb");
    if (!f) { perror(name); return; }
    u32 *p; int w, h;
    video_scale(&p, &w, &h);
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) { u8 c[3] = {p[i] >> 16, p[i] >> 8, p[i]}; fwrite(c, 1, 3, f); }
    fclose(f);
}
static void wav_head(FILE *f, u32 bytes) {
    u32 h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16, 1 | 1 << 16, RATE, RATE * 2, 2 | 16 << 16, 0x61746164, bytes};
    rewind(f); fwrite(h, 44, 1, f);
}
/* Ohne Fenster im Netz spielen, zum Pruefen: Eingabeskript wirkt als eigener Joystick */
static int net_run(int guests, const char *join, u32 frames) {
    struct timespec nap = {0, 1000000};
    if (!(join ? net_join(join) : net_host())) { fprintf(stderr, "Netz: %s\n", net_message()); return 1; }
    for (u32 wait = 0; net_state != NET_PLAYING; wait++) {
        net_poll();
        const char *s = net_message();
        if (net_state == NET_OFF || wait > 60000) { fprintf(stderr, "Netz: %s\n", s ? s : "niemand da"); return 1; }
        if (net_state == NET_HOSTING && net_players() > guests) net_start((NetRules){.port = 2, .warp = auto_warp});
        nanosleep(&nap, 0);
    }
    u32 last = ~0u, steps = 0;                  /* nach einem Abgleich zaehlt net_frame wieder ab 0 */
    for (u32 idle = 0; net_frame() < frames && idle < 20000; ) {
        net_poll();
        if (net_state != NET_PLAYING) { const char *s = net_message(); fprintf(stderr, "Netz: %s\n", s ? s : "Ende"); return 1; }
        if (net_frame() != last) { u8 old[2] = {m.joy[0], m.joy[1]}, keys[8]; memcpy(keys, m.keys, 8); m.joy[0] = m.joy[1] = 0; script_step(steps++);
            static u8 stick;
            if (script_hit) stick = m.joy[0] | m.joy[1];
            for (int k = 0; k < 64; k++) if ((m.keys[k >> 3] ^ keys[k >> 3]) >> (k & 7) & 1) net_key(k, m.keys[k >> 3] >> (k & 7) & 1);
            memcpy(m.keys, keys, 8); m.joy[0] = old[0]; m.joy[1] = old[1];
            net_stick(stick, 0); last = net_frame(); }
        if (net_advance()) { static i16 drop[4096]; idle = 0; audio_take(drop, 4096); } else { idle++; nanosleep(&nap, 0); }
    }
    printf("Netz: Platz %d von %d, Bild %u, Verzoegerung %d, Abgleiche %d, Speicher %016llx\n", net_seat, net_players(), net_frame(), net_delay(), net_resyncs,
           (unsigned long long)fnv(m.ram, 65536, fnv(&m.clk, 8, FNV)));
    fflush(stdout);
    for (int i = 0; i < 500 && net_state == NET_PLAYING; i++) { net_poll(); nanosleep(&nap, 0); }        /* die anderen brauchen die letzten Bilder noch */
    net_leave();
    return 0;
}
static int has_ending(const char *p, const char *e) { size_t a = strlen(p), b = strlen(e); return a > b && !strcasecmp(p + a - b, e); }

/* Ohne Angabe gestartet, etwa per Doppelklick: das Spiel, fuer das dieses Programm gebaut wurde (medien/liste.txt daneben) */
static int own_media(const char **media, int max) {
    static char dir[1000], path[17][1300];
    char list[1100], line[260];
    int n = 0;
    ssize_t len = readlink("/proc/self/exe", dir, sizeof dir - 1);
    if (len <= 0 || !strrchr(dir, '/')) return 0;
    *strrchr(dir, '/') = 0;
    snprintf(list, sizeof list, "%s/medien/liste.txt", dir);
    FILE *f = fopen(list, "r");
    while (f && n < max && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!*line) continue;
        snprintf(path[n], sizeof path[n], "%s/medien/%s", dir, line);
        media[n] = path[n]; n++;
    }
    if (f) fclose(f);
    return n;
}
static int run(int argc, char **given);
int main(int argc, char **argv) {
    platform_start(argc, argv);
    int rc = run(argc, argv);
    platform_end();
    return rc;
}
static int run(int argc, char **given) {
    int n = 0;
    while (embedded_args[n]) n++;
    char **argv = calloc(argc + n + 1, sizeof *argv);
    argv[0] = given[0];
    for (int i = 0; i < n; i++) argv[1 + i] = (char *)embedded_args[i];     /* eigene Angaben ueberstimmen eingebaute */
    for (int i = 1; i < argc; i++) argv[n + i] = given[i];
    argc += n;
    self_args = given;
    const char *with[MODS], *save_out = 0, *save_in = 0, *install = 0;
    int n_with = 0, use_mods = 1, basic = 0;
    u32 frames = 0, every = 0, hash_every = 0;
    const char *roms = 0, *shots = 0, *learn = 0, *wav = 0, *dump = 0, *from = 0, *to = 0, *media[17];
    int snaps = 0;
    char **call = 0, **render = 0;
    const char *join = 0, *dump_gfx = 0;
    int n_media = 0, no_drive = 0, play = 0, no_learn = 0, guests = 0, scripted = 0;
    for (int i = 1; i < argc; i++) {
#define ARG(x) (!strcmp(argv[i], x) && i + 1 < argc)
        if (ARG("--frames")) frames = atoi(argv[++i]);
        else if (ARG("--roms")) roms = argv[++i];
        else if (ARG("--shots")) shots = argv[++i];
        else if (ARG("--every")) every = atoi(argv[++i]);
        else if (ARG("--hash")) hash_every = atoi(argv[++i]);
        else if (ARG("--input")) { scripted = 1; if (!script_load(argv[++i])) { perror(argv[i]); return 1; } }
        else if (ARG("--learn")) learn = argv[++i];
        else if (ARG("--wav")) wav = argv[++i];
        else if (ARG("--sound-log")) { if (!sound_log(argv[++i])) { perror(argv[i]); return 1; } }
        else if (ARG("--snaps")) { if (!snaps_load(argv[++i])) { perror(argv[i]); return 1; } snaps = 1; }
        else if (ARG("--record")) { if (!script_record(argv[++i])) { perror(argv[i]); return 1; } }
        else if (!strcmp(argv[i], "--sound-call") && i + 8 < argc) { call = argv + i + 1; i += 8; }
        else if (!strcmp(argv[i], "--sound-render") && i + 5 < argc) { render = argv + i + 1; i += 5; }
        else if (ARG("--dump")) dump = argv[++i];
        else if (ARG("--mod")) { if (n_with == MODS) return 2; with[n_with++] = argv[++i]; }
        else if (!strcmp(argv[i], "--no-mods")) use_mods = 0;
        else if (!strcmp(argv[i], "--basic")) basic = 1;
        else if (ARG("--install-mod")) install = argv[++i];
        else if (ARG("--export-saves")) save_out = argv[++i];
        else if (ARG("--import-saves")) save_in = argv[++i];
        else if (ARG("--load-state")) from = argv[++i];
        else if (ARG("--save-state")) to = argv[++i];
        else if (ARG("--name")) auto_name = argv[++i];
        else if (ARG("--hd")) hd = atoi(argv[++i]);
        else if (ARG("--sid")) sid_8580 = !strcmp(argv[++i], "8580");
        else if (ARG("--palette")) { int p = atoi(argv[++i]); if (p >= 1 && p <= n_palettes) palette = palettes[p - 1]; }
        else if (!strcmp(argv[i], "--smooth")) smooth = 4;
        else if (ARG("--aa")) { smooth = atoi(argv[++i]); if (smooth < 0 || smooth > 16 || smooth & (smooth - 1) || smooth == 1) { fprintf(stderr, "--aa: 0, 2, 4, 8 oder 16\n"); return 2; } }
        else if (!strcmp(argv[i], "--blend")) blend = 1;
        else if (ARG("--autofire")) fire_rate = atoi(argv[++i]);
        else if (ARG("--profile")) { if (!profile_load(argv[++i])) { fprintf(stderr, "Profil %s nicht lesbar\n", argv[i]); return 1; } }
        else if (ARG("--pack")) { if (!pack_load(argv[++i])) { fprintf(stderr, "Grafikpaket %s nicht lesbar\n", argv[i]); return 1; } }
        else if (ARG("--dump-gfx")) pack_dump(dump_gfx = argv[++i]);
        else if (ARG("--capture")) capture = argv[++i];
        else if (ARG("--replay")) replay = argv[++i];
        else if (!strcmp(argv[i], "--rec")) rec_auto = 1;
        else if (ARG("--fps")) { perf = atoi(argv[++i]); if (perf < 0 || perf > 2) perf = 1; }
        else if (ARG("--demo-state")) demo_state = argv[++i];
        else if (ARG("--demo-input")) demo_input = argv[++i];
        else if (ARG("--keys")) ui_script = argv[++i];
        else if (ARG("--net-host")) guests = atoi(argv[++i]);
        else if (ARG("--net-join")) join = argv[++i];
        else if (ARG("--net-port")) net_port = atoi(argv[++i]);
        else if (ARG("--verify")) { extern int verify_every; verify_every = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--play")) play = 1;
        else if (!strcmp(argv[i], "--no-learn")) no_learn = 1;
        else if (!strcmp(argv[i], "--keep-learning")) keep_learning = 1;
        else if (!strcmp(argv[i], "--crt")) crt = 1;
        else if (!strcmp(argv[i], "--interp")) use_translated = 0;
        else if (!strcmp(argv[i], "--no-warp")) auto_warp = 0;
        else if (!strcmp(argv[i], "--slow-load")) fast_load = 0;
        else if (!strcmp(argv[i], "--stats")) interp_count = calloc(SPACE, 4);
        else if (!strcmp(argv[i], "--no-drive")) no_drive = 1;
        else if (argv[i][0] == '-') { fprintf(stderr, "Unbekannte oder unvollstaendige Option %s\n", argv[i]); return 2; }
        else if (n_media < 17) media[n_media++] = argv[i];
    }
    if (!n_media && !basic && !call && !render) n_media = own_media(media, 17);
    if (hd < 1 || hd > 8) hd = 1;
    if (render) return sound_render(render, wav_head);
    if (roms ? !roms_load(roms) : !(roms_load("@/roms") || roms_load("/usr/share/vice") || roms_load("/usr/lib/vice") || roms_load("/usr/local/share/vice"))) {
        fprintf(stderr, "C64-ROMs nicht gefunden: VICE installieren oder --roms ORDNER angeben (basic.rom, kernal.rom, char.rom, drive.rom)\n");
        return 1;
    }
    if (no_drive) m.drv.attached = 0;
    recomp_init();
    if (call) { m.drv.attached = 0; audio_on = 0; return sound_call(call); }
    machine_reset();
    for (int i = 0; i < n_media; i++) {
        int tapefile = has_ending(media[i], ".t64") || has_ending(media[i], ".prg");
        if (!(tapefile ? tape_add(media[i]) : disk_add(media[i]))) { fprintf(stderr, "%s: nicht lesbar oder unbekanntes Format\n", media[i]); return 1; }
    }
    if (disk_count()) {
        disk_insert(0);
        if (!m.drv.attached && !no_drive) fprintf(stderr, "Laufwerks-ROM fehlt (drive.rom): Disketten laufen nicht\n");
    }
    if (save_out || save_in || install) {
        char what[200] = "";
        const char *err = !disk_id() ? "Dazu gehört ein Spiel" : save_out ? saves_export(save_out) : save_in ? saves_import(save_in, what, sizeof what) : mod_install(install, what, sizeof what);
        if (err) { fprintf(stderr, "%s: %s\n", save_out ? save_out : save_in ? save_in : install, err); return 1; }
        printf(save_out ? "Spielstände gespeichert: %s\n" : save_in ? "Eingespielt: %s\n" : "Mod eingerichtet und eingeschaltet: %s\n", save_out ? save_out : what);
        return 0;
    }
    for (int i = 0; i < n_with; i++) { const char *err = mod_load(with[i]); if (err) { fprintf(stderr, "Mod %s: %s\n", with[i], err); return 1; } }
    if (!frames && use_mods && !n_with && !learn && !call && !render && disk_id()) mods_load();
    if (mods_hash && disk_count()) { disks_fresh(0); disk_insert(0); }
    m.autostart = n_media > 0;
    if (learn) trace_start();
    if (keep_learning && frames && disk_id()) {        /* ohne Fenster, zum Pruefen */
        char text[300] = "";
        if (learn_needed() && learn_build()) { while (learn_poll(text, sizeof text)) nanosleep(&(struct timespec){0, 10000000}, 0); printf("Gelerntes: %s\n", text); }
        learn_load();
        learn_begin();
    }
    if ((smooth || crt || blend) && hd < 2) hd = 4;
    if (guests || join) { audio_on = 0; if (!frames) { fprintf(stderr, "--net-host und --net-join brauchen --frames; im Fenster geht es ueber das Startmenue\n"); return 2; } return net_run(guests, join, frames); }
    if (from && !state_load(from)) { fprintf(stderr, "Speicherstand %s passt nicht\n", from); return 1; }
    audio_on = !frames || wav;
    if (!frames) {
        start_menu = !(play || replay || capture || learn || from || scripted || dump_gfx || calls_on || recording());
        keep_learning = !no_learn && !learn && use_translated && !calls_on;
        int r = window_main(n_media ? disk_count() ? disk_name(0) : media[0] : "C64");
        if (learn && !trace_save(learn)) { perror(learn); return 1; }
        disk_flush();
        script_record_end(m.frame);
        if (!pack_dump_save()) { perror(dump_gfx); return 1; }
        return r || !sound_done();
    }
    FILE *w = 0;
    u32 bytes = 0;
    if (wav) { if (!(w = fopen(wav, "wb"))) { perror(wav); return 1; } wav_head(w, 0); }
    const char *no = capture ? rec_start(capture) : replay ? play_start(replay) : 0;
    if (no) { fprintf(stderr, "%s: %s\n", capture ? capture : replay, no); return 1; }
    u32 done = 0;                               /* bei der Wiedergabe springt m.frame */
    u32 start = m.frame;
    while (replay ? done < frames : m.frame - start < frames) {
        script_step(m.frame);
        profile_frame();
        u8 own[2] = {m.joy[0], m.joy[1]};
        m.joy[0] |= auto_joy[0]; m.joy[1] |= auto_joy[1];
        if (!rec_frame()) break;
        done++;
        run_frame();
        m.joy[0] = own[0]; m.joy[1] = own[1];
        pack_collect();
        if (snaps && !snaps_left) break;
        static i16 buf[4096];
        int got;
        while ((got = audio_take(buf, 4096))) if (w) { fwrite(buf, 2, got, w); bytes += got * 2; }
        if (shots && every && (m.frame - start) % every == 0) shot(shots, m.frame);
        if (hash_every && m.frame % hash_every == 0) {
            u64 h = fnv(framebuffer, sizeof framebuffer, fnv(m.ram, 65536, FNV));
            h = fnv(&m.clk, 8, fnv(&m.cpu, sizeof m.cpu, h));
            h = fnv(m.sid.r, 32, fnv(m.drv.ram, 2048, h));
            printf("%u %016llx\n", m.frame, (unsigned long long)h);
        }
    }
    for (int k = 0; interp_count && k < 25; k++) {
        u32 best = 0;
        for (u32 a = 0; a < SPACE; a++) if (interp_count[a] > interp_count[best]) best = a;
        if (interp_count[best]) printf("%05x %u\n", best, interp_count[best]);
        interp_count[best] = 0;
    }
    if (w) { wav_head(w, bytes); fclose(w); }
    if (dump) { FILE *f = fopen(dump, "wb"); if (!f || fwrite(m.ram, 65536, 1, f) != 1) { perror(dump); return 1; } fclose(f); }
    if (learn && !trace_save(learn)) { perror(learn); return 1; }
    if (keep_learning) learn_save();
    if (!pack_dump_save()) { perror(dump_gfx); return 1; }
    if (to && !state_save(to)) { perror(to); return 1; }
    rec_stop();
    if (replay) { printf("%s: %u Bilder\n", play_result(), done); if (play_differs()) return 4; }
    disk_flush();
    if (!sound_done()) { perror("--sound-log"); return 1; }
    int verify_result(void), same = verify_result();
    if (n_interp + n_native) printf("%u Bilder, PC %04x%s, Interpreter %llu Befehle, uebersetzt %llu Aufrufe, Spur %d\n", m.frame, m.cpu.pc, m.cpu.jammed ? " (JAM)" : "",
           (unsigned long long)n_interp, (unsigned long long)n_native, m.drv.half / 2 + 1);
    return !same;
}
