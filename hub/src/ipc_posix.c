/* Unix datagram socket backend. Also the one the tests run against. */
#include "qb_ipc.h"
#include "qb_time.h"
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

struct qb_server {
    int fd;
    char path[sizeof(((struct sockaddr_un *)0)->sun_path)];
    unsigned long dropped;
};

struct qb_reply {
    int fd;
    struct sockaddr_un to;
    socklen_t tolen;
};

static const char *run_dir(void) {
    const char *d = getenv("QB_RUN_DIR");
    return d && *d ? d : "/tmp/qb-run";
}

static int name_ok(const char *n) {
    if (!n || !*n || strlen(n) > 32) return 0;
    for (; *n; n++) {
        char c = *n;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    }
    return 1;
}

static int make_path(struct sockaddr_un *sa, const char *name) {
    memset(sa, 0, sizeof *sa);
    sa->sun_family = AF_UNIX;
    int n = snprintf(sa->sun_path, sizeof sa->sun_path, "%s/%s.sock", run_dir(), name);
    return (n > 0 && (size_t)n < sizeof sa->sun_path) ? 0 : -1;
}

qb_server_t *qb_server_open(const char *name) {
    struct sockaddr_un sa;
    if (!name_ok(name) || make_path(&sa, name) != 0) {
        errno = EINVAL;
        return NULL;
    }
    mkdir(run_dir(), 0700);

    /* a socket file with a live owner means the name is taken; a stale one is replaced */
    int probe = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (probe < 0) return NULL;
    if (connect(probe, (struct sockaddr *)&sa, sizeof sa) == 0) {
        close(probe);
        errno = EADDRINUSE;
        return NULL;
    }
    close(probe);
    unlink(sa.sun_path);

    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) return NULL;
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
        int e = errno;
        close(fd);
        errno = e;
        return NULL;
    }
    chmod(sa.sun_path, 0600);
    qb_server_t *s = calloc(1, sizeof *s);
    if (!s) {
        close(fd);
        return NULL;
    }
    s->fd = fd;
    snprintf(s->path, sizeof s->path, "%s", sa.sun_path);
    return s;
}

void qb_server_close(qb_server_t *s) {
    if (!s) return;
    close(s->fd);
    unlink(s->path);
    free(s);
}

unsigned long qb_server_dropped(const qb_server_t *s) { return s->dropped; }

int qb_server_recv(qb_server_t *s, qb_msg_t *out, int timeout_ms, qb_reply_t **reply) {
    uint64_t deadline = qb_now_ms() + (uint64_t)(timeout_ms < 0 ? 0 : timeout_ms);
    if (reply) *reply = NULL;
    for (;;) {
        uint64_t now = qb_now_ms();
        int wait = now >= deadline ? 0 : (int)(deadline - now);
        struct pollfd p = {s->fd, POLLIN, 0};
        int r = poll(&p, 1, wait);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return 0;
        unsigned char buf[sizeof(qb_msg_t) + 16];
        struct sockaddr_un from;
        socklen_t fl = sizeof from;
        ssize_t n = recvfrom(s->fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &fl);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            return -1;
        }
        if (!qb_msg_valid(buf, (int)n)) {
            s->dropped++;
            continue;
        }
        memcpy(out, buf, sizeof *out);
        if (reply) {
            qb_reply_t *rp = calloc(1, sizeof *rp);
            if (rp) {
                rp->fd = s->fd;
                if (fl > sizeof(sa_family_t)) {
                    rp->to = from;
                    rp->tolen = fl;
                }
                *reply = rp;
            }
        }
        return 1;
    }
}

int qb_server_reply(qb_reply_t *r, const qb_msg_t *msg) {
    if (!r || r->tolen == 0) return -1;
    return sendto(r->fd, msg, sizeof *msg, MSG_DONTWAIT, (struct sockaddr *)&r->to, r->tolen) == (ssize_t)sizeof *msg
               ? 0
               : -1;
}

void qb_reply_free(qb_reply_t *r) { free(r); }

int qb_send(const char *name, const qb_msg_t *msg) {
    struct sockaddr_un sa;
    if (!name_ok(name) || make_path(&sa, name) != 0) return -1;
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    ssize_t n = sendto(fd, msg, sizeof *msg, MSG_DONTWAIT, (struct sockaddr *)&sa, sizeof sa);
    close(fd);
    return n == (ssize_t)sizeof *msg ? 0 : -1;
}

int qb_call(const char *name, const qb_msg_t *req, qb_msg_t *rep, int timeout_ms) {
    static unsigned counter;
    struct sockaddr_un to, me;
    if (!name_ok(name) || make_path(&to, name) != 0) return -1;
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    memset(&me, 0, sizeof me);
    me.sun_family = AF_UNIX;
    snprintf(me.sun_path, sizeof me.sun_path, "%s/c.%d.%u.sock", run_dir(), (int)getpid(), counter++);
    unlink(me.sun_path);
    int rc = -1;
    if (bind(fd, (struct sockaddr *)&me, sizeof me) != 0) {
        close(fd);
        return -1;
    }
    if (sendto(fd, req, sizeof *req, MSG_DONTWAIT, (struct sockaddr *)&to, sizeof to) == (ssize_t)sizeof *req) {
        uint64_t deadline = qb_now_ms() + (uint64_t)timeout_ms;
        for (;;) {
            uint64_t now = qb_now_ms();
            if (now >= deadline) break;
            struct pollfd p = {fd, POLLIN, 0};
            int r = poll(&p, 1, (int)(deadline - now));
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) break;
            unsigned char buf[sizeof(qb_msg_t) + 16];
            ssize_t n = recv(fd, buf, sizeof buf, 0);
            if (n > 0 && qb_msg_valid(buf, (int)n)) {
                memcpy(rep, buf, sizeof *rep);
                rc = 0;
                break;
            }
        }
    }
    close(fd);
    unlink(me.sun_path);
    return rc;
}
