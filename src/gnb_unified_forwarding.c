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

#include "gnb.h"
#include "gnb_node.h"
#include "gnb_hash32.h"
#include "gnb_pf.h"
#include "gnb_payload16.h"
#include "gnb_address.h"
#include "gnb_unified_forwarding.h"
#include "protocol/network_protocol.h"

#include "gnb_route_frame.h"
#include "gnb_utc.h"

/* Search the entire table before recycling an earlier expired slot.
 * Otherwise a second copy of a still-live relay can receive the same frame. */
void gnb_uf_refresh_candidate(gnb_node_t *dst, uint64_t id, uint64_t now) {
    gnb_unified_forwarding_node_t *slots = dst->unified_forwarding_node_array;
    int oldest = 0, vacant = -1;
    if (!id) return;
    for (int i = 0; i < GNB_UNIFIED_FORWARDING_NODE_ARRAY_SIZE; ++i) {
        if (slots[i].uuid64 == id) {
            slots[i].last_ts_sec = now;
            return;
        }
        if (vacant < 0 && (!slots[i].uuid64 || now - slots[i].last_ts_sec >
                            GNB_UNIFIED_FORWARDING_NODE_ARRAY_EXPIRED_SEC)) vacant = i;
        if (slots[i].last_ts_sec < slots[oldest].last_ts_sec) oldest = i;
    }
    int index = vacant >= 0 ? vacant : oldest;
    slots[index].uuid64 = id;
    slots[index].last_ts_sec = now;
}

/*
 * 为目的节点挑选或刷新单路径统一转发中继：
 * - 当前已选中继且在 15 秒有效期内直接沿用；
 * - 否则遍历 32 个候选中继，跳过空槽与超过 90 秒过期项，选择最近更新（last_ts_sec 最大）的节点；
 * - 若无任何有效候选，清零 unified_forwarding_nodeid，避免持续发往失效中继。
 */
void gnb_setup_unified_forwarding_nodeid(gnb_core_t *gnb_core, gnb_node_t *dst_node) {
    int i;
    int select_idx = -1;
    if ( 0 != dst_node->unified_forwarding_nodeid
         && (gnb_core->now_time_sec - dst_node->unified_forwarding_node_ts_sec) <= GNB_UNIFIED_FORWARDING_NODE_EXPIRED_SEC ) {
        return;
    }

    for ( i = 0; i < GNB_UNIFIED_FORWARDING_NODE_ARRAY_SIZE; i++ ) {
        if ( 0 == dst_node->unified_forwarding_node_array[i].uuid64 ) {
            continue;
        }
        if ( (gnb_core->now_time_sec - dst_node->unified_forwarding_node_array[i].last_ts_sec) > GNB_UNIFIED_FORWARDING_NODE_ARRAY_EXPIRED_SEC ) {
            continue;
        }
        if ( -1 == select_idx
             || dst_node->unified_forwarding_node_array[i].last_ts_sec > dst_node->unified_forwarding_node_array[select_idx].last_ts_sec ) {
            select_idx = i;
        }
    }

    if ( select_idx >= 0 ) {
        dst_node->unified_forwarding_nodeid      = dst_node->unified_forwarding_node_array[select_idx].uuid64;
        /* A 15 s selection cache must never extend a 90 s advertisement. */
        uint64_t age = gnb_core->now_time_sec - dst_node->unified_forwarding_node_array[select_idx].last_ts_sec;
        uint64_t left = GNB_UNIFIED_FORWARDING_NODE_ARRAY_EXPIRED_SEC - age;
        uint64_t ttl = GNB_UNIFIED_FORWARDING_NODE_EXPIRED_SEC;
        dst_node->unified_forwarding_node_ts_sec = gnb_core->now_time_sec - (left < ttl ? ttl - left : 0);
    } else {
        dst_node->unified_forwarding_nodeid      = 0;
        dst_node->unified_forwarding_node_ts_sec = 0;
    }
}

/* Only a missing relay permits SUPER to send the original packet directly. */
enum { UF_NO_RELAY = -2 };

