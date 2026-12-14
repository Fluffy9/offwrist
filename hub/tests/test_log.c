#include "mini.h"
#include "qb_log.h"
#include <string.h>

int main(void) {
    char b[200];
    size_t n = qb_log_format(b, sizeof b, 123456, QB_LOG_INFO, "alarm", "level_change", "from=OK to=ALARM");
    CHECK(n == strlen(b), "length matches");
    CHECK(!strcmp(b, "000123.456 INFO  alarm    level_change from=OK to=ALARM"), "exact format");
    qb_log_format(b, sizeof b, 5, QB_LOG_ERROR, "input", "x", "");
    CHECK(!strcmp(b, "000000.005 ERROR input    x"), "no kv, no trailing space");
    qb_log_format(b, sizeof b, 5, QB_LOG_WARN, "input", "bad\nevent", "msg=a\nb\r\x01z");
    CHECK(!strchr(b, '\n') && !strchr(b, '\r') && !strchr(b, 1), "control characters never survive");
    CHECK(strstr(b, "msg=a\\x0ab\\x0d\\x01z") != NULL, "escaped visibly");
    char tiny[16];
    n = qb_log_format(tiny, sizeof tiny, 1, QB_LOG_INFO, "alarm", "a_very_long_event_name", "k=v");
    CHECK(n < sizeof tiny && tiny[n] == 0, "truncates safely");
    qb_log_format(b, 1, 1, QB_LOG_INFO, "a", "b", "");
    CHECK(b[0] == 0, "cap 1 gives empty string");
    DONE("log");
}
