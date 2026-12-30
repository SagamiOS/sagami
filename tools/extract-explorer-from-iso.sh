#!/bin/sh
# Extract Explorer.exe from YOUR OWN Windows ISO, for local
# compatibility testing only.
#
# Explorer.exe and the other Windows binaries are Microsoft
# copyrighted material. This script never bundles, uploads, or
# redistributes them: it reads an ISO you supply, writes the
# extracted file to a local directory OUTSIDE this repository
# (default /tmp/sagami-explorer), and refuses to write into the
# repository tree. Do not commit the output, do not put it in a
# release ISO, and delete it when you are done testing.
#
# Usage:
#   tools/extract-explorer-from-iso.sh <windows.iso> [output-dir]
#
# Needs: 7z (to read the ISO / install.wim) and wimlib-imagex
# (to extract from install.wim). On Debian/Ubuntu:
#   sudo apt install p7zip-full wimtools
# If the ISO uses install.esd instead of install.wim, wimlib can
# still read it. The image index defaults to 1; override with
# WIM_INDEX=<n> (list them with: wimlib-imagex info install.wim).
#
# After extraction, analyse what the runtime still needs:
#   tools/pe-imports.py /tmp/sagami-explorer/explorer.exe
# and, in the SagamiOS Terminal (after copying the file into the
# filesystem, e.g. to /tmp/explorer.exe):
#   win32 /tmp/explorer.exe
# Expect it to stop early: extracting the .exe alone does not bring
# its DLLs, resources, or registry, and the runtime reimplements
# the system DLLs instead of loading Microsoft's. See
# docs/explorer-compatibility.md for the honest status.
set -eu

iso="${1:-}"
out="${2:-/tmp/sagami-explorer}"
if [ -z "$iso" ]; then
    echo "usage: $0 <windows.iso> [output-dir]" >&2
    exit 2
fi
if [ ! -f "$iso" ]; then
    echo "extract-explorer: ISO not found: $iso" >&2
    exit 2
fi

# Refuse to write anywhere inside this repository. Resolve the
# output path before creating it, so a refused run does not even
# leave an empty directory in the repository tree.
repo="$(cd "$(dirname "$0")/.." && pwd)"
case "$out" in
    /*) out_abs="$out" ;;
    *) out_abs="$(pwd)/$out" ;;
esac
case "$out_abs" in
    "$repo"|"$repo"/*)
        echo "extract-explorer: refusing to write Microsoft binaries" >&2
        echo "into the repository ($out_abs). Pick a directory" >&2
        echo "outside it, e.g. /tmp/sagami-explorer." >&2
        exit 2
        ;;
esac
mkdir -p "$out"
out_abs="$(cd "$out" && pwd)"
case "$out_abs" in
    "$repo"|"$repo"/*)
        echo "extract-explorer: refusing to write Microsoft binaries" >&2
        echo "into the repository ($out_abs). Pick a directory" >&2
        echo "outside it, e.g. /tmp/sagami-explorer." >&2
        exit 2
        ;;
esac

command -v 7z >/dev/null 2>&1 || {
    echo "extract-explorer: 7z not found (apt install p7zip-full)" >&2
    exit 2
}
command -v wimlib-imagex >/dev/null 2>&1 || {
    echo "extract-explorer: wimlib-imagex not found (apt install wimtools)" >&2
    exit 2
}

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT INT TERM

echo "extract-explorer: reading $iso"
# The Windows image lives in sources/install.wim (or .esd).
if ! 7z e -y -o"$work" "$iso" sources/install.wim >/dev/null 2>&1; then
    if ! 7z e -y -o"$work" "$iso" sources/install.esd >/dev/null 2>&1; then
        echo "extract-explorer: no sources/install.wim or" >&2
        echo "sources/install.esd in this ISO; is it a Windows" >&2
        echo "installation ISO?" >&2
        exit 1
    fi
fi
wim="$work/install.wim"
[ -f "$wim" ] || wim="$work/install.esd"

index="${WIM_INDEX:-1}"
echo "extract-explorer: extracting Windows/explorer.exe" \
     "(image index $index)"
wimlib-imagex extract "$wim" "$index" Windows/explorer.exe \
    --dest-dir="$out_abs" --no-acls

exe="$out_abs/explorer.exe"
if [ ! -f "$exe" ]; then
    echo "extract-explorer: extraction produced no explorer.exe" >&2
    exit 1
fi
echo "extract-explorer: wrote $exe ($(wc -c < "$exe") bytes)"
if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$exe"
fi
echo "Local testing only: do not commit or redistribute this file."
echo "Next: tools/pe-imports.py $exe"
