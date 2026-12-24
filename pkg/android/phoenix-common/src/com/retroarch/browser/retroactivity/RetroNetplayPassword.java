/*  RetroArch - A frontend for libretro.
 *
 *  RetroArch is free software: you can redistribute it and/or modify it under the terms
 *  of the GNU General Public License as published by the Free Software Foundation,
 *  either version 3 of the License, or (at your option) any later version.
 *
 *  RetroArch is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 *  without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 *  PURPOSE.  See the GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along with RetroArch.
 *  If not, see <http://www.gnu.org/licenses/>.
 */
package com.retroarch.browser.retroactivity;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Parcelable;
import android.os.Process;
import android.util.Log;

/* A launcher that asks the user for a netplay room's password itself
 * (retroid-client's CAPABILITIES.md, netplay:4) sends a PendingIntent of
 * its own with the join, NETPLAY_PASSWORD_ASK. Sending it says "ask now":
 * the room wants a password this join has none for, or refused it. The
 * PendingIntent says so itself, so nothing goes with it.
 *
 * Its creator, which the system records and no sender can choose, also
 * says who the launcher is. */
final class RetroNetplayPassword
{
  private static final String TAG = "RetroNetplay";
  private static final String PASSWORD = "NETPLAY_PASSWORD";
  private static final String ROOM = "NETPLAY_PASSWORD_ROOM";
  private static final String OWN = "NETPLAY_OWN_PASSWORD";
  private static final String ASK = "NETPLAY_PASSWORD_ASK";

  private RetroNetplayPassword() {}

  /* Whether this launch comes from a known launcher: an app signed with
   * RetroArch's own key, as for the permissions between them, that the
   * manifest's <queries> lets it see. The PendingIntent may be cancelled
   * (a launcher that leaves the question to the dialog): its creator
   * stays. A launch redone from the recent apps is no launcher's: the
   * room at that address may be another by then. In doubt, no. */
  @SuppressWarnings("deprecation")
  static boolean launcherKnown(Context context, Intent intent)
  {
    if (intent == null)
      return false;
    try {
      Parcelable ask;
      int creator;
      if ((intent.getFlags()
            & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0)
        return false;
      ask = intent.getParcelableExtra(ASK);
      if (!(ask instanceof PendingIntent))
        return false;
      creator = ((PendingIntent)ask).getCreatorUid();
      return creator >= 0 && creator != Process.myUid()
          && context.getPackageManager().checkSignatures(Process.myUid(),
              creator) == PackageManager.SIGNATURE_MATCH;
    } catch (RuntimeException e) {
      /* Its message could quote the extras: the kind alone */
      Log.w(TAG, "launcher not known: " + e.getClass().getName());
      return false;
    }
  }

  /* The activity starts, before its native side reads the launch. One
   * that Android redoes (from the recent apps, or with a state saved:
   * the process died, the activity was rebuilt) joins again with the
   * first launch's intent, perhaps where that address is another room:
   * nothing it says of passwords counts, and the dialog asks. */
  static void starting(Intent intent, boolean restored)
  {
    if (intent == null)
      return;
    try {
      if (!restored && (intent.getFlags()
            & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) == 0)
        return;
      intent.removeExtra(PASSWORD);
      intent.removeExtra(ROOM);
      intent.removeExtra(OWN);
      intent.removeExtra(ASK);
    } catch (RuntimeException e) {
      Log.w(TAG, "launch not checked: " + e.getClass().getName());
    }
  }

  /* Whether this launch has one; with send, whether it was sent. The
   * password was read by the first call, so it leaves the intent. */
  @SuppressWarnings("deprecation")
  static boolean ask(Intent intent, boolean send)
  {
    if (intent == null)
      return false;
    try {
      Parcelable ask;
      intent.removeExtra(PASSWORD);
      ask = intent.getParcelableExtra(ASK);
      if (!(ask instanceof PendingIntent))
        return false;
      if (send)
        ((PendingIntent)ask).send();
      return true;
    } catch (PendingIntent.CanceledException | RuntimeException e) {
      Log.w(TAG, "launcher not asked: " + e.getClass().getName());
      return false;
    }
  }
}
