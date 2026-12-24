package android.content.pm;

public abstract class PackageManager
{
  public static final int SIGNATURE_MATCH = 0;
  public static final int SIGNATURE_NEITHER_SIGNED = 1;
  public static final int SIGNATURE_NO_MATCH = -3;
  public static final int SIGNATURE_UNKNOWN_PACKAGE = -4;

  public abstract int checkSignatures(int uid1, int uid2);
}
