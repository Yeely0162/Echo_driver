/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _SW42000_TOUCHSCREEN_H_
#define _SW42000_TOUCHSCREEN_H_

#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/interrupt.h>
#include <linux/mutex.h>
#include <linux/workqueue.h>

#define SW42000_DRIVER_NAME      "sw42000_touchscreen"
#define SW42000_MAX_TOUCH_POINTS 10

struct sw42000_touch_point {
	u8 id;
	bool active;
	u16 x;
	u16 y;
	u8 pressure;
	u16 width_major;
	u16 width_minor;
	s8 orientation;
};

struct sw42000_platform_data {
	u32 max_x;
	u32 max_y;
	u32 max_pressure;
	u32 max_width_major;
	u32 max_width_minor;
	u32 max_orientation;
	u32 max_id;
	u32 hw_reset_delay;
};

struct sw42000_data {
	struct i2c_client *client;
	struct input_dev *input_dev;
	struct sw42000_platform_data *pdata;
	struct gpio_desc *reset_gpio;
	struct delayed_work polling_work;
	struct mutex lock;
	int irq;
	bool irq_requested;
	bool enabled;
	bool polling_mode;
	struct sw42000_touch_point touch_points[SW42000_MAX_TOUCH_POINTS];
	unsigned int touch_count;
	/* Last state pushed into the input core (suppresses redundant polls). */
	struct sw42000_touch_point reported_points[SW42000_MAX_TOUCH_POINTS];
	unsigned int reported_count;
	bool have_reported;
};

#endif /* _SW42000_TOUCHSCREEN_H_ */
