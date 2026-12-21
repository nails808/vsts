#!/usr/bin/env bash
# Builds the macOS installers and per-plugin zips from a finished CMake build.
#
# Usage: packaging/make-pkg.sh [build-dir] [output-dir]
#   build-dir   CMake build tree          (default: build)
#   output-dir  where artefacts land      (default: dist)
# Env:  VERSION  package version          (default: 1.0.0)
#
# Produces:
#   <output-dir>/DJDD-VSTs-macOS.pkg        unsigned suite installer:
#                                           VST3s -> /Library/Audio/Plug-Ins/VST3,
#                                           AUs   -> /Library/Audio/Plug-Ins/Components,
#                                           standalone apps (DJDD-303/808/909/SEQ
#                                           only) -> /Applications
#   <output-dir>/macos/<Product>-macOS.zip  per-plugin zip containing ONLY
#                                           <Product>-Installer.pkg (installs that
#                                           plugin's VST3 + AU, plus its .app to
#                                           /Applications for 303/808/909/SEQ)
#                                           and README.txt. No bare
#                                           .vst3/.component/.app in buyer zips.
#   <output-dir>/noise-vst-mac.zip          noise VST3 + AU + install README
#                                           (unchanged; noise has no standalone)
#
# Standalone apps exist ONLY for DJDD-303, DJDD-808, DJDD-909 and DJDD-SEQ
# (CMake STANDALONE option). Any other .app found in the build tree (stale
# artefacts from before 21 Dec 2026) is ignored, never packaged.
#
# noise is NOT part of the US$20 FX suite: it is excluded from the .pkg
# and the per-plugin suite zips, and shipped only as noise-vst-mac.zip
# with the US$29 noise bundle.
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

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

# The only products with a standalone app.
STANDALONE_PRODUCTS=("DJDD-303" "DJDD-808" "DJDD-909" "DJDD-SEQ")

is_standalone_product() {
    local product="$1" p
    for p in "${STANDALONE_PRODUCTS[@]}"; do
        [ "$p" = "$product" ] && return 0
    done
    return 1
}

# build_pkg <root> <identifier> <outfile>
# Component package installing <root> at /. Bundles are marked
# non-relocatable so .apps always land in /Applications (pkgbuild would
# otherwise happily reinstall over a copy found anywhere on disk).
build_pkg() {
    local root="$1" identifier="$2" outfile="$3"
    local plist="$STAGE/component-$(basename "$outfile" .pkg).plist"
    pkgbuild --analyze --root "$root" "$plist" >/dev/null
    local i=0
    while /usr/libexec/PlistBuddy -c "Print :$i:BundleIsRelocatable" "$plist" >/dev/null 2>&1; do
        /usr/libexec/PlistBuddy -c "Set :$i:BundleIsRelocatable false" "$plist"
        i=$((i + 1))
    done
    pkgbuild \
        --root "$root" \
        --component-plist "$plist" \
        --identifier "$identifier" \
        --version "$VERSION" \
        --install-location "/" \
        "$outfile"
}

