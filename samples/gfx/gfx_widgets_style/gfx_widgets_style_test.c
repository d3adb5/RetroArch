/* Notices with a notification style file and without.
 *
 * gfx_widgets.c and the widgets are included for their statics, with
 * the display calls that draw replaced by a recorder and the file by a
 * string. Without a style every notice draws upstream's boxes; with
 * one, the style's: rounded, in its colours, off the screen's edges. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define path_get_mtime                 test_mtime
#define path_get_size                  test_size
#define filestream_read_file           test_read
#define gfx_display_draw_quad          test_quad
#define gfx_display_draw_texture_slice test_slice
#define gfx_display_draw_text          test_text
#define gfx_display_draw_text_len      test_text_len
#define gfx_display_draw               test_draw
#define gfx_display_scissor_begin      test_scissor
#define gfx_surface_still              test_still
#define gfx_surface_submit_image       test_submit
#define gfx_animation_ticker_widget    test_ticker
#define anim_widgets_get_ptr           test_anim
#define config_get_ptr                 test_config

#include "../../../gfx/gfx_widgets.c"

#define gfx_widget_volume              tested_volume
#define gfx_widget_generic_message     tested_generic
#define gfx_widget_libretro_message    tested_libretro
#define gfx_widget_progress_message    tested_progress
#define gfx_widget_screenshot          tested_screenshot
#define gfx_widget_achievement_popup   tested_achievement
#define gfx_widget_leaderboard_display tested_leaderboard
#include "../../../gfx/widgets/gfx_widget_volume.c"
#include "../../../gfx/widgets/gfx_widget_generic_message.c"
#include "../../../gfx/widgets/gfx_widget_libretro_message.c"
#include "../../../gfx/widgets/gfx_widget_progress_message.c"
#include "../../../gfx/widgets/gfx_widget_screenshot.c"
#include "../../../gfx/widgets/gfx_widget_achievement_popup.c"
#include "../../../gfx/widgets/gfx_widget_leaderboard_display.c"

#define WIDTH  1920
#define HEIGHT 1080
#define DIMS   VIDEO_SCALE_PACK(WIDTH, HEIGHT)

typedef struct
{
   char kind;              /* q quad, r rounded, t text, i icon, s scissor */
   int x, y;
   unsigned w, h, radius;
   unsigned rgb;
   float alpha;
   char text[64];
} record_t;

static record_t records[256];
static unsigned record_count;
static unsigned failures;
static const char *file_text;
static int64_t file_mtime;
static unsigned file_reads;
static gfx_surface_t mask_surface;
static gfx_surface_t icon_surface;
static settings_t test_settings;
static video_frame_info_t frame;
static gfx_display_t display;
static gfx_display_ctx_driver_t display_driver;

#define CHECK(c) do { if (!(c)) { \
   printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static record_t *record(char kind, int x, int y, unsigned dims,
      const float *color)
{
   record_t *r = &records[record_count++ % ARRAY_SIZE(records)];
   memset(r, 0, sizeof(*r));
   r->kind = kind;
   r->x    = x;
   r->y    = y;
   r->w    = VIDEO_SCALE_W(dims);
   r->h    = VIDEO_SCALE_H(dims);
   if (color)
   {
      r->rgb   = ((unsigned)(color[0] * 255.0f + 0.5f) << 16)
               | ((unsigned)(color[1] * 255.0f + 0.5f) << 8)
               |  (unsigned)(color[2] * 255.0f + 0.5f);
      r->alpha = color[3];
   }
   return r;
}

/* Stand-ins */

