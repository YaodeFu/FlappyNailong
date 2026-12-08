/* ======================================================================
   东方弹幕系统：256 发定长弹幕池、5 种弹幕发射器、双圆判定核/擦弹、
   时停减速/局部冻结、消弹转核弹联动。
   ====================================================================== */

#include "fb.h"
#include "vfx.h"
#include "sfx.h"

#include <math.h>
#include <string.h>

#define PI_F 3.14159265f

void danmaku_reset_all(void)
{
    memset(game.ebullets, 0, sizeof(game.ebullets));
}

void danmaku_spawn(float x, float y, float vx, float vy,
                   float ax, float ay, float spin_rate,
                   float r, int color, int style)
{
    int i;
    for (i = 0; i < EBULLET_MAX; i++) {
        if (!game.ebullets[i].active) {
            EBullet *eb = &game.ebullets[i];
            eb->active    = 1;
            eb->x         = x;
            eb->y         = y;
            eb->vx        = vx;
            eb->vy        = vy;
            eb->ax        = ax;
            eb->ay        = ay;
            eb->spin_rate = spin_rate;
            eb->r         = r;
            eb->color     = color;
            eb->style     = style;
            eb->grazed    = 0;
            eb->freeze    = 0.0f;
            return;
        }
    }
}

/* 自机狙 / N 路对称扇形弹 */
void danmaku_fire_aimed(float x, float y, float speed, float spread_rad,
                        int count, float r, int color, int style)
{
    float base = (float)atan2((double)(game.bird.y - y),
                              (double)((float)BIRD_X - x));
    int i;
    if (count < 1) count = 1;
    for (i = 0; i < count; i++) {
        float off = ((float)i - (float)(count - 1) * 0.5f) * spread_rad;
        float a   = base + off;
        danmaku_spawn(x, y, (float)cos(a) * speed, (float)sin(a) * speed,
                      0.0f, 0.0f, 0.0f, r, color, style);
    }
}

/* 360 度圆环 / 弧线开花弹 */
void danmaku_fire_ring(float x, float y, float speed, int count,
                       float offset_rad, float spin_rate,
                       float r, int color, int style)
{
    int i;
    if (count < 1) count = 1;
    for (i = 0; i < count; i++) {
        float a = offset_rad + (2.0f * PI_F * (float)i) / (float)count;
        danmaku_spawn(x, y, (float)cos(a) * speed, (float)sin(a) * speed,
                      0.0f, 0.0f, spin_rate, r, color, style);
    }
}

static void on_bullet_cleared(float x, float y, int color, int give_score)
{
    vfx_on_bullet_cancel(x, y, color, give_score);
    if (give_score) {
        int add = (int)(5.0f * game.build.score_mult + 0.5f);
        if (add < 1) add = 1;
        game.score += add;
    }

    /* 超武「★绯红甜点核爆」：任意消弹每 5 颗发射追踪核弹 */
    if (game.build.evo_crimson) {
        game.crimson_acc++;
        if (game.crimson_acc >= 5) {
            int tid = enemy_find_highest_hp();
            float vx = 320.0f, vy = 0.0f;
            game.crimson_acc = 0;
            if (tid >= 0) {
                float a = (float)atan2((double)(game.enemies[tid].y - y),
                                       (double)(game.enemies[tid].x - x));
                vx = (float)cos(a) * 340.0f;
                vy = (float)sin(a) * 340.0f;
            }
            game_spawn_pbullet(x, y, vx, vy, 10.0f,
                               3.2f * game.build.dmg_mult * game.build.bomb_dmg_mult,
                               0xFF3864, PB_NUKE, 6.5f, 0, 0, 0, 0);
        }
    }
}

int danmaku_clear_radius(float cx, float cy, float radius, int give_score)
{
    int i, cleared = 0;
    float r2 = radius * radius;
    for (i = 0; i < EBULLET_MAX; i++) {
        EBullet *eb = &game.ebullets[i];
        float dx, dy;
        if (!eb->active) continue;
        dx = eb->x - cx;
        dy = eb->y - cy;
        if (dx * dx + dy * dy <= r2) {
            eb->active = 0;
            cleared++;
            on_bullet_cleared(eb->x, eb->y, eb->color, give_score);
        }
    }
    return cleared;
}

