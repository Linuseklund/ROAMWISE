#!/bin/bash
# Puts together a folder with everything Xcode needs for the iPhone app.
#   Mobile/iphone.sh <JUCE folder> <output folder>
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
juce=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)

cp -R "$here"/iphone/. "$out"
mkdir -p "$out"/{Engine/Source,Engine/Mobile,web,JUCE/modules}
cp "$here"/../Source/{Engine,Values,Dice}.{h,cpp} "$here"/../Source/{Chords,Dsp,Patterns}.h "$out/Engine/Source"
cp "$here"/{Core.h,Core.cpp,juce_parts.cpp} "$out/Engine/Mobile"
cp "$here"/web/{index.html,data.js,text.js,sound.js,app.js} "$here"/../Resources/{Barlow,Jost}-* "$out/web"
grep -v 'src="\(wasm\|core\).js"\|<link rel' "$here/web/index.html" > "$out/web/index.html" # the app has its own engine and icon
cp "$juce/LICENSE.md" "$out/JUCE"
cp "$here"/../LICENSE "$out/LICENSE.txt"
cp -R "$juce"/modules/{juce_core,juce_audio_basics,juce_audio_formats,juce_dsp} "$out/JUCE/modules"
