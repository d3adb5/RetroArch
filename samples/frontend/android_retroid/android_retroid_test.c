/* What frontend/drivers/android_retroid.c tells Java and the command
 * line parse:
 *
 *  - a launch's netplay extras as options, in order, within the room
 *    left, and none of an earlier launch's;
 *  - the word on the room's password, a known launcher's only, and
 *    never the password in a log;
 *  - the session record: on change, at most every 100 ms, the hotkeys
 *    described again when the binds changed but not in the menu;
 *  - achievement unlocks: the core set's, eight at most, sent by the
 *    next poll with the content's path.
 *
 * "log" as the argument prints the record of the calls instead. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <boolean.h>
#include <jni.h>
#include <jni/rjni.h>
#include <compat/strl.h>

/* platform_unix.h needs POSIX headers: only what the file touches */
#define _PLATFORM_UNIX_H

#include "input/input_driver.h"
#include "gfx/video_driver.h"
#include "menu/menu_driver.h"
#include "network/netplay/netplay.h"
#include "network/netplay/netplay_own_password.h"
#include "paths.h"
#include "retroarch.h"
#include "runloop.h"
#include "rc_client.h"

enum { ANDROID_LOG_INFO = 4, ANDROID_LOG_WARN = 5 };

struct test_activity { jobject clazz; };

struct android_app
{
   struct test_activity *activity;
   jmethodID getStringExtra;
   jmethodID announceSession;
   jmethodID reportAchievement;
   jmethodID netplayPasswordAsk;
   jmethodID netplayLauncherKnown;
};

static struct test_activity activity;
static struct android_app app;
static struct android_app *g_android = &app;

static char record[8192];
static bool print_record;
static unsigned failures;

static void note(const char *fmt, ...)
{
   size_t n = strlen(record);
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(record + n, sizeof(record) - n, fmt, ap);
   va_end(ap);
}

static void expect(const char *what, const char *want)
{
   if (print_record)
      printf("== %s\n%s", what, record);
   else if (strcmp(record, want))
   {
      failures++;
      fprintf(stderr, "[FAIL] %s\n-- want\n%s-- got\n%s", what, want, record);
   }
   else
      fprintf(stderr, "[pass] %s\n", what);
   record[0] = '\0';
}

static int __android_log_print(int prio, const char *tag, const char *fmt, ...)
{
   size_t n = strlen(record);
   va_list ap;
   (void)tag;
   n += (size_t)snprintf(record + n, sizeof(record) - n, "log %d ", prio);
   va_start(ap, fmt);
   vsnprintf(record + n, sizeof(record) - n, fmt, ap);
   va_end(ap);
   return 0;
}

/* Java: a string is its own text, on the heap so a leak shows */

static struct { const char *name, *value; } extras[16];
static bool launcher_known;
static bool launcher_throws;
static bool launcher_asks;
static bool thrown;
static int local_refs;

#define METHOD(n) ((jmethodID)(uintptr_t)(n))

static jstring java_string(const char *s)
{
   char *copy = (char*)malloc(strlen(s) + 1);
   strcpy(copy, s);
   local_refs++;
   return copy;
}

static jstring j_new_string(JNIEnv *env, const char *s)
{
   (void)env;
   return java_string(s);
}

static const char *j_get_chars(JNIEnv *env, jstring s, jboolean *copy)
{
   (void)env;
   (void)copy;
   return (const char*)s;
}

static void j_release_chars(JNIEnv *env, jstring s, const char *chars)
{
   (void)env;
   (void)s;
   (void)chars;
}

static void j_delete_ref(JNIEnv *env, jobject ref)
{
   (void)env;
   local_refs--;
   free(ref);
}

static jboolean j_exception_check(JNIEnv *env)
{
   (void)env;
   return thrown;
}

static void j_exception_clear(JNIEnv *env)
{
   (void)env;
   thrown = false;
}

static jobject j_call_object(JNIEnv *env, jobject obj, jmethodID id, ...)
{
   unsigned i;
   const char *key;
   va_list ap;
   (void)env;
   (void)obj;
   (void)id;
   va_start(ap, id);
   key = (const char*)va_arg(ap, jstring);
   va_end(ap);
   for (i = 0; i < 16 && extras[i].name; i++)
      if (!strcmp(extras[i].name, key))
         return java_string(extras[i].value);
   return NULL;
}

static jboolean j_call_boolean(JNIEnv *env, jobject obj, jmethodID id, ...)
{
   int send;
   va_list ap;
   (void)env;
   (void)obj;
   if (id == app.netplayLauncherKnown)
   {
      thrown = launcher_throws;
      return launcher_known;
   }
   va_start(ap, id);
   send = va_arg(ap, int);
   va_end(ap);
   note("ask %d\n", send);
   return launcher_asks;
}

