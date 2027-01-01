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
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "gnb.h"
#include "gnb_frame_valid.h"
#include "gnb_utc.h"
#include "gnb_extensions.h"

#ifdef __UNIX_LIKE_OS__
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <sys/time.h>
#endif

#ifdef _WIN32

#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600

#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

#define _POSIX
#define __USE_MINGW_ALARM
#endif

#include <signal.h>
#include <errno.h>
#include <pthread.h>

#include "gnb_node.h"
#include "gnb_ring_buffer_fixed.h"
#include "gnb_worker_queue_data.h"
#include "gnb_ur1_frame_type.h"
#include "gnb_time.h"
#include "gnb_binary.h"
#include "crypto/xor/xor.h"

#ifdef __UNIX_LIKE_OS__
void bind_socket_if(gnb_core_t *gnb_core);
#endif

gnb_pf_t* gnb_find_pf_mod_by_name(const char *name);

#ifdef __ANDROID__
#include "gnb_android_poll.h"
#ifdef MYNET_ANDROID_RX_STATS
extern void mynet_rx_observe(int valid, int ipframe);
#endif
#include <sys/eventfd.h>
#endif

typedef struct _primary_worker_ctx_t {
#ifdef __ANDROID__
    int stop_fd;
    int started;
#endif
    gnb_core_t *gnb_core;
    gnb_pf_core_t  *pf_core;
    pthread_t tun_udp_loop_thread;
#ifdef _WIN32
    HANDLE hStopEvent;
#endif
} primary_worker_ctx_t;

#pragma pack(push, 1)
typedef struct _gnb_ur0_frame_head_t {
    uint8_t  dst_addr4[4];
    uint16_t dst_port4;
    unsigned char passcode[4];
} __attribute__ ((__packed__)) gnb_ur0_frame_head_t;
#pragma pack(pop)

gnb_worker_t * select_pf_worker(gnb_core_t *gnb_core){
    gnb_worker_t *pf_worker = NULL;
    pf_worker = gnb_core->pf_worker_ring->worker[ gnb_core->pf_worker_ring->cur_idx ];
    gnb_core->pf_worker_ring->cur_idx++;
    if ( gnb_core->pf_worker_ring->cur_idx >= gnb_core->pf_worker_ring->size ) {
        gnb_core->pf_worker_ring->cur_idx = 0;
    }
    return pf_worker;
}

void gnb_send_ur0_frame(gnb_core_t *gnb_core, gnb_node_t *dst_node, gnb_payload16_t *payload) {
    if (gnb_utc_action(gnb_core, dst_node->uuid64) != GNB_UTC_NATIVE) return;
    unsigned char buffer[gnb_core->conf->payload_block_size];
    gnb_payload16_t *fwd_payload = (gnb_payload16_t *)buffer;
    gnb_address_t *dst_address = gnb_select_available_address4(gnb_core, dst_node);
    gnb_address_t node_address_st;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    char address_string2[GNB_IP6_PORT_STRING_SIZE];
    if( NULL == dst_address ) {
        if ( 0 != dst_node->udp_sockaddr4.sin_port ) {
            node_address_st.type = AF_INET;
            memcpy(&node_address_st.m_address4, &dst_node->udp_sockaddr4.sin_addr.s_addr, 4);
            node_address_st.port = dst_node->udp_sockaddr4.sin_port;
            dst_address = &node_address_st;
        }
    }
    if ( NULL == dst_address ) {
        return;
    }
    gnb_address_t *fwd_address = &gnb_core->fwdu0_address_ring.address_list->array[0];
    gnb_ur0_frame_head_t *ur0_frame_head = (gnb_ur0_frame_head_t *)fwd_payload->data;
    fwd_payload->type = GNB_PAYLOAD_TYPE_UR0;
    memcpy(ur0_frame_head->dst_addr4, &dst_address->m_address4, 4);
    ur0_frame_head->dst_port4 = dst_address->port;
    memcpy(ur0_frame_head->passcode, gnb_core->conf->crypto_passcode, 4);
    /* 设计定论（源头 128 字节安全余量）：
     * 本函数仅由 TUN 发包路径调用，入口 read_tun 已将长度严格限制在 payload_in_block_size
     * （payload_block_size - 128）以内，封装 UR0 头部后距栈缓冲末尾仍有充足余量，无需重复做长度检查。 */
    uint16_t payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    memcpy(fwd_payload->data + sizeof(gnb_ur0_frame_head_t), payload, payload_size);
    gnb_payload16_set_data_len(fwd_payload, sizeof(gnb_ur0_frame_head_t) + payload_size);
    gnb_send_to_address(gnb_core, fwd_address, fwd_payload);
    if ( 1==gnb_core->conf->if_dump ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "send ur0 local =>[%s]=>dst_addr[%s:%d]\n",
                 gnb_address_port_str(fwd_address,address_string1,gnb_core->conf->addr_secure),
                 gnb_in4_addr_str(ur0_frame_head->dst_addr4,address_string2,gnb_core->conf->addr_secure),
                 ntohs(ur0_frame_head->dst_port4)
        );
    }
}

static void handle_ur0_frame(gnb_core_t *gnb_core, gnb_payload16_t *payload, gnb_sockaddress_t *source_node_addr) {
    uint16_t data_len = GNB_PAYLOAD16_DATA_SIZE(payload);
    // 校验基础长度，必须足以容纳 UR0 头(10字节)与内嵌报文头(4字节)
    if ( data_len < sizeof(gnb_ur0_frame_head_t) + GNB_PAYLOAD16_HEAD_SIZE ) {
        return;
    }
    gnb_payload16_t *fwd_payload = (gnb_payload16_t *)(payload->data + sizeof(gnb_ur0_frame_head_t));
    uint16_t fwd_payload_size = GNB_PAYLOAD16_FRAME_SIZE(fwd_payload);
    //校验内层报文长度，避免不正确的超出实际长度的 fwd_payload_size
    if ( fwd_payload_size < GNB_PAYLOAD16_HEAD_SIZE || fwd_payload_size > (data_len - sizeof(gnb_ur0_frame_head_t)) ) {
        return;
    }
    //检查 passcode
    gnb_ur0_frame_head_t *ur0_frame_head = (gnb_ur0_frame_head_t *)payload->data;
    gnb_address_t dst_address_st;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    char address_string2[GNB_IP6_PORT_STRING_SIZE];
    memset(&dst_address_st, 0, sizeof(gnb_address_t));
    dst_address_st.type = AF_INET;
    memcpy(&dst_address_st.address.addr4, ur0_frame_head->dst_addr4, 4);
    dst_address_st.port = ur0_frame_head->dst_port4;
    if ( 0 != memcmp(ur0_frame_head->passcode, gnb_core->conf->crypto_passcode, 4) ) {
        if ( 1==gnb_core->conf->if_dump ) {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle ur0 =>[%s] passcode invalid\n",
                     gnb_address_port_str(&dst_address_st,address_string1,gnb_core->conf->addr_secure)
            );
        }
        return;
    }
    gnb_send_to_address(gnb_core, &dst_address_st, fwd_payload);
    if ( 1==gnb_core->conf->if_dump ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle ur0 %s => %s\n",
                 gnb_sockaddress_port_str(source_node_addr,address_string1,gnb_core->conf->addr_secure),
                 gnb_address_port_str(&dst_address_st,address_string2,gnb_core->conf->addr_secure)
        );
    }
}

