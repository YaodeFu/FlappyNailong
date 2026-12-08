/* ======================================================================
   纯像素街机特效引擎实现（25 种 1px 锐利像素特效，华丽街机风格 + 敌弹置顶）
   ====================================================================== */

#include "vfx.h"
#include "fb.h"
#include "assets.h"
#include "font.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define VFX_PART_MAX    512
#define VFX_RING_MAX    48
#define VFX_SLASH_MAX   48
#define VFX_ARC_MAX     24
#define VFX_GHOST_MAX   16
#define VFX_TRAIL_MAX   220
#define VFX_TEXT_MAX    32
#define VFX_BOOM_MAX    16
#define VFX_METEOR_MAX  4

#define PI_F 3.14159265f

typedef struct {
    int   active;
    int   kind;
    float x, y;
    float vx, vy;
    float tx, ty;
    float life, max_life;
    float size;
    float gravity;
    float drag;
    int   color;
    int   color2;
} VfxPart;

typedef struct {
    int   active;
    int   kind;
    float x, y;
    float r0, r1;
    float thick;
    float life, max_life;
    float rot;
    int   color;
    int   color2;
} VfxRing;

enum {
    SL_CROSS = 0,
    SL_MUZZLE,
    SL_SPEED,
    SL_PIPE_SCAN,
    SL_RAY,
    SL_CUTIN
};

typedef struct {
    int   active;
    int   kind;
    float x, y;
    float x2, y2;
    float ang;
    float len;
    float life, max_life;
    int   color;
    int   color2;
} VfxSlash;

enum {
    ARC_GRAZE = 0,
    ARC_LIGHTNING
};

typedef struct {
    int   active;
    int   kind;
    float x0, y0, x1, y1;
    float life, max_life;
    int   seed;
    int   color;
} VfxArc;

typedef struct {
    int   active;
    float x, y;
    float angle;
    int   skin;
    int   color;
    float life, max_life;
} VfxGhost;

typedef struct {
    int   active;
    float x, y;
    float r;
    int   color;
    float life, max_life;
} VfxTrail;

typedef struct {
    int   active;
    float x, y;
    float vy;
    float life, max_life;
    int   color;
    int   big;
    char  text[16];
} VfxPopText;

typedef struct {
    int   active;
    float x, y;
    float delay;
    int   color;
} VfxBoom;

typedef struct {
    int   active;
    float x, y;
    float vx, vy;
    float len;
    float life, max_life;
} VfxMeteor;

static VfxPart    g_parts[VFX_PART_MAX];
static VfxRing    g_rings[VFX_RING_MAX];
static VfxSlash   g_slashes[VFX_SLASH_MAX];
static VfxArc     g_arcs[VFX_ARC_MAX];
static VfxGhost   g_ghosts[VFX_GHOST_MAX];
static VfxTrail   g_trails[VFX_TRAIL_MAX];
static VfxPopText g_texts[VFX_TEXT_MAX];
static VfxBoom    g_booms[VFX_BOOM_MAX];
static VfxMeteor  g_meteors[VFX_METEOR_MAX];

static float g_hitstop          = 0.0f;
static float g_damage_edge      = 0.0f;
static float g_levelup_pillar   = 0.0f;
static float g_levelup_pillar_x = (float)BIRD_X;
static float g_meteor_cd        = 1.6f;
static float g_vfx_time         = 0.0f;
static int   g_part_cursor      = 0;
static int   g_trail_cursor     = 0;

/* ---------------- 基础 1px 锐利像素图元 ---------------- */

static uint32_t col_rgba(int rgb, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return ((uint32_t)a << 24) | ((uint32_t)rgb & 0x00FFFFFFu);
}

static void draw_px_dot(Canvas *c, int x, int y, int sz, uint32_t col)
{
    if (sz <= 1) {
        canvas_blend(c, x, y, col);
    } else {
        canvas_fill_rect(c, x - sz / 2, y - sz / 2, sz, sz, col);
    }
}

static void draw_px_star4(Canvas *c, int x, int y, int arm, uint32_t col, uint32_t core)
{
    if (arm < 2) arm = 2;
    canvas_fill_rect(c, x - arm, y - 1, arm * 2 + 1, 2, col);
    canvas_fill_rect(c, x - 1, y - arm, 2, arm * 2 + 1, col);
    canvas_fill_rect(c, x - 1, y - 1, 3, 3, core);
}

static void draw_px_diamond(Canvas *c, int cx, int cy, int r, uint32_t col)
{
    int dy;
    if (r < 1) r = 1;
    for (dy = -r; dy <= r; dy++) {
        int span = r - (dy < 0 ? -dy : dy);
        canvas_fill_rect(c, cx - span, cy + dy, span * 2 + 1, 1, col);
    }
}

static void draw_px_ring_crisp(Canvas *c, int cx, int cy, int r, int thick, uint32_t col)
{
    int x, y;
    long r_out, r_in;
    if (r <= 0 || thick <= 0) return;
    r_out = (long)r * r;
    r_in  = (r > thick) ? (long)(r - thick) * (r - thick) : 0L;
    for (y = -r; y <= r; y++) {
        long y2 = (long)y * y;
        for (x = -r; x <= r; x++) {
            long d2 = (long)x * x + y2;
            if (d2 <= r_out && d2 >= r_in)
                canvas_blend(c, cx + x, cy + y, col);
        }
    }
}

static void draw_px_seg(Canvas *c, int x0, int y0, int x1, int y1, int thick, uint32_t col)
{
    canvas_draw_line(c, x0, y0, x1, y1, thick, col);
}

static int glyph_idx(char ch)
{
    int i;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    for (i = 0; i < FONT_COUNT; i++)
        if (FONT_CHARS[i] == ch) return i;
    return -1;
}

static int text5x7_w(const char *s, int scale)
{
    int n = 0;
    while (s[n]) n++;
    return (n == 0) ? 0 : (n * 6 * scale - scale);
}

static void draw_pop_5x7(Canvas *c, const char *s, int cx, int cy, int scale,
                         uint32_t col, uint32_t shadow)
{
    int w = text5x7_w(s, scale);
    int x = cx - w / 2;
    int y = cy - (7 * scale) / 2;
    const char *p = s;

    while (*p) {
        int gi = glyph_idx(*p);
        if (gi >= 0) {
            int row, col_i;
            for (row = 0; row < 7; row++) {
                for (col_i = 0; col_i < 5; col_i++) {
                    if (FONT_5X7[gi][col_i] & (1u << row)) {
                        int px = x + col_i * scale;
                        int py = y + row * scale;
                        if (shadow != 0u)
                            canvas_fill_rect(c, px + 1, py + 1, scale, scale, shadow);
                        canvas_fill_rect(c, px, py, scale, scale, col);
                    }
                }
            }
        }
        x += 6 * scale;
        p++;
    }
}

/* ---------------- 内部对象池分配器 ---------------- */

static VfxPart *alloc_part(void)
{
    int i;
    for (i = 0; i < VFX_PART_MAX; i++) {
        int idx = (g_part_cursor + i) % VFX_PART_MAX;
        if (!g_parts[idx].active) {
            g_part_cursor = (idx + 1) % VFX_PART_MAX;
            memset(&g_parts[idx], 0, sizeof(g_parts[idx]));
            g_parts[idx].active = 1;
            return &g_parts[idx];
        }
    }
    /* 满池时覆盖最旧槽位，保证街机连发不丢新爆花 */
    i = g_part_cursor;
    g_part_cursor = (g_part_cursor + 1) % VFX_PART_MAX;
    memset(&g_parts[i], 0, sizeof(g_parts[i]));
    g_parts[i].active = 1;
    return &g_parts[i];
}

static VfxRing *alloc_ring(void)
{
    int i;
    for (i = 0; i < VFX_RING_MAX; i++) {
        if (!g_rings[i].active) {
            memset(&g_rings[i], 0, sizeof(g_rings[i]));
            g_rings[i].active = 1;
            return &g_rings[i];
        }
    }
    return NULL;
}

static VfxSlash *alloc_slash(void)
{
    int i;
    for (i = 0; i < VFX_SLASH_MAX; i++) {
        if (!g_slashes[i].active) {
            memset(&g_slashes[i], 0, sizeof(g_slashes[i]));
            g_slashes[i].active = 1;
            return &g_slashes[i];
        }
    }
    return NULL;
}

static VfxArc *alloc_arc(void)
{
    int i;
    for (i = 0; i < VFX_ARC_MAX; i++) {
        if (!g_arcs[i].active) {
            memset(&g_arcs[i], 0, sizeof(g_arcs[i]));
            g_arcs[i].active = 1;
            return &g_arcs[i];
        }
    }
    return NULL;
}

static void spawn_part_ex(int kind, float x, float y, float vx, float vy,
                          float life, float size, float grav, float drag,
                          int color, int color2)
{
    VfxPart *p = alloc_part();
    p->kind     = kind;
    p->x        = x;
    p->y        = y;
    p->vx       = vx;
    p->vy       = vy;
    p->life     = life;
    p->max_life = life;
    p->size     = size;
    p->gravity  = grav;
    p->drag     = drag;
    p->color    = color;
    p->color2   = color2;
}

static void spawn_ring_ex(int kind, float x, float y, float r0, float r1,
                          float thick, float life, float rot, int col, int col2)
{
    VfxRing *rg = alloc_ring();
    if (!rg) return;
    rg->kind     = kind;
    rg->x        = x;
    rg->y        = y;
    rg->r0       = r0;
    rg->r1       = r1;
    rg->thick    = thick;
    rg->life     = life;
    rg->max_life = life;
    rg->rot      = rot;
    rg->color    = col;
    rg->color2   = col2;
}

