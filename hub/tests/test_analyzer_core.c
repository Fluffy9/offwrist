#include "analyzer_core.h"
#include "mini.h"

int main(void) {
    an_t a;
    an_status_t s;
    an_init(&a);
    an_status(&a, 0, &s);
    CHECK(s.state == WD_UNKNOWN && !s.link_lost && s.age_ms == 0, "starts unknown");

    /* warm, worn: becomes on-wrist after the warm run, as in the detector */
    uint64_t t = 1000;
    uint32_t ev = 0;
    for (int i = 0; i < 12; i++, t += 500) ev |= an_reading(&a, t, 70 + (i & 3), 362, 100);
    CHECK(ev & WD_EV_ON_WRIST, "on-wrist event");
    an_status(&a, t, &s);
    CHECK(s.state == WD_ON_WRIST && s.hr >= 70 && s.temp_c10 == 362 && s.steps == 100, "status fields");
    CHECK(s.age_ms == 500, "age since last reading");

    /* removal: temperature drops, heart rate frozen (as measured on the real band) */
    ev = 0;
    uint64_t first_cold = t;
    uint64_t fired = 0;
    for (int i = 0; i < 10; i++, t += 500) {
        uint32_t e = an_reading(&a, t, 73, 321, 100);
        if ((e & WD_EV_OFF_WRIST) && !fired) fired = t;
    }
    CHECK(fired != 0, "off-wrist fires");
    CHECK(fired - first_cold >= 1500 && fired - first_cold <= 2000, "off-wrist within the designed window");
    an_status(&a, t, &s);
    CHECK(s.state == WD_OFF_WRIST && s.reason == WD_REASON_TEMPERATURE, "status says off wrist by temperature");

    /* link: silence is noticed by tick; phone link-down is noticed at once */
    an_init(&a);
    for (int i = 0; i < 12; i++) an_reading(&a, 1000 + i * 500, 72 + (i & 1), 362, 0);
    CHECK(an_tick(&a, 7000) == 0, "tick inside limit");
    CHECK((an_tick(&a, 12000) & WD_EV_LINK_LOST) != 0, "silence -> link lost");
    an_status(&a, 12000, &s);
    CHECK(s.link_lost, "status shows link lost");
    CHECK((an_reading(&a, 12500, 72, 362, 0) & WD_EV_LINK_RESTORED) != 0, "reading restores link");
    CHECK((an_link(&a, 13000, 0) & WD_EV_LINK_LOST) != 0, "phone says link down -> immediate");
    an_status(&a, 13000, &s);
    CHECK(s.link_lost, "link down visible");
    CHECK(an_link(&a, 13100, 0) == 0, "repeat link down is not a new event");
    an_link(&a, 13200, 1);
    CHECK((an_reading(&a, 13300, 73, 362, 0) & WD_EV_LINK_RESTORED) != 0, "next reading restores");

    /* link down before any reading: still visible, without crashing */
    an_init(&a);
    an_link(&a, 100, 0);
    an_status(&a, 100, &s);
    CHECK(s.link_lost && s.state == WD_UNKNOWN, "link down at startup is visible");
    /* where a reading came from: only the signed phone link is trusted; local test injection is opt-in */
    CHECK(an_source_allowed(QB_SRC_PHONE, 0) == 1, "phone readings are always accepted");
    CHECK(an_source_allowed(QB_SRC_PHONE, 1) == 1, "phone readings accepted with test mode on");
    CHECK(an_source_allowed(QB_SRC_LOCAL_TEST, 0) == 0, "injected readings refused by default");
    CHECK(an_source_allowed(QB_SRC_LOCAL_TEST, 1) == 1, "injected readings accepted when test mode is on");
    CHECK(an_source_allowed(0, 0) == 0 && an_source_allowed(0, 1) == 0, "unknown source is never accepted");
    CHECK(an_source_allowed(99, 1) == 0 && an_source_allowed(-1, 1) == 0, "garbage source is never accepted");

    /* two sources feeding in at once is flagged (e.g. a stray test loop next to the phone) */
    an_init(&a);
    CHECK(an_note_source(&a, 1000, QB_SRC_PHONE) == 0, "first source is fine");
    CHECK(an_note_source(&a, 1500, QB_SRC_PHONE) == 0, "same source again is fine");
    CHECK(an_note_source(&a, 1800, QB_SRC_LOCAL_TEST) == 1, "switch to another source within 2 s is flagged");
    CHECK(an_note_source(&a, 1900, QB_SRC_LOCAL_TEST) == 0, "staying on the new source is fine");
    CHECK(an_note_source(&a, 2000, QB_SRC_PHONE) == 1, "switching back is flagged too");
    CHECK(an_note_source(&a, 10000, QB_SRC_LOCAL_TEST) == 0, "a handover after a long gap is not a conflict");
    CHECK(an_note_source(&a, 10100, QB_SRC_PHONE) == 1, "but quick alternation again is");
    CHECK(a.source_mixes == 3, "mixes are counted");
    DONE("analyzer_core");
}
