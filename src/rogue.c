/* ======================================================================
   肉鸽升级系统：12 基础微调卡 + 36 核心卡 + 6 超武彩卡 + 8 Boss 遗物
   - 前 10 级基本只出基础普通升级（96% 普通 / 4% 稀有 / 0% 史诗及以上）
   - 11-20 级逐步开放稀有与史诗升级（54% 普通 / 34% 稀有 / 12% 史诗）
   - 传说（6张）与超武（6张）永不进入普通升级池，仅击败 Boss 掉落！
   - 击败 Boss 先抽 Boss 传说/超武专属强化，再抽 Boss 遗物二选一
   ====================================================================== */

#include "fb.h"

#include <stddef.h>
#include <string.h>

/* ---------------- 54 张卡牌静态配置表 ---------------- */
static const CardDef g_cards[CARD_COUNT] = {
    /* ===== 流派 1：弹幕 ===== */
    { CARD_MULTI_SHOT,  "多发散射",     "主弹道 +1 路",
      RARITY_EPIC,   TAG_FIRE, 4, -1, 0, -1, 0 },
    { CARD_RAPID_FIRE,  "疾风连射",     "自动射速 +18%",
      RARITY_RARE,   TAG_FIRE, 4, -1, 0, -1, 0 },
    { CARD_HEAVY_SHOT,  "重型糖弹",     "弹体+20% 伤害+35%",
      RARITY_RARE,   TAG_FIRE, 3, -1, 0, -1, 0 },
    { CARD_DIAG_SHOT,   "上下斜射",     "斜角副弹压制上下",
      RARITY_RARE,   TAG_FIRE, 2, -1, 0, -1, 0 },
    { CARD_PIPE_BOUNCE, "柱面弹射",     "撞柱反弹 2级+30%伤",
      RARITY_EPIC,   TAG_FIRE, 2, -1, 0, -1, 0 },
    { CARD_PIERCE_SHOT, "穿透糖弹",     "穿透柱子与敌人",
      RARITY_LEGEND, TAG_FIRE, 1, -1, 0, -1, 0 },

    /* ===== 流派 2：浮游 ===== */
    { CARD_HOMING,        "轻度导引",   "主子弹自动追踪",
      RARITY_RARE,   TAG_HOMING, 3, -1, 0, -1, 0 },
    { CARD_MINION_DRAGON, "迷你跟班龙", "召唤绕身子机射弹",
      RARITY_EPIC,   TAG_HOMING, 3, -1, 0, -1, 0 },
    { CARD_BOOMERANG,     "糖果回旋镖", "每5射掷往返棒棒糖",
      RARITY_RARE,   TAG_HOMING, 2, -1, 0, -1, 0 },
    { CARD_LIGHTNING,     "锁头雷云",   "定期雷劈血最高怪",
      RARITY_EPIC,   TAG_HOMING, 2, -1, 0, -1, 0 },
    { CARD_SPLIT_SHOT,    "子母分裂弹", "命中裂出追踪星弹",
      RARITY_EPIC,   TAG_HOMING, 2, -1, 0, -1, 0 },
    { CARD_FOCUS_ARRAY,   "聚束子机阵", "子机+1 低速前方齐射",
      RARITY_LEGEND, TAG_HOMING, 1, -1, 0, -1, 0 },

    /* ===== 流派 3：擦弹 ===== */
    { CARD_TINY_CORE,     "精密微核",   "判定核心略微缩小",
      RARITY_COMMON, TAG_GRAZE, 3, -1, 0, -1, 0 },
    { CARD_GRAZE_MAGNET,  "磁力擦弹圈", "擦弹圈扩大 收益+25%",
      RARITY_RARE,   TAG_GRAZE, 3, -1, 0, -1, 0 },
    { CARD_GRAZE_COUNTER, "擦弹反击弹", "擦弹自动射追踪星弹",
      RARITY_RARE,   TAG_GRAZE, 3, -1, 0, -1, 0 },
    { CARD_GRAZE_BOMB,    "擦弹充能",   "累计擦弹回复符卡",
      RARITY_RARE,   TAG_GRAZE, 2, -1, 0, -1, 0 },
    { CARD_GRAZE_FEVER,   "狂热连擦",   "连擦叠层大幅提射速",
      RARITY_EPIC,   TAG_GRAZE, 2, -1, 0, -1, 0 },
    { CARD_TIME_WATCH,    "时停怀表",   "低速时敌弹减速35%",
      RARITY_LEGEND, TAG_GRAZE, 1, -1, 0, -1, 0 },

    /* ===== 流派 4：扇翅 ===== */
    { CARD_LIGHT_WINGS,   "轻盈羽翼",   "略降重力与坠速",
      RARITY_COMMON, TAG_FLAP, 3, -1, 0, -1, 0 },
    { CARD_PIPE_CHARGE,   "过柱蓄能",   "过柱后短暂小幅增伤",
      RARITY_COMMON, TAG_FLAP, 3, -1, 0, -1, 0 },
    { CARD_FLAP_WAVE,     "振翅冲击波", "扇翅震散贴身敌弹",
      RARITY_RARE,   TAG_FLAP, 3, -1, 0, -1, 0 },
    { CARD_DIVE_BREATH,   "俯冲龙息",   "下坠后扇翅喷大龙息",
      RARITY_RARE,   TAG_FLAP, 2, -1, 0, -1, 0 },
    { CARD_CLOSE_PIPE,    "擦柱奖励",   "险过柱边射散星弹",
      RARITY_EPIC,   TAG_FLAP, 2, -1, 0, -1, 0 },
    { CARD_HOVER_GLIDE,   "滑翔悬停",   "低速重力降85%悬停",
      RARITY_LEGEND, TAG_FLAP, 1, -1, 0, -1, 0 },

    /* ===== 流派 5：核爆 ===== */
    { CARD_BOMB_PLUS,     "符卡扩容",   "符卡上限与数量 +1",
      RARITY_RARE,   TAG_BOMB, 3, -1, 0, -1, 0 },
    { CARD_KILL_BOOM,     "糖霜爆破",   "击杀敌人范围爆炸",
      RARITY_RARE,   TAG_BOMB, 3, -1, 0, -1, 0 },
    { CARD_KILL_CLEAR,    "击杀消弹",   "杀怪清除周围敌弹",
      RARITY_RARE,   TAG_BOMB, 2, -1, 0, -1, 0 },
    { CARD_AUTO_BOMB,     "决死结界",   "中弹自动放符卡免伤",
      RARITY_EPIC,   TAG_BOMB, 2, -1, 0, -1, 0 },
    { CARD_BOMB_AFTER,    "符卡余威",   "放符卡后限时双倍伤",
      RARITY_EPIC,   TAG_BOMB, 2, -1, 0, -1, 0 },
    { CARD_STAR_HARVEST,  "星屑收割",   "符卡消弹转追踪核弹",
      RARITY_LEGEND, TAG_BOMB, 1, -1, 0, -1, 0 },

    /* ===== 流派 6：续航 ===== */
    { CARD_SWEET_HEART,   "甜蜜草莓",   "回1血 满血加血上限",
      RARITY_RARE,   TAG_DEFENSE, 4, -1, 0, -1, 0 },
    { CARD_ORB_MAGNET,    "糖果磁石",   "扩大经验吸附范围",
      RARITY_COMMON, TAG_DEFENSE, 3, -1, 0, -1, 0 },
    { CARD_REGEN_SHIELD,  "再生糖衣盾", "定时充能免伤护盾",
      RARITY_EPIC,   TAG_DEFENSE, 3, -1, 0, -1, 0 },
    { CARD_LONG_INVULN,   "苦尽甘来",   "无敌延长 撞死小怪",
      RARITY_RARE,   TAG_DEFENSE, 2, -1, 0, -1, 0 },
    { CARD_SHIELD_BLAST,  "破盾反震",   "破盾掉血清半屏弹",
      RARITY_EPIC,   TAG_DEFENSE, 2, -1, 0, -1, 0 },
    { CARD_REVIVE_HEART,  "不死糖心",   "濒死复活回2血清弹",
      RARITY_LEGEND, TAG_DEFENSE, 1, -1, 0, -1, 0 },

    /* ===== 12 张前期普通微调卡（v1.3.6 数值上调，帮前期渡过第一个小首领） ===== */
    { CARD_BASIC_ROF,       "轻快扳机",   "自动射速微升 +12%",
      RARITY_COMMON, TAG_FIRE,    5, -1, 0, -1, 0 },
    { CARD_BASIC_DMG,       "浓缩糖芯",   "基础伤害微升 +14%",
      RARITY_COMMON, TAG_FIRE,    5, -1, 0, -1, 0 },
    { CARD_BASIC_BULLET,    "膨化糖弹",   "子弹体积略大 +15%",
      RARITY_COMMON, TAG_FIRE,    4, -1, 0, -1, 0 },
    { CARD_BASIC_XP,        "甜味学徒",   "经验获取微升 +13%",
      RARITY_COMMON, TAG_DEFENSE, 4, -1, 0, -1, 0 },
    { CARD_BASIC_SCORE,     "星光徽章",   "得分加成微升 +18%",
      RARITY_COMMON, TAG_GRAZE,   4, -1, 0, -1, 0 },
    { CARD_BASIC_CHARGE,    "魔力蓄电",   "符卡充能效率 +20%",
      RARITY_COMMON, TAG_BOMB,    4, -1, 0, -1, 0 },
    { CARD_BASIC_GRAZE,     "气流感知",   "擦弹圈+6 收益+13%",
      RARITY_COMMON, TAG_GRAZE,   4, -1, 0, -1, 0 },
    { CARD_BASIC_MAGNET,    "微弱磁环",   "经验吸附小幅 +40",
      RARITY_COMMON, TAG_DEFENSE, 4, -1, 0, -1, 0 },
    { CARD_BASIC_INVULN,    "缓冲糖膜",   "受伤无敌延长0.28秒",
      RARITY_COMMON, TAG_DEFENSE, 4, -1, 0, -1, 0 },
    { CARD_BASIC_HEAL_DROP, "幸运糖袋",   "小怪掉血概率 +5%",
      RARITY_COMMON, TAG_DEFENSE, 3, -1, 0, -1, 0 },
    { CARD_BASIC_PIPE_SPD,  "顺风羽梢",   "过柱增伤微升 +10%",
      RARITY_COMMON, TAG_FLAP,    4, -1, 0, -1, 0 },
    { CARD_BASIC_GRAV,      "蓬松羽绒",   "下落重力微降 6%",
      RARITY_COMMON, TAG_FLAP,    4, -1, 0, -1, 0 },

    /* ===== 10 张中期过渡卡（8~20 级升级池主力） ===== */
    { CARD_MID_ROF2,    "超频连射",   "自动射速再升 +15%",
      RARITY_RARE, TAG_FIRE,    3, CARD_RAPID_FIRE, 2, -1, 0 },
    { CARD_MID_DMG2,    "过载糖芯",   "基础伤害再升 +16%",
      RARITY_RARE, TAG_FIRE,    3, CARD_HEAVY_SHOT, 2, -1, 0 },
    { CARD_MID_WAYS,    "双发弹道",   "主弹道 +1",
      RARITY_EPIC, TAG_FIRE,    2, CARD_MULTI_SHOT, 3, -1, 0 },
    { CARD_MID_BOUNCE,  "多段弹射",   "撞柱可弹射 +1 次",
      RARITY_RARE, TAG_FIRE,    2, CARD_PIPE_BOUNCE, 1, -1, 0 },
    { CARD_MID_HOMING,  "锐化导引",   "追踪转向加强",
      RARITY_RARE, TAG_HOMING,  3, CARD_HOMING, 2, -1, 0 },
    { CARD_MID_MINION,  "奶龙从者",   "子机 +1 环绕护航",
      RARITY_EPIC, TAG_HOMING,  3, CARD_MINION_DRAGON, 1, -1, 0 },
    { CARD_MID_PIERCE,  "糖针穿透",   "子弹可穿敌 +2 层",
      RARITY_RARE, TAG_FIRE,    3, CARD_PIERCE_SHOT, 1, -1, 0 },
    { CARD_MID_GRAZE,   "擦弹增幅",   "擦弹收益 +30%",
      RARITY_RARE, TAG_GRAZE,   3, CARD_GRAZE_COUNTER, 2, -1, 0 },
    { CARD_MID_MAGNET,  "糖心引力",   "经验吸附 +85",
      RARITY_RARE, TAG_DEFENSE, 3, CARD_BASIC_MAGNET, 2, -1, 0 },
    { CARD_MID_BOOM,    "爆破扩散",   "击杀爆炸半径 +36",
      RARITY_EPIC, TAG_BOMB,    3, CARD_KILL_BOOM, 2, -1, 0 },

    /* ===== 6 张超武彩卡（仅 Boss 掉落！） ===== */
    { CARD_EVO_MATRIX,   "虹彩弹射矩阵", "撞柱反弹分裂双弹",
      RARITY_EVOLVE, TAG_FIRE,    1, CARD_MULTI_SHOT, 1, CARD_PIPE_BOUNCE, 1 },
    { CARD_EVO_FLEET,    "奶龙大舰队",   "4子机 低速贯穿光束",
      RARITY_EVOLVE, TAG_HOMING,  1, CARD_MINION_DRAGON, 1, -1, 0 },
    { CARD_EVO_TIMESTOP, "幻想乡时停斩", "擦弹冻弹连射3星弹",
      RARITY_EVOLVE, TAG_GRAZE,   1, CARD_GRAZE_COUNTER, 1, -1, 0 },
    { CARD_EVO_STORM,    "风暴龙翼",     "扇翅斩出消弹风刃",
      RARITY_EVOLVE, TAG_FLAP,    1, CARD_FLAP_WAVE, 1, -1, 0 },
    { CARD_EVO_CRIMSON,  "绯红甜点核爆", "任意消弹转追踪核弹",
      RARITY_EVOLVE, TAG_BOMB,    1, CARD_KILL_CLEAR, 1, -1, 0 },
    { CARD_EVO_FORTRESS, "永恒糖衣堡垒", "双层盾 破盾全屏清弹",
      RARITY_EVOLVE, TAG_DEFENSE, 1, CARD_REGEN_SHIELD, 1, -1, 0 }
};

