#!/usr/bin/env bash

# Copyright (C) gnbdev
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

# gnb_config/i18n/zh_CN.sh - OpenGNB TUI Language Pack (zh_CN)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="zh_CN"
LANG_SHORT="[L:ZH]"
LANG_LABEL="简体中文"

# 全局底部微标与按需帮助
T_NAV_BAR=""
T_HELP_POPUP="Tab/方向键:换项  Enter:执行  Esc:脱焦  (支持鼠标)"

# Form 0 (欢迎屏)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [阶段 1]: 节点向公网 Index 发送信令，探测各自的 NAT 映射"
T0_STAGE2_CAP=">> [阶段 2]: Index 交换外网映射，节点通过多 Socket 并发打洞"
T0_STAGE3_CAP=">> [阶段 3]: 成功建立直连 P2P 通信！业务数据零中继全速传输"
T0_BTN_HELP=$'   \033[4mH\033[24m 帮助   '
T0_BTN_START=$'   \033[4mS\033[24m 开始   '
T0_BTN_LANG=$'   \033[4mL\033[24m 语言   '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m 鼠标:开   '
T0_BTN_MOUSE_OFF=$'  \033[4mM\033[24m 鼠标:关   '
T0_BTN_EXIT=$'   \033[4mQ\033[24m 退出   '
T0_INFO_HELP="说明: 显示或隐藏快捷键与操作帮助"
T0_INFO_START="说明: 启动向导，交互式规划 OpenGNB 对等网络"
T0_INFO_LANG="说明: 切换界面语言 [当前: 简体中文] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="说明: 开启或关闭终端鼠标追踪 (按 M 切换，关闭后可用终端原生复制)"
T0_INFO_EXIT="说明: 退出向导程序"

# Form 1 (route.conf 规划 - 纯数据收集)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="规划节点数量 (2-254):"
T1_LBL_SUBNET="虚拟私网网段:"
T1_LBL_MASK="子网掩码 (A/B/C类):"
T1_INFO_NODES="提示: 建议小规模网络配置 2-5 个节点，节点 ID 自动分配为 1001, 1002..."
T1_INFO_SUBNET="提示: 虚拟私网 IP 前缀，例如 10.1.0，各节点将自动分配为 .1, .2, .3..."
T1_INFO_MASK="提示: 标准点分十进制掩码，例如 255.255.255.0 (C类) 或 255.255.0.0 (B类)"
T1_BTN_HELP=$'   \033[4mH\033[24m 帮助   '
T1_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T1_BTN_VI=$'  \033[4mV\033[24m vi编辑  '
T1_BTN_NEXT=$'  \033[4mN\033[24m 下一步  '
T1_BTN_EXIT=$'   \033[4mQ\033[24m 退出   '
T1_INFO_HELP="说明: 显示或隐藏快捷键与操作帮助"
T1_INFO_BACK="说明: 返回上一步，当前输入内容在内存中保留"
T1_INFO_VI="说明: 唤起 vi 编辑 route.conf (支持 net-to-net 与 relay 转发)"
T1_INFO_NEXT="说明: 校验并暂存网段规划，进入节点寻址配置"
T1_INFO_EXIT="说明: 退出向导，放弃未保存的输入"
T1_ERR_NODES="错误: 节点数必须为 2 到 254 之间的整数"
T1_ERR_SUBNET="错误: 网段必须为3段点分十进制 (如 10.1.0, 每段0-255)"
T1_ERR_MASK="错误: 掩码不合法 (如 255.255.255.0 或 255.255.0.0)"

