/* ======================================================================
   16-bit 街机像素合成音效实现（方波 / 三角波 / 噪声 / 扫频 / 琶音）
   ====================================================================== */

#include "sfx.h"

#include <math.h>
#include <string.h>

#define SFX_MAX_VOICES 16
#define SFX_QUEUE_CAP  64
#define PI2_F 6.2831853f

typedef struct {
    int   active;
    int   id;
    int   pos;
    int   len;
    float phase;
    float phase2;
    unsigned int rng;
} Voice;

static Voice        g_voices[SFX_MAX_VOICES];
static unsigned int g_noise_seed = 0x13579BDFu;
static unsigned int g_mix_clock  = 0u;
static unsigned int g_last_play[SFX_COUNT];
static volatile int g_queue[SFX_QUEUE_CAP];
static volatile unsigned int g_q_write = 0u;
static volatile unsigned int g_q_read  = 0u;
static volatile int g_muted            = 0;

/* ---------------- FBA1 4-bit IMA ADPCM 双轨 BGM 流式解码 + 平滑淡入淡出 ---------------- */

typedef struct {
    const unsigned char *adpcm;
    uint32_t             num_samples;
    uint32_t             pos;
    int                  pred;
    int                  step_idx;
    float                gain;
} BgmTrack;

static BgmTrack       g_bgm[BGM_COUNT];
static volatile int   g_bgm_want      = BGM_NORMAL;
static volatile float g_bgm_want_vol  = 0.36f;

