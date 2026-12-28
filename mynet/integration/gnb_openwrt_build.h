#pragma once
/* A build cohort is an accidental-mix guard. Package authentication still
 * belongs to the installer. Each CLI contains only its own role marker. */
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const suite_roles[] = {"gnb", "gnb_ctl", "gnb_es", "gnb_crypto"};
static struct stat suite_files[4];
static char suite_dir[PATH_MAX];

static int suite_check_files(int initial) {
    static const char marker[] = "MYNET-GNB/" GNB_SUITE_ID "/" GNB_SUITE_ROLE;
    char path[PATH_MAX], expected[128];
    if (initial) {
        ssize_t n = readlink("/proc/self/exe", suite_dir, sizeof(suite_dir)-1);
        if (n <= 0 || n >= sizeof(suite_dir)-1) return 0;
        suite_dir[n] = 0;
        char *slash = strrchr(suite_dir, '/');
        if (!slash || strcmp(slash+1, GNB_SUITE_ROLE)) return 0;
        *slash = 0;
    }
    for (int i=0; i<4; ++i) {
        struct stat st;
        int len = snprintf(path, sizeof(path), "%s/%s", suite_dir, suite_roles[i]);
        if (len < 0 || (size_t)len >= sizeof(path) || lstat(path, &st) ||
            !S_ISREG(st.st_mode) || access(path, X_OK)) return 0;
        if (!initial) {
            if (st.st_dev != suite_files[i].st_dev || st.st_ino != suite_files[i].st_ino ||
                st.st_size != suite_files[i].st_size || st.st_ctim.tv_sec != suite_files[i].st_ctim.tv_sec ||
                st.st_ctim.tv_nsec != suite_files[i].st_ctim.tv_nsec) return 0;
            continue;
        }
        int fd = open(path, O_RDONLY | O_NOFOLLOW);
        if (fd < 0) return 0;
        void *data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (data == MAP_FAILED) return 0;
        snprintf(expected, sizeof(expected), "%.*s%s", (int)(sizeof(marker)-sizeof(GNB_SUITE_ROLE)),
                 marker, suite_roles[i]);
        int ok = memmem(data, st.st_size, expected, strlen(expected)+1) != NULL;
        munmap(data, st.st_size);
        if (!ok) return 0;
        suite_files[i] = st;
    }
    return 1;
}

static int suite_init(void) {
    if (!suite_check_files(1)) {
        fprintf(stderr, "GNB suite incomplete or mixed build (%s)\n", GNB_SUITE_ROLE);
        return 0;
    }
    return 1;
}