/* ---------------- 8 件 Boss 遗物配置表 ---------------- */
static const RelicDef g_relics[RELIC_COUNT] = {
    { RELIC_DICE,         "幸运骰子",   "升级变4选1 +1重抽",  "无代价" },
    { RELIC_GLASS_CANNON, "玻璃糖果炮", "全伤害 x2",          "血上限锁2" },
    { RELIC_GREED_JAR,    "贪婪糖果罐", "经验与得分 +60%",    "禁用重抽" },
    { RELIC_HAKUREI_BOW,  "红白蝴蝶结", "擦弹圈+50% 核-1",    "擦弹双倍" },
    { RELIC_WAFER_ARMOR,  "重装威化甲", "血+3 满血 护盾+1",   "重力+12%" },
    { RELIC_ETERNAL_BOMB, "永恒符卡袋", "新阶段满符卡 伤+40%","不掉回血" },
    { RELIC_PIPE_TAX,     "柱子收税官", "每过2柱获1盾",       "无代价" },
    { RELIC_BERSERK_SOUL, "狂暴龙魂",   "残血攻速与伤害暴涨", "残血爆发" }
};

static const char *g_skin_titles[SKIN_COUNT] = {
    "经典黄 · 均衡",
    "薄荷青 · 擦弹",
    "海洋蓝 · 蓄力炮",
    "樱花粉 · 符卡",
    "葡萄紫 · 浮游",
    "焦糖绿 · 铁头撞"
};