int danmaku_clear_all(int give_score)
{
    int i, cleared = 0;
    for (i = 0; i < EBULLET_MAX; i++) {
        EBullet *eb = &game.ebullets[i];
        if (!eb->active) continue;
        eb->active = 0;
        cleared++;
        on_bullet_cleared(eb->x, eb->y, eb->color, give_score);
    }
    return cleared;
}

void danmaku_freeze_radius(float cx, float cy, float radius, float sec)
{
    int i;
    float r2 = radius * radius;
    vfx_on_timestop_pulse(cx, cy);
    for (i = 0; i < EBULLET_MAX; i++) {
        EBullet *eb = &game.ebullets[i];
        float dx, dy;
        if (!eb->active) continue;
        dx = eb->x - cx;
        dy = eb->y - cy;
        if (dx * dx + dy * dy <= r2 && eb->freeze < sec)
            eb->freeze = sec;
    }
}

static void trigger_graze(EBullet *eb)
{
    int sc, xp_gain;
    float px = (float)BIRD_X;
    float py = game.bird.y;

    float mult_bonus = (game.bird.dark_hour_t > 0.0f) ? 2.0f : 1.0f;
    eb->grazed = 1;
    game.graze_total++;

    sc = (int)(12.0f * game.build.graze_mult * game.build.score_mult * mult_bonus + 0.5f);
    if (sc < 5) sc = 5;
    game.score += sc;

    xp_gain = (int)(1.8f * game.build.graze_mult * mult_bonus + 0.5f);
    if (xp_gain < 1) xp_gain = 1;
    game_add_xp(xp_gain);
    game_add_bomb_charge((game.bird.dark_hour_t > 0.0f) ? 4 : 2);

    /* 薄荷青奶龙原生攻击特色：每次擦弹直接回射 1 枚青芒追踪星弹！ */
    if (game.skin == 1) {
        game_spawn_pbullet(px + 14.0f, py, 440.0f, (game_rand01() - 0.5f) * 110.0f,
                           6.0f, 1.25f * game.build.dmg_mult, 0x28F5A8, PB_STAR,
                           5.5f, 0, 0, 0, 0);
    }

    /* #11 擦弹亮青电弧连线 + 电火花 + 浮字 + 东方清脆电音 */
    vfx_on_graze(px, py, eb->x, eb->y, game.bird.fever_stacks);
    sfx_play(SFX_GRAZE);

    /* 狂热连擦：叠加临时射速 */
    if (game.build.fever_max > 0) {
        if (game.bird.fever_stacks < game.build.fever_max)
            game.bird.fever_stacks++;
        game.bird.fever_timer = 2.5f;
        rogue_recalc_build();
    }

    /* 擦弹反击弹 / 超武「★幻想乡时停斩」 */
    if (game.build.graze_counter_need > 0) {
        game.graze_counter_acc++;
        if (game.graze_counter_acc >= game.build.graze_counter_need) {
            int shots = game.build.evo_timestop ? 3 : 1;
            int s;
            game.graze_counter_acc = 0;
            if (game.build.evo_timestop)
                danmaku_freeze_radius(px, py, 160.0f, 0.18f);
            for (s = 0; s < shots; s++) {
                float off = ((float)s - (float)(shots - 1) * 0.5f) * 0.25f;
                float spd = 460.0f;
                float dmg = (game.build.evo_timestop ? 2.4f : 1.7f) * game.build.dmg_mult;
                game_spawn_pbullet(px + 14.0f, py,
                                   (float)cos(off) * spd, (float)sin(off) * spd,
                                   7.0f, dmg, 0x7CF4FF, PB_STAR,
                                   6.5f, 0, 0, 0, 0);
            }
        }
    }

    /* 擦弹充能 Bomb */
    if (game.build.graze_bomb_need > 0) {
        game.graze_bomb_acc++;
        if (game.graze_bomb_acc >= game.build.graze_bomb_need) {
            game.graze_bomb_acc = 0;
            if (game.bombs < game.max_bombs) {
                game.bombs++;
                game_show_banner("BOMB +1", "擦弹满能", 1.0f);
            } else {
                game_add_bomb_charge(50);
            }
        }
    }
}