settings_t *test_config(void) { return &test_settings; }
gfx_animation_t *test_anim(void)
{ static gfx_animation_t anim; return &anim; }
bool test_ticker(gfx_animation_ctx_ticker_t *ticker)
{
   strlcpy(ticker->s, ticker->str,
         MIN(ticker->s_len, ticker->len + 1));
   return false;
}
bool test_mtime(const char *path, int64_t *mtime)
{
   if (!file_text || strcmp(path, "style.cfg"))
      return false;
   *mtime = file_mtime;
   return true;
}
int64_t test_size(const char *path)
{ (void)path; return file_text ? (int64_t)strlen(file_text) : -1; }
int64_t test_read(const char *path, void **buf, int64_t *len)
{
   (void)path;
   file_reads++;
   *buf = strdup(file_text);
   *len = strlen(file_text);
   return 1;
}
gfx_surface_t *test_still(gfx_surface_t **slot,
      enum texture_filter_type filter)
{ (void)filter; return *slot = &mask_surface; }
bool test_submit(gfx_surface_t *s, struct texture_image *img)
{
   unsigned last = img->width * img->height - 1;
   /* A disc: nothing in the corners, whole in the middle */
   CHECK(!(img->pixels[0] >> 24) && !(img->pixels[last] >> 24));
   CHECK(img->pixels[(img->height / 2) * img->width + img->width / 2]
         == 0xFFFFFFFF);
   s->handle = 7;
   free(img->pixels);
   free(img);
   return true;
}
void test_quad(gfx_display_t *p_disp, void *data, unsigned video_dims,
      int x, int y, unsigned dims, unsigned ref_dims, float *color,
      uintptr_t *texture)
{
   (void)p_disp; (void)data; (void)texture;
   CHECK(video_dims == DIMS && ref_dims == DIMS);
   record('q', x, y, dims, color);
}
void test_slice(gfx_display_t *p_disp, void *userdata, unsigned video_dims,
      int x, int y, unsigned src_dims, unsigned dst_dims, unsigned dims,
      float *color, unsigned offset, float scale_factor, uintptr_t texture,
      math_matrix_4x4 *mymat)
{
   unsigned radius = (unsigned)(offset * scale_factor + 0.5f);
   (void)p_disp; (void)userdata; (void)src_dims; (void)mymat;
   CHECK(video_dims == DIMS && dims == DIMS && texture == 7);
   record('r', x, y - (int)radius, dst_dims, color)->radius = radius;
}
void test_text_len(const font_data_t *font, const char *text, size_t len,
      float x, float y, unsigned dims, uint32_t color,
      enum text_alignment align, float scale, bool shadows, float offset,
      bool outside)
{
   record_t *r = record('t', (int)x, (int)y, 0, NULL);
   (void)font; (void)dims; (void)scale; (void)shadows; (void)offset;
   (void)outside;
   strlcpy(r->text, text, MIN(sizeof(r->text), len + 1));
   r->rgb      = color >> 8;
   r->alpha    = (color & 0xFF) / 255.0f;
   r->radius   = align;
}
void test_text(const font_data_t *font, const char *text,
      float x, float y, unsigned dims, uint32_t color,
      enum text_alignment align, float scale, bool shadows, float offset,
      bool outside)
{
   test_text_len(font, text, strlen(text), x, y, dims, color, align,
         scale, shadows, offset, outside);
}
void test_draw(gfx_display_ctx_driver_t *dispctx,
      gfx_display_ctx_draw_t *draw, void *data, unsigned video_dims)
{
   (void)dispctx; (void)data;
   record('i', VIDEO_POS_X(draw->pos),
         (int)VIDEO_SCALE_H(video_dims) - VIDEO_POS_Y(draw->pos)
         - (int)VIDEO_SCALE_H(draw->dims), draw->dims, draw->coords->color);
}
void test_scissor(gfx_display_t *p_disp, void *userdata,
      unsigned video_dims, int x, int y, unsigned dims)
{
   (void)p_disp; (void)userdata; (void)video_dims;
   record('s', x, y, dims, NULL);
}

enum texture_filter_type gfx_display_texture_filter_latched(void)
{ return TEXTURE_FILTER_LINEAR; }
gfx_surface_t *gfx_surface_new_still(enum texture_filter_type filter)
{ (void)filter; return NULL; }
bool gfx_surface_submit_path_capped(gfx_surface_t *s, const char *path,
      bool rgba, unsigned cap)
{ (void)s; (void)path; (void)rgba; (void)cap; return false; }
gfx_surface_t *rcheevos_get_badge_texture(const char *badge, bool locked,
      bool download)
{ (void)badge; (void)locked; (void)download; return NULL; }
gfx_surface_t *rcheevos_get_badge_texture_ex(const char *badge, bool locked,
      bool download, bool *coming)
{ (void)badge; (void)locked; (void)download; *coming = false; return NULL; }

/* The notices, one each */

static void show_message(unsigned flags, unsigned width)
{
   disp_widget_msg_t msg;
   char text[]            = "Saved state";
   memset(&msg, 0, sizeof(msg));
   msg.msg                = text;
   msg.msg_len            = strlen(text);
   msg.width              = width;
   msg.offset_y           = 200;
   msg.alpha              = 1.0f;
   msg.flags              = flags;
   msg.layout.text_height = 80;
   record_count           = 0;
   gfx_widgets_draw_regular_msg(&dispwidget_st, &display, &display_driver,
         &msg, NULL, DIMS);
}

