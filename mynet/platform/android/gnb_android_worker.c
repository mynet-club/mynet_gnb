#include <android/log.h>
#include <unistd.h>
#include "gnb.h"
#include "gnb_worker.h"

static int notify_worker(gnb_worker_t *worker) {
    if (NULL == worker || !worker->wake_initialized) {
        return 0;
    }
    pthread_mutex_lock(&worker->wake_lock);
    worker->wake_pending = 1;
    pthread_cond_signal(&worker->wake_cond);
    pthread_mutex_unlock(&worker->wake_lock);
    return 0;
}

void gnb_android_worker_sleep_ms(gnb_worker_t *worker, int ms) {
    if (ms <= 0 || NULL == worker || 0 == worker->thread_worker_flag) {
        return;
    }
    if (!worker->wake_initialized) {
        usleep((useconds_t)ms * 1000u);
        return;
    }
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec  += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec  += 1;
        ts.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&worker->wake_lock);
    if (worker->thread_worker_flag && !worker->wake_pending) {
        pthread_cond_timedwait(&worker->wake_cond, &worker->wake_lock, &ts);
    }
    worker->wake_pending = 0;
    pthread_mutex_unlock(&worker->wake_lock);
}

void gnb_android_worker_init(gnb_worker_t *worker, int use_condition) {
    if (!use_condition) return; /* Primary uses poll + eventfd. */
    worker->notify = notify_worker;
    pthread_condattr_t attr;
    if (pthread_condattr_init(&attr)) return;
    if (!pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) &&
        !pthread_mutex_init(&worker->wake_lock, NULL)) {
        if (pthread_cond_init(&worker->wake_cond, &attr))
            pthread_mutex_destroy(&worker->wake_lock);
        else
            worker->wake_initialized = 1;
    }
    pthread_condattr_destroy(&attr);
}

void gnb_android_worker_destroy(gnb_worker_t *worker) {
    if (!worker->wake_initialized) return;
    pthread_cond_destroy(&worker->wake_cond);
    pthread_mutex_destroy(&worker->wake_lock);
    worker->wake_initialized = 0;
}

void gnb_android_stop_workers(gnb_core_t *core, gnb_worker_t **workers, size_t count) {
    /* Wake the whole group before waiting for any one worker. */
    for (size_t i = 0; i < count; ++i) {
        if (!workers[i]) continue;
        workers[i]->stop(workers[i]);
        notify_worker(workers[i]);
    }
    for (size_t i = 0; i < count; ++i)
        if (workers[i]) gnb_worker_wait_worker_stopped(core, workers[i]);
}

void gnb_android_worker_wait_stopped(gnb_worker_t *worker) {
    struct timespec start_ts, now_ts;
    clock_gettime(CLOCK_MONOTONIC, &start_ts);
    int waited_iters = 0;
    int warned = 0;
    do {
        if ( 0 == worker->thread_worker_run_flag ) {
            break;
        }
        if ((waited_iters % 20) == 0) {
            notify_worker(worker);
        }
        waited_iters++;
        if (!warned && (waited_iters % 500) == 0) {
            clock_gettime(CLOCK_MONOTONIC, &now_ts);
            long elapsed_ms = (now_ts.tv_sec - start_ts.tv_sec) * 1000L +
                              (now_ts.tv_nsec - start_ts.tv_nsec) / 1000000L;
            if (elapsed_ms >= 2000L) {
                __android_log_print(ANDROID_LOG_WARN, "GnbNative",
                    "Still waiting worker [%s] stop after %ldms", worker->name, elapsed_ms);
                warned = 1;
            }
        }
        // Other workers can be sleeping between ticks. Avoid spinning a CPU until they exit.
        usleep(1000);
    } while(1);
}
