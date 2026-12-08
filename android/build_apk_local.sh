#!/bin/sh
# 本地直接编译并签名安卓 APK（arm64-v8a + armeabi-v7a），不用 Docker。
# 复现 android/build_apk.sh 的步骤，改用本机 SDK/NDK/JDK：
#   SDK build-tools 36.1.0 / platforms android-36
#   NDK 28.2.13676358（~/Android/Sdk/ndk/28.2.13676358）
#   JDK 21（~/jdk-21）
# 签名用新生成的开发证书 android/nailong-dev.jks（alias nailong），
# 不是原版 nailong-release.jks：此 APK 不能直接覆盖安装官方签名版，
# 装机前须先卸载旧版。
# 用法：sh android/build_apk_local.sh
# 产物：~/workspace/your_files/flappy-nailong-v1.3.6.apk
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"
OUT="$HOME/workspace/your_files/flappy-nailong-v1.3.6.apk"

SDK="$HOME/Android/Sdk"
BT="$SDK/build-tools/36.1.0"
PLAT="$SDK/platforms/android-36/android.jar"
NDK="$SDK/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin"
JAVA_HOME="${JAVA_HOME:-$HOME/jdk-21}"
export JAVA_HOME
PATH="$JAVA_HOME/bin:$PATH"
export PATH

BUILD="$DIR/build-local"
rm -rf "$BUILD"
mkdir -p "$BUILD/apk_staging/lib/arm64-v8a" "$BUILD/apk_staging/lib/armeabi-v7a" "$BUILD/gen" "$BUILD/classes" "$BUILD/dex"

CSRC="$DIR/jni/android_jni.c $ROOT/src/game.c $ROOT/src/rogue.c $ROOT/src/enemy.c $ROOT/src/danmaku.c $ROOT/src/vfx.c $ROOT/src/sfx.c $ROOT/src/render.c $ROOT/src/canvas.c $ROOT/src/assets.c $ROOT/src/record.c $ROOT/src/font_tbl.c $ROOT/src/zh_font.c"
CFLAGS="-std=c99 -O2 -fPIC -Wall -Wextra -Wshadow -Wconversion -Werror -I$ROOT/src"

echo "== 编译 arm64-v8a =="
"$NDK/aarch64-linux-android21-clang" $CFLAGS -shared -Wl,-z,max-page-size=16384 \
    $CSRC -landroid -ljnigraphics -lm -o "$BUILD/apk_staging/lib/arm64-v8a/libflappy.so"

echo "== 编译 armeabi-v7a =="
"$NDK/armv7a-linux-androideabi21-clang" $CFLAGS -shared \
    $CSRC -landroid -ljnigraphics -lm -o "$BUILD/apk_staging/lib/armeabi-v7a/libflappy.so"

echo "== aapt2 编译资源并链接 =="
"$BT/aapt2" compile --dir "$DIR/res" -o "$BUILD/res.zip"
"$BT/aapt2" link -I "$PLAT" --manifest "$DIR/AndroidManifest.xml" \
    --java "$BUILD/gen" -A "$ROOT/src/assets" -o "$BUILD/base.apk" "$BUILD/res.zip"

echo "== javac + d8 =="
javac --release 11 -classpath "$PLAT" -d "$BUILD/classes" \
    $(find "$DIR/java" -name "*.java") $(find "$BUILD/gen" -name "*.java")
"$BT/d8" --min-api 21 --lib "$PLAT" --output "$BUILD/dex" $(find "$BUILD/classes" -name "*.class")

cp "$BUILD/base.apk" "$BUILD/unsigned.apk"
cp "$BUILD/dex/classes.dex" "$BUILD/apk_staging/classes.dex"
(cd "$BUILD/apk_staging" && jar uf "$BUILD/unsigned.apk" classes.dex && \
 jar u0f "$BUILD/unsigned.apk" lib/arm64-v8a/libflappy.so lib/armeabi-v7a/libflappy.so)

echo "== zipalign =="
"$BT/zipalign" -P 16 -f 4 "$BUILD/unsigned.apk" "$BUILD/aligned.apk"

echo "== 签名（开发证书 nailong-dev.jks，非原版证书） =="
KS="$DIR/nailong-dev.jks"
if [ ! -f "$KS" ]; then
    keytool -genkeypair -keystore "$KS" -alias nailong \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Nailong Dev, OU=Dev, O=Nailong, L=Dev, ST=Dev, C=CN" \
        -storepass nailong2026 -keypass nailong2026
fi
"$BT/apksigner" sign --ks "$KS" --ks-key-alias nailong \
    --ks-pass pass:nailong2026 --key-pass pass:nailong2026 \
    --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true \
    --out "$BUILD/out.apk" "$BUILD/aligned.apk"

mkdir -p "$(dirname "$OUT")"
cp "$BUILD/out.apk" "$OUT"
echo "APK 编译完成：$OUT"
ls -la "$OUT"
