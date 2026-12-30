# EcoNet EN751221 DMT (`0x1f900000`) Register Atlası

Bu dosya `tools/extract_dmt_atlas.py` tarafından salt okunur olarak üretilmiştir.

- **Alt blok sayısı (`Hw*SetBaseAddr`):** 27
- **Tespit edilen benzersiz (blok, ofset) çifti:** 1161
- **DMT dışı doğrudan MMIO erişim noktası:** 10

## Blok Özeti

| Blok | `.bss` ptr | Min Ofset | Max Ofset | Benzersiz Ofset |
| :--- | :--- | :--- | :--- | ---: |
| `AFE` | `0x07ba4` | `0x0800` | `0x1400` | 31 |
| `AGC` | `0x07e00` | `0x07c0` | `0x07c8` | 6 |
| `Band` | `0x07900` | `0x0e00` | `0x0efe` | 124 |
| `DeFrame` | `0x07820` | `0x017c` | `0x0272` | 72 |
| `Diag` | `0x07810` | `0x0c00` | `0x0cf2` | 109 |
| `EC` | `0x07950` | `0x0b00` | `0x0bb6` | 60 |
| `Feq` | `0x078b0` | `0x0a00` | `0x0a90` | 78 |
| `Frame` | `0x07840` | `0x0100` | `0x0198` | 78 |
| `Gdma` | `0x07e30` | `0x0004` | `0x02a8` | 5 |
| `Ifftfft` | `0x07960` | `0x0580` | `0x05dc` | 28 |
| `Intl` | `0x07830` | `0x0381` | `0x0fc0` | 46 |
| `MirrorFifo` | `0x07e44` | `0x1800` | `0x18ff` | 16 |
| `PLL` | `0x078d0` | `0x0ac0` | `0x0adf` | 19 |
| `Phyr` | `0x078f0` | `0x1100` | `0x11df` | 84 |
| `Qam` | `0x07870` | `0x0480` | `0x049c` | 7 |
| `RS` | `0x07880` | `0x0300` | `0x0367` | 17 |
| `RXFLTR` | `0x07df0` | `0x08c0` | `0x08d8` | 11 |
| `RawDataDump` | `0x07940` | `0x0740` | `0x0750` | 14 |
| `Rfi` | `0x078c0` | `0x0600` | `0x0693` | 68 |
| `RxTPSTC` | `0x07850` | `0x1080` | `0x10b7` | 13 |
| `SymGen` | `0x07890` | `0x0500` | `0x055b` | 49 |
| `Sys` | `0x078a0` | `0x0000` | `0x00b7` | 66 |
| `TEQ` | `0x078e0` | `0x0900` | `0x0993` | 113 |
| `TXFLTR` | `0x07df4` | `0x0000` | `0x089c` | 12 |
| `Ta` | `0x07930` | `0x0700` | `0x070c` | 7 |
| `TxTPSTC` | `0x07860` | `0x0f00` | `0x0f2c` | 7 |
| `Window` | `0x07920` | `0x0000` | `0x07ac` | 21 |

## DMT Dışı Doğrudan MMIO Erişimleri

| Adres (KSEG1) | Fonksiyonlar |
| :--- | :--- |
| `0xbfa20000` | `HwSysReadFnpllPwrOnDone`, `HwSysSetControlUljPllMode` |
| `0xbfa2012c` | `HwSysSetControlUljPllMode` |
| `0xbfa20130` | `HwSysReadFnpllPwrOnDone` |
| `0xbfb00000` | `HwAfeA60928Read`, `HwNpDmtReset` |
| `0xbfb00084` | `HwNpDmtReset` |
| `0xbfb00860` | `HwAfeA60928Read` |
| `0xbfbf0000` | `HwAfeA60928SetDslMode` |
| `0xbfbf8214` | `HwAfeA60928SetDslMode` |
| `0xbfbf8218` | `HwAfeA60928SetDslMode` |
| `0xbfffffff` | `HwRxTPSTCSetModeSlt` |

## Blok: `AFE`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0800` | `0x0800` | RW | 1 | `HwAfeGetTxUpShiftFactor`, `HwAfeSetTxUpShiftFactor` |
| `0x0802` | `0x0800` | W | 1 | `HwAfeSetCtrlEdge` |
| `0x0803` | `0x0800` | W | 1 | `HwAfeSetCtrlEdge` |
| `0x0804` | `0x0804` | W | 1 | `HwAfeSetUpAdcFifoRdStartAdj` |
| `0x0805` | `0x0804` | W | 1 | `HwAfeA60928SetDslMode`, `HwAfeSetUpAdcFifoEnable` |
| `0x0806` | `0x0804` | W | 1 | `HwAfeA60928SetDslMode`, `HwAfeSetCtrlEdge`, `HwAfeSetUpAdcFifo35to140Enable` |
| `0x0808` | `0x0808` | R | 4 | `HwAfeGetMaxValue` |
| `0x0812` | `0x0810` | W | 1 | `HwAfeA60928Read`, `HwAfeA60928WriteMultiEnable` |
| `0x0813` | `0x0810` | RW | 1 | `HwAfeA60928WriteMultiEnable` |
| `0x0814` | `0x0814` | R | 4 | `HwAfeCmdDoneFlag` |
| `0x0818` | `0x0818` | R | 4 | `HwAfeA60928Read` |
| `0x081c` | `0x081c` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0820` | `0x0820` | RW | 4 | `HwAfeA60928Read`, `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0824` | `0x0824` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0828` | `0x0828` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x082c` | `0x082c` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0830` | `0x0830` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0834` | `0x0834` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0838` | `0x0838` | RW | 4 | `HwAfeA60928WriteMulti`, `HwAfeA60928WriteMultiEnable`, `HwAfeA60928WriteMultiReset` |
| `0x0842` | `0x0840` | W | 1 | `HwAfeA60928Read`, `HwAfeA60928WriteMultiEnable`, `HwAfeSetI2cId` |
| `0x0843` | `0x0840` | W | 1 | `HwAfeA60928Read`, `HwAfeA60928WriteMultiEnable`, `HwAfeSetI2cId` |
| `0x0850` | `0x0850` | W | 4 | `HwAfeA60928SetFnpll3Data` |
| `0x0854` | `0x0854` | RW | 4 | `HwGetVcxoOpt`, `HwSetVcxoOpt` |
| `0x0856` | `0x0854` | RW | 1 | `HwGetVcxoOptBit`, `HwSetVcxoOptBit` |
| `0x0857` | `0x0854` | RW | 1 | `HwGetVcxoOptMid`, `HwSetVcxoOptMid` |
| `0x0860` | `0x0860` | RW | 4 | `HwGetDslPllNcpoMode`, `HwGetDslPllNcpoVal`, `HwSetDslPllNcpoMode`, `HwSetDslPllNcpoVal` |
| `0x086b` | `0x0868` | W | 1 | `HwAfeA60928SetDslMode`, `HwAfeSetRgAdcFifoSwRstEnable` |
| `0x086c` | `0x086c` | R | 4 | `HwGetDslPllNcpo` |
| `0x0873` | `0x0870` | W | 1 | `HwAfeA60928SetDslMode`, `HwAfeSetDacRstCtrlEnable` |
| `0x08c0` | `0x08c0` | W | 1 | `HwAfeA60928SetDslMode`, `HwAfeSetDnsamp2xBypassEnable` |
| `0x1400` | `0x1400` | RW | 4 | `HwAfeA60928Read`, `HwAfeA60928Write` |

## Blok: `AGC`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x07c0` | `0x07c0` | RW | 4 | `HwAgcRegTest` |
| `0x07c1` | `0x07c0` | RW | 1 | `HwAgcGetRxFltrPdEn`, `HwAgcPostPwrDetect`, `HwAgcPwrDetect` |
| `0x07c2` | `0x07c0` | RW | 1 | `HwAgcGetAfePdEn`, `HwAgcPostPwrDetect`, `HwAgcPwrDetect` |
| `0x07c3` | `0x07c0` | W | 1 | `HwAgcNorAvgDetect` |
| `0x07c4` | `0x07c4` | R | 4 | `HwAgcGetClipCounter` |
| `0x07c8` | `0x07c8` | R | 4 | `HwAgcGetRxPwr` |

## Blok: `Band`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0e00` | `0x0e00` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e02` | `0x0e00` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e04` | `0x0e04` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e06` | `0x0e04` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e08` | `0x0e08` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e0a` | `0x0e08` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e0c` | `0x0e0c` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e0e` | `0x0e0c` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e10` | `0x0e10` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e12` | `0x0e10` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e14` | `0x0e14` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e16` | `0x0e14` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e18` | `0x0e18` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e1a` | `0x0e18` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e1c` | `0x0e1c` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e1e` | `0x0e1c` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e20` | `0x0e20` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e22` | `0x0e20` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e24` | `0x0e24` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e26` | `0x0e24` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e28` | `0x0e28` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e2a` | `0x0e28` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e2c` | `0x0e2c` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e2e` | `0x0e2c` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e30` | `0x0e30` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e32` | `0x0e30` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e34` | `0x0e34` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e36` | `0x0e34` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e38` | `0x0e38` | RW | 2,4 | `HwTxBandRegTest`, `HwTxBandSetTxBand` |
| `0x0e3a` | `0x0e38` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e3c` | `0x0e3c` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e3e` | `0x0e3c` | W | 2 | `HwTxBandSetTxBand` |
| `0x0e44` | `0x0e44` | R | 4 | `HwTxBandRegTest` |
| `0x0e46` | `0x0e44` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e48` | `0x0e48` | R | 4 | `HwTxBandRegTest` |
| `0x0e4a` | `0x0e48` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e4c` | `0x0e4c` | R | 4 | `HwTxBandRegTest` |
| `0x0e4e` | `0x0e4c` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e50` | `0x0e50` | R | 4 | `HwTxBandRegTest` |
| `0x0e52` | `0x0e50` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e54` | `0x0e54` | R | 4 | `HwTxBandRegTest` |
| `0x0e56` | `0x0e54` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e58` | `0x0e58` | R | 4 | `HwTxBandRegTest` |
| `0x0e5a` | `0x0e58` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e5c` | `0x0e5c` | R | 4 | `HwTxBandRegTest` |
| `0x0e5e` | `0x0e5c` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e60` | `0x0e60` | R | 4 | `HwTxBandRegTest` |
| `0x0e62` | `0x0e60` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e64` | `0x0e64` | R | 4 | `HwTxBandRegTest` |
| `0x0e66` | `0x0e64` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e68` | `0x0e68` | R | 4 | `HwTxBandRegTest` |
| `0x0e6a` | `0x0e68` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e6c` | `0x0e6c` | R | 4 | `HwTxBandRegTest` |
| `0x0e6e` | `0x0e6c` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e70` | `0x0e70` | R | 4 | `HwTxBandRegTest` |
| `0x0e72` | `0x0e70` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e74` | `0x0e74` | R | 4 | `HwTxBandRegTest` |
| `0x0e76` | `0x0e74` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e78` | `0x0e78` | R | 4 | `HwTxBandRegTest` |
| `0x0e7a` | `0x0e78` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e7c` | `0x0e7c` | R | 4 | `HwTxBandRegTest` |
| `0x0e7e` | `0x0e7c` | W | 2 | `HwTxBandSetTxBandTotalToneNum` |
| `0x0e80` | `0x0e80` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e82` | `0x0e80` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e84` | `0x0e84` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e86` | `0x0e84` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e88` | `0x0e88` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e8a` | `0x0e88` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e8c` | `0x0e8c` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e8e` | `0x0e8c` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e90` | `0x0e90` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e92` | `0x0e90` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e94` | `0x0e94` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e96` | `0x0e94` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e98` | `0x0e98` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e9a` | `0x0e98` | W | 2 | `HwRxBandSetRxBand` |
| `0x0e9c` | `0x0e9c` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0e9e` | `0x0e9c` | W | 2 | `HwRxBandSetRxBand` |
| `0x0ea0` | `0x0ea0` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0ea2` | `0x0ea0` | W | 2 | `HwRxBandSetRxBand` |
| `0x0ea4` | `0x0ea4` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0ea6` | `0x0ea4` | W | 2 | `HwRxBandSetRxBand` |
| `0x0ea8` | `0x0ea8` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0eaa` | `0x0ea8` | W | 2 | `HwRxBandSetRxBand` |
| `0x0eac` | `0x0eac` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0eae` | `0x0eac` | W | 2 | `HwRxBandSetRxBand` |
| `0x0eb0` | `0x0eb0` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0eb2` | `0x0eb0` | W | 2 | `HwRxBandSetRxBand` |
| `0x0eb4` | `0x0eb4` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0eb6` | `0x0eb4` | W | 2 | `HwRxBandSetRxBand` |
| `0x0eb8` | `0x0eb8` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0eba` | `0x0eb8` | W | 2 | `HwRxBandSetRxBand` |
| `0x0ebc` | `0x0ebc` | RW | 2,4 | `HwRxBandRegTest`, `HwRxBandSetRxBand` |
| `0x0ebe` | `0x0ebc` | W | 2 | `HwRxBandSetRxBand` |
| `0x0ec4` | `0x0ec4` | RW | 4 | `HwRxBandRegTest` |
| `0x0ec6` | `0x0ec4` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ec8` | `0x0ec8` | RW | 4 | `HwRxBandRegTest` |
| `0x0eca` | `0x0ec8` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ecc` | `0x0ecc` | RW | 4 | `HwRxBandRegTest` |
| `0x0ece` | `0x0ecc` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ed0` | `0x0ed0` | RW | 4 | `HwRxBandRegTest` |
| `0x0ed2` | `0x0ed0` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ed4` | `0x0ed4` | RW | 4 | `HwRxBandRegTest` |
| `0x0ed6` | `0x0ed4` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ed8` | `0x0ed8` | RW | 4 | `HwRxBandRegTest` |
| `0x0eda` | `0x0ed8` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0edc` | `0x0edc` | RW | 4 | `HwRxBandRegTest` |
| `0x0ede` | `0x0edc` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ee0` | `0x0ee0` | RW | 4 | `HwRxBandRegTest` |
| `0x0ee2` | `0x0ee0` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ee4` | `0x0ee4` | RW | 4 | `HwRxBandRegTest` |
| `0x0ee6` | `0x0ee4` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ee8` | `0x0ee8` | RW | 4 | `HwRxBandRegTest` |
| `0x0eea` | `0x0ee8` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0eec` | `0x0eec` | RW | 4 | `HwRxBandRegTest` |
| `0x0eee` | `0x0eec` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ef0` | `0x0ef0` | RW | 4 | `HwRxBandRegTest` |
| `0x0ef2` | `0x0ef0` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ef4` | `0x0ef4` | RW | 4 | `HwRxBandRegTest` |
| `0x0ef6` | `0x0ef4` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0ef8` | `0x0ef8` | RW | 4 | `HwRxBandRegTest` |
| `0x0efa` | `0x0ef8` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |
| `0x0efc` | `0x0efc` | RW | 4 | `HwRxBandRegTest` |
| `0x0efe` | `0x0efc` | W | 2 | `HwRxBandSetRxBandTotalToneNum` |

