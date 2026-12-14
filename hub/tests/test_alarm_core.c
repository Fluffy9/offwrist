#include "alarm_core.h"
#include "mini.h"
#include <string.h>

static al_cfg_t cfg(void) {
    al_cfg_t c;
    al_default_cfg(&c);
    return c;
}

int main(void) {
    al_cfg_t c = cfg();
    CHECK(c.watchdog_ms == 1000 && c.startup_grace_ms == 3000 && c.link_escalate_ms == 0, "defaults");

    /* starts waiting, then no data at all becomes an alarm, never a quiet OK */
    al_t a;
    al_init(&a, &c, 10000);
    CHECK(a.level == AL_WAITING, "starts waiting");
    CHECK(al_tick(&a, 12999) == 0 && a.level == AL_WAITING, "still waiting inside grace");
    CHECK(al_tick(&a, 13001) == 1 && a.level == AL_ALARM && a.reason == AR_NO_DATA, "no data -> alarm");
    CHECK(al_sounding(&a), "no data sounds");

    /* normal path */
    al_init(&a, &c, 0);
    CHECK(al_on_status(&a, 100, WD_ON_WRIST, WD_REASON_NONE, 0) == 1 && a.level == AL_OK, "on wrist -> ok");
    CHECK(al_on_status(&a, 200, WD_ON_WRIST, WD_REASON_NONE, 0) == 0, "no change reports 0");
    CHECK(al_on_status(&a, 300, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0) == 1 && a.level == AL_ALARM &&
              a.reason == AR_OFF_WRIST_TEMP,
          "off wrist by temperature -> alarm");
    CHECK(al_on_status(&a, 400, WD_OFF_WRIST, WD_REASON_FLATLINE, 0) == 1 && a.reason == AR_OFF_WRIST_FLAT,
          "reason change is a change");
    CHECK(al_on_status(&a, 500, WD_ON_WRIST, WD_REASON_NONE, 0) == 1 && a.level == AL_OK && !al_sounding(&a),
          "back on wrist clears");

    /* watchdog: analyzer silence is an alarm; boundary is strictly greater */
    al_init(&a, &c, 0);
    al_on_status(&a, 1000, WD_ON_WRIST, WD_REASON_NONE, 0);
    CHECK(al_tick(&a, 1999) == 0 && a.level == AL_OK, "within watchdog");
    CHECK(al_tick(&a, 2000) == 0 && a.level == AL_OK, "exactly at watchdog is not yet");
    CHECK(al_tick(&a, 2001) == 1 && a.level == AL_ALARM && a.reason == AR_ANALYZER_LOST, "silent analyzer -> alarm");
    CHECK(al_on_status(&a, 2100, WD_ON_WRIST, WD_REASON_NONE, 0) == 1 && a.level == AL_OK, "analyzer back clears");
    /* a clock that steps backwards must not underflow into an alarm */
    CHECK(al_tick(&a, 50) == 0 && a.level == AL_OK, "time going backwards is harmless");

    /* signal lost: a warning, never a false off-wrist alarm, never a quiet OK */
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_ON_WRIST, WD_REASON_NONE, 0);
    CHECK(al_on_status(&a, 200, WD_ON_WRIST, WD_REASON_NONE, 1) == 1 && a.level == AL_WARN &&
              a.reason == AR_SIGNAL_LOST && !al_sounding(&a),
          "signal lost -> warn");
    al_tick(&a, 500);
    al_on_status(&a, 600, WD_ON_WRIST, WD_REASON_NONE, 1);
    CHECK(a.level == AL_WARN, "stays warn without escalation");
    for (uint64_t t = 700; t < 200000; t += 250) al_on_status(&a, t, WD_ON_WRIST, WD_REASON_NONE, 1);
    CHECK(a.level == AL_WARN, "never escalates by default");
    CHECK(al_on_status(&a, 200500, WD_ON_WRIST, WD_REASON_NONE, 0) == 1 && a.level == AL_OK, "link back -> ok");
    /* off wrist wins over signal lost */
    al_on_status(&a, 200600, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 1);
    CHECK(a.level == AL_ALARM && a.reason == AR_OFF_WRIST_TEMP, "off wrist beats signal lost");

    /* optional escalation */
    c.link_escalate_ms = 5000;
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_ON_WRIST, WD_REASON_NONE, 0);
    al_on_status(&a, 1000, WD_ON_WRIST, WD_REASON_NONE, 1);
    al_on_status(&a, 5999, WD_ON_WRIST, WD_REASON_NONE, 1);
    CHECK(a.level == AL_WARN, "warn before escalation time");
    al_on_status(&a, 6001, WD_ON_WRIST, WD_REASON_NONE, 1);
    CHECK(a.level == AL_ALARM && a.reason == AR_SIGNAL_LOST_LONG, "escalates after link_escalate_ms");
    c.link_escalate_ms = 0;

    /* unknown band state with the analyzer alive: waiting for the band, not an alarm */
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_UNKNOWN, WD_REASON_NONE, 0);
    CHECK(a.level == AL_WAITING, "no band data yet = waiting");
    al_on_status(&a, 3400, WD_UNKNOWN, WD_REASON_NONE, 0);
    CHECK(al_tick(&a, 3500) == 0 && a.level == AL_WAITING, "analyzer alive keeps waiting from becoming no-data");
    al_on_status(&a, 3600, WD_UNKNOWN, WD_REASON_NONE, 1);
    CHECK(a.level == AL_WARN && a.reason == AR_SIGNAL_LOST, "unknown + link down -> warn");

    /* a restarted alarm process learns the truth from the first status message */
    al_init(&a, &c, 500000);
    al_on_status(&a, 500050, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    CHECK(a.level == AL_ALARM && al_sounding(&a), "restart: alarm immediately if off wrist");
    al_init(&a, &c, 600000);
    al_on_status(&a, 600050, WD_ON_WRIST, WD_REASON_NONE, 0);
    CHECK(a.level == AL_OK, "restart: ok immediately if fine");

    /* an off-wrist alarm is only cleared by OFF_WRIST -> ON_WRIST, never by "unknown"
       or by UNKNOWN -> ON_WRIST (restarted analyzer guessing from temperature flicker) */
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    al_on_status(&a, 200, WD_UNKNOWN, WD_REASON_NONE, 0); /* analyzer restarted, knows nothing yet */
    CHECK(a.level == AL_ALARM && a.reason == AR_OFF_WRIST_TEMP, "unknown does not clear an off-wrist alarm");
    al_on_status(&a, 300, WD_ON_WRIST, WD_REASON_NONE, 0);
    CHECK(a.level == AL_ALARM && a.reason == AR_OFF_WRIST_TEMP,
          "UNKNOWN->ON_WRIST after a restart does not clear a latched off-wrist alarm");
    al_on_status(&a, 350, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    al_on_status(&a, 360, WD_ON_WRIST, WD_REASON_NONE, 0);
    CHECK(a.level == AL_OK, "OFF_WRIST->ON_WRIST clears it");
    al_on_status(&a, 400, WD_UNKNOWN, WD_REASON_NONE, 0);
    CHECK(a.level == AL_WAITING, "unknown after a fine state is just waiting");
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_OFF_WRIST, WD_REASON_FLATLINE, 0);
    al_tick(&a, 2000);
    CHECK(a.reason == AR_ANALYZER_LOST, "silent analyzer takes over the reason");
    al_on_status(&a, 2100, WD_UNKNOWN, WD_REASON_NONE, 0);
    CHECK(a.level == AL_ALARM && a.reason == AR_OFF_WRIST_FLAT, "the remembered off-wrist alarm comes back");

    /* disarm */
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    CHECK(al_arm(&a, 200, 0) == 1 && a.level == AL_OFF && !al_sounding(&a), "disarm silences everything");
    al_tick(&a, 100000);
    al_on_status(&a, 100100, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    CHECK(a.level == AL_OFF, "disarmed ignores status and silence of analyzer");
    CHECK(al_arm(&a, 100200, 1) == 1 && a.level == AL_ALARM, "rearm re-evaluates from last status");

    /* silence: quiets the sound, not the state */
    al_init(&a, &c, 0);
    al_on_status(&a, 100, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    al_silence(&a, 1);
    CHECK(a.level == AL_ALARM && !al_sounding(&a), "silenced: still ALARM, not sounding");
    al_on_status(&a, 200, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    CHECK(!al_sounding(&a), "silence persists while the same alarm continues");
    al_on_status(&a, 300, WD_OFF_WRIST, WD_REASON_FLATLINE, 0);
    CHECK(al_sounding(&a), "a new reason un-silences");
    al_silence(&a, 1);
    al_on_status(&a, 400, WD_ON_WRIST, WD_REASON_NONE, 0);
    al_on_status(&a, 500, WD_OFF_WRIST, WD_REASON_TEMPERATURE, 0);
    CHECK(al_sounding(&a), "silence does not survive leaving the alarm");

    CHECK(a.changes > 0, "changes counted");
    CHECK(!strcmp(al_level_name(AL_ALARM), "ALARM") && !strcmp(al_reason_name(AR_ANALYZER_LOST), "analyzer-lost"),
          "names");
    DONE("alarm_core");
}
