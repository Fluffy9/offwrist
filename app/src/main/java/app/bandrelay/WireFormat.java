package app.bandrelay;

import java.nio.charset.StandardCharsets;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/**
 * Builds the text frames sent to the gateway and written to recordings.
 *
 * Frame (one line, UTF-8, terminated by '\n'):
 *   QB1,<session>,<seq>,<epoch_ms>,<kind>,<a>,<b>,<c>,<hmac>
 *
 * <hmac> is lowercase hex HMAC-SHA256 over every byte of the line before the
 * final comma, i.e. "QB1,...,<c>". Pure Java (no Android classes) so it can be
 * tested on a desktop JVM. See docs/WIRE_FORMAT.md.
 */
public final class WireFormat {
    public static final String VERSION = "QB1";
    public static final String KIND_READING = "RT"; // a=heart rate, b=steps, c=temperature
    public static final String KIND_LINK = "LK";    // a=1 band link up / 0 down

    private WireFormat() {}

    public static String hmacHex(byte[] key, String payload) {
        try {
            Mac mac = Mac.getInstance("HmacSHA256");
            mac.init(new SecretKeySpec(key, "HmacSHA256"));
            return hex(mac.doFinal(payload.getBytes(StandardCharsets.UTF_8)));
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
    }

    /** Returns the complete line including the trailing newline. */
    public static String frame(byte[] key, String session, long seq, long epochMs,
                               String kind, String a, String b, String c) {
        String payload = VERSION + "," + clean(session) + "," + seq + "," + epochMs + ","
                + clean(kind) + "," + clean(a) + "," + clean(b) + "," + clean(c);
        return payload + "," + hmacHex(key, payload) + "\n";
    }

    /** Fields may not contain separators or odd characters; "-" stands for "absent". */
    static String clean(String s) {
        if (s == null || s.isEmpty()) return "-";
        StringBuilder sb = new StringBuilder(s.length());
        for (int i = 0; i < s.length() && i < 24; i++) {
            char ch = s.charAt(i);
            boolean ok = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z')
                    || (ch >= 'a' && ch <= 'z') || ch == '.' || ch == '-' || ch == '_' || ch == '+';
            sb.append(ok ? ch : '_');
        }
        return sb.toString();
    }

    static String hex(byte[] bytes) {
        char[] digits = "0123456789abcdef".toCharArray();
        char[] out = new char[bytes.length * 2];
        for (int i = 0; i < bytes.length; i++) {
            out[i * 2] = digits[(bytes[i] >> 4) & 0xF];
            out[i * 2 + 1] = digits[bytes[i] & 0xF];
        }
        return new String(out);
    }
}
