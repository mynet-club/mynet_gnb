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

#include <stdlib.h>

#include "gnb_config_lite.h"
#include "gnb_node.h"

gnb_conf_ext_lite_t gnb_conf_ext_lite;
char * check_domain_name(char *host_string);
char * check_node_route(char *config_line_string);
gnb_node_t * gnb_node_init(gnb_core_t *gnb_core, gnb_uuid_t uuid64);
int gnb_test_field_separator(char *config_string);
int gnb_parse_route4_config_line(const char *line_buffer, gnb_uuid_t *uuid64_out, char *ipv4_str_out, uint32_t *addr4_out, uint32_t *netmask_out, int *prefix_len_out);

static char* gnb_string_pattern(char *in_buf, char delimiter, char *out_buf, size_t *out_buf_size) {
    char *p;
    p = in_buf;
    if ( *p == '\0' ) {
        p = NULL;
        return p;
    }
    size_t c = 0;
    do {
        if ( delimiter == *p ) {
            p++;
            break;
        }
        if ( '\0' == *p ) {
            break;
        }
        if ( c == *out_buf_size ) {
            break;
        }
        *out_buf = *p;
        out_buf++;
        p++;
        c++;

    } while(*p);
    *out_buf = '\0';
    *out_buf_size = c;
    return p;
}

static void setup_node_address(gnb_core_t *gnb_core, char *node_address_string) {
    int ret;
    char *p = node_address_string;
    char line_buffer[1024 + 1];
    size_t line_buffer_size;
    gnb_node_t *node;
    gnb_address_t address_st;
    gnb_address_list_t *static_address_list;
    gnb_address_list_t *dynamic_address_list;
    gnb_address_list_t *resolv_address_list;
    gnb_address_list_t *push_address_list;
    int num;
    char attrib_string[16+1];
    gnb_uuid_t uuid64;
    char     host_string[INET6_ADDRSTRLEN+1];
    uint16_t port = 0;
    int i = 0;
    i = 0;
    do {
        line_buffer_size = 1024;
        p = gnb_string_pattern(p, ',', line_buffer, &line_buffer_size);
        if ( NULL == p ) {
            break;
        }
        ret = gnb_test_field_separator(line_buffer);
        if ( GNB_CONF_FIELD_SEPARATOR_TYPE_SLASH == ret ) {
            num = sscanf(line_buffer,"%16[^/]/%llu/%46[^/]/%hu\n", attrib_string, &uuid64, host_string, &port);
        } else if ( GNB_CONF_FIELD_SEPARATOR_TYPE_VERTICAL == ret ) {
            num = sscanf(line_buffer,"%16[^|]|%llu|%46[^|]|%hu\n", attrib_string, &uuid64, host_string, &port);
        } else {
            num = 0;
        }
        if ( 4 != num ) {
            continue;
        }
        if ( NULL!=check_domain_name(host_string) ) {
            //域名
            continue;
        }
        memset(&address_st, 0, sizeof(gnb_address_t));
        address_st.port = htons(port);
        if ( NULL != strchr(host_string, '.') ) {
            //ipv4
            if ( 1 != inet_pton(AF_INET, host_string, (struct in_addr *)&address_st.m_address4) ) {
                continue;
            }
            address_st.type = AF_INET;
        } else if ( NULL != strchr(host_string, ':') ) {
            //ipv6
            if ( 1 != inet_pton(AF_INET6, host_string, (struct in_addr *)&address_st.m_address6) ) {
                continue;
            }
            address_st.type = AF_INET6;
        } else {
            continue;
        }
        //加入到 index address list
        if ( NULL != strchr(attrib_string, 'i') && uuid64 != gnb_core->local_node->uuid64 ) {
            gnb_address_list_update(gnb_core->index_address_ring.address_list, &address_st);
        }
        if ( NULL != strchr(attrib_string, 'u') && uuid64 != gnb_core->local_node->uuid64 ) {
            gnb_address_list_update(gnb_core->fwdu0_address_ring.address_list, &address_st);
        }
        node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, uuid64);
        if ( NULL==node ) {
            continue;
        }
        /* The STATIC status bits alias PONG and expire. Keep the configured
         * endpoint's eligibility for heartbeats independent of liveness. */
        if (address_st.port != 0)
            node->type |= GNB_NODE_TYPE_STATIC_ADDR;
        static_address_list = (gnb_address_list_t *)&node->static_address_block;
        dynamic_address_list = (gnb_address_list_t *)&node->dynamic_address_block;
        resolv_address_list = (gnb_address_list_t *)&node->resolv_address_block;
        push_address_list = (gnb_address_list_t *)&node->push_address_block;

        if ( AF_INET6 == address_st.type ) {
            gnb_address_list_update(static_address_list, &address_st);
            node->udp_addr_status |= GNB_NODE_STATUS_IPV6_STATIC;
            node->udp_sockaddr6.sin6_family = AF_INET6;
            node->udp_sockaddr6.sin6_port = address_st.port;
            memcpy(&node->udp_sockaddr6.sin6_addr, address_st.m_address6, 16);
        } else if ( AF_INET == address_st.type ) {
            gnb_address_list_update(static_address_list, &address_st);
            node->udp_addr_status |= GNB_NODE_STATUS_IPV4_STATIC;
            node->udp_sockaddr4.sin_family = AF_INET;
            node->udp_sockaddr4.sin_port = address_st.port;
            memcpy(&node->udp_sockaddr4.sin_addr, address_st.m_address4, 4);
        }

        if ( NULL != strchr(attrib_string, 'i') ) {
            node->type |= GNB_NODE_TYPE_IDX;
        }
        if ( NULL != strchr(attrib_string, 'r') ) {
            node->type |= GNB_NODE_TYPE_RELAY;
        }
        if ( NULL != strchr(attrib_string, 's') ) {
            node->type |= GNB_NODE_TYPE_SLIENCE;
        }
        if ( NULL != strchr(attrib_string, 'f') && uuid64 != gnb_core->local_node->uuid64 ) {
            node->type |= GNB_NODE_TYPE_FWD;
            gnb_add_forward_node_ring(gnb_core, uuid64);
        }

    } while (p);

}

