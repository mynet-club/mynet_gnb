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

# gnb_form_config_step0_v4_dashboard.sh
# Candidate 4: Industrial Mesh Topology + Live Telemetry Dashboard Card
# Strictly compatible with macOS (Bash 3.2+), Linux, *BSD, and Windows

FORM_CONFIG_STEP0_FRAME=0
FORM_CONFIG_STEP0_MAX_FRAMES=9
FORM_CONFIG_STEP0_TICK=0
FORM_CONFIG_STEP0_SHOW_HELP=0

# Demo 配色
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

form_config_step0_init() {
    FIELD_COUNT=0
    TILE_COUNT=4

    TILE_X[1]=24
    TILE_Y[1]=22
    TILE_W[1]=12
    TILE_TEXT[1]="$T0_BTN_START"
    TILE_ATTRIB[1]=$TUI_ATTRIB_RW
    TILE_FOCUSED[1]=$TUI_FOCUS_NONE

    TILE_X[2]=44
    TILE_Y[2]=22
    TILE_W[2]=12
    TILE_TEXT[2]="$T0_BTN_EXIT"
    TILE_ATTRIB[2]=$TUI_ATTRIB_RW
    TILE_FOCUSED[2]=$TUI_FOCUS_NONE

    TILE_X[3]=50
    TILE_Y[3]=4
    TILE_W[3]=14
    TILE_TEXT[3]="$T0_BTN_MOUSE"
    TILE_ATTRIB[3]=$TUI_ATTRIB_RW
    TILE_FOCUSED[3]=$TUI_FOCUS_NONE

    TILE_X[4]=66
    TILE_Y[4]=4
    TILE_W[4]=12
    TILE_TEXT[4]="$T0_BTN_LANG"
    TILE_ATTRIB[4]=$TUI_ATTRIB_RW
    TILE_FOCUSED[4]=$TUI_FOCUS_NONE

    tui_focus_tile 1

    FORM_CONFIG_STEP0_FRAME=0
    FORM_CONFIG_STEP0_TICK=0
    REFRESH_FLAG=1
}