## Blok: `DeFrame`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x017c` | `0x017c` | R | 1 | `HwDeFrameGetEocFifoData` |
| `0x017e` | `0x017c` | R | 1 | `HwDeFrameGetOamFifoData` |
| `0x0200` | `0x0200` | RW | 1,4 | `HwDeFrameRegTest`, `HwDeFrameRxProgWrite` |
| `0x0201` | `0x0200` | W | 1 | `HwDeFrameRxProgWrite` |
| `0x0202` | `0x0200` | W | 1 | `HwDeFrameRxProgWrite` |
| `0x0203` | `0x0200` | W | 1 | `HwDeFrameRxProgWrite` |
| `0x0207` | `0x0204` | W | 1 | `HwDeFrameSetSraMSGlp` |
| `0x0208` | `0x0208` | RW | 4 | `HwDeFrameRegTest` |
| `0x020b` | `0x0208` | W | 1 | `HwDeFrameRxProgWrite` |
| `0x020c` | `0x020c` | RW | 1,4 | `HwDeFrameProfileCounterC1234`, `HwDeFrameProfileCounterC4`, `HwDeFrameRegTest` |
| `0x020d` | `0x020c` | W | 1 | `HwDeFrameProfileCounterC1234`, `HwDeFrameProfileCounterC3`, `HwDeFrameRegTest` |
| `0x020e` | `0x020c` | W | 1 | `HwDeFrameProfileCounterC1234`, `HwDeFrameProfileCounterC2`, `HwDeFrameRegTest` |
| `0x020f` | `0x020c` | W | 1 | `HwDeFrameProfileCounterC1234`, `HwDeFrameRegTest` |
| `0x0210` | `0x0210` | RW | 4 | `HwDeFrameRegTest` |
| `0x0212` | `0x0210` | W | 2 | `HwDeFrameProfileCounterC5` |
| `0x0214` | `0x0214` | RW | 2,4 | `HwDeFrameProfileCounterC67`, `HwDeFrameRegTest` |
| `0x0216` | `0x0214` | W | 2 | `HwDeFrameProfileCounterC67` |
| `0x021a` | `0x0218` | R | 1 | `HwDeframeOlrStatus` |
| `0x021b` | `0x0218` | R | 1 | `HwDeframeOlrStatus` |
| `0x021c` | `0x021c` | RW | 4 | `HwDeFrameRegTest` |
| `0x021d` | `0x021c` | W | 1 | `HwDeFrameHeadCfg` |
| `0x021e` | `0x021c` | W | 1 | `HwDeFrameHeadCfg` |
| `0x021f` | `0x021c` | W | 1 | `HwDeFrameHeadCfg` |
| `0x0220` | `0x0220` | W | 1 | `HwDeFrameTailCfg` |
| `0x0221` | `0x0220` | W | 1 | `HwDeFrameTailCfg` |
| `0x0222` | `0x0220` | W | 1 | `HwDeFrameTailCfg` |
| `0x0223` | `0x0220` | W | 1 | `HwDeFrameTailCfg` |
| `0x0226` | `0x0224` | W | 1 | `HwDeFrameHeadCfg` |
| `0x0227` | `0x0224` | W | 1 | `HwDeFrameHeadCfg` |
| `0x0228` | `0x0228` | RW | 4 | `HwDeFrameRegTest` |
| `0x0229` | `0x0228` | W | 1 | `HwDeFrameHeadCfg` |
| `0x022a` | `0x0228` | W | 1 | `HwDeFrameHeadCfg` |
| `0x022b` | `0x0228` | W | 1 | `HwDeFrameHeadCfg` |
| `0x022c` | `0x022c` | W | 1 | `HwDeFrameTailCfg` |
| `0x022d` | `0x022c` | W | 1 | `HwDeFrameTailCfg` |
| `0x022e` | `0x022c` | W | 1 | `HwDeFrameTailCfg` |
| `0x022f` | `0x022c` | W | 1 | `HwDeFrameTailCfg` |
| `0x0232` | `0x0230` | W | 1 | `HwDeFrameHeadCfg` |
| `0x0233` | `0x0230` | W | 1 | `HwDeFrameHeadCfg` |
| `0x0234` | `0x0234` | RW | 2,4 | `HwDeFrameBearerCfg`, `HwDeFrameRegTest` |
| `0x0236` | `0x0234` | W | 2 | `HwDeFrameBearerCfg`, `HwDeFrameRegTest` |
| `0x0238` | `0x0238` | RW | 4 | `HwDeFrameRegTest` |
| `0x0239` | `0x0238` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x023a` | `0x0238` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x023b` | `0x0238` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x023d` | `0x023c` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x023e` | `0x023c` | W | 1 | `HwDeFrameScramblerReset` |
| `0x023f` | `0x023c` | W | 1 | `HwDeFrameScramblerReset` |
| `0x0240` | `0x0240` | RW | 4 | `HwDeFrameRegTest` |
| `0x0241` | `0x0240` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x0242` | `0x0240` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x0243` | `0x0240` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x0245` | `0x0244` | W | 1 | `HwDeFrameSetT_F_M` |
| `0x0246` | `0x0244` | W | 1 | `HwDeFrameScramblerReset` |
| `0x0247` | `0x0244` | W | 1 | `HwDeFrameScramblerReset` |
| `0x0248` | `0x0248` | R | 4 | `HwDeFrameRegTest`, `HwDeFramerGetRxIB` |
| `0x024c` | `0x024c` | RW | 4 | `HwDeFrameRegTest` |
| `0x024d` | `0x024c` | W | 1 | `HwDeFrameAocCfg` |
| `0x024e` | `0x024c` | W | 1 | `HwDeFrameAocCfg` |
| `0x024f` | `0x024c` | W | 1 | `HwDeFrameAocCfg` |
| `0x0250` | `0x0250` | R | 4 | `HwDeFrameGetCnt`, `HwDeFrameRegTest` |
| `0x0254` | `0x0254` | R | 4 | `HwDeFrameGetCnt2`, `HwDeFrameRegTest` |
| `0x0258` | `0x0258` | R | 4 | `HwDeFrameGetCnt2`, `HwDeFrameRegTest` |
| `0x025c` | `0x025c` | R | 4 | `HwDeFrameRegTest` |
| `0x025e` | `0x025c` | W | 2 | `HwDeFrameRegTest`, `HwDeFrameSetDTUPayloadNum` |
| `0x0260` | `0x0260` | R | 4 | `HwDeFrameGetErrFreeCnt` |
| `0x0264` | `0x0264` | R | 4 | `HwDeFrameGinpType1GetCrcCnt` |
| `0x0268` | `0x0268` | R | 4 | `HwDeFrameGetCnt` |
| `0x026c` | `0x026c` | R | 4 | `HwDeFrameGetCnt` |
| `0x0270` | `0x0270` | W | 1 | `HwDeFrameRxSyncByteInverse` |
| `0x0271` | `0x0270` | W | 1 | `HwDeFrameRxOamFifoInsertRxSF` |
| `0x0272` | `0x0270` | W | 2 | `HwDeFrameSetRxOamFifoFullIsrThresh` |

## Blok: `Diag`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0c00` | `0x0c00` | W | 1 | `HwDiagRxBitSwapEn`, `HwDiagRxBitSwapL2ExitEn` |
| `0x0c01` | `0x0c00` | W | 1 | `HwDiagRxBitSwapEn`, `HwDiagRxBitSwapL2ExitEn`, `HwDiagRxSosEn` |
| `0x0c02` | `0x0c00` | W | 1 | `HwDiagCSegRxShowtime`, `HwDiagSetSyncDetNum` |
| `0x0c03` | `0x0c00` | W | 1 | `HwDiagDpsk` |
| `0x0c04` | `0x0c04` | RW | 1 | `HwDiagRxSosEn`, `HwDiagRxSosOk` |
| `0x0c05` | `0x0c04` | RW | 1 | `HwDiagRxBitSwapDis`, `HwDiagRxBitSwapEn`, `HwDiagRxBitSwapL2ExitEn`, `HwDiagRxBitSwapOk` |
| `0x0c06` | `0x0c04` | RW | 1 | `HwDiagRxBitSwapL2ExitEn`, `HwDiagRxL2ExitOk` |
| `0x0c07` | `0x0c04` | RW | 1 | `HwDiagCSegRxShowtime`, `HwDiagCSynchroRxShowtime`, `HwDiagGetRxShowtime` |
| `0x0c0a` | `0x0c08` | W | 1 | `HwDiagSetIntPeriodSF` |
| `0x0c0b` | `0x0c08` | W | 1 | `HwDiagSetIntPeriod` |
| `0x0c0c` | `0x0c0c` | RW | 1 | `HwDiagFouthChangeCe`, `HwDiagGetFouthChangeCeState` |
| `0x0c0d` | `0x0c0c` | RW | 1 | `HwDiagGetThirdChangeCeState`, `HwDiagThirdChangeCe` |
| `0x0c0e` | `0x0c0c` | RW | 1 | `HwDiagGetSecondChangeCeState`, `HwDiagSecondChangeCe` |
| `0x0c0f` | `0x0c0c` | RW | 1 | `HwDiagFirstChangeCe`, `HwDiagGetFirstChangeCeState` |
| `0x0c10` | `0x0c10` | W | 2 | `HwDiagSecondChangeCe` |
| `0x0c12` | `0x0c10` | W | 2 | `HwDiagFirstChangeCe` |
| `0x0c14` | `0x0c14` | W | 2 | `HwDiagFouthChangeCe` |
| `0x0c16` | `0x0c14` | W | 2 | `HwDiagThirdChangeCe` |
| `0x0c18` | `0x0c18` | R | 4 | `HwDiagGetSigDetectData` |
| `0x0c19` | `0x0c18` | R | 1 | `HwDiagGetSTindication` |
| `0x0c1a` | `0x0c18` | R | 1 | `HwDiagGetSegSynchroSymbNum` |
| `0x0c1b` | `0x0c18` | R | 1 | `HwDiagReadDpsk` |
| `0x0c1c` | `0x0c1c` | R | 4 | `HwDiagGetFFTInterOverflow`, `HwDiagGetIFFTInterOverflow`, `HwDiagGet_FFT_IFFT_Overflow` |
| `0x0c20` | `0x0c20` | R | 4 | `HwDiagGetRxMsgData`, `HwDiagGetRxMsgDataVariable` |
| `0x0c24` | `0x0c24` | R | 4 | `HwDiagGetRxMsgData`, `HwDiagGetRxMsgDataVariable` |
| `0x0c29` | `0x0c28` | RW | 1 | `HwDiagGetRvbMatchType`, `HwDiagSetRvbMatchType` |
| `0x0c2a` | `0x0c28` | W | 2 | `HwDiagSetErrThresh` |
| `0x0c2e` | `0x0c2c` | R | 2 | `HwDiagGetErrThresh` |
| `0x0c30` | `0x0c30` | R | 4 | `HwDiagGetRvbSynchroDetData`, `HwDiagGetRvbSynchroDetData32` |
| `0x0c34` | `0x0c34` | R | 4 | `HwDiagGetRxSymbolCnt` |
| `0x0c36` | `0x0c34` | R | 2 | `HwDiagGetRxSymbolCntOnly` |
| `0x0c38` | `0x0c38` | W | 1 | `HwDiagSetAvgFactorSel` |
| `0x0c39` | `0x0c38` | RW | 1 | `HwDiagGetDiagMode`, `HwDiagSetDiagMode` |
| `0x0c3a` | `0x0c38` | W | 2 | `HwDiagReadDiagRam`, `HwDiagSetCtrlAddr` |
| `0x0c3c` | `0x0c3c` | R | 4 | `HwDiagReadDiagRam` |
| `0x0c40` | `0x0c40` | W | 1 | `HwDiagSetAvgWatchPwrEn` |
| `0x0c42` | `0x0c40` | W | 1 | `HwDiagSetErrpDataFormat` |
| `0x0c43` | `0x0c40` | RW | 1 | `HwDiagGetSyncErrPwr`, `HwDiagSetSyncErrPwr` |
| `0x0c45` | `0x0c44` | W | 1 | `HwDiagSetNewErrpCoeff` |
| `0x0c46` | `0x0c44` | W | 1 | `HwDiagSetNewErrpScale` |
| `0x0c47` | `0x0c44` | W | 1 | `HwDiagSetNewErrpEn` |
| `0x0c48` | `0x0c48` | W | 2 | `HwDiagB43ToneIndexCfg` |
| `0x0c4a` | `0x0c48` | W | 2 | `HwDiagB43ToneIndexCfg` |
| `0x0c4e` | `0x0c4c` | W | 2 | `HwDiagB43ToneIndexCfg` |
| `0x0c50` | `0x0c50` | W | 2 | `HwDiagA43ToneIndexCfg` |
| `0x0c52` | `0x0c50` | W | 2 | `HwDiagA43ToneIndexCfg` |
| `0x0c58` | `0x0c58` | W | 2 | `HwDiagSetINSErrpThresh`, `HwDiagSetINSINPThresh` |
| `0x0c5a` | `0x0c58` | W | 2 | `HwDiagSetINSErrpThresh`, `HwDiagSetINSINPThresh` |
| `0x0c5e` | `0x0c5c` | W | 2 | `HwDiagSetINSErrpThresh3` |
| `0x0c62` | `0x0c60` | W | 1 | `HwDiagSetINSAvgErrpThresh` |
| `0x0c63` | `0x0c60` | W | 1 | `HwDiagSetINSAvgErrpEn` |
| `0x0c66` | `0x0c64` | W | 2 | `HwDiagSetINSINPThresh`, `HwDiagSetINSToneThresh` |
| `0x0c68` | `0x0c68` | W | 2 | `HwDiagSetPreINSToneThresh` |
| `0x0c6a` | `0x0c68` | W | 2 | `HwDiagSetPreINSToneThresh` |
| `0x0c6c` | `0x0c6c` | R | 4 | `HwDiagReadINSDetectData` |
| `0x0c74` | `0x0c74` | R | 4 | `HwDiagReadINSStoreData` |
| `0x0c78` | `0x0c78` | R | 4 | `HwDiagReadAvgWatchPwr` |
| `0x0c7e` | `0x0c7c` | W | 1 | `HwDiagSetAutoBSwapTh` |
| `0x0c7f` | `0x0c7c` | R | 1 | `HwDiagGetBsTone1Flag` |
| `0x0c80` | `0x0c80` | R | 4 | `HwDiagReadBsTone1Idx` |
| `0x0c84` | `0x0c84` | R | 4 | `HwDiagReadBswapErrp` |
| `0x0c88` | `0x0c88` | R | 4 | `HwDiagReadBswapErrp` |
| `0x0c8c` | `0x0c8c` | R | 4 | `HwDiagReadBsTone2Idx` |
| `0x0c90` | `0x0c90` | R | 4 | `HwDiagReadBswapErrp` |
| `0x0c94` | `0x0c94` | R | 4 | `HwDiagReadBswapErrp` |
| `0x0c98` | `0x0c98` | W | 1 | `HwDiagSetLeFlagUpdEn` |
| `0x0c99` | `0x0c98` | W | 1 | `HwDiagSetErrpAvgEn` |
| `0x0c9a` | `0x0c98` | W | 1 | `HwDiagSetFEQUpdateSyncEn` |
| `0x0c9b` | `0x0c98` | W | 1 | `HwDiagSetFEQUpdateDataEn` |
| `0x0c9d` | `0x0c9c` | W | 1 | `HwDiagSetINSHoldAvgErrpEn` |
| `0x0c9e` | `0x0c9c` | W | 1 | `HwDiagSetINSHoldPllEn` |
| `0x0c9f` | `0x0c9c` | W | 1 | `HwDiagSetINSHoldFeqEn` |
| `0x0ca0` | `0x0ca0` | W | 2 | `HwDiagSetFEQUpdThres`, `HwDiagSetINSINPThresh` |
| `0x0ca2` | `0x0ca0` | W | 2 | `HwDiagSetFEQUpdThres`, `HwDiagSetINSINPThresh` |
| `0x0ca4` | `0x0ca4` | W | 4 | `HwDiagSetFEQUpdPltThres` |
| `0x0ca8` | `0x0ca8` | W | 2 | `HwDiagSetAutoUpdErrpThresh3` |
| `0x0caa` | `0x0ca8` | W | 2 | `HwDiagSetAutoUpdErrpThresh3` |
| `0x0cac` | `0x0cac` | W | 2 | `HwDiagSetAutoUpdErrpThresh4` |
| `0x0cae` | `0x0cac` | W | 2 | `HwDiagSetAutoUpdErrpThresh4` |
| `0x0cb0` | `0x0cb0` | W | 2 | `HwDiagSetAvgErrpThresh` |
| `0x0cb2` | `0x0cb0` | W | 2 | `HwDiagSetAvgErrpThresh` |
| `0x0cb4` | `0x0cb4` | W | 4 | `HwDiagSetAvgErrpThreshPlt` |
| `0x0cb9` | `0x0cb8` | W | 1 | `HwDiagSetSymgenAutoBreak` |
| `0x0cba` | `0x0cb8` | W | 1 | `HwDiagSetSymgenAutoBreak` |
| `0x0cbb` | `0x0cb8` | W | 1 | `HwDiagSetSymgenAutoBreak` |
| `0x0cbc` | `0x0cbc` | W | 1 | `HwDiagSetGvtSyncReDetect` |
| `0x0cbd` | `0x0cbc` | RW | 1 | `HwDiagGetGvtSyncThresh`, `HwDiagSetGvtSyncThresh` |
| `0x0cbe` | `0x0cbc` | RW | 1 | `HwDiagGetErrRptFextNum`, `HwDiagSetErrRptFextNum` |
| `0x0cbf` | `0x0cbc` | W | 1 | `HwDiagSetGvtSyncDetect` |
| `0x0cc0` | `0x0cc0` | W | 1 | `HwDiagSetGvtSynchroDetect` |
| `0x0cc1` | `0x0cc0` | RW | 1 | `HwDiagGetGvtErrVectorResolution`, `HwDiagSetGvtErrVectorResolution` |
| `0x0cc2` | `0x0cc0` | W | 1 | `HwDiagSetGvtTxBreak` |
| `0x0cc3` | `0x0cc0` | RW | 1 | `HwDiagGetGvtSyncOffset`, `HwDiagSetGvtSyncOffset` |
| `0x0cc7` | `0x0cc4` | R | 1 | `HwDiagGetGvtSynchroDetect` |
| `0x0cc8` | `0x0cc8` | W | 2 | `HwDiagSetGvtPilotSeqLength` |
| `0x0cca` | `0x0cc8` | R | 2 | `HwDiagGetGvtPilotSeq` |
| `0x0cce` | `0x0ccc` | R | 2 | `HwDiagGetGvtPilotSeqDbg` |
| `0x0cd0` | `0x0cd0` | R | 2 | `HwDiagGetGvtSymCnt` |
| `0x0cd3` | `0x0cd0` | RW | 1 | `HwDiagGetGvtPilotSeqFound`, `HwDiagGetGvtSyncFound`, `HwDiagSetGvtPilotSeqDetectDbg` |
| `0x0cd4` | `0x0cd4` | RW | 2 | `HwDiagGetGvtSscN`, `HwDiagSetGvtSscN` |
| `0x0cd6` | `0x0cd4` | R | 2 | `HwDiagGetGvtDsSsc` |
| `0x0cd8` | `0x0cd8` | RW | 1 | `HwDiagGetGvtRxShowtimeEn`, `HwDiagSetGvtRxShowtimeEn` |
| `0x0cd9` | `0x0cd8` | RW | 1 | `HwDiagGetGvtOpSynchro3Rst`, `HwDiagSetGvtOpSynchro3Rst` |
| `0x0cda` | `0x0cd8` | RW | 2 | `HwDiagGetGvtStStartSsc`, `HwDiagSetGvtStStartSsc` |
| `0x0ce8` | `0x0ce8` | R | 4 | `HwDiagGetRxPHYROLRPadSymbCnt` |
| `0x0cea` | `0x0ce8` | W | 1 | `HwDiagSetRxPHYROLRPadDis`, `HwDiagSetRxPHYROLRPadSymbCnt` |
| `0x0ceb` | `0x0ce8` | W | 1 | `HwDiagSetRxPHYROLRPadSymbCnt` |
| `0x0cef` | `0x0cec` | RW | 1 | `HwDiagGetGvtUsPilotInv`, `HwDiagSetGvtUsPilotInv` |
| `0x0cf2` | `0x0cf0` | RW | 2 | `HwDiagGetGvtSyncSymNum`, `HwDiagSetGvtSyncSymNum` |

