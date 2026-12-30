# OpenWrt Yamaları Envanteri (`openwrt-patches/`)

Bu dizin, EcoNet EN751221 (TP-Link VC220-G3u v2 öncelikli) için hazırlanan çekirdek, `econet-eth`, `mt76` ve Device Tree yamalarını gruplandırır. Tüm yamalar **`GPL-2.0-only`** lisanslıdır; **2-VPE VSMP (`200..203`)** üçüncü parti yamaları bu depoya dahil edilmemiştir.

---

## `kernel/` (Linux `6.18` — `target/linux/econet/patches-6.18/`)

| Yama Dosyası | Tek Satırlık Amaç | Hedef Upstream | Upstream Öncesi Kalan İş |
|---|---|---|---|
| `920-net-dsa-mt7530-add-en751221-mmio.patch` | MT7530 DSA sürücüsüne EN751221 on-die MMIO dahili switch desteği (`ID_EN751221`) ekler. | `torvalds/linux` / `openwrt/openwrt` | OpenWrt PR `#25330` ile hizalama, çakışma temizliği, `checkpatch.pl` ve DCO `Signed-off-by`. |
| `922-mtd-spinand-esmt-add-f50l1g41a.patch` | ESMT F50L1G41A SPI-NAND (`0xc8:0x21`) tanımını ve 1-bayt factory BBM (`SPINAND_BBM_1BYTE`) desteğini ekler. | `torvalds/linux` / `openwrt/openwrt` | `checkpatch.pl` ve DCO `Signed-off-by` ile **PR-1** olarak gönderime hazır. |
| `923-mips-dma-post-flush-34k-1004k-prefetch.patch` | Spekülatif D-cache prefetch nedeniyle `CPU_34K` ve `CPU_1004K` için `cpu_needs_post_dma_flush()` etkinleştirir. | `torvalds/linux` (`linux-mips`) / `openwrt/openwrt` | Teknik gerekçe/reprodüktör notu, `checkpatch.pl` ve DCO `Signed-off-by`. |

---

## `econet-eth/` (`package/kernel/econet-eth/patches/`)

| Yama Dosyası | Tek Satırlık Amaç | Hedef Upstream | Upstream Öncesi Kalan İş |
|---|---|---|---|
| `01-econet-eth-vc220-throughput-fix.patch` | `id == 2` port eşlemesini `port1.regs` olarak düzeltir ve FE PSE FQFC/IQ/GDMA1_LEN ayarlarını uygular. | `cjdelisle/econet_eth` | `port1.regs` düzeltmesi ile cihaza özel FE ayarlarını ayırma, DCO ve güncel dala rebase. |
| `02-econet-eth-qdma-kick-fix.patch` | QDMA TX/RX başlatma ve `hrtimer` tabanlı kick düzeltmesini içerir. | `cjdelisle/econet_eth` | Güncel upstream kodla gereklilik kontrolü, `checkpatch.pl` ve DCO. |
| `03-econet-eth-ptm-gdm2-fix.patch` | PTM (`GDM2`) trafiği için `CDMA1/CDMA2 CRSN_QSEL0` kuyruk seçim yönlendirmesini düzeltir. | `cjdelisle/econet_eth` | `econet_ptm.ko` uçtan uca testi ve DCO. |
| `04-econet-eth-perf-fix.patch` | 32 KB L1 D-cache ve tek TX kuyruklu donanım kısıtına göre QDMA RX/TX halka yapılandırmasını optimize eder. | `cjdelisle/econet_eth` | Performans ölçüm tablosu eklenmesi ve diğer EN75xx kartlarla regresyon testi. |
| `05-econet-eth-ppe-hwnat.patch` | `econet_ppe.c` ile donanım NAT / PPE offload desteğini ekler. | `cjdelisle/econet_eth` | Temel bugfix PR'ları sonrası ayrı özellik serisi olarak inceleme ve `checkpatch.pl`. |
| `06-econet-eth-dsa.patch` | Switch yazmaç algılama (`has_switch_regs`) ve DSA uyumluluğu ekler. | `cjdelisle/econet_eth` | OpenWrt PR `#25330` ile tam hizalama ve rebase. |
| `07-econet-eth-qos-hybrid.patch` | Hibrit QoS ve TC offload bağlantı noktalarını ekler. | `cjdelisle/econet_eth` | Büyük özellik yaması; temel PR'lardan sonra ayrı seri olarak temizlik ve dokümantasyon. |
| `08-econet-eth-qdma-aqm.patch` | QDMA AQM (`en75_qdma_set_aqm`) denetim kancalarını ekler. | `cjdelisle/econet_eth` | `07` ile birlikte ayrı özellik serisi olarak gönderim. |
| `09-econet-eth-p1b-bugfixes.patch` | `qdma_regs.h` maske, `EN75_PPE_CRSN_HIT_BIND_FORCE_CPU` (`0x16`), stacked VLAN reddi ve FOE slot sahiplik doğrulaması dahil 6 hedefli düzeltme. | `cjdelisle/econet_eth` | Her düzeltmeyi ayrı mantıksal commit'e bölme, gerçek DCO kimliği ve `checkpatch.pl`. |

