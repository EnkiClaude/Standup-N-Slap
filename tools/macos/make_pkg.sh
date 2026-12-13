#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Builds the macOS installer package (.pkg) from the built plugin artefacts. macOS only
# (pkgbuild, productbuild, plutil).
#
#   tools/macos/make_pkg.sh <artefact dir> <version> <out.pkg> [Developer ID Installer identity]
#
# One component package per format (AU, VST3, CLAP, stand-alone app), combined with a
# distribution file so the installer offers them as choices. Everything installs system-wide
# (/Library/Audio/Plug-Ins, /Applications). Without an identity the package is unsigned.
# Run from the repository root.
set -euo pipefail

ART=$1
VERSION=$2
OUT=$3
IDENTITY=${4:-}
PRODUCT="Standup-N-Slap"
ID="com.standupnslap.bass"
HERE="tools/macos/pkg"

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/components" "$WORK/resources" "$WORK/scripts"

# Numeric part only for the package version (CFBundle-style); the full version goes in the title.
PKGVERSION=${VERSION%%-*}

component() { # <choice id> <bundle path in ART> <install location>
    local choice=$1 bundle="$ART/$2" location=$3 root="$WORK/root-$1" plist="$WORK/$1.plist"
    [ -d "$bundle" ] || { echo "error: missing $bundle" >&2; exit 1; }
    mkdir -p "$root"
    cp -R "$bundle" "$root/"
    # Not relocatable: otherwise Installer "updates" an older copy wherever it finds one
    # (e.g. a build folder) instead of installing into the plug-in folder.
    pkgbuild --analyze --root "$root" "$plist"
    local i=0
    while plutil -extract "$i" xml1 -o /dev/null "$plist" > /dev/null 2>&1; do
        plutil -replace "$i.BundleIsRelocatable" -bool NO "$plist"
        plutil -replace "$i.BundleOverwriteAction" -string upgrade "$plist"
        i=$((i + 1))
    done
    [ "$i" -gt 0 ] || { echo "error: pkgbuild found no bundle in $root" >&2; exit 1; }
    local scripts=()
    if [ "$choice" = au ] || [ "$choice" = vst3 ] || [ "$choice" = clap ]; then
        scripts=(--scripts "$WORK/scripts")
    fi
    pkgbuild --root "$root" --component-plist "$plist" --install-location "$location" \
             --identifier "$ID.$choice" --version "$PKGVERSION" ${scripts[@]+"${scripts[@]}"} \
             "$WORK/components/$PRODUCT-$choice.pkg"
}

cp "$HERE/postinstall" "$WORK/scripts/postinstall"
chmod +x "$WORK/scripts/postinstall"

component au   "AU/$PRODUCT.component"   /Library/Audio/Plug-Ins/Components
component vst3 "VST3/$PRODUCT.vst3"      /Library/Audio/Plug-Ins/VST3
component clap "CLAP/$PRODUCT.clap"      /Library/Audio/Plug-Ins/CLAP
component app  "Standalone/$PRODUCT.app" /Applications

cp "$HERE/welcome.html" "$WORK/resources/welcome.html"
cp LICENSE "$WORK/resources/license.txt"
sed -e "s/@VERSION@/$VERSION/g" -e "s/@PKGVERSION@/$PKGVERSION/g" -e "s/@ID@/$ID/g" \
    "$HERE/distribution.xml" > "$WORK/distribution.xml"

SIGN=()
[ -n "$IDENTITY" ] && SIGN=(--sign "$IDENTITY")
mkdir -p "$(dirname "$OUT")"
productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK/components" \
             --resources "$WORK/resources" ${SIGN[@]+"${SIGN[@]}"} "$OUT"
echo "wrote $OUT ($(du -h "$OUT" | cut -f1))"