int gnb_unified_forwarding_tun(gnb_core_t *gnb_core, gnb_pf_ctx_t *pf_ctx) {
    gnb_node_t *dst_node;
    gnb_payload16_t *payload;
    uint16_t in_payload_size;
    gnb_unified_forwarding_frame_foot_t *unified_forwarding_frame_foot;
    gnb_node_t *unified_forwarding_node;

    dst_node = pf_ctx->dst_node;
    if (!dst_node || gnb_utc_action(gnb_core, dst_node->uuid64) != GNB_UTC_NATIVE) {
        return -1;
    }
    payload = pf_ctx->fwd_payload;

    gnb_setup_unified_forwarding_nodeid(gnb_core, dst_node);
    if ( 0 == dst_node->unified_forwarding_nodeid ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "unified forwarding from tun dst=%llu nodeid not found!\n", dst_node->uuid64);
        return UF_NO_RELAY;
    }
    unified_forwarding_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, dst_node->unified_forwarding_nodeid);
    if ( NULL == unified_forwarding_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding from tun fwd %llu not found dst=%llu\n", dst_node->unified_forwarding_nodeid, dst_node->uuid64);
        return UF_NO_RELAY;
    }

    /* 设计定论（源头 128 字节安全余量）：
     * 收包入口已将帧长上限限制为 payload_block_size - 128，此处在末尾追加 32 字节 foot
     * 始终处于预留物理缓冲区之内，不在此处重复做容量检查。 */
    in_payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    unified_forwarding_frame_foot = ( (void *)payload ) + in_payload_size;
    payload->sub_type = payload->sub_type | GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED;
    gnb_payload16_set_size( payload, in_payload_size + sizeof(gnb_unified_forwarding_frame_foot_t) );
    unified_forwarding_frame_foot->src_nodeid                = gnb_htonll(gnb_core->local_node->uuid64);
    unified_forwarding_frame_foot->dst_nodeid                = gnb_htonll(dst_node->uuid64);
    unified_forwarding_frame_foot->unified_forwarding_nodeid = gnb_htonll(dst_node->unified_forwarding_nodeid);
    if ( dst_node->unified_forwarding_send_seq < gnb_core->now_time_usec ) {
        dst_node->unified_forwarding_send_seq = gnb_core->now_time_usec;
    }
    dst_node->unified_forwarding_send_seq++;
    unified_forwarding_frame_foot->unified_forwarding_seq = gnb_htonll(dst_node->unified_forwarding_send_seq);

    if (gnb_forward_via(gnb_core, dst_node, unified_forwarding_node, payload) < 0) {
        return -1; /* Do not resend a frame with a relay footer directly. */
    }
    /* 注意：发包时不刷新 unified_forwarding_node_ts_sec，否则持续发包会无限续期 15 秒缓存、阻断失效中继切换 */

    GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "*>> Unified Forwarding from tun %llu=>%llu=>%llu seq=%llu *>>\n",
             gnb_core->local_node->uuid64, dst_node->unified_forwarding_nodeid, dst_node->uuid64, (gnb_uint64_t)dst_node->unified_forwarding_send_seq);
    return 1;
}

