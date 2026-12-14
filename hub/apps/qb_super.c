/*
 * qb_super: starts the three processes and restarts any that die. Logs how each one ended.
 *
 *   qb_super --bin DIR --key-file FILE (--listen PORT | --stdin) [--http PORT]
 *
 * --http starts the read-only status page (qb_http) as a fourth supervised process.
 */
#include "qb_log.h"
#include "qb_time.h"
#include "qb_util.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

typedef struct {
    const char *name;
    char path[300];
    const char *args[8];
    pid_t pid;
    uint64_t started_ms;
    unsigned restarts;
    unsigned fast_fails;
} child_t;

static void start(child_t *c) {
    pid_t p = fork();
    if (p == 0) {
        execv(c->path, (char *const *)c->args);
        fprintf(stderr, "exec %s failed: %s\n", c->path, strerror(errno));
        _exit(127);
    }
    c->pid = p;
    c->started_ms = qb_now_ms();
    qb_log(p < 0 ? QB_LOG_ERROR : QB_LOG_INFO, "child_start", "name=%s pid=%d restarts=%u", c->name, (int)p,
           c->restarts);
}

int main(int argc, char **argv) {
    const char *bin = ".", *key = NULL, *port = NULL, *http = NULL;
    int use_stdin = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--bin") && i + 1 < argc) bin = argv[++i];
        else if (!strcmp(argv[i], "--key-file") && i + 1 < argc) key = argv[++i];
        else if (!strcmp(argv[i], "--listen") && i + 1 < argc) port = argv[++i];
        else if (!strcmp(argv[i], "--http") && i + 1 < argc) http = argv[++i];
        else if (!strcmp(argv[i], "--stdin")) use_stdin = 1;
        else {
            fprintf(stderr, "usage: qb_super --bin DIR --key-file FILE (--listen PORT | --stdin) [--http PORT]\n");
            return 2;
        }
    }
    if (!key || (!port && !use_stdin)) {
        fprintf(stderr, "usage: qb_super --bin DIR --key-file FILE (--listen PORT | --stdin) [--http PORT]\n");
        return 2;
    }
    qb_log_init("super");
    qb_install_stop(&stop);
    /* QNX (and some launchers) hand us SIGCHLD set to ignore; then waitpid never reports
     * dead children and we cannot restart them. */
    signal(SIGCHLD, SIG_DFL);

    child_t kids[4];
    memset(kids, 0, sizeof kids);
    kids[0].name = "alarm";
    kids[1].name = "analyzer";
    kids[2].name = "input";
    int nk = 3;
    if (http) {
        kids[3].name = "http";
        kids[3].args[1] = "--listen";
        kids[3].args[2] = http;
        nk = 4;
    }
    for (int i = 0; i < nk; i++) {
        snprintf(kids[i].path, sizeof kids[i].path, "%s/qb_%s", bin, kids[i].name);
        kids[i].args[0] = kids[i].path;
    }
    kids[2].args[1] = port ? "--listen" : "--stdin";
    int k = 2;
    if (port) kids[2].args[k++] = port;
    kids[2].args[k++] = "--key-file";
    kids[2].args[k++] = key;

    qb_log(QB_LOG_INFO, "start", "pid=%d bin=%s", (int)getpid(), bin);
    for (int i = 0; i < nk; i++) {
        start(&kids[i]);
        qb_sleep_ms(100); /* alarm first, then analyzer, then the input that feeds them */
    }
    while (!stop) {
        int st = 0;
        pid_t p = waitpid(-1, &st, WNOHANG);
        if (p > 0) {
            for (int i = 0; i < nk; i++) {
                if (kids[i].pid != p) continue;
                uint64_t ran = qb_now_ms() - kids[i].started_ms;
                if (WIFSIGNALED(st))
                    qb_log(QB_LOG_ERROR, "child_died", "name=%s pid=%d signal=%d ran_ms=%llu", kids[i].name, (int)p,
                           WTERMSIG(st), (unsigned long long)ran);
                else
                    qb_log(QB_LOG_ERROR, "child_exit", "name=%s pid=%d code=%d ran_ms=%llu", kids[i].name, (int)p,
                           WEXITSTATUS(st), (unsigned long long)ran);
                /* a process that keeps dying at once is backed off, not restarted in a hot loop */
                kids[i].fast_fails = ran < 3000 ? kids[i].fast_fails + 1 : 0;
                unsigned delay = 50u << (kids[i].fast_fails > 5 ? 5 : kids[i].fast_fails);
                qb_sleep_ms(delay);
                kids[i].restarts++;
                start(&kids[i]);
            }
        } else if (p == 0) {
            qb_sleep_ms(20);
        } else if (errno != EINTR) {
            qb_sleep_ms(100);
        }
    }
    qb_log(QB_LOG_INFO, "stopping", "children=%d", nk);
    for (int i = nk - 1; i >= 0; i--)
        if (kids[i].pid > 0) kill(kids[i].pid, SIGTERM);
    uint64_t until = qb_now_ms() + 2000;
    while (qb_now_ms() < until && waitpid(-1, NULL, WNOHANG) >= 0) qb_sleep_ms(20);
    for (int i = 0; i < nk; i++)
        if (kids[i].pid > 0) kill(kids[i].pid, SIGKILL);
    while (waitpid(-1, NULL, WNOHANG) > 0) {
    }
    return 0;
}
