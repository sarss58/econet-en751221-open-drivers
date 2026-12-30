obj-m += econet_dmt_ro_snap.o

KDIR ?= /path/to/openwrt/build_dir/target-mips_24kc_musl/linux-econet_en751221/linux-6.18.39
TC_ROOT ?= /path/to/openwrt/staging_dir/toolchain-mips_24kc_gcc-14.4.0_musl
TC ?= $(TC_ROOT)/bin/mips-openwrt-linux-musl-

all:
	STAGING_DIR="$(TC_ROOT)" $(MAKE) -C $(KDIR) M=$(PWD) ARCH=mips CROSS_COMPILE=$(TC) modules

clean:
	STAGING_DIR="$(TC_ROOT)" $(MAKE) -C $(KDIR) M=$(PWD) ARCH=mips CROSS_COMPILE=$(TC) clean
