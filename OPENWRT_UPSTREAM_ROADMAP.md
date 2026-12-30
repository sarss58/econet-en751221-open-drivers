# OpenWrt Upstream Yol Haritası (`target/linux/econet`)

Bu belge, EcoNet EN751221 (öncelikli cihaz: TP-Link VC220-G3u v2) çalışmalarının resmi **`openwrt/openwrt`** deposuna ve ilgili upstream projelere kabul edilebilmesi için gereken teknik koşulları, mevcut boşlukları ve önerilen gönderim sırasını özetler.

---

## 1. Resmi OpenWrt `econet` Hedefinin Güncel Durumu

- Hedef dizini: `target/linux/econet`
- Çekirdek sürümü: **Linux `6.18`**
- Hedef özellikleri: `FEATURES:=dt source-only squashfs nand usb` (**`source-only`** — derleme için kapalı ikili paket kabul edilmez).
- Dış Ethernet sürücüsü kaynağı: **`cjdelisle/econet_eth`** (`package/kernel/econet-eth`).

### İlgili Upstream / Açık Pull Request'ler

| PR / Repo | Başlık / Kapsam | Bu Depoyla İlişkisi |
|---|---|---|
| `openwrt/openwrt#25330` | *Econet DSA Switch Support* | On-die MMIO MT7530 + MCM + FE/GE PHY desteği. Yerel `920` yamamız ve VC220-G3u v2 DTS bu PR ile hizalanmalıdır. |
| `openwrt/openwrt#26611` | `econet: base-files cleanup` | Cihaz `base-files` düzeni, bu temizlikle uyumlu hazırlanmalıdır. |
| `openwrt/openwrt#26932` | `econet: add support for Nokia G-140W-C` | Yeni EN751221 cihaz profili / DTS / imaj tanımı için güncel upstream şablonu. |
| `openwrt/openwrt#27122` | `[WIP / DO NOT MERGE] EcoNet EN751221 GPON Support` | Paralel EN751221 hattı çalışması; saat/reset ve ortak SoC düğümleri takip edilmelidir. |
| `cjdelisle/econet_eth` | Upstream `econet-eth` deposu | `01`–`09` yamalarının bugfix parçaları doğrudan bu depoya gönderilmelidir. |

---

## 2. Resmi OpenWrt Kabul Şartları

Herhangi bir yama veya cihaz PR'ının kabulü için aşağıdaki kurallar zorunludur:

1. **Lisans & Sıfır Kapalı İkili:** Yalnızca **`GPL-2.0-only`** uyumlu kaynak kod; hiçbir kapalı `.ko` modülü veya tescilli firmware blob'u.
2. **DCO:** Her commit'te gerçek kimlik içeren `Signed-off-by: Ad Soyad <eposta>` satırı.
3. **Stil ve DT Doğrulaması:**
   - Çekirdek ve sürücü yamalarında `scripts/checkpatch.pl` → `0 ERROR`.
   - Device Tree dosyalarında `dtbs_check` uyumu ve modern OpenWrt LED adları (`green:power`, `green:wlan2g` vb.).
4. **`DEVICE_PACKAGES` Kuralı:** Hedef cihaz profiline LuCI, özel QoS/mode/Wi-Fi arayüz paketleri veya kişisel `files/` overlay içerikleri **eklenemez**; yalnızca donanımın çalışması için gerekli minimum çekirdek/kablosuz/DSL paketleri yer alır.
5. **Çekirdek Paket Yasakları:** `uhttpd` veya `firewall4` gibi çekirdek kullanıcı alanı paketlerine cihaza özgü yamalar OpenWrt upstream tarafından reddedilir.
6. **Cihaz Desteği Kanıtları:**
   - `factory.bin` ve `sysupgrade.bin` imaj hedefleri.
   - Açık kurulum adımları, stok firmware'e geri dönüş yöntemi ve tam seri konsol **bootlog**.

---

