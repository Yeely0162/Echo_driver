// SPDX-License-Identifier: GPL-2.0-only
/*
 * es8311.c -- ES8311 Low Power Mono Audio CODEC ALSA SoC driver
 *
 * 为 Orange Pi Zero 3W (Allwinner A733 / sun60iw2, sun6.6-98) 平台编写。
 * 基于 ES8311 Datasheet (Everest Semi Rev 5.0) 与全志 BSP ASoC 框架
 * (bsp/drivers/sound/codecs/) 编写，以独立模块形式提供，配合设备树
 * overlay 使用，不改动系统内置设备树。
 *
 * 功能：
 *   - 播放通路（DAC → OUTP/OUTN 差分输出，可接 NS4150B 功放）
 *   - 录音通路（MIC1P/MIC1N 模拟差分输入 → PGA → ADC）
 *   - 数字音量（DAC/ADC，-95.5dB ~ +32dB，0.5dB 步进）
 *   - 麦克风 PGA 增益（0/6/12/18/24/30/36/42 dB）
 *   - I2S/LJ/RJ/DSP-A 格式、16/24/32 位宽、主从模式、BCLK 反相
 *   - 8k~96kHz 采样率，全 MCLK 分频系数表（256/384Fs 等）
 *   - ALC（自动电平控制）/ 噪声门 / ADC 高通滤波 / DAC DRC
 *   - 完整电源管理（bias level + suspend/resume，pop 抑制）
 *   - 芯片 ID 校验与寄存器级调试支持
 *
 * 注：ALC/NG/HPF/DRC 的位域位置依据同族 ES8316 布局推断，
 *     标注 [inferred]，实测后可按完整 datasheet 微调。
 */
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/regmap.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>
#include <sound/core.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include <sound/tlv.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/initval.h>

#include "es8311.h"

struct es8311_priv {
	struct regmap *regmap;
	struct snd_soc_component *component;
	unsigned int sysclk;		/* MCLK 频率 */
	unsigned int rate;		/* 当前采样率 */
	unsigned int fmt;		/* 当前 SDP 格式 */
	unsigned int sdp_in;		/* REG09 缓存 */
	unsigned int sdp_out;		/* REG0A 缓存 */
	bool master;
	struct gpio_desc *pa_gpio;	/* 功放 NS4150B EN 控制（PB0） */
};

/* ---------- 音量 TLV ---------- */
/* REG32/REG17: 0x00=-95.5dB ... 0xFF=+32dB, 0.5dB 步进 */
static const DECLARE_TLV_DB_SCALE(dac_vol_tlv, -9550, 50, 0);
static const DECLARE_TLV_DB_SCALE(adc_vol_tlv, -9550, 50, 0);

static const char *const mic_gain_txt[] = {
	"0dB", "6dB", "12dB", "18dB",
	"24dB", "30dB", "36dB", "42dB",
};

static const struct soc_enum adc_pga_gain_enum =
	SOC_ENUM_SINGLE(ES8311_ADC_REG16, 0, ARRAY_SIZE(mic_gain_txt),
			mic_gain_txt);

/* ---------- 控件 ---------- */
static const struct snd_kcontrol_new es8311_snd_controls[] = {
	SOC_SINGLE_TLV("DAC Playback Volume", ES8311_DAC_REG32,
		       0, 0xFF, 0, dac_vol_tlv),
	SOC_SINGLE_TLV("ADC Capture Volume", ES8311_ADC_REG17,
		       0, 0xFF, 0, adc_vol_tlv),
	SOC_ENUM("ADC PGA Gain", adc_pga_gain_enum),

	/* ALC：位域依据 ES8316 同族布局推断 [inferred] */
	SOC_SINGLE("ALC Capture Switch", ES8311_ADC_REG18, 6, 1, 0),
	SOC_SINGLE("ALC Capture Max Gain", ES8311_ADC_REG19, 0, 0x0F, 0),
	SOC_SINGLE("Noise Gate Switch", ES8311_ADC_REG18, 7, 1, 0),

	/* ADC HPF [inferred] */
	SOC_SINGLE("Capture HPF Switch", ES8311_ADC_REG1B, 7, 1, 0),

	/* DAC DRC [inferred] */
	SOC_SINGLE("DAC DRC Switch", ES8311_DAC_REG34, 7, 1, 0),
	SOC_SINGLE("DAC DRC Max Level", ES8311_DAC_REG35, 0, 0x0F, 0),
	SOC_SINGLE("DAC DRC Min Level", ES8311_DAC_REG35, 4, 0x0F, 0),
};

