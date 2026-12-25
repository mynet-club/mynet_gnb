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

# gnb_form_config_step4.sh - OpenGNB Step 4: Configuration Review, Key Management & Output Generation
# Supports macOS (Bash 3.2+), Linux, *BSD, and Windows

FORM_CONFIG_STEP4_MSG=""
FORM_CONFIG_STEP4_MSG_TYPE="none"   # none | error | ok
FORM_CONFIG_STEP4_IS_DONE=0
FORM_CONFIG_STEP4_EVER_GENERATED=0
FORM_CONFIG_STEP4_KEYS_TOUCHED=0
FORM_CONFIG_STEP4_SHOW_HELP=0

# 动态底部按钮索引映射 (4按钮常态 / 5按钮扩容补齐态)
FORM_CONFIG_STEP4_TID_BACK=1
FORM_CONFIG_STEP4_TID_FILL=0
FORM_CONFIG_STEP4_TID_KEY=2
FORM_CONFIG_STEP4_TID_GEN=3
FORM_CONFIG_STEP4_TID_EXIT=4
FORM_CONFIG_STEP4_TID_MOUSE=5
FORM_CONFIG_STEP4_TID_LANG=6
FORM_CONFIG_STEP4_BOTTOM_MAX=4

# 配色定义
SCREEN_FG="\033[38;5;255m"
SCREEN_BG="\033[48;5;236m"
FORM_FG_NORMAL_COLOR="\033[38;5;255m"
FORM_BG_NORMAL_COLOR="\033[48;5;240m"
FIELD_FG_NORMAL_COLOR="\033[38;5;255m"
FIELD_BG_NORMAL_COLOR="\033[48;5;240m"
FIELD_FG_FOCUS_COLOR="\033[38;5;255m"
FIELD_BG_FOCUS_COLOR="\033[48;5;24m"
FIELD_FG_EDIT_COLOR="\033[38;5;255m"
FIELD_BG_EDIT_COLOR="\033[48;5;232m"
TILE_FG_NORMAL_COLOR="\033[38;5;229m"
TILE_BG_NORMAL_COLOR="\033[48;5;244m"
TILE_FG_FOCUS_COLOR="\033[38;5;255m"
TILE_BG_FOCUS_COLOR="\033[48;5;124m"

