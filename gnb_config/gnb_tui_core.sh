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

# gnb_tui_core.sh ver 1.0

# ---------- 全局配置 ----------
LINES=24;
COLUMNS=80;
RESIZE_FLAG=1;
REFRESH_FLAG=0;
REFRESH_UI_FLAG=0;

# 终端运行时状态机标记 (初始均为 0, 由 tui_enter 仅建立基础环境, 副屏与鼠标均按需显式开启):
# - TUI_TERM_ACTIVE       : 0=当前处于普通 CLI 模式, 1=当前已处于 TUI 终端接管模式 (防止重入覆盖原始 stty)
# - TUI_ALT_SCREEN_ACTIVE : 0=当前处于主屏幕, 1=当前已切入副屏幕 (\033[?1049h)
# - TUI_MOUSE_ENABLED     : 0=当前未开启鼠标追踪, 1=当前已开启 SGR 鼠标追踪 (\033[?1003h\033[?1006h)
# - TUI_ORIG_STTY         : 进入 TUI 前通过 stty -g 保存的原始终端行规程, 离开时精确还原
TUI_TERM_ACTIVE=0
TUI_ALT_SCREEN_ACTIVE=0
TUI_MOUSE_ENABLED=0
TUI_ORIG_STTY=""
TUI_TERM_DECDHL="${TUI_TERM_DECDHL:-}"        # 1=支持VT100双宽双高行(DECDHL), 0=不支持, 留空=未探测


#重复字符串缓冲区,方便画线,填充,由 repeat_str() 修改
REPEAT_STR_OUT=""

# 通用组件属性位掩码 (与 gnb_tui_attrib.h 一致)
TUI_ATTRIB_RO=1          # 0x01: 只读 (导航跳过、点击不聚焦、无高亮)
TUI_ATTRIB_RW=2          # 0x02: 可读写/可交互 (FIELD 键盘获焦先进入 SELECTED, 按 Enter 进/退 EDITING; 鼠标点击直接进 EDITING)
TUI_ATTRIB_RW_FOCUS=4    # 0x04: 获焦即输入 (FIELD 获焦立即进入 EDITING, 按 Enter/ESC 退回 SELECTED)

# 组件运行时聚焦/输入状态
TUI_FOCUS_NONE=0         # 未聚焦
TUI_FOCUS_SELECTED=1     # 选中浏览态 (高亮显示, 隐藏输入光标)
TUI_FOCUS_EDITING=2      # 输入编辑态 (仅 FIELD: 显示输入光标并接管字符录入)
TUI_FOCUS_HOVER=3        # 鼠标悬停态 (纯视觉反馈, 不抢占键盘焦点)

# 字段 (FIELD: 数据录入与展示)
declare -a FIELD_X          # 字段相对于对话框的列偏移
declare -a FIELD_Y          # 字段相对于对话框的行偏移
declare -a FIELD_W          # 字段宽度（字符数）
declare -a FIELD_MAX        # 最大可输入字符数
declare -a FIELD_TEXT       # 当前字段中的文本内容
declare -a FIELD_ATTRIB     # 属性位掩码 (TUI_ATTRIB_RO / TUI_ATTRIB_RW / TUI_ATTRIB_RW_FOCUS)
declare -a FIELD_FOCUSED    # 运行时聚焦状态 (TUI_FOCUS_NONE / TUI_FOCUS_SELECTED / TUI_FOCUS_EDITING)
declare -a FIELD_TAG        # 预留标签(由应用层自定义分组/分类/元数据)

# 贴片 (TILE: 按钮、开关选单、卡片项、状态展示片等)
declare -a TILE_X           # 贴片相对于对话框的列偏移
declare -a TILE_Y           # 贴片相对于对话框的行偏移
declare -a TILE_W           # 贴片宽度（字符数）
declare -a TILE_TEXT        # 贴片文本内容
declare -a TILE_ATTRIB      # 属性位掩码 (TUI_ATTRIB_RO / TUI_ATTRIB_RW)
declare -a TILE_FOCUSED     # 运行时聚焦状态 (TUI_FOCUS_NONE / TUI_FOCUS_SELECTED / TUI_FOCUS_HOVER)
declare -a TILE_TAG         # 预留标签(由应用层自定义分组/分类/元数据)

FIELD_COUNT=0      # FIELD 组件数量
TILE_COUNT=0       # TILE 组件数量

# 以下状态由 read_stdin() handle_mouse_event() parse_mouse_event() handle_key_event() 控制
EVENT_TYPE="none";

KEY_KIND="";  # "text" 可打印文本（完整UTF8字符：字母、数字、中文、符号、emoji）
              # "control" 控制按键：ESC、Tab、Enter、BS、方向键、F1~F12、Home/End、Ins/Del、Alt+X

KEY="";

MOUSE_BTN="";
MOUSE_X="";
MOUSE_Y="";
MOUSE_STATE="";
FIELD_FOCUS_ID=0   # 当前获得焦点的 FIELD 组件 ID (0表示无焦点)
TILE_FOCUS_ID=0    # 当前获得焦点的 TILE 组件 ID (0表示无焦点)
TILE_HOVER_ID=0    # FIELD 编辑态下鼠标悬停的 TILE ID (0表示无悬停, 仅视觉反馈, 不抢占焦点)
# ---------- 全局配置 ----------

