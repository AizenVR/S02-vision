#!/system/bin/sh
# Builds only arm64-v8a and packs it into ONE executable
# file: out/VISION-<VERSION>.sh, with the binaries embedded inside it.
# That single .sh is the deliverable - run it from MT Manager or a terminal.
#
#   sh compile.sh          build + pack
#   sh compile.sh clean    wipe build artifacts and outputs, then build
#   sh compile.sh -B       extra flags go straight to ndk-build
#
# POSIX sh only: runs under Android's /system/bin/sh, Termux and AIDE.
# ================================================================================

set -e

NAME=VISION
MODULE=eeeww
TARGET_ABI=arm64-v8a

ROOT=$(cd "$(dirname "$0")" && pwd)
cd "$ROOT"

# Read the same release value used by the C++ binary and menu.
VERSION=$(sed -n 's/^#define AL_RELEASE_VERSION "\([^"]*\)"/\1/p' "$ROOT/src/version.hpp")
[ -n "$VERSION" ] || { printf '%s\n' 'ERROR: src/version.hpp has no AL_RELEASE_VERSION' >&2; exit 1; }
UI_BUILD=$(sed -n 's/^#define AL_UI_BUILD_ID "\([^"]*\)"/\1/p' "$ROOT/src/ui/ui_build.hpp")
[ -n "$UI_BUILD" ] || { printf '%s\n' 'ERROR: src/ui/ui_build.hpp is missing AL_UI_BUILD_ID' >&2; exit 1; }

case "$VERSION" in
    *[!0-9.]*|'') printf '%s\n' "ERROR: invalid release VERSION=$VERSION" >&2; exit 1 ;;
esac

say() {
    if [ -z "$*" ]; then printf '\n'; return; fi
    if [ -n "${NO_COLOR:-}" ] || [ "${AL_NO_COLOR:-0}" = "1" ]; then
        printf '[+] %s\n' "$*"
    else
        printf '\033[1;32m[+]\033[1;37m %s\033[0m\n' "$*"
    fi
}
die() { say "ERROR: $*" >&2; exit 1; }

# Android ndk-build rejects a project directory containing spaces. Compile a
# temporary copy at a safe path and copy the resulting artifacts back. This
# preserves the user's original project directory and source files.
if [ "${VISION_BUILD_STAGED:-0}" != 1 ]; then
    case "$ROOT" in
        *' '*)
            STAGE_PARENT=${VISION_STAGE_PARENT:-/data/local/tmp}
            case "$STAGE_PARENT" in
                *' '*) die "VISION_STAGE_PARENT must not contain spaces: $STAGE_PARENT" ;;
            esac
            [ -d "$STAGE_PARENT" ] || die "staging directory not found: $STAGE_PARENT"
            command -v mktemp >/dev/null 2>&1 || die "mktemp is required for path-safe builds"
            BUILD_STAGE=$(mktemp -d "$STAGE_PARENT/VISION-build.XXXXXXXX") || die "cannot create a temporary build directory"
            trap 'rm -rf "$BUILD_STAGE"' 0
            say "[path]    NDK does not support spaces; using $BUILD_STAGE"

            # Copy only the project inputs, never stale native objects or out/.
            for entry in compile.sh migrate-configs.sh tools_launcher_header.tmpl \
                         tools_protect_launcher.sh jni src includes assets config; do
                [ -e "$ROOT/$entry" ] || continue
                cp -R "$ROOT/$entry" "$BUILD_STAGE/$entry" || die "failed to stage $entry"
            done
            [ -f "$BUILD_STAGE/compile.sh" ] || die "staged compile.sh missing"
            if (cd "$BUILD_STAGE" && VISION_BUILD_STAGED=1 sh ./compile.sh "$@"); then
                :
            else
                die "native build failed; original project remains unchanged"
            fi

            STAGED_LAUNCHER="$BUILD_STAGE/out/$NAME-$VERSION.sh"
            [ -s "$STAGED_LAUNCHER" ] || die "staged launcher missing: $STAGED_LAUNCHER"
            mkdir -p "$ROOT/out" "$ROOT/libs/$TARGET_ABI" || die "cannot create output directories"
            cp "$STAGED_LAUNCHER" "$ROOT/out/$NAME-$VERSION.sh.tmp.$$" || die "cannot copy launcher"
            mv -f "$ROOT/out/$NAME-$VERSION.sh.tmp.$$" "$ROOT/out/$NAME-$VERSION.sh" || die "cannot finalize launcher"
            chmod 755 "$ROOT/out/$NAME-$VERSION.sh" || die "cannot chmod launcher"
            STAGED_NATIVE="$BUILD_STAGE/libs/$TARGET_ABI/$MODULE"
            [ -s "$STAGED_NATIVE" ] || die "staged native binary missing: $STAGED_NATIVE"
            cp "$STAGED_NATIVE" "$ROOT/libs/$TARGET_ABI/$MODULE" || die "cannot copy native binary"
            if [ "${1:-}" = clean ]; then
                rm -rf "$ROOT/obj" "$ROOT/build"
            fi
            say "[done]    $ROOT/out/$NAME-$VERSION.sh"
            exit 0
            ;;
    esac