# 根据当前密钥扫描状态动态排布底部按钮与右上角系统按钮
form_config_step4_layout_tiles() {
    local key_btn_text="$T4_BTN_KEY_CREATE"
    if (( GNB_KEYS_HAS_ANY_FILE || GNB_KEYS_TOTAL > 0 )); then
        key_btn_text="$T4_BTN_KEY_REBUILD"
    fi

    local gen_btn_text="$T4_BTN_GEN"

    # 扩容/部分缺失场景 (目录已有部分密钥但仍不足规划节点数): 展示 5 按钮 (含 A 补齐密钥 + K 重建密钥)
    if (( GNB_KEYS_TOTAL > 0 && GNB_KEYS_MISSING > 0 )); then
        FORM_CONFIG_STEP4_TID_BACK=1
        FORM_CONFIG_STEP4_TID_FILL=2
        FORM_CONFIG_STEP4_TID_KEY=3
        FORM_CONFIG_STEP4_TID_GEN=4
        FORM_CONFIG_STEP4_TID_EXIT=5
        FORM_CONFIG_STEP4_TID_MOUSE=6
        FORM_CONFIG_STEP4_TID_LANG=7
        FORM_CONFIG_STEP4_BOTTOM_MAX=5
        TILE_COUNT=7

        TILE_X[1]=4;  TILE_Y[1]=22; TILE_W[1]=12; TILE_TEXT[1]="$T4_BTN_BACK";       TILE_ATTRIB[1]=$TUI_ATTRIB_RW
        TILE_X[2]=19; TILE_Y[2]=22; TILE_W[2]=12; TILE_TEXT[2]="$T4_BTN_KEY_FILL";   TILE_ATTRIB[2]=$TUI_ATTRIB_RW
        TILE_X[3]=34; TILE_Y[3]=22; TILE_W[3]=12; TILE_TEXT[3]="$key_btn_text";      TILE_ATTRIB[3]=$TUI_ATTRIB_RW
        TILE_X[4]=49; TILE_Y[4]=22; TILE_W[4]=12; TILE_TEXT[4]="$gen_btn_text";      TILE_ATTRIB[4]=$TUI_ATTRIB_RW
        TILE_X[5]=64; TILE_Y[5]=22; TILE_W[5]=12; TILE_TEXT[5]="$T4_BTN_EXIT";       TILE_ATTRIB[5]=$TUI_ATTRIB_RW
        TILE_X[6]=50; TILE_Y[6]=4;  TILE_W[6]=14; TILE_TEXT[6]="$T0_BTN_MOUSE";      TILE_ATTRIB[6]=$TUI_ATTRIB_RW
        TILE_X[7]=66; TILE_Y[7]=4;  TILE_W[7]=12; TILE_TEXT[7]="$T0_BTN_LANG";       TILE_ATTRIB[7]=$TUI_ATTRIB_RW
    else
        # 无密钥 / 密钥已齐 / 已生成完成: 展示 4 按钮
        FORM_CONFIG_STEP4_TID_BACK=1
        FORM_CONFIG_STEP4_TID_FILL=0
        FORM_CONFIG_STEP4_TID_KEY=2
        FORM_CONFIG_STEP4_TID_GEN=3
        FORM_CONFIG_STEP4_TID_EXIT=4
        FORM_CONFIG_STEP4_TID_MOUSE=5
        FORM_CONFIG_STEP4_TID_LANG=6
        FORM_CONFIG_STEP4_BOTTOM_MAX=4
        TILE_COUNT=6

        TILE_X[1]=7;  TILE_Y[1]=22; TILE_W[1]=12; TILE_TEXT[1]="$T4_BTN_BACK";       TILE_ATTRIB[1]=$TUI_ATTRIB_RW
        TILE_X[2]=25; TILE_Y[2]=22; TILE_W[2]=12; TILE_TEXT[2]="$key_btn_text";      TILE_ATTRIB[2]=$TUI_ATTRIB_RW
        TILE_X[3]=43; TILE_Y[3]=22; TILE_W[3]=12; TILE_TEXT[3]="$gen_btn_text";      TILE_ATTRIB[3]=$TUI_ATTRIB_RW
        TILE_X[4]=61; TILE_Y[4]=22; TILE_W[4]=12; TILE_TEXT[4]="$T4_BTN_EXIT";       TILE_ATTRIB[4]=$TUI_ATTRIB_RW
        TILE_X[5]=50; TILE_Y[5]=4;  TILE_W[5]=14; TILE_TEXT[5]="$T0_BTN_MOUSE";      TILE_ATTRIB[5]=$TUI_ATTRIB_RW
        TILE_X[6]=66; TILE_Y[6]=4;  TILE_W[6]=12; TILE_TEXT[6]="$T0_BTN_LANG";       TILE_ATTRIB[6]=$TUI_ATTRIB_RW
    fi

    local i
    for ((i=1; i<=TILE_COUNT; i++)); do
        TILE_FOCUSED[$i]=$TUI_FOCUS_NONE
    done
}

form_config_step4_init() {
    FIELD_COUNT=0
    FORM_CONFIG_STEP4_MSG=""
    FORM_CONFIG_STEP4_MSG_TYPE="none"
    FORM_CONFIG_STEP4_IS_DONE=0
    GNB_LAST_KEY_BACKUP=""

    # 进入 Step 4 立即检测 <CONF>/staging/keys/ 中的密钥情况
    gnb_scan_keys "$GNB_CONF_DIR" "${GNB_CFG_NODE_NUM:-3}"

    form_config_step4_layout_tiles

    # 按密钥状态设置合理的默认焦点
    if (( GNB_KEYS_TOTAL == 0 )); then
        tui_focus_tile "$FORM_CONFIG_STEP4_TID_KEY"
    elif (( GNB_KEYS_MISSING > 0 && FORM_CONFIG_STEP4_TID_FILL > 0 )); then
        tui_focus_tile "$FORM_CONFIG_STEP4_TID_FILL"
    else
        tui_focus_tile "$FORM_CONFIG_STEP4_TID_GEN"
    fi

    REFRESH_FLAG=1
}

