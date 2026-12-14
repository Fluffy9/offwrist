#include "qb_log.h"
#include "qb_time.h"
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static char g_comp[16] = "qb";
static qb_loglevel_t g_level = QB_LOG_INFO;
static int g_fd = -1;

static const char *lvl_name(qb_loglevel_t l) {
    switch (l) {
    case QB_LOG_DEBUG: return "DEBUG";
    case QB_LOG_INFO: return "INFO";
    case QB_LOG_WARN: return "WARN";
    default: return "ERROR";
    }
}

/* copies src to dst (cap bytes), escaping control characters; returns new write position */
static size_t esc(char *dst, size_t pos, size_t cap, const char *src) {
    for (; *src; src++) {
        unsigned char c = (unsigned char)*src;
        if (c < 0x20 || c == 0x7f) {
            if (pos + 4 >= cap) break;
            pos += (size_t)snprintf(dst + pos, cap - pos, "\\x%02x", c);
        } else {
            if (pos + 1 >= cap) break;
            dst[pos++] = (char)c;
        }
    }
    return pos;
}

size_t qb_log_format(char *buf, size_t cap, uint64_t t_ms, qb_loglevel_t lvl, const char *comp, const char *event,
                     const char *kv) {
    if (cap == 0) return 0;
    char tmp[1024];
    int n = snprintf(tmp, sizeof tmp, "%06llu.%03llu %-5s ", (unsigned long long)(t_ms / 1000),
                     (unsigned long long)(t_ms % 1000), lvl_name(lvl));
    size_t pos = (size_t)n;
    char c8[9];
    size_t cp = esc(c8, 0, sizeof c8, comp ? comp : "");
    c8[cp] = 0;
    pos += (size_t)snprintf(tmp + pos, sizeof tmp - pos, "%-8s ", c8);
    pos = esc(tmp, pos, sizeof tmp, event ? event : "");
    if (kv && *kv) {
        if (pos + 1 < sizeof tmp) tmp[pos++] = ' ';
        pos = esc(tmp, pos, sizeof tmp, kv);
    }
    if (pos >= sizeof tmp) pos = sizeof tmp - 1;
    tmp[pos] = 0;
    size_t out = pos < cap - 1 ? pos : cap - 1;
    memcpy(buf, tmp, out);
    buf[out] = 0;
    return out;
}

void qb_log_set_level(qb_loglevel_t lvl) { g_level = lvl; }

void qb_log_init(const char *comp) {
    snprintf(g_comp, sizeof g_comp, "%s", comp ? comp : "qb");
    const char *lv = getenv("QB_LOG_LEVEL");
    if (lv) {
        if (!strcasecmp(lv, "debug")) g_level = QB_LOG_DEBUG;
        else if (!strcasecmp(lv, "info")) g_level = QB_LOG_INFO;
        else if (!strcasecmp(lv, "warn")) g_level = QB_LOG_WARN;
        else if (!strcasecmp(lv, "error")) g_level = QB_LOG_ERROR;
    }
    const char *f = getenv("QB_LOG_FILE");
    if (f && *f && g_fd < 0) g_fd = open(f, O_WRONLY | O_CREAT | O_APPEND, 0600);
}

void qb_log(qb_loglevel_t lvl, const char *event, const char *fmt, ...) {
    if (lvl < g_level) return;
    char kv[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(kv, sizeof kv, fmt, ap);
    va_end(ap);
    char line[1100];
    size_t n = qb_log_format(line, sizeof line - 1, qb_now_ms(), lvl, g_comp, event, kv);
    line[n++] = '\n';
    /* one write per line so lines from different processes do not interleave */
    if (write(2, line, n) < 0) {
    }
    if (g_fd >= 0 && write(g_fd, line, n) < 0) {
    }
}
