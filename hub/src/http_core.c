#include "http_core.h"
#include "wear_detector.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---- request line ---- */

static int is_ctl(unsigned char c) { return c < 0x21 || c == 0x7f; }

hc_route_t hc_route(const char *req, size_t len) {
    if (!req) return HC_BAD_REQUEST;
    size_t lim = len < 1024 ? len : 1024, e = 0;
    while (e < lim && req[e] != '\r' && req[e] != '\n') e++;
    if (e >= lim) return HC_BAD_REQUEST; /* no end of the request line inside what we have */
    size_t m = 0;
    while (m < e && req[m] != ' ') m++;
    if (m == 0 || m >= e) return HC_BAD_REQUEST;
    if (!(m == 3 && !memcmp(req, "GET", 3))) {
        if (m > 8) return HC_BAD_REQUEST;
        for (size_t i = 0; i < m; i++)
            if (req[i] < 'A' || req[i] > 'Z') return HC_BAD_REQUEST;
        return HC_BAD_METHOD;
    }
    size_t p = m + 1, q = p;
    while (q < e && req[q] != ' ') q++;
    if (q >= e || q == p || req[p] != '/') return HC_BAD_REQUEST;
    for (size_t i = p; i < q; i++)
        if (is_ctl((unsigned char)req[i])) return HC_BAD_REQUEST;
    if (e - (q + 1) < 7 || memcmp(req + q + 1, "HTTP/1.", 7) != 0) return HC_BAD_REQUEST;
    size_t pl = q - p;
    for (size_t i = 0; i < pl; i++)
        if (req[p + i] == '?') { pl = i; break; }
    if (pl == 1) return HC_INDEX;
    if (pl == 11 && !memcmp(req + p, "/index.html", 11)) return HC_INDEX;
    if (pl == 7 && !memcmp(req + p, "/status", 7)) return HC_STATUS;
    return HC_NOT_FOUND;
}

/* ---- JSON ---- */

typedef struct {
    char *b;
    size_t cap, n;
    int over;
} w_t;

static void w_put(w_t *w, const char *s, size_t k) {
    if (w->over || w->n + k + 1 > w->cap) { w->over = 1; return; }
    memcpy(w->b + w->n, s, k);
    w->n += k;
    w->b[w->n] = 0;
}
static void w_str(w_t *w, const char *s) { w_put(w, s, strlen(s)); }
static void w_fmt(w_t *w, const char *fmt, ...) {
    char t[64];
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= sizeof t) { w->over = 1; return; }
    w_put(w, t, (size_t)k);
}
static void w_jstr(w_t *w, const char *s) {
    if (!s) { w_str(w, "null"); return; }
    w_put(w, "\"", 1);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { char t[2] = {'\\', (char)c}; w_put(w, t, 2); }
        else if (c < 0x20 || c == 0x7f) w_fmt(w, "\\u%04x", c);
        else w_put(w, (const char *)&c, 1);
    }
    w_put(w, "\"", 1);
}
static void w_bool(w_t *w, const char *key, int v) { w_fmt(w, "\"%s\":%s,", key, v ? "true" : "false"); }

void hc_log_init(hc_log_t *l) { memset(l, 0, sizeof *l); }

int hc_log_note(hc_log_t *l, unsigned long long now_ms, const hc_state_t *s) {
    const char *lv = s->alarm_up && s->level ? s->level : "NO-ALARM-PROCESS";
    const char *rs = s->alarm_up && s->reason ? s->reason : "-";
    if (l->total && l->last_level && !strcmp(l->last_level, lv) && !strcmp(l->last_reason, rs)) return 0;
    hc_event_t *e = &l->ev[l->total % HC_EVENTS];
    e->at_ms = now_ms;
    e->level = lv;
    e->reason = rs;
    l->total++;
    l->last_level = lv;
    l->last_reason = rs;
    return 1;
}

