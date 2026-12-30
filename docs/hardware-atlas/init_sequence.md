# EcoNet EN751221 DMT/VDSL2 Donanım Başlatma ve AFE Protokolü (Eğitim Rehberi)

Bu belge `tc3162_dmt.asm` disassembly'sinden çıkarılmış **kanıtlı** donanım akışını özetler.
Mevcut `openwrt-vc220` projesinden tamamen izoledir.

---

## 1. İki Temel Tasarım Prensibi (Gömülü Linux Dersi)

1. **Tek `0x1f900000` penceresi, 26 mantıksal alt blok:**
   `init_module()` içinde `HwDmtHwInit(0xbf900000)` çağrılır ve 26 farklı `Hw*SetBaseAddr()`
   fonksiyonuna aynı taban adres verilir. Her alt blok kendi sabit ofset aralığına erişir
   (ör. `Sys: 0x0000..0x00b7`, `AFE: 0x0800..0x1400`, `Diag: 0x0c00..0x0cf2`, `RxTPSTC: 0x1080..0x10b7`).
2. **"Okuma (`Read`)" her zaman pasif değildir:**
   Analog ön yüz (A60928 / EN7556) harici bir çiptir. Dahili köprü (`page = 0x10`) pasif okunabilir,
   ancak harici AFE register okuması (`page = 0x5d`) önce `0xbfb00860` ve DMT komut register'larına
   **yazıp** donanım el sıkışması (polling) başlatır. Bu yüzden M1 salt okunur sürücüsünde `page = 0x5d`
   kesinlikle tetiklenmez.

---

## 2. Başlatma Sırası (`init_module` → `adslDMTInit`)

```text
init_module()
 ├─ HwDmtHwInit(0xbf900000)      // 26 DMT alt bloğunun taban adresini kur
 ├─ HwGdmaSetBaseAddr(0xbfb30000) // Yardımcı GDMA taban adresi
 ├─ AdslResetModuleInit()        // 0xbfb00084: 0 -(20ms)-> 1 -(20ms)-> 0 -(20ms)
 ├─ adsl_dev_ops_register()      // Üst katman vtable (TCIfQuery/TCIfSet/CI komutları)
 ├─ vdsl_dev_ops_register()      // VDSL2 CI komutu
 ├─ AdslTaskInit()               // dmtd kernel thread'i başlat
 └─ adslDMTInit()
     ├─ dmtBankSet()             // 0xbfb00034 = 0x80050000; 0xbfb00084 = 1 -(200ms)-> 0
     ├─ request_threaded_irq(20, AdslInterrupt, ...) // DTS hwirq 19
     ├─ memset(task_queue_tc, 0); memset(sys_param, 0); RtsReset();
     ├─ HwAfeHwInit()            // A60928 veya EN7556 (A60929) analog ön yüz kurulumu
     ├─ GhsEntry() / Adsl1Entry() / Adsl2Entry() / Vdsl2Entry()
     ├─ HwSysGetVersion()        // DMT_BASE + 0x0000
     └─ HwSymGenReset() / HwSysReset() / HwAfeSetClkm70Type() / HwAfeGetDslPllNpboVal()
```

---

## 3. Üç Farklı Reset Fonksiyonunun Farkı

| Fonksiyon | Register'lar | Süre | Kullanım Amacı |
| :--- | :--- | :--- | :--- |
| `HwNpDmtReset()` | `0xbfb00084` bit 0 (RMW) | `1 ms` | DMT çekirdeğine yumuşak reset darbesi |
| `AdslResetModuleInit()` | `0xbfb00084` (`0 → 1 → 0`) | `3 × 20 ms` | Modül ilk yüklemesinde tam temizleme |
| `dmtBankSet()` | `0xbfb00034 = 0x80050000`, `0xbfb00084` (`1 → 0`) | `200 ms` | Bank/saat ayarı sonrası DMT başlatma |

---

## 4. AFE (A60928 / EN7556) Erişim Protokolü

### 4.1. Dahili AFE Köprü Register'ları (`page = 0x10`, Pasif Okunabilir)
- `HwAfeA60928Read(0x10, idx)` → `ioread32(DMT_BASE + 0x1400 + (idx << 4))`
- `HwAfeA60928Write(0x10, idx, val)` → `iowrite32(val, DMT_BASE + 0x1400 + (idx << 4))`
*(Not: `idx` her zaman 16 bayt aralıklıdır: `0x1400, 0x1410, 0x1420, ...`)*

### 4.2. Harici AFE Seri Komut Veri Yolu (`page = 0x5d`, Yazma Gerektirir!)
Disassembly (`HwAfeA60928Read`):
```c
/* 1. SCU AFE kontrol bitini ayarla: bit 25 temizle, bit 24 set et */
val = ioread32(SCU_BASE + 0x0860);
val = (val & ~BIT(25)) | BIT(24);
iowrite32(val, SCU_BASE + 0x0860);

/* 2. Komut penceresini doldur */
iowrite8(0x5d, DMT_BASE + 0x0843);  /* slave/page ID */
iowrite8(0x00, DMT_BASE + 0x0842);  /* 0 = read, 1 = write */
iowrite32(addr, DMT_BASE + 0x0820); /* hedef AFE register adresi */
iowrite8(0x01, DMT_BASE + 0x0812);  /* komutu tetikle */

/* 3. En fazla 4000 * 250us (~1s) boyunca bit 0'i (cmd_done) yokla */
for (i = 0; i < 4000; i++) {
    udelay(250);
    if (ioread32(DMT_BASE + 0x0814) & BIT(0))
        break;
}
```
*(Çoklu yazmada `HwAfeA60928WriteMultiEnable`: `0x0842 = 1`, `0x0813 = count - 1`, `0x0812 = 0`, ardından `0x0814` bit 8 yoklanır!)*

---

## 5. Kesme (IRQ) ve Durum Makinesi Mimarisi (`AdslInterrupt`)

1. `HwSysGetIntStatus()` → `DMT_BASE + 0x0004` içinden bit `0..5` durum bayraklarını `sys_param + 20700` alanına yazar.
2. `HwDiagGetRxSymbolCnt()` → `DMT_BASE + 0x0c34`:
   - bit `[8:0]`: sembol sayacı (`0..511`)
   - bit `[23:16]`: süper-çerçeve (`superframe`) sayacı
3. `HwDiagGetRxShowtime()` ile Showtime bayrağı kontrol edilir; ağır işlemler `TCIfInsertTask()` ile `dmtd` kernel thread kuyruğuna atılır (**top-half kısa, bottom-half işçi thread** — klasik Linux sürücü tasarımı!).

---

## 6. Açık Kalan Soru (M2 İnceleme Konusu)

- `HwAfeA60928SetDslMode()` en başta `0xbfbf8214` (bit 6) ve `0xbfbf8218` (bit 2) adreslerini okuyor.
  Bu bölge EN751221'de çip/revizyon/efuse veya analog donanım yapılandırma penceresidir. M2 öncesi **sadece okuma** ile ne döndürdüğü ve `en751221` SoC ailesindeki resmi karşılığı doğrulanacaktır.
