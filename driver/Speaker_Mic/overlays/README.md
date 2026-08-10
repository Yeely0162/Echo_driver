# ES8311 Overlay 编译与安装说明（Orange Pi Zero 3W / sun60iw2）

## 1. 编译 overlay

方法 A：独立 dtc（板端，需先 `apt install device-tree-compiler`）

```bash
dtc -@ -I dts -O dtb -o sun60iw2-es8311.dtbo sun60iw2-es8311.dts
```

方法 B：内核构建体系（推荐，与官方 overlay 一致）

```bash
# 在 linux-orangepi 源码树：
cp overlays/sun60iw2-es8311.dts arch/arm64/boot/dts/allwinner/overlay/
# 在 arch/arm64/boot/dts/allwinner/overlay/Makefile 的 dtbo- 列表末尾加：
#   sun60iw2-es8311.dtbo \
make ARCH=arm64 dtbs
# 产物：arch/arm64/boot/dts/allwinner/overlay/sun60iw2-es8311.dtbo
```

## 2. 安装 overlay（Orange Pi 官方镜像）

官方镜像的 U-Boot 支持从 `/boot/dtb/allwinner/overlay/` 加载 .dtbo。
将 .dtbo 复制到板子：

```bash
sudo cp sun60iw2-es8311.dtbo /boot/dtb/allwinner/overlay/
# 若你的镜像路径不同（/boot/dtb/ 或 /boot/dtb-6.6-sun60iw2/），按实际调整
```

启用方式（Orange Pi 官方镜像通常用 extlinux）：

```bash
# 1) 编辑 /boot/extlinux/extlinux.conf，在 kernel 行后追加：
#    fdtoverlays /dtb/allwinner/overlay/sun60iw2-es8311.dtbo
#    例如：
#    fdtoverlays /dtb/allwinner/overlay/sun60iw2-es8311.dtbo
#
# 2) 或使用 /boot/armbianEnv.txt（若为 Armbian 系）：
#    overlays=es8311    # overlay 名不带 .dtbo 后缀
```

重启后验证：

```bash
ls /proc/device-tree/ | grep es8311        # codec 节点已叠加
cat /proc/device-tree/soc/twi7/es8311@18/compatible
```

## 3. 编译并加载 ES8311 驱动模块

在板子（或装有内核头的 Linux 环境）执行：

```bash
cd es8311-driver
make KERNELDIR=/lib/modules/$(uname -r)/build
sudo insmod es8311.ko
# 或安装到模块目录并设置开机加载：
sudo make KERNELDIR=/lib/modules/$(uname -r)/build modules_install
echo "es8311" | sudo tee /etc/modules-load.d/es8311.conf
```

预期 dmesg：

```
es8311 0-0018: ES8311 I2C probe ok (addr 0x18)
es8311 0-0018: chip id: 0x.. 0x.. ver 0x..
es8311-soundcard: ES8311 HiFi <-> 0-... mapping ok
```

## 4. 验证声卡

```bash
aplay -l          # 应出现 es8311-soundcard 的 playback 设备
arecord -l        # 应出现 capture 设备
speaker-test -D hw:0,0 -c 2 -t wav   # 放音测试
arecord -d 5 -f cd /tmp/test.wav     # 录音测试
aplay /tmp/test.wav                  # 回放录音
```

## 5. 硬件连接（已按原理图确认，与官方 i2s0 pinctrl 一致）

- **I2C**：twi0（PB2/PB3），ES8311 地址 0x18（CE=GND）
- **I2S0**：SCLK←PB5、LRCK←PB6、DSDIN←PB7（PCM_I2S0_DOUT）、ASDOUT→PB8（PCM_I2S0_DIN）
- **MCLK**：PB4（i2s0_mclk），256Fs = 11.2896M/12.288M
- **功放 NS4150B EN**：PB0（pa-gpios，驱动播放自动开/停止自动关）
- **麦克风**：MIC1P 单端（ZTS6216）；**扬声器**：OUTP/OUTN 差分 → NS4150B

注意事项：
- overlay 已禁用官方 ac101（s_twi2 上）并覆盖 i2s0 的 codec 绑定。
- 官方 i2s0_cpu 的 `mclk-fs=<2>`（22.5792M/24.576M）已被覆盖为 `<1>`
  （ES8311 时钟系数表只支持 11.2896M/12.288M 档）。
- 若你的硬件 CE 拉高（地址 0x19），修改 overlay 中 `reg = <0x19>`。
- 麦克风若改为差分接法（MIC1N 也接），无需改配置（DAPM 通路已含 MIC1N）。
