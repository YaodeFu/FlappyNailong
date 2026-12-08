package com.nailong.flappyreload;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Base64;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;

public class MainActivity extends Activity {

    static {
        System.loadLibrary("flappy");
    }

    private static final int GAME_W = 480;
    private static final int GAME_H = 720;
    private static final int TRAY_W = 480;
    private static final int TRAY_H = 120;
    private static final int AUDIO_RATE = 22050;
    private static final int AUDIO_CHUNK = 512;

    private static final int APP_VERSION_CODE = 9;
    private static final String UPDATE_MANIFEST_URL =
            "https://gitee.com/api/v5/repos/SaoZhengOvO/flappy-nailong/contents/version.json";
    /* raw 静态直链由 CDN 直出明文，不占 api/v5 的 60 次/小时配额，作为首选清单通道 */
    private static final String UPDATE_MANIFEST_RAW =
            "https://gitee.com/SaoZhengOvO/flappy-nailong/raw/master/version.json";
    private static final String UPDATE_APK_RAW =
            "https://gitee.com/SaoZhengOvO/flappy-nailong/raw/master/releases/flappy-nailong-reload.apk";
    /* Gitee 的 /raw/ 会 302 到 raw.giteeusercontent.com，该域下载不稳定；
       APK 同样走 api/v5 contents，流式解码 base64 的 content 字段。 */
    private static final String UPDATE_APK_CONTENTS =
            "https://gitee.com/api/v5/repos/SaoZhengOvO/flappy-nailong/contents/releases/flappy-nailong-reload.apk";

    private static final int STATE_READY        = 0;
    private static final int STATE_PLAY         = 1;
    private static final int STATE_LEVELUP      = 2;
    private static final int STATE_RELIC        = 3;
    private static final int STATE_OVER         = 4;
    private static final int STATE_REWARD_INTRO = 5;
    private static final int STATE_ROSTER       = 6;

    private static final int UPD_CHECKING    = 1;
    private static final int UPD_UP_TO_DATE  = 2;
    private static final int UPD_AVAILABLE   = 3;
    private static final int UPD_DOWNLOADING = 4;
    private static final int UPD_READY       = 5;
    private static final int UPD_ERROR       = 6;

    public static native void nativeInit(AssetManager mgr, String filesDir);
    public static native int  nativeTickAndRender(float dt, Bitmap bmp, Bitmap trayBmp);
    public static native void nativeSetExternalTray(boolean enabled);
    public static native void nativeSetUpdateState(int status, int progress, String ver, String log);
    public static native int  nativePollUpdateRequest();
    public static native void nativeSetHold(boolean down);
    public static native void nativeSetFocus(boolean down);
    public static native void nativeBomb();
    public static native void nativeSwitchSkin();
    public static native void nativeTapCanvas(int cx, int cy);
    public static native void nativeHoverCanvas(int cx, int cy);
    public static native int  nativeGetState();
    public static native int  nativeGetBombs();
    public static native void nativeMixAudio(short[] buf, int count);

