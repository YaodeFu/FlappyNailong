/* ======================================================================
   奶家全员敌人与 Boss 符卡系统（v1.3.0）：
   - 12 种差异化小怪（4 阶梯队，奶鼠最弱，其中 4 种具备穿墙特性，8 种受管道阻挡/碰撞）
   - 5 位奶家 Boss：圣神奶蛋 / 终焉奶坨 / 奶航客机 / 八爪奶皇 / 耀日奶神
   - 完整待机呼吸、发射后坐力挤压、蓄力预警抖动动画参数
   - 焦糖绿高速下坠铁头撞击必杀（一击必杀无伤反弹，否则扣血）
   - 薄荷青苍蓝影时间全场冻结适配
   ====================================================================== */

#include "fb.h"
#include "vfx.h"
#include "sfx.h"

#include <math.h>
#include <string.h>

static int g_next_enemy_id = 1;

/* ---------------- 17 种怪物图鉴静态配置表 ---------------- */
static const EnemyDexDef g_enemy_dex[EN_TYPE_COUNT] = {
    { EN_MOUSE,      ASSET_MOB_MOUSE,    0, 0, 1, "奶鼠",       "T1 · 最弱先锋", "血薄慢游，偶发单发慢弹，极易击杀" },
    { EN_SEAL,       ASSET_MOB_SEAL,     0, 0, 1, "奶海豹",     "T1 · 温和游弋", "沿通道游动，喷吐温和单发水泡弹" },
    { EN_SNAKE,      ASSET_MOB_SNAKE,    0, 1, 2, "奶蛇",       "T2 · 穿墙潜游", "大幅S形游动，可穿透管道发双波浪弹" },
    { EN_DOG,        ASSET_MOB_DOG,      0, 0, 2, "啦啦奶狗",   "T2 · 扇形压制", "双手比耶悬停，发射宽角扇形米弹" },
    { EN_THIEF,      ASSET_MOB_THIEF,    0, 1, 2, "蒙面奶贼",   "T2 · 穿墙突袭", "鬼祟穿管逼近，射出高速偷袭飞镖" },
    { EN_GOOSE,      ASSET_MOB_GOOSE,    0, 0, 2, "长颈奶鹅",   "T2 · 精准狙击", "伸颈锁定高度，中距发射二连直狙弹" },
    { EN_PIG,        ASSET_MOB_PIG,      0, 0, 3, "妖娆奶猪",   "T3 · 弧线旋弹", "慵懒漂浮，掷出左右对称弧线回旋弹" },
    { EN_MOSQUITO,   ASSET_MOB_MOSQUITO, 0, 1, 3, "嗡嗡奶蚊",   "T3 · 穿墙俯冲", "高频振翅穿管俯冲，三连针弹齐射" },
    { EN_CHICKEN,    ASSET_MOB_CHICKEN,  0, 0, 3, "奶鸡",       "T3 · 疾速羽扇", "高速突入悬停，发射锐利羽毛星弹" },
    { EN_BALLOON,    ASSET_MOB_BALLOON,  0, 1, 4, "倒吊气球奶", "T4 · 穿墙爆弹", "倒挂穿管漂浮，周期爆散环形糖泡" },
    { EN_ZEBRA,      ASSET_MOB_ZEBRA,    0, 0, 4, "冲锋奶斑马", "T4 · 蓄力猛冲", "蓄力沿道猛冲，撞到管道溅石反弹" },
    { EN_COW,        ASSET_MOB_COW,      0, 0, 4, "重装奶牛",   "T4 · 重甲弹环", "厚血稳步推进，释放8-10路圆环弹" },
    { EN_BOSS_EGG,   ASSET_BOSS_EGG,     1, 1, 5, "圣神奶蛋",   "STAGE 1 BOSS",  "黄金旋转木马与五彩神蛋雨双符卡" },
    { EN_BOSS_POOP,  ASSET_BOSS_POOP,    1, 1, 5, "终焉奶坨",   "STAGE 2 BOSS",  "双环黄金漩涡与奶家银河螺旋弹幕" },
    { EN_BOSS_PLANE, ASSET_BOSS_PLANE,   1, 1, 5, "奶航客机",   "STAGE 3 BOSS",  "引擎轰鸣空投弹雨与超音速尾流阵列" },
    { EN_BOSS_OCTO,  ASSET_BOSS_OCTO,    1, 1, 5, "八爪奶皇",   "STAGE 4 BOSS",  "八触手螺旋墨潮与深海涡旋双色交织" },
    { EN_BOSS_SUN,   ASSET_BOSS_SUN,     1, 1, 5, "耀日奶神",   "STAGE 5 BOSS",  "十二道日冕射线与炽光耀斑终极审判" }
};

const EnemyDexDef *enemy_dex_def(int type)
{
    if (type < 0 || type >= EN_TYPE_COUNT) return &g_enemy_dex[0];
    return &g_enemy_dex[type];
}

void enemy_reset_all(void)
{
    memset(game.enemies, 0, sizeof(game.enemies));
    g_next_enemy_id = 1;
}

const char *enemy_boss_name(int type, int stage)
{
    int ex = (stage >= 6) ? 1 : 0;
    switch (type) {
    case EN_BOSS_POOP:  return ex ? "真·终焉奶坨" : "终焉奶坨";
    case EN_BOSS_PLANE: return ex ? "真·奶航客机" : "奶航客机";
    case EN_BOSS_OCTO:  return ex ? "真·八爪奶皇" : "八爪奶皇";
    case EN_BOSS_SUN:   return ex ? "真·耀日奶神" : "耀日奶神";
    default:            return ex ? "真·圣神奶蛋" : "圣神奶蛋";
    }
}

const char *enemy_mini_boss_name(int type)
{
    switch (type) {
    case EN_BOSS_POOP:  return "小奶坨";
    case EN_BOSS_PLANE: return "奶航小客机";
    default:            return "小首领";
    }
}

const char *enemy_spell_name(int type, int phase)
{
    switch (type) {
    case EN_BOSS_POOP:
        if (phase == 1) return "双环黄金漩涡";
        if (phase >= 2) return "奶家银河";
        return "螺旋威压";
    case EN_BOSS_PLANE:
        if (phase == 1) return "云霄交叉航线";
        if (phase >= 2) return "超音速尾流阵";
        return "客舱空投雨";
    case EN_BOSS_OCTO:
        if (phase == 1) return "八腕黑潮漩涡";
        if (phase >= 2) return "深渊海皇交响";
        return "触手墨弹潮";
    case EN_BOSS_SUN:
        if (phase == 1) return "十二日冕射线";
        if (phase >= 2) return "烈阳审判新星";
        return "耀日炎浪";
    default:
        if (phase == 1) return "黄金旋转木马";
        if (phase >= 2) return "五彩神蛋雨";
        return "金蛋威压";
    }
}

static int alloc_enemy_slot(void)
{
    int i;
    for (i = 0; i < ENEMY_MAX; i++)
        if (!game.enemies[i].active)
            return i;
    return -1;
}

static int count_active_enemies(void)
{
    int i, n = 0;
    for (i = 0; i < ENEMY_MAX; i++)
        if (game.enemies[i].active)
            n++;
    return n;
}