/* ---------- DAPM ---------- */
static const struct snd_soc_dapm_widget es8311_dapm_widgets[] = {
	SND_SOC_DAPM_DAC("DAC", "Playback", SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_ADC("ADC", "Capture", SND_SOC_NOPM, 0, 0),
	SND_SOC_DAPM_PGA("MIC PGA", SND_SOC_NOPM, 0, 0, NULL, 0),
	SND_SOC_DAPM_OUTPUT("OUT"),
	SND_SOC_DAPM_INPUT("MIC1P"),
	SND_SOC_DAPM_INPUT("MIC1N"),
};

static const struct snd_soc_dapm_route es8311_dapm_routes[] = {
	/* 播放：DAC → OUTP/OUTN（差分）→ NS4150B */
	{ "OUT", NULL, "DAC" },
	/* 录音：MIC1P/MIC1N 差分 → PGA → ADC */
	{ "MIC PGA", NULL, "MIC1P" },
	{ "MIC PGA", NULL, "MIC1N" },
	{ "ADC", NULL, "MIC PGA" },
};

/* ---------- 电源与初始化序列（乐鑫官方序列） ---------- */
static void es8311_start(struct snd_soc_component *component)
{
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);
	struct regmap *regmap = es8311->regmap;
	u8 regv;

	/* 退出复位，slave 模式（master 由 set_fmt 决定） */
	regv = es8311->master ? 0xC0 : 0x80;
	regmap_write(regmap, ES8311_RESET_REG00, regv);

	/* 时钟源 = 外部 MCLK（bit7=0），启用内部时钟 */
	regmap_write(regmap, ES8311_CLK_MANAGER_REG01, 0x3F);

	/* 使能 DAC/ADC 串口通路（bit6 清零） */
	regmap_read(regmap, ES8311_SDPIN_REG09, &es8311->sdp_in);
	regmap_read(regmap, ES8311_SDPOUT_REG0A, &es8311->sdp_out);
	es8311->sdp_in &= ~ES8311_SDP_ENABLE;
	es8311->sdp_out &= ~ES8311_SDP_ENABLE;
	regmap_write(regmap, ES8311_SDPIN_REG09, es8311->sdp_in);
	regmap_write(regmap, ES8311_SDPOUT_REG0A, es8311->sdp_out);

	/* 电源上电序列 */
	regmap_write(regmap, ES8311_SYSTEM_REG0E, 0x02);	/* 模拟电源 */
	regmap_write(regmap, ES8311_SYSTEM_REG12, 0x00);	/* DAC 电源 on */
	regmap_write(regmap, ES8311_SYSTEM_REG14, 0x1A);	/* 模拟 mic 通路 */
	regmap_write(regmap, ES8311_SYSTEM_REG0D, 0x01);	/* 系统电源 on */
	regmap_write(regmap, ES8311_ADC_REG15, 0x40);	/* ADC ramp */
	regmap_write(regmap, ES8311_DAC_REG37, 0x08);	/* DAC ramp rate */
	regmap_write(regmap, ES8311_GP_REG45, 0x00);	/* GPIO 默认 */
}

static void es8311_stop(struct snd_soc_component *component)
{
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);
	struct regmap *regmap = es8311->regmap;

	/* 掉电序列：不触碰音量寄存器（用户配置由 kcontrol 管理），
	 * 不做芯片复位（复位会清空音量），mute 由 mute_stream 负责 */
	regmap_write(regmap, ES8311_SYSTEM_REG0E, 0xFF);
	regmap_write(regmap, ES8311_SYSTEM_REG12, 0x02);
	regmap_write(regmap, ES8311_SYSTEM_REG14, 0x00);
	regmap_write(regmap, ES8311_SYSTEM_REG0D, 0xFA);
	regmap_write(regmap, ES8311_ADC_REG15, 0x00);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG02, 0x10);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG01, 0x30);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG01, 0x00);
	regmap_write(regmap, ES8311_GP_REG45, 0x00);
	regmap_write(regmap, ES8311_SYSTEM_REG0D, 0xFC);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG02, 0x00);
}

