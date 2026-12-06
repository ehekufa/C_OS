# Build target packages maintained in this Buildroot external tree.
include $(sort $(wildcard $(BR2_EXTERNAL_COS_PATH)/package/*/*.mk))
