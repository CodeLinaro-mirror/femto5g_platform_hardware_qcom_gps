# HAL packages
ifneq ($(BOARD_VENDOR_QCOM_GPS_LOC_API_HARDWARE),)

PRODUCT_PACKAGES += gps.conf
PRODUCT_PACKAGES += gnss_antenna_info.conf
PRODUCT_PACKAGES += gnss@2.0-base.policy
PRODUCT_PACKAGES += gnss@2.0-xtwifi-client.policy
PRODUCT_PACKAGES += gnss@2.0-edgnss-daemon.policy
PRODUCT_PACKAGES += liblocation_api
PRODUCT_PACKAGES += libgps.utils
PRODUCT_PACKAGES += libbatching
PRODUCT_PACKAGES += libgeofencing
PRODUCT_PACKAGES += libloc_core
PRODUCT_PACKAGES += libgnss

ifeq ($(strip $(TARGET_BOARD_AUTO)),true)
PRODUCT_PACKAGES += libgnssauto_power
endif #TARGET_BOARD_AUTO

PRODUCT_PACKAGES += android.hardware.gnss-aidl-impl-qti
PRODUCT_PACKAGES += android.hardware.gnss-aidl-service-qti

# Stub HAL, to be launched when QSPA nav is disabled.
PRODUCT_PACKAGES += android.hardware.gnss-aidl-impl-qti-stub
PRODUCT_PACKAGES += android.hardware.gnss-aidl-service-qti-stub

## Feature flags - self contained FR in gps module
# Enable NHz location feature. Default is false.
# Set this flag to true to enable the NHz location feature.
FEATURE_LOCATION_NHZ := false

# Soong Namespace - Keys and values
# Enable/Disable NHz location feature
$(call soong_config_set, qtilocation, feature_nhz, false)
# Enable/disable location android automotive location features. Default is false.
$(call soong_config_set, qtilocation, feature_locauto, false)

ifeq ($(FEATURE_LOCATION_NHZ),true)
    $(call soong_config_set, qtilocation, feature_nhz, true)
endif

ifeq ($(strip $(TARGET_BOARD_AUTO)),true)
    $(call soong_config_set, qtilocation, feature_locauto, true)
endif #TARGET_BOARD_AUTO

# Enable/disable CNE-based certificate download in pal-net-if, following the
# same board-level signal (BOARD_USES_QCNE) that other CNE-dependent modules
# already key off. Default is false.
$(call soong_config_set, qtilocation, feature_cne_api, false)

ifeq ($(BOARD_USES_QCNE),true)
    $(call soong_config_set, qtilocation, feature_cne_api, true)
endif

endif # ifneq ($(BOARD_VENDOR_QCOM_GPS_LOC_API_HARDWARE),)

ifeq ($(GPS_LOWI_ONLY_BUILD),true)
PRODUCT_PACKAGES += libgps.utils
endif
