package app.bandrelay;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
public class BackupTest {
  static int fails=0;
  static void check(boolean ok,String n){ if(!ok){fails++;System.out.println("FAIL "+n);} }
  public static void main(String[] x) throws Exception {
    byte[] plain="BRB-DATA 1\nH,1,70\nD,2,3,4.0,5.0,6\n".getBytes(StandardCharsets.UTF_8);
    byte[] blob=BackupCodec.seal(plain,"correct horse".toCharArray());
    check(!new String(blob,StandardCharsets.ISO_8859_1).contains("BRB-DATA"),"ciphertext hides content");
    check(Arrays.equals(BackupCodec.open(blob,"correct horse".toCharArray()),plain),"roundtrip");
    try{BackupCodec.open(blob,"wrong".toCharArray());check(false,"wrong pass accepted");}catch(java.security.GeneralSecurityException e){}
    byte[] t=blob.clone(); t[t.length-3]^=1;
    try{BackupCodec.open(t,"correct horse".toCharArray());check(false,"tamper accepted");}catch(java.security.GeneralSecurityException e){}
    try{BackupCodec.open("junk".getBytes(),"x".toCharArray());check(false,"junk accepted");}catch(java.security.GeneralSecurityException e){}
    byte[] blob2=BackupCodec.seal(plain,"correct horse".toCharArray());
    check(!Arrays.equals(blob,blob2),"fresh salt and iv each time");
    System.out.println(fails==0?"ALL PASS":"FAILURES "+fails); System.exit(fails);
  }
}
