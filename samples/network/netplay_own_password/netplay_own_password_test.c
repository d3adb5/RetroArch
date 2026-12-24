/* The join a launcher asked to answer a host's password request with
 * the password set here or with one it gave, and no other join; and the
 * launcher that asks the user itself.
 *
 * network/netplay/netplay_own_password.c is compiled in as it ships;
 * the task queue, the command and netplay's control are stand-ins that
 * record what was asked of them. */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <boolean.h>
#include <compat/strl.h>
#include <string/stdstring.h>

#include "../../../network/netplay/netplay_own_password.c"

static retro_task_t test_task;
static int  test_pushed;
static int  test_enabled_client;
static int  test_commands;
static int  test_quits;
static int  test_asked;
static bool test_ask_works;
static char test_log[1024];
static bool test_netplay_enabled;
static char test_host[512];
static int  test_fails;

void RARCH_WARN(const char *fmt, ...)
{
   va_list ap;
   size_t _len = strlen(test_log);
   va_start(ap, fmt);
   vsnprintf(test_log + _len, sizeof(test_log) - _len, fmt, ap);
   va_end(ap);
}

void RARCH_LOG(const char *fmt, ...)
{
   va_list ap;
   size_t _len = strlen(test_log);
   va_start(ap, fmt);
   vsnprintf(test_log + _len, sizeof(test_log) - _len, fmt, ap);
   va_end(ap);
}

retro_task_t *task_init(void)
{
   memset(&test_task, 0, sizeof(test_task));
   return &test_task;
}

bool task_queue_push(retro_task_t *task)
{
   test_pushed++;
   return true;
}

void task_set_flags(retro_task_t *task, uint8_t flags, bool set) { }

bool netplay_driver_ctl(enum rarch_netplay_ctl_state state, void *data)
{
   if (state == RARCH_NETPLAY_CTL_IS_ENABLED)
      return test_netplay_enabled;
   if (state == RARCH_NETPLAY_CTL_ENABLE_CLIENT)
      test_enabled_client++;
   return true;
}

bool command_event(enum event_command action, void *data)
{
   if (action == CMD_EVENT_QUIT)
      test_quits++;
   if (action == CMD_EVENT_NETPLAY_INIT_DIRECT)
   {
      test_commands++;
      strlcpy(test_host, (const char*)data, sizeof(test_host));
   }
   return true;
}

#define CHECK(cond) do { \
   if (!(cond)) \
   { \
      printf("[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      test_fails++; \
   } \
} while (0)

/* A launch for whatever room is joined first */
static void test_launch(bool own, const char *given,
      netplay_own_password_ask_t ask)
{
   netplay_own_password_word_t word = {0};
   word.own        = own;
   word.given      = given;
   word.given_room = "|0|";
   word.ask        = ask;
   netplay_own_password_launch(&word);
}

/* A launch that joins this room, with a password for that one */
static void test_launch_room(const char *server, unsigned port,
      const char *session, const char *given, const char *given_room)
{
   netplay_own_password_word_t word = {0};
   word.own        = !given;
   word.server     = server;
   word.port       = port;
   word.session    = session;
   word.given      = given;
   word.given_room = given_room;
   netplay_own_password_launch(&word);
}

static void test_reset(bool launch_known)
{
   test_quits           = 0;
   test_asked           = 0;
   test_ask_works       = true;
   *test_log            = '\0';
   memset(&netplay_own_password_st, 0, sizeof(netplay_own_password_st));
   netplay_own_password_st.launch_known = launch_known;
   test_pushed          = 0;
   test_enabled_client  = 0;
   test_commands        = 0;
   test_netplay_enabled = false;
   test_host[0]         = '\0';
}

/* What the task queue does with the pushed task, between frames */
static void test_run_task(void)
{
   test_task.handler(&test_task);
   test_task.callback(&test_task, NULL, NULL, NULL);
}

static void test_launch_join_answers(void)
{
   const char *own = "secret";

   test_reset(true);
   test_launch(true, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer(own) == own);

   /* accepted: a later hangup is not a refusal */
   netplay_own_password_accepted();
   netplay_own_password_refused();
   CHECK(test_pushed == 0);

   /* a join after the launch's asks the user */
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer(own) == NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 0);
}

static void test_not_asked(void)
{
   test_reset(true);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 0);

   /* a launch that does not ask takes an earlier one's word back */
   test_reset(true);
   test_launch(true, NULL, NULL);
   test_launch(false, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);
}

