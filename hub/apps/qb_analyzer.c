/*
 * qb_analyzer: readings in, wear status out. Sends its full status to the alarm several
 * times a second; that doubles as the heartbeat the alarm's watchdog listens for.
 */
#include "analyzer_core.h"
#include "qb_ipc.h"
#include "qb_log.h"
#include "qb_time.h"
#include "qb_util.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

static void fill_status(qb_msg_t *m, uint16_t type, const an_t *a, uint64_t now) {
    an_status_t s;
    an_status(a, now, &s);
    qb_msg_init(m, type);
    m->v[0] = s.state;
    m->v[1] = s.reason;
    m->v[2] = s.link_lost;
    m->v[3] = s.hr;
    m->v[4] = s.temp_c10;
    m->v[5] = (int32_t)s.steps;
}

static void log_events(uint32_t ev, const an_t *a) {
    if (ev & WD_EV_OFF_WRIST)
        qb_log(QB_LOG_WARN, "off_wrist", "reason=%s hr=%d temp_c10=%d", wd_reason_name(a->wd.reason), a->last_hr,
               a->last_temp_c10);
    if (ev & WD_EV_ON_WRIST) qb_log(QB_LOG_INFO, "on_wrist", "hr=%d temp_c10=%d", a->last_hr, a->last_temp_c10);
    if (ev & WD_EV_LINK_LOST) qb_log(QB_LOG_WARN, "link_lost", "last_hr=%d", a->last_hr);
    if (ev & WD_EV_LINK_RESTORED) qb_log(QB_LOG_INFO, "link_restored", "hr=%d", a->last_hr);
}

int main(void) {
    qb_log_init("analyzer");
    qb_install_stop(&stop);
    const char *prio = getenv("QB_RT_PRIO");
    if (prio && qb_set_rt_priority(atoi(prio)) != 0)
        qb_log(QB_LOG_WARN, "rt_priority_failed", "prio=%s errno=%d", prio, errno);
    qb_server_t *srv = qb_server_open("analyzer");
    if (!srv) {
        qb_log(QB_LOG_ERROR, "server_open_failed", "errno=%d", errno);
        return 1;
    }
    an_t an;
    an_init(&an);
    qb_log(QB_LOG_INFO, "start", "pid=%d", (int)getpid());
    uint64_t last_hb = 0, last_stat = 0;
    unsigned long sent_fail = 0, refused = 0, mixes_logged = 0;
    const char *ai = getenv("QB_ALLOW_INJECT");
    int allow_test = ai && ai[0] == '1';
    qb_log(QB_LOG_INFO, "sources", "local_test_readings=%s", allow_test ? "allowed" : "refused");

    while (!stop) {
        qb_msg_t m;
        qb_reply_t *rp = NULL;
        int r = qb_server_recv(srv, &m, 50, &rp);
        uint64_t now = qb_now_ms();
        uint32_t ev = 0;
        int send_now = 0;
        if (r == 1) {
            if (m.type == QM_READING) {
                if (!an_source_allowed(m.v[3], allow_test)) {
                    if (refused++ % 50 == 0)
                        qb_log(QB_LOG_WARN, "reading_refused", "source=%d (local test readings need QB_ALLOW_INJECT=1) count=%lu",
                               m.v[3], refused);
                } else {
                    if (an_note_source(&an, now, m.v[3]) && mixes_logged++ % 20 == 0)
                        qb_log(QB_LOG_WARN, "mixed_sources", "source=%d two feeds are sending readings at once (total=%lu)", m.v[3],
                               an.source_mixes);
                    qb_log(QB_LOG_DEBUG, "reading", "src=%d hr=%d temp_c10=%d steps=%d", m.v[3], m.v[0], m.v[1], m.v[2]);
                    ev = an_reading(&an, now, m.v[0], m.v[1], (uint32_t)m.v[2]);
                }
            } else if (m.type == QM_LINK) {
                qb_log(QB_LOG_INFO, "link_msg", "up=%d", m.v[0]);
                ev = an_link(&an, now, m.v[0] != 0);
            } else if (m.type == QM_QUERY) {
                qb_msg_t rep;
                fill_status(&rep, QM_REPLY_ANALYZER, &an, now);
                if (rp) qb_server_reply(rp, &rep);
            } else if (m.type == QM_PING) {
                qb_msg_t rep;
                qb_msg_init(&rep, QM_ACK);
                if (rp) qb_server_reply(rp, &rep);
            }
            qb_reply_free(rp);
        } else if (r < 0 && errno != EINTR) {
            qb_sleep_ms(100);
        }
        ev |= an_tick(&an, now);
        if (ev) {
            log_events(ev, &an);
            send_now = 1; /* do not wait for the next heartbeat when something changed */
        }
        if (send_now || now - last_hb >= 250) {
            qb_msg_t st;
            fill_status(&st, QM_STATUS, &an, now);
            if (qb_send("alarm", &st) != 0) {
                if (sent_fail++ % 20 == 0) qb_log(QB_LOG_WARN, "alarm_unreachable", "failures=%lu", sent_fail);
            }
            last_hb = now;
        }
        if (now - last_stat >= 10000) {
            last_stat = now;
            an_status_t s;
            an_status(&an, now, &s);
            qb_log(QB_LOG_INFO, "stats", "readings=%lu state=%s link=%s dropped_msgs=%lu", an.readings,
                   wd_state_name(s.state), s.link_lost ? "lost" : "up", qb_server_dropped(srv));
        }
    }
    qb_log(QB_LOG_INFO, "stop", "readings=%lu", an.readings);
    qb_server_close(srv);
    return 0;
}
