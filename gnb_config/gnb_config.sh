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

# gnb_config.sh - OpenGNB Interactive TUI Configuration Wizard
# Supports macOS (Bash 3.2+), Linux, *BSD, and Windows

GNB_CONFIG_VER="ver 1.0"

case "${1:-}" in
    -v|--version)
        printf "gnb_config %s\n" "$GNB_CONFIG_VER"
        exit 0
        ;;
esac

# 解析 gnb_config.sh 所在目录的规范绝对路径 (兼容相对路径、绝对路径与软链接，不改变调用者 $PWD)
_gnb_cfg_src="${BASH_SOURCE[0]}"
while [ -L "$_gnb_cfg_src" ]; do
    _gnb_cfg_dir="$(cd -P "$(dirname "$_gnb_cfg_src")" && pwd)"
    _gnb_cfg_src="$(readlink "$_gnb_cfg_src")"
    [[ "$_gnb_cfg_src" != /* ]] && _gnb_cfg_src="${_gnb_cfg_dir}/${_gnb_cfg_src}"
done
GNB_CONFIG_SCRIPT_DIR="$(cd -P "$(dirname "$_gnb_cfg_src")" && pwd)"
unset _gnb_cfg_src _gnb_cfg_dir

# 配置输出目录: 环境变量 GNB_CONF_DIR 优先级最高，未设置时默认使用调用者当前目录下的 $PWD/conf
if [ -n "${GNB_CONF_DIR:-}" ]; then
    case "$GNB_CONF_DIR" in
        /*) ;;
        *)  GNB_CONF_DIR="${PWD}/${GNB_CONF_DIR#./}" ;;
    esac
else
    GNB_CONF_DIR="${PWD}/conf"
fi
while [ "$GNB_CONF_DIR" != "/" ] && [ "${GNB_CONF_DIR%/}" != "$GNB_CONF_DIR" ]; do
    GNB_CONF_DIR="${GNB_CONF_DIR%/}"
done

# 二进制目录: 环境变量 GNB_BIN_DIR 优先级最高 (若显式设置则严格仅在该目录查找，不静默回退)
if [ -n "${GNB_BIN_DIR:-}" ]; then
    case "$GNB_BIN_DIR" in
        /*) ;;
        *)  GNB_BIN_DIR="${PWD}/${GNB_BIN_DIR#./}" ;;
    esac
    while [ "$GNB_BIN_DIR" != "/" ] && [ "${GNB_BIN_DIR%/}" != "$GNB_BIN_DIR" ]; do
        GNB_BIN_DIR="${GNB_BIN_DIR%/}"
    done
fi

# 预设 gnb 二进制搜索路径列表 (未设 GNB_BIN_DIR 时按数组先后顺序查找 gnb_crypto，可按需调整顺序或追加平台路径)
GNB_BIN_SEARCH_PATHS=(
    "${GNB_CONFIG_SCRIPT_DIR}/../bin"
    "${GNB_CONFIG_SCRIPT_DIR}/.."
    "${GNB_CONFIG_SCRIPT_DIR}/bin"
    "/gnb/bin"
    # OpenWrt 等其他平台路径后续按需追加
)

# Demo 全局统一配色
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

# 引入独立日志模块 (默认静默，按需通过 GNB_LOG_FILE 启用)
if [ -f "${GNB_CONFIG_SCRIPT_DIR}/gnb_log.sh" ]; then
    source "${GNB_CONFIG_SCRIPT_DIR}/gnb_log.sh"
fi

# 在 source 底层库前保留外部启动环境变量，用于控制默认是否开启鼠标追踪 (默认 1)
APP_INIT_MOUSE="${TUI_MOUSE_ENABLED:-1}"

# 引入底层 TUI 框架
if [ -f "${GNB_CONFIG_SCRIPT_DIR}/gnb_tui_core.sh" ]; then
    source "${GNB_CONFIG_SCRIPT_DIR}/gnb_tui_core.sh"
else
    echo "Error: gnb_tui_core.sh not found in $GNB_CONFIG_SCRIPT_DIR"
    exit 1
fi

# 引入集中式国际化语言模块
if [ -f "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_i18n.sh" ]; then
    source "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_i18n.sh"
    detect_language
else
    echo "Error: gnb_form_config_i18n.sh not found in $GNB_CONFIG_SCRIPT_DIR"
    exit 1
fi

# 引入核心业务配置生成引擎
if [ -f "${GNB_CONFIG_SCRIPT_DIR}/gnb_node_generator.sh" ]; then
    source "${GNB_CONFIG_SCRIPT_DIR}/gnb_node_generator.sh"
else
    echo "Error: gnb_node_generator.sh not found in $GNB_CONFIG_SCRIPT_DIR"
    exit 1
fi

# 统一顶栏渲染引擎 (同源双模：TUI_HEADER_DOUBLE=1 使用 DEC 双高双宽，0 使用标准单倍，留空自动探测)
TUI_HEADER_DOUBLE="${TUI_HEADER_DOUBLE:-}"

draw_header_double() {
    local subtitle="$1"
    local base_y=$RECT0_Y
    local base_x=$RECT0_X

    # 1. 顶部第一行：双高双宽黑底居中主标题 (去掉语言微标，保持绝对对称美观)
    printf "\033[1m\033[48;5;232m\033[38;5;253m"
    moveyx "$base_y" $(((base_x / 2) + 1))
    printf "\033#3%s\n" "             OpenGNB Config             "
    printf "\033[1m\033[48;5;232m\033[38;5;75m"
    moveyx $((base_y + 1)) $(((base_x / 2) + 1))
    printf "\033#4%s\n" "             OpenGNB Config             "
    printf "\033#5\033[0m"

    # 2. 顶部第二行：双高双宽步骤/副标题，带下划线
    printf "${FORM_BG_NORMAL_COLOR}\033[4m"
    moveyx $((base_y + 2)) $(((base_x / 2) + 1))
    printf "\033[38;5;231m\033#3"
    printf "%-40s\n" "$subtitle"
    moveyx $((base_y + 3)) $(((base_x / 2) + 1))
    printf "\033[38;5;228m\033#4"
    printf "%-40s\n" "$subtitle"
    printf "\033[24m\033#5\033[0m"
}

draw_header_single() {
    local subtitle="$1"
    local base_y=$RECT0_Y
    local base_x=$RECT0_X

    printf "\033[1m\033[48;5;232m\033[38;5;253m"
    moveyx "$base_y" "$base_x"
    printf "%-80s" " "
    moveyx $((base_y + 1)) "$base_x"
    printf "                                 OpenGNB Config                                 "
    printf "\033[0m"

    printf "\033[1m${FORM_BG_NORMAL_COLOR}\033[38;5;228m"
    moveyx $((base_y + 2)) "$base_x"
    printf "  %-78s" "$subtitle"
    moveyx $((base_y + 3)) "$base_x"
    printf "\033[4m%-80s\033[24m\033[0m" " "
}

draw_header() {
    local subtitle="$1"
    if (( ${TUI_HEADER_DOUBLE:-0} )); then
        draw_header_double "$subtitle"
    else
        draw_header_single "$subtitle"
    fi
}

# 在底部横线 (第 21 行) 正上方 (第 20 行) 绘制常驻操作提示
draw_nav_hint() {
    rect_moveyx 20 4
    printf "${FORM_BG_NORMAL_COLOR}%-72s\033[0m" " "
    rect_moveyx 20 4
    printf "${FORM_BG_NORMAL_COLOR}\033[38;5;249m%s\033[0m" "$T_HELP_POPUP"
}

# 在第 4 行左侧顶格绘制版本号 (与双倍顶栏 Step 副标题左对齐，右侧为 [M 鼠标] [L 语言])
draw_version() {
    rect_moveyx 4 0
    printf "${FORM_BG_NORMAL_COLOR}\033[38;5;249m%s\033[0m" "$GNB_CONFIG_VER"
}

# 实时切换终端鼠标追踪开关并同步顶栏按钮文本
toggle_mouse() {
    tui_mouse $(( ! TUI_MOUSE_ENABLED ))
    if (( TUI_MOUSE_ENABLED )); then
        T0_BTN_MOUSE="$T0_BTN_MOUSE_ON"
    else
        T0_BTN_MOUSE="$T0_BTN_MOUSE_OFF"
    fi
}

# 逐字绘制双高双宽(DECDHL)或单倍彩色标题 (模仿电影《异形》复古终端的 2x2 实心块光标 █ 效果，非交互终端直接静态输出)
draw_decdhl_typewriter() {
    local text="$1"
    local top_col="$2"
    local bot_col="$3"
    local fb_style="$4"
    local delay="${5:-0.03}"
    local fb_pad="${6:-}"
    local cur_col="${7:-\033[38;5;255m}"
    local len=${#text}
    local i sub

    if [ ! -t 1 ]; then
        if (( ${TUI_HEADER_DOUBLE:-0} )); then
            printf "\033#3%b %s\033[0m\n" "$top_col" "$text"
            printf "\033#4%b %s\033[0m\n" "$bot_col" "$text"
            printf "\033#5"
        else
            printf "  %b%s%s%s\033[0m\n" "$fb_style" "$fb_pad" "$text" "$fb_pad"
        fi
        return 0
    fi

    printf "\033[?25l"
    if (( ${TUI_HEADER_DOUBLE:-0} )); then
        # 先显示 2x2 模拟光标 █，再逐字输出字符
        printf "\033#3 %b█\033[0m\033[K\n\r" "$cur_col"
        printf "\033#4 %b█\033[0m\033[K" "$cur_col"
        sleep 0.06 2>/dev/null

        for ((i=1; i<=len; i++)); do
            sub="${text:0:i}"
            printf "\r\033[1A"
            printf "\033#3%b %s%b█\033[0m\033[K\n\r" "$top_col" "$sub" "$cur_col"
            printf "\033#4%b %s%b█\033[0m\033[K" "$bot_col" "$sub" "$cur_col"
            sleep "$delay" 2>/dev/null
        done

        # 末尾短暂停留后清除模拟光标并恢复单倍宽
        sleep 0.08 2>/dev/null
        printf "\r\033[1A"
        printf "\033#3%b %s\033[0m\033[K\n\r" "$top_col" "$text"
        printf "\033#4%b %s\033[0m\033[K\n\033#5" "$bot_col" "$text"
    else
        printf "\r  %b%s\033[0m%b█\033[0m\033[K" "$fb_style" "$fb_pad" "$cur_col"
        sleep 0.06 2>/dev/null

        for ((i=1; i<=len; i++)); do
            sub="${text:0:i}"
            printf "\r  %b%s%s\033[0m%b█\033[0m\033[K" "$fb_style" "$fb_pad" "$sub" "$cur_col"
            sleep "$delay" 2>/dev/null
        done

        sleep 0.08 2>/dev/null
        printf "\r  %b%s%s%s\033[0m\033[K\n" "$fb_style" "$fb_pad" "$text" "$fb_pad"
    fi
    printf "\033[?25h"
}

# 主屏退出横幅绘制 (自动适配 DECDHL 双高双宽双色渐变 / 单倍彩色降级，并带逐字打出动效)
draw_exit_banner() {
    local title="$1"
    local top_col="$2"
    local bot_col="$3"
    local rule_col="$4"

    printf "\n"
    printf "%b════════════════════════════════════════════════════════════════════════════\033[0m\n" "$rule_col"
    draw_decdhl_typewriter "$title" "$top_col" "$bot_col" "$bot_col" "0.03"
    printf "  \033[38;5;248mOpenGNB Configuration Output (%s)\033[0m\n" "$GNB_CONFIG_VER"
    printf "%b════════════════════════════════════════════════════════════════════════════\033[0m\n" "$rule_col"
}

# 主屏安全警示标题绘制 (DECDHL 亮红->深红逐字打出 / 单倍 TUI 深红底徽章降级)
draw_exit_sec_title() {
    local sec_delay="0.03"
    if (( ${#T_EXIT_SEC_TITLE} <= 8 )); then
        sec_delay="0.055"
    fi
    [ -t 1 ] && sleep 0.12 2>/dev/null
    draw_decdhl_typewriter "$T_EXIT_SEC_TITLE" "\033[1;38;5;203m" "\033[1;38;5;196m" "\033[1;38;5;255m\033[48;5;124m" "$sec_delay" " "
}

# 退出 TUI 并在主屏打印本次产出真实路径摘要与密钥安全保管警告 (避免 80 列 TUI 内长路径破框)
gnb_config_exit() {
    tui_leave
    local sec_line1=""
    printf -v sec_line1 "$T_EXIT_SEC_LINE1" "$GNB_CONF_DIR"

    if (( ${FORM_CONFIG_STEP4_EVER_GENERATED:-0} || ${FORM_CONFIG_STEP4_IS_DONE:-0} )); then
        local max_id=$(( 1000 + ${GNB_CFG_NODE_NUM:-3} ))
        draw_exit_banner "OpenGNB Ready!" "\033[1;38;5;253m" "\033[1;38;5;75m" "\033[38;5;75m"
        printf "  \033[38;5;75mConfig Dir\033[38;5;245m  : \033[38;5;255m%s\033[0m\n" "$GNB_CONF_DIR"
        printf "  \033[38;5;75mKeys Dir\033[38;5;245m    : \033[38;5;255m%s/staging/keys\033[0m\n" "$GNB_CONF_DIR"
        if [ -n "${GNB_LAST_KEY_BACKUP:-}" ]; then
            printf "  \033[38;5;75mKey Backup\033[38;5;245m  : \033[38;5;255m%s\033[0m\n" "$GNB_LAST_KEY_BACKUP"
        fi
        printf "  \033[38;5;75mNode Packs\033[38;5;245m  : \033[38;5;255m%s/1001 ~ %d\033[0m\n" "$GNB_CONF_DIR" "$max_id"
        printf "  \033[38;5;75mDeploy Doc\033[38;5;245m  : \033[38;5;255m%s/OpenGNB_DEPLOY.md\033[0m\n" "$GNB_CONF_DIR"
        printf "\033[38;5;244m────────────────────────────────────────────────────────────────────────────\033[0m\n"
        draw_exit_sec_title
        printf "  \033[1;38;5;210m%s\033[0m\n" "$sec_line1"
        printf "  \033[38;5;217m%s\033[0m\n" "$T_EXIT_SEC_LINE2"
        printf "\033[38;5;75m════════════════════════════════════════════════════════════════════════════\033[0m\n\n"
    elif (( ${FORM_CONFIG_STEP4_KEYS_TOUCHED:-0} || ${GNB_KEYS_HAS_ANY_FILE:-0} || ${GNB_KEYS_TOTAL:-0} > 0 )); then
        draw_exit_banner "OpenGNB Keys Ready" "\033[1;38;5;253m" "\033[1;38;5;75m" "\033[38;5;75m"
        printf "  \033[38;5;75mKeys Dir\033[38;5;245m    : \033[38;5;255m%s/staging/keys\033[0m\n" "$GNB_CONF_DIR"
        if [ -n "${GNB_LAST_KEY_BACKUP:-}" ]; then
            printf "  \033[38;5;75mKey Backup\033[38;5;245m  : \033[38;5;255m%s\033[0m\n" "$GNB_LAST_KEY_BACKUP"
        fi
        printf "\033[38;5;244m────────────────────────────────────────────────────────────────────────────\033[0m\n"
        draw_exit_sec_title
        printf "  \033[1;38;5;210m%s\033[0m\n" "$sec_line1"
        printf "  \033[38;5;217m%s\033[0m\n" "$T_EXIT_SEC_LINE2"
        printf "\033[38;5;75m════════════════════════════════════════════════════════════════════════════\033[0m\n\n"
    fi
    exit 0
}

# 主屏开场标题动效: 仅清空屏幕中央数行，逐字显示双高双宽 "OpenGNB" 与 GitHub 地址，随后标题颜色渐变并停留 1 秒
# 设置环境变量 GNB_NO_SPLASH=1 可跳过开场动效，便于调试
draw_splash_intro() {
    if (( ${GNB_NO_SPLASH:-0} )) || [ ! -t 1 ]; then
        return 0
    fi

    local title="OpenGNB"
    local url="https://github.com/opengnb/opengnb"
    local title_len=${#title}
    local url_len=${#url}
    local cols="${COLUMNS:-80}"
    local lines="${LINES:-24}"
    local mid_y=$(( lines / 2 ))
    local cur_col="\033[38;5;255m"
    local url_col="\033[38;5;117m"
    local url_pad_n=$(( (cols - url_len) / 2 ))
    local url_pad=""
    local r i sub f

    (( url_pad_n < 0 )) && url_pad_n=0
    if (( url_pad_n > 0 )); then
        printf -v url_pad "%*s" "$url_pad_n" ""
    fi

    # 保存进入开场动效前的主屏原始光标位置 (DECSC)，动效结束后恢复再切入副屏
    printf "\0337"

    if (( ${TUI_HEADER_DOUBLE:-0} )); then
        # DECDHL 模式: 仅清空屏幕中央 5 行 (上留白 + 标题上半 + 标题下半 + URL + 下留白)
        local y0=$(( mid_y - 2 ))
        (( y0 + 4 > lines )) && y0=$(( lines - 4 ))
        (( y0 < 1 )) && y0=1

        for ((r=y0; r<=y0+4; r++)); do
            printf "\033[%d;1H\033#5\033[0m\033[2K" "$r"
        done

        local half_cols=$(( cols / 2 ))
        local title_pad_n=$(( (half_cols - title_len) / 2 ))
        local title_pad=""
        (( title_pad_n < 0 )) && title_pad_n=0
        if (( title_pad_n > 0 )); then
            printf -v title_pad "%*s" "$title_pad_n" ""
        fi

        local t_top="\033[1;38;5;253m"
        local t_bot="\033[1;38;5;75m"

        # 1. 逐字显示双高双宽 "OpenGNB" (上亮白 / 下天蓝，带 2x2 实心块模拟光标)
        printf "\033[%d;1H\033#3%s%b█\033[0m\033[K" $((y0 + 1)) "$title_pad" "$cur_col"
        printf "\033[%d;1H\033#4%s%b█\033[0m\033[K" $((y0 + 2)) "$title_pad" "$cur_col"
        sleep 0.08 2>/dev/null

        for ((i=1; i<=title_len; i++)); do
            sub="${title:0:i}"
            printf "\033[%d;1H\033#3%s%b%s%b█\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_top" "$sub" "$cur_col"
            printf "\033[%d;1H\033#4%s%b%s%b█\033[0m\033[K" $((y0 + 2)) "$title_pad" "$t_bot" "$sub" "$cur_col"
            sleep 0.065 2>/dev/null
        done

        sleep 0.08 2>/dev/null
        printf "\033[%d;1H\033#3%s%b%s\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_top" "$title"
        printf "\033[%d;1H\033#4%s%b%s\033[0m\033[K" $((y0 + 2)) "$title_pad" "$t_bot" "$title"

        # 2. 下一行正常字体居中逐字显示淡天蓝色项目地址
        printf "\033[%d;1H\033#5%s%b█\033[0m\033[K" $((y0 + 3)) "$url_pad" "$cur_col"
        sleep 0.06 2>/dev/null

        for ((i=1; i<=url_len; i++)); do
            sub="${url:0:i}"
            printf "\033[%d;1H\033#5%s%b%s%b█\033[0m\033[K" $((y0 + 3)) "$url_pad" "$url_col" "$sub" "$cur_col"
            sleep 0.022 2>/dev/null
        done

        sleep 0.06 2>/dev/null
        printf "\033[%d;1H\033#5%s%b%s\033[0m\033[K" $((y0 + 3)) "$url_pad" "$url_col" "$url"

        # 3. 地址显示完毕后短暂停顿，将 "OpenGNB" 上下亮白/天蓝颜色来回翻转 6 次并定格于上亮白/下天蓝
        sleep 0.15 2>/dev/null
        for ((f=1; f<=6; f++)); do
            if (( f % 2 == 1 )); then
                printf "\033[%d;1H\033#3%s%b%s\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_bot" "$title"
                printf "\033[%d;1H\033#4%s%b%s\033[0m\033[K" $((y0 + 2)) "$title_pad" "$t_top" "$title"
            else
                printf "\033[%d;1H\033#3%s%b%s\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_top" "$title"
                printf "\033[%d;1H\033#4%s%b%s\033[0m\033[K" $((y0 + 2)) "$title_pad" "$t_bot" "$title"
            fi
            sleep 0.15 2>/dev/null
        done

        # 4. 定格停留 1.2 秒后恢复主屏原始光标位置 (DECRC)，再进入副屏 TUI
        sleep 1.2 2>/dev/null
        printf "\0338\033[0m"
    else
        # 单倍字体降级模式: 仅清空屏幕中央 4 行 (上留白 + 标题 + URL + 下留白)
        local y0=$(( mid_y - 2 ))
        (( y0 + 3 > lines )) && y0=$(( lines - 3 ))
        (( y0 < 1 )) && y0=1

        for ((r=y0; r<=y0+3; r++)); do
            printf "\033[%d;1H\033[0m\033[2K" "$r"
        done

        local title_pad_n=$(( (cols - title_len) / 2 ))
        local title_pad=""
        (( title_pad_n < 0 )) && title_pad_n=0
        if (( title_pad_n > 0 )); then
            printf -v title_pad "%*s" "$title_pad_n" ""
        fi

        local t_wht="\033[1;38;5;253m"
        local t_blu="\033[1;38;5;75m"

        # 1. 逐字显示居中 "OpenGNB"
        printf "\033[%d;1H%s%b█\033[0m\033[K" $((y0 + 1)) "$title_pad" "$cur_col"
        sleep 0.08 2>/dev/null

        for ((i=1; i<=title_len; i++)); do
            sub="${title:0:i}"
            printf "\033[%d;1H%s%b%s%b█\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_wht" "$sub" "$cur_col"
            sleep 0.065 2>/dev/null
        done

        sleep 0.08 2>/dev/null
        printf "\033[%d;1H%s%b%s\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_wht" "$title"

        # 2. 下一行居中逐字显示淡天蓝色项目地址
        printf "\033[%d;1H%s%b█\033[0m\033[K" $((y0 + 2)) "$url_pad" "$cur_col"
        sleep 0.06 2>/dev/null

        for ((i=1; i<=url_len; i++)); do
            sub="${url:0:i}"
            printf "\033[%d;1H%s%b%s%b█\033[0m\033[K" $((y0 + 2)) "$url_pad" "$url_col" "$sub" "$cur_col"
            sleep 0.022 2>/dev/null
        done

        sleep 0.06 2>/dev/null
        printf "\033[%d;1H%s%b%s\033[0m\033[K" $((y0 + 2)) "$url_pad" "$url_col" "$url"

        # 3. 亮白与天蓝交替翻转 6 次并定格于天蓝
        sleep 0.15 2>/dev/null
        for ((f=1; f<=6; f++)); do
            if (( f % 2 == 1 )); then
                printf "\033[%d;1H%s%b%s\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_wht" "$title"
            else
                printf "\033[%d;1H%s%b%s\033[0m\033[K" $((y0 + 1)) "$title_pad" "$t_blu" "$title"
            fi
            sleep 0.15 2>/dev/null
        done

        # 4. 定格停留 1.2 秒后恢复主屏原始光标位置 (DECRC)，再进入副屏 TUI
        sleep 1.2 2>/dev/null
        printf "\0338\033[0m"
    fi
}

# 引入各 Form 界面模块
source "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_step0.sh"
source "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_step1.sh"
source "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_step2.sh"
source "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_step3.sh"
source "${GNB_CONFIG_SCRIPT_DIR}/gnb_form_config_step4.sh"

RECT0_W=80
RECT0_H=24
RECT0_X=1
RECT0_Y=1

# ---------- 主向导调度引擎 ----------
main() {
    tui_enter
    if [ -z "$TUI_HEADER_DOUBLE" ]; then
        # 未知终端执行半宽换行探测时临时借用副屏，避免影响主屏第 1 行原有内容
        local _need_alt_probe=1
        if [ -n "$TUI_TERM_DECDHL" ] || [ -n "${TMUX:-}" ] || [ -n "${STY:-}" ] || [ -n "${VTE_VERSION:-}" ] || \
           [[ "${TERM:-}" == "linux" ]] || [[ "${TERM:-}" == "dumb" ]] || \
           [[ "${TERM_PROGRAM:-}" == "Apple_Terminal" ]] || [ -n "${WT_SESSION:-}" ] || [ -n "${KONSOLE_VERSION:-}" ]; then
            _need_alt_probe=0
        fi
        if (( _need_alt_probe )); then
            tui_alt_screen 1
        fi
        detect_term_decdhl
        if (( _need_alt_probe )); then
            tui_alt_screen 0
        fi
        TUI_HEADER_DOUBLE=$TUI_TERM_DECDHL
        declare -F log_info >/dev/null && log_info "TUI_HEADER_DOUBLE=$TUI_HEADER_DOUBLE"
    fi

    draw_splash_intro

    tui_alt_screen 1
    tui_mouse "$APP_INIT_MOUSE"
    if (( TUI_MOUSE_ENABLED )); then
        T0_BTN_MOUSE="$T0_BTN_MOUSE_ON"
    else
        T0_BTN_MOUSE="$T0_BTN_MOUSE_OFF"
    fi

    local current_step=0
    local step_ret=0

    while true; do
        case "$current_step" in
            0)
                # Step 0: 欢迎动效与语言切换
                form_config_step0_init
                form_config_step0_loop
                step_ret=$?
                if (( step_ret == 0 )); then
                    current_step=1 # 进入 Step 1
                else
                    tui_leave; exit 0
                fi
                ;;
            1)
                # Step 1: 节点数量与子网掩码规划 (route.conf) - 纯数据收集
                form_config_step1_init
                form_config_step1_loop
                step_ret=$?
                if (( step_ret == 0 )); then
                    current_step=2 # 进入 Step 2
                elif (( step_ret == 2 )); then
                    current_step=0 # 返回 Step 0
                else
                    tui_leave; exit 0
                fi
                ;;
            2)
                # Step 2: Index 节点寻址配置 (address.conf) - 纯数据收集
                form_config_step2_init
                form_config_step2_loop
                step_ret=$?
                if (( step_ret == 0 )); then
                    current_step=3 # 进入 Step 3
                elif (( step_ret == 2 )); then
                    current_step=1 # 返回 Step 1
                else
                    tui_leave; exit 0
                fi
                ;;
            3)
                # Step 3: 节点运行参数与调优选项 (node.conf)
                form_config_step3_init
                form_config_step3_loop
                step_ret=$?
                if (( step_ret == 0 )); then
                    current_step=4 # 进入 Step 4
                elif (( step_ret == 2 )); then
                    current_step=2 # 返回 Step 2
                else
                    tui_leave; exit 0
                fi
                ;;
            4)
                # Step 4: 总览核对、密钥管理与最终配置输出
                form_config_step4_init
                form_config_step4_loop
                step_ret=$?
                if (( step_ret == 2 )); then
                    current_step=3 # 返回 Step 3
                else
                    gnb_config_exit
                fi
                ;;
            *)
                tui_leave; exit 0
                ;;
        esac
    done
}

main "$@"
