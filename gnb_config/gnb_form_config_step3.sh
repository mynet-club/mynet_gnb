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

# gnb_form_config_step3.sh - OpenGNB Step 3: Node Parameter Configuration (node.conf)
# Supports macOS (Bash 3.2+), Linux, *BSD, and Windows

GNB_CFG_LISTEN_BASE="${GNB_CFG_LISTEN_BASE:-9001}"
GNB_CFG_MTU="${GNB_CFG_MTU:-1400}"
GNB_CFG_PASSCODE="${GNB_CFG_PASSCODE:-}"
GNB_CFG_MULTI_SOCKET="${GNB_CFG_MULTI_SOCKET:-on}"
GNB_CFG_UNIFIED_FWD="${GNB_CFG_UNIFIED_FWD:-auto}"
GNB_CFG_CRYPTO="${GNB_CFG_CRYPTO:-xor}"
GNB_CFG_ZIP="${GNB_CFG_ZIP:-off}"

FORM_CONFIG_STEP3_MSG=""
FORM_CONFIG_STEP3_SHOW_HELP=0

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

form_config_step3_format_toggle() {
    local val="$1"
    local len=${#val}
    local inner_w=10
    local pad_l=$(( (inner_w - len) / 2 ))
    local pad_r=$(( inner_w - len - pad_l ))
    local ls rs
    printf -v ls "%*s" "$pad_l" ""
    printf -v rs "%*s" "$pad_r" ""
    printf "[%s%s%s]" "$ls" "$val" "$rs"
}

form_config_step3_init() {
    FIELD_COUNT=3

    # 1. 起始监听端口
    FIELD_X[1]=44
    FIELD_Y[1]=5
    FIELD_W[1]=12
    FIELD_MAX[1]=5
    FIELD_TEXT[1]="$GNB_CFG_LISTEN_BASE"
    FIELD_ATTRIB[1]=$TUI_ATTRIB_RW
    FIELD_FOCUSED[1]=$TUI_FOCUS_NONE

    # 2. MTU
    FIELD_X[2]=44
    FIELD_Y[2]=7
    FIELD_W[2]=12
    FIELD_MAX[2]=5
    FIELD_TEXT[2]="$GNB_CFG_MTU"
    FIELD_ATTRIB[2]=$TUI_ATTRIB_RW
    FIELD_FOCUSED[2]=$TUI_FOCUS_NONE

    # 3. 通信口令 (Passcode，默认留空以提醒用户填写；留空则使用 OpenGNB 系统默认)
    FIELD_X[3]=44
    FIELD_Y[3]=9
    FIELD_W[3]=14
    FIELD_MAX[3]=10
    FIELD_TEXT[3]="$GNB_CFG_PASSCODE"
    FIELD_ATTRIB[3]=$TUI_ATTRIB_RW
    FIELD_FOCUSED[3]=$TUI_FOCUS_NONE

    # TILE 组件: 4个配置切换项 + 3个底部按钮 + 2个右上角系统贴片 (鼠标 / 语言)
    TILE_COUNT=9

    # TILE 1: Multi-Socket 开关
    TILE_X[1]=44
    TILE_Y[1]=11
    TILE_W[1]=12
    TILE_TEXT[1]="$(form_config_step3_format_toggle "$GNB_CFG_MULTI_SOCKET")"
    TILE_ATTRIB[1]=$TUI_ATTRIB_RW
    TILE_FOCUSED[1]=$TUI_FOCUS_NONE

    # TILE 2: Unified-Forwarding 循环
    TILE_X[2]=44
    TILE_Y[2]=13
    TILE_W[2]=12
    TILE_TEXT[2]="$(form_config_step3_format_toggle "$GNB_CFG_UNIFIED_FWD")"
    TILE_ATTRIB[2]=$TUI_ATTRIB_RW
    TILE_FOCUSED[2]=$TUI_FOCUS_NONE

    # TILE 3: Crypto 循环
    TILE_X[3]=44
    TILE_Y[3]=15
    TILE_W[3]=12
    TILE_TEXT[3]="$(form_config_step3_format_toggle "$GNB_CFG_CRYPTO")"
    TILE_ATTRIB[3]=$TUI_ATTRIB_RW
    TILE_FOCUSED[3]=$TUI_FOCUS_NONE

    # TILE 4: Zip 循环
    TILE_X[4]=44
    TILE_Y[4]=17
    TILE_W[4]=12
    TILE_TEXT[4]="$(form_config_step3_format_toggle "$GNB_CFG_ZIP")"
    TILE_ATTRIB[4]=$TUI_ATTRIB_RW
    TILE_FOCUSED[4]=$TUI_FOCUS_NONE

    # 底部 3 个功能贴片 (TILE 5 ~ 7)
    TILE_X[5]=14
    TILE_Y[5]=22
    TILE_W[5]=12
    TILE_TEXT[5]="$T3_BTN_BACK"
    TILE_ATTRIB[5]=$TUI_ATTRIB_RW
    TILE_FOCUSED[5]=$TUI_FOCUS_NONE

    TILE_X[6]=34
    TILE_Y[6]=22
    TILE_W[6]=12
    TILE_TEXT[6]="$T3_BTN_NEXT"
    TILE_ATTRIB[6]=$TUI_ATTRIB_RW
    TILE_FOCUSED[6]=$TUI_FOCUS_NONE

    TILE_X[7]=54
    TILE_Y[7]=22
    TILE_W[7]=12
    TILE_TEXT[7]="$T3_BTN_EXIT"
    TILE_ATTRIB[7]=$TUI_ATTRIB_RW
    TILE_FOCUSED[7]=$TUI_FOCUS_NONE

    # Header 下右上角系统贴片: [ M 鼠标 ] (TILE 8) 与 [ L 语言 ] (TILE 9)
    TILE_X[8]=50
    TILE_Y[8]=4
    TILE_W[8]=14
    TILE_TEXT[8]="$T0_BTN_MOUSE"
    TILE_ATTRIB[8]=$TUI_ATTRIB_RW
    TILE_FOCUSED[8]=$TUI_FOCUS_NONE

    TILE_X[9]=66
    TILE_Y[9]=4
    TILE_W[9]=12
    TILE_TEXT[9]="$T0_BTN_LANG"
    TILE_ATTRIB[9]=$TUI_ATTRIB_RW
    TILE_FOCUSED[9]=$TUI_FOCUS_NONE

    tui_focus_field 1

    FORM_CONFIG_STEP3_MSG=""
    REFRESH_FLAG=1
}

form_config_step3_draw_labels() {
    rect_moveyx 5 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_PORT"

    rect_moveyx 7 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_MTU"

    rect_moveyx 9 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_PASSCODE"

    rect_moveyx 11 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_MULTI_SOCK"

    rect_moveyx 13 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_UNIFIED_FWD"

    rect_moveyx 15 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_CRYPTO"

    rect_moveyx 17 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%-32s\033[0m" "$T3_LBL_ZIP"

    # 第 4 行左侧版本号；第 19 行动态上下文提示；第 20 行常驻操作提示
    draw_version
    form_config_step3_draw_info
    draw_nav_hint

    # 第 21 行: 白色横线
    printf "$FORM_BG_NORMAL_COLOR\033[38;5;255m"
    draw_line $((RECT0_Y + 21)) $((RECT0_X + 2)) $((RECT0_W - 4)) '▔'
}

form_config_step3_draw_info() {
    rect_moveyx 19 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "
    rect_moveyx 19 4
    if [ -n "$FORM_CONFIG_STEP3_MSG" ]; then
        printf "\033[1;38;5;255m\033[48;5;124m [!] %s \033[0m" "$FORM_CONFIG_STEP3_MSG"
    elif (( FIELD_FOCUS_ID > 0 )); then
        case "$FIELD_FOCUS_ID" in
            1) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_PORT" ;;
            2) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_MTU" ;;
            3) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_PASSCODE" ;;
        esac
    else
        case "$TILE_FOCUS_ID" in
            1) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_MULTI_SOCK" ;;
            2) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_UNIFIED_FWD" ;;
            3) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_CRYPTO" ;;
            4) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T3_INFO_ZIP" ;;
            5) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T3_INFO_BACK" ;;
            6) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T3_INFO_NEXT" ;;
            7) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T3_INFO_EXIT" ;;
            8) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T0_INFO_MOUSE" ;;
            9) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T0_INFO_LANG" ;;
        esac
    fi
}

