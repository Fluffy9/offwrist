package app.bandrelay;

/**
 * Code-enforced "local network only" rule for the gateway address.
 *
 * Only literal IPv4 addresses in private, loopback or link-local ranges are
 * accepted. Host names are refused so the app never performs a DNS lookup,
 * and public addresses are refused so readings cannot be pointed at the
 * internet by a typo. Pure Java so it can be tested on a desktop JVM.
 */
public final class LanGuard {
    private LanGuard() {}

    /** @return null if the host is allowed, otherwise a short reason. */
    public static String check(String host) {
        if (host == null) return "Enter the gateway IP address";
        String h = host.trim();
        String[] parts = h.split("\\.", -1);
        if (parts.length != 4) return "Use a numeric IPv4 address (host names are not allowed)";
        int[] o = new int[4];
        for (int i = 0; i < 4; i++) {
            String p = parts[i];
            if (p.isEmpty() || p.length() > 3) return "Not a valid IPv4 address";
            for (int k = 0; k < p.length(); k++) {
                if (p.charAt(k) < '0' || p.charAt(k) > '9') return "Not a valid IPv4 address";
            }
            o[i] = Integer.parseInt(p);
            if (o[i] > 255) return "Not a valid IPv4 address";
        }
        boolean allowed = o[0] == 10
                || (o[0] == 172 && o[1] >= 16 && o[1] <= 31)
                || (o[0] == 192 && o[1] == 168)
                || o[0] == 127
                || (o[0] == 169 && o[1] == 254);
        return allowed ? null : "Refused: only local-network addresses are allowed";
    }

    public static String checkPort(String port) {
        try {
            int p = Integer.parseInt(port.trim());
            return (p >= 1 && p <= 65535) ? null : "Port must be 1-65535";
        } catch (Exception e) {
            return "Port must be a number";
        }
    }
}
