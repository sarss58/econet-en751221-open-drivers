# EcoNet EN751221 Open-Source Drivers & OpenWrt Preparation

EcoNet **EN751221** (MIPS32 34Kc) tabanlı xDSL yönlendiriciler — öncelikli olarak **TP-Link VC220-G3u v2** ve aynı SoC ailesindeki diğer cihazlar — için **%100 açık kaynak (`GPL-2.0-only`, sıfır kapalı ikili/blob)** çekirdek sürücüleri ve resmi **OpenWrt (`openwrt/openwrt`)** destek hazırlık deposu.

> **Önemli Durum Notu (30.12.2026):** `econet_dmt_open.ko` sürücüsü **M35s** geliştirme aşamasındadır. G.994.1 el sıkışma, `O-SIGNATURE` çözümleme, saf tamsayı UPBO/TX PSD hesabı, ham HDLC `R-MSG1` üretimi ve AP güvenlik kapısı (`M35R_DRY_PASS`) tamamlanmıştır; ancak canlı `O-UPDATE` → **Showtime** → **PPPoE** zinciri henüz tamamlanmamıştır. Bu depo ortak geliştirme amaçlıdır ve günlük kullanım `.bin` imajı değildir.

---

## Projenin Amacı

- Kapalı üretici `.ko` modülleri ve tescilli kullanıcı alanı araçları olmadan çalışan, tamamen denetlenebilir bir **EN751221 DMT/AFE + PTM** yığını geliştirmek.
- Doğrulanmış çekirdek, `mt76`, `econet-eth` ve Device Tree iyileştirmelerini küçük, temiz ve DCO uyumlu yamalara bölerek resmi **OpenWrt (`target/linux/econet`, Linux `6.18`)**, **`openwrt/mt76`**, **`cjdelisle/econet_eth`** ve **`torvalds/linux`** depolarına katkı sunmak.
- Tek bir modele bağımlı kalmadan tüm EN751221 cihaz sahiplerinin test edip katkı verebileceği güvenli, tekrar üretilebilir bir açık geliştirme zemini oluşturmak.

---

## Nereden Başlayabilirim? (4 Görev Kartı)

Katkı vermek isteyen geliştiriciler aşağıdaki dört bağımsız alandan birini doğrudan üstlenebilir:

### 1. VDSL2 `O-UPDATE` → Showtime (`econet-dmt-open`, M35–M37)
- **Hedef:** `R-P-CD1` + ham HDLC `R-MSG1` gönderiminin ardından DSLAM'dan `O-UPDATE` ve `SYNCHRO1` alıp `MEDLEY` / `SHOWTIME` aşamasına ulaşmak.
- **Başlangıç noktaları:** `drivers/econet-dmt-open/src/dmt_open_main.c` (`m35r_run_vdsl2_stock_cd1`), `drivers/econet-dmt-open/src/econet_dmt_vdsl2.c` (`ecnt_vdsl2_build_r_msg1_from_osig`, `ecnt_vdsl2_soc_hdlc_encode_raw`), `drivers/econet-dmt-open/src/econet_dmt_vdsl_hw.c` (`DMT+0x8000` / `0xc000`).
- **Ayrıntı:** [VDSL2_DMT_STATUS.md](VDSL2_DMT_STATUS.md)

### 2. `econet-ptm` ve OpenWrt DSL Entegrasyonu (M38)
- **Hedef:** `econet_dmt_open.ko` ile `econet_ptm.ko` arasında uçtan uca Showtime bağlantısı, `netif_carrier_on/off` durum bildirimi, OpenWrt `netifd`/`pppoe-wan` entegrasyonu ve `checkpatch` + `Signed-off-by` temizliği.
- **Başlangıç noktaları:** `drivers/econet-ptm/` ve OpenWrt DSL arayüz beklentileri.
- **Ayrıntı:** [OPENWRT_UPSTREAM_ROADMAP.md](OPENWRT_UPSTREAM_ROADMAP.md)

