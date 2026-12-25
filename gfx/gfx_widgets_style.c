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

/* Included by gfx_widgets.c */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <compat/strl.h>
#include <file/file_path.h>
#include <retro_atomic.h>
#include <retro_miscellaneous.h>
#include <streams/file_stream.h>
#include <string/stdstring.h>

#include "gfx_animation.h"
#include "gfx_display.h"
#include "gfx_surface.h"
#include "gfx_widgets.h"
#include "gfx_widgets_style.h"
#include "font_driver.h"
#include "video_driver.h"
#include "../configuration.h"
#include "../msg_hash.h"

/* Radius of the corner mask's disc, in texels */
#define WIDGET_STYLE_MASK_RADIUS 32
#define WIDGET_STYLE_FILE_MAX    4096
/* The message font's size at scale 1, as gfx_widgets_layout() has it */
#define WIDGET_STYLE_FONT_SIZE   20.0f
/* First of the leaderboard trackers' fixed width characters */
#define WIDGET_STYLE_FIXED_FIRST ','
#define WIDGET_STYLE_FIXED_LAST  ':'

typedef struct
{
   uint32_t background;      /* 0xRRGGBB, as all of them */
   uint32_t text;
   uint32_t text_secondary;
   uint32_t accent;
   float opacity;
   float corner;             /* dp */
   float text_size;          /* sp: the message font's size, the dp's measure */
   bool enabled;
   bool pill;                /* one-line notices round-ended */
} widget_style_t;

/* The widgets' owner's, taken at layout, with its sizes in pixels */
static widget_style_t widget_style;
static unsigned widget_style_corner;
static unsigned widget_style_inset;    /* kept from the screen's edges */
static unsigned widget_style_spacing;  /* between notices */
/* A white disc, the corners of widget_style_box() */
static gfx_surface_t *widget_style_mask;

/* Written by the main thread while widget_style_ready is 0, taken by
 * the owner, which clears it */
static widget_style_t widget_style_next;
static retro_atomic_int_t widget_style_ready = RETRO_ATOMIC_INT_INITIALIZER(0);
/* The main thread's: what the file was when last read */
static char    widget_style_path[PATH_MAX_LENGTH];
static int64_t widget_style_mtime = -1;
static int64_t widget_style_size  = -1;

/* The file */

static uint32_t widget_style_parse_rgb(const char *value, uint32_t fallback)
{
   char *end;
   unsigned long rgb;

   if (*value == '#')
      value++;
   else if (value[0] == '0' && (value[1] == 'x' || value[1] == 'X'))
      value += 2;
   if (strspn(value, "0123456789abcdefABCDEF") != 6)
      return fallback;
   rgb = strtoul(value, &end, 16);
   return *end ? fallback : (uint32_t)rgb;
}

static float widget_style_parse_number(const char *value,
      float lowest, float highest, float fallback)
{
   char *end;
   float number = (float)strtod(value, &end);
   if (end == value || *end || !(number >= lowest && number <= highest))
      return fallback;
   return number;
}

/* key = value lines, '#' comments, values quoted or not. A later
 * version is read for the keys known here; without a version the style
 * is off. A bad value leaves the default. */
