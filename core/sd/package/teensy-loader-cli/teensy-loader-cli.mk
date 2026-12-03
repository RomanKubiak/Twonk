################################################################################
#
# teensy-loader-cli
#
################################################################################

TEENSY_LOADER_CLI_VERSION = 03fca4156c244c7ad36bd368cf6e24531dbd566a
TEENSY_LOADER_CLI_SITE = $(call github,PaulStoffregen,teensy_loader_cli,$(TEENSY_LOADER_CLI_VERSION))
TEENSY_LOADER_CLI_LICENSE = GPL-3.0
TEENSY_LOADER_CLI_LICENSE_FILES = gpl3.txt
TEENSY_LOADER_CLI_DEPENDENCIES = libusb-compat

# the Linux build is one file against libusb 0.1 (libusb-compat)
define TEENSY_LOADER_CLI_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -Wall -DUSE_LIBUSB -o $(@D)/teensy_loader_cli \
		$(@D)/teensy_loader_cli.c $(TARGET_LDFLAGS) -lusb
endef

define TEENSY_LOADER_CLI_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/teensy_loader_cli $(TARGET_DIR)/usr/bin/teensy_loader_cli
endef

$(eval $(generic-package))
