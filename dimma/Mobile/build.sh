#!/bin/bash
# Builds the phone version as a web page.
#   Mobile/build.sh <JUCE folder> <output folder>
# Needs Emscripten (emcc) on the path.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
juce=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

flags=(-std=c++20 -O3 -msimd128 -DNDEBUG -I"$juce/modules" -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1)
for file in "$here"/../Source/{Engine,Values,Dice}.cpp "$here"/{Core,juce_parts}.cpp; do
    emcc "${flags[@]}" -c "$file" -o "$work/$(basename "$file" .cpp).o" &
done
for job in $(jobs -p); do wait "$job"; done

emcc -O3 -sSTANDALONE_WASM --no-entry -sINITIAL_MEMORY=33554432 \
    -sEXPORTED_FUNCTIONS=_dimmaCreate,_dimmaPrepare,_dimmaRender,_dimmaSet,_dimmaNote,_dimmaPanic,_dimmaState,_dimmaRoll,_dimmaPattern,_malloc \
    "$work"/*.o -o "$work/dimma.wasm"

cp "$here"/../LICENSE "$out/LICENSE.txt"
cp "$here"/web/* "$here"/../Resources/{Barlow-{Medium,SemiBold},Jost-SemiBold}.ttf "$here"/../Resources/{Barlow,Jost}-OFL.txt "$out"
printf 'const DIMMA_WASM = "%s";\n' "$(base64 < "$work/dimma.wasm" | tr -d '\n')" > "$out/wasm.js"
ls -l "$out"
