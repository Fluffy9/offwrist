/*
 * qb_http: a read-only status page. Open http://<this box>:8080 in a phone or PC browser on the same
 * network to see the alarm as a big coloured banner (and hear it). It asks the alarm and analyzer
 * processes what they say and shows that; it cannot change anything and it never connects out.
 * Private-network peers only. If this process dies the alarm is not affected.
 *
 *   qb_http [--listen PORT]        default 8080
 */
#include "alarm_core.h"
#include "analyzer_core.h"
#include "http_core.h"
#include "input_core.h"
#include "qb_ipc.h"
#include "qb_log.h"
#include "qb_status.h"
#include "qb_time.h"
#include "qb_util.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t stop;
static hc_log_t hist;

static void gather(hc_state_t *s) {
    qs_gather(s);
    hc_log_note(&hist, qb_now_ms(), s);
}

static int send_all(int fd, const char *b, int n) {
    int off = 0;
    while (off < n) {
        struct pollfd p = {fd, POLLOUT, 0};
        if (poll(&p, 1, 500) <= 0) return -1;
        ssize_t k = write(fd, b + off, (size_t)(n - off));
        if (k <= 0) return -1;
        off += (int)k;
    }
    return 0;
}

static void serve(int fd) {
    char req[1100];
    size_t got = 0;
    uint64_t until = qb_now_ms() + 500; /* a slow or silent client cannot hold us */
    while (got < sizeof req - 1 && qb_now_ms() < until) {
        struct pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 100) <= 0) continue;
        ssize_t k = read(fd, req + got, sizeof req - 1 - got);
        if (k <= 0) break;
        got += (size_t)k;
        if (memchr(req, '\n', got)) break;
    }
    static char out[8192];
    char body[2200];
    int n;
    switch (hc_route(req, got)) {
    case HC_INDEX: {
        const char *h = hc_index_html();
        n = hc_response(out, sizeof out, 200, "text/html; charset=utf-8", h, strlen(h));
        break;
    }
    case HC_STATUS: {
        hc_state_t s;
        gather(&s);
        int bl = hc_status_json(body, sizeof body, &s, &hist, qb_now_ms());
        n = bl < 0 ? hc_response(out, sizeof out, 400, "text/plain", "error", 5)
                   : hc_response(out, sizeof out, 200, "application/json", body, (size_t)bl);
        break;
    }
    case HC_NOT_FOUND: n = hc_response(out, sizeof out, 404, "text/plain", "not found", 9); break;
    case HC_BAD_METHOD: n = hc_response(out, sizeof out, 405, "text/plain", "read only", 9); break;
    default: n = hc_response(out, sizeof out, 400, "text/plain", "bad request", 11); break;
    }
    if (n > 0) send_all(fd, out, n);
}

int main(int argc, char **argv) {
    int port = 8080;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--listen") && i + 1 < argc) port = atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: qb_http [--listen PORT]\n");
            return 2;
        }
    }
    qb_log_init("http");
    hc_log_init(&hist);
    qb_install_stop(&stop);
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    if (lfd >= 0) setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons((uint16_t)port);
    if (lfd < 0 || bind(lfd, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(lfd, 4) != 0) {
        qb_log(QB_LOG_ERROR, "listen_failed", "port=%d errno=%d", port, errno);
        return 1;
    }
    qb_log(QB_LOG_INFO, "listening", "port=%d pid=%d", port, (int)getpid());
    uint64_t last_sample = 0;
    while (!stop) {
        struct pollfd p = {lfd, POLLIN, 0};
        int r = poll(&p, 1, 100);
        if (qb_now_ms() - last_sample >= 250) { /* keep the history even when nobody has the page open */
            hc_state_t tmp;
            gather(&tmp);
            last_sample = qb_now_ms();
        }
        if (r <= 0) continue;
        struct sockaddr_in peer;
        socklen_t pl = sizeof peer;
        int fd = accept(lfd, (struct sockaddr *)&peer, &pl);
        if (fd < 0) continue;
        if (!ic_is_private_ipv4(ntohl(peer.sin_addr.s_addr))) {
            qb_log(QB_LOG_WARN, "peer_refused", "reason=not-private-network");
            close(fd);
            continue;
        }
        serve(fd);
        close(fd);
    }
    qb_log(QB_LOG_INFO, "stop", "port=%d", port);
    close(lfd);
    return 0;
}