int hc_status_json(char *buf, size_t cap, const hc_state_t *s, const hc_log_t *log, unsigned long long now_ms) {
    w_t w = {buf, cap, 0, 0};
    if (cap) buf[0] = 0;
    w_str(&w, "{");
    w_bool(&w, "alarm_up", s->alarm_up);
    w_bool(&w, "analyzer_up", s->analyzer_up);
    w_str(&w, "\"level\":"); w_jstr(&w, s->level); w_str(&w, ",");
    w_str(&w, "\"reason\":"); w_jstr(&w, s->reason); w_str(&w, ",");
    w_bool(&w, "sounding", s->sounding);
    w_bool(&w, "armed", s->armed);
    w_fmt(&w, "\"changes\":%d,", s->changes);
    w_fmt(&w, "\"since_change_ms\":%ld,", s->since_change_ms);
    w_str(&w, "\"band\":"); w_jstr(&w, s->band); w_str(&w, ",");
    w_str(&w, "\"band_reason\":"); w_jstr(&w, s->band_reason); w_str(&w, ",");
    w_bool(&w, "link_lost", s->link_lost);
    w_fmt(&w, "\"hr\":%d,\"steps\":%d,", s->hr, s->steps);
    if (s->temp_c10 == WD_TEMP_NONE) {
        w_str(&w, "\"temp_c\":null");
    } else {
        int t = s->temp_c10, neg = t < 0;
        if (neg) t = -t;
        w_fmt(&w, "\"temp_c\":%s%d.%d", neg ? "-" : "", t / 10, t % 10);
    }
    w_str(&w, ",\"events\":[");
    if (log) {
        unsigned shown = log->total < HC_EVENTS ? log->total : HC_EVENTS;
        for (unsigned i = 0; i < shown; i++) {
            const hc_event_t *e = &log->ev[(log->total - 1 - i) % HC_EVENTS];
            unsigned long long ago = now_ms > e->at_ms ? now_ms - e->at_ms : 0;
            if (i) w_str(&w, ",");
            w_fmt(&w, "{\"ago_ms\":%llu,\"level\":", ago);
            w_jstr(&w, e->level);
            w_str(&w, ",\"reason\":");
            w_jstr(&w, e->reason);
            w_str(&w, "}");
        }
    }
    w_str(&w, "]}");
    return w.over ? -1 : (int)w.n;
}

/* ---- response ---- */

static const char *reason_phrase(int code) {
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    default: return "Error";
    }
}

int hc_response(char *buf, size_t cap, int code, const char *content_type, const char *body, size_t body_len) {
    int h = snprintf(buf, cap,
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
                     "X-Content-Type-Options: nosniff\r\n"
                     "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; "
                     "style-src 'unsafe-inline'; connect-src 'self'\r\n"
                     "Connection: close\r\n\r\n",
                     code, reason_phrase(code), content_type, body_len);
    if (h < 0 || (size_t)h + body_len + 1 > cap) return -1;
    memcpy(buf + h, body, body_len);
    buf[(size_t)h + body_len] = 0;
    return h + (int)body_len;
}

/* ---- the page ---- */

