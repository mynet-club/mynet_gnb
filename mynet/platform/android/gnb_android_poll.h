#pragma once
#include "gnb.h"
#include "gnb_pf.h"

void *gnb_android_poll(gnb_worker_t *worker, gnb_core_t *core, gnb_pf_core_t *pf,
                       int stop_fd,
                       void (*tick)(gnb_core_t *),
                       ssize_t (*udp)(gnb_core_t *, gnb_pf_core_t *, uint8_t, int),
                       ssize_t (*tun)(gnb_core_t *, gnb_pf_core_t *));
