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

# gnb_config/i18n/ja.sh - OpenGNB TUI Language Pack (ja)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="ja"
LANG_SHORT="[L:JA]"
LANG_LABEL="日本語"

# 全局底部微标与按需帮助
T_NAV_BAR=""
T_HELP_POPUP="Tab/矢印:移動  Enter:実行  Esc:解除  (マウス可)"

# Form 0
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [フェーズ 1]: 各ノードが Index へ送信し NAT アドレスを探索"
T0_STAGE2_CAP=">> [フェーズ 2]: Index が情報を交換し、複数ソケットで並行パンチ"
T0_STAGE3_CAP=">> [フェーズ 3]: 直結 P2P 確立！トラフィックは Index を経由せず"
T0_BTN_HELP=$'  \033[4mH\033[24m ヘルプ  '
T0_BTN_START=$'   \033[4mS\033[24m 開始   '
T0_BTN_LANG=$'   \033[4mL\033[24m 言語   '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m マウス:ON '
T0_BTN_MOUSE_OFF=$' \033[4mM\033[24m マウス:OFF '
T0_BTN_EXIT=$'   \033[4mQ\033[24m 終了   '
T0_INFO_HELP="説明: ショートカットと操作ヘルプの表示/非表示を切替"
T0_INFO_START="説明: ウィザードを開始し、P2P ネットワークを構成"
T0_INFO_LANG="説明: 表示言語を切替 [現在: 日本語] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="説明: マウス操作の ON/OFF 切替 (M キー、OFF 時は端末コピー可)"
T0_INFO_EXIT="説明: ウィザードを終了"

# Form 1
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="ノード数 (2-254):"
T1_LBL_SUBNET="仮想サブネット:"
T1_LBL_MASK="サブネットマスク:"
T1_INFO_NODES="ヒント: 2〜5ノード推奨。ノードIDは 1001, 1002... と自動割当"
T1_INFO_SUBNET="ヒント: 仮想IPプレフィックス (例 10.1.0)。各ノードに .1, .2... 割当"
T1_INFO_MASK="ヒント: 標準マスク (例 255.255.255.0 [C] / 255.255.0.0 [B])"
T1_BTN_HELP=$'  \033[4mH\033[24m ヘルプ  '
T1_BTN_BACK=$'   \033[4mB\033[24m 戻る   '
T1_BTN_VI=$'  \033[4mV\033[24m vi編集  '
T1_BTN_NEXT=$'   \033[4mN\033[24m 次へ   '
T1_BTN_EXIT=$'   \033[4mQ\033[24m 終了   '
T1_INFO_HELP="説明: ショートカットと操作ヘルプの表示/非表示を切替"
T1_INFO_BACK="説明: 前へ戻る (入力内容はメモリに保持)"
T1_INFO_VI="説明: vi で route.conf を直接編集 (net-to-net / relay 対応)"
T1_INFO_NEXT="説明: サブネット設定を検証し、次へ進む"
T1_INFO_EXIT="説明: ウィザードを終了"
T1_ERR_NODES="エラー: ノード数は 2 から 254 の整数で指定してください"
T1_ERR_SUBNET="エラー: サブネット形式が不正です (例: 10.1.0)"
T1_ERR_MASK="エラー: マスク形式が不正です (例: 255.255.255.0)"

