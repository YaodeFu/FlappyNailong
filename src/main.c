/* ======================================================================
   Windows 平台层（极简纯像素版）：
   - 全部画面与中文字体均在内存像素画布中完成，零平滑矢量字
   - StretchDIBits 使用 COLORONCOLOR 最近邻放大，任意窗口尺寸均保持锐利像素格
   ====================================================================== */

#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <wininet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fb.h"
#include "sfx.h"
#include "canvas.h"
#include "assets.h"

#define FRAME_SECONDS  (1.0 / 60.0)
#define AUDIO_BUFS     4
#define AUDIO_SAMPLES  512

static HWAVEOUT  g_wave_out = NULL;
static WAVEHDR   g_wave_hdr[AUDIO_BUFS];
static int16_t   g_wave_pcm[AUDIO_BUFS][AUDIO_SAMPLES];

static void load_win_bgm(int track_id, int res_id)
{
    HRSRC info = FindResourceA(NULL, MAKEINTRESOURCEA(res_id), RT_RCDATA);
    HGLOBAL h;
    void *data;
    if (info == NULL) return;
    h = LoadResource(NULL, info);
    if (h == NULL) return;
    data = LockResource(h);
    if (data == NULL) return;
    sfx_load_bgm(track_id, (const unsigned char *)data, (int)SizeofResource(NULL, info));
}

static void audio_open(void)
{
    WAVEFORMATEX wf;
    int i;
    sfx_init();
    load_win_bgm(BGM_NORMAL,  601);
    load_win_bgm(BGM_BOSS,    602);
    load_win_bgm(BGM_SHUFFLE, 603);
    ZeroMemory(&wf, sizeof(wf));
    wf.wFormatTag      = WAVE_FORMAT_PCM;
    wf.nChannels       = 1;
    wf.nSamplesPerSec  = SFX_SAMPLE_RATE;
    wf.wBitsPerSample  = 16;
    wf.nBlockAlign     = 2;
    wf.nAvgBytesPerSec = SFX_SAMPLE_RATE * 2;
    if (waveOutOpen(&g_wave_out, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        g_wave_out = NULL;
        return;
    }
    for (i = 0; i < AUDIO_BUFS; i++) {
        ZeroMemory(&g_wave_hdr[i], sizeof(WAVEHDR));
        ZeroMemory(g_wave_pcm[i], sizeof(g_wave_pcm[i]));
        g_wave_hdr[i].lpData         = (LPSTR)g_wave_pcm[i];
        g_wave_hdr[i].dwBufferLength = (DWORD)(AUDIO_SAMPLES * (int)sizeof(int16_t));
        waveOutPrepareHeader(g_wave_out, &g_wave_hdr[i], sizeof(WAVEHDR));
        waveOutWrite(g_wave_out, &g_wave_hdr[i], sizeof(WAVEHDR));
    }
}

static void audio_pump(void)
{
    int i;
    if (g_wave_out == NULL) return;
    for (i = 0; i < AUDIO_BUFS; i++) {
        if (g_wave_hdr[i].dwFlags & WHDR_DONE) {
            sfx_mix(g_wave_pcm[i], AUDIO_SAMPLES);
            waveOutWrite(g_wave_out, &g_wave_hdr[i], sizeof(WAVEHDR));
        }
    }
}

static void audio_close(void)
{
    int i;
    if (g_wave_out == NULL) return;
    waveOutReset(g_wave_out);
    for (i = 0; i < AUDIO_BUFS; i++)
        waveOutUnprepareHeader(g_wave_out, &g_wave_hdr[i], sizeof(WAVEHDR));
    waveOutClose(g_wave_out);
    g_wave_out = NULL;
}

static HBITMAP   g_dib       = NULL;
static HDC       g_mem_dc    = NULL;
static uint32_t *g_pixels    = NULL;
static Canvas    g_canvas;
static double    g_accum     = 0.0;
static ULONGLONG g_last_tick = 0;
static int       g_want_quit = 0;

/* 客户区后台缓冲：整帧先在离屏位图拼好再一次性 BitBlt 上屏，
   避免"先刷底色再贴画面"造成的逐帧闪烁。 */
static HBITMAP   g_bb        = NULL;
static HDC       g_bb_dc     = NULL;
static int       g_bb_w      = 0;
static int       g_bb_h      = 0;

static int g_view_x = 0, g_view_y = 0, g_view_w = WIN_W, g_view_h = WIN_H;

static const int g_res_ids[ASSET_COUNT] = {
    101, 102,
    201, 202, 203, 204, 205, 206,
    301,
    401, 402, 403, 404, 405, 406,
    501, 502, 503, 504, 505, 506, 507, 508, 509,
    510, 511, 512, 513, 514, 515, 516, 517, 518,
    519, 520
};

/* ---------------- Windows Gitee 自动检查与一键覆盖更新 ---------------- */

static char g_win_exe_url[256] = "";

/* Gitee 的 /raw/ 会 302 跳到 raw.giteeusercontent.com（该域下载常被重置），
   因此下载统一走 api/v5 contents 接口，流式解码其中的 base64 "content"。 */
#define UPD_API_CONTENTS "https://gitee.com/api/v5/repos/SaoZhengOvO/flappy-nailong/contents/"
#define UPD_EXE_PATH     "releases/flappy.exe"
/* raw 静态直链由 CDN 直接返回文件本体，不受 api/v5 的 60 次/小时配额限制，
   因此作为首选通道；api/v5 contents 仅在 raw 失败时兜底。 */
#define UPD_MANIFEST_RAW "https://gitee.com/SaoZhengOvO/flappy-nailong/raw/master/version.json"
#define UPD_EXE_RAW      "https://gitee.com/SaoZhengOvO/flappy-nailong/raw/master/releases/flappy.exe"
static volatile LONG g_upd_busy = 0;

static int json_extract_str(const char *json, const char *key, char *out, int cap)
{
    char pat[64];
    const char *p, *q;
    int i = 0;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(json, pat);
    if (p == NULL) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return 0;
    p++;
    q = p;
    while (*q && *q != '"' && i < cap - 1) {
        if (*q == '\\' && q[1]) q++;
        out[i++] = *q++;
    }
    out[i] = '\0';
    return 1;
}

static int json_extract_int(const char *json, const char *key, int *out)
{
    char pat[64];
    const char *p;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(json, pat);
    if (p == NULL) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p < '0' || *p > '9') return 0;
    *out = atoi(p);
    return 1;
}

