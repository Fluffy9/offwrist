#ifndef QB_STATUS_H
#define QB_STATUS_H
#include "http_core.h"

/* Asks the alarm and analyzer processes what they say right now. An unreachable process is reported as
   unreachable (alarm_up / analyzer_up = 0), never as "fine". Used by the status page and the screen. */
void qs_gather(hc_state_t *s);

#endif
