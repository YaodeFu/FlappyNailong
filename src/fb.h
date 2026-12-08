#ifndef FB_H
#define FB_H

/* ======================================================================
   奶龙 Flappy Bird · 东方弹幕肉鸽版（核心数据结构与跨模块声明）
   ----------------------------------------------------------------------
   纯 C99 逻辑与软件画布，无第三方库。
   - 保留原味纯上下跳（x=120），按住 Shift 进入低速显核模式
   - 全程自动射击打敌人，子弹不破坏柱子（撞柱溅火花，特定肉鸽词条可反弹/穿透）
   - 撞柱子与吃弹均为扣血 + 1.5 秒无敌保护
   - 6 大流派 36 张核心卡 + 6 张超武融合彩卡 + 8 件 Boss 遗物
   ====================================================================== */

#include <stdint.h>

/* ---------------- 画面尺寸 ---------------- */
#define WIN_W           480
#define WIN_H           720
#define GROUND_H        109
#define SKY_H           (WIN_H - GROUND_H)

/* ---------------- 玩法基础参数 ---------------- */
#define PIPE_W          70
#define PIPE_COUNT      4
#define PIPE_GAP        248
#define PIPE_SPACE      330
#define PIPE_FIRST      540

#define BIRD_X          120
#define BIRD_R          15

#define GRAVITY         860.0f
#define FLAP_VY         (-295.0f)
#define MAX_FALL        640.0f
#define SPEED           142.0f
#define SPEED_MAX       285.0f

#define PBULLET_MAX     160
#define EBULLET_MAX     256
#define ENEMY_MAX       16
#define ORB_MAX         48
#define PARTICLE_MAX    240
#define LIGHTNING_MAX   6

#define SKIN_COUNT      6
#define CARD_COUNT      64
#define RELIC_COUNT     8
#define TAG_COUNT       6
#define ACH_COUNT       12
#define ICON_SIZE       48
#define ICON_COUNT      72

#define APP_VERSION_STR     "1.3.6"
#define APP_VERSION_CODE    9
#define UPDATE_MANIFEST_URL "https://gitee.com/api/v5/repos/SaoZhengOvO/flappy-nailong/contents/version.json"

#define RECORD_FILE     "flappy_roguelike_record.txt"

/* ---------------- 游戏状态 ---------------- */
enum {
    STATE_READY        = 0,
    STATE_PLAY         = 1,
    STATE_LEVELUP      = 2,
    STATE_RELIC        = 3,
    STATE_OVER         = 4,
    STATE_REWARD_INTRO = 5,
    STATE_ROSTER       = 6
};

/* ---------------- 严格 UI 按钮命中 ID ---------------- */
enum {
    UI_HIT_NONE         = -1,
    UI_HIT_REROLL       = -2,
    UI_HIT_SKIP         = -3,
    UI_HIT_START        = 100,
    UI_HIT_ROSTER       = 101,
    UI_HIT_MUTE         = 102,
    UI_HIT_UPDATE       = 103,
    UI_HIT_TUTORIAL_OK  = 104,
    UI_HIT_UPDATE_GO    = 105,
    UI_HIT_UPDATE_CLOSE = 106,
    UI_HIT_RETRY        = 110,
    UI_HIT_TO_MENU      = 111,
    UI_HIT_TAB_SKIN     = 120,
    UI_HIT_TAB_MOB      = 121,
    UI_HIT_TAB_ITEM     = 122,
    UI_HIT_TAB_ACH      = 123,
    UI_HIT_BACK         = 124,
    UI_HIT_PAGE_PREV    = 125,
    UI_HIT_PAGE_NEXT    = 126,
    UI_HIT_SHOP         = 130,   /* 主菜单草莓商店入口 */
    UI_HIT_SHOP_CLOSE   = 131,   /* 草莓商店关闭 */
    UI_HIT_ASK_SHOP     = 132,   /* 开局询问：花草莓选天赋（打开商店） */
    UI_HIT_ASK_START    = 133,   /* 开局询问：直接开始 */
    UI_HIT_SHOP_TIER_BASE = 140, /* 草莓商店档位行：140..143（普通/稀有/史诗/传说） */
    UI_HIT_SHOP_REROLL  = 144,   /* 草莓商店刷新三选一（1 草莓） */
    UI_HIT_SHOP_PICK_BASE = 150, /* 草莓商店三选一卡片：150..152 */
    UI_HIT_SKIN_BASE    = 200
};

