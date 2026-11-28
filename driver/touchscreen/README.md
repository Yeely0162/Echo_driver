# touchscreen/ — LG SW42000 十点触摸

Orange Pi Zero 3W 接 LG Wing 触摸：**LG SW42000，I2C 地址 0x28（twi12），
10 点电容触摸，1080x1240**。

```
touchscreen/
├── sw42000_touchscreen.c   驱动源码（含 16 ms 状态帧轮询）
├── sw42000_touchscreen.h   寄存器/协议定义
├── Kconfig                内核集成配置（补丁路径使用）
├── Makefile               独立模块 + overlay 编译
├── sun60i-a733-lg-touch.dts  设备树 overlay
├── install.sh             安装 overlay（可选 --with-module）
├── uninstall.sh           移除 overlay（及 extra/ 下的模块）
├── touchscreen.sh         桌面光标隐藏辅助脚本（evtest + unclutter）
└── pytest/                寄存器读写/固件测试工具
```

## 生产路径（已验证）

| 补丁 | 作用 |
| --- | --- |
| `0002-sw42000-integration.patch` | `drivers/input/touchscreen/Kconfig`、`Makefile` 与驱动源码集成进内核 |
| `0004-zero3w-device-tree.patch` | overlay `sun60i-a733-lg-touch.dts`，twi12 + `lge_sub,sw42000_sub@28` |
| `0006-zero3w-sw42000-polling.patch` | 触摸上报改为 **16 ms 状态帧轮询**（默认），中断路径保留 |

```bash
cd Linux
sudo ./build.sh       # 得到内置驱动 + lg-touch overlay
```

启用 overlay 后（`overlays=` 中包含 `lg-touch`），触摸由内核内置驱动接管。

### 中断 vs 轮询

- 默认：轮询（16 ms），这是硬件验证过的模式。
- 需要中断路径时，在 `/boot/orangepiEnv.txt` 的内核命令行加
  `sw42000_touchscreen.use_irq=1`，重启。中断路径不是默认验证配置。

## 单独安装

```bash
cd driver/touchscreen
sudo ./install.sh                 # 只装 overlay
sudo ./install.sh --with-module   # 同时编译并安装 sw42000_touchscreen.ko
# 手动重启
```

`install.sh` 会：

1. 检查板型（不符只警告）；
2. 备份 `/boot/orangepiEnv.txt`，安装 `.dtbo` 到
   `/boot/dtb/allwinner/overlay/`，幂等添加 `lg-touch` 到 `overlays=`；
   若 `.dtbo` 缺失，先用 `cpp`（需要内核头文件）预处理再 `dtc` 编译；
3. `--with-module` 时：如果驱动已编译进内核（`modinfo -F filename` 返回
   `(builtin)`）则跳过；否则用 `/lib/modules/$(uname -r)/build` 编译，
   安装到 `extra/sw42000_touchscreen.ko` 并 `depmod`；
4. **不重启**。

卸载：

```bash
sudo ./uninstall.sh
```

删除 overlay、`overlays=` 条目，以及 `extra/sw42000_touchscreen.ko`（若存在）。
不会卸载正在使用的驱动，重启后生效。

> 单独安装要求目标镜像有 6.6.98 内核头文件（官方镜像自带）。把驱动编译成
> 外部模块只为在没有内置驱动的镜像上使用；用 `Linux/` 构建的镜像请直接用
> 内置驱动，不必安装模块。

## 设备树要点

- twi12 上 `touchscreen@28`，`compatible = "lge_sub,sw42000_sub"`
- `reset-gpios = <&pio 10 22 GPIO_ACTIVE_LOW>`（PK22）
- `interrupts = <10 23 IRQ_TYPE_EDGE_FALLING>`（PK23），仅在 `use_irq=1` 时使用
- 分辨率 1080x1240，`max-id = 10`
- `hw-reset-delay-ms = 100`

若早期 DTS 还写着 `touchscreen@14`，可运行：

```bash
../tools/fix-sw42000-node-address.sh
```

脚本只修改本目录的 DTS（`@14` → `@28`），改前备份，改后校验。

## pytest/（测试工具，非驱动）

`pytest/` 是通过 I2C 直接读写 SW42000 寄存器的 Python 工具，
`V1W39WING_v0.18.img` 是**触摸控制器固件镜像**，供该工具烧写/比对使用；
内核驱动**不会加载**这个文件。

```bash
cd pytest
uv sync
sudo uv run python main.py --help
```

使用前请确认板子与面板型号；烧写固件有风险，先备份。

## touchscreen.sh

桌面环境下触摸时隐藏鼠标指针（`evtest` 监听 `BTN_TOOL_FINGER`，
`unclutter` 显示/隐藏）。需要 `evtest`、`unclutter`、`killall`（psmisc）。

## 验证状态

- 十点触摸、坐标、16 ms 轮询：**已在硬件上验证**（继承自原构建环境）。
- 中断路径保留但非默认验证配置。
- 源码与验证树逐字节一致；本次整理未重编译、未重跑测试。

## 回退 / 排查

```bash
sudo ./uninstall.sh   # 然后手动重启
dmesg | grep -iE 'sw42000|twi12'
ls -l /dev/input/by-path/ | grep -i touch
cat /proc/bus/input/devices | grep -A5 -i sw42000
```

`overlays=` 修改前的原文件在 `/var/backups/echo-driver/`。