form_config_step4_draw_dashboard() {
    rect_moveyx 5 4
    printf "\033[1;38;5;220m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_TITLE_REVIEW"

    # 1. 拓扑概要 (行 6)
    local nodes="${GNB_CFG_NODE_NUM:-3}"
    local subnet="${GNB_CFG_SUBNET:-10.1.0}"
    local mask="${GNB_CFG_MASK:-255.255.255.0}"
    rect_moveyx 6 4
    printf "\033[1m${FORM_FG_NORMAL_COLOR}${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_LBL_ROUTE_INFO"
    rect_moveyx 6 32
    if (( ${GNB_ROUTE_EDITED_BY_VI:-0} )); then
        printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}Nodes: %s | %s.x / %s \033[1;38;5;117m[vi]\033[0m" \
            "$nodes" "$subnet" "$mask"
    else
        printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}Nodes: %s | %s.x / %s\033[0m" \
            "$nodes" "$subnet" "$mask"
    fi

    # 2. 寻址服务概要 (行 7)
    local idx1="${GNB_CFG_IDX1:-}"
    local idx2="${GNB_CFG_IDX2:-}"
    rect_moveyx 7 4
    printf "\033[1m${FORM_FG_NORMAL_COLOR}${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_LBL_ADDR_INFO"
    rect_moveyx 7 32
    if [ -n "$idx1" ]; then
        if [ -n "$idx2" ]; then
            printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}%s (+backup)" "$idx1"
        else
            printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}Primary: %s" "$idx1"
        fi
        if (( ${GNB_ADDR_EDITED_BY_VI:-0} )); then
            printf " \033[1;38;5;117m[vi]\033[0m"
        else
            printf "\033[0m"
        fi
    elif (( ${GNB_ADDR_EDITED_BY_VI:-0} )); then
        printf "\033[1;38;5;117m${FORM_BG_NORMAL_COLOR}Custom [vi]\033[0m"
    else
        printf "\033[38;5;248m${FORM_BG_NORMAL_COLOR}Primary: (None)\033[0m"
    fi

    # 3. 节点参数概要 (行 8~9)
    local port="${GNB_CFG_LISTEN_BASE:-9001}"
    local mtu="${GNB_CFG_MTU:-1400}"
    local passcode="${GNB_CFG_PASSCODE:-}"
    local msock="${GNB_CFG_MULTI_SOCKET:-on}"
    local fwd="${GNB_CFG_UNIFIED_FWD:-auto}"
    local crypto="${GNB_CFG_CRYPTO:-xor}"
    local zip="${GNB_CFG_ZIP:-off}"

    rect_moveyx 8 4
    printf "\033[1m${FORM_FG_NORMAL_COLOR}${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_LBL_NODE_INFO"
    rect_moveyx 8 32
    printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}Port: %-5s MTU: %-4s Pass: \033[0m" \
        "$port" "$mtu"
    if [ -n "$passcode" ]; then
        printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$passcode"
    else
        printf "\033[1;38;5;214m${FORM_BG_NORMAL_COLOR}(default)\033[0m"
    fi

    rect_moveyx 9 32
    printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}MSock:%-3s Fwd:%-5s Crypto:%-4s Zip:%-5s\033[0m" \
        "$msock" "$fwd" "$crypto" "$zip"

    # 中间轻分隔线 (行 10)
    printf "${FORM_BG_NORMAL_COLOR}\033[38;5;246m"
    draw_line $((RECT0_Y + 10)) $((RECT0_X + 4)) $((RECT0_W - 8)) '─'

    # 4. 密钥目录与实时检测结果 (行 11~14，使用 <CONF> 占位符避免长路径破框)
    rect_moveyx 11 4
    printf "\033[1m${FORM_FG_NORMAL_COLOR}${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_LBL_KEYS_DIR"
    rect_moveyx 11 32
    printf "\033[38;5;151m${FORM_BG_NORMAL_COLOR}<CONF>/staging/keys/\033[0m"

    rect_moveyx 12 4
    printf "\033[1m${FORM_FG_NORMAL_COLOR}${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_LBL_KEYS_STATUS"
    rect_moveyx 12 32
    local stat_line=""
    local hint_line=""
    if (( GNB_KEYS_TOTAL == 0 )); then
        printf -v stat_line "$T4_KEY_STAT_NONE" "$nodes"
        printf "\033[1;38;5;214m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$stat_line"
        hint_line="$T4_KEY_HINT_NONE"
    elif (( GNB_KEYS_MISSING > 0 )); then
        printf -v stat_line "$T4_KEY_STAT_LESS" "$GNB_KEYS_TOTAL" "$GNB_KEYS_MATCHED" "$nodes" "$GNB_KEYS_MISSING"
        printf "\033[1;38;5;214m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$stat_line"
        hint_line="$T4_KEY_HINT_LESS"
    elif (( GNB_KEYS_TOTAL == nodes )); then
        printf -v stat_line "$T4_KEY_STAT_MATCH" "$GNB_KEYS_MATCHED" "$nodes"
        printf "\033[1;38;5;46m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$stat_line"
        hint_line="$T4_KEY_HINT_READY"
    else
        printf -v stat_line "$T4_KEY_STAT_MORE" "$GNB_KEYS_TOTAL" "$nodes" "$nodes"
        printf "\033[1;38;5;117m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$stat_line"
        hint_line="$T4_KEY_HINT_READY"
    fi

    # 行 13: 操作指引 (占满宽 4..76，适配三语文案不截断)
    rect_moveyx 13 4
    printf "${FORM_BG_NORMAL_COLOR}%-72s\033[0m" " "
    rect_moveyx 13 4
    printf "\033[38;5;229m${FORM_BG_NORMAL_COLOR}>> %s\033[0m" "$hint_line"

    # 行 14: 最近一次备份路径 (仅在重建备份后显示，使用 <CONF> 占位符防超宽)
    rect_moveyx 14 4
    printf "${FORM_BG_NORMAL_COLOR}%-72s\033[0m" " "
    if [ -n "$GNB_LAST_KEY_BACKUP" ]; then
        local bak_name="${GNB_LAST_KEY_BACKUP##*/}"
        rect_moveyx 14 4
        printf "\033[1m${FORM_FG_NORMAL_COLOR}${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_LBL_KEYS_BAK"
        rect_moveyx 14 32
        printf "\033[38;5;117m${FORM_BG_NORMAL_COLOR}<CONF>/staging/%s/\033[0m" "$bak_name"
    fi

    # 5. 生成结果指引 (行 16，生成后展示)
    rect_moveyx 16 4
    printf "${FORM_BG_NORMAL_COLOR}%-72s\033[0m" " "
    if (( FORM_CONFIG_STEP4_IS_DONE )); then
        local max_id=$(( 1000 + nodes ))
        local out_line=""
        printf -v out_line "$T4_OUTPUT_NODES" "$max_id"
        rect_moveyx 16 4
        printf "\033[1;38;5;46m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$out_line"
    fi

    # 6. 密钥安全保管常驻提醒 (行 17，存在任意密钥文件时醒目展示)
    rect_moveyx 17 4
    printf "${FORM_BG_NORMAL_COLOR}%-72s\033[0m" " "
    if (( GNB_KEYS_HAS_ANY_FILE || GNB_KEYS_TOTAL > 0 )); then
        rect_moveyx 17 4
        printf "\033[1;38;5;214m${FORM_BG_NORMAL_COLOR}%s\033[0m" "$T4_SEC_WARN_TUI"
    fi

    # 第 4 行左侧版本号；第 19 行动态上下文提示；第 20 行常驻操作提示
    draw_version
    form_config_step4_draw_info
    draw_nav_hint

    # 第 21 行: 白色横线
    printf "${FORM_BG_NORMAL_COLOR}\033[38;5;255m"
    draw_line $((RECT0_Y + 21)) $((RECT0_X + 2)) $((RECT0_W - 4)) '▔'
}