form_config_step0_draw_animation() {
    local start_y=$((RECT0_Y + 5))
    local ox=$((RECT0_X + 2))   # 76 列宽居中 (左侧拓扑 44 列 + 间距 2 + 右侧遥测面板 30 列 = 76)
    local stage=$(( FORM_CONFIG_STEP0_FRAME / 3 ))
    local sub=$(( FORM_CONFIG_STEP0_FRAME % 3 ))

    local bg="$FORM_BG_NORMAL_COLOR"
    local c_card="\033[48;5;236m"
    local c_card_hi="\033[48;5;235m"
    local c_card_dim="\033[48;5;237m"
    local c_dim="\033[38;5;246m"
    local c_mute="\033[38;5;244m"
    local c_cyan="\033[38;5;81m"
    local c_gold="\033[1;38;5;220m"
    local c_org="\033[1;38;5;214m"
    local c_grn="\033[1;38;5;82m"
    local c_grn_soft="\033[38;5;119m"
    local c_wht="\033[38;5;255m"

    # 左侧 3-Peer 三角 Mesh + 顶部 Index 1001 配色与动效
    local idx_bg="$c_card_hi" idx_bd="$c_cyan" idx_t="$c_gold"
    local idx_txt=" INDEX 1001  [Probe] "
    local sig_col="$c_cyan"
    local sig_l="/" sig_r="\\"
    local p_bg="$c_card" p_bd="$c_cyan" p_t="$c_wht"
    local p_tl="┌" p_tr="┐" p_bl="└" p_br="┘" p_v="│" p_h="───────────"
    local link_h="  · · · · · ·  " link_col="$c_mute"
    local d_l1="·" d_r1="·" d_l2="·" d_r2="·" d_col="$c_mute"

    # 右侧遥测仪表盘数据
    local t_bd="$c_cyan"
    local t_stage="[1/3] NAT PROBE " t_stage_col="$c_cyan"
    local t_idx="Active (Signal) " t_idx_col="$c_gold"
    local t_relay="0% (Standby)    " t_relay_col="$c_dim"
    local b1="██░░░░" b2="█░░░░░" b3="█░░░░░"
    local s1="PRB" s2="PRB" s3="PRB"
    local bc1="$c_cyan" bc2="$c_cyan" bc3="$c_cyan"

    if (( stage == 0 )); then
        if (( sub == 0 )); then
            sig_l="^"; sig_r="^"
            b1="██░░░░"; b2="█░░░░░"; b3="░░░░░░"
        elif (( sub == 1 )); then
            sig_l="/"; sig_r="\\"
            b1="███░░░"; b2="██░░░░"; b3="█░░░░░"
        else
            idx_bd="$c_gold"; idx_txt=" INDEX 1001 [Mapped] "
            sig_col="$c_gold"; sig_l="*"; sig_r="*"
            b1="███░░░"; b2="███░░░"; b3="██░░░░"
        fi
    elif (( stage == 1 )); then
        idx_bd="$c_org"; idx_t="$c_org"; idx_txt=" INDEX 1001  [Sync]  "
        sig_col="$c_org"; sig_l="v"; sig_r="v"
        p_bd="$c_org"; p_t="$c_gold"
        link_col="$c_org"; d_col="$c_org"
        t_bd="$c_org"
        t_stage="[2/3] UDP PUNCH "; t_stage_col="$c_org"
        t_idx="Syncing Peers   "; t_idx_col="$c_org"
        t_relay="Bypassing NAT   "; t_relay_col="$c_org"
        s1="NAT"; s2="NAT"; s3="NAT"
        bc1="$c_org"; bc2="$c_org"; bc3="$c_org"
        if (( sub == 0 )); then
            link_h=" >> · | | · << "
            d_l1="\\"; d_r1="/"; d_l2="·"; d_r2="·"
            b1="████░░"; b2="███░░░"; b3="███░░░"
        elif (( sub == 1 )); then
            link_h=" · >> | | << · "
            d_l1="\\"; d_r1="/"; d_l2="\\"; d_r2="/"
            b1="█████░"; b2="████░░"; b3="████░░"
        else
            link_h=" ──>> HIT <<── "
            link_col="$c_grn_soft"; d_col="$c_grn_soft"
            d_l1="*"; d_r1="*"; d_l2="*"; d_r2="*"
            b1="██████"; b2="█████░"; b3="█████░"
            s1="OK!"; bc1="$c_grn"
        fi
    else
        idx_bg="$c_card_dim"; idx_bd="\033[38;5;245m"; idx_t="\033[38;5;248m"
        idx_txt=" INDEX 1001  [Idle]  "
        sig_col="\033[38;5;244m"; sig_l="·"; sig_r="·"
        p_bg="$c_card_hi"; p_bd="$c_grn"; p_t="$c_grn"
        p_tl="╔"; p_tr="╗"; p_bl="╚"; p_br="╝"; p_v="║"; p_h="═══════════"
        link_col="$c_grn"; d_col="$c_grn"
        t_bd="$c_grn"
        t_stage="[3/3] P2P MESH  "; t_stage_col="$c_grn"
        t_idx="Standby (0 B/s) "; t_idx_col="$c_dim"
        t_relay="0% (Direct P2P) "; t_relay_col="$c_grn"
        b1="██████"; b2="██████"; b3="██████"
        s1="P2P"; s2="P2P"; s3="P2P"
        bc1="$c_grn"; bc2="$c_grn"; bc3="$c_grn"
        if (( sub == 0 )); then
            link_h="<═>>>═════════>"
            d_l1="\\"; d_r1="/"; d_l2="v"; d_r2="^"
        elif (( sub == 1 )); then
            link_h="<═════>>>═════>"
            d_l1="v"; d_r1="^"; d_l2="\\"; d_r2="/"
        else
            link_h="<═════════>>>═>"
            d_l1="\\"; d_r1="/"; d_l2="\\"; d_r2="/"
        fi
    fi

    # 逐行渲染: 左侧 44 列拓扑 + 2 空格 + 右侧 30 列实时遥测面板 = 76 列
    # Row +0
    moveyx $((start_y + 0)) $ox
    printf "${bg}          ${idx_bd}${idx_bg}┌─────────────────────┐${bg}             ${t_bd}${c_card_hi}┌────────────────────────────┐\033[0m"
    # Row +1
    moveyx $((start_y + 1)) $ox
    printf "${bg}          ${idx_bd}${idx_bg}│${idx_t}%s${idx_bd}│${bg}             ${t_bd}${c_card_hi}│${c_wht}  LIVE TOPOLOGY TELEMETRY   ${t_bd}│\033[0m" "$idx_txt"
    # Row +2
    moveyx $((start_y + 2)) $ox
    printf "${bg}          ${idx_bd}${idx_bg}└─────────────────────┘${bg}             ${t_bd}${c_card_hi}├────────────────────────────┤\033[0m"
    # Row +3
    moveyx $((start_y + 3)) $ox
    printf "${bg}            ${sig_col}%s                 %s${bg}               ${t_bd}${c_card_hi}│${c_dim} STAGE  : ${t_stage_col}%-17s${t_bd} │\033[0m" "$sig_l" "$sig_r" "$t_stage"
    # Row +4
    moveyx $((start_y + 4)) $ox
    printf "${bg}          ${sig_col}%s                     %s${bg}             ${t_bd}${c_card_hi}│${c_dim} INDEX  : ${t_idx_col}%-17s${t_bd} │\033[0m" "$sig_l" "$sig_r" "$t_idx"
    # Row +5: Node 1002 & Node 1003 顶边
    moveyx $((start_y + 5)) $ox
    printf "${bg} ${p_bd}${p_bg}%s%s%s${bg}               ${p_bd}${p_bg}%s%s%s${bg}    ${t_bd}${c_card_hi}│${c_dim} CIPHER : \033[38;5;159mEd25519 + XOR    ${t_bd} │\033[0m" \
        "$p_tl" "$p_h" "$p_tr" "$p_tl" "$p_h" "$p_tr"
    # Row +6: Node 1002 <===> Node 1003
    moveyx $((start_y + 6)) $ox
    printf "${bg} ${p_bd}${p_bg}%s${p_t} Node 1002 ${p_bd}%s${bg}${link_col}%s${p_bd}${p_bg}%s${p_t} Node 1003 ${p_bd}%s${bg}    ${t_bd}${c_card_hi}│${c_dim} RELAY  : ${t_relay_col}%-17s${t_bd} │\033[0m" \
        "$p_v" "$p_v" "$link_h" "$p_v" "$p_v" "$t_relay"
    # Row +7: IP 行
    moveyx $((start_y + 7)) $ox
    printf "${bg} ${p_bd}${p_bg}%s${c_wht} 10.1.0.2  ${p_bd}%s${bg}               ${p_bd}${p_bg}%s${c_wht} 10.1.0.3  ${p_bd}%s${bg}    ${t_bd}${c_card_hi}├────────────────────────────┤\033[0m" \
        "$p_v" "$p_v" "$p_v" "$p_v"
    # Row +8: Node 1002 & 1003 底边
    moveyx $((start_y + 8)) $ox
    printf "${bg} ${p_bd}${p_bg}%s%s%s${bg}               ${p_bd}${p_bg}%s%s%s${bg}    ${t_bd}${c_card_hi}│${c_wht} 1002<->1003 [${bc1}%s${c_wht}] ${bc1}%s   ${t_bd}│\033[0m" \
        "$p_bl" "$p_h" "$p_br" "$p_bl" "$p_h" "$p_br" "$b1" "$s1"
    # Row +9: 三角斜边 1
    moveyx $((start_y + 9)) $ox
    printf "${bg}         ${d_col}%s                       %s${bg}            ${t_bd}${c_card_hi}│${c_wht} 1002<->1004 [${bc2}%s${c_wht}] ${bc2}%s   ${t_bd}│\033[0m" \
        "$d_l1" "$d_r1" "$b2" "$s2"
    # Row +10: 三角斜边 2
    moveyx $((start_y + 10)) $ox
    printf "${bg}            ${d_col}%s                 %s${bg}               ${t_bd}${c_card_hi}│${c_wht} 1003<->1004 [${bc3}%s${c_wht}] ${bc3}%s   ${t_bd}│\033[0m" \
        "$d_l2" "$d_r2" "$b3" "$s3"
    # Row +11: Node 1004 顶边 + 右侧遥测面板底边
    moveyx $((start_y + 11)) $ox
    printf "${bg}               ${p_bd}${p_bg}%s%s%s${bg}                  ${t_bd}${c_card_hi}└────────────────────────────┘\033[0m" \
        "$p_tl" "$p_h" "$p_tr"
    # Row +12: Node 1004 内容
    moveyx $((start_y + 12)) $ox
    printf "${bg}               ${p_bd}${p_bg}%s${p_t} Node 1004 ${p_bd}%s${bg}                  \033[38;5;248m  Zero-Central-Server Mesh    \033[0m" \
        "$p_v" "$p_v"
    # Row +13: Node 1004 底边
    moveyx $((start_y + 13)) $ox
    printf "${bg}               ${p_bd}${p_bg}%s%s%s${bg}                  \033[38;5;246m  Press [Space] to Step Frame \033[0m" \
        "$p_bl" "$p_h" "$p_br"

    # Row 19: 多语言阶段说明
    rect_moveyx 19 2
    printf "${bg}%-76s\033[0m" " "
    rect_moveyx 19 4
    if (( stage == 0 )); then
        printf "${bg}\033[1;38;5;220m%s\033[0m" "$T0_STAGE1_CAP"
    elif (( stage == 1 )); then
        printf "${bg}\033[1;38;5;214m%s\033[0m" "$T0_STAGE2_CAP"
    else
        printf "${bg}\033[1;38;5;82m%s\033[0m" "$T0_STAGE3_CAP"
    fi
}

