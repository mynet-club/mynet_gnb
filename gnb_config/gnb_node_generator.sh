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

# gnb_node_generator.sh - OpenGNB Centralized Node Configuration & Key Generation Engine
# Pure business logic and file I/O layer. Completely decoupled from TUI view layer.
# Supports macOS (Bash 3.2+), Linux, *BSD, and Windows.

# 独立 CLI 模式或直接 source 时，补齐 GNB_CONFIG_SCRIPT_DIR 与默认 GNB_BIN_SEARCH_PATHS
if [ -z "${GNB_CONFIG_SCRIPT_DIR:-}" ]; then
    _gnb_gen_src="${BASH_SOURCE[0]}"
    while [ -L "$_gnb_gen_src" ]; do
        _gnb_gen_dir="$(cd -P "$(dirname "$_gnb_gen_src")" && pwd)"
        _gnb_gen_src="$(readlink "$_gnb_gen_src")"
        [[ "$_gnb_gen_src" != /* ]] && _gnb_gen_src="${_gnb_gen_dir}/${_gnb_gen_src}"
    done
    GNB_CONFIG_SCRIPT_DIR="$(cd -P "$(dirname "$_gnb_gen_src")" && pwd)"
    unset _gnb_gen_src _gnb_gen_dir
fi

if (( ${#GNB_BIN_SEARCH_PATHS[@]} == 0 )); then
    GNB_BIN_SEARCH_PATHS=(
        "${GNB_CONFIG_SCRIPT_DIR}/../bin"
        "${GNB_CONFIG_SCRIPT_DIR}/.."
        "${GNB_CONFIG_SCRIPT_DIR}/bin"
        "/gnb/bin"
    )
fi

# 按需引入独立部署文档生成模块
if [ -f "${GNB_CONFIG_SCRIPT_DIR}/gnb_deploy_doc.sh" ]; then
    source "${GNB_CONFIG_SCRIPT_DIR}/gnb_deploy_doc.sh"
fi

_gnb_check_crypto_in_dir() {
    local dir="$1"
    [ -z "$dir" ] && return 1
    while [ "$dir" != "/" ] && [ "${dir%/}" != "$dir" ]; do
        dir="${dir%/}"
    done
    if [ -x "${dir}/gnb_crypto" ] && [ ! -d "${dir}/gnb_crypto" ]; then
        printf "%s\n" "${dir}/gnb_crypto"
        return 0
    fi
    if [ -x "${dir}/gnb_crypto.exe" ] && [ ! -d "${dir}/gnb_crypto.exe" ]; then
        printf "%s\n" "${dir}/gnb_crypto.exe"
        return 0
    fi
    return 1
}

# 查找 gnb_crypto 可执行文件:
# 1. 若外部显式设置了 GNB_BIN_DIR，则严格只在该目录查找（找不到不静默回退）
# 2. 未设置 GNB_BIN_DIR 时，依次遍历 GNB_BIN_SEARCH_PATHS，最后通过系统 PATH (command -v) 回退查找
gnb_find_crypto_bin() {
    local found=""
    if [ -n "${GNB_BIN_DIR:-}" ]; then
        if found="$(_gnb_check_crypto_in_dir "$GNB_BIN_DIR")"; then
            printf "%s\n" "$found"
            return 0
        fi
        return 1
    fi

    local dir
    for dir in "${GNB_BIN_SEARCH_PATHS[@]}"; do
        if found="$(_gnb_check_crypto_in_dir "$dir")"; then
            printf "%s\n" "$found"
            return 0
        fi
    done

    if found="$(command -v gnb_crypto 2>/dev/null)" && [ -n "$found" ] && [ -x "$found" ]; then
        printf "%s\n" "$found"
        return 0
    fi

    return 1
}

gnb_generate_one_keypair() {
    local nodeid="$1"
    local staging_keys="$2"
    local crypto_bin="$3"
    local priv="${staging_keys}/${nodeid}.private"
    local pub="${staging_keys}/${nodeid}.public"

    if [ -z "$crypto_bin" ] || [ ! -x "$crypto_bin" ]; then
        return 2
    fi

    if ! "$crypto_bin" -c -p "$priv" -k "$pub" >/dev/null 2>&1; then
        return 1
    fi
    if [ ! -s "$priv" ] || [ ! -s "$pub" ]; then
        return 1
    fi
    return 0
}

# 扫描 <conf_dir>/staging/keys 目录中的密钥对并与规划节点数比对
# 结果写入全局: GNB_KEYS_TOTAL, GNB_KEYS_MATCHED, GNB_KEYS_MISSING, GNB_KEYS_HAS_ANY_FILE
gnb_scan_keys() {
    local conf_dir="${1:-${GNB_CONF_DIR:-${PWD}/conf}}"
    local n_count="${2:-${GNB_CFG_NODE_NUM:-3}}"
    local staging_dir="${conf_dir}/staging"
    local staging_keys="${staging_dir}/keys"

    mkdir -p "$staging_keys"
    chmod 700 "$staging_dir" "$staging_keys"

    GNB_KEYS_TOTAL=0
    GNB_KEYS_MATCHED=0
    GNB_KEYS_MISSING=0
    GNB_KEYS_HAS_ANY_FILE=0

    local f base
    for f in "${staging_keys}"/*; do
        if [ -e "$f" ]; then
            GNB_KEYS_HAS_ANY_FILE=1
            break
        fi
    done

    for f in "${staging_keys}"/*.private; do
        if [ -f "$f" ]; then
            base="${f%.private}"
            if [ -f "${base}.public" ]; then
                GNB_KEYS_TOTAL=$(( GNB_KEYS_TOTAL + 1 ))
            fi
        fi
    done

    local i nodeid
    for ((i=1; i<=n_count; i++)); do
        nodeid=$(( 1000 + i ))
        if [ -f "${staging_keys}/${nodeid}.private" ] && [ -f "${staging_keys}/${nodeid}.public" ]; then
            GNB_KEYS_MATCHED=$(( GNB_KEYS_MATCHED + 1 ))
        fi
    done

    GNB_KEYS_MISSING=$(( n_count - GNB_KEYS_MATCHED ))
    if (( GNB_KEYS_MISSING < 0 )); then
        GNB_KEYS_MISSING=0
    fi
    return 0
}

# 仅补齐规划节点 (1001..1000+N) 缺失的密钥，保留已有密钥完全不动
# 返回码: 0=成功, 2=未找到 gnb_crypto, 1=生成失败
gnb_create_keys_missing() {
    local conf_dir="${1:-${GNB_CONF_DIR:-${PWD}/conf}}"
    local n_count="${2:-${GNB_CFG_NODE_NUM:-3}}"
    local staging_dir="${conf_dir}/staging"
    local staging_keys="${staging_dir}/keys"

    gnb_scan_keys "$conf_dir" "$n_count"
    GNB_KEYS_CREATED_COUNT=0

    if (( GNB_KEYS_MISSING == 0 )); then
        return 0
    fi

    local crypto_bin=""
    crypto_bin="$(gnb_find_crypto_bin)" || return 2
    [ -z "$crypto_bin" ] && return 2

    local total_missing=$GNB_KEYS_MISSING
    local -a created_files=()
    local i nodeid priv pub
    for ((i=1; i<=n_count; i++)); do
        nodeid=$(( 1000 + i ))
        priv="${staging_keys}/${nodeid}.private"
        pub="${staging_keys}/${nodeid}.public"
        if [ ! -f "$priv" ] || [ ! -f "$pub" ]; then
            GNB_KEYS_CREATED_COUNT=$(( GNB_KEYS_CREATED_COUNT + 1 ))
            if [ -n "${GNB_PROGRESS_CB:-}" ]; then
                "$GNB_PROGRESS_CB" "key" "$GNB_KEYS_CREATED_COUNT" "$total_missing" "$nodeid"
            fi
            gnb_generate_one_keypair "$nodeid" "$staging_keys" "$crypto_bin" || return $?
            created_files+=("$priv" "$pub")
        fi
    done

    if (( ${#created_files[@]} > 0 )); then
        chmod 600 "${created_files[@]}"
    fi

    gnb_scan_keys "$conf_dir" "$n_count"
    return 0
}

# 创建全新一批密钥：若 <conf_dir>/staging/keys 非空，先完整备份至 <conf_dir>/staging/keys_YYYYMMDD_HHMMSS/
# 先确认存在 gnb_crypto 再执行备份与新建，绝不丢失或覆盖原有密钥
# 返回码: 0=成功, 2=未找到 gnb_crypto, 1=生成失败
gnb_backup_and_recreate_keys() {
    local conf_dir="${1:-${GNB_CONF_DIR:-${PWD}/conf}}"
    local n_count="${2:-${GNB_CFG_NODE_NUM:-3}}"
    local staging_dir="${conf_dir}/staging"
    local staging_keys="${staging_dir}/keys"

    local crypto_bin=""
    crypto_bin="$(gnb_find_crypto_bin)" || return 2
    [ -z "$crypto_bin" ] && return 2

    GNB_LAST_KEY_BACKUP=""
    gnb_scan_keys "$conf_dir" "$n_count"

    if (( GNB_KEYS_HAS_ANY_FILE )); then
        local ts bak_dir suffix
        ts="$(date '+%Y%m%d_%H%M%S')"
        bak_dir="${staging_dir}/keys_${ts}"
        if [ -e "$bak_dir" ]; then
            suffix=1
            while [ -e "${bak_dir}_${suffix}" ]; do
                suffix=$(( suffix + 1 ))
            done
            bak_dir="${bak_dir}_${suffix}"
        fi
        mv "$staging_keys" "$bak_dir"
        chmod 700 "$bak_dir"
        GNB_LAST_KEY_BACKUP="$bak_dir"
    fi

    mkdir -p "$staging_keys"
    chmod 700 "$staging_dir" "$staging_keys"

    local -a created_files=()
    local i nodeid
    for ((i=1; i<=n_count; i++)); do
        nodeid=$(( 1000 + i ))
        if [ -n "${GNB_PROGRESS_CB:-}" ]; then
            "$GNB_PROGRESS_CB" "key" "$i" "$n_count" "$nodeid"
        fi
        gnb_generate_one_keypair "$nodeid" "$staging_keys" "$crypto_bin" || return $?
        created_files+=("${staging_keys}/${nodeid}.private" "${staging_keys}/${nodeid}.public")
    done

    if (( ${#created_files[@]} > 0 )); then
        chmod 600 "${created_files[@]}"
    fi

    gnb_scan_keys "$conf_dir" "$n_count"
    return 0
}

gnb_check_existing_keys() {
    local conf_dir="${1:-${GNB_CONF_DIR:-${PWD}/conf}}"
    gnb_scan_keys "$conf_dir" "${GNB_CFG_NODE_NUM:-3}"
    if (( GNB_KEYS_TOTAL > 0 )); then
        return 0
    fi
    return 1
}

gnb_generate_all() {
    local purge_old="${1:-1}"
    local conf_dir="${2:-${GNB_CONF_DIR:-${PWD}/conf}}"

    local n_count="${GNB_CFG_NODE_NUM:-3}"
    local subnet="${GNB_CFG_SUBNET:-10.1.0}"
    local mask="${GNB_CFG_MASK:-255.255.255.0}"
    local idx1="${GNB_CFG_IDX1:-}"
    local idx2="${GNB_CFG_IDX2:-}"
    local idx3="${GNB_CFG_IDX3:-}"
    local passcode="${GNB_CFG_PASSCODE:-}"

    local base_port="${GNB_CFG_LISTEN_BASE:-9001}"
    local mtu="${GNB_CFG_MTU:-1400}"
    local multi_sock="${GNB_CFG_MULTI_SOCKET:-on}"
    local unified_fwd="${GNB_CFG_UNIFIED_FWD:-auto}"
    local crypto="${GNB_CFG_CRYPTO:-xor}"
    local zip="${GNB_CFG_ZIP:-off}"
    local zip_level="${GNB_CFG_ZIP_LEVEL:-1}"

    local staging_dir="${conf_dir}/staging"
    local staging_keys="${staging_dir}/keys"
    mkdir -p "$staging_keys"
    chmod 700 "$staging_dir" "$staging_keys"

    # 1. 准备节点 ed25519 密钥:
    #    purge_old=1 时先按时间戳安全备份原 keys 再新建; purge_old=0 时复用已有 keys 并仅补齐缺失项
    local i nodeid
    if (( purge_old )); then
        gnb_backup_and_recreate_keys "$conf_dir" "$n_count" || return $?
    else
        gnb_create_keys_missing "$conf_dir" "$n_count" || return $?
    fi

    # 2. 整块生成全网拓扑 route.conf (默认按当前参数覆盖，仅当本次在 Step 1 按 V 用 vi 编辑过且未改表单时保留)
    local route_file="${staging_dir}/route.conf"
    if (( ! ${GNB_ROUTE_EDITED_BY_VI:-0} )) || [ ! -s "$route_file" ]; then
        {
            for ((i=1; i<=n_count; i++)); do
                nodeid=$(( 1000 + i ))
                printf "%d|%s.%d|%s\n" "$nodeid" "$subnet" "$i" "$mask"
            done
        } > "$route_file"
    fi

    # 3. 生成节点寻址 address.conf (默认按当前参数覆盖，仅当本次会话按 V 用 vi 编辑过时保留)
    local addr_file="${staging_dir}/address.conf"
    if (( ! ${GNB_ADDR_EDITED_BY_VI:-0} )) || [ ! -s "$addr_file" ]; then
        {
            printf "# OpenGNB address.conf\n"
            printf "# Format: <attrib>|<nodeid>|<host>|<port>\n"
            local val
            for val in "$idx1" "$idx2" "$idx3"; do
                val="$(echo "$val" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
                if [ -n "$val" ] && [[ "$val" =~ ^[^|/]+[|/][0-9]+$ ]]; then
                    val="${val//\//|}"
                    printf "i|1001|%s\n" "$val"
                fi
            done
        } > "$addr_file"
    fi

    # 4. 生成 master node.conf 模板 (始终按当前 Step 3 参数覆盖；passcode 留空时省略以使用系统默认)
    local staging_node_conf="${staging_dir}/node.conf"
    {
        printf "# OpenGNB Master node.conf Template\n"
        if [ -n "$passcode" ]; then
            printf "passcode %s\n" "$passcode"
        fi
        printf "mtu %s\n" "$mtu"
        printf "multi-socket %s\n" "$multi_sock"
        printf "unified-forwarding %s\n" "$unified_fwd"
        printf "crypto %s\n" "$crypto"
        if [[ "$zip" == "auto" || "$zip" == "force" ]]; then
            printf "zip-level %s\n" "$zip_level"
            printf "zip %s\n" "$zip"
        else
            printf "zip-level 0\n"
        fi
    } > "$staging_node_conf"

    # 5. 预构建共享公钥池 <conf_dir>/staging/ed25519/ (彻底消除 N*(N-1) 次嵌套 cp/chmod fork)
    local staging_ed_dir="${staging_dir}/ed25519"
    rm -rf "$staging_ed_dir"
    mkdir -p "$staging_ed_dir"
    chmod 700 "$staging_ed_dir"

    local -a pub_files=()
    local -a all_sec_dirs=()
    local -a all_ed_dirs=()
    local -a all_sec_keys=()
    local -a own_ed_pubs=()

    for ((i=1; i<=n_count; i++)); do
        nodeid=$(( 1000 + i ))
        if [ -f "${staging_keys}/${nodeid}.public" ]; then
            pub_files+=("${staging_keys}/${nodeid}.public")
        fi
        all_sec_dirs+=("${conf_dir}/${nodeid}/security")
        all_ed_dirs+=("${conf_dir}/${nodeid}/ed25519")
        all_sec_keys+=("${conf_dir}/${nodeid}/security/${nodeid}.private" "${conf_dir}/${nodeid}/security/${nodeid}.public")
        own_ed_pubs+=("${conf_dir}/${nodeid}/ed25519/${nodeid}.public")
    done

    if (( ${#pub_files[@]} > 0 )); then
        cp -p "${pub_files[@]}" "$staging_ed_dir/"
        chmod 600 "${staging_ed_dir}"/*.public
    fi

    # 批量清理旧 ed25519 目录并一次性建齐所有 security 目录
    rm -rf "${all_ed_dirs[@]}"
    mkdir -p "${all_sec_dirs[@]}"
    chmod 700 "${all_sec_dirs[@]}"

    # 6. 组装并分发各节点的专属配置包 (每个节点仅 1 次目录级 cp -pR，不再逐个公钥循环)
    local node_dir sec_dir ed_dir node_conf listen_port
    for ((i=1; i<=n_count; i++)); do
        nodeid=$(( 1000 + i ))
        node_dir="${conf_dir}/${nodeid}"
        sec_dir="${node_dir}/security"
        ed_dir="${node_dir}/ed25519"

        if [ -n "${GNB_PROGRESS_CB:-}" ]; then
            "$GNB_PROGRESS_CB" "node" "$i" "$n_count" "$nodeid"
        fi

        # 分发自身公私钥 (保留 600 权限)
        cp -p "${staging_keys}/${nodeid}.private" "${staging_keys}/${nodeid}.public" "${sec_dir}/"

        # 整目录复制共享公钥池
        cp -pR "$staging_ed_dir" "$ed_dir"

        # 拷贝路由拓扑与寻址配置
        cp -f "$route_file" "${node_dir}/route.conf"

        # 渲染节点专属 node.conf (基于起始监听端口累加)
        node_conf="${node_dir}/node.conf"
        listen_port=$(( base_port + i - 1 ))

        if (( i == 1 )); then
            {
                printf "# OpenGNB Node Configuration for Index Node (1001)\n"
                printf "nodeid %s\n" "$nodeid"
                printf "listen %s\n" "$listen_port"
                if [ -n "$passcode" ]; then
                    printf "passcode %s\n" "$passcode"
                fi
                printf "ctl-block /tmp/gnb.%s.map\n" "$nodeid"
                printf "pid-file /tmp/gnb.%s.pid\n" "$nodeid"
                printf "mtu %s\n" "$mtu"
                printf "crypto %s\n" "$crypto"
                if [[ "$zip" == "auto" || "$zip" == "force" ]]; then
                    printf "zip-level %s\n" "$zip_level"
                    printf "zip %s\n" "$zip"
                else
                    printf "zip-level 0\n"
                fi
            } > "$node_conf"
        else
            {
                printf "# OpenGNB Node Configuration for Peer Node (%s)\n" "$nodeid"
                printf "nodeid %s\n" "$nodeid"
                printf "listen %s\n" "$listen_port"
                if [ -n "$passcode" ]; then
                    printf "passcode %s\n" "$passcode"
                fi
                printf "ctl-block /tmp/gnb.%s.map\n" "$nodeid"
                printf "pid-file /tmp/gnb.%s.pid\n" "$nodeid"
                printf "mtu %s\n" "$mtu"
                printf "multi-socket %s\n" "$multi_sock"
                printf "unified-forwarding %s\n" "$unified_fwd"
                printf "crypto %s\n" "$crypto"
                if [[ "$zip" == "auto" || "$zip" == "force" ]]; then
                    printf "zip-level %s\n" "$zip_level"
                    printf "zip %s\n" "$zip"
                else
                    printf "zip-level 0\n"
                fi
            } > "$node_conf"
            cp -f "$addr_file" "${node_dir}/address.conf"
        fi
    done

    # 一次性剔除每个节点 ed25519/ 中自己的公钥，并统一校正全部 security 密钥权限
    rm -f "${own_ed_pubs[@]}"
    chmod 600 "${all_sec_keys[@]}"

    # 7. 输出配套部署指南 <conf_dir>/OpenGNB_DEPLOY.md
    if declare -F gnb_generate_deploy_doc >/dev/null; then
        gnb_generate_deploy_doc "$conf_dir"
    fi

    return 0
}

# 允许作为独立命令行批处理脚本直接执行 (CLI Headless Mode)
if [[ "${BASH_SOURCE[0]}" == "${0}" ]]; then
    while [[ $# -gt 0 ]]; do
        case "$1" in
            --nodes)    GNB_CFG_NODE_NUM="$2"; shift 2 ;;
            --subnet)   GNB_CFG_SUBNET="$2";   shift 2 ;;
            --mask)     GNB_CFG_MASK="$2";     shift 2 ;;
            --idx1)     GNB_CFG_IDX1="$2";     shift 2 ;;
            --idx2)     GNB_CFG_IDX2="$2";     shift 2 ;;
            --idx3)     GNB_CFG_IDX3="$2";     shift 2 ;;
            --passcode) GNB_CFG_PASSCODE="$2"; shift 2 ;;
            --conf-dir) GNB_CONF_DIR="$2";     shift 2 ;;
            --bin-dir)  GNB_BIN_DIR="$2";      shift 2 ;;
            --purge)    PURGE_KEYS=1;          shift ;;
            --keep)     PURGE_KEYS=0;          shift ;;
            *) shift ;;
        esac
    done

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

    if [ -n "${GNB_BIN_DIR:-}" ]; then
        case "$GNB_BIN_DIR" in
            /*) ;;
            *)  GNB_BIN_DIR="${PWD}/${GNB_BIN_DIR#./}" ;;
        esac
        while [ "$GNB_BIN_DIR" != "/" ] && [ "${GNB_BIN_DIR%/}" != "$GNB_BIN_DIR" ]; do
            GNB_BIN_DIR="${GNB_BIN_DIR%/}"
        done
    fi

    gnb_generate_all "${PURGE_KEYS:-1}" "$GNB_CONF_DIR"
    _gen_rc=$?
    if (( _gen_rc == 2 )); then
        if [ -n "${GNB_BIN_DIR:-}" ]; then
            echo "Error: gnb_crypto not found in GNB_BIN_DIR=${GNB_BIN_DIR}" >&2
        else
            echo "Error: gnb_crypto not found. Build OpenGNB first or set GNB_BIN_DIR=<bin_dir>." >&2
        fi
        exit 1
    elif (( _gen_rc != 0 )); then
        echo "Error: failed to generate OpenGNB configuration (rc=${_gen_rc})." >&2
        exit 1
    fi

    echo ">> Configuration generated in: ${GNB_CONF_DIR}/"
    echo ">> Deployment guide written to: ${GNB_CONF_DIR}/OpenGNB_DEPLOY.md"
    echo ">> [SECURITY] Master private keys & backups are in: ${GNB_CONF_DIR}/staging/ (safeguard offline or remove after deployment)"
fi
