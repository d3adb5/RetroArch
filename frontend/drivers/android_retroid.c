/*  RetroArch - A frontend for libretro.
 *
 *  RetroArch is free software: you can redistribute it and/or modify it under the terms
 *  of the GNU General Public License as published by the Free Software Found-
 *  ation, either version 3 of the License, or (at your option) any later version.
 *
 *  RetroArch is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 *  without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 *  PURPOSE.  See the GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along with RetroArch.
 *  If not, see <http://www.gnu.org/licenses/>.
 */

/* What the Retroid fork adds to the Android frontend: the netplay a
 * launch asks for, the session record for Retroid Tools and the
 * achievement reports for Cocoon Imago. Included by platform_unix.c,
 * whose JNI helpers it uses. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <boolean.h>
#include <retro_miscellaneous.h>
#include <compat/strl.h>
#include <file/file_path.h>
#include <string/stdstring.h>

#include "../../input/input_driver.h"
#include "../../gfx/video_driver.h"
#include "../../paths.h"
#include "../../retroarch.h"
#include "../../runloop.h"
#ifdef HAVE_MENU
#include "../../menu/menu_driver.h"
#endif
#ifdef HAVE_NETWORKING
#include "../../network/netplay/netplay.h"
#include "../../network/netplay/netplay_own_password.h"
#endif
#ifdef HAVE_CHEEVOS
#include "../../deps/rcheevos/include/rc_client.h"
#endif

#include "platform_unix.h"

/* Retroid Tools' session record: the hotkeys as last described, the
 * binds' count + 1 they were described at, what was last sent */
static char android_session_hotkeys[1024];
static unsigned android_session_gen;
static char android_session_sent[PATH_MAX_LENGTH * 2 + 1280];
static char android_session_next[PATH_MAX_LENGTH * 2 + 1280];
static int64_t android_session_polled;

/* Unlocks waiting for the runloop, which enters Java on the OS stack */
struct android_achievement_report
{
   int64_t time_ms;
   unsigned game_id;
   unsigned id;
   unsigned points;
   bool hardcore;
   char badge[16];
   char title[256];
   char description[256];
};
static struct android_achievement_report android_achievement_reports[8];
static unsigned android_achievement_report_count;

/* The netplay the launch asks for; an empty string was not given */
static struct
{
   char connect[256];
   char mitm_session[64];
   char port[8];
   char nick[NAME_MAX_LENGTH];
   bool host;
} android_netplay;

/* platform_unix.c */
static bool android_env_exception(JNIEnv *env, const char *what);
static bool android_env_jstring_copy(JNIEnv *env, jstring jstr,
      char *buf, size_t len, const char *what);
static jstring android_env_string_extra(JNIEnv *env, struct android_app *app,
      jobject intent, const char *name);

/* An intent's string extra, or false when it has none or an empty one */
static bool android_env_netplay_extra(JNIEnv *env, struct android_app *app,
      jobject intent, const char *name, char *s, size_t len)
{
   jstring value = android_env_string_extra(env, app, intent, name);
   *s = '\0';
   return value && android_env_jstring_copy(env, value, s, len, name);
}

/* Whether that intent's NETPLAY_PASSWORD_ASK is a known launcher's */
static bool android_netplay_launcher_known(JNIEnv *env, jobject intent)
{
   jboolean ret = JNI_FALSE;
   if (!g_android || !g_android->netplayLauncherKnown)
      return false;
   ret = (*env)->CallBooleanMethod(env, g_android->activity->clazz,
         g_android->netplayLauncherKnown, intent);
   /* What a call that threw returns is not defined: not known */
   if (android_env_exception(env, "netplayLauncherKnown"))
      return false;
   return ret == JNI_TRUE;
}

#ifdef HAVE_NETWORKING
/* Whether the launcher asks the user for a room's password itself
 * (NETPLAY_PASSWORD_ASK); with @send, tells it to do so now */
static bool android_netplay_password_ask(bool send)
{
   jboolean ret = JNI_FALSE;
   JNIEnv *env  = jni_thread_getenv();
   if (!env || !g_android || !g_android->netplayPasswordAsk)
      return false;
   CALL_BOOLEAN_METHOD_PARAM(env, ret, g_android->activity->clazz,
         g_android->netplayPasswordAsk, (jboolean)send);
   return ret == JNI_TRUE;
}

static bool android_netplay_password_ask_now(void)
{
   return android_netplay_password_ask(true);
}
#endif

/* rarch_main_wrap's append_args: that netplay as options */
static int android_netplay_append_args(const char **argv, int argc, int max)
{
#ifdef HAVE_NETWORKING
   if (android_netplay.host)
   {
      if (argc < max)
         argv[argc++] = "-H";
   }
   else if (*android_netplay.connect && argc + 1 < max)
   {
      argv[argc++] = "-C";
      argv[argc++] = android_netplay.connect;
      if (*android_netplay.mitm_session && argc + 1 < max)
      {
         argv[argc++] = "--mitm-session";
         argv[argc++] = android_netplay.mitm_session;
      }
   }
   if (*android_netplay.port && argc + 1 < max)
   {
      argv[argc++] = "--port";
      argv[argc++] = android_netplay.port;
   }
#endif
   if (*android_netplay.nick && argc + 1 < max)
   {
      argv[argc++] = "--nick";
      argv[argc++] = android_netplay.nick;
   }
   return argc;
}

