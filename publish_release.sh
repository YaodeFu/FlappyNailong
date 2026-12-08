#!/bin/sh
# 仅发布游戏产物与 version.json 到 Gitee（绝不提交任何源码！）
set -e

ROOT="$(cd "$(dirname "$0")" && pwd)"
VERSION="${1:-1.2.0}"
VCODE="${2:-2}"
CHANGELOG="${3:-Ark像素字体、62枚技能图标、Shuffle Time新界面与BGM、在线更新系统}"
SSH_KEY="/vol1/@appshare/fn-deepseek-harness/.dsh/agy-accounts/acc_1794491357787_44tle/.ssh/id_ed25519_gitee_flappy"
[ -f "$SSH_KEY" ] || SSH_KEY="$HOME/.ssh/id_ed25519_gitee_flappy"
KNOWN="$HOME/.ssh/known_hosts"
touch "$KNOWN"
REPO_URL="git@gitee.com:SaoZhengOvO/flappy-nailong.git"
STAGE="/tmp/flappy_gitee_release"

if [ ! -f "$ROOT/flappy.exe" ] || [ ! -f "$ROOT/flappy-nailong-reload.apk" ]; then
    echo "错误：未找到 flappy.exe 或 flappy-nailong-reload.apk，请先编译。"
    exit 1
fi

rm -rf "$STAGE" && mkdir -p "$STAGE/releases"
cp "$ROOT/flappy.exe" "$STAGE/releases/flappy.exe"
cp "$ROOT/flappy-nailong-reload.apk" "$STAGE/releases/flappy-nailong-reload.apk"

cat > "$STAGE/version.json" << EOF
{
  "version": "$VERSION",
  "versionCode": $VCODE,
  "changelog": "$CHANGELOG",
  "apk_path": "releases/flappy-nailong-reload.apk",
  "exe_path": "releases/flappy.exe",
  "apk_url": "https://gitee.com/SaoZhengOvO/flappy-nailong/raw/master/releases/flappy-nailong-reload.apk",
  "exe_url": "https://gitee.com/SaoZhengOvO/flappy-nailong/raw/master/releases/flappy.exe"
}
EOF

cat > "$STAGE/README.md" << EOF
# 奶龙 Flappy Reload · 游戏发布页

当前版本：**v$VERSION**

## 下载游戏
- **Windows 电脑版**：[\`releases/flappy.exe\`](releases/flappy.exe)（双击即玩，零依赖）
- **Android 手机版**：[\`releases/flappy-nailong-reload.apk\`](releases/flappy-nailong-reload.apk)（兼容 Android 5.0 ~ 16）

> 本仓库仅发布游戏安装包与更新清单，支持游戏内一键检查更新。
EOF

cd "$STAGE"
git init -b master
git config user.name "FlappyNailongRelease"
git config user.email "release@flappy-nailong.local"
git add README.md version.json releases/flappy.exe releases/flappy-nailong-reload.apk
git commit -m "Release v$VERSION (code $VCODE)"
GIT_SSH_COMMAND="ssh -i $SSH_KEY -o IdentitiesOnly=yes -o UserKnownHostsFile=$HOME/.ssh/known_hosts -o StrictHostKeyChecking=accept-new" \
    git push -f "$REPO_URL" master:master

echo "已成功发布 v$VERSION 仅二进制发行包到 Gitee（未包含任何源码）。"
