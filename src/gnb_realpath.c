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
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <dirent.h>

#include "gnb_platform.h"
#include "gnb_realpath.h"

#if __UNIX_LIKE_OS__
#define GNB_FILE_SP '/'
typedef struct stat gnb_realpath_stat_t;
#define gnb_realpath_stat(p, s) stat((p), (s))
#endif

#ifdef _WIN32
#define GNB_FILE_SP '\\'
#ifndef NAME_MAX
#define NAME_MAX 255
#endif
typedef struct __stat64 gnb_realpath_stat_t;
#define gnb_realpath_stat(p, s) _stat64((p), (s))
#endif

char *gnb_get_file_dir(char *in_file_name, char *file_dir) {
    if ( NULL == in_file_name || NULL == file_dir ) {
        return NULL;
    }
    #if __UNIX_LIKE_OS__
    if ( NULL == realpath(in_file_name, file_dir) ) {
        return NULL;
    }
    #endif

    #ifdef _WIN32
    if ( NULL == _fullpath(file_dir, in_file_name, PATH_MAX) ) {
        return NULL;
    }
    #endif

    size_t string_len = strlen((const char *)file_dir);
    int i;
    for ( i = (int)string_len - 1; i >= 0; i-- ) {
        if ( '/' == file_dir[i] || '\\' == file_dir[i] ) {
            if ( 0 == i ) {
                /* Unix 根目录直接文件（如 "/gnb"）返回 "/" */
                file_dir[1] = '\0';
            } else if ( 2 == i && ':' == file_dir[1] ) {
                /* Windows 盘符根目录直接文件（如 "C:\gnb.exe"）返回 "C:\" */
                file_dir[3] = '\0';
            } else {
                file_dir[i] = '\0';
            }
            break;
        }
    }
    return file_dir;
}

char *gnb_file_path_cut(char *filename, size_t len) {
    int i;
    if ( NULL == filename || 0 == len ) {
        return NULL;
    }
    for ( i = (int)len - 1; i >= 0; i-- ) {
        if ( '/' == filename[i] || '\\' == filename[i] ) {
            filename[i] = '\0';
            return filename;
        }
    }
    return NULL;
}

char *gnb_realpath(char *in_path, char *resolved_path) {
    int ret;
    size_t len;
    char *path;
    gnb_realpath_stat_t st;
    char *file_basename = NULL;
    char file_dir[PATH_MAX+NAME_MAX];
    int i;

    if ( NULL == in_path || NULL == resolved_path || '\0' == in_path[0] ) {
        return NULL;
    }

    ret = gnb_realpath_stat(in_path, &st);

    if ( 0 == ret && S_ISDIR(st.st_mode) ) {
        #if __UNIX_LIKE_OS__
        if ( NULL == realpath(in_path, resolved_path) ) {
            return NULL;
        } else {
            return resolved_path;
        }
        #endif

        #ifdef _WIN32
        if ( NULL == _fullpath(resolved_path, in_path, PATH_MAX) ) {
            return NULL;
        } else {
            return resolved_path;
        }
        #endif
    }

    len = strlen(in_path);
    for ( i = (int)len - 1; i >= 0; i-- ) {
        if ( '/' == in_path[i] || '\\' == in_path[i] ) {
            file_basename = (char *)(in_path + i + 1);
            break;
        }
    }
    if ( NULL == file_basename ) {
        /* 不含路径分隔符的纯文件名相对路径（如 "gnb.map"）按约定返回 NULL，不自动拼接当前工作目录 */
        return NULL;
    }
    size_t base_len = strlen(file_basename);
    if ( base_len >= NAME_MAX ) {
        return NULL;
    }
    if ( len >= sizeof(file_dir) ) {
        return NULL;
    }
    snprintf(file_dir, sizeof(file_dir), "%s", in_path);
    len = strlen(file_dir);
    path = gnb_file_path_cut(file_dir, len);
    if ( NULL == path ) {
        return NULL;
    }
    if ( '\0' == path[0] && ('/' == in_path[0] || '\\' == in_path[0]) ) {
        file_dir[0] = in_path[0];
        file_dir[1] = '\0';
        path = file_dir;
    }
    #if __UNIX_LIKE_OS__
    if ( NULL == realpath(path, resolved_path) ) {
        return NULL;
    }
    #endif

    #ifdef _WIN32
    if ( 2 == strlen(path) && ':' == path[1] ) {
        char drive_root[4];
        drive_root[0] = path[0];
        drive_root[1] = ':';
        drive_root[2] = '\\';
        drive_root[3] = '\0';
        if ( NULL == _fullpath(resolved_path, drive_root, PATH_MAX) ) {
            return NULL;
        }
    } else if ( NULL == _fullpath(resolved_path, path, PATH_MAX) ) {
        return NULL;
    }
    #endif
    len = strlen(resolved_path);
    if ( len > 0 && '/' != resolved_path[len - 1] && '\\' != resolved_path[len - 1] ) {
        if ( len + 1 + base_len >= PATH_MAX ) {
            return NULL;
        }
        resolved_path[len] = GNB_FILE_SP;
        len++;
    } else {
        if ( len + base_len >= PATH_MAX ) {
            return NULL;
        }
    }
    memcpy(resolved_path + len, file_basename, base_len + 1);
    return resolved_path;
}
