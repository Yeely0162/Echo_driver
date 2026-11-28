# UPS/ — BQ25895 充电 + BQ27220 电量计

Orange Pi Zero 3W 的 UPS 子板：**TI BQ25895（充电/升压）+
TI BQ27220（电量计）**，挂在 **twi0** 上。

```
UPS/
├── sun60i-a733-ups-bq25895.dts   BQ25895 overlay（twi0，0x6a）
├── sun60i-a733-ups-bq27220.dts   BQ27220 overlay（twi0，0x55）
├── install.sh                    安装两个 overlay
├── uninstall.sh                  移除两个 overlay
└── README.md
```

## 硬件

| 项 | 值 |
| --- | --- |
| 总线 | twi0（PB2/PB3），overlay 中 `status = "okay"` |
| 充电器 | BQ25895，I2C `0x6a`，`compatible = "ti,bq25895"` |
| 中断 | `bq25890_irq-gpios = <&pio 4 12 1>`（PE12，低有效） |
| 电量计 | BQ27220，I2C `0x55`，`compatible = "ti,bq27220"` |
| 电池 | 1S 18650（NCR18650GA 充电曲线） |
| 充电电流 | 1472 mA |
| 充电截止电压 | 4.2 V |
| 终止电流 / 预充 | 64 mA / 320 mA |
| 系统最低电压 | 3.5 V |
| OTG 升压 | 5 V / 500 mA |

BQ27220 Data Memory 已配置为 **design capacity 3000 mAh**（验证记录：
目标值 `0x929F`，直接地址校验和 PASS）。

## 生产路径（已验证）

驱动由 `Linux/userpatches/kernel/sun60iw2-current/0001-echo-ups-bq27220-bq25895-ship-mode.patch`
加入内核，必须用 `Linux/` 构建镜像：

```bash
cd Linux
sudo ./build.sh
```

补丁内容：

- 新增 `drivers/power/supply/bq27220.c` 与 `include/linux/power/bq27220.h`，
  注册名为 `bq27220` 的 power_supply（容量、电压、电流、温度、循环次数、
  充放电剩余时间等标准属性）；
- 扩展 `bq25890_charger.c`：支持 BQ25895，并新增 **BATFET Ship Mode**
  sysfs 接口；
- `drivers/power/supply/Kconfig` / `Makefile` 增加
  `CONFIG_BATTERY_BQ27220`、`CONFIG_CHARGER_BQ25890`；
- 新增两个 overlay 与 overlay `Makefile` 条目。

构建出的镜像默认 bootenv 已包含：

```text
overlays=i2c0 ups-bq25895 ups-bq27220
```

## 单独安装 overlay

```bash
cd driver/UPS
sudo ./install.sh
# 手动重启
```

脚本会安装两个 `.dtbo` 到 `/boot/dtb/allwinner/overlay/`，并幂等加入
`i2c0`（若存在该 overlay）、`ups-bq25895`、`ups-bq27220`。
`i2c0` 只是打开 twi0；两个 UPS overlay 自身也会打开 twi0。
修改前把 `orangepiEnv.txt` 备份到 `/var/backups/echo-driver/`。

> **注意**：单独安装只提供设备树。官方原版镜像**没有** BQ25895/BQ27220
> 驱动，overlay 加载后也不会有 `/sys/class/power_supply/*` 节点。需要
> 充放电管理时请使用 `Linux/` 构建的镜像。

卸载：

```bash
sudo ./uninstall.sh
```

移除两个 `.dtbo` 和 `overlays=` 中的两个 ups 条目；**保留 `i2c0`**，
避免影响其它使用 twi0 的设备（如 IMU）。

## Ship Mode（BQ25895 BATFET 关断）

补丁在 BQ25895 上注册 `/sys/bus/i2c/devices/0-006a/batfet_ship_mode`
（权限 0600，仅 root）：

```bash
# 进入 Ship Mode（必须先拔掉 USB 供电，否则返回 -EBUSY）
echo 1 | sudo tee /sys/bus/i2c/devices/0-006a/batfet_ship_mode

# 取消
echo 0 | sudo tee /sys/bus/i2c/devices/0-006a/batfet_ship_mode
```

实现是“延时 BATFET 关断”：先置 `BATFET_DLY=1`，再置 `BATFET_DIS=1`，
让写寄存器的事务在断电前完成。仅对 `bq25895` 生效，其它型号返回
`-EOPNOTSUPP`。

## 验证

```bash
ls /sys/class/power_supply/
cat /sys/class/power_supply/bq27220/capacity
cat /sys/class/power_supply/bq27220/voltage_now
cat /sys/class/power_supply/bq25890-charger-0/status
cat /sys/class/power_supply/bq25890-charger-0/online
dmesg | grep -iE 'bq2589|bq27220'
i2cdetect -y 0          # 应看到 0x55 和 0x6a
```

电池相关参数（`design_capacity` 等）来自 BQ27220 Data Memory；修改需要
用 TI 的 bqStudio/df.fs 流程，本项目未附带烧写工具。

## 验证状态

- BQ27220 Data Memory 校验、power_supply 注册、Ship Mode 接口：
  **已在硬件上验证**（继承自原构建环境记录）。
- 本目录 DTS 与验证树逐字节一致。
- 本次整理未重编译内核、未重跑电源测试。

## 风险

- Ship Mode 会切断电池供电路径，只有在 USB 断开时才允许；误操作可能让
  设备“假死”，需插入 USB 唤醒。
- 修改充电电流/电压前请确认电池规格；参数错误有过热风险。
- `i2c0` 与其它 twi0 设备共用总线，冲突时先检查地址。