static void handle_ur1_frame(gnb_core_t *gnb_core, gnb_payload16_t *payload, gnb_sockaddress_t *node_addr) {
    gnb_address_t ur1_address_st;
    gnb_uuid_t src_uuid64;
    gnb_uuid_t dst_uuid64;
    gnb_node_t *src_node;
    gnb_node_t *dst_node;
    uint16_t data_size;
    unsigned char *ur1_data;
    uint16_t ur1_data_size;
    unsigned char verifycode[4];
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    char address_string2[GNB_IP6_PORT_STRING_SIZE];
    #define GNB_UR1_SOURCE_UNSET  0
    //payload来自 App
    #define GNB_UR1_SOURCE_APP    1
    //payload来自 gnb node
    #define GNB_UR1_SOURCE_NODE   2
    int ur1_source = GNB_UR1_SOURCE_UNSET;
    data_size = GNB_PAYLOAD16_DATA_SIZE(payload);
    /*
      UR1 载荷至少需 4 字节数据：
      后续加密校验码 (verifycode) 需要从明文首部取 2 字节、尾部取 2 字节。
      若低于 4 字节，计算 ur1_data[ur1_data_size-2] 会发生下溢导致负索引越界读取。
    */
    if ( data_size < sizeof(gnb_ur1_frame_head_t) + 4 ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload size error!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
        );
        return;
    }
    gnb_ur1_frame_head_t *ur1_frame_head = (gnb_ur1_frame_head_t *)payload->data;
    if ( ur1_frame_head->ttl > 2 ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload ttl=%d error!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 ur1_frame_head->ttl
        );
        return;
    }
    if ( 0 != memcmp(ur1_frame_head->passcode, gnb_core->conf->crypto_passcode, 4) ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload passcode error!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
        );
        return;
    }
    dst_uuid64 = gnb_ntohll(ur1_frame_head->dst_uuid64);
    if ( 0==dst_uuid64 ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload dst_node=%llu error!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 dst_uuid64
        );
        return;
    }
    dst_node = (gnb_node_t *)GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, dst_uuid64);
    if ( NULL==dst_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload dst_node=%llu not found!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 dst_uuid64
        );
        return;
    }
    // 0==src_uuid64 说明 payload 来自应用端, 需要为 payload 设置 src_uuid64,src_addr,ttl
    if ( 0 == ur1_frame_head->src_uuid64 ) {
        ur1_frame_head->src_uuid64 = gnb_htonll(gnb_core->local_node->uuid64);
        ur1_frame_head->ttl = 2;
        if ( AF_INET6 == node_addr->addr_type ) {
            //IPV6:bit=0
            payload->sub_type &= ~(GNB_PAYLOAD_SUB_TYPE_UR1_SRC_ADDRESS4);
            memcpy(ur1_frame_head->src_addr, &node_addr->addr.in6.sin6_addr, 16);
            ur1_frame_head->src_port = node_addr->addr.in6.sin6_port;
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s dst_node=%llu src_uuid64=0 set src_addr=%s:%d\n",
                     gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                     dst_uuid64,
                     gnb_in6_addr_str(ur1_frame_head->src_addr,address_string2,gnb_core->conf->addr_secure),
                     ntohs(ur1_frame_head->src_port)
            );
        } else if ( AF_INET == node_addr->addr_type ) {
            //IPV4:bit=1
            payload->sub_type |= GNB_PAYLOAD_SUB_TYPE_UR1_SRC_ADDRESS4;
            memcpy(ur1_frame_head->src_addr, &node_addr->addr.in.sin_addr, 4);
            ur1_frame_head->src_port = node_addr->addr.in.sin_port;
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s dst_node=%llu src_uuid64=0 set src_addr=%s:%d\n",
                     gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                     dst_uuid64,
                     gnb_in4_addr_str(ur1_frame_head->src_addr,address_string2,gnb_core->conf->addr_secure),
                     ntohs(ur1_frame_head->src_port)
            );
        } else {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s dst_node=%llu in addr_type error\n",
                     gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                     dst_uuid64
            );
            return;
        }
        ur1_source = GNB_UR1_SOURCE_APP;
    } else {
        ur1_source = GNB_UR1_SOURCE_NODE;
        if ( ur1_frame_head->ttl > 0 ) {
            ur1_frame_head->ttl--;
        }
    }
    src_uuid64 = gnb_ntohll(ur1_frame_head->src_uuid64);
    if (gnb_utc_action(gnb_core, src_uuid64) != GNB_UTC_NATIVE ||
        gnb_utc_action(gnb_core, dst_uuid64) != GNB_UTC_NATIVE) return;
    src_node = (gnb_node_t *)GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, src_uuid64);
    if ( NULL==src_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload src_node=%llu not found!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 src_uuid64
        );
        return;
    }
    ur1_data = payload->data + sizeof(gnb_ur1_frame_head_t);
    ur1_data_size = data_size - sizeof(gnb_ur1_frame_head_t);
    //payload 来自一个 gnb node 或 App 设置目的节点就是本地节点
    if ( dst_uuid64 == gnb_core->local_node->uuid64 ) {
        memset(&ur1_address_st, 0, sizeof(gnb_address_t));
        ur1_address_st.port = ur1_frame_head->dst_port;
        if ( !(payload->sub_type & GNB_PAYLOAD_SUB_TYPE_UR1_DST_ADDRESS4) ) {
            //IPV6
            ur1_address_st.type = AF_INET6;
            memcpy(&ur1_address_st.m_address6, ur1_frame_head->dst_addr, 16);
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s src_uuid=%llu dst_node=%llu payload to host dst=%s:%d\n",
                     gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                     gnb_ntohll(ur1_frame_head->src_uuid64),
                     dst_uuid64,
                     gnb_in6_addr_str(&ur1_address_st.m_address6,address_string2,gnb_core->conf->addr_secure),
                     ntohs(ur1_address_st.port)
            );
        } else  {
            //IPV4
            ur1_address_st.type = AF_INET;
            memcpy(&ur1_address_st.m_address4, ur1_frame_head->dst_addr, 4);
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s src_uuid=%llu dst_node=%llu payload to host dst=%s:%d\n",
                     gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                     gnb_ntohll(ur1_frame_head->src_uuid64),
                     dst_uuid64,
                     gnb_in4_addr_str(&ur1_address_st.m_address4,address_string2,gnb_core->conf->addr_secure),
                     ntohs(ur1_address_st.port)
            );
        }
        if ( ur1_frame_head->src_uuid64 != ur1_frame_head->dst_uuid64) {
            //解密
            xor_crypto(src_node->crypto_key, (unsigned char *)ur1_data, ur1_data_size);
            verifycode[0] = ur1_data[0];
            verifycode[1] = ur1_data[1];
            verifycode[2] = ur1_data[ur1_data_size-2];
            verifycode[3] = ur1_data[ur1_data_size-1];
            if ( 0 != memcmp(ur1_frame_head->verifycode, verifycode, 4) ) {
                GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload verifycode error by crypto_key!\n",
                         gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
                );
                //先用 crypto_key 再次异或还原原始密文，再尝试用旧通信密钥解密
                xor_crypto(src_node->crypto_key, (unsigned char *)ur1_data, ur1_data_size);
                xor_crypto(src_node->pre_crypto_key, (unsigned char *)ur1_data, ur1_data_size);
                verifycode[0] = ur1_data[0];
                verifycode[1] = ur1_data[1];
                verifycode[2] = ur1_data[ur1_data_size-2];
                verifycode[3] = ur1_data[ur1_data_size-1];
                if ( 0 != memcmp(ur1_frame_head->verifycode, verifycode, 4) ) {
                    GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload verifycode error by pre_crypto_key!\n",
                             gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure)
                    );
                    return;
                }
            }
        }
        //payload 转发到指定 host and port 
        if ( payload->sub_type & GNB_PAYLOAD_SUB_TYPE_UR1_HEADER ) {
            gnb_send_to_address(gnb_core, &ur1_address_st, payload);
            GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame payload relay to %s with frame header\n",
                     gnb_address_port_str(&ur1_address_st,address_string1,gnb_core->conf->addr_secure)
            );
        } else {
            //skip frame header
            gnb_send_udata_to_address(gnb_core,&ur1_address_st, payload->data + sizeof(gnb_ur1_frame_head_t), data_size - sizeof(gnb_ur1_frame_head_t));
            GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame payload relay to %s without frame header\n",
                     gnb_address_port_str(&ur1_address_st,address_string1,gnb_core->conf->addr_secure)
            );
        }
        return;
    }
    //payload 转发到指定 gnb node
    if (  GNB_UR1_SOURCE_APP == ur1_source && dst_uuid64 != gnb_core->local_node->uuid64 ) {
        //第一个gnb node,执行加密
        /*
          verifycode 校验机制设计说明：
          1. 异或流加密 (xor_crypto) 本身无自校验能力，用错密钥解密也会静默成功（产出乱码）。
          2. 发送端在加密前，提取明文首 2 字节与尾 2 字节存入未加密的 verifycode[4] 作为指纹。
          3. 接收端解密后比对指纹：
              - 匹配成功：说明当前通信密钥 (crypto_key) 正确；
              - 匹配失败：尝试回退到旧通信密钥 (pre_crypto_key) 再次解密复查；
              - 两次均失败：判定为密钥不匹配或数据损坏，直接丢弃。
        */
        ur1_frame_head->verifycode[0] = ur1_data[0];
        ur1_frame_head->verifycode[1] = ur1_data[1];
        ur1_frame_head->verifycode[2] = ur1_data[ur1_data_size-2];
        ur1_frame_head->verifycode[3] = ur1_data[ur1_data_size-1];
        xor_crypto(dst_node->crypto_key, ur1_data, ur1_data_size);
        gnb_std_uf_forward_payload_to_node(gnb_core, dst_node, payload);
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s to dst node=%llu payload\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 dst_uuid64
        );
        return;
    } else if ( GNB_UR1_SOURCE_NODE == ur1_source && dst_uuid64 != gnb_core->local_node->uuid64 ) {
        if ( 0==ur1_frame_head->ttl ) {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "UR1 frame frome %s payload ttl=%d error!\n",
                     gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                     ur1_frame_head->ttl
            );
            return;
        }
        gnb_std_uf_forward_payload_to_node(gnb_core, dst_node, payload);
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame from %s src node=%llu to dst node=%llu payload relay!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 gnb_core->local_node->uuid64,
                 dst_uuid64
        );
    } else {
        GNB_LOG3(gnb_core->log,GNB_LOG_ID_MAIN_WORKER, "UR1 frame from %s src node=%llu to dst node=%llu ur1_source=%d, ttl==%d payload error!\n",
                 gnb_sockaddress_port_str(node_addr,address_string1,gnb_core->conf->addr_secure),
                 gnb_core->local_node->uuid64,
                 dst_uuid64,
                 ur1_source,
                 ur1_frame_head->ttl
        );
    }
}

