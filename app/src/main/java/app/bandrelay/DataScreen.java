package app.bandrelay;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.text.InputType;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.Toast;

final class DataScreen extends Screen {
    DataScreen(MainActivity a) {
        super(a);
    }

    @Override void refresh() {
        col.removeAllViews();
        title("Your data");
        long[] c = a.store().counts();

        LinearLayout stored = Theme.card(a, col);
        stored.addView(Theme.label(a, "Stored on this phone", 15, Theme.TEXT, true));
        stored.addView(Theme.label(a, num(c[0]) + " heart rate samples\n" + num(c[1]) + " days of activity\n"
                + num(c[2]) + " sleep sessions\n" + num(c[3]) + " blood oxygen readings\n"
                + num(c[4]) + " skin temperature readings\n" + num(c[5]) + " HRV tests", 14, Theme.TEXT, false));
        stored.addView(Theme.label(a, "Saved in this app's private storage. The app has no account, no cloud "
                + "sync and no analytics, and Android backup is switched off for it. The file is not encrypted by "
                + "the app itself; it relies on your phone's storage encryption and screen lock.", 12, Theme.MUTED,
                false));

        button("Export as CSV...", false, Theme.TEXT, new View.OnClickListener() {
            @Override public void onClick(View v) {
                a.exportCsv();
            }
        });

        // ---- your server ----
        LinearLayout srv = Theme.card(a, col);
        srv.addView(Theme.label(a, "Your server", 15, Theme.TEXT, true));
        srv.addView(Theme.label(a, "Used for backups and the optional debug log. HTTPS only; the token must match "
                + "the one your server was started with.", 12, Theme.MUTED, false));
        final EditText host = field("Host, e.g. health.example.com", a.serverHost(),
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        final EditText token = field("Token", a.serverToken(),
                InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        srv.addView(host);
        srv.addView(token);
        Button save = Theme.pill(a, "Save server settings", false);
        save.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                String err = a.saveServer(host.getText().toString().trim(), token.getText().toString().trim());
                Toast.makeText(a, err == null ? "Saved" : err, Toast.LENGTH_LONG).show();
            }
        });
        srv.addView(save, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 8, 0, 0));

        // ---- backup ----
        LinearLayout bk = Theme.card(a, col);
        bk.addView(Theme.label(a, "Backup and restore", 15, Theme.TEXT, true));
        bk.addView(Theme.label(a, "Your history is encrypted on this phone with a passphrase you choose before it "
                + "is uploaded, so the server only holds data it cannot read. The passphrase is not stored: if you "
                + "forget it, the backup cannot be recovered. Restoring merges into what is on the phone.", 12,
                Theme.MUTED, false));
        if (!a.backupStatus.isEmpty()) {
            bk.addView(Theme.label(a, a.backupStatus, 13, Theme.TEXT, false));
        }
        Button up = Theme.pill(a, "Back up now", true);
        up.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                askPassphrase(true);
            }
        });
        bk.addView(up, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 8, 0, 0));
        Button down = Theme.pill(a, "Restore from server", false);
        down.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                askPassphrase(false);
            }
        });
        bk.addView(down, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 6, 0, 0));
        Button check = Theme.pill(a, "Check newest backup on server", false);
        check.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                a.checkServerBackup();
            }
        });
        bk.addView(check, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 6, 0, 0));

        // ---- debug log ----
        LinearLayout dbg = Theme.card(a, col);
        dbg.addView(Theme.label(a, "Debug log", 15, Theme.TEXT, true));
        dbg.addView(Theme.label(a, "Sends app events and crash traces to your server. With raw data on it also "
                + "sends band packets and readings, which is health data. Uses the server settings above.", 12,
                Theme.MUTED, false));
        Button toggle = Theme.pill(a, a.debugOn() ? "Turn debug log off" : "Turn debug log on", !a.debugOn());
        toggle.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                String err = a.setDebugEnabled(!a.debugOn());
                if (err != null) Toast.makeText(a, err, Toast.LENGTH_LONG).show();
                refresh();
            }
        });
        dbg.addView(toggle, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 8, 0, 0));
        if (a.debugOn()) {
            Button rawBtn = Theme.pill(a, a.rawOn() ? "Raw band data: ON (health data)" : "Raw band data: off", false);
            if (a.rawOn()) rawBtn.setTextColor(Theme.WARN);
            rawBtn.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) {
                    a.setRaw(!a.rawOn());
                    refresh();
                }
            });
            dbg.addView(rawBtn, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 6, 0, 0));
            Button test = Theme.pill(a, "Send test line", false);
            test.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) {
                    CrashLog.event("test line from the Data tab");
                }
            });
            dbg.addView(test, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 46), 0, 6, 0, 0));
        }

        // ---- housekeeping ----
        button("Forget saved band", false, Theme.TEXT, new View.OnClickListener() {
            @Override public void onClick(View v) {
                a.forgetBand();
                refresh();
            }
        });
        button("Erase all history on this phone", false, Theme.BAD, new View.OnClickListener() {
            @Override public void onClick(View v) {
                new AlertDialog.Builder(a)
                        .setTitle("Erase all history?")
                        .setMessage("This deletes the heart rate, steps, sleep and battery history saved by this "
                                + "app on this phone. It cannot be undone. Backups on your server are not touched, "
                                + "and the band keeps its own copy until it overwrites it.")
                        .setPositiveButton("Erase", new DialogInterface.OnClickListener() {
                            @Override public void onClick(DialogInterface d, int w) {
                                a.store().eraseAll();
                                refresh();
                            }
                        })
                        .setNegativeButton("Cancel", null)
                        .show();
            }
        });
        note("The app never deletes anything on the band.");
    }

    private void button(String text, boolean filled, int textColor, View.OnClickListener l) {
        Button b = Theme.pill(a, text, filled);
        b.setTextColor(textColor);
        b.setOnClickListener(l);
        col.addView(b, Theme.lp(a, ViewGroup.LayoutParams.MATCH_PARENT, Theme.dp(a, 48), 16, 4, 16, 4));
    }

    private void askPassphrase(final boolean backup) {
        LinearLayout box = new LinearLayout(a);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(Theme.dp(a, 20), Theme.dp(a, 8), Theme.dp(a, 20), 0);
        final EditText p1 = field("Passphrase", "", InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        final EditText p2 = field("Repeat passphrase", "", InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        box.addView(p1);
        if (backup) box.addView(p2);
        new AlertDialog.Builder(a)
                .setTitle(backup ? "Choose a backup passphrase" : "Backup passphrase")
                .setMessage(backup ? "At least 8 characters. There is no way to recover it if forgotten." : null)
                .setView(box)
                .setPositiveButton(backup ? "Back up" : "Restore", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) {
                        String a1 = p1.getText().toString();
                        if (backup && (a1.length() < 8 || !a1.equals(p2.getText().toString()))) {
                            Toast.makeText(a, "Passphrases must match and be at least 8 characters",
                                    Toast.LENGTH_LONG).show();
                            return;
                        }
                        if (backup) a.backupToServer(a1.toCharArray());
                        else a.restoreFromServer(a1.toCharArray());
                    }
                })
                .setNegativeButton("Cancel", null)
                .show();
    }

    private EditText field(String hint, String value, int type) {
        EditText e = new EditText(a);
        e.setHint(hint);
        e.setText(value);
        e.setSingleLine(true);
        e.setInputType(type);
        e.setTextColor(Theme.TEXT);
        e.setHintTextColor(Theme.MUTED);
        return e;
    }
}
