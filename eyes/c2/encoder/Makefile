# SPDX-License-Identifier: GPL-2.0-or-later
# amvenc_v4l2.ko, built on the C2 against its own kernel's headers (install.sh does it)
obj-m += amvenc_v4l2.o
KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
