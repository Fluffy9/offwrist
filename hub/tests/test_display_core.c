#include "display_core.h"
#include "mini.h"
#include "wear_detector.h"
#include <stdlib.h>
#include <string.h>

#define GUARD 0xDEADBEEFu

static hc_state_t st(const char *level, const char *reason, int sounding) {
    hc_state_t s;
    memset(&s, 0, sizeof s);
    s.alarm_up = s.analyzer_up = 1;
    s.level = level;
    s.reason = reason;
    s.sounding = sounding;
    s.armed = 1;
    s.band = !strcmp(level, "ALARM") ? "OFF-WRIST" : "on-wrist";
    s.band_reason = "-";
    s.hr = 82;
    s.steps = 108;
    s.temp_c10 = 361;
    return s;
}

static uint32_t px_at(const uint32_t *b, int stride, int x, int y) { return b[(size_t)y * (size_t)stride + (size_t)x]; }

/* number of pixels in a rectangle that differ from `bg` */
static int count_not(const uint32_t *b, int stride, int x0, int y0, int x1, int y1, uint32_t bg) {
    int n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (px_at(b, stride, x, y) != bg) n++;
    return n;
}

int main(void) {
    /* words */
    CHECK(!strcmp(dc_reason_text("ALARM", "off-wrist-temperature"), "BAND TAKEN OFF (SKIN TEMPERATURE DROPPED)"),
          "reason text: temperature");
    CHECK(!strcmp(dc_reason_text("ALARM", "off-wrist-flatline"), "BAND TAKEN OFF (HEART RATE FLAT)"), "reason: flatline");
    CHECK(!strcmp(dc_reason_text("ALARM", "analyzer-lost"), "ANALYZER STOPPED ANSWERING"), "reason: analyzer");
    CHECK(!strcmp(dc_reason_text("ALARM", "no-data"), "NO DATA FROM THE PHONE"), "reason: no data");
    CHECK(!strcmp(dc_reason_text("WARN", "signal-lost"), "PHONE SIGNAL LOST"), "reason: signal lost");
    CHECK(!strcmp(dc_reason_text("OK", "none"), "BAND ON WRIST"), "OK text");
    CHECK(!strcmp(dc_reason_text("WAITING", "none"), "WAITING FOR THE BAND"), "waiting text");
    CHECK(!strcmp(dc_reason_text("ALARM", NULL), "ALARM"), "null reason does not crash");
    char ago[32];
    dc_format_ago(ago, sizeof ago, 0);
    CHECK(!strcmp(ago, "0 S AGO"), "ago 0");
    dc_format_ago(ago, sizeof ago, 59999);
    CHECK(!strcmp(ago, "59 S AGO"), "ago 59.999 s floors");
    dc_format_ago(ago, sizeof ago, 60000);
    CHECK(!strcmp(ago, "1 MIN AGO"), "ago 1 min");
    dc_format_ago(ago, sizeof ago, 3599999);
    CHECK(!strcmp(ago, "59 MIN AGO"), "ago 59 min");
    dc_format_ago(ago, sizeof ago, 3600000);
    CHECK(!strcmp(ago, "1 H AGO"), "ago 1 h");

    /* colours of the banner per level */
    struct { const char *lv, *rs; uint32_t argb; } lv[] = {
        {"ALARM", "off-wrist-temperature", 0xFFC80000u}, {"OK", "none", 0xFF1A7F37u},
        {"WARN", "signal-lost", 0xFFE69600u},            {"WAITING", "none", 0xFF555555u},
    };
    int W = 800, H = 480;
    uint32_t *buf = malloc((size_t)W * H * 4);
    for (int i = 0; i < 4; i++) {
        hc_state_t s = st(lv[i].lv, lv[i].rs, 0);
        dc_render(buf, W, H, W, &s, NULL, 1000, 0);
        CHECK(px_at(buf, W, 3, 3) == lv[i].argb, lv[i].lv);
    }
    hc_state_t sa = st("ALARM", "off-wrist-temperature", 0);
    dc_render(buf, W, H, W, &sa, NULL, 1000, 1);
    CHECK(px_at(buf, W, 3, 3) == 0xFF0000C8u, "red/blue swap flips the byte order");

    /* nothing answered: fail loud, not blank */
    hc_state_t down;
    memset(&down, 0, sizeof down);
    down.temp_c10 = WD_TEMP_NONE;
    dc_render(buf, W, H, W, &down, NULL, 1000, 0);
    CHECK(px_at(buf, W, 3, 3) == 0xFF960000u, "no alarm process -> dark red banner");
    CHECK(count_not(buf, W, 0, 0, W, H * 42 / 100, 0xFF960000u) > 500, "no alarm process has text on it");

    /* title text is big: many text pixels in the banner */
    dc_render(buf, W, H, W, &sa, NULL, 1000, 0);
    CHECK(count_not(buf, W, 0, 0, W, H * 42 / 100, 0xFFC80000u) > 2000, "ALARM title and reason are drawn large");

    /* blink while sounding */
    hc_state_t snd = st("ALARM", "off-wrist-temperature", 1);
    uint32_t *b2 = malloc((size_t)W * H * 4);
    dc_render(buf, W, H, W, &snd, NULL, 0, 0);
    dc_render(b2, W, H, W, &snd, NULL, 400, 0);
    CHECK(px_at(buf, W, 3, 3) != px_at(b2, W, 3, 3), "banner blinks while sounding");
    dc_render(buf, W, H, W, &snd, NULL, 0, 0);
    dc_render(b2, W, H, W, &snd, NULL, 800, 0);
    CHECK(px_at(buf, W, 3, 3) == px_at(b2, W, 3, 3), "blink repeats");
    dc_render(buf, W, H, W, &sa, NULL, 0, 0);
    dc_render(b2, W, H, W, &sa, NULL, 400, 0);
    CHECK(memcmp(buf, b2, (size_t)W * H * 4) == 0, "no blink when silenced");

    /* tiles show the values */
    int ty0 = H * 42 / 100 + 10, ty1 = H * 70 / 100;
    hc_state_t a1 = st("OK", "none", 0), a2 = a1;
    a2.hr = 135;
    dc_render(buf, W, H, W, &a1, NULL, 1000, 0);
    dc_render(b2, W, H, W, &a2, NULL, 1000, 0);
    CHECK(memcmp(buf, b2, (size_t)W * H * 4) != 0, "heart rate value changes the picture");
    hc_state_t a3 = a1;
    a3.analyzer_up = 0;
    dc_render(b2, W, H, W, &a3, NULL, 1000, 0);
    CHECK(memcmp(buf, b2, (size_t)W * H * 4) != 0, "analyzer down changes the tiles");
    CHECK(count_not(buf, W, 0, ty0, W, ty1, 0xFF000000u) > 1000, "tiles are drawn");

    /* events */
    hc_log_t lg;
    hc_log_init(&lg);
    hc_state_t e = st("OK", "none", 0);
    hc_log_note(&lg, 1000, &e);
    e = st("ALARM", "off-wrist-temperature", 0);
    hc_log_note(&lg, 5000, &e);
    int ey = H * 74 / 100;
    dc_render(buf, W, H, W, &a1, NULL, 9000, 0);
    CHECK(count_not(buf, W, 0, ey, W, H, 0xFF000000u) == 0, "no history -> nothing drawn at the bottom");
    dc_render(buf, W, H, W, &a1, &lg, 9000, 0);
    CHECK(count_not(buf, W, 0, ey, W, H, 0xFF000000u) > 200, "history is drawn at the bottom");

    /* drawing stays inside the buffer, whatever the size; the padding between rows is untouched */
    int sizes[][3] = {{800, 480, 800}, {800, 480, 832}, {480, 320, 480}, {320, 240, 400}, {1920, 1080, 1920},
                      {641, 357, 700}, {128, 96, 128},  {40, 30, 64},    {16, 16, 16},   {10, 10, 10}, {1, 1, 4}};
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        int w = sizes[i][0], h = sizes[i][1], stride = sizes[i][2];
        size_t total = (size_t)stride * (size_t)(h + 4);
        uint32_t *g = malloc(total * 4);
        for (size_t k = 0; k < total; k++) g[k] = GUARD;
        dc_render(g, w, h, stride, &sa, &lg, 9000, 0);
        int bad = 0;
        for (int y = 0; y < h; y++)
            for (int x = w; x < stride; x++)
                if (px_at(g, stride, x, y) != GUARD) bad++;
        for (int y = h; y < h + 4; y++)
            for (int x = 0; x < stride; x++)
                if (px_at(g, stride, x, y) != GUARD) bad++;
        char name[64];
        snprintf(name, sizeof name, "stays in bounds at %dx%d stride %d", w, h, stride);
        CHECK(bad == 0, name);
        free(g);
    }

    /* every pixel of a normal size gets painted */
    for (int i = 0; i < W * H; i++) buf[i] = GUARD;
    dc_render(buf, W, H, W, &sa, &lg, 9000, 0);
    CHECK(count_not(buf, W, 0, 0, W, H, GUARD) == W * H, "every pixel is written");

    /* same input, same picture */
    dc_render(b2, W, H, W, &sa, &lg, 9000, 0);
    CHECK(memcmp(buf, b2, (size_t)W * H * 4) == 0, "deterministic");

    /* odd strings do not crash */
    hc_state_t odd = st("ALARM", "some-new-reason-that-is-extremely-long-and-goes-on-and-on-and-on", 0);
    odd.band = "weird\x01\xff!";
    dc_render(buf, W, H, W, &odd, &lg, 9000, 0);
    odd.level = NULL;
    odd.reason = NULL;
    odd.band = NULL;
    odd.band_reason = NULL;
    dc_render(buf, W, H, W, &odd, NULL, 9000, 0);
    CHECK(1, "odd strings survive");
    free(buf);
    free(b2);
    DONE("test_display_core");
}
