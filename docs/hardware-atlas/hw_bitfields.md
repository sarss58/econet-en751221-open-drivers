# DMT `Hw*` Bit-Field ve Erişim Özeti (Otomatik Çıkarım)

Kaynak: `ref/tc3162_dmt.asm` (salt okunur).
Not: `ext(lsb,w)` ve `ins(lsb,w)` doğrudan MIPS32r2 bit-field komutlarıdır.

## `HwSys*` (51 fonksiyon)

| Fonksiyon | R/W | Komut | Ofsetler (`op@0xoff`) | Bit-Field / Maske |
| :--- | :--- | ---: | :--- | :--- |
| `HwSysDetectSynchroUpdateBandplan` | W | 8 | `sh@0x001c`, `sb@0x0022` | - |
| `HwSysGetAbistRpt` | R | 229 | `lw@0x0098`, `lw@0x009c`, `lw@0x00a0`, `lbu@0x00b3` (+7) | `sll(3)`, `sll(1)`, `ori(0x6667)`, `sll(1)`, `sll(3)` |
| `HwSysGetAbistStatus` | R | 5 | `lbu@0x00b3` | - |
| `HwSysGetBaseAddr` | - | 3 | - | - |
| `HwSysGetIntMaskStatus` | R | 41 | `lw@0x0000`, `lbu@0x000f`, `lbu@0x0013`, `lbu@0x000e` (+2) | `sll(2)` |
| `HwSysGetIntStatus` | RW | 42 | `lw@0x0004`, `sb@0x0000`, `sb@0x0001`, `sb@0x0005` (+4) | `andi(0x1)`, `ext(lsb=1,w=1)`, `ext(lsb=2,w=1)`, `ext(lsb=3,w=1)`, `ext(lsb=4,w=1)` |
| `HwSysGetRxFftPoint` | R | 5 | `lbu@0x0019` | - |
| `HwSysGetTxIfftPoint` | R | 5 | `lbu@0x001b` | - |
| `HwSysGetVersion` | RW | 19 | `lbu@0x0003`, `sb@0x0000`, `lw@0x0000`, `sh@0x0000` (+2) | `srl(8)` |
| `HwSysGetxDSLMode` | R | 5 | `lbu@0x0017` | - |
| `HwSysLoopback` | W | 6 | `sb@0x0033` | - |
| `HwSysReadFnpllPwrOnDone` | R | 5 | `lw@0x0000` | `ori(0x130)`, `ext(lsb=1,w=1)` |
| `HwSysRegRdySel` | W | 12 | `sb@0x0031`, `sb@0x0030`, `sb@0x0037`, `sb@0x0036` | - |
| `HwSysRegTest` | RW | 177 | `sb@0x000e`, `sb@0x0015`, `sh@0x001e`, `sb@0x0027` (+29) | - |
| `HwSysReset` | RW | 33 | `sb@0x0031`, `sb@0x0030`, `sb@0x0037`, `sb@0x0036` (+1) | - |
| `HwSysSetAbist3rdThr` | W | 13 | `sb@0x0087`, `sb@0x0087` | - |
| `HwSysSetAbistDacGain` | W | 13 | `sb@0x0086`, `sb@0x0086` | - |
| `HwSysSetAbistFftBs` | W | 6 | `sh@0x008c` | - |
| `HwSysSetAbistMode` | W | 16 | `sb@0x0083`, `sb@0x0082`, `sb@0x0081`, `sb@0x0083` (+2) | - |
| `HwSysSetAbistSndrThr` | W | 13 | `sb@0x0085`, `sb@0x0085` | - |
| `HwSysSetAbistTxAdsl3rdToneIdx` | W | 6 | `sh@0x0092` | - |
| `HwSysSetAbistTxAdslToneIdx` | W | 6 | `sh@0x0096` | - |
| `HwSysSetAbistTxChkSymbols` | W | 6 | `sb@0x00ab` | - |
| `HwSysSetAbistTxDmtEn` | W | 12 | `sb@0x0089`, `sb@0x0089` | - |
| `HwSysSetAbistTxVdsl3rdToneIdx` | W | 6 | `sh@0x0090` | - |
| `HwSysSetAbistTxVdslToneIdx` | W | 6 | `sh@0x0094` | - |
| `HwSysSetAbistXdslMode` | W | 12 | `sb@0x0084`, `sb@0x0084` | - |
| `HwSysSetAnnexMode` | W | 6 | `sb@0x0016` | - |
| `HwSysSetClrIsr` | W | 6 | `sb@0x0057` | - |
| `HwSysSetControlUljPllMode` | RW | 23 | `lw@0x0000`, `sw@0x0000`, `lw@0x0000`, `sw@0x0000` | `ori(0x12c)`, `ori(0x12c)` |
| `HwSysSetDmtIntMask` | RW | 57 | `lw@0x0000`, `sb@0x000f`, `sb@0x000e`, `sb@0x000d` (+7) | `sll(2)` |
| `HwSysSetOLT` | W | 9 | `sw@0x0080`, `sw@0x0084` | `ori(0x101)` |
| `HwSysSetOltMode` | W | 16 | `sb@0x0083`, `sb@0x0082`, `sb@0x0080`, `sb@0x0083` (+2) | - |
| `HwSysSetRxBeta` | W | 6 | `sh@0x0024` | - |
| `HwSysSetRxCpCe` | W | 8 | `sh@0x002e`, `sh@0x002c` | - |
| `HwSysSetRxFftPoint` | W | 6 | `sb@0x0019` | - |
| `HwSysSetRxIdftPoint` | W | 6 | `sb@0x001a` | - |
| `HwSysSetRxIdftRepeat` | W | 6 | `sb@0x0018` | - |
| `HwSysSetRxTotalToneNum` | W | 8 | `sh@0x001c`, `sb@0x0023` | - |
| `HwSysSetRxUpdateBandplan` | - | 2 | - | - |
| `HwSysSetTxBeta` | W | 15 | `sb@0x0027` | - |
| `HwSysSetTxCpCs` | W | 8 | `sh@0x002a`, `sh@0x0028` | - |
| `HwSysSetTxIdftPoint` | W | 6 | `sb@0x0015` | - |
| `HwSysSetTxIdftRepeat` | W | 6 | `sb@0x0014` | - |
| `HwSysSetTxIfftPoint` | W | 6 | `sb@0x001b` | - |
| `HwSysSetTxTotalToneNum` | W | 6 | `sh@0x001e` | - |
| `HwSysSetUtopiaReg` | W | 10 | `sb@0x004f`, `sb@0x004e`, `sb@0x004d` | - |
| `HwSysSetxDSLMode` | W | 6 | `sb@0x0017` | - |
| `HwSysTurnOffOtherInt` | - | 2 | - | - |
| `HwSysTurnOnOtherInt` | - | 2 | - | - |
| `HwSysWcIsr` | W | 6 | `sb@0x0056` | - |

