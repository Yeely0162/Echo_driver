#!/usr/bin/env bash
#
# Echo_driver — Orange Pi Zero 3W image build wrapper
#
# Reproduces the validated A733 image by combining a pinned official
# orangepi-build tree with this project's userpatches (kernel config,
# board patch series, bootenv and kernel commit pin).
#
# Two workspace modes:
#
#   submodule  Linux/orangepi-build is initialized (git submodule update
#              --init).  It is used in place; build products stay in its
#              gitignored directories.
#   cache      The submodule is not initialized.  orangepi-build is cloned
#              to ~/.cache/echo-driver/Linux/orangepi-build instead.
#
# Usage:
#   ./build.sh [orangepi-build arguments...]
#   ./build.sh --check          validate inputs/pins only, build nothing
#   ECHO_DRIVER_DRY_RUN=1 ./build.sh   same as --check
#
set -Eeuo pipefail

LINUX_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd -- "$LINUX_DIR/.." && pwd)"

ORANGEBUILD_URL="https://github.com/orangepi-xunlong/orangepi-build.git"
ORANGEBUILD_COMMIT="bdba421984211da19191dc6ac6818a247817335f"
KERNEL_COMMIT="2ac08e8c7cdc28abbdc5c9a9dd812f887ae9c79f"

SUBMODULE_DIR="$LINUX_DIR/orangepi-build"
CACHE_ROOT="${ECHO_DRIVER_BUILD_ROOT:-${XDG_CACHE_HOME:-$HOME/.cache}/echo-driver/Linux}"
CACHE_OB="$CACHE_ROOT/orangepi-build"

USERPATCHES="$LINUX_DIR/userpatches"
PATCH_DIR="$USERPATCHES/kernel/sun60iw2-current"
BOARD_PATCH_DIR="$PATCH_DIR/board_orangepizero3w"
CONFIG="$USERPATCHES/linux-sun60iw2-current-a733.config"
BOOTENV="$USERPATCHES/bootenv/sun60iw2.txt"
LIBCONFIG="$USERPATCHES/lib.config"

BOARD_PATCHES=(
    0001-es8311-integration.patch
    0002-sw42000-integration.patch
    0003-zero3w-rm692c9-panel.patch
    0004-zero3w-device-tree.patch
    0005-zero3w-lg-wing-overlay.patch
    0006-zero3w-sw42000-polling.patch
)
UPS_PATCH="0001-echo-ups-bq27220-bq25895-ship-mode.patch"

REQUIRED_CONFIG_OPTIONS=(
    CONFIG_SND_SOC_ES8311=y
    CONFIG_TOUCHSCREEN_SW42000=y
    CONFIG_INV_MPU6050_IIO=y
    CONFIG_INV_MPU6050_I2C=y
    CONFIG_CHARGER_BQ25890=y
    CONFIG_BATTERY_BQ27220=y
)

MODE="build"
case "${1:-}" in
    --check|--dry-run)
        MODE="check"
        shift
        ;;
    -h|--help)
        sed -n '2,21p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
        exit 0
        ;;
esac
[[ "${ECHO_DRIVER_DRY_RUN:-0}" == "1" ]] && MODE="check"

say() {
    printf '\n===== %s =====\n' "$*"
}

die() {
    echo "[FATAL] $*" >&2
    exit 1
}

command -v git >/dev/null 2>&1 || die "git is required"

###############################################################################
# Input validation (also used by --check)
###############################################################################

check_inputs() {
    local missing=0
    local f

    for f in "$PATCH_DIR/$UPS_PATCH" "$CONFIG" "$BOOTENV" "$LIBCONFIG" "$USERPATCHES/config-echo.conf"; do
        [[ -f "$f" ]] || { echo "[MISSING] $f" >&2; missing=1; }
    done
    for f in "${BOARD_PATCHES[@]}"; do
        [[ -s "$BOARD_PATCH_DIR/$f" ]] || { echo "[MISSING] $BOARD_PATCH_DIR/$f" >&2; missing=1; }
    done
    [[ $missing -eq 0 ]] || die "required userpatches are missing"

    grep -qE "^KERNELBRANCH=\"commit:${KERNEL_COMMIT}\"" "$LIBCONFIG" ||
        die "lib.config does not pin kernel commit $KERNEL_COMMIT"

    for f in "${REQUIRED_CONFIG_OPTIONS[@]}"; do
        grep -qxF "$f" "$CONFIG" || die "kernel config is missing: $f"
    done

    if git -C "$PROJECT_DIR" rev-parse --git-dir >/dev/null 2>&1; then
        local entry
        entry="$(git -C "$PROJECT_DIR" ls-files -s -- Linux/orangepi-build || true)"
        [[ "$entry" == "160000 $ORANGEBUILD_COMMIT 0"$'\t'"Linux/orangepi-build" ]] ||
            die "Linux/orangepi-build gitlink is not pinned to $ORANGEBUILD_COMMIT"
    fi
}