form_config_step0_draw_info() {
    return 0
}

form_config_step0_draw() {
    printf "$SCREEN_FG$SCREEN_BG"
    printf "\033[2J"
    printf "$SCREEN_FG$SCREEN_BG"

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

    draw_header "$T0_SUBTITLE"

    printf "$FORM_FG_NORMAL_COLOR$FORM_BG_NORMAL_COLOR"
    fill_rect $((RECT0_Y + 4)) $RECT0_X $RECT0_W $((RECT0_H - 4)) ' '

    form_config_step0_draw_animation

    draw_version
    form_config_step0_draw_info
    draw_nav_hint

    printf "$FORM_BG_NORMAL_COLOR\033[38;5;255m"
    draw_line $((RECT0_Y + 21)) $((RECT0_X + 2)) $((RECT0_W - 4)) '▔'

    TILE_TEXT[1]="$T0_BTN_START"
    TILE_TEXT[2]="$T0_BTN_EXIT"
    TILE_TEXT[3]="$T0_BTN_MOUSE"
    TILE_TEXT[4]="$T0_BTN_LANG"

    rect_moveyx 23 2
    printf "$FORM_BG_NORMAL_COLOR%-76s\033[0m" " "

    refresh_ui
    printf "\033[0m"
}

form_config_step0_switch_focus() {
    case "$TILE_FOCUS_ID" in
        1) tui_focus_tile 2 ;;
        2) tui_focus_tile 3 ;;
        3) tui_focus_tile 4 ;;
        4) tui_focus_tile 1 ;;
        *) tui_focus_tile 1 ;;
    esac
}

