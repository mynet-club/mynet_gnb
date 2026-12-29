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

#include "gnb_platform.h"
#include <string.h>
#include "gnb_arg_list.h"

gnb_arg_list_t *gnb_arg_list_init(gnb_heap_t *heap, uint32_t size) {
    gnb_arg_list_t *arg_list = (gnb_arg_list_t *)gnb_heap_alloc(heap, sizeof(gnb_arg_list_t) + sizeof(char *) * size);
    arg_list->size = size;
    arg_list->argc = 0;
    arg_list->data_prt = arg_list->data;
    return arg_list;
}

int gnb_arg_append(gnb_arg_list_t *arg_list, const char *arg) {
    size_t arg_len;
    size_t used_len;

    if ( NULL == arg_list || NULL == arg || arg_list->argc < 0 || (uint32_t)arg_list->argc >= arg_list->size ) {
        return -1;
    }
    if ( arg_list->data_prt < arg_list->data ) {
        return -1;
    }
    arg_len  = strlen(arg);
    used_len = (size_t)(arg_list->data_prt - arg_list->data);
    /* data[GNB_ARG_STRING_MAX_SIZE] 之后紧邻成员 data_prt，必须确保剩余空间足以容纳 arg + '\0' */
    if ( used_len >= GNB_ARG_STRING_MAX_SIZE || arg_len + 1 > GNB_ARG_STRING_MAX_SIZE - used_len ) {
        return -1;
    }
    arg_list->argv[arg_list->argc] = arg_list->data_prt;
    memcpy(arg_list->data_prt, arg, arg_len + 1);
    arg_list->data_prt += (arg_len + 1);
    arg_list->argc++;
    return 0;
}

/* 按 Windows CommandLineToArgvW / 通用命令行规则拼接参数：
 * 对空串或含空格、制表符、双引号的参数包裹双引号，并对内部双引号及闭合引号前的连续反斜杠翻倍转义，
 * 避免含空格路径或尾随反斜杠路径（如 "C:\Users\John Doe\Temp\"）在 CreateProcessW 下被错误拆断。 */
int gnb_arg_list_to_string(gnb_arg_list_t *arg_list, char *string, uint32_t string_len) {
    int i;
    size_t off = 0;

    if ( NULL == arg_list || NULL == string || 0 == string_len || arg_list->argc <= 0 ) {
        return -1;
    }
    for ( i = 0; i < arg_list->argc; i++ ) {
        const char *a = arg_list->argv[i];
        int need_quote;
        const char *p;

        if ( NULL == a ) {
            return -1;
        }
        need_quote = ('\0' == a[0] || NULL != strpbrk(a, " \t\"")) ? 1 : 0;

        if ( i > 0 ) {
            if ( off + 1 >= string_len ) {
                return -1;
            }
            string[off++] = ' ';
        }
        if ( !need_quote ) {
            size_t alen = strlen(a);
            if ( off + alen >= string_len ) {
                return -1;
            }
            memcpy(string + off, a, alen);
            off += alen;
        } else {
            size_t bs_count = 0;
            if ( off + 2 >= string_len ) {
                return -1;
            }
            string[off++] = '"';
            for ( p = a; '\0' != *p; p++ ) {
                if ( '\\' == *p ) {
                    bs_count++;
                } else if ( '"' == *p ) {
                    /* 内部双引号前的连续反斜杠需翻倍，再加 1 个反斜杠转义双引号 */
                    if ( off + bs_count * 2 + 2 >= string_len ) {
                        return -1;
                    }
                    memset(string + off, '\\', bs_count * 2 + 1);
                    off += bs_count * 2 + 1;
                    string[off++] = '"';
                    bs_count = 0;
                } else {
                    if ( off + bs_count + 1 >= string_len ) {
                        return -1;
                    }
                    if ( bs_count > 0 ) {
                        memset(string + off, '\\', bs_count);
                        off += bs_count;
                        bs_count = 0;
                    }
                    string[off++] = *p;
                }
            }
            /* 闭合双引号前的末尾反斜杠需翻倍，防止将闭合双引号转义 */
            if ( off + bs_count * 2 + 1 >= string_len ) {
                return -1;
            }
            if ( bs_count > 0 ) {
                memset(string + off, '\\', bs_count * 2);
                off += bs_count * 2;
            }
            string[off++] = '"';
        }
    }
    string[off] = '\0';
    return 0;
}

