# Imports del EBOOT (NPJH50465 v1.01) frente al HLE de psprecomp-diva

Generado con `python scripts/nidcov.py`. ✅ = ya implementado en el runtime, ❌ = falta.

**Cobertura total: 223/265 (84%)**

| Biblioteca | Implementadas |
|---|---|
| sceCtrl | 2/2 |
| sceDisplay | 5/6 |
| sceDmac | 1/1 |
| sceGe_user | 6/6 |
| sceImpose | 0/1 |
| IoFileMgrForUser | 18/19 |
| Kernel_Library | 6/10 |
| LoadExecForUser | 2/2 |
| ModuleMgrForUser | 5/7 |
| StdioForUser | 3/3 |
| SysMemUserForUser | 5/6 |
| ThreadManForUser | 41/46 |
| UtilsForUser | 5/5 |
| sceSuspendForUser | 5/5 |
| sceMp3 | 16/18 |
| sceAudio | 12/12 |
| sceUmdUser | 7/8 |
| sceMpeg | 26/31 |
| scePspNpDrm_user | 0/3 |
| sceNet | 3/3 |
| sceNetAdhoc | 2/2 |
| sceNetAdhocctl | 10/10 |
| sceNetAdhocMatching | 9/9 |
| scePower | 2/9 |
| sceRtc | 3/8 |
| sceUtility | 22/26 |
| sceVaudio | 3/3 |
| sceWlanDrv | 1/1 |
| InterruptManager | 3/3 |

## sceCtrl (2/2)

| NID | Nombre | Estado |
|---|---|---|
| `0x1F4011E6` | sceCtrlSetSamplingMode | ✅ |
| `0x3A622550` | sceCtrlPeekBufferPositive | ✅ |

## sceDisplay (5/6)

| NID | Nombre | Estado |
|---|---|---|
| `0x0E20F177` | sceDisplaySetMode | ✅ |
| `0x289D82FE` | sceDisplaySetFrameBuf | ✅ |
| `0x984C27E7` | sceDisplayWaitVblankStart | ✅ |
| `0x9C6EAAD7` | sceDisplayGetVcount | ✅ |
| `0x46F186C3` | sceDisplayWaitVblankStartCB | ✅ |
| `0x4D4E10EC` | sceDisplayIsVblank | ❌ |

## sceDmac (1/1)

| NID | Nombre | Estado |
|---|---|---|
| `0x617F3FE6` | sceDmacMemcpy | ✅ |

## sceGe_user (6/6)

| NID | Nombre | Estado |
|---|---|---|
| `0xB287BD61` | sceGeDrawSync | ✅ |
| `0xE47E40E4` | sceGeEdramGetAddr | ✅ |
| `0x05DB22CE` | sceGeUnsetCallback | ✅ |
| `0x1F6752AD` | sceGeEdramGetSize | ✅ |
| `0xA4FC06A4` | sceGeSetCallback | ✅ |
| `0xAB49E76A` | sceGeListEnQueue | ✅ |

## sceImpose (0/1)

| NID | Nombre | Estado |
|---|---|---|
| `0x36AA6E91` | sceImposeSetLanguageMode | ❌ |

## IoFileMgrForUser (18/19)

| NID | Nombre | Estado |
|---|---|---|
| `0x42EC03AC` | sceIoWrite | ✅ |
| `0x54F5FB11` | sceIoDevctl | ✅ |
| `0x63632449` | sceIoIoctl | ❌ |
| `0x6A638D83` | sceIoRead | ✅ |
| `0x779103A0` | sceIoRename | ✅ |
| `0x810C4BC3` | sceIoClose | ✅ |
| `0xA0B5A7C2` | sceIoReadAsync | ✅ |
| `0xACE946E8` | sceIoGetstat | ✅ |
| `0xB29DDF9C` | sceIoDopen | ✅ |
| `0xE3EB004C` | sceIoDread | ✅ |
| `0xEB092469` | sceIoDclose | ✅ |
| `0x109F50BC` | sceIoOpen | ✅ |
| `0x27EB27B8` | sceIoLseek | ✅ |
| `0x3251EA56` | sceIoPollAsync | ✅ |
| `0x35DBD746` | sceIoWaitAsyncCB | ✅ |
| `0x55F4717D` | sceIoChdir | ✅ |
| `0x71B19E77` | sceIoLseekAsync | ✅ |
| `0xB293727F` | sceIoChangeAsyncPriority | ✅ |
| `0xE23EEC33` | sceIoWaitAsync | ✅ |