## 3. Dosya ve Alt Sistem Bazlı Boşluk (Gap) Tablosu

Durum etiketleri: `HAZIR` · `DÜZENLEME GEREKLİ` · `BLOKLAYICI` · `UPSTREAM'E GİRMEZ`

| Dosya / Alt Sistem | Durum | Kalan İş / Gerekçe |
|---|---|---|
| `drivers/econet-dmt-open/` (`econet_dmt_open.ko`) | **`BLOKLAYICI`** | M35 `O-UPDATE` → `MEDLEY` → **Showtime** tamamlanmalı; `dmt_open_main.c` (`9.212` satır) modülerleştirilmeli; `checkpatch.pl` (`41 ERROR / 196 WARNING`) temizlenmeli. |
| `drivers/econet-ptm/` (`econet_ptm.ko`, `609` satır) | **`DÜZENLEME GEREKLİ`** | `econet_dmt_open.ko` ile uçtan uca Showtime/PPPoE testi, `netif_carrier_on/off` bildirimi, `checkpatch.pl` ve DCO `Signed-off-by` eklenmeli. |
| `en751221_tplink_vc220-g3u-v2.dts` (`315` satır) ve cihaz profili | **`DÜZENLEME GEREKLİ`** | `#25330` DSA düğümleriyle hizalama, modern LED adları, `nvmem` MAC hücreleri, `DEVICE_PACKAGES` temizliği, `factory.bin` hedefi ve bootlog. |
| `kernel/920-net-dsa-mt7530-add-en751221-mmio.patch` | **`DÜZENLEME GEREKLİ`** | Upstream `#25330` ile çakışma/tekrar kontrolü; ortak olmayan minimal farkların ayrılması ve DCO imzası. |
| `kernel/922-mtd-spinand-esmt-add-f50l1g41a.patch` | **`HAZIR`** *(PR formatı gerekli)* | Bağımsız ve küçük (`ESMT F50L1G41A`, `0xc8:0x21`, 1-bayt BBM). `torvalds/linux` / `openwrt/openwrt` için DCO + `checkpatch.pl` kontrolü ile ilk PR adayı. |
| `kernel/923-mips-dma-post-flush-34k-1004k-prefetch.patch` | **`DÜZENLEME GEREKLİ`** | `CPU_34K` ve `CPU_1004K` için `cpu_needs_post_dma_flush()` gerekçesi (`linux-mips` / upstream tartışması) belgelenmeli ve DCO eklenmeli. |
| `mt76/100-mt7663-mcu-led.patch` | **`DÜZENLEME GEREKLİ`** | `openwrt/mt76` güncel dalına rebase ve `900` ile birlikte tekil LED davranışı doğrulaması. |
| `mt76/900-mt7615-sw-active-low-led.patch` | **`DÜZENLEME GEREKLİ`** | `mphy->leds.al` düzeltmesinin `openwrt/mt76` upstream biçimine taşınması ve DCO. |
| `mt76/901-mt7603-accept-7592-eeprom.patch` | **`DÜZENLEME GEREKLİ`** | `0x7592` EEPROM başlığının `mt7603_check_eeprom()` kabulü; upstream incelemesi için diğer EN751221/MT7592 kartlarla kanıt eklenmesi. |
| `mt76/902-mt7663-default-no-offload-fw.patch` | **`UPSTREAM'E GİRMEZ`** *(tartışmalı)* | Tüm MT7663 cihazlarında `prefer_offload_fw` varsayılanını kapatır; bunun yerine cihaza özgü DT/EEPROM özelliği veya kök neden düzeltmesi önerilmelidir. |
| `mt76/903-mt7663-fix-chfreq-and-pm-stop.patch` | **`DÜZENLEME GEREKLİ`** | İki bağımsız düzeltmeye (`chfreq` yarışı ve `wifi-down` PM durumu) bölünüp `openwrt/mt76`'ya gönderilmeli. |
| `mt76/904-mt7603-fix-set-channel-mac-work-deadlock.patch` | **`HAZIR`** *(PR formatı gerekli)* | Bağımsız `mac_work` self-deadlock düzeltmesi; `openwrt/mt76` için yüksek öncelikli temiz PR adayı. |
| `mt76/905-mt7603-fix-beacon-stuck-and-skb-leak.patch` | **`HAZIR`** *(PR formatı gerekli)* | Beacon `skb` sızıntısı ve kurtarma mantığı düzeltmesi; `904` ile aynı seride `openwrt/mt76`'ya gönderilebilir. |
| `econet-eth/01..04, 09` (throughput, QDMA kick, PTM GDM2, bugfix) | **`DÜZENLEME GEREKLİ`** | Gerçek donanım hata düzeltmeleri tek tek ayrılmalı, `cjdelisle/econet_eth` güncel dalına rebase edilip DCO ile gönderilmeli. |
| `econet-eth/05..08` (PPE HWNAT, DSA, hibrit QoS, QDMA AQM) | **`DÜZENLEME GEREKLİ`** | Büyük özellik yamaları; `#25330` ve temel bugfix PR'ları birleştikten sonra ayrı seriler halinde değerlendirilmelidir. |
| **2-VPE VSMP (`200..203` yamaları)** | **`UPSTREAM'E GİRMEZ`** *(bu fazda)* | Üçüncü parti SMP yamaları bu depoya **dahil edilmemiştir**; kapalı DMT altında ana modemde kilitlenme gözlenmiştir. Önce 1-VPE kararlı açık kaynak VDSL2 tamamlandıktan sonra ayrı olarak değerlendirilecektir. |
| Özel LuCI/QoS/mode/Wi-Fi UI, `files/` overlay, `uhttpd`/`firewall4` yamaları | **`UPSTREAM'E GİRMEZ`** | Resmi OpenWrt hedef kabul politikası gereği kapsam dışıdır. |

