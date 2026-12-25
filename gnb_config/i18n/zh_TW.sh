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

# gnb_config/i18n/zh_TW.sh - OpenGNB TUI Language Pack (zh_TW)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="zh_TW"
LANG_SHORT="[L:TW]"
LANG_LABEL="繁體中文"

# 全局底部微標與按需幫助
T_NAV_BAR=""
T_HELP_POPUP="Tab/方向鍵:換項  Enter:執行  Esc:取消焦點  (支援滑鼠)"

# Form 0 (歡迎畫面)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [階段 1]: 節點向公網 Index 發送信令，探測各自的 NAT 對應"
T0_STAGE2_CAP=">> [階段 2]: Index 交換外網位址，節點透過多 Socket 並行穿透"
T0_STAGE3_CAP=">> [階段 3]: 成功建立直連 P2P 通訊！業務資料零中繼全速傳輸"
T0_BTN_HELP=$'   \033[4mH\033[24m 說明   '
T0_BTN_START=$'   \033[4mS\033[24m 開始   '
T0_BTN_LANG=$'   \033[4mL\033[24m 語言   '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m 滑鼠:開   '
T0_BTN_MOUSE_OFF=$'  \033[4mM\033[24m 滑鼠:關   '
T0_BTN_EXIT=$'   \033[4mQ\033[24m 結束   '
T0_INFO_HELP="說明: 顯示或隱藏快捷鍵與操作說明"
T0_INFO_START="說明: 啟動設定精靈，互動式規劃 OpenGNB 對等網路"
T0_INFO_LANG="說明: 切換介面語言 [目前: 繁體中文] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="說明: 開啟或關閉終端滑鼠追蹤 (按 M 切換，關閉後可用終端原生複製)"
T0_INFO_EXIT="說明: 結束設定精靈程式"

# Form 1 (route.conf 規劃)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="規劃節點數量 (2-254):"
T1_LBL_SUBNET="虛擬私網網段:"
T1_LBL_MASK="子網路遮罩 (A/B/C類):"
T1_INFO_NODES="提示: 建議小型網路設定 2-5 個節點，節點 ID 自動分配為 1001, 1002..."
T1_INFO_SUBNET="提示: 虛擬私網 IP 首碼，例如 10.1.0，各節點將自動分配為 .1, .2, .3..."
T1_INFO_MASK="提示: 標準點分十進位遮罩，例如 255.255.255.0 (C類) 或 255.255.0.0 (B類)"
T1_BTN_HELP=$'   \033[4mH\033[24m 說明   '
T1_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T1_BTN_VI=$'  \033[4mV\033[24m vi編輯  '
T1_BTN_NEXT=$'  \033[4mN\033[24m 下一步  '
T1_BTN_EXIT=$'   \033[4mQ\033[24m 結束   '
T1_INFO_HELP="說明: 顯示或隱藏快捷鍵與操作說明"
T1_INFO_BACK="說明: 返回上一步，目前輸入內容會保留在記憶體中"
T1_INFO_VI="說明: 呼叫 vi 編輯 route.conf (支援 net-to-net 與 relay 轉發)"
T1_INFO_NEXT="說明: 驗證並暫存網段規劃，進入節點尋址設定"
T1_INFO_EXIT="說明: 結束設定精靈，捨棄未儲存的輸入"
T1_ERR_NODES="錯誤: 節點數必須為 2 到 254 之間的整數"
T1_ERR_SUBNET="錯誤: 網段必須為 3 段點分十進位 (如 10.1.0, 每段 0-255)"
T1_ERR_MASK="錯誤: 子網路遮罩無效 (如 255.255.255.0 或 255.255.0.0)"