/* ---------------- 生命周期与顿帧控制 ---------------- */

void vfx_reset(void)
{
    memset(g_parts, 0, sizeof(g_parts));
    memset(g_rings, 0, sizeof(g_rings));
    memset(g_slashes, 0, sizeof(g_slashes));
    memset(g_arcs, 0, sizeof(g_arcs));
    memset(g_ghosts, 0, sizeof(g_ghosts));
    memset(g_trails, 0, sizeof(g_trails));
    memset(g_texts, 0, sizeof(g_texts));
    memset(g_booms, 0, sizeof(g_booms));
    memset(g_meteors, 0, sizeof(g_meteors));
    g_hitstop          = 0.0f;
    g_damage_edge      = 0.0f;
    g_levelup_pillar   = 0.0f;
    g_levelup_pillar_x = (float)BIRD_X;
    g_meteor_cd        = 1.2f;
    g_part_cursor      = 0;
    g_trail_cursor     = 0;
}

void vfx_trigger_hitstop(float sec)
{
    if (sec > g_hitstop)
        g_hitstop = sec;
}

int vfx_consume_hitstop(float dt)
{
    if (g_hitstop > 0.0f) {
        g_hitstop -= dt;
        if (g_hitstop < 0.0f) g_hitstop = 0.0f;
        return 1;
    }
    return 0;
}

static void spawn_burst_boom(float x, float y, int main_col)
{
    int i;
    static const int cols[4] = { 0xFFFFFF, 0xFFE824, 0x00E5FF, 0xFF2E63 };
    spawn_ring_ex(VFX_RING_SHOCK, x, y, 6.0f, 54.0f, 3.0f, 0.34f, 0.0f, main_col, 0xFFFFFF);
    spawn_ring_ex(VFX_RING_SMOKE, x, y, 4.0f, 30.0f, 2.0f, 0.40f, 0.0f, 0xD6F4FF, 0x00E5FF);
    {
        VfxSlash *sl = alloc_slash();
        if (sl) {
            sl->kind = SL_CROSS;
            sl->x = x; sl->y = y;
            sl->len = 34.0f;
            sl->life = sl->max_life = 0.18f;
            sl->color = main_col;
            sl->color2 = 0xFFFFFF;
        }
    }
    for (i = 0; i < 18; i++) {
        float a = game_rand01() * 6.2832f;
        float spd = 80.0f + game_rand01() * 210.0f;
        int pt = (i % 3 == 0) ? VFX_PT_STAR : VFX_PT_DIAMOND;
        spawn_part_ex(pt, x, y, (float)cos(a) * spd, (float)sin(a) * spd,
                      0.35f + game_rand01() * 0.35f,
                      2.0f + game_rand01() * 3.0f, 180.0f, 0.94f,
                      (i % 2 == 0) ? main_col : cols[i % 4], 0xFFFFFF);
    }
}