    private GameSurfaceView mGameView;
    private AudioPump       mAudioPump;
    private volatile boolean mUpdateBusy = false;
    private volatile String  mApkUrl = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        nativeInit(getAssets(), getFilesDir().getAbsolutePath());
        mAudioPump = new AudioPump();
        mGameView = new GameSurfaceView(this);
        setContentView(mGameView);
        applyImmersive();
        startCheckUpdate();
    }

    @Override
    protected void onResume() {
        super.onResume();
        applyImmersive();
        if (mAudioPump != null) mAudioPump.start();
        if (mGameView != null) mGameView.resumeLoop();
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (mGameView != null) mGameView.pauseLoop();
        if (mAudioPump != null) mAudioPump.stop();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) applyImmersive();
    }

    private void applyImmersive() {
        View decor = getWindow().getDecorView();
        int flags = View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY;
        decor.setSystemUiVisibility(flags);
    }

    /* ---------------- Gitee 在线检查更新与 APK 原生安装 ---------------- */

    /* 读取 URL 文本，HTTP 非 200 抛异常并带状态码信息 */
    private String fetchText(String urlStr) throws Exception {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(urlStr).openConnection();
            c.setConnectTimeout(8000);
            c.setReadTimeout(10000);
            c.setInstanceFollowRedirects(true);
            c.setRequestProperty("User-Agent", "FlappyNailongAndroid/1.5");
            int code = c.getResponseCode();
            if (code != 200) throw new java.io.IOException("HTTP " + code);
            BufferedReader br = new BufferedReader(
                    new InputStreamReader(c.getInputStream(), "UTF-8"));
            StringBuilder sb = new StringBuilder();
            String line;
            while ((line = br.readLine()) != null) sb.append(line).append('\n');
            br.close();
            return sb.toString();
        } finally {
            if (c != null) c.disconnect();
        }
    }

    void startCheckUpdate() {
        if (mUpdateBusy) return;
        mUpdateBusy = true;
        nativeSetUpdateState(UPD_CHECKING, 0, null, null);
        new Thread(() -> {
            String reason = "连接失败，请再试一次";
            try {
                String body = null;
                /* 通道 1：raw 静态清单（明文 JSON，无 API 配额） */
                try {
                    String raw = fetchText(UPDATE_MANIFEST_RAW);
                    if (raw != null && raw.contains("\"versionCode\"")) body = raw;
                } catch (Throwable ignored) { }
                /* 通道 2：api/v5 contents 兜底 */
                if (body == null) {
                    try {
                        String api = fetchText(UPDATE_MANIFEST_URL);
                        JSONObject rawObj = new JSONObject(api);
                        if (rawObj.has("content") && !rawObj.has("versionCode")) {
                            String b64 = rawObj.optString("content", "");
                            body = new String(Base64.decode(b64, Base64.DEFAULT), "UTF-8");
                        } else {
                            body = api;
                        }
                    } catch (java.io.IOException io) {
                        String m = io.getMessage() == null ? "" : io.getMessage();
                        if (m.contains("403")) reason = "接入过多，请再试一次";
                        else if (m.contains("404")) reason = "版本不完整";
                        else reason = "连接失败，请再试一次";
                    }
                }
                if (body == null) {
                    nativeSetUpdateState(UPD_ERROR, 0, null, reason);
                    return;
                }
                JSONObject obj = new JSONObject(body);
                int remoteCode = obj.optInt("versionCode", 0);
                String remoteVer = obj.optString("version", "");
                String changelog = obj.optString("changelog", "");
                mApkUrl = UPDATE_APK_RAW;
                if (remoteCode > APP_VERSION_CODE) {
                    nativeSetUpdateState(UPD_AVAILABLE, 0, remoteVer, changelog);
                } else {
                    nativeSetUpdateState(UPD_UP_TO_DATE, 100, remoteVer, changelog);
                }
            } catch (Throwable t) {
                nativeSetUpdateState(UPD_ERROR, 0, null, "清单超时");
            } finally {
                mUpdateBusy = false;
            }
        }, "GiteeUpdateCheck").start();
    }

    /* 下载 APK：raw 直链为二进制本体直接落盘；raw 失败再退回 api/v5 contents 的 base64 流式解码 */
    void startDownloadUpdate() {
        if (mUpdateBusy) return;
        mUpdateBusy = true;
        nativeSetUpdateState(UPD_DOWNLOADING, 0, null, null);
        new Thread(() -> {
            File outFile = new File(getFilesDir(), "update.apk");
            boolean ok = false;
            try {
                ok = downloadRaw(UPDATE_APK_RAW, outFile);
                if (!ok) {
                    outFile.delete();
                    nativeSetUpdateState(UPD_DOWNLOADING, 0, null, null);
                    ok = downloadContents(UPDATE_APK_CONTENTS, outFile);
                }
            } catch (Throwable ignored) {
                ok = false;
            }
            if (!ok) {
                outFile.delete();
                nativeSetUpdateState(UPD_ERROR, 0, null, "下载失败，请再试一次");
                mUpdateBusy = false;
                return;
            }
            nativeSetUpdateState(UPD_READY, 100, null, null);
            runOnUiThread(() -> launchApkInstaller(outFile));
            mUpdateBusy = false;
        }, "GiteeUpdateDownload").start();
    }

    /* 直接二进制下载（raw 静态直链，无 base64、无 API 配额） */
    private boolean downloadRaw(String urlStr, File outFile) {
        HttpURLConnection conn = null;
        InputStream in = null;
        FileOutputStream fos = null;
        try {
            conn = (HttpURLConnection) new URL(urlStr).openConnection();
            conn.setConnectTimeout(10000);
            conn.setReadTimeout(30000);
            conn.setInstanceFollowRedirects(true);
            conn.setRequestProperty("User-Agent", "FlappyNailongAndroid/1.5");
            if (conn.getResponseCode() != 200) return false;
            long total = conn.getContentLength();
            if (total > 0 && total < 65536) return false;   /* HTML 错误页/占位页 */
            in = new java.io.BufferedInputStream(conn.getInputStream(), 65536);
            fos = new FileOutputStream(outFile);
            byte[] buf = new byte[32768];
            int n;
            long done = 0;
            while ((n = in.read(buf)) > 0) {
                fos.write(buf, 0, n);
                done += n;
                if (total > 4096) {
                    int pct = (int) Math.min(99, done * 100L / total);
                    nativeSetUpdateState(UPD_DOWNLOADING, pct, null, null);
                }
            }
            fos.flush();
            fos.close();
            fos = null;
            in.close();
            in = null;
            if (done < 65536) return false;
            /* 校验 Android 安装包魔数 PK */
            byte[] head = new byte[2];
            java.io.FileInputStream fis = new java.io.FileInputStream(outFile);
            int hn = fis.read(head);
            fis.close();
            return hn == 2 && head[0] == 'P' && head[1] == 'K';
        } catch (Throwable ignored) {
            return false;
        } finally {
            try { if (fos != null) fos.close(); } catch (Throwable ignored) {}
            try { if (in != null) in.close(); } catch (Throwable ignored) {}
            if (conn != null) conn.disconnect();
        }
    }

    /* 兜底：api/v5 contents 返回 JSON，流式解 base64 的 content 字段 */
    private boolean downloadContents(String urlStr, File outFile) {
        HttpURLConnection conn = null;
        InputStream in = null;
        FileOutputStream fos = null;
        try {
            conn = (HttpURLConnection) new URL(urlStr).openConnection();
            conn.setConnectTimeout(10000);
            conn.setReadTimeout(30000);
            conn.setInstanceFollowRedirects(true);
            conn.setRequestProperty("User-Agent", "FlappyNailongAndroid/1.5");
            if (conn.getResponseCode() != 200) return false;
            long total = conn.getContentLength();
            in = new java.io.BufferedInputStream(conn.getInputStream(), 32768);
            fos = new FileOutputStream(outFile);
            byte[] buf = new byte[8192];
            byte[] obuf = new byte[6144];
            StringBuilder head = new StringBuilder();
            int n, outn = 0, val = 0, bits = -8, headLen = 0;
            boolean inContent = false, finished = false;
            long done = 0, read = 0;
            while (!finished && (n = in.read(buf)) > 0) {
                read += n;
                for (int i = 0; i < n && !finished; i++) {
                    int ch = buf[i] & 0xFF;
                    if (!inContent) {
                        if (headLen < 600) { head.append((char) ch); headLen++; }
                        if (headLen >= 12) {
                            StringBuilder tail = new StringBuilder();
                            tail.append(head, head.length() - 12, head.length());
                            if (tail.toString().endsWith("\"content\":\"")) {
                                inContent = true; outn = 0; val = 0; bits = -8;
                            }
                        }
                    } else {
                        if (ch == '"') { finished = true; break; }
                        int d = b64Val(ch);
                        if (d < 0) continue;
                        val = (val << 6) | d;
                        bits += 6;
                        if (bits >= 0) {
                            obuf[outn++] = (byte) ((val >> bits) & 0xFF);
                            bits -= 8;
                            done++;
                            if (outn == obuf.length) {
                                fos.write(obuf, 0, outn);
                                outn = 0;
                            }
                        }
                    }
                }
                if (total > 4096) {
                    int pct = (int) Math.min(99, read * 100L / total);
                    nativeSetUpdateState(UPD_DOWNLOADING, pct, null, null);
                }
            }
            if (outn > 0) fos.write(obuf, 0, outn);
            fos.flush();
            fos.close();
            fos = null;
            in.close();
            in = null;
            return finished && done >= 65536;
        } catch (Throwable ignored) {
            return false;
        } finally {
            try { if (fos != null) fos.close(); } catch (Throwable ignored) {}
            try { if (in != null) in.close(); } catch (Throwable ignored) {}
            if (conn != null) conn.disconnect();
        }
    }

    private static int b64Val(int c) {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    }

    private void launchApkInstaller(File apkFile) {
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW);
            Uri uri;
            if (Build.VERSION.SDK_INT >= 24) {
                uri = Uri.parse("content://" + ApkFileProvider.AUTHORITY + "/update.apk");
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            } else {
                uri = Uri.fromFile(apkFile);
            }
            intent.setDataAndType(uri, "application/vnd.android.package-archive");
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(intent);
        } catch (Throwable ignored) {
            nativeSetUpdateState(UPD_ERROR, 0, null, null);
        }
    }

    /* 实时低延迟 16-bit 街机音效播放线程 */
    private static class AudioPump implements Runnable {
        private volatile boolean mRunning = false;
        private Thread mThread;
        private AudioTrack mTrack;

        synchronized void start() {
            if (mRunning) return;
            int minBytes = AudioTrack.getMinBufferSize(
                    AUDIO_RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
            int bufBytes = Math.max(minBytes, AUDIO_CHUNK * 4);
            try {
                AudioAttributes attrs = new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                        .build();
                AudioFormat fmt = new AudioFormat.Builder()
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                        .setSampleRate(AUDIO_RATE)
                        .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                        .build();
                mTrack = new AudioTrack(attrs, fmt, bufBytes, AudioTrack.MODE_STREAM, 0);
                if (mTrack.getState() != AudioTrack.STATE_INITIALIZED) {
                    mTrack.release();
                    mTrack = null;
                    return;
                }
                mTrack.play();
                mRunning = true;
                mThread = new Thread(this, "FlappyAudioLoop");
                mThread.setPriority(Thread.MAX_PRIORITY);
                mThread.start();
            } catch (Throwable ignored) {
                if (mTrack != null) {
                    try { mTrack.release(); } catch (Throwable ignored2) {}
                    mTrack = null;
                }
            }
        }

        synchronized void stop() {
            mRunning = false;
            if (mTrack != null) {
                try { mTrack.pause(); } catch (Throwable ignored) {}
                try { mTrack.flush(); } catch (Throwable ignored) {}
                try { mTrack.stop();  } catch (Throwable ignored) {}
            }
            if (mThread != null) {
                try { mThread.join(300); } catch (InterruptedException ignored) {}
                mThread = null;
            }
            if (mTrack != null) {
                try { mTrack.release(); } catch (Throwable ignored) {}
                mTrack = null;
            }
        }

        @Override
        public void run() {
            short[] pcm = new short[AUDIO_CHUNK];
            while (mRunning) {
                AudioTrack tr = mTrack;
                if (tr == null) break;
                nativeMixAudio(pcm, AUDIO_CHUNK);
                try {
                    int wrote = tr.write(pcm, 0, AUDIO_CHUNK);
                    if (wrote < 0) break;
                } catch (Throwable ignored) {
                    break;
                }
            }
        }
    }

    private class GameSurfaceView extends SurfaceView
            implements SurfaceHolder.Callback, Runnable {

        private final Bitmap mFrameBmp;
        private final Bitmap mTrayBmp;
        private final Paint  mPixelPaint;
        private final Paint  mUiPaint;

        private final Rect   mSrcRect     = new Rect(0, 0, GAME_W, GAME_H);
        private final Rect   mDstRect     = new Rect();
        private final Rect   mTraySrcRect = new Rect(0, 0, TRAY_W, TRAY_H);
        private final Rect   mTrayDstRect = new Rect();

        private volatile boolean mRunning = false;
        private volatile boolean mSurfaceReady = false;
        private volatile boolean mHasTray = false;
        private Thread mThread;

        private volatile int mGameState = STATE_READY;
        private long mLastSkillMs = 0L;

        GameSurfaceView(Context ctx) {
            super(ctx);
            getHolder().addCallback(this);
            setFocusable(true);

            mFrameBmp = Bitmap.createBitmap(GAME_W, GAME_H, Bitmap.Config.ARGB_8888);
            mTrayBmp  = Bitmap.createBitmap(TRAY_W, TRAY_H, Bitmap.Config.ARGB_8888);

            mPixelPaint = new Paint();
            mPixelPaint.setFilterBitmap(false);
            mPixelPaint.setAntiAlias(false);
            mPixelPaint.setDither(false);

            mUiPaint = new Paint();
            mUiPaint.setStyle(Paint.Style.FILL);
            mUiPaint.setAntiAlias(false);
        }

        private void updateLayout(int w, int h) {
            if (w <= 0 || h <= 0) return;

            float scale = Math.min((float) w / (float) GAME_W, (float) h / (float) GAME_H);
            int dw = Math.round(GAME_W * scale);
            int dh = Math.round(GAME_H * scale);
            int dx = (w - dw) / 2;
            int extraH = h - dh;
            int trayNeedH = Math.round(TRAY_H * scale);
            int dy;

            if (extraH >= trayNeedH + 24) {
                /* 全面屏手机：游戏画面稍偏上，下方腾出完整构筑装备栏空间 */
                dy = Math.round((extraH - trayNeedH) * 0.45f);
                mDstRect.set(dx, dy, dx + dw, dy + dh);
                int trayTop = mDstRect.bottom + 6;
                mTrayDstRect.set(dx, trayTop, dx + dw, trayTop + trayNeedH);
                mHasTray = true;
            } else {
                dy = extraH / 2;
                mDstRect.set(dx, dy, dx + dw, dy + dh);
                mTrayDstRect.setEmpty();
                mHasTray = false;
            }
            nativeSetExternalTray(mHasTray);
        }

        @Override
        public void surfaceCreated(SurfaceHolder holder) {
            mSurfaceReady = true;
            updateLayout(getWidth(), getHeight());
            resumeLoop();
        }

        @Override
        public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            updateLayout(width, height);
        }

        @Override
        public void surfaceDestroyed(SurfaceHolder holder) {
            mSurfaceReady = false;
            pauseLoop();
        }

        void resumeLoop() {
            if (!mSurfaceReady || mRunning) return;
            mRunning = true;
            mThread = new Thread(this, "FlappyRenderLoop");
            mThread.start();
        }

        void pauseLoop() {
            mRunning = false;
            if (mThread != null) {
                try {
                    mThread.join(500);
                } catch (InterruptedException ignored) {
                }
                mThread = null;
            }
        }

        @Override
        public void run() {
            long lastNs = System.nanoTime();
            while (mRunning) {
                long nowNs = System.nanoTime();
                float dt = (float) ((nowNs - lastNs) / 1_000_000_000.0);
                lastNs = nowNs;
                if (dt > 0.05f) dt = 0.05f;
                if (dt < 0.001f) dt = 1.0f / 60.0f;

                int req = nativePollUpdateRequest();
                if (req == 1) startCheckUpdate();
                else if (req == 2) startDownloadUpdate();

                int st = nativeTickAndRender(dt, mFrameBmp, mHasTray ? mTrayBmp : null);
                mGameState = st;

                Canvas canvas = null;
                try {
                    canvas = getHolder().lockCanvas();
                    if (canvas != null) {
                        drawScreen(canvas);
                    }
                } finally {
                    if (canvas != null) {
                        getHolder().unlockCanvasAndPost(canvas);
                    }
                }

                long elapsedMs = (System.nanoTime() - nowNs) / 1_000_000L;
                long sleepMs = 16L - elapsedMs;
                if (sleepMs > 1L) {
                    try {
                        Thread.sleep(sleepMs);
                    } catch (InterruptedException ignored) {
                    }
                }
            }
        }

        private void drawScreen(Canvas c) {
            c.drawColor(Color.rgb(6, 19, 53));

            mUiPaint.setColor(Color.rgb(0, 229, 255));
            c.drawRect(mDstRect.left, mDstRect.top - 3, mDstRect.right, mDstRect.top, mUiPaint);
            c.drawRect(mDstRect.left, mDstRect.bottom, mDstRect.right, mDstRect.bottom + 3, mUiPaint);

            c.drawBitmap(mFrameBmp, mSrcRect, mDstRect, mPixelPaint);

            if (mHasTray && !mTrayDstRect.isEmpty()) {
                c.drawBitmap(mTrayBmp, mTraySrcRect, mTrayDstRect, mPixelPaint);
            }
        }

        private int toCanvasX(float sx) {
            if (mDstRect.width() <= 0) return -1;
            return Math.round((sx - mDstRect.left) * GAME_W / (float) mDstRect.width());
        }

        private int toCanvasY(float sy) {
            if (mDstRect.height() <= 0) return -1;
            return Math.round((sy - mDstRect.top) * GAME_H / (float) mDstRect.height());
        }

        @Override
        public boolean onTouchEvent(MotionEvent ev) {
            int action = ev.getActionMasked();
            int idx    = ev.getActionIndex();
            float x    = ev.getX(idx);
            float y    = ev.getY(idx);
            int st     = mGameState;

            switch (action) {
                case MotionEvent.ACTION_DOWN:
                    if (st == STATE_PLAY) {
                        nativeSetHold(true);
                    } else if (st == STATE_REWARD_INTRO) {
                        /* 奖励过场期间禁止点击 */
                    } else {
                        if (mDstRect.contains((int) x, (int) y)) {
                            int cx = toCanvasX(x);
                            int cy = toCanvasY(y);
                            nativeHoverCanvas(cx, cy);
                            nativeTapCanvas(cx, cy);
                        }
                    }
                    return true;

                case MotionEvent.ACTION_POINTER_DOWN:
                    if (st == STATE_PLAY && ev.getPointerCount() >= 2) {
                        nativeSetHold(false);
                        long now = System.currentTimeMillis();
                        if (now - mLastSkillMs >= 250L) {
                            mLastSkillMs = now;
                            nativeBomb();
                        }
                    }
                    return true;

                case MotionEvent.ACTION_MOVE:
                    if (st == STATE_LEVELUP || st == STATE_RELIC ||
                        st == STATE_READY || st == STATE_OVER || st == STATE_ROSTER) {
                        if (mDstRect.contains((int) x, (int) y)) {
                            nativeHoverCanvas(toCanvasX(x), toCanvasY(y));
                        } else {
                            nativeHoverCanvas(-1, -1);
                        }
                    }
                    return true;

                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    nativeSetHold(false);
                    if (st != STATE_PLAY) {
                        nativeHoverCanvas(-1, -1);
                    }
                    return true;
            }
            return true;
        }
    }
}
