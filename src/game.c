/* ======================================================================
   主逻辑层：纯上下跳物理、自动射击、子机/雷云/回旋镖/风刃、
   柱子地形、撞柱扣血保护、符卡清屏与状态机驱动。
   ====================================================================== */

#include "fb.h"
#include "vfx.h"
#include "sfx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

Game game;

/* ---------------- 伪随机数 ---------------- */

static unsigned long g_seed         = 12345UL;
static float         g_spawn_cursor = 0.0f;
static int           g_last_variant = -1;
static float         g_ghost_cd     = 0.0f;
static float         g_fever_cd     = 0.0f;
static int           g_trail_tick   = 0;
static int           g_prev_time_on = 0;

/* ---------------- 成就定义表（12 项成就 + 5 色奶龙解锁条件） ---------------- */
static const AchDef g_achs[ACH_COUNT] = {
    { ACH_SCORE_1500,  "初露锋芒", "单局得分达到1500",    1 },
    { ACH_GRAZE_30,    "弹幕舞者", "单局擦弹达到30次",   -1 },
    { ACH_SCORE_4000,  "破局射手", "单局得分达到4000",    2 },
    { ACH_BOSS_EGG,    "圣蛋克星", "击败Boss圣神奶蛋",    3 },
    { ACH_LEVEL_10,    "千锤百炼", "单局升到10级",       -1 },
    { ACH_BOSS_POOP,   "终焉征服", "击败Boss终焉奶坨",    4 },
    { ACH_PIPES_50,    "极速穿柱", "累计穿过50根柱子",   -1 },
    { ACH_SCORE_10000, "糖衣战神", "单局10000分或入3关",  5 },
    { ACH_NOHIT_BOSS,  "无伤奇迹", "无伤击败任意Boss",   -1 },
    { ACH_BOSS_5,      "奶家传奇", "累计击败5次Boss",    -1 },
    { ACH_STRAWBERRY_3,   "草莓初尝", "累计收集到3颗草莓", -1 },
    { ACH_STRAWBERRY_GOLD, "金莓猎手", "收集到一颗金草莓", -1 }
};

static const char *g_skin_unlock_hints[SKIN_COUNT] = {
    "默认已解锁",
    "单局1500分解锁",
    "单局4000分解锁",
    "击败圣神奶蛋解锁",
    "击败终焉奶坨解锁",
    "10000分或3关解锁"
};

static unsigned long next_rand(void)
{
    g_seed = g_seed * 1103515245UL + 12345UL;
    return (g_seed >> 16) & 0x7FFFUL;
}

float game_rand01(void)
{
    return (float)next_rand() / 32767.0f;
}

int game_rand_int(int lo, int hi)
{
    if (hi <= lo) return lo;
    return lo + (int)(next_rand() % (unsigned long)(hi - lo + 1));
}

void game_seed_from(unsigned long seed)
{
    g_seed = seed ? seed : 12345UL;
}

/* ---------------- 工具：横幅、粒子、掉落、玩家子弹 ---------------- */