## Kernel_Library (6/10)

| NID | Nombre | Estado |
|---|---|---|
| `0x092968F4` | sceKernelCpuSuspendIntr | ✅ |
| `0xA089ECA4` | sceKernelMemset | ❌ |
| `0xD13BDE95` | _sceKernelCheckThreadStack | ❌ |
| `0x15B6446B` | sceKernelUnlockLwMutex | ✅ |
| `0x1839852A` | sceKernelMemcpy | ❌ |
| `0x1FC64E09` | sceKernelLockLwMutexCB | ✅ |
| `0x293B45B8` | sceKernelGetThreadId | ✅ |
| `0x37431849` | sceKernelTryLockLwMutex_600 | ❌ |
| `0x5F10D406` | sceKernelCpuResumeIntr | ✅ |
| `0xBEA46419` | sceKernelLockLwMutex | ✅ |

## LoadExecForUser (2/2)

| NID | Nombre | Estado |
|---|---|---|
| `0x05572A5F` | sceKernelExitGame | ✅ |
| `0x4AC57943` | sceKernelRegisterExitCallback | ✅ |

## ModuleMgrForUser (5/7)

| NID | Nombre | Estado |
|---|---|---|
| `0x2E0911AA` | sceKernelUnloadModule | ✅ |
| `0xD1FF982A` | sceKernelStopModule | ✅ |
| `0xD8B73127` | sceKernelGetModuleIdByAddress | ✅ |
| `0xF0A26395` | sceKernelGetModuleId | ✅ |
| `0x8F2DF740` | sceKernelStopUnloadSelfModule | ❌ |
| `0x50F0C1EC` | sceKernelStartModule | ✅ |
| `0x977DE386` | sceKernelLoadModule | ❌ |

## StdioForUser (3/3)

| NID | Nombre | Estado |
|---|---|---|
| `0x172D316E` | sceKernelStdin | ✅ |
| `0xA6BAB2E9` | sceKernelStdout | ✅ |
| `0xF78BA90A` | sceKernelStderr | ✅ |

## SysMemUserForUser (5/6)

| NID | Nombre | Estado |
|---|---|---|
| `0x13A5ABEF` | sceKernelPrintf | ✅ |
| `0xF77D77CB` | sceKernelSetCompilerVersion | ✅ |
| `0x1B4217BC` | sceKernelSetCompiledSdkVersion603_605 | ❌ |
| `0x237DBD4F` | sceKernelAllocPartitionMemory | ✅ |
| `0x9D9A5BA1` | sceKernelGetBlockHeadAddr | ✅ |
| `0xB6D61D02` | sceKernelFreePartitionMemory | ✅ |

## ThreadManForUser (41/46)