### 3. OpenWrt Upstream PR Hazırlığı
- **Hedef:** `922` (ESMT F50L1G41A SPI-NAND), `mt76` `904`/`905` (MT7603 deadlock & beacon skb leak düzeltmeleri), `econet-eth` hata düzeltmeleri ve `923` (MIPS 34K/1004K post-DMA cache flush) yamalarını `scripts/checkpatch.pl` (0 ERROR), `dtbs_check` ve DCO `Signed-off-by` kurallarına uygun bağımsız PR'lara dönüştürmek.
- **Başlangıç noktaları:** [openwrt-patches/README.md](openwrt-patches/README.md) ve [OPENWRT_UPSTREAM_ROADMAP.md](OPENWRT_UPSTREAM_ROADMAP.md)

### 4. Farklı EN751221 Cihaz ve DSLAM Hatlarında Güvenli Canlı Testler
- **Hedef:** Farklı üretici DSLAM profillerinde ve diğer EN751221 kartlarda (yalnızca güvenli AP kapısı + `panic=5` protokolü ile) salt-okunur `O-SIGNATURE` doğrulaması, `920` DSA switch ve `mt76` regresyon testleri toplamak.
- **Başlangıç noktaları:** [CONTRIBUTING.md](CONTRIBUTING.md) içindeki güvenli canlı donanım test protokolü.

---

## Bileşen Durum Matrisi

| Bileşen | Durum | Açıklama |
|---|---|---|
| **G.994.1 (G.hs) Protokol & Host Testleri** | **Tamamlandı** | ISO 3309 HDLC, CRC-16-CCITT, çoğunluk oylaması ve host birim testleri hazır (`test_ghs`: 7/7 PASS). |
| **VDSL2 `O-SIGNATURE` & `R-MSG1` Kodlayıcı** | **Çalışıyor** | 195 B / 15-bant çözümleme, saf tamsayı `ecnt_isqrt64()` UPBO/TX PSD (`0` sapma), ham HDLC `65..67 B` `R-MSG1` (`test_vdsl2`: 6/6 PASS). |
| **`econet_dmt_open.ko` AP Güvenlik Kapısı** | **Çalışıyor** | `M35R_DRY_PASS` canlı AP kapısı doğrulandı; PBUS genişlik ve IRQ atomik korumaları eklendi. |
| **VDSL2 `O-UPDATE` → `MEDLEY` → Showtime** | **Yarım** | `R-P-CD1` + 3 kademeli `R-MSG1` TX kodu mevcut; canlı `O-UPDATE`/`SYNCHRO1` kilidi ve `DiagMode=1` ErrPwr SNR henüz açık. |
| **`econet_ptm.ko` (PTM Netdev)** | **Yarım** | Temel sürücü (`609` satır) mevcut; açık kaynak DMT ile uçtan uca Showtime/`pppoe-wan` ve `netif_carrier_on/off` doğrulaması bekleniyor. |
| **SPI-NAND (`922`), DMA Flush (`923`), `mt76` (`904`/`905`)** | **Çalışıyor** | Bağımsız yamalar hazır; upstream PR formatı (`Signed-off-by`, `checkpatch.pl`) tamamlanmalı. |
| **DSA Switch (`920`) & VC220-G3u v2 DTS** | **Yarım** | Upstream PR `#25330` ile hizalama, modern LED adları, `nvmem` MAC ve `factory.bin` tanımı bekleniyor. |
| **Upstream `checkpatch` & Modülerleştirme** | **Eksik** | `dmt_open_main.c` (`9.212` satır) bölünmeli ve `41 ERROR / 196 WARNING` temizlenmeli. |
| **2-VPE VSMP (`200..203`)** | **Kapsam Dışı** | Üçüncü parti SMP yamaları bu depoya dahil edilmedi; önce kararlı 1-VPE açık VDSL2 hedefleniyor. |

---

## Dizin Yapısı

