#!/bin/bash
# Merge the Intel and Apple Silicon zips made by build_package.sh into universal
# ones, written to the current directory.
#
# Usage: merge_universal.sh <dir with -mac-intel.zips> <dir with -mac-arm64.zips>
set -euo pipefail

intel_dir="$1"
arm_dir="$2"
outdir="$PWD"
workdir=$(mktemp -d)
trap 'rm -rf "$workdir"' EXIT

# codesign's _CodeSignature differs per architecture, it is recreated below
list_files() {
    (cd "$1" && find . -type f ! -path '*/_CodeSignature/*' | sort)
}

for intel_zip in "$intel_dir"/*-mac-intel.zip; do
    base=$(basename "$intel_zip" -mac-intel.zip)
    intel="$workdir/$base/intel"
    arm="$workdir/$base/arm64"
    mkdir "$workdir/$base"
    unzip -q "$intel_zip" -d "$intel"
    unzip -q "$arm_dir/$base-mac-arm64.zip" -d "$arm"

    # Both apps have to consist of the same files
    diff <(list_files "$intel") <(list_files "$arm")

    # Merge the binaries into the Intel app, all other files have to be equal
    binaries=()
    while IFS= read -r file; do
        if lipo -archs "$intel/$file" >/dev/null 2>&1; then
            lipo -create "$intel/$file" "$arm/$file" -output "$intel/$file"
            lipo "$intel/$file" -verify_arch x86_64 arm64
            binaries+=("$file")
        else
            cmp "$intel/$file" "$arm/$file"
        fi
    done < <(list_files "$intel")

    # Sign the libraries first, signing the executable seals the whole app
    for file in "${binaries[@]}"; do
        case "$file" in
            */Contents/libs/*) codesign -f -s - "$intel/$file" ;;
        esac
    done
    for file in "${binaries[@]}"; do
        case "$file" in
            */Contents/MacOS/*) codesign -f -s - "$intel/$file" ;;
        esac
    done

    (cd "$intel" && zip -q -r -X "$outdir/$base-mac.zip" *.app)
done
