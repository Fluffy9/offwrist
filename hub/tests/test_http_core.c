#include "http_core.h"
#include "mini.h"
#include <string.h>

static hc_route_t R(const char *s) { return hc_route(s, strlen(s)); }

static hc_state_t alarm_state(void) {
    hc_state_t s;
    memset(&s, 0, sizeof s);
    s.alarm_up = s.analyzer_up = 1;
    s.level = "ALARM";
    s.reason = "off-wrist-temperature";
    s.sounding = 1;
    s.armed = 1;
    s.changes = 2;
    s.since_change_ms = 1234;
    s.band = "OFF-WRIST";
    s.band_reason = "temperature";
    s.hr = 0;
    s.steps = 108;
    s.temp_c10 = 301;
    return s;
}

int main(void) {
    /* routing */
    CHECK(R("GET / HTTP/1.1\r\nHost: x\r\n\r\n") == HC_INDEX, "root");
    CHECK(R("GET /index.html HTTP/1.1\r\n\r\n") == HC_INDEX, "index.html");
    CHECK(R("GET /status HTTP/1.1\r\n\r\n") == HC_STATUS, "status");
    CHECK(R("GET /status?t=123 HTTP/1.1\r\n\r\n") == HC_STATUS, "query string ignored");
    CHECK(R("GET /nope HTTP/1.1\r\n\r\n") == HC_NOT_FOUND, "unknown path");
    CHECK(R("GET /status/../etc/passwd HTTP/1.1\r\n\r\n") == HC_NOT_FOUND, "no traversal");
    CHECK(R("POST /status HTTP/1.1\r\n\r\n") == HC_BAD_METHOD, "POST refused");
    CHECK(R("HEAD / HTTP/1.1\r\n\r\n") == HC_BAD_METHOD, "HEAD refused");
    CHECK(R("DELETE / HTTP/1.1\r\n\r\n") == HC_BAD_METHOD, "DELETE refused");
    CHECK(R("") == HC_BAD_REQUEST, "empty");
    CHECK(R("GET") == HC_BAD_REQUEST, "truncated");
    CHECK(R("GET /\r\n\r\n") == HC_BAD_REQUEST, "no version");
    CHECK(R("GET /status\x01 HTTP/1.1\r\n\r\n") == HC_BAD_REQUEST, "control char in path");
    CHECK(R("garbage garbage garbage\r\n") == HC_BAD_METHOD || R("garbage garbage garbage\r\n") == HC_BAD_REQUEST,
          "garbage refused");
    CHECK(R("AAAAAAAAAAAAAAAAAAAA / HTTP/1.1\r\n\r\n") == HC_BAD_REQUEST, "absurdly long method");
    {
        char big[3000];
        memset(big, 'a', sizeof big);
        memcpy(big, "GET /", 5);
        CHECK(hc_route(big, sizeof big) == HC_BAD_REQUEST, "no line end in 3000 bytes");
    }
    CHECK(hc_route("GET / HTTP/1.1\r\n", 7) == HC_BAD_REQUEST, "length is respected, not strlen");

    /* json */
    char b[2048];
    hc_state_t s = alarm_state();
    int n = hc_status_json(b, sizeof b, &s, NULL, 0);
    CHECK(n > 0 && (size_t)n == strlen(b), "json length matches");
    CHECK(strstr(b, "\"level\":\"ALARM\"") != NULL, "json level");
    CHECK(strstr(b, "\"reason\":\"off-wrist-temperature\"") != NULL, "json reason");
    CHECK(strstr(b, "\"sounding\":true") != NULL, "json sounding true");
    CHECK(strstr(b, "\"armed\":true") != NULL, "json armed");
    CHECK(strstr(b, "\"since_change_ms\":1234") != NULL, "json since");
    CHECK(strstr(b, "\"band\":\"OFF-WRIST\"") != NULL, "json band");
    CHECK(strstr(b, "\"temp_c\":30.1") != NULL, "json temp");
    CHECK(strstr(b, "\"hr\":0") != NULL && strstr(b, "\"steps\":108") != NULL, "json hr steps");
    CHECK(strstr(b, "\"alarm_up\":true") != NULL && strstr(b, "\"analyzer_up\":true") != NULL, "json up flags");
    CHECK(b[0] == '{' && b[n - 1] == '}', "json braces");

    s.sounding = 0;
    s.link_lost = 1;
    s.temp_c10 = -25;
    hc_status_json(b, sizeof b, &s, NULL, 0);
    CHECK(strstr(b, "\"sounding\":false") != NULL && strstr(b, "\"link_lost\":true") != NULL, "json false/true");
    CHECK(strstr(b, "\"temp_c\":-2.5") != NULL, "negative temp");
    s.temp_c10 = -5;
    hc_status_json(b, sizeof b, &s, NULL, 0);
    CHECK(strstr(b, "\"temp_c\":-0.5") != NULL, "negative fraction keeps its sign");
    s.temp_c10 = -10000;
    hc_status_json(b, sizeof b, &s, NULL, 0);
    CHECK(strstr(b, "\"temp_c\":null") != NULL, "no temperature is null, not 0");

    memset(&s, 0, sizeof s); /* nothing answered, strings NULL */
    s.temp_c10 = -10000;
    n = hc_status_json(b, sizeof b, &s, NULL, 0);
    CHECK(n > 0 && strstr(b, "\"alarm_up\":false") != NULL && strstr(b, "\"analyzer_up\":false") != NULL,
          "unreachable processes are reported, not hidden");
    CHECK(strstr(b, "\"level\":null") != NULL, "missing level is null");

    s = alarm_state();
    s.reason = "bad\"quote\\and\nnewline";
    hc_status_json(b, sizeof b, &s, NULL, 0);
    CHECK(strstr(b, "bad\\\"quote\\\\and\\u000anewline") != NULL, "strings are escaped");
    CHECK(hc_status_json(b, 20, &s, NULL, 0) == -1, "too small buffer -> -1");

    /* event history */
    {
        hc_log_t lg;
        hc_log_init(&lg);
        hc_state_t e = alarm_state();
        e.level = "OK";
        e.reason = "none";
        CHECK(hc_log_note(&lg, 1000, &e) == 1 && lg.total == 1, "first state is recorded");
        CHECK(hc_log_note(&lg, 1100, &e) == 0 && lg.total == 1, "same state is not a new event");
        e.level = "ALARM";
        e.reason = "off-wrist-temperature";
        CHECK(hc_log_note(&lg, 5000, &e) == 1 && lg.total == 2, "level change is an event");
        e.reason = "off-wrist-flatline";
        CHECK(hc_log_note(&lg, 6000, &e) == 1 && lg.total == 3, "reason change is an event");
        e.alarm_up = 0;
        e.level = NULL;
        CHECK(hc_log_note(&lg, 7000, &e) == 1 && lg.total == 4, "unreachable alarm is an event");
        CHECK(hc_log_note(&lg, 7100, &e) == 0, "staying unreachable is not new");
        hc_state_t cur = alarm_state();
        int k = hc_status_json(b, sizeof b, &cur, &lg, 9000);
        CHECK(k > 0 && strstr(b, "\"events\":[") != NULL, "events array present");
        const char *first = strstr(b, "\"events\":[");
        CHECK(first && strstr(first, "\"ago_ms\":2000") != NULL && strstr(first, "NO-ALARM-PROCESS") != NULL,
              "newest event first, with its age");
        CHECK(first && strstr(first, "\"ago_ms\":8000") != NULL, "oldest event is 8000 ms ago");
        for (int i = 0; i < 40; i++) {
            e.alarm_up = 1;
            e.level = (i & 1) ? "WARN" : "OK";
            e.reason = "none";
            hc_log_note(&lg, 10000 + (unsigned long long)i * 100, &e);
        }
        hc_status_json(b, 3000 > (int)sizeof b ? (size_t)sizeof b : (size_t)3000, &cur, &lg, 20000);
        int count = 0;
        for (const char *q = b; (q = strstr(q, "\"ago_ms\"")) != NULL; q++) count++;
        CHECK(count == HC_EVENTS, "history is capped");
        hc_log_t empty;
        hc_log_init(&empty);
        hc_status_json(b, sizeof b, &cur, &empty, 1);
        CHECK(strstr(b, "\"events\":[]") != NULL, "empty history is an empty array");
        hc_status_json(b, sizeof b, &cur, NULL, 1);
        CHECK(strstr(b, "\"events\":[]") != NULL, "no log is an empty array");
    }

    /* response */
    char r[512];
    n = hc_response(r, sizeof r, 200, "application/json", "{\"a\":1}", 7);
    CHECK(n > 0 && strncmp(r, "HTTP/1.1 200 OK\r\n", 17) == 0, "status line");
    CHECK(strstr(r, "Content-Length: 7\r\n") != NULL, "content length");
    CHECK(strstr(r, "Content-Type: application/json\r\n") != NULL, "content type");
    CHECK(strstr(r, "Cache-Control: no-store\r\n") != NULL, "no caching");
    CHECK(strstr(r, "Connection: close\r\n") != NULL, "close");
    CHECK(strstr(r, "\r\n\r\n{\"a\":1}") != NULL && (size_t)n == strlen(r), "body follows headers");
    n = hc_response(r, sizeof r, 404, "text/plain", "nope", 4);
    CHECK(strncmp(r, "HTTP/1.1 404 Not Found\r\n", 24) == 0, "404 line");
    n = hc_response(r, sizeof r, 405, "text/plain", "no", 2);
    CHECK(strncmp(r, "HTTP/1.1 405 Method Not Allowed\r\n", 33) == 0, "405 line");
    CHECK(hc_response(r, 30, 200, "text/plain", "x", 1) == -1, "response too small -> -1");

    /* page: fails loud when the monitor is gone, and cannot control anything */
    const char *h = hc_index_html();
    CHECK(h && strstr(h, "<!doctype html>") != NULL, "html doc");
    CHECK(strstr(h, "/status") != NULL, "page polls /status");
    CHECK(strstr(h, "events") != NULL, "page shows the event history");
    CHECK(strstr(h, "NO CONNECTION") != NULL, "page shows a lost connection loudly");
    CHECK(strstr(h, "https://") == NULL && strstr(h, "http://") == NULL, "page loads nothing from the internet");
    CHECK(strstr(h, "POST") == NULL, "page cannot send commands");
    CHECK(strlen(h) < 7800, "page fits one buffer");
    DONE("test_http_core");
}
