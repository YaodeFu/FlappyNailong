#ifndef VFX_H
#define VFX_H

/* ======================================================================
   纯像素街机特效引擎（25 种 1px 锐利像素特效，华丽街机风格 + 敌弹置顶）
   - 严格分层渲染：背景层 -> 底层拖尾/光波 -> 中层爆花/电弧 -> 敌弹(置顶) -> 顶层浮字/Cut-in
   - 全部定长数组对象池，零动态内存分配，稳定 60 FPS
   ====================================================================== */

#include "canvas.h"

/* 粒子样式 */
enum {
    VFX_PT_DOT = 0,
    VFX_PT_STAR,
    VFX_PT_DIAMOND,
    VFX_PT_FEATHER,
    VFX_PT_FLAME,
    VFX_PT_CANCEL_STAR,
    VFX_PT_CHARGE,
    VFX_PT_ICE,
    VFX_PT_DIZZY
};

/* 光环样式 */
enum {
    VFX_RING_SHOCK = 0,
    VFX_RING_FLAP,
    VFX_RING_CLOCK,
    VFX_RING_CRESCENT,
    VFX_RING_SMOKE,
    VFX_RING_ABSORB,
    VFX_RING_SUPERNOVA
};

/* 生命周期与总控 */
void vfx_reset(void);
void vfx_update(float dt, int paused);
void vfx_trigger_hitstop(float sec);
int  vfx_consume_hitstop(float dt);

/* 一、角色动作与操作手感（#1-#5） */
void vfx_on_flap(float x, float y, int focus);
void vfx_spawn_afterimage(float x, float y, float angle, int skin, int color);
void vfx_on_pipe_pass(float pipe_x, float gap_top, float gap_bot,
                      float bird_x, float bird_y, int close_pipe);
void vfx_on_shield_break(float x, float y);

/* 二、射击与肉鸽弹道（#6-#10） */
void vfx_on_muzzle_flash(float x, float y, int color);
void vfx_spawn_trail(float x, float y, float r, int color, float life);
void vfx_on_pipe_ricochet(float x, float y, float nx, float ny, int bounced);
void vfx_on_pierce_or_split(float x, float y, int color, int is_split);
void vfx_spawn_forked_lightning(float x0, float y0, float x1, float y1);

/* 三、东方擦弹与极限节奏（#11-#14） */
void vfx_on_graze(float bx, float by, float ex, float ey, int fever_stacks);
void vfx_spawn_fever_flame(float x, float y, int stacks);
void vfx_on_timestop_pulse(float x, float y);
void vfx_on_wing_crescent(float x, float y, float radius);

/* 四、打击感与反馈（#15-#19） */
void vfx_on_enemy_hit(float x, float y, float dmg, int is_crit, int is_boss);
void vfx_spawn_pop_text(float x, float y, const char *txt, int color, int big);
void vfx_on_enemy_killed(float x, float y, int enemy_type, int is_boss);
void vfx_on_orb_pickup(float x, float y, int orb_type, int val);
void vfx_on_player_damage(float x, float y, int from_pipe);

/* 五、Boss 符卡与大招演出（#20-#22） */
void vfx_on_cutin(int is_boss_spell);
void vfx_on_bomb_supernova(float x, float y);
void vfx_on_bullet_cancel(float x, float y, int color, int to_player);
void vfx_on_boss_charge(float x, float y, int color);

/* 六、场景氛围与 UI 动态点缀（#23-#25） */
void vfx_on_levelup_pillar(float x);

/* 分层渲染接口（由 render.c 按严格层次调用） */
void vfx_draw_ambient_bg(Canvas *c, int sx, int sy);
void vfx_draw_pipe_scans(Canvas *c, int sx, int sy);
void vfx_draw_under(Canvas *c, int sx, int sy);
void vfx_draw_bolts(Canvas *c, int sx, int sy);
void vfx_draw_mid(Canvas *c, int sx, int sy);
void vfx_draw_over(Canvas *c, int sx, int sy);
void vfx_draw_card_sparkle(Canvas *c, int rx, int ry, int rw, int rh, int skew_x);

#endif /* VFX_H */