form_config_step3_draw() {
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
    draw_header "$T3_STEP_HEADER"

    # 4. 填充整块工作区
    printf "$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR"
    fill_rect $((RECT0_Y + 4)) $RECT0_X $RECT0_W $((RECT0_H - 4)) ' '

    # 5. 绘制标签与提示
    form_config_step3_draw_labels

    # 6. 刷新各贴片文本
    TILE_TEXT[1]="$(form_config_step3_format_toggle "$GNB_CFG_MULTI_SOCKET")"
    TILE_TEXT[2]="$(form_config_step3_format_toggle "$GNB_CFG_UNIFIED_FWD")"
    TILE_TEXT[3]="$(form_config_step3_format_toggle "$GNB_CFG_CRYPTO")"
    TILE_TEXT[4]="$(form_config_step3_format_toggle "$GNB_CFG_ZIP")"

    TILE_TEXT[5]="$T3_BTN_BACK"
    TILE_TEXT[6]="$T3_BTN_NEXT"
    TILE_TEXT[7]="$T3_BTN_EXIT"
    TILE_TEXT[8]="$T0_BTN_MOUSE"
    TILE_TEXT[9]="$T0_BTN_LANG"

    # 7. 底部微标行清空
    rect_moveyx 23 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "

    refresh_ui
    printf "\033[0m"
}

