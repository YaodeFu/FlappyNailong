/* ======================================================================
   渲染层 · 纯像素风 × Persona 3 Reload 极简美学：
   - 100% 像素级渲染（无任何平滑 GDI 字体），内置 16px 硬边中英点阵字库
   - 所有几何元素、敌人、东方弹幕、斜切卡片与边框按 2px 逻辑像素格阶梯对齐
   - 极致精简文字，删光所有啰嗦小字，每一屏一眼即懂
   ====================================================================== */

#include "fb.h"
#include "vfx.h"
#include "canvas.h"
#include "assets.h"
#include "font.h"
#include "zh_font.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* ---------------- P3R 像素调色板 ---------------- */
#define P3R_NAVY        0xFF061335u
#define P3R_NAVY_MID    0xFF0C2664u
#define P3R_COBALT      0xFF1050FFu
#define P3R_CYAN        0xFF00E5FFu
#define P3R_ICE         0xFFD6F4FFu
#define P3R_WHITE       0xFFFFFFFFu
#define P3R_YELLOW      0xFFFFE824u
#define P3R_MINT        0xFF28F5A8u
#define P3R_CRIMSON     0xFFFF1F5Au
#define P3R_SHADOW      0xFF030A1Eu
#define P3R_DIM         0xFF3A507Au

/* ---------------- P3R 缓动函数与动效辅助 ---------------- */

static float clamp01(float x)
{
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

static float ease_out_cubic(float t)
{
    float u = 1.0f - clamp01(t);
    return 1.0f - u * u * u;
}

static float ease_out_back(float t)
{
    float u = clamp01(t) - 1.0f;
    const float c1 = 1.45f;
    const float c3 = c1 + 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

static float ease_out_expo(float t)
{
    float x = clamp01(t);
    if (x >= 1.0f) return 1.0f;
    return 1.0f - (float)pow(2.0, (double)(-10.0f * x));
}

static float anim_prog(float timer, float delay, float dur)
{
    if (dur <= 0.001f) return 1.0f;
    return clamp01((timer - delay) / dur);
}

/* ---------------- 2px 像素格对齐绘图辅助 ---------------- */

static int snap2(int v) { return v & ~1; }

/* 2px 阶梯像素圆（复古像素感，无平滑边缘） */
static void px_circle(Canvas *c, int cx, int cy, int r, uint32_t col)
{
    int x, y;
    long r2 = (long)r * r;
    cx = snap2(cx); cy = snap2(cy);
    for (y = -r; y <= r; y += 2) {
        for (x = -r; x <= r; x += 2) {
            if ((long)x * x + (long)y * y <= r2)
                canvas_fill_rect(c, cx + x, cy + y, 2, 2, col);
        }
    }
}

static void px_ring(Canvas *c, int cx, int cy, int r, int thick, uint32_t col)
{
    int x, y;
    long r_out = (long)r * r;
    long r_in  = (r > thick) ? (long)(r - thick) * (r - thick) : 0L;
    cx = snap2(cx); cy = snap2(cy);
    for (y = -r; y <= r; y += 2) {
        for (x = -r; x <= r; x += 2) {
            long d2 = (long)x * x + (long)y * y;
            if (d2 <= r_out && d2 >= r_in)
                canvas_fill_rect(c, cx + x, cy + y, 2, 2, col);
        }
    }
}

/* 2px 阶梯像素斜切平行四边形（P3R 斜角 + 真·像素锯齿阶梯！） */
static void px_skew_rect(Canvas *c, int x, int y, int w, int h,
                         int skew_x, uint32_t col)
{
    int row;
    y = snap2(y); h = snap2(h);
    if (h <= 0 || w <= 0) return;
    for (row = 0; row < h; row += 2) {
        int off = snap2(skew_x * (h - row) / h);
        canvas_fill_rect(c, snap2(x) + off, y + row, snap2(w), 2, col);
    }
}

static void px_skew_border(Canvas *c, int x, int y, int w, int h,
                           int skew_x, int thick, uint32_t col)
{
    int row, t = (thick < 2) ? 2 : snap2(thick);
    y = snap2(y); h = snap2(h); w = snap2(w); x = snap2(x);
    if (h <= 0 || w <= 0) return;
    /* 顶底两道硬边 */
    canvas_fill_rect(c, x + snap2(skew_x), y, w, t, col);
    canvas_fill_rect(c, x, y + h - t, w, t, col);
    /* 左右两道 2px 像素阶梯斜边 */
    for (row = 0; row < h; row += 2) {
        int off = snap2(skew_x * (h - row) / h);
        canvas_fill_rect(c, x + off, y + row, t, 2, col);
        canvas_fill_rect(c, x + off + w - t, y + row, t, 2, col);
    }
}

/* 2px 像素阶梯粗线 */
static void px_line(Canvas *c, int x0, int y0, int x1, int y1,
                    int thick, uint32_t col)
{
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;
    int steps = ((adx > ady) ? adx : ady) / 2;
    int i, t = (thick < 2) ? 2 : snap2(thick);
    if (steps < 1) steps = 1;
    for (i = 0; i <= steps; i++) {
        int px = snap2(x0 + dx * i / steps);
        int py = snap2(y0 + dy * i / steps);
        canvas_fill_rect(c, px - t / 2, py - t / 2, t, t, col);
    }
}

/* ---------------- UTF-8 思源黑体 4-bit 抗锯齿多字重渲染引擎 ---------------- */

static int zh_pick_style(int bold, int italic)
{
    if (italic) return ZH_STYLE_BOLD_ITAL;
    if (bold)   return ZH_STYLE_BOLD;
    return ZH_STYLE_REGULAR;
}

static uint32_t utf8_next(const char **ps)
{
    const unsigned char *p = (const unsigned char *)(*ps);
    uint32_t cp;
    if (p[0] == 0) return 0;
    if (p[0] < 0x80u) {
        *ps += 1;
        return (uint32_t)p[0];
    }
    if ((p[0] & 0xE0u) == 0xC0u && p[1]) {
        cp = ((uint32_t)(p[0] & 0x1Fu) << 6) | (uint32_t)(p[1] & 0x3Fu);
        *ps += 2;
        return cp;
    }
    if ((p[0] & 0xF0u) == 0xE0u && p[1] && p[2]) {
        cp = ((uint32_t)(p[0] & 0x0Fu) << 12) |
             ((uint32_t)(p[1] & 0x3Fu) << 6)  |
             (uint32_t)(p[2] & 0x3Fu);
        *ps += 3;
        return cp;
    }
    if ((p[0] & 0xF8u) == 0xF0u && p[1] && p[2] && p[3]) {
        cp = ((uint32_t)(p[0] & 0x07u) << 18) |
             ((uint32_t)(p[1] & 0x3Fu) << 12) |
             ((uint32_t)(p[2] & 0x3Fu) << 6)  |
             (uint32_t)(p[3] & 0x3Fu);
        *ps += 4;
        return cp;
    }
    *ps += 1;
    return '?';
}

static int px_text_width_styled(const char *s, int scale, int style)
{
    int w = 0;
    while (*s) {
        uint32_t cp = utf8_next(&s);
        if (cp == ' ') {
            w += 5 * scale;
        } else {
            const ZhGlyph *g = zh_font_find(cp, style);
            w += (g ? (int)g->adv : 8) * scale;
        }
    }
    return w;
}

static void draw_px_glyph(Canvas *c, const ZhGlyph *g, int x, int y,
                          int scale, uint32_t col)
{
    const uint8_t *alpha_buf = zh_font_alpha_buf();
    uint32_t base_a = (col >> 24) & 0xFFu;
    uint32_t rgb    = col & 0x00FFFFFFu;
    int r, k, sy, sx;
    int gw = (int)g->w;
    int gh = (int)g->h;
    int gx = x + (int)g->xoff * scale;
    int gy = y + (int)g->yoff * scale;
    if (base_a == 0u || gw <= 0 || gh <= 0) return;

    for (r = 0; r < gh; r++) {
        for (k = 0; k < gw; k++) {
            uint32_t nidx = g->offset + (uint32_t)(r * gw + k);
            uint8_t byte  = alpha_buf[nidx >> 1];
            uint32_t a4   = (nidx & 1u) ? (uint32_t)(byte & 0x0Fu) : (uint32_t)(byte >> 4);
            uint32_t a;
            if (a4 == 0u) continue;
            a = (a4 * 17u * base_a + 127u) / 255u;
            if (a == 0u) continue;
            if (scale == 1) {
                canvas_blend(c, gx + k, gy + r, (a << 24) | rgb);
            } else {
                uint32_t px_col = (a << 24) | rgb;
                int py0 = gy + r * scale;
                int px0 = gx + k * scale;
                for (sy = 0; sy < scale; sy++)
                    for (sx = 0; sx < scale; sx++)
                        canvas_blend(c, px0 + sx, py0 + sy, px_col);
            }
        }
    }
}

static void draw_px_text(Canvas *c, const char *s, int x, int y,
                         int scale, int bold, int italic,
                         uint32_t color, uint32_t shadow)
{
    const char *p = s;
    int cx = x;
    int style = zh_pick_style(bold, italic);
    if (shadow != 0u) {
        int sh = (scale >= 2) ? 2 : 1;
        draw_px_text(c, s, x + sh, y + sh, scale, bold, italic, shadow, 0u);
    }
    while (*p) {
        uint32_t cp = utf8_next(&p);
        if (cp == ' ') {
            cx += 5 * scale;
        } else {
            const ZhGlyph *g = zh_font_find(cp, style);
            if (g != NULL) {
                draw_px_glyph(c, g, cx, y, scale, color);
                cx += (int)g->adv * scale;
            } else {
                cx += 8 * scale;
            }
        }
    }
}

static void draw_px_text_center(Canvas *c, const char *s, int x, int w, int y,
                                int scale, int bold, int italic,
                                uint32_t color, uint32_t shadow)
{
    int tw = px_text_width_styled(s, scale, zh_pick_style(bold, italic));
    draw_px_text(c, s, x + (w - tw) / 2, y, scale, bold, italic, color, shadow);
}

/* ---------------- 5x7 复古大像素斜体英数字 ---------------- */

static int glyph5x7_index(char ch)
{
    int i;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    for (i = 0; i < FONT_COUNT; i++)
        if (FONT_CHARS[i] == ch) return i;
    return -1;
}

static int width5x7(const char *s, int scale)
{
    int n = 0;
    while (*s++) n++;
    return (n == 0) ? 0 : (n * 6 * scale - scale);
}

static void draw_5x7_italic(Canvas *c, const char *s, int x, int y, int scale,
                            uint32_t color, uint32_t shadow)
{
    int row, col;
    if (shadow != 0u)
        draw_5x7_italic(c, s, x + scale, y + scale, scale, shadow, 0u);
    while (*s) {
        int gi = glyph5x7_index(*s);
        if (gi >= 0) {
            for (row = 0; row < 7; row++) {
                int slant = ((6 - row) * scale / 4) & ~1;
                for (col = 0; col < 5; col++) {
                    if (FONT_5X7[gi][col] & (1u << row))
                        canvas_fill_rect(c, x + col * scale + slant,
                                         y + row * scale, scale, scale, color);
                }
            }
        }
        x += 6 * scale;
        s++;
    }
}

/* ---------------- P3R 像素水泡、月相与水下玻璃底 ---------------- */

static void draw_px_bubbles(Canvas *c, int count)
{
    static const int bx[8] = { 42, 112, 196, 286, 368, 434, 152, 324 };
    static const int br[8] = { 14,  8,  20,  10,  16,  22,  12,  14 };
    static const int bs[8] = { 22, 36,  18,  30,  24,  16,  28,  20 };
    int i;
    if (count > 8) count = 8;
    for (i = 0; i < count; i++) {
        int y = WIN_H - ((int)(game.time * (float)bs[i] + (float)(i * 97)) % (WIN_H + 64)) + 32;
        int x = bx[i] + (int)(6.0f * (float)sin((double)(game.time * 1.4f + (float)i)));
        int r = br[i];
        px_ring(c, x, y, r, 2, RGBA(140, 240, 255, 115));
        canvas_fill_rect(c, snap2(x - r / 3), snap2(y - r / 3), 4, 4, RGBA(255, 255, 255, 150));
    }
}

static void draw_p3r_px_backdrop(Canvas *c, int relic_mode)
{
    int y;
    /* 轻透深海蓝底（不糊住底层像素画） */
    for (y = 0; y < WIN_H; y += 2) {
        int t = y * 255 / WIN_H;
        int r = relic_mode ? (8 + t * 8 / 255) : (5 + t * 6 / 255);
        int g = relic_mode ? (14 + t * 26 / 255) : (16 + t * 42 / 255);
        int b = relic_mode ? (48 + t * 64 / 255) : (48 + t * 88 / 255);
        canvas_fill_rect(c, 0, y, WIN_W, 2, RGBA(r, g, b, 192));
    }

    /* 2 道斜切半透明像素水光束 */
    px_skew_rect(c, -60, 0, 150, 320, 180, RGBA(0, 229, 255, 22));
    px_skew_rect(c, 220, 340, 220, 380, 180, RGBA(16, 80, 255, 34));

    draw_px_bubbles(c, 7);
}

static void draw_px_moon(Canvas *c, int cx, int cy, int r, int stage)
{
    int phase = (stage - 1) % 3;
    px_circle(c, cx, cy, r, P3R_YELLOW);
    if (phase == 0)      px_circle(c, cx - 6, cy - 2, r - 2, P3R_NAVY);
    else if (phase == 1) px_circle(c, cx - 10, cy, r - 4, P3R_NAVY);
    px_ring(c, cx, cy, r + 2, 2, P3R_WHITE);
}

/* P3R 暗影时钟背景旋转几何水印 */
static void draw_p3r_clock_watermark(Canvas *c, int cx, int cy, int r, float rot, uint32_t col)
{
    int i;
    px_ring(c, cx, cy, r, 2, col);
    px_ring(c, cx, cy, r - 14, 2, col);
    for (i = 0; i < 12; i++) {
        float a = rot + (6.28318f * (float)i) / 12.0f;
        int x0 = cx + (int)((float)cos(a) * (float)(r - 12));
        int y0 = cy + (int)((float)sin(a) * (float)(r - 12));
        int x1 = cx + (int)((float)cos(a) * (float)(r - 2));
        int y1 = cy + (int)((float)sin(a) * (float)(r - 2));
        px_line(c, x0, y0, x1, y1, (i % 3 == 0) ? 4 : 2, col);
    }
}

/* 像素锁头图标（未解锁奶龙标识） */
static void draw_px_lock(Canvas *c, int cx, int cy, uint32_t col)
{
    cx = snap2(cx); cy = snap2(cy);
    canvas_fill_rect(c, cx - 6, cy - 12, 12, 2, col);
    canvas_fill_rect(c, cx - 8, cy - 10, 2, 8, col);
    canvas_fill_rect(c, cx + 6, cy - 10, 2, 8, col);
    canvas_fill_rect(c, cx - 10, cy - 2, 20, 14, col);
    canvas_fill_rect(c, cx - 2, cy + 2, 4, 6, P3R_NAVY);
}

/* 按钮/卡片上的 P3R 斜切高光扫光 */
static void draw_p3r_shimmer(Canvas *c, int rx, int ry, int rw, int rh, int skew,
                             float speed, uint32_t col)
{
    float cycle = (float)fmod((double)(game.time * speed), 2.4);
    if (cycle < 1.0f) {
        int sx = rx + (int)(cycle * (float)(rw + 40)) - 30;
        int sw = 24;
        if (sx < rx) { sw -= (rx - sx); sx = rx; }
        if (sx + sw > rx + rw) sw = (rx + rw) - sx;
        if (sw > 4)
            px_skew_rect(c, sx, ry + 2, sw, rh - 4, skew, col);
    }
}

/* 通用 P3R 斜切交互按钮（带悬浮滑移、点击高光闪与扫光） */
static void draw_p3r_button(Canvas *c, int x, int y, int w, int h, int skew,
                            int btn_id, uint32_t fill, uint32_t border, uint32_t accent,
                            const char *label, uint32_t txt_col, int scale_5x7)
{
    int hovered = (game.hover_ui_btn == btn_id);
    int flashed = (game.btn_flash_timer > 0.0f && game.btn_flash_id == btn_id);
    int ox = hovered ? 8 : 0;
    uint32_t bg = flashed ? P3R_WHITE : (hovered ? P3R_WHITE : fill);
    uint32_t fg = flashed ? P3R_NAVY : (hovered ? P3R_NAVY : txt_col);
    uint32_t sh = hovered ? accent : P3R_SHADOW;

    px_skew_rect(c, x - 6, y + 6, w, h, skew, sh);
    px_skew_rect(c, x + ox, y, w, h, skew, bg);
    px_skew_rect(c, x + ox, y, 12, h, skew, accent);
    px_skew_border(c, x + ox, y, w, h, skew, hovered ? 4 : 2, hovered ? P3R_YELLOW : border);

    if (hovered) {
        draw_p3r_shimmer(c, x + ox, y, w, h, skew, 1.8f, RGBA(0, 229, 255, 85));
    }

    if (scale_5x7 > 0) {
        int tw = width5x7(label, scale_5x7);
        int ty = y + (h - 7 * scale_5x7) / 2;
        draw_5x7_italic(c, label, x + ox + (w - tw) / 2 + 6, ty, scale_5x7,
                        fg, hovered ? 0u : P3R_SHADOW);
    } else {
        int ty = y + (h - 16) / 2;
        draw_px_text_center(c, label, x + ox + 12, w - 12, ty, 1, 1, 1,
                            fg, hovered ? 0u : P3R_SHADOW);
    }
}

/* ---------------- 像素化糖果背景、无缝柱子与地面 ---------------- */

static void draw_background(Canvas *c, int sx, int sy)
{
    canvas_draw_sprite(c, asset(ASSET_BG), sx, sy);
    if (game.bird.dark_hour_t > 0.0f) {
        /* 薄荷青·苍蓝影时间：暗影时停青绿滤镜 + 巨型齿轮表盘 */
        canvas_fill_rect(c, 0, 0, WIN_W, SKY_H, RGBA(4, 34, 52, 118));
        draw_p3r_clock_watermark(c, WIN_W / 2, SKY_H / 2, 148,
                                 game.time * 0.25f, RGBA(40, 245, 224, 72));
    } else if (game.bird.time_active) {
        canvas_fill_rect(c, 0, 0, WIN_W, SKY_H, RGBA(0, 140, 255, 36));
    }
}

static void draw_ground(Canvas *c, int sx, int sy)
{
    const Sprite *ground = asset(ASSET_GROUND);
    int scroll = snap2((int)(game.time * game.speed * 0.85f) % WIN_W);
    canvas_draw_sprite(c, ground, -scroll + snap2(sx), SKY_H + snap2(sy));
    canvas_draw_sprite(c, ground, WIN_W - scroll + snap2(sx), SKY_H + snap2(sy));
}

static void pipe_loop_range(int variant, int *loop_y0, int *loop_y1)
{
    /* 新绘的 3 套纯像素柱子均无底座，整段直柱身即可无缝竖直循环 */
    switch (variant) {
    case 1:  *loop_y0 = 8; *loop_y1 = 168; break;
    case 2:  *loop_y0 = 4; *loop_y1 = 164; break;
    default: *loop_y0 = 4; *loop_y1 = 166; break;
    }
}

static void draw_pipe_column(Canvas *c, int variant, int x, int y, int h,
                             int cap_at_bottom, int sx, int sy)
{
    const Sprite *body;
    const Sprite *cap;
    int cx = snap2(x + sx);
    int loop_y0, loop_y1, period, d;

    switch (variant) {
    case 1:  body = asset(ASSET_PIPE1_BODY); cap = asset(ASSET_PIPE1_CAP); break;
    case 2:  body = asset(ASSET_PIPE2_BODY); cap = asset(ASSET_PIPE2_CAP); break;
    default: body = asset(ASSET_PIPE0_BODY); cap = asset(ASSET_PIPE0_CAP); break;
    }
    if (h <= 0 || cap == NULL || body == NULL || cap->h <= 0 || body->h <= 0)
        return;

    pipe_loop_range(variant, &loop_y0, &loop_y1);
    if (loop_y1 > body->h) loop_y1 = body->h;
    period = loop_y1 - loop_y0;
    if (period <= 0) period = body->h;

    for (d = 0; d < h; d++) {
        int ty = cap_at_bottom ? (y + h - 1 - d + snap2(sy)) : (y + d + snap2(sy));
        if (d < cap->h) {
            canvas_draw_sprite_row(c, cap, d, cx, ty, P3R_WHITE, 0);
        } else {
            int bd = d - cap->h;
            if (bd >= loop_y0)
                bd = loop_y0 + (bd - loop_y0) % period;
            canvas_draw_sprite_row(c, body, bd, cx, ty, P3R_WHITE, 0);
        }
    }
}

static void draw_pipes(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < PIPE_COUNT; i++) {
        Pipe *p = &game.pipes[i];
        int x, gap_top, gap_bot;
        if (!p->active) continue;
        x = (int)p->x;
        if (x > WIN_W + 40 || x + PIPE_W < -40) continue;
        gap_top = snap2((int)p->gap_top);
        gap_bot = snap2((int)(p->gap_top + (p->gap_h > 40.0f ? p->gap_h : (float)PIPE_GAP)));
        draw_pipe_column(c, p->variant, x, 0, gap_top, 1, sx, sy);
        draw_pipe_column(c, p->variant, x, gap_bot, WIN_H - gap_bot, 0, sx, sy);
    }
}

/* ---------------- 纯像素敌人、Boss 与东方像素弹幕 ---------------- */

static void draw_px_magic_circle(Canvas *c, int cx, int cy, int r,
                                 float rot, uint32_t col)
{
    int i;
    px_ring(c, cx, cy, r, 2, col);
    for (i = 0; i < 6; i++) {
        float a1 = rot + (float)i * 1.0472f;
        float a2 = a1 + 2.0944f;
        px_line(c, cx + (int)((float)cos(a1) * (float)r),
                   cy + (int)((float)sin(a1) * (float)r),
                   cx + (int)((float)cos(a2) * (float)r),
                   cy + (int)((float)sin(a2) * (float)r), 2, col);
    }
}

static void draw_enemies(Canvas *c, int sx, int sy)
{
    int i, k;
    for (i = 0; i < ENEMY_MAX; i++) {
        Enemy *e = &game.enemies[i];
        const EnemyDexDef *dex;
        const Sprite *sp;
        int ex, ey, jx = 0, jy = 0;
        uint32_t tint_col = 0xFFFFFFu;
        int tint_pct = 0;
        int alpha_pct = 100;
        float wobble, sx_s, sy_s;
        if (!e->active) continue;

        dex = enemy_dex_def(e->type);
        sp  = asset(dex->asset_id);
        ex  = snap2((int)e->x + sx);
        ey  = snap2((int)e->y + sy);
        sx_s = (e->scale_x > 0.1f) ? e->scale_x : 1.0f;
        sy_s = (e->scale_y > 0.1f) ? e->scale_y : 1.0f;
        wobble = 0.06f * (float)sin((double)(e->age * 4.5f + (float)i));

        /* 蓄力预警抖动 */
        if (e->charge_t > 0.08f) {
            int amp = (int)(e->charge_t * 4.5f);
            if (amp > 0) {
                jx = ((int)(game.time * 60.0f + (float)i) % 2 == 0) ? amp : -amp;
                jy = ((int)(game.time * 47.0f + (float)i) % 2 == 0) ? -amp : amp;
            }
        }

        /* 角色专属程序化背景光效与动作组件 */
        if (e->type == EN_BOSS_EGG) {
            draw_px_magic_circle(c, ex, ey, 64, game.time * 1.1f, RGBA(255, 232, 36, 175));
            draw_px_magic_circle(c, ex, ey, 48, -game.time * 1.8f, RGBA(0, 229, 255, 145));
            wobble *= 0.6f;
        } else if (e->type == EN_BOSS_POOP) {
            draw_px_magic_circle(c, ex, ey, 66, -game.time * 1.4f, RGBA(0, 229, 255, 175));
            draw_px_magic_circle(c, ex, ey, 48, game.time * 2.1f, RGBA(255, 31, 90, 155));
            wobble *= 0.5f;
        } else if (e->type == EN_BOSS_PLANE) {
            /* 奶航客机：双发引擎蓝白喷射尾焰 + 雷达航道环 */
            int flen = 22 + ((int)(game.time * 32.0f) % 14);
            px_ring(c, ex, ey, 62, 2, RGBA(0, 229, 255, 115));
            canvas_fill_rect(c, ex + 36, ey - 16, flen, 8, RGBA(0, 229, 255, 210));
            canvas_fill_rect(c, ex + 36, ey - 14, flen - 8, 4, P3R_WHITE);
            canvas_fill_rect(c, ex + 36, ey + 10, flen, 8, RGBA(255, 168, 40, 210));
            canvas_fill_rect(c, ex + 36, ey + 12, flen - 8, 4, P3R_YELLOW);
            wobble *= 0.35f;
        } else if (e->type == EN_BOSS_OCTO) {
            /* 八爪奶皇：紫青双旋深渊墨环 */
            draw_px_magic_circle(c, ex, ey, 68, -game.time * 1.6f, RGBA(192, 107, 255, 175));
            draw_px_magic_circle(c, ex, ey, 50, game.time * 2.3f, RGBA(0, 229, 255, 145));
            wobble *= 0.55f;
        } else if (e->type == EN_BOSS_SUN) {
            /* 耀日奶神：12道旋转金色日冕光芒 + 双层烈阳环 */
            for (k = 0; k < 12; k++) {
                float a = game.time * 0.9f + (6.2832f * (float)k) / 12.0f;
                int x1 = ex + (int)((float)cos(a) * 44.0f);
                int y1 = ey + (int)((float)sin(a) * 44.0f);
                int x2 = ex + (int)((float)cos(a) * 74.0f);
                int y2 = ey + (int)((float)sin(a) * 74.0f);
                px_line(c, x1, y1, x2, y2, (k % 2 == 0) ? 4 : 2,
                        (k % 2 == 0) ? RGBA(255, 232, 36, 200) : RGBA(255, 110, 30, 170));
            }
            px_ring(c, ex, ey, 60, 2, RGBA(255, 232, 36, 170));
            wobble *= 0.4f;
        } else if (e->type == EN_MOSQUITO) {
            /* 嗡嗡奶蚊：高频扇动半透明像素翅膀 */
            int wy = ((int)(e->age * 42.0f) % 2 == 0) ? -14 : -4;
            canvas_fill_rect(c, ex + 4, ey + wy - 10, 16, 8, RGBA(210, 248, 255, 185));
            canvas_fill_rect(c, ex + 8, ey + wy - 8, 10, 4, P3R_WHITE);
        } else if (e->type == EN_BALLOON) {
            /* 倒吊气球奶：周围飘浮彩色小糖泡 */
            int b1 = ((int)(e->age * 30.0f)) % 24;
            px_ring(c, ex - 20, ey - 10 - b1, 4, 2, RGBA(255, 232, 36, 150));
            px_ring(c, ex + 20, ey + 6 - ((b1 + 12) % 24), 4, 2, RGBA(0, 229, 255, 150));
        } else if (e->type == EN_ZEBRA && (e->pattern_step == 1 || e->pattern_step == 2)) {
            /* 冲锋奶斑马：蓄力警示环 / 冲锋速度线 */
            if (e->pattern_step == 1) {
                px_ring(c, ex, ey, 34 - (int)(e->charge_t * 14.0f), 2, P3R_CRIMSON);
            } else {
                canvas_fill_rect(c, ex + 22, ey - 10, 24, 2, P3R_YELLOW);
                canvas_fill_rect(c, ex + 26, ey + 2,  30, 2, P3R_WHITE);
                canvas_fill_rect(c, ex + 20, ey + 12, 22, 2, P3R_YELLOW);
            }
        } else if (e->type == EN_GOOSE && e->charge_t > 0.15f) {
            /* 长颈奶鹅：瞄准红激光提示线 */
            canvas_fill_rect(c, BIRD_X, ey - 16, ex - BIRD_X - 18, 2, RGBA(255, 50, 90, 145));
        }

        /* 穿墙幽灵半透明特效 / 影时间冰冻 / 受击白闪 */
        if (e->phasing_now) {
            alpha_pct = 54;
            tint_col  = 0x00E5FFu;
            tint_pct  = 42;
            px_ring(c, ex, ey, (int)e->r + 4, 2, RGBA(0, 229, 255, 165));
        } else if (game.bird.dark_hour_t > 0.0f) {
            tint_col = 0x28F5E0u;
            tint_pct = 32;
        }
        if (e->flash > 0.0f) {
            tint_col = 0xFFFFFFu;
            tint_pct = (int)(e->flash * 82.0f);
            alpha_pct = 100;
        }

        canvas_draw_sprite_rot_scale2_tint(c, sp, (float)(ex + jx), (float)(ey + jy),
                                           wobble, sx_s, sy_s, 0,
                                           tint_col, tint_pct, alpha_pct);

        if (!e->is_boss && e->hp < e->max_hp) {
            int bw = 38;
            int fill = snap2((int)((float)bw * e->hp / e->max_hp));
            if (fill < 2) fill = 2;
            canvas_fill_rect(c, ex - bw / 2, ey - (int)e->r - 12, bw, 6, P3R_NAVY);
            canvas_fill_rect(c, ex - bw / 2 + 2, ey - (int)e->r - 10, fill - 2, 2, P3R_CRIMSON);
        }
    }
}

/* v1.3.6 草莓绘制：用 Celeste 原作贴图（红 16x16，金 180x160）。
   显示大小固定与贴图文件尺寸无关：红 32x32，金 36x32（按贴图长宽比）。
   贴图缺失时用像素占位（明确标记，非原作图）。 */
static void draw_strawberries(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < STRAWBERRY_MAX; i++) {
        Strawberry *b = &game.berries[i];
        int bx, by, dw, dh;
        const Sprite *sp;
        if (!b->active) continue;
        bx = snap2((int)b->x + sx);
        by = snap2((int)b->y + sy);
        if (!b->carried)
            by += (int)(3.0f * (float)sin((double)b->bob));
        sp = asset(b->golden ? ASSET_STRAWBERRY_GOLD : ASSET_STRAWBERRY);
        dw = b->golden ? 36 : 32;
        dh = 32;
        if (sp != NULL && sp->w > 0 && sp->h > 0) {
            int pulse = b->golden ? (int)(2.0f * (float)sin((double)(game.time * 5.0f))) : 0;
            canvas_draw_sprite_scaled(c, sp, bx - dw / 2, by - dh / 2, dw, dh);
            if (b->golden)
                px_ring(c, bx, by, 20 + pulse, 2, RGBA(255, 233, 51, 160));
        } else {
            /* TODO_STRAWBERRY_SPRITE：贴图缺失时的临时像素占位（非原作图） */
            canvas_fill_rect(c, bx - 8, by - 6, 16, 14, b->golden ? 0xFFDEC02Au : 0xFFDE2A2Au);
            canvas_fill_rect(c, bx - 4, by - 10, 8, 4, 0xFF6ABE30u);
            canvas_fill_rect(c, bx - 2, by - 2, 4, 4, P3R_WHITE);
        }
        if (b->carried && !b->golden) {
            /* 红草莓 2 秒收集倒计时条 */
            int bw = (int)(24.0f * clamp01(b->carry_timer / 2.0f));
            canvas_fill_rect(c, bx - 12, by - dh / 2 - 8, 24, 4, P3R_NAVY);
            if (bw > 0) canvas_fill_rect(c, bx - 12, by - dh / 2 - 8, bw, 4, 0xFFFF5F42u);
        }
    }
}