# ---------- 终端模式状态机与生命周期控制 ----------
# 设计约定:
# 1. tui_enter() 与 tui_leave() 为对称的终端模式切换原语 (均不终止进程), 支持在运行期反复:
#      普通 CLI ──tui_enter──> TUI 接管态 ──tui_leave──> 临时 CLI (如 vi / 子 Shell) ──tui_enter──> 返回 TUI
#    应用层如需结束整个脚本, 只需显式执行 tui_leave; exit 0 (或直接 exit 0 由 EXIT 钩子自动清理).
# 2. tui_enter() 只负责终端基础接管 (保存原始 stty、关闭回显/规范模式、隐藏光标、关闭自动换行、开启 DECCKM、
#    获取窗口尺寸与挂载信号), 既不自动进入副屏, 也不自动开启鼠标追踪; 调用方按需显式调用 tui_alt_screen / tui_mouse.
# 3. 副屏进退控制必须经过状态位 TUI_ALT_SCREEN_ACTIVE 保护:
#    - \033[?1049h 会先在主屏执行 DECSC 保存光标再切入副屏: 若重复发送, 会把副屏坐标覆盖进保存槽位;
#    - \033[?1049l 会切回主屏并执行 DECRC 恢复保存的光标: 若主屏程序从未进入副屏却在离开时发送 1049l,
#      终端会将光标跳回历史保存点(通常为左上角 1,1), 破坏主屏刚输出的进度条或文本.
# 4. 鼠标追踪控制通过 TUI_MOUSE_ENABLED 记录实时状态, 关闭时同步清理残留的 TILE_HOVER_ID 悬停高亮.

# 终端副屏幕进退控制 (参数: 1=进入副屏, 0=退出副屏切回主屏)
tui_alt_screen() {
    local enable="${1:-0}"
    if (( enable )); then
        if (( ! TUI_ALT_SCREEN_ACTIVE )); then
            printf '\033[?1049h'
            TUI_ALT_SCREEN_ACTIVE=1
        fi
    else
        if (( TUI_ALT_SCREEN_ACTIVE )); then
            printf '\033[?1049l'
            TUI_ALT_SCREEN_ACTIVE=0
        fi
    fi
}

# 终端 SGR 鼠标追踪控制 (参数: 1=开启 1003h+1006h 移动与按键上报, 0=关闭上报并清理悬停状态)
tui_mouse() {
    local enable="${1:-0}"
    if (( enable )); then
        TUI_MOUSE_ENABLED=1
        printf '\033[?1003h\033[?1006h'
    else
        TUI_MOUSE_ENABLED=0
        printf '\033[?1000l\033[?1002l\033[?1003l\033[?1005l\033[?1006l\033[?1015l\033[?1016l'
        if (( TILE_HOVER_ID > 0 )); then
            if (( TILE_HOVER_ID != TILE_FOCUS_ID )); then
                TILE_FOCUSED[$TILE_HOVER_ID]=$TUI_FOCUS_NONE
            fi
            TILE_HOVER_ID=0
        fi
    fi
}

# 清空标准输入中迟到的鼠标或转义序列字节 (约 0.1 秒窗口, 防止残留字符回显到 Shell 或外部编辑器)
_tui_drain_input() {
    local _drain_junk
    if (( BASH_VERSINFO[0] >= 4 )); then
        while IFS= read -t 0.1 -r -n 4096 -d '' _drain_junk; do :; done
    elif stty -echo -icanon min 0 time 1 2>/dev/null; then
        # Bash 3.2 的 read -t 仅接受整数秒且 read -n 会覆写 VMIN=1;
        # 使用 POSIX stty min 0 time 1 (0.1 秒超时) 配合 dd 清空, 兼顾安全性与切出速度
        local _n
        while true; do
            _n=$(dd bs=4096 count=1 2>/dev/null | wc -c)
            _n=$(( _n + 0 ))
            (( _n == 0 )) && break
        done
    else
        while IFS= read -t 1 -r -n 4096 -d '' _drain_junk; do :; done
    fi
}

# 内部退出保护钩子 (仅在脚本退出时仍处于 TUI 接管态的情况下补调 tui_leave)
_tui_on_exit() {
    trap - EXIT
    if (( TUI_TERM_ACTIVE )); then
        tui_leave
    fi
}

# 内部中断信号保护钩子 (INT/TERM 触发时还原终端并按标准信号码退出)
_tui_on_signal() {
    local code="${1:-130}"
    trap - EXIT INT TERM WINCH
    if (( TUI_TERM_ACTIVE )); then
        tui_leave
    fi
    exit "$code"
}

# 进入 TUI 终端接管模式 (幂等, 可在 tui_leave 后反复调用以重返 TUI)
tui_enter() {
    if (( TUI_TERM_ACTIVE )); then
        return 0
    fi

    # 1. 保存宿主终端原始行规程, 再切换至无回显非规范模式
    TUI_ORIG_STTY="$(stty -g 2>/dev/null)"
    stty -echo -icanon

    # 2. 隐藏光标、关闭自动换行 (DECAWM)、开启应用光标键模式 (DECCKM)
    printf '\033[?25l\033[?7l\033[?1h'

    TUI_TERM_ACTIVE=1

    # 3. 获取当前终端尺寸 (从外部 CLI / vi 返回时自动更新期间发生的窗口缩放).
    #    此处刻意保留 RESIZE_FLAG 不清零, 以便依赖初始 RESIZE_FLAG=1 触发首帧或返回后重绘的下游脚本继续正常工作.
    get_term_size

    # 4. 挂载窗口缩放与异常退出保护信号
    trap 'RESIZE_FLAG=1' WINCH
    trap '_tui_on_signal 130' INT
    trap '_tui_on_signal 143' TERM
    trap '_tui_on_exit' EXIT
}

# 离开 TUI 模式并完整还原终端为普通 CLI 环境 (幂等, 仅 return 不退出进程)
tui_leave() {
    if (( ! TUI_TERM_ACTIVE )); then
        return 0
    fi

    # 1. 先卸载 WINCH/INT/TERM 信号, 避免外部子程序 (如 vi / 子 Shell) 运行期间被父脚本信号干扰
    trap - WINCH INT TERM

    # 2. 关闭鼠标上报与 DECCKM (即使应用未显式开鼠标, 也防御子程序意外开启鼠标模式)
    tui_mouse 0
    printf '\033[?1l'

    # 3. 清空标准输入内滞留的转义序列字节
    _tui_drain_input

    # 4. 仅当曾进入过副屏 (TUI_ALT_SCREEN_ACTIVE == 1) 时才发送 1049l 切回主屏, 保护主屏程序光标位置
    tui_alt_screen 0

    # 5. 恢复光标显示、自动换行、默认文本属性、默认背景色与宿主原始 stty
    printf '\033[?25h\033[?7h\033[0m\033]111;\033\\'
    if [ -n "$TUI_ORIG_STTY" ]; then
        stty "$TUI_ORIG_STTY" 2>/dev/null || stty sane 2>/dev/null
    else
        stty sane 2>/dev/null
    fi

    TUI_TERM_ACTIVE=0
    return 0
}

