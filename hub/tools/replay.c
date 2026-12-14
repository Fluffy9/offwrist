/*
 * Replays a captured session through the wear detector and prints every event with
 * the time it fires. Used to measure detection delay and to look for false alarms.
 *
 *   replay --raw session.replay              lines: <ms> <hex of one 25-byte packet>
 *   replay --qb1 frames.qb1.txt --key KEY    lines: QB1 frames (time = phone epoch_ms, for replay only)
 *
 * Options: --quiet (events only), --tick MS (silent-link check interval, default 200)
 */
#include "band_packet.h"
#include "qb1.h"
#include "wear_detector.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void say(uint64_t t, uint32_t ev, const wd_t *wd) {
    if (ev & WD_EV_LINK_LOST) printf("%9.3f s  LINK LOST\n", (double)t / 1000.0);
    if (ev & WD_EV_LINK_RESTORED) printf("%9.3f s  link restored\n", (double)t / 1000.0);
    if (ev & WD_EV_OFF_WRIST)
        printf("%9.3f s  OFF-WRIST (%s)\n", (double)t / 1000.0, wd_reason_name(wd->reason));
    if (ev & WD_EV_ON_WRIST) printf("%9.3f s  on-wrist\n", (double)t / 1000.0);
}

int main(int argc, char **argv) {
    const char *raw = NULL, *qb1 = NULL, *key = "";
    unsigned tick = 200;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--raw") && i + 1 < argc) raw = argv[++i];
        else if (!strcmp(argv[i], "--qb1") && i + 1 < argc) qb1 = argv[++i];
        else if (!strcmp(argv[i], "--key") && i + 1 < argc) key = argv[++i];
        else if (!strcmp(argv[i], "--tick") && i + 1 < argc) tick = (unsigned)atoi(argv[++i]);
        else { fprintf(stderr, "usage: replay --raw FILE | --qb1 FILE --key KEY [--tick MS]\n"); return 2; }
    }
    if ((!raw && !qb1) || tick == 0) { fprintf(stderr, "give --raw or --qb1\n"); return 2; }

    FILE *f = fopen(raw ? raw : qb1, "r");
    if (!f) { perror("open"); return 1; }

    wd_t wd;
    wd_init(&wd, NULL);
    qb1_guard_t guard;
    qb1_guard_init(&guard);

    char line[512];
    unsigned long n = 0, bad = 0, dropped = 0;
    uint64_t last_t = 0, next_tick = 0, epoch0 = 0;
    int have_epoch = 0;
    int offs = 0, ons = 0, losts = 0;

    while (fgets(line, sizeof line, f)) {
        uint64_t t;
        int hr, temp;
        if (raw) {
            char hex[128];
            unsigned long long ms;
            uint8_t buf[64];
            if (sscanf(line, "%llu %127s", &ms, hex) != 2) { bad++; continue; }
            int len = bp_hex_decode(hex, buf, sizeof buf);
            bp_realtime_t rt;
            if (len < 0 || bp_parse_realtime(buf, (size_t)len, &rt) != 0) { bad++; continue; }
            t = ms; hr = rt.heart_rate; temp = rt.temp_c10;
        } else {
            qb1_frame_t fr;
            int rc = qb1_parse(line, strlen(line), (const uint8_t *)key, strlen(key), &fr);
            if (rc != QB1_OK) { bad++; continue; }
            if (!qb1_guard_accept(&guard, &fr)) { dropped++; continue; }
            if (qb1_reading(&fr, &hr, &temp) != 0) continue;
            if (!have_epoch) { epoch0 = fr.epoch_ms; have_epoch = 1; }
            t = fr.epoch_ms - epoch0;
        }
        /* run the silent-link check for the time that passed before this packet */
        if (n == 0) next_tick = t + tick;
        while (next_tick < t) {
            uint32_t ev = wd_tick(&wd, next_tick);
            say(next_tick, ev, &wd);
            losts += (ev & WD_EV_LINK_LOST) ? 1 : 0;
            next_tick += tick;
        }
        uint32_t ev = wd_sample(&wd, t, hr, temp);
        say(t, ev, &wd);
        offs += (ev & WD_EV_OFF_WRIST) ? 1 : 0;
        ons += (ev & WD_EV_ON_WRIST) ? 1 : 0;
        last_t = t;
        n++;
    }
    fclose(f);
    printf("\n%lu readings over %.1f s, %d off-wrist, %d on-wrist, %d link-lost events; %lu unreadable, %lu dropped\n",
           n, (double)last_t / 1000.0, offs, ons, losts, bad, dropped);
    return 0;
}
