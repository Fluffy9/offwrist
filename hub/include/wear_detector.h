#ifndef WEAR_DETECTOR_H
#define WEAR_DETECTOR_H
#include <stdint.h>

/*
 * Decides whether the band is on a wrist, and whether the link to it is alive.
 *
 * Why not "heart rate lost": measured on a real band, taking it off does NOT make
 * the heart rate go to zero. The band keeps repeating the last value (98 s in the
 * captured test) while skin temperature falls from ~36 C to ~32 C within 1.5 s.
 * So the primary signal is temperature; a long run of the identical heart rate is
 * the backup. A heart rate of 0 is "not measuring", not "off wrist": the band
 * reports 0 for minutes after a connection while still warm on the wrist.
 *
 * Pure logic. Time is passed in (milliseconds, any monotonic source), so the same
 * code runs under test replay and on the device. No allocation, no I/O.
 */

#define WD_TEMP_NONE (-10000) /* temperature not available for this sample */

typedef struct {
    int cold_c10;          /* below this (tenths of C) counts as cold      : 340 */
    int cold_samples;      /* consecutive cold samples needed              : 3   */
    uint32_t cold_ms;      /* and at least this long                       : 1500 */
    int warm_c10;          /* at or above this counts as warm              : 350 */
    int warm_samples;      /* consecutive warm samples to clear            : 5   */
    uint32_t warm_ms;      /* and at least this long                       : 5000 */
    uint32_t flatline_ms;  /* identical heart rate (>0) for this long      : 30000 */
    uint32_t link_lost_ms; /* no packet for this long                      : 5000 */
} wd_cfg_t;

typedef enum { WD_UNKNOWN = 0, WD_ON_WRIST, WD_OFF_WRIST } wd_state_t;
typedef enum { WD_REASON_NONE = 0, WD_REASON_TEMPERATURE, WD_REASON_FLATLINE } wd_reason_t;

/* Events are returned as a bit set. */
#define WD_EV_ON_WRIST 0x01u
#define WD_EV_OFF_WRIST 0x02u
#define WD_EV_LINK_LOST 0x04u
#define WD_EV_LINK_RESTORED 0x08u

typedef struct {
    wd_cfg_t cfg;
    wd_state_t state;
    wd_reason_t reason;
    int link_lost;
    int have_sample;
    uint64_t last_rx_ms;
    uint64_t off_since_ms;
    int last_hr;
    uint64_t hr_changed_ms; /* last real change of the heart rate value */
    uint64_t flat_since_ms; /* start of the current identical-value run; restarts after a gap */
    int cold_count;
    uint64_t cold_since_ms;
    int warm_count;
    uint64_t warm_since_ms;
} wd_t;

void wd_default_cfg(wd_cfg_t *cfg);
void wd_init(wd_t *wd, const wd_cfg_t *cfg);

/* One reading arrived at time t_ms. hr_bpm 0 = no valid measurement. */
uint32_t wd_sample(wd_t *wd, uint64_t t_ms, int hr_bpm, int temp_c10);

/* Call regularly (e.g. every 200 ms) so a silent link is noticed. */
uint32_t wd_tick(wd_t *wd, uint64_t t_ms);

/* The phone says the band link dropped. Marks the link lost at once instead of waiting for
   silence. Returns WD_EV_LINK_LOST if that changed anything. The next sample restores it. */
uint32_t wd_link_down(wd_t *wd);

const char *wd_state_name(wd_state_t s);
const char *wd_reason_name(wd_reason_t r);

#endif