## Blok: `EC`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0b00` | `0x0b00` | RW | 1,4 | `HwEcGetEcCfgReg`, `HwEcRegReset`, `HwEcRegTest`, `HwEcSetStepSize` |
| `0x0b01` | `0x0b00` | W | 1 | `HwEcFrecUwGain`, `HwEcRegTest` |
| `0x0b02` | `0x0b00` | RW | 1 | `HwEcFrec64Tone`, `HwEcGetFrecU64Status`, `HwEcRegReset`, `HwEcRegTest` |
| `0x0b03` | `0x0b00` | RW | 1 | `HwEcFrec`, `HwEcGetFrecStatus`, `HwEcRegTest` |
| `0x0b04` | `0x0b04` | RW | 1,4 | `HwEcCes`, `HwEcGetEcCfgReg`, `HwEcRegReset`, `HwEcRegTest` |
| `0x0b05` | `0x0b04` | W | 1 | `HwEcRegTest`, `HwEcWReset` |
| `0x0b06` | `0x0b04` | W | 1 | `HwEcCoeffUpdate`, `HwEcRegTest` |
| `0x0b07` | `0x0b04` | W | 1 | `HwEcRegTest`, `HwEcSetUpdateDuration` |
| `0x0b08` | `0x0b08` | RW | 1,4 | `HwEcCesFiltering`, `HwEcGetEcCfgReg`, `HwEcRegReset`, `HwEcRegTest` |
| `0x0b09` | `0x0b08` | W | 1 | `HwEcFrecFiltering`, `HwEcRegTest` |
| `0x0b0a` | `0x0b08` | W | 1 | `HwEcFrecNscReplace`, `HwEcRegTest` |
| `0x0b0b` | `0x0b08` | W | 1 | `HwEcFrecDcReplace`, `HwEcRegTest` |
| `0x0b0c` | `0x0b0c` | RW | 4 | `HwEcGetEcCfgReg`, `HwEcRegReset`, `HwEcRegTest` |
| `0x0b0f` | `0x0b0c` | W | 1 | `HwEcRegTest`, `HwEcSetBoundary` |
| `0x0b10` | `0x0b10` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b14` | `0x0b14` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b18` | `0x0b18` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b1c` | `0x0b1c` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b20` | `0x0b20` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b24` | `0x0b24` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b28` | `0x0b28` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b2c` | `0x0b2c` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b30` | `0x0b30` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b34` | `0x0b34` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b38` | `0x0b38` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b3c` | `0x0b3c` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b40` | `0x0b40` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b44` | `0x0b44` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b48` | `0x0b48` | RW | 4 | `HwEcBypassFeqSetCfg`, `HwEcGetBypassFeqSetCfg`, `HwEcRegTest` |
| `0x0b58` | `0x0b58` | RW | 2,4 | `HwEcRegReset`, `HwEcRegTest`, `HwEcSetEcirValidRange` |
| `0x0b5a` | `0x0b58` | W | 2 | `HwEcRegTest`, `HwEcSetEcirValidRange` |
| `0x0b5c` | `0x0b5c` | RW | 4 | `HwEcRegReset`, `HwEcRegTest` |
| `0x0b5d` | `0x0b5c` | W | 1 | `HwEcEcirGain`, `HwEcRegTest` |
| `0x0b5e` | `0x0b5c` | W | 1 | `HwEcIfftDinShift`, `HwEcRegTest` |
| `0x0b5f` | `0x0b5c` | W | 1 | `HwEcEcirShorten`, `HwEcRegTest` |
| `0x0b60` | `0x0b60` | RW | 4 | `HwEcRegTest` |
| `0x0b62` | `0x0b60` | W | 1 | `HwEcReadEcir`, `HwEcWriteEcirZeroTap` |
| `0x0b63` | `0x0b60` | W | 1 | `HwEcReadEcir`, `HwEcWriteEcirZeroTap` |
| `0x0b64` | `0x0b64` | R | 4 | `HwEcReadEcir` |
| `0x0b68` | `0x0b68` | RW | 4 | `HwEcRegTest` |
| `0x0b6c` | `0x0b6c` | RW | 4 | `HwEcRegTest`, `HwEcWriteEcirZeroTap` |
| `0x0b70` | `0x0b70` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b74` | `0x0b74` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b78` | `0x0b78` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b7c` | `0x0b7c` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b80` | `0x0b80` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b84` | `0x0b84` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b88` | `0x0b88` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b8c` | `0x0b8c` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b90` | `0x0b90` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b94` | `0x0b94` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b98` | `0x0b98` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0b9c` | `0x0b9c` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0ba0` | `0x0ba0` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0ba4` | `0x0ba4` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0ba8` | `0x0ba8` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0bac` | `0x0bac` | RW | 4 | `HwEcFrecUpdateSetCfg`, `HwEcRegTest` |
| `0x0bb0` | `0x0bb0` | RW | 4 | `HwEcRegTest`, `HwEcSetFrecDcValue` |
| `0x0bb4` | `0x0bb4` | RW | 2,4 | `HwEcFrecCutoffTone`, `HwEcRegTest` |
| `0x0bb6` | `0x0bb4` | W | 2 | `HwEcRegTest`, `HwEcSetFrecCutoffToneIndex` |

## Blok: `Feq`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0a00` | `0x0a00` | W | 4 | `HwFeqCtrlClr`, `HwFeqReset` |
| `0x0a01` | `0x0a00` | W | 1 | `HwFeqAutoTrnPatGen` |
| `0x0a02` | `0x0a00` | W | 1 | `HwFeqCycleTrn` |
| `0x0a03` | `0x0a00` | W | 1 | `HwFeqBypass` |
| `0x0a04` | `0x0a04` | RW | 4 | `HwFeqCtrlClr`, `HwFeqRegTest`, `HwFeqReset` |
| `0x0a05` | `0x0a04` | W | 1 | `HwFeqInitFeqCoeffStepSizeRam`, `HwFeqRegTest` |
| `0x0a06` | `0x0a04` | W | 1 | `HwFeqRegTest`, `HwFeqUCalc` |
| `0x0a07` | `0x0a04` | W | 1 | `HwFeqRegTest`, `HwFeqUCalc` |
| `0x0a08` | `0x0a08` | RW | 1,4 | `HwFeqCtrlClr`, `HwFeqFreeRunPatternRepeat`, `HwFeqRegTest`, `HwFeqReset` |
| `0x0a09` | `0x0a08` | W | 1 | `HwFeqRegTest`, `HwFeqSetStdPilotPat` |
| `0x0a0a` | `0x0a08` | W | 1 | `HwFeqBitReverse`, `HwFeqRegTest` |
| `0x0a0b` | `0x0a08` | RW | 1 | `HwFeqGetTrainPatType`, `HwFeqRegTest`, `HwFeqTrnPatGen` |
| `0x0a0c` | `0x0a0c` | RW | 1,4 | `HwFeqCtrlClr`, `HwFeqGetStDataOpMode`, `HwFeqRegTest`, `HwFeqReset` (+1) |
| `0x0a0d` | `0x0a0c` | RW | 1 | `HwFeqGetStPilotOpMode`, `HwFeqRegTest`, `HwFeqSetOpMode` |
| `0x0a0e` | `0x0a0c` | RW | 1 | `HwFeqGetItDataOpMode`, `HwFeqRegTest`, `HwFeqSetOpMode` |
| `0x0a0f` | `0x0a0c` | RW | 1 | `HwFeqGetItPilotOpMode`, `HwFeqRegTest`, `HwFeqSetOpMode` |
| `0x0a10` | `0x0a10` | RW | 1,4 | `HwFeqCtrlClr`, `HwFeqGetCycleOpMode`, `HwFeqReset` |
| `0x0a11` | `0x0a10` | R | 1 | `HwFeqGetCycleOpMode` |
| `0x0a12` | `0x0a10` | R | 1 | `HwFeqGetCycleOpMode` |
| `0x0a13` | `0x0a10` | R | 1 | `HwFeqGetCycleOpMode` |
| `0x0a14` | `0x0a14` | RW | 2,4 | `HwFeqRegTest`, `HwFeqTrnCycleCnt` |
| `0x0a16` | `0x0a14` | W | 2 | `HwFeqRegTest`, `HwFeqTrnCycleCnt` |
| `0x0a18` | `0x0a18` | RW | 4 | `HwFeqRegTest`, `HwFeqSetTrnPatData` |
| `0x0a1e` | `0x0a1c` | RW | 1 | `HwFeqRegTest`, `HwFeqSetGvtSyncDetect` |
| `0x0a1f` | `0x0a1c` | W | 1 | `HwFeqRegTest`, `HwFeqSetGvtItOpMode` |
| `0x0a20` | `0x0a20` | RW | 1,4 | `HwFeqImageUpdate`, `HwFeqRegTest` |
| `0x0a21` | `0x0a20` | W | 1 | `HwFeqPilotReTrain`, `HwFeqRegTest` |
| `0x0a22` | `0x0a20` | W | 1 | `HwFeqPilotReTrain`, `HwFeqRegTest` |
| `0x0a23` | `0x0a20` | W | 1 | `HwFeqPilotReTrain`, `HwFeqRegTest` |
| `0x0a24` | `0x0a24` | RW | 2,4 | `HwFeqRegTest`, `HwFeqSetDesiredValue` |
| `0x0a26` | `0x0a24` | W | 2 | `HwFeqRegTest`, `HwFeqSetDesiredValue` |
| `0x0a28` | `0x0a28` | R | 4 | `HwFeqRegTest` |
| `0x0a29` | `0x0a28` | W | 1 | `HwFeqRegTest`, `HwFeqSetPilotNum` |
| `0x0a2a` | `0x0a28` | W | 1 | `HwFeqPllActBypassSync`, `HwFeqRegTest` |
| `0x0a2b` | `0x0a28` | W | 1 | `HwFeqPllActFeqFilt`, `HwFeqRegTest` |
| `0x0a2c` | `0x0a2c` | RW | 2,4 | `HwFeqRegTest`, `HwFeqSetPilot2Index` |
| `0x0a2e` | `0x0a2c` | W | 2 | `HwFeqRegTest`, `HwFeqSetPilot1Index` |
| `0x0a30` | `0x0a30` | RW | 2,4 | `HwFeqRegTest`, `HwFeqSetPilot4Index` |
| `0x0a32` | `0x0a30` | W | 2 | `HwFeqRegTest`, `HwFeqSetPilot3Index` |
| `0x0a34` | `0x0a34` | R | 4 | `HwFeqRegTest` |
| `0x0a35` | `0x0a34` | W | 1 | `HwFeqRegTest`, `HwFeqReset`, `HwFeqSetStepSize` |
| `0x0a36` | `0x0a34` | W | 1 | `HwFeqRegTest`, `HwFeqReset`, `HwFeqSetStepSize` |
| `0x0a37` | `0x0a34` | W | 1 | `HwFeqRegTest`, `HwFeqReset`, `HwFeqSetUThreshold` |
| `0x0a3a` | `0x0a38` | RW | 2 | `HwFeqRegTest`, `HwFeqSetGSync` |
| `0x0a3c` | `0x0a3c` | R | 4 | `HwFeqRegTest` |
| `0x0a3d` | `0x0a3c` | W | 1 | `HwFeqRegTest`, `HwFeqWatchToneCtrl1` |
| `0x0a3e` | `0x0a3c` | W | 2 | `HwFeqRegTest`, `HwFeqWatchToneCtrl1` |
| `0x0a40` | `0x0a40` | R | 4 | `HwFeqRegTest` |
| `0x0a41` | `0x0a40` | W | 1 | `HwFeqRegTest`, `HwFeqWatchToneCtrl2` |
| `0x0a42` | `0x0a40` | W | 2 | `HwFeqRegTest`, `HwFeqWatchToneCtrl2` |
| `0x0a44` | `0x0a44` | R | 4 | `HwFeqRegTest` |
| `0x0a45` | `0x0a44` | W | 1 | `HwFeqRegTest`, `HwFeqWatchToneCtrl3` |
| `0x0a46` | `0x0a44` | W | 2 | `HwFeqRegTest`, `HwFeqWatchToneCtrl3` |
| `0x0a48` | `0x0a48` | R | 4 | `HwFeqRegTest` |
| `0x0a49` | `0x0a48` | W | 1 | `HwFeqRegTest`, `HwFeqWatchToneCtrl4` |
| `0x0a4a` | `0x0a48` | W | 2 | `HwFeqRegTest`, `HwFeqWatchToneCtrl4` |
| `0x0a4c` | `0x0a4c` | R | 4 | `HwFeqGetWatchToneOut` |
| `0x0a50` | `0x0a50` | R | 4 | `HwFeqGetWatchToneOut` |
| `0x0a54` | `0x0a54` | R | 4 | `HwFeqGetWatchToneOut` |
| `0x0a58` | `0x0a58` | R | 4 | `HwFeqGetWatchToneOut` |
| `0x0a5c` | `0x0a5c` | RW | 4 | `HwFeqRegTest`, `HwFeqSetRvbPrbs` |
| `0x0a63` | `0x0a60` | RW | 1 | `HwFeqRegTest`, `HwFeqSetRvbPrbs` |
| `0x0a64` | `0x0a64` | RW | 4 | `HwFeqRegTest`, `HwFeqSetMedPrbs` |
| `0x0a6b` | `0x0a68` | RW | 1 | `HwFeqRegTest`, `HwFeqSetMedPrbs` |
| `0x0a6c` | `0x0a6c` | RW | 4 | `HwFeqRegTest`, `HwFeqSetGenericScramb` |
| `0x0a70` | `0x0a70` | W | 4 | `HwFeqRegTest` |
| `0x0a72` | `0x0a70` | RW | 1 | `HwFeqRegTest` |
| `0x0a73` | `0x0a70` | RW | 1 | `HwFeqReadTrnPatRam`, `HwFeqRegTest` |
| `0x0a74` | `0x0a74` | RW | 4 | `HwFeqReadTrnPatRam`, `HwFeqRegTest` |
| `0x0a78` | `0x0a78` | R | 4 | `HwFeqRegTest` |
| `0x0a79` | `0x0a78` | W | 1 | `HwFeqAutoInitEn` |
| `0x0a7a` | `0x0a78` | W | 1 | `HwFeqRegTest`, `HwFeqRxTblWrite`, `HwFeqTblCheck`, `HwFeqWrRdCurPage` |
| `0x0a7b` | `0x0a78` | W | 1 | `HwFeqRegTest`, `HwFeqRxTblWrite`, `HwFeqTblCheck`, `HwFeqWriteOtherPage` |
| `0x0a80` | `0x0a80` | W | 2 | `HwFeqSetPrmsScalingSync` |
| `0x0a82` | `0x0a80` | W | 2 | `HwFeqSetPrmsScalingInit` |
| `0x0a88` | `0x0a88` | W | 4 | `HwFeqSetCuramCtrl` |
| `0x0a8c` | `0x0a8c` | RW | 4 | `HwFeqReadCuramData0`, `HwFeqWriteCuramData0` |
| `0x0a90` | `0x0a90` | RW | 4 | `HwFeqReadCuramData1`, `HwFeqWriteCuramData1` |

