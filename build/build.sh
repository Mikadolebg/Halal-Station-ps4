#!/usr/bin/env bash
# Builds this copy of Halal Station. Linux or WSL; on Windows use build.bat.
#
#   build/build.sh                 the light package, in out/, and what the
#                                  consoles update themselves with
#   build/build.sh complete        the same, and the complete package, with the
#                                  apps in it (tools/packages.py brings them)
#   build/build.sh test [NAME]     host tests, or tests/test_NAME.c alone
#                                  (system gcc; AddressSanitizer and UBSan,
#                                  then ThreadSanitizer for what several
#                                  threads share)
#   build/build.sh render [NAME]   plays tools/render/*.txt, or the one named,
#                                  and writes the screens in out/renders/
#
# What is missing (nix-portable, nixpkgs, the toolchain sources) is fetched
# once; after that, the Nix store of this machine keeps the toolchain.
set -euo pipefail

BUILD_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(dirname "$BUILD_DIR")"
. "$BUILD_DIR/pins.env"
TOOLCHAIN="$BUILD_DIR/toolchain"
NP="$TOOLCHAIN/nix-portable-$NIX_PORTABLE_VERSION"
# Derived, safe to delete: unpacked nixpkgs, the compiled copy of ROOT, the
# host test binaries.
CACHE="${HALAL_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/halal-station}"
NIXPKGS="$CACHE/nixpkgs-$NIXPKGS_REV"
WORK="$CACHE/work"
MBEDTLS="$CACHE/mbedtls-$MBEDTLS_VERSION"
WEBP="$CACHE/libwebp-$WEBP_VERSION"
# Compilers at the same time: the machine keeps cores for its user.
JOBS="${JOBS:-$(($(nproc) > 5 ? $(nproc) - 3 : $(nproc)))}"
# The package under its content ID, as PkgTool names it, and the name it is
# given in out/.
PKG=IV0000-HLST00001_00-HALALSTATION0000.pkg
NAME=Halal-Station

die()
{
    echo "build: $*" >&2
    exit 1
}

need_tools()
{
    local tool
    for tool in "$@"; do
        command -v "$tool" >/dev/null 2>&1 || die "missing tool '$tool' (install it in this Linux/WSL system)"
    done
}

# local_or_fetch URL FILE SHA256: keeps FILE if it is there with the right
# checksum, otherwise downloads it. Never keeps a file with a wrong checksum.
local_or_fetch()
{
    local url=$1 file=$2 sum=$3
    if [ -f "$file" ]; then
        echo "$sum  $file" | sha256sum -c --status && return 0
        echo "== $file does not match build/pins.env: downloading it again"
    fi
    need_tools curl
    echo "== download $url"
    mkdir -p "$(dirname "$file")"
    curl -fL --retry 3 -o "$file.part" "$url" || die "download failed: $url"
    if ! echo "$sum  $file.part" | sha256sum -c --status; then
        rm -f "$file.part"
        die "checksum mismatch for $url (expected $sum)"
    fi
    mv -f "$file.part" "$file"
}

# nixpkgs is unpacked once and passed as a local path: given as a URL, Nix
# would check it again online whenever its tarball cache expires.
prepare_nix()
{
    need_tools sha256sum tar
    local_or_fetch \
        "https://github.com/DavHau/nix-portable/releases/download/$NIX_PORTABLE_VERSION/nix-portable-x86_64" \
        "$NP" "$NIX_PORTABLE_SHA256"
    chmod +x "$NP"
    [ -f "$NIXPKGS/default.nix" ] && return 0
    local archive="$TOOLCHAIN/nixpkgs-$NIXPKGS_REV.tar.gz"
    local_or_fetch "https://github.com/NixOS/nixpkgs/archive/$NIXPKGS_REV.tar.gz" "$archive" "$NIXPKGS_SHA256"
    echo "== unpack nixpkgs"
    rm -rf "$NIXPKGS.part"
    mkdir -p "$NIXPKGS.part"
    tar -xzf "$archive" -C "$NIXPKGS.part" --strip-components=1 || die "cannot unpack $archive"
    mv "$NIXPKGS.part" "$NIXPKGS"
}