static void widget_style_parse(widget_style_t *style, char *text)
{
   bool enabled          = false;
   float version         = 0.0f;
   char *line            = text;

   style->background     = 0x2B2930;
   style->text           = 0xE6E1E5;
   style->text_secondary = 0xCAC4D0;
   style->accent         = 0xD0BCFF;
   style->opacity        = 92.0f;
   style->corner         = 16.0f;
   style->text_size      = 15.0f;
   style->pill           = true;

   while (line && *line)
   {
      char *value, *end;
      char *key  = line;
      char *next = strchr(line, '\n');

      if (next)
         *next++ = '\0';
      line       = next;

      while (*key == ' ' || *key == '\t')
         key++;
      if (*key == '#' || !(value = strchr(key, '=')))
         continue;
      end        = value++;
      while (end > key && (end[-1] == ' ' || end[-1] == '\t'))
         end--;
      *end       = '\0';
      while (*value == ' ' || *value == '\t')
         value++;
      end        = value + strlen(value);
      while (end > value
            && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
         end--;
      if (end - value >= 2 && *value == '"' && end[-1] == '"')
      {
         value++;
         end--;
      }
      *end       = '\0';

      if (string_is_equal(key, "version"))
         version               = widget_style_parse_number(value,
               1.0f, 1000.0f, version);
      else if (string_is_equal(key, "enabled"))
         enabled               = string_is_equal(value, "true");
      else if (string_is_equal(key, "background"))
         style->background     = widget_style_parse_rgb(value,
               style->background);
      else if (string_is_equal(key, "background_opacity"))
         style->opacity        = widget_style_parse_number(value,
               0.0f, 100.0f, style->opacity);
      else if (string_is_equal(key, "text"))
         style->text           = widget_style_parse_rgb(value, style->text);
      else if (string_is_equal(key, "text_secondary"))
         style->text_secondary = widget_style_parse_rgb(value,
               style->text_secondary);
      else if (string_is_equal(key, "accent"))
         style->accent         = widget_style_parse_rgb(value, style->accent);
      else if (string_is_equal(key, "corner_dp"))
         style->corner         = widget_style_parse_number(value,
               0.0f, 64.0f, style->corner);
      else if (string_is_equal(key, "pill"))
         style->pill           = !string_is_equal(value, "false");
      else if (string_is_equal(key, "text_sp"))
         style->text_size      = widget_style_parse_number(value,
               8.0f, 32.0f, style->text_size);
   }

   style->opacity       /= 100.0f;
   style->enabled        = enabled && version >= 1.0f;
}

void gfx_widgets_style_check(void)
{
   settings_t *settings = config_get_ptr();
   const char *path     = settings
         ? settings->paths.path_notification_style : "";
   int64_t mtime        = -1;
   int64_t size         = -1;

   /* The owner has not taken the last one yet: again next time */
   if (retro_atomic_load_acquire_int(&widget_style_ready))
      return;

   if (*path && path_get_mtime(path, &mtime))
      size  = path_get_size(path);
   else
      mtime = -1;

   if (     mtime == widget_style_mtime
         && size  == widget_style_size
         && string_is_equal(widget_style_path, path))
      return;

   strlcpy(widget_style_path, path, sizeof(widget_style_path));
   widget_style_mtime = mtime;
   widget_style_size  = size;

   memset(&widget_style_next, 0, sizeof(widget_style_next));
   if (size > 0 && size <= WIDGET_STYLE_FILE_MAX)
   {
      void *buf   = NULL;
      int64_t len = 0;
      if (filestream_read_file(path, &buf, &len) && buf)
         widget_style_parse(&widget_style_next, (char*)buf);
      free(buf);
   }
   retro_atomic_store_release_int(&widget_style_ready, 1);
}

bool gfx_widgets_style_pending(void)
{
   return retro_atomic_load_acquire_int(&widget_style_ready) != 0;
}

/* Drawing */

static void widget_style_load_mask(void)
{
   unsigned x, y;
   const unsigned size       = WIDGET_STYLE_MASK_RADIUS * 2;
   struct texture_image *img = (struct texture_image*)
         calloc(1, sizeof(*img));

   if (!img)
      return;
   if (!(img->pixels = (uint32_t*)malloc(size * size * sizeof(uint32_t))))
   {
      free(img);
      return;
   }
   img->width         = size;
   img->height        = size;
   img->supports_rgba = gfx_surface_wants_rgba();

   for (y = 0; y < size; y++)
   {
      for (x = 0; x < size; x++)
      {
         float dx    = (float)x + 0.5f - WIDGET_STYLE_MASK_RADIUS;
         float dy    = (float)y + 0.5f - WIDGET_STYLE_MASK_RADIUS;
         float cover = WIDGET_STYLE_MASK_RADIUS + 0.5f
               - sqrtf(dx * dx + dy * dy);
         uint32_t a  = (cover >= 1.0f) ? 0xFF
               : (cover <= 0.0f) ? 0
               : (uint32_t)(cover * 255.0f + 0.5f);
         /* White: the channel order does not matter */
         img->pixels[y * size + x] = (a << 24) | 0xFFFFFF;
      }
   }

   gfx_surface_submit_image(
         gfx_surface_still(&widget_style_mask, TEXTURE_FILTER_LINEAR), img);
}

void gfx_widgets_style_context_destroy(void)
{
   gfx_surface_free(widget_style_mask);
   widget_style_mask = NULL;
}

void gfx_widgets_style_layout(dispgfx_widget_t *p_dispwidget)
{
   float dp;

   if (retro_atomic_load_acquire_int(&widget_style_ready))
   {
      widget_style = widget_style_next;
      retro_atomic_store_release_int(&widget_style_ready, 0);
   }
   if (!widget_style.enabled)
      return;

   if (!widget_style_mask)
      widget_style_load_mask();

   /* The style's text size is the message font's: its dp follow */
   dp                   = p_dispwidget->last_scale_factor
         * WIDGET_STYLE_FONT_SIZE / widget_style.text_size;
   widget_style_corner  = (unsigned)(widget_style.corner * dp + 0.5f);
   widget_style_inset   = (unsigned)(12.0f * dp + 0.5f);
   widget_style_spacing = (unsigned)(6.0f * dp + 0.5f);
   p_dispwidget->msg_queue_rect_start_x = widget_style_inset;
}

float gfx_widgets_style_gap(const dispgfx_widget_t *p_dispwidget)
{
   if (!widget_style.enabled)
      return 0.0f;
   return (float)widget_style_spacing
         - (float)p_dispwidget->divider_width_1px;
}

static float *widget_style_tint(float *color, uint32_t rgb, float alpha)
{
   unsigned i;
   for (i = 0; i < 16; i += 4)
   {
      color[i]     = HEX_R(rgb);
      color[i + 1] = HEX_G(rgb);
      color[i + 2] = HEX_B(rgb);
      color[i + 3] = alpha;
   }
   return color;
}

static uint32_t widget_style_text(uint32_t rgb, float alpha)
{
   return (rgb << 8) | (uint32_t)(alpha * 255.0f);
}

static unsigned widget_style_round(unsigned height)
{
   return widget_style.pill ? height / 2 : widget_style_corner;
}

/* A box with rounded corners, @radius in pixels */
static void widget_style_box(gfx_display_t *p_disp, void *userdata,
      unsigned video_dims, int x, int y, unsigned width, unsigned height,
      unsigned radius, uint32_t rgb, float alpha)
{
   float color[16];
   math_matrix_4x4 mymat;
   gfx_display_ctx_driver_t *dispctx = p_disp->dispctx;
   uintptr_t mask                    = GFX_SURFACE_HANDLE(widget_style_mask);

   if (!width || !height)
      return;
   if (radius > width / 2)
      radius = width / 2;
   if (radius > height / 2)
      radius = height / 2;
   widget_style_tint(color, rgb, alpha);

   /* The slices do not follow a layout stretched across the output */
   if (     radius < 2
         || !mask
         || !dispctx
         || gfx_display_output_dims(p_disp, video_dims) != video_dims)
   {
      gfx_display_draw_quad(p_disp, userdata, video_dims,
            x, y, VIDEO_SCALE_PACK(width, height), video_dims,
            color, NULL);
      return;
   }

   memset(&mymat, 0, sizeof(mymat));
   if (!dispctx->handles_transform)
      gfx_display_rotate_z(p_disp, &mymat, 1.0f, 0.0f, userdata);

   /* The slice's y is the foot of its top left corner */
   gfx_display_blend_begin(dispctx, userdata);
   gfx_display_draw_texture_slice(p_disp, userdata, video_dims,
         x, y + (int)radius,
         VIDEO_SCALE_PACK(WIDGET_STYLE_MASK_RADIUS * 2,
            WIDGET_STYLE_MASK_RADIUS * 2),
         VIDEO_SCALE_PACK(width, height),
         video_dims, color, WIDGET_STYLE_MASK_RADIUS,
         (float)radius / WIDGET_STYLE_MASK_RADIUS, mask, &mymat);
   gfx_display_blend_end(dispctx, userdata);
}

/* The notices' own surface */
static void widget_style_surface(gfx_display_t *p_disp, void *userdata,
      unsigned video_dims, int x, int y, unsigned width, unsigned height,
      unsigned radius, float alpha)
{
   widget_style_box(p_disp, userdata, video_dims, x, y, width, height,
         radius, widget_style.background, widget_style.opacity * alpha);
}

/* The readouts' see-through black, as without a style */
static void widget_style_readout(gfx_display_t *p_disp, void *userdata,
      unsigned video_dims, int x, int y, unsigned width, unsigned height,
      unsigned radius)
{
   widget_style_box(p_disp, userdata, video_dims, x, y, width, height,
         radius, BG_COLOR_BLACK, DEFAULT_BACKDROP);
}

static void widget_style_icon(gfx_display_t *p_disp, void *userdata,
      unsigned video_dims, uintptr_t texture, unsigned icon_dims,
      float x, float y, float radians, float cosine, float sine,
      uint32_t rgb, float alpha)
{
   float color[16];
   gfx_display_blend_begin(p_disp->dispctx, userdata);
   gfx_widgets_draw_icon(userdata, p_disp, video_dims, icon_dims, texture,
         x, y, radians, cosine, sine, widget_style_tint(color, rgb, alpha));
   gfx_display_blend_end(p_disp->dispctx, userdata);
}

static void widget_style_scissor_end(gfx_display_t *p_disp,
      gfx_display_ctx_driver_t *dispctx, void *userdata, unsigned video_dims)
{
   if (dispctx && dispctx->scissor_end)
      dispctx->scissor_end(userdata,
            gfx_display_output_dims(p_disp, video_dims));
}

/* The message queue */

bool gfx_widgets_style_regular_msg(dispgfx_widget_t *p_dispwidget,
      gfx_display_t *p_disp, const disp_widget_msg_t *msg, void *userdata,
      unsigned video_dims)
{
   gfx_widget_font_data_t *font = &p_dispwidget->gfx_widget_fonts.msg_queue;
   bool one_line                = (msg->flags & DISPWIDG_FLAG_SMALL) != 0;
   unsigned icon_size           = p_dispwidget->msg_queue_icon_size_x;
   unsigned height              = p_dispwidget->msg_queue_height;
   unsigned x                   = p_dispwidget->msg_queue_rect_start_x;
   float y                      = VIDEO_SCALE_H(video_dims) - msg->offset_y;
   float text_y;

   if (!widget_style.enabled)
      return false;

   if (one_line)
   {
      icon_size /= 2;
      height    /= 2;
      text_y     = y + p_dispwidget->msg_queue_height / 4.25f
            + font->line_centre_offset;
   }
   else
      text_y     = y + (height - msg->layout.text_height) / 2.0f
            + font->line_ascender;

   widget_style_surface(p_disp, userdata, video_dims, x, y,
         p_dispwidget->simple_widget_padding + msg->width + icon_size, height,
         one_line ? widget_style_round(height) : widget_style_corner,
         msg->alpha);

   gfx_widgets_draw_text_len(font, msg->msg, msg->msg_len,
         one_line
            ? p_dispwidget->msg_queue_task_text_start_x
            : p_dispwidget->msg_queue_regular_text_start,
         text_y, video_dims, widget_style_text(widget_style.text, msg->alpha),
         TEXT_ALIGN_LEFT, true);

   if (p_dispwidget->flags & DISPGFX_WIDGET_FLAG_MSG_QUEUE_HAS_ICONS)
   {
      /* For warnings and errors, flip the 'i' upside down so it becomes '!' */
      bool invert  = (msg->flags & (  DISPWIDG_FLAG_CATEGORY_WARNING
                                    | DISPWIDG_FLAG_CATEGORY_ERROR)) != 0;
      uint32_t rgb = widget_style.accent;

      if (msg->flags & DISPWIDG_FLAG_CATEGORY_WARNING)
         rgb       = ICON_COLOR_YELLOW;
      else if (msg->flags & DISPWIDG_FLAG_CATEGORY_ERROR)
         rgb       = ICON_COLOR_RED;
      else if (msg->flags & DISPWIDG_FLAG_CATEGORY_SUCCESS)
         rgb       = ICON_COLOR_GREEN;

      widget_style_icon(p_disp, userdata, video_dims,
            GFX_SURFACE_HANDLE(p_dispwidget->gfx_widgets_icons_textures[
               MENU_WIDGETS_ICON_INFO]),
            VIDEO_SCALE_PACK(icon_size, icon_size),
            x + p_dispwidget->msg_queue_height / 10.0f,
            y - p_dispwidget->msg_queue_icon_offset_y,
            invert ? M_PI : 0.0f, invert ? -1.0f : 1.0f, 0.0f,
            rgb, msg->alpha);
   }
   return true;
}

bool gfx_widgets_style_task_msg(dispgfx_widget_t *p_dispwidget,
      gfx_display_t *p_disp, gfx_display_ctx_driver_t *dispctx,
      const disp_widget_msg_t *msg, void *userdata, unsigned video_dims,
      const char *label, size_t label_len)
{
   gfx_widget_font_data_t *font = &p_dispwidget->gfx_widget_fonts.msg_queue;
   unsigned msg_height          = p_dispwidget->msg_queue_height;
   unsigned height              = msg_height / 2;
   unsigned radius              = widget_style_round(height);
   unsigned x                   = p_dispwidget->msg_queue_rect_start_x;
   unsigned y                   = VIDEO_SCALE_H(video_dims) - msg->offset_y;
   unsigned width               = p_dispwidget->simple_widget_padding
         + msg->width + p_dispwidget->msg_queue_icon_size_x / 2
         + (unsigned)(font->glyph_width * label_len);
   unsigned icon                = MENU_WIDGETS_ICON_CHECK;
   uint32_t icon_rgb            = ICON_COLOR_GREEN;
   float radians                = 0.0f;
   float text_y                 = y + msg_height / 4.25f
         + font->line_centre_offset;
   uint32_t text_color;

   if (!widget_style.enabled)
      return false;

   text_color = widget_style_text(widget_style.text, msg->alpha);
   widget_style_surface(p_disp, userdata, video_dims, x, y, width, height,
         radius, msg->alpha);

   if (!(msg->flags & DISPWIDG_FLAG_TASK_FINISHED))
   {
      /* Progress: the accent, faint, over the part done */
      if (msg->task_progress > 0 && msg->task_progress <= 100)
      {
         gfx_display_scissor_begin(p_disp, userdata, video_dims, x, y,
               VIDEO_SCALE_PACK(width * msg->task_progress / 100, height));
         widget_style_box(p_disp, userdata, video_dims, x, y, width, height,
               radius, widget_style.accent, 0.16f * msg->alpha);
         gfx_display_flush_batch(p_disp);
         widget_style_scissor_end(p_disp, dispctx, userdata, video_dims);
      }
      icon     = MENU_WIDGETS_ICON_HOURGLASS;
      icon_rgb = widget_style.text_secondary;
      radians  = msg->hourglass_rotation;
   }
   else if (msg->flags & DISPWIDG_FLAG_POSITIVE)
      icon     = MENU_WIDGETS_ICON_ADD;
   else if (msg->flags & (DISPWIDG_FLAG_NEGATIVE | DISPWIDG_FLAG_TASK_ERROR))
   {
      icon     = MENU_WIDGETS_ICON_EXIT;
      icon_rgb = ICON_COLOR_RED;
   }

   widget_style_icon(p_disp, userdata, video_dims,
         GFX_SURFACE_HANDLE(p_dispwidget->gfx_widgets_icons_textures[icon]),
         VIDEO_SCALE_PACK(msg_height / 2.5f, msg_height / 2.5f),
         x + msg_height / 12.0f + msg_height / WIDGET_STYLE_FONT_SIZE,
         y + msg_height / WIDGET_STYLE_FONT_SIZE,
         radians, cosf(radians), sinf(radians), icon_rgb, msg->alpha);

   /* A new title slides in over the last one */
   if (msg->msg_new)
   {
      gfx_widgets_flush_text(video_dims, font);
      gfx_display_scissor_begin(p_disp, userdata, video_dims, x, y,
            VIDEO_SCALE_PACK(width, height));
      gfx_widgets_draw_text_len(font, msg->msg_new, msg->layout.msg_new_len,
            p_dispwidget->msg_queue_task_text_start_x,
            text_y - msg_height / 2.0f + msg->msg_transition_animation,
            video_dims, text_color, TEXT_ALIGN_LEFT, true);
   }
   gfx_widgets_draw_text_len(font, msg->msg, msg->msg_len,
         p_dispwidget->msg_queue_task_text_start_x,
         text_y + msg->msg_transition_animation,
         video_dims, text_color, TEXT_ALIGN_LEFT, true);
   if (msg->msg_new)
   {
      gfx_widgets_flush_text(video_dims, font);
      widget_style_scissor_end(p_disp, dispctx, userdata, video_dims);
   }

   if (label)
      gfx_widgets_draw_text_len(font, label, label_len,
            x + width - font->glyph_width, text_y, video_dims,
            widget_style_text(widget_style.text_secondary, msg->alpha),
            TEXT_ALIGN_RIGHT, true);
   return true;
}

/* The readouts */

bool gfx_widgets_style_panel(dispgfx_widget_t *p_dispwidget,
      gfx_display_t *p_disp, void *userdata, unsigned video_dims, bool shown)
{
   gfx_widget_font_data_t *font = &p_dispwidget->gfx_widget_fonts.regular;
   unsigned padding             = p_dispwidget->simple_widget_padding;
   unsigned height              = p_dispwidget->simple_widget_height;
   const char *text             = p_dispwidget->gfx_widgets_status_text;
   size_t len                   = p_dispwidget->gfx_widgets_status_text_len;
   int width                    = p_dispwidget->status_text_width;
   int right                    = (int)VIDEO_SCALE_W(video_dims)
         - (int)widget_style_inset;
   int text_x;

   if (!widget_style.enabled || !shown)
      return false;

   if (!*text)
   {
      text  = msg_hash_to_str(MENU_ENUM_LABEL_VALUE_NOT_AVAILABLE);
      len   = strlen(text);
      width = 0;
   }
   if (width <= 0)
   {
      width = font_driver_get_message_width(font->font, text, len, 1.0f);
      if (text == p_dispwidget->gfx_widgets_status_text)
         p_dispwidget->status_text_width = width;
   }

   text_x   = right - (int)padding - width;
   widget_style_readout(p_disp, userdata, video_dims,
         text_x - (int)padding, widget_style_inset,
         width + padding * 2, height, height / 2);
   gfx_widgets_draw_text_len(font, text, len, MAX(text_x, 0),
         widget_style_inset + height / 2.0f + font->line_centre_offset,
         video_dims, TEXT_COLOR_INFO, TEXT_ALIGN_LEFT, true);
   return true;
}

int gfx_widgets_style_indicator(dispgfx_widget_t *p_dispwidget,
      gfx_display_t *p_disp, void *userdata, unsigned video_dims,
      unsigned id, int x, int y, const char *text)
{
   gfx_widget_font_data_t *font = &p_dispwidget->gfx_widget_fonts.regular;
   uintptr_t icon               = GFX_SURFACE_HANDLE(
         p_dispwidget->gfx_widgets_icons_textures[id]);
   unsigned height              = p_dispwidget->simple_widget_height;
   unsigned width;

   if (!widget_style.enabled)
      return 0;

   x   -= widget_style_inset;
   y   += widget_style_inset + (y ? widget_style_spacing : 0);

   if (icon)
   {
      width = height * 2;
      widget_style_readout(p_disp, userdata, video_dims, x - (int)width, y,
            width, width, widget_style_corner);
      widget_style_icon(p_disp, userdata, video_dims, icon,
            VIDEO_SCALE_PACK(width, width), x - (int)width, y,
            0.0f, 1.0f, 0.0f, BG_COLOR_WHITE, 1.0f);
   }
   else
   {
      size_t len = strlen(text);
      width      = font_driver_get_message_width(font->font, text, len, 1.0f)
            + p_dispwidget->simple_widget_padding * 2;
      widget_style_readout(p_disp, userdata, video_dims, x - (int)width, y,
            width, height, height / 2);
      gfx_widgets_draw_text_len(font, text, len,
            x - (int)width + (int)p_dispwidget->simple_widget_padding,
            y + height / 2.0f + font->line_centre_offset,
            video_dims, TEXT_COLOR_INFO, TEXT_ALIGN_LEFT, false);
   }
   return width + widget_style_spacing;
}

/* The widgets */

bool gfx_widgets_style_message(const void *data, void *user_data,
      const char *msg, size_t len, const char *slot,
      const char *progress, size_t progress_len,
      float rise, float alpha, bool centred)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_display_t *p_disp                = (gfx_display_t*)
         video_info->disp_userdata;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.msg_queue;
   unsigned video_width                 = VIDEO_SCALE_W(video_info->dims);
   unsigned video_height                = VIDEO_SCALE_H(video_info->dims);
   unsigned padding                     = (unsigned)(font->line_height
         * (2.0f / 3.0f) + 0.5f);
   unsigned height                      = font->line_height * 2;
   int width, text_width;
   float x, y, text_y;

   if (!widget_style.enabled)
      return false;
   if (alpha <= 0.0f)
      return true;

   /* The pill hugs the message and the slot kept beside it */
   text_width = font_driver_get_message_width(font->font, msg, len, 1.0f);
   width      = MAX(text_width, 0) + padding * 2;
   if (slot && *slot)
   {
      int slot_width = font_driver_get_message_width(font->font,
            slot, strlen(slot), 1.0f);
      if (slot_width > 0)
         width += slot_width + padding;
   }
   if (width > (int)video_width)
      width   = video_width;

   x          = centred
         ? (video_width - width) * 0.5f : (float)widget_style_inset;
   y          = video_height - rise * (height + widget_style_inset);
   text_y     = y + height * 0.5f + font->line_centre_offset;

   widget_style_surface(p_disp, video_info->userdata, video_info->dims,
         x, y, width, height, widget_style_round(height), alpha);
   gfx_widgets_draw_text_len(font, msg, len, x + padding, text_y,
         video_info->dims, widget_style_text(widget_style.text, alpha),
         TEXT_ALIGN_LEFT, true);
   if (progress_len)
      gfx_widgets_draw_text_len(font, progress, progress_len,
            x + width - padding, text_y, video_info->dims,
            widget_style_text(widget_style.text_secondary, alpha),
            TEXT_ALIGN_RIGHT, true);

   /* Under the message queue, not over it */
   if (p_dispwidget->current_msgs_size)
      gfx_widgets_flush_text(video_info->dims, font);
   return true;
}

