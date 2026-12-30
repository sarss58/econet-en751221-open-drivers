# Katkı Rehberi (CONTRIBUTING)

Bu depo **%100 açık kaynak (`GPL-2.0-only`)** ve clean-room ilkeleriyle yürütülür. Katkı göndermeden önce aşağıdaki kuralları uygulayın.

---

## 1. Lisans ve Clean-Room Politikası

- Depodaki tüm kaynak kodlar ve yamalar **`GPL-2.0-only`** lisanslıdır. Yeni C ve başlık dosyalarına SPDX başlığı ekleyin:
  ```c
  /* SPDX-License-Identifier: GPL-2.0-only */
  ```
- **Yasak içerikler:**
  - Kapalı ikili dosyalar (`.ko`, `.bin`, `.img`, firmware dökümleri).
  - Üretici/stok ikili dosyalarından alınmış ham disassembly çıktıları (`.asm`), tescilli kaynak kodlar veya lisansı belirsiz kod parçaları.
  - Kişisel bilgiler, gerçek IP/MAC adresleri, SSH anahtarları, modem yapılandırma yedekleri veya kullanıcı parolaları.
- Çekirdek kodlarında kesinlikle **`float`/`double`** kullanmayın (yalnızca tamsayı aritmetiği).
- EcoNet/MIPS32 PBUS yazmaç erişimlerinde genişlik kuralına (`ioread8/16/32`, `iowrite8/16/32` — `sb`/`sh`/`sw`) ve salt-okunur (RO) yazmaç yasağına uyun.

---

## 2. DCO (`Signed-off-by`) ve Commit Biçimi

Resmi Linux ve OpenWrt kabul şartlarına uyum için her commit, gerçek ad veya açıkça kabul edilen geliştirici kimliği ve e-posta içeren **Developer Certificate of Origin (DCO)** imzası taşımalıdır:

```text
econet-dmt-open: kisa ve aciklayici konu satiri

Degisikligin teknik gerekcesini, dogrulama yontemini ve varsa donanim
uzerindeki etkisini aciklayan kisa govde (72 karakter sarma).

Signed-off-by: Ad Soyad <eposta@example.org>
```

Önerilen konu ön ekleri:
- `econet-dmt-open:` — DMT/AFE çekirdek modülü
- `econet-ptm:` — PTM ağ arayüzü sürücüsü
- `patches/kernel:` — Linux `6.18` yamaları
- `patches/mt76:` — `mt7603` / `mt7663` yamaları
- `patches/econet-eth:` — `econet-eth` yamaları
- `dts:` — Device Tree değişiklikleri
- `docs:` — Dokümantasyon

`git commit -s` komutu `Signed-off-by` satırını otomatik ekler.

---

## 3. Pull Request Öncesi Zorunlu Kontroller

1. **Gizlilik ve kapalı ikili denetimi:**
   ```sh
   ./tools/check_privacy_and_blobs.sh
   ```
   Betik sıfır hata ile çıkmalıdır.

2. **Host birim testleri:**
   ```sh
   make -C drivers/econet-dmt-open/tests test
   ```
   Tüm testler (`test_ghs`, `test_vdsl2`) hatasız (`PASS`) tamamlanmalıdır.

3. **Kabuk betiği ve satır sonu kontrolü:**
   - Tüm metin dosyaları UTF-8 ve **LF (`\n`)** satır sonuna sahip olmalıdır (CRLF=0).
   - Eklenen veya değiştirilen her `.sh` betiği `sh -n <betik.sh>` kontrolünden geçmelidir.

4. **Kod stili (upstream hedefli yamalar için):**
   - Linux çekirdeği/OpenWrt yamaları `scripts/checkpatch.pl` ile denetlenmelidir (hedef: `0 ERROR`).
   - `.dts`/`.dtsi` değişiklikleri mümkünse `make dtbs_check` ile doğrulanmalıdır.

---

## 4. Güvenli Canlı Donanım Test Protokolü

Canlı donanım testleri yalnızca yedek bir test cihazında veya kurtarma erişimi hazır bir modemde yapılmalıdır.

### Ortam Değişkenleri

Betiklerde veya raporlarda sabit IP ya da anahtar yolu tutmayın; ortam değişkeni kullanın:

| Değişken | Amaç |
|---|---|
| `MODEM_IP` | Birincil DSL test modemi adresi (ör. `<MODEM_IP>`) |
| `AP_IP` | DSL hattından izole AP/regresyon cihazı adresi (ör. `<AP_IP>`) |
| `SSH_KEY` | Yerel SSH özel anahtar dosya yolu (`<SSH_KEY>`) |
| `CONFIRM_AP_GATE=1` | İzole AP güvenlik kapısı testine açık onay |
| `CONFIRM_LIVE_MAIN=1` | Birincil DSL modeminde kontrollü test çalıştırmaya açık onay |

### Zorunlu Güvenlik Adımları

1. **Önce AP güvenlik kapısı:** Birincil DSL modemine dokunmadan önce, hat bağlantısı olmayan yedek/AP cihazında `CONFIRM_AP_GATE=1` ile sürücü yükleme ve kuru yazmaç testi (`M35R_DRY_PASS`) doğrulanmalıdır.
2. **Otomatik kurtarma (`panic=5`):** Test cihazında çekirdek paniği halinde otomatik yeniden başlatma (`panic=5`) etkin olmalıdır.
3. **Sürücü geçiş kuralı:** `econet_dmt_open.ko` ile `rmmod` yaptıktan sonra kapalı stok DMT modülünü aynı oturumda geri `insmod` **etmeyin**; stok sürücüye dönüş gerekiyorsa cihazı temiz şekilde yeniden başlatın (`reboot`).
4. **Sınır dışı araçlardan kaçının:** Stok `rts dbgmsg` gibi cihazı kilitleyebilecek canlı hata ayıklama komutlarını kullanmayın.
5. **Canlı test onayı:** Birincil DSL modem testleri yalnızca `CONFIRM_LIVE_MAIN=1` ile, kullanıcının açık onayı altında ve kısa süreli zaman aşımlarıyla çalıştırılır.
6. **Raporlama:** Log paylaşmadan önce seri numarası, MAC, PPPoE kullanıcı adı, IP ve üretici tanımlayıcılarını maskeleyin (`<MODEM_IP>`, `<VENDOR_ID_HEX>` vb.).
