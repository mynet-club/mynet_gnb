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

# gnb_log.sh ver 1.0

# gnb_log.sh - Lightweight Decoupled Logging Module
# Zero disk I/O when GNB_LOG_FILE is unset/empty.
# Compatible with macOS Bash 3.2+, Linux, *BSD, and Windows (Git Bash/MSYS2).
#
# Usage:
#   GNB_LOG_FILE=/tmp/gnb_config.log GNB_LOG_LEVEL=DEBUG ./gnb_config.sh
#   log_info  "wizard started"
#   log_debug "key=$KEY"

GNB_LOG_FILE="${GNB_LOG_FILE:-}"
GNB_LOG_LEVEL="${GNB_LOG_LEVEL:-INFO}"

_gnb_log_level_num() {
    case "$1" in
        ERROR|error|ERR|err|1)     _GNB_LOG_NUM=1 ;;
        WARN|warn|WARNING|warning|2) _GNB_LOG_NUM=2 ;;
        INFO|info|3)               _GNB_LOG_NUM=3 ;;
        DEBUG|debug|4)             _GNB_LOG_NUM=4 ;;
        *)                         _GNB_LOG_NUM=3 ;;
    esac
}

gnb_log_write() {
    [ -z "$GNB_LOG_FILE" ] && return 0

    local lv_name="$1"
    shift

    local cur_lv req_lv
    _gnb_log_level_num "$GNB_LOG_LEVEL"
    cur_lv=$_GNB_LOG_NUM
    _gnb_log_level_num "$lv_name"
    req_lv=$_GNB_LOG_NUM

    if (( req_lv > cur_lv )); then
        return 0
    fi

    local ts
    ts="$(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null)"
    { printf "[%s] [%s] %s\n" "$ts" "$lv_name" "$*" >> "$GNB_LOG_FILE"; } 2>/dev/null
}

log_error() { gnb_log_write "ERROR" "$@"; }
log_warn()  { gnb_log_write "WARN"  "$@"; }
log_info()  { gnb_log_write "INFO"  "$@"; }
log_debug() { gnb_log_write "DEBUG" "$@"; }
