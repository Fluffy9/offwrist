package app.bandrelay;

import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/** Blood oxygen, skin temperature, HRV and the band's other estimates. */
final class VitalsScreen extends Screen {
    private int range = 7;

    VitalsScreen(MainActivity a) {
        super(a);
    }

    @Override void refresh() {
        col.removeAllViews();
        Store s = a.store();
        title("Vitals");

        LinearLayout pills = new LinearLayout(a);
        pills.setOrientation(LinearLayout.HORIZONTAL);
        pills.addView(rangeButton(7), Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, Theme.dp(a, 42), 0, 0, 8, 0));
        pills.addView(rangeButton(30), Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, Theme.dp(a, 42), 0, 0, 0, 0));
        col.addView(pills, Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                16, 4, 16, 4));

        long now = System.currentTimeMillis();
        long to = Aggregates.addDays(Aggregates.dayStart(now), 1);
        long from = Aggregates.addDays(Aggregates.dayStart(now), -(range - 1));
        long bucket = range <= 7 ? 6L * 3600_000L : 24L * 3600_000L;
        String fmt = "d MMM";
        SimpleDateFormat when = new SimpleDateFormat("EEE d MMM HH:mm", Locale.getDefault());

        // ---- blood oxygen ----
        Store.Series o2 = s.pairs("spo2", "pct", from, to);
        LinearLayout c1 = Theme.card(a, col);
        c1.addView(Theme.label(a, "Blood oxygen (SpO2)", 15, Theme.TEXT, true));
        if (o2.v.length == 0) {
            c1.addView(Theme.label(a, "No readings in this range. They appear after a sync if the band has "
                    + "recorded them.", 12, Theme.MUTED, false));
        } else {
            int last = o2.v[o2.v.length - 1];
            c1.addView(Theme.label(a, last + "%", 26, last < 90 ? Theme.BAD : Theme.TEXT, true));
            c1.addView(Theme.label(a, "latest, " + when.format(new Date(o2.t[o2.t.length - 1])) + "   lowest "
                    + Aggregates.lowest(o2.v) + "%   average " + Aggregates.average(o2.v) + "%", 12, Theme.MUTED, false));
        }
        LineChartView lc1 = new LineChartView(a);
        lc1.setScale(2f, 10f, 0);
        lc1.set(Aggregates.bucket(o2.t, o2.v, from, to, bucket), fmt, "%");
        lc1.setReference(95, 100, "typical 95-100");
        c1.addView(lc1, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        c1.addView(Theme.label(a, "Green is the usual range for healthy adults at rest. Wrist sensors are less "
                + "accurate than a fingertip oximeter, and single low readings are often movement.", 11, Theme.MUTED,
                false));

        // ---- skin temperature ----
        Store.Series tp = s.pairs("temp", "c10", from, to);
        float[] tf = new float[tp.v.length];
        for (int i = 0; i < tf.length; i++) tf[i] = tp.v[i] / 10f;
        LinearLayout c2 = Theme.card(a, col);
        c2.addView(Theme.label(a, "Skin temperature", 15, Theme.TEXT, true));
        if (tf.length == 0) {
            c2.addView(Theme.label(a, "No readings in this range. Live relay and sync both add them.", 12,
                    Theme.MUTED, false));
        } else {
            c2.addView(Theme.label(a, String.format(Locale.US, "%.1f °C", tf[tf.length - 1]), 26, Theme.TEXT, true));
            c2.addView(Theme.label(a, "latest, " + when.format(new Date(tp.t[tp.t.length - 1])), 12, Theme.MUTED,
                    false));
        }
        LineChartView lc2 = new LineChartView(a);
        lc2.setScale(1f, 4f, 1);
        lc2.set(Aggregates.bucket(tp.t, tf, from, to, bucket), fmt, "°C");
        c2.addView(lc2, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        c2.addView(Theme.label(a, "No range is shaded: wrist skin temperature follows the room and your activity "
                + "and is not body temperature, so there is no healthy range to compare against. A drop below "
                + "34 °C is what this app reads as the band being off your wrist.", 11, Theme.MUTED, false));

        // ---- HRV and the band's estimates ----
        List<long[]> tests = s.hrvTests(from, to);
        LinearLayout c3 = Theme.card(a, col);
        c3.addView(Theme.label(a, "HRV and stress", 15, Theme.TEXT, true));
        if (tests.isEmpty()) {
            c3.addView(Theme.label(a, "No tests in this range.", 12, Theme.MUTED, false));
        }
        long[] ts = new long[tests.size()];
        float[] hv = new float[tests.size()];
        for (int i = 0; i < ts.length; i++) {
            ts[i] = tests.get(i)[0];
            hv[i] = tests.get(i)[1];
        }
        LineChartView lc3 = new LineChartView(a);
        lc3.setScale(5f, 20f, 0);
        lc3.set(Aggregates.bucket(ts, hv, from, to, bucket), fmt, "");
        c3.addView(lc3, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        c3.addView(Theme.label(a, "HRV is the band's own score and its scale is not documented, so no range is "
                + "shaded. Compare it with your own baseline over weeks, not with other people.", 11, Theme.MUTED,
                false));

        if (!tests.isEmpty()) {
            long[] t = tests.get(tests.size() - 1);
            LinearLayout c4 = Theme.card(a, col);
            c4.addView(Theme.label(a, "Latest test", 15, Theme.TEXT, true));
            c4.addView(Theme.label(a, when.format(new Date(t[0])), 12, Theme.MUTED, false));
            c4.addView(Theme.label(a, "HRV " + t[1] + "   stress " + t[2] + "   vascular age " + t[3]
                    + "   heart rate " + t[6], 14, Theme.TEXT, false));
            if (t[4] > 0 && t[5] > 0) {
                c4.addView(Theme.label(a, "Estimated blood pressure " + t[4] + "/" + t[5], 14, Theme.TEXT, false));
            }
            c4.addView(Theme.label(a, "These are estimates from the band's optical sensor. Blood pressure and "
                    + "vascular age from a wrist band are not medical measurements: do not use them to make health "
                    + "decisions. For reference, a healthy adult reading is usually below 120/80 when measured with "
                    + "a cuff.", 11, Theme.MUTED, false));
        }
    }

    private Button rangeButton(final int days) {
        Button b = Theme.pill(a, days + " days", range == days);
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                range = days;
                refresh();
            }
        });
        return b;
    }
}
