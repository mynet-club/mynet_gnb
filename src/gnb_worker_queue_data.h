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

#ifndef GNB_NODE_WORKER_QUEUE_DATA_H
#define GNB_NODE_WORKER_QUEUE_DATA_H

#include <stdint.h>

typedef struct _gnb_node_t gnb_node_t;
typedef struct _gnb_payload16_t gnb_payload16_t;
typedef struct _gnb_sockaddress_t gnb_sockaddress_t;

typedef struct _gnb_node_worker_in_data_t {
    gnb_sockaddress_t  node_addr_st;
    uint8_t            socket_idx;
    uint64_t received_usec; /* internal queue only, never serialized */
    gnb_payload16_t    payload_st __attribute__((aligned(8)));
} gnb_worker_in_data_t;

typedef struct _gnb_worker_queue_data_t {
    #define GNB_WORKER_QUEUE_DATA_TYPE_NODE_IN   0x1
    #define GNB_WORKER_QUEUE_DATA_TYPE_NODE_OUT  0x2
    int  type;
    union worker_data {
        gnb_worker_in_data_t    node_in;
    } data;
    //这里可以定义宏方便操作union
} gnb_worker_queue_data_t;

/* 设计定论（Worker 队列块尺寸 640B 核算）：
 * 嵌入式环境下需严格控制队列内存，同时须容纳最大控制帧 push_addr_frame_t（入队需求 548 字节，
 * 原 512 字节会导致 PUSH_ADDR 被丢弃）；640 字节兼顾结构体边界余量且为 64 字节 CPU 缓存行整数倍，切勿随意调小。 */
#define GNB_NODE_WORKER_QUEUE_BLOCK_SIZE          640
#define GNB_INDEX_WORKER_QUEUE_BLOCK_SIZE         640
#define GNB_INDEX_SERVICE_WORKER_QUEUE_BLOCK_SIZE 640

#endif
