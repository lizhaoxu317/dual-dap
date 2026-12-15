/*
 * Minimal newlib stubs for bare-metal STM32
 * Only implements what our code actually uses
 *
 * Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
 * SPDX-License-Identifier: MIT
 */

#include <stddef.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef ENOMEM
#define ENOMEM 14
#endif
#ifndef EBADF
#define EBADF 9
#endif
#ifndef ENOSYS
#define ENOSYS 38
#endif

#ifndef _caddr_t
typedef char *_caddr_t;
#endif

static char *brk_ptr = NULL;

/* sbrk: grow heap */
_caddr_t _sbrk(int incr)
{
    extern char _end;
    extern char _end_of_ram;

    if (brk_ptr == NULL) {
        brk_ptr = &_end;
    }

    if (brk_ptr + incr > &_end_of_ram) {
        errno = ENOMEM;
        return (_caddr_t)(-1);
    }

    char *old = brk_ptr;
    brk_ptr += incr;
    return (_caddr_t)old;
}

/* exit */
void _exit(int status)
{
    (void)status;
    while (1) { }
}

/* read - not used */
int _read(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    errno = EBADF;
    return -1;
}

/* write - not used (we use ps() which uses UART directly) */
int _write(int file, const char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    return len;
}

/* close - not used */
int _close(int file)
{
    (void)file;
    errno = EBADF;
    return -1;
}

/* fstat - minimal */
int _fstat(int file, struct stat *st)
{
    (void)file;
    st->st_mode = S_IFCHR;
    return 0;
}

/* isatty - not used */
int _isatty(int file)
{
    (void)file;
    return 1;
}

/* lseek - not used */
int _lseek(int file, int ptr, int dir)
{
    (void)file;
    (void)ptr;
    (void)dir;
    errno = EBADF;
    return -1;
}
