#!/bin/bash
# Builds the Audio Unit and VST3 on a Mac and installs them for the current user.
# Needs Xcode (or its command line tools) and CMake: https://cmake.org/download or "brew install cmake"
set -e
cd "$(dirname "$0")"
cmake -S . -B build -DYGGDRASIL_BUILD_PLUGIN=ON -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release --target YggdrasilPlus_All --parallel
NAME="wavRely Yggdrasil Plus"
PLUGINS="$HOME/Library/Audio/Plug-Ins"
OUT="build/YggdrasilPlus_artefacts/Release"
mkdir -p "$PLUGINS/Components" "$PLUGINS/VST3"
ditto "$OUT/AU/$NAME.component" "$PLUGINS/Components/$NAME.component"
ditto "$OUT/VST3/$NAME.vst3" "$PLUGINS/VST3/$NAME.vst3"
codesign --force --deep --sign - "$PLUGINS/Components/$NAME.component" "$PLUGINS/VST3/$NAME.vst3"
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo "Installed. Restart your DAW and rescan plugins."
