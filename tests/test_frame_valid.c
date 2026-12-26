#include "gnb_frame_valid.h"
#include <assert.h>
#include <stdio.h>

static void frame_lengths(void) {
    struct { unsigned type, subtype; size_t body; } cases[] = {
        {GNB_PAYLOAD_TYPE_IPFRAME, 0, sizeof(gnb_route_frame_head_t)+20},
        {GNB_PAYLOAD_TYPE_IPFRAME, GNB_PAYLOAD_SUB_TYPE_IPFRAME_RELAY, sizeof(gnb_route_frame_head_t)+20+sizeof(gnb_uuid_t)},
        {GNB_PAYLOAD_TYPE_IPFRAME, GNB_PAYLOAD_SUB_TYPE_IPFRAME_UNIFIED, sizeof(gnb_route_frame_head_t)+20+sizeof(gnb_unified_forwarding_frame_foot_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_PING, sizeof(node_ping_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_LAN_PING, sizeof(node_ping_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_PONG, sizeof(node_pong_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_PONG2, sizeof(node_pong_frame_t)},
        {GNB_PAYLOAD_TYPE_NODE, PAYLOAD_SUB_TYPE_NODE_UNIFIED_NOTIFY, sizeof(uf_node_notify_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_POST_ADDR, sizeof(post_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_REQUEST_ADDR, sizeof(request_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_ECHO_ADDR, sizeof(echo_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_PUSH_ADDR, sizeof(push_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_DETECT_ADDR, sizeof(detect_addr_frame_t)},
        {GNB_PAYLOAD_TYPE_UR1, 0, sizeof(gnb_ur1_frame_head_t) + 4}
    };
    unsigned char b[4096]; size_t i, n; uint16_t encoded;
    assert(!gnb_frame_valid(NULL, 0));
    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        memset(b, 0, sizeof(b)); b[2] = cases[i].type; b[3] = cases[i].subtype;
        for (n = 0; n < cases[i].body + 4; ++n) {
            encoded = htons(n); memcpy(b, &encoded, 2);
            assert(!gnb_frame_valid(b, n));
        }
        encoded = htons(n); memcpy(b, &encoded, 2);
        assert(gnb_frame_valid(b, n));
        assert(!gnb_frame_valid(b, n+1));
    }
}

int main(void) {
    frame_lengths();
    unsigned char detect[4 + GNB_DETECT_169_SIZE + 1] = {0, 0, GNB_PAYLOAD_TYPE_INDEX, PAYLOAD_SUB_TYPE_DETECT_ADDR};
    for (size_t size = sizeof(detect_addr_frame_t); size <= GNB_DETECT_169_SIZE + 1; ++size) {
        uint16_t len = htons(size + 4);
        memcpy(detect, &len, 2);
        assert(gnb_frame_valid(detect, size + 4) ==
               (size == sizeof(detect_addr_frame_t) || size == GNB_DETECT_169_SIZE));
    }
    assert(gnb_detect_signed_size(GNB_DETECT_169_SIZE) + ED25519_SIGN_SIZE + sizeof(gnb_uuid_t) == GNB_DETECT_169_SIZE);
    unsigned char b[18] = {0, 18, GNB_PAYLOAD_TYPE_UR0};
    b[15] = 4;
    assert(gnb_frame_valid(b, sizeof b));
    b[15] = 5;
    assert(!gnb_frame_valid(b, sizeof b));
    assert(!gnb_frame_valid(b, GNB_MAX_PAYLOAD_SIZE + 1u));
    printf("Frame checks passed, DETECT_ADDR=%zu bytes\n", (size_t)DETECT_ADDR_FRAME_PAYLOAD_SIZE);
    return 0;
}