form_config_step0_toggle_lang() {
    toggle_language
    TILE_TEXT[1]="$T0_BTN_START"
    TILE_TEXT[2]="$T0_BTN_EXIT"
    TILE_TEXT[3]="$T0_BTN_MOUSE"
    TILE_TEXT[4]="$T0_BTN_LANG"
    REFRESH_FLAG=1
}

form_config_step0_toggle_mouse() {
    toggle_mouse
    TILE_TEXT[3]="$T0_BTN_MOUSE"
    REFRESH_UI_FLAG=1
}

form_config_step0_key_action() {
    local key="$KEY"
    case "$key" in
        TAB)
            form_config_step0_switch_focus
            REFRESH_UI_FLAG=1
            ;;
        UP)
            if (( TILE_FOCUS_ID == 1 || TILE_FOCUS_ID == 2 )); then
                tui_focus_tile 3
                REFRESH_UI_FLAG=1
            fi
            ;;
        DOWN)
            if (( TILE_FOCUS_ID == 3 || TILE_FOCUS_ID == 4 )); then
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            fi
            ;;
        LEFT)
            if (( TILE_FOCUS_ID == 2 )); then
                tui_focus_tile 1
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 4 )); then
                tui_focus_tile 3
                REFRESH_UI_FLAG=1
            fi
            ;;
        RIGHT)
            if (( TILE_FOCUS_ID == 1 )); then
                tui_focus_tile 2
                REFRESH_UI_FLAG=1
            elif (( TILE_FOCUS_ID == 3 )); then
                tui_focus_tile 4
                REFRESH_UI_FLAG=1
            fi
            ;;
        " ")
            FORM_CONFIG_STEP0_FRAME=$(( (FORM_CONFIG_STEP0_FRAME + 1) % FORM_CONFIG_STEP0_MAX_FRAMES ))
            form_config_step0_draw_animation
            ;;
        ENTER)
            case "$TILE_FOCUS_ID" in
                1) return 0 ;;
                2) tui_leave; exit 0 ;;
                3) form_config_step0_toggle_mouse ;;
                4) form_config_step0_toggle_lang ;;
            esac
            ;;
        s|S)
            return 0
            ;;
        m|M)
            form_config_step0_toggle_mouse
            ;;
        l|L)
            form_config_step0_toggle_lang
            ;;
        q|Q)
            tui_leave; exit 0
            ;;
    esac
    return 1
}

