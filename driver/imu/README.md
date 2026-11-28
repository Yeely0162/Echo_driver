# Echo Nano MPU6500 IMU 驱动安装包

这个文件夹可以**独立拷贝**到一块全新烧写的 Orange Pi（Echo Nano 同款
镜像）上，执行一个脚本即可安装 IMU 驱动、命令行动具和访问权限配置。
目录结构与项目根目录的 `disp_panel/` 一致：脚本 + Makefile + 驱动源码 +
预编译产物。

```
imu/
├── install.sh            一键安装
├── uninstall.sh          一键卸载（保留校准）
├── Makefile              本地/交叉编译
├── echo_imu.h            公开头文件
├── echo_imu_internal.h   内部头文件
├── echo_imu.c            I2C 传输、寄存器配置、采样
├── echo_imu_cal.c        陀螺/加速度计标定与校验和文件
├── echo_imu_math.c       六轴 Madgwick 姿态解算
├── imu_test.c            命令行工具源码
├── imu_test              aarch64 预编译（静态链接）
├── libechoimu.a          aarch64 预编译静态库
├── echo-nano-mpu6500.dts 设备树 overlay 源文件（TWI0 + MPU6500@0x68）
└── echo-nano-mpu6500.dtbo 预编译 overlay
```

## 为什么没有 .ko

MPU6500 在 UPS 子板的 `/dev/i2c-0` 上（7 位地址 `0x68`），当前内核没有
IIO 驱动（`CONFIG_IIO is not set`），也无法在板子上编译内核模块。因此
本驱动是**用户态 i2c-dev 驱动**：直接通过 Linux `i2c-dev` 读写寄存器，
标定和姿态滤波都在用户态完成。

不过设备树仍然需要声明这块硬件：原厂镜像默认把 TWI0（PB2/PB3，原理图
`TWI0_200_SCL/SDA`）设为 `disabled`。所以本包和参考项目
`rebecca_drivers/drivers/imu`、以及本项目的 `disp_panel/` 一样，附带
`echo-nano-mpu6500.dts/.dtbo`，由安装脚本放进 overlay 目录并登记到
`orangepiEnv.txt`。overlay 只开启 TWI0 并声明 `mpu6500@68`；当前没有
内核驱动绑定它，实际读数仍走用户态 `i2c-dev`（将来内核带 IIO 驱动时
该节点可直接使用）。

## 安装

把整个 `imu/` 文件夹拷到板子上，然后：

```sh
cd imu
chmod +x install.sh uninstall.sh
sudo ./install.sh
```

脚本会：

1. 在 aarch64 上直接使用随包的静态 `imu_test`；其它架构自动从源码编译；
2. `modprobe i2c-dev`，并写入 `/etc/modules-load.d/echo-imu.conf` 开机自启；
3. 创建 `i2c` 组，安装 udev 规则
   `/etc/udev/rules.d/60-echo-imu-i2c.rules`（`/dev/i2c-0` 组可读写）；
4. 安装 `/usr/local/bin/imu_test`、`/usr/local/lib/libechoimu.a`、
   `/usr/local/include/echo-imu/echo_imu.h`；
5. 安装 `echo-nano-mpu6500.dtbo` 到 overlay 目录，并登记到
   `/boot/orangepiEnv.txt`（自动识别 `user_overlays=`/`overlays=`）；
6. 按需创建校准目录 `/var/lib/echo-nano`（不会覆盖已有校准文件）；
7. 把执行安装的用户加入 `i2c` 组（**重新登录后免 sudo 读数**）。

overlay 需要重启后生效；如果镜像原本已开启 TWI0，则重启前后都能直接
读数。重启后验证：

```sh
ls -l /dev/i2c-0
sudo imu_test -n 5
```

验证：

```sh
sudo imu_test -n 5          # 读 5 个样本
sudo imu_test               # 100 Hz 连续输出（默认打印 5 Hz）
```

预期输出包含 `WHO_AM_I=0x70`、`state=READY`、加速度（m/s²）、角速度
（rad/s 与 °/s）、温度、roll/pitch/yaw（°）和四元数。

安装时可选跑一次自检：

```sh
IMU_INSTALL_TEST=1 sudo ./install.sh
```

## 设备树 overlay