# Form 2 (address.conf 规划)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Index 节点 1 (主):"
T2_LBL_IDX2="Index 节点 2 (备):"
T2_LBL_IDX3="Index 节点 3 (备):"
T2_INFO_IDX1="提示: 填写主 Index 的 IP|端口 或 IP/端口 (如 1.2.3.4|9001，支持 IPv6)"
T2_INFO_IDX2="提示: (选填) 备用 Index 2 的 IP|端口 或 IP/端口 (支持 IPv4 / IPv6)"
T2_INFO_IDX3="提示: (选填) 备用 Index 3 的 IP|端口 或 IP/端口 (支持 IPv4 / IPv6)"
T2_BTN_HELP=$'   \033[4mH\033[24m 帮助   '
T2_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T2_BTN_VI=$'  \033[4mV\033[24m vi编辑  '
T2_BTN_NEXT=$'  \033[4mN\033[24m 下一步  '
T2_BTN_EXIT=$'   \033[4mQ\033[24m 退出   '
T2_INFO_HELP="说明: 显示或隐藏快捷键与操作帮助"
T2_INFO_BACK="说明: 返回上一步，重新调整节点数量与网段"
T2_INFO_VI="说明: 唤起 vi 编辑器自定义 address.conf (支持多 Index 及 IPv6)"
T2_INFO_NEXT="说明: 校验 Index 寻址配置，推进至节点核心参数设置 (node.conf)"
T2_INFO_EXIT="说明: 退出向导，不执行任何写盘操作"
T2_ERR_IDX="错误: 请用 | 或 / 分隔 IP 与端口 (如 1.2.3.4|9001)"

# Form 3 (node.conf 规划)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="起始监听端口 (Base Port):"
T3_LBL_MTU="数据传输单元 (MTU):"
T3_LBL_PASSCODE="通信口令 (Passcode):"
T3_LBL_MULTI_SOCK="多套接字探测 (Multi-Socket):"
T3_LBL_UNIFIED_FWD="联合转发模式 (Unified Forward):"
T3_LBL_CRYPTO="数据加密算法 (Crypto Algorithm):"
T3_LBL_ZIP="流量压缩传输 (Zip Compression):"
T3_INFO_PORT="提示: 节点监听基准端口，默认 9001，后续节点端口依次累加 (9002, 9003...)"
T3_INFO_MTU="提示: 虚拟网卡 MTU 大小 (默认 1400，推荐范围 1280 ~ 1500)"
T3_INFO_PASSCODE="提示: 强烈建议填独立 32 位十六进制口令(如 0x1a2b3c4d)，留空用系统默认"
T3_INFO_MULTI_SOCK="提示: 开关多套接字并发探测，可显著提升复杂 NAT 网络下的穿透成功率"
T3_INFO_UNIFIED_FWD="提示: 联合转发: auto(自动协同) / off(关闭) / force(强制中继)"
T3_INFO_CRYPTO="提示: 数据传输加密: xor(轻量高速) / arc4 / none(无加密)"
T3_INFO_ZIP="提示: 数据流压缩: off(禁用省CPU) / auto(自适应) / force(强制压缩)"
T3_BTN_HELP=$'   \033[4mH\033[24m 帮助   '
T3_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T3_BTN_NEXT=$'  \033[4mN\033[24m 下一步  '
T3_BTN_EXIT=$'   \033[4mQ\033[24m 退出   '
T3_INFO_HELP="说明: 显示或隐藏快捷键与操作帮助"
T3_INFO_BACK="说明: 返回上一步，重新修改 address.conf"
T3_INFO_NEXT="说明: 保存节点核心参数设置，进入总览与生成界面"
T3_INFO_EXIT="说明: 退出向导，放弃未保存设置"
T3_ERR_PORT="错误: 端口必须为 1024 到 65535 之间的整数"
T3_ERR_MTU="错误: MTU 必须为 576 到 1500 之间的整数 (建议 1400)"
T3_ERR_PASSCODE="错误: Passcode 须为 1~8 位十六进制 (如 0x1a2b3c4d) 或留空"