static gnb_worker_queue_data_t* make_worker_receive_queue_data(gnb_core_t *gnb_core, gnb_worker_t *worker, gnb_sockaddress_t *node_addr, uint8_t socket_idx, gnb_payload16_t *payload) {
    uint16_t payload_size;
    size_t required_size;
    payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    required_size = sizeof(gnb_worker_queue_data_t) - GNB_PAYLOAD16_HEAD_SIZE + payload_size;
    if ( required_size > worker->ring_buffer_in->block_size ) {
        GNB_LOG1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER,
                 "worker[%s] drop payload type=%u sub_type=%u: payload_size=%u required=%zu > block_size=%zu\n",
                 worker->name, (unsigned int)payload->type, (unsigned int)payload->sub_type,
                 (unsigned int)payload_size, required_size, worker->ring_buffer_in->block_size);
        return NULL;
    }
    gnb_worker_queue_data_t *receive_queue_data = (gnb_worker_queue_data_t *)gnb_ring_buffer_fixed_push(worker->ring_buffer_in);
    if ( NULL == receive_queue_data ) {
        return NULL;
    }
    receive_queue_data->type = GNB_WORKER_QUEUE_DATA_TYPE_NODE_IN;
    memcpy(&receive_queue_data->data.node_in.node_addr_st, node_addr, sizeof(gnb_sockaddress_t));
    receive_queue_data->data.node_in.socket_idx = socket_idx;
    receive_queue_data->data.node_in.received_usec =
        payload->type == GNB_PAYLOAD_TYPE_NODE ? gnb_timestamp_usec() : 0;
    memcpy(&receive_queue_data->data.node_in.payload_st, payload, payload_size);
    return receive_queue_data;
}