static void show_task(unsigned flags, int8_t progress, bool alternative,
      char *next)
{
   disp_widget_msg_t msg;
   char text[]          = "Downloading";
   memset(&msg, 0, sizeof(msg));
   msg.msg              = text;
   msg.msg_len          = strlen(text);
   if (next)
   {
      msg.msg_new            = next;
      msg.layout.msg_new_len = strlen(next);
   }
   msg.width            = 200;
   msg.offset_y         = 200;
   msg.alpha            = 1.0f;
   msg.flags            = flags | DISPWIDG_FLAG_TASK;
   msg.task_progress    = progress;
   msg.alternative_look = alternative;
   record_count         = 0;
   gfx_widgets_draw_task_msg(&dispwidget_st, &display, &display_driver,
         &msg, NULL, DIMS, 0);
}

static void show_readouts(bool panel)
{
   frame.fps_show       = panel;
   frame.video_st_flags = VIDEO_FLAG_WIDGETS_PAUSED
         | VIDEO_FLAG_WIDGETS_FASTMOTION;
   strlcpy(dispwidget_st.gfx_widgets_status_text, "FPS: 59.9",
         sizeof(dispwidget_st.gfx_widgets_status_text));
   dispwidget_st.gfx_widgets_status_text_len = 9;
   dispwidget_st.status_text_width           = 0;
   record_count         = 0;
   gfx_widgets_frame_state(&frame);
   frame.fps_show       = false;
   frame.video_st_flags = 0;
}

static void show_volume(float db, bool mute)
{
   gfx_widget_volume_update_and_show_state(db, mute);
   record_count = 0;
   gfx_widget_volume_frame(&frame, &dispwidget_st);
}

static void show_generic(float alpha)
{
   gfx_widget_generic_message_state_t *state = &p_w_generic_message_st;
   gfx_widget_set_generic_message_state("State slot: 1", 13, 1000);
   state->status = GFX_WIDGET_GENERIC_MESSAGE_SLIDE_IN;
   state->alpha  = alpha;
   record_count  = 0;
   gfx_widget_generic_message_frame(&frame, &dispwidget_st);
   state->status = GFX_WIDGET_GENERIC_MESSAGE_IDLE;
   state->message_updated = false;
}

static void show_fixed(void)
{
   gfx_widget_generic_message_state_t *state = &p_w_generic_message_st;
   gfx_widget_set_generic_message_fixed("Shader: ", "crt", "", "99/99", 1000);
   gfx_widget_set_generic_message_progress("1/9");
   gfx_widget_generic_message_apply_pending();
   state->status = GFX_WIDGET_GENERIC_MESSAGE_WAIT;
   record_count  = 0;
   gfx_widget_generic_message_frame(&frame, &dispwidget_st);
   state->status = GFX_WIDGET_GENERIC_MESSAGE_IDLE;
   state->message_updated = false;
}

static void show_libretro(void)
{
   gfx_widget_libretro_message_state_t *state = &p_w_libretro_message_st;
   gfx_widget_set_libretro_message("Disk 2 of 2", 1000);
   gfx_widget_libretro_message_iterate(NULL, DIMS, false, "", NULL, false);
   gfx_widget_libretro_message_layout(&dispwidget_st, false, "", NULL);
   state->status = GFX_WIDGET_LIBRETRO_MESSAGE_WAIT;
   record_count  = 0;
   gfx_widget_libretro_message_frame(&frame, &dispwidget_st);
   state->status = GFX_WIDGET_LIBRETRO_MESSAGE_IDLE;
}

static void show_progress(int8_t progress)
{
   gfx_widget_set_progress_message("Building shaders", 1000, 1, progress);
   gfx_widget_progress_message_iterate(NULL, DIMS, false, "", NULL, false);
   record_count = 0;
   gfx_widget_progress_message_frame(&frame, &dispwidget_st);
}

