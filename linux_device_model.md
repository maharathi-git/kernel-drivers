# Linux Device Model
==> Among it's many features, it creates a complex hierarchial tree unifying system component, peripheral devices and their drivers. this very tree is exposed to userspace via the sysfs pseudo filesystem mounted @ /sys
==> in a simplified way LDM can be thought of having the major components as
    - buses on the system
    - device on them
==> fundamentally every device must reside on a bus, thus under /sys/bus hierarchy, we can see all the devices via the buses they reside on
==> a bus's main job is to organize and recognize the devices on it, if a new device surfaced, then bus driver will recognize the it and bind it to its device driver
==> on successful bound, the kernel's driver framework invokes the registered probe() method.
==> then the probe method sets up the device, allocating resources, IRQs, memory setup, ....
==> modern LDM based driver should typically does the following
    - registers itself to a specialized kernel framework
    - registers itself to bus

    - the kernel framework it registers itself depends on type of device. 
        - a driver for RTC residing on I2C bus will register itself to kernel's RTC framework(rtc_register_device()) and the I2C bus(i2c_register_driver())
        - a driver for network adapter residing on PCI bus will register itself to the kernel's network infrastructure(register_netdev()) and the PCI bus(pci_register_driver())
    - registering with specialized kernel framework makes the driver author's job a lot easier - kernel will provide helper routines to taker of I/O details, .....

==> file operations structures(fops) represents all the possible file related ways that could be issued on a device file, such as
    - open
    - clode
    - read
    - write
    - ioctl_unlocked



# Linux Device Model (LDM)

## Overview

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

## File Operations (`fops`)

The `file_operations` structure (`fops`) represents all the possible file-related operations that could be issued on a device file, such as:

- `open`
- `release`
- `read`
- `write`
- `ioctl_unlocked`   