static gnb_worker_queue_data_t* make_worker_send_queue_data(gnb_worker_t *worker, gnb_payload16_t *payload) {
    uint16_t payload_size;
    payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    if ((sizeof(gnb_worker_queue_data_t) - GNB_PAYLOAD16_HEAD_SIZE + payload_size) > worker->ring_buffer_out->block_size) {
        return NULL;
    }
    gnb_worker_queue_data_t *send_queue_data = (gnb_worker_queue_data_t *)gnb_ring_buffer_fixed_push(worker->ring_buffer_out);
    if ( NULL == send_queue_data ) {
        return NULL;
    }
    send_queue_data->type = GNB_WORKER_QUEUE_DATA_TYPE_NODE_OUT;
    memcpy(&send_queue_data->data.node_in.payload_st, payload, payload_size);
    return send_queue_data;
}

/* 跨平台共用 UDP 收包处理（与 handle_tun 保持对称，返回 ssize_t）：
 * >0: 成功读取的字节数; 0: 应用层 pf_worker 环形缓冲区满或未匹配协议族; <0: recvfrom 出错（保持 errno / WSAGetLastError 不被覆盖） */
static ssize_t handle_udp(gnb_core_t *gnb_core, gnb_pf_core_t *pf_core, uint8_t socket_idx, int af) {
    ssize_t n_recv;
    uint16_t payload_size;
    gnb_sockaddress_t node_addr_st;
    gnb_worker_t *pf_worker;
    gnb_worker_queue_data_t *receive_queue_data;
    gnb_payload16_t *inet_payload;
    char gnb_hex256_str1[256+1];
    if ( !gnb_core->conf->activate_tun ) {
        inet_payload = gnb_core->inet_payload;
        goto skip_tun;
    }
    if ( gnb_core->pf_worker_ring->size == 0 ) {
        inet_payload = gnb_core->inet_payload;
    } else {
        pf_worker = select_pf_worker(gnb_core);
        receive_queue_data = (gnb_worker_queue_data_t *)gnb_ring_buffer_fixed_push(pf_worker->ring_buffer_in);
        if ( NULL == receive_queue_data ) {
            return 0;
        }
        inet_payload = &receive_queue_data->data.node_in.payload_st;
    }

skip_tun:
    switch (af) {
        case AF_INET6:
            node_addr_st.socklen = sizeof(struct sockaddr_in6);
            n_recv = recvfrom(gnb_core->udp_ipv6_sockets[socket_idx], (void *)inet_payload, gnb_core->conf->payload_in_block_size, 0, (struct sockaddr *)&node_addr_st.addr.in6, &node_addr_st.socklen);
            node_addr_st.addr_type = AF_INET6;
            break;
        case AF_INET:
            node_addr_st.socklen = sizeof(struct sockaddr_in);
            n_recv = recvfrom(gnb_core->udp_ipv4_sockets[socket_idx], (void *)inet_payload, gnb_core->conf->payload_in_block_size, 0, (struct sockaddr *)&node_addr_st.addr.in, &node_addr_st.socklen);
            node_addr_st.addr_type = AF_INET;
            break;
        default:
            n_recv = 0;
            break;
    }

#ifdef MYNET_ANDROID_RX_STATS
    if (n_recv > 0) {
        int valid = n_recv >= GNB_PAYLOAD16_HEAD_SIZE && gnb_frame_valid(inet_payload, (size_t)n_recv);
        mynet_rx_observe(valid, valid && inet_payload->type == GNB_PAYLOAD_TYPE_IPFRAME);
    }
#endif
    if ( n_recv < GNB_PAYLOAD16_HEAD_SIZE ||
         !gnb_frame_valid(inet_payload, (size_t)n_recv) ) {
        goto finish;
    }
    
    if ( 1 == gnb_core->conf->if_dump ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Payload INET in buffer[%s..]\n",
                 gnb_get_hex_string256((void *)inet_payload,gnb_hex256_str1)
        );
    }
    node_addr_st.protocol = SOCK_DGRAM;
    payload_size = GNB_PAYLOAD16_FRAME_SIZE(inet_payload);
    if ( payload_size != n_recv || payload_size < GNB_PAYLOAD16_HEAD_SIZE ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle_udp n_recv=%lu payload_size=%u payload invalid!\n", n_recv, payload_size);
        goto finish;
    }
    if ( 1 == gnb_core->conf->activate_tun && GNB_PAYLOAD_TYPE_IPFRAME == inet_payload->type ) {
        if ( gnb_core->pf_worker_ring->size == 0 ) {
            gnb_pf_inet(gnb_core, pf_core, inet_payload, &node_addr_st);
        } else {
            receive_queue_data->type = GNB_WORKER_QUEUE_DATA_TYPE_NODE_IN;
            memcpy(&receive_queue_data->data.node_in.node_addr_st, &node_addr_st, sizeof(gnb_sockaddress_t));
            receive_queue_data->data.node_in.socket_idx = socket_idx;
            gnb_ring_buffer_fixed_push_submit(pf_worker->ring_buffer_in);
            pf_worker->notify(pf_worker);
        }
        goto finish;
    }
    //收到 index 类型的paload 就放到 index_worker 或 index_service_worker queue 中
    if( GNB_PAYLOAD_TYPE_INDEX == inet_payload->type ) {
        switch ( inet_payload->sub_type ) {
        case PAYLOAD_SUB_TYPE_POST_ADDR    :
        case PAYLOAD_SUB_TYPE_REQUEST_ADDR :
                if ( 0 == gnb_core->conf->activate_index_service_worker ) {
                    goto finish;
                }
                receive_queue_data = make_worker_receive_queue_data(gnb_core, gnb_core->index_service_worker, &node_addr_st, socket_idx, inet_payload);
                if ( NULL == receive_queue_data ) {
                    //ringbuffer is full or payload exceeds block_size
                    GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle_udp index_service_worker ringbuffer is full!\n");
                    goto finish;
                }
                gnb_ring_buffer_fixed_push_submit(gnb_core->index_service_worker->ring_buffer_in);
                gnb_core->index_service_worker->notify(gnb_core->index_service_worker);
             break;

        case PAYLOAD_SUB_TYPE_ECHO_ADDR    :
        case PAYLOAD_SUB_TYPE_PUSH_ADDR    :
        case PAYLOAD_SUB_TYPE_DETECT_ADDR  :
                if ( 0 == gnb_core->conf->activate_index_worker ) {
                    goto finish;
                }
                receive_queue_data = make_worker_receive_queue_data(gnb_core, gnb_core->index_worker, &node_addr_st, socket_idx, inet_payload);
                if ( NULL == receive_queue_data ) {
                    //ringbuffer is full or payload exceeds block_size
                    GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle_udp index_worker ringbuffer is full!\n");
                    goto finish;
                }
                gnb_ring_buffer_fixed_push_submit(gnb_core->index_worker->ring_buffer_in);
                gnb_core->index_worker->notify(gnb_core->index_worker);
            break;
        default :
            break;
        }
        goto finish;
    }

    //收到 node 类型的paload 就放到 node_worker queue 中
    if ( GNB_PAYLOAD_TYPE_NODE == inet_payload->type ) {
        if ( 0 == gnb_core->conf->activate_node_worker ) {
            goto finish;
        }
        receive_queue_data = make_worker_receive_queue_data(gnb_core, gnb_core->node_worker, &node_addr_st, socket_idx, inet_payload);
        if ( NULL == receive_queue_data ) {
            //ringbuffer is full
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle_udp node_worker ringbuffer is full!\n");
            goto finish;
        }
        gnb_ring_buffer_fixed_push_submit(gnb_core->node_worker->ring_buffer_in);
        gnb_core->node_worker->notify(gnb_core->node_worker);
        goto finish;
    }
    if ( GNB_PAYLOAD_TYPE_UR1 == inet_payload->type && 1 == gnb_core->conf->universal_relay1 ) {
        handle_ur1_frame(gnb_core, inet_payload, &node_addr_st);
        goto finish;
    }
    if ( GNB_PAYLOAD_TYPE_UR0 == inet_payload->type && 1 == gnb_core->conf->universal_relay0 ) {
        handle_ur0_frame(gnb_core, inet_payload, &node_addr_st);
        goto finish;
    }
