#ifndef QB_LOG_H
#define QB_LOG_H
#include <stddef.h>
#include <stdint.h>

/*
 * One log format for every process, easy to grep and to read by eye:
 *
 *   000123.456 INFO  alarm    level_change from=OK to=ALARM reason=off-wrist-temperature
 *
 * <seconds.millis on the monotonic clock> <LEVEL> <component> <event> key=value ...
 * Values come from outside (phone, network), so control characters are escaped: a
 * value can never start a new log line.
 */
typedef enum { QB_LOG_DEBUG = 0, QB_LOG_INFO, QB_LOG_WARN, QB_LOG_ERROR } qb_loglevel_t;

/* Formats into buf (always NUL-terminated, never overflows). Returns the length. */
size_t qb_log_format(char *buf, size_t cap, uint64_t t_ms, qb_loglevel_t lvl, const char *comp,
                     const char *event, const char *kv);

/* Sets the component name, minimum level (also read from env QB_LOG_LEVEL=debug|info|warn|error)
   and an optional file (env QB_LOG_FILE) in addition to stderr. */
void qb_log_init(const char *comp);
void qb_log_set_level(qb_loglevel_t lvl);

/* printf-style key=value pairs, e.g. qb_log(QB_LOG_INFO, "reading", "hr=%d temp=%d", hr, t) */
void qb_log(qb_loglevel_t lvl, const char *event, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

#endif