form_config_step4_draw_info() {
    rect_moveyx 19 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "
    rect_moveyx 19 4
    if [ -n "$FORM_CONFIG_STEP4_MSG" ]; then
        if [[ "$FORM_CONFIG_STEP4_MSG_TYPE" == "ok" ]]; then
            printf "\033[1;38;5;255m\033[48;5;29m [OK] %s \033[0m" "$FORM_CONFIG_STEP4_MSG"
        else
            printf "\033[1;38;5;255m\033[48;5;124m [!] %s \033[0m" "$FORM_CONFIG_STEP4_MSG"
        fi
        return 0
    fi

    if (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_BACK )); then
        printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T4_INFO_BACK"
    elif (( FORM_CONFIG_STEP4_TID_FILL > 0 && TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_FILL )); then
        printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T4_INFO_KEY_FILL"
    elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_KEY )); then
        if (( GNB_KEYS_HAS_ANY_FILE || GNB_KEYS_TOTAL > 0 )); then
            printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T4_INFO_KEY_REBUILD"
        else
            printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T4_INFO_KEY_CREATE"
        fi
    elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_GEN )); then
        printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T4_INFO_GEN"
    elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_EXIT )); then
        printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T4_INFO_EXIT"
    elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_MOUSE )); then
        printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T0_INFO_MOUSE"
    elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_LANG )); then
        printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T0_INFO_LANG"
    fi
}