form_config_step0_mouse_action() {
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
            1) return 0 ;;
            2) tui_leave; exit 0 ;;
            3) form_config_step0_toggle_mouse ;;
            4) form_config_step0_toggle_lang ;;
        esac
    fi
    return 1
}

form_config_step0_loop() {
    while true; do
        if (( RESIZE_FLAG )); then
            get_term_size
            form_config_step0_draw
            RESIZE_FLAG=0
        fi

        if (( REFRESH_FLAG )); then
            form_config_step0_draw
            REFRESH_FLAG=0
        fi

        if ! read_stdin; then
            FORM_CONFIG_STEP0_FRAME=$(( (FORM_CONFIG_STEP0_FRAME + 1) % FORM_CONFIG_STEP0_MAX_FRAMES ))
            form_config_step0_draw_animation
            continue
        fi

        if [[ "$EVENT_TYPE" == "key" ]]; then
            handle_key_event
            if (( $? )); then
                form_config_step0_key_action
                if (( $? == 0 )); then
                    return 0
                fi
            fi
        fi

        if [[ "$EVENT_TYPE" == "mouse" ]]; then
            handle_mouse_event
            form_config_step0_mouse_action
            if (( $? == 0 )); then
                return 0
            fi
        fi

        if (( REFRESH_UI_FLAG )); then
            form_config_step0_draw_info
            refresh_ui
        fi
    done
}
