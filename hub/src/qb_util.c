#include "qb_util.h"
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int qb_set_rt_priority(int prio) {
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = prio;
    return sched_setscheduler(0, SCHED_FIFO, &sp);
}

int qb_load_key(const char *path, uint8_t *key, size_t cap) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    size_t n = fread(key, 1, cap, f);
    int more = fgetc(f) != EOF;
    fclose(f);
    if (more) return -1; /* longer than the buffer: refuse instead of silently truncating */
    while (n > 0 && (key[n - 1] == '\n' || key[n - 1] == '\r' || key[n - 1] == ' ' || key[n - 1] == '\t')) n--;
    return n ? (int)n : -1;
}

static volatile sig_atomic_t *g_stop;
static void on_stop(int sig) {
    (void)sig;
    if (g_stop) *g_stop = 1;
}

void qb_install_stop(volatile sig_atomic_t *flag) {
    g_stop = flag;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_stop; /* no SA_RESTART: blocking calls return so the loop can see the flag */
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
}

int qb_spawn_detached(const char *const argv[]) {
    signal(SIGCHLD, SIG_IGN);
    pid_t p = fork();
    if (p < 0) return -1;
    if (p == 0) {
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    return 0;
}
