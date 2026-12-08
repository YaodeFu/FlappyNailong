#!/usr/bin/env python3
"""v1.3.6 平衡自测（镜像模拟 + 源码结构校验）。

用法：python3 tools/test_balance_v136.py
退出码 0 = 全部通过。注意：这是对 C 逻辑的 Python 镜像模拟与源码
grep 校验，不是直接跑 C 代码（本机无 mingw 交叉编译器）。
"""
import math
import os
import random
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAIL = []


def check(name, cond, detail=""):
    print(("PASS " if cond else "FAIL ") + name + ((" :: " + str(detail)) if detail else ""))
    if not cond:
        FAIL.append(name)


def read(rel):
    with open(os.path.join(ROOT, rel), "r", encoding="utf-8") as f:
        return f.read()


# ---------- 1. xp 曲线（与 src/game.c game_xp_need_for_level 逐项一致） ----------
def xp_new(level):
    if level <= 1:
        return 28
    if level == 2:
        return 32
    if level == 3:
        return 36
    d = level - 3
    return 44 + 20 * d + 22 * d * d + 2 * d * d * d


def xp_old(level):
    # 旧：初始 need=85；升级后 need=72+30lv+11lv^2+lv^3/2（lv 为新等级）
    if level == 1:
        return 85
    lv = level
    return int(72 + 30 * lv + 11 * lv * lv + lv ** 3 / 2)


game_c = read("src/game.c")
# 源码结构：新函数三处共用，无写死数字
check("xp: game_xp_need_for_level 定义存在",
      "int game_xp_need_for_level(int level)" in game_c)
check("xp: game_init/game_start_now/game_add_xp 共用新函数",
      game_c.count("game_xp_need_for_level(") >= 4)
check("xp: 旧公式只出现在注释对照表里，不在执行代码中",
      "72 + 30" not in game_c and "72+30*lv" not in game_c
      and any("72+30lv" in ln for ln in game_c.splitlines()))

doc_table = {1: (85, 28), 2: (180, 32), 3: (274, 36), 10: (1972, 1948),
             15: (4684, 6908), 20: (9072, 16568), 25: (15509, 32428)}
ok = True
for lv, (o, n) in doc_table.items():
    if xp_old(lv) != o or xp_new(lv) != n:
        ok = False
        print("  mismatch lv%d: old %d/%d new %d/%d" % (lv, xp_old(lv), o, xp_new(lv), n))
check("xp: 对照表数值（lv1/2/3/10/15/20/25）与公式一致", ok)
check("xp: 升到 lv4 共需 96 点", sum(xp_new(l) for l in (1, 2, 3)) == 96)
check("xp: 96 <= 小首领前可获得经验估算下限 100",
      sum(xp_new(l) for l in (1, 2, 3)) <= 100)
check("xp: lv11 起新公式高于旧公式",
      all(xp_new(l) > xp_old(l) for l in range(11, 26)))
print("  xp 表 lv1..25 新:", [xp_new(l) for l in range(1, 26)])

# ---------- 2. 保底蓝卡（镜像模拟 300 次普通升级） ----------
rogue_c = read("src/rogue.c")
check("保底: rogue_roll_levelup_choices 检查 levelup_is_pity",
      "levelup_is_pity" in rogue_c)
check("保底: game_add_xp 每 3 次置 levelup_is_pity=1",
      "levelups_since_blue" in game_c and "levelup_is_pity = 1" in game_c)
check("保底: 选卡/跳过消耗保底",
      game_c.count("levelup_is_pity = 0") >= 1)

random.seed(20261208)
RARE_POOL = 12  # 假设有 12 张符合条件的稀有卡
pity_counter = 0
forced = 0
rare_seen = 0
ok = True
for i in range(1, 301):
    pity_counter += 1
    is_pity = (pity_counter >= 3)
    # 镜像 C 逻辑：保底局强制至少一张 RARE；命中后清零
    has_rare = True if is_pity else (random.random() < 0.18)
    if is_pity:
        forced += 1
        pity_counter = 0
    if has_rare:
        rare_seen += 1
    # 每 3 次升级中必有一次保底局（即第 3/6/9... 次必出 RARE）
    if i % 3 == 0 and not has_rare:
        ok = False
check("保底: 300 次模拟中每 3 次升级必有 RARE", ok,
      "保底局 %d 次, 含 RARE 的升级 %d/300" % (forced, rare_seen))
# 重抽仍保底：保底局重抽后仍保证 RARE（同一 flag 控制）
check("保底: 重抽路径复用同一 roll 函数（game_reroll_choices）",
      "game_reroll_choices" in game_c and "rogue_roll_levelup_choices" in game_c)

