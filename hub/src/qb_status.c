#include "qb_status.h"
#include "alarm_core.h"
#include "analyzer_core.h"
#include "qb_ipc.h"
#include "qb_time.h"
#include "wear_detector.h"
#include <string.h>

static int ask(const char *who, uint16_t reply_type, qb_msg_t *rep) {
    qb_msg_t q;
    qb_msg_init(&q, QM_QUERY);
    return qb_call(who, &q, rep, 300) == 0 && rep->type == reply_type;
}

void qs_gather(hc_state_t *s) {
    qb_msg_t a, n;
    memset(s, 0, sizeof *s);
    s->temp_c10 = WD_TEMP_NONE;
    if (ask("alarm", QM_REPLY_ALARM, &a)) {
        s->alarm_up = 1;
        s->level = al_level_name((al_level_t)a.v[0]);
        s->reason = al_reason_name((al_reason_t)a.v[1]);
        s->sounding = a.v[2] != 0;
        s->armed = a.v[3] != 0;
        s->changes = a.v[5];
        s->since_change_ms = (long)((qb_now_ns() - a.t_ns) / 1000000ull);
    }
    if (ask("analyzer", QM_REPLY_ANALYZER, &n)) {
        s->analyzer_up = 1;
        s->band = wd_state_name((wd_state_t)n.v[0]);
        s->band_reason = wd_reason_name((wd_reason_t)n.v[1]);
        s->link_lost = n.v[2] != 0;
        s->hr = n.v[3];
        s->temp_c10 = n.v[4];
        s->steps = n.v[5];
    }
}
