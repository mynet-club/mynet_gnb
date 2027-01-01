#ifndef GNB_INDEX_AUTO_H
#define GNB_INDEX_AUTO_H

/* The secure worker owns this second, independent cache on the same thread. */
typedef struct gnb_ordinary_service gnb_ordinary_service_t;
gnb_ordinary_service_t *gnb_ordinary_service_create(gnb_core_t *core);
void gnb_ordinary_service_receive(gnb_ordinary_service_t *ctx, gnb_worker_in_data_t *in,
                                  uint64_t sec, uint64_t usec);

static inline int gnb_empty_index_signature(const unsigned char *signature) {
    static const unsigned char zero[ED25519_SIGN_SIZE] = {0};
    return memcmp(signature, zero, sizeof(zero)) == 0;
}
#endif
