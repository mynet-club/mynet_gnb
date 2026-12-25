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

#ifndef GNB_PAYLOAD16_H
#define GNB_PAYLOAD16_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>

#if defined(__linux__) || defined(__FreeBSD__) || defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__)
#include <netinet/in.h>
#endif

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#pragma pack(push, 1)
typedef struct _gnb_payload16_t{
    uint16_t size;
    unsigned char type;
    unsigned char sub_type;
    unsigned char data[0];
} __attribute__ ((packed)) gnb_payload16_t;
#pragma pack(pop)

#define GNB_PAYLOAD16_HEAD_SIZE 4
#define GNB_MAX_PAYLOAD_SIZE 65535

uint16_t gnb_payload16_set_size(gnb_payload16_t *gnb_payload16, uint16_t new_size);
uint16_t gnb_payload16_size(gnb_payload16_t *gnb_payload16);
uint16_t gnb_payload16_set_data_len(gnb_payload16_t *gnb_payload16, uint16_t new_len);
uint16_t gnb_payload16_data_len(gnb_payload16_t *gnb_payload16);

typedef struct _gnb_payload16_ctx_t {
    //当前 当前payload(frame) 已收到的字节数
    //r_len足2字节时，接收的数据存 gnb_payload
    //r_len 不足2字节时，接收的数据存 buffer
    int r_len;
    unsigned char buffer[2];
    //传入payload
    gnb_payload16_t *gnb_payload16;
    //传入的 payload 内存块大小
    uint32_t max_payload_size;
    void *udata;
} gnb_payload16_ctx_t;

gnb_payload16_ctx_t* gnb_payload16_ctx_init(gnb_payload16_ctx_t *gnb_payload16_ctx, gnb_payload16_t *gnb_payload16, uint16_t max_payload_size);
typedef int (*gnb_payload16_handle_cb_t)(gnb_payload16_t *gnb_payload16, void *ctx);
int gnb_payload16_handle(void *data, size_t data_size, gnb_payload16_ctx_t *gnb_payload16_ctx, gnb_payload16_handle_cb_t cb);
/*
 * 获取 payload 帧总长度（含 4 字节头部）与数据区长度（不含头部）。
 * 注意：
 * 1. GNB_PAYLOAD16_DATA_SIZE 当前内置了 size < GNB_PAYLOAD16_HEAD_SIZE 的下溢保护
 *    （非法帧长时返回 0，避免 uint16_t 下溢为 65532~65535 引发越界读），仅作为过渡期安全保护。
 * 2. 所有调用方必须自行校验返回值的合法下界与上界（例如与具体协议帧结构体大小、缓冲区容量比对），
 *    不得依赖此宏做完整性校验；待全部调用方边界检查规范后，可考虑简化为直接相减。
 */
#define GNB_PAYLOAD16_FRAME_SIZE(payload) ((uint16_t)ntohs((payload)->size))
#define GNB_PAYLOAD16_DATA_SIZE(payload) ({ \
    uint16_t _p16_size = ntohs((payload)->size); \
    (uint16_t)(_p16_size < GNB_PAYLOAD16_HEAD_SIZE ? 0 : (_p16_size - GNB_PAYLOAD16_HEAD_SIZE)); \
})

#endif
