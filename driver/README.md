# driver/ — Orange Pi Zero 3W 外设驱动集

面向 **Orange Pi Zero 3W**（Allwinner A733 / sun60iw2 / T736，Linux 6.6.98，
Debian 13，aarch64）的外设驱动、设备树 overlay 与安装脚本。

```
driver/
├── disp_panel/      LG Wing 屏（Visionox RM692C9，1080x1240 AMOLED）
├── touchscreen/     LG SW42000 十点触摸（twi12，0x28）
├── Speaker_Mic/     ES8311 音频 codec（I2S0 + NS4150B + ZTS6216）
├── imu/             MPU6500 用户态 IMU 驱动 + imu_test
├── UPS/             BQ25895 充电 + BQ27220 电量计 overlay
└── tools/           辅助脚本
```

## 两条安装路径

**1. 生产路径（已验证，推荐）**：把驱动作为补丁编进内核，整镜像烧写。

```bash
cd Linux
./build.sh --check
sudo ./build.sh
```

补丁在 `Linux/userpatches/kernel/sun60iw2-current/`，按文件名 C 排序应用
（`0001-echo-ups-…` 先于 `0001-es8311-…`，再 `0002`…`0006`）。这样得到
内置的 `panel-dsi` / RM692C9 profile、SW42000、ES8311、BQ25895/BQ27220
驱动，以及随镜像生成的 6 个 overlay。

**2. 单目录安装（运行中的板子）**：每个驱动目录都能独立拷走，用
`install.sh` 安装 overlay（必要时编译模块），修改
`/boot/orangepiEnv.txt`，然后**由你手动重启**。

| 目录 | 独立安装 | 生产路径 |
| --- | --- | --- |
| `disp_panel/` | `install.sh` 安装 `lg-wing` overlay；**不安装** `.ko`（它是参考实现，见目录 README） | 补丁 `0003` + `0005` |
| `touchscreen/` | `install.sh` 安装 `lg-touch` overlay，可选安装 `sw42000_touchscreen.ko` | 补丁 `0002` + `0004` + `0006` |
| `Speaker_Mic/` | `es8311-driver/install.sh`（overlay + 模块） | 补丁 `0001-es8311-integration` |
| `imu/` | `install.sh`（overlay + 用户态工具/库） | overlay `mpu6500` |
| `UPS/` | `install.sh` 安装两个 UPS overlay（驱动须已在内核中） | UPS 补丁 `0001-echo-ups-…` |

单目录安装只对**内核里已有对应驱动**的镜像有效。例如在官方镜像上安装
UPS overlay 不会带来 BQ25895/BQ27220 驱动，必须使用 `Linux/` 编出的镜像。

## 安装脚本约定

- 需要 root；`set -Eeuo pipefail`，任何一步失败立即停止。
- overlay 安装到 `/boot/dtb/allwinner/overlay/`，并在
  `/boot/orangepiEnv.txt` 的 `overlays=` 行中按词幂等添加/删除。
- 修改前把 `orangepiEnv.txt` 和将被覆盖的 `.dtbo` 备份到
  `/var/backups/echo-driver/`（可用 `ECHO_DRIVER_BACKUP_DIR` 覆盖）。
- 缺少 `.dtbo` 时自动从同目录 `.dts` 编译：需要 `dtc`
  （`device-tree-compiler`）；DTS 含 `#include <dt-bindings/...>` 时还需要
  `cpp` 和目标内核头文件（先预处理再编译）；否则报错退出。
- **不会自动重启**；卸载只删除自己安装的文件。

## 验证等级（如实标注）

| 组件 | 静态/源码 | 打过补丁 | 编译 | 硬件 |
| --- | --- | --- | --- | --- |
| RM692C9 显示 | 与验证树一致 | 是 | 已验证镜像中编译过 | 已验证（继承） |
| SW42000 触摸 | 同上 | 是 | 是（继承） | 已验证（继承） |
| ES8311 音频 | 同上 | 是 | 是（继承） | 已验证（继承） |
| MPU6500 | 仅源码审查 | 否 | `imu_test` 预编译（继承） | 已验证（继承） |
| BQ25895/BQ27220 | 同上 | 是 | 是（继承） | 已验证（继承） |

“继承”指结果来自原构建环境中的已验证编译/硬件记录；本仓库整理时
**没有**重新编译内核或重跑硬件测试。

## 注意

- `imu/README.md` 中“内核未开启 CONFIG_IIO”的说法写于内核配置更新之前。
  当前 `Linux/` 的配置已启用 `CONFIG_IIO` + `CONFIG_INV_MPU6050_I2C`，
  但预编译的 `imu_test` 与安装脚本仍走用户态 `i2c-dev`，不构建 `.ko`。
- 预编译产物（`.ko`、`.a`、`imu_test`）不再纳入版本管理；板端可用各目录
  的 `Makefile` 重新编译（需要目标内核头文件）。
- `tools/fix-sw42000-node-address.sh` 用于修正早期 DTS 中触控节点地址
  （`touchscreen@14` → `touchscreen@28`），只改 `touchscreen/` 下的 DTS，
  改前自动备份；当前 DTS 已是 `@28`，脚本会直接报告无需修改。
