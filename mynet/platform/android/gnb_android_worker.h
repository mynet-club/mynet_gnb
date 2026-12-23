#pragma once
#include <stddef.h>
#include "gnb_worker_type.h"

void gnb_android_worker_init(gnb_worker_t *worker, int use_condition);
void gnb_android_worker_destroy(gnb_worker_t *worker);
void gnb_android_worker_wait_stopped(gnb_worker_t *worker);
void gnb_android_worker_sleep_ms(gnb_worker_t *worker, int ms);
void gnb_android_stop_workers(gnb_core_t *core, gnb_worker_t **workers, size_t count);
