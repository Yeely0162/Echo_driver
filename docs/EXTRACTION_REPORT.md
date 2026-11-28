# Echo_Driver 提取报告

- 报告日期：2026-11-29
- 提取对象：`/media/yeely/Linux_Expand/orangepi/orangepi-build`
  （**只读**，未做任何写入）
- 输出仓库：`/media/yeely/Linux_Expand/Echo_driver`
- 目标板：Orange Pi Zero 3W（Allwinner A733 / sun60iw2 / T736），Linux 6.6.98

本报告记录：原始环境取证、每个改动的来源与去向、补丁清单、内核配置增量、
验证等级、排除项和未知项。所有“已验证”结论都区分**本次实际执行**与
**继承自原环境**。

## 1. 原构建环境取证

取证方式：只使用 `git --no-optional-locks ... status/diff/log`、`grep`、
`sha256sum`、`git archive` 等只读操作。

### 1.1 orangepi-build

| 项 | 值 |
| --- | --- |
| 路径 | `/media/yeely/Linux_Expand/orangepi/orangepi-build` |
| remote | `https://ghfast.top/https://github.com/orangepi-xunlong/orangepi-build.git` |
| 分支 / HEAD | `next` / `a95129b`（2026-09-28） |
| 已验证构建所用提交 | `bdba421`（2026-06-29，`a95129b` 的前 2 个提交，见旧 BUILD-LOCK） |
| 已跟踪文件改动 | **1 个**：`external/config/kernel/linux-sun60iw2-current-a733.config` |
| 未跟踪条目 | 17 个：`README-INTEGRATION.md`、`_backup/`、`review/`、多个 `*.bak.*`、一个 Chrome deb |

结论：orangepi-build 本身几乎没有改动，所有驱动工作都在它拉取的内核
源码树里。

### 1.2 内核源码树

| 项 | 值 |
| --- | --- |
| 路径 | `.../orangepi-build/kernel/orange-pi-6.6-sun60iw2` |
| 分支 / HEAD | detached / `2ac08e8c7cdc28abbdc5c9a9dd812f887ae9c79f`（2026-09-17，与 `origin/orange-pi-6.6-sun60iw2` 一致） |
| 已跟踪文件改动 | **12 个** |
| 未跟踪文件 | **13 个**（6 个新 overlay DTS、6 个新驱动源文件、1 个 `Makefile.orig` 备份） |
| 补丁来源 | `.../orangepi-build/userpatches/kernel/sun60iw2-current/`（被 .gitignore 忽略） |

12 + 13 个改动中：

- 23 个属于本项目（7 个补丁可完整复现）；
- 1 个（`bsp/modules/gpu/.../config_kernel.mk`）属于无关的 PowerVR 验证；
- 1 个（`overlay/Makefile.orig`）是备份文件。

## 2. 提取结果

```
Echo_driver/
├── Linux/
│   ├── build.sh                      orangepi-build 包装器（子模块 / 缓存双模式）
│   ├── BUILD-LOCK.md                 pin、哈希、验证状态
│   ├── README.md                     构建说明
│   ├── userpatches/
│   │   ├── config-echo.conf          构建 profile
│   │   ├── lib.config                内核 commit pin
│   │   ├── bootenv/sun60iw2.txt
│   │   ├── linux-sun60iw2-current-a733.config
│   │   └── kernel/sun60iw2-current/
│   │       ├── 0001-echo-ups-bq27220-bq25895-ship-mode.patch
│   │       └── board_orangepizero3w/0001..0006*.patch
│   └── orangepi-build/               Git 子模块（官方，固定 bdba421）
├── driver/                           板端驱动、overlay、独立安装脚本
├── docs/EXTRACTION_REPORT.md         本文件
└── README.md
```

## 3. 来源清单

状态说明：`M` = 已跟踪文件被修改；`??` = 新文件/未跟踪；
`ignored` = 被 .gitignore 忽略但实际存在。

### 3.1 orangepi-build