static void j_call_void(JNIEnv *env, jobject obj, jmethodID id, ...)
{
   va_list ap;
   (void)env;
   (void)obj;
   va_start(ap, id);
   if (id == app.announceSession)
   {
      const char *state    = (const char*)va_arg(ap, jstring);
      const char *core     = (const char*)va_arg(ap, jstring);
      const char *corename = (const char*)va_arg(ap, jstring);
      const char *content  = (const char*)va_arg(ap, jstring);
      const char *hotkeys  = (const char*)va_arg(ap, jstring);
      int menu             = va_arg(ap, int);
      const char *netplay  = (const char*)va_arg(ap, jstring);
      double fps           = va_arg(ap, double);
      note("session %s|%s|%s|%s|%s|%d|%s|%.3f\n", state, core, corename,
            content, hotkeys, menu, netplay, fps);
   }
   else
   {
      int game              = va_arg(ap, int);
      int achievement       = va_arg(ap, int);
      const char *title     = (const char*)va_arg(ap, jstring);
      const char *desc      = (const char*)va_arg(ap, jstring);
      const char *badge     = (const char*)va_arg(ap, jstring);
      int points            = va_arg(ap, int);
      int hardcore          = va_arg(ap, int);
      long time_s           = (long)(va_arg(ap, jlong) / 1000);
      const char *content   = (const char*)va_arg(ap, jstring);
      note("unlock %d|%d|%s|%s|%s|%d|%d|%ld|%s\n", game, achievement,
            title, desc, badge, points, hardcore, time_s, content);
   }
   va_end(ap);
}

static struct JNINativeInterface java;
static JNIEnv java_env = &java;

static JNIEnv *jni_thread_getenv(void) { return &java_env; }

/* The frontend */

static runloop_state_t runloop_st;
static video_driver_state_t video_st;
static struct menu_state menu_st;
static bool dummy_core;
static bool netplay_on;
static bool netplay_server;
static bool netplay_connected;
static const char *content_path;
static unsigned hotkeys_described;

retro_atomic_int_t input_binds_generation;
void input_binds_kept_invalidate(void) { }

runloop_state_t *runloop_state_get_ptr(void) { return &runloop_st; }
video_driver_state_t *video_state_get_ptr(void) { return &video_st; }
struct menu_state *menu_state_get_ptr(void) { return &menu_st; }

bool retroarch_ctl(enum rarch_ctl_state state, void *data)
{
   (void)data;
   return state == RARCH_CTL_IS_DUMMY_CORE && dummy_core;
}

bool netplay_driver_ctl(enum rarch_netplay_ctl_state state, void *data)
{
   (void)data;
   switch (state)
   {
      case RARCH_NETPLAY_CTL_IS_ENABLED:
         return netplay_on;
      case RARCH_NETPLAY_CTL_IS_SERVER:
         return netplay_server;
      case RARCH_NETPLAY_CTL_IS_CONNECTED:
         return netplay_connected;
      default:
         break;
   }
   return false;
}

const char *path_get(enum rarch_path_type type)
{
   return type == RARCH_PATH_CORE ? "/data/cores/game_core.so" : content_path;
}

const char *path_basename(const char *path)
{
   const char *slash = strrchr(path, '/');
   return slash ? slash + 1 : path;
}

size_t input_hotkeys_describe(char *s, size_t len)
{
   return (size_t)snprintf(s, len, "hotkeys-%u:109", ++hotkeys_described);
}

static netplay_own_password_ask_t word_ask;

void netplay_own_password_launch(const netplay_own_password_word_t *word)
{
   word_ask = word->ask;
   note("word %s|%u|%s|%s|%s|own %d|ask %d\n",
         word->server ? word->server : "-", word->port,
         word->session ? word->session : "-",
         word->given ? word->given : "-",
         word->given_room ? word->given_room : "-",
         word->own, word->ask != NULL);
}

/* rcheevos */

static rc_client_game_t cheevos_game;
static bool cheevos_game_loaded;
static int cheevos_hardcore;

const rc_client_game_t *rc_client_get_game_info(const rc_client_t *client)
{
   (void)client;
   return cheevos_game_loaded ? &cheevos_game : NULL;
}

int rc_client_get_hardcore_enabled(const rc_client_t *client)
{
   (void)client;
   return cheevos_hardcore;
}

void android_session_poll(int64_t now_us);
void android_achievement_unlocked(const struct rc_client_t *client,
      const struct rc_client_achievement_t *cheevo);

#include "frontend/drivers/android_retroid.c"
#include "android_env_driver.h"

/* A launch with the extras given as name, value, ..., NULL; then its
 * options, with @max arguments in all */