static void draw_orbs_and_bolts(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < ORB_MAX; i++) {
        Orb *o = &game.orbs[i];
        int ox, oy;
        if (!o->active) continue;
        ox = snap2((int)o->x + sx);
        oy = snap2((int)o->y + sy);
        if (o->type == ORB_XP) {
            canvas_fill_rect(c, ox - 4, oy - 4, 8, 8, P3R_NAVY);
            canvas_fill_rect(c, ox - 2, oy - 6, 4, 12, P3R_CYAN);
            canvas_fill_rect(c, ox - 6, oy - 2, 12, 4, P3R_CYAN);
            canvas_fill_rect(c, ox - 2, oy - 2, 4, 4, P3R_WHITE);
        } else if (o->type == ORB_HEAL) {
            canvas_fill_rect(c, ox - 6, oy - 6, 12, 12, P3R_CRIMSON);
            canvas_fill_rect(c, ox - 4, oy - 2, 8, 4, P3R_WHITE);
            canvas_fill_rect(c, ox - 2, oy - 4, 4, 8, P3R_WHITE);
        } else if (o->type == ORB_PIERCE) {
            /* 穿墙糖弹道具：旋转紫青光晶 + 外光环 */
            int pr = 10 + ((int)(game.time * 12.0f) % 4);
            px_ring(c, ox, oy, pr, 2, RGBA(192, 107, 255, 195));
            canvas_fill_rect(c, ox - 8, oy - 2, 16, 4, 0xFFC06BFFu);
            canvas_fill_rect(c, ox - 2, oy - 8, 4, 16, 0xFFC06BFFu);
            canvas_fill_rect(c, ox - 6, oy - 6, 12, 12, P3R_CYAN);
            canvas_fill_rect(c, ox - 2, oy - 2, 4, 4, P3R_WHITE);
        } else if (o->type == ORB_BUFF_FIRE) {
            /* v1.3.6 火力球：橙红火焰十字 + 金心 */
            px_ring(c, ox, oy, 12, 2, RGBA(255, 140, 26, 200));
            canvas_fill_rect(c, ox - 8, oy - 2, 16, 4, 0xFFFF8C1Au);
            canvas_fill_rect(c, ox - 2, oy - 8, 4, 16, 0xFFFF8C1Au);
            canvas_fill_rect(c, ox - 4, oy - 4, 8, 8, P3R_YELLOW);
            canvas_fill_rect(c, ox - 2, oy - 2, 4, 4, P3R_WHITE);
        } else if (o->type == ORB_BUFF_INVULN) {
            /* v1.3.6 无敌球：金白护盾环 */
            px_ring(c, ox, oy, 13, 3, RGBA(255, 233, 168, 220));
            canvas_fill_rect(c, ox - 7, oy - 7, 14, 14, 0xFFFFE9A8u);
            canvas_fill_rect(c, ox - 3, oy - 3, 6, 6, P3R_WHITE);
        } else if (o->type == ORB_BUFF_HOMING) {
            /* v1.3.6 追踪球：绿瞄准环 + 靶心 */
            px_ring(c, ox, oy, 13, 2, RGBA(55, 224, 138, 220));
            canvas_fill_rect(c, ox - 9, oy - 2, 18, 4, 0xFF37E08Au);
            canvas_fill_rect(c, ox - 2, oy - 9, 4, 18, 0xFF37E08Au);
            canvas_fill_rect(c, ox - 3, oy - 3, 6, 6, P3R_WHITE);
        } else {
            canvas_fill_rect(c, ox - 6, oy - 6, 12, 12, P3R_YELLOW);
            canvas_fill_rect(c, ox - 2, oy - 2, 4, 4, P3R_WHITE);
        }
    }
    draw_strawberries(c, sx, sy);

    /* #10 5 段高频分叉像素雷链（由 vfx 引擎渲染） */
    vfx_draw_bolts(c, sx, sy);
}

static void draw_pbullets(Canvas *c, int sx, int sy)
{
    const Sprite *sp = asset(ASSET_BULLET);
    int i;
    for (i = 0; i < PBULLET_MAX; i++) {
        PBullet *b = &game.pbullets[i];
        int x, y, r;
        uint32_t col;
        if (!b->active) continue;
        x = snap2((int)b->x + sx);
        y = snap2((int)b->y + sy);
        r = snap2((int)(b->r + 0.5f));
        if (r < 4) r = 4;
        col = 0xFF000000u | (uint32_t)b->color;

        if (b->type == PB_NORMAL) {
            int bw = snap2((int)((float)r * 5.6f));
            int bh = snap2((int)((float)r * 3.2f));
            if (bw < 34) bw = 34;
            if (bh < 20) bh = 20;
            if (game.bird.pierce_buff > 0.0f)
                px_ring(c, x, y, r + 4, 2, RGBA(192, 107, 255, 195));
            canvas_draw_sprite_scaled(c, sp, x - bw / 2, y - bh / 2, bw, bh);
        } else if (b->type == PB_CHARGE) {
            /* 海洋蓝长按蓄力贯穿等离子巨炮 */
            px_circle(c, x, y, r + 4, RGBA(16, 80, 255, 190));
            px_circle(c, x, y, r, P3R_CYAN);
            px_circle(c, x, y, r / 2 + 2, P3R_WHITE);
            canvas_fill_rect(c, x - r - 18, y - 4, 18, 8, RGBA(0, 229, 255, 165));
        } else if (b->type == PB_BEAM) {
            /* #9 脉动白芯龙息光束 + 两侧跳动火星 */
            int pulse = ((int)(game.time * 40.0f) % 2) ? 2 : 0;
            canvas_fill_rect(c, x - 28, y - r - pulse, 56, (r + pulse) * 2, RGBA(0, 229, 255, 195));
            canvas_fill_rect(c, x - 24, y - r / 2 - 1, 48, r + 2, P3R_WHITE);
            canvas_fill_rect(c, x - 18, y - r - 3, 4, 2, P3R_YELLOW);
            canvas_fill_rect(c, x + 8,  y + r + 2, 4, 2, P3R_CYAN);
        } else if (b->type == PB_BLADE) {
            /* #14 像素月牙风刃（真实弧形新月 + 锐利白刃） */
            int dy;
            for (dy = -r; dy <= r; dy++) {
                float u = (float)dy / (float)r;
                int bow = (int)((1.0f - u * u) * 14.0f);
                int w   = (int)((1.0f - u * u) * 7.0f) + 2;
                canvas_fill_rect(c, x - 6 + bow - w, y + dy, w + 2, 1, P3R_MINT);
                canvas_fill_rect(c, x - 4 + bow - w / 2, y + dy, (w / 2) + 1, 1, P3R_WHITE);
            }
        } else if (b->type == PB_BREATH || b->type == PB_NUKE) {
            px_circle(c, x, y, r + 2, P3R_NAVY);
            px_circle(c, x, y, r, col);
            px_circle(c, x, y, r / 2 + 2, P3R_WHITE);
        } else if (b->type == PB_BOOMERANG) {
            px_circle(c, x, y, r, 0xFFFF50A0u);
            px_ring(c, x, y, r - 4, 2, P3R_WHITE);
            canvas_fill_rect(c, x - 2, y - 2, 4, 4, P3R_YELLOW);
        } else {
            canvas_fill_rect(c, x - r, y - 2, r * 2, 4, col);
            canvas_fill_rect(c, x - 2, y - r, 4, r * 2, col);
            canvas_fill_rect(c, x - 2, y - 2, 4, 4, P3R_WHITE);
        }
    }
}

