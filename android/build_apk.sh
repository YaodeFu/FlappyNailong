#!/bin/sh
# 使用 local/android-ndk-builder Docker 镜像一键编译并签名安卓 APK（arm64-v8a + armeabi-v7a）
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"

docker run --rm \
  -v "$ROOT/src:/src:ro" \
  -v "$DIR:/android:ro" \
  -v "$DIR/nailong-release.jks:/keys/nailong-release.jks:ro" \
  local/android-ndk-builder:latest bash -c '
    set -e
    SDK=/opt/android-sdk
    BT=$SDK/build-tools/37.0.0
    PLAT=$SDK/platforms/android-37.0/android.jar
    NDK=$SDK/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin

    rm -rf /tmp/build && mkdir -p /tmp/build/{apk_staging/lib/arm64-v8a,apk_staging/lib/armeabi-v7a,gen,classes,dex}
    CSRC="/android/jni/android_jni.c /src/game.c /src/rogue.c /src/enemy.c /src/danmaku.c /src/vfx.c /src/sfx.c /src/render.c /src/canvas.c /src/assets.c /src/record.c /src/font_tbl.c /src/zh_font.c"
    CFLAGS="-std=c99 -O2 -fPIC -Wall -Wextra -Wshadow -Wconversion -Werror -I/src"

    "$NDK/aarch64-linux-android21-clang" $CFLAGS -shared -Wl,-z,max-page-size=16384 \
        $CSRC -landroid -ljnigraphics -lm -o /tmp/build/apk_staging/lib/arm64-v8a/libflappy.so
    "$NDK/armv7a-linux-androideabi21-clang" $CFLAGS -shared \
        $CSRC -landroid -ljnigraphics -lm -o /tmp/build/apk_staging/lib/armeabi-v7a/libflappy.so

    "$BT/aapt2" compile --dir /android/res -o /tmp/build/res.zip
    "$BT/aapt2" link -I "$PLAT" --manifest /android/AndroidManifest.xml \
        --java /tmp/build/gen -A /src/assets -o /tmp/build/base.apk /tmp/build/res.zip

    javac --release 11 -classpath "$PLAT" -d /tmp/build/classes \
        $(find /android/java -name "*.java") $(find /tmp/build/gen -name "*.java")
    "$BT/d8" --min-api 21 --lib "$PLAT" --output /tmp/build/dex $(find /tmp/build/classes -name "*.class")

    cp /tmp/build/base.apk /tmp/build/unsigned.apk
    cp /tmp/build/dex/classes.dex /tmp/build/apk_staging/classes.dex
    (cd /tmp/build/apk_staging && jar uf /tmp/build/unsigned.apk classes.dex && \
     jar u0f /tmp/build/unsigned.apk lib/arm64-v8a/libflappy.so lib/armeabi-v7a/libflappy.so)

    "$BT/zipalign" -P 16 -f 4 /tmp/build/unsigned.apk /tmp/build/aligned.apk
    # 固定签名证书：跨版本必须同一把 key，否则系统拒绝覆盖安装
    cp /keys/nailong-release.jks /tmp/build/nailong.jks
    "$BT/apksigner" sign --ks /tmp/build/nailong.jks --ks-key-alias nailong \
        --ks-pass pass:nailong2026 --key-pass pass:nailong2026 \
        --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true \
        --out /tmp/build/out.apk /tmp/build/aligned.apk
    cat /tmp/build/out.apk
  ' > "$ROOT/flappy-nailong-reload.apk"
echo "APK 编译完成：$ROOT/flappy-nailong-reload.apk"