/* 综合难度系数：前两关温和，第3关起明显提速增压 */
static float current_difficulty(void)
{
    float stage_prog = game.stage_time / 68.0f;
    if (stage_prog > 1.2f) stage_prog = 1.2f;
    if (game.stage == 1) return stage_prog * 0.55f;
    if (game.stage == 2) return 0.65f + stage_prog * 0.65f;
    return 1.35f + (float)(game.stage - 3) * 0.95f + stage_prog * 0.85f;
}

static float find_safe_spawn_y(float spawn_x)
{
    int i;
    for (i = 0; i < PIPE_COUNT; i++) {
        Pipe *p = &game.pipes[i];
        float gh;
        if (!p->active) continue;
        gh = (p->gap_h > 40.0f) ? p->gap_h : (float)PIPE_GAP;
        if (spawn_x >= p->x - 50.0f && spawn_x <= p->x + (float)PIPE_W + 70.0f) {
            return p->gap_top + gh * 0.5f;
        }
    }
    return (float)game_rand_int(95, SKY_H - 105);
}

static void init_mob_slot(Enemy *e, int kind)
{
    float diff = current_difficulty();
    float hp_scale;

    if (game.stage <= 1)      hp_scale = 0.66f + 0.20f * diff;
    else if (game.stage == 2) hp_scale = 0.88f + 0.30f * (diff - 0.65f);
    else                      hp_scale = 1.15f + 0.45f * (diff - 1.35f);
    if (hp_scale < 0.62f) hp_scale = 0.62f;

    memset(e, 0, sizeof(*e));
    e->active  = 1;
    e->id      = g_next_enemy_id++;
    e->is_boss = 0;
    e->type    = kind;
    e->x       = (float)(WIN_W + 34);
    e->scale_x = 1.0f;
    e->scale_y = 1.0f;

    if (kind >= 0 && kind < EN_TYPE_COUNT)
        game.seen_enemies |= (1u << (unsigned)kind);

    switch (kind) {
    case EN_MOUSE:
        /* T1 最弱：脆皮慢游，单发慢弹 */
        e->base_y   = find_safe_spawn_y(e->x);
        e->y        = e->base_y;
        e->vx       = -(72.0f + 6.0f * (float)game.stage);
        e->r        = 20.0f;
        e->max_hp   = 2.1f * hp_scale;
        e->shoot_cd = 1.15f;
        break;
    case EN_SEAL:
        /* T1 奶海豹：顺滑游动，慢速单水泡弹 */
        e->base_y   = find_safe_spawn_y(e->x);
        e->y        = e->base_y;
        e->vx       = -(78.0f + 6.0f * (float)game.stage);
        e->r        = 21.0f;
        e->max_hp   = 3.0f * hp_scale;
        e->shoot_cd = 1.10f;
        break;
    case EN_SNAKE:
        /* T2 穿墙奶蛇：大幅 S 游动，双波浪弹 */
        e->base_y   = (float)game_rand_int(115, SKY_H - 115);
        e->y        = e->base_y;
        e->vx       = -72.0f;
        e->r        = 22.0f;
        e->max_hp   = 4.2f * hp_scale;
        e->shoot_cd = 1.05f;
        break;
    case EN_DOG:
        /* T2 啦啦奶狗：右侧悬停比耶，扇形米弹 */
        e->target_x = (float)game_rand_int(345, 422);
        e->base_y   = find_safe_spawn_y(e->target_x);
        e->y        = e->base_y;
        e->vx       = -135.0f;
        e->r        = 23.0f;
        e->max_hp   = 5.0f * hp_scale;
        e->shoot_cd = 1.15f;
        break;
    case EN_THIEF:
        /* T2 穿墙蒙面奶贼：潜行逼近高速偷袭飞镖 */
        e->base_y   = (float)game_rand_int(95, SKY_H - 105);
        e->y        = e->base_y;
        e->vx       = -105.0f;
        e->r        = 21.0f;
        e->max_hp   = 4.0f * hp_scale;
        e->shoot_cd = 0.85f;
        break;
    case EN_GOOSE:
        /* T2 长颈奶鹅：中右停顿瞄准，精准二连直狙 */
        e->target_x = (float)game_rand_int(350, 425);
        e->base_y   = find_safe_spawn_y(e->target_x);
        e->y        = e->base_y;
        e->vx       = -125.0f;
        e->r        = 24.0f;
        e->max_hp   = 5.2f * hp_scale;
        e->shoot_cd = 1.10f;
        break;
    case EN_PIG:
        /* T3 妖娆奶猪：悬停掷弧线回旋弹 */
        e->target_x = (float)game_rand_int(320, 405);
        e->base_y   = find_safe_spawn_y(e->target_x);
        e->y        = e->base_y;
        e->vx       = -108.0f;
        e->r        = 24.0f;
        e->max_hp   = 6.0f * hp_scale;
        e->shoot_cd = 1.15f;
        break;
    case EN_MOSQUITO:
        /* T3 穿墙嗡嗡奶蚊：高频俯冲靠近，三连针弹 */
        e->base_y   = (float)game_rand_int(90, SKY_H - 100);
        e->y        = e->base_y;
        e->vx       = -118.0f;
        e->r        = 21.0f;
        e->max_hp   = 4.6f * hp_scale;
        e->shoot_cd = 0.88f;
        break;
    case EN_CHICKEN:
        /* T3 奶鸡：疾速突入，三路羽毛星弹 */
        e->target_x = (float)game_rand_int(348, 426);
        e->base_y   = find_safe_spawn_y(e->target_x);
        e->y        = e->base_y;
        e->vx       = -160.0f;
        e->r        = 23.0f;
        e->max_hp   = 5.4f * hp_scale;
        e->shoot_cd = 0.92f;
        break;
    case EN_BALLOON:
        /* T4 穿墙倒吊气球奶：慢速漂浮，周期爆散环形泡弹 */
        e->base_y   = (float)game_rand_int(110, SKY_H - 110);
        e->y        = e->base_y;
        e->vx       = -56.0f;
        e->r        = 25.0f;
        e->max_hp   = 7.8f * hp_scale;
        e->shoot_cd = 1.45f;
        break;
    case EN_ZEBRA:
        /* T4 实体冲锋奶斑马：停稳蓄力后高速冲锋，撞管道溅石反弹 */
        e->target_x = (float)game_rand_int(370, 428);
        e->base_y   = find_safe_spawn_y(e->target_x);
        e->y        = e->base_y;
        e->vx       = -130.0f;
        e->r        = 25.0f;
        e->max_hp   = 7.6f * hp_scale;
        e->shoot_cd = 1.25f;
        e->pattern_step = 0; /* 0=进场 1=蓄力 2=冲锋 3=弹回恢复 */
        break;
    default:
        /* T4 重装奶牛：厚血圆环弹 */
        e->base_y   = find_safe_spawn_y(e->x);
        e->y        = e->base_y;
        e->vx       = -52.0f;
        e->r        = 26.0f;
        e->max_hp   = 9.6f * hp_scale;
        e->shoot_cd = 1.30f;
        break;
    }
    e->hp = e->max_hp;
}

