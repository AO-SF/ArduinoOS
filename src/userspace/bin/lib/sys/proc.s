const PidMax 16
const ArgLenMax 64 ; maximum length of a single exec argument including null terminator (in addition, all arguments plus pwd and PATH must fit within 255 bytes, otherwise exec fails and returns)
const EnvVarPathMax 64 ; maximum length of the PATH env var including null terminator (the kernel's limit - exec fails and returns if it is longer)
const MaxFds 9 ; maximum amount of open files a single process can have (although local fd=0 is used for invalid so there are only 8 available for us)
const ArgMax 255