void danmaku_update_all(float dt)
{
    int i;
    float time_scale = game.bird.time_active ? 0.65f : 1.0f;
    float eff_dt     = dt * time_scale;
    float bx         = (float)BIRD_X;
    float by         = game.bird.y;
    float core_r     = game.build.core_r;
    float graze_r    = game.build.graze_r;

    for (i = 0; i < EBULLET_MAX; i++) {
        EBullet *eb = &game.ebullets[i];
        float dx, dy, dist2, hit_r, grz_r;
        if (!eb->active)
            continue;

        /* 薄荷青「苍蓝影时间」全场冻结敌弹 */
        if (game.bird.dark_hour_t > 0.0f) {
            if (eb->freeze < 0.15f) eb->freeze = 0.15f;
        }

        if (eb->freeze > 0.0f) {
            eb->freeze -= dt;
            if (eb->freeze < 0.0f) eb->freeze = 0.0f;
        } else {
            if (eb->spin_rate != 0.0f) {
                float ang = eb->spin_rate * eff_dt;
                float cs  = (float)cos(ang);
                float sn  = (float)sin(ang);
                float nvx = eb->vx * cs - eb->vy * sn;
                float nvy = eb->vx * sn + eb->vy * cs;
                eb->vx = nvx;
                eb->vy = nvy;
            }
            eb->vx += eb->ax * eff_dt;
            eb->vy += eb->ay * eff_dt;
            eb->x  += eb->vx * eff_dt;
            eb->y  += eb->vy * eff_dt;
        }

        if (eb->x < -50.0f || eb->x > (float)(WIN_W + 70) ||
            eb->y < -50.0f || eb->y > (float)(SKY_H + 40)) {
            eb->active = 0;
            continue;
        }

        dx    = eb->x - bx;
        dy    = eb->y - by;
        dist2 = dx * dx + dy * dy;

        /* 樱花粉主动技「绯樱镜界」：240px 内敌弹直接反转为我方追踪樱花星弹！ */
        if (game.bird.sakura_t > 0.0f && dist2 <= 240.0f * 240.0f) {
            int tid = enemy_find_nearest(eb->x, eb->y, -1);
            float vx = 420.0f, vy = 0.0f;
            if (tid >= 0) {
                float a = (float)atan2((double)(game.enemies[tid].y - eb->y),
                                       (double)(game.enemies[tid].x - eb->x));
                vx = (float)cos(a) * 440.0f;
                vy = (float)sin(a) * 440.0f;
            }
            game_spawn_pbullet(eb->x, eb->y, vx, vy, 7.5f,
                               2.2f * game.build.dmg_mult, 0xFF66B2, PB_STAR,
                               7.0f, 0, 0, 0, 0);
            vfx_on_bullet_cancel(eb->x, eb->y, 0xFF66B2, 1);
            eb->active = 0;
            continue;
        }

        /* 海洋蓝主动技「海神终极龙息炮」：激光走廊内融化一切敌弹 */
        if (game.bird.laser_t > 0.0f && eb->x >= bx + 16.0f && fabsf(eb->y - by) <= 32.0f) {
            vfx_on_bullet_cancel(eb->x, eb->y, 0x00E5FF, 1);
            eb->active = 0;
            continue;
        }

        /* 中心判定核：东方风格适度宽容（薄荷青影时间/焦糖绿圣域霸体期间无伤穿弹） */
        hit_r = core_r + eb->r * 0.65f;
        if (game.bird.invuln <= 0.0f && game.bird.dark_hour_t <= 0.0f &&
            game.bird.sanctuary_t <= 0.0f && dist2 < hit_r * hit_r) {
            eb->active = 0;
            game_damage_player(0);
            if (game.state != STATE_PLAY)
                return;
            continue;
        }

        /* 擦弹外圈判定 */
        if (!eb->grazed) {
            grz_r = graze_r + eb->r;
            if (dist2 < grz_r * grz_r)
                trigger_graze(eb);
        }
    }
}
