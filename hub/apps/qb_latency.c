/*
 * qb_latency: measures how long it takes from "the band comes off" to "the alarm is
 * ALARM", through the real processes. Needs qb_alarm and qb_analyzer running.
 *
 *   qb_latency [--trials N] [--interval MS] [--load N]
 *
 * Each trial: warm readings until the alarm says OK, then cold readings every
 * --interval ms (default 500) until the alarm says ALARM. Two numbers per trial:
 *   total     first cold reading sent -> alarm transition (includes the detector's
 *             designed confirmation time of 1.5 s)
 *   pipeline  the reading that completes the detection sent -> alarm transition
 *             (what the system itself adds: scheduling, message passing, decision)
 * Both use the alarm's own timestamp of the transition, not polling time.
 * --load N starts N busy-loop processes for the duration. Nothing is changed on the
 * system apart from the readings sent to the analyzer, so run it on a test setup.
 * The monitor must be started with QB_ALLOW_INJECT=1, or the analyzer refuses the readings.
 */
#include "alarm_core.h"
#include "analyzer_core.h"
#include "qb_ipc.h"
#include "qb_time.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int cmp(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static int level_now(void) {
    qb_msg_t q, a;
    qb_msg_init(&q, QM_QUERY);
    return qb_call("alarm", &q, &a, 300) == 0 && a.type == QM_REPLY_ALARM ? a.v[0] : -1;
}

static void send_reading(int hr, int temp_c10) {
    qb_msg_t m;
    qb_msg_init(&m, QM_READING);
    m.v[0] = hr;
    m.v[1] = temp_c10;
    m.v[2] = 0;
    m.v[3] = QB_SRC_LOCAL_TEST; /* needs the monitor started with QB_ALLOW_INJECT=1 */
    qb_send("analyzer", &m);
}

static void stats(const char *name, double *v, int n) {
    qsort(v, (size_t)n, sizeof *v, cmp);
    printf("%-9s min %7.1f  median %7.1f  p95 %7.1f  max %7.1f ms\n", name, v[0], v[n / 2], v[(int)(n * 0.95) >= n ? n - 1 : (int)(n * 0.95)], v[n - 1]);
}

int main(int argc, char **argv) {
    int trials = 10, interval = 500, load = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--trials") && i + 1 < argc) trials = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--interval") && i + 1 < argc) interval = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--load") && i + 1 < argc) load = atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: qb_latency [--trials N] [--interval MS] [--load N]\n");
            return 2;
        }
    }
    if (trials < 1 || trials > 1000 || interval < 20) return 2;
    pid_t hogs[64];
    int nh = load > 64 ? 64 : load;
    for (int i = 0; i < nh; i++) {
        hogs[i] = fork();
        if (hogs[i] == 0) {
            for (;;) {
            }
        }
    }
    double *total = calloc((size_t)trials, sizeof(double)), *pipe_ = calloc((size_t)trials, sizeof(double));
    int done = 0, failed = 0;
    for (int t = 0; t < trials; t++) {
        /* back on the wrist: warm readings with a changing heart rate until OK */
        int ok = 0;
        for (int i = 0; i < 60 && !ok; i++) {
            send_reading(70 + (i % 5), 362);
            qb_sleep_ms(250);
            ok = level_now() == AL_OK;
        }
        if (!ok) {
            fprintf(stderr, "trial %d: alarm never reached OK (is the system running?)\n", t + 1);
            failed++;
            continue;
        }
        /* band off: heart rate frozen, temperature low, as measured on the real band */
        uint64_t t_first = 0, t_last = 0;
        qb_msg_t q, a;
        int got = 0;
        for (int i = 0; i < 40 && !got; i++) {
            uint64_t t_send = qb_now_ns();
            send_reading(73, 321);
            if (!t_first) t_first = t_send;
            t_last = t_send;
            uint64_t end = qb_now_ms() + (uint64_t)interval;
            while (qb_now_ms() < end) {
                qb_msg_init(&q, QM_QUERY);
                if (qb_call("alarm", &q, &a, 100) == 0 && a.type == QM_REPLY_ALARM && a.v[0] == AL_ALARM) {
                    got = 1;
                    break;
                }
                qb_sleep_ms(2);
            }
        }
        if (!got) {
            fprintf(stderr, "trial %d: no alarm\n", t + 1);
            failed++;
            continue;
        }
        total[done] = (double)(a.t_ns - t_first) / 1e6;
        pipe_[done] = (double)(a.t_ns - t_last) / 1e6;
        printf("trial %2d  total %7.1f ms  pipeline %6.2f ms\n", t + 1, total[done], pipe_[done]);
        fflush(stdout);
        done++;
    }
    for (int i = 0; i < nh; i++) {
        kill(hogs[i], SIGKILL);
        waitpid(hogs[i], NULL, 0);
    }
    if (done) {
        printf("\n%d trials, %d failed, %d busy-loop processes, reading interval %d ms\n", done, failed, nh, interval);
        stats("total", total, done);
        stats("pipeline", pipe_, done);
    }
    free(total);
    free(pipe_);
    return done ? 0 : 1;
}
