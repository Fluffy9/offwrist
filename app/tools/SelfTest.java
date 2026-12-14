import app.bandrelay.LanGuard;
import app.bandrelay.WireFormat;
import java.nio.charset.StandardCharsets;

/**
 * Desktop self-test for the pure-Java parts (no Android needed).
 *
 *   javac -d /tmp/st app/src/main/java/app/bandrelay/WireFormat.java \
 *         app/src/main/java/app/bandrelay/LanGuard.java tools/SelfTest.java
 *   java -cp /tmp/st SelfTest
 */
public class SelfTest {
    static int failures = 0;

    static void check(String name, boolean ok) {
        System.out.println((ok ? "PASS  " : "FAIL  ") + name);
        if (!ok) failures++;
    }

    public static void main(String[] args) {
        // RFC 4231 test case 2
        String mac = WireFormat.hmacHex("Jefe".getBytes(StandardCharsets.UTF_8), "what do ya want for nothing?");
        check("HMAC-SHA256 matches RFC 4231 vector",
                mac.equals("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));

        byte[] key = "demo-key".getBytes(StandardCharsets.UTF_8);
        String line = WireFormat.frame(key, "a1b2c3d4", 7, 1700000000123L, WireFormat.KIND_READING, "72", "193", "36.5");
        String[] f = line.trim().split(",", -1);
        check("frame has 9 comma-separated fields", f.length == 9);
        check("frame ends with newline", line.endsWith("\n"));
        check("frame starts with version", f[0].equals("QB1"));
        String payload = line.substring(0, line.lastIndexOf(','));
        check("frame HMAC verifies", WireFormat.hmacHex(key, payload).equals(f[8]));
        System.out.println("EXAMPLE_LINE " + line.trim());

        String bad = WireFormat.frame(key, "s,1", 1, 1L, "R\nT", "a,b", null, "");
        check("separators are scrubbed from fields", bad.trim().split(",", -1).length == 9 && bad.indexOf('\n') == bad.length() - 1);

        check("LAN: 192.168.1.50 allowed", LanGuard.check("192.168.1.50") == null);
        check("LAN: 10.0.0.2 allowed", LanGuard.check("10.0.0.2") == null);
        check("LAN: 172.16.5.5 allowed", LanGuard.check("172.16.5.5") == null);
        check("LAN: 172.31.255.255 allowed", LanGuard.check("172.31.255.255") == null);
        check("LAN: 127.0.0.1 allowed", LanGuard.check("127.0.0.1") == null);
        check("LAN: 169.254.1.1 allowed", LanGuard.check("169.254.1.1") == null);
        check("public 8.8.8.8 refused", LanGuard.check("8.8.8.8") != null);
        check("172.32.0.1 refused (outside private range)", LanGuard.check("172.32.0.1") != null);
        check("172.15.0.1 refused (outside private range)", LanGuard.check("172.15.0.1") != null);
        check("host name refused (no DNS)", LanGuard.check("example.com") != null);
        check("host name 'localhost' refused", LanGuard.check("localhost") != null);
        check("hex/octal tricks refused", LanGuard.check("0xC0.168.1.1") != null);
        check("300.1.1.1 refused", LanGuard.check("300.1.1.1") != null);
        check("short address refused", LanGuard.check("192.168.1") != null);
        check("empty refused", LanGuard.check("") != null);
        check("null refused", LanGuard.check(null) != null);
        check("port 9000 ok", LanGuard.checkPort("9000") == null);
        check("port 0 refused", LanGuard.checkPort("0") != null);
        check("port 70000 refused", LanGuard.checkPort("70000") != null);
        check("port 'abc' refused", LanGuard.checkPort("abc") != null);

        System.out.println(failures == 0 ? "ALL PASSED" : failures + " FAILED");
        System.exit(failures == 0 ? 0 : 1);
    }
}
