// SPDX-License-Identifier: GPL-2.0-only
/*
 * SW42000 I2C multi-touch touchscreen driver
 *
 * Integrated for Orange Pi Zero 3W / Allwinner A733 (sun60iw2).
 * Uses descriptor-based GPIO handling, the I2C client's firmware-described
 * IRQ, and Linux Type-B multitouch slot tracking.
 */
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/kernel.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/property.h>
#include <linux/slab.h>
#include <linux/stdarg.h>
#include <linux/workqueue.h>

#include "sw42000_touchscreen.h"

#define SW42000_DEBUG             0
#define SW42000_POLL_INTERVAL_MS  16

/*
 * The controller's INT line is latched active-low and the board's EINT path
 * (sunxi PIO bank K) does not deliver the subsequent edges reliably, so the
 * driver reads the status frame on a 16 ms timer by default.  Boot with
 * sw42000_touchscreen.use_irq=1 to try the firmware INT line instead.
 */
static bool use_irq;
module_param(use_irq, bool, 0444);
MODULE_PARM_DESC(use_irq, "Use the firmware INT line instead of 16 ms polling");

#if SW42000_DEBUG
#define sw42000_dbg(dev, fmt, ...) dev_dbg(dev, fmt, ##__VA_ARGS__)
#else
#define sw42000_dbg(dev, fmt, ...) do { } while (0)
#endif

struct sw42000_touch_data {
	u32 track_id:5;
	u32 tool_type:3;
	u32 angle:8;
	u32 event:2;
	u32 x:14;
	u32 y:14;
	u32 pressure:8;
	u32 reserve1:10;
	u32 reserve2:4;
	u32 width_major:14;
	u32 width_minor:14;
} __packed;

struct sw42000_touch_info {
	u32 ic_status;
	u32 tc_status;
	u32 wakeup_type:8;
	u32 touch_cnt:5;
	u32 button_cnt:3;
	u32 self_recal:2;
	u32 mutual_recal:2;
	u32 abnormal1_recal:2;
	u32 abnormal2_recal:2;
	u32 current_mode:1;
	u32 rmdiff:7;
	struct sw42000_touch_data data[SW42000_MAX_TOUCH_POINTS];
} __packed;

static const u8 cmd_get_irq_info[] = { 0x26, 0x00 };

/* I2C transport helpers */
static int sw42000_i2c_write_reg(struct sw42000_data *ts, u8 *data, int len)
{
    struct i2c_msg msg = {
        .addr = ts->client->addr,
        .flags = 0,
        .len = len,
        .buf = data,
    };

    sw42000_dbg(&ts->client->dev, "I2C Write: len=%d, data=%*ph\n", len, min(len, 8), data);

    int ret = i2c_transfer(ts->client->adapter, &msg, 1);
    if (ret != 1) {
        dev_err(&ts->client->dev, "SW42000 write failed: len=%d, ret=%d\n", len, ret);
        return ret < 0 ? ret : -EIO;
    }

    return 0;
}

static int sw42000_i2c_write_read(struct sw42000_data *ts, u8 *write_data, int write_len,
                                  u8 *read_data, int read_len)
{
    struct i2c_msg msgs[] = {
        {
            .addr = ts->client->addr,
            .flags = 0,
            .len = write_len,
            .buf = write_data,
        },
        {
            .addr = ts->client->addr,
            .flags = I2C_M_RD,
            .len = read_len,
            .buf = read_data,
        },
    };

    int ret = i2c_transfer(ts->client->adapter, msgs, 2);

    sw42000_dbg(&ts->client->dev, "I2C WriteRead: write_len=%d, read_len=%d, ret=%d\n",
                write_len, read_len, ret);

    if (ret != 2) {
        dev_err(&ts->client->dev, "SW42000 write-read failed: ret=%d\n", ret);
        return ret < 0 ? ret : -EIO;
    }

    return 0;
}

/* I2C写入 */
static int WA(struct sw42000_data *ts, u8 arg1, ...)
{
    u8 cmd[6];
    va_list args;
    int i = 0;

    va_start(args, arg1);
    cmd[i++] = arg1;

    /* 根据第一个参数决定有多少个参数 */
    int param_count = (arg1 == 0x40 || arg1 == 0x4f || arg1 == 0x4c) ? 5 : 1;

    for (int j = 1; j < param_count + 1 && i < 6; j++) {
        cmd[i++] = (u8)va_arg(args, int);
    }
    va_end(args);

    return sw42000_i2c_write_reg(ts, cmd, i);
}