form_config_step4_draw() {
    # 1. 全屏背景
    printf "$SCREEN_FG$SCREEN_BG"
    printf "\033[2J"
    printf "$SCREEN_FG$SCREEN_BG"

    # 2. 居中坐标计算
    RECT0_W=80
    RECT0_H=24
    RECT0_X=$(( (COLUMNS - RECT0_W) / 2 + 1 ))
    if (( RECT0_X % 2 == 0 )); then
        RECT0_X=$(( RECT0_X - 1 ))
    fi
    if (( RECT0_X < 1 )); then
        RECT0_X=1
    fi

    RECT0_Y=$(( (LINES - RECT0_H) / 2 + 1 ))
    if (( RECT0_Y < 1 )); then
        RECT0_Y=1
    fi

    # 3. 统一顶栏
    draw_header "$T4_STEP_HEADER"

    # 4. 填充整块工作区
    printf "$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR"
    fill_rect $((RECT0_Y + 4)) $RECT0_X $RECT0_W $((RECT0_H - 4)) ' '

    # 5. 按当前状态同步按钮排布 (保留现有焦点有效性)
    local cur_focus=$TILE_FOCUS_ID
    form_config_step4_layout_tiles
    if (( cur_focus >= 1 && cur_focus <= TILE_COUNT )); then
        tui_focus_tile "$cur_focus"
    else
        tui_focus_tile "$FORM_CONFIG_STEP4_TID_GEN"
    fi

    # 6. 绘制总览与密钥看板
    form_config_step4_draw_dashboard

    # 7. 底部微标行清空
    rect_moveyx 23 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "

    refresh_ui
    printf "\033[0m"
}

form_config_step4_clear_msg() {
    FORM_CONFIG_STEP4_MSG=""
    FORM_CONFIG_STEP4_MSG_TYPE="none"
}

form_config_step4_switch_focus() {
    form_config_step4_clear_msg

    local next_id=$(( TILE_FOCUS_ID + 1 ))
    if (( next_id > TILE_COUNT )); then
        next_id=1
    fi
    tui_focus_tile "$next_id"
}

