# ES8311 独立 ASoC Codec 驱动

为 Orange Pi Zero 3W（Allwinner A733 / sun60iw2，sun6.6-98 官方镜像）
从零编写的 ES8311 低功耗单声道音频编解码器 Linux 驱动，以独立内核
模块（.ko）形式交付，配合 `overlays/sun60iw2-es8311.dts` 设备树
overlay 使用，不改动系统内置设备树。

## 文件

- `es8311.c` — 主驱动（ASoC codec driver）
- `es8311.h` — 寄存器定义 + 时钟分频系数表（8k~96kHz × 全 MCLK）
- `Makefile` — 独立模块编译
- `Kconfig` — 集成进内核源码树的可选说明

## 功能清单

- 播放：DAC → OUTP/OUTN 差分输出（可接 NS4150B 功放）
- 录音：MIC1P/MIC1N 差分输入 → PGA → ADC
- DAC/ADC 数字音量：-95.5dB ~ +32dB，0.5dB 步进（TLV 完整）
- 麦克风 PGA 增益：0/6/12/18/24/30/36/42 dB
- I2S / Left-J / Right-J / DSP-A 四种格式，16/24/32 位宽
- 主/从模式，BCLK 反相
- 采样率 8k~96kHz，完整 MCLK 分频系数表
- ALC（自动电平控制）、噪声门、ADC 高通滤波、DAC DRC
- 功放 GPIO 自动控制（pa-gpios = PB0，播放自动开、停止自动关，防 pop）
- 完整电源管理：bias level 上/下电序列、suspend/resume、pop 抑制
- 芯片 ID 读取（0xFD/0xFE/0xFF）打印，寄存器级调试支持

## 编译

板端（推荐，需安装内核头文件）：

```bash
make KERNELDIR=/lib/modules/$(uname -r)/build
sudo insmod es8311.ko
```

或使用内核源码树（本仓库 linux-orangepi/）：

```bash
# 先在源码树生成 .config（全志 sun60iw2 defconfig 或板端 /proc/config.gz 导出）
make KERNELDIR=/path/to/linux-orangepi modules
```

## 集成进内核（可选）

若希望编译进内核而不是独立模块，见 `Kconfig` 内的说明
（放入 bsp/drivers/sound/codecs/ 并启用 CONFIG_SND_SOC_ES8311）。

## 注意事项

- ALC/NG/HPF/DRC 的位域位置依据同族 ES8316 布局推断（代码中标注
  [inferred]），如实测行为不符，按完整 ES8311 datasheet 微调。
- I2C 地址由 CE 引脚决定：CE=GND → 0x18，CE=VDD → 0x19。
- 驱动默认从模式 + 外部 MCLK，MCLK 频率由全志 soundcard-mach
  通过 set_sysclk 传入（12.288M/11.2896M）。
- 功放控制：设备树中 `pa-gpios = <&pio PB 0 GPIO_ACTIVE_HIGH>` 后，
  播放时自动拉高 NS4150B EN，停止/静音时自动拉低，无需用户态干预。
- **不要启用 symmetric_rate**：全志 mach 的 MCLK 按采样率切换
  （12.288M/11.2896M），symmetric_rate 会把录音强制跟随播放采样率
  （如 48000→44100）导致 MCLK 不匹配、录音数据错乱。播放/录音各自
  使用同采样率（推荐 48000）时 MCLK 一致，工作正常。
- **采样率仅支持 48k 系**（8k/16k/32k/48k/64k/96k）：44.1k 系
  （11025/22050/44100/88200）需要 11.2896M MCLK，而全志 i2s 平台
  （snd_sunxi_i2s）在流存在时不支持切换 MCLK，会导致录音失败或数据
  错乱。请求 44100 时内核会自动协商到 48000（有警告），推荐统一使用
  **48000Hz**。
