package app.bandrelay;

import android.view.ViewGroup;
import android.widget.LinearLayout;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

final class SleepScreen extends Screen {
    SleepScreen(MainActivity a) {
        super(a);
    }

    @Override void refresh() {
        col.removeAllViews();
        title("Sleep");
        List<Store.Sleep> list = a.store().sleepSessions(14);
        if (list.isEmpty()) {
            LinearLayout c = Theme.card(a, col);
            c.addView(Theme.label(a, "No sleep data yet", 15, Theme.TEXT, true));
            c.addView(Theme.label(a, "Wear the band to bed, then tap Sync on the Today tab.", 13, Theme.MUTED, false));
        } else {
            int n = list.size();
            float[] v = new float[n];
            String[] labels = new String[n];
            String[] details = new String[n];
            SimpleDateFormat lf = new SimpleDateFormat("d", Locale.getDefault());
            SimpleDateFormat df = new SimpleDateFormat("EEE d MMM", Locale.getDefault());
            for (int i = 0; i < n; i++) {
                Store.Sleep z = list.get(n - 1 - i); // oldest first
                long minutes = (long) z.values.length * z.unit;
                v[i] = minutes / 60f;
                labels[i] = lf.format(new Date(z.start));
                details[i] = df.format(new Date(z.start)) + ": " + Aggregates.duration(minutes);
            }
            LinearLayout chart = Theme.card(a, col);
            chart.addView(Theme.label(a, "Hours recorded per night", 15, Theme.TEXT, true));
            BarChartView bars = new BarChartView(a);
            bars.set(v, labels, details, 0);
            bars.setReference(7, 9, "typical 7-9 h");
            chart.addView(bars, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT));

            SimpleDateFormat tf = new SimpleDateFormat("HH:mm", Locale.getDefault());
            for (int i = 0; i < Math.min(7, n); i++) {
                Store.Sleep z = list.get(i);
                long minutes = (long) z.values.length * z.unit;
                LinearLayout c = Theme.card(a, col);
                c.addView(Theme.label(a, df.format(new Date(z.start)) + "   " + Aggregates.duration(minutes),
                        15, Theme.TEXT, true));
                c.addView(Theme.label(a, tf.format(new Date(z.start)) + " to "
                        + tf.format(new Date(z.start + minutes * 60_000L)), 12, Theme.MUTED, false));
                SleepStripView strip = new SleepStripView(a);
                strip.set(z.values);
                c.addView(strip, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT, 0, 8, 0, 0));
            }
        }
        note("Durations are the time the band recorded, not a medical sleep measurement. The strip shows the "
                + "band's raw per-minute codes; the stage names behind those codes are not documented in the "
                + "vendor files, so this app does not label deep, light or awake.");
    }
}
