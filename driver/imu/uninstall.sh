#!/bin/bash
#
# Remove the files installed by install.sh.
#
# The calibration file /var/lib/echo-nano/imu_calibration.conf and the i2c
# group membership are deliberately kept: re-installing should not lose a
# user's calibration, and other software may use the i2c group.

set -u

cd "$(dirname "$0")" || exit 1

PREFIX="/usr/local"
I2C_GROUP="i2c"

if [ "$(id -u)" -eq 0 ]; then
    SUDO=""
else
    SUDO="sudo"
fi

run() {
    if [ -n "$SUDO" ]; then
        $SUDO "$@"
    else
        "$@"
    fi
}

echo "开始卸载 Echo Nano MPU6500 用户态 IMU 驱动"

echo "删除命令行与库 ..."
run rm -f "$PREFIX/bin/imu_test"
run rm -f "$PREFIX/lib/libechoimu.a"
run rm -rf "$PREFIX/include/echo-imu"

echo "删除 udev 规则与 i2c-dev 自动加载配置 ..."
run rm -f /etc/udev/rules.d/60-echo-imu-i2c.rules
run rm -f /etc/modules-load.d/echo-imu.conf
run udevadm control --reload-rules 2>/dev/null || true
run udevadm trigger --subsystem-match=i2c-dev 2>/dev/null || true

echo "删除设备树 overlay ..."
OVERLAY_NAME="echo-nano-mpu6500"
BOOT_ENV=""
for candidate in /boot/orangepiEnv.txt /boot/firmware/orangepiEnv.txt; do
    if [ -f "$candidate" ]; then BOOT_ENV="$candidate"; break; fi
done
if [ -n "$BOOT_ENV" ]; then
    BOOT_DIR="$(dirname "$BOOT_ENV")"
    for key in user_overlays overlays; do
        if grep -q "^$key=" "$BOOT_ENV"; then
            TMP="$BOOT_ENV.echo-imu.tmp"
            if awk -v key="$key" -v overlay="$OVERLAY_NAME" '
                $0 ~ "^" key "=" {
                    value=substr($0, length(key)+2); out=""
                    n=split(value, parts, /[[:space:]]+/)
                    for (i=1; i<=n; i++)
                        if (parts[i] != "" && parts[i] != overlay)
                            out=(out == "" ? parts[i] : out " " parts[i])
                    print key "=" out; next
                }
                { print }
            ' "$BOOT_ENV" > "$TMP"; then
                run chmod --reference="$BOOT_ENV" "$TMP" 2>/dev/null || \
                    run chmod 0644 "$TMP"
                run mv "$TMP" "$BOOT_ENV"
            fi
            run rm -f "$TMP"
        fi
    done
    run rm -f "$BOOT_DIR/overlay-user/$OVERLAY_NAME.dtbo"
    run rm -f "$BOOT_DIR/dtb/allwinner/overlay/$OVERLAY_NAME.dtbo"
    run rm -f "$BOOT_ENV.echo-imu.bak"
fi

echo
echo "卸载完成。重启后设备树 overlay 不再生效。"
echo "已保留校准文件 /var/lib/echo-nano/imu_calibration.conf 和 $I2C_GROUP 组成员关系。"
echo "如需清空校准：sudo rm -f /var/lib/echo-nano/imu_calibration.conf"