## Blok: `Frame`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0100` | `0x0100` | RW | 1,4 | `HwFrameRegTest`, `HwFrameTxProgWrite` |
| `0x0101` | `0x0100` | W | 1 | `HwFrameTxProgWrite` |
| `0x0102` | `0x0100` | W | 1 | `HwFrameTxProgWrite` |
| `0x0103` | `0x0100` | W | 1 | `HwFrameTxProgWrite` |
| `0x0107` | `0x0104` | W | 1 | `HwFrameSetSraMSGlp` |
| `0x0108` | `0x0108` | RW | 4 | `HwFrameRegTest` |
| `0x010b` | `0x0108` | W | 1 | `HwFrameTxProgWrite` |
| `0x010c` | `0x010c` | RW | 1,4 | `HwFrameProfileSrc`, `HwFrameRegTest` |
| `0x010d` | `0x010c` | W | 1 | `HwFrameProfileSrc`, `HwFrameRegTest` |
| `0x010e` | `0x010c` | W | 1 | `HwFrameProfileSrc`, `HwFrameRegTest` |
| `0x010f` | `0x010c` | W | 1 | `HwFrameProfileSrc`, `HwFrameRegTest` |
| `0x0110` | `0x0110` | RW | 1,4 | `HwFrameProfileCounterC1234`, `HwFrameRegTest`, `HwFrameTxProfileCounterC4` |
| `0x0111` | `0x0110` | W | 1 | `HwFrameProfileCounterC1234`, `HwFrameRegTest`, `HwFrameTxProfileCounterC3` |
| `0x0112` | `0x0110` | W | 1 | `HwFrameProfileCounterC1234`, `HwFrameRegTest`, `HwFrameTxProfileCounterC2` |
| `0x0113` | `0x0110` | W | 1 | `HwFrameProfileCounterC1234`, `HwFrameRegTest` |
| `0x0116` | `0x0114` | W | 2 | `HwFrameProfileCounterC5` |
| `0x011c` | `0x011c` | RW | 2,4 | `HwFrameProfileCounterC67`, `HwFrameRegTest` |
| `0x011e` | `0x011c` | W | 2 | `HwFrameProfileCounterC67`, `HwFrameRegTest` |
| `0x0120` | `0x0120` | RW | 4 | `HwFrameRegTest` |
| `0x0121` | `0x0120` | W | 1 | `HwFrameHeadCfg` |
| `0x0122` | `0x0120` | W | 1 | `HwFrameHeadCfg` |
| `0x0123` | `0x0120` | W | 1 | `HwFrameHeadCfg` |
| `0x0124` | `0x0124` | W | 1 | `HwFrameTailCfg` |
| `0x0125` | `0x0124` | W | 1 | `HwFrameTailCfg` |
| `0x0126` | `0x0124` | W | 1 | `HwFrameTailCfg` |
| `0x0127` | `0x0124` | W | 1 | `HwFrameTailCfg` |
| `0x012a` | `0x0128` | W | 1 | `HwFrameHeadCfg` |
| `0x012b` | `0x0128` | W | 1 | `HwFrameHeadCfg` |
| `0x012c` | `0x012c` | RW | 4 | `HwFrameRegTest` |
| `0x012d` | `0x012c` | W | 1 | `HwFrameHeadCfg` |
| `0x012e` | `0x012c` | W | 1 | `HwFrameHeadCfg` |
| `0x012f` | `0x012c` | W | 1 | `HwFrameHeadCfg` |
| `0x0130` | `0x0130` | W | 1 | `HwFrameTailCfg` |
| `0x0131` | `0x0130` | W | 1 | `HwFrameTailCfg` |
| `0x0132` | `0x0130` | W | 1 | `HwFrameTailCfg` |
| `0x0133` | `0x0130` | W | 1 | `HwFrameTailCfg` |
| `0x0136` | `0x0134` | W | 1 | `HwFrameHeadCfg` |
| `0x0137` | `0x0134` | W | 1 | `HwFrameHeadCfg` |
| `0x0138` | `0x0138` | RW | 2,4 | `HwFrameBearerCfg`, `HwFrameRegTest` |
| `0x013a` | `0x0138` | W | 2 | `HwFrameBearerCfg`, `HwFrameRegTest` |
| `0x013c` | `0x013c` | RW | 4 | `HwFrameRegTest` |
| `0x013d` | `0x013c` | W | 1 | `HwFrameSetT_F_M` |
| `0x013e` | `0x013c` | W | 1 | `HwFrameSetT_F_M` |
| `0x013f` | `0x013c` | W | 1 | `HwFrameSetT_F_M` |
| `0x0141` | `0x0140` | W | 1 | `HwFrameSetT_F_M` |
| `0x0142` | `0x0140` | W | 1 | `HwFrameScramblerReset` |
| `0x0143` | `0x0140` | W | 1 | `HwFrameScramblerReset` |
| `0x0144` | `0x0144` | RW | 4 | `HwFrameRegTest` |
| `0x0145` | `0x0144` | W | 1 | `HwFrameSetT_F_M` |
| `0x0146` | `0x0144` | W | 1 | `HwFrameSetT_F_M` |
| `0x0147` | `0x0144` | W | 1 | `HwFrameSetT_F_M` |
| `0x0149` | `0x0148` | W | 1 | `HwFrameSetT_F_M` |
| `0x014a` | `0x0148` | W | 1 | `HwFrameScramblerReset` |
| `0x014b` | `0x0148` | W | 1 | `HwFrameScramblerReset` |
| `0x014c` | `0x014c` | RW | 1,4 | `HwFrameIBLprInsertion`, `HwFrameRegTest` |
| `0x014d` | `0x014c` | W | 1 | `HwFrameIBLprInsertion` |
| `0x014e` | `0x014c` | W | 1 | `HwFrameSetCrcErr` |
| `0x014f` | `0x014c` | W | 1 | `HwFrameSetCrcErr` |
| `0x0153` | `0x0150` | W | 1 | `HwFrameDisableSyncByte` |
| `0x0154` | `0x0154` | RW | 4 | `HwFrameIBLosInsertion`, `HwFrameIBSefInsertion`, `HwFramerGetTxIB` |
| `0x0158` | `0x0158` | R | 4 | `HwFrameGetMIBCnt`, `HwFrameRegTest` |
| `0x015c` | `0x015c` | R | 4 | `HwFrameRegTest` |
| `0x0162` | `0x0160` | W | 1 | `HwFrameDyingGaspIns` |
| `0x0163` | `0x0160` | W | 1 | `HwFrameDyingGaspIns` |
| `0x0164` | `0x0164` | R | 4 | `HwFrameRegTest` |
| `0x0168` | `0x0168` | RW | 1 | `HwFrameGetAocRepeatCnt`, `HwFrameWriteAocDscPtr` |
| `0x0169` | `0x0168` | RW | 1 | `HwFrameGetPostIdleAocLen`, `HwFrameWriteAocDscPtr` |
| `0x016a` | `0x0168` | RW | 1 | `HwFrameGetPreIdleAocLen`, `HwFrameWriteAocDscPtr` |
| `0x016b` | `0x0168` | RW | 1 | `HwFrameGetAocLen`, `HwFrameWriteAocDscPtr` |
| `0x016f` | `0x016c` | RW | 1 | `HwFrameAocTxEn`, `HwFrameGetAocStartTransmit` |
| `0x0172` | `0x0170` | W | 1 | `HwFrameWriteAocRamPtr` |
| `0x0173` | `0x0170` | W | 1 | `HwFrameWriteAocRamPtr` |
| `0x0177` | `0x0174` | W | 1 | `HwFrameWriteAocRamData` |
| `0x0179` | `0x0178` | R | 1 | `HwFrameGetEocFifoFullSts` |
| `0x017a` | `0x0178` | R | 1 | `HwFrameGetOamFifoEmptyStatus` |
| `0x017b` | `0x0178` | R | 1 | `HwFrameGetFifoFullStatus`, `HwFrameInsertOamFifoData` |
| `0x0192` | `0x0190` | R | 2 | `HwFramerGetTxQamFreeCnt` |
| `0x0198` | `0x0198` | W | 4 | `HwFramerGetTxFttdpCfg` |

## Blok: `Gdma`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0004` | `0x0004` | W | 4 | `HwGdmaSetDA` |
| `0x0008` | `0x0008` | W | 4 | `HwGdmaSetCT0` |
| `0x000c` | `0x000c` | W | 4 | `HwGdmaSetCT1` |
| `0x0204` | `0x0204` | RW | 4 | `HwGdmaGetDoneint`, `HwGdmaSetDoneinit` |
| `0x02a8` | `0x02a8` | R | 4 | `HwGdmaGetFinSts` |