/* ---------------- 奶龙本体绘制（贴图自带小翼与手臂，无需额外绘制翅膀） ---------------- */

static void draw_bird_and_minions(Canvas *c, int sx, int sy)
{
    const Sprite *s = asset(ASSET_BIRD0 + game.skin);
    float fpx = (float)(BIRD_X + sx);
    float fpy = game.bird.y + (float)sy;
    int px = (int)(fpx + 0.5f);
    int py = (int)(fpy + 0.5f);
    int i, m = game.build.minions;
    int blink_skip = (game.bird.invuln > 0.0f && ((int)(game.time * 18.0f) % 2 == 0));

    /* 地面像素影子 */
    {
        int high = SKY_H - (int)game.bird.y;
        int rw = snap2(44 - high / 16);
        if (rw < 16) rw = 16;
        canvas_fill_rect(c, px - rw / 2, SKY_H + 4 + sy, rw, 6, RGBA(0, 0, 0, 90));
    }

    if (game.state != STATE_READY && m > 0) {
        int focused = (game.bird.focus && (game.build.focus_array || game.build.evo_fleet));
        for (i = 0; i < m; i++) {
            float mx, my;
            if (focused) {
                mx = fpx + 36.0f;
                my = fpy + ((float)i - (float)(m - 1) * 0.5f) * 20.0f;
            } else {
                float ang = game.time * 2.8f + (6.2832f * (float)i) / (float)m;
                mx = fpx + (float)cos(ang) * 38.0f;
                my = fpy + (float)sin(ang) * 38.0f;
            }
            canvas_draw_sprite_rot(c, s, mx, my, 0.0f, 0.5f);
        }
    }

    if (!blink_skip) {
        int hurt_flash = (game.bird.invuln > 1.22f);
        uint32_t tint_col = hurt_flash ? 0xFF1F5Au : 0x00E5FFu;
        int tint_pct = hurt_flash ? 78 : ((game.bird.bomb_after > 0.0f) ? 35 : 0);

        canvas_draw_sprite_rot_tint(c, s, fpx, fpy,
                                    game.bird.angle, 1.0f, 0,
                                    tint_col, tint_pct);
    }

    /* 技能与特色攻击专属战场特效层 */
    if (game.state == STATE_PLAY) {
        /* 海洋蓝：长按蓄力球 + 进度环 */
        if (game.skin == 2 && game.bird.charge_t > 0.04f) {
            float p = clamp01(game.bird.charge_t / 1.25f);
            int cr = 6 + (int)(p * 14.0f);
            px_circle(c, px + 24, py, cr + 2, RGBA(16, 80, 255, 190));
            px_circle(c, px + 24, py, cr, (p >= 0.72f) ? P3R_WHITE : P3R_CYAN);
            px_ring(c, px, py, 32 + (int)((1.0f - p) * 18.0f), 2,
                    (p >= 0.72f) ? P3R_YELLOW : P3R_CYAN);
        }
        /* 海洋蓝技能：海神终极龙息炮全屏横扫光束 */
        if (game.bird.laser_t > 0.0f) {
            int pulse = ((int)(game.time * 48.0f) % 2) ? 6 : 0;
            int bh = 68 + pulse;
            canvas_fill_rect(c, px + 22, py - bh / 2, WIN_W - px, bh, RGBA(16, 95, 255, 175));
            canvas_fill_rect(c, px + 22, py - (bh / 3), WIN_W - px, (bh * 2) / 3, RGBA(0, 235, 255, 225));
            canvas_fill_rect(c, px + 22, py - 12, WIN_W - px, 24, P3R_WHITE);
            px_circle(c, px + 24, py, 28 + pulse / 2, P3R_WHITE);
        }
        /* 樱花粉技能：240px 绯樱镜界反弹护罩 */
        if (game.bird.sakura_t > 0.0f) {
            int k;
            px_ring(c, px, py, 240, 2, RGBA(255, 112, 184, 185));
            px_ring(c, px, py, 228, 2, RGBA(255, 220, 240, 120));
            for (k = 0; k < 8; k++) {
                float a = game.time * 2.5f + (6.2832f * (float)k) / 8.0f;
                int sx2 = px + (int)((float)cos(a) * 234.0f);
                int sy2 = py + (int)((float)sin(a) * 234.0f);
                canvas_fill_rect(c, sx2 - 4, sy2 - 4, 8, 8, 0xFFFF70B8u);
                canvas_fill_rect(c, sx2 - 2, sy2 - 2, 4, 4, P3R_WHITE);
            }
        }
        /* 葡萄紫技能：6 台环绕幻影奶龙舰队 */
        if (game.bird.phantom_t > 0.0f) {
            int k;
            for (k = 0; k < 6; k++) {
                float a = game.time * 4.5f + (6.2832f * (float)k) / 6.0f;
                float fx = fpx + (float)cos(a) * 50.0f;
                float fy = fpy + (float)sin(a) * 50.0f;
                canvas_draw_sprite_rot_scale2_tint(c, s, fx, fy, 0.0f, 0.55f, 0.55f,
                                                   0, 0xC06BFFu, 45, 78);
            }
        }
        /* 焦糖绿：高速下坠铁头撞击冲击锥 + 糖心圣域霸体光环 */
        if (game.skin == 5 && game.bird.vy > 130.0f) {
            px_line(c, px - 22, py + 12, px, py + 32, 4, P3R_MINT);
            px_line(c, px + 22, py + 12, px, py + 32, 4, P3R_MINT);
            px_line(c, px - 14, py + 16, px, py + 28, 2, P3R_YELLOW);
            px_line(c, px + 14, py + 16, px, py + 28, 2, P3R_YELLOW);
        }
        if (game.bird.sanctuary_t > 0.0f) {
            px_ring(c, px, py, 38, 4, RGBA(40, 245, 168, 205));
            px_ring(c, px, py, 44, 2, RGBA(255, 232, 36, 175));
        }
    }

    /* #5 护盾能量六边形脉冲 + 6 颗环绕光点 */
    if (game.state == STATE_PLAY && game.shields > 0) {
        int sr = 27 + (int)(2.0f * (float)sin((double)(game.time * 7.0f)));
        int k;
        canvas_draw_ring(c, px, py, sr, 2, RGBA(0, 229, 255, 190));
        for (k = 0; k < 6; k++) {
            float a = game.time * 2.4f + (6.2832f * (float)k) / 6.0f;
            int nx = px + (int)((float)cos(a) * (float)sr);
            int ny = py + (int)((float)sin(a) * (float)sr);
            canvas_fill_rect(c, nx - 2, ny - 2, 4, 4, P3R_WHITE);
            canvas_fill_rect(c, nx - 1, ny - 1, 2, 2, (game.shields >= 2) ? P3R_YELLOW : P3R_CYAN);
        }
        if (game.shields >= 2)
            canvas_draw_ring(c, px, py, sr + 5, 1, RGBA(255, 232, 36, 175));
    }

    /* #3 东方常驻显核：默认始终清晰亮出中心红白判定核 + 擦弹外环 + 旋转星芒准星 */
    if (game.state == STATE_PLAY) {
        int cr = (int)(game.build.core_r + 1.0f);
        int gr = (int)game.build.graze_r;
        int k, bk = 15 + (int)(2.0f * (float)sin((double)(game.time * 8.0f)));
        if (cr < 4) cr = 4;

        /* 擦弹外圈（默认轻透青环，按 Shift 时加亮） */
        canvas_draw_ring(c, px, py, gr, 1,
                         game.bird.focus ? RGBA(0, 229, 255, 190) : RGBA(0, 229, 255, 95));
        /* 内圈 4 颗慢速逆转像素星芒点 */
        for (k = 0; k < 4; k++) {
            float a = -game.time * 2.6f + (6.2832f * (float)k) / 4.0f;
            int ix = px + (int)((float)cos(a) * (float)(cr + 10));
            int iy = py + (int)((float)sin(a) * (float)(cr + 10));
            canvas_fill_rect(c, ix - 1, iy - 1, 2, 2, P3R_YELLOW);
        }
        /* 4 角像素准星小括弧 */
        canvas_fill_rect(c, px - bk, py - bk, 4, 1, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px - bk, py - bk, 1, 4, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px + bk - 3, py - bk, 4, 1, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px + bk, py - bk, 1, 4, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px - bk, py + bk, 4, 1, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px - bk, py + bk - 3, 1, 4, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px + bk - 3, py + bk, 4, 1, RGBA(255, 255, 255, 185));
        canvas_fill_rect(c, px + bk, py + bk - 3, 1, 4, RGBA(255, 255, 255, 185));

        if (game.bird.focus) {
            for (k = 0; k < 8; k++) {
                float a = game.time * 1.8f + (6.2832f * (float)k) / 8.0f;
                int tx  = px + (int)((float)cos(a) * (float)(gr - 3));
                int ty  = py + (int)((float)sin(a) * (float)(gr - 3));
                int tx2 = px + (int)((float)cos(a) * (float)(gr + 3));
                int ty2 = py + (int)((float)sin(a) * (float)(gr + 3));
                canvas_draw_line(c, tx, ty, tx2, ty2, 1, P3R_CYAN);
            }
        }

        /* 核心判定点（红边 + 纯白像素核，默认常亮一眼可见！） */
        px_circle(c, px, py, cr + 2, P3R_CRIMSON);
        px_circle(c, px, py, cr - 2, P3R_WHITE);
    }
}

/* 100% 硬边像素风东方弹幕（白芯 + 彩边 + 2px 像素格） */
static void draw_danmaku(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < EBULLET_MAX; i++) {
        EBullet *eb = &game.ebullets[i];
        int x, y, r, col_rgb;
        uint32_t ring;
        if (!eb->active) continue;
        x = snap2((int)eb->x + sx);
        y = snap2((int)eb->y + sy);
        r = snap2((int)(eb->r + 1.0f));
        if (r < 6) r = 6;

        col_rgb = (eb->freeze > 0.0f) ? 0x00E5FF : eb->color;
        ring = 0xFF000000u | (uint32_t)col_rgb;

        if (eb->style == EB_RICE) {
            int horiz = (fabsf(eb->vx) >= fabsf(eb->vy));
            int bw = horiz ? (r * 2 + 4) : (r * 2 - 4);
            int bh = horiz ? (r * 2 - 4) : (r * 2 + 4);
            if (bw < 6) bw = 6;
            if (bh < 6) bh = 6;
            canvas_fill_rect(c, x - bw / 2 - 2, y - bh / 2 - 2, bw + 4, bh + 4, P3R_NAVY);
            canvas_fill_rect(c, x - bw / 2, y - bh / 2, bw, bh, ring);
            canvas_fill_rect(c, x - bw / 2 + 2, y - bh / 2 + 2, bw - 4, bh - 4, P3R_WHITE);
        } else if (eb->style == EB_STAR) {
            canvas_fill_rect(c, x - r - 2, y - 4, r * 2 + 4, 8, ring);
            canvas_fill_rect(c, x - 4, y - r - 2, 8, r * 2 + 4, ring);
            canvas_fill_rect(c, x - 4, y - 4, 8, 8, P3R_WHITE);
        } else {
            px_circle(c, x, y, r + 2, P3R_NAVY);
            px_circle(c, x, y, r, ring);
            px_circle(c, x, y, r - 4, P3R_WHITE);
        }

        /* #13 时停/冻结敌弹表面冰晶十字星 */
        if (eb->freeze > 0.0f) {
            int cr = r + 3;
            canvas_draw_line(c, x - cr, y, x + cr, y, 1, P3R_WHITE);
            canvas_draw_line(c, x, y - cr, x, y + cr, 1, P3R_WHITE);
            canvas_draw_line(c, x - r, y - r, x + r, y + r, 1, P3R_CYAN);
            canvas_draw_line(c, x - r, y + r, x + r, y - r, 1, P3R_CYAN);
        }
    }
}

static void draw_particles(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < PARTICLE_MAX; i++) {
        Particle *p = &game.parts[i];
        int sz;
        if (!p->active) continue;
        sz = snap2((int)p->size + 1);
        if (sz < 4) sz = 4;
        canvas_fill_rect(c, snap2((int)p->x + sx), snap2((int)p->y + sy),
                         sz, sz, 0xFF000000u | (uint32_t)p->color);
    }
}

/* ---------------- 极简 P3R 像素 HUD（零废话小字！） ---------------- */

static void draw_inv_slot(Canvas *c, int x, int y, int sz, int icon_id, int lv, int rarity);

