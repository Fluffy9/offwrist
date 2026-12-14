package app.bandrelay;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.View;

/** Progress ring with a big number and a caption in the middle. */
final class RingView extends View {
    private float progress;
    private String big = "--";
    private String small = "";
    private final Paint track = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint arc = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint bigP = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint smallP = new Paint(Paint.ANTI_ALIAS_FLAG);

    RingView(Context c) {
        super(c);
        float d = c.getResources().getDisplayMetrics().density;
        track.setStyle(Paint.Style.STROKE);
        track.setStrokeWidth(12 * d);
        track.setColor(Theme.CARD2);
        arc.setStyle(Paint.Style.STROKE);
        arc.setStrokeWidth(12 * d);
        arc.setStrokeCap(Paint.Cap.ROUND);
        arc.setColor(Theme.ACCENT);
        bigP.setColor(Theme.TEXT);
        bigP.setTextSize(30 * d);
        bigP.setTypeface(Typeface.DEFAULT_BOLD);
        bigP.setTextAlign(Paint.Align.CENTER);
        smallP.setColor(Theme.MUTED);
        smallP.setTextSize(12 * d);
        smallP.setTextAlign(Paint.Align.CENTER);
    }

    void set(float progress, String big, String small) {
        this.progress = Math.max(0, Math.min(1, progress));
        this.big = big;
        this.small = small;
        invalidate();
    }

    @Override protected void onMeasure(int w, int h) {
        int s = Math.round(150 * getResources().getDisplayMetrics().density);
        setMeasuredDimension(s, s);
    }

    @Override protected void onDraw(Canvas canvas) {
        float d = getResources().getDisplayMetrics().density;
        float pad = 10 * d;
        RectF r = new RectF(pad, pad, getWidth() - pad, getHeight() - pad);
        canvas.drawArc(r, 0, 360, false, track);
        if (progress > 0) canvas.drawArc(r, -90, 360 * progress, false, arc);
        canvas.drawText(big, getWidth() / 2f, getHeight() / 2f + 6 * d, bigP);
        canvas.drawText(small, getWidth() / 2f, getHeight() / 2f + 26 * d, smallP);
    }
}