fi

# Verify what the native binary actually contains before allowing it into a
# launcher. NDK incremental builds can otherwise reuse .o files extracted from
# a previous release, even when src/version.hpp has changed in this archive.
native_matches_release() {
    _native_file=$1
    [ -s "$_native_file" ] || return 1
    LC_ALL=C grep -aFq "VISION $VERSION" "$_native_file" || return 1
    LC_ALL=C grep -aFq "$UI_BUILD" "$_native_file" || return 1
}

# Validate the build helper BEFORE running the costly Android NDK compilation.
PROTECT="$ROOT/tools_protect_launcher.sh"
[ -f "$PROTECT" ] || die "tools_protect_launcher.sh ausente em $ROOT. Extraia os DOIS arquivos (compile.sh e tools_protect_launcher.sh) na mesma pasta VISION/."
command -v awk >/dev/null 2>&1 || die "awk indisponivel: necessario para finalizar o empacotamento."

# ------------------------------------------------------------------------------
# Locate ndk-build. The AIDE support folder carries an install timestamp that
# changes on every NDK update, so that path is globbed, never hardcoded.
# ------------------------------------------------------------------------------
find_ndk_build() {
    if [ -n "$NDK_BUILD" ] && [ -x "$NDK_BUILD" ]; then
        printf '%s\n' "$NDK_BUILD"; return 0
    fi
    for base in "$ANDROID_NDK_HOME" "$ANDROID_NDK_ROOT" "$NDK_HOME" "$NDK"; do
        [ -n "$base" ] && [ -x "$base/ndk-build" ] && { printf '%s\n' "$base/ndk-build"; return 0; }
    done
    for candidate in \
        /data/user/0/com.aide.ui.crustacean/no_backup/ndksupport-*/android-ndk-aide/ndk-build \
        /data/data/com.aide.ui.crustacean/no_backup/ndksupport-*/android-ndk-aide/ndk-build \
        /data/user/0/com.aide.ui/no_backup/ndksupport-*/android-ndk-aide/ndk-build \
        "$HOME"/android-ndk*/ndk-build \
        /data/data/com.termux/files/home/android-ndk*/ndk-build
    do
        [ -x "$candidate" ] && { printf '%s\n' "$candidate"; return 0; }
    done
    command -v ndk-build 2>/dev/null && return 0
    return 1
}

# The native implementation must be rebuilt to match the launcher interface.
NDK_BUILD_BIN=$(find_ndk_build) || die "Android NDK is required; set NDK_BUILD or ANDROID_NDK_HOME."
say "[release] $NAME $VERSION"
say "[ndk]     $NDK_BUILD_BIN"

