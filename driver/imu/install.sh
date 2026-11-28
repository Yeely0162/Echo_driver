#!/bin/bash
#
# Install the Echo Nano MPU6500 userspace IMU driver on a fresh board.
#
# The MPU6500 is accessed through Linux i2c-dev, so there is no kernel module
# to load here.  This script installs the driver library, the imu_test CLI,
# the header, loads i2c-dev, and adds a udev rule so members of the "i2c"
# group can open /dev/i2c-0 without root.
#
# Usage:  sudo ./install.sh          (recommended)
#         ./install.sh               (asks for sudo per command)
#
# Optional smoke test after install:  IMU_INSTALL_TEST=1 sudo ./install.sh

set -u

cd "$(dirname "$0")" || exit 1

I2C_GROUP="i2c"
I2C_DEV="/dev/i2c-0"
PREFIX="/usr/local"
CAL_DIR="/var/lib/echo-nano"

if [ "$(id -u)" -eq 0 ]; then
    SUDO=""
    TARGET_USER="${SUDO_USER:-root}"
else
    SUDO="sudo"
    TARGET_USER="$(id -un)"
fi

run() {
    if [ -n "$SUDO" ]; then
        $SUDO "$@"
    else
        "$@"
    fi
}

echo "开始安装 Echo Nano MPU6500 用户态 IMU 驱动"

# 1. Pick the binary: checked-in aarch64 build, or build from source.
ARCH="$(uname -m)"
BIN=""
if [ "$ARCH" = "aarch64" ] && [ -x ./imu_test ]; then
    BIN="./imu_test"
    echo "使用随包提供的 aarch64 imu_test"
else
    echo "当前架构为 $ARCH，将从源码编译 ..."
    if ! command -v make >/dev/null 2>&1; then
        echo "错误：找不到 make，请先安装 build-essential，或换用 aarch64 环境" >&2
        exit 1
    fi
    if ! make; then
        echo "错误：编译失败" >&2
        exit 1
    fi
    BIN="./build/imu_test"
fi

if [ ! -x "$BIN" ]; then
    echo "错误：找不到可执行的 imu_test" >&2
    exit 1
fi
if ! "$BIN" -h >/dev/null 2>&1; then
    echo "错误：$BIN 无法在当前系统运行，请执行 make 后重试" >&2
    exit 1
fi

# 2. i2c-dev: the transport used by the driver.
run modprobe i2c-dev 2>/dev/null || true
echo "i2c-dev" | run tee /etc/modules-load.d/echo-imu.conf >/dev/null

# 3. udev rule: let the local i2c group open i2c-0 without root.
#    Installed as 60-* so a later echo-nano-display rule (70-*) wins on
#    images that already ship the full Echo Nano display package.
if ! getent group "$I2C_GROUP" >/dev/null 2>&1; then
    run groupadd -f "$I2C_GROUP" || true
fi
cat <<EOF | run tee /etc/udev/rules.d/60-echo-imu-i2c.rules >/dev/null
# Echo Nano MPU6500 on /dev/i2c-0 (userspace i2c-dev driver)
SUBSYSTEM=="i2c-dev", KERNEL=="i2c-0", GROUP="$I2C_GROUP", MODE="0660"
EOF
run udevadm control --reload-rules 2>/dev/null || true
run udevadm trigger --subsystem-match=i2c-dev 2>/dev/null || true

# 4. Driver library, header and CLI.
run install -d "$PREFIX/bin" "$PREFIX/lib" "$PREFIX/include/echo-imu"
run install -m 0755 "$BIN" "$PREFIX/bin/imu_test"
if [ -f ./libechoimu.a ]; then
    LIB="./libechoimu.a"
else
    LIB="./build/libechoimu.a"
fi
run install -m 0644 "$LIB" "$PREFIX/lib/libechoimu.a"
run install -m 0644 ./echo_imu.h "$PREFIX/include/echo-imu/echo_imu.h"

# 5. Device-tree overlay: enable TWI0 and declare the MPU6500 at 0x68.
#    Mirrors the disp_panel convention; the image may use either
#    user_overlays= (overlay-user/) or overlays= (dtb/allwinner/overlay/).
OVERLAY_NAME="echo-nano-mpu6500"
OVERLAY_SRC="./$OVERLAY_NAME.dtbo"
BOOT_ENV=""
for candidate in /boot/orangepiEnv.txt /boot/firmware/orangepiEnv.txt; do
    if [ -f "$candidate" ]; then BOOT_ENV="$candidate"; break; fi
done

if [ ! -f "$OVERLAY_SRC" ] && [ -f "./$OVERLAY_NAME.dts" ] && \
   command -v dtc >/dev/null 2>&1; then
    echo "重新生成 $OVERLAY_SRC ..."
    dtc -@ -I dts -O dtb -o "$OVERLAY_SRC" "./$OVERLAY_NAME.dts"
fi

