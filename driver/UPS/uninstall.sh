#!/usr/bin/env bash
#
# Remove the UPS overlays and their overlays= entries.
#
# - removes sun60i-a733-ups-bq25895.dtbo / sun60i-a733-ups-bq27220.dtbo
# - removes ups-bq25895 / ups-bq27220 from overlays=
# - keeps i2c0 (shared with other twi0 users such as the IMU)
# - never reboots; backups in /var/backups/echo-driver are kept
#
set -Eeuo pipefail

OVERLAY_DIR="${OVERLAY_DIR:-/boot/dtb/allwinner/overlay}"
ENV_FILE="${ENV_FILE:-/boot/orangepiEnv.txt}"

OVERLAY_NAMES=(sun60i-a733-ups-bq25895 sun60i-a733-ups-bq27220)
OVERLAY_WORDS=(ups-bq25895 ups-bq27220)

say()  { printf '%s\n' "$*"; }
die()  { printf '[ERROR] %s\n' "$*" >&2; exit 1; }

[[ ${EUID:-0} -eq 0 ]] || die "请用 root 运行：sudo $0"

remove_word() {
    local word="$1"
    local tmp
    tmp="$(mktemp)"
    awk -v word="$word" -v mode="remove" '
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
        say "overlays= 中没有 $word"
    else
        cat "$tmp" > "$ENV_FILE"
        say "已移除 $word"
    fi
    rm -f "$tmp"
}

if [[ -f "$ENV_FILE" ]]; then
    for word in "${OVERLAY_WORDS[@]}"; do
        remove_word "$word"
    done
    say "当前配置：$(grep '^overlays=' "$ENV_FILE" | head -n1)"
else
    say "跳过：$ENV_FILE 不存在"
fi

for name in "${OVERLAY_NAMES[@]}"; do
    if [[ -f "$OVERLAY_DIR/$name.dtbo" ]]; then
        rm -f -- "$OVERLAY_DIR/$name.dtbo"
        say "已删除 $OVERLAY_DIR/$name.dtbo"
    else
        say "跳过：$OVERLAY_DIR/$name.dtbo 不存在"
    fi
done

say ""
say "卸载完成，请手动重启。i2c0 条目已保留，备份在 /var/backups/echo-driver/。"
