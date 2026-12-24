package android.os;

public final class Process
{
  /* Set by the test */
  public static int uid;

  private Process() {}

  public static int myUid() { return uid; }
}
