package app.bandrelay;

import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** One tab of the app: a scrolling column of cards. */
abstract class Screen {
    final MainActivity a;
    final ScrollView view;
    final LinearLayout col;

    Screen(MainActivity a) {
        this.a = a;
        view = new ScrollView(a);
        view.setFillViewport(true);
        view.setBackgroundColor(Theme.BG);
        col = new LinearLayout(a);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(0, Theme.dp(a, 12), 0, Theme.dp(a, 24));
        view.addView(col, new ScrollView.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    /** Rebuilds the content from current data. Called when the tab is shown and after syncs. */
    abstract void refresh();

    TextView title(String s) {
        TextView t = Theme.label(a, s, 28, Theme.TEXT, true);
        col.addView(t, Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                20, 8, 20, 4));
        return t;
    }

    TextView note(String s) {
        TextView t = Theme.label(a, s, 13, Theme.MUTED, false);
        col.addView(t, Theme.lp(a, ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                20, 4, 20, 4));
        return t;
    }

    static String num(long v) {
        return String.format(java.util.Locale.getDefault(), "%,d", v);
    }
}
