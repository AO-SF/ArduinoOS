const PathMax 64 ; maximum path length including null terminator - the kernel rejects longer paths (the syscall fails as if the path was invalid)

const FdInvalid 0
const FdStdin 1
const FdStdout 2

const FdModeNone 0
const FdModeRO 1
const FdModeWO 2
const FdModeRW 3
const FdModeAppend 4 ; or with FdModeWO/FdModeRW when opening: every write then goes at the end of the file, whatever offset is given
