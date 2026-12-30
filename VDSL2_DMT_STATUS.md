# VDSL2 / DMT Geliştirme Durumu (`M0 → M35s`)

Bu belge, **EcoNet EN751221** için %100 açık kaynak (`GPL-2.0-only`) geliştirilen `econet_dmt_open.ko` çekirdek modülünün **30.12.2026** itibarıyla doğrulanmış teknik durumunu, donanım kırmızı çizgilerini ve Showtime'a giden görev haritasını içerir.

> **Özet Durum:** Modül şu an **M35s** aşamasındadır. G.994.1 el sıkışma, `O-SIGNATURE` çözümleme, saf tamsayı UPBO/TX PSD hesabı, ham HDLC `R-MSG1` üretimi, PBUS yazmaç genişlik temizliği, IRQ atomik korumaları ve AP güvenlik kapısı (`M35R_DRY_PASS`) tamamlanmıştır. Canlı `O-UPDATE` → `MEDLEY` → **Showtime** → **PPPoE** zinciri henüz açık görevdir.

---

## 1. İlerleme Özeti (`M0 → M35s`)

### Kanıtlanan Temel Aşamalar

- **M0 (Donanım Atlası):** 27 blok ve 1.161 `(blok, ofset)` çifti + A60928/EN7556 haritaları çıkarıldı; ayrı bir DSP firmware olmadığı, denetimin doğrudan sürücü/donanım yazmaçlarıyla yapıldığı doğrulandı.
- **M1 – M4.4 (Temel Çekirdek ve Kesme Yolu):** DT bağlama (`1f900000.dmt`), `soft_reset`, `page=0x5d` harici AFE okuma (`11/11 rc=0`), `IRQ 19` + `ecnt-dmtd` kthread, `LOOPBACK`/`ABIST`, `econet_ptm.ko` temel bağlama ve `TxTPSTC`/`RxTPSTC`/`FEQ`/`TEQ`/`GDMA` blok erişimleri doğrulandı.
- **M5 – M15 (AFE ve G.994.1 Zamanlama):** `ecnt_afe_ext_write` (`rc=0`), VDSL2 17a temel bant ayarları (`us1=0x04b50367`, `us2=0x0ade07b4`, `pilot=502`), `160 µs hrtimer` kick + sembol tekilleştirme ile sabit `Δsym = 4`, ISO 3309 **HDLC `0x7e` bit-stuffing/unstuffing + CRC-16-CCITT** ve `2.048` örneklik `IRQ 19` DPSK ring-buffer altyapısı oluşturuldu.
- **M16 – M17.2 (RX Zinciri ve Otokorelasyon Doğrulaması):** `AFE_EN7556_FULL` (`26/26, err=0`) + `RXFLTR_GHS19` (`ovfl: 0000ff00 → 00000000`) ile `uniq=63/64` ve `nz=2045/2048 (%99,9)` temiz RX akışı yakalandı; gürültü ve gerçek sinyal ayrımı otokorelasyon kontrol testleriyle dürüstçe doğrulandı.
- **M18 – M35r (G.994.1 → VDSL2 CD1/TX Altyapısı):**
  - Tam G.994.1 el sıkışma akışı ve canlı Annex B 17a **`O-SIGNATURE` (195 B, 15-bant)** yakalama/ayrıştırma (`ecnt_vdsl2_parse_o_signature()`).
  - **`ecnt_isqrt64()`** ile yalnızca 64-bit tamsayı aritmetiği (`float`/`double` yok) kullanan UPBO / TX PSD hesaplaması (`0` sapma).
  - **`ecnt_vdsl2_soc_hdlc_encode_raw()`** ile ham HDLC **`65..67 B` `R-MSG1`** çerçeve üretimi (`ecnt_vdsl2_build_r_msg1_from_osig()`).
  - `HwSymGenVdsl2Signal` için `0x0500` komut kelimesi bit düzeni (`ecnt_vdsl2_symgen_cmd()`).
  - `DMT+0x8000` (FEQ RX tablosu, 2.912 girdi) ve `DMT+0xc000` (TX QAM tablosu, US1 `871..1205` + US2 `1972..2782` = `1.146` ton, en fazla 2.520 girdi) yazım yardımcıları.