static void show_screenshot(bool slot, float gone)
{
   gfx_widget_screenshot_state_t *state = &p_w_screenshot_st;
   unsigned height       = slot ? 320 : 160;
   state->loaded         = true;
   state->state_slot     = slot;
   state->texture        = &icon_surface;
   state->dims           = VIDEO_SCALE_PACK(WIDTH, height);
   state->thumbnail_dims = VIDEO_SCALE_PACK(height * 3 / 2, height);
   state->shotname_length = 100;
   state->y              = slot ? HEIGHT - height + gone * height
         : -gone * height;
   strlcpy(state->shotname, "game-1.png", sizeof(state->shotname));
   record_count          = 0;
   gfx_widget_screenshot_frame(&frame, &dispwidget_st);
   CHECK(state->video_height == HEIGHT);
   state->loaded         = false;
   state->texture        = NULL;
}

static void show_achievement(float unfold)
{
   static char title[]    = "Achievement Unlocked";
   static char subtitle[] = "Coin Collector (10)";
   gfx_widget_achievement_popup_state_t *state = &p_w_achievement_popup_st;
   state->dispwidget_ptr    = &dispwidget_st;
   state->queue_read_index  = 0;
   state->queue[0].title    = title;
   state->queue[0].subtitle = subtitle;
   state->queue[0].badge    = &icon_surface;
   gfx_widget_achievement_popup_start(state);
   state->unfold            = unfold;
   state->slide_v           = 1.0f;
   record_count             = 0;
   gfx_widget_achievement_popup_frame(&frame, &dispwidget_st);
   state->queue[0].title    = NULL;
}

static void show_cheevos(void)
{
   unsigned i;
   gfx_widget_leaderboard_display_state_t *state = &p_w_leaderboard_display_st;
   state->dispwidget_ptr        = &dispwidget_st;
   state->tracker_count         = 1;
   state->tracker_info[0].width = 56;
   state->fixed_char_width      = 10;
   for (i = 0; i < ARRAY_SIZE(state->char_width); i++)
      state->char_width[i]      = 8;
   strlcpy(state->tracker_info[0].display, "1:02",
         sizeof(state->tracker_info[0].display));
   state->disconnected          = true;
   record_count                 = 0;
   gfx_widget_leaderboard_display_frame(&frame, &dispwidget_st);
}

/* As gfx_widgets_update_layout() does on a change */
static void lay_out(void)
{
   gfx_widgets_layout(&display, &dispwidget_st, false, "", NULL);
   gfx_widget_volume_layout(&dispwidget_st, false, "", NULL);
   gfx_widget_generic_message_layout(&dispwidget_st, false, "", NULL);
   gfx_widget_progress_message_layout(&dispwidget_st, false, "", NULL);
}

static void set_up(void)
{
   unsigned i;
   gfx_widget_fonts_t *fonts = &dispwidget_st.gfx_widget_fonts;
   gfx_widget_font_data_t *all[3];
   all[0] = &fonts->regular;
   all[1] = &fonts->bold;
   all[2] = &fonts->msg_queue;
   for (i = 0; i < 3; i++)
   {
      bool small_font            = i == 2;
      all[i]->glyph_width        = 10;
      all[i]->line_height        = small_font ? 24 : 40;
      all[i]->line_ascender      = small_font ? 18 : 30;
      all[i]->line_descender     = small_font ? 6 : 10;
      all[i]->line_centre_offset = small_font ? 6 : 10;
   }
   test_settings.bools.cheevos_appearance_padding_auto = true;
   display.dispctx                = &display_driver;
   frame.dims                     = DIMS;
   frame.disp_userdata            = &display;
   frame.widgets_userdata         = &dispwidget_st;
   icon_surface.handle            = 9;
   dispwidget_st.last_video_dims  = DIMS;
   dispwidget_st.last_scale_factor = 1.5f;
   dispwidget_st.msg_queue_bg[3]  = 1.0f;
   for (i = 0; i < 16; i++)
      dispwidget_st.pure_white[i] = 1.0f;
   for (i = 0; i < MENU_WIDGETS_ICON_LAST; i++)
      dispwidget_st.gfx_widgets_icons_textures[i] = &icon_surface;
   dispwidget_st.flags           |= DISPGFX_WIDGET_FLAG_MSG_QUEUE_HAS_ICONS;
   for (i = 0; i < ICON_LAST; i++)
      p_w_volume_st.textures[i]   = &icon_surface;
}

static void put(FILE *out, const char *name)
{
   unsigned i;
   fprintf(out, "%s\n", name);
   for (i = 0; i < record_count; i++)
   {
      const record_t *r = &records[i];
      fprintf(out, "  %c %d %d %ux%u r%u #%06X %.3f %s\n", r->kind, r->x,
            r->y, r->w, r->h, r->radius, r->rgb, r->alpha, r->text);
   }
}