for tool in base64 gzip sed; do
    command -v "$tool" >/dev/null 2>&1 || die "'$tool' is required to pack the launcher"
done

# ------------------------------------------------------------------------------
# Arguments
# ------------------------------------------------------------------------------
EXTRA=""
for arg in "$@"; do
    case "$arg" in
        clean) say "[clean]   build/ obj/ libs/ (preserving out/ configuration)"; rm -rf build obj libs; rm -f out/"$NAME"-*.sh ;;
        *)     EXTRA="$EXTRA $arg" ;;
    esac
done

JOBS=$(nproc 2>/dev/null || echo 2)
[ "$JOBS" -lt 2 ] && JOBS=2

# ------------------------------------------------------------------------------
# Build
# ------------------------------------------------------------------------------
# Discard build caches from an unknown/older release. The ZIP previously
# shipped native version 1.0.168 alongside source version 1.0.170.
NATIVE_BIN="libs/$TARGET_ABI/$MODULE"
if [ -d obj ] || [ -d libs ]; then
    if ! native_matches_release "$NATIVE_BIN"; then
        say "[refresh] stale or unverified native cache; rebuilding this release"
        rm -rf obj libs
    fi
fi
# Remove leftovers from older multi-ABI builds so they cannot be packed.
for stale in libs/* obj/local/*; do
    [ -d "$stale" ] || continue
    [ "$(basename "$stale")" = "$TARGET_ABI" ] || rm -rf "$stale"
done
build_native() {
    "$NDK_BUILD_BIN" \
        NDK_PROJECT_PATH="$ROOT" \
        NDK_APPLICATION_MK="$ROOT/jni/Application.mk" \
        APP_ABI="$TARGET_ABI" \
        -j"$JOBS" $EXTRA
}
say "[build]   $TARGET_ABI -j$JOBS / native UI: $UI_BUILD"
build_native

[ -f "$NATIVE_BIN" ] || die "arm64-v8a binary missing: ndk-build did not produce $NATIVE_BIN"
if ! native_matches_release "$NATIVE_BIN"; then
    say "[refresh] native version/UI mismatch after build; retrying from clean objects"
    rm -rf obj libs
    build_native
    [ -s "$NATIVE_BIN" ] || die "native binary missing after clean retry: $NATIVE_BIN"
    native_matches_release "$NATIVE_BIN" || die "native executable still differs from release $VERSION / UI $UI_BUILD; cannot package stale executable"
fi

# ------------------------------------------------------------------------------
# Pack: libs/<abi>/<MODULE>  ->  one embedded block per ABI in the launcher
# ------------------------------------------------------------------------------
# The distributable output directory contains one launcher.
mkdir -p out
LAUNCHER="out/$NAME-$VERSION.sh"
for _old_launcher in out/"$NAME"-*.sh; do
    [ -f "$_old_launcher" ] || continue
    [ "$_old_launcher" = "$LAUNCHER" ] || rm -f "$_old_launcher"
done
rm -f "$LAUNCHER"
HEADER="$ROOT/tools_launcher_header.tmpl"
[ -f "$HEADER" ] || die "launcher template missing: $HEADER"

# Stamp the release using the content of every ABI, asset, and launcher template.
# This avoids a stale executable being accepted because of reused timestamps.
BUILD_ID=$(
    {
        find libs -type f -name "$MODULE" -print
        if [ -d assets ]; then find assets -type f -print; fi
        printf '%s\n' "$ROOT/tools_launcher_header.tmpl"
    } | LC_ALL=C sort | while IFS= read -r file; do cksum "$file"; done | cksum | awk '{ print $1 "-" $2 }'
)
[ -n "$BUILD_ID" ] || die "could not calculate build fingerprint"

sed -e "s/@NAME@/$NAME/g" \
    -e "s/@VERSION@/$VERSION/g" \
    -e "s/@BUILD_ID@/$BUILD_ID/g" \
    -e "s/@UI_BUILD@/$UI_BUILD/g" \
    -e "s/@DATE@/$(date -u '+%Y-%m-%d %H:%M UTC' 2>/dev/null || echo unknown)/" \
    "$HEADER" > "$LAUNCHER"
COUNT=0
BINSIZES=""
for abidir in "libs/$TARGET_ABI"; do
    [ -d "$abidir" ] || continue
    abi=$(basename "$abidir")
    src="$abidir/$MODULE"
    [ -f "$src" ] || { say "[skip]    $abi: no $MODULE"; continue; }

    raw=$(wc -c < "$src" | tr -d ' ')
    BINSIZES="$BINSIZES$abi $raw
"

    # Each payload line is '#'-prefixed so the whole launcher stays a valid
    # shell script even if its exec at the end ever falls through.
    {
        printf '\n#__BIN_%s__\n' "$abi"
        gzip -9c "$src" | base64 | sed 's/^/#/'
        printf '#__END__\n'
    } >> "$LAUNCHER"

    say "[pack]    $abi  ($raw bytes raw)"
    COUNT=$((COUNT + 1))
done

[ "$COUNT" -gt 0 ] || die "No binary packed. Check APP_ABI in jni/Application.mk."

# Unpacked size per ABI, so a start can tell an up-to-date binary from a stale
# one without decoding several megabytes of payload first.
{
    printf '\n#__BINSIZES__\n'
    printf '%s' "$BINSIZES" | sed 's/^/#/'
    printf '#__END__\n'
} >> "$LAUNCHER"

# ------------------------------------------------------------------------------
# Assets ride in the same file. They are NOT compiled in: a 3.7 MB model as a C
# array makes the on-device build crawl. The manifest records each size so the
# launcher can skip assets already written.
# ------------------------------------------------------------------------------
ASSETS=0
if [ -d assets ]; then
    MANIFEST=""
    for asset in assets/*; do
        [ -f "$asset" ] || continue
        aname=$(basename "$asset")
        asize=$(wc -c < "$asset" | tr -d ' ')
        {
            printf '\n#__ASSET_%s__\n' "$aname"
            gzip -9c "$asset" | base64 | sed 's/^/#/'
            printf '#__END__\n'
        } >> "$LAUNCHER"
        MANIFEST="$MANIFEST$aname $asize
"
        say "[asset]   $aname  ($asize bytes raw)"
        ASSETS=$((ASSETS + 1))
    done
    if [ "$ASSETS" -gt 0 ]; then
        {
            printf '\n#__MANIFEST__\n'
            printf '%s' "$MANIFEST" | sed 's/^/#/'
            printf '#__END__\n'
        } >> "$LAUNCHER"
    fi
fi

[ "$ASSETS" -gt 0 ] || say "[warn]    assets/ is empty: the preview card will say so at runtime"


# Remove build-only comments; preserve payload blocks and runtime notices.
sh "$PROTECT" "$LAUNCHER" || die "launcher protection failed"
grep -q "^#__BIN_${TARGET_ABI}__$" "$LAUNCHER" || die "protected launcher lost embedded binary"
if [ "$ASSETS" -gt 0 ]; then
    grep -q '^#__MANIFEST__$' "$LAUNCHER" || die "protected launcher lost asset manifest"
fi
say "[protect] launcher initialization and packaging routines processed"

chmod 755 "$LAUNCHER"

# Self-check: the launcher must be able to list what it carries.
sh "$LAUNCHER" --info >/dev/null 2>&1 || die "packed launcher failed its own --info check"

packed=$(wc -c < "$LAUNCHER" | tr -d ' ')
say ""
say "[done]    $LAUNCHER  ($packed bytes, $COUNT ABI + $ASSETS assets embedded)"
say "          run it:  sh $NAME-$VERSION.sh"
say "          inspect: sh $NAME-$VERSION.sh --info"
if command -v sha256sum >/dev/null 2>&1; then
    say "          sha256:  $(sha256sum "$LAUNCHER" | cut -d' ' -f1)"
fi
