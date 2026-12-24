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

#ifndef __RARCH_NETPLAY_OWN_PASSWORD_H
#define __RARCH_NETPLAY_OWN_PASSWORD_H

#include <stddef.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* A launcher may ask that the join it starts answers a host's password
 * request with the netplay password set here, for rooms known to share
 * it, instead of the dialog. Only that join does: any other host would
 * be handed a hash of the password to guess at. A refused answer redoes
 * the join once, with the dialog.
 *
 * Asked by the Android launch extra NETPLAY_OWN_PASSWORD (a known
 * launcher's only: the room gets a hash of it), or elsewhere by
 * the environment variable RETROARCH_NETPLAY_OWN_PASSWORD for the first
 * join of the run.
 *
 * A launcher may instead give that one join the room's password (launch
 * extra NETPLAY_PASSWORD). It is kept here alone, until it is accepted,
 * refused or not asked for: never in the configuration nor in a log.
 * It comes with its room's address, and only that room is answered: a
 * launch whose game never loads leaves nothing to a room joined later.
 *
 * A launcher that asks the user itself (NETPLAY_PASSWORD_ASK) is told
 * where the dialog would open for the launch's join, and RetroArch
 * quits; it opens after all when the launcher cannot be told. */

/* Tells the launcher to ask the user: false when it could not be told */
typedef bool (*netplay_own_password_ask_t)(void);

typedef struct netplay_own_password_word
{
   /* The room the launch joins; its word is for no other. A NULL or
    * empty server is any room, port 0 any port. */
   const char *server;
   const char *session;
   /* Answer with this one, which wins, when @given_room is that room:
    * "server|port|session" */
   const char *given;
   const char *given_room;
   /* How to tell a launcher that asks the user itself */
   netplay_own_password_ask_t ask;
   unsigned port;
   /* Answer with the password set here */
   bool own;
} netplay_own_password_word_t;

/* The launch's word. One that asks for nothing (or NULL) takes an
 * earlier launch's back. Nothing of it is borrowed. */
void netplay_own_password_launch(const netplay_own_password_word_t *word);

/* A join starts. */
void netplay_own_password_join(const char *server, unsigned port,
      const char *mitm_session);

/* Netplay did not start: a launch's word does not pass to a later join. */
void netplay_own_password_failed(void);

/* The host asks for a password: what this join answers with, @own or
 * the one given, valid until the next call here. NULL when the user is
 * to be asked. */
const char *netplay_own_password_answer(const char *own);

/* The user is to be asked: true when the launcher does it, and this
 * join is to be dropped. */
bool netplay_own_password_leave(void);

/* The host went on to its info, so whatever was sent passed. */
void netplay_own_password_accepted(void);

/* The host hung up where it does on a wrong password. */
void netplay_own_password_refused(void);

RETRO_END_DECLS

#endif
