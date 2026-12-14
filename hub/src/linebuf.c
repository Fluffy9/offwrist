#include "linebuf.h"

void lb_init(lb_t *b) {
    b->n = 0;
    b->discarding = 0;
    b->too_long = 0;
}

size_t lb_feed(lb_t *b, const char *data, size_t len, lb_line_fn fn, void *ctx) {
    size_t lines = 0;
    for (size_t i = 0; i < len; i++) {
        char c = data[i];
        if (b->discarding) {
            if (c == '\n') b->discarding = 0;
            continue;
        }
        if (c == '\n') {
            size_t n = b->n;
            if (n && b->buf[n - 1] == '\r') n--;
            b->buf[n] = 0;
            fn(b->buf, n, ctx);
            lines++;
            b->n = 0;
        } else if (b->n >= LB_MAX) {
            b->too_long++;
            b->discarding = 1;
            b->n = 0;
        } else {
            b->buf[b->n++] = c;
        }
    }
    return lines;
}