static const char PAGE[] =
"<!doctype html><html lang='en'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'><title>Band monitor</title>"
"<style>"
"body{margin:0;font:16px system-ui,sans-serif;background:#111;color:#eee}"
"#b{padding:36px 16px;text-align:center;font-weight:700;font-size:8vw;background:#555;color:#fff}"
"#r{padding:10px 16px;text-align:center;font-size:18px;min-height:26px}"
"#g{display:flex;flex-wrap:wrap;gap:10px;padding:10px}"
".t{flex:1 1 140px;background:#1e1e1e;border-radius:10px;padding:12px;text-align:center}"
".t b{display:block;font-size:30px}.t span{color:#999;font-size:13px}"
"button{margin:10px;padding:12px 18px;font-size:16px;border-radius:8px;border:0}"
"#f{padding:10px 16px;color:#777;font-size:12px}"
"#ev{padding:6px 16px;font-size:14px;color:#bbb}#ev div{padding:3px 0;border-top:1px solid #2a2a2a}"
"</style></head><body>"
"<div id='b'>CONNECTING</div><div id='r'></div>"
"<div id='g'>"
"<div class='t'><b id='hr'>--</b><span>heart rate (bpm)</span></div>"
"<div class='t'><b id='tp'>--</b><span>skin temp (C)</span></div>"
"<div class='t'><b id='bd'>--</b><span>band</span></div>"
"<div class='t'><b id='lk'>--</b><span>phone link</span></div>"
"</div>"
"<div id='ev'></div>"
"<button id='s'>Enable alarm sound</button>"
"<div id='f'>Runs on the QNX monitor. Read only. Data stays on this network.</div>"
"<script>"
"var $=function(i){return document.getElementById(i)},fails=0,ac=null,tm=null,on=false,why={"
"'off-wrist-temperature':'Band taken off (skin temperature dropped)',"
"'off-wrist-flatline':'Band taken off (heart rate flat)',"
"'analyzer-lost':'Analyzer stopped answering',"
"'no-data':'No data from the phone',"
"'signal-lost':'Phone signal lost',"
"'signal-lost-long':'Phone signal lost for a long time'};"
"function beep(go){if(!ac)return;if(go&&!tm){var o=ac.createOscillator(),g=ac.createGain(),x=0;"
"o.frequency.value=880;g.gain.value=0;o.connect(g);g.connect(ac.destination);o.start();"
"tm=setInterval(function(){x=1-x;g.gain.value=x?0.4:0},250);tm.o=o;tm.g=g}"
"else if(!go&&tm){clearInterval(tm);tm.o.stop();tm=null}}"
"function show(c,t,r,snd){$('b').style.background=c;$('b').textContent=t;$('r').textContent=r;"
"beep(snd);if(snd&&navigator.vibrate)navigator.vibrate(300)}"
"function ago(ms){var s=Math.round(ms/1000);return s<60?s+' s ago':s<3600?Math.floor(s/60)+' min ago':Math.floor(s/3600)+' h ago'}"
"function evs(l){var h=$('ev');h.textContent='';if(!l.length)return;var t=document.createElement('div');t.textContent='Recent events';"
"t.style.color='#777';h.appendChild(t);l.forEach(function(e){var d=document.createElement('div');"
"d.textContent=ago(e.ago_ms)+': '+e.level+(e.reason&&e.reason!='-'&&e.reason!='none'?' ('+(why[e.reason]||e.reason)+')':'');h.appendChild(d)})}"
"function draw(j){evs(j.events||[]);if(!j.alarm_up){show('#b00','ALARM PROCESS NOT RESPONDING','',true)}"
"else if(j.level=='ALARM'){show('#c00','ALARM',why[j.reason]||j.reason,j.sounding)}"
"else if(j.level=='WARN'){show('#d90','WARNING',why[j.reason]||j.reason,false)}"
"else if(j.level=='OK'){show('#1a7f37','OK','Band on wrist',false)}"
"else{show('#555',j.level,'Waiting for the band',false)}"
"$('hr').textContent=j.analyzer_up?j.hr:'--';$('tp').textContent=j.temp_c===null?'--':j.temp_c;"
"$('bd').textContent=j.analyzer_up?j.band:'NOT RESPONDING';$('lk').textContent=j.link_lost?'LOST':'up'}"
"function poll(){var a=new AbortController(),k=setTimeout(function(){a.abort()},1500);"
"fetch('/status',{cache:'no-store',signal:a.signal}).then(function(r){return r.json()}).then(function(j){"
"clearTimeout(k);fails=0;draw(j)}).catch(function(){fails++;"
"if(fails>=2)show('#b00','NO CONNECTION TO MONITOR','The page cannot reach the QNX box',true)})}"
"$('s').onclick=function(){if(!ac)ac=new (window.AudioContext||window.webkitAudioContext)();"
"ac.resume();on=true;$('s').textContent='Alarm sound is on'};"
"setInterval(poll,300);poll();"
"</script></body></html>";

const char *hc_index_html(void) { return PAGE; }
