#ifndef GNB_UF_WINDOW_H
#define GNB_UF_WINDOW_H

#include <stdint.h>
#include "gnb_node_type.h"

/* Private to the running core. Keep the shared gnb.map node layout intact. */
typedef struct {
    uint64_t last_accept;
    uint32_t retired;
} gnb_uf_window_t;

#if UNIFIED_FORWARDING_RECV_SEQ_ARRAY_SIZE != 32
#error Update the retired slot mask for the new window size
#endif

/* The caller serializes access. Retired entries still reject exact duplicates
 * while the new sequence range fills, but no longer raise its lower bound. */
static inline int gnb_uf_accept(gnb_uf_window_t *state, uint64_t *slots,
                                uint64_t seq, uint64_t now) {
    if (!seq) return 0;
    int lowest = 0, free_slot = -1;
    for (int i = 0; i < UNIFIED_FORWARDING_RECV_SEQ_ARRAY_SIZE; ++i) {
        if (slots[i] == seq) return 0;
        if (state->retired & (UINT32_C(1) << i)) free_slot = i;
        if (slots[i] < slots[lowest]) lowest = i;
    }
    if (free_slot >= 0) {
        lowest = free_slot;
    } else if (seq < slots[lowest]) {
        if (now < state->last_accept || now - state->last_accept < 10) return 0;
        state->retired = UINT32_MAX;
    }
    slots[lowest] = seq;
    state->retired &= ~(UINT32_C(1) << lowest);
    state->last_accept = now;
    return 1;
}
#endif