form_config_step3_toggle_tile() {
    local t_id="$1"
    case "$t_id" in
        1)
            if [[ "$GNB_CFG_MULTI_SOCKET" == "on" ]]; then
                GNB_CFG_MULTI_SOCKET="off"
            else
                GNB_CFG_MULTI_SOCKET="on"
            fi
            TILE_TEXT[1]="$(form_config_step3_format_toggle "$GNB_CFG_MULTI_SOCKET")"
            ;;
        2)
            case "$GNB_CFG_UNIFIED_FWD" in
                auto)  GNB_CFG_UNIFIED_FWD="off" ;;
                off)   GNB_CFG_UNIFIED_FWD="force" ;;
                force) GNB_CFG_UNIFIED_FWD="auto" ;;
                *)     GNB_CFG_UNIFIED_FWD="auto" ;;
            esac
            TILE_TEXT[2]="$(form_config_step3_format_toggle "$GNB_CFG_UNIFIED_FWD")"
            ;;
        3)
            case "$GNB_CFG_CRYPTO" in
                xor)  GNB_CFG_CRYPTO="arc4" ;;
                arc4) GNB_CFG_CRYPTO="none" ;;
                none) GNB_CFG_CRYPTO="xor" ;;
                *)    GNB_CFG_CRYPTO="xor" ;;
            esac
            TILE_TEXT[3]="$(form_config_step3_format_toggle "$GNB_CFG_CRYPTO")"
            ;;
        4)
            case "$GNB_CFG_ZIP" in
                off)   GNB_CFG_ZIP="auto" ;;
                auto)  GNB_CFG_ZIP="force" ;;
                force) GNB_CFG_ZIP="off" ;;
                *)     GNB_CFG_ZIP="off" ;;
            esac
            TILE_TEXT[4]="$(form_config_step3_format_toggle "$GNB_CFG_ZIP")"
            ;;
    esac
    draw_tile "$t_id"
    form_config_step3_draw_info
}

form_config_step3_switch_focus() {
    FORM_CONFIG_STEP3_MSG=""

    # 循环顺序: Field 1 -> 2 -> Tile 1..4(中部选项) -> Tile 5..8(底部贴片从左到右) -> Tile 9(右上角语言) -> Field 1
    if (( FIELD_FOCUS_ID > 0 )); then
        if (( FIELD_FOCUS_ID < FIELD_COUNT )); then
            tui_focus_field $(( FIELD_FOCUS_ID + 1 ))
            return
        else
            tui_focus_tile 1
            return
        fi
    fi

    if (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID < TILE_COUNT )); then
        tui_focus_tile $(( TILE_FOCUS_ID + 1 ))
    else
        tui_focus_field 1
    fi
}