/* A card above the bottom edge, the message over a thin bar */
bool gfx_widgets_style_progress(const void *data, void *user_data,
      const char *msg, size_t len, int progress, float alpha)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_display_t *p_disp                = (gfx_display_t*)
         video_info->disp_userdata;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.regular;
   unsigned video_width                 = VIDEO_SCALE_W(video_info->dims);
   unsigned padding                     = p_dispwidget->simple_widget_padding;
   unsigned line_height                 = font->line_height;
   unsigned bar_height                  = MAX(line_height / 3, 2);
   unsigned width                       = video_width * 0.6f;
   unsigned height                      = padding * 2 + line_height
         + line_height / 2 + bar_height;
   unsigned bar_width                   = width - padding * 2;
   int x                                = (video_width - width) / 2;
   int y                                = (int)VIDEO_SCALE_H(video_info->dims)
         - (int)widget_style_inset - (int)height;
   int bar_y                            = y + height - padding - bar_height;

   if (!widget_style.enabled)
      return false;

   widget_style_surface(p_disp, video_info->userdata, video_info->dims,
         x, y, width, height, widget_style_corner, alpha);
   widget_style_box(p_disp, video_info->userdata, video_info->dims,
         x + padding, bar_y, bar_width, bar_height, bar_height / 2,
         widget_style.text, 0.2f * alpha);
   /* No known progress: the track alone */
   if (progress > 0)
      widget_style_box(p_disp, video_info->userdata, video_info->dims,
            x + padding, bar_y, bar_width * MIN(progress, 100) / 100,
            bar_height, bar_height / 2, widget_style.accent, alpha);
   gfx_widgets_draw_text_len(font, msg, len, x + padding,
         y + padding + line_height * 0.5f + font->line_centre_offset,
         video_info->dims, widget_style_text(widget_style.text, alpha),
         TEXT_ALIGN_LEFT, true);

   if (p_dispwidget->current_msgs_size)
      gfx_widgets_flush_text(video_info->dims, font);
   return true;
}

