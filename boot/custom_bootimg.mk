# Copyright (C) 2026 apkreader
# SPDX-License-Identifier: Apache-2.0

# Huawei's Kirin 710 bootloader loads Image.gz from the 'kernel' partition with
# initrd_start=0 on normal boot (ignoring the external boot.img ramdisk), while
# passing initrd_start=0x11000000 from 'recovery_ramdisk' when booting recovery.
# Embed the first-stage ramdisk into Image.gz for boot.img, and emit a header v0
# 0x11000000 + AVB0 hash-footer image for recovery.img.

MARIE_BOOT_INTERMEDIATES := $(call intermediates-dir-for,PACKAGING,marie_boot)
MARIE_EMBEDDED_KERNEL := $(MARIE_BOOT_INTERMEDIATES)/Image-initramfs.gz
MARIE_INITRAMFS_CPIO := $(MARIE_BOOT_INTERMEDIATES)/initramfs.cpio

$(MARIE_EMBEDDED_KERNEL): $(INSTALLED_KERNEL_TARGET) $(INSTALLED_RAMDISK_TARGET) $(MKBOOTFS) $(RAMDISK_NODE_LIST)
	@echo "Embedding first-stage ramdisk into Kirin 710 Image.gz"
	$(hide) mkdir -p $(MARIE_BOOT_INTERMEDIATES)
	$(hide) $(MKBOOTFS) -n $(RAMDISK_NODE_LIST) -d $(TARGET_OUT) $(TARGET_RAMDISK_OUT) > $(MARIE_INITRAMFS_CPIO)
	$(hide) cp -p $(TARGET_PREBUILT_INT_KERNEL) $(MARIE_BOOT_INTERMEDIATES)/Image.gz.orig
	$(hide) cp -p $(KERNEL_CONFIG) $(MARIE_BOOT_INTERMEDIATES)/.config.orig
	$(hide) $(KERNEL_SRC)/scripts/config --file $(KERNEL_CONFIG) \
		--set-str INITRAMFS_SOURCE "$(abspath $(MARIE_INITRAMFS_CPIO))" \
		-e INITRAMFS_COMPRESSION_GZIP
	$(hide) $(call make-kernel-target,olddefconfig)
	$(hide) $(call make-kernel-target,$(BOARD_KERNEL_IMAGE_NAME))
	$(hide) cp -f $(TARGET_PREBUILT_INT_KERNEL) $@
	$(hide) mv -f $(MARIE_BOOT_INTERMEDIATES)/Image.gz.orig $(TARGET_PREBUILT_INT_KERNEL)
	$(hide) mv -f $(MARIE_BOOT_INTERMEDIATES)/.config.orig $(KERNEL_CONFIG)

$(INSTALLED_BOOTIMAGE_TARGET): $(MKBOOTIMG) $(MARIE_EMBEDDED_KERNEL) $(INTERNAL_BOOTIMAGE_FILES)
	$(call pretty,"Target Huawei Kirin 710 boot image: $@")
	$(hide) $(MKBOOTIMG) \
		--kernel $(MARIE_EMBEDDED_KERNEL) \
		$(INTERNAL_BOOTIMAGE_ARGS) \
		--os_version 9.0.0 \
		--os_patch_level 2020-07 \
		$(BOARD_MKBOOTIMG_ARGS) \
		--output $@
	$(hide) $(call assert-max-image-size,$@,$(BOARD_BOOTIMAGE_PARTITION_SIZE))

$(call declare-container-license-metadata,$(INSTALLED_BOOTIMAGE_TARGET),SPDX-license-identifier-GPL-2.0-only SPDX-license-identifier-Apache-2.0,restricted notice,$(BUILD_SYSTEM)/LINUX_KERNEL_COPYING build/soong/licenses/LICENSE,"Boot Image",boot)
$(call declare-container-license-deps,$(INSTALLED_BOOTIMAGE_TARGET),$(INTERNAL_BOOTIMAGE_FILES) $(INSTALLED_KERNEL_TARGET),$(PRODUCT_OUT)/:/)

UNMOUNTED_NOTICE_VENDOR_DEPS += $(INSTALLED_BOOTIMAGE_TARGET)

.PHONY: bootimage-nodeps
bootimage-nodeps: $(MKBOOTIMG) $(MARIE_EMBEDDED_KERNEL)
	@echo "make $@: ignoring dependencies"
	$(hide) $(MKBOOTIMG) \
		--kernel $(MARIE_EMBEDDED_KERNEL) \
		$(INTERNAL_BOOTIMAGE_ARGS) \
		--os_version 9.0.0 \
		--os_patch_level 2020-07 \
		$(BOARD_MKBOOTIMG_ARGS) \
		--output $(INSTALLED_BOOTIMAGE_TARGET)

$(INTERNAL_RECOVERY_RAMDISK_FILES_TIMESTAMP): $(DEVICE_PATH)/boot/prepare-recovery.py $(DEVICE_PATH)/boot/recovery-usb-serial.sh bootable/recovery/etc/init.rc

$(INSTALLED_RECOVERYIMAGE_TARGET): $(recoveryimage-deps) $(AVBTOOL)
	$(call pretty,"Target Huawei Kirin 710 recovery_ramdisk image: $@")
	$(hide) $(MKBOOTIMG) \
		--ramdisk $(recovery_ramdisk) \
		$(BOARD_RECOVERY_MKBOOTIMG_ARGS) \
		--output $@
	$(hide) $(call assert-max-image-size,$@,$(call get-hash-image-max-size,$(BOARD_RECOVERYIMAGE_PARTITION_SIZE)))
	$(hide) $(AVBTOOL) add_hash_footer \
		--image $@ \
		--partition_size $(BOARD_RECOVERYIMAGE_PARTITION_SIZE) \
		--partition_name recovery_ramdisk