static int pick_mob_kind_for_stage(void)
{
    if (game.stage == 1) {
        if (game.stage_time < 24.0f) {
            /* 开局超温和：只刷奶鼠和奶海豹 */
            return (game_rand_int(0, 99) < 60) ? EN_MOUSE : EN_SEAL;
        } else {
            static const int s1_pool[6] = { EN_MOUSE, EN_MOUSE, EN_SEAL, EN_SEAL, EN_SNAKE, EN_DOG };
            return s1_pool[game_rand_int(0, 5)];
        }
    }
    if (game.stage == 2) {
        static const int s2_pool[8] = {
            EN_MOUSE, EN_SEAL, EN_SNAKE, EN_DOG,
            EN_THIEF, EN_GOOSE, EN_PIG, EN_MOSQUITO
        };
        return s2_pool[game_rand_int(0, 7)];
    }
    if (game.stage == 3) {
        /* 3关起进入真正高压：解锁奶鸡、倒吊气球、冲锋斑马、重装奶牛 */
        static const int s3_pool[10] = {
            EN_SNAKE, EN_DOG, EN_THIEF, EN_GOOSE, EN_PIG,
            EN_MOSQUITO, EN_CHICKEN, EN_BALLOON, EN_ZEBRA, EN_COW
        };
        return s3_pool[game_rand_int(0, 9)];
    }
    /* 4关及以上：精锐与穿墙怪混编高压波次 */
    {
        static const int s4_pool[10] = {
            EN_THIEF, EN_GOOSE, EN_PIG, EN_MOSQUITO, EN_CHICKEN,
            EN_BALLOON, EN_BALLOON, EN_ZEBRA, EN_ZEBRA, EN_COW
        };
        return s4_pool[game_rand_int(0, 9)];
    }
}

void enemy_spawn_one_for_pipe(void)
{
    int max_mobs = (game.stage == 1) ? ((game.stage_time < 28.0f) ? 1 : 2) : 2;
    int slot;
    if (count_active_enemies() >= max_mobs) return;
    slot = alloc_enemy_slot();
    if (slot < 0) return;
    init_mob_slot(&game.enemies[slot], pick_mob_kind_for_stage());
}

static void spawn_mob_wave(void)
{
    int slot = alloc_enemy_slot();
    if (slot < 0) return;
    init_mob_slot(&game.enemies[slot], pick_mob_kind_for_stage());
}

void enemy_spawn_boss(int stage)
{
    static const int boss_order[5] = {
        EN_BOSS_EGG, EN_BOSS_POOP, EN_BOSS_PLANE, EN_BOSS_OCTO, EN_BOSS_SUN
    };
    int slot = alloc_enemy_slot();
    Enemy *e;
    int boss_type = boss_order[(stage - 1) % 5];

    if (slot < 0) slot = 0;
    e = &game.enemies[slot];
    memset(e, 0, sizeof(*e));

    e->active     = 1;
    e->id         = g_next_enemy_id++;
    e->is_boss    = 1;
    e->type       = boss_type;
    e->x          = (float)(WIN_W + 78);
    e->target_x   = 372.0f;
    e->base_y     = (float)SKY_H * 0.46f;
    e->y          = e->base_y;
    e->r          = 44.0f;
    e->max_hp     = 64.0f + 56.0f * (float)(stage - 1) + 15.0f * (float)(stage * stage);
    e->hp         = e->max_hp;
    e->shoot_cd   = 1.15f;
    e->boss_phase = 0;
    e->scale_x    = 1.0f;
    e->scale_y    = 1.0f;

    game.seen_enemies |= (1u << (unsigned)boss_type);

    game.boss_active   = 1;
    game.boss_pending  = 0;
    game.boss_took_hit = 0;
    game.boss_hp_trail = 1.0f;
    vfx_on_cutin(1);
    vfx_on_boss_charge(e->target_x, e->base_y, 0xFFE824);
    sfx_play(SFX_BOSS_WARN);
    game_show_banner(enemy_boss_name(boss_type, stage),
                     enemy_spell_name(boss_type, 0), 2.3f);
}

/* 中段小首领：复用客机/奶坨的弹幕骨架，体型与血量大幅缩水，只打一段符卡 */
void enemy_spawn_mini_boss(int stage)
{
    int slot = alloc_enemy_slot();
    Enemy *e;
    int mini_type = (stage % 2 == 1) ? EN_BOSS_PLANE : EN_BOSS_POOP;

    if (slot < 0) slot = 0;
    e = &game.enemies[slot];
    memset(e, 0, sizeof(*e));

    e->active      = 1;
    e->id          = g_next_enemy_id++;
    e->is_boss     = 1;
    e->is_mini     = 1;
    e->type        = mini_type;
    e->x           = (float)(WIN_W + 66);
    e->target_x    = 392.0f;
    e->base_y      = (float)SKY_H * 0.44f;
    e->y           = e->base_y;
    e->r           = 32.0f;
    e->max_hp      = 24.0f + 11.0f * (float)(stage - 1) + 2.4f * (float)(stage * stage);
    e->hp          = e->max_hp;
    e->shoot_cd    = 1.30f;
    e->boss_phase  = 0;
    e->scale_x     = 1.0f;
    e->scale_y     = 1.0f;

    game.seen_enemies |= (1u << (unsigned)mini_type);

    game.mini_boss_active = 1;
    game.mini_pending     = 0;
    game.boss_took_hit    = 0;
    game.boss_hp_trail    = 1.0f;
    vfx_on_cutin(1);
    vfx_on_boss_charge(e->target_x, e->base_y, 0x55D4FF);
    sfx_play(SFX_BOSS_WARN);
    game_show_banner(enemy_mini_boss_name(mini_type), "小首领", 1.9f);
}

int enemy_find_nearest(float x, float y, int ignore_id)
{
    int i, best = -1;
    float best_d2 = 1e18f;
    for (i = 0; i < ENEMY_MAX; i++) {
        Enemy *e = &game.enemies[i];
        float dx, dy, d2;
        if (!e->active || e->id == ignore_id) continue;
        if (e->x > (float)(WIN_W + 20)) continue;
        dx = e->x - x;
        dy = e->y - y;
        d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best    = i;
        }
    }
    return best;
}

int enemy_find_highest_hp(void)
{
    int i, best = -1;
    float best_hp = -1.0f;
    for (i = 0; i < ENEMY_MAX; i++) {
        Enemy *e = &game.enemies[i];
        if (!e->active || e->x > (float)(WIN_W + 25)) continue;
        if (e->hp > best_hp) {
            best_hp = e->hp;
            best    = i;
        }
    }
    return best;
}