int gnb_unified_forwarding_with_multi_path_tun(gnb_core_t *gnb_core, gnb_pf_ctx_t *pf_ctx) {
    int ret;
    int i;
    int attempts = 0;
    int accepted = 0;
    gnb_node_t *dst_node;
    gnb_payload16_t *payload;
    uint16_t in_payload_size;
    gnb_unified_forwarding_frame_foot_t *unified_forwarding_frame_foot;
    gnb_uuid_t relay_nodeid;
    gnb_node_t *unified_forwarding_node;

    dst_node = pf_ctx->dst_node;
    if (!dst_node || gnb_utc_action(gnb_core, dst_node->uuid64) != GNB_UTC_NATIVE) {
        return -1;
    }

    if ( GNB_UNIFIED_FORWARDING_HYPER != gnb_core->conf->unified_forwarding ) {
        if ( IPPROTO_TCP != pf_ctx->ipproto ) {
            ret = gnb_unified_forwarding_tun(gnb_core, pf_ctx);
            if (ret != UF_NO_RELAY) return ret;
            return gnb_p2p_forward_payload_to_node(gnb_core, dst_node, pf_ctx->fwd_payload) == 0 ? 1 : -1;
        }
    }

    payload = pf_ctx->fwd_payload;
    /* 设计定论（源头 128 字节安全余量）：
     * 收包入口已将帧长上限限制为 payload_block_size - 128，此处在末尾追加 32 字节 foot
     * 始终处于预留物理缓冲区之内，不在此处重复做容量检查。 */
    in_payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    unified_forwarding_frame_foot = ( (void *)payload ) + in_payload_size;
    payload->sub_type = payload->sub_type | GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED_MULTI_PATH;
    gnb_payload16_set_size( payload, in_payload_size + sizeof(gnb_unified_forwarding_frame_foot_t) );
    unified_forwarding_frame_foot->src_nodeid                = gnb_htonll(gnb_core->local_node->uuid64);
    unified_forwarding_frame_foot->dst_nodeid                = gnb_htonll(dst_node->uuid64);
    /* 直发报文不经过中继，显式置 0，避免缓冲区残留字节被对端误认为中继节点 ID */
    unified_forwarding_frame_foot->unified_forwarding_nodeid = 0;
    if ( dst_node->unified_forwarding_send_seq < gnb_core->now_time_usec ) {
        dst_node->unified_forwarding_send_seq = gnb_core->now_time_usec;
    }
    dst_node->unified_forwarding_send_seq++;
    unified_forwarding_frame_foot->unified_forwarding_seq = gnb_htonll(dst_node->unified_forwarding_send_seq);

    /* 先直发到目的节点，再并发转发给最多 5 个未过期候选中继 */
    accepted = gnb_p2p_forward_payload_to_node(gnb_core, dst_node, payload) == 0;
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "*>> Unified Forwarding with Multi-Path to tun local %llu=>%llu seq=%llu *>>\n",
             gnb_core->local_node->uuid64, dst_node->uuid64, (gnb_uint64_t)dst_node->unified_forwarding_send_seq);

    for ( i = 0; i < GNB_UNIFIED_FORWARDING_NODE_ARRAY_SIZE; i++ ) {
        relay_nodeid = dst_node->unified_forwarding_node_array[i].uuid64;
        if ( 0 == relay_nodeid ) {
            continue;
        }
        if ( (gnb_core->now_time_sec - dst_node->unified_forwarding_node_array[i].last_ts_sec) > GNB_UNIFIED_FORWARDING_NODE_ARRAY_EXPIRED_SEC ) {
            continue;
        }
        unified_forwarding_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, relay_nodeid);
        if ( NULL == unified_forwarding_node ) {
            continue;
        }
        unified_forwarding_frame_foot->unified_forwarding_nodeid = gnb_htonll(relay_nodeid);
        if (gnb_forward_via(gnb_core, dst_node, unified_forwarding_node, payload) == 0) accepted++;
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "*>> Unified Forwarding with Multi-Path to tun %llu=>%llu=>%llu seq=%llu *>>\n",
                 gnb_core->local_node->uuid64, dst_node->uuid64, relay_nodeid, (gnb_uint64_t)dst_node->unified_forwarding_send_seq);
        attempts++;
        /* 最多转发 5 个中继节点 */
        if ( attempts >= 5 ) {
            break;
        }
    }
    return accepted;
}