/* ---------------- 在线更新状态 ---------------- */
enum {
    UPD_IDLE        = 0,
    UPD_CHECKING    = 1,
    UPD_UP_TO_DATE  = 2,
    UPD_AVAILABLE   = 3,
    UPD_DOWNLOADING = 4,
    UPD_READY       = 5,
    UPD_ERROR       = 6
};

/* ---------------- 成就编号（12 项） ---------------- */
enum {
    ACH_SCORE_1500  = 0,
    ACH_GRAZE_30    = 1,
    ACH_SCORE_4000  = 2,
    ACH_BOSS_EGG    = 3,
    ACH_LEVEL_10    = 4,
    ACH_BOSS_POOP   = 5,
    ACH_PIPES_50    = 6,
    ACH_SCORE_10000 = 7,
    ACH_NOHIT_BOSS  = 8,
    ACH_BOSS_5      = 9,
    ACH_STRAWBERRY_3   = 10, /* v1.3.6 累计收集到 3 颗草莓 */
    ACH_STRAWBERRY_GOLD = 11 /* v1.3.6 收集到一颗金草莓 */
};

/* ---------------- 资源编号（对应 resource.rc） ---------------- */
enum {
    ASSET_BG = 0,
    ASSET_GROUND,
    ASSET_BIRD0,
    ASSET_BIRD1,
    ASSET_BIRD2,
    ASSET_BIRD3,
    ASSET_BIRD4,
    ASSET_BIRD5,
    ASSET_BULLET,
    ASSET_PIPE0_BODY,
    ASSET_PIPE0_CAP,
    ASSET_PIPE1_BODY,
    ASSET_PIPE1_CAP,
    ASSET_PIPE2_BODY,
    ASSET_PIPE2_CAP,
    ASSET_MOB_MOUSE,
    ASSET_MOB_DOG,
    ASSET_MOB_SNAKE,
    ASSET_MOB_PIG,
    ASSET_MOB_CHICKEN,
    ASSET_MOB_COW,
    ASSET_BOSS_EGG,
    ASSET_BOSS_POOP,
    ASSET_ICONS,
    ASSET_MOB_SEAL,
    ASSET_MOB_THIEF,
    ASSET_MOB_BALLOON,
    ASSET_MOB_GOOSE,
    ASSET_MOB_ZEBRA,
    ASSET_MOB_MOSQUITO,
    ASSET_BOSS_PLANE,
    ASSET_BOSS_OCTO,
    ASSET_BOSS_SUN,
    ASSET_STRAWBERRY,      /* Celeste 原作红草莓（16x16） */
    ASSET_STRAWBERRY_GOLD, /* 金草莓（Celeste 原作 18x16 独立贴图，非红草莓改色；
                               源图 10 倍最近邻放大存放为 180x160，游戏内仍按 36x32 显示） */
    ASSET_COUNT
};

/* ---------------- 肉鸽品质与流派 ---------------- */
enum {
    RARITY_COMMON = 0,
    RARITY_RARE   = 1,
    RARITY_EPIC   = 2,
    RARITY_LEGEND = 3,
    RARITY_EVOLVE = 4
};

enum {
    TAG_FIRE    = 0,   /* 弹幕狂潮 */
    TAG_HOMING  = 1,   /* 追踪浮游 */
    TAG_GRAZE   = 2,   /* 东方擦弹 */
    TAG_FLAP    = 3,   /* 扇翅节奏 */
    TAG_BOMB    = 4,   /* 符卡核爆 */
    TAG_DEFENSE = 5    /* 糖衣续航 */
};