bool gfx_widgets_style_volume(const void *data, void *user_data,
      uintptr_t icon, unsigned icon_size, unsigned width, unsigned height,
      bool mute, float percent, const char *percent_label,
      const char *db_label, float alpha, float text_alpha)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_display_t *p_disp                = (gfx_display_t*)
         video_info->disp_userdata;
   void *userdata                       = video_info->userdata;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.regular;
   unsigned padding                     = p_dispwidget->simple_widget_padding;
   int left                             = widget_style_inset;
   int top                              = widget_style_inset;

   if (!widget_style.enabled)
      return false;

   /* @alpha fades from DEFAULT_BACKDROP */
   widget_style_surface(p_disp, userdata, video_info->dims, left, top,
         (mute && icon) ? height : width, height, widget_style_corner,
         alpha / DEFAULT_BACKDROP);
   if (icon)
      widget_style_icon(p_disp, userdata, video_info->dims, icon,
            VIDEO_SCALE_PACK(icon_size, icon_size), left, top,
            0.0f, 1.0f, 0.0f, widget_style.text, text_alpha);

   if (mute)
   {
      if (!icon)
         gfx_widgets_draw_text(font, msg_hash_to_str(MSG_AUDIO_MUTED),
               left + width / 2,
               top + height / 2.0f + font->line_centre_offset,
               video_info->dims,
               widget_style_text(widget_style.text, text_alpha),
               TEXT_ALIGN_CENTER, true);
   }
   else
   {
      unsigned line      = font->line_height / 2;
      unsigned bar_y     = height / 2 + line;
      unsigned bar       = MAX(line / 3, 2);
      unsigned bar_width = width - icon_size - padding;
      unsigned text_y    = bar_y / 2.0f + font->line_centre_offset
            + font->line_descender;
      uint32_t track     = widget_style.text;
      uint32_t fill      = widget_style.accent;
      float track_alpha  = 0.2f;

      /* The louder levels keep their warning hues, over the last one */
      if (percent > 1.0f)
      {
         bool loudest    = percent > 2.0f;
         percent        -= loudest ? 2.0f : 1.0f;
         track           = loudest ? ICON_COLOR_YELLOW : fill;
         fill            = loudest ? ICON_COLOR_RED : ICON_COLOR_YELLOW;
         track_alpha     = 1.0f;
      }

      bar_y             += (line - MIN(bar, line)) / 2;
      widget_style_box(p_disp, userdata, video_info->dims,
            left + icon_size, top + bar_y, bar_width, bar, bar / 2,
            track, track_alpha * text_alpha);
      widget_style_box(p_disp, userdata, video_info->dims,
            left + icon_size, top + bar_y,
            MIN(percent, 1.0f) * bar_width, bar, bar / 2,
            fill, text_alpha);
      gfx_widgets_draw_text(font, db_label, left + width - padding,
            top + text_y, video_info->dims,
            widget_style_text(widget_style.text_secondary, text_alpha),
            TEXT_ALIGN_RIGHT, false);
      gfx_widgets_draw_text(font, percent_label, left + icon_size,
            top + text_y, video_info->dims,
            widget_style_text(widget_style.text, text_alpha),
            TEXT_ALIGN_LEFT, false);
   }
   return true;
}