static void draw_hud(Canvas *c)
{
    char buf[64];
    int i;
    int hud_slide = 0;

    if (game.state == STATE_READY || game.state == STATE_ROSTER)
        return;

    if (game.state == STATE_PLAY && game.state_timer < 0.42f) {
        float e = ease_out_cubic(game.state_timer / 0.42f);
        hud_slide = (int)((1.0f - e) * 140.0f);
    }

    /* 左上角：斜切像素 HP + 盾 + SP */
    px_skew_rect(c, -16 - hud_slide, 4, 212, 46, -14, RGBA(6, 19, 53, 232));
    canvas_fill_rect(c, -hud_slide, 50, 196, 2, P3R_CYAN);
    px_skew_rect(c, -hud_slide, 4, 6, 46, -4, P3R_WHITE);

    draw_5x7_italic(c, "HP", 12 - hud_slide, 10, 2, P3R_CYAN, P3R_SHADOW);
    for (i = 0; i < game.max_hp && i < 8; i++) {
        int bx = 42 - hud_slide + i * 18;
        uint32_t col = (i < game.hp)
            ? ((game.hp <= 1) ? P3R_CRIMSON : P3R_MINT)
            : 0xFF183068u;
        px_skew_rect(c, bx, 10, 14, 12, 4, col);
    }
    for (i = 0; i < game.shields && i < 3; i++) {
        int sx = 48 - hud_slide + game.max_hp * 18 + i * 14;
        canvas_fill_rect(c, sx - 4, 12, 8, 8, P3R_CYAN);
        canvas_fill_rect(c, sx - 2, 14, 4, 4, P3R_WHITE);
    }

    draw_5x7_italic(c, "SP", 12 - hud_slide, 30, 2, P3R_YELLOW, P3R_SHADOW);
    for (i = 0; i < game.max_bombs && i < 6; i++) {
        int bx = 42 - hud_slide + i * 18;
        px_skew_rect(c, bx, 30, 12, 10, 4, (i < game.bombs) ? P3R_YELLOW : 0xFF183068u);
    }
    if (game.bomb_charge > 0) {
        int cx = 44 - hud_slide + game.max_bombs * 18;
        canvas_fill_rect(c, cx, 32, 36, 6, 0xFF183068u);
        canvas_fill_rect(c, cx, 32, 36 * game.bomb_charge / 100, 6, P3R_CYAN);
    }

    /* 右上角：P3R 像素月相 + STAGE + 滚分显示 */
    px_skew_rect(c, WIN_W - 208 + hud_slide, 4, 224, 46, 14, RGBA(6, 19, 53, 232));
    px_skew_rect(c, WIN_W - 208 + hud_slide, 4, 14, 46, 14, P3R_COBALT);
    canvas_fill_rect(c, WIN_W - 208 + hud_slide, 50, 208, 2, P3R_WHITE);
    draw_px_moon(c, WIN_W - 24 + hud_slide, 26, 12, game.stage);

    snprintf(buf, sizeof(buf), "S%d", game.stage);
    draw_5x7_italic(c, buf, WIN_W - 186 + hud_slide, 14, 3, P3R_CYAN, P3R_SHADOW);
    snprintf(buf, sizeof(buf), "%d", (int)(game.score_disp + 0.5f));
    draw_5x7_italic(c, buf, WIN_W - 46 + hud_slide - width5x7(buf, 3), 14, 3, P3R_WHITE, P3R_SHADOW);

    /* v1.3.6 永久草莓计数（右上方面板第二行） */
    if (game.strawberries > 0) {
        snprintf(buf, sizeof(buf), "草莓 x%d", game.strawberries);
        draw_px_text(c, buf, WIN_W - 186 + hud_slide, 34, 1, 1, 0, 0xFFFF5F42u, 0u);
    }

    /* 穿墙糖弹 Buff / 奶龙主动技状态条（左下角贴地显示，与顶部 Boss 血条/横幅零重叠） */
    if (game.state == STATE_PLAY) {
        int st_y = SKY_H - 30;
        if (game.bird.pierce_buff > 0.0f) {
            int pw = (int)(110.0f * clamp01(game.bird.pierce_buff / 12.0f));
            px_skew_rect(c, 8, st_y, 144, 24, 6, RGBA(24, 14, 58, 224));
            px_skew_rect(c, 8, st_y, 6, 24, 6, 0xFFC06BFFu);
            canvas_fill_rect(c, 20, st_y + 18, 110, 4, 0xFF281A58u);
            if (pw > 0) canvas_fill_rect(c, 20, st_y + 18, pw, 4, 0xFFC06BFFu);
            snprintf(buf, sizeof(buf), "穿墙弹 %.1fs", game.bird.pierce_buff);
            draw_px_text(c, buf, 20, st_y + 2, 1, 1, 0, P3R_ICE, 0u);
            st_y -= 28;
        }
        /* v1.3.6 Buff 球状态条（与穿墙条同格式，向上叠加） */
        if (game.bird.fire_buff > 0.0f) {
            int pw = (int)(110.0f * clamp01(game.bird.fire_buff / 10.0f));
            px_skew_rect(c, 8, st_y, 144, 24, 6, RGBA(24, 14, 58, 224));
            px_skew_rect(c, 8, st_y, 6, 24, 6, 0xFFFF8C1Au);
            canvas_fill_rect(c, 20, st_y + 18, 110, 4, 0xFF281A58u);
            if (pw > 0) canvas_fill_rect(c, 20, st_y + 18, pw, 4, 0xFFFF8C1Au);
            snprintf(buf, sizeof(buf), "火力强化 %.1fs", game.bird.fire_buff);
            draw_px_text(c, buf, 20, st_y + 2, 1, 1, 0, P3R_ICE, 0u);
            st_y -= 28;
        }
        if (game.bird.buff_invuln > 0.0f) {
            int pw = (int)(110.0f * clamp01(game.bird.buff_invuln / 5.0f));
            px_skew_rect(c, 8, st_y, 144, 24, 6, RGBA(24, 14, 58, 224));
            px_skew_rect(c, 8, st_y, 6, 24, 6, 0xFFFFE9A8u);
            canvas_fill_rect(c, 20, st_y + 18, 110, 4, 0xFF281A58u);
            if (pw > 0) canvas_fill_rect(c, 20, st_y + 18, pw, 4, 0xFFFFE9A8u);
            snprintf(buf, sizeof(buf), "无敌护盾 %.1fs", game.bird.buff_invuln);
            draw_px_text(c, buf, 20, st_y + 2, 1, 1, 0, P3R_ICE, 0u);
            st_y -= 28;
        }
        if (game.bird.homing_buff > 0.0f) {
            int pw = (int)(110.0f * clamp01(game.bird.homing_buff / 8.0f));
            px_skew_rect(c, 8, st_y, 144, 24, 6, RGBA(24, 14, 58, 224));
            px_skew_rect(c, 8, st_y, 6, 24, 6, 0xFF37E08Au);
            canvas_fill_rect(c, 20, st_y + 18, 110, 4, 0xFF281A58u);
            if (pw > 0) canvas_fill_rect(c, 20, st_y + 18, pw, 4, 0xFF37E08Au);
            snprintf(buf, sizeof(buf), "追踪弹药 %.1fs", game.bird.homing_buff);
            draw_px_text(c, buf, 20, st_y + 2, 1, 1, 0, P3R_ICE, 0u);
            st_y -= 28;
        }
        if (game.bird.dark_hour_t > 0.0f || game.bird.laser_t > 0.0f ||
            game.bird.sakura_t > 0.0f || game.bird.phantom_t > 0.0f ||
            game.bird.sanctuary_t > 0.0f || game.bird.frenzy_t > 0.0f) {
            float rem = game.bird.dark_hour_t + game.bird.laser_t + game.bird.sakura_t +
                        game.bird.phantom_t + game.bird.sanctuary_t + game.bird.frenzy_t;
            px_skew_rect(c, 8, st_y, 156, 24, 6, RGBA(6, 24, 62, 232));
            px_skew_rect(c, 8, st_y, 6, 24, 6, P3R_YELLOW);
            snprintf(buf, sizeof(buf), "%s %.1fs", rogue_skin_skill_name(game.skin), rem);
            draw_px_text(c, buf, 20, st_y + 4, 1, 1, 0, P3R_YELLOW, 0u);
        }
    }

    /* Boss 顶部极简三段红血条 + 白色延迟掉血尾迹 */
    for (i = 0; i < ENEMY_MAX; i++) {
        Enemy *e = &game.enemies[i];
        int bw, fill, trail_fill;
        if (!e->active || !e->is_boss) continue;
        bw         = WIN_W - 56;
        fill       = snap2((int)((float)bw * e->hp / e->max_hp));
        trail_fill = snap2((int)((float)bw * game.boss_hp_trail));
        if (fill < 0) fill = 0;
        if (trail_fill < fill) trail_fill = fill;
        if (trail_fill > bw) trail_fill = bw;

        px_skew_rect(c, 24, 60, bw + 8, 14, 6, P3R_NAVY);
        if (trail_fill > fill)
            px_skew_rect(c, 28, 62, trail_fill, 10, 4, P3R_YELLOW);
        if (fill > 0)
            px_skew_rect(c, 28, 62, fill, 10, 4, (e->boss_phase >= 1) ? P3R_CRIMSON : P3R_CYAN);
        px_skew_border(c, 24, 60, bw + 8, 14, 6, 2, P3R_WHITE);
        canvas_fill_rect(c, 28 + snap2((int)((float)bw * 0.34f)), 60, 2, 14, P3R_WHITE);
        canvas_fill_rect(c, 28 + snap2((int)((float)bw * 0.68f)), 60, 2, 14, P3R_WHITE);

        if (e->is_mini) {
            snprintf(buf, sizeof(buf), "%s · 小首领",
                     enemy_mini_boss_name(e->type));
        } else {
            snprintf(buf, sizeof(buf), "%s · %s",
                     enemy_boss_name(e->type, game.stage),
                     enemy_spell_name(e->type, e->boss_phase));
        }
        draw_px_text_center(c, buf, 20, WIN_W - 40, 78, 1, 1, 0, P3R_WHITE, P3R_SHADOW);
        break;
    }

    /* PC / 短屏设备（无画布下方外挂装备区时）：在地面上方显示已选道具/技能图标与等级 */
    if (!game.external_tray && game.state == STATE_PLAY) {
        int icon_ids[10], levels[10], rarities[10];
        int n = game_collect_inventory(icon_ids, levels, rarities, 10);
        if (n > 0) {
            int start_x = 12;
            canvas_fill_rect(c, 0, WIN_H - 76, WIN_W, 48, RGBA(6, 19, 53, 178));
            canvas_fill_rect(c, 0, WIN_H - 76, WIN_W, 2, RGBA(0, 229, 255, 140));
            for (i = 0; i < n; i++) {
                draw_inv_slot(c, start_x + i * 46, WIN_H - 70, 38,
                              icon_ids[i], levels[i], rarities[i]);
            }
        }
    }

    /* 底部极简像素 EXP 进度条（平滑缓动 + 获经验亮光脉冲） */
    {
        int bar_x = 88, bar_w = WIN_W - 104;
        int xf = (game.xp_need > 0) ? snap2((int)((float)bar_w * game.xp_disp / (float)game.xp_need)) : 0;
        uint32_t bar_col = (game.xp_flash > 0.35f) ? P3R_WHITE : P3R_MINT;
        if (xf < 0) xf = 0;
        if (xf > bar_w) xf = bar_w;

        canvas_fill_rect(c, 0, WIN_H - 28, WIN_W, 28, RGBA(6, 19, 53, 228));
        canvas_fill_rect(c, 0, WIN_H - 28, WIN_W, 2, P3R_COBALT);

        px_skew_rect(c, 8, WIN_H - 24, 68, 20, 6, (game.xp_flash > 0.45f) ? P3R_CYAN : P3R_WHITE);
        snprintf(buf, sizeof(buf), "LV%d", game.level);
        draw_5x7_italic(c, buf, 18, WIN_H - 20, 2, P3R_NAVY, 0u);

        px_skew_rect(c, bar_x, WIN_H - 18, bar_w, 8, 4, 0xFF163474u);
        if (xf > 0)
            px_skew_rect(c, bar_x, WIN_H - 18, xf, 8, 4, bar_col);
    }

    /* 符卡宣言 / 超武 Cut-in 像素斜带（滑入滑出动效） */
    if (game.banner_timer > 0.0f) {
        int boff = 0;
        if (game.banner_timer < 0.20f) {
            float e = ease_out_cubic(1.0f - game.banner_timer / 0.20f);
            boff = (int)(e * (float)(WIN_W + 60));
        }
        px_skew_rect(c, -20 + boff, 114, WIN_W + 40, 56, 16, RGBA(6, 19, 53, 238));
        canvas_fill_rect(c, boff, 114, WIN_W, 2, P3R_CYAN);
        canvas_fill_rect(c, boff, 170, WIN_W, 2, P3R_WHITE);

        if (game.banner_sub[0] != '\0') {
            px_skew_rect(c, 120 + boff, 118, 240, 22, 8, P3R_WHITE);
            draw_px_text_center(c, game.banner_title, 120 + boff, 240, 121, 1, 1, 1, P3R_NAVY, 0u);
            draw_px_text_center(c, game.banner_sub, 20 + boff, WIN_W - 40, 146, 1, 1, 0, P3R_YELLOW, P3R_SHADOW);
        } else {
            draw_px_text_center(c, game.banner_title, 20 + boff, WIN_W - 40, 126, 2, 0, 1, P3R_YELLOW, P3R_SHADOW);
        }
    }
}

/* ---------------- 像素图标精灵切片渲染（icons.bin: 62x 48x48） ---------------- */

static void draw_icon_at(Canvas *c, int icon_idx, int cx, int cy, int target_sz)
{
    const Sprite *atlas = asset(ASSET_ICONS);
    Sprite sub;
    if (atlas == NULL || atlas->bgra == NULL || atlas->w < ICON_SIZE)
        return;
    if (icon_idx < 0 || icon_idx >= ICON_COUNT)
        return;
    if (atlas->h < (icon_idx + 1) * ICON_SIZE)
        return;
    sub.w    = ICON_SIZE;
    sub.h    = ICON_SIZE;
    sub.bgra = atlas->bgra + (size_t)icon_idx * (size_t)(ICON_SIZE * ICON_SIZE * 4);
    canvas_draw_sprite_scaled(c, &sub,
                              cx - target_sz / 2, cy - target_sz / 2,
                              target_sz, target_sz);
}

static uint32_t rarity_panel_tint(int rarity)
{
    switch (rarity) {
    case RARITY_RARE:   return 0xFFC2F3FFu; /* 冰青亮底 */
    case RARITY_EPIC:   return 0xFFE6CCFFu; /* 浅紫亮底 */
    case RARITY_LEGEND: return 0xFFFFF2B0u; /* 流金亮底 */
    case RARITY_EVOLVE: return 0xFFFFC8D8u; /* 绯红亮底 */
    default:            return 0xFFDCEBFFu; /* 浅蓝银白底（对应参考图） */
    }
}

/* 绘制单个已选道具/技能槽位（带像素图标、品质边与等级角标） */
static void draw_inv_slot(Canvas *c, int x, int y, int sz, int icon_id, int lv, int rarity)
{
    char lbuf[12];
    uint32_t bcol = rogue_rarity_color(rarity);
    canvas_fill_rect(c, x, y, sz, sz, RGBA(6, 19, 53, 224));
    canvas_fill_rect(c, x, y, sz, 2, bcol);
    canvas_fill_rect(c, x, y + sz - 2, sz, 2, bcol);
    canvas_fill_rect(c, x, y, 2, sz, bcol);
    canvas_fill_rect(c, x + sz - 2, y, 2, sz, bcol);

    draw_icon_at(c, icon_id, x + sz / 2, y + sz / 2 - 2, sz - 8);

    if (lv > 0) {
        snprintf(lbuf, sizeof(lbuf), "%d", lv);
        canvas_fill_rect(c, x + sz - 14, y + sz - 12, 13, 11, P3R_NAVY);
        draw_5x7_italic(c, lbuf, x + sz - 11, y + sz - 10, 1, P3R_YELLOW, 0u);
    } else {
        /* Boss 遗物金色 R 徽标 */
        canvas_fill_rect(c, x + sz - 14, y + sz - 12, 13, 11, P3R_YELLOW);
        draw_5x7_italic(c, "R", x + sz - 11, y + sz - 10, 1, P3R_NAVY, 0u);
    }
}

/* 高屏手机画布下方独立构筑装备栏（480x120 像素画布） */
void render_bottom_tray(void *opaque)
{
    Canvas *c = (Canvas *)opaque;
    int icon_ids[16], levels[16], rarities[16];
    int n, i;
    char buf[48];

    if (c == NULL || c->px == NULL) return;
    canvas_fill_rect(c, 0, 0, c->w, c->h, P3R_NAVY);
    canvas_fill_rect(c, 0, 0, c->w, 2, P3R_COBALT);

    if (game.state != STATE_PLAY && game.state != STATE_LEVELUP &&
        game.state != STATE_RELIC && game.state != STATE_REWARD_INTRO &&
        game.state != STATE_OVER) {
        /* 主菜单/图鉴页保持极简暗影底纹 */
        draw_px_bubbles(c, 3);
        return;
    }

    n = game_collect_inventory(icon_ids, levels, rarities, 16);

    /* 左侧竖向标题条 */
    px_skew_rect(c, -6, 6, 76, 20, 8, P3R_COBALT);
    snprintf(buf, sizeof(buf), "技能 %d", n);
    draw_px_text(c, buf, 8, 9, 1, 1, 0, P3R_YELLOW, 0u);

    /* 2 行 x 8 列装备图标网格（含等级角标） */
    for (i = 0; i < 16; i++) {
        int col = i % 8;
        int row = i / 8;
        int sx  = 10 + col * 58;
        int sy  = 30 + row * 44;
        if (i < n) {
            draw_inv_slot(c, sx, sy, 40, icon_ids[i], levels[i], rarities[i]);
        } else if (row == 0 || n > 8) {
            canvas_fill_rect(c, sx, sy, 40, 40, RGBA(12, 30, 74, 150));
            canvas_fill_rect(c, sx, sy, 40, 2, RGBA(40, 80, 145, 130));
            canvas_fill_rect(c, sx, sy + 38, 40, 2, RGBA(40, 80, 145, 130));
        }
    }
}

/* 2px 像素阶梯斜带：左边缘 [yl0..yl1]，右边缘 [yr0..yr1]，用于 P3R 对角分屏 */
static void px_diag_band(Canvas *c, int yl0, int yl1, int yr0, int yr1,
                         uint32_t col)
{
    int x;
    for (x = 0; x < WIN_W; x += 2) {
        int y0 = snap2(yl0 + (yr0 - yl0) * x / WIN_W);
        int y1 = snap2(yl1 + (yr1 - yl1) * x / WIN_W);
        if (y1 > y0)
            canvas_fill_rect(c, x, y0, 2, y1 - y0, col);
    }
}

/* ---------------- 严格按钮矩形定义与命中判定 ---------------- */

static int hit_rect(int cx, int cy, int x, int y, int w, int h)
{
    return (cx >= x && cx <= x + w && cy >= y && cy <= y + h);
}

static void skin_card_rect(int idx, int *rx, int *ry, int *rw, int *rh)
{
    int col = idx % 2;
    int row = idx / 2;
    *rw = 204;
    *rh = 132;
    *rx = snap2(24 + col * 222);
    *ry = snap2(156 + row * 144);
}

int render_ui_hit_test(int canvas_x, int canvas_y)
{
    if (canvas_x < 0 || canvas_x >= WIN_W || canvas_y < 0 || canvas_y >= WIN_H)
        return UI_HIT_NONE;

    if (game.state == STATE_READY) {
        if (game.show_tutorial) {
            if (hit_rect(canvas_x, canvas_y, 74, 548, 326, 52))
                return UI_HIT_TUTORIAL_OK;
            return UI_HIT_NONE;
        }
        if (game.show_update_modal) {
            if (hit_rect(canvas_x, canvas_y, 58, 456, 172, 46))
                return UI_HIT_UPDATE_GO;
            if (hit_rect(canvas_x, canvas_y, 246, 456, 172, 46))
                return UI_HIT_UPDATE_CLOSE;
            return UI_HIT_NONE;
        }
        /* 开局询问框打开时只认框里的两个按钮，点框外无反应 */
        if (game.show_start_ask) {
            if (hit_rect(canvas_x, canvas_y, 56, 396, 180, 52))
                return UI_HIT_ASK_SHOP;
            if (hit_rect(canvas_x, canvas_y, 244, 396, 180, 52))
                return UI_HIT_ASK_START;
            return UI_HIT_NONE;
        }
        /* v1.3.6 草莓商店：面板打开时只认面板内的按钮，点面板外无反应 */
        if (game.show_shop) {
            int ti, pi;
            if (hit_rect(canvas_x, canvas_y, 252, 540, 180, 44))
                return UI_HIT_SHOP_CLOSE;
            if (hit_rect(canvas_x, canvas_y, 48, 540, 180, 44))
                return UI_HIT_SHOP_REROLL;
            for (ti = 0; ti < 4; ti++) {
                if (hit_rect(canvas_x, canvas_y, 48, 216 + ti * 56, 384, 48))
                    return UI_HIT_SHOP_TIER_BASE + ti;
            }
            for (pi = 0; pi < 3; pi++) {
                if (hit_rect(canvas_x, canvas_y, 48 + pi * 128, 448, 120, 72))
                    return UI_HIT_SHOP_PICK_BASE + pi;
            }
            return UI_HIT_NONE;
        }
        if (hit_rect(canvas_x, canvas_y, 12, 12, 136, 30))
            return UI_HIT_UPDATE;
        if (hit_rect(canvas_x, canvas_y, 34, 536, 412, 58))
            return UI_HIT_START;
        if (hit_rect(canvas_x, canvas_y, 44, 608, 392, 48))
            return UI_HIT_ROSTER;
        if (hit_rect(canvas_x, canvas_y, 44, 664, 392, 40))
            return UI_HIT_SHOP;
        return UI_HIT_NONE;
    }

    if (game.state == STATE_OVER) {
        if (hit_rect(canvas_x, canvas_y, 44, 490, 392, 54))
            return UI_HIT_RETRY;
        if (hit_rect(canvas_x, canvas_y, 56, 560, 368, 48))
            return UI_HIT_TO_MENU;
        return UI_HIT_NONE;
    }

    if (game.state == STATE_ROSTER) {
        if (hit_rect(canvas_x, canvas_y, 18, 92, 104, 38))
            return UI_HIT_TAB_SKIN;
        if (hit_rect(canvas_x, canvas_y, 130, 92, 104, 38))
            return UI_HIT_TAB_MOB;
        if (hit_rect(canvas_x, canvas_y, 242, 92, 104, 38))
            return UI_HIT_TAB_ITEM;
        if (hit_rect(canvas_x, canvas_y, 354, 92, 104, 38))
            return UI_HIT_TAB_ACH;
        if (hit_rect(canvas_x, canvas_y, 64, 642, 352, 46))
            return UI_HIT_BACK;

        if (game.roster_tab == 0) {
            int i, rx, ry, rw, rh;
            for (i = 0; i < SKIN_COUNT; i++) {
                skin_card_rect(i, &rx, &ry, &rw, &rh);
                if (hit_rect(canvas_x, canvas_y, rx, ry, rw, rh))
                    return UI_HIT_SKIN_BASE + i;
            }
        } else {
            if (hit_rect(canvas_x, canvas_y, 24, 584, 152, 40))
                return UI_HIT_PAGE_PREV;
            if (hit_rect(canvas_x, canvas_y, 300, 584, 152, 40))
                return UI_HIT_PAGE_NEXT;
        }
        return UI_HIT_NONE;
    }

    return UI_HIT_NONE;
}