void enemy_hit(int idx, float dmg)
{
    Enemy *e;
    if (idx < 0 || idx >= ENEMY_MAX) return;
    e = &game.enemies[idx];
    if (!e->active) return;

    e->hp    -= dmg;
    e->flash  = 1.0f;
    if (e->recoil < 0.45f) e->recoil = 0.45f; /* 受击弹性挤压反馈 */
    vfx_on_enemy_hit(e->x + (game_rand01() - 0.5f) * 18.0f,
                     e->y + (game_rand01() - 0.5f) * 18.0f,
                     dmg, (dmg >= 2.2f), e->is_boss);
    sfx_play((dmg >= 2.2f) ? SFX_CRIT : SFX_HIT);

    if (e->is_boss && e->hp > 0.0f) {
        float ratio = e->hp / e->max_hp;
        int want_phase = (ratio <= 0.34f) ? 2 : ((ratio <= 0.68f) ? 1 : 0);
        if (e->is_mini && want_phase > 1) want_phase = 1;
        if (want_phase > e->boss_phase) {
            int old_phase = e->boss_phase;
            e->boss_phase   = want_phase;
            e->shoot_cd     = 0.90f;
            e->pattern_step = 0;
            e->phase_angle  = 0.0f;
            danmaku_clear_all(1);
            game.shake = 10.0f;
            vfx_trigger_hitstop(0.05f);
            vfx_on_cutin(1);
            vfx_on_boss_charge(e->x, e->y, 0xFF1F5A);
            sfx_play(SFX_BOSS_WARN);
            game_show_banner("SPELL CARD",
                             enemy_spell_name(e->type, e->boss_phase), 2.1f);
            /* v1.3.6 阶段掉落（小首领只有 1 段符卡，只会触发 1 阶段掉落）：
               注意 v1.3.5 及之前换阶段不掉任何经验，BOSS_PHASE_XP 是本次
               新定义的数值（X = 30 + 10*(stage-1)），击败 Boss 时另掉 2X。
               1 阶段：随机 Buff 球；2 阶段：血量球（满血时拾取按原规则+100 分）。 */
            if (old_phase == 0)
                game_spawn_random_buff_orb(e->x - 60.0f, e->y);
            if (want_phase >= 2)
                game_spawn_orb(e->x - 60.0f, e->y + 12.0f, ORB_HEAL, 1);
        }
    }

    if (e->hp <= 0.0f) {
        /* 倒吊气球奶阵亡爆裂少量环形慢弹（仅非无敌状态提示感，保留间隙好躲） */
        if (e->type == EN_BALLOON && e->x > (float)(BIRD_X + 70) && e->x < (float)(WIN_W - 10)) {
            danmaku_fire_ring(e->x, e->y, 125.0f, 6, e->age, 0.0f, 5.5f, 0xFFAE42, EB_ORB);
        }
        e->active = 0;
        game_on_enemy_killed(idx);
    }
}

/* ---------------- 怪物管道碰撞与穿墙特性 ---------------- */