/* A card that hugs its text: at the top left, or centred at the bottom
 * for a state slot, the picture inside a margin */
bool gfx_widgets_style_screenshot(const void *data, void *user_data,
      uintptr_t texture, unsigned dims, unsigned thumbnail_dims,
      const char *name, bool state_slot, float y, unsigned *video_height)
{
   char shown[256];
   gfx_animation_ctx_ticker_t ticker;
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_display_t *p_disp                = (gfx_display_t*)
         video_info->disp_userdata;
   void *userdata                       = video_info->userdata;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.regular;
   unsigned padding                     = p_dispwidget->simple_widget_padding;
   unsigned margin                      = (padding * 3) / 4;
   unsigned height                      = VIDEO_SCALE_H(dims);
   unsigned thumb_height                = VIDEO_SCALE_H(thumbnail_dims);
   int max_width                        = (int)VIDEO_SCALE_W(video_info->dims)
         - (int)widget_style_inset * 2;
   const char *title                    = msg_hash_to_str(state_slot
         ? MSG_STATE_SLOT : MSG_SCREENSHOT_SAVED);
   size_t name_len                      = strlen(name);
   int x                                = widget_style_inset;
   int text_left                        = margin + padding;
   int text_top, width, name_width;
   float gone;

   if (!widget_style.enabled)
      return false;
   /* The slide out reads it */
   *video_height = VIDEO_SCALE_H(video_info->dims);
   if (!height)
      return true;

   /* The picture at the height the margins leave, in its own shape */
   if (thumb_height && height > margin * 2)
   {
      unsigned inner = height - margin * 2;
      thumbnail_dims = VIDEO_SCALE_PACK(
            VIDEO_SCALE_W(thumbnail_dims) * inner / thumb_height, inner);
      text_left     += VIDEO_SCALE_W(thumbnail_dims);
   }
   else
      thumbnail_dims = 0;

   width      = font_driver_get_message_width(font->font,
         title, strlen(title), 1.0f);
   name_width = font_driver_get_message_width(font->font,
         name, name_len, 1.0f);
   width      = text_left + MAX(MAX(width, name_width), 0) + padding;
   /* Too long: the name scrolls in what is left */
   if (width > max_width)
   {
      int room = max_width - text_left - (int)padding;
      width    = MAX(max_width, 0);
      name_len = (room > 0 && font->glyph_width)
            ? room / font->glyph_width : 0;
   }

   /* The slide out covers the inset too */
   if (state_slot)
   {
      gone     = (y + height - *video_height) / height;
      x        = ((int)VIDEO_SCALE_W(video_info->dims) - width) / 2;
      y       -= widget_style_inset * (1.0f - gone);
   }
   else
   {
      gone     = -y / height;
      y       += widget_style_inset * (1.0f - gone);
   }

   widget_style_surface(p_disp, userdata, video_info->dims,
         x, y, width, height, widget_style_corner, 1.0f);
   if (texture)
      widget_style_icon(p_disp, userdata, video_info->dims, texture,
            thumbnail_dims, x + margin, y + margin,
            0.0f, 1.0f, 0.0f, BG_COLOR_WHITE, 0.5f);
   else
      widget_style_box(p_disp, userdata, video_info->dims,
            x + margin, y + margin, VIDEO_SCALE_W(thumbnail_dims),
            VIDEO_SCALE_H(thumbnail_dims), 0, BG_COLOR_BLACK, 1.0f);

   text_top        = (int)(height - font->line_height * 2.0f) / 2;
   gfx_widgets_draw_text(font, title, x + text_left,
         y + text_top + font->line_ascender, video_info->dims,
         widget_style_text(widget_style.text_secondary, 1.0f),
         TEXT_ALIGN_LEFT, true);

   ticker.idx      = anim_widgets_get_ptr()->ticker_idx;
   ticker.len      = name_len;
   ticker.s        = shown;
   ticker.s_len    = sizeof(shown);
   ticker.selected = true;
   ticker.str      = name;
   ticker.spacer   = NULL;
   gfx_animation_ticker_widget(&ticker);
   gfx_widgets_draw_text(font, shown, x + text_left,
         y + height - text_top - font->line_descender, video_info->dims,
         widget_style_text(widget_style.text, 1.0f), TEXT_ALIGN_LEFT, true);
   return true;
}