###############################################################################
# Select workspace
###############################################################################

if [[ -e "$SUBMODULE_DIR/.git" ]]; then
    OB_DIR="$SUBMODULE_DIR"
    OB_SOURCE="submodule (Linux/orangepi-build)"
elif [[ -e "$CACHE_OB/.git" ]]; then
    OB_DIR="$CACHE_OB"
    OB_SOURCE="cache (existing: $CACHE_OB)"
else
    OB_DIR="$CACHE_OB"
    OB_SOURCE="cache (will clone: $CACHE_OB)"
fi

check_inputs

say "BUILD SETTINGS"
echo "Project        : $PROJECT_DIR"
echo "orangepi-build : $ORANGEBUILD_COMMIT"
echo "Kernel commit  : $KERNEL_COMMIT"
echo "Workspace      : $OB_SOURCE"
echo "Board          : orangepizero3w"
echo "Branch         : current"
echo
echo "Kernel config  : $(sha256sum "$CONFIG" | cut -d' ' -f1)"
echo "Patches:"
for f in "$PATCH_DIR/$UPS_PATCH" "${BOARD_PATCHES[@]/#/$BOARD_PATCH_DIR/}"; do
    printf '  %s  %s\n' "$(sha256sum "$f" | cut -c1-16)" "$(basename "$f")"
done
echo
echo "Bootenv:"
sed 's/^/  /' "$BOOTENV"

if [[ "$MODE" == "check" ]]; then
    say "CHECK PASSED"
    echo "Inputs, kernel pin and submodule pointer are consistent."
    echo "No clone, build or installer was run."
    exit 0
fi

###############################################################################
# Prepare pinned orangepi-build workspace
###############################################################################

if [[ "$OB_SOURCE" == submodule* ]]; then
    actual="$(git -C "$OB_DIR" rev-parse HEAD)"
    [[ "$actual" == "$ORANGEBUILD_COMMIT" ]] ||
        die "submodule HEAD $actual != $ORANGEBUILD_COMMIT; run 'git submodule update --init --recursive'"
else
    mkdir -p "$CACHE_ROOT"
    if [[ ! -d "$OB_DIR/.git" ]]; then
        say "CLONE orangepi-build"
        git clone "$ORANGEBUILD_URL" "$OB_DIR"
    else
        say "FETCH orangepi-build"
        git -C "$OB_DIR" fetch --tags origin
    fi
    git -C "$OB_DIR" checkout --detach "$ORANGEBUILD_COMMIT"
    [[ "$(git -C "$OB_DIR" rev-parse HEAD)" == "$ORANGEBUILD_COMMIT" ]] ||
        die "orangepi-build commit pin failed"
fi

###############################################################################
# Install this project's userpatches into the workspace.
#
# Nothing is written back to Git: userpatches/ is gitignored by orangepi-build.
###############################################################################

say "INSTALL PROJECT USERPATCHES"

rm -rf "$OB_DIR/userpatches"
mkdir -p "$OB_DIR/userpatches"
cp -a "$USERPATCHES/." "$OB_DIR/userpatches/"

[[ -f "$OB_DIR/userpatches/linux-sun60iw2-current-a733.config" ]] ||
    die "failed to install kernel config"

cd "$OB_DIR"

###############################################################################
# Official build entry
###############################################################################

# With no arguments, use the project's own build profile
# (userpatches/config-echo.conf, installed into the workspace above).
if [[ $# -eq 0 ]]; then
    set -- echo
fi

"$OB_DIR/build.sh" "$@"

###############################################################################
# Post-build checks
###############################################################################

say "VERIFY DTBO"

for overlay in ups-bq25895 ups-bq27220 lg-wing lg-touch es8311 mpu6500; do
    found="$(find "$OB_DIR" -type f -name "sun60i-a733-$overlay.dtbo" -print -quit 2>/dev/null || true)"
    [[ -n "$found" ]] || die "build finished but sun60i-a733-$overlay.dtbo was not found"
    echo "[PASS] $overlay: $found"
done

say "BUILD COMPLETE"
echo "Images and packages are under: $OB_DIR/output/"