static void es8311_init(struct snd_soc_component *component)
{
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);
	struct regmap *regmap = es8311->regmap;
	unsigned int regv;

	/* 系统电源初值 */
	regmap_read(regmap, ES8311_SYSTEM_REG0D, &regv);
	if (regv != 0xFA)
		regmap_write(regmap, ES8311_SYSTEM_REG0D, 0xFA);

	/* I2C 抗噪增强（双写保证可靠性） */
	regmap_write(regmap, ES8311_GPIO_REG44, 0x08);
	regmap_write(regmap, ES8311_GPIO_REG44, 0x08);

	regmap_write(regmap, ES8311_CLK_MANAGER_REG01, 0x30);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG02, 0x00);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG03, 0x10);
	regmap_write(regmap, ES8311_ADC_REG16, 0x24);	/* MIC PGA 初始 */
	regmap_write(regmap, ES8311_CLK_MANAGER_REG04, 0x10);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG05, 0x00);
	regmap_write(regmap, ES8311_SYSTEM_REG0B, 0x00);
	regmap_write(regmap, ES8311_SYSTEM_REG0C, 0x00);
	regmap_write(regmap, ES8311_SYSTEM_REG10, 0x1F);
	regmap_write(regmap, ES8311_SYSTEM_REG11, 0x7F);
	regmap_write(regmap, ES8311_RESET_REG00, 0x80);
	regmap_write(regmap, ES8311_SYSTEM_REG13, 0x10);
	regmap_write(regmap, ES8311_ADC_REG1B, 0x0A);	/* ADC HPF 默认 */
	regmap_write(regmap, ES8311_ADC_REG1C, 0x6A);
	regmap_write(regmap, ES8311_GPIO_REG44, 0x58);	/* DAC ref (ADCL+DACR) */
	regmap_write(regmap, ES8311_DAC_REG32, 0xBF);	/* DAC 默认音量 0dB */
	regmap_write(regmap, ES8311_ADC_REG17, 0xBF);	/* ADC 默认音量 0dB */
}

/* ---------- DAI ops ---------- */
static int es8311_get_coeff(unsigned int mclk, unsigned int rate)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(coeff_div); i++) {
		if (coeff_div[i].mclk == mclk && coeff_div[i].rate == rate)
			return i;
	}
	return -1;
}

static int es8311_pcm_hw_params(struct snd_pcm_substream *substream,
				struct snd_pcm_hw_params *params,
				struct snd_soc_dai *dai)
{
	struct snd_soc_component *component = dai->component;
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);
	struct regmap *regmap = es8311->regmap;
	unsigned int rate = params_rate(params);
	unsigned int regv;
	int coeff;
	int pre_multi_sel;
	int len_bits;

	coeff = es8311_get_coeff(es8311->sysclk, rate);
	if (coeff < 0) {
		dev_err(component->dev,
			"no clock coeff for mclk=%u rate=%u\n",
			es8311->sysclk, rate);
		return -EINVAL;
	}
	es8311->rate = rate;

	/* REG02: pre_div[7:5] | pre_multi[4:3]（保留低 3 位） */
	regmap_read(regmap, ES8311_CLK_MANAGER_REG02, &regv);
	regv &= 0x07;
	regv |= (coeff_div[coeff].pre_div - 1) << 5;
	switch (coeff_div[coeff].pre_multi) {
	case 1: pre_multi_sel = 0; break;
	case 2: pre_multi_sel = 1; break;
	case 4: pre_multi_sel = 2; break;
	case 8: pre_multi_sel = 3; break;
	default: pre_multi_sel = 0; break;
	}
	regv |= pre_multi_sel << 3;
	regmap_write(regmap, ES8311_CLK_MANAGER_REG02, regv);

	/* REG05: adc_div[7:4] | dac_div[3:0] */
	regv = (coeff_div[coeff].adc_div - 1) << 4;
	regv |= (coeff_div[coeff].dac_div - 1);
	regmap_write(regmap, ES8311_CLK_MANAGER_REG05, regv);

	/* REG03: fs_mode[6] | adc_osr[5:0]（保留 bit7） */
	regmap_read(regmap, ES8311_CLK_MANAGER_REG03, &regv);
	regv &= 0x80;
	regv |= coeff_div[coeff].fs_mode << 6;
	regv |= coeff_div[coeff].adc_osr;
	regmap_write(regmap, ES8311_CLK_MANAGER_REG03, regv);

	/* REG04: dac_osr[6:0]（保留 bit7） */
	regmap_read(regmap, ES8311_CLK_MANAGER_REG04, &regv);
	regv &= 0x80;
	regv |= coeff_div[coeff].dac_osr;
	regmap_write(regmap, ES8311_CLK_MANAGER_REG04, regv);

	/* REG07: lrck_h[5:0]（保留 bit6-7） */
	regmap_read(regmap, ES8311_CLK_MANAGER_REG07, &regv);
	regv &= 0xC0;
	regv |= coeff_div[coeff].lrck_h;
	regmap_write(regmap, ES8311_CLK_MANAGER_REG07, regv);

	/* REG08: lrck_l */
	regmap_write(regmap, ES8311_CLK_MANAGER_REG08,
		     coeff_div[coeff].lrck_l);

	/* REG06: bclk_div[4:0]（保留 bit5-7） */
	regmap_read(regmap, ES8311_CLK_MANAGER_REG06, &regv);
	regv &= 0xE0;
	if (coeff_div[coeff].bclk_div < 19)
		regv |= (coeff_div[coeff].bclk_div - 1);
	else
		regv |= coeff_div[coeff].bclk_div;
	regmap_write(regmap, ES8311_CLK_MANAGER_REG06, regv);

	/* 位宽：REG09/0A [4:2] */
	switch (params_format(params)) {
	case SNDRV_PCM_FORMAT_S16_LE:
		len_bits = ES8311_SDP_LEN_16;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
	case SNDRV_PCM_FORMAT_S24_3LE:
		len_bits = ES8311_SDP_LEN_24;
		break;
	case SNDRV_PCM_FORMAT_S32_LE:
		len_bits = ES8311_SDP_LEN_32;
		break;
	default:
		return -EINVAL;
	}
	regmap_read(regmap, ES8311_SDPIN_REG09, &es8311->sdp_in);
	regmap_read(regmap, ES8311_SDPOUT_REG0A, &es8311->sdp_out);
	es8311->sdp_in = (es8311->sdp_in & ~ES8311_SDP_LEN_MASK) | len_bits;
	es8311->sdp_out = (es8311->sdp_out & ~ES8311_SDP_LEN_MASK) | len_bits;
	regmap_write(regmap, ES8311_SDPIN_REG09, es8311->sdp_in);
	regmap_write(regmap, ES8311_SDPOUT_REG0A, es8311->sdp_out);

	dev_dbg(component->dev, "hw_params: rate=%u mclk=%u fmt=%u\n",
		rate, es8311->sysclk, params_format(params));
	return 0;
}