/* ---------------- 64 张卡牌编号（36 核心 + 12 基础 + 10 中期 + 6 超武） ---------------- */
enum {
    /* 流派 1：弹幕狂潮 */
    CARD_MULTI_SHOT = 0,
    CARD_RAPID_FIRE,
    CARD_HEAVY_SHOT,
    CARD_DIAG_SHOT,
    CARD_PIPE_BOUNCE,
    CARD_PIERCE_SHOT,
    /* 流派 2：追踪浮游 */
    CARD_HOMING,
    CARD_MINION_DRAGON,
    CARD_BOOMERANG,
    CARD_LIGHTNING,
    CARD_SPLIT_SHOT,
    CARD_FOCUS_ARRAY,
    /* 流派 3：东方擦弹 */
    CARD_TINY_CORE,
    CARD_GRAZE_MAGNET,
    CARD_GRAZE_COUNTER,
    CARD_GRAZE_BOMB,
    CARD_GRAZE_FEVER,
    CARD_TIME_WATCH,
    /* 流派 4：扇翅节奏 */
    CARD_LIGHT_WINGS,
    CARD_PIPE_CHARGE,
    CARD_FLAP_WAVE,
    CARD_DIVE_BREATH,
    CARD_CLOSE_PIPE,
    CARD_HOVER_GLIDE,
    /* 流派 5：符卡核爆 */
    CARD_BOMB_PLUS,
    CARD_KILL_BOOM,
    CARD_KILL_CLEAR,
    CARD_AUTO_BOMB,
    CARD_BOMB_AFTER,
    CARD_STAR_HARVEST,
    /* 流派 6：糖衣续航 */
    CARD_SWEET_HEART,
    CARD_ORB_MAGNET,
    CARD_REGEN_SHIELD,
    CARD_LONG_INVULN,
    CARD_SHIELD_BLAST,
    CARD_REVIVE_HEART,
    /* 12 张基础微调卡（前期主要升级池） */
    CARD_BASIC_ROF,
    CARD_BASIC_DMG,
    CARD_BASIC_BULLET,
    CARD_BASIC_XP,
    CARD_BASIC_SCORE,
    CARD_BASIC_CHARGE,
    CARD_BASIC_GRAZE,
    CARD_BASIC_MAGNET,
    CARD_BASIC_INVULN,
    CARD_BASIC_HEAL_DROP,
    CARD_BASIC_PIPE_SPD,
    CARD_BASIC_GRAV,
    /* 10 张中期过渡卡（8~20 级升级池主力，填补前期与超武之间的断层） */
    CARD_MID_ROF2,      /* 超频连射 */
    CARD_MID_DMG2,      /* 过载糖芯 */
    CARD_MID_WAYS,      /* 双发弹道 */
    CARD_MID_BOUNCE,    /* 多段弹射 */
    CARD_MID_HOMING,    /* 锐化导引 */
    CARD_MID_MINION,    /* 随行小龙 */
    CARD_MID_PIERCE,    /* 糖针穿透 */
    CARD_MID_GRAZE,     /* 擦弹增幅 */
    CARD_MID_MAGNET,    /* 糖心引力 */
    CARD_MID_BOOM,      /* 爆破扩散 */
    /* 6 张超武融合彩卡（仅 Boss 掉落） */
    CARD_EVO_MATRIX,
    CARD_EVO_FLEET,
    CARD_EVO_TIMESTOP,
    CARD_EVO_STORM,
    CARD_EVO_CRIMSON,
    CARD_EVO_FORTRESS
};

/* ---------------- 8 件 Boss 遗物编号 ---------------- */
enum {
    RELIC_DICE = 0,
    RELIC_GLASS_CANNON,
    RELIC_GREED_JAR,
    RELIC_HAKUREI_BOW,
    RELIC_WAFER_ARMOR,
    RELIC_ETERNAL_BOMB,
    RELIC_PIPE_TAX,
    RELIC_BERSERK_SOUL
};

/* ---------------- 子弹/敌人/道具样式 ---------------- */
enum {
    PB_NORMAL    = 0,
    PB_BOOMERANG = 1,
    PB_BREATH    = 2,
    PB_BLADE     = 3,
    PB_NUKE      = 4,
    PB_BEAM      = 5,
    PB_STAR      = 6,
    PB_CHARGE    = 7
};

enum {
    EB_ORB  = 0,
    EB_RICE = 1,
    EB_STAR = 2,
    EB_BIG  = 3
};

