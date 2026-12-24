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

import android.content.BroadcastReceiver;
import android.content.ContentProviderClient;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Binder;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.RemoteException;
import android.util.Log;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/* Retroid Tools' session record (its SESSIONS.md): the game RetroArch
 * runs and the buttons of its hotkeys, so Retroid Tools' controller
 * shortcuts give way to them. Nothing waits on Retroid Tools: without
 * it every call is dropped. */
final class RetroSessions
{
  private static final String TAG = "RetroSessions";
  private static final String AUTHORITY = "local.retroid.tools.sessions";
  private static final String ACTION_RESYNC = "local.retroid.tools.action.SESSIONS_RESYNC";
  private static final String PERMISSION_HOST = "local.retroid.tools.permission.SESSIONS_HOST";
  private static final String ID = "content";
  /* Past Retroid Tools' one-second rate window. */
  private static final long RETRY_MS = 1500;

  private final Context app;
  /* One thread: calls arrive in order and none runs on RetroArch's. */
  private final ExecutorService sender = Executors.newSingleThreadExecutor();
  private final Binder token = new Binder();
  private final Handler timer = new Handler(Looper.getMainLooper());
  /* Sender thread only. */
  private Bundle open;
  /* Whether this change has had its one delayed resend, and the one
   * waited for. */
  private boolean retried;
  private Runnable retry;
  private long seq;
  private IBinder tools;
  private boolean listening;
  /* The protocol version Retroid Tools answered with (0: not yet);
   * SESSIONS.md asks for it before sending any later version's key. */
  private int toolsVersion;

  private final IBinder.DeathRecipient toolsDied = new IBinder.DeathRecipient() {
    @Override
    public void binderDied() {
      sender.execute(new Runnable() {
        @Override
        public void run() {
          tools = null;
          resend();
        }
      });
    }
  };

  private final BroadcastReceiver resync = new BroadcastReceiver() {
    @Override
    public void onReceive(Context context, Intent intent) {
      sender.execute(new Runnable() {
        @Override
        public void run() {
          resend();
        }
      });
    }
  };

  RetroSessions(Context context)
  {
    app = context.getApplicationContext();
  }

  void set(String state, String core, String corename, String content,
      String hotkeys, boolean menu, String netplay, double fps)
  {
    final Bundle s = new Bundle();
    s.putString("kind", "emulator");
    s.putString("state", state);
    putText(s, "core", core);
    putText(s, "corename", corename);
    putText(s, "content", content);
    if (hotkeys != null)
      s.putString("hotkeys", hotkeys);
    s.putBoolean("menu", menu);
    putText(s, "netplay", netplay);
    if (fps > 0 && fps <= 1000)
      s.putFloat("fps", (float)fps);
    sender.execute(new Runnable() {
      @Override
      public void run() {
        open = s;
        forgetRetry();
        listen(true);
        send("set", s);
      }
    });
  }

  void close()
  {
    sender.execute(new Runnable() {
      @Override
      public void run() {
        if (open == null)
          return;
        open = null;
        forgetRetry();
        listen(false);
        send("close", new Bundle());
      }
    });
  }

  private static void putText(Bundle b, String key, String value)
  {
    if (value != null && !value.isEmpty())
      b.putString(key, value);
  }

  private void resend()
  {
    if (open == null)
      return;
    forgetRetry();
    send("set", open);
  }

  private void forgetRetry()
  {
    retried = false;
    retry = null;
  }

  /* A refused set (the rate limit, say) is sent once more; a newer
   * state or a close during the wait drops it. */
  private void retryLater()
  {
    final Runnable r = new Runnable() {
      @Override
      public void run() {
        if (retry != this)
          return;
        retry = null;
        send("set", open);
      }
    };
    retried = true;
    retry = r;
    timer.postDelayed(new Runnable() {
      @Override
      public void run() {
        sender.execute(r);
      }
    }, RETRY_MS);
  }

  /* RESYNC only while a session is open, and never from the manifest:
   * it must not start RetroArch. */
  private void listen(boolean want)
  {
    if (want == listening)
      return;
    try {
      if (!want)
        app.unregisterReceiver(resync);
      else if (Build.VERSION.SDK_INT >= 33)
        app.registerReceiver(resync, new IntentFilter(ACTION_RESYNC),
            PERMISSION_HOST, null, Context.RECEIVER_EXPORTED);
      else
        app.registerReceiver(resync, new IntentFilter(ACTION_RESYNC),
            PERMISSION_HOST, null);
      listening = want;
    } catch (RuntimeException e) {
      Log.w(TAG, "resync receiver: " + e);
    }
  }

  private void send(String method, Bundle extras)
  {
    Bundle call = new Bundle(extras);
    call.putInt("version", 1);
    call.putLong("seq", ++seq);
    call.putBinder("token", token);
    /* Unstable: Retroid Tools dying mid-call must not take RetroArch
     * with it. Null: not installed, or not listening. */
    ContentProviderClient client;
    try {
      client = app.getContentResolver().acquireUnstableContentProviderClient(AUTHORITY);
    } catch (RuntimeException e) {
      return;
    }
    if (client == null)
      return;
    try {
      Bundle reply = client.call(method, ID, call);
      if (reply != null)
        toolsVersion = reply.getInt("version", toolsVersion);
      if (reply != null && !reply.getBoolean("ok")) {
        Log.w(TAG, method + " refused: " + reply.getString("error"));
        if ("set".equals(method) && !retried)
          retryLater();
      }
      watch(reply == null ? null : reply.getBinder("token"));
    } catch (RemoteException | RuntimeException e) {
      Log.w(TAG, method + ": " + e);
    } finally {
      if (Build.VERSION.SDK_INT >= 24)
        client.close();
      else
        client.release();
    }
  }

  private void watch(IBinder t)
  {
    if (t == null || t == tools)
      return;
    if (tools != null)
      tools.unlinkToDeath(toolsDied, 0);
    tools = null;
    try {
      t.linkToDeath(toolsDied, 0);
      tools = t;
    } catch (RemoteException e) {
      /* gone already: its restart asks for the session */
    }
  }
}