static const char *g_skin_descs[SKIN_COUNT] = {
    "连射糖弹 · 技：星尘核爆",
    "擦弹反击 · 技：苍蓝影时间",
    "长按蓄力炮 · 技：海神激光",
    "三连樱散弹 · 技：绯樱镜界",
    "浮游追踪弹 · 技：幻影雷狱",
    "俯冲撞击杀 · 技：糖心圣域"
};

static const char *g_skin_skills[SKIN_COUNT] = {
    "星尘爆",
    "苍蓝影时间",
    "海神龙息炮",
    "绯樱镜界",
    "幻影舰队",
    "糖心圣域"
};

static const char *g_skin_attacks[SKIN_COUNT] = {
    "经典均衡自动连射糖弹",
    "轻弹连射+擦弹追射青芒星弹",
    "长按蓄力(不可控坠)松手贯穿炮",
    "近中程三连樱花高爆散弹",
    "环绕浮游子机自动追踪索敌",
    "高速下坠撞怪：必杀无伤否则扣血"
};

const CardDef *rogue_card_def(int id)
{
    if (id < 0 || id >= CARD_COUNT)
        return &g_cards[0];
    return &g_cards[id];
}

const RelicDef *rogue_relic_def(int id)
{
    if (id < 0 || id >= RELIC_COUNT)
        return &g_relics[0];
    return &g_relics[id];
}

const char *rogue_rarity_name(int rarity)
{
    switch (rarity) {
    case RARITY_RARE:   return "稀有";
    case RARITY_EPIC:   return "史诗";
    case RARITY_LEGEND: return "传说";
    case RARITY_EVOLVE: return "超武";
    default:            return "普通";
    }
}

uint32_t rogue_rarity_color(int rarity)
{
    switch (rarity) {
    case RARITY_RARE:   return 0xFF00D8FFu; /* P3R 电光青蓝 */
    case RARITY_EPIC:   return 0xFFC06BFFu; /* 阴影炫紫 */
    case RARITY_LEGEND: return 0xFFFFE033u; /* 满月流金 */
    case RARITY_EVOLVE: return 0xFFFF2458u; /* P3R 警示绯红 */
    default:            return 0xFFD6E6FFu; /* 冰川银白 */
    }
}

const char *rogue_tag_name(int tag)
{
    switch (tag) {
    case TAG_FIRE:    return "弹幕";
    case TAG_HOMING:  return "浮游";
    case TAG_GRAZE:   return "擦弹";
    case TAG_FLAP:    return "扇翅";
    case TAG_BOMB:    return "核爆";
    case TAG_DEFENSE: return "续航";
    default:          return "综合";
    }
}

const char *rogue_skin_passive_title(int skin)
{
    if (skin < 0 || skin >= SKIN_COUNT) skin = 0;
    return g_skin_titles[skin];
}