static void put_all(FILE *out)
{
   static char next[] = "Extracting";
   show_message(DISPWIDG_FLAG_SMALL, 150);            put(out, "message");
   show_message(DISPWIDG_FLAG_CATEGORY_WARNING, 500); put(out, "two lines");
   show_task(0, 40, false, next);                     put(out, "task");
   show_task(0, 40, true, NULL);                      put(out, "wide task");
   show_task(DISPWIDG_FLAG_TASK_FINISHED | DISPWIDG_FLAG_TASK_ERROR, 100,
         false, NULL);                                put(out, "error");
   show_readouts(false);                              put(out, "indicators");
   show_readouts(true);                               put(out, "panel");
   show_volume(-6.0f, false);                         put(out, "volume");
   show_volume(3.0f, false);                          put(out, "loud");
   show_volume(0.0f, true);                           put(out, "muted");
   show_generic(0.5f);                                put(out, "generic");
   show_fixed();                                      put(out, "fixed");
   show_libretro();                                   put(out, "libretro");
   show_progress(50);                                 put(out, "progress");
   show_progress(-1);                                 put(out, "no progress");
   show_screenshot(false, 0.0f);                      put(out, "screenshot");
   show_screenshot(true, 0.5f);                       put(out, "slot");
   show_achievement(1.0f);                            put(out, "achievement");
   show_achievement(0.5f);                            put(out, "unfolding");
   show_cheevos();                                    put(out, "cheevos");
}

#ifndef NO_STYLE

#define STYLE \
   "# a comment\n" \
   "version = 1\n" \
   "enabled = true\n" \
   "background = #102030\n" \
   "background_opacity = 80\n" \
   "text = \"#A0B0C0\"\r\n" \
   "  text_secondary=0x708090\n" \
   "accent = #0000FF\n" \
   "corner_dp = 10\n" \
   "pill = true\n" \
   "text_sp = 15\n" \
   "padding_h_dp = 16\n" \
   "someday = 3"

/* 1.5 * 20 px of message font to its 15 sp */
#define DP(n) ((n) * 2)

static bool about(float a, float b) { return fabs(a - b) < 0.005f; }

static record_t find(char kind, unsigned nth)
{
   static const record_t none;
   unsigned i;
   for (i = 0; i < record_count; i++)
      if (records[i].kind == kind && !nth--)
         return records[i];
   return none;
}

static bool is_surface(record_t r, unsigned radius)
{
   return r.kind == 'r' && r.rgb == 0x102030 && about(r.alpha, 0.8f)
      && r.radius == radius;
}

static bool is_readout(record_t r, unsigned radius)
{
   return r.kind == 'r' && !r.rgb && about(r.alpha, 0.75f)
      && r.radius == radius;
}

static void use_file(const char *text)
{
   file_text = text;
   file_mtime++;
   gfx_widgets_style_check();
   lay_out();
}

/* @text plus a line, or in place of the file */
static bool turns_on(const char *text)
{
   use_file(text);
   return widget_style.enabled;
}