# Form 4 (汇总总览、密钥检测与生成交付)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ 配置总览与确认 / Review Summary ]"
T4_LBL_ROUTE_INFO="拓扑规划 (route.conf):"
T4_LBL_ADDR_INFO="寻址服务 (address.conf):"
T4_LBL_NODE_INFO="节点参数 (node.conf):"
T4_LBL_KEYS_DIR="密钥目录 (Keys Dir):"
T4_LBL_KEYS_STATUS="密钥状态 (Keys Status):"
T4_LBL_KEYS_HINT="操作指引 (Action):"
T4_LBL_KEYS_BAK="最近备份 (Backup):"
T4_KEY_STAT_NONE="未检测到密钥 (0 / %d 节点)"
T4_KEY_STAT_LESS="已有 %d 组 (匹配 %d/%d，缺 %d 组)"
T4_KEY_STAT_MATCH="已就绪 (%d / %d 节点，数量一致)"
T4_KEY_STAT_MORE="已有 %d 组 (规划 %d 节点，将用前 %d 组)"
T4_KEY_HINT_NONE="可往上述目录导入已有密钥，或按 [K 创建密钥] 生成新密钥"
T4_KEY_HINT_LESS="扩容可按 [A 补齐密钥] 保留旧密钥；[K 重建密钥] 将先备份再新建"
T4_KEY_HINT_READY="可直接按 [G 生成配置]，或按 [K 重建密钥] 备份原密钥后全新生成"
T4_BTN_HELP=$'   \033[4mH\033[24m 帮助   '
T4_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T4_BTN_KEY_CREATE=$' \033[4mK\033[24m 创建密钥 '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m 重建密钥 '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m 补齐密钥 '
T4_BTN_GEN=$' \033[4mG\033[24m 生成配置 '
T4_BTN_EXIT=$'   \033[4mQ\033[24m 退出   '
T4_INFO_HELP="说明: 显示或隐藏快捷键与操作帮助"
T4_INFO_BACK="说明: 返回上一步，微调 node.conf 参数"
T4_INFO_KEY_CREATE="说明: 在 <CONF>/staging/keys/ 中为全部规划节点创建新密钥"
T4_INFO_KEY_REBUILD="说明: 先将原密钥备份到带时间戳目录，再全新创建全部节点密钥"
T4_INFO_KEY_FILL="说明: 保留原密钥不动，仅为扩容新增的缺失节点补齐新密钥"
T4_INFO_GEN="说明: 重扫密钥目录，密钥齐备时生成节点配置与部署文档 (不覆盖密钥)"
T4_INFO_EXIT="说明: 退出向导 (若已生成配置，将在主屏显示完整输出路径)"
T4_ERR_NO_KEYS="无密钥 (0/%d)，请导入至 <CONF>/staging/keys/ 或按 K 创建"
T4_ERR_LESS_KEYS="密钥不足 (%d/%d 缺 %d)，请导入、按 A 补齐或按 K 重建"
T4_ERR_NO_CRYPTO="未找到 gnb_crypto，请先编译或设置 GNB_BIN_DIR=<bin目录>"
T4_ERR_KEY_FAIL="密钥生成失败，请检查 gnb_crypto 与目录权限"
T4_MSG_KEY_CREATED="已创建 %d 组新密钥至 <CONF>/staging/keys/"
T4_MSG_KEY_REBUILT="已备份至 %s，重建 %d 组新密钥"
T4_MSG_KEY_FILLED="已保留旧密钥，补齐 %d 组缺失密钥"
T4_OUTPUT_NODES=">> [OK] 已输出 <CONF>/1001~%d/ 与 OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="配置与部署文档已生成，退出向导后终端将显示完整路径"
T4_PROG_KEY="正在创建密钥: node %d (%d/%d)..."
T4_PROG_NODE="正在生成配置: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[安全提示] <CONF>/staging/ 含全网私钥，部署后请离线保管或安全清理"
T_EXIT_SEC_TITLE="[安全提示]"
T_EXIT_SEC_LINE1="%s/staging/ 存放全网所有节点私钥（含历史备份）。"
T_EXIT_SEC_LINE2="节点包分发部署完成后，请将其离线备份保管或从本机安全清理，切勿遗留或提交至 Git。"