- **M35s (Kararlılık ve Güvenlik Sertleştirmesi):**
  - PBUS yazmaç erişim genişliklerinin (`sb`/`sh`/`sw`) denetlenip düzeltilmesi.
  - IRQ kesme yolu ile ana akış arasındaki atomik/yarış korumaları ve `ok_lens >= 3` sınır kontrolü ile `tx_won` `O-SIGNATURE` geri-dönüş koruması.
  - İzole AP üzerinde donanım güvenlik kapısı doğrulandı: **`M35R_DRY_PASS`** (`a08=00000008 a0c=00000101 c30=200d00f0 c38=00010ab3 002c=02800000`, `rc=0`).
  - İlgili laboratuvar commit zinciri: `288225c` → `1392079` → `a00c498` → `ef4f953`.

---

## 2. Donanım Kırmızı Çizgileri

Bu donanımda yapılan değişikliklerde aşağıdaki kurallar ihlal edilemez:

1. **PBUS Genişlik Kuralı:** MIPS32 Big-Endian EcoNet PBUS yazmaçlarında yalnızca doğru erişim genişliğini kullanın (`ioread8`/`iowrite8` → `sb`, `ioread16`/`iowrite16` → `sh`, `ioread32`/`iowrite32` → `sw`). Yanlış genişlik Sessiz Veri Bozulması veya donanım kilitlenmesi üretir.
2. **Salt-Okunur (RO) Yazmaç Yasağı:** `AFE_BRIDGE slot[7]` ve `slot[8]` gibi RO/durum alanlarına zorla yazma/eşleşme bekleme yapmayın (`M35R_DRY_PASS` logunda beklenen `mismatches=2`).
3. **Önce AP Güvenlik Kapısı:** Yeni yazmaç veya durum makinesi değişikliklerini birincil DSL hattına taşımadan önce izole AP cihazında `M35R_DRY_PASS` doğrulamasından geçirin.
4. **Sürücü Geri Yükleme Yasağı:** `econet_dmt_open.ko` kaldırıldıktan (`rmmod`) sonra aynı oturumda kapalı stok DMT modülünü geri `insmod` **etmeyin**; geri dönüş için temiz `reboot` kullanın.
5. **Otomatik Kurtarma:** Canlı testlerde `panic=5` etkin tutulmalıdır.
6. **Canlı Debug Yasağı:** Çekirdeği kilitleyebilen stok `rts dbgmsg` komutlarını canlı hatta çalıştırmayın.
7. **Kayan Nokta Yasağı:** Çekirdek modülünde `float`/`double` kullanımı yasaktır; tüm PSD/UPBO/SNR hesapları saf tamsayı ile yapılır (`ecnt_isqrt64()`).

---

## 3. Geliştirici Görev Haritası (`M35 → M38`)

| Aşama | Hedef | İlgili Dosya / Fonksiyon / Kayıtlar | Kabul Kriteri |
|---|---|---|---|
| **M35 (Tamamla)** | Canlı `R-P-CD1` + `R-MSG1` → `O-UPDATE` & `SYNCHRO1` kilidi | `dmt_open_main.c` (`m35r_run_vdsl2_stock_cd1`), `econet_dmt_vdsl2.c` (`ecnt_vdsl2_build_r_msg1_from_osig`, `ecnt_vdsl2_soc_hdlc_encode_raw`), `R[028..036]` akış sırası | DSLAM'dan tutarlı FCS-OK `O-UPDATE` ve `SYNCHRO1` yakalanması. |
| **M36** | Kanal kestirimi, SNR ölçümü ve eğitim | `R[037..058]`, `DiagMode=1` (`0x0c39`) ErrPwr SNR okuması, `DMT+0x8000` (FEQ RX tablosu) ve `DMT+0xc000` (TX QAM tablosu) | Gerçek ton bazlı SNR tablosu, bit-loading ve `R-PMS-TC`/bit-gain güncellemesi. |
| **M37** | `MEDLEY` → **Showtime** kararlılığı | `R[059..080]`, `TxTPSTC`/`RxTPSTC`, yeniden eğitim (retrain) ve link-loss kurtarma | En az 30 dk kesintisiz Showtime, düşük CRC/FEC hata oranı. |
| **M37.5** | Upstream kod kalitesi ve modülerleştirme | `dmt_open_main.c` (`9.212` satır → alt modüllere bölme), `scripts/checkpatch.pl` | `checkpatch.pl` `0 ERROR`, gereksiz deneysel test yollarının temizlenmesi. |
| **M38** | `econet_ptm.ko` canlı PPPoE ve OpenWrt entegrasyonu | `drivers/econet-ptm/econet_ptm.c` (`609` satır), `netif_carrier_on/off`, `pppoe-wan` | OpenWrt üzerinde gerçek WAN bağlantısı, hız/ping doğrulaması ve temiz link-up/down geçişi. |