# 逐节点实时进度回调 (由 gnb_node_generator.sh 触发，纯内建 printf 仅局部刷新第 19 行，零额外 fork)
form_config_step4_on_progress() {
    local stage="$1"
    local cur="$2"
    local total="$3"
    local nodeid="$4"
    local msg=""
    if [[ "$stage" == "key" ]]; then
        printf -v msg "$T4_PROG_KEY" "$nodeid" "$cur" "$total"
    else
        printf -v msg "$T4_PROG_NODE" "$nodeid" "$cur" "$total"
    fi
    rect_moveyx 19 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "
    rect_moveyx 19 4
    printf "\033[1;38;5;232m\033[48;5;220m [*] %s \033[0m" "$msg"
}

# 创建或备份重建全部密钥 (不覆盖原有 keys，自动备份至 <CONF>/staging/keys_YYYYMMDD_HHMMSS)
form_config_step4_handle_create_keys() {
    local nodes="${GNB_CFG_NODE_NUM:-3}"
    GNB_PROGRESS_CB="form_config_step4_on_progress"
    gnb_backup_and_recreate_keys "$GNB_CONF_DIR" "$nodes"
    local rc=$?
    GNB_PROGRESS_CB=""
    if (( rc == 2 )); then
        FORM_CONFIG_STEP4_MSG_TYPE="error"
        FORM_CONFIG_STEP4_MSG="$T4_ERR_NO_CRYPTO"
        form_config_step4_draw_info
        return 1
    elif (( rc != 0 )); then
        FORM_CONFIG_STEP4_MSG_TYPE="error"
        FORM_CONFIG_STEP4_MSG="$T4_ERR_KEY_FAIL"
        form_config_step4_draw_info
        return 1
    fi

    FORM_CONFIG_STEP4_IS_DONE=0
    FORM_CONFIG_STEP4_KEYS_TOUCHED=1
    FORM_CONFIG_STEP4_MSG_TYPE="ok"
    if [ -n "$GNB_LAST_KEY_BACKUP" ]; then
        local bak_short="<CONF>/staging/${GNB_LAST_KEY_BACKUP##*/}"
        printf -v FORM_CONFIG_STEP4_MSG "$T4_MSG_KEY_REBUILT" "$bak_short" "$nodes"
    else
        printf -v FORM_CONFIG_STEP4_MSG "$T4_MSG_KEY_CREATED" "$nodes"
    fi

    form_config_step4_layout_tiles
    tui_focus_tile "$FORM_CONFIG_STEP4_TID_GEN"
    form_config_step4_draw
    return 0
}

# 扩容补齐缺失密钥 (保留原密钥完全不动)
form_config_step4_handle_fill_keys() {
    if (( FORM_CONFIG_STEP4_TID_FILL == 0 )); then
        return 1
    fi

    local nodes="${GNB_CFG_NODE_NUM:-3}"
    GNB_PROGRESS_CB="form_config_step4_on_progress"
    gnb_create_keys_missing "$GNB_CONF_DIR" "$nodes"
    local rc=$?
    GNB_PROGRESS_CB=""
    if (( rc == 2 )); then
        FORM_CONFIG_STEP4_MSG_TYPE="error"
        FORM_CONFIG_STEP4_MSG="$T4_ERR_NO_CRYPTO"
        form_config_step4_draw_info
        return 1
    elif (( rc != 0 )); then
        FORM_CONFIG_STEP4_MSG_TYPE="error"
        FORM_CONFIG_STEP4_MSG="$T4_ERR_KEY_FAIL"
        form_config_step4_draw_info
        return 1
    fi

    FORM_CONFIG_STEP4_IS_DONE=0
    FORM_CONFIG_STEP4_KEYS_TOUCHED=1
    FORM_CONFIG_STEP4_MSG_TYPE="ok"
    printf -v FORM_CONFIG_STEP4_MSG "$T4_MSG_KEY_FILLED" "$GNB_KEYS_CREATED_COUNT"

    form_config_step4_layout_tiles
    tui_focus_tile "$FORM_CONFIG_STEP4_TID_GEN"
    form_config_step4_draw
    return 0
}