## Blok: `Ifftfft`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0580` | `0x0580` | RW | 1,4 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0581` | `0x0580` | W | 1 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0582` | `0x0580` | W | 1 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0583` | `0x0580` | W | 1 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0584` | `0x0584` | R | 4 | `HwFftRegTest` |
| `0x0585` | `0x0584` | W | 1 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0586` | `0x0584` | W | 1 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0587` | `0x0584` | W | 1 | `HwFFTSetBitSteal`, `HwFftRegTest` |
| `0x0588` | `0x0588` | R | 4 | `HwFFTGetBitSteal` |
| `0x058c` | `0x058c` | R | 4 | `HwFFTGetBitSteal` |
| `0x05c0` | `0x05c0` | RW | 1,4 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c1` | `0x05c0` | W | 1 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c2` | `0x05c0` | W | 1 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c3` | `0x05c0` | W | 1 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c4` | `0x05c4` | R | 4 | `HwIfftRegTest` |
| `0x05c5` | `0x05c4` | W | 1 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c6` | `0x05c4` | W | 1 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c7` | `0x05c4` | W | 1 | `HwIfftBitStealing`, `HwIfftRegTest` |
| `0x05c8` | `0x05c8` | R | 4 | `HwIfftGetBitStealing` |
| `0x05cc` | `0x05cc` | R | 4 | `HwIfftGetBitStealing` |
| `0x05d0` | `0x05d0` | R | 4 | `HwIfftGetCcselect`, `HwIfftRegTest` |
| `0x05d1` | `0x05d0` | W | 1 | `HwIfftCCSel`, `HwIfftRegTest` |
| `0x05d2` | `0x05d0` | W | 1 | `HwIfftCCSel`, `HwIfftRegTest` |
| `0x05d3` | `0x05d0` | W | 1 | `HwIfftCCSel`, `HwIfftRegTest` |
| `0x05d4` | `0x05d4` | R | 4 | `HwIfftRegTest` |
| `0x05d7` | `0x05d4` | W | 1 | `HwIfftDinScale`, `HwIfftRegTest` |
| `0x05d8` | `0x05d8` | R | 4 | `HwIfftRegTest` |
| `0x05dc` | `0x05dc` | R | 4 | `HwIfftGetOutputMaxValue` |

## Blok: `Intl`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0381` | `0x0380` | RW | 1 | `HwIntlChangeDepth`, `HwIntlRegTest` |
| `0x0382` | `0x0380` | RW | 2 | `HwIntlCfg`, `HwIntlRegTest` |
| `0x0384` | `0x0384` | W | 1 | `HwIntlPhyRQBlockILDepth` |
| `0x0385` | `0x0384` | W | 1 | `HwIntlChangeDepth` |
| `0x0386` | `0x0384` | W | 2 | `HwIntlCfg` |
| `0x0388` | `0x0388` | RW | 4 | `HwIntlRegTest` |
| `0x038c` | `0x038c` | R | 4 | `HwIntlRegTest` |
| `0x038f` | `0x038c` | W | 1 | `HwIntlInitEn`, `HwIntlRegTest` |
| `0x0390` | `0x0390` | RW | 4 | `HwIntlRegTest` |
| `0x0398` | `0x0398` | R | 4 | `HwIntlRegTest` |
| `0x0399` | `0x0398` | W | 1 | `HwIntlChangeDEn` |
| `0x039a` | `0x0398` | W | 1 | `HwIntlBlkSizeCfg`, `HwIntlRegTest` |
| `0x039b` | `0x0398` | W | 1 | `HwIntlBlkSizeCfg`, `HwIntlRegTest` |
| `0x039c` | `0x039c` | RW | 4 | `HwIntlOlrSymbNumCfg`, `HwIntlRegTest` |
| `0x03a0` | `0x03a0` | RW | 4 | `HwIntlOlrSymbNumCfg`, `HwIntlRegTest` |
| `0x03a4` | `0x03a4` | RW | 4 | `HwIntlOlrDeltaNumCfg`, `HwIntlRegTest` |
| `0x03a8` | `0x03a8` | RW | 4 | `HwIntlOlrDeltaNumCfg`, `HwIntlRegTest` |
| `0x03ac` | `0x03ac` | R | 4 | `HwIntlRegTest` |
| `0x03af` | `0x03ac` | W | 1 | `HwIntlOlrSfNumCfg`, `HwIntlRegTest` |
| `0x03b0` | `0x03b0` | W | 4 | `HwIntlMemCfg0` |
| `0x03b4` | `0x03b4` | W | 4 | `HwIntlMemCfg1` |
| `0x03b8` | `0x03b8` | W | 4 | `HwIntlMemCfg2` |
| `0x03bc` | `0x03bc` | W | 4 | `HwIntlMemCfg3` |
| `0x03c0` | `0x03c0` | R | 4 | `HwIntlMemGetLErrCnt` |
| `0x0f81` | `0x0f80` | RW | 1 | `HwDeIntlChangeDepth`, `HwDeIntlRegTest` |
| `0x0f82` | `0x0f80` | W | 2 | `HwDeIntlCfg` |
| `0x0f84` | `0x0f84` | W | 1 | `HwDeIntPhyRQBlockILDepth` |
| `0x0f85` | `0x0f84` | W | 1 | `HwDeIntlChangeDepth`, `HwDeIntlRegTest` |
| `0x0f86` | `0x0f84` | W | 2 | `HwDeIntlCfg` |
| `0x0f88` | `0x0f88` | RW | 4 | `HwDeIntlRegTest` |
| `0x0f8b` | `0x0f88` | W | 1 | `HwDeIntlInitEn` |
| `0x0f8c` | `0x0f8c` | RW | 4 | `HwDeIntlRegTest` |
| `0x0f98` | `0x0f98` | R | 4 | `HwDeIntlRegTest` |
| `0x0f99` | `0x0f98` | W | 1 | `HwDeIntlChangeDEn` |
| `0x0f9a` | `0x0f98` | W | 1 | `HwDeIntlBlkSizeCfg`, `HwDeIntlRegTest` |
| `0x0f9b` | `0x0f98` | W | 1 | `HwDeIntlBlkSizeCfg`, `HwDeIntlRegTest` |
| `0x0f9c` | `0x0f9c` | RW | 4 | `HwDeIntlDelayByteCfg`, `HwDeIntlRegTest` |
| `0x0fa0` | `0x0fa0` | RW | 4 | `HwDeIntlDelayByteCfg`, `HwDeIntlRegTest` |
| `0x0fa4` | `0x0fa4` | RW | 4 | `HwDeIntlOlrSymbNumCfg`, `HwDeIntlRegTest` |
| `0x0fa8` | `0x0fa8` | RW | 4 | `HwDeIntlOlrSymbNumCfg`, `HwDeIntlRegTest` |
| `0x0fac` | `0x0fac` | RW | 4 | `HwDeIntlOlrDeltaNumCfg`, `HwDeIntlRegTest` |
| `0x0fb0` | `0x0fb0` | RW | 4 | `HwDeIntlOlrDeltaNumCfg`, `HwDeIntlRegTest` |
| `0x0fb4` | `0x0fb4` | W | 4 | `HwDeIntMemCfg0` |
| `0x0fb8` | `0x0fb8` | W | 4 | `HwDeIntMemCfg1` |
| `0x0fbc` | `0x0fbc` | W | 4 | `HwDeIntMemCfg2` |
| `0x0fc0` | `0x0fc0` | W | 4 | `HwDeIntMemCfg3` |

## Blok: `MirrorFifo`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x1800` | `0x1800` | RW | 1,4 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoGetData`, `HwMirrorFifoGetRegLength` (+1) |
| `0x1801` | `0x1800` | RW | 1 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoGetLogPage`, `HwMirrorFifoSetLogPage` |
| `0x1802` | `0x1800` | W | 1 | `HwMirFIFODmtLogReset`, `HwMirrorFifoSetTrigType` |
| `0x1803` | `0x1800` | W | 1 | `HwMirFIFODmtLogReset`, `HwMirrorFifoCtrl` |
| `0x1805` | `0x1804` | W | 1 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoSetUpMirrEn` |
| `0x1806` | `0x1804` | W | 1 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoSetUpPage` |
| `0x1807` | `0x1804` | W | 1 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoSetDscptrId` |
| `0x1808` | `0x1808` | RW | 2 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoGetUpAddrWdata`, `HwMirrorFifoSetUpAddrWdata` |
| `0x180a` | `0x1808` | W | 1 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoSetUpAddr` |
| `0x180b` | `0x1808` | W | 1 | `HwMirFIFODmtLogPageChange`, `HwMirFIFODmtLogReset`, `HwMirrorFifoSetAddrRW` |
| `0x180e` | `0x180c` | R | 1 | `HwMirrorFifoGetMirrFlag` |
| `0x180f` | `0x180c` | R | 1 | `HwMirrorFifoGetDmtFlag` |
| `0x18fc` | `0x18fc` | R | 1 | `HwMirrorFifoGetPmstLogCnt` |
| `0x18fd` | `0x18fc` | R | 1 | `HwMirrorFifoGetRdLogCnt` |
| `0x18fe` | `0x18fc` | R | 1 | `HwMirrorFifoGetHeadDscptrId` |
| `0x18ff` | `0x18fc` | R | 1 | `HwMirrorFifoGetHeadLength` |

## Blok: `PLL`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0ac0` | `0x0ac0` | W | 1 | `HwPllReset`, `HwPllSetBitMode` |
| `0x0ac1` | `0x0ac0` | W | 1 | `HwPllFORMAT`, `HwPllReset` |
| `0x0ac2` | `0x0ac0` | RW | 1 | `HwPllGetHoldOver`, `HwPllHoldOver`, `HwPllRegTest`, `HwPllReset` |
| `0x0ac3` | `0x0ac0` | W | 1 | `HwPll`, `HwPllReset` |
| `0x0ac6` | `0x0ac4` | RW | 2 | `HwPllGetVcxoInitValue`, `HwPllSetVcxoInitValue` |
| `0x0ac9` | `0x0ac8` | W | 1 | `HwPllAdjustVcxo`, `HwPllRegTest`, `HwPllTestMode` |
| `0x0aca` | `0x0ac8` | W | 1 | `HwPllReset`, `HwPllSetKiKp` |
| `0x0acb` | `0x0ac8` | W | 1 | `HwPllReset`, `HwPllSetKiKp` |
| `0x0acc` | `0x0acc` | R | 4 | `HwPllGetVcxo` |
| `0x0ad0` | `0x0ad0` | RW | 4 | `HwPllAdjustVcxo`, `HwPllGetTestVCXO`, `HwPllRegTest`, `HwPllSetTestVCXO` |
| `0x0ad4` | `0x0ad4` | R | 4 | `HwPllRegTest` |
| `0x0ad6` | `0x0ad4` | R | 2 | `HwPllGetMaxHoldoverCnt` |
| `0x0ad8` | `0x0ad8` | R | 1 | `HwPllFreeRunCnt` |
| `0x0ad9` | `0x0ad8` | W | 1 | `HwPllFreeRunNum` |
| `0x0ada` | `0x0ad8` | W | 1 | `HwPllHoldoverSymThresh` |
| `0x0adb` | `0x0ad8` | W | 1 | `HwPllFreeRunEnable` |
| `0x0adc` | `0x0adc` | W | 2 | `HwPllDeltaVCOThresh` |
| `0x0ade` | `0x0adc` | R | 1 | `HwPllDeltaVCOHoldFlag` |
| `0x0adf` | `0x0adc` | W | 1 | `HwPllDeltaVCOEnable` |

## Blok: `Phyr`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x1100` | `0x1100` | RW | 1,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetTimeStamp` |
| `0x1101` | `0x1100` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetPath` |
| `0x1102` | `0x1100` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetMode` |
| `0x1103` | `0x1100` | W | 1 | `HwTxPhyR`, `HwTxPhyRRegTest` |
| `0x1104` | `0x1104` | RW | 1,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetRrcLen` |
| `0x1105` | `0x1104` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetBlockInterDummy` |
| `0x1106` | `0x1104` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetInterleaveType` |
| `0x1107` | `0x1104` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetFramerType` |
| `0x1108` | `0x1108` | RW | 1,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetTestMode` |
| `0x1109` | `0x1108` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetKeepInSync` |
| `0x110a` | `0x1108` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetRrcErrorCheckBitSwap` |
| `0x110b` | `0x1108` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetRrc24BitType` |
| `0x110c` | `0x110c` | RW | 1,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetLastChanceRetransmissionEn` |
| `0x110d` | `0x110c` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetConuter2` |
| `0x110e` | `0x110c` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetConuter2` |
| `0x110f` | `0x110c` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetTimeStampReserved` |
| `0x1110` | `0x1110` | RW | 2,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetDTUsize` |
| `0x1112` | `0x1110` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetQ` |
| `0x1113` | `0x1110` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetH` |
| `0x1114` | `0x1114` | RW | 1,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetLB` |
| `0x1115` | `0x1114` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetTSConstant` |
| `0x1116` | `0x1114` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetDTUScrambEn` |
| `0x1117` | `0x1114` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetN` |
| `0x1118` | `0x1118` | RW | 1,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetTxRoundTrip` |
| `0x1119` | `0x1118` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetPadVOtectValue` |
| `0x111b` | `0x1118` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetQtx` |
| `0x111f` | `0x111c` | RW | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetRrcCrcParityCheckArray` |
| `0x1122` | `0x1120` | RW | 2 | `HwTxPhyRRegTest`, `HwTxPhyRSetRrcCrcParityCheckArray` |
| `0x1124` | `0x1124` | RW | 2,4 | `HwTxPhyRRegTest`, `HwTxPhyRSetBlockInterleaveDTUsize` |
| `0x1126` | `0x1124` | W | 2 | `HwTxPhyRRegTest`, `HwTxPhyRSetMemStartAddr` |
| `0x1128` | `0x1128` | R | 4 | `HwTxPhyRRegTest` |
| `0x1129` | `0x1128` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetMaxnret` |
| `0x112a` | `0x1128` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetBW` |
| `0x112b` | `0x1128` | W | 1 | `HwTxPhyRRegTest`, `HwTxPhyRSetInvSQ` |
| `0x112c` | `0x112c` | R | 4 | `HwTxPhyRRegTest` |
| `0x1130` | `0x1130` | R | 4 | `HwTxPhyRRegTest` |
| `0x1134` | `0x1134` | R | 4 | `HwTxPhyRGetStateCnt2` |
| `0x1150` | `0x1150` | R | 4 | `HwTxPhyGetLCRTCnt` |
| `0x1180` | `0x1180` | RW | 1,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetInterleaveType` |
| `0x1181` | `0x1180` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetPath` |
| `0x1182` | `0x1180` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetMode` |
| `0x1183` | `0x1180` | W | 1 | `HwRxPhyR`, `HwRxPhyRRegTest` |
| `0x1184` | `0x1184` | RW | 1,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetRrcLen` |
| `0x1185` | `0x1184` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetAutoDetectQtx` |
| `0x1186` | `0x1184` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetTimeStamp` |
| `0x1187` | `0x1184` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetBlockInterDummy` |
| `0x1188` | `0x1188` | RW | 1,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetShowDbgRegType`, `HwRxPhyRShowTimeStamp` |
| `0x1189` | `0x1188` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetRrcErrorCheckBitSwap` |
| `0x118a` | `0x1188` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetLB` |
| `0x118b` | `0x1188` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetRrc24BitType` |
| `0x118c` | `0x118c` | RW | 1,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetDTUDescrambEn` |
| `0x118d` | `0x118c` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetMIBCnt` |
| `0x118e` | `0x118c` | W | 1 | `HwRxPhyRReadMIBCntSelect`, `HwRxPhyRRegTest`, `HwRxPhyRSetMIBCnt` |
| `0x118f` | `0x118c` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRTestMode` |
| `0x1193` | `0x1190` | RW | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetRrcCrcParityCheckArray` |
| `0x1196` | `0x1194` | RW | 2 | `HwRxPhyRRegTest`, `HwRxPhyRSetRrcCrcParityCheckArray` |
| `0x1198` | `0x1198` | RW | 1,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetN` |
| `0x1199` | `0x1198` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetQrx` |
| `0x119a` | `0x1198` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetQ` |
| `0x119b` | `0x1198` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetRSPayloadLen` |
| `0x119c` | `0x119c` | RW | 1,4 | `HwRxPhyRGetAutoDetectedQtx`, `HwRxPhyRRegTest` |
| `0x119d` | `0x119c` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetQtx` |
| `0x119e` | `0x119c` | W | 2 | `HwRxPhyRRegTest`, `HwRxPhyRSetDTUsize` |
| `0x11a0` | `0x11a0` | R | 4 | `HwRxPhyRGetDTUCounter` |
| `0x11a4` | `0x11a4` | R | 4 | `HwRxPhyRRegTest` |
| `0x11a7` | `0x11a4` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetFramerType` |
| `0x11a8` | `0x11a8` | RW | 2,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetRRCNoiseGen` |
| `0x11ab` | `0x11a8` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetRRCNoiseGen` |
| `0x11ac` | `0x11ac` | RW | 1,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetOutletShapMode` |
| `0x11ad` | `0x11ac` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetOutletShapThresh` |
| `0x11ae` | `0x11ac` | R | 1 | `HwRxPhyRGetDtuMemoryFillCnt` |
| `0x11af` | `0x11ac` | W | 1 | `HwRxPhyRRegTest`, `HwRxPhyRSetDtuRescheduleBufferNum` |
| `0x11b0` | `0x11b0` | RW | 2,4 | `HwRxPhyRRegTest`, `HwRxPhyRSetBlockInterleaveDTUsize` |
| `0x11b2` | `0x11b0` | W | 2 | `HwRxPhyRRegTest`, `HwRxPhyRSetMemStartAddr` |
| `0x11b4` | `0x11b4` | R | 4 | `HwRxPhyRGetDBG` |
| `0x11b8` | `0x11b8` | R | 4 | `HwRxPhyRGetWRLog1` |
| `0x11bc` | `0x11bc` | R | 4 | `HwRxPhyRGetWRLog2` |
| `0x11c0` | `0x11c0` | R | 4 | `HwRxPhyRGetRDLog1` |
| `0x11c4` | `0x11c4` | R | 4 | `HwRxPhyRGetRDLog2` |
| `0x11c8` | `0x11c8` | R | 4 | `HwRxPhyRGetMRMRRCLog1` |
| `0x11d0` | `0x11d0` | R | 4 | `HwRxPhyRDTUCrcErrCnt`, `HwRxPhyRRegTest` |
| `0x11d4` | `0x11d4` | R | 4 | `HwRxPhyRDTUErrCnt` |
| `0x11d8` | `0x11d8` | R | 4 | `HwRxPhyRDTUDiscardCnt` |
| `0x11df` | `0x11dc` | W | 1 | `HwRxPhyRSetDelaymaxThresh` |