BOARD_OK=no
if [ -r /proc/device-tree/compatible ] && \
   tr '\000' '\n' < /proc/device-tree/compatible | \
   grep -Eqi 'orangepi-4-pro|orangepi-zero3w|sun60iw2'; then
    BOARD_OK=yes
fi

OVERLAY_ADDED=no
OVERLAY_DIR=""
OVERLAY_KEY=""
if [ "$BOARD_OK" = yes ] && [ -n "$BOOT_ENV" ] && [ -f "$OVERLAY_SRC" ]; then
    BOOT_DIR="$(dirname "$BOOT_ENV")"
    if grep -q '^user_overlays=' "$BOOT_ENV"; then
        OVERLAY_KEY="user_overlays"
        OVERLAY_DIR="$BOOT_DIR/overlay-user"
    else
        OVERLAY_KEY="overlays"
        OVERLAY_DIR="$BOOT_DIR/dtb/allwinner/overlay"
    fi
    if run install -d "$OVERLAY_DIR" && \
       run install -m 0644 "$OVERLAY_SRC" "$OVERLAY_DIR/$OVERLAY_NAME.dtbo"; then
        BACKUP="$BOOT_ENV.echo-imu.bak"
        if [ -e "$BACKUP" ] || run cp -a "$BOOT_ENV" "$BACKUP"; then
            TMP="$BOOT_ENV.echo-imu.tmp"
            if awk -v key="$OVERLAY_KEY" -v overlay="$OVERLAY_NAME" '
                BEGIN { found=0 }
                $0 ~ "^" key "=" {
                    value=substr($0, length(key)+2); present=0
                    n=split(value, parts, /[[:space:]]+/)
                    for (i=1; i<=n; i++) if (parts[i] == overlay) present=1
                    if (!present) value=(value == "" ? overlay : value " " overlay)
                    print key "=" value; found=1; next
                }
                { print }
                END { if (!found) print key "=" overlay }
            ' "$BOOT_ENV" > "$TMP"; then
                run chmod --reference="$BOOT_ENV" "$TMP" 2>/dev/null || \
                    run chmod 0644 "$TMP"
                if run mv "$TMP" "$BOOT_ENV"; then
                    OVERLAY_ADDED=yes
                fi
            fi
            run rm -f "$TMP"
        fi
    fi
fi

if [ "$OVERLAY_ADDED" = yes ]; then
    echo "设备树 overlay 已安装：$OVERLAY_DIR/$OVERLAY_NAME.dtbo"
    echo "  已在 $BOOT_ENV 的 $OVERLAY_KEY 中加入 $OVERLAY_NAME（重启后生效）"
else
    echo "未安装设备树 overlay，原因可能是："
    echo "  - 当前板型不匹配（需要 orangepi-4-pro / orangepi-zero3w / sun60iw2）；"
    echo "  - 没有找到 /boot/orangepiEnv.txt 或 /boot/firmware/orangepiEnv.txt；"
    echo "  - 缺少 $OVERLAY_SRC。"
fi

# 6. Calibration directory (only create; never touch an existing file).
if [ ! -d "$CAL_DIR" ]; then
    run install -d -m 0775 -g "$I2C_GROUP" "$CAL_DIR"
fi

# 7. Allow the invoking user to read the sensor without sudo.
if [ "$TARGET_USER" != "root" ] && id -u "$TARGET_USER" >/dev/null 2>&1; then
    run usermod -aG "$I2C_GROUP" "$TARGET_USER" 2>/dev/null || true
    echo "已将 $TARGET_USER 加入 $I2C_GROUP 组（重新登录后生效）"
fi

echo
echo "安装完成："
echo "  命令行   $PREFIX/bin/imu_test"
echo "  静态库   $PREFIX/lib/libechoimu.a"
echo "  头文件   $PREFIX/include/echo-imu/echo_imu.h"
echo "  校准文件 $CAL_DIR/imu_calibration.conf（不存在时由 imu_test --calibrate 生成）"
if [ "$OVERLAY_ADDED" = yes ]; then
    echo "  设备树   $OVERLAY_DIR/$OVERLAY_NAME.dtbo（重启后生效）"
fi

if [ -e "$I2C_DEV" ]; then
    ls -l "$I2C_DEV"
    echo "验证读数：sudo imu_test -n 5"
    if [ "${IMU_INSTALL_TEST:-0}" = "1" ]; then
        echo "运行安装自检 ..."
        run "$PREFIX/bin/imu_test" -n 5 || echo "自检失败：请确认传感器在位且 /dev/i2c-0 可访问"
    fi
elif [ "$OVERLAY_ADDED" = yes ]; then
    echo "提示：$I2C_DEV 尚未出现，安装的 overlay 会在重启后开启 TWI0；"
    echo "      重启后运行 sudo imu_test -n 5 验证。"
else
    echo "警告：$I2C_DEV 不存在。"
    echo "  该驱动通过 i2c-dev 访问传感器，需要内核已启用 i2c-dev 且"
    echo "  设备树中的 TWI0 已开启（本包的 overlay 未安装成功）。"
fi
