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

# gnb_form_config_step2.sh - OpenGNB Step 2: Index Address Configuration (address.conf)
# Supports macOS (Bash 3.2+), Linux, *BSD, and Windows

GNB_CFG_IDX1="${GNB_CFG_IDX1:-}"
GNB_CFG_IDX2="${GNB_CFG_IDX2:-}"
GNB_CFG_IDX3="${GNB_CFG_IDX3:-}"
GNB_ADDR_EDITED_BY_VI=0
GNB_ADDR_VI_SNAP=""

FORM_CONFIG_STEP2_MSG=""
FORM_CONFIG_STEP2_SHOW_HELP=0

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

form_config_step2_init() {
    FIELD_COUNT=3

    # 1. Index 节点 1 (主)
    FIELD_X[1]=32
    FIELD_Y[1]=6
    FIELD_W[1]=36
    FIELD_MAX[1]=40
    FIELD_TEXT[1]="$GNB_CFG_IDX1"
    FIELD_ATTRIB[1]=$TUI_ATTRIB_RW
    FIELD_FOCUSED[1]=$TUI_FOCUS_NONE

    # 2. Index 节点 2 (备)
    FIELD_X[2]=32
    FIELD_Y[2]=10
    FIELD_W[2]=36
    FIELD_MAX[2]=40
    FIELD_TEXT[2]="$GNB_CFG_IDX2"
    FIELD_ATTRIB[2]=$TUI_ATTRIB_RW
    FIELD_FOCUSED[2]=$TUI_FOCUS_NONE

    # 3. Index 节点 3 (备)
    FIELD_X[3]=32
    FIELD_Y[3]=14
    FIELD_W[3]=36
    FIELD_MAX[3]=40
    FIELD_TEXT[3]="$GNB_CFG_IDX3"
    FIELD_ATTRIB[3]=$TUI_ATTRIB_RW
    FIELD_FOCUSED[3]=$TUI_FOCUS_NONE

    # 底部 4 个功能贴片 + Header 下右上角 2 个系统贴片 (鼠标 / 语言)
    TILE_COUNT=6

    TILE_X[1]=7
    TILE_Y[1]=22
    TILE_W[1]=12
    TILE_TEXT[1]="$T2_BTN_BACK"
    TILE_ATTRIB[1]=$TUI_ATTRIB_RW
    TILE_FOCUSED[1]=$TUI_FOCUS_NONE

    TILE_X[2]=25
    TILE_Y[2]=22
    TILE_W[2]=12
    TILE_TEXT[2]="$T2_BTN_VI"
    TILE_ATTRIB[2]=$TUI_ATTRIB_RW
    TILE_FOCUSED[2]=$TUI_FOCUS_NONE

    TILE_X[3]=43
    TILE_Y[3]=22
    TILE_W[3]=12
    TILE_TEXT[3]="$T2_BTN_NEXT"
    TILE_ATTRIB[3]=$TUI_ATTRIB_RW
    TILE_FOCUSED[3]=$TUI_FOCUS_NONE

    TILE_X[4]=61
    TILE_Y[4]=22
    TILE_W[4]=12
    TILE_TEXT[4]="$T2_BTN_EXIT"
    TILE_ATTRIB[4]=$TUI_ATTRIB_RW
    TILE_FOCUSED[4]=$TUI_FOCUS_NONE

    # Header 下右上角系统贴片: [ M 鼠标 ] 与 [ L 语言 ]
    TILE_X[5]=50
    TILE_Y[5]=4
    TILE_W[5]=14
    TILE_TEXT[5]="$T0_BTN_MOUSE"
    TILE_ATTRIB[5]=$TUI_ATTRIB_RW
    TILE_FOCUSED[5]=$TUI_FOCUS_NONE

    TILE_X[6]=66
    TILE_Y[6]=4
    TILE_W[6]=12
    TILE_TEXT[6]="$T0_BTN_LANG"
    TILE_ATTRIB[6]=$TUI_ATTRIB_RW
    TILE_FOCUSED[6]=$TUI_FOCUS_NONE

    # 规则 2: 进入/重进 Step 2 时重置 address.conf 的 vi 自定义标记
    GNB_ADDR_EDITED_BY_VI=0
    GNB_ADDR_VI_SNAP=""

    tui_focus_field 1

    FORM_CONFIG_STEP2_MSG=""
    REFRESH_FLAG=1
}

