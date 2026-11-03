# Linux Device Model (LDM)

Among its many features, LDM creates a complex hierarchical tree unifying system components, peripheral devices, and their drivers. This tree is exposed to userspace via the **sysfs** pseudo-filesystem mounted at `/sys`.

## Major Components

In a simplified way, LDM can be thought of as having:

- **Buses** on the system
- **Devices** on them

Fundamentally, every device must reside on a bus. Thus, under the `/sys/bus` hierarchy, all devices can be seen via the buses they reside on.

## Bus Role

A bus's main job is to **organize and recognize** the devices on it. If a new device surfaces, the bus driver will recognize it and bind it to its device driver.

On successful binding, the kernel's driver framework invokes the registered `probe()` method.

The `probe()` method then sets up the device — allocating resources, IRQs, memory setup, etc.

## Modern LDM-Based Driver

A modern LDM-based driver should typically do the following:

1. Register itself to a **specialized kernel framework**
2. Register itself to the **bus**

The kernel framework it registers with depends on the type of device:

| Device          | Bus | Kernel Framework Registration | Bus Registration        |
|-----------------|-----|-------------------------------|-------------------------|
| RTC             | I2C | `rtc_register_device()`       | `i2c_register_driver()` |
| Network adapter | PCI | `register_netdev()`           | `pci_register_driver()` |

> Registering with a specialized kernel framework makes the driver author's job a lot easier — the kernel provides helper routines that take care of I/O details, etc.

## File Operations (`f_ops`)

The `file_operations` structure (`f_ops`) represents all the possible file-related operations that could be issued on a device file, such as:

- `open`
- `release`
- `read`
- `write`
- `ioctl_unlocked`

	`
	static const int file_operations fops_dev = {
		.open = open_dev,
		.release = release_dev,
		.read = read_dev,
		.write = write_dev,
	};
	static struc platform_device hello_dev = {
		...
	.fops = fops_dev,  /* connect to the drivers functionality*/
		...
	};
	`
when a userspace process opens device file and invokes, say `read`, the kernel VFS layer will follow the pointers(`filp->f_ops->open()`) and invokes the function, `read_dev()`, handing over the control to the driver.
we don't need to populate the every member of `f_ops`. if a userspace process tries to access invoke unsupported method, VFS will detect the method pointer as NULL and returns a negetive integer, and glibc will multiply it by -1 and calling userspace errno is set

`
static int open_dev(struct inode *inode, struct file *filp)
{
	char *buf = kzalloc(PATH_MAX, GFP_KERNEL);
	if (unlikely(!buf))
		return -ENOMEM;
	PRINT_CTX();
	pr_info("opening '%s' now; wrt to open file: f_flags = 0x%x\n",
		file_path(filp, buf, PATH_MAX), filp->flags);
		kfree(buf);
		return nonseekable_open(inode, filp);
}
`

the `open()` syscal from userspace on the device file should succeed. now the userspace process will have a valid fd to handle the opened file. upon `read()` from userspace will now invoke the drivers `read_dev()`
`
static ssize_t read_dev(struct file *filp, char __user *buf, size_t n, loff_t *off)
{
	pr_info("to read %zd bytes\n", n);
	retrun n;
}
`

`
#include <linux/uaccess.h>
unsigned long copy_to_user(void __user *to, const void *from, unsigned long n);
unsigned long copy_from_user(void *to, const void __user *from, unsigned long n);
`




