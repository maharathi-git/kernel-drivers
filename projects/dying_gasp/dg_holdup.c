// SPDX-License-Identifier: GPL-2.0
/*
 * Hold-up time measurement for MT7621.
 *
 * TEST INSTRUMENT, NOT PRODUCTION CODE. Do not ship this.
 *
 * On the dying gasp edge, spins in hardirq context writing characters
 * directly to the UART transmit register until the SoC loses power.
 * Each character is exactly 10 bit times, so:
 *
 *     hold-up (us) = chars_received * 10 * 1e6 / baud
 *
 * At 115200 that is 86.8us per character.
 *
 * Deliberately bypasses printk: on 6.x kernels printk may defer console
 * output to irq_work or a printer kthread, neither of which gets to run
 * while we spin here with interrupts disabled. That would measure
 * printk's buffering, not the hardware.
 *
 * Deliberately polls TEMT rather than THRE: THRE lets us fill the 16-byte
 * FIFO, and anything left in the FIFO when the rails collapse never
 * reaches the host. Waiting for the shift register to drain means every
 * character counted is a character that actually completed.
 */

#include <linux/module.h>
#include <linux/of.h>		/* struct of_device_id */
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h>
#include <linux/interrupt.h>
#include <linux/io.h>

/* palmbus 0x1e000000 + 0xc00, the node aliased serial0 */
#define UART_PHYS	0x1e000c00
#define UART_SIZE	0x100

/* ns16550a with reg-shift = <2> */
#define UART_THR	(0 << 2)
#define UART_LSR	(5 << 2)

#define LSR_THRE	BIT(5)	/* holding register empty */
#define LSR_TEMT	BIT(6)	/* holding AND shift register empty */

/*
 * Upper bound on characters emitted.
 *
 * DO NOT RAISE THIS CARELESSLY. The burst loop runs with interrupts
 * disabled, so this value directly sets how long the CPU is deaf:
 *
 *   4096  -> 355ms    fine
 *   8192  -> 711ms    starts provoking the soft-lockup detector
 *   32768 -> 2.8s     RCU stalls, hardware watchdog resets the board
 *   INT_MAX           ~52 hours; the board never comes back
 *
 * If the trigger is spurious and power stays up, the CPU sits here for
 * the full duration. Anything past about 16k turns a failed measurement
 * into a watchdog reset, which looks like "the module stopped working".
 *
 * 16384 is ~1.4s at 115200 -- comfortably past any hold-up this
 * capacitance can deliver, while still short enough to survive a false
 * trigger. Hitting the cap means the trigger was false, not that the
 * board outlasted the measurement.
 */
#define MAX_CHARS	4096


/* Per-character spin bound, generous enough for low baud rates. */
#define TEMT_SPINS	200000

static void __iomem *uart;
static struct gpio_desc *dg_gpiod;
static int dg_irq;

static const char pattern[] = "0123456789";

static irqreturn_t holdup_hardirq(int irq, void *data)
{
	unsigned long flags;
	u32 spins;
	int i;

	local_irq_save(flags);

	/*
	 * Marker so the host can find where the burst began, and so a
	 * capture containing several runs can be split apart.
	 */
	for (spins = TEMT_SPINS;
	     spins && !(ioread32(uart + UART_LSR) & LSR_TEMT); spins--)
		cpu_relax();
	iowrite32('<', uart + UART_THR);

	for (i = 0; i < MAX_CHARS; i++) {
		for (spins = TEMT_SPINS;
		     spins && !(ioread32(uart + UART_LSR) & LSR_TEMT); spins--)
			cpu_relax();

		if (!spins)
			break;	/* UART wedged or already unpowered */

		iowrite32(pattern[i % (sizeof(pattern) - 1)],
			  uart + UART_THR);
	}

	local_irq_restore(flags);

	/* Only reached if power did NOT actually drop. */
	pr_warn("holdup: burst ended after %d chars without power loss\n", i);

	return IRQ_HANDLED;
}

static int holdup_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	int ret;

	dg_gpiod = devm_gpiod_get(dev, "dg", GPIOD_IN);
	if (IS_ERR(dg_gpiod))
		return dev_err_probe(dev, PTR_ERR(dg_gpiod),
				     "no dg-gpios\n");

	dg_irq = gpiod_to_irq(dg_gpiod);
	if (dg_irq < 0)
		return dev_err_probe(dev, dg_irq, "line not irq capable\n");

	uart = ioremap(UART_PHYS, UART_SIZE);
	if (!uart)
		return -ENOMEM;

	/*
	 * IRQF_NO_THREAD keeps this a genuine hardirq even if the kernel is
	 * built with forced IRQ threading. The whole measurement depends on
	 * running immediately, not after a scheduler wakeup.
	 */
	// ret = request_irq(dg_irq, holdup_hardirq,
			  // IRQF_NO_THREAD | IRQF_TRIGGER_RISING,
			  // "dg-holdup", NULL);
	ret = request_irq(dg_irq, holdup_hardirq,
			  IRQF_NO_THREAD | IRQF_TRIGGER_RISING |
			  IRQF_TRIGGER_FALLING,
			  "dg-holdup", NULL);
	if (ret) {
		iounmap(uart);
		return dev_err_probe(dev, ret, "cannot request irq\n");
	}

	/* Print the build parameters. Without this you cannot tell a stale
	 * .ko from a fresh one, and a second copy left in another directory
	 * will silently waste an afternoon.
	 */
	dev_info(dev,
		 "holdup armed: irq %d, max %d chars (%d ms @115200), cut power now\n",
		 dg_irq, MAX_CHARS, (MAX_CHARS * 868) / 10000);
	return 0;
}

static void holdup_remove(struct platform_device *pdev)
{
	free_irq(dg_irq, NULL);
	iounmap(uart);
}

static const struct of_device_id holdup_of_match[] = {
	{ .compatible = "nomus,dying-gasp" },
	{ }
};
MODULE_DEVICE_TABLE(of, holdup_of_match);

static struct platform_driver holdup_driver = {
	.probe	= holdup_probe,
	.remove	= holdup_remove,
	.driver	= {
		.name		= "dg-holdup-test",
		.of_match_table	= holdup_of_match,
	},
};
module_platform_driver(holdup_driver);

MODULE_AUTHOR("Nikhil");
MODULE_DESCRIPTION("Power hold-up time measurement (test only)");
MODULE_LICENSE("GPL");