# 生成各节点配置: 先重扫密钥目录，若无密钥或数量不足则提示并拒绝生成
form_config_step4_handle_generate() {
    local nodes="${GNB_CFG_NODE_NUM:-3}"
    gnb_scan_keys "$GNB_CONF_DIR" "$nodes"

    if (( GNB_KEYS_MISSING > 0 )); then
        FORM_CONFIG_STEP4_MSG_TYPE="error"
        if (( GNB_KEYS_TOTAL == 0 )); then
            printf -v FORM_CONFIG_STEP4_MSG "$T4_ERR_NO_KEYS" "$nodes"
        else
            printf -v FORM_CONFIG_STEP4_MSG "$T4_ERR_LESS_KEYS" "$GNB_KEYS_MATCHED" "$nodes" "$GNB_KEYS_MISSING"
        fi
        form_config_step4_layout_tiles
        if (( GNB_KEYS_TOTAL == 0 )); then
            tui_focus_tile "$FORM_CONFIG_STEP4_TID_KEY"
        elif (( FORM_CONFIG_STEP4_TID_FILL > 0 )); then
            tui_focus_tile "$FORM_CONFIG_STEP4_TID_FILL"
        else
            tui_focus_tile "$FORM_CONFIG_STEP4_TID_KEY"
        fi
        form_config_step4_draw
        return 1
    fi

    # 密钥齐备: 复用 <CONF>/staging/keys/ 生成各节点目录与 OpenGNB_DEPLOY.md (purge_old=0，不破坏现有密钥)
    GNB_PROGRESS_CB="form_config_step4_on_progress"
    gnb_generate_all 0 "$GNB_CONF_DIR"
    GNB_PROGRESS_CB=""

    FORM_CONFIG_STEP4_IS_DONE=1
    FORM_CONFIG_STEP4_EVER_GENERATED=1
    FORM_CONFIG_STEP4_MSG="$T4_SUCCESS_MSG"
    FORM_CONFIG_STEP4_MSG_TYPE="ok"
    form_config_step4_layout_tiles
    tui_focus_tile "$FORM_CONFIG_STEP4_TID_EXIT"
    form_config_step4_draw
    return 0
}

form_config_step4_exec_tile() {
    local tid="$1"
    if (( tid == FORM_CONFIG_STEP4_TID_MOUSE )); then
        toggle_mouse
        TILE_TEXT[$FORM_CONFIG_STEP4_TID_MOUSE]="$T0_BTN_MOUSE"
        REFRESH_UI_FLAG=1
        return 1
    fi
    if (( tid == FORM_CONFIG_STEP4_TID_LANG )); then
        toggle_language
        REFRESH_FLAG=1
        return 1
    fi
    if (( tid == FORM_CONFIG_STEP4_TID_BACK )); then
        return 2 # 允许随时返回 Step 3 调整配置
    fi
    if (( FORM_CONFIG_STEP4_TID_FILL > 0 && tid == FORM_CONFIG_STEP4_TID_FILL )); then
        form_config_step4_handle_fill_keys
        return 1
    fi
    if (( tid == FORM_CONFIG_STEP4_TID_KEY )); then
        form_config_step4_handle_create_keys
        return 1
    fi
    if (( tid == FORM_CONFIG_STEP4_TID_GEN )); then
        form_config_step4_handle_generate
        return 1
    fi
    if (( tid == FORM_CONFIG_STEP4_TID_EXIT )); then
        gnb_config_exit
    fi
    return 1
}