form_config_step3_handle_next() {
    FORM_CONFIG_STEP3_MSG=""

    local port="${FIELD_TEXT[1]}"
    local mtu="${FIELD_TEXT[2]}"
    local passcode="${FIELD_TEXT[3]}"

    port="$(echo "$port" | tr -d ' ')"
    mtu="$(echo "$mtu" | tr -d ' ')"
    passcode="$(echo "$passcode" | tr -d ' \t')"

    if ! [[ "$port" =~ ^[0-9]+$ ]] || (( port < 1024 || port > 65535 )); then
        FORM_CONFIG_STEP3_MSG="$T3_ERR_PORT"
        form_config_step3_draw_info
        return 1
    fi

    if ! [[ "$mtu" =~ ^[0-9]+$ ]] || (( mtu < 576 || mtu > 1500 )); then
        FORM_CONFIG_STEP3_MSG="$T3_ERR_MTU"
        form_config_step3_draw_info
        return 1
    fi

    if [ -n "$passcode" ] && ! [[ "$passcode" =~ ^(0[xX])?[0-9a-fA-F]{1,8}$ ]]; then
        FORM_CONFIG_STEP3_MSG="$T3_ERR_PASSCODE"
        form_config_step3_draw_info
        return 1
    fi

    GNB_CFG_LISTEN_BASE="$port"
    GNB_CFG_MTU="$mtu"
    GNB_CFG_PASSCODE="$passcode"

    return 0 # 校验通过，推进至 Step 4 (仅暂存内存，不提前写盘)
}

form_config_step3_key_action() {
    local key="$KEY"
    case "$key" in
        TAB)
            form_config_step3_switch_focus
            REFRESH_UI_FLAG=1
            ;;
        UP)
            if (( FIELD_FOCUS_ID > 1 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_field $(( FIELD_FOCUS_ID - 1 ))
                REFRESH_UI_FLAG=1
            elif (( FIELD_FOCUS_ID == 1 )); then
                # 从中部第 1 项按 UP: 跨入 Header 下右上角系统贴片 [M 鼠标] (TILE 8)
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile 8
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 1 )); then
                # 从中部第1个TILE上移到第2个FIELD
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_field "$FIELD_COUNT"
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 2 && TILE_FOCUS_ID <= 4 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile $(( TILE_FOCUS_ID - 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 5 && TILE_FOCUS_ID <= 7 )); then
                # 从底部任意贴片按 UP: 回到屏幕中部最后一个 UI (TILE 4)
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile 4
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 8 || TILE_FOCUS_ID == 9 )); then
                : # 顶部右上角边界阻尼
            else
                tui_focus_field 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        DOWN)
            if (( TILE_FOCUS_ID == 8 || TILE_FOCUS_ID == 9 )); then
                # 从右上角系统贴片按 DOWN: 回到中部第 1 项 (FIELD 1)
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_field 1
                REFRESH_UI_FLAG=1
            elif (( FIELD_FOCUS_ID > 0 && FIELD_FOCUS_ID < FIELD_COUNT )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_field $(( FIELD_FOCUS_ID + 1 ))
                REFRESH_UI_FLAG=1
            elif (( FIELD_FOCUS_ID == FIELD_COUNT )); then
                # 从最后一个FIELD下移到中部第1个TILE
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID < 4 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile $(( TILE_FOCUS_ID + 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 4 )); then
                # 从屏幕中部最后一个 UI (TILE 4) 按 DOWN: 切换到屏幕底部第一个 UI (TILE 5)
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile 5
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 5 && TILE_FOCUS_ID <= 7 )); then
                : # 底部边界阻尼
            else
                tui_focus_field 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        LEFT)
            if (( TILE_FOCUS_ID > 5 && TILE_FOCUS_ID <= 7 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile $(( TILE_FOCUS_ID - 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 9 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile 8
                REFRESH_UI_FLAG=1
            fi
            ;;
        RIGHT)
            if (( TILE_FOCUS_ID >= 5 && TILE_FOCUS_ID < 7 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile $(( TILE_FOCUS_ID + 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 8 )); then
                FORM_CONFIG_STEP3_MSG=""
                tui_focus_tile 9
                REFRESH_UI_FLAG=1
            fi
            ;;
        " ")
            # 空格键: 如果焦点落在配置切换项 (TILE 1~4) 上，切换取值
            if (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID <= 4 )); then
                form_config_step3_toggle_tile "$TILE_FOCUS_ID"
            fi
            ;;
        ENTER)
            case "$TILE_FOCUS_ID" in
                1|2|3|4)
                    form_config_step3_toggle_tile "$TILE_FOCUS_ID"
                    ;;
                5) return 2 ;; # 返回 Step 2
                6)
                    form_config_step3_handle_next
                    local ret=$?
                    if (( ret == 0 )); then
                        return 0 # 前进至 Step 4
                    fi
                    ;;
                7) tui_leave; exit 0 ;;
                8)
                    toggle_mouse
                    TILE_TEXT[8]="$T0_BTN_MOUSE"
                    REFRESH_UI_FLAG=1
                    ;;
                9)
                    toggle_language
                    REFRESH_FLAG=1
                    ;;
            esac
            ;;
        b|B)
            if ! tui_is_field_editing; then
                return 2 # 快捷键 B: 上一步
            fi
            ;;
        n|N)
            if ! tui_is_field_editing; then
                form_config_step3_handle_next
                local ret=$?
                if (( ret == 0 )); then
                    return 0 # 快捷键 N: 下一步
                fi
            fi
            ;;
        m|M)
            if ! tui_is_field_editing; then
                toggle_mouse
                TILE_TEXT[8]="$T0_BTN_MOUSE"
                REFRESH_UI_FLAG=1
            fi
            ;;
        l|L)
            if ! tui_is_field_editing; then
                toggle_language
                REFRESH_FLAG=1
            fi
            ;;
        q|Q)
            if ! tui_is_field_editing; then
                tui_leave; exit 0
            fi
            ;;
    esac
    return 1
}