/* One card under the badge and the text unfolding beside it */
bool gfx_widgets_style_achievement(const void *data, void *user_data,
      uintptr_t badge, const char *title, const char *subtitle,
      int x, int y, unsigned width, unsigned height, float unfold)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_display_t *p_disp                = (gfx_display_t*)
         video_info->disp_userdata;
   void *userdata                       = video_info->userdata;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.regular;
   unsigned padding                     = p_dispwidget->simple_widget_padding;
   unsigned margin                      = (padding * 3) / 4;
   unsigned badge_size                  = height - margin * 2;
   unsigned shown                       = width * unfold;
   bool folding                         = fabs(unfold - 1.0f) > 0.01;
   int text_x                           = x + (int)height + (int)padding
         - (int)((1.0f - unfold) * width * 0.5f);

   if (!widget_style.enabled)
      return false;

   widget_style_surface(p_disp, userdata, video_info->dims,
         x, y, height + shown, height, widget_style_corner, 1.0f);
   if (!badge)
      badge = GFX_SURFACE_HANDLE(p_dispwidget->gfx_widgets_icons_textures[
            MENU_WIDGETS_ICON_ACHIEVEMENT]);
   widget_style_icon(p_disp, userdata, video_info->dims, badge,
         VIDEO_SCALE_PACK(badge_size, badge_size), x + margin, y + margin,
         0.0f, 1.0f, 0.0f, BG_COLOR_WHITE, 1.0f);

   if (folding)
      gfx_display_scissor_begin(p_disp, userdata, video_info->dims,
            x + height, y, VIDEO_SCALE_PACK(shown, height));
   gfx_widgets_draw_text(font, title, text_x,
         y + font->line_height + font->line_ascender, video_info->dims,
         widget_style_text(widget_style.text_secondary, 1.0f),
         TEXT_ALIGN_LEFT, true);
   gfx_widgets_draw_text(font, subtitle, text_x,
         y + height - font->line_height - font->line_descender,
         video_info->dims, widget_style_text(widget_style.text, 1.0f),
         TEXT_ALIGN_LEFT, true);
   if (folding)
   {
      gfx_widgets_flush_text(video_info->dims, font);
      widget_style_scissor_end(p_disp, p_disp->dispctx, userdata,
            video_info->dims);
   }
   return true;
}