/* Netplay to start with the content: NETPLAY_HOST hosts, NETPLAY_CONNECT
 * joins an address (a relay's, with NETPLAY_MITM_SESSION) */
static void android_env_netplay(JNIEnv *env, struct android_app *app,
      jobject intent, struct rarch_main_wrap *args)
{
   char flag[8];
   char password[128];
   char password_room[512];
   bool host         = false;
   bool join         = false;
   bool own_password = false;

   *password      = '\0';
   *password_room = '\0';
   if (args)
   {
      host = android_env_netplay_extra(env, app, intent,
               "NETPLAY_HOST", flag, sizeof(flag))
          && !string_is_equal(flag, "false");
      join = android_env_netplay_extra(env, app, intent,
               "NETPLAY_CONNECT", android_netplay.connect,
               sizeof(android_netplay.connect))
          && !host;
      android_env_netplay_extra(env, app, intent,
            "NETPLAY_MITM_SESSION", android_netplay.mitm_session,
            sizeof(android_netplay.mitm_session));
      android_env_netplay_extra(env, app, intent,
            "NETPLAY_PORT", android_netplay.port,
            sizeof(android_netplay.port));
      android_env_netplay_extra(env, app, intent,
            "NETPLAY_NICK", android_netplay.nick,
            sizeof(android_netplay.nick));
      android_netplay.host = host;
      args->append_args    = android_netplay_append_args;
      /* NETPLAY_OWN_PASSWORD: that join answers a host's password
       * request with the one set here */
      own_password =
            join
         && android_env_netplay_extra(env, app, intent,
            "NETPLAY_OWN_PASSWORD", flag, sizeof(flag))
         && !string_is_equal(flag, "false");
      /* The answer gives the room a hash of it, and any app can send
       * that extra: the user is asked unless a known launcher did */
      if (own_password && !android_netplay_launcher_known(env, intent))
      {
         own_password = false;
         __android_log_print(ANDROID_LOG_WARN, "RetroArch",
               "[ENV] NETPLAY_OWN_PASSWORD ignored:"
               " not from a known launcher.\n");
      }
      /* NETPLAY_PASSWORD: or with this one, for the room it names.
       * Never logged. */
      if (join
            && android_env_netplay_extra(env, app, intent,
               "NETPLAY_PASSWORD", password, sizeof(password)))
         android_env_netplay_extra(env, app, intent,
            "NETPLAY_PASSWORD_ROOM", password_room, sizeof(password_room));
   }
#ifdef HAVE_NETWORKING
   {
      netplay_own_password_word_t word = {0};
      /* The question also takes the password off the activity's intent */
      bool ask = android_netplay_password_ask(false);
      if (join)
      {
         word.server     = android_netplay.connect;
         word.session    = *android_netplay.mitm_session
            ? android_netplay.mitm_session : NULL;
         word.port       = (unsigned)strtoul(android_netplay.port, NULL, 0);
         word.given      = password;
         word.given_room = password_room;
         word.ask        = ask ? android_netplay_password_ask_now : NULL;
         word.own        = own_password;
      }
      netplay_own_password_launch(&word);
   }
#endif
   if (host || join)
      __android_log_print(ANDROID_LOG_INFO,
         "RetroArch", "[ENV] Netplay: %s%s%s.\n",
         host ? "host" : "join ",
         host ? "" : android_netplay.connect,
         *password ? ", answering with the password given"
         : own_password ? ", answering with the password set here" : "");
   memset(password, 0, sizeof(password));
}

#ifdef HAVE_CHEEVOS
void android_achievement_unlocked(const struct rc_client_t *client,
      const struct rc_client_achievement_t *cheevo)
{
   const rc_client_game_t *game;
   struct android_achievement_report *r;
   if (cheevo->category != RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE)
      return;
   if (android_achievement_report_count
         >= ARRAY_SIZE(android_achievement_reports))
      return;
   game           = rc_client_get_game_info(client);
   r              = &android_achievement_reports[
      android_achievement_report_count++];
   r->time_ms     = (int64_t)cheevo->unlock_time * 1000;
   r->game_id     = game ? game->id : 0;
   r->id          = cheevo->id;
   r->points      = cheevo->points;
   r->hardcore    = rc_client_get_hardcore_enabled(client) != 0;
   strlcpy(r->badge, cheevo->badge_name, sizeof(r->badge));
   strlcpy(r->title, cheevo->title ? cheevo->title : "", sizeof(r->title));
   strlcpy(r->description, cheevo->description ? cheevo->description : "",
         sizeof(r->description));
}
#endif