static void test_open_room_uses_it_up(void)
{
   test_reset(true);
   test_launch(true, NULL, NULL);
   /* the launch's join: its host asks for nothing */
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);
}

/* Netplay that fails before its join is told of: the next join asks */
static void test_failed_start_uses_it_up(void)
{
   static char on[] = "RETROARCH_NETPLAY_OWN_PASSWORD=1";

   test_reset(true);
   test_launch(true, NULL, NULL);
   netplay_own_password_failed();
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);

   test_reset(false);
   putenv(on);
   netplay_own_password_failed();
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);
}

static void test_nothing_set(void)
{
   test_reset(true);
   test_launch(true, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("") == NULL);
   CHECK(netplay_own_password_answer(NULL) == NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 0);
}

static void test_refused_rejoins_once(void)
{
   test_reset(true);
   test_launch(true, NULL, NULL);
   netplay_own_password_join("relay.example", 5001, "c2Vzc2lvbg==");
   CHECK(netplay_own_password_answer("secret") != NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 1);
   netplay_own_password_refused();
   CHECK(test_pushed == 1);

   test_run_task();
   CHECK(test_enabled_client == 1);
   CHECK(test_commands == 1);
   CHECK(string_is_equal(test_host, "relay.example|5001|c2Vzc2lvbg=="));

   /* the join redone asks the user, and is not redone again */
   netplay_own_password_join("relay.example", 5001, "c2Vzc2lvbg==");
   CHECK(netplay_own_password_answer("secret") == NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 1);

   /* a stale task does nothing */
   test_run_task();
   CHECK(test_commands == 1);
}