/* ---------------- P3R 精致动态待机主菜单 ---------------- */

/* v1.3.6 草莓商店面板：花草莓买开局天赋（每局最多一个）。
   档位：1 草莓普通 / 2 稀有 / 4 史诗 / 8 传说；刷新三选一每次 1 草莓。
   布局与 render_ui_hit_test 里的命中矩形必须一一对应。 */
static void draw_shop_overlay(Canvas *c)
{
    static const char *tier_names[4] = { "普通", "稀有", "史诗", "传说" };
    char buf[64];
    int i, j;

    canvas_fill_rect(c, 0, 0, WIN_W, WIN_H, RGBA(3, 10, 30, 200));

    px_skew_rect(c, 24, 102, WIN_W - 56, 512, 14, P3R_SHADOW);
    px_skew_rect(c, 30, 96, WIN_W - 56, 512, 14, P3R_NAVY);
    px_skew_border(c, 30, 96, WIN_W - 56, 512, 14, 4, P3R_CYAN);

    px_skew_rect(c, 22, 110, 320, 42, 12, P3R_WHITE);
    px_skew_rect(c, 22, 110, 12, 42, 12, P3R_CRIMSON);
    draw_px_text(c, "草莓商店 · 开局天赋", 48, 123, 1, 1, 1, P3R_NAVY, 0u);

    snprintf(buf, sizeof(buf), "拥有草莓 %d 颗（永久计数）", game.strawberries);
    draw_px_text(c, buf, 56, 168, 1, 1, 0, P3R_ICE, 0u);
    if (game.shop_picked_card >= 0) {
        snprintf(buf, sizeof(buf), "已选：%s，开局生效",
                 rogue_card_def(game.shop_picked_card)->name);
        draw_px_text(c, buf, 56, 192, 1, 1, 0, P3R_YELLOW, 0u);
    } else {
        draw_px_text(c, "每局开局最多带一个天赋", 56, 192, 1, 1, 0, P3R_ICE, 0u);
    }

    for (i = 0; i < 4; i++) {
        int y = 216 + i * 56;
        int price = game_shop_tier_price(i);
        uint32_t rc = rogue_rarity_color(i);
        int afford = (game.strawberries >= price);
        int sel = (game.shop_rarity == i);
        px_skew_rect(c, 48, y, 384, 48, 10, sel ? P3R_WHITE : P3R_NAVY_MID);
        px_skew_rect(c, 48, y, 8, 48, 10, rc);
        if (sel)
            px_skew_border(c, 48, y, 384, 48, 10, 2, P3R_YELLOW);
        snprintf(buf, sizeof(buf), "%d 草莓 · %s天赋 三选一%s",
                 price, tier_names[i], afford ? "" : "（不够）");
        draw_px_text(c, buf, 68, y + 10, 1, 1, 0,
                     sel ? P3R_NAVY : (afford ? rc : P3R_DIM), 0u);
        draw_px_text(c, "点此开出三选一", 68, y + 30, 1, 0, 0,
                     sel ? P3R_NAVY : P3R_ICE, 0u);
    }

    if (game.shop_choice_count > 0) {
        draw_px_text(c, "三选一（点一张带入开局）", 56, 428, 1, 0, 0, P3R_ICE, 0u);
        for (j = 0; j < game.shop_choice_count; j++) {
            const CardDef *cd = rogue_card_def(game.shop_choices[j]);
            int x = 48 + j * 128;
            uint32_t rc = rogue_rarity_color(cd->rarity);
            px_skew_rect(c, x, 448, 120, 72, 10, P3R_NAVY_MID);
            px_skew_border(c, x, 448, 120, 72, 10, 2, rc);
            draw_px_text(c, cd->name, x + 8, 458, 1, 0, 0, P3R_WHITE, 0u);
            snprintf(buf, sizeof(buf), "%s · %s",
                     rogue_rarity_name(cd->rarity), rogue_tag_name(cd->tag));
            draw_px_text(c, buf, x + 8, 486, 1, 0, 0, rc, 0u);
        }
    }

    draw_p3r_button(c, 48, 540, 180, 44, 10, UI_HIT_SHOP_REROLL,
                    P3R_NAVY_MID, P3R_CYAN, P3R_YELLOW,
                    "刷新(1草莓)", P3R_YELLOW, 0);
    draw_p3r_button(c, 252, 540, 180, 44, 10, UI_HIT_SHOP_CLOSE,
                    P3R_NAVY_MID, P3R_DIM, P3R_CYAN,
                    "关闭", P3R_WHITE, 0);
    draw_px_text(c, "1草莓=普通 2=稀有 4=史诗 8=传说", 56, 594, 1, 0, 0, P3R_ICE, 0u);
}

static void draw_ready(Canvas *c)
{
    char buf[64];
    float t_top   = ease_out_expo(anim_prog(game.state_timer, 0.00f, 0.38f));
    float t_bot   = ease_out_cubic(anim_prog(game.state_timer, 0.06f, 0.36f));
    float t_title = ease_out_back(anim_prog(game.state_timer, 0.06f, 0.44f));
    float t_sub   = ease_out_back(anim_prog(game.state_timer, 0.14f, 0.44f));
    float t_info  = ease_out_back(anim_prog(game.state_timer, 0.16f, 0.38f));
    float t_btn1  = ease_out_back(anim_prog(game.state_timer, 0.22f, 0.38f));
    float t_btn2  = ease_out_back(anim_prog(game.state_timer, 0.30f, 0.38f));
    int top_y = (int)((1.0f - t_top) * -210.0f);
    int bot_y = (int)((1.0f - t_bot) * 280.0f);
    int bob   = (int)(3.0f * (float)sin((double)(game.time * 2.6f)));
    int unlocked_skins = 0, unlocked_achs = 0, i;

    for (i = 0; i < SKIN_COUNT; i++) if (game_skin_unlocked(i)) unlocked_skins++;
    for (i = 0; i < ACH_COUNT; i++)  if (game_ach_unlocked(i))  unlocked_achs++;

    /* 中景旋转暗影时钟光环（环绕待机奶龙） */
    draw_p3r_clock_watermark(c, BIRD_X, (int)game.bird.y, 76, game.time * 0.45f, RGBA(0, 229, 255, 68));

    /* 1. 顶部 P3R 对角斜切深海蓝 + 钴蓝光带 */
    px_diag_band(c, top_y, 218 + top_y, top_y, 168 + top_y, RGBA(6, 19, 53, 228));
    px_diag_band(c, 188 + top_y, 218 + top_y, 138 + top_y, 168 + top_y, RGBA(16, 80, 255, 204));
    px_diag_band(c, 216 + top_y, 220 + top_y, 166 + top_y, 170 + top_y, P3R_CYAN);

    draw_px_bubbles(c, 6);

    /* 右上角满月与 BEST 纪录 */
    draw_px_moon(c, WIN_W - 34, 28 + top_y / 2, 16, 3);
    snprintf(buf, sizeof(buf), "BEST %d", game.best);
    draw_5x7_italic(c, buf, WIN_W - 64 - width5x7(buf, 2), 18 + top_y / 2, 2, P3R_YELLOW, P3R_SHADOW);

    /* 主页右上角：草莓图标 + 计数（图标在左，数字右对齐到屏幕边缘） */
    {
        const Sprite *sp = asset(ASSET_STRAWBERRY);
        snprintf(buf, sizeof(buf), "x%d", game.strawberries);
        if (sp != NULL && sp->w > 0 && sp->h > 0)
            canvas_draw_sprite_scaled(c, sp, WIN_W - 108, 48 + top_y / 2, 28, 28);
        else
            canvas_fill_rect(c, WIN_W - 108, 48 + top_y / 2, 28, 28, 0xFFDE2A2Au);
        draw_5x7_italic(c, buf, WIN_W - 16 - width5x7(buf, 2), 56 + top_y / 2, 2, P3R_WHITE, P3R_SHADOW);
    }

    /* 左上角紧凑版本/更新入口（有新版本时金红高亮提示） */
    {
        int has_new = (game.update_status == UPD_AVAILABLE);
        int hov_u   = (game.hover_ui_btn == UI_HIT_UPDATE);
        uint32_t uc = has_new ? P3R_CRIMSON : (hov_u ? P3R_COBALT : P3R_NAVY_MID);
        uint32_t ub = has_new ? P3R_YELLOW : P3R_CYAN;
        px_skew_rect(c, 12, 12 + top_y / 2, 132, 28, 8, uc);
        px_skew_border(c, 12, 12 + top_y / 2, 132, 28, 8, 2, ub);
        if (has_new)
            snprintf(buf, sizeof(buf), "更新 v%s", game.update_ver);
        else
            snprintf(buf, sizeof(buf), "v%s 更新", APP_VERSION_STR);
        draw_px_text_center(c, buf, 16, 128, 18 + top_y / 2, 1, 1, 0,
                            has_new ? P3R_YELLOW : P3R_ICE, 0u);
    }

    /* P3R 双色像素斜体主标题（双向飞入 + 残影收束） */
    {
        int x1 = 30 + (int)((1.0f - t_title) * -260.0f);
        int x2 = 68 + (int)((1.0f - t_sub) * 280.0f);
        if (t_title < 0.96f)
            draw_5x7_italic(c, "FLAPPY", x1 - 14, 48 + bob, 8, RGBA(0, 229, 255, 110), 0u);
        draw_5x7_italic(c, "FLAPPY", x1, 48 + bob, 8, P3R_WHITE, P3R_COBALT);
        if (t_sub < 0.96f)
            draw_5x7_italic(c, "RELOAD", x2 + 14, 112 + bob, 7, RGBA(255, 232, 36, 110), 0u);
        draw_5x7_italic(c, "RELOAD", x2, 112 + bob, 7, P3R_CYAN, P3R_NAVY);
    }

    /* 2. 底部对角斜切菜单区（已移除换皮肤蓝色按钮与底部左侧切换皮肤） */
    px_diag_band(c, 434 + bot_y, WIN_H + bot_y, 390 + bot_y, WIN_H + bot_y, RGBA(6, 19, 53, 232));
    px_diag_band(c, 432 + bot_y, 436 + bot_y, 388 + bot_y, 392 + bot_y, P3R_CYAN);

    /* 当前出战奶龙信息卡（纯展示，简洁清爽） */
    {
        int ix = 26 + (int)((1.0f - t_info) * 280.0f);
        px_skew_rect(c, ix - 4, 450, WIN_W - 64, 38, 14, P3R_CYAN);
        px_skew_rect(c, ix, 446, WIN_W - 64, 38, 14, P3R_WHITE);
        px_skew_rect(c, ix, 446, 12, 38, 14, P3R_YELLOW);
        draw_px_text(c, rogue_skin_passive_title(game.skin), ix + 24, 457, 1, 1, 1, P3R_NAVY, 0u);

        px_skew_rect(c, ix + 14, 490, WIN_W - 76, 30, 12, RGBA(16, 80, 255, 222));
        draw_px_text(c, rogue_skin_passive_desc(game.skin), ix + 30, 497, 1, 0, 0, P3R_WHITE, P3R_SHADOW);
    }

    /* 按钮 1：开始游戏（必须点此按钮才能开局！） */
    {
        int bx = 34 + (int)((1.0f - t_btn1) * 320.0f);
        int pulse = (int)(3.0f * (float)sin((double)(game.time * 5.2f)));
        draw_p3r_button(c, bx, 536, 404, 58, 16, UI_HIT_START,
                        P3R_NAVY_MID, P3R_CYAN, P3R_YELLOW,
                        "开始游戏", P3R_YELLOW, 0);
        draw_5x7_italic(c, ">>", bx + 28 + pulse, 558, 2, P3R_CYAN, 0u);
        draw_p3r_shimmer(c, bx, 536, 404, 58, 16, 0.85f, RGBA(255, 255, 255, 68));
    }

    /* 按钮 2：四标签奶龙图鉴（角色 / 怪物 / 道具 / 成就） */
    {
        int bx = 44 + (int)((1.0f - t_btn2) * 320.0f);
        snprintf(buf, sizeof(buf), "奶龙图鉴  ·  %d/6  ·  成就 %d/%d",
                 unlocked_skins, unlocked_achs, ACH_COUNT);
        draw_p3r_button(c, bx, 608, 384, 48, 14, UI_HIT_ROSTER,
                        P3R_NAVY, P3R_COBALT, P3R_CYAN,
                        buf, P3R_WHITE, 0);
    }

    /* v1.3.6 按钮 3：草莓商店（C 键也可打开；数量见右上角草莓图标） */
    {
        int bx = 44 + (int)((1.0f - t_btn2) * 320.0f);
        draw_p3r_button(c, bx, 664, 392, 40, 12, UI_HIT_SHOP,
                        P3R_NAVY, P3R_CRIMSON, P3R_CYAN,
                        "草莓商店", P3R_WHITE, 0);
    }

    /* 开局询问：是否花草莓选一个开局天赋 */
    if (game.show_start_ask) {
        canvas_fill_rect(c, 0, 0, WIN_W, WIN_H, RGBA(3, 10, 30, 200));
        px_skew_rect(c, 40, 276, 400, 196, 14, P3R_SHADOW);
        px_skew_rect(c, 46, 270, 400, 196, 14, P3R_NAVY);
        px_skew_border(c, 46, 270, 400, 196, 14, 4, P3R_CYAN);
        draw_px_text(c, "开局前 · 草莓天赋", 70, 292, 1, 1, 1, P3R_YELLOW, 0u);
        snprintf(buf, sizeof(buf), "拥有草莓 %d 颗，要花草莓选一个开局天赋吗？", game.strawberries);
        draw_px_text(c, buf, 70, 330, 1, 0, 0, P3R_WHITE, 0u);
        draw_px_text(c, "每局最多带一个（1/2/4/8 颗）", 70, 358, 1, 0, 0, P3R_ICE, 0u);
        draw_p3r_button(c, 56, 396, 180, 52, 12, UI_HIT_ASK_SHOP,
                        P3R_NAVY_MID, P3R_CRIMSON, P3R_YELLOW,
                        "花草莓选天赋", P3R_YELLOW, 0);
        draw_p3r_button(c, 244, 396, 180, 52, 12, UI_HIT_ASK_START,
                        P3R_NAVY_MID, P3R_CYAN, P3R_YELLOW,
                        "直接开始", P3R_WHITE, 0);
    }

    /* 首次点击开始游戏：弹出操作说明提示框 */
    if (game.show_tutorial) {
        float e = ease_out_back(game.tutorial_anim);
        int dy = (int)((1.0f - e) * 140.0f);
        canvas_fill_rect(c, 0, 0, WIN_W, WIN_H, RGBA(3, 10, 30, 200));

        px_skew_rect(c, 24, 158 + dy, WIN_W - 56, 472, 14, P3R_SHADOW);
        px_skew_rect(c, 30, 152 + dy, WIN_W - 56, 472, 14, P3R_NAVY);
        px_skew_border(c, 30, 152 + dy, WIN_W - 56, 472, 14, 4, P3R_CYAN);

        px_skew_rect(c, 22, 166 + dy, 320, 42, 12, P3R_WHITE);
        px_skew_rect(c, 22, 166 + dy, 12, 42, 12, P3R_YELLOW);
        draw_px_text(c, "操作说明 · 首次指南", 48, 179 + dy, 1, 1, 1, P3R_NAVY, 0u);

        /* 3 条图文操作说明卡片 */
        px_skew_rect(c, 48, 228 + dy, WIN_W - 104, 68, 10, P3R_NAVY_MID);
        px_skew_rect(c, 48, 228 + dy, 8, 68, 10, P3R_CYAN);
        draw_px_text(c, "【飞行控制】", 68, 238 + dy, 1, 1, 0, P3R_YELLOW, 0u);
        draw_px_text(c, "单指点击屏幕 / 空格键 扇翅上升", 68, 264 + dy, 1, 0, 0, P3R_WHITE, 0u);

        px_skew_rect(c, 48, 308 + dy, WIN_W - 104, 68, 10, P3R_NAVY_MID);
        px_skew_rect(c, 48, 308 + dy, 8, 68, 10, P3R_CRIMSON);
        draw_px_text(c, "【奶龙技能】", 68, 318 + dy, 1, 1, 0, P3R_CYAN, 0u);
        draw_px_text(c, "双指同时轻触屏幕 / X键 释放技能", 68, 344 + dy, 1, 0, 0, P3R_WHITE, 0u);

        px_skew_rect(c, 48, 388 + dy, WIN_W - 104, 68, 10, P3R_NAVY_MID);
        px_skew_rect(c, 48, 388 + dy, 8, 68, 10, P3R_YELLOW);
        draw_px_text(c, "【特色攻击与道具】", 68, 398 + dy, 1, 1, 0, P3R_MINT, 0u);
        draw_px_text(c, "蓝龙长按蓄力、绿龙下坠撞杀、紫晶穿墙", 68, 424 + dy, 1, 0, 0, P3R_WHITE, 0u);

        /* v1.3.6 第 4 张卡片：草莓规则 */
        px_skew_rect(c, 48, 468 + dy, WIN_W - 104, 68, 10, P3R_NAVY_MID);
        px_skew_rect(c, 48, 468 + dy, 8, 68, 10, P3R_CRIMSON);
        draw_px_text(c, "【草莓】", 68, 478 + dy, 1, 1, 0, 0xFFFF5F42u, 0u);
        draw_px_text(c, "红草莓：吃后保持 2 秒无伤收集", 68, 504 + dy, 1, 0, 0, P3R_WHITE, 0u);
        draw_px_text(c, "金草莓：整关无伤 +5，掉盾也算受伤", 68, 524 + dy, 1, 0, 0, P3R_WHITE, 0u);

        draw_p3r_button(c, 74, 548 + dy, 326, 52, 12, UI_HIT_TUTORIAL_OK,
                        P3R_COBALT, P3R_YELLOW, P3R_YELLOW,
                        "我知道了 · 出发", P3R_YELLOW, 0);
    }

    /* Gitee 在线更新弹窗 */
    if (game.show_update_modal) {
        float e = ease_out_back(game.update_modal_anim);
        int dy = (int)((1.0f - e) * 140.0f);
        const char *st_text = "点击检查 Gitee 最新版本";
        const char *go_label = "检查更新";

        canvas_fill_rect(c, 0, 0, WIN_W, WIN_H, RGBA(3, 10, 30, 200));
        px_skew_rect(c, 24, 186 + dy, WIN_W - 56, 338, 14, P3R_SHADOW);
        px_skew_rect(c, 30, 180 + dy, WIN_W - 56, 338, 14, P3R_NAVY);
        px_skew_border(c, 30, 180 + dy, WIN_W - 56, 338, 14, 4, P3R_CYAN);

        px_skew_rect(c, 22, 194 + dy, 300, 40, 12, P3R_WHITE);
        px_skew_rect(c, 22, 194 + dy, 12, 40, 12, P3R_CYAN);
        draw_px_text(c, "游戏更新 · GITEE", 48, 206 + dy, 1, 1, 1, P3R_NAVY, 0u);

        snprintf(buf, sizeof(buf), "当前版本：v%s", APP_VERSION_STR);
        draw_px_text(c, buf, 56, 256 + dy, 1, 1, 0, P3R_ICE, 0u);

        if (game.update_status == UPD_CHECKING) {
            st_text = "正在连接 Gitee 检查更新...";
            go_label = "检查中";
        } else if (game.update_status == UPD_UP_TO_DATE) {
            st_text = "当前已是最新版本！";
            go_label = "重新检查";
        } else if (game.update_status == UPD_AVAILABLE) {
            snprintf(buf, sizeof(buf), "发现新版本：v%s", game.update_ver);
            st_text = buf;
            go_label = "立即更新";
        } else if (game.update_status == UPD_DOWNLOADING) {
            snprintf(buf, sizeof(buf), "正在下载更新... %d%%", game.update_progress);
            st_text = buf;
            go_label = "下载中";
        } else if (game.update_status == UPD_READY) {
            st_text = "下载完成，正在拉起安装...";
            go_label = "安装中";
        } else if (game.update_status == UPD_ERROR) {
            /* 优先显示链路给出的具体原因，没有原因时再退回通用文案 */
            st_text = (game.update_log[0] != '\0') ? game.update_log : "连接失败，请再试一次";
            go_label = "重试检查";
        }

        draw_px_text(c, st_text, 56, 290 + dy, 1, 1, 0,
                     (game.update_status == UPD_AVAILABLE) ? P3R_YELLOW : P3R_CYAN, 0u);

        if (game.update_log[0] != '\0' && game.update_status != UPD_ERROR) {
            px_skew_rect(c, 52, 326 + dy, WIN_W - 112, 66, 8, P3R_NAVY_MID);
            draw_px_text(c, game.update_log, 66, 344 + dy, 1, 0, 0, P3R_WHITE, 0u);
        }

        if (game.update_status == UPD_DOWNLOADING) {
            int pw = WIN_W - 124;
            int pf = pw * game.update_progress / 100;
            if (pf < 0) pf = 0;
            if (pf > pw) pf = pw;
            px_skew_rect(c, 58, 412 + dy, pw, 16, 6, 0xFF183068u);
            if (pf > 0) px_skew_rect(c, 58, 412 + dy, pf, 16, 6, P3R_MINT);
        }

        draw_p3r_button(c, 58, 456 + dy, 168, 46, 10, UI_HIT_UPDATE_GO,
                        (game.update_status == UPD_AVAILABLE) ? P3R_COBALT : P3R_NAVY_MID,
                        (game.update_status == UPD_AVAILABLE) ? P3R_YELLOW : P3R_CYAN,
                        P3R_YELLOW, go_label, P3R_YELLOW, 0);
        draw_p3r_button(c, 246, 456 + dy, 168, 46, 10, UI_HIT_UPDATE_CLOSE,
                        P3R_NAVY_MID, P3R_DIM, P3R_CYAN,
                        "关闭", P3R_WHITE, 0);
    }

    /* v1.3.6 草莓商店面板（画在更新弹窗之上） */
    if (game.show_shop)
        draw_shop_overlay(c);
}

