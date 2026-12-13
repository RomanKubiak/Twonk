################################################################################
#
# twonk
#
################################################################################

# Built in place from the repository rather than copied in: brain/ holds build trees of its own
# and the repo beside it is large (eyes/c2/build), so nothing is downloaded or rsynced. The build
# directory is this package's own. sd.sh runs twonk-rebuild each time, since Buildroot
# cannot see edits in the working tree.
TWONK_VERSION = local
TWONK_SOURCE =
TWONK_REPO = $(abspath $(BR2_EXTERNAL_TWONK_CORE_PATH)/../..)
TWONK_LICENSE = proprietary
TWONK_DEPENDENCIES = host-cmake host-pkgconf sdl2 alsa-lib libsndfile
TWONK_APPDIR = /home/atom/twonk

define TWONK_CONFIGURE_CMDS
	$(TARGET_MAKE_ENV) $(BR2_CMAKE) -S $(TWONK_REPO)/brain -B $(@D)/build \
		-DCMAKE_TOOLCHAIN_FILE=$(HOST_DIR)/share/buildroot/toolchainfile.cmake \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_COLOR_MAKEFILE=OFF
endef

define TWONK_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(BR2_CMAKE) --build $(@D)/build -j$(PARALLEL_JOBS)
endef

# the binary and its fonts, then what build.sh deploy copies beside them
define TWONK_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/build/twonk $(TARGET_DIR)$(TWONK_APPDIR)/twonk
	mkdir -p $(TARGET_DIR)$(TWONK_APPDIR)/fonts
	cp -f $(@D)/build/fonts/* $(TARGET_DIR)$(TWONK_APPDIR)/fonts/
	if [ -d $(TWONK_REPO)/food/roms ]; then \
		rsync -a --delete $(TWONK_REPO)/food/roms/ $(TARGET_DIR)$(TWONK_APPDIR)/roms/; fi
	rsync -a --delete $(TWONK_REPO)/brain/ctrlr6/ $(TARGET_DIR)$(TWONK_APPDIR)/ctrlr6/
	if [ -d $(TWONK_REPO)/brain/samples/packs ]; then \
		rsync -a --delete $(TWONK_REPO)/brain/samples/packs/ $(TARGET_DIR)$(TWONK_APPDIR)/packs/; fi
endef

$(eval $(generic-package))
