#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Installs Standup-N-Slap on macOS: copies the AU, VST3 and CLAP plugins and the stand-alone app,
# replaces older copies, removes the download quarantine and refreshes the Audio Unit cache.
#
#   bash Install.command               install from the folder this script is in
#   bash Install.command <folder>      install from another folder (e.g. an unzipped CI download)
#   bash Install.command --uninstall   remove everything this script installs
#
# Nothing needs sudo: plugins go to your user Library. The app goes to /Applications when that is
# writable, otherwise to ~/Applications. (macOS ships bash 3.2, so this avoids newer bash features.)
set -eu

PRODUCT="Standup-N-Slap"
PLUGINS="$HOME/Library/Audio/Plug-Ins"
if [ -w /Applications ]; then APPS=/Applications; else APPS="$HOME/Applications"; fi

say() { printf '%s\n' "$*"; }
finish() {
    say ""
    # Keep the window readable when the script was double-clicked.
    if [ -t 0 ] && [ "${TERM_PROGRAM:-}" = "Apple_Terminal" ]; then
        read -r -p "Press Return to close." _ || true
    fi
}
trap finish EXIT

refresh_au() {
    if command -v killall > /dev/null 2>&1; then
        killall -9 AudioComponentRegistrar > /dev/null 2>&1 || true
    fi
}

if [ "${1:-}" = "--uninstall" ]; then
    say "Removing $PRODUCT…"
    for f in "$PLUGINS/Components/$PRODUCT.component" "$PLUGINS/VST3/$PRODUCT.vst3" \
             "$PLUGINS/CLAP/$PRODUCT.clap" "/Applications/$PRODUCT.app" "$HOME/Applications/$PRODUCT.app"; do
        if [ -e "$f" ]; then rm -rf "$f" && say "  removed $f"; fi
    done
    refresh_au
    say "Done. Your projects keep their settings if you reinstall later."
    exit 0
fi

SRC="${1:-$(cd "$(dirname "$0")" && pwd)}"
if [ ! -d "$SRC" ]; then
    say "Folder not found: $SRC"
    exit 1
fi
say "Installing $PRODUCT from: $SRC"
say ""

# Finds a bundle by name anywhere under the source folder (zip layout or CI download layout).
find_bundle() {
    find "$SRC" -maxdepth 4 -name "$1" -type d -not -path "*/Contents/*" 2> /dev/null | head -n 1
}

installed=0
install_one() { # <bundle name> <destination folder> <label>
    local from to
    from=$(find_bundle "$1")
    if [ -z "$from" ]; then
        say "  –  $3: not in this download, skipped"
        return 0
    fi
    to="$2/$1"
    mkdir -p "$2"
    rm -rf "$to"
    cp -R "$from" "$to"
    xattr -dr com.apple.quarantine "$to" 2> /dev/null || true
    say "  ✓  $3 → $to"
    installed=$((installed + 1))
}

install_one "$PRODUCT.component" "$PLUGINS/Components" "Audio Unit (Logic, GarageBand)"
install_one "$PRODUCT.vst3" "$PLUGINS/VST3" "VST3"
install_one "$PRODUCT.clap" "$PLUGINS/CLAP" "CLAP"
install_one "$PRODUCT.app" "$APPS" "Stand-alone app"

if [ "$installed" -eq 0 ]; then
    say ""
    say "No $PRODUCT plugins were found under $SRC."
    say "Run this script from the unzipped download, or pass the folder: bash Install.command ~/Downloads/<folder>"
    exit 1
fi

refresh_au
say ""
say "Installed. Restart your DAW (or rescan plugins) and look for the instrument \"$PRODUCT\"."
say "Logic: if the AU is missing, open Settings → Plug-in Manager and click Reset & Rescan Selection."
