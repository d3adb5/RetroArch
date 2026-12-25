/* What gfx/gfx_widgets_style.c, included by gfx_widgets.c, asks of the
 * frontend: no style file, so nothing below draws. For the samples that
 * link gfx_widgets.c with stand-ins. */
#include <stdlib.h>

bool path_get_mtime(const char *path, int64_t *mtime)
{ (void)path; (void)mtime; return false; }
int64_t path_get_size(const char *path) { (void)path; return -1; }
int64_t filestream_read_file(const char *path, void **buf, int64_t *len)
{ (void)path; (void)buf; (void)len; return 0; }

bool gfx_surface_submit_image(gfx_surface_t *s, struct texture_image *img)
{
   (void)s;
   free(img->pixels);
   free(img);
   return false;
}
void gfx_display_draw_texture_slice(gfx_display_t *p_disp, void *userdata,
      unsigned video_dims, int x, int y, unsigned src_dims,
      unsigned dst_dims, unsigned dims, float *color, unsigned offset,
      float scale_factor, uintptr_t texture, math_matrix_4x4 *mymat)
{ (void)p_disp; (void)userdata; (void)video_dims; (void)x; (void)y;
  (void)src_dims; (void)dst_dims; (void)dims; (void)color; (void)offset;
  (void)scale_factor; (void)texture; (void)mymat; }

gfx_animation_t *anim_widgets_get_ptr(void)
{ static gfx_animation_t anim; return &anim; }
bool gfx_animation_ticker_widget(gfx_animation_ctx_ticker_t *ticker)
{ strlcpy(ticker->s, ticker->str, ticker->s_len); return false; }
