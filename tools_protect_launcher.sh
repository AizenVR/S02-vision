#!/system/bin/sh
# Build-time source cleanup; runtime transparency is preserved.
set -eu
TARGET=${1:-}
[ -n "$TARGET" ] && [ -f "$TARGET" ] || { printf '%s\n' 'Launcher file not found' >&2; exit 1; }
grep -Fq 'ALCHEAT_ASSETS=' "$TARGET" || { printf '%s\n' 'Expected asset path missing' >&2; exit 1; }
TMP="$TARGET.protecting.$$"
trap 'rm -f "$TMP"' 0 1 2 3 15
awk '''
function rename_identifier(line, source, dest,    output, remaining, p, before, after, n) {
    output=""; remaining=line; n=length(source)
    while ((p=index(remaining, source)) > 0) {
        before=(p>1 ? substr(remaining,p-1,1) : "")
        after=substr(remaining,p+n,1)
        if ((before=="" || before !~ /[a-zA-Z0-9_]/) && (after=="" || after !~ /[a-zA-Z0-9_]/)) {
            output=output substr(remaining,1,p-1) dest
            remaining=substr(remaining,p+n)
        } else {
            output=output substr(remaining,1,p)
            remaining=substr(remaining,p+1)
        }
    }
    return output remaining
}
BEGIN {
    payload=0
    ren["al_color_enabled"]="pB"
    ren["detect_abi"]="pC"; ren["manifest"]="pD"
    ren["binsize"]="pE"; ren["embedded_abis"]="pF"
    ren["has_abi"]="pG"; ren["pick_dir"]="pH"
    ren["fsize"]="pI"; ren["unpack_block"]="pJ"
    ren["running_pids"]="pK"; ren["self_stamp"]="pL"
    ren["stamp_matches"]="pM"
    ren["unpack"]="pO"; ren["signal_pids"]="pP"
    ren["stop_running"]="pQ"; ren["verify_payload_version"]="pR"
}
NR==1 { print; next }
/^#__BIN_[A-Za-z0-9_-]+__$/ { payload=1 }
payload { print; next }
{
    if ($0 ~ /^[[:space:]]*#/ || $0 ~ /^[[:space:]]*$/) next
    line=$0
    for (k in ren) line=rename_identifier(line,k,ren[k])
    print line
}
' "$TARGET" > "$TMP" || exit 1
sh -n "$TMP" || { printf '%s\n' 'Protection invalidated shell syntax' >&2; exit 1; }
mv -f "$TMP" "$TARGET" || exit 1
trap - 0 1 2 3 15