static void test_file(void)
{
   char big[WIDGET_STYLE_FILE_MAX + 64];
   unsigned reads;

   CHECK(!widget_style.enabled);
   CHECK(turns_on(STYLE));
   CHECK(widget_style.background == 0x102030);
   CHECK(about(widget_style.opacity, 0.8f));
   CHECK(widget_style.text == 0xA0B0C0);
   CHECK(widget_style.text_secondary == 0x708090);
   CHECK(widget_style.accent == 0x0000FF);
   CHECK(widget_style.pill);
   CHECK(widget_style_corner == DP(10));
   CHECK(widget_style_inset == DP(12));

   /* Read again only when it changed */
   reads = file_reads;
   gfx_widgets_style_check();
   CHECK(file_reads == reads && !gfx_widgets_style_pending());
   file_mtime++;
   gfx_widgets_style_check();
   CHECK(file_reads == reads + 1 && gfx_widgets_style_pending());
   /* One waits: the next is read once it is taken */
   file_mtime++;
   gfx_widgets_style_check();
   CHECK(file_reads == reads + 1);
   lay_out();
   gfx_widgets_style_check();
   CHECK(file_reads == reads + 2);
   lay_out();

   /* Off: no file, no path, switched off, no version, too big */
   CHECK(!turns_on(NULL));
   CHECK(turns_on(STYLE));
   CHECK(!turns_on("version = 1\nenabled = false\n"));
   CHECK(!turns_on("enabled = true\n"));
   CHECK(!turns_on("version = 1\n"));
   CHECK(!turns_on(""));
   memset(big, '#', sizeof(big));
   memcpy(big, "version=1\nenabled=true\n", 23);
   big[sizeof(big) - 1] = '\0';
   CHECK(!turns_on(big));
   CHECK(turns_on(STYLE));
   *test_settings.paths.path_notification_style = '\0';
   gfx_widgets_style_check();
   lay_out();
   CHECK(!widget_style.enabled);
   strlcpy(test_settings.paths.path_notification_style, "style.cfg",
         sizeof(test_settings.paths.path_notification_style));

   /* A bad value keeps the default; a later version is read */
   CHECK(turns_on("version = 2\nenabled = true\nbackground = blue\n"
            "text = #12345\naccent = #1234567\nbackground_opacity = -5\n"
            "corner_dp = nan\ntext_sp = 0\nno equals sign\n= x\n\n"));
   CHECK(widget_style.background == 0x2B2930);
   CHECK(widget_style.text == 0xE6E1E5);
   CHECK(widget_style.accent == 0xD0BCFF);
   CHECK(about(widget_style.opacity, 0.92f));
   CHECK(about(widget_style.corner, 16.0f));
   CHECK(about(widget_style.text_size, 15.0f));

   /* The layout takes a waiting style by itself */
   file_text = STYLE;
   file_mtime++;
   gfx_widgets_style_check();
   gfx_widgets_update_layout(&display, dispwidget_st.last_scale_factor,
         DIMS, "", NULL, false);
   CHECK(widget_style.background == 0x102030);
   lay_out();
}

static void test_queue(void)
{
   static char next[] = "Extracting";
   disp_widget_msg_t first, second;
   record_t box;
   unsigned height = dispwidget_st.msg_queue_height / 2;

   show_message(DISPWIDG_FLAG_SMALL, 150);
   box = find('r', 0);
   CHECK(is_surface(box, height / 2) && box.h == height);
   CHECK(box.x == DP(12) && box.y == HEIGHT - 200);
   CHECK(!find('q', 0).kind && !find('r', 1).kind);
   CHECK(find('t', 0).rgb == 0xA0B0C0);
   CHECK(find('i', 0).rgb == 0x0000FF);
   show_message(DISPWIDG_FLAG_CATEGORY_WARNING, 500);
   CHECK(is_surface(find('r', 0), DP(10)));
   CHECK(find('i', 0).rgb == ICON_COLOR_YELLOW);

   show_task(0, 40, false, next);
   box = find('r', 0);
   CHECK(is_surface(box, height / 2) && box.x == DP(12));
   CHECK(find('s', 0).w == box.w * 40 / 100 && find('s', 0).h == box.h);
   CHECK(find('r', 1).rgb == 0x0000FF && about(find('r', 1).alpha, 0.16f));
   CHECK(find('i', 0).rgb == 0x708090);
   CHECK(!strcmp(find('t', 0).text, next));
   CHECK(!strcmp(find('t', 2).text, "40%"));
   CHECK(find('t', 2).rgb == 0x708090);
   /* The full-width look is a pill too */
   show_task(0, 0, true, NULL);
   CHECK(find('r', 0).w == box.w
         - dispwidget_st.gfx_widget_fonts.msg_queue.glyph_width && !find('r', 1).kind);
   show_task(DISPWIDG_FLAG_TASK_FINISHED | DISPWIDG_FLAG_TASK_ERROR, 100,
         false, NULL);
   CHECK(find('i', 0).rgb == ICON_COLOR_RED && !find('r', 1).kind);

   /* 6 dp between two of them */
   memset(&first, 0, sizeof(first));
   first.flags                     = DISPWIDG_FLAG_SMALL;
   second                          = first;
   dispwidget_st.current_msgs[0]   = &first;
   dispwidget_st.current_msgs[1]   = &second;
   dispwidget_st.current_msgs_size = 2;
   first.offset_y                  = dispwidget_st.msg_queue_padding * 4.0f
         + 2 * (dispwidget_st.msg_queue_height / 4.0f
               + dispwidget_st.msg_queue_spacing + DP(6));
   dispwidget_st.flags            &= ~DISPGFX_WIDGET_FLAG_MOVING;
   second.offset_y                 = dispwidget_st.msg_queue_padding * 4.0f
         + dispwidget_st.msg_queue_height / 4.0f
         + dispwidget_st.msg_queue_spacing + DP(6);
   gfx_widgets_msg_queue_move(&dispwidget_st);
   CHECK(!(dispwidget_st.flags & DISPGFX_WIDGET_FLAG_MOVING));
   memset(dispwidget_st.current_msgs, 0, sizeof(dispwidget_st.current_msgs));
   dispwidget_st.current_msgs_size = 0;
}