| 原始路径 | 状态 | 用途 | 提取 | 目标 |
| --- | --- | --- | --- | --- |
| `external/config/kernel/linux-sun60iw2-current-a733.config` | M | A733 内核配置 | 是（最小增量） | `Linux/userpatches/linux-sun60iw2-current-a733.config` |
| `userpatches/kernel/sun60iw2-current/0001-echo-ups-…patch` | ignored | UPS 驱动补丁 | 是（已修正） | `Linux/userpatches/kernel/sun60iw2-current/` |
| `userpatches/kernel/sun60iw2-current/board_orangepizero3w/0001..0006*.patch` | ignored | 板级补丁 | 是 | 同上 `board_orangepizero3w/` |
| `userpatches/bootenv/sun60iw2.txt` | ignored | bootenv（overlays=） | 是 | `Linux/userpatches/bootenv/sun60iw2.txt` |
| `userpatches/drivers/orangepizero3w/`（disp_panel、touchscreen、imu、Speaker_Mic、tools、README） | ignored | 板端驱动源码/脚本 | 是 | `driver/`（目录名按本项目约定） |

### 3.2 内核源码树

| 原始路径（相对内核根） | 状态 | 用途 | 提取 | 目标 |
| --- | --- | --- | --- | --- |
| `arch/arm64/boot/dts/allwinner/overlay/Makefile` | M | 注册新 overlay | 是 | 补丁 UPS + `0004` |
| `arch/arm64/boot/dts/allwinner/overlay/sun60i-a733-es8311.dts` | ?? | ES8311 overlay | 是 | `0004`；`driver/Speaker_Mic/overlays/` |
| `arch/arm64/boot/dts/allwinner/overlay/sun60i-a733-lg-touch.dts` | ?? | SW42000 overlay | 是 | `0004`；`driver/touchscreen/` |
| `arch/arm64/boot/dts/allwinner/overlay/sun60i-a733-lg-wing.dts` | ?? | RM692C9 overlay | 是 | `0004` + `0005`；`driver/disp_panel/` |
| `arch/arm64/boot/dts/allwinner/overlay/sun60i-a733-mpu6500.dts` | ?? | MPU6500 overlay | 是 | `0004`（`driver/imu/` 另有独立包变体 `echo-nano-mpu6500.dts`） |
| `arch/arm64/boot/dts/allwinner/overlay/sun60i-a733-ups-bq25895.dts` | ?? | BQ25895 overlay | 是 | UPS 补丁；`driver/UPS/` |
| `arch/arm64/boot/dts/allwinner/overlay/sun60i-a733-ups-bq27220.dts` | ?? | BQ27220 overlay | 是 | UPS 补丁；`driver/UPS/` |
| `bsp/drivers/drm/panel/panel-dsi.c` | M | RM692C9 profile、DCS 0x51 背光、HBM/AOD | 是 | `0003` |
| `bsp/drivers/drm/panel/panel-dsi.h` | M | 同上 | 是 | `0003` |
| `bsp/drivers/drm/sunxi_drm_dsi.c` | M | DSI 适配 | 是 | `0003` |
| `bsp/drivers/sound/codecs/Kconfig` | M | ES8311 注册 | 是 | `0001-es8311-integration` |
| `bsp/drivers/sound/codecs/Makefile` | M | 同上 | 是 | `0001-es8311-integration` |
| `bsp/drivers/sound/codecs/es8311.c` | ?? | ES8311 codec 驱动 | 是 | 补丁；`driver/Speaker_Mic/es8311-driver/`（已从验证树刷新） |
| `bsp/drivers/sound/codecs/es8311.h` | ?? | 寄存器/分频定义 | 是 | 同上 |
| `drivers/input/touchscreen/Kconfig` | M | SW42000 注册 | 是 | `0002` |
| `drivers/input/touchscreen/Makefile` | M | 同上 | 是 | `0002` |
| `drivers/input/touchscreen/sw42000_touchscreen.c` | ?? | SW42000 驱动 | 是 | `0002` + `0006`；`driver/touchscreen/` |
| `drivers/input/touchscreen/sw42000_touchscreen.h` | ?? | 协议定义 | 是 | 同上 |
| `drivers/power/supply/Kconfig` | M | BQ25890/BQ27220 注册 | 是 | UPS 补丁 |
| `drivers/power/supply/Makefile` | M | 同上 | 是 | UPS 补丁 |
| `drivers/power/supply/bq25890_charger.c` | M | BQ25895 + Ship Mode | 是 | UPS 补丁 |
| `drivers/power/supply/bq27220.c` | ?? | 原生 BQ27220 驱动 | 是 | UPS 补丁 |
| `include/linux/power/bq27220.h` | ?? | 寄存器/Data Memory 定义 | 是 | UPS 补丁 |
| `bsp/modules/gpu/img-bxm/.../config_kernel.mk` | M | PowerVR 验证，与本项目无关 | **否** | — |
| `arch/arm64/boot/dts/allwinner/overlay/Makefile.orig` | ?? | 备份 | **否** | — |

