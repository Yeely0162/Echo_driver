#!/usr/bin/env bash
#
# Install the sun60i-a733-lg-touch (LG SW42000) device-tree overlay.
#
#   ./install.sh                overlay only
#   ./install.sh --with-module  overlay + build/install sw42000_touchscreen.ko
#
# - installs the .dtbo into /boot/dtb/allwinner/overlay/
# - adds "lg-touch" to the overlays= line of /boot/orangepiEnv.txt (idempotent)
# - backs up orangepiEnv.txt and any replaced .dtbo to /var/backups/echo-driver
# - never reboots, never deletes unrelated files
#
set -Eeuo pipefail

OVERLAY_NAME="sun60i-a733-lg-touch"
OVERLAY_WORD="lg-touch"
MODULE_NAME="sw42000_touchscreen"

WITH_MODULE=0
for arg in "$@"; do
    case "$arg" in
        --with-module) WITH_MODULE=1 ;;
        -h|--help)
            sed -n '2,13p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        *) printf '[ERROR] 未知参数：%s\n' "$arg" >&2; exit 1 ;;
    esac
done

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DTS="$SCRIPT_DIR/$OVERLAY_NAME.dts"
DTBO="$SCRIPT_DIR/$OVERLAY_NAME.dtbo"
OVERLAY_DIR="${OVERLAY_DIR:-/boot/dtb/allwinner/overlay}"
ENV_FILE="${ENV_FILE:-/boot/orangepiEnv.txt}"
BACKUP_DIR="${ECHO_DRIVER_BACKUP_DIR:-/var/backups/echo-driver}"
STAMP="$(date +%Y%m%d-%H%M%S)"

say()  { printf '%s\n' "$*"; }
warn() { printf '[WARN] %s\n' "$*" >&2; }
die()  { printf '[ERROR] %s\n' "$*" >&2; exit 1; }

[[ ${EUID:-0} -eq 0 ]] || die "请用 root 运行：sudo $0"

if [[ -r /proc/device-tree/compatible ]]; then
    compat="$(tr '\0' '\n' < /proc/device-tree/compatible | tr '\n' ' ')"
    case "$compat" in
        *sun60iw2*|*orangepi-zero3w*) ;;
        *) warn "当前板型 compatible 不含 sun60iw2/orangepi-zero3w：$compat" ;;
    esac
else
    warn "读不到 /proc/device-tree/compatible，跳过板型检查"
fi

[[ -d "$OVERLAY_DIR" ]] || die "overlay 目录不存在：$OVERLAY_DIR（不是 OrangePi 镜像？）"
[[ -f "$ENV_FILE" ]]    || die "启动配置不存在：$ENV_FILE"

###############################################################################
# Optional out-of-tree module
###############################################################################
if [[ "$WITH_MODULE" -eq 1 ]]; then
    if command -v modinfo >/dev/null 2>&1 &&
       [[ "$(modinfo -F filename "$MODULE_NAME" 2>/dev/null || true)" == "(builtin)" ]]; then
        say "驱动已编译进内核，跳过模块安装"
        WITH_MODULE=0
    fi
fi

if [[ "$WITH_MODULE" -eq 1 ]]; then
    KERNEL_RELEASE="$(uname -r)"
    KERNEL_DIR="${KERNEL_DIR:-/lib/modules/$KERNEL_RELEASE/build}"
    [[ -d "$KERNEL_DIR" ]] ||
        die "缺少内核头文件：$KERNEL_DIR（官方镜像自带；否则请先安装对应内核头）"

    say "编译 $MODULE_NAME.ko（kernel $KERNEL_RELEASE）"
    make -C "$SCRIPT_DIR" KERNEL_DIR="$KERNEL_DIR" KERNEL_VERSION="$KERNEL_RELEASE"

    install -D -m 0644 -- "$SCRIPT_DIR/$MODULE_NAME.ko" \
        "/lib/modules/$KERNEL_RELEASE/extra/$MODULE_NAME.ko"
    depmod "$KERNEL_RELEASE"
    say "已安装 /lib/modules/$KERNEL_RELEASE/extra/$MODULE_NAME.ko"