| NID | Nombre | Estado |
|---|---|---|
| `0x1FB15A32` | sceKernelSetEventFlag | ✅ |
| `0xE81CAF8F` | sceKernelCreateCallback | ✅ |
| `0xE9B3061E` | sceKernelSendMbx | ✅ |
| `0xEDBA5844` | sceKernelDeleteCallback | ✅ |
| `0xEF9E4C70` | sceKernelDeleteEventFlag | ✅ |
| `0xF475845D` | sceKernelStartThread | ✅ |
| `0xF8170FBE` | sceKernelDeleteMutex | ✅ |
| `0x278C0DF5` | sceKernelWaitThreadEnd | ✅ |
| `0x30FD48F0` | sceKernelPollEventFlag | ✅ |
| `0x328C546A` | sceKernelWaitEventFlagCB | ✅ |
| `0x349D6D6C` | sceKernelCheckCallback | ✅ |
| `0x369ED59D` | sceKernelGetSystemTimeLow | ✅ |
| `0x0D81716A` | sceKernelPollMbx | ✅ |
| `0x402FCF22` | sceKernelWaitEventFlag | ✅ |
| `0x446D8DE6` | sceKernelCreateThread | ✅ |
| `0x55C20A00` | sceKernelCreateEventFlag | ✅ |
| `0x60107536` | sceKernelDeleteLwMutex | ✅ |
| `0x68DA9E36` | sceKernelDelayThreadCB | ✅ |
| `0x6B30100F` | sceKernelUnlockMutex | ✅ |
| `0x730ED8BC` | sceKernelReferCallbackStatus | ❌ |
| `0x809CE29B` | sceKernelExitDeleteThread | ✅ |
| `0x812346E4` | sceKernelClearEventFlag | ✅ |
| `0x8125221D` | sceKernelCreateMbx | ✅ |
| `0x86255ADA` | sceKernelDeleteMbx | ✅ |
| `0x9FA03CD3` | sceKernelDeleteThread | ✅ |
| `0xAA73C935` | sceKernelExitThread | ✅ |
| `0x19CFF145` | sceKernelCreateLwMutex | ✅ |
| `0xB011B11F` | sceKernelLockMutex | ✅ |
| `0xB7D098C6` | sceKernelCreateMutex | ✅ |
| `0xCEADEB47` | sceKernelDelayThread | ✅ |
| `0xD6DA4BA1` | sceKernelCreateSema | ✅ |
| `0xEA748E31` | sceKernelChangeCurrentThreadAttr | ✅ |
| `0x28B6489C` | sceKernelDeleteSema | ✅ |
| `0x383F7BCC` | sceKernelTerminateDeleteThread | ✅ |
| `0x3F53E640` | sceKernelSignalSema | ✅ |
| `0x4E3A1105` | sceKernelWaitSema | ✅ |
| `0x58B1F937` | sceKernelPollSema | ✅ |
| `0x64D4540E` | sceKernelReferThreadProfiler | ❌ |
| `0x6D212BAC` | sceKernelWaitSemaCB | ❌ |
| `0x71BC9871` | sceKernelChangeThreadPriority | ✅ |
| `0x8218B4DD` | sceKernelReferGlobalProfiler | ❌ |
| `0x82BC5777` | sceKernelGetSystemTimeWide | ✅ |
| `0x17C1684E` | sceKernelReferThreadStatus | ✅ |
| `0x94AA61EE` | sceKernelGetThreadCurrentPriority | ✅ |
| `0xA66B0120` | sceKernelReferEventFlagStatus | ✅ |
| `0xBC6FEBC5` | sceKernelReferSemaStatus | ❌ |

## UtilsForUser (5/5)

| NID | Nombre | Estado |
|---|---|---|
| `0x71EC4271` | sceKernelLibcGettimeofday | ✅ |
| `0x79D1C3FA` | sceKernelDcacheWritebackAll | ✅ |
| `0x91E4F6A7` | sceKernelLibcClock | ✅ |
| `0x27CC57F0` | sceKernelLibcTime | ✅ |
| `0x3EE30821` | sceKernelDcacheWritebackRange | ✅ |

## sceSuspendForUser (5/5)

| NID | Nombre | Estado |
|---|---|---|
| `0x090CCB3F` | sceKernelPowerTick | ✅ |
| `0x3AEE7261` | sceKernelPowerUnlock | ✅ |
| `0x3E0271D3` | sceKernelVolatileMemLock | ✅ |
| `0xA569E425` | sceKernelVolatileMemUnlock | ✅ |
| `0xEADB1BD7` | sceKernelPowerLock | ✅ |

## sceMp3 (16/18)

