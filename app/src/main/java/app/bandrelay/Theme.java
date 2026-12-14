package app.bandrelay;

import android.content.Context;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Colours and small view helpers. Dark lavender palette; nothing is loaded from the network. */
final class Theme {
    private Theme() {}

    static final int BG = 0xFF14101F;
    static final int CARD = 0xFF1F1830;
    static final int CARD2 = 0xFF2A2142;
    static final int ACCENT = 0xFFB9A4FF;
    static final int PINK = 0xFFFF8AD0;
    static final int TEXT = 0xFFF2EEFF;
    static final int MUTED = 0xFF9A90B8;
    static final int GOOD = 0xFF6EE7A8;
    static final int WARN = 0xFFFFB86B;
    static final int BAD = 0xFFFF6B7A;

    static int dp(Context c, float v) {
        return Math.round(v * c.getResources().getDisplayMetrics().density);
    }

    static TextView label(Context c, String s, float sp, int color, boolean bold) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setTextSize(sp);
        t.setTextColor(color);
        if (bold) t.setTypeface(Typeface.DEFAULT_BOLD);
        return t;
    }

    static GradientDrawable round(int color, float radiusDp, Context c) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(dp(c, radiusDp));
        return g;
    }

    static LinearLayout.LayoutParams lp(Context c, int w, int h, int l, int t, int r, int b) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(w, h);
        p.setMargins(dp(c, l), dp(c, t), dp(c, r), dp(c, b));
        return p;
    }

    /** A rounded vertical card, added to a parent with the standard spacing. */
    static LinearLayout card(Context c, LinearLayout parent) {
        LinearLayout card = new LinearLayout(c);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(round(CARD, 20, c));
        card.setPadding(dp(c, 16), dp(c, 14), dp(c, 16), dp(c, 14));
        parent.addView(card, lp(c, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                16, 6, 16, 6));
        return card;
    }

    static Button pill(Context c, String text, boolean filled) {
        Button b = new Button(c);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextColor(filled ? BG : TEXT);
        b.setBackground(round(filled ? ACCENT : CARD2, 24, c));
        b.setGravity(Gravity.CENTER);
        b.setPadding(dp(c, 18), 0, dp(c, 18), 0);
        return b;
    }

    static View spacer(Context c, int heightDp) {
        View v = new View(c);
        v.setLayoutParams(new LinearLayout.LayoutParams(1, dp(c, heightDp)));
        return v;
    }
}