# Form 2 (address.conf 規劃)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Index 節點 1 (主):"
T2_LBL_IDX2="Index 節點 2 (備):"
T2_LBL_IDX3="Index 節點 3 (備):"
T2_INFO_IDX1="提示: 填寫主 Index 的 IP|埠 或 IP/埠 (如 1.2.3.4|9001，支援 IPv6)"
T2_INFO_IDX2="提示: (選填) 備用 Index 2 的 IP|連接埠 或 IP/連接埠 (支援 IPv4 / IPv6)"
T2_INFO_IDX3="提示: (選填) 備用 Index 3 的 IP|連接埠 或 IP/連接埠 (支援 IPv4 / IPv6)"
T2_BTN_HELP=$'   \033[4mH\033[24m 說明   '
T2_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T2_BTN_VI=$'  \033[4mV\033[24m vi編輯  '
T2_BTN_NEXT=$'  \033[4mN\033[24m 下一步  '
T2_BTN_EXIT=$'   \033[4mQ\033[24m 結束   '
T2_INFO_HELP="說明: 顯示或隱藏快捷鍵與操作說明"
T2_INFO_BACK="說明: 返回上一步，重新調整節點數量與網段"
T2_INFO_VI="說明: 呼叫 vi 編輯器自訂 address.conf (支援多 Index 及 IPv6)"
T2_INFO_NEXT="說明: 驗證 Index 位址設定，前往節點核心參數設定 (node.conf)"
T2_INFO_EXIT="說明: 結束設定精靈，不執行任何寫入磁碟操作"
T2_ERR_IDX="錯誤: 請用 | 或 / 分隔 IP 與連接埠 (如 1.2.3.4|9001)"

# Form 3 (node.conf 規劃)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="起始監聽連接埠 (Base Port):"
T3_LBL_MTU="資料傳輸單元 (MTU):"
T3_LBL_PASSCODE="通訊口令 (Passcode):"
T3_LBL_MULTI_SOCK="多套接字探測 (Multi-Socket):"
T3_LBL_UNIFIED_FWD="聯合轉發模式 (Unified Forward):"
T3_LBL_CRYPTO="資料加密演算法 (Crypto):"
T3_LBL_ZIP="流量壓縮傳輸 (Zip Compression):"
T3_INFO_PORT="提示: 節點監聽基準連接埠，預設 9001，後續節點依序遞增 (9002, 9003...)"
T3_INFO_MTU="提示: 虛擬網卡 MTU 大小 (預設 1400，建議範圍 1280 ~ 1500)"
T3_INFO_PASSCODE="提示: 建議填寫獨立 32 位元十六進位口令(如 0x1a2b3c4d)，留空用系統預設"
T3_INFO_MULTI_SOCK="提示: 開關多套接字並行探測，可顯著提升複雜 NAT 環境下的穿透成功率"
T3_INFO_UNIFIED_FWD="提示: 聯合轉發: auto(自動協同) / off(關閉) / force(強制中繼)"
T3_INFO_CRYPTO="提示: 資料傳輸加密: xor(高速輕量) / arc4 / none(不加密)"
T3_INFO_ZIP="提示: 資料流壓縮: off(停用省CPU) / auto(自動壓縮) / force(強制壓縮)"
T3_BTN_HELP=$'   \033[4mH\033[24m 說明   '
T3_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T3_BTN_NEXT=$'  \033[4mN\033[24m 下一步  '
T3_BTN_EXIT=$'   \033[4mQ\033[24m 結束   '
T3_INFO_HELP="說明: 顯示或隱藏快捷鍵與操作說明"
T3_INFO_BACK="說明: 返回上一步，重新修改 address.conf"
T3_INFO_NEXT="說明: 儲存節點核心參數設定，進入總覽與產生介面"
T3_INFO_EXIT="說明: 結束設定精靈，捨棄未儲存設定"
T3_ERR_PORT="錯誤: 連接埠必須為 1024 到 65535 之間的整數"
T3_ERR_MTU="錯誤: MTU 必須為 576 到 1500 之間的整數 (建議 1400)"
T3_ERR_PASSCODE="錯誤: Passcode 須為 1~8 位十六進位 (如 0x1a2b3c4d) 或留空"

