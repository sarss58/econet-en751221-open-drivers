# SPDX-License-Identifier: GPL-2.0-only
include $(TOPDIR)/rules.mk
include $(INCLUDE_DIR)/kernel.mk

PKG_NAME:=econet-dmt-open
PKG_VERSION:=0.1.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only

include $(INCLUDE_DIR)/package.mk

define KernelPackage/econet-dmt-open
  SECTION:=kernel
  CATEGORY:=Kernel modules
  SUBMENU:=Network Devices
  DEPENDS:=@TARGET_econet_en751221
  TITLE:=Open-source EcoNet EN751221 VDSL2/ADSL2+ DMT driver (WIP)
  FILES:=$(PKG_BUILD_DIR)/econet_dmt_open.ko
endef

define KernelPackage/econet-dmt-open/description
  Fully open-source (GPL-2.0, zero binary blobs) experimental DMT HAL and
  ITU-T G.994.1 (G.hs) / VDSL2 prototype driver for EcoNet EN751221.
  Defaults to read-only mode (allow_hw_write=0, use_dt=0).
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) $(CURDIR)/../src/*.c $(CURDIR)/../src/*.h $(CURDIR)/../src/Kbuild $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(KERNEL_MAKE) M="$(PKG_BUILD_DIR)" \
		ccflags-y="-I$(PKG_BUILD_DIR)" modules
endef

$(eval $(call KernelPackage,econet-dmt-open))
