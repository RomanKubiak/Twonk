################################################################################
#
# rpiboot
#
################################################################################

RPIBOOT_VERSION = 20261103-150646
RPIBOOT_SITE = $(call github,raspberrypi,usbboot,$(RPIBOOT_VERSION))
RPIBOOT_LICENSE = Apache-2.0
RPIBOOT_LICENSE_FILES = LICENSE
RPIBOOT_DEPENDENCIES = libusb host-pkgconf

# the tarball has no git history for the Makefile's version string
define RPIBOOT_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) CC="$(TARGET_CC)" PKG_VER=$(RPIBOOT_VERSION) \
		GIT_VER=$(RPIBOOT_VERSION) rpiboot
endef

define RPIBOOT_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/rpiboot $(TARGET_DIR)/usr/bin/rpiboot
endef

$(eval $(generic-package))