const char *rogue_skin_passive_desc(int skin)
{
    if (skin < 0 || skin >= SKIN_COUNT) skin = 0;
    return g_skin_descs[skin];
}

const char *rogue_skin_skill_name(int skin)
{
    if (skin < 0 || skin >= SKIN_COUNT) skin = 0;
    return g_skin_skills[skin];
}

const char *rogue_skin_attack_desc(int skin)
{
    if (skin < 0 || skin >= SKIN_COUNT) skin = 0;
    return g_skin_attacks[skin];
}

/* ---------------- 构筑初始化与派生重算 ---------------- */

void rogue_init_build(int skin)
{
    memset(&game.build, 0, sizeof(game.build));
    game.max_hp    = 3;
    game.hp        = 3;
    game.max_bombs = 2;
    game.bombs     = 0;   /* 需求：所有奶龙开局符卡归零，只能靠充能和奖励攒 */
    game.shields   = 0;
    game.rerolls   = 2;
    game.evo_pity  = 0;

    switch (skin) {
    case 1: /* MINT */
        game.build.card_lv[CARD_TINY_CORE] = 1;
        game.build.tag_picks[TAG_GRAZE] = 1;
        break;
    case 2: /* OCEAN */
        game.build.card_lv[CARD_MULTI_SHOT] = 1;
        game.build.tag_picks[TAG_FIRE] = 1;
        break;
    case 3: /* SAKURA */
        game.max_bombs = 3;
        game.bombs     = 0;
        game.build.card_lv[CARD_KILL_BOOM] = 1;
        game.build.tag_picks[TAG_BOMB] = 1;
        break;
    case 4: /* GRAPE */
        game.build.card_lv[CARD_MINION_DRAGON] = 1;
        game.build.tag_picks[TAG_HOMING] = 1;
        break;
    case 5: /* CARAMEL */
        game.max_hp = 4;
        game.hp     = 4;
        game.build.card_lv[CARD_REGEN_SHIELD] = 1;
        game.build.tag_picks[TAG_DEFENSE] = 1;
        break;
    default: /* CLASSIC YELLOW */
        game.build.card_lv[CARD_PIPE_CHARGE] = 1;
        game.build.tag_picks[TAG_FLAP] = 1;
        break;
    }

    rogue_recalc_build();
    if (game.build.shield_max > 0)
        game.shields = 1;
}

