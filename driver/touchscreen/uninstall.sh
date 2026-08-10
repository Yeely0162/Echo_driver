#!/bin/bash

MODULE_DRIVER_NAME="lg-touch"

echo "开始卸载 ${MODULE_DRIVER_NAME} 驱动喵"

# 删除设备树 overlay
echo "删除设备树 overlay ..."
sudo rm -f /boot/dts/allwinner/overlays/*${MODULE_DRIVER_NAME}.dtbo

# 从 /boot/orangepiEnv.txt 中移除 overlay 配置
echo "从 /boot/orangepiEnv.txt 中移除 overlay 配置 ..."
sudo sed -i "/dtoverlay=$MODULE_DRIVER_NAME/d" /boot/orangepiEnv.txt

echo "卸载完成了喵，请重启系统以应用更改喵~" 