void vfx_update(float dt, int paused)
{
    int i;
    g_vfx_time += dt;

    /* #23 暗影夜空流星（即使待机也在划过） */
    g_meteor_cd -= dt;
    if (g_meteor_cd <= 0.0f) {
        for (i = 0; i < VFX_METEOR_MAX; i++) {
            if (!g_meteors[i].active) {
                g_meteors[i].active   = 1;
                g_meteors[i].x        = (float)game_rand_int(140, WIN_W + 40);
                g_meteors[i].y        = (float)game_rand_int(14, 150);
                g_meteors[i].vx       = -(260.0f + game_rand01() * 140.0f);
                g_meteors[i].vy       =   95.0f + game_rand01() * 60.0f;
                g_meteors[i].len      =  24.0f + game_rand01() * 18.0f;
                g_meteors[i].life     = 0.55f + game_rand01() * 0.35f;
                g_meteors[i].max_life = g_meteors[i].life;
                break;
            }
        }
        g_meteor_cd = 2.4f + game_rand01() * 3.2f;
    }
    for (i = 0; i < VFX_METEOR_MAX; i++) {
        VfxMeteor *m = &g_meteors[i];
        if (!m->active) continue;
        m->life -= dt;
        m->x += m->vx * dt;
        m->y += m->vy * dt;
        if (m->life <= 0.0f || m->x < -60.0f || m->y > 320.0f)
            m->active = 0;
    }

    /* 延迟连环爆（即使切入遗物选卡也能看到华丽 Boss 终结爆） */
    for (i = 0; i < VFX_BOOM_MAX; i++) {
        VfxBoom *bm = &g_booms[i];
        if (!bm->active) continue;
        bm->delay -= dt;
        if (bm->delay <= 0.0f) {
            bm->active = 0;
            spawn_burst_boom(bm->x, bm->y, bm->color);
            if (game.shake < 10.0f) game.shake = 10.0f;
        }
    }

    if (g_damage_edge > 0.0f) {
        g_damage_edge -= dt;
        if (g_damage_edge < 0.0f) g_damage_edge = 0.0f;
    }
    if (g_levelup_pillar > 0.0f) {
        g_levelup_pillar -= dt;
        if (g_levelup_pillar < 0.0f) g_levelup_pillar = 0.0f;
    }

    if (paused) {
        /* 选卡暂停时仅继续播放爆炸环与粒子尾声（减速 0.5x），画面生动不死板 */
        dt *= 0.45f;
    }

    /* 粒子更新 */
    for (i = 0; i < VFX_PART_MAX; i++) {
        VfxPart *p = &g_parts[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0.0f) { p->active = 0; continue; }

        if (p->kind == VFX_PT_CANCEL_STAR) {
            /* #21 消弹化作金青星星飞向奶龙 */
            float dx = (float)BIRD_X - p->x;
            float dy = game.bird.y - p->y;
            float d  = (float)sqrt((double)(dx * dx + dy * dy));
            if (d < 18.0f) {
                p->active = 0;
                continue;
            }
            if (d > 1.0f) {
                float acc = 980.0f * dt;
                p->vx += (dx / d) * acc;
                p->vy += (dy / d) * acc;
                p->vx *= 0.94f;
                p->vy *= 0.94f;
            }
        } else if (p->kind == VFX_PT_CHARGE) {
            /* #22 Boss 蓄力向中心吸入 */
            float dx = p->tx - p->x;
            float dy = p->ty - p->y;
            p->x += dx * (7.5f * dt);
            p->y += dy * (7.5f * dt);
            if (dx * dx + dy * dy < 36.0f) {
                p->active = 0;
            }
            continue;
        } else {
            p->vy += p->gravity * dt;
            if (p->drag > 0.0f && p->drag < 1.0f) {
                float f = (float)pow((double)p->drag, (double)(dt * 60.0f));
                p->vx *= f;
                p->vy *= f;
            }
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
    }

    /* 光环 */
    for (i = 0; i < VFX_RING_MAX; i++) {
        if (!g_rings[i].active) continue;
        g_rings[i].life -= dt;
        if (g_rings[i].life <= 0.0f) g_rings[i].active = 0;
    }

    /* 斩击 / 速度线 / 枪口光 / 柱口扫描光 / Cut-in */
    for (i = 0; i < VFX_SLASH_MAX; i++) {
        VfxSlash *sl = &g_slashes[i];
        if (!sl->active) continue;
        sl->life -= dt;
        if (sl->life <= 0.0f) { sl->active = 0; continue; }
        if (sl->kind == SL_SPEED) {
            sl->x -= 640.0f * dt;
        } else if (sl->kind == SL_CUTIN) {
            sl->x -= 1400.0f * dt;
            sl->y += 380.0f * dt;
        }
    }

    /* 电弧 */
    for (i = 0; i < VFX_ARC_MAX; i++) {
        if (!g_arcs[i].active) continue;
        g_arcs[i].life -= dt;
        if (g_arcs[i].life <= 0.0f) g_arcs[i].active = 0;
    }

    /* 残影 */
    for (i = 0; i < VFX_GHOST_MAX; i++) {
        if (!g_ghosts[i].active) continue;
        g_ghosts[i].life -= dt;
        g_ghosts[i].x -= 85.0f * dt;
        if (g_ghosts[i].life <= 0.0f) g_ghosts[i].active = 0;
    }

    /* 弹道拖尾 */
    for (i = 0; i < VFX_TRAIL_MAX; i++) {
        if (!g_trails[i].active) continue;
        g_trails[i].life -= dt;
        if (g_trails[i].life <= 0.0f) g_trails[i].active = 0;
    }

    /* 漂浮数字 */
    for (i = 0; i < VFX_TEXT_MAX; i++) {
        VfxPopText *t = &g_texts[i];
        if (!t->active) continue;
        t->life -= dt;
        if (t->life <= 0.0f) { t->active = 0; continue; }
        t->y  += t->vy * dt;
        t->vy *= 0.90f;
    }
}

/* ======================================================================
   25 种特效触发接口
   ====================================================================== */

/* #1 扇翅像素气浪 + 金色羽毛尘粒 */
void vfx_on_flap(float x, float y, int focus)
{
    int i, cnt = focus ? 4 : 6;
    spawn_ring_ex(VFX_RING_FLAP, x - 4.0f, y + 14.0f,
                  8.0f, focus ? 26.0f : 38.0f, 2.0f, 0.22f, 0.0f,
                  focus ? 0x00E5FF : 0xFFE824, 0xFFFFFF);
    for (i = 0; i < cnt; i++) {
        float vx = -45.0f - game_rand01() * 85.0f;
        float vy =  45.0f + game_rand01() * 75.0f;
        spawn_part_ex(VFX_PT_FEATHER,
                      x - 10.0f + (game_rand01() - 0.5f) * 18.0f,
                      y + 10.0f + game_rand01() * 8.0f,
                      vx, vy, 0.30f + game_rand01() * 0.22f,
                      2.0f, 90.0f, 0.95f,
                      (i % 2 == 0) ? 0xFFE824 : 0xD6F4FF, 0xFFFFFF);
    }
}

/* #2 P3R 高速残影拖尾 */
void vfx_spawn_afterimage(float x, float y, float angle, int skin, int color)
{
    int i, slot = 0;
    float min_life = 99.0f;
    for (i = 0; i < VFX_GHOST_MAX; i++) {
        if (!g_ghosts[i].active) { slot = i; break; }
        if (g_ghosts[i].life < min_life) { min_life = g_ghosts[i].life; slot = i; }
    }
    g_ghosts[slot].active   = 1;
    g_ghosts[slot].x        = x;
    g_ghosts[slot].y        = y;
    g_ghosts[slot].angle    = angle;
    g_ghosts[slot].skin     = skin;
    g_ghosts[slot].color    = color;
    g_ghosts[slot].life     = 0.20f;
    g_ghosts[slot].max_life = 0.20f;
}

/* #4 过柱穿风流光 + 擦边惊险 CLOSE! */
void vfx_on_pipe_pass(float pipe_x, float gap_top, float gap_bot,
                      float bird_x, float bird_y, int close_pipe)
{
    int i;
    VfxSlash *sl;
    /* 上下柱口青光扫描边 */
    sl = alloc_slash();
    if (sl) {
        sl->kind = SL_PIPE_SCAN;
        sl->x = pipe_x; sl->y = gap_top;
        sl->x2 = pipe_x + (float)PIPE_W; sl->y2 = gap_bot;
        sl->life = sl->max_life = 0.26f;
        sl->color = close_pipe ? 0xFFE824 : 0x00E5FF;
        sl->color2 = 0xFFFFFF;
    }
    /* 奶龙身侧速度线 */
    for (i = 0; i < (close_pipe ? 5 : 3); i++) {
        sl = alloc_slash();
        if (!sl) break;
        sl->kind = SL_SPEED;
        sl->x = bird_x + 30.0f + game_rand01() * 25.0f;
        sl->y = bird_y + (game_rand01() - 0.5f) * 56.0f;
        sl->len = 26.0f + game_rand01() * 28.0f;
        sl->life = sl->max_life = 0.20f;
        sl->color = close_pipe ? 0xFFE824 : 0x00E5FF;
        sl->color2 = 0xFFFFFF;
    }
    if (close_pipe) {
        vfx_spawn_pop_text(bird_x + 12.0f, bird_y - 26.0f, "CLOSE!", 0xFFE824, 1);
        spawn_ring_ex(VFX_RING_SHOCK, bird_x, bird_y, 10.0f, 52.0f, 2.0f, 0.28f,
                      0.0f, 0xFFE824, 0xFFFFFF);
    }
}

/* #5 护盾碎裂：12 片棱形碎片 + 环形消弹波 */
void vfx_on_shield_break(float x, float y)
{
    int i;
    spawn_ring_ex(VFX_RING_SHOCK, x, y, 16.0f, 118.0f, 4.0f, 0.36f, 0.0f, 0x00E5FF, 0xFFFFFF);
    for (i = 0; i < 12; i++) {
        float a = (2.0f * PI_F * (float)i) / 12.0f + (game_rand01() - 0.5f) * 0.15f;
        float spd = 135.0f + game_rand01() * 95.0f;
        spawn_part_ex(VFX_PT_DIAMOND, x + (float)cos(a) * 18.0f, y + (float)sin(a) * 18.0f,
                      (float)cos(a) * spd, (float)sin(a) * spd,
                      0.42f + game_rand01() * 0.18f, 4.0f, 110.0f, 0.94f,
                      (i % 2 == 0) ? 0x00E5FF : 0xD6F4FF, 0xFFFFFF);
    }
    vfx_spawn_pop_text(x, y - 28.0f, "SHIELD!", 0x00E5FF, 1);
}

/* #6 枪口星芒闪光 */
void vfx_on_muzzle_flash(float x, float y, int color)
{
    VfxSlash *sl = alloc_slash();
    if (sl) {
        sl->kind = SL_MUZZLE;
        sl->x = x; sl->y = y;
        sl->len = 9.0f + game_rand01() * 4.0f;
        sl->life = sl->max_life = 0.065f;
        sl->color = color;
        sl->color2 = 0xFFFFFF;
    }
    spawn_part_ex(VFX_PT_DOT, x + 2.0f, y,
                  120.0f + game_rand01() * 60.0f, (game_rand01() - 0.5f) * 90.0f,
                  0.10f, 2.0f, 0.0f, 0.92f, 0xFFFFFF, color);
}

/* #7 / #18 弹道与磁吸流光尾迹 */
void vfx_spawn_trail(float x, float y, float r, int color, float life)
{
    int idx = g_trail_cursor;
    g_trail_cursor = (g_trail_cursor + 1) % VFX_TRAIL_MAX;
    g_trails[idx].active   = 1;
    g_trails[idx].x        = x;
    g_trails[idx].y        = y;
    g_trails[idx].r        = r;
    g_trails[idx].color    = color;
    g_trails[idx].life     = life;
    g_trails[idx].max_life = life;
}

/* #8 柱面弹射 V 字火花扇 + 局部小闪环 */
void vfx_on_pipe_ricochet(float x, float y, float nx, float ny, int bounced)
{
    int i, cnt = bounced ? 9 : 6;
    float base_a = (float)atan2((double)ny, (double)nx);
    spawn_ring_ex(VFX_RING_SHOCK, x, y, 2.0f, bounced ? 20.0f : 13.0f,
                  2.0f, 0.16f, 0.0f, bounced ? 0x00E5FF : 0xFFE824, 0xFFFFFF);
    for (i = 0; i < cnt; i++) {
        float off = ((float)i / (float)(cnt - 1) - 0.5f) * 1.45f;
        float a   = base_a + off + (game_rand01() - 0.5f) * 0.16f;
        float spd = 110.0f + game_rand01() * 140.0f;
        spawn_part_ex((i % 2 == 0) ? VFX_PT_STAR : VFX_PT_DOT,
                      x, y, (float)cos(a) * spd, (float)sin(a) * spd,
                      0.18f + game_rand01() * 0.14f, 2.0f, 220.0f, 0.92f,
                      (i % 2 == 0) ? 0xFFFFFF : (bounced ? 0x00E5FF : 0xFFE824), 0xFFFFFF);
    }
}

/* #9 穿透/裂变斜 X 像素斩击光 */
void vfx_on_pierce_or_split(float x, float y, int color, int is_split)
{
    VfxSlash *sl = alloc_slash();
    if (sl) {
        sl->kind = SL_CROSS;
        sl->x = x; sl->y = y;
        sl->len = is_split ? 18.0f : 14.0f;
        sl->life = sl->max_life = 0.16f;
        sl->color = color;
        sl->color2 = 0xFFFFFF;
    }
    if (is_split)
        spawn_ring_ex(VFX_RING_SHOCK, x, y, 4.0f, 24.0f, 2.0f, 0.20f, 0.0f, color, 0xFFFFFF);
}

/* #10 5 段分叉像素雷链 + 落点十字爆花 + 敌人电火花 */
void vfx_spawn_forked_lightning(float x0, float y0, float x1, float y1)
{
    int i;
    VfxArc *arc = alloc_arc();
    if (arc) {
        arc->kind     = ARC_LIGHTNING;
        arc->x0       = x0; arc->y0 = y0;
        arc->x1       = x1; arc->y1 = y1;
        arc->life     = 0.28f;
        arc->max_life = 0.28f;
        arc->seed     = game_rand_int(1, 9999);
        arc->color    = 0x00E5FF;
    }
    spawn_ring_ex(VFX_RING_SHOCK, x1, y1, 6.0f, 36.0f, 3.0f, 0.24f, 0.0f, 0x00E5FF, 0xFFFFFF);
    {
        VfxSlash *sl = alloc_slash();
        if (sl) {
            sl->kind = SL_CROSS;
            sl->x = x1; sl->y = y1;
            sl->len = 22.0f;
            sl->life = sl->max_life = 0.18f;
            sl->color = 0x00E5FF;
            sl->color2 = 0xFFFFFF;
        }
    }
    for (i = 0; i < 10; i++) {
        float a = game_rand01() * 6.2832f;
        float spd = 90.0f + game_rand01() * 150.0f;
        spawn_part_ex(VFX_PT_STAR, x1, y1, (float)cos(a) * spd, (float)sin(a) * spd,
                      0.24f + game_rand01() * 0.16f, 2.0f, 80.0f, 0.93f,
                      (i % 2 == 0) ? 0x00E5FF : 0xFFFFFF, 0xFFE824);
    }
}

/* #11 擦弹电弧连线 + 飞溅电火花 + 浮字 */
void vfx_on_graze(float bx, float by, float ex, float ey, int fever_stacks)
{
    int i;
    VfxArc *arc = alloc_arc();
    if (arc) {
        arc->kind     = ARC_GRAZE;
        arc->x0       = bx; arc->y0 = by;
        arc->x1       = ex; arc->y1 = ey;
        arc->life     = 0.10f;
        arc->max_life = 0.10f;
        arc->seed     = game_rand_int(1, 9999);
        arc->color    = (fever_stacks >= 3) ? 0xFFE824 : 0x00E5FF;
    }
    for (i = 0; i < 4; i++) {
        float mx = (bx + ex) * 0.5f;
        float my = (by + ey) * 0.5f;
        float a  = game_rand01() * 6.2832f;
        float spd = 110.0f + game_rand01() * 110.0f;
        spawn_part_ex((i == 0) ? VFX_PT_STAR : VFX_PT_DOT,
                      mx, my, (float)cos(a) * spd, (float)sin(a) * spd,
                      0.22f, 2.0f, 40.0f, 0.92f,
                      (i % 2 == 0) ? 0xFFFFFF : 0x00E5FF, 0xFFFFFF);
    }
    vfx_spawn_pop_text(bx + 18.0f, by - 22.0f, "+GRAZE", 0x00E5FF, 0);
}

/* #12 连擦狂热上升像素火苗 */
void vfx_spawn_fever_flame(float x, float y, int stacks)
{
    int col = (stacks >= 4) ? 0xFFE824 : 0x00E5FF;
    spawn_part_ex(VFX_PT_FLAME,
                  x + (game_rand01() - 0.5f) * 34.0f,
                  y + 10.0f + (game_rand01() - 0.5f) * 14.0f,
                  -20.0f + (game_rand01() - 0.5f) * 26.0f,
                  -(65.0f + game_rand01() * 55.0f),
                  0.34f + game_rand01() * 0.18f,
                  3.0f, -40.0f, 0.97f, col, 0xFFFFFF);
}

/* #13 时停怀表时钟刻度脉冲环 + 冰晶粒子 */
void vfx_on_timestop_pulse(float x, float y)
{
    int i;
    spawn_ring_ex(VFX_RING_CLOCK, x, y, 16.0f, 185.0f, 2.0f, 0.48f,
                  g_vfx_time * 1.5f, 0x00E5FF, 0xFFFFFF);
    for (i = 0; i < 12; i++) {
        float a = (2.0f * PI_F * (float)i) / 12.0f;
        spawn_part_ex(VFX_PT_ICE, x + (float)cos(a) * 20.0f, y + (float)sin(a) * 20.0f,
                      (float)cos(a) * 130.0f, (float)sin(a) * 130.0f,
                      0.42f, 3.0f, 0.0f, 0.94f, 0xD6F4FF, 0x00E5FF);
    }
}

/* #14 振翅风刃月牙斩 */
void vfx_on_wing_crescent(float x, float y, float radius)
{
    int i;
    spawn_ring_ex(VFX_RING_CRESCENT, x + 6.0f, y, 16.0f, radius, 5.0f, 0.30f,
                  0.0f, 0x28F5A8, 0xFFFFFF);
    for (i = 0; i < 10; i++) {
        float a = -1.1f + 2.2f * ((float)i / 9.0f);
        float spd = 160.0f + game_rand01() * 110.0f;
        spawn_part_ex(VFX_PT_STAR, x + 16.0f, y,
                      (float)cos(a) * spd, (float)sin(a) * spd,
                      0.26f, 2.0f, 0.0f, 0.93f, 0x28F5A8, 0xFFFFFF);
    }
}

/* #15 微顿挫 + 命中星爆 + #16 像素漂浮伤害字 */
void vfx_on_enemy_hit(float x, float y, float dmg, int is_crit, int is_boss)
{
    char buf[16];
    int show_val = (int)(dmg * 10.0f + 0.5f);
    int i, cnt = is_crit ? 7 : 4;
    if (show_val < 1) show_val = 1;

    if (is_crit) {
        snprintf(buf, sizeof(buf), "%d!", show_val);
        vfx_spawn_pop_text(x + (game_rand01() - 0.5f) * 16.0f, y - 14.0f, buf, 0xFFE824, 1);
        vfx_trigger_hitstop(0.032f);
        {
            VfxSlash *sl = alloc_slash();
            if (sl) {
                sl->kind = SL_CROSS;
                sl->x = x; sl->y = y;
                sl->len = 18.0f;
                sl->life = sl->max_life = 0.14f;
                sl->color = 0xFFE824;
                sl->color2 = 0xFFFFFF;
            }
        }
    } else {
        snprintf(buf, sizeof(buf), "%d", show_val);
        vfx_spawn_pop_text(x + (game_rand01() - 0.5f) * 18.0f, y - 10.0f,
                           buf, is_boss ? 0xD6F4FF : 0xFFFFFF, 0);
    }

    for (i = 0; i < cnt; i++) {
        float a = game_rand01() * 6.2832f;
        float spd = 80.0f + game_rand01() * 130.0f;
        spawn_part_ex((i == 0 || is_crit) ? VFX_PT_STAR : VFX_PT_DOT,
                      x, y, (float)cos(a) * spd, (float)sin(a) * spd,
                      0.18f + game_rand01() * 0.12f, 2.0f, 120.0f, 0.92f,
                      is_crit ? 0xFFE824 : 0xFFFFFF, 0x00E5FF);
    }
}

void vfx_spawn_pop_text(float x, float y, const char *txt, int color, int big)
{
    int i, slot = 0;
    float min_life = 99.0f;
    for (i = 0; i < VFX_TEXT_MAX; i++) {
        if (!g_texts[i].active) { slot = i; break; }
        if (g_texts[i].life < min_life) { min_life = g_texts[i].life; slot = i; }
    }
    g_texts[slot].active   = 1;
    g_texts[slot].x        = x;
    g_texts[slot].y        = y;
    g_texts[slot].vy       = big ? -68.0f : -48.0f;
    g_texts[slot].life     = big ? 0.68f : 0.48f;
    g_texts[slot].max_life = g_texts[slot].life;
    g_texts[slot].color    = color;
    g_texts[slot].big      = big;
    strncpy(g_texts[slot].text, txt, sizeof(g_texts[slot].text) - 1);
    g_texts[slot].text[sizeof(g_texts[slot].text) - 1] = '\0';
}

/* #17 奶家小怪解体爆散 & #22 Boss 终结连环 5 爆 */
void vfx_on_enemy_killed(float x, float y, int enemy_type, int is_boss)
{
    int i;
    if (is_boss) {
        static const int bcols[5] = { 0xFFE824, 0x00E5FF, 0xFF1F5A, 0x28F5A8, 0xFFFFFF };
        vfx_trigger_hitstop(0.055f);
        spawn_burst_boom(x, y, 0xFFE824);
        /* 安排 5 次错落像素大爆炸 */
        for (i = 0; i < 5; i++) {
            int k;
            for (k = 0; k < VFX_BOOM_MAX; k++) {
                if (!g_booms[k].active) {
                    g_booms[k].active = 1;
                    g_booms[k].x      = x + (game_rand01() - 0.5f) * 90.0f;
                    g_booms[k].y      = y + (game_rand01() - 0.5f) * 90.0f;
                    g_booms[k].delay  = 0.08f + (float)i * 0.11f;
                    g_booms[k].color  = bcols[i];
                    break;
                }
            }
        }
        vfx_spawn_pop_text(x, y - 34.0f, "BOSS KO!", 0xFFE824, 1);
        return;
    }

    {
        int elite = (enemy_type == EN_COW || enemy_type == EN_ZEBRA || enemy_type == EN_BALLOON);
        int main_col = elite ? 0xFFE824 : ((enemy_type == EN_CHICKEN) ? 0xFF4060 : 0x00E5FF);
        if (elite) {
            vfx_trigger_hitstop(0.036f);
            spawn_ring_ex(VFX_RING_SHOCK, x, y, 8.0f, 64.0f, 3.0f, 0.36f, 0.0f, 0xFFE824, 0xFFFFFF);
        }
        spawn_ring_ex(VFX_RING_SHOCK, x, y, 6.0f, 40.0f, 2.0f, 0.28f, 0.0f, main_col, 0xFFFFFF);
        spawn_ring_ex(VFX_RING_SMOKE, x, y, 4.0f, 24.0f, 2.0f, 0.34f, 0.0f, 0xD6F4FF, main_col);
        for (i = 0; i < (elite ? 20 : 14); i++) {
            float a = game_rand01() * 6.2832f;
            float spd = 75.0f + game_rand01() * (elite ? 190.0f : 145.0f);
            int pt = (i % 3 == 0) ? VFX_PT_STAR : VFX_PT_DIAMOND;
            int col = (i % 3 == 0) ? 0xFFE824 : ((i % 3 == 1) ? main_col : 0xFFFFFF);
            spawn_part_ex(pt, x, y, (float)cos(a) * spd, (float)sin(a) * spd,
                          0.32f + game_rand01() * 0.28f,
                          2.0f + game_rand01() * 2.5f, 160.0f, 0.94f, col, 0xFFFFFF);
        }
    }
}

/* #18 经验/道具拾取吸收微光 + 浮字 */
void vfx_on_orb_pickup(float x, float y, int orb_type, int val)
{
    int col = (orb_type == ORB_HEAL) ? 0x28F5A8 :
              ((orb_type == ORB_BOMB) ? 0xFFE824 :
              ((orb_type == ORB_PIERCE) ? 0xC06BFF :
              ((orb_type == ORB_BUFF_FIRE) ? 0xFF8C1A :
              ((orb_type == ORB_BUFF_INVULN) ? 0xFFE9A8 :
              ((orb_type == ORB_BUFF_HOMING) ? 0x37E08A : 0x00E5FF)))));
    int i;
    spawn_ring_ex(VFX_RING_ABSORB, x, y, 28.0f, 6.0f, 2.0f, 0.22f, 0.0f, col, 0xFFFFFF);
    for (i = 0; i < 6; i++) {
        float a = (2.0f * PI_F * (float)i) / 6.0f;
        spawn_part_ex(VFX_PT_STAR, x, y, (float)cos(a) * 85.0f, (float)sin(a) * 85.0f,
                      0.22f, 2.0f, 0.0f, 0.90f, col, 0xFFFFFF);
    }
    if (orb_type == ORB_HEAL) {
        vfx_spawn_pop_text(x, y - 24.0f, "+1HP", 0x28F5A8, 1);
    } else if (orb_type == ORB_BOMB) {
        vfx_spawn_pop_text(x, y - 24.0f, "+BOMB", 0xFFE824, 1);
    } else if (val >= 14) {
        char buf[16];
        snprintf(buf, sizeof(buf), "+%dXP", val);
        vfx_spawn_pop_text(x + 12.0f, y - 16.0f, buf, 0x00E5FF, 0);
    }
}

/* #19 夸张街机受击特效：6帧强顿挫 + 三层爆裂环 + 8道放射裂击光刺 + 26颗飞溅碎片 + 14px脉动红警框 */
void vfx_on_player_damage(float x, float y, int from_pipe)
{
    int i;
    g_damage_edge = 0.50f;
    vfx_trigger_hitstop(0.105f);

    /* 三层交错猩红/亮金/纯白强冲击波 */
    spawn_ring_ex(VFX_RING_SHOCK, x, y, 10.0f, 170.0f, 5.0f, 0.42f, 0.0f, 0xFF1F5A, 0xFFFFFF);
    spawn_ring_ex(VFX_RING_SHOCK, x, y,  6.0f, 118.0f, 4.0f, 0.34f, 0.0f, 0xFFE824, 0xFFFFFF);
    spawn_ring_ex(VFX_RING_SHOCK, x, y,  4.0f,  72.0f, 3.0f, 0.24f, 0.0f, 0xFFFFFF, 0xFF1F5A);

    /* 命中点巨大猩红斜 X 爆裂斩 */
    {
        VfxSlash *sl = alloc_slash();
        if (sl) {
            sl->kind = SL_CROSS;
            sl->x = x; sl->y = y;
            sl->len = 44.0f;
            sl->life = sl->max_life = 0.26f;
            sl->color = 0xFF1F5A;
            sl->color2 = 0xFFFFFF;
        }
    }

    /* 8 道高对比放射裂击冲击刺 */
    for (i = 0; i < 8; i++) {
        VfxSlash *sl = alloc_slash();
        if (!sl) break;
        sl->kind = SL_RAY;
        sl->x = x; sl->y = y;
        sl->ang = (2.0f * PI_F * (float)i) / 8.0f + (game_rand01() - 0.5f) * 0.22f;
        sl->len = 135.0f + game_rand01() * 145.0f;
        sl->life = sl->max_life = 0.24f;
        sl->color = (i % 2 == 0) ? 0xFF1F5A : 0xFFE824;
        sl->color2 = 0xFFFFFF;
    }

    /* 26 颗夸张飞溅眩晕星 + 菱形碎裂片 */
    for (i = 0; i < 26; i++) {
        float a = game_rand01() * 6.2832f;
        float spd = 110.0f + game_rand01() * 260.0f;
        int kind = (i % 3 == 0) ? VFX_PT_DIZZY : ((i % 3 == 1) ? VFX_PT_DIAMOND : VFX_PT_STAR);
        int col  = (i % 3 == 0) ? 0xFFE824 : ((i % 3 == 1) ? 0xFF1F5A : 0xFFFFFF);
        spawn_part_ex(kind, x, y, (float)cos(a) * spd, (float)sin(a) * spd - 55.0f,
                      0.48f + game_rand01() * 0.28f,
                      3.0f + game_rand01() * 3.0f, 260.0f, 0.94f, col, 0xFFFFFF);
    }

    vfx_spawn_pop_text(x, y - 34.0f, from_pipe ? "BONK!!" : "-1 HP!", 0xFF1F5A, 1);
    vfx_spawn_pop_text(x + 24.0f, y - 12.0f, "OUCH!", 0xFFE824, 0);
}

/* #20 P3R × 东方斜切 Cut-in 速度线与玻璃光斑 */
void vfx_on_cutin(int is_boss_spell)
{
    int i;
    int col = is_boss_spell ? 0xFF1F5A : 0x00E5FF;
    int col2 = is_boss_spell ? 0xFFE824 : 0xFFFFFF;
    for (i = 0; i < 10; i++) {
        VfxSlash *sl = alloc_slash();
        if (!sl) break;
        sl->kind = SL_CUTIN;
        sl->x = (float)WIN_W + 40.0f + (float)(i * 38);
        sl->y = 35.0f + (float)(i * 44) + (game_rand01() - 0.5f) * 20.0f;
        sl->len = 85.0f + game_rand01() * 90.0f;
        sl->life = sl->max_life = 0.34f + game_rand01() * 0.12f;
        sl->color = (i % 3 == 0) ? col2 : col;
        sl->color2 = 0xFFFFFF;
    }
}

/* #21 奶龙符卡三层星环超新星 + 12 道放射光柱 */
void vfx_on_bomb_supernova(float x, float y)
{
    int i;
    vfx_trigger_hitstop(0.045f);
    vfx_on_cutin(0);
    spawn_ring_ex(VFX_RING_SUPERNOVA, x, y, 10.0f, 520.0f, 8.0f, 0.54f, 0.0f, 0x00E5FF, 0xFFFFFF);
    spawn_ring_ex(VFX_RING_SUPERNOVA, x, y,  4.0f, 410.0f, 5.0f, 0.46f, 0.4f, 0xFFE824, 0xFFFFFF);
    spawn_ring_ex(VFX_RING_SUPERNOVA, x, y,  2.0f, 290.0f, 3.0f, 0.38f, 0.8f, 0xFF1F5A, 0xFFFFFF);
    for (i = 0; i < 12; i++) {
        VfxSlash *sl = alloc_slash();
        if (!sl) break;
        sl->kind = SL_RAY;
        sl->x = x; sl->y = y;
        sl->ang = (2.0f * PI_F * (float)i) / 12.0f;
        sl->len = 460.0f;
        sl->life = sl->max_life = 0.34f;
        sl->color = (i % 2 == 0) ? 0x00E5FF : 0xFFE824;
        sl->color2 = 0xFFFFFF;
    }
}

/* #21 消弹化作金青星星飞向奶龙 */
void vfx_on_bullet_cancel(float x, float y, int color, int to_player)
{
    if (to_player) {
        VfxPart *p = alloc_part();
        float a = game_rand01() * 6.2832f;
        p->kind     = VFX_PT_CANCEL_STAR;
        p->x        = x;
        p->y        = y;
        p->vx       = (float)cos(a) * 110.0f;
        p->vy       = (float)sin(a) * 110.0f;
        p->life     = 0.85f;
        p->max_life = 0.85f;
        p->size     = 3.0f;
        p->color    = (game_rand_int(0, 1) == 0) ? 0xFFE824 : 0x00E5FF;
        p->color2   = 0xFFFFFF;
    } else {
        int k;
        for (k = 0; k < 2; k++) {
            float a = game_rand01() * 6.2832f;
            float s = 45.0f + game_rand01() * 80.0f;
            spawn_part_ex(VFX_PT_STAR, x, y, (float)cos(a) * s, (float)sin(a) * s,
                          0.26f, 2.0f, 30.0f, 0.92f, color, 0xFFFFFF);
        }
    }
}

/* #22 Boss 蓄力向中心吸入 16 颗汇聚光粒 */
void vfx_on_boss_charge(float x, float y, int color)
{
    int i;
    spawn_ring_ex(VFX_RING_ABSORB, x, y, 76.0f, 14.0f, 2.0f, 0.34f, 0.0f, color, 0xFFFFFF);
    for (i = 0; i < 16; i++) {
        float a = (2.0f * PI_F * (float)i) / 16.0f + game_rand01() * 0.2f;
        float dist = 56.0f + game_rand01() * 34.0f;
        VfxPart *p = alloc_part();
        p->kind     = VFX_PT_CHARGE;
        p->x        = x + (float)cos(a) * dist;
        p->y        = y + (float)sin(a) * dist;
        p->tx       = x;
        p->ty       = y;
        p->life     = 0.36f;
        p->max_life = 0.36f;
        p->size     = 3.0f;
        p->color    = (i % 2 == 0) ? color : 0xFFFFFF;
        p->color2   = 0xFFFFFF;
    }
}

/* #25 升级通天金青光柱 */
void vfx_on_levelup_pillar(float x)
{
    g_levelup_pillar   = 0.55f;
    g_levelup_pillar_x = x;
    vfx_spawn_pop_text(x, game.bird.y - 34.0f, "LEVEL UP!", 0xFFE824, 1);
}

/* ======================================================================
   分层像素渲染（严格保证敌弹永远在最清晰的顶层）
   ====================================================================== */

/* 层 1：背景氛围（#23 星空呼吸闪烁 + 流星、#24 钟楼水面青光波纹） */
void vfx_draw_ambient_bg(Canvas *c, int sx, int sy)
{
    static const int star_x[16] = {
        36, 74, 128, 172, 218, 264, 310, 422,
        52, 108, 160, 238, 294, 444, 194, 344
    };
    static const int star_y[16] = {
        28, 66, 42, 84, 34, 62, 48, 36,
        122, 146, 118, 132, 104, 116, 178, 168
    };
    int i;

    /* #23 呼吸闪烁像素星光 */
    for (i = 0; i < 16; i++) {
        float ph = (float)sin((double)(g_vfx_time * (2.2f + (float)(i % 4) * 0.6f) + (float)i * 1.7f));
        int x = star_x[i] + sx;
        int y = star_y[i] + sy;
        if (ph > 0.55f) {
            canvas_blend(c, x, y, 0xFFFFFFFFu);
            canvas_blend(c, x - 1, y, 0xAA00E5FFu);
            canvas_blend(c, x + 1, y, 0xAA00E5FFu);
            canvas_blend(c, x, y - 1, 0xAA00E5FFu);
            canvas_blend(c, x, y + 1, 0xAA00E5FFu);
        } else if (ph > 0.0f) {
            canvas_blend(c, x, y, 0xAAD6F4FFu);
        }
    }

    /* #23 1px 锐利斜向流星 */
    for (i = 0; i < VFX_METEOR_MAX; i++) {
        VfxMeteor *m = &g_meteors[i];
        float prog, mag, ux, uy;
        int alpha, x0, y0, x1, y1;
        if (!m->active) continue;
        prog  = m->life / m->max_life;
        alpha = (int)(220.0f * prog);
        mag   = (float)sqrt((double)(m->vx * m->vx + m->vy * m->vy));
        if (mag < 1.0f) continue;
        ux = m->vx / mag;
        uy = m->vy / mag;
        x0 = (int)m->x + sx;
        y0 = (int)m->y + sy;
        x1 = (int)(m->x - ux * m->len) + sx;
        y1 = (int)(m->y - uy * m->len) + sy;
        draw_px_seg(c, x0, y0, x1, y1, 1, col_rgba(0x00E5FF, alpha * 2 / 3));
        draw_px_seg(c, x0, y0, (x0 + x1) / 2, (y0 + y1) / 2, 1, col_rgba(0xFFFFFF, alpha));
        canvas_fill_rect(c, x0 - 1, y0 - 1, 2, 2, col_rgba(0xFFFFFF, alpha));
    }

    /* #24 钟楼水面青光波纹（y = 532..602 水面倒影带） */
    for (i = 0; i < 18; i++) {
        int ry = 534 + (i * 4) % 68 + sy;
        float wave = (float)sin((double)(g_vfx_time * 3.2f + (float)i * 1.35f));
        if (wave > 0.15f) {
            int rx = ((i * 59 + (int)(g_vfx_time * 18.0f)) % (WIN_W - 24)) + 8 + sx;
            int rw = 6 + (int)(wave * 14.0f);
            int a  = (int)(wave * 115.0f);
            canvas_fill_rect(c, rx, ry, rw, 1, col_rgba(0x00E5FF, a));
            if (wave > 0.72f)
                canvas_fill_rect(c, rx + rw / 3, ry, rw / 3, 1, col_rgba(0xFFFFFF, a));
        }
    }
}

/* 层 2：柱口亮青扫描边（画在柱子之上、地面之下） */
void vfx_draw_pipe_scans(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < VFX_SLASH_MAX; i++) {
        VfxSlash *sl = &g_slashes[i];
        float prog;
        int a, x0, x1, y_top, y_bot;
        if (!sl->active || sl->kind != SL_PIPE_SCAN) continue;
        prog  = sl->life / sl->max_life;
        a     = (int)(230.0f * prog);
        x0    = (int)sl->x + sx;
        x1    = (int)sl->x2 + sx;
        y_top = (int)sl->y + sy;
        y_bot = (int)sl->y2 + sy;
        canvas_fill_rect(c, x0 - 2, y_top - 4, (x1 - x0) + 4, 3, col_rgba(sl->color, a));
        canvas_fill_rect(c, x0, y_top - 2, (x1 - x0), 1, col_rgba(0xFFFFFF, a));
        canvas_fill_rect(c, x0 - 2, y_bot + 1, (x1 - x0) + 4, 3, col_rgba(sl->color, a));
        canvas_fill_rect(c, x0, y_bot + 2, (x1 - x0), 1, col_rgba(0xFFFFFF, a));
    }
}

