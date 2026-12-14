#ifndef QB1_H
#define QB1_H
#include <stddef.h>
#include <stdint.h>

/*
 * QB1 frames from the phone app (see docs/WIRE_FORMAT.md):
 *   QB1,<session>,<seq>,<epoch_ms>,<kind>,<a>,<b>,<c>,<hmac hex>
 * The signature is HMAC-SHA256 over every byte before the last comma. It proves the
 * frame came from someone holding the shared key and was not altered. It does not
 * encrypt, and it does not prove the numbers came from a real band.
 */

typedef struct {
    char session[25];
    uint64_t seq;
    uint64_t epoch_ms; /* phone clock: informational only, never used for alarms */
    char kind[4];      /* "RT" reading, "LK" link event */
    char a[25], b[25], c[25];
} qb1_frame_t;

#define QB1_OK 0
#define QB1_BAD_FORMAT (-1)
#define QB1_BAD_SIGNATURE (-2)

/* line may end with \n or \r\n. */
int qb1_parse(const char *line, size_t len, const uint8_t *key, size_t keylen, qb1_frame_t *out);

/* For kind "RT": heart rate (-1 if unparseable) and temperature in tenths of C
   (WD_TEMP_NONE-compatible -10000 if absent). Returns 0 on success, -1 if not an RT frame. */
int qb1_reading(const qb1_frame_t *f, int *hr, int *temp_c10);

/* Tracks sessions and sequence numbers so a replayed or reordered frame is refused. */
typedef struct {
    char session[25];
    uint64_t last_seq;
    int have_session;
} qb1_guard_t;

void qb1_guard_init(qb1_guard_t *g);
/* Returns 1 if the frame is new and in order, 0 if it must be dropped. A new session id
   resets the sequence; the caller decides whether an old session id may come back. */
int qb1_guard_accept(qb1_guard_t *g, const qb1_frame_t *f);

#endif
