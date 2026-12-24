# The Retroid fork

d3adb5/RetroArch, a public fork of libretro/RetroArch, branch `retroid` (default): RetroArch for Android handhelds,
beside Cocoon Imago and Retroid Tools. Upstream's rules ([AGENTS.md](AGENTS.md)) apply to every change (pre-commit hook:
`git config core.hooksPath tools/hooks`). Open work is tracked outside this repository. The repository is public: no
device ids, addresses, home paths or personal details in code, docs or commit messages.

## What the fork adds

- Netplay: netplay reload fix, Android NETPLAY_HOST/CONNECT/PORT/NICK/MITM_SESSION intent extras, UPnP leases
  renewed while hosting. A room's password (netplay_own_password.c, retroid-client docs/CAPABILITIES.md): the dialog, as
  upstream, unless the launch says NETPLAY_OWN_PASSWORD (netplay_password), NETPLAY_PASSWORD (this one, for the room
  NETPLAY_PASSWORD_ROOM names) or NETPLAY_PASSWORD_ASK (a PendingIntent: the launcher asks, RetroArch quits). All
  three are for the room the launch joins, no other. NETPLAY_OWN_PASSWORD counts only with a
  NETPLAY_PASSWORD_ASK created by an app signed with RetroArch's own key and visible to it (the manifest's queries),
  and nothing of it in a launch Android redoes (recent apps, a restored activity). Tests in
  samples/network/netplay_own_password: `make check` (the C part), `make java-check` (RetroNetplayPassword.java against
  stand-ins for Android's classes; a JDK only).
- Android C code: frontend/drivers/android_retroid.c, included by platform_unix.c, holds the netplay extras (options for
  the parse through rarch_main_wrap's append_args), android_session_poll (called by runloop.c) and the achievement
  reports (called by cheevos.c). platform_unix.c keeps the method ids and one call. Test: `make check` in
  samples/frontend/android_retroid, against stand-ins for Java; `./android_retroid_test log` prints the calls, to
  compare two versions.
- Sessions: input_hotkeys_describe (input_driver.c), android_session_poll, RetroSessions.java. They tell Retroid Tools
  what runs (retroid-client docs/SESSIONS.md); capabilities and achievement reports as in its docs/CAPABILITIES.md.
  Without Retroid Tools or Cocoon Imago nothing happens.
- No longer in the fork, on tag `notice-style-last` (33fb38bdd8 draws notices as upstream does, so merges stay free of
  conflicts): notices in Retroid Tools' style (e385f8dbfa, bc9836de83): config `notification_style_path` (Android
  default /sdcard/Android/media/local.retroid.tools/notice_style.cfg; RetroArch has all-files access), reread at widget
  init and on each new notice when mtime/size changed; off/missing = today's drawing unchanged; the style sets the look
  only, sizes stay the widget scale's (text_sp ignored; its dp are measured from the message font).

Keep upstream merges easy: own files, the smallest hook, no renames or reformatting.

## Build and release

- CI retroid-release.yml: release v<ver>-retroid.N (retroidtools key, package com.retroarch.aarch64, assets from the
  official nightly; upstream workflows disabled on the fork). A merge that adds workflows brings active ones: disable
  them too.
- Device test method: a separate CONFIGFILE with network_cmd_enable, UDP commands from the host to port 55355; never
  toybox `nc -u` on the device (it spins).
