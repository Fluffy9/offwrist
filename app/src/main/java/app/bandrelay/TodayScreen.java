package app.bandrelay;

import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

final class TodayScreen extends Screen {
    TodayScreen(MainActivity a) {
        super(a);
    }

    @Override void refresh() {
        col.removeAllViews();
        Store s = a.store();
        long now = System.currentTimeMillis();
        long today = Aggregates.dayStart(now);
        long tomorrow = Aggregates.addDays(today, 1);

        title("Today");
        note(new SimpleDateFormat("EEEE, d MMMM", Locale.getDefault()).format(new Date(now)));

        // sync card
        LinearLayout sync = Theme.card(a, col);
        TextView status = Theme.label(a, a.syncText(), 13, Theme.MUTED, false);
        sync.addView(status);
        Button b = Theme.pill(a, a.busy() ? "Working..." : "Sync from band", true);
        b.setEnabled(!a.busy());
        b.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                a.requestSync();
            }
        });
        sync.addView(b, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 10, 0, 0));

        // band status
        List<long[]> batt = s.battery(14);
        LinearLayout bandCard = Theme.card(a, col);
        bandCard.addView(Theme.label(a, "Band", 15, Theme.TEXT, true));
        if (batt.isEmpty()) {
            bandCard.addView(Theme.label(a, "Sync to read the battery level.", 13, Theme.MUTED, false));
        } else {
            long[] lastB = batt.get(batt.size() - 1);
            int pct = (int) lastB[1];
            bandCard.addView(Theme.label(a, "Battery " + pct + "%", 22, pct <= 15 ? Theme.BAD : Theme.TEXT, true));
            LinearLayout bar = new LinearLayout(a);
            bar.setBackground(Theme.round(Theme.CARD2, 4, a));
            View fill = new View(a);
            fill.setBackground(Theme.round(pct <= 15 ? Theme.BAD : Theme.GOOD, 4, a));
            bar.addView(fill, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, Math.max(pct, 1)));
            bar.addView(new View(a), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT,
                    Math.max(100 - pct, 0.001f)));
            bandCard.addView(bar, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 8), 0, 6, 0, 6));
            double days = Aggregates.batteryDaysLeft(batt);
            String est = days < 0 ? "" : String.format(Locale.US, "About %.1f days left at the recent rate.  ", days);
            String fw = a.pref("fw");
            bandCard.addView(Theme.label(a, est + (fw.isEmpty() ? "" : "Firmware " + fw + ".  ") + "Read "
                    + new SimpleDateFormat("EEE HH:mm", Locale.getDefault()).format(new Date(lastB[0])) + ".",
                    12, Theme.MUTED, false));
        }

        // steps ring + heart rate summary
        List<Parsers.DayTotal> days = s.days(today, tomorrow);
        int steps = days.isEmpty() ? -1 : days.get(0).steps;
        int goal = days.isEmpty() || days.get(0).goal <= 0 ? 8000 : days.get(0).goal;
        Store.Series hr = s.hr(today, tomorrow);

        LinearLayout row = Theme.card(a, col);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        RingView ring = new RingView(a);
        ring.set(steps < 0 ? 0 : (float) steps / goal, steps < 0 ? "--" : num(steps), "of " + num(goal) + " steps");
        row.addView(ring);
        LinearLayout right = new LinearLayout(a);
        right.setOrientation(LinearLayout.VERTICAL);
        right.setPadding(Theme.dp(a, 16), 0, 0, 0);
        row.addView(right, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        int last = s.latestHr();
        long lastTs = s.latestHrTs();
        right.addView(Theme.label(a, "Latest heart rate", 12, Theme.MUTED, false));
        right.addView(Theme.label(a, last > 0 ? last + " bpm" : "--", 26, Theme.TEXT, true));
        if (lastTs > 0) {
            right.addView(Theme.label(a, "at " + new SimpleDateFormat("EEE HH:mm", Locale.getDefault())
                    .format(new Date(lastTs)), 12, Theme.MUTED, false));
        }
        int lo = Aggregates.lowest(hr.v), avg = Aggregates.average(hr.v);
        right.addView(Theme.spacer(a, 8));
        right.addView(Theme.label(a, "Today: lowest " + (lo < 0 ? "--" : lo) + "  average "
                + (avg < 0 ? "--" : avg), 13, Theme.TEXT, false));

        // heart rate chart
        LinearLayout chartCard = Theme.card(a, col);
        chartCard.addView(Theme.label(a, "Heart rate today", 15, Theme.TEXT, true));
        LineChartView chart = new LineChartView(a);
        chart.set(Aggregates.bucket(hr.t, hr.v, today, tomorrow, 10 * 60_000L), "HH:mm", "bpm");
        chart.setReference(60, 100, "typical resting 60-100");
        chartCard.addView(chart, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        chartCard.addView(Theme.label(a, "10-minute averages; purple shading is your min-max, green is the typical adult resting range "
                + "for comparison (activity raises it). Not medical advice.", 11,
                Theme.MUTED, false));

        // activity totals vs. a general reference
        if (!days.isEmpty()) {
            Parsers.DayTotal d = days.get(0);
            LinearLayout act = Theme.card(a, col);
            act.addView(Theme.label(a, "Activity today", 15, Theme.TEXT, true));
            act.addView(Theme.label(a, String.format(Locale.US, "%.2f km     %d kcal     %d active min",
                    d.distance, Math.round(d.calories), d.activeMinutes), 16, Theme.TEXT, true));
            act.addView(Theme.label(a, "For comparison: 7,000-10,000 steps a day is the range linked with lower "
                    + "health risk, and about 21 active minutes a day (150 a week) is the common adult guideline. "
                    + "Calories are the band's total estimate and depend on the profile stored in it.", 11,
                    Theme.MUTED, false));
        }

        // last sleep
        List<Store.Sleep> sl = s.sleepSessions(1);
        LinearLayout sleepCard = Theme.card(a, col);
        sleepCard.addView(Theme.label(a, "Last sleep", 15, Theme.TEXT, true));
        if (sl.isEmpty()) {
            sleepCard.addView(Theme.label(a, "No sleep data yet. Wear the band overnight, then sync.", 13,
                    Theme.MUTED, false));
        } else {
            Store.Sleep z = sl.get(0);
            long minutes = (long) z.values.length * z.unit;
            sleepCard.addView(Theme.label(a, Aggregates.duration(minutes), 24, Theme.TEXT, true));
            sleepCard.addView(Theme.label(a, new SimpleDateFormat("EEE HH:mm", Locale.getDefault())
                    .format(new Date(z.start)) + " to " + new SimpleDateFormat("HH:mm", Locale.getDefault())
                    .format(new Date(z.start + minutes * 60_000L)), 12, Theme.MUTED, false));
            SleepStripView strip = new SleepStripView(a);
            strip.set(z.values);
            sleepCard.addView(strip, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT, 0, 8, 0, 0));
        }
    }
}
