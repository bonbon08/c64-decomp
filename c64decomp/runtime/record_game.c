/* Aufzeichnung der Bewegungen: was am C64 dazugehoert. Neben dem Speicherstand die Zaehler des Profils und was das Spiel auf Disketten geschrieben hat */
#include <stdlib.h>
#include <sys/stat.h>
#include "net.h"
#include "profile.h"
#include "record.h"
const double rec_rate = (double)CLOCK / FRAME_CYCLES;
u64 rec_game(void) { return disk_id(); }
u64 rec_build(void) { return net_id(); }
int rec_folder(char *out, size_t max) {
    if (!data_dir() || !disk_id()) return 0;
    int n = snprintf(out, max, "%s/aufnahmen", data_dir());
    mkdir(out, 0755);
    snprintf(out + n, max - n, "/%016llx", (unsigned long long)disk_id());
    return 1;
}
int rec_pack(u8 **out, size_t *n) {
    int rules[PROFILE_COUNTERS];
    u8 *d, *w;
    size_t k, at;
    u32 size;
    disk_flush();                            /* Geschriebenes erst in die Abbilder */
    if (!state_pack(&d, &k)) return 0;
    profile_counters(rules, 0);
    w = disks_changes(&at);
    *n = 4 + sizeof rules + k + at;
    if ((*out = malloc(*n))) {
        size = k;
        memcpy(*out, &size, 4); memcpy(*out + 4, rules, sizeof rules); memcpy(*out + 4 + sizeof rules, d, k);
        if (at) memcpy(*out + 4 + sizeof rules + k, w, at);
    }
    free(d); free(w);
    return *out != 0;
}
int rec_unpack(const u8 *d, size_t n, int foreign) {
    int rules[PROFILE_COUNTERS];
    enum { HEAD = 4 + sizeof rules };
    u32 size;
    if (n < HEAD) return 0;
    memcpy(&size, d, 4); memcpy(rules, d + 4, sizeof rules);
    if (size > n - HEAD || !state_fits(d + HEAD, size)) return 0;
    if (foreign) {
        disks_fresh(1);                      /* die eigenen Disketten bleiben unberuehrt */
        disks_change(d + HEAD + size, n - HEAD - size);
    }
    joy_adapter = joy_more[0] = joy_more[1] = mouse_on = mouse_x = mouse_y = 0;
    if (!state_unpack(d + HEAD, size)) return 0;
    memset(framebuffer, 0, sizeof framebuffer);
    loading_reset();
    profile_counters(rules, 1);
    return 1;
}
int rec_input_get(u8 *v) {
    u8 more[] = {m.restore, m.joy[0], m.joy[1], joy_more[0], joy_more[1], joy_adapter, mouse_on, mouse_x, mouse_y, disk_current() + 1, sid_8580, fast_load};
    memcpy(v, m.keys, 8); memcpy(v + 8, more, sizeof more);
    return 8 + sizeof more;
}
void rec_input_set(const u8 *v) {
    memcpy(m.keys, v, 8);
    if (m.restore != v[8]) key_set(64, v[8]);
    m.joy[0] = v[9]; m.joy[1] = v[10]; joy_more[0] = v[11]; joy_more[1] = v[12]; joy_adapter = v[13];
    mouse_on = v[14]; mouse_x = v[15]; mouse_y = v[16];
    if (v[17] && v[17] != disk_current() + 1) disk_insert(v[17] - 1);
    sid_8580 = v[18]; fast_load = v[19];
}
u64 rec_hash(void) { return rec_sum(m.ram, sizeof m.ram, rec_sum(m.drv.ram, sizeof m.drv.ram, rec_sum(&m.clk, 8, rec_sum(&m.cpu, sizeof m.cpu, 1)))); }
