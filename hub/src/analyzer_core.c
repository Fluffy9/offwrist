#include "analyzer_core.h"
#include <stddef.h>

void an_init(an_t *a) {
    *a = (an_t){0};
    wd_init(&a->wd, NULL);
    a->last_temp_c10 = WD_TEMP_NONE;
}

int an_source_allowed(int source, int allow_local_test) {
    if (source == QB_SRC_PHONE) return 1;
    if (source == QB_SRC_LOCAL_TEST) return allow_local_test != 0;
    return 0;
}

int an_note_source(an_t *a, uint64_t t, int source) {
    int mixed = a->last_source != 0 && source != a->last_source && t - a->last_source_ms <= 2000;
    if (mixed) a->source_mixes++;
    a->last_source = source;
    a->last_source_ms = t;
    return mixed;
}

uint32_t an_reading(an_t *a, uint64_t t, int hr, int temp, uint32_t steps) {
    a->last_hr = hr;
    a->last_temp_c10 = temp;
    a->last_steps = steps;
    a->last_rx_ms = t;
    a->readings++;
    return wd_sample(&a->wd, t, hr, temp);
}

uint32_t an_link(an_t *a, uint64_t t, int up) {
    (void)t;
    return up ? 0 : wd_link_down(&a->wd);
}

uint32_t an_tick(an_t *a, uint64_t t) { return wd_tick(&a->wd, t); }

void an_status(const an_t *a, uint64_t t, an_status_t *s) {
    s->state = a->wd.state;
    s->reason = a->wd.reason;
    s->link_lost = a->wd.link_lost;
    s->hr = a->last_hr;
    s->temp_c10 = a->last_temp_c10;
    s->steps = a->last_steps;
    s->age_ms = (a->readings && t >= a->last_rx_ms) ? t - a->last_rx_ms : 0;
}
