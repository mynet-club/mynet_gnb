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
#include <limits.h>
#include <stddef.h>
#include <string.h>

#include "gnb_conf_type.h"
#include "gnb.h"

char * check_domain_name(char *host_string) {
    if ( NULL != strchr(host_string, ':') ) {
        return NULL;
    }
    int i;
    for( i=0; i<NAME_MAX; i++ ) {
        if ( '\0' == host_string[i] ) {
            return NULL;
        }
        if ( '.' == host_string[i] ) {
            continue;
        }
        if ( (host_string[i] >= 'a' && host_string[i] <= 'z') || (host_string[i] >= 'A' && host_string[i] <= 'Z') ) {
            return host_string;
        }
    }
    return NULL;
}

/*判断 配置行第二列是ip地址 还是node id*/
char* check_node_route(char *config_line_string) {
    if ( NULL != strchr(config_line_string, ':') || NULL != strchr(config_line_string, '.') ) {
        return NULL;
    }
    return config_line_string;
}

int gnb_test_field_separator(char *config_string) {
    int i;
    for ( i=0; i<strlen(config_string); i++  ) {
        if ( '/' == config_string[i] ) {
            return GNB_CONF_FIELD_SEPARATOR_TYPE_SLASH;
        } else if ( '|' == config_string[i] ) {
            return GNB_CONF_FIELD_SEPARATOR_TYPE_VERTICAL;
        }
    }
    return GNB_CONF_FIELD_SEPARATOR_TYPE_ERROR;
}

int gnb_parse_route4_config_line(const char *line_buffer, gnb_uuid_t *uuid64_out, char *ipv4_str_out, uint32_t *addr4_out, uint32_t *netmask_out, int *prefix_len_out) {
    gnb_uuid_t uuid64 = 0;
    char ipv4_string[INET_ADDRSTRLEN + 1];
    char mask_string[INET_ADDRSTRLEN + 1];
    uint32_t addr4 = 0;
    uint32_t netmask = 0;
    int prefix_len = -1;
    int num = 0;

    memset(ipv4_string, 0, sizeof(ipv4_string));
    memset(mask_string, 0, sizeof(mask_string));

    if ( NULL != strchr(line_buffer, '|') ) {
        num = sscanf(line_buffer, "%llu|%15[^|/]|%15[^|]", &uuid64, ipv4_string, mask_string);
        if ( 2 == num ) {
            num = sscanf(line_buffer, "%llu|%15[^|/]/%15[^|]", &uuid64, ipv4_string, mask_string);
        }
    } else if ( NULL != strchr(line_buffer, '/') ) {
        num = sscanf(line_buffer, "%llu/%15[^/]/%15[^/]", &uuid64, ipv4_string, mask_string);
    } else {
        return -1;
    }

    if ( 3 != num ) {
        return -1;
    }
    if ( 1 != inet_pton(AF_INET, ipv4_string, (struct in_addr *)&addr4) ) {
        return -1;
    }

    char *p_mask = mask_string;
    if ( '/' == p_mask[0] ) {
        p_mask++;
    }

    if ( NULL != strchr(p_mask, '.') ) {
        if ( 1 != inet_pton(AF_INET, p_mask, (struct in_addr *)&netmask) ) {
            return -1;
        }
        prefix_len = gnb_netmask_to_prefix_len(netmask);
        if ( prefix_len < 0 ) {
            return -1;
        }
    } else {
        char *endptr = NULL;
        long val = strtol(p_mask, &endptr, 10);
        if ( '\0' == *p_mask || NULL == endptr || '\0' != *endptr || val < 0 || val > 32 ) {
            return -1;
        }
        prefix_len = (int)val;
        netmask = gnb_prefix_len_to_netmask(prefix_len);
    }

    *uuid64_out     = uuid64;
    *addr4_out      = addr4;
    *netmask_out    = netmask;
    *prefix_len_out = prefix_len;
    if ( NULL != ipv4_str_out ) {
        snprintf(ipv4_str_out, INET_ADDRSTRLEN, "%s", ipv4_string);
    }
    return 0;
}

/*
return value:
0    port
4    ipv4:port
6    [ipv6:port]
*/
int check_listen_string(char *listen_string) {
    if ( '[' == listen_string[0] ) {
        return 6;
    }
    int i;
    for ( i=0; i<strlen(listen_string); i++ ) {
        if ( ':' == listen_string[i] ) {
            return 4;
        }
    }
    return 0;
}

void gnb_setup_listen_addr_port(char *listen_address_string, uint16_t *port_ptr, char *sockaddress_string, int addr_type) {
    int i;
    int max_host_len;
    char *host_string_end = NULL;
    char *bracket_end = NULL;
    char *copy_end;
    char *pb;
    char *p;
    int sockaddress_string_len;

    if ( NULL == listen_address_string || NULL == port_ptr || NULL == sockaddress_string ) {
        return;
    }
    sockaddress_string_len = (int)strlen(sockaddress_string);
    if ( AF_INET6 == addr_type ) {
        if ( '[' != sockaddress_string[0] || sockaddress_string_len < 4 ) {
            return;
        }
        pb = sockaddress_string + 1;
        sockaddress_string_len -= 1;
        max_host_len = 46;
    } else {
        pb = sockaddress_string;
        max_host_len = 16;
    }

    p = pb;
    for ( i = 0; i < sockaddress_string_len; i++ ) {
        if ( ':' == *p ) {
            host_string_end = p;
        } else if ( ']' == *p ) {
            bracket_end = p;
        }
        p++;
    }
    /* 必须存在 ':' 分隔符；若端口部分为空或括号位置不合法，直接返回避免越过 '\0' 越界读 */
    if ( NULL == host_string_end || '\0' == *(host_string_end + 1) ) {
        return;
    }
    if ( AF_INET6 == addr_type ) {
        if ( NULL == bracket_end ) {
            return;
        }
        /* 仅接受 "[addr:port]"（bracket_end 在端口末尾）或 "[addr]:port"（bracket_end 紧邻 host_string_end 左侧） */
        if ( bracket_end > host_string_end && '\0' != *(bracket_end + 1) ) {
            return;
        }
        if ( bracket_end < host_string_end && bracket_end != (host_string_end - 1) ) {
            return;
        }
    }

    copy_end = host_string_end;
    if ( AF_INET6 == addr_type && host_string_end > pb && ']' == *(host_string_end - 1) ) {
        copy_end = host_string_end - 1;
    }
    p = pb;
    for ( i = 0; i < sockaddress_string_len && i < max_host_len; i++ ) {
        if ( p == copy_end ) {
            break;
        }
        listen_address_string[i] = *p;
        p++;
    }
    listen_address_string[i] = '\0';
    *port_ptr = (uint16_t)strtoul(host_string_end + 1, NULL, 10);
}
