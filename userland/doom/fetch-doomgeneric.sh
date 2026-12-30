#!/bin/sh
# Fetch doomgeneric (GPL-2.0-or-later) at a pinned commit into
# build/doomgeneric/, which is already covered by the top-level
# .gitignore (/build/). The sources are intentionally NOT vendored
# into this Apache-2.0 repository: see README.md in this directory
# for the licensing reasoning.
set -eu

DOOMGENERIC_URL="https://github.com/ozkl/doomgeneric.git"
DOOMGENERIC_COMMIT="e257a09527062bfb986b6e5e0780839b6cbd5b71"

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
DEST="$REPO_ROOT/build/doomgeneric"

if [ -d "$DEST/.git" ]; then
    current=$(git -C "$DEST" rev-parse HEAD)
    if [ "$current" = "$DOOMGENERIC_COMMIT" ]; then
        echo "doomgeneric already at $DOOMGENERIC_COMMIT"
        exit 0
    fi
    echo "doomgeneric checkout is at $current, resetting to pinned commit"
    git -C "$DEST" fetch --depth 1 origin "$DOOMGENERIC_COMMIT"
    git -C "$DEST" checkout --detach "$DOOMGENERIC_COMMIT"
    exit 0
fi

mkdir -p "$REPO_ROOT/build"
git clone --filter=blob:none "$DOOMGENERIC_URL" "$DEST"
git -C "$DEST" checkout --detach "$DOOMGENERIC_COMMIT"
echo "doomgeneric fetched to $DEST at $DOOMGENERIC_COMMIT"
echo "License: GPL-2.0-or-later, see $DEST/LICENSE"
