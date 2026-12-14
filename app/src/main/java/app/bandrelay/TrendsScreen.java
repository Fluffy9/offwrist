package app.bandrelay;

import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

final class TrendsScreen extends Screen {
    private int range = 7;

    TrendsScreen(MainActivity a) {
        super(a);
    }

    @Override void refresh() {
        col.removeAllViews();
        Store s = a.store();
        title("Trends");

        LinearLayout pills = new LinearLayout(a);
        pills.setOrientation(LinearLayout.HORIZONTAL);
        pills.addView(rangeButton(7), Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, Theme.dp(a, 42), 0, 0, 8, 0));
        pills.addView(rangeButton(30), Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, Theme.dp(a, 42), 0, 0, 0, 0));
        col.addView(pills, Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                16, 4, 16, 4));

        long today = Aggregates.dayStart(System.currentTimeMillis());
        long tomorrow = Aggregates.addDays(today, 1);
        long from = Aggregates.addDays(today, -(range - 1));

        // steps
        List<Parsers.DayTotal> days = s.days(from, tomorrow);
        Map<Long, Parsers.DayTotal> byDay = new HashMap<Long, Parsers.DayTotal>();
        int goal = 0;
        long total = 0;
        int withData = 0;
        for (Parsers.DayTotal d : days) {
            byDay.put(d.dayStart, d);
            if (d.goal > 0) goal = d.goal;
            if (d.steps > 0) {
                total += d.steps;
                withData++;
            }
        }
        float[] v = new float[range];
        String[] labels = new String[range];
        String[] details = new String[range];
        SimpleDateFormat lf = new SimpleDateFormat(range <= 7 ? "EEE" : "d", Locale.getDefault());
        SimpleDateFormat df = new SimpleDateFormat("EEE d MMM", Locale.getDefault());
        long t = from;
        for (int i = 0; i < range; i++) {
            Parsers.DayTotal d = byDay.get(t);
            v[i] = d == null ? 0 : d.steps;
            labels[i] = lf.format(new Date(t));
            details[i] = df.format(new Date(t)) + ": " + (d == null ? "no data" : num(d.steps) + " steps");
            t = Aggregates.addDays(t, 1);
        }
        LinearLayout stepsCard = Theme.card(a, col);
        stepsCard.addView(Theme.label(a, "Steps per day", 15, Theme.TEXT, true));
        stepsCard.addView(Theme.label(a, withData == 0 ? "No data in this range" : "Average " + num(total / withData)
                + " a day" + (goal > 0 ? "   (goal " + num(goal) + ")" : ""), 12, Theme.MUTED, false));
        BarChartView bars = new BarChartView(a);
        bars.set(v, labels, details, goal);
        bars.setReference(7000, 10000, "typical 7k-10k");
        stepsCard.addView(bars, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        String[] names = {"Distance per day", "Calories per day", "Active minutes per day"};
        String[] units = {" km", " kcal", " min"};
        for (int k = 0; k < 3; k++) {
            float[] w = new float[range];
            String[] wd = new String[range];
            long tt = from;
            for (int i = 0; i < range; i++) {
                Parsers.DayTotal d = byDay.get(tt);
                w[i] = d == null ? 0 : (float) (k == 0 ? d.distance : k == 1 ? d.calories : d.activeMinutes);
                wd[i] = df.format(new Date(tt)) + ": " + (d == null ? "no data"
                        : String.format(Locale.US, k == 0 ? "%.2f" : "%.0f", w[i]) + units[k]);
                tt = Aggregates.addDays(tt, 1);
            }
            LinearLayout cc = Theme.card(a, col);
            cc.addView(Theme.label(a, names[k], 15, Theme.TEXT, true));
            BarChartView bc = new BarChartView(a);
            bc.set(w, labels, wd, 0);
            if (k == 2) bc.setReference(21, 60, "guideline 21+");
            cc.addView(bc, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT));
            if (k == 2) {
                cc.addView(Theme.label(a, "About 150 minutes a week of moderate activity is the usual adult "
                        + "guideline. Distance and calories have no ideal: they follow your steps and the profile "
                        + "stored in the band.", 11, Theme.MUTED, false));
            }
        }

        // heart rate
        Store.Series hr = s.hr(from, tomorrow);
        LinearLayout hrCard = Theme.card(a, col);
        hrCard.addView(Theme.label(a, "Heart rate by day", 15, Theme.TEXT, true));
        int lo = Aggregates.lowest(hr.v), avg = Aggregates.average(hr.v);
        hrCard.addView(Theme.label(a, hr.v.length == 0 ? "No data in this range"
                : "Lowest " + lo + " bpm   average " + avg + " bpm", 12, Theme.MUTED, false));
        LineChartView line = new LineChartView(a);
        line.set(Aggregates.bucket(hr.t, hr.v, from, tomorrow, 24L * 3600_000L), "d MMM", "bpm");
        line.setReference(60, 100, "typical resting 60-100");
        hrCard.addView(line, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        hrCard.addView(Theme.label(a, "Daily average with min-max shading. Green is the typical adult resting range, for comparison "
                + "only: your daily values include activity, and your own normal can differ.",
                11, Theme.MUTED, false));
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