finish:
    return n_recv;
}

static ssize_t handle_tun(gnb_core_t *gnb_core, gnb_pf_core_t *pf_core) {
    ssize_t rlen;
    gnb_worker_t *pf_worker;
    gnb_worker_queue_data_t *send_queue_data;
    char gnb_hex256_str1[256+1];
    //tun模式下这里得到的payload是ip分组, tap模式下是以太网分组,现在都是tun模式
    /* 设计定论：tun_payload 指向预分配的 >= 8192 字节固定缓冲块，后续读取首字节 IP 版本号不会发生页越界 */
    rlen = gnb_core->drv->read_tun(gnb_core, gnb_core->tun_payload->data + gnb_core->tun_payload_offset, gnb_core->conf->payload_in_block_size);
    if ( rlen<=0 ) {
        goto finish;
    }
    if ( 1 == gnb_core->conf->if_dump ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Payload TUN out buffer[%s..]\n",
                 gnb_get_hex_string128((void *)(gnb_core->tun_payload->data + gnb_core->tun_payload_offset),gnb_hex256_str1)
        );
    }
    gnb_payload16_set_size(gnb_core->tun_payload, GNB_PAYLOAD16_HEAD_SIZE + gnb_core->tun_payload_offset + rlen);
    if ( gnb_core->pf_worker_ring->size == 0 ) {
        gnb_pf_tun(gnb_core, pf_core, gnb_core->tun_payload);
    } else {
        pf_worker = select_pf_worker(gnb_core);
        send_queue_data = make_worker_send_queue_data(pf_worker, gnb_core->tun_payload);
        if ( NULL == send_queue_data ) {
            //ringbuffer is full
            goto finish;
        }
        gnb_ring_buffer_fixed_push_submit(pf_worker->ring_buffer_out);
        pf_worker->notify(pf_worker);
    }

finish:
    return rlen;
}

#ifdef _WIN32
/* Windows 单线程事件循环（WSAEventSelect + WSAWaitForMultipleEvents）：
 * 1. 句柄总数上限：1 (hStopEvent) + 1 (WinTun hReadEvent) + 4 (UDP6) + 16 (UDP4) = 22 <= MAXIMUM_WAIT_OBJECTS (64)；
 * 2. UDP 套接字经 WSAEventSelect 自动转为非阻塞，WinTun 改造后亦为非阻塞单次取包；
 * 3. 采用 idle 批量读取循环（每源每轮最多 32 包），全部读空后阻塞等待事件；
 * 4. 超时（100ms）唤醒时对各非阻塞源试读一次：若此前因应用层 pf_worker 环形缓冲区满跳过了 recvfrom，
 *    拥塞缓解后此试读会读出数据并恢复 Winsock 的 FD_READ 通知。 */
#define GNB_WIN32_MAX_WAIT_HANDLES (2 + GNB_MAX_UDP6_SOCKET_NUM + GNB_MAX_UDP4_SOCKET_NUM)
#define GNB_WIN32_BATCH_LIMIT      32
#define GNB_WIN32_UDP_BUF_SIZE     (1024 * 1024)

