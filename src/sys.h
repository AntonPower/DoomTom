/* Systemaufrufe des TomTom (Linux 2.6.13, alte ARM-ABI) */
#ifndef SYS_H
#define SYS_H
#include "include/mini.h"
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_APPEND 02000
#define O_NONBLOCK 04000
#define BASE "/mnt/sdcard/doom/"
int sys_exit(int), sys_fork(void), sys_read(int, void *, int), sys_write(int, const void *, int), sys_open(const char *, int, int);
int sys_close(int), sys_wait4(int, int *, int, int), sys_unlink(const char *), sys_lseek(int, int, int), sys_alarm(int), sys_kill(int, int);
int sys_rename(const char *, const char *), sys_mkdir(const char *, int), sys_ioctl(int, unsigned, void *), sys_getppid(void), sys_nice(int);
int sys_gettimeofday(unsigned *, int), sys_readlink(const char *, char *, int), sys_getdents(int, void *, int), sys_fsync(int), sys_nanosleep(const int *, int);
void *sys_mmap2(int addr, int len, int prot, int flags, int fd, int pgoff);
int sys_llseek(int fd, int hi, unsigned lo, long long *pos, int how);
void msleep(int ms);
unsigned now_ms(void);
void log_flush(void);
#endif