```text
econet-en751221-open-drivers/
├── LICENSE                       # GNU GPL v2.0 (GPL-2.0-only)
├── .gitignore
├── README.md                     # Bu dosya (TR + kısa EN özet)
├── CONTRIBUTING.md               # Clean-room, DCO, test ve güvenlik kuralları
├── OPENWRT_UPSTREAM_ROADMAP.md   # Upstream PR durumu, gap tablosu ve 5 aşamalı plan
├── VDSL2_DMT_STATUS.md           # M0→M35s teknik özet, kırmızı çizgiler ve görev haritası
├── docs/
│   └── hardware-atlas/           # Açık kaynak donanım/yazmaç referans notları
├── drivers/
│   ├── econet-dmt-open/          # Açık kaynak EN751221 DMT/AFE çekirdek modülü
│   │   ├── src/                  # Çekirdek modül kaynak dosyaları (*.c, *.h)
│   │   ├── tests/                # Host birim testleri (test_ghs, test_vdsl2)
│   │   └── openwrt-package/      # OpenWrt paket Makefile iskeleti
│   ├── econet-dmt-ro-snap/       # Salt-okunur tanı/anlık görüntü modülü
│   └── econet-ptm/               # EN751221 PTM ağ arayüzü sürücüsü
├── openwrt-patches/
│   ├── README.md                 # Yama envanteri ve hedef upstream depoları
│   ├── kernel/                   # Linux 6.18 yamaları (920, 922, 923)
│   ├── econet-eth/               # econet-eth yamaları (01..09)
│   ├── mt76/                     # mt7603 / mt7663 yamaları (100, 900..905)
│   └── dts/                      # Device Tree dosyaları (VC220-G3u v2)
└── tools/
    ├── check_privacy_and_blobs.sh # Gizlilik (PII) ve kapalı ikili denetim betiği
    ├── check_status_ro.sh        # Salt-okunur cihaz durum kontrol betiği
    ├── run_m35r_safe.sh          # Güvenli M35r canlı test betiği
    └── test_ap_gate_safe.sh      # İzole AP güvenlik kapısı test betiği
```

*(Not: Dizin içeriği, sürücü ve yama kopyaları eklendikçe bu ağaçla birebir senkronize edilir.)*

---

## Hızlı Doğrulama Komutları

Host birim testlerini (çapraz derleme veya modem olmadan) çalıştırmak için:

```sh
make -C drivers/econet-dmt-open/tests test
```

Herhangi bir commit veya pull request öncesi gizlilik ve kapalı ikili denetimini çalıştırmak için:

```sh
./tools/check_privacy_and_blobs.sh
```

*(İsteğe bağlı: kişisel özel kara liste eklemek için depo kökünde git dışı `.privacy-denylist.local` dosyasını yerel olarak oluşturabilirsiniz.)*

---

## English Summary for OpenWrt / Linux Developers

**`econet-en751221-open-drivers`** is a 100% open-source (`GPL-2.0-only`, zero proprietary blobs) driver and upstreaming workspace for **EcoNet EN751221** (MIPS32 34Kc) xDSL routers, initially validated on **TP-Link VC220-G3u v2**.

- **Current milestone (M35s, 30.12.2026):** `econet_dmt_open.ko` implements clean-room G.994.1 framing/CRC, `O-SIGNATURE` parsing (195 B / 15-band), pure-integer UPBO/TX PSD calculation (`ecnt_isqrt64()`), raw HDLC `R-MSG1` encoding, PBUS-safe register access widths, IRQ atomicity fixes, and passes the isolated AP hardware safety gate (`M35R_DRY_PASS`). Live `O-UPDATE` → **Showtime** → **PPPoE** is **not complete yet**; this repository is for collaborative development, not a daily-driver firmware image.
- **How you can help:**
  1. Complete VDSL2 `O-UPDATE` / `SYNCHRO1` / `MEDLEY` → Showtime in `econet-dmt-open` (see [VDSL2_DMT_STATUS.md](VDSL2_DMT_STATUS.md)).
  2. Integrate `econet-ptm` with `netif_carrier_on/off` and OpenWrt `pppoe-wan`.
  3. Clean up and upstream standalone patches (`922` ESMT F50L1G41A SPI-NAND, `mt7603` `904`/`905`, `econet-eth` fixes, `923` MIPS DMA post-flush, and VC220-G3u v2 DTS aligned with OpenWrt PR `#25330`; see [OPENWRT_UPSTREAM_ROADMAP.md](OPENWRT_UPSTREAM_ROADMAP.md)).
  4. Run safe hardware checks (`panic=5`, AP safety gate) on additional EN751221 boards and DSLAM lines.
- **Rules:** Strictly `GPL-2.0-only`, clean-room only, no proprietary binaries or stock disassembly, DCO `Signed-off-by` required. Run `make -C drivers/econet-dmt-open/tests test` and `./tools/check_privacy_and_blobs.sh` before submitting changes.