/* ---------------- P3R 获得奖励前置演出动画（防误触过场） ---------------- */

static void draw_reward_intro(Canvas *c)
{
    char buf[64];
    float p = (game.reward_intro_dur > 0.01f)
              ? clamp01(game.reward_intro_timer / game.reward_intro_dur)
              : 1.0f;
    int is_boss_card = (game.reward_next_state == STATE_LEVELUP && game.reward_is_boss_card);
    int is_relic     = (game.reward_next_state == STATE_RELIC);
    uint32_t main_col = is_relic ? P3R_YELLOW : (is_boss_card ? P3R_CRIMSON : P3R_CYAN);
    uint32_t sub_col  = is_boss_card ? P3R_YELLOW : P3R_WHITE;

    /* 1. 逐渐铺开深海暗影遮罩 */
    {
        int alpha = (int)(ease_out_cubic(clamp01(p * 3.2f)) * 185.0f);
        canvas_fill_rect(c, 0, 0, WIN_W, WIN_H, RGBA(4, 14, 42, alpha));
    }

    /* 2. 上下对角快门合拢 */
    {
        float sh = ease_out_expo(clamp01(p * 3.8f));
        int h = (int)(sh * 92.0f);
        px_diag_band(c, 0, h, 0, h - 24, RGBA(6, 19, 53, 236));
        px_diag_band(c, WIN_H - h + 24, WIN_H, WIN_H - h, WIN_H, RGBA(6, 19, 53, 236));
    }

    /* 3. 中心旋转时钟环 + 3 张展开的塔罗/符卡虚影 */
    {
        float fan = ease_out_back(anim_prog(p, 0.14f, 0.42f));
        float fade_out = 1.0f - ease_out_cubic(anim_prog(p, 0.80f, 0.20f));
        int cy = WIN_H / 2;
        int r  = (int)(110.0f * fan);
        int i;

        if (r > 18)
            draw_p3r_clock_watermark(c, WIN_W / 2, cy, r, p * 4.2f,
                                     is_boss_card ? RGBA(255, 232, 36, 145) : RGBA(0, 229, 255, 145));

        for (i = -1; i <= 1; i++) {
            int cx = WIN_W / 2 + (int)((float)i * 92.0f * fan) - 34;
            int card_y = cy - 92 + (i == 0 ? -14 : 8) + (int)((1.0f - fade_out) * -90.0f);
            px_skew_rect(c, cx - 4, card_y + 4, 68, 96, 10, P3R_SHADOW);
            px_skew_rect(c, cx, card_y, 68, 96, 10, P3R_NAVY_MID);
            px_skew_border(c, cx, card_y, 68, 96, 10, 2, main_col);
            px_line(c, cx + 12, card_y + 16, cx + 56, card_y + 80, 2, RGBA(255, 255, 255, 90));
            px_line(c, cx + 56, card_y + 16, cx + 12, card_y + 80, 2, RGBA(255, 255, 255, 90));
        }
    }

    /* 4. 标志性 P3R 中央大斜切获得奖励宣言带 */
    {
        float in_e  = ease_out_back(anim_prog(p, 0.10f, 0.34f));
        float out_e = ease_out_cubic(anim_prog(p, 0.80f, 0.20f));
        int bx = (int)((1.0f - in_e) * -520.0f + out_e * 540.0f);
        int by = WIN_H / 2 - 44;

        px_skew_rect(c, -20 + bx, by - 8, WIN_W + 40, 102, 18, RGBA(6, 19, 53, 244));
        px_skew_rect(c, -20 + bx, by - 12, WIN_W + 40, 6, 18, main_col);
        px_skew_rect(c, -20 + bx, by + 94, WIN_W + 40, 6, 18, P3R_WHITE);

        /* 疾驰速度线（避开中央大字区域） */
        canvas_fill_rect(c, snap2(((int)(p * 900.0f) % (WIN_W + 160)) - 140), by + 1, 120, 3, main_col);
        canvas_fill_rect(c, snap2(WIN_W - ((int)(p * 1100.0f) % (WIN_W + 160))), by + 84, 96, 3, sub_col);

        if (is_relic) {
            draw_5x7_italic(c, "ARCANA", (WIN_W - width5x7("ARCANA", 5)) / 2 + bx, by + 10, 5, P3R_YELLOW, P3R_SHADOW);
            draw_px_text_center(c, "击败Boss奖励 · 觉醒遗物", 20 + bx, WIN_W - 40, by + 62, 1, 1, 1, P3R_WHITE, P3R_SHADOW);
        } else if (is_boss_card) {
            draw_5x7_italic(c, "BOSS CLEAR", (WIN_W - width5x7("BOSS CLEAR", 4)) / 2 + bx, by + 14, 4, P3R_YELLOW, P3R_CRIMSON);
            draw_px_text_center(c, "获得传说与超武专属掉落", 20 + bx, WIN_W - 40, by + 62, 1, 1, 1, P3R_CYAN, P3R_SHADOW);
        } else {
            snprintf(buf, sizeof(buf), "LEVEL %d", game.level);
            draw_5x7_italic(c, buf, (WIN_W - width5x7(buf, 5)) / 2 + bx, by + 10, 5, P3R_WHITE, P3R_COBALT);
            draw_px_text_center(c, "获得升级奖励 · 准备选卡", 20 + bx, WIN_W - 40, by + 62, 1, 1, 1, P3R_YELLOW, P3R_SHADOW);
        }
    }
}

/* ---------------- 卡片布局与点击命中 ---------------- */

static void choice_card_rect(int idx, int *rx, int *ry, int *rw, int *rh)
{
    int count = game.choice_count;
    int top, gap, h, stagger;
    if (game.state == STATE_RELIC) {
        top = 186; h = 152; gap = 28;
        stagger = idx * 8;
    } else if (count >= 4) {
        top = 112; h = 112; gap = 14;
        stagger = (idx % 2) * 8;
    } else {
        top = 128; h = 134; gap = 20;
        stagger = idx * 6;
    }
    *rx = snap2(24 + stagger);
    *rw = snap2(WIN_W - 68);
    *rh = snap2(h);
    *ry = snap2(top + idx * (h + gap));
}

int render_choice_hit_test(int canvas_x, int canvas_y)
{
    int i, rx, ry, rw, rh;
    if (game.state != STATE_LEVELUP && game.state != STATE_RELIC)
        return UI_HIT_NONE;
    if (canvas_x < 0 || canvas_x >= WIN_W || canvas_y < 0 || canvas_y >= WIN_H)
        return UI_HIT_NONE;

    for (i = 0; i < game.choice_count; i++) {
        choice_card_rect(i, &rx, &ry, &rw, &rh);
        if (canvas_x >= rx && canvas_x <= rx + rw + 16 &&
            canvas_y >= ry && canvas_y <= ry + rh)
            return i;
    }
    if (game.state == STATE_LEVELUP) {
        if (canvas_x >= 28 && canvas_x <= 228 && canvas_y >= 626 && canvas_y <= 670)
            return UI_HIT_REROLL;
        if (canvas_x >= 248 && canvas_x <= 448 && canvas_y >= 626 && canvas_y <= 670)
            return UI_HIT_SKIP;
    }
    return UI_HIT_NONE;
}

/* ---------------- P3R 动效 SHUFFLE / BOSS 传说选卡界面 ---------------- */

static void draw_levelup_overlay(Canvas *c)
{
    char buf[64];
    int i;
    int is_boss = game.reward_is_boss_card;
    int is_mini = game.reward_is_mini_card;
    float t_hdr = ease_out_back(anim_prog(game.state_timer, 0.00f, 0.30f));
    float t_bot = ease_out_back(anim_prog(game.state_timer, 0.22f, 0.30f));
    int hx = (int)((1.0f - t_hdr) * -320.0f);
    int by_off = (int)((1.0f - t_bot) * 110.0f);

    draw_p3r_px_backdrop(c, is_boss);
    draw_p3r_clock_watermark(c, WIN_W - 54, 108, 72, game.time * 0.4f,
                             is_boss ? RGBA(255, 232, 36, 48) : RGBA(0, 229, 255, 42));

    /* 顶部双色斜切标题带 */
    px_skew_rect(c, -16 + hx, 36, 316, 46, 16, is_boss ? P3R_YELLOW : P3R_WHITE);
    px_skew_rect(c, 298 - hx, 42, 198, 38, 14, is_boss ? P3R_CRIMSON : P3R_COBALT);
    canvas_fill_rect(c, 0, 82, WIN_W, 2, is_boss ? P3R_YELLOW : P3R_CYAN);

    if (is_boss) {
        draw_5x7_italic(c, "BOSS DROP", 18 + hx, 48, 4, P3R_NAVY, P3R_WHITE);
        draw_px_text(c, "首领掉落", 342 - hx, 52, 1, 1, 1, P3R_YELLOW, P3R_SHADOW);
    } else if (is_mini) {
        draw_5x7_italic(c, "MID DROP", 18 + hx, 48, 4, P3R_NAVY, P3R_WHITE);
        draw_px_text(c, "小首领掉落", 326 - hx, 52, 1, 1, 1, P3R_CYAN, P3R_SHADOW);
    } else {
        draw_5x7_italic(c, "SHUFFLE", 24 + hx, 48, 4, P3R_NAVY, P3R_CYAN);
        snprintf(buf, sizeof(buf), "LV.%d", game.level);
        draw_5x7_italic(c, buf, 342 - hx, 52, 3, P3R_YELLOW, P3R_SHADOW);
    }

    for (i = 0; i < game.choice_count; i++) {
        const CardDef *cd = rogue_card_def(game.choices[i]);
        int rx, ry, rw, rh;
        int cur_lv  = game.build.card_lv[cd->id];
        int hovered = (game.hover_choice == i);
        float h_anim = game.card_hover_anim[i];
        float c_in   = ease_out_back(anim_prog(game.state_timer, 0.05f + 0.07f * (float)i, 0.34f));
        int skew     = 16;
        int icon_w   = 82;
        int icon_sz  = 48;
        uint32_t rarity_col = rogue_rarity_color(cd->rarity);
        uint32_t panel_col  = rarity_panel_tint(cd->rarity);

        choice_card_rect(i, &rx, &ry, &rw, &rh);
        icon_sz = (rh >= 120) ? 52 : 44;
        rx += (int)((1.0f - c_in) * 420.0f) + (int)(h_anim * 12.0f);

        /* 进场拖尾残影 */
        if (c_in < 0.96f)
            px_skew_rect(c, rx + 26, ry, rw, rh, skew, RGBA(0, 229, 255, 72));

        /* 像素斜切阴影 */
        px_skew_rect(c, rx - 8, ry + 6, rw, rh, skew,
                     (hovered || h_anim > 0.3f) ? rarity_col : P3R_SHADOW);
        /* 卡片主体底板 */
        px_skew_rect(c, rx, ry, rw, rh, skew,
                     hovered ? P3R_WHITE : P3R_NAVY);
        /* 左侧宽图标展示斜切区（按参考图风格：淡品质亮底 + 像素图标） */
        px_skew_rect(c, rx, ry, icon_w, rh, skew, panel_col);
        /* 图标区与文字区之间的斜切高光分割线 */
        px_skew_rect(c, rx + icon_w, ry, 2, rh, skew, hovered ? P3R_COBALT : P3R_WHITE);
        /* 锐利外边框 */
        px_skew_border(c, rx, ry, rw, rh, skew, hovered ? 4 : 2,
                       hovered ? P3R_YELLOW : rarity_col);

        /* 稀有以上卡自带微妙斜切流光 */
        if (cd->rarity >= RARITY_EPIC || hovered)
            draw_p3r_shimmer(c, rx, ry, rw, rh, skew, hovered ? 1.7f : 0.9f, RGBA(255, 255, 255, 52));

        /* 居中绘制该技能/道具的专属 16-bit 像素图标！ */
        draw_icon_at(c, cd->id, rx + icon_w / 2 + skew / 2, ry + rh / 2, icon_sz);

        /* 品质+流派短标（顺应 16px 斜切左边缘留出舒适呼吸间距） */
        snprintf(buf, sizeof(buf), "%s · %s",
                 rogue_rarity_name(cd->rarity), rogue_tag_name(cd->tag));
        draw_px_text(c, buf, rx + icon_w + 26, ry + 14, 1, 1, 0,
                     hovered ? P3R_COBALT : rarity_col, 0u);

        snprintf(buf, sizeof(buf), "LV%d", cur_lv + 1);
        draw_5x7_italic(c, buf, rx + rw - 52, ry + 16, 2,
                        hovered ? P3R_CRIMSON : P3R_YELLOW, 0u);

        /* 加粗斜体中文卡名 */
        draw_px_text(c, cd->name, rx + icon_w + 22, ry + 40, 1, 1, 1,
                     hovered ? P3R_NAVY : P3R_WHITE, hovered ? 0u : P3R_SHADOW);
        /* 青色横隔线 */
        canvas_fill_rect(c, rx + icon_w + 20, ry + 64, rw - icon_w - 38, 2,
                         hovered ? P3R_COBALT : P3R_CYAN);

        /* 清晰像素中文说明 */
        draw_px_text(c, cd->desc, rx + icon_w + 16, ry + 78, 1, 0, 0,
                     hovered ? P3R_NAVY_MID : P3R_ICE, 0u);
        if (hovered)
            vfx_draw_card_sparkle(c, rx, ry, rw, rh, skew);
    }

    /* 底部双斜切按键（按参考图风格：破框大号 R / 0 斜体徽标 + 居中文字） */
    {
        int can_reroll = (!game.build.no_reroll && game.rerolls > 0);
        uint32_t rc = can_reroll ? P3R_CYAN : 0xFF445880u;
        int hov_r = (game.hover_ui_btn == UI_HIT_REROLL && can_reroll);
        int hov_s = (game.hover_ui_btn == UI_HIT_SKIP);

        px_skew_rect(c, 32, 626 + by_off, 192, 44, 12, hov_r ? P3R_WHITE : P3R_NAVY);
        px_skew_border(c, 32, 626 + by_off, 192, 44, 12, hov_r ? 4 : 2, hov_r ? P3R_YELLOW : rc);
        /* 破框大号斜体 R */
        draw_5x7_italic(c, "R", 34, 616 + by_off, 4, rc, P3R_NAVY);
        snprintf(buf, sizeof(buf), "重抽 %d", game.rerolls);
        draw_px_text_center(c, buf, 72, 146, 640 + by_off, 1, 1, 0,
                            hov_r ? P3R_NAVY : (can_reroll ? P3R_WHITE : 0xFF788CB0u), 0u);

        px_skew_rect(c, 252, 626 + by_off, 192, 44, 12, hov_s ? P3R_WHITE : P3R_NAVY);
        px_skew_border(c, 252, 626 + by_off, 192, 44, 12, hov_s ? 4 : 2, hov_s ? P3R_CYAN : P3R_YELLOW);
        /* 破框大号斜体 0 */
        draw_5x7_italic(c, "0", 254, 616 + by_off, 4, P3R_YELLOW, P3R_NAVY);
        draw_px_text_center(c, "跳过", 292, 146, 640 + by_off, 1, 1, 0,
                            hov_s ? P3R_NAVY : P3R_YELLOW, 0u);
    }
}