static void android_achievements_flush(void)
{
   unsigned i;
   JNIEnv *env;
   const char *content;
   jstring jcontent;

   if (!android_achievement_report_count)
      return;
   if (     !g_android
         || !g_android->reportAchievement
         || !(env = jni_thread_getenv()))
   {
      android_achievement_report_count = 0;
      return;
   }
   content  = path_get(RARCH_PATH_CONTENT);
   jcontent = (*env)->NewStringUTF(env, content ? content : "");
   for (i = 0; i < android_achievement_report_count; i++)
   {
      struct android_achievement_report *r = &android_achievement_reports[i];
      jstring jtitle = (*env)->NewStringUTF(env, r->title);
      jstring jdesc  = (*env)->NewStringUTF(env, r->description);
      jstring jbadge = (*env)->NewStringUTF(env, r->badge);
      CALL_VOID_METHOD_PARAM(env, g_android->activity->clazz,
            g_android->reportAchievement, (jint)r->game_id, (jint)r->id,
            jtitle, jdesc, jbadge, (jint)r->points, (jboolean)r->hardcore,
            (jlong)r->time_ms, jcontent);
      (*env)->DeleteLocalRef(env, jtitle);
      (*env)->DeleteLocalRef(env, jdesc);
      (*env)->DeleteLocalRef(env, jbadge);
   }
   (*env)->DeleteLocalRef(env, jcontent);
   android_achievement_report_count = 0;
}

/* Tells Retroid Tools what runs and which buttons work its hotkeys
 * (SESSIONS.md there), on change and at most every 100 ms; the
 * hotkeys are described again when the binds changed, but not while
 * the menu, which counts a change each frame, is open */
void android_session_poll(int64_t now_us)
{
   JNIEnv *env;
   const char *state;
   const char *core              = "";
   const char *corename          = "";
   const char *content           = "";
   const char *netplay           = "";
   bool menu                     = false;
   double fps                    = 0;
   unsigned gen;
   runloop_state_t *runloop_st   = runloop_state_get_ptr();
   bool idle                     = retroarch_ctl(RARCH_CTL_IS_DUMMY_CORE, NULL);

   android_achievements_flush();
   if (!g_android || !g_android->announceSession)
      return;
   if (     android_session_polled
         && now_us - android_session_polled < 100000)
      return;
   android_session_polled = now_us;

#ifdef HAVE_MENU
   menu = (menu_state_get_ptr()->flags & MENU_ST_FLAG_ALIVE) != 0;
#endif
   gen  = input_config_binds_generation() + 1;
   if (!android_session_gen || (!menu && gen != android_session_gen))
   {
      input_hotkeys_describe(android_session_hotkeys,
            sizeof(android_session_hotkeys));
      android_session_gen = gen;
   }

   if (idle)
      state = "idle";
   else
   {
      state = (menu || (runloop_st->flags & RUNLOOP_FLAG_PAUSED))
         ? "paused" : "active";
      core     = path_basename(path_get(RARCH_PATH_CORE));
      corename = runloop_st->system.info.library_name
         ? runloop_st->system.info.library_name : "";
      content  = path_get(RARCH_PATH_CONTENT);
      fps      = video_state_get_ptr()->av_info.timing.fps;
#ifdef HAVE_NETWORKING
      if (netplay_driver_ctl(RARCH_NETPLAY_CTL_IS_ENABLED, NULL))
         netplay = netplay_driver_ctl(RARCH_NETPLAY_CTL_IS_SERVER, NULL)
            ? "host"
            : netplay_driver_ctl(RARCH_NETPLAY_CTL_IS_CONNECTED, NULL)
            ? "client" : "";
#endif
   }

   snprintf(android_session_next, sizeof(android_session_next),
         "%s\n%s\n%s\n%s\n%s\n%d\n%s\n%.3f", state, core, corename,
         content ? content : "", android_session_hotkeys, menu, netplay, fps);
   if (string_is_equal(android_session_next, android_session_sent))
      return;
   strlcpy(android_session_sent, android_session_next,
         sizeof(android_session_sent));

   if ((env = jni_thread_getenv()))
   {
      jstring jstate    = (*env)->NewStringUTF(env, state);
      jstring jcore     = (*env)->NewStringUTF(env, core ? core : "");
      jstring jcorename = (*env)->NewStringUTF(env, corename);
      jstring jcontent  = (*env)->NewStringUTF(env, content ? content : "");
      jstring jhotkeys  = (*env)->NewStringUTF(env, android_session_hotkeys);
      jstring jnetplay  = (*env)->NewStringUTF(env, netplay);
      CALL_VOID_METHOD_PARAM(env, g_android->activity->clazz,
            g_android->announceSession, jstate, jcore, jcorename, jcontent,
            jhotkeys, (jboolean)menu, jnetplay, (jdouble)fps);
      (*env)->DeleteLocalRef(env, jstate);
      (*env)->DeleteLocalRef(env, jcore);
      (*env)->DeleteLocalRef(env, jcorename);
      (*env)->DeleteLocalRef(env, jcontent);
      (*env)->DeleteLocalRef(env, jhotkeys);
      (*env)->DeleteLocalRef(env, jnetplay);
   }
}
