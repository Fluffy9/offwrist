#include "input_core.h"
#include "linebuf.h"
#include "mini.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>

static void signed_line(char *out, size_t cap, const char *key, const char *session, unsigned seq, const char *kind,
                        const char *a, const char *b, const char *c) {
    char body[200];
    snprintf(body, sizeof body, "QB1,%s,%u,1700000000000,%s,%s,%s,%s", session, seq, kind, a, b, c);
    uint8_t mac[32];
    hmac_sha256((const uint8_t *)key, strlen(key), (const uint8_t *)body, strlen(body), mac);
    char hex[65];
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", mac[i]);
    snprintf(out, cap, "%s,%s\n", body, hex);
}

static int nlines;
static char lines[8][LB_MAX + 2];
static void collect(const char *l, size_t n, void *ctx) {
    (void)ctx;
    if (nlines < 8) {
        memcpy(lines[nlines], l, n);
        lines[nlines][n] = 0;
    }
    nlines++;
}

int main(void) {
    const char *key = "k3y";
    ic_t c;
    ic_out_t o;
    char l[300];
    CHECK(ic_init(&c, (const uint8_t *)key, strlen(key)) == 0, "init");
    CHECK(ic_init(&c, (const uint8_t *)"", 0) == -1, "empty key refused");
    ic_init(&c, (const uint8_t *)key, strlen(key));

    signed_line(l, sizeof l, key, "aa11", 1, "RT", "72", "100", "36.2");
    CHECK(ic_line(&c, l, strlen(l), &o) == 1 && o.kind == IC_READING && o.hr == 72 && o.temp_c10 == 362 &&
              o.steps == 100,
          "valid reading");
    signed_line(l, sizeof l, key, "aa11", 2, "RT", "0", "100", "-");
    CHECK(ic_line(&c, l, strlen(l), &o) == 1 && o.hr == 0 && o.temp_c10 == -10000, "missing temperature");
    signed_line(l, sizeof l, key, "aa11", 3, "LK", "1", "0", "-");
    CHECK(ic_line(&c, l, strlen(l), &o) == 1 && o.kind == IC_LINK_UP, "link up");
    signed_line(l, sizeof l, key, "aa11", 4, "LK", "0", "0", "-");
    CHECK(ic_line(&c, l, strlen(l), &o) == 1 && o.kind == IC_LINK_DOWN, "link down");

    signed_line(l, sizeof l, key, "aa11", 3, "RT", "72", "100", "36.2");
    CHECK(ic_line(&c, l, strlen(l), &o) == 0 && c.replayed == 1, "old sequence number refused");
    signed_line(l, sizeof l, "other", "aa11", 9, "RT", "72", "100", "36.2");
    CHECK(ic_line(&c, l, strlen(l), &o) == 0 && c.bad_signature == 1, "wrong key refused");
    CHECK(ic_line(&c, "hello", 5, &o) == 0 && c.bad_format == 1, "garbage refused");
    CHECK(ic_line(&c, "", 0, &o) == 0, "empty line refused");
    signed_line(l, sizeof l, key, "aa11", 10, "ZZ", "1", "2", "3");
    CHECK(ic_line(&c, l, strlen(l), &o) == 0 && c.ignored == 1, "unknown kind ignored, counted");
    signed_line(l, sizeof l, key, "aa11", 11, "RT", "250", "100", "36.2");
    CHECK(ic_line(&c, l, strlen(l), &o) == 1 && o.hr == 250, "implausible hr is passed on for the detector, not hidden");
    CHECK(c.ok == 5, "ok counter");

    /* address policy */
    CHECK(ic_is_private_ipv4(0x7F000001u) && ic_is_private_ipv4(0x0A010203u) && ic_is_private_ipv4(0xC0A80164u) &&
              ic_is_private_ipv4(0xAC100001u) && ic_is_private_ipv4(0xA9FE0101u),
          "private ranges accepted");
    CHECK(!ic_is_private_ipv4(0x08080808u) && !ic_is_private_ipv4(0xAC200001u) && !ic_is_private_ipv4(0xC0A7FFFFu) &&
              !ic_is_private_ipv4(0x0B000001u),
          "public addresses refused");

    /* line splitting */
    lb_t b;
    lb_init(&b);
    nlines = 0;
    CHECK(lb_feed(&b, "abc", 3, collect, 0) == 0, "partial line waits");
    CHECK(lb_feed(&b, "def\r\nxy", 7, collect, 0) == 1 && !strcmp(lines[0], "abcdef"), "line completes, CRLF stripped");
    CHECK(lb_feed(&b, "z\n\n1\n", 5, collect, 0) == 3 && !strcmp(lines[1], "xyz") && !strcmp(lines[2], "") &&
              !strcmp(lines[3], "1"),
          "several lines in one read, blank line kept");
    char big[2000];
    memset(big, 'A', sizeof big);
    nlines = 0;
    lb_feed(&b, big, sizeof big, collect, 0);
    CHECK(nlines == 0 && b.too_long >= 1, "overlong line never delivered");
    lb_feed(&b, "tail\nok\n", 8, collect, 0);
    CHECK(nlines == 1 && !strcmp(lines[0], "ok") && b.too_long == 1, "resyncs at the next newline");
    nlines = 0;
    lb_feed(&b, "a\0b\n", 4, collect, 0);
    CHECK(nlines == 1, "embedded NUL does not crash");
    DONE("input_core");
}
