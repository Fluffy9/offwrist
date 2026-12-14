#ifndef LINEBUF_H
#define LINEBUF_H
#include <stddef.h>

/* Splits a byte stream into lines. Reads from a socket arrive in arbitrary pieces, and a
   peer can send endless data without a newline: lines longer than LB_MAX are dropped. */
#define LB_MAX 400

typedef struct {
    char buf[LB_MAX + 1];
    size_t n;
    int discarding; /* inside an overlong line, skipping to the next newline */
    unsigned long too_long;
} lb_t;

typedef void (*lb_line_fn)(const char *line, size_t len, void *ctx);

void lb_init(lb_t *b);
/* Calls fn for each complete line (without \r\n). Returns the number of lines delivered. */
size_t lb_feed(lb_t *b, const char *data, size_t len, lb_line_fn fn, void *ctx);

#endif