moveyx() {
    local y="$1"
    local x="$2"
    [[ $y =~ ^[0-9]+$ ]] || return;
    [[ $x =~ ^[0-9]+$ ]] || return;
    printf "\033[%d;%dH" "$y" "$x"
}

rect_moveyx() {
    local in_y=$1;
    local in_x=$2;
    [[ $in_y =~ ^[0-9]+$ ]] || return;
    [[ $in_x =~ ^[0-9]+$ ]] || return;
    printf "\033[%d;%dH" "$((RECT0_Y + in_y))" "$((RECT0_X + in_x))"
}

curses() {
    local opt="$1"
    if (( opt == 0 )); then
        #隐藏光标
        printf "\033[?25l"
    else
        #显示光标
        printf "\033[?25h"
        return
    fi
}

get_term_size() {
    local sz
    if sz=$(stty size 2>/dev/null) && [ -n "$sz" ]; then
        LINES="${sz% *}"
        COLUMNS="${sz#* }"
        if (( LINES > 0 && COLUMNS > 0 )); then
            return 0
        fi
    fi
    local char reply=""
    printf '\033[18t'
    if read -rsn1 -t 1 char; then
        reply+="$char"
        while [[ $char != "t" ]] && [ ${#reply} -lt 30 ]; do
            if read -rsn1 -t 1 char; then
                reply+="$char"
            else
                break
            fi
        done
        if [[ $reply =~ $'\033'\[8\;([0-9]+)\;([0-9]+)t ]]; then
            LINES="${BASH_REMATCH[1]}"
            COLUMNS="${BASH_REMATCH[2]}"
            return 0
        fi
    fi
    LINES=24
    COLUMNS=80
}

# 探测终端是否支持 VT100 双宽双高行 (DECDHL: \033#3 / \033#4)
# 优先级: 外部显式指定 TUI_TERM_DECDHL=0|1 > 环境变量快路径 > 副屏实时探测 (DA2 + 半宽换行)
# 需在 tui_enter 与 tui_alt_screen 1 之后按需调用 (已处于副屏且 stty -echo -icanon)
# 结果写入全局 TUI_TERM_DECDHL (1=支持, 0=不支持)，返回码 0=支持, 1=不支持
detect_term_decdhl() {
    # 0. 外部显式指定时直接遵从
    if [ -n "$TUI_TERM_DECDHL" ]; then
        (( TUI_TERM_DECDHL == 1 ))
        return $?
    fi

    # 1a. 明确不支持的复用器与终端 (0ms 快路径)
    if [ -n "${TMUX:-}" ] || [ -n "${STY:-}" ] || [ -n "${VTE_VERSION:-}" ]; then
        TUI_TERM_DECDHL=0
        return 1
    fi

    case "${TERM:-}" in
        linux|dumb)
            TUI_TERM_DECDHL=0
            return 1
            ;;
    esac

    # 1b. 明确支持的系统自带默认终端 (0ms 快路径)
    if [[ "${TERM_PROGRAM:-}" == "Apple_Terminal" ]] || [ -n "${WT_SESSION:-}" ] || [ -n "${KONSOLE_VERSION:-}" ]; then
        TUI_TERM_DECDHL=1
        return 0
    fi

    # 2. 后备副屏实时探测 (覆盖 WSL / SSH / Docker / 未知 Linux 终端)
    local ch reply=""
    printf '\033[>c'
    while IFS= read -rsn1 -t 1 ch; do
        reply+="$ch"
        if [[ "$ch" == "c" ]] || [ ${#reply} -ge 32 ]; then
            break
        fi
    done

    # 2a. DA2 指纹: macOS Terminal.app ([>1;95;0c) 直接判支持; VTE/screen/tmux 直接判不支持
    case "$reply" in
        *"[>1;95;0c"*)
            TUI_TERM_DECDHL=1
            return 0
            ;;
        *"[>61;"*|*"[>65;"*|*"[>83;"*|*"[>84;"*)
            TUI_TERM_DECDHL=0
            return 1
            ;;
    esac

    # 2b. VT100 半宽自动换行探测: 写 COLUMNS/2 + 2 个空格后查光标行号 (row >= 2 表示真实折半)
    local cols="${COLUMNS:-80}"
    if ! [[ $cols =~ ^[0-9]+$ ]] || (( cols < 40 )); then
        TUI_TERM_DECDHL=0
        return 1
    fi

    local probe_len=$(( cols / 2 + 2 ))
    local sp=""
    printf -v sp "%*s" "$probe_len" ""
    printf '\033[?7h\033[1;1H\033#3%s\033[6n' "$sp"

    reply=""
    while IFS= read -rsn1 -t 1 ch; do
        reply+="$ch"
        if [[ "$ch" == "R" ]] || [ ${#reply} -ge 32 ]; then
            break
        fi
    done

    # 恢复第 1 行为单宽并还原 tui_enter 的关闭自动换行模式 (DECAWM off)
    printf '\033[1;1H\033#5\033[?7l'

    if [[ $reply =~ \[([0-9]+)\;([0-9]+)R ]]; then
        local row="${BASH_REMATCH[1]}"
        if (( row >= 2 )); then
            TUI_TERM_DECDHL=1
            return 0
        fi
    fi

    TUI_TERM_DECDHL=0
    return 1
}

# ---------- 鼠标事件解析 ----------
# 解析 SGR 鼠标事件序列（如 "0;10;20M"），填充全局 MOUSE_* 变量
# 参数 seq：不包含 '<' 的鼠标事件体（例如 "0;10;20M"）
parse_mouse_event() {
    local seq="$1"
    local state="m"
    [[ "$seq" == *M ]] && state="M"   # 若以 M 结尾表示按下，否则为释放
    local data="${seq%[Mm]}"          # 去掉结尾的 M/m
    local btn x y
    IFS=';' read -r btn x y <<< "$data"
    MOUSE_BTN="$btn"; MOUSE_X="$x"; MOUSE_Y="$y"; MOUSE_STATE="$state"
}


# 返回值：0 表示读到事件，1 表示超时/事件被丢弃；事件信息写入全局
#         EVENT_TYPE / KEY_KIND/ KEY / MOUSE_* 变量。

read_stdin() {
    EVENT_TYPE="none"
    KEY=""
    KEY_KIND=""
    MOUSE_BTN=""; MOUSE_X=""; MOUSE_Y=""; MOUSE_STATE=""
    local ch
    # 读取第一个字符，超时1秒（macOS bash3.2兼容，不支持浮点数超时）
    if ! IFS= read -t 1 -r -n 1 -d '' ch; then
        EVENT_TYPE="timeout";
        return 1;
    fi
    if [[ "$ch" != $'\033' ]]; then
        # 普通非ESC字节，仅支持单字节ASCII；UTF8多字节暂不支持（会拆成单字节碎片）
        case "$ch" in
            $'\177'|$'\010')
                KEY="BACKSPACE";
                KEY_KIND="control";
                ;;
            $'\011')
                KEY="TAB";
                KEY_KIND="control";
                ;;
            $'\012'|$'\015')
                KEY="ENTER";
                KEY_KIND="control";
                ;;
            *)
                KEY="$ch";
                KEY_KIND="text";
                ;;
        esac
        EVENT_TYPE="key";
        return 0;
    fi

    # 读到ESC，继续读取后续字节，判断SS3/CSI序列
    local ch2;
    if ! IFS= read -t 1 -r -n 1 -d '' ch2; then
        # ESC后面超时，判定为单独ESC按键
        KEY="ESC";
        EVENT_TYPE="key";
        KEY_KIND="control";
        return 0;
    fi
    if [[ "$ch2" == $'\033' ]]; then
        # 连续两个ESC，视为单独ESC按键
        KEY="ESC";
        EVENT_TYPE="key";
        KEY_KIND="control";
        return 0;
    fi
    if [[ "$ch2" == "O" ]]; then
        # SS3序列 ESC O x : DECCKM=ON(应用光标模式)
        # VT规范：SS3编码仅定义F1~F4，F5及以上不使用ESC O，走CSI序列ESC[xx~
        local ch3;
        if ! IFS= read -t 1 -r -n 1 -d '' ch3; then
            # SS3序列不完整，丢弃，不产生事件
            EVENT_TYPE="none";
            return 1;
        fi
        case "$ch3" in
            A) KEY="UP" ;;
            B) KEY="DOWN" ;;
            C) KEY="RIGHT" ;;
            D) KEY="LEFT" ;;
            H) KEY="HOME" ;;
            F) KEY="END" ;;
            P) KEY="F1" ;;
            Q) KEY="F2" ;;
            R) KEY="F3" ;;
            S) KEY="F4" ;;
            *)
                # ESC O +未知字符，当作Alt组合，control类型
                KEY="$ch2$ch3";
                EVENT_TYPE="key";
                KEY_KIND="control";
                return 0;
            ;;
        esac
        EVENT_TYPE="key";
        KEY_KIND="control";
        return 0;
    fi
    if [[ "$ch2" != '[' ]]; then
        # ESC + 普通字符，Alt+字符组合，归类control
        KEY="$ch2";
        EVENT_TYPE="key";
        KEY_KIND="control";
        return 0;
    fi
    # CSI 序列：ESC [ ...
    local body="" c="" csi_done=0;
    while (( ${#body} < 32 )) && IFS= read -t 1 -r -n 1 -d '' c; do
        body+="$c";
        if [[ "$c" == [a-zA-Z~@] ]]; then
            csi_done=1;
            break;
        fi
    done
    if (( ! csi_done )) || [[ -z "$body" ]]; then
        # CSI读取超时、超长或缺少终结符，残缺序列直接丢弃
        EVENT_TYPE="none";
        return 1;
    fi
    if [[ "${body:0:1}" == '<' ]]; then
        # SGR鼠标事件
        parse_mouse_event "${body:1}";
        EVENT_TYPE="mouse";
        return 0;
    fi

    case "$body" in
        A)  KEY="UP"       ;;
        B)  KEY="DOWN"     ;;
        C)  KEY="RIGHT"    ;;
        D)  KEY="LEFT"     ;;
        H)  KEY="HOME"     ;;
        F)  KEY="END"      ;;
        2~) KEY="INSERT"   ;;
        3~) KEY="DELETE"   ;;
        5~) KEY="PAGEUP"   ;;
        6~) KEY="PAGEDOWN" ;;
        15~) KEY="F5" ;;
        17~) KEY="F6" ;;
        18~) KEY="F7" ;;
        19~) KEY="F8" ;;
        20~) KEY="F9" ;;
        21~) KEY="F10" ;;
        23~) KEY="F11" ;;
        24~) KEY="F12" ;;
        *)
            # 无法识别的CSI，丢弃，不生成事件
            EVENT_TYPE="none";
            return 1;
            ;;
    esac
    EVENT_TYPE="key";
    KEY_KIND="control";
    return 0;
}

