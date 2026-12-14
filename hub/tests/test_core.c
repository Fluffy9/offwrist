#include "band_packet.h"
#include "qb1.h"
#include "sha256.h"
#include "wear_detector.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(cond, name)                                  \
    do {                                                   \
        checks++;                                          \
        if (!(cond)) { fails++; printf("FAIL %s\n", name); } \
    } while (0)

static void hexstr(const uint8_t *d, size_t n, char *out) {
    for (size_t i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", d[i]);
}

static void test_hash(void) {
    uint8_t d[32];
    char h[65];
    sha256((const uint8_t *)"abc", 3, d);
    hexstr(d, 32, h);
    CHECK(!strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "sha256 abc");
    sha256((const uint8_t *)"", 0, d);
    hexstr(d, 32, h);
    CHECK(!strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"), "sha256 empty");
    /* RFC 4231 test case 1 and 2 */
    uint8_t key1[20];
    memset(key1, 0x0b, sizeof key1);
    hmac_sha256(key1, 20, (const uint8_t *)"Hi There", 8, d);
    hexstr(d, 32, h);
    CHECK(!strcmp(h, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"), "hmac rfc4231 #1");
    hmac_sha256((const uint8_t *)"Jefe", 4, (const uint8_t *)"what do ya want for nothing?", 28, d);
    hexstr(d, 32, h);
    CHECK(!strcmp(h, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"), "hmac rfc4231 #2");
}

static void test_packet(void) {
    uint8_t b[64];
    int n = bp_hex_decode("09561c0000a5520000a9010000350e0000330000004b6a0100", b, sizeof b);
    bp_realtime_t rt;
    CHECK(n == 25 && bp_parse_realtime(b, 25, &rt) == 0, "packet parses");
    CHECK(rt.steps == 7254 && rt.heart_rate == 75 && rt.temp_c10 == 362, "packet fields");
    CHECK(bp_parse_realtime(b, 24, &rt) != 0, "short packet refused");
    b[0] = 0x0a;
    CHECK(bp_parse_realtime(b, 25, &rt) != 0, "wrong id refused");
    CHECK(bp_hex_decode("zz", b, sizeof b) < 0 && bp_hex_decode("abc", b, sizeof b) < 0, "bad hex refused");
}

static void test_qb1(void) {
    const char *key = "demo-key";
    const char *ok = "QB1,deadbeef,1,1700000000000,RT,72,100,36.2,bb8db6dda6c3c5128835bb47ad32208c33f5949b5add2a94a08162212ec81071\n";
    const char *nosig = "QB1,deadbeef,2,1700000000000,RT,0,100,-,a4ef073fd571d6122ccdc113a3c62b9d4099c48a39a2926c3ecda4fa75431457";
    qb1_frame_t f;
    int hr, t;
    CHECK(qb1_parse(ok, strlen(ok), (const uint8_t *)key, strlen(key), &f) == QB1_OK, "frame from the Python tool verifies");
    CHECK(qb1_reading(&f, &hr, &t) == 0 && hr == 72 && t == 362, "reading fields");
    CHECK(qb1_parse(ok, strlen(ok), (const uint8_t *)"wrong", 5, &f) == QB1_BAD_SIGNATURE, "wrong key refused");
    char bad[400];
    strcpy(bad, ok);
    bad[24] = '9'; /* change the heart rate */
    CHECK(qb1_parse(bad, strlen(bad), (const uint8_t *)key, strlen(key), &f) == QB1_BAD_SIGNATURE, "tampered frame refused");
    CHECK(qb1_parse("QB1,only,three", 14, (const uint8_t *)key, 8, &f) == QB1_BAD_FORMAT, "short frame refused");
    CHECK(qb1_parse(nosig, strlen(nosig), (const uint8_t *)key, 8, &f) == QB1_OK, "second frame verifies");
    CHECK(qb1_reading(&f, &hr, &t) == 0 && hr == 0 && t == WD_TEMP_NONE, "absent temperature");

    qb1_frame_t a, b;
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
    strcpy(a.session, "s1"); a.seq = 5;
    strcpy(b.session, "s1"); b.seq = 5;
    qb1_guard_t g;
    qb1_guard_init(&g);
    CHECK(qb1_guard_accept(&g, &a) == 1, "first frame accepted");
    CHECK(qb1_guard_accept(&g, &b) == 0, "replayed seq dropped");
    b.seq = 6;
    CHECK(qb1_guard_accept(&g, &b) == 1, "next seq accepted");
    b.seq = 4;
    CHECK(qb1_guard_accept(&g, &b) == 0, "older seq dropped");
}

/* ---- wear detector on synthetic data ---- */

typedef struct { wd_t wd; uint64_t t; uint32_t ev_all; uint64_t off_at, on_at; int offs, ons; } sim_t;

static void feed(sim_t *s, int hr, int temp) {
    s->t += 1000;
    uint32_t ev = wd_sample(&s->wd, s->t, hr, temp);
    s->ev_all |= ev;
    if (ev & WD_EV_OFF_WRIST) { s->off_at = s->t; s->offs++; }
    if (ev & WD_EV_ON_WRIST) { s->on_at = s->t; s->ons++; }
}

static void init_sim(sim_t *s) { memset(s, 0, sizeof *s); wd_init(&s->wd, NULL); }

static void warm_up(sim_t *s) {
    for (int i = 0; i < 30; i++) feed(s, 70 + (i % 5), 362);
}

static void test_detector(void) {
    sim_t s;

    init_sim(&s);
    warm_up(&s);
    CHECK(s.wd.state == WD_ON_WRIST && s.ons == 1, "worn band recognised");

    /* band removed: heart rate frozen, temperature falls */
    uint64_t removed = s.t;
    for (int i = 0; i < 20; i++) feed(&s, 74, i == 0 ? 324 : 320);
    CHECK(s.offs == 1 && s.wd.reason == WD_REASON_TEMPERATURE, "removal detected by temperature");
    CHECK(s.off_at - removed <= 3000, "removal detected within 3 s of the first cold sample");
    CHECK(s.wd.state == WD_OFF_WRIST, "stays off");

    /* temperature flicker back to 36 while off, heart rate still frozen: must not clear */
    for (int i = 0; i < 20; i++) feed(&s, 74, i % 4 == 0 ? 360 : 315);
    CHECK(s.wd.state == WD_OFF_WRIST && s.ons == 1, "flicker does not clear the alarm");

    /* warm again but heart rate still frozen: still off */
    for (int i = 0; i < 15; i++) feed(&s, 74, 361);
    CHECK(s.wd.state == WD_OFF_WRIST, "warm but frozen heart rate stays off");

    /* heart rate moves again: back on */
    feed(&s, 78, 362);
    CHECK(s.wd.state == WD_ON_WRIST && s.ons == 2, "back on when the heart rate moves");

    /* heart rate 0 while warm = not measuring, never an alarm */
    init_sim(&s);
    for (int i = 0; i < 600; i++) feed(&s, 0, 361);
    CHECK(s.offs == 0 && s.wd.state == WD_UNKNOWN, "hr 0 while warm is not an off-wrist alarm");
    for (int i = 0; i < 10; i++) feed(&s, 66 + (i & 1), 361);
    CHECK(s.wd.state == WD_ON_WRIST, "measurement starts, band is worn");

    /* the same value for 18 s while worn (seen in the real log) must not alarm */
    init_sim(&s);
    warm_up(&s);
    for (int i = 0; i < 18; i++) feed(&s, 69, 358);
    CHECK(s.offs == 0, "18 s of one value while warm is normal");

    /* backup rule: very long identical value, temperature still warm */
    for (int i = 0; i < 20; i++) feed(&s, 69, 358);
    CHECK(s.offs == 1 && s.wd.reason == WD_REASON_FLATLINE, "flatline backup fires after 30 s");

    /* no temperature field at all: flatline still works */
    init_sim(&s);
    for (int i = 0; i < 10; i++) feed(&s, 70 + (i & 1), WD_TEMP_NONE);
    CHECK(s.wd.state == WD_ON_WRIST, "worn without temperature");
    for (int i = 0; i < 35; i++) feed(&s, 71, WD_TEMP_NONE);
    CHECK(s.offs == 1, "flatline without temperature");

    /* a single cold sample (glitch) does nothing */
    init_sim(&s);
    warm_up(&s);
    feed(&s, 72, 310);
    feed(&s, 73, 362);
    CHECK(s.offs == 0, "one cold sample is ignored");

    /* off wrist, then a long stall, then the same frozen heart rate with warm readings: a gap must
       not count as the heart rate moving, so the alarm stays */
    init_sim(&s);
    warm_up(&s);
    for (int i = 0; i < 10; i++) feed(&s, 74, 320);
    CHECK(s.wd.state == WD_OFF_WRIST, "off before the stall");
    s.t += 120000;
    for (int i = 0; i < 12; i++) feed(&s, 74, 361);
    CHECK(s.wd.state == WD_OFF_WRIST, "a stall does not clear an off-wrist alarm");
    feed(&s, 79, 362);
    CHECK(s.wd.state == WD_ON_WRIST, "a real heart rate change after the stall does");

    /* link loss and the gap rule */
    init_sim(&s);
    warm_up(&s);
    CHECK(wd_tick(&s.wd, s.t + 3000) == 0, "short silence is fine");
    CHECK(wd_tick(&s.wd, s.t + 5000) == WD_EV_LINK_LOST, "silence is reported as link lost");
    CHECK(wd_tick(&s.wd, s.t + 6000) == 0, "link lost reported once");
    s.t += 120000; /* a two minute stall, heart rate unchanged across it */
    uint32_t ev = wd_sample(&s.wd, s.t, s.wd.last_hr, 362); /* the identical value as before the gap */
    CHECK((ev & WD_EV_LINK_RESTORED) && !(ev & WD_EV_OFF_WRIST), "a stall is not a flatline");
    CHECK(s.wd.state == WD_ON_WRIST, "state survives the stall");
}

/* ---- the real captured session (a 4-minute excerpt around a removal) ---- */

static void test_real_excerpt(void) {
    FILE *f = fopen("testdata/removal_excerpt.replay", "r");
    if (!f) f = fopen("../testdata/removal_excerpt.replay", "r");
    CHECK(f != NULL, "excerpt file found");
    if (!f) return;
    wd_t wd;
    wd_init(&wd, NULL);
    char line[256], hex[128];
    unsigned long long ms;
    int offs = 0, ons = 0, other_off_reason = 0;
    unsigned long long off_at = 0, on2_at = 0;
    while (fgets(line, sizeof line, f)) {
        uint8_t b[64];
        bp_realtime_t rt;
        if (sscanf(line, "%llu %127s", &ms, hex) != 2) continue;
        int n = bp_hex_decode(hex, b, sizeof b);
        if (n < 0 || bp_parse_realtime(b, (size_t)n, &rt) != 0) continue;
        uint32_t ev = wd_sample(&wd, ms, rt.heart_rate, rt.temp_c10);
        if (ev & WD_EV_OFF_WRIST) { offs++; off_at = ms; if (wd.reason != WD_REASON_TEMPERATURE) other_off_reason = 1; }
        if (ev & WD_EV_ON_WRIST) { ons++; if (ons == 2) on2_at = ms; }
    }
    fclose(f);
    CHECK(offs == 1 && !other_off_reason, "real log: exactly one removal, found by temperature");
    CHECK(ons == 2, "real log: worn, then worn again after the band went back on");
    /* in this excerpt the last heart rate change before removal was at 26.6 s and the band went cold at 28.6 s */
    CHECK(off_at >= 29000 && off_at <= 32000, "real log: alarm 29-32 s into the excerpt");
    CHECK(on2_at >= 120000 && on2_at <= 130000, "real log: cleared when the heart rate moved again");
}

int main(void) {
    test_hash();
    test_packet();
    test_qb1();
    test_detector();
    test_real_excerpt();
    printf("%s: %d checks, %d failed\n", fails ? "FAILED" : "ALL PASSED", checks, fails);
    return fails ? 1 : 0;
}
