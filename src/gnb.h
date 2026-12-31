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

#ifndef GNB_H
#define GNB_H

#include "gnb_platform.h"

#ifdef __UNIX_LIKE_OS__
#include <stdint.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#endif

#ifdef _WIN32
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#define _POSIX
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "gnb_alloc.h"
#include "gnb_hash32.h"
#include "gnb_payload16.h"
#include "gnb_node_type.h"
#include "gnb_core_frame_type_defs.h"
#include "gnb_tun_drv.h"
#include "gnb_pf.h"
#include "gnb_address.h"
#include "gnb_worker.h"
#include "gnb_conf_type.h"
#include "gnb_node_type.h"
#include "gnb_ctl_block.h"
#include "gnb_log.h"
#include "gnb_version.h"

struct gnb_utc_service;
struct gnb_utc_table;

#define GNB_CIDR_MAX_PREFIX_LEN 32

/* 单个 CIDR 前缀子网路由表:
   prefix_len 取值 1~32 (0.0.0.0 不建表);
   node_ring_map 以子网网络地址(uint32, 网络字节序)作为 key, value 为 gnb_node_ring_t *,
   用于支持同一子网挂载多个出口网关节点实现主备容错或负载均衡 */
typedef struct _gnb_cidr_route_table_t {
    uint8_t prefix_len;
    uint32_t netmask;
    gnb_hash32_map_t *node_ring_map;
} gnb_cidr_route_table_t;

/* CIDR 子网路由表数组 (Zero-Length Array):
   - 构建阶段: 作为栈上 0..32 临时大表 (gnb_temp_cidr_table_stack_t) 按 prefix_len 直接索引;
   - 运行阶段: 按非空前缀数精确分配到 gnb_core->cidr_route_table_list, 按 prefix_len 32->1 降序排列, 查表时跳过空表 */
typedef struct _gnb_cidr_route_table_list_t {
    uint32_t size;
    uint32_t num;
    gnb_cidr_route_table_t array[0];
} gnb_cidr_route_table_list_t;

/* 路由加载阶段在栈上使用的 0..32 临时大 CIDR 表容器 (536 字节, 函数退出自动出栈释放) */
typedef union _gnb_temp_cidr_table_stack_t {
    gnb_cidr_route_table_list_t list;
    char block[sizeof(gnb_cidr_route_table_list_t) + sizeof(gnb_cidr_route_table_t) * (GNB_CIDR_MAX_PREFIX_LEN + 1)];
} gnb_temp_cidr_table_stack_t;

#include <pthread.h>
#include "gnb_uf_window.h"

typedef struct _gnb_core_t {
    struct gnb_fl_policy *friend_lan;
    pthread_mutex_t uf_receive_lock;
    gnb_uf_window_t *uf_windows;
#ifndef GNB_NO_PROBE
    struct gnb_probe *probe;
#endif
    struct gnb_utc_service *utc_service;
    struct gnb_utc_table *utc_policy; /* optional; attach before workers start */
    gnb_heap_t *heap;
    gnb_heap_t *heap_lru32;
    gnb_conf_t *conf;
    gnb_ctl_block_t  *ctl_block;

    char *ifname;
    char *if_device_string;
    gnb_node_t *local_node;
    /* 设计说明：当前保留在 gnb_core_t 上以维持既有转发路径稳定，后续再视需要优化。 */
    gnb_node_t *select_fwd_node;

    gnb_node_ring_t index_node_ring;
    gnb_node_ring_t fwd_node_ring;
    gnb_address_ring_t index_address_ring;
    gnb_address_ring_t fwdu0_address_ring;

    int time_seed_update_factor;
    unsigned char time_seed[64];

    unsigned char *ed25519_private_key;
    unsigned char *ed25519_public_key;

	gnb_uint64_t node_nums;
    gnb_hash32_map_t *uuid_node_map;   // 以节点的 uuid64 作为 key 的 node 表 (value: gnb_node_t *)
    gnb_hash32_map_t *ipv4_node_map;   // 以节点的虚拟 IPv4 主机地址作为 key 的 node 表 (value: gnb_node_t *)

    /* 非空 CIDR 子网路由表数组 (按 prefix_len 32->1 降序排列, 仅存放有数据的前缀表, 0.0.0.0 不建表) */
    gnb_cidr_route_table_list_t *cidr_route_table_list;

    //不同主模块可以按照模块内部的方式使用这些表,由使用的相关联的模块来初始化这两组表
    //这组张表是整型为key
    gnb_hash32_map_t *int32_map0;
    gnb_hash32_map_t *int32_map1;
    gnb_hash32_map_t *int32_map2;

    //这组表是整型为 string
    gnb_hash32_map_t *string_map0;
    gnb_hash32_map_t *string_map1;
    gnb_hash32_map_t *string_map2;

    int tun_fd;
    int udp_ipv6_sockets[GNB_MAX_UDP6_SOCKET_NUM];
    int udp_ipv4_sockets[GNB_MAX_UDP4_SOCKET_NUM];

    gnb_tun_drv_t *drv;

    gnb_payload16_t     *inet_payload0;
    gnb_payload16_t     *tun_payload0;
    gnb_payload16_t     *inet_payload;
    gnb_payload16_t     *tun_payload;

    gnb_worker_t   *primary_worker;
    gnb_worker_t   *node_worker;
    gnb_worker_t   *index_worker;
    gnb_worker_t   *index_service_worker;
    gnb_worker_t   *detect_worker;

    gnb_worker_ring_t *pf_worker_ring;
    //route ip frame 类型的 paylaod 的 head size
    size_t route_frame_head_size;

    //把 tun 数据读入 payload 时给pf过程构建的frame首部预留的空间
    //这样构建的 payload 可以直接发送出去，尽量避免了pf过程发生内存拷贝
    size_t tun_payload_offset;

    struct timeval now_timeval;
    uint64_t now_time_sec;
    uint64_t now_time_usec;
    gnb_log_ctx_t    *log;

    void *platform_ctx;
} gnb_core_t;

#define GNB_ADDR_TYPE_NONE              (0x0)
#define GNB_ADDR_TYPE_IPV4              (0x1)
#define GNB_ADDR_TYPE_IPV6              (0x1 << 1)

#define GNB_LOG_ID_CORE                  0
#define GNB_LOG_ID_PF                    1
#define GNB_LOG_ID_MAIN_WORKER           2
#define GNB_LOG_ID_NODE_WORKER           3
#define GNB_LOG_ID_INDEX_WORKER          4
#define GNB_LOG_ID_INDEX_SERVICE_WORKER  5
#define GNB_LOG_ID_DETECT_WORKER         6

#endif
