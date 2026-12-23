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
   /* The join in progress may answer with it */
   NETPLAY_OWN_PASSWORD_JOIN,
   /* The join in progress answered with it */
   NETPLAY_OWN_PASSWORD_SENT,
   /* It was refused: the join is being redone */
   NETPLAY_OWN_PASSWORD_REJOIN
};

struct netplay_own_password
{
   unsigned port;
   enum netplay_own_password_state state;
   char server[256];
   char session[64];
   bool launch_known;
};

static struct netplay_own_password netplay_own_password_st;

void netplay_own_password_launch(bool asked)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   st->launch_known = true;
   st->state        = asked
      ? NETPLAY_OWN_PASSWORD_LAUNCH
      : NETPLAY_OWN_PASSWORD_NONE;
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
         st->state     = NETPLAY_OWN_PASSWORD_LAUNCH;
   }

   /* The launch's join is the first; none after it answers by itself */
   st->state = (st->state == NETPLAY_OWN_PASSWORD_LAUNCH)
      ? NETPLAY_OWN_PASSWORD_JOIN
      : NETPLAY_OWN_PASSWORD_NONE;
   st->port  = port;
   strlcpy(st->server, server ? server : "", sizeof(st->server));
   strlcpy(st->session, mitm_session ? mitm_session : "",
         sizeof(st->session));
}

void netplay_own_password_failed(void)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   /* It may have failed before the join was told of */
   st->launch_known = true;
   if (st->state != NETPLAY_OWN_PASSWORD_REJOIN)
      st->state     = NETPLAY_OWN_PASSWORD_NONE;
}

const char *netplay_own_password_answer(const char *own)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   RARCH_LOG("[Netplay] The host asks for a password.\n");

   if (st->state != NETPLAY_OWN_PASSWORD_JOIN)
      return NULL;
   if (!own || !*own)
   {
      st->state = NETPLAY_OWN_PASSWORD_NONE;
      return NULL;
   }

   RARCH_LOG("[Netplay] Answering with the password set here, as the launch asked.\n");
   st->state    = NETPLAY_OWN_PASSWORD_SENT;
   return own;
}

void netplay_own_password_accepted(void)
{
   struct netplay_own_password *st = &netplay_own_password_st;

   if (st->state == NETPLAY_OWN_PASSWORD_SENT)
      st->state = NETPLAY_OWN_PASSWORD_NONE;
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
   struct netplay_own_password *st = &netplay_own_password_st;

   if (st->state != NETPLAY_OWN_PASSWORD_REJOIN)
      return;
   st->state = NETPLAY_OWN_PASSWORD_NONE;

   /* The refused join is taken down by now: this is another session */
   if (netplay_driver_ctl(RARCH_NETPLAY_CTL_IS_ENABLED, NULL))
      return;

   snprintf(host, sizeof(host), "%s|%u|%s",
         st->server, st->port, st->session);
   netplay_driver_ctl(RARCH_NETPLAY_CTL_ENABLE_CLIENT, NULL);
   command_event(CMD_EVENT_NETPLAY_INIT_DIRECT, host);
}

void netplay_own_password_refused(void)
{
   retro_task_t *task;
   struct netplay_own_password *st = &netplay_own_password_st;

   if (st->state != NETPLAY_OWN_PASSWORD_SENT)
      return;
   st->state      = NETPLAY_OWN_PASSWORD_NONE;

   if (!(task = task_init()))
      return;

   RARCH_LOG("[Netplay] The password set here was refused:"
         " joining again to ask for the room's.\n");
   task->handler  = netplay_own_password_rejoin_handler;
   task->callback = netplay_own_password_rejoin_cb;
   st->state      = NETPLAY_OWN_PASSWORD_REJOIN;
   task_queue_push(task);
}