static void test_readouts(void)
{
   unsigned height = dispwidget_st.simple_widget_height;
   record_t box;

   show_readouts(false);
   box = find('r', 0);
   CHECK(is_readout(box, DP(10)) && box.y == DP(12));
   CHECK(box.x + (int)box.w == WIDTH - DP(12) && box.w == height * 2);
   CHECK(find('r', 1).x + (int)find('r', 1).w == box.x - DP(6));

   show_readouts(true);
   box = find('r', 0);
   CHECK(is_readout(box, height / 2) && box.y == DP(12));
   CHECK(box.x + (int)box.w == WIDTH - DP(12) && box.h == height);
   CHECK(!strcmp(find('t', 0).text, "FPS: 59.9"));
   CHECK(find('r', 1).y == (int)(DP(12) + height + DP(6)));
   CHECK(!find('q', 0).kind);
}

static void test_widgets(void)
{
   record_t box;
   unsigned pill = (unsigned)dispwidget_st.gfx_widget_fonts
         .msg_queue.line_height;

   show_volume(-6.0206f, false);
   box = find('r', 0);
   CHECK(is_surface(box, DP(10)) && box.x == DP(12) && box.y == DP(12));
   CHECK(find('r', 1).rgb == 0xA0B0C0 && about(find('r', 1).alpha, 0.2f));
   CHECK(find('r', 2).rgb == 0x0000FF && about(find('r', 2).alpha, 1.0f));
   CHECK(find('r', 2).w == find('r', 1).w / 2);
   CHECK(find('i', 0).rgb == 0xA0B0C0);
   show_volume(3.0f, false);
   CHECK(find('r', 1).rgb == 0x0000FF);
   CHECK(find('r', 2).rgb == ICON_COLOR_YELLOW);
   show_volume(0.0f, true);
   CHECK(find('r', 0).w == find('r', 0).h && !find('r', 1).kind);

   show_generic(1.0f);
   box = find('r', 0);
   CHECK(is_surface(box, pill) && box.h == pill * 2);
   CHECK(box.w == 13 * 10 + 2 * 16 && box.x == (int)(WIDTH - box.w) / 2);
   CHECK(box.y + (int)box.h == HEIGHT - DP(12));
   show_generic(0.5f);
   CHECK(find('r', 0).y == HEIGHT - (int)(box.h + DP(12)) / 2);
   CHECK(about(find('r', 0).alpha, 0.4f));
   show_fixed();
   box = find('r', 0);
   CHECK(box.w == 11 * 10 + 5 * 10 + 3 * 16);
   CHECK(!strcmp(find('t', 1).text, "1/9") && find('t', 1).rgb == 0x708090);
   CHECK(find('t', 1).x == box.x + (int)box.w - 16);
   show_libretro();
   box = find('r', 0);
   CHECK(is_surface(box, pill) && box.x == DP(12));
   CHECK(box.y + (int)box.h == HEIGHT - DP(12));

   show_progress(50);
   box = find('r', 0);
   CHECK(is_surface(box, DP(10)) && box.w == (unsigned)(WIDTH * 0.6f));
   CHECK(box.y + (int)box.h == HEIGHT - DP(12));
   CHECK(find('r', 2).rgb == 0x0000FF
         && find('r', 2).w == find('r', 1).w / 2);
   show_progress(-1);
   CHECK(find('r', 1).kind && !find('r', 2).kind);

   show_screenshot(false, 0.0f);
   box = find('r', 0);
   CHECK(is_surface(box, DP(10)) && box.x == DP(12) && box.y == DP(12));
   CHECK(box.h == 160 && box.w < WIDTH / 2);
   CHECK(find('i', 0).h < box.h && find('i', 0).y > box.y);
   CHECK(find('i', 0).w == find('i', 0).h * 3 / 2);
   CHECK(!strcmp(find('t', 1).text, "game-1.png"));
   show_screenshot(false, 1.0f);
   CHECK(find('r', 0).y + (int)find('r', 0).h == 0);
   show_screenshot(true, 0.0f);
   box = find('r', 0);
   CHECK(box.x == (int)(WIDTH - box.w) / 2);
   CHECK(box.y + (int)box.h == HEIGHT - DP(12));
   show_screenshot(true, 1.0f);
   CHECK(find('r', 0).y == HEIGHT);

   show_achievement(1.0f);
   box = find('r', 0);
   CHECK(is_surface(box, DP(10)) && box.x == DP(12) && box.y == DP(12));
   CHECK(!find('r', 1).kind && !find('s', 0).kind);
   CHECK(find('i', 0).h < box.h && find('i', 0).x > box.x);
   CHECK(find('t', 0).rgb == 0x708090 && find('t', 1).rgb == 0xA0B0C0);
   show_achievement(0.5f);
   CHECK(find('s', 0).kind && find('r', 0).w < box.w);

   show_cheevos();
   box = find('r', 0);
   CHECK(is_readout(box, box.h / 2) && box.w == 56 + box.h / 3 * 2);
   CHECK(!strcmp(find('t', 0).text, "1"));
   CHECK(find('t', 1).x == find('t', 0).x - 1 + 10);
   CHECK(is_surface(find('r', 1), find('r', 1).h / 2));
   CHECK(!strcmp(find('t', 4).text, "! RA !"));

   record_count = 0;
   CHECK(gfx_widgets_style_ping(&frame, &dispwidget_st, "PING: 20", 8));
   box = find('r', 0);
   CHECK(is_readout(box, box.h / 2));
   CHECK(box.x + (int)box.w == WIDTH - DP(12));
   CHECK(box.y + (int)box.h == HEIGHT - DP(12));
}

