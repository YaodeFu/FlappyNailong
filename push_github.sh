#!/bin/sh
# 推源码到 GitHub（deploy key 授权后使用）
set -e
KEY=/vol1/@appshare/fn-deepseek-harness/.ssh/id_ed25519_github_flappy
cd "$(dirname "$0")"
GIT_SSH_COMMAND="ssh -i $KEY -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/tmp/gh_hosts.txt" \
  git push github main "$@"
