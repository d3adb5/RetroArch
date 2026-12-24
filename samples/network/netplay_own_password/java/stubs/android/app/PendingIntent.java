package android.app;

import android.os.Parcelable;

/* What the system would say of one: its creator, also once cancelled */
public final class PendingIntent implements Parcelable
{
  public static final class CanceledException extends Exception
  {
    private static final long serialVersionUID = 1L;
  }

  private final int creatorUid;
  public boolean canceled;
  public int sent;

  public PendingIntent(int creatorUid) { this.creatorUid = creatorUid; }

  public int getCreatorUid() { return creatorUid; }

  public void cancel() { canceled = true; }

  public void send() throws CanceledException
  {
    if (canceled)
      throw new CanceledException();
    sent++;
  }
}