static void launch(int max, ...)
{
   struct rarch_main_wrap wrap;
   const char *argv[16];
   const char *name;
   unsigned n = 0;
   int argc   = 1;
   int i;
   va_list ap;

   memset(extras, 0, sizeof(extras));
   va_start(ap, max);
   while ((name = va_arg(ap, const char*)))
   {
      extras[n].name    = name;
      extras[n++].value = va_arg(ap, const char*);
   }
   va_end(ap);
   memset(&wrap, 0, sizeof(wrap));
   argv[0] = "retroarch";
   android_env_netplay(&java_env, &app, &app, &wrap);
   if (wrap.append_args)
      argc = wrap.append_args(argv, argc, max);
   note("args");
   for (i = 1; i < argc; i++)
      note(" %s", argv[i]);
   note("\n");
}

static void test_launch(void)
{
   launch(16, NULL);
   expect("a launch without netplay",
         "ask 0\nword -|0|-|-|-|own 0|ask 0\nargs\n");

   launch(16, "NETPLAY_HOST", "true", "NETPLAY_PORT", "55435",
         "NETPLAY_NICK", "me", "NETPLAY_CONNECT", "10.0.0.1",
         "NETPLAY_PASSWORD", "secret", NULL);
   expect("a host, whatever it joins",
         "ask 0\nword -|0|-|-|-|own 0|ask 0\nlog 4 [ENV] Netplay: host.\n"
         "args -H --port 55435 --nick me\n");

   launch(16, "NETPLAY_HOST", "false", "NETPLAY_CONNECT", "10.0.0.1",
         "NETPLAY_MITM_SESSION", "abc", "NETPLAY_PORT", "1",
         "NETPLAY_NICK", "me", NULL);
   expect("a join through a relay",
         "ask 0\nword 10.0.0.1|1|abc|||own 0|ask 0\n"
         "log 4 [ENV] Netplay: join 10.0.0.1.\n"
         "args -C 10.0.0.1 --mitm-session abc --port 1 --nick me\n");

   launch(4, "NETPLAY_CONNECT", "10.0.0.1", "NETPLAY_MITM_SESSION", "abc",
         "NETPLAY_PORT", "1", "NETPLAY_NICK", "me", NULL);
   expect("only whole options fit",
         "ask 0\nword 10.0.0.1|1|abc|||own 0|ask 0\n"
         "log 4 [ENV] Netplay: join 10.0.0.1.\nargs -C 10.0.0.1\n");

   launch(16, "NETPLAY_NICK", "me", "NETPLAY_CONNECT", "", NULL);
   expect("nothing of the launch before",
         "ask 0\nword -|0|-|-|-|own 0|ask 0\nargs --nick me\n");

   launch(16, "NETPLAY_CONNECT", "h", "NETPLAY_OWN_PASSWORD", "true", NULL);
   expect("the password set here, for an unknown launcher",
         "log 5 [ENV] NETPLAY_OWN_PASSWORD ignored:"
         " not from a known launcher.\n"
         "ask 0\nword h|0|-|||own 0|ask 0\n"
         "log 4 [ENV] Netplay: join h.\nargs -C h\n");

   launcher_known  = true;
   launcher_throws = true;
   launch(16, "NETPLAY_CONNECT", "h", "NETPLAY_OWN_PASSWORD", "true", NULL);
   expect("a launcher whose check threw",
         "log 5 [ENV] Derivation failed: netplayLauncherKnown.\n"
         "log 5 [ENV] NETPLAY_OWN_PASSWORD ignored:"
         " not from a known launcher.\n"
         "ask 0\nword h|0|-|||own 0|ask 0\n"
         "log 4 [ENV] Netplay: join h.\nargs -C h\n");
   launcher_throws = false;

   launcher_asks   = true;
   launch(16, "NETPLAY_CONNECT", "h", "NETPLAY_OWN_PASSWORD", "true", NULL);
   if (word_ask)
      word_ask();
   expect("a known launcher that asks",
         "ask 0\nword h|0|-|||own 1|ask 1\n"
         "log 4 [ENV] Netplay: join h, answering with the password set here.\n"
         "args -C h\nask 1\n");
   launcher_asks   = false;
   launcher_known  = false;

   launch(16, "NETPLAY_CONNECT", "h", "NETPLAY_PASSWORD", "secret",
         "NETPLAY_PASSWORD_ROOM", "h|0|", NULL);
   expect("a password given",
         "ask 0\nword h|0|-|secret|h|0||own 0|ask 0\n"
         "log 4 [ENV] Netplay: join h, answering with the password given.\n"
         "args -C h\n");

   android_env_netplay(&java_env, &app, &app, NULL);
   expect("no arguments to fill in",
         "ask 0\nword -|0|-|-|-|own 0|ask 0\n");
}

