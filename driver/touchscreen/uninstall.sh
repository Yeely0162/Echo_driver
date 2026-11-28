#!/usr/bin/env bash
#
# Remove the sun60i-a733-lg-touch overlay, its overlays= entry and, if present,
# the out-of-tree sw42000_touchscreen.ko.  Backups are kept; nothing reboots.
#
set -Eeuo pipefail

OVERLAY_NAME="sun60i-a733-lg-touch"
OVERLAY_WORD="lg-touch"
MODULE_NAME="sw42000_touchscreen"

OVERLAY_DIR="${OVERLAY_DIR:-/boot/dtb/allwinner/overlay}"
ENV_FILE="${ENV_FILE:-/boot/orangepiEnv.txt}"

say()  { printf '%s\n' "$*"; }
die()  { printf '[ERROR] %s\n' "$*" >&2; exit 1; }

[[ ${EUID:-0} -eq 0 ]] || die "请用 root 运行：sudo $0"

if [[ -f "$ENV_FILE" ]]; then
    tmp="$(mktemp)"
    trap 'rm -f "$tmp"' EXIT
    awk -v word="$OVERLAY_WORD" -v mode="remove" '
        BEGIN { done = 0 }
        /^overlays=/ && !done {
            done = 1
            line = $0
            sub(/^overlays=/, "", line)
            n = split(line, tok, /[ \t]+/)
            out = ""
            for (i = 1; i <= n; i++) {
                if (tok[i] == "" || tok[i] == word) continue
                out = (out == "") ? tok[i] : out " " tok[i]
            }
            print "overlays=" out
            next
        }
        { print }
    ' "$ENV_FILE" > "$tmp"

    if cmp -s -- "$tmp" "$ENV_FILE"; then
        say "overlays= 中没有 $OVERLAY_WORD，无需修改"
    else
        cat "$tmp" > "$ENV_FILE"
        say "已更新：$(grep '^overlays=' "$ENV_FILE" | head -n1)"
    fi
else
    say "跳过：$ENV_FILE 不存在"
fi

if [[ -f "$OVERLAY_DIR/$OVERLAY_NAME.dtbo" ]]; then
    rm -f -- "$OVERLAY_DIR/$OVERLAY_NAME.dtbo"
    say "已删除 $OVERLAY_DIR/$OVERLAY_NAME.dtbo"
else
    say "跳过：$OVERLAY_DIR/$OVERLAY_NAME.dtbo 不存在"
fi

KERNEL_RELEASE="$(uname -r)"
if [[ -f "/lib/modules/$KERNEL_RELEASE/extra/$MODULE_NAME.ko" ]]; then
    rm -f -- "/lib/modules/$KERNEL_RELEASE/extra/$MODULE_NAME.ko"
    depmod "$KERNEL_RELEASE"
    say "已删除 /lib/modules/$KERNEL_RELEASE/extra/$MODULE_NAME.ko"
fi

say ""
say "卸载完成，请手动重启。备份保留在 /var/backups/echo-driver/。"
