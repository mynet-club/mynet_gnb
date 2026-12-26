#ifndef GNB_DUAL_INDEX_H
#define GNB_DUAL_INDEX_H

// One worker thread owns both encoders. Ordinary peers are explicitly
// enrolled, never selected by failure of a signed lookup.
typedef struct _index_worker_ctx_t {
    gnb_core_t *gnb_core;
    gnb_payload16_t *index_frame_payload;
    unsigned char payload_buffer[4096];
    struct timeval now_timeval;
    uint64_t now_time_sec;
    uint64_t now_time_usec;
    uint64_t last_post_addr_ts_sec;
    pthread_t thread_worker;
    gnb_address_list_t *ordinary;
    uint64_t peers[128];
    size_t peer_count;
} index_worker_ctx_t;

static inline int ordinary_peer(index_worker_ctx_t *ctx, uint64_t id) {
    if (ctx->ordinary)
        for (size_t i=0; i<ctx->peer_count; ++i)
            if (ctx->peers[i] == id) return 1;
    return 0;
}
void gnb_ordinary_post(gnb_worker_t *);
void gnb_ordinary_request(gnb_worker_t *, gnb_node_t *);
int gnb_ordinary_receive(gnb_core_t *, gnb_worker_in_data_t *);
#endif