# Form 4 (總覽、金鑰檢測與產生交付)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ 設定總覽與確認 / Review Summary ]"
T4_LBL_ROUTE_INFO="拓撲規劃 (route.conf):"
T4_LBL_ADDR_INFO="尋址服務 (address.conf):"
T4_LBL_NODE_INFO="節點參數 (node.conf):"
T4_LBL_KEYS_DIR="金鑰目錄 (Keys Dir):"
T4_LBL_KEYS_STATUS="金鑰狀態 (Keys Status):"
T4_LBL_KEYS_HINT="操作指引 (Action):"
T4_LBL_KEYS_BAK="最近備份 (Backup):"
T4_KEY_STAT_NONE="未偵測到金鑰 (0 / %d 節點)"
T4_KEY_STAT_LESS="已有 %d 組 (符合 %d/%d，缺 %d 組)"
T4_KEY_STAT_MATCH="已就緒 (%d / %d 節點，數量一致)"
T4_KEY_STAT_MORE="已有 %d 組 (規劃 %d 節點，將用前 %d 組)"
T4_KEY_HINT_NONE="可往上述目錄匯入既有金鑰，或按 [K 建立金鑰] 產生新金鑰"
T4_KEY_HINT_LESS="擴容可按 [A 補齊金鑰] 保留舊金鑰；[K 重建金鑰] 將先備份再新建"
T4_KEY_HINT_READY="可直接按 [G 產生設定]，或按 [K 重建金鑰] 備份原金鑰後全新產生"
T4_BTN_HELP=$'   \033[4mH\033[24m 說明   '
T4_BTN_BACK=$'   \033[4mB\033[24m 返回   '
T4_BTN_KEY_CREATE=$' \033[4mK\033[24m 建立金鑰 '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m 重建金鑰 '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m 補齊金鑰 '
T4_BTN_GEN=$' \033[4mG\033[24m 產生設定 '
T4_BTN_EXIT=$'   \033[4mQ\033[24m 結束   '
T4_INFO_HELP="說明: 顯示或隱藏快捷鍵與操作說明"
T4_INFO_BACK="說明: 返回上一步，調整 node.conf 參數"
T4_INFO_KEY_CREATE="說明: 在 <CONF>/staging/keys/ 中為全部規劃節點建立新金鑰"
T4_INFO_KEY_REBUILD="說明: 先將原金鑰備份到時間戳記目錄，再全新建立全部節點金鑰"
T4_INFO_KEY_FILL="說明: 保留原金鑰不動，僅為擴容新增的缺失節點補齊新金鑰"
T4_INFO_GEN="說明: 重掃金鑰目錄，金鑰齊備時產生節點設定與部署文件 (不覆蓋金鑰)"
T4_INFO_EXIT="說明: 結束設定精靈 (若已產生設定，將在主畫面顯示完整輸出路徑)"
T4_ERR_NO_KEYS="無金鑰 (0/%d)，請匯入至 <CONF>/staging/keys/ 或按 K 建立"
T4_ERR_LESS_KEYS="金鑰不足 (%d/%d 缺 %d)，請匯入、按 A 補齊或按 K 重建"
T4_ERR_NO_CRYPTO="找不到 gnb_crypto，請先編譯或設定 GNB_BIN_DIR=<bin目錄>"
T4_ERR_KEY_FAIL="金鑰產生失敗，請檢查 gnb_crypto 與目錄權限"
T4_MSG_KEY_CREATED="已建立 %d 組新金鑰至 <CONF>/staging/keys/"
T4_MSG_KEY_REBUILT="已備份至 %s，重建 %d 組新金鑰"
T4_MSG_KEY_FILLED="已保留舊金鑰，補齊 %d 組缺失金鑰"
T4_OUTPUT_NODES=">> [OK] 已輸出 <CONF>/1001~%d/ 與 OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="設定與部署文件已產生，結束精靈後終端機將顯示完整路徑"
T4_PROG_KEY="正在建立金鑰: node %d (%d/%d)..."
T4_PROG_NODE="正在產生設定: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[安全提示] <CONF>/staging/ 含全網私鑰，部署後請離線保管或安全清理"
T_EXIT_SEC_TITLE="[安全提示]"
T_EXIT_SEC_LINE1="%s/staging/ 存放全網所有節點私鑰（含歷史備份）。"
T_EXIT_SEC_LINE2="節點包分發部署完成後，請將其離線備份保管或從本機安全清理，切勿遺留或提交至 Git。"
