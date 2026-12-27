#!/bin/sh
# release-sources.sh — 读 packages/RELEASE-SOURCES（发行源码提交 SSOT）
#
#   sh scripts/release-sources.sh verify <channel> <tag>  # local provenance only
#   sh scripts/release-sources.sh list
#   sh scripts/release-sources.sh get    <channel> <field>   # 原样输出，UNSET 也输出
#   sh scripts/release-sources.sh require <channel> <field>  # UNSET/空 即失败并说明缺什么
#   sh scripts/release-sources.sh channels [publish_filter]  # 通道名，可按 publish 过滤
#
# 字段表头在 SSOT 文件里，这里按表头定位列，避免手写字段序号。
# Actions/脚本只通过本脚本取通道口径，不允许各自硬编码提交号。

set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SSOT="$ROOT/packages/RELEASE-SOURCES"

[ -f "$SSOT" ] || { echo "错误: 缺少发行事实源 $SSOT" >&2; exit 1; }

die() { echo "错误: $*" >&2; exit 1; }

# 只把数据行交给 awk：# 注释行（SSOT 里是大段说明）和空行都不能参与解析，
# 否则第一条空行会被当成表头，字段序号全体错位。
data() { grep -v '^[[:space:]]*#' "$SSOT" | grep -v '^[[:space:]]*$'; }

field_index() { # <field> -> 1-based column，按表头行
    _idx=$(data | awk -F'|' -v f="$1" 'NR==1{for(i=1;i<=NF;i++) if($i==f){print i; exit}}')
    [ -n "$_idx" ] || die "RELEASE-SOURCES 表头里没有字段 '$1'"
    printf '%s\n' "$_idx"
}

row() { # <channel> -> 整行
    _row=$(data | awk -F'|' -v c="$1" '
        NR==1 { width=NF; for (i=1;i<=NF;i++) if (!$i || seen[$i]++) exit 1; next }
        NF!=width || !$1 || keys[$1]++ { exit 1 }
        $1==c { print }
    ') || die "RELEASE-SOURCES 存在重复键或错误列数"
    [ -n "$_row" ] || die "RELEASE-SOURCES 里没有通道 '$1'（可用: $(channels_all)）"
    printf '%s\n' "$_row"
}

channels_all() {
    data | awk -F'|' 'NR>1 && $1!="" {printf "%s ", $1}' | sed 's/ $//'
}

get() { # <channel> <field>
    _row=$(row "$1")
    _idx=$(field_index "$2")
    printf '%s\n' "$_row" | cut -d'|' -f"$_idx"
}

require() { # <channel> <field>
    _val=$(get "$1" "$2")
    case "$_val" in
        ""|UNSET)
            die "通道 '$1' 的 $2 尚未指定（值='$_val'）。
       发行工具不会替你推断或生成源码提交：请由补丁/源码准备线固定该提交后填入
       packages/RELEASE-SOURCES。见 docs/gnb-maintenance-plan.md「开发与发行的职责边界」。"
            ;;
    esac
    printf '%s\n' "$_val"
}

# Device channel selection must never supply a fallback source pin.
verify() {
    ch=$1
    tag=$2
    version=$(require "$ch" src_version)
    source=$(require "$ch" release_source_commit)
    original=$(require "$ch" local_source_commit)
    identity=$(require "$ch" author_identity)
    scope=$(require "$ch" publish)
    exception=$(require "$ch" baseline_exception)
    for oid in "$source" "$original"; do
        printf '%s\n' "$oid" | grep -Eq '^[0-9a-f]{40}$' || die "invalid source SHA"
        [ "$(git -C "$ROOT" cat-file -t "$oid")" = commit ] || die "missing source commit $oid"
    done
    git -C "$ROOT" merge-base --is-ancestor "$original" "$source" || die "source missing pinned upstream"
    [ "$(git -C "$ROOT" show "$source:version")" = "$version" ] || die "source version mismatch"
    case "$ch" in
        main)
            [ "$tag" = "v$version" ] && [ "$exception" = none ] &&
            [ "$identity" = "opengnb/opengnb@1.6.9-4948ca6" ] &&
            [ "$source" = f5cbfff33a618a14ab3da7ab270768a4a808858f ] &&
            [ "$original" = 4948ca6060e078df31c3a5316e453072d0514196 ] ||
                die "historical main cannot be relabelled"
            return 0 ;;
        beta)
            [ "$tag" = "v$version-beta" ] && [ "$exception" = none ] ||
                die "expected v$version-beta without exception" ;;
        stable)
            # Deliberately narrow. Replacing this snapshot requires a reviewed Release integration.
            [ "$tag" = v1.7.0.1 ] && [ "$version" = 1.7.0.1 ] &&
            [ "$exception" = initial-1.7.0 ] &&
            [ "$original" = db5c54bf40558fa3d16c9c930e3fb1d1a69e2fdd ] &&
            [ "$source" = a2a4abd06ffd749605dadf396312fc35970de7ce ] ||
                die "unapproved stable baseline" ;;
        *) die "unsupported source channel $ch" ;;
    esac
    [ "$scope" = internal ] && [ "$(require "$ch" patch_package)" = integrated ] &&
    [ "$(require "$ch" features_mark)" = present ] || die "managed candidates must be internal and integrated"
    digest=$(git -C "$ROOT" show -s --format=%B "$original" | sed -n 's/^ZIP-SHA256: //p')
    [ "${#digest}" -eq 64 ] && [ "$identity" = "zip-sha256:$digest" ] ||
        die "Dev snapshot does not match the imported ZIP"
}

case "${1:-list}" in
    verify) [ "$#" -eq 3 ] || die "verify <channel> <tag>"; verify "$2" "$3" ;;
    list)
        data | awk -F'|' 'NR==1{for(i=1;i<=NF;i++) printf "%-22s", $i; print ""; next}
                        {for(i=1;i<=NF;i++) printf "%-22s", $i; print ""}'
        ;;
    get)     [ $# -eq 3 ] || die "用法: release-sources.sh get <channel> <field>"; get "$2" "$3" ;;
    require) [ $# -eq 3 ] || die "用法: release-sources.sh require <channel> <field>"; require "$2" "$3" ;;
    channels)
        case "${2:-all}" in
            all) printf '%s\n' "$(channels_all)" ;;
            *)   data | awk -F'|' -v p="$2" 'NR==1{for(i=1;i<=NF;i++) if($i=="publish") pi=i; next}
                                                 p!="" && $pi==p {print $1}' ;;
        esac
        ;;
    -h|--help|usage) sed -n '2,12p' "$0"; exit 1 ;;
    *) die "未知子命令: $1（见 sh scripts/release-sources.sh usage）" ;;
esac
