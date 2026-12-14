package app.bandrelay;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.MotionEvent;
import android.view.View;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Line chart with a min-max band per bucket. Gaps (buckets with no samples)
 * break the line instead of being interpolated, so missing data looks missing.
 * Tap to read a value.
 */
final class LineChartView extends View {
    private Aggregates.Buckets data;
    private String timeFormat = "HH:mm";
    private String unit = "bpm";
    private int selected = -1;
    private float step = 10f, minSpan = 40f;
    private int decimals = 0;
    private float refLo = Float.NaN, refHi = Float.NaN;
    private String refLabel = "";
    private final Paint refFill = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final Paint grid = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint band = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint dot = new Paint(Paint.ANTI_ALIAS_FLAG);

    LineChartView(Context c) {
        super(c);
        float d = c.getResources().getDisplayMetrics().density;
        grid.setColor(0x22FFFFFF);
        grid.setStrokeWidth(1 * d);
        text.setColor(Theme.MUTED);
        text.setTextSize(11 * d);
        line.setColor(Theme.ACCENT);
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeWidth(2.5f * d);
        line.setStrokeJoin(Paint.Join.ROUND);
        band.setColor(0x33B9A4FF);
        band.setStyle(Paint.Style.FILL);
        dot.setColor(Theme.ACCENT);
        refFill.setColor(0x2236C98A);
    }

    /** Y axis rounding step, smallest visible span, and label decimals (defaults suit heart rate). */
    void setScale(float step, float minSpan, int decimals) {
        this.step = step;
        this.minSpan = minSpan;
        this.decimals = decimals;
        invalidate();
    }

    private String fmt(float v) {
        return decimals == 0 ? String.valueOf(Math.round(v)) : String.format(Locale.US, "%." + decimals + "f", v);
    }

    /** Shades a typical range behind the data for comparison. */
    void setReference(float lo, float hi, String label) {
        refLo = lo;
        refHi = hi;
        refLabel = label;
        invalidate();
    }

    void set(Aggregates.Buckets d, String timeFormat, String unit) {
        this.data = d;
        this.timeFormat = timeFormat;
        this.unit = unit;
        this.selected = -1;
        invalidate();
    }

    @Override protected void onMeasure(int w, int h) {
        int height = Math.round(190 * getResources().getDisplayMetrics().density);
        setMeasuredDimension(resolveSize(getSuggestedMinimumWidth(), w), height);
    }

    private float lo, hi;

    private boolean computeRange() {
        lo = Float.MAX_VALUE;
        hi = -Float.MAX_VALUE;
        for (int i = 0; i < data.avg.length; i++) {
            if (Float.isNaN(data.avg[i])) continue;
            lo = Math.min(lo, data.min[i]);
            hi = Math.max(hi, data.max[i]);
        }
        if (lo > hi) return false;
        if (!Float.isNaN(refLo)) {
            lo = Math.min(lo, refLo);
            hi = Math.max(hi, refHi);
        }
        lo = (float) (Math.floor(lo / step) * step);
        hi = (float) (Math.ceil(hi / step) * step);
        if (hi - lo < minSpan) {
            float mid = (hi + lo) / 2;
            lo = mid - minSpan / 2;
            hi = mid + minSpan / 2;
        }
        return true;
    }

    @Override protected void onDraw(Canvas canvas) {
        float d = getResources().getDisplayMetrics().density;
        float left = 34 * d, right = getWidth() - 6 * d, top = 18 * d, bottom = getHeight() - 22 * d;
        if (data == null || !computeRange()) {
            text.setTextAlign(Paint.Align.CENTER);
            canvas.drawText("No data yet", getWidth() / 2f, getHeight() / 2f, text);
            text.setTextAlign(Paint.Align.LEFT);
            return;
        }
        // grid and y labels
        text.setTextAlign(Paint.Align.RIGHT);
        for (int i = 0; i <= 4; i++) {
            float v = lo + (hi - lo) * i / 4f;
            float y = bottom - (bottom - top) * i / 4f;
            canvas.drawLine(left, y, right, y, grid);
            canvas.drawText(fmt(v), left - 4 * d, y + 4 * d, text);
        }
        // x labels
        SimpleDateFormat f = new SimpleDateFormat(timeFormat, Locale.getDefault());
        int n = data.avg.length;
        long span = n * data.bucketMs;
        text.setTextAlign(Paint.Align.CENTER);
        for (int i = 0; i < 4; i++) {
            float fx = i / 4f;
            long t = data.from + (long) (span * fx);
            canvas.drawText(f.format(new Date(t)), left + (right - left) * fx + (i == 0 ? 14 * d : 0),
                    getHeight() - 5 * d, text);
        }
        text.setTextAlign(Paint.Align.LEFT);

        if (!Float.isNaN(refLo)) {
            float yTop = y(refHi, top, bottom), yBot = y(refLo, top, bottom);
            canvas.drawRect(left, yTop, right, yBot, refFill);
            Paint rp = new Paint(text);
            rp.setColor(0xFF6EE7A8);
            rp.setTextSize(10 * d);
            canvas.drawText(refLabel, left + 4 * d, yBot - 4 * d, rp);
        }
        float bw = (right - left) / n;
        // min-max band as bars per bucket, then the average line over contiguous runs
        for (int i = 0; i < n; i++) {
            if (Float.isNaN(data.avg[i])) continue;
            float x0 = left + i * bw, x1 = x0 + Math.max(bw, 1f);
            canvas.drawRect(x0, y(data.max[i], top, bottom), x1, y(data.min[i], top, bottom), band);
        }
        Path path = new Path();
        boolean open = false;
        int runLen = 0;
        float lastX = 0, lastY = 0;
        for (int i = 0; i <= n; i++) {
            boolean has = i < n && !Float.isNaN(data.avg[i]);
            if (has) {
                float x = left + (i + 0.5f) * bw, yy = y(data.avg[i], top, bottom);
                if (!open) {
                    path.moveTo(x, yy);
                    open = true;
                    runLen = 1;
                } else {
                    path.lineTo(x, yy);
                    runLen++;
                }
                lastX = x;
                lastY = yy;
            } else if (open) {
                if (runLen == 1) canvas.drawCircle(lastX, lastY, 2.5f * d, dot);
                open = false;
            }
        }
        canvas.drawPath(path, line);

        if (selected >= 0 && selected < n && !Float.isNaN(data.avg[selected])) {
            float x = left + (selected + 0.5f) * bw;
            canvas.drawLine(x, top, x, bottom, grid);
            canvas.drawCircle(x, y(data.avg[selected], top, bottom), 4 * d, dot);
            String s = f.format(new Date(data.mid[selected])) + "  " + fmt(data.avg[selected]) + " " + unit
                    + "  (" + fmt(data.min[selected]) + "-" + fmt(data.max[selected]) + ")";
            Paint tp = new Paint(text);
            tp.setColor(Theme.TEXT);
            tp.setTextAlign(Paint.Align.RIGHT);
            canvas.drawText(s, right, 11 * d, tp);
        }
    }

    private float y(float v, float top, float bottom) {
        return bottom - (v - lo) / (hi - lo) * (bottom - top);
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (data == null || e.getAction() != MotionEvent.ACTION_DOWN) return true;
        float d = getResources().getDisplayMetrics().density;
        float left = 34 * d, right = getWidth() - 6 * d;
        int n = data.avg.length;
        int idx = (int) ((e.getX() - left) / ((right - left) / n));
        selected = idx >= 0 && idx < n ? idx : -1;
        invalidate();
        return true;
    }
}