## 4. 补丁清单

应用顺序 = orangepi-build `advanced_patch` 的行为：收集所有目录中的
`*.patch`，按 **basename 的 C locale 排序**后逐个 `patch -p1`。
因此 `0001-echo-ups-…` 先于 `0001-es8311-…`。

| # | 文件 | sha256 |
| --- | --- | --- |
| 1 | `0001-echo-ups-bq27220-bq25895-ship-mode.patch` | `ec8f75f86add4a9a1d53bae02547e47ee72ca0d8d8bf95a09dbda7fd48f3a608` |
| 2 | `board_orangepizero3w/0001-es8311-integration.patch` | `05380b0d33f0af914772faf08a7555bd0415772aa65e45eac3f5d7694870a5cf` |
| 3 | `board_orangepizero3w/0002-sw42000-integration.patch` | `c3a611b13e223ea91f70132941fa97202ec152f4885317f5b679f1d979bea75f` |
| 4 | `board_orangepizero3w/0003-zero3w-rm692c9-panel.patch` | `6a5d00612d86c51dd1d2f49ec2b3a7664db799ad3f665ad5b07acddf4575c51e` |
| 5 | `board_orangepizero3w/0004-zero3w-device-tree.patch` | `32fe1a7e49d71dfe07a0c131a498f4ba477e38f97a1d3dbe20a90a074173ec12` |
| 6 | `board_orangepizero3w/0005-zero3w-lg-wing-overlay.patch` | `53f8ca33d9eed49b1968718a387ea54fe50a8d4e96a682bc4ecb60a675beaf0a` |
| 7 | `board_orangepizero3w/0006-zero3w-sw42000-polling.patch` | `e9ad8ee3866fde642ef5ef4ffe01a834b5dc30ce40b4d27699bf1369f1ba2f32` |

依赖/顺序：

- UPS 补丁与 `0004` 都改 `overlay/Makefile`，必须按上述顺序；
- `0006` 修改 `0002` 引入的 `sw42000_touchscreen.c`，必须在 `0002` 之后；
- `0005` 修改 `0004` 创建的 `sun60i-a733-lg-wing.dts`，必须在 `0004` 之后。

## 5. 内核配置增量

文件：`Linux/userpatches/linux-sun60iw2-current-a733.config`
sha256：`4cbd7779f0379ba733e65ee23527601c474d3a39c64a8044d9cd7965fdf02887`

新增/替换 10 行（净 +8）：

```text
CONFIG_SND_SOC_ES8311=y
CONFIG_TOUCHSCREEN_SW42000=y
CONFIG_IIO=y
CONFIG_IIO_BUFFER=y
CONFIG_IIO_KFIFO_BUF=y
CONFIG_IIO_TRIGGERED_BUFFER=y
CONFIG_IIO_TRIGGER=y
CONFIG_INV_MPU6050_IIO=y
CONFIG_INV_MPU6050_I2C=y
# CONFIG_INV_MPU6050_SPI is not set
```

