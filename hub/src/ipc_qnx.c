/*
 * QNX native backend: name_attach / MsgReceive / MsgReply / MsgSend.
 * NOT compiled or run by the author (no QNX toolchain was available when this was written):
 * built from the documented API, then checked with a stub header for typos only. Build with
 *   make IPC=qnx CC="qcc -Vgcc_ntoaarch64le" CFLAGS="-std=gnu11 -O2 -Wall -Iinclude"
 * and fall back to the default IPC=posix build if anything in here misbehaves; the POSIX
 * backend also runs on QNX and is the one covered by tests.
 *
 * Semantics differ from the POSIX backend in one way that matters: MsgSend is synchronous,
 * so a sender is blocked until the receiver replies. Every receiver therefore must reply to
 * every message (qb_reply_free replies "ok" if the caller did not), and every send has a
 * timeout so a stuck receiver cannot stall the sender for long.
 */
#include "qb_ipc.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include <time.h>

#define SEND_TIMEOUT_NS 200000000ull /* 200 ms */
#define CACHE 8

struct qb_server {
    name_attach_t *att;
    unsigned long dropped;
};

struct qb_reply {
    int rcvid;
    int replied;
};

static struct {
    char name[40];
    int coid;
} cache[CACHE];

static int coid_for(const char *name) {
    for (int i = 0; i < CACHE; i++)
        if (cache[i].coid > 0 && !strcmp(cache[i].name, name)) return cache[i].coid;
    int c = name_open(name, 0);
    if (c < 0) return -1;
    for (int i = 0; i < CACHE; i++)
        if (cache[i].coid <= 0) {
            snprintf(cache[i].name, sizeof cache[i].name, "%s", name);
            cache[i].coid = c;
            return c;
        }
    return c; /* cache full: usable once, leaked until exit (only 3 names exist in this system) */
}

static void forget(const char *name) {
    for (int i = 0; i < CACHE; i++)
        if (cache[i].coid > 0 && !strcmp(cache[i].name, name)) {
            name_close(cache[i].coid);
            cache[i].coid = 0;
        }
}

qb_server_t *qb_server_open(const char *name) {
    qb_server_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->att = name_attach(NULL, name, 0);
    if (!s->att) {
        free(s);
        return NULL;
    }
    return s;
}

void qb_server_close(qb_server_t *s) {
    if (!s) return;
    name_detach(s->att, 0);
    free(s);
}

unsigned long qb_server_dropped(const qb_server_t *s) { return s->dropped; }

int qb_server_recv(qb_server_t *s, qb_msg_t *out, int timeout_ms, qb_reply_t **reply) {
    struct timespec t0, now;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (reply) *reply = NULL;
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &now);
        long long used = ((long long)now.tv_sec - t0.tv_sec) * 1000 + (now.tv_nsec - t0.tv_nsec) / 1000000;
        long long left = timeout_ms - used;
        if (left < 0) left = 0;
        uint64_t nsec = (uint64_t)left * 1000000ull;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &nsec, NULL);

        union {
            qb_msg_t m;
            struct _pulse pulse;
            unsigned char raw[sizeof(qb_msg_t) + 16];
        } buf;
        struct _msg_info info;
        int rcvid = MsgReceive(s->att->chid, &buf, sizeof buf, &info);
        if (rcvid == -1) {
            if (errno == ETIMEDOUT) return 0;
            if (errno == EINTR) continue;
            return -1;
        }
        if (rcvid == 0) { /* a pulse: clients going away. Release their connection ids. */
            if (buf.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(buf.pulse.scoid);
            continue;
        }
        if (info.msglen != (int)sizeof(qb_msg_t) || !qb_msg_valid(&buf, (int)info.msglen)) {
            s->dropped++;
            MsgError(rcvid, EINVAL);
            continue;
        }
        *out = buf.m;
        qb_reply_t *r = calloc(1, sizeof *r);
        if (!r) {
            MsgError(rcvid, ENOMEM);
            continue;
        }
        r->rcvid = rcvid;
        if (reply) {
            *reply = r;
        } else {
            MsgReply(rcvid, EOK, NULL, 0);
            free(r);
        }
        return 1;
    }
}

int qb_server_reply(qb_reply_t *r, const qb_msg_t *msg) {
    if (!r || r->replied) return -1;
    r->replied = 1;
    return MsgReply(r->rcvid, EOK, msg, sizeof *msg) == -1 ? -1 : 0;
}

void qb_reply_free(qb_reply_t *r) {
    if (!r) return;
    if (!r->replied) MsgReply(r->rcvid, EOK, NULL, 0); /* never leave a sender blocked */
    free(r);
}

static int do_send(const char *name, const qb_msg_t *req, void *rep, size_t replen, int timeout_ms) {
    for (int attempt = 0; attempt < 2; attempt++) {
        int coid = coid_for(name);
        if (coid < 0) return -1;
        uint64_t nsec = timeout_ms > 0 ? (uint64_t)timeout_ms * 1000000ull : SEND_TIMEOUT_NS;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &nsec, NULL);
        int r = MsgSend(coid, req, sizeof *req, rep, replen);
        if (r != -1) return r;
        if (errno == ETIMEDOUT) return -1;
        forget(name); /* the peer restarted: its old connection is dead, open a fresh one */
    }
    return -1;
}

int qb_send(const char *name, const qb_msg_t *msg) { return do_send(name, msg, NULL, 0, 0) == -1 ? -1 : 0; }

int qb_call(const char *name, const qb_msg_t *req, qb_msg_t *rep, int timeout_ms) {
    int r = do_send(name, req, rep, sizeof *rep, timeout_ms);
    return (r != -1 && qb_msg_valid(rep, (int)sizeof *rep)) ? 0 : -1;
}