form_config_step2_draw_labels() {
    rect_moveyx 6 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%s\033[0m" "$T2_LBL_IDX1"

    rect_moveyx 10 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%s\033[0m" "$T2_LBL_IDX2"

    rect_moveyx 14 8
    printf "\033[1m$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR%s\033[0m" "$T2_LBL_IDX3"

    # 第 4 行左侧版本号；第 19 行动态上下文提示；第 20 行常驻操作提示
    draw_version
    form_config_step2_draw_info
    draw_nav_hint

    # 第 21 行: 白色横线
    printf "$FORM_BG_NORMAL_COLOR\033[38;5;255m"
    draw_line $((RECT0_Y + 21)) $((RECT0_X + 2)) $((RECT0_W - 4)) '▔'
}

form_config_step2_draw_info() {
    rect_moveyx 19 4
    printf "$FORM_BG_NORMAL_COLOR%-72s\033[0m" " "
    rect_moveyx 19 4
    if [ -n "$FORM_CONFIG_STEP2_MSG" ]; then
        printf "\033[1;38;5;255m\033[48;5;124m [!] %s \033[0m" "$FORM_CONFIG_STEP2_MSG"
    elif (( FIELD_FOCUS_ID > 0 )); then
        case "$FIELD_FOCUS_ID" in
            1) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T2_INFO_IDX1" ;;
            2) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T2_INFO_IDX2" ;;
            3) printf "$FORM_BG_NORMAL_COLOR\033[1;38;5;229m%s\033[0m" "$T2_INFO_IDX3" ;;
        esac
    else
        case "$TILE_FOCUS_ID" in
            1) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T2_INFO_BACK" ;;
            2) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T2_INFO_VI" ;;
            3) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T2_INFO_NEXT" ;;
            4) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T2_INFO_EXIT" ;;
            5) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T0_INFO_MOUSE" ;;
            6) printf "$FORM_BG_NORMAL_COLOR\033[38;5;248m%s\033[0m" "$T0_INFO_LANG" ;;
        esac
    fi
}

form_config_step2_draw() {
    # 1. 全屏背景
    printf "$SCREEN_FG$SCREEN_BG"
    printf "\033[2J"
    printf "$SCREEN_FG$SCREEN_BG"

    # 2. 居中坐标计算 (奇数列对齐，保证 80x24 终端下精准贴合且绝不越界破框)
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
    draw_header "$T2_STEP_HEADER"

    # 4. 填充整块工作区 (Demo 纯灰色 240m)
    printf "$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR"
    fill_rect $((RECT0_Y + 4)) $RECT0_X $RECT0_W $((RECT0_H - 4)) ' '

    # 5. 绘制标签与提示
    form_config_step2_draw_labels

    # 6. 刷新贴片文本
    TILE_COUNT=6
    TILE_X[1]=7;  TILE_Y[1]=22; TILE_W[1]=12; TILE_TEXT[1]="$T2_BTN_BACK";  TILE_ATTRIB[1]=$TUI_ATTRIB_RW
    TILE_X[2]=25; TILE_Y[2]=22; TILE_W[2]=12; TILE_TEXT[2]="$T2_BTN_VI";    TILE_ATTRIB[2]=$TUI_ATTRIB_RW
    TILE_X[3]=43; TILE_Y[3]=22; TILE_W[3]=12; TILE_TEXT[3]="$T2_BTN_NEXT";  TILE_ATTRIB[3]=$TUI_ATTRIB_RW
    TILE_X[4]=61; TILE_Y[4]=22; TILE_W[4]=12; TILE_TEXT[4]="$T2_BTN_EXIT";  TILE_ATTRIB[4]=$TUI_ATTRIB_RW
    TILE_X[5]=50; TILE_Y[5]=4;  TILE_W[5]=14; TILE_TEXT[5]="$T0_BTN_MOUSE"; TILE_ATTRIB[5]=$TUI_ATTRIB_RW
    TILE_X[6]=66; TILE_Y[6]=4;  TILE_W[6]=12; TILE_TEXT[6]="$T0_BTN_LANG";  TILE_ATTRIB[6]=$TUI_ATTRIB_RW

    # 7. 底部第 23 行: 清空
    rect_moveyx 23 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "

    refresh_ui
    printf "\033[0m"
}