`echo-nano-mpu6500.dts` 与参考项目 `inv-mpu6500-overlay.dts` 思路相同：

- 目标 `&twi0`（A733/sun60iw2 的 TWI0，引脚 PB2/PB3）；
- `status = "okay"` 开启控制器；
- 声明 `mpu6500@68 { compatible = "invensense,mpu6500"; reg = <0x68>; }`。

当前内核没有 `inv-mpu6050`/IIO，所以该节点不会被驱动绑定，用户态
`i2c-dev` 也不依赖它；它的作用是固定硬件描述，将来内核带 IIO 驱动时
可以直接使用。

安装脚本只在 `/proc/device-tree/compatible` 匹配
`orangepi-4-pro`/`orangepi-zero3w`/`sun60iw2` 时安装 overlay，并根据
`orangepiEnv.txt` 现有键选择 `user_overlays=`（`/boot/overlay-user/`）
或 `overlays=`（`/boot/dtb/allwinner/overlay/`）。修改前备份为
`orangepiEnv.txt.echo-imu.bak`，重复安装不会重复添加。

重新生成：`make echo-nano-mpu6500.dtbo`。

## 校准

```sh
sudo imu_test --calibrate gyro     # 静止 2 秒，保存陀螺零偏
sudo imu_test --calibrate accel    # 静止水平放置，校正加速度计
sudo imu_test --calibrate six      # 六个面交互式标定（需要 TTY）
sudo imu_test --cal-file /path/to/imu_calibration.conf
```

默认校准文件是 `/var/lib/echo-nano/imu_calibration.conf`，原子写入、
带 FNV-1a 校验和。**卸载脚本不会删除校准文件。**

## 开发使用

`libechoimu.a` + `echo_imu.h` 可以在自己的程序里直接使用：

```c
#include <echo_imu.h>   /* 编译时加 -I/usr/local/include/echo-imu */

EchoImuConfig cfg;
echo_imu_default_config(&cfg);
cfg.calibration_path = "/var/lib/echo-nano/imu_calibration.conf";

EchoImu imu;
if (echo_imu_init(&imu, &cfg) < 0) { /* echo_imu_last_error(&imu) */ }

EchoImuSample sample;
while (echo_imu_read(&imu, &sample) == 0) {
    /* sample.accel_mps2 / gyro_rps / temperature_c
     * sample.pose.roll_rad / pitch_rad / yaw_rad */
}
echo_imu_deinit(&imu);
```

编译命令示例：

```sh
cc -I/usr/local/include/echo-imu app.c /usr/local/lib/libechoimu.a -lm -o app
```

## 重新编译

板子上（aarch64，本地编译）：

```sh
make
make test          # 检查工具能否构建
```

在项目主机上交叉编译（需要 aarch64 交叉工具链和 sysroot）：

```sh
make CC=aarch64-linux-gnu-gcc AR=aarch64-linux-gnu-ar BUILD=build-aarch64
```

产物在 `build/`（或 `build-aarch64/`）下；如需更新随包预编译文件：

```sh
cp build-aarch64/imu_test build-aarch64/libechoimu.a .
aarch64-linux-gnu-strip imu_test
```

## 卸载

```sh
sudo ./uninstall.sh
```

删除命令行、静态库、头文件、udev 规则、`modules-load.d` 配置，以及
`orangepiEnv.txt` 中的 overlay 条目和 dtbo（重启后 overlay 不再生效）；
保留校准文件与 `i2c` 组成员关系。

## 故障排查

- **`/dev/i2c-0` 不存在**：overlay 需要重启后才生效；重启后仍未出现时
  检查 `dmesg | grep -i twi` 和 `/boot/orangepiEnv.txt` 里的 overlays 行。
- **`Permission denied`**：重新登录让 `i2c` 组生效，或用 `sudo`。
- **`WHO_AM_I` 不匹配**：检查 UPS 子板是否插好、I2C 地址是否为 `0x68`。
- **yaw 会漂移**：没有磁力计，yaw 是相对上电时刻的角度，属正常现象。

## 来源

本目录由项目 `Driver/imu/` 生成（源码相同，扁平化布局并加入安装脚本），
完整 API、坐标系、寄存器配置和硬件验收记录见
`Driver/imu/README.md`。