int gnb_unified_forwarding_inet(gnb_core_t *gnb_core, gnb_payload16_t *payload, gnb_sockaddress_t *source_node_addr) {
    gnb_unified_forwarding_frame_foot_t *unified_forwarding_frame_foot;
    gnb_uuid_t src_nodeid;
    gnb_node_t *src_node;
    gnb_uuid_t dst_nodeid;
    gnb_node_t *dst_node;
    gnb_uuid_t unified_forwarding_nodeid;
    gnb_node_t *unified_forwarding_node;
    gnb_uint64_t unified_forwarding_seq;
    uint16_t in_payload_size;

    in_payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    if ( in_payload_size <= sizeof(gnb_unified_forwarding_frame_foot_t) + GNB_PAYLOAD16_HEAD_SIZE ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding inet frame error size=%u\n", in_payload_size);
        return UNIFIED_FORWARDING_ERROR;
    }
    unified_forwarding_frame_foot = ( (void *)payload ) + ( in_payload_size - sizeof(gnb_unified_forwarding_frame_foot_t) );
    src_nodeid = gnb_ntohll(unified_forwarding_frame_foot->src_nodeid);
    src_node   = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, src_nodeid);
    if ( NULL == src_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding inet src node %llu not found!\n", src_nodeid);
        return UNIFIED_FORWARDING_ERROR;
    }
    /* Managed peers must match the current export endpoint (including port).
     * Only native traffic may learn a return relay from the outer IP. */
    gnb_utc_action_t ingress = gnb_utc_receive_path(gnb_core, src_nodeid, source_node_addr, in_payload_size);
    if (ingress == GNB_UTC_BLOCK) return UNIFIED_FORWARDING_DROP;
    dst_nodeid = gnb_ntohll(unified_forwarding_frame_foot->dst_nodeid);
    dst_node   = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, dst_nodeid);
    unified_forwarding_nodeid = gnb_ntohll(unified_forwarding_frame_foot->unified_forwarding_nodeid);
    if ( NULL == dst_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding inet dst node %llu not found!\n", dst_nodeid);
        return UNIFIED_FORWARDING_ERROR;
    }
    unified_forwarding_seq = gnb_ntohll(unified_forwarding_frame_foot->unified_forwarding_seq);

    /* 本机充当中继，将报文透传给 dst_node */
    if ( gnb_core->local_node->uuid64 != dst_nodeid ) {
        if ( gnb_core->local_node->type & GNB_NODE_TYPE_SLIENCE ) {
            return UNIFIED_FORWARDING_DROP;
        }
        if ( unified_forwarding_nodeid != gnb_core->local_node->uuid64
             || src_nodeid == gnb_core->local_node->uuid64
             || src_nodeid == dst_nodeid ) {
            return UNIFIED_FORWARDING_DROP;
        }
        if ( ingress == GNB_UTC_NATIVE && !gnb_node_match_verified_ip(src_node, source_node_addr) ) {
            return UNIFIED_FORWARDING_DROP;
        }
        gnb_p2p_forward_payload_to_node(gnb_core, dst_node, payload);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, ">*> Unified Forwarding to inet %llu=>%llu=>%llu seq=%llu >*>\n",
                 src_nodeid, unified_forwarding_nodeid, dst_nodeid, unified_forwarding_seq);
        return UNIFIED_FORWARDING_TO_INET;
    }

    /* 本机为目的节点：单路径转发必经中继，核验来源 IP 属于该中继节点 */
    if ( src_nodeid == dst_nodeid || unified_forwarding_nodeid == gnb_core->local_node->uuid64 ) {
        return UNIFIED_FORWARDING_DROP;
    }
    unified_forwarding_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, unified_forwarding_nodeid);
    if ( NULL == unified_forwarding_node || (ingress == GNB_UTC_NATIVE && !gnb_node_match_verified_ip(unified_forwarding_node, source_node_addr)) ) {
        return UNIFIED_FORWARDING_DROP;
    }

    if (ingress == GNB_UTC_NATIVE) {
        src_node->unified_forwarding_nodeid      = unified_forwarding_nodeid;
        src_node->unified_forwarding_node_ts_sec = gnb_core->now_time_sec;
        if (unified_forwarding_nodeid && unified_forwarding_nodeid != src_nodeid)
            src_node->relay_receive_ts_sec = gnb_core->now_time_sec;
    }
    gnb_payload16_set_size( payload, in_payload_size - sizeof(gnb_unified_forwarding_frame_foot_t) );
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "*<< Unified Forwarding to tun %llu=>%llu=>%llu seq=%llu *<<\n",
             src_nodeid, unified_forwarding_nodeid, dst_nodeid, unified_forwarding_seq);
    return UNIFIED_FORWARDING_TO_TUN;
}