enum {
    EN_MOUSE      = 0,  /* T1 最弱 实体 */
    EN_SEAL       = 1,  /* T1 奶海豹 实体 */
    EN_SNAKE      = 2,  /* T2 奶蛇 穿墙 */
    EN_DOG        = 3,  /* T2 奶狗 实体 */
    EN_THIEF      = 4,  /* T2 蒙面奶贼 穿墙 */
    EN_GOOSE      = 5,  /* T2 长颈奶鹅 实体 */
    EN_PIG        = 6,  /* T3 奶猪 实体 */
    EN_MOSQUITO   = 7,  /* T3 奶蚊 穿墙 */
    EN_CHICKEN    = 8,  /* T3 奶鸡 实体 */
    EN_BALLOON    = 9,  /* T4 倒吊气球奶 穿墙 */
    EN_ZEBRA      = 10, /* T4 奶斑马 实体 */
    EN_COW        = 11, /* T4 奶牛 实体 */
    EN_BOSS_EGG   = 12, /* Stage 1 Boss */
    EN_BOSS_POOP  = 13, /* Stage 2 Boss */
    EN_BOSS_PLANE = 14, /* Stage 3 Boss */
    EN_BOSS_OCTO  = 15, /* Stage 4 Boss */
    EN_BOSS_SUN   = 16, /* Stage 5 Boss */
    EN_TYPE_COUNT = 17
};

enum {
    ORB_XP     = 0,
    ORB_HEAL   = 1,
    ORB_BOMB   = 2,
    ORB_PIERCE = 3,
    ORB_BUFF_FIRE   = 4, /* 火力球：10 秒内所有攻击 +30% */
    ORB_BUFF_INVULN = 5, /* 无敌球：5 秒内不掉护盾和血量 */
    ORB_BUFF_HOMING = 6  /* 追踪球：8 秒内所有子弹追踪 */
};

/* v1.3.6 新增：Boss 每阶段掉落经验 X 的定义。
   注意：v1.3.5 及之前换阶段时并不掉经验，X 是本次新定义的数值，
   击败 Boss 时掉落 2X 点经验球。 */
#define BOSS_PHASE_XP(st) (30 + 10 * ((st) - 1))
/* v1.3.6 子机伤害系数：所有子机（迷你跟班龙 / 奶龙从者 / 聚焦阵列 /
   奶龙大舰队）单发伤害 = 原值 x 0.3，统一在 fire_minions() 里乘一次。
   主炮（auto_fire_main 各皮肤分支，含葡萄紫环绕浮游星弹）与皮肤
   技能（幻影舰队 / 激光 / 弹幕转化）伤害不受影响。 */
#define MINION_DMG_MULT 0.3f

/* 草莓（Celeste 机制） */
#define STRAWBERRY_MAX  4
typedef struct {
    float x, y;
    int   active;
    int   golden;       /* 1 = 金草莓（价值 5 颗红草莓） */
    int   carried;      /* 1 = 已吃到，正在携带等待收集 */
    float carry_timer;  /* 红草莓：携带后无伤倒计时（2 秒即收集） */
    float bob;          /* 漂浮相位 */
} Strawberry;

typedef struct {
    int         type;
    int         asset_id;
    int         is_boss;
    int         phase_wall;   /* 1=穿墙特性 0=实体不可穿管 */
    int         stars;        /* 1..5 强度星级 */
    const char *name;
    const char *tier_tag;
    const char *desc;
} EnemyDexDef;

/* ---------------- 核心结构体 ---------------- */
typedef struct {
    float x;
    float gap_top;
    float gap_h;     /* 随阶段动态收窄的管道缺口高度 */
    int   scored;
    int   active;
    int   variant;   /* 0 威化 1 蛋筒 2 草莓蛋糕 */
} Pipe;

typedef struct {
    float y;
    float vy;
    float wing;
    float flap_anim;      /* 跳跃拍翅平滑动画计时 1.0 -> 0.0 */
    float angle;
    int   focus;          /* 1 = 按住 Shift 低速显核模式 */
    float invuln;         /* 无敌剩余秒数 */
    float fall_time;      /* 连续下坠秒数（供俯冲龙息用） */
    float pipe_buff;      /* 过柱蓄能剩余秒数 */
    float bomb_after;     /* 符卡余威剩余秒数 */
    float pierce_buff;    /* 捡到穿墙糖弹道具的剩余穿墙秒数 */
    float fire_buff;      /* v1.3.6 火力球：剩余秒数（攻击 +30%） */
    float buff_invuln;    /* v1.3.6 无敌球：剩余秒数（不掉盾不掉血） */
    float homing_buff;    /* v1.3.6 追踪球：剩余秒数（子弹全追踪） */
    int   holding;        /* 1 = 正在长按（供海洋蓝蓄力炮用） */
    float hold_time;      /* 连续按住秒数 */
    float charge_t;       /* 当前蓄力值 0..1.4 秒 */
    float dark_hour_t;    /* 薄荷青技能：苍蓝影时间冻结剩余秒数 */
    float laser_t;        /* 海洋蓝技能：海神龙息炮剩余秒数 */
    float laser_tick;
    float sakura_t;       /* 樱花粉技能：绯樱镜界反弹剩余秒数 */
    float phantom_t;      /* 葡萄紫技能：幻影舰队落雷剩余秒数 */
    float phantom_tick;
    float sanctuary_t;    /* 焦糖绿技能：糖心圣域霸体剩余秒数 */
    float frenzy_t;       /* 焦糖绿满血增伤剩余秒数 */
    float flap_wave_cd;   /* 振翅冲击波冷却 */
    float wave_vis;       /* 冲击波视觉扩散计时 */
    float wave_vis_r;
    float time_energy;    /* 时停怀表能量 0..1 */
    int   time_active;    /* 当前是否处于时停减速 */
    float fever_timer;    /* 狂热连擦衰减计时 */
    int   fever_stacks;   /* 狂热连擦当前层数 */
} Bird;

