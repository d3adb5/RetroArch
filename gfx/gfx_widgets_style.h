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

#ifndef _GFX_WIDGETS_STYLE_H
#define _GFX_WIDGETS_STYLE_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "gfx_display.h"

RETRO_BEGIN_DECLS

/* Notices in the look of a style file (notification_style_path), drawn
 * by gfx_widgets_style.c. The widgets hold one call each: true when the
 * notice was drawn here, false (no style) for the widget to draw it. */

struct dispgfx_widget;
struct disp_widget_msg;

/* Main thread: reads the file again if it changed. Called where a
 * notice is about to show, never per frame. */
void gfx_widgets_style_check(void);

/* The widgets' owner: a style read since the last layout waits */
bool gfx_widgets_style_pending(void);
/* The widgets' owner: takes it, and sets the style's sizes */
void gfx_widgets_style_layout(struct dispgfx_widget *p_dispwidget);
void gfx_widgets_style_context_destroy(void);

/* What a style adds to the space between queued notices */
float gfx_widgets_style_gap(const struct dispgfx_widget *p_dispwidget);

bool gfx_widgets_style_regular_msg(struct dispgfx_widget *p_dispwidget,
      gfx_display_t *p_disp, const struct disp_widget_msg *msg,
      void *userdata, unsigned video_dims);
/* @label: the percentage, or the error */
bool gfx_widgets_style_task_msg(struct dispgfx_widget *p_dispwidget,
      gfx_display_t *p_disp, gfx_display_ctx_driver_t *dispctx,
      const struct disp_widget_msg *msg, void *userdata,
      unsigned video_dims, const char *label, size_t label_len);

/* The readouts at the top right. The indicator's @x and @y are the
 * unstyled ones; it returns the width taken, 0 without a style. */
bool gfx_widgets_style_panel(struct dispgfx_widget *p_dispwidget,
      gfx_display_t *p_disp, void *userdata, unsigned video_dims,
      bool shown);
int gfx_widgets_style_indicator(struct dispgfx_widget *p_dispwidget,
      gfx_display_t *p_disp, void *userdata, unsigned video_dims,
      unsigned id, int x, int y, const char *text);

/* The widgets' own; @data and @user_data as in gfx_widget.frame() */

/* @rise: 0 below the screen, 1 in place. Without @centred, at the left. */
bool gfx_widgets_style_message(const void *data, void *user_data,
      const char *msg, size_t len, const char *slot,
      const char *progress, size_t progress_len,
      float rise, float alpha, bool centred);
bool gfx_widgets_style_progress(const void *data, void *user_data,
      const char *msg, size_t len, int progress, float alpha);
bool gfx_widgets_style_volume(const void *data, void *user_data,
      uintptr_t icon, unsigned icon_size, unsigned width, unsigned height,
      bool mute, float percent, const char *percent_label,
      const char *db_label, float alpha, float text_alpha);
bool gfx_widgets_style_screenshot(const void *data, void *user_data,
      uintptr_t texture, unsigned dims, unsigned thumbnail_dims,
      const char *name, bool state_slot, float y, unsigned *video_height);
bool gfx_widgets_style_achievement(const void *data, void *user_data,
      uintptr_t badge, const char *title, const char *subtitle,
      int x, int y, unsigned width, unsigned height, float unfold);
bool gfx_widgets_style_tracker(const void *data, void *user_data,
      const char *text, unsigned y, unsigned width, unsigned height,
      unsigned spacing, unsigned padding,
      const uint16_t *char_width, unsigned fixed_char_width);
bool gfx_widgets_style_cheevos_status(const void *data, void *user_data,
      const char *text, unsigned y, unsigned width, unsigned height,
      unsigned spacing, unsigned padding);
bool gfx_widgets_style_ping(const void *data, void *user_data,
      const char *text, size_t len);

/* The load content animation keeps its shape and takes the colours.
 * True: the styled @base is in @scratch. */
bool gfx_widgets_style_load_tint(const float *base, float alpha,
      float *scratch);
void gfx_widgets_style_load_text(unsigned *name, unsigned *system);

RETRO_END_DECLS

#endif
