package app.bandrelay;

import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Live view and the optional gateway relay. Views are built once and updated
 * in place, so text being typed is not lost when other screens refresh.
 */
final class RelayScreen extends Screen {
    final TextView hrView, bandView, gatewayView, detailView;
    final EditText hostEdit, portEdit, keyEdit;
    final Button connectBtn, recordBtn;

    RelayScreen(final MainActivity a) {
        super(a);
        title("Live relay");
        note("Stream readings as they happen. Optionally send them, signed, to a device on your own network "
                + "(for example the QNX monitor). Nothing goes to the internet.");

        LinearLayout live = Theme.card(a, col);
        hrView = Theme.label(a, "-- bpm", 44, Theme.TEXT, true);
        hrView.setGravity(Gravity.CENTER);
        live.addView(hrView);
        bandView = Theme.label(a, "Band: not connected", 14, Theme.MUTED, false);
        gatewayView = Theme.label(a, "Gateway: not in use", 14, Theme.MUTED, false);
        detailView = Theme.label(a, "", 12, Theme.MUTED, false);
        live.addView(bandView);
        live.addView(gatewayView);
        live.addView(detailView);

        LinearLayout cfg = Theme.card(a, col);
        cfg.addView(Theme.label(a, "Gateway (local network only)", 15, Theme.TEXT, true));
        cfg.addView(Theme.label(a, "Leave the address empty to only show and record.", 12, Theme.MUTED, false));
        hostEdit = edit(a, "Gateway IP, e.g. 192.168.1.50", a.pref("host"),
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        portEdit = edit(a, "Port", a.prefOr("port", "9000"), InputType.TYPE_CLASS_NUMBER);
        keyEdit = edit(a, "Shared key (signs every reading)", a.pref("key"),
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        cfg.addView(hostEdit);
        cfg.addView(portEdit);
        cfg.addView(keyEdit);

        connectBtn = Theme.pill(a, "Start live relay", true);
        connectBtn.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                a.toggleLive();
            }
        });
        recordBtn = Theme.pill(a, "Record to file...", false);
        recordBtn.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                a.toggleRecording();
            }
        });
        col.addView(connectBtn, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 48), 16, 8, 16, 4));
        col.addView(recordBtn, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 48), 16, 4, 16, 4));
    }

    private static EditText edit(MainActivity a, String hint, String value, int type) {
        EditText e = new EditText(a);
        e.setHint(hint);
        e.setText(value);
        e.setSingleLine(true);
        e.setInputType(type);
        e.setTextColor(Theme.TEXT);
        e.setHintTextColor(Theme.MUTED);
        return e;
    }

    @Override void refresh() {
        a.refreshRelay();
    }
}