/* 完整初始化序列 */
static int sw42000_device_init(struct sw42000_data *ts)
{
    int ret;

    dev_info(&ts->client->dev, "Initializing SW42000 with Windows driver sequence\n");

    /* 初始化序列 */
    ret = WA(ts, 0x40, 0x1c, 0x5a, 0x5a, 0x5a, 0x5a); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0xa5, 0xa5, 0xa5, 0xa5); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0xf0, 0xf0, 0xf0, 0xf0); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0x0f, 0x0f, 0x0f, 0x0f); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0x00, 0xff, 0x00, 0xff); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0xff, 0x00, 0xff, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0x00, 0x00, 0xff, 0xff); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0xff, 0xff, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0xff, 0xff, 0xff, 0xff); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x40, 0x1c, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1c); if (ret < 0) return ret;
    ret = WA(ts, 0x06, 0x42); if (ret < 0) return ret;
    ret = WA(ts, 0x26, 0x44); if (ret < 0) return ret;
    ret = WA(ts, 0x26, 0x5b); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x5d); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x5e); if (ret < 0) return ret;
    ret = WA(ts, 0x00, 0x1b); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0xe4, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4c, 0x00, 0x01, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4c, 0x01, 0x01, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x6a, 0x01, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x6d, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x6f, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x67, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x30, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4c, 0x03, 0x11, 0x03, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x06, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x06, 0x01); if (ret < 0) return ret;
    ret = WA(ts, 0x0c, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x30, 0x00, 0x00, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4c, 0x03, 0x11, 0x03, 0x00, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x06, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x06, 0x01); if (ret < 0) return ret;
    ret = WA(ts, 0x0c, 0x00); if (ret < 0) return ret;
    ret = WA(ts, 0x4f, 0x6f, 0x01, 0x00, 0x00, 0x00); if (ret < 0) return ret;

    dev_info(&ts->client->dev, "SW42000 initialization completed successfully\n");
    return 0;
}

/* Read one complete controller frame and retain hardware contact IDs. */
static int sw42000_read_touch_data(struct sw42000_data *ts)
{
	struct sw42000_touch_info touch_info;
	unsigned int count;
	unsigned int i;
	int ret;

	ret = sw42000_i2c_write_read(ts, (u8 *)cmd_get_irq_info,
				     sizeof(cmd_get_irq_info),
				     (u8 *)&touch_info, sizeof(touch_info));
	if (ret)
		return ret;

	memset(ts->touch_points, 0, sizeof(ts->touch_points));
	count = min_t(unsigned int, touch_info.touch_cnt,
		      min_t(u32, ts->pdata->max_id, SW42000_MAX_TOUCH_POINTS));
	ts->touch_count = count;
	if (touch_info.touch_cnt > count)
		dev_warn_ratelimited(&ts->client->dev,
				     "touch count %u exceeds configured slots; truncating\n",
				     touch_info.touch_cnt);

	for (i = 0; i < count; i++) {
		const struct sw42000_touch_data *raw = &touch_info.data[i];
		struct sw42000_touch_point *point = &ts->touch_points[i];

		if (raw->x > ts->pdata->max_x || raw->y > ts->pdata->max_y) {
			dev_warn_ratelimited(&ts->client->dev,
					     "invalid touch coordinates x=%u y=%u\n",
					     raw->x, raw->y);
			continue;
		}

		point->id = raw->track_id;
		point->x = raw->x;
		point->y = raw->y;
		point->pressure = raw->pressure;
		point->width_major = raw->width_major;
		point->width_minor = raw->width_minor;
		point->orientation = (s8)raw->angle;
		point->active = raw->event != 3;
	}

	return 0;
}

/*
 * Drain a frame that is already pending, without reporting it.
 *
 * The controller latches INT low for as long as a status frame is unread,
 * so a pending frame at probe/resume time must be consumed before the
 * falling-edge IRQ is armed: INT is only *released* by reading the frame,
 * which is what makes the next touch produce a new falling edge.
 */
static void sw42000_drain_pending(struct sw42000_data *ts)
{
	int ret;

	mutex_lock(&ts->lock);
	ret = sw42000_read_touch_data(ts);
	mutex_unlock(&ts->lock);

	if (ret)
		dev_warn(&ts->client->dev,
			 "failed to drain pending touch frame: %d\n", ret);
}

/*
 * Polling reads the same frame ~60 times per second whether or not the panel
 * is touched, so only push a new input frame when the contact state really
 * changed.  This keeps an idle panel from generating a 60 Hz event stream.
 */