form_config_step2_switch_focus() {
    FORM_CONFIG_STEP2_MSG=""

    # 循环顺序: Field 1 -> 2 -> 3 -> Tile 1(Back) -> 2(Vi) -> 3(Next) -> 4(Exit) -> 5(右上角Lang) -> Field 1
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

form_config_step2_edit_with_vi() {
    local staging_dir="${GNB_CONF_DIR}/staging"
    mkdir -p "$staging_dir"
    local addr_file="${staging_dir}/address.conf"
    local cur_snap="${FIELD_TEXT[1]}|${FIELD_TEXT[2]}|${FIELD_TEXT[3]}"

    if (( ! GNB_ADDR_EDITED_BY_VI )) || [[ "$cur_snap" != "$GNB_ADDR_VI_SNAP" ]] || [ ! -f "$addr_file" ]; then
        if [ -n "${FIELD_TEXT[1]}${FIELD_TEXT[2]}${FIELD_TEXT[3]}" ] || [ ! -f "$addr_file" ]; then
            > "$addr_file"
            echo "# OpenGNB address.conf" >> "$addr_file"
            echo "# Format: <attrib>|<nodeid>|<host>|<port>" >> "$addr_file"
            local idx val
            for idx in 1 2 3; do
                val="${FIELD_TEXT[$idx]}"
                val="$(echo "$val" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
                if [ -n "$val" ] && [[ "$val" =~ ^[^|/]+[|/][0-9]+$ ]]; then
                    val="${val//\//|}"
                    echo "i|1001|${val}" >> "$addr_file"
                fi
            done
        fi
    fi

    local saved_alt=$TUI_ALT_SCREEN_ACTIVE
    local saved_mouse=$TUI_MOUSE_ENABLED

    tui_leave
    ${EDITOR:-vi} "$addr_file"
    GNB_ADDR_EDITED_BY_VI=1
    GNB_ADDR_VI_SNAP="$cur_snap"

    tui_enter
    tui_alt_screen "$saved_alt"
    tui_mouse "$saved_mouse"
    REFRESH_FLAG=1
}

form_config_step2_handle_next() {
    FORM_CONFIG_STEP2_MSG=""

    local idx val
    for idx in 1 2 3; do
        val="${FIELD_TEXT[$idx]}"
        val="$(echo "$val" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
        if [ -n "$val" ] && ! [[ "$val" =~ ^[^|/]+[|/][0-9]+$ ]]; then
            FORM_CONFIG_STEP2_MSG="$T2_ERR_IDX"
            form_config_step2_draw_info
            return 1
        fi
    done

    GNB_CFG_IDX1="${FIELD_TEXT[1]}"
    GNB_CFG_IDX2="${FIELD_TEXT[2]}"
    GNB_CFG_IDX3="${FIELD_TEXT[3]}"

    # 若 vi 后又修改了本页表单字段，则重置 vi 标记改由新表单值覆盖生成
    local cur_snap="${FIELD_TEXT[1]}|${FIELD_TEXT[2]}|${FIELD_TEXT[3]}"
    if (( GNB_ADDR_EDITED_BY_VI )) && [[ "$cur_snap" != "$GNB_ADDR_VI_SNAP" ]]; then
        GNB_ADDR_EDITED_BY_VI=0
        GNB_ADDR_VI_SNAP=""
    fi

    return 0 # 校验通过，进入 Step 3 (仅暂存内存，不提前写盘)
}

form_config_step2_key_action() {
    local key="$KEY"
    case "$key" in
        TAB)
            form_config_step2_switch_focus
            REFRESH_UI_FLAG=1
            ;;
        UP)
            if (( FIELD_FOCUS_ID > 1 )); then
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_field $(( FIELD_FOCUS_ID - 1 ))
                REFRESH_UI_FLAG=1
            elif (( FIELD_FOCUS_ID == 1 )); then
                # 从中部第 1 项按 UP: 跨入 Header 下右上角系统贴片 [M 鼠标] (TILE 5)
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_tile 5
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID <= 4 )); then
                # 从底部贴片按 UP: 回到屏幕中部最后一个 UI (FIELD 3)
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_field "$FIELD_COUNT"
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 5 || TILE_FOCUS_ID == 6 )); then
                : # 顶部右上角边界阻尼
            else
                tui_focus_field 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        DOWN)
            if (( TILE_FOCUS_ID == 5 || TILE_FOCUS_ID == 6 )); then
                # 从右上角系统贴片按 DOWN: 回到中部第 1 项 (FIELD 1)
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_field 1
                REFRESH_UI_FLAG=1
            elif (( FIELD_FOCUS_ID > 0 && FIELD_FOCUS_ID < FIELD_COUNT )); then
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_field $(( FIELD_FOCUS_ID + 1 ))
                REFRESH_UI_FLAG=1
            elif (( FIELD_FOCUS_ID == FIELD_COUNT )); then
                # 从屏幕中部最后一个 UI 按 DOWN: 切换到屏幕底部第一个 UI (TILE 1)
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID <= 4 )); then
                : # 底部边界阻尼
            else
                tui_focus_field 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        LEFT)
            if (( TILE_FOCUS_ID > 1 && TILE_FOCUS_ID <= 4 )); then
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_tile $(( TILE_FOCUS_ID - 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 6 )); then
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_tile 5
                REFRESH_UI_FLAG=1
            fi
            ;;
        RIGHT)
            if (( TILE_FOCUS_ID >= 1 && TILE_FOCUS_ID < 4 )); then
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_tile $(( TILE_FOCUS_ID + 1 ))
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 5 )); then
                FORM_CONFIG_STEP2_MSG=""
                tui_focus_tile 6
                REFRESH_UI_FLAG=1
            fi
            ;;
        ENTER)
            case "$TILE_FOCUS_ID" in
                1)
                    GNB_ADDR_EDITED_BY_VI=0
                    GNB_ADDR_VI_SNAP=""
                    return 2 # 返回 Step 1
                    ;;
                2) form_config_step2_edit_with_vi ;;
                3)
                    form_config_step2_handle_next
                    local ret=$?
                    if (( ret == 0 )); then
                        return 0 # 前进至 Form 3
                    fi
                    ;;
                4) tui_leave; exit 0 ;;
                5)
                    toggle_mouse
                    TILE_TEXT[5]="$T0_BTN_MOUSE"
                    REFRESH_UI_FLAG=1
                    ;;
                6)
                    toggle_language
                    REFRESH_FLAG=1
                    ;;
            esac
            ;;
        b|B)
            if ! tui_is_field_editing; then
                GNB_ADDR_EDITED_BY_VI=0
                GNB_ADDR_VI_SNAP=""
                return 2 # 快捷键 B: 上一步
            fi
            ;;
        v|V)
            if ! tui_is_field_editing; then
                form_config_step2_edit_with_vi # 快捷键 V: vi 编辑
            fi
            ;;
        n|N)
            if ! tui_is_field_editing; then
                form_config_step2_handle_next
                local ret=$?
                if (( ret == 0 )); then
                    return 0 # 快捷键 N: 下一步
                fi
            fi
            ;;
        m|M)
            if ! tui_is_field_editing; then
                toggle_mouse
                TILE_TEXT[5]="$T0_BTN_MOUSE"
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