# Form 2 (address.conf)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Index ノード 1 (主):"
T2_LBL_IDX2="Index ノード 2 (副):"
T2_LBL_IDX3="Index ノード 3 (副):"
T2_INFO_IDX1="ヒント: 主 Index の IP|port または IP/port (例 1.2.3.4|9001、IPv6 可)"
T2_INFO_IDX2="ヒント: (任意) 予備 Index 2 の IP|port または IP/port (IPv4 / IPv6 可)"
T2_INFO_IDX3="ヒント: (任意) 予備 Index 3 の IP|port または IP/port (IPv4 / IPv6 可)"
T2_BTN_HELP=$'  \033[4mH\033[24m ヘルプ  '
T2_BTN_BACK=$'   \033[4mB\033[24m 戻る   '
T2_BTN_VI=$'  \033[4mV\033[24m vi編集  '
T2_BTN_NEXT=$'   \033[4mN\033[24m 次へ   '
T2_BTN_EXIT=$'   \033[4mQ\033[24m 終了   '
T2_INFO_HELP="説明: ショートカットと操作ヘルプの表示/非表示を切替"
T2_INFO_BACK="説明: 前へ戻り、ノード数やサブネットを再調整"
T2_INFO_VI="説明: vi で address.conf を直接編集 (IPv6 / 複数 Index 対応)"
T2_INFO_NEXT="説明: アドレス設定を検証し、ノード構成 (node.conf) へ進む"
T2_INFO_EXIT="説明: ウィザードを終了 (変更は破棄)"
T2_ERR_IDX="エラー: IP とポートは | または / で区切ります (例 1.2.3.4|9001)"

# Form 3 (node.conf)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="待受ポート基準 (Base Port):"
T3_LBL_MTU="パケット MTU サイズ:"
T3_LBL_PASSCODE="通信パスコード (Passcode):"
T3_LBL_MULTI_SOCK="複数ソケット探索 (Multi-Socket):"
T3_LBL_UNIFIED_FWD="統合中継転送 (Unified Forward):"
T3_LBL_CRYPTO="暗号化方式 (Crypto Algorithm):"
T3_LBL_ZIP="データ圧縮 (Zip Compression):"
T3_INFO_PORT="ヒント: 基準ポート (既定 9001)、各ノードは 9002, 9003... と連番付与"
T3_INFO_MTU="ヒント: 仮想 TUN MTU (デフォルト 1400、推奨 1280〜1500)"
T3_INFO_PASSCODE="ヒント: 独自の32bit16進(例 0x1a2b3c4d)を推奨。空欄は既定値を使用"
T3_INFO_MULTI_SOCK="ヒント: 並行ソケット探索により、厳しい NAT 環境での NAT 越え成功率を向上"
T3_INFO_UNIFIED_FWD="ヒント: 統合中継: auto(自動転送) / off(無効) / force(強制中継)"
T3_INFO_CRYPTO="ヒント: ノード間暗号化: xor(軽量高速) / arc4 / none(平文)"
T3_INFO_ZIP="ヒント: パケット圧縮: off(省CPU無効) / auto(自動) / force(常時圧縮)"
T3_BTN_HELP=$'  \033[4mH\033[24m ヘルプ  '
T3_BTN_BACK=$'   \033[4mB\033[24m 戻る   '
T3_BTN_NEXT=$'   \033[4mN\033[24m 次へ   '
T3_BTN_EXIT=$'   \033[4mQ\033[24m 終了   '
T3_INFO_HELP="説明: ショートカットと操作ヘルプの表示/非表示を切替"
T3_INFO_BACK="説明: 前へ戻り、address.conf を再編集"
T3_INFO_NEXT="説明: ノード設定を保存し、最終確認と生成へ進む"
T3_INFO_EXIT="説明: ウィザードを終了"
T3_ERR_PORT="エラー: ポートは 1024〜65535 の整数で入力してください"
T3_ERR_MTU="エラー: MTU は 576〜1500 の整数で入力してください"
T3_ERR_PASSCODE="エラー: Passcode は 1〜8 桁の16進数 (例 0x1a2b3c4d) か空欄"