static void setup_node_route(gnb_core_t *gnb_core, char *node_route_string) {
    char *p = node_route_string;
    char line_buffer[1024+1];
    size_t line_buffer_size;
    gnb_uuid_t uuid64;
    uint32_t tun_addr4;
    uint32_t tun_subnet_addr4;
    uint32_t tun_netmask_addr4;
    int prefix_len;
    int is_host_tun_ip;
    char tun_ipv4_string[INET_ADDRSTRLEN+1];
    char tun_ipv6_string[INET6_ADDRSTRLEN+1];
    gnb_node_t *node;
    gnb_temp_cidr_table_stack_t temp_cidr_stack;

    memset(&temp_cidr_stack, 0, sizeof(gnb_temp_cidr_table_stack_t));
    temp_cidr_stack.list.size = GNB_CIDR_MAX_PREFIX_LEN + 1;

    gnb_core->node_nums = 0;

    do {
        line_buffer_size = 1024;
        p = gnb_string_pattern(p, ',', line_buffer, &line_buffer_size);
        if ( NULL == p ) {
            break;
        }
        if ( NULL != check_node_route(line_buffer) ) {
            continue;
        }
        if ( 0 != gnb_parse_route4_config_line(line_buffer, &uuid64, tun_ipv4_string, &tun_addr4, &tun_netmask_addr4, &prefix_len) ) {
            GNB_ERROR1(gnb_core->log, GNB_LOG_ID_CORE, "invalid lite route config: '%s'\n", line_buffer);
            continue;
        }
        node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, uuid64);
        if ( NULL == node ) {
            if ( gnb_core->node_nums >= 256 ) {
                GNB_ERROR1(gnb_core->log, GNB_LOG_ID_CORE, "lite mode max node num(256) exceeded, skip node=%llu\n", uuid64);
                continue;
            }
            node = gnb_node_init(gnb_core, uuid64);
            GNB_HASH32_UINT64_SET(gnb_core->uuid_node_map, uuid64, node);
            gnb_core->node_nums++;
        }
        tun_subnet_addr4 = tun_addr4 & tun_netmask_addr4;
        char *p_byte = (char *)&tun_addr4;
        is_host_tun_ip = 0;
        if ( 0 == node->tun_addr4.s_addr ) {
            if ( prefix_len > 0 && prefix_len < 32 ) {
                if ( tun_addr4 != tun_subnet_addr4 ) {
                    is_host_tun_ip = 1;
                }
            } else if ( 32 == prefix_len && 0 != p_byte[3] ) {
                is_host_tun_ip = 1;
            }
        }
        if ( is_host_tun_ip ) {
            // tun_addr4 当前版本只能被设一次，今后可能会支持多个虚拟ip
            node->tun_addr4.s_addr = tun_addr4;
            node->tun_netmask_addr4.s_addr = tun_netmask_addr4;
            node->tun_subnet_addr4.s_addr = tun_subnet_addr4;
            snprintf(tun_ipv6_string, INET6_ADDRSTRLEN, "64:ff9b::%s", tun_ipv4_string);
            inet_pton(AF_INET6, tun_ipv6_string, (struct in6_addr *)&node->tun_ipv6_addr);
            GNB_HASH32_UINT32_SET(gnb_core->ipv4_node_map, node->tun_addr4.s_addr, node);
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "lite route set node=%llu host tun_addr4=%s/%d netmask=%s\n",
                     node->uuid64, GNB_IN4_ADDR_PLAINTEXT1(&node->tun_addr4.s_addr),
                     prefix_len, GNB_IN4_ADDR_PLAINTEXT2(&node->tun_netmask_addr4.s_addr));
        } else {
            gnb_add_temp_cidr_routenode_ring(gnb_core, &temp_cidr_stack.list, prefix_len, tun_subnet_addr4, node);
        }
    } while (1);

    gnb_commit_cidr_route_table_list(gnb_core, &temp_cidr_stack.list);
}

