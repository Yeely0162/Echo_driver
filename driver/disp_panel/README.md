# disp_panel/ — LG Wing 屏幕（Visionox RM692C9）

Orange Pi Zero 3W 接 LG Wing 主屏：**Visionox G1392FH101GG-003，
RM692C9 驱动 IC，3.92 英寸 1080x1240 AMOLED，4-lane MIPI DSI**。

```
disp_panel/
├── sun60i-a733-lg-wing.dts   设备树 overlay 源文件
├── sun60i-a733-lg-wing.c     独立参考驱动（旧 API，非生产路径）
├── Makefile                  编译参考模块 + overlay
├── install.sh                安装 overlay（不会安装 .ko）
├── uninstall.sh              移除 overlay 与 overlays= 条目
└── README.md
```

## 生产路径（已验证）

实际验证过的显示方案在 `Linux/` 的补丁里，**不是**本目录的 `.ko`：

| 补丁 | 作用 |
| --- | --- |
| `0003-zero3w-rm692c9-panel.patch` | 在 BSP 的 `panel-dsi`（`bsp/drivers/drm/panel/panel-dsi.c`）中加入 RM692C9 匹配数据；亮度改由 DCS `0x51` 背光控制，支持 HBM/AOD |
| `0005-zero3w-lg-wing-overlay.patch` | 校验后的 `sun60i-a733-lg-wing.dts` overlay，随镜像编译成 `.dtbo` |

因此：

```bash
cd Linux
sudo ./build.sh              # 镜像中已内置驱动和 overlay
```

overlay 在 `/boot/orangepiEnv.txt` 里通过 `overlays=` 启用（镜像默认
`overlays=i2c0 ups-bq25895 ups-bq27220 lg-wing lg-touch` 一类形式，按实际
bootenv 为准）。

## 单独安装（运行中的板子）

```bash
cd driver/disp_panel
sudo ./install.sh
# 手动重启
```

脚本会：

1. 检查板型（`/proc/device-tree/compatible` 含 `sun60iw2`/`orangepi-zero3w`，
   不符只警告）；
2. 确认 `sun60i-a733-lg-wing.dtbo` 存在，缺失时用 `dtc` 从 `.dts` 编译；
3. 备份 `/boot/orangepiEnv.txt` 到 `/var/backups/echo-driver/`；
4. 安装 `.dtbo` 到 `/boot/dtb/allwinner/overlay/`，并把 `lg-wing` 幂等
   加入 `overlays=`；
5. **不重启**，只打印提示。

卸载：

```bash
sudo ./uninstall.sh          # 删除 dtbo + overlays= 条目，需手动重启
```

> 单独安装只在**内核已包含 RM692C9 profile**（即用 `Linux/` 构建的镜像）
> 的板子上才能点亮屏幕。官方原版镜像没有该 profile，overlay 加载后屏幕
> 仍不会工作。

## 关于 sun60i-a733-lg-wing.c（参考实现）

- 这是一个独立的 MIPI DSI 面板模块，`of_match` 为 `visionox,rm692c9`
  （`MODULE_DESCRIPTION` 见文件尾部）。
- 当前 overlay 的 `panel` 节点由内置 `allwinner,virtual-panel` 绑定，
  `dsi_panel` 节点由 `allwinner,panel-dsi` 绑定；因此该 `.ko` 在生产配置
  中不会被 probe，`install.sh` 也不安装它。
- 它依赖 6.6.98 目标内核头文件（`/lib/modules/$(uname -r)/build`）；
  在别的内核版本上编译或加载没有保证。Makefile 中的注释也说明了原因：
  树莓派 5 移植版使用了 6.12+ 的 `mipi_dsi_multi_*` API，不能用于本内核。
- 仅供对照/实验：

```bash
make                 # 编译 .ko 和 .dtbo（需要目标内核头）
make install         # 仅安装模块到 /lib/modules/.../extra（实验）
```

## 设备树要点

overlay（`sun60i-a733-lg-wing.dts`）打开 `dsi1combophy`、`dsi1`、`dlcd1`，
把 `panel` 节点设为 `visionox,rm692c9` + `allwinner,virtual-panel`，把
`dsi_panel` 节点设为 `allwinner,panel-dsi`，并给出：

- 供电：`power0-supply = <&reg_dc1sw1>`、`power1-supply = <&reg_bldo2>`
- 使能/复位：PJ22 / PJ23，`reset-num = 1`、`reset-delay-ms = 20`
- 时序：87.4 MHz，1080x1240，4 lane
- 关闭板载 `backlight0` 与 `pwm1_7`，避免与 DCS 背光冲突

## 验证状态

- 显示、DCS `0x51` 亮度、HBM、AOD：**已在硬件上验证**（继承自原构建
  环境的记录）。
- 本目录的源码与那份验证树逐字节一致。
- 本次整理**未重新编译内核**、未重跑显示测试。

## 回退

1. `sudo ./uninstall.sh`（或手动删除 `/boot/dtb/allwinner/overlay/`
   下的 `sun60i-a733-lg-wing.dtbo`，并从 `overlays=` 去掉 `lg-wing`）。
2. 需要恢复 bootenv 时，用 `/var/backups/echo-driver/` 中对应的
   `orangepiEnv.txt.*.bak` 手动覆盖。
3. 重启后若黑屏，用串口确认 overlay 是否加载：

```sh
cat /proc/device-tree/compatible
dmesg | grep -iE 'panel|dsi|rm692'
```
