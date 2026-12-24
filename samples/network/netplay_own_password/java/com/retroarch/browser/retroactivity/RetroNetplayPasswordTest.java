package com.retroarch.browser.retroactivity;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Parcelable;
import android.os.Process;
import android.util.Log;

/* Runs RetroNetplayPassword, the shipping file, against stand-ins for
 * Android's classes: who counts as a known launcher, and what becomes of
 * its PendingIntent. Build and run: make java-check */
public final class RetroNetplayPasswordTest
{
  static final String ASK      = "NETPLAY_PASSWORD_ASK";
  static final String PASSWORD = "NETPLAY_PASSWORD";
  static final String ROOM     = "NETPLAY_PASSWORD_ROOM";
  static final String OWN      = "NETPLAY_OWN_PASSWORD";
  static final String SECRET   = "room-secret";
  static final int SELF      = 10100;
  static final int FAMILY    = 10101; /* signed with the same key, visible */
  static final int STRANGER  = 10102; /* another key */
  static final int HIDDEN    = 10103; /* same key, not in the queries */
  static final int UNSIGNED  = 10104;
  static final int THROWS    = 10105;
  static int failures;
  static int asked;

  static final class Other implements Parcelable {}

  static final Context CONTEXT = new Context() {
    public PackageManager getPackageManager()
    {
      return new PackageManager() {
        public int checkSignatures(int uid1, int uid2)
        {
          asked++;
          if (uid1 != SELF)
            return SIGNATURE_UNKNOWN_PACKAGE;
          switch (uid2)
          {
            case SELF:
            case FAMILY:
              return SIGNATURE_MATCH;
            case STRANGER:
              return SIGNATURE_NO_MATCH;
            case UNSIGNED:
              return SIGNATURE_NEITHER_SIGNED;
            case THROWS:
              throw new SecurityException(SECRET);
            default:
              /* What the system answers for a package it filters */
              return SIGNATURE_UNKNOWN_PACKAGE;
          }
        }
      };
    }
  };

  static void check(boolean ok, String what)
  {
    System.out.println((ok ? "[SUCCESS] " : "[FAILED] ") + what);
    if (!ok)
      ++failures;
  }

  static Intent launch(Object ask)
  {
    Intent intent = new Intent().putExtra(PASSWORD, SECRET);
    return ask != null ? intent.putExtra(ASK, ask) : intent;
  }

  static boolean known(Intent intent)
  {
    return RetroNetplayPassword.launcherKnown(CONTEXT, intent);
  }

  static void knownLauncher()
  {
    PendingIntent cancelled = new PendingIntent(FAMILY);
    Intent broken           = launch(new PendingIntent(FAMILY));
    Intent history          = launch(new PendingIntent(FAMILY))
        .addFlags(Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY);

    cancelled.cancel();
    broken.broken = new IllegalStateException(SECRET);

    check(known(launch(new PendingIntent(FAMILY))),
        "an app signed with the same key is a known launcher");
    check(known(launch(cancelled)),
        "its cancelled PendingIntent says so too");
    check(!known(null), "no intent: not known");
    check(!known(launch(null)), "no NETPLAY_PASSWORD_ASK: not known");
    check(!known(launch("true")) && !known(launch(new Other())),
        "an extra that is no PendingIntent: not known");
    check(!known(launch(new PendingIntent(-1))),
        "a PendingIntent the system did not make: not known");
    asked = 0;
    check(!known(launch(new PendingIntent(SELF))) && asked == 0,
        "RetroArch's own PendingIntent: not known");
    check(!known(launch(new PendingIntent(STRANGER))),
        "an app signed with another key: not known");
    check(!known(launch(new PendingIntent(HIDDEN))),
        "an app RetroArch cannot see: not known");
    check(!known(launch(new PendingIntent(UNSIGNED))),
        "an answer other than a match: not known");
    check(!known(launch(new PendingIntent(THROWS))),
        "the package manager throws: not known");
    check(!known(broken), "the extras cannot be read: not known");
    check(!known(history),
        "a launch redone from the recent apps: not known");
  }

  /* What a launch says of passwords, and what it joins */
  static Intent full()
  {
    return launch(new PendingIntent(FAMILY)).putExtra(OWN, "true")
        .putExtra(ROOM, "10.0.0.2|55435|")
        .putExtra("NETPLAY_CONNECT", "10.0.0.2");
  }

  static boolean silent(Intent intent)
  {
    return !intent.hasExtra(PASSWORD) && !intent.hasExtra(ROOM)
        && !intent.hasExtra(OWN) && !intent.hasExtra(ASK)
        && intent.hasExtra("NETPLAY_CONNECT");
  }

  static void starting()
  {
    Intent fresh    = full();
    Intent history  = full()
        .addFlags(Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY);
    Intent restored = full();

    RetroNetplayPassword.starting(fresh, false);
    check(fresh.hasExtra(PASSWORD) && fresh.hasExtra(ROOM)
        && fresh.hasExtra(OWN) && known(fresh),
        "a launch keeps what it says of passwords");
    RetroNetplayPassword.starting(history, false);
    check(silent(history),
        "one redone from the recent apps loses it, and still joins");
    RetroNetplayPassword.starting(restored, true);
    check(silent(restored) && !known(restored),
        "one redone with a saved state loses it too");
    RetroNetplayPassword.starting(null, true);
    check(true, "no intent: nothing to lose");
  }

  static void ask()
  {
    PendingIntent live      = new PendingIntent(FAMILY);
    PendingIntent cancelled = new PendingIntent(FAMILY);
    Intent intent           = launch(live);
    Intent gone             = launch(cancelled);
    Intent none             = launch(null);

    cancelled.cancel();

    check(RetroNetplayPassword.ask(intent, false) && live.sent == 0,
        "a launcher that asks is seen without being told");
    check(!intent.hasExtra(PASSWORD) && intent.hasExtra(ASK),
        "the password leaves the intent, the PendingIntent stays");
    check(RetroNetplayPassword.ask(intent, true) && live.sent == 1,
        "the launcher is told to ask");
    check(RetroNetplayPassword.ask(gone, false),
        "a cancelled PendingIntent is still a launcher's");
    check(!RetroNetplayPassword.ask(gone, true),
        "a cancelled one cannot be told: the dialog opens");
    check(!RetroNetplayPassword.ask(none, true) && !none.hasExtra(PASSWORD),
        "no PendingIntent: the dialog, and the password still leaves");
    check(!RetroNetplayPassword.ask(null, true), "no intent: the dialog");
  }

  public static void main(String[] args)
  {
    Process.uid = SELF;
    knownLauncher();
    starting();
    ask();
    check(Log.lines.length() > 0 && Log.lines.indexOf(SECRET) < 0,
        "what is logged quotes no exception's message, so no password");
    if (failures > 0)
    {
      System.out.println(failures + " failed");
      System.exit(1);
    }
    System.out.println("ALL PASS");
  }
}