理由：原提交的配置没有这些选项，驱动即使打上补丁也不会被编译。
原环境配置还包含约 597 行与 GPU/PowerVR 验证相关的漂移，**未导入**，
以保持本次改动可审计。

## 6. 修正与偏差记录

整理过程中对来源内容做了以下**有据可查**的修正：

1. **UPS 补丁重新生成**（仓库旧副本 `e7bef29b…` → 现文件 `ec8f75f8…`）：
   仓库中先前提交的副本与验证树不一致：

   - 缺少 `bq25890_irq-gpios = <&pio 4 12 1>;`（overlay 少了中断引脚配置）；
   - 含 3 个 `bq27xxx_*` 文件的过时 hunk。验证树中并未采用
     （原生 `bq27220.c` 取代了旧 bq27xxx 路径）；若保留，`ti,bq27220`
     会同时匹配两个驱动，存在绑定冲突风险；
   - 含验证树中不存在、也未被任何 Makefile 引用的板级 DTS
     `arch/arm64/boot/dts/allwinner/sun60i-a733-ups-bq27220.dts`。

   现文件由验证树重新生成。原环境
   `orangepi-build/userpatches/.../0001-echo-ups-….patch`
   （sha256 `7cc6a179…`，2026-10-16）的内容已经正确，与现文件**语义等价**，
   差异只有 10 行 git 元数据（`index` 行与 hunk 上下文）。
2. **刷新过期副本**：
   - `driver/Speaker_Mic/es8311-driver/es8311.c` → 与验证树一致
     （sha256 `75ffe8f9…`，去掉了未经验证的 ALC/NG/HPF/DRC 控件）；
   - `driver/UPS/sun60i-a733-ups-bq25895.dts` → 与验证树一致
     （sha256 `bbd454fb…`，含 IRQ GPIO）。
3. **重写安装脚本**：原脚本存在卸载路径拼写错误
   （`/boot/dts/allwinner/overlays/`）、无备份、无条件 `sed`、无错误处理、
   会重复添加 overlay。新脚本统一为：`set -Eeuo pipefail`、root 检查、
   板型软检查、dtc 自动编译、时间戳备份、按词幂等编辑 `overlays=`、
   不自动重启。
4. **触摸屏 overlay 构建修正**：`sun60i-a733-lg-touch.dts` 使用
   `#include <dt-bindings/gpio/gpio.h>`，`dtc` 本身不展开 `#include`
   （实测 host dtc 1.6.1 / 1.4.2 均报语法错误）。`Makefile` 与
   `install.sh` 改为先用 `cpp -nostdinc ... -I <kernel>/include` 预处理，
   再交给 `dtc -@`。`disp_panel` 与 UPS 的 DTS 没有 `#include`，仍可直接
   `dtc` 编译。
5. **`driver/imu` 保持原样**：`echo-nano-mpu6500.dts` 与内核 overlay
   `sun60i-a733-mpu6500.dts` 只有注释块不同（34 行，节点内容逐行一致）。
   该目录自带预编译的 `echo-nano-mpu6500.dtbo`，只改 DTS 而不重编 dtbo
   反而会造成源码与产物不一致，因此未做“刷新”。
6. **`.gitignore` 偏差**：计划中写的是忽略所有 `*.dtbo`；实际保留了
   `driver/imu/echo-nano-mpu6500.dtbo`（该目录的 README 明确把预编译
   overlay 作为可独立安装包的一部分），只忽略 `disp_panel/`、
   `touchscreen/`、`UPS/` 下由 `make`/`install.sh` 生成的 `.dtbo`。

## 7. 验证矩阵