form_config_step4_key_action() {
    local key="$KEY"
    case "$key" in
        TAB)
            form_config_step4_switch_focus
            REFRESH_UI_FLAG=1
            ;;
        UP)
            if (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID <= FORM_CONFIG_STEP4_BOTTOM_MAX )); then
                form_config_step4_clear_msg
                tui_focus_tile "$FORM_CONFIG_STEP4_TID_MOUSE"
                REFRESH_UI_FLAG=1
            fi
            ;;
        DOWN)
            if (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_MOUSE || TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_LANG )); then
                form_config_step4_clear_msg
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        LEFT)
            if (( TILE_FOCUS_ID > 1 && TILE_FOCUS_ID <= FORM_CONFIG_STEP4_BOTTOM_MAX )); then
                form_config_step4_clear_msg
                tui_focus_tile $(( TILE_FOCUS_ID - 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_LANG )); then
                form_config_step4_clear_msg
                tui_focus_tile "$FORM_CONFIG_STEP4_TID_MOUSE"
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 0 )); then
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        RIGHT)
            if (( TILE_FOCUS_ID == 0 )); then
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID < FORM_CONFIG_STEP4_BOTTOM_MAX )); then
                form_config_step4_clear_msg
                tui_focus_tile $(( TILE_FOCUS_ID + 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == FORM_CONFIG_STEP4_TID_MOUSE )); then
                form_config_step4_clear_msg
                tui_focus_tile "$FORM_CONFIG_STEP4_TID_LANG"
                REFRESH_UI_FLAG=1
            fi
            ;;
        ENTER)
            form_config_step4_exec_tile "$TILE_FOCUS_ID"
            return $?
            ;;
        b|B)
            return 2 # 快捷键 B: 上一步 -> Step 3
            ;;
        a|A)
            if (( FORM_CONFIG_STEP4_TID_FILL > 0 )); then
                form_config_step4_handle_fill_keys
            fi
            ;;
        k|K)
            form_config_step4_handle_create_keys
            ;;
        g|G)
            form_config_step4_handle_generate
            ;;
        m|M)
            toggle_mouse
            TILE_TEXT[$FORM_CONFIG_STEP4_TID_MOUSE]="$T0_BTN_MOUSE"
            REFRESH_UI_FLAG=1
            ;;
        l|L)
            toggle_language
            REFRESH_FLAG=1
            ;;
        q|Q)
            gnb_config_exit
            ;;
    esac
    return 1
}

form_config_step4_mouse_action() {
    if [[ "$MOUSE_STATE" == "M" && "$MOUSE_BTN" == "0" ]]; then
        local clicked_btn=0
        local i
        for ((i=1; i<=TILE_COUNT; i++)); do
            local bx=$((RECT0_X + TILE_X[i]))
            local by=$((RECT0_Y + TILE_Y[i]))
            local bw=${TILE_W[i]}
            if (( MOUSE_Y == by && MOUSE_X >= bx && MOUSE_X < bx + bw )); then
                clicked_btn=$i
                break
            fi
        done

        if (( clicked_btn > 0 )); then
            form_config_step4_exec_tile "$clicked_btn"
            return $?
        fi
    fi
    return 1
}

form_config_step4_loop() {
    while true; do
        if (( RESIZE_FLAG )); then
            get_term_size
            form_config_step4_draw
            RESIZE_FLAG=0
        fi

        if (( REFRESH_FLAG )); then
            form_config_step4_draw
            REFRESH_FLAG=0
        fi

        if ! read_stdin; then
            continue
        fi

        if [[ "$EVENT_TYPE" == "key" ]]; then
            handle_key_event
            local ret=$?
            if (( ret )); then
                form_config_step4_key_action
                ret=$?
                if (( ret == 0 )); then
                    return 0
                elif (( ret == 2 )); then
                    return 2 # 上一步 -> Step 3
                fi
            else
                if [ -n "$FORM_CONFIG_STEP4_MSG" ] && ! (( FORM_CONFIG_STEP4_IS_DONE )); then
                    form_config_step4_clear_msg
                    form_config_step4_draw_info
                fi
            fi
        fi

        if [[ "$EVENT_TYPE" == "mouse" ]]; then
            handle_mouse_event
            form_config_step4_mouse_action
            local ret=$?
            if (( ret == 0 )); then
                return 0
            elif (( ret == 2 )); then
                return 2 # 上一步 -> Step 3
            fi
        fi

        if (( REFRESH_UI_FLAG )); then
            form_config_step4_draw_info
            refresh_ui
        fi
    done
}
