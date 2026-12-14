#ifndef HTTP_CORE_H
#define HTTP_CORE_H
#include <stddef.h>

/*
 * The status page: a tiny read-only web server's pure parts. It shows what the alarm process
 * says; it can change nothing. No sockets in here, so it is all unit-testable.
 */
typedef enum { HC_INDEX, HC_STATUS, HC_NOT_FOUND, HC_BAD_REQUEST, HC_BAD_METHOD } hc_route_t;

/* Reads the request line of an HTTP request (req need not be NUL terminated). */
hc_route_t hc_route(const char *req, size_t len);

typedef struct {
    int alarm_up, analyzer_up;       /* did the process answer */
    const char *level, *reason;      /* alarm: e.g. "ALARM", "off-wrist-temperature" */
    int sounding, armed, changes;
    long since_change_ms;
    const char *band, *band_reason;  /* analyzer: "on-wrist" / "OFF-WRIST" / "unknown" */
    int link_lost, hr, steps;
    int temp_c10;                    /* tenths of a degree C, or WD_TEMP_NONE (-10000) */
} hc_state_t;

/* Short history kept by the hub: one entry each time the alarm level or reason changes. */
#define HC_EVENTS 12
typedef struct {
    unsigned long long at_ms;
    const char *level, *reason; /* point at static strings */
} hc_event_t;
typedef struct {
    hc_event_t ev[HC_EVENTS]; /* ring, newest at (total-1) % HC_EVENTS */
    unsigned total;
    const char *last_level, *last_reason;
} hc_log_t;

void hc_log_init(hc_log_t *l);
/* Call with every fresh state. Records an event if level or reason changed (an unreachable alarm
   process counts as the level "NO-ALARM-PROCESS"). Returns 1 if an event was added. */
int hc_log_note(hc_log_t *l, unsigned long long now_ms, const hc_state_t *s);

/* JSON for GET /status, with the newest events first (log may be NULL). Returns the length, or -1
   if cap is too small. */
int hc_status_json(char *buf, size_t cap, const hc_state_t *s, const hc_log_t *log, unsigned long long now_ms);

/* Full HTTP/1.1 response (headers + body). Returns the length, or -1 if cap is too small. */
int hc_response(char *buf, size_t cap, int code, const char *content_type, const char *body, size_t body_len);

/* The page itself (one self-contained HTML document). */
const char *hc_index_html(void);

#endif