/* 层 3：角色下方特效（残影、拖尾、气浪、狂热火苗、Bomb 光柱/星环、升级光柱） */
void vfx_draw_under(Canvas *c, int sx, int sy)
{
    int i;

    /* #25 升级通天光柱 */
    if (g_levelup_pillar > 0.0f) {
        float prog = g_levelup_pillar / 0.55f;
        int w = (int)(44.0f * prog);
        int cx = (int)g_levelup_pillar_x + sx;
        if (w >= 2) {
            canvas_fill_rect(c, cx - w / 2, 0, w, SKY_H, col_rgba(0x00E5FF, (int)(120.0f * prog)));
            if (w >= 6)
                canvas_fill_rect(c, cx - w / 4, 0, w / 2, SKY_H, col_rgba(0xFFE824, (int)(165.0f * prog)));
            if (w >= 10)
                canvas_fill_rect(c, cx - 2, 0, 4, SKY_H, col_rgba(0xFFFFFF, (int)(220.0f * prog)));
        }
    }

    /* #21 Bomb 12 道放射光柱 */
    for (i = 0; i < VFX_SLASH_MAX; i++) {
        VfxSlash *sl = &g_slashes[i];
        float prog;
        int a, x0, y0, x1, y1;
        if (!sl->active || sl->kind != SL_RAY) continue;
        prog = sl->life / sl->max_life;
        a = (int)(175.0f * prog);
        x0 = (int)sl->x + sx;
        y0 = (int)sl->y + sy;
        x1 = x0 + (int)((float)cos(sl->ang) * sl->len);
        y1 = y0 + (int)((float)sin(sl->ang) * sl->len);
        draw_px_seg(c, x0, y0, x1, y1, (prog > 0.5f) ? 4 : 2, col_rgba(sl->color, a));
        draw_px_seg(c, x0, y0, x1, y1, 1, col_rgba(0xFFFFFF, a));
    }

    /* #1 扇翅气浪、#17 烟圈、#21 超新星环 */
    for (i = 0; i < VFX_RING_MAX; i++) {
        VfxRing *rg = &g_rings[i];
        float t, r;
        int a, cx, cy;
        if (!rg->active) continue;
        if (rg->kind != VFX_RING_FLAP && rg->kind != VFX_RING_SMOKE &&
            rg->kind != VFX_RING_SUPERNOVA && rg->kind != VFX_RING_ABSORB)
            continue;
        t  = 1.0f - rg->life / rg->max_life;
        /* ease-out */
        r  = rg->r0 + (rg->r1 - rg->r0) * (1.0f - (1.0f - t) * (1.0f - t));
        a  = (int)(220.0f * (1.0f - t));
        cx = (int)rg->x + sx;
        cy = (int)rg->y + sy;

        if (rg->kind == VFX_RING_FLAP) {
            /* 横向像素半月气浪 */
            int rw = (int)r;
            int rh = (int)(r * 0.34f);
            int dx;
            if (rw < 4) rw = 4;
            if (rh < 2) rh = 2;
            for (dx = -rw; dx <= rw; dx++) {
                float u = (float)dx / (float)rw;
                int dy = (int)((1.0f - u * u) * (float)rh);
                canvas_fill_rect(c, cx + dx, cy + dy, 1, 2, col_rgba(rg->color, a));
                if (t < 0.5f)
                    canvas_blend(c, cx + dx, cy + dy - 1, col_rgba(0xFFFFFF, a));
            }
        } else if (rg->kind == VFX_RING_SMOKE) {
            /* 复古点状像素烟圈 */
            int k, dots = 12;
            for (k = 0; k < dots; k++) {
                float ang = (2.0f * PI_F * (float)k) / (float)dots + t * 0.6f;
                int px = cx + (int)((float)cos(ang) * r);
                int py = cy + (int)((float)sin(ang) * r);
                draw_px_dot(c, px, py, (t < 0.4f) ? 3 : 2, col_rgba(rg->color, a));
            }
        } else {
            draw_px_ring_crisp(c, cx, cy, (int)r, (int)rg->thick, col_rgba(rg->color, a));
            if (rg->kind == VFX_RING_SUPERNOVA && r > 12.0f)
                draw_px_ring_crisp(c, cx, cy, (int)r - 4, 2, col_rgba(0xFFFFFF, a));
        }
    }

    /* #7 / #18 弹道与磁吸流光尾迹 */
    for (i = 0; i < VFX_TRAIL_MAX; i++) {
        VfxTrail *tr = &g_trails[i];
        float prog;
        int sz, a;
        if (!tr->active) continue;
        prog = tr->life / tr->max_life;
        sz   = (int)(tr->r * (0.4f + 0.9f * prog));
        if (sz < 2) sz = 2;
        a    = (int)(170.0f * prog);
        draw_px_dot(c, (int)tr->x + sx, (int)tr->y + sy, sz, col_rgba(tr->color, a));
    }

    /* #2 符卡余威/时停专属半透明渐隐残影（默认无拖影，真透明不生硬） */
    for (i = 0; i < VFX_GHOST_MAX; i++) {
        VfxGhost *gh = &g_ghosts[i];
        const Sprite *sp;
        float prog, ca, sa, ex, ey;
        int alpha, bx0, bx1, by0, by1, x, y;
        uint32_t gcol;
        if (!gh->active) continue;
        prog  = gh->life / gh->max_life;
        alpha = (int)(115.0f * prog);
        if (alpha <= 4) continue;
        sp = asset(ASSET_BIRD0 + gh->skin);
        if (sp == NULL || sp->bgra == NULL) continue;
        gcol = col_rgba(gh->color, alpha);
        ca = (float)cos(gh->angle);
        sa = (float)sin(gh->angle);
        ex = (float)sp->w * 0.5f;
        ey = (float)sp->h * 0.5f;
        bx0 = (int)(gh->x + (float)sx - (fabsf(ca) * ex + fabsf(sa) * ey));
        bx1 = (int)(gh->x + (float)sx + (fabsf(ca) * ex + fabsf(sa) * ey)) + 1;
        by0 = (int)(gh->y + (float)sy - (fabsf(sa) * ex + fabsf(ca) * ey));
        by1 = (int)(gh->y + (float)sy + (fabsf(sa) * ex + fabsf(ca) * ey)) + 1;
        if (bx0 < 0) bx0 = 0;
        if (by0 < 0) by0 = 0;
        if (bx1 > c->w) bx1 = c->w;
        if (by1 > c->h) by1 = c->h;
        for (y = by0; y < by1; y++) {
            for (x = bx0; x < bx1; x++) {
                float dx = (float)x + 0.5f - (gh->x + (float)sx);
                float dy = (float)y + 0.5f - (gh->y + (float)sy);
                int ix = (int)( dx * ca + dy * sa + ex);
                int iy = (int)(-dx * sa + dy * ca + ey);
                if (ix >= 0 && iy >= 0 && ix < sp->w && iy < sp->h) {
                    const uint8_t *p = sp->bgra + ((long)iy * sp->w + ix) * 4;
                    if (p[3] >= 128)
                        canvas_blend(c, x, y, gcol);
                }
            }
        }
    }

    /* #12 狂热连擦火焰与 #1 羽毛尘粒 */
    for (i = 0; i < VFX_PART_MAX; i++) {
        VfxPart *p = &g_parts[i];
        float prog;
        int a, px, py;
        if (!p->active) continue;
        if (p->kind != VFX_PT_FEATHER && p->kind != VFX_PT_FLAME) continue;
        prog = p->life / p->max_life;
        a    = (int)(230.0f * prog);
        px   = (int)p->x + sx;
        py   = (int)p->y + sy;
        if (p->kind == VFX_PT_FLAME) {
            draw_px_diamond(c, px, py, (prog > 0.45f) ? 3 : 2, col_rgba(p->color, a));
            canvas_blend(c, px, py, col_rgba(0xFFFFFF, a));
        } else {
            canvas_fill_rect(c, px - 2, py, 4, 2, col_rgba(p->color, a));
            canvas_blend(c, px, py - 1, col_rgba(0xFFFFFF, a));
        }
    }
}