static void test_session(void)
{
   int64_t now = 1000000;

   dummy_core  = true;
   android_session_poll(now);
   expect("idle", "session idle||||hotkeys-1:109|0||0.000\n");

   dummy_core                          = false;
   content_path                        = "/roms/a game.gb";
   runloop_st.system.info.library_name = "Game Core";
   video_st.av_info.timing.fps         = 59.73;
   android_session_poll(now += 50000);
   expect("not twice in 100 ms", "");
   android_session_poll(now += 50000);
   expect("a game",
         "session active|game_core.so|Game Core|/roms/a game.gb"
         "|hotkeys-1:109|0||59.730\n");
   android_session_poll(now += 100000);
   expect("no change, no call", "");

   menu_st.flags |= MENU_ST_FLAG_ALIVE;
   input_config_binds_changed();
   android_session_poll(now += 100000);
   expect("the menu, its binds not read",
         "session paused|game_core.so|Game Core|/roms/a game.gb"
         "|hotkeys-1:109|1||59.730\n");

   menu_st.flags &= ~MENU_ST_FLAG_ALIVE;
   netplay_on     = true;
   netplay_server = true;
   android_session_poll(now += 100000);
   expect("hosting, with new binds",
         "session active|game_core.so|Game Core|/roms/a game.gb"
         "|hotkeys-2:109|0|host|59.730\n");

   netplay_server    = false;
   android_session_poll(now += 100000);
   expect("not yet connected",
         "session active|game_core.so|Game Core|/roms/a game.gb"
         "|hotkeys-2:109|0||59.730\n");

   netplay_connected = true;
   runloop_st.flags |= RUNLOOP_FLAG_PAUSED;
   content_path      = NULL;
   android_session_poll(now += 100000);
   expect("a client, paused, without content",
         "session paused|game_core.so|Game Core||hotkeys-2:109|0|client"
         "|59.730\n");
}

static void unlock(unsigned id, uint8_t category)
{
   rc_client_achievement_t cheevo;
   memset(&cheevo, 0, sizeof(cheevo));
   cheevo.id          = id;
   cheevo.category    = category;
   cheevo.title       = id == 2 ? NULL : "Title";
   cheevo.description = id == 2 ? NULL : "What to do";
   cheevo.points      = 5;
   cheevo.unlock_time = 1700000000;
   strlcpy(cheevo.badge_name, "00123", sizeof(cheevo.badge_name));
   android_achievement_unlocked(NULL, &cheevo);
}

static void test_achievements(void)
{
   unsigned i;
   int64_t now = 9000000;

   content_path        = "/roms/a game.gb";
   cheevos_game.id     = 77;
   cheevos_game_loaded = true;
   cheevos_hardcore    = 1;
   android_session_poll(now);
   record[0] = '\0';

   unlock(1, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE);
   unlock(9, RC_CLIENT_ACHIEVEMENT_CATEGORY_UNOFFICIAL);
   cheevos_hardcore    = 0;
   cheevos_game_loaded = false;
   unlock(2, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE);
   expect("nothing sent from rcheevos' frame", "");
   android_session_poll(now += 1000);
   expect("the unlocks, at the next poll",
         "unlock 77|1|Title|What to do|00123|5|1|1700000000|/roms/a game.gb\n"
         "unlock 0|2|||00123|5|0|1700000000|/roms/a game.gb\n");
   android_session_poll(now += 1000);
   expect("once each", "");

   for (i = 10; i < 20; i++)
      unlock(i, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE);
   note("queued %u\n", android_achievement_report_count);
   app.reportAchievement = NULL;
   android_session_poll(now += 1000);
   note("queued %u\n", android_achievement_report_count);
   app.reportAchievement = METHOD(3);
   android_session_poll(now += 1000);
   expect("eight at most, dropped without Java's method",
         "queued 8\nqueued 0\n");
}

int main(int argc, char *argv[])
{
   print_record               = argc > 1 && !strcmp(argv[1], "log");
   java.NewStringUTF          = j_new_string;
   java.GetStringUTFChars     = j_get_chars;
   java.ReleaseStringUTFChars = j_release_chars;
   java.DeleteLocalRef        = j_delete_ref;
   java.ExceptionCheck        = j_exception_check;
   java.ExceptionDescribe     = j_exception_clear;
   java.ExceptionClear        = j_exception_clear;
   java.CallObjectMethod      = j_call_object;
   java.CallBooleanMethod     = j_call_boolean;
   java.CallVoidMethod        = j_call_void;
   app.activity               = &activity;
   app.getStringExtra         = METHOD(1);
   app.announceSession        = METHOD(2);
   app.reportAchievement      = METHOD(3);
   app.netplayPasswordAsk     = METHOD(4);
   app.netplayLauncherKnown   = METHOD(5);

   test_launch();
   test_session();
   test_achievements();
   if (local_refs)
   {
      failures++;
      fprintf(stderr, "[FAIL] %d local references left\n", local_refs);
   }
   if (!print_record)
      fprintf(stderr, "%u failed\n", failures);
   return failures != 0;
}