static bool sw42000_state_changed(struct sw42000_data *ts)
{
	unsigned int i;

	if (!ts->have_reported || ts->reported_count != ts->touch_count)
		return true;

	for (i = 0; i < ts->touch_count; i++) {
		const struct sw42000_touch_point *a = &ts->touch_points[i];
		const struct sw42000_touch_point *b = &ts->reported_points[i];

		if (a->id != b->id || a->active != b->active)
			return true;
		if (!a->active)
			continue;
		if (a->x != b->x || a->y != b->y ||
		    a->pressure != b->pressure ||
		    a->width_major != b->width_major ||
		    a->width_minor != b->width_minor ||
		    a->orientation != b->orientation)
			return true;
	}

	return false;
}

/*
 * Report contacts by their controller tracking key, not by packet order.
 * INPUT_MT_DROP_UNUSED releases contacts that are absent from this frame.
 */
static void sw42000_report_touch_data(struct sw42000_data *ts)
{
	unsigned int i;
	unsigned int active_count = 0;

	for (i = 0; i < ts->touch_count; i++) {
		struct sw42000_touch_point *point = &ts->touch_points[i];
		int slot;

		if (!point->active)
			continue;

		slot = input_mt_get_slot_by_key(ts->input_dev, point->id);
		if (slot < 0) {
			dev_warn_ratelimited(&ts->client->dev,
					     "no free multitouch slot for contact %u\n",
					     point->id);
			continue;
		}

		active_count++;
		input_mt_slot(ts->input_dev, slot);
		input_mt_report_slot_state(ts->input_dev, MT_TOOL_FINGER, true);
		input_report_abs(ts->input_dev, ABS_MT_POSITION_X, point->x);
		input_report_abs(ts->input_dev, ABS_MT_POSITION_Y, point->y);
		input_report_abs(ts->input_dev, ABS_MT_PRESSURE, point->pressure);
		input_report_abs(ts->input_dev, ABS_MT_TOUCH_MAJOR, point->width_major);
		input_report_abs(ts->input_dev, ABS_MT_TOUCH_MINOR, point->width_minor);
		input_report_abs(ts->input_dev, ABS_MT_ORIENTATION,
				 point->orientation);
	}

	input_report_key(ts->input_dev, BTN_TOUCH, active_count > 0);
	input_mt_sync_frame(ts->input_dev);
	input_sync(ts->input_dev);

	memcpy(ts->reported_points, ts->touch_points,
	       sizeof(ts->reported_points));
	ts->reported_count = ts->touch_count;
	ts->have_reported = true;
}

static int sw42000_hw_reset(struct sw42000_data *ts)
{
	if (!ts->reset_gpio)
		return -EINVAL;

	/* reset-gpios is active-low in the board overlay; gpiod uses logical values. */
	gpiod_set_value_cansleep(ts->reset_gpio, 1);
	msleep(ts->pdata->hw_reset_delay);
	gpiod_set_value_cansleep(ts->reset_gpio, 0);
	msleep(ts->pdata->hw_reset_delay * 2);

	return 0;
}


static struct sw42000_platform_data *sw42000_parse_dt(struct device *dev)
{
	struct sw42000_platform_data *pdata;

	pdata = devm_kzalloc(dev, sizeof(*pdata), GFP_KERNEL);
	if (!pdata)
		return ERR_PTR(-ENOMEM);

	if (device_property_read_u32(dev, "max-x", &pdata->max_x))
		pdata->max_x = 1080;
	if (device_property_read_u32(dev, "max-y", &pdata->max_y))
		pdata->max_y = 1240;
	if (device_property_read_u32(dev, "max-pressure", &pdata->max_pressure))
		pdata->max_pressure = 255;
	if (device_property_read_u32(dev, "max-width-major", &pdata->max_width_major))
		pdata->max_width_major = pdata->max_x;
	if (device_property_read_u32(dev, "max-width-minor", &pdata->max_width_minor))
		pdata->max_width_minor = pdata->max_y;
	if (device_property_read_u32(dev, "max-orientation", &pdata->max_orientation))
		pdata->max_orientation = 90;
	if (device_property_read_u32(dev, "max-id", &pdata->max_id))
		pdata->max_id = SW42000_MAX_TOUCH_POINTS;
	if (device_property_read_u32(dev, "hw-reset-delay-ms", &pdata->hw_reset_delay))
		pdata->hw_reset_delay = 50;

	if (!pdata->max_x || !pdata->max_y || !pdata->max_id ||
	    pdata->max_id > SW42000_MAX_TOUCH_POINTS)
		return ERR_PTR(-EINVAL);

