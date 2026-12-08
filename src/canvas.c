/* ======================================================================
   软件画布实现：像素混合、圆角矩形、椭圆、圆环、粗线段、旋转/翻转/染色贴图。
   ====================================================================== */

#include "canvas.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

void canvas_init(Canvas *c, int w, int h, uint32_t *buf)
{
    c->w  = w;
    c->h  = h;
    c->px = buf;
}

void canvas_clear(Canvas *c, uint32_t color)
{
    int i, n = c->w * c->h;
    for (i = 0; i < n; i++)
        c->px[i] = color;
}

static void clamp_span(int *lo, int *hi, int limit)
{
    if (*lo < 0) *lo = 0;
    if (*hi > limit) *hi = limit;
}

void canvas_pixel(Canvas *c, int x, int y, uint32_t color)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h)
        return;
    c->px[(long)y * c->w + x] = color;
}

void canvas_blend(Canvas *c, int x, int y, uint32_t color)
{
    uint32_t dst;
    int      a, sr, sg, sb, dr, dg, db;

    if (x < 0 || y < 0 || x >= c->w || y >= c->h)
        return;
    a = (int)((color >> 24) & 0xFFu);
    if (a == 0)
        return;

    dst = c->px[(long)y * c->w + x];
    if (a == 255) {
        c->px[(long)y * c->w + x] = color;
        return;
    }

    sr = (int)((color >> 16) & 0xFFu);
    sg = (int)((color >> 8)  & 0xFFu);
    sb = (int)( color        & 0xFFu);
    dr = (int)((dst >> 16) & 0xFFu);
    dg = (int)((dst >> 8)  & 0xFFu);
    db = (int)( dst        & 0xFFu);

    dr = (sr * a + dr * (255 - a)) / 255;
    dg = (sg * a + dg * (255 - a)) / 255;
    db = (sb * a + db * (255 - a)) / 255;

    c->px[(long)y * c->w + x] = RGBA(dr, dg, db, 255);
}

void canvas_fill_rect(Canvas *c, int x, int y, int w, int h, uint32_t color)
{
    int i, j, x0 = x, x1 = x + w, y0 = y, y1 = y + h;
    clamp_span(&x0, &x1, c->w);
    clamp_span(&y0, &y1, c->h);
    if ((color >> 24) == 255u) {
        for (j = y0; j < y1; j++) {
            uint32_t *row = c->px + (long)j * c->w;
            for (i = x0; i < x1; i++)
                row[i] = color;
        }
    } else {
        for (j = y0; j < y1; j++)
            for (i = x0; i < x1; i++)
                canvas_blend(c, i, j, color);
    }
}

void canvas_fill_rect_round(Canvas *c, int x, int y, int w, int h,
                            int r, uint32_t color)
{
    int i, j;
    int x0 = x, x1 = x + w, y0 = y, y1 = y + h;
    int rl, rr, rt, rb;
    clamp_span(&x0, &x1, c->w);
    clamp_span(&y0, &y1, c->h);
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r < 0) r = 0;

    rl = x + r;   rr = x + w - r - 1;
    rt = y + r;   rb = y + h - r - 1;

    for (j = y0; j < y1; j++) {
        for (i = x0; i < x1; i++) {
            int ccx = (i < rl) ? rl : (i > rr ? rr : i);
            int ccy = (j < rt) ? rt : (j > rb ? rb : j);
            long dx = (long)(i - ccx);
            long dy = (long)(j - ccy);
            if (dx * dx + dy * dy <= (long)r * r)
                canvas_blend(c, i, j, color);
        }
    }
}

void canvas_fill_ellipse(Canvas *c, int cx, int cy, int rx, int ry,
                         uint32_t color)
{
    int x, y, x0, x1, y0, y1;
    if (rx <= 0 || ry <= 0) return;

    x0 = cx - rx; x1 = cx + rx + 1;
    y0 = cy - ry; y1 = cy + ry + 1;
    clamp_span(&x0, &x1, c->w);
    clamp_span(&y0, &y1, c->h);

    for (y = y0; y < y1; y++) {
        long dy = (long)(y - cy);
        for (x = x0; x < x1; x++) {
            long dx = (long)(x - cx);
            if (dx * dx * ry * ry + dy * dy * rx * rx <=
                (long)rx * rx * ry * ry)
                canvas_blend(c, x, y, color);
        }
    }
}

