/* ======================================================================
   Android NDK JNI 桥接层：
   - 100% 复用纯 C99 奶龙弹幕肉鸽核心与 P3R 渲染引擎
   - 支持 24 项像素资源（含 62 枚技能/遗物图标图集 icons.bin）与三轨 BGM
   - 支持高屏底部独立装备栏画布（480x120）与 Gitee 在线更新通信
   ====================================================================== */

#include <jni.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/bitmap.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "fb.h"
#include "sfx.h"
#include "canvas.h"
#include "assets.h"

#define TRAY_W 480
#define TRAY_H 120

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_audio_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned char  *g_asset_bufs[ASSET_COUNT];
static int             g_asset_sizes[ASSET_COUNT];
static unsigned char  *g_bgm_bufs[BGM_COUNT];
static int             g_bgm_sizes[BGM_COUNT];
static uint32_t        g_fb[WIN_W * WIN_H];
static uint32_t        g_tray_fb[TRAY_W * TRAY_H];
static Canvas          g_canvas;
static Canvas          g_tray_canvas;
static int             g_inited = 0;
static volatile int    g_upd_req = 0; /* 0=无 1=检查更新 2=下载更新 */

static const char *g_asset_names[ASSET_COUNT] = {
    "bg.bin", "ground.bin",
    "bird0.bin", "bird1.bin", "bird2.bin",
    "bird3.bin", "bird4.bin", "bird5.bin",
    "bullet.bin",
    "pipe0_body.bin", "pipe0_cap.bin",
    "pipe1_body.bin", "pipe1_cap.bin",
    "pipe2_body.bin", "pipe2_cap.bin",
    "mob_mouse.bin", "mob_dog.bin", "mob_snake.bin",
    "mob_pig.bin", "mob_chicken.bin", "mob_cow.bin",
    "boss_egg.bin", "boss_poop.bin", "icons.bin",
    "mob_seal.bin", "mob_thief.bin", "mob_balloon.bin",
    "mob_goose.bin", "mob_zebra.bin", "mob_mosquito.bin",
    "boss_plane.bin", "boss_octo.bin", "boss_sun.bin",
    "strawberry.bin", "strawberry_gold.bin"
};

const unsigned char *platform_asset(int id, int *size)
{
    if (size != NULL) *size = 0;
    if (id < 0 || id >= ASSET_COUNT) return NULL;
    if (size != NULL) *size = g_asset_sizes[id];
    return g_asset_bufs[id];
}

void platform_check_update(void)
{
    g_upd_req = 1;
}

void platform_start_update(void)
{
    g_upd_req = 2;
}

static void load_all_from_apk(AAssetManager *mgr)
{
    int i;
    for (i = 0; i < ASSET_COUNT; i++) {
        AAsset *a;
        off_t len;
        if (g_asset_bufs[i] != NULL) {
            free(g_asset_bufs[i]);
            g_asset_bufs[i] = NULL;
            g_asset_sizes[i] = 0;
        }
        a = AAssetManager_open(mgr, g_asset_names[i], AASSET_MODE_BUFFER);
        if (a == NULL) continue;
        len = AAsset_getLength(a);
        if (len > 0) {
            unsigned char *buf = (unsigned char *)malloc((size_t)len);
            if (buf != NULL) {
                int got = AAsset_read(a, buf, (size_t)len);
                if (got == (int)len) {
                    g_asset_bufs[i]  = buf;
                    g_asset_sizes[i] = got;
                } else {
                    free(buf);
                }
            }
        }
        AAsset_close(a);
    }
    {
        static const char *bgm_names[BGM_COUNT] = {
            "bgm_normal.bin", "bgm_boss.bin", "bgm_shuffle.bin"
        };
        for (i = 0; i < BGM_COUNT; i++) {
            AAsset *a;
            off_t len;
            if (g_bgm_bufs[i] != NULL) {
                free(g_bgm_bufs[i]);
                g_bgm_bufs[i] = NULL;
                g_bgm_sizes[i] = 0;
            }
            a = AAssetManager_open(mgr, bgm_names[i], AASSET_MODE_BUFFER);
            if (a == NULL) continue;
            len = AAsset_getLength(a);
            if (len > 0) {
                unsigned char *buf = (unsigned char *)malloc((size_t)len);
                if (buf != NULL) {
                    int got = AAsset_read(a, buf, (size_t)len);
                    if (got == (int)len) {
                        g_bgm_bufs[i]  = buf;
                        g_bgm_sizes[i] = got;
                    } else {
                        free(buf);
                    }
                }
            }
            AAsset_close(a);
        }
    }
}

