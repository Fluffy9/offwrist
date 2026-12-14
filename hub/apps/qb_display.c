/*
 * qb_display: draws the hub's status on its own screen (QNX Screen), full screen: a big banner coloured by
 * the alarm level, heart rate, skin temperature, band, phone link, and the last events. Read only: it asks
 * the alarm and analyzer processes what they say and shows that. If they stop answering it says so in red.
 *
 *   qb_display                       draw on the screen (needs a QNX build with QB_HAVE_SCREEN)
 *   qb_display --ppm FILE [--size WxH] [--demo ok|alarm|warn|waiting|down]
 *   qb_display --record FILE [--size WxH] [--fps N] [--seconds S]
 *       record the live screen (same drawing as the panel) without touching the panel.
 *       Frames are run-length encoded into one file; a frame identical to the previous
 *       one is not written again. tools/qbrec_to_video.py turns the file into a video.
 *       Each frame carries the monitor's clock (the same one as qb.log) and wall time.
 *                                    write one picture to a file instead (any computer; for checking the look)
 *
 * Environment: QB_DISPLAY_SWAP_RB=1 if red and blue come out swapped on the panel.
 *              QB_DISPLAY_ZORDER=N  window order if something else covers it (default 10).
 */
#include "display_core.h"
#include "qb_log.h"
#include "qb_status.h"
#include "qb_time.h"
#include "qb_util.h"
#include "wear_detector.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef QB_HAVE_SCREEN
#include <screen/screen.h>
#endif

static volatile sig_atomic_t stop;

static void demo_state(const char *name, hc_state_t *s, hc_log_t *lg) {
    memset(s, 0, sizeof *s);
    hc_log_init(lg);
    s->alarm_up = s->analyzer_up = 1;
    s->armed = 1;
    s->level = "OK";
    s->reason = "none";
    s->band = "on-wrist";
    s->band_reason = "-";
    s->hr = 72;
    s->steps = 1200;
    s->temp_c10 = 361;
    hc_log_note(lg, 1000, s);
    if (!strcmp(name, "alarm")) {
        s->level = "ALARM";
        s->reason = "off-wrist-temperature";
        s->sounding = 1;
        s->band = "OFF-WRIST";
        s->hr = 0;
        s->temp_c10 = 301;
        hc_log_note(lg, 31000, s);
    } else if (!strcmp(name, "warn")) {
        s->level = "WARN";
        s->reason = "signal-lost";
        s->link_lost = 1;
        hc_log_note(lg, 31000, s);
    } else if (!strcmp(name, "waiting")) {
        s->level = "WAITING";
        s->band = "unknown";
        s->hr = 0;
        s->temp_c10 = WD_TEMP_NONE;
    } else if (!strcmp(name, "down")) {
        memset(s, 0, sizeof *s);
        s->temp_c10 = WD_TEMP_NONE;
    }
}