/* ---------------- P3R 动效 ARCANA Boss 遗物二选一 ---------------- */

static void draw_relic_overlay(Canvas *c)
{
    int i;
    float t_hdr = ease_out_back(anim_prog(game.state_timer, 0.00f, 0.30f));
    int hx = (int)((1.0f - t_hdr) * -320.0f);

    draw_p3r_px_backdrop(c, 1);
    draw_p3r_clock_watermark(c, WIN_W - 48, 62, 62, -game.time * 0.5f, RGBA(255, 232, 36, 75));
    draw_px_moon(c, WIN_W - 44, 58, 22, 3);

    px_skew_rect(c, -16 + hx, 42, 336, 48, 16, P3R_YELLOW);
    canvas_fill_rect(c, 0, 90, WIN_W, 2, P3R_WHITE);
    draw_5x7_italic(c, "ARCANA", 24 + hx, 54, 4, P3R_NAVY, P3R_WHITE);

    for (i = 0; i < game.choice_count; i++) {
        const RelicDef *rd = rogue_relic_def(game.choices[i]);
        int rx, ry, rw, rh;
        int hovered  = (game.hover_choice == i);
        float h_anim = game.card_hover_anim[i];
        float c_in   = ease_out_back(anim_prog(game.state_timer, 0.06f + 0.09f * (float)i, 0.36f));
        int skew     = 16;

        choice_card_rect(i, &rx, &ry, &rw, &rh);
        rx += (int)((1.0f - c_in) * 440.0f) + (int)(h_anim * 12.0f);

        px_skew_rect(c, rx - 8, ry + 6, rw, rh, skew,
                     (hovered || h_anim > 0.3f) ? P3R_YELLOW : P3R_SHADOW);
        px_skew_rect(c, rx, ry, rw, rh, skew,
                     hovered ? P3R_WHITE : P3R_NAVY);
        px_skew_rect(c, rx, ry, 86, rh, skew, 0xFFFFF2B0u);
        px_skew_rect(c, rx + 86, ry, 2, rh, skew, P3R_YELLOW);
        px_skew_border(c, rx, ry, rw, rh, skew, 4, hovered ? P3R_CYAN : P3R_YELLOW);
        draw_p3r_shimmer(c, rx, ry, rw, rh, skew, 1.1f, RGBA(255, 232, 36, 56));

        /* Boss 遗物像素图标（54..61） */
        draw_icon_at(c, CARD_COUNT + rd->id, rx + 43 + skew / 2, ry + rh / 2, 56);

        draw_px_text(c, rd->name, rx + 104, ry + 22, 1, 1, 1,
                     hovered ? P3R_NAVY : P3R_YELLOW, 0u);
        canvas_fill_rect(c, rx + 102, ry + 48, rw - 122, 2, P3R_YELLOW);
        draw_px_text(c, rd->desc, rx + 100, ry + 60, 1, 0, 0,
                     hovered ? P3R_NAVY_MID : P3R_WHITE, 0u);

        px_skew_rect(c, rx + 96, ry + 102, 140, 26, 8, P3R_CRIMSON);
        draw_px_text(c, rd->tradeoff, rx + 108, ry + 107, 1, 1, 0, P3R_WHITE, 0u);
        if (hovered)
            vfx_draw_card_sparkle(c, rx, ry, rw, rh, skew);
    }
}

/* ---------------- P3R 动效 RESULT 结算界面（严格点按钮） ---------------- */

static void draw_over(Canvas *c)
{
    char buf[64];
    float t_hdr  = ease_out_back(anim_prog(game.state_timer, 0.00f, 0.32f));
    float t_r1   = ease_out_back(anim_prog(game.state_timer, 0.08f, 0.34f));
    float t_r2   = ease_out_back(anim_prog(game.state_timer, 0.16f, 0.34f));
    float t_r3   = ease_out_back(anim_prog(game.state_timer, 0.24f, 0.34f));
    float t_btn1 = ease_out_back(anim_prog(game.state_timer, 0.34f, 0.34f));
    float t_btn2 = ease_out_back(anim_prog(game.state_timer, 0.42f, 0.34f));
    int hx = (int)((1.0f - t_hdr) * -360.0f);

    draw_p3r_px_backdrop(c, 0);
    draw_p3r_clock_watermark(c, WIN_W - 64, 128, 86, game.time * 0.35f, RGBA(0, 229, 255, 42));

    px_skew_rect(c, -16 + hx, 84, 340, 62, 20, P3R_WHITE);
    px_skew_rect(c, 322 - hx, 94, 180, 44, 16, P3R_CRIMSON);
    canvas_fill_rect(c, 0, 146, WIN_W, 4, P3R_CYAN);

    draw_5x7_italic(c, "RESULT", 28 + hx, 96, 6, P3R_NAVY, P3R_CYAN);

    /* 数据带 1：动态滚分 SCORE */
    {
        int x = 32 + (int)((1.0f - t_r1) * -380.0f);
        px_skew_rect(c, x, 204, WIN_W - 76, 54, 14, P3R_NAVY);
        px_skew_rect(c, x, 204, 10, 54, 14, P3R_YELLOW);
        px_skew_border(c, x, 204, WIN_W - 76, 54, 14, 2, P3R_CYAN);
        draw_5x7_italic(c, "SCORE", x + 30, 222, 3, P3R_CYAN, 0u);
        snprintf(buf, sizeof(buf), "%d", (int)(game.score_disp + 0.5f));
        draw_5x7_italic(c, buf, x + WIN_W - 96 - width5x7(buf, 4), 218, 4, P3R_YELLOW, P3R_SHADOW);
    }

    /* 数据带 2：历史最高分 BEST */
    {
        int x = 42 + (int)((1.0f - t_r2) * -380.0f);
        px_skew_rect(c, x, 276, WIN_W - 76, 50, 14, P3R_NAVY);
        px_skew_rect(c, x, 276, 10, 50, 14, P3R_CYAN);
        draw_5x7_italic(c, "BEST", x + 30, 292, 3, P3R_ICE, 0u);
        snprintf(buf, sizeof(buf), "%d", game.best);
        draw_5x7_italic(c, buf, x + WIN_W - 96 - width5x7(buf, 3), 292, 3, P3R_WHITE, P3R_SHADOW);
    }

    /* 数据带 3：STAGE & LV */
    {
        int x = 32 + (int)((1.0f - t_r3) * -380.0f);
        px_skew_rect(c, x, 344, WIN_W - 76, 50, 14, P3R_NAVY);
        px_skew_rect(c, x, 344, 10, 50, 14, P3R_MINT);
        snprintf(buf, sizeof(buf), "STAGE %d   LV.%d", game.stage, game.level);
        draw_5x7_italic(c, buf, x + 30, 360, 3, P3R_MINT, P3R_SHADOW);
    }

    if (game.flash > 0 && game.state_timer > 0.35f) {
        float rec_in = ease_out_back(anim_prog(game.state_timer, 0.35f, 0.28f));
        int ry = 420 + (int)((1.0f - rec_in) * -32.0f);
        px_skew_rect(c, 104, ry, WIN_W - 208, 36, 12,
                     ((game.flash / 10) % 2 == 0) ? P3R_YELLOW : P3R_CYAN);
        draw_5x7_italic(c, "NEW RECORD", (WIN_W - width5x7("NEW RECORD", 2)) / 2,
                        ry + 11, 2, P3R_NAVY, 0u);
    }

    /* 严格按钮 1：再来一局 */
    {
        int bx = 44 + (int)((1.0f - t_btn1) * 360.0f);
        draw_p3r_button(c, bx, 490, 384, 54, 14, UI_HIT_RETRY,
                        P3R_NAVY_MID, P3R_CYAN, P3R_YELLOW,
                        "再来一局", P3R_YELLOW, 0);
    }

    /* 严格按钮 2：返回主菜单 */
    {
        int bx = 56 + (int)((1.0f - t_btn2) * 360.0f);
        draw_p3r_button(c, bx, 560, 360, 48, 14, UI_HIT_TO_MENU,
                        P3R_NAVY, P3R_COBALT, P3R_CYAN,
                        "返回主菜单", P3R_WHITE, 0);
    }
}

/* ---------------- P3R 四标签奶龙图鉴（角色 / 怪物 / 道具 / 成就） ---------------- */

static void draw_drop_orb_preview(Canvas *c, int orb_type, int cx, int cy)
{
    if (orb_type == ORB_XP) {
        canvas_fill_rect(c, cx - 8, cy - 8, 16, 16, P3R_NAVY);
        canvas_fill_rect(c, cx - 4, cy - 12, 8, 24, P3R_CYAN);
        canvas_fill_rect(c, cx - 12, cy - 4, 24, 8, P3R_CYAN);
        canvas_fill_rect(c, cx - 4, cy - 4, 8, 8, P3R_WHITE);
    } else if (orb_type == ORB_HEAL) {
        canvas_fill_rect(c, cx - 12, cy - 12, 24, 24, P3R_CRIMSON);
        canvas_fill_rect(c, cx - 8, cy - 4, 16, 8, P3R_WHITE);
        canvas_fill_rect(c, cx - 4, cy - 8, 8, 16, P3R_WHITE);
    } else if (orb_type == ORB_BOMB) {
        canvas_fill_rect(c, cx - 12, cy - 12, 24, 24, P3R_YELLOW);
        px_ring(c, cx, cy, 14, 2, P3R_WHITE);
        canvas_fill_rect(c, cx - 4, cy - 4, 8, 8, P3R_NAVY);
    } else if (orb_type == ORB_BUFF_FIRE) {
        /* v1.3.6 火力球：10 秒内所有攻击 +30% */
        px_ring(c, cx, cy, 14, 2, 0xFFFF8C1Au);
        canvas_fill_rect(c, cx - 12, cy - 4, 24, 8, 0xFFFF8C1Au);
        canvas_fill_rect(c, cx - 4, cy - 12, 8, 24, 0xFFFF8C1Au);
        canvas_fill_rect(c, cx - 6, cy - 6, 12, 12, P3R_YELLOW);
        canvas_fill_rect(c, cx - 3, cy - 3, 6, 6, P3R_WHITE);
    } else if (orb_type == ORB_BUFF_INVULN) {
        /* v1.3.6 无敌球：5 秒内不掉护盾和血量 */
        px_ring(c, cx, cy, 15, 3, 0xFFFFE9A8u);
        canvas_fill_rect(c, cx - 10, cy - 10, 20, 20, 0xFFFFE9A8u);
        canvas_fill_rect(c, cx - 5, cy - 5, 10, 10, P3R_WHITE);
    } else if (orb_type == ORB_BUFF_HOMING) {
        /* v1.3.6 追踪球：8 秒内所有子弹追踪 */
        px_ring(c, cx, cy, 15, 2, 0xFF37E08Au);
        canvas_fill_rect(c, cx - 14, cy - 3, 28, 6, 0xFF37E08Au);
        canvas_fill_rect(c, cx - 3, cy - 14, 6, 28, 0xFF37E08Au);
        canvas_fill_rect(c, cx - 4, cy - 4, 8, 8, P3R_WHITE);
    } else {
        px_ring(c, cx, cy, 15, 2, 0xFFC06BFFu);
        canvas_fill_rect(c, cx - 12, cy - 4, 24, 8, 0xFFC06BFFu);
        canvas_fill_rect(c, cx - 4, cy - 12, 8, 24, 0xFFC06BFFu);
        canvas_fill_rect(c, cx - 8, cy - 8, 16, 16, P3R_CYAN);
        canvas_fill_rect(c, cx - 4, cy - 4, 8, 8, P3R_WHITE);
    }
}

