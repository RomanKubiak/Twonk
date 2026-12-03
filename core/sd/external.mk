include $(sort $(wildcard $(BR2_EXTERNAL_GROOVECAN_CORE_PATH)/package/*/*.mk))

# The device-tree overlays (vc4-kms-v3d, ads1115, dwc2 ...) are built from the kernel itself, so
# they match it; the rpi-firmware package's are for the kernel Raspberry Pi OS ships. post-image.sh
# puts them in place of those.
define GROOVECAN_LINUX_OVERLAYS
	$(LINUX_MAKE_ENV) $(BR2_MAKE) $(LINUX_MAKE_FLAGS) -C $(LINUX_DIR) dtbs
endef
LINUX_POST_BUILD_HOOKS += GROOVECAN_LINUX_OVERLAYS
