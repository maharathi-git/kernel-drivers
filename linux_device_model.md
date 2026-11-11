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

both the routines(copy_[from|to]\_user()) might, during, their run, cause the process context to page fault and thus sleep; hence they can only be used in process context where it's safe to sleep and never in any kind of atomic or interrupt context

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
a simple 'driver context' private data structure.

---
## user-kernal communication pathways
the following are the ways to interface between the user and kernel space:
- `procfs`
- `sysfs`
- `debugfs`
- `netlink`
- `ioctl`
- **procfs** is often used for status reporting and debugging core kernel systems.
    - it is a virtual fs, mounted at `/proc`, and it's content is in ram and volatile.
    - `procfs` is an Application Binary Interface, the kernel community doesn't guarantee that it remains stable, so it off-bounds to driver authors

- **sysfs** is a the modern device model, it consists a series of complex hierarchial trees modelling all the device on present on the system. `sysfs` encompases the following:
    - every bus present on the system 
    - every device present on every bus
    - every device driver bound to a device on bus
- thus it's not just peripheral devices but also the underlying system buses, the devices on each bus and the device driver bound or that will bind to a device, that are created at runtime and maintained by the device model.
- whenever a device surfaces, the driver core generates the required virtual files under sysfs tree

    
    `device_create_file(struct device *dev, const struct device_attribute *attr);`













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

These five functions form the standard registration sequence for a Linux character device driver:

| API | Purpose |
|-----|---------|
| `alloc_chrdev_region()` | Dynamically allocates a range of (major, minor) device numbers |
| `cdev_alloc()` | Allocates a `struct cdev` in memory |
| `cdev_add()` | Makes the cdev live in the kernel — its file ops become reachable |
| `class_create()` | Creates a device class under `/sys/class/` |
| `device_create()` | Creates a device node under the class; triggers **udev** to create `/dev/<name>` |

---

### `alloc_chrdev_region()`

```c
int alloc_chrdev_region(dev_t *dev, unsigned baseminor, unsigned count, const char *name);
```

| Arg | Meaning |
|-----|---------|
| `dev` | **Output** — receives the first assigned `(major, minor)` pair |
| `baseminor` | First minor number in the requested range (usually `0`) |
| `count` | Number of consecutive minor numbers to reserve |
| `name` | Human-readable name for the device/driver (shown in `/proc/devices`) |

The **major number is chosen dynamically** by the kernel. Returns `0` on success, negative errno on failure.

---

### `cdev_alloc()`

```c
struct cdev *cdev_alloc(void);
```

No arguments. Allocates and returns a `struct cdev`, or `NULL` on failure. After allocation you must:
- Set `cdev->ops = &my_fops;`
- Set `cdev->owner = THIS_MODULE;`

(Alternatively, embed a `struct cdev` in your own struct and use `cdev_init()` instead.)

---

### `cdev_add()`

```c
int cdev_add(struct cdev *p, dev_t dev, unsigned count);
```

| Arg | Meaning |
|-----|---------|
| `p` | The initialized `struct cdev` |
| `dev` | First device number (major+minor) this cdev is responsible for |
| `count` | Number of consecutive minor numbers covered |

Once this succeeds the device is **live** — the kernel will dispatch `open`/`read`/`write`/`close` to your `file_operations`. Returns `0` or negative errno.

---

### `class_create()`

```c
struct class *class_create(struct module *owner, const char *name);
// (kernel ≥ 6.4 simplified to class_create(const char *name))
```

| Arg | Meaning |
|-----|---------|
| `owner` | Usually `THIS_MODULE`; prevents module unload while class is in use |
| `name` | Class name — creates `/sys/class/<name>/` |

Returns a `struct class *` (check with `IS_ERR()`). This is what **udev** watches to decide it should create a device node.

---

### `device_create()`

```c
struct device *device_create(struct class *class, struct device *parent,
                             dev_t devt, void *drvdata,
                             const char *fmt, ...);
```