static void copy_str(char *dst, int cap, const char *src)
{
    int i = 0;
    if (cap <= 0) return;
    if (src != NULL) {
        while (src[i] && i < cap - 1) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

void game_show_banner(const char *title, const char *sub, float sec)
{
    copy_str(game.banner_title, (int)sizeof(game.banner_title), title);
    copy_str(game.banner_sub, (int)sizeof(game.banner_sub), sub);
    game.banner_timer = sec;
}

static void game_show_toast(const char *title, const char *sub, float sec)
{
    copy_str(game.toast_title, (int)sizeof(game.toast_title), title);
    copy_str(game.toast_sub, (int)sizeof(game.toast_sub), sub);
    game.toast_timer = sec;
}

static void trigger_transition(float dur)
{
    game.trans_dur      = dur;
    game.trans_timer    = dur;
    game.trans_action   = 0;
    game.trans_param    = 0;
    game.trans_switched = 1;
}

static void start_wipe_action(int action, int param, float dur)
{
    if (game.trans_timer > 0.0f && !game.trans_switched)
        return;
    game.trans_dur      = dur;
    game.trans_timer    = dur;
    game.trans_action   = action;
    game.trans_param    = param;
    game.trans_switched = 0;
}

void game_set_external_tray(int has_tray)
{
    game.external_tray = has_tray ? 1 : 0;
}

void game_set_update_state(int status, int progress, const char *ver, const char *log)
{
    game.update_status   = status;
    game.update_progress = progress;
    if (ver != NULL) copy_str(game.update_ver, (int)sizeof(game.update_ver), ver);
    if (log != NULL) copy_str(game.update_log, (int)sizeof(game.update_log), log);
}

int game_collect_inventory(int *icon_ids, int *levels, int *rarities, int max_n)
{
    int n = 0, i, r;
    /* 1. 先列 Boss 遗物（金色专属） */
    for (i = 0; i < RELIC_COUNT && n < max_n; i++) {
        if (game.build.relic_has[i]) {
            icon_ids[n] = CARD_COUNT + i;
            levels[n]   = 0; /* 0 = 遗物徽标 */
            rarities[n] = RARITY_LEGEND;
            n++;
        }
    }
    /* 2. 再按品质从高到低列已选卡牌（超武 -> 传说 -> 史诗 -> 稀有 -> 普通） */
    for (r = RARITY_EVOLVE; r >= RARITY_COMMON && n < max_n; r--) {
        for (i = 0; i < CARD_COUNT && n < max_n; i++) {
            if (game.build.card_lv[i] > 0 && rogue_card_def(i)->rarity == r) {
                icon_ids[n] = i;
                levels[n]   = game.build.card_lv[i];
                rarities[n] = r;
                n++;
            }
        }
    }
    return n;
}

const AchDef *game_ach_def(int ach_id)
{
    if (ach_id < 0 || ach_id >= ACH_COUNT) return &g_achs[0];
    return &g_achs[ach_id];
}

const char *game_skin_unlock_hint(int skin)
{
    if (skin < 0 || skin >= SKIN_COUNT) return "";
    return g_skin_unlock_hints[skin];
}

int game_skin_unlocked(int skin)
{
    if (skin == 0) return 1;
    if (skin < 0 || skin >= SKIN_COUNT) return 0;
    return (game.skin_mask & (1u << (unsigned)skin)) != 0u;
}

int game_ach_unlocked(int ach_id)
{
    if (ach_id < 0 || ach_id >= ACH_COUNT) return 0;
    return (game.ach_mask & (1u << (unsigned)ach_id)) != 0u;
}

void game_save_progress(void)
{
    SaveData sd;
    sd.best             = game.best;
    sd.best_stage       = game.best_stage;
    sd.skin             = game.skin;
    sd.ach_mask         = game.ach_mask;
    sd.skin_mask        = game.skin_mask | 1u;
    sd.best_level       = game.best_level;
    sd.best_graze       = game.best_graze;
    sd.total_kills      = game.total_kills;
    sd.total_boss_kills = game.total_boss_kills;
    sd.total_pipes      = game.total_pipes;
    sd.tutorial_seen    = game.tutorial_seen;
    sd.seen_enemies     = game.seen_enemies;
    sd.strawberries     = game.strawberries;
    sd.strawberries_earned = game.strawberries_earned;
    record_save_all(RECORD_FILE, &sd);
}

static void unlock_achievement(int ach_id)
{
    const AchDef *ad;
    if (ach_id < 0 || ach_id >= ACH_COUNT) return;
    if (game_ach_unlocked(ach_id)) return;

    ad = &g_achs[ach_id];
    game.ach_mask |= (1u << (unsigned)ach_id);
    if (ad->unlock_skin > 0 && ad->unlock_skin < SKIN_COUNT) {
        game.skin_mask |= (1u << (unsigned)ad->unlock_skin);
        game_show_toast("解锁新奶龙", rogue_skin_passive_title(ad->unlock_skin), 3.4f);
    } else {
        game_show_toast("成就解锁", ad->name, 3.0f);
    }
    sfx_play(SFX_LEVELUP);
    game_save_progress();
}

/* 隐藏彩蛋：图鉴「角色」标签连点 6 次后再连点「成就」标签 7 次 -> 解锁全部奶龙 */
static void unlock_all_skins_easter_egg(void)
{
    int i, n = 0;
    for (i = 1; i < SKIN_COUNT; i++) {
        if (!game_skin_unlocked(i)) {
            game.skin_mask |= (1u << (unsigned)i);
            n++;
        }
    }
    game.egg_skin_taps = 0;
    game.egg_ach_taps  = 0;
    game_show_toast("彩蛋解锁", "六只奶龙已全开", 3.6f);
    game_show_banner("SECRET", "EASTER EGG", 2.0f);
    if (n > 0) sfx_play(SFX_LEVELUP);
    else       sfx_play(SFX_CARD_PICK);
    game_save_progress();
}

static void check_live_achievements(void)
{
    if (game.score >= 1500)  unlock_achievement(ACH_SCORE_1500);
    if (game.score >= 4000)  unlock_achievement(ACH_SCORE_4000);
    if (game.score >= 10000 || game.stage >= 3) unlock_achievement(ACH_SCORE_10000);
    if (game.graze_total >= 30) unlock_achievement(ACH_GRAZE_30);
    if (game.level >= 10)    unlock_achievement(ACH_LEVEL_10);
    if (game.total_pipes >= 50) unlock_achievement(ACH_PIPES_50);
    if (game.total_boss_kills >= 5) unlock_achievement(ACH_BOSS_5);
    /* 草莓成就（累计口径，不随商店消费减少；v1.3.6 之前存档的累计数在
       record.c 加载时用余额近似，下一颗收集时同样会在这里补判） */
    if (game.strawberries_earned >= 3) unlock_achievement(ACH_STRAWBERRY_3);

    if (game.level > game.best_level) game.best_level = game.level;
    if (game.graze_total > game.best_graze) game.best_graze = game.graze_total;
}

static void enter_reward_intro(int next_state, int is_boss_card, float dur)
{
    int i;
    game.reward_next_state   = next_state;
    game.reward_is_boss_card = is_boss_card;
    game.reward_intro_timer  = 0.0f;
    game.reward_intro_dur    = dur;
    game.state               = STATE_REWARD_INTRO;
    game.state_timer         = 0.0f;
    game.ui_input_lock       = dur + 0.35f;
    game.hover_choice        = -1;
    for (i = 0; i < 4; i++) game.card_hover_anim[i] = 0.0f;
}

void game_spawn_particle(float x, float y, float vx, float vy,
                         float life, float size, int color)
{
    int i;
    for (i = 0; i < PARTICLE_MAX; i++) {
        if (!game.parts[i].active) {
            Particle *p = &game.parts[i];
            p->active   = 1;
            p->x        = x;
            p->y        = y;
            p->vx       = vx;
            p->vy       = vy;
            p->life     = life;
            p->max_life = life;
            p->size     = size;
            p->color    = color;
            return;
        }
    }
}

void game_spawn_orb(float x, float y, int type, int value)
{
    int i;
    for (i = 0; i < ORB_MAX; i++) {
        if (!game.orbs[i].active) {
            Orb *o   = &game.orbs[i];
            o->active = 1;
            o->x      = x;
            o->y      = y;
            o->vx     = -65.0f + (game_rand01() - 0.5f) * 50.0f;
            o->vy     = -70.0f - game_rand01() * 50.0f;
            o->type   = type;
            o->value  = value;
            return;
        }
    }
}

void game_spawn_pbullet(float x, float y, float vx, float vy,
                        float r, float dmg, int color, int type,
                        float homing, int pierce, int bounce,
                        int split_cnt, int clear_danmaku)
{
    int i;
    for (i = 0; i < PBULLET_MAX; i++) {
        if (!game.pbullets[i].active) {
            PBullet *b     = &game.pbullets[i];
            b->active      = 1;
            b->x           = x;
            b->y           = y;
            b->vx          = vx;
            b->vy          = vy;
            b->r           = r;
            b->dmg         = dmg;
            b->life        = (type == PB_BOOMERANG) ? 2.4f : 2.2f;
            b->color       = color;
            b->type        = type;
            b->homing      = homing;
            b->pierce      = pierce;
            b->bounce_left = bounce;
            b->split_cnt   = split_cnt;
            b->clear_danmaku = clear_danmaku;
            b->last_hit_id = -1;
            b->spin        = 0.0f;
            return;
        }
    }
}

static void spawn_lightning_fx(float x0, float y0, float x1, float y1)
{
    int i;
    for (i = 0; i < LIGHTNING_MAX; i++) {
        if (!game.bolts[i].active) {
            game.bolts[i].active = 1;
            game.bolts[i].x0     = x0;
            game.bolts[i].y0     = y0;
            game.bolts[i].x1     = x1;
            game.bolts[i].y1     = y1;
            game.bolts[i].life   = 0.24f;
            return;
        }
    }
}

/* ---------------- v1.3.6 Buff 球与草莓 ---------------- */

/* 随机 Buff 球（三选一：火力 / 无敌 / 追踪），供小怪掉落与 Boss 换阶段用 */
void game_spawn_random_buff_orb(float x, float y)
{
    int t = game_rand_int(0, 2);
    int type = (t == 0) ? ORB_BUFF_FIRE :
               ((t == 1) ? ORB_BUFF_INVULN : ORB_BUFF_HOMING);
    if (x < 40.0f) x = 40.0f;
    if (x > (float)(WIN_W - 40)) x = (float)(WIN_W - 40);
    if (y < 40.0f) y = 40.0f;
    if (y > (float)(SKY_H - 40)) y = (float)(SKY_H - 40);
    game_spawn_orb(x, y, type, 0);
}

/* 草莓八向烟花（参考 Celeste 里 Madeline 死亡的八向爆散） */
static void strawberry_burst(float x, float y, int golden)
{
    int d, k;
    int col = golden ? 0xFFE933 : 0xFF2A2A;
    int col2 = golden ? 0xFFFFFF : 0xFF5F42;
    for (d = 0; d < 8; d++) {
        float a = (6.2832f * (float)d) / 8.0f;
        for (k = 0; k < 3; k++) {
            float spd = 90.0f + 70.0f * (float)k;
            game_spawn_particle(x, y, (float)cos(a) * spd, (float)sin(a) * spd,
                                0.55f + 0.12f * (float)k, 3.0f,
                                (k == 1) ? col2 : col);
        }
    }
    vfx_spawn_pop_text(x, y - 18.0f, golden ? "金草莓碎了!" : "草莓碎了!",
                       golden ? 0xFFE933 : 0xFF5F42, 1);
    sfx_play(SFX_SHIELD_BREAK);
}

/* 受到真实伤害时调用：掉盾也算受伤。携带中的草莓爆掉，本 stage 无伤作废。
   注意：无敌帧内 game_damage_player 会提前返回，不会走到这里；
   无敌球生效期间也不扣血，同样不算受伤。 */
static void strawberry_on_damage(void)
{
    int i;
    game.stage_took_hit = 1;
    for (i = 0; i < STRAWBERRY_MAX; i++) {
        Strawberry *b = &game.berries[i];
        if (!b->active || !b->carried) continue;
        strawberry_burst(b->x, b->y, b->golden);
        b->active = 0;
        b->carried = 0;
    }
}

static void spawn_berry_at(float x, float y, int golden)
{
    int i;
    for (i = 0; i < STRAWBERRY_MAX; i++) {
        Strawberry *b = &game.berries[i];
        if (b->active) continue;
        b->active      = 1;
        b->x           = x;
        b->y           = y;
        b->golden      = golden;
        b->carried     = 0;
        b->carry_timer = 0.0f;
        b->bob         = game_rand01() * 6.2832f;
        return;
    }
}

/* 金草莓：每个 stage 开头刷在第一根柱子缺口内贴边处 */
static void spawn_golden_berry_for_stage(void)
{
    Pipe *p = &game.pipes[0];
    float by;
    if (!p->active) return;
    by = (game_rand01() < 0.5f)
       ? (p->gap_top + 22.0f)
       : (p->gap_top + (p->gap_h > 40.0f ? p->gap_h : (float)PIPE_GAP) - 22.0f);
    spawn_berry_at(p->x + (float)PIPE_W * 0.5f, by, 1);
}

static void collect_strawberry(int golden)
{
    int n = golden ? 5 : 1;
    char buf[32];
    game.strawberries += n;
    game.strawberries_earned += n;
    /* v1.3.6 草莓成就：金草莓收集即解锁；累计 3 颗（按累计数，不按余额）解锁 */
    if (golden) unlock_achievement(ACH_STRAWBERRY_GOLD);
    if (game.strawberries_earned >= 3) unlock_achievement(ACH_STRAWBERRY_3);
    snprintf(buf, sizeof(buf), "草莓 +%d (共%d)", n, game.strawberries);
    vfx_spawn_pop_text((float)BIRD_X, game.bird.y - 30.0f, buf,
                       golden ? 0xFFE933 : 0xFF5F42, 1);
    game_show_banner(golden ? "GOLDEN BERRY" : "STRAWBERRY", buf, 1.4f);
    sfx_play(SFX_LEVELUP);
    game_save_progress();
}

static void update_strawberries(float dt)
{
    int i;
    float bx = (float)BIRD_X;
    float by = game.bird.y;
    for (i = 0; i < STRAWBERRY_MAX; i++) {
        Strawberry *b = &game.berries[i];
        float dx, dy;
        if (!b->active) continue;
        b->bob += dt * 3.0f;
        if (b->carried) {
            /* 携带中：跟随玩家头顶 */
            b->x = bx;
            b->y = by - 34.0f + (float)sin((double)b->bob) * 2.0f;
            if (!b->golden) {
                b->carry_timer -= dt;
                if (b->carry_timer <= 0.0f) {
                    b->active = 0;
                    b->carried = 0;
                    collect_strawberry(0);
                }
            }
            continue;
        }
        /* 未拾取：随世界向左滚动（与柱子同速） */
        b->x -= game.speed * dt;
        if (b->x < -30.0f) { b->active = 0; continue; }
        dx = bx - b->x;
        dy = by - b->y;
        if (dx * dx + dy * dy < 26.0f * 26.0f) {
            b->carried = 1;
            b->carry_timer = 2.0f;
            sfx_play(SFX_ORB);
            /* 红草莓拾取时不弹横幅提示，只留头顶 2 秒进度条；
               金草莓保留提示（它没有进度条，靠整关无伤收集）。 */
            if (b->golden)
                game_show_banner("金草莓!", "保持整关无伤带到 Boss 战胜利", 1.6f);
        }
    }
}

/* ---------------- 草莓商店（开局天赋购买，v1.3.6） ---------------- */

int game_shop_tier_price(int tier)
{
    switch (tier) {
    case 0: return 1; /* 普通 */
    case 1: return 2; /* 稀有（蓝） */
    case 2: return 4; /* 史诗（紫） */
    case 3: return 8; /* 传说（金） */
    default: return 0;
    }
}

void game_shop_toggle(void)
{
    if (game.state != STATE_READY) return;
    game.show_shop = game.show_shop ? 0 : 1;
    if (game.show_shop) {
        game.shop_rarity = -1;
        game.shop_choice_count = 0;
    }
    game.ui_input_lock = 0.20f;
}

void game_shop_close(void)
{
    game.show_shop = 0;
    game.shop_rarity = -1;
    game.shop_choice_count = 0;
}

void game_shop_pick_tier(int tier)
{
    int price;
    if (game.state != STATE_READY || !game.show_shop) return;
    if (tier < 0 || tier > 3) return;
    if (game.shop_picked_card >= 0) return; /* 每局开局最多带一个天赋 */
    price = game_shop_tier_price(tier);
    if (game.strawberries < price) {
        sfx_play(SFX_DAMAGE);
        game_show_toast("草莓不够", "多收集草莓再来", 2.0f);
        return;
    }
    rogue_roll_shop_choices(tier);
    if (game.shop_choice_count <= 0) {
        sfx_play(SFX_DAMAGE);
        game_show_toast("无可选天赋", "该品质的天赋已拿满", 2.0f);
        return;
    }
    game.strawberries -= price;
    game.shop_rarity = tier;
    game_save_progress();
    sfx_play(SFX_CARD_PICK);
}

void game_shop_reroll(void)
{
    if (game.state != STATE_READY || !game.show_shop) return;
    if (game.shop_rarity < 0 || game.shop_choice_count <= 0) return;
    if (game.shop_picked_card >= 0) return;
    if (game.strawberries < 1) {
        sfx_play(SFX_DAMAGE);
        game_show_toast("草莓不够", "刷新需要 1 颗草莓", 2.0f);
        return;
    }
    game.strawberries -= 1;
    rogue_roll_shop_choices(game.shop_rarity);
    game_save_progress();
    sfx_play(SFX_CARD_PICK);
}

void game_shop_pick_choice(int slot)
{
    if (game.state != STATE_READY || !game.show_shop) return;
    if (slot < 0 || slot >= game.shop_choice_count) return;
    if (game.shop_picked_card >= 0) return;
    game.shop_picked_card = game.shop_choices[slot];
    game.shop_choice_count = 0;
    game.shop_rarity = -1;
    game_save_progress();
    sfx_play(SFX_LEVELUP);
    game_show_toast("已选开局天赋", rogue_card_def(game.shop_picked_card)->name, 2.5f);
}

/* 点开局：首次先弹首次指南；有草莓且还没选开局天赋时，先问要不要花草莓
   选天赋（弹询问框），否则直接开局。询问框已弹出时再次调用不重复弹。 */
void game_try_start(void)
{
    if (game.state != STATE_READY) return;
    if (!game.tutorial_seen) {
        game.show_tutorial = 1;
        game.tutorial_anim = 0.0f;
        game.ui_input_lock = 0.25f;
        return;
    }
    if (game.show_start_ask) return;
    if (game.strawberries > 0 && game.shop_picked_card < 0) {
        game.show_start_ask = 1;
        game.ui_input_lock = 0.15f;
        sfx_play(SFX_CARD_PICK);
        return;
    }
    game_start();
}

/* ---------------- 阶段动态难度曲线与柱子管理 ---------------- */

#define GAP_MIN_TOP  48

float game_stage_pipe_gap(int stage)
{
    if (stage <= 1) return 248.0f;
    if (stage == 2) return 232.0f;
    if (stage == 3) return 210.0f;
    if (stage == 4) return 190.0f;
    if (stage == 5) return 174.0f;
    return 166.0f;
}

static float calc_stage_speed(int stage, float stage_time)
{
    float prog = stage_time / 70.0f;
    float spd;
    if (prog > 1.0f) prog = 1.0f;
    if (stage <= 1)      spd = 142.0f + prog * 10.0f;
    else if (stage == 2) spd = 162.0f + prog * 12.0f;
    else if (stage == 3) spd = 188.0f + prog * 16.0f;
    else if (stage == 4) spd = 218.0f + prog * 18.0f;
    else                 spd = 250.0f + (float)(stage - 5) * 16.0f + prog * 18.0f;
    if (spd > SPEED_MAX) spd = SPEED_MAX;
    return spd;
}

static void reset_pipes(void)
{
    memset(game.pipes, 0, sizeof(game.pipes));
    g_last_variant = -1;
}

static void spawn_pipe(int slot)
{
    Pipe *p = &game.pipes[slot];
    float gap = game_stage_pipe_gap(game.stage);
    int max_top = SKY_H - 48 - (int)gap;
    int v   = game_rand_int(0, 2);
    if (max_top < GAP_MIN_TOP + 12) max_top = GAP_MIN_TOP + 12;
    if (v == g_last_variant)
        v = (v + 1 + game_rand_int(0, 1)) % 3;

    p->x       = (float)(WIN_W + 40);
    p->gap_h   = gap;
    p->gap_top = (float)game_rand_int(GAP_MIN_TOP, max_top);
    p->scored  = 0;
    p->active  = 1;
    p->variant = v;
    g_last_variant = v;
    game.cur_pipe_gap = gap;

    /* 偶发在管道通道中央生成穿墙糖弹道具，Stage 1 第4根管道保底出现1次让玩家体验 */
    if (game.state == STATE_PLAY) {
        if ((game.stage == 1 && game.pipes_passed == 3 &&
             !game.mini_boss_active && !game.boss_active) ||
            (game.bird.pierce_buff < 4.0f && game_rand01() < 0.022f)) {
            game_spawn_orb(p->x + (float)PIPE_W * 0.5f, p->gap_top + gap * 0.5f, ORB_PIERCE, 12);
        }

        /* v1.3.6 红草莓：Boss 路上随柱子刷新，每 stage 最多 2 颗，
           放在缺口内贴近上沿或下沿的位置（缺口内=安全可达，贴边=刁钻） */
        if (!game.boss_active && !game.boss_pending &&
            !game.mini_boss_active && !game.mini_pending &&
            game.berries_this_stage < 2 && game_rand01() < 0.25f) {
            float by = (game_rand01() < 0.5f)
                     ? (p->gap_top + 22.0f)
                     : (p->gap_top + gap - 22.0f);
            spawn_berry_at(p->x + (float)PIPE_W * 0.5f, by, 0);
            game.berries_this_stage++;
        }

        /* 前两关（第二个Boss前）采用管道联动低频刷怪：每 2~3 根管道刷 1 只怪 */
        if (game.stage <= 2 && !game.boss_active && !game.boss_pending &&
            !game.mini_boss_active && !game.mini_pending) {
            game.pipes_until_mob--;
            if (game.pipes_until_mob <= 0) {
                enemy_spawn_one_for_pipe();
                game.pipes_until_mob = (game.stage == 1) ? game_rand_int(2, 3) : 2;
            }
        }
    }
}

static float rightmost_pipe_x(void)
{
    float best = -100000.0f;
    int i;
    for (i = 0; i < PIPE_COUNT; i++)
        if (game.pipes[i].active && game.pipes[i].x > best)
            best = game.pipes[i].x;
    return best;
}

static int any_pipe_active(void)
{
    int i;
    for (i = 0; i < PIPE_COUNT; i++)
        if (game.pipes[i].active)
            return 1;
    return 0;
}

static int free_pipe_slot(void)
{
    int i;
    for (i = 0; i < PIPE_COUNT; i++)
        if (!game.pipes[i].active)
            return i;
    return -1;
}

/* ---------------- 经验、升级、符卡充能与击杀回调 ---------------- */

/* v1.3.6 经验曲线：升到下一级所需经验（参数为当前等级）。
   旧公式 72+30lv+11lv²+lv³/2 在前期太陡（升到 lv4 要 539 点，而第一
   个小首领出现前全图大约只有 100~125 点经验：约 13 根柱子 x6 点 +
   约 5 只小怪 x3~8 点），导致前期没天赋就暴毙。新曲线前期压低、
   后期（lv11 起）反超旧公式，遏制后期无敌：
     lv   1    2    3    4    5    6    10   11   15   20   25
     旧   85  180  274  400  559  756  1972 2398 4684 9072 15509
     新   28   32   36   88  188  356  1948 2636 6908 16568 32428
   升到 lv4 共需 28+32+36=96 点，第一小首领前基本可以升满 3 次。 */
int game_xp_need_for_level(int level)
{
    int d;
    if (level <= 1) return 28;
    if (level == 2) return 32;
    if (level == 3) return 36;
    d = level - 3;
    return 44 + 20 * d + 22 * d * d + 2 * d * d * d;
}

void game_add_bomb_charge(int pct)
{
    int add = (int)((float)pct * game.build.charge_mult + 0.5f);
    if (add < 1 && pct > 0) add = 1;
    game.bomb_charge += add;
    while (game.bomb_charge >= 100) {
        game.bomb_charge -= 100;
        if (game.bombs < game.max_bombs) {
            game.bombs++;
            vfx_spawn_pop_text((float)BIRD_X, game.bird.y - 26.0f, "+BOMB", 0xFFE824, 1);
            game_show_banner("BOMB +1", "", 1.0f);
        }
    }
}

void game_add_xp(int amount)
{
    int gained = (int)((float)amount * game.build.xp_mult + 0.5f);
    if (gained < 1) gained = 1;
    game.xp += gained;
    game.xp_flash = 1.0f;

    if (game.state == STATE_PLAY && game.xp >= game.xp_need) {
        game.xp -= game.xp_need;
        game.level++;
        game.xp_need = game_xp_need_for_level(game.level);
        /* v1.3.6 保底蓝卡：每 3 次普通升级必出 1 张稀有卡 */
        game.levelups_since_blue++;
        if (game.levelups_since_blue >= 3) {
            game.levelups_since_blue = 0;
            game.levelup_is_pity = 1;
        }
        if (game.build.relic_has[RELIC_DICE] && !game.build.no_reroll)
            game.rerolls++;
        check_live_achievements();
        vfx_on_levelup_pillar((float)BIRD_X);
        sfx_play(SFX_LEVELUP);
        rogue_roll_levelup_choices();
        enter_reward_intro(STATE_LEVELUP, 0, 1.15f);
    }
}

void game_on_enemy_killed(int idx)
{
    Enemy *e = &game.enemies[idx];
    int i, sc;

    game.kills++;
    game.total_kills++;
    if (e->type >= 0 && e->type < EN_TYPE_COUNT)
        game.seen_enemies |= (1u << (unsigned)e->type);
    sc = (int)((e->is_boss ? 500.0f : (float)(30 + e->type * 18)) *
               game.build.score_mult + 0.5f);
    game.score += sc;

    /* 阵亡像素解体爆散（Boss 触发 5 连环大爆） */
    vfx_on_enemy_killed(e->x, e->y, e->type, e->is_boss);
    sfx_play(e->is_boss ? SFX_BOSS_KILL : SFX_KILL);

    /* 「糖霜爆破」：敌人阵亡溅射周围 */
    if (game.build.kill_boom_r > 0.0f) {
        float r2 = game.build.kill_boom_r * game.build.kill_boom_r;
        for (i = 0; i < ENEMY_MAX; i++) {
            Enemy *o = &game.enemies[i];
            float dx, dy;
            if (!o->active || i == idx) continue;
            dx = o->x - e->x;
            dy = o->y - e->y;
            if (dx * dx + dy * dy <= r2)
                enemy_hit(i, game.build.kill_boom_dmg * game.build.dmg_mult);
        }
    }

    /* 「击杀消弹」：清除周围敌弹 */
    if (game.build.kill_clear_r > 0.0f) {
        danmaku_clear_radius(e->x, e->y, game.build.kill_clear_r, 1);
    }

    /* 击败小首领：不进阶段、不给遗物，只给一张中档强化卡 + 资源 */
    if (e->is_boss && e->is_mini) {
        danmaku_clear_all(1);
        game.shake = 10.0f;
        game.mini_boss_active = 0;
        game.mini_boss_done   = 1;

        if (game.hp < game.max_hp) game.hp++;
        if (!game.build.no_reroll) game.rerolls++;

        /* 小首领清掉后重新起算：给玩家一段喘息再迎战大 BOSS */
        {
            float bw = 68.0f + 6.0f * (float)(game.stage - 1);
            if (bw > 90.0f) bw = 90.0f;
            game.stage_time = bw * 0.55f;
        }

        check_live_achievements();
        game_save_progress();

        /* 小首领奖励：先播轻量胜利过场，再弹中档卡三选一（不给传说/超武/遗物） */
        rogue_roll_boss_card_choices(1);
        game.boss_relic_pending = 0;
        game.reward_is_mini_card = 1;
        enter_reward_intro(STATE_LEVELUP, 0, 1.05f);
        return;
    }

    /* 击败 Boss：成就判定 + 顶级传说/超武专属强化 + 遗物二选一 */
    if (e->is_boss) {
        danmaku_clear_all(1);
        game.shake = 14.0f;
        game.boss_active = 0;
        game.total_boss_kills++;

        if (e->type == EN_BOSS_EGG)  unlock_achievement(ACH_BOSS_EGG);
        if (e->type == EN_BOSS_POOP) unlock_achievement(ACH_BOSS_POOP);
        if (!game.boss_took_hit)     unlock_achievement(ACH_NOHIT_BOSS);
        if (game.total_boss_kills >= 5) unlock_achievement(ACH_BOSS_5);

        /* 击败 Boss 胜利即时回复奖励：回 1 血、补 1 符卡、送 1 次重抽 */
        if (game.hp < game.max_hp) game.hp++;
        if (game.bombs < game.max_bombs) game.bombs++;
        if (!game.build.no_reroll) game.rerolls++;

        /* v1.3.6：金草莓结算——整关无伤且正携带金草莓，Boss 击败即收集 +5。
           （携带中受过伤会直接爆掉，所以能带到这里的一定整关无伤；
           stage_took_hit 是开局前就受伤的兜底检查。） */
        if (!game.stage_took_hit) {
            int bi;
            for (bi = 0; bi < STRAWBERRY_MAX; bi++) {
                Strawberry *bb = &game.berries[bi];
                if (bb->active && bb->golden && bb->carried) {
                    bb->active = 0;
                    bb->carried = 0;
                    collect_strawberry(1);
                    break;
                }
            }
        }
        /* v1.3.6：击败 Boss 掉落 2X 点经验球（X = BOSS_PHASE_XP 当关） */
        game_spawn_orb(e->x, e->y, ORB_XP, 2 * BOSS_PHASE_XP(game.stage));

        game.stage++;
        game.mini_boss_done   = 0;
        game.mini_pending     = 0;
        game.mini_boss_active = 0;
        game.stage_time      = 0.0f;
        game.pipes_passed    = 0;
        game.cur_pipe_gap    = game_stage_pipe_gap(game.stage);
        game.pipes_until_mob = (game.stage <= 2) ? 2 : 1;
        if (game.stage > game.best_stage)
            game.best_stage = game.stage;
        if (game.build.relic_has[RELIC_ETERNAL_BOMB])
            game.bombs = game.max_bombs;

        check_live_achievements();
        game_save_progress();

        /* v1.3.6：新 stage 草莓状态重置，金草莓在第一根柱子缺口刷新 */
        memset(game.berries, 0, sizeof(game.berries));
        game.berries_this_stage = 0;
        game.stage_took_hit     = 0;

        /* 重置下一阶段柱子入场 */
        reset_pipes();
        spawn_pipe(0);
        game.pipes[0].x = (float)(WIN_W + 100);
        g_spawn_cursor  = (float)(WIN_W + 100);
        spawn_golden_berry_for_stage();

        /* 先播 Boss 胜利过场，再弹 Boss 专属传说/超武卡三选一，选完再弹 Boss 遗物二选一 */
        rogue_roll_boss_card_choices(0);
        game.boss_relic_pending = 1;
        enter_reward_intro(STATE_LEVELUP, 1, 1.30f);
        return;
    }

    {
        /* 需求：按怪物强度分档掉落经验——梯队越高经验越多，同一梯队内血越厚给得越多 */
        int xp_val;
        int stars = enemy_dex_def(e->type)->stars;
        float heal_chance = 0.09f + game.build.heal_drop_bonus;
        switch (stars) {
        case 1:  xp_val = 4;  break;   /* T1 奶鼠 / 奶海豹 */
        case 2:  xp_val = 8;  break;   /* T2 奶蛇 / 奶狗 / 奶贼 / 奶鹅 */
        case 3:  xp_val = 13; break;   /* T3 奶猪 / 奶蚊 / 奶鸡 */
        case 4:  xp_val = 19; break;   /* T4 气球奶 / 斑马 / 奶牛 */
        default: xp_val = 23; break;
        }
        if (e->type == EN_MOUSE)      xp_val = 3;   /* 最弱先锋再压一档 */
        else if (e->type == EN_SEAL)  xp_val = 5;
        else if (e->type == EN_COW)   xp_val = 24;  /* 重甲奶牛最厚 */
        else if (e->type == EN_ZEBRA) xp_val = 21;
        else if (e->type == EN_BALLOON) xp_val = 20;

        game_spawn_orb(e->x, e->y, ORB_XP, xp_val);
        if (!game.build.no_heal_drop && game.hp < game.max_hp && game_rand01() < heal_chance)
            game_spawn_orb(e->x + 8.0f, e->y - 8.0f, ORB_HEAL, 1);
        else if (game.bird.pierce_buff < 12.0f && game_rand01() < 0.026f)
            game_spawn_orb(e->x - 8.0f, e->y - 10.0f, ORB_PIERCE, 12);
        /* v1.3.6 Buff 球：小怪约 5% 概率掉落火力 / 无敌 / 追踪三者之一 */
        if (game_rand01() < 0.05f)
            game_spawn_random_buff_orb(e->x, e->y - 12.0f);
    }
    check_live_achievements();
}

/* ---------------- 初始化与开始 ---------------- */

void game_init(void)
{
    int i;
    memset(&game.bird, 0, sizeof(game.bird));
    game.bird.y           = (float)SKY_H * 0.45f;
    game.bird.time_energy = 1.0f;

    game.skin_mask |= 1u;
    if (!game_skin_unlocked(game.skin))
        game.skin = 0;

    game.state               = STATE_READY;
    game.score               = 0;
    game.score_disp          = 0.0f;
    game.xp_disp             = 0.0f;
    game.xp_flash            = 0.0f;
    game.boss_hp_trail       = 1.0f;
    game.flash               = 0;
    game.speed               = SPEED;
    game.shake               = 0.0f;
    game.time                = 0.0f;
    game.stage               = 1;
    game.cur_pipe_gap        = game_stage_pipe_gap(1);
    game.pipes_until_mob     = 2;
    game.level               = 1;
    game.xp                  = 0;
    game.xp_need             = game_xp_need_for_level(1);
    game.levelups_since_blue = 0;
    game.levelup_is_pity     = 0;
    memset(game.berries, 0, sizeof(game.berries));
    game.berries_this_stage  = 0;
    game.stage_took_hit      = 0;
    game.shop_picked_card    = -1;
    game.show_shop           = 0;
    game.show_start_ask      = 0;
    game.shop_rarity         = -1;
    game.shop_choice_count   = 0;
    game.boss_active         = 0;
    game.boss_pending        = 0;
    game.mini_pending        = 0;
    game.mini_boss_active    = 0;
    game.mini_boss_done      = 0;
    game.boss_relic_pending  = 0;
    game.reward_is_boss_card = 0;
    game.reward_is_mini_card = 0;
    game.banner_timer        = 0.0f;
    game.hover_choice        = -1;
    game.hover_ui_btn        = UI_HIT_NONE;
    game.state_timer         = 0.0f;
    game.ui_input_lock       = 0.25f;
    game.roster_tab          = 0;
    game.roster_page         = 0;
    game.roster_tab_anim     = 1.0f;
    for (i = 0; i < 4; i++) {
        game.card_hover_anim[i] = 0.0f;
        game.btn_hover_anim[i]  = 0.0f;
    }

    memset(game.pbullets, 0, sizeof(game.pbullets));
    memset(game.orbs, 0, sizeof(game.orbs));
    memset(game.parts, 0, sizeof(game.parts));
    memset(game.bolts, 0, sizeof(game.bolts));
    g_ghost_cd = 0.0f; g_fever_cd = 0.0f; g_trail_tick = 0; g_prev_time_on = 0;
    vfx_reset();
    enemy_reset_all();
    danmaku_reset_all();
    reset_pipes();

    rogue_init_build(game.skin);
    spawn_pipe(0);
    game.pipes[0].x = (float)PIPE_FIRST;
    g_spawn_cursor  = (float)PIPE_FIRST;
}

static void game_start_now(void)
{
    int i;
    memset(&game.bird, 0, sizeof(game.bird));
    game.bird.y           = (float)SKY_H * 0.45f;
    game.bird.vy          = FLAP_VY * 0.65f;
    game.bird.flap_anim   = 1.0f;
    game.bird.time_energy = 1.0f;

    game.state               = STATE_PLAY;
    game.state_timer         = 0.0f;
    game.ui_input_lock       = 0.0f;
    game.show_tutorial       = 0;
    game.show_update_modal   = 0;
    game.score               = 0;
    game.score_disp          = 0.0f;
    game.xp_disp             = 0.0f;
    game.xp_flash            = 0.0f;
    game.boss_hp_trail       = 1.0f;
    game.flash               = 0;
    game.speed               = SPEED;
    game.shake               = 0.0f;
    game.fire_cool           = 0.18f;
    game.minion_cool         = 0.50f;
    game.lightning_timer     = 1.6f;
    game.enemy_spawn_cd      = 3.4f;
    game.stage               = 1;
    game.stage_time          = 0.0f;
    game.level               = 1;
    game.xp                  = 0;
    game.xp_need             = game_xp_need_for_level(1);
    game.levelups_since_blue = 0;
    game.levelup_is_pity     = 0;
    memset(game.berries, 0, sizeof(game.berries));
    game.berries_this_stage  = 0;
    game.stage_took_hit      = 0;
    game.show_shop           = 0;
    game.show_start_ask      = 0;
    game.shop_rarity         = -1;
    game.shop_choice_count   = 0;
    game.boss_active         = 0;
    game.boss_pending        = 0;
    game.mini_pending        = 0;
    game.mini_boss_active    = 0;
    game.mini_boss_done      = 0;
    game.boss_relic_pending  = 0;
    game.reward_is_boss_card = 0;
    game.reward_is_mini_card = 0;
    game.boss_took_hit       = 0;
    game.pipes_passed        = 0;
    game.pipes_for_tax       = 0;
    game.pipes_until_mob     = 2;
    game.cur_pipe_gap        = game_stage_pipe_gap(1);
    game.kills               = 0;
    game.graze_total         = 0;
    game.graze_counter_acc   = 0;
    game.graze_bomb_acc      = 0;
    game.crimson_acc         = 0;
    game.shot_counter        = 0;
    game.bomb_charge         = 0;
    game.bomb_fx             = 0.0f;
    game.shield_timer        = 0.0f;
    game.banner_timer        = 0.0f;
    game.hover_choice        = -1;
    game.hover_ui_btn        = UI_HIT_NONE;
    for (i = 0; i < 4; i++) {
        game.card_hover_anim[i] = 0.0f;
        game.btn_hover_anim[i]  = 0.0f;
    }

    memset(game.pbullets, 0, sizeof(game.pbullets));
    memset(game.orbs, 0, sizeof(game.orbs));
    memset(game.parts, 0, sizeof(game.parts));
    memset(game.bolts, 0, sizeof(game.bolts));
    g_ghost_cd = 0.0f; g_fever_cd = 0.0f; g_trail_tick = 0; g_prev_time_on = 0;
    vfx_reset();
    enemy_reset_all();
    danmaku_reset_all();
    reset_pipes();

    rogue_init_build(game.skin);
    /* v1.3.6：草莓商店已购的开局天赋带入本局（每局最多一个），用完即清 */
    if (game.shop_picked_card >= 0) {
        int sc = game.shop_picked_card;
        game.shop_picked_card = -1;
        rogue_apply_card(sc);
    }
    spawn_pipe(0);
    game.pipes[0].x = (float)(WIN_W + 60);
    g_spawn_cursor  = (float)(WIN_W + 60);
    spawn_golden_berry_for_stage();
    game_show_banner("STAGE 1", "", 1.4f);
}

static int roster_max_page(int tab)
{
    if (tab == 1) return (EN_TYPE_COUNT - 1) / 4;                  /* 17 怪，每页 4 条 -> 0..4 */
    if (tab == 2) return (7 + RELIC_COUNT + CARD_COUNT - 1) / 5;   /* 79 道具，每页 5 条 -> 0..15 */
    if (tab == 3) return (ACH_COUNT - 1) / 5;                      /* 12 成就，每页 5 条 -> 0..2 */
    return 0;
}

static void game_open_roster_now(int tab)
{
    game.state             = STATE_ROSTER;
    game.show_tutorial     = 0;
    game.show_update_modal = 0;
    game.roster_tab        = (tab >= 0 && tab <= 3) ? tab : 0;
    game.roster_page       = 0;
    game.roster_tab_anim   = 0.0f;
    game.egg_skin_taps     = 0;
    game.egg_ach_taps      = 0;
    game.state_timer       = 0.0f;
    game.ui_input_lock     = 0.24f;
    game.hover_ui_btn      = UI_HIT_NONE;
}

static void game_return_to_menu_now(void)
{
    game.state             = STATE_READY;
    game.show_tutorial     = 0;
    game.show_update_modal = 0;
    game.egg_skin_taps     = 0;
    game.egg_ach_taps      = 0;
    game.state_timer       = 0.0f;
    game.ui_input_lock     = 0.24f;
    game.hover_ui_btn      = UI_HIT_NONE;
    game.bird.y            = (float)SKY_H * 0.44f;
    game.bird.angle        = 0.0f;
    rogue_init_build(game.skin);
}

void game_start(void)
{
    start_wipe_action(1, 0, 0.76f);
}

void game_open_roster(int tab)
{
    sfx_play(SFX_CARD_PICK);
    start_wipe_action(2, tab, 0.72f);
}

void game_return_to_menu(void)
{
    sfx_play(SFX_CARD_PICK);
    start_wipe_action(3, 0, 0.72f);
}

void game_set_skin(int index)
{
    if (index < 0 || index >= SKIN_COUNT) return;
    if (!game_skin_unlocked(index)) return;
    game.skin = index;
    sfx_play(SFX_CARD_PICK);
    if (game.state == STATE_READY || game.state == STATE_ROSTER)
        rogue_init_build(game.skin);
    game_save_progress();
}

void game_set_focus(int down)
{
    game.bird.focus = down ? 1 : 0;
}

/* ---------------- 玩家操作：扇翅、符卡、选卡 ---------------- */

static float active_dmg_mult(void)
{
    float m = game.build.dmg_mult;
    if (game.bird.pipe_buff > 0.0f)
        m *= game.build.pipe_buff_mult;
    if (game.bird.bomb_after > 0.0f)
        m *= 2.0f;
    if (game.bird.frenzy_t > 0.0f)
        m *= 1.30f;
    if (game.bird.fire_buff > 0.0f)
        m *= 1.30f; /* v1.3.6 火力球：10 秒内所有攻击 +30% */
    return m;
}

void game_hold_input(int down)
{
    if (game.state != STATE_PLAY) {
        if (!down) {
            game.bird.holding   = 0;
            game.bird.hold_time = 0.0f;
            game.bird.charge_t  = 0.0f;
        }
        return;
    }

    if (down) {
        if (!game.bird.holding) {
            game_flap();
            game.bird.holding   = 1;
            game.bird.hold_time = 0.0f;
        }
    } else {
        if (game.skin == 2 && game.bird.charge_t >= 0.18f) {
            float p = game.bird.charge_t / 1.25f;
            float rad, dmg, spd;
            int clear_dm;
            if (p > 1.0f) p = 1.0f;
            rad      = 12.0f + 16.0f * p;
            dmg      = (3.2f + 7.6f * p) * active_dmg_mult() *
                       (1.0f + 0.30f * (float)(game.build.ways - 1));
            spd      = 580.0f + 150.0f * p;
            clear_dm = (p >= 0.72f) ? 1 : 0;
            game_spawn_pbullet((float)(BIRD_X + 28), game.bird.y,
                               spd, 0.0f, rad, dmg, 0x00F0FF, PB_CHARGE,
                               0.0f, 10, 0, game.build.split_cnt, clear_dm);
            vfx_on_muzzle_flash((float)(BIRD_X + 30), game.bird.y, 0x00F0FF);
            sfx_play(p >= 0.72f ? SFX_BOMB : SFX_CRIT);
            game.shake = 5.0f + 7.5f * p;
            if (p >= 0.72f)
                vfx_spawn_pop_text((float)(BIRD_X + 26), game.bird.y - 26.0f, "MAX CANNON!", 0x00F0FF, 1);
        }
        game.bird.holding   = 0;
        game.bird.hold_time = 0.0f;
        game.bird.charge_t  = 0.0f;
    }
}

void game_flap(void)
{
    if (game.state != STATE_PLAY)
        return;

    /* 低速显核模式扇翅更轻柔，方便精准穿弹幕缝 */
    game.bird.vy        = game.bird.focus ? (FLAP_VY * 0.72f) : FLAP_VY;
    game.bird.flap_anim = 1.0f;
    vfx_on_flap((float)BIRD_X, game.bird.y, game.bird.focus);
    sfx_play(SFX_FLAP);

    /* 「振翅冲击波」：按空格吹散贴身敌弹 */
    if (game.build.flap_wave_r > 0.0f && game.bird.flap_wave_cd <= 0.0f) {
        int i;
        float wr = game.build.flap_wave_r;
        danmaku_clear_radius((float)BIRD_X, game.bird.y, wr, 1);
        for (i = 0; i < ENEMY_MAX; i++) {
            Enemy *e = &game.enemies[i];
            float dx, dy;
            if (!e->active) continue;
            dx = e->x - (float)BIRD_X;
            dy = e->y - game.bird.y;
            if (dx * dx + dy * dy <= (wr + e->r) * (wr + e->r))
                enemy_hit(i, 1.2f * active_dmg_mult());
        }
        game.bird.flap_wave_cd = game.build.flap_wave_cd;
        game.bird.wave_vis     = 0.28f;
        game.bird.wave_vis_r   = wr;
        vfx_on_wing_crescent((float)BIRD_X, game.bird.y, wr);
    }

    /* 「俯冲龙息」：连续下坠 >= 0.45 秒后扇翅喷超大穿透龙息 */
    if (game.build.dive_breath_lv > 0 && game.bird.fall_time >= 0.45f) {
        float lv = (float)game.build.dive_breath_lv;
        game_spawn_pbullet((float)(BIRD_X + 26), game.bird.y,
                           440.0f, 0.0f, 13.0f + lv * 3.0f,
                           (3.2f + lv * 1.4f) * active_dmg_mult(),
                           0xFF9F1C, PB_BREATH, 0.0f, 6, 0, 0, 0);
        vfx_on_muzzle_flash((float)(BIRD_X + 26), game.bird.y, 0xFF9F1C);
        game.shake = 4.0f;
    }

    /* 超武「★风暴龙翼」：每次扇翅斩出月牙消弹风刃 */
    if (game.build.evo_storm) {
        game_spawn_pbullet((float)(BIRD_X + 24), game.bird.y,
                           360.0f, 0.0f, 22.0f,
                           2.6f * active_dmg_mult(),
                           0x5EF2D6, PB_BLADE, 0.0f, 4, 0, 0, 1);
        vfx_on_wing_crescent((float)BIRD_X, game.bird.y, 82.0f);
    }

    game.bird.fall_time = 0.0f;
}

static void execute_bomb(float extra_invuln)
{
    int cleared, i;
    float bomb_dmg = (18.0f + 5.0f * (float)game.stage) * game.build.bomb_dmg_mult;

    cleared = danmaku_clear_all(1);
    game.bomb_fx     = 0.55f;
    game.shake       = 13.0f;
    vfx_on_bomb_supernova((float)BIRD_X, game.bird.y);
    sfx_play(SFX_BOMB);
    if (game.bird.invuln < 1.8f + extra_invuln)
        game.bird.invuln = 1.8f + extra_invuln;
    if (game.build.bomb_after_dur > 0.0f)
        game.bird.bomb_after = game.build.bomb_after_dur;

    /* 全屏敌人高额符卡伤害 */
    for (i = 0; i < ENEMY_MAX; i++) {
        if (game.enemies[i].active && game.enemies[i].x < (float)(WIN_W + 40))
            enemy_hit(i, bomb_dmg);
    }

    /* 「星屑收割」：每清 8 颗弹发射追踪核弹 */
    if (game.build.bomb_nuke_step > 0) {
        int nukes = cleared / game.build.bomb_nuke_step;
        if (nukes > 10) nukes = 10;
        for (i = 0; i < nukes; i++) {
            float a = -0.8f + 1.6f * ((float)i / (float)(nukes > 1 ? nukes - 1 : 1));
            game_spawn_pbullet((float)(BIRD_X + 20), game.bird.y,
                               (float)cos(a) * 320.0f, (float)sin(a) * 320.0f,
                               11.0f, 4.2f * game.build.dmg_mult * game.build.bomb_dmg_mult,
                               0xFF477E, PB_NUKE, 6.5f, 0, 0, 0, 0);
        }
    }

    game_show_banner("THEURGIA", "星尘爆", 1.3f);
}

void game_use_bomb(void)
{
    int i;
    if (game.state != STATE_PLAY) return;
    if (game.bombs <= 0) return;
    game.bombs--;

    /* 通用符卡余威加成 */
    if (game.build.bomb_after_dur > 0.0f)
        game.bird.bomb_after = game.build.bomb_after_dur;

    switch (game.skin) {
    case 1: /* 薄荷青：苍蓝影时间（冻结敌弹与敌人 3.2s，双倍擦弹，结束碎弹反击） */
        game.bird.dark_hour_t = 2.3f;
        if (game.bird.invuln < 1.2f) game.bird.invuln = 1.2f;
        game.shake = 7.0f;
        vfx_on_timestop_pulse((float)BIRD_X, game.bird.y);
        vfx_on_cutin(0);
        sfx_play(SFX_BOMB);
        game_show_banner("DARK HOUR", "苍蓝影时间", 1.5f);
        break;

    case 2: /* 海洋蓝：海神终极龙息炮（2.2s 全屏贯穿高压激光融弹爆伤） */
        game.bird.laser_t    = 1.6f;
        game.bird.laser_tick = 0.0f;
        if (game.bird.invuln < 1.6f) game.bird.invuln = 1.6f;
        game.shake = 12.0f;
        vfx_on_cutin(0);
        vfx_on_muzzle_flash((float)(BIRD_X + 32), game.bird.y, 0x00F0FF);
        sfx_play(SFX_BOMB);
        game_show_banner("POSEIDON BEAM", "海神龙息炮", 1.5f);
        break;

    case 3: /* 樱花粉：绯樱镜界（2.6s 240px 樱花反弹结界，敌弹转追踪樱星） */
        game.bird.sakura_t = 1.9f;
        if (game.bird.invuln < 1.1f) game.bird.invuln = 1.1f;
        game.shake = 9.0f;
        vfx_on_wing_crescent((float)BIRD_X, game.bird.y, 200.0f);
        vfx_on_cutin(0);
        sfx_play(SFX_BOMB);
        for (i = 0; i < ENEMY_MAX; i++) {
            Enemy *e = &game.enemies[i];
            float dx, dy;
            if (!e->active) continue;
            dx = e->x - (float)BIRD_X;
            dy = e->y - game.bird.y;
            if (dx * dx + dy * dy <= 200.0f * 200.0f)
                enemy_hit(i, 5.5f * active_dmg_mult() * game.build.bomb_dmg_mult);
        }
        game_show_banner("SAKURA MIRROR", "绯樱镜界", 1.5f);
        break;

    case 4: /* 葡萄紫：紫微幻影舰队（2.5s 幻影齐射 + 落雷，护盾加成下调） */
        game.bird.phantom_t    = 2.5f;
        game.bird.phantom_tick = 0.0f;
        if (game.bird.invuln < 1.2f) game.bird.invuln = 1.2f;
        danmaku_clear_radius((float)BIRD_X, game.bird.y, 110.0f, 1);
        game.shake = 8.0f;
        vfx_on_cutin(0);
        sfx_play(SFX_LIGHTNING);
        game_show_banner("PHANTOM FLEET", "幻影舰队", 1.5f);
        break;

    case 5: /* 焦糖绿：糖心圣域（清弹范围/护盾/时长三项下调，保留霸体撞击特色） */
        game.bird.sanctuary_t = 2.6f;
        if (game.bird.invuln < 1.1f) game.bird.invuln = 1.1f;
        danmaku_clear_radius((float)BIRD_X, game.bird.y, 150.0f, 1);
        if (game.shields < game.build.shield_max + 1) game.shields++;
        if (game.hp < game.max_hp) {
            game.hp++;
            rogue_recalc_build();
            vfx_spawn_pop_text((float)BIRD_X, game.bird.y - 26.0f, "HP +1", 0x28F5A8, 1);
        } else {
            game.bird.frenzy_t = 3.0f;
            vfx_spawn_pop_text((float)BIRD_X, game.bird.y - 26.0f, "ATK +30%", 0xFFE824, 1);
        }
        game.shake = 10.0f;
        vfx_on_cutin(0);
        sfx_play(SFX_BOMB);
        game_show_banner("SANCTUARY", "糖心圣域", 1.5f);
        break;

    default: /* 经典黄：星尘爆 */
        execute_bomb(0.0f);
        break;
    }
}

void game_pick_choice(int slot_idx)
{
    if (game.ui_input_lock > 0.0f) return;
    if (slot_idx < 0 || slot_idx >= game.choice_count)
        return;
    sfx_play(SFX_CARD_PICK);
    if (game.state == STATE_LEVELUP) {
        rogue_apply_card(game.choices[slot_idx]);
        game.levelup_is_pity = 0; /* v1.3.6 保底局已结算（选卡即消耗） */
        if (game.boss_relic_pending) {
            game.boss_relic_pending  = 0;
            game.reward_is_boss_card = 0;
    game.reward_is_mini_card = 0;
            rogue_roll_relic_choices();
            if (game.choice_count > 0) {
                enter_reward_intro(STATE_RELIC, 0, 1.00f);
                return;
            }
            game.state       = STATE_PLAY;
            game.state_timer = 0.0f;
            game.bird.invuln = 1.2f;
            trigger_transition(0.22f);
            game_show_banner("NEXT STAGE", "", 1.4f);
            return;
        }
        game.reward_is_boss_card = 0;
    game.reward_is_mini_card = 0;
        game.state               = STATE_PLAY;
        game.state_timer         = 0.0f;
        game.bird.invuln         = (game.bird.invuln < 0.7f) ? 0.7f : game.bird.invuln;
        trigger_transition(0.20f);
    } else if (game.state == STATE_RELIC) {
        rogue_apply_relic(game.choices[slot_idx]);
        game.state       = STATE_PLAY;
        game.state_timer = 0.0f;
        game.bird.invuln = 1.2f;
        trigger_transition(0.24f);
        game_show_banner("NEXT STAGE", "", 1.4f);
    }
}

void game_reroll_choices(void)
{
    int i;
    if (game.ui_input_lock > 0.0f) return;
    if (game.state != STATE_LEVELUP) return;
    if (game.build.no_reroll || game.rerolls <= 0) return;
    game.rerolls--;
    sfx_play(SFX_CARD_PICK);
    if (game.reward_is_boss_card)
        rogue_roll_boss_card_choices(0);
    else if (game.reward_is_mini_card)
        rogue_roll_boss_card_choices(1);
    else
        rogue_roll_levelup_choices();
    game.state_timer   = 0.0f;
    game.ui_input_lock = 0.25f;
    for (i = 0; i < 4; i++) game.card_hover_anim[i] = 0.0f;
}

void game_skip_choice(void)
{
    if (game.ui_input_lock > 0.0f) return;
    sfx_play(SFX_CARD_PICK);
    if (game.state == STATE_LEVELUP) {
        game_add_bomb_charge(25);
        game.score += 50;
        game.levelup_is_pity = 0; /* v1.3.6 保底局已结算（跳过即放弃本次保底） */
        if (game.boss_relic_pending) {
            game.boss_relic_pending  = 0;
            game.reward_is_boss_card = 0;
    game.reward_is_mini_card = 0;
            rogue_roll_relic_choices();
            if (game.choice_count > 0) {
                enter_reward_intro(STATE_RELIC, 0, 1.00f);
                return;
            }
        }
        game.reward_is_boss_card = 0;
    game.reward_is_mini_card = 0;
        game.state               = STATE_PLAY;
        game.state_timer         = 0.0f;
        game.bird.invuln         = 0.6f;
        trigger_transition(0.20f);
    } else if (game.state == STATE_RELIC) {
        game.state       = STATE_PLAY;
        game.state_timer = 0.0f;
        game.bird.invuln = 1.0f;
        trigger_transition(0.20f);
    }
}

/* ---------------- 严格按钮命中交互（禁止点周围误触！） ---------------- */

void game_handle_ui_hover(int cx, int cy)
{
    if (game.state == STATE_LEVELUP || game.state == STATE_RELIC) {
        int hit = render_choice_hit_test(cx, cy);
        game.hover_choice = (hit >= 0) ? hit : -1;
        game.hover_ui_btn = (hit < -1) ? hit : UI_HIT_NONE;
    } else if (game.state == STATE_READY || game.state == STATE_OVER || game.state == STATE_ROSTER) {
        game.hover_ui_btn = render_ui_hit_test(cx, cy);
    }
}

void game_handle_ui_click(int cx, int cy)
{
    int hit;
    if (game.trans_timer > 0.0f && !game.trans_switched) {
        return; /* 三色转场遮蔽期间禁止重复点击 */
    }
    if (game.state == STATE_REWARD_INTRO) {
        /* 奖励过场演出期间绝对忽略点击，彻底杜绝误触 */
        return;
    }
    if (game.state == STATE_PLAY) {
        game_flap();
        return;
    }
    if (game.ui_input_lock > 0.0f) {
        return;
    }

    if (game.state == STATE_LEVELUP || game.state == STATE_RELIC) {
        hit = render_choice_hit_test(cx, cy);
        if (hit >= 0) {
            game.btn_flash_id    = hit;
            game.btn_flash_timer = 0.16f;
            game_pick_choice(hit);
        } else if (hit == UI_HIT_REROLL) {
            game.btn_flash_id    = hit;
            game.btn_flash_timer = 0.16f;
            game_reroll_choices();
        } else if (hit == UI_HIT_SKIP) {
            game.btn_flash_id    = hit;
            game.btn_flash_timer = 0.16f;
            game_skip_choice();
        }
        return;
    }

    hit = render_ui_hit_test(cx, cy);
    if (hit == UI_HIT_NONE)
        return; /* 必须点到具体按钮，点空白区域一律无反应！ */

    game.btn_flash_id    = hit;
    game.btn_flash_timer = 0.16f;

    if (game.state == STATE_READY) {
        if (game.show_tutorial) {
            if (hit == UI_HIT_TUTORIAL_OK) {
                game.tutorial_seen = 1;
                game.show_tutorial = 0;
                game_save_progress();
                sfx_play(SFX_CARD_PICK);
                game_try_start();
            }
            return;
        }
        if (game.show_update_modal) {
            if (hit == UI_HIT_UPDATE_CLOSE) {
                game.show_update_modal = 0;
                sfx_play(SFX_CARD_PICK);
            } else if (hit == UI_HIT_UPDATE_GO) {
                sfx_play(SFX_CARD_PICK);
                if (game.update_status == UPD_AVAILABLE) {
                    platform_start_update();
                } else if (game.update_status != UPD_CHECKING &&
                           game.update_status != UPD_DOWNLOADING) {
                    platform_check_update();
                }
            }
            return;
        }
        /* 开局询问框打开时只认框里的两个按钮，点框外无反应 */
        if (game.show_start_ask) {
            if (hit == UI_HIT_ASK_SHOP) {
                game.show_start_ask = 0;
                game_shop_toggle();
                sfx_play(SFX_CARD_PICK);
            } else if (hit == UI_HIT_ASK_START) {
                game.show_start_ask = 0;
                sfx_play(SFX_CARD_PICK);
                game_start();
            }
            return;
        }
        if (game.show_shop) {
            if (hit == UI_HIT_SHOP_CLOSE) {
                game_shop_close();
                sfx_play(SFX_CARD_PICK);
            } else if (hit >= UI_HIT_SHOP_TIER_BASE && hit < UI_HIT_SHOP_TIER_BASE + 4) {
                game_shop_pick_tier(hit - UI_HIT_SHOP_TIER_BASE);
            } else if (hit == UI_HIT_SHOP_REROLL) {
                game_shop_reroll();
            } else if (hit >= UI_HIT_SHOP_PICK_BASE && hit < UI_HIT_SHOP_PICK_BASE + 3) {
                game_shop_pick_choice(hit - UI_HIT_SHOP_PICK_BASE);
            }
            return;
        }
        if (hit == UI_HIT_SHOP) {
            game_shop_toggle();
            sfx_play(SFX_CARD_PICK);
        } else if (hit == UI_HIT_START) {
            sfx_play(SFX_CARD_PICK);
            game_try_start();
        } else if (hit == UI_HIT_ROSTER) {
            game_open_roster(0);
        } else if (hit == UI_HIT_UPDATE) {
            sfx_play(SFX_CARD_PICK);
            game.show_update_modal = 1;
            game.update_modal_anim = 0.0f;
            game.ui_input_lock     = 0.20f;
            if (game.update_status == UPD_IDLE || game.update_status == UPD_ERROR)
                platform_check_update();
        } else if (hit == UI_HIT_MUTE) {
            sfx_toggle_mute();
        }
    } else if (game.state == STATE_OVER) {
        if (hit == UI_HIT_RETRY) {
            sfx_play(SFX_CARD_PICK);
            game_start();
        } else if (hit == UI_HIT_TO_MENU) {
            game_return_to_menu();
        }
    } else if (game.state == STATE_ROSTER) {
        if (hit == UI_HIT_BACK) {
            game_return_to_menu();
        } else if (hit == UI_HIT_TAB_SKIN || hit == UI_HIT_TAB_MOB ||
                   hit == UI_HIT_TAB_ITEM || hit == UI_HIT_TAB_ACH) {
            int nt = (hit == UI_HIT_TAB_SKIN) ? 0 :
                     ((hit == UI_HIT_TAB_MOB) ? 1 : ((hit == UI_HIT_TAB_ITEM) ? 2 : 3));

            /* 隐藏彩蛋计数：角色标签连点 6 次 -> 成就标签连点 7 次 */
            if (nt == 0) {
                game.egg_skin_taps++;
                if (game.egg_skin_taps > 6) game.egg_skin_taps = 6;
                if (game.egg_skin_taps < 6) game.egg_ach_taps = 0;
            } else if (nt == 3) {
                if (game.egg_skin_taps >= 6) {
                    game.egg_ach_taps++;
                    if (game.egg_ach_taps >= 7) {
                        unlock_all_skins_easter_egg();
                        game.roster_tab      = 0;
                        game.roster_page     = 0;
                        game.roster_tab_anim = 0.0f;
                        game.ui_input_lock   = 0.40f;
                        return;
                    }
                } else {
                    game.egg_ach_taps = 0;
                }
            } else {
                game.egg_skin_taps = 0;
                game.egg_ach_taps  = 0;
            }

            if (game.roster_tab != nt) {
                game.roster_tab      = nt;
                game.roster_page     = 0;
                game.roster_tab_anim = 0.0f;
                sfx_play(SFX_CARD_PICK);
            }
        } else if (hit == UI_HIT_PAGE_PREV) {
            if (game.roster_page > 0) {
                game.roster_page--;
                game.roster_tab_anim = 0.0f;
                sfx_play(SFX_CARD_PICK);
            }
        } else if (hit == UI_HIT_PAGE_NEXT) {
            if (game.roster_page < roster_max_page(game.roster_tab)) {
                game.roster_page++;
                game.roster_tab_anim = 0.0f;
                sfx_play(SFX_CARD_PICK);
            }
        } else if (hit >= UI_HIT_SKIN_BASE && hit < UI_HIT_SKIN_BASE + SKIN_COUNT) {
            int s = hit - UI_HIT_SKIN_BASE;
            if (game_skin_unlocked(s)) {
                game_set_skin(s);
            } else {
                sfx_play(SFX_DAMAGE);
            }
        }
    }
}

/* ---------------- 受击、护盾、决死、复活与撞柱保护 ---------------- */

static void bounce_bird_to_safe_gap(void)
{
    int i;
    float target_y = (float)SKY_H * 0.45f;
    for (i = 0; i < PIPE_COUNT; i++) {
        Pipe *p = &game.pipes[i];
        if (!p->active) continue;
        if (p->x - 30.0f <= (float)BIRD_X && p->x + (float)PIPE_W + 30.0f >= (float)BIRD_X) {
            target_y = p->gap_top + (p->gap_h > 40.0f ? p->gap_h : (float)PIPE_GAP) * 0.5f;
            break;
        }
    }
    game.bird.y  = game.bird.y * 0.45f + target_y * 0.55f;
    game.bird.vy = -120.0f;
}

static void trigger_shield_or_hit_blast(void)
{
    int i;
    float r = game.build.evo_fortress ? 900.0f : game.build.shield_blast_r;
    if (r <= 0.0f) return;
    if (game.build.evo_fortress) {
        danmaku_clear_all(1);
        game_add_bomb_charge(20);
    } else {
        danmaku_clear_radius((float)BIRD_X, game.bird.y, r, 1);
    }
    for (i = 0; i < ENEMY_MAX; i++) {
        Enemy *e = &game.enemies[i];
        float dx, dy;
        if (!e->active) continue;
        dx = e->x - (float)BIRD_X;
        dy = e->y - game.bird.y;
        if (dx * dx + dy * dy <= r * r)
            enemy_hit(i, 4.5f * game.build.dmg_mult);
    }
    game.shake = 9.0f;
}

void game_damage_player(int from_pipe)
{
    if (game.state != STATE_PLAY) return;
    /* v1.3.6 无敌球：5 秒内不会掉护盾和血量（也不算受伤，草莓不爆） */
    if (game.bird.buff_invuln > 0.0f) return;
    if (game.bird.invuln > 0.0f) {
        if (from_pipe) bounce_bird_to_safe_gap();
        return;
    }

    /* 1. 东方「决死结界」：中弹瞬间自动消耗 Bomb 免伤 */
    if (!from_pipe && game.build.auto_bomb_lv > 0 && game.bombs > 0) {
        game.bombs--;
        execute_bomb(game.build.auto_bomb_lv >= 2 ? 0.8f : 0.0f);
        game_show_banner("AUTO BOMB", "决死结界", 1.2f);
        return;
    }

    /* 2. 糖衣护盾抵挡（掉盾也算受伤：草莓爆掉，本 stage 无伤作废） */
    if (game.shields > 0) {
        game.shields--;
        strawberry_on_damage();
        game.bird.invuln = 1.2f + game.build.invuln_bonus * 0.5f;
        vfx_on_shield_break((float)BIRD_X, game.bird.y);
        sfx_play(SFX_SHIELD_BREAK);
        danmaku_clear_radius((float)BIRD_X, game.bird.y, 120.0f, 1);
        trigger_shield_or_hit_blast();
        if (from_pipe) bounce_bird_to_safe_gap();
        game.shake = 10.0f;
        return;
    }

    /* 3. 扣除 1 点生命 */
    if (game.boss_active || game.mini_boss_active)
        game.boss_took_hit = 1;
    strawberry_on_damage();
    game.hp--;
    vfx_on_player_damage((float)BIRD_X, game.bird.y, from_pipe);
    sfx_play(SFX_DAMAGE);
    rogue_recalc_build(); /* 更新狂暴龙魂等残血加成 */

    if (game.hp <= 0) {
        /* 「不死糖心」复活甲 */
        if (game.build.revive_ready) {
            game.build.revive_ready = 0;
            game.hp = (game.max_hp >= 2) ? 2 : game.max_hp;
            game.bird.invuln = 3.0f;
            danmaku_clear_all(1);
            if (from_pipe) bounce_bird_to_safe_gap();
            game.shake = 14.0f;
            rogue_recalc_build();
            game_show_banner("REVIVE", "不死糖心", 1.8f);
            return;
        }

        /* 彻底阵亡：结算存档 + P3R 过场防误触锁 */
        game.hp            = 0;
        game.state         = STATE_OVER;
        game.state_timer   = 0.0f;
        game.ui_input_lock = 0.55f;
        game.hover_ui_btn  = UI_HIT_NONE;
        game.score_disp    = 0.0f;
        game.shake         = 10.0f;
        trigger_transition(0.32f);
        check_live_achievements();
        if (game.score > game.best) {
            game.best  = game.score;
            game.flash = 120;
        }
        if (game.stage > game.best_stage)
            game.best_stage = game.stage;
        game_save_progress();
        return;
    }

    /* 扣血未死：无敌 + 局部消弹 + 撞柱轻弹回安全高度 */
    game.bird.invuln = 1.5f + game.build.invuln_bonus;
    danmaku_clear_radius((float)BIRD_X, game.bird.y, 140.0f, 0);
    trigger_shield_or_hit_blast();
    if (from_pipe) bounce_bird_to_safe_gap();
    game.shake = 18.0f;
}

/* ---------------- 自动射击、子机与锁头雷云 ---------------- */

static void auto_fire_main(void)
{
    int ways = game.build.ways;
    int i;
    float dmg    = 1.0f * active_dmg_mult();
    float hom    = game.build.homing_turn;
    if (game.bird.homing_buff > 0.0f && hom < 5.0f) hom = 5.0f; /* v1.3.6 追踪球 */
    float rad    = 6.5f * game.build.bullet_scale;
    int   col    = (game.bird.pierce_buff > 0.0f) ? 0xC06BFF :
                   ((game.bird.bomb_after > 0.0f) ? 0xFFE66D : 0xFFDC64);
    int   pierce = game.build.pierce_lv ? 4 : 0;
    float bx     = (float)(BIRD_X + 24);
    float by     = game.bird.y;

    /* 海洋蓝在长按蓄力炮或释放激光时暂停普通射击 */
    if (game.skin == 2 && (game.bird.charge_t > 0.04f || game.bird.laser_t > 0.0f))
        return;

    if (game.skin == 1) {
        /* 薄荷青：轻快高速青芒连射 */
        col = (game.bird.pierce_buff > 0.0f) ? 0xC06BFF : 0x28F5E0;
        vfx_on_muzzle_flash(bx + 6.0f, by, col);
        sfx_play(SFX_SHOOT);
        for (i = 0; i < ways; i++) {
            float off = ((float)i - (float)(ways - 1) * 0.5f) * 0.09f;
            float spd = 610.0f;
            game_spawn_pbullet(bx, by, (float)cos(off) * spd, (float)sin(off) * spd,
                               rad * 0.88f, dmg * 0.86f, col, PB_STAR,
                               hom, pierce, game.build.bounce_lv,
                               game.build.split_cnt, 0);
        }
    } else if (game.skin == 2) {
        /* 海洋蓝：平时射轻型水泡牵制弹，核心靠长按蓄力贯穿炮输出 */
        col = (game.bird.pierce_buff > 0.0f) ? 0xC06BFF : 0x55D4FF;
        vfx_on_muzzle_flash(bx + 6.0f, by, col);
        sfx_play(SFX_SHOOT);
        for (i = 0; i < ways; i++) {
            float off = ((float)i - (float)(ways - 1) * 0.5f) * 0.11f;
            float spd = 490.0f;
            game_spawn_pbullet(bx, by, (float)cos(off) * spd, (float)sin(off) * spd,
                               rad * 0.85f, dmg * 0.68f, col, PB_NORMAL,
                               hom, pierce, game.build.bounce_lv,
                               game.build.split_cnt, 0);
        }
    } else if (game.skin == 3) {
        /* 樱花粉：近中程三连樱花高爆散弹（射程短、近身爆发极强） */
        int sways = ways + 2;
        col = (game.bird.pierce_buff > 0.0f) ? 0xC06BFF : 0xFF70B8;
        vfx_on_muzzle_flash(bx + 6.0f, by, col);
        sfx_play(SFX_SHOOT);
        for (i = 0; i < sways; i++) {
            float off = ((float)i - (float)(sways - 1) * 0.5f) * 0.19f;
            float spd = 410.0f;
            int slot_prev = 0;
            (void)slot_prev;
            game_spawn_pbullet(bx, by, (float)cos(off) * spd, (float)sin(off) * spd,
                               rad * 1.05f, dmg * 0.82f, col, PB_STAR,
                               hom * 0.5f, pierce, game.build.bounce_lv,
                               game.build.split_cnt, 0);
            /* 缩短散弹生命周期强化近中程定位 */
            {
                int k;
                for (k = PBULLET_MAX - 1; k >= 0; k--) {
                    if (game.pbullets[k].active && game.pbullets[k].type == PB_STAR &&
                        game.pbullets[k].life > 2.15f) {
                        game.pbullets[k].life = 0.72f;
                        break;
                    }
                }
            }
        }
    } else if (game.skin == 4) {
        /* 葡萄紫：不射传统直线主弹，由环绕浮游子机发射高追踪紫星弹 */
        int m = game.build.minions;
        int shots = (m > ways) ? m : ways;
        if (shots < 2) shots = 2;
        col = (game.bird.pierce_buff > 0.0f) ? 0x00F0FF : 0xC06BFF;
        sfx_play(SFX_SHOOT);
        for (i = 0; i < shots; i++) {
            float ang = game.time * 2.9f + (6.2832f * (float)i) / (float)shots;
            float mx = (float)BIRD_X + (float)cos(ang) * 38.0f;
            float my = by + (float)sin(ang) * 38.0f;
            int tid = enemy_find_nearest(mx, my, -1);
            float vx = 430.0f, vy = 0.0f;
            if (tid >= 0) {
                float a = (float)atan2((double)(game.enemies[tid].y - my),
                                       (double)(game.enemies[tid].x - mx));
                vx = (float)cos(a) * 440.0f;
                vy = (float)sin(a) * 440.0f;
            }
            game_spawn_pbullet(mx, my, vx, vy, rad * 0.85f, dmg * 0.74f, col, PB_STAR,
                               5.6f + hom, pierce, game.build.bounce_lv,
                               game.build.split_cnt, 0);
        }
    } else if (game.skin == 5) {
        /* 焦糖绿：轻型牵制绿糖弹，主打下坠铁头撞击必杀 */
        col = (game.bird.pierce_buff > 0.0f) ? 0xC06BFF : 0x5EE878;
        vfx_on_muzzle_flash(bx + 6.0f, by, col);
        sfx_play(SFX_SHOOT);
        for (i = 0; i < ways; i++) {
            float off = ((float)i - (float)(ways - 1) * 0.5f) * 0.12f;
            float spd = 450.0f;
            game_spawn_pbullet(bx, by, (float)cos(off) * spd, (float)sin(off) * spd,
                               rad * 0.82f, dmg * 0.60f, col, PB_NORMAL,
                               hom, pierce, game.build.bounce_lv,
                               game.build.split_cnt, 0);
        }
    } else {
        /* 经典黄：传统均衡自动连射糖弹 */
        vfx_on_muzzle_flash(bx + 6.0f, by, col);
        sfx_play(SFX_SHOOT);
        for (i = 0; i < ways; i++) {
            float off = ((float)i - (float)(ways - 1) * 0.5f) * 0.11f;
            float spd = 520.0f;
            game_spawn_pbullet(bx, by, (float)cos(off) * spd, (float)sin(off) * spd,
                               rad, dmg, col, PB_NORMAL,
                               hom, pierce, game.build.bounce_lv,
                               game.build.split_cnt, 0);
        }
    }

    /* 上下斜射副弹 */
    if (game.build.diag_lv >= 1) {
        float ang1 = 0.58f;
        game_spawn_pbullet(bx - 4.0f, by, (float)cos(ang1) * 470.0f, -(float)sin(ang1) * 470.0f,
                           rad * 0.85f, dmg * 0.8f, 0xFFAE42, PB_NORMAL,
                           hom * 0.6f, pierce, game.build.bounce_lv, 0, 0);
        game_spawn_pbullet(bx - 4.0f, by, (float)cos(ang1) * 470.0f,  (float)sin(ang1) * 470.0f,
                           rad * 0.85f, dmg * 0.8f, 0xFFAE42, PB_NORMAL,
                           hom * 0.6f, pierce, game.build.bounce_lv, 0, 0);
    }
    if (game.build.diag_lv >= 2) {
        float ang2 = 0.92f;
        game_spawn_pbullet(bx - 6.0f, by, (float)cos(ang2) * 450.0f, -(float)sin(ang2) * 450.0f,
                           rad * 0.8f, dmg * 0.75f, 0xFFAE42, PB_NORMAL,
                           hom * 0.6f, pierce, game.build.bounce_lv, 0, 0);
        game_spawn_pbullet(bx - 6.0f, by, (float)cos(ang2) * 450.0f,  (float)sin(ang2) * 450.0f,
                           rad * 0.8f, dmg * 0.75f, 0xFFAE42, PB_NORMAL,
                           hom * 0.6f, pierce, game.build.bounce_lv, 0, 0);
    }

    /* 每 5 轮掷出糖果回旋镖 */
    game.shot_counter++;
    if (game.build.boomerang_lv > 0 && game.shot_counter % 5 == 0) {
        int b;
        for (b = 0; b < game.build.boomerang_lv; b++) {
            float vy = (b == 0) ? -45.0f : 45.0f;
            game_spawn_pbullet(bx, by, 430.0f, vy, 11.0f, 1.5f * dmg,
                               0xFF66B2, PB_BOOMERANG, 0.0f, 8, 0, 0, 0);
        }
    }
}

static void fire_minions(void)
{
    int m = game.build.minions;
    int i;
    /* v1.3.6 子机伤害降为原值 30%（MINION_DMG_MULT）：环绕 / 聚焦 /
       大舰队光束三路共用此 dmg，系数只乘一次。主炮不动。 */
    float dmg = 0.75f * active_dmg_mult() * MINION_DMG_MULT;
    int focused = (game.bird.focus && (game.build.focus_array || game.build.evo_fleet));

    for (i = 0; i < m; i++) {
        float mx, my;
        if (focused) {
            mx = (float)BIRD_X + 36.0f;
            my = game.bird.y + ((float)i - (float)(m - 1) * 0.5f) * 20.0f;
            if (game.build.evo_fleet) {
                /* 超武「★奶龙大舰队」：低速聚束发射贯穿糖霜光束 */
                game_spawn_pbullet(mx + 10.0f, my, 760.0f, 0.0f, 7.0f,
                                   dmg * 1.65f, 0x66F7FF, PB_BEAM,
                                   0.0f, 6, 0, 0, 0);
            } else {
                game_spawn_pbullet(mx + 8.0f, my, 580.0f, 0.0f, 5.5f,
                                   dmg * 1.35f, 0x80F0FF, PB_STAR,
                                   0.0f, 0, 0, 0, 0);
            }
        } else {
            float ang = game.time * 2.8f + (6.2832f * (float)i) / (float)m;
            int tid;
            float vx = 440.0f, vy = 0.0f;
            mx = (float)BIRD_X + (float)cos(ang) * 38.0f;
            my = game.bird.y + (float)sin(ang) * 38.0f;
            tid = enemy_find_nearest(mx, my, -1);
            if (tid >= 0) {
                float a = (float)atan2((double)(game.enemies[tid].y - my),
                                       (double)(game.enemies[tid].x - mx));
                vx = (float)cos(a) * 450.0f;
                vy = (float)sin(a) * 450.0f;
            }
            game_spawn_pbullet(mx, my, vx, vy, 5.0f, dmg,
                               0xA6F7FF, PB_STAR, 4.5f, 0, 0, 0, 0);
        }
    }
}

/* ---------------- 碰撞辅助与玩家子弹更新 ---------------- */

static int circle_hits_rect(float cx, float cy, float r,
                            float left, float top, float right, float bottom)
{
    float nx = cx, ny = cy, dx, dy;
    if (nx < left)   nx = left;
    if (nx > right)  nx = right;
    if (ny < top)    ny = top;
    if (ny > bottom) ny = bottom;
    dx = cx - nx;
    dy = cy - ny;
    return (dx * dx + dy * dy) < (r * r);
}

static int check_pipe_collision_bird(void)
{
    int i;
    float bx = (float)BIRD_X;
    float by = game.bird.y;
    for (i = 0; i < PIPE_COUNT; i++) {
        Pipe *p = &game.pipes[i];
        float left, right;
        if (!p->active) continue;
        left  = p->x;
        right = p->x + (float)PIPE_W;
        if (circle_hits_rect(bx, by, (float)BIRD_R, left, -1000.0f, right, p->gap_top))
            return 1;
        if (circle_hits_rect(bx, by, (float)BIRD_R, left,
                             p->gap_top + (p->gap_h > 40.0f ? p->gap_h : (float)PIPE_GAP),
                             right, 1000.0f))
            return 1;
    }
    return 0;
}

static void update_pbullets(float dt)
{
    int i, k;
    for (i = 0; i < PBULLET_MAX; i++) {
        PBullet *b = &game.pbullets[i];
        float prev_x;
        if (!b->active) continue;

        b->life -= dt;
        b->spin += dt * 12.0f;
        if (b->life <= 0.0f) { b->active = 0; continue; }

        /* 回旋镖：向右减速后往左折返 */
        if (b->type == PB_BOOMERANG) {
            b->vx -= 440.0f * dt;
        } else if (b->homing > 0.0f) {
            int tid = enemy_find_nearest(b->x, b->y, b->last_hit_id);
            if (tid >= 0) {
                float cur_a  = (float)atan2((double)b->vy, (double)b->vx);
                float want_a = (float)atan2((double)(game.enemies[tid].y - b->y),
                                            (double)(game.enemies[tid].x - b->x));
                float diff   = want_a - cur_a;
                float spd    = (float)sqrt((double)(b->vx * b->vx + b->vy * b->vy));
                float max_turn = b->homing * dt;
                while (diff >  3.14159f) diff -= 6.28318f;
                while (diff < -3.14159f) diff += 6.28318f;
                if (diff >  max_turn) diff =  max_turn;
                if (diff < -max_turn) diff = -max_turn;
                cur_a += diff;
                b->vx = (float)cos(cur_a) * spd;
                b->vy = (float)sin(cur_a) * spd;
            }
        }

        prev_x = b->x;
        b->x += b->vx * dt;
        b->y += b->vy * dt;

        /* #7 玩家子弹能量流光尾迹 */
        if (((g_trail_tick + i) & 1) == 0) {
            int tcol = (b->type == PB_NORMAL) ? 0x00E5FF : b->color;
            float tr = (b->type == PB_BEAM || b->type == PB_BREATH) ? (b->r * 0.65f) : 3.5f;
            vfx_spawn_trail(b->x - b->vx * 0.015f, b->y - b->vy * 0.015f,
                            tr, tcol, 0.13f);
        }

        if (b->x < -60.0f || b->x > (float)(WIN_W + 70) ||
            b->y < -60.0f || b->y > (float)(SKY_H + 50)) {
            b->active = 0;
            continue;
        }

        /* 超武「★风暴龙翼」风刃切碎路径上敌弹 */
        if (b->clear_danmaku)
            danmaku_clear_radius(b->x, b->y, b->r + 10.0f, 1);

        /* 撞柱子：绝不打碎柱子！穿墙弹buff / 蓄力炮 / 穿透词条可直接穿墙，否则反弹或溅火花 */
        if (game.bird.pierce_buff <= 0.0f && b->pierce <= 0 &&
            b->type != PB_NUKE && b->type != PB_BOOMERANG && b->type != PB_CHARGE) {
            int blocked = 0;
            for (k = 0; k < PIPE_COUNT; k++) {
                Pipe *p = &game.pipes[k];
                float left, right, gh;
                int hit_top, hit_bot;
                if (!p->active) continue;
                left    = p->x;
                right   = p->x + (float)PIPE_W;
                gh      = (p->gap_h > 40.0f) ? p->gap_h : (float)PIPE_GAP;
                hit_top = circle_hits_rect(b->x, b->y, b->r * 0.7f, left, -1000.0f, right, p->gap_top);
                hit_bot = circle_hits_rect(b->x, b->y, b->r * 0.7f, left,
                                           p->gap_top + gh, right, 1000.0f);
                if (hit_top || hit_bot) {
                    float nx = (prev_x < left) ? -1.0f : ((prev_x > right) ? 1.0f : 0.0f);
                    float ny = (nx == 0.0f) ? (hit_top ? 1.0f : -1.0f) : 0.0f;
                    vfx_on_pipe_ricochet(b->x, b->y, nx, ny, b->bounce_left > 0);
                    sfx_play(SFX_RICOCHET);
                    if (b->bounce_left > 0) {
                        b->bounce_left--;
                        if (game.build.bounce_lv >= 2)
                            b->dmg *= 1.30f;
                        if (prev_x < left || prev_x > right) {
                            b->vx = -b->vx;
                            b->x  = prev_x;
                        } else {
                            b->vy = -b->vy;
                        }
                        /* 超武「★虹彩弹射矩阵」：反弹一分为二！ */
                        if (game.build.evo_matrix) {
                            float ang = (float)atan2((double)b->vy, (double)b->vx);
                            float spd = (float)sqrt((double)(b->vx * b->vx + b->vy * b->vy));
                            game_spawn_pbullet(b->x, b->y,
                                               (float)cos(ang + 0.25f) * spd,
                                               (float)sin(ang + 0.25f) * spd,
                                               b->r * 0.9f, b->dmg * 0.85f,
                                               0xFF7AE5, PB_STAR, 0.0f, 0, 0, 0, 0);
                            b->vx = (float)cos(ang - 0.25f) * spd;
                            b->vy = (float)sin(ang - 0.25f) * spd;
                        }
                    } else {
                        b->active = 0;
                        blocked   = 1;
                    }
                    break;
                }
            }
            if (blocked) continue;
        }

        /* 命中敌人 */
        for (k = 0; k < ENEMY_MAX; k++) {
            Enemy *e = &game.enemies[k];
            float dx, dy, hr;
            if (!e->active || e->id == b->last_hit_id) continue;
            if (e->x > (float)(WIN_W + 25)) continue;
            dx = e->x - b->x;
            dy = e->y - b->y;
            hr = e->r + b->r;
            if (dx * dx + dy * dy <= hr * hr) {
                int hit_id = e->id;
                int sc     = b->split_cnt;
                float hit_x = b->x, hit_y = b->y, base_dmg = b->dmg;

                enemy_hit(k, b->dmg);

                /* 子母分裂弹 */
                if (sc > 0) {
                    int s;
                    vfx_on_pierce_or_split(hit_x, hit_y, 0xFFE824, 1);
                    for (s = 0; s < sc; s++) {
                        float a = (6.2832f * (float)s) / (float)sc + game_rand01() * 0.5f;
                        game_spawn_pbullet(hit_x, hit_y,
                                           (float)cos(a) * 320.0f, (float)sin(a) * 320.0f,
                                           4.5f, base_dmg * 0.45f, 0xFFE066, PB_STAR,
                                           5.5f, 0, 0, 0, 0);
                    }
                    b->split_cnt = 0;
                }

                if (b->pierce > 0) {
                    vfx_on_pierce_or_split(hit_x, hit_y, 0x00E5FF, 0);
                    b->pierce--;
                    b->last_hit_id = hit_id;
                    b->dmg *= 0.80f;
                } else {
                    b->active = 0;
                }
                break;
            }
        }
    }
}

static void update_orbs(float dt)
{
    int i;
    float bx = (float)BIRD_X;
    float by = game.bird.y;
    float mr = game.build.magnet_r;

    for (i = 0; i < ORB_MAX; i++) {
        Orb *o = &game.orbs[i];
        float dx, dy, d2;
        if (!o->active) continue;

        o->vy += 220.0f * dt;
        if (o->vy > 110.0f) o->vy = 110.0f;

        dx = bx - o->x;
        dy = by - o->y;
        d2 = dx * dx + dy * dy;

        if (d2 < mr * mr && d2 > 1.0f) {
            float d = (float)sqrt((double)d2);
            float pull = 440.0f;
            int ocol = (o->type == ORB_HEAL) ? 0x28F5A8 :
                       ((o->type == ORB_BOMB) ? 0xFFE824 :
                       ((o->type == ORB_PIERCE) ? 0xC06BFF :
                       ((o->type == ORB_BUFF_FIRE) ? 0xFF8C1A :
                       ((o->type == ORB_BUFF_INVULN) ? 0xFFE9A8 :
                       ((o->type == ORB_BUFF_HOMING) ? 0x37E08A : 0x00E5FF)))));
            o->vx = dx / d * pull;
            o->vy = dy / d * pull;
            if (((g_trail_tick + i) & 1) == 0)
                vfx_spawn_trail(o->x, o->y, 3.0f, ocol, 0.16f);
        }

        o->x += o->vx * dt;
        o->y += o->vy * dt;
        if (o->y > (float)(SKY_H - 10)) {
            o->y  = (float)(SKY_H - 10);
            o->vy = -30.0f;
        }
        if (o->x < -30.0f) { o->active = 0; continue; }

        if (d2 < 24.0f * 24.0f) {
            o->active = 0;
            vfx_on_orb_pickup(bx, by, o->type, o->value);
            sfx_play(SFX_ORB);
            if (o->type == ORB_XP) {
                game_add_xp(o->value);
                if (game.state != STATE_PLAY) return;
            } else if (o->type == ORB_HEAL) {
                if (game.hp < game.max_hp) {
                    game.hp++;
                    rogue_recalc_build();
                    game_show_banner("HEAL", "HP +1", 0.9f);
                } else {
                    game.score += 100;
                }
            } else if (o->type == ORB_BOMB) {
                if (game.bombs < game.max_bombs) game.bombs++;
            } else if (o->type == ORB_PIERCE) {
                game.bird.pierce_buff += (float)(o->value > 0 ? o->value : 12);
                if (game.bird.pierce_buff > 25.0f) game.bird.pierce_buff = 25.0f;
                vfx_spawn_pop_text(bx, by - 26.0f, "+PIERCE", 0xC06BFF, 1);
                game_show_banner("PIERCE BUFF", "子弹穿墙 12秒", 1.1f);
            } else if (o->type == ORB_BUFF_FIRE) {
                /* v1.3.6 火力球：10 秒内所有攻击 +30% */
                game.bird.fire_buff = (o->value > 0) ? (float)o->value : 10.0f;
                vfx_spawn_pop_text(bx, by - 26.0f, "ATK +30%", 0xFF8C1A, 1);
                game_show_banner("FIRE BUFF", "火力强化 攻击+30% 10秒", 1.1f);
            } else if (o->type == ORB_BUFF_INVULN) {
                /* v1.3.6 无敌球：5 秒内不掉护盾和血量 */
                game.bird.buff_invuln = (o->value > 0) ? (float)o->value : 5.0f;
                vfx_spawn_pop_text(bx, by - 26.0f, "INVULN!", 0xFFE9A8, 1);
                game_show_banner("INVULN BUFF", "无敌护盾 5秒", 1.1f);
            } else if (o->type == ORB_BUFF_HOMING) {
                /* v1.3.6 追踪球：8 秒内所有子弹追踪 */
                game.bird.homing_buff = (o->value > 0) ? (float)o->value : 8.0f;
                vfx_spawn_pop_text(bx, by - 26.0f, "+HOMING", 0x37E08A, 1);
                game_show_banner("HOMING BUFF", "追踪弹药 8秒", 1.1f);
            }
        }
    }
}

/* ---------------- 主循环 ---------------- */

void game_update(float dt)
{
    int i;
    float grav, max_fall, ground_y;

    game.time += dt;
    game.state_timer += dt;

    if (game.ui_input_lock > 0.0f) {
        game.ui_input_lock -= dt;
        if (game.ui_input_lock < 0.0f) game.ui_input_lock = 0.0f;
    }
    if (game.trans_timer > 0.0f) {
        game.trans_timer -= dt;
        if (game.trans_timer < 0.0f) game.trans_timer = 0.0f;
        if (!game.trans_switched && game.trans_dur > 0.001f) {
            float u = 1.0f - (game.trans_timer / game.trans_dur);
            if (u >= 0.46f) {
                int act = game.trans_action;
                int prm = game.trans_param;
                game.trans_switched = 1;
                game.trans_action   = 0;
                if (act == 1)      game_start_now();
                else if (act == 2) game_open_roster_now(prm);
                else if (act == 3) game_return_to_menu_now();
            }
        }
    }
    if (game.show_tutorial && game.tutorial_anim < 1.0f) {
        game.tutorial_anim += dt * 3.8f;
        if (game.tutorial_anim > 1.0f) game.tutorial_anim = 1.0f;
    }
    if (game.show_update_modal && game.update_modal_anim < 1.0f) {
        game.update_modal_anim += dt * 3.8f;
        if (game.update_modal_anim > 1.0f) game.update_modal_anim = 1.0f;
    }
    if (game.btn_flash_timer > 0.0f) {
        game.btn_flash_timer -= dt;
        if (game.btn_flash_timer < 0.0f) game.btn_flash_timer = 0.0f;
    }
    if (game.toast_timer > 0.0f) {
        game.toast_timer -= dt;
        if (game.toast_timer < 0.0f) game.toast_timer = 0.0f;
    }
    if (game.xp_flash > 0.0f) {
        game.xp_flash -= dt * 3.5f;
        if (game.xp_flash < 0.0f) game.xp_flash = 0.0f;
    }
    if (game.roster_tab_anim < 1.0f) {
        game.roster_tab_anim += dt * 4.2f;
        if (game.roster_tab_anim > 1.0f) game.roster_tab_anim = 1.0f;
    }

    /* 平滑悬浮插值与滚分/EXP动画 */
    for (i = 0; i < 4; i++) {
        float target = (game.hover_choice == i) ? 1.0f : 0.0f;
        game.card_hover_anim[i] += (target - game.card_hover_anim[i]) * (dt * 14.0f > 1.0f ? 1.0f : dt * 14.0f);
    }
    if (game.state == STATE_OVER) {
        float target = (float)game.score;
        float t = (game.state_timer - 0.15f) / 0.55f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        t = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        game.score_disp = target * t;
    } else {
        float diff = (float)game.score - game.score_disp;
        game.score_disp += diff * (dt * 12.0f > 1.0f ? 1.0f : dt * 12.0f);
        if (fabsf(diff) < 1.0f) game.score_disp = (float)game.score;
    }
    {
        float xdiff = (float)game.xp - game.xp_disp;
        if (xdiff < -10.0f) game.xp_disp = (float)game.xp;
        else game.xp_disp += xdiff * (dt * 10.0f > 1.0f ? 1.0f : dt * 10.0f);
    }

    if (game.shake > 0.0f) {
        game.shake -= dt * 40.0f;
        if (game.shake < 0.0f) game.shake = 0.0f;
    }
    if (game.flash > 0) game.flash--;
    if (game.banner_timer > 0.0f) {
        game.banner_timer -= dt;
        if (game.banner_timer < 0.0f) game.banner_timer = 0.0f;
    }

    if (game.state == STATE_READY || game.state == STATE_ROSTER) {
        game.bird.wing += dt * 9.0f;
        game.bird.y     = (float)SKY_H * 0.44f + 10.0f * (float)sin((double)(game.time * 3.0f));
        game.bird.angle = 0.0f;
        sfx_set_bgm(BGM_NORMAL, (game.state == STATE_ROSTER) ? 0.26f : 0.34f);
        vfx_update(dt, 0);
        return;
    }

    /* 奖励前置动画与 Shuffle Time / Boss 遗物选卡：切换为 BGM_SHUFFLE 专属曲目！ */
    if (game.state == STATE_REWARD_INTRO) {
        sfx_set_bgm(BGM_SHUFFLE, 0.48f);
        vfx_update(dt, 1);
        game.reward_intro_timer += dt;
        if (game.reward_intro_timer >= game.reward_intro_dur) {
            game.state         = game.reward_next_state;
            game.state_timer   = 0.0f;
            game.ui_input_lock = 0.35f;
            game.hover_choice  = -1;
            sfx_play(SFX_CARD_PICK);
        }
        return;
    }

    /* 升级选卡 / 遗物二选一：持续播放 Shuffle Time 专属 BGM */
    if (game.state == STATE_LEVELUP || game.state == STATE_RELIC) {
        sfx_set_bgm(BGM_SHUFFLE, 0.46f);
        vfx_update(dt, 1);
        return;
    }

    if (game.state == STATE_OVER) {
        sfx_set_bgm(BGM_NORMAL, 0.22f);
    } else if (game.boss_active || game.boss_pending ||
               game.mini_boss_active || game.mini_pending) {
        sfx_set_bgm(BGM_BOSS, 0.54f);
    } else {
        sfx_set_bgm(BGM_NORMAL, 0.48f);
    }

    /* 更新 25 种像素特效系统；命中微顿挫期间暂停物理模拟 2~3 帧 */
    vfx_update(dt, 0);
    if (game.state == STATE_PLAY && vfx_consume_hitstop(dt))
        return;

    g_trail_tick++;

    /* 粒子与闪电特效消散 */
    for (i = 0; i < PARTICLE_MAX; i++) {
        Particle *pp = &game.parts[i];
        if (!pp->active) continue;
        pp->life -= dt;
        if (pp->life <= 0.0f) { pp->active = 0; continue; }
        pp->vy += GRAVITY * 0.35f * dt;
        pp->x  += pp->vx * dt;
        pp->y  += pp->vy * dt;
    }
    for (i = 0; i < LIGHTNING_MAX; i++) {
        if (game.bolts[i].active) {
            game.bolts[i].life -= dt;
            if (game.bolts[i].life <= 0.0f) game.bolts[i].active = 0;
        }
    }
    if (game.bomb_fx > 0.0f) {
        game.bomb_fx -= dt;
        if (game.bomb_fx < 0.0f) game.bomb_fx = 0.0f;
    }

    if (game.state == STATE_OVER)
        return;

    /* ---- 奶龙状态计时器 ---- */
    if (game.bird.invuln > 0.0f) {
        game.bird.invuln -= dt;
        if (game.bird.invuln < 0.0f) game.bird.invuln = 0.0f;
    }
    if (game.bird.pipe_buff > 0.0f) {
        game.bird.pipe_buff -= dt;
        if (game.bird.pipe_buff < 0.0f) game.bird.pipe_buff = 0.0f;
    }
    if (game.bird.bomb_after > 0.0f) {
        game.bird.bomb_after -= dt;
        if (game.bird.bomb_after < 0.0f) game.bird.bomb_after = 0.0f;
    }
    if (game.bird.pierce_buff > 0.0f) {
        game.bird.pierce_buff -= dt;
        if (game.bird.pierce_buff < 0.0f) game.bird.pierce_buff = 0.0f;
    }
    /* v1.3.6 Buff 球计时衰减 */
    if (game.bird.fire_buff > 0.0f) {
        game.bird.fire_buff -= dt;
        if (game.bird.fire_buff < 0.0f) game.bird.fire_buff = 0.0f;
    }
    if (game.bird.buff_invuln > 0.0f) {
        game.bird.buff_invuln -= dt;
        if (game.bird.buff_invuln < 0.0f) game.bird.buff_invuln = 0.0f;
    }
    if (game.bird.homing_buff > 0.0f) {
        game.bird.homing_buff -= dt;
        if (game.bird.homing_buff < 0.0f) game.bird.homing_buff = 0.0f;
    }
    if (game.bird.frenzy_t > 0.0f) {
        game.bird.frenzy_t -= dt;
        if (game.bird.frenzy_t < 0.0f) game.bird.frenzy_t = 0.0f;
    }
    if (game.bird.sakura_t > 0.0f) {
        game.bird.sakura_t -= dt;
        if (game.bird.sakura_t < 0.0f) game.bird.sakura_t = 0.0f;
    }
    if (game.bird.sanctuary_t > 0.0f) {
        game.bird.sanctuary_t -= dt;
        if (game.bird.sanctuary_t < 0.0f) game.bird.sanctuary_t = 0.0f;
    }

    /* 薄荷青：苍蓝影时间倒计时 -> 结束瞬间将全场冻结敌弹震碎为追踪星弹！ */
    if (game.bird.dark_hour_t > 0.0f) {
        game.bird.dark_hour_t -= dt;
        if (game.bird.dark_hour_t <= 0.0f) {
            int shattered = 0;
            game.bird.dark_hour_t = 0.0f;
            for (i = 0; i < EBULLET_MAX; i++) {
                if (game.ebullets[i].active) {
                    float ex = game.ebullets[i].x, ey = game.ebullets[i].y;
                    game.ebullets[i].active = 0;
                    vfx_on_bullet_cancel(ex, ey, 0x00F0FF, 0);
                    if (shattered < 24) {
                        game_spawn_pbullet(ex, ey, 380.0f, 0.0f, 6.0f,
                                           1.8f * active_dmg_mult() * game.build.bomb_dmg_mult,
                                           0x28F5E0, PB_STAR, 7.5f, 0, 0, 0, 0);
                        shattered++;
                    }
                }
            }
            vfx_on_timestop_pulse((float)BIRD_X, game.bird.y);
            sfx_play(SFX_BOMB);
            game.shake = 10.0f;
        }
    }

    /* 海洋蓝：海神龙息炮持续光束多段爆伤 */
    if (game.bird.laser_t > 0.0f) {
        game.bird.laser_t -= dt;
        game.bird.laser_tick -= dt;
        if (game.bird.laser_tick <= 0.0f) {
            game.bird.laser_tick = 0.11f;
            for (i = 0; i < ENEMY_MAX; i++) {
                Enemy *e = &game.enemies[i];
                if (!e->active || e->x < (float)(BIRD_X - 10) || e->x > (float)(WIN_W + 30)) continue;
                if (fabsf(e->y - game.bird.y) <= 46.0f + e->r)
                    enemy_hit(i, 3.2f * active_dmg_mult() * game.build.bomb_dmg_mult);
            }
        }
        if (game.bird.laser_t < 0.0f) game.bird.laser_t = 0.0f;
    }

    /* 葡萄紫：幻影舰队定期发射 6 路追踪紫星 + 天雷打击 */
    if (game.bird.phantom_t > 0.0f) {
        game.bird.phantom_t -= dt;
        game.bird.phantom_tick -= dt;
        if (game.bird.phantom_tick <= 0.0f) {
            int p, tid;
            game.bird.phantom_tick = 0.42f;
            for (p = 0; p < 6; p++) {
                float ang = game.time * 4.5f + (6.2832f * (float)p) / 6.0f;
                float px = (float)BIRD_X + (float)cos(ang) * 48.0f;
                float py = game.bird.y + (float)sin(ang) * 48.0f;
                game_spawn_pbullet(px, py, 420.0f, (float)sin(ang) * 80.0f,
                                   6.0f, 1.5f * active_dmg_mult() * game.build.bomb_dmg_mult,
                                   0xC06BFF, PB_STAR, 7.0f, 0, 0, 0, 0);
            }
            tid = enemy_find_highest_hp();
            if (tid >= 0) {
                Enemy *e = &game.enemies[tid];
                spawn_lightning_fx(e->x, 0.0f, e->x, e->y);
                vfx_spawn_forked_lightning(e->x, 0.0f, e->x, e->y);
                sfx_play(SFX_LIGHTNING);
                enemy_hit(tid, 4.6f * active_dmg_mult() * game.build.bomb_dmg_mult);
            }
        }
        if (game.bird.phantom_t < 0.0f) game.bird.phantom_t = 0.0f;
    }
    if (game.bird.flap_wave_cd > 0.0f) {
        game.bird.flap_wave_cd -= dt;
        if (game.bird.flap_wave_cd < 0.0f) game.bird.flap_wave_cd = 0.0f;
    }
    if (game.bird.wave_vis > 0.0f) {
        game.bird.wave_vis -= dt;
        if (game.bird.wave_vis < 0.0f) game.bird.wave_vis = 0.0f;
    }
    if (game.bird.fever_stacks > 0) {
        game.bird.fever_timer -= dt;
        if (game.bird.fever_timer <= 0.0f) {
            game.bird.fever_stacks = 0;
            rogue_recalc_build();
        }
    }

    /* 时停怀表能量逻辑 */
    if (game.build.time_watch && game.bird.focus && game.bird.time_energy > 0.04f) {
        game.bird.time_active = 1;
        if (!g_prev_time_on)
            vfx_on_timestop_pulse((float)BIRD_X, game.bird.y);
        game.bird.time_energy -= 0.28f * dt;
        if (game.bird.time_energy <= 0.0f) {
            game.bird.time_energy = 0.0f;
            game.bird.time_active = 0;
        }
    } else {
        game.bird.time_active = 0;
        game.bird.time_energy += 0.22f * dt;
        if (game.bird.time_energy > 1.0f) game.bird.time_energy = 1.0f;
    }
    g_prev_time_on = game.bird.time_active;

    /* #2 P3R 残影仅在「符卡余威」或「时停怀表」激活时出现（默认无拖影） */
    g_ghost_cd -= dt;
    if (g_ghost_cd <= 0.0f && (game.bird.bomb_after > 0.0f || game.bird.time_active)) {
        int gcol = (game.bird.bomb_after > 0.0f) ? 0xFFE824 : 0x00E5FF;
        vfx_spawn_afterimage((float)BIRD_X, game.bird.y, game.bird.angle, game.skin, gcol);
        g_ghost_cd = 0.065f;
    }
    if (game.bird.fever_stacks > 0) {
        g_fever_cd -= dt;
        if (g_fever_cd <= 0.0f) {
            vfx_spawn_fever_flame((float)BIRD_X, game.bird.y, game.bird.fever_stacks);
            g_fever_cd = 0.11f - (float)game.bird.fever_stacks * 0.014f;
            if (g_fever_cd < 0.03f) g_fever_cd = 0.03f;
        }
    }

    /* 再生糖衣盾定时充能 */
    if (game.build.shield_cd > 0.0f && game.shields < game.build.shield_max) {
        game.shield_timer += dt;
        if (game.shield_timer >= game.build.shield_cd) {
            game.shield_timer = 0.0f;
            game.shields++;
        }
    }

    /* ---- 海洋蓝长按蓄力逻辑（按住 >= 0.14s 进入不可控下落蓄力） ---- */
    if (game.skin == 2 && game.bird.holding) {
        game.bird.hold_time += dt;
        if (game.bird.hold_time >= 0.14f) {
            float ch_rate = 1.0f + 0.14f * (float)game.build.card_lv[CARD_RAPID_FIRE];
            game.bird.charge_t += dt * ch_rate;
            if (game.bird.charge_t > 1.25f) game.bird.charge_t = 1.25f;
            if ((g_trail_tick & 1) == 0) {
                float a = game_rand01() * 6.2832f;
                float r = 24.0f + game_rand01() * 20.0f;
                game_spawn_particle((float)(BIRD_X + 18) + (float)cos(a) * r,
                                    game.bird.y + (float)sin(a) * r,
                                    -(float)cos(a) * 95.0f, -(float)sin(a) * 95.0f,
                                    0.20f, 3.0f, 0x00F0FF);
            }
        }
    } else if (game.skin != 2) {
        game.bird.charge_t = 0.0f;
    }

    /* ---- 奶龙纯上下跳物理 ---- */
    grav     = GRAVITY * game.build.gravity_mult;
    max_fall = MAX_FALL * game.build.max_fall_mult;
    if (game.skin == 2 && game.bird.charge_t > 0.0f) {
        /* 蓄力期间无法控制，重力加重加速下坠 */
        grav     *= 1.22f;
        max_fall *= 1.15f;
        if (game.bird.vy < -40.0f) game.bird.vy *= 0.85f;
    } else if (game.bird.focus) {
        if (game.build.hover_glide) {
            grav     *= 0.15f;
            max_fall *= 0.22f;
            game.bird.vy *= 0.88f;
        } else {
            grav     *= 0.55f;
            max_fall *= 0.50f;
        }
    }

    game.bird.wing += dt * (game.bird.focus ? 12.0f : 10.0f);
    if (game.bird.flap_anim > 0.0f) {
        game.bird.flap_anim -= dt * 4.2f;
        if (game.bird.flap_anim < 0.0f) game.bird.flap_anim = 0.0f;
    }
    game.bird.vy   += grav * dt;
    if (game.bird.vy > max_fall) game.bird.vy = max_fall;
    game.bird.y    += game.bird.vy * dt;

    if (game.bird.vy > 30.0f)
        game.bird.fall_time += dt;
    else
        game.bird.fall_time = 0.0f;

    if (game.bird.y < (float)BIRD_R) {
        game.bird.y  = (float)BIRD_R;
        game.bird.vy = 0.0f;
    }
    /* 阻尼平滑旋转倾角，彻底消除每次跳跃瞬间猛甩抽搐 */
    {
        float target_ang = game.bird.vy / MAX_FALL * 0.38f;
        float blend = dt * 11.0f;
        if (target_ang < -0.22f) target_ang = -0.22f;
        if (target_ang >  0.34f) target_ang =  0.34f;
        if (blend > 1.0f) blend = 1.0f;
        game.bird.angle += (target_ang - game.bird.angle) * blend;
    }

    /* ---- 全程自动开火 ---- */
    game.fire_cool -= dt;
    if (game.fire_cool <= 0.0f) {
        float cd_scale = 1.0f;
        if (game.skin == 1) cd_scale = 0.84f;      /* 薄荷青轻弹高速连射 */
        else if (game.skin == 2) cd_scale = 1.45f; /* 海洋蓝偏慢，主打蓄力炮 */
        else if (game.skin == 3) cd_scale = 1.18f; /* 樱花粉三连散弹稍慢一拍 */
        else if (game.skin == 5) cd_scale = 1.55f; /* 焦糖绿偏慢，主打下坠铁头撞 */
        auto_fire_main();
        game.fire_cool = game.build.fire_interval * cd_scale;
    }

    /* ---- 迷你跟班龙子机 ---- */
    if (game.build.minions > 0) {
        float cd = (game.bird.focus && (game.build.focus_array || game.build.evo_fleet)) ? 0.34f : 0.55f;
        game.minion_cool -= dt;
        if (game.minion_cool <= 0.0f) {
            fire_minions();
            game.minion_cool = cd;
        }
    }

    /* ---- 锁头雷云 ---- */
    if (game.build.lightning_cd > 0.0f) {
        game.lightning_timer -= dt;
        if (game.lightning_timer <= 0.0f) {
            int tid = enemy_find_highest_hp();
            if (tid >= 0) {
                Enemy *e = &game.enemies[tid];
                float lx = e->x + (game_rand01() - 0.5f) * 30.0f;
                spawn_lightning_fx(lx, 0.0f, e->x, e->y);
                vfx_spawn_forked_lightning(lx, 0.0f, e->x, e->y);
                sfx_play(SFX_LIGHTNING);
                enemy_hit(tid, (4.2f + (float)game.build.card_lv[CARD_LIGHTNING] * 1.8f) * active_dmg_mult());
                game.lightning_timer = game.build.lightning_cd;
            } else {
                game.lightning_timer = 0.3f;
            }
        }
    }

    /* ---- 阶段推进与小首领 / Boss 登场触发（小首领挡在大 BOSS 之前） ---- */
    if (!game.boss_active && !game.boss_pending &&
        !game.mini_boss_active && !game.mini_pending && !game.boss_pending) {
        float boss_wait = 68.0f + 6.0f * (float)(game.stage - 1);
        int   boss_pipes = 18 + 2 * (game.stage - 1);
        float mini_wait  = boss_wait * 0.46f;
        if (boss_wait > 90.0f) boss_wait = 90.0f;
        if (mini_wait > 42.0f) mini_wait = 42.0f;
        /* 小首领待机期间冻结计时，保证它一定先于大 BOSS 登场 */
        if (!game.mini_pending) game.stage_time += dt;

        /* 1. 小首领：本阶段过半时间点登场，打掉后才继续走向大 BOSS */
        if (!game.mini_boss_done && !game.mini_pending &&
            game.stage_time >= mini_wait) {
            game.mini_pending = 1;
            sfx_play(SFX_LEVELUP);
            game_show_banner("INCOMING", "MID BOSS", 1.5f);
        }
        /* 2. 大 BOSS：必须先把小首领清掉 */
        else if (game.mini_boss_done &&
                 (game.stage_time >= boss_wait ||
                  (game.pipes_passed >= boss_pipes && game.stage_time >= boss_wait * 0.78f))) {
            game.boss_pending = 1;
            sfx_play(SFX_BOSS_WARN);
            game_show_banner("WARNING", "BOSS", 1.8f);
        }
    } else if (game.mini_pending && !game.mini_boss_active && !any_pipe_active()) {
        enemy_spawn_mini_boss(game.stage);
    } else if (game.boss_pending && !any_pipe_active()) {
        enemy_spawn_boss(game.stage);
    }

    /* ---- 柱子移动、过柱奖励与补位 ---- */
    g_spawn_cursor -= game.speed * dt;
    for (i = 0; i < PIPE_COUNT; i++) {
        Pipe *p = &game.pipes[i];
        if (!p->active) continue;
        p->x -= game.speed * dt;

        if (!p->scored && p->x + (float)PIPE_W < (float)BIRD_X) {
            float gh = (p->gap_h > 40.0f) ? p->gap_h : (float)PIPE_GAP;
            float d_top = game.bird.y - p->gap_top;
            float d_bot = (p->gap_top + gh) - game.bird.y;
            int is_close = (d_top <= 34.0f || d_bot <= 34.0f);
            p->scored = 1;
            game.pipes_passed++;
            game.total_pipes++;
            game.score += (int)(20.0f * game.build.score_mult + 0.5f);
            vfx_on_pipe_pass(p->x, p->gap_top, p->gap_top + gh,
                             (float)BIRD_X, game.bird.y, is_close);
            sfx_play(is_close ? SFX_CLOSE_PIPE : SFX_PIPE_PASS);
            check_live_achievements();
            game_add_xp(6);
            if (game.state != STATE_PLAY) return;

            if (game.build.pipe_buff_mult > 1.0f)
                game.bird.pipe_buff = 3.5f;

            /* 「擦柱奖励」：险过柱子上下沿 */
            if (game.build.close_pipe_lv > 0 && is_close) {
                int n = (game.build.close_pipe_lv >= 2) ? 7 : 5;
                int s;
                game_add_xp(8);
                for (s = 0; s < n; s++) {
                    float a = -0.45f + 0.90f * ((float)s / (float)(n - 1));
                    game_spawn_pbullet((float)(BIRD_X + 20), game.bird.y,
                                       (float)cos(a) * 480.0f, (float)sin(a) * 480.0f,
                                       6.0f, 1.5f * active_dmg_mult(),
                                       0xFFE66D, PB_STAR, 3.0f, 0, 0, 0, 0);
                }
                game_show_banner("GRAZE PIPE", "擦柱奖励", 0.9f);
            }

            /* 遗物「柱子收税官」 */
            if (game.build.pipe_tax) {
                game.pipes_for_tax++;
                if (game.pipes_for_tax >= 2) {
                    game.pipes_for_tax = 0;
                    if (game.shields < game.build.shield_max + 2)
                        game.shields++;
                }
            }
        }

        if (p->x + (float)PIPE_W < -20.0f)
            p->active = 0;
    }

    if (!game.boss_active && !game.boss_pending &&
        !game.mini_boss_active && !game.mini_pending) {
        if (g_spawn_cursor <= (float)(WIN_W + 40 - PIPE_SPACE) &&
            rightmost_pipe_x() <= (float)(WIN_W + 40 - PIPE_SPACE)) {
            int slot = free_pipe_slot();
            if (slot >= 0) {
                spawn_pipe(slot);
                g_spawn_cursor = (float)(WIN_W + 40);
            }
        }
    }

    game.speed        = calc_stage_speed(game.stage, game.stage_time);
    game.cur_pipe_gap = game_stage_pipe_gap(game.stage);

    /* ---- 更新玩家子弹、敌人、东方弹幕、经验糖 ---- */
    update_pbullets(dt);
    if (game.state != STATE_PLAY) return;

    enemy_update_all(dt);
    if (game.state != STATE_PLAY) return;

    /* Boss 血条白色尾迹平滑衰减 */
    if (game.boss_active || game.mini_boss_active) {
        for (i = 0; i < ENEMY_MAX; i++) {
            Enemy *be = &game.enemies[i];
            if (be->active && be->is_boss) {
                float r = (be->max_hp > 0.0f) ? (be->hp / be->max_hp) : 0.0f;
                if (r < 0.0f) r = 0.0f;
                if (game.boss_hp_trail < r) game.boss_hp_trail = r;
                else game.boss_hp_trail += (r - game.boss_hp_trail) * (dt * 4.5f > 1.0f ? 1.0f : dt * 4.5f);
                break;
            }
        }
    }

    danmaku_update_all(dt);
    if (game.state != STATE_PLAY) return;
    check_live_achievements();

    update_orbs(dt);
    if (game.state != STATE_PLAY) return;
    update_strawberries(dt);

    /* ---- 撞柱子或掉地面（均为扣血 + 无敌弹回保护） ---- */
    ground_y = (float)(SKY_H - BIRD_R);
    if (game.bird.y > ground_y) {
        game.bird.y = ground_y - 2.0f;
        game_damage_player(1);
        game.bird.vy = FLAP_VY * 0.85f;
    } else if (check_pipe_collision_bird()) {
        game_damage_player(1);
    }
}
