#pragma once
#include <stdio.h>
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define GNB_UTC_PATH_MAX 4352

/* The startup guard must remain available even without the UTC driver. */
static inline int gnb_managed_state_present(const char *directory) {
    const char *names[] = {"utc.conf", "utc.managed", "utc.state.0", "utc.state.1", "utc.state.2"};
    size_t i; char file[GNB_UTC_PATH_MAX]; int n;
    if (!directory) return -1;
    for (i = 0; i < sizeof(names)/sizeof(names[0]); ++i) {
        n = snprintf(file, sizeof(file), "%s/%s", directory, names[i]);
        if (n < 0 || n >= (int)sizeof(file)) return -1;
#ifdef _WIN32
        if (GetFileAttributesA(file) != INVALID_FILE_ATTRIBUTES) return 1;
        if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND) return -1;
#else
        struct stat st;
        if (!lstat(file, &st)) return 1;
        if (errno != ENOENT) return -1;
#endif
    }
    return 0;
}