static int mob_hits_rect(float cx, float cy, float r,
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

static void resolve_mob_pipe_collision(Enemy *e, float prev_x, float dt)
{
    int i;
    int can_phase = enemy_dex_def(e->type)->phase_wall;
    float cr = e->r * 0.72f;
    e->phasing_now = 0;

    for (i = 0; i < PIPE_COUNT; i++) {
        Pipe *p = &game.pipes[i];
        float left, right, gh, gap_bot, gap_mid;
        int hit_top, hit_bot;
        if (!p->active) continue;
        left    = p->x;
        right   = p->x + (float)PIPE_W;
        gh      = (p->gap_h > 40.0f) ? p->gap_h : (float)PIPE_GAP;
        gap_bot = p->gap_top + gh;
        gap_mid = p->gap_top + gh * 0.5f;

        if (can_phase) {
            if (mob_hits_rect(e->x, e->y, cr, left, -1000.0f, right, p->gap_top) ||
                mob_hits_rect(e->x, e->y, cr, left, gap_bot, right, 1000.0f)) {
                e->phasing_now = 1;
            }
            continue;
        }

        /* 实体小怪接近柱子时，主动向通道中心微调寻路（斑马冲锋阶段不拐弯，硬撞反弹！） */
        if (!(e->type == EN_ZEBRA && e->pattern_step == 2)) {
            if (e->x >= left - 24.0f && e->x <= right + 86.0f) {
                float dy = gap_mid - e->base_y;
                float step = dy * (dt * 3.8f > 1.0f ? 1.0f : dt * 3.8f);
                e->base_y += step;
                e->y      += (gap_mid - e->y) * (dt * 3.4f > 1.0f ? 1.0f : dt * 3.4f);
            }
        }

        hit_top = mob_hits_rect(e->x, e->y, cr, left, -1000.0f, right, p->gap_top);
        hit_bot = mob_hits_rect(e->x, e->y, cr, left, gap_bot, right, 1000.0f);
        if (hit_top || hit_bot) {
            if (e->type == EN_ZEBRA && e->pattern_step == 2) {
                /* 冲锋奶斑马撞管道：溅石块、反弹震动！ */
                e->x  = (prev_x > right) ? (right + cr + 2.0f) : (left - cr - 2.0f);
                e->vx = 185.0f;
                e->pattern_step = 3;
                e->shoot_cd     = 0.75f;
                e->recoil       = 1.0f;
                vfx_on_pipe_ricochet(e->x, e->y, 1.0f, 0.0f, 1);
                sfx_play(SFX_RICOCHET);
                game.shake = 5.0f;
            } else {
                /* 其余实体怪无法穿过柱体：从侧面挡住并滑向通道 */
                if (prev_x >= right + cr - 6.0f) {
                    e->x = right + cr + 1.0f;
                    if (e->y < gap_mid) e->y += 140.0f * dt;
                    else                e->y -= 140.0f * dt;
                    e->base_y = e->y;
                } else if (prev_x <= left - cr + 6.0f) {
                    e->x = left - cr - 1.0f;
                } else {
                    if (hit_top && e->y < p->gap_top + cr + 2.0f)
                        e->y = p->gap_top + cr + 2.0f;
                    if (hit_bot && e->y > gap_bot - cr - 2.0f)
                        e->y = gap_bot - cr - 2.0f;
                    e->base_y = e->y;
                }
            }
        }
    }
}

/* ---------------- 5 位 Boss 弹幕与动态动作 AI ---------------- */

static void update_boss_ai(Enemy *e, float dt)
{
    float spd_mul = 0.96f + 0.09f * (float)(game.stage - 1);
    if (spd_mul > 1.50f) spd_mul = 1.50f;

    if (e->x > e->target_x) {
        e->x -= 132.0f * dt;
        if (e->x < e->target_x) e->x = e->target_x;
    } else {
        float amp  = (e->boss_phase == 2) ? 165.0f : 128.0f;
        float freq = (e->type == EN_BOSS_PLANE) ? 1.55f :
                     ((e->type == EN_BOSS_SUN) ? 0.95f : 1.15f);
        e->y = (float)SKY_H * 0.46f + amp * (float)sin((double)(e->age * freq));
        if (e->type == EN_BOSS_PLANE) {
            e->x = e->target_x + 22.0f * (float)cos((double)(e->age * 2.2f));
        }
    }

    {
        float prev_cd = e->shoot_cd;
        e->shoot_cd -= dt;
        if (e->shoot_cd < 0.45f && e->shoot_cd > 0.0f && e->x <= e->target_x + 20.0f) {
            e->charge_t = (0.45f - e->shoot_cd) / 0.45f;
        } else {
            e->charge_t = 0.0f;
        }
        if (prev_cd > 0.42f && e->shoot_cd <= 0.42f && e->x <= e->target_x + 20.0f) {
            vfx_on_boss_charge(e->x, e->y, (e->boss_phase >= 1) ? 0xFF1F5A : 0xFFE824);
        }
    }
    if (e->shoot_cd > 0.0f || e->x > e->target_x + 25.0f)
        return;

    e->recoil   = 1.0f;
    e->charge_t = 0.0f;

    if (e->type == EN_BOSS_EGG) {
        /* STAGE 1 BOSS：圣神奶蛋 */
        if (e->boss_phase == 0) {
            int ways = (game.stage >= 4) ? 5 : 3;
            danmaku_fire_aimed(e->x - 24.0f, e->y, 168.0f * spd_mul, 0.36f,
                               ways, 6.0f, 0xFFE033, EB_ORB);
            e->shoot_cd = 1.18f;
        } else if (e->boss_phase == 1) {
            float a = e->phase_angle;
            int arm;
            for (arm = 0; arm < 2; arm++) {
                float ang = a + (float)arm * 3.14159f;
                float spd = 144.0f * spd_mul;
                danmaku_spawn(e->x - 12.0f, e->y,
                              (float)cos(ang) * spd, (float)sin(ang) * spd,
                              0.0f, 0.0f, 0.0f, 6.0f,
                              (arm == 0) ? 0xFFE824 : 0x00E5FF, EB_RICE);
            }
            e->phase_angle += 0.38f;
            e->shoot_cd = 0.20f;
        } else {
            static const int rain_colors[4] = { 0xFFE824, 0x00E5FF, 0xFF4D88, 0x28F5A8 };
            int lane_gap = (e->pattern_step * 2 + 1) % 6;
            int lane;
            for (lane = 0; lane < 6; lane++) {
                float sy;
                if (lane == lane_gap || lane == (lane_gap + 1) % 6) continue;
                sy = 45.0f + (float)lane * 94.0f + (float)((e->pattern_step % 2) * 26);
                danmaku_spawn((float)(WIN_W + 10), sy, -152.0f * spd_mul, 22.0f,
                              0.0f, 0.0f, 0.0f, 5.5f,
                              rain_colors[(lane + e->pattern_step) % 4], EB_RICE);
            }
            if (e->pattern_step % 3 == 0) {
                danmaku_fire_aimed(e->x - 20.0f, e->y, 168.0f * spd_mul, 0.42f,
                                   3, 7.0f, 0xFF3864, EB_STAR);
            }
            e->pattern_step++;
            e->shoot_cd = 0.90f;
        }
    } else if (e->type == EN_BOSS_POOP) {
        /* STAGE 2 BOSS：终焉奶坨 */
        if (e->boss_phase == 0) {
            int ways = (e->pattern_step % 2 == 0) ? 3 : 4;
            danmaku_fire_aimed(e->x - 24.0f, e->y, 178.0f * spd_mul, 0.34f,
                               ways, 6.5f, 0xFFB82E, EB_STAR);
            e->pattern_step++;
            e->shoot_cd = 1.06f;
        } else if (e->boss_phase == 1) {
            int cnt = (game.stage >= 5) ? 11 : 9;
            float off = (e->pattern_step % 2 == 0) ? 0.0f : (3.14159f / (float)cnt);
            int col = (e->pattern_step % 2 == 0) ? 0x00E5FF : 0xFFE824;
            danmaku_fire_ring(e->x - 10.0f, e->y, 138.0f * spd_mul, cnt,
                              off, 0.0f, 6.0f, col, EB_ORB);
            if (e->pattern_step % 2 == 1) {
                danmaku_fire_aimed(e->x - 20.0f, e->y, 192.0f * spd_mul, 0.0f,
                                   1, 8.0f, 0xFF1F5A, EB_BIG);
            }
            e->pattern_step++;
            e->shoot_cd = 1.16f;
        } else {
            int arm;
            float spin = (e->pattern_step % 2 == 0) ? 0.18f : -0.18f;
            for (arm = 0; arm < 3; arm++) {
                float ang = e->phase_angle + (float)arm * (2.0f * 3.14159f / 3.0f);
                float spd = 144.0f * spd_mul;
                danmaku_spawn(e->x - 10.0f, e->y,
                              (float)cos(ang) * spd, (float)sin(ang) * spd,
                              0.0f, 0.0f, spin, 6.0f,
                              (arm == 0) ? 0xFFE824 : ((arm == 1) ? 0x00E5FF : 0xFF4D88),
                              EB_STAR);
            }
            e->phase_angle += 0.34f;
            e->pattern_step++;
            e->shoot_cd = 0.24f;
        }
    } else if (e->type == EN_BOSS_PLANE) {
        /* STAGE 3 BOSS：奶航客机 */
        if (e->boss_phase == 0) {
            /* 客舱双发引擎横扫 + 自机狙 */
            danmaku_spawn(e->x - 28.0f, e->y - 24.0f, -205.0f * spd_mul, -14.0f,
                          0.0f, 0.0f, 0.0f, 6.0f, 0x00E5FF, EB_RICE);
            danmaku_spawn(e->x - 28.0f, e->y + 24.0f, -205.0f * spd_mul,  14.0f,
                          0.0f, 0.0f, 0.0f, 6.0f, 0x00E5FF, EB_RICE);
            if (e->pattern_step % 2 == 0) {
                danmaku_fire_aimed(e->x - 32.0f, e->y, 185.0f * spd_mul, 0.26f,
                                   3, 6.5f, 0xFFE824, EB_ORB);
            }
            e->pattern_step++;
            e->shoot_cd = 0.80f;
        } else if (e->boss_phase == 1) {
            /* 一符：云霄交叉航线（上下对称斜向风道 + 间隙） */
            int k;
            float base_ang = (e->pattern_step % 2 == 0) ? 0.22f : -0.22f;
            for (k = -2; k <= 2; k++) {
                float sy = e->y + (float)k * 42.0f;
                if (sy < 35.0f || sy > (float)(SKY_H - 35)) continue;
                danmaku_spawn(e->x - 24.0f, sy,
                              -(float)cos(base_ang) * 182.0f * spd_mul,
                              (float)sin(base_ang) * 182.0f * spd_mul,
                              0.0f, 0.0f, 0.0f, 5.5f,
                              (e->pattern_step % 2 == 0) ? 0x00E5FF : 0xFF9F1C, EB_RICE);
            }
            e->pattern_step++;
            e->shoot_cd = 0.72f;
        } else {
            /* 二符：超音速尾流阵（高空空投加速落弹 + 前方5路扇形） */
            int lane_gap = (e->pattern_step * 3) % 7;
            int lane;
            for (lane = 0; lane < 7; lane++) {
                float sy;
                if (lane == lane_gap || lane == (lane_gap + 1) % 7) continue;
                sy = 38.0f + (float)lane * 84.0f;
                danmaku_spawn((float)(WIN_W + 12), sy, -110.0f * spd_mul, 0.0f,
                              -120.0f * spd_mul, 0.0f, 0.0f, 6.0f, 0xFFE824, EB_STAR);
            }
            if (e->pattern_step % 2 == 0) {
                danmaku_fire_aimed(e->x - 26.0f, e->y, 178.0f * spd_mul, 0.34f,
                                   5, 6.0f, 0xFF3864, EB_RICE);
            }
            e->pattern_step++;
            e->shoot_cd = 0.86f;
        }
    } else if (e->type == EN_BOSS_OCTO) {
        /* STAGE 4 BOSS：八爪奶皇 */
        if (e->boss_phase == 0) {
            /* 8路交替触手墨弹环 */
            danmaku_fire_ring(e->x - 10.0f, e->y, 148.0f * spd_mul, 8,
                              e->phase_angle, 0.14f, 6.0f, 0xC06BFF, EB_ORB);
            e->phase_angle += 0.35f;
            e->shoot_cd = 0.96f;
        } else if (e->boss_phase == 1) {
            /* 一符：八腕黑潮漩涡（4臂反向旋转紫青双漩涡） */
            int arm;
            for (arm = 0; arm < 4; arm++) {
                float ang = e->phase_angle + (float)arm * 1.5708f;
                float spd = 148.0f * spd_mul;
                float spn = (arm % 2 == 0) ? 0.24f : -0.24f;
                danmaku_spawn(e->x - 8.0f, e->y,
                              (float)cos(ang) * spd, (float)sin(ang) * spd,
                              0.0f, 0.0f, spn, 6.0f,
                              (arm % 2 == 0) ? 0xC06BFF : 0x00E5FF, EB_ORB);
            }
            e->phase_angle += 0.32f;
            e->shoot_cd = 0.24f;
        } else {
            /* 二符：深渊海皇交响（12路大环 + 高速紫红狙击巨弹） */
            float off = (e->pattern_step % 2 == 0) ? 0.0f : 0.26f;
            danmaku_fire_ring(e->x - 10.0f, e->y, 146.0f * spd_mul, 12,
                              off, (e->pattern_step % 2 == 0) ? 0.16f : -0.16f,
                              6.0f, (e->pattern_step % 2 == 0) ? 0xFF4D88 : 0x28F5E0, EB_STAR);
            if (e->pattern_step % 2 == 1) {
                danmaku_fire_aimed(e->x - 22.0f, e->y, 198.0f * spd_mul, 0.22f,
                                   3, 7.5f, 0xFFE824, EB_BIG);
            }
            e->pattern_step++;
            e->shoot_cd = 0.95f;
        }
    } else {
        /* STAGE 5 BOSS：耀日奶神 */
        if (e->boss_phase == 0) {
            /* 耀日炎浪：10路金焰光环 + 3路追踪日珥 */
            danmaku_fire_ring(e->x, e->y, 154.0f * spd_mul, 10,
                              e->phase_angle, 0.0f, 6.5f, 0xFFB82E, EB_STAR);
            danmaku_fire_aimed(e->x - 20.0f, e->y, 188.0f * spd_mul, 0.30f,
                               3, 7.0f, 0xFF3864, EB_ORB);
            e->phase_angle += 0.31f;
            e->shoot_cd = 0.98f;
        } else if (e->boss_phase == 1) {
            /* 一符：十二日冕射线（12方向放射光弹周期错位） */
            int ray;
            for (ray = 0; ray < 6; ray++) {
                float ang = e->phase_angle + (float)ray * (6.2832f / 6.0f);
                float spd = 165.0f * spd_mul;
                danmaku_spawn(e->x, e->y,
                              (float)cos(ang) * spd, (float)sin(ang) * spd,
                              0.0f, 0.0f, 0.0f, 6.0f,
                              (ray % 2 == 0) ? 0xFFE824 : 0xFF6B2B, EB_RICE);
            }
            e->phase_angle += 0.21f;
            e->shoot_cd = 0.24f;
        } else {
            /* 二符：烈阳审判新星（双旋烈阳 + 定时炽热新星环） */
            int arm;
            for (arm = 0; arm < 4; arm++) {
                float ang = e->phase_angle + (float)arm * 1.5708f;
                float spd = 152.0f * spd_mul;
                danmaku_spawn(e->x, e->y,
                              (float)cos(ang) * spd, (float)sin(ang) * spd,
                              0.0f, 0.0f, 0.22f, 6.0f,
                              (arm % 2 == 0) ? 0xFFE824 : 0xFF1F5A, EB_STAR);
            }
            if (e->pattern_step % 6 == 0) {
                danmaku_fire_ring(e->x, e->y, 136.0f * spd_mul, 12,
                                  -e->phase_angle, 0.0f, 7.0f, 0x00E5FF, EB_ORB);
            }
            e->phase_angle += 0.30f;
            e->pattern_step++;
            e->shoot_cd = 0.24f;
        }
    }
}

/* ---------------- 12 种差异化小怪 AI ---------------- */

static void update_mob_ai(Enemy *e, float dt)
{
    float diff    = current_difficulty();
    float spd_mul = 0.78f + 0.16f * diff;
    float cd_mul  = 1.32f - 0.12f * diff;
    float prev_x  = e->x;
    if (spd_mul > 1.48f) spd_mul = 1.48f;
    if (cd_mul  < 0.68f) cd_mul  = 0.68f;

    switch (e->type) {
    case EN_MOUSE:
        /* 奶鼠：最弱先锋，缓慢小幅起伏，偶尔单发慢弹 */
        e->x += e->vx * dt;
        e->y  = e->base_y + 28.0f * (float)sin((double)(e->age * 2.4f));
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 22) && e->x > (float)(BIRD_X + 75)) {
            danmaku_fire_aimed(e->x - 14.0f, e->y, 146.0f * spd_mul, 0.0f,
                               1, 5.2f, 0xFF70B8, EB_ORB);
            e->recoil   = 0.8f;
            e->shoot_cd = 2.05f * cd_mul;
        }
        break;

    case EN_SEAL:
        /* 奶海豹：沿水平滑行轻波浪游动，喷温和单水泡 */
        e->x += e->vx * dt;
        e->y  = e->base_y + 22.0f * (float)sin((double)(e->age * 2.0f));
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 22) && e->x > (float)(BIRD_X + 75)) {
            danmaku_spawn(e->x - 16.0f, e->y, -155.0f * spd_mul, 0.0f,
                          0.0f, 0.0f, 0.0f, 6.0f, 0x55D4FF, EB_ORB);
            e->recoil   = 0.9f;
            e->shoot_cd = 1.85f * cd_mul;
        }
        break;

    case EN_SNAKE:
        /* 奶蛇（穿墙）：大幅度 S 曲线游动，双发波浪米弹 */
        e->x += e->vx * dt;
        e->y  = e->base_y + 66.0f * (float)sin((double)(e->age * 2.3f));
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 20) && e->x > (float)(BIRD_X + 75)) {
            int ways = (diff >= 0.55f) ? 2 : 1;
            danmaku_fire_aimed(e->x - 12.0f, e->y, 162.0f * spd_mul, 0.28f,
                               ways, 5.5f, 0x28F5A8, EB_RICE);
            e->recoil   = 0.9f;
            e->shoot_cd = 1.65f * cd_mul;
        }
        break;

    case EN_DOG:
        /* 啦啦奶狗：右侧悬停欢呼，发 2/3/5 路扇形米弹 */
        if (e->age < 5.5f) {
            if (e->x > e->target_x) {
                e->x += e->vx * dt;
                if (e->x < e->target_x) e->x = e->target_x;
            }
            e->y = e->base_y + 18.0f * (float)sin((double)(e->age * 2.0f));
        } else {
            e->x -= 128.0f * dt;
        }
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 15) && e->x > (float)(BIRD_X + 80)) {
            int ways = (diff >= 2.2f) ? 5 : ((diff >= 0.45f) ? 3 : 2);
            danmaku_fire_aimed(e->x - 16.0f, e->y, 158.0f * spd_mul,
                               (ways == 5) ? 0.34f : 0.42f,
                               ways, 5.5f, 0x00E5FF, EB_RICE);
            e->recoil   = 1.0f;
            e->shoot_cd = 1.90f * cd_mul;
        }
        break;

    case EN_THIEF:
        /* 蒙面奶贼（穿墙）：快速滑入并间歇疾步偷袭高速飞镖 */
        e->x += e->vx * dt;
        e->y  = e->base_y + 36.0f * (float)sin((double)(e->age * 3.8f));
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 18) && e->x > (float)(BIRD_X + 75)) {
            danmaku_fire_aimed(e->x - 14.0f, e->y, 212.0f * spd_mul, 0.16f,
                               (diff >= 1.4f) ? 2 : 1, 5.5f, 0xFFE824, EB_STAR);
            e->recoil   = 1.0f;
            e->shoot_cd = 1.48f * cd_mul;
        }
        break;

    case EN_GOOSE:
        /* 长颈奶鹅：悬停缓慢跟踪玩家高度，精准二连直狙 */
        if (e->age < 5.6f) {
            if (e->x > e->target_x) {
                e->x += e->vx * dt;
                if (e->x < e->target_x) e->x = e->target_x;
            }
            e->base_y += (game.bird.y - e->base_y) * (dt * 1.4f > 1.0f ? 1.0f : dt * 1.4f);
            e->y = e->base_y;
        } else {
            e->x -= 125.0f * dt;
        }
        e->shoot_cd -= dt;
        if (e->shoot_cd < 0.38f && e->shoot_cd > 0.0f) e->charge_t = (0.38f - e->shoot_cd) / 0.38f;
        else e->charge_t = 0.0f;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 18) && e->x > (float)(BIRD_X + 80)) {
            danmaku_spawn(e->x - 18.0f, e->y - 16.0f, -215.0f * spd_mul, 0.0f,
                          0.0f, 0.0f, 0.0f, 5.5f, 0xFF9F1C, EB_RICE);
            danmaku_spawn(e->x - 32.0f, e->y - 16.0f, -215.0f * spd_mul, 0.0f,
                          0.0f, 0.0f, 0.0f, 5.5f, 0xFFE824, EB_RICE);
            e->recoil   = 1.0f;
            e->charge_t = 0.0f;
            e->shoot_cd = 1.75f * cd_mul;
        }
        break;

    case EN_PIG:
        /* 妖娆奶猪：悬停扔对称弧线圆弹 */
        if (e->age < 5.2f) {
            if (e->x > e->target_x) {
                e->x += e->vx * dt;
                if (e->x < e->target_x) e->x = e->target_x;
            }
            e->y = e->base_y + 22.0f * (float)sin((double)(e->age * 1.6f));
        } else {
            e->x -= 115.0f * dt;
        }
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 20) && e->x > (float)(BIRD_X + 80)) {
            float spin = (e->pattern_step % 2 == 0) ? 0.25f : -0.25f;
            danmaku_spawn(e->x - 16.0f, e->y, -152.0f * spd_mul, -38.0f,
                          0.0f, 0.0f, spin, 6.2f, 0xFF70B8, EB_ORB);
            danmaku_spawn(e->x - 16.0f, e->y, -152.0f * spd_mul,  38.0f,
                          0.0f, 0.0f, -spin, 6.2f, 0xFF70B8, EB_ORB);
            e->recoil = 1.0f;
            e->pattern_step++;
            e->shoot_cd = 1.78f * cd_mul;
        }
        break;

    case EN_MOSQUITO:
        /* 嗡嗡奶蚊（穿墙）：高频抖动追踪俯冲，三连针弹齐射 */
        e->x += e->vx * dt;
        e->base_y += (game.bird.y - e->base_y) * (dt * 1.1f > 1.0f ? 1.0f : dt * 1.1f);
        e->y  = e->base_y + 16.0f * (float)sin((double)(e->age * 9.5f));
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 18) && e->x > (float)(BIRD_X + 85)) {
            danmaku_fire_aimed(e->x - 18.0f, e->y, 198.0f * spd_mul, 0.22f,
                               3, 5.0f, 0xFF4D88, EB_RICE);
            e->recoil   = 0.9f;
            e->shoot_cd = 1.62f * cd_mul;
        }
        break;

    case EN_CHICKEN:
        /* 奶鸡：疾速突入悬停，射三路羽毛星弹 */
        if (e->age < 4.5f) {
            if (e->x > e->target_x) {
                e->x += e->vx * dt;
                if (e->x < e->target_x) e->x = e->target_x;
            }
            e->y = e->base_y + 30.0f * (float)sin((double)(e->age * 3.4f));
        } else {
            e->x -= 148.0f * dt;
        }
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 20) && e->x > (float)(BIRD_X + 75)) {
            danmaku_fire_aimed(e->x - 16.0f, e->y, 178.0f * spd_mul, 0.36f,
                               3, 6.0f, 0xFF4060, EB_STAR);
            e->recoil   = 1.0f;
            e->shoot_cd = 1.58f * cd_mul;
        }
        break;

    case EN_BALLOON:
        /* 倒吊气球奶（穿墙）：缓慢飘浮，周期爆散 6~8 路环形糖泡弹 */
        e->x += e->vx * dt;
        e->y  = e->base_y + 24.0f * (float)sin((double)(e->age * 2.1f));
        e->shoot_cd -= dt;
        if (e->shoot_cd < 0.40f && e->shoot_cd > 0.0f) e->charge_t = (0.40f - e->shoot_cd) / 0.40f;
        else e->charge_t = 0.0f;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 20) && e->x > (float)(BIRD_X + 80)) {
            int cnt = (diff >= 2.0f) ? 8 : 6;
            danmaku_fire_ring(e->x, e->y, 128.0f * spd_mul, cnt,
                              e->age * 0.4f, 0.0f, 6.0f, 0xFFAE42, EB_ORB);
            e->recoil   = 1.0f;
            e->charge_t = 0.0f;
            e->shoot_cd = 2.15f * cd_mul;
        }
        break;

    case EN_ZEBRA:
        /* 冲锋奶斑马（实体）：进场停稳 -> 蓄力抖动 -> 疾风冲锋 -> 撞管反弹！ */
        if (e->pattern_step == 0) {
            if (e->x > e->target_x) {
                e->x += e->vx * dt;
                if (e->x <= e->target_x) {
                    e->x            = e->target_x;
                    e->pattern_step = 1;
                    e->shoot_cd     = 0.90f;
                }
            }
            e->y = e->base_y + 10.0f * (float)sin((double)(e->age * 2.2f));
        } else if (e->pattern_step == 1) {
            e->shoot_cd -= dt;
            e->charge_t  = 1.0f - (e->shoot_cd / 0.90f);
            if (e->charge_t < 0.0f) e->charge_t = 0.0f;
            if (e->charge_t > 1.0f) e->charge_t = 1.0f;
            if (e->shoot_cd <= 0.0f) {
                e->pattern_step = 2;
                e->vx           = -(320.0f + 22.0f * diff);
                e->charge_t     = 0.0f;
                e->recoil       = 1.0f;
                danmaku_fire_aimed(e->x - 16.0f, e->y, 175.0f * spd_mul, 0.25f,
                                   2, 5.5f, 0xFFE824, EB_ORB);
            }
        } else if (e->pattern_step == 2) {
            e->x += e->vx * dt;
            if ((int)(e->age * 30.0f) % 2 == 0)
                game_spawn_particle(e->x + 18.0f, e->y + 14.0f, 55.0f, -20.0f, 0.20f, 3.0f, 0xFFE824);
        } else {
            /* 撞管反弹退回后缓慢离场 */
            e->x += e->vx * dt;
            e->vx -= 240.0f * dt;
            e->shoot_cd -= dt;
            if (e->shoot_cd <= 0.0f) {
                e->vx = -150.0f;
                e->pattern_step = 2;
            }
        }
        break;

    default:
        /* 重装奶牛：稳重推进，释放 8/10 路圆环开花弹 */
        e->x += e->vx * dt;
        e->shoot_cd -= dt;
        if (e->shoot_cd <= 0.0f && e->x < (float)(WIN_W - 20) && e->x > (float)(BIRD_X + 90)) {
            int cnt = (diff >= 1.8f) ? 10 : 8;
            danmaku_fire_ring(e->x, e->y, 134.0f * spd_mul, cnt,
                              e->age * 0.5f, 0.0f, 6.0f, 0xFFE824, EB_ORB);
            e->recoil   = 1.0f;
            e->shoot_cd = 2.30f * cd_mul;
        }
        break;
    }

    if (e->y < 42.0f) e->y = 42.0f;
    if (e->y > (float)(SKY_H - 42)) e->y = (float)(SKY_H - 42);

    /* 执行管道碰撞与穿墙判定 */
    resolve_mob_pipe_collision(e, prev_x, dt);

    if (e->x < -64.0f) e->active = 0;
}