typedef struct {
    float x, y;
    float vx, vy;
    float r;
    float dmg;
    float life;
    int   color;          /* 0xRRGGBB */
    int   type;
    int   active;
    float homing;         /* 追踪角速度（0 = 不追踪） */
    int   pierce;         /* 剩余穿透次数 */
    int   bounce_left;    /* 剩余柱面反弹次数 */
    int   split_cnt;      /* 命中分裂数量 */
    int   clear_danmaku;  /* 1 = 飞行路径切碎敌弹 */
    int   last_hit_id;    /* 防止穿透同一帧连判同一个敌人 */
    float spin;
} PBullet;

typedef struct {
    float x, y;
    float vx, vy;
    float ax, ay;
    float spin_rate;      /* 弧线弹角速度（弧度/秒） */
    float r;
    int   color;          /* 0xRRGGBB */
    int   style;          /* EB_* */
    int   grazed;         /* 是否已触发过擦弹 */
    int   active;
    float freeze;         /* 时停反击冻结剩余秒数 */
} EBullet;

typedef struct {
    int   id;             /* 唯一生成序号 */
    int   type;           /* EN_* */
    int   active;
    int   is_boss;
    int   is_mini;        /* 1 = 中段小首领（阶段不推进，奖励降档） */
    float x, y;
    float vx, vy;
    float target_x;
    float base_y;
    float r;
    float hp;
    float max_hp;
    float age;
    float shoot_cd;
    float flash;
    int   pattern_step;
    int   boss_phase;     /* 0 非符 1 一符 2 二符 */
    float phase_angle;
    float recoil;         /* 发射后坐力挤压动画 1->0 */
    float charge_t;       /* 蓄力预警抖动 0->1 */
    float scale_x;        /* X 弹性缩放 */
    float scale_y;        /* Y 弹性缩放 */
    int   phasing_now;    /* 1 = 正在穿透管道（显示半透明穿墙特效） */
} Enemy;

typedef struct {
    float x, y;
    float vx, vy;
    int   type;           /* ORB_* */
    int   value;
    int   active;
} Orb;

typedef struct {
    float x, y;
    float vx, vy;
    float life;
    float max_life;
    float size;
    int   color;
    int   active;
} Particle;

typedef struct {
    float x0, y0, x1, y1;
    float life;
    int   active;
} Lightning;

typedef struct {
    int         id;
    const char *name;
    const char *desc;
    int         rarity;
    int         tag;
    int         max_lv;
    int         req1;
    int         req1_lv;
    int         req2;
    int         req2_lv;
} CardDef;

typedef struct {
    int         id;
    const char *name;
    const char *desc;
    const char *tradeoff;
} RelicDef;

typedef struct {
    int         id;
    const char *name;
    const char *desc;
    int         unlock_skin; /* -1 无皮肤解锁, 1..5 对应奶龙配色 */
} AchDef;