	return pdata;
}

static irqreturn_t sw42000_irq_thread(int irq, void *data)
{
	struct sw42000_data *ts = data;

	int ret;

	(void)irq;
	mutex_lock(&ts->lock);
	if (!ts->enabled) {
		mutex_unlock(&ts->lock);
		return IRQ_HANDLED;
	}

	ret = sw42000_read_touch_data(ts);
	if (!ret)
		sw42000_report_touch_data(ts);
	else
		dev_err_ratelimited(&ts->client->dev,
				    "failed to read touch frame: %d\n", ret);
	mutex_unlock(&ts->lock);

	return IRQ_HANDLED;
}

static void sw42000_polling_work(struct work_struct *work)
{
	struct sw42000_data *ts = container_of(to_delayed_work(work),
					      struct sw42000_data, polling_work);
	int ret;

	mutex_lock(&ts->lock);
	if (ts->enabled) {
		ret = sw42000_read_touch_data(ts);
		if (ret)
			dev_dbg_ratelimited(&ts->client->dev,
					    "poll read failed: %d\n", ret);
		else if (sw42000_state_changed(ts))
			sw42000_report_touch_data(ts);
	}
	mutex_unlock(&ts->lock);

	if (READ_ONCE(ts->enabled) && ts->polling_mode)
		schedule_delayed_work(&ts->polling_work,
				      msecs_to_jiffies(SW42000_POLL_INTERVAL_MS));
}

static int sw42000_probe(struct i2c_client *client)
{
	struct sw42000_data *ts;
	struct sw42000_platform_data *pdata;
	int ret;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
		return dev_err_probe(&client->dev, -EOPNOTSUPP,
				     "adapter does not support plain I2C transfers\n");
	if (client->irq < 0)
		return dev_err_probe(&client->dev, client->irq,
				     "failed to resolve touchscreen IRQ\n");

	pdata = sw42000_parse_dt(&client->dev);
	if (IS_ERR(pdata))
		return dev_err_probe(&client->dev, PTR_ERR(pdata),
				     "invalid touchscreen properties\n");

	ts = devm_kzalloc(&client->dev, sizeof(*ts), GFP_KERNEL);
	if (!ts)
		return -ENOMEM;

	ts->client = client;
	ts->pdata = pdata;
	mutex_init(&ts->lock);
	INIT_DELAYED_WORK(&ts->polling_work, sw42000_polling_work);
	i2c_set_clientdata(client, ts);

	ts->reset_gpio = devm_gpiod_get(&client->dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ts->reset_gpio))
		return dev_err_probe(&client->dev, PTR_ERR(ts->reset_gpio),
				     "failed to acquire reset GPIO\n");

	ret = sw42000_hw_reset(ts);
	if (ret)
		return dev_err_probe(&client->dev, ret, "hardware reset failed\n");

	ret = sw42000_device_init(ts);
	if (ret)
		return dev_err_probe(&client->dev, ret, "controller initialization failed\n");

	ts->input_dev = devm_input_allocate_device(&client->dev);
	if (!ts->input_dev)
		return -ENOMEM;

	ts->input_dev->name = "SW42000 Multi-Touch Touchscreen";
	ts->input_dev->id.bustype = BUS_I2C;
	ts->input_dev->id.vendor = 0x1004;
	ts->input_dev->id.product = 0x4200;
	__set_bit(INPUT_PROP_DIRECT, ts->input_dev->propbit);
	input_set_capability(ts->input_dev, EV_KEY, BTN_TOUCH);
	input_set_abs_params(ts->input_dev, ABS_MT_POSITION_X, 0,
			     pdata->max_x, 0, 0);
	input_set_abs_params(ts->input_dev, ABS_MT_POSITION_Y, 0,
			     pdata->max_y, 0, 0);
	input_set_abs_params(ts->input_dev, ABS_MT_PRESSURE, 0,
			     pdata->max_pressure, 0, 0);
	input_set_abs_params(ts->input_dev, ABS_MT_TOUCH_MAJOR, 0,
			     pdata->max_width_major, 0, 0);
	input_set_abs_params(ts->input_dev, ABS_MT_TOUCH_MINOR, 0,
			     pdata->max_width_minor, 0, 0);
	input_set_abs_params(ts->input_dev, ABS_MT_ORIENTATION,
			     -(int)pdata->max_orientation,
			     pdata->max_orientation, 0, 0);

	ret = input_mt_init_slots(ts->input_dev, pdata->max_id,
			  INPUT_MT_DIRECT | INPUT_MT_DROP_UNUSED);
	if (ret)
		return dev_err_probe(&client->dev, ret,
				     "failed to initialize multitouch slots\n");

	ret = input_register_device(ts->input_dev);
	if (ret)
		return dev_err_probe(&client->dev, ret,
				     "failed to register input device\n");

	ts->enabled = true;
	ts->irq = client->irq;
	if (ts->irq > 0 && use_irq) {
		/*
		 * INT is active-low and latched: the controller pulls it low
		 * when a status frame is ready and releases it only when that
		 * frame is read.  The chip asserts INT right after the init
		 * sequence, i.e. before (or while) this IRQ is registered, so
		 * a falling-edge request by itself loses that first assertion
		 * and the line then stays low forever.  Drain the pending
		 * frame immediately after arming the IRQ: INT goes back high
		 * and every later touch generates a fresh falling edge that
		 * the threaded handler consumes.
		 */
		ret = devm_request_threaded_irq(&client->dev, ts->irq, NULL,
						sw42000_irq_thread,
						IRQF_ONESHOT | IRQF_TRIGGER_FALLING,
						SW42000_DRIVER_NAME, ts);
		if (ret)
			return dev_err_probe(&client->dev, ret,
					     "failed to request touchscreen IRQ\n");
		ts->irq_requested = true;
		sw42000_drain_pending(ts);
	} else {
		ts->polling_mode = true;
		schedule_delayed_work(&ts->polling_work,
				      msecs_to_jiffies(SW42000_POLL_INTERVAL_MS));
		dev_info(&client->dev,
			 "reading status frames every %u ms (%s)\n",
			 SW42000_POLL_INTERVAL_MS,
			 ts->irq > 0 ? "INT line unused, use_irq=0"
				     : "no firmware IRQ supplied");
	}

	dev_info(&client->dev, "SW42000 touchscreen ready (%u slots, %ux%u)\n",
		 pdata->max_id, pdata->max_x, pdata->max_y);
	return 0;
}