## Blok: `Qam`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0480` | `0x0480` | R | 4 | `HwDeQamRegTest` |
| `0x0484` | `0x0484` | W | 1 | `HwDeQamSetPlFirst` |
| `0x0485` | `0x0484` | RW | 1 | `HwDeQamRegTest`, `HwDeQamTcm` |
| `0x0486` | `0x0484` | RW | 2 | `HwDeQamRegTest`, `HwDeQamTcm` |
| `0x048a` | `0x0488` | W | 2 | `HwDeQamSetTotalRxToneNum` |
| `0x048c` | `0x048c` | R | 4 | `HwDeQamReadOlrStatus`, `HwDeQamRegTest` |
| `0x049c` | `0x049c` | W | 4 | `HwDeQamRxPhyROLREn` |

## Blok: `RS`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0300` | `0x0300` | R | 4 | `HwRsEncRegTest` |
| `0x0302` | `0x0300` | W | 1 | `HwRSEncCfg`, `HwRsEncRegTest` |
| `0x0303` | `0x0300` | W | 1 | `HwRSEncCfg`, `HwRsEncRegTest` |
| `0x0304` | `0x0304` | R | 4 | `HwRsEncRegTest` |
| `0x0342` | `0x0340` | W | 1 | `HwRSDecCfg`, `HwRsDecRegTest` |
| `0x0343` | `0x0340` | RW | 1 | `HwRSDecCfg`, `HwRsDecRegTest` |
| `0x0346` | `0x0344` | W | 1 | `HwRSDecEraCfg` |
| `0x0347` | `0x0344` | W | 1 | `HwRSDecEraCfg` |
| `0x0348` | `0x0348` | R | 4 | `HwRSDecGetMibCnt`, `HwRsDecRegTest` |
| `0x034c` | `0x034c` | R | 4 | `HwRSDecGetMibCnt`, `HwRsDecRegTest` |
| `0x0350` | `0x0350` | RW | 4 | `HwRsDecRegTest` |
| `0x0354` | `0x0354` | R | 4 | `HwRsDecRegTest` |
| `0x035c` | `0x035c` | R | 4 | `HwRSDecGetMibCnt`, `HwRsDecRegTest` |
| `0x0360` | `0x0360` | R | 4 | `HwRSDecGetMibCnt`, `HwRsDecRegTest` |
| `0x0365` | `0x0364` | W | 1 | `HwRSSetRootNumLimit` |
| `0x0366` | `0x0364` | W | 1 | `HwRSSetRootNumEn` |
| `0x0367` | `0x0364` | W | 1 | `HwRSSetRootNumNofixedcodew` |

## Blok: `RXFLTR`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x08c0` | `0x08c0` | RW | 4 | `HwRxFltrRegTest` |
| `0x08c1` | `0x08c0` | W | 1 | `HwRxFltrSaturation` |
| `0x08c3` | `0x08c0` | W | 1 | `HwRxFltrReset`, `HwRxFltrSyncClrBit` |
| `0x08c4` | `0x08c4` | RW | 4 | `HwRxFltrRegTest` |
| `0x08c6` | `0x08c4` | RW | 2 | `HwRxFltrGetGain`, `HwRxFltrReset`, `HwRxFltrSetGain` |
| `0x08cb` | `0x08c8` | W | 1 | `HwRxFltrReadCoef`, `HwRxFltrWriteCoef` |
| `0x08cc` | `0x08cc` | RW | 4 | `HwRxFltrReadCoef`, `HwRxFltrWriteCoef` |
| `0x08d0` | `0x08d0` | RW | 4 | `HwRxFltrRegTest` |
| `0x08d2` | `0x08d0` | RW | 2 | `HwRxFltrReadAfeDCoffset`, `HwRxFltrSetAfeDCoffset` |
| `0x08d4` | `0x08d4` | R | 4 | `HwRxFltrGetClipCounter`, `HwRxFltrRegTest` |
| `0x08d8` | `0x08d8` | R | 4 | `HwRxFltrGetOvflCounter`, `HwRxFltrRegTest` |

## Blok: `RawDataDump`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0740` | `0x0740` | RW | 1,4 | `HwRawDataRegTest`, `HwRawDataRxFifoClear` |
| `0x0741` | `0x0740` | W | 1 | `HwRawDataRxFifoDumpEnable` |
| `0x0742` | `0x0740` | W | 1 | `HwRawDataRegTest`, `HwRawDataTxFifoClear` |
| `0x0743` | `0x0740` | W | 1 | `HwRawDataTxFifoDumpEnable` |
| `0x0744` | `0x0744` | RW | 4 | `HwRawDataRegTest` |
| `0x0745` | `0x0744` | W | 1 | `HwRawDataRegTest`, `HwRawDataSetTxRxCombinDump` |
| `0x0746` | `0x0744` | W | 1 | `HwRawDataRegTest`, `HwRawDataSetRxSelectPtr` |
| `0x0747` | `0x0744` | W | 1 | `HwRawDataRegTest`, `HwRawDataSetTxSelectPtr` |
| `0x0748` | `0x0748` | R | 1,4 | `HwRawDataGetRxFifoFull`, `HwRawDataRegTest` |
| `0x0749` | `0x0748` | R | 1 | `HwRawDataGetRxFifoEmpty` |
| `0x074a` | `0x0748` | R | 1 | `HwRawDataGetTxFifoFull` |
| `0x074b` | `0x0748` | R | 1 | `HwRawDataGetTxFifoEmpty` |
| `0x074c` | `0x074c` | R | 4 | `HwRawDataGetTxDumpData` |
| `0x0750` | `0x0750` | R | 4 | `HwRawDataGetRxDumpData` |

## Blok: `Rfi`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0600` | `0x0600` | R | 4 | `HwRfiGetCtlSet`, `HwRfiRegTest` |
| `0x0601` | `0x0600` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0602` | `0x0600` | W | 1 | `HwRfiRegTest`, `HwRfiReset`, `HwRfiSetWatchBand` |
| `0x0603` | `0x0600` | W | 1 | `HwRfiEnable`, `HwRfiRegTest` |
| `0x0606` | `0x0604` | RW | 2 | `HwRfiGetCtlSet`, `HwRfiRegTest`, `HwRfiReset`, `HwRfiSetPwrThresh` |
| `0x0608` | `0x0608` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x060a` | `0x0608` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x060c` | `0x060c` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x060e` | `0x060c` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0610` | `0x0610` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0612` | `0x0610` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0614` | `0x0614` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0616` | `0x0614` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0618` | `0x0618` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x061a` | `0x0618` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x061c` | `0x061c` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x061e` | `0x061c` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0620` | `0x0620` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0622` | `0x0620` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0624` | `0x0624` | RW | 2,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0626` | `0x0624` | W | 2 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0628` | `0x0628` | RW | 1,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0629` | `0x0628` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x062a` | `0x0628` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x062b` | `0x0628` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x062c` | `0x062c` | RW | 1,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x062d` | `0x062c` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x062e` | `0x062c` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x062f` | `0x062c` | W | 1 | `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0630` | `0x0630` | R | 4 | `HwRfiRegTest` |
| `0x0632` | `0x0630` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0634` | `0x0634` | R | 4 | `HwRfiRegTest` |
| `0x0636` | `0x0634` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0638` | `0x0638` | R | 4 | `HwRfiRegTest` |
| `0x063a` | `0x0638` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x063c` | `0x063c` | R | 4 | `HwRfiRegTest` |
| `0x063e` | `0x063c` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0640` | `0x0640` | R | 4 | `HwRfiRegTest` |
| `0x0642` | `0x0640` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0644` | `0x0644` | R | 4 | `HwRfiRegTest` |
| `0x0646` | `0x0644` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0648` | `0x0648` | R | 4 | `HwRfiRegTest` |
| `0x064a` | `0x0648` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x064c` | `0x064c` | R | 4 | `HwRfiRegTest` |
| `0x064e` | `0x064c` | RW | 2 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0650` | `0x0650` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0654` | `0x0654` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0658` | `0x0658` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x065c` | `0x065c` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0660` | `0x0660` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0664` | `0x0664` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0668` | `0x0668` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x066c` | `0x066c` | RW | 4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0670` | `0x0670` | R | 4 | `HwRfiGetLamda` |
| `0x0674` | `0x0674` | R | 4 | `HwRfiGetLamda` |
| `0x0678` | `0x0678` | R | 4 | `HwRfiGetFcIdxPwr` |
| `0x067c` | `0x067c` | R | 4 | `HwRfiGetLdOvfl` |
| `0x0683` | `0x0680` | W | 1 | `HwRfiGetSetting`, `HwRfiSetRefTbl` |
| `0x0684` | `0x0684` | RW | 4 | `HwRfiGetSetting`, `HwRfiSetRefTbl` |
| `0x068a` | `0x0688` | RW | 2 | `HwRfiGetSetting`, `HwRfiSetRefTbl` |
| `0x068c` | `0x068c` | RW | 1,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x068d` | `0x068c` | W | 1 | `HwRfiRegTest` |
| `0x068e` | `0x068c` | W | 1 | `HwRfiRegTest` |
| `0x068f` | `0x068c` | W | 1 | `HwRfiRegTest` |
| `0x0690` | `0x0690` | RW | 1,4 | `HwRfiGetSetting`, `HwRfiRegTest`, `HwRfiSetBand` |
| `0x0691` | `0x0690` | W | 1 | `HwRfiRegTest` |
| `0x0692` | `0x0690` | W | 1 | `HwRfiRegTest` |
| `0x0693` | `0x0690` | W | 1 | `HwRfiRegTest` |

## Blok: `RxTPSTC`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x1080` | `0x1080` | RW | 4 | `HwRxTPSTCAtmBitRev`, `HwRxTPSTCAtmCellEn`, `HwRxTPSTCDecoderErrorCounterEn`, `HwRxTPSTCGetAtmCellEn` (+3) |
| `0x1083` | `0x1080` | R | 1 | `HwRxTPSTCGetMode` |
| `0x1084` | `0x1084` | RW | 4 | `HwRxTPSSetAtmCellDeliCfg`, `HwRxTPSTCRegTest` |
| `0x1088` | `0x1088` | R | 4 | `HwRxTPSTCGetAtmAnomaly`, `HwRxTPSTCGetAtmCellDeliState`, `HwRxTPSTCGetPtmSyncState` |
| `0x108c` | `0x108c` | R | 4 | `HwRxTPSTCGetAtmStateCnt` |
| `0x1090` | `0x1090` | R | 4 | `HwRxTPSTCGetAtmStateCnt` |
| `0x1094` | `0x1094` | R | 4 | `HwRxTPSTCGetAtmAllCellCnt` |
| `0x1098` | `0x1098` | R | 4 | `HwRxTPSTCGetAtmUsrCellCnt` |
| `0x109c` | `0x109c` | R | 4 | `HwRxTPSTCGetAtmErrHecCnt` |
| `0x10a0` | `0x10a0` | R | 4 | `HwRxTPSTCGetAtmErrIdleCnt` |
| `0x10a4` | `0x10a4` | R | 4 | `HwRxTPSTCGetAtmErrUsrCnt` |
| `0x10a8` | `0x10a8` | R | 4 | `HwRxTPSTCGetAtmPtiCnt` |
| `0x10b7` | `0x10b4` | W | 1 | `HwRxSetAtmDescrambler` |