static int write_ppm(const char *path, int w, int h, const hc_state_t *s, const hc_log_t *lg) {
    uint32_t *px = malloc((size_t)w * (size_t)h * 4);
    if (!px) return 1;
    dc_render(px, w, h, w, s, lg, 61000, 0);
    FILE *f = fopen(path, "wb");
    if (!f) { free(px); return 1; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        unsigned char rgb[3] = {(unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i]};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    free(px);
    return 0;
}


/* --record: one file of frames. Per frame:
 *   "QBF1"  u32 w  u32 h  u64 t_ms (monotonic, as in qb.log)  u64 epoch_ms  u32 runs
 *   then runs x (u16 count, u8 r, u8 g, u8 b)        all little endian */
static void put32(FILE *f, uint32_t v) { unsigned char b[4] = {v, v >> 8, v >> 16, v >> 24}; fwrite(b, 1, 4, f); }
static void put64(FILE *f, uint64_t v) { put32(f, (uint32_t)v); put32(f, (uint32_t)(v >> 32)); }

static uint64_t epoch_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static int write_frame(FILE *f, const uint32_t *px, int w, int h, uint64_t t, uint64_t wall) {
    long at = ftell(f);
    uint32_t runs = 0;
    fwrite("QBF1", 1, 4, f);
    put32(f, (uint32_t)w);
    put32(f, (uint32_t)h);
    put64(f, t);
    put64(f, wall);
    put32(f, 0); /* run count, patched below */
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n;) {
        uint32_t c = px[i] & 0xffffffu;
        size_t j = i + 1;
        while (j < n && j - i < 65535 && (px[j] & 0xffffffu) == c) j++;
        unsigned char r[5] = {(unsigned char)(j - i), (unsigned char)((j - i) >> 8), (unsigned char)(c >> 16),
                              (unsigned char)(c >> 8), (unsigned char)c};
        fwrite(r, 1, 5, f);
        runs++;
        i = j;
    }
    long end = ftell(f);
    if (at < 0 || end < 0 || fseek(f, at + 28, SEEK_SET) != 0) return -1;
    put32(f, runs);
    if (fseek(f, end, SEEK_SET) != 0) return -1;
    return fflush(f) == 0 && !ferror(f) ? 0 : -1;
}

static int run_record(const char *path, int w, int h, int fps, int seconds) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        return 1;
    }
    size_t n = (size_t)w * (size_t)h;
    uint32_t *px = malloc(n * 4), *prev = malloc(n * 4);
    if (!px || !prev) {
        fclose(f);
        free(px);
        free(prev);
        return 1;
    }
    hc_log_t hist;
    hc_log_init(&hist);
    int have_prev = 0, period = 1000 / fps;
    unsigned long frames = 0, samples = 0;
    uint64_t start = qb_now_ms(), next = start;
    qb_log(QB_LOG_INFO, "record_start", "file=%s size=%dx%d fps=%d", path, w, h, fps);
    while (!stop && (seconds <= 0 || qb_now_ms() - start < (uint64_t)seconds * 1000u)) {
        uint64_t now = qb_now_ms();
        hc_state_t s;
        qs_gather(&s);
        hc_log_note(&hist, now, &s);
        dc_render(px, w, h, w, &s, &hist, now, 0);
        samples++;
        if (!have_prev || memcmp(px, prev, n * 4) != 0) {
            if (write_frame(f, px, w, h, now, epoch_ms()) != 0) {
                qb_log(QB_LOG_ERROR, "record_write_failed", "frames=%lu", frames);
                break;
            }
            memcpy(prev, px, n * 4);
            have_prev = 1;
            frames++;
        }
        next += (uint64_t)period;
        now = qb_now_ms();
        if (next > now) qb_sleep_ms((int)(next - now));
        else next = now;
    }
    long size = ftell(f);
    fclose(f);
    free(px);
    free(prev);
    qb_log(QB_LOG_INFO, "record_stop", "frames=%lu samples=%lu bytes=%ld", frames, samples, size);
    fprintf(stderr, "recorded %lu frames (%lu samples) into %s, %ld bytes\n", frames, samples, path, size);
    return 0;
}