/* 层 4：#10 5 段高频分叉像素雷链（替代原来的简单折线） */
static void draw_jagged_bolt(Canvas *c, int x0, int y0, int x1, int y1,
                             int segs, int jitter, int seed, int thick,
                             uint32_t outer, uint32_t core)
{
    int k, px = x0, py = y0;
    unsigned int st = (unsigned int)(seed * 1103515245 + (int)(g_vfx_time * 48.0f) * 12345);
    for (k = 1; k <= segs; k++) {
        int nx = x0 + (x1 - x0) * k / segs;
        int ny = y0 + (y1 - y0) * k / segs;
        if (k < segs) {
            int jx, jy;
            st = st * 1664525u + 1013904223u;
            jx = (int)((st >> 16) % (unsigned int)(jitter * 2 + 1)) - jitter;
            st = st * 1664525u + 1013904223u;
            jy = (int)((st >> 16) % (unsigned int)(jitter + 1)) - jitter / 2;
            nx += jx;
            ny += jy;
        }
        draw_px_seg(c, px, py, nx, ny, thick, outer);
        if (core != 0u)
            draw_px_seg(c, px, py, nx, ny, 1, core);
        px = nx;
        py = ny;
    }
}

void vfx_draw_bolts(Canvas *c, int sx, int sy)
{
    int i;
    for (i = 0; i < VFX_ARC_MAX; i++) {
        VfxArc *arc = &g_arcs[i];
        float prog;
        int a, x0, y0, x1, y1;
        if (!arc->active || arc->kind != ARC_LIGHTNING) continue;
        prog = arc->life / arc->max_life;
        a    = (int)(255.0f * prog);
        x0   = (int)arc->x0 + sx; y0 = (int)arc->y0 + sy;
        x1   = (int)arc->x1 + sx; y1 = (int)arc->y1 + sy;

        /* 5 段主雷链 */
        draw_jagged_bolt(c, x0, y0, x1, y1, 5, 18, arc->seed, 5,
                         col_rgba(0x00E5FF, a), col_rgba(0xFFFFFF, a));
        /* 2 条细小分叉电弧 */
        {
            int mx = (x0 + x1) / 2;
            int my = (y0 + y1) / 2;
            draw_jagged_bolt(c, mx, my, mx - 38, my + 48, 3, 10, arc->seed + 77, 2,
                             col_rgba(0x00E5FF, a * 3 / 4), col_rgba(0xFFFFFF, a / 2));
            draw_jagged_bolt(c, mx, my - 22, mx + 36, my + 32, 3, 10, arc->seed + 131, 2,
                             col_rgba(0xFFE824, a * 2 / 3), 0u);
        }
        /* 落点电击爆花 */
        draw_px_star4(c, x1, y1, (int)(16.0f * prog) + 4,
                      col_rgba(0x00E5FF, a), col_rgba(0xFFFFFF, a));
    }
}