void canvas_draw_ring(Canvas *c, int cx, int cy, int r, int thickness,
                      uint32_t color)
{
    int x, y, x0, x1, y0, y1;
    long r_out, r_in;
    if (r <= 0 || thickness <= 0) return;

    r_out = (long)r * r;
    r_in  = (r > thickness) ? (long)(r - thickness) * (r - thickness) : 0L;

    x0 = cx - r - 1; x1 = cx + r + 2;
    y0 = cy - r - 1; y1 = cy + r + 2;
    clamp_span(&x0, &x1, c->w);
    clamp_span(&y0, &y1, c->h);

    for (y = y0; y < y1; y++) {
        long dy = (long)(y - cy);
        for (x = x0; x < x1; x++) {
            long dx = (long)(x - cx);
            long d2 = dx * dx + dy * dy;
            if (d2 <= r_out && d2 >= r_in)
                canvas_blend(c, x, y, color);
        }
    }
}

void canvas_draw_line(Canvas *c, int x0, int y0, int x1, int y1,
                      int thickness, uint32_t color)
{
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int steps = (dx > dy) ? dx : dy;
    int i, half;

    if (thickness < 1) thickness = 1;
    half = thickness / 2;
    if (steps == 0) {
        canvas_fill_rect(c, x0 - half, y0 - half, thickness, thickness, color);
        return;
    }

    for (i = 0; i <= steps; i++) {
        int px = x0 + (x1 - x0) * i / steps;
        int py = y0 + (y1 - y0) * i / steps;
        if (thickness <= 1)
            canvas_blend(c, px, py, color);
        else
            canvas_fill_rect(c, px - half, py - half, thickness, thickness, color);
    }
}

/* 竖直线性渐变填充（用于 P3R 深海蓝->电光青透明蒙版与水光渐层） */
void canvas_fill_grad_v(Canvas *c, int x, int y, int w, int h,
                        uint32_t top_col, uint32_t bot_col)
{
    int i, j;
    int x0 = x, x1 = x + w, y0 = y, y1 = y + h;
    int ta = (int)((top_col >> 24) & 0xFFu), ba = (int)((bot_col >> 24) & 0xFFu);
    int tr = (int)((top_col >> 16) & 0xFFu), br = (int)((bot_col >> 16) & 0xFFu);
    int tg = (int)((top_col >> 8)  & 0xFFu), bg = (int)((bot_col >> 8)  & 0xFFu);
    int tb = (int)( top_col        & 0xFFu), bb = (int)( bot_col        & 0xFFu);

    if (w <= 0 || h <= 0) return;
    clamp_span(&x0, &x1, c->w);
    clamp_span(&y0, &y1, c->h);

    for (j = y0; j < y1; j++) {
        int t  = (h > 1) ? ((j - y) * 255 / (h - 1)) : 0;
        int a  = ta + (ba - ta) * t / 255;
        int r  = tr + (br - tr) * t / 255;
        int g  = tg + (bg - tg) * t / 255;
        int b  = tb + (bb - tb) * t / 255;
        uint32_t col = RGBA(r, g, b, a);
        if (a <= 0) continue;
        if (a >= 255) {
            uint32_t *row = c->px + (long)j * c->w;
            for (i = x0; i < x1; i++)
                row[i] = col;
        } else {
            for (i = x0; i < x1; i++)
                canvas_blend(c, i, j, col);
        }
    }
}

/* 通用扫描线多边形填充（支持半透明，画 P3R 玻璃碎片/斜切缎带/尖角徽章） */
void canvas_fill_poly(Canvas *c, const int *xs, const int *ys, int n,
                      uint32_t color)
{
    int min_y, max_y, y, i, j;
    int nodes[16];

    if (n < 3 || n > 16 || ((color >> 24) & 0xFFu) == 0u)
        return;

    min_y = ys[0]; max_y = ys[0];
    for (i = 1; i < n; i++) {
        if (ys[i] < min_y) min_y = ys[i];
        if (ys[i] > max_y) max_y = ys[i];
    }
    if (min_y < 0) min_y = 0;
    if (max_y >= c->h) max_y = c->h - 1;

    for (y = min_y; y <= max_y; y++) {
        int cnt = 0;
        j = n - 1;
        for (i = 0; i < n; i++) {
            if ((ys[i] <= y && ys[j] > y) || (ys[j] <= y && ys[i] > y)) {
                int ix = xs[i] + (int)((long)(y - ys[i]) * (long)(xs[j] - xs[i]) /
                                       (long)(ys[j] - ys[i]));
                if (cnt < 16)
                    nodes[cnt++] = ix;
            }
            j = i;
        }
        /* 简单插入排序交点 */
        for (i = 1; i < cnt; i++) {
            int key = nodes[i];
            int k = i - 1;
            while (k >= 0 && nodes[k] > key) {
                nodes[k + 1] = nodes[k];
                k--;
            }
            nodes[k + 1] = key;
        }
        for (i = 0; i + 1 < cnt; i += 2) {
            int x0 = nodes[i];
            int x1 = nodes[i + 1];
            int x;
            if (x1 < 0 || x0 >= c->w) continue;
            if (x0 < 0) x0 = 0;
            if (x1 >= c->w) x1 = c->w - 1;
            if ((color >> 24) == 255u) {
                uint32_t *row = c->px + (long)y * c->w;
                for (x = x0; x <= x1; x++)
                    row[x] = color;
            } else {
                for (x = x0; x <= x1; x++)
                    canvas_blend(c, x, y, color);
            }
        }
    }
}