typedef struct {
    int   card_lv[CARD_COUNT];
    int   relic_has[RELIC_COUNT];
    int   tag_picks[TAG_COUNT];
    int   total_cards;
    int   total_relics;

    /* 派生属性（由 rogue_recalc_build 统一计算） */
    int   ways;
    float fire_interval;
    float dmg_mult;
    float bullet_scale;
    int   diag_lv;
    int   bounce_lv;
    int   pierce_lv;

    float homing_turn;
    int   minions;
    int   boomerang_lv;
    float lightning_cd;
    int   split_cnt;
    int   focus_array;

    float core_r;
    float graze_r;
    float graze_mult;
    int   graze_counter_need;
    int   graze_bomb_need;
    int   fever_max;
    int   time_watch;

    float gravity_mult;
    float max_fall_mult;
    float pipe_buff_mult;
    float flap_wave_r;
    float flap_wave_cd;
    int   dive_breath_lv;
    int   close_pipe_lv;
    int   hover_glide;

    float kill_boom_r;
    float kill_boom_dmg;
    float kill_clear_r;
    int   auto_bomb_lv;
    float bomb_after_dur;
    int   bomb_nuke_step;
    float bomb_dmg_mult;

    float magnet_r;
    float shield_cd;
    int   shield_max;
    float invuln_bonus;
    float shield_blast_r;
    int   revive_ready;

    int   evo_matrix;
    int   evo_fleet;
    int   evo_timestop;
    int   evo_storm;
    int   evo_crimson;
    int   evo_fortress;

    float xp_mult;
    float score_mult;
    float charge_mult;
    float heal_drop_bonus;
    int   no_reroll;
    int   no_heal_drop;
    int   pipe_tax;
} Build;

typedef struct {
    Bird      bird;
    Pipe      pipes[PIPE_COUNT];
    PBullet   pbullets[PBULLET_MAX];
    EBullet   ebullets[EBULLET_MAX];
    Enemy     enemies[ENEMY_MAX];
    Orb       orbs[ORB_MAX];
    Particle  parts[PARTICLE_MAX];
    Lightning bolts[LIGHTNING_MAX];
    Build     build;

    int       state;
    int       skin;
    int       score;
    int       best;
    int       best_stage;
    int       flash;

    /* 血量、护盾、符卡、经验、阶段 */
    int       hp;
    int       max_hp;
    int       shields;
    float     shield_timer;
    int       bombs;
    int       max_bombs;
    int       bomb_charge;       /* 0..100 百分比 */
    float     bomb_fx;           /* 符卡全屏光波视觉计时 */

    int       level;
    int       xp;
    int       xp_need;
    int       stage;             /* 1, 2, 3... */
    float     stage_time;
    int       boss_active;       /* 1 = Boss 战进行中（停刷柱子） */
    int       boss_pending;      /* 1 = 已停刷柱子，等场上柱子滚出后 Boss 登场 */
    int       mini_pending;      /* 1 = 小首领预警中，等场上柱子滚出 */
    int       mini_boss_active;  /* 1 = 小首领战中 */
    int       mini_boss_done;    /* 1 = 本阶段小首领已打完 */
    int       pipes_passed;
    int       pipes_for_tax;
    int       pipes_until_mob;   /* 前期每 2~3 根管道刷 1 只怪的倒计时 */
    float     cur_pipe_gap;      /* 当前阶段动态通道高度 */
    int       kills;
    int       graze_total;
    int       graze_counter_acc;
    int       graze_bomb_acc;
    int       crimson_acc;
    int       shot_counter;

    /* 计时器 */
    float     speed;
    float     shake;
    float     fire_cool;
    float     minion_cool;
    float     lightning_timer;
    float     enemy_spawn_cd;
    float     time;

    /* 横幅提示（Boss 符卡宣言 / 进化提示 / 擦柱提示） */
    float     banner_timer;
    char      banner_title[96];
    char      banner_sub[96];

    /* 升级/遗物选卡 UI 状态 */
    int       choice_count;
    int       choices[4];
    int       rerolls;
    int       hover_choice;
    int       evo_pity;          /* 超武保底计数 */
    int       levelups_since_blue; /* v1.3.6 普通升级保底蓝卡计数 */
    int       levelup_is_pity;     /* v1.3.6 本次升级为保底局（重抽仍保底） */

    /* 草莓（Celeste 机制，v1.3.6） */
    Strawberry berries[STRAWBERRY_MAX];
    int       berries_this_stage; /* 本 stage 已刷红草莓数（上限 2） */
    int       stage_took_hit;     /* 本 stage 是否受过伤（掉盾也算） */
    int       strawberries;       /* 永久草莓总数（存档） */
    int       strawberries_earned; /* 累计收集草莓总数（存档，不随商店消费减少） */
    int       shop_picked_card;   /* 草莓商店已购开局天赋（-1 = 未买） */
    int       show_shop;          /* 1 = 草莓商店面板打开 */
    int       show_start_ask;     /* 1 = 开局前询问是否花草莓选天赋 */
    int       shop_rarity;        /* 商店当前档位（-1 未选，0 普通 1 稀有 2 史诗 3 传说） */
    int       shop_choices[3];
    int       shop_choice_count;

    /* 成就与奶龙解锁持久化数据 */
    uint32_t  ach_mask;
    uint32_t  skin_mask;         /* bit 0 (黄色奶龙) 始终为 1 */
    uint32_t  seen_enemies;      /* 已遭遇/击杀怪物图鉴掩码 */
    int       best_level;
    int       best_graze;
    int       total_kills;
    int       total_boss_kills;
    int       total_pipes;
    int       boss_took_hit;

    /* 奖励前置动画 & Boss 双重奖励流 */
    int       reward_next_state;
    int       reward_is_boss_card;
    int       reward_is_mini_card;  /* 1 = 小首领档奖励，重抽时仍走中档池 */
    int       boss_relic_pending;
    float     reward_intro_timer;
    float     reward_intro_dur;

    /* P3R UI 动效、输入防误触锁与两段式三色转场 */
    float     state_timer;
    float     ui_input_lock;
    float     trans_timer;
    float     trans_dur;
    int       trans_action;      /* 0=纯特效 1=开局 2=图鉴 3=主菜单 */
    int       trans_param;
    int       trans_switched;    /* 0=遮蔽前半段 1=已切界面、拉开后半段 */
    float     card_hover_anim[4];
    float     btn_hover_anim[4];
    float     btn_flash_timer;
    int       btn_flash_id;
    int       hover_ui_btn;
    float     score_disp;
    float     xp_disp;
    float     xp_flash;
    float     boss_hp_trail;

    /* 首次点击开始游戏操作说明弹窗 */
    int       tutorial_seen;
    int       show_tutorial;
    float     tutorial_anim;

    /* 外部底部装备栏标志（高屏手机在画布下方渲染，PC在画布内底栏渲染） */
    int       external_tray;

    /* Gitee 在线更新状态 */
    int       show_update_modal;
    float     update_modal_anim;
    int       update_status;
    int       update_progress;
    char      update_ver[32];
    char      update_log[128];

    /* 角色 & 成就图鉴状态 */
    int       roster_tab;        /* 0 = 奶龙角色, 1 = 成就系统 */
    int       roster_page;       /* 成就翻页 0 / 1 */
    float     roster_tab_anim;

    /* 隐藏彩蛋：图鉴里角色标签连点 6 次 + 成就标签连点 7 次 = 解锁全部奶龙 */
    int       egg_skin_taps;
    int       egg_ach_taps;

    /* 成就解锁弹出提示 Toast */
    float     toast_timer;
    char      toast_title[96];
    char      toast_sub[96];
} Game;

