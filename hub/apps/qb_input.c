/*
 * qb_input: receives QB1 lines from the phone, checks them, and hands readings to the
 * analyzer. This process never opens an outgoing connection: it only listens.
 *
 *   qb_input --listen PORT --key-file FILE     TCP, private-network peers only
 *   qb_input --stdin --key-file FILE           lines on stdin (tests, replay)
 */
#include "input_core.h"
#include "linebuf.h"
#include "qb_ipc.h"
#include "qb_log.h"
#include "qb_time.h"
#include "qb_util.h"
#include "wear_detector.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

typedef struct {
    ic_t ic;
    unsigned long refused_logged;
} ctx_t;

static void to_analyzer(const ic_out_t *o) {
    qb_msg_t m;
    if (o->kind == IC_READING) {
        qb_msg_init(&m, QM_READING);
        m.v[0] = o->hr;
        m.v[1] = o->temp_c10;
        m.v[2] = (int32_t)o->steps;
        m.v[3] = 1; /* QB_SRC_PHONE: this came through the signed link */
    } else {
        qb_msg_init(&m, QM_LINK);
        m.v[0] = o->kind == IC_LINK_UP;
    }
    if (qb_send("analyzer", &m) != 0) qb_log(QB_LOG_WARN, "analyzer_unreachable", "kind=%d", o->kind);
}

static void send_link(int up) {
    ic_out_t o = {up ? IC_LINK_UP : IC_LINK_DOWN, 0, WD_TEMP_NONE, 0};
    to_analyzer(&o);
}

static void on_line(const char *line, size_t len, void *vctx) {
    ctx_t *c = vctx;
    ic_out_t o;
    unsigned long before = c->ic.bad_format + c->ic.bad_signature + c->ic.replayed + c->ic.ignored;
    if (ic_line(&c->ic, line, len, &o)) {
        to_analyzer(&o);
        return;
    }
    unsigned long total = c->ic.bad_format + c->ic.bad_signature + c->ic.replayed + c->ic.ignored;
    if (total != before && (c->refused_logged < 20 || total % 100 == 0)) {
        c->refused_logged++;
        qb_log(QB_LOG_WARN, "refused", "format=%lu signature=%lu replay=%lu ignored=%lu len=%zu", c->ic.bad_format,
               c->ic.bad_signature, c->ic.replayed, c->ic.ignored, len);
    }
}

static int listen_on(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(fd, 2) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int main(int argc, char **argv) {
    int port = 0, use_stdin = 0;
    const char *keyfile = getenv("QB_KEY_FILE");
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--listen") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--stdin")) use_stdin = 1;
        else if (!strcmp(argv[i], "--key-file") && i + 1 < argc) keyfile = argv[++i];
        else {
            fprintf(stderr, "usage: qb_input (--listen PORT | --stdin) --key-file FILE\n");
            return 2;
        }
    }
    qb_log_init("input");
    qb_install_stop(&stop);
    if ((!port && !use_stdin) || !keyfile) {
        fprintf(stderr, "usage: qb_input (--listen PORT | --stdin) --key-file FILE\n");
        return 2;
    }
    uint8_t key[128];
    int kl = qb_load_key(keyfile, key, sizeof key);
    static ctx_t ctx;
    if (kl < 0 || ic_init(&ctx.ic, key, (size_t)kl) != 0) {
        qb_log(QB_LOG_ERROR, "key_unreadable", "file=%s", keyfile);
        return 1;
    }
    memset(key, 0, sizeof key);
    lb_t lb;
    lb_init(&lb);

    int lfd = -1, cfd = use_stdin ? 0 : -1;
    if (!use_stdin) {
        lfd = listen_on(port);
        if (lfd < 0) {
            qb_log(QB_LOG_ERROR, "listen_failed", "port=%d errno=%d", port, errno);
            return 1;
        }
        qb_log(QB_LOG_INFO, "listening", "port=%d pid=%d", port, (int)getpid());
    }
    uint64_t last_stat = qb_now_ms();

    while (!stop) {
        struct pollfd p[2];
        int np = 0, ci = -1, li = -1;
        if (lfd >= 0) { li = np; p[np++] = (struct pollfd){lfd, POLLIN, 0}; }
        if (cfd >= 0) { ci = np; p[np++] = (struct pollfd){cfd, POLLIN, 0}; }
        int r = poll(p, (nfds_t)np, 200);
        if (r < 0 && errno != EINTR) break;
        if (r > 0 && li >= 0 && (p[li].revents & POLLIN)) {
            struct sockaddr_in peer;
            socklen_t pl = sizeof peer;
            int nfd = accept(lfd, (struct sockaddr *)&peer, &pl);
            if (nfd >= 0) {
                uint32_t ip = ntohl(peer.sin_addr.s_addr);
                if (!ic_is_private_ipv4(ip)) {
                    qb_log(QB_LOG_WARN, "peer_refused", "reason=not-private-network");
                    close(nfd);
                } else {
                    if (cfd >= 0) close(cfd);
                    cfd = nfd;
                    lb_init(&lb);
                    char ipb[32];
                    inet_ntop(AF_INET, &peer.sin_addr, ipb, sizeof ipb);
                    qb_log(QB_LOG_INFO, "peer_connected", "ip=%s", ipb);
                }
            }
        }
        if (r > 0 && ci >= 0 && (p[ci].revents & (POLLIN | POLLHUP | POLLERR))) {
            char buf[512];
            ssize_t n = read(cfd, buf, sizeof buf);
            if (n > 0) {
                lb_feed(&lb, buf, (size_t)n, on_line, &ctx);
            } else if (n == 0 || (errno != EINTR && errno != EAGAIN)) {
                qb_log(QB_LOG_INFO, "peer_closed", "accepted=%lu", ctx.ic.ok);
                if (use_stdin) break;
                close(cfd);
                cfd = -1;
                send_link(0); /* the sender is gone: say so, do not let silence look like "fine" */
            }
        }
        uint64_t now = qb_now_ms();
        if (now - last_stat >= 10000) {
            last_stat = now;
            qb_log(QB_LOG_INFO, "stats", "ok=%lu format=%lu signature=%lu replay=%lu ignored=%lu too_long=%lu",
                   ctx.ic.ok, ctx.ic.bad_format, ctx.ic.bad_signature, ctx.ic.replayed, ctx.ic.ignored, lb.too_long);
        }
    }
    qb_log(QB_LOG_INFO, "stop", "ok=%lu", ctx.ic.ok);
    if (lfd >= 0) close(lfd);
    return 0;
}
