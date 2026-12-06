################################################################################
#
# cos-gui
#
################################################################################

COS_GUI_VERSION = 1.0
COS_GUI_SITE = $(BR2_EXTERNAL_COS_PATH)/package/cos-gui
COS_GUI_SITE_METHOD = local

# This is a single-file framebuffer app with no external library dependencies.
define COS_GUI_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) \
		-std=c11 -Os -Wall -Wextra -Werror \
		-o $(@D)/cos-gui $(@D)/cos-gui.c
endef

define COS_GUI_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/cos-gui $(TARGET_DIR)/usr/bin/c-os-gui
endef

$(eval $(generic-package))