# write_readme <product> <has-standalone:0|1> <outfile>
write_readme() {
    local product="$1" has_standalone="$2" outfile="$3"
    local file_base slug
    file_base="$(echo "$product" | tr ' ' '-')"
    slug="$(echo "$product" | tr '[:upper:] ' '[:lower:]-' | tr -cd 'a-z0-9-')"
    {
        cat <<EOF
$product for macOS (VST3 + AU$( [ "$has_standalone" = 1 ] && echo " + standalone app" ))
$(printf '=%.0s' $(seq 1 $(( ${#product} + 30 ))))

Install
-------
1. Unzip this download, then double-click $file_base-Installer.pkg
   and follow the installer. It installs:
     $product.vst3       ->  /Library/Audio/Plug-Ins/VST3/
     $product.component  ->  /Library/Audio/Plug-Ins/Components/
EOF
        if [ "$has_standalone" = 1 ]; then
            cat <<EOF
     $product.app        ->  /Applications/
EOF
        fi
        cat <<EOF
   macOS will ask for your administrator password - that is normal.
2. Rescan plugins in your DAW (or restart it). $product appears in
   the plugin list under DJDD. Logic users: it is an Audio Unit.
EOF
        if [ "$has_standalone" = 1 ]; then
            cat <<EOF
3. The standalone app is in your Applications folder as $product -
   open it to play without a DAW.
EOF
        fi
        cat <<EOF

Activate your licence
---------------------
$product is a paid plugin with no demo mode: it stays silent until
activated. Open it in your DAW$( [ "$has_standalone" = 1 ] && echo " (or open the standalone app)" ),
then paste the licence key from your Gumroad receipt / library page
into the activation panel. You only do this once; it stays activated
on this computer afterwards, including offline.

Online manual
-------------
Full manual for $product: https://vst.djdd.online/$slug

If macOS blocks the installer (Gatekeeper)
------------------------------------------
This installer is not code-signed or notarised yet, so Gatekeeper may
refuse to open it. Right-click (or Control-click) the .pkg and choose
Open, then confirm. If that option is not offered, go to System
Settings > Privacy & Security and click "Open Anyway" next to the
blocked installer message, then run it again.
EOF
    } > "$outfile"
}

shopt -s nullglob
all_vst3=("$BUILD_DIR"/*_artefacts/Release/VST3/*.vst3)
all_au=("$BUILD_DIR"/*_artefacts/Release/AU/*.component)
all_apps=("$BUILD_DIR"/*_artefacts/Release/Standalone/*.app)

# Split noise out of the FX suite artefacts, and keep standalone apps
# for the four instrument products only.
vst3_bundles=() au_bundles=() standalone_apps=()
noise_vst3="" noise_au=""
for bundle in "${all_vst3[@]}"; do
    if [ "$(basename "$bundle")" = "noise.vst3" ]; then
        noise_vst3="$bundle"
    else
        vst3_bundles+=("$bundle")
    fi
done
for bundle in "${all_au[@]}"; do
    if [ "$(basename "$bundle")" = "noise.component" ]; then
        noise_au="$bundle"
    else
        au_bundles+=("$bundle")
    fi
done
for app in "${all_apps[@]}"; do
    app_product="$(basename "$app" .app)"
    if is_standalone_product "$app_product"; then
        standalone_apps+=("$app")
    else
        echo "note: ignoring standalone app for $app_product (standalone is 303/808/909/SEQ only)"
    fi
done

if [ "${#vst3_bundles[@]}" -eq 0 ]; then
    echo "error: no VST3 bundles found under $BUILD_DIR/*_artefacts/Release/VST3" >&2
    exit 1
fi
for p in "${STANDALONE_PRODUCTS[@]}"; do
    found=0
    for app in "${standalone_apps[@]}"; do
        [ "$(basename "$app" .app)" = "$p" ] && found=1
    done
    [ "$found" = 1 ] || echo "warning: standalone $p.app not found in build tree" >&2
done

echo "Packaging ${#vst3_bundles[@]} VST3, ${#au_bundles[@]} AU, ${#standalone_apps[@]} Standalone (version $VERSION)"

#==============================================================================
# Suite installer: one component package per destination, combined into a
# single product archive.
VST3_ROOT="$STAGE/vst3-root/Library/Audio/Plug-Ins/VST3"
AU_ROOT="$STAGE/au-root/Library/Audio/Plug-Ins/Components"
APP_ROOT="$STAGE/app-root/Applications"
mkdir -p "$VST3_ROOT" "$AU_ROOT" "$APP_ROOT"

for bundle in "${vst3_bundles[@]}"; do
    ditto "$bundle" "$VST3_ROOT/$(basename "$bundle")"
done
for bundle in "${au_bundles[@]}"; do
    ditto "$bundle" "$AU_ROOT/$(basename "$bundle")"
done
for app in "${standalone_apps[@]}"; do
    ditto "$app" "$APP_ROOT/$(basename "$app")"
done

build_pkg "$STAGE/vst3-root" "online.djdd.vst3" "$STAGE/DJDD-VST3.pkg"
build_pkg "$STAGE/au-root" "online.djdd.au" "$STAGE/DJDD-AU.pkg"

suite_packages=(--package "$STAGE/DJDD-VST3.pkg" --package "$STAGE/DJDD-AU.pkg")
if [ "${#standalone_apps[@]}" -gt 0 ]; then
    build_pkg "$STAGE/app-root" "online.djdd.standalone" "$STAGE/DJDD-Standalone.pkg"
    suite_packages+=(--package "$STAGE/DJDD-Standalone.pkg")
fi

productbuild "${suite_packages[@]}" "$OUT_DIR/DJDD-VSTs-macOS.pkg"
echo "Built $OUT_DIR/DJDD-VSTs-macOS.pkg"

#==============================================================================
# Per-plugin zips: <Product>-Installer.pkg + README.txt, nothing else.
for bundle in "${vst3_bundles[@]}"; do
    product="$(basename "$bundle" .vst3)"
    file_base="$(echo "$product" | tr ' ' '-')"
    slug="$(echo "$product" | tr '[:upper:] ' '[:lower:]-' | tr -cd 'a-z0-9-')"

    # Installer payload root mirrors the destination filesystem.
    pkg_root="$STAGE/plugin-pkg/$product/root"
    mkdir -p "$pkg_root/Library/Audio/Plug-Ins/VST3" \
             "$pkg_root/Library/Audio/Plug-Ins/Components"
    ditto "$bundle" "$pkg_root/Library/Audio/Plug-Ins/VST3/$product.vst3"

    for au in "${au_bundles[@]}"; do
        if [ "$(basename "$au" .component)" = "$product" ]; then
            ditto "$au" "$pkg_root/Library/Audio/Plug-Ins/Components/$product.component"
        fi
    done

    has_standalone=0
    if is_standalone_product "$product"; then
        for app in "${standalone_apps[@]}"; do
            if [ "$(basename "$app" .app)" = "$product" ]; then
                mkdir -p "$pkg_root/Applications"
                ditto "$app" "$pkg_root/Applications/$product.app"
                has_standalone=1
            fi
        done
        [ "$has_standalone" = 1 ] || \
            echo "warning: $product standalone app missing, installer will be plugin-only" >&2
    fi

    zip_stage="$STAGE/zip/$product"
    mkdir -p "$zip_stage"
    build_pkg "$pkg_root" "online.djdd.$slug" "$zip_stage/$file_base-Installer.pkg"
    write_readme "$product" "$has_standalone" "$zip_stage/README.txt"

    zip_name="$file_base-macOS.zip"
    ditto -c -k "$zip_stage" "$OUT_DIR/macos/$zip_name"
    echo "Built $OUT_DIR/macos/$zip_name"
done

#==============================================================================
# noise zip: VST3 + AU + install README (user Library paths, quarantine
# step). Kept out of the suite .pkg above on purpose. Unchanged.
if [ -n "$noise_vst3" ]; then
    noise_stage="$STAGE/noise-zip"
    mkdir -p "$noise_stage"
    ditto "$noise_vst3" "$noise_stage/noise.vst3"
    if [ -n "$noise_au" ]; then
        ditto "$noise_au" "$noise_stage/noise.component"
    fi
    cp "$SCRIPT_DIR/noise/README-mac.txt" "$noise_stage/README.txt"
    ditto -c -k "$noise_stage" "$OUT_DIR/noise-vst-mac.zip"
    echo "Built $OUT_DIR/noise-vst-mac.zip"
else
    echo "warning: noise.vst3 not found, skipping noise-vst-mac.zip" >&2
fi