| NID | Nombre | Estado |
|---|---|---|
| `0x07EC321A` | sceMp3ReserveMp3Handle | ✅ |
| `0x0DB149F4` | sceMp3NotifyAddStreamData | ✅ |
| `0x2A368661` | sceMp3ResetPlayPosition | ✅ |
| `0x354D27EA` | sceMp3GetSumDecodedSample | ✅ |
| `0x35750070` | sceMp3InitResource | ✅ |
| `0x3C2FA058` | sceMp3TermResource | ✅ |
| `0x3CEF484F` | sceMp3SetLoopNum | ✅ |
| `0x44E07129` | sceMp3Init | ✅ |
| `0x7F696782` | sceMp3GetMp3ChannelNum | ✅ |
| `0x87677E40` | sceMp3GetBitRate | ✅ |
| `0x87C263D1` | sceMp3GetMaxOutputSample | ✅ |
| `0x8F450998` | sceMp3GetSamplingRate | ✅ |
| `0xA703FE0F` | sceMp3GetInfoToAddStreamData | ✅ |
| `0xAE6D2027` | sceMp3GetMPEGVersion | ❌ |
| `0xD021C0FB` | sceMp3Decode | ✅ |
| `0xD0A56296` | sceMp3CheckStreamDataNeeded | ✅ |
| `0xD8F54A51` | sceMp3GetLoopNum | ❌ |
| `0xF5478233` | sceMp3ReleaseMp3Handle | ✅ |

## sceAudio (12/12)

| NID | Nombre | Estado |
|---|---|---|
| `0x136CAF51` | sceAudioOutputBlocking | ✅ |
| `0x13F592BC` | sceAudioOutputPannedBlocking | ✅ |
| `0x5EC81C55` | sceAudioChReserve | ✅ |
| `0x6FC46853` | sceAudioChRelease | ✅ |
| `0x95FD0C2D` | sceAudioChangeChannelConfig | ✅ |
| `0xB011922F` | sceAudioGetChannelRestLength | ✅ |
| `0xB7E1D8E7` | sceAudioChangeChannelVolume | ✅ |
| `0xCB2E439E` | sceAudioSetChannelDataLen | ✅ |
| `0xE2D56B2D` | sceAudioOutputPanned | ✅ |
| `0x01562BA3` | sceAudioOutput2Reserve | ✅ |
| `0x2D53F36E` | sceAudioOutput2OutputBlocking | ✅ |
| `0x43196845` | sceAudioOutput2Release | ✅ |

## sceUmdUser (7/8)

| NID | Nombre | Estado |
|---|---|---|
| `0x56202973` | sceUmdWaitDriveStatWithTimer | ✅ |
| `0x6AF9B50A` | sceUmdCancelWaitDriveStat | ✅ |
| `0x6B4A146C` | sceUmdGetDriveStat | ✅ |
| `0x8EF08FCE` | sceUmdWaitDriveStat | ✅ |
| `0xAEE7404D` | sceUmdRegisterUMDCallBack | ✅ |
| `0xC6183D47` | sceUmdActivate | ✅ |
| `0x46EBB729` | sceUmdCheckMedium | ✅ |
| `0x4A9E5E29` | sceUmdWaitDriveStatCB | ❌ |

## sceMpeg (26/31)

| NID | Nombre | Estado |
|---|---|---|
| `0x0E3C2E9D` | sceMpegAvcDecode | ✅ |
| `0x0F6C18D7` | sceMpegAvcDecodeDetail | ✅ |
| `0x13407F13` | sceMpegRingbufferDestruct | ✅ |
| `0x167AFD9E` | sceMpegInitAu | ✅ |
| `0x211A057C` | sceMpegAvcQueryYCbCrSize | ❌ |
| `0x21FF80E4` | sceMpegQueryStreamOffset | ✅ |
| `0x37295ED8` | sceMpegRingbufferConstruct | ✅ |
| `0x42560F23` | sceMpegRegistStream | ✅ |
| `0x4571CC64` | sceMpegAvcDecodeFlush | ✅ |
| `0x591A4AA2` | sceMpegUnRegistStream | ✅ |
| `0x606A4649` | sceMpegDelete | ✅ |
| `0x611E9E11` | sceMpegQueryStreamSize | ✅ |
| `0x67179B1B` | sceMpegAvcInitYCbCr | ❌ |
| `0x682A619B` | sceMpegInit | ✅ |
| `0x707B7629` | sceMpegFlushAllStream | ✅ |
| `0x740FCCD1` | sceMpegAvcDecodeStop | ✅ |
| `0x800C44DF` | sceMpegAtracDecode | ✅ |
| `0x874624D6` | sceMpegFinish | ✅ |
| `0xA11C7026` | sceMpegAvcDecodeMode | ❌ |
| `0xA780CF7E` | sceMpegMallocAvcEsBuf | ✅ |
| `0xB240A59E` | sceMpegRingbufferPut | ✅ |
| `0xB5F6DC87` | sceMpegRingbufferAvailableSize | ✅ |
| `0xC132E22F` | sceMpegQueryMemSize | ✅ |
| `0xCEB870B1` | sceMpegFreeAvcEsBuf | ✅ |
| `0xD7A29F46` | sceMpegRingbufferQueryMemSize | ✅ |
| `0xD8C5F121` | sceMpegCreate | ✅ |
| `0xE1CE83A7` | sceMpegGetAtracAu | ✅ |
| `0xF0EB1125` | sceMpegAvcDecodeYCbCr | ❌ |
| `0xF2930C9C` | sceMpegAvcDecodeStopYCbCr | ❌ |
| `0xF8DCB679` | sceMpegQueryAtracEsSize | ✅ |
| `0xFE246728` | sceMpegGetAvcAu | ✅ |

