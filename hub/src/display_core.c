#include "display_core.h"
#include "wear_detector.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* 5x7 capital-letter font: 7 rows of 5 columns, '#' = lit. Lower case is drawn as capitals. */
typedef struct {
    char c;
    const char *rows[7];
} glyph_t;

static const glyph_t FONT[] = {
    {' ', {"     ", "     ", "     ", "     ", "     ", "     ", "     "}},
    {'A', {" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'B', {"#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "}},
    {'C', {" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "}},
    {'D', {"#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "}},
    {'E', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"}},
    {'F', {"#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "}},
    {'G', {" ### ", "#   #", "#    ", "# ###", "#   #", "#   #", " ### "}},
    {'H', {"#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"}},
    {'I', {" ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
    {'J', {"  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "}},
    {'K', {"#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"}},
    {'L', {"#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"}},
    {'M', {"#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"}},
    {'N', {"#   #", "##  #", "# # #", "#  ##", "#   #", "#   #", "#   #"}},
    {'O', {" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
    {'P', {"#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "}},
    {'Q', {" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"}},
    {'R', {"#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"}},
    {'S', {" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "}},
    {'T', {"#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'U', {"#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "}},
    {'V', {"#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "}},
    {'W', {"#   #", "#   #", "#   #", "# # #", "# # #", "## ##", "#   #"}},
    {'X', {"#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"}},
    {'Y', {"#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "}},
    {'Z', {"#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"}},
    {'0', {" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "}},
    {'1', {"  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "}},
    {'2', {" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"}},
    {'3', {"#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "}},
    {'4', {"   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "}},
    {'5', {"#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "}},
    {'6', {"  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "}},
    {'7', {"#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "}},
    {'8', {" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "}},
    {'9', {" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "}},
    {'.', {"     ", "     ", "     ", "     ", "     ", " ##  ", " ##  "}},
    {',', {"     ", "     ", "     ", "     ", " ##  ", "  #  ", " #   "}},
    {':', {"     ", " ##  ", " ##  ", "     ", " ##  ", " ##  ", "     "}},
    {'-', {"     ", "     ", "     ", "#####", "     ", "     ", "     "}},
    {'(', {"   # ", "  #  ", " #   ", " #   ", " #   ", "  #  ", "   # "}},
    {')', {" #   ", "  #  ", "   # ", "   # ", "   # ", "  #  ", " #   "}},
    {'/', {"    #", "    #", "   # ", "  #  ", " #   ", "#    ", "#    "}},
    {'%', {"##  #", "##  #", "   # ", "  #  ", " #   ", "#  ##", "#  ##"}},
    {'!', {"  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "}},
    {'?', {" ### ", "#   #", "    #", "   # ", "  #  ", "     ", "  #  "}},
    {'_', {"     ", "     ", "     ", "     ", "     ", "     ", "#####"}},
};
#define NGLYPH (sizeof FONT / sizeof FONT[0])

typedef struct {
    uint32_t *px;
    int w, h, stride, swap;
} cv_t;

static uint32_t pack(const cv_t *c, int r, int g, int b) {
    return c->swap ? 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r
                   : 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void rect(cv_t *c, int x0, int y0, int x1, int y1, uint32_t col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w;
    if (y1 > c->h) y1 = c->h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) c->px[(size_t)y * (size_t)c->stride + (size_t)x] = col;
}

static const glyph_t *find(char ch) {
    unsigned char u = (unsigned char)ch;
    char up = (u < 128) ? (char)toupper(u) : '?';
    for (size_t i = 0; i < NGLYPH; i++)
        if (FONT[i].c == up) return &FONT[i];
    return find('?' == ch ? ' ' : '?');
}

static int text_w(const char *s, int scale) {
    int n = (int)strlen(s);
    return n ? (n * 6 - 1) * scale : 0;
}

/* the biggest scale at which s fits in maxw x maxh (at least 1) */
static int fit(const char *s, int maxw, int maxh) {
    int n = (int)strlen(s);
    if (n == 0) return 1;
    int a = maxw / (n * 6 - 1), b = maxh / 7;
    int sc = a < b ? a : b;
    return sc < 1 ? 1 : sc;
}

/* draws s with its top-left at (x, y); stops at maxx */
static void text(cv_t *c, int x, int y, int scale, const char *s, uint32_t col, int maxx) {
    for (; *s; s++) {
        if (x + 5 * scale > maxx) break;
        const glyph_t *g = find(*s);
        for (int r = 0; r < 7; r++)
            for (int k = 0; k < 5; k++)
                if (g->rows[r][k] == '#') rect(c, x + k * scale, y + r * scale, x + (k + 1) * scale, y + (r + 1) * scale, col);
        x += 6 * scale;
    }
}

static void text_centered(cv_t *c, int x0, int x1, int y, int scale, const char *s, uint32_t col) {
    int w = text_w(s, scale);
    int x = x0 + ((x1 - x0) - w) / 2;
    if (x < x0) x = x0;
    text(c, x, y, scale, s, col, x1);
}

const char *dc_reason_text(const char *level, const char *reason) {
    const char *lv = level ? level : "";
    const char *rs = reason ? reason : "";
    if (!strcmp(rs, "off-wrist-temperature")) return "BAND TAKEN OFF (SKIN TEMPERATURE DROPPED)";
    if (!strcmp(rs, "off-wrist-flatline")) return "BAND TAKEN OFF (HEART RATE FLAT)";
    if (!strcmp(rs, "analyzer-lost")) return "ANALYZER STOPPED ANSWERING";
    if (!strcmp(rs, "no-data")) return "NO DATA FROM THE PHONE";
    if (!strcmp(rs, "signal-lost")) return "PHONE SIGNAL LOST";
    if (!strcmp(rs, "signal-lost-long")) return "PHONE SIGNAL LOST FOR A LONG TIME";
    if (!strcmp(lv, "OK")) return "BAND ON WRIST";
    if (!strcmp(lv, "WAITING")) return "WAITING FOR THE BAND";
    return lv[0] ? lv : "UNKNOWN";
}

void dc_format_ago(char *out, size_t cap, unsigned long long ms) {
    unsigned long long s = ms / 1000;
    if (s < 60) snprintf(out, cap, "%llu S AGO", s);
    else if (s < 3600) snprintf(out, cap, "%llu MIN AGO", s / 60);
    else snprintf(out, cap, "%llu H AGO", s / 3600);
}

static void level_colour(const cv_t *c, const hc_state_t *s, int blink_dim, int *r, int *g, int *b) {
    const char *lv = s->alarm_up && s->level ? s->level : NULL;
    if (!lv) { *r = 150; *g = 0; *b = 0; }
    else if (!strcmp(lv, "ALARM")) {
        if (s->sounding) { *r = blink_dim ? 120 : 255; *g = blink_dim ? 0 : 30; *b = blink_dim ? 0 : 30; }
        else { *r = 200; *g = 0; *b = 0; }
    } else if (!strcmp(lv, "WARN")) { *r = 230; *g = 150; *b = 0; }
    else if (!strcmp(lv, "OK")) { *r = 26; *g = 127; *b = 55; }
    else if (!strcmp(lv, "WAITING")) { *r = 85; *g = 85; *b = 85; }
    else { *r = 110; *g = 0; *b = 0; }
    (void)c;
}

static void upcase(char *dst, size_t cap, const char *src) {
    size_t i = 0;
    for (; src && src[i] && i + 1 < cap; i++) {
        unsigned char u = (unsigned char)src[i];
        dst[i] = (u >= 32 && u < 127) ? (char)toupper(u) : '?';
    }
    dst[i] = 0;
}

static void tile(cv_t *c, int x, int y, int w, int h, const char *value, const char *label, int bad) {
    uint32_t bg = pack(c, 30, 30, 30), fg = bad ? pack(c, 255, 70, 70) : pack(c, 255, 255, 255), dim = pack(c, 150, 150, 150);
    rect(c, x, y, x + w, y + h, bg);
    int pad = w / 14 > 2 ? w / 14 : 2;
    int vs = fit(value, w - 2 * pad, h * 42 / 100);
    int ls = fit(label, w - 2 * pad, h * 14 / 100);
    if (ls > vs) ls = vs;
    int total = 7 * vs + h / 8 + 7 * ls;
    int y0 = y + (h - total) / 2;
    if (y0 < y) y0 = y;
    text_centered(c, x + pad, x + w - pad, y0, vs, value, fg);
    text_centered(c, x + pad, x + w - pad, y0 + 7 * vs + h / 8, ls, label, dim);
}

void dc_render(uint32_t *px, int w, int h, int stride_px, const hc_state_t *s, const hc_log_t *log,
               unsigned long long now_ms, int swap_rb) {
    cv_t c = {px, w, h, stride_px, swap_rb};
    if (!px || w <= 0 || h <= 0) return;
    rect(&c, 0, 0, w, h, pack(&c, 0, 0, 0));
    if (w < 40 || h < 30) return;
    int m = h / 32 > 4 ? h / 32 : 4;

    /* banner */
    int r, g, b;
    level_colour(&c, s, (int)((now_ms / 400) & 1), &r, &g, &b);
    int bh = h * 42 / 100;
    rect(&c, 0, 0, w, bh, pack(&c, r, g, b));
    char title[48], sub[96];
    if (s->alarm_up && s->level) {
        upcase(title, sizeof title, s->level);
        upcase(sub, sizeof sub, dc_reason_text(s->level, s->reason));
    } else {
        upcase(title, sizeof title, "NO ALARM PROCESS");
        upcase(sub, sizeof sub, "CHECK THE MONITOR");
    }
    int ts = fit(title, w - 2 * m, bh * 45 / 100);
    int ss = fit(sub, w - 2 * m, bh * 14 / 100);
    if (ss > ts) ss = ts;
    int gap = bh / 12;
    int total = 7 * ts + gap + 7 * ss;
    int y0 = (bh - total) / 2;
    if (y0 < 0) y0 = 0;
    uint32_t white = pack(&c, 255, 255, 255);
    text_centered(&c, m, w - m, y0, ts, title, white);
    text_centered(&c, m, w - m, y0 + 7 * ts + gap, ss, sub, white);

    /* tiles */
    int ty = bh + m, th = h * 24 / 100;
    int tw = (w - 5 * m) / 4;
    char hr[16], tp[16], bd[24];
    if (s->analyzer_up) {
        snprintf(hr, sizeof hr, "%d", s->hr);
        if (s->temp_c10 == WD_TEMP_NONE) snprintf(tp, sizeof tp, "--");
        else {
            int t = s->temp_c10, neg = t < 0;
            if (neg) t = -t;
            snprintf(tp, sizeof tp, "%s%d.%d", neg ? "-" : "", t / 10, t % 10);
        }
        upcase(bd, sizeof bd, s->band ? s->band : "unknown");
        for (char *p = bd; *p; p++)
            if (*p == '-') *p = ' ';
    } else {
        snprintf(hr, sizeof hr, "--");
        snprintf(tp, sizeof tp, "--");
        snprintf(bd, sizeof bd, "NO ANSWER");
    }
    int off = s->analyzer_up && s->band && !strcmp(s->band, "OFF-WRIST");
    tile(&c, m, ty, tw, th, hr, "HEART RATE", 0);
    tile(&c, m + (tw + m), ty, tw, th, tp, "SKIN TEMP C", 0);
    tile(&c, m + 2 * (tw + m), ty, tw, th, bd, "BAND", off || !s->analyzer_up);
    tile(&c, m + 3 * (tw + m), ty, tw, th, s->analyzer_up ? (s->link_lost ? "LOST" : "UP") : "--", "PHONE LINK",
         s->analyzer_up && s->link_lost);

    /* events: the last three, newest first, as big as the room allows */
    if (log && log->total) {
        int ey = ty + th + 2 * m;
        int rem = h - ey - m;
        int ls = rem / 27;
        if (ls < 1) ls = 1;
        uint32_t lite = pack(&c, 210, 210, 210);
        unsigned shown = log->total < HC_EVENTS ? log->total : HC_EVENTS;
        for (unsigned i = 0; i < shown && i < 3; i++) {
            const hc_event_t *e = &log->ev[(log->total - 1 - i) % HC_EVENTS];
            char ago[24], line[220], lvl[40], rs[80];
            dc_format_ago(ago, sizeof ago, now_ms > e->at_ms ? now_ms - e->at_ms : 0);
            upcase(lvl, sizeof lvl, e->level ? e->level : "?");
            const char *why = (e->reason && strcmp(e->reason, "none") && strcmp(e->reason, "-")) ? dc_reason_text(e->level, e->reason) : "";
            upcase(rs, sizeof rs, why);
            snprintf(line, sizeof line, "%s  %s%s%s", ago, lvl, rs[0] ? "  " : "", rs);
            if (text_w(line, ls) > w - 2 * m) snprintf(line, sizeof line, "%s  %s", ago, lvl); /* reason is in the banner */
            text(&c, m, ey + (int)i * 9 * ls, ls, line, lite, w - m);
        }
    }
}
