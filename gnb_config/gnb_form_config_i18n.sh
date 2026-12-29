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

# gnb_form_config_i18n.sh - OpenGNB TUI Internationalization Dispatcher
# Languages (9): en, de, es, fr, it, ja, ko, zh_CN, zh_TW (loaded on demand from i18n/*.sh)
# Supports macOS Bash 3.2+, Linux, *BSD, and Windows.

# 捕获外部显式传入的 CURRENT_LANG 环境变量，未传入时交由 detect_language() 按终端 locale 探测
_GNB_INIT_LANG="${CURRENT_LANG:-}"
CURRENT_LANG="${CURRENT_LANG:-en}"

# 解析语言包目录 (优先复用 GNB_CONFIG_SCRIPT_DIR，独立 source 时按自身路径推导)
if [ -n "${GNB_CONFIG_SCRIPT_DIR:-}" ]; then
    _GNB_I18N_DIR="${GNB_CONFIG_SCRIPT_DIR}/i18n"
else
    _gnb_i18n_src="${BASH_SOURCE[0]}"
    while [ -L "$_gnb_i18n_src" ]; do
        _gnb_i18n_d="$(cd -P "$(dirname "$_gnb_i18n_src")" && pwd)"
        _gnb_i18n_src="$(readlink "$_gnb_i18n_src")"
        [[ "$_gnb_i18n_src" != /* ]] && _gnb_i18n_src="${_gnb_i18n_d}/${_gnb_i18n_src}"
    done
    _GNB_I18N_DIR="$(cd -P "$(dirname "$_gnb_i18n_src")" && pwd)/i18n"
    unset _gnb_i18n_src _gnb_i18n_d
fi

# 归一化语言代码并按需加载对应语言包 (目标文件缺失时自动回退至 en.sh)
set_language() {
    local lang="$1"
    local code="en"

    case "$lang" in
        zh_TW*|zh_HK*|zh_MO*|ZH_TW*|ZH_HK*|ZH_MO*|zh-TW*|zh-HK*|zh-Hant*|tw|TW|hk|HK)
            code="zh_TW" ;;
        zh*|ZH*|cn|CN)
            code="zh_CN" ;;
        de*|DE*) code="de" ;;
        es*|ES*) code="es" ;;
        fr*|FR*) code="fr" ;;
        it*|IT*) code="it" ;;
        ja*|JA*) code="ja" ;;
        ko*|KO*) code="ko" ;;
        *)       code="en" ;;
    esac

    if [ -f "${_GNB_I18N_DIR}/${code}.sh" ]; then
        source "${_GNB_I18N_DIR}/${code}.sh"
    elif [ -f "${_GNB_I18N_DIR}/en.sh" ]; then
        source "${_GNB_I18N_DIR}/en.sh"
    fi

    if (( ${TUI_MOUSE_ENABLED:-1} )); then
        T0_BTN_MOUSE="$T0_BTN_MOUSE_ON"
    else
        T0_BTN_MOUSE="$T0_BTN_MOUSE_OFF"
    fi
}

# 语言循环切换顺序: 英语优先，其余按 ISO 语言代码首字母自然排序
# en -> de -> es -> fr -> it -> ja -> ko -> zh_CN -> zh_TW -> en
toggle_language() {
    case "$CURRENT_LANG" in
        en|EN)  set_language "de" ;;
        de|DE)  set_language "es" ;;
        es|ES)  set_language "fr" ;;
        fr|FR)  set_language "it" ;;
        it|IT)  set_language "ja" ;;
        ja|JA)  set_language "ko" ;;
        ko|KO)  set_language "zh_CN" ;;
        zh_CN)  set_language "zh_TW" ;;
        zh_TW)  set_language "en" ;;
        *)      set_language "en" ;;
    esac
}

# 启动语言探测: 优先采用外部显式设置的 CURRENT_LANG，其次按终端 locale 环境变量自动匹配，默认英语
detect_language() {
    if [ -n "${_GNB_INIT_LANG:-}" ]; then
        set_language "$_GNB_INIT_LANG"
        return 0
    fi
    local sys_locale="${LC_ALL:-${LC_MESSAGES:-${LANG:-en}}}"
    case "$sys_locale" in
        zh_TW*|zh_HK*|zh_MO*|ZH_TW*|ZH_HK*|ZH_MO*|zh-TW*|zh-HK*|zh-Hant*)
            set_language "zh_TW"
            ;;
        zh*|ZH*) set_language "zh_CN" ;;
        de*|DE*) set_language "de" ;;
        es*|ES*) set_language "es" ;;
        fr*|FR*) set_language "fr" ;;
        it*|IT*) set_language "it" ;;
        ja*|JA*) set_language "ja" ;;
        ko*|KO*) set_language "ko" ;;
        *)       set_language "en" ;;
    esac
}