void rogue_recalc_build(void)
{
    Build *b = &game.build;
    float rate_mult = 1.0f;
    int missing_hp = game.max_hp - game.hp;
    if (missing_hp < 0) missing_hp = 0;

    /* 1. 弹幕狂潮 + 基础微调 */
    b->ways         = 1 + b->card_lv[CARD_MULTI_SHOT] + b->card_lv[CARD_MID_WAYS];
    rate_mult      *= 1.0f + 0.18f * (float)b->card_lv[CARD_RAPID_FIRE]
                           + 0.12f * (float)b->card_lv[CARD_BASIC_ROF]
                           + 0.15f * (float)b->card_lv[CARD_MID_ROF2];
    if (game.skin == 2) rate_mult *= 1.03f;   /* 海洋蓝被削弱 */
    b->dmg_mult     = 1.0f + 0.35f * (float)b->card_lv[CARD_HEAVY_SHOT]
                           + 0.14f * (float)b->card_lv[CARD_BASIC_DMG]
                           + 0.16f * (float)b->card_lv[CARD_MID_DMG2];
    b->bullet_scale = 1.0f + 0.20f * (float)b->card_lv[CARD_HEAVY_SHOT]
                           + 0.15f * (float)b->card_lv[CARD_BASIC_BULLET];
    b->diag_lv      = b->card_lv[CARD_DIAG_SHOT];
    b->bounce_lv    = b->card_lv[CARD_PIPE_BOUNCE] + b->card_lv[CARD_MID_BOUNCE];
    b->pierce_lv    = b->card_lv[CARD_PIERCE_SHOT] + b->card_lv[CARD_MID_PIERCE];

    /* 2. 追踪浮游 */
    b->homing_turn  = 2.3f * (float)b->card_lv[CARD_HOMING]
                    + 1.2f * (float)b->card_lv[CARD_MID_HOMING];
    if (game.skin == 4 && b->homing_turn > 0.0f && b->homing_turn < 1.0f)
        b->homing_turn = 1.0f;
    b->minions      = b->card_lv[CARD_MINION_DRAGON] + b->card_lv[CARD_FOCUS_ARRAY]
                    + b->card_lv[CARD_MID_MINION] + ((game.skin == 4 && b->card_lv[CARD_MINION_DRAGON] > 0) ? 1 : 0);
    b->boomerang_lv = b->card_lv[CARD_BOOMERANG];
    if (b->card_lv[CARD_LIGHTNING] == 1)      b->lightning_cd = 2.8f;
    else if (b->card_lv[CARD_LIGHTNING] >= 2) b->lightning_cd = 1.8f;
    else                                      b->lightning_cd = 0.0f;
    if (b->card_lv[CARD_SPLIT_SHOT] == 1)      b->split_cnt = 3;
    else if (b->card_lv[CARD_SPLIT_SHOT] >= 2) b->split_cnt = 5;
    else                                       b->split_cnt = 0;
    b->focus_array  = b->card_lv[CARD_FOCUS_ARRAY];

    /* 3. 东方擦弹 */
    b->core_r       = 5.0f - 0.65f * (float)b->card_lv[CARD_TINY_CORE];
    b->graze_r      = 28.0f + 9.0f * (float)b->card_lv[CARD_GRAZE_MAGNET]
                            + 6.0f * (float)b->card_lv[CARD_BASIC_GRAZE];
    if (game.skin == 1) b->graze_r *= 1.08f;   /* 薄荷青擦弹圈削弱 */
    b->graze_mult   = 1.0f + 0.25f * (float)b->card_lv[CARD_GRAZE_MAGNET]
                           + 0.13f * (float)b->card_lv[CARD_BASIC_GRAZE]
                           + 0.30f * (float)b->card_lv[CARD_MID_GRAZE];
    if (b->card_lv[CARD_GRAZE_COUNTER] > 0)
        b->graze_counter_need = 4 - b->card_lv[CARD_GRAZE_COUNTER];
    else
        b->graze_counter_need = 0;
    if (b->card_lv[CARD_GRAZE_BOMB] == 1)      b->graze_bomb_need = 25;
    else if (b->card_lv[CARD_GRAZE_BOMB] >= 2) b->graze_bomb_need = 15;
    else                                       b->graze_bomb_need = 0;
    if (b->card_lv[CARD_GRAZE_FEVER] == 1)      b->fever_max = 10;
    else if (b->card_lv[CARD_GRAZE_FEVER] >= 2) b->fever_max = 18;
    else                                        b->fever_max = 0;
    b->time_watch   = b->card_lv[CARD_TIME_WATCH];

    /* 4. 扇翅节奏 */
    b->gravity_mult  = 1.0f - 0.06f * (float)b->card_lv[CARD_LIGHT_WINGS]
                            - 0.06f * (float)b->card_lv[CARD_BASIC_GRAV];
    if (b->gravity_mult < 0.68f) b->gravity_mult = 0.68f;
    b->max_fall_mult = 1.0f - 0.11f * (float)b->card_lv[CARD_LIGHT_WINGS]
                            - 0.06f * (float)b->card_lv[CARD_BASIC_GRAV];
    if (b->max_fall_mult < 0.55f) b->max_fall_mult = 0.55f;
    {
        float p_bonus = 0.0f;
        if (b->card_lv[CARD_PIPE_CHARGE] == 1)      p_bonus = 0.12f;
        else if (b->card_lv[CARD_PIPE_CHARGE] == 2) p_bonus = 0.24f;
        else if (b->card_lv[CARD_PIPE_CHARGE] >= 3) p_bonus = 0.36f;
        p_bonus += 0.10f * (float)b->card_lv[CARD_BASIC_PIPE_SPD];
        b->pipe_buff_mult = 1.0f + p_bonus;
    }
    if (b->card_lv[CARD_FLAP_WAVE] > 0) {
        b->flap_wave_r  = 46.0f + 14.0f * (float)b->card_lv[CARD_FLAP_WAVE];
        b->flap_wave_cd = 0.95f - 0.16f * (float)b->card_lv[CARD_FLAP_WAVE];
    } else {
        b->flap_wave_r  = 0.0f;
        b->flap_wave_cd = 0.0f;
    }
    b->dive_breath_lv = b->card_lv[CARD_DIVE_BREATH];
    b->close_pipe_lv  = b->card_lv[CARD_CLOSE_PIPE];
    b->hover_glide    = b->card_lv[CARD_HOVER_GLIDE];

    /* 5. 符卡核爆 */
    if (b->card_lv[CARD_KILL_BOOM] > 0) {
        b->kill_boom_r   = 65.0f + 18.0f * (float)b->card_lv[CARD_KILL_BOOM]
                         + 36.0f * (float)b->card_lv[CARD_MID_BOOM];
        b->kill_boom_dmg = 1.6f + 0.9f * (float)b->card_lv[CARD_KILL_BOOM];
    } else {
        b->kill_boom_r   = 0.0f;
        b->kill_boom_dmg = 0.0f;
    }
    if (b->card_lv[CARD_KILL_CLEAR] == 1)      b->kill_clear_r = 80.0f;
    else if (b->card_lv[CARD_KILL_CLEAR] >= 2) b->kill_clear_r = 130.0f;
    else                                       b->kill_clear_r = 0.0f;
    b->auto_bomb_lv   = b->card_lv[CARD_AUTO_BOMB];
    if (b->card_lv[CARD_BOMB_AFTER] == 1)      b->bomb_after_dur = 5.0f;
    else if (b->card_lv[CARD_BOMB_AFTER] >= 2) b->bomb_after_dur = 8.0f;
    else                                       b->bomb_after_dur = 0.0f;
    b->bomb_nuke_step = b->card_lv[CARD_STAR_HARVEST] ? 8 : 0;
    b->bomb_dmg_mult  = 1.0f;

    /* 6. 糖衣续航 */
    b->magnet_r = 68.0f + 56.0f * (float)b->card_lv[CARD_ORB_MAGNET]
                        + 40.0f * (float)b->card_lv[CARD_BASIC_MAGNET]
                        + 85.0f * (float)b->card_lv[CARD_MID_MAGNET];
    if (b->card_lv[CARD_REGEN_SHIELD] == 1)      { b->shield_cd = 20.0f; b->shield_max = 1; }
    else if (b->card_lv[CARD_REGEN_SHIELD] == 2) { b->shield_cd = 15.0f; b->shield_max = 1; }
    else if (b->card_lv[CARD_REGEN_SHIELD] >= 3) { b->shield_cd = 11.0f; b->shield_max = 1; }
    else                                         { b->shield_cd = 0.0f;  b->shield_max = 0; }
    if (b->card_lv[CARD_LONG_INVULN] == 1)      b->invuln_bonus = 0.7f;
    else if (b->card_lv[CARD_LONG_INVULN] >= 2) b->invuln_bonus = 1.3f;
    else                                        b->invuln_bonus = 0.0f;
    b->invuln_bonus += 0.28f * (float)b->card_lv[CARD_BASIC_INVULN];

    if (b->card_lv[CARD_SHIELD_BLAST] == 1)      b->shield_blast_r = 240.0f;
    else if (b->card_lv[CARD_SHIELD_BLAST] >= 2) b->shield_blast_r = 350.0f;
    else                                         b->shield_blast_r = 0.0f;

    /* 6 张超武彩卡质变 */
    b->evo_matrix   = b->card_lv[CARD_EVO_MATRIX];
    b->evo_fleet    = b->card_lv[CARD_EVO_FLEET];
    b->evo_timestop = b->card_lv[CARD_EVO_TIMESTOP];
    b->evo_storm    = b->card_lv[CARD_EVO_STORM];
    b->evo_crimson  = b->card_lv[CARD_EVO_CRIMSON];
    b->evo_fortress = b->card_lv[CARD_EVO_FORTRESS];

    if (b->evo_fleet && b->minions < 4) b->minions = 4;
    if (b->evo_fortress) {
        b->shield_max = 2;
        b->shield_cd  = 9.0f;
    }

    /* 综合倍率 + 8 件 Boss 遗物修正 */
    b->xp_mult         = ((game.skin == 0) ? 1.20f : 1.0f) *
                         (1.0f + 0.13f * (float)b->card_lv[CARD_BASIC_XP]);
    b->score_mult      = 1.0f + 0.18f * (float)b->card_lv[CARD_BASIC_SCORE];
    b->charge_mult     = 1.0f + 0.20f * (float)b->card_lv[CARD_BASIC_CHARGE];
    b->heal_drop_bonus = 0.05f * (float)b->card_lv[CARD_BASIC_HEAL_DROP];
    b->no_reroll       = 0;
    b->no_heal_drop    = 0;
    b->pipe_tax        = 0;

    if (b->relic_has[RELIC_GLASS_CANNON]) {
        b->dmg_mult      *= 2.0f;
        b->bomb_dmg_mult *= 2.0f;
        if (game.max_hp > 2) game.max_hp = 2;
        if (game.hp > 2) game.hp = 2;
    }
    if (b->relic_has[RELIC_GREED_JAR]) {
        b->xp_mult    *= 1.60f;
        b->score_mult *= 1.60f;
        b->no_reroll   = 1;
        game.rerolls   = 0;
    }
    if (b->relic_has[RELIC_HAKUREI_BOW]) {
        b->graze_r    *= 1.50f;
        b->core_r     -= 1.0f;
        b->graze_mult *= 2.0f;
    }
    if (b->relic_has[RELIC_WAFER_ARMOR]) {
        b->gravity_mult *= 1.12f;
    }
    if (b->relic_has[RELIC_ETERNAL_BOMB]) {
        b->bomb_dmg_mult *= 1.40f;
        b->no_heal_drop   = 1;
    }
    if (b->relic_has[RELIC_PIPE_TAX]) {
        b->pipe_tax = 1;
    }
    if (b->relic_has[RELIC_BERSERK_SOUL] && missing_hp > 0) {
        rate_mult   *= 1.0f + 0.25f * (float)missing_hp;
        b->dmg_mult *= 1.0f + 0.35f * (float)missing_hp;
    }

    if (b->core_r < 2.2f) b->core_r = 2.2f;

    if (game.bird.fever_stacks > 0)
        rate_mult *= 1.0f + 0.06f * (float)game.bird.fever_stacks;

    b->fire_interval = 0.42f / rate_mult;
    if (b->fire_interval < 0.065f) b->fire_interval = 0.065f;
}