form_config_step2_mouse_action() {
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
            1)
                GNB_ADDR_EDITED_BY_VI=0
                GNB_ADDR_VI_SNAP=""
                return 2 # 返回 Step 1
                ;;
            2) form_config_step2_edit_with_vi ;;
            3)
                form_config_step2_handle_next
                local ret=$?
                if (( ret == 0 )); then
                    return 0 # 下一步 -> Form 3
                fi
                ;;
            4) tui_leave; exit 0 ;;
            5)
                toggle_mouse
                TILE_TEXT[5]="$T0_BTN_MOUSE"
                REFRESH_UI_FLAG=1
                ;;
            6)
                toggle_language
                REFRESH_FLAG=1
                ;;
        esac
    fi
    return 1
}

form_config_step2_loop() {
    while true; do
        if (( RESIZE_FLAG )); then
            get_term_size
            form_config_step2_draw
            RESIZE_FLAG=0
        fi

        if (( REFRESH_FLAG )); then
            form_config_step2_draw
            REFRESH_FLAG=0
        fi

        if ! read_stdin; then
            continue
        fi

        if [[ "$EVENT_TYPE" == "key" ]]; then
            handle_key_event
            local ret=$?
            if (( ret )); then
                form_config_step2_key_action
                ret=$?
                if (( ret == 0 )); then
                    return 0 # 下一步 -> Form 3
                elif (( ret == 2 )); then
                    return 2 # 上一步 -> Form 1
                fi
            else
                if [ -n "$FORM_CONFIG_STEP2_MSG" ]; then
                    FORM_CONFIG_STEP2_MSG=""
                    form_config_step2_draw_info
                fi
            fi
        fi

        if [[ "$EVENT_TYPE" == "mouse" ]]; then
            handle_mouse_event
            form_config_step2_mouse_action
            local ret=$?
            if (( ret == 0 )); then
                return 0 # 下一步 -> Form 3
            elif (( ret == 2 )); then
                return 2 # 上一步 -> Form 1
            fi
        fi

        if (( REFRESH_UI_FLAG )); then
            form_config_step2_draw_info
            refresh_ui
        fi
    done
}
