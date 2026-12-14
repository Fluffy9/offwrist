package app.bandrelay;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.View;

/**
 * Draws a sleep session as a strip of raw band values, one slice per sample.
 * The band's per-sample codes are not decoded here (the vendor has not
 * documented them in the SDK files this app was built from), so shading only
 * shows that the value changed, not what stage it was.
 */
final class SleepStripView extends View {
    private int[] values = new int[0];
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);

    SleepStripView(Context c) {
        super(c);
    }

    void set(int[] values) {
        this.values = values;
        invalidate();
    }

    @Override protected void onMeasure(int w, int h) {
        int height = Math.round(34 * getResources().getDisplayMetrics().density);
        setMeasuredDimension(resolveSize(getSuggestedMinimumWidth(), w), height);
    }

    @Override protected void onDraw(Canvas canvas) {
        float d = getResources().getDisplayMetrics().density;
        p.setColor(Theme.CARD2);
        canvas.drawRoundRect(new RectF(0, 0, getWidth(), getHeight()), 8 * d, 8 * d, p);
        int n = values.length;
        if (n == 0) return;
        int max = 1;
        for (int v : values) max = Math.max(max, v);
        float w = (float) getWidth() / n;
        for (int i = 0; i < n; i++) {
            if (values[i] <= 0) continue;
            int alpha = 70 + (int) (185f * values[i] / max);
            p.setColor((alpha << 24) | 0x00B9A4FF);
            canvas.drawRect(i * w, 4 * d, (i + 1) * w + 0.5f, getHeight() - 4 * d, p);
        }
    }
}
