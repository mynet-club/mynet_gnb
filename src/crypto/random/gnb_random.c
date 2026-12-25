/*
   Copyright (C) gnbdev

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <stdio.h>
#include <stdlib.h>
#include "gnb_platform.h"
#ifdef __UNIX_LIKE_OS__
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#endif
#ifdef _WIN32
#include <windows.h>
//unistd.h 定义了 _POSIX_THREAD_SAFE_FUNCTIONS 使得 localtime_r 有效
#include <unistd.h>
#endif
#include <sys/time.h>

#include "gnb_random.h"
#include "gnb_binary.h"

static unsigned char *gnb_random_data_fallback(unsigned char *buffer, size_t buffer_size) {
    struct timeval cur_time;
    unsigned int seed = 0;
    if ( 0 == gettimeofday(&cur_time, NULL) ) {
        seed = (unsigned int)(cur_time.tv_sec ^ cur_time.tv_usec);
    }
#ifdef __UNIX_LIKE_OS__
    seed ^= (unsigned int)getpid();
#endif
#ifdef _WIN32
    seed ^= (unsigned int)GetCurrentProcessId();
#endif
    srand(seed);
    size_t i;
    for ( i = 0; i < buffer_size; i++ ) {
        buffer[i] = (unsigned char)(rand() % 256);
    }
    return buffer;
}

unsigned char *gnb_random_data(unsigned char *buffer, size_t buffer_size) {
    if ( NULL == buffer || 0 == buffer_size ) {
        return NULL;
    }
#ifdef __UNIX_LIKE_OS__
    int fd = open("/dev/urandom", O_RDONLY);
    if ( fd >= 0 ) {
        size_t total = 0;
        while ( total < buffer_size ) {
            ssize_t n = read(fd, buffer + total, buffer_size - total);
            if ( n < 0 ) {
                if ( EINTR == errno ) {
                    continue;
                }
                break;
            }
            if ( 0 == n ) {
                break;
            }
            total += (size_t)n;
        }
        close(fd);
        if ( total == buffer_size ) {
            return buffer;
        }
    }
#endif
#ifdef _WIN32
    typedef BOOLEAN (WINAPI *pfn_RtlGenRandom)(PVOID, ULONG);
    HMODULE hAdvapi = LoadLibraryA("advapi32.dll");
    if ( NULL != hAdvapi ) {
        pfn_RtlGenRandom pRtlGenRandom = (pfn_RtlGenRandom)GetProcAddress(hAdvapi, "SystemFunction036");
        if ( NULL != pRtlGenRandom ) {
            BOOLEAN ok = pRtlGenRandom((PVOID)buffer, (ULONG)buffer_size);
            FreeLibrary(hAdvapi);
            if ( ok ) {
                return buffer;
            }
        } else {
            FreeLibrary(hAdvapi);
        }
    }
#endif
    return gnb_random_data_fallback(buffer, buffer_size);
}