## Blok: `SymGen`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0500` | `0x0500` | RW | 4 | `HwSymGenDpskSym`, `HwSymGenGetStateLen`, `HwSymGenGetStateType`, `HwSymGenGetTxCpToggleBit` (+6) |
| `0x0504` | `0x0504` | R | 4 | `HwSymGenGetStateCnt` |
| `0x0507` | `0x0504` | R | 1 | `HwSymGenGetFreeStateSize`, `HwSymGenSignal`, `HwSymGenVdsl2Signal` |
| `0x0508` | `0x0508` | RW | 1,4 | `HwSymGenBreakTxSynchroPosition`, `HwSymGenRegTest` |
| `0x0509` | `0x0508` | W | 1 | `HwSymGenBreakCoTxSynchro` |
| `0x050a` | `0x0508` | W | 1 | `HwSymGenBreakTxSynchro` |
| `0x050b` | `0x0508` | W | 1 | `HwSymGenBreakState` |
| `0x050c` | `0x050c` | R | 4 | `HwSymGenRegTest` |
| `0x050e` | `0x050c` | W | 1 | `HwSymGenClrFifoKeepLen` |
| `0x050f` | `0x050c` | W | 1 | `HwSymGenClrFifo` |
| `0x0510` | `0x0510` | R | 2 | `HwSymGenGetCurSoc16BitMsg` |
| `0x0513` | `0x0510` | RW | 1 | `HwSymGenGetCurInitFifo`, `HwSymGenInsertData`, `HwSymGenInsertDataTwice`, `HwSymGenInsertOneData` |
| `0x0514` | `0x0514` | R | 4 | `HwSymGenRegTest` |
| `0x0516` | `0x0514` | W | 1 | `HwSymGenSocMsgBitReverse` |
| `0x0517` | `0x0514` | W | 1 | `HwSymGenFlushInitFifo` |
| `0x0518` | `0x0518` | R | 1 | `HwSymGenInitFifoEmpty` |
| `0x0519` | `0x0518` | R | 1 | `HwSymGenInitFifoFull` |
| `0x051a` | `0x0518` | R | 2 | `HwSymGenGetFreeDataSize`, `HwSymGenInsertData`, `HwSymGenInsertDataTwice`, `HwSymGenInsertOneData` |
| `0x051c` | `0x051c` | RW | 4 | `HwSymGenGenericPrbs`, `HwSymGenRegTest` |
| `0x0520` | `0x0520` | RW | 4 | `HwSymGenGenericPrbs`, `HwSymGenRegTest` |
| `0x0524` | `0x0524` | RW | 4 | `HwSymGenGenericMed`, `HwSymGenRegTest` |
| `0x0528` | `0x0528` | RW | 4 | `HwSymGenGenericMed`, `HwSymGenRegTest` |
| `0x052c` | `0x052c` | RW | 2,4 | `HwSymGenRegTest`, `HwSymGenToneBound` |
| `0x052e` | `0x052c` | W | 2 | `HwSymGenRegTest`, `HwSymGenToneBound` |
| `0x0532` | `0x0530` | W | 1 | `HwSymGenSendTwiceMode` |
| `0x0533` | `0x0530` | RW | 1 | `HwSymGenRegTest`, `HwSymGenRepSym` |
| `0x0534` | `0x0534` | W | 1 | `HwSymGenReadPilotSequence`, `HwSymGenWritePilotSequence` |
| `0x0535` | `0x0534` | W | 1 | `HwSymGenReadPilotSequence`, `HwSymGenWritePilotSequence` |
| `0x0536` | `0x0534` | W | 1 | `HwSymGenFwAccessPilotSequence` |
| `0x0537` | `0x0534` | W | 1 | `HwSymGenPilotShowtimeMemeoy` |
| `0x0538` | `0x0538` | RW | 2 | `HwSymGenReadPilotSequence`, `HwSymGenWritePilotSequence` |
| `0x053a` | `0x0538` | W | 1 | `HwSymGenSetInverseR` |
| `0x053b` | `0x0538` | W | 1 | `HwSymGenReadPilotSequence`, `HwSymGenWritePilotSequence` |
| `0x053d` | `0x053c` | W | 1 | `HwSymGenSetVectorTxShowtime` |
| `0x053e` | `0x053c` | W | 2 | `HwSymGenSetSyncSymbolModuloValue` |
| `0x0542` | `0x0540` | R | 2 | `HwSymGenGetShowtimeSyncCnt` |
| `0x0544` | `0x0544` | R | 2 | `HwSymGenGetGvtTxSyncSymbCntLog` |
| `0x0546` | `0x0544` | R | 2 | `HwSymGenGetGvtTxSymbCnt` |
| `0x0548` | `0x0548` | W | 1 | `HwSymGenSetVectorSscUsPilotSeqClearEn` |
| `0x0549` | `0x0548` | RW | 1 | `HwSymGenGetUsFirstSscEn`, `HwSymGenSetUsFirstSscEn` |
| `0x054a` | `0x0548` | RW | 2 | `HwSymGenGetGvtTxShowtimeFirstSsc`, `HwSymGenSetGvtTxShowtimeFirstSsc` |
| `0x054e` | `0x054c` | R | 2 | `HwSymGenGetGvtTxShowtimePilotSequence` |
| `0x0552` | `0x0550` | W | 1 | `HwSymGenSetVectorFdpsCfgUsFdpsFlagBit` |
| `0x0553` | `0x0550` | W | 1 | `HwSymGenSetVectorFdpsCfgUsFdpsEn` |
| `0x0554` | `0x0554` | R | 2 | `HwSymGenGetGvtDebugUsPilotSeqIndexLog` |
| `0x0557` | `0x0554` | R | 1 | `HwSymGenGetGvtDebugUsPilotSeqBitLog` |
| `0x0558` | `0x0558` | RW | 2 | `HwSymGenBreakTxSynchroPositionType2`, `HwSymGenGetBreakTxSynchroPositionType2` |
| `0x055a` | `0x0558` | RW | 1 | `HwSymGenBreakTxSynchroType2`, `HwSymGenGetBreakTxSynchroType2` |
| `0x055b` | `0x0558` | RW | 1 | `HwSymGenBreakCoTxSynchroType2`, `HwSymGenGetBreakCoTxSynchroType2` |

## Blok: `Sys`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0000` | `0x0000` | R | 1,4 | `HwSysGetVersion` |
| `0x0003` | `0x0000` | R | 1 | `HwSysGetVersion`, `HwSysReset` |
| `0x0004` | `0x0004` | R | 4 | `HwSysGetIntStatus`, `HwSysRegTest` |
| `0x000c` | `0x000c` | RW | 1 | `HwSysGetIntMaskStatus`, `HwSysSetDmtIntMask` |
| `0x000d` | `0x000c` | RW | 1 | `HwSysGetIntMaskStatus`, `HwSysSetDmtIntMask` |
| `0x000e` | `0x000c` | RW | 1 | `HwSysGetIntMaskStatus`, `HwSysRegTest`, `HwSysSetDmtIntMask` |
| `0x000f` | `0x000c` | RW | 1 | `HwSysGetIntMaskStatus`, `HwSysSetDmtIntMask` |
| `0x0013` | `0x0010` | RW | 1 | `HwSysGetIntMaskStatus`, `HwSysSetDmtIntMask` |
| `0x0014` | `0x0014` | W | 1 | `HwSysSetTxIdftRepeat` |
| `0x0015` | `0x0014` | RW | 1 | `HwSysRegTest`, `HwSysSetTxIdftPoint` |
| `0x0016` | `0x0014` | W | 1 | `HwSysSetAnnexMode` |
| `0x0017` | `0x0014` | RW | 1 | `HwSysGetxDSLMode`, `HwSysSetxDSLMode` |
| `0x0018` | `0x0018` | W | 1 | `HwSysSetRxIdftRepeat` |
| `0x0019` | `0x0018` | RW | 1 | `HwSysGetRxFftPoint`, `HwSysSetRxFftPoint` |
| `0x001a` | `0x0018` | W | 1 | `HwSysSetRxIdftPoint` |
| `0x001b` | `0x0018` | RW | 1 | `HwSysGetTxIfftPoint`, `HwSysSetTxIfftPoint` |
| `0x001c` | `0x001c` | W | 2 | `HwSysDetectSynchroUpdateBandplan`, `HwSysSetRxTotalToneNum` |
| `0x001e` | `0x001c` | RW | 2 | `HwSysRegTest`, `HwSysSetTxTotalToneNum` |
| `0x0022` | `0x0020` | W | 1 | `HwSysDetectSynchroUpdateBandplan` |
| `0x0023` | `0x0020` | W | 1 | `HwSysSetRxTotalToneNum` |
| `0x0024` | `0x0024` | W | 2 | `HwSysSetRxBeta` |
| `0x0027` | `0x0024` | RW | 1 | `HwSysRegTest`, `HwSysSetTxBeta` |
| `0x0028` | `0x0028` | RW | 2,4 | `HwSysRegTest`, `HwSysSetTxCpCs` |
| `0x002a` | `0x0028` | W | 2 | `HwSysSetTxCpCs` |
| `0x002c` | `0x002c` | RW | 2,4 | `HwSysRegTest`, `HwSysSetRxCpCe` |
| `0x002e` | `0x002c` | W | 2 | `HwSysSetRxCpCe` |
| `0x0030` | `0x0030` | W | 1 | `HwSysRegRdySel`, `HwSysReset` |
| `0x0031` | `0x0030` | W | 1 | `HwSysRegRdySel`, `HwSysReset` |
| `0x0033` | `0x0030` | RW | 1 | `HwSysLoopback`, `HwSysRegTest` |
| `0x0036` | `0x0034` | W | 1 | `HwSysRegRdySel`, `HwSysReset` |
| `0x0037` | `0x0034` | W | 1 | `HwSysRegRdySel`, `HwSysReset` |
| `0x0044` | `0x0044` | RW | 4 | `HwSysRegTest` |
| `0x0048` | `0x0048` | RW | 4 | `HwSysRegTest` |
| `0x004c` | `0x004c` | RW | 4 | `HwSysRegTest` |
| `0x004d` | `0x004c` | W | 1 | `HwSysSetUtopiaReg` |
| `0x004e` | `0x004c` | W | 1 | `HwSysSetUtopiaReg` |
| `0x004f` | `0x004c` | W | 1 | `HwSysSetUtopiaReg` |
| `0x0054` | `0x0054` | W | 2,4 | `HwSetHwautoClrThresh`, `HwSysRegTest` |
| `0x0056` | `0x0054` | W | 1 | `HwSysWcIsr` |
| `0x0057` | `0x0054` | W | 1 | `HwSysSetClrIsr` |
| `0x0080` | `0x0080` | W | 1,4 | `HwSysSetOLT`, `HwSysSetOltMode` |
| `0x0081` | `0x0080` | W | 1 | `HwSysSetAbistMode` |
| `0x0082` | `0x0080` | W | 1 | `HwSysSetAbistMode`, `HwSysSetOltMode` |
| `0x0083` | `0x0080` | W | 1 | `HwSysSetAbistMode`, `HwSysSetOltMode` |
| `0x0084` | `0x0084` | W | 1,4 | `HwSysSetAbistXdslMode`, `HwSysSetOLT` |
| `0x0085` | `0x0084` | W | 1 | `HwSysSetAbistSndrThr` |
| `0x0086` | `0x0084` | W | 1 | `HwSysSetAbistDacGain` |
| `0x0087` | `0x0084` | W | 1 | `HwSysSetAbist3rdThr` |
| `0x0089` | `0x0088` | W | 1 | `HwSysSetAbistTxDmtEn` |
| `0x008c` | `0x008c` | W | 2 | `HwSysSetAbistFftBs` |
| `0x0090` | `0x0090` | W | 2 | `HwSysSetAbistTxVdsl3rdToneIdx` |
| `0x0092` | `0x0090` | W | 2 | `HwSysSetAbistTxAdsl3rdToneIdx` |
| `0x0094` | `0x0094` | W | 2 | `HwSysSetAbistTxVdslToneIdx` |
| `0x0096` | `0x0094` | W | 2 | `HwSysSetAbistTxAdslToneIdx` |
| `0x0098` | `0x0098` | R | 4 | `HwSysGetAbistRpt` |
| `0x009c` | `0x009c` | R | 4 | `HwSysGetAbistRpt` |
| `0x00a0` | `0x00a0` | R | 4 | `HwSysGetAbistRpt` |
| `0x00ab` | `0x00a8` | W | 1 | `HwSysSetAbistTxChkSymbols` |
| `0x00b0` | `0x00b0` | R | 1 | `HwSysGetAbistRpt` |
| `0x00b1` | `0x00b0` | R | 1 | `HwSysGetAbistRpt` |
| `0x00b2` | `0x00b0` | R | 1 | `HwSysGetAbistRpt` |
| `0x00b3` | `0x00b0` | R | 1 | `HwSysGetAbistRpt`, `HwSysGetAbistStatus` |
| `0x00b4` | `0x00b4` | R | 1 | `HwSysGetAbistRpt` |
| `0x00b5` | `0x00b4` | R | 1 | `HwSysGetAbistRpt` |
| `0x00b6` | `0x00b4` | R | 1 | `HwSysGetAbistRpt` |
| `0x00b7` | `0x00b4` | R | 1 | `HwSysGetAbistRpt` |

