obj-m := vgpu_hw_platform.o

KERNEL_DIR := /lib/modules/$(shell uname -r)/build
PWD        := $(shell pwd)

all:
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) clean

install:
	sudo insmod vgpu_hw_platform.ko

remove:
	sudo rmmod vgpu_hw_platform

.PHONY: all clean install remove