void gnb_config_lite(gnb_core_t *gnb_core) {
    /* 预留 "i|0|" 前缀空间（4 字节），完整容纳最长 1023 字节的 item_buffer */
    char index_node_address_string[1024 + 8];
    int i;
    if ( NULL == gnb_conf_ext_lite.node_route_string ) {
        gnb_conf_ext_lite.node_route_string = "1001|10.1.0.1|255.255.0.0,1002|10.1.0.2|255.255.0.0,1003|10.1.0.3|255.255.0.0,1004|10.1.0.4|255.255.0.0,1005|10.1.0.5|255.255.0.0";
    }
    setup_node_route(gnb_core, gnb_conf_ext_lite.node_route_string);
    gnb_core->ctl_block->node_zone->node_num   = gnb_core->node_nums;
    gnb_core->ctl_block->core_zone->local_uuid = gnb_core->conf->local_uuid;
    gnb_init_node_key512(gnb_core);
    gnb_core->local_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, gnb_core->conf->local_uuid);
    if ( NULL==gnb_core->local_node ) {
        printf("miss local_node[%llu] is NULL\n", gnb_core->conf->local_uuid);
        exit(1);
    }
    if ( NULL != gnb_conf_ext_lite.index_address_string ) {
        char *p = gnb_conf_ext_lite.index_address_string;
        char item_buffer[1024];
        size_t item_buffer_size;
        do {
            item_buffer_size = sizeof(item_buffer) - 1;
            p = gnb_string_pattern(p, ',', item_buffer, &item_buffer_size);
            if ( NULL == p ) {
                break;
            }
            if ( 0 == item_buffer_size ) {
                continue;
            }
            snprintf(index_node_address_string, sizeof(index_node_address_string), "i|0|%s", item_buffer);
            for ( i = 0; '\0' != index_node_address_string[i]; i++ ) {
                if ( '/' == index_node_address_string[i] ) {
                    index_node_address_string[i] = '|';
                }
            }
            setup_node_address(gnb_core, index_node_address_string);
        } while ( '\0' != *p );
    }
    if ( NULL != gnb_conf_ext_lite.node_address_string ) {
        setup_node_address(gnb_core, gnb_conf_ext_lite.node_address_string);
    }
    gnb_core->local_node->udp_sockaddr6.sin6_port = htons(gnb_core->conf->udp6_ports[0]);
    gnb_core->local_node->udp_sockaddr4.sin_port  = htons(gnb_core->conf->udp4_ports[0]);
    gnb_core->local_node->tun_sin_port4 = htons(gnb_core->conf->udp4_ports[0]);
}