static void test_load_colours(void)
{
   float black[16], grey[16], light[16], scratch[16];
   unsigned name = 0xE0E0E0FF, system = 0xCFCFCFFF;
   CHECK(gfx_widgets_style_load_tint(
            widget_style_tint(black, 0, 0.4f), 0.5f, scratch));
   CHECK(about(scratch[2], 0x30 / 255.0f) && about(scratch[15], 0.2f));
   CHECK(!gfx_widgets_style_load_tint(
            widget_style_tint(grey, 0x505050, 0.5f), 1.0f, scratch));
   CHECK(gfx_widgets_style_load_tint(
            widget_style_tint(light, 0xE0E0E0, 1.0f), 1.0f, scratch));
   CHECK(about(scratch[0], 0xA0 / 255.0f));
   gfx_widgets_style_load_text(&name, &system);
   CHECK(name == 0xA0B0C0FF && system == 0x708090FF);
}

/* No mask yet, or a layout stretched over the output: plain boxes */
static void test_square(void)
{
   mask_surface.handle = 0;
   show_message(DISPWIDG_FLAG_SMALL, 150);
   CHECK(!find('r', 0).kind && find('q', 0).rgb == 0x102030);
   mask_surface.handle = 7;
}

static bool same_file(FILE *a, FILE *b)
{
   int c;
   rewind(a);
   rewind(b);
   while ((c = fgetc(a)) == fgetc(b))
      if (c == EOF)
         return true;
   return false;
}

static void style_on(void)
{
   strlcpy(test_settings.paths.path_notification_style, "style.cfg",
         sizeof(test_settings.paths.path_notification_style));
   use_file(STYLE);
}

static void run(void)
{
   FILE *before = tmpfile();
   FILE *after  = tmpfile();
   strlcpy(test_settings.paths.path_notification_style, "style.cfg",
         sizeof(test_settings.paths.path_notification_style));
   put_all(before);
   test_file();
   test_queue();
   test_readouts();
   test_widgets();
   test_load_colours();
   test_square();
   /* Off again leaves nothing behind, and rounds nothing */
   CHECK(!turns_on(NULL));
   put_all(after);
   CHECK(same_file(before, after));
   show_message(DISPWIDG_FLAG_SMALL, 150);
   CHECK(find('q', 0).kind && !find('r', 0).kind);
   fclose(before);
   fclose(after);
}
#else
static void run(void) { }
static void style_on(void) { }
#endif

int main(int argc, char **argv)
{
   set_up();
   lay_out();
   if (argc > 1 && !strcmp(argv[1], "log"))
   {
      if (argc > 2 && !strcmp(argv[2], "styled"))
         style_on();
      put_all(stdout);
   }
   else
      run();
   printf("gfx_widgets_style: %u failures\n", failures);
   return failures != 0;
}
