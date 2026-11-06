// SPDX-License-Identifier: GPL-2.0
/*
 * Dying Gasp / power-loss detector.
 *
 * Binds via DT (compatible = "nomus,dying-gasp"), takes its input line
 * through the gpiod consumer API, maps it to an IRQ, and notifies
 * userspace via a pollable sysfs attribute.
 *
 * Userspace interface:
 *
 *   /sys/devices/platform/dying-gasp/state
 *       reads "1" when the dying gasp line is asserted, "0" otherwise.
 *       poll()/epoll() on POLLPRI wakes on every state CHANGE.
 *
 *   /sys/kernel/debug/dying-gasp/trigger
 *       echo 1 / echo 0 to simulate an event without hardware.
 *
 * Two notes on things that cost real debugging time here:
 *
 * 1. The IRQ comes from gpiod_to_irq() and NOTHING ELSE. Do not add
 *    platform_get_irq() back. If the DT node carries interrupts-extended,
 *    that call returns a DIFFERENT virq for the same hardware line --
 *    one that is mapped but never armed, because it bypasses gpiolib's
 *    to_irq callback. The symptom is a perfectly healthy looking
 *    /proc/interrupts entry whose count never moves while the pin is
 *    visibly toggling. The DT node must NOT have interrupts-extended.
 *
 * 2. The trigger type is passed explicitly in the request flags. With
 *    interrupts-extended gone there is nothing else to set it, and an
 *    IRQ left at IRQ_TYPE_NONE never fires.
 */

#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/ktime.h>
#include <linux/debugfs.h>
#include <linux/sysfs.h>

struct dg_priv {
	struct device		*dev;
	struct gpio_desc	*gpiod;
	int			irq;
	int			state;		/* last reported level */
	struct dentry		*dbg;
};

/* ------------------------------------------------------------------ */
/* sysfs                                                               */
/* ------------------------------------------------------------------ */

static ssize_t state_show(struct device *dev, struct device_attribute *attr,
			  char *buf)
{
	struct dg_priv *dg = dev_get_drvdata(dev);

	return sysfs_emit(buf, "%d\n", dg->state);
}
static DEVICE_ATTR_RO(state);

static struct attribute *dg_attrs[] = {
	&dev_attr_state.attr,
	NULL,
};
ATTRIBUTE_GROUPS(dg);

/*
 * Report a level change to userspace.
 *
 * Only fires when the level actually CHANGED. Reporting every edge would
 * hand userspace a burst of duplicates whenever the line chatters, and on
 * a held-low input would repeat once per debounce window forever.
 *
 * Process context only: sysfs_notify() walks the kernfs tree and takes a
 * mutex, and gpiod_get_value_cansleep() may do I2C. Both are fine in the
 * threaded handler and in a debugfs write; neither is legal in hardirq.
 */
static void dg_report(struct dg_priv *dg, int val)
{
	if (val == dg->state)
		return;

	dg->state = val;

	if (val)
		dev_info(dg->dev, "power failure\n");
	else
		dev_warn(dg->dev, "power restored\n");

	sysfs_notify(&dg->dev->kobj, NULL, "state");
}

/* ------------------------------------------------------------------ */
/* interrupt                                                           */
/* ------------------------------------------------------------------ */

/*
 * Primary handler, hardirq context. Timestamps and debounces only.
 * Nothing that can sleep belongs here.
 */
static irqreturn_t dg_hardirq(int irq, void *data)
{

	return IRQ_WAKE_THREAD;
}

static irqreturn_t dg_thread(int irq, void *data)
{
	struct dg_priv *dg = data;
	int val;

	val = gpiod_get_value_cansleep(dg->gpiod);
	if (val < 0)
		return IRQ_HANDLED;

	dg_report(dg, !val);

	return IRQ_HANDLED;
}

/* ------------------------------------------------------------------ */
/* debugfs trigger                                                     */
/* ------------------------------------------------------------------ */

/*
 * Simulate an event with no hardware. Useful for developing the
 * userspace side and for proving the notification path independently of
 * the GPIO. Runs in process context from a write(), so it exercises
 * dg_report() but none of the timing constraints of a real hardirq.
 */
static int dg_trigger_set(void *data, u64 val)
{
	struct dg_priv *dg = data;

	dev_info(dg->dev, "simulated event, val=%llu\n", val);
	dg_report(dg, val ? 1 : 0);

	return 0;
}
DEFINE_DEBUGFS_ATTRIBUTE(dg_trigger_fops, NULL, dg_trigger_set, "%llu\n");

/* ------------------------------------------------------------------ */
/* probe / remove                                                      */
/* ------------------------------------------------------------------ */

static int dg_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct dg_priv *dg;
	int ret;

	dg = devm_kzalloc(dev, sizeof(*dg), GFP_KERNEL);
	if (!dg)
		return -ENOMEM;

	dg->dev = dev;
	dg->irq = -1;
	platform_set_drvdata(pdev, dg);

	/* Optional, so the driver still loads on a board with no detection
	 * circuit fitted; the debugfs trigger works regardless.
	 */
	dg->gpiod = devm_gpiod_get_optional(dev, "dg", GPIOD_IN);
	if (IS_ERR(dg->gpiod))
		return dev_err_probe(dev, PTR_ERR(dg->gpiod),
				     "failed to get dg-gpios\n");

	if (dg->gpiod) {
		/* gpiod_to_irq ONLY -- see the header comment. */
		dg->irq = gpiod_to_irq(dg->gpiod);
		if (dg->irq < 0)
			return dev_err_probe(dev, dg->irq,
					     "line not irq capable\n");

		dg->state = gpiod_get_value_cansleep(dg->gpiod);
		if (dg->state < 0)
			dg->state = 0;
		else
			dg->state = !dg->state;

		ret = devm_request_threaded_irq(dev, dg->irq, dg_hardirq,
						dg_thread,
						IRQF_ONESHOT |
						IRQF_TRIGGER_RISING |
						IRQF_TRIGGER_FALLING,
						dev_name(dev), dg);
		if (ret)
			return dev_err_probe(dev, ret,
					     "cannot request irq %d\n",
					     dg->irq);
	} else {
		dev_warn(dev, "no dg-gpios, debugfs trigger only\n");
	}

	dg->dbg = debugfs_create_dir("dying-gasp", NULL);
	debugfs_create_file("trigger", 0200, dg->dbg, dg, &dg_trigger_fops);

	dev_info(dev, "ready (irq %d, state %d)\n", dg->irq, dg->state);

	return 0;
}

static void dg_remove(struct platform_device *pdev)
{
	struct dg_priv *dg = platform_get_drvdata(pdev);

	debugfs_remove_recursive(dg->dbg);
	dev_info(&pdev->dev, "removed\n");
}

static const struct of_device_id dg_of_match[] = {
	{ .compatible = "nomus,dying-gasp" },
	{ }
};
MODULE_DEVICE_TABLE(of, dg_of_match);

static struct platform_driver dg_driver = {
	.probe	= dg_probe,
	.remove	= dg_remove,
	.driver	= {
		.name		= "dying-gasp",
		.of_match_table	= dg_of_match,
		.dev_groups	= dg_groups,
	},
};
module_platform_driver(dg_driver);

MODULE_AUTHOR("Nikhil");
MODULE_DESCRIPTION("GPIO dying gasp / power loss detector");
MODULE_LICENSE("GPL");