## `HwDiag*` (118 fonksiyon)

| Fonksiyon | R/W | Komut | Ofsetler (`op@0xoff`) | Bit-Field / Maske |
| :--- | :--- | ---: | :--- | :--- |
| `HwDiagA43ToneIndexCfg` | W | 10 | `sh@0x0c52`, `sh@0x0c50`, `sh@0x0c52` | - |
| `HwDiagB43ToneIndexCfg` | W | 10 | `sh@0x0c4a`, `sh@0x0c48`, `sh@0x0c4e` | - |
| `HwDiagCSegRxShowtime` | W | 8 | `sb@0x0c02`, `sb@0x0c07` | `andi(0x3)` |
| `HwDiagCSynchroRxShowtime` | W | 6 | `sb@0x0c07` | - |
| `HwDiagDpsk` | W | 6 | `sb@0x0c03` | - |
| `HwDiagFirstChangeCe` | W | 8 | `sh@0x0c12`, `sb@0x0c0f` | - |
| `HwDiagFouthChangeCe` | W | 8 | `sh@0x0c14`, `sb@0x0c0c` | - |
| `HwDiagGetBsTone1Flag` | R | 5 | `lbu@0x0c7f` | `andi(0x1)` |
| `HwDiagGetDiagMode` | R | 5 | `lbu@0x0c39` | `andi(0xf)` |
| `HwDiagGetErrRptFextNum` | R | 5 | `lbu@0x0cbe` | - |
| `HwDiagGetErrThresh` | RW | 13 | `lhu@0x0c2e`, `sh@0x0000`, `lhu@0x0c2e`, `sh@0x0000` | - |
| `HwDiagGetFFTInterOverflow` | R | 5 | `lw@0x0c1c` | `ext(lsb=3,w=1)` |
| `HwDiagGetFirstChangeCeState` | R | 6 | `lbu@0x0c0f` | `andi(0x1)` |
| `HwDiagGetFouthChangeCeState` | R | 6 | `lbu@0x0c0c` | `andi(0x1)` |
| `HwDiagGetGvtDsSsc` | R | 5 | `lhu@0x0cd6` | - |
| `HwDiagGetGvtErrVectorResolution` | R | 5 | `lbu@0x0cc1` | - |
| `HwDiagGetGvtOpSynchro3Rst` | R | 5 | `lbu@0x0cd9` | - |
| `HwDiagGetGvtPilotSeq` | R | 5 | `lhu@0x0cca` | - |
| `HwDiagGetGvtPilotSeqDbg` | R | 5 | `lhu@0x0cce` | - |
| `HwDiagGetGvtPilotSeqFound` | R | 5 | `lbu@0x0cd3` | `andi(0x1)` |
| `HwDiagGetGvtRxShowtimeEn` | R | 5 | `lbu@0x0cd8` | - |
| `HwDiagGetGvtSscN` | R | 5 | `lhu@0x0cd4` | - |
| `HwDiagGetGvtStStartSsc` | R | 5 | `lhu@0x0cda` | - |
| `HwDiagGetGvtSymCnt` | R | 5 | `lhu@0x0cd0` | - |
| `HwDiagGetGvtSyncFound` | R | 5 | `lbu@0x0cd3` | `ext(lsb=1,w=1)` |
| `HwDiagGetGvtSyncOffset` | R | 5 | `lbu@0x0cc3` | - |
| `HwDiagGetGvtSyncSymNum` | R | 5 | `lhu@0x0cf2` | - |
| `HwDiagGetGvtSyncThresh` | R | 5 | `lbu@0x0cbd` | - |
| `HwDiagGetGvtSynchroDetect` | R | 5 | `lbu@0x0cc7` | - |
| `HwDiagGetGvtUsPilotInv` | R | 5 | `lbu@0x0cef` | - |
| `HwDiagGetIFFTInterOverflow` | R | 5 | `lw@0x0c1c` | `ext(lsb=2,w=1)` |
| `HwDiagGetRvbMatchType` | R | 5 | `lbu@0x0c29` | - |
| `HwDiagGetRvbSynchroDetData` | RW | 46 | `lw@0x0c30`, `sb@0x0000`, `sb@0x0001`, `sb@0x0002` (+4) | `andi(0x1)`, `andi(0x2)`, `andi(0x2)`, `andi(0x4)`, `andi(0x4)` |
| `HwDiagGetRvbSynchroDetData32` | R | 5 | `lw@0x0c30` | - |
| `HwDiagGetRxMsgData` | RW | 19 | `lw@0x0c20`, `sb@0x0002`, `sb@0x0003`, `sb@0x0000` (+6) | `srl(24)`, `srl(8)`, `srl(16)`, `srl(24)`, `srl(8)` |
| `HwDiagGetRxMsgDataVariable` | RW | 29 | `lw@0x0c20`, `lw@0x0c24`, `sb@0x0000`, `sb@0x0000` | `sll(3)` |
| `HwDiagGetRxPHYROLRPadSymbCnt` | R | 5 | `lw@0x0ce8` | - |
| `HwDiagGetRxShowtime` | R | 5 | `lbu@0x0c07` | - |
| `HwDiagGetRxSymbolCnt` | RW | 12 | `lw@0x0c34`, `sh@0x0000`, `sh@0x0000` | `andi(0x1ff)`, `ext(lsb=16,w=8)` |
| `HwDiagGetRxSymbolCntOnly` | R | 5 | `lhu@0x0c36` | - |
| `HwDiagGetSTindication` | R | 5 | `lbu@0x0c19` | `andi(0x1)` |
| `HwDiagGetSecondChangeCeState` | R | 6 | `lbu@0x0c0e` | `andi(0x1)` |
| `HwDiagGetSegSynchroSymbNum` | R | 5 | `lbu@0x0c1a` | - |
| `HwDiagGetSigDetectData` | RW | 32 | `lw@0x0c18`, `sb@0x0006`, `sb@0x0000`, `sb@0x0007` | `ext(lsb=16,w=1)`, `ext(lsb=24,w=1)`, `ext(lsb=24,w=1)`, `ext(lsb=8,w=6)` |
| `HwDiagGetSyncErrPwr` | R | 5 | `lbu@0x0c43` | - |
| `HwDiagGetThirdChangeCeState` | R | 6 | `lbu@0x0c0d` | `andi(0x1)` |
| `HwDiagGet_FFT_IFFT_Overflow` | RW | 12 | `lw@0x0c1c`, `sb@0x0000`, `sb@0x0000` | `ext(lsb=2,w=1)`, `ext(lsb=3,w=1)` |
| `HwDiagReadAvgWatchPwr` | R | 5 | `lw@0x0c78` | - |
| `HwDiagReadBsTone1Idx` | RW | 12 | `lw@0x0c80`, `sh@0x0000`, `sh@0x0000` | `andi(0xfff)`, `ext(lsb=16,w=12)` |
| `HwDiagReadBsTone2Idx` | RW | 12 | `lw@0x0c8c`, `sh@0x0000`, `sh@0x0000` | `andi(0xfff)`, `ext(lsb=16,w=12)` |
| `HwDiagReadBswapErrp` | RW | 11 | `lw@0x0c84`, `sw@0x0000`, `lw@0x0c88`, `sw@0x0000` (+4) | - |
| `HwDiagReadDiagRam` | RW | 10 | `sh@0x0c3a`, `lw@0x0c3c` | - |
| `HwDiagReadDpsk` | R | 14 | `lbu@0x0c1b`, `lbu@0x0c1b` | `ext(lsb=3,w=3)`, `andi(0x7)` |
| `HwDiagReadINSDetectData` | RW | 28 | `lw@0x0c6c`, `sh@0x0006`, `sb@0x0000`, `sh@0x0002` (+1) | `ext(lsb=16,w=12)`, `andi(0x1)`, `ext(lsb=4,w=12)`, `ext(lsb=1,w=1)` |
| `HwDiagReadINSStoreData` | R | 5 | `lw@0x0c74` | - |
| `HwDiagRxBitSwapDis` | W | 5 | `sb@0x0c05` | - |
| `HwDiagRxBitSwapEn` | W | 10 | `sb@0x0c01`, `sb@0x0c00`, `sb@0x0c05` | - |
| `HwDiagRxBitSwapL2ExitEn` | W | 11 | `sb@0x0c01`, `sb@0x0c00`, `sb@0x0c06`, `sb@0x0c05` | - |
| `HwDiagRxBitSwapOk` | R | 6 | `lbu@0x0c05` | `andi(0x1)` |
| `HwDiagRxL2ExitOk` | R | 6 | `lbu@0x0c06` | `andi(0x1)` |
| `HwDiagRxSosEn` | W | 8 | `sb@0x0c01`, `sb@0x0c04` | - |
| `HwDiagRxSosOk` | R | 6 | `lbu@0x0c04` | `andi(0x1)` |
| `HwDiagSecondChangeCe` | W | 8 | `sh@0x0c10`, `sb@0x0c0e` | - |
| `HwDiagSetAutoBSwapTh` | W | 6 | `sb@0x0c7e` | - |
| `HwDiagSetAutoUpdErrpThresh3` | W | 8 | `sh@0x0caa`, `sh@0x0ca8` | - |
| `HwDiagSetAutoUpdErrpThresh4` | W | 8 | `sh@0x0cae`, `sh@0x0cac` | - |
| `HwDiagSetAvgErrpThresh` | W | 8 | `sh@0x0cb2`, `sh@0x0cb0` | - |
| `HwDiagSetAvgErrpThreshPlt` | W | 8 | `sw@0x0cb4` | - |
| `HwDiagSetAvgFactorSel` | W | 6 | `sb@0x0c38` | `andi(0x7)` |
| `HwDiagSetAvgWatchPwrEn` | W | 6 | `sb@0x0c40` | `andi(0x1)` |
| `HwDiagSetCtrlAddr` | W | 6 | `sh@0x0c3a` | - |
| `HwDiagSetDiagMode` | W | 6 | `sb@0x0c39` | `andi(0xf)` |
| `HwDiagSetErrRptFextNum` | W | 19 | `sb@0x0cbe` | `andi(0x156)` |
| `HwDiagSetErrThresh` | W | 6 | `sh@0x0c2a` | `andi(0x7ff)` |
| `HwDiagSetErrpAvgEn` | W | 6 | `sb@0x0c99` | `andi(0x1)` |
| `HwDiagSetErrpDataFormat` | W | 6 | `sb@0x0c42` | - |
| `HwDiagSetFEQUpdPltThres` | W | 8 | `sw@0x0ca4` | - |
| `HwDiagSetFEQUpdThres` | W | 8 | `sh@0x0ca2`, `sh@0x0ca0` | - |
| `HwDiagSetFEQUpdateDataEn` | W | 6 | `sb@0x0c9b` | `andi(0x1)` |
| `HwDiagSetFEQUpdateSyncEn` | W | 6 | `sb@0x0c9a` | `andi(0x1)` |
| `HwDiagSetGvtErrVectorResolution` | W | 6 | `sb@0x0cc1` | - |
| `HwDiagSetGvtOpSynchro3Rst` | W | 6 | `sb@0x0cd9` | - |
| `HwDiagSetGvtPilotSeqDetectDbg` | RW | 11 | `lbu@0x0cd3`, `sb@0x0cd3` | `andi(0xfb)` |
| `HwDiagSetGvtPilotSeqLength` | W | 6 | `sh@0x0cc8` | - |
| `HwDiagSetGvtRxShowtimeEn` | W | 6 | `sb@0x0cd8` | - |
| `HwDiagSetGvtSscN` | W | 6 | `sh@0x0cd4` | - |
| `HwDiagSetGvtStStartSsc` | W | 6 | `sh@0x0cda` | - |
| `HwDiagSetGvtSyncDetect` | W | 6 | `sb@0x0cbf` | - |
| `HwDiagSetGvtSyncOffset` | W | 6 | `sb@0x0cc3` | - |
| `HwDiagSetGvtSyncReDetect` | W | 6 | `sb@0x0cbc` | - |
| `HwDiagSetGvtSyncSymNum` | W | 6 | `sh@0x0cf2` | `andi(0x1ff)` |
| `HwDiagSetGvtSyncThresh` | W | 6 | `sb@0x0cbd` | - |
| `HwDiagSetGvtSynchroDetect` | W | 6 | `sb@0x0cc0` | - |
| `HwDiagSetGvtTxBreak` | W | 6 | `sb@0x0cc2` | - |
| `HwDiagSetGvtUsPilotInv` | W | 6 | `sb@0x0cef` | - |
| `HwDiagSetINSAvgErrpEn` | W | 6 | `sb@0x0c63` | `andi(0x1)` |
| `HwDiagSetINSAvgErrpThresh` | W | 6 | `sb@0x0c62` | `andi(0x7)` |
| `HwDiagSetINSErrpThresh` | W | 8 | `sh@0x0c5a`, `sh@0x0c58` | - |
| `HwDiagSetINSErrpThresh3` | W | 6 | `sh@0x0c5e` | - |
| `HwDiagSetINSHoldAvgErrpEn` | W | 6 | `sb@0x0c9d` | `andi(0x1)` |
| `HwDiagSetINSHoldFeqEn` | W | 6 | `sb@0x0c9f` | `andi(0x1)` |
| `HwDiagSetINSHoldPllEn` | W | 6 | `sb@0x0c9e` | `andi(0x1)` |
| `HwDiagSetINSINPThresh` | W | 90 | `sh@0x0c66`, `sh@0x0c5a`, `sh@0x0c58`, `sh@0x0ca2` (+11) | `sll(1)`, `sll(5)`, `ori(0x851f)`, `andi(0xfff)`, `ori(0x851f)` |
| `HwDiagSetINSToneThresh` | W | 6 | `sh@0x0c66` | `andi(0xfff)` |
| `HwDiagSetIntPeriod` | W | 6 | `sb@0x0c0b` | - |
| `HwDiagSetIntPeriodSF` | W | 6 | `sb@0x0c0a` | `andi(0x7)` |
| `HwDiagSetLeFlagUpdEn` | W | 6 | `sb@0x0c98` | `andi(0x1)` |
| `HwDiagSetNewErrpCoeff` | W | 6 | `sb@0x0c45` | `andi(0x1)` |
| `HwDiagSetNewErrpEn` | W | 6 | `sb@0x0c47` | `andi(0x1)` |
| `HwDiagSetNewErrpScale` | W | 6 | `sb@0x0c46` | `andi(0x3)` |
| `HwDiagSetPreINSToneThresh` | W | 8 | `sh@0x0c6a`, `sh@0x0c68` | `andi(0xfff)`, `andi(0xfff)` |
| `HwDiagSetRvbMatchType` | W | 6 | `sb@0x0c29` | - |
| `HwDiagSetRxPHYROLRPadDis` | W | 5 | `sb@0x0cea` | - |
| `HwDiagSetRxPHYROLRPadSymbCnt` | W | 8 | `sb@0x0ceb`, `sb@0x0cea` | - |
| `HwDiagSetSymgenAutoBreak` | W | 10 | `sb@0x0cb9`, `sb@0x0cba`, `sb@0x0cbb` | - |
| `HwDiagSetSyncDetNum` | W | 6 | `sb@0x0c02` | `andi(0x3)` |
| `HwDiagSetSyncErrPwr` | W | 6 | `sb@0x0c43` | - |
| `HwDiagThirdChangeCe` | W | 8 | `sh@0x0c16`, `sb@0x0c0d` | - |

