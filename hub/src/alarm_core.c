#include "alarm_core.h"

void al_default_cfg(al_cfg_t *c) {
    c->watchdog_ms = 1000;
    c->startup_grace_ms = 3000;
    c->link_escalate_ms = 0;
}

/* Decides the level from everything we know. The order of the checks is the policy. */
static void decide(const al_t *a, uint64_t t, al_level_t *lv, al_reason_t *why) {
    *lv = AL_OK;
    *why = AR_NONE;
    if (!a->armed) {
        *lv = AL_OFF;
        return;
    }
    if (!a->have_status) {
        if (t < a->start_ms || t - a->start_ms < a->cfg.startup_grace_ms) {
            *lv = AL_WAITING;
        } else {
            *lv = AL_ALARM;
            *why = AR_NO_DATA;
        }
        return;
    }
    if (t > a->last_status_ms && t - a->last_status_ms > a->cfg.watchdog_ms) {
        *lv = AL_ALARM;
        *why = AR_ANALYZER_LOST;
        return;
    }
    if (a->latched || a->wd_state == WD_OFF_WRIST) {
        /* Stay ALARM while latched. A restarted analyzer goes UNKNOWN then may
           falsely claim ON_WRIST on temperature flicker; that must not clear. */
        *lv = AL_ALARM;
        *why = a->latched ? a->latched_reason
                          : (a->wd_reason == WD_REASON_FLATLINE ? AR_OFF_WRIST_FLAT : AR_OFF_WRIST_TEMP);
        return;
    }
    if (a->link_lost) {
        if (a->cfg.link_escalate_ms && t > a->link_lost_since_ms &&
            t - a->link_lost_since_ms > a->cfg.link_escalate_ms) {
            *lv = AL_ALARM;
            *why = AR_SIGNAL_LOST_LONG;
        } else {
            *lv = AL_WARN;
            *why = AR_SIGNAL_LOST;
        }
        return;
    }
    if (a->wd_state == WD_UNKNOWN) *lv = AL_WAITING;
}

static int apply(al_t *a, uint64_t t) {
    al_level_t lv;
    al_reason_t why;
    decide(a, t, &lv, &why);
    if (lv == a->level && why == a->reason) return 0;
    a->level = lv;
    a->reason = why;
    a->level_since_ms = t;
    a->silenced = 0; /* silence belongs to one specific alarm */
    a->changes++;
    return 1;
}

void al_init(al_t *a, const al_cfg_t *cfg, uint64_t t) {
    al_cfg_t d;
    if (!cfg) {
        al_default_cfg(&d);
        cfg = &d;
    }
    *a = (al_t){0};
    a->cfg = *cfg;
    a->armed = 1;
    a->start_ms = t;
    a->level_since_ms = t;
    a->level = AL_WAITING;
    a->reason = AR_NONE;
}

int al_on_status(al_t *a, uint64_t t, wd_state_t st, wd_reason_t why, int link_lost) {
    wd_state_t prev = a->wd_state;
    a->have_status = 1;
    a->last_status_ms = t;
    a->wd_state = st;
    a->wd_reason = why;
    if (st == WD_OFF_WRIST) {
        a->latched = 1;
        a->latched_reason = why == WD_REASON_FLATLINE ? AR_OFF_WRIST_FLAT : AR_OFF_WRIST_TEMP;
    } else if (st == WD_ON_WRIST) {
        /* Only clear if this analyzer instance still knew we were off. UNKNOWN ->
           ON_WRIST after a crash is not proof the band is back on. */
        if (!a->latched || prev == WD_OFF_WRIST) a->latched = 0;
    }
    if (link_lost && !a->link_lost) a->link_lost_since_ms = t;
    a->link_lost = link_lost ? 1 : 0;
    return apply(a, t);
}

int al_tick(al_t *a, uint64_t t) { return apply(a, t); }

int al_arm(al_t *a, uint64_t t, int armed) {
    a->armed = armed ? 1 : 0;
    if (a->armed && !a->have_status) a->start_ms = t;
    return apply(a, t);
}

void al_silence(al_t *a, int on) { a->silenced = (on && a->level == AL_ALARM) ? 1 : 0; }

int al_sounding(const al_t *a) { return a->level == AL_ALARM && !a->silenced; }

const char *al_level_name(al_level_t l) {
    switch (l) {
    case AL_OFF: return "OFF";
    case AL_WAITING: return "WAITING";
    case AL_OK: return "OK";
    case AL_WARN: return "WARN";
    default: return "ALARM";
    }
}

const char *al_reason_name(al_reason_t r) {
    switch (r) {
    case AR_OFF_WRIST_TEMP: return "off-wrist-temperature";
    case AR_OFF_WRIST_FLAT: return "off-wrist-flatline";
    case AR_ANALYZER_LOST: return "analyzer-lost";
    case AR_NO_DATA: return "no-data";
    case AR_SIGNAL_LOST: return "signal-lost";
    case AR_SIGNAL_LOST_LONG: return "signal-lost-long";
    default: return "none";
    }
}
