#ifndef ALARM_CORE_H
#define ALARM_CORE_H
#include "wear_detector.h"
#include <stdint.h>

/*
 * The alarm decides what the person is told. It is deliberately dumb and it fails loud:
 * anything it cannot positively confirm as fine is not shown as fine.
 *
 *   WAITING  starting up, no word from the analyzer yet (short grace period)
 *   OK       analyzer alive, band on wrist, link up
 *   WARN     analyzer alive, band signal lost. Not an alarm: we do not know that it is off
 *   ALARM    band off the wrist, OR the analyzer went silent, OR no data ever arrived
 *   OFF      disarmed
 *
 * A restarted alarm process starts in WAITING and is told the truth by the very next status
 * message from the analyzer (they are sent several times a second as a heartbeat).
 */
typedef enum { AL_OFF = 0, AL_WAITING, AL_OK, AL_WARN, AL_ALARM } al_level_t;
typedef enum {
    AR_NONE = 0,
    AR_OFF_WRIST_TEMP,
    AR_OFF_WRIST_FLAT,
    AR_ANALYZER_LOST,
    AR_NO_DATA,
    AR_SIGNAL_LOST,
    AR_SIGNAL_LOST_LONG
} al_reason_t;

typedef struct {
    uint32_t watchdog_ms;      /* analyzer silent longer than this -> ALARM (default 1000)    */
    uint32_t startup_grace_ms; /* WAITING this long before "no data" becomes ALARM (3000)     */
    uint32_t link_escalate_ms; /* signal lost this long -> ALARM; 0 = never escalate (0)      */
} al_cfg_t;

typedef struct {
    al_cfg_t cfg;
    int armed;
    int silenced;
    al_level_t level;
    al_reason_t reason;
    uint64_t start_ms;
    uint64_t level_since_ms;
    uint64_t last_status_ms;
    int have_status;
    wd_state_t wd_state;
    wd_reason_t wd_reason;
    int link_lost;
    uint64_t link_lost_since_ms;
    int latched;                /* an off-wrist status was seen and the band was not seen back on the wrist */
    al_reason_t latched_reason;
    unsigned long changes; /* number of level or reason changes so far */
} al_t;

void al_default_cfg(al_cfg_t *cfg);
void al_init(al_t *a, const al_cfg_t *cfg, uint64_t t_ms);

/* Return 1 if the level or reason changed (caller should log / drive outputs), else 0. */
int al_on_status(al_t *a, uint64_t t_ms, wd_state_t st, wd_reason_t why, int link_lost);
int al_tick(al_t *a, uint64_t t_ms);
int al_arm(al_t *a, uint64_t t_ms, int armed);
void al_silence(al_t *a, int on);

int al_sounding(const al_t *a); /* ALARM and not silenced */
const char *al_level_name(al_level_t l);
const char *al_reason_name(al_reason_t r);

#endif