static int es8311_set_dai_sysclk(struct snd_soc_dai *dai,
				 int clk_id, unsigned int freq, int dir)
{
	struct snd_soc_component *component = dai->component;
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);

	es8311->sysclk = freq;
	dev_dbg(component->dev, "sysclk = %u Hz\n", freq);
	return 0;
}

static int es8311_set_dai_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	struct snd_soc_component *component = dai->component;
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);
	struct regmap *regmap = es8311->regmap;
	unsigned int iface_fmt;
	unsigned int regv;

	switch (fmt & SND_SOC_DAIFMT_FORMAT_MASK) {
	case SND_SOC_DAIFMT_I2S:
		iface_fmt = ES8311_SDP_FMT_I2S;
		break;
	case SND_SOC_DAIFMT_LEFT_J:
		iface_fmt = ES8311_SDP_FMT_LEFT_J;
		break;
	case SND_SOC_DAIFMT_RIGHT_J:
		iface_fmt = ES8311_SDP_FMT_RIGHT_J;
		break;
	case SND_SOC_DAIFMT_DSP_A:
		iface_fmt = ES8311_SDP_FMT_DSP_A;
		break;
	default:
		dev_err(component->dev, "unsupported dai fmt %u\n", fmt);
		return -EINVAL;
	}

	/* 主从：CBP_CFP = codec 输出 BCLK/LRCK */
	if ((fmt & SND_SOC_DAIFMT_MASTER_MASK) == SND_SOC_DAIFMT_CBP_CFP)
		es8311->master = true;
	else
		es8311->master = false;
	regmap_read(regmap, ES8311_RESET_REG00, &regv);
	regv &= ~ES8311_RESET_MASTER;
	if (es8311->master)
		regv |= ES8311_RESET_MASTER;
	regmap_write(regmap, ES8311_RESET_REG00, regv);

	/* SDP 格式 [1:0] */
	es8311->sdp_in = (es8311->sdp_in & ~ES8311_SDP_FMT_MASK) | iface_fmt;
	es8311->sdp_out = (es8311->sdp_out & ~ES8311_SDP_FMT_MASK) | iface_fmt;
	regmap_write(regmap, ES8311_SDPIN_REG09, es8311->sdp_in);
	regmap_write(regmap, ES8311_SDPOUT_REG0A, es8311->sdp_out);

	/* BCLK 反相：REG06 bit5 */
	regmap_read(regmap, ES8311_CLK_MANAGER_REG06, &regv);
	switch (fmt & SND_SOC_DAIFMT_INV_MASK) {
	case SND_SOC_DAIFMT_IB_NF:
	case SND_SOC_DAIFMT_IB_IF:
		regv |= 0x20;
		break;
	default:
		regv &= ~0x20;
		break;
	}
	regmap_write(regmap, ES8311_CLK_MANAGER_REG06, regv);

	es8311->fmt = fmt;
	return 0;
}

