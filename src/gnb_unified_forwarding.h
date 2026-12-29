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

#ifndef GNB_UNIFIED_FORWARDING_H
#define GNB_UNIFIED_FORWARDING_H

#include <stdint.h>

/*
 * 统一转发（Unified Forwarding）模块
 *
 * 当本节点与目的节点无法直连时，通过“同时与两端连通的第三方节点”进行中继转发：
 * - 发端在 IP 帧 payload 尾部追加定长脚部（gnb_unified_forwarding_frame_foot_t），
 *   记录源节点、目的节点、中继节点 ID 与递增序号，并置位 sub_type 标志；
 * - 中继节点收到后识别目的节点非本机，直接透传给目的节点；
 * - 目的节点收到后剥离尾部 foot（多路径模式下同时按 seq 滑动窗口去重），再交由后续解包/写 TUN。
 */

typedef struct _gnb_core_t gnb_core_t;
typedef struct _gnb_payload16_t gnb_payload16_t;
typedef struct _gnb_node_t  gnb_node_t;
typedef struct _gnb_sockaddress_t gnb_sockaddress_t;

/*
 * TUN 侧单路径统一转发：选定一个中继节点，追加 foot 后发出。
 * 返回 1 表示本机接受发送，-2 表示无可用中继，-1 表示策略阻断或发送失败。
 */
int gnb_unified_forwarding_tun(gnb_core_t *gnb_core, gnb_pf_ctx_t *pf_ctx);

/*
 * TUN 侧多路径统一转发（SUPER / HYPER 模式）：
 * - SUPER 模式下非 TCP 流量降级为单路径转发；
 * - 其余流量先直连目的节点，再并发转发至最多 5 个未过期中继节点。
 * 返回本机接受的 UDP 数据报数（含直发，最多 6），非正值表示没有成功发送。
 * 本地发送结果不代表远端可达，不能用于刷新链路状态。
 */
int gnb_unified_forwarding_with_multi_path_tun(gnb_core_t *gnb_core, gnb_pf_ctx_t *pf_ctx);

/* INET 侧收包处理返回值 */
#define UNIFIED_FORWARDING_DROP    -2  /* 静默节点拒绝转发，或多路径重复/过旧序号丢弃 */
#define UNIFIED_FORWARDING_ERROR   -1  /* 报文长度非法或源/目的节点不存在 */
#define UNIFIED_FORWARDING_TO_TUN   0  /* 目的为本节点，已剥离 foot，继续进入后续解包写 TUN */
#define UNIFIED_FORWARDING_TO_INET  1  /* 本节点为中继，已转发给目的节点，流程结束 */

/* 为目的节点挑选或刷新一个未过期的统一转发中继节点 ID */
void gnb_uf_refresh_candidate(gnb_node_t *dst, uint64_t id, uint64_t now);
void gnb_setup_unified_forwarding_nodeid(gnb_core_t *gnb_core, gnb_node_t *dst_node);

/* INET 侧单路径统一转发收包处理（核验来源节点已认证 IP 后中继转发，或目的为本机时更新回程中继并剥离 foot） */
int gnb_unified_forwarding_inet(gnb_core_t *gnb_core, gnb_payload16_t *payload, gnb_sockaddress_t *source_node_addr);

/* INET 侧多路径统一转发收包处理（核验来源节点已认证 IP 后中继转发，或目的为本机时按 src_node 去重并剥离 foot） */
int gnb_unified_forwarding_multi_path_inet(gnb_core_t *gnb_core, gnb_payload16_t *payload, gnb_sockaddress_t *source_node_addr);

#endif