## `HwRxTPSTC*` (18 fonksiyon)

| Fonksiyon | R/W | Komut | Ofsetler (`op@0xoff`) | Bit-Field / Maske |
| :--- | :--- | ---: | :--- | :--- |
| `HwRxTPSTCAtmBitRev` | RW | 13 | `lw@0x1080`, `sw@0x1080` | - |
| `HwRxTPSTCAtmCellEn` | RW | 14 | `lw@0x1080`, `sw@0x1080` | - |
| `HwRxTPSTCDecoderErrorCounterEn` | RW | 14 | `lw@0x1080`, `sw@0x1080` | - |
| `HwRxTPSTCGetAtmAllCellCnt` | RW | 10 | `lw@0x1094`, `sh@0x0002`, `sh@0x0000` | `srl(16)` |
| `HwRxTPSTCGetAtmAnomaly` | RW | 36 | `lw@0x1088`, `sb@0x0000`, `sb@0x0000`, `sb@0x0000` | `andi(0x1)`, `andi(0x1)`, `andi(0x1)` |
| `HwRxTPSTCGetAtmCellDeliState` | R | 9 | `lw@0x1088` | `andi(0xf)` |
| `HwRxTPSTCGetAtmCellEn` | R | 5 | `lw@0x1080` | `ext(lsb=24,w=1)` |
| `HwRxTPSTCGetAtmErrHecCnt` | RW | 10 | `lw@0x109c`, `sh@0x0002`, `sh@0x0000` | `srl(16)` |
| `HwRxTPSTCGetAtmErrIdleCnt` | RW | 10 | `lw@0x10a0`, `sh@0x0002`, `sh@0x0000` | `srl(16)` |
| `HwRxTPSTCGetAtmErrUsrCnt` | RW | 10 | `lw@0x10a4`, `sh@0x0002`, `sh@0x0000` | `srl(16)` |
| `HwRxTPSTCGetAtmPtiCnt` | RW | 10 | `lw@0x10a8`, `sh@0x0002`, `sh@0x0000` | `srl(16)` |
| `HwRxTPSTCGetAtmStateCnt` | RW | 22 | `lw@0x1090`, `sb@0x0003`, `sb@0x0001`, `sb@0x0002` (+2) | `srl(8)`, `srl(16)`, `srl(24)`, `srl(8)` |
| `HwRxTPSTCGetAtmUsrCellCnt` | RW | 10 | `lw@0x1098`, `sh@0x0002`, `sh@0x0000` | `srl(16)` |
| `HwRxTPSTCGetMode` | R | 5 | `lbu@0x1083` | `andi(0x3)` |
| `HwRxTPSTCGetPtmSyncState` | R | 10 | `lw@0x1088` | `andi(0x3)` |
| `HwRxTPSTCRegTest` | RW | 46 | `lw@0x1080`, `sw@0x1080`, `lw@0x1084`, `sw@0x1084` (+4) | `andi(0x3)`, `andi(0x11)` |
| `HwRxTPSTCSetMode` | RW | 10 | `lw@0x1080`, `sw@0x1080` | `andi(0x3)` |
| `HwRxTPSTCSetModeSlt` | RW | 11 | `lw@0x1080`, `sw@0x1080` | `sll(30)` |