/* 斜切平行四边形：顶边整体偏移 skew_x，形成 P3R 标志性动感斜角条 */
void canvas_fill_skew_rect(Canvas *c, int x, int y, int w, int h,
                           int skew_x, uint32_t color)
{
    int xs[4], ys[4];
    xs[0] = x + skew_x;     ys[0] = y;
    xs[1] = x + w + skew_x; ys[1] = y;
    xs[2] = x + w;          ys[2] = y + h;
    xs[3] = x;              ys[3] = y + h;
    canvas_fill_poly(c, xs, ys, 4, color);
}

void canvas_draw_skew_border(Canvas *c, int x, int y, int w, int h,
                             int skew_x, int thickness, uint32_t color)
{
    int x0 = x + skew_x,     y0 = y;
    int x1 = x + w + skew_x, y1 = y;
    int x2 = x + w,          y2 = y + h;
    int x3 = x,              y3 = y + h;
    canvas_draw_line(c, x0, y0, x1, y1, thickness, color);
    canvas_draw_line(c, x1, y1, x2, y2, thickness, color);
    canvas_draw_line(c, x2, y2, x3, y3, thickness, color);
    canvas_draw_line(c, x3, y3, x0, y0, thickness, color);
}

/* ---------------- 贴图 ---------------- */

void canvas_draw_sprite(Canvas *c, const Sprite *s, int x, int y)
{
    int i, j;
    if (s == NULL || s->bgra == NULL)
        return;

    for (j = 0; j < s->h; j++) {
        int ty = y + j;
        if (ty < 0 || ty >= c->h) continue;
        for (i = 0; i < s->w; i++) {
            int tx = x + i;
            const uint8_t *p;
            if (tx < 0 || tx >= c->w) continue;
            p = s->bgra + ((long)j * s->w + i) * 4;
            if (p[3] == 0) continue;
            if (p[3] == 255) {
                c->px[(long)ty * c->w + tx] = RGBA(p[2], p[1], p[0], 255);
            } else {
                int a = (int)p[3];
                int sr = (int)p[2], sg = (int)p[1], sb = (int)p[0];
                uint32_t dst = c->px[(long)ty * c->w + tx];
                int dr = (int)((dst >> 16) & 0xFFu);
                int dg = (int)((dst >> 8)  & 0xFFu);
                int db = (int)( dst        & 0xFFu);
                dr = (sr * a + dr * (255 - a)) / 255;
                dg = (sg * a + dg * (255 - a)) / 255;
                db = (sb * a + db * (255 - a)) / 255;
                c->px[(long)ty * c->w + tx] = RGBA(dr, dg, db, 255);
            }
        }
    }
}

/* 最近邻硬边缩放贴图：保持 100% 锐利像素方块感，绝不模糊 */
void canvas_draw_sprite_scaled(Canvas *c, const Sprite *s, int x, int y,
                               int w, int h)
{
    int i, j;
    if (s == NULL || s->bgra == NULL || w <= 0 || h <= 0)
        return;

    for (j = 0; j < h; j++) {
        int ty = y + j;
        int sy;
        if (ty < 0 || ty >= c->h) continue;
        sy = j * s->h / h;
        if (sy >= s->h) sy = s->h - 1;

        for (i = 0; i < w; i++) {
            int tx = x + i;
            int sx;
            const uint8_t *p;
            if (tx < 0 || tx >= c->w) continue;
            sx = i * s->w / w;
            if (sx >= s->w) sx = s->w - 1;
            p = s->bgra + ((long)sy * s->w + sx) * 4;
            if (p[3] < 128) continue;
            c->px[(long)ty * c->w + tx] = RGBA(p[2], p[1], p[0], 255);
        }
    }
}