## Blok: `TEQ`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0900` | `0x0900` | W | 1 | `HwTeqNumerical` |
| `0x0901` | `0x0900` | RW | 1 | `HwTeqBypass`, `HwTeqChdlyCalc`, `HwTeqFiltering`, `HwTeqRegTest` (+1) |
| `0x0902` | `0x0900` | W | 1 | `HwTeqBypass`, `HwTeqChdlyCalc`, `HwTeqFiltering`, `HwTeqRegTest` (+1) |
| `0x0903` | `0x0900` | W | 1 | `HwTeqBypass`, `HwTeqChdlyCalc`, `HwTeqFiltering`, `HwTeqRegTest` (+1) |
| `0x0904` | `0x0904` | RW | 1,4 | `HwTeqGetOutputRatio`, `HwTeqRegTest`, `HwTeqSetOutputRatio` |
| `0x0905` | `0x0904` | W | 1 | `HwTeqNegChdlyAddCe` |
| `0x0906` | `0x0904` | RW | 2 | `HwTeqGetChdlyOffset`, `HwTeqSetChdlyOffset` |
| `0x0908` | `0x0908` | RW | 1,4 | `HwTeqRegTest`, `HwTeqTimePatReGen` |
| `0x0909` | `0x0908` | W | 1 | `HwTeqSetDvgaTrain` |
| `0x090a` | `0x0908` | W | 1 | `HwTeqSyncClrBit` |
| `0x090b` | `0x0908` | W | 1 | `HwTeqClrInitData`, `HwTeqReset` |
| `0x090d` | `0x090c` | W | 1 | `HwTeqSetSymbPeriod` |
| `0x090e` | `0x090c` | W | 1 | `HwTeqSetWStepSize` |
| `0x090f` | `0x090c` | W | 1 | `HwTeqSetBStepSize` |
| `0x0910` | `0x0910` | RW | 4 | `HwTeqRegTest` |
| `0x0911` | `0x0910` | W | 1 | `HwTeqSetSymbPeriod` |
| `0x0912` | `0x0910` | W | 1 | `HwTeqSetWStepSize` |
| `0x0913` | `0x0910` | W | 1 | `HwTeqSetBStepSize` |
| `0x0914` | `0x0914` | RW | 4 | `HwTeqRegTest` |
| `0x0915` | `0x0914` | W | 1 | `HwTeqSetSymbPeriod` |
| `0x0916` | `0x0914` | W | 1 | `HwTeqSetWStepSize` |
| `0x0917` | `0x0914` | W | 1 | `HwTeqSetBStepSize` |
| `0x0918` | `0x0918` | RW | 4 | `HwTeqRegTest` |
| `0x0919` | `0x0918` | W | 1 | `HwTeqSetSymbPeriod` |
| `0x091a` | `0x0918` | W | 1 | `HwTeqSetWStepSize` |
| `0x091b` | `0x0918` | W | 1 | `HwTeqSetBStepSize` |
| `0x091d` | `0x091c` | W | 1 | `HwTeqSetSymbPeriod` |
| `0x091e` | `0x091c` | W | 1 | `HwTeqSetWStepSize` |
| `0x091f` | `0x091c` | W | 1 | `HwTeqSetBStepSize` |
| `0x0921` | `0x0920` | W | 1 | `HwTeqReset`, `HwTeqSetBTapNum` |
| `0x0922` | `0x0920` | RW | 1 | `HwTeqGetBPeakTap`, `HwTeqReset`, `HwTeqSetBPeakTap` |
| `0x0923` | `0x0920` | W | 1 | `HwTeqReset`, `HwTeqSetWTapNum` |
| `0x0926` | `0x0924` | W | 1 | `HwTeqSetLoadBTap` |
| `0x0927` | `0x0924` | W | 1 | `HwTeqSetMuStepSizeActive` |
| `0x0928` | `0x0928` | RW | 4 | `HwTeqRegTest` |
| `0x0929` | `0x0928` | W | 1 | `HwTeqSetDvgaDivAct` |
| `0x092a` | `0x0928` | W | 1 | `HwTeqReset`, `HwTeqSetDvgaMode` |
| `0x092b` | `0x0928` | W | 1 | `HwTeqReset`, `HwTeqSetDvgaLoopFltrGain` |
| `0x092c` | `0x092c` | RW | 2 | `HwTeqGetUpDvgaGain`, `HwTeqReset`, `HwTeqSetDvgaRef`, `HwTeqSetUpDvgaGain` |
| `0x092f` | `0x092c` | W | 1 | `HwTeqReset`, `HwTeqSetDvgaRef`, `HwTeqSetUpDvgaGain` |
| `0x0930` | `0x0930` | W | 1 | `HwTeqReadTrainPattern`, `HwTeqRegTest`, `HwTeqWriteTrainPattern` |
| `0x0931` | `0x0930` | W | 1 | `HwTeqReadBCoeff`, `HwTeqReadTrainPattern`, `HwTeqReadWCoeff`, `HwTeqRegTest` (+3) |
| `0x0932` | `0x0930` | W | 2 | `HwTeqReadBCoeff`, `HwTeqReadTrainPattern`, `HwTeqReadWCoeff`, `HwTeqRegTest` (+3) |
| `0x0934` | `0x0934` | RW | 4 | `HwTeqReadBCoeff`, `HwTeqReadTrainPattern`, `HwTeqReadWCoeff`, `HwTeqRegTest` (+3) |
| `0x0938` | `0x0938` | RW | 2,4 | `HwTeqGetCir`, `HwTeqRegTest` |
| `0x093a` | `0x0938` | W | 1 | `HwTeqGetBMag`, `HwTeqGetCir`, `HwTeqGetDvga`, `HwTeqGetDvgaErrAndGain` (+4) |
| `0x093b` | `0x0938` | W | 1 | `HwTeqGetFinalCoeff`, `HwTeqGetTrainPattern` |
| `0x0940` | `0x0940` | R | 4 | `HwTeqGetBMag`, `HwTeqGetCir`, `HwTeqGetDvga`, `HwTeqGetDvgaErrAndGain` (+4) |
| `0x0944` | `0x0944` | R | 1,4 | `HwTeqGetRealChdlyIndex`, `HwTeqTrainPatternRdy` |
| `0x0947` | `0x0944` | R | 1 | `HwTeqGetState` |
| `0x094a` | `0x0948` | R | 1 | `HwTeqGetChDlyFsmState` |
| `0x094b` | `0x0948` | R | 1 | `HwTeqWBCoeffRdy` |
| `0x094c` | `0x094c` | RW | 2,4 | `HwTeqRegTest`, `HwTeqWriteFltrCoeff` |
| `0x094e` | `0x094c` | W | 2 | `HwTeqWriteFltrCoeff` |
| `0x0950` | `0x0950` | RW | 4 | `HwTeqRegTest` |
| `0x0952` | `0x0950` | W | 2 | `HwTeqWriteFltrCoeff` |
| `0x0954` | `0x0954` | R | 4 | `HwTeqGetClipCntReg`, `HwTeqRegTest` |
| `0x0958` | `0x0958` | R | 4 | `HwTeqGetOutputMaxValue`, `HwTeqRegTest` |
| `0x095c` | `0x095c` | RW | 4 | `HwTeqRegTest` |
| `0x095d` | `0x095c` | W | 1 | `HwTeqSetChdlyDebug` |
| `0x095e` | `0x095c` | W | 1 | `HwTeqSetChdlySlideAvg` |
| `0x095f` | `0x095c` | W | 1 | `HwTeqSetChdlyFreqAvg` |
| `0x0961` | `0x0960` | W | 1 | `HwTeqSetChdlyDebug` |
| `0x0962` | `0x0960` | W | 1 | `HwTeqSetChdlyDebug` |
| `0x0963` | `0x0960` | W | 1 | `HwTeqSetChdlyDebug` |
| `0x0964` | `0x0964` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuWScale` |
| `0x0965` | `0x0964` | W | 1 | `HwTeqSetMuWScale` |
| `0x0966` | `0x0964` | W | 1 | `HwTeqSetMuWScale` |
| `0x0967` | `0x0964` | W | 1 | `HwTeqSetMuWScale` |
| `0x0968` | `0x0968` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuWScale` |
| `0x0969` | `0x0968` | W | 1 | `HwTeqSetMuWScale` |
| `0x096a` | `0x0968` | W | 1 | `HwTeqSetMuWScale` |
| `0x096b` | `0x0968` | W | 1 | `HwTeqSetMuWScale` |
| `0x096c` | `0x096c` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuWScale` |
| `0x096d` | `0x096c` | W | 1 | `HwTeqSetMuWScale` |
| `0x096e` | `0x096c` | W | 1 | `HwTeqSetMuWScale` |
| `0x096f` | `0x096c` | W | 1 | `HwTeqSetMuWScale` |
| `0x0970` | `0x0970` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuWScale` |
| `0x0971` | `0x0970` | W | 1 | `HwTeqSetMuWScale` |
| `0x0972` | `0x0970` | W | 1 | `HwTeqSetMuWScale` |
| `0x0973` | `0x0970` | W | 1 | `HwTeqSetMuWScale` |
| `0x0974` | `0x0974` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB0Scale` |
| `0x0975` | `0x0974` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0976` | `0x0974` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0977` | `0x0974` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0978` | `0x0978` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB0Scale` |
| `0x0979` | `0x0978` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x097a` | `0x0978` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x097b` | `0x0978` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x097c` | `0x097c` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB0Scale` |
| `0x097d` | `0x097c` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x097e` | `0x097c` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x097f` | `0x097c` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0980` | `0x0980` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB0Scale` |
| `0x0981` | `0x0980` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0982` | `0x0980` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0983` | `0x0980` | W | 1 | `HwTeqSetMuB0Scale` |
| `0x0984` | `0x0984` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB1Scale` |
| `0x0985` | `0x0984` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x0986` | `0x0984` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x0987` | `0x0984` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x0988` | `0x0988` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB1Scale` |
| `0x0989` | `0x0988` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x098a` | `0x0988` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x098b` | `0x0988` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x098c` | `0x098c` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB1Scale` |
| `0x098d` | `0x098c` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x098e` | `0x098c` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x098f` | `0x098c` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x0990` | `0x0990` | RW | 1,4 | `HwTeqRegTest`, `HwTeqSetMuB1Scale` |
| `0x0991` | `0x0990` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x0992` | `0x0990` | W | 1 | `HwTeqSetMuB1Scale` |
| `0x0993` | `0x0990` | W | 1 | `HwTeqSetMuB1Scale` |

## Blok: `TXFLTR`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0000` | `0x0000` | R | 4 | `HwTxFltrRegTest` |
| `0x0880` | `0x0880` | RW | 1,4 | `HwTxFltrGetDoutScale`, `HwTxFltrRegTest`, `HwTxFltrSetDoutScale` |
| `0x0881` | `0x0880` | W | 1 | `HwTxFltrAllPass`, `HwTxFltrUpSample` |
| `0x0882` | `0x0880` | W | 1 | `HwTxFltrUpSample` |
| `0x0883` | `0x0880` | W | 1 | `HwTxFltrReset`, `HwTxFltrSyncClrBit` |
| `0x0884` | `0x0884` | R | 4 | `HwTxFltrGetClipCounter`, `HwTxFltrRegTest` |
| `0x0888` | `0x0888` | RW | 4 | `HwTxFltrGetGain`, `HwTxFltrRegTest`, `HwTxFltrReset`, `HwTxFltrSetGain` |
| `0x088f` | `0x088c` | W | 1 | `HwTxFltrReadCoef`, `HwTxFltrWriteCoef` |
| `0x0890` | `0x0890` | RW | 4 | `HwTxFltrReadCoef`, `HwTxFltrWriteCoef` |
| `0x0894` | `0x0894` | R | 4 | `HwTxFltrGetMaxFltrOut` |
| `0x0898` | `0x0898` | RW | 4 | `HwTxFltrRegTest`, `HwTxFltrSetPwrGain` |
| `0x089c` | `0x089c` | R | 4 | `HwTxFltrGetOvflCounter`, `HwTxFltrRegTest` |

## Blok: `Ta`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0700` | `0x0700` | RW | 1,4 | `HwTaCtrlAvoidIdle`, `HwTaRegTest` |
| `0x0701` | `0x0700` | W | 1 | `HwTaCtrl` |
| `0x0702` | `0x0700` | W | 2 | `HwTaRegTest`, `HwTaSet` |
| `0x0707` | `0x0704` | RW | 1 | `HwTaRegTest`, `HwTaSetHoldSymbNum` |
| `0x0708` | `0x0708` | W | 2 | `HwTaSetTeqPwrClipThresh` |
| `0x070a` | `0x0708` | W | 2 | `HwTaSetAfeRxClipThresh` |
| `0x070c` | `0x070c` | R | 4 | `HwTaRegTest` |

## Blok: `TxTPSTC`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0f00` | `0x0f00` | RW | 1,4 | `HwTxTPSTCAtmBitRev`, `HwTxTPSTCPtmBitRev`, `HwTxTPSTCPtmDataBitRev`, `HwTxTPSTCPtmFcsBitRev` (+3) |
| `0x0f08` | `0x0f08` | R | 2,4 | `HwTxTPSTCGetAtmCellCnt` |
| `0x0f0a` | `0x0f08` | R | 2 | `HwTxTPSTCGetAtmCellCnt` |
| `0x0f14` | `0x0f14` | RW | 4 | `HwTxTPSTCRegTest` |
| `0x0f24` | `0x0f24` | R | 4 | `HwTxTPSTCGetPtmNormalCnt` |
| `0x0f28` | `0x0f28` | R | 4 | `HwTxTPSTCGetPtmErrorCnt` |
| `0x0f2c` | `0x0f2c` | RW | 4 | `HwTxTPSTCSetAtmCell` |

## Blok: `Window`

| Ofset | Kelime | Erişim | Genişlik (B) | İlk Fonksiyonlar |
| :--- | :--- | :--- | :--- | :--- |
| `0x0000` | `0x0000` | RW | 2 | `HwTxWindowReadCoeff`, `HwTxWindowWriteCoeff` |
| `0x0002` | `0x0000` | RW | 2 | `HwTxWindowReadCoeff`, `HwTxWindowWriteCoeff` |
| `0x0781` | `0x0780` | W | 1 | `HwTxWindowReadCoeff`, `HwTxWindowSwCtrlCoefEn`, `HwTxWindowWriteCoeff` |
| `0x0782` | `0x0780` | W | 1 | `HwTxWindowReadCoeff`, `HwTxWindowWriteCoeff` |
| `0x0783` | `0x0780` | W | 1 | `HwTxWindowReadCoeff`, `HwTxWindowWriteCoeff` |
| `0x0784` | `0x0784` | RW | 2 | `HwTxWindowReadCoeff`, `HwTxWindowWriteCoeff` |
| `0x0786` | `0x0784` | RW | 2 | `HwTxWindowReadCoeff`, `HwTxWindowWriteCoeff` |
| `0x0788` | `0x0788` | R | 4 | `HwTxWindowGetOutputMaxValue` |
| `0x0794` | `0x0794` | RW | 4 | `HwPARTestReadCoeff`, `HwPARTestSendSignal`, `HwPARTestWriteCoeff`, `HwTxWindowSetParInjectPoint` (+3) |
| `0x0798` | `0x0798` | RW | 4 | `HwPARTestSendSignal`, `HwTxWindowSetParAddr`, `HwTxWindowSetParDepth` |
| `0x079a` | `0x0798` | W | 2 | `HwPARTestReadCoeff`, `HwPARTestWriteCoeff` |
| `0x079c` | `0x079c` | RW | 4 | `HwPARTestReadCoeff`, `HwPARTestWriteCoeff`, `HwTxWindowSetParData` |
| `0x07a0` | `0x07a0` | RW | 1 | `HwRxWindowActive`, `HwRxWindowGetActive`, `HwRxWindowReadCoeff`, `HwRxWindowWriteCoeff` |
| `0x07a1` | `0x07a0` | W | 1 | `HwRxWindowReadCoeff`, `HwRxWindowWriteCoeff` |
| `0x07a2` | `0x07a0` | W | 2 | `HwRxWindowReadCoeff`, `HwRxWindowWriteCoeff` |
| `0x07a4` | `0x07a4` | RW | 2 | `HwRxWindowGetLen`, `HwRxWindowSetRxAlpha` |
| `0x07a6` | `0x07a4` | W | 1 | `HwRxWindowChangeRealCpSw` |
| `0x07a7` | `0x07a4` | W | 1 | `HwRxWindowUpdateCeSw` |
| `0x07a8` | `0x07a8` | RW | 2,4 | `HwRxWindowReadCoeff`, `HwRxWindowWriteCoeff` |
| `0x07aa` | `0x07a8` | R | 2 | `HwRxWindowReadCoeff` |
| `0x07ac` | `0x07ac` | R | 4 | `HwRxWindowGetOutputMaxValue`, `HwRxWindowRegTest` |
