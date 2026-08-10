#!/bin/bash
# verify.sh — ES8311 声卡验证脚本（在板端执行）
set -e

echo "===== [1/6] 设备树节点 ====="
if ls /proc/device-tree/ 2>/dev/null | grep -qi es8311; then
    echo "OK: 找到 es8311 设备树节点"
    find /proc/device-tree -name "*es8311*" | head -5
else
    echo "FAIL: 未找到 es8311 节点！overlay 可能未加载。"
    echo "  检查：/boot/orangepiEnv.txt 的 overlays 行、/boot/dtb/allwinner/overlay/ 文件"
fi

echo ""
echo "===== [2/6] 内核日志 ====="
sudo dmesg | grep -i es8311 | tail -10 || echo "（无 es8311 日志）"

echo ""
echo "===== [3/6] 声卡设备 ====="
echo "-- aplay -l --"
aplay -l 2>&1 || true
echo "-- arecord -l --"
arecord -l 2>&1 || true

CARD=$(aplay -l 2>/dev/null | grep -i es8311 | grep -o 'card [0-9]*' | head -1 | awk '{print $2}')
if [ -z "$CARD" ]; then
    echo "未找到 es8311 声卡。请检查驱动是否加载：lsmod | grep es8311"
    exit 1
fi
echo "检测到声卡 card$CARD"

echo ""
echo "===== [4/6] 混音器控件 ====="
amixer -c "$CARD" scontrols
echo "-- 音量状态 --"
amixer -c "$CARD" sget DAC 2>/dev/null | grep Mono || true
amixer -c "$CARD" sget ADC 2>/dev/null | grep Mono || true
amixer -c "$CARD" sget 'ADC PGA Gain' 2>/dev/null | grep Item0 || true
# 音量自动设置：若 DAC/ADC 为 0（未配置过）则设置默认并保存
VOL=$(amixer -c "$CARD" sget DAC 2>/dev/null | grep -o '\[[0-9]*%\]' | head -1 | tr -d '[]%')
if [ -z "$VOL" ] || [ "$VOL" = "0" ]; then
    echo "-- 检测到音量为 0，设置默认并保存 --"
    amixer -c "$CARD" sset DAC 80% >/dev/null 2>&1 || true
    amixer -c "$CARD" sset ADC 85% >/dev/null 2>&1 || true
    amixer -c "$CARD" sset 'ADC PGA Gain' 24dB >/dev/null 2>&1 || true
    sudo alsactl store
    echo "  已设置并保存（DAC 80%、ADC 85%、PGA 24dB）"
fi

echo ""
echo "===== [5/6] 放音测试（1kHz 正弦 4 秒，请听喇叭） ===="
speaker-test -D "hw:$CARD,0" -c 2 -t sine -f 1000 -l 1 -p 4 2>&1 | tail -6 || true

echo ""
echo "===== [6/6] 录音测试（5 秒，请对着麦克风说话） ===="
arecord -D "hw:$CARD,0" -d 5 -f S16_LE -r 48000 -c 2 /tmp/es8311_mic.wav 2>&1 || true
ls -l /tmp/es8311_mic.wav 2>/dev/null || echo "录音失败"
echo "-- 回放录音（请听喇叭） --"
aplay -D "hw:$CARD,0" /tmp/es8311_mic.wav 2>&1 || true
echo ""
echo "===== 完成 ====="
echo "提示：若放音/录音无声，检查："
echo "  1) 录音用 48000Hz（-r 48000），44.1k 系采样率全志平台不支持"
echo "  2) 喇叭是否插在 WAFER-GH1.25-2P 座子"
echo "  3) NS4150B 的 SYS_5V 供电、PB0(AMP_EN) 电平（播放时应为高）"
echo "  4) 播放时万用表量 ES8311 OUTP/OUTN 与 NS4150B IN+/IN- 有无交流信号"
