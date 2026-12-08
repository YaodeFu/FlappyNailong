#ifndef CANVAS_H
#define CANVAS_H

/* ======================================================================
   纯软件画布：直接往 32 位内存像素里写，不依赖任何图形库。
   像素顺序：B, G, R, A（小端 32 位正好是 0xAARRGGBB）。
   ====================================================================== */

#include <stdint.h>

typedef struct {
    int       w;
    int       h;
    uint32_t *px;
} Canvas;

typedef struct {
    int             w;
    int             h;
    const uint8_t  *bgra;
} Sprite;

#define RGBA(r, g, b, a) \
    ((uint32_t)(((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | \
                ((uint32_t)(g) << 8)  |  (uint32_t)(b)))

void canvas_init(Canvas *c, int w, int h, uint32_t *buf);
void canvas_clear(Canvas *c, uint32_t color);
void canvas_pixel(Canvas *c, int x, int y, uint32_t color);
void canvas_blend(Canvas *c, int x, int y, uint32_t color);

void canvas_fill_rect(Canvas *c, int x, int y, int w, int h, uint32_t color);
void canvas_fill_rect_round(Canvas *c, int x, int y, int w, int h,
                            int r, uint32_t color);
void canvas_fill_ellipse(Canvas *c, int cx, int cy, int rx, int ry,
                         uint32_t color);
void canvas_draw_ring(Canvas *c, int cx, int cy, int r, int thickness,
                      uint32_t color);
void canvas_draw_line(Canvas *c, int x0, int y0, int x1, int y1,
                      int thickness, uint32_t color);
void canvas_fill_grad_v(Canvas *c, int x, int y, int w, int h,
                        uint32_t top_col, uint32_t bot_col);
void canvas_fill_poly(Canvas *c, const int *xs, const int *ys, int n,
                      uint32_t color);
void canvas_fill_skew_rect(Canvas *c, int x, int y, int w, int h,
                           int skew_x, uint32_t color);
void canvas_draw_skew_border(Canvas *c, int x, int y, int w, int h,
                             int skew_x, int thickness, uint32_t color);

void canvas_draw_sprite(Canvas *c, const Sprite *s, int x, int y);
void canvas_draw_sprite_scaled(Canvas *c, const Sprite *s, int x, int y,
                               int w, int h);
void canvas_draw_sprite_rot(Canvas *c, const Sprite *s, float cx, float cy,
                            float angle, float scale);
void canvas_draw_sprite_rot_tint(Canvas *c, const Sprite *s, float cx, float cy,
                                 float angle, float scale, int flip_x,
                                 uint32_t tint, int tint_pct);
void canvas_draw_sprite_rot_scale2_tint(Canvas *c, const Sprite *s, float cx, float cy,
                                        float angle, float sx_scale, float sy_scale,
                                        int flip_x, uint32_t tint, int tint_pct, int alpha_pct);
void canvas_draw_sprite_row(Canvas *c, const Sprite *s, int src_y,
                            int x, int y, uint32_t tint, int tint_pct);

#endif /* CANVAS_H */