static void* tun_udp_loop_thread_func(void *data) {
    gnb_worker_t *gnb_worker = (gnb_worker_t *)data;
    primary_worker_ctx_t *primary_worker_ctx = gnb_worker->ctx;
    gnb_core_t *gnb_core = primary_worker_ctx->gnb_core;
    gnb_pf_core_t *pf_core = primary_worker_ctx->pf_core;

    HANDLE   wait_handles[GNB_WIN32_MAX_WAIT_HANDLES];
    DWORD    handle_count = 0;
    WSAEVENT udp6_events[GNB_MAX_UDP6_SOCKET_NUM];
    WSAEVENT udp4_events[GNB_MAX_UDP4_SOCKET_NUM];
    int      tun_active = 0;
    int      idle = 1;
    int      i;
    int      j;

    if ( NULL == primary_worker_ctx->hStopEvent ) {
        GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "primary_worker hStopEvent is NULL\n");
        gnb_worker->thread_worker_run_flag = 0;
        return NULL;
    }

    for ( i = 0; i < GNB_MAX_UDP6_SOCKET_NUM; i++ ) {
        udp6_events[i] = WSA_INVALID_EVENT;
    }
    for ( i = 0; i < GNB_MAX_UDP4_SOCKET_NUM; i++ ) {
        udp4_events[i] = WSA_INVALID_EVENT;
    }

    /* 槽位 0: 停机唤醒事件 */
    ResetEvent(primary_worker_ctx->hStopEvent);
    wait_handles[handle_count++] = primary_worker_ctx->hStopEvent;

    /* 中间槽位: 注册 IPv6 / IPv4 UDP 套接字事件 */
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
        for ( i = 0; i < gnb_core->conf->udp6_socket_num; i++ ) {
            SOCKET sock = (SOCKET)gnb_core->udp_ipv6_sockets[i];
            if ( gnb_core->udp_ipv6_sockets[i] < 0 ) {
                continue;
            }
            BOOL bFalse = FALSE;
            DWORD dwBytesReturned = 0;
            WSAIoctl(sock, SIO_UDP_CONNRESET, &bFalse, sizeof(bFalse), NULL, 0, &dwBytesReturned, NULL, NULL);
            /* WSAEventSelect 会将 socket 设为非阻塞，调大内核收发缓冲降低突发丢包 */
            int sock_buf_size = GNB_WIN32_UDP_BUF_SIZE;
            setsockopt(sock, SOL_SOCKET, SO_RCVBUF, (const char *)&sock_buf_size, sizeof(sock_buf_size));
            setsockopt(sock, SOL_SOCKET, SO_SNDBUF, (const char *)&sock_buf_size, sizeof(sock_buf_size));
            WSAEVENT ev = WSACreateEvent();
            if ( WSA_INVALID_EVENT == ev ) {
                GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "WSACreateEvent ipv6[%d] failed: %d\n", i, WSAGetLastError());
                continue;
            }
            if ( SOCKET_ERROR == WSAEventSelect(sock, ev, FD_READ) ) {
                GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "WSAEventSelect ipv6[%d] failed: %d\n", i, WSAGetLastError());
                WSACloseEvent(ev);
                continue;
            }
            udp6_events[i] = ev;
            wait_handles[handle_count++] = ev;
        }
    }

    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
        for ( i = 0; i < gnb_core->conf->udp4_socket_num; i++ ) {
            SOCKET sock = (SOCKET)gnb_core->udp_ipv4_sockets[i];
            if ( gnb_core->udp_ipv4_sockets[i] < 0 ) {
                continue;
            }
            BOOL bFalse = FALSE;
            DWORD dwBytesReturned = 0;
            WSAIoctl(sock, SIO_UDP_CONNRESET, &bFalse, sizeof(bFalse), NULL, 0, &dwBytesReturned, NULL, NULL);
            int sock_buf_size = GNB_WIN32_UDP_BUF_SIZE;
            setsockopt(sock, SOL_SOCKET, SO_RCVBUF, (const char *)&sock_buf_size, sizeof(sock_buf_size));
            setsockopt(sock, SOL_SOCKET, SO_SNDBUF, (const char *)&sock_buf_size, sizeof(sock_buf_size));
            WSAEVENT ev = WSACreateEvent();
            if ( WSA_INVALID_EVENT == ev ) {
                GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "WSACreateEvent ipv4[%d] failed: %d\n", i, WSAGetLastError());
                continue;
            }
            if ( SOCKET_ERROR == WSAEventSelect(sock, ev, FD_READ) ) {
                GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "WSAEventSelect ipv4[%d] failed: %d\n", i, WSAGetLastError());
                WSACloseEvent(ev);
                continue;
            }
            udp4_events[i] = ev;
            wait_handles[handle_count++] = ev;
        }
    }

    /* 末尾槽位: WinTun 读等待事件（放末尾，网卡异常时可直接 handle_count-- 移出） */
    if ( gnb_core->conf->activate_tun ) {
        HANDLE hReadEvent = gnb_wintun_get_read_event(gnb_core);
        if ( NULL != hReadEvent ) {
            wait_handles[handle_count++] = hReadEvent;
            tun_active = 1;
        } else {
            GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "gnb_wintun_get_read_event returned NULL\n");
        }
    }

    gnb_worker->thread_worker_run_flag = 1;
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "start %s success!\n", gnb_worker->name);

    while ( gnb_worker->thread_worker_flag ) {
        DWORD wait_ms = idle ? 100 : 0;
        DWORD rc = WSAWaitForMultipleEvents(handle_count, wait_handles, FALSE, wait_ms, FALSE);

        if ( !gnb_worker->thread_worker_flag || WSA_WAIT_EVENT_0 == rc ) {
            break;
        }
        if ( WSA_WAIT_FAILED == rc ) {
            GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "WSAWaitForMultipleEvents failed: %d\n", WSAGetLastError());
            Sleep(10);
            continue;
        }

        gnb_extensions_tick(gnb_core);
        /* 超时且空闲时同样进入试读分支，用于在应用层环形缓冲区满拥塞缓解后恢复 FD_READ 通知 */
        int is_timeout_probe = (WSA_WAIT_TIMEOUT == rc && idle);
        int was_idle = idle;
        idle = 1;

        /* 1. 批量读取 IPv6 UDP 套接字（每源每轮最多 32 包） */
        if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
            for ( i = 0; i < gnb_core->conf->udp6_socket_num; i++ ) {
                if ( WSA_INVALID_EVENT == udp6_events[i] ) {
                    continue;
                }
                WSANETWORKEVENTS net_events;
                int has_read = (0 == WSAEnumNetworkEvents((SOCKET)gnb_core->udp_ipv6_sockets[i], udp6_events[i], &net_events))
                               && (net_events.lNetworkEvents & FD_READ);
                if ( !has_read && was_idle && !is_timeout_probe ) {
                    continue;
                }
                for ( j = 0; j < GNB_WIN32_BATCH_LIMIT; j++ ) {
                    ssize_t rlen = handle_udp(gnb_core, pf_core, i, AF_INET6);
                    if ( rlen > 0 ) {
                        idle = 0;
                        continue;
                    }
                    if ( 0 == rlen ) {
                        /* 应用层 pf_worker 环形缓冲区满，停止本轮读取等待拥塞缓解 */
                        break;
                    }
                    int wsa_err = WSAGetLastError();
                    if ( WSAEWOULDBLOCK == wsa_err ) {
                        break;
                    }
                    if ( WSAEMSGSIZE == wsa_err ) {
                        idle = 0;
                        continue;
                    }
                    if ( WSAECONNRESET == wsa_err ) {
                        continue;
                    }
                    GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle_udp ipv6[%d] error wsa_err=%d\n", i, wsa_err);
                    break;
                }
            }
        }

        /* 2. 批量读取 IPv4 UDP 套接字（每源每轮最多 32 包） */
        if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
            for ( i = 0; i < gnb_core->conf->udp4_socket_num; i++ ) {
                if ( WSA_INVALID_EVENT == udp4_events[i] ) {
                    continue;
                }
                WSANETWORKEVENTS net_events;
                int has_read = (0 == WSAEnumNetworkEvents((SOCKET)gnb_core->udp_ipv4_sockets[i], udp4_events[i], &net_events))
                               && (net_events.lNetworkEvents & FD_READ);
                if ( !has_read && was_idle && !is_timeout_probe ) {
                    continue;
                }
                for ( j = 0; j < GNB_WIN32_BATCH_LIMIT; j++ ) {
                    ssize_t rlen = handle_udp(gnb_core, pf_core, i, AF_INET);
                    if ( rlen > 0 ) {
                        idle = 0;
                        continue;
                    }
                    if ( 0 == rlen ) {
                        break;
                    }
                    int wsa_err = WSAGetLastError();
                    if ( WSAEWOULDBLOCK == wsa_err ) {
                        break;
                    }
                    if ( WSAEMSGSIZE == wsa_err ) {
                        idle = 0;
                        continue;
                    }
                    if ( WSAECONNRESET == wsa_err ) {
                        continue;
                    }
                    GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "handle_udp ipv4[%d] error wsa_err=%d\n", i, wsa_err);
                    break;
                }
            }
        }

        /* 3. 批量读取 WinTun（统一复用 handle_tun，支持 pf_worker_ring 多线程分发） */
        if ( tun_active ) {
            for ( j = 0; j < GNB_WIN32_BATCH_LIMIT; j++ ) {
                ssize_t rlen = handle_tun(gnb_core, pf_core);
                if ( rlen > 0 ) {
                    idle = 0;
                    continue;
                }
                if ( 0 == rlen ) {
                    break;
                }
                GNB_ERROR1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "WinTun read failed, detaching read event\n");
                tun_active = 0;
                handle_count--;
                break;
            }
        }
    }

    /* 退出清理：解除 WSAEventSelect、恢复阻塞模式（兼容热重启）、释放事件句柄 */
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
        for ( i = 0; i < gnb_core->conf->udp6_socket_num; i++ ) {
            if ( WSA_INVALID_EVENT != udp6_events[i] ) {
                u_long nonblock = 0;
                WSAEventSelect((SOCKET)gnb_core->udp_ipv6_sockets[i], NULL, 0);
                ioctlsocket((SOCKET)gnb_core->udp_ipv6_sockets[i], FIONBIO, &nonblock);
                WSACloseEvent(udp6_events[i]);
            }
        }
    }
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
        for ( i = 0; i < gnb_core->conf->udp4_socket_num; i++ ) {
            if ( WSA_INVALID_EVENT != udp4_events[i] ) {
                u_long nonblock = 0;
                WSAEventSelect((SOCKET)gnb_core->udp_ipv4_sockets[i], NULL, 0);
                ioctlsocket((SOCKET)gnb_core->udp_ipv4_sockets[i], FIONBIO, &nonblock);
                WSACloseEvent(udp4_events[i]);
            }
        }
    }

    gnb_worker->thread_worker_run_flag = 0;
    return NULL;
}
#endif

