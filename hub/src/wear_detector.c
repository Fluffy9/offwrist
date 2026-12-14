#include "wear_detector.h"
#include <string.h>

void wd_default_cfg(wd_cfg_t *c) {
    c->cold_c10 = 340;
    c->cold_samples = 3;
    c->cold_ms = 1500;
    c->warm_c10 = 350;
    c->warm_samples = 5;
    c->warm_ms = 5000;
    c->flatline_ms = 30000;
    c->link_lost_ms = 5000;
}

void wd_init(wd_t *wd, const wd_cfg_t *cfg) {
    memset(wd, 0, sizeof *wd);
    if (cfg) wd->cfg = *cfg;
    else wd_default_cfg(&wd->cfg);
}

uint32_t wd_sample(wd_t *wd, uint64_t t, int hr, int temp) {
    uint32_t ev = 0;
    const wd_cfg_t *c = &wd->cfg;

    if (wd->link_lost) {
        wd->link_lost = 0;
        ev |= WD_EV_LINK_RESTORED;
    }
    if (!wd->have_sample) {
        wd->have_sample = 1;
        wd->last_hr = hr;
        wd->hr_changed_ms = t;
        wd->flat_since_ms = t;
    } else if (t - wd->last_rx_ms >= c->link_lost_ms) {
        /* We were blind for a while. Silence is not evidence: restart the run counters
           instead of letting "the same heart rate as before the gap" look like a flatline. */
        wd->flat_since_ms = t; /* a gap is not a heart rate change either */
        wd->cold_count = 0;
        wd->warm_count = 0;
    }
    wd->last_rx_ms = t;

    if (hr != wd->last_hr) {
        wd->last_hr = hr;
        wd->hr_changed_ms = t;
        wd->flat_since_ms = t;
    }

    if (temp != WD_TEMP_NONE && temp < c->cold_c10) {
        if (wd->cold_count == 0) wd->cold_since_ms = t;
        wd->cold_count++;
    } else {
        wd->cold_count = 0;
    }
    if (temp != WD_TEMP_NONE && temp >= c->warm_c10) {
        if (wd->warm_count == 0) wd->warm_since_ms = t;
        wd->warm_count++;
    } else {
        wd->warm_count = 0;
    }

    int cold_confirmed = wd->cold_count >= c->cold_samples && t - wd->cold_since_ms >= c->cold_ms;
    int flat = hr > 0 && t - wd->flat_since_ms >= c->flatline_ms;
    int warm_confirmed = wd->warm_count >= c->warm_samples && t - wd->warm_since_ms >= c->warm_ms;

    if (wd->state != WD_OFF_WRIST) {
        if (cold_confirmed || flat) {
            wd->state = WD_OFF_WRIST;
            wd->reason = cold_confirmed ? WD_REASON_TEMPERATURE : WD_REASON_FLATLINE;
            wd->off_since_ms = t;
            ev |= WD_EV_OFF_WRIST;
        } else if (wd->state == WD_UNKNOWN) {
            /* first confirmation of a worn band: warm (or no temperature) with a live heart rate */
            int warm_ok = warm_confirmed || (temp == WD_TEMP_NONE && hr > 0);
            if (warm_ok && hr > 0) {
                wd->state = WD_ON_WRIST;
                wd->reason = WD_REASON_NONE;
                ev |= WD_EV_ON_WRIST;
            }
        }
    } else {
        /* back on: warm again AND the heart rate moves again. The repeated stale value
           stays frozen after the band is off, so a changed value proves a live sensor. */
        int warm_ok = warm_confirmed || temp == WD_TEMP_NONE;
        if (warm_ok && hr > 0 && wd->hr_changed_ms > wd->off_since_ms) {
            wd->state = WD_ON_WRIST;
            wd->reason = WD_REASON_NONE;
            ev |= WD_EV_ON_WRIST;
        }
    }
    return ev;
}

uint32_t wd_tick(wd_t *wd, uint64_t t) {
    if (wd->have_sample && !wd->link_lost && t - wd->last_rx_ms >= wd->cfg.link_lost_ms) {
        wd->link_lost = 1;
        return WD_EV_LINK_LOST;
    }
    return 0;
}

uint32_t wd_link_down(wd_t *wd) {
    if (wd->link_lost) return 0;
    wd->link_lost = 1;
    return WD_EV_LINK_LOST;
}

const char *wd_state_name(wd_state_t s) {
    return s == WD_ON_WRIST ? "on-wrist" : s == WD_OFF_WRIST ? "OFF-WRIST" : "unknown";
}

const char *wd_reason_name(wd_reason_t r) {
    return r == WD_REASON_TEMPERATURE ? "temperature" : r == WD_REASON_FLATLINE ? "flatline" : "-";
}
