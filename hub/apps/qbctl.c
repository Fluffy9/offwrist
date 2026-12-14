/*
 * qbctl: look at and poke the running system.
 *
 *   qbctl status                  both processes, one screen of text
 *   qbctl level                   just the alarm level (or UNREACHABLE); exit 0 if reachable
 *   qbctl wait LEVEL [ms]         wait until the alarm shows LEVEL (default 5000 ms); exit 0/1
 *   qbctl watch                   print a line whenever the alarm changes
 *   qbctl screen                  full-screen status for a monitor, redraws until Ctrl-C
 *   qbctl inject HR TEMP [STEPS]  send a test reading straight to the analyzer (bypasses the phone);
 *                                 ignored unless the monitor was started with QB_ALLOW_INJECT=1
 *   qbctl link up|down            tell the analyzer the phone link changed
 *   qbctl arm on|off              arm or disarm the alarm
 *   qbctl silence on|off          silence the sound of the current alarm
 */
#include "alarm_core.h"
#include "analyzer_core.h"
#include "qb_ipc.h"
#include "qb_time.h"
#include "qb_util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int query(const char *who, uint16_t reply_type, qb_msg_t *rep) {
    qb_msg_t q;
    qb_msg_init(&q, QM_QUERY);
    if (qb_call(who, &q, rep, 500) != 0 || rep->type != reply_type) return -1;
    return 0;
}

static const char *level_str(int v) { return al_level_name((al_level_t)v); }

static void print_status(void) {
    qb_msg_t a, n;
    if (query("alarm", QM_REPLY_ALARM, &a) != 0) {
        printf("alarm:    UNREACHABLE\n");
    } else {
        double since = (double)(qb_now_ns() - a.t_ns) / 1e9;
        printf("alarm:    %s (%s) sounding=%d armed=%d changes=%d last_change=%.1fs ago status_age=%dms\n",
               level_str(a.v[0]), al_reason_name((al_reason_t)a.v[1]), a.v[2], a.v[3], a.v[5], since, a.v[4]);
    }
    if (query("analyzer", QM_REPLY_ANALYZER, &n) != 0) {
        printf("analyzer: UNREACHABLE\n");
    } else {
        printf("analyzer: %s (%s) link=%s hr=%d steps=%d\n", wd_state_name((wd_state_t)n.v[0]),
               wd_reason_name((wd_reason_t)n.v[1]), n.v[2] ? "LOST" : "up", n.v[3], n.v[5]);
        if (n.v[4] != WD_TEMP_NONE) printf("          skin temperature %.1f C\n", n.v[4] / 10.0);
    }
}

static int send_to(const char *who, qb_msg_t *m) {
    if (qb_send(who, m) != 0) {
        fprintf(stderr, "%s is not running\n", who);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: qbctl status|level|wait|watch|screen|inject|link|arm|silence ...\n");
        return 2;
    }
    const char *c = argv[1];
    if (!strcmp(c, "status")) {
        print_status();
        return 0;
    }
    if (!strcmp(c, "level")) {
        qb_msg_t a;
        if (query("alarm", QM_REPLY_ALARM, &a) != 0) {
            puts("UNREACHABLE");
            return 1;
        }
        puts(level_str(a.v[0]));
        return 0;
    }
    if (!strcmp(c, "wait") && argc >= 3) {
        int ms = argc > 3 ? atoi(argv[3]) : 5000;
        uint64_t until = qb_now_ms() + (uint64_t)ms;
        while (qb_now_ms() < until) {
            qb_msg_t a;
            if (query("alarm", QM_REPLY_ALARM, &a) == 0 && !strcmp(level_str(a.v[0]), argv[2])) return 0;
            qb_sleep_ms(20);
        }
        return 1;
    }
    if (!strcmp(c, "watch")) {
        int last = -1;
        for (;;) {
            qb_msg_t a;
            if (query("alarm", QM_REPLY_ALARM, &a) == 0) {
                int key = a.v[0] * 100 + a.v[1];
                if (key != last) {
                    last = key;
                    printf("%llu %s (%s)\n", (unsigned long long)qb_now_ms(), level_str(a.v[0]),
                           al_reason_name((al_reason_t)a.v[1]));
                    fflush(stdout);
                }
            } else if (last != -2) {
                last = -2;
                printf("%llu UNREACHABLE\n", (unsigned long long)qb_now_ms());
                fflush(stdout);
            }
            qb_sleep_ms(50);
        }
    }
    if (!strcmp(c, "screen")) {
        for (;;) {
            qb_msg_t a, n;
            int ha = query("alarm", QM_REPLY_ALARM, &a) == 0, hn = query("analyzer", QM_REPLY_ANALYZER, &n) == 0;
            const char *col = !ha ? "\033[41;97m" : a.v[0] == AL_ALARM ? "\033[41;97m" : a.v[0] == AL_WARN ? "\033[43;30m"
                              : a.v[0] == AL_OK ? "\033[42;30m" : "\033[100;97m";
            printf("\033[2J\033[H%s\n   %-40s\033[0m\n\n", col, ha ? level_str(a.v[0]) : "NO ALARM PROCESS");
            if (ha) printf("   reason: %s\n", al_reason_name((al_reason_t)a.v[1]));
            if (hn) {
                printf("   band: %s   link: %s\n   heart rate: %d bpm", wd_state_name((wd_state_t)n.v[0]),
                       n.v[2] ? "LOST" : "up", n.v[3]);
                if (n.v[4] != WD_TEMP_NONE) printf("   skin: %.1f C", n.v[4] / 10.0);
                printf("   steps: %d\n", n.v[5]);
            } else {
                printf("   analyzer: NOT RESPONDING\n");
            }
            fflush(stdout);
            qb_sleep_ms(250);
        }
    }
    if (!strcmp(c, "inject") && argc >= 4) {
        qb_msg_t m;
        qb_msg_init(&m, QM_READING);
        m.v[0] = atoi(argv[2]);
        m.v[1] = (int)(strtod(argv[3], NULL) * 10.0 + (strtod(argv[3], NULL) < 0 ? -0.5 : 0.5));
        m.v[2] = argc > 4 ? atoi(argv[4]) : 0;
        m.v[3] = 2; /* QB_SRC_LOCAL_TEST: the analyzer ignores this unless QB_ALLOW_INJECT=1 */
        return send_to("analyzer", &m);
    }
    if (!strcmp(c, "link") && argc >= 3) {
        qb_msg_t m;
        qb_msg_init(&m, QM_LINK);
        m.v[0] = !strcmp(argv[2], "up");
        return send_to("analyzer", &m);
    }
    if (!strcmp(c, "arm") && argc >= 3) {
        qb_msg_t m;
        qb_msg_init(&m, QM_ARM);
        m.v[0] = !strcmp(argv[2], "on");
        return send_to("alarm", &m);
    }
    if (!strcmp(c, "silence") && argc >= 3) {
        qb_msg_t m;
        qb_msg_init(&m, QM_SILENCE);
        m.v[0] = !strcmp(argv[2], "on");
        return send_to("alarm", &m);
    }
    fprintf(stderr, "unknown command\n");
    return 2;
}