#ifdef __UNIX_LIKE_OS__
#if defined(__linux__) && !defined(__ANDROID__)
/* Linux accounts twice the requested size for socket overhead. Allow short
 * scheduling gaps without reserving memory or changing the system cap. */
static void tune_udp_receive_queue(int fd) {
    int current = 0;
    socklen_t len = sizeof(current);
    const int request = 256 * 1024;
    if (getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &current, &len) == 0 &&
        current < request * 2) {
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &request, sizeof(request));
    }
}
#endif
static void* tun_udp_loop_thread_func(void *data) {
#ifdef __ANDROID__
    pthread_setname_np(pthread_self(), "gnb_primary");
#endif
    gnb_worker_t *gnb_worker = (gnb_worker_t *)data;
    primary_worker_ctx_t *primary_worker_ctx = gnb_worker->ctx;
    gnb_core_t *gnb_core = primary_worker_ctx->gnb_core;
    gnb_pf_core_t  *pf_core = primary_worker_ctx->pf_core;
#ifdef __ANDROID__
    return gnb_android_poll(gnb_worker, gnb_core, pf_core, primary_worker_ctx->stop_fd,
                            gnb_extensions_tick, handle_udp, handle_tun);
#else
    int n_ready;
    struct timeval timeout;
    fd_set readfds;
    fd_set allset;
    FD_ZERO(&readfds);
    FD_ZERO(&allset);
    int maxfd = 0;
    if ( gnb_core->conf->activate_tun ) {
        if ( -1 == gnb_core->tun_fd ) {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "tun_fd[%d] err\n", gnb_core->tun_fd);
            exit(1);
        }
        FD_SET(gnb_core->tun_fd, &allset);
        maxfd = gnb_core->tun_fd;
    }
    int i;
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
        for ( i=0; i<gnb_core->conf->udp6_socket_num; i++ ) {
#ifdef __linux__
            tune_udp_receive_queue(gnb_core->udp_ipv6_sockets[i]);
#endif
            FD_SET(gnb_core->udp_ipv6_sockets[i], &allset);
            if ( gnb_core->udp_ipv6_sockets[i] > maxfd ) {
                maxfd = gnb_core->udp_ipv6_sockets[i];
            }
        }
    }
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
        for ( i=0; i<gnb_core->conf->udp4_socket_num; i++ ) {
#ifdef __linux__
            tune_udp_receive_queue(gnb_core->udp_ipv4_sockets[i]);
#endif
            FD_SET(gnb_core->udp_ipv4_sockets[i], &allset);
            if ( gnb_core->udp_ipv4_sockets[i] > maxfd ) {
                maxfd = gnb_core->udp_ipv4_sockets[i];
            }
        }
    }
    int ret = 0;
    gnb_worker->thread_worker_run_flag = 1;
    static unsigned long c = 0;
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "start %s success!\n", gnb_worker->name);

    do {
        gnb_extensions_tick(gnb_core);
        readfds = allset;
        timeout.tv_sec  = 1l;
        timeout.tv_usec = 10000l;
        n_ready = select( maxfd + 1, &readfds, NULL, NULL, &timeout );
        if ( -1 == n_ready ) {
            if ( EINTR == errno ) {
                //检查一下有没到这里
                //被信号打断，可能队列里面被投放了数据
                continue;
            } else {
                break;
            }
        }
        if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
            for ( i=0; i < gnb_core->conf->udp6_socket_num; i++ ) {
                if ( FD_ISSET( gnb_core->udp_ipv6_sockets[i], &readfds ) ) {
                    handle_udp(gnb_core, pf_core, i, AF_INET6);
                }
            }
        }
        if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
            for ( i=0; i < gnb_core->conf->udp4_socket_num; i++ ) {
                if ( FD_ISSET( gnb_core->udp_ipv4_sockets[i], &readfds ) ) {
                    handle_udp(gnb_core, pf_core, i, AF_INET);
                }
            }
        }
        if ( gnb_core->conf->activate_tun ) {

            if ( FD_ISSET( gnb_core->tun_fd, &readfds ) ) {
                handle_tun(gnb_core, pf_core);
            }
        }
    } while (gnb_worker->thread_worker_flag);

    if ( (gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6) ) {
        for (i=0; i<gnb_core->conf->udp6_socket_num; i++) {
            FD_CLR(gnb_core->udp_ipv6_sockets[i], &allset);
        }
    }
    if ( (gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4) ) {
        for (i=0; i<gnb_core->conf->udp4_socket_num; i++) {
            FD_CLR(gnb_core->udp_ipv4_sockets[i], &allset);
        }
    }
    if ( gnb_core->conf->activate_tun ) {
        FD_CLR(gnb_core->tun_fd, &allset);
    }
    gnb_worker->thread_worker_run_flag = 0;
    return NULL;
#endif
}
#endif