# Form 4 (生成確認・鍵検査と交付)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ 設定一覧と確認 / Review Summary ]"
T4_LBL_ROUTE_INFO="トポロジ設計 (route.conf):"
T4_LBL_ADDR_INFO="アドレス (address.conf):"
T4_LBL_NODE_INFO="ノード構成 (node.conf):"
T4_LBL_KEYS_DIR="鍵ディレクトリ (Keys Dir):"
T4_LBL_KEYS_STATUS="鍵の状態 (Keys Status):"
T4_LBL_KEYS_HINT="操作ガイド (Action):"
T4_LBL_KEYS_BAK="最新バックアップ (Backup):"
T4_KEY_STAT_NONE="鍵が見つかりません (0 / %d ノード)"
T4_KEY_STAT_LESS="既存 %d 組 (一致 %d/%d、不足 %d 組)"
T4_KEY_STAT_MATCH="準備完了 (%d / %d ノード、数一致)"
T4_KEY_STAT_MORE="既存 %d 組 (計画 %d、先頭 %d 組を使用)"
T4_KEY_HINT_NONE="上記フォルダへ鍵を配置するか、[K 鍵を作成] で新規作成してください"
T4_KEY_HINT_LESS="増設時は [A 鍵を補完] で既存鍵を保持；[K 鍵再生成] は退避後に再作成"
T4_KEY_HINT_READY="[G 生成実行] で既存鍵を使用、または [K 鍵再生成] で退避後に再作成"
T4_BTN_HELP=$'  \033[4mH\033[24m ヘルプ  '
T4_BTN_BACK=$'   \033[4mB\033[24m 戻る   '
T4_BTN_KEY_CREATE=$' \033[4mK\033[24m 鍵を作成 '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m 鍵再生成 '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m 鍵を補完 '
T4_BTN_GEN=$' \033[4mG\033[24m 生成実行 '
T4_BTN_EXIT=$'   \033[4mQ\033[24m 終了   '
T4_INFO_HELP="説明: ショートカットと操作ヘルプの表示/非表示を切替"
T4_INFO_BACK="説明: 前へ戻り、node.conf パラメータを微調整"
T4_INFO_KEY_CREATE="説明: <CONF>/staging/keys/ に全ノード用の新しい鍵を作成"
T4_INFO_KEY_REBUILD="説明: 既存鍵を日時フォルダへ退避し、全ノード鍵を新規作成"
T4_INFO_KEY_FILL="説明: 既存鍵を保持したまま、不足ノード分の鍵のみ補完作成"
T4_INFO_GEN="説明: 鍵を再確認し、不足がなければ各ノード設定と配備ガイドを出力"
T4_INFO_EXIT="説明: ウィザードを終了 (生成済の場合は完全な出力パスを表示)"
T4_ERR_NO_KEYS="鍵なし (0/%d)：<CONF>/staging/keys/ へ配置か K で作成"
T4_ERR_LESS_KEYS="鍵不足 (%d/%d 不足%d)：配置、A 補完、または K 再生成"
T4_ERR_NO_CRYPTO="gnb_crypto が見つかりません。ビルドするか GNB_BIN_DIR を設定"
T4_ERR_KEY_FAIL="鍵の作成に失敗しました。gnb_crypto と権限を確認してください"
T4_MSG_KEY_CREATED="<CONF>/staging/keys/ に %d 組の鍵を作成しました"
T4_MSG_KEY_REBUILT="退避: %s (%d 組再生成)"
T4_MSG_KEY_FILLED="既存鍵を保持し、不足分 %d 組の鍵を補完しました"
T4_OUTPUT_NODES=">> [OK] <CONF>/1001~%d/ と OpenGNB_DEPLOY.md を出力"
T4_SUCCESS_MSG="生成完了！終了後に完全な出力パスを端末へ表示します"
T4_PROG_KEY="鍵を作成中: node %d (%d/%d)..."
T4_PROG_NODE="設定を生成中: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[安全注意] <CONF>/staging/ に全秘密鍵あり。配備後は保管か削除を"
T_EXIT_SEC_TITLE="[セキュリティ注意]"
T_EXIT_SEC_LINE1="%s/staging/ には全ノードの秘密鍵（退避分含む）が保存されています。"
T_EXIT_SEC_LINE2="各ノードへの配布完了後はオフラインで厳重に保管するか削除し、Git 等へ残さないでください。"
