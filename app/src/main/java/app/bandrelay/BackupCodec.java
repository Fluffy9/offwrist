package app.bandrelay;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.security.GeneralSecurityException;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.zip.GZIPInputStream;
import java.util.zip.GZIPOutputStream;

import javax.crypto.Cipher;
import javax.crypto.SecretKey;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.PBEKeySpec;
import javax.crypto.spec.SecretKeySpec;

/**
 * Backup file format "BRB1": header | salt(16) | iv(12) | AES-256-GCM(gzip(plain)).
 * The key comes from a passphrase via PBKDF2-HMAC-SHA256. Encryption happens
 * on the phone, so the server only ever stores ciphertext. Pure Java, testable
 * on a desktop JVM.
 */
final class BackupCodec {
    private BackupCodec() {}

    private static final byte[] MAGIC = {'B', 'R', 'B', '1'};
    private static final int SALT = 16, IV = 12, ITER = 200_000;
    private static final long MAX_PLAIN = 400L * 1024 * 1024;

    static byte[] seal(byte[] plain, char[] pass) throws GeneralSecurityException, IOException {
        SecureRandom rnd = new SecureRandom();
        byte[] salt = new byte[SALT], iv = new byte[IV];
        rnd.nextBytes(salt);
        rnd.nextBytes(iv);
        ByteArrayOutputStream gz = new ByteArrayOutputStream();
        GZIPOutputStream g = new GZIPOutputStream(gz);
        g.write(plain);
        g.close();
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(Cipher.ENCRYPT_MODE, key(pass, salt), new GCMParameterSpec(128, iv));
        c.updateAAD(MAGIC);
        byte[] ct = c.doFinal(gz.toByteArray());
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(MAGIC);
        out.write(salt);
        out.write(iv);
        out.write(ct);
        return out.toByteArray();
    }

    /** @throws GeneralSecurityException for a wrong passphrase or a damaged file */
    static byte[] open(byte[] blob, char[] pass) throws GeneralSecurityException, IOException {
        if (blob.length < MAGIC.length + SALT + IV + 16 || !Arrays.equals(Arrays.copyOf(blob, 4), MAGIC)) {
            throw new GeneralSecurityException("not a Band Relay backup");
        }
        byte[] salt = Arrays.copyOfRange(blob, 4, 4 + SALT);
        byte[] iv = Arrays.copyOfRange(blob, 4 + SALT, 4 + SALT + IV);
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(Cipher.DECRYPT_MODE, key(pass, salt), new GCMParameterSpec(128, iv));
        c.updateAAD(MAGIC);
        byte[] gz = c.doFinal(blob, 4 + SALT + IV, blob.length - 4 - SALT - IV);
        GZIPInputStream in = new GZIPInputStream(new ByteArrayInputStream(gz));
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[65536];
        long total = 0;
        int n;
        while ((n = in.read(buf)) > 0) {
            total += n;
            if (total > MAX_PLAIN) throw new IOException("backup too large");
            out.write(buf, 0, n);
        }
        return out.toByteArray();
    }

    private static SecretKey key(char[] pass, byte[] salt) throws GeneralSecurityException {
        PBEKeySpec spec = new PBEKeySpec(pass, salt, ITER, 256);
        try {
            byte[] k = SecretKeyFactory.getInstance("PBKDF2WithHmacSHA256").generateSecret(spec).getEncoded();
            return new SecretKeySpec(k, "AES");
        } finally {
            spec.clearPassword();
        }
    }
}