extern Game game;

/* ---------------- 逻辑层（game.c） ---------------- */
void  game_init(void);
void  game_start(void);
void  game_try_start(void); /* 点开局：有草莓且未选开局天赋时先弹询问框 */
void  game_update(float dt);
void  game_flap(void);
void  game_hold_input(int down);
void  game_set_focus(int down);
void  game_use_bomb(void);
float game_stage_pipe_gap(int stage);
void  game_set_skin(int index);
void  game_pick_choice(int slot_idx);
void  game_reroll_choices(void);
void  game_skip_choice(void);
void  game_handle_ui_click(int cx, int cy);
void  game_handle_ui_hover(int cx, int cy);
void  game_open_roster(int tab);
void  game_return_to_menu(void);
int   game_skin_unlocked(int skin);
int   game_ach_unlocked(int ach_id);
const AchDef *game_ach_def(int ach_id);
const char   *game_skin_unlock_hint(int skin);
void  game_save_progress(void);
void  game_set_external_tray(int has_tray);
void  game_set_update_state(int status, int progress, const char *ver, const char *log);
int   game_xp_need_for_level(int level);
void  game_shop_toggle(void);
void  game_shop_close(void);
void  game_shop_pick_tier(int tier);
void  game_shop_reroll(void);
void  game_shop_pick_choice(int slot);
int   game_shop_tier_price(int tier);
int   game_collect_inventory(int *icon_ids, int *levels, int *rarities, int max_n);
void  game_seed_from(unsigned long seed);

