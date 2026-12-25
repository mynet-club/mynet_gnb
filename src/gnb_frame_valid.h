#ifndef GNB_FRAME_VALID_H
#define GNB_FRAME_VALID_H

#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif
#include "gnb_def.h"
#include "gnb_payload16.h"
/* Reject truncated control frames before a worker casts their public headers. */
#include "gnb_index_frame_type.h"
#include "gnb_pingpong_frame_type.h"
#include "gnb_uf_node_frame_type.h"
#include "gnb_ur1_frame_type.h"
#include "gnb_route_frame.h"
static inline int gnb_frame_valid(const void *bytes, size_t size) {
    const unsigned char *b = bytes;
    uint16_t encoded; size_t need = GNB_PAYLOAD16_HEAD_SIZE;
    if (!bytes || size < GNB_PAYLOAD16_HEAD_SIZE || size > GNB_MAX_PAYLOAD_SIZE) return 0;
    memcpy(&encoded, b, sizeof(encoded));
    if (ntohs(encoded) != size) return 0;
    if (b[2] == GNB_PAYLOAD_TYPE_NODE) {
        switch (b[3]) {
        case PAYLOAD_SUB_TYPE_PING: case PAYLOAD_SUB_TYPE_LAN_PING: need += sizeof(node_ping_frame_t); break;
        case PAYLOAD_SUB_TYPE_PONG: case PAYLOAD_SUB_TYPE_PONG2: need += sizeof(node_pong_frame_t); break;
        case PAYLOAD_SUB_TYPE_NODE_UNIFIED_NOTIFY: need += sizeof(uf_node_notify_frame_t); break;
        default: return 0;
        }
    } else if (b[2] == GNB_PAYLOAD_TYPE_INDEX) {
        switch (b[3]) {
        case PAYLOAD_SUB_TYPE_POST_ADDR: need += sizeof(post_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_REQUEST_ADDR: need += sizeof(request_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_ECHO_ADDR: need += sizeof(echo_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_PUSH_ADDR: need += sizeof(push_addr_frame_t); break;
        case PAYLOAD_SUB_TYPE_DETECT_ADDR: need += sizeof(detect_addr_frame_t); break;
        default: return 0;
        }
    } else if (b[2] == GNB_PAYLOAD_TYPE_IPFRAME) {
        need += sizeof(gnb_route_frame_head_t) + 20; /* native route's minimum IPv4 header */
        if (b[3] & GNB_PAYLOAD_SUB_TYPE_IPFRAME_RELAY) need += sizeof(gnb_uuid_t);
        if (b[3] & (GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED | GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED_MULTI_PATH))
            need += sizeof(gnb_unified_forwarding_frame_foot_t);
    } else if (b[2] == GNB_PAYLOAD_TYPE_UR1) {
        need += sizeof(gnb_ur1_frame_head_t) + 4; /* verifycode reads first/last 2 */
    } else if (b[2] == GNB_PAYLOAD_TYPE_UR0) {
        /* IPv4, port, passcode, followed by one complete GNB datagram. */
        uint16_t inner;
        need += 10 + GNB_PAYLOAD16_HEAD_SIZE;
        if (size < need) return 0;
        memcpy(&inner, b + GNB_PAYLOAD16_HEAD_SIZE + 10, sizeof(inner));
        if (ntohs(inner) != size - GNB_PAYLOAD16_HEAD_SIZE - 10) return 0;
    }
    return size >= need;
}

#endif
