obj-m += econet_dmt_open.o
econet_dmt_open-y := dmt_open_main.o econet_dmt_hal.o econet_dmt_afe.o econet_dmt_ghs.o econet_dmt_ghs_hw.o econet_dmt_vdsl2.o econet_dmt_vdsl_hw.o econet_dmt_compat.o

KDIR ?= /path/to/openwrt/build_dir/target-mips_24kc_musl/linux-econet_en751221/linux-6.18.39
TC_ROOT ?= /path/to/openwrt/staging_dir/toolchain-mips_24kc_gcc-14.4.0_musl
TC ?= $(TC_ROOT)/bin/mips-openwrt-linux-musl-

ccflags-y += -I$(src)

all:
	STAGING_DIR="$(TC_ROOT)" $(MAKE) -C $(KDIR) M=$(PWD) ARCH=mips CROSS_COMPILE=$(TC) modules

clean:
	STAGING_DIR="$(TC_ROOT)" $(MAKE) -C $(KDIR) M=$(PWD) ARCH=mips CROSS_COMPILE=$(TC) clean