form_config_step3_mouse_action() {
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

        case "$clicked_btn" in
            1|2|3|4)
                tui_focus_tile "$clicked_btn"
                form_config_step3_toggle_tile "$clicked_btn"
                ;;
            5) return 2 ;; # 返回 Step 2
            6)
                form_config_step3_handle_next
                local ret=$?
                if (( ret == 0 )); then
                    return 0 # 下一步 -> Step 4
                fi
                ;;
            7) tui_leave; exit 0 ;;
            8)
                toggle_mouse
                TILE_TEXT[8]="$T0_BTN_MOUSE"
                REFRESH_UI_FLAG=1
                ;;
            9)
                toggle_language
                REFRESH_FLAG=1
                ;;
        esac
    fi
    return 1
}

form_config_step3_loop() {
    while true; do
        if (( RESIZE_FLAG )); then
            get_term_size
            form_config_step3_draw
            RESIZE_FLAG=0
        fi

        if (( REFRESH_FLAG )); then
            form_config_step3_draw
            REFRESH_FLAG=0
        fi

        if ! read_stdin; then
            continue
        fi

        if [[ "$EVENT_TYPE" == "key" ]]; then
            handle_key_event
            local ret=$?
            if (( ret )); then
                form_config_step3_key_action
                ret=$?
                if (( ret == 0 )); then
                    return 0 # 下一步 -> Form 4
                elif (( ret == 2 )); then
                    return 2 # 上一步 -> Form 2
                fi
            else
                if [ -n "$FORM_CONFIG_STEP3_MSG" ]; then
                    FORM_CONFIG_STEP3_MSG=""
                    form_config_step3_draw_info
                fi
            fi
        fi

        if [[ "$EVENT_TYPE" == "mouse" ]]; then
            handle_mouse_event
            form_config_step3_mouse_action
            local ret=$?
            if (( ret == 0 )); then
                return 0 # 下一步 -> Form 4
            elif (( ret == 2 )); then
                return 2 # 上一步 -> Form 2
            fi
        fi

        if (( REFRESH_UI_FLAG )); then
            form_config_step3_draw_info
            refresh_ui
        fi
    done
}