int gnb_unified_forwarding_multi_path_inet(gnb_core_t *gnb_core, gnb_payload16_t *payload, gnb_sockaddress_t *source_node_addr) {
    gnb_unified_forwarding_frame_foot_t *unified_forwarding_frame_foot;
    gnb_uuid_t src_nodeid;
    gnb_node_t *src_node;
    gnb_uuid_t dst_nodeid;
    gnb_node_t *dst_node;
    gnb_uuid_t unified_forwarding_nodeid;
    gnb_node_t *unified_forwarding_node;
    gnb_uint64_t unified_forwarding_seq;
    uint16_t in_payload_size;

    in_payload_size = GNB_PAYLOAD16_FRAME_SIZE(payload);
    if ( in_payload_size <= sizeof(gnb_unified_forwarding_frame_foot_t) + GNB_PAYLOAD16_HEAD_SIZE ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding inet frame error size=%u\n", in_payload_size);
        return UNIFIED_FORWARDING_ERROR;
    }
    unified_forwarding_frame_foot = ( (void *)payload ) + ( in_payload_size - sizeof(gnb_unified_forwarding_frame_foot_t) );
    src_nodeid = gnb_ntohll(unified_forwarding_frame_foot->src_nodeid);
    src_node   = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, src_nodeid);
    if ( NULL == src_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding inet src node %llu not found!\n", src_nodeid);
        return UNIFIED_FORWARDING_ERROR;
    }
    /* Managed peers must match the current export endpoint (including port).
     * Only native traffic may learn a return relay from the outer IP. */
    gnb_utc_action_t ingress = gnb_utc_receive_path(gnb_core, src_nodeid, source_node_addr, in_payload_size);
    if (ingress == GNB_UTC_BLOCK) return UNIFIED_FORWARDING_DROP;
    dst_nodeid = gnb_ntohll(unified_forwarding_frame_foot->dst_nodeid);
    dst_node   = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, dst_nodeid);
    unified_forwarding_nodeid = gnb_ntohll(unified_forwarding_frame_foot->unified_forwarding_nodeid);
    if ( NULL == dst_node ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, "Unified Forwarding inet error dst node %llu not found!\n", dst_nodeid);
        return UNIFIED_FORWARDING_ERROR;
    }
    unified_forwarding_seq = gnb_ntohll(unified_forwarding_frame_foot->unified_forwarding_seq);

    /* 本机充当中继，将报文透传给 dst_node */
    if ( gnb_core->local_node->uuid64 != dst_nodeid ) {
        if ( gnb_core->local_node->type & GNB_NODE_TYPE_SLIENCE ) {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, ">*> Unified Forwarding Multi Path inet local node is slience dst=%llu frame drop! >*>\n", dst_nodeid);
            return UNIFIED_FORWARDING_DROP;
        }
        if ( unified_forwarding_nodeid != gnb_core->local_node->uuid64
             || src_nodeid == gnb_core->local_node->uuid64
             || src_nodeid == dst_nodeid ) {
            return UNIFIED_FORWARDING_DROP;
        }
        if ( ingress == GNB_UTC_NATIVE && !gnb_node_match_verified_ip(src_node, source_node_addr) ) {
            return UNIFIED_FORWARDING_DROP;
        }
        gnb_p2p_forward_payload_to_node(gnb_core, dst_node, payload);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_PF, ">*> Unified Forwarding Multi Path %llu=>%llu=>%llu seq=%llu frame to inet >*>\n",
                 src_nodeid, unified_forwarding_nodeid, dst_nodeid, unified_forwarding_seq);
        return UNIFIED_FORWARDING_TO_INET;
    }

    /* 本机为目的节点：直发包核验 src_node 的已认证 IP，中继包核验中继节点的已认证 IP */
    if ( src_nodeid == dst_nodeid ) {
        return UNIFIED_FORWARDING_DROP;
    }
    if ( 0 == unified_forwarding_nodeid ) {
        if ( ingress == GNB_UTC_NATIVE && !gnb_node_match_verified_ip(src_node, source_node_addr) ) {
            return UNIFIED_FORWARDING_DROP;
        }
    } else {
        if ( unified_forwarding_nodeid == gnb_core->local_node->uuid64 ) {
            return UNIFIED_FORWARDING_DROP;
        }
        unified_forwarding_node = GNB_HASH32_UINT64_GET_PTR(gnb_core->uuid_node_map, unified_forwarding_nodeid);
        if ( NULL == unified_forwarding_node || (ingress == GNB_UTC_NATIVE && !gnb_node_match_verified_ip(unified_forwarding_node, source_node_addr)) ) {
            return UNIFIED_FORWARDING_DROP;
        }
    }

    /* Only verified ingress advances the window. Neither local sends nor
     * periodic worker ticks can expire a sequence. */
    if (!gnb_core->uf_windows) return UNIFIED_FORWARDING_DROP;
    size_t index = src_node - gnb_core->ctl_block->node_zone->node;
    if (index >= gnb_core->node_nums) return UNIFIED_FORWARDING_DROP;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return UNIFIED_FORWARDING_DROP;
    pthread_mutex_lock(&gnb_core->uf_receive_lock);
    int accepted = gnb_uf_accept(&gnb_core->uf_windows[index],
                                 src_node->unified_forwarding_recv_seq_array,
                                 unified_forwarding_seq, ts.tv_sec);
    pthread_mutex_unlock(&gnb_core->uf_receive_lock);
    if (!accepted) return UNIFIED_FORWARDING_DROP;

    /* 仅当经过中继节点转发时才更新回程中继与缓存时间，直发包（unified_forwarding_nodeid == 0）不覆盖 */
    if ( ingress == GNB_UTC_NATIVE && 0 != unified_forwarding_nodeid ) {
        if (unified_forwarding_nodeid != src_nodeid) src_node->relay_receive_ts_sec = gnb_core->now_time_sec;
        src_node->unified_forwarding_nodeid      = unified_forwarding_nodeid;
        src_node->unified_forwarding_node_ts_sec = gnb_core->now_time_sec;
    }
    gnb_payload16_set_size( payload, in_payload_size - sizeof(gnb_unified_forwarding_frame_foot_t) );
    return UNIFIED_FORWARDING_TO_TUN;
}