static int b64_val(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static int b64_decode(const char *src, char *dst, int cap)
{
    int out = 0, val = 0, bits = -8;
    while (*src && out < cap - 1) {
        int d = b64_val((unsigned char)*src++);
        if (d < 0) continue;
        val = (val << 6) | d;
        bits += 6;
        if (bits >= 0) {
            dst[out++] = (char)((val >> bits) & 0xFF);
            bits -= 8;
        }
    }
    dst[out] = '\0';
    return out;
}

/* 打开 URL（自动跟随 302）并读取 HTTP 状态码 */
static HINTERNET win_open_url(HINTERNET hNet, const char *url, DWORD *status)
{
    HINTERNET hUrl;
    DWORD st = 0, sz = sizeof(st);
    if (status != NULL) *status = 0;
    hUrl = InternetOpenUrlA(hNet, url, NULL, 0,
                            INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (hUrl == NULL) return NULL;
    if (status != NULL) {
        if (HttpQueryInfoA(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &st, &sz, NULL))
            *status = st;
        else
            *status = 200;
    }
    return hUrl;
}

static int win_read_all(HINTERNET hUrl, char *buf, int cap)
{
    DWORD got = 0, total = 0;
    while (total < (DWORD)(cap - 1) &&
           InternetReadFile(hUrl, buf + total, (DWORD)((long)(cap - 1) - (long)total), &got) && got > 0) {
        total += got;
    }
    buf[total] = '\0';
    return (int)total;
}

static DWORD WINAPI win_check_update_thread(LPVOID arg)
{
    char buf[8192];
    char decoded[4096];
    char plain[4096];
    char reason[96];
    DWORD status = 0;
    int got = 0;
    (void)arg;

    plain[0] = '\0';
    snprintf(reason, sizeof(reason), "连接失败，请再试一次");
    game_set_update_state(UPD_CHECKING, 0, NULL, NULL);

    /* --- 通道 1：raw 静态清单（不走 API，无配额限制，明文 JSON） --- */
    {
        HINTERNET hNet = InternetOpenA("FlappyNailongUpdater/1.5", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
        if (hNet != NULL) {
            DWORD dec = 1;
            HINTERNET hUrl;
            /* 让 wininet 自动解 gzip/chunked，避免读到压缩字节导致 JSON 解析失败 */
            InternetSetOptionA(hNet, INTERNET_OPTION_HTTP_DECODING, &dec, sizeof(dec));
            hUrl = win_open_url(hNet, UPD_MANIFEST_RAW, &status);
            if (hUrl != NULL) {
                got = win_read_all(hUrl, buf, (int)sizeof(buf));
                InternetCloseHandle(hUrl);
                if (status == 200 && got > 16 && strstr(buf, "\"versionCode\"") != NULL) {
                    snprintf(plain, sizeof(plain), "%s", buf);
                }
            }
            InternetCloseHandle(hNet);
        }
    }

    /* --- 通道 2：api/v5 contents 兜底（base64 content 字段） --- */
    if (plain[0] == '\0') {
        HINTERNET hNet = InternetOpenA("FlappyNailongUpdater/1.5", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
        if (hNet != NULL) {
            DWORD dec = 1;
            HINTERNET hUrl;
            InternetSetOptionA(hNet, INTERNET_OPTION_HTTP_DECODING, &dec, sizeof(dec));
            hUrl = win_open_url(hNet, UPDATE_MANIFEST_URL, &status);
            if (hUrl != NULL) {
                got = win_read_all(hUrl, buf, (int)sizeof(buf));
                InternetCloseHandle(hUrl);
                if (status == 200 && got > 16) {
                    char b64[6144];
                    b64[0] = '\0';
                    if (json_extract_str(buf, "content", b64, (int)sizeof(b64)) && b64[0] != '\0' &&
                        b64_decode(b64, decoded, (int)sizeof(decoded)) > 16) {
                        snprintf(plain, sizeof(plain), "%s", decoded);
                    } else {
                        snprintf(reason, sizeof(reason), "清单超时");
                    }
                } else if (status == 403) {
                    snprintf(reason, sizeof(reason), "接入过多，请再试一次");
                } else if (status == 404) {
                    snprintf(reason, sizeof(reason), "版本不完整");
                } else if (status != 0 && status != 200) {
                    snprintf(reason, sizeof(reason), "清单超时");
                }
            } else {
                snprintf(reason, sizeof(reason), "连接失败，请再试一次");
            }
            InternetCloseHandle(hNet);
        }
    }

    {
        int code = 0;
        char ver[32] = "", log[128] = "";
        if (plain[0] != '\0' &&
            json_extract_int(plain, "versionCode", &code) && code > 0 &&
            json_extract_str(plain, "version", ver, (int)sizeof(ver))) {
            (void)json_extract_str(plain, "changelog", log, (int)sizeof(log));
            /* 下载统一走 raw 静态直链（见 UPD_EXE_RAW），远端 exe_url 不再使用 */
            snprintf(g_win_exe_url, sizeof(g_win_exe_url), "%s", UPD_EXE_PATH);
            if (code > APP_VERSION_CODE) {
                game_set_update_state(UPD_AVAILABLE, 0, ver, log);
            } else {
                game_set_update_state(UPD_UP_TO_DATE, 100, ver, log);
            }
        } else {
            game_set_update_state(UPD_ERROR, 0, NULL, reason);
        }
    }
    InterlockedExchange(&g_upd_busy, 0);
    return 0;
}

static int json_extract_int_ull(const char *json, const char *key, unsigned long long *out)
{
    char pat[64];
    const char *p;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    p = strstr(json, pat);
    if (p == NULL) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p < '0' || *p > '9') return 0;
    *out = 0;
    while (*p >= '0' && *p <= '9') { *out = *out * 10ULL + (unsigned long long)(*p - '0'); p++; }
    return 1;
}

/* 判断 buf 尾部是否等于 pat */
static int tail_is(const char *buf, int len, const char *pat)
{
    int pl = (int)strlen(pat);
    if (len < pl) return 0;
    return memcmp(buf + len - pl, pat, (size_t)pl) == 0;
}

/* 通过 api/v5 contents 流式下载仓库文件：边读边解码 base64，内存占用恒定 */
static int win_fetch_contents(const char *repo_path, const char *out_path)
{
    HINTERNET hNet = NULL, hUrl = NULL;
    FILE *fp = NULL;
    unsigned char chunk[8192];
    unsigned char obuf[4096];
    char head[512];
    char url[512];
    DWORD got = 0, i, clen = 0, clen_sz = sizeof(clen);
    int head_len = 0, in_content = 0, finished = 0;
    int val = 0, bits = -8, outn = 0, ok = 0;
    unsigned long long done = 0, expect = 0;
    DWORD status = 0;

    snprintf(url, sizeof(url), "%s%s", UPD_API_CONTENTS, repo_path);
    hNet = InternetOpenA("FlappyNailongUpdater/1.5", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (hNet == NULL) return 0;
    {
        DWORD dec = 1;
        InternetSetOptionA(hNet, INTERNET_OPTION_HTTP_DECODING, &dec, sizeof(dec));
    }
    hUrl = win_open_url(hNet, url, &status);
    if (hUrl == NULL) { InternetCloseHandle(hNet); return 0; }
    if (status != 200 && status != 0) {
        InternetCloseHandle(hUrl);
        InternetCloseHandle(hNet);
        return 0;
    }
    HttpQueryInfoA(hUrl, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &clen, &clen_sz, NULL);

    fp = fopen(out_path, "wb");
    if (fp == NULL) {
        InternetCloseHandle(hUrl);
        InternetCloseHandle(hNet);
        return 0;
    }

    while (!finished && InternetReadFile(hUrl, chunk, (DWORD)sizeof(chunk), &got) && got > 0) {
        for (i = 0; i < got && !finished; i++) {
            unsigned char ch = chunk[i];
            if (!in_content) {
                if (head_len < (int)sizeof(head) - 1) head[head_len++] = (char)ch;
                head[head_len] = '\0';
                if (tail_is(head, head_len, "\"content\":\"") ||
                    tail_is(head, head_len, "\"content\": \"") ||
                    tail_is(head, head_len, "\"content\":  \"")) {
                    in_content = 1;
                    outn = 0;
                    val = 0;
                    bits = -8;
                    (void)json_extract_int_ull(head, "size", &expect);
                }
            } else {
                int d;
                if (ch == '"') { finished = 1; break; }
                d = b64_val((int)ch);
                if (d < 0) continue;              /* 忽略换行与非法字符 */
                val = (val << 6) | d;
                bits += 6;
                if (bits >= 0) {
                    obuf[outn++] = (unsigned char)((val >> bits) & 0xFF);
                    bits -= 8;
                    done++;
                    if (outn == (int)sizeof(obuf)) {
                        if (fwrite(obuf, 1, (size_t)outn, fp) != (size_t)outn) goto fail;
                        outn = 0;
                    }
                }
            }
        }
        if (clen > 4096) {
            unsigned long long approx = done * 4ULL / 3ULL;
            int pct = (int)(approx * 100ULL / (unsigned long long)clen);
            if (pct > 99) pct = 99;
            game_set_update_state(UPD_DOWNLOADING, pct, NULL, NULL);
        }
    }
    if (outn > 0 && fwrite(obuf, 1, (size_t)outn, fp) != (size_t)outn) goto fail;
    fclose(fp);
    fp = NULL;
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);

    if (!finished || done < 65536) {
        remove(out_path);
        return 0;
    }
    if (expect > 0 && done != expect) {
        remove(out_path);
        return 0;
    }
    ok = 1;
    return ok;

fail:
    if (fp != NULL) fclose(fp);
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    remove(out_path);
    return 0;
}

/* raw 静态直链通道：CDN 直接返回文件本体，不消耗 api/v5 配额 */
static int win_fetch_raw(const char *url, const char *out_path)
{
    HINTERNET hNet, hUrl;
    FILE *fp;
    unsigned char chunk[8192];
    DWORD got = 0, clen = 0, clen_sz = sizeof(clen);
    unsigned long long total = 0;
    DWORD status = 0;
    DWORD dec = 1;

    hNet = InternetOpenA("FlappyNailongUpdater/1.5", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (hNet == NULL) return 0;
    InternetSetOptionA(hNet, INTERNET_OPTION_HTTP_DECODING, &dec, sizeof(dec));
    hUrl = win_open_url(hNet, url, &status);
    if (hUrl == NULL) { InternetCloseHandle(hNet); return 0; }
    if (status != 200 && status != 0) {
        InternetCloseHandle(hUrl);
        InternetCloseHandle(hNet);
        return 0;
    }
    HttpQueryInfoA(hUrl, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &clen, &clen_sz, NULL);
    fp = fopen(out_path, "wb");
    if (fp == NULL) { InternetCloseHandle(hUrl); InternetCloseHandle(hNet); return 0; }

    while (InternetReadFile(hUrl, chunk, (DWORD)sizeof(chunk), &got) && got > 0) {
        if (fwrite(chunk, 1, (size_t)got, fp) != (size_t)got) {
            fclose(fp); InternetCloseHandle(hUrl); InternetCloseHandle(hNet);
            remove(out_path);
            return 0;
        }
        total += got;
        if (clen > 4096) {
            int pct = (int)(total * 100ULL / (unsigned long long)clen);
            if (pct > 99) pct = 99;
            game_set_update_state(UPD_DOWNLOADING, pct, NULL, NULL);
        }
    }
    fclose(fp);
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    if (total < 65536) { remove(out_path); return 0; }
    return 1;
}

static DWORD WINAPI win_download_update_thread(LPVOID arg)
{
    int ok;
    char self_path[MAX_PATH] = "";
    char dir[MAX_PATH] = "";
    char tmp_path[MAX_PATH + 32] = "";
    char bat_path[MAX_PATH + 32] = "";
    char *slash;
    (void)arg;

    if (g_win_exe_url[0] == '\0')
        snprintf(g_win_exe_url, sizeof(g_win_exe_url), "%s", UPD_EXE_PATH);

    /* 更新包与批处理都放在 exe 同目录，避免工作目录不同导致覆盖失败 */
    GetModuleFileNameA(NULL, self_path, MAX_PATH);
    snprintf(dir, sizeof(dir), "%s", self_path);
    slash = strrchr(dir, '\\');
    if (slash != NULL) *(slash + 1) = '\0'; else dir[0] = '\0';
    snprintf(tmp_path, sizeof(tmp_path), "%sflappy_update.exe", dir);
    snprintf(bat_path, sizeof(bat_path), "%s_apply_update.bat", dir);

    game_set_update_state(UPD_DOWNLOADING, 0, NULL, NULL);
    /* 首选 raw 静态直链（CDN 直出二进制，不占 API 配额） */
    ok = win_fetch_raw(UPD_EXE_RAW, tmp_path);
    if (!ok) {
        game_set_update_state(UPD_DOWNLOADING, 0, NULL, NULL);
        ok = win_fetch_contents(g_win_exe_url, tmp_path);
    }
    if (!ok) {
        game_set_update_state(UPD_ERROR, 0, NULL, NULL);
        InterlockedExchange(&g_upd_busy, 0);
        return 0;
    }

    game_set_update_state(UPD_READY, 100, NULL, NULL);
    {
        FILE *bat = fopen(bat_path, "w");
        if (bat != NULL) {
            fprintf(bat,
                    "@echo off\r\n"
                    "ping 127.0.0.1 -n 4 >nul\r\n"
                    "move /Y \"%s\" \"%s\" >nul\r\n"
                    "start \"\" \"%s\"\r\n"
                    "del \"%%~f0\"\r\n",
                    tmp_path, self_path, self_path);
            fclose(bat);
            {
                char cmd[MAX_PATH + 64];
                snprintf(cmd, sizeof(cmd), "cmd.exe /c \"%s\"", bat_path);
                WinExec(cmd, SW_HIDE);
            }
            g_want_quit = 1;
            PostQuitMessage(0);
        }
    }
    InterlockedExchange(&g_upd_busy, 0);
    return 0;
}

void platform_check_update(void)
{
    if (InterlockedCompareExchange(&g_upd_busy, 1, 0) != 0)
        return;
    CreateThread(NULL, 0, win_check_update_thread, NULL, 0, NULL);
}

void platform_start_update(void)
{
    if (InterlockedCompareExchange(&g_upd_busy, 1, 0) != 0)
        return;
    CreateThread(NULL, 0, win_download_update_thread, NULL, 0, NULL);
}

const unsigned char *platform_asset(int id, int *size)
{
    HRSRC   info;
    HGLOBAL handle;
    void   *data;

    if (size != NULL) *size = 0;
    if (id < 0 || id >= ASSET_COUNT) return NULL;
    info = FindResourceA(NULL, MAKEINTRESOURCEA(g_res_ids[id]), RT_RCDATA);
    if (info == NULL) return NULL;
    handle = LoadResource(NULL, info);
    if (handle == NULL) return NULL;
    data = LockResource(handle);
    if (data == NULL) return NULL;
    if (size != NULL) *size = (int)SizeofResource(NULL, info);
    return (const unsigned char *)data;
}

static void canvas_create(HDC ref)
{
    BITMAPINFO bi;
    void      *bits = NULL;

    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = WIN_W;
    bi.bmiHeader.biHeight      = -WIN_H;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    g_dib = CreateDIBSection(ref, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (g_dib == NULL || bits == NULL) return;

    g_pixels = (uint32_t *)bits;
    g_mem_dc = CreateCompatibleDC(ref);
    SelectObject(g_mem_dc, g_dib);
    canvas_init(&g_canvas, WIN_W, WIN_H, g_pixels);
}

static void canvas_destroy(void)
{
    if (g_mem_dc != NULL) { DeleteDC(g_mem_dc); g_mem_dc = NULL; }
    if (g_dib != NULL)    { DeleteObject(g_dib); g_dib = NULL; }
    g_pixels = NULL;
}

static void bb_release(void)
{
    if (g_bb_dc != NULL) { DeleteDC(g_bb_dc); g_bb_dc = NULL; }
    if (g_bb != NULL)    { DeleteObject(g_bb); g_bb = NULL; }
    g_bb_w = 0;
    g_bb_h = 0;
}

static void present(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC         dc;
    HDC         target;
    RECT        rc;
    BITMAPINFO  bi;
    int         cw, ch, scale_w, scale_h, dw, dh, dx, dy;
    HBRUSH      back;

    dc = BeginPaint(hwnd, &ps);
    GetClientRect(hwnd, &rc);
    cw = rc.right - rc.left;
    ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0 || g_pixels == NULL) {
        EndPaint(hwnd, &ps);
        return;
    }

    scale_w = cw * 100 / WIN_W;
    scale_h = ch * 100 / WIN_H;
    if (scale_h < scale_w) scale_w = scale_h;
    if (scale_w <= 0) scale_w = 1;

    dw = WIN_W * scale_w / 100;
    dh = WIN_H * scale_w / 100;
    dx = (cw - dw) / 2;
    dy = (ch - dh) / 2;

    g_view_x = dx; g_view_y = dy;
    g_view_w = dw; g_view_h = dh;

    /* 客户区尺寸变化时重建后台缓冲 */
    if (g_bb_dc == NULL || g_bb_w != cw || g_bb_h != ch) {
        bb_release();
        g_bb = CreateCompatibleBitmap(dc, cw, ch);
        if (g_bb != NULL) {
            g_bb_dc = CreateCompatibleDC(dc);
            if (g_bb_dc != NULL) {
                SelectObject(g_bb_dc, g_bb);
                g_bb_w = cw;
                g_bb_h = ch;
            } else {
                DeleteObject(g_bb);
                g_bb = NULL;
            }
        }
    }

    target = (g_bb_dc != NULL) ? g_bb_dc : dc;

    /* 只铺留边（黑边）区域，画面区域由贴图整体覆盖，不再整窗刷底色 */
    if (dx > 0 || dy > 0) {
        back = CreateSolidBrush(RGB(6, 19, 53));
        FillRect(target, &rc, back);
        DeleteObject(back);
    }

    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = WIN_W;
    bi.bmiHeader.biHeight      = -WIN_H;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    /* 最近邻放大，保持 100% 锐利像素方块不糊边 */
    SetStretchBltMode(target, COLORONCOLOR);
    StretchDIBits(target, dx, dy, dw, dh,
                  0, 0, WIN_W, WIN_H,
                  g_pixels, &bi, DIB_RGB_COLORS, SRCCOPY);

    if (target != dc)
        BitBlt(dc, 0, 0, cw, ch, target, 0, 0, SRCCOPY);

    EndPaint(hwnd, &ps);
}

static void tick(HWND hwnd)
{
    ULONGLONG now = GetTickCount64();
    double    dt;

    if (g_last_tick == 0) {
        g_last_tick = now;
        return;
    }

    dt = (double)(now - g_last_tick) / 1000.0;
    g_last_tick = now;
    if (dt > 0.25) dt = 0.25;

    game_set_focus((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);

    g_accum += dt;
    /* 逻辑帧固定 60Hz，最多追 3 帧；没有推进逻辑帧就不重绘，
       避免同一画面被重复刷上百次（这是原来最主要的闪烁来源）。 */
    {
        int steps = 0;
        while (g_accum >= FRAME_SECONDS && steps < 3) {
            game_update((float)FRAME_SECONDS);
            g_accum -= FRAME_SECONDS;
            steps++;
        }
        if (g_accum > FRAME_SECONDS * 4) g_accum = 0.0;
        if (steps == 0) {
            audio_pump();
            return;
        }
    }

    render_frame(&g_canvas);
    audio_pump();

    /* WM_PAINT 与 WM_TIMER 都会被系统合并，这里直接请求重绘即可 */
    InvalidateRect(hwnd, NULL, FALSE);
}

static void client_to_canvas(LPARAM lp, int *cx, int *cy)
{
    int mx = (int)(short)(lp & 0xFFFF);
    int my = (int)(short)((lp >> 16) & 0xFFFF);
    *cx = (g_view_w > 0) ? ((mx - g_view_x) * WIN_W / g_view_w) : -1;
    *cy = (g_view_h > 0) ? ((my - g_view_y) * WIN_H / g_view_h) : -1;
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_last_tick = GetTickCount64();
        /* 把系统定时器精度提到 1ms，60Hz 节拍才不会因为默认 15.6ms 粒度一抖一抖 */
        timeBeginPeriod(1);
        SetTimer(hwnd, 1, 1, NULL);
        return 0;

    case WM_TIMER:
        if (wp == 1) tick(hwnd);
        return 0;

    case WM_PAINT:
        present(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_SIZE:
    case WM_SHOWWINDOW:
    case WM_ACTIVATE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_KEYDOWN:
        if (lp & (1L << 30)) return 0;

        if (game.state == STATE_REWARD_INTRO) {
            if (wp == VK_ESCAPE) {
                g_want_quit = 1;
                DestroyWindow(hwnd);
            }
            return 0;
        }

        if (game.state == STATE_ROSTER) {
            if (wp == VK_ESCAPE || wp == VK_BACK) {
                game_return_to_menu();
            } else if (wp >= '1' && wp <= '4') {
                game.roster_tab = (int)(wp - '1');
                game.roster_page = 0;
                game.roster_tab_anim = 0.0f;
            }
            return 0;
        }

        /* 开局询问框键盘操作：1 花草莓选天赋（开商店），2 / Esc 直接开始。 */
        if (game.state == STATE_READY && game.show_start_ask) {
            if (wp == '1' || wp == VK_NUMPAD1) {
                game.show_start_ask = 0;
                game_shop_toggle();
                sfx_play(SFX_CARD_PICK);
            } else if (wp == '2' || wp == VK_NUMPAD2 || wp == VK_ESCAPE ||
                       wp == '0' || wp == VK_NUMPAD0) {
                game.show_start_ask = 0;
                sfx_play(SFX_CARD_PICK);
                game_start();
            }
            return 0;
        }

        /* v1.3.6 草莓商店键盘操作（仅主菜单商店打开时）：1-4 选档位，
           R 刷新三选一，0 / Esc 关闭商店（不退出游戏）。 */
        if (game.state == STATE_READY && game.show_shop) {
            if (wp >= '1' && wp <= '4') {
                game_shop_pick_tier((int)(wp - '1'));
            } else if (wp == 'R') {
                game_shop_reroll();
            } else if (wp == '0' || wp == VK_NUMPAD0 || wp == VK_ESCAPE) {
                game_shop_close();
                sfx_play(SFX_CARD_PICK);
            }
            return 0;
        }

        if (game.state == STATE_LEVELUP || game.state == STATE_RELIC) {
            switch (wp) {
            case '1': case VK_NUMPAD1: game_pick_choice(0); return 0;
            case '2': case VK_NUMPAD2: game_pick_choice(1); return 0;
            case '3': case VK_NUMPAD3: game_pick_choice(2); return 0;
            case '4': case VK_NUMPAD4: game_pick_choice(3); return 0;
            case 'R': game_reroll_choices(); return 0;
            case '0': case VK_NUMPAD0: game_skip_choice(); return 0;
            case VK_ESCAPE:
                g_want_quit = 1;
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        }

        switch (wp) {
        case VK_SPACE:
        case VK_UP:
        case 'W':
            if (game.state == STATE_PLAY) {
                game_hold_input(1);
            } else if (game.state == STATE_READY && game.ui_input_lock <= 0.0f) {
                game_try_start();
            } else if (game.state == STATE_OVER && game.ui_input_lock <= 0.0f) {
                game_start();
            }
            return 0;
        case 'X':
        case 'K':
        case 'B':
            game_use_bomb();
            return 0;
        case 'S':
            if (game.state == STATE_READY)
                game_open_roster(0);
            return 0;
        case 'C':
            if (game.state == STATE_READY) {
                game_shop_toggle();
                sfx_play(SFX_CARD_PICK);
            }
            return 0;
        case 'R':
            if (game.state == STATE_OVER && game.ui_input_lock <= 0.0f) game_start();
            return 0;
        case 'M':
            sfx_toggle_mute();
            return 0;
        case VK_ESCAPE:
            g_want_quit = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_KEYUP:
        if (wp == VK_SPACE || wp == VK_UP || wp == 'W')
            game_hold_input(0);
        return 0;

    case WM_KILLFOCUS:
        game_hold_input(0);
        return 0;

    case WM_MOUSEMOVE:
        {
            int cx, cy;
            client_to_canvas(lp, &cx, &cy);
            game_handle_ui_hover(cx, cy);
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (game.state == STATE_PLAY) {
            game_hold_input(1);
        } else {
            int cx, cy;
            client_to_canvas(lp, &cx, &cy);
            game_handle_ui_click(cx, cy);
        }
        return 0;

    case WM_LBUTTONUP:
        game_hold_input(0);
        return 0;

    case WM_RBUTTONDOWN:
        if (game.state == STATE_PLAY)
            game_use_bomb();
        return 0;

    case WM_GETMINMAXINFO:
        {
            MINMAXINFO *mm = (MINMAXINFO *)lp;
            mm->ptMinTrackSize.x = 380;
            mm->ptMinTrackSize.y = 570;
        }
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        timeEndPeriod(1);
        bb_release();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSW wc;
    HWND      hwnd;
    MSG       msg;
    SaveData  sd;

    (void)prev; (void)cmd;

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

    if (assets_load_all() != ASSET_COUNT) {
        MessageBoxW(NULL, L"Missing textures.", L"Flappy Reload", MB_ICONERROR);
        return 1;
    }

    game_seed_from((unsigned long)GetTickCount());
    audio_open();
    game_init();
    platform_check_update();

    ZeroMemory(&wc, sizeof(wc));
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = inst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"FlappyReloadPixelWindow";
    if (!RegisterClassW(&wc)) return 1;

    {
        RECT r = { 0, 0, WIN_W, WIN_H };
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        hwnd = CreateWindowW(L"FlappyReloadPixelWindow",
                             L"FLAPPY RELOAD",
                             WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top,
                             NULL, NULL, inst, NULL);
    }
    if (hwnd == NULL) return 1;

    {
        HDC dc = GetDC(hwnd);
        canvas_create(dc);
        ReleaseDC(hwnd, dc);
    }
    if (g_pixels == NULL) return 1;

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    render_frame(&g_canvas);

    while (!g_want_quit && GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    audio_close();
    canvas_destroy();
    return 0;
}
