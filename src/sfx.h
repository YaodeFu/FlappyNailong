#ifndef SFX_H
#define SFX_H

/* ======================================================================
   纯 C99 16-bit 街机像素合成音效引擎（零外部音频文件，双端共用）
   - 22050 Hz 单声道 16-bit PCM 实时多声道混音（16 复音，防破音软限幅）
   - Windows 由 winmm waveOut 播放，Android 由 AudioTrack 流式拉取
   ====================================================================== */

#include <stdint.h>

#define SFX_SAMPLE_RATE 22050

enum {
    SFX_FLAP = 0,       /* 扇翅轻快升调 */
    SFX_SHOOT,          /* 自动射击轻柔脉冲 */
    SFX_HIT,            /* 命中敌人打击音 */
    SFX_CRIT,           /* 暴击/重击金属清脆音 */
    SFX_KILL,           /* 小怪击破爆散音 */
    SFX_BOSS_KILL,      /* Boss 战败连环大爆 + 凯旋和弦 */
    SFX_GRAZE,          /* 东方擦弹清脆高频电音 */
    SFX_PIPE_PASS,      /* 过柱清脆双音 */
    SFX_CLOSE_PIPE,     /* 贴柱惊险高光三音 */
    SFX_RICOCHET,       /* 子弹撞柱水晶/金属弹射音 */
    SFX_ORB,            /* 吸收经验/血包清脆叮咚 */
    SFX_LEVELUP,        /* 升级 P3R 街机四音琶音 */
    SFX_CARD_PICK,      /* 选卡确认清脆短音 */
    SFX_BOMB,           /* 符卡星尘爆全屏震爆 + 星光和弦 */
    SFX_DAMAGE,         /* 受击/撞柱重创爆裂警报音 */
    SFX_SHIELD_BREAK,   /* 护盾碎裂玻璃清脆崩裂音 */
    SFX_LIGHTNING,      /* 雷云分叉电击劈裂音 */
    SFX_BOSS_WARN,      /* Boss 登场 / 换符卡宣言音效 */
    SFX_COUNT
};

enum {
    BGM_NONE    = -1,
    BGM_NORMAL  = 0,     /* 正常局内/主菜单 BGM */
    BGM_BOSS    = 1,     /* Boss 战专属 BGM */
    BGM_SHUFFLE = 2,     /* Shuffle Time 选卡专属 BGM */
    BGM_COUNT   = 3
};

void sfx_init(void);
void sfx_load_bgm(int track_id, const unsigned char *data, int size);
void sfx_set_bgm(int track_id, float target_vol);
void sfx_toggle_mute(void);
void sfx_play(int id);
void sfx_mix(int16_t *out, int sample_count);

#endif /* SFX_H */
