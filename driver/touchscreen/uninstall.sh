#!/bin/bash
MODULE_DRIVER_PREFIX="sun60i-a733-"
MODULE_DRIVER_NAME="lg-touch"

echo "开始卸载 ${MODULE_DRIVER_NAME} 驱动"

# # # 删除内核模块
# echo "删除内核 /lib/modules/$(uname -r)/kernel/drivers/input/touchscreen/ ..."
# sudo rm -f sw42000_touchscreen.ko /lib/modules/$(uname -r)/kernel/drivers/input/touchscreen/


# 删除设备树 overlay
echo "删除设备树 overlay ..."
sudo rm -f /boot/dts/allwinner/overlays/$MODULE_DRIVER_PREFIX$MODULE_DRIVER_NAME.dtbo

# 从 /boot/orangepiEnv.txt 中移除 overlay 配置
echo "从 /boot/orangepiEnv.txt 中移除 overlay 配置 ..."
sudo sed -i "s/\(^overlays=.*\)${MODULE_DRIVER_NAME}\( \|$\)/\1/" /boot/orangepiEnv.txt

echo "卸载完成了喵，请重启系统以应用更改喵~" 