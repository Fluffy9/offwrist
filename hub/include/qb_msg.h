#ifndef QB_MSG_H
#define QB_MSG_H
#include <stdint.h>

/* The only message that crosses process boundaries. Fixed size, no pointers. */
#define QB_MAGIC 0x31425151u /* "QQB1" little endian marker */

enum {
    QM_READING = 1,  /* input -> analyzer: v0 hr, v1 temp_c10 (-10000 none), v2 steps, v3 source (1 phone, 2 local test) */
    QM_LINK = 2,     /* input -> analyzer: v0 1 up / 0 down */
    QM_STATUS = 3,   /* analyzer -> alarm, every heartbeat: v0 wd_state, v1 wd_reason, v2 link_lost,
                        v3 hr, v4 temp_c10, v5 steps */
    QM_QUERY = 4,    /* anyone -> alarm or analyzer; the reply carries the current state */
    QM_REPLY_ALARM = 5, /* v0 level, v1 reason, v2 sounding, v3 armed, v4 status age ms,
                           v5 level changes so far; t_ns = when the level last changed */
    QM_REPLY_ANALYZER = 6, /* same layout as QM_STATUS; t_ns = now */
    QM_ARM = 7,      /* v0 1 arm / 0 disarm */
    QM_SILENCE = 8,  /* v0 1 silence / 0 unsilence */
    QM_PING = 9,
    QM_ACK = 10
};

typedef struct {
    uint32_t magic;
    uint16_t type;
    uint16_t reserved;
    uint64_t t_ns; /* sender's monotonic clock */
    int32_t v[6];
} qb_msg_t;

void qb_msg_init(qb_msg_t *m, uint16_t type);
/* 1 if the buffer of len bytes is a well-formed message (size, magic, known type). */
int qb_msg_valid(const void *buf, int len);

#endif