/* A leaderboard tracker: its see-through black, round-ended */
bool gfx_widgets_style_tracker(const void *data, void *user_data,
      const char *text, unsigned y, unsigned width, unsigned height,
      unsigned spacing, unsigned padding,
      const uint16_t *char_width, unsigned fixed_char_width)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.regular;
   unsigned ends                        = height / 3;
   int x                                = (int)VIDEO_SCALE_W(video_info->dims)
         - (int)(width + ends * 2 + spacing);
   float char_x                         = x + (int)(ends + padding);
   float char_y                         = (int)(y + height - (padding - 1))
         - font->line_descender;

   if (!widget_style.enabled)
      return false;

   widget_style_readout((gfx_display_t*)video_info->disp_userdata,
         video_info->userdata, video_info->dims, x, (int)y,
         width + ends * 2, height, height / 2);

   for (; *text; text++)
   {
      float next_x = char_x + fixed_char_width;
      if (*text >= WIDGET_STYLE_FIXED_FIRST && *text <= WIDGET_STYLE_FIXED_LAST)
      {
         unsigned own = char_width[*text - WIDGET_STYLE_FIXED_FIRST];
         if (*text >= '0' && *text <= '9')
            char_x += ((float)fixed_char_width - own) / 2.0f;
         else
            next_x  = char_x + own;
      }
      gfx_widgets_draw_text_len(font, text, 1, char_x, char_y,
            video_info->dims, TEXT_COLOR_INFO, TEXT_ALIGN_LEFT, true);
      char_x       = next_x;
   }
   return true;
}