## scePspNpDrm_user (0/3)

| NID | Nombre | Estado |
|---|---|---|
| `0x08D98894` | sceNpDrmEdataSetupKey | ❌ |
| `0x9B745542` | sceNpDrmClearLicenseeKey | ❌ |
| `0xA1336091` | sceNpDrmSetLicenseeKey | ❌ |

## sceNet (3/3)

| NID | Nombre | Estado |
|---|---|---|
| `0x281928A9` | sceNetTerm | ✅ |
| `0x39AF39A6` | sceNetInit | ✅ |
| `0x89360950` | sceNetEtherNtostr | ✅ |

## sceNetAdhoc (2/2)

| NID | Nombre | Estado |
|---|---|---|
| `0xA62C6F57` | sceNetAdhocTerm | ✅ |
| `0xE1D621D7` | sceNetAdhocInit | ✅ |

## sceNetAdhocctl (10/10)

| NID | Nombre | Estado |
|---|---|---|
| `0x08FFF7A0` | sceNetAdhocctlScan | ✅ |
| `0x20B317A0` | sceNetAdhocctlAddHandler | ✅ |
| `0x34401D65` | sceNetAdhocctlDisconnect | ✅ |
| `0x6402490B` | sceNetAdhocctlDelHandler | ✅ |
| `0x75ECD386` | sceNetAdhocctlGetState | ✅ |
| `0x81AEE1BE` | sceNetAdhocctlGetScanInfo | ✅ |
| `0x9D689E13` | sceNetAdhocctlTerm | ✅ |
| `0xDED9D28E` | sceNetAdhocctlGetParameter | ✅ |
| `0xE162CB14` | sceNetAdhocctlGetPeerList | ✅ |
| `0xE26F226E` | sceNetAdhocctlInit | ✅ |

## sceNetAdhocMatching (9/9)

| NID | Nombre | Estado |
|---|---|---|
| `0x2A2A1E07` | sceNetAdhocMatchingInit | ✅ |
| `0x32B156B3` | sceNetAdhocMatchingStop | ✅ |
| `0x5E3D4B79` | sceNetAdhocMatchingSelectTarget | ✅ |
| `0x7945ECDA` | sceNetAdhocMatchingTerm | ✅ |
| `0x8F58BEDF` | sceNetAdhocMatchingCancelTargetWithOpt | ✅ |
| `0x93EF3843` | sceNetAdhocMatchingStart | ✅ |
| `0xCA5EDA6F` | sceNetAdhocMatchingCreate | ✅ |
| `0xF16EAF4F` | sceNetAdhocMatchingDelete | ✅ |
| `0xF79472D7` | sceNetAdhocMatchingSendData | ✅ |

## scePower (2/9)

| NID | Nombre | Estado |
|---|---|---|
| `0x04B7766E` | scePowerRegisterCallback | ✅ |
| `0x469989AD` | scePower_469989AD | ❌ |
| `0xAC32C9CC` | scePowerRequestSuspend | ❌ |
| `0xDFA8BAF8` | scePowerUnregisterCallback | ✅ |
| `0x0AFD0D8B` | scePowerIsBatteryExist | ❌ |
| `0x2085D15D` | scePowerGetBatteryLifePercent | ❌ |
| `0x843FBF43` | scePowerSetCpuClockFrequency | ❌ |
| `0x87440F5E` | scePowerIsPowerOnline | ❌ |
| `0xEA382A27` | scePowerGetPllClockFrequencyFloat | ❌ |