## `HwTxTPSTC*` (11 fonksiyon)

| Fonksiyon | R/W | Komut | Ofsetler (`op@0xoff`) | Bit-Field / Maske |
| :--- | :--- | ---: | :--- | :--- |
| `HwTxTPSTCAtmBitRev` | RW | 13 | `lw@0x0f00`, `sw@0x0f00` | - |
| `HwTxTPSTCGetAtmCellCnt` | RW | 27 | `lw@0x0f08`, `lhu@0x0f0a`, `sh@0x0000`, `lhu@0x0f08` (+1) | - |
| `HwTxTPSTCGetPtmErrorCnt` | R | 5 | `lw@0x0f28` | - |
| `HwTxTPSTCGetPtmNormalCnt` | R | 5 | `lw@0x0f24` | - |
| `HwTxTPSTCPtmBitRev` | RW | 13 | `lw@0x0f00`, `sw@0x0f00` | - |
| `HwTxTPSTCPtmDataBitRev` | RW | 13 | `lw@0x0f00`, `sw@0x0f00` | - |
| `HwTxTPSTCPtmFcsBitRev` | RW | 13 | `lw@0x0f00`, `sw@0x0f00` | - |
| `HwTxTPSTCRegTest` | RW | 45 | `lw@0x0f00`, `sw@0x0f00`, `sw@0x0f14`, `lw@0x0f00` (+3) | `andi(0x3)`, `andi(0x1)` |
| `HwTxTPSTCSetAtmCell` | RW | 11 | `lw@0x0f2c`, `sw@0x0f2c` | `andi(0x1)`, `sll(8)` |
| `HwTxTPSTCSetMode` | RW | 10 | `lw@0x0f00`, `sw@0x0f00` | `andi(0x3)` |
| `HwTxTPSTCSetMostsigbyte` | W | 6 | `sb@0x0f00` | - |

