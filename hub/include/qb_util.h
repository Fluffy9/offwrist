#ifndef QB_UTIL_H
#define QB_UTIL_H
#include <signal.h>
#include <stddef.h>
#include <stdint.h>

/* Best effort SCHED_FIFO priority (1..63). Returns 0 on success. Needs privileges on most systems. */
int qb_set_rt_priority(int prio);
/* Reads a shared key from a text file, trailing whitespace removed. Returns length, -1 on error. */
int qb_load_key(const char *path, uint8_t *key, size_t cap);
/* SIGTERM / SIGINT set *flag. SIGPIPE is ignored. */
void qb_install_stop(volatile sig_atomic_t *flag);
/* Runs cmd with args (no shell), does not wait, children are reaped automatically. */
int qb_spawn_detached(const char *const argv[]);

#endif
