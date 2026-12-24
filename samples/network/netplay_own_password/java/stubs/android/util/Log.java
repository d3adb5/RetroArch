package android.util;

public final class Log
{
  /* Everything logged, for the test to search */
  public static final StringBuilder lines = new StringBuilder();

  private Log() {}

  public static int w(String tag, String msg)
  {
    lines.append(tag).append(": ").append(msg).append('\n');
    return 0;
  }
}