static const int k_ima_index[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int k_ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
    2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
    18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static float bgm_next_sample(BgmTrack *tr)
{
    unsigned int byte_idx;
    int nib, step, diff;
    if (tr->adpcm == NULL || tr->num_samples == 0u)
        return 0.0f;

    byte_idx = tr->pos >> 1;
    nib = (tr->pos & 1u) ? ((tr->adpcm[byte_idx] >> 4) & 0x0F) : (tr->adpcm[byte_idx] & 0x0F);

    step = k_ima_step[tr->step_idx];
    diff = step >> 3;
    if (nib & 4) diff += step;
    if (nib & 2) diff += (step >> 1);
    if (nib & 1) diff += (step >> 2);
    if (nib & 8) tr->pred -= diff;
    else         tr->pred += diff;
    if (tr->pred >  32767) tr->pred =  32767;
    if (tr->pred < -32768) tr->pred = -32768;

    tr->step_idx += k_ima_index[nib];
    if (tr->step_idx < 0)  tr->step_idx = 0;
    if (tr->step_idx > 88) tr->step_idx = 88;

    tr->pos++;
    if (tr->pos >= tr->num_samples) {
        tr->pos      = 0u;
        tr->pred     = 0;
        tr->step_idx = 0;
    }
    return (float)tr->pred / 32768.0f;
}

void sfx_load_bgm(int track_id, const unsigned char *data, int size)
{
    uint32_t num;
    unsigned long need;
    if (track_id < 0 || track_id >= BGM_COUNT || data == NULL || size < 12)
        return;
    if (data[0] != 'F' || data[1] != 'B' || data[2] != 'A' || data[3] != '1')
        return;
    num = (uint32_t)data[8] | ((uint32_t)data[9] << 8) |
          ((uint32_t)data[10] << 16) | ((uint32_t)data[11] << 24);
    need = 12UL + (unsigned long)((num + 1u) >> 1);
    if (num == 0u || need > (unsigned long)size)
        return;

    g_bgm[track_id].adpcm       = data + 12;
    g_bgm[track_id].num_samples = num;
    g_bgm[track_id].pos         = 0u;
    g_bgm[track_id].pred        = 0;
    g_bgm[track_id].step_idx    = 0;
    g_bgm[track_id].gain        = 0.0f;
}

void sfx_set_bgm(int track_id, float target_vol)
{
    if (target_vol < 0.0f) target_vol = 0.0f;
    if (target_vol > 1.0f) target_vol = 1.0f;
    g_bgm_want     = track_id;
    g_bgm_want_vol = target_vol;
}

void sfx_toggle_mute(void)
{
    g_muted = !g_muted;
}

/* 不同音效的最小触发间隔（采样数），防止高射速/满屏弹幕时叠爆 */
static int min_gap_samples(int id)
{
    switch (id) {
    case SFX_SHOOT:    return SFX_SAMPLE_RATE / 11; /* ~90ms */
    case SFX_HIT:      return SFX_SAMPLE_RATE / 18; /* ~55ms */
    case SFX_GRAZE:    return SFX_SAMPLE_RATE / 20; /* ~50ms */
    case SFX_RICOCHET: return SFX_SAMPLE_RATE / 14; /* ~70ms */
    case SFX_ORB:      return SFX_SAMPLE_RATE / 16; /* ~62ms */
    case SFX_CRIT:     return SFX_SAMPLE_RATE / 12;
    default:           return SFX_SAMPLE_RATE / 30;
    }
}

static int sound_length(int id)
{
    switch (id) {
    case SFX_FLAP:         return (int)(SFX_SAMPLE_RATE * 0.11f);
    case SFX_SHOOT:        return (int)(SFX_SAMPLE_RATE * 0.055f);
    case SFX_HIT:          return (int)(SFX_SAMPLE_RATE * 0.070f);
    case SFX_CRIT:         return (int)(SFX_SAMPLE_RATE * 0.15f);
    case SFX_KILL:         return (int)(SFX_SAMPLE_RATE * 0.24f);
    case SFX_BOSS_KILL:    return (int)(SFX_SAMPLE_RATE * 0.72f);
    case SFX_GRAZE:        return (int)(SFX_SAMPLE_RATE * 0.065f);
    case SFX_PIPE_PASS:    return (int)(SFX_SAMPLE_RATE * 0.16f);
    case SFX_CLOSE_PIPE:   return (int)(SFX_SAMPLE_RATE * 0.24f);
    case SFX_RICOCHET:     return (int)(SFX_SAMPLE_RATE * 0.10f);
    case SFX_ORB:          return (int)(SFX_SAMPLE_RATE * 0.12f);
    case SFX_LEVELUP:      return (int)(SFX_SAMPLE_RATE * 0.44f);
    case SFX_CARD_PICK:    return (int)(SFX_SAMPLE_RATE * 0.18f);
    case SFX_BOMB:         return (int)(SFX_SAMPLE_RATE * 0.62f);
    case SFX_DAMAGE:       return (int)(SFX_SAMPLE_RATE * 0.42f);
    case SFX_SHIELD_BREAK: return (int)(SFX_SAMPLE_RATE * 0.30f);
    case SFX_LIGHTNING:    return (int)(SFX_SAMPLE_RATE * 0.24f);
    case SFX_BOSS_WARN:    return (int)(SFX_SAMPLE_RATE * 0.46f);
    default:               return (int)(SFX_SAMPLE_RATE * 0.10f);
    }
}

void sfx_init(void)
{
    memset(g_voices, 0, sizeof(g_voices));
    memset(g_last_play, 0, sizeof(g_last_play));
    g_mix_clock = (unsigned int)SFX_SAMPLE_RATE;
    g_q_write   = 0u;
    g_q_read    = 0u;
}

void sfx_play(int id)
{
    unsigned int w, next_w;
    if (id < 0 || id >= SFX_COUNT) return;
    w      = g_q_write;
    next_w = (w + 1u) % (unsigned int)SFX_QUEUE_CAP;
    if (next_w == g_q_read) return; /* 队列满则丢弃极旧突发事件 */
    g_queue[w] = id;
    g_q_write  = next_w;
}

static void trigger_voice_now(int id)
{
    int i, slot = -1;
    int max_pos = -1;
    unsigned int gap;

    if (id < 0 || id >= SFX_COUNT) return;
    gap = (unsigned int)min_gap_samples(id);
    if (g_mix_clock - g_last_play[id] < gap)
        return;
    g_last_play[id] = g_mix_clock;

    for (i = 0; i < SFX_MAX_VOICES; i++) {
        if (!g_voices[i].active) { slot = i; break; }
        if (g_voices[i].pos > max_pos) { max_pos = g_voices[i].pos; slot = i; }
    }
    if (slot < 0) slot = 0;

    g_noise_seed = g_noise_seed * 1664525u + 1013904223u;
    g_voices[slot].id     = id;
    g_voices[slot].pos    = 0;
    g_voices[slot].len    = sound_length(id);
    g_voices[slot].phase  = 0.0f;
    g_voices[slot].phase2 = 0.0f;
    g_voices[slot].rng    = g_noise_seed ^ ((unsigned int)id * 2654435761u);
    g_voices[slot].active = 1;
}

static float wave_square(float ph, float duty)
{
    return (ph - (float)(int)ph) < duty ? 1.0f : -1.0f;
}

static float wave_tri(float ph)
{
    float f = ph - (float)(int)ph;
    return (f < 0.5f) ? (4.0f * f - 1.0f) : (3.0f - 4.0f * f);
}

static float next_noise(Voice *v)
{
    v->rng = v->rng * 1664525u + 1013904223u;
    return ((float)((v->rng >> 16) & 0x7FFFu) / 16383.5f) - 1.0f;
}

static float synth_voice(Voice *v)
{
    float t   = (float)v->pos / (float)v->len;
    float env = 1.0f - t;
    float dt  = 1.0f / (float)SFX_SAMPLE_RATE;
    float s   = 0.0f;

    switch (v->id) {
    case SFX_FLAP: {
        /* 轻快上升滑音 + 一点气浪沙沙声 */
        float f = 260.0f + 420.0f * t * t;
        v->phase += f * dt;
        s = (wave_tri(v->phase) * 0.75f + wave_square(v->phase, 0.25f) * 0.20f +
             next_noise(v) * 0.18f * (1.0f - t)) * env * 0.34f;
        break;
    }
    case SFX_SHOOT: {
        /* 很克制不吵耳的短促星芒激光滴答 */
        float f = 920.0f - 520.0f * t;
        v->phase += f * dt;
        s = wave_square(v->phase, 0.22f) * (env * env) * 0.13f;
        break;
    }
    case SFX_HIT: {
        /* 扎实的像素命中顿音 */
        float f = 240.0f - 130.0f * t;
        v->phase += f * dt;
        s = (wave_square(v->phase, 0.5f) * 0.55f + next_noise(v) * 0.45f) *
            (env * env) * 0.26f;
        break;
    }
    case SFX_CRIT: {
        /* 金属清脆双音 + 重击冲击 */
        float f1 = (t < 0.35f) ? 1046.5f : 1568.0f;
        float f2 = 220.0f - 110.0f * t;
        v->phase  += f1 * dt;
        v->phase2 += f2 * dt;
        s = (wave_square(v->phase, 0.25f) * 0.50f + wave_tri(v->phase2) * 0.65f +
             next_noise(v) * 0.25f * (1.0f - t)) * env * 0.36f;
        break;
    }
    case SFX_KILL: {
        /* 复古像素爆散 + 脆响收尾 */
        float f = 190.0f * (1.0f - t * 0.78f);
        v->phase += f * dt;
        s = (next_noise(v) * 0.62f + wave_square(v->phase, 0.5f) * 0.45f) *
            (env * (0.35f + 0.65f * env)) * 0.44f;
        break;
    }
    case SFX_BOSS_KILL: {
        /* 连环大爆炸 + 胜利四音上升和弦 */
        static const float notes[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
        int ni = (int)(t * 4.0f);
        float pulse = 0.6f + 0.4f * (float)sin((double)(t * 36.0f));
        if (ni > 3) ni = 3;
        v->phase  += (120.0f - 70.0f * t) * dt;
        v->phase2 += notes[ni] * dt;
        s = ((next_noise(v) * 0.55f + wave_square(v->phase, 0.5f) * 0.35f) * pulse * (1.0f - t) +
             wave_square(v->phase2, 0.25f) * 0.40f * env) * 0.55f;
        break;
    }
    case SFX_GRAZE: {
        /* 东方风极清脆擦弹电音 */
        float f = 1850.0f + 650.0f * t;
        v->phase += f * dt;
        s = (wave_square(v->phase, 0.18f) * 0.65f + next_noise(v) * 0.35f) *
            (env * env) * 0.24f;
        break;
    }
    case SFX_PIPE_PASS: {
        /* 清脆过柱两连音 */
        float f = (t < 0.42f) ? 659.25f : 987.77f;
        v->phase += f * dt;
        s = (wave_tri(v->phase) * 0.7f + wave_square(v->phase, 0.25f) * 0.3f) * env * 0.30f;
        break;
    }
    case SFX_CLOSE_PIPE: {
        /* 惊险擦柱高亮三连音 */
        static const float n3[3] = { 783.99f, 1046.5f, 1567.98f };
        int ni = (int)(t * 3.0f);
        if (ni > 2) ni = 2;
        v->phase += n3[ni] * dt;
        s = wave_square(v->phase, 0.25f) * env * 0.36f;
        break;
    }
    case SFX_RICOCHET: {
        /* 撞柱弹射叮当金属声 */
        float f = 1280.0f + 420.0f * (float)sin((double)(t * 25.0f));
        v->phase += f * dt;
        s = wave_square(v->phase, 0.2f) * (env * env) * 0.22f;
        break;
    }
    case SFX_ORB: {
        /* 吸经验叮咚 */
        float f = 880.0f + 520.0f * t;
        v->phase += f * dt;
        s = wave_tri(v->phase) * env * 0.26f;
        break;
    }
    case SFX_LEVELUP: {
        /* 升级四音琶音 C5 -> E5 -> G5 -> C6 */
        static const float arp[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
        int ni = (int)(t * 4.0f);
        if (ni > 3) ni = 3;
        v->phase  += arp[ni] * dt;
        v->phase2 += (arp[ni] * 0.5f) * dt;
        s = (wave_square(v->phase, 0.25f) * 0.62f + wave_tri(v->phase2) * 0.45f) *
            (0.25f + 0.75f * env) * 0.42f;
        break;
    }
    case SFX_CARD_PICK: {
        /* P3R 选卡清脆双击 */
        float f = (t < 0.38f) ? 880.0f : 1318.5f;
        v->phase += f * dt;
        s = wave_square(v->phase, 0.25f) * env * 0.35f;
        break;
    }
    case SFX_BOMB: {
        /* 符卡超新星：深沉冲击波 + 高频星屑闪烁 */
        float f_low  = 180.0f * (1.0f - 0.72f * t);
        float f_high = 660.0f + 960.0f * (float)sin((double)(t * 18.0f)) * 0.5f + 480.0f * t;
        v->phase  += f_low * dt;
        v->phase2 += f_high * dt;
        s = (next_noise(v) * 0.52f + wave_square(v->phase, 0.5f) * 0.42f +
             wave_square(v->phase2, 0.2f) * 0.30f) * env * 0.58f;
        break;
    }
    case SFX_DAMAGE: {
        /* 夸张受击重创：低频爆裂 + 双频急促失真警报 + 撞击噪声 */
        float f_buzz = ((int)(t * 16.0f) % 2 == 0) ? 165.0f : 98.0f;
        float f_drop = 420.0f * (1.0f - 0.85f * t);
        v->phase  += f_buzz * dt;
        v->phase2 += f_drop * dt;
        s = (wave_square(v->phase, 0.5f) * 0.58f +
             wave_square(v->phase2, 0.35f) * 0.35f +
             next_noise(v) * 0.55f * (1.0f - t * 0.5f)) * env * 0.62f;
        break;
    }
    case SFX_SHIELD_BREAK: {
        /* 玻璃护盾崩碎高音扫频 */
        float f1 = 1600.0f - 1100.0f * t;
        float f2 = 2240.0f - 1300.0f * t;
        v->phase  += f1 * dt;
        v->phase2 += f2 * dt;
        s = (wave_square(v->phase, 0.25f) * 0.45f +
             wave_square(v->phase2, 0.15f) * 0.35f +
             next_noise(v) * 0.45f) * env * 0.46f;
        break;
    }
    case SFX_LIGHTNING: {
        /* 分叉雷链噼啪电击 */
        float f = 600.0f + 900.0f * (next_noise(v) * 0.5f + 0.5f);
        v->phase += f * dt;
        s = (next_noise(v) * 0.55f + wave_square(v->phase, 0.3f) * 0.45f) *
            (env * env) * 0.40f;
        break;
    }
    case SFX_BOSS_WARN: {
        /* Boss 登场/符卡宣言警示低沉蜂鸣 + 上扬剑鸣 */
        float f = (t < 0.5f) ? (220.0f + 160.0f * t * 2.0f) : (330.0f + 440.0f * (t - 0.5f) * 2.0f);
        v->phase += f * dt;
        s = (wave_square(v->phase, 0.4f) * 0.55f + wave_tri(v->phase * 0.5f) * 0.45f) *
            env * 0.44f;
        break;
    }
    default:
        break;
    }
    return s;
}

void sfx_mix(int16_t *out, int sample_count)
{
    int i, v, t;
    int want_track = g_bgm_want;
    float want_vol = g_bgm_want_vol;
    float fade_step = 1.0f / ((float)SFX_SAMPLE_RATE * 0.38f);

    while (g_q_read != g_q_write) {
        int id = g_queue[g_q_read];
        g_q_read = (g_q_read + 1u) % (unsigned int)SFX_QUEUE_CAP;
        trigger_voice_now(id);
    }

    if (g_muted) {
        memset(out, 0, (size_t)sample_count * sizeof(int16_t));
        return;
    }

    for (i = 0; i < sample_count; i++) {
        float acc = 0.0f;
        g_mix_clock++;

        /* 1. 混入双轨平滑交叉淡入淡出 BGM */
        for (t = 0; t < BGM_COUNT; t++) {
            float target = (t == want_track) ? want_vol : 0.0f;
            if (g_bgm[t].gain < target) {
                g_bgm[t].gain += fade_step;
                if (g_bgm[t].gain > target) g_bgm[t].gain = target;
            } else if (g_bgm[t].gain > target) {
                g_bgm[t].gain -= fade_step;
                if (g_bgm[t].gain < target) {
                    g_bgm[t].gain = target;
                    /* 彻底淡出后归零进度，下次 Boss 登场从高燃开头响起 */
                    if (target == 0.0f) {
                        g_bgm[t].pos      = 0u;
                        g_bgm[t].pred     = 0;
                        g_bgm[t].step_idx = 0;
                    }
                }
            }
            if (g_bgm[t].gain > 0.001f)
                acc += bgm_next_sample(&g_bgm[t]) * g_bgm[t].gain;
        }

        /* 2. 混入 16 复音街机音效 */
        for (v = 0; v < SFX_MAX_VOICES; v++) {
            if (!g_voices[v].active) continue;
            acc += synth_voice(&g_voices[v]);
            g_voices[v].pos++;
            if (g_voices[v].pos >= g_voices[v].len)
                g_voices[v].active = 0;
        }
        /* 平滑软限幅，BGM + 多音效同响绝不破音 */
        if (acc > 0.92f)       acc = 0.92f + (acc - 0.92f) * 0.15f;
        else if (acc < -0.92f) acc = -0.92f + (acc + 0.92f) * 0.15f;
        if (acc > 0.99f)  acc = 0.99f;
        if (acc < -0.99f) acc = -0.99f;
        out[i] = (int16_t)(acc * 30000.0f);
    }
}