static int es8311_set_dai_tdm_slot(struct snd_soc_dai *dai,
				   unsigned int tx_mask,
				   unsigned int rx_mask,
				   int slots, int slot_width)
{
	/* ES8311 为单声道 codec，固定使用第 1 个时隙（slot 0） */
	dev_dbg(dai->component->dev, "tdm slot: tx=0x%x rx=0x%x slots=%d width=%d\n",
		tx_mask, rx_mask, slots, slot_width);
	return 0;
}

static int es8311_mute(struct snd_soc_dai *dai, int mute, int direction)
{
	struct snd_soc_component *component = dai->component;
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);

	if (direction == SNDRV_PCM_STREAM_PLAYBACK) {
		/* REG31 [6:5]：DAC 静音（pop 抑制） */
		if (mute) {
			/* 停止：先静音 DAC，再关功放，避免关断 pop */
			snd_soc_component_update_bits(component, ES8311_DAC_REG31,
						      0x60, 0x60);
			if (es8311->pa_gpio)
				gpiod_set_value_cansleep(es8311->pa_gpio, 0);
		} else {
			/* 启动：先开功放并等待稳定，再取消 DAC 静音 */
			if (es8311->pa_gpio) {
				gpiod_set_value_cansleep(es8311->pa_gpio, 1);
				usleep_range(5000, 10000);
			}
			snd_soc_component_update_bits(component, ES8311_DAC_REG31,
						      0x60, 0x00);
		}
	}
	return 0;
}

static int es8311_set_bias_level(struct snd_soc_component *component,
				 enum snd_soc_bias_level level)
{

	switch (level) {
	case SND_SOC_BIAS_ON:
		dev_dbg(component->dev, "bias ON\n");
		es8311_start(component);
		break;
	case SND_SOC_BIAS_PREPARE:
		break;
	case SND_SOC_BIAS_STANDBY:
		dev_dbg(component->dev, "bias STANDBY\n");
		/* 保持上电，等待下一次播放 */
		break;
	case SND_SOC_BIAS_OFF:
		dev_dbg(component->dev, "bias OFF\n");
		es8311_stop(component);
		break;
	}
	return 0;
}

/* 48k 系采样率：12.288M MCLK 可整除档位（44.1k 系需 11.2896M，
 * 全志 i2s 平台不支持播放/录音流之间切换 MCLK，故禁用 44.1k 系） */
#define ES8311_RATES \
	(SNDRV_PCM_RATE_8000 | SNDRV_PCM_RATE_16000 | \
	 SNDRV_PCM_RATE_32000 | SNDRV_PCM_RATE_48000 | \
	 SNDRV_PCM_RATE_64000 | SNDRV_PCM_RATE_96000)

#define ES8311_FORMATS \
	(SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE | \
	 SNDRV_PCM_FMTBIT_S24_3LE | SNDRV_PCM_FMTBIT_S32_LE)

static const struct snd_soc_dai_ops es8311_ops = {
	.hw_params	= es8311_pcm_hw_params,
	.set_fmt	= es8311_set_dai_fmt,
	.set_sysclk	= es8311_set_dai_sysclk,
	.set_tdm_slot	= es8311_set_dai_tdm_slot,
	.mute_stream	= es8311_mute,
	.no_capture_mute = 1,
};

static struct snd_soc_dai_driver es8311_dai = {
	.name = "ES8311 HiFi",
	.playback = {
		.stream_name = "Playback",
		.channels_min = 1,
		.channels_max = 2,
		.rates = ES8311_RATES,
		.formats = ES8311_FORMATS,
	},
	.capture = {
		.stream_name = "Capture",
		.channels_min = 1,
		.channels_max = 2,
		.rates = ES8311_RATES,
		.formats = ES8311_FORMATS,
	},
	.ops = &es8311_ops,
};

/* ---------- 电源管理（系统级） ---------- */
static int es8311_suspend(struct snd_soc_component *component)
{
	es8311_stop(component);
	return 0;
}

