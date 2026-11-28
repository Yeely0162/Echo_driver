#!/usr/bin/env bash
#
# Install the UPS device-tree overlays (BQ25895 charger + BQ27220 gauge).
#
# - installs sun60i-a733-ups-bq25895.dtbo and sun60i-a733-ups-bq27220.dtbo
# - adds ups-bq25895 / ups-bq27220 (and i2c0 if available) to overlays=
# - backs up orangepiEnv.txt to /var/backups/echo-driver
# - never reboots, never deletes unrelated files
#
# The kernel drivers come from Linux/userpatches (0001-echo-ups-...patch);
# this script only installs device-tree overlays.
#
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
OVERLAY_DIR="${OVERLAY_DIR:-/boot/dtb/allwinner/overlay}"
ENV_FILE="${ENV_FILE:-/boot/orangepiEnv.txt}"
BACKUP_DIR="${ECHO_DRIVER_BACKUP_DIR:-/var/backups/echo-driver}"
STAMP="$(date +%Y%m%d-%H%M%S)"

OVERLAY_NAMES=(sun60i-a733-ups-bq25895 sun60i-a733-ups-bq27220)
OVERLAY_WORDS=(ups-bq25895 ups-bq27220)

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

if command -v modinfo >/dev/null 2>&1; then
    for m in bq25890_charger bq27220; do
        [[ -n "$(modinfo -F filename "$m" 2>/dev/null || true)" ]] ||
            warn "内核中未找到 $m 驱动；仅安装 overlay 不会产生 power_supply 节点"
    done
fi

mkdir -p "$BACKUP_DIR"
ENV_BACKUP="$BACKUP_DIR/orangepiEnv.txt.ups.$STAMP.bak"
cp -a -- "$ENV_FILE" "$ENV_BACKUP"
say "已备份 $ENV_FILE -> $ENV_BACKUP"

install_one() {
    local name="$1"
    local dts="$SCRIPT_DIR/$name.dts"
    local dtbo="$SCRIPT_DIR/$name.dtbo"

    if [[ ! -f "$dtbo" ]]; then
        command -v dtc >/dev/null 2>&1 ||
            die "缺少 $dtbo，且未安装 dtc（apt install device-tree-compiler）"
        [[ -f "$dts" ]] || die "缺少 $dts"
        say "编译 overlay：$dtbo"
        dtc -@ -I dts -O dtb -o "$dtbo" "$dts" >/dev/null
    fi

    if [[ -f "$OVERLAY_DIR/$name.dtbo" ]] &&
       ! cmp -s -- "$dtbo" "$OVERLAY_DIR/$name.dtbo"; then
        cp -a -- "$OVERLAY_DIR/$name.dtbo" "$BACKUP_DIR/$name.dtbo.$STAMP.bak"
        say "已备份旧 overlay -> $BACKUP_DIR/$name.dtbo.$STAMP.bak"
    fi

    install -m 0644 -- "$dtbo" "$OVERLAY_DIR/$name.dtbo"
    say "已安装 $OVERLAY_DIR/$name.dtbo"
}

add_word() {
    local word="$1"
    local tmp
    tmp="$(mktemp)"
    awk -v word="$word" -v mode="add" '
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
        say "overlays= 已包含 $word"
    else
        cat "$tmp" > "$ENV_FILE"
        say "已添加 $word"
    fi
    rm -f "$tmp"
}

for name in "${OVERLAY_NAMES[@]}"; do
    install_one "$name"
done

if [[ -f "$OVERLAY_DIR/sun60i-a733-i2c0.dtbo" ]]; then
    add_word i2c0
else
    say "跳过 i2c0：$OVERLAY_DIR 中没有 sun60i-a733-i2c0.dtbo"
fi
for word in "${OVERLAY_WORDS[@]}"; do
    add_word "$word"
done

say ""
say "当前配置：$(grep '^overlays=' "$ENV_FILE" | head -n1)"
say "安装完成，请手动重启。"
say "驱动需来自 Linux/ 构建的镜像；官方镜像没有 BQ25895/BQ27220 驱动。"