static void test_rejoin_leaves_another_session(void)
{
   test_reset(true);
   test_launch(true, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") != NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 1);

   test_netplay_enabled = true;
   test_run_task();
   CHECK(test_commands == 0);
   CHECK(string_is_equal(test_host, ""));
}

static void test_direct_join_has_no_session(void)
{
   test_reset(true);
   test_launch(true, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") != NULL);
   netplay_own_password_refused();
   test_run_task();
   CHECK(string_is_equal(test_host, "10.0.0.2|55435|"));
}

static bool test_ask(void)
{
   test_asked++;
   return test_ask_works;
}

/* Whether the given password is still anywhere in the module */
static bool test_kept(const char *password)
{
   const char *p = (const char*)&netplay_own_password_st;
   size_t len    = strlen(password);
   size_t i;
   for (i = 0; i + len <= sizeof(netplay_own_password_st); i++)
      if (!memcmp(p + i, password, len))
         return true;
   return false;
}

static void test_given_answers_once(void)
{
   test_reset(true);
   test_launch(false, "the-rooms", NULL);
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(string_is_equal(netplay_own_password_answer("mine"), "the-rooms"));
   netplay_own_password_accepted();
   CHECK(!test_kept("the-rooms"));
   CHECK(!strstr(test_log, "the-rooms"));

   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer("mine") == NULL);
}

static void test_given_wins_over_own(void)
{
   test_reset(true);
   test_launch(true, "the-rooms", NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(string_is_equal(netplay_own_password_answer("mine"), "the-rooms"));

   /* an empty one is none */
   test_reset(true);
   test_launch(true, "", NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(string_is_equal(netplay_own_password_answer("mine"), "mine"));
}

/* Unused, it goes: an open room, a failed start, another launch */
static void test_given_is_forgotten(void)
{
   test_reset(true);
   test_launch(false, "the-rooms", test_ask);
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   netplay_own_password_accepted();
   CHECK(!test_kept("the-rooms"));
   CHECK(!netplay_own_password_leave());

   test_reset(true);
   test_launch(false, "the-rooms", NULL);
   netplay_own_password_failed();
   CHECK(!test_kept("the-rooms"));

   test_reset(true);
   test_launch(false, "the-rooms", NULL);
   test_launch(false, NULL, NULL);
   CHECK(!test_kept("the-rooms"));
}

/* No launcher to ask: joined again, with the dialog */
static void test_given_refused_rejoins(void)
{
   test_reset(true);
   test_launch(false, "wrong-one", NULL);
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer("mine") != NULL);
   netplay_own_password_refused();
   CHECK(!test_kept("wrong-one"));
   test_run_task();
   CHECK(test_quits == 0);
   CHECK(string_is_equal(test_host, "203.0.113.9|55435|"));

   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(netplay_own_password_answer("mine") == NULL);
   CHECK(!netplay_own_password_leave());
}

static void test_launcher_asks_when_refused(void)
{
   int own;
   for (own = 0; own < 2; own++)
   {
      test_reset(true);
      test_launch(own, own ? NULL : "wrong-one", test_ask);
      netplay_own_password_join("10.0.0.2", 55435, NULL);
      CHECK(netplay_own_password_answer("mine") != NULL);
      netplay_own_password_refused();
      CHECK(!test_kept("wrong-one"));
      CHECK(test_asked == 0);
      test_run_task();
      CHECK(test_asked == 1);
      CHECK(test_quits == 1);
      CHECK(test_commands == 0);
      CHECK(!strstr(test_log, "wrong-one") && !strstr(test_log, "mine"));
   }
}

/* Nothing to answer with: the launcher asks in the dialog's place */
static void test_launcher_asks_when_needed(void)
{
   int own;
   for (own = 0; own < 2; own++)
   {
      test_reset(true);
      test_launch(own, NULL, test_ask);
      netplay_own_password_join("203.0.113.9", 55435, NULL);
      CHECK(netplay_own_password_answer(own ? "" : "mine") == NULL);
      CHECK(netplay_own_password_leave());
      CHECK(!netplay_own_password_leave());
      test_run_task();
      CHECK(test_asked == 1);
      CHECK(test_quits == 1);
      CHECK(test_commands == 0);
   }
}

/* The dialog after all, once */
static void test_launcher_cannot_be_told(void)
{
   test_reset(true);
   test_ask_works = false;
   test_launch(false, NULL, test_ask);
   netplay_own_password_join("relay.example", 5001, "c2Vzc2lvbg==");
   CHECK(netplay_own_password_answer("mine") == NULL);
   CHECK(netplay_own_password_leave());
   test_run_task();
   CHECK(test_asked == 1);
   CHECK(test_quits == 0);
   CHECK(string_is_equal(test_host, "relay.example|5001|c2Vzc2lvbg=="));

   netplay_own_password_join("relay.example", 5001, "c2Vzc2lvbg==");
   CHECK(netplay_own_password_answer("mine") == NULL);
   CHECK(!netplay_own_password_leave());
}

/* A room picked in the menu later is not the launcher's to ask about */
static void test_later_join_has_the_dialog(void)
{
   test_reset(true);
   test_launch(false, "the-rooms", test_ask);
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   netplay_own_password_join("198.51.100.7", 55435, NULL);
   CHECK(!test_kept("the-rooms"));
   CHECK(netplay_own_password_answer("mine") == NULL);
   CHECK(!netplay_own_password_leave());
}

/* The game did not load, and a room was joined from the menu: it gets
 * neither password, and is not the launcher's to ask about */
static void test_only_the_launchs_room(void)
{
   static const struct { const char *server; unsigned port; const char *session; }
   others[] = {
      { "198.51.100.7",  5001, "c2Vzc2lvbg==" },
      { "relay.example", 5002, "c2Vzc2lvbg==" },
      { "relay.example", 5001, "YW5vdGhlcg==" },
      { "relay.example", 5001, NULL },
      { NULL,            5001, "c2Vzc2lvbg==" }
   };
   size_t i;
   int own;

   for (own = 0; own < 2; own++)
   {
      const char *given = own ? NULL : "the-rooms";
      for (i = 0; i < sizeof(others) / sizeof(others[0]); i++)
      {
         test_reset(true);
         test_launch_room("relay.example", 5001, "c2Vzc2lvbg==",
               given, "relay.example|5001|c2Vzc2lvbg==");
         netplay_own_password_st.ask = test_ask;
         netplay_own_password_join(others[i].server, others[i].port,
               others[i].session);
         CHECK(!test_kept("the-rooms"));
         CHECK(netplay_own_password_answer("mine") == NULL);
         CHECK(!netplay_own_password_leave());
      }

      test_reset(true);
      test_launch_room("relay.example", 5001, "c2Vzc2lvbg==",
            given, "relay.example|5001|c2Vzc2lvbg==");
      netplay_own_password_join("relay.example", 5001, "c2Vzc2lvbg==");
      CHECK(string_is_equal(netplay_own_password_answer("mine"),
               own ? "mine" : "the-rooms"));
   }

   /* a launch that names no port joins on the one set here */
   test_reset(true);
   test_launch_room("10.0.0.2", 0, NULL, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55436, "");
   CHECK(netplay_own_password_answer("mine") != NULL);
}

/* A password that comes with another room's address, or none */
static void test_given_for_another_room(void)
{
   static const char *rooms[] = { NULL, "", "203.0.113.9",
      "203.0.113.9|55435", "203.0.113.9|55436|", "198.51.100.7|55435|",
      "203.0.113.9|55435|c2Vzc2lvbg==" };
   size_t i;
   for (i = 0; i < sizeof(rooms) / sizeof(rooms[0]); i++)
   {
      test_reset(true);
      test_launch_room("203.0.113.9", 55435, NULL, "the-rooms", rooms[i]);
      CHECK(!test_kept("the-rooms"));
      CHECK(strstr(test_log, "ignored") && !strstr(test_log, "the-rooms"));
      netplay_own_password_join("203.0.113.9", 55435, NULL);
      CHECK(netplay_own_password_answer("mine") == NULL);
   }

   test_reset(true);
   test_launch_room("203.0.113.9", 55435, NULL, "the-rooms",
         "203.0.113.9|55435|");
   netplay_own_password_join("203.0.113.9", 55435, NULL);
   CHECK(string_is_equal(netplay_own_password_answer("mine"), "the-rooms"));
   CHECK(!*test_log || !strstr(test_log, "ignored"));

   /* no word at all takes it back */
   netplay_own_password_launch(NULL);
   CHECK(!test_kept("the-rooms"));
}

/* Where no launch says, the environment does, for the first join */
static void test_environment(void)
{
   static char on[]  = "RETROARCH_NETPLAY_OWN_PASSWORD=1";
   static char off[] = "RETROARCH_NETPLAY_OWN_PASSWORD=0";

   test_reset(false);
   putenv(on);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") != NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);

   test_reset(false);
   putenv(off);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);

   /* a launch that said no is not overruled */
   test_reset(false);
   putenv(on);
   test_launch(false, NULL, NULL);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);
}

int main(void)
{
   test_launch_join_answers();
   test_not_asked();
   test_open_room_uses_it_up();
   test_failed_start_uses_it_up();
   test_nothing_set();
   test_refused_rejoins_once();
   test_rejoin_leaves_another_session();
   test_direct_join_has_no_session();
   test_given_answers_once();
   test_given_wins_over_own();
   test_given_is_forgotten();
   test_given_refused_rejoins();
   test_launcher_asks_when_refused();
   test_launcher_asks_when_needed();
   test_launcher_cannot_be_told();
   test_later_join_has_the_dialog();
   test_only_the_launchs_room();
   test_given_for_another_room();
   test_environment();

   printf("%s netplay_own_password\n", test_fails ? "FAIL" : "PASS");
   return test_fails ? 1 : 0;
}