static void copy_fb_to_bitmap(JNIEnv *env, jobject bitmap, const uint32_t *src, int w, int h)
{
    AndroidBitmapInfo info;
    void *pixels = NULL;
    if (bitmap == NULL) return;
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS) return;
    if (info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
        info.width != (uint32_t)w || info.height != (uint32_t)h) return;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixels) == ANDROID_BITMAP_RESULT_SUCCESS) {
        uint32_t *dst = (uint32_t *)pixels;
        int n = w * h;
        int i;
        for (i = 0; i < n; i++) {
            uint32_t p = src[i];
            dst[i] = 0xFF000000u |
                     ((p & 0x00FF0000u) >> 16) |
                     ( p & 0x0000FF00u)        |
                     ((p & 0x000000FFu) << 16);
        }
        AndroidBitmap_unlockPixels(env, bitmap);
    }
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeInit(
    JNIEnv *env, jclass cls, jobject assetMgr, jstring filesDir)
{
    AAssetManager *mgr;
    const char *dir;
    struct timespec ts;
    (void)cls;

    pthread_mutex_lock(&g_lock);

    if (filesDir != NULL) {
        dir = (*env)->GetStringUTFChars(env, filesDir, NULL);
        if (dir != NULL) {
            (void)chdir(dir);
            (*env)->ReleaseStringUTFChars(env, filesDir, dir);
        }
    }

    if (!g_inited) {
        SaveData sd;
        mgr = AAssetManager_fromJava(env, assetMgr);
        if (mgr != NULL)
            load_all_from_apk(mgr);
        assets_load_all();
        sfx_init();
        sfx_load_bgm(BGM_NORMAL,  g_bgm_bufs[BGM_NORMAL],  g_bgm_sizes[BGM_NORMAL]);
        sfx_load_bgm(BGM_BOSS,    g_bgm_bufs[BGM_BOSS],    g_bgm_sizes[BGM_BOSS]);
        sfx_load_bgm(BGM_SHUFFLE, g_bgm_bufs[BGM_SHUFFLE], g_bgm_sizes[BGM_SHUFFLE]);
        canvas_init(&g_canvas, WIN_W, WIN_H, g_fb);
        canvas_init(&g_tray_canvas, TRAY_W, TRAY_H, g_tray_fb);

        clock_gettime(CLOCK_MONOTONIC, &ts);
        game_seed_from((unsigned long)ts.tv_nsec ^ ((unsigned long)ts.tv_sec << 12));

        record_load_all(RECORD_FILE, &sd);
        game.best             = sd.best;
        game.best_stage       = sd.best_stage;
        game.skin             = sd.skin;
        game.ach_mask         = sd.ach_mask;
        game.skin_mask        = sd.skin_mask | 1u;
        game.best_level       = sd.best_level;
        game.best_graze       = sd.best_graze;
        game.total_kills      = sd.total_kills;
        game.total_boss_kills = sd.total_boss_kills;
        game.total_pipes      = sd.total_pipes;
        game.tutorial_seen    = sd.tutorial_seen;
        game.seen_enemies     = sd.seen_enemies;
        game.strawberries     = sd.strawberries;
        game.strawberries_earned = sd.strawberries_earned;
        game_init();
        g_inited = 1;
    }

    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT jint JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeTickAndRender(
    JNIEnv *env, jclass cls, jfloat dt, jobject bitmap, jobject trayBitmap)
{
    int state_ret = 0;
    (void)cls;

    pthread_mutex_lock(&g_lock);
    if (!g_inited) {
        pthread_mutex_unlock(&g_lock);
        return 0;
    }

    if (dt > 0.05f) dt = 0.05f;
    if (dt < 0.001f) dt = 1.0f / 60.0f;

    game_update(dt);
    render_frame(&g_canvas);
    state_ret = game.state;

    copy_fb_to_bitmap(env, bitmap, g_fb, WIN_W, WIN_H);
    if (trayBitmap != NULL && game.external_tray) {
        render_bottom_tray(&g_tray_canvas);
        copy_fb_to_bitmap(env, trayBitmap, g_tray_fb, TRAY_W, TRAY_H);
    }

    pthread_mutex_unlock(&g_lock);
    return (jint)state_ret;
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeSetExternalTray(
    JNIEnv *env, jclass cls, jboolean enabled)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited) game_set_external_tray(enabled ? 1 : 0);
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeSetUpdateState(
    JNIEnv *env, jclass cls, jint status, jint progress, jstring ver, jstring log)
{
    const char *v = NULL, *l = NULL;
    (void)cls;
    if (ver != NULL) v = (*env)->GetStringUTFChars(env, ver, NULL);
    if (log != NULL) l = (*env)->GetStringUTFChars(env, log, NULL);
    pthread_mutex_lock(&g_lock);
    if (g_inited) game_set_update_state((int)status, (int)progress, v, l);
    pthread_mutex_unlock(&g_lock);
    if (ver != NULL && v != NULL) (*env)->ReleaseStringUTFChars(env, ver, v);
    if (log != NULL && l != NULL) (*env)->ReleaseStringUTFChars(env, log, l);
}

JNIEXPORT jint JNICALL
Java_com_nailong_flappyreload_MainActivity_nativePollUpdateRequest(
    JNIEnv *env, jclass cls)
{
    int req;
    (void)env; (void)cls;
    req = g_upd_req;
    if (req != 0) g_upd_req = 0;
    return (jint)req;
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeSetHold(
    JNIEnv *env, jclass cls, jboolean down)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited) game_hold_input(down ? 1 : 0);
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeSetFocus(
    JNIEnv *env, jclass cls, jboolean down)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited) game_set_focus(down ? 1 : 0);
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeBomb(JNIEnv *env, jclass cls)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited) game_use_bomb();
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeSwitchSkin(JNIEnv *env, jclass cls)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited && (game.state == STATE_READY || game.state == STATE_OVER))
        game_set_skin((game.skin + 1) % SKIN_COUNT);
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeTapCanvas(
    JNIEnv *env, jclass cls, jint cx, jint cy)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited) {
        game_handle_ui_click((int)cx, (int)cy);
    }
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeHoverCanvas(
    JNIEnv *env, jclass cls, jint cx, jint cy)
{
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    if (g_inited) {
        game_handle_ui_hover((int)cx, (int)cy);
    }
    pthread_mutex_unlock(&g_lock);
}

JNIEXPORT jint JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeGetState(JNIEnv *env, jclass cls)
{
    int s;
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    s = g_inited ? game.state : 0;
    pthread_mutex_unlock(&g_lock);
    return (jint)s;
}

JNIEXPORT jint JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeGetBombs(JNIEnv *env, jclass cls)
{
    int b;
    (void)env; (void)cls;
    pthread_mutex_lock(&g_lock);
    b = g_inited ? game.bombs : 0;
    pthread_mutex_unlock(&g_lock);
    return (jint)b;
}

JNIEXPORT void JNICALL
Java_com_nailong_flappyreload_MainActivity_nativeMixAudio(
    JNIEnv *env, jclass cls, jshortArray outArr, jint count)
{
    jshort *buf;
    (void)cls;
    if (outArr == NULL || count <= 0) return;
    buf = (*env)->GetShortArrayElements(env, outArr, NULL);
    if (buf == NULL) return;
    pthread_mutex_lock(&g_audio_lock);
    sfx_mix((int16_t *)buf, (int)count);
    pthread_mutex_unlock(&g_audio_lock);
    (*env)->ReleaseShortArrayElements(env, outArr, buf, 0);
}