static void draw_roster(Canvas *c)
{
    static const char *drop_names[7] = {
        "经验糖豆", "甜蜜红心", "符卡核心", "穿墙糖弹",
        "火力球", "无敌球", "追踪球"
    };
    static const char *drop_descs[7] = {
        "击败小怪掉落，吸收积累升级经验值",
        "小怪概率掉落，立即回复 1 点生命值",
        "珍稀掉落道具，立即补充 1 格主动技能",
        "拾取后12秒内所有子弹无视管道穿墙(可叠)",
        "拾取后 10 秒内所有攻击提高 30%",
        "拾取后 5 秒内不掉护盾和血量",
        "拾取后 8 秒内所有子弹自动追踪"
    };
    char buf[64];
    int i, max_p = 0;
    int unlocked_skins = 0, unlocked_achs = 0, seen_mobs = 0;
    float t_hdr = ease_out_back(anim_prog(game.state_timer, 0.00f, 0.28f));
    int hx = (int)((1.0f - t_hdr) * -300.0f);

    for (i = 0; i < SKIN_COUNT; i++)    if (game_skin_unlocked(i)) unlocked_skins++;
    for (i = 0; i < ACH_COUNT; i++)     if (game_ach_unlocked(i))  unlocked_achs++;
    for (i = 0; i < EN_TYPE_COUNT; i++) if ((game.seen_enemies & (1u << (unsigned)i)) != 0u) seen_mobs++;

    draw_p3r_px_backdrop(c, 0);
    draw_p3r_clock_watermark(c, WIN_W - 56, 84, 66, game.time * 0.4f, RGBA(0, 229, 255, 48));

    /* 顶部标题带 */
    px_skew_rect(c, -16 + hx, 20, 316, 48, 16, P3R_WHITE);
    px_skew_rect(c, 298 - hx, 26, 198, 40, 14, P3R_COBALT);
    canvas_fill_rect(c, 0, 68, WIN_W, 2, P3R_CYAN);

    if (game.roster_tab == 0) {
        draw_5x7_italic(c, "NAILONG", 20 + hx, 32, 4, P3R_NAVY, P3R_CYAN);
        snprintf(buf, sizeof(buf), "%d/%d", unlocked_skins, SKIN_COUNT);
        draw_5x7_italic(c, buf, 360 - hx, 36, 3, P3R_YELLOW, P3R_SHADOW);
    } else if (game.roster_tab == 1) {
        draw_5x7_italic(c, "MONSTER", 18 + hx, 32, 4, P3R_NAVY, P3R_CYAN);
        snprintf(buf, sizeof(buf), "%d/%d", seen_mobs, EN_TYPE_COUNT);
        draw_5x7_italic(c, buf, 344 - hx, 36, 3, P3R_YELLOW, P3R_SHADOW);
    } else if (game.roster_tab == 2) {
        draw_5x7_italic(c, "ITEM DEX", 18 + hx, 32, 4, P3R_NAVY, P3R_CYAN);
        snprintf(buf, sizeof(buf), "%d", 4 + RELIC_COUNT + CARD_COUNT);
        draw_5x7_italic(c, buf, 366 - hx, 36, 3, P3R_YELLOW, P3R_SHADOW);
    } else {
        draw_5x7_italic(c, "TROPHY", 24 + hx, 32, 4, P3R_NAVY, P3R_CYAN);
        snprintf(buf, sizeof(buf), "%d/%d", unlocked_achs, ACH_COUNT);
        draw_5x7_italic(c, buf, 344 - hx, 36, 3, P3R_YELLOW, P3R_SHADOW);
    }

    /* 顶部四标签切换栏：角色 / 怪物 / 道具 / 成就 */
    draw_p3r_button(c, 18, 92, 104, 38, 8, UI_HIT_TAB_SKIN,
                    (game.roster_tab == 0) ? P3R_COBALT : P3R_NAVY,
                    (game.roster_tab == 0) ? P3R_YELLOW : P3R_DIM,
                    (game.roster_tab == 0) ? P3R_YELLOW : P3R_CYAN,
                    "角色", (game.roster_tab == 0) ? P3R_YELLOW : P3R_ICE, 0);
    draw_p3r_button(c, 130, 92, 104, 38, 8, UI_HIT_TAB_MOB,
                    (game.roster_tab == 1) ? P3R_COBALT : P3R_NAVY,
                    (game.roster_tab == 1) ? P3R_YELLOW : P3R_DIM,
                    (game.roster_tab == 1) ? P3R_YELLOW : P3R_CYAN,
                    "怪物", (game.roster_tab == 1) ? P3R_YELLOW : P3R_ICE, 0);
    draw_p3r_button(c, 242, 92, 104, 38, 8, UI_HIT_TAB_ITEM,
                    (game.roster_tab == 2) ? P3R_COBALT : P3R_NAVY,
                    (game.roster_tab == 2) ? P3R_YELLOW : P3R_DIM,
                    (game.roster_tab == 2) ? P3R_YELLOW : P3R_CYAN,
                    "道具", (game.roster_tab == 2) ? P3R_YELLOW : P3R_ICE, 0);
    draw_p3r_button(c, 354, 92, 104, 38, 8, UI_HIT_TAB_ACH,
                    (game.roster_tab == 3) ? P3R_COBALT : P3R_NAVY,
                    (game.roster_tab == 3) ? P3R_YELLOW : P3R_DIM,
                    (game.roster_tab == 3) ? P3R_YELLOW : P3R_CYAN,
                    "成就", (game.roster_tab == 3) ? P3R_YELLOW : P3R_ICE, 0);

    if (game.roster_tab == 0) {
        /* Tab 0：2x3 六色奶龙角色网格（显示攻击方式与专属主动技） */
        for (i = 0; i < SKIN_COUNT; i++) {
            int rx, ry, rw, rh;
            int unlocked = game_skin_unlocked(i);
            int equipped = (game.skin == i);
            int hovered  = (game.hover_ui_btn == UI_HIT_SKIN_BASE + i);
            float ci = ease_out_back(anim_prog(game.roster_tab_anim, 0.05f * (float)i, 0.55f));
            const Sprite *sp = asset(ASSET_BIRD0 + i);
            uint32_t border_c = equipped ? P3R_YELLOW : (unlocked ? P3R_CYAN : P3R_DIM);
            uint32_t fill_c   = equipped ? P3R_NAVY_MID : (unlocked ? P3R_NAVY : 0xFF040D22u);

            skin_card_rect(i, &rx, &ry, &rw, &rh);
            ry += (int)((1.0f - ci) * 60.0f);

            px_skew_rect(c, rx - 4, ry + 4, rw, rh, 10, equipped ? P3R_YELLOW : P3R_SHADOW);
            px_skew_rect(c, rx, ry, rw, rh, 10, hovered && unlocked ? 0xFF143482u : fill_c);
            px_skew_border(c, rx, ry, rw, rh, 10, (equipped || hovered) ? 4 : 2, border_c);

            if (sp != NULL) {
                canvas_draw_sprite_rot_tint(c, sp, (float)(rx + 44), (float)(ry + 50),
                                            equipped ? (0.08f * (float)sin((double)(game.time * 5.0f))) : 0.0f,
                                            1.02f, 0,
                                            unlocked ? 0xFFFFFFu : 0x081638u,
                                            unlocked ? 0 : 82);
            }
            if (!unlocked) {
                draw_px_lock(c, rx + 44, ry + 52, P3R_YELLOW);
            }

            if (equipped) {
                px_skew_rect(c, rx + 104, ry + 10, 84, 22, 6, P3R_YELLOW);
                draw_px_text_center(c, "使用中", rx + 104, 84, ry + 13, 1, 1, 0, P3R_NAVY, 0u);
                draw_p3r_shimmer(c, rx, ry, rw, rh, 10, 0.9f, RGBA(255, 232, 36, 56));
            } else if (unlocked) {
                px_skew_rect(c, rx + 104, ry + 10, 84, 22, 6, P3R_COBALT);
                draw_px_text_center(c, "点击切换", rx + 104, 84, ry + 13, 1, 0, 0, P3R_WHITE, 0u);
            } else {
                px_skew_rect(c, rx + 104, ry + 10, 84, 22, 6, P3R_DIM);
                draw_px_text_center(c, "未解锁", rx + 104, 84, ry + 13, 1, 0, 0, P3R_ICE, 0u);
            }

            draw_px_text(c, rogue_skin_passive_title(i), rx + 88, ry + 42, 1, 1, 0,
                         unlocked ? P3R_WHITE : 0xFF7B90B4u, 0u);
            draw_px_text(c, rogue_skin_skill_name(i), rx + 88, ry + 66, 1, 0, 0,
                         unlocked ? P3R_CYAN : 0xFF5A7094u, 0u);

            canvas_fill_rect(c, rx + 12, ry + 96, rw - 24, 2,
                             unlocked ? RGBA(0, 229, 255, 90) : RGBA(80, 100, 140, 70));
            if (unlocked) {
                draw_px_text_center(c, rogue_skin_passive_desc(i),
                                    rx + 8, rw - 16, ry + 104, 1, 0, 0, P3R_ICE, 0u);
            } else {
                draw_px_text_center(c, game_skin_unlock_hint(i),
                                    rx + 8, rw - 16, ry + 104, 1, 1, 0, P3R_YELLOW, 0u);
            }
        }
    } else if (game.roster_tab == 1) {
        /* Tab 1：17 种怪物图鉴（12小怪 + 5Boss，每页4张，共5页） */
        int base = game.roster_page * 4;
        max_p = (EN_TYPE_COUNT - 1) / 4;
        for (i = 0; i < 4; i++) {
            int tid = base + i;
            const EnemyDexDef *dex;
            const Sprite *sp;
            float ci;
            int rx, ry, rw, rh, s;
            uint32_t acc;
            if (tid >= EN_TYPE_COUNT) break;
            dex = enemy_dex_def(tid);
            sp  = asset(dex->asset_id);
            ci  = ease_out_back(anim_prog(game.roster_tab_anim, 0.06f * (float)i, 0.48f));
            rx  = 22 + (int)((1.0f - ci) * 320.0f);
            ry  = 146 + i * 106;
            rw  = WIN_W - 52;
            rh  = 96;
            acc = dex->is_boss ? P3R_CRIMSON : (dex->phase_wall ? 0xFFC06BFFu : P3R_CYAN);

            px_skew_rect(c, rx - 4, ry + 4, rw, rh, 12, P3R_SHADOW);
            px_skew_rect(c, rx, ry, rw, rh, 12, dex->is_boss ? 0xFF1A1038u : P3R_NAVY);
            px_skew_rect(c, rx, ry, 84, rh, 12, dex->is_boss ? 0xFF3A1648u : P3R_NAVY_MID);
            px_skew_border(c, rx, ry, rw, rh, 12, 2, acc);

            if (sp != NULL && sp->w > 0 && sp->h > 0) {
                float sc = 64.0f / (float)((sp->w > sp->h) ? sp->w : sp->h);
                if (sc > 1.0f) sc = 1.0f;
                canvas_draw_sprite_rot_tint(c, sp, (float)(rx + 46), (float)(ry + rh / 2),
                                            0.04f * (float)sin((double)(game.time * 3.0f + (float)i)),
                                            sc, 0, 0xFFFFFFu, 0);
            }

            /* 名称与特性徽标（穿墙 / 实体 / BOSS） */
            draw_px_text(c, dex->name, rx + 98, ry + 10, 1, 1, 1,
                         dex->is_boss ? P3R_YELLOW : P3R_WHITE, P3R_SHADOW);

            {
                const char *badge = dex->is_boss ? "首领" : (dex->phase_wall ? "穿墙" : "实体");
                uint32_t bcol = dex->is_boss ? P3R_CRIMSON : (dex->phase_wall ? 0xFF8B3DFFu : 0xFF1B4A8Cu);
                px_skew_rect(c, rx + rw - 74, ry + 8, 58, 22, 6, bcol);
                draw_px_text_center(c, badge, rx + rw - 74, 58, ry + 11, 1, 1, 0, P3R_WHITE, 0u);
            }

            /* 强度星级 + 定位短标 */
            for (s = 0; s < dex->stars && s < 5; s++) {
                int sx2 = rx + 100 + s * 14;
                int sy2 = ry + 38;
                canvas_fill_rect(c, sx2 - 4, sy2 - 1, 9, 3, P3R_YELLOW);
                canvas_fill_rect(c, sx2 - 1, sy2 - 4, 3, 9, P3R_YELLOW);
            }
            draw_px_text(c, dex->tier_tag, rx + 178, ry + 31, 1, 0, 0, acc, 0u);

            canvas_fill_rect(c, rx + 96, ry + 54, rw - 114, 2, RGBA(0, 229, 255, 110));
            draw_px_text(c, dex->desc, rx + 96, ry + 62, 1, 0, 0, P3R_ICE, 0u);
        }
    } else if (game.roster_tab == 2) {
        /* Tab 2：79 项全道具图鉴（7掉落道具 + 8Boss遗物 + 64升级卡，每页5张，共16页） */
        int total_items = 7 + RELIC_COUNT + CARD_COUNT;
        int base = game.roster_page * 5;
        max_p = (total_items - 1) / 5;
        for (i = 0; i < 5; i++) {
            int idx = base + i;
            float ci;
            int rx, ry, rw, rh;
            if (idx >= total_items) break;
            ci = ease_out_back(anim_prog(game.roster_tab_anim, 0.05f * (float)i, 0.45f));
            rx = 22 + (int)((1.0f - ci) * 320.0f);
            ry = 146 + i * 84;
            rw = WIN_W - 52;
            rh = 76;

            if (idx < 7) {
                /* 局内掉落道具 */
                uint32_t acc = (idx == ORB_PIERCE) ? 0xFFC06BFFu :
                               ((idx == ORB_HEAL) ? P3R_CRIMSON :
                               ((idx == ORB_BOMB) ? P3R_YELLOW : P3R_CYAN));
                px_skew_rect(c, rx - 4, ry + 4, rw, rh, 10, P3R_SHADOW);
                px_skew_rect(c, rx, ry, rw, rh, 10, P3R_NAVY);
                px_skew_rect(c, rx, ry, 72, rh, 10, P3R_NAVY_MID);
                px_skew_border(c, rx, ry, rw, rh, 10, 2, acc);
                draw_drop_orb_preview(c, idx, rx + 40, ry + rh / 2);

                draw_px_text(c, drop_names[idx], rx + 84, ry + 10, 1, 1, 1, P3R_WHITE, P3R_SHADOW);
                px_skew_rect(c, rx + rw - 92, ry + 8, 76, 20, 6, P3R_COBALT);
                draw_px_text_center(c, "局内道具", rx + rw - 92, 76, ry + 10, 1, 0, 0, P3R_YELLOW, 0u);
                canvas_fill_rect(c, rx + 82, ry + 34, rw - 98, 2, acc);
                draw_px_text(c, drop_descs[idx], rx + 82, ry + 44, 1, 0, 0, P3R_ICE, 0u);
            } else if (idx < 7 + RELIC_COUNT) {
                /* Boss 遗物 */
                const RelicDef *rd = rogue_relic_def(idx - 7);
                px_skew_rect(c, rx - 4, ry + 4, rw, rh, 10, P3R_SHADOW);
                px_skew_rect(c, rx, ry, rw, rh, 10, P3R_NAVY);
                px_skew_rect(c, rx, ry, 72, rh, 10, 0xFFFFF2B0u);
                px_skew_border(c, rx, ry, rw, rh, 10, 2, P3R_YELLOW);
                draw_icon_at(c, CARD_COUNT + rd->id, rx + 40, ry + rh / 2, 46);

                draw_px_text(c, rd->name, rx + 84, ry + 8, 1, 1, 1, P3R_YELLOW, P3R_SHADOW);
                px_skew_rect(c, rx + rw - 96, ry + 8, 80, 20, 6, P3R_CRIMSON);
                draw_px_text_center(c, rd->tradeoff, rx + rw - 96, 80, ry + 10, 1, 0, 0, P3R_WHITE, 0u);
                canvas_fill_rect(c, rx + 82, ry + 34, rw - 98, 2, P3R_YELLOW);
                draw_px_text(c, rd->desc, rx + 82, ry + 44, 1, 0, 0, P3R_WHITE, 0u);
            } else {
                /* 54 张升级卡牌 */
                const CardDef *cd = rogue_card_def(idx - 7 - RELIC_COUNT);
                uint32_t rc = rogue_rarity_color(cd->rarity);
                px_skew_rect(c, rx - 4, ry + 4, rw, rh, 10, P3R_SHADOW);
                px_skew_rect(c, rx, ry, rw, rh, 10, P3R_NAVY);
                px_skew_rect(c, rx, ry, 72, rh, 10, rarity_panel_tint(cd->rarity));
                px_skew_border(c, rx, ry, rw, rh, 10, 2, rc);
                draw_icon_at(c, cd->id, rx + 40, ry + rh / 2, 46);

                draw_px_text(c, cd->name, rx + 84, ry + 8, 1, 1, 1, P3R_WHITE, P3R_SHADOW);
                snprintf(buf, sizeof(buf), "%s·%s", rogue_rarity_name(cd->rarity), rogue_tag_name(cd->tag));
                px_skew_rect(c, rx + rw - 110, ry + 8, 94, 20, 6, P3R_NAVY_MID);
                draw_px_text_center(c, buf, rx + rw - 110, 94, ry + 10, 1, 1, 0, rc, 0u);
                canvas_fill_rect(c, rx + 82, ry + 34, rw - 98, 2, rc);
                draw_px_text(c, cd->desc, rx + 82, ry + 44, 1, 0, 0, P3R_ICE, 0u);
            }
        }
    } else {
        /* Tab 3：成就系统列表（每页 5 条，共 3 页 = 12 项成就） */
        int base = game.roster_page * 5;
        max_p = (ACH_COUNT - 1) / 5;
        for (i = 0; i < 5; i++) {
            int aid = base + i;
            const AchDef *ad;
            int done;
            /* 成就只有 12 个，第 3 页只剩 2 条，超出的格子留空。
               原先 game_ach_def 会把越界 id 钳回第 0 项，导致第 13-15 格
               重复显示“初露锋芒”。 */
            if (aid >= ACH_COUNT) continue;
            ad = game_ach_def(aid);
            done = game_ach_unlocked(aid);
            float ci = ease_out_back(anim_prog(game.roster_tab_anim, 0.06f * (float)i, 0.50f));
            int rx = 24 + (int)((1.0f - ci) * 320.0f);
            int ry = 148 + i * 84;
            int rw = WIN_W - 56;
            int rh = 74;

            px_skew_rect(c, rx - 4, ry + 4, rw, rh, 12, done ? P3R_MINT : P3R_SHADOW);
            px_skew_rect(c, rx, ry, rw, rh, 12, done ? P3R_NAVY_MID : 0xFF050F28u);
            px_skew_rect(c, rx, ry, 12, rh, 12, done ? P3R_MINT : P3R_DIM);
            px_skew_border(c, rx, ry, rw, rh, 12, 2, done ? P3R_MINT : P3R_DIM);

            draw_px_text(c, ad->name, rx + 26, ry + 12, 1, 1, 1,
                         done ? P3R_YELLOW : P3R_ICE, P3R_SHADOW);
            draw_px_text(c, ad->desc, rx + 26, ry + 42, 1, 0, 0,
                         done ? P3R_WHITE : 0xFF7B90B4u, 0u);

            if (done) {
                px_skew_rect(c, rx + rw - 92, ry + 10, 76, 24, 6, P3R_MINT);
                draw_px_text_center(c, "已达成", rx + rw - 92, 76, ry + 14, 1, 1, 0, P3R_NAVY, 0u);
            } else {
                px_skew_rect(c, rx + rw - 92, ry + 10, 76, 24, 6, P3R_DIM);
                draw_px_text_center(c, "未达成", rx + rw - 92, 76, ry + 14, 1, 0, 0, P3R_ICE, 0u);
            }

            if (ad->unlock_skin > 0) {
                px_skew_rect(c, rx + rw - 134, ry + 42, 118, 22, 6,
                             done ? P3R_COBALT : 0xFF182A52u);
                draw_px_text_center(c, "奖励新奶龙", rx + rw - 134, 118, ry + 45, 1, 0, 0,
                                    done ? P3R_YELLOW : P3R_ICE, 0u);
            }
        }
    }

    /* 怪物 / 道具 / 成就 统一底部翻页栏 + 页码显示 */
    if (game.roster_tab != 0) {
        draw_p3r_button(c, 24, 584, 152, 40, 10, UI_HIT_PAGE_PREV,
                        P3R_NAVY, (game.roster_page > 0) ? P3R_CYAN : P3R_DIM,
                        (game.roster_page > 0) ? P3R_CYAN : P3R_DIM,
                        "上一页", (game.roster_page > 0) ? P3R_WHITE : P3R_DIM, 0);
        snprintf(buf, sizeof(buf), "%d / %d", game.roster_page + 1, max_p + 1);
        draw_5x7_italic(c, buf, (WIN_W - width5x7(buf, 2)) / 2, 597, 2, P3R_YELLOW, P3R_SHADOW);
        draw_p3r_button(c, 300, 584, 152, 40, 10, UI_HIT_PAGE_NEXT,
                        P3R_NAVY, (game.roster_page < max_p) ? P3R_CYAN : P3R_DIM,
                        (game.roster_page < max_p) ? P3R_CYAN : P3R_DIM,
                        "下一页", (game.roster_page < max_p) ? P3R_WHITE : P3R_DIM, 0);
    }

    /* 底部返回主菜单按钮 */
    draw_p3r_button(c, 64, 642, 344, 46, 14, UI_HIT_BACK,
                    P3R_NAVY_MID, P3R_CYAN, P3R_YELLOW,
                    "返回主菜单", P3R_YELLOW, 0);
}

/* ---------------- 成就解锁弹出 Toast 与全屏 P3R 斜切转场 ---------------- */

static void draw_achievement_toast(Canvas *c)
{
    float p_in, p_out;
    int ox;
    if (game.toast_timer <= 0.0f) return;

    p_in  = ease_out_back(clamp01((3.4f - game.toast_timer) / 0.28f));
    p_out = (game.toast_timer < 0.25f) ? ease_out_cubic(1.0f - game.toast_timer / 0.25f) : 0.0f;
    ox    = (int)((1.0f - p_in) * 320.0f + p_out * 340.0f);

    px_skew_rect(c, WIN_W - 266 + ox, 62, 276, 54, 14, RGBA(6, 19, 53, 242));
    px_skew_rect(c, WIN_W - 266 + ox, 62, 12, 54, 14, P3R_YELLOW);
    px_skew_border(c, WIN_W - 266 + ox, 62, 276, 54, 14, 2, P3R_CYAN);

    draw_px_text(c, game.toast_title, WIN_W - 242 + ox, 68, 1, 1, 1, P3R_YELLOW, P3R_SHADOW);
    draw_px_text(c, game.toast_sub,   WIN_W - 246 + ox, 90, 1, 0, 0, P3R_WHITE, P3R_SHADOW);
}

static void draw_p3r_transition(Canvas *c)
{
    float u;
    int sweep;
    if (game.trans_timer <= 0.0f || game.trans_dur <= 0.001f)
        return;

    u = 1.0f - clamp01(game.trans_timer / game.trans_dur);
    /* 大幅扩展的 P3R 经典三色宽幅斜切水幕转场（中段 100% 满屏遮蔽后再拉开新界面入场动画） */
    sweep = (int)(u * (float)(WIN_W + 1280)) - 640;
    px_skew_rect(c, sweep - 420, 0, 380, WIN_H, 200, P3R_NAVY);
    px_skew_rect(c, sweep - 80,  0, 280, WIN_H, 200, P3R_COBALT);
    px_skew_rect(c, sweep + 180, 0, 170, WIN_H, 200, P3R_CYAN);
    px_skew_rect(c, sweep + 340, 0, 22,  WIN_H, 200, P3R_WHITE);
    px_skew_rect(c, sweep - 442, 0, 14,  WIN_H, 200, P3R_CYAN);
}

/* ---------------- 渲染主入口 ---------------- */

void render_frame(void *opaque)
{
    Canvas *c = (Canvas *)opaque;
    int sx = 0, sy = 0;

    if (game.shake > 0.5f && game.state == STATE_PLAY) {
        sx = (int)((game_rand01() - 0.5f) * game.shake * 2.0f);
        sy = (int)((game_rand01() - 0.5f) * game.shake * 2.0f);
    }

    /* 屏幕震动时整幅素材会平移，先铺底色避免边缘露出上一帧残留 */
    if (sx != 0 || sy != 0)
        canvas_fill_rect(c, 0, 0, WIN_W, WIN_H, RGBA(6, 19, 53, 255));

    draw_background(c, sx, sy);
    vfx_draw_ambient_bg(c, sx, sy);
    draw_pipes(c, sx, sy);
    vfx_draw_pipe_scans(c, sx, sy);
    draw_ground(c, sx, sy);
    vfx_draw_under(c, sx, sy);
    draw_orbs_and_bolts(c, sx, sy);
    draw_enemies(c, sx, sy);
    draw_pbullets(c, sx, sy);
    draw_particles(c, sx, sy);
    draw_bird_and_minions(c, sx, sy);
    vfx_draw_mid(c, sx, sy);
    draw_danmaku(c, sx, sy);
    vfx_draw_over(c, sx, sy);
    draw_hud(c);

    if (game.state == STATE_READY)
        draw_ready(c);
    else if (game.state == STATE_ROSTER)
        draw_roster(c);
    else if (game.state == STATE_REWARD_INTRO)
        draw_reward_intro(c);
    else if (game.state == STATE_LEVELUP)
        draw_levelup_overlay(c);
    else if (game.state == STATE_RELIC)
        draw_relic_overlay(c);
    else if (game.state == STATE_OVER)
        draw_over(c);

    draw_achievement_toast(c);
    draw_p3r_transition(c);
}
