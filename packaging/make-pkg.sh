#!/usr/bin/env bash
# Builds the macOS installer and per-plugin zips from a finished CMake build.
#
# Usage: packaging/make-pkg.sh [build-dir] [output-dir]
#   build-dir   CMake build tree          (default: build)
#   output-dir  where artefacts land      (default: dist)
# Env:  VERSION  package version          (default: 1.0.0)
#
# Produces:
#   <output-dir>/DJDD-VSTs-macOS.pkg      unsigned installer: VST3s to
#                                         /Library/Audio/Plug-Ins/VST3,
#                                         AUs to /Library/Audio/Plug-Ins/Components
#   <output-dir>/macos/<Product>-macOS.zip  per-plugin VST3 + AU + Standalone
set -euo pipefail

BUILD_DIR="${1:-build}"
OUT_DIR="${2:-dist}"
VERSION="${VERSION:-1.0.0}"

mkdir -p "$OUT_DIR/macos"
# Resolve to absolute paths before we start cd-ing around for ditto.
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

VST3_ROOT="$STAGE/vst3-root/Library/Audio/Plug-Ins/VST3"
AU_ROOT="$STAGE/au-root/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3_ROOT" "$AU_ROOT"

shopt -s nullglob
vst3_bundles=("$BUILD_DIR"/*_artefacts/Release/VST3/*.vst3)
au_bundles=("$BUILD_DIR"/*_artefacts/Release/AU/*.component)
standalone_apps=("$BUILD_DIR"/*_artefacts/Release/Standalone/*.app)

if [ "${#vst3_bundles[@]}" -eq 0 ]; then
    echo "error: no VST3 bundles found under $BUILD_DIR/*_artefacts/Release/VST3" >&2
    exit 1
fi

echo "Packaging ${#vst3_bundles[@]} VST3, ${#au_bundles[@]} AU, ${#standalone_apps[@]} Standalone (version $VERSION)"

for bundle in "${vst3_bundles[@]}"; do
    ditto "$bundle" "$VST3_ROOT/$(basename "$bundle")"
done
for bundle in "${au_bundles[@]}"; do
    ditto "$bundle" "$AU_ROOT/$(basename "$bundle")"
done

# Component packages, one per format, then a single product archive.
pkgbuild \
    --root "$STAGE/vst3-root" \
    --identifier "online.djdd.vst3" \
    --version "$VERSION" \
    --install-location "/" \
    "$STAGE/DJDD-VST3.pkg"

pkgbuild \
    --root "$STAGE/au-root" \
    --identifier "online.djdd.au" \
    --version "$VERSION" \
    --install-location "/" \
    "$STAGE/DJDD-AU.pkg"

productbuild \
    --package "$STAGE/DJDD-VST3.pkg" \
    --package "$STAGE/DJDD-AU.pkg" \
    "$OUT_DIR/DJDD-VSTs-macOS.pkg"

echo "Built $OUT_DIR/DJDD-VSTs-macOS.pkg"

# Per-plugin zips: VST3 + matching AU + matching Standalone app.
for bundle in "${vst3_bundles[@]}"; do
    product="$(basename "$bundle" .vst3)"
    plugin_stage="$STAGE/zip/$product"
    mkdir -p "$plugin_stage"
    ditto "$bundle" "$plugin_stage/$product.vst3"

    for au in "${au_bundles[@]}"; do
        if [ "$(basename "$au" .component)" = "$product" ]; then
            ditto "$au" "$plugin_stage/$product.component"
        fi
    done
    for app in "${standalone_apps[@]}"; do
        if [ "$(basename "$app" .app)" = "$product" ]; then
            ditto "$app" "$plugin_stage/$product.app"
        fi
    done

    zip_name="$(echo "$product" | tr ' ' '-')-macOS.zip"
    ditto -c -k --keepParent "$plugin_stage" "$OUT_DIR/macos/$zip_name"
    echo "Built $OUT_DIR/macos/$zip_name"
done