/* 最近邻硬边旋转/翻转/染色贴图：像素风角色旋转不糊边 */
void canvas_draw_sprite_rot_tint(Canvas *c, const Sprite *s, float cx, float cy,
                                 float angle, float scale, int flip_x,
                                 uint32_t tint, int tint_pct)
{
    float ca, sa, ex, ey;
    int   bx0, by0, bx1, by1, x, y;
    int   tr = (int)((tint >> 16) & 0xFFu);
    int   tg = (int)((tint >> 8)  & 0xFFu);
    int   tb = (int)( tint        & 0xFFu);

    if (s == NULL || s->bgra == NULL || scale <= 0.01f)
        return;
    if (tint_pct < 0) tint_pct = 0;
    if (tint_pct > 100) tint_pct = 100;

    ca = (float)cos(angle) * scale;
    sa = (float)sin(angle) * scale;
    ex = (float)s->w * 0.5f;
    ey = (float)s->h * 0.5f;

    bx0 = (int)(cx - (fabsf(ca) * ex + fabsf(sa) * ey)) - 1;
    bx1 = (int)(cx + (fabsf(ca) * ex + fabsf(sa) * ey)) + 1;
    by0 = (int)(cy - (fabsf(sa) * ex + fabsf(ca) * ey)) - 1;
    by1 = (int)(cy + (fabsf(sa) * ex + fabsf(ca) * ey)) + 1;

    clamp_span(&bx0, &bx1, c->w);
    clamp_span(&by0, &by1, c->h);

    for (y = by0; y < by1; y++) {
        for (x = bx0; x < bx1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float sxf, syf;
            int   ix, iy, r, g, b;
            const uint8_t *p;

            sxf = ( dx * ca + dy * sa) / (scale * scale) + ex;
            syf = (-dx * sa + dy * ca) / (scale * scale) + ey;
            if (flip_x)
                sxf = (float)s->w - 1.0f - sxf;
            if (sxf < 0.0f || syf < 0.0f ||
                sxf >= (float)s->w || syf >= (float)s->h)
                continue;

            ix = (int)sxf;
            iy = (int)syf;
            p = s->bgra + ((long)iy * s->w + ix) * 4;
            if (p[3] < 128) continue;

            r = (int)p[2];
            g = (int)p[1];
            b = (int)p[0];
            if (tint_pct > 0) {
                r = (r * (100 - tint_pct) + tr * tint_pct) / 100;
                g = (g * (100 - tint_pct) + tg * tint_pct) / 100;
                b = (b * (100 - tint_pct) + tb * tint_pct) / 100;
            }
            c->px[(long)y * c->w + x] = RGBA(r, g, b, 255);
        }
    }
}

void canvas_draw_sprite_rot(Canvas *c, const Sprite *s, float cx, float cy,
                            float angle, float scale)
{
    canvas_draw_sprite_rot_tint(c, s, cx, cy, angle, scale, 0, 0, 0);
}

