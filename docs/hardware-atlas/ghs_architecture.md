# G.994.1 (GHS) El Sıkışma Modülü Mimarisi (`Ghs*`)

- **Toplam `Ghs*` fonksiyonu:** 177
- **Kullandığı benzersiz `Hw*` fonksiyonu:** 112
- **Diğer modül çağrısı (benzersiz):** 34

## `GhsEntry()` — Üst Katman Vtable Bağlantıları

- `GhsSwReset`
- `GhsHwReset`
- `GhsQuery`
- `GhsSet`
- `GhsStateRtsLog`
- `GhsStateReset`
- `GhsCiCmdInit`
- `GhsStaticParamReset`

## En Çok Kullanılan `Hw*` Donanım Çağrıları

| `Hw*` Fonksiyonu | Çağıran `Ghs*` Sayısı |
| :--- | ---: |
| `HwSymGenSignal` | 13 |
| `HwDiagReadDiagRam` | 10 |
| `HwDiagSetDiagMode` | 10 |
| `HwSymGenClrFifo` | 10 |
| `HwQamSetIfftInWatchTone` | 8 |
| `HwFeqWatchToneCtrl1` | 8 |
| `HwSysSetDmtIntMask` | 7 |
| `HwSymGenQuiet` | 7 |
| `HwDiagDpsk` | 7 |
| `HwFeqWatchToneCtrl2` | 7 |
| `HwFeqWatchToneCtrl3` | 7 |
| `HwFeqSetPilot1Index` | 6 |
| `HwDiagB43ToneIndexCfg` | 6 |
| `HwRxFltrReset` | 5 |
| `HwTxFltrSetGain` | 5 |
| `HwDiagGetDiagMode` | 4 |
| `HwPll` | 4 |
| `HwDiagSetIntPeriod` | 4 |
| `HwFeqSetOpMode` | 4 |
| `HwFeqSetPilotNum` | 4 |
| `HwFeqUCalc` | 4 |
| `HwPllFORMAT` | 4 |
| `HwQamTxTblWrite` | 4 |
| `HwAfeGetEcType` | 3 |
| `HwAfeSetTxUpShiftFactor` | 3 |
| `HwAfeAdjustVcxo` | 3 |
| `HwPllHoldOver` | 3 |
| `HwFeqWatchToneCtrl4` | 3 |
| `HwRxFltrGetClipCounter` | 3 |
| `HwSymGenGetFreeDataSize` | 2 |
| `HwSymGenInsertData` | 2 |
| `HwSymGenDpskSym` | 2 |
| `HwAfeGetPaccuDB` | 2 |
| `HwSysSetRxUpdateBandplan` | 2 |
| `HwTxBandSetTxBandTotalToneNum` | 2 |
| `HwSysSetTxTotalToneNum` | 2 |
| `HwSysSetTxIdftPoint` | 2 |
| `HwSysSetTxIfftPoint` | 2 |
| `HwSysSetRxIdftPoint` | 2 |
| `HwSysSetRxFftPoint` | 2 |

## `Ghs*` → Diğer Katmanlar (`TCIf*`, `Vdsl2*`, `Adsl*`, `Rts*`, ...)

| Sembol | Çağıran `Ghs*` Sayısı |
| :--- | ---: |
| `RtsPrint` | 315 |
| `TCIfGetSysParam` | 77 |
| `TCIfInsertTask` | 24 |
| `printk` | 23 |
| `TCIfInterruptHalt` | 17 |
| `memset` | 14 |
| `delay1ms` | 10 |
| `__mulsf3` | 10 |
| `__floatunsisf` | 9 |
| `TCIfGetTaskStatus` | 9 |
| `TCIfClearTaskQueue` | 7 |
| `__subsf3` | 7 |
| `__gesf2` | 7 |
| `TCIfReset` | 6 |
| `__ltsf2` | 6 |
| `TCIfChangeModule` | 6 |
| `t_feq_uthresh` | 6 |
| `__gtsf2` | 4 |
| `TCIfEventNotify` | 4 |
| `__addsf3` | 4 |
| `RtsLog` | 4 |
| `FcsCalc` | 4 |
| `memcpy` | 3 |
| `GetDBValue` | 3 |
| `__eqsf2` | 2 |
| `cmd_reg_add` | 1 |
| `SYSRESET` | 1 |
| `__lesf2` | 1 |
| `RtsInsertEvent` | 1 |
| `TCIfInsertState` | 1 |
| `__fixunssfsi` | 1 |
| `__floatsidf` | 1 |
| `__divdf3` | 1 |
| `__fixunsdfsi` | 1 |

## En Büyük 35 `Ghs*` Fonksiyonu

