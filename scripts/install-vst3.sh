#!/bin/bash
# Builds the VST3 and installs it for the current user.
set -euo pipefail
cd "$(dirname "$0")/.."

if pgrep -if 'FL Studio|OsxFL' >/dev/null; then
    echo "Quit FL Studio first: replacing a loaded plugin can crash it." >&2
    exit 1
fi
command -v cmake >/dev/null || { echo "CMake is missing (brew install cmake)." >&2; exit 1; }

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target PadOMaticPlugin_VST3 -j 4

dest="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$dest"
rm -rf "$dest/Pad-O-Matic.vst3"
cp -R build/PadOMaticPlugin_artefacts/Release/VST3/Pad-O-Matic.vst3 "$dest/"
# JUCE adds a file after signing, which breaks the signature on a clean build.
codesign --force --sign - "$dest/Pad-O-Matic.vst3"
codesign --verify "$dest/Pad-O-Matic.vst3"
echo "Installed to $dest/Pad-O-Matic.vst3"