# 属性位掩码判定: 是否为只读组件 (0=只读, 1=可交互)
is_attrib_readonly() {
    local a="${1:-$TUI_ATTRIB_RW}"
    if (( (a & TUI_ATTRIB_RO) != 0 || (a & (TUI_ATTRIB_RW | TUI_ATTRIB_RW_FOCUS)) == 0 )); then
        return 0
    fi
    return 1
}

# 清除当前组件的聚焦状态
tui_clear_focus() {
    if (( FIELD_FOCUS_ID > 0 )); then
        FIELD_FOCUSED[$FIELD_FOCUS_ID]=$TUI_FOCUS_NONE
    fi
    if (( TILE_FOCUS_ID > 0 )); then
        TILE_FOCUSED[$TILE_FOCUS_ID]=$TUI_FOCUS_NONE
    fi
    if (( TILE_HOVER_ID > 0 )); then
        TILE_FOCUSED[$TILE_HOVER_ID]=$TUI_FOCUS_NONE
    fi
    FIELD_FOCUS_ID=0
    TILE_FOCUS_ID=0
    TILE_HOVER_ID=0
}

# 将焦点切换至指定 FIELD (第2参数 force_edit=1 时强制进入输入编辑态, 如鼠标点击)
tui_focus_field() {
    local idx="$1"
    local force_edit="${2:-0}"
    if is_attrib_readonly "${FIELD_ATTRIB[$idx]}"; then
        return 1
    fi
    tui_clear_focus
    FIELD_FOCUS_ID="$idx"
    local a="${FIELD_ATTRIB[$idx]:-$TUI_ATTRIB_RW}"
    if (( force_edit )) || (( (a & TUI_ATTRIB_RW_FOCUS) != 0 )); then
        FIELD_FOCUSED[$idx]=$TUI_FOCUS_EDITING
    else
        FIELD_FOCUSED[$idx]=$TUI_FOCUS_SELECTED
    fi
    return 0
}