/* 层 5：中层特效（画在角色之上、敌方弹幕之下，绝不挡敌弹！） */
void vfx_draw_mid(Canvas *c, int sx, int sy)
{
    int i;

    /* #11 擦弹电弧连线 */
    for (i = 0; i < VFX_ARC_MAX; i++) {
        VfxArc *arc = &g_arcs[i];
        float prog;
        int a;
        if (!arc->active || arc->kind != ARC_GRAZE) continue;
        prog = arc->life / arc->max_life;
        a    = (int)(255.0f * prog);
        draw_jagged_bolt(c, (int)arc->x0 + sx, (int)arc->y0 + sy,
                         (int)arc->x1 + sx, (int)arc->y1 + sy,
                         3, 7, arc->seed, 2,
                         col_rgba(arc->color, a), col_rgba(0xFFFFFF, a));
    }

    /* #5/#8/#13/#14/#17 冲击环、时停时钟刻度环、月牙风刃斩 */
    for (i = 0; i < VFX_RING_MAX; i++) {
        VfxRing *rg = &g_rings[i];
        float t, r;
        int a, cx, cy;
        if (!rg->active) continue;
        if (rg->kind != VFX_RING_SHOCK && rg->kind != VFX_RING_CLOCK &&
            rg->kind != VFX_RING_CRESCENT)
            continue;
        t  = 1.0f - rg->life / rg->max_life;
        r  = rg->r0 + (rg->r1 - rg->r0) * (1.0f - (1.0f - t) * (1.0f - t));
        a  = (int)(235.0f * (1.0f - t));
        cx = (int)rg->x + sx;
        cy = (int)rg->y + sy;

        if (rg->kind == VFX_RING_CLOCK) {
            /* #13 时停时钟刻度环（外圈 + 12 刻度线） */
            int k;
            draw_px_ring_crisp(c, cx, cy, (int)r, 2, col_rgba(rg->color, a));
            if (r > 18.0f)
                draw_px_ring_crisp(c, cx, cy, (int)(r * 0.82f), 1, col_rgba(0xFFFFFF, a * 2 / 3));
            for (k = 0; k < 12; k++) {
                float ang = rg->rot + (2.0f * PI_F * (float)k) / 12.0f;
                float r_in = r * ((k % 3 == 0) ? 0.72f : 0.85f);
                draw_px_seg(c, cx + (int)((float)cos(ang) * r_in),
                            cy + (int)((float)sin(ang) * r_in),
                            cx + (int)((float)cos(ang) * r),
                            cy + (int)((float)sin(ang) * r),
                            (k % 3 == 0) ? 2 : 1, col_rgba(0xFFFFFF, a));
            }
        } else if (rg->kind == VFX_RING_CRESCENT) {
            /* #14 振翅月牙风刃斩 */
            int k, steps = 28;
            for (k = 0; k <= steps; k++) {
                float u = (float)k / (float)steps;
                float ang = -1.25f + 2.50f * u;
                float thick_k = (1.0f - fabsf(u - 0.5f) * 2.0f) * 6.0f + 1.0f;
                int px = cx + (int)((float)cos(ang) * r);
                int py = cy + (int)((float)sin(ang) * r);
                draw_px_dot(c, px, py, (int)thick_k + 1, col_rgba(rg->color, a));
                draw_px_dot(c, px + 1, py, (int)(thick_k * 0.5f) + 1, col_rgba(0xFFFFFF, a));
            }
        } else {
            draw_px_ring_crisp(c, cx, cy, (int)r, (int)rg->thick, col_rgba(rg->color, a));
            if (r > 6.0f)
                draw_px_ring_crisp(c, cx, cy, (int)r - 2, 1, col_rgba(0xFFFFFF, a));
        }
    }

    /* #4 速度线、#6 枪口星芒、#9/#15 斜 X 斩击 */
    for (i = 0; i < VFX_SLASH_MAX; i++) {
        VfxSlash *sl = &g_slashes[i];
        float prog;
        int a, cx, cy;
        if (!sl->active) continue;
        if (sl->kind != SL_CROSS && sl->kind != SL_MUZZLE && sl->kind != SL_SPEED)
            continue;
        prog = sl->life / sl->max_life;
        a    = (int)(255.0f * prog);
        cx   = (int)sl->x + sx;
        cy   = (int)sl->y + sy;

        if (sl->kind == SL_MUZZLE) {
            int arm = (int)(sl->len * (0.6f + 0.5f * prog));
            draw_px_star4(c, cx, cy, arm, col_rgba(sl->color, a), col_rgba(0xFFFFFF, a));
            /* 对角短芒 */
            draw_px_seg(c, cx - arm / 2, cy - arm / 2, cx + arm / 2, cy + arm / 2,
                        1, col_rgba(0xFFFFFF, a));
            draw_px_seg(c, cx - arm / 2, cy + arm / 2, cx + arm / 2, cy - arm / 2,
                        1, col_rgba(0xFFFFFF, a));
        } else if (sl->kind == SL_CROSS) {
            int l = (int)(sl->len * (0.5f + 0.7f * prog));
            draw_px_seg(c, cx - l, cy - l, cx + l, cy + l, 3, col_rgba(sl->color, a));
            draw_px_seg(c, cx - l, cy + l, cx + l, cy - l, 3, col_rgba(sl->color, a));
            draw_px_seg(c, cx - l, cy - l, cx + l, cy + l, 1, col_rgba(0xFFFFFF, a));
            draw_px_seg(c, cx - l, cy + l, cx + l, cy - l, 1, col_rgba(0xFFFFFF, a));
        } else if (sl->kind == SL_SPEED) {
            int l = (int)sl->len;
            canvas_fill_rect(c, cx - l, cy, l, 2, col_rgba(sl->color, a));
            canvas_fill_rect(c, cx - l / 2, cy, l / 2, 1, col_rgba(0xFFFFFF, a));
        }
    }

    /* 中层粒子：点、十字星、菱形碎片、消弹飞星、Boss 蓄力粒、冰晶、眩晕星 */
    for (i = 0; i < VFX_PART_MAX; i++) {
        VfxPart *p = &g_parts[i];
        float prog;
        int a, px, py, sz;
        if (!p->active) continue;
        if (p->kind == VFX_PT_FEATHER || p->kind == VFX_PT_FLAME) continue;
        prog = p->life / p->max_life;
        a    = (int)(255.0f * (prog > 0.25f ? 1.0f : prog * 4.0f));
        px   = (int)p->x + sx;
        py   = (int)p->y + sy;
        sz   = (int)(p->size + 0.5f);
        if (sz < 2) sz = 2;

        if (p->kind == VFX_PT_STAR || p->kind == VFX_PT_CANCEL_STAR ||
            p->kind == VFX_PT_ICE  || p->kind == VFX_PT_DIZZY) {
            int arm = (p->kind == VFX_PT_CANCEL_STAR) ? 4 : (sz + 1);
            draw_px_star4(c, px, py, arm, col_rgba(p->color, a), col_rgba(0xFFFFFF, a));
        } else if (p->kind == VFX_PT_DIAMOND) {
            draw_px_diamond(c, px, py, sz, col_rgba(p->color, a));
            canvas_blend(c, px, py, col_rgba(0xFFFFFF, a));
        } else if (p->kind == VFX_PT_CHARGE) {
            draw_px_dot(c, px, py, 4, col_rgba(p->color, a));
            draw_px_dot(c, px, py, 2, col_rgba(0xFFFFFF, a));
        } else {
            draw_px_dot(c, px, py, sz, col_rgba(p->color, a));
        }
    }
}

