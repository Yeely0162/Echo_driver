#!/usr/bin/env bash
#
# Install the sun60i-a733-lg-wing (LG Wing / RM692C9) device-tree overlay.
#
# - installs the .dtbo into /boot/dtb/allwinner/overlay/
# - adds "lg-wing" to the overlays= line of /boot/orangepiEnv.txt (idempotent)
# - backs up orangepiEnv.txt and any replaced .dtbo to /var/backups/echo-driver
# - never reboots, never deletes unrelated files
#
# The standalone .ko is NOT installed: it is a reference implementation and is
# not bound by the validated overlay.  See README.md.
#
set -Eeuo pipefail

OVERLAY_NAME="sun60i-a733-lg-wing"
OVERLAY_WORD="lg-wing"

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

if [[ ! -f "$DTBO" ]]; then
    command -v dtc >/dev/null 2>&1 ||
        die "缺少 $DTBO，且未安装 dtc（apt install device-tree-compiler）"
    [[ -f "$DTS" ]] || die "缺少 $DTS"
    say "编译 overlay：$DTBO"
    dtc -@ -I dts -O dtb -o "$DTBO" "$DTS" >/dev/null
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
say "安装完成。overlay 需要重启后生效：请手动重启。"
say "若屏幕不亮，请确认内核包含 RM692C9 profile（用 Linux/ 构建的镜像）。"