static int es8311_resume(struct snd_soc_component *component)
{
	es8311_init(component);
	return 0;
}

/* ---------- Component ---------- */
static int es8311_component_probe(struct snd_soc_component *component)
{
	struct es8311_priv *es8311 = snd_soc_component_get_drvdata(component);
	unsigned int id1, id2, ver;
	int ret;

	es8311->component = component;

	/* 芯片 ID 校验（0xFD/0xFE/0xFF），仅打印便于调试 */
	ret = regmap_read(es8311->regmap, ES8311_CHD1_REGFD, &id1);
	if (!ret)
		ret = regmap_read(es8311->regmap, ES8311_CHD2_REGFE, &id2);
	if (!ret)
		ret = regmap_read(es8311->regmap, ES8311_CHVER_REGFF, &ver);
	if (ret)
		dev_info(component->dev, "chip id read failed (%d)\n", ret);
	else
		dev_info(component->dev, "chip id: 0x%02x 0x%02x ver 0x%02x\n",
			 id1, id2, ver);

	/* 初始化序列 */
	es8311_init(component);

	/* 默认 SDP 寄存器缓存 */
	regmap_read(es8311->regmap, ES8311_SDPIN_REG09, &es8311->sdp_in);
	regmap_read(es8311->regmap, ES8311_SDPOUT_REG0A, &es8311->sdp_out);

	dev_info(component->dev, "ES8311 codec probed\n");
	return 0;
}

static const struct snd_soc_component_driver soc_codec_dev_es8311 = {
	.probe			= es8311_component_probe,
	.suspend		= es8311_suspend,
	.resume			= es8311_resume,
	.set_bias_level		= es8311_set_bias_level,

	.controls		= es8311_snd_controls,
	.num_controls		= ARRAY_SIZE(es8311_snd_controls),
	.dapm_widgets		= es8311_dapm_widgets,
	.num_dapm_widgets	= ARRAY_SIZE(es8311_dapm_widgets),
	.dapm_routes		= es8311_dapm_routes,
	.num_dapm_routes	= ARRAY_SIZE(es8311_dapm_routes),
};

/* ---------- I2C ---------- */
static const struct regmap_config es8311_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = ES8311_MAX_REGISTER,
};

static int es8311_i2c_probe(struct i2c_client *i2c)
{
	struct es8311_priv *es8311;
	int ret;

	es8311 = devm_kzalloc(&i2c->dev, sizeof(*es8311), GFP_KERNEL);
	if (!es8311)
		return -ENOMEM;

	i2c_set_clientdata(i2c, es8311);

	es8311->regmap = devm_regmap_init_i2c(i2c, &es8311_regmap_config);
	if (IS_ERR(es8311->regmap))
		return PTR_ERR(es8311->regmap);

	/* 默认从模式、外部 MCLK */
	es8311->master = false;
	es8311->sysclk = 12288000;

	/* 功放 NS4150B EN 引脚（dts: pa-gpios），初始关闭防上电噪声 */
	es8311->pa_gpio = devm_gpiod_get_optional(&i2c->dev, "pa",
						  GPIOD_OUT_LOW);
	if (IS_ERR(es8311->pa_gpio))
		return PTR_ERR(es8311->pa_gpio);
	if (es8311->pa_gpio)
		dev_info(&i2c->dev, "PA enable GPIO ready (PB0)\n");

	ret = devm_snd_soc_register_component(&i2c->dev,
					      &soc_codec_dev_es8311,
					      &es8311_dai, 1);
	if (ret)
		return ret;

	dev_info(&i2c->dev, "ES8311 I2C probe ok (addr 0x%02x)\n",
		 i2c->addr);
	return 0;
}

static const struct i2c_device_id es8311_i2c_id[] = {
	{ "es8311", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, es8311_i2c_id);

static const struct of_device_id es8311_of_match[] = {
	{ .compatible = "everest,es8311" },
	{ }
};
MODULE_DEVICE_TABLE(of, es8311_of_match);

static struct i2c_driver es8311_i2c_driver = {
	.driver = {
		.name = "es8311",
		.of_match_table = es8311_of_match,
	},
	.probe = es8311_i2c_probe,
	.id_table = es8311_i2c_id,
};

module_i2c_driver(es8311_i2c_driver);

MODULE_DESCRIPTION("ASoC ES8311 Low Power Mono Audio CODEC driver");
MODULE_AUTHOR("Orange Pi Zero 3W audio overlay project");
MODULE_LICENSE("GPL v2");