#!/bin/bash

MODULE_DRIVER_NAME="es8311"

echo "开始卸载 ${MODULE_DRIVER_NAME} 驱动"

# 删除设备树 overlay
echo "删除设备树 overlay ..."
sudo rm -f /boot/dts/allwinner/overlays/*${MODULE_DRIVER_NAME}.dtbo

# 从 /boot/orangepiEnv.txt 中移除 overlay 配置
echo "从 /boot/orangepiEnv.txt 中移除 overlay 配置 ..."
sudo sed -i "s/\(^overlays=.*\)${MODULE_DRIVER_NAME}\( \|$\)/\1/" /boot/orangepiEnv.txt

echo "卸载完成了，请重启系统以应用更改" 