/* ---------------- 平台更新回调（由 main.c / android_jni.c 实现） ---------------- */
void  platform_check_update(void);
void  platform_start_update(void);
float game_rand01(void);
int   game_rand_int(int lo, int hi);

void  game_spawn_particle(float x, float y, float vx, float vy,
                          float life, float size, int color);
void  game_spawn_orb(float x, float y, int type, int value);
void  game_spawn_random_buff_orb(float x, float y);
void  game_spawn_pbullet(float x, float y, float vx, float vy,
                         float r, float dmg, int color, int type,
                         float homing, int pierce, int bounce,
                         int split_cnt, int clear_danmaku);
void  game_show_banner(const char *title, const char *sub, float sec);
void  game_add_xp(int amount);
void  game_add_bomb_charge(int pct);
void  game_on_enemy_killed(int idx);
void  game_damage_player(int from_pipe);

/* ---------------- 肉鸽层（rogue.c） ---------------- */
const CardDef  *rogue_card_def(int id);
const RelicDef *rogue_relic_def(int id);
const char     *rogue_rarity_name(int rarity);
uint32_t        rogue_rarity_color(int rarity);
const char     *rogue_tag_name(int tag);
const char     *rogue_skin_passive_title(int skin);
const char     *rogue_skin_passive_desc(int skin);
const char     *rogue_skin_skill_name(int skin);
const char     *rogue_skin_attack_desc(int skin);

void  rogue_init_build(int skin);
void  rogue_recalc_build(void);
void  rogue_roll_levelup_choices(void);
void  rogue_roll_shop_choices(int rarity);
void  rogue_roll_boss_card_choices(int is_mini);
void  rogue_roll_relic_choices(void);
void  rogue_apply_card(int card_id);
void  rogue_apply_relic(int relic_id);

/* ---------------- 敌人与弹幕层（enemy.c / danmaku.c） ---------------- */
void  enemy_reset_all(void);
void  enemy_update_all(float dt);
void  enemy_spawn_one_for_pipe(void);
void  enemy_spawn_boss(int stage);
void  enemy_spawn_mini_boss(int stage);
int   enemy_find_nearest(float x, float y, int ignore_id);
int   enemy_find_highest_hp(void);
void  enemy_hit(int idx, float dmg);
const EnemyDexDef *enemy_dex_def(int type);
const char *enemy_boss_name(int type, int stage);
const char *enemy_mini_boss_name(int type);
const char *enemy_spell_name(int type, int phase);

void  danmaku_reset_all(void);
void  danmaku_spawn(float x, float y, float vx, float vy,
                    float ax, float ay, float spin_rate,
                    float r, int color, int style);
void  danmaku_fire_aimed(float x, float y, float speed, float spread_rad,
                         int count, float r, int color, int style);
void  danmaku_fire_ring(float x, float y, float speed, int count,
                        float offset_rad, float spin_rate,
                        float r, int color, int style);
int   danmaku_clear_radius(float cx, float cy, float radius, int give_score);
int   danmaku_clear_all(int give_score);
void  danmaku_freeze_radius(float cx, float cy, float radius, float sec);
void  danmaku_update_all(float dt);

/* ---------------- 存档（record.c） ---------------- */
typedef struct {
    int      best;
    int      best_stage;
    int      skin;
    uint32_t ach_mask;
    uint32_t skin_mask;
    int      best_level;
    int      best_graze;
    int      total_kills;
    int      total_boss_kills;
    int      total_pipes;
    int      tutorial_seen;
    uint32_t seen_enemies;
    int      strawberries;   /* v1.3.6 永久草莓总数 */
    int      strawberries_earned; /* v1.3.6 累计收集草莓总数（成就用，不随消费减少） */
} SaveData;

int   record_load_all(const char *filename, SaveData *out);
void  record_save_all(const char *filename, const SaveData *in);
int   record_load(const char *filename, int *best, int *best_stage, int *skin);
void  record_save(const char *filename, int best, int best_stage, int skin);

/* ---------------- 渲染层（render.c） ---------------- */
void  render_frame(void *canvas);
void  render_bottom_tray(void *canvas);
int   render_choice_hit_test(int canvas_x, int canvas_y);
int   render_ui_hit_test(int canvas_x, int canvas_y);

#endif /* FB_H */