| 检查 | 方法 | 结果 |
| --- | --- | --- |
| 补丁可应用 | 对 `git archive 2ac08e8c7` 的干净树依次 `patch -p1 -N` | 7/7 exit 0；`0004` 的 Makefile hunk 因前序补丁有 offset/fuzz 2，结果正确 |
| 补丁结果一致 | 逐文件 `cmp` 与验证树对比 | **23/23 字节一致** |
| 补丁覆盖完整性 | 补丁文件集合 vs 验证树改动集合 | 差集仅 PowerVR `config_kernel.mk` 与 `Makefile.orig`（均有意排除） |
| `bq27xxx` 无副作用 | 干净树应用后与 HEAD 对比 | 3 个文件保持不变 |
| 内核配置 | `grep` 必需选项 | 全部存在 |
| 构建输入 | `Linux/build.sh --check` | 通过（不构建） |
| 脚本语法 | `bash -n` | 通过（全部 install/uninstall/build/tools 脚本） |
| 安装脚本逻辑 | `unshare -r` + 临时 `OVERLAY_DIR`/`ENV_FILE` 端到端 | 通过：重复安装幂等、`overlays=` 无重复、卸载恢复、无 `overlays=` 行时自动创建 |
| DTS 编译 | `cpp` + `dtc -@` 到 `/tmp` | 6/6 通过（`touchscreen`、ES8311 依赖 `#include`，必须先 cpp） |
| 驱动源码 | 与验证树 `cmp` | 9/10 字节一致；`driver/imu/echo-nano-mpu6500.dts` 仅注释块差异（见 §6） |
| 内核编译 | — | **未在本仓库重新执行**（继承原环境结果） |
| 硬件 | — | **未在本仓库重新执行**（继承原环境结果） |

继承的硬件验证记录（来自原环境 BUILD-LOCK 与项目记录）：

- RM692C9：显示、DCS 0x51 亮度、HBM、AOD；
- SW42000：十点触摸，16 ms 轮询；
- ES8311：声卡/扬声器/麦克风；
- MPU6500：`WHO_AM_I=0x70`、采样与姿态；
- BQ27220：Data Memory 目标 `0x929F`、3000 mAh、校验 PASS=11 WARN=0 FAIL=0；
- BQ25895：Ship Mode。

## 8. 未提取 / 排除项

| 项 | 原因 |
| --- | --- |
| `bsp/modules/gpu/.../config_kernel.mk` | PowerVR 验证工作，与本项目驱动无关 |
| `overlay/Makefile.orig`、所有 `*.bak.*`、`_backup/`、`review/` | 本地备份/实验产物 |
| `README-INTEGRATION.md` | 原环境的集成笔记，内容已并入本报告与 README |
| `external/cache/debs/...chrome...deb` | 构建缓存 |
| `*.ko`、`*.a`、`imu_test` | 编译产物，不纳入版本管理 |
| 已验证镜像 | 体积大，未放入仓库；镜像名记录在 Linux/README |
| `driver/disp_panel/sun60i-a733-lg-wing.ko` | `git rm --cached`，文件保留在磁盘但不再跟踪 |

## 9. 未知项与风险

- 原验证镜像的确切构建时间/命令只有 BUILD-LOCK 记录，没有完整日志。
  本仓库固定 orangepi-build `bdba421` 与内核 `2ac08e8c7`，与该记录一致；
  但原环境后来已前进到 `a95129b`，**不要**用原环境当前 HEAD 重新构建后
  当作同一镜像。
- BQ27220 Data Memory 的烧写/校验流程未包含在仓库中（需要 TI 工具）。
- `driver/imu/README.md` 写于内核启用 IIO 之前，其中“CONFIG_IIO is not set”
  已过时；当前配置已启用，但安装脚本仍走用户态 `i2c-dev`。
- 单目录安装的 overlay 只对内核中已有对应驱动的镜像有效；在官方镜像上
  不会带来显示/触摸/音频/UPS 驱动。
- 内核/设备树改动可能导致无法启动；刷机前保留可用 SD 卡与串口。

## 10. 只读约束的执行记录

- 对原环境只执行了 `git --no-optional-locks status/diff/log/cat-file`、
  `grep`、`ls`、`sha256sum`、`git archive`（输出到 `/tmp`）；
- 未运行构建、安装、清理；未 checkout/reset/restore/stash；
- 未修改、删除、重命名、chmod、touch 原环境任何文件；
- 未通过符号链接把原环境文件暴露为本仓库的可编辑文件。

