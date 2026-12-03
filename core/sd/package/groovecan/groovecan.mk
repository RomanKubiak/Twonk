################################################################################
#
# groovecan
#
################################################################################

# Built in place from the repository rather than copied in: core/ holds build trees of its own
# and the repo beside it is large (zero2w/build), so nothing is downloaded or rsynced. The build
# directory is this package's own. sd.sh runs groovecan-rebuild each time, since Buildroot
# cannot see edits in the working tree.
GROOVECAN_VERSION = local
GROOVECAN_SOURCE =
GROOVECAN_REPO = $(abspath $(BR2_EXTERNAL_GROOVECAN_CORE_PATH)/../..)
GROOVECAN_LICENSE = proprietary
GROOVECAN_DEPENDENCIES = host-cmake host-pkgconf sdl2 alsa-lib libsndfile
GROOVECAN_APPDIR = /home/atom/groovecan

define GROOVECAN_CONFIGURE_CMDS
	$(TARGET_MAKE_ENV) $(BR2_CMAKE) -S $(GROOVECAN_REPO)/core -B $(@D)/build \
		-DCMAKE_TOOLCHAIN_FILE=$(HOST_DIR)/share/buildroot/toolchainfile.cmake \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_COLOR_MAKEFILE=OFF
endef

define GROOVECAN_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(BR2_CMAKE) --build $(@D)/build -j$(PARALLEL_JOBS)
endef

# the binary and its fonts, then what build.sh deploy copies beside them
define GROOVECAN_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/build/groovecan $(TARGET_DIR)$(GROOVECAN_APPDIR)/groovecan
	mkdir -p $(TARGET_DIR)$(GROOVECAN_APPDIR)/fonts
	cp -f $(@D)/build/fonts/* $(TARGET_DIR)$(GROOVECAN_APPDIR)/fonts/
	if [ -d $(GROOVECAN_REPO)/resources/roms ]; then \
		rsync -a --delete $(GROOVECAN_REPO)/resources/roms/ $(TARGET_DIR)$(GROOVECAN_APPDIR)/roms/; fi
	rsync -a --delete $(GROOVECAN_REPO)/ctrlr6/ $(TARGET_DIR)$(GROOVECAN_APPDIR)/ctrlr6/
	if [ -d $(GROOVECAN_REPO)/samples/packs ]; then \
		rsync -a --delete $(GROOVECAN_REPO)/samples/packs/ $(TARGET_DIR)$(GROOVECAN_APPDIR)/packs/; fi
endef

$(eval $(generic-package))