static void init(gnb_worker_t *gnb_worker, void *ctx) {
    gnb_core_t *gnb_core = (gnb_core_t *)ctx;
    primary_worker_ctx_t *primary_worker_ctx = (primary_worker_ctx_t *)gnb_heap_alloc(gnb_core->heap, sizeof(primary_worker_ctx_t));
    memset(primary_worker_ctx, 0, sizeof(primary_worker_ctx_t));
    //没有线程需要投递数据到这个线程
    gnb_worker->ring_buffer_in = NULL;
    gnb_worker->ring_buffer_out = NULL;
    primary_worker_ctx->gnb_core = (gnb_core_t *)ctx;
#ifdef _WIN32
    primary_worker_ctx->hStopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
#endif
    gnb_worker->ctx = primary_worker_ctx;
    primary_worker_ctx->pf_core = gnb_pf_core_init(gnb_core->heap, 32);
    gnb_pf_core_t *pf_core = primary_worker_ctx->pf_core;
    gnb_pf_t *find_pf;
    gnb_pf_t *pf;
    if ( 1==gnb_core->conf->if_dump ) {
        find_pf = gnb_find_pf_mod_by_name("gnb_pf_dump");
        pf = (gnb_pf_t *)gnb_heap_alloc(gnb_core->heap, sizeof(gnb_pf_t));
        *pf = *find_pf;
        gnb_pf_install(primary_worker_ctx->pf_core->pf_install_array, pf);
    }
    find_pf = gnb_find_pf_mod_by_name(gnb_core->conf->pf_route);
    if ( NULL == find_pf ) {
        GNB_ERROR1(gnb_core->log, GNB_LOG_ID_CORE, "pf_route '%s' not exist\n", gnb_core->conf->pf_route);
        exit(1);
    }
    pf = (gnb_pf_t *)gnb_heap_alloc(gnb_core->heap, sizeof(gnb_pf_t));
    *pf = *find_pf;
    gnb_pf_install(pf_core->pf_install_array, pf);
    if ( 0 != gnb_core->conf->zip_level ) {
        find_pf = gnb_find_pf_mod_by_name("gnb_pf_zip");
        pf = (gnb_pf_t *)gnb_heap_alloc(gnb_core->heap, sizeof(gnb_pf_t));
        *pf = *find_pf;
        gnb_pf_install(pf_core->pf_install_array, pf);        
    }
    if ( !(GNB_PF_BITS_CRYPTO_XOR & gnb_core->conf->pf_bits) && !(GNB_PF_BITS_CRYPTO_ARC4 & gnb_core->conf->pf_bits) ) {
        goto skip_crypto;
    }
    if ( gnb_core->conf->pf_bits & GNB_PF_BITS_CRYPTO_XOR ) {
        find_pf = gnb_find_pf_mod_by_name("gnb_pf_crypto_xor");
        pf = (gnb_pf_t *)gnb_heap_alloc(gnb_core->heap, sizeof(gnb_pf_t));
        *pf = *find_pf;
        gnb_pf_install(pf_core->pf_install_array, pf);
    }
    if ( gnb_core->conf->pf_bits & GNB_PF_BITS_CRYPTO_ARC4 ) {
        find_pf = gnb_find_pf_mod_by_name("gnb_pf_crypto_arc4");
        pf = (gnb_pf_t *)gnb_heap_alloc(gnb_core->heap, sizeof(gnb_pf_t));
        *pf = *find_pf;
        gnb_pf_install(pf_core->pf_install_array, pf);
    }

skip_crypto:
    gnb_pf_core_conf(gnb_core, pf_core);
    gnb_pf_init(gnb_core, pf_core->pf_install_array);
    gnb_pf_conf(gnb_core, pf_core->pf_install_array);
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "%s init finish\n", gnb_worker->name);
}

static void release(gnb_worker_t *gnb_worker) {
    primary_worker_ctx_t *primary_worker_ctx = (primary_worker_ctx_t *)gnb_worker->ctx;
    gnb_core_t *gnb_core = primary_worker_ctx->gnb_core;
    gnb_pf_core_t *pf_core = primary_worker_ctx->pf_core;
#ifdef _WIN32
    if ( NULL != primary_worker_ctx->hStopEvent ) {
        CloseHandle(primary_worker_ctx->hStopEvent);
        primary_worker_ctx->hStopEvent = NULL;
    }
#endif
    gnb_pf_core_release(gnb_core, pf_core);
}

static int start(gnb_worker_t *gnb_worker) {
    primary_worker_ctx_t *primary_worker_ctx = gnb_worker->ctx;
#ifdef __ANDROID__
    // Wake poll even when stop arrives just before the worker starts waiting.
    primary_worker_ctx->stop_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    gnb_worker->thread_worker_flag = 1;
    primary_worker_ctx->started = pthread_create(&primary_worker_ctx->tun_udp_loop_thread, NULL, tun_udp_loop_thread_func, gnb_worker) == 0;
#else
    gnb_worker->thread_worker_flag = 1;
    pthread_create(&primary_worker_ctx->tun_udp_loop_thread, NULL, tun_udp_loop_thread_func, gnb_worker);
    pthread_detach(primary_worker_ctx->tun_udp_loop_thread);
#endif
    return 0;
}

static int stop(gnb_worker_t *gnb_worker) {
    primary_worker_ctx_t *primary_worker_ctx = gnb_worker->ctx;
    gnb_core_t *gnb_core = primary_worker_ctx->gnb_core;
    gnb_worker_t *primary_worker = gnb_core->primary_worker;
    primary_worker->thread_worker_flag = 0;
#ifdef __ANDROID__
    if (primary_worker_ctx->stop_fd >= 0) eventfd_write(primary_worker_ctx->stop_fd, 1);
    if (primary_worker_ctx->started) pthread_join(primary_worker_ctx->tun_udp_loop_thread, NULL);
    if (primary_worker_ctx->stop_fd >= 0) close(primary_worker_ctx->stop_fd);
    primary_worker_ctx->stop_fd = -1;
    primary_worker_ctx->started = 0;
#elif defined(_WIN32)
    if ( NULL != primary_worker_ctx->hStopEvent ) {
        SetEvent(primary_worker_ctx->hStopEvent);
    }
#endif
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_NODE_WORKER, "try to stop %s ...\n", gnb_worker->name);
    return 0;
}

static int notify(gnb_worker_t *gnb_worker) {
#ifdef __UNIX_LIKE_OS__
    primary_worker_ctx_t *primary_worker_ctx = gnb_worker->ctx;
    pthread_kill(primary_worker_ctx->tun_udp_loop_thread, SIGALRM);
#endif
    return 0;
}

gnb_worker_t gnb_primary_worker_mod = {
    .name      = "gnb_primary_worker",
    .init      = init,
    .release   = release,
    .start     = start,
    .stop      = stop,
    .notify    = notify,
    .ctx       = NULL
};
