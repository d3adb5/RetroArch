/* The join a launcher asked to answer a host's password request with
 * the password set here, and no other join.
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
static bool test_netplay_enabled;
static char test_host[512];
static int  test_fails;

void RARCH_LOG(const char *fmt, ...) { }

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

static void test_reset(bool launch_known)
{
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
   netplay_own_password_launch(true);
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
   netplay_own_password_launch(true);
   netplay_own_password_launch(false);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") == NULL);
}

static void test_open_room_uses_it_up(void)
{
   test_reset(true);
   netplay_own_password_launch(true);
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
   netplay_own_password_launch(true);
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
   netplay_own_password_launch(true);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("") == NULL);
   CHECK(netplay_own_password_answer(NULL) == NULL);
   netplay_own_password_refused();
   CHECK(test_pushed == 0);
}

static void test_refused_rejoins_once(void)
{
   test_reset(true);
   netplay_own_password_launch(true);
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
   netplay_own_password_launch(true);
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
   netplay_own_password_launch(true);
   netplay_own_password_join("10.0.0.2", 55435, NULL);
   CHECK(netplay_own_password_answer("secret") != NULL);
   netplay_own_password_refused();
   test_run_task();
   CHECK(string_is_equal(test_host, "10.0.0.2|55435|"));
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
   netplay_own_password_launch(false);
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
   test_environment();

   printf("%s netplay_own_password\n", test_fails ? "FAIL" : "PASS");
   return test_fails ? 1 : 0;
}
