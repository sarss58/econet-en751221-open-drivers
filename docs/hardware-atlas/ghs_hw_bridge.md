# G.994.1 (G.hs) Donanım Köprüsü (`SymGen` / `Diag` / `Feq` / `Sys`)

Disassembly'den çıkarılmış, G.994.1 (`R-TONES-REQ`, `C-TONES`, `CL`, `CLR`, `MS`, `ACK`)
gönderme/alma için gereken en küçük `0x1f900000` register kümesi:

| Alt Blok | Ofset | Genişlik | Yön | Kaynak `Hw*` Fonksiyonu | İşlev |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `Sys` | `+0x000c..0x000f, +0x0013` | `u8` | W | `HwSysSetDmtIntMask` | Bireysel DMT kesme maske byte'ları |
| `SymGen` | `+0x0500` | `u32` | W | `HwSymGenDpskSym` | DPSK sembol kontrol (`0x00800049`/`4a` + bayraklar) |
| `SymGen` | `+0x050f` | `u8` | W | `HwSymGenClrFifo` | `1` yazınca TX FIFO temizlenir |
| `SymGen` | `+0x0513` | `u8` | W | `HwSymGenInsertData` | TX FIFO veri byte portu |
| `SymGen` | `+0x051a` | `u16` | R | `HwSymGenGetFreeDataSize` | TX FIFO boş alan (bayt) |
| `Feq` | `+0x0a3d` / `+0x0a3e` | `u8`/`u16` | W | `HwFeqWatchToneCtrl1` | İzlenen ton 1 (enable / ton indeksi) |
| `Feq` | `+0x0a41` / `+0x0a42` | `u8`/`u16` | W | `HwFeqWatchToneCtrl2` | İzlenen ton 2 |
| `Feq` | `+0x0a45` / `+0x0a46` | `u8`/`u16` | W | `HwFeqWatchToneCtrl3` | İzlenen ton 3 |
| `Feq` | `+0x0a49` / `+0x0a4a` | `u8`/`u16` | W | `HwFeqWatchToneCtrl4` | İzlenen ton 4 |
| `Diag` | `+0x0c03` | `u8` | W | `HwDiagDpsk` | DPSK demodülatör kontrolü |
| `Diag` | `+0x0c0b` | `u8` | W | `HwDiagSetIntPeriod` | Diag kesme periyodu |
| `Diag` | `+0x0c39` | `u8` | W | `HwDiagSetDiagMode` | Diag modu (`0..15`) |
| `Diag` | `+0x0c3a` | `u16` | W | `HwDiagReadDiagRam` | Diag RAM indeksi (`0..2917`) |
| `Diag` | `+0x0c3c` | `u32` | R | `HwDiagReadDiagRam` | Diag RAM veri çıkışı |
| `Diag` | `+0x0c48`/`0c4a`/`0c4e` | `u16` | W | `HwDiagB43ToneIndexCfg` | B43 taşıyıcı ton indeksleri |

## M2/M3 Akış Özeti (Clean-Room Hedef)
1. `HwDiagB43ToneIndexCfg` ve `HwFeqWatchToneCtrl1..4` ile G.994.1 B43/V43 tonları dinlemeye alınır.
2. `HwSymGenClrFifo` → `HwSymGenInsertData` → `HwSymGenDpskSym` ile `R-TONES-REQ` ve `CLR` / `ACK(1)` gönderilir.
3. Kesme (`hwirq 19`) geldiğinde `HwDiagReadDiagRam` üzerinden alınan bitler `ecnt_ghs_decode_frame()` ile çözülüp `ecnt_ghs_fsm_step()` içine verilir.
4. `GHS_STATE_HANDOFF_VDSL2` durumuna geçildiğinde kontrol VDSL2 G.993.2 eğitim katmanına devredilir.
