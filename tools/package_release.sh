#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Stages a release zip from built plugin artefacts: plugins, stand-alone app, docs, demo MIDI.
#
#   tools/package_release.sh <artefact dir> <platform label> <version> <output dir>
#
# e.g. tools/package_release.sh build/source/plugin/StandupNSlap_artefacts/Release Linux 0.9.0-beta.1 dist
# Writes <output dir>/Standup-N-Slap-<version>-<platform>.zip. Run from the repository root.
# Needs python3 with `markdown` (for the HTML docs); zips with ditto (macOS), 7z (Windows) or zip.
set -euo pipefail

ART=$1
PLATFORM=$2
VERSION=$3
OUT=$4
PRODUCT=Standup-N-Slap
NAME="$PRODUCT-$VERSION-$PLATFORM"
STAGE="$OUT/$NAME"

rm -rf "$STAGE" "$OUT/$NAME.zip"
mkdir -p "$STAGE/Docs" "$STAGE/Demo MIDI"

copy_format() { # <format folder> <bundle or file name>
    if [ -e "$ART/$1/$2" ]; then
        mkdir -p "$STAGE/$1"
        cp -R "$ART/$1/$2" "$STAGE/$1/"
    else
        echo "note: no $1/$2 in $ART" >&2
    fi
}

copy_format VST3 "$PRODUCT.vst3"
copy_format CLAP "$PRODUCT.clap"
copy_format AU "$PRODUCT.component"
mkdir -p "$STAGE/Standalone"
for app in "$PRODUCT.app" "$PRODUCT.exe" "$PRODUCT"; do
    if [ -e "$ART/Standalone/$app" ]; then
        cp -R "$ART/Standalone/$app" "$STAGE/Standalone/"
        break
    fi
done
[ -n "$(ls -A "$STAGE/Standalone")" ] || { echo "error: no stand-alone app in $ART/Standalone" >&2; exit 1; }
[ -e "$STAGE/VST3/$PRODUCT.vst3" ] || { echo "error: no VST3 in $ART" >&2; exit 1; }

# The first Python that has `markdown` (Windows runners name it python, others python3).
PY=""
for candidate in "${PYTHON:-}" python3 python; do
    if [ -n "$candidate" ] && "$candidate" -c "import markdown" > /dev/null 2>&1; then
        PY=$candidate
        break
    fi
done
[ -n "$PY" ] || { echo "error: no python with the markdown package (pip install markdown)" >&2; exit 1; }
for doc in MANUAL INSTALL BETA_TESTING; do
    "$PY" tools/md_to_html.py "docs/$doc.md" "$STAGE/Docs/$doc.html"
done
"$PY" tools/md_to_html.py CHANGELOG.md "$STAGE/Docs/CHANGELOG.html"
cp docs/articulation-map.pdf "$STAGE/Docs/"
cp LICENSE "$STAGE/Docs/LICENSE.txt"
# The embedded fonts are under the SIL Open Font License, which asks for its text to travel with them.
cp resources/fonts/OFL-Oswald.txt resources/fonts/OFL-PlayfairDisplay.txt "$STAGE/Docs/"
cp resources/midi/demo/*.mid "$STAGE/Demo MIDI/"
if [ -e "$STAGE/AU/$PRODUCT.component" ]; then # macOS: one-step installer at the top of the zip
    cp tools/macos/Install.command "$STAGE/Install.command"
    chmod +x "$STAGE/Install.command"
fi

cat > "$STAGE/README.txt" <<TXT
Standup-N-Slap $VERSION ($PLATFORM)
A physically modelled upright bass: VST3, CLAP, AU (macOS) and a stand-alone app.

Start with Docs/INSTALL.html (on a Mac: run Install.command), then Docs/MANUAL.html and Docs/articulation-map.pdf.
Testers: Docs/BETA_TESTING.html says what to try and how to send feedback.

Free software under the GNU AGPL v3 (Docs/LICENSE.txt). Fonts: Oswald and Playfair Display, SIL Open Font License (Docs/OFL-*.txt).
Source code: https://github.com/enkiclaude/standup-n-slap
TXT

case "$(uname -s)" in
    Darwin)
        ditto -c -k --sequesterRsrc --keepParent "$STAGE" "$OUT/$NAME.zip" ;;
    MINGW*|MSYS*|CYGWIN*)
        (cd "$OUT" && 7z a -tzip -mx=9 "$NAME.zip" "$NAME" > /dev/null) ;;
    *)
        (cd "$OUT" && zip -qry9 "$NAME.zip" "$NAME") ;;
esac
echo "wrote $OUT/$NAME.zip ($(du -h "$OUT/$NAME.zip" | cut -f1))"
