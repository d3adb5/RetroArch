package android.content;

import android.os.Parcelable;

import java.util.HashMap;
import java.util.Map;

public class Intent
{
  public static final int FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY = 0x00100000;

  private final Map<String, Object> extras = new HashMap<String, Object>();
  private int flags;
  /* Set by the test: reading an extra fails, as a bundle that cannot
   * be unparcelled does */
  public RuntimeException broken;

  public Intent putExtra(String name, Object value)
  {
    extras.put(name, value);
    return this;
  }

  public Intent addFlags(int flags)
  {
    this.flags |= flags;
    return this;
  }

  public int getFlags() { return flags; }

  public boolean hasExtra(String name) { return extras.containsKey(name); }

  public void removeExtra(String name) { extras.remove(name); }

  /* As the bundle does: another type's value reads as none */
  @SuppressWarnings("unchecked")
  public <T extends Parcelable> T getParcelableExtra(String name)
  {
    Object value = extras.get(name);
    if (broken != null)
      throw broken;
    return value instanceof Parcelable ? (T)value : null;
  }
}
