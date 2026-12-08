#include "record.h"
#include "fb.h"

#include <stdio.h>
#include <string.h>

int record_load_all(const char *filename, SaveData *out)
{
    FILE *fp;
    int b = 0, st = 1, sk = 0;
    unsigned int ach = 0u, smask = 1u, seen = 0u;
    int blv = 1, bgr = 0, tk = 0, tbk = 0, tp = 0, tut = 0, sb = 0, se = 0;
    int n;

    if (out == NULL) return 0;
    memset(out, 0, sizeof(*out));
    out->best_stage = 1;
    out->best_level = 1;
    out->skin_mask  = 1u; /* bit 0: 经典黄奶龙默认解锁 */

    fp = fopen(filename, "r");
    if (fp == NULL)
        return 0;

    n = fscanf(fp, "%d %d %d %u %u %d %d %d %d %d %d %u %d %d",
               &b, &st, &sk, &ach, &smask, &blv, &bgr, &tk, &tbk, &tp, &tut, &seen, &sb, &se);
    if (n < 3) {
        if (fseek(fp, 0, SEEK_SET) == 0 && fscanf(fp, "%d %d", &b, &sk) == 2) {
            st = 1;
        } else {
            b = 0; st = 1; sk = 0;
        }
        ach = 0u; smask = 1u; seen = 0u;
        blv = 1; bgr = 0; tk = 0; tbk = 0; tp = 0; tut = 0; sb = 0;
    } else if (n < 5) {
        ach = 0u; smask = 1u; seen = 0u;
        blv = 1; bgr = 0; tk = 0; tbk = 0; tp = 0; tut = 0; sb = 0;
    } else if (n < 11) {
        tut = 0; seen = 0u; sb = 0;
    } else if (n < 12) {
        seen = 0u; sb = 0;
    } else if (n < 13) {
        sb = 0; /* v1.3.6 之前的存档没有草莓字段 */
    } else if (n < 14) {
        se = sb; /* v1.3.6 存档没有累计字段，用当时余额近似累计数 */
    }
    fclose(fp);

    if (b < 0) b = 0;
    if (st < 1) st = 1;
    if (blv < 1) blv = 1;
    if (bgr < 0) bgr = 0;
    if (tk < 0) tk = 0;
    if (tbk < 0) tbk = 0;
    if (tp < 0) tp = 0;
    if (sb < 0) sb = 0;
    if (se < 0) se = 0;
    tut = tut ? 1 : 0;

    smask |= 1u; /* 黄色奶龙始终解锁 */
    if (sk < 0 || sk >= SKIN_COUNT || !(smask & (1u << (unsigned)sk)))
        sk = 0;

    out->best             = b;
    out->best_stage       = st;
    out->skin             = sk;
    out->ach_mask         = (uint32_t)ach;
    out->skin_mask        = (uint32_t)smask;
    out->best_level       = blv;
    out->best_graze       = bgr;
    out->total_kills      = tk;
    out->total_boss_kills = tbk;
    out->total_pipes      = tp;
    out->tutorial_seen    = tut;
    out->seen_enemies     = (uint32_t)seen;
    out->strawberries     = sb;
    out->strawberries_earned = se;
    return 1;
}

void record_save_all(const char *filename, const SaveData *in)
{
    FILE *fp;
    if (in == NULL) return;
    fp = fopen(filename, "w");
    if (fp == NULL) return;
    fprintf(fp, "%d %d %d %u %u %d %d %d %d %d %d %u %d %d\n",
            in->best, in->best_stage, in->skin,
            (unsigned int)in->ach_mask,
            (unsigned int)(in->skin_mask | 1u),
            in->best_level, in->best_graze,
            in->total_kills, in->total_boss_kills, in->total_pipes,
            in->tutorial_seen ? 1 : 0,
            (unsigned int)in->seen_enemies,
            in->strawberries < 0 ? 0 : in->strawberries,
            in->strawberries_earned < 0 ? 0 : in->strawberries_earned);
    fclose(fp);
}

int record_load(const char *filename, int *best, int *best_stage, int *skin)
{
    SaveData sd;
    int ok = record_load_all(filename, &sd);
    if (best != NULL) *best = sd.best;
    if (best_stage != NULL) *best_stage = sd.best_stage;
    if (skin != NULL) *skin = sd.skin;
    return ok;
}

void record_save(const char *filename, int best, int best_stage, int skin)
{
    SaveData sd;
    memset(&sd, 0, sizeof(sd));
    sd.best             = best;
    sd.best_stage       = best_stage;
    sd.skin             = skin;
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
    record_save_all(filename, &sd);
}
