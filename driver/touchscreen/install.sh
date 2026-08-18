#!/bin/bash
MODULE_DRIVER_PREFIX="sun60i-a733-"
MODULE_DRIVER_NAME="lg-touch"

echo "开始安装 ${MODULE_DRIVER_PREFIX}${MODULE_DRIVER_NAME} 驱动"

# # 检查是否在正确的目录
# if [ ! -f "$MODULE_DRIVER_PREFIX$MODULE_DRIVER_NAME.ko" ]; then
#     echo "哎呀，找不到 $MODULE_DRIVER_PREFIX$MODULE_DRIVER_NAME.ko 文件，请确保在正确的目录中运行此脚本"
#     exit 1
# fi

# # # 复制内核模块
# echo "复制内核模块到 /lib/modules/$(uname -r)/kernel/drivers/gpu/drm/panel/ ..."
# sudo cp sw42000_touchscreen.ko.ko /lib/modules/$(uname -r)/kernel/drivers/input/touchscreen/


# 复制设备树 overlay
echo "复制设备树 overlay 到 /boot/dtb/allwinner/overlay/ ..."
sudo cp  $MODULE_DRIVER_PREFIX$MODULE_DRIVER_NAME.dtbo /boot/dtb/allwinner/overlay/

# 配置 /boot/orangepiEnv.txt
echo "配置 /boot/dtb/allwinner/overlay/ ..."

if grep -q '^overlays=' /boot/orangepiEnv.txt; then

    if ! grep -q "$MODULE_DRIVER_NAME" /boot/orangepiEnv.txt; then
        sudo sed -i "s/^overlays=\(.*\)$/overlays=\1 $MODULE_DRIVER_NAME/" /boot/orangepiEnv.txt
        echo "已添加 $MODULE_DRIVER_NAME 到 /boot/orangepiEnv.txt"
    else
        echo "$MODULE_DRIVER_NAME overlay 配置已经存在"
    fi

else
    echo "overlays= $MODULE_DRIVER_NAME" | sudo tee -a /boot/orangepiEnv.txt
    echo "已创建 overlays 配置"
fi

echo "安装完成了，请重启系统以应用更改" 