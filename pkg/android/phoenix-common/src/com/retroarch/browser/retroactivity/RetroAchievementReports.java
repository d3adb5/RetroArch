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

import android.content.ContentProviderClient;
import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.os.Build;
import android.os.Bundle;
import android.os.RemoteException;
import android.util.Log;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/* Each achievement unlock, told to Cocoon Imago (retroid-client's
 * CAPABILITIES.md), which lists it under the play session. Only when the
 * provider's app declares achievements:1; otherwise, and on any failure,
 * the report is dropped. One attempt, never on RetroArch's thread. */
final class RetroAchievementReports
{
  private static final String TAG = "RetroAchievements";
  private static final String AUTHORITY = "net.d3adb5.cocoon.achievements";
  private static final int VERSION = 1;

  private final Context app;
  private final ExecutorService sender = Executors.newSingleThreadExecutor();
  /* Sender thread only: the provider's package last checked, and its answer. */
  private String checkedPackage;
  private boolean accepts;

  RetroAchievementReports(Context context)
  {
    app = context.getApplicationContext();
  }

  void unlocked(int gameId, int id, String title, String description,
      String badge, int points, boolean hardcore, long timeMs, String content)
  {
    final Bundle b = new Bundle();
    b.putInt("version", VERSION);
    b.putInt("game_id", gameId);
    b.putInt("achievement_id", id);
    b.putString("title", title == null ? "" : title);
    b.putString("description", description == null ? "" : description);
    b.putString("badge", badge == null ? "" : badge);
    b.putInt("points", points);
    b.putBoolean("hardcore", hardcore);
    b.putLong("time", timeMs > 0 ? timeMs : System.currentTimeMillis());
    if (content != null && !content.isEmpty())
      b.putString("content", content);
    sender.execute(new Runnable() {
      @Override
      public void run() {
        send(b);
      }
    });
  }

  /* Whether the app owning the authority declares achievements:1. */
  @SuppressWarnings("deprecation")
  private boolean accepted()
  {
    PackageManager pm = app.getPackageManager();
    ProviderInfo provider;
    try {
      provider = pm.resolveContentProvider(AUTHORITY, 0);
    } catch (RuntimeException e) {
      return false;
    }
    if (provider == null)
      return false;
    if (provider.packageName.equals(checkedPackage))
      return accepts;
    checkedPackage = provider.packageName;
    accepts = false;
    try {
      ApplicationInfo info = pm.getApplicationInfo(provider.packageName,
          PackageManager.GET_META_DATA);
      accepts = info.metaData != null && RetroCapabilities.level(
          info.metaData.getString(RetroCapabilities.META_DATA), "achievements") >= 1;
    } catch (PackageManager.NameNotFoundException | RuntimeException e) {
      accepts = false;
    }
    return accepts;
  }

  private void send(Bundle extras)
  {
    if (!accepted())
      return;
    ContentProviderClient client;
    try {
      client = app.getContentResolver().acquireUnstableContentProviderClient(AUTHORITY);
    } catch (RuntimeException e) {
      return;
    }
    if (client == null)
      return;
    try {
      Bundle reply = client.call("unlock", null, extras);
      if (reply == null || !reply.getBoolean("ok"))
        Log.w(TAG, "unlock " + extras.getInt("achievement_id") + " not taken");
    } catch (RemoteException | RuntimeException e) {
      Log.w(TAG, "unlock: " + e);
    } finally {
      if (Build.VERSION.SDK_INT >= 24)
        client.close();
      else
        client.release();
    }
  }
}