---

## 4. Önerilen 5 Aşamalı PR Gönderim Sırası

Küçük, bağımsız ve incelemesi kolay PR'lardan başlayarak ilerlemek kabul şansını en üst düzeye çıkarır:

1. **PR-1 — `922` ESMT F50L1G41A SPI-NAND** (`torvalds/linux` veya `openwrt/openwrt`):
   Tek çipli, `0xc8:0x21` çakışma güvenli ve 1-bayt BBM desteği (`922-mtd-spinand-esmt-add-f50l1g41a.patch`).
2. **PR-2 — `mt7603` `904` & `905`** (`openwrt/mt76`):
   `mt7603_set_channel()` self-deadlock ve beacon `skb` sızıntısı / kurtarma düzeltmeleri.
3. **PR-3 — `econet-eth` Hata Düzeltmeleri** (`cjdelisle/econet_eth`):
   Önce küçük ve odaklı düzeltmeler (`01`–`04`, `09` içindeki QDMA/PPE bugfix'leri); ardından ayrı seri olarak DSA/HWNAT/QoS (`05`–`08`).
4. **PR-4 — VC220-G3u v2 Cihaz Desteği (DSL'siz Baz)** (`openwrt/openwrt`):
   `#25330` birleştikten sonra temizlenip `dtbs_check`'ten geçmiş `en751221_tplink_vc220-g3u-v2.dts`, minimal `DEVICE_PACKAGES`, `factory.bin` + `sysupgrade.bin`, kurulum/geri dönüş belgeleri ve bootlog.
5. **PR-5 — `econet-dmt-open` + `econet-ptm` Tam VDSL2** (`openwrt/openwrt`):
   Canlı Showtime + PPPoE + uzun süreli kararlılık kanıtı, modülerleştirilmiş kaynak kodu, `checkpatch.pl` `0 ERROR`, `netif_carrier_on/off` ve DCO imzalı tam açık kaynak xDSL yığını.