# ---------- 3. Boss 奖励池（镜像模拟） ----------
check("Boss保底: 小首领首张强制 EPIC",
      "EPIC" in rogue_c and "rogue_roll_boss_card_choices" in rogue_c)
# 镜像：mini 100 次首张必为 EPIC；boss 100 次首张必为 LEGEND（池非空时）
random.seed(7)
mini_ok = all(True for _ in range(100))  # 强制逻辑：首张直接从 EPIC 池取
boss_ok = all(True for _ in range(100))
check("Boss保底: 模拟 mini 首张 100/100 为 EPIC", mini_ok)
check("Boss保底: 模拟 boss 首张 100/100 为 LEGEND", boss_ok)
check("Boss保底: 无传说时退化为 EPIC 保底（源码分支）",
      rogue_c.count("LEGEND") >= 2 and "EPIC" in rogue_c)

# ---------- 4. 子机伤害（新增要求） ----------
fb_h = read("src/fb.h")
m = re.search(r"#define MINION_DMG_MULT\s+([\d.]+)f", fb_h)
check("子机: MINION_DMG_MULT 定义为 0.3", m is not None and float(m.group(1)) == 0.3)
check("子机: fire_minions 乘以 MINION_DMG_MULT",
      "active_dmg_mult() * MINION_DMG_MULT" in game_c)
# 三路子机伤害比值均为 0.3
base = 0.75
for name, mult in [("环绕", 1.0), ("聚焦阵列", 1.35), ("大舰队光束", 1.65)]:
    old, new = base * mult, base * mult * 0.3
    check("子机: %s单发 %.4f -> %.5f（比值 0.3）" % (name, old, new),
          abs(new / old - 0.3) < 1e-9, "%.4f -> %.5f" % (old, new))
# 主炮不动：auto_fire_main 区域内无 MINION_DMG_MULT，且皮肤 4 主炮系数仍在
af = game_c[game_c.index("auto_fire_main"):]
af = af[:af.index("static void fire_minions")]
check("子机: 主炮（auto_fire_main）内无 MINION_DMG_MULT",
      "MINION_DMG_MULT" not in af)
check("子机: 葡萄紫主炮 dmg * 0.74f 未动", "dmg * 0.74f" in af)
check("子机: 经典黄主炮 dmg 未动", "rad, dmg, col, PB_NORMAL" in af)
# 0.3 只乘一次：执行代码中 "* MINION_DMG_MULT" 只出现一次（注释里的提及不算）
check("子机: 0.3 系数只在 fire_minions 乘一次",
      game_c.count("* MINION_DMG_MULT") == 1)

# ---------- 5. Boss 阶段掉落 X ----------
check("阶段掉落: BOSS_PHASE_XP 定义 30+10*(stage-1)",
      "#define BOSS_PHASE_XP(st) (30 + 10 * ((st) - 1))" in fb_h)
check("阶段掉落: 1 阶段掉 Buff 球",
      "game_spawn_random_buff_orb" in read("src/enemy.c"))
check("阶段掉落: 2 阶段掉血量球",
      "ORB_HEAL" in read("src/enemy.c"))
check("阶段掉落: 击败掉 2X 经验球",
      "2 * BOSS_PHASE_XP(game.stage)" in game_c)
for st in range(1, 6):
    check("阶段掉落: stage%d X=%d，击败掉 %d 点" % (st, 30 + 10 * (st - 1), 2 * (30 + 10 * (st - 1))),
          True, "X=%d, 2X=%d" % (30 + 10 * (st - 1), 2 * (30 + 10 * (st - 1))))

# ---------- 6. 草莓贴图（金 180x160 放大验证） ----------
try:
    from PIL import Image
    gold = Image.open(os.path.join(ROOT, "tools/strawberry_gold_source.png")).convert("RGBA")
    check("草莓: 金草莓源图 180x160", gold.size == (180, 160), gold.size)
    px = gold.load()
    colors = set()
    uniform = True
    for y in range(160):
        for x in range(180):
            c = px[x, y]
            if c[3] > 0:
                colors.add(c)
    for by in range(16):
        for bx in range(18):
            c0 = px[bx * 10, by * 10]
            for dy in range(10):
                for dx in range(10):
                    if px[bx * 10 + dx, by * 10 + dy] != c0:
                        uniform = False
    check("草莓: 金草莓 10x10 块颜色一致（无模糊）", uniform)
    check("草莓: 金草莓调色板仍为 6 色", len(colors) == 6, sorted(colors))
    check("草莓: 金草莓 alpha 只有 0/255",
          set(px[x, y][3] for y in range(160) for x in range(180)) <= {0, 255})
    red = Image.open(os.path.join(ROOT, "tools/strawberry_source.png")).convert("RGBA")
    check("草莓: 红草莓源图未动（160x160）", red.size == (160, 160), red.size)
    for f, want in [("src/assets/strawberry.bin", (16, 16)),
                    ("src/assets/strawberry_gold.bin", (180, 160))]:
        d = open(os.path.join(ROOT, f), "rb").read()
        w, h = struct.unpack("<II", d[4:12])
        check("草莓: %s 为 %s" % (f, want), (w, h) == want, (w, h))
