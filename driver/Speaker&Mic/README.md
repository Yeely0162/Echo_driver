# Driver_Speaker — Orange Pi Zero 3W ES8311 音频驱动项目

将 ES8311 低功耗单声道音频编解码器以 **overlay + 独立内核模块** 方式接入
Orange Pi Zero 3W（Allwinner A733 / sun60iw2，官方镜像 sun6.6-98），
实现开机即用的扬声器（DAC → NS4150B 功放）与麦克风（ZTS6216 → ADC），
**不改动系统内置设备树**，便于维护与搬迁。

## 目录结构

```
ES8311_Driver/
├── es8311-driver/          # 独立 ASoC codec 驱动（.ko 模块）
│   ├── es8311.c            # 主驱动：播放/录音/音量/PGA/ALC/DRC/HPF/电源管理/功放控制
│   ├── es8311.h            # ES8311 寄存器定义 + 时钟分频系数表（8k~96kHz）
│   ├── Makefile            # 模块编译（单文件模块，勿加 es8311-objs）
│   ├── Kconfig             # 可选：集成进内核源码树的说明
│   └── README.md
├── overlays/
│   ├── sun60i-a733-es8311.dts   # 设备树 overlay（官方 fragment 格式）
│   └── README.md
└── deploy/
    ├── install.sh          # 一键部署（编译/安装/配置/音量保存）
    └── verify.sh           # 验证脚本（设备树/日志/声卡/放音/录音）
```

## 硬件连接（已验证与官方 i2s0 pinctrl 一致）

| 信号 | Orange Pi 引脚 | 说明 |
|------|---------------|------|
| I2C | twi0 (PB2/PB3) | ES8311 地址 0x18（CE=GND） |
| MCLK | PB4 (i2s0_mclk) | 256Fs：11.2896M/12.288M |
| SCLK | PB5 (i2s0_bclk) | BCLK |
| LRCK | PB6 (i2s0_lrck) | 帧同步 |
| DSDIN | PB7 (i2s0_dout0) | ES8311 DAC 输入（PCM_I2S0_DOUT） |
| ASDOUT | PB8 (i2s0_din0) | ES8311 ADC 输出（PCM_I2S0_DIN） |
| PA EN | PB0 | NS4150B 使能（驱动自动控制） |
| 麦克风 | MIC1P | ZTS6216（单端接法） |
| 扬声器 | OUTP/OUTN | 1uF 耦合 → NS4150B 差分输入 |

## 快速部署（板端）

```bash
# 1. 把 ES8311_Driver 目录拷到板子
# 2. 一键部署（需内核头，官方镜像自带）：
sudo ./deploy/install.sh
# 3. 重启
sudo reboot
# 4. 验证（自动设音量并保存）
sudo ./deploy/verify.sh
```

## 重装系统后恢复（全新系统直接用）

```bash
# 1. 安装官方镜像（sun6.6.98）并首次开机
# 2. 把 ES8311_Driver 目录拷到板子（U 盘/scp）
# 3. 一键部署（自动完成：overlay 编译安装、模块编译安装、
#    orangepiEnv.txt、asound.conf 默认声卡、PulseAudio 麦克风源）
sudo ./deploy/install.sh
# 4. 重启
sudo reboot
# 5. 验证 + 自动设置默认音量（DAC 80%/ADC 85%/PGA 24dB）
sudo ./deploy/verify.sh
```

注意事项（重装后）：
- 需内核头文件：官方镜像自带（`/lib/modules/$(uname -r)/build`），
  若缺失见 install.sh 内的提示（apt 安装或源码树编译）。
- 麦克风偏置：ES8311 无 MICBIAS 引脚，ZTS6216 需外部偏置
  （MIC1P 正常偏置电压约 0.5~3V，实测 1.62V）。

## 设计要点

- **Overlay**：官方 i2s0_mach 带 ac101 残留属性（routing/jack），且 libfdt
  不支持删除属性，故 overlay 禁用官方 mach 并新建独立 `es8311_mach`
  节点（compatible "allwinner,sunxi-snd-mach"）绑定 i2s0_plat + es8311。
- **MCLK**：官方 i2s0_cpu 的 `mclk-fs=<2>`（22.5792M）ES8311 无此档，
  overlay 改为 `<1>`（11.2896M/12.288M，匹配驱动系数表）。
- **功放控制**：设备树 `pa-gpios` 属性，驱动在播放/停止时自动拉高/拉低
  PB0（NS4150B EN），带防 pop 延时。
- **音量保持**：音量由 kcontrol 管理，掉电序列不触碰音量寄存器、不复位
  芯片（复位会清空音量）；开机默认 0dB（驱动 init 写入）。
- **默认声卡**：/etc/asound.conf 将 es8311 设为 default。

## 已知说明

- ALC/NG/HPF/DRC 位域依据同族 ES8316 布局推断（代码标注 [inferred]），
  实测行为不符可按完整 datasheet 微调。
- 声卡名 "es8311-soundcard" 被 ALSA 截断为 "es8311-soundcar"（15 字符限制），
  无害。
- 首次部署后建议 `amixer` 设置音量并用 `sudo alsactl store` 保存
  （install.sh 已自动处理）。