# Mbed TLS and Mozilla's roots, for the updates.
prepare_tls()
{
    need_tools sha256sum tar bzip2
    local archive="$TOOLCHAIN/mbedtls-$MBEDTLS_VERSION.tar.bz2"
    local_or_fetch "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$MBEDTLS_VERSION/mbedtls-$MBEDTLS_VERSION.tar.bz2" \
        "$archive" "$MBEDTLS_SHA256"
    if [ ! -f "$MBEDTLS/include/mbedtls/ssl.h" ]; then
        echo "== unpack Mbed TLS $MBEDTLS_VERSION"
        rm -rf "$MBEDTLS.part"
        mkdir -p "$MBEDTLS.part"
        tar -xjf "$archive" -C "$MBEDTLS.part" --strip-components=1 || die "cannot unpack $archive"
        mv "$MBEDTLS.part" "$MBEDTLS"
    fi
    CACERT="$TOOLCHAIN/cacert-$CACERT_DATE.pem"
    local_or_fetch "https://curl.se/ca/cacert-$CACERT_DATE.pem" "$CACERT" "$CACERT_SHA256"
}

# The decoder of the images.
prepare_webp()
{
    need_tools sha256sum tar
    local archive="$TOOLCHAIN/libwebp-$WEBP_VERSION.tar.gz"
    local_or_fetch "https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-$WEBP_VERSION.tar.gz" \
        "$archive" "$WEBP_SHA256"
    [ -f "$WEBP/src/webp/decode.h" ] && return 0
    echo "== unpack libwebp $WEBP_VERSION"
    rm -rf "$WEBP.part"
    mkdir -p "$WEBP.part"
    tar -xzf "$archive" -C "$WEBP.part" --strip-components=1 || die "cannot unpack $archive"
    mv "$WEBP.part" "$WEBP"
}

# Copies ROOT to WORK on the Linux filesystem (building on a Windows drive
# is slow, and PkgTool fails there). out/ stays in WORK between runs, so
# builds are incremental.
sync_work()
{
    need_tools rsync
    mkdir -p "$WORK"
    # What this clone keeps to itself (films, drafts) is not built.
    local mine=()
    [ ! -f "$ROOT/.git/info/exclude" ] || mine=(--exclude-from="$ROOT/.git/info/exclude")
    rsync -a --delete --exclude '.git' --exclude '/build/toolchain' --exclude '/build/fonts' --exclude '__pycache__' \
        --exclude '/out' "${mine[@]}" "$ROOT/" "$WORK/"
    # Nix hashes the files it imports from build/ with their execute bit,
    # and a Windows drive shows every file as executable: without this, a
    # copy on a Windows drive and a Linux clone would evaluate to different
    # toolchains.
    find "$WORK/build" -type f -exec chmod 644 {} +
}

# nix_shell COMMAND: runs COMMAND in WORK with the tools of shell.nix.
# (nix-portable ignores an exported NIX_PATH: nixpkgs is passed with -I.)
nix_shell()
{
    (cd "$WORK" && "$NP" nix-shell -I "nixpkgs=$NIXPKGS" build/shell.nix --run "$1")
}

# build [complete]
build()
{
    local target=light
    if [ "${1:-}" = complete ]; then
        target="light complete"
        [ -f "$ROOT/data/packages/list" ] || die "data/packages/ is missing: python3 tools/packages.py brings it"
    fi
    prepare_nix
    prepare_tls
    prepare_webp
    sync_work
    nix_shell "nice make -s -j$JOBS MBEDTLS=$MBEDTLS CACERT=$CACERT WEBP=$WEBP $target"
    mkdir -p "$ROOT/out"
    # The ELF file (with symbols) places the addresses of a crash report.
    cp -f "$WORK/out/eboot.bin" "$WORK/out/app.elf" "$ROOT/out/"
    cp -f "$WORK/out/light/$PKG" "$ROOT/out/$NAME.pkg"
    # What a release has beside the packages, for the consoles to update
    # themselves.
    cp -f "$WORK/out/manifest" "$ROOT/out/$NAME.manifest"
    cp -f "$WORK/out/$NAME.update" "$ROOT/out/"
    [ "${1:-}" != complete ] || cp -f "$WORK/out/complete/$PKG" "$ROOT/out/$NAME-Complete.pkg"
    (cd "$ROOT/out" && sha256sum "$NAME"*.pkg)
    echo "== OK: $ROOT/out"
}

# The tests of what several threads share.
THREADED="test_canvas test_paint test_gallery test_shelf test_update"