## `HwAfeCmd*` (2 fonksiyon)

| Fonksiyon | R/W | Komut | Ofsetler (`op@0xoff`) | Bit-Field / Maske |
| :--- | :--- | ---: | :--- | :--- |
| `HwAfeCmdDoneFlag` | R | 31 | `lw@0x0814`, `lw@0x0814` | `andi(0x1)`, `ext(lsb=8,w=1)` |
| `HwAfeCmdSetAfe` | - | 5 | - | - |

## `HwGdma*` (8 fonksiyon)

| Fonksiyon | R/W | Komut | Ofsetler (`op@0xoff`) | Bit-Field / Maske |
| :--- | :--- | ---: | :--- | :--- |
| `HwGdmaGetDoneint` | R | 6 | `lw@0x0204` | `andi(0x1)` |
| `HwGdmaGetFinSts` | R | 6 | `lw@0x02a8` | `andi(0x1)` |
| `HwGdmaSetCT0` | W | 24 | `sw@0x0000` | `sll(16)`, `sll(7)`, `ori(0x2)`, `andi(0x80)`, `andi(0x1)` |
| `HwGdmaSetCT1` | W | 24 | `sw@0x0000` | `andi(0x3f)`, `andi(0x3f)`, `sll(8)`, `sll(16)`, `andi(0x1)` |
| `HwGdmaSetDA` | W | 9 | `sw@0x0000` | `sll(4)` |
| `HwGdmaSetDisable` | W | 11 | `sw@0x0000`, `sw@0x0004`, `sw@0x0008`, `sw@0x000c` | `sll(4)` |
| `HwGdmaSetDoneinit` | W | 7 | `sw@0x0204` | - |
| `HwGdmaSetSA` | W | 8 | `sw@0x0000` | `sll(4)` |