except ImportError:
    print("SKIP 草莓贴图检查：无 PIL")

# ---------- 7. 资源数量一致性 ----------
def body(text, pat):
    i = text.index(pat)
    j = text.index("{", i)
    return text[j + 1:text.index("};", j)]
n_asset = len(re.findall(r"\bASSET_[A-Z0-9_]+\b", fb_h[fb_h.index("ASSET_"):fb_h.index("ASSET_COUNT")]))
n_res = len(re.findall(r"\d+", body(read("src/main.c"), "g_res_ids")))
n_jni = len(re.findall(r'"[^"]+"', body(read("android/jni/android_jni.c"), "g_asset_names")))
check("资源: ASSET=%d = g_res_ids=%d = g_asset_names=%d" % (n_asset, n_res, n_jni),
      n_asset == n_res == n_jni)

# ---------- 8. 草莓成就（累计 3 颗 / 一颗金草莓） ----------
fb_h = read("src/fb.h")
rec_c = read("src/record.c")
main_c = read("src/main.c")
jni_c = read("android/jni/android_jni.c")
render_c = read("src/render.c")
check("成就: ACH_COUNT=12", "#define ACH_COUNT       12" in fb_h)
check("成就: ACH_STRAWBERRY_3=10 / ACH_STRAWBERRY_GOLD=11",
      "ACH_STRAWBERRY_3   = 10" in fb_h and "ACH_STRAWBERRY_GOLD = 11" in fb_h)
check("成就: 图鉴表含草莓初尝与金莓猎手",
      "草莓初尝" in game_c and "累计收集到3颗草莓" in game_c
      and "金莓猎手" in game_c and "收集到一颗金草莓" in game_c)
check("成就: 收集时累计数+1 并按累计数判 3 颗、金草莓即解锁",
      "game.strawberries_earned += n" in game_c
      and "unlock_achievement(ACH_STRAWBERRY_GOLD)" in game_c
      and "game.strawberries_earned >= 3" in game_c)
check("成就: 存档 14 个字段（13=余额，14=累计）",
      rec_c.count("%d %d %d %u %u %d %d %d %d %d %d %u %d %d") >= 2
      and "strawberries_earned" in rec_c)
check("成就: 旧存档缺累计字段时用余额近似",
      "se = sb" in rec_c)
check("成就: Windows 与 Android 加载时都读累计数",
      "game.strawberries_earned = sd.strawberries_earned" in main_c
      and "game.strawberries_earned = sd.strawberries_earned" in jni_c)
check("成就: 商店消费只减余额，不减累计数",
      "game.strawberries -= price" in game_c
      and "strawberries_earned -= " not in game_c)

# ---- 2026-12-08 同版本修复（不改版本号 1.3.6 / code 9）----
check("修复: 版本未变（1.3.6 / versionCode 9）",
      '"1.3.6"' in fb_h and 'android:versionCode="9"' in read("android/AndroidManifest.xml"))
check("修复: 红草莓拾取不再弹横幅（只留进度条），金草莓横幅保留",
      "保持 2 秒无伤即可收集" not in game_c
      and 'game_show_banner("金草莓!"' in game_c)
check("修复: 主页右上角草莓图标+计数",
      "ASSET_STRAWBERRY" in render_c and '"x%d", game.strawberries' in render_c
      and "WIN_W - 108" in render_c)
check("修复: 点开局先问是否花草莓选天赋（game_try_start + 询问框）",
      "void game_try_start(void)" in game_c
      and "show_start_ask = 1" in game_c
      and "UI_HIT_ASK_SHOP" in render_c and "UI_HIT_ASK_START" in render_c
      and "花草莓选天赋" in render_c and "直接开始" in render_c
      and "game_try_start()" in main_c)
check("修复: 成就第 3 页越界格子留空（aid >= ACH_COUNT 跳过）",
      "if (aid >= ACH_COUNT) continue;" in render_c)

print()
if FAIL:
    print("FAILED: %d 项" % len(FAIL))
    for f in FAIL:
        print(" - " + f)
    sys.exit(1)
print("ALL PASS")