# The sources of the app that run anywhere: all but the console's.
app_sources()
{
    (cd "$WORK" && ls app/*.c common/*.c store/*.c net/*.c update/*.c | grep -v -e app/main.c -e app/pad.c -e app/video.c \
        -e common/crash.c -e common/tell.c -e common/heap_lock.c -e common/identity.c -e common/jailbreak.c -e store/installer_ps4.c)
}

# generated FOLDER: what is made from other files, for the host.
generated()
{
    mkdir -p "$1"
    python3 "$WORK/tools/i18n.py" c "$1/i18n_data.c" || die "the texts do not build (i18n/)"
    python3 "$WORK/tools/archive.py" "$1/art.bin" "$WORK"/art/*.webp "$WORK"/art/*.ttf "$WORK"/art/*.font || die "no art.bin"
    python3 "$WORK/tools/archive.py" "$1/catalog.bin" "$WORK/catalog/catalog.json" "$WORK"/catalog/images/*.webp || die "no catalog.bin"
}

host_tests()
{
    need_tools gcc make python3
    prepare_tls
    prepare_webp
    sync_work
    local out="$CACHE/tests" sources all san tag names name failed=0 run=() pids=() told=()
    mkdir -p "$out/logs"
    generated "$out/gen"
    python3 "$WORK/tools/embed.py" "$CACERT" "$out/gen/ca_bundle.c" ca_bundle || die "no roots"
    sources="$(app_sources | grep -v app/font.c | tr '\n' ' ')"
    all="$(cd "$WORK/tests" && ls test_${1:-*}.c | sed 's/\.c$//' | tr '\n' ' ')"
    # The sanitizers need a fixed address layout under WSL.
    command -v setarch >/dev/null && run=(setarch "$(uname -m)" -R)
    # What one sanitizer builds is run while the next one builds.
    for san in address,undefined thread; do
        tag=${san//,/-}
        names=$all
        [ "$san" = thread ] && names=$(for name in $THREADED; do [[ " $all " != *" $name "* ]] || echo "$name"; done)
        [ -n "$names" ] || continue
        make -s -C "$WORK" -j"$JOBS" -f tests/tests.mk OUT="$out/$tag" SAN="$san" GEN="$out/gen" MBEDTLS="$MBEDTLS" WEBP="$WEBP" \
            SOURCES="$sources" TESTS="$names" || die "the tests do not build"
        for name in $names; do
            mkdir -p "$out/run/$name-$tag"
            (cd "$out/run/$name-$tag" && "${run[@]}" timeout 300 "$out/$tag/$name" "$WORK" "$out/gen") > "$out/logs/$name-$tag" 2>&1 &
            pids+=($!)
            told+=("$name-$tag")
        done
    done
    for i in "${!pids[@]}"; do
        wait "${pids[$i]}" || { failed=1; echo "== ${told[$i]} FAILED"; }
        cat "$out/logs/${told[$i]}"
    done
    [ "$failed" = 0 ] || die "host tests failed"
    echo "== host tests OK"
}

render()
{
    [ -f "$ROOT/build/fonts/SST-Roman.otf" ] || die "build/fonts/ lacks the console fonts (docs/building.md)"
    need_tools python3
    prepare_nix
    prepare_tls
    prepare_webp
    sync_work
    generated "$CACHE/render"
    local out="$CACHE/render/out"
    rm -rf "${out:?}"
    mkdir -p "$out" "$ROOT/out/renders"
    # Built and run in the Nix shell: its libraries are not this system's.
    # Three scripts at a time, each in a folder of its own.
    cat > "$CACHE/render/run.sh" <<EOF
set -e
make -s -f tools/render/render.mk -j$JOBS OUT=$CACHE/render WEBP=$WEBP MBEDTLS=$MBEDTLS SOURCES="$(app_sources | tr '\n' ' ')"
ls tools/render/${1:-*}.txt | xargs -P 3 -I{} sh -c 'd=\$(mktemp -d) && s=\$PWD/{} && cd \$d && $CACHE/render/render $CACHE/render "$ROOT/build/fonts" $out < \$s; rc=\$?; rm -rf \$d; exit \$rc'
EOF
    (cd "$WORK" && "$NP" nix-shell -I "nixpkgs=$NIXPKGS" -p freetype.dev pkg-config gcc gnumake --run "bash $CACHE/render/run.sh") ||
        die "the screens are not drawn"
    python3 "$WORK/tools/render/png.py" "$out" "$ROOT/out/renders"
}

case "${1:-}" in
    "" | complete) build "${1:-}" ;;
    test) host_tests "${2:-}" ;;
    render) render "${2:-}" ;;
    *) die "usage: $0 [complete | test [NAME] | render [NAME]]" ;;
esac
