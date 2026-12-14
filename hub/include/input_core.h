#ifndef INPUT_CORE_H
#define INPUT_CORE_H
#include "qb1.h"
#include <stddef.h>
#include <stdint.h>

/* Turns one text line from the phone into a checked event, or refuses it and counts why. */
typedef enum { IC_READING = 1, IC_LINK_UP, IC_LINK_DOWN } ic_kind_t;

typedef struct {
    ic_kind_t kind;
    int hr;
    int temp_c10;
    uint32_t steps;
} ic_out_t;

typedef struct {
    uint8_t key[128];
    size_t keylen;
    qb1_guard_t guard;
    unsigned long ok, bad_format, bad_signature, replayed, ignored;
} ic_t;

/* Returns 0, or -1 if the key is empty or too long. */
int ic_init(ic_t *c, const uint8_t *key, size_t keylen);
/* Returns 1 if the line is accepted and *out is filled, 0 if it was refused. */
int ic_line(ic_t *c, const char *line, size_t len, ic_out_t *out);

/* 1 if the IPv4 address (host byte order) is loopback, link-local or RFC 1918 private. */
int ic_is_private_ipv4(uint32_t ip_host_order);

#endif
