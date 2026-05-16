#!/usr/bin/env sh
set -eu

cd "$(dirname "$0")/../userland/compositor"

mkdir -p /tmp/sagami-runtime
chmod 700 /tmp/sagami-runtime

export XDG_RUNTIME_DIR=/tmp/sagami-runtime
export WLR_BACKENDS=headless
export WLR_RENDERER=pixman

exec ./build/sagami-wlroots-compositor
