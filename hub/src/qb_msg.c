#include "qb_msg.h"
#include "qb_time.h"
#include <string.h>

void qb_msg_init(qb_msg_t *m, uint16_t type) {
    memset(m, 0, sizeof *m);
    m->magic = QB_MAGIC;
    m->type = type;
    m->t_ns = qb_now_ns();
}

int qb_msg_valid(const void *buf, int len) {
    if (!buf || len != (int)sizeof(qb_msg_t)) return 0;
    qb_msg_t m;
    memcpy(&m, buf, sizeof m);
    return m.magic == QB_MAGIC && m.type >= QM_READING && m.type <= QM_ACK;
}