/* ---------------- 等级分层抽卡权重 & Boss 专属掉落池 ---------------- */

static int card_is_eligible(int id)
{
    const CardDef *c = &g_cards[id];
    if (game.build.card_lv[id] >= c->max_lv)
        return 0;
    if (c->req1 >= 0 && game.build.card_lv[c->req1] < c->req1_lv)
        return 0;
    if (c->req2 >= 0 && game.build.card_lv[c->req2] < c->req2_lv)
        return 0;
    return 1;
}

/* 普通升级权重：严格按等级分层，且永远不掉传说/超武 */
static int card_normal_weight(int id)
{
    const CardDef *c = &g_cards[id];
    int w = 0;

    /* 传说与超武永远只由 Boss 掉落！ */
    if (c->rarity == RARITY_LEGEND || c->rarity == RARITY_EVOLVE)
        return 0;

    if (game.level <= 10) {
        /* 前 10 级：普通微调为主，少量稀有中期卡开始冒头，史诗仍为 0 */
        if (c->rarity == RARITY_COMMON)      w = 82;
        else if (c->rarity == RARITY_RARE)   w = 18;
        else                                 w = 0;
    } else if (game.level <= 20) {
        /* 11~20 级：中期卡主场——稀有与史诗成为主力，普通卡让位 */
        if (c->rarity == RARITY_COMMON)      w = 34;
        else if (c->rarity == RARITY_RARE)   w = 44;
        else if (c->rarity == RARITY_EPIC)   w = 22;
    } else {
        /* 21 级以上：中高阶卡概率显著提高，但传说/超武仍仅 Boss 专属 */
        if (c->rarity == RARITY_COMMON)      w = 28;
        else if (c->rarity == RARITY_RARE)   w = 44;
        else if (c->rarity == RARITY_EPIC)   w = 28;
    }

    if (w <= 0) return 0;

    if (game.build.tag_picks[c->tag] >= 2)
        w = w * 130 / 100;
    return (w < 1) ? 1 : w;
}

void rogue_roll_levelup_choices(void)
{
    int count = game.build.relic_has[RELIC_DICE] ? 4 : 3;
    int picked = 0;
    int used[CARD_COUNT];
    int i;

    memset(used, 0, sizeof(used));
    game.choice_count = 0;
    game.hover_choice = -1;

    /* v1.3.6 保底：每 3 次普通升级必出 1 张蓝色（稀有）卡。
       game.levelup_is_pity 在升级时由 game_add_xp 置位，重抽（R）会再次
       调用本函数，保底位在选卡/跳过前一直保留，因此重抽仍必出蓝卡。
       若当前没有符合条件的稀有卡，退化为普通抽卡并清除保底位。 */
    if (game.levelup_is_pity) {
        int rare_cands[CARD_COUNT], rn = 0;
        for (i = 0; i < CARD_EVO_MATRIX; i++) {
            if (g_cards[i].rarity == RARITY_RARE && card_is_eligible(i))
                rare_cands[rn++] = i;
        }
        if (rn > 0) {
            int cid = rare_cands[game_rand_int(0, rn - 1)];
            game.choices[picked++] = cid;
            used[cid] = 1;
        } else {
            game.levelup_is_pity = 0;
        }
    }

    while (picked < count) {
        int total_w = 0;
        int roll, acc = 0, chosen = -1;
        for (i = 0; i < CARD_EVO_MATRIX; i++) {
            if (!used[i] && card_is_eligible(i))
                total_w += card_normal_weight(i);
        }
        if (total_w <= 0)
            break;
        roll = game_rand_int(0, total_w - 1);
        for (i = 0; i < CARD_EVO_MATRIX; i++) {
            int w;
            if (used[i] || !card_is_eligible(i))
                continue;
            w = card_normal_weight(i);
            if (w <= 0) continue;
            acc += w;
            if (roll < acc) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0)
            break;
        game.choices[picked++] = chosen;
        used[chosen] = 1;
    }

    /* 兜底：若普通池全满，给任意未满非传说卡或基础伤害 */
    if (picked == 0) {
        for (i = 0; i < CARD_EVO_MATRIX && picked < count; i++) {
            if (!used[i] && g_cards[i].rarity < RARITY_LEGEND && card_is_eligible(i)) {
                game.choices[picked++] = i;
                used[i] = 1;
            }
        }
    }
    if (picked == 0) {
        game.choices[0] = CARD_BASIC_DMG;
        picked = 1;
    }
    game.choice_count = picked;
}

