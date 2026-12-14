package app.bandrelay;

/**
 * Java port of qnx/src/wear_detector.c: decides whether the band is on a wrist.
 * Measured on a real band: taking it off leaves the heart rate frozen at its last
 * value while skin temperature drops about 4 degrees C within 2 seconds, so
 * temperature is the primary signal and a long run of one heart rate the backup.
 * Pure Java; time is passed in.
 */
final class WearDetector {
    static final int TEMP_NONE = -10000;
    static final int EV_ON = 1, EV_OFF = 2, EV_LINK_LOST = 4, EV_LINK_RESTORED = 8;
    static final int UNKNOWN = 0, ON_WRIST = 1, OFF_WRIST = 2;

    static final int COLD_C10 = 340, COLD_SAMPLES = 3, WARM_C10 = 350, WARM_SAMPLES = 5;
    static final long COLD_MS = 1500, WARM_MS = 5000, FLATLINE_MS = 30000, LINK_LOST_MS = 5000;

    int state = UNKNOWN;
    boolean linkLost;
    private boolean have;
    private long lastRx, offSince, hrChanged, flatSince, coldSince, warmSince;
    private int lastHr, cold, warm;

    int sample(long t, int hr, int temp) {
        int ev = 0;
        if (linkLost) {
            linkLost = false;
            ev |= EV_LINK_RESTORED;
        }
        if (!have) {
            have = true;
            lastHr = hr;
            hrChanged = t;
            flatSince = t;
        } else if (t - lastRx >= LINK_LOST_MS) {
            flatSince = t; // silence is not evidence of a flatline (and is not a heart rate change either)
            cold = 0;
            warm = 0;
        }
        lastRx = t;
        if (hr != lastHr) {
            lastHr = hr;
            hrChanged = t;
            flatSince = t;
        }
        if (temp != TEMP_NONE && temp < COLD_C10) {
            if (cold == 0) coldSince = t;
            cold++;
        } else {
            cold = 0;
        }
        if (temp != TEMP_NONE && temp >= WARM_C10) {
            if (warm == 0) warmSince = t;
            warm++;
        } else {
            warm = 0;
        }
        boolean coldOk = cold >= COLD_SAMPLES && t - coldSince >= COLD_MS;
        boolean flat = hr > 0 && t - flatSince >= FLATLINE_MS;
        boolean warmOk = warm >= WARM_SAMPLES && t - warmSince >= WARM_MS;
        if (state != OFF_WRIST) {
            if (coldOk || flat) {
                state = OFF_WRIST;
                offSince = t;
                ev |= EV_OFF;
            } else if (state == UNKNOWN && hr > 0 && (warmOk || temp == TEMP_NONE)) {
                state = ON_WRIST;
                ev |= EV_ON;
            }
        } else if (hr > 0 && (warmOk || temp == TEMP_NONE) && hrChanged > offSince) {
            state = ON_WRIST;
            ev |= EV_ON;
        }
        return ev;
    }

    int tick(long t) {
        if (have && !linkLost && t - lastRx >= LINK_LOST_MS) {
            linkLost = true;
            return EV_LINK_LOST;
        }
        return 0;
    }
}
