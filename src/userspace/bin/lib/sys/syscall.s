; Syscall ids
const SyscallIdExit 0
const SyscallIdGetPid 1
const SyscallIdArgc 2
const SyscallIdArgvN 3
const SyscallIdFork 4
const SyscallIdExec 5
const SyscallIdWaitPid 6
const SyscallIdGetPidPath 7
const SyscallIdGetPidState 8
const SyscallIdGetAllCpuCounts 9
const SyscallIdKill 10
const SyscallIdGetPidRam 11
const SyscallIdSignal 12
const SyscallIdGetPidFdN 13
const SyscallIdExec2 14

const SyscallIdRead 256
const SyscallIdWrite 257
const SyscallIdOpen 258
const SyscallIdClose 259
const SyscallIdDirGetChildN 260
const SyscallIdGetPath 261
const SyscallIdResizeFile 262
const SyscallIdGetFileLen 263
const SyscallIdTryReadByte 264
const SyscallIdIsDir 265
const SyscallIdFileExists 266
const SyscallIdDelete 267
const SyscallIdRead32 268
const SyscallIdWrite32 269
const SyscallIdResizeFile32 270
const SyscallIdGetFileLen32 271
const SyscallIdAppend 272
const SyscallIdFlush 273
const SyscallIdTryWriteByte 274
const SyscallIdGetPathGlobal 275
const SyscallIdOpenAt 276
const SyscallIdMkdir 277
const SyscallIdReadLine 278
const SyscallIdRename 279 ; (oldPath=r1, newPath=r2) - returns 1 on success
const SyscallIdGetVolumeN 280 ; (n=r1, buf=r2) - writes the nth volume's mount point to buf, returning 0 if there is none, 1 if it is read-only, 2 if writable
const SyscallIdGetVolumeSpace 281 ; (path=r1, buf=r2) - writes total and free space (32 bit each) of the volume containing path to buf, returning 1 on success

const SyscallIdEnvGetPwd 514
const SyscallIdEnvSetPwd 515
const SyscallIdEnvGetPath 516
const SyscallIdEnvSetPath 517

const SyscallIdTimeMonotonic16s 768
const SyscallIdTimeMonotonic16ms 769
const SyscallIdTimeMonotonic32s 770
const SyscallIdTimeMonotonic32ms 771
const SyscallIdTimeReal32s 772
const SyscallIdTimeToDate32s 773

const SyscallIdRegisterSignalHandler 1024

const SyscallIdShutdown 1280
const SyscallIdMount 1281
const SyscallIdUnmount 1282
const SyscallIdIoctl 1283 ; (fd=r1, command=r2, data=r3)
const SyscallIoctlCmdTtyS0SetEcho 0 ; (data=1/0)
const SyscallIoctlCmdPinSetMode 1 ; (data=PinModeInput/PinModeOutput)
const SyscallIoctlCmdTtyS0SetRaw 2 ; (data=1/0) - see man 2 ioctl
const SyscallIdGetLogLevel 1284
const SyscallIdSetLogLevel 1285
const SyscallIdPipeOpen 1286
const SyscallIdRemount 1287

const SyscallIdStrChr 1536
const SyscallIdStrChrNul 1537
const SyscallIdMemMove 1538
const SyscallIdMemCmp 1539
const SyscallIdStrRChr 1540
const SyscallIdStrCmp 1541
const SyscallIdMemChr 1542
const SyscallIdStrReplace 1543
const SyscallIdPathNormalise 1544

const SyscallIdHwDeviceRegister 1792
const SyscallIdHwDeviceDeregister 1793
const SyscallIdHwDeviceGetType 1794
const SyscallIdHwDeviceSdCardReaderMount 1795
const SyscallIdHwDeviceSdCardReaderUnmount 1796
const SyscallIdHwDeviceDht22GetTemperature 1797
const SyscallIdHwDeviceDht22GetHumidity 1798
const SyscallIdHwDeviceKeypadMount 1799
const SyscallIdHwDeviceKeypadUnmount 1800
const SyscallIdHwDeviceWinc1500Connect 1801
const SyscallIdHwDeviceWinc1500Disconnect 1802
const SyscallIdHwDeviceWinc1500GetStatus 1803
const SyscallIdHwDeviceWinc1500GetIpAddr 1804
const SyscallIdHwDeviceWinc1500TcpOpen 1805
const SyscallIdHwDeviceWinc1500SocketClose 1806
const SyscallIdHwDeviceWinc1500SocketGetStatus 1807
const SyscallIdHwDeviceWinc1500UdpOpen 1808
const SyscallIdHwDeviceWinc1500PingStart 1809
const SyscallIdHwDeviceWinc1500PingGetStatus 1810
const SyscallIdHwDeviceWinc1500GetRssi 1811
const SyscallIdHwDeviceWinc1500TcpListen 1812
const SyscallIdHwDeviceGetPins 1813
const SyscallIdHwDeviceWinc1500TlsOpen 1814

const SyscallIdInt32Add16 2048
const SyscallIdInt32Add32 2049
const SyscallIdInt32Sub16 2050
const SyscallIdInt32Sub32 2051
const SyscallIdInt32Mul16 2052
const SyscallIdInt32Mul32 2053
const SyscallIdInt32Div16 2054
const SyscallIdInt32Div32 2055
const SyscallIdInt32Shl 2056
const SyscallIdInt32Shr 2057

; Exec flags
const SyscallExecPathFlagLiteral 0
const SyscallExecPathFlagSearch 1

; WaitPid special return values
const SyscallWaitpidStatusSuccess 0
const SyscallWaitpidStatusInterrupted 65531
const SyscallWaitpidStatusNoProcess 65532
const SyscallWaitpidStatusKilled 65534
const SyscallWaitpidStatusTimeout 65535

; HW device constants
const SyscallHwDeviceIdMax 4

const SyscallHwDeviceTypeUnused 0
const SyscallHwDeviceTypeKeypad 1
const SyscallHwDeviceTypeSdCardReader 2
const SyscallHwDeviceTypeDht22 3
const SyscallHwDeviceTypeWinc1500 4

const SyscallWinc1500StateDisconnected 0
const SyscallWinc1500StateConnecting 1
const SyscallWinc1500StateConnected 2
const SyscallWinc1500StateOnline 3

const SyscallWinc1500SocketStateFree 0
const SyscallWinc1500SocketStateResolving 1
const SyscallWinc1500SocketStateConnectNeeded 2
const SyscallWinc1500SocketStateConnecting 3
const SyscallWinc1500SocketStateConnected 4
const SyscallWinc1500SocketStateClosed 5

const SyscallWinc1500PingStateIdle 0
const SyscallWinc1500PingStateResolving 1
const SyscallWinc1500PingStateWaiting 2
const SyscallWinc1500PingStateDone 3

const SyscallWinc1500PingErrorNone 0
const SyscallWinc1500PingErrorUnreachable 1
const SyscallWinc1500PingErrorTimeout 2
const SyscallWinc1500PingErrorHostNotFound 255

; Mount type/format constants
const SyscallMountFormatCustomMiniFs 0
const SyscallMountFormatFlatFile 1
const SyscallMountFormatPartition1 2
const SyscallMountFormatPartition2 3
const SyscallMountFormatPartition3 4
const SyscallMountFormatPartition4 5
const SyscallMountFormatCircBuf 6
const SyscallMountFormatFat 7
