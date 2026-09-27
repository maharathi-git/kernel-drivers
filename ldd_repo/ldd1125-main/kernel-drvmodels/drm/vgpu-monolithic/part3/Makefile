ifneq ($(KERNELRELEASE),)
obj-m := vgpu_pipe.o

else
KDIR          ?= /lib/modules/$(shell uname -r)/build
PWD           := $(shell pwd)
EXTRA_SYMBOLS := $(PWD)/../hw/Module.symvers

all: modules test

modules:
	@if [ ! -f $(EXTRA_SYMBOLS) ]; then \
		echo "ERROR: Build hw/ first: make -C ../hw"; exit 1; \
	fi
	$(MAKE) -C $(KDIR) M=$(PWD) KBUILD_EXTRA_SYMBOLS=$(EXTRA_SYMBOLS) modules

test: test_modeset

test_modeset: test_modeset.c
	$(CC) -Wall -o $@ $< -ldrm -I/usr/include/libdrm

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
	rm -f test_modeset

.PHONY: all modules test clean
endif