---

## 4. Modül Kaynak Dosya Haritası (`drivers/econet-dmt-open/src/`)

Aşağıdaki satır sayıları **30.12.2026** tarihli kaynak ağacından `wc -l` ile doğrulanmıştır (`.mod.c` derleme çıktısı hariç genel toplam **`14.552`** satır: 8 `.c` = `13.552`, 8 `.h` = `1.000`).

| Dosya | Satır | Sorumluluk |
|---|---:|---|
| `dmt_open_main.c` | `9.212` | Platform/DT probe, `IRQ 19`, `ecnt-dmtd` kthread, debugfs/kontrol arayüzü ve M35r/M35s dahil deneysel durum akışları (`m35r_run_vdsl2_stock_cd1`). |
| `econet_dmt_vdsl_hw.c` | `960` | VDSL2 donanım katmanı: FEQ (`DMT+0x8000`), TX QAM (`DMT+0xc000`), SymGen (`0x0500`–`0x0533`), DiagMode (`0x0c39`). |
| `econet_dmt_ghs.c` | `849` | Clean-room ITU-T G.994.1 (G.hs) çerçeveleme, HDLC ve CRC-16-CCITT protokol katmanı. |
| `econet_dmt_vdsl2.c` | `833` | VDSL2 SOC/HDLC (`ecnt_vdsl2_soc_hdlc_encode_raw`), `O-SIGNATURE` ayrıştırıcı (`ecnt_vdsl2_parse_o_signature`), `ecnt_isqrt64()` UPBO/PSD hesabı ve `R-MSG1` üretimi (`ecnt_vdsl2_build_r_msg1_from_osig`). |
| `econet_dmt_ghs_hw.c` | `631` | G.994.1 donanım köprüsü (`SymGen`, DPSK RX/TX, bant ayarları). |
| `econet_dmt_afe.c` | `571` | EN7556 / A60928 AFE algılama, `page=0x5d` dolaylı R/W ve `AFE_BRIDGE` varsayılanları. |
| `econet_dmt_hal.c` | `353` | Donanım soyutlama katmanı (`ioremap`, pasif snapshot ve güvenli MMIO yardımcıları). |
| `econet_dmt_compat.c` | `143` | Çekirdek sürümü ve yardımcı uyumluluk katmanı. |
| `econet_dmt_ghs.h` | `240` | G.994.1 veri yapıları ve host/kernel ortak arayüzü. |
| `dmt_regs.h` | `205` | EN751221 DMT/AFE yazmaç ofset ve bit tanımları (`drivers/econet-dmt-open/src/dmt_regs.h`). |
| `econet_dmt_vdsl2.h` | `196` | VDSL2 durum makinesi, SOC, `O-SIGNATURE` ve `R-MSG1` bildirimleri. |
| `econet_dmt_ghs_hw.h` | `110` | G.994.1 donanım arayüz bildirimleri. |
| `econet_dmt_vdsl_hw.h` | `81` | VDSL2 donanım yardımcı bildirimleri. |
| `econet_dmt_hal.h` | `76` | HAL yapıları ve fonksiyon bildirimleri. |
| `econet_dmt_afe.h` | `68` | AFE yapıları ve fonksiyon bildirimleri. |
| `econet_dmt_compat.h` | `24` | Uyumluluk başlığı. |

*(Not: `econet_dmt_open.mod.c` derleme tarafından üretilen geçici dosyadır ve `.gitignore` kapsamındadır.)*