fi

###############################################################################
# Overlay
###############################################################################
if [[ ! -f "$DTBO" ]]; then
    [[ -f "$DTS" ]] || die "缺少 $DTS"
    command -v dtc >/dev/null 2>&1 ||
        die "缺少 $DTBO，且未安装 dtc（apt install device-tree-compiler）"

    # This DTS uses #include <dt-bindings/...>; dtc cannot expand those by
    # itself, so preprocess with cpp against the target kernel headers.
    if grep -qE '^[[:space:]]*#include' "$DTS"; then
        command -v cpp >/dev/null 2>&1 ||
            die "DTS 使用 #include，需要 cpp（apt install gcc 或 cpp）"
        HEADER_INC="${KERNEL_DIR:-/lib/modules/$(uname -r)/build}/include"
        [[ -d "$HEADER_INC" ]] ||
            die "需要内核头文件：$HEADER_INC（官方镜像自带）"
        pre="$(mktemp --suffix=.dts)"
        trap 'rm -f "$pre"' EXIT
        say "编译 overlay（cpp + dtc）：$DTBO"
        cpp -nostdinc -undef -D__DTS__ -x assembler-with-cpp \
            -I "$HEADER_INC" -I "$SCRIPT_DIR" "$DTS" -o "$pre"
        dtc -@ -I dts -O dtb -o "$DTBO" "$pre" >/dev/null
        rm -f "$pre"
        trap - EXIT
    else
        say "编译 overlay：$DTBO"
        dtc -@ -I dts -O dtb -o "$DTBO" "$DTS" >/dev/null
    fi
fi

mkdir -p "$BACKUP_DIR"

ENV_BACKUP="$BACKUP_DIR/orangepiEnv.txt.$OVERLAY_WORD.$STAMP.bak"
cp -a -- "$ENV_FILE" "$ENV_BACKUP"
say "已备份 $ENV_FILE -> $ENV_BACKUP"

if [[ -f "$OVERLAY_DIR/$OVERLAY_NAME.dtbo" ]] &&
   ! cmp -s -- "$DTBO" "$OVERLAY_DIR/$OVERLAY_NAME.dtbo"; then
    OLD_BACKUP="$BACKUP_DIR/$OVERLAY_NAME.dtbo.$STAMP.bak"
    cp -a -- "$OVERLAY_DIR/$OVERLAY_NAME.dtbo" "$OLD_BACKUP"
    say "已备份旧 overlay -> $OLD_BACKUP"
fi

install -m 0644 -- "$DTBO" "$OVERLAY_DIR/$OVERLAY_NAME.dtbo"
say "已安装 $OVERLAY_DIR/$OVERLAY_NAME.dtbo"

tmp="$(mktemp)"
trap 'rm -f "$tmp"' EXIT
awk -v word="$OVERLAY_WORD" -v mode="add" '
    BEGIN { done = 0 }
    /^overlays=/ && !done {
        done = 1
        line = $0
        sub(/^overlays=/, "", line)
        n = split(line, tok, /[ \t]+/)
        out = ""
        found = 0
        for (i = 1; i <= n; i++) {
            if (tok[i] == "") continue
            if (tok[i] == word) found = 1
            out = (out == "") ? tok[i] : out " " tok[i]
        }
        if (!found) out = (out == "") ? word : out " " word
        print "overlays=" out
        next
    }
    { print }
    END { if (!done) print "overlays=" word }
' "$ENV_FILE" > "$tmp"

if cmp -s -- "$tmp" "$ENV_FILE"; then
    say "overlays= 已包含 $OVERLAY_WORD，无需修改"
else
    cat "$tmp" > "$ENV_FILE"
    say "已更新：$(grep '^overlays=' "$ENV_FILE" | head -n1)"
fi

say ""
say "安装完成，请手动重启。"
say "默认使用 16 ms 轮询；需要中断模式时在内核命令行加 $MODULE_NAME.use_irq=1。"
