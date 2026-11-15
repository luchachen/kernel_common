// SPDX-License-Identifier: GPL-2.0
/*
 * RuiJie WLS HDMI input presence detector.
 *
 * The original vendor driver exposed a switch-class device. Use extcon so
 * userspace can consume the same cable state through the upstream interface.
 */

#include <linux/delay.h>
#include <linux/extcon-provider.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/workqueue.h>

#define WLS_HDMI_IN_DEBOUNCE_MS	50
#define WLS_HDMI_IN_SETTLE_MS	100

struct wls_hdmi_in {
	struct device *dev;
	struct gpio_desc *hdmi_in;
	struct extcon_dev *edev;
	struct delayed_work work;
	struct mutex lock;
	int irq;
	int connected;
};

static const unsigned int wls_hdmi_in_cables[] = {
	EXTCON_DISP_HDMI,
	EXTCON_NONE,
};

static void wls_hdmi_in_work(struct work_struct *work)
{
	struct wls_hdmi_in *info = container_of(to_delayed_work(work),
						struct wls_hdmi_in, work);
	bool connected;
	int ret;

	mutex_lock(&info->lock);

	connected = gpiod_get_value_cansleep(info->hdmi_in);
	msleep(WLS_HDMI_IN_SETTLE_MS);

	ret = gpiod_get_value_cansleep(info->hdmi_in);
	if (ret < 0 || ret != connected)
		goto out;

	if (connected == info->connected)
		goto out;

	info->connected = connected;
	extcon_set_state_sync(info->edev, EXTCON_DISP_HDMI, connected);
	dev_info(info->dev, "HDMI input %s\n",
		 connected ? "connected" : "disconnected");

out:
	mutex_unlock(&info->lock);
}

static irqreturn_t wls_hdmi_in_irq(int irq, void *data)
{
	struct wls_hdmi_in *info = data;

	mod_delayed_work(system_wq, &info->work,
			 msecs_to_jiffies(WLS_HDMI_IN_DEBOUNCE_MS));

	return IRQ_HANDLED;
}

static int wls_hdmi_in_probe(struct platform_device *pdev)
{
	struct wls_hdmi_in *info;
	int ret;

	info = devm_kzalloc(&pdev->dev, sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;

	info->dev = &pdev->dev;
	mutex_init(&info->lock);
	INIT_DELAYED_WORK(&info->work, wls_hdmi_in_work);

	info->hdmi_in = devm_gpiod_get(&pdev->dev, "hdmi-in", GPIOD_IN);
	if (IS_ERR(info->hdmi_in))
		return dev_err_probe(&pdev->dev, PTR_ERR(info->hdmi_in),
				     "failed to get HDMI-input GPIO\n");

	info->edev = devm_extcon_dev_allocate(&pdev->dev, wls_hdmi_in_cables);
	if (IS_ERR(info->edev))
		return PTR_ERR(info->edev);

	ret = devm_extcon_dev_register(&pdev->dev, info->edev);
	if (ret)
		return ret;

	info->connected = gpiod_get_value_cansleep(info->hdmi_in);
	if (info->connected < 0)
		return info->connected;

	extcon_set_state_sync(info->edev, EXTCON_DISP_HDMI, info->connected);

	info->irq = gpiod_to_irq(info->hdmi_in);
	if (info->irq < 0)
		return info->irq;

	ret = devm_request_threaded_irq(&pdev->dev, info->irq, NULL,
					wls_hdmi_in_irq,
					IRQF_TRIGGER_RISING |
					IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
					"wls-hdmi-in", info);
	if (ret)
		return ret;

	platform_set_drvdata(pdev, info);
	return 0;
}

static const struct of_device_id wls_hdmi_in_of_match[] = {
	{ .compatible = "ruijie,hdmi_in" },
	{ }
};
MODULE_DEVICE_TABLE(of, wls_hdmi_in_of_match);

static struct platform_driver wls_hdmi_in_driver = {
	.probe = wls_hdmi_in_probe,
	.driver = {
		.name = "ruijie,hdmi_in",
		.of_match_table = wls_hdmi_in_of_match,
	},
};
module_platform_driver(wls_hdmi_in_driver);

MODULE_AUTHOR("Steven Lin <linzhenyun@ruijie.com>");
MODULE_DESCRIPTION("RuiJie WLS HDMI input status driver");
MODULE_LICENSE("GPL");
