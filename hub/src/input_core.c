#include "input_core.h"
#include "wear_detector.h"
#include <stdlib.h>
#include <string.h>

int ic_init(ic_t *c, const uint8_t *key, size_t keylen) {
    memset(c, 0, sizeof *c);
    if (!key || keylen == 0 || keylen > sizeof c->key) return -1;
    memcpy(c->key, key, keylen);
    c->keylen = keylen;
    qb1_guard_init(&c->guard);
    return 0;
}

int ic_line(ic_t *c, const char *line, size_t len, ic_out_t *out) {
    qb1_frame_t f;
    int rc = qb1_parse(line, len, c->key, c->keylen, &f);
    if (rc == QB1_BAD_SIGNATURE) {
        c->bad_signature++;
        return 0;
    }
    if (rc != QB1_OK) {
        c->bad_format++;
        return 0;
    }
    if (!qb1_guard_accept(&c->guard, &f)) {
        c->replayed++;
        return 0;
    }
    if (!strcmp(f.kind, "RT")) {
        int hr, t;
        if (qb1_reading(&f, &hr, &t) != 0 || hr < 0) {
            c->bad_format++;
            return 0;
        }
        out->kind = IC_READING;
        out->hr = hr;
        out->temp_c10 = t;
        out->steps = (uint32_t)strtoul(f.b, NULL, 10);
        c->ok++;
        return 1;
    }
    if (!strcmp(f.kind, "LK")) {
        out->kind = f.a[0] == '1' ? IC_LINK_UP : IC_LINK_DOWN;
        out->hr = 0;
        out->temp_c10 = WD_TEMP_NONE;
        out->steps = 0;
        c->ok++;
        return 1;
    }
    c->ignored++;
    return 0;
}

int ic_is_private_ipv4(uint32_t ip) {
    uint32_t a = ip >> 24, b = (ip >> 16) & 0xff;
    if (a == 127 || a == 10) return 1;
    if (a == 172 && b >= 16 && b <= 31) return 1;
    if (a == 192 && b == 168) return 1;
    if (a == 169 && b == 254) return 1;
    return 0;
}
