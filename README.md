# Echo_Driver — Orange Pi Zero 3W 驱动与镜像构建

本仓库是 **Orange Pi Zero 3W**（Allwinner A733 / sun60iw2，Linux 6.6.98，
Debian 13 trixie，aarch64）的板级驱动集合，同时提供可复现的镜像构建配置。

- `driver/` — 各模块的源码、设备树 overlay 和安装脚本：
  - `disp_panel/`：LG Wing 屏幕（RM692C9 AMOLED）
  - `touchscreen/`：SW42000 触摸
  - `Speaker_Mic/`：ES8311 音频
  - `imu/`：MPU6500
  - `UPS/`：BQ25895 充电 + BQ27220 电量计
- `Linux/` — 官方 orangepi-build 子模块 + 内核补丁/配置，用于构建带上述
  驱动的镜像。

## 构建镜像

```bash
git submodule update --init --recursive
cd Linux
./build.sh --check      # 只校验输入和版本 pin
sudo ./build.sh         # 构建 Debian trixie + GNOME 镜像
```

## 板端单独安装 overlay

```bash
cd driver/<模块>
sudo ./install.sh
```

驱动本体来自 `Linux/` 构建的镜像；单独安装只提供设备树，之后手动重启。

更多细节见各目录的 README、[`Linux/BUILD-LOCK.md`](Linux/BUILD-LOCK.md)
和 [`docs/EXTRACTION_REPORT.md`](docs/EXTRACTION_REPORT.md)。

## 许可证

GPL-3.0-only，见 [`LICENSE`](LICENSE)。