#define SPACE_SEPARATOR         0
#define SINGLE_QUOTES_SEPARATOR 1
#define DOUBLE_QUOTES_SEPARATOR 2
#define ARG_SEPARATOR           0
#define ARG_STRING              1
gnb_arg_list_t *gnb_arg_string_to_list(gnb_heap_t *heap,char *string, uint32_t size) {
    int status = ARG_SEPARATOR;
    int separator = SPACE_SEPARATOR;
    char *arg;
    char *arg_p;
    arg = gnb_heap_alloc(heap,GNB_ARG_MAX_SIZE);
    arg_p = arg;
    char *p;
    p = (char *)string;

    gnb_arg_list_t *arg_list = gnb_arg_list_init(heap, size);
    int c = 0;
    while (*p) {
        if ( c>=GNB_ARG_STRING_MAX_SIZE ) {
            break;
        }
        if ( ' ' == *p ) {
            if ( ARG_STRING == status && SPACE_SEPARATOR == separator ) {
                *arg_p = '\0';
                gnb_arg_append(arg_list,arg);
                arg_p = arg;
                status = ARG_SEPARATOR;
                goto next;
            }
            if ( ARG_STRING == status && ( SINGLE_QUOTES_SEPARATOR == separator || DOUBLE_QUOTES_SEPARATOR == separator ) ) {
                if ( (size_t)(arg_p - arg) < GNB_ARG_MAX_SIZE - 1 ) {
                    *arg_p = *p;
                    arg_p++;
                }
                goto next;
            }
        }
        if ( '\'' == *p ) {
            if ( SPACE_SEPARATOR == separator ) {
                separator = SINGLE_QUOTES_SEPARATOR;
                status = ARG_STRING;
                goto next;
            }
            if ( ARG_STRING == status && SINGLE_QUOTES_SEPARATOR == separator ) {
                *arg_p = '\0';
                gnb_arg_append(arg_list,arg);
                arg_p = arg;
                separator = SPACE_SEPARATOR;
                status    = ARG_SEPARATOR;
                goto next;
            }
        }
        if ( '"' == *p ) {
            if ( SPACE_SEPARATOR == separator ) {
                separator = DOUBLE_QUOTES_SEPARATOR;
                status = ARG_STRING;
                goto next;
            }
            if ( ARG_STRING == status && DOUBLE_QUOTES_SEPARATOR == separator ) {
                *arg_p = '\0';
                gnb_arg_append(arg_list,arg);
                arg_p = arg;
                separator = SPACE_SEPARATOR;
                status    = ARG_SEPARATOR;
                goto next;
            }
        }
        if ( ' ' != *p && SPACE_SEPARATOR == separator ) {
            status = ARG_STRING;
            if ( (size_t)(arg_p - arg) < GNB_ARG_MAX_SIZE - 1 ) {
                *arg_p = *p;
                arg_p++;
            }
            goto next;
        } else if ( SPACE_SEPARATOR != separator ) {
            status = ARG_STRING;
            if ( (size_t)(arg_p - arg) < GNB_ARG_MAX_SIZE - 1 ) {
                *arg_p = *p;
                arg_p++;
            }
            goto next;
        }

next:
        p++;
        c++;
    }
    if ( arg_p != arg ) {
        *arg_p = '\0';
        gnb_arg_append(arg_list,arg);
    }
    gnb_heap_free(heap, arg);
    return arg_list;
}