---

## `mt76/` (`package/kernel/mt76/patches/`)

| Yama Dosyası | Tek Satırlık Amaç | Hedef Upstream | Upstream Öncesi Kalan İş |
|---|---|---|---|
| `100-mt7663-mcu-led.patch` | `mt76_connac_mcu.h` içine `MCU_EXT_CMD_LED_CTRL (0x17)` tanımını ve MCU LED desteğini ekler. | `openwrt/mt76` | Güncel `mt76` dalına rebase ve DCO `Signed-off-by`. |
| `900-mt7615-sw-active-low-led.patch` | MT7663 LED workqueue yolunda DT `led-active-low` (`mphy->leds.al`) ters çevrimini uygular. | `openwrt/mt76` | `checkpatch.pl` ve gerçek DCO `Signed-off-by`. |
| `901-mt7603-accept-7592-eeprom.patch` | `mt7603_check_eeprom()` içinde EN751221/MT7592 `0x7592` EEPROM başlığını geçerli kabul eder. | `openwrt/mt76` | Gerçek DCO `Signed-off-by` ve ek cihaz kalibrasyon doğrulaması. |
| `902-mt7663-default-no-offload-fw.patch` | VC220-G3u v2'de istemci RX sorununa karşı `prefer_offload_fw=false` (N9 AP firmware) kullanır. | **Doğrudan upstream'e girmez** | Genel varsayılanı değiştirmek yerine kök neden düzeltmesi veya cihaza özgü DT/module quirk olarak yeniden tasarlanmalı. |
| `903-mt7663-fix-chfreq-and-pm-stop.patch` | Non-offload N9 firmware ile `phy->chfreq` bayat okuma yarışını ve `wifi-down` PM durumunu düzeltir. | `openwrt/mt76` | İki ayrı atomik yamaya bölme, `checkpatch.pl` ve gerçek DCO. |
| `904-mt7603-fix-set-channel-mac-work-deadlock.patch` | MCU zaman aşımında `mt7603_set_channel()` → `mt7603_mac_work()` özyinelemeli mutex kilitlenmesini önler. | `openwrt/mt76` | Gerçek DCO `Signed-off-by` ile **PR-2** olarak gönderime hazır. |
| `905-mt7603-fix-beacon-stuck-and-skb-leak.patch` | `MT_DMA_FQCR0_BUSY` zaman aşımında beacon `skb` sızıntısını ve stuck beacon kurtarmasını düzeltir. | `openwrt/mt76` | Gerçek DCO `Signed-off-by` ile **PR-2** olarak gönderime hazır. |

---

## `dts/` (`target/linux/econet/dts/`)

| Dosya | Tek Satırlık Amaç | Hedef Upstream | Upstream Öncesi Kalan İş |
|---|---|---|---|
| `en751221_tplink_vc220-g3u-v2.dts` (`315` satır) | TP-Link VC220-G3u v2 bellek, flash bölümleri, Ethernet/DSA, PCIe Wi-Fi, LED ve buton Device Tree tanımı. | `openwrt/openwrt` | `#25330` ile hizalama, modern LED adları, `nvmem` MAC hücreleri, `dtbs_check` ve kurulum/geri dönüş/bootlog ile **PR-4** hazırlığı. |

*(Not: Yama dosyalarındaki mevcut yerel geliştirici `From:` alanları upstream gönderim öncesi gerçek DCO `Signed-off-by: Ad Soyad <eposta>` başlıklarıyla güncellenmelidir.)*