/* ---------------- 弹性动作曲线计算 ---------------- */

static void update_enemy_anim(Enemy *e, float dt)
{
    float breathe_s, rx, ry;
    if (e->recoil > 0.0f) {
        e->recoil -= dt * 4.5f;
        if (e->recoil < 0.0f) e->recoil = 0.0f;
    }

    /* 每类怪物有专属呼吸缩放韵律 */
    if (e->type == EN_GOOSE) {
        breathe_s = 0.06f * (float)sin((double)(e->age * 4.2f));
        rx = 1.0f - breathe_s * 0.5f;
        ry = 1.0f + breathe_s * 1.4f;
    } else if (e->type == EN_BALLOON || e->type == EN_BOSS_OCTO) {
        breathe_s = 0.08f * (float)sin((double)(e->age * 3.8f));
        rx = 1.0f + breathe_s;
        ry = 1.0f - breathe_s;
    } else if (e->type == EN_MOSQUITO || e->type == EN_BOSS_PLANE) {
        breathe_s = 0.04f * (float)sin((double)(e->age * 16.0f));
        rx = 1.0f + breathe_s;
        ry = 1.0f - breathe_s;
    } else if (e->type == EN_BOSS_SUN) {
        breathe_s = 0.06f * (float)sin((double)(e->age * 3.2f));
        rx = 1.0f + breathe_s;
        ry = 1.0f + breathe_s;
    } else {
        breathe_s = 0.05f * (float)sin((double)(e->age * 4.6f));
        rx = 1.0f + breathe_s;
        ry = 1.0f - breathe_s * 0.8f;
    }

    /* 发射后坐力挤压 + 蓄力微膨胀 */
    rx += -0.18f * e->recoil + 0.08f * e->charge_t;
    ry +=  0.18f * e->recoil + 0.08f * e->charge_t;

    if (rx < 0.65f) rx = 0.65f;
    if (rx > 1.38f) rx = 1.38f;
    if (ry < 0.65f) ry = 0.65f;
    if (ry > 1.38f) ry = 1.38f;
    e->scale_x = rx;
    e->scale_y = ry;
}