| Fonksiyon | Komut Sayısı | Başlıca Çağrılar |
| :--- | ---: | :--- |
| `GhsRTonesReq` | 1701 | `TCIfGetSysParam`, `__subsf3`, `__floatunsisf`, `__addsf3`, `__mulsf3` (+40) |
| `GhsShowFarendName` | 1053 | `TCIfGetSysParam`, `GhsGetParam`, `RtsPrint`, `TCIfInterruptHalt`, `TCIfReset` (+1) |
| `GhsReset` | 918 | `TCIfGetSysParam`, `memset`, `RtsPrint`, `GhsVendorIdReset`, `GhsMsgQReset` (+5) |
| `GhsRSilent1` | 575 | `TCIfGetSysParam`, `HwSymGenQuiet`, `TCIfGetTaskStatus`, `HwFeqSetOpMode`, `GhsGetLoopLen` (+23) |
| `.text.GhsSPar1Parse` | 522 | `RtsPrint` |
| `GhsRxMsg` | 517 | `TCIfGetSysParam`, `RtsPrint`, `GhsUnknownMsgType`, `GhsFcsErrorType`, `GhsRxQDelete` (+9) |
| `.text.GhsMsgEncode` | 514 | `TCIfGetSysParam`, `.text.GhsAddMsg`, `TCIfInterruptHalt`, `RtsPrint`, `GhsMsgDefaultCL` (+2) |
| `GhsRIssue2Loopmea` | 491 | `TCIfGetSysParam`, `HwDiagGetDiagMode`, `GhsSelectRxAfeGain`, `__floatunsisf`, `__mulsf3` (+18) |
| `GhsRDmtLoopmea` | 480 | `TCIfGetSysParam`, `GhsSelectRxAfeGain`, `HwSymGenToneReq`, `__mulsf3`, `__floatunsisf` (+19) |
| `GhsRActReq` | 440 | `TCIfGetSysParam`, `HwDiagGetDiagMode`, `HwTxFltrSetGain`, `HwDiagDpsk`, `HwDiagSetDiagMode` (+20) |
| `GhsRSilent0` | 439 | `TCIfGetSysParam`, `GhsTxQEmpty`, `GhsDpskMsgTx`, `HwSymGenQuiet`, `RtsPrint` (+11) |
| `GhsMsgParseTask` | 431 | `RtsPrint`, `.text.GhsSPar1Parse`, `GhsRunAdsl2FarIdDb`, `TCIfGetSysParam`, `GhsShowFarendName` (+1) |
| `.text.GhsG993_2_InitSet` | 398 | `TCIfGetSysParam`, `RtsPrint`, `memset`, `.text.GhsAddMsg` |
| `GhsStateReset` | 387 | `TCIfGetSysParam`, `GhsStateInit`, `GhsRtsReset`, `RtsPrint`, `GhsSwReset` (+5) |
| `.text.GhsPSDMask` | 384 | `TCIfGetSysParam`, `RtsPrint`, `.text.GhsAddMsg` |
| `.text.GhsUS0Annexa` | 358 | `TCIfGetSysParam`, `RtsPrint`, `.text.GhsAddMsg` |
| `GhsStateInit` | 341 | `TCIfGetSysParam`, `TCIfInsertState`, `GhsRInit`, `GhsRSelftest`, `GhsIdle` (+20) |
| `GhsRHsclr` | 330 | `TCIfGetSysParam`, `GhsDpskMsgTx`, `GhsDpskRx`, `GhsRxQEmpty`, `GhsRxQDelete` (+10) |
| `GhsTerminate` | 320 | `TCIfGetSysParam`, `HwAfeGetPaccu`, `HwAfeGetPaccuDB`, `HwAfeRxGetGain`, `RtsPrint` (+9) |
| `.text.GhsDsATMTPSTC0` | 301 | `RtsPrint`, `.text.GhsAddMsg` |
| `.text.GhsUsATMTPSTC0` | 297 | `RtsPrint`, `.text.GhsAddMsg` |
| `GhsRTone1` | 270 | `TCIfGetSysParam`, `HwSymGenDpskSym`, `GhsDpskRx`, `GhsHwFilterReset`, `RtsPrint` (+11) |
| `GhsSymDetA43` | 268 | `TCIfGetSysParam`, `HwDiagReadDiagRam`, `RtsPrint`, `TCIfInterruptHalt` |
| `GhsRxQAdd` | 262 | `FcsCalc`, `RtsPrint` |
| `GhsTxTabSetInit` | 253 | `TCIfGetSysParam`, `memset`, `__floatsidf`, `__divdf3`, `__fixunsdfsi` (+3) |
| `.text.GhsProfileSet` | 250 | `RtsPrint`, `.text.GhsAddMsg` |
| `GhsAdsl2MsgInit` | 248 | `TCIfGetSysParam`, `memset`, `RtsPrint`, `memcpy` |
| `.text.GhsDsPMSTC0` | 245 | `RtsPrint`, `TCIfGetSysParam`, `.text.GhsAddMsg` |
| `GhsMsgResend` | 237 | `RtsPrint`, `GhsShortMsgSend`, `GhsReqRtxSend`, `GhsClSend`, `GhsMsSend` (+1) |
| `.text.GhsCELength` | 234 | `RtsPrint`, `.text.GhsAddMsg` |
| `GhsMsgDefaultCL` | 231 | `TCIfGetSysParam`, `memset`, `RtsPrint` |
| `GhsGetLoopLen` | 221 | `TCIfGetSysParam`, `HwAfeGetPaccuDB`, `HwAfeGetEcType`, `RtsPrint` |
| `GhsHwFilterReset` | 205 | `HwTxFltrAllPass`, `HwTxFltrUpSample`, `RtsPrint`, `HwTxFltrReset`, `HwRxFltrReset` (+2) |
| `GhsVdsl2MsgInit` | 204 | `TCIfGetSysParam`, `memset`, `memcpy`, `RtsPrint` |
| `.text.GhsBandsDs` | 199 | `printk`, `RtsPrint`, `.text.GhsAddMsg` |