## sceRtc (3/8)

| NID | Nombre | Estado |
|---|---|---|
| `0x011F03C1` | sceRtcGetAccumulativeTime | ✅ |
| `0x1909C99B` | sceRtcSetTime64_t | ❌ |
| `0x3F7AD767` | sceRtcGetCurrentTick | ❌ |
| `0x6FF40ACC` | sceRtcGetTick | ❌ |
| `0x779242A2` | sceRtcConvertLocalTimeToUTC | ❌ |
| `0x7D1FBED3` | sceRtcSetAlarmTick | ❌ |
| `0xE1C93E47` | sceRtcGetTime64_t | ✅ |
| `0xE7C27D1B` | sceRtcGetCurrentClockLocalTime | ✅ |

## sceUtility (22/26)

| NID | Nombre | Estado |
|---|---|---|
| `0x0251B134` | sceUtilityScreenshotInitStart | ✅ |
| `0x24AC31EB` | sceUtilityGamedataInstallInitStart | ❌ |
| `0x2A2B3DE0` | sceUtilityLoadModule | ✅ |
| `0x2AD8E239` | sceUtilityMsgDialogInitStart | ✅ |
| `0x32E32DCB` | sceUtilityGamedataInstallShutdownStart | ❌ |
| `0x3DFAEBA9` | sceUtilityOskShutdownStart | ✅ |
| `0x4AECD179` | sceUtilityGamedataInstallUpdate | ❌ |
| `0x4B85C861` | sceUtilityOskUpdate | ✅ |
| `0x4DB1E739` | sceUtilityNetconfInitStart | ✅ |
| `0x50C4CD57` | sceUtilitySavedataInitStart | ✅ |
| `0x6332AA39` | sceUtilityNetconfGetStatus | ✅ |
| `0x67AF3428` | sceUtilityMsgDialogShutdownStart | ✅ |
| `0x8874DBE0` | sceUtilitySavedataGetStatus | ✅ |
| `0x91E70E35` | sceUtilityNetconfUpdate | ✅ |
| `0x95FC253B` | sceUtilityMsgDialogUpdate | ✅ |
| `0x9790B33C` | sceUtilitySavedataShutdownStart | ✅ |
| `0x9A1C91D7` | sceUtilityMsgDialogGetStatus | ✅ |
| `0xAB083EA9` | sceUtilityScreenshotUpdate | ✅ |
| `0xB57E95D9` | sceUtilityGamedataInstallGetStatus | ❌ |
| `0xD4B95FFB` | sceUtilitySavedataUpdate | ✅ |
| `0xD81957B7` | sceUtilityScreenshotGetStatus | ✅ |
| `0xE49BFE92` | sceUtilityUnloadModule | ✅ |
| `0xF3F76017` | sceUtilityOskGetStatus | ✅ |
| `0xF6269B82` | sceUtilityOskInitStart | ✅ |
| `0xF88155F6` | sceUtilityNetconfShutdownStart | ✅ |
| `0xF9E0008C` | sceUtilityScreenshotShutdownStart | ✅ |

## sceVaudio (3/3)

| NID | Nombre | Estado |
|---|---|---|
| `0x03B6807D` | sceVaudioChReserve | ✅ |
| `0x67585DFD` | sceVaudioChRelease | ✅ |
| `0x8986295E` | sceVaudioOutputBlocking | ✅ |

## sceWlanDrv (1/1)

| NID | Nombre | Estado |
|---|---|---|
| `0x0C622081` | sceWlanGetEtherAddr | ✅ |

## InterruptManager (3/3)

| NID | Nombre | Estado |
|---|---|---|
| `0xCA04A2B9` | sceKernelRegisterSubIntrHandler | ✅ |
| `0xD61E6961` | sceKernelReleaseSubIntrHandler | ✅ |
| `0xFB8E22EC` | sceKernelEnableSubIntr | ✅ |

