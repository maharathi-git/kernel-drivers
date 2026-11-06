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
	staic ssize_t read_dev(struct file *filp, char __user *buf, size_t n, loff_t *off)
	{
		char *kbuf = kzalloc(...);
		...
		if (copy_to_user(buf, kbuf, n)) {
			dev_warn(dev, "copy_to_user() failed\n");
			goto read_fail;
		}
		...
		return n;
	read_fail:
		kfree(kbuf);
		return -EIO;
	}
`
both the routines(copy_[from|to]_user()) might, during, their run, cause the process context to page fault and thus sleep; hence they can only be used in process context where it's safe to sleep and never in any kind of atomic or interrupt context

`struct drv_ctx {
	struct device *dev;
	int tx, rx, err, myword;
	u32 config1, config2;
	u64 config3;
#define MAX_BYTES 128
	char secret[MAX_BYTES];
};
static struct drv_ctx *ctx;
`





**Key differences that clear the confusion**

| Aspect                  | Pure char driver (`module_init`)          | Platform driver + char interface          |
|-------------------------|-------------------------------------------|-------------------------------------------|
| When does it appear?    | As soon as module is loaded               | Only when a matching DT/ACPI node exists and probe succeeds |
| Hardware resources      | You hard-code or get them some other way  | Automatically obtained via `platform_get_resource`, `devm_*` helpers |
| Device Tree binding     | None                                      | Required (compatible string)              |
| Multiple instances      | Manual                                    | Natural – one probe per DT node           |
| Power management, runtime PM, suspend | Manual                          | Free (or easy) via `dev_pm_ops`           |
| Interview preference    | Still asked for basics                    | What real drivers look like today         |


## Char device driver skeleton

```c
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>

#define DEV_NAME "mychar"
#define BUF_SZ 1024

static dev_t devno;
static struct cdev my_cdev;
static struct class *my_class;
static char kbuf[BUF_SZ];
static size_t kbuf_len;

static int my_open(struct inode *i, struct file *f)    { pr_info("open\n");  return 0; }
static int my_release(struct inode *i, struct file *f) { pr_info("close\n"); return 0; }

static ssize_t my_read(struct file *f, char __user *ubuf, size_t len, loff_t *off)
{
    if (*off >= kbuf_len) return 0;                       // EOF
    if (len > kbuf_len - *off) len = kbuf_len - *off;
    if (copy_to_user(ubuf, kbuf + *off, len)) return -EFAULT;
    *off += len;
    return len;
}

static ssize_t my_write(struct file *f, const char __user *ubuf, size_t len, loff_t *off)
{
    if (len > BUF_SZ) len = BUF_SZ;
    if (copy_from_user(kbuf, ubuf, len)) return -EFAULT;
    kbuf_len = len;
    return len;
}

static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .open    = my_open,
    .release = my_release,
    .read    = my_read,
    .write   = my_write,
};

static int __init my_init(void)
{
    int ret = alloc_chrdev_region(&devno, 0, 1, DEV_NAME);   // dynamic major/minor
    if (ret) return ret;

    cdev_init(&my_cdev, &fops);
    my_cdev.owner = THIS_MODULE;
    ret = cdev_add(&my_cdev, devno, 1);
    if (ret) goto err_region;

    my_class = class_create(DEV_NAME);          // kernel >= 6.4; older: class_create(THIS_MODULE, DEV_NAME)
    if (IS_ERR(my_class)) { ret = PTR_ERR(my_class); goto err_cdev; }

    device_create(my_class, NULL, devno, NULL, DEV_NAME);    // creates /dev/mychar via udev/devtmpfs
    return 0;

err_cdev:   cdev_del(&my_cdev);
err_region: unregister_chrdev_region(devno, 1);
    return ret;
}

static void __exit my_exit(void)
{
    device_destroy(my_class, devno);
    class_destroy(my_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(devno, 1);
}

module_init(my_init);
module_exit(my_exit);
MODULE_LICENSE("GPL");
```
**Flow to say aloud:** allocate the device number → init and add the cdev with fops → create the class and device node → the user opens `/dev/mychar` → syscalls dispatch through `file_operations`. Cleanup runs in reverse order. Mention `ioctl` (`.unlocked_ioctl`) and `poll` as extensions, and a mutex around `kbuf` for concurrent access.

---

### Modern / platform-device + character driver (recommended)

Most real drivers today are **platform drivers** (or PCI, I2C, SPI, etc.) that also expose a character device interface.

```c
static int my_probe(struct platform_device *pdev)
{
    struct my_device *priv;
    // allocate private data, map registers (devm_ioremap_resource),
    // request IRQ, clocks, regulators, etc.

    // now create the character device part
    alloc_chrdev_region(...);
    cdev_init(...);
    cdev_add(...);
    class_create(...);          // or use an existing class
    device_create(...);         // or device_create_with_groups()

    platform_set_drvdata(pdev, priv);
    return 0;
}

static int my_remove(struct platform_device *pdev)
{
    // reverse of probe: device_destroy, cdev_del, unregister_chrdev_region, etc.
    return 0;
}

static const struct of_device_id my_of_match[] = {
    { .compatible = "vendor,my-device" },
    { }
};
MODULE_DEVICE_TABLE(of, my_of_match);

static struct platform_driver my_driver = {
    .probe  = my_probe,
    .remove = my_remove,
    .driver = {
        .name = "my-char-driver",
        .of_match_table = my_of_match,
    },
};
module_platform_driver(my_driver);
```