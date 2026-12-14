package app.bandrelay;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

/** Bar chart with optional goal line. Tap a bar to read it. */
final class BarChartView extends View {
    private float[] values = new float[0];
    private String[] labels = new String[0];
    private String[] details = new String[0];
    private float goal;
    private int selected = -1;
    private float refLo = Float.NaN, refHi = Float.NaN;
    private String refLabel = "";
    private final Paint refFill = new Paint(Paint.ANTI_ALIAS_FLAG);

    private final Paint bar = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint goalLine = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint grid = new Paint(Paint.ANTI_ALIAS_FLAG);

    BarChartView(Context c) {
        super(c);
        float d = c.getResources().getDisplayMetrics().density;
        bar.setColor(Theme.ACCENT);
        text.setColor(Theme.MUTED);
        text.setTextSize(11 * d);
        goalLine.setColor(Theme.PINK);
        goalLine.setStyle(Paint.Style.STROKE);
        goalLine.setStrokeWidth(1.5f * d);
        goalLine.setPathEffect(new DashPathEffect(new float[]{6 * d, 4 * d}, 0));
        grid.setColor(0x22FFFFFF);
        grid.setStrokeWidth(d);
        refFill.setColor(0x2236C98A);
    }

    /** Shades a typical range behind the bars for comparison. */
    void setReference(float lo, float hi, String label) {
        refLo = lo;
        refHi = hi;
        refLabel = label;
        invalidate();
    }

    /** @param goal 0 for none */
    void set(float[] values, String[] labels, String[] details, float goal) {
        this.values = values;
        this.labels = labels;
        this.details = details;
        this.goal = goal;
        this.selected = -1;
        invalidate();
    }

    @Override protected void onMeasure(int w, int h) {
        int height = Math.round(180 * getResources().getDisplayMetrics().density);
        setMeasuredDimension(resolveSize(getSuggestedMinimumWidth(), w), height);
    }

    @Override protected void onDraw(Canvas canvas) {
        float d = getResources().getDisplayMetrics().density;
        float left = 6 * d, right = getWidth() - 6 * d, top = 18 * d, bottom = getHeight() - 22 * d;
        float max = goal;
        boolean any = false;
        for (float v : values) {
            max = Math.max(max, v);
            if (v > 0) any = true;
        }
        if (values.length == 0 || !any) {
            text.setTextAlign(Paint.Align.CENTER);
            canvas.drawText("No data yet", getWidth() / 2f, getHeight() / 2f, text);
            text.setTextAlign(Paint.Align.LEFT);
            return;
        }
        if (!Float.isNaN(refHi)) max = Math.max(max, refHi);
        max *= 1.1f;
        if (!Float.isNaN(refLo)) {
            float yTop = bottom - (bottom - top) * refHi / max, yBot = bottom - (bottom - top) * refLo / max;
            canvas.drawRect(left, yTop, right, yBot, refFill);
            Paint rp = new Paint(text);
            rp.setColor(0xFF6EE7A8);
            rp.setTextSize(10 * d);
            canvas.drawText(refLabel, left + 4 * d, yTop + 12 * d, rp);
        }
        canvas.drawLine(left, bottom, right, bottom, grid);
        int n = values.length;
        float slot = (right - left) / n;
        float bw = Math.max(2 * d, slot * 0.62f);
        int stride = Math.max(1, (int) Math.ceil(n / 6.0));
        text.setTextAlign(Paint.Align.CENTER);
        for (int i = 0; i < n; i++) {
            float cx = left + (i + 0.5f) * slot;
            float h = (bottom - top) * values[i] / max;
            bar.setColor(i == selected ? Theme.PINK : Theme.ACCENT);
            if (values[i] > 0) {
                canvas.drawRoundRect(new RectF(cx - bw / 2, bottom - h, cx + bw / 2, bottom), 3 * d, 3 * d, bar);
            }
            if (i % stride == 0 && i < labels.length) canvas.drawText(labels[i], cx, getHeight() - 5 * d, text);
        }
        text.setTextAlign(Paint.Align.LEFT);
        if (goal > 0) {
            float gy = bottom - (bottom - top) * goal / max;
            canvas.drawLine(left, gy, right, gy, goalLine);
        }
        if (selected >= 0 && selected < details.length) {
            Paint tp = new Paint(text);
            tp.setColor(Theme.TEXT);
            tp.setTextAlign(Paint.Align.RIGHT);
            canvas.drawText(details[selected], right, 11 * d, tp);
        }
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (values.length == 0 || e.getAction() != MotionEvent.ACTION_DOWN) return true;
        float d = getResources().getDisplayMetrics().density;
        float left = 6 * d, right = getWidth() - 6 * d;
        int idx = (int) ((e.getX() - left) / ((right - left) / values.length));
        selected = idx >= 0 && idx < values.length ? idx : -1;
        invalidate();
        return true;
    }
}