/* 支持独立 X/Y 弹性缩放（Squash & Stretch）与穿墙半透明的像素精灵渲染 */
void canvas_draw_sprite_rot_scale2_tint(Canvas *c, const Sprite *s, float cx, float cy,
                                        float angle, float sx_scale, float sy_scale,
                                        int flip_x, uint32_t tint, int tint_pct, int alpha_pct)
{
    float ca, sa, ex, ey, max_s;
    int   bx0, by0, bx1, by1, x, y;
    int   tr = (int)((tint >> 16) & 0xFFu);
    int   tg = (int)((tint >> 8)  & 0xFFu);
    int   tb = (int)( tint        & 0xFFu);

    if (s == NULL || s->bgra == NULL || sx_scale <= 0.05f || sy_scale <= 0.05f)
        return;
    if (tint_pct < 0) tint_pct = 0;
    if (tint_pct > 100) tint_pct = 100;
    if (alpha_pct <= 0) return;
    if (alpha_pct > 100) alpha_pct = 100;

    ca = (float)cos(angle);
    sa = (float)sin(angle);
    ex = (float)s->w * 0.5f;
    ey = (float)s->h * 0.5f;
    max_s = (sx_scale > sy_scale) ? sx_scale : sy_scale;

    bx0 = (int)(cx - (fabsf(ca) * ex + fabsf(sa) * ey) * max_s) - 2;
    bx1 = (int)(cx + (fabsf(ca) * ex + fabsf(sa) * ey) * max_s) + 2;
    by0 = (int)(cy - (fabsf(sa) * ex + fabsf(ca) * ey) * max_s) - 2;
    by1 = (int)(cy + (fabsf(sa) * ex + fabsf(ca) * ey) * max_s) + 2;

    clamp_span(&bx0, &bx1, c->w);
    clamp_span(&by0, &by1, c->h);

    for (y = by0; y < by1; y++) {
        for (x = bx0; x < bx1; x++) {
            float dx = (float)x + 0.5f - cx;
            float dy = (float)y + 0.5f - cy;
            float sxf = ( dx * ca + dy * sa) / sx_scale + ex;
            float syf = (-dx * sa + dy * ca) / sy_scale + ey;
            int   ix, iy, r, g, b;
            const uint8_t *p;

            if (flip_x)
                sxf = (float)s->w - 1.0f - sxf;
            if (sxf < 0.0f || syf < 0.0f ||
                sxf >= (float)s->w || syf >= (float)s->h)
                continue;

            ix = (int)sxf;
            iy = (int)syf;
            p = s->bgra + ((long)iy * s->w + ix) * 4;
            if (p[3] < 128) continue;

            r = (int)p[2];
            g = (int)p[1];
            b = (int)p[0];
            if (tint_pct > 0) {
                r = (r * (100 - tint_pct) + tr * tint_pct) / 100;
                g = (g * (100 - tint_pct) + tg * tint_pct) / 100;
                b = (b * (100 - tint_pct) + tb * tint_pct) / 100;
            }
            if (alpha_pct >= 100) {
                c->px[(long)y * c->w + x] = RGBA(r, g, b, 255);
            } else {
                uint32_t dst = c->px[(long)y * c->w + x];
                int dr = (int)((dst >> 16) & 0xFFu);
                int dg = (int)((dst >> 8)  & 0xFFu);
                int db = (int)( dst        & 0xFFu);
                r = (r * alpha_pct + dr * (100 - alpha_pct)) / 100;
                g = (g * alpha_pct + dg * (100 - alpha_pct)) / 100;
                b = (b * alpha_pct + db * (100 - alpha_pct)) / 100;
                c->px[(long)y * c->w + x] = RGBA(r, g, b, 255);
            }
        }
    }
}

void canvas_draw_sprite_row(Canvas *c, const Sprite *s, int src_y,
                            int x, int y, uint32_t tint, int tint_pct)
{
    int i;
    int tr = (int)((tint >> 16) & 0xFFu);
    int tg = (int)((tint >> 8)  & 0xFFu);
    int tb = (int)( tint        & 0xFFu);

    if (s == NULL || s->bgra == NULL)
        return;
    if (src_y < 0 || src_y >= s->h || y < 0 || y >= c->h)
        return;
    if (tint_pct < 0) tint_pct = 0;
    if (tint_pct > 100) tint_pct = 100;

    for (i = 0; i < s->w; i++) {
        int tx = x + i;
        const uint8_t *p;
        int a, r, g, b;
        if (tx < 0 || tx >= c->w)
            continue;
        p = s->bgra + ((long)src_y * s->w + i) * 4;
        a = (int)p[3];
        if (a == 0)
            continue;

        r = (int)p[2];
        g = (int)p[1];
        b = (int)p[0];
        if (tint_pct > 0) {
            r = (r * (100 - tint_pct) + tr * tint_pct) / 100;
            g = (g * (100 - tint_pct) + tg * tint_pct) / 100;
            b = (b * (100 - tint_pct) + tb * tint_pct) / 100;
        }

        if (a == 255) {
            c->px[(long)y * c->w + tx] = RGBA(r, g, b, 255);
        } else {
            uint32_t dst = c->px[(long)y * c->w + tx];
            int dr = (int)((dst >> 16) & 0xFFu);
            int dg = (int)((dst >> 8)  & 0xFFu);
            int db = (int)( dst        & 0xFFu);
            dr = (r * a + dr * (255 - a)) / 255;
            dg = (g * a + dg * (255 - a)) / 255;
            db = (b * a + db * (255 - a)) / 255;
            c->px[(long)y * c->w + tx] = RGBA(dr, dg, db, 255);
        }
    }
}
