################################################################################
#
# zeroapp - groovecan zero GLSL shader visualizer (EGL/GBM/GLES2, OSC-driven)
#
################################################################################

ZEROAPP_VERSION = 1.0
ZEROAPP_SITE = $(BR2_EXTERNAL_GROOVECAN_PATH)/../src
ZEROAPP_SITE_METHOD = local
ZEROAPP_DEPENDENCIES = libdrm libegl libgles libgbm

define ZEROAPP_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -std=gnu11 -Wall -Wextra \
		-I$(STAGING_DIR)/usr/include/libdrm \
		-o $(@D)/zeroapp $(@D)/main.c \
		-lEGL -lGLESv2 -lgbm -ldrm -lm
endef

define ZEROAPP_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/zeroapp $(TARGET_DIR)/usr/bin/zeroapp
	$(INSTALL) -D -m 0755 $(ZEROAPP_PKGDIR)/zeroapp-run $(TARGET_DIR)/usr/bin/zeroapp-run
	rm -f $(TARGET_DIR)/usr/share/zeroapp/*.frag
	for s in $(BR2_EXTERNAL_GROOVECAN_PATH)/../../shaders/*.frag; do \
		$(INSTALL) -D -m 0644 "$$s" $(TARGET_DIR)/usr/share/zeroapp/`basename "$$s"`; \
	done
endef

define ZEROAPP_INSTALL_INIT_SYSV
	$(INSTALL) -D -m 0755 $(ZEROAPP_PKGDIR)/S90zeroapp $(TARGET_DIR)/etc/init.d/S90zeroapp
endef

$(eval $(generic-package))