void enemy_update_all(float dt)
{
    int i;
    float bx = (float)BIRD_X;
    float by = game.bird.y;
    int frozen = (game.bird.dark_hour_t > 0.0f);

    /* Stage 3 及以上切换为高压波次定时刷怪（Stage 1-2 由管道联动低频刷怪控制） */
    if (!frozen && !game.boss_active && !game.boss_pending &&
        !game.mini_boss_active && !game.mini_pending && game.stage >= 3) {
        float diff = current_difficulty();
        int max_mobs = 3 + (int)((diff - 1.0f) * 1.45f);
        float base_cd = 2.15f - (diff - 1.0f) * 0.30f;
        if (max_mobs < 4) max_mobs = 4;
        if (max_mobs > 7) max_mobs = 7;
        if (base_cd < 0.98f) base_cd = 0.98f;

        game.enemy_spawn_cd -= dt;
        if (game.enemy_spawn_cd <= 0.0f && count_active_enemies() < max_mobs) {
            spawn_mob_wave();
            game.enemy_spawn_cd = base_cd + game_rand01() * 0.55f;
        }
    }

    for (i = 0; i < ENEMY_MAX; i++) {
        Enemy *e = &game.enemies[i];
        float dx, dy, hit_r;
        if (!e->active) continue;

        if (e->flash > 0.0f) {
            e->flash -= dt * 6.0f;
            if (e->flash < 0.0f) e->flash = 0.0f;
        }

        if (!frozen) {
            e->age += dt;
            if (e->is_boss) update_boss_ai(e, dt);
            else            update_mob_ai(e, dt);
            update_enemy_anim(e, dt);
        }

        if (!e->active) continue;

        dx    = e->x - bx;
        dy    = e->y - by;
        hit_r = e->r + (float)BIRD_R * ((game.skin == 5 && game.bird.vy > 130.0f) ? 1.15f : 0.75f);
        if (dx * dx + dy * dy < hit_r * hit_r) {
            /* 焦糖绿特色机制：速度向下时撞击敌人造成伤害；一击必杀则无伤弹起，否则扣血！ */
            if (game.skin == 5 && (game.bird.vy > 130.0f || game.bird.sanctuary_t > 0.0f)) {
                float speed_bonus = (game.bird.vy > 130.0f) ? ((game.bird.vy - 130.0f) * 0.015f) : 0.0f;
                float ram_dmg = (3.8f + speed_bonus) * game.build.dmg_mult *
                                (game.bird.frenzy_t > 0.0f ? 1.60f : 1.0f) *
                                (game.bird.sanctuary_t > 0.0f ? 2.40f : 1.0f);
                if (e->hp <= ram_dmg) {
                    /* 一击必杀：无伤杀怪 + 向上弹起 + 震散周围敌弹！ */
                    float kx = e->x, ky = e->y;
                    enemy_hit(i, ram_dmg + 999.0f);
                    game.bird.vy = FLAP_VY * 0.86f;
                    if (game.bird.invuln < 0.42f) game.bird.invuln = 0.42f;
                    danmaku_clear_radius(kx, ky, 88.0f, 1);
                    vfx_spawn_pop_text(kx, ky - 22.0f, "RAM KILL!", 0x28F5A8, 1);
                    game.shake = 6.5f;
                    continue;
                } else if (game.bird.sanctuary_t > 0.0f) {
                    /* 糖心圣域霸体期间：撞不动也无伤重创弹开 */
                    enemy_hit(i, ram_dmg);
                    game.bird.vy = FLAP_VY * 0.80f;
                    if (game.bird.invuln < 0.45f) game.bird.invuln = 0.45f;
                    vfx_spawn_pop_text(e->x, e->y - 22.0f, "SMASH!", 0xFFE824, 1);
                    game.shake = 6.0f;
                    continue;
                } else {
                    /* 无法一击必杀：造成撞击伤害，同时自身扣血！ */
                    enemy_hit(i, ram_dmg * 0.62f);
                    game.bird.vy = FLAP_VY * 0.65f;
                    game_damage_player(0);
                    if (game.state != STATE_PLAY)
                        return;
                    continue;
                }
            }

            if (game.bird.invuln > 0.0f) {
                if (!e->is_boss && game.build.invuln_bonus > 0.0f)
                    enemy_hit(i, 9999.0f);
            } else {
                game_damage_player(0);
                if (game.state != STATE_PLAY)
                    return;
            }
        }
    }
}
