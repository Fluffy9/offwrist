/*
 * qb_alarm: the last stage. Decides what the person is told and drives the outputs.
 * Fails loud: if the analyzer goes silent, this process alarms by itself.
 *
 * Outputs: a log line on every change, an atomically updated status file
 * ($QB_RUN_DIR/alarm.status) that a screen or script can read, and an optional command
 * (env QB_ALARM_CMD, run as: cmd LEVEL REASON) for a buzzer, LED or anything else.
 */
#include "alarm_core.h"
#include "qb_ipc.h"
#include "qb_log.h"
#include "qb_time.h"
#include "qb_util.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

typedef struct {
    int wd_state, wd_reason, link_lost, hr, temp_c10, steps;
    int have;
} seen_t;

static void write_status_file(const al_t *a, const seen_t *s, uint64_t now) {
    const char *dir = getenv("QB_RUN_DIR");
    char path[200], tmp[210];
    snprintf(path, sizeof path, "%s/alarm.status", dir && *dir ? dir : "/tmp/qb-run");
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "level=%s\nreason=%s\nsounding=%d\narmed=%d\nchanges=%lu\n", al_level_name(a->level),
            al_reason_name(a->reason), al_sounding(a), a->armed, a->changes);
    if (s->have)
        fprintf(f, "band=%s\nlink=%s\nhr=%d\ntemp_c10=%d\nsteps=%d\n", wd_state_name((wd_state_t)s->wd_state),
                s->link_lost ? "lost" : "up", s->hr, s->temp_c10, s->steps);
    fprintf(f, "status_age_ms=%lld\n", a->have_status ? (long long)(now - a->last_status_ms) : -1LL);
    fclose(f);
    rename(tmp, path);
}

static void run_cmd(const al_t *a) {
    const char *cmd = getenv("QB_ALARM_CMD");
    if (!cmd || !*cmd) return;
    const char *argv[] = {cmd, al_level_name(a->level), al_reason_name(a->reason), NULL};
    if (qb_spawn_detached(argv) != 0) qb_log(QB_LOG_WARN, "cmd_failed", "cmd=%s errno=%d", cmd, errno);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    qb_log_init("alarm");
    qb_install_stop(&stop);
    const char *prio = getenv("QB_RT_PRIO");
    if (prio && qb_set_rt_priority(atoi(prio)) != 0)
        qb_log(QB_LOG_WARN, "rt_priority_failed", "prio=%s errno=%d", prio, errno);

    al_cfg_t cfg;
    al_default_cfg(&cfg);
    const char *e;
    if ((e = getenv("QB_WATCHDOG_MS"))) cfg.watchdog_ms = (uint32_t)atoi(e);
    if ((e = getenv("QB_GRACE_MS"))) cfg.startup_grace_ms = (uint32_t)atoi(e);
    if ((e = getenv("QB_LINK_ESCALATE_MS"))) cfg.link_escalate_ms = (uint32_t)atoi(e);

    qb_server_t *srv = qb_server_open("alarm");
    if (!srv) {
        qb_log(QB_LOG_ERROR, "server_open_failed", "errno=%d", errno);
        return 1;
    }
    al_t al;
    al_init(&al, &cfg, qb_now_ms());
    seen_t seen = {0};
    uint64_t last_change_ns = qb_now_ns();
    uint64_t last_file = 0, last_sound_log = 0;
    qb_log(QB_LOG_INFO, "start", "watchdog_ms=%u grace_ms=%u escalate_ms=%u pid=%d", cfg.watchdog_ms,
           cfg.startup_grace_ms, cfg.link_escalate_ms, (int)getpid());
    write_status_file(&al, &seen, qb_now_ms());

    while (!stop) {
        qb_msg_t m;
        qb_reply_t *rp = NULL;
        int r = qb_server_recv(srv, &m, 100, &rp);
        uint64_t now = qb_now_ms();
        int changed = 0;
        al_level_t was_l = al.level;
        al_reason_t was_r = al.reason;
        if (r == 1) {
            switch (m.type) {
            case QM_STATUS:
                seen = (seen_t){m.v[0], m.v[1], m.v[2], m.v[3], m.v[4], m.v[5], 1};
                changed |= al_on_status(&al, now, (wd_state_t)m.v[0], (wd_reason_t)m.v[1], m.v[2] != 0);
                break;
            case QM_ARM:
                changed |= al_arm(&al, now, m.v[0] != 0);
                qb_log(QB_LOG_INFO, "arm", "armed=%d", al.armed);
                break;
            case QM_SILENCE:
                al_silence(&al, m.v[0] != 0);
                qb_log(QB_LOG_INFO, "silence", "on=%d sounding=%d", m.v[0] != 0, al_sounding(&al));
                last_file = 0;
                break;
            case QM_QUERY: {
                qb_msg_t rep;
                qb_msg_init(&rep, QM_REPLY_ALARM);
                rep.v[0] = al.level;
                rep.v[1] = al.reason;
                rep.v[2] = al_sounding(&al);
                rep.v[3] = al.armed;
                rep.v[4] = al.have_status ? (int32_t)(now - al.last_status_ms) : -1;
                rep.v[5] = (int32_t)al.changes;
                rep.t_ns = last_change_ns;
                if (rp) qb_server_reply(rp, &rep);
                break;
            }
            case QM_PING: {
                qb_msg_t rep;
                qb_msg_init(&rep, QM_ACK);
                if (rp) qb_server_reply(rp, &rep);
                break;
            }
            default:
                qb_log(QB_LOG_DEBUG, "ignored_type", "type=%d", m.type);
            }
            qb_reply_free(rp);
        } else if (r < 0 && errno != EINTR) {
            qb_log(QB_LOG_ERROR, "recv_failed", "errno=%d", errno);
            qb_sleep_ms(100);
        }
        changed |= al_tick(&al, now);
        if (changed) {
            last_change_ns = qb_now_ns();
            qb_log(al.level == AL_ALARM ? QB_LOG_WARN : QB_LOG_INFO, "level_change", "from=%s to=%s reason=%s",
                   al_level_name(was_l), al_level_name(al.level), al_reason_name(al.reason));
            (void)was_r;
            run_cmd(&al);
            write_status_file(&al, &seen, now);
            last_file = now;
        } else if (now - last_file >= 500) {
            write_status_file(&al, &seen, now);
            last_file = now;
        }
        if (al_sounding(&al) && now - last_sound_log >= 2000) {
            last_sound_log = now;
            qb_log(QB_LOG_WARN, "ALARM_SOUNDING", "reason=%s since_ms=%llu", al_reason_name(al.reason),
                   (unsigned long long)(now - al.level_since_ms));
        }
    }
    qb_log(QB_LOG_INFO, "stop", "changes=%lu dropped_msgs=%lu", al.changes, qb_server_dropped(srv));
    qb_server_close(srv);
    return 0;
}