# 将焦点切换至指定 TILE
tui_focus_tile() {
    local idx="$1"
    if is_attrib_readonly "${TILE_ATTRIB[$idx]}"; then
        return 1
    fi
    tui_clear_focus
    TILE_FOCUS_ID="$idx"
    TILE_FOCUSED[$idx]=$TUI_FOCUS_SELECTED
    return 0
}

# 判断当前是否正处于 FIELD 输入编辑态
tui_is_field_editing() {
    (( FIELD_FOCUS_ID > 0 && FIELD_FOCUSED[FIELD_FOCUS_ID] == TUI_FOCUS_EDITING ))
}

# 处理字段输入事件
handle_field() {
    local key="$KEY"
    local idx="$FIELD_FOCUS_ID"

    # 只读字段直接忽略键盘输入，按键交由外层
    if is_attrib_readonly "${FIELD_ATTRIB[$idx]}"; then
        return 1
    fi

    # 若外层直接设置了 FIELD_FOCUS_ID 而未同步 FIELD_FOCUSED，则按 attrib 自动补齐
    if (( FIELD_FOCUSED[idx] == TUI_FOCUS_NONE )); then
        local a="${FIELD_ATTRIB[$idx]:-$TUI_ATTRIB_RW}"
        if (( (a & TUI_ATTRIB_RW_FOCUS) != 0 )); then
            FIELD_FOCUSED[$idx]=$TUI_FOCUS_EDITING
        else
            FIELD_FOCUSED[$idx]=$TUI_FOCUS_SELECTED
        fi
    fi

    # 1. 选中浏览态 (SELECTED): 仅响应 Enter 切入输入编辑态，其余按键交由外层导航/快捷键
    if (( FIELD_FOCUSED[idx] == TUI_FOCUS_SELECTED )); then
        if [[ "$key" == "ENTER" ]]; then
            FIELD_FOCUSED[$idx]=$TUI_FOCUS_EDITING
            draw_field "$idx"
            curses 1
            return 0
        fi
        return 1
    fi

    # 2. 输入编辑态 (EDITING)
    case "$key" in
        BACKSPACE)
            FIELD_TEXT[$idx]="${FIELD_TEXT[$idx]%?}"
            draw_field "$idx"
            ;;
        ENTER|ESC)
            # 退出输入编辑态，退回选中浏览态并隐藏输入光标
            if (( TILE_HOVER_ID > 0 )); then
                local _old_hover=$TILE_HOVER_ID
                TILE_HOVER_ID=0
                TILE_FOCUSED[$_old_hover]=$TUI_FOCUS_NONE
                draw_tile "$_old_hover"
            fi
            FIELD_FOCUSED[$idx]=$TUI_FOCUS_SELECTED
            draw_field "$idx"
            curses 0
            ;;
        TAB|UP|DOWN)
            # 导航按键直接交由外层切换焦点
            return 1
            ;;
        *)
            # 单字符可打印 ASCII 白名单 (必须同时校验 KEY_KIND == "text"，防止 Alt+字符 写入)
            if [[ "$KEY_KIND" == "text" && ${#key} -eq 1 && "$key" =~ [[:print:]] && ${#FIELD_TEXT[$idx]} -lt ${FIELD_MAX[$idx]} ]]; then
                FIELD_TEXT[$idx]+="$key"
                draw_field "$idx"
            fi
            ;;
    esac
    return 0
}

# 处理底层键盘事件
# 返回值 0:当前键盘事件后续不需要处理,1:当前键盘事件需要由应用处理
handle_key_event() {
    local key="$KEY"
    local ret=1;
    # 字段拥有焦点时,进入字段事件处理
    if (( FIELD_FOCUS_ID > 0 )); then
        handle_field;
        ret=$?
        return $ret;
    fi
    case "$key" in
        ESC)
          ;;
    esac
    return $ret;
}

handle_mouse_event() {
    [[ "$MOUSE_BTN" =~ ^[0-9]+$ && "$MOUSE_X" =~ ^[0-9]+$ && "$MOUSE_Y" =~ ^[0-9]+$ ]] || return 0

    local idx x_start x_end y_start

    # 1. 鼠标移动 (SGR bit5=32 表示移动): 模式 B (混合单焦点)
    #    - FIELD 编辑态: 仅更新 TUI_FOCUS_HOVER (亮灰底黑字), 不抢焦点、不中断输入光标
    #    - 非编辑态: 移入可交互 TILE 直接切换唯一焦点 TUI_FOCUS_SELECTED (红底 + 联动提示行)
    if (( (MOUSE_BTN & 32) != 0 )); then
        local hit_tile=0
        for ((idx=1; idx<=TILE_COUNT; idx++)); do
            is_attrib_readonly "${TILE_ATTRIB[$idx]}" && continue
            x_start=$(( RECT0_X + TILE_X[idx] ))
            x_end=$(( RECT0_X + TILE_X[idx] + TILE_W[idx] ))
            y_start=$(( RECT0_Y + TILE_Y[idx] ))
            if (( MOUSE_Y == y_start && MOUSE_X >= x_start && MOUSE_X < x_end )); then
                hit_tile=$idx
                break
            fi
        done

        if tui_is_field_editing; then
            if (( TILE_HOVER_ID != hit_tile )); then
                if (( TILE_HOVER_ID > 0 && TILE_HOVER_ID != TILE_FOCUS_ID )); then
                    TILE_FOCUSED[$TILE_HOVER_ID]=$TUI_FOCUS_NONE
                fi
                TILE_HOVER_ID=$hit_tile
                if (( TILE_HOVER_ID > 0 )); then
                    TILE_FOCUSED[$TILE_HOVER_ID]=$TUI_FOCUS_HOVER
                fi
                REFRESH_UI_FLAG=1
            fi
        elif (( hit_tile > 0 )); then
            if (( TILE_FOCUS_ID != hit_tile || FIELD_FOCUS_ID != 0 || TILE_HOVER_ID != 0 )); then
                tui_focus_tile "$hit_tile"
                REFRESH_UI_FLAG=1
            fi
        elif (( TILE_HOVER_ID != 0 )); then
            if (( TILE_HOVER_ID != TILE_FOCUS_ID )); then
                TILE_FOCUSED[$TILE_HOVER_ID]=$TUI_FOCUS_NONE
            fi
            TILE_HOVER_ID=0
            REFRESH_UI_FLAG=1
        fi
        return 0
    fi

    # 2. 仅响应鼠标左键按下 (SGR: BTN=0, STATE=M)，忽略释放/右键/中键/滚轮
    if [[ "$MOUSE_STATE" != "M" || "$MOUSE_BTN" != "0" ]]; then
        return 0
    fi

    local PRE_FIELD_FOCUS_ID=${FIELD_FOCUS_ID}
    local PRE_TILE_FOCUS_ID=${TILE_FOCUS_ID}
    local PRE_TILE_HOVER_ID=${TILE_HOVER_ID}
    local PRE_FIELD_FOCUSED=0
    if (( FIELD_FOCUS_ID > 0 )); then
        PRE_FIELD_FOCUSED=${FIELD_FOCUSED[FIELD_FOCUS_ID]:-0}
    fi

    local hit_any=0

    # 2a. 扫描字段 (左键点击可编辑字段直接进入输入编辑态 TUI_FOCUS_EDITING)
    for ((idx=1; idx<=FIELD_COUNT; idx++)); do
        is_attrib_readonly "${FIELD_ATTRIB[$idx]}" && continue
        x_start=$(( RECT0_X + FIELD_X[idx] ))
        x_end=$(( RECT0_X + FIELD_X[idx] + FIELD_W[idx] ))
        y_start=$(( RECT0_Y + FIELD_Y[idx] ))
        if (( MOUSE_Y == y_start && MOUSE_X >= x_start && MOUSE_X < x_end )); then
            tui_focus_field "$idx" 1
            hit_any=1
            break
        fi
    done

    # 2b. 扫描贴片 (只读贴片 TUI_ATTRIB_RO 彻底忽略鼠标点击)
    if (( ! hit_any )); then
        for ((idx=1; idx<=TILE_COUNT; idx++)); do
            is_attrib_readonly "${TILE_ATTRIB[$idx]}" && continue
            x_start=$(( RECT0_X + TILE_X[idx] ))
            x_end=$(( RECT0_X + TILE_X[idx] + TILE_W[idx] ))
            y_start=$(( RECT0_Y + TILE_Y[idx] ))
            if (( MOUSE_Y == y_start && MOUSE_X >= x_start && MOUSE_X < x_end )); then
                tui_focus_tile "$idx"
                hit_any=1
                break
            fi
        done
    fi

    # 2c. 点击空白区域: 若当前 FIELD 处于 EDITING 编辑态，退回 SELECTED 浏览态并隐藏光标
    if (( ! hit_any )) && tui_is_field_editing; then
        FIELD_FOCUSED[$FIELD_FOCUS_ID]=$TUI_FOCUS_SELECTED
        if (( TILE_HOVER_ID > 0 )); then
            TILE_FOCUSED[$TILE_HOVER_ID]=$TUI_FOCUS_NONE
            TILE_HOVER_ID=0
        fi
    fi

    local CUR_FIELD_FOCUSED=0
    if (( FIELD_FOCUS_ID > 0 )); then
        CUR_FIELD_FOCUSED=${FIELD_FOCUSED[FIELD_FOCUS_ID]:-0}
    fi

    if (( PRE_FIELD_FOCUS_ID != FIELD_FOCUS_ID || PRE_TILE_FOCUS_ID != TILE_FOCUS_ID || PRE_TILE_HOVER_ID != TILE_HOVER_ID || PRE_FIELD_FOCUSED != CUR_FIELD_FOCUSED )); then
        REFRESH_UI_FLAG=1
    fi
}

# 依赖全局函数 repeat_str 与全局变量 REPEAT_STR_OUT
# repeat_str: 参数 len,char → 结果存入 REPEAT_STR_OUT
repeat_str() {
    local len="$1"
    local c="$2"
    local res=""
    if (( len <= 0 )) || [[ -z "$c" ]]; then
        REPEAT_STR_OUT=""
        return
    fi
    res="$c"
    while (( ${#res} < len )); do
        res+="$res"
    done
    res="${res:0:$len}"
    REPEAT_STR_OUT="$res"
}

# draw_line()
# 参数顺序: y x w
# 在 (y行,x列) 起点,向右绘制长度w的一行填充字符(默认空格)
# 复用全局 REPEAT_STR_OUT, 减少重复代码
draw_line() {
    local y="$1"
    local x="$2"
    local w="$3"
    local char="${4:- }" # 第4参数可选，填充字符，缺省空格

    if (( w <= 0 )); then
        return
    fi
    # 生成w个char
    repeat_str "$w" "$char"
    # CUP 定位到起点，输出整行字符串
    printf "\033[%d;%dH%s" "$y" "$x" "$REPEAT_STR_OUT"
}

# draw_boxa
# 参数顺序：y x w h [border_style]
# 原有调用 draw_box y x w h 自动使用单线风格，完全兼容旧代码
# border_style 支持：
#   single  : ╭─╮│╰─╯  细单线（默认）
#   double  : ╔═╗║╚═╝  粗双线
#   自定义6字符: "tl tr bl br h v" 例如 "┌┐└┘─│"
draw_boxa() {
    local y="$1"
    local x="$2"
    local w="$3"
    local h="$4"
    local border_style="${5:-single}"
    local tl tr bl br hc vc
    local j

    # 最小尺寸校验，宽高小于2无法画框
    if (( w < 2 || h < 2 )); then
        return
    fi

    # 解析边框字符集
    case "$border_style" in
        single)
            tl="╭"; tr="╮"; bl="╰"; br="╯"; hc="─"; vc="│"
            ;;
        double)
            tl="╔"; tr="╗"; bl="╚"; br="╝"; hc="═"; vc="║"
            ;;
        *)
            # 自定义字符串，按空格分割6个字符
            read -r tl tr bl br hc vc <<< "$border_style"
            ;;
    esac

    # 1. 左上角 + 顶横线 + 右上角
    printf "\033[%d;%dH%s" "$y" "$x" "$tl"
    draw_line "$y" $((x + 1)) $((w - 2)) "$hc"
    printf "\033[%d;%dH%s" "$y" $((x + w - 1)) "$tr"

    # 2. 左右两侧竖线
    for ((j=1; j < h - 1; j++)); do
        printf "\033[%d;%dH%s" $((y + j)) "$x" "$vc"
        printf "\033[%d;%dH%s" $((y + j)) $((x + w - 1)) "$vc"
    done

    # 3. 左下角 + 底横线 + 右下角
    printf "\033[%d;%dH%s" $((y + h - 1)) "$x" "$bl"
    draw_line $((y + h - 1)) $((x + 1)) $((w - 2)) "$hc"
    printf "\033[%d;%dH%s" $((y + h - 1)) $((x + w - 1)) "$br"
}

# draw_box() advanced‌
# 参数顺序: y x w h
# 在(y行,x列)绘制一个宽w、高h的方框，使用Unicode方框线条 ╭─╮│╰─╯
# 重构：使用 draw_line 绘制顶边、底边，不再逐个字符循环输出横线
draw_box() {
    local y="$1"
    local x="$2"
    local w="$3"
    local h="$4"
    local j

    # 合法性简单校验，宽度至少2、高度至少2才可以画框
    if (( w < 2 || h < 2 )); then
        return
    fi

    # 1. 左上角 ╭
    printf "\033[%d;%dH╭" "$y" "$x"
    # 顶边横线: 起点x+1, y不变，长度 w-2 个 ─
    draw_line "$y" $((x + 1)) $((w - 2)) "─"
    # 右上角 ╮
    printf "\033[%d;%dH╮" "$y" $((x + w - 1))

    # 2. 左右竖边，循环每一行
    for ((j=1; j < h - 1; j++)); do
        printf "\033[%d;%dH│" $((y + j)) "$x"
        printf "\033[%d;%dH│" $((y + j)) $((x + w - 1))
    done

    # 3. 左下角 ╰
    printf "\033[%d;%dH╰" $((y + h - 1)) "$x"
    # 底边横线: x+1, y+h-1，长度 w-2 个 ─
    draw_line $((y + h - 1)) $((x + 1)) $((w - 2)) "─"
    # 右下角 ╯
    printf "\033[%d;%dH╯" $((y + h - 1)) $((x + w - 1))
}

# fill_rect()
# 参数顺序: y x w h c
# 在(y行,x列)起点，填充宽w高h矩形，全部填充字符c
# 重构：调用draw_line一行一行绘制，消除内层逐字符循环，性能大幅提升
fill_rect() {
    local y="$1"
    local x="$2"
    local w="$3"
    local h="$4"
    local c="$5"
    local i
    if (( w <= 0 || h <= 0 )); then
        return
    fi
    for ((i=0; i < h; i++)); do
        draw_line $((y + i)) "$x" "$w" "$c"
    done
}

# 绘制字段（根据 attrib 与 focused 状态渲染）
draw_field() {
    local idx="$1"
    [[ $idx =~ ^[0-9]+$ ]] || return 1
    (( idx >= 1 && idx <= FIELD_COUNT )) || return 1

    local x=$((RECT0_X + FIELD_X[idx]))
    local y=$((RECT0_Y + FIELD_Y[idx]))
    local raw_text="${FIELD_TEXT[$idx]}"
    local field_w="${FIELD_W[$idx]}"
    local display_text
    if (( FIELD_FOCUS_ID == idx && FIELD_FOCUSED[idx] == TUI_FOCUS_EDITING && ${#raw_text} > field_w )); then
        local offset=$(( ${#raw_text} - field_w ))
        display_text="${raw_text:$offset:$field_w}"
    else
        display_text="${raw_text:0:$field_w}"
    fi

    local fg="${FIELD_FG_NORMAL_COLOR}"
    local bg="${FIELD_BG_NORMAL_COLOR}"
    local fg_focus="${FIELD_FG_FOCUS_COLOR:-$fg}"
    local bg_focus="${FIELD_BG_FOCUS_COLOR:-$bg}"
    local fg_edit="${FIELD_FG_EDIT_COLOR:-$fg_focus}"
    local bg_edit="${FIELD_BG_EDIT_COLOR:-$bg_focus}"

    if is_attrib_readonly "${FIELD_ATTRIB[$idx]}"; then
        # 只读字段：使用普通配色，不画下划线，不显示聚焦高亮
        printf "$fg$bg"
    elif (( FIELD_FOCUS_ID == idx && FIELD_FOCUSED[idx] == TUI_FOCUS_EDITING )); then
        # 输入编辑态：编辑背景色
        printf "$fg_edit$bg_edit"
    elif (( FIELD_FOCUS_ID == idx )); then
        # 选中浏览态：高亮反显，提示可按 Enter 进入输入态
        printf "$fg_focus$bg_focus"
    else
        # 未聚焦且可编辑：画下划线提示可输入
        printf "$fg$bg\033[4m"
    fi

    # 仅按可视宽度 FIELD_W 填充空格清背景，避免 FIELD_MAX > FIELD_W 时覆盖右侧相邻标签
    local clear_w="$field_w"
    local padded
    printf -v padded "%-${clear_w}s" " "
    printf "\033[1m"

    moveyx "$y" "$x"
    printf "%s" "$padded"
    moveyx "$y" "$x"
    printf "%s" "$display_text"
    # 恢复默认显示属性
    printf "\033[0m"
}

# 绘制贴片组件 (按钮、开关选单、卡片项、状态展示片等)
draw_tile() {
    local idx="$1"
    [[ $idx =~ ^[0-9]+$ ]] || return 1
    (( idx >= 1 && idx <= TILE_COUNT )) || return 1

    local x=$((RECT0_X + TILE_X[idx]))
    local y=$((RECT0_Y + TILE_Y[idx]))
    local text="${TILE_TEXT[$idx]}"

    local fg="${TILE_FG_NORMAL_COLOR}"
    local bg="${TILE_BG_NORMAL_COLOR}"
    local fg_focus="${TILE_FG_FOCUS_COLOR:-$fg}"
    local bg_focus="${TILE_BG_FOCUS_COLOR:-$bg}"
    local fg_hover="$TILE_FG_HOVER_COLOR"
    local bg_hover="$TILE_BG_HOVER_COLOR"
    [ -z "$fg_hover" ] && fg_hover="\033[38;5;232m"
    [ -z "$bg_hover" ] && bg_hover="\033[48;5;248m"

    local color
    if is_attrib_readonly "${TILE_ATTRIB[$idx]}"; then
        # 只读展示贴片：始终使用普通配色，无聚焦高亮反差
        color="${fg}${bg}"
    elif (( TILE_FOCUS_ID == idx || TILE_FOCUSED[idx] == TUI_FOCUS_SELECTED )); then
        # 交互贴片获得键盘焦点：高亮反差色 (如聚焦红底)
        color="${fg_focus}${bg_focus}"
    elif (( TILE_HOVER_ID == idx || TILE_FOCUSED[idx] == TUI_FOCUS_HOVER )); then
        # 交互贴片鼠标悬停态：亮灰底黑字，与键盘焦点清晰区分
        color="${fg_hover}${bg_hover}"
    else
        color="${fg}${bg}"
    fi

    local w="${TILE_W[$idx]:-0}"
    if (( w > 0 )); then
        local clear_bg="${FORM_BG_NORMAL_COLOR:-}"
        local padded
        printf -v padded "%-${w}s" " "
        moveyx "$y" "$x"
        printf "%b%s\033[0m" "$clear_bg" "$padded"
    fi

    moveyx "$y" "$x"
    printf "\033[1m"
    printf "$color"
    printf "%s" "$text"
    printf "\033[0m"
}

# 刷新全部交互组件 (FIELD 与 TILE)
refresh_ui() {
    local idx
    curses 0
    for ((idx=1; idx<=FIELD_COUNT; idx++)); do
        if (( FIELD_FOCUS_ID != idx )); then
            FIELD_FOCUSED[$idx]=$TUI_FOCUS_NONE
            draw_field "$idx"
        fi
    done
    for ((idx=1; idx<=TILE_COUNT; idx++)); do
        if (( TILE_FOCUS_ID == idx )) && ! is_attrib_readonly "${TILE_ATTRIB[$idx]}"; then
            TILE_FOCUSED[$idx]=$TUI_FOCUS_SELECTED
        elif (( TILE_HOVER_ID == idx )) && ! is_attrib_readonly "${TILE_ATTRIB[$idx]}"; then
            TILE_FOCUSED[$idx]=$TUI_FOCUS_HOVER
        else
            TILE_FOCUSED[$idx]=$TUI_FOCUS_NONE
        fi
        draw_tile "$idx"
    done
    if (( FIELD_FOCUS_ID > 0 )); then
        if (( FIELD_FOCUSED[FIELD_FOCUS_ID] == TUI_FOCUS_NONE )) && ! is_attrib_readonly "${FIELD_ATTRIB[$FIELD_FOCUS_ID]}"; then
            local a="${FIELD_ATTRIB[$FIELD_FOCUS_ID]:-$TUI_ATTRIB_RW}"
            if (( (a & TUI_ATTRIB_RW_FOCUS) != 0 )); then
                FIELD_FOCUSED[$FIELD_FOCUS_ID]=$TUI_FOCUS_EDITING
            else
                FIELD_FOCUSED[$FIELD_FOCUS_ID]=$TUI_FOCUS_SELECTED
            fi
        fi
        draw_field "$FIELD_FOCUS_ID"
        # 仅当处于输入编辑态时才显示终端物理光标
        if tui_is_field_editing; then
            curses 1
        else
            curses 0
        fi
    else
        curses 0
    fi
    REFRESH_UI_FLAG=0
}