/* 层 6：顶层特效（画在敌方弹幕之上：#20 斜切 Cut-in、#16 漂浮数字、#19 6px 边缘红框） */
void vfx_draw_over(Canvas *c, int sx, int sy)
{
    int i;
    (void)sx; (void)sy;

    /* #20 P3R × 东方斜切速度线与玻璃光斑 */
    for (i = 0; i < VFX_SLASH_MAX; i++) {
        VfxSlash *sl = &g_slashes[i];
        float prog;
        int a, x0, y0, x1, y1;
        if (!sl->active || sl->kind != SL_CUTIN) continue;
        prog = sl->life / sl->max_life;
        a    = (int)(210.0f * prog);
        x0   = (int)sl->x;
        y0   = (int)sl->y;
        x1   = x0 - (int)sl->len;
        y1   = y0 + (int)(sl->len * 0.27f);
        draw_px_seg(c, x0, y0, x1, y1, 3, col_rgba(sl->color, a));
        draw_px_seg(c, x0, y0, (x0 + x1) / 2, (y0 + y1) / 2, 1, col_rgba(0xFFFFFF, a));
        /* 斜角小玻璃光斑 */
        draw_px_diamond(c, x1, y1, 4, col_rgba(0xFFFFFF, a));
    }

    /* #16 像素漂浮数字与爽感提示字 */
    for (i = 0; i < VFX_TEXT_MAX; i++) {
        VfxPopText *t = &g_texts[i];
        float prog;
        int a, sc;
        if (!t->active) continue;
        prog = t->life / t->max_life;
        a    = (int)(255.0f * (prog > 0.3f ? 1.0f : prog / 0.3f));
        sc   = t->big ? 2 : 1;
        draw_pop_5x7(c, t->text, (int)t->x, (int)t->y, sc,
                     col_rgba(t->color, a), col_rgba(0x030A1E, a));
    }

    /* #19 夸张受击边缘红警框 + 四角警示斜条 + 瞬间高能闪边（绝不糊住中心弹幕！） */
    if (g_damage_edge > 0.0f) {
        float prog = g_damage_edge / 0.50f;
        float pulse = 0.72f + 0.28f * (float)sin((double)(g_vfx_time * 48.0f));
        int a = (int)(245.0f * prog * pulse);
        int t = 6 + (int)(10.0f * prog);
        int csz = 34;
        uint32_t red  = col_rgba(0xFF1F5A, a);
        uint32_t gold = col_rgba(0xFFE824, a);
        uint32_t rim  = col_rgba(0xFFFFFF, (int)(220.0f * prog));

        /* 外圈粗红脉冲框 */
        canvas_fill_rect(c, 0, 0, WIN_W, t, red);
        canvas_fill_rect(c, 0, WIN_H - t, WIN_W, t, red);
        canvas_fill_rect(c, 0, t, t, WIN_H - t * 2, red);
        canvas_fill_rect(c, WIN_W - t, t, t, WIN_H - t * 2, red);
        /* 内圈亮白高光边 */
        canvas_fill_rect(c, t, t, WIN_W - t * 2, 2, rim);
        canvas_fill_rect(c, t, WIN_H - t - 2, WIN_W - t * 2, 2, rim);
        canvas_fill_rect(c, t, t, 2, WIN_H - t * 2, rim);
        canvas_fill_rect(c, WIN_W - t - 2, t, 2, WIN_H - t * 2, rim);

        /* 四角街机 DANGER 金黄大括弧 */
        canvas_fill_rect(c, t + 4, t + 4, csz, 4, gold);
        canvas_fill_rect(c, t + 4, t + 4, 4, csz, gold);
        canvas_fill_rect(c, WIN_W - t - 4 - csz, t + 4, csz, 4, gold);
        canvas_fill_rect(c, WIN_W - t - 8, t + 4, 4, csz, gold);
        canvas_fill_rect(c, t + 4, WIN_H - t - 8, csz, 4, gold);
        canvas_fill_rect(c, t + 4, WIN_H - t - 4 - csz, 4, csz, gold);
        canvas_fill_rect(c, WIN_W - t - 4 - csz, WIN_H - t - 8, csz, 4, gold);
        canvas_fill_rect(c, WIN_W - t - 8, WIN_H - t - 4 - csz, 4, csz, gold);

        /* 受击最开始的 0.10 秒额外叠加一圈极短浅红冲击光晕，打击感爆炸 */
        if (g_damage_edge > 0.40f) {
            int fa = (int)((g_damage_edge - 0.40f) / 0.10f * 72.0f);
            canvas_fill_rect(c, t + 2, t + 2, WIN_W - (t + 2) * 2, WIN_H - (t + 2) * 2,
                             col_rgba(0xFF1F5A, fa));
        }
    }
}

/* #25 选卡界面当前高亮卡边框游走像素流光点 */
void vfx_draw_card_sparkle(Canvas *c, int rx, int ry, int rw, int rh, int skew_x)
{
    int k;
    float perim = (float)(2 * (rw + rh));
    for (k = 0; k < 2; k++) {
        float d = (float)fmod((double)(g_vfx_time * 320.0f + (float)k * perim * 0.5f),
                              (double)perim);
        int px, py;
        if (d < (float)rw) {
            px = rx + skew_x + (int)d;
            py = ry;
        } else if (d < (float)(rw + rh)) {
            float u = (d - (float)rw) / (float)rh;
            px = rx + rw + (int)((float)skew_x * (1.0f - u));
            py = ry + (int)(u * (float)rh);
        } else if (d < (float)(2 * rw + rh)) {
            float u = d - (float)(rw + rh);
            px = rx + rw - (int)u;
            py = ry + rh;
        } else {
            float u = (d - (float)(2 * rw + rh)) / (float)rh;
            px = rx + (int)((float)skew_x * u);
            py = ry + rh - (int)(u * (float)rh);
        }
        draw_px_star4(c, px, py, 5, 0xFF00E5FFu, 0xFFFFFFFFu);
    }
}
