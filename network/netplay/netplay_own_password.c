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

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <compat/strl.h>
#include <string/stdstring.h>
#include <queues/task_queue.h>

#include "netplay.h"
#include "netplay_own_password.h"

#include "../../command.h"
#include "../../verbosity.h"

enum netplay_own_password_state
{
   NETPLAY_OWN_PASSWORD_NONE = 0,
   /* Asked by the launch, for the join it starts */
   NETPLAY_OWN_PASSWORD_LAUNCH,
   /* The join in progress is the launch's */
   NETPLAY_OWN_PASSWORD_JOIN,
   /* The join in progress answered */
   NETPLAY_OWN_PASSWORD_SENT,
   /* It was refused or dropped: the user is to be asked */
   NETPLAY_OWN_PASSWORD_REJOIN
};

struct netplay_own_password
{
   netplay_own_password_ask_t ask;
   unsigned port;
   enum netplay_own_password_state state;
   char given[128];
   /* The room joined; until the join, the launch's */
   char server[256];
   char session[64];
   bool own;
   bool launch_known;
};

static struct netplay_own_password netplay_own_password_st;

/* No later join gets what the launch said for its own */
static void netplay_own_password_forget(struct netplay_own_password *st)
{
   memset(st->given, 0, sizeof(st->given));
   st->own   = false;
   st->ask   = NULL;
   st->state = NETPLAY_OWN_PASSWORD_NONE;
}

static void netplay_own_password_room(struct netplay_own_password *st,
      const char *server, unsigned port, const char *session)
{
   st->port = port;
   strlcpy(st->server, server ? server : "", sizeof(st->server));
   strlcpy(st->session, session ? session : "", sizeof(st->session));
}

/* "server|port|session" */
static void netplay_own_password_room_name(
      const struct netplay_own_password *st, char *s, size_t len)
{
   snprintf(s, len, "%s|%u|%s", st->server, st->port, st->session);
}

/* Whether a join is of the room the launch named */
static bool netplay_own_password_room_is(
      const struct netplay_own_password *st,
      const char *server, unsigned port, const char *session)
{
   return !*st->server
      || (  string_is_equal(st->server, server ? server : "")
         && (!st->port || st->port == port)
         && string_is_equal(st->session, session ? session : ""));
}

void netplay_own_password_launch(const netplay_own_password_word_t *word)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   netplay_own_password_forget(st);
   st->launch_known = true;
   if (!word)
      return;

   netplay_own_password_room(st, word->server, word->port, word->session);
   st->own          = word->own;
   st->ask          = word->ask;
   if (word->given && *word->given)
   {
      char room[512];
      netplay_own_password_room_name(st, room, sizeof(room));
      if (word->given_room && string_is_equal(word->given_room, room))
         strlcpy(st->given, word->given, sizeof(st->given));
      else
         RARCH_WARN("[Netplay] The password the launch gave is not for the room it joins: ignored.\n");
   }
   if (st->own || st->ask || *st->given)
      st->state     = NETPLAY_OWN_PASSWORD_LAUNCH;
}

void netplay_own_password_join(const char *server, unsigned port,
      const char *mitm_session)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   if (!st->launch_known)
   {
      const char *env  = getenv("RETROARCH_NETPLAY_OWN_PASSWORD");

      st->launch_known = true;
      if (env && *env && !string_is_equal(env, "0"))
      {
         netplay_own_password_word_t word = {0};
         word.own      = true;
         netplay_own_password_launch(&word);
      }
   }

   /* The launch's join is the first, and of its room: when its content
    * did not load, the first may be another. None after it answers by
    * itself. */
   if (     st->state == NETPLAY_OWN_PASSWORD_LAUNCH
         && netplay_own_password_room_is(st, server, port, mitm_session))
      st->state = NETPLAY_OWN_PASSWORD_JOIN;
   else
      netplay_own_password_forget(st);
   netplay_own_password_room(st, server, port, mitm_session);
}

void netplay_own_password_failed(void)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   /* It may have failed before the join was told of */
   st->launch_known = true;
   if (st->state != NETPLAY_OWN_PASSWORD_REJOIN)
      netplay_own_password_forget(st);
}

const char *netplay_own_password_answer(const char *own)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   RARCH_LOG("[Netplay] The host asks for a password.\n");

   if (st->state != NETPLAY_OWN_PASSWORD_JOIN)
      return NULL;
   if (*st->given)
   {
      RARCH_LOG("[Netplay] Answering with the password the launch gave.\n");
      st->state = NETPLAY_OWN_PASSWORD_SENT;
      return st->given;
   }
   if (st->own && own && *own)
   {
      RARCH_LOG("[Netplay] Answering with the password set here, as the launch asked.\n");
      st->state = NETPLAY_OWN_PASSWORD_SENT;
      return own;
   }
   /* Nothing to answer with: the launcher asks, or the dialog does */
   if (!st->ask)
      netplay_own_password_forget(st);
   return NULL;
}

void netplay_own_password_accepted(void)
{
   netplay_own_password_forget(&netplay_own_password_st);
}

static void netplay_own_password_rejoin_handler(retro_task_t *task)
{
   task_set_flags(task, RETRO_TASK_FLG_FINISHED, true);
}

/* Between frames, as a join from the menu is started */
static void netplay_own_password_rejoin_cb(retro_task_t *task,
      void *task_data, void *user_data, const char *err)
{
   char host[512];
   netplay_own_password_ask_t ask;
   struct netplay_own_password *st = &netplay_own_password_st;

   if (st->state != NETPLAY_OWN_PASSWORD_REJOIN)
      return;
   ask = st->ask;
   netplay_own_password_forget(st);

   /* The refused join is taken down by now: this is another session */
   if (netplay_driver_ctl(RARCH_NETPLAY_CTL_IS_ENABLED, NULL))
      return;

   if (ask && ask())
   {
      RARCH_LOG("[Netplay] The launcher asks for the room's password.\n");
      command_event(CMD_EVENT_QUIT, NULL);
      return;
   }

   RARCH_LOG("[Netplay] Joining again to ask for the room's password.\n");
   netplay_own_password_room_name(st, host, sizeof(host));
   netplay_driver_ctl(RARCH_NETPLAY_CTL_ENABLE_CLIENT, NULL);
   command_event(CMD_EVENT_NETPLAY_INIT_DIRECT, host);
}

/* Has the user asked once this join is taken down */
static bool netplay_own_password_push(struct netplay_own_password *st)
{
   retro_task_t *task = task_init();

   if (!task)
   {
      netplay_own_password_forget(st);
      return false;
   }

   memset(st->given, 0, sizeof(st->given));
   task->handler  = netplay_own_password_rejoin_handler;
   task->callback = netplay_own_password_rejoin_cb;
   st->state      = NETPLAY_OWN_PASSWORD_REJOIN;
   task_queue_push(task);
   return true;
}

bool netplay_own_password_leave(void)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   return st->state == NETPLAY_OWN_PASSWORD_JOIN
      && st->ask
      && netplay_own_password_push(st);
}

void netplay_own_password_refused(void)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   if (st->state != NETPLAY_OWN_PASSWORD_SENT)
      return;

   RARCH_LOG("[Netplay] The launch's answer was refused.\n");
   netplay_own_password_push(st);
}