static void sw42000_remove(struct i2c_client *client)
{
	struct sw42000_data *ts = i2c_get_clientdata(client);

	mutex_lock(&ts->lock);
	ts->enabled = false;
	mutex_unlock(&ts->lock);

	if (ts->irq_requested)
		disable_irq(ts->irq);
	if (ts->polling_mode)
		cancel_delayed_work_sync(&ts->polling_work);
}

static int sw42000_suspend(struct device *dev)
{
	struct sw42000_data *ts = dev_get_drvdata(dev);

	mutex_lock(&ts->lock);
	ts->enabled = false;
	mutex_unlock(&ts->lock);

	if (ts->irq_requested)
		disable_irq(ts->irq);
	if (ts->polling_mode)
		cancel_delayed_work_sync(&ts->polling_work);

	return 0;
}

static int sw42000_resume(struct device *dev)
{
	struct sw42000_data *ts = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&ts->lock);
	ret = sw42000_hw_reset(ts);
	if (!ret)
		ret = sw42000_device_init(ts);
	if (!ret) {
		ts->enabled = true;
	}
	mutex_unlock(&ts->lock);
	if (ret)
		return ret;

	if (ts->irq_requested) {
		enable_irq(ts->irq);
		/* Re-init leaves INT latched low; release it for edge IRQs. */
		sw42000_drain_pending(ts);
	} else if (ts->polling_mode)
		schedule_delayed_work(&ts->polling_work,
				      msecs_to_jiffies(SW42000_POLL_INTERVAL_MS));

	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(sw42000_pm_ops, sw42000_suspend, sw42000_resume);

static const struct i2c_device_id sw42000_id[] = {
	{ SW42000_DRIVER_NAME, 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, sw42000_id);

static const struct of_device_id sw42000_of_match[] = {
	{ .compatible = "lge_sub,sw42000_sub" },
	{ }
};
MODULE_DEVICE_TABLE(of, sw42000_of_match);

static struct i2c_driver sw42000_driver = {
	.driver = {
		.name = SW42000_DRIVER_NAME,
		.of_match_table = sw42000_of_match,
		.pm = pm_sleep_ptr(&sw42000_pm_ops),
	},
	.probe = sw42000_probe,
	.remove = sw42000_remove,
	.id_table = sw42000_id,
};
module_i2c_driver(sw42000_driver);

MODULE_AUTHOR("Orange Pi Zero 3W SW42000 integration");
MODULE_DESCRIPTION("LG SW42000 I2C multi-touch touchscreen driver");
MODULE_LICENSE("GPL");
MODULE_VERSION("1.0");
