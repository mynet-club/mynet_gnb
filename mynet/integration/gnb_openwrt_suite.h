#pragma once

/* procd can leave a helper orphaned when switching package layouts.
 * Check the actual executable, not argv[0], PATH or the parent PID. */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int suite_same_file(const char *a, const char *b) {
    struct stat x, y;
    return !stat(a, &x) && !stat(b, &y) &&
           x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

/* A relative path belongs to the helper's working directory. */
static int suite_uses_map(const char *pid, const char *map) {
    char path[PATH_MAX];
    char *arg = NULL;
    size_t size = 0;
    int next = 0, result = 0;
    snprintf(path, sizeof(path), "/proc/%s/cmdline", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) return errno == ENOENT ? 0 : -1;
    while (getdelim(&arg, &size, 0, fp) > 0) {
        const char *value;
        if (next) value = arg;
        else if (!strcmp(arg, "-b") || !strcmp(arg, "--ctl-block")) {
            next = 1;
            continue;
        } else if (!strncmp(arg, "--ctl-block=", 12)) value = arg + 12;
        else if (!strncmp(arg, "-b", 2)) value = arg + 2;
        else continue;
        next = 0;
        if (*value != '/') {
            int len = snprintf(path, sizeof(path), "/proc/%s/cwd/%s", pid, value);
            if (len < 0 || (size_t)len >= sizeof(path)) { result = -1; break; }
            value = path;
        }
        if (!strcmp(value, map) || suite_same_file(value, map)) { result = 1; break; }
    }
    if (!result && !feof(fp)) result = -1;
    free(arg);
    fclose(fp);
    return result;
}

static int gnb_openwrt_suite_ready(const char *map) {
    char self[PATH_MAX], proc[512], name[32];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (n <= 0 || (size_t)n >= sizeof(self) - 1 || !map || !*map) return 0;
    self[n] = 0;
    char *base = strrchr(self, '/');
    if (!base || (size_t)(base - self) + sizeof("/gnb_ctl") > sizeof(self)) return 0;
    DIR *dir = opendir("/proc");
    if (!dir) return 0;
    int ready = 1;
    struct dirent *entry;
    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) { if (errno) ready = 0; break; }
        const char *pid = entry->d_name;
        if (*pid < '0' || *pid > '9') continue;
        snprintf(proc, sizeof(proc), "/proc/%s/comm", pid);
        FILE *f = fopen(proc, "r");
        if (!f) {
            if (errno == ENOENT || errno == ESRCH) continue;
            ready = 0;
            break;
        }
        int found = fgets(name, sizeof(name), f) != NULL;
        fclose(f);
        if (!found) continue;
        name[strcspn(name, "\n")] = 0;
        if (strcmp(name, "gnb_es") && strcmp(name, "gnb_ctl")) continue;
        strcpy(base + 1, name);
        snprintf(proc, sizeof(proc), "/proc/%s/exe", pid);
        if (suite_same_file(self, proc)) continue;
        if (suite_uses_map(pid, map) != 0) {
            fprintf(stderr, "GNB suite conflict: %s pid=%s outside active suite\n", name, pid);
            ready = 0;
            break;
        }
    }
    closedir(dir);
    return ready;
}
