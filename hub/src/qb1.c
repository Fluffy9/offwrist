#include "qb1.h"
#include "band_packet.h"
#include "sha256.h"
#include "wear_detector.h"
#include <stdlib.h>
#include <string.h>

static int copy_field(char *dst, size_t cap, const char *s, size_t n) {
    if (n == 0 || n >= cap) return -1;
    memcpy(dst, s, n);
    dst[n] = 0;
    return 0;
}

static int parse_u64(const char *s, size_t n, uint64_t *out) {
    if (n == 0 || n > 20) return -1;
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + (uint64_t)(s[i] - '0');
    }
    *out = v;
    return 0;
}

int qb1_parse(const char *line, size_t len, const uint8_t *key, size_t keylen, qb1_frame_t *out) {
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    if (len < 10 || len > 300) return QB1_BAD_FORMAT;

    const char *f[9];
    size_t fl[9];
    int nf = 0;
    size_t start = 0;
    for (size_t i = 0; i <= len; i++) {
        if (i == len || line[i] == ',') {
            if (nf >= 9) return QB1_BAD_FORMAT;
            f[nf] = line + start;
            fl[nf] = i - start;
            nf++;
            start = i + 1;
        }
    }
    if (nf != 9 || fl[0] != 3 || memcmp(f[0], "QB1", 3) != 0 || fl[8] != 64) return QB1_BAD_FORMAT;

    /* signature: everything before the last comma */
    size_t payload_len = (size_t)(f[8] - line) - 1;
    uint8_t want[SHA256_LEN], got[SHA256_LEN];
    uint8_t decoded[SHA256_LEN];
    char hexbuf[65];
    memcpy(hexbuf, f[8], 64);
    hexbuf[64] = 0;
    if (bp_hex_decode(hexbuf, decoded, sizeof decoded) != SHA256_LEN) return QB1_BAD_FORMAT;
    memcpy(got, decoded, SHA256_LEN);
    hmac_sha256(key, keylen, (const uint8_t *)line, payload_len, want);
    if (!ct_equal(want, got, SHA256_LEN)) return QB1_BAD_SIGNATURE;

    qb1_frame_t t;
    memset(&t, 0, sizeof t);
    if (copy_field(t.session, sizeof t.session, f[1], fl[1]) < 0) return QB1_BAD_FORMAT;
    if (parse_u64(f[2], fl[2], &t.seq) < 0 || parse_u64(f[3], fl[3], &t.epoch_ms) < 0) return QB1_BAD_FORMAT;
    if (copy_field(t.kind, sizeof t.kind, f[4], fl[4]) < 0) return QB1_BAD_FORMAT;
    if (copy_field(t.a, sizeof t.a, f[5], fl[5]) < 0 || copy_field(t.b, sizeof t.b, f[6], fl[6]) < 0 ||
        copy_field(t.c, sizeof t.c, f[7], fl[7]) < 0) return QB1_BAD_FORMAT;
    *out = t;
    return QB1_OK;
}

int qb1_reading(const qb1_frame_t *f, int *hr, int *temp_c10) {
    if (strcmp(f->kind, "RT") != 0) return -1;
    char *end;
    long h = strtol(f->a, &end, 10);
    *hr = (*end == 0 && end != f->a && h >= -1 && h <= 300) ? (int)h : -1;

    *temp_c10 = WD_TEMP_NONE;
    if (strcmp(f->c, "-") != 0) {
        double d = strtod(f->c, &end);
        if (*end == 0 && end != f->c && d > -50.0 && d < 100.0) *temp_c10 = (int)(d * 10.0 + (d < 0 ? -0.5 : 0.5));
    }
    return 0;
}

void qb1_guard_init(qb1_guard_t *g) {
    memset(g, 0, sizeof *g);
}

int qb1_guard_accept(qb1_guard_t *g, const qb1_frame_t *f) {
    if (!g->have_session || strcmp(g->session, f->session) != 0) {
        strcpy(g->session, f->session);
        g->have_session = 1;
        g->last_seq = f->seq;
        return 1;
    }
    if (f->seq <= g->last_seq) return 0;
    g->last_seq = f->seq;
    return 1;
}