/* "RA ..." and "! RA !"; @width has @padding at both sides */
bool gfx_widgets_style_cheevos_status(const void *data, void *user_data,
      const char *text, unsigned y, unsigned width, unsigned height,
      unsigned spacing, unsigned padding)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.msg_queue;
   int x;

   if (!widget_style.enabled)
      return false;

   width += (height / 2) * 2 - padding * 2;
   x      = (int)VIDEO_SCALE_W(video_info->dims) - (int)(width + spacing);
   widget_style_surface((gfx_display_t*)video_info->disp_userdata,
         video_info->userdata, video_info->dims, x, (int)y, width, height,
         height / 2, 1.0f);
   gfx_widgets_draw_text(font, text, x + (int)(height / 2),
         (int)(y + height - (padding - 1)) - font->line_descender,
         video_info->dims, widget_style_text(widget_style.text, 1.0f),
         TEXT_ALIGN_LEFT, true);
   return true;
}

bool gfx_widgets_style_ping(const void *data, void *user_data,
      const char *text, size_t len)
{
   const video_frame_info_t *video_info = (const video_frame_info_t*)data;
   dispgfx_widget_t *p_dispwidget       = (dispgfx_widget_t*)user_data;
   gfx_widget_font_data_t *font         =
         &p_dispwidget->gfx_widget_fonts.regular;
   unsigned padding                     = p_dispwidget->simple_widget_padding;
   unsigned height                      = p_dispwidget->simple_widget_height;
   int x                                = (int)VIDEO_SCALE_W(video_info->dims)
         - (int)widget_style_inset;
   int y                                = (int)VIDEO_SCALE_H(video_info->dims)
         - (int)(widget_style_inset + height);
   unsigned width;

   if (!widget_style.enabled)
      return false;

   width = font_driver_get_message_width(font->font, text, len, 1.0f)
         + padding * 2;
   x    -= width;
   widget_style_readout((gfx_display_t*)video_info->disp_userdata,
         video_info->userdata, video_info->dims, x, y, width, height,
         height / 2);
   gfx_widgets_draw_text_len(font, text, len, x + (int)padding,
         y + height / 2.0f + font->line_centre_offset,
         video_info->dims, 0xFFFFFFFF, TEXT_ALIGN_LEFT, true);
   return true;
}

/* The style's background for the black, its text for the light icon;
 * the grey underlay stays */
bool gfx_widgets_style_load_tint(const float *base, float alpha,
      float *scratch)
{
   unsigned i;
   uint32_t rgb;

   if (!widget_style.enabled || (base[0] > 0.1f && base[0] < 0.8f))
      return false;
   rgb = (base[0] < 0.5f) ? widget_style.background : widget_style.text;
   widget_style_tint(scratch, rgb, 0.0f);
   for (i = 3; i < 16; i += 4)
      scratch[i] = base[i] * alpha;
   return true;
}

void gfx_widgets_style_load_text(unsigned *name, unsigned *system)
{
   if (!widget_style.enabled)
      return;
   *name   = widget_style_text(widget_style.text, 1.0f);
   *system = widget_style_text(widget_style.text_secondary, 1.0f);
}