#ifdef QB_HAVE_SCREEN
static int run_screen(void) {
    const char *swap_env = getenv("QB_DISPLAY_SWAP_RB");
    int swap = swap_env && swap_env[0] == '1';
    const char *zo = getenv("QB_DISPLAY_ZORDER");
    int zorder = zo ? atoi(zo) : 10;

    screen_context_t ctx;
    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0) {
        qb_log(QB_LOG_ERROR, "screen_context_failed", "errno=%d", errno);
        return 1;
    }
    int ndisp = 0;
    screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &ndisp);
    if (ndisp < 1) {
        qb_log(QB_LOG_ERROR, "no_display", "count=%d", ndisp);
        screen_destroy_context(ctx);
        return 1;
    }
    screen_display_t *disps = calloc((size_t)ndisp, sizeof *disps);
    screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)disps);
    int size[2] = {0, 0};
    screen_get_display_property_iv(disps[0], SCREEN_PROPERTY_SIZE, size);
    free(disps);
    if (size[0] < 1 || size[1] < 1) {
        qb_log(QB_LOG_ERROR, "display_size_unknown", "w=%d h=%d", size[0], size[1]);
        screen_destroy_context(ctx);
        return 1;
    }
    qb_log(QB_LOG_INFO, "display", "size=%dx%d swap_rb=%d zorder=%d", size[0], size[1], swap, zorder);

    screen_window_t win;
    int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE;
    int fmt = SCREEN_FORMAT_RGBX8888;
    int pos[2] = {0, 0};
    if (screen_create_window(&win, ctx) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, size) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, size) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos) != 0 ||
        screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &zorder) != 0 ||
        screen_create_window_buffers(win, 2) != 0) {
        qb_log(QB_LOG_ERROR, "window_failed", "errno=%d", errno);
        screen_destroy_context(ctx);
        return 1;
    }
    screen_buffer_t bufs[2];
    screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs);

    hc_log_t hist;
    hc_log_init(&hist);
    int cur = 0;
    while (!stop) {
        void *ptr = NULL;
        int stride = 0;
        screen_get_buffer_property_pv(bufs[cur], SCREEN_PROPERTY_POINTER, &ptr);
        screen_get_buffer_property_iv(bufs[cur], SCREEN_PROPERTY_STRIDE, &stride);
        hc_state_t s;
        qs_gather(&s);
        hc_log_note(&hist, qb_now_ms(), &s);
        if (ptr && stride >= size[0] * 4) {
            dc_render((uint32_t *)ptr, size[0], size[1], stride / 4, &s, &hist, qb_now_ms(), swap);
            int dirty[4] = {0, 0, size[0], size[1]};
            screen_post_window(win, bufs[cur], 1, dirty, 0);
            cur ^= 1;
        }
        qb_sleep_ms(100);
    }
    screen_destroy_window(win);
    screen_destroy_context(ctx);
    return 0;
}
#endif

int main(int argc, char **argv) {
    const char *ppm = NULL, *demo = "ok", *rec = NULL;
    int w = 800, h = 480, fps = 10, seconds = 0, size_given = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--ppm") && i + 1 < argc) ppm = argv[++i];
        else if (!strcmp(argv[i], "--demo") && i + 1 < argc) demo = argv[++i];
        else if (!strcmp(argv[i], "--record") && i + 1 < argc) rec = argv[++i];
        else if (!strcmp(argv[i], "--fps") && i + 1 < argc) {
            fps = atoi(argv[++i]);
            if (fps < 1 || fps > 30) {
                fprintf(stderr, "--fps 1..30\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) {
            size_given = 1;
            if (sscanf(argv[++i], "%dx%d", &w, &h) != 2 || w < 1 || h < 1 || w > 8000 || h > 8000) {
                fprintf(stderr, "--size WxH, for example 800x480\n");
                return 2;
            }
        } else {
            fprintf(stderr, "usage: qb_display [--ppm FILE [--size WxH] [--demo ok|alarm|warn|waiting|down]]\n"
                            "       qb_display --record FILE [--size WxH] [--fps N] [--seconds S]\n");
            return 2;
        }
    }
    qb_log_init("display");
    qb_install_stop(&stop);
    if (rec) {
        /* default to the panel's current layout: the Pi's Screen runs 1920x1080, so record half of that */
        if (!size_given) {
            w = 960;
            h = 540;
        }
        return run_record(rec, w, h, fps, seconds);
    }
    if (ppm) {
        hc_state_t s;
        hc_log_t lg;
        demo_state(demo, &s, &lg);
        return write_ppm(ppm, w, h, &s, &lg);
    }
#ifdef QB_HAVE_SCREEN
    return run_screen();
#else
    fprintf(stderr, "this build has no Screen support; use --ppm FILE to render a picture\n");
    return 2;
#endif
}
