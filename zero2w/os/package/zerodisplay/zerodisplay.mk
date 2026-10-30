################################################################################
#
# zerodisplay
#
################################################################################

ZERODISPLAY_VERSION = 1.0
ZERODISPLAY_SITE = $(BR2_EXTERNAL_GROOVECAN_PATH)/package/zerodisplay/src
ZERODISPLAY_SITE_METHOD = local

define ZERODISPLAY_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -std=gnu11 -Wall -Wextra \
		-o $(@D)/dotalive $(@D)/dotalive.c -lm
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -std=gnu11 -Wall -Wextra \
		-o $(@D)/oledstatus $(@D)/oledstatus.c
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -std=gnu11 -Wall -Wextra \
		-o $(@D)/fbanim $(@D)/fbanim.c
endef

define ZERODISPLAY_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/dotalive $(TARGET_DIR)/usr/bin/dotalive
	$(INSTALL) -D -m 0755 $(@D)/oledstatus $(TARGET_DIR)/usr/bin/oledstatus
	$(INSTALL) -D -m 0755 $(@D)/fbanim $(TARGET_DIR)/usr/bin/fbanim
endef

define ZERODISPLAY_INSTALL_INIT_SYSV
	$(INSTALL) -D -m 0755 $(ZERODISPLAY_PKGDIR)/S55fbanim $(TARGET_DIR)/etc/init.d/S55fbanim
	$(INSTALL) -D -m 0755 $(ZERODISPLAY_PKGDIR)/S60dotalive $(TARGET_DIR)/etc/init.d/S60dotalive
	$(INSTALL) -D -m 0755 $(ZERODISPLAY_PKGDIR)/S61oledstatus $(TARGET_DIR)/etc/init.d/S61oledstatus
endef

$(eval $(generic-package))
