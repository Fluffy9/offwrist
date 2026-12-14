#ifndef ANALYZER_CORE_H
#define ANALYZER_CORE_H
#include "wear_detector.h"
#include <stdint.h>

/* Where a reading came from (QM_READING v[3]). Only the signed phone link is trusted by default. */
enum { QB_SRC_PHONE = 1, QB_SRC_LOCAL_TEST = 2 };

/* The analyzer: readings in, wear status out. Pure logic around the wear detector. */
typedef struct {
    wd_t wd;
    int last_hr;
    int last_temp_c10;
    uint32_t last_steps;
    uint64_t last_rx_ms;
    unsigned long readings;
    int last_source;
    uint64_t last_source_ms;
    unsigned long source_mixes;
} an_t;

typedef struct {
    wd_state_t state;
    wd_reason_t reason;
    int link_lost;
    int hr;
    int temp_c10;
    uint32_t steps;
    uint64_t age_ms; /* since the last reading, 0 if none yet */
} an_status_t;

/* 1 if a reading from this source may be used. Local test injection needs allow_local_test. */
int an_source_allowed(int source, int allow_local_test);
/* Call for every accepted reading. Returns 1 if the source changed within 2 s of the last reading,
   which means two feeds are talking to the analyzer at once. */
int an_note_source(an_t *a, uint64_t t_ms, int source);

void an_init(an_t *a);
uint32_t an_reading(an_t *a, uint64_t t_ms, int hr, int temp_c10, uint32_t steps);
uint32_t an_link(an_t *a, uint64_t t_ms, int up);
uint32_t an_tick(an_t *a, uint64_t t_ms);
void an_status(const an_t *a, uint64_t t_ms, an_status_t *out);

#endif