/* 草莓商店三选一：从指定品质里随机抽 3 张符合条件的卡（复用升级池的
   前置/满级判定）。抽不到时 choice_count 为 0，调用方不得扣费。 */
void rogue_roll_shop_choices(int rarity)
{
    int cands[CARD_COUNT], n = 0;
    int picked = 0, i;

    game.shop_choice_count = 0;
    game.hover_choice = -1;
    if (rarity < RARITY_COMMON || rarity > RARITY_LEGEND)
        return;
    for (i = 0; i < CARD_EVO_MATRIX; i++) {
        if (g_cards[i].rarity == rarity && card_is_eligible(i))
            cands[n++] = i;
    }
    while (picked < 3 && n > 0) {
        int k = game_rand_int(0, n - 1);
        game.shop_choices[picked++] = cands[k];
        cands[k] = cands[--n];
    }
    game.shop_choice_count = picked;
}

/* 首领胜利奖励池（v1.3.6 保底）：
   is_mini=1 → 小首领，首张必定是史诗（紫色）卡（中期史诗优先），
                无符合条件的史诗时退化为原中档池；
   is_mini=0 → 大 BOSS，首张必定是传说（金色）卡，无传说时退化为
                史诗保底，再无则走原概率池。超武仍按原概率出。 */
void rogue_roll_boss_card_choices(int is_mini)
{
    int count = game.build.relic_has[RELIC_DICE] ? 4 : 3;
    int picked = 0;
    int used[CARD_COUNT];
    int evo_cands[8], evo_n = 0;
    int leg_cands[16], leg_n = 0;
    int epic_cands[48], epic_n = 0;
    int rare_cands[48], rare_n = 0;
    int i;

    memset(used, 0, sizeof(used));
    game.choice_count = 0;
    game.hover_choice = -1;

    /* 1. 超武彩卡：必须满足前置才出，且第 2 关起才允许放宽（不再无条件刷） */
    for (i = CARD_EVO_MATRIX; i < CARD_COUNT; i++) {
        if (game.build.card_lv[i] >= g_cards[i].max_lv)
            continue;
        if (card_is_eligible(i) || (game.stage >= 2 && game_rand01() < 0.34f))
            evo_cands[evo_n++] = i;
    }
    /* 2. 按稀有度分桶 */
    for (i = 0; i < CARD_EVO_MATRIX; i++) {
        if (!card_is_eligible(i)) continue;
        if (g_cards[i].rarity == RARITY_LEGEND) {
            if (leg_n < 16) leg_cands[leg_n++] = i;
        } else if (g_cards[i].rarity == RARITY_EPIC) {
            /* 新中期卡是史诗主力，权重更高 */
            if (i >= CARD_MID_ROF2 && i <= CARD_MID_BOOM) {
                if (epic_n < 46) epic_cands[epic_n++] = i;
                if (epic_n < 48) epic_cands[epic_n++] = i;
            } else if (epic_n < 48) {
                epic_cands[epic_n++] = i;
            }
        } else if (g_cards[i].rarity == RARITY_RARE) {
            if (rare_n < 48) rare_cands[rare_n++] = i;
        }
    }

    if (is_mini) {
        /* 小首领专属池：只给 10 张新中期卡 + 稀有卡，绝不碰传说/超武/旧史诗 */
        int mid_cands[16], mid_n = 0;
        for (i = CARD_MID_ROF2; i <= CARD_MID_BOOM; i++) {
            if (game.build.card_lv[i] < g_cards[i].max_lv && card_is_eligible(i))
                mid_cands[mid_n++] = i;
        }
        /* v1.3.6 保底：首张必定是史诗（紫色）卡，中期史诗优先，
           其次旧史诗池；都没有时退化为原中档池。 */
        if (picked < count) {
            int epic_mid[48], em_n = 0, j;
            for (j = 0; j < mid_n; j++) {
                if (g_cards[mid_cands[j]].rarity == RARITY_EPIC)
                    epic_mid[em_n++] = mid_cands[j];
            }
            if (em_n == 0) {
                for (j = 0; j < epic_n && em_n < 48; j++)
                    epic_mid[em_n++] = epic_cands[j];
            }
            if (em_n > 0) {
                int k = game_rand_int(0, em_n - 1);
                int cid = epic_mid[k];
                game.choices[picked++] = cid;
                used[cid] = 1;
                /* 从中期候选里删掉它，避免后面重复抽到 */
                for (j = 0; j < mid_n; j++) {
                    if (mid_cands[j] == cid) {
                        mid_cands[j] = mid_cands[--mid_n];
                        break;
                    }
                }
            }
        }
        /* 首张必定是中期卡；拿满后退稀有 */
        if (picked < count) {
            if (mid_n > 0) {
                int k = game_rand_int(0, mid_n - 1);
                int cid = mid_cands[k];
                game.choices[picked++] = cid;
                used[cid] = 1;
                mid_cands[k] = mid_cands[--mid_n];
            } else if (rare_n > 0) {
                int k = game_rand_int(0, rare_n - 1);
                int cid = rare_cands[k];
                game.choices[picked++] = cid;
                used[cid] = 1;
                rare_cands[k] = rare_cands[--rare_n];
            }
        }
        while (picked < count) {
            int cid = -1;
            if (mid_n > 0 && game_rand01() < 0.70f) {
                int k = game_rand_int(0, mid_n - 1);
                cid = mid_cands[k];
                mid_cands[k] = mid_cands[--mid_n];
            } else if (rare_n > 0) {
                int k = game_rand_int(0, rare_n - 1);
                cid = rare_cands[k];
                rare_cands[k] = rare_cands[--rare_n];
            } else if (mid_n > 0) {
                int k = game_rand_int(0, mid_n - 1);
                cid = mid_cands[k];
                mid_cands[k] = mid_cands[--mid_n];
            } else {
                break;
            }
            if (cid >= 0 && !used[cid]) {
                game.choices[picked++] = cid;
                used[cid] = 1;
            }
        }
    } else {
        /* v1.3.6 保底：大 BOSS 首张必定是传说（金色）卡；没有符合条件
           的传说时退化为史诗保底；都没有才走原概率池。 */
        if (leg_n > 0 && picked < count) {
            int k = game_rand_int(0, leg_n - 1);
            int cid = leg_cands[k];
            game.choices[picked++] = cid;
            used[cid] = 1;
            leg_cands[k] = leg_cands[--leg_n];
        } else if (epic_n > 0 && picked < count) {
            int k = game_rand_int(0, epic_n - 1);
            int cid = epic_cands[k];
            epic_cands[k] = epic_cands[--epic_n];
            game.choices[picked++] = cid;
            used[cid] = 1;
        }
        /* 大 BOSS：26% 概率塞一张超武、30% 塞一张传说，其余用中期史诗/稀有填 */
        if (evo_n > 0 && picked < count && game_rand01() < 0.26f) {
            int k = game_rand_int(0, evo_n - 1);
            int cid = evo_cands[k];
            game.choices[picked++] = cid;
            used[cid] = 1;
            evo_cands[k] = evo_cands[--evo_n];
        }
        if (leg_n > 0 && picked < count && game_rand01() < 0.30f) {
            int k = game_rand_int(0, leg_n - 1);
            int cid = leg_cands[k];
            game.choices[picked++] = cid;
            used[cid] = 1;
            leg_cands[k] = leg_cands[--leg_n];
        }
        while (picked < count && epic_n > 0) {
            int k = game_rand_int(0, epic_n - 1);
            int cid = epic_cands[k];
            epic_cands[k] = epic_cands[--epic_n];
            if (!used[cid]) {
                game.choices[picked++] = cid;
                used[cid] = 1;
            }
        }
        /* 还差就再尝试一次超武/传说，最后补稀有 */
        while (picked < count && (evo_n > 0 || leg_n > 0)) {
            int cid = -1;
            if (evo_n > 0 && game_rand01() < 0.22f) {
                int k = game_rand_int(0, evo_n - 1);
                cid = evo_cands[k];
                evo_cands[k] = evo_cands[--evo_n];
            } else if (leg_n > 0) {
                int k = game_rand_int(0, leg_n - 1);
                cid = leg_cands[k];
                leg_cands[k] = leg_cands[--leg_n];
            }
            if (cid >= 0 && !used[cid]) {
                game.choices[picked++] = cid;
                used[cid] = 1;
            }
        }
        while (picked < count && rare_n > 0) {
            int k = game_rand_int(0, rare_n - 1);
            int cid = rare_cands[k];
            rare_cands[k] = rare_cands[--rare_n];
            if (!used[cid]) {
                game.choices[picked++] = cid;
                used[cid] = 1;
            }
        }
    }

    if (picked == 0) {
        game.choices[0] = CARD_SWEET_HEART;
        picked = 1;
    }
    game.choice_count = picked;
}

