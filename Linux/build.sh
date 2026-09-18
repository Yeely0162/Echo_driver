#!/usr/bin/env bash
set -Eeuo pipefail

PROJECT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

ORANGEBUILD_URL="https://github.com/orangepi-xunlong/orangepi-build.git"
ORANGEBUILD_COMMIT="bdba421984211da19191dc6ac6818a247817335f"

CACHE_ROOT="${ECHO_DRIVER_BUILD_ROOT:-${XDG_CACHE_HOME:-$HOME/.cache}/echo-driver/Linux}"
OB_DIR="$CACHE_ROOT/orangepi-build"

mkdir -p "$CACHE_ROOT"

say() {
    printf '\n===== %s =====\n' "$*"
}

die() {
    echo "[FATAL] $*" >&2
    exit 1
}

###############################################################################
# Clone / update fixed orangepi-build version
###############################################################################

if [ ! -d "$OB_DIR/.git" ]; then
    say "CLONE orangepi-build"
    git clone "$ORANGEBUILD_URL" "$OB_DIR"
else
    say "FETCH orangepi-build"
    git -C "$OB_DIR" fetch --tags origin
fi

git -C "$OB_DIR" checkout --detach "$ORANGEBUILD_COMMIT"

[ "$(git -C "$OB_DIR" rev-parse HEAD)" = "$ORANGEBUILD_COMMIT" ] ||
    die "orangepi-build commit pin failed"

###############################################################################
# Use THIS project's userpatches directly.
#
# Nothing is copied back into Git.
###############################################################################

USERPATCHES="$PROJECT_DIR/userpatches"
CONFIG="$PROJECT_DIR/build.conf"

[ -d "$USERPATCHES/kernel/sun60iw2-current" ] ||
    die "missing BQ kernel patches"

[ -f "$USERPATCHES/linux-sun60iw2-current-a733.config" ] ||
    die "missing kernel config"

[ -f "$USERPATCHES/bootenv/sun60iw2.txt" ] ||
    die "missing bootenv"

say "BUILD SETTINGS"

echo "Project        : $PROJECT_DIR"
echo "orangepi-build : $ORANGEBUILD_COMMIT"
echo "Build cache    : $OB_DIR"
echo "Board          : orangepizero3w"
echo "Branch         : current"
echo
echo "Patches:"
find "$USERPATCHES/kernel/sun60iw2-current" \
    -maxdepth 1 -type f -name '*.patch' -printf '  %f\n' | sort

echo
echo "Bootenv:"
cat "$USERPATCHES/bootenv/sun60iw2.txt"

###############################################################################
# Prepare the official orangepi-build workspace.
#
# The public repo remains source-only. The downloaded orangepi-build tree lives
# under ~/.cache/echo-driver/Linux/.
###############################################################################

say "INSTALL PROJECT USERPATCHES"

rm -rf "$OB_DIR/userpatches"
mkdir -p "$OB_DIR/userpatches"

cp -a "$USERPATCHES/." "$OB_DIR/userpatches/"

# Use this project's tested kernel config.
# orangepi-build reads userpatches/linux-sun60iw2-current-a733.config.
[ -f "$OB_DIR/userpatches/linux-sun60iw2-current-a733.config" ] ||
    die "failed to install kernel config"

cd "$OB_DIR"

###############################################################################
# Official build entry
###############################################################################

"$OB_DIR/build.sh" "$@"

###############################################################################
# Post-build checks
###############################################################################

say "VERIFY UPS DTBO"

FOUND25895="$(find "$OB_DIR" -type f \
    -name 'sun60i-a733-ups-bq25895.dtbo' \
    -print -quit 2>/dev/null || true)"

FOUND27220="$(find "$OB_DIR" -type f \
    -name 'sun60i-a733-ups-bq27220.dtbo' \
    -print -quit 2>/dev/null || true)"

[ -n "$FOUND25895" ] ||
    die "build returned successfully but BQ25895 DTBO was not found"

[ -n "$FOUND27220" ] ||
    die "build returned successfully but BQ27220 DTBO was not found"

echo "[PASS] BQ25895 DTBO: $FOUND25895"
echo "[PASS] BQ27220 DTBO: $FOUND27220"

say "BUILD COMPLETE"
echo "Both UPS overlays are present."
