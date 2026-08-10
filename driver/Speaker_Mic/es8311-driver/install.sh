#!/bin/bash
# install.sh — ES8311 一键部署（在 Orange Pi Zero 3W 板端执行，需 root）
#
# 用法：
#   sudo ./install.sh                                  # 自动探测内核构建目录
#   sudo ./install.sh /path/to/kernel-source           # 显式指定内核源码树
#
# 流程：编译 overlay -> 编译驱动模块 -> 安装模块/overlay ->
#       配置 orangepiEnv.txt -> 默认声卡 asound.conf -> 默认音量/麦克风增益
#
# 依赖：gcc/make/dtc（缺失会自动提示）；本脚本已在 sun6.6.98 官方镜像验证
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
OVERLAY_SRC="$SCRIPT_DIR/../overlays/sun60i-a733-es8311.dts"
OVERLAY_BIN="$SCRIPT_DIR/../overlays/sun60i-a733-es8311.dtbo"
OVERLAY_DST="/boot/dtb/allwinner/overlay"
CARD="es8311soundcard"

# ---------- 内核构建目录探测 ----------
detect_kerneldir() {
    local d
    d="/lib/modules/$(uname -r)/build"
    [ -f "$d/Makefile" ] && { echo "$d"; return; }
    for d in /usr/src/linux-headers-*; do
        [ -f "$d/Makefile" ] && { echo "$d"; return; }
    done
    [ -d /usr/src/linux ] && [ -f /usr/src/linux/Makefile ] && { echo "/usr/src/linux"; return; }
    echo ""
}

if [ -n "$1" ]; then
    KERNELDIR="$1"
else
    KERNELDIR="$(detect_kerneldir)"
fi

if [ -z "$KERNELDIR" ] || [ ! -f "$KERNELDIR/Makefile" ]; then
    echo ""
    echo "============================================================"
    echo " ERROR: 未找到内核头文件/源码树，无法编译驱动模块。"
    echo "============================================================"
    echo " 已检查：/lib/modules/$(uname -r)/build、/usr/src/linux-headers-*"
    echo ""
    echo " 解决方式（任选其一）："
    echo " 方式 A：apt 安装内核头文件"
    echo "   sudo apt update && sudo apt install linux-headers-\$(uname -r)"
    echo " 方式 B：把 linux-orangepi 源码拷到板子，然后："
    echo "   zcat /proc/config.gz > ~/linux-orangepi/.config"
    echo "   cd ~/linux-orangepi && make ARCH=arm64 olddefconfig"
    echo "   make ARCH=arm64 prepare scripts"
    echo "   sudo ./install.sh ~/linux-orangepi"
    echo " 诊断：uname -r=$(uname -r)"
    echo "============================================================"
    exit 1
fi

echo "==> [1/6] 编译设备树 overlay"
if command -v dtc >/dev/null 2>&1; then
    # overlay 含 #include（GPIO 宏），需 cpp 预处理后交给 dtc
    cpp -nostdinc -I "$KERNELDIR/include" -I "$KERNELDIR/arch/arm64/boot/dts" \
        -undef -D__DTS__ -x assembler-with-cpp "$OVERLAY_SRC" \
        | dtc -@ -I dts -O dtb -o "$OVERLAY_BIN" -
    echo "  生成 $OVERLAY_BIN"
else
    echo "  未找到 dtc，请先安装：sudo apt install device-tree-compiler"
    exit 1
fi

echo "==> [2/6] 编译 ES8311 驱动模块 (KERNELDIR=$KERNELDIR)"
cd "$SCRIPT_DIR/../es8311-driver"
make KERNELDIR="$KERNELDIR" clean >/dev/null 2>&1 || true
make KERNELDIR="$KERNELDIR" modules
[ -f es8311.ko ] || { echo "ERROR: es8311.ko 未生成，编译失败"; exit 1; }

echo "==> [3/6] 安装模块并启用开机自动加载"
make KERNELDIR="$KERNELDIR" modules_install
depmod -a
echo "es8311" > /etc/modules-load.d/es8311.conf
# 注：overlay 生效后，设备树 of 匹配也会自动加载 es8311 模块（双保险）

echo "==> [4/6] 安装 overlay 并配置 orangepiEnv.txt"
mkdir -p "$OVERLAY_DST"
cp -v "$OVERLAY_BIN" "$OVERLAY_DST/"
if [ -f /boot/orangepiEnv.txt ]; then
    # 已有 overlays= 行则空格追加 es8311，否则新增
    if grep -q '^overlays=' /boot/orangepiEnv.txt; then
        grep -q 'es8311' /boot/orangepiEnv.txt \
            || sed -i 's/^overlays=\(.*\)$/overlays=\1 es8311/' /boot/orangepiEnv.txt
    else
        echo 'overlays=es8311' >> /boot/orangepiEnv.txt
    fi
    grep '^overlays' /boot/orangepiEnv.txt
elif [ -f /boot/extlinux/extlinux.conf ]; then
    echo "  未找到 orangepiEnv.txt，请在 extlinux.conf 手动添加："
    echo "    fdtoverlays /dtb/allwinner/overlay/sun60i-a733-es8311.dtbo"
fi

echo "==> [5/6] 配置默认声卡 /etc/asound.conf"
cat > /etc/asound.conf << EOF
pcm.!default {
    type hw
    card $CARD
    device 0
}
ctl.!default {
    type hw
    card $CARD
}
EOF
cat /etc/asound.conf

echo "==> [6/6] 配置默认音量（播放 80%、麦克风增益 24dB）"
# 若声卡已存在（重启过）则立即生效并保存；否则重启后由 verify.sh 设置
if aplay -l 2>/dev/null | grep -q "$CARD"; then
    amixer -c 1 sset DAC 80% >/dev/null 2>&1 || true
    amixer -c 1 sset ADC 85% >/dev/null 2>&1 || true
    amixer -c 1 sset 'ADC PGA Gain' 24dB >/dev/null 2>&1 || true
    alsactl store
    echo "  音量已设置并保存"
else
    echo "  声卡尚未出现（需重启），音量设置将在重启后由 verify.sh 自动完成"
fi

echo "==> [7/7] 配置 PulseAudio 麦克风输入源（应用里显示模拟麦克风）"
if [ -f /etc/pulse/default.pa ]; then
    grep -q 'es8311_mic' /etc/pulse/default.pa 2>/dev/null || cat >> /etc/pulse/default.pa << EOF

# ES8311 麦克风输入源
load-module module-alsa-source device=hw:1,0 source_name=es8311_mic
set-default-source es8311_mic
EOF
    echo "  已写入 /etc/pulse/default.pa（es8311_mic 输入源）"
    grep -n 'es8311_mic' /etc/pulse/default.pa
else
    echo "  未找到 /etc/pulse/default.pa，跳过 PulseAudio 配置"
fi

echo ""
echo "============================================================"
echo " 部署完成！请重启板子使 overlay 生效："
echo "   sudo reboot"
echo " 重启后执行（自动设音量 + 保存 + 验证）："
echo "   sudo $SCRIPT_DIR/verify.sh"
echo "============================================================"
