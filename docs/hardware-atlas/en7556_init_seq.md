# EN7556 / A60928 Harici & Dahili AFE Başlatma Dizisi (M7.0)

- **Kaynak:** `tc3162_dmt.ko` (`en7556_register_map` = 201 kayıt × 5 B, `afeA60928_register_map` = 208 kayıt × 5 B) ve `tc3162_dmt.asm`.
- **Hedef SoC:** EN751221 (`0x1fbf8214 = 0x4841e005` → bit6=0, `0x1fbf8218 = 0x7c7cc000` → bit2=0).
- **Kayıt formatı:** `(sw_idx, hw_addr, bit_width, bit_shift, flags)`.
- **Not:** `0x1fb00860` EN751221 üzerinde `0xdeadbeef` döndüğünden **asla kullanılmaz**.

## 1. `HwAfeA60928HwInit()` Özeti
1. `HwAfeA60928Read(0x5d, 0x2e)` değerini okur ve saklar (canlı donanımda `0x01`).
2. `page=0x5d` üzerindeki `0x00..0x33` (0..51) adreslerine 4'erli multi-write ile `0xff` yazar (her grup arasında 1 DMT sembol gecikmesi).
3. `0x2e` adresine sakladığı ilk değeri geri yazar.
4. `page=0x10` (dahili A60928 köprüsü) üzerindeki `0x00..0x06`, `0x09..0x18`, `0x1b..0x21` slotlarını `0x00` ile sıfırlar.

## 2. `HwAfeA60928SetDslMode()` — `page=0x10` (Dahili Köprü) ve M2.5 Karşılaştırması

| `sw_idx` | `hw_addr` | Bit Alanı | Stok Değer | M2.5 Canlı `slot[i]` | Eşleşme |
|---:|---:|---|---|---:|---|
| 38 | `0x00` | `[11:9]` | `6` (`0x0c00`) | `0x00060c48` | Birebir |
| 40 | `0x00` | `[6]` | `1` (`0x0040`) | `0x00060c48` | Birebir |
| 42 | `0x00` | `[3:1]` | `4` (`0x0008`) | `0x00060c48` | Birebir |
| 43 | `0x00` | `[0]` | `0` | `0x00060c48` | Birebir |
| 46 | `0x01` | `[23:21]` | `4` | `0x01941240` | Uyumlu |
| 69 | `0x02` | `[8]` | `1` | `0x00550133` | Birebir |
| 68 | `0x02` | `[9]` | `0` | `0x00550133` | Birebir |
| 67 | `0x02` | `[10]` | `1 → 0` (pulse) | `0x00550133` | Uyumlu |
| 84 | `0x04` | `[0]` | `1` | `0x00000601` | Birebir |
| 87 | `0x05` | `[25:24]` | `1` | `0x01a11107` | Birebir |
| 92 | `0x05` | `[12]` | `1` | `0x01a11107` | Birebir |
| 97 | `0x05` | `[3]` | `0` | `0x01a11107` | Birebir |

## 3. `page=0x5d` (EN7556 Harici Seri AFE) VDSL2 Alanları

| Kaynak | `sw_idx` | `hw_addr` | Bit Alanı | Değer | Not / Canlı Doğrulama |
|---|---:|---:|---|---|---|
| `SetDslMode` | 52 | `0x00` | `[7]` | `1` | M2.5 canlı `0x00 = 0x80` (**birebir**) |
| `OtherParam` | 65 | `0x02` | `[5:2]` | `3` | M2.5 canlı `0x02 = 0x0d` (**birebir**) |
| `OtherParam` | 68 | `0x03` | `[4:1]` | `0` | |
| `OtherParam` | 69 | `0x03` | `[0]` | `0` | |
| `SetDslMode` | 71 | `0x04` | `[6]` | `1` (var) | M2.5 canlı `0x04 = 0x40` (**birebir**) |
| `OtherParam` | 76 | `0x05` | `[7:4]` | `0` | |
| `OtherParam` | 77 | `0x05` | `[3:2]` | `0` | |
| `OtherParam` | 79 | `0x06` | `[7:4]` | `2` | Toplam `0x06 = 0x2f` |
| `OtherParam` | 80 | `0x06` | `[3:0]` | `0xf` | Toplam `0x06 = 0x2f` |
| `OtherParam` | 81 | `0x07` | `[7:4]` | `0` | |
| `OtherParam` | 82 | `0x07` | `[3]` | `0` | |
| `OtherParam` | 84 | `0x08` | `[7:4]` | `0` | |
| `OtherParam` | 85 | `0x08` | `[3]` | `0` | |
| `OtherParam` | 87 | `0x09` | `[7:6]` | `2` | `0x80` |
| `OtherParam` | 89 | `0x09` | `[3:0]` | `0` | |
| `OtherParam` | 95 | `0x0a` | `[0]` | `1` | |
| `SetDslMode` | 109 | `0x10` | `[7]` | `0` | |
| `SetDslMode` | 117 | `0x11` | `[0]` | `1` | |
| `SetDslMode` | 131 | `0x16` | `[2]` | `1` | |
| `SetDslMode` | 147 | `0x1f` | `[7:0]` | `0xff` | |

## 4. Açık Kalanlar (Sonraki Adım)
- `HwAfeA60928SetDslMode` içinde `<var>` ile işaretlenen (`0x01`, `0x12..0x15`, `0x19..0x1a`) register değerlerinin ana modemden **salt okunur** veya `SetDslMode` dallarından doğrulanması.
- `HwAfeA60928HwCAL()` kalibrasyon adımlarının analizi.
- M7.1 canlı test (onaylı pencerede): `afe_en7556_init` sonrası `DIAG_RAM != 0` ve `0x0c1b != 0` sinyali aranacak.