| Arg | Meaning |
|-----|---------|
| `class` | The class returned by `class_create()` |
| `parent` | Parent device, or `NULL` |
| `devt` | The device number (same one from `alloc_chrdev_region`) |
| `drvdata` | Driver-private data pointer (usually `NULL`) |
| `fmt, ...` | Printf-style format for the device node name (e.g. `"mydev%d"`) |

Creates `/sys/class/<class>/<name>/` and emits a **uevent**; userspace **udev** (or mdev) then creates the actual `/dev/<name>` node. Returns `struct device *` or `ERR_PTR(-errno)`.

---

### Typical init sequence

```c
alloc_chrdev_region(&devt, 0, 1, "mydev");   // 1. get a device number
cdev = cdev_alloc();                          // 2. get a cdev
cdev->ops   = &my_fops;
cdev->owner = THIS_MODULE;
cdev_add(cdev, devt, 1);                      // 3. make it live
my_class = class_create(THIS_MODULE, "mydev"); // 4. create class
device_create(my_class, NULL, devt, NULL, "mydev0"); // 5. udev → /dev/mydev0
```

Cleanup is the reverse: `device_destroy()` → `class_destroy()` → `cdev_del()` → `unregister_chrdev_region()`.



```c
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/platform_device.h>
#include <linux/fs.h>
#include <linux/cdev.h>

#define NAME "gt2"

static struct cdev *gt2;
static dev_t mydev;
static struct class *gt2_class;

static int gt2_open(struct inode *indoe, struct file *file) {
    pr_info("%s() invoked\n", __func__);
    return 0;
}

static int gt2_release(struct inode *inode, struct file *file) {
    pr_info("%s() invoked\n", __func__);
    return 0;
}

static ssize_t gt2_write(struct file *fp, const char __user *buf, size_t len, loff_t *offset) {
    pr_info("%s() invoked: recieved %d bytes\n", __func__, len);
    return len;
}

static ssize_t gt2_read(struct file *fp, char __user *buf, size_t len, loff_t *offset) {
    pr_info("%s() invoked: read %d bytes\n", __func__, len);
    return len;
}

static struct file_operations fops = {
    .owner = THIS_MODULE,
    .read  = gt2_read,
    .write = gt2_write,
    .open = gt2_open,
    .release = gt2_release
};

static int gt2_probe(void) {
    int ret = 0, minor = 0;

    ret = alloc_chrdev_region(&mydev, minor, 0, NAME);
    if (ret < 0) {
        pr_err("alloc_chrdev_region failed\n");
        return ret;
    }

    gt2 = cdev_alloc();
    cdev_init(gt2, &fops);
    gt2->owner = THIS_MODULE;   // ← important: prevents module unload while open

    ret = cdev_add(gt2, mydev, 1);
    if (ret < 0) {
        pr_err("error registering device driver\n");
        goto err_cdev;
    }

    /* Create device class and node — this is what was missing */
    gt2_class = class_create(NAME);
    if (IS_ERR(gt2_class)) {
        ret = PTR_ERR(gt2_class);
        pr_err("class_create failed\n");
        goto err_class;
    }

    device_create(gt2_class, NULL, mydev, NULL, NAME);

    pr_info("driver registered %s (major=%d)\n", NAME, MAJOR(mydev));
    return 0;

err_class:
    cdev_del(gt2);
err_cdev:
    unregister_chrdev_region(mydev, 1);
    return ret;
}

static void gt2_remove(void) {
    device_destroy(gt2_class, mydev);   // ← remove /dev/gt2
    class_destroy(gt2_class);           // ← remove /sys/class/gt2_drv
    cdev_del(gt2);
    unregister_chrdev_region(mydev, 1);
    pr_info("%s: device detached\n", __func__);
}

module_init(gt2_probe);
module_exit(gt2_remove);

MODULE_AUTHOR("nikhileshwar");
MODULE_DESCRIPTION("a simple char driver");
MODULE_LICENSE("Dual MIT/GPL");
```
**Flow to say aloud:** allocate the device number → init and add the cdev with fops → create the class and device node → the user opens `/dev/gt2` → syscalls dispatch through `file_operations`. Cleanup runs in reverse order. Mention `ioctl` (`.unlocked_ioctl`) and `poll` as extensions, and a mutex around `kbuf` for concurrent access.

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