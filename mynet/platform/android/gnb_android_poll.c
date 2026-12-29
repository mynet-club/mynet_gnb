#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include "gnb_android_poll.h"

void *gnb_android_poll(gnb_worker_t *gnb_worker, gnb_core_t *gnb_core,
                       gnb_pf_core_t *pf_core, int stop_fd,
                       void (*tick)(gnb_core_t *),
                       ssize_t (*handle_udp)(gnb_core_t *, gnb_pf_core_t *, uint8_t, int),
                       ssize_t (*handle_tun)(gnb_core_t *, gnb_pf_core_t *)) {
    if ( gnb_core->conf->activate_tun && -1 == gnb_core->tun_fd ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "tun_fd[%d] err\n", gnb_core->tun_fd);
        gnb_worker->thread_worker_run_flag = 0;
        return NULL;
    }

    int max_fds = 2;
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
        max_fds += gnb_core->conf->udp6_socket_num;
    }
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
        max_fds += gnb_core->conf->udp4_socket_num;
    }
    struct pollfd *pfds = (struct pollfd *)calloc((size_t)max_fds, sizeof(struct pollfd));
    int *pfd_kind = (int *)calloc((size_t)max_fds, sizeof(int));
    int *pfd_idx  = (int *)calloc((size_t)max_fds, sizeof(int));
    if (NULL == pfds || NULL == pfd_kind || NULL == pfd_idx) {
        free(pfds);
        free(pfd_kind);
        free(pfd_idx);
        gnb_worker->thread_worker_run_flag = 0;
        return NULL;
    }

    /* kind: 0=stop_fd, 1=tun_fd, 2=udp6, 3=udp4 */
    nfds_t nfds = 0;
    if (stop_fd >= 0) {
        pfds[nfds].fd = stop_fd;
        pfds[nfds].events = POLLIN;
        pfd_kind[nfds] = 0;
        pfd_idx[nfds] = 0;
        nfds++;
    }
    if ( gnb_core->conf->activate_tun ) {
        pfds[nfds].fd = gnb_core->tun_fd;
        pfds[nfds].events = POLLIN;
        pfd_kind[nfds] = 1;
        pfd_idx[nfds] = 0;
        nfds++;
    }
    int i;
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV6 ) {
        for ( i=0; i<gnb_core->conf->udp6_socket_num; i++ ) {
            if (gnb_core->udp_ipv6_sockets[i] >= 0) {
                pfds[nfds].fd = gnb_core->udp_ipv6_sockets[i];
                pfds[nfds].events = POLLIN;
                pfd_kind[nfds] = 2;
                pfd_idx[nfds] = i;
                nfds++;
            }
        }
    }
    if ( gnb_core->conf->udp_socket_type & GNB_ADDR_TYPE_IPV4 ) {
        for ( i=0; i<gnb_core->conf->udp4_socket_num; i++ ) {
            if (gnb_core->udp_ipv4_sockets[i] >= 0) {
                pfds[nfds].fd = gnb_core->udp_ipv4_sockets[i];
                pfds[nfds].events = POLLIN;
                pfd_kind[nfds] = 3;
                pfd_idx[nfds] = i;
                nfds++;
            }
        }
    }

    gnb_worker->thread_worker_run_flag = 1;
    GNB_LOG1(gnb_core->log, GNB_LOG_ID_MAIN_WORKER, "start %s success (poll nfds=%u)!\n", gnb_worker->name, (unsigned int)nfds);

    while (gnb_worker->thread_worker_flag) {
        if (tick) tick(gnb_core);
        int n_ready = poll(pfds, nfds, 1010);
        if ( -1 == n_ready ) {
            if ( EINTR == errno ) {
                continue;
            } else {
                break;
            }
        }
        if ( 0 == n_ready ) {
            continue;
        }
        if (stop_fd >= 0 && (pfds[0].revents & (POLLIN | POLLERR | POLLHUP | POLLNVAL))) {
            break;
        }
        int tun_broken = 0;
        for (nfds_t j = 0; j < nfds; j++) {
            short re = pfds[j].revents;
            if (0 == re) continue;
            if (pfd_kind[j] == 0) continue;
            if (re & (POLLERR | POLLHUP | POLLNVAL)) {
                if (pfd_kind[j] == 1) {
                    tun_broken = 1;
                    break;
                }
                continue;
            }
            if (re & POLLIN) {
                if (pfd_kind[j] == 2) {
                    handle_udp(gnb_core, pf_core, pfd_idx[j], AF_INET6);
                } else if (pfd_kind[j] == 3) {
                    handle_udp(gnb_core, pf_core, pfd_idx[j], AF_INET);
                } else if (pfd_kind[j] == 1) {
                    handle_tun(gnb_core, pf_core);
                }
            }
        }
        if (tun_broken) {
            break;
        }
    }

    free(pfds);
    free(pfd_kind);
    free(pfd_idx);
    gnb_worker->thread_worker_run_flag = 0;
    return NULL;
}