void rogue_roll_relic_choices(void)
{
    int avail[RELIC_COUNT];
    int n = 0, i, picked = 0;

    game.choice_count = 0;
    game.hover_choice = -1;

    for (i = 0; i < RELIC_COUNT; i++) {
        if (!game.build.relic_has[i])
            avail[n++] = i;
    }
    while (picked < 2 && n > 0) {
        int k = game_rand_int(0, n - 1);
        game.choices[picked++] = avail[k];
        avail[k] = avail[n - 1];
        n--;
    }
    game.choice_count = picked;
}

void rogue_apply_card(int card_id)
{
    const CardDef *c;
    if (card_id < 0 || card_id >= CARD_COUNT)
        return;
    c = &g_cards[card_id];

    if (game.build.card_lv[card_id] < c->max_lv)
        game.build.card_lv[card_id]++;
    game.build.tag_picks[c->tag]++;
    game.build.total_cards++;

    if (card_id == CARD_BOMB_PLUS) {
        game.max_bombs++;
        if (game.bombs < game.max_bombs)
            game.bombs++;
    } else if (card_id == CARD_SWEET_HEART) {
        if (game.hp < game.max_hp) {
            game.hp++;
        } else {
            game.max_hp++;
            game.hp = game.max_hp;
        }
        if (game.build.relic_has[RELIC_GLASS_CANNON]) {
            if (game.max_hp > 2) game.max_hp = 2;
            if (game.hp > 2) game.hp = 2;
        }
    } else if (card_id == CARD_REVIVE_HEART) {
        game.build.revive_ready = 1;
    } else if (card_id == CARD_REGEN_SHIELD && game.shields == 0) {
        game.shields = 1;
    } else if (card_id == CARD_EVO_FORTRESS) {
        game.shields = 2;
    }

    rogue_recalc_build();

    if (c->rarity == RARITY_EVOLVE) {
        game_show_banner("超武进化", c->name, 2.2f);
    } else if (c->rarity == RARITY_LEGEND) {
        game_show_banner("传说强化", c->name, 1.8f);
    }
}

void rogue_apply_relic(int relic_id)
{
    if (relic_id < 0 || relic_id >= RELIC_COUNT)
        return;
    if (game.build.relic_has[relic_id])
        return;

    game.build.relic_has[relic_id] = 1;
    game.build.total_relics++;

    if (relic_id == RELIC_WAFER_ARMOR) {
        game.max_hp += 3;
        game.hp = game.max_hp;
        game.shields++;
    } else if (relic_id == RELIC_DICE) {
        if (!game.build.relic_has[RELIC_GREED_JAR])
            game.rerolls++;
    } else if (relic_id == RELIC_ETERNAL_BOMB) {
        game.bombs = game.max_bombs;
    }

    rogue_recalc_build();
    game_show_banner("获得遗物", g_relics[relic_id].name, 2.0f);
}
