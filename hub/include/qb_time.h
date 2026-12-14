#ifndef QB_TIME_H
#define QB_TIME_H
#include <stdint.h>

/* Monotonic clock, shared by every process on the machine. Never the phone's clock. */
uint64_t qb_now_ns(void);
uint64_t qb_now_ms(void);
void qb_sleep_ms(unsigned ms);